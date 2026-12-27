/*
 * PULSAR - Signale aus der Tiefe. Rhythmusspiel fuer die PlayStation
 * (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Das Funkteleskop auf dem Hochplateau empfaengt Signale aus dem All. Fang jeden Puls genau im
 * Takt auf, damit die Botschaft vollstaendig ankommt.
 *
 * Zeigt, wie ein Rhythmusspiel aufgebaut ist:
 *   - die Uhr ist die Musik: music_time() liefert die Zeit im Lied passend zur Position des
 *     CD-Laufwerks (XA-Streaming). Noten, Taktlinien und der Pulsar richten sich danach, nicht
 *     nach dem Bildzaehler - so bleibt alles synchron, auch wenn die CD langsam anlaeuft
 *   - Noten als Tabelle (charts.h): Zeitpunkt in 16teln, Spur, Haltelaenge; erzeugt aus derselben
 *     Partitur wie die Musik
 *   - Zeitfenster fuer PERFEKT / GUT / OK, Haltenoten, Combo mit Multiplikator, Signal-Anzeige,
 *     Note und mittlere Abweichung am Ende
 *   - Versatz zwischen Bild und Ton: einstellbar und messbar (Klick-Spur, im Takt druecken)
 *   - Strasse in Perspektive: die Spuren laufen zum Fluchtpunkt, Noten werden mit der Tiefe kleiner
 *   - additives Licht (Spuren, Taktlinien, Treffer, Pulsar-Strahlen im Takt), Sternenwarp im Refrain
 *   - Bestwerte pro Lied und Schwierigkeit und die Einstellungen auf der Memory Card
 *
 * Grafik: tools/gen-assets/rhythm-art.js (schreibt auch atlas.h),
 * Lieder und Noten: tools/gen-assets/rhythm-songs.js (schreibt charts.h und die Musik).
 *
 * Steuerung: die vier Spuren = Steuerkreuz links / unten / oben / rechts oder (genauso
 *            angeordnet) Viereck / Kreuz / Dreieck / Kreis. START = Pause.
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"
#include "atlas.h"
#include "charts.h"

/* ---- Strasse ---------------------------------------------------------------------------------- */
#define VP_X      160          /* Fluchtpunkt (dort steht der Pulsar)                       */
#define VP_Y      34
#define HIT_Y     200          /* Ziellinie                                                  */
#define LANE_W    44           /* Spurbreite an der Ziellinie                                */
#define ZFAR      (4 * 4096)   /* Tiefe am fernen Ende der Strasse (Ziellinie = 4096)        */

/* ---- Zeitfenster in Millisekunden (Abstand zwischen Druck und Note) --------------------------- */
#define WIN_PERFEKT  50
#define WIN_GUT      100
#define WIN_OK       150
#define HOLD_GRACE   110        /* so frueh darf man eine Haltenote loslassen                */
#define MAX_NOTES    256

/* ---- Ebenen der Ordering Table (kleiner = weiter vorn) ---------------------------------------- */
#define Z_BANNER   4
#define Z_HUD      6
#define Z_JUDGE    28           /* hinter den Noten: Bewertung und Combo verdecken keine Note */
#define Z_FX       14
#define Z_TARGET   16
#define Z_NOTE     20           /* 20..27 nach Tiefe                                          */
#define Z_HOLD     30
#define Z_BEAT     32
#define Z_LANE     33
#define Z_ROAD     34
#define Z_HORIZON  36
#define Z_PULSAR   38
#define Z_NEBULA   40
#define Z_STARS    42
#define Z_SKY      44

enum { ST_TITLE, ST_SELECT, ST_PLAY, ST_PAUSE, ST_RESULT, ST_CALIB, ST_HELP };
enum { J_PERFEKT, J_GUT, J_OK, J_DANEBEN };
enum { N_WAIT, N_HIT, N_MISS, N_HOLD, N_HOLD_OK, N_HOLD_DROP };

/* Spurfarben (0..255); die weissen Noten werden damit eingefaerbt */
static const u_char laneCol[4][3] = { { 255, 80, 170 }, { 60, 220, 255 }, { 120, 255, 90 }, { 255, 170, 50 } };
static const int laneOff[4] = { -66, -22, 22, 66 };             /* Spurmitte an der Ziellinie */
static const u_short laneDpad[4] = { PADLleft, PADLdown, PADLup, PADLright };
static const u_short laneFace[4] = { PADRleft, PADRdown, PADRup, PADRright };

static GfxTexture texSprites, texNebula, texHorizon, texLogo;
static SoundSample sndMove, sndSelect, sndBeep, sndClear, sndFail, sndRecord;
static XaTrack tracks[SONGS] = { XATRACK_SONG1, XATRACK_SONG2, XATRACK_SONG3 };   /* aus assets.h */
static const XaTrack trackTakt = XATRACK_TAKT;
static int playingTrack = -1;   /* was gerade laeuft: 0..2 Lied, 3 Klick-Spur, -1 nichts */
static int noMusic;             /* keine CD (nur die EXE gestartet): Uhr aus dem Bildzaehler */
static long fakeClock;

/* ---- Zustand ---------------------------------------------------------------------------------- */
static int state, stateT, frame;
static int sel, diff = 1, speed = 3, offsetSel;   /* Lied, Schwierigkeit, Notentempo, Versatz/10 ms */
static long approach;                             /* so viele ms ist eine Note unterwegs      */
static long t;                                    /* Zeit im Lied in ms (schon mit Versatz)   */
static long songMs;
static const Song *song;
static const Note *notes;
static int count, first;                          /* Noten, erste noch nicht erledigte        */
static u_char nstate[MAX_NOTES];
static long score, signal;
static int combo, bestCombo, mult;
static int judged[4], holdsOk, holdsAll;
static long devSum;
static int devN;
static int judgeKind = -1, judgeT, comboT;
static int laneFlash[4], laneHeld[4];
static int resumeT, failed, fullCombo, newRecord, grade, accuracy, avgDev;
static int bannerT;

/* ---- Spielstand -------------------------------------------------------------------------------- */
typedef struct {
    short  version;
    short  speed, offset, diff;
    long   best[SONGS][3];
    u_char grade[SONGS][3];      /* 0 = noch nicht gespielt, 1 = D ... 5 = S */
    u_char full[SONGS][3];       /* 1 = alles getroffen                      */
} SaveData;
static SaveData save;
static const CardSave saveFile = { "BESLES-99999PULSAR", "PULSAR BESTWERTE", (u_long *)ASSET_ICON };
static int cardMsg, cardMsgT;

/* ---- Menues ---------------------------------------------------------------------------------- */
static const char *const speedNames[] = { "1 RUHIG", "2", "3", "4", "5 RASANT" };
static char offBuf[41][10];
static const char *offNames[41];
static const MenuItem titleItems[] = {
    { "SPIELEN" },
    { "NOTENTEMPO", &speed, 1, 5, speedNames },
    { "VERSATZ", &offsetSel, -20, 20, offNames },
    { "VERSATZ MESSEN" },
    { "STEUERUNG" },
};
static const MenuItem pauseItems[] = { { "WEITER" }, { "NOCHMAL" }, { "AUFGEBEN" } };
static Menu titleMenu, pauseMenu;

/* ---- Effekte und Sterne ------------------------------------------------------------------------ */
#define MAX_PARTS 64
#define MAX_RINGS 12
#define STARS     72
typedef struct { short x, y, vx, vy, t, life; u_char r, g, b, on; } Part;
typedef struct { short x, y, t, life, size; u_char r, g, b, on; } Ring;
typedef struct { long x, y; short b; } Star;
static Part parts[MAX_PARTS];
static Ring rings[MAX_RINGS];
static Star stars[STARS];
static long lastBeat = -1;

static unsigned long seed = 12345;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (unsigned)n);
}

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

/* ================================================================== Zeichnen: Grundbausteine */

static void spr(const GfxTexture *tx, int x, int y, int u, int v, int w, int h, int blend, int c, int z)
{
    SPRT *s;
    DR_TPAGE *tp;
    if (x >= GFX_SCREEN_W || y >= GFX_SCREEN_H || x + w <= 0 || y + h <= 0) return;
    s  = (SPRT *)gfx_alloc(sizeof(SPRT));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!s || !tp) return;
    setSprt(s);
    if (blend) setSemiTrans(s, 1);
    setXY0(s, x, y);
    setWH(s, w, h);
    setUV0(s, tx->u + u, tx->v + v);
    s->clut = tx->clut;
    setRGB0(s, c, c, c);
    addPrim(gfx_ot() + z, s);
    /* SPRT hat keine eigene Texture Page: vorher setzen; Bits 5-6 = Mischmodus (1 = additiv) */
    setDrawTPage(tp, 0, 1, (tx->tpage & ~0x60) | (blend == 2 ? 0x20 : 0));
    addPrim(gfx_ot() + z, tp);
}

/* Bild um die Mitte (cx, cy), gedreht (4096 = 360 Grad) und vergroessert (4096 = 1).
 * blend: 0 deckend, 1 halb durchsichtig, 2 additiv. mirror = links/rechts spiegeln */
static void rspr(const GfxTexture *tx, int cx, int cy, int u, int v, int w, int h, int rot, int scale,
                 int blend, int r, int g, int b, int z)
{
    POLY_FT4 *p;
    int hw = (w * scale) >> 13, hh = (h * scale) >> 13;
    int ca = icos(rot), sa = isin(rot);
    int ax = (hw * ca) >> 12, ay = (hw * sa) >> 12;
    int bx = (-hh * sa) >> 12, by = (hh * ca) >> 12;
    int m = hw + hh;
    if (hw <= 0 || hh <= 0) return;
    if (cx + m < 0 || cx - m >= GFX_SCREEN_W || cy + m < 0 || cy - m >= GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    if (blend) setSemiTrans(p, 1);
    setXY4(p, cx - ax - bx, cy - ay - by, cx + ax - bx, cy + ay - by,
              cx - ax + bx, cy - ay + by, cx + ax + bx, cy + ay + by);
    setUV4(p, tx->u + u, tx->v + v, tx->u + u + w - 1, tx->v + v,
              tx->u + u, tx->v + v + h - 1, tx->u + u + w - 1, tx->v + v + h - 1);
    p->tpage = (tx->tpage & ~0x60) | (blend == 2 ? 0x20 : 0);
    p->clut  = tx->clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}

/* freies Viereck mit Textur (Ecken: oben links, oben rechts, unten links, unten rechts) */
static void quad_ft(const GfxTexture *tx, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3,
                    int u, int v, int w, int h, int additive, int r, int g, int b, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    if (additive) setSemiTrans(p, 1);
    setXY4(p, x0, y0, x1, y1, x2, y2, x3, y3);
    setUV4(p, tx->u + u, tx->v + v, tx->u + u + w - 1, tx->v + v,
              tx->u + u, tx->v + v + h - 1, tx->u + u + w - 1, tx->v + v + h - 1);
    p->tpage = (tx->tpage & ~0x60) | (additive ? 0x20 : 0);
    p->clut  = tx->clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}

/* Viereck mit Farbverlauf, ohne Textur. semi: Mischmodus kommt vom DR_TPAGE der Ebene */
static void quad_g(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3,
                   int r0, int g0, int b0, int r1, int g1, int b1, int semi, int z)
{
    POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    if (!p) return;
    setPolyG4(p);
    if (semi) setSemiTrans(p, 1);
    setXY4(p, x0, y0, x1, y1, x2, y2, x3, y3);
    setRGB0(p, r0, g0, b0);
    setRGB1(p, r0, g0, b0);
    setRGB2(p, r1, g1, b1);
    setRGB3(p, r1, g1, b1);
    addPrim(gfx_ot() + z, p);
}

static void tri_g(int x0, int y0, int x1, int y1, int x2, int y2, int r0, int g0, int b0, int r1, int g1, int b1, int z)
{
    POLY_G3 *p = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
    if (!p) return;
    setPolyG3(p);
    setSemiTrans(p, 1);
    setXY3(p, x0, y0, x1, y1, x2, y2);
    setRGB0(p, r0, g0, b0);
    setRGB1(p, r1, g1, b1);
    setRGB2(p, r1, g1, b1);
    addPrim(gfx_ot() + z, p);
}

static void line_g(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int r1, int g1, int b1, int z)
{
    LINE_G2 *l = (LINE_G2 *)gfx_alloc(sizeof(LINE_G2));
    if (!l) return;
    setLineG2(l);
    setSemiTrans(l, 1);
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r0, g0, b0);
    setRGB1(l, r1, g1, b1);
    addPrim(gfx_ot() + z, l);
}

/* Mischmodus fuer alle Primitive ohne Textur einer Ebene: 0 = halb, 1 = additiv.
 * Muss NACH ihnen in dieselbe Ebene: was zuletzt in eine Ebene kommt, laeuft zuerst. */
static void layer_mode(int z, int abr)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, abr, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

static void star_dot(int x, int y, int size, int c)
{
    TILE *p;
    if (x < 0 || y < 0 || x >= GFX_SCREEN_W || y >= GFX_SCREEN_H) return;
    p = (TILE *)gfx_alloc(sizeof(TILE));
    if (!p) return;
    setTile(p);
    setXY0(p, x, y);
    setWH(p, size, size);
    setRGB0(p, c, c, c + 20 > 255 ? 255 : c + 20);
    addPrim(gfx_ot() + Z_STARS, p);
}

/* Zahl aus Sprite-Ziffern; liefert die Breite */
static int digits_draw(int x, int y, long n, int len, int z)
{
    char buf[12];
    int i, k = 0;
    do { buf[k++] = (char)('0' + n % 10); n /= 10; } while (n > 0 && k < 11);
    while (k < len) buf[k++] = '0';
    for (i = 0; i < k; i++) spr(&texSprites, x + i * 11, y, S_DIGIT_U + (buf[k - 1 - i] - '0') * S_DIGIT_W, S_DIGIT_V, S_DIGIT_W, S_DIGIT_H, 0, 128, z);
    return k * 11;
}

static char *num(char *p, long n, int width)
{
    char tmp[12];
    int k = 0;
    if (n < 0) { *p++ = '-'; n = -n; }
    do { tmp[k++] = (char)('0' + n % 10); n /= 10; } while (n > 0);
    while (k < width) tmp[k++] = '0';
    while (k > 0) *p++ = tmp[--k];
    *p = 0;
    return p;
}

static void center(const char *text)
{
    int n = 0, i;
    while (text[n]) n++;
    for (i = 0; i < (36 - n) / 2; i++) FntPrint(gfx_text_debug(), " ");
    FntPrint(gfx_text_debug(), "%s\n", text);
}

static void lines(int n)
{
    while (n-- > 0) FntPrint(gfx_text_debug(), "\n");
}

/* ================================================================== Uhr */

/* Zeit im laufenden Stueck in ms: von der CD (music_time) oder, ohne CD, aus dem Bildzaehler */
static long clock_ms(void)
{
    if (noMusic) return fakeClock * 1000 / 60;
    return music_time();
}

static void play_track(int i, int loop)
{
    if (playingTrack == i && music_playing()) return;
    playingTrack = i;
    fakeClock = 0;
    noMusic = music_play(i == 3 ? &trackTakt : &tracks[i], loop) != 0;
}

static void stop_track(void)
{
    music_stop();
    playingTrack = -1;
}

static long step_ms(long step) { return step * 15000L / song->bpm; }
static long beat_ms(void) { return 60000L / song->bpm; }

/* ================================================================== Strasse, Noten, Hintergrund */

/* Tiefe einer Note dt ms vor der Ziellinie (4096 = an der Linie) und 1/Tiefe in 4096steln */
static int depth(long dt) { return 4096 + (int)((dt * (ZFAR - 4096)) / approach); }
static int inv_z(int z) { return (int)(16777216L / z); }
static int proj_y(int inv) { return VP_Y + (((HIT_Y - VP_Y) * inv) >> 12); }
static int proj_x(int off, int inv) { return VP_X + ((off * inv) >> 12); }
/* x am Strassenrand bzw. an einer Spurgrenze fuer eine Bildzeile y (gerade Linie zum Fluchtpunkt) */
static int edge_x(int off, int y) { return VP_X + off * (y - VP_Y) / (HIT_Y - VP_Y); }

static void sky_draw(void)
{
    quad_g(0, 0, GFX_SCREEN_W, 0, 0, 150, GFX_SCREEN_W, 150, 4, 5, 22, 40, 14, 66, 0, Z_SKY);
    quad_g(0, 150, GFX_SCREEN_W, 150, 0, GFX_SCREEN_H, GFX_SCREEN_W, GFX_SCREEN_H, 40, 14, 66, 14, 6, 30, 0, Z_SKY);
}

static void stars_init(void)
{
    int i;
    for (i = 0; i < STARS; i++) {
        stars[i].x = (long)rnd(GFX_SCREEN_W) << 8;
        stars[i].y = (long)rnd(GFX_SCREEN_H) << 8;
        stars[i].b = (short)(60 + rnd(180));
    }
}

/* Sterne fliegen vom Pulsar weg: im Refrain schnell (Warp), sonst langsam */
static void stars_update(int mood)
{
    int i, sp = mood == 2 ? 26 : mood == 1 ? 6 : 2;
    for (i = 0; i < STARS; i++) {
        Star *s = &stars[i];
        long dx = s->x - ((long)VP_X << 8), dy = s->y - ((long)VP_Y << 8);
        s->x += (dx * sp) >> 9;
        s->y += (dy * sp) >> 9;
        if (s->x < 0 || s->y < 0 || s->x >= (long)GFX_SCREEN_W << 8 || s->y >= (long)GFX_SCREEN_H << 8) {
            int a = rnd(4096), r = 8 + rnd(60);
            s->x = ((long)(VP_X + ((icos(a) * r) >> 12))) << 8;
            s->y = ((long)(VP_Y + ((isin(a) * r) >> 12))) << 8;
        }
    }
}

static void stars_draw(void)
{
    int i;
    for (i = 0; i < STARS; i++) {
        int c = stars[i].b - ((frame + i * 7) & 31 ? 0 : 50);
        star_dot((int)(stars[i].x >> 8), (int)(stars[i].y >> 8), stars[i].b > 200 ? 2 : 1, c);
    }
}

/* Pulsar am Fluchtpunkt: zwei Strahlen drehen sich einmal pro Takt, auf jedem Schlag ein Blitz */
static void pulsar_draw(long tm, int bpm, int mood)
{
    long beat = 60000L / bpm;
    int phase = (int)(((tm % beat + beat) % beat) * 4096 / beat);   /* 0..4096 im Schlag  */
    int flash = (4096 - phase) >> 4;                                   /* 256 .. 0           */
    int rot = (int)((tm * 2048L) / (beat * 4));                        /* halbe Drehung/Takt */
    int k, len = 300, wide = mood == 2 ? 26 : 16;
    int bright = 60 + mood * 30 + (flash * (40 + mood * 30) >> 8);
    for (k = 0; k < 2; k++) {
        int a = rot + k * 2048;
        int ex = VP_X + ((icos(a) * len) >> 12), ey = VP_Y + ((isin(a) * len) >> 12);
        int px = (-isin(a) * wide) >> 12, py = (icos(a) * wide) >> 12;
        tri_g(VP_X, VP_Y, ex + px, ey + py, ex - px, ey - py, bright, bright / 2, bright, 0, 0, 0, Z_PULSAR);
    }
    layer_mode(Z_PULSAR, 1);
    rspr(&texSprites, VP_X, VP_Y, S_GLOW_U, S_GLOW_V, 32, 32, 0, 4096 * 3 + flash * 8, 2, 90 + flash / 4, 120 + flash / 4, 160, Z_PULSAR);
    rspr(&texSprites, VP_X, VP_Y, S_FLARE_U, S_FLARE_V, 32, 32, rot / 3, 4096 + 1024 + flash * 6, 2, 160, 200, 255, Z_PULSAR);
}

static void nebula_draw(int pulse)
{
    rspr(&texNebula, VP_X, 76, 0, 0, 128, 96, 0, 4096 * 3, 2, 50 + pulse, 44 + pulse, 70 + pulse, Z_NEBULA);
}

/* das Plateau: links das Bild, rechts dasselbe gespiegelt */
static void horizon_draw(void)
{
    spr(&texHorizon, 0, 160, 0, 0, 160, 80, 0, 128, Z_HORIZON);
    quad_ft(&texHorizon, 160, 160, 320, 160, 160, 240, 320, 240, 159, 0, -158, 80, 0, 128, 128, 128, Z_HORIZON);
}

/* die Strasse: dunkles Glas, Spuren mit additivem Licht, Taktlinien */
static void road_draw(long tm, int mood)
{
    int k, top = VP_Y + 10, bot = GFX_SCREEN_H;
    long b, beat = beat_ms();
    int lx0 = edge_x(-2 * LANE_W, top), lx1 = edge_x(2 * LANE_W, top);
    int bx0 = edge_x(-2 * LANE_W, bot), bx1 = edge_x(2 * LANE_W, bot);
    /* dunkles Glas: halbiert den Himmel dahinter, damit die Noten gut zu sehen sind */
    quad_g(lx0, top, lx1, top, bx0, bot, bx1, bot, 0, 0, 0, 0, 0, 0, 1, Z_ROAD);
    layer_mode(Z_ROAD, 0);
    /* Spuren: von fern (schwarz) zu nah (Spurfarbe), heller wenn gedrueckt */
    for (k = 0; k < 4; k++) {
        int o0 = laneOff[k] - LANE_W / 2 + 1, o1 = laneOff[k] + LANE_W / 2 - 1;
        int s = 40 + mood * 8 + laneHeld[k] * 30 + laneFlash[k] * 5;
        quad_g(edge_x(o0, top), top, edge_x(o1, top), top, edge_x(o0, bot), bot, edge_x(o1, bot), bot,
               0, 0, 0, laneCol[k][0] * s >> 8, laneCol[k][1] * s >> 8, laneCol[k][2] * s >> 8, 1, Z_LANE);
    }
    for (k = 0; k <= 4; k++) {
        int o = (k - 2) * LANE_W, c = (k == 0 || k == 4) ? 150 : 60;
        line_g(edge_x(o, top), top, edge_x(o, bot), bot, 0, 0, 0, c, c, c + 40, Z_LANE);
    }
    /* die Ziellinie */
    quad_g(edge_x(-2 * LANE_W, HIT_Y - 1), HIT_Y - 1, edge_x(2 * LANE_W, HIT_Y - 1), HIT_Y - 1,
           edge_x(-2 * LANE_W, HIT_Y + 1), HIT_Y + 1, edge_x(2 * LANE_W, HIT_Y + 1), HIT_Y + 1,
           90, 90, 130, 90, 90, 130, 1, Z_LANE);
    layer_mode(Z_LANE, 1);
    /* Taktlinien: jeder Schlag eine, jeder Takt eine hellere */
    for (b = (tm - approach / 5) / beat; b * beat < tm + approach; b++) {
        long dt = b * beat - tm;
        int z = depth(dt), inv, y, h, c, x0, x1;
        if (b < 0 || z < 3000) continue;
        inv = inv_z(z);
        y = proj_y(inv);
        h = inv > 3000 ? 2 : 1;
        c = (b % 4 == 0 ? 110 : 45) * (inv > 4096 ? 4096 : inv) >> 12;
        x0 = proj_x(-2 * LANE_W, inv);
        x1 = proj_x(2 * LANE_W, inv);
        quad_g(x0, y, x1, y, x0, y + h, x1, y + h, c, c, c + 20, c, c, c + 20, 1, Z_BEAT);
    }
    layer_mode(Z_BEAT, 1);
}

static void note_draw(int lane, long dt)
{
    int z = depth(dt), inv, x, y, c, slot;
    if (z < 2400 || dt > approach) return;
    inv = inv_z(z);
    y = proj_y(inv);
    if (y > GFX_SCREEN_H + 20) return;
    x = proj_x(laneOff[lane], inv);
    c = dt > approach * 3 / 4 ? (int)((approach - dt) * 4 * 128 / approach) : 128;   /* fern: einblenden */
    if (dt < -WIN_OK) c = c * 2 / 3;                                                   /* verpasst       */
    slot = Z_NOTE + (z > 4096 ? (z - 4096) * 8 / (ZFAR - 4096 + 1) : 0);
    rspr(&texSprites, x, y, S_NOTE_U + lane * S_NOTE_W, S_NOTE_V, S_NOTE_W, S_NOTE_H, 0, inv,
         0, laneCol[lane][0] * c >> 8, laneCol[lane][1] * c >> 8, laneCol[lane][2] * c >> 8, slot);
}

/* Strahl einer Haltenote vom Kopf bis zum Ende */
static void hold_draw(int lane, long dtHead, long dtTail, int st)
{
    int zh, zt, ih, it, yh, yt, wh, wt, xh, xt, s;
    if (dtTail < -approach / 6) return;
    if (dtHead > approach) return;
    if (dtTail > approach) dtTail = approach;
    if (st == N_HOLD && dtHead < 0) dtHead = 0;        /* wird gehalten: der Kopf bleibt an der Linie */
    zh = depth(dtHead);
    zt = depth(dtTail);
    if (zh < 2400) zh = 2400;
    ih = inv_z(zh);
    it = inv_z(zt);
    yh = proj_y(ih);
    yt = proj_y(it);
    wh = (11 * ih) >> 12;
    wt = (11 * it) >> 12;
    xh = proj_x(laneOff[lane], ih);
    xt = proj_x(laneOff[lane], it);
    s = st == N_HOLD ? 255 : st == N_HOLD_DROP || st == N_MISS ? 50 : 120;
    quad_ft(&texSprites, xt - wt, yt, xt + wt, yt, xh - wh, yh, xh + wh, yh, S_HOLD_U, S_HOLD_V, S_HOLD_W, S_HOLD_H, 1,
            laneCol[lane][0] * s >> 9, laneCol[lane][1] * s >> 9, laneCol[lane][2] * s >> 9, Z_HOLD);
}

static void targets_draw(void)
{
    int k;
    for (k = 0; k < 4; k++) {
        int x = VP_X + laneOff[k], s = laneHeld[k] ? 255 : 150;
        rspr(&texSprites, x, HIT_Y, S_TARGET_U + k * S_TARGET_W, S_TARGET_V, S_TARGET_W, S_TARGET_H, 0, 4096,
             0, laneCol[k][0] * s >> 8, laneCol[k][1] * s >> 8, laneCol[k][2] * s >> 8, Z_TARGET);
        if (laneHeld[k] || laneFlash[k])
            rspr(&texSprites, x, HIT_Y, S_GLOW_U, S_GLOW_V, 32, 32, 0, 4096 * 2 + laneFlash[k] * 300, 2,
                 laneCol[k][0] >> 2, laneCol[k][1] >> 2, laneCol[k][2] >> 2, Z_TARGET);
    }
}

/* ---- Funken und Ringe ---- */
static void part_new(int x, int y, int vx, int vy, int life, int r, int g, int b)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (p->on) continue;
        p->on = 1;
        p->x = (short)(x << 4);
        p->y = (short)(y << 4);
        p->vx = (short)vx;
        p->vy = (short)vy;
        p->t = 0;
        p->life = (short)life;
        p->r = (u_char)r;
        p->g = (u_char)g;
        p->b = (u_char)b;
        return;
    }
}

static void ring_new(int x, int y, int size, int life, int r, int g, int b)
{
    int i;
    for (i = 0; i < MAX_RINGS; i++) {
        Ring *p = &rings[i];
        if (p->on) continue;
        p->on = 1;
        p->x = (short)x;
        p->y = (short)y;
        p->t = 0;
        p->life = (short)life;
        p->size = (short)size;
        p->r = (u_char)r;
        p->g = (u_char)g;
        p->b = (u_char)b;
        return;
    }
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->on) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->vy += 3;
        if (++p->t >= p->life) p->on = 0;
    }
    for (i = 0; i < MAX_RINGS; i++) if (rings[i].on && ++rings[i].t >= rings[i].life) rings[i].on = 0;
    for (i = 0; i < 4; i++) if (laneFlash[i] > 0) laneFlash[i]--;
    if (judgeT < 200) judgeT++;
    if (comboT > 0) comboT--;
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        int f;
        if (!p->on) continue;
        f = 256 - p->t * 256 / p->life;
        rspr(&texSprites, p->x >> 4, p->y >> 4, S_SPARK_U, S_SPARK_V, 8, 8, 0, 4096, 2, p->r * f >> 9, p->g * f >> 9, p->b * f >> 9, Z_FX);
    }
    for (i = 0; i < MAX_RINGS; i++) {
        Ring *p = &rings[i];
        int f;
        if (!p->on) continue;
        f = 256 - p->t * 256 / p->life;
        rspr(&texSprites, p->x, p->y, S_RING_U, S_RING_V, 32, 32, 0, 4096 + p->t * p->size, 2, p->r * f >> 9, p->g * f >> 9, p->b * f >> 9, Z_FX);
    }
}

/* ================================================================== Bewertung */

static void judge_show(int kind)
{
    judgeKind = kind;
    judgeT = 0;
}

static void signal_add(int v)
{
    signal += v;
    if (signal > 1000) signal = 1000;
}

static void hit(int lane, int kind, long dev)
{
    static const int base[3] = { 1000, 600, 250 };
    static const int sig[3] = { 22, 14, 5 };
    int k, x = VP_X + laneOff[lane];
    judged[kind]++;
    combo++;
    if (combo > bestCombo) bestCombo = combo;
    comboT = 8;
    mult = 1 + (combo >= 60 ? 3 : combo / 20);
    score += (long)base[kind] * mult;
    signal_add(sig[kind]);
    devSum += dev;
    devN++;
    judge_show(kind);
    laneFlash[lane] = 10;
    ring_new(x, HIT_Y, kind == J_PERFEKT ? 260 : 180, 16, laneCol[lane][0], laneCol[lane][1], laneCol[lane][2]);
    for (k = 0; k < (kind == J_PERFEKT ? 8 : kind == J_GUT ? 5 : 2); k++)
        part_new(x, HIT_Y, rnd(64) - 32, -16 - rnd(40), 14 + rnd(12), laneCol[lane][0], laneCol[lane][1], laneCol[lane][2]);
}

static void miss(void)
{
    judged[J_DANEBEN]++;
    combo = 0;
    mult = 1;
    signal -= diff == 0 ? 30 : diff == 1 ? 50 : 70;
    judge_show(J_DANEBEN);
}

/* eine Taste wurde gedrueckt: die naechste offene Note dieser Spur im Zeitfenster bewerten */
static void press(int lane)
{
    int i, kind;
    long d;
    laneFlash[lane] = 4;
    for (i = first; i < count; i++) {
        const Note *n = &notes[i];
        long nt = step_ms(n->step);
        if (nt - t > WIN_OK) break;                  /* zu weit voraus: nichts zu treffen */
        if (n->lane != lane || nstate[i] != N_WAIT) continue;
        d = t - nt;                                  /* > 0: zu spaet, < 0: zu frueh */
        if (d < -WIN_OK || d > WIN_OK) continue;
        kind = (d < 0 ? -d : d) <= WIN_PERFEKT ? J_PERFEKT : (d < 0 ? -d : d) <= WIN_GUT ? J_GUT : J_OK;
        hit(lane, kind, d);
        nstate[i] = n->len ? N_HOLD : N_HIT;
        return;
    }
}

/* Noten, die vorbeigezogen sind, und Haltenoten pruefen */
static void notes_update(void)
{
    int i;
    for (i = first; i < count; i++) {
        const Note *n = &notes[i];
        long nt = step_ms(n->step);
        if (nt - t > WIN_OK) break;
        if (nstate[i] == N_WAIT && t - nt > WIN_OK) {
            miss();
            nstate[i] = N_MISS;
            if (n->len) holdsAll++;
        } else if (nstate[i] == N_HOLD) {
            long end = step_ms(n->step + n->len);
            if (t >= end) {                          /* bis zum Ende gehalten */
                nstate[i] = N_HOLD_OK;
                holdsOk++;
                holdsAll++;
                score += 500L * mult;
                signal_add(10);
                ring_new(VP_X + laneOff[n->lane], HIT_Y, 300, 20, 255, 255, 255);
            } else if (!laneHeld[n->lane] && t < end - HOLD_GRACE) {
                nstate[i] = N_HOLD_DROP;             /* zu frueh losgelassen */
                holdsAll++;
                miss();
            } else if (!laneHeld[n->lane]) {
                nstate[i] = N_HOLD_OK;               /* knapp vor dem Ende losgelassen: zaehlt */
                holdsOk++;
                holdsAll++;
                score += 500L * mult;
            } else if ((frame & 3) == 0) {
                part_new(VP_X + laneOff[n->lane] + rnd(16) - 8, HIT_Y - 4, rnd(20) - 10, -20 - rnd(20), 12,
                         laneCol[n->lane][0], laneCol[n->lane][1], laneCol[n->lane][2]);
            }
        }
    }
    /* erste offene Note weiterschieben */
    while (first < count && nstate[first] != N_WAIT && nstate[first] != N_HOLD) first++;
}

static void judge_draw(void)
{
    static const int u[4] = { W_PERFEKT_U, W_GUT_U, W_OK_U, W_DANEBEN_U };
    static const int v[4] = { W_PERFEKT_V, W_GUT_V, W_OK_V, W_DANEBEN_V };
    static const int w[4] = { W_PERFEKT_W, W_GUT_W, W_OK_W, W_DANEBEN_W };
    int s;
    if (judgeKind < 0 || judgeT > 40) return;
    s = judgeT < 6 ? 4096 + (6 - judgeT) * 300 : 4096;          /* springt kurz auf */
    rspr(&texSprites, VP_X, 160, u[judgeKind], v[judgeKind], w[judgeKind], 18, 0, s, 0, 128, 128, 128, Z_JUDGE);
}

static void combo_draw(void)
{
    char buf[8];
    int i, n, x, s;
    if (combo < 5) return;
    n = (int)(num(buf, combo, 0) - buf);
    s = 4096 + comboT * 120;
    x = VP_X - (n * 17) / 2 + 8;
    for (i = 0; i < n; i++)
        rspr(&texSprites, x + i * 17, 112, S_BIGDIG_U + (buf[i] - '0') * S_BIGDIG_W, S_BIGDIG_V, S_BIGDIG_W, S_BIGDIG_H, 0, s, 0, 128, 128, 128, Z_JUDGE);
    rspr(&texSprites, VP_X, 134, S_COMBO_U, S_COMBO_V, S_COMBO_W, S_COMBO_H, 0, 4096, 0, 110, 110, 128, Z_JUDGE);
}

static void hud_draw(void)
{
    int w, lvl, i;
    digits_draw(10, 8, score, 7, Z_HUD);
    for (i = 1; i < mult; i++)            /* Multiplikator: ein Stern je Stufe (x2 .. x4) */
        spr(&texSprites, 90 + (i - 1) * 13, 10, S_STAR_U, S_STAR_V, S_STAR_W, S_STAR_H, 0, 128, Z_HUD);
    /* Signal-Anzeige oben rechts: rot und blinkend, wenn es knapp wird */
    lvl = (int)(signal < 0 ? 0 : signal);
    w = lvl * 96 / 1000;
    if (lvl >= 250) gfx_rect(214, 31, w, 4, 60, 200, 255, Z_HUD);   /* zuerst: liegt oben */
    else if (frame & 8) gfx_rect(214, 31, w, 4, 255, 60, 80, Z_HUD);
    gfx_rect(212, 29, 100, 8, 20, 20, 40, Z_HUD);
    /* Fortschritt im Lied */
    gfx_rect(0, 0, (int)(t < 0 ? 0 : t * GFX_SCREEN_W / songMs), 2, 120, 90, 200, Z_HUD);
    FntPrint(gfx_text_debug(), "                          SIGNAL\n");
}

/* ================================================================== Ablauf */

static int mood_now(long tm)
{
    long bar;
    if (!song) return 1;
    bar = tm / (beat_ms() * 4);
    if (bar < 0) bar = 0;
    if (bar >= song->steps / 16) bar = song->steps / 16 - 1;
    return song->mood[bar];
}

/* Hintergrund fuer alle Bildschirme: Himmel, Sterne, Nebel, Pulsar im Takt, Plateau */
static void scene_draw(long tm, int bpm, int mood, int withRoad)
{
    long beat = 60000L / bpm;
    long b = tm / beat;
    int phase = (int)(((tm % beat + beat) % beat) * 64 / beat);
    if (tm >= 0 && b != lastBeat) {                      /* auf jedem Schlag ein Ring am Pulsar */
        if (b > lastBeat) ring_new(VP_X, VP_Y, b % 4 == 0 ? 600 : 300, 40, 120, 80 + mood * 40, 255);
        lastBeat = b;
    }
    sky_draw();
    stars_draw();
    nebula_draw(mood * 10 + (64 - phase) / 4);
    pulsar_draw(tm, bpm, mood);
    horizon_draw();
    if (withRoad) road_draw(tm, mood);
}

static void options_from_save(void)
{
    speed = save.speed >= 1 && save.speed <= 5 ? save.speed : 3;
    offsetSel = save.offset >= -20 && save.offset <= 20 ? save.offset : 0;
    diff = save.diff >= 0 && save.diff <= 2 ? save.diff : 1;
}

static void save_write(void)
{
    save.version = 1;
    save.speed = (short)speed;
    save.offset = (short)offsetSel;
    save.diff = (short)diff;
    cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardMsgT = 180;
}

static void save_load(void)
{
    int i, d;
    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1) {
        options_from_save();
        return;
    }
    save.version = 1;
    for (i = 0; i < SONGS; i++) for (d = 0; d < 3; d++) {
        save.best[i][d] = 0;
        save.grade[i][d] = 0;
        save.full[i][d] = 0;
    }
    save.speed = 3;
    save.offset = 0;
    save.diff = 1;
}

static void song_start(void)
{
    int i;
    static const long approachMs[5] = { 2200, 1800, 1450, 1150, 900 };
    song = &songs[sel];
    notes = song->notes[diff];
    count = song->count[diff];
    if (count > MAX_NOTES) count = MAX_NOTES;
    for (i = 0; i < count; i++) nstate[i] = N_WAIT;
    first = 0;
    approach = approachMs[speed - 1];
    songMs = step_ms(song->steps);
    score = 0;
    signal = 500;
    combo = bestCombo = 0;
    mult = 1;
    for (i = 0; i < 4; i++) { judged[i] = 0; laneFlash[i] = 0; }
    holdsOk = holdsAll = 0;
    devSum = 0;
    devN = 0;
    judgeKind = -1;
    resumeT = 0;
    failed = 0;
    bannerT = 180;
    lastBeat = -1;
    playingTrack = -1;
    play_track(sel, 0);
    t = -offsetSel * 10;
    state = ST_PLAY;
    stateT = 0;
}

static void song_end(void)
{
    int total = judged[0] + judged[1] + judged[2] + judged[3] + holdsAll;
    long pts = judged[0] * 100L + judged[1] * 70L + judged[2] * 40L + holdsOk * 100L;
    stop_track();
    accuracy = total ? (int)(pts / total) : 0;
    grade = accuracy >= 95 ? 5 : accuracy >= 88 ? 4 : accuracy >= 78 ? 3 : accuracy >= 65 ? 2 : 1;
    avgDev = devN ? (int)(devSum / devN) : 0;
    fullCombo = !failed && judged[J_DANEBEN] == 0 && holdsOk == holdsAll;
    newRecord = 0;
    if (!failed) {
        if (score > save.best[sel][diff]) {
            save.best[sel][diff] = score;
            newRecord = 1;
        }
        if (grade > save.grade[sel][diff]) save.grade[sel][diff] = (u_char)grade;
        if (fullCombo) save.full[sel][diff] = 1;
        save_write();
        sfx(newRecord ? &sndRecord : &sndClear);
    } else {
        sfx(&sndFail);
    }
    state = ST_RESULT;
    stateT = 0;
}

/* ---- Bildschirme ---- */
static void title_draw(void)
{
    long tm = clock_ms();
    scene_draw(tm, songs[0].bpm, 1, 0);
    rspr(&texLogo, 160, 64, 0, 0, 256, 64, 0, 4096, 0, 128, 128, 128, Z_HUD);
    lines(25);
    center("X = AUSWAHL   PFEILE = AENDERN");
}

static void select_draw(void)
{
    char buf[40], *p;
    int i, d, x;
    const Song *s = &songs[sel];
    scene_draw(clock_ms(), s->bpm, 1, 0);
    lines(1);
    center("SIGNAL WAEHLEN");
    lines(1);
    for (i = 0; i < SONGS; i++) {                      /* Zeilen 3, 5, 7 */
        long ms = songs[i].steps * 15000L / songs[i].bpm;
        FntPrint(gfx_text_debug(), " %s %s", i == sel ? ">" : " ", songs[i].name);
        for (d = 0; songs[i].name[d]; d++) ;
        for (; d < 17; d++) FntPrint(gfx_text_debug(), " ");
        p = num(buf, songs[i].bpm, 0);
        *p++ = ' '; *p++ = 'B'; *p++ = 'P'; *p++ = 'M'; *p++ = ' '; *p++ = ' ';
        p = num(p, ms / 60000, 0);
        *p++ = ':';
        num(p, (ms / 1000) % 60, 2);
        FntPrint(gfx_text_debug(), "%s\n\n", buf);
    }
    lines(2);
    center(s->info);                                   /* Zeile 11 */
    lines(1);
    center(diff == 0 ? "<  LEICHT  >" : diff == 1 ? "<  NORMAL  >" : "<  SCHWER  >");   /* Zeile 13 */
    lines(4);
    if (save.best[sel][diff]) {                        /* Zeile 18 */
        num(buf, save.best[sel][diff], 7);
        FntPrint(gfx_text_debug(), "         REKORD %s\n\n", buf);
        center(save.full[sel][diff] ? "ALLES GETROFFEN" : "");
    } else {
        center("NOCH NICHT GESPIELT");
        lines(2);
    }
    lines(2);
    center("X = LOS   KREIS = ZURUECK");               /* Zeile 23 */
    /* Schwierigkeit als Sterne, beste Note neben dem Rekord */
    x = 160 - 5 * 13;
    for (i = 0; i < 10; i++)
        spr(&texSprites, x + i * 13, 134, S_STAR_U + (i < s->level[diff] ? 0 : S_STAR_W), S_STAR_V, S_STAR_W, S_STAR_H, 0, 128, Z_HUD);
    if (save.grade[sel][diff])
        rspr(&texSprites, 262, 172, S_GRADE_U + (5 - save.grade[sel][diff]) * S_GRADE_W, S_GRADE_V, S_GRADE_W, S_GRADE_H, 0, 2400, 0, 128, 128, 128, Z_HUD);
    gfx_rect_alpha(24, 26, 272, 190, 10, 6, 30, Z_BANNER);
    gfx_rect(24, 38 + sel * 16, 272, 12, 60, 40, 120, Z_BANNER + 1);
}

static void play_draw(void)
{
    int i;
    int mood = mood_now(t);
    scene_draw(t, song->bpm, mood, 1);
    for (i = first; i < count; i++) {
        const Note *n = &notes[i];
        long dt = step_ms(n->step) - t;
        if (dt > approach) break;
        if (n->len) hold_draw(n->lane, dt, step_ms(n->step + n->len) - t, nstate[i]);
        if (nstate[i] == N_WAIT || nstate[i] == N_MISS) note_draw(n->lane, dt);
    }
    /* verpasste Noten fallen noch ein Stueck weiter (die liegen vor "first") */
    for (i = first - 1; i >= 0 && i > first - 12; i--) {
        long dt = step_ms(notes[i].step) - t;
        if (nstate[i] == N_MISS) note_draw(notes[i].lane, dt);
    }
    targets_draw();
    fx_draw();
    if (resumeT == 0) {
        judge_draw();
        combo_draw();
    }
    hud_draw();
    if (bannerT > 0) {                       /* Name des Lieds ueber der Strasse, unter dem Pulsar */
        lines(8);
        center(song->name);
        lines(1);
        center(diff == 0 ? "LEICHT" : diff == 1 ? "NORMAL" : "SCHWER");
    }
    if (resumeT > 0) {   /* Countdown nach der Pause */
        int n = resumeT / 30 + 1;
        rspr(&texSprites, 160, 112, S_BIGDIG_U + n * S_BIGDIG_W, S_BIGDIG_V, S_BIGDIG_W, S_BIGDIG_H, 0, 4096 * 2 + (resumeT % 30) * 200, 0, 128, 128, 128, Z_HUD);
    }
}

static void result_draw(void)
{
    static const int u[4] = { W_PERFEKT_U, W_GUT_U, W_OK_U, W_DANEBEN_U };
    static const int v[4] = { W_PERFEKT_V, W_GUT_V, W_OK_V, W_DANEBEN_V };
    static const int w[4] = { W_PERFEKT_W, W_GUT_W, W_OK_W, W_DANEBEN_W };
    char buf[40], *p;
    int i;
    /* Textzeile n liegt bei y = 16 + 8 * n (Zeile 0 bis 25); Zeilen direkt untereinander
     * beruehren sich, deshalb steht zwischen zwei Textzeilen immer eine Leerzeile */
    scene_draw(clock_ms(), song->bpm, 0, 0);
    lines(1);
    center(song->name);                                /* Zeile 1 */
    lines(1);
    center(diff == 0 ? "LEICHT" : diff == 1 ? "NORMAL" : "SCHWER");
    if (failed) {
        lines(2);
        center("SIGNAL VERLOREN");                     /* Zeile 6 */
        lines(1);
        center("DIE VERBINDUNG IST ABGERISSEN");
        lines(3);
    } else {
        rspr(&texSprites, 160, 76, S_GRADE_U + (5 - grade) * S_GRADE_W, S_GRADE_V, S_GRADE_W, S_GRADE_H, 0,
             stateT < 20 ? 4096 * 3 - stateT * 400 : 4096, 0, 128, 128, 128, Z_HUD);
        lines(8);
    }
    num(buf, score, 7);                                /* Zeile 12 */
    FntPrint(gfx_text_debug(), "        PUNKTE %s%s\n", buf, newRecord ? "  REKORD!" : "");
    lines(6);                                          /* Platz fuer die Bewertungen */
    p = num(buf, bestCombo, 0);                        /* Zeile 19 */
    for (i = (int)(p - buf); i < 6; i++) *p++ = ' ';
    *p = 0;
    FntPrint(gfx_text_debug(), "     COMBO %s", buf);
    p = num(buf, holdsOk, 0);
    *p++ = '/';
    num(p, holdsAll, 0);
    FntPrint(gfx_text_debug(), "GEHALTEN %s\n\n", buf);
    num(buf, accuracy, 0);                             /* Zeile 21 */
    FntPrint(gfx_text_debug(), "     GENAUIGKEIT %s PROZENT\n\n", buf);
    if (fullCombo) center("ALLES GETROFFEN!");         /* Zeile 23 */
    else if (cardMsgT > 0 && cardMsg != CARD_OK) center(card_message(cardMsg));
    else if (devN >= 10 && (avgDev > 15 || avgDev < -15)) {   /* Hinweis zum Versatz */
        num(buf, avgDev < 0 ? -avgDev : avgDev, 0);
        FntPrint(gfx_text_debug(), "   IM SCHNITT %s MS ZU %s\n", buf, avgDev > 0 ? "SPAET" : "FRUEH");
    } else lines(1);
    lines(1);
    if (stateT > 60) center("X = WEITER");             /* Zeile 25 */
    /* die vier Bewertungen mit Anzahl, zwei Spalten (zwischen Zeile 12 und 19) */
    for (i = 0; i < 4; i++) {
        int x = i < 2 ? 34 : 166, y = 125 + (i % 2) * 20;
        spr(&texSprites, x, y, u[i], v[i], w[i], 18, 0, 128, Z_HUD);
        digits_draw(x + 92, y + 1, judged[i], 3, Z_HUD);
    }
    gfx_rect_alpha(24, 14, 272, 214, 10, 6, 30, Z_BANNER);
}

static void help_draw(void)
{
    int k;
    scene_draw(clock_ms(), songs[0].bpm, 0, 0);
    lines(1);
    center("STEUERUNG");
    lines(9);
    center("DRUECKEN, WENN DIE NOTE ANKOMMT.");        /* Zeile 11 */
    lines(1);
    center("LANGE NOTEN GEDRUECKT HALTEN.");
    lines(1);
    center("JE GENAUER, DESTO MEHR PUNKTE.");
    lines(1);
    center("AB 20ER COMBO ZAEHLT ALLES MEHR.");
    lines(1);
    center("ZU VIELE FEHLER: SIGNAL WEG.");           /* Zeile 19 */
    lines(2);
    center("START = PAUSE   X = ZURUECK");
    for (k = 0; k < 4; k++) {
        int x = 160 + laneOff[k];
        rspr(&texSprites, x, 56, S_NOTE_U + k * S_NOTE_W, S_NOTE_V, S_NOTE_W, S_NOTE_H, 0, 4096, 0, laneCol[k][0] >> 1, laneCol[k][1] >> 1, laneCol[k][2] >> 1, Z_HUD);
        spr(&texSprites, x - 14, 78, S_DPAD_U + k * S_DPAD_W, S_DPAD_V, S_DPAD_W, S_DPAD_H, 0, 128, Z_HUD);
        spr(&texSprites, x + 1, 76, S_BTN_U + k * S_BTN_W, S_BTN_V, S_BTN_W, S_BTN_H, 0, 128, Z_HUD);
    }
    gfx_rect_alpha(24, 14, 272, 214, 10, 6, 30, Z_BANNER);
}

/* ---- Versatz messen: die Klick-Spur laeuft mit 120 BPM, man drueckt X auf jeden Klick ---- */
#define CALIB_TAPS 12
static int taps[CALIB_TAPS], ntaps, calibResult;

static void calib_start(void)
{
    ntaps = 0;
    playingTrack = -1;
    play_track(3, 1);
    state = ST_CALIB;
    stateT = 0;
}

static int median(int *a, int n)
{
    int i, j, tmp;
    for (i = 1; i < n; i++) for (j = i; j > 0 && a[j - 1] > a[j]; j--) { tmp = a[j]; a[j] = a[j - 1]; a[j - 1] = tmp; }
    return a[n / 2];
}

static void calib_update(void)
{
    long tm = clock_ms();
    if (ntaps < CALIB_TAPS && tm > 1500 && pad_pressed(0, PADRdown)) {
        long d = tm - ((tm + 250) / 500) * 500;          /* Abstand zum naechsten Klick */
        taps[ntaps++] = (int)d;
        if (ntaps == CALIB_TAPS) {
            int tmp[CALIB_TAPS], i;
            for (i = 0; i < CALIB_TAPS; i++) tmp[i] = taps[i];
            calibResult = median(tmp, CALIB_TAPS);
            sfx(&sndSelect);
        }
    } else if (ntaps == CALIB_TAPS && pad_pressed(0, PADRdown)) {
        int r = calibResult < 0 ? (calibResult - 5) / 10 : (calibResult + 5) / 10;
        offsetSel = r < -20 ? -20 : r > 20 ? 20 : r;
        save_write();
        sfx(&sndSelect);
        stop_track();
        state = ST_TITLE;
    }
    if (pad_pressed(0, PADRright)) {
        stop_track();
        state = ST_TITLE;
    }
}

static void calib_draw(void)
{
    char buf[16], *p;
    int i;
    scene_draw(0, 120, 0, 0);                          /* bewusst ohne Takt: nur hinhoeren */
    lines(1);
    center("VERSATZ MESSEN");
    lines(2);
    center("DRUECKE X GENAU AUF JEDEN KLICK.");       /* Zeile 4 */
    lines(1);
    center("NUR HINHOEREN, NICHT HINSEHEN!");
    lines(7);
    if (ntaps < CALIB_TAPS) {                          /* Zeile 14 */
        num(buf, CALIB_TAPS - ntaps, 0);
        FntPrint(gfx_text_debug(), "           NOCH %s MAL\n", buf);
        lines(2);
    } else {
        p = buf;
        if (calibResult > 0) *p++ = '+';
        num(p, calibResult, 0);
        FntPrint(gfx_text_debug(), "        ERGEBNIS %s MS\n\n", buf);
        center("X = UEBERNEHMEN");
    }
    lines(2);
    center("KREIS = ABBRECHEN");                       /* Zeile 19 */
    /* Skala -200 .. +200 ms mit einem Punkt pro Druck (zwischen Zeile 6 und 14) */
    gfx_rect(60, 98, 200, 2, 90, 90, 140, Z_HUD);
    gfx_rect(159, 90, 2, 18, 200, 200, 255, Z_HUD);
    for (i = 0; i < ntaps; i++) {
        int x = 160 + taps[i] / 2;
        if (x < 60) x = 60;
        if (x > 258) x = 258;
        gfx_rect(x - 1, 92 + (i % 3) * 4, 3, 3, 255, 200, 90, Z_HUD);
    }
    gfx_rect_alpha(24, 14, 272, 214, 10, 6, 30, Z_BANNER);
}

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_SPRITES, &texSprites);
    gfx_load_tim((u_long *)ASSET_NEBULA, &texNebula);
    gfx_load_tim((u_long *)ASSET_HORIZON, &texHorizon);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_BEEP, &sndBeep);
    sound_load_vag((u_char *)ASSET_FANFARE, &sndClear);
    sound_load_vag((u_char *)ASSET_GAMEOVER, &sndFail);
    sound_load_vag((u_char *)ASSET_STAR, &sndRecord);
}

static void offset_names(void)
{
    int i;
    for (i = 0; i < 41; i++) {
        char *p = offBuf[i];
        int v = (i - 20) * 10;
        if (v > 0) *p++ = '+';
        p = num(p, v, 0);
        *p++ = ' ';
        *p++ = 'M';
        *p++ = 'S';
        *p = 0;
        offNames[i] = offBuf[i];
    }
}

int main(void)
{
    int i, k, steps, choice, prevSel = -1, selIdle = 0, optSpeed, optOffset;

    gfx_init(0);                         /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(0, 0, 0);
    pad_init();
    sound_init();
    music_init();
    card_init();
    load_assets();
    offset_names();
    save_load();
    stars_init();
    menu_init(&titleMenu, "", titleItems, 5, 76, 108, 168);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 112, 92, 96);
    state = ST_TITLE;
    optSpeed = speed;
    optOffset = offsetSel;

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 4) steps = 4;
        if (state != ST_PAUSE && !(state == ST_PLAY && resumeT > 0)) fakeClock += steps;
        for (i = 0; i < steps; i++) fx_update();
        frame += steps;
        stateT += steps;
        if (cardMsgT > 0) cardMsgT -= steps;

        switch (state) {
        case ST_TITLE:
            if (playingTrack != 0) play_track(0, 1);
            stars_update(1);
            choice = menu_update(&titleMenu);
            if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0) {
                if (speed != optSpeed || offsetSel != optOffset) {   /* geaenderte Einstellungen sichern */
                    optSpeed = speed;
                    optOffset = offsetSel;
                    save_write();
                }
                state = ST_SELECT;
                stateT = 0;
                prevSel = -1;
            }
            if (choice == 3) calib_start();
            if (choice == 4) { state = ST_HELP; stateT = 0; }
            if (state == ST_TITLE) {
                menu_draw(&titleMenu);
                title_draw();
            }
            break;

        case ST_SELECT:
            stars_update(1);
            if (pad_repeat(0, PADLup)) { sel = (sel + SONGS - 1) % SONGS; sfx(&sndMove); }
            if (pad_repeat(0, PADLdown)) { sel = (sel + 1) % SONGS; sfx(&sndMove); }
            if (pad_repeat(0, PADLleft) && diff > 0) { diff--; sfx(&sndMove); }
            if (pad_repeat(0, PADLright) && diff < 2) { diff++; sfx(&sndMove); }
            /* Hoerprobe: das gewaehlte Lied spielt, sobald der Cursor kurz stillsteht */
            if (sel != prevSel) { prevSel = sel; selIdle = 0; }
            if (++selIdle == 20 && playingTrack != sel) play_track(sel, 1);
            if (pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                stop_track();
                song_start();
                break;
            }
            if (pad_pressed(0, PADRright)) {
                sfx(&sndSelect);
                stop_track();
                state = ST_TITLE;
                break;
            }
            select_draw();
            break;

        case ST_PLAY:
            if (resumeT > 0) {                       /* Countdown, die Musik wartet noch */
                int before = resumeT / 30;
                resumeT -= steps;
                if (resumeT <= 0) { resumeT = 0; music_resume(); }
                else if (resumeT / 30 != before) sfx(&sndBeep);
            } else {
                t = clock_ms() - offsetSel * 10;
                for (k = 0; k < 4; k++) {
                    laneHeld[k] = pad_held(0, laneDpad[k] | laneFace[k]) ? 1 : 0;
                    if (pad_pressed(0, laneDpad[k] | laneFace[k])) press(k);
                }
                notes_update();
                if (bannerT > 0) bannerT -= steps;
                stars_update(mood_now(t));
                if (signal < 0) { failed = 1; song_end(); break; }
                if (first >= count && ((!noMusic && !music_playing()) || t > songMs)) { song_end(); break; }
                if (!noMusic && !music_playing() && t > 1000) { song_end(); break; }
                if (pad_pressed(0, PADstart)) {
                    music_pause();
                    pauseMenu.cursor = 0;
                    state = ST_PAUSE;
                    sfx(&sndSelect);
                }
            }
            play_draw();
            break;

        case ST_PAUSE:
            choice = menu_update(&pauseMenu);
            if (pauseMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == MENU_BACK || pad_pressed(0, PADstart)) {
                state = ST_PLAY;
                resumeT = 89;                        /* 3 - 2 - 1, dann weiter */
            } else if (choice == 1) {
                stop_track();
                song_start();
            } else if (choice == 2) {
                stop_track();
                state = ST_SELECT;
                prevSel = -1;
            }
            if (state == ST_PAUSE) {
                menu_draw(&pauseMenu);
                play_draw();
                gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_BANNER);
            }
            break;

        case ST_RESULT:
            stars_update(0);
            if (stateT > 60 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                state = ST_SELECT;
                prevSel = -1;
                break;
            }
            result_draw();
            break;

        case ST_CALIB:
            stars_update(0);
            calib_update();
            if (state == ST_CALIB) calib_draw();
            break;

        case ST_HELP:
            stars_update(0);
            if (stateT > 20 && pad_pressed(0, PADRdown | PADRright | PADstart)) {
                sfx(&sndSelect);
                state = ST_TITLE;
                break;
            }
            help_draw();
            break;
        }
        gfx_frame_end();
    }
    return 0;
}
