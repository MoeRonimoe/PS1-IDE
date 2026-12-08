/*
 * PRISM ARENA - Arena-Shooter im Neon-Vektorstil fuer die PlayStation (PSYQ + ps1lib)
 *
 * Zeigt, wie ein Action-Spiel ohne eine einzige Textur aussehen kann:
 *   - Vektorgrafik: alles besteht aus Linien (LINE_F2), gedreht mit Sinus/Kosinus und
 *     additiv ueberblendet - wo sich Linien kreuzen, leuchtet es heller (Neon)
 *   - eine eigene Vektorschrift nach Art einer 16-Segment-Anzeige fuer Titel, Punkte, Wellen
 *   - eine Arena groesser als der Bildschirm: Kamera mit Vorausschau, Gitter, Sterne mit
 *     Parallaxe und Bildschirmwackeln bei Explosionen
 *   - "Twin-Stick" mit Digitaltasten: das Steuerkreuz fliegt, die vier Symboltasten
 *     schiessen (zwei zugleich = schraeg)
 *   - Objekt-Pools: feste Arrays fuer Schuesse, Gegner, Partikel und Extras (kein malloc)
 *   - Gegnerwellen mit vier Gegnertypen, Extras, Bombe, Punkte-Multiplikator
 *   - Highscore auf der Memory Card, Musik als XA von der CD, Soundeffekte als VAG
 *
 * Musik, Sounds und das Memory-Card-Icon erzeugen tools/gen-assets/music.js (neon),
 * sfx.js und arena-art.js.
 *
 * Steuerung: Steuerkreuz = fliegen, Dreieck/Kreis/X/Quadrat = schiessen, R1 oder L1 = Bombe,
 *            START = Pause
 */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"

/* ---- Arena und Festkomma ------------------------------------------------------------------ */
#define ARENA_W 512                  /* Spielfeld in Pixeln (der Bildschirm zeigt 320 x 240) */
#define ARENA_H 384
#define FX(p) ((p) << 4)             /* Positionen und Geschwindigkeiten in 1/16 Pixel */
#define PX(f) ((f) >> 4)

/* Tiefe in der Ordering Table (0 = ganz vorne). Jede Ebene bekommt am Ende des Bildes
   EIN DR_TPAGE, das additives Ueberblenden einschaltet (siehe blend_layers). */
#define Z_TEXT  2
#define Z_DIM   3                    /* abgedunkelte Pause: eigener Mischmodus (50 %) */
#define Z_HUD   4
#define Z_RING  6
#define Z_SHIP  8
#define Z_SHOTS 10
#define Z_ENEMY 12
#define Z_PART  14
#define Z_ITEM  16
#define Z_WALL  18
#define Z_GRID  20
#define Z_STARS 22
static const u_char layers[] = { Z_TEXT, Z_HUD, Z_RING, Z_SHIP, Z_SHOTS, Z_ENEMY, Z_PART, Z_ITEM, Z_WALL, Z_GRID };

/* ---- Formen: Punkte (x, y) in Pixeln, Spitze zeigt nach rechts (Winkel 0) ---------------- */
#define BRK -128                     /* Stift absetzen: neuer Linienzug */
static const signed char shapeShip[]     = { 10,0, -7,-7, -3,0, -7,7, 10,0 };
static const signed char shapeDrone[]    = { 9,0, 0,9, -9,0, 0,-9, 9,0, BRK,BRK, 4,0, 0,4, -4,0, 0,-4, 4,0 };
static const signed char shapeDart[]     = { 11,0, -7,-5, -7,5, 11,0, BRK,BRK, -7,0, -12,0 };
static const signed char shapeSplitter[] = { 8,8, -8,8, -8,-8, 8,-8, 8,8, BRK,BRK, 4,4, -4,-4, BRK,BRK, -4,4, 4,-4 };
static const signed char shapeMini[]     = { 5,5, -5,5, -5,-5, 5,-5, 5,5 };
static const signed char shapeSentinel[] = { 11,0, 5,10, -5,10, -11,0, -5,-10, 5,-10, 11,0, BRK,BRK, 6,0, -3,5, -3,-5, 6,0 };
static const signed char shapeBullet[]   = { 4,0, 0,4, -4,0, 0,-4, 4,0 };
static const signed char shapeItem[]     = { 10,0, 7,7, 0,10, -7,7, -10,0, -7,-7, 0,-10, 7,-7, 10,0 };
#define POINTS(s) ((int)(sizeof(s) / 2))

/* ---- Gegner -------------------------------------------------------------------------------- */
enum { EN_NONE, EN_DRONE, EN_DART, EN_SPLITTER, EN_MINI, EN_SENTINEL };

typedef struct {
    const signed char *shape;
    short  points;
    u_char r, g, b;
    short  hp, radius, score, speed;     /* speed in 1/16 Pixel pro Bild */
} EnemyType;

static const EnemyType enemyTypes[] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { shapeDrone,    POINTS(shapeDrone),    40,  200, 255, 1, 9,  50,  14 },   /* verfolgt den Spieler  */
    { shapeDart,     POINTS(shapeDart),     255, 60,  190, 1, 8,  75,  40 },   /* geradeaus, prallt ab  */
    { shapeSplitter, POINTS(shapeSplitter), 80,  255, 110, 3, 10, 100, 11 },   /* zerfaellt in drei     */
    { shapeMini,     POINTS(shapeMini),     150, 255, 150, 1, 6,  25,  26 },
    { shapeSentinel, POINTS(shapeSentinel), 255, 150, 40,  4, 12, 150, 7 },    /* schiesst zurueck      */
};

typedef struct {
    u_char type, flash;                  /* flash: Bilder, die er nach einem Treffer weiss blinkt */
    short  hp, spawn, timer;             /* spawn > 0: erscheint gerade (harmlos)                 */
    int    x, y, vx, vy;                 /* 1/16 Pixel */
    short  angle, unused;
} Enemy;

typedef struct { int x, y, vx, vy; short life, maxLife; u_char r, g, b, unused; } Particle;
typedef struct { int x, y, vx, vy; short life, unused; } Shot;
typedef struct { int x, y; short kind, life; } Item;

enum { ITEM_RAPID, ITEM_SPREAD, ITEM_BOMB, ITEM_LIFE };
static const char itemLetter[4][2] = { "R", "S", "B", "+" };
static const u_char itemColor[4][3] = { { 255, 230, 60 }, { 60, 230, 255 }, { 255, 120, 40 }, { 90, 255, 120 } };

#define MAX_ENEMIES   48
#define MAX_SHOTS     40
#define MAX_EBULLETS  24
#define MAX_PARTICLES 160
#define MAX_ITEMS     4
#define MAX_STARS     128

static Enemy    enemies[MAX_ENEMIES];
static Shot     shots[MAX_SHOTS];
static Shot     ebullets[MAX_EBULLETS];
static Particle parts[MAX_PARTICLES];
static Item     items[MAX_ITEMS];
static struct { short x, y; u_char b, unused; } stars[MAX_STARS];

/* ---- Spieler, Welle, Punkte ---------------------------------------------------------------- */
static int shipX, shipY, shipVX, shipVY, shipAngle;   /* 1/16 Pixel, Winkel 4096 = 360 Grad */
static int lives, bombs, dead, invulnerable, fireTimer, rapidTimer, spreadTimer;
static int score, best, mult, multKills;
static int wave, waveLeft, waveTimer, waveSpeed, bannerTimer, clearTimer;
static int bombX, bombY, bombRadius;
static int camX, camY, shake;                          /* Kamera in 1/16 Pixel */
static int titleTimer, overTimer, newBest;

#define START_LIVES 3
#define MAX_LIVES   5
#define MAX_BOMBS   3
#define POWER_TIME  600              /* Extras wirken 10 Sekunden */

/* ---- Zustand, Ton, Memory Card ------------------------------------------------------------ */
typedef enum { STATE_TITLE, STATE_PLAY, STATE_PAUSE, STATE_GAMEOVER } GameState;
static GameState state = STATE_TITLE;

static SoundSample sndLaser, sndExplode, sndBoom, sndPower, sndWave, sndSelect, sndGameOver;
static const XaTrack song = XATRACK_MUSIC;   /* aus assets.h: Datei, XA-File/-Channel, Laenge */

typedef struct { int best; int wave; } SaveData;
static const CardSave saveFile = { "BESLES-99999PRISM", "PRISM ARENA HIGH SCORE", (u_long *)ASSET_ICON };
static int bestWave;

static int  msgStream, helpStream;
static char msgText[40];
static int  msgTimer;
static u_long seed = 0x13572468;

/* ---- kleine Helfer ------------------------------------------------------------------------ */
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static void sfx(const SoundSample *s, int volume) { sound_fx(s, volume); }

/* Meldung am unteren Bildrand (zentriert, 36 Zeichen pro Zeile), drei Sekunden lang */
static void message(const char *text)
{
    int n = 0, pad, i = 0;
    while (text[n]) n++;
    pad = n < 36 ? (36 - n) / 2 : 0;
    while (i < pad) msgText[i++] = ' ';
    while (*text && i < (int)sizeof msgText - 1) msgText[i++] = *text++;
    msgText[i] = 0;
    msgTimer = 180;
}

/* sofort zeigen: Zugriffe auf die Memory Card halten das Programm kurz an */
static void message_now(const char *text)
{
    int i;
    message(text);
    for (i = 0; i < 2; i++) {                /* zwei Bilder: Doppelpuffer */
        FntPrint(msgStream, "%s", msgText);
        gfx_frame_end();
    }
}

/* Abstand^2 < (r)^2 - mit schnellem Vortest, damit die Quadrate klein bleiben */
static int near(int ax, int ay, int bx, int by, int r)    /* Pixel */
{
    int dx = ax - bx, dy = ay - by;
    if (dx > r || dx < -r || dy > r || dy < -r) return 0;
    return dx * dx + dy * dy < r * r;
}

/* ---- Linien zeichnen ---------------------------------------------------------------------- */
static void vline(int x0, int y0, int x1, int y1, int r, int g, int b, int z)
{
    LINE_F2 *l = (LINE_F2 *)gfx_alloc(sizeof(LINE_F2));
    if (!l) return;
    setLineF2(l);
    setSemiTrans(l, 1);                      /* halbtransparent: Mischmodus aus dem DR_TPAGE */
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r, g, b);
    addPrim(gfx_ot() + z, l);
}

/*
 * Additives Ueberblenden einschalten: Halbtransparente Primitive mischen nach dem Modus der
 * aktuellen Texture Page (abr 1 = Hintergrund + Farbe). Das zuletzt in einen OT-Eintrag
 * gehaengte Primitiv wird zuerst gezeichnet - deshalb kommt das DR_TPAGE ganz zum Schluss.
 */
static void blend_layers(void)
{
    int i;
    for (i = 0; i < (int)sizeof layers; i++) {
        DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
        if (!tp) return;
        setDrawTPage(tp, 0, 0, getTPage(0, 1, 0, 0));
        addPrim(gfx_ot() + layers[i], tp);
    }
}

/*
 * Form drehen, skalieren (256 = Originalgroesse) und als Linienzug zeichnen.
 * glow = 1: zusaetzlich um einen Pixel versetzt in halber Helligkeit - wirkt wie Leuchten.
 */
static void draw_shape(const signed char *pts, int n, int x, int y, int angle, int scale,
                       int r, int g, int b, int glow, int z)
{
    int s = isin(angle), c = icos(angle);
    int i, px = 0, py = 0, pen = 0;

    for (i = 0; i < n; i++) {
        int lx = pts[i * 2], ly = pts[i * 2 + 1], qx, qy;
        if (lx == BRK) { pen = 0; continue; }
        lx *= scale;
        ly *= scale;
        qx = x + ((lx * c - ly * s) >> 20);  /* >> 8 fuer scale, >> 12 fuer sin/cos */
        qy = y + ((lx * s + ly * c) >> 20);
        if (pen) {
            vline(px, py, qx, qy, r, g, b, z);
            if (glow) vline(px + 1, py + 1, qx + 1, qy + 1, r >> 1, g >> 1, b >> 1, z);
        }
        px = qx;
        py = qy;
        pen = 1;
    }
}

/* Kreis aus 32 Linien (Bombe) */
static void draw_circle(int x, int y, int radius, int r, int g, int b, int z)
{
    int i, px = x + radius, py = y;
    for (i = 1; i <= 32; i++) {
        int qx = x + (icos(i * 128) * radius >> 12), qy = y + (isin(i * 128) * radius >> 12);
        vline(px, py, qx, qy, r, g, b, z);
        px = qx;
        py = qy;
    }
}

/* ---- Vektorschrift: 16-Segment-Anzeige (plus zwei Schraegen fuer das V) ---------------------
 *   Punkte in halben Zeichenbreiten/-hoehen:  (0,0) (1,0) (2,0)
 *                                             (0,1) (1,1) (2,1)
 *                                             (0,2) (1,2) (2,2)
 */
static const u_char segs[18][4] = {
    { 0, 0, 1, 0 }, { 1, 0, 2, 0 },                  /*  0,  1  oben links/rechts       */
    { 2, 0, 2, 1 }, { 2, 1, 2, 2 },                  /*  2,  3  rechts oben/unten       */
    { 2, 2, 1, 2 }, { 1, 2, 0, 2 },                  /*  4,  5  unten rechts/links      */
    { 0, 2, 0, 1 }, { 0, 1, 0, 0 },                  /*  6,  7  links unten/oben        */
    { 0, 1, 1, 1 }, { 1, 1, 2, 1 },                  /*  8,  9  Mitte links/rechts      */
    { 0, 0, 1, 1 }, { 1, 0, 1, 1 }, { 2, 0, 1, 1 },  /* 10..12  oben: schraeg, senkrecht, schraeg */
    { 1, 1, 0, 2 }, { 1, 1, 1, 2 }, { 1, 1, 2, 2 },  /* 13..15  unten: schraeg, senkrecht, schraeg */
    { 0, 1, 1, 2 }, { 2, 1, 1, 2 },                  /* 16, 17  fuer V                  */
};
#define S(n) (1UL << (n))
#define SEG_O (S(0) | S(1) | S(2) | S(3) | S(4) | S(5) | S(6) | S(7))
static const u_long glyphAZ[26] = {
    S(0) | S(1) | S(2) | S(3) | S(6) | S(7) | S(8) | S(9),           /* A */
    S(0) | S(1) | S(2) | S(3) | S(4) | S(5) | S(9) | S(11) | S(14),  /* B */
    S(0) | S(1) | S(4) | S(5) | S(6) | S(7),                         /* C */
    S(0) | S(1) | S(2) | S(3) | S(4) | S(5) | S(11) | S(14),         /* D */
    S(0) | S(1) | S(4) | S(5) | S(6) | S(7) | S(8),                  /* E */
    S(0) | S(1) | S(6) | S(7) | S(8),                                /* F */
    S(0) | S(1) | S(3) | S(4) | S(5) | S(6) | S(7) | S(9),           /* G */
    S(2) | S(3) | S(6) | S(7) | S(8) | S(9),                         /* H */
    S(0) | S(1) | S(4) | S(5) | S(11) | S(14),                       /* I */
    S(2) | S(3) | S(4) | S(5) | S(6),                                /* J */
    S(6) | S(7) | S(8) | S(12) | S(15),                              /* K */
    S(4) | S(5) | S(6) | S(7),                                       /* L */
    S(2) | S(3) | S(6) | S(7) | S(10) | S(12),                       /* M */
    S(2) | S(3) | S(6) | S(7) | S(10) | S(15),                       /* N */
    SEG_O,                                                           /* O */
    S(0) | S(1) | S(2) | S(6) | S(7) | S(8) | S(9),                  /* P */
    SEG_O | S(15),                                                   /* Q */
    S(0) | S(1) | S(2) | S(6) | S(7) | S(8) | S(9) | S(15),          /* R */
    S(0) | S(1) | S(3) | S(4) | S(5) | S(7) | S(8) | S(9),           /* S */
    S(0) | S(1) | S(11) | S(14),                                     /* T */
    S(2) | S(3) | S(4) | S(5) | S(6) | S(7),                         /* U */
    S(2) | S(7) | S(16) | S(17),                                     /* V */
    S(2) | S(3) | S(6) | S(7) | S(13) | S(15),                       /* W */
    S(10) | S(12) | S(13) | S(15),                                   /* X */
    S(10) | S(12) | S(14),                                           /* Y */
    S(0) | S(1) | S(4) | S(5) | S(12) | S(13),                       /* Z */
};
static const u_long glyph09[10] = {
    SEG_O | S(12) | S(13),                                           /* 0 */
    S(11) | S(14),                                                   /* 1 (mittig) */
    S(0) | S(1) | S(2) | S(4) | S(5) | S(6) | S(8) | S(9),           /* 2 */
    S(0) | S(1) | S(2) | S(3) | S(4) | S(5) | S(9),                  /* 3 */
    S(2) | S(3) | S(7) | S(8) | S(9),                                /* 4 */
    S(0) | S(1) | S(3) | S(4) | S(5) | S(7) | S(8) | S(9),           /* 5 */
    S(0) | S(1) | S(3) | S(4) | S(5) | S(6) | S(7) | S(8) | S(9),    /* 6 */
    S(0) | S(1) | S(2) | S(3),                                       /* 7 */
    SEG_O | S(8) | S(9),                                             /* 8 */
    S(0) | S(1) | S(2) | S(3) | S(4) | S(5) | S(7) | S(8) | S(9),    /* 9 */
};

static u_long glyph(int ch)
{
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch >= 'A' && ch <= 'Z') return glyphAZ[ch - 'A'];
    if (ch >= '0' && ch <= '9') return glyph09[ch - '0'];
    if (ch == '-') return S(8) | S(9);
    if (ch == '+') return S(8) | S(9) | S(11) | S(14);
    return 0;                                /* Leerzeichen und Unbekanntes */
}

/* Text mit Zeichen der Groesse w x h; glow wie bei draw_shape. Liefert die Breite. */
static int vtext(const char *t, int x, int y, int w, int h, int r, int g, int b, int glow, int z)
{
    int x0 = x;
    for (; *t; t++, x += w + w / 2) {
        u_long m = glyph(*t);
        int i;
        for (i = 0; m; i++, m >>= 1) {
            const u_char *s;
            if (!(m & 1)) continue;
            s = segs[i];
            vline(x + s[0] * w / 2, y + s[1] * h / 2, x + s[2] * w / 2, y + s[3] * h / 2, r, g, b, z);
            if (glow) vline(x + s[0] * w / 2 + 1, y + s[1] * h / 2 + 1, x + s[2] * w / 2 + 1, y + s[3] * h / 2 + 1, r >> 1, g >> 1, b >> 1, z);
        }
    }
    return x - x0 - w / 2;
}

static int text_width(const char *t, int w)
{
    int n = 0;
    while (t[n]) n++;
    return n ? n * (w + w / 2) - w / 2 : 0;
}

static void vtext_center(const char *t, int y, int w, int h, int r, int g, int b, int glow, int z)
{
    vtext(t, (GFX_SCREEN_W - text_width(t, w)) / 2, y, w, h, r, g, b, glow, z);
}

/* ---- Partikel ----------------------------------------------------------------------------- */
static void particle(int x, int y, int vx, int vy, int life, int r, int g, int b)
{
    static int next;
    Particle *p = &parts[next];              /* Ringpuffer: der aelteste wird ueberschrieben */
    next = (next + 1) % MAX_PARTICLES;
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->life = p->maxLife = life;
    p->r = r; p->g = g; p->b = b;
}

/* Explosion: n Funken in alle Richtungen (Position in 1/16 Pixel, speed in 1/16 Pixel/Bild) */
static void burst(int x, int y, int n, int speed, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++) {
        int a = rnd(4096), v = speed / 3 + rnd(speed);
        particle(x, y, icos(a) * v >> 12, isin(a) * v >> 12, 20 + rnd(25), r, g, b);
    }
}

static void particles_update(void)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &parts[i];
        if (p->life <= 0) continue;
        p->life--;
        p->x += p->vx;
        p->y += p->vy;
        p->vx -= p->vx >> 4;                 /* Luftwiderstand */
        p->vy -= p->vy >> 4;
    }
}

static void particles_draw(int cx, int cy)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        const Particle *p = &parts[i];
        int k, x, y;
        if (p->life <= 0) continue;
        k = (p->life << 8) / p->maxLife;     /* Helligkeit 256 .. 0 */
        x = PX(p->x) - cx;
        y = PX(p->y) - cy;
        if (x < -16 || y < -16 || x > GFX_SCREEN_W + 16 || y > GFX_SCREEN_H + 16) continue;
        /* Strich entgegen der Flugrichtung: schnelle Funken sind laenger */
        vline(x, y, x - (p->vx >> 3), y - (p->vy >> 3), p->r * k >> 8, p->g * k >> 8, p->b * k >> 8, Z_PART);
    }
}

/* ---- Gegner ------------------------------------------------------------------------------- */
static int enemy_spawn(int type, int x, int y)    /* Pixel; liefert den Index oder -1 */
{
    int i;
    for (i = 0; i < MAX_ENEMIES && enemies[i].type != EN_NONE; i++) ;
    if (i == MAX_ENEMIES) return -1;
    enemies[i].type  = type;
    enemies[i].hp    = enemyTypes[type].hp;
    enemies[i].x     = FX(x);
    enemies[i].y     = FX(y);
    enemies[i].vx    = enemies[i].vy = 0;
    enemies[i].angle = rnd(4096);
    enemies[i].spawn = 45;                   /* 3/4 Sekunde "Materialisieren" */
    enemies[i].timer = rnd(60);
    enemies[i].flash = 0;
    return i;
}

static int enemies_alive(void)
{
    int i, n = 0;
    for (i = 0; i < MAX_ENEMIES; i++) n += enemies[i].type != EN_NONE;
    return n;
}

static void ebullet_fire(int x, int y, int tx, int ty)    /* 1/16 Pixel */
{
    int i, a = ratan2(ty - y, tx - x);
    for (i = 0; i < MAX_EBULLETS && ebullets[i].life > 0; i++) ;
    if (i == MAX_EBULLETS) return;
    ebullets[i].x = x;
    ebullets[i].y = y;
    ebullets[i].vx = icos(a) * 32 >> 12;     /* 2 Pixel pro Bild */
    ebullets[i].vy = isin(a) * 32 >> 12;
    ebullets[i].life = 300;
}

static void item_drop(int x, int y)
{
    int i, r = rnd(100);
    for (i = 0; i < MAX_ITEMS && items[i].life > 0; i++) ;
    if (i == MAX_ITEMS) return;
    items[i].x = x;
    items[i].y = y;
    items[i].kind = r < 35 ? ITEM_RAPID : r < 70 ? ITEM_SPREAD : r < 90 ? ITEM_BOMB : ITEM_LIFE;
    items[i].life = 600;
}

/* Gegner zerstoeren; scored = 0: ohne Punkte (wenn er das Schiff rammt) */
static void enemy_kill(Enemy *e, int scored)
{
    const EnemyType *t = &enemyTypes[e->type];
    int k;
    burst(e->x, e->y, 14, 80, t->r, t->g, t->b);
    if (scored) {
        sfx(&sndExplode, 0x2400);
        score += t->score * mult;
        if (++multKills >= 15 && mult < 8) {         /* alle 15 Treffer ohne Absturz: x+1 */
            mult++;
            multKills = 0;
        }
        if (rnd(100) < 7) item_drop(e->x, e->y);
    }
    if (e->type == EN_SPLITTER && scored) {
        int x = PX(e->x), y = PX(e->y);
        e->type = EN_NONE;
        for (k = 0; k < 3; k++) {                    /* drei kleine fliegen auseinander */
            int i = enemy_spawn(EN_MINI, x, y);
            if (i < 0) break;
            enemies[i].spawn = 0;
            enemies[i].vx = icos(k * 1365) * 48 >> 12;
            enemies[i].vy = isin(k * 1365) * 48 >> 12;
        }
        return;
    }
    e->type = EN_NONE;
}

/* Bewegung und Verhalten; Ziel (tx, ty) in 1/16 Pixel */
static void enemy_update(Enemy *e, int tx, int ty, int shooting)
{
    const EnemyType *t = &enemyTypes[e->type];
    int speed = t->speed * waveSpeed >> 4, a;

    if (e->flash) e->flash--;
    if (e->spawn) {
        if (--e->spawn == 0) {                       /* fertig materialisiert: losfliegen */
            if (e->type == EN_DART) {
                a = ratan2(ty - e->y, tx - e->x) + rnd(700) - 350;
                e->vx = icos(a) * speed >> 12;
                e->vy = isin(a) * speed >> 12;
            } else if (e->type == EN_SENTINEL) {
                a = rnd(4096);
                e->vx = icos(a) * speed >> 12;
                e->vy = isin(a) * speed >> 12;
            }
        }
        return;
    }
    e->timer++;
    switch (e->type) {
    case EN_DRONE:
    case EN_SPLITTER:
    case EN_MINI:
        /* Richtung zum Ziel; die Drohne schlingert dabei ein wenig */
        a = ratan2(ty - e->y, tx - e->x);
        if (e->type == EN_DRONE) a += isin(e->timer * 40) >> 4;
        e->vx += ((icos(a) * speed >> 12) - e->vx) >> 3;     /* weich einlenken */
        e->vy += ((isin(a) * speed >> 12) - e->vy) >> 3;
        e->angle += e->type == EN_DRONE ? 24 : 40;
        break;
    case EN_DART:
        e->angle = ratan2(e->vy, e->vx);
        break;
    case EN_SENTINEL:
        e->angle += 12;
        if (shooting && e->timer % (wave > 8 ? 70 : 150 - wave * 10) == 0) {
            ebullet_fire(e->x, e->y, tx, ty);
            e->flash = 6;
        }
        break;
    }
    e->x += e->vx;
    e->y += e->vy;
    /* an den Waenden abprallen */
    if (e->x < FX(10))           { e->x = FX(10);           e->vx = -e->vx; }
    if (e->x > FX(ARENA_W - 10)) { e->x = FX(ARENA_W - 10); e->vx = -e->vx; }
    if (e->y < FX(10))           { e->y = FX(10);           e->vy = -e->vy; }
    if (e->y > FX(ARENA_H - 10)) { e->y = FX(ARENA_H - 10); e->vy = -e->vy; }
}

static void enemies_draw(int cx, int cy)
{
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        const Enemy *e = &enemies[i];
        const EnemyType *t = &enemyTypes[e->type];
        int x, y;
        if (e->type == EN_NONE) continue;
        x = PX(e->x) - cx;
        y = PX(e->y) - cy;
        if (x < -24 || y < -24 || x > GFX_SCREEN_W + 24 || y > GFX_SCREEN_H + 24) continue;
        if (e->spawn) {                              /* materialisieren: gross, dunkel, blinkend */
            if (e->spawn & 2) draw_shape(t->shape, t->points, x, y, e->angle + e->spawn * 40,
                                         256 + e->spawn * 12, t->r >> 2, t->g >> 2, t->b >> 2, 0, Z_ENEMY);
        } else if (e->flash) {
            draw_shape(t->shape, t->points, x, y, e->angle, 256, 255, 255, 255, 1, Z_ENEMY);
        } else {
            draw_shape(t->shape, t->points, x, y, e->angle, 256, t->r, t->g, t->b, 1, Z_ENEMY);
        }
    }
}

/* ---- Wellen ------------------------------------------------------------------------------- */
static void wave_start(int n)
{
    wave        = n;
    waveLeft    = n * 3 + 6 > 45 ? 45 : n * 3 + 6;
    waveTimer   = 100;
    waveSpeed   = 16 + (n > 10 ? 10 : n);           /* jede Welle etwas schneller (16 = normal) */
    bannerTimer = 120;
    clearTimer  = 0;
    sfx(&sndWave, 0x3000);
}

/* welcher Gegner? je hoeher die Welle, desto mehr Arten */
static int wave_pick_type(void)
{
    int r = rnd(100);
    if (wave == 1) return EN_DRONE;
    if (wave == 2) return r < 70 ? EN_DRONE : EN_DART;
    if (wave == 3) return r < 50 ? EN_DRONE : r < 75 ? EN_DART : EN_SPLITTER;
    return r < 35 ? EN_DRONE : r < 60 ? EN_DART : r < 85 ? EN_SPLITTER : EN_SENTINEL;
}

/* freien Platz suchen, nicht zu nah am Spieler */
static void spawn_point(int *x, int *y)
{
    int i;
    for (i = 0; i < 12; i++) {
        *x = 24 + rnd(ARENA_W - 48);
        *y = 24 + rnd(ARENA_H - 48);
        if (!near(*x, *y, PX(shipX), PX(shipY), 140)) return;
    }
}

static void wave_update(void)
{
    if (bannerTimer) bannerTimer--;
    if (clearTimer) {                                /* Welle geschafft: kurze Pause */
        if (--clearTimer == 0) wave_start(wave + 1);
        return;
    }
    if (waveLeft > 0) {
        if (--waveTimer <= 0) {
            int group = 2 + rnd(3) + wave / 3, x, y, k;
            int corner = wave >= 2 && rnd(3) == 0;   /* manchmal als Schwarm aus einer Ecke */
            if (group > waveLeft) group = waveLeft;
            spawn_point(&x, &y);
            if (corner) {
                x = PX(shipX) < ARENA_W / 2 ? ARENA_W - 50 : 50;
                y = PX(shipY) < ARENA_H / 2 ? ARENA_H - 50 : 50;
            }
            for (k = 0; k < group; k++) {
                int ex = x, ey = y;
                if (corner) { ex += rnd(60) - 30; ey += rnd(60) - 30; }
                else spawn_point(&ex, &ey);
                enemy_spawn(wave_pick_type(), ex, ey);
            }
            waveLeft -= group;
            waveTimer = wave > 10 ? 60 : 160 - wave * 10;
        }
    } else if (!enemies_alive()) {
        clearTimer = 150;
        score += wave * 500;                         /* Bonus fuer die Welle */
    }
}

/* ---- Spieler ------------------------------------------------------------------------------ */
static void ship_reset(void)
{
    int i;
    shipX = FX(ARENA_W / 2);
    shipY = FX(ARENA_H / 2);
    shipVX = shipVY = 0;
    shipAngle = 3072;                                /* nach oben */
    invulnerable = 150;
    /* Platz schaffen: Gegner in der Naehe erscheinen woanders neu */
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        const EnemyType *t = &enemyTypes[e->type];
        int x, y;
        if (e->type == EN_NONE || !near(PX(e->x), PX(e->y), PX(shipX), PX(shipY), 120)) continue;
        burst(e->x, e->y, 8, 48, t->r, t->g, t->b);
        spawn_point(&x, &y);
        e->x = FX(x);
        e->y = FX(y);
        e->vx = e->vy = 0;
        e->spawn = 45;
    }
    for (i = 0; i < MAX_EBULLETS; i++) ebullets[i].life = 0;
}

static void ship_die(void)
{
    burst(shipX, shipY, 40, 112, 200, 240, 255);
    burst(shipX, shipY, 20, 64, 255, 120, 40);
    sfx(&sndBoom, 0x3fff);
    shake = 30;
    dead  = 100;
    lives--;
    mult = 1;
    multKills = 0;
    rapidTimer = spreadTimer = 0;
}

static void fire(int angle)
{
    int k, n = spreadTimer ? 3 : 1;
    for (k = 0; k < n; k++) {
        int i, a = angle + (k - n / 2) * 200;        /* Streuschuss: +-17 Grad */
        for (i = 0; i < MAX_SHOTS && shots[i].life > 0; i++) ;
        if (i == MAX_SHOTS) return;
        shots[i].x = shipX + (icos(a) * 160 >> 12);  /* vor der Spitze */
        shots[i].y = shipY + (isin(a) * 160 >> 12);
        shots[i].vx = icos(a) * 112 >> 12;           /* 7 Pixel pro Bild */
        shots[i].vy = isin(a) * 112 >> 12;
        shots[i].life = 60;
    }
}

static void ship_update(void)
{
    int dx = 0, dy = 0, ax = 0, ay = 0, speed = 40, diff, target;

    if (dead) {
        if (--dead == 0) {
            if (lives > 0) ship_reset();
            else {
                state = STATE_GAMEOVER;
                overTimer = 0;
                sfx(&sndGameOver, 0x3000);
            }
        }
        return;
    }
    if (invulnerable) invulnerable--;
    if (rapidTimer) rapidTimer--;
    if (spreadTimer) spreadTimer--;

    /* fliegen: 8 Richtungen, schraeg mit 1/Wurzel(2) (181/256), weich beschleunigen */
    if (pad_held(0, PADLleft))  dx = -1;
    if (pad_held(0, PADLright)) dx = 1;
    if (pad_held(0, PADLup))    dy = -1;
    if (pad_held(0, PADLdown))  dy = 1;
    if (dx && dy) speed = speed * 181 >> 8;
    shipVX += (dx * speed - shipVX) >> 2;
    shipVY += (dy * speed - shipVY) >> 2;
    shipX += shipVX;
    shipY += shipVY;
    if (shipX < FX(10)) shipX = FX(10);
    if (shipY < FX(10)) shipY = FX(10);
    if (shipX > FX(ARENA_W - 10)) shipX = FX(ARENA_W - 10);
    if (shipY > FX(ARENA_H - 10)) shipY = FX(ARENA_H - 10);

    /* schiessen: Symboltasten geben die Richtung, zwei zugleich = schraeg */
    if (pad_held(0, PADRup))    ay = -1;
    if (pad_held(0, PADRdown))  ay = 1;
    if (pad_held(0, PADRleft))  ax = -1;
    if (pad_held(0, PADRright)) ax = 1;
    if (fireTimer) fireTimer--;

    /* Spitze dreht sich zur Schussrichtung, sonst zur Flugrichtung */
    if (ax || ay)      target = ratan2(ay, ax);
    else if (dx || dy) target = ratan2(dy, dx);
    else               target = shipAngle;
    diff = ((target - shipAngle + 2048) & 4095) - 2048;   /* kuerzester Weg, -180..180 Grad */
    shipAngle = (shipAngle + diff / 3) & 4095;

    if ((ax || ay) && !fireTimer) {
        fire(ratan2(ay, ax));
        fireTimer = rapidTimer ? 3 : 6;
        if (!rapidTimer || (gfx_frame_count() & 1)) sfx(&sndLaser, 0x1600);
    }
    /* Bombe: raeumt den Bildschirm */
    if (pad_pressed(0, PADR1 | PADL1) && bombs > 0 && !bombRadius) {
        bombs--;
        bombX = shipX;
        bombY = shipY;
        bombRadius = 1;
        shake = 20;
        sfx(&sndBoom, 0x3fff);
    }
    /* Triebwerk: ein paar orange Funken hinter dem Schiff */
    if ((dx || dy) && (gfx_frame_count() & 1)) {
        int a = shipAngle + 2048 + rnd(400) - 200;
        particle(shipX - (icos(shipAngle) * 112 >> 12), shipY - (isin(shipAngle) * 112 >> 12),
                 icos(a) * 40 >> 12, isin(a) * 40 >> 12, 12, 255, 140, 40);
    }
}

/* ---- Schuesse, Extras, Bombe, Treffer ------------------------------------------------------- */
static void shots_update(Shot *list, int count)
{
    int i;
    for (i = 0; i < count; i++) {
        Shot *s = &list[i];
        if (s->life <= 0) continue;
        s->life--;
        s->x += s->vx;
        s->y += s->vy;
        if (s->x < 0 || s->y < 0 || s->x > FX(ARENA_W) || s->y > FX(ARENA_H)) {
            burst(s->x, s->y, 3, 32, 120, 80, 255);    /* Funken an der Wand */
            s->life = 0;
        }
    }
}

static void collisions(void)
{
    int i, k, sx = PX(shipX), sy = PX(shipY);
    int alive = !dead && state == STATE_PLAY;

    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        const EnemyType *t = &enemyTypes[e->type];
        int ex, ey;
        if (e->type == EN_NONE || e->spawn) continue;
        ex = PX(e->x);
        ey = PX(e->y);
        /* Bombe */
        if (bombRadius && near(ex, ey, PX(bombX), PX(bombY), bombRadius)) {
            enemy_kill(e, 1);
            continue;
        }
        /* Schuesse */
        for (k = 0; k < MAX_SHOTS; k++) {
            Shot *s = &shots[k];
            if (s->life <= 0 || !near(PX(s->x), PX(s->y), ex, ey, t->radius + 3)) continue;
            s->life = 0;
            e->flash = 4;
            e->vx += s->vx >> 3;                     /* kleiner Stoss in Schussrichtung */
            e->vy += s->vy >> 3;
            if (--e->hp <= 0) {
                enemy_kill(e, 1);
                break;
            }
        }
        /* Spieler */
        if (e->type != EN_NONE && alive && !invulnerable && near(ex, ey, sx, sy, t->radius + 5)) {
            enemy_kill(e, 0);
            ship_die();
            alive = 0;
        }
    }
    for (i = 0; i < MAX_EBULLETS; i++) {
        Shot *b = &ebullets[i];
        if (b->life <= 0) continue;
        if (bombRadius && near(PX(b->x), PX(b->y), PX(bombX), PX(bombY), bombRadius)) b->life = 0;
        else if (alive && !invulnerable && near(PX(b->x), PX(b->y), sx, sy, 8)) {
            b->life = 0;
            ship_die();
            alive = 0;
        }
    }
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &items[i];
        if (it->life <= 0) continue;
        it->life--;
        if (!alive || !near(PX(it->x), PX(it->y), sx, sy, 18)) continue;
        it->life = 0;
        sfx(&sndPower, 0x3000);
        burst(it->x, it->y, 12, 64, itemColor[it->kind][0], itemColor[it->kind][1], itemColor[it->kind][2]);
        switch (it->kind) {
        case ITEM_RAPID:  rapidTimer = POWER_TIME;  message("RAPID FIRE"); break;
        case ITEM_SPREAD: spreadTimer = POWER_TIME; message("SPREAD SHOT"); break;
        case ITEM_BOMB:   if (bombs < MAX_BOMBS) bombs++; message("+1 BOMB"); break;
        case ITEM_LIFE:   if (lives < MAX_LIVES) lives++; message("EXTRA LIFE"); break;
        }
    }
    if (bombRadius) {
        bombRadius += 10;
        if (bombRadius > 300) bombRadius = 0;
    }
}

/* ---- Hintergrund: Sterne, Gitter, Waende --------------------------------------------------- */
static void stars_init(void)
{
    int i;
    for (i = 0; i < MAX_STARS; i++) {
        stars[i].x = rnd(512);
        stars[i].y = rnd(512);
        stars[i].b = 40 + rnd(120);
    }
}

static void stars_draw(int cx, int cy)
{
    int i;
    for (i = 0; i < MAX_STARS; i++) {
        /* halbe Kamerabewegung: die Sterne wirken weit weg (Parallaxe) */
        int x = (stars[i].x - (cx >> 1)) & 511, y = (stars[i].y - (cy >> 1)) & 511;
        TILE_1 *t;
        if (x >= GFX_SCREEN_W || y >= GFX_SCREEN_H) continue;
        t = (TILE_1 *)gfx_alloc(sizeof(TILE_1));
        if (!t) return;
        setTile1(t);
        setXY0(t, x, y);
        setRGB0(t, stars[i].b, stars[i].b, stars[i].b + 30 > 255 ? 255 : stars[i].b + 30);
        addPrim(gfx_ot() + Z_STARS, t);
    }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void arena_draw(int cx, int cy)
{
    int x, y, top = clampi(-cy, 0, GFX_SCREEN_H - 1), bottom = clampi(ARENA_H - cy, 0, GFX_SCREEN_H - 1);
    int left = clampi(-cx, 0, GFX_SCREEN_W - 1), right = clampi(ARENA_W - cx, 0, GFX_SCREEN_W - 1);
    int pulse = 18 + (isin(gfx_frame_count() * 24) * 6 >> 12);     /* Gitter "atmet" leicht */

    for (x = 32; x < ARENA_W; x += 32) {
        int s = x - cx;
        if (s >= 0 && s < GFX_SCREEN_W) vline(s, top, s, bottom, pulse, pulse + 6, pulse * 3, Z_GRID);
    }
    for (y = 32; y < ARENA_H; y += 32) {
        int s = y - cy;
        if (s >= 0 && s < GFX_SCREEN_H) vline(left, s, right, s, pulse, pulse + 6, pulse * 3, Z_GRID);
    }
    /* Waende: doppelt, damit sie kraeftiger leuchten */
    if (-cy >= 0)             { vline(left, -cy, right, -cy, 200, 60, 255, Z_WALL); vline(left, -cy - 1, right, -cy - 1, 90, 30, 120, Z_WALL); }
    if (ARENA_H - cy < GFX_SCREEN_H) { vline(left, ARENA_H - cy, right, ARENA_H - cy, 200, 60, 255, Z_WALL); vline(left, ARENA_H - cy + 1, right, ARENA_H - cy + 1, 90, 30, 120, Z_WALL); }
    if (-cx >= 0)             { vline(-cx, top, -cx, bottom, 200, 60, 255, Z_WALL); vline(-cx - 1, top, -cx - 1, bottom, 90, 30, 120, Z_WALL); }
    if (ARENA_W - cx < GFX_SCREEN_W) { vline(ARENA_W - cx, top, ARENA_W - cx, bottom, 200, 60, 255, Z_WALL); vline(ARENA_W - cx + 1, top, ARENA_W - cx + 1, bottom, 90, 30, 120, Z_WALL); }
}

/* ---- Kamera: folgt dem Schiff mit etwas Vorausschau, wackelt bei Explosionen ------------- */
static void camera_update(int tx, int ty, int lead)    /* Ziel in 1/16 Pixel */
{
    int x = tx + shipVX * lead - FX(GFX_SCREEN_W / 2), y = ty + shipVY * lead - FX(GFX_SCREEN_H / 2);
    x = clampi(x, -FX(16), FX(ARENA_W - GFX_SCREEN_W + 16));
    y = clampi(y, -FX(16), FX(ARENA_H - GFX_SCREEN_H + 16));
    camX += (x - camX) >> 3;                         /* weich nachziehen */
    camY += (y - camY) >> 3;
}

/* ---- alles zeichnen --------------------------------------------------------------------------- */
static void world_draw(void)
{
    int cx = PX(camX), cy = PX(camY), i;

    if (shake) {                                     /* Bildschirmwackeln */
        cx += rnd(5) - 2;
        cy += rnd(5) - 2;
        if (state != STATE_PAUSE) shake--;
    }
    stars_draw(cx, cy);
    arena_draw(cx, cy);
    enemies_draw(cx, cy);
    particles_draw(cx, cy);

    for (i = 0; i < MAX_SHOTS; i++) {                /* eigene Schuesse: gelbe Striche */
        const Shot *s = &shots[i];
        int x, y;
        if (s->life <= 0) continue;
        x = PX(s->x) - cx;
        y = PX(s->y) - cy;
        vline(x, y, x - (s->vx >> 3), y - (s->vy >> 3), 255, 240, 120, Z_SHOTS);
        vline(x + 1, y + 1, x + 1 - (s->vx >> 3), y + 1 - (s->vy >> 3), 120, 100, 40, Z_SHOTS);
    }
    for (i = 0; i < MAX_EBULLETS; i++) {             /* gegnerische Schuesse: rote Rauten */
        const Shot *b = &ebullets[i];
        if (b->life <= 0) continue;
        draw_shape(shapeBullet, POINTS(shapeBullet), PX(b->x) - cx, PX(b->y) - cy, gfx_frame_count() * 64,
                   256 + (isin(gfx_frame_count() * 200) >> 6), 255, 60, 60, 1, Z_SHOTS);
    }
    for (i = 0; i < MAX_ITEMS; i++) {                /* Extras: Achteck mit Buchstabe */
        const Item *it = &items[i];
        const u_char *c = itemColor[it->kind];
        int x, y;
        if (it->life <= 0 || (it->life < 120 && (it->life & 4))) continue;
        x = PX(it->x) - cx;
        y = PX(it->y) - cy;
        draw_shape(shapeItem, POINTS(shapeItem), x, y, gfx_frame_count() * 16, 256, c[0], c[1], c[2], 1, Z_ITEM);
        vtext(itemLetter[it->kind], x - 3, y - 4, 6, 8, c[0], c[1], c[2], 0, Z_ITEM);
    }
    if (bombRadius) {
        int k = 300 - bombRadius;                    /* wird beim Ausbreiten dunkler */
        draw_circle(PX(bombX) - cx, PX(bombY) - cy, bombRadius, 255 * k / 300, 150 * k / 300, 60 * k / 300, Z_RING);
        draw_circle(PX(bombX) - cx, PX(bombY) - cy, bombRadius * 7 / 8, 120 * k / 300, 60 * k / 300, 200 * k / 300, Z_RING);
    }
    if ((state == STATE_PLAY || state == STATE_PAUSE) && !dead && !(invulnerable & 4)) {
        draw_shape(shapeShip, POINTS(shapeShip), PX(shipX) - cx, PX(shipY) - cy, shipAngle, 256, 200, 245, 255, 1, Z_SHIP);
    }
}

/* Anzeige: Punkte, Multiplikator, Welle, Leben, Bomben, Extras */
static void hud_draw(void)
{
    char buf[24];
    int i, x;

    sprintf(buf, "%d", score);
    vtext(buf, 10, 8, 7, 11, 255, 255, 255, 0, Z_HUD);
    if (mult > 1) {
        sprintf(buf, "X%d", mult);
        vtext(buf, 10 + text_width("0000000", 7), 8, 7, 11, 255, 200, 60, 0, Z_HUD);
    }
    sprintf(buf, "WAVE %d", wave);
    vtext_center(buf, 8, 6, 9, 140, 140, 255, 0, Z_HUD);
    for (i = 0; i < lives; i++) {                    /* Leben: kleine Schiffe */
        draw_shape(shapeShip, POINTS(shapeShip), GFX_SCREEN_W - 16 - i * 16, 14, 0, 160, 200, 245, 255, 0, Z_HUD);
    }
    for (i = 0; i < bombs; i++) {                    /* Bomben: kleine Kreise */
        draw_circle(GFX_SCREEN_W - 14 - i * 14, 32, 4, 255, 130, 50, Z_HUD);
    }
    /* Extras: Balken, der mit der Zeit kuerzer wird */
    x = 10;
    if (rapidTimer) {
        vline(x, 24, x + rapidTimer / 12, 24, 255, 230, 60, Z_HUD);
        x += 56;
    }
    if (spreadTimer) vline(x, 24, x + spreadTimer / 12, 24, 60, 230, 255, Z_HUD);
}

/* Grosse Meldung in der Bildmitte, blendet ein und aus (t zaehlt von total herunter) */
static void banner(const char *text, int y, int w, int h, int t, int total, int r, int g, int b)
{
    int k = t > total - 20 ? (total - t) * 13 : t < 30 ? t * 8 : 256;
    if (k > 256) k = 256;
    vtext_center(text, y, w, h, r * k >> 8, g * k >> 8, b * k >> 8, 1, Z_TEXT);
}

/* ---- Spielstand: nur der Highscore ---------------------------------------------------------- */
static void load_best(void)
{
    SaveData d;
    if (card_load(CARD_SLOT1, &saveFile, &d, sizeof d) == CARD_OK && d.best >= 0) {
        best = d.best;
        bestWave = d.wave;
    }
}

static void save_best(void)
{
    SaveData d;
    int r;
    d.best = best;
    d.wave = bestWave;
    message_now("SAVING HIGH SCORE...");
    r = card_save(CARD_SLOT1, &saveFile, &d, sizeof d);
    message(r == CARD_OK ? "HIGH SCORE SAVED" : card_message(r));
}

/* ---- Spielstart, Titel ------------------------------------------------------------------------ */
static void clear_pools(void)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) shots[i].life = 0;
    for (i = 0; i < MAX_EBULLETS; i++) ebullets[i].life = 0;
    for (i = 0; i < MAX_ITEMS; i++) items[i].life = 0;
}

static void new_game(void)
{
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) enemies[i].type = EN_NONE;
    clear_pools();
    seed ^= (u_long)gfx_frame_count() * 2654435761UL;   /* jedes Spiel etwas anders */
    score = 0;
    mult = 1;
    multKills = 0;
    lives = START_LIVES;
    bombs = 2;
    dead = shake = bombRadius = fireTimer = rapidTimer = spreadTimer = 0;
    ship_reset();
    wave_start(1);
    state = STATE_PLAY;
}

static void to_title(void)
{
    clear_pools();
    shipVX = shipVY = 0;
    waveSpeed = 16;
    bombRadius = 0;
    titleTimer = 0;
    music_volume(0x3fff);
    state = STATE_TITLE;
}

/* Vorfuehrung im Titelbild: Gegner jagen einem unsichtbaren Punkt hinterher */
static void title_update(void)
{
    int i, tx, ty;
    titleTimer++;
    tx = FX(ARENA_W / 2 + (icos(titleTimer * 6) * 170 >> 12));
    ty = FX(ARENA_H / 2 + (isin(titleTimer * 9) * 120 >> 12));
    if (enemies_alive() < 14 && titleTimer % 25 == 0) {
        static const u_char kinds[4] = { EN_DRONE, EN_DART, EN_SPLITTER, EN_SENTINEL };
        enemy_spawn(kinds[rnd(4)], 24 + rnd(ARENA_W - 48), 24 + rnd(ARENA_H - 48));
    }
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].type != EN_NONE) enemy_update(&enemies[i], tx, ty, 0);
    }
    particles_update();
    camera_update(tx, ty, 0);
}

static void title_draw(void)
{
    char buf[32];
    world_draw();
    gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_DIM);   /* Hintergrund dunkler */
    vtext_center("PRISM", 40, 26, 40, 80, 230, 255, 1, Z_TEXT);
    vtext_center("ARENA", 92, 16, 24, 255, 60, 200, 1, Z_TEXT);
    if ((titleTimer >> 4) & 1) vtext_center("PRESS START", 146, 8, 12, 255, 255, 255, 0, Z_TEXT);
    if (best > 0) {
        sprintf(buf, "HIGH SCORE %d", best);
        vtext_center(buf, 174, 6, 9, 255, 220, 90, 0, Z_TEXT);
    }
    FntPrint(helpStream, "D-PAD FLY  BUTTONS SHOOT  R1 BOMB");
}

/* ---- Hauptprogramm ----------------------------------------------------------------------------- */
int main(void)
{
    char buf[32];
    int i;

    gfx_init(0);                             /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(4, 4, 14);
    pad_init();

    sound_init();
    sound_load_vag((u_char *)ASSET_LASER, &sndLaser);
    sound_load_vag((u_char *)ASSET_EXPLODE, &sndExplode);
    sound_load_vag((u_char *)ASSET_BIGBOOM, &sndBoom);
    sound_load_vag((u_char *)ASSET_POWERUP, &sndPower);
    sound_load_vag((u_char *)ASSET_WAVE, &sndWave);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_GAMEOVER, &sndGameOver);
    music_init();
    music_play(&song, 1);

    card_init();
    load_best();
    msgStream  = gfx_text_open(16, 222, 288, 8);
    helpStream = gfx_text_open(28, 206, 264, 8);
    stars_init();
    shipX = FX(ARENA_W / 2);
    shipY = FX(ARENA_H / 2);
    camX = shipX - FX(GFX_SCREEN_W / 2);
    camY = shipY - FX(GFX_SCREEN_H / 2);
    to_title();

    while (1) {
        pad_update();

        switch (state) {
        case STATE_TITLE:
            title_update();
            title_draw();
            if (pad_pressed(0, PADstart | PADRdown)) {
                sfx(&sndSelect, 0x3000);
                new_game();
            }
            break;

        case STATE_PLAY:
            if (pad_pressed(0, PADstart)) {
                sfx(&sndSelect, 0x3000);
                music_volume(0x1000);        /* Musik in der Pause leiser */
                state = STATE_PAUSE;
            } else {
                ship_update();
                for (i = 0; i < MAX_ENEMIES; i++) {
                    if (enemies[i].type != EN_NONE) enemy_update(&enemies[i], shipX, shipY, !dead);
                }
                shots_update(shots, MAX_SHOTS);
                shots_update(ebullets, MAX_EBULLETS);
                particles_update();
                collisions();
                wave_update();
                camera_update(shipX, shipY, 10);
            }
            world_draw();
            hud_draw();
            if (bannerTimer) {
                sprintf(buf, "WAVE %d", wave);
                banner(buf, 92, 16, 24, bannerTimer, 120, 140, 160, 255);
            }
            if (clearTimer > 40) {
                banner("WAVE CLEAR", 84, 12, 18, clearTimer - 40, 110, 90, 255, 140);
                sprintf(buf, "+%d", wave * 500);
                banner(buf, 112, 8, 12, clearTimer - 40, 110, 255, 220, 90);
            }
            break;

        case STATE_PAUSE:
            if (pad_pressed(0, PADstart)) {
                music_volume(0x3fff);
                state = STATE_PLAY;
            } else if (pad_pressed(0, PADselect)) {
                to_title();
            }
            world_draw();
            hud_draw();
            gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_DIM);
            vtext_center("PAUSE", 92, 16, 24, 255, 255, 255, 1, Z_TEXT);
            FntPrint(helpStream, "   START RESUME   SELECT QUIT");
            break;

        case STATE_GAMEOVER:
            overTimer++;
            if (overTimer == 1) newBest = score > best;
            if (overTimer == 50 && newBest) {        /* erst zeigen, dann speichern */
                best = score;
                bestWave = wave;
                save_best();
            }
            for (i = 0; i < MAX_ENEMIES; i++) {
                if (enemies[i].type != EN_NONE) enemy_update(&enemies[i], shipX, shipY, 0);
            }
            shots_update(shots, MAX_SHOTS);
            particles_update();
            camera_update(shipX, shipY, 0);
            world_draw();
            hud_draw();
            gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_DIM);
            vtext_center("GAME OVER", 70, 16, 24, 255, 60, 120, 1, Z_TEXT);
            sprintf(buf, "SCORE %d", score);
            vtext_center(buf, 112, 8, 12, 255, 255, 255, 0, Z_TEXT);
            if (newBest && (overTimer & 16)) vtext_center("NEW HIGH SCORE", 136, 8, 12, 255, 220, 90, 0, Z_TEXT);
            if (overTimer > 90) {
                FntPrint(helpStream, "         PRESS START");
                if (pad_pressed(0, PADstart | PADRdown)) {
                    sfx(&sndSelect, 0x3000);
                    to_title();
                }
            }
            break;
        }

        if (msgTimer > 0) {
            msgTimer--;
            FntPrint(msgStream, "%s", msgText);
        }
        blend_layers();                      /* additives Mischen fuer alle Linien-Ebenen */
        music_update();                      /* Ende des Stuecks erkennen, von vorn beginnen */
        gfx_frame_end();
    }
    return 0;
}
