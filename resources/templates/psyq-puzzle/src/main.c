/*
 * LICHTWEG - Puzzlespiel fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * In der alten Sternwarte sind die Kristalle erloschen. Lenke das Licht der Lampen mit
 * Spiegeln, Strahlteilern und Prismen so, dass jeder Kristall genau seine Farbe bekommt.
 *
 * Zeigt, wie ein Puzzlespiel aufgebaut ist:
 *   - Level als Text-Karten in levels.h. tools/gen-assets/puzzle-levels.js prueft mit einem
 *     Loeser, dass jedes Level loesbar ist, und berechnet die kleinste Zahl an Zuegen ("Ziel")
 *   - Lichtstrahlen verfolgen: Feld fuer Feld durch Spiegel, Strahlteiler (der Strahl teilt
 *     sich), Prismen (Weiss zerfaellt in Rot, Gruen und Blau) und Farbfilter. Farben sind Bits
 *     (Rot = 1, Gruen = 2, Blau = 4), Mischen ist deshalb einfach ein ODER
 *   - Strahlen mit additiver Transparenz: wo sich Licht kreuzt, mischen sich die Farben
 *   - Cursor mit Tastenwiederholung, Rueckgaengig ueber Schnappschuesse, Zuege zaehlen
 *   - Levelauswahl mit Fortschritt, gespeichert auf der Memory Card (ps1lib/card)
 *   - Sprites einfaerben (weisse Grafik mal Farbe), Lichtschein, Partikel
 *   - Musik als XA von der CD (ps1lib/music), Soundeffekte als VAG (ps1lib/sound)
 *
 * Die Grafiken erzeugt tools/gen-assets/puzzle-art.js; eigene PNGs mit derselben Aufteilung
 * funktionieren genauso (siehe A_* unten).
 *
 * Steuerung: Steuerkreuz = Cursor, X = Teil hinstellen / drehen, Kreis = Teil wegnehmen,
 *            Viereck = anderes Teil waehlen, Dreieck = rueckgaengig, SELECT = Level neu,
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
#include "levels.h"

/* ---- Spielfeld ------------------------------------------------------------------------------ */
#define CELL    24              /* Feldgroesse in Pixeln */
#define MAX_W   12
#define MAX_H   8
#define AREA_Y  28              /* Spielfeld zwischen Kopfzeile und Leiste unten */
#define AREA_H  192

#define COL_R 1                 /* Farben als Bits: Mischen = ODER */
#define COL_G 2
#define COL_B 4

/* Feldarten */
#define K_FLOOR   0
#define K_WALL    1
#define K_CHASM   2
#define K_LAMP    3
#define K_CRYSTAL 4
#define K_MIRROR  5
#define K_SPLIT   6
#define K_PRISM   7
#define K_FILTER  8

/* Teile, die der Spieler hinstellt (Nummer = Platz im Vorrat) */
#define PC_MIRROR 0
#define PC_SPLIT  1
#define PC_PRISM  2
#define PIECE_TYPES 3

typedef struct {
    u_char kind;
    u_char dir;     /* Lampe: 0 rechts, 1 unten, 2 links, 3 oben; Spiegel/Teiler: 0 = /, 1 = \ */
    u_char color;   /* Lampe und Filter: ihre Farbe; Kristall: die Farbe, die er braucht */
    u_char fixed;   /* 1 = gehoert zur Karte, 0 = vom Spieler hingestellt */
} Cell;

/* ---- Lage der Bilder in assets/pieces.png --------------------------------------------------- */
#define A_FLOOR    0, 0         /* u, v; 24x24 */
#define A_FLOOR2   24, 0
#define A_WALL     48, 0
#define A_CHASM    72, 0
#define A_LIP      96, 0
#define A_CURSOR   120, 0
#define A_CRYSTAL  144, 0
#define A_PLINTH   168, 0
#define A_MIRROR_U 0            /* v = 24, + dir * 24 */
#define A_SPLIT_U  48
#define A_PRISM    96, 24
#define A_FRAME    120, 24
#define A_GLASS    144, 24
#define A_RIVETS   168, 24
#define A_LAMP_V   48           /* u = dir * 24 */
#define A_LENS     96, 48       /* 8x8 */
#define A_GLOW     0, 72        /* 32x32 */
#define A_DIGIT_U  32           /* v = 72, je 8x12, 10 = "x" */
#define A_CHECK    120, 72      /* 12x12 */
#define A_CROWN    132, 72
#define A_LOCK     144, 72

/* ---- Tiefen (kleiner = weiter vorne) -------------------------------------------------------- */
#define Z_FADE    2
#define Z_TOP     3
#define Z_HUD     4
#define Z_PANEL   5
#define Z_DIM     6
#define Z_CURSOR  7
#define Z_PARTS   8
#define Z_SHINE   10
#define Z_BEAM    12
#define Z_PIECE   14
#define Z_PLINTH  15
#define Z_LIP     17
#define Z_FLOOR   18
#define Z_STARS   29
#define Z_SKY     30

#define ABS(a) ((a) < 0 ? -(a) : (a))

/* ---- Zustand -------------------------------------------------------------------------------- */
enum { ST_TITLE, ST_HELP, ST_SELECT, ST_PLAY, ST_PAUSE, ST_SOLVED, ST_END };
static int state = ST_TITLE, stateT, frame;

static Cell board[MAX_H][MAX_W];
static int bw, bh, bx0, by0;            /* Groesse in Feldern, linke obere Ecke in Pixeln */
static int level;
static int total[PIECE_TYPES], inv[PIECE_TYPES], selected;
static int curX, curY, moves;
static int fade = 255, fadeSpeed;

/* Strahlen: Strecken in Bildschirmpixeln, dazu die Farben an jedem Kristall */
typedef struct { short x0, y0, x1, y1; u_char c; } Seg;
#define MAX_SEGS 160
static Seg segs[MAX_SEGS];
static int nSegs;
static u_char hit[MAX_H][MAX_W];        /* Licht, das bei einem Kristall ankommt */
static u_char seen[MAX_H][MAX_W][4];    /* Farben, die schon in dieser Richtung durch das Feld liefen */
static u_char wasOk[MAX_H][MAX_W];      /* Kristall war vor dem letzten Zug schon richtig */
static int crystalsOk, crystalsAll;

/* Rueckgaengig: Schnappschuss der Spielerteile vor jedem Zug */
#define UNDO_MAX 64
typedef struct { u_char cells[MAX_H * MAX_W]; short moves; } Snapshot;
static Snapshot undoBuf[UNDO_MAX];
static int undoCount;

/* Partikel */
typedef struct { int x, y; short vx, vy; short life, max; u_char r, g, b; } Part;
#define MAX_PARTS 96
static Part parts[MAX_PARTS];

/* Spielstand auf der Memory Card */
typedef struct {
    u_char version;
    u_char solved[LEVELS];      /* 1 = geloest */
    u_char best[LEVELS];        /* wenigste Zuege, 0 = noch nie */
} SaveData;
static SaveData save;
static int cardState;           /* 0 = nichts, 1 = gespeichert, < 0 = Fehler (card_message) */
static int cardMsgT;
static int pendingSave;          /* nach dem Loesen kurz warten, dann speichern */
static const CardSave saveFile = { "BESLES-99999LICHTWEG", "LICHTWEG", (u_long *)ASSET_ICON };

static GfxTexture texPieces, texLogo;
static SoundSample sndPlace, sndTurn, sndLift, sndChime, sndUndo, sndDeny, sndSolved, sndMove, sndSelect;
static const XaTrack song = XATRACK_MUSIC;  /* aus assets.h: Datei, XA-File/-Channel, Laenge */

static const MenuItem titleItems[] = { { "SPIELEN" }, { "LEVEL WAEHLEN" }, { "STEUERUNG" } };
static const MenuItem pauseItems[] = { { "WEITER" }, { "NEU ANFANGEN" }, { "LEVEL WAEHLEN" }, { "ZUM TITEL" } };
static Menu titleMenu, pauseMenu;
static int sBar;                /* Textbereich fuer die Tastenhilfe unten rechts */
static int selCursor;           /* Levelauswahl */

static u_long seed = 0x2468ace1;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

/* ================================================================== Farben */

/* Anzeigefarbe einer Bit-Farbe: Summe der Anteile, scale 256 = voll */
static void color_rgb(int c, int scale, int *r, int *g, int *b)
{
    static const short comp[3][3] = { { 255, 64, 48 }, { 64, 255, 84 }, { 72, 120, 255 } };
    int k, rr = 0, gg = 0, bb = 0;
    for (k = 0; k < 3; k++) {
        if (!(c & (1 << k))) continue;
        rr += comp[k][0];
        gg += comp[k][1];
        bb += comp[k][2];
    }
    rr = rr * scale >> 8;
    gg = gg * scale >> 8;
    bb = bb * scale >> 8;
    *r = rr > 255 ? 255 : rr;
    *g = gg > 255 ? 255 : gg;
    *b = bb > 255 ? 255 : bb;
}

static int color_of(char ch)
{
    switch (ch) {
    case 'R': case 'r': return COL_R;
    case 'G': case 'g': return COL_G;
    case 'B': case 'b': return COL_B;
    case 'Y': case 'y': return COL_R | COL_G;
    case 'C': case 'c': return COL_G | COL_B;
    case 'M': case 'm': return COL_R | COL_B;
    default:            return COL_R | COL_G | COL_B;   /* W, w */
    }
}

/* ================================================================== Zeichnen */

/* Ausschnitt aus pieces.png; r,g,b: 128 = Originalfarbe (weisse Teile werden damit eingefaerbt);
   blend: 0 = deckend, 1 = halb durchsichtig, 2 = Licht (addieren) */
static void sprite(int u, int v, int w, int h, int x, int y, int r, int g, int b, int blend, int z)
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
    setUV0(s, texPieces.u + u, texPieces.v + v);
    s->clut = texPieces.clut;
    setRGB0(s, r, g, b);
    addPrim(gfx_ot() + z, s);
    /* SPRT hat keine eigene Texture Page: vorher setzen; Bits 5-6 = Mischmodus */
    setDrawTPage(tp, 0, 1, (texPieces.tpage & ~0x60) | (blend == 2 ? 0x20 : 0));
    addPrim(gfx_ot() + z, tp);
}

/* Ausschnitt vergroessert/verkleinert (POLY_FT4 hat seine Texture Page selbst) */
static void sprite_scaled(int u, int v, int w, int h, int x, int y, int dw, int dh, int r, int g, int b, int blend, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    if (blend) setSemiTrans(p, 1);
    setXYWH(p, x, y, dw, dh);
    setUVWH(p, texPieces.u + u, texPieces.v + v, w - 1, h - 1);
    p->tpage = (texPieces.tpage & ~0x60) | (blend == 2 ? 0x20 : 0);
    p->clut  = texPieces.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}

/* weicher Lichtschein um (cx, cy) */
static void glow(int cx, int cy, int size, int r, int g, int b, int z)
{
    sprite_scaled(A_GLOW, 32, 32, cx - size / 2, cy - size / 2, size, size, r, g, b, 2, z);
}

static void digits(int x, int y, int value, int z)   /* ohne fuehrende Nullen */
{
    int n = 1, v = value, i;
    while (v >= 10) {
        v /= 10;
        n++;
    }
    for (i = n - 1; i >= 0; i--) {
        sprite(A_DIGIT_U + (value % 10) * 8, 72, 8, 12, x + i * 8, y, 128, 128, 128, 0, z);
        value /= 10;
    }
}

/* Abblenden: 0 = nichts, 255 = schwarz. Mischmodus 2 zieht die Farbe vom Bild ab. */
static void fade_draw(int level)
{
    TILE *t;
    DR_TPAGE *tp;
    if (level <= 0) return;
    if (level >= 255) {
        gfx_rect(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_FADE);
        return;
    }
    t  = (TILE *)gfx_alloc(sizeof(TILE));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, level, level, level);
    addPrim(gfx_ot() + Z_FADE, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 2, 0, 0));
    addPrim(gfx_ot() + Z_FADE, tp);
}

/* abdunkeln, ohne dunkle Farben ganz zu verschlucken: jede Lage halbiert die Helligkeit */
static void dim(int layers, int z)
{
    while (layers-- > 0) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, z);
}

/* ---- Licht: Rechtecke, die sich zum Hintergrund addieren --------------------------------- */
static void light_rect(u_long *ot, int x, int y, int w, int h, int r, int g, int b)
{
    TILE *t;
    if (w <= 0 || h <= 0 || (r | g | b) == 0) return;
    t = (TILE *)gfx_alloc(sizeof(TILE));
    if (!t) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    addPrim(ot, t);
}

/* Lichtstrahl von (x0,y0) nach (x1,y1), waagerecht oder senkrecht: weicher Saum, heller Kern */
static void beam(u_long *ot, int x0, int y0, int x1, int y1, int c, int scale)
{
    int r, g, b, x, y, w, h;
    color_rgb(c, scale, &r, &g, &b);
    if (y0 == y1) {                             /* waagerecht */
        x = x0 < x1 ? x0 : x1;
        w = ABS(x1 - x0);
        light_rect(ot, x, y0 - 4, w, 9, r / 6, g / 6, b / 6);
        light_rect(ot, x, y0 - 1, w, 3, r / 2, g / 2, b / 2);
        light_rect(ot, x, y0, w, 1, r, g, b);
    } else {                                    /* senkrecht */
        y = y0 < y1 ? y0 : y1;
        h = ABS(y1 - y0);
        light_rect(ot, x0 - 4, y, 9, h, r / 6, g / 6, b / 6);
        light_rect(ot, x0 - 1, y, 3, h, r / 2, g / 2, b / 2);
        light_rect(ot, x0, y, 1, h, r, g, b);
    }
}

/* Mischmodus 1 (addieren) fuer alles ohne Textur in dieser Tiefe: zuletzt eingehaengt = zuerst
   ausgefuehrt */
static void additive_slot(u_long *ot)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(ot, tp);
}

/* ---- Hintergrund ---------------------------------------------------------------------------- */
static void sky_draw(void)
{
    POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    if (!p) return;
    setPolyG4(p);
    setXYWH(p, 0, 0, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(p, 4, 6, 20);
    setRGB1(p, 4, 6, 20);
    setRGB2(p, 26, 18, 52);
    setRGB3(p, 26, 18, 52);
    addPrim(gfx_ot() + Z_SKY, p);
}

static void stars_draw(void)
{
    int i;
    for (i = 0; i < 60; i++) {
        u_long h = (u_long)(i + 7) * 2654435761u;
        int x = (int)((h >> 5) % 320), y = (int)((h >> 15) % 240);
        int b = ((frame + i * 29) & 127) < 8 ? 230 : 70 + (int)(h % 90);
        gfx_rect(x, y, 1, 1, b, b, b + 20 > 255 ? 255 : b + 20, Z_STARS);
    }
}

/* ================================================================== Strahlen verfolgen */

static const int DX[4] = { 1, 0, -1, 0 };
static const int DY[4] = { 0, 1, 0, -1 };
static const u_char REFLECT[2][4] = { { 3, 2, 1, 0 }, { 1, 0, 3, 2 } };   /* Spiegel / und \ */

typedef struct { signed char x, y, d; u_char c; short sx, sy; } Ray;
#define MAX_RAYS 32

static int cell_cx(int x) { return bx0 + x * CELL + CELL / 2; }
static int cell_cy(int y) { return by0 + y * CELL + CELL / 2; }

static void seg_add(int x0, int y0, int x1, int y1, int c)
{
    Seg *s;
    if ((x0 == x1 && y0 == y1) || nSegs >= MAX_SEGS) return;
    s = &segs[nSegs++];
    s->x0 = (short)x0;
    s->y0 = (short)y0;
    s->x1 = (short)x1;
    s->y1 = (short)y1;
    s->c = (u_char)c;
}

/* Alle Strahlen von den Lampen aus Feld fuer Feld verfolgen. Ein Strahl endet an Mauern, Lampen
   und Kristallen; Spiegel lenken ihn um, Teiler und Prismen schicken weitere Strahlen los.
   seen[][] merkt sich, welche Farben schon in welcher Richtung durch ein Feld liefen: so enden
   Kreise und doppelte Wege von selbst. */
static void trace(void)
{
    Ray rays[MAX_RAYS], r;
    int nr = 0, x, y, d, c, nc, sx, sy, ex, ey, k;
    Cell *cell;

    nSegs = 0;
    for (y = 0; y < MAX_H; y++) for (x = 0; x < MAX_W; x++) {
        hit[y][x] = 0;
        for (k = 0; k < 4; k++) seen[y][x][k] = 0;
    }
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        cell = &board[y][x];
        if (cell->kind != K_LAMP || nr >= MAX_RAYS) continue;
        r.x = (signed char)x;
        r.y = (signed char)y;
        r.d = (signed char)cell->dir;
        r.c = cell->color;
        r.sx = (short)(cell_cx(x) + DX[cell->dir] * 9);    /* ab der Linse */
        r.sy = (short)(cell_cy(y) + DY[cell->dir] * 9);
        rays[nr++] = r;
    }

    while (nr > 0) {
        r = rays[--nr];
        x = r.x;
        y = r.y;
        d = r.d;
        c = r.c;
        sx = r.sx;
        sy = r.sy;
        for (;;) {
            x += DX[d];
            y += DY[d];
            ex = cell_cx(x) - DX[d] * CELL / 2;         /* Eintrittskante des neuen Feldes */
            ey = cell_cy(y) - DY[d] * CELL / 2;
            if (x < 0 || y < 0 || x >= bw || y >= bh) {
                seg_add(sx, sy, ex, ey, c);
                break;
            }
            nc = c & ~seen[y][x][d];
            if (!nc) {                                  /* diesen Weg ging schon dasselbe Licht */
                seg_add(sx, sy, ex, ey, c);
                break;
            }
            seen[y][x][d] |= (u_char)nc;
            if (nc != c) {                              /* nur ein Teil der Farben ist neu */
                seg_add(sx, sy, ex, ey, c);
                sx = ex;
                sy = ey;
                c = nc;
            }
            cell = &board[y][x];
            if (cell->kind == K_WALL || cell->kind == K_LAMP) {
                seg_add(sx, sy, ex, ey, c);
                break;
            }
            if (cell->kind == K_CRYSTAL) {
                hit[y][x] |= (u_char)c;
                seg_add(sx, sy, cell_cx(x), cell_cy(y) - 2, c);
                break;
            }
            if (cell->kind == K_FLOOR || cell->kind == K_CHASM) continue;

            /* alles andere wirkt in der Mitte des Feldes */
            ex = cell_cx(x);
            ey = cell_cy(y);
            if (cell->kind == K_FILTER) {
                nc = c & cell->color;
                if (nc != c) {
                    seg_add(sx, sy, ex, ey, c);
                    sx = ex;
                    sy = ey;
                }
                if (!nc) break;
                c = nc;
                continue;
            }
            seg_add(sx, sy, ex, ey, c);
            sx = ex;
            sy = ey;
            if (cell->kind == K_MIRROR) {
                d = REFLECT[cell->dir][d];
            } else if (cell->kind == K_SPLIT) {         /* Teiler: ein Teil prallt ab, der Rest geht durch */
                if (nr < MAX_RAYS) {
                    r.x = (signed char)x;
                    r.y = (signed char)y;
                    r.d = (signed char)REFLECT[cell->dir][d];
                    r.c = (u_char)c;
                    r.sx = (short)ex;
                    r.sy = (short)ey;
                    rays[nr++] = r;
                }
            } else if (cell->kind == K_PRISM) {         /* Rot knickt links ab, Blau rechts, Gruen geradeaus */
                r.x = (signed char)x;
                r.y = (signed char)y;
                r.sx = (short)ex;
                r.sy = (short)ey;
                if ((c & COL_R) && nr < MAX_RAYS) {
                    r.d = (signed char)((d + 3) & 3);
                    r.c = COL_R;
                    rays[nr++] = r;
                }
                if ((c & COL_B) && nr < MAX_RAYS) {
                    r.d = (signed char)((d + 1) & 3);
                    r.c = COL_B;
                    rays[nr++] = r;
                }
                if (!(c & COL_G)) break;
                c = COL_G;
            }
        }
    }

    crystalsOk = crystalsAll = 0;
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        if (board[y][x].kind != K_CRYSTAL) continue;
        crystalsAll++;
        if (hit[y][x] == board[y][x].color) crystalsOk++;
    }
}

/* ================================================================== Partikel */

static void particle(int x, int y, int vx, int vy, int life, int r, int g, int b)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (p->life > 0) continue;
        p->x = x << 8;
        p->y = y << 8;
        p->vx = (short)vx;
        p->vy = (short)vy;
        p->life = p->max = (short)life;
        p->r = (u_char)r;
        p->g = (u_char)g;
        p->b = (u_char)b;
        return;
    }
}

static void burst(int x, int y, int n, int c)
{
    int r, g, b, a;
    color_rgb(c, 256, &r, &g, &b);
    while (n-- > 0) {
        a = rnd(4096);
        particle(x, y, (isin(a) * (80 + rnd(260))) >> 12, (icos(a) * (80 + rnd(260))) >> 12, 30 + rnd(30), r, g, b);
    }
}

static void parts_update(void)
{
    int i;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (p->life <= 0) continue;
        p->life--;
        p->x += p->vx;
        p->y += p->vy;
        p->vx = (short)(p->vx * 15 / 16);
        p->vy = (short)(p->vy * 15 / 16 + 4);
    }
}

static void parts_draw(void)
{
    u_long *ot = gfx_ot() + Z_PARTS;
    int i, k;
    for (i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (p->life <= 0) continue;
        k = p->life * 256 / p->max;
        light_rect(ot, (p->x >> 8) - 1, (p->y >> 8) - 1, 2, 2, p->r * k >> 8, p->g * k >> 8, p->b * k >> 8);
    }
    additive_slot(ot);
}

/* ================================================================== Level */

static void level_load(int n)
{
    const LevelDef *L = &levels[n];
    int x, y, lamp = 0, best = 9999, dist;
    char ch;
    Cell *c;

    level = n;
    bh = L->h;
    for (bw = 0; L->rows[0][bw]; bw++) ;
    for (y = 0; y < MAX_H; y++) for (x = 0; x < MAX_W; x++) {
        c = &board[y][x];
        c->kind = K_WALL;
        c->dir = c->color = 0;
        c->fixed = 1;
        wasOk[y][x] = 0;
        if (x >= bw || y >= bh) continue;
        ch = L->rows[y][x];
        switch (ch) {
        case '.': c->kind = K_FLOOR; c->fixed = 0; break;
        case ',': c->kind = K_CHASM; break;
        case '>': c->kind = K_LAMP; c->dir = 0; break;
        case 'v': c->kind = K_LAMP; c->dir = 1; break;
        case '<': c->kind = K_LAMP; c->dir = 2; break;
        case '^': c->kind = K_LAMP; c->dir = 3; break;
        case '/': c->kind = K_MIRROR; c->dir = 0; break;
        case '\\': c->kind = K_MIRROR; c->dir = 1; break;
        case '%': c->kind = K_SPLIT; c->dir = 0; break;
        case '&': c->kind = K_SPLIT; c->dir = 1; break;
        case 'P': c->kind = K_PRISM; break;
        case 'r': case 'g': case 'b': case 'y': case 'c': case 'm': case 'w':
            c->kind = K_CRYSTAL;
            c->color = (u_char)color_of(ch);
            break;
        case 'R': case 'G': case 'B': case 'Y': case 'C': case 'M':
            c->kind = K_FILTER;
            c->color = (u_char)color_of(ch);
            break;
        default: break;                                 /* '#' und Unbekanntes: Mauer */
        }
        if (c->kind == K_LAMP) c->color = (u_char)color_of(L->farben[lamp++]);
    }
    total[PC_MIRROR] = inv[PC_MIRROR] = L->spiegel;
    total[PC_SPLIT] = inv[PC_SPLIT] = L->teiler;
    total[PC_PRISM] = inv[PC_PRISM] = L->prismen;
    for (selected = 0; selected < PIECE_TYPES - 1 && !total[selected]; selected++) ;

    bx0 = (GFX_SCREEN_W - bw * CELL) / 2;
    by0 = AREA_Y + (AREA_H - bh * CELL) / 2;
    /* Cursor auf den freien Boden, der der Mitte am naechsten liegt */
    curX = bw / 2;
    curY = bh / 2;
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        if (board[y][x].kind != K_FLOOR) continue;
        dist = ABS(x * 2 - bw) + ABS(y * 2 - bh);
        if (dist < best) {
            best = dist;
            curX = x;
            curY = y;
        }
    }
    moves = 0;
    undoCount = 0;
    trace();
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) wasOk[y][x] = board[y][x].kind == K_CRYSTAL && hit[y][x] == board[y][x].color;
}

/* ---- Zuege ---------------------------------------------------------------------------------- */
static int piece_code(const Cell *c)    /* Spielerteil als Zahl fuer die Schnappschuesse */
{
    if (c->fixed) return 0;
    if (c->kind == K_MIRROR) return 1 + c->dir;
    if (c->kind == K_SPLIT) return 3 + c->dir;
    if (c->kind == K_PRISM) return 5;
    return 0;
}

static void snapshot_push(void)
{
    Snapshot *s;
    int x, y;
    if (undoCount == UNDO_MAX) {                        /* voll: den aeltesten vergessen */
        for (x = 1; x < UNDO_MAX; x++) undoBuf[x - 1] = undoBuf[x];
        undoCount--;
    }
    s = &undoBuf[undoCount++];
    for (y = 0; y < MAX_H; y++) for (x = 0; x < MAX_W; x++) s->cells[y * MAX_W + x] = (u_char)piece_code(&board[y][x]);
    s->moves = (short)moves;
}

static void snapshot_pop(void)
{
    Snapshot *s = &undoBuf[--undoCount];
    int x, y, p;
    Cell *c;
    inv[PC_MIRROR] = total[PC_MIRROR];
    inv[PC_SPLIT] = total[PC_SPLIT];
    inv[PC_PRISM] = total[PC_PRISM];
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        c = &board[y][x];
        if (c->fixed) continue;
        p = s->cells[y * MAX_W + x];
        c->kind = K_FLOOR;
        c->dir = 0;
        if (p == 1 || p == 2) { c->kind = K_MIRROR; c->dir = (u_char)(p - 1); inv[PC_MIRROR]--; }
        if (p == 3 || p == 4) { c->kind = K_SPLIT; c->dir = (u_char)(p - 3); inv[PC_SPLIT]--; }
        if (p == 5) { c->kind = K_PRISM; inv[PC_PRISM]--; }
    }
    moves = s->moves;
}

static void level_solved(void);

/* nach jedem Zug: Licht neu verfolgen, frisch leuchtende Kristalle feiern */
static void after_change(void)
{
    int x, y, ok, any = 0;
    trace();
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        if (board[y][x].kind != K_CRYSTAL) continue;
        ok = hit[y][x] == board[y][x].color;
        if (ok && !wasOk[y][x]) {
            burst(cell_cx(x), cell_cy(y), 14, board[y][x].color);
            any = 1;
        }
        wasOk[y][x] = (u_char)ok;
    }
    if (crystalsOk == crystalsAll) level_solved();
    else if (any) sfx(&sndChime);
}

static void play_input(void)
{
    Cell *c = &board[curY][curX];
    int i;

    if (pad_repeat(0, PADLleft) && curX > 0) curX--;
    if (pad_repeat(0, PADLright) && curX < bw - 1) curX++;
    if (pad_repeat(0, PADLup) && curY > 0) curY--;
    if (pad_repeat(0, PADLdown) && curY < bh - 1) curY++;
    c = &board[curY][curX];

    if (pad_pressed(0, PADRleft)) {                     /* Viereck: naechste Teil-Art */
        for (i = 1; i <= PIECE_TYPES; i++) {
            int t = (selected + i) % PIECE_TYPES;
            if (total[t]) {
                if (t != selected) sfx(&sndMove);
                selected = t;
                break;
            }
        }
    }

    if (pad_pressed(0, PADRdown)) {                     /* X: hinstellen oder drehen */
        if (c->kind == K_FLOOR && !c->fixed) {
            if (!inv[selected]) {
                sfx(&sndDeny);
                return;
            }
            snapshot_push();
            inv[selected]--;
            c->kind = selected == PC_MIRROR ? K_MIRROR : selected == PC_SPLIT ? K_SPLIT : K_PRISM;
            c->dir = 0;
            moves++;
            sfx(&sndPlace);
            after_change();
        } else if (!c->fixed && (c->kind == K_MIRROR || c->kind == K_SPLIT)) {
            snapshot_push();
            c->dir ^= 1;
            moves++;
            sfx(&sndTurn);
            after_change();
        } else {
            sfx(&sndDeny);                              /* Mauer, feste Teile, Prisma drehen */
        }
        return;
    }

    if (pad_pressed(0, PADRright)) {                    /* Kreis: wegnehmen */
        if (!c->fixed && (c->kind == K_MIRROR || c->kind == K_SPLIT || c->kind == K_PRISM)) {
            snapshot_push();
            i = c->kind == K_MIRROR ? PC_MIRROR : c->kind == K_SPLIT ? PC_SPLIT : PC_PRISM;
            inv[i]++;
            selected = i;
            c->kind = K_FLOOR;
            c->dir = 0;
            moves++;
            sfx(&sndLift);
            after_change();
        } else {
            sfx(&sndDeny);
        }
        return;
    }

    if (pad_pressed(0, PADRup)) {                       /* Dreieck: rueckgaengig */
        if (undoCount) {
            snapshot_pop();
            sfx(&sndUndo);
            after_change();
        } else {
            sfx(&sndDeny);
        }
        return;
    }

    if (pad_pressed(0, PADselect) && moves) {           /* SELECT: von vorn (laesst sich zuruecknehmen) */
        int x, y;
        snapshot_push();
        for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
            if (board[y][x].fixed) continue;
            board[y][x].kind = K_FLOOR;
            board[y][x].dir = 0;
        }
        inv[PC_MIRROR] = total[PC_MIRROR];
        inv[PC_SPLIT] = total[PC_SPLIT];
        inv[PC_PRISM] = total[PC_PRISM];
        moves = 0;
        sfx(&sndUndo);
        after_change();
    }
}

/* ---- Speichern ------------------------------------------------------------------------------ */
static void save_progress(void)
{
    int r = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardState = r == CARD_OK ? 1 : r;
    cardMsgT = 150;
}

static void level_solved(void)
{
    int improved = !save.solved[level] || !save.best[level] || moves < save.best[level];
    state = ST_SOLVED;
    stateT = 0;
    sfx(&sndSolved);
    music_volume(0x1800);
    save.solved[level] = 1;
    if (!save.best[level] || moves < save.best[level]) save.best[level] = (u_char)(moves > 255 ? 255 : moves);
    pendingSave = improved;            /* gespeichert wird gleich im Ergebnisbild (dauert eine halbe Sekunde) */
}

static int unlocked(int n)
{
    return n == 0 || save.solved[n] || save.solved[n - 1];
}

/* ================================================================== Bild */

static void board_draw(void)
{
    int x, y, px, py, r, g, b, k, ok, pulse, n, i;
    Cell *c;

    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        c = &board[y][x];
        px = bx0 + x * CELL;
        py = by0 + y * CELL;
        if (c->kind == K_WALL) {
            sprite(A_WALL, CELL, CELL, px, py, 128, 128, 128, 0, Z_FLOOR);
            continue;
        }
        if (c->kind == K_CHASM) {
            sprite(A_CHASM, CELL, CELL, px, py, 128, 128, 128, 0, Z_FLOOR);
            if (y > 0 && board[y - 1][x].kind != K_CHASM) sprite(A_LIP, CELL, CELL, px, py, 128, 128, 128, 0, Z_LIP);
        } else {
            if ((x * 7 + y * 13) % 5 == 0) sprite(A_FLOOR2, CELL, CELL, px, py, 128, 128, 128, 0, Z_FLOOR);
            else sprite(A_FLOOR, CELL, CELL, px, py, 128, 128, 128, 0, Z_FLOOR);
        }

        switch (c->kind) {
        case K_MIRROR:
        case K_SPLIT:
            /* feste Teile etwas dunkler und mit Nieten */
            k = c->fixed ? 100 : 128;
            sprite((c->kind == K_MIRROR ? A_MIRROR_U : A_SPLIT_U) + c->dir * CELL, 24, CELL, CELL, px, py, k, k, k + 6, 0, Z_PIECE);
            if (c->fixed) sprite(A_RIVETS, CELL, CELL, px, py, 128, 128, 128, 0, Z_PIECE - 1);
            break;
        case K_PRISM:
            k = c->fixed ? 100 : 128;
            sprite(A_PRISM, CELL, CELL, px, py, k, k, k + 6, 0, Z_PIECE);
            if (c->fixed) sprite(A_RIVETS, CELL, CELL, px, py, 128, 128, 128, 0, Z_PIECE - 1);
            break;
        case K_FILTER:
            color_rgb(c->color, 200, &r, &g, &b);
            sprite(A_FRAME, CELL, CELL, px, py, 128, 128, 128, 0, Z_PIECE);
            sprite(A_GLASS, CELL, CELL, px, py, r, g, b, 1, Z_PIECE);
            break;
        case K_LAMP:
            color_rgb(c->color, 256, &r, &g, &b);
            sprite(c->dir * CELL, A_LAMP_V, CELL, CELL, px, py, 128, 128, 128, 0, Z_PIECE);
            sprite(A_LENS, 8, 8, px + 8 + DX[c->dir] * 9, py + 8 + DY[c->dir] * 9, r, g, b, 2, Z_SHINE);
            glow(px + 12 + DX[c->dir] * 10, py + 12 + DY[c->dir] * 10, 30, r / 2, g / 2, b / 2, Z_SHINE);
            break;
        case K_CRYSTAL:
            ok = hit[y][x] == c->color;
            pulse = isin(frame * 48 + x * 600) >> 7;    /* -32..32 */
            /* hell, wenn richtig; halb, wenn falsches Licht ankommt; sonst gedaempft */
            color_rgb(c->color, ok ? 220 + pulse : hit[y][x] ? 130 + (pulse >> 1) : 90, &r, &g, &b);
            sprite(A_PLINTH, CELL, CELL, px, py, 128, 128, 128, 0, Z_PLINTH);
            sprite(A_CRYSTAL, CELL, CELL, px, py - 3, r, g, b, 0, Z_PIECE);
            if (ok) {
                color_rgb(c->color, 150 + pulse, &r, &g, &b);
                glow(px + 12, py + 9, 52 + (pulse >> 2), r, g, b, Z_SHINE);
                if (((frame + x * 11 + y * 5) & 15) == 0) burst(px + 4 + rnd(16), py + 2 + rnd(12), 1, c->color);
            } else if (hit[y][x]) {
                color_rgb(hit[y][x], 70, &r, &g, &b);
                glow(px + 12, py + 9, 30, r, g, b, Z_SHINE);
            }
            /* Punkte unter dem Kristall: gebrauchte Anteile (hell = kommt an), blinkend = zu viel */
            for (k = 0, n = 0; k < 3; k++) if ((c->color | hit[y][x]) & (1 << k)) n++;
            for (k = 0, i = 0; k < 3; k++) {
                int need = c->color & (1 << k), got = hit[y][x] & (1 << k), s;
                if (!need && !got) continue;
                s = need ? (got ? 256 : 70) : ((frame & 16) ? 256 : 40);
                color_rgb(1 << k, s, &r, &g, &b);
                gfx_rect(px + 12 - n * 3 + i * 6, py + 20, 4, 3, r, g, b, Z_PIECE - 1);
                i++;
            }
            break;
        default:
            break;
        }
    }
}

static void beams_draw(int extra)
{
    u_long *ot = gfx_ot() + Z_BEAM;
    int i, k, len, pos, dx, dy, r, g, b, scale = 216 + (isin(frame * 40) >> 8) + extra;
    Seg *s;
    for (i = 0; i < nSegs; i++) {
        s = &segs[i];
        beam(ot, s->x0, s->y0, s->x1, s->y1, s->c, scale);
        /* Funken, die den Strahl entlang wandern */
        len = ABS(s->x1 - s->x0) + ABS(s->y1 - s->y0);
        dx = s->x1 > s->x0 ? 1 : s->x1 < s->x0 ? -1 : 0;
        dy = s->y1 > s->y0 ? 1 : s->y1 < s->y0 ? -1 : 0;
        color_rgb(s->c, 200, &r, &g, &b);
        for (k = 0; k < len; k += 36) {
            pos = (frame * 2 + k + i * 13) % len;
            light_rect(ot, s->x0 + dx * pos - 1, s->y0 + dy * pos - 1, 2, 2, r, g, b);
        }
    }
    additive_slot(ot);
}

static void cursor_draw(void)
{
    Cell *c = &board[curY][curX];
    int px = bx0 + curX * CELL, py = by0 + curY * CELL, k = 170 + (isin(frame * 96) >> 6);
    int canPlace = c->kind == K_FLOOR && !c->fixed && inv[selected];
    if (canPlace) {                                     /* Vorschau des Teils, halb durchsichtig */
        if (selected == PC_PRISM) sprite(A_PRISM, CELL, CELL, px, py, 128, 128, 128, 1, Z_CURSOR + 1);
        else sprite(selected == PC_MIRROR ? A_MIRROR_U : A_SPLIT_U, 24, CELL, CELL, px, py, 128, 128, 128, 1, Z_CURSOR + 1);
    }
    if (canPlace || (!c->fixed && c->kind != K_FLOOR)) sprite(A_CURSOR, CELL, CELL, px, py, k, k, k * 3 / 4, 0, Z_CURSOR);
    else sprite(A_CURSOR, CELL, CELL, px, py, k / 2, k / 2, k / 2, 0, Z_CURSOR);
}

/* Kopfzeile links, rechts buendig ein zweiter Text (der Debug-Textbereich ist 36 Zeichen breit) */
static void text_line(const char *left, const char *right)
{
    int n = 0, m = 0, i;
    while (left[n]) n++;
    while (right[m]) m++;
    FntPrint(gfx_text_debug(), "%s", left);
    for (i = n + m; i < 36; i++) FntPrint(gfx_text_debug(), " ");
    FntPrint(gfx_text_debug(), "%s\n", right);
}

/* Die grossen Texte nutzen den Debug-Textbereich (36 Zeichen breit, ab 16,16). Alle Text-
   bereiche teilen sich 1024 Zeichen, deshalb gibt es keinen eigenen fuer jeden Bildschirm. */
static void center(const char *text)
{
    int n = 0, i;
    while (text[n]) n++;
    for (i = 0; i < (36 - n) / 2; i++) FntPrint(gfx_text_debug(), " ");
    FntPrint(gfx_text_debug(), "%s\n", text);
}

static void hud_draw(void)
{
    static char left[40], right[16];
    const char *name = levels[level].name;
    int i = 0, k, x, t, v;
    Cell *c = &board[curY][curX];

    /* "12 NAME" links, "ZUEGE n" rechts */
    v = level + 1;
    if (v >= 10) left[i++] = (char)('0' + v / 10);
    left[i++] = (char)('0' + v % 10);
    left[i++] = ' ';
    for (k = 0; name[k] && i < 24; k++) left[i++] = name[k];
    left[i] = 0;
    i = 0;
    for (k = 0; "ZUEGE "[k]; k++) right[i++] = "ZUEGE "[k];
    if (moves >= 100) right[i++] = (char)('0' + moves / 100 % 10);
    if (moves >= 10) right[i++] = (char)('0' + moves / 10 % 10);
    right[i++] = (char)('0' + moves % 10);
    right[i] = 0;
    text_line(left, right);

    /* Vorrat unten links: Teil, "x", Anzahl; das gewaehlte hell hinterlegt */
    x = 12;
    for (t = 0; t < PIECE_TYPES; t++) {
        if (!total[t]) continue;
        k = inv[t] ? 128 : 60;
        if (t == selected) gfx_rect_alpha(x - 2, 220, 42, 19, 120, 110, 60, Z_PANEL);
        if (t == PC_PRISM) sprite_scaled(A_PRISM, CELL, CELL, x, 221, 18, 18, k, k, k, 0, Z_HUD);
        else sprite_scaled(t == PC_MIRROR ? A_MIRROR_U : A_SPLIT_U, 24, CELL, CELL, x, 221, 18, 18, k, k, k, 0, Z_HUD);
        sprite(A_DIGIT_U + 80, 72, 8, 12, x + 20, 225, 128, 128, 128, 0, Z_HUD);
        digits(x + 28, 225, inv[t], Z_HUD);
        x += 44;
    }
    /* Tastenhilfe passend zum Feld unter dem Cursor */
    if (cardMsgT > 0) {
        FntPrint(sBar, "%s", cardState == 1 ? "GESPEICHERT" : card_message(cardState));
    } else if (c->kind == K_FLOOR && !c->fixed) {
        FntPrint(sBar, inv[selected] ? "X SETZEN" : "KEINE TEILE MEHR");
    } else if (!c->fixed && c->kind == K_PRISM) {
        FntPrint(sBar, "KREIS WEG");
    } else if (!c->fixed && c->kind != K_FLOOR) {
        FntPrint(sBar, "X DREHEN  KREIS WEG");
    }
}

static void world_draw(int withCursor, int extraLight)
{
    sky_draw();
    stars_draw();
    board_draw();
    beams_draw(extraLight);
    parts_draw();
    if (withCursor) cursor_draw();
}

/* ---- Titel ---------------------------------------------------------------------------------- */
static void title_beams(void)
{
    u_long *ot = gfx_ot() + Z_BEAM;
    int i, y, x;
    for (i = 0; i < 3; i++) {
        y = 100 + i * 46 + (isin(frame * 9 + i * 1365) * 18 >> 12);
        x = 70 + i * 90 + (isin(frame * 7 + i * 2000) * 26 >> 12);
        beam(ot, 0, y, GFX_SCREEN_W, y, 1 << i, 200);
        beam(ot, x, 0, x, GFX_SCREEN_H, 1 << ((i + 1) % 3), 200);
    }
    additive_slot(ot);
}

static void title_draw(int logo, int dark)
{
    sky_draw();
    stars_draw();
    title_beams();
    dim(dark, Z_DIM);
    if (logo) {
        POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));   /* Schriftzug */
        if (p) {
            setPolyFT4(p);
            setXYWH(p, 32, 26, 256, 48);
            setUVWH(p, texLogo.u, texLogo.v, 255, 47);
            p->tpage = texLogo.tpage;
            p->clut = texLogo.clut;
            setRGB0(p, 128, 128, 128);
            addPrim(gfx_ot() + Z_HUD, p);
        }
        glow(160, 50, 200, 40, 40, 60, Z_SHINE);
        parts_draw();
    }
}

static void help_draw(void)
{
    /* Achtung: der Debug-Textbereich fasst 384 Zeichen (mit Leerzeichen und Zeilenumbruechen) */
    int s = gfx_text_debug();
    FntPrint(s, "\n");
    center("STEUERUNG");
    FntPrint(s, "\n");
    FntPrint(s, "KREUZ    CURSOR\n");
    FntPrint(s, "X        SETZEN / DREHEN\n");
    FntPrint(s, "KREIS    WEGNEHMEN\n");
    FntPrint(s, "VIERECK  TEIL WECHSELN\n");
    FntPrint(s, "DREIECK  RUECKGAENGIG\n");
    FntPrint(s, "SELECT   NEU ANFANGEN\n");
    FntPrint(s, "\n");
    FntPrint(s, "JEDER KRISTALL BRAUCHT GENAU\n");
    FntPrint(s, "SEINE FARBE. LICHT MISCHT SICH:\n");
    FntPrint(s, "ROT+GRUEN=GELB  GRUEN+BLAU=TUERKIS\n");
    FntPrint(s, "ROT+BLAU=MAGENTA  ALLE=WEISS\n");
    FntPrint(s, "\n");
    FntPrint(s, "PRISMA: ROT LINKS, BLAU RECHTS\n");
    FntPrint(s, "FILTER: NUR IHRE FARBE GEHT DURCH\n");
    FntPrint(s, "\n");
    center("X = ZURUECK");
}

/* Levelauswahl: 4 x 3 Kacheln */
static void select_draw(void)
{
    int i, x, y, k, sel;
    static char line[40];
    const char *name;
    for (i = 0; i < LEVELS; i++) {
        x = 36 + (i & 3) * 64;
        y = 40 + (i >> 2) * 50;
        sel = i == selCursor;
        k = unlocked(i) ? 128 : 60;
        gfx_rect_alpha(x, y, 56, 42, sel ? 130 : 30, sel ? 120 : 34, sel ? 60 : 70, Z_PANEL);
        if (sel) sprite_scaled(A_CURSOR, CELL, CELL, x - 2, y - 2, 60, 46, 255, 230, 160, 0, Z_HUD);
        if (!unlocked(i)) {
            sprite(A_LOCK, 12, 12, x + 22, y + 15, 128, 128, 128, 0, Z_TOP);
            continue;
        }
        digits(x + (i >= 9 ? 20 : 24), y + 6, i + 1, Z_TOP);
        if (save.solved[i]) sprite(A_CHECK, 12, 12, x + 6, y + 26, k, k, k, 0, Z_TOP);
        if (save.best[i] && save.best[i] <= levels[i].ziel) sprite(A_CROWN, 12, 12, x + 38, y + 26, k, k, k, 0, Z_TOP);
    }
    FntPrint(gfx_text_debug(), "\n");
    center("LEVEL WAEHLEN");
    FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n");
    name = unlocked(selCursor) ? levels[selCursor].name : "NOCH VERSCHLOSSEN";
    center(name);
    FntPrint(gfx_text_debug(), "\n");
    if (unlocked(selCursor)) {
        for (i = 0, k = 0; "ZIEL "[k]; k++) line[i++] = "ZIEL "[k];
        if (levels[selCursor].ziel >= 10) line[i++] = (char)('0' + levels[selCursor].ziel / 10);
        line[i++] = (char)('0' + levels[selCursor].ziel % 10);
        line[i++] = ' ';
        line[i++] = ' ';
        if (save.best[selCursor]) {
            for (k = 0; "BESTE "[k]; k++) line[i++] = "BESTE "[k];
            if (save.best[selCursor] >= 100) line[i++] = (char)('0' + save.best[selCursor] / 100);
            if (save.best[selCursor] >= 10) line[i++] = (char)('0' + save.best[selCursor] / 10 % 10);
            line[i++] = (char)('0' + save.best[selCursor] % 10);
        }
        line[i] = 0;
        center(line);
    } else {
        center("LOESE ERST DAS LEVEL DAVOR");
    }
}

static void solved_draw(void)
{
    static char line[40];
    int i = 0, k;
    FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n\n");
    center("GELOEST!");
    FntPrint(gfx_text_debug(), "\n");
    for (k = 0; "ZUEGE "[k]; k++) line[i++] = "ZUEGE "[k];
    if (moves >= 100) line[i++] = (char)('0' + moves / 100 % 10);
    if (moves >= 10) line[i++] = (char)('0' + moves / 10 % 10);
    line[i++] = (char)('0' + moves % 10);
    for (k = 0; "   ZIEL "[k]; k++) line[i++] = "   ZIEL "[k];
    if (levels[level].ziel >= 10) line[i++] = (char)('0' + levels[level].ziel / 10);
    line[i++] = (char)('0' + levels[level].ziel % 10);
    line[i] = 0;
    center(line);
    FntPrint(gfx_text_debug(), "\n");
    center(moves <= levels[level].ziel ? "PERFEKT!" : "GESCHAFFT");
    FntPrint(gfx_text_debug(), "\n\n");
    if (stateT > 60 && (frame & 32)) center("X = WEITER");
    gfx_rect_alpha(60, 76, 200, 92, 0, 0, 30, Z_PANEL);
    if (moves <= levels[level].ziel) {                  /* Kronen links und rechts von PERFEKT! */
        sprite(A_CROWN, 12, 12, 108, 118, 128, 128, 128, 0, Z_TOP);
        sprite(A_CROWN, 12, 12, 200, 118, 128, 128, 128, 0, Z_TOP);
    }
}

static void end_draw(void)
{
    FntPrint(gfx_text_debug(), "\n\n\n\n\n\n");
    center("DIE STERNWARTE LEUCHTET");
    center("WIEDER!");
    FntPrint(gfx_text_debug(), "\n\n");
    center("ALLE KRISTALLE HABEN");
    center("IHR LICHT GEFUNDEN.");
    FntPrint(gfx_text_debug(), "\n\n");
    center("DANKE FUERS SPIELEN");
    center("GEMACHT MIT DER PS1 IDE");
    FntPrint(gfx_text_debug(), "\n");
    if (stateT > 90) center("X = TITEL");
}

/* ================================================================== Ablauf */

static void level_start(int n)
{
    level_load(n);
    state = ST_PLAY;
    stateT = 0;
    fade = 255;
    fadeSpeed = -16;
    music_volume(0x3fff);
}

static int first_open_level(void)
{
    int i;
    for (i = 0; i < LEVELS; i++) if (!save.solved[i]) return i;
    return 0;
}

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_PIECES, &texPieces);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    sound_load_vag((u_char *)ASSET_PLACE, &sndPlace);
    sound_load_vag((u_char *)ASSET_TURN, &sndTurn);
    sound_load_vag((u_char *)ASSET_LIFT, &sndLift);
    sound_load_vag((u_char *)ASSET_CHIME, &sndChime);
    sound_load_vag((u_char *)ASSET_UNDO, &sndUndo);
    sound_load_vag((u_char *)ASSET_DENY, &sndDeny);
    sound_load_vag((u_char *)ASSET_SOLVED, &sndSolved);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

static void load_progress(void)
{
    int i;
    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != 1) {
        save.version = 1;
        for (i = 0; i < LEVELS; i++) save.solved[i] = save.best[i] = 0;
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
    load_progress();
    sBar = gfx_text_open(152, 227, 168, 8);   /* rechts neben dem Vorrat, 21 Zeichen */
    menu_init(&titleMenu, "", titleItems, 3, 104, 112, 112);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 4, 96, 76, 128);
    fade = 0;
    music_play(&song, 1);

    while (1) {
        pad_update();
        music_update();
        if (!music_playing()) music_play(&song, 1);
        steps = gfx_frame_vblanks();
        if (steps > 3) steps = 3;
        frame += steps;
        stateT += steps;
        if (cardMsgT > 0) cardMsgT -= steps;
        fade += fadeSpeed * steps;
        if (fade < 0) { fade = 0; fadeSpeed = 0; }
        if (fade > 255) { fade = 255; fadeSpeed = 0; }
        for (i = 0; i < steps; i++) parts_update();

        switch (state) {
        case ST_TITLE:
            choice = menu_update(&titleMenu);
            if (titleMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0) level_start(first_open_level());
            if (choice == 1) {
                selCursor = first_open_level();
                state = ST_SELECT;
            }
            if (choice == 2) state = ST_HELP;
            if ((frame & 31) == 0) burst(60 + rnd(200), 30 + rnd(40), 3, 1 + rnd(7));
            if (state == ST_TITLE) {
                menu_draw(&titleMenu);
                title_draw(1, 1);
            }
            break;

        case ST_HELP:
            if (pad_pressed(0, PADRdown | PADRright | PADstart)) {
                sfx(&sndSelect);
                state = ST_TITLE;
            }
            help_draw();
            title_draw(0, 2);
            break;

        case ST_SELECT:
            if (pad_repeat(0, PADLleft) && (selCursor & 3) > 0) { selCursor--; sfx(&sndMove); }
            if (pad_repeat(0, PADLright) && (selCursor & 3) < 3 && selCursor + 1 < LEVELS) { selCursor++; sfx(&sndMove); }
            if (pad_repeat(0, PADLup) && selCursor >= 4) { selCursor -= 4; sfx(&sndMove); }
            if (pad_repeat(0, PADLdown) && selCursor + 4 < LEVELS) { selCursor += 4; sfx(&sndMove); }
            if (pad_pressed(0, PADRdown | PADstart)) {
                if (unlocked(selCursor)) {
                    sfx(&sndSelect);
                    level_start(selCursor);
                } else {
                    sfx(&sndDeny);
                }
            } else if (pad_pressed(0, PADRright | PADRup)) {
                sfx(&sndSelect);
                state = ST_TITLE;
            }
            if (state == ST_SELECT) {
                select_draw();
                title_draw(0, 1);
            }
            break;

        case ST_PLAY:
            play_input();
            if (state == ST_PLAY && pad_pressed(0, PADstart)) {
                sfx(&sndSelect);
                pauseMenu.cursor = 0;
                music_volume(0x1000);
                state = ST_PAUSE;
            }
            if (state == ST_PLAY) hud_draw();
            world_draw(state == ST_PLAY, 0);
            fade_draw(fade);
            break;

        case ST_PAUSE:
            choice = menu_update(&pauseMenu);
            if (pauseMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            music_volume(choice == MENU_NONE ? 0x1000 : 0x3fff);
            if (choice == 0 || choice == MENU_BACK) state = ST_PLAY;
            else if (choice == 1) level_start(level);
            else if (choice == 2) {
                selCursor = level;
                state = ST_SELECT;
            } else if (choice == 3) state = ST_TITLE;
            if (state == ST_PAUSE) {
                menu_draw(&pauseMenu);
                world_draw(0, 0);
                dim(1, Z_DIM);
            }
            break;

        case ST_SOLVED:
            if ((frame & 7) == 0 && stateT < 90) {      /* Funken aus allen Kristallen */
                int x, y;
                for (y = 0; y < bh; y++) for (x = 0; x < bw; x++)
                    if (board[y][x].kind == K_CRYSTAL) burst(cell_cx(x), cell_cy(y), 3, board[y][x].color);
            }
            if (pendingSave && stateT > 40) {
                pendingSave = 0;
                save_progress();
            }
            if (stateT > 60 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                if (level + 1 < LEVELS) level_start(level + 1);
                else {
                    state = ST_END;
                    stateT = 0;
                    music_volume(0x3fff);
                }
            }
            if (state == ST_SOLVED) solved_draw();
            world_draw(0, stateT < 40 ? 40 - stateT : 0);
            break;

        case ST_END:
            if ((frame & 15) == 0) burst(40 + rnd(240), 30 + rnd(160), 8, 1 + rnd(7));
            end_draw();
            title_draw(0, 1);
            parts_draw();
            if (stateT > 90 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                state = ST_TITLE;
            }
            break;
        }

        gfx_frame_end();
    }
    return 0;
}
