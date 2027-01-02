/*
 * NACHTLICHT - 2D-Jump'n'Run fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * In dieser Nacht haben die Schatten alle Laternen der Stadt ausgeblasen. Mira, die junge
 * Laternenanzuenderin, laeuft durch die Gassen, ueber die Daecher und auf den Uhrturm und
 * zuendet sie wieder an.
 *
 * Zeigt, wie ein Jump'n'Run aufgebaut ist:
 *   - Level als Text-Karten in levels.h (ein Zeichen = eine 16x16-Kachel). Kacheln haben
 *     Eigenschaften (fest, nur von oben begehbar, Stacheln, Wasser); Strasse, Mauern und
 *     Daecher bekommen ihre Kanten-Kachel automatisch
 *   - Sprungphysik in Festkomma (1 Pixel = 256): Beschleunigen, Bremsen, Rennen, Sprunghoehe
 *     je nach Haltedauer, "Coyote Time" und Sprungpuffer (verzeihen knappe Eingaben)
 *   - Kollision getrennt nach X und Y, Bretter nur von oben, bewegliche Plattformen, die Mira
 *     mitnehmen, broeckelnde Steine und Sprungfedern
 *   - Gegner: Russkaefer (draufspringen!), Stachelkaefer (lieber nicht), Fledermaeuse und
 *     Gespenster, die Mira verfolgen, aber das Licht brennender Laternen scheuen
 *   - Laternen als Kontrollpunkte, Funken (100 = ein Leben), drei versteckte Sterne pro Level
 *   - Hintergrund mit Farbverlauf, Mond, funkelnden Sternen und zwei Parallax-Ebenen
 *   - Lichtschein mit additiver Halbtransparenz, halb durchsichtige Gespenster
 *   - feste Logik-Schritte pro Bild (gfx_frame_vblanks): gleiches Tempo auch bei Rucklern
 *   - Musik aus SoundFont und MIDI (ps1lib/seq): der Soundchip spielt die Noten selbst mit
 *     den Instrumenten aus assets/band.sf2, ein Song je Level, Jingles fuer "geschafft" und
 *     "vorbei"; in der Pause schweigen Bass und Schlagzeug, die Laternen leuchten im Takt,
 *     und wenn im Uhrturm-Song die Glocke schlaegt (Marker im MIDI), glueht der Mond auf
 *   - Soundeffekte als VAG (ps1lib/sound), der Stern klingt als kleines Arpeggio aus
 *     einzelnen Noten der Celesta (seq_note_on)
 *
 * Die Grafiken erzeugt tools/gen-assets/jump-art.js; eigene PNGs mit derselben Aufteilung
 * funktionieren genauso (siehe T_*, F_*, EN_* und IT_* unten). Instrumente und Songs kommen
 * aus tools/gen-assets/jump-music.js; eigene .sf2- und .mid-Dateien gehen genauso.
 *
 * Steuerung: Steuerkreuz = laufen, X = springen (laenger halten = hoeher),
 *            Viereck halten = rennen, START = Pause.
 * Zum Bauen eigener Level: SELECT halten und mit dem Steuerkreuz frei durch den Level fliegen.
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/seq.h"
#include "assets.h"
#include "levels.h"

/* ---- Kacheln: Nummer = Position in assets/tiles.png (8 pro Zeile) ---------------------- */
enum {
    T_EMPTY = 0, T_COBBLE_TOP, T_COBBLE, T_EARTH, T_BRICK_TOP, T_BRICK, T_STONE_TOP, T_STONE,
    T_PLANK = 8, T_ROOF_TOP, T_ROOF, T_CHIMNEY_TOP, T_CHIMNEY, T_CRATE, T_SPIKES, T_WATER_TOP,
    T_WATER_TOP2 = 16, T_WATER, T_PLASTER, T_BEAM, T_WINDOW, T_WINDOW_DARK, T_DOOR_TOP, T_DOOR,
    T_DARK_BRICK = 24, T_SIGN, T_FLOWERS, T_BARREL, T_RAILING, T_TOWER, T_TOWER_WINDOW, T_GRATE,
    T_CLOCK = 32,       /* Zifferblatt 2x2: 32 33 / 40 41 */
    T_GEAR = 34,        /* Zahnrad 2x2:     34 35 / 42 43 */
    T_TOWER_BEAM = 36, T_HBEAM, T_DORMER, T_BALCONY,
    T_MOSS = 44, T_DARK_STONE = 46, T_IVY, T_CHAIN,
    T_COUNT = 64
};

/* Eigenschaften der Kacheln */
#define TF_SOLID  1     /* fest von allen Seiten                   */
#define TF_ONEWAY 2     /* nur von oben begehbar (Bretter, Balken) */
#define TF_SPIKE  4     /* Stacheln: verletzen beim Draufstehen    */
#define TF_WATER  8     /* Wasser: Mira geht unter                 */
static u_char tileFlags[T_COUNT];

/* Kartenzeichen -> Kachel (die Legende steht in levels.h) */
typedef struct { char ch; u_char tile; } CharTile;
static const CharTile charTiles[] = {
    { '#', T_COBBLE_TOP }, { 'b', T_BRICK_TOP }, { 's', T_STONE_TOP }, { 'r', T_ROOF_TOP },
    { 'h', T_CHIMNEY_TOP }, { 'x', T_CRATE },    { 'm', T_MOSS },      { '@', T_DORMER },
    { '-', T_PLANK },      { '_', T_BALCONY },    { 't', T_TOWER_BEAM }, { '^', T_SPIKES },   { '~', T_WATER_TOP },
    { 'p', T_PLASTER },    { '|', T_BEAM },       { '=', T_HBEAM },    { 'w', T_WINDOW },
    { 'o', T_WINDOW_DARK }, { 'd', T_DOOR_TOP },  { 'q', T_DOOR },     { 'k', T_DARK_BRICK },
    { '$', T_SIGN },       { 'f', T_FLOWERS },    { 'a', T_BARREL },   { 'i', T_RAILING },
    { 'T', T_TOWER },      { 'n', T_TOWER_WINDOW }, { 'g', T_GRATE },  { 'e', T_IVY },
    { 'l', T_CHAIN },      { 'u', T_DARK_STONE },
    { '1', T_CLOCK },      { '2', T_CLOCK + 1 },  { '3', T_CLOCK + 8 }, { '4', T_CLOCK + 9 },
    { '5', T_GEAR },       { '6', T_GEAR + 1 },   { '7', T_GEAR + 8 },  { '8', T_GEAR + 9 },
};
#define CHAR_TILES ((int)(sizeof charTiles / sizeof charTiles[0]))
static u_char charTile[128];

/* Zeichen fuer Objekte; die Kachel darunter uebernehmen sie vom linken Nachbarn */
static const char objectChars[] = "PLZ*SHKYFGMVcJ>v";

/* ---- Bilder in den Sprite-Sheets ----------------------------------------------------------- */
/* Mira: 32x32-Bilder in assets/mira.png, 4 pro Zeile, + F_LEFT = nach links schauend */
enum { F_IDLE = 0, F_RUN = 2, F_JUMP = 8, F_FALL, F_HURT, F_CHEER, F_CHEER2, F_DIE, F_SKID, F_LAND };
#define F_LEFT 16
/* Gegner: 32x32-Bilder in assets/enemies.png, 4 pro Zeile, + 2 = nach links schauend */
#define EN_BEETLE   0    /* 2 Bilder Laufen */
#define EN_SPIKY    4
#define EN_BAT      8    /* 3 Bilder Fluegelschlag */
#define EN_SQUASHED 11
#define EN_GHOST    12   /* 2 Bilder */
#define EN_POOF     16   /* 3 Bilder */
/* Gegenstaende in assets/items.png: Pixel-Position (u, v) */
#define IT_SPARK_U   0     /* 4 Bilder 16x16 nebeneinander */
#define IT_STAR_U    64    /* 2 Bilder */
#define IT_HEART_U   96
#define IT_NOHEART_U 112
#define IT_SPRING_V  16    /* u = 0 ausgefahren, 16 gedrueckt */
#define IT_CRUMBLE_U 32    /* v = 16, 3 Bilder */
#define IT_NOSTAR_U  80    /* v = 16 */
#define IT_HEAD_U    96    /* v = 16, Miras Kopf fuer die Leben */
#define IT_PLAT_V    32    /* 48x16 */
#define IT_LAMP_V    48    /* u = 0 aus, 16 an; 16x48 */
#define IT_GOAL_U    32    /* v = 48, u + 32 = an; 32x48 */
#define IT_MOON_U    96    /* v = 48, 32x32 */
#define IT_GLOW_U    96    /* v = 80, 32x32 Lichtschein */
#define IT_DIGIT_V   112   /* Ziffern 0-9 und x, je 8 breit */

/* ---- Tiefe in der Ordering Table (0 = ganz vorne) ---------------------------------------- */
#define Z_FADE    2
#define Z_HUD     4
#define Z_PARTS   6
#define Z_GLOW    8
#define Z_MIRA    10
#define Z_ENEMY   12
#define Z_ITEM    14
#define Z_TILES   20
#define Z_NEAR    24
#define Z_FAR     26
#define Z_MOON    28
#define Z_STARS   29
#define Z_SKY     30

/* ---- Physik (Festkomma: 256 = 1 Pixel pro Schritt) ----------------------------------------- */
#define PW            12     /* Miras Box in Pixeln */
#define PH            24
#define ACC_GROUND    28     /* Beschleunigung am Boden            */
#define ACC_TURN      56     /* Bremsen beim Richtungswechsel       */
#define ACC_AIR       20     /* Lenken in der Luft                  */
#define FRICTION      24     /* Ausrollen ohne Eingabe              */
#define MAX_WALK      512    /* 2 Pixel pro Schritt                 */
#define MAX_RUN       800    /* mit Viereck                         */
#define JUMP_SPEED    1408   /* Absprung (+ ein Teil des Tempos)    */
#define GRAV_HOLD     72     /* Schwerkraft beim Steigen mit X      */
#define GRAV_FALL     160    /* sonst (kurzer Sprung, Fallen)       */
#define MAX_FALL      1536
#define SPRING_SPEED  2300
#define STOMP_SPEED   1100
#define COYOTE        6      /* so viele Schritte nach der Kante darf man noch springen */
#define JUMP_BUFFER   6      /* so frueh vor der Landung darf man X schon druecken      */
#define PLAT_SPEED    192
#define MAX_HEARTS    3

#define ABS(a)        ((a) < 0 ? -(a) : (a))
#define SIGN(a)       ((a) > 0 ? 1 : (a) < 0 ? -1 : 0)

/* ---- Objekte im Level ---------------------------------------------------------------------- */
enum { E_NONE, E_SPARK, E_STAR, E_HEART, E_LAMP, E_GOAL, E_BEETLE, E_SPIKY, E_BAT, E_GHOST,
       E_PLAT, E_CRUMBLE, E_SPRING };

typedef struct {
    u_char type;
    u_char alive;       /* 0 = weg, 1 = da, 2 = besiegt (Animation laeuft) */
    u_char dir;         /* 0 = rechts, 1 = links */
    u_char frame;
    short  sx, sy;      /* Startpunkt in Pixeln */
    short  w, h;        /* Box in Pixeln */
    short  t;           /* Zaehler */
    short  ex, ey;      /* Plattform: Weg in Pixeln; Stern: Nummer; Laterne: brennt */
    int    x, y;        /* Box oben links, Festkomma */
    int    vx, vy;
    int    dx, dy;      /* Plattform: Bewegung in diesem Schritt */
} Ent;

#define MAX_ENTS 220
static Ent ents[MAX_ENTS];
static int nEnts;

/* ---- Partikel (Funkeln, Staub, Spritzer) --------------------------------------------------- */
typedef struct { int x, y; short vx, vy; u_char life, r, g, b; } Part;   /* Position in 1/16 Pixel */
#define MAX_PARTS 64
static Part parts[MAX_PARTS];

/* ---- Spielzustand -------------------------------------------------------------------------- */
enum { MS_PLAY, MS_DIE, MS_CHEER };
typedef struct {
    int x, y, vx, vy;    /* Box oben links, Festkomma */
    int dir;             /* 0 rechts, 1 links */
    int ground, coyote, jumpBuf, ride;
    int inv, hurtT;      /* Unverwundbarkeit, Rueckstoss */
    int state, timer, how;
    int runAnim, landT;
    int spring;          /* 1 = von einer Feder geschleudert: steigt immer voll */
    int prevBottom;      /* Unterkante vor diesem Schritt (fuer das Draufspringen) */
} Player;
static Player mira;

enum { ST_TITLE, ST_HELP, ST_INTRO, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER, ST_END };
static int state = ST_TITLE, stateT;

#define MAP_MAX 8192
static u_char tileMap[MAP_MAX];
static int mapW, mapH;
static int level, lives, hearts, sparks;
static int levelSparks, sparksTotal, starsGot, starCount;
static int starsTotal[LEVELS];                 /* beste Sterne je Level (Bitmaske) */
static int startX, startY, checkX, checkY;     /* Pixel */
static int camX, camY;                         /* Festkomma */
static int frame, fade = 255, fadeSpeed;
static int flyMode;
static int jumpEdge;                           /* X in diesem Bild gedrueckt (fuer den ersten Schritt) */
#define MAX_ROWS 128
static short rowLen[MAX_ROWS];

static GfxTexture texTiles, texMira, texEnemies, texItems, texFar, texNear, texLogo;
static SoundSample sndJump, sndStomp, sndSpark, sndHurt, sndSplash, sndBoing, sndIgnite,
                   sndCrumble, sndOneUp, sndMove, sndSelect;

/* Musik: die Instrumente (Programme der Bank, siehe assets.h) und ein Song je Level */
static SeqBank band;
#define PRG_CELESTA 1
#define SONG(a) ((const u_char *)(a))
static const u_char *curSong;
static int beatGlow;                           /* Laternen leuchten im Takt auf        */
static int bellGlow;                           /* die Turmglocke laesst den Mond gluehen */
static int chimeT = -1, chimeV[4];             /* Stern-Arpeggio                       */

static int startLevel;
static const char *const levelNames[LEVELS] = { "1 GASSEN", "2 DAECHER", "3 UHRTURM" };
static const MenuItem titleItems[] = { { "SPIEL STARTEN" }, { "LEVEL", &startLevel, 0, LEVELS - 1, levelNames }, { "STEUERUNG" } };
static const MenuItem pauseItems[] = { { "WEITER" }, { "LEVEL NEU STARTEN" }, { "ZUM TITEL" } };
static Menu titleMenu, pauseMenu;
static int sText;                              /* Untertitel im Titelbild */

static u_long seed = 0x13579bdf;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

/* einen Song spielen; laeuft er schon, spielt er einfach weiter (Titel -> Steuerung -> Titel) */
static void song(const u_char *s, int loop)
{
    if (s == curSong && seq_playing()) return;
    curSong = s;
    seq_volume(0x3fff);
    seq_play(s, &band, loop);
}

static const u_char *level_song(int n)
{
    if (n == 1) return SONG(ASSET_DAECHER);
    if (n == 2) return SONG(ASSET_UHRTURM);
    return SONG(ASSET_GASSEN);
}

/* Pause: nur Melodie, Spieluhr und Streicher spielen leise weiter (Kanal 3 = Bass, 10 = Schlagzeug) */
static void music_pause(int on)
{
    seq_channel_volume(2, on ? 0 : 127);
    seq_channel_volume(9, on ? 0 : 127);
    seq_volume(on ? 0x2400 : 0x3fff);
}

/* Stern: F-A-C-F auf der Celesta, alle 5 Bilder eine Note */
static void chime_update(int steps)
{
    static const u_char keys[4] = { 77, 81, 84, 89 };
    int i;
    if (chimeT < 0) return;
    for (i = 0; i < steps; i++, chimeT++) {
        if (chimeT % 5 == 0 && chimeT / 5 < 4) chimeV[chimeT / 5] = seq_note_on(&band, 0, PRG_CELESTA, keys[chimeT / 5], 112, 40 + chimeT * 2);
        if (chimeT == 70) {
            int k;
            for (k = 0; k < 4; k++) seq_note_off(chimeV[k]);   /* ausklingen lassen */
            chimeT = -2;
            break;
        }
    }
}

static int overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* ================================================================== Zeichnen */

/* Ausschnitt einer Textur; blend: 0 = deckend, 1 = halb durchsichtig, 2 = Licht (addieren) */
static void sprite(const GfxTexture *t, int x, int y, int u, int v, int w, int h, int blend, int z)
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
    setRGB0(s, 128, 128, 128);
    addPrim(gfx_ot() + z, s);
    /* SPRT hat keine eigene Texture Page: vorher setzen; Bits 5-6 = Mischmodus */
    setDrawTPage(tp, 0, 1, (t->tpage & ~0x60) | (blend == 2 ? 0x20 : 0));
    addPrim(gfx_ot() + z, tp);
}

/* weicher Lichtschein um (cx, cy): die Glow-Textur vergroessert und addiert */
static void glow(int cx, int cy, int size, int bright, int z)
{
    POLY_FT4 *p;
    int h = size >> 1;
    if (cx + h < 0 || cx - h >= GFX_SCREEN_W || cy + h < 0 || cy - h >= GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXYWH(p, cx - h, cy - h, size, size);
    setUVWH(p, texItems.u + IT_GLOW_U, texItems.v + 80, 31, 31);
    p->tpage = (texItems.tpage & ~0x60) | 0x20;   /* Mischmodus 1: Hintergrund + Textur */
    p->clut  = texItems.clut;
    setRGB0(p, bright, bright, bright);
    addPrim(gfx_ot() + z, p);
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
static void dim(int layers)
{
    while (layers-- > 0) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_FADE);
}

static void digits(int x, int y, int value, int n, int z)   /* n Stellen, mit fuehrenden Nullen */
{
    int i;
    for (i = n - 1; i >= 0; i--) {
        sprite(&texItems, x + i * 8, y, (value % 10) * 8, IT_DIGIT_V, 8, 12, 0, z);
        value /= 10;
    }
}

/* ---- Hintergrund ---------------------------------------------------------------------------- */
static void sky_draw(void)
{
    POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    if (!p) return;
    setPolyG4(p);
    setXYWH(p, 0, 0, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(p, 6, 8, 30);
    setRGB1(p, 6, 8, 30);
    setRGB2(p, 56, 38, 90);
    setRGB3(p, 56, 38, 90);
    addPrim(gfx_ot() + Z_SKY, p);
}

static void stars_draw(int cx, int cy)
{
    int i;
    for (i = 0; i < 48; i++) {
        u_long h = (u_long)(i + 1) * 2654435761u;
        int x = (int)((h >> 4) % 320) - (cx >> 5);
        int y = (int)((h >> 14) % 300) - (cy >> 5);
        int b = ((frame + i * 23) & 63) < 6 ? 255 : 110 + (int)(h % 80);
        x %= 320;
        if (x < 0) x += 320;
        y %= 300;
        if (y < 0) y += 300;
        if (y < GFX_SCREEN_H) gfx_rect(x, y, 1 + (b > 250), 1, b, b, b + (b < 230 ? 20 : 0), Z_STARS);
    }
}

/* Parallax-Ebene: 256 Pixel breit, wiederholt; darunter mit der Hausfarbe auffuellen */
static void layer_draw(const GfxTexture *t, int scroll, int y, int r, int g, int b, int z)
{
    int x;
    if (y >= GFX_SCREEN_H) return;
    for (x = -(scroll & 255); x < GFX_SCREEN_W; x += 256) sprite(t, x, y, 0, 0, 256, 96, 0, z);
    if (y + 96 < GFX_SCREEN_H) gfx_rect(0, y + 96, GFX_SCREEN_W, GFX_SCREEN_H - y - 96, r, g, b, z);
}

static void background_draw(int cx, int cy)
{
    int below = (mapH * 16 - GFX_SCREEN_H) - cy;    /* so weit ist die Kamera ueber dem Boden */
    sky_draw();
    stars_draw(cx, cy);
    sprite(&texItems, 244 - (cx >> 6), 22 + (below >> 4), IT_MOON_U, 48, 32, 32, 0, Z_MOON);
    if (bellGlow > 0) glow(260 - (cx >> 6), 38 + (below >> 4), 48 + bellGlow, bellGlow * 2, Z_MOON);
    layer_draw(&texFar, cx >> 2, 104 + (below >> 2), 26, 29, 58, Z_FAR);
    layer_draw(&texNear, cx >> 1, 144 + (below >> 1), 39, 42, 74, Z_NEAR);
}

/* ---- Karte ---------------------------------------------------------------------------------- */
static int tile_at(int tx, int ty)
{
    if (tx < 0 || tx >= mapW) return T_STONE;   /* links und rechts: unsichtbare Wand */
    if (ty < 0 || ty >= mapH) return T_EMPTY;   /* oben frei, unten der Abgrund       */
    return tileMap[ty * mapW + tx];
}

static int flags_at(int x, int y)               /* Pixel */
{
    return tileFlags[tile_at(x >> 4, y >> 4)];
}

static void map_draw(int cx, int cy)
{
    u_long *ot = gfx_ot() + Z_TILES;
    int tx0 = cx >> 4, ty0 = cy >> 4;
    int ox = -(cx & 15), oy = -(cy & 15);
    int water = (frame >> 4) & 1;
    int tx, ty, t;
    const u_char *row;
    SPRT_16 *s;
    DR_TPAGE *tp;

    for (ty = 0; ty < 16 && ty0 + ty < mapH; ty++) {
        if (ty0 + ty < 0) continue;
        row = tileMap + (ty0 + ty) * mapW;
        for (tx = 0; tx < 21 && tx0 + tx < mapW; tx++) {
            t = row[tx0 + tx];
            if (t == T_EMPTY) continue;
            if (t == T_WATER_TOP && water) t = T_WATER_TOP2;
            s = (SPRT_16 *)gfx_alloc(sizeof(SPRT_16));
            if (!s) break;
            setSprt16(s);
            setXY0(s, ox + tx * 16, oy + ty * 16);
            setUV0(s, texTiles.u + (t & 7) * 16, texTiles.v + (t >> 3) * 16);
            s->clut = texTiles.clut;
            setRGB0(s, 128, 128, 128);
            addPrim(ot, s);
        }
    }
    /* eine Texture Page fuer alle Kacheln: zuletzt eingefuegt = zuerst ausgefuehrt */
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (tp) {
        setDrawTPage(tp, 0, 1, texTiles.tpage);
        addPrim(ot, tp);
    }
}

/* ================================================================== Level laden */

static int is_object(char c)
{
    const char *o;
    for (o = objectChars; *o; o++) if (*o == c) return 1;
    return 0;
}

/* Kachel unter einer gleichen Kachel: Innenteil statt Kante (Strasse: danach Erde) */
static int inner_tile(char c, int deep)
{
    switch (c) {
    case '#': return deep ? T_EARTH : T_COBBLE;
    case 'b': return T_BRICK;
    case 's': return T_STONE;
    case 'r': return T_ROOF;
    case 'h': return T_CHIMNEY;
    case '~': return T_WATER;
    }
    return charTile[(u_char)c];
}

/* Zeichen der Karte; ausserhalb und hinter kurzen Zeilen leer, die Gaube zaehlt als Dach */
static char map_char(int x, int y)
{
    char c;
    if (y < 0 || y >= mapH || x < 0 || x >= rowLen[y]) return '.';
    c = levels[level].rows[y][x];
    return c == '@' ? 'r' : c;
}

static Ent *ent_new(int type, int x, int y, int w, int h)
{
    Ent *e;
    if (nEnts >= MAX_ENTS) return 0;
    e = &ents[nEnts++];
    e->type = (u_char)type;
    e->alive = 1;
    e->dir = 0;
    e->frame = 0;
    e->sx = (short)x;
    e->sy = (short)y;
    e->w = (short)w;
    e->h = (short)h;
    e->t = 0;
    e->ex = e->ey = 0;
    e->x = x << 8;
    e->y = y << 8;
    e->vx = e->vy = e->dx = e->dy = 0;
    return e;
}

static void spawn(char c, int tx, int ty)
{
    int x = tx * 16, y = ty * 16, n;
    Ent *e;
    switch (c) {
    case 'P': startX = x + 2; startY = y + 16 - PH; break;
    case 'L': ent_new(E_LAMP, x, y - 32, 16, 48); break;
    case 'Z': ent_new(E_GOAL, x - 8, y - 32, 32, 48); break;
    case '*': ent_new(E_SPARK, x + 3, y + 3, 10, 10); sparksTotal++; break;
    case 'S':
        e = ent_new(E_STAR, x + 1, y + 1, 14, 14);
        if (e) e->ey = (short)starCount++;
        break;
    case 'H': ent_new(E_HEART, x + 2, y + 3, 12, 10); break;
    case 'K': ent_new(E_BEETLE, x - 2, y + 3, 20, 13); break;
    case 'Y': ent_new(E_SPIKY, x - 2, y + 3, 20, 13); break;
    case 'F': ent_new(E_BAT, x + 1, y + 3, 14, 10); break;
    case 'G': ent_new(E_GHOST, x, y - 2, 16, 18); break;
    case 'M':                                   /* M>>>>> : die Pfeile markieren den Weg */
        for (n = 1; map_char(tx + n, ty) == '>'; n++) ;
        e = ent_new(E_PLAT, x, y, 48, 9);
        if (e && n > 3) e->ex = (short)((n - 3) * 16);
        break;
    case 'V':                                   /* V und darunter v: Weg nach unten */
        for (n = 1; map_char(tx, ty + n) == 'v'; n++) ;
        e = ent_new(E_PLAT, x, y, 48, 9);
        if (e) e->ey = (short)((n - 1) * 16);
        break;
    case 'c': ent_new(E_CRUMBLE, x, y, 16, 16); break;
    case 'J': ent_new(E_SPRING, x, y + 3, 16, 13); break;
    }
}

static void level_load(int n)
{
    int x, y, t;
    char c, above;
    const char *r;

    level = n;
    mapH = levels[n].h > MAX_ROWS ? MAX_ROWS : levels[n].h;
    mapW = 0;
    for (y = 0; y < mapH; y++) {
        r = levels[n].rows[y];
        for (x = 0; r[x]; x++) ;
        rowLen[y] = (short)x;
        if (x > mapW) mapW = x;
    }
    if (mapW * mapH > MAP_MAX) mapH = MAP_MAX / mapW;
    nEnts = 0;
    starCount = sparksTotal = 0;
    startX = 32;
    startY = 32;
    for (y = 0; y < mapH; y++) {
        for (x = 0; x < mapW; x++) {
            c = map_char(x, y);
            if (is_object(c)) {
                /* Objekt: dahinter die Deko-Kachel des linken Nachbarn */
                t = x > 0 ? tileMap[y * mapW + x - 1] : T_EMPTY;
                if (tileFlags[t]) t = T_EMPTY;
                spawn(c, x, y);
            } else {
                t = charTile[(u_char)c & 127];
                above = map_char(x, y - 1);
                if (t && above == c) t = inner_tile(c, map_char(x, y - 2) == c);
                if (x < rowLen[y] && levels[n].rows[y][x] == '@') t = T_DORMER;
            }
            tileMap[y * mapW + x] = (u_char)t;
        }
    }
    checkX = startX;
    checkY = startY;
    levelSparks = 0;
    starsGot = 0;
}

/* Gegner, Steine und Federn auf Anfang (nach einem verlorenen Leben) */
static void level_reset_objects(void)
{
    int i;
    Ent *e;
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        if (e->type >= E_BEETLE) {
            e->alive = 1;
            e->x = e->sx << 8;
            e->y = e->sy << 8;
            e->vx = e->vy = e->dx = e->dy = 0;
            e->t = 0;
            e->dir = 0;
            e->frame = 0;
        }
    }
}

/* ================================================================== Partikel */

static void particle(int x, int y, int vx, int vy, int life, int r, int g, int b)
{
    int i;
    Part *p;
    for (i = 0; i < MAX_PARTS; i++) {
        p = &parts[i];
        if (p->life) continue;
        p->x = x << 4;
        p->y = y << 4;
        p->vx = (short)vx;
        p->vy = (short)vy;
        p->life = (u_char)life;
        p->r = (u_char)r;
        p->g = (u_char)g;
        p->b = (u_char)b;
        return;
    }
}

static void burst(int x, int y, int n, int speed, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++)
        particle(x, y, rnd(speed * 2 + 1) - speed, rnd(speed * 2 + 1) - speed - speed / 2, 16 + rnd(16), r, g, b);
}

static void parts_update(void)
{
    int i;
    Part *p;
    for (i = 0; i < MAX_PARTS; i++) {
        p = &parts[i];
        if (!p->life) continue;
        p->life--;
        p->x += p->vx;
        p->y += p->vy;
        p->vy += 2;
    }
}

static void parts_draw(int cx, int cy, int z)
{
    int i, x, y;
    Part *p;
    for (i = 0; i < MAX_PARTS; i++) {
        p = &parts[i];
        if (!p->life) continue;
        x = (p->x >> 4) - cx;
        y = (p->y >> 4) - cy;
        if (x < -2 || y < -2 || x >= GFX_SCREEN_W || y >= GFX_SCREEN_H) continue;
        gfx_rect(x, y, p->life > 8 ? 2 : 1, p->life > 8 ? 2 : 1, p->r, p->g, p->b, z);
    }
}

/* ================================================================== Mira */

static void mira_place(int x, int y)
{
    mira.x = x << 8;
    mira.y = y << 8;
    mira.vx = mira.vy = 0;
    mira.dir = 0;
    mira.ground = 1;
    mira.coyote = mira.jumpBuf = 0;
    mira.ride = -1;
    mira.inv = mira.hurtT = 0;
    mira.state = MS_PLAY;
    mira.timer = 0;
    mira.landT = 0;
    mira.spring = 0;
}

static void mira_die(int how)        /* 0 = besiegt, 1 = Wasser, 2 = Abgrund */
{
    if (mira.state != MS_PLAY || flyMode) return;
    mira.state = MS_DIE;
    mira.how = how;
    mira.timer = 0;
    mira.vx = 0;
    mira.vy = how == 0 ? -1700 : 0;
    mira.ride = -1;
    hearts = 0;
    if (how == 1) {
        sfx(&sndSplash);
        burst((mira.x >> 8) + PW / 2, (mira.y >> 8) + PH - 8, 14, 24, 128, 176, 234);
    } else {
        sfx(&sndHurt);
    }
    seq_fade(0x1400, 20);
}

static void mira_hurt(int fromX)
{
    if (mira.inv || mira.state != MS_PLAY || flyMode) return;
    if (--hearts <= 0) {
        mira_die(0);
        return;
    }
    mira.inv = 100;
    mira.hurtT = 18;
    mira.vx = (mira.x >> 8) + PW / 2 < fromX ? -640 : 640;
    mira.vy = -900;
    mira.ground = 0;
    mira.ride = -1;
    sfx(&sndHurt);
}

static int is_platform(const Ent *e)
{
    return e->alive == 1 && (e->type == E_PLAT || e->type == E_CRUMBLE || e->type == E_SPRING);
}

/* steht Mira auf etwas? (Fuesse genau auf einer Oberkante) Liefert Kachel-Flags oder 0x100
   fuer ein Objekt (mira.ride = Nummer) */
static int ground_probe(void)
{
    int x0 = mira.x >> 8, x1 = x0 + PW - 1;
    int by = (mira.y >> 8) + PH;               /* erste Pixelzeile unter den Fuessen */
    int f = 0, i;
    Ent *e;
    if ((by & 15) == 0) {
        f = flags_at(x0, by) | flags_at(x1, by);
        if (f & (TF_SOLID | TF_ONEWAY)) return f;
    }
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        if (!is_platform(e) || (e->y >> 8) != by) continue;
        if (x1 < (e->x >> 8) || x0 >= (e->x >> 8) + e->w) continue;
        mira.ride = i;
        return 0x100;
    }
    return 0;
}

static void move_x(void)
{
    int nx = mira.x + mira.vx;
    int y0 = mira.y >> 8, y1 = y0 + PH - 1, edge, ty;
    if (mira.vx > 0) {
        edge = (nx >> 8) + PW - 1;
        if ((edge >> 4) != (((mira.x >> 8) + PW - 1) >> 4)) {
            for (ty = y0 >> 4; ty <= y1 >> 4; ty++) {
                if (tileFlags[tile_at(edge >> 4, ty)] & TF_SOLID) {
                    nx = (((edge >> 4) << 4) - PW) << 8;
                    mira.vx = 0;
                    break;
                }
            }
        }
    } else if (mira.vx < 0) {
        edge = nx >> 8;
        if ((edge >> 4) != ((mira.x >> 8) >> 4)) {
            for (ty = y0 >> 4; ty <= y1 >> 4; ty++) {
                if (tileFlags[tile_at(edge >> 4, ty)] & TF_SOLID) {
                    nx = (((edge >> 4) + 1) << 4) << 8;
                    mira.vx = 0;
                    break;
                }
            }
        }
    }
    mira.x = nx;
}

/* liefert 1, wenn Mira gelandet ist; Federn schleudern sie gleich wieder hoch */
static int move_y(void)
{
    int ny = mira.y + mira.vy;
    int x0 = mira.x >> 8, x1 = x0 + PW - 1;
    int b = (mira.y >> 8) + PH - 1, nb = (ny >> 8) + PH - 1;   /* unterste Pixelzeile */
    int top, i, land = -1, landEnt = -1;
    Ent *e;

    if (mira.vy > 0) {
        if ((nb >> 4) > (b >> 4)) {             /* die Fuesse erreichen eine neue Kachelzeile */
            int f = flags_at(x0, nb) | flags_at(x1, nb);
            if (f & (TF_SOLID | TF_ONEWAY)) land = (nb >> 4) << 4;
        }
        for (i = 0; i < nEnts; i++) {
            e = &ents[i];
            if (!is_platform(e)) continue;
            top = e->y >> 8;
            if (b >= top || nb < top) continue;
            if (x1 < (e->x >> 8) || x0 >= (e->x >> 8) + e->w) continue;
            if (land < 0 || top < land) {
                land = top;
                landEnt = i;
            }
        }
        if (land >= 0) {
            mira.y = (land - PH) << 8;
            if (landEnt >= 0 && ents[landEnt].type == E_SPRING) {
                e = &ents[landEnt];
                e->t = 12;
                mira.vy = -(SPRING_SPEED + (pad_held(0, PADRdown) ? 200 : 0));
                mira.spring = 1;
                mira.ride = -1;
                mira.coyote = 0;
                sfx(&sndBoing);
                return 0;
            }
            mira.vy = 0;
            return 1;
        }
    } else if (mira.vy < 0) {
        int t = mira.y >> 8, nt = ny >> 8;
        if ((nt >> 4) < (t >> 4) && ((flags_at(x0, nt) | flags_at(x1, nt)) & TF_SOLID)) {
            mira.y = ((nt >> 4) + 1) << 12;    /* Kopf stoesst an */
            mira.vy = 0;
            return 0;
        }
    }
    mira.y = ny;
    return 0;
}

static void mira_step(int jumpPressed)
{
    int left = pad_held(0, PADLleft), right = pad_held(0, PADLright);
    int max = pad_held(0, PADRleft) ? MAX_RUN : MAX_WALK;
    int target = 0, acc, landed, fall, f;
    Ent *e;

    if (mira.state == MS_DIE) {
        mira.timer++;
        if (mira.how == 0 && mira.timer > 20) {   /* kurz stehen, dann aus dem Bild fallen */
            mira.vy += GRAV_FALL / 2;
            if (mira.vy > MAX_FALL) mira.vy = MAX_FALL;
            mira.y += mira.vy;
        }
        return;
    }

    /* Testmodus: SELECT halten = frei fliegen, ohne Kollision */
    flyMode = pad_held(0, PADselect);
    if (flyMode) {
        mira.x += (right - left) * 1024;
        mira.y += (pad_held(0, PADLdown) - pad_held(0, PADLup)) * 1024;
        if (mira.x < 0) mira.x = 0;
        mira.vx = mira.vy = 0;
        mira.ride = -1;
        return;
    }

    mira.prevBottom = (mira.y >> 8) + PH;
    if (mira.ride >= 0) {                       /* die Plattform nimmt Mira mit */
        e = &ents[mira.ride];
        mira.x += e->dx;
        mira.y = ((e->y >> 8) - PH) << 8;
    }
    if (mira.inv) mira.inv--;
    if (mira.landT) mira.landT--;

    if (mira.state == MS_CHEER) {
        left = right = 0;
        jumpPressed = 0;
    }
    if (mira.hurtT) {                           /* waehrend des Rueckstosses keine Steuerung */
        mira.hurtT--;
        left = right = 0;
    }
    if (right && !left) {
        target = max;
        mira.dir = 0;
    } else if (left && !right) {
        target = -max;
        mira.dir = 1;
    }
    if (target == 0) acc = mira.ground ? FRICTION : (mira.hurtT ? 0 : 6);
    else if (!mira.ground) acc = ACC_AIR;
    else acc = (target > 0) != (mira.vx > 0) && mira.vx ? ACC_TURN : ACC_GROUND;
    if (mira.vx < target) {
        mira.vx += acc;
        if (mira.vx > target) mira.vx = target;
    } else if (mira.vx > target) {
        mira.vx -= acc;
        if (mira.vx < target) mira.vx = target;
    }

    /* Springen mit Puffer und "Coyote Time" */
    if (jumpPressed) mira.jumpBuf = JUMP_BUFFER;
    if (mira.ground) mira.coyote = COYOTE;
    else if (mira.coyote) mira.coyote--;
    if (mira.jumpBuf) {
        mira.jumpBuf--;
        if (mira.coyote) {
            mira.vy = -(JUMP_SPEED + ABS(mira.vx) / 6);
            mira.jumpBuf = mira.coyote = 0;
            mira.ground = 0;
            mira.ride = -1;
            sfx(&sndJump);
        }
    }
    /* X gehalten: beim Steigen weniger Schwerkraft = hoeherer Sprung */
    if (mira.vy >= 0) mira.spring = 0;
    mira.vy += (mira.vy < 0 && (pad_held(0, PADRdown) || mira.spring)) ? GRAV_HOLD : GRAV_FALL;
    if (mira.vy > MAX_FALL) mira.vy = MAX_FALL;

    fall = mira.vy;
    move_x();
    landed = move_y();

    mira.ride = -1;
    f = mira.vy >= 0 ? ground_probe() : 0;
    mira.ground = f != 0;
    if (mira.ground) {
        if (landed && fall > 1100) {
            mira.landT = 6;
            burst((mira.x >> 8) + PW / 2, (mira.y >> 8) + PH, 4, 10, 150, 150, 170);
        }
        mira.vy = 0;
        mira.y &= ~255;
        if (mira.ride >= 0 && ents[mira.ride].type == E_CRUMBLE && !ents[mira.ride].vx) {
            ents[mira.ride].vx = 1;           /* der Stein beginnt zu broeckeln */
            sfx(&sndCrumble);
        }
        if ((f & TF_SPIKE) && !mira.inv) {
            mira_hurt((mira.x >> 8) + PW / 2 + (mira.dir ? -8 : 8));
            if (mira.state == MS_PLAY) {
                mira.vy = -1200;
                mira.ground = 0;
            }
        }
    }

    /* Wasser und Abgrund */
    if (flags_at((mira.x >> 8) + PW / 2, (mira.y >> 8) + PH - 6) & TF_WATER) mira_die(1);
    if ((mira.y >> 8) > mapH * 16 + 16) mira_die(2);
}

/* ================================================================== Objekte */

static int lamp_near(int x, int y, int range, int *lx, int *ly)
{
    int i, dx, dy;
    Ent *e;
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        if ((e->type != E_LAMP && e->type != E_GOAL) || !e->ex) continue;
        dx = (e->x >> 8) + (e->w >> 1) - x;
        dy = (e->y >> 8) + 8 - y;
        if (ABS(dx) < range && ABS(dy) < range) {
            *lx = x + dx;
            *ly = y + dy;
            return 1;
        }
    }
    return 0;
}

static void walker_update(Ent *e, int speed)
{
    int x, y, front;
    if (e->alive == 2) {                        /* zerdrueckt: kurz liegen lassen */
        if (++e->t > 40) {
            e->alive = 0;
            burst((e->x >> 8) + 10, (e->y >> 8) + 8, 6, 12, 200, 200, 220);
        }
        return;
    }
    e->x += e->dir ? -speed : speed;
    x = e->x >> 8;
    y = e->y >> 8;
    front = e->dir ? x - 1 : x + e->w;
    /* umdrehen an Waenden und Kanten */
    if ((flags_at(front, y + e->h - 4) & TF_SOLID) || !(flags_at(front, y + e->h + 2) & (TF_SOLID | TF_ONEWAY))) {
        e->dir ^= 1;
        e->x += e->dir ? -speed : speed;
    }
    if (++e->t >= 10) {
        e->t = 0;
        e->frame ^= 1;
    }
}

static void bat_update(Ent *e)
{
    if (e->alive == 2) {
        if (++e->t > 12) e->alive = 0;
        return;
    }
    e->t++;
    e->x = (e->sx << 8) + ((isin(e->t * 14) * 48) >> 4);
    e->y = (e->sy << 8) + ((isin(e->t * 31) * 10) >> 4);
    e->frame = (u_char)((e->t >> 3) & 3);
    if (e->frame == 3) e->frame = 1;
}

static void ghost_update(Ent *e)
{
    int gx = (e->x >> 8) + 8, gy = (e->y >> 8) + 9;
    int mx = (mira.x >> 8) + PW / 2, my = (mira.y >> 8) + PH / 2;
    int dx = mx - gx, dy = my - gy, lx, ly;
    e->t++;
    e->frame = (u_char)((e->t >> 4) & 1);
    if (lamp_near(gx, gy, 104, &lx, &ly)) {     /* Licht! weg hier */
        e->vx -= SIGN(lx - gx) * 10;
        e->vy -= SIGN(ly - gy) * 8;
        e->ey = 1;
    } else if (ABS(dx) < 200 && ABS(dy) < 150 && mira.state == MS_PLAY && !flyMode) {
        e->vx += SIGN(dx) * 5;                 /* Mira langsam verfolgen */
        e->vy += SIGN(dy) * 4;
        e->ey = 0;
    } else {
        e->vx += SIGN(e->sx + 8 - gx) * 3;     /* zurueck zum Startpunkt */
        e->vy += SIGN(e->sy + 9 - gy) * 3;
        e->ey = 0;
    }
    if (e->vx > 150) e->vx = 150;
    if (e->vx < -150) e->vx = -150;
    if (e->vy > 100) e->vy = 100;
    if (e->vy < -100) e->vy = -100;
    e->x += e->vx;
    e->y += e->vy + (isin(e->t * 40) >> 6);     /* leichtes Schweben */
    e->dir = dx < 0;
}

static void plat_update(Ent *e)
{
    int ox = e->x, oy = e->y;
    if (e->t > 0) {
        e->t--;                                 /* Pause an den Enden */
    } else if (e->ex) {
        e->x += e->dir ? -PLAT_SPEED : PLAT_SPEED;
        if (!e->dir && e->x >= (e->sx + e->ex) << 8) { e->x = (e->sx + e->ex) << 8; e->dir = 1; e->t = 40; }
        if (e->dir && e->x <= e->sx << 8) { e->x = e->sx << 8; e->dir = 0; e->t = 40; }
    } else if (e->ey) {
        e->y += e->dir ? -PLAT_SPEED : PLAT_SPEED;
        if (!e->dir && e->y >= (e->sy + e->ey) << 8) { e->y = (e->sy + e->ey) << 8; e->dir = 1; e->t = 40; }
        if (e->dir && e->y <= e->sy << 8) { e->y = e->sy << 8; e->dir = 0; e->t = 40; }
    }
    e->dx = e->x - ox;
    e->dy = e->y - oy;
}

static void crumble_update(Ent *e)
{
    if (e->alive == 1 && e->vx) {               /* broeckelt: nach 40 Schritten faellt er */
        e->t++;
        e->frame = (u_char)(e->t / 14);
        if (e->t >= 40) {
            e->alive = 0;
            e->t = 0;
            burst((e->x >> 8) + 8, (e->y >> 8) + 8, 10, 14, 154, 138, 114);
        }
    } else if (!e->alive) {                     /* nach einer Weile kommt er wieder */
        if (++e->t > 240 && !overlap(mira.x >> 8, mira.y >> 8, PW, PH, e->sx, e->sy - 4, 16, 20)) {
            e->alive = 1;
            e->vx = 0;
            e->t = 0;
            e->frame = 0;
        }
    }
}

/* Mira trifft einen Gegner: von oben = besiegt (ausser Stacheln und Gespenster) */
static void enemy_touch(Ent *e)
{
    int ex = e->x >> 8, ey = e->y >> 8;
    if (e->alive != 1 || mira.state != MS_PLAY || flyMode) return;
    if (!overlap((mira.x >> 8) + 1, (mira.y >> 8) + 2, PW - 2, PH - 2, ex + 2, ey + 2, e->w - 4, e->h - 3)) return;
    if ((e->type == E_BEETLE || e->type == E_BAT) && mira.vy > 0 && mira.prevBottom <= ey + 8) {
        e->alive = 2;
        e->t = 0;
        mira.vy = -(STOMP_SPEED + (pad_held(0, PADRdown) ? 500 : 0));
        mira.y = (ey - PH) << 8;
        sfx(&sndStomp);
        burst(ex + e->w / 2, ey, 6, 14, 255, 240, 180);
        return;
    }
    mira_hurt(ex + e->w / 2);
}

static void level_clear(Ent *goal);

static void item_touch(Ent *e)
{
    if (!overlap(mira.x >> 8, mira.y >> 8, PW, PH, e->x >> 8, e->y >> 8, e->w, e->h)) return;
    if (mira.state != MS_PLAY || flyMode) return;
    switch (e->type) {
    case E_SPARK:
        e->alive = 0;
        levelSparks++;
        burst((e->x >> 8) + 5, (e->y >> 8) + 5, 4, 10, 255, 230, 120);
        if (++sparks >= 100) {
            sparks -= 100;
            lives++;
            sfx(&sndOneUp);
        } else {
            sfx(&sndSpark);
        }
        break;
    case E_STAR:
        e->alive = 0;
        starsGot |= 1 << e->ey;
        chimeT = 0;
        burst((e->x >> 8) + 7, (e->y >> 8) + 7, 12, 20, 255, 210, 60);
        break;
    case E_HEART:
        e->alive = 0;
        if (hearts < MAX_HEARTS) hearts++;
        sfx(&sndOneUp);
        break;
    case E_LAMP:
        if (!e->ex) {                           /* anzuenden = neuer Kontrollpunkt */
            e->ex = 1;
            checkX = (e->x >> 8) + 2;
            checkY = (e->y >> 8) + 48 - PH;
            sfx(&sndIgnite);
            burst((e->x >> 8) + 8, (e->y >> 8) + 8, 14, 18, 255, 210, 90);
        }
        break;
    case E_GOAL:
        if (!e->ex) level_clear(e);
        break;
    }
}

static int on_screen(const Ent *e, int margin)
{
    int x = (e->x >> 8) - (camX >> 8), y = (e->y >> 8) - (camY >> 8);
    return x > -margin - e->w && x < GFX_SCREEN_W + margin && y > -margin - e->h && y < GFX_SCREEN_H + margin;
}

static void ents_update(void)
{
    int i;
    Ent *e;
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        switch (e->type) {
        case E_PLAT:    plat_update(e); break;
        case E_CRUMBLE: crumble_update(e); break;
        case E_SPRING:  if (e->t) e->t--; break;
        }
    }
    mira_step(jumpEdge);
    jumpEdge = 0;
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        if (!e->alive) continue;
        if (e->type >= E_BEETLE && e->type <= E_GHOST && !on_screen(e, 96)) continue;   /* weit weg: ruhen */
        switch (e->type) {
        case E_BEETLE: walker_update(e, 128); enemy_touch(e); break;
        case E_SPIKY:  walker_update(e, 176); enemy_touch(e); break;
        case E_BAT:    bat_update(e); enemy_touch(e); break;
        case E_GHOST:  ghost_update(e); enemy_touch(e); break;
        case E_SPARK: case E_STAR: case E_HEART: case E_LAMP: case E_GOAL:
            item_touch(e);
            break;
        }
    }
    parts_update();
}

/* ================================================================== Kamera */

static void camera_update(int snap)
{
    int tx = (mira.x >> 8) + PW / 2 - GFX_SCREEN_W / 2 + (mira.dir ? -24 : 24);
    int ty = (mira.y >> 8) + PH / 2 - GFX_SCREEN_H / 2 - 8;
    int maxX = mapW * 16 - GFX_SCREEN_W, maxY = mapH * 16 - GFX_SCREEN_H;
    if (snap) {
        camX = tx << 8;
        camY = ty << 8;
    } else {
        camX += ((tx << 8) - camX) >> 3;
        camY += ((ty << 8) - camY) >> 3;
    }
    if (camX > maxX << 8) camX = maxX << 8;
    if (camX < 0) camX = 0;
    if (camY > maxY << 8) camY = maxY << 8;
    if (camY < 0) camY = 0;
}

/* ================================================================== Bild */

static void ents_draw(int cx, int cy)
{
    int i, x, y, f;
    Ent *e;
    for (i = 0; i < nEnts; i++) {
        e = &ents[i];
        if (!e->alive) continue;
        x = (e->x >> 8) - cx;
        y = (e->y >> 8) - cy;
        if (x < -48 || x > GFX_SCREEN_W + 16 || y < -64 || y > GFX_SCREEN_H + 16) continue;
        switch (e->type) {
        case E_SPARK:
            sprite(&texItems, x - 3, y - 3, IT_SPARK_U + (((frame >> 3) + i) & 3) * 16, 0, 16, 16, 0, Z_ITEM);
            break;
        case E_STAR:
            sprite(&texItems, x - 1, y - 1 + (((frame >> 4) & 1) ? 1 : 0), IT_STAR_U + ((frame >> 5) & 1) * 16, 0, 16, 16, 0, Z_ITEM);
            glow(x + 7, y + 7, 40, 70, Z_GLOW);
            break;
        case E_HEART:
            sprite(&texItems, x - 2, y - 3 - ((frame >> 4) & 1), IT_HEART_U, 0, 16, 16, 0, Z_ITEM);
            break;
        case E_LAMP:
            sprite(&texItems, x, y, e->ex ? 16 : 0, IT_LAMP_V, 16, 48, 0, Z_ITEM);
            if (e->ex) glow(x + 8, y + 8, 72 + (beatGlow >> 1), 100 + ((frame >> 2) & 7) + beatGlow, Z_GLOW);
            break;
        case E_GOAL:
            sprite(&texItems, x, y, IT_GOAL_U + (e->ex ? 32 : 0), 48, 32, 48, 0, Z_ITEM);
            glow(x + 16, y + 17, e->ex ? 128 : 56, e->ex ? 96 : 40 + ((frame >> 3) & 15), Z_GLOW);
            break;
        case E_BEETLE:
        case E_SPIKY:
            if (e->alive == 2) f = EN_SQUASHED;
            else f = (e->type == E_BEETLE ? EN_BEETLE : EN_SPIKY) + e->frame + e->dir * 2;
            sprite(&texEnemies, x - 6, y + e->h - 31, (f & 3) * 32, (f >> 2) * 32, 32, 32, 0, Z_ENEMY);
            break;
        case E_BAT:
            f = e->alive == 2 ? EN_POOF + (e->t >> 2) % 3 : EN_BAT + e->frame;
            sprite(&texEnemies, x - 9, y - 12, (f & 3) * 32, (f >> 2) * 32, 32, 32, 0, Z_ENEMY);
            break;
        case E_GHOST:
            f = EN_GHOST + e->frame + e->dir * 2;
            /* halb durchsichtig; im Licht flackert es */
            if (!e->ey || (frame & 2))
                sprite(&texEnemies, x - 8, y - 8, (f & 3) * 32, (f >> 2) * 32, 32, 32, 1, Z_ENEMY);
            break;
        case E_PLAT:
            sprite(&texItems, x, y, 0, IT_PLAT_V, 48, 16, 0, Z_ITEM);
            break;
        case E_CRUMBLE:
            sprite(&texItems, x + (e->vx && (frame & 2) ? 1 : 0), y, IT_CRUMBLE_U + e->frame * 16, 16, 16, 16, 0, Z_ITEM);
            break;
        case E_SPRING:
            sprite(&texItems, x, y - 3, e->t ? 16 : 0, IT_SPRING_V, 16, 16, 0, Z_ITEM);
            break;
        }
    }
}

static void mira_draw(int cx, int cy)
{
    int x = (mira.x >> 8) - cx, y = (mira.y >> 8) - cy, f;
    int moving = pad_held(0, PADLleft | PADLright);
    if (mira.state == MS_DIE) {
        if (mira.how) return;                  /* im Wasser / im Abgrund verschwunden */
        f = F_DIE;
    } else if (mira.state == MS_CHEER) {
        f = ((frame >> 4) & 1) ? F_CHEER2 : F_CHEER;
    } else if (mira.hurtT) {
        f = F_HURT;
    } else if (!mira.ground) {
        f = mira.vy < 0 ? F_JUMP : F_FALL;
    } else if (mira.landT) {
        f = F_LAND;
    } else if (moving && ((mira.vx > 128 && mira.dir) || (mira.vx < -128 && !mira.dir))) {
        f = F_SKID;
    } else if (ABS(mira.vx) > 32) {
        mira.runAnim += ABS(mira.vx);
        f = F_RUN + (mira.runAnim >> 11) % 6;
    } else {
        f = F_IDLE + ((frame >> 5) & 1);
    }
    if (mira.dir) f += F_LEFT;
    if (mira.inv && (frame & 4) && mira.state == MS_PLAY) return;   /* blinken */
    sprite(&texMira, x - 10, y - 8, (f & 3) * 32, (f >> 2) * 32, 32, 32, 0, Z_MIRA);
    if (mira.state != MS_DIE)
        glow(x + (mira.dir ? 3 : 9), y + 16, 56, 72 + ((frame * 7) & 15), Z_GLOW);
}

static void hud_draw(void)
{
    int i;
    for (i = 0; i < MAX_HEARTS; i++) sprite(&texItems, 6 + i * 14, 6, i < hearts ? IT_HEART_U : IT_NOHEART_U, 0, 16, 16, 0, Z_HUD);
    sprite(&texItems, 56, 6, IT_SPARK_U + ((frame >> 3) & 3) * 16, 0, 16, 16, 0, Z_HUD);
    sprite(&texItems, 72, 9, 80, IT_DIGIT_V, 8, 12, 0, Z_HUD);   /* x */
    digits(80, 9, sparks, 2, Z_HUD);
    sprite(&texItems, 112, 6, IT_HEAD_U, 16, 16, 16, 0, Z_HUD);
    sprite(&texItems, 128, 9, 80, IT_DIGIT_V, 8, 12, 0, Z_HUD);
    digits(136, 9, lives > 9 ? 9 : lives, 1, Z_HUD);
    for (i = 0; i < 3 && i < starCount; i++) {
        if (starsGot & (1 << i)) sprite(&texItems, 260 + i * 18, 6, IT_STAR_U, 0, 16, 16, 0, Z_HUD);
        else sprite(&texItems, 260 + i * 18, 6, IT_NOSTAR_U, 16, 16, 16, 0, Z_HUD);
    }
}

/* die Spielwelt; mit hud = 1 auch Mira und die Anzeige */
static void world_draw(int hud)
{
    int cx = camX >> 8, cy = camY >> 8;
    background_draw(cx, cy);
    map_draw(cx, cy);
    ents_draw(cx, cy);
    parts_draw(cx, cy, Z_PARTS);
    if (hud) {
        mira_draw(cx, cy);
        hud_draw();
    }
}

/* ================================================================== Ablauf */

static void level_start(int n)
{
    level_load(n);
    hearts = MAX_HEARTS;
    mira_place(startX, startY);
    camera_update(1);
    state = ST_INTRO;
    stateT = 0;
    fade = 255;
    fadeSpeed = 0;
    song(level_song(n), 1);
}

static void respawn(void)
{
    hearts = MAX_HEARTS;
    level_reset_objects();
    mira_place(checkX, checkY);
    camera_update(1);
    fadeSpeed = -16;
    seq_fade(0x3fff, 30);
}

static void level_clear(Ent *goal)
{
    goal->ex = 1;
    mira.state = MS_CHEER;
    mira.vx = 0;
    state = ST_CLEAR;
    stateT = 0;
    starsTotal[level] |= starsGot;
    curSong = SONG(ASSET_GESCHAFFT);
    seq_volume(0x3fff);
    seq_play(curSong, &band, 0);              /* 0 = einmal, ohne Schleife */
    burst((goal->x >> 8) + 16, (goal->y >> 8) + 16, 24, 28, 255, 220, 100);
}

static void new_game(int startAt)
{
    lives = 4;
    sparks = 0;
    level_start(startAt);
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

/* Titelbild: der erste Level zieht langsam vorbei; logo = 1: mit Schriftzug, dark = Abdunkeln */
static void title_draw(int logo, int dark)
{
    camX = (600 + ((isin(frame * 2) * 560) >> 12)) << 8;
    camY = (mapH * 16 - GFX_SCREEN_H) << 8;
    world_draw(0);
    if (logo) {
        sprite(&texLogo, 32, 28, 0, 0, 256, 48, 0, 1);   /* vor der Abdunkelung */
        FntPrint(sText, "DIE LATERNEN DER STADT");
    }
    dim(dark);
}

static void help_draw(void)
{
    int s = gfx_text_debug();
    FntPrint(s, "\n");
    center("STEUERUNG");
    FntPrint(s, "\nSTEUERKREUZ  LAUFEN\n\n");
    FntPrint(s, "X            SPRINGEN\n\n");
    FntPrint(s, "X HALTEN     HOEHER SPRINGEN\n\n");
    FntPrint(s, "VIERECK      RENNEN\n\n");
    FntPrint(s, "START        PAUSE\n\n");
    FntPrint(s, "SELECT       FLIEGEN (TEST)\n\n\n");
    FntPrint(s, "SPRING AUF KAEFER, NICHT AUF\n\n");
    FntPrint(s, "STACHELN. GESPENSTER SCHEUEN\n\n");
    FntPrint(s, "DAS LICHT. 100 FUNKEN = 1 LEBEN\n\n");
    center("X = ZURUECK");
}

static void intro_draw(void)
{
    FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n");
    if (level == 0) center("LEVEL 1");
    else if (level == 1) center("LEVEL 2");
    else center("LEVEL 3");
    FntPrint(gfx_text_debug(), "\n");
    center(levels[level].name);
    FntPrint(gfx_text_debug(), "\n\n\n");
    center("ZUENDE DIE LATERNEN AN!");
    sprite(&texItems, 134, 150, IT_HEAD_U, 16, 16, 16, 0, Z_FADE - 1);
    sprite(&texItems, 152, 153, 80, IT_DIGIT_V, 8, 12, 0, Z_FADE - 1);
    digits(162, 153, lives > 9 ? 9 : lives, 1, Z_FADE - 1);
}

static void clear_draw(void)
{
    int i, n = 0, s = gfx_text_debug();
    for (i = 0; i < 3; i++) if (starsGot & (1 << i)) n++;
    FntPrint(s, "\n\n\n\n\n");
    center("GESCHAFFT!");
    FntPrint(s, "\n\n        FUNKEN  %d / %d\n\n", levelSparks, sparksTotal);
    FntPrint(s, "        STERNE  %d / %d\n\n\n", n, starCount);
    if (stateT > 90 && (frame & 32)) center("X = WEITER");
    gfx_rect_alpha(56, 44, 208, 104, 0, 0, 30, Z_HUD + 1);
}

static void end_draw(void)
{
    int i, l, n = 0;
    for (l = 0; l < LEVELS; l++) for (i = 0; i < 3; i++) if (starsTotal[l] & (1 << i)) n++;
    FntPrint(gfx_text_debug(), "\n\n\n\n");
    center("DIE STADT LEUCHTET WIEDER!");
    FntPrint(gfx_text_debug(), "\n\n");
    center("MIRA HAT ALLE LATERNEN");
    center("ANGEZUENDET.");
    FntPrint(gfx_text_debug(), "\n\n          STERNE  %d / 9\n\n\n", n);
    center("DANKE FUERS SPIELEN");
    center("GEMACHT MIT DER PS1 IDE");
    FntPrint(gfx_text_debug(), "\n");
    if (stateT > 90) center("X = TITEL");
}

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_TILES, &texTiles);
    gfx_load_tim((u_long *)ASSET_MIRA, &texMira);
    gfx_load_tim((u_long *)ASSET_ENEMIES, &texEnemies);
    gfx_load_tim((u_long *)ASSET_ITEMS, &texItems);
    gfx_load_tim((u_long *)ASSET_FAR, &texFar);
    gfx_load_tim((u_long *)ASSET_NEAR, &texNear);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    sound_load_vag((u_char *)ASSET_JUMP, &sndJump);
    sound_load_vag((u_char *)ASSET_STOMP, &sndStomp);
    sound_load_vag((u_char *)ASSET_SPARK, &sndSpark);
    sound_load_vag((u_char *)ASSET_HURT, &sndHurt);
    sound_load_vag((u_char *)ASSET_SPLASH, &sndSplash);
    sound_load_vag((u_char *)ASSET_BOING, &sndBoing);
    sound_load_vag((u_char *)ASSET_IGNITE, &sndIgnite);
    sound_load_vag((u_char *)ASSET_CRUMBLE, &sndCrumble);
    sound_load_vag((u_char *)ASSET_POWERUP, &sndOneUp);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    seq_load_bank(SONG(ASSET_BAND), &band);   /* die Samples der Instrumente in den Soundspeicher */
}

static void tables_init(void)
{
    static const u_char solid[] = { T_COBBLE_TOP, T_COBBLE, T_EARTH, T_BRICK_TOP, T_BRICK, T_STONE_TOP,
        T_STONE, T_ROOF_TOP, T_ROOF, T_CHIMNEY_TOP, T_CHIMNEY, T_CRATE, T_SPIKES, T_DORMER, T_MOSS };
    int i;
    for (i = 0; i < (int)sizeof solid; i++) tileFlags[solid[i]] = TF_SOLID;
    tileFlags[T_SPIKES] |= TF_SPIKE;
    tileFlags[T_PLANK] = TF_ONEWAY;
    tileFlags[T_TOWER_BEAM] = TF_ONEWAY;
    tileFlags[T_BALCONY] = TF_ONEWAY;
    tileFlags[T_WATER_TOP] = tileFlags[T_WATER_TOP2] = tileFlags[T_WATER] = TF_WATER;
    for (i = 0; i < CHAR_TILES; i++) charTile[(u_char)charTiles[i].ch] = charTiles[i].tile;
}

/* ein Logik-Schritt (1/60 s) */
static void step(void)
{
    frame++;
    stateT++;
    fade += fadeSpeed;
    if (fade < 0) { fade = 0; fadeSpeed = 0; }
    if (fade > 255) { fade = 255; fadeSpeed = 0; }

    switch (state) {
    case ST_INTRO:
        if (stateT > 100 || (stateT > 20 && pad_pressed(0, PADRdown | PADstart))) {
            state = ST_PLAY;
            stateT = 0;
            fadeSpeed = -16;
            jumpEdge = 0;                       /* X vom Wegdruecken nicht als Sprung werten */
        }
        break;
    case ST_PLAY:
        ents_update();
        camera_update(0);
        if (mira.state == MS_DIE && mira.timer > (mira.how ? 50 : 90)) {
            if (fade < 255) {
                fadeSpeed = 16;                 /* abblenden ... */
            } else if (lives > 0) {             /* ... dann am Kontrollpunkt weiter */
                lives--;
                respawn();
            } else {
                state = ST_OVER;
                stateT = 0;
                curSong = SONG(ASSET_VORBEI);
                seq_volume(0x3fff);
                seq_play(curSong, &band, 0);
            }
        }
        break;
    case ST_CLEAR:
        ents_update();
        camera_update(0);
        break;
    default:
        break;
    }
}

int main(void)
{
    int i, steps, choice, ev;

    gfx_init(0);                         /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(0, 0, 0);
    pad_init();
    sound_init();
    tables_init();
    load_assets();
    sText = gfx_text_open(72, 84, 184, 8);
    menu_init(&titleMenu, "", titleItems, 3, 96, 116, 128);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 88, 80, 144);
    level_load(0);                       /* Hintergrund fuer das Titelbild */
    fade = 0;
    song(SONG(ASSET_TITEL), 1);

    while (1) {
        pad_update();
        jumpEdge = pad_pressed(0, PADRdown);
        steps = gfx_frame_vblanks();
        if (steps > 3) steps = 3;
        seq_update();
        ev = seq_events();
        if (ev & SEQ_EV_BEAT) beatGlow = ev & SEQ_EV_BAR ? 40 : 24;
        if ((ev & SEQ_EV_MARK) && curSong == SONG(ASSET_UHRTURM) && seq_mark() == ASSET_UHRTURM_MARK_GLOCKE) bellGlow = 90;
        beatGlow = beatGlow > steps * 3 ? beatGlow - steps * 3 : 0;
        bellGlow = bellGlow > steps ? bellGlow - steps : 0;
        chime_update(steps);

        switch (state) {
        case ST_TITLE:
            frame += steps;
            choice = menu_update(&titleMenu);
            if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == 1) new_game(startLevel);
            if (choice == 2) state = ST_HELP;
            if (state == ST_TITLE) {
                menu_draw(&titleMenu);
                title_draw(1, 1);
            }
            break;

        case ST_HELP:
            frame += steps;
            if (pad_pressed(0, PADRdown | PADRright | PADstart)) {
                sfx(&sndSelect);
                state = ST_TITLE;
            }
            help_draw();
            title_draw(0, 2);
            break;

        case ST_INTRO:
            for (i = 0; i < steps; i++) step();
            if (state == ST_INTRO) intro_draw();
            world_draw(1);
            fade_draw(fade);
            break;

        case ST_PLAY:
            for (i = 0; i < steps && state == ST_PLAY; i++) step();
            if (state == ST_PLAY && pad_pressed(0, PADstart) && mira.state == MS_PLAY) {
                sfx(&sndSelect);
                pauseMenu.cursor = 0;
                music_pause(1);
                state = ST_PAUSE;
            }
            world_draw(1);
            fade_draw(fade);
            break;

        case ST_PAUSE:
            choice = menu_update(&pauseMenu);
            if (pauseMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == MENU_BACK) {
                music_pause(0);
                state = ST_PLAY;
            } else if (choice == 1) {
                music_pause(0);
                curSong = 0;                    /* den Song von vorn */
                level_start(level);
            } else if (choice == 2) {
                music_pause(0);
                level_load(0);
                song(SONG(ASSET_TITEL), 1);
                state = ST_TITLE;
            }
            if (state == ST_PAUSE) menu_draw(&pauseMenu);
            world_draw(1);
            if (state == ST_PAUSE) dim(1);
            else fade_draw(fade);
            break;

        case ST_CLEAR:
            for (i = 0; i < steps; i++) step();
            if (stateT > 90 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                if (level + 1 < LEVELS) level_start(level + 1);
                else {
                    state = ST_END;
                    stateT = 0;
                    song(SONG(ASSET_ENDE), 1);
                }
            }
            if (state == ST_CLEAR) clear_draw();
            world_draw(1);
            fade_draw(fade);
            break;

        case ST_OVER:
            frame += steps;
            stateT += steps;
            FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n\n");
            center("SPIEL VORBEI");
            FntPrint(gfx_text_debug(), "\n\n");
            if (stateT > 60) center("X = ZUM TITEL");
            if (stateT > 60 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                song(SONG(ASSET_TITEL), 1);
                level_load(0);
                fade = 0;
                state = ST_TITLE;
            }
            world_draw(0);
            dim(2);
            break;

        case ST_END:
            frame += steps;
            stateT += steps;
            for (i = 0; i < steps; i++) parts_update();
            if ((frame & 15) == 0) burst(40 + rnd(240), 30 + rnd(60), 8, 20, 255, 200 + rnd(56), 80 + rnd(120));
            end_draw();
            parts_draw(0, 0, 1);
            title_draw(0, 2);
            if (stateT > 90 && pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                level_load(0);
                song(SONG(ASSET_TITEL), 1);
                fade = 0;
                state = ST_TITLE;
            }
            break;
        }

        gfx_frame_end();
    }
    return 0;
}
