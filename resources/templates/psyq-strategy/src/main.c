/*
 * ZINNFELD - Rundenstrategie mit 3D-Figuren - Vorlage der PS1 IDE
 *
 * Blau gegen Rot auf einem Spielbrett: bemalte Figuren auf einem Tisch, Gelaende mit Hoehen-
 * stufen, Waeldern, Doerfern, Fluessen und Bruecken. Drei Schlachten als Text-Karten.
 *
 * Steuerung:  Steuerkreuz = Cursor, X = waehlen/bestaetigen, Kreis = zurueck,
 *             Dreieck = naechste bereite Einheit, Viereck = Gefahrenzone ein/aus,
 *             L1/R1 = Kamera um 90 Grad drehen, L2/R2 = Zoom, START = Menue
 *
 * Was hier gezeigt wird:
 *   - das Spielbrett als Mesh, das zur Laufzeit aus der Text-Karte entsteht (mesh_init,
 *     mesh_quad): Oberseiten und Seitenwaende dort, wo die Hoehe springt. Zugweite, Angriffs-
 *     felder, Weg und Cursor faerben einfach die Oberseiten ein (PsmFace.col)
 *   - Figuren als OBJ-Modelle in zwei Farben, Baeume, Haeuser und Felsen als Deko-Meshes
 *   - Zugweite mit Dijkstra (Gelaendekosten, bergauf teurer, Klippen unpassierbar),
 *     Weg zurueckverfolgen, Figur huepft Feld fuer Feld
 *   - Kampf: Schaden aus Angriff, Verteidigung, Gelaende, Hoehe und Waffenvorteil,
 *     Gegenschlag, Vorschau vor dem Angriff; Fernkampf mit Flugbahn
 *   - Gegner-KI: bewertet jedes erreichbare Feld und jedes Ziel, Wachen warten
 *   - Kamera dreht in 90-Grad-Schritten, das Steuerkreuz folgt der Blickrichtung
 *   - Menues (menu.h), Fortschritt auf der Memory Card, Musik als XA, Sounds als VAG
 *
 * Einheiten: ein Feld ist 128 breit, eine Hoehenstufe 40. y zeigt nach UNTEN (oben ist
 * negativ). Winkel: 4096 = 360 Grad, 0 = Blick nach +z (auf der Karte nach oben).
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/hud.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"

#define iabs(a) ((a) < 0 ? -(a) : (a))

/* ================================================================== Regeln */

#define MAP_W     12
#define MAP_H     12
#define TILE      128          /* Kantenlaenge eines Feldes              */
#define STEP      40           /* Hoehe einer Gelaendestufe              */
#define BOTTOM    150          /* Unterkante des Spielbretts             */
#define MAX_UNITS 20

enum { T_GRASS, T_ROAD, T_FOREST, T_WATER, T_BRIDGE, T_VILLAGE, T_ROCK, T_COUNT };
enum { MC_FOOT, MC_HORSE, MC_WHEELS };                 /* Bewegungsarten */
enum { K_FOOT, K_SHOOT, K_RIDER, K_CANNON, K_GENERAL, K_COUNT };
enum { BLUE, RED };

typedef struct {
    const char *name;
    char        def;            /* Verteidigungsbonus                        */
    char        cost[3];        /* Zugkosten je Bewegungsart, 0 = gesperrt    */
    u_char      r, g, b;        /* Farbe der Oberseite                       */
} Terrain;

static const Terrain terrain[T_COUNT] = {
    { "WIESE",   0, {1, 1, 1},  98, 158,  66 },
    { "WEG",     0, {1, 1, 1}, 190, 160, 108 },
    { "WALD",    1, {2, 3, 3},  62, 116,  50 },
    { "WASSER",  0, {0, 0, 0},  50, 104, 184 },
    { "BRUECKE", 0, {1, 1, 1}, 156, 108,  62 },
    { "DORF",    2, {1, 1, 1}, 172, 156, 122 },
    { "FELS",    0, {0, 0, 0}, 130, 126, 118 },
};

typedef struct {
    const char *name;
    char        hp, atk, def, move, rmin, rmax, mc;
    const char *note;
} Kind;

static const Kind kinds[K_COUNT] = {
    { "FUSSVOLK",  10, 5, 2, 4, 1, 1, MC_FOOT,   "STARK GEGEN REITER" },
    { "SCHUETZEN",  8, 4, 0, 4, 2, 3, MC_FOOT,   "SCHIESST UEBER 2-3 FELDER" },
    { "REITER",    10, 6, 1, 6, 1, 1, MC_HORSE,  "STARK GEGEN FERNKAMPF" },
    { "KANONE",     8, 7, 0, 3, 2, 4, MC_WHEELS, "ZIEHEN ODER SCHIESSEN" },
    { "FELDHERR",  14, 5, 3, 5, 1, 1, MC_FOOT,   "FAELLT ER, IST ES VORBEI" },
};

/* Waffenvorteil: bonus[Angreifer][Verteidiger] */
static const char bonus[K_COUNT][K_COUNT] = {
    /*           FUSS SCHU REIT KANO FELD */
    /* FUSS */ {  0,   0,   3,   0,   0 },
    /* SCHU */ {  1,   0,   0,   0,   0 },
    /* REIT */ {  0,   3,   0,   3,   0 },
    /* KANO */ {  0,   0,   0,   1,   0 },
    /* FELD */ {  0,   0,   1,   0,   0 },
};

static const char *teamName[2] = { "BLAU", "ROT" };

/* ================================================================== Karten */
/* Gelaende: . Wiese  : Weg  w Wald  ~ Wasser  = Bruecke  h Dorf  ^ Fels
   Hoehe: Ziffer je Feld (0..3). Nachbarn mit mehr als einer Stufe Unterschied
   sind durch eine Klippe getrennt. */

typedef struct { char team, kind, x, y, guard; } Start;

typedef struct {
    const char  *name;
    const char  *goal[3];       /* Text fuer die Lagebesprechung */
    const char  *ground[MAP_H];
    const char  *height[MAP_H];
    const Start *units;
    int          count;
} MapDef;

static const Start units1[] = {
    { BLUE, K_GENERAL, 5, 11, 0 }, { BLUE, K_FOOT, 4, 8, 0 }, { BLUE, K_FOOT, 7, 8, 0 },
    { BLUE, K_SHOOT, 6, 10, 0 },   { BLUE, K_RIDER, 2, 10, 0 },
    { RED, K_FOOT, 4, 3, 0 },      { RED, K_FOOT, 7, 4, 0 },     { RED, K_FOOT, 2, 1, 0 },
    { RED, K_SHOOT, 9, 1, 1 },     { RED, K_RIDER, 6, 0, 0 },
};
static const Start units2[] = {
    { BLUE, K_GENERAL, 5, 11, 0 }, { BLUE, K_FOOT, 3, 9, 0 },    { BLUE, K_FOOT, 7, 9, 0 },
    { BLUE, K_SHOOT, 5, 10, 0 },   { BLUE, K_RIDER, 1, 10, 0 },  { BLUE, K_RIDER, 10, 9, 0 },
    { RED, K_GENERAL, 4, 1, 1 },   { RED, K_CANNON, 5, 2, 1 },   { RED, K_FOOT, 3, 3, 1 },
    { RED, K_FOOT, 6, 3, 0 },      { RED, K_SHOOT, 8, 1, 0 },    { RED, K_RIDER, 9, 4, 0 },
    { RED, K_RIDER, 1, 5, 0 },
};
static const Start units3[] = {
    { BLUE, K_GENERAL, 5, 11, 0 }, { BLUE, K_FOOT, 3, 10, 0 },   { BLUE, K_FOOT, 7, 10, 0 },
    { BLUE, K_SHOOT, 4, 11, 0 },   { BLUE, K_SHOOT, 6, 11, 0 },  { BLUE, K_RIDER, 1, 10, 0 },
    { BLUE, K_RIDER, 10, 10, 0 },  { BLUE, K_CANNON, 8, 11, 0 },
    { RED, K_GENERAL, 5, 2, 1 },   { RED, K_CANNON, 2, 3, 1 },   { RED, K_CANNON, 9, 3, 1 },
    { RED, K_FOOT, 4, 4, 1 },      { RED, K_FOOT, 6, 4, 1 },     { RED, K_SHOOT, 3, 2, 1 },
    { RED, K_SHOOT, 7, 2, 1 },     { RED, K_RIDER, 2, 5, 0 },    { RED, K_RIDER, 8, 5, 0 },
    { RED, K_FOOT, 5, 7, 0 },
};

static const MapDef maps[] = {
    { "AM MUEHLBACH",
      { "ROT HAT DEN BACH UEBERQUERT.", "SCHLAGE ALLE ROTEN FIGUREN.", "TIPP: SCHUETZEN AUF DEN HUEGEL." },
      { "ww...:..h.ww",
        "w....:.....w",
        "..ww.:..ww..",
        ".www.:...w..",
        ".....:......",
        "~~~~~=~~~=~~",
        ".....:......",
        "..w..:..ww..",
        ".www.:..w...",
        "..w..:......",
        "h....:...ww.",
        "ww...:....ww" },
      { "000000000000",
        "000000001110",
        "000000001110",
        "000000000110",
        "000000000000",
        "000000000000",
        "000000000000",
        "000000000000",
        "011000000000",
        "011000000000",
        "000000000000",
        "000000000000" },
      units1, sizeof units1 / sizeof units1[0] },
    { "RABENHOEHEN",
      { "DER ROTE FELDHERR WACHT OBEN", "AUF DEN HOEHEN. BESIEGE IHN,", "DANN WEICHT SEIN HEER." },
      { "..ww....ww..",
        ".www..^...w.",
        "..w.......ww",
        "....h.....w.",
        ".^.....ww...",
        "......www...",
        "..ww........",
        ".www...^....",
        "......:::...",
        "..h..:...w..",
        ".....:..www.",
        "ww...:...w.." },
      { "012222110000",
        "012222111000",
        "011222111000",
        "001111110000",
        "000111000000",
        "000000000000",
        "000000000110",
        "000000001110",
        "000000001110",
        "000000000000",
        "000000000000",
        "000000000000" },
      units2, sizeof units2 / sizeof units2[0] },
    { "FESTE GRAUWALL",
      { "HINTER DEN FELSMAUERN SITZT", "DER ROTE FELDHERR MIT ZWEI", "KANONEN. NIMM DIE FESTE!" },
      { "ww..h:..h.ww",
        "w^^^^:^^^^^w",
        ".^h..:...h^.",
        ".^...:....^.",
        ".^^^.:.^^^^.",
        ".....:......",
        "~~~~~=~~~=~~",
        ".....:......",
        "..ww.:..ww..",
        ".www.:..www.",
        "..w..:...w..",
        "w....:.....w" },
      { "000000000000",
        "022221222220",
        "021111111120",
        "021111111120",
        "022211122220",
        "000000000000",
        "000000000000",
        "000000000000",
        "000000000000",
        "000000000000",
        "000000000000",
        "000000000000" },
      units3, sizeof units3 / sizeof units3[0] },
};
#define MAP_COUNT ((int)(sizeof maps / sizeof maps[0]))

/* ================================================================== Spielzustand */

typedef struct {
    char  kind, team, hp, x, y;
    char  alive, done, moved, guard;
    short face;                 /* Blickrichtung                          */
    long  wx, wy, wz;           /* gezeichnete Position                   */
    short fall;                 /* Umfallen: 0..1024 (1024 = liegt)       */
    short sink;                 /* danach im Brett versinken              */
    short shake;                /* Treffer: kurz wackeln                  */
    short lunge;                /* Angriff: nach vorne stossen            */
} Unit;

static Unit units[MAX_UNITS];
static int  nunits;
static signed char occ[MAP_H][MAP_W];      /* Einheit auf dem Feld, -1 = frei */
static u_char      ground[MAP_H][MAP_W];   /* T_...                           */
static signed char level[MAP_H][MAP_W];    /* Hoehenstufe                     */
static int  mapIndex;
static int  hasGeneral[2];

/* Markierungen auf den Feldern (Farbe der Oberseite) */
#define M_MOVE   1
#define M_ATTACK 2
#define M_DANGER 4
#define M_PATH   8
#define M_TARGET 16
static u_char mark[MAP_H][MAP_W];

enum { S_TITLE, S_HELP, S_BRIEF, S_BANNER, S_CURSOR, S_MOVE, S_WALK, S_ACTION, S_TARGET,
       S_FIGHT, S_PAUSE, S_ENEMY, S_END };
static int state, stateTime, frame;
static int phase, round, lostUnits;
static int curX, curY;
static int sel = -1, inspect = -1;          /* gewaehlte / angesehene Einheit */
static int selOldX, selOldY, selOldFace;
static int showDanger;
static int targets[8], ntargets, targetIdx;
static int actItem[2], nact, actCursor;     /* 0 = ANGREIFEN, 1 = WARTEN */
static int result;                          /* 1 = Sieg, 2 = Niederlage */
static int helpPage;
static int tempo;                           /* 0 = normal, 1 = schnell */

/* Spielstand: wie viele Schlachten gewonnen, beste Rundenzahl je Schlacht */
typedef struct { u_char version, won, best[3], pad[3]; } SaveData;
static SaveData save;
static int cardState;
static const CardSave saveFile = { "BESLES-99999ZINNFELD", "ZINNFELD", (u_long *)ASSET_ICON };

/* ================================================================== Assets */

static Mesh meshUnit[K_COUNT][2];
static Mesh meshFir, meshTree, meshHouse, meshRock, meshBridge, meshPointer;
static GfxTexture logoTex, puffTex, digitTex;
static SoundSample sndStep, sndHit, sndShot, sndBoom, sndFall, sndMove, sndSelect, sndBack,
                   sndDeny, sndWin, sndLose, sndDrum;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackBattle = XATRACK_SCHLACHT;
static int musicOn = -1;

static int txtInfo, txtAct, txtBanner, txtStatus, txtDbg;

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

static void music(int which)
{
    if (musicOn == which) return;
    music_stop();
    music_play(which ? &trackBattle : &trackTitle, 1);
    musicOn = which;
}

/* Zeiten: bei TEMPO SCHNELL kuerzer */
static int T(int frames) { return tempo ? (frames * 3) / 5 : frames; }

/* ================================================================== Brett */

static long tile_wx(int x) { return (long)(x - MAP_W / 2) * TILE + TILE / 2; }
static long tile_wz(int y) { return (long)(MAP_H / 2 - y) * TILE - TILE / 2; }
static int  tile_y(int x, int y) { return -level[y][x] * STEP + (ground[y][x] == T_WATER ? 26 : 0); }
static int  inside(int x, int y) { return x >= 0 && y >= 0 && x < MAP_W && y < MAP_H; }

static const signed char DX[4] = { 0, 1, 0, -1 };     /* Norden (+z), Osten, Sueden, Westen */
static const signed char DY[4] = { -1, 0, 1, 0 };

#define BV_MAX (MAP_W * MAP_H * 4 + (MAP_W + MAP_H) * 4)
#define BF_MAX (MAP_W * MAP_H * 4)
static SVECTOR boardVerts[BV_MAX];
static PsmFace boardFaces[BF_MAX];
static Mesh    board;
static short   topFace[MAP_H][MAP_W];
static u_char  topCol[MAP_H][MAP_W][3];

typedef struct { const Mesh *mesh; VECTOR pos; short rot; } Deco;
static Deco decos[96];
static int  ndecos;

static void vert(int i, long x, long y, long z)
{
    boardVerts[i].vx = (short)x;
    boardVerts[i].vy = (short)y;
    boardVerts[i].vz = (short)z;
    boardVerts[i].pad = 0;
}

static void shade(const u_char *c, int k, u_char *r, u_char *g, u_char *b)
{
    *r = (u_char)((c[0] * k) >> 8);
    *g = (u_char)((c[1] * k) >> 8);
    *b = (u_char)((c[2] * k) >> 8);
}

/* Farbe einer Seitenwand: Erde, Holz an der Brettkante, Stein am Fels, Bretter an der Bruecke */
static void side_color(int t, int edge, u_char *c)
{
    static const u_char earth[3] = { 136, 98, 62 }, wood[3] = { 132, 86, 50 },
                        stone[3] = { 118, 114, 108 }, plank[3] = { 120, 80, 44 };
    const u_char *s = edge ? wood : t == T_ROCK ? stone : t == T_BRIDGE ? plank : earth;
    c[0] = s[0]; c[1] = s[1]; c[2] = s[2];
}

static void deco_add(const Mesh *m, long x, long y, long z, int rot)
{
    if (ndecos >= (int)(sizeof decos / sizeof decos[0])) return;
    decos[ndecos].mesh = m;
    decos[ndecos].pos.vx = x;
    decos[ndecos].pos.vy = y;
    decos[ndecos].pos.vz = z;
    decos[ndecos].rot = (short)rot;
    ndecos++;
}

static void board_build(void)
{
    /* Licht von vorne rechts: jede Seite der Waende bekommt eine feste Helligkeit */
    static const short sideLight[4] = { 140, 175, 210, 190 };   /* Wand zeigt nach N, O, S, W */
    int x, y, d, nv = 0, nf = 0;

    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            long x0 = tile_wx(x) - TILE / 2, x1 = x0 + TILE;
            long z0 = tile_wz(y) - TILE / 2, z1 = z0 + TILE;
            int  h = tile_y(x, y), t = ground[y][x], k;
            /* Ecken: 0 hinten links, 1 hinten rechts, 2 vorne links, 3 vorne rechts
               (von oben gesehen, "hinten" = +z) */
            vert(nv + 0, x0, h, z1);
            vert(nv + 1, x1, h, z1);
            vert(nv + 2, x0, h, z0);
            vert(nv + 3, x1, h, z0);
            nv += 4;
            /* Grundfarbe: hoeher = heller, dazu ein leichtes Schachbrett */
            k = 256 + level[y][x] * 18 - ((x + y) & 1) * 14;
            topCol[y][x][0] = (u_char)(terrain[t].r * k >> 8 > 255 ? 255 : terrain[t].r * k >> 8);
            topCol[y][x][1] = (u_char)(terrain[t].g * k >> 8 > 255 ? 255 : terrain[t].g * k >> 8);
            topCol[y][x][2] = (u_char)(terrain[t].b * k >> 8 > 255 ? 255 : terrain[t].b * k >> 8);
        }
    }
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            int a = (y * MAP_W + x) * 4;
            mesh_quad(&boardFaces[nf], a, a + 1, a + 2, a + 3, topCol[y][x][0], topCol[y][x][1], topCol[y][x][2]);
            topFace[y][x] = (short)nf++;
        }
    }
    /* Seitenwaende: vom hoeheren Feld hinunter zum Nachbarn (dessen Ecken liegen genau
       darunter) oder an der Brettkante bis zur Unterkante */
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            int a = (y * MAP_W + x) * 4, h = tile_y(x, y);
            for (d = 0; d < 4; d++) {
                int nx = x + DX[d], ny = y + DY[d], t0, t1, t2, t3, edge = !inside(nx, ny);
                u_char c[3], r, g, bl;
                if (!edge && tile_y(nx, ny) <= h) continue;        /* Nachbar gleich hoch oder hoeher */
                /* obere Kante (von aussen gesehen links, rechts) und die Ecken des Nachbarn
                   genau darunter, siehe mesh_quad in r3d.h */
                switch (d) {
                case 0:  t0 = a + 1; t1 = a + 0; t2 = 3; t3 = 2; break;   /* Wand nach Norden (+z) */
                case 1:  t0 = a + 3; t1 = a + 1; t2 = 2; t3 = 0; break;   /* nach Osten (+x)       */
                case 2:  t0 = a + 2; t1 = a + 3; t2 = 0; t3 = 1; break;   /* nach Sueden (-z)      */
                default: t0 = a + 0; t1 = a + 2; t2 = 1; t3 = 3; break;   /* nach Westen (-x)      */
                }
                if (edge) {                                         /* Brettkante: neue Ecken unten */
                    if (nv + 2 > BV_MAX) continue;
                    vert(nv, boardVerts[t0].vx, BOTTOM, boardVerts[t0].vz);
                    vert(nv + 1, boardVerts[t1].vx, BOTTOM, boardVerts[t1].vz);
                    t2 = nv; t3 = nv + 1;
                    nv += 2;
                } else {
                    t2 += (ny * MAP_W + nx) * 4;
                    t3 += (ny * MAP_W + nx) * 4;
                }
                if (nf >= BF_MAX) continue;
                side_color(ground[y][x], edge, c);
                shade(c, sideLight[d], &r, &g, &bl);
                mesh_quad(&boardFaces[nf++], t0, t1, t2, t3, r, g, bl);
            }
        }
    }
    mesh_init(&board, boardVerts, nv, boardFaces, nf);
    /* Nach dem hintersten Eckpunkt sortieren: so liegt ein Feld immer hinter der Figur,
       die darauf steht (siehe r3d.h: R3D_SORT_FAR) */
    mesh_set_sort(&board, R3D_SORT_FAR, 24);

    /* Deko: je Waldfeld zwei Baeume an gegenueberliegenden Ecken, Haeuser im Dorf,
       Felsbrocken, Gelaender auf Bruecken */
    ndecos = 0;
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            long cx = tile_wx(x), cz = tile_wz(y), h = tile_y(x, y);
            int hash = (x * 73 + y * 151 + mapIndex * 29) & 255, s = (hash & 1) ? 1 : -1;
            switch (ground[y][x]) {
            case T_FOREST:
                deco_add((hash & 2) ? &meshFir : &meshTree, cx - 40, h, cz + 40 * s, hash * 16);
                deco_add((hash & 4) ? &meshFir : &meshTree, cx + 40, h, cz - 40 * s, hash * 9);
                break;
            case T_VILLAGE:
                deco_add(&meshHouse, cx - 40 * s, h, cz + 40, (hash & 1) ? 1024 : 0);
                deco_add(&meshHouse, cx + 40 * s, h, cz - 40, (hash & 2) ? 3072 : 2048);
                break;
            case T_ROCK:
                deco_add(&meshRock, cx, h, cz, hash * 16);
                break;
            case T_BRIDGE: {
                int along = inside(x - 1, y) && ground[y][x - 1] == T_WATER;   /* Wasser links: Bruecke laeuft nach N/S */
                deco_add(&meshBridge, cx, h, cz, along ? 0 : 1024);
                break;
            }
            }
        }
    }
}

/* Oberseiten einfaerben: Grundfarbe + Markierungen + Cursor (jedes Bild neu) */
static void mixc(int *c, int r, int g, int b, int k)
{
    c[0] += ((r - c[0]) * k) >> 8;
    c[1] += ((g - c[1]) * k) >> 8;
    c[2] += ((b - c[2]) * k) >> 8;
}

static void board_colors(void)
{
    int x, y, pulse = 40 + ((isin(frame * 70) * 40) >> 12);
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            PsmFace *f = &boardFaces[topFace[y][x]];
            int c[3], m = mark[y][x], u = occ[y][x];
            c[0] = topCol[y][x][0]; c[1] = topCol[y][x][1]; c[2] = topCol[y][x][2];
            if (ground[y][x] == T_WATER) {
                int w = (isin(frame * 48 + x * 700 + y * 1100) * 14) >> 12;
                c[0] += w; c[1] += w; c[2] += w;
            }
            if (m & M_DANGER) mixc(c, 255, 100, 40, 150);
            if (m & M_MOVE)   mixc(c, 70, 150, 255, 120);
            if (m & M_ATTACK) mixc(c, 255, 60, 50, 110);
            if (m & M_PATH)   mixc(c, 210, 235, 255, 150);
            if (m & M_TARGET) mixc(c, 255, 60, 40, 120 + pulse);
            /* bereite Figuren der Spielers: sanft pulsierend in Teamfarbe */
            if (u >= 0 && phase == BLUE && state >= S_CURSOR && state <= S_PAUSE && units[u].team == BLUE &&
                !units[u].done && units[u].alive && u != sel)
                mixc(c, 120, 170, 255, pulse);
            if (x == curX && y == curY && state >= S_CURSOR && state <= S_TARGET)
                mixc(c, 255, 240, 170, 120 + pulse);
            f->col[0].r = (u_char)(c[0] < 0 ? 0 : c[0] > 255 ? 255 : c[0]);
            f->col[0].g = (u_char)(c[1] < 0 ? 0 : c[1] > 255 ? 255 : c[1]);
            f->col[0].b = (u_char)(c[2] < 0 ? 0 : c[2] > 255 ? 255 : c[2]);
        }
    }
}

/* ================================================================== Wege */

static u_char      dist[MAP_H][MAP_W];      /* Zugkosten bis hierher, 255 = nicht erreichbar */
static signed char via[MAP_H][MAP_W];       /* Richtung, aus der das Feld erreicht wurde     */
static u_char      moveDist[MAP_H][MAP_W];  /* Kopie fuer die gewaehlte Einheit              */
static signed char moveVia[MAP_H][MAP_W];

/* Kosten fuer einen Schritt von (x0,y0) nach (x1,y1), 0 = nicht moeglich */
static int step_cost(int mc, int x0, int y0, int x1, int y1)
{
    int c = terrain[ground[y1][x1]].cost[mc], dl = level[y1][x1] - level[y0][x0];
    if (!c || dl > 1 || dl < -1) return 0;
    if (dl == 1) c += (mc == MC_WHEELS) ? 2 : 1;     /* bergauf */
    return c;
}

/* Dijkstra auf dem kleinen Raster: dist/via vorher setzen (Startfelder = 0).
   Felder mit Einheiten von blockTeam sind gesperrt (-1 = keine). */
static void flood(int mc, int limit, int blockTeam)
{
    static u_char seen[MAP_H][MAP_W];
    int x, y, d;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) seen[y][x] = 0;
    while (1) {
        int best = 255, bx = 0, by = 0;
        for (y = 0; y < MAP_H; y++)
            for (x = 0; x < MAP_W; x++)
                if (!seen[y][x] && dist[y][x] < best) { best = dist[y][x]; bx = x; by = y; }
        if (best == 255) break;
        seen[by][bx] = 1;
        for (d = 0; d < 4; d++) {
            int nx = bx + DX[d], ny = by + DY[d], c, nd;
            if (!inside(nx, ny) || seen[ny][nx]) continue;
            if (blockTeam >= 0 && occ[ny][nx] >= 0 && units[occ[ny][nx]].team == blockTeam) continue;
            c = step_cost(mc, bx, by, nx, ny);
            if (!c) continue;
            nd = best + c;
            if (nd > limit || nd >= dist[ny][nx]) continue;
            dist[ny][nx] = (u_char)nd;
            via[ny][nx] = (signed char)d;
        }
    }
}

static void flood_clear(void)
{
    int x, y;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) { dist[y][x] = 255; via[y][x] = -1; }
}

/* Zugweite einer Einheit -> moveDist/moveVia (gegnerische Figuren versperren den Weg) */
static void reach(int ui)
{
    Unit *u = &units[ui];
    int x, y;
    flood_clear();
    dist[(int)u->y][(int)u->x] = 0;
    flood(kinds[(int)u->kind].mc, kinds[(int)u->kind].move, !u->team);
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) { moveDist[y][x] = dist[y][x]; moveVia[y][x] = via[y][x]; }
}

/* Darf die Einheit auf diesem Feld stehen bleiben? (erreichbar und frei) */
static int can_stop(int ui, int x, int y)
{
    return moveDist[y][x] != 255 && (occ[y][x] < 0 || occ[y][x] == ui);
}

static signed char pathX[40], pathY[40];
static int pathLen, pathPos, pathT, mover = -1;

static void path_build(int tx, int ty)
{
    int x = tx, y = ty, n = 0, i;
    signed char rx[40], ry[40];
    while (n < 40) {
        int d = moveVia[y][x];
        rx[n] = (signed char)x; ry[n] = (signed char)y; n++;
        if (d < 0) break;
        x -= DX[d]; y -= DY[d];
    }
    for (i = 0; i < n; i++) { pathX[i] = rx[n - 1 - i]; pathY[i] = ry[n - 1 - i]; }
    pathLen = n;
}

/* ================================================================== Kampfregeln */

static int in_range(const Unit *a, int ax, int ay, int tx, int ty)
{
    int d = iabs(tx - ax) + iabs(ty - ay), r = kinds[(int)a->kind].rmax;
    if (r > 1 && level[ay][ax] > level[ty][tx]) r++;        /* Fernkampf von oben: weiter */
    return d >= kinds[(int)a->kind].rmin && d <= r;
}

/* Schaden von a (auf ax,ay) gegen d (auf dx,dy) */
static int damage(const Unit *a, int ax, int ay, const Unit *d, int dx, int dy)
{
    int v = kinds[(int)a->kind].atk + bonus[(int)a->kind][(int)d->kind]
          - kinds[(int)d->kind].def - terrain[ground[dy][dx]].def;
    int dl = level[ay][ax] - level[dy][dx];
    if (dl > 0) v++;                                        /* von oben schlaegt es sich leichter */
    if (dl < 0) v--;
    return v < 1 ? 1 : v;
}

/* Gegenschlag: d ueberlebt und a steht in seiner Reichweite */
static int counter_damage(const Unit *a, int ax, int ay, const Unit *d)
{
    if (damage(a, ax, ay, d, d->x, d->y) >= d->hp) return 0;
    if (!in_range(d, d->x, d->y, ax, ay)) return 0;
    return damage(d, d->x, d->y, a, ax, ay);
}

/* Ziele von (x,y) aus; eine Kanone schiesst nur, wenn sie nicht gezogen ist */
static int find_targets(int ui, int x, int y, int *out)
{
    Unit *u = &units[ui];
    int i, n = 0;
    if (u->kind == K_CANNON && u->moved) return 0;
    for (i = 0; i < nunits && n < 8; i++)
        if (units[i].alive && units[i].team != u->team && in_range(u, x, y, units[i].x, units[i].y))
            out[n++] = i;
    return n;
}

/* Felder markieren: Zugweite + von dort erreichbare Angriffsfelder */
static void mark_clear(int bits)
{
    int x, y;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) mark[y][x] &= (u_char)~bits;
}

static void mark_attack_from(const Unit *u, int x, int y, int bit, int skip)
{
    int tx, ty;
    for (ty = 0; ty < MAP_H; ty++)
        for (tx = 0; tx < MAP_W; tx++)
            if (!(mark[ty][tx] & skip) && in_range(u, x, y, tx, ty)) mark[ty][tx] |= (u_char)bit;
}

static void mark_range(int ui, int moveBit, int attackBit)
{
    Unit *u = &units[ui];
    int x, y;
    reach(ui);
    for (y = 0; y < MAP_H; y++)
        for (x = 0; x < MAP_W; x++)
            if (can_stop(ui, x, y)) mark[y][x] |= (u_char)moveBit;
    if (u->kind == K_CANNON) { mark_attack_from(u, u->x, u->y, attackBit, moveBit); return; }
    for (y = 0; y < MAP_H; y++)
        for (x = 0; x < MAP_W; x++)
            if (can_stop(ui, x, y)) mark_attack_from(u, x, y, attackBit, moveBit);
}

/* Gefahrenzone: alles, was Rot im naechsten Zug angreifen koennte */
static void danger_update(void)
{
    int i;
    mark_clear(M_DANGER);
    if (!showDanger && inspect < 0) return;
    for (i = 0; i < nunits; i++) {
        if (!units[i].alive || units[i].team != RED) continue;
        if (inspect >= 0 && i != inspect) continue;
        mark_range(i, M_DANGER, M_DANGER);
    }
    if (sel >= 0) reach(sel);      /* moveDist/moveVia wieder fuer die gewaehlte Einheit */
}

/* ================================================================== Effekte */

typedef struct { long x, y, z; short vx, vy, vz, life, max, size; u_char r, g, b; } Puff;
static Puff puffs[24];

typedef struct { long x, y, z; int value, t, heal; } Popup;
static Popup pops[4];

static void puff_add(long x, long y, long z, int vx, int vy, int vz, int life, int size, int r, int g, int b)
{
    int i, best = 0;
    for (i = 0; i < 24; i++) if (puffs[i].life < puffs[best].life) best = i;
    puffs[best].x = x << 4; puffs[best].y = y << 4; puffs[best].z = z << 4;
    puffs[best].vx = (short)vx; puffs[best].vy = (short)vy; puffs[best].vz = (short)vz;
    puffs[best].life = puffs[best].max = (short)life;
    puffs[best].size = (short)size;
    puffs[best].r = (u_char)r; puffs[best].g = (u_char)g; puffs[best].b = (u_char)b;
}

static void dust(long x, long y, long z, int n, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++) {
        int a = (frame * 37 + i * (4096 / n)) & 4095;
        puff_add(x, y - 6, z, (isin(a) * 18) >> 12, -6 - (i & 3) * 3, (icos(a) * 18) >> 12, 22 + (i & 3) * 4, 26 + (i & 1) * 10, r, g, b);
    }
}

static void popup(const Unit *u, int value, int heal)
{
    int i, best = 0;
    for (i = 0; i < 4; i++) if (pops[i].t > pops[best].t) best = i;
    pops[best].x = u->wx; pops[best].y = u->wy - 150; pops[best].z = u->wz;
    pops[best].value = value;
    pops[best].heal = heal;
    pops[best].t = 0;
}

static void effects_update(void)
{
    int i;
    for (i = 0; i < 24; i++) {
        Puff *p = &puffs[i];
        if (p->life <= 0) continue;
        p->life--;
        p->x += p->vx; p->y += p->vy; p->z += p->vz;
        p->vx = (short)(p->vx * 7 / 8); p->vz = (short)(p->vz * 7 / 8);
        p->vy = (short)(p->vy * 7 / 8 - 1);
    }
    for (i = 0; i < 4; i++) if (pops[i].t < 60) pops[i].t++;
}

/* Geschoss: Bolzen (gerade) oder Kugel (Bogen) */
static int  shotKind, shotT, shotDur;
static long shotA[3], shotB[3];

static void shot_pos(int t, VECTOR *p)
{
    int k = (t << 12) / shotDur;
    p->vx = shotA[0] + (((shotB[0] - shotA[0]) * k) >> 12);
    p->vy = shotA[1] + (((shotB[1] - shotA[1]) * k) >> 12);
    p->vz = shotA[2] + (((shotB[2] - shotA[2]) * k) >> 12);
    p->vy -= (isin(k >> 1) * (shotKind == K_CANNON ? 150 : 40)) >> 12;
}

/* ================================================================== Einheiten */

static void unit_place(Unit *u)
{
    u->wx = tile_wx(u->x);
    u->wy = tile_y(u->x, u->y);
    u->wz = tile_wz(u->y);
}

static int dir_angle(int d) { return d * 1024; }      /* N = 0, O = 1024, S = 2048, W = 3072 */

static int face_towards(const Unit *a, int tx, int ty)
{
    return r3d_atan2((int)(tile_wx(tx) - tile_wx(a->x)), (int)(tile_wz(ty) - tile_wz(a->y))) & 4095;
}

static void occ_rebuild(void)
{
    int i, x, y;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) occ[y][x] = -1;
    for (i = 0; i < nunits; i++) if (units[i].alive) occ[(int)units[i].y][(int)units[i].x] = (signed char)i;
}

static void map_load(int index)
{
    const MapDef *m = &maps[index];
    int x, y, i;
    mapIndex = index;
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            char c = m->ground[y][x];
            ground[y][x] = c == ':' ? T_ROAD : c == 'w' ? T_FOREST : c == '~' ? T_WATER : c == '=' ? T_BRIDGE :
                           c == 'h' ? T_VILLAGE : c == '^' ? T_ROCK : T_GRASS;
            level[y][x] = (signed char)(m->height[y][x] - '0');
            mark[y][x] = 0;
        }
    }
    nunits = 0;
    hasGeneral[0] = hasGeneral[1] = 0;
    for (i = 0; i < m->count && nunits < MAX_UNITS; i++) {
        Unit *u = &units[nunits++];
        const Start *s = &m->units[i];
        u->kind = s->kind; u->team = s->team; u->x = s->x; u->y = s->y; u->guard = s->guard;
        u->hp = kinds[(int)u->kind].hp;
        u->alive = 1; u->done = 0; u->moved = 0;
        u->face = u->team == BLUE ? 0 : 2048;
        u->fall = u->sink = u->shake = u->lunge = 0;
        unit_place(u);
        if (u->kind == K_GENERAL) hasGeneral[(int)u->team] = 1;
    }
    for (i = 0; i < 24; i++) puffs[i].life = 0;
    for (i = 0; i < 4; i++) pops[i].t = 60;
    occ_rebuild();
    board_build();
    sel = inspect = -1;
    showDanger = 0;
    round = 0;
    lostUnits = 0;
}

/* 0 = laeuft, 1 = Sieg, 2 = Niederlage */
static int outcome(void)
{
    int i, alive[2] = {0, 0}, general[2] = {0, 0};
    for (i = 0; i < nunits; i++) {
        if (!units[i].alive) continue;
        alive[(int)units[i].team]++;
        if (units[i].kind == K_GENERAL) general[(int)units[i].team] = 1;
    }
    if (!alive[BLUE] || (hasGeneral[BLUE] && !general[BLUE])) return 2;
    if (!alive[RED] || (hasGeneral[RED] && !general[RED])) return 1;
    return 0;
}

/* ================================================================== Ziehen */

static void walk_start(int ui, int tx, int ty)
{
    Unit *u = &units[ui];
    path_build(tx, ty);
    mover = ui;
    pathPos = 0;
    pathT = 0;
    occ[(int)u->y][(int)u->x] = -1;
    if (pathLen <= 1) { occ[(int)u->y][(int)u->x] = (signed char)ui; mover = -1; }
}

/* ein Bild: Figur huepft von Feld zu Feld; 0 = angekommen */
static int walk_update(void)
{
    Unit *u;
    int hop = T(11), k, x0, y0, x1, y1, d;
    long h0, h1;
    if (mover < 0) return 0;
    u = &units[mover];
    x0 = pathX[pathPos]; y0 = pathY[pathPos];
    x1 = pathX[pathPos + 1]; y1 = pathY[pathPos + 1];
    for (d = 0; d < 4; d++) if (x0 + DX[d] == x1 && y0 + DY[d] == y1) u->face = (short)dir_angle(d);
    k = (pathT << 12) / hop;
    h0 = tile_y(x0, y0); h1 = tile_y(x1, y1);
    u->wx = tile_wx(x0) + (((tile_wx(x1) - tile_wx(x0)) * k) >> 12);
    u->wz = tile_wz(y0) + (((tile_wz(y1) - tile_wz(y0)) * k) >> 12);
    u->wy = h0 + (((h1 - h0) * k) >> 12) - ((isin(k >> 1) * 34) >> 12);
    if (++pathT >= hop) {
        pathT = 0;
        pathPos++;
        sfx(&sndStep);
        if (pathPos >= pathLen - 1) {
            u->x = (char)x1; u->y = (char)y1;
            unit_place(u);
            occ[y1][x1] = (signed char)mover;
            if (x1 != selOldX || y1 != selOldY) u->moved = 1;
            dust(u->wx, u->wy, u->wz, 4, 170, 150, 120);
            mover = -1;
            return 0;
        }
    }
    return 1;
}

/* ================================================================== Kampf */

typedef struct { int a, d, t, dur, hit, counter, falling, first; } Combat;
static Combat cb;
static int fighting;

static void strike_start(void)
{
    Unit *a = &units[cb.a], *d = &units[cb.d];
    a->face = (short)face_towards(a, d->x, d->y);
    d->face = (short)face_towards(d, a->x, a->y);
    cb.t = 0;
    cb.falling = 0;
    if (a->kind == K_SHOOT) { cb.hit = T(22); cb.dur = cb.hit + T(14); }
    else if (a->kind == K_CANNON) { cb.hit = T(30); cb.dur = cb.hit + T(18); }
    else { cb.hit = T(9); cb.dur = cb.hit + T(16); }
    if (a->kind == K_SHOOT || a->kind == K_CANNON) {
        shotKind = a->kind;
        shotT = -1;
        shotDur = cb.hit - 4;
        shotA[0] = a->wx + ((isin(a->face) * 40) >> 12);
        shotA[1] = a->wy - (a->kind == K_CANNON ? 31 : 57);
        shotA[2] = a->wz + ((icos(a->face) * 40) >> 12);
        shotB[0] = d->wx; shotB[1] = d->wy - 50; shotB[2] = d->wz;
    }
}

static void combat_start(int att, int def)
{
    cb.a = att; cb.d = def; cb.first = att;
    cb.counter = 0;
    fighting = 1;
    strike_start();
}

static void unit_dies(Unit *u)
{
    u->alive = 0;
    occ[(int)u->y][(int)u->x] = -1;
    if (u->team == BLUE) lostUnits++;
}

static void combat_update(void)
{
    Unit *a = &units[cb.a], *d = &units[cb.d];
    if (!fighting) return;
    cb.t++;
    if (cb.falling) {
        /* Figur kippt um, dann versinkt sie im Brett */
        if (d->fall < 1024) d->fall = (short)(d->fall + 1024 / T(20) + 1);
        if (d->fall >= 1024) { d->fall = 1024; d->sink += 3; }
        if (d->sink > 70) { unit_dies(d); fighting = 0; }
        return;
    }
    /* Anlauf / Schuss */
    if (a->kind == K_SHOOT || a->kind == K_CANNON) {
        if (cb.t == 3) {
            if (a->kind == K_CANNON) {
                sfx(&sndBoom);
                a->lunge = -22;
                puff_add(shotA[0], shotA[1], shotA[2], (isin(a->face) * 20) >> 12, -4, (icos(a->face) * 20) >> 12, 30, 44, 225, 225, 220);
                puff_add(shotA[0], shotA[1] - 10, shotA[2], (isin(a->face) * 10) >> 12, -8, (icos(a->face) * 10) >> 12, 40, 56, 200, 200, 196);
            } else {
                sfx(&sndShot);
            }
            shotT = 0;
        }
        if (shotT >= 0 && shotT < shotDur) shotT++;
        if (a->lunge < 0) a->lunge = (short)(a->lunge + 2 > 0 ? 0 : a->lunge + 2);
    } else {
        int k = cb.t <= cb.hit ? (cb.t << 12) / cb.hit : 4096 - (((cb.t - cb.hit) << 12) / (cb.dur - cb.hit));
        a->lunge = (short)((k * 46) >> 12);
    }
    if (cb.t == cb.hit) {
        int dmg = damage(a, a->x, a->y, d, d->x, d->y);
        shotT = -1;
        d->hp = (char)(d->hp - dmg > 0 ? d->hp - dmg : 0);
        d->shake = 18;
        popup(d, dmg, 0);
        sfx(a->kind == K_CANNON ? &sndBoom : &sndHit);
        dust(d->wx, d->wy, d->wz, a->kind == K_CANNON ? 8 : 4, a->kind == K_CANNON ? 120 : 200, a->kind == K_CANNON ? 110 : 190, a->kind == K_CANNON ? 100 : 170);
    }
    if (d->shake > 0) d->shake--;
    if (cb.t < cb.dur) return;
    a->lunge = 0;
    if (d->hp <= 0) {
        cb.falling = 1;
        sfx(&sndFall);
        return;
    }
    /* Gegenschlag: einmal, wenn der Angreifer in Reichweite steht */
    if (!cb.counter && in_range(d, d->x, d->y, a->x, a->y)) {
        int t = cb.a;
        cb.a = cb.d; cb.d = t;
        cb.counter = 1;
        strike_start();
        return;
    }
    fighting = 0;
}

/* ================================================================== Gegner-KI */

static u_char approach[MAP_H][MAP_W];
static int aiUnit = -1, aiStep, aiWait, aiTarget, aiDestX, aiDestY;

/* Bedroht jemand von BLAU die Einheit? (Wachen wachen erst dann auf) */
static int ai_threatened(int ui)
{
    Unit *u = &units[ui];
    int x, y;
    for (y = 0; y < MAP_H; y++)
        for (x = 0; x < MAP_W; x++) {
            int o;
            if (!can_stop(ui, x, y)) continue;
            /* irgendein Blauer in Reichweite eines erreichbaren Feldes? */
            for (o = 0; o < nunits; o++)
                if (units[o].alive && units[o].team == BLUE && in_range(u, x, y, units[o].x, units[o].y)) return 1;
        }
    /* oder steht ein Blauer schon nah dran? */
    for (x = 0; x < nunits; x++)
        if (units[x].alive && units[x].team == BLUE && iabs(units[x].x - u->x) + iabs(units[x].y - u->y) <= 4) return 1;
    return 0;
}

static void ai_plan(int ui)
{
    Unit *u = &units[ui];
    int x, y, i, best = -32000;
    reach(ui);
    aiTarget = -1;
    aiDestX = u->x; aiDestY = u->y;
    if (u->guard) {
        if (!ai_threatened(ui)) return;
        u->guard = 0;                          /* einmal aufgewacht, bleibt sie wach */
    }
    /* 1. jedes Feld, jedes Ziel: Schaden, Sieg, Gegenschlag und Deckung bewerten */
    for (y = 0; y < MAP_H; y++)
        for (x = 0; x < MAP_W; x++) {
            if (!can_stop(ui, x, y)) continue;
            if (u->kind == K_CANNON && (x != u->x || y != u->y)) continue;
            for (i = 0; i < nunits; i++) {
                Unit *t = &units[i];
                int dmg, score;
                if (!t->alive || t->team == u->team || !in_range(u, x, y, t->x, t->y)) continue;
                dmg = damage(u, x, y, t, t->x, t->y);
                score = dmg * 10 + terrain[ground[y][x]].def * 4 + level[y][x] * 3;
                if (dmg >= t->hp) score += 60 + (t->kind == K_GENERAL ? 300 : 0);
                else score -= counter_damage(u, x, y, t) * 7;
                if (t->kind == K_GENERAL) score += 20;
                if (u->kind == K_GENERAL) score -= 25;          /* der Feldherr haelt sich zurueck */
                if (score > best) { best = score; aiTarget = i; aiDestX = x; aiDestY = y; }
            }
        }
    if (aiTarget >= 0) return;
    if (u->kind == K_GENERAL) return;              /* ohne Ziel bleibt er stehen */
    /* 2. kein Ziel: naeher an Blau heran (Entfernung ueber das Gelaende) */
    flood_clear();
    for (i = 0; i < nunits; i++)
        if (units[i].alive && units[i].team == BLUE) dist[(int)units[i].y][(int)units[i].x] = 0;
    flood(kinds[(int)u->kind].mc, 254, -1);
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) approach[y][x] = dist[y][x];
    for (y = 0; y < MAP_H; y++)
        for (x = 0; x < MAP_W; x++) {
            int score;
            if (!can_stop(ui, x, y) || approach[y][x] == 255) continue;
            score = -approach[y][x] * 10 + terrain[ground[y][x]].def * 3;
            if (score > best) { best = score; aiDestX = x; aiDestY = y; }
        }
}

/* naechste rote Einheit: Kanonen und Schuetzen zuerst, dann Reiter, Fussvolk, Feldherr */
static int ai_next(void)
{
    static const char order[K_COUNT] = { K_CANNON, K_SHOOT, K_RIDER, K_FOOT, K_GENERAL };
    int k, i;
    for (k = 0; k < K_COUNT; k++)
        for (i = 0; i < nunits; i++)
            if (units[i].alive && units[i].team == RED && !units[i].done && units[i].kind == order[k]) return i;
    return -1;
}

/* ================================================================== Kamera */

static int  camYaw, camYawGoal, zoom = 0;
static long camX, camY, camZ;

static void camera_follow(long x, long y, long z, int k)
{
    camX += (x - camX) / k;
    camY += (y - camY) / k;
    camZ += (z - camZ) / k;
}

static void camera_apply(void)
{
    VECTOR eye, at;
    int dist, hgt, diff = r3d_angle_diff(camYawGoal, camYaw);
    if (state == S_TITLE || state == S_HELP) { dist = 1450; hgt = 1150; }
    else if (zoom || state == S_BRIEF) { dist = 960; hgt = 880; }
    else { dist = 640; hgt = 580; }
    camYaw = (camYaw + (diff / 5 ? diff / 5 : diff)) & 4095;
    at.vx = camX; at.vy = camY; at.vz = camZ;
    eye.vx = camX - ((isin(camYaw) * dist) >> 12);
    eye.vy = camY - hgt;
    eye.vz = camZ - ((icos(camYaw) * dist) >> 12);
    r3d_camera_lookat(&eye, &at);
}

/* Steuerkreuz relativ zur Kamera: "hoch" fuehrt immer vom Betrachter weg */
static void cursor_input(void)
{
    static const signed char upX[4] = { 0, 1, 0, -1 }, upY[4] = { -1, 0, 1, 0 };
    int q = ((camYawGoal + 512) >> 10) & 3, dx = 0, dy = 0;
    if (pad_repeat(0, PADLup))    { dx = upX[q];  dy = upY[q]; }
    if (pad_repeat(0, PADLdown))  { dx = -upX[q]; dy = -upY[q]; }
    if (pad_repeat(0, PADLright)) { dx = upX[(q + 1) & 3];  dy = upY[(q + 1) & 3]; }
    if (pad_repeat(0, PADLleft))  { dx = -upX[(q + 1) & 3]; dy = -upY[(q + 1) & 3]; }
    if ((dx || dy) && inside(curX + dx, curY + dy)) {
        curX += dx; curY += dy;
        sfx(&sndMove);
    }
    if (pad_pressed(0, PADL1)) camYawGoal = (camYawGoal + 1024) & 4095;
    if (pad_pressed(0, PADR1)) camYawGoal = (camYawGoal - 1024) & 4095;
    if (pad_pressed(0, PADL2) || pad_pressed(0, PADR2)) zoom = !zoom;
}

/* ================================================================== Ablauf */

static const char *tempoNames[] = { "NORMAL", "SCHNELL" };
static int mapChoice = 1;
static MenuItem titleItems[] = {
    { "FELDZUG" },
    { "SCHLACHT", &mapChoice, 1, 1, 0 },
    { "TEMPO", &tempo, 0, 1, tempoNames },
    { "ANLEITUNG" },
};
static const MenuItem pauseItems[] = {
    { "WEITER" },
    { "ZUG BEENDEN" },
    { "TEMPO", &tempo, 0, 1, tempoNames },
    { "AUFGEBEN" },
};
static Menu titleMenu, pauseMenu;

static void set_state(int s) { state = s; stateTime = 0; }

/* naechste bereite blaue Einheit nach der Nummer from */
static int next_ready(int from)
{
    int i, k;
    for (k = 1; k <= nunits; k++) {
        i = (from + k + nunits) % nunits;
        if (units[i].alive && units[i].team == BLUE && !units[i].done) return i;
    }
    return -1;
}

static void begin_phase(int team)
{
    int i;
    phase = team;
    if (team == BLUE) round++;
    for (i = 0; i < nunits; i++) {
        Unit *u = &units[i];
        if (!u->alive || u->team != team) continue;
        u->done = 0;
        u->moved = 0;
        /* im Dorf erholt man sich */
        if (ground[(int)u->y][(int)u->x] == T_VILLAGE && u->hp < kinds[(int)u->kind].hp) {
            int h = kinds[(int)u->kind].hp - u->hp;
            if (h > 2) h = 2;
            u->hp = (char)(u->hp + h);
            popup(u, h, 1);
        }
    }
    sel = inspect = -1;
    mark_clear(M_MOVE | M_ATTACK | M_PATH | M_TARGET);
    danger_update();
    aiUnit = -1;
    /* eigener Zug: Cursor auf die erste bereite Figur */
    if (team == BLUE) {
        int n = next_ready(-1);
        if (n >= 0) { curX = units[n].x; curY = units[n].y; }
    }
    sfx(&sndDrum);
    set_state(S_BANNER);
}

static void battle_start(int index)
{
    int i;
    map_load(index);
    for (i = 0; i < nunits; i++) if (units[i].team == BLUE && units[i].kind == K_GENERAL) { curX = units[i].x; curY = units[i].y; }
    camYaw = camYawGoal = 0;
    camX = tile_wx(curX); camY = tile_y(curX, curY); camZ = tile_wz(curY) + 200;
    set_state(S_BRIEF);
}

static void battle_end(int res)
{
    result = res;
    cardState = 0;
    if (res == 1) {
        sfx(&sndWin);
        if (save.won < mapIndex + 1) save.won = (u_char)(mapIndex + 1);
        if (!save.best[mapIndex] || round < save.best[mapIndex]) save.best[mapIndex] = (u_char)round;
        cardState = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
        if (cardState == CARD_OK) cardState = 1;
    } else {
        sfx(&sndLose);
    }
    set_state(S_END);
}

static void unit_finish(int ui)
{
    int r;
    units[ui].done = 1;
    sel = -1;
    mark_clear(M_MOVE | M_ATTACK | M_PATH | M_TARGET);
    danger_update();
    r = outcome();
    if (r) battle_end(r);
}

static void open_action(void)
{
    Unit *u = &units[sel];
    nact = 0;
    ntargets = find_targets(sel, u->x, u->y, targets);
    if (ntargets) actItem[nact++] = 0;
    actItem[nact++] = 1;
    actCursor = 0;
    mark_clear(M_MOVE | M_ATTACK | M_PATH);
    set_state(S_ACTION);
}

static void path_preview(void)
{
    int i;
    mark_clear(M_PATH);
    if (sel < 0 || !can_stop(sel, curX, curY)) return;
    path_build(curX, curY);
    for (i = 1; i < pathLen; i++) mark[(int)pathY[i]][(int)pathX[i]] |= M_PATH;
}

static void update_battle(void)
{
    int u;
    switch (state) {
    case S_BRIEF:
        camera_follow(tile_wx(curX), tile_y(curX, curY), tile_wz(curY) + 200, 20);
        camYawGoal = (camYawGoal + 4) & 4095;
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
            sfx(&sndSelect);
            camYawGoal = 0;
            begin_phase(BLUE);
        } else if (pad_pressed(0, PADRright)) {
            sfx(&sndBack);
            set_state(S_TITLE);
        }
        break;

    case S_BANNER:
        if (stateTime > T(80) || (stateTime > 10 && pad_pressed(0, PADRdown))) {
            if (phase == BLUE) set_state(S_CURSOR);
            else set_state(S_ENEMY);
        }
        break;

    case S_CURSOR:
        cursor_input();
        u = occ[curY][curX];
        if (inspect >= 0 && u != inspect) { inspect = -1; danger_update(); }
        if (pad_pressed(0, PADRdown)) {
            if (u >= 0 && units[u].team == BLUE && !units[u].done) {
                sel = u;
                selOldX = units[u].x; selOldY = units[u].y; selOldFace = units[u].face;
                inspect = -1;
                danger_update();
                mark_range(sel, M_MOVE, M_ATTACK);
                sfx(&sndSelect);
                set_state(S_MOVE);
            } else if (u >= 0 && units[u].team == RED) {
                inspect = inspect == u ? -1 : u;
                danger_update();
                sfx(&sndSelect);
            } else {
                sfx(&sndDeny);
            }
        }
        if (pad_pressed(0, PADRup)) {
            int n = next_ready(u >= 0 ? u : -1);
            if (n >= 0) { curX = units[n].x; curY = units[n].y; sfx(&sndMove); }
        }
        if (pad_pressed(0, PADRleft)) { showDanger = !showDanger; danger_update(); sfx(&sndMove); }
        if (pad_pressed(0, PADRright) && inspect >= 0) { inspect = -1; danger_update(); sfx(&sndBack); }
        if (pad_pressed(0, PADstart)) { pauseMenu.cursor = 0; sfx(&sndSelect); set_state(S_PAUSE); }
        /* alle haben gezogen: Rot ist dran */
        if (state == S_CURSOR && next_ready(0) < 0 && stateTime > 20) begin_phase(RED);
        break;

    case S_MOVE:
        cursor_input();
        path_preview();
        if (pad_pressed(0, PADRdown)) {
            if (can_stop(sel, curX, curY)) {
                sfx(&sndSelect);
                mark_clear(M_PATH);
                walk_start(sel, curX, curY);
                set_state(S_WALK);
            } else {
                sfx(&sndDeny);
            }
        }
        if (pad_pressed(0, PADRright)) {
            sfx(&sndBack);
            curX = units[sel].x; curY = units[sel].y;
            sel = -1;
            mark_clear(M_MOVE | M_ATTACK | M_PATH);
            set_state(S_CURSOR);
        }
        break;

    case S_WALK:
        if (!walk_update()) open_action();
        break;

    case S_ACTION:
        if (pad_repeat(0, PADLdown) || pad_repeat(0, PADLup)) { actCursor = (actCursor + 1) % nact; sfx(&sndMove); }
        if (pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (actItem[actCursor] == 0) {
                targetIdx = 0;
                set_state(S_TARGET);
            } else {
                unit_finish(sel);
                if (state == S_ACTION) set_state(S_CURSOR);
            }
        }
        if (pad_pressed(0, PADRright)) {
            /* Zug zuruecknehmen */
            Unit *s = &units[sel];
            sfx(&sndBack);
            occ[(int)s->y][(int)s->x] = -1;
            s->x = (char)selOldX; s->y = (char)selOldY; s->face = (short)selOldFace; s->moved = 0;
            occ[selOldY][selOldX] = (signed char)sel;
            unit_place(s);
            curX = selOldX; curY = selOldY;
            mark_range(sel, M_MOVE, M_ATTACK);
            set_state(S_MOVE);
        }
        break;

    case S_TARGET:
        if (pad_repeat(0, PADLright) || pad_repeat(0, PADLdown)) { targetIdx = (targetIdx + 1) % ntargets; sfx(&sndMove); }
        if (pad_repeat(0, PADLleft) || pad_repeat(0, PADLup)) { targetIdx = (targetIdx + ntargets - 1) % ntargets; sfx(&sndMove); }
        mark_clear(M_TARGET);
        curX = units[targets[targetIdx]].x; curY = units[targets[targetIdx]].y;
        mark[curY][curX] |= M_TARGET;
        if (pad_pressed(0, PADRdown)) {
            mark_clear(M_TARGET);
            combat_start(sel, targets[targetIdx]);
            set_state(S_FIGHT);
        }
        if (pad_pressed(0, PADRright)) {
            sfx(&sndBack);
            mark_clear(M_TARGET);
            curX = units[sel].x; curY = units[sel].y;
            set_state(S_ACTION);
        }
        break;

    case S_FIGHT:
        combat_update();
        if (!fighting) {
            curX = units[cb.first].x; curY = units[cb.first].y;
            unit_finish(cb.first);
            if (state == S_FIGHT) set_state(S_CURSOR);
        }
        break;

    case S_PAUSE: {
        int c = menu_update(&pauseMenu);
        if (pauseMenu.moved || pauseMenu.changed) sfx(&sndMove);
        if (c == 0 || c == MENU_BACK) { sfx(&sndBack); set_state(S_CURSOR); }
        if (c == 1) { sfx(&sndSelect); begin_phase(RED); }
        if (c == 3) { sfx(&sndBack); set_state(S_TITLE); }
        break;
    }

    case S_ENEMY:
        /* eine rote Einheit nach der anderen: Kamera hin, planen, ziehen, angreifen */
        if (aiUnit < 0) {
            aiUnit = ai_next();
            if (aiUnit < 0) { begin_phase(BLUE); break; }
            aiStep = 0;
            aiWait = 0;
        }
        {
            Unit *a = &units[aiUnit];
            switch (aiStep) {
            case 0:                                    /* hinsehen */
                curX = a->x; curY = a->y;
                if (++aiWait >= T(18)) {
                    ai_plan(aiUnit);
                    selOldX = a->x; selOldY = a->y;
                    if (aiDestX != a->x || aiDestY != a->y) { walk_start(aiUnit, aiDestX, aiDestY); aiStep = 1; }
                    else aiStep = 2;
                    aiWait = 0;
                }
                break;
            case 1:                                    /* ziehen */
                if (!walk_update()) { aiStep = 2; aiWait = 0; }
                curX = a->x; curY = a->y;
                break;
            case 2:                                    /* angreifen? */
                if (aiTarget >= 0 && units[aiTarget].alive && in_range(a, a->x, a->y, units[aiTarget].x, units[aiTarget].y)) {
                    if (++aiWait >= T(10)) { combat_start(aiUnit, aiTarget); aiStep = 3; }
                    curX = units[aiTarget].x; curY = units[aiTarget].y;
                } else {
                    aiStep = 4;
                }
                break;
            case 3:                                    /* Kampf laeuft */
                combat_update();
                if (!fighting) { aiStep = 4; aiWait = 0; }
                break;
            default: {
                int r;
                a->done = 1;
                aiUnit = -1;
                if (showDanger) danger_update();
                r = outcome();
                if (r) battle_end(r);
                break;
            }
            }
        }
        break;

    case S_END:
        if (stateTime > 30 && pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (result == 1 && mapIndex + 1 < MAP_COUNT) battle_start(mapIndex + 1);
            else if (result == 1) set_state(S_TITLE);
            else battle_start(mapIndex);
        }
        if (stateTime > 30 && pad_pressed(0, PADRright)) { sfx(&sndBack); set_state(S_TITLE); }
        break;
    }

    /* Kamera folgt dem Cursor (oder der ziehenden Figur) */
    if (state >= S_BANNER && state <= S_END) {
        if (mover >= 0) camera_follow(units[mover].wx, units[mover].wy, units[mover].wz, 8);
        else camera_follow(tile_wx(curX), tile_y(curX, curY), tile_wz(curY), 8);
    }
}

static void update_title(void)
{
    int c;
    camYawGoal = (camYawGoal + 3) & 4095;
    camera_follow(0, -40, 0, 30);
    if (state == S_HELP) {
        if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); if (++helpPage > 2) { helpPage = 0; set_state(S_TITLE); } }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); helpPage = 0; set_state(S_TITLE); }
        return;
    }
    titleItems[1].max = save.won + 1 > MAP_COUNT ? MAP_COUNT : save.won + 1;
    if (mapChoice > titleItems[1].max) mapChoice = titleItems[1].max;
    c = menu_update(&titleMenu);
    if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
    if (c == 0) { sfx(&sndSelect); music(1); battle_start(save.won >= MAP_COUNT ? 0 : save.won); }
    if (c == 1) { sfx(&sndSelect); music(1); battle_start(mapChoice - 1); }
    if (c == 3) { sfx(&sndSelect); helpPage = 0; set_state(S_HELP); }
}

static void update(void)
{
    frame++;
    stateTime++;
    effects_update();
    if (state == S_TITLE || state == S_HELP) {
        music(0);
        if (stateTime == 1 && state == S_TITLE) map_load(0);    /* Titelbild: erste Karte, frisch aufgestellt */
        update_title();
    } else {
        update_battle();
    }
}

/* ================================================================== Zeichnen */

static void draw_units(void)
{
    int i;
    for (i = 0; i < nunits; i++) {
        Unit *u = &units[i];
        VECTOR pos;
        SVECTOR rot;
        if (!u->alive) continue;
        pos.vx = u->wx + ((isin(u->face) * u->lunge) >> 12);
        pos.vy = u->wy + u->sink;
        pos.vz = u->wz + ((icos(u->face) * u->lunge) >> 12);
        if (u->shake) pos.vx += (isin(u->shake * 900) * 6) >> 12;
        if (i == sel && state == S_MOVE) pos.vy -= 6 + ((isin(frame * 90) * 6) >> 12);
        rot.vx = u->fall;                                  /* kippt nach hinten, vom Gegner weg */
        rot.vy = u->face;
        rot.vz = 0;
        r3d_draw_mesh(&meshUnit[(int)u->kind][(int)u->team], &pos, &rot);
        if (i == mover) {
            VECTOR s;
            s.vx = u->wx; s.vz = u->wz;
            s.vy = tile_y(pathX[pathPos], pathY[pathPos]);
            if (pathPos + 1 < pathLen && tile_y(pathX[pathPos + 1], pathY[pathPos + 1]) < s.vy && pathT * 2 > T(11))
                s.vy = tile_y(pathX[pathPos + 1], pathY[pathPos + 1]);
            r3d_shadow(&s, 40, 90);
        }
    }
}

static void draw_world(void)
{
    VECTOR pos;
    SVECTOR rot;
    int i;
    r3d_horizon(46, 50, 70, 84, 56, 36);
    board_colors();
    rot.vx = rot.vz = 0; rot.vy = 0;
    pos.vx = pos.vy = pos.vz = 0;
    r3d_draw_mesh(&board, &pos, &rot);
    for (i = 0; i < ndecos; i++) {
        rot.vy = decos[i].rot;
        r3d_draw_mesh(decos[i].mesh, &decos[i].pos, &rot);
    }
    draw_units();
    /* Cursor: goldene Spitze ueber dem Feld */
    if ((state >= S_CURSOR && state <= S_TARGET && state != S_WALK) || (state == S_ENEMY && mover < 0 && !fighting)) {
        pos.vx = tile_wx(curX);
        pos.vz = tile_wz(curY);
        pos.vy = tile_y(curX, curY) - (occ[curY][curX] >= 0 ? 150 : 70) - ((isin(frame * 60) * 10) >> 12);
        rot.vy = (frame * 24) & 4095;
        r3d_draw_mesh(&meshPointer, &pos, &rot);
    }
    /* Geschoss */
    if (fighting && shotT >= 0 && (units[cb.a].kind == K_SHOOT || units[cb.a].kind == K_CANNON)) {
        VECTOR p, q;
        shot_pos(shotT, &p);
        if (shotKind == K_CANNON) r3d_billboard(&puffTex, &p, 22, 40, 40, 44);
        else {
            shot_pos(shotT > 2 ? shotT - 2 : 0, &q);
            r3d_line(&q, &p, 250, 240, 200);
        }
    }
    /* Rauch und Staub */
    for (i = 0; i < 24; i++) {
        Puff *p = &puffs[i];
        int s;
        if (p->life <= 0) continue;
        pos.vx = p->x >> 4; pos.vy = p->y >> 4; pos.vz = p->z >> 4;
        s = p->size + ((p->max - p->life) * p->size) / (p->max * 2);
        if (p->life < 8) s = (s * p->life) / 8;
        r3d_billboard(&puffTex, &pos, s, p->r, p->g, p->b);
    }
}

/* Zahl als Sprite-Ziffern (Schaden gelb, Heilung gruen), x = Mitte */
static void draw_number(int x, int y, int value, int heal)
{
    char d[4];
    int n = 0, i;
    if (value < 0) value = 0;
    do { d[n++] = (char)(value % 10); value /= 10; } while (value && n < 4);
    x -= (n * 8) / 2 + (heal ? 4 : 0);
    if (heal) { gfx_sprite_part(&digitTex, x, y, 80, 10, 8, 10, 9); x += 8; }
    for (i = n - 1; i >= 0; i--, x += 8)
        gfx_sprite_part(&digitTex, x, y, d[i] * 8, heal ? 10 : 0, 8, 10, 9);
}

static void draw_overlays(void)
{
    int i, sx, sy;
    if (state < S_BANNER) return;
    /* Lebensbalken ueber den Koepfen; wer schon gezogen hat, bekommt einen dunklen Balken */
    for (i = 0; i < nunits; i++) {
        Unit *u = &units[i];
        VECTOR p;
        int dim;
        if (!u->alive || u->fall) continue;
        p.vx = u->wx; p.vy = u->wy - (u->kind == K_RIDER || u->kind == K_GENERAL ? 145 : 120); p.vz = u->wz;
        if (r3d_project(&p, &sx, &sy) <= 0) continue;
        dim = u->done && u->team == phase ? 2 : 1;
        /* z 10: hinter den Textfeldern (z 4..6), vor allem 3D (ab R3D_OT_FIRST = 16) */
        if (u->team == BLUE) hud_bar(sx - 11, sy, 22, 4, u->hp, kinds[(int)u->kind].hp, 90 / dim, 160 / dim, 255 / dim, 10);
        else hud_bar(sx - 11, sy, 22, 4, u->hp, kinds[(int)u->kind].hp, 255 / dim, 90 / dim, 70 / dim, 10);
    }
    for (i = 0; i < 4; i++) {
        VECTOR p;
        if (pops[i].t >= 50) continue;
        p.vx = pops[i].x; p.vy = pops[i].y - pops[i].t; p.vz = pops[i].z;
        if (r3d_project(&p, &sx, &sy) > 0) draw_number(sx, sy - 8, pops[i].value, pops[i].heal);
    }
}

static void print_unit(const Unit *u, int stream)
{
    const Kind *k = &kinds[(int)u->kind];
    FntPrint(stream, "%s %s  LP %d/%d%s\n\n", k->name, teamName[(int)u->team], u->hp, k->hp,
             u->done && u->team == phase ? "  FERTIG" : "");
    FntPrint(stream, "ANG %d VER %d ZUG %d RW %d-%d %s\n\n", k->atk, k->def, k->move, k->rmin, k->rmax,
             terrain[ground[(int)u->y][(int)u->x]].name);
}

static void draw_info(void)
{
    int u = occ[curY][curX];
    const Terrain *t = &terrain[ground[curY][curX]];
    hud_panel(10, 188, 300, 46, 4);
    if (state == S_TARGET) {
        Unit *a = &units[sel], *d = &units[targets[targetIdx]];
        int dmg = damage(a, a->x, a->y, d, d->x, d->y), back = counter_damage(a, a->x, a->y, d);
        print_unit(d, txtInfo);
        if (dmg >= d->hp) FntPrint(txtInfo, "SCHADEN %d - SIEG UEBER DIE FIGUR\n", dmg);
        else if (back) FntPrint(txtInfo, "SCHADEN %d  GEGENSCHLAG %d\n", dmg, back);
        else FntPrint(txtInfo, "SCHADEN %d  KEIN GEGENSCHLAG\n", dmg);
        return;
    }
    if (u >= 0 && units[u].alive) {
        print_unit(&units[u], txtInfo);
        FntPrint(txtInfo, "%s\n", kinds[(int)units[u].kind].note);
        return;
    }
    FntPrint(txtInfo, "%s  HOEHE %d", t->name, level[curY][curX]);
    if (t->def) FntPrint(txtInfo, "  VERTEIDIGUNG +%d", t->def);
    if (!t->cost[0]) FntPrint(txtInfo, "\n\nUNPASSIERBAR\n\n");
    else if (t->cost[0] != t->cost[1]) FntPrint(txtInfo, "\n\nZUGKOSTEN %d, REITER/KANONE %d\n\n", t->cost[0], t->cost[1]);
    else FntPrint(txtInfo, "\n\nZUGKOSTEN %d\n\n", t->cost[0]);
    if (ground[curY][curX] == T_VILLAGE) FntPrint(txtInfo, "HEILT 2 LP PRO RUNDE\n");
    else if (state == S_CURSOR) FntPrint(txtInfo, "DREIECK NAECHSTER  VIERECK GEFAHR\n");
}

static void center(int stream, const char *s, int cols)
{
    int n = 0, i;
    while (s[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", s);
}

static void draw_hud(void)
{
    int i;
    if (state == S_TITLE || state == S_HELP) {
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 28, 2);
        if (state == S_TITLE) {
            FntPrint(txtDbg, "\n\n\n\n\n\n\n      TAKTIK AUF DEM SPIELTISCH\n");
            menu_draw(&titleMenu);
            hud_panel(44, 90, 232, 90, 6);
            if (save.won) FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n    GEWONNEN: %d VON %d SCHLACHTEN\n", save.won, MAP_COUNT);
            return;
        }
        FntPrint(txtDbg, "\n\n\n\n\n\n\n");
        if (helpPage == 0) {
            FntPrint(txtDbg, "  ZUG UM ZUG: BLAU GEGEN ROT.\n\n"
                             "  SIEG, WENN ALLE ROTEN FALLEN\n\n"
                             "  ODER IHR FELDHERR.\n\n"
                             "  X AUF FIGUR, X AUF BLAUES FELD:\n\n"
                             "  SIE ZIEHT. DANN ANGREIFEN (ROT)\n\n"
                             "  ODER WARTEN. KREIS = ZURUECK.\n");
        } else if (helpPage == 1) {
            FntPrint(txtDbg, "  FUSSVOLK SCHLAEGT REITER,\n\n"
                             "  REITER SCHLAGEN FERNKAEMPFER,\n\n"
                             "  SCHUETZEN, KANONEN TREFFEN WEIT.\n\n"
                             "  WER UEBERLEBT, SCHLAEGT ZURUECK.\n\n"
                             "  WALD +1, DORF +2 VERTEIDIGUNG.\n\n"
                             "  VON OBEN: +1 SCHADEN, +1 WEITE.\n\n"
                             "  IM DORF HEILEN FIGUREN 2 LP.\n");
        } else {
            FntPrint(txtDbg, "  L1/R1      KAMERA DREHEN\n\n"
                             "  L2/R2      ZOOM\n\n"
                             "  DREIECK    NAECHSTE FIGUR\n\n"
                             "  VIERECK    GEFAHRENZONE VON ROT\n\n"
                             "  X AUF ROT  SEINE REICHWEITE\n\n"
                             "  START      MENUE, ZUG BEENDEN\n");
        }
        FntPrint(txtDbg, "\n            SEITE %d/3 - X\n", helpPage + 1);
        hud_panel(16, 66, 288, 140, 6);
        return;
    }

    if (state == S_BRIEF) {
        const MapDef *m = &maps[mapIndex];
        int red = 0, blue = 0;
        for (i = 0; i < nunits; i++) { if (units[i].team == RED) red++; else blue++; }
        center(txtBanner, m->name, 26);
        /* Zeilen im Abstand von 8 Pixeln beruehren sich: immer eine Leerzeile dazwischen */
        FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n  %s\n\n  %s\n\n  %s\n\n\n  BLAU %d FIGUREN, ROT %d FIGUREN\n\n\n      X LOS        KREIS ZURUECK\n",
                 m->goal[0], m->goal[1], m->goal[2], blue, red);
        hud_panel(56, 96, 208, 18, 6);
        hud_panel(16, 116, 288, 98, 6);
        FntPrint(txtStatus, "SCHLACHT %d VON %d\n", mapIndex + 1, MAP_COUNT);
        return;
    }

    FntPrint(txtStatus, "RUNDE %d  %s\n", round, phase == BLUE ? "DU BIST DRAN" : "ROT ZIEHT");
    if (state == S_BANNER) {
        char line[16];
        int n = 0, r = round;
        line[n++] = 'R'; line[n++] = 'U'; line[n++] = 'N'; line[n++] = 'D'; line[n++] = 'E'; line[n++] = ' ';
        if (r >= 10) line[n++] = (char)('0' + r / 10);
        line[n++] = (char)('0' + r % 10);
        line[n] = 0;
        center(txtBanner, line, 26);
        FntPrint(txtBanner, "\n");
        center(txtBanner, phase == BLUE ? "DEIN ZUG" : "ROT ZIEHT", 26);
        hud_panel(56, 96, 208, 34, 6);
    }
    if (state == S_ACTION) {
        FntPrint(txtAct, "BEFEHL\n\n");
        for (i = 0; i < nact; i++)
            FntPrint(txtAct, "%s%s%s", i == actCursor ? "> " : "  ", actItem[i] == 0 ? "ANGREIFEN" : "WARTEN", i + 1 < nact ? "\n\n" : "\n");
        hud_panel(208, 104, 104, 8 + nact * 16 + 8, 6);
    }
    if (state == S_PAUSE) {
        menu_draw(&pauseMenu);
        hud_panel(44, 90, 232, 90, 6);
    }
    if (state == S_END) {
        center(txtBanner, result == 1 ? "SIEG!" : "NIEDERLAGE", 26);
        FntPrint(txtBanner, "\n");
        center(txtBanner, maps[mapIndex].name, 26);
        FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n     RUNDEN %d   VERLUSTE %d\n\n", round, lostUnits);
        if (result == 1) {
            FntPrint(txtDbg, "     REKORD %d %s\n\n", save.best[mapIndex], save.best[mapIndex] == 1 ? "RUNDE" : "RUNDEN");
            FntPrint(txtDbg, "     %s\n\n", cardState == 1 ? "AUF MEMORY CARD GESPEICHERT" : card_message(cardState));
        }
        FntPrint(txtDbg, "     X %s   KREIS TITEL\n",
                 result == 1 ? (mapIndex + 1 < MAP_COUNT ? "WEITER" : "ENDE") : "NOCHMAL");
        hud_panel(56, 96, 208, 34, 6);
        hud_panel(24, 130, 272, result == 1 ? 62 : 30, 6);
        return;
    }
    if ((state >= S_CURSOR && state <= S_FIGHT) || state == S_ENEMY) draw_info();
}

/* ================================================================== main */

static void load_sound(u_long *data, SoundSample *s) { sound_load_vag((u_char *)data, s); }

int main(void)
{
    int i, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();
    music_init();
    card_init();

    gfx_load_tim(ASSET_LOGO, &logoTex);
    gfx_load_tim(ASSET_PUFF, &puffTex);
    gfx_load_tim(ASSET_ZIFFERN, &digitTex);
    mesh_load(&meshUnit[K_FOOT][BLUE], ASSET_FUSSVOLK_B);
    mesh_load(&meshUnit[K_FOOT][RED], ASSET_FUSSVOLK_R);
    mesh_load(&meshUnit[K_SHOOT][BLUE], ASSET_SCHUETZEN_B);
    mesh_load(&meshUnit[K_SHOOT][RED], ASSET_SCHUETZEN_R);
    mesh_load(&meshUnit[K_RIDER][BLUE], ASSET_REITER_B);
    mesh_load(&meshUnit[K_RIDER][RED], ASSET_REITER_R);
    mesh_load(&meshUnit[K_CANNON][BLUE], ASSET_KANONE_B);
    mesh_load(&meshUnit[K_CANNON][RED], ASSET_KANONE_R);
    mesh_load(&meshUnit[K_GENERAL][BLUE], ASSET_FELDHERR_B);
    mesh_load(&meshUnit[K_GENERAL][RED], ASSET_FELDHERR_R);
    mesh_load(&meshFir, ASSET_TANNE);
    mesh_load(&meshTree, ASSET_LAUBBAUM);
    mesh_load(&meshHouse, ASSET_HAUS);
    mesh_load(&meshRock, ASSET_FELS);
    mesh_load(&meshBridge, ASSET_BRUECKE);
    mesh_load(&meshPointer, ASSET_ZEIGER);
    load_sound(ASSET_KLACK, &sndStep);
    load_sound(ASSET_HIEB, &sndHit);
    load_sound(ASSET_SEHNE, &sndShot);
    load_sound(ASSET_KNALL, &sndBoom);
    load_sound(ASSET_UMFALLEN, &sndFall);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);
    load_sound(ASSET_SIEG, &sndWin);
    load_sound(ASSET_NIEDERLAGE, &sndLose);
    load_sound(ASSET_TROMMEL, &sndDrum);

    gfx_set_clear_color(46, 50, 70);
    txtDbg    = gfx_text_debug();
    menu_init(&titleMenu, "HAUPTMENUE", titleItems, 4, 52, 96, 216);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 4, 52, 96, 216);   /* gleicher Bereich: gleicher Text-Stream */
    txtInfo   = gfx_text_open(16, 192, 296, 40);
    txtAct    = gfx_text_open(216, 110, 96, 40);
    txtBanner = gfx_text_open(56, 102, 208, 24);
    txtStatus = gfx_text_open(16, 12, 208, 8);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != 1) {
        for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
        save.version = 1;
    }
    mapIndex = -1;
    map_load(0);
    set_state(S_TITLE);

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            if (i + 1 < steps) pad_update();
        }
        camera_apply();
        draw_world();
        draw_overlays();
        draw_hud();
        gfx_frame_end();
    }
    return 0;
}
