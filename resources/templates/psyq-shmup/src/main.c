/*
 * NORDWIND - Der eiserne Schwarm. Senkrecht scrollender Shoot'em-up fuer die PlayStation
 * (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Ein Schwarm aus Maschinen ist ueber den Norden hergefallen. Mit dem Jaeger "Moewe" fliegst du
 * die Kueste entlang und durch den Fjord bis zur Festung, in der der Kernturm den Schwarm lenkt.
 *
 * Zeigt, wie ein Shoot'em-up aufgebaut ist:
 *   - Boden als Text-Karte mit einer Hoehe pro Eckpunkt (stages.h). Welche Kachel zwischen
 *     vier Eckpunkten liegt, sucht das Spiel selbst aus ("Dual Grid"): 16 Kanten-Kacheln pro
 *     Hoehe reichen fuer jede Kuestenlinie
 *   - Angriffswellen als Tabelle: wann, welcher Gegner, auf welcher Bahn, wie viele
 *   - Geschuetze, Panzer und Kreuzer am Boden fahren mit dem Boden und zielen auf dich
 *   - Kugelmuster: gezielt, Faecher, Ring, Spirale, Vorhang; ein Vorrat fuer 240 Kugeln
 *   - Waffenstufen (Nadeln, schraege Schuesse, Lenkraketen), Fokus mit Viereck, Bomben
 *   - drei Bosse aus mehreren Teilen mit Phasen und Lebensbalken
 *   - Schatten der Flugzeuge, Wolken mit Halbtransparenz, Explosionen mit additivem Licht,
 *     Bildschirmwackeln, Aufblitzen bei Treffern
 *   - Medaillen-Kette, Extraleben, Bestenliste mit Namen auf der Memory Card
 *   - feste Logik-Schritte pro Bild (gfx_frame_vblanks): gleiches Tempo auch bei Rucklern
 *   - Musik als XA von der CD (Stufe und Boss), Soundeffekte als VAG
 *
 * Grafik: tools/gen-assets/shmup-art.js (schreibt auch atlas.h mit allen Bild-Positionen),
 * Karten und Wellen: tools/gen-assets/shmup-levels.js (schreibt stages.h).
 *
 * Steuerung: Steuerkreuz = fliegen, X = schiessen (halten = Dauerfeuer), Viereck halten =
 *            Fokus (langsamer, enger Faecher, Trefferpunkt sichtbar), Kreis = Bombe,
 *            START = Pause.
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
#include "stages.h"

/* ---- Bildschirm ------------------------------------------------------------------------------ */
#define PF_X      48                 /* Spielfeld: x 48..271, links und rechts die Anzeige   */
#define PF_W      224
#define PF_R      (PF_X + PF_W)
#define PF_CX     (PF_X + PF_W / 2)
#define MAP_X0    (PF_X - 8)         /* Bildschirm-x der Eckpunkt-Spalte 0                   */
#define PIX       16                 /* Festkomma: 16 = 1 Pixel                              */
#define MAP_MAX   256                /* Reihen pro Karte hoechstens                          */

/* ---- Tiefe in der Ordering Table (0 = ganz vorne) --------------------------------------------- */
#define Z_FADE     1
#define Z_HUD      2
#define Z_PANEL    3
#define Z_BANNER   4
#define Z_FLASH    5
#define Z_BULLET   6
#define Z_ITEM     7
#define Z_HITBOX   8
#define Z_PLAYER   9
#define Z_SHOT     10
#define Z_FX       11
#define Z_AIR      12
#define Z_BOSSAIR  13
#define Z_SMOKE    14
#define Z_CLOUD    15
#define Z_SHADOW   16
#define Z_BOSSGND  17
#define Z_GROUND   18
#define Z_GROUNDB  19
#define Z_DECAL    20
#define Z_DECO     21
#define Z_TILE_B   22
#define Z_TILE_A   23
#define Z_TILE_0   24

#define ABS(a)        ((a) < 0 ? -(a) : (a))
#define CLAMP(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))

/* ---- Spielwerte ------------------------------------------------------------------------------ */
#define SPEED         40     /* Spieler: 2,5 Pixel pro Bild                          */
#define SPEED_FOCUS   20     /* mit Viereck                                          */
#define FIRE_RATE     5      /* Bilder zwischen zwei Salven                          */
#define START_LIVES   3
#define START_BOMBS   3
#define MAX_BOMBS     5
#define MAX_POWER     3      /* 0 = zwei Nadeln ... 3 = alles                        */
#define INVULNERABLE  150    /* Bilder Schutz nach dem Wiedereinstieg                */
#define BOMB_TIME     100
#define HIT_R         2      /* Trefferpunkt des Spielers (Radius in Pixeln)         */

enum { ST_TITLE, ST_HELP, ST_SCORES, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_END, ST_NAME };
enum { PS_FLY, PS_DEAD, PS_ENTER };
enum { B_ORANGE, B_PINK, B_BLUE, B_RICE, B_BIG, B_BIGV };          /* Kugel-Arten   */
enum { SH_NEEDLE, SH_SIDE, SH_ORB };                               /* eigene Schuesse */
enum { FX_BOOM, FX_BLAST, FX_SMOKE, FX_RING, FX_POOF };

/* Eigenschaften der Gegner (Reihenfolge wie E_* in stages.h) */
typedef struct { u_char hw, hh; short hp; u_short score; u_char medals; } EnemyInfo;
static const EnemyInfo info[] = {
    {  7,  7,  2,  100, 0 },   /* E_DRONE   */
    {  7,  7,  3,  200, 0 },   /* E_DIVER   */
    {  7,  7, 14,  800, 1 },   /* E_SPINNER */
    { 14, 11, 40, 2000, 2 },   /* E_GUNSHIP */
    { 10, 10, 16, 1000, 0 },   /* E_CARRIER */
    {  7,  7,  8,  500, 1 },   /* E_TURRET  */
    {  7,  7, 10,  600, 1 },   /* E_TANK    */
    { 12, 28, 60, 5000, 3 },   /* E_CRUISER */
    {  7,  7,  4,  100, 0 },   /* E_CRATE   */
};

/* ---- Objekte --------------------------------------------------------------------------------- */
typedef struct {
    u_char on, kind, path, item;
    u_char flash, frame;
    short  hp, t, fire, a, a2;
    int    x, y;            /* Mitte in 1/16 Pixel; am Boden ist y eine Welt-Koordinate */
    int    vx, vy, x0;
} Enemy;
#define MAX_EN 40
static Enemy en[MAX_EN];

typedef struct { int x, y, vx, vy; short a; u_char on, kind; } Bullet;   /* Bildschirm, 1/16 */
#define MAX_BUL 240
static Bullet bul[MAX_BUL];

typedef struct { int x, y, vx, vy; short a; u_char on, kind; } Shot;
#define MAX_SHOTS 48
static Shot shots[MAX_SHOTS];

typedef struct { int x, y, vx, vy; short t; u_char on, kind; } Item;
#define MAX_ITEMS 64
static Item items[MAX_ITEMS];

typedef struct { int x, y, vx, vy; short t; u_char on, kind, ground; } Fx;
#define MAX_FX 48
static Fx fx[MAX_FX];

typedef struct { int x, y, vx, vy; u_char on, life, ground, r, g, b; } Part;
#define MAX_PARTS 96
static Part parts[MAX_PARTS];

typedef struct { short x, y; u_char kind; } Decal;    /* Krater am Boden (Pixel, Welt) */
#define MAX_DECALS 24
static Decal decals[MAX_DECALS];
static int nDecals;

typedef struct { int x, y, speed; u_char kind; } Cloud;
#define MAX_CLOUDS 6
static Cloud clouds[MAX_CLOUDS];
static int nClouds;

typedef struct { u_char kind, path, item, n, gap; short x, dx, t; } Spawner;
#define MAX_SPAWNERS 8
static Spawner spawners[MAX_SPAWNERS];

/* Bossteile: Lage zur Boss-Mitte, Leben, Trefferbox, Zielwinkel */
typedef struct { short ox, oy, hp, max, hw, hh, a; u_char on, flash, armour; } BossPart;
static struct {
    int on, kind, phase, t, dying, hpMax;
    int x, y;              /* Mitte, 1/16 Pixel, Bildschirm */
    int open;              /* Luke / Auge / Kern: 0 zu .. 16 offen */
    int spin;
    BossPart p[5];
    int n;
} boss;

static struct {
    int x, y;              /* Mitte, 1/16 Pixel */
    int state, t, inv, bank, fireT, orbT, focus, power;
} pl;

/* ---- Karte ----------------------------------------------------------------------------------- */
static u_char mapLv[MAP_MAX][MAP_W];      /* Hoehe pro Eckpunkt: 0, 1, 2          */
static u_char mapDeco[MAP_MAX][MAP_W];    /* Verzierung + 1 (0 = keine)           */
static int mapRows;
typedef struct { short row, col; char ch; } MapObj;
#define MAX_OBJS 96
static MapObj objs[MAX_OBJS];
static int nObjs, nextObj;
static const Wave *wave;

/* ---- Zustand --------------------------------------------------------------------------------- */
static int state = ST_TITLE, stateT, frame;
static int stage, diff = 1, startStage;
static int camY, camTop;                  /* camY in 1/16 Pixel, camTop in Pixeln     */
static int scroll;
static int shakeT, shX, shY;
static int lives, bombs, bombT, bombX, bombY, medal, killed, spawned, crateItem;
static long score, extendNext;
static int warnT, bossWarned, clearT, introT, bonusA, bonusB, ratio;
static int boomT, zapT;

static GfxTexture texTiles[3], texSprites, texBoss[3], texClouds, texPanel, texLogo;
static SoundSample sndZap, sndTink, sndExplode, sndBigBoom, sndBlast, sndAlarm, sndPower, sndPickup,
                   sndMedal, sndSpark, sndExtend, sndGameOver, sndMove, sndSelect;
static const XaTrack songStage = XATRACK_MUSIC;   /* aus assets.h */
static const XaTrack songBoss = XATRACK_BOSS;
static const XaTrack *song;

static const char *const stageNames[STAGES] = { "1 KUESTE", "2 FJORD", "3 FESTUNG" };
static const char *const diffNames[3] = { "LEICHT", "NORMAL", "SCHWER" };
static const MenuItem titleItems[] = {
    { "SPIELEN" },
    { "START", &startStage, 0, STAGES - 1, stageNames },
    { "SCHWIERIGKEIT", &diff, 0, 2, diffNames },
    { "REKORDE" },
    { "STEUERUNG" },
};
static const MenuItem pauseItems[] = { { "WEITER" }, { "STUFE NEU STARTEN" }, { "ZUM TITEL" } };
static Menu titleMenu, pauseMenu;

/* ---- Bestenliste auf der Memory Card --------------------------------------------------------- */
typedef struct { char name[4]; long score; short stage, diff; } Entry;
typedef struct { int version; Entry top[5]; } SaveData;
static SaveData save;
static const CardSave saveFile = { "BESLES-99999NORDWIND", "NORDWIND REKORDE", (u_long *)ASSET_ICON };
static int cardMsg, cardMsgT;
static int nameRank, namePos;
static char name[4];
static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .";

static u_long seed = 0x2468ace1;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }
static void sfx_quiet(const SoundSample *s) { sound_fx(s, 0x1400); }

/* Tempo von Kugeln je nach Schwierigkeit: 3/4, 4/4, 5/4 */
/* Kugeltempo: mit der Schwierigkeit und von Stufe zu Stufe etwas schneller
   (Stufe 1 NORMAL = 86 %, Stufe 3 NORMAL = 100 %, Stufe 3 SCHWER = 114 %) */
static int bspeed(int s) { return (s * (10 + 2 * diff + stage)) / 14; }

static int turn_to(int a, int target, int step)
{
    int d = ((target - a + 2048) & 4095) - 2048;
    if (d > step) d = step;
    if (d < -step) d = -step;
    return (a + d) & 4095;
}

/* ================================================================== Zeichnen */

/* Ausschnitt einer Textur; blend: 0 = deckend, 1 = halb durchsichtig, 2 = Licht (addieren).
   c = Helligkeit: 128 = Original, 255 = aufgehellt (Treffer), 0 = schwarz (Schatten) */
static void spr(const GfxTexture *t, int x, int y, int u, int v, int w, int h, int blend, int c, int z)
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
    setUV0(s, t->u + u, t->v + v);
    s->clut = t->clut;
    setRGB0(s, c, c, c);
    addPrim(gfx_ot() + z, s);
    /* SPRT hat keine eigene Texture Page: vorher setzen; Bits 5-6 = Mischmodus */
    setDrawTPage(tp, 0, 1, (t->tpage & ~0x60) | (blend == 2 ? 0x20 : 0));
    addPrim(gfx_ot() + z, tp);
}

/* gedreht und vergroessert um die Mitte (cx, cy): rot 4096 = 360 Grad, scale 4096 = 1 */
static void rspr(const GfxTexture *t, int cx, int cy, int u, int v, int w, int h, int rot, int scale,
                 int blend, int r, int g, int b, int z)
{
    POLY_FT4 *p;
    int hw = (w * scale) >> 13, hh = (h * scale) >> 13;
    int ca = icos(rot), sa = isin(rot);
    int ax = (hw * ca) >> 12, ay = (hw * sa) >> 12;       /* halbe Breite, gedreht */
    int bx = (-hh * sa) >> 12, by = (hh * ca) >> 12;      /* halbe Hoehe, gedreht  */
    int m = hw + hh;
    if (cx + m < 0 || cx - m >= GFX_SCREEN_W || cy + m < 0 || cy - m >= GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    if (blend) setSemiTrans(p, 1);
    setXY4(p, cx - ax - bx, cy - ay - by, cx + ax - bx, cy + ay - by,
              cx - ax + bx, cy - ay + by, cx + ax + bx, cy + ay + by);
    setUV4(p, t->u + u, t->v + v, t->u + u + w - 1, t->v + v,
              t->u + u, t->v + v + h - 1, t->u + u + w - 1, t->v + v + h - 1);
    p->tpage = (t->tpage & ~0x60) | (blend == 2 ? 0x20 : 0);
    p->clut  = t->clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}

/* Schatten eines Flugzeugs: dasselbe Bild schwarz und halb durchsichtig, versetzt */
static void shadow(int x, int y, int u, int v, int w, int h)
{
    spr(&texSprites, x + 10, y + 14, u, v, w, h, 1, 0, Z_SHADOW);
}

/* Rechteck, das Licht addiert (Bomben-Blitz) */
static void light_rect(int x, int y, int w, int h, int r, int g, int b, int z)
{
    TILE *t;
    DR_TPAGE *tp;
    t  = (TILE *)gfx_alloc(sizeof(TILE));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

static void digits(int x, int y, long value, int n, int z)   /* n Stellen, mit fuehrenden Nullen */
{
    int i;
    for (i = n - 1; i >= 0; i--) {
        spr(&texSprites, x + i * S_DIGIT_W, y, S_DIGIT_U + (int)(value % 10) * S_DIGIT_W, S_DIGIT_V,
            S_DIGIT_W, S_DIGIT_H, 0, 128, z);
        value /= 10;
    }
}

/* Zahl als Text, mit width > 0 auf so viele Stellen mit Nullen aufgefuellt */
static char *num(char *p, long v, int width)
{
    char tmp[12];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v > 0 && n < 11);
    while (n < width) tmp[n++] = '0';
    while (n > 0) *p++ = tmp[--n];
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

/* ================================================================== Karte */

static void map_load(int n)
{
    const Stage *st = &stages[n];
    int r, x, lv, ended;
    char c;
    mapRows = st->rows > MAP_MAX ? MAP_MAX : st->rows;
    nObjs = 0;
    for (r = 0; r < mapRows; r++) {
        const char *row = st->map[r];
        lv = 0;
        ended = 0;
        for (x = 0; x < MAP_W; x++) {
            c = ended ? 0 : row[x];
            if (!c) ended = 1;
            mapDeco[r][x] = 0;
            if (c == '.') lv = 0;
            else if (c == ',') lv = 1;
            else if (c == '#') lv = 2;
            else if (c >= 'a' && c < 'a' + T_DECO_N) mapDeco[r][x] = (u_char)(c - 'a' + 1);
            else if (c && nObjs < MAX_OBJS) {          /* Gegner: Hoehe vom linken Nachbarn */
                objs[nObjs].row = (short)r;
                objs[nObjs].col = (short)x;
                objs[nObjs].ch = c;
                nObjs++;
            }
            mapLv[r][x] = (u_char)lv;
        }
    }
}

static void tile16(u_long *ot, const GfxTexture *t, int idx, int x, int y)
{
    SPRT_16 *s = (SPRT_16 *)gfx_alloc(sizeof(SPRT_16));
    if (!s) return;
    setSprt16(s);
    setXY0(s, x, y);
    setUV0(s, t->u + (idx & 7) * 16, t->v + (idx >> 3) * 16);
    s->clut = t->clut;
    setRGB0(s, 128, 128, 128);
    addPrim(ot, s);
}

static void tpage_last(u_long *ot, const GfxTexture *t)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, t->tpage);
    addPrim(ot, tp);           /* zuletzt eingefuegt = zuerst ausgefuehrt */
}

/* Boden: jede Kachel liegt zwischen vier Eckpunkten. Maske = welche Ecken mindestens Hoehe 1
   (bzw. 2) haben: 1 oben links, 2 oben rechts, 4 unten links, 8 unten rechts. Erst der Grund,
   darueber die mittlere Hoehe, darueber die obere - jeweils nur, wo sie zu sehen ist. */
static void ground_draw(void)
{
    const GfxTexture *t = &texTiles[stage];
    u_long *ot0 = gfx_ot() + Z_TILE_0, *otA = gfx_ot() + Z_TILE_A, *otB = gfx_ot() + Z_TILE_B;
    u_long *otD = gfx_ot() + Z_DECO;
    int j0 = camTop >> 4, oy = -(camTop & 15) + shY;
    int i, j, row, m1, m2, alt, x, y;
    const u_char *a, *b;

    for (j = 0; j < 16; j++) {
        row = j0 + j;
        if (row < 0 || row + 1 >= mapRows) continue;
        a = mapLv[row];
        b = mapLv[row + 1];
        y = oy + j * 16;
        for (i = 0; i < MAP_W - 1; i++) {
            m1 = (a[i] >= 1) | ((a[i + 1] >= 1) << 1) | ((b[i] >= 1) << 2) | ((b[i + 1] >= 1) << 3);
            m2 = (a[i] == 2) | ((a[i + 1] == 2) << 1) | ((b[i] == 2) << 2) | ((b[i + 1] == 2) << 3);
            alt = (i * 7 + row * 13) % 5 == 0;     /* ab und zu die zweite volle Kachel */
            x = MAP_X0 + i * 16 + shX;
            if (m1 != 15) tile16(ot0, t, T_BASE + ((i + row * 3) & 3), x, y);
            if (m1 && m2 != 15) tile16(otA, t, T_A + (m1 == 15 && alt ? 0 : m1), x, y);
            if (m2) tile16(otB, t, T_B + (m2 == 15 && alt ? 0 : m2), x, y);
        }
    }
    /* Verzierungen sitzen mittig auf einem Eckpunkt */
    for (j = -1; j < 17; j++) {
        row = j0 + j;
        if (row < 0 || row >= mapRows) continue;
        for (i = 0; i < MAP_W; i++) {
            if (!mapDeco[row][i]) continue;
            tile16(otD, t, T_DECO + mapDeco[row][i] - 1, MAP_X0 + i * 16 - 8 + shX, oy + j * 16 - 8);
        }
    }
    tpage_last(ot0, t);
    tpage_last(otA, t);
    tpage_last(otB, t);
    tpage_last(otD, t);
}

/* ================================================================== Effekte */

static void particle(int x, int y, int vx, int vy, int life, int ground, int r, int g, int b)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (p->on) continue;
        p->on = 1;
        p->x = x;
        p->y = y;
        p->vx = vx;
        p->vy = vy;
        p->life = (u_char)life;
        p->ground = (u_char)ground;
        p->r = (u_char)r;
        p->g = (u_char)g;
        p->b = (u_char)b;
        return;
    }
}

static void debris(int x, int y, int n, int ground)
{
    int i, a, s;
    for (i = 0; i < n; i++) {
        a = rnd(4096);
        s = 16 + rnd(40);
        if (i & 1) particle(x, y, (icos(a) * s) >> 12, (isin(a) * s) >> 12, 16 + rnd(20), ground, 255, 160 + rnd(90), 60);
        else particle(x, y, (icos(a) * s) >> 12, (isin(a) * s) >> 12, 20 + rnd(20), ground, 110, 116, 130);
    }
}

static void fx_new(int kind, int x, int y, int ground)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fx[i];
        if (f->on) continue;
        f->on = 1;
        f->kind = (u_char)kind;
        f->x = x;
        f->y = y;
        f->vx = f->vy = 0;
        if (kind == FX_SMOKE) {
            f->vx = rnd(9) - 4;
            f->vy = -6 - rnd(6);
        }
        f->t = 0;
        f->ground = (u_char)ground;
        return;
    }
}

static void boom(int x, int y, int big, int ground)
{
    fx_new(big ? FX_BLAST : FX_BOOM, x, y, ground);
    debris(x, y, big ? 14 : 6, ground);
    if (big) {
        fx_new(FX_RING, x, y, ground);
        shakeT = shakeT > 12 ? shakeT : 12;
    }
    if (!boomT) {
        sfx(big ? &sndBigBoom : &sndExplode);
        boomT = 4;
    }
}

static void decal_new(int x, int y, int kind)    /* Pixel, Welt */
{
    Decal *d = &decals[nDecals % MAX_DECALS];
    d->x = (short)x;
    d->y = (short)y;
    d->kind = (u_char)kind;
    nDecals++;
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fx[i];
        if (!f->on) continue;
        f->t++;
        f->x += f->vx;
        f->y += f->vy;
        if ((f->kind == FX_BOOM && f->t >= 16) || (f->kind == FX_BLAST && f->t >= 24) ||
            (f->kind == FX_SMOKE && f->t >= 40) || (f->kind == FX_RING && f->t >= 20) ||
            (f->kind == FX_POOF && f->t >= 10))
            f->on = 0;
    }
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->on) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->vx -= p->vx >> 3;          /* bremsen */
        p->vy -= p->vy >> 3;
        if (--p->life == 0) p->on = 0;
    }
}

static void fx_draw(void)
{
    int i, x, y, s, c;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fx[i];
        if (!f->on) continue;
        x = (f->x >> 4) + shX;
        y = ((f->ground ? f->y - camY : f->y) >> 4) + shY;
        switch (f->kind) {
        case FX_BOOM:
            spr(&texSprites, x - 8, y - 8, S_BOOM_U + (f->t >> 2) * 16, S_BOOM_V, 16, 16, 2, 128, Z_FX);
            break;
        case FX_BLAST:
            spr(&texSprites, x - 16, y - 16, S_BLAST_U + (f->t / 6) * 32, S_BLAST_V, 32, 32, 2, 128, Z_FX);
            break;
        case FX_SMOKE:
            c = 100 - f->t * 2;
            spr(&texSprites, x - 8, y - 8, S_SMOKE_U + (f->t > 20 ? 16 : 0), S_SMOKE_V, 16, 16, 1, c, Z_SMOKE);
            break;
        case FX_RING:   /* Druckwelle: Ring waechst und verblasst */
            s = 2048 + f->t * 600;
            c = 255 - f->t * 12;
            rspr(&texSprites, x, y, S_RING_U, S_RING_V, 32, 32, 0, s, 2, c, c * 3 / 4, c / 2, Z_FX);
            break;
        case FX_POOF:
            c = 200 - f->t * 18;
            rspr(&texSprites, x, y, S_GLOW_U, S_GLOW_V, 32, 32, 0, 1400, 2, c / 2, c, c, Z_FX);
            break;
        }
    }
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->on) continue;
        x = (p->x >> 4) + shX;
        y = ((p->ground ? p->y - camY : p->y) >> 4) + shY;
        if (x < PF_X || x >= PF_R || y < 0 || y >= GFX_SCREEN_H) continue;
        gfx_rect(x, y, 2, 2, p->r, p->g, p->b, Z_FX);
    }
}

static void decals_draw(void)
{
    int i, n = nDecals < MAX_DECALS ? nDecals : MAX_DECALS, y;
    for (i = 0; i < n; i++) {
        y = decals[i].y - camTop;
        if (y < -16 || y > GFX_SCREEN_H + 16) continue;
        spr(&texSprites, decals[i].x - 8 + shX, y - 8 + shY, decals[i].kind ? S_WRECK_U : S_CRATER_U, S_CRATER_V,
            16, 16, 0, 128, Z_DECAL);
    }
}

static void clouds_init(int n)
{
    int i;
    nClouds = n > MAX_CLOUDS ? MAX_CLOUDS : n;
    for (i = 0; i < nClouds; i++) {
        clouds[i].x = (PF_X + rnd(PF_W)) * PIX;
        clouds[i].y = (rnd(GFX_SCREEN_H + 160) - 80) * PIX;
        clouds[i].speed = 14 + rnd(10);
        clouds[i].kind = (u_char)(i & 1);
    }
}

static void clouds_update(void)
{
    int i;
    for (i = 0; i < nClouds; i++) {
        clouds[i].y += clouds[i].speed + scroll;     /* hoeher als der Boden: zieht schneller */
        if (clouds[i].y > (GFX_SCREEN_H + 80) * PIX) {
            clouds[i].y = -80 * PIX;
            clouds[i].x = (PF_X + rnd(PF_W)) * PIX;
        }
    }
}

static void clouds_draw(void)
{
    int i;
    for (i = 0; i < nClouds; i++)
        rspr(&texClouds, (clouds[i].x >> 4) + shX, (clouds[i].y >> 4) + shY, C_CLOUD_U + clouds[i].kind * 64,
             C_CLOUD_V, 64, 64, 0, 8192, 1, 128, 128, 128, Z_CLOUD);
}

/* ================================================================== Kugeln der Gegner */

static void fire(int x, int y, int a, int speed, int kind)
{
    int i;
    if (pl.state == PS_DEAD || bombT) return;
    for (i = 0; i < MAX_BUL; i++) {
        Bullet *b = &bul[i];
        if (b->on) continue;
        b->on = 1;
        b->kind = (u_char)kind;
        b->x = x;
        b->y = y;
        b->a = (short)(a & 4095);
        b->vx = (icos(a) * bspeed(speed)) >> 12;
        b->vy = (isin(a) * bspeed(speed)) >> 12;
        return;
    }
}

static int aim(int x, int y)
{
    return ratan2(pl.y - y, pl.x - x);
}

/* n Kugeln als Faecher um den Winkel a */
static void fan(int x, int y, int a, int n, int spread, int speed, int kind)
{
    int i;
    for (i = 0; i < n; i++) fire(x, y, a + (i * 2 - (n - 1)) * spread / 2, speed, kind);
}

static void ring(int x, int y, int n, int offset, int speed, int kind)
{
    int i;
    for (i = 0; i < n; i++) fire(x, y, offset + i * 4096 / n, speed, kind);
}

static void bullets_clear(int toSparks);

static void bullets_update(void)
{
    int i, dx, dy, r;
    for (i = 0; i < MAX_BUL; i++) {
        Bullet *b = &bul[i];
        if (!b->on) continue;
        b->x += b->vx;
        b->y += b->vy;
        if (b->x < (PF_X - 8) * PIX || b->x > (PF_R + 8) * PIX || b->y < -8 * PIX || b->y > (GFX_SCREEN_H + 8) * PIX) {
            b->on = 0;
            continue;
        }
        if (pl.state != PS_FLY || pl.inv) continue;
        r = ((b->kind >= B_BIG ? 5 : 2) + HIT_R) * PIX;   /* etwas kleiner als das Bild: das fuehlt sich fair an */
        dx = b->x - pl.x;
        dy = b->y - pl.y;
        if (ABS(dx) < r && ABS(dy) < r && dx * dx + dy * dy < r * r) {
            b->on = 0;
            pl.state = PS_DEAD;      /* getroffen: player_update kuemmert sich um den Rest */
            pl.t = 0;
        }
    }
}

static void bullets_draw(void)
{
    u_long *ot = gfx_ot() + Z_BULLET;
    int i, x, y;
    SPRT_8 *s;
    SPRT_16 *s16;
    for (i = 0; i < MAX_BUL; i++) {
        Bullet *b = &bul[i];
        if (!b->on) continue;
        x = (b->x >> 4) + shX;
        y = (b->y >> 4) + shY;
        if (b->kind == B_RICE) {      /* laenglich: in Flugrichtung drehen */
            rspr(&texSprites, x, y, S_RICE_U, S_RICE_V, 8, 8, b->a - 1024, 4096, 0, 128, 128, 128, Z_BULLET);
        } else if (b->kind >= B_BIG) {
            s16 = (SPRT_16 *)gfx_alloc(sizeof(SPRT_16));
            if (!s16) break;
            setSprt16(s16);
            setXY0(s16, x - 8, y - 8);
            setUV0(s16, texSprites.u + S_BIG_U + (b->kind - B_BIG) * 16, texSprites.v + S_BIG_V);
            s16->clut = texSprites.clut;
            setRGB0(s16, 128, 128, 128);
            addPrim(ot, s16);
        } else {
            s = (SPRT_8 *)gfx_alloc(sizeof(SPRT_8));
            if (!s) break;
            setSprt8(s);
            setXY0(s, x - 4, y - 4);
            setUV0(s, texSprites.u + S_BULLET_U + b->kind * 8, texSprites.v + S_BULLET_V);
            s->clut = texSprites.clut;
            setRGB0(s, 128, 128, 128);
            addPrim(ot, s);
        }
    }
    tpage_last(ot, &texSprites);
}

/* ================================================================== Gegenstaende */

static void item_new(int kind, int x, int y)
{
    int i;
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &items[i];
        if (it->on) continue;
        it->on = 1;
        it->kind = (u_char)kind;
        it->x = x;
        it->y = y;
        it->vx = kind == I_MEDAL ? rnd(33) - 16 : 0;
        it->vy = kind == I_MEDAL ? -24 - rnd(16) : -16;   /* erst ein kleiner Hopser nach oben */
        it->t = 0;
        return;
    }
}

static void bullets_clear(int toSparks)
{
    int i;
    for (i = 0; i < MAX_BUL; i++) {
        if (!bul[i].on) continue;
        if (toSparks) item_new(I_SPARK, bul[i].x, bul[i].y);
        else fx_new(FX_POOF, bul[i].x, bul[i].y, 0);
        bul[i].on = 0;
    }
}

static void add_score(long n)
{
    score += n;
    if (score >= extendNext) {      /* Extraleben bei 100000, 300000, 500000 ... */
        extendNext += 200000;
        if (lives < 9) lives++;
        sfx(&sndExtend);
    }
}

static void item_collect(Item *it)
{
    it->on = 0;
    switch (it->kind) {
    case I_POWER:
        if (pl.power < MAX_POWER) pl.power++;
        else add_score(5000);
        sfx(&sndPower);
        break;
    case I_BOMB:
        if (bombs < MAX_BOMBS) bombs++;
        else add_score(5000);
        sfx(&sndPickup);
        break;
    case I_LIFE:
        if (lives < 9) lives++;
        sfx(&sndExtend);
        break;
    case I_MEDAL:                   /* jede Medaille ist 100 mehr wert, bis 1000 */
        add_score(medal);
        if (medal < 1000) medal += 100;
        sfx_quiet(&sndMedal);
        break;
    case I_SPARK:
        add_score(10);
        if (!(frame & 3)) sfx_quiet(&sndSpark);
        break;
    }
}

static void items_update(void)
{
    int i, dx, dy, d, magnet = pl.state == PS_FLY && pl.y < 72 * PIX;   /* oben sammelt alles ein */
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &items[i];
        if (!it->on) continue;
        it->t++;
        dx = pl.x - it->x;
        dy = pl.y - it->y;
        d = ABS(dx) + ABS(dy);
        if (pl.state == PS_FLY && (it->kind == I_SPARK || magnet || d < 40 * PIX) && it->t > 10) {
            int a = ratan2(dy, dx), s = it->kind == I_SPARK ? 96 : 80;
            it->vx = (icos(a) * s) >> 12;
            it->vy = (isin(a) * s) >> 12;
        } else if (it->kind == I_SPARK) {
            it->vy = 0;
        } else {
            if (it->vy < (it->kind == I_MEDAL ? 20 : 10)) it->vy += 1;   /* sinkt langsam */
            it->vx -= it->vx >> 4;
        }
        it->x += it->vx;
        it->y += it->vy;
        if (it->kind <= I_LIFE) it->x += isin(it->t * 40) >> 10;   /* schaukelt */
        if (pl.state == PS_FLY && ABS(dx) < 14 * PIX && ABS(dy) < 14 * PIX) {
            item_collect(it);
            continue;
        }
        if (it->y > (GFX_SCREEN_H + 12) * PIX || it->x < (PF_X - 16) * PIX || it->x > (PF_R + 16) * PIX) {
            it->on = 0;
            if (it->kind == I_MEDAL) medal = 100;      /* verpasst: die Kette faengt neu an */
        }
    }
}

static void items_draw(void)
{
    int i, x, y, f;
    static const u_char spin[4] = { 0, 1, 2, 1 };
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &items[i];
        if (!it->on) continue;
        x = (it->x >> 4) + shX;
        y = (it->y >> 4) + shY;
        switch (it->kind) {
        case I_POWER: spr(&texSprites, x - 8, y - 8, S_ITEM_P_U, S_ITEM_P_V, 16, 16, 0, (frame & 8) ? 160 : 128, Z_ITEM); break;
        case I_BOMB:  spr(&texSprites, x - 8, y - 8, S_ITEM_B_U, S_ITEM_B_V, 16, 16, 0, (frame & 8) ? 160 : 128, Z_ITEM); break;
        case I_LIFE:  spr(&texSprites, x - 8, y - 8, S_ITEM_1UP_U, S_ITEM_1UP_V, 16, 16, 0, (frame & 8) ? 160 : 128, Z_ITEM); break;
        case I_MEDAL:
            f = spin[(frame >> 2) & 3];
            spr(&texSprites, x - 4, y - 4, S_SPARK_U + f * 8, S_SPARK_V, 8, 8, 0, 128, Z_ITEM);
            break;
        case I_SPARK:
            spr(&texSprites, x - 4, y - 4, S_SPARK_U + 16, S_SPARK_V, 8, 8, 2, 128, Z_ITEM);
            break;
        }
    }
}

/* ================================================================== Gegner */

static Enemy *enemy_new(int kind)
{
    int i;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        if (e->on) continue;
        e->on = 1;
        e->kind = (u_char)kind;
        e->path = 0;
        e->item = I_NONE;
        e->flash = 0;
        e->frame = 0;
        e->hp = info[kind].hp;
        e->t = 0;
        e->fire = (short)(40 + rnd(60));
        e->a = e->a2 = 1024;
        e->vx = e->vy = 0;
        spawned++;
        return e;
    }
    return 0;
}

static int is_ground(const Enemy *e) { return e->kind >= E_TURRET; }
static int screen_y(const Enemy *e) { return is_ground(e) ? e->y - camY : e->y; }

static void spawn_air(int kind, int path, int x, int item)
{
    Enemy *e = enemy_new(kind);
    if (!e) return;
    e->path = (u_char)path;
    e->item = (u_char)item;
    e->x = (PF_X + x) * PIX;
    e->y = (kind == E_GUNSHIP ? -24 : -16) * PIX;
    if (path == P_SIDE_L) { e->x = (PF_X - 14) * PIX; e->y = x * PIX; }
    if (path == P_SIDE_R) { e->x = (PF_R + 14) * PIX; e->y = x * PIX; }
    if (path == P_RISE) e->y = (GFX_SCREEN_H + 16) * PIX;
    e->x0 = e->x;
    e->vx = 40;                                       /* Tempo fuer die Kurven */
    /* nicht jede Drohne schiesst: LEICHT nur jede dritte, auf NORMAL in Stufe 1 zwei von dreien */
    if (kind == E_DRONE && ((diff == 0 && rnd(3)) || (diff == 1 && stage == 0 && rnd(3) == 0))) e->fire = -1;
}

static void spawn_ground(const MapObj *o)
{
    Enemy *e;
    int kind;
    switch (o->ch) {
    case 'T': kind = E_TURRET; break;
    case 'K': case 'L': case 'R': kind = E_TANK; break;
    case 'S': kind = E_CRUISER; break;
    case 'C': kind = E_CRATE; break;
    default: return;
    }
    e = enemy_new(kind);
    if (!e) return;
    e->x = (MAP_X0 + o->col * 16) * PIX;
    e->y = o->row * 16 * PIX;
    if (o->ch == 'K') e->vy = 6;
    if (o->ch == 'L') e->vx = -8;
    if (o->ch == 'R') e->vx = 8;
    if (kind == E_CRUISER) e->vy = 5;
    e->frame = (u_char)(o->ch == 'L' || o->ch == 'R');
    e->fire = (short)rnd(60);
}

static void waves_update(void)
{
    int i;
    Spawner *s;
    /* neue Wellen, sobald der obere Bildrand ihre Reihe erreicht */
    while (wave->row >= 0 && wave->row * 16 >= camTop) {
        for (i = 0; i < MAX_SPAWNERS; i++) {
            s = &spawners[i];
            if (s->n) continue;
            s->kind = wave->kind;
            s->path = wave->path;
            s->item = wave->item;
            s->n = wave->n;
            s->gap = wave->gap;
            s->x = wave->x;
            s->dx = wave->dx;
            s->t = 0;
            break;
        }
        wave++;
    }
    for (i = 0; i < MAX_SPAWNERS; i++) {
        s = &spawners[i];
        while (s->n && s->t <= 0) {
            spawn_air(s->kind, s->path, s->x, s->item);
            s->n--;
            s->x += s->dx;
            s->t = s->gap;
            if (s->gap) break;
        }
        if (s->t > 0) s->t--;
    }
    /* Gegner am Boden: kurz bevor ihre Reihe oben ins Bild kommt */
    while (nextObj >= 0 && objs[nextObj].row * 16 >= camTop - 40) spawn_ground(&objs[nextObj--]);
}

static void enemy_kill(Enemy *e)
{
    int x = e->x, y = screen_y(e), i, big = e->kind == E_GUNSHIP || e->kind == E_CRUISER || e->kind == E_CARRIER;
    killed++;
    add_score(info[e->kind].score);
    boom(x, is_ground(e) ? e->y : y, big, is_ground(e));
    for (i = 0; i < info[e->kind].medals; i++) item_new(I_MEDAL, x + (rnd(17) - 8) * PIX, y);
    if (e->item) item_new(e->item, x, y);
    if (e->kind == E_CRATE) item_new((crateItem++ & 1) ? I_BOMB : I_POWER, x, y);
    if (is_ground(e) && e->kind != E_CRUISER) decal_new(x >> 4, e->y >> 4, e->kind == E_TURRET);
    if (e->kind == E_CRUISER) for (i = 0; i < 4; i++) fx_new(FX_BOOM, x + (rnd(17) - 8) * PIX, e->y + (rnd(49) - 24) * PIX, 1);
    e->on = 0;
}

static void enemy_hit(Enemy *e, int dmg)
{
    e->hp -= dmg;
    e->flash = 2;
    if (e->hp <= 0) enemy_kill(e);
}

/* Bahnen der Flugzeuge */
static void air_move(Enemy *e)
{
    int t = e->t, ty;
    switch (e->path) {
    case P_DOWN:
        e->y += 28;
        break;
    case P_SINE:
        e->y += 18;
        e->x = e->x0 + ((isin(t * 20) * 40) >> 8);
        break;
    case P_SWOOP_L:
    case P_SWOOP_R:         /* herunter, dann in einer Kurve zur Seite und wieder hinauf */
        if (e->y > 84 * PIX || e->a != 1024) {
            if (e->path == P_SWOOP_L && e->a < 3072) e->a += 28;
            if (e->path == P_SWOOP_R && e->a > -1024) e->a -= 28;
        }
        e->x += (icos(e->a) * e->vx) >> 12;
        e->y += (isin(e->a) * e->vx) >> 12;
        break;
    case P_STOP:            /* hinunter, eine Weile schweben, dann weiter */
        ty = (e->kind == E_GUNSHIP ? 52 : 64) * PIX;
        if (t < 80) e->y += (ty - e->y) >> 4;
        else if (t < 320) e->x += isin(t * 12) >> 10;
        else e->y += (t - 320) >> 1;
        break;
    case P_SIDE_L:
        e->x += 26;
        e->y += 4;
        break;
    case P_SIDE_R:
        e->x -= 26;
        e->y += 4;
        break;
    case P_DIVE:            /* anhalten, zielen, zustossen */
        if (t < 50) e->y += (44 * PIX - e->y) >> 4;
        else if (t == 70) {
            e->a = (short)aim(e->x, e->y);
            e->vx = (icos(e->a) * 60) >> 12;
            e->vy = (isin(e->a) * 60) >> 12;
            if (diff == 2) fan(e->x, e->y, e->a, 3, 0x120, 30, B_PINK);
        } else if (t > 70) {
            e->x += e->vx;
            e->y += e->vy;
        }
        break;
    case P_RISE:            /* von hinten! */
        e->y -= 22;
        e->x = e->x0 + ((isin(t * 16) * 24) >> 8);
        break;
    }
}

static void air_fire(Enemy *e)
{
    int t = e->t;
    if (e->y < 8 * PIX || e->y > 180 * PIX) return;     /* nicht direkt vor der Nase feuern */
    switch (e->kind) {
    case E_DRONE:
        if (t == e->fire) fire(e->x, e->y, aim(e->x, e->y), 28, B_ORANGE);
        break;
    case E_SPINNER:
        if (e->path == P_STOP && t > 70 && t < 320 && t % 50 == 0) ring(e->x, e->y, 6 + diff * 3 + stage * 2, t * 8, 22, B_BLUE);
        if (e->path != P_STOP && t % 70 == 35) ring(e->x, e->y, 5 + diff * 2 + stage, t * 8, 22, B_BLUE);
        break;
    case E_GUNSHIP:
        if (t > 40 && t % (74 - diff * 10 - stage * 4) == 0)
            fan(e->x, e->y + 10 * PIX, aim(e->x, e->y), 2 + diff + (stage > 0), 0xc0, 26, B_BIG);
        if (diff == 2 && t % 22 == 11) fire(e->x, e->y + 10 * PIX, aim(e->x, e->y), 34, B_RICE);
        break;
    }
}

static void ground_update(Enemy *e)
{
    int sy = e->y - camY, period, k;
    e->x += e->vx;
    e->y += e->vy;
    switch (e->kind) {
    case E_TURRET:
    case E_TANK:
        e->a = (short)turn_to(e->a, aim(e->x, sy), 24);
        period = (e->kind == E_TURRET ? 96 : 120) - diff * 16 + (2 - stage) * 8;
        if (sy < 8 * PIX || sy > 170 * PIX) break;
        k = (e->t + e->fire) % period;
        if (e->kind == E_TANK && k == 0) fire(e->x, sy, e->a, 26, B_PINK);
        if (e->kind == E_TURRET && (k == 0 || (diff + stage >= 2 && k == 8)))   /* spaeter ein zweiter Schuss */
            fire(e->x + ((icos(e->a) * 7) >> 8), sy + ((isin(e->a) * 7) >> 8), e->a, 30, B_RICE);
        break;
    case E_CRUISER:     /* zwei Geschuetze vorn und hinten, ab und zu ein Ring */
        e->a  = (short)turn_to(e->a, aim(e->x, sy - 18 * PIX), 20);
        e->a2 = (short)turn_to(e->a2, aim(e->x, sy + 18 * PIX), 20);
        if (sy > 8 * PIX && sy < 160 * PIX) {
            if ((e->t + e->fire) % (80 - diff * 10) == 0) fire(e->x, sy - 18 * PIX, e->a, 30, B_RICE);
            if ((e->t + e->fire) % (80 - diff * 10) == 40) fire(e->x, sy + 18 * PIX, e->a2, 30, B_RICE);
            if (e->t % 160 == 80) ring(e->x, sy, 8 + diff * 4, e->t * 4, 20, B_BLUE);
        }
        if ((e->t & 7) == 0) particle(e->x + (rnd(13) - 6) * PIX, e->y - 30 * PIX, 0, -2, 40, 1, 200, 220, 235);  /* Kielwasser */
        break;
    }
    if (sy > (GFX_SCREEN_H + 40) * PIX || e->x < (PF_X - 24) * PIX || e->x > (PF_R + 24) * PIX) e->on = 0;
}

static void enemies_update(void)
{
    int i, sy;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        if (!e->on) continue;
        e->t++;
        if (e->flash) e->flash--;
        if (is_ground(e)) {
            ground_update(e);
            continue;
        }
        air_move(e);
        if (pl.state != PS_DEAD) air_fire(e);
        sy = e->y >> 4;
        if (sy > GFX_SCREEN_H + 40 || (sy < -48 && e->t > 60) || (e->x >> 4) < PF_X - 40 || (e->x >> 4) > PF_R + 40)
            e->on = 0;                  /* entkommen */
        /* Zusammenstoss mit dem Spieler */
        if (e->on && pl.state == PS_FLY && !pl.inv && ABS(e->x - pl.x) < (info[e->kind].hw - 2) * PIX &&
            ABS(e->y - pl.y) < (info[e->kind].hh - 2) * PIX) {
            pl.state = PS_DEAD;
            pl.t = 0;
            enemy_hit(e, 10);
        }
    }
}

static int head_frame(int a) { return ((a + 256) >> 9) & 7; }

static void enemies_draw(void)
{
    int i, x, y, c, f, z;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        if (!e->on) continue;
        x = (e->x >> 4) + shX;
        y = (screen_y(e) >> 4) + shY;
        c = e->flash ? 255 : 128;
        z = Z_AIR;
        switch (e->kind) {
        case E_DRONE:
            f = S_DRONE_U + ((frame >> 2) & 1) * 16;
            spr(&texSprites, x - 8, y - 8, f, S_DRONE_V, 16, 16, 0, c, z);
            shadow(x - 8, y - 8, f, S_DRONE_V, 16, 16);
            break;
        case E_DIVER:
            f = S_DIVER_U + ((frame >> 2) & 1) * 16;
            rspr(&texSprites, x, y, f, S_DIVER_V, 16, 16, e->t > 70 ? e->a - 1024 : 0, 4096, 0, c, c, c, z);
            shadow(x - 8, y - 8, f, S_DIVER_V, 16, 16);
            break;
        case E_SPINNER:
            f = S_SPINNER_U + ((frame >> 2) & 3) * 16;
            spr(&texSprites, x - 8, y - 8, f, S_SPINNER_V, 16, 16, 0, c, z);
            shadow(x - 8, y - 8, f, S_SPINNER_V, 16, 16);
            break;
        case E_GUNSHIP:
            f = S_GUNSHIP_U + ((frame >> 1) & 1) * 32;
            spr(&texSprites, x - 16, y - 16, f, S_GUNSHIP_V, 32, 32, 0, c, z);
            shadow(x - 16, y - 16, f, S_GUNSHIP_V, 32, 32);
            break;
        case E_CARRIER:
            f = S_CARRIER_U + ((frame >> 4) & 1) * 24;
            spr(&texSprites, x - 12, y - 12, f, S_CARRIER_V, 24, 24, 0, c, z);
            shadow(x - 12, y - 12, f, S_CARRIER_V, 24, 24);
            break;
        case E_TURRET:
            spr(&texSprites, x - 8, y - 8, S_PAD_U, S_PAD_V, 16, 16, 0, 128, Z_GROUNDB);
            spr(&texSprites, x - 8, y - 8, S_HEAD_U + head_frame(e->a) * 16, S_HEAD_V, 16, 16, 0, c, Z_GROUND);
            break;
        case E_TANK:
            spr(&texSprites, x - 8, y - 8, S_TANK_U + e->frame * 16, S_TANK_V, 16, 16, 0, c, Z_GROUNDB);
            spr(&texSprites, x - 8, y - 9, S_HEAD_U + head_frame(e->a) * 16, S_HEAD_V, 16, 16, 0, c, Z_GROUND);
            break;
        case E_CRUISER:
            spr(&texSprites, x - 16, y - 32, S_CRUISER_U, S_CRUISER_V, 32, 64, 0, c, Z_GROUNDB);
            spr(&texSprites, x - 8, y - 26, S_HEAD_U + head_frame(e->a) * 16, S_HEAD_V, 16, 16, 0, c, Z_GROUND);
            spr(&texSprites, x - 8, y + 10, S_HEAD_U + head_frame(e->a2) * 16, S_HEAD_V, 16, 16, 0, c, Z_GROUND);
            break;
        case E_CRATE:
            spr(&texSprites, x - 8, y - 8, S_CRATE_U, S_CRATE_V, 16, 16, 0, c, Z_GROUND);
            break;
        }
    }
}

/* ================================================================== Bosse */

static void part_set(int i, int ox, int oy, int hp, int hw, int hh, int armour)
{
    BossPart *p = &boss.p[i];
    p->ox = (short)ox;
    p->oy = (short)oy;
    p->hp = p->max = (short)hp;
    p->hw = (short)hw;
    p->hh = (short)hh;
    p->a = 1024;
    p->on = 1;
    p->flash = 0;
    p->armour = (u_char)armour;
    boss.hpMax += hp;
}

static void boss_start(int kind)
{
    boss.on = 1;
    boss.kind = kind;
    boss.phase = boss.t = boss.dying = boss.open = boss.spin = boss.hpMax = 0;
    boss.x = PF_CX * PIX;
    switch (kind) {
    case 1:     /* EISBRECHER: zwei Geschuetze vorn, Ringkanone hinten, Luke in der Mitte */
        boss.y = -70 * PIX;
        boss.n = 4;
        part_set(0, -12, 30, 70, 9, 9, 0);
        part_set(1, 12, 30, 70, 9, 9, 0);
        part_set(2, 0, -38, 110, 13, 13, 0);
        part_set(3, 0, 10, 240, 12, 12, 1);
        break;
    case 2:     /* STURMVOGEL: zwei Waffengondeln, das Auge in der Mitte */
        boss.y = -40 * PIX;
        boss.n = 3;
        part_set(0, -34, -2, 110, 9, 13, 0);
        part_set(1, 34, -2, 110, 9, 13, 0);
        part_set(2, 0, 2, 380, 12, 12, 1);
        break;
    default:    /* KERNTURM: vier Kanonen, der Kern in der Mitte */
        boss.y = 80 * PIX;
        boss.n = 5;
        part_set(0, -26, -26, 90, 9, 9, 0);
        part_set(1, 26, -26, 90, 9, 9, 0);
        part_set(2, -26, 26, 90, 9, 9, 0);
        part_set(3, 26, 26, 90, 9, 9, 0);
        part_set(4, 0, 0, 520, 13, 13, 1);
        break;
    }
}

static int boss_hp(void)
{
    int i, s = 0;
    for (i = 0; i < boss.n; i++) if (boss.p[i].on) s += boss.p[i].hp;
    return s;
}

static int part_x(int i) { return boss.x + boss.p[i].ox * PIX; }
static int part_y(int i) { return boss.y + boss.p[i].oy * PIX; }

static void boss_part_destroyed(int i)
{
    BossPart *p = &boss.p[i];
    p->on = 0;
    add_score(5000);
    boom(part_x(i), part_y(i), 1, 0);
    item_new(I_MEDAL, part_x(i), part_y(i));
    item_new(I_MEDAL, part_x(i), part_y(i));
}

/* trifft ein Schuss an (x, y) den Boss? 0 = nein, 1 = getroffen, 2 = abgeprallt */
static int boss_hit(int x, int y, int dmg)
{
    int i;
    BossPart *p;
    if (!boss.on || boss.dying) return 0;
    for (i = 0; i < boss.n; i++) {
        p = &boss.p[i];
        if (!p->on || ABS(x - part_x(i)) >= p->hw * PIX || ABS(y - part_y(i)) >= p->hh * PIX) continue;
        if (p->armour && boss.open < 16) return 2;
        p->hp -= dmg;
        p->flash = 2;
        if (p->hp <= 0) boss_part_destroyed(i);
        return 1;
    }
    /* das Deck des Eisbrechers hinter den Geschuetzen faengt Schuesse ab */
    if (boss.kind == 1 && ABS(x - boss.x) < 28 * PIX && y > boss.y - 56 * PIX && y < boss.y + 20 * PIX) return 2;
    return 0;
}

static void boss_open(int want)
{
    if (want && boss.open < 16) boss.open++;
    if (!want && boss.open > 0) boss.open--;
}

static void eisbrecher(void)
{
    int t = boss.t, i, x, y;
    if (t < 160) boss.y += (64 * PIX - boss.y) >> 5;                 /* faehrt ins Bild */
    else boss.x = PF_CX * PIX + ((isin((t - 160) * 6) * 36) >> 8);   /* und hin und her */
    if (t < 160 || pl.state == PS_DEAD) return;
    for (i = 0; i < 2; i++) {
        if (!boss.p[i].on) continue;
        x = part_x(i);
        y = part_y(i);
        boss.p[i].a = (short)turn_to(boss.p[i].a, aim(x, y), 24);
        if ((t + i * 50) % 100 == 0) fan(x, y, boss.p[i].a, 3 + diff, 0xa0, 28, B_RICE);
    }
    if (boss.p[2].on && t % (130 - diff * 20) == 0) ring(part_x(2), part_y(2), 12 + diff * 2, t * 8, 20, B_BLUE);
    if (boss.phase == 0 && !boss.p[0].on && !boss.p[1].on) boss.phase = 1;   /* Geschuetze weg: Luke auf */
    if (boss.phase == 1) {
        boss_open(1);
        if (boss.open == 16) {
            x = part_x(3);
            y = part_y(3);
            if (t % (7 - diff) == 0) {        /* Doppelspirale, die alle vier Sekunden die Richtung wechselt */
                fire(x, y, boss.spin, 24, B_PINK);
                fire(x, y, boss.spin + 2048, 24, B_PINK);
                boss.spin += (t / 240) & 1 ? -0x55 : 0x55;
            }
            if (t % 90 == 45) fan(x, y, aim(x, y), 3, 0x140, 26, B_BIG);
        }
    }
}

static void sturmvogel(void)
{
    int t = boss.t, c, i, x, y, base;
    if (t < 140) {
        boss.y += (56 * PIX - boss.y) >> 5;
        return;
    }
    t -= 140;
    base = 56 * PIX + ((isin(t * 10) * 10) >> 8);
    boss.x = PF_CX * PIX + ((isin(t * 5) * 56) >> 8);
    if (boss.phase == 0) {
        boss.y = base;
        for (i = 0; i < 2; i++) {
            if (!boss.p[i].on || pl.state == PS_DEAD) continue;
            x = part_x(i);
            y = part_y(i) + 14 * PIX;
            if ((t + i * 40) % 80 == 0) fan(x, y, aim(x, y), 5 + diff, 0x70, 30, B_ORANGE);
        }
        if (!boss.p[0].on && !boss.p[1].on) {
            boss.phase = 1;
            boss.t = 140;
        }
        return;
    }
    boss_open(1);
    c = t % 600;
    x = part_x(2);
    y = part_y(2);
    if (c >= 240 && c < 360) boss.y = base + ((isin((c - 240) * 17) * 94) >> 8);   /* Sturzflug */
    else boss.y = base;
    if (pl.state == PS_DEAD || boss.open < 16) return;
    if (c < 240) {
        if (c % 36 == 0) ring(x, y, 14 + diff * 4, (c / 36) * 64, 22, B_PINK);
        if (diff == 2 && c % 12 == 6) fire(x, y, aim(x, y), 34, B_RICE);
    } else if (c < 360) {
        if (c % 20 == 0) ring(x, y, 8, c * 8, 16, B_BIGV);
    } else if (c % 6 == 0) {
        for (i = 0; i < 3; i++) fire(x, y, boss.spin + i * 1365, 24, B_BLUE);
        boss.spin += 0x4c;
    }
}

static void kernturm(void)
{
    int t = boss.t, i, x, y, c, gap;
    boss.y = 80 * PIX - camY;                  /* steht fest auf dem Boden */
    if (camY > 0 || warnT || pl.state == PS_DEAD) return;   /* wartet, bis die Warnung vorbei ist */
    for (i = 0; i < 4; i++) {
        if (!boss.p[i].on) continue;
        x = part_x(i);
        y = part_y(i);
        boss.p[i].a = (short)turn_to(boss.p[i].a, aim(x, y), 20);
        if ((t + i * 30) % (120 - diff * 15) < 18 && t % 6 == 0) fire(x, y, boss.p[i].a, 32, B_RICE);
    }
    if (boss.phase == 0) {
        if (!boss.p[0].on && !boss.p[1].on && !boss.p[2].on && !boss.p[3].on) {
            boss.phase = 1;
            boss.t = 0;
        }
        return;
    }
    c = t % 300;                               /* 180 Bilder offen, 120 Bilder Schild */
    boss_open(c < 180);
    x = boss.x;
    y = boss.y;
    if (c < 180 && boss.open == 16 && t % 6 == 0) {
        for (i = 0; i < 4; i++) fire(x, y, boss.spin + i * 1024, 22, B_PINK);
        boss.spin += 0x48;
    }
    if (c >= 180 && c % (50 - diff * 8) == 0) {   /* Vorhang mit einer Luecke */
        gap = rnd(10);
        for (i = 0; i < 14; i++)
            if (i < gap || i > gap + 2 + (2 - diff)) fire((PF_X + 8 + i * 16) * PIX, y + 50 * PIX, 1024, 20, B_BLUE);
    }
}

static void boss_update(void)
{
    int i;
    if (!boss.on) return;
    boss.t++;
    for (i = 0; i < boss.n; i++) if (boss.p[i].flash) boss.p[i].flash--;
    if (boss.dying) {                   /* lauter Explosionen, dann der grosse Knall */
        boss.dying++;
        if (boss.kind == 3) boss.y = 80 * PIX - camY;
        else boss.y += boss.kind == 2 ? boss.dying >> 2 : 3;
        if (boss.dying % 6 == 0) boom(boss.x + (rnd(81) - 40) * PIX, boss.y + (rnd(81) - 40) * PIX, rnd(3) == 0, 0);
        if (boss.dying % 10 == 0) fx_new(FX_SMOKE, boss.x + (rnd(61) - 30) * PIX, boss.y + (rnd(61) - 30) * PIX, 0);
        shakeT = 4;
        if (boss.dying == 170) {
            for (i = 0; i < 6; i++) boom(boss.x + (rnd(65) - 32) * PIX, boss.y + (rnd(65) - 32) * PIX, 1, 0);
            shakeT = 40;
            add_score(30000L * (stage + 1));
            for (i = 0; i < 12; i++) item_new(I_MEDAL, boss.x + (rnd(65) - 32) * PIX, boss.y + (rnd(33) - 16) * PIX);
            boss.on = 0;
            clearT = 1;
        }
        return;
    }
    if (boss.kind == 1) eisbrecher();
    else if (boss.kind == 2) sturmvogel();
    else kernturm();
    /* Rauch, wenn es dem Boss schlecht geht */
    if (boss_hp() * 3 < boss.hpMax && (frame & 7) == 0) fx_new(FX_SMOKE, boss.x + (rnd(49) - 24) * PIX, boss.y + (rnd(49) - 24) * PIX, 0);
    if (!boss.p[boss.n - 1].on) {
        boss.dying = 1;
        bullets_clear(0);
        music_stop();
    }
    /* der Sturmvogel rammt */
    if (boss.kind == 2 && pl.state == PS_FLY && !pl.inv && ABS(pl.x - boss.x) < 44 * PIX && ABS(pl.y - boss.y) < 14 * PIX) {
        pl.state = PS_DEAD;
        pl.t = 0;
    }
}

static void boss_draw(void)
{
    const GfxTexture *t;
    int x, y, i, c, z, px, py, dead, open, tint;
    if (!boss.on) return;
    t = &texBoss[boss.kind - 1];
    x = (boss.x >> 4) + shX;
    y = (boss.y >> 4) + shY;
    z = boss.kind == 2 ? Z_BOSSAIR : Z_BOSSGND;
    tint = boss.dying ? 128 - (boss.dying >> 1) : 128;
    if (tint < 30) tint = 30;
    open = boss.open >= 8;
    for (i = 0; i < boss.n; i++) {       /* Teile zuerst: was zuerst in einer Ebene steht, liegt oben */
        BossPart *p = &boss.p[i];
        c = p->flash ? 255 : tint;
        px = x + p->ox;
        py = y + p->oy;
        dead = !p->on;
        switch (boss.kind) {
        case 1:
            if (i < 2) {
                if (dead) spr(t, px - 12, py - 12, B1_TURRET_DEAD_U, B1_TURRET_DEAD_V, 24, 24, 0, tint, z);
                else rspr(t, px, py, B1_TURRET_U, B1_TURRET_V, 24, 24, p->a - 1024, 4096, 0, c, c, c, z);
            } else if (i == 2) {
                if (!dead) rspr(t, px, py, B1_RING_U, B1_RING_V, 32, 32, boss.t * 8, 4096, 0, c, c, c, z);
                else spr(t, px - 12, py - 12, B1_TURRET_DEAD_U, B1_TURRET_DEAD_V, 24, 24, 0, tint, z);
            } else {
                spr(t, px - 16, py - 16, B1_HATCH_U + open * 32, B1_HATCH_V, 32, 32, 0, c, z);
            }
            break;
        case 2:
            if (i < 2) spr(t, px - 12, py - 16, B2_POD_U + dead * 24, B2_POD_V, 24, 32, 0, c, z);
            else spr(t, px - 16, py - 16, B2_EYE_U + open * 32, B2_EYE_V, 32, 32, 0, c, z);
            break;
        default:
            if (i < 4) {
                if (dead) spr(t, px - 12, py - 12, B3_CANNON_U + 24, B3_CANNON_V, 24, 24, 0, tint, z);
                else rspr(t, px, py, B3_CANNON_U, B3_CANNON_V, 24, 24, p->a - 1024, 4096, 0, c, c, c, z);
            } else {
                spr(t, px - 16, py - 16, B3_CORE_U + open * 32, B3_CORE_V, 32, 32, 0, c, z);
                if (boss.phase && boss.open < 16)   /* Schild: ein kalter Ring aus Licht */
                    rspr(&texSprites, px, py, S_RING_U, S_RING_V, 32, 32, 0, 6000 + (isin(frame * 64) >> 4), 2, 40, 120, 200, Z_FX);
            }
            break;
        }
    }
    switch (boss.kind) {
    case 1:
        spr(t, x - 32, y - 60, B1_HULL_U, B1_HULL_V, B1_HULL_W, B1_HULL_H, 0, tint, z);
        if (!boss.dying && (frame & 3) == 0) particle(boss.x + (rnd(41) - 20) * PIX, boss.y - 58 * PIX, 0, -10, 30, 0, 200, 220, 235);
        break;
    case 2:
        spr(t, x - 64, y - 32, B2_BODY_U, B2_BODY_V, B2_BODY_W, B2_BODY_H, 0, tint, z);
        spr(t, x - 64 + 24, y - 32 + 34, B2_BODY_U, B2_BODY_V, B2_BODY_W, B2_BODY_H, 1, 0, Z_SHADOW);   /* Schatten */
        break;
    default:
        spr(t, x - 48, y - 48, B3_BASE_U, B3_BASE_V, B3_BASE_W, B3_BASE_H, 0, tint, z);
        break;
    }
}

static void boss_bar_draw(void)
{
    int w;
    if (!boss.on || boss.dying || warnT) return;
    w = boss_hp() * 200 / boss.hpMax;
    gfx_rect(PF_X + 12, 4, w, 4, 255, 60 + (frame & 8) * 8, 40, Z_HUD);
    gfx_rect(PF_X + 11, 3, 202, 6, 20, 10, 20, Z_HUD + 1);
}

/* ================================================================== Spieler */

static void shot_new(int kind, int x, int y, int a)
{
    int i, s = kind == SH_ORB ? 80 : 160;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *p = &shots[i];
        if (p->on) continue;
        p->on = 1;
        p->kind = (u_char)kind;
        p->x = x;
        p->y = y;
        p->a = (short)(a & 4095);
        p->vx = (icos(a) * s) >> 12;
        p->vy = (isin(a) * s) >> 12;
        return;
    }
}

static void player_shoot(void)
{
    int x = pl.x, y = pl.y - 10 * PIX, spread;
    pl.fireT = FIRE_RATE;
    shot_new(SH_NEEDLE, x - 5 * PIX, y, 3072);           /* 3072 = nach oben */
    shot_new(SH_NEEDLE, x + 5 * PIX, y, 3072);
    if (pl.power >= 3) shot_new(SH_NEEDLE, x, y - 4 * PIX, 3072);
    if (pl.power >= 1) {
        spread = pl.focus ? 40 : pl.power >= 3 ? 150 : 100;   /* Fokus: enger Faecher */
        shot_new(SH_SIDE, x - 10 * PIX, y + 4 * PIX, 3072 - spread);
        shot_new(SH_SIDE, x + 10 * PIX, y + 4 * PIX, 3072 + spread);
    }
    if (pl.power >= 2 && pl.orbT <= 0) {                  /* Lenkraketen von den Fluegelspitzen */
        pl.orbT = pl.power >= 3 ? 10 : 16;
        shot_new(SH_ORB, x - 11 * PIX, y + 8 * PIX, 3072 - 300);
        shot_new(SH_ORB, x + 11 * PIX, y + 8 * PIX, 3072 + 300);
    }
    if (++zapT & 1) sfx_quiet(&sndZap);
}

/* naechstes Ziel fuer eine Lenkrakete (Bildschirm-Koordinaten) */
static int orb_target(int x, int y, int *tx, int *ty)
{
    int i, d, best = 0x7fffffff, sy;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        if (!e->on) continue;
        sy = screen_y(e);
        if (sy < 0 || sy > y) continue;
        d = ABS(e->x - x) + ABS(sy - y);
        if (d < best) {
            best = d;
            *tx = e->x;
            *ty = sy;
        }
    }
    if (boss.on && !boss.dying) {
        for (i = 0; i < boss.n; i++) {
            if (!boss.p[i].on || (boss.p[i].armour && boss.open < 16)) continue;
            d = ABS(part_x(i) - x) + ABS(part_y(i) - y);
            if (d < best) {
                best = d;
                *tx = part_x(i);
                *ty = part_y(i);
            }
        }
    }
    return best != 0x7fffffff;
}

static void shots_update(void)
{
    int i, j, tx, ty, dmg, r, sy;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (!s->on) continue;
        if (s->kind == SH_ORB && (frame & 1) && orb_target(s->x, s->y, &tx, &ty)) {
            s->a = (short)turn_to(s->a, ratan2(ty - s->y, tx - s->x), 160);
            s->vx = (icos(s->a) * 80) >> 12;
            s->vy = (isin(s->a) * 80) >> 12;
        }
        s->x += s->vx;
        s->y += s->vy;
        if (s->y < -16 * PIX || s->x < (PF_X - 8) * PIX || s->x > (PF_R + 8) * PIX || s->y > GFX_SCREEN_H * PIX) {
            s->on = 0;
            continue;
        }
        dmg = s->kind == SH_ORB ? 2 : 1;
        for (j = 0; j < MAX_EN; j++) {
            Enemy *e = &en[j];
            if (!e->on) continue;
            sy = screen_y(e);
            if (sy < 0) continue;
            if (ABS(s->x - e->x) < info[e->kind].hw * PIX && ABS(s->y - sy) < info[e->kind].hh * PIX) {
                s->on = 0;
                enemy_hit(e, dmg);
                break;
            }
        }
        if (!s->on) continue;
        r = boss_hit(s->x, s->y, dmg);
        if (r) {
            s->on = 0;
            if (r == 2 && !(frame & 7)) sfx_quiet(&sndTink);
            if (r == 1 && !(frame & 3)) particle(s->x, s->y, rnd(17) - 8, -8 - rnd(8), 8, 0, 255, 230, 140);
        }
    }
}

static void shots_draw(void)
{
    int i, x, y;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (!s->on) continue;
        x = (s->x >> 4) + shX;
        y = (s->y >> 4) + shY;
        if (s->kind == SH_NEEDLE) spr(&texSprites, x - 3, y - 8, S_NEEDLE_U, S_NEEDLE_V, 6, 16, 2, 128, Z_SHOT);
        else if (s->kind == SH_SIDE) rspr(&texSprites, x, y, S_NEEDLE_U, S_NEEDLE_V, 6, 16, s->a - 3072, 4096, 2, 110, 110, 128, Z_SHOT);
        else spr(&texSprites, x - 4, y - 4, S_ORB_U + (frame & 1) * 8, S_ORB_V, 8, 8, 2, 128, Z_SHOT);
    }
}

static void player_enter(void)
{
    pl.x = PF_CX * PIX;
    pl.y = (GFX_SCREEN_H + 24) * PIX;
    pl.state = PS_ENTER;
    pl.t = 0;
    pl.inv = INVULNERABLE;
    pl.bank = 0;
    pl.fireT = 0;
}

static void bomb_start(void)
{
    bombs--;
    bombT = BOMB_TIME;
    bombX = pl.x;
    bombY = pl.y;
    pl.inv = pl.inv > BOMB_TIME + 20 ? pl.inv : BOMB_TIME + 20;
    shakeT = 30;
    sfx(&sndBlast);
    fx_new(FX_RING, pl.x, pl.y, 0);
}

static void bomb_update(void)
{
    int i, sy, k;
    if (!bombT) return;
    bombT--;
    k = BOMB_TIME - bombT;
    if (k < 30) bullets_clear(1);                         /* Kugeln werden zu Funken */
    if (k < 60 && (k & 3) == 0) {                         /* alles im Bild nimmt Schaden */
        for (i = 0; i < MAX_EN; i++) {
            if (!en[i].on) continue;
            sy = screen_y(&en[i]);
            if (sy > 0 && sy < GFX_SCREEN_H * PIX) enemy_hit(&en[i], 4);
        }
        if (boss.on && !boss.dying)
            for (i = 0; i < boss.n; i++) if (boss.p[i].on) boss_hit(part_x(i), part_y(i), 2);
    }
    if (k < 50 && (k & 3) == 0) boom((PF_X + 16 + rnd(PF_W - 32)) * PIX, rnd(GFX_SCREEN_H - 40) * PIX, rnd(4) == 0, 0);
}

static void player_update(void)
{
    int dx = 0, dy = 0, sp;
    pl.t++;
    if (pl.orbT > 0) pl.orbT--;
    if (pl.fireT > 0) pl.fireT--;
    if (pl.state == PS_DEAD) {
        if (pl.t == 1) {                                  /* getroffen */
            boom(pl.x, pl.y, 1, 0);
            debris(pl.x, pl.y, 20, 0);
            shakeT = 30;
            if (pl.power > 0) item_new(I_POWER, pl.x, pl.y);     /* ein Teil der Kraft faellt heraus */
            pl.power = pl.power > 0 ? pl.power - 1 : 0;
            medal = 100;
        }
        if (pl.t == 70) {
            if (lives > 0) {
                lives--;
                bombs = bombs > START_BOMBS ? bombs : START_BOMBS;
                bullets_clear(0);
                player_enter();
            } else {
                state = ST_OVER;
                stateT = 0;
                sfx(&sndGameOver);
                music_stop();
            }
        }
        return;
    }
    if (pl.inv > 0) pl.inv--;
    if (pl.state == PS_ENTER) {                           /* fliegt von unten herein */
        pl.y -= 24;
        if (pl.y <= 196 * PIX) pl.state = PS_FLY;
        return;
    }
    pl.focus = pad_held(0, PADRleft) ? 1 : 0;
    sp = pl.focus ? SPEED_FOCUS : SPEED;
    if (pad_held(0, PADLleft)) dx = -1;
    if (pad_held(0, PADLright)) dx = 1;
    if (pad_held(0, PADLup)) dy = -1;
    if (pad_held(0, PADLdown)) dy = 1;
    if (dx && dy) sp = (sp * 181) >> 8;                   /* schraeg nicht schneller */
    pl.x = CLAMP(pl.x + dx * sp, (PF_X + 10) * PIX, (PF_R - 10) * PIX);
    pl.y = CLAMP(pl.y + dy * sp, 16 * PIX, 226 * PIX);
    if (dx < 0 && pl.bank > -8) pl.bank--;
    else if (dx > 0 && pl.bank < 8) pl.bank++;
    else if (!dx && pl.bank) pl.bank += pl.bank > 0 ? -1 : 1;
    if (pad_held(0, PADRdown) && pl.fireT == 0) player_shoot();
    if (pad_pressed(0, PADRright) && bombs > 0 && !bombT && state == ST_PLAY) bomb_start();
}

static void player_draw(void)
{
    int x = (pl.x >> 4) + shX, y = (pl.y >> 4) + shY, f = (pl.bank + 8) / 4;
    if (pl.state == PS_DEAD) return;
    if (pl.inv && (frame & 2) && pl.state == PS_FLY) return;   /* blinkt waehrend des Schutzes */
    spr(&texSprites, x - 12, y - 12, S_PLAYER_U + f * 24, S_PLAYER_V, 24, 24, 0, 128, Z_PLAYER);
    shadow(x - 12, y - 12, S_PLAYER_U + f * 24, S_PLAYER_V, 24, 24);
    spr(&texSprites, x - 4, y + 10, S_FLAME_U + (frame & 1) * 8, S_FLAME_V, 8, 12, 2, 128, Z_PLAYER);
    if (pl.fireT >= FIRE_RATE - 1) spr(&texSprites, x - 6, y - 22, S_MUZZLE_U, S_MUZZLE_V, 12, 12, 2, 100, Z_SHOT);
    if (pl.focus) spr(&texSprites, x - 3, y - 3, S_HITBOX_U, S_HITBOX_V, 6, 6, 0, 128, Z_HITBOX);
}

/* ================================================================== Anzeige */

static void hud_draw(void)
{
    int i;
    long best = save.top[0].score > score ? save.top[0].score : score;
    spr(&texPanel, 0, 0, 0, 0, 48, 240, 0, 128, Z_PANEL);
    spr(&texPanel, PF_R, 0, 48, 0, 48, 240, 0, 128, Z_PANEL);
    digits(P_SCORE_X, P_SCORE_Y + 1, score, 7, Z_HUD);
    digits(P_BEST_X, P_BEST_Y + 1, best, 7, Z_HUD);
    digits(P_STAGE_X + 18, P_STAGE_Y + 1, stage + 1, 1, Z_HUD);
    for (i = 0; i < lives && i < 5; i++) spr(&texSprites, P_LIVES_X + 1 + i * 8, P_LIVES_Y + 1, S_LIFE_U, S_LIFE_V, 10, 10, 0, 128, Z_HUD);
    for (i = 0; i < bombs && i < 5; i++) spr(&texSprites, P_BOMBS_X + 1 + i * 8, P_BOMBS_Y + 1, S_BOMB_U, S_BOMB_V, 10, 10, 0, 128, Z_HUD);
    for (i = 0; i < MAX_POWER + 1; i++)
        spr(&texSprites, P_POWER_X + 1 + i * 10, P_POWER_Y + 1, S_PIP_U + (i <= pl.power ? 0 : 8), S_PIP_V, 8, 6, 0, 128, Z_HUD);
    digits(P_MEDAL_X + 9, P_MEDAL_Y + 1, medal, 4, Z_HUD);
}

static void world_draw(int hud)
{
    shX = shY = 0;
    if (shakeT > 0) {
        shX = rnd(5) - 2;
        shY = rnd(5) - 2;
        if (shakeT > 15) { shX *= 2; shY *= 2; }
    }
    ground_draw();
    decals_draw();
    clouds_draw();
    enemies_draw();
    boss_draw();
    fx_draw();
    if (hud) {
        bullets_draw();
        items_draw();
        shots_draw();
        player_draw();
        boss_bar_draw();
    }
    if (bombT > BOMB_TIME - 20) {               /* Bomben-Blitz */
        int c = (bombT - (BOMB_TIME - 20)) * 12;
        light_rect(PF_X, 0, PF_W, GFX_SCREEN_H, c, c, c, Z_FLASH);
    }
    if (bombT) rspr(&texSprites, (bombX >> 4) + shX, (bombY >> 4) + shY, S_RING_U, S_RING_V, 32, 32, 0,
                    4096 + (BOMB_TIME - bombT) * 900, 2, bombT, bombT * 2, bombT * 2 + 40, Z_FX);
    hud_draw();
}

/* ================================================================== Ablauf */

static void pools_clear(void)
{
    int i;
    for (i = 0; i < MAX_EN; i++) en[i].on = 0;
    for (i = 0; i < MAX_BUL; i++) bul[i].on = 0;
    for (i = 0; i < MAX_SHOTS; i++) shots[i].on = 0;
    for (i = 0; i < MAX_ITEMS; i++) items[i].on = 0;
    for (i = 0; i < MAX_FX; i++) fx[i].on = 0;
    for (i = 0; i < MAX_PARTS; i++) parts[i].on = 0;
    for (i = 0; i < MAX_SPAWNERS; i++) spawners[i].n = 0;
    nDecals = 0;
}

static void camera_reset(void)
{
    camY = ((mapRows - 1) * 16 - GFX_SCREEN_H) * PIX;
    camTop = camY >> 4;
}

static void stage_start(int n)
{
    stage = n;
    map_load(n);
    pools_clear();
    camera_reset();
    scroll = stages[n].scroll;
    wave = stages[n].waves;
    nextObj = nObjs - 1;
    clouds_init(stages[n].clouds);
    boss.on = 0;
    warnT = bossWarned = clearT = bombT = 0;
    introT = 160;
    killed = spawned = 0;
    player_enter();
    state = ST_PLAY;
    stateT = 0;
    song = &songStage;
    music_play(song, 1);
}

static void new_game(void)
{
    score = 0;
    extendNext = 100000;
    lives = START_LIVES - 1;     /* eins fliegt gerade */
    bombs = START_BOMBS;
    pl.power = 0;
    medal = 100;
    crateItem = 0;
    stage_start(startStage);
}

static void title_load(void)
{
    stage = 0;
    map_load(0);
    pools_clear();
    camera_reset();
    scroll = 8;
    clouds_init(3);
    boss.on = 0;
    bombT = 0;
    if (song != &songStage || !music_playing()) {
        song = &songStage;
        music_play(song, 1);
    }
    state = ST_TITLE;
}

static int score_rank(void)
{
    int i;
    for (i = 0; i < 5; i++) if (score > save.top[i].score) return i;
    return -1;
}

static void name_start(void)
{
    song = &songStage;
    nameRank = score_rank();
    if (nameRank < 0) {
        title_load();
        return;
    }
    name[0] = 'A';
    name[1] = name[2] = ' ';
    name[3] = 0;
    namePos = 0;
    state = ST_NAME;
    stateT = 0;
}

static void name_done(void)
{
    int i, r;
    for (i = 4; i > nameRank; i--) save.top[i] = save.top[i - 1];
    for (i = 0; i < 4; i++) save.top[nameRank].name[i] = name[i];
    save.top[nameRank].score = score;
    save.top[nameRank].stage = (short)(stage + 1);
    save.top[nameRank].diff = (short)diff;
    r = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardMsg = r;
    cardMsgT = 180;
    state = ST_SCORES;
    stateT = 0;
}

static void save_load(void)
{
    static const char *const names[5] = { "KAP", "EIS", "FJD", "WND", "SEE" };
    int i;
    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1) return;
    save.version = 1;
    for (i = 0; i < 5; i++) {
        save.top[i].name[0] = names[i][0];
        save.top[i].name[1] = names[i][1];
        save.top[i].name[2] = names[i][2];
        save.top[i].name[3] = 0;
        save.top[i].score = 50000L - i * 10000L;
        save.top[i].stage = (short)(3 - i / 2);
        save.top[i].diff = 1;
    }
}

/* ---- Texte ---------------------------------------------------------------------------------- */
static void intro_draw(void)
{
    char buf[24];
    buf[0] = 'S'; buf[1] = 'T'; buf[2] = 'U'; buf[3] = 'F'; buf[4] = 'E'; buf[5] = ' ';
    num(buf + 6, stage + 1, 0);
    lines(9);
    center(buf);
    lines(1);
    center(stages[stage].name);
    gfx_rect_alpha(PF_X, 84, PF_W, 40, 0, 10, 40, Z_BANNER);
}

static void warn_draw(void)
{
    static const char *const sub[3] = { "EIN EISBRECHER NAEHERT SICH", "DER STURMVOGEL GREIFT AN", "DER KERNTURM ERWACHT" };
    lines(11);
    if (warnT & 16) center("WARNUNG");
    else lines(1);
    lines(1);
    center(sub[stage]);
    gfx_rect_alpha(PF_X, 96, PF_W, 36, 200, 0, 0, Z_BANNER);
    gfx_rect(PF_X, 94, PF_W, 2, 255, 60, 40, Z_BANNER);
    gfx_rect(PF_X, 132, PF_W, 2, 255, 60, 40, Z_BANNER);
}

static void clear_draw(void)
{
    char buf[40], *p;
    lines(6);
    p = num(buf, stage + 1, 0);
    *p = 0;
    FntPrint(gfx_text_debug(), "          STUFE %s GESCHAFFT\n\n\n", buf);
    num(buf, ratio, 0);
    FntPrint(gfx_text_debug(), "     ABGESCHOSSEN  %s PROZENT\n\n", buf);
    num(buf, bonusA, 0);
    FntPrint(gfx_text_debug(), "     TREFFER-BONUS %s\n\n", buf);
    num(buf, bonusB, 0);
    FntPrint(gfx_text_debug(), "     BOMBEN-BONUS  %s\n\n\n", buf);
    if (stateT > 60 && (frame & 32)) center("X = WEITER");
    gfx_rect_alpha(PF_X + 8, 56, PF_W - 16, 112, 0, 0, 30, Z_BANNER);
}

static void scores_draw(void)
{
    char buf[12];
    int i;
    lines(3);
    center("REKORDE");
    lines(2);
    for (i = 0; i < 5; i++) {
        num(buf, save.top[i].score, 7);
        FntPrint(gfx_text_debug(), "      %d. %s %s STUFE %d %c\n\n", i + 1, save.top[i].name, buf,
                 save.top[i].stage, "LNS"[save.top[i].diff % 3]);
    }
    lines(1);
    if (cardMsgT > 0) center(cardMsg == CARD_OK ? "AUF MEMORY CARD GESICHERT" : card_message(cardMsg));
    else lines(1);
    lines(2);
    center("L=LEICHT N=NORMAL S=SCHWER");
    lines(1);
    if (stateT > 30) center("X = ZURUECK");
}

static void help_draw(void)
{
    lines(2);
    center("STEUERUNG");
    lines(1);
    FntPrint(gfx_text_debug(), "     STEUERKREUZ FLIEGEN\n\n");
    FntPrint(gfx_text_debug(), "     X           SCHIESSEN\n\n");
    FntPrint(gfx_text_debug(), "     VIERECK     FOKUS: LANGSAM\n");
    FntPrint(gfx_text_debug(), "                 UND GEBUENDELT\n\n");
    FntPrint(gfx_text_debug(), "     KREIS       BOMBE\n\n");
    FntPrint(gfx_text_debug(), "     START       PAUSE\n\n\n");
    center("P = MEHR KRAFT   B = BOMBE");
    lines(1);
    center("GOLD = MEDAILLE, IHR WERT");
    center("STEIGT BIS 1000 PUNKTE");
    lines(1);
    center("VERWUNDBAR IST NUR DER");
    center("PUNKT IN DER MITTE");
    lines(2);
    center("X = ZURUECK");
}

static void name_draw(void)
{
    char buf[12];
    int i;
    lines(5);
    center("NEUER REKORD!");
    lines(2);
    num(buf, score, 7);
    FntPrint(gfx_text_debug(), "        PLATZ %d    %s\n\n\n", nameRank + 1, buf);
    FntPrint(gfx_text_debug(), "              ");
    for (i = 0; i < 3; i++) FntPrint(gfx_text_debug(), "%c ", name[i] == ' ' ? '_' : name[i]);
    FntPrint(gfx_text_debug(), "\n              ");
    for (i = 0; i < namePos; i++) FntPrint(gfx_text_debug(), "  ");
    FntPrint(gfx_text_debug(), "^\n\n\n");
    center("HOCH/RUNTER = BUCHSTABE");
    lines(1);
    center("X = WEITER");
    lines(1);
    center("KREIS = ZURUECK");
    gfx_rect_alpha(PF_X + 8, 48, PF_W - 16, 136, 0, 0, 30, Z_BANNER);
}

static void name_update(void)
{
    int k = 0, n = sizeof letters - 1;
    while (k < n && letters[k] != name[namePos]) k++;
    if (pad_repeat(0, PADLup)) { k = (k + 1) % n; sfx(&sndMove); }
    if (pad_repeat(0, PADLdown)) { k = (k + n - 1) % n; sfx(&sndMove); }
    name[namePos] = letters[k];
    if (pad_pressed(0, PADRdown | PADLright)) {
        sfx(&sndSelect);
        if (namePos == 2) name_done();
        else if (++namePos && name[namePos] == ' ') name[namePos] = name[namePos - 1];
    }
    if (pad_pressed(0, PADRright | PADLleft) && namePos > 0) {
        sfx(&sndMove);
        namePos--;
    }
}

static void title_draw(int logo, int dark)
{
    world_draw(0);
    if (logo) {
        spr(&texLogo, 32, 20, 0, 0, 256, 64, 0, 128, 1);
        if (dark) gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 20, Z_BANNER);
    } else {
        gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 20, Z_BANNER);
        gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 20, Z_BANNER);
    }
}

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_TILES1, &texTiles[0]);
    gfx_load_tim((u_long *)ASSET_TILES2, &texTiles[1]);
    gfx_load_tim((u_long *)ASSET_TILES3, &texTiles[2]);
    gfx_load_tim((u_long *)ASSET_SPRITES, &texSprites);
    gfx_load_tim((u_long *)ASSET_BOSS1, &texBoss[0]);
    gfx_load_tim((u_long *)ASSET_BOSS2, &texBoss[1]);
    gfx_load_tim((u_long *)ASSET_BOSS3, &texBoss[2]);
    gfx_load_tim((u_long *)ASSET_CLOUDS, &texClouds);
    gfx_load_tim((u_long *)ASSET_PANEL, &texPanel);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    sound_load_vag((u_char *)ASSET_ZAP, &sndZap);
    sound_load_vag((u_char *)ASSET_TINK, &sndTink);
    sound_load_vag((u_char *)ASSET_EXPLODE, &sndExplode);
    sound_load_vag((u_char *)ASSET_BIGBOOM, &sndBigBoom);
    sound_load_vag((u_char *)ASSET_BLAST, &sndBlast);
    sound_load_vag((u_char *)ASSET_ALARM, &sndAlarm);
    sound_load_vag((u_char *)ASSET_POWERUP, &sndPower);
    sound_load_vag((u_char *)ASSET_PICKUP, &sndPickup);
    sound_load_vag((u_char *)ASSET_COLLECT, &sndMedal);
    sound_load_vag((u_char *)ASSET_SPARK, &sndSpark);
    sound_load_vag((u_char *)ASSET_STAR, &sndExtend);
    sound_load_vag((u_char *)ASSET_GAMEOVER, &sndGameOver);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

/* ein Logik-Schritt (1/60 s) waehrend des Spiels */
static void step(void)
{
    frame++;
    stateT++;
    if (shakeT > 0) shakeT--;
    if (boomT > 0) boomT--;
    if (cardMsgT > 0) cardMsgT--;
    if (introT > 0) introT--;

    /* die Kamera faehrt nach oben, bis zur Boss-Arena */
    camY -= scroll;
    if (camY < 0) camY = 0;
    camTop = camY >> 4;

    if (stages[stage].boss == 3 && !boss.on && !warnT && !clearT && camTop < 200) boss_start(3);   /* steht am Boden */
    if (!bossWarned && camTop < 48) {          /* gleich ist das Ende der Karte erreicht */
        bossWarned = 1;
        warnT = 1;
        sfx(&sndAlarm);
        music_stop();
    }
    if (warnT) {
        warnT++;
        if (warnT == 150) {
            if (!boss.on) boss_start(stages[stage].boss);
            boss.t = 0;
            song = &songBoss;
            music_play(song, 1);
        }
        if (warnT > 180) warnT = 0;
    }
    waves_update();
    player_update();
    enemies_update();
    boss_update();
    bullets_update();
    shots_update();
    items_update();
    bomb_update();
    fx_update();
    clouds_update();

    if (clearT && ++clearT > 150 && state == ST_PLAY && pl.state != PS_DEAD) {   /* Boss besiegt */
        ratio = spawned ? killed * 100 / spawned : 0;
        bonusA = ratio * 200;
        bonusB = bombs * 2000;
        add_score(bonusA + bonusB);
        clearT = 0;
        state = ST_CLEAR;
        stateT = 0;
        song = &songStage;
        music_play(song, 1);
    }
}

int main(void)
{
    int i, steps, choice;

    gfx_init(0);                         /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(0, 0, 0);
    pad_init();
    sound_init();
    music_init();
    card_init();
    load_assets();
    save_load();
    menu_init(&titleMenu, "", titleItems, 5, 84, 118, 152);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 88, 84, 144);
    title_load();

    while (1) {
        pad_update();
        music_update();
        if (song && !music_playing() && state != ST_OVER && !warnT && !clearT && !(boss.on && boss.dying)) music_play(song, 1);
        steps = gfx_frame_vblanks();
        if (steps > 2) steps = 2;

        switch (state) {
        case ST_TITLE:
            for (i = 0; i < steps; i++) {      /* die Kueste zieht langsam vorbei */
                frame++;
                camY -= scroll;
                if (camY < 48 * 16 * PIX) camera_reset();
                camTop = camY >> 4;
                clouds_update();
            }
            choice = menu_update(&titleMenu);
            if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == 1 || choice == 2) new_game();
            if (choice == 3) { state = ST_SCORES; stateT = 0; }
            if (choice == 4) state = ST_HELP;
            if (state == ST_TITLE) {
                menu_draw(&titleMenu);
                title_draw(1, 1);
            }
            break;

        case ST_HELP:
        case ST_SCORES:
            frame += steps;
            stateT += steps;
            if (cardMsgT > 0) cardMsgT -= steps;
            if (stateT > 30 && pad_pressed(0, PADRdown | PADRright | PADstart)) {
                sfx(&sndSelect);
                title_load();
            }
            if (state == ST_HELP) help_draw();
            else if (state == ST_SCORES) scores_draw();
            title_draw(0, 0);
            break;

        case ST_PLAY:
            for (i = 0; i < steps && state == ST_PLAY; i++) step();
            if (state == ST_PLAY && pad_pressed(0, PADstart) && pl.state != PS_DEAD) {
                sfx(&sndSelect);
                pauseMenu.cursor = 0;
                music_volume(0x1000);
                state = ST_PAUSE;
            }
            if (state == ST_PLAY && introT > 0 && (introT > 20 || (frame & 4))) intro_draw();
            if (state == ST_PLAY && warnT && warnT < 170) warn_draw();
            world_draw(1);
            break;

        case ST_PAUSE:
            choice = menu_update(&pauseMenu);
            if (pauseMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == MENU_BACK) {
                music_volume(0x3fff);
                state = ST_PLAY;
            } else if (choice == 1) {
                music_volume(0x3fff);
                stage_start(stage);
            } else if (choice == 2) {
                music_volume(0x3fff);
                title_load();
            }
            if (state == ST_PAUSE) {
                menu_draw(&pauseMenu);
                gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 0, Z_BANNER);
            }
            world_draw(1);
            break;

        case ST_CLEAR:
            for (i = 0; i < steps; i++) {
                frame++;
                stateT++;
                player_update();
                shots_update();
                items_update();
                fx_update();
                clouds_update();
            }
            if (stateT > 60 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                if (stage + 1 < STAGES) stage_start(stage + 1);
                else {
                    state = ST_END;
                    stateT = 0;
                }
            }
            if (state == ST_CLEAR) clear_draw();
            world_draw(1);
            break;

        case ST_OVER:
            for (i = 0; i < steps; i++) {
                frame++;
                stateT++;
                enemies_update();
                bullets_update();
                fx_update();
                clouds_update();
            }
            lines(12);
            center("SPIEL VORBEI");
            if (stateT > 90 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                name_start();
            }
            if (stateT > 600) name_start();
            world_draw(1);
            gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 0, Z_BANNER);
            break;

        case ST_END:
            frame += steps;
            stateT += steps;
            for (i = 0; i < steps; i++) {
                fx_update();
                clouds_update();
                if ((frame & 15) == 0) boom((PF_X + 20 + rnd(PF_W - 40)) * PIX, (30 + rnd(120)) * PIX, rnd(3) == 0, 0);
            }
            lines(4);
            center("DER SCHWARM IST BESIEGT!");
            lines(2);
            center("DER KERNTURM IST GEFALLEN.");
            lines(1);
            center("DER NORDEN IST FREI.");
            lines(3);
            center("DANKE FUERS SPIELEN!");
            lines(1);
            center("GEMACHT MIT DER PS1 IDE");
            lines(3);
            if (stateT > 120) center("X = WEITER");
            if (stateT > 120 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                name_start();
            }
            world_draw(1);
            gfx_rect_alpha(PF_X, 0, PF_W, GFX_SCREEN_H, 0, 0, 20, Z_BANNER);
            break;

        case ST_NAME:
            frame += steps;
            stateT += steps;
            name_update();
            if (state == ST_NAME) name_draw();
            world_draw(0);
            break;
        }

        gfx_frame_end();
    }
    return 0;
}
