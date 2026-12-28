/*
 * KERNWACHT - Tower Defense in 3D - Vorlage der PS1 IDE
 *
 * Eine Bergbaustation auf einem Asteroiden: Schrottkaefer kriechen aus den Tunneln und wollen
 * zum Energiekern. Auf den Bauplatten neben dem Weg stehen Tuerme, die sie aufhalten.
 *
 * Steuerung:  Steuerkreuz = Cursor, X = bauen / Turm waehlen, Kreis = zurueck,
 *             Dreieck = naechste Welle sofort (gibt Geld), Viereck = Tempo 1x/2x,
 *             L1/R1 = Kamera drehen, L2/R2 = Zoom, SELECT = alle Reichweiten, START = Pause
 *
 * Was hier gezeigt wird:
 *   - das Spielfeld als Mesh aus einer Text-Karte: Bauplatten, ein tiefer liegender Weg mit
 *     Warnstreifen an den Kanten, Felsen, Kristalle, Tunnel und Kern
 *   - der Weg: eine Breitensuche vom Kern aus gibt jedem Wegfeld seinen Abstand zum Kern. Jeder
 *     Kaefer geht immer zum Nachbarn mit dem kleineren Abstand - so funktionieren auch zwei
 *     Eingaenge, deren Wege sich treffen
 *   - Wellen als Text ("6K - 2P": Anzahl und Art, "-" ist eine Pause)
 *   - vier Turmarten in drei Stufen: Pulslaser (schnell), Moerser (Flaeche, Flugbahn mit
 *     Vorhalt), Kryofeld (bremst), Blitzspule (springt von Ziel zu Ziel); jeder Turm waehlt
 *     sein Ziel: ERSTER, LETZTER, STAERKSTER oder NAECHSTER
 *   - Gegner mit Panzerung, Drohnen, die geradewegs zum Kern fliegen, Mutterkaefer, die sich in
 *     Larven teilen, und der Brecher als Endgegner
 *   - Laufanimation als Bildfolge (r3d_draw_mesh_frame), additive Lichter, Ringe aus Linien,
 *     Schrottteile, die davonfliegen, eine Vorfuehrung hinter dem Titelbild
 *   - Menues (menu.h), Sterne je Karte auf der Memory Card, Musik als XA, Sounds als VAG
 *   - Rechenzeit: Tuerme suchen ihr Ziel nur unter den lebenden Gegnern (live_collect), der
 *     Sockel unter jedem Turm hat nur 10 Flaechen. Bis etwa 20 Tuerme laeuft das Spiel mit
 *     30 Bildern pro Sekunde, mit 30 Tuermen und vielen Effekten mit 20 bis 30.
 *
 * Einheiten: ein Feld ist 128 breit, y zeigt nach UNTEN (oben ist negativ). Winkel: 4096 =
 * 360 Grad, 0 = Blick nach +z (auf der Karte nach oben). Die Spiel-Logik rechnet in Schritten
 * zu 1/60 Sekunde, auch wenn ein Bild einmal laenger dauert.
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

#define MAP_W      12
#define MAP_H      12
#define TILE       128          /* Kantenlaenge eines Feldes                      */
#define ROCK_H     48           /* Hoehe einer Felsstufe                          */
#define PATH_D     14           /* so tief liegt der Weg                          */
#define BOTTOM     230          /* Unterkante des Felsbrockens                    */
#define BASE_H     34           /* Hoehe des Turmsockels                          */
#define MAX_EN     48
#define MAX_TW     40
#define MAX_WAVES  16
#define CORE_HP    20
#define WAVE_PAUSE  900          /* Pause zwischen zwei Wellen (15 s)              */
#define FIRST_WAIT 1800         /* vor der ersten Welle (30 s)                    */

enum { G_PAD, G_PATH, G_ROCK, G_HIGH, G_CRYSTAL, G_SPAWN, G_CORE, G_COUNT };

enum { T_LASER, T_MORTAR, T_CRYO, T_TESLA, T_COUNT };

typedef struct {
    const char *name;
    const char *note;
    short cost[3];              /* Bau, Stufe 2, Stufe 3                           */
    short range[3];             /* Reichweite in Einheiten                         */
    short damage[3];
    short reload[3];            /* Schritte bis zum naechsten Schuss               */
    char  air;                  /* trifft Drohnen                                  */
} TowerKind;

static const TowerKind tkinds[T_COUNT] = {
    { "PULSLASER",  "SCHNELL, TRIFFT AUCH DROHNEN", {  50, 40,  70 }, { 320, 352, 384 }, {  6, 10, 16 }, { 12, 11, 10 }, 1 },
    { "MOERSER",    "TRIFFT EINE FLAECHE AM BODEN", {  80, 60, 100 }, { 448, 480, 512 }, { 28, 44, 64 }, { 75, 70, 65 }, 0 },
    { "KRYOFELD",   "BREMST ALLES AM BODEN",        {  60, 50,  80 }, { 224, 256, 288 }, {  2,  4,  6 }, { 30, 30, 30 }, 0 },
    { "BLITZSPULE", "SPRINGT VON ZIEL ZU ZIEL",     { 100, 80, 120 }, { 288, 320, 352 }, { 16, 26, 40 }, { 45, 40, 35 }, 1 },
};
static const char  cryoSlow[3]   = { 60, 50, 40 };     /* Tempo in Prozent im Kryofeld   */
static const char  teslaJumps[3] = { 2, 3, 4 };        /* so oft springt der Blitz weiter */
static const short splash[3]     = { 64, 72, 84 };     /* Radius der Moerser-Explosion    */
#define MORTAR_MIN  140         /* naeher kann der Moerser nicht zielen             */
#define SHELL_TIME  40          /* Flugzeit einer Granate                          */
#define JUMP_RANGE  170         /* so weit springt der Blitz                       */
#define SLOW_TIME   50          /* so lange bremst das Kryofeld                    */

enum { P_FIRST, P_LAST, P_STRONG, P_NEAR };
static const char *prioName[4] = { "ERSTER", "LETZTER", "STAERKSTER", "NAECHSTER" };

enum { E_KRABBLER, E_FLITZER, E_PANZER, E_DROHNE, E_MUTTER, E_LARVE, E_BRECHER, E_COUNT };

typedef struct {
    const char *name;
    char  letter;               /* Buchstabe in den Wellen                         */
    short hp;
    char  speed;                /* Weg je Schritt in 1/16 Einheiten                */
    char  armor;                /* wird von jedem Treffer abgezogen (Kryo nicht)   */
    char  bounty;               /* Geld fuer den Abschuss                          */
    char  harm;                 /* Schaden am Kern                                 */
    char  fly;
    char  radius;
    char  gap;                  /* Abstand in der Welle (Schritte)                 */
    short bar;                  /* Hoehe der Lebensleiste                          */
    char  stride;               /* Weg je Laufbild                                 */
} EnemyKind;

static const EnemyKind ekinds[E_COUNT] = {
    { "KRABBLER", 'K',  32, 44, 0,   4,  1, 0, 28,  34,  52, 10 },
    { "FLITZER",  'F',  20, 78, 0,   3,  1, 0, 22,  18,  42, 12 },
    { "PANZER",   'P',  80, 28, 4,  10,  2, 0, 36,  50,  70,  9 },
    { "DROHNE",   'D',  28, 50, 0,   6,  1, 1, 28,  36,  40,  1 },
    { "MUTTER",   'M',  70, 34, 0,   8,  2, 0, 36,  56,  66,  9 },
    { "LARVE",    'L',  12, 60, 0,   1,  1, 0, 16,  12,  32,  6 },
    { "BRECHER",  'B', 900, 18, 6, 120, 10, 0, 64, 100, 120, 16 },
};

static const char *diffNames[3] = { "LEICHT", "NORMAL", "SCHWER" };
static const short diffHp[3]    = { 80, 100, 125 };    /* Lebenspunkte in Prozent */
static const short diffMoney[3] = { 60, 0, -20 };       /* Startgeld dazu          */

/* ================================================================== Karten */
/* .  Bauplatte   =  Weg   S T  Tunnel (Eingang)   K  Kern
   #  Fels        ^  hoher Fels   *  Kristalle
   Zwischen zwei Abschnitten des Weges braucht es immer ein Feld Abstand: die Kaefer gehen
   zum Nachbarn, der dem Kern am naechsten ist, und wuerden sonst abkuerzen.

   Wellen: Anzahl und Art, z.B. "6K 2P". "-" macht eine Pause von zwei Sekunden.
   K Krabbler  F Flitzer  P Panzerkaefer  D Drohne  M Mutterkaefer  L Larve  B Brecher */

typedef struct {
    const char *name;
    const char *text[2];
    const char *rows[MAP_H];
    const char *waves[MAX_WAVES];
    int         nwaves;
    short       money;
    short       hpBase, hpStep;      /* Lebenspunkte in Prozent: Grundwert, je Welle mehr */
} MapDef;

static const MapDef maps[] = {
    { "KRATERRAND", { "EIN WEG SCHLAENGELT SICH", "UM DEN KRATER ZUM KERN." },
      { "##^##..#^^##",
        "S========..#",
        "#*......=..#",
        "#.......=.*#",
        "#.====..=..#",
        "#.=..=..=..#",
        "#.=..====..#",
        "#.=.....#..#",
        "#.=..*.....#",
        "#.========K#",
        "#..#....*..#",
        "##^^###^^###" },
      { "6K", "8K", "6K 4F", "10F", "8K 2P", "4P - 6F", "10K 3P", "2M 8F", "6P 3M", "8K - 1B 4K" },
      10, 200, 100, 8 },
    { "ERZADER", { "ZWEI TUNNEL, EIN KERN.", "DROHNEN FLIEGEN GERADEAUS." },
      { "#S#^^##^^#T#",
        "#=#......#=#",
        "#=...*....=#",
        "#====..====#",
        "#...=..=...#",
        "#.*.=..=.*.#",
        "#...====...#",
        "#.....=....#",
        "#.=====..#.#",
        "#.=.....*..#",
        "#.=======K.#",
        "##^^#^^##^^#" },
      { "8K", "6K 4D", "12F", "8D", "4P 8K", "3M - 8F", "6D 4P", "14F - 6D", "4M 6P", "10P", "12K 8D 3M", "6P - 1B 8D" },
      12, 220, 110, 9 },
    { "SPIRALSCHACHT", { "DER WEG KREIST UM DEN KERN.", "TUERME IN DER MITTE WIRKEN DOPPELT." },
      { "#^^##^^##^^#",
        "S==========#",
        "#..*....#.=#",
        "#========.=#",
        "#=.^.*..=.=#",
        "#=.====.=.=#",
        "#=.=.*K.=.=#",
        "#=.=.^..=.=#",
        "#=.======.=#",
        "#=..*..#..=#",
        "#==========#",
        "##^^##^^##^#" },
      { "10K", "14F", "6P", "8D 6K", "4M 10F", "10P", "14D", "6M - 8F", "8P 8D", "1B 10K",
        "16F - 10F", "8M 6P", "12D 8P", "10M 12F", "8P 8D - 2B" },
      15, 250, 120, 10 },
};
#define MAP_COUNT ((int)(sizeof maps / sizeof maps[0]))

/* die Tuerme der Vorfuehrung hinter dem Titelbild (Karte 1) */
typedef struct { char kind, level, x, y; } DemoTower;
static const DemoTower demoTowers[] = {
    { T_LASER, 1, 3, 2 }, { T_MORTAR, 1, 6, 5 }, { T_CRYO, 0, 4, 5 }, { T_TESLA, 0, 6, 8 },
    { T_LASER, 1, 9, 2 }, { T_LASER, 0, 1, 8 }, { T_MORTAR, 0, 9, 7 },
};

/* ================================================================== Spielzustand */

typedef struct {
    char  kind, alive, frame, slowPct;
    short hp, maxhp;
    signed char tx, ty, nx, ny;    /* Feld und naechstes Feld auf dem Weg            */
    long  x, z;                    /* Position in 1/16 Einheiten                     */
    short y;                       /* Hoehe der Fuesse (Drohnen: Flughoehe)          */
    short yaw, off, slow, hit;
    long  walk;                    /* gelaufener Weg (fuer die Laufbilder)          */
    long  togo;                    /* Weg bis zum Kern (Zielwahl ERSTER/LETZTER)     */
    long  vx, vz;                  /* Bewegung im letzten Schritt (Vorhalt)          */
} Enemy;

typedef struct {
    char  kind, level, x, y, prio, alive;
    short cool, yaw, target, spent, kills, drop, flash;
} Tower;

typedef struct {
    char  alive, level;
    short t, tower;
    long  x0, y0, z0, x1, y1, z1;
} Shell;

static Enemy en[MAX_EN];
static Tower towers[MAX_TW];
static Shell shells[12];
static u_char      ground[MAP_H][MAP_W];
static short       pathDist[MAP_H][MAP_W];   /* Felder bis zum Kern, -1 = kein Weg    */
static signed char towerAt[MAP_H][MAP_W];    /* Turm auf dem Feld, -1 = frei           */
static int spawnX[2], spawnY[2], nspawn, coreX, coreY;
static int mapIndex = -1;

enum { S_TITLE, S_HELP, S_BRIEF, S_PLAY, S_PAUSE, S_END };
enum { M_CURSOR, M_BUILD, M_TOWER };
enum { P_WAIT, P_WAVE, P_DONE };
static int state, stateTime, frame;
static int mode, buildSel, towerSel, sellArm;
static int curX = 6, curY = 6;
static int money, coreHp, waveIdx, phase, countdown, kills, coreFlash;
static int hpScale;                          /* Lebenspunkte dieser Welle in Prozent  */
static int fast, showAll, demo, endTimer, result, helpPage;
static int difficulty = 1, mapChoice = 1, musicOn = 1;

/* Warteschlange der laufenden Welle */
typedef struct { char kind; short gap; } SpawnEntry;
static SpawnEntry queue[80];
static int qLen, qPos, qTimer, spawnTurn;

/* Spielstand: Sterne je Karte (0 = noch nicht geschafft) */
typedef struct { u_char version, stars[3], diff, pad[3]; } SaveData;
static SaveData save;
static int cardState, newStars;
static const CardSave saveFile = { "BESLES-99999KERNWACH", "KERNWACHT", (u_long *)ASSET_ICON };

/* ================================================================== Assets */

static Mesh meshBase, meshHead[T_COUNT][3], meshEnemy[E_COUNT];
static Mesh meshCore, meshCrystal, meshTunnel, meshRock, meshCrystals, meshScrap, meshCursor;
static GfxTexture logoTex, puffTex, glowTex, digitTex, symTex;
static u_short glowPage;                     /* Textur-Seite des Lichts, additiv      */
static SoundSample sndLaser, sndMortar, sndBoom, sndCryo, sndTesla, sndBreak, sndCore, sndBuild,
                   sndUpgrade, sndSell, sndCoin, sndWave, sndBoss, sndWin, sndLose,
                   sndMove, sndSelect, sndBack, sndDeny;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackFight = XATRACK_KAMPF;
static const XaTrack trackBoss = XATRACK_ENDKAMPF;
static int musicPlaying = -1;

static int txtTop, txtInfo, txtMenu, txtBanner, txtDbg;

/* Geraeusche, die oft kommen, nicht oefter als alle paar Schritte */
static short sndWait[6];
static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }
static void sfx_some(const SoundSample *s, int slot, int gap, int vol)
{
    if (sndWait[slot] > 0) return;
    sndWait[slot] = (short)gap;
    sound_fx(s, vol);
}

static void music(int which)
{
    static const XaTrack *tracks[3] = { &trackTitle, &trackFight, &trackBoss };
    if (musicPlaying == which) return;
    music_stop();
    if (musicOn) music_play(tracks[which], 1);
    musicPlaying = which;
}

static u_long rng = 20261228;
static int rnd(int n)
{
    rng = rng * 1103515245 + 12345;
    return (int)((rng >> 16) & 0x7fff) % n;
}

static long isqrt(long v)
{
    long r = 0, b = 1L << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void set_state(int s) { state = s; stateTime = 0; }

/* ================================================================== Spielfeld */

static long tile_wx(int x) { return (long)(x - MAP_W / 2) * TILE + TILE / 2; }
static long tile_wz(int y) { return (long)(MAP_H / 2 - y) * TILE - TILE / 2; }
static int  inside(int x, int y) { return x >= 0 && y >= 0 && x < MAP_W && y < MAP_H; }
static int  is_path(int x, int y)
{
    int g;
    if (!inside(x, y)) return 0;
    g = ground[y][x];
    return g == G_PATH || g == G_SPAWN || g == G_CORE;
}
static int tile_y(int x, int y)
{
    switch (ground[y][x]) {
    case G_PATH: case G_SPAWN: case G_CORE: return PATH_D;
    case G_ROCK: return -ROCK_H;
    case G_HIGH: return -2 * ROCK_H;
    default:     return 0;
    }
}
/* Feld unter einem Punkt der Welt (0, wenn ausserhalb) */
static int world_tile(long wx, long wz, int *x, int *y)
{
    long a = wx + (MAP_W / 2) * TILE, b = (MAP_H / 2) * TILE - wz;
    if (a < 0 || b < 0) return 0;
    *x = (int)(a / TILE);
    *y = (int)(b / TILE);
    return inside(*x, *y);
}

static const signed char DX[4] = { 0, 1, 0, -1 };     /* Norden (+z), Osten, Sueden, Westen */
static const signed char DY[4] = { -1, 0, 1, 0 };

static const u_char groundCol[G_COUNT][3] = {
    {  90,  97, 112 },          /* Bauplatte  */
    { 118,  86,  62 },          /* Weg        */
    { 100,  86,  76 },          /* Fels       */
    { 118, 104,  92 },          /* hoher Fels */
    {  76,  68,  90 },          /* Kristalle  */
    {  90,  66,  50 },          /* Tunnel     */
    {  70, 110, 130 },          /* Kern       */
};

#define BV_MAX (MAP_W * MAP_H * 4 + (MAP_W + MAP_H) * 4)
#define BF_MAX (MAP_W * MAP_H * 4)
static SVECTOR boardVerts[BV_MAX];
static PsmFace boardFaces[BF_MAX];
static Mesh    board;
static short   topFace[MAP_H][MAP_W];
static u_char  topCol[MAP_H][MAP_W][3];

typedef struct { const Mesh *mesh; VECTOR pos; short rot; } Deco;
static Deco decos[40];
static int  ndecos;

static void vert(int i, long x, long y, long z)
{
    boardVerts[i].vx = (short)x;
    boardVerts[i].vy = (short)y;
    boardVerts[i].vz = (short)z;
    boardVerts[i].pad = 0;
}

static u_char clamp255(int v) { return (u_char)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* Farbe einer Wand: Warnstreifen an den Kanten des Weges, sonst Fels */
static void side_color(int x, int y, int d, int edge, u_char *c)
{
    static const u_char rock[3] = { 96, 82, 72 }, dark[3] = { 72, 62, 56 },
                        yellow[3] = { 196, 156, 34 }, black[3] = { 52, 50, 46 };
    const u_char *s = rock;
    int g = ground[y][x];
    if (edge) s = dark;
    else if (g == G_PAD || g == G_CRYSTAL) s = ((x + y + d) & 1) ? yellow : black;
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

static int path_next(int x, int y, int *nx, int *ny);

static void board_build(void)
{
    /* Licht von vorne rechts: jede Wandrichtung bekommt eine feste Helligkeit */
    static const short sideLight[4] = { 140, 175, 215, 190 };   /* Wand zeigt nach N, O, S, W */
    int x, y, d, nv = 0, nf = 0;

    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            long x0 = tile_wx(x) - TILE / 2, x1 = x0 + TILE;
            long z0 = tile_wz(y) - TILE / 2, z1 = z0 + TILE;
            int  h = tile_y(x, y), g = ground[y][x], k;
            vert(nv + 0, x0, h, z1);
            vert(nv + 1, x1, h, z1);
            vert(nv + 2, x0, h, z0);
            vert(nv + 3, x1, h, z0);
            nv += 4;
            /* leichtes Schachbrett, Felsen je nach Feld etwas heller oder dunkler */
            k = 256 - ((x + y) & 1) * 16 + (g == G_ROCK || g == G_HIGH ? ((x * 37 + y * 23) & 31) - 16 : 0);
            topCol[y][x][0] = clamp255(groundCol[g][0] * k >> 8);
            topCol[y][x][1] = clamp255(groundCol[g][1] * k >> 8);
            topCol[y][x][2] = clamp255(groundCol[g][2] * k >> 8);
        }
    }
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            int a = (y * MAP_W + x) * 4;
            mesh_quad(&boardFaces[nf], a, a + 1, a + 2, a + 3, topCol[y][x][0], topCol[y][x][1], topCol[y][x][2]);
            topFace[y][x] = (short)nf++;
        }
    }
    /* Waende: vom hoeheren Feld hinunter zum Nachbarn (dessen Ecken liegen genau darunter)
       oder an der Kante des Brockens bis zur Unterkante */
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            int a = (y * MAP_W + x) * 4, h = tile_y(x, y);
            for (d = 0; d < 4; d++) {
                int nx = x + DX[d], ny = y + DY[d], t0, t1, t2, t3, edge = !inside(nx, ny), k;
                u_char c[3];
                if (!edge && tile_y(nx, ny) <= h) continue;
                switch (d) {
                case 0:  t0 = a + 1; t1 = a + 0; t2 = 3; t3 = 2; break;
                case 1:  t0 = a + 3; t1 = a + 1; t2 = 2; t3 = 0; break;
                case 2:  t0 = a + 2; t1 = a + 3; t2 = 0; t3 = 1; break;
                default: t0 = a + 0; t1 = a + 2; t2 = 1; t3 = 3; break;
                }
                if (edge) {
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
                side_color(x, y, d, edge, c);
                k = sideLight[d];
                mesh_quad(&boardFaces[nf++], t0, t1, t2, t3, clamp255(c[0] * k >> 8), clamp255(c[1] * k >> 8), clamp255(c[2] * k >> 8));
            }
        }
    }
    mesh_init(&board, boardVerts, nv, boardFaces, nf);
    /* nach dem hintersten Eckpunkt sortieren: ein Feld liegt so immer hinter dem, was darauf steht */
    mesh_set_sort(&board, R3D_SORT_FAR, 24);

    /* Deko: Brocken auf manchen Felsen, Kristalle, die Tunnel in Richtung des Weges */
    ndecos = 0;
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            long cx = tile_wx(x), cz = tile_wz(y), h = tile_y(x, y);
            int hash = (x * 73 + y * 151 + mapIndex * 29) & 255;
            switch (ground[y][x]) {
            case G_ROCK:
                if ((hash & 3) == 0) deco_add(&meshRock, cx + (hash & 31) - 16, h, cz - ((hash >> 3) & 31) + 16, hash * 16);
                break;
            case G_HIGH:
                if (hash & 1) deco_add(&meshRock, cx, h, cz, hash * 16);
                break;
            case G_CRYSTAL:
                deco_add(&meshCrystals, cx, h, cz, hash * 16);
                break;
            case G_SPAWN: {
                int nx, ny;
                if (path_next(x, y, &nx, &ny))
                    deco_add(&meshTunnel, cx, h, cz, r3d_atan2((nx - x) * TILE, -(ny - y) * TILE));
                break;
            }
            }
        }
    }
}

/* Oberseiten einfaerben: Grundfarbe + Cursor + Bauplatten beim Bauen (jedes Bild neu) */
static void mixc(int *c, int r, int g, int b, int k)
{
    c[0] += ((r - c[0]) * k) >> 8;
    c[1] += ((g - c[1]) * k) >> 8;
    c[2] += ((b - c[2]) * k) >> 8;
}

static void board_colors(void)
{
    int x, y, pulse = 60 + ((isin(frame * 80) * 50) >> 12);
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            PsmFace *f = &boardFaces[topFace[y][x]];
            int c[3];
            c[0] = topCol[y][x][0]; c[1] = topCol[y][x][1]; c[2] = topCol[y][x][2];
            if (state == S_PLAY && mode == M_BUILD && ground[y][x] == G_PAD && towerAt[y][x] < 0)
                mixc(c, 110, 150, 130, 50);
            if (ground[y][x] == G_CORE) {
                int w = coreFlash ? 120 : 40 + ((isin(frame * 50) * 30) >> 12);
                mixc(c, coreFlash ? 255 : 120, coreFlash ? 60 : 220, coreFlash ? 40 : 255, w);
            }
            if (x == curX && y == curY && (state == S_PLAY || state == S_PAUSE)) {
                if (towerAt[y][x] >= 0) mixc(c, 255, 230, 140, 90 + pulse);
                else if (ground[y][x] == G_PAD) mixc(c, 150, 255, 170, 90 + pulse);
                else mixc(c, 255, 110, 90, 60 + pulse / 2);
            }
            f->col[0].r = clamp255(c[0]);
            f->col[0].g = clamp255(c[1]);
            f->col[0].b = clamp255(c[2]);
        }
    }
}

/* ================================================================== Weg */

/* Breitensuche vom Kern aus ueber alle Wegfelder */
static void path_build(void)
{
    static signed char qx[MAP_W * MAP_H], qy[MAP_W * MAP_H];
    int head = 0, tail = 0, x, y, d;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) pathDist[y][x] = -1;
    pathDist[coreY][coreX] = 0;
    qx[tail] = (signed char)coreX; qy[tail] = (signed char)coreY; tail++;
    while (head < tail) {
        x = qx[head]; y = qy[head]; head++;
        for (d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (!is_path(nx, ny) || pathDist[ny][nx] >= 0) continue;
            pathDist[ny][nx] = (short)(pathDist[y][x] + 1);
            qx[tail] = (signed char)nx; qy[tail] = (signed char)ny; tail++;
        }
    }
}

/* naechstes Feld Richtung Kern: der Nachbar mit dem um eins kleineren Abstand */
static int path_next(int x, int y, int *nx, int *ny)
{
    int d;
    if (pathDist[y][x] <= 0) return 0;
    for (d = 0; d < 4; d++) {
        int ax = x + DX[d], ay = y + DY[d];
        if (is_path(ax, ay) && pathDist[ay][ax] == pathDist[y][x] - 1) { *nx = ax; *ny = ay; return 1; }
    }
    return 0;
}

/* ================================================================== Effekte */

typedef struct { short life, max, size, grav; long x, y, z, vx, vy, vz; u_char r, g, b, light; } Spark;
typedef struct { short life; VECTOR a, b; u_char r, g, bl; } Beam;
typedef struct { short life, n; VECTOR p[7]; } Bolt;
typedef struct { short life, max, r0, r1; long x, y, z; u_char r, g, b; } Ring;
typedef struct { short life; long x, y, z, vx, vy, vz; SVECTOR rot, spin; } Scrap;
typedef struct { short t, value, red; long x, y, z; } Pop;

static Spark sparks[64];
static Beam  beams[16];
static Bolt  bolts[6];
static Ring  rings[10];
static Scrap scraps[24];
static Pop   pops[10];
static int   shake;

/* Licht (light = 1, additiv) oder Rauch (light = 0); Positionen in 1/16 Einheiten */
static void spark_add(long x, long y, long z, int vx, int vy, int vz, int life, int size, int r, int g, int b, int light, int grav)
{
    int i, best = 0;
    for (i = 0; i < 64; i++) {
        if (sparks[i].life <= 0) { best = i; break; }
        if (sparks[i].life < sparks[best].life) best = i;
    }
    sparks[best].x = x << 4; sparks[best].y = y << 4; sparks[best].z = z << 4;
    sparks[best].vx = vx; sparks[best].vy = vy; sparks[best].vz = vz;
    sparks[best].life = sparks[best].max = (short)life;
    sparks[best].size = (short)size;
    sparks[best].r = (u_char)r; sparks[best].g = (u_char)g; sparks[best].b = (u_char)b;
    sparks[best].light = (u_char)light;
    sparks[best].grav = (short)grav;
}

static void burst(long x, long y, long z, int n, int speed, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++) {
        int a = rnd(4096), s = speed / 2 + rnd(speed);
        spark_add(x, y, z, (isin(a) * s) >> 12, -rnd(speed * 2) - speed / 2, (icos(a) * s) >> 12, 14 + rnd(14), 14 + rnd(10), r, g, b, 1, 3);
    }
}

static void smoke(long x, long y, long z, int n, int size, int grey)
{
    int i;
    for (i = 0; i < n; i++)
        spark_add(x + rnd(40) - 20, y - rnd(20), z + rnd(40) - 20, rnd(17) - 8, -6 - rnd(10), rnd(17) - 8, 30 + rnd(20), size + rnd(size / 2 + 1), grey, grey, grey + 8, 0, 0);
}

static void beam_add(const VECTOR *a, const VECTOR *b, int life, int r, int g, int bl)
{
    int i, best = 0;
    for (i = 0; i < 16; i++) if (beams[i].life < beams[best].life) best = i;
    beams[best].a = *a; beams[best].b = *b;
    beams[best].life = (short)life;
    beams[best].r = (u_char)r; beams[best].g = (u_char)g; beams[best].bl = (u_char)bl;
}

static void ring_add(long x, long y, long z, int r0, int r1, int life, int r, int g, int b)
{
    int i, best = 0;
    for (i = 0; i < 10; i++) if (rings[i].life < rings[best].life) best = i;
    rings[best].x = x; rings[best].y = y; rings[best].z = z;
    rings[best].r0 = (short)r0; rings[best].r1 = (short)r1;
    rings[best].life = rings[best].max = (short)life;
    rings[best].r = (u_char)r; rings[best].g = (u_char)g; rings[best].b = (u_char)b;
}

static void scrap_add(long x, long y, long z, int n)
{
    int i, k;
    for (k = 0; k < n; k++) {
        int best = 0, a = rnd(4096), s = 12 + rnd(20);
        for (i = 0; i < 24; i++) if (scraps[i].life < scraps[best].life) best = i;
        scraps[best].x = x << 4; scraps[best].y = (y - 10) << 4; scraps[best].z = z << 4;
        scraps[best].vx = (isin(a) * s) >> 12; scraps[best].vz = (icos(a) * s) >> 12;
        scraps[best].vy = -40 - rnd(30);
        scraps[best].rot.vx = (short)rnd(4096); scraps[best].rot.vy = (short)rnd(4096); scraps[best].rot.vz = 0;
        scraps[best].spin.vx = (short)(rnd(200) - 100); scraps[best].spin.vy = (short)(rnd(200) - 100); scraps[best].spin.vz = 0;
        scraps[best].life = (short)(40 + rnd(20));
    }
}

static void pop_add(long x, long y, long z, int value, int red)
{
    int i, best = 0;
    for (i = 0; i < 10; i++) if (pops[i].t > pops[best].t) best = i;
    pops[best].x = x; pops[best].y = y; pops[best].z = z;
    pops[best].t = 0; pops[best].value = (short)value; pops[best].red = (short)red;
}

static void effects_update(void)
{
    int i;
    for (i = 0; i < 64; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->life--;
        s->x += s->vx; s->y += s->vy; s->z += s->vz;
        s->vy += s->grav;
        if (!s->light) { s->vx = s->vx * 7 / 8; s->vz = s->vz * 7 / 8; }
    }
    for (i = 0; i < 16; i++) if (beams[i].life > 0) beams[i].life--;
    for (i = 0; i < 6; i++) if (bolts[i].life > 0) bolts[i].life--;
    for (i = 0; i < 10; i++) if (rings[i].life > 0) rings[i].life--;
    for (i = 0; i < 10; i++) if (pops[i].t < 60) pops[i].t++;
    for (i = 0; i < 24; i++) {
        Scrap *s = &scraps[i];
        int tx, ty;
        long floor;
        if (s->life <= 0) continue;
        s->life--;
        s->x += s->vx; s->y += s->vy; s->z += s->vz;
        s->vy += 5;
        s->rot.vx += s->spin.vx; s->rot.vy += s->spin.vy;
        floor = world_tile(s->x >> 4, s->z >> 4, &tx, &ty) ? tile_y(tx, ty) : 400;
        if ((s->y >> 4) > floor && s->vy > 0) {
            s->y = floor << 4;
            s->vy = -s->vy / 3;
            s->vx /= 2; s->vz /= 2;
            s->spin.vx /= 2; s->spin.vy /= 2;
        }
    }
    for (i = 0; i < 6; i++) if (sndWait[i] > 0) sndWait[i]--;
    if (shake) shake--;
    if (coreFlash) coreFlash--;
}

/* ================================================================== Gegner */

static int enemy_alive_count(void)
{
    int i, n = 0;
    for (i = 0; i < MAX_EN; i++) n += en[i].alive;
    return n;
}

static void enemy_goal(const Enemy *e, long *gx, long *gz)
{
    if (ekinds[(int)e->kind].fly) { *gx = tile_wx(coreX); *gz = tile_wz(coreY); return; }
    /* Mitte des naechsten Feldes, seitlich versetzt (quer zur Laufrichtung) */
    *gx = tile_wx(e->nx) + (e->ny - e->ty) * e->off;
    *gz = tile_wz(e->ny) + (e->nx - e->tx) * e->off;
}

static int enemy_spawn(int kind, int s, const Enemy *from)
{
    int i, hp;
    Enemy *e;
    for (i = 0; i < MAX_EN; i++) if (!en[i].alive) break;
    if (i == MAX_EN) return -1;
    e = &en[i];
    hp = (int)(((long)ekinds[kind].hp * hpScale) / 100);
    if (hp < 1) hp = 1;
    e->kind = (char)kind; e->alive = 1; e->frame = 0; e->slowPct = 100;
    e->slow = 0; e->hit = 0; e->walk = rnd(64) << 4; e->vx = e->vz = 0;
    e->hp = e->maxhp = (short)hp;
    if (from) {
        /* Larven: dort, wo die Mutter zerfallen ist, etwas zurueck auf dem Weg */
        long back = 10 + rnd(30);
        e->tx = from->tx; e->ty = from->ty; e->nx = from->nx; e->ny = from->ny;
        e->x = from->x - (long)(e->nx - e->tx) * (back << 4);
        e->z = from->z + (long)(e->ny - e->ty) * (back << 4);
        e->off = (short)(rnd(41) - 20);
        e->yaw = from->yaw;
    } else {
        int sx = spawnX[s], sy = spawnY[s], nx = sx, ny = sy;
        path_next(sx, sy, &nx, &ny);
        e->tx = (signed char)sx; e->ty = (signed char)sy; e->nx = (signed char)nx; e->ny = (signed char)ny;
        /* hinten im Tunnel beginnen */
        e->x = (tile_wx(sx) - (nx - sx) * 48) << 4;
        e->z = (tile_wz(sy) + (ny - sy) * 48) << 4;
        e->off = (short)(kind == E_BRECHER ? 0 : rnd(37) - 18);
        e->yaw = (short)r3d_atan2((nx - sx) * TILE, -(ny - sy) * TILE);
    }
    e->y = (short)(ekinds[kind].fly ? -130 : PATH_D);
    e->togo = 32767;
    return i;
}

static void core_hit(int harm, long x, long z)
{
    int i;
    if (demo) return;
    coreHp -= harm;
    if (coreHp < 0) coreHp = 0;
    coreFlash = 24;
    shake = 12;
    sfx_some(&sndCore, 0, 20, 0x3000);
    pop_add(tile_wx(coreX), PATH_D - 120, tile_wz(coreY), harm, 1);
    burst(x, PATH_D - 30, z, 6, 30, 255, 80, 60);
    for (i = 0; i < 3; i++) spark_add(tile_wx(coreX), PATH_D - 70, tile_wz(coreY), 0, 0, 0, 16 + i * 6, 90 + i * 40, 255, 60, 40, 1, 0);
}

static void enemy_step(Enemy *e)
{
    const EnemyKind *k = &ekinds[(int)e->kind];
    long gx, gz, dx, dz, d;
    int sp = k->speed, want, diff, nx, ny;

    if (e->slow > 0) {
        sp = (sp * e->slowPct) / 100;
        if (--e->slow == 0) e->slowPct = 100;
    }
    if (e->hit) e->hit--;
    enemy_goal(e, &gx, &gz);
    dx = (gx << 4) - e->x;
    dz = (gz << 4) - e->z;
    d = isqrt(dx * dx + dz * dz);
    if (d > 16) {
        want = r3d_atan2((int)dx, (int)dz);
        diff = r3d_angle_diff(want, e->yaw);
        e->yaw = (short)((e->yaw + diff / 4) & 4095);
    }
    if (d <= sp || (k->fly && d < (60 << 4)) || (e->nx == coreX && e->ny == coreY && d < (40 << 4))) {
        if (k->fly || (e->nx == coreX && e->ny == coreY)) {
            core_hit(k->harm, e->x >> 4, e->z >> 4);
            e->alive = 0;
            return;
        }
        e->x = gx << 4;
        e->z = gz << 4;
        e->tx = e->nx; e->ty = e->ny;
        if (path_next(e->tx, e->ty, &nx, &ny)) { e->nx = (signed char)nx; e->ny = (signed char)ny; }
        e->vx = dx; e->vz = dz;
    } else {
        e->vx = (dx * sp) / d;
        e->vz = (dz * sp) / d;
        e->x += e->vx;
        e->z += e->vz;
    }
    e->walk += sp;
    e->frame = (char)(k->fly ? (frame >> 1) & 1 : (e->walk / (k->stride * 16)) & 3);
    e->togo = k->fly ? d >> 4 : (long)pathDist[(int)e->ny][(int)e->nx] * TILE + (d >> 4);
}

static void enemy_die(int i, int tw)
{
    Enemy parent = en[i];
    const EnemyKind *k = &ekinds[(int)parent.kind];
    long x = parent.x >> 4, z = parent.z >> 4, y = parent.y - k->bar / 2;
    int n;
    en[i].alive = 0;
    if (!demo) { money += k->bounty; kills++; }
    if (tw >= 0) towers[tw].kills++;
    pop_add(x, y - 20, z, k->bounty, 0);
    burst(x, y, z, parent.kind == E_BRECHER ? 16 : 6, 26, 255, 170, 70);
    smoke(x, y, z, parent.kind == E_BRECHER ? 6 : 2, 30, 90);
    scrap_add(x, y, z, parent.kind == E_BRECHER ? 10 : 3);
    sfx_some(&sndBreak, 1, 5, 0x2800);
    if (parent.kind == E_MUTTER) for (n = 0; n < 3; n++) enemy_spawn(E_LARVE, 0, &parent);
    if (parent.kind == E_BRECHER) {
        shake = 20;
        spark_add(x, y, z, 0, 0, 0, 30, 260, 255, 140, 60, 1, 0);
        ring_add(x, PATH_D - 4, z, 30, 300, 24, 255, 150, 60);
        sfx(&sndBoom);
    }
}

/* Schaden: Panzerung zieht ab, mindestens 1 (pierce = Kryo: ohne Panzerung) */
static void enemy_damage(int i, int dmg, int pierce, int tw)
{
    Enemy *e = &en[i];
    if (!e->alive) return;
    if (!pierce) { dmg -= ekinds[(int)e->kind].armor; if (dmg < 1) dmg = 1; }
    e->hp -= dmg;
    e->hit = 4;
    if (e->hp <= 0) enemy_die(i, tw);
}

/* Mitte des Koerpers (fuer Treffer und Effekte) */
static void enemy_center(const Enemy *e, VECTOR *p)
{
    p->vx = e->x >> 4;
    p->vz = e->z >> 4;
    p->vy = e->y - ekinds[(int)e->kind].bar / 3;
}

/* ================================================================== Tuerme */

static int tower_range(const Tower *t) { return tkinds[(int)t->kind].range[(int)t->level]; }

static long dist2(const Tower *t, const Enemy *e)
{
    long dx = tile_wx(t->x) - (e->x >> 4), dz = tile_wz(t->y) - (e->z >> 4);
    return dx * dx + dz * dz;
}

static int can_target(const Tower *t, const Enemy *e)
{
    long r = tower_range(t), d;
    if (!e->alive) return 0;
    if (ekinds[(int)e->kind].fly && !tkinds[(int)t->kind].air) return 0;
    d = dist2(t, e);
    if (d > r * r) return 0;
    if (t->kind == T_MORTAR && d < (long)MORTAR_MIN * MORTAR_MIN) return 0;
    return 1;
}

/* Die lebenden Gegner, einmal je Schritt gesammelt (world_step). Die Tuerme durchsuchen nur
   diese Liste statt aller MAX_EN Plaetze: bei 30 Tuermen spart das viel Rechenzeit. Wer in
   diesem Schritt neu entsteht (Larven), kommt im naechsten dazu. */
static u_char live[MAX_EN];
static int    nlive;

static void live_collect(void)
{
    int i;
    nlive = 0;
    for (i = 0; i < MAX_EN; i++) if (en[i].alive) live[nlive++] = (u_char)i;
}

/* wie can_target, aber fuer alle Gegner der Liste: Werte des Turms nur einmal holen,
   grob mit dem Quadrat um die Reichweite vorsortieren, erst dann multiplizieren */
static int find_target(const Tower *t)
{
    int i, best = -1, air = tkinds[(int)t->kind].air, mortar = t->kind == T_MORTAR;
    long r = tower_range(t), r2 = r * r, wx = tile_wx(t->x), wz = tile_wz(t->y), bestv = 0, v;
    for (i = 0; i < nlive; i++) {
        const Enemy *e = &en[(int)live[i]];
        long dx, dz, d;
        if (!e->alive || (!air && ekinds[(int)e->kind].fly)) continue;
        dx = wx - (e->x >> 4);
        if (dx > r || dx < -r) continue;
        dz = wz - (e->z >> 4);
        if (dz > r || dz < -r) continue;
        d = dx * dx + dz * dz;
        if (d > r2 || (mortar && d < (long)MORTAR_MIN * MORTAR_MIN)) continue;
        switch (t->prio) {
        case P_FIRST:  v = -e->togo; break;
        case P_LAST:   v = e->togo; break;
        case P_STRONG: v = e->hp; break;
        default:       v = -d; break;
        }
        if (best < 0 || v > bestv) { best = live[i]; bestv = v; }
    }
    return best;
}

static int head_height(const Tower *t)
{
    return t->kind == T_TESLA ? BASE_H + 50 + t->level * 6 : BASE_H + 12;
}

static void fire_laser(int ti, int tg)
{
    Tower *t = &towers[ti];
    VECTOR a, b;
    static const u_char col[3][3] = { { 255, 80, 60 }, { 255, 120, 70 }, { 255, 200, 120 } };
    const u_char *c = col[(int)t->level];
    a.vx = tile_wx(t->x) + ((isin(t->yaw) * 52) >> 12);
    a.vz = tile_wz(t->y) + ((icos(t->yaw) * 52) >> 12);
    a.vy = -head_height(t);
    enemy_center(&en[tg], &b);
    beam_add(&a, &b, 5, c[0], c[1], c[2]);
    spark_add(b.vx, b.vy, b.vz, 0, 0, 0, 6, 34, c[0], c[1] / 2, c[2] / 2, 1, 0);
    t->flash = 3;
    sfx_some(&sndLaser, 2, 4, 0x1c00);
    enemy_damage(tg, tkinds[T_LASER].damage[(int)t->level], 0, ti);
}

static void fire_mortar(int ti, int tg)
{
    Tower *t = &towers[ti];
    Enemy *e = &en[tg];
    int i, tx, ty;
    long px, pz;
    for (i = 0; i < 12; i++) if (!shells[i].alive) break;
    if (i == 12) return;
    /* Vorhalt: dort, wo der Kaefer bei der Landung sein wird */
    px = (e->x + e->vx * SHELL_TIME) >> 4;
    pz = (e->z + e->vz * SHELL_TIME) >> 4;
    shells[i].alive = 1;
    shells[i].level = t->level;
    shells[i].tower = (short)ti;
    shells[i].t = 0;
    shells[i].x0 = tile_wx(t->x) + ((isin(t->yaw) * 30) >> 12);
    shells[i].z0 = tile_wz(t->y) + ((icos(t->yaw) * 30) >> 12);
    shells[i].y0 = -BASE_H - 44;
    shells[i].x1 = px; shells[i].z1 = pz;
    shells[i].y1 = world_tile(px, pz, &tx, &ty) ? tile_y(tx, ty) : PATH_D;
    t->flash = 6;
    smoke(shells[i].x0, shells[i].y0, shells[i].z0, 2, 22, 110);
    sfx_some(&sndMortar, 3, 6, 0x2800);
}

static void shell_explode(Shell *s)
{
    int i, lv = s->level, r = splash[lv];
    long rr = (long)r * r;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        long dx, dz;
        if (!e->alive || ekinds[(int)e->kind].fly) continue;
        dx = (e->x >> 4) - s->x1; dz = (e->z >> 4) - s->z1;
        if (dx * dx + dz * dz <= rr + (long)ekinds[(int)e->kind].radius * ekinds[(int)e->kind].radius)
            enemy_damage(i, tkinds[T_MORTAR].damage[lv], 0, s->tower);
    }
    spark_add(s->x1, s->y1 - 20, s->z1, 0, 0, 0, 14, r * 2 + 40, 255, 150, 60, 1, 0);
    burst(s->x1, s->y1 - 10, s->z1, 8, 30, 255, 190, 80);
    smoke(s->x1, s->y1 - 10, s->z1, 3, 34, 70);
    ring_add(s->x1, s->y1 - 3, s->z1, 10, r, 12, 255, 160, 70);
    sfx_some(&sndBoom, 4, 8, 0x2c00);
    s->alive = 0;
}

static void shells_update(void)
{
    int i;
    for (i = 0; i < 12; i++) {
        Shell *s = &shells[i];
        if (!s->alive) continue;
        if (++s->t >= SHELL_TIME) shell_explode(s);
    }
}

static void shell_pos(const Shell *s, int t, VECTOR *p)
{
    long dx = s->x1 - s->x0, dz = s->z1 - s->z0, h = 160 + isqrt(dx * dx + dz * dz) / 3;
    p->vx = s->x0 + (dx * t) / SHELL_TIME;
    p->vz = s->z0 + (dz * t) / SHELL_TIME;
    p->vy = s->y0 + ((s->y1 - s->y0) * t) / SHELL_TIME - (4 * h * t * (SHELL_TIME - t)) / (SHELL_TIME * SHELL_TIME);
}

static void fire_tesla(int ti, int tg)
{
    Tower *t = &towers[ti];
    Bolt *b;
    int i, j, best = 0, cur = tg, dmg = tkinds[T_TESLA].damage[(int)t->level];
    char hit[MAX_EN];
    for (i = 0; i < 6; i++) if (bolts[i].life < bolts[best].life) best = i;
    b = &bolts[best];
    b->p[0].vx = tile_wx(t->x);
    b->p[0].vz = tile_wz(t->y);
    b->p[0].vy = -head_height(t);
    b->n = 1;
    b->life = 10;
    for (i = 0; i < MAX_EN; i++) hit[i] = 0;
    for (j = 0; j <= teslaJumps[(int)t->level] && cur >= 0; j++) {
        long bd = (long)JUMP_RANGE * JUMP_RANGE;
        int next = -1;
        VECTOR c;
        enemy_center(&en[cur], &c);
        b->p[b->n++] = c;
        hit[cur] = 1;
        spark_add(c.vx, c.vy, c.vz, 0, 0, 0, 8, 40, 140, 170, 255, 1, 0);
        enemy_damage(cur, dmg, 0, ti);
        /* weiter zum naechsten Kaefer in der Naehe, der noch nicht getroffen wurde */
        for (i = 0; i < MAX_EN; i++) {
            long dx, dz, d;
            if (!en[i].alive || hit[i]) continue;
            dx = (en[i].x >> 4) - c.vx; dz = (en[i].z >> 4) - c.vz;
            d = dx * dx + dz * dz;
            if (d < bd) { bd = d; next = i; }
        }
        cur = next;
        dmg = (dmg * 3) / 4;
        if (b->n >= 7) break;
    }
    t->flash = 4;
    sfx_some(&sndTesla, 5, 10, 0x2400);
}

static void pulse_cryo(int ti)
{
    Tower *t = &towers[ti];
    int i, any = 0, lv = t->level;
    long r = tower_range(t);
    /* ohne Gegner in Reichweite laeuft das jeden Schritt: darum nur die lebenden durchsuchen */
    for (i = 0; i < nlive; i++) {
        Enemy *e = &en[(int)live[i]];
        if (!e->alive || ekinds[(int)e->kind].fly || dist2(t, e) > r * r) continue;
        any = 1;
        e->slow = SLOW_TIME;
        if (e->slowPct > cryoSlow[lv]) e->slowPct = cryoSlow[lv];
        enemy_damage(live[i], tkinds[T_CRYO].damage[lv], 1, ti);
    }
    if (!any) return;
    ring_add(tile_wx(t->x), -2, tile_wz(t->y), 30, (int)r, 18, 150, 220, 255);
    t->flash = 8;
    t->cool = tkinds[T_CRYO].reload[lv];
    sfx_some(&sndCryo, 5, 20, 0x1800);
}

static void tower_step(int ti)
{
    Tower *t = &towers[ti];
    int tg, want, diff;
    if (t->drop > 0) { t->drop -= 8; if (t->drop < 0) t->drop = 0; return; }
    if (t->flash) t->flash--;
    if (t->cool > 0) t->cool--;
    if (t->kind == T_CRYO) {
        t->yaw = (short)((t->yaw + 20) & 4095);
        if (t->cool <= 0) pulse_cryo(ti);
        return;
    }
    tg = t->target;
    if (tg >= 0 && !can_target(t, &en[tg])) tg = -1;
    if (tg < 0 || ((frame + ti) & 7) == 0) tg = find_target(t);   /* Ziel regelmaessig neu waehlen */
    t->target = (short)tg;
    if (tg < 0) return;
    want = r3d_atan2((int)((en[tg].x >> 4) - tile_wx(t->x)), (int)((en[tg].z >> 4) - tile_wz(t->y)));
    diff = r3d_angle_diff(want, t->yaw);
    t->yaw = (short)((t->yaw + (t->kind == T_MORTAR ? diff / 6 : diff / 2)) & 4095);
    if (t->cool > 0 || iabs(diff) > 600) return;
    t->cool = tkinds[(int)t->kind].reload[(int)t->level];
    if (t->kind == T_LASER) fire_laser(ti, tg);
    else if (t->kind == T_MORTAR) fire_mortar(ti, tg);
    else fire_tesla(ti, tg);
}

static int tower_build(int kind, int x, int y, int level)
{
    int i;
    Tower *t;
    for (i = 0; i < MAX_TW; i++) if (!towers[i].alive) break;
    if (i == MAX_TW) return -1;
    t = &towers[i];
    t->alive = 1; t->kind = (char)kind; t->level = (char)level; t->x = (char)x; t->y = (char)y;
    t->prio = P_FIRST; t->cool = 20; t->yaw = (short)rnd(4096); t->target = -1;
    t->spent = tkinds[kind].cost[0]; t->kills = 0; t->drop = 160; t->flash = 0;
    towerAt[y][x] = (signed char)i;
    return i;
}

/* ================================================================== Wellen */

static int kind_of(char c)
{
    int k;
    for (k = 0; k < E_COUNT; k++) if (ekinds[k].letter == c) return k;
    return -1;
}

/* "6K - 2P" -> Warteschlange der Welle. Mit counts wird nur gezaehlt (je Art), die
   Warteschlange bleibt dann, wie sie ist (Vorschau waehrend einer laufenden Welle) */
static void wave_parse(const char *s, int *counts)
{
    int k;
    if (counts) for (k = 0; k < E_COUNT; k++) counts[k] = 0;
    else qLen = 0;
    while (*s) {
        int n = 1;
        if (*s == '-') { if (!counts && qLen) queue[qLen - 1].gap += 120; s++; continue; }
        if (*s >= '0' && *s <= '9') { n = 0; while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0'); }
        k = kind_of(*s);
        if (*s) s++;
        if (k < 0) continue;
        if (counts) { counts[k] += n; continue; }
        while (n-- > 0 && qLen < (int)(sizeof queue / sizeof queue[0])) {
            queue[qLen].kind = (char)k;
            queue[qLen].gap = ekinds[k].gap;
            qLen++;
        }
    }
}

static int is_last_wave(int idx) { return idx == maps[mapIndex].nwaves - 1; }

static char bannerLine[2][28];
static int  bannerTime;

static void banner(const char *a, const char *b, int value)
{
    int i, n;
    for (i = 0; i < 26 && a[i]; i++) bannerLine[0][i] = a[i];
    bannerLine[0][i] = 0;
    for (i = 0; i < 20 && b && b[i]; i++) bannerLine[1][i] = b[i];
    n = i;
    if (value > 0) {
        char d[6];
        int k = 0;
        bannerLine[1][n++] = '+';
        do { d[k++] = (char)('0' + value % 10); value /= 10; } while (value && k < 5);
        while (k) bannerLine[1][n++] = d[--k];
    }
    bannerLine[1][n] = 0;
    bannerTime = 120;
}

static void wave_start(void)
{
    const MapDef *m = &maps[mapIndex];
    char line[12] = "WELLE ";
    int n = 6, w = waveIdx + 1;
    wave_parse(m->waves[waveIdx], 0);
    hpScale = ((m->hpBase + m->hpStep * waveIdx) * diffHp[difficulty]) / 100;
    if (demo) hpScale = 100 + waveIdx * 10;
    phase = P_WAVE;
    qPos = 0;
    qTimer = 0;
    if (demo) return;
    if (w >= 10) line[n++] = (char)('0' + w / 10);
    line[n++] = (char)('0' + w % 10);
    line[n] = 0;
    banner(line, is_last_wave(waveIdx) ? "DIE LETZTE WELLE" : 0, 0);
    sfx(&sndWave);
    if (is_last_wave(waveIdx)) music(2);
}

static void victory_or_next(void);

static void wave_step(void)
{
    if (phase == P_DONE) return;
    if (phase == P_WAIT) {
        if (--countdown <= 0) wave_start();
        return;
    }
    if (qPos < qLen) {
        if (qTimer > 0) { qTimer--; return; }
        if (queue[qPos].kind == E_BRECHER && !demo) {
            banner("DER BRECHER KOMMT!", "ZIELT AUF IHN", 0);
            sfx(&sndBoss);
            music(2);
            shake = 30;
        }
        enemy_spawn(queue[qPos].kind, spawnTurn, 0);
        if (nspawn > 1) spawnTurn ^= 1;
        qTimer = queue[qPos].gap;
        qPos++;
        return;
    }
    if (enemy_alive_count() == 0) victory_or_next();
}

static void victory_or_next(void)
{
    const MapDef *m = &maps[mapIndex];
    int bonus = 10 + 2 * (waveIdx + 1);
    if (demo) {
        waveIdx = (waveIdx + 1) % 6;
        phase = P_WAIT;
        countdown = 90;
        return;
    }
    money += bonus;
    waveIdx++;
    if (waveIdx >= m->nwaves) {
        phase = P_DONE;
        endTimer = 100;
        banner("ALLE WELLEN ABGEWEHRT", 0, 0);
        return;
    }
    phase = P_WAIT;
    countdown = WAVE_PAUSE;
    banner("WELLE GESCHAFFT", "GELD ", bonus);
    sfx(&sndCoin);
    if (!is_last_wave(waveIdx)) music(1);
}

/* ================================================================== Karte starten */

static void world_clear(void)
{
    int i, x, y;
    for (i = 0; i < MAX_EN; i++) en[i].alive = 0;
    for (i = 0; i < MAX_TW; i++) towers[i].alive = 0;
    for (i = 0; i < 12; i++) shells[i].alive = 0;
    for (i = 0; i < 64; i++) sparks[i].life = 0;
    for (i = 0; i < 16; i++) beams[i].life = 0;
    for (i = 0; i < 6; i++) bolts[i].life = 0;
    for (i = 0; i < 10; i++) { rings[i].life = 0; pops[i].t = 60; }
    for (i = 0; i < 24; i++) scraps[i].life = 0;
    for (y = 0; y < MAP_H; y++) for (x = 0; x < MAP_W; x++) towerAt[y][x] = -1;
}

static void map_load(int index)
{
    const MapDef *m = &maps[index];
    int x, y;
    mapIndex = index;
    nspawn = 0;
    coreX = coreY = 0;
    coreHp = CORE_HP;
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            int g = G_PAD;
            switch (m->rows[y][x]) {
            case '=': g = G_PATH; break;
            case '#': g = G_ROCK; break;
            case '^': g = G_HIGH; break;
            case '*': g = G_CRYSTAL; break;
            case 'S': case 'T':
                g = G_SPAWN;
                if (nspawn < 2) { spawnX[nspawn] = x; spawnY[nspawn] = y; nspawn++; }
                break;
            case 'K': g = G_CORE; coreX = x; coreY = y; break;
            }
            ground[y][x] = (u_char)g;
        }
    }
    path_build();
    world_clear();
    board_build();
}

static void game_start(int index)
{
    map_load(index);
    demo = 0;
    money = maps[index].money + diffMoney[difficulty];
    coreHp = CORE_HP;
    waveIdx = 0;
    kills = 0;
    phase = P_WAIT;
    countdown = FIRST_WAIT;
    spawnTurn = 0;
    mode = M_CURSOR;
    fast = 0;
    showAll = 0;
    endTimer = 0;
    bannerTime = 0;
    curX = MAP_W / 2; curY = MAP_H / 2;
    music(1);
    set_state(S_PLAY);
}

static void demo_start(void)
{
    int i;
    map_load(0);
    demo = 1;
    for (i = 0; i < (int)(sizeof demoTowers / sizeof demoTowers[0]); i++) {
        int t = tower_build(demoTowers[i].kind, demoTowers[i].x, demoTowers[i].y, demoTowers[i].level);
        if (t >= 0) towers[t].drop = 0;
    }
    waveIdx = 0;
    phase = P_WAIT;
    countdown = 60;
    spawnTurn = 0;
}

static int stars_for(int core)
{
    return core >= CORE_HP - 2 ? 3 : core >= CORE_HP / 2 ? 2 : 1;
}

static void game_end(int res)
{
    result = res;
    newStars = res == 1 ? stars_for(coreHp) : 0;
    cardState = 0;
    if (res == 1) {
        sfx(&sndWin);
        if (newStars > save.stars[mapIndex]) {
            save.stars[mapIndex] = (u_char)newStars;
            save.diff = (u_char)difficulty;
            cardState = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
            if (cardState == CARD_OK) cardState = 1;
        }
    } else sfx(&sndLose);
    music(0);
    set_state(S_END);
}

/* ================================================================== Kamera */

static int  camYaw, camYawGoal, zoom = 1;
static long camX, camZ;
static const short zoomDist[3] = { 620, 880, 1220 };
static const short zoomHgt[3]  = { 700, 980, 1380 };

static void camera_follow(long x, long z, int k)
{
    camX += (x - camX) / k;
    camZ += (z - camZ) / k;
}

static void camera_apply(void)
{
    VECTOR eye, at;
    int dist, hgt, diff = r3d_angle_diff(camYawGoal, camYaw);
    if (state == S_TITLE || state == S_HELP) { dist = 1500; hgt = 1250; }
    else if (state == S_BRIEF || state == S_END) { dist = 1300; hgt = 1450; }
    else { dist = zoomDist[zoom]; hgt = zoomHgt[zoom]; }
    camYaw = (camYaw + (diff / 5 ? diff / 5 : diff)) & 4095;
    at.vx = camX; at.vy = 0; at.vz = camZ;
    if (shake) {
        at.vx += (isin(frame * 1300) * shake) >> 11;
        at.vy += (isin(frame * 1700) * shake) >> 12;
    }
    eye.vx = at.vx - ((isin(camYaw) * dist) >> 12);
    eye.vy = at.vy - hgt;
    eye.vz = at.vz - ((icos(camYaw) * dist) >> 12);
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
        sfx_some(&sndMove, 1, 3, 0x1400);
    }
}

/* ================================================================== Bauen und Menues */

static int upgrade_cost(const Tower *t) { return t->level < 2 ? tkinds[(int)t->kind].cost[t->level + 1] : 0; }
static int sell_value(const Tower *t) { return (t->spent * 7) / 10; }

static void build_here(void)
{
    const TowerKind *k = &tkinds[buildSel];
    int t;
    if (money < k->cost[0]) { sfx(&sndDeny); return; }
    t = tower_build(buildSel, curX, curY, 0);
    if (t < 0) { sfx(&sndDeny); return; }
    money -= k->cost[0];
    sfx(&sndBuild);
    smoke(tile_wx(curX), -6, tile_wz(curY), 5, 30, 120);
    ring_add(tile_wx(curX), -2, tile_wz(curY), 20, 90, 14, 200, 210, 230);
    mode = M_CURSOR;
}

static void tower_upgrade(int i)
{
    Tower *t = &towers[i];
    int cost = upgrade_cost(t);
    if (t->level >= 2 || money < cost) { sfx(&sndDeny); return; }
    money -= cost;
    t->spent += cost;
    t->level++;
    t->drop = 80;
    sfx(&sndUpgrade);
    burst(tile_wx(t->x), -BASE_H - 30, tile_wz(t->y), 10, 22, 160, 230, 255);
    ring_add(tile_wx(t->x), -2, tile_wz(t->y), 20, tower_range(t), 16, 140, 230, 255);
}

static void tower_sell(int i)
{
    Tower *t = &towers[i];
    int v = sell_value(t);
    money += v;
    towerAt[(int)t->y][(int)t->x] = -1;
    t->alive = 0;
    sfx(&sndSell);
    pop_add(tile_wx(t->x), -BASE_H - 40, tile_wz(t->y), v, 0);
    smoke(tile_wx(t->x), -10, tile_wz(t->y), 5, 30, 120);
    mode = M_CURSOR;
}

static void world_step(void)
{
    int i;
    wave_step();
    for (i = 0; i < MAX_EN; i++) if (en[i].alive) enemy_step(&en[i]);
    live_collect();
    for (i = 0; i < MAX_TW; i++) if (towers[i].alive) tower_step(i);
    shells_update();
    effects_update();
    if (bannerTime) bannerTime--;
}

static void update_play(void)
{
    int i, steps;
    if (pad_pressed(0, PADstart) && endTimer == 0 && coreHp > 0) { sfx(&sndSelect); set_state(S_PAUSE); return; }
    if (pad_pressed(0, PADL1)) camYawGoal = (camYawGoal + 1024) & 4095;
    if (pad_pressed(0, PADR1)) camYawGoal = (camYawGoal - 1024) & 4095;
    if (pad_pressed(0, PADL2) && zoom < 2) zoom++;
    if (pad_pressed(0, PADR2) && zoom > 0) zoom--;
    if (pad_pressed(0, PADselect)) showAll ^= 1;
    if (pad_pressed(0, PADRleft)) { fast ^= 1; sfx(&sndMove); }

    if (mode == M_CURSOR) {
        cursor_input();
        if (pad_pressed(0, PADRdown)) {
            if (towerAt[curY][curX] >= 0) { mode = M_TOWER; towerSel = 0; sellArm = 0; sfx(&sndSelect); }
            else if (ground[curY][curX] == G_PAD && phase != P_DONE) { mode = M_BUILD; sfx(&sndSelect); }
            else sfx(&sndDeny);
        }
        if (pad_pressed(0, PADRup) && phase == P_WAIT) {
            int bonus = countdown / 60;
            if (bonus > 0) { money += bonus; pop_add(tile_wx(curX), -120, tile_wz(curY), bonus, 0); sfx(&sndCoin); }
            wave_start();
        }
    } else if (mode == M_BUILD) {
        if (pad_repeat(0, PADLup))   { buildSel = (buildSel + T_COUNT - 1) % T_COUNT; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { buildSel = (buildSel + 1) % T_COUNT; sfx(&sndMove); }
        if (pad_pressed(0, PADRdown)) build_here();
        if (pad_pressed(0, PADRright)) { mode = M_CURSOR; sfx(&sndBack); }
    } else {
        int ti = towerAt[curY][curX];
        Tower *t = ti >= 0 ? &towers[ti] : 0;
        if (!t) mode = M_CURSOR;
        else {
            if (pad_repeat(0, PADLup))   { towerSel = (towerSel + 2) % 3; sellArm = 0; sfx(&sndMove); }
            if (pad_repeat(0, PADLdown)) { towerSel = (towerSel + 1) % 3; sellArm = 0; sfx(&sndMove); }
            if (towerSel == 2 && (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright))) {
                t->prio = (char)((t->prio + (pad_pressed(0, PADLleft) ? 3 : 1)) & 3);
                t->target = -1;
                sfx(&sndMove);
            }
            if (pad_pressed(0, PADRdown)) {
                if (towerSel == 0) tower_upgrade(ti);
                else if (towerSel == 1) { if (sellArm) tower_sell(ti); else { sellArm = 1; sfx(&sndMove); } }
                else { t->prio = (char)((t->prio + 1) & 3); t->target = -1; sfx(&sndMove); }
            }
            if (pad_pressed(0, PADRright)) { mode = M_CURSOR; sfx(&sndBack); }
        }
    }

    steps = fast ? 2 : 1;
    for (i = 0; i < steps; i++) world_step();
    camera_follow(tile_wx(curX), tile_wz(curY), 6);

    if (coreHp <= 0 && endTimer == 0) {
        endTimer = 150;
        phase = P_DONE;
        for (i = 0; i < 4; i++) burst(tile_wx(coreX), -60, tile_wz(coreY), 8, 40, 255, 120 + i * 30, 60);
        smoke(tile_wx(coreX), -40, tile_wz(coreY), 6, 40, 60);
        sfx(&sndBoom);
        shake = 40;
        banner("DER KERN IST ZERSTOERT", 0, 0);
    }
    if (endTimer && --endTimer == 0) game_end(coreHp > 0 ? 1 : 2);
}

/* ---- Titel, Pause, Ende */

static MenuItem titleItems[] = {
    { "STARTEN" },
    { "KARTE", &mapChoice, 1, 1, 0 },
    { "GEGNER", &difficulty, 0, 2, diffNames },
    { "ANLEITUNG" },
};
static const char *onOff[2] = { "AUS", "AN" };
static int pauseMusic = 1;
static const MenuItem pauseItems[] = {
    { "WEITER" },
    { "NEU STARTEN" },
    { "AUFGEBEN" },
    { "MUSIK", &pauseMusic, 0, 1, onOff },
};
static Menu titleMenu, pauseMenu;

static int unlocked(void)
{
    int i;
    for (i = 0; i < MAP_COUNT - 1; i++) if (!save.stars[i]) break;
    return i + 1;
}

static void update_title(void)
{
    int c;
    camYawGoal = (camYawGoal + 2) & 4095;
    camera_follow(0, 0, 30);
    world_step();
    if (state == S_HELP) {
        if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); if (++helpPage > 2) { helpPage = 0; set_state(S_TITLE); } }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); helpPage = 0; set_state(S_TITLE); }
        return;
    }
    titleItems[1].max = unlocked();
    if (mapChoice > titleItems[1].max) mapChoice = titleItems[1].max;
    c = menu_update(&titleMenu);
    if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
    if (c == 0 || c == 1) {
        sfx(&sndSelect);
        if (c == 0) mapChoice = unlocked() > MAP_COUNT ? MAP_COUNT : unlocked();
        map_load(mapChoice - 1);
        demo = 0;
        camYawGoal = 0;
        set_state(S_BRIEF);
    }
    if (c == 3) { sfx(&sndSelect); helpPage = 0; set_state(S_HELP); }
}

static void update_brief(void)
{
    camYawGoal = (camYawGoal + 1) & 4095;
    camera_follow(0, 0, 20);
    if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); camYawGoal = 0; game_start(mapIndex); }
    if (pad_pressed(0, PADRright)) { sfx(&sndBack); demo_start(); set_state(S_TITLE); }
}

static void update_pause(void)
{
    int c = menu_update(&pauseMenu);
    if (pauseMenu.moved) sfx(&sndMove);
    if (pauseMenu.changed) {
        sfx(&sndMove);
        musicOn = pauseMusic;
        if (!musicOn) music_stop();
        else { int w = musicPlaying; musicPlaying = -1; music(w < 0 ? 1 : w); }
    }
    if (c == 0 || c == MENU_BACK || pad_pressed(0, PADstart)) { sfx(&sndBack); set_state(S_PLAY); }
    if (c == 1) { sfx(&sndSelect); game_start(mapIndex); }
    if (c == 2) { sfx(&sndBack); game_end(2); }
}

static void update_end(void)
{
    camYawGoal = (camYawGoal + 1) & 4095;
    camera_follow(0, 0, 20);
    effects_update();
    if (stateTime < 40) return;
    if (pad_pressed(0, PADRdown)) {
        sfx(&sndSelect);
        if (result == 1 && mapIndex + 1 < MAP_COUNT) { map_load(mapIndex + 1); set_state(S_BRIEF); }
        else if (result == 2) { map_load(mapIndex); set_state(S_BRIEF); }
        else { demo_start(); set_state(S_TITLE); }
    }
    if (pad_pressed(0, PADRright)) { sfx(&sndBack); demo_start(); set_state(S_TITLE); }
}

static void update(void)
{
    frame++;
    stateTime++;
    switch (state) {
    case S_TITLE: case S_HELP: music(0); update_title(); break;
    case S_BRIEF: update_brief(); break;
    case S_PLAY:  update_play(); break;
    case S_PAUSE: update_pause(); break;
    default:      update_end(); break;
    }
}

/* ================================================================== Zeichnen */

/* Lichtfleck, additiv gemischt (wie r3d_billboard, aber halbtransparent) */
static void glow(const VECTOR *p, int size, int r, int g, int b)
{
    int sx, sy, w, z = r3d_project(p, &sx, &sy);
    POLY_FT4 *q;
    if (z < 40) return;
    w = (size * r3d_projection()) / z;
    if (w < 2) w = 2;
    if (w > 240) return;
    if (sx + w / 2 < 0 || sx - w / 2 >= GFX_SCREEN_W || sy + w / 2 < 0 || sy - w / 2 >= GFX_SCREEN_H) return;
    q = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!q) return;
    setPolyFT4(q);
    setXYWH(q, sx - w / 2, sy - w / 2, w, w);
    setUVWH(q, glowTex.u, glowTex.v, glowTex.w - 1, glowTex.h - 1);
    q->tpage = glowPage;
    q->clut = glowTex.clut;
    setRGB0(q, r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
    setSemiTrans(q, 1);
    addPrim(gfx_ot() + r3d_ot_index(z), q);
}

/* Kreis aus Linien auf dem Boden; dash: nur jedes zweite Stueck, dreht sich */
static void ring_draw(long x, long y, long z, int r, int segs, int cr, int cg, int cb, int dash)
{
    int i, a0, a1;
    VECTOR a, b;
    for (i = 0; i < segs; i++) {
        if (dash && (i & 1)) continue;
        a0 = (i * 4096) / segs + (dash ? frame * 6 : 0);
        a1 = ((i + 1) * 4096) / segs + (dash ? frame * 6 : 0);
        a.vx = x + ((isin(a0) * r) >> 12); a.vy = y; a.vz = z + ((icos(a0) * r) >> 12);
        b.vx = x + ((isin(a1) * r) >> 12); b.vy = y; b.vz = z + ((icos(a1) * r) >> 12);
        r3d_line(&a, &b, (u_char)cr, (u_char)cg, (u_char)cb);
    }
}

static void range_ring(int x, int y, int r, int cr, int cg, int cb)
{
    ring_draw(tile_wx(x), -3, tile_wz(y), r, r > 300 ? 40 : 32, cr, cg, cb, 1);
}

static void draw_towers(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    rot.vx = rot.vz = 0;
    for (i = 0; i < MAX_TW; i++) {
        Tower *t = &towers[i];
        if (!t->alive) continue;
        pos.vx = tile_wx(t->x); pos.vz = tile_wz(t->y); pos.vy = 0;
        rot.vy = 0;
        r3d_draw_mesh(&meshBase, &pos, &rot);
        pos.vy = -BASE_H - t->drop;
        if (t->flash && t->kind != T_CRYO) {
            /* Rueckstoss: der Kopf zuckt nach hinten */
            pos.vx -= (isin(t->yaw) * t->flash * 2) >> 12;
            pos.vz -= (icos(t->yaw) * t->flash * 2) >> 12;
        }
        rot.vy = t->yaw;
        r3d_draw_mesh(&meshHead[(int)t->kind][(int)t->level], &pos, &rot);
        if (t->flash && t->kind != T_MORTAR) {
            VECTOR g;
            g.vx = tile_wx(t->x); g.vz = tile_wz(t->y); g.vy = -head_height(t) - 6;
            if (t->kind == T_LASER) {
                g.vx += (isin(t->yaw) * 54) >> 12;
                g.vz += (icos(t->yaw) * 54) >> 12;
                glow(&g, 40, 255, 90, 60);
            } else if (t->kind == T_TESLA) glow(&g, 70, 120, 150, 255);
            else glow(&g, 60 + t->flash * 6, 70, 130, 200);
        }
    }
}

static void draw_enemies(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    rot.vx = rot.vz = 0;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        const EnemyKind *k = &ekinds[(int)e->kind];
        if (!e->alive) continue;
        pos.vx = e->x >> 4; pos.vz = e->z >> 4; pos.vy = e->y;
        if (k->fly) {
            int tx, ty;
            VECTOR s;
            pos.vy += (isin(frame * 60 + i * 500) * 8) >> 12;
            s = pos;
            s.vy = world_tile(pos.vx, pos.vz, &tx, &ty) ? tile_y(tx, ty) : PATH_D;
            r3d_shadow(&s, 28, 70);
        }
        rot.vy = e->yaw;
        rot.vx = e->hit ? -60 : 0;
        r3d_draw_mesh_frame(&meshEnemy[(int)e->kind], e->frame, &pos, &rot);
        if (e->hit) {
            VECTOR g;
            enemy_center(e, &g);
            glow(&g, 30 + k->radius, 140, 120, 90);
        }
        if (e->slow > 0) {
            VECTOR g = pos;
            g.vy -= 4;
            glow(&g, k->radius * 3, 40, 90, 130);
        }
    }
}

static void draw_effects(void)
{
    int i, j;
    VECTOR pos;
    for (i = 0; i < 12; i++) {
        if (!shells[i].alive) continue;
        shell_pos(&shells[i], shells[i].t, &pos);
        glow(&pos, 36, 255, 170, 80);
        r3d_billboard(&puffTex, &pos, 14, 60, 60, 60);
    }
    for (i = 0; i < 24; i++) {
        Scrap *s = &scraps[i];
        if (s->life <= 0) continue;
        pos.vx = s->x >> 4; pos.vy = s->y >> 4; pos.vz = s->z >> 4;
        r3d_draw_mesh(&meshScrap, &pos, &s->rot);
    }
    for (i = 0; i < 64; i++) {
        Spark *s = &sparks[i];
        int k, sz;
        if (s->life <= 0) continue;
        pos.vx = s->x >> 4; pos.vy = s->y >> 4; pos.vz = s->z >> 4;
        k = (s->life * 256) / s->max;
        if (s->light) {
            sz = s->size;
            glow(&pos, sz, (s->r * k) >> 8, (s->g * k) >> 8, (s->b * k) >> 8);
        } else {
            sz = s->size + ((s->max - s->life) * s->size) / (s->max * 2);
            if (s->life < 8) sz = (sz * s->life) / 8;
            r3d_billboard(&puffTex, &pos, sz, s->r / 2, s->g / 2, s->b / 2);
        }
    }
    for (i = 0; i < 16; i++) {
        Beam *b = &beams[i];
        VECTOR a2, b2;
        if (b->life <= 0) continue;
        r3d_line(&b->a, &b->b, b->r, b->g, b->bl);
        a2 = b->a; b2 = b->b;
        a2.vy -= 2; b2.vy -= 2;
        r3d_line(&a2, &b2, 255, 230, 220);
    }
    /* Blitze: jedes Stueck in drei Teile, die Knicke zittern jedes Bild neu */
    for (i = 0; i < 6; i++) {
        Bolt *b = &bolts[i];
        if (b->life <= 0) continue;
        for (j = 0; j + 1 < b->n; j++) {
            VECTOR p0 = b->p[j], p1, p2, p3 = b->p[j + 1];
            p1.vx = p0.vx + (p3.vx - p0.vx) / 3 + rnd(31) - 15;
            p1.vy = p0.vy + (p3.vy - p0.vy) / 3 + rnd(31) - 15;
            p1.vz = p0.vz + (p3.vz - p0.vz) / 3 + rnd(31) - 15;
            p2.vx = p0.vx + (p3.vx - p0.vx) * 2 / 3 + rnd(31) - 15;
            p2.vy = p0.vy + (p3.vy - p0.vy) * 2 / 3 + rnd(31) - 15;
            p2.vz = p0.vz + (p3.vz - p0.vz) * 2 / 3 + rnd(31) - 15;
            r3d_line(&p0, &p1, 200, 220, 255);
            r3d_line(&p1, &p2, 255, 255, 255);
            r3d_line(&p2, &p3, 160, 190, 255);
        }
        glow(&b->p[0], 60, 90, 120, 220);
    }
    for (i = 0; i < 10; i++) {
        Ring *r = &rings[i];
        int rad, k;
        if (r->life <= 0) continue;
        k = (r->life * 256) / r->max;
        rad = r->r1 - ((r->r1 - r->r0) * r->life) / r->max;
        ring_draw(r->x, r->y, r->z, rad, 24, (r->r * k) >> 8, (r->g * k) >> 8, (r->b * k) >> 8, 0);
    }
}

static void draw_world(void)
{
    VECTOR pos;
    SVECTOR rot;
    int i;
    board_colors();
    rot.vx = rot.vy = rot.vz = 0;
    pos.vx = pos.vy = pos.vz = 0;
    r3d_draw_mesh(&board, &pos, &rot);
    for (i = 0; i < ndecos; i++) {
        rot.vy = decos[i].rot;
        r3d_draw_mesh(decos[i].mesh, &decos[i].pos, &rot);
    }
    /* der Kern: Plattform, darueber schwebt der Kristall; zerstoert faellt er herunter */
    pos.vx = tile_wx(coreX); pos.vz = tile_wz(coreY); pos.vy = PATH_D;
    rot.vy = 0;
    r3d_draw_mesh(&meshCore, &pos, &rot);
    if (coreHp > 0 || demo || endTimer > 120) {
        int heal = demo ? CORE_HP : coreHp;
        pos.vy = PATH_D - 62 + ((isin(frame * 40) * 8) >> 12);
        rot.vy = (frame * 20) & 4095;
        r3d_draw_mesh(&meshCrystal, &pos, &rot);
        glow(&pos, 130 + ((isin(frame * 70) * 20) >> 12), coreFlash ? 200 : 40 + (CORE_HP - heal) * 6,
             coreFlash ? 40 : 60 + heal * 4, coreFlash ? 30 : 60 + heal * 5);
    }
    draw_towers();
    draw_enemies();
    draw_effects();

    if (state == S_PLAY || state == S_PAUSE) {
        int ti = towerAt[curY][curX];
        /* Reichweiten: am Cursor, beim Bauen die des gewaehlten Turms, mit SELECT alle */
        if (showAll)
            for (i = 0; i < MAX_TW; i++) if (towers[i].alive && i != ti) range_ring(towers[i].x, towers[i].y, tower_range(&towers[i]), 50, 80, 100);
        if (mode == M_BUILD) {
            int ok = money >= tkinds[buildSel].cost[0];
            range_ring(curX, curY, tkinds[buildSel].range[0], ok ? 120 : 255, ok ? 255 : 90, ok ? 150 : 80);
        } else if (ti >= 0) {
            Tower *t = &towers[ti];
            range_ring(curX, curY, tower_range(t), 120, 220, 255);
            if (mode == M_TOWER && towerSel == 0 && t->level < 2)
                ring_draw(tile_wx(curX), -3, tile_wz(curY), tkinds[(int)t->kind].range[t->level + 1], 40, 60, 120, 160, 0);
        }
        /* Cursor: goldene Spitze ueber dem Feld */
        pos.vx = tile_wx(curX); pos.vz = tile_wz(curY);
        pos.vy = tile_y(curX, curY) - (ti >= 0 ? 150 : 70) - ((isin(frame * 60) * 10) >> 12);
        rot.vy = (frame * 24) & 4095;
        r3d_draw_mesh(&meshCursor, &pos, &rot);
    }
}

/* Zahl als Sprite-Ziffern (Geld gold, Schaden rot), x = Mitte */
static void draw_number(int x, int y, int value, int red)
{
    char d[5];
    int n = 0, i;
    if (value < 0) value = 0;
    do { d[n++] = (char)(value % 10); value /= 10; } while (value && n < 5);
    x -= ((n + 1) * 8) / 2;
    gfx_sprite_part(&digitTex, x, y, red ? 88 : 80, red ? 10 : 0, 8, 10, 9);
    x += 8;
    for (i = n - 1; i >= 0; i--, x += 8)
        gfx_sprite_part(&digitTex, x, y, d[i] * 8, red ? 10 : 0, 8, 10, 9);
}

static void draw_overlays(void)
{
    int i, sx, sy;
    if (state != S_PLAY && state != S_PAUSE) return;
    /* Lebensleisten ueber angeschlagenen Kaefern */
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &en[i];
        const EnemyKind *k = &ekinds[(int)e->kind];
        VECTOR p;
        int w;
        if (!e->alive || e->hp >= e->maxhp) continue;
        p.vx = e->x >> 4; p.vy = e->y - k->bar; p.vz = e->z >> 4;
        if (r3d_project(&p, &sx, &sy) <= 0) continue;
        w = e->kind == E_BRECHER ? 40 : 18;
        hud_bar(sx - w / 2, sy, w, 3, e->hp, e->maxhp, e->slow ? 120 : 255, e->slow ? 200 : 90, e->slow ? 255 : 60, 10);
    }
    for (i = 0; i < 10; i++) {
        VECTOR p;
        if (pops[i].t >= 50) continue;
        p.vx = pops[i].x; p.vy = pops[i].y - pops[i].t; p.vz = pops[i].z;
        if (r3d_project(&p, &sx, &sy) > 0) draw_number(sx, sy - 8, pops[i].value, pops[i].red);
    }
}

static void center(int stream, const char *s, int cols)
{
    int n = 0, i;
    while (s[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", s);
}

/* Zahl mit Leerzeichen auf feste Breite */
static void put_num(int stream, int v, int width)
{
    int n = 1, t = v;
    while (t >= 10) { t /= 10; n++; }
    FntPrint(stream, "%d", v);
    while (n++ < width) FntPrint(stream, " ");
}

static void symbol(int index, int x, int y) { gfx_sprite_part(&symTex, x, y, index * 16, 0, 16, 16, 2); }

static void stars_draw(int x, int y, int n)
{
    int i;
    for (i = 0; i < 3; i++) symbol(i < n ? 4 : 5, x + i * 18, y);
}

/* Wellen-Vorschau: "8 KRABBLER 2 PANZER" */
static void wave_preview(int stream, int idx)
{
    int counts[E_COUNT], k, n = 0;
    wave_parse(maps[mapIndex].waves[idx], counts);
    for (k = 0; k < E_COUNT; k++) {
        if (!counts[k]) continue;
        if (n++ == 2) { FntPrint(stream, " ..."); break; }
        FntPrint(stream, " %d %s", counts[k], ekinds[k].name);
    }
    FntPrint(stream, "\n");
}

static void print_range(int stream, int r)
{
    int t = (r * 10) / TILE;
    FntPrint(stream, "%d.%d", t / 10, t % 10);
}

static void draw_info(void)
{
    int ti = towerAt[curY][curX], g = ground[curY][curX];
    hud_panel(8, 196, 304, 38, 6);
    if (mode == M_BUILD) {
        const TowerKind *k = &tkinds[buildSel];
        FntPrint(txtInfo, "%s\n%s\n", k->name, k->note);
        FntPrint(txtInfo, "SCHADEN %d  REICHWEITE ", k->damage[0]);
        print_range(txtInfo, k->range[0]);
        FntPrint(txtInfo, "\n%s\n", money >= k->cost[0] ? "X BAUEN   KREIS ZURUECK" : "ZU WENIG GELD");
        return;
    }
    if (ti >= 0) {
        Tower *t = &towers[ti];
        const TowerKind *k = &tkinds[(int)t->kind];
        FntPrint(txtInfo, "%s STUFE %d  ZIEL %s\n", k->name, t->level + 1, prioName[(int)t->prio]);
        FntPrint(txtInfo, "SCHADEN %d  RW ", k->damage[(int)t->level]);
        print_range(txtInfo, tower_range(t));
        FntPrint(txtInfo, "  ABSCHUESSE %d\n", t->kills);
        if (mode == M_TOWER) {
            if (towerSel == 0 && t->level < 2) {
                FntPrint(txtInfo, "STUFE %d: SCHADEN %d  RW ", t->level + 2, k->damage[t->level + 1]);
                print_range(txtInfo, k->range[t->level + 1]);
                FntPrint(txtInfo, "\n");
            } else if (towerSel == 1 && sellArm) FntPrint(txtInfo, "NOCH EINMAL X: VERKAUFEN\n");
            else if (towerSel == 1) FntPrint(txtInfo, "BRINGT %d GELD ZURUECK\n", sell_value(t));
            else if (towerSel == 2) FntPrint(txtInfo, "LINKS/RECHTS: ZIEL WAEHLEN\n");
            return;
        }
        if (phase != P_WAIT) FntPrint(txtInfo, "X: AUFRUESTEN, VERKAUFEN, ZIEL\n");
    } else if (g == G_PAD) FntPrint(txtInfo, "BAUPLATTE - X: TURM BAUEN\n");
    else if (g == G_CORE) FntPrint(txtInfo, "DER KERN - ENERGIE %d VON %d\n", coreHp, CORE_HP);
    else if (is_path(curX, curY)) FntPrint(txtInfo, "DER WEG DER KAEFER\n");
    else FntPrint(txtInfo, "FELS - HIER GEHT KEIN TURM\n");
    if (phase == P_WAIT && mode == M_CURSOR) {
        FntPrint(txtInfo, "WELLE %d:", waveIdx + 1);
        wave_preview(txtInfo, waveIdx);
        FntPrint(txtInfo, "DREIECK: SOFORT, %d GELD DAZU\n", countdown / 60);
    }
}

static void draw_menu(void)
{
    int i, y = 46;
    if (mode == M_BUILD) {
        /* je Turm zwei Zeilen (Name, Preis) und eine Leerzeile, links daneben das Symbol */
        hud_panel(196, 38, 116, 112, 6);
        FntPrint(txtMenu, "  BAUEN\n");
        for (i = 0; i < T_COUNT; i++) {
            int ok = money >= tkinds[i].cost[0];
            FntPrint(txtMenu, "%c%s\n  %s%d\n%s", i == buildSel ? '>' : ' ', tkinds[i].name, ok ? "" : "-", tkinds[i].cost[0], i + 1 < T_COUNT ? "\n" : "");
            symbol(i, 200, y + 8 + i * 24);
        }
        return;
    }
    if (mode == M_TOWER) {
        Tower *t = &towers[(int)towerAt[curY][curX]];
        hud_panel(196, 38, 116, 100, 6);
        symbol(t->kind, 200, y - 4);
        FntPrint(txtMenu, "  STUFE %d\n\n", t->level + 1);
        if (t->level < 2) FntPrint(txtMenu, "%cAUFRUESTEN\n  %d\n\n", towerSel == 0 ? '>' : ' ', upgrade_cost(t));
        else FntPrint(txtMenu, "%cHOECHSTE\n  STUFE\n\n", towerSel == 0 ? '>' : ' ');
        FntPrint(txtMenu, "%c%s\n  +%d\n\n", towerSel == 1 ? '>' : ' ', sellArm ? "SICHER?" : "VERKAUFEN", sell_value(t));
        FntPrint(txtMenu, "%cZIEL\n %s\n", towerSel == 2 ? '>' : ' ', prioName[(int)t->prio]);
    }
}

static void draw_top(void)
{
    hud_panel(8, 6, 304, 22, 6);
    symbol(7, 12, 9);
    symbol(6, 76, 9);
    symbol(8, 148, 9);
    put_num(txtTop, coreHp, 8);
    put_num(txtTop, money, 9);
    FntPrint(txtTop, "%d/%d", waveIdx + (phase == P_WAIT ? 1 : phase == P_DONE ? 0 : 1), maps[mapIndex].nwaves);
    if (phase == P_WAIT) FntPrint(txtTop, "  IN %d S", (countdown + 59) / 60);
    if (fast) FntPrint(txtTop, "  2X");
    FntPrint(txtTop, "\n");
}

static void draw_boss_bar(void)
{
    int i;
    for (i = 0; i < MAX_EN; i++) {
        if (!en[i].alive || en[i].kind != E_BRECHER) continue;
        hud_bar(100, 32, 120, 5, en[i].hp, en[i].maxhp, 255, 60, 40, 6);
        hud_panel(96, 29, 128, 11, 7);
        return;
    }
}

static void draw_hud(void)
{
    if (state == S_TITLE || state == S_HELP) {
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 26, 2);
        if (state == S_TITLE) {
            FntPrint(txtDbg, "\n\n\n\n\n        VERTEIDIGE DEN KERN\n");
            menu_draw(&titleMenu);
            hud_panel(56, 122, 208, 90, 6);
            FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n  %s\n", maps[mapChoice - 1].name);
            stars_draw(222, 213, save.stars[mapChoice - 1]);
            return;
        }
        FntPrint(txtDbg, "\n\n\n\n\n\n");
        if (helpPage == 0) {
            FntPrint(txtDbg, "  SCHROTTKAEFER WOLLEN ZUM KERN.\n\n"
                             "  BAUE TUERME AUF DIE PLATTEN.\n\n"
                             "  JEDER KAEFER BRINGT GELD,\n\n"
                             "  JEDE WELLE EINEN BONUS.\n\n"
                             "  ERREICHT EINER DEN KERN,\n\n"
                             "  VERLIERT ER ENERGIE.\n\n"
                             "  KERN 18+: 3 STERNE, 10+: 2.\n");
        } else if (helpPage == 1) {
            FntPrint(txtDbg, "  PULSLASER   SCHNELL, AUCH LUFT\n\n"
                             "  MOERSER     FLAECHE, NUR BODEN\n\n"
                             "  KRYOFELD    BREMST AM BODEN\n\n"
                             "  BLITZSPULE  SPRINGT WEITER\n\n"
                             "  PANZER: NUR STARKE TREFFER\n\n"
                             "  MUTTER: WIRD ZU 3 LARVEN\n\n"
                             "  DROHNEN FLIEGEN ZUM KERN.\n");
        } else {
            FntPrint(txtDbg, "  X          BAUEN, TURM WAEHLEN\n\n"
                             "  DREIECK    WELLE SOFORT (+GELD)\n\n"
                             "  VIERECK    TEMPO 1X / 2X\n\n"
                             "  L1/R1      KAMERA DREHEN\n\n"
                             "  L2/R2      ZOOM\n\n"
                             "  SELECT     ALLE REICHWEITEN\n\n"
                             "  START      PAUSE\n");
        }
        FntPrint(txtDbg, "\n            SEITE %d/3 - X\n", helpPage + 1);
        hud_panel(16, 58, 288, 148, 6);
        return;
    }

    if (state == S_BRIEF) {
        const MapDef *m = &maps[mapIndex];
        center(txtBanner, m->name, 26);
        FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n  %s\n\n  %s\n\n\n  %d WELLEN, STARTGELD %d\n\n  %s\n\n\n      X LOS        KREIS ZURUECK\n",
                 m->text[0], m->text[1], m->nwaves, m->money + diffMoney[difficulty], diffNames[difficulty]);
        hud_panel(56, 88, 208, 22, 6);
        hud_panel(16, 116, 288, 98, 6);
        stars_draw(232, 158, save.stars[mapIndex]);
        return;
    }

    if (state == S_END) {
        center(txtBanner, result == 1 ? "DER KERN IST GERETTET" : "DER KERN IST ZERSTOERT", 26);
        FntPrint(txtDbg, "\n\n\n\n\n\n\n\n\n\n\n\n\n  %s\n\n  WELLEN %d VON %d  ABSCHUESSE %d\n\n", maps[mapIndex].name,
                 result == 1 ? maps[mapIndex].nwaves : waveIdx, maps[mapIndex].nwaves, kills);
        if (result == 1) {
            FntPrint(txtDbg, "  KERN %d VON %d\n\n", coreHp, CORE_HP);
            if (cardState == 1) FntPrint(txtDbg, "  AUF MEMORY CARD GESPEICHERT\n\n");
            else if (cardState < 0) FntPrint(txtDbg, "  %s\n\n", card_message(cardState));
            else FntPrint(txtDbg, "\n\n");
            stars_draw(200, 136, newStars);
        }
        FntPrint(txtDbg, "\n  X %s   KREIS TITEL\n",
                 result == 1 ? (mapIndex + 1 < MAP_COUNT ? "NAECHSTE KARTE" : "ENDE") : "NOCHMAL");
        hud_panel(56, 88, 208, 22, 6);
        hud_panel(16, 116, 288, 98, 6);
        return;
    }

    draw_top();
    draw_boss_bar();
    if (state == S_PAUSE) {
        menu_draw(&pauseMenu);
        hud_panel(56, 122, 208, 90, 6);
        return;
    }
    if (bannerTime) {
        center(txtBanner, bannerLine[0], 26);
        if (bannerLine[1][0]) center(txtBanner, bannerLine[1], 26);
        hud_panel(56, 88, 208, bannerLine[1][0] ? 30 : 22, 6);
    }
    if (mode != M_CURSOR) draw_menu();
    draw_info();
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
    gfx_load_tim(ASSET_GLOW, &glowTex);
    gfx_load_tim(ASSET_ZIFFERN, &digitTex);
    gfx_load_tim(ASSET_SYMBOLE, &symTex);
    glowPage = (u_short)((glowTex.tpage & ~0x60) | (1 << 5));   /* Mischung 1: additiv */

    mesh_load(&meshBase, ASSET_SOCKEL);
    mesh_load(&meshHead[T_LASER][0], ASSET_LASER_1);
    mesh_load(&meshHead[T_LASER][1], ASSET_LASER_2);
    mesh_load(&meshHead[T_LASER][2], ASSET_LASER_3);
    mesh_load(&meshHead[T_MORTAR][0], ASSET_MOERSER_1);
    mesh_load(&meshHead[T_MORTAR][1], ASSET_MOERSER_2);
    mesh_load(&meshHead[T_MORTAR][2], ASSET_MOERSER_3);
    mesh_load(&meshHead[T_CRYO][0], ASSET_KRYO_1);
    mesh_load(&meshHead[T_CRYO][1], ASSET_KRYO_2);
    mesh_load(&meshHead[T_CRYO][2], ASSET_KRYO_3);
    mesh_load(&meshHead[T_TESLA][0], ASSET_BLITZ_1);
    mesh_load(&meshHead[T_TESLA][1], ASSET_BLITZ_2);
    mesh_load(&meshHead[T_TESLA][2], ASSET_BLITZ_3);
    mesh_load(&meshEnemy[E_KRABBLER], ASSET_KRABBLER);
    mesh_load(&meshEnemy[E_FLITZER], ASSET_FLITZER);
    mesh_load(&meshEnemy[E_PANZER], ASSET_PANZER);
    mesh_load(&meshEnemy[E_DROHNE], ASSET_DROHNE);
    mesh_load(&meshEnemy[E_MUTTER], ASSET_MUTTER);
    mesh_load(&meshEnemy[E_LARVE], ASSET_LARVE);
    mesh_load(&meshEnemy[E_BRECHER], ASSET_BRECHER);
    mesh_load(&meshCore, ASSET_REAKTOR);
    mesh_load(&meshCrystal, ASSET_KERNKRISTALL);
    mesh_load(&meshTunnel, ASSET_TUNNEL);
    mesh_load(&meshRock, ASSET_BROCKEN);
    mesh_load(&meshCrystals, ASSET_KRISTALLE);
    mesh_load(&meshScrap, ASSET_SCHROTT);
    mesh_load(&meshCursor, ASSET_MARKIERUNG);

    load_sound(ASSET_LASER, &sndLaser);
    load_sound(ASSET_MOERSER, &sndMortar);
    load_sound(ASSET_EXPLOSION, &sndBoom);
    load_sound(ASSET_KRYO, &sndCryo);
    load_sound(ASSET_BLITZ, &sndTesla);
    load_sound(ASSET_ZERFALL, &sndBreak);
    load_sound(ASSET_KERN, &sndCore);
    load_sound(ASSET_BAUEN, &sndBuild);
    load_sound(ASSET_AUFRUESTEN, &sndUpgrade);
    load_sound(ASSET_VERKAUFEN, &sndSell);
    load_sound(ASSET_GELD, &sndCoin);
    load_sound(ASSET_WELLE, &sndWave);
    load_sound(ASSET_BOSS, &sndBoss);
    load_sound(ASSET_SIEG, &sndWin);
    load_sound(ASSET_NIEDERLAGE, &sndLose);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);

    gfx_set_clear_color(6, 7, 18);
    /* Alle Text-Streams teilen sich 1024 Zeichen, gfx_text_debug nimmt davon 384. Passt ein
       Stream nicht mehr hinein, landet sein Text unbemerkt oben links im Debug-Stream. Darum
       sind die Bereiche knapp bemessen, und Titel- und Pausenmenue teilen sich einen. */
    txtDbg    = gfx_text_debug();
    menu_init(&titleMenu, "HAUPTMENUE", titleItems, 4, 64, 128, 192);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 4, 64, 128, 192);   /* gleicher Bereich: gleicher Text-Stream */
    txtTop    = gfx_text_open(32, 13, 280, 8);
    txtInfo   = gfx_text_open(16, 200, 288, 32);
    txtMenu   = gfx_text_open(216, 46, 96, 96);

    txtBanner = gfx_text_open(56, 92, 208, 16);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != 1) {
        for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
        save.version = 1;
        save.diff = 1;
    }
    difficulty = save.diff < 3 ? save.diff : 1;
    demo_start();
    set_state(S_TITLE);

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 4) steps = 4;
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
