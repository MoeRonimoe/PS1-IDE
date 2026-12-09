/*
 * BOLZPLATZ - Kaefigfussball 5 gegen 5 fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Zeigt, wie ein 3D-Fussballspiel der Zeit aufgebaut ist:
 *   - Spielfeld im Kaefig: der Kunstrasen ist EINE Textur (512 x 256, zwei Texture Pages) auf einem
 *     Gitter aus Vierecken, dazu Banden mit Werbung, ein Zaun (additiv gezeichnet), Tore mit Netz,
 *     das sich bei einem Tor ausbeult (Vertex-Animation), und vier Flutlichtmasten mit Lichtschein
 *   - die Zechenstadt drumherum ist ein 360-Grad-Panorama aus Blender (ps1lib/pano)
 *   - 10 Spieler mit 9 Bones. Laufen, Schuss, Pass, Graetsche, Kopfball, Hechtsprung und Jubel sind
 *     Posen-Tabellen in Grad, die weich ineinander uebergehen; die Fuesse stehen immer am Boden
 *   - Ballphysik in Festkomma: Schwerkraft, Aufspringen, Rollen, Abprallen an Banden, Pfosten und
 *     Latte, Netz. Im Kaefig gibt es kein Aus
 *   - Mannschafts-KI: eine Formation, die mit dem Ball wandert; der Ballfuehrer dribbelt, passt und
 *     schiesst, Verteidiger stoeren und graetschen, der Torwart stellt sich und hechtet
 *   - Wiederholung nach jedem Tor in Zeitlupe aus einer anderen Kamera (die letzten 5 Sekunden
 *     liegen in einem Ringpuffer)
 *
 * Panorama: tools/gen-assets/football-scene.py (Blender), Rasen, Werbung, Licht: football-art.js,
 * Spieler, Ball, Tor, Mast: models.js, Musik: music.js (bolz), Geraeusche: sfx.js.
 *
 * Steuerung (Steuerkreuz = laufen, R1 = sprinten):
 *   mit Ball:  X = Pass   Viereck = Schuss (halten = fester, hoch/runter = Ecke)
 *              Kreis = Heber   Dreieck = Steilpass
 *   ohne Ball: X = Spieler wechseln   Viereck = Graetsche   Kreis = Tackling
 *   Kommt der Ball gerade, schiessen oder passen X und Viereck direkt.   START = Pause
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/pano.h"
#include "assets.h"

/* ================================================================== Bones und Posen */

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js, kicker) */
enum { B_HIPS, B_TORSO, B_HEAD, B_ARM_L, B_ARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };

#if ASSET_HAFEN_A_BONES != 9 || ASSET_HAFEN_A_BONE_HEAD != 2 || ASSET_HAFEN_A_BONE_SHIN_R != 8
#error "Die Spieler-Modelle brauchen 9 Bones in der Reihenfolge von enum B_..."
#endif

/* Gelenkpunkte in der Ruhepose (cm, y nach oben negativ) */
static const SkelBone kickerBones[NB] = {
    { -1,        {   0,  -92, 0 } },     /* Huefte                */
    { B_HIPS,    {   0, -100, 0 } },     /* Rumpf: Taille         */
    { B_TORSO,   {   0, -143, 0 } },     /* Kopf: Hals            */
    { B_TORSO,   { -23, -139, 0 } },     /* Arme: Schultern       */
    { B_TORSO,   {  23, -139, 0 } },
    { B_HIPS,    { -10,  -86, 0 } },     /* Oberschenkel: Huefte  */
    { B_THIGH_L, { -10,  -50, 0 } },     /* Schienbein: Knie      */
    { B_HIPS,    {  10,  -86, 0 } },
    { B_THIGH_R, {  10,  -50, 0 } },
};

/* Punkte, die den Boden beruehren koennen: Sohlen, Knie, Gesaess, Ruecken, Brust, Kopf */
typedef struct { short bone, x, y, z; } BodyPoint;
static const BodyPoint groundPts[11] = {
    { B_SHIN_L, -10, 0, 16 }, { B_SHIN_L, -10, 0, -9 }, { B_SHIN_R, 10, 0, 16 }, { B_SHIN_R, 10, 0, -9 },
    { B_SHIN_L, -10, -50, 7 }, { B_SHIN_R, 10, -50, 7 }, { B_HIPS, 0, -84, -12 },
    { B_TORSO, 0, -128, -12 }, { B_TORSO, 0, -128, 12 }, { B_HEAD, 0, -158, 9 }, { B_HEAD, 0, -158, -9 },
};

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone:
 *   x: Arme und Beine (haengen nach unten) schwingen bei x > 0 nach vorn; das Schienbein knickt
 *      bei x < 0 nach hinten. Huefte, Rumpf und Kopf (zeigen nach oben) neigen sich bei x > 0 nach
 *      hinten, bei x < 0 nach vorn.
 *   y: Drehung um die Hochachse.
 *   z: Arme/Beine links: z > 0 nach aussen, rechts: z < 0 nach aussen. Die Huefte kippt bei z > 0
 *      zur rechten Seite des Spielers.
 * Geschossen wird mit rechts; der Hechtsprung nach links ist die gespiegelte Pose.
 */
enum {
    P_STAND, P_RUN1, P_RUN2, P_RUN3, P_RUN4,
    P_KICK_W, P_KICK_H, P_KICK_F, P_PASS_W, P_PASS_H,
    P_SLIDE, P_FALL, P_LYING, P_KNEEL, P_TACKLE,
    P_KEEP, P_DIVE, P_CATCH, P_HOLD, P_THROW_W, P_THROW_H,
    P_HEAD_W, P_HEAD_H, P_CHEER, P_CHEER2, P_SAD,
    NPOSE
};

#define DEG(d) ((d) * 91 >> 3)       /* Grad -> 4096 pro Umdrehung (91/8 = 11.375) */

static const short poses[NPOSE][NB][3] = {
    /*             Huefte         Rumpf          Kopf          Arm l          Arm r           Oberschenkel l Schienbein l  Oberschenkel r Schienbein r */
    /* STAND */   {{0, 0, 0},    {-3, 0, 0},    {2, 0, 0},    {0, 0, 7},     {0, 0, -7},     {0, 0, 2},    {0, 0, 0},    {0, 0, -2},    {0, 0, 0}},
    /* RUN1 */    {{0, 10, 0},   {-14, -10, 0}, {10, 0, 0},   {-40, 0, 10},  {40, 0, -10},   {38, 0, 0},   {-12, 0, 0},  {-28, 0, 0},   {-50, 0, 0}},
    /* RUN2 */    {{0, 0, 0},    {-14, 0, 0},   {10, 0, 0},   {0, 0, 10},    {0, 0, -10},    {-4, 0, 0},   {-18, 0, 0},  {32, 0, 0},    {-90, 0, 0}},
    /* RUN3 */    {{0, -10, 0},  {-14, 10, 0},  {10, 0, 0},   {40, 0, 10},   {-40, 0, -10},  {-28, 0, 0},  {-50, 0, 0},  {38, 0, 0},    {-12, 0, 0}},
    /* RUN4 */    {{0, 0, 0},    {-14, 0, 0},   {10, 0, 0},   {0, 0, 10},    {0, 0, -10},    {32, 0, 0},   {-90, 0, 0},  {-4, 0, 0},    {-18, 0, 0}},
    /* KICK_W */  {{0, -20, 0},  {6, -10, 0},   {-10, 0, 0},  {25, 0, 45},   {-25, 0, -35},  {12, 0, 0},   {-25, 0, 0},  {-40, 0, 0},   {-100, 0, 0}},
    /* KICK_H */  {{0, 10, 0},   {-10, 10, 0},  {-14, 0, 0},  {-10, 0, 55},  {30, 0, -30},   {6, 0, 0},    {-18, 0, 0},  {50, 0, 0},    {-12, 0, 0}},
    /* KICK_F */  {{0, 18, 0},   {-14, 14, 0},  {-6, 0, 0},   {-25, 0, 45},  {40, 0, -25},   {0, 0, 0},    {-10, 0, 0},  {88, 0, 0},    {-6, 0, 0}},
    /* PASS_W */  {{0, -10, 0},  {0, -5, 0},    {-12, 0, 0},  {10, 0, 25},   {-10, 0, -25},  {8, 0, 0},    {-18, 0, 0},  {-24, 0, -8},  {-45, 0, 0}},
    /* PASS_H */  {{0, 6, 0},    {-8, 5, 0},    {-14, 0, 0},  {0, 0, 30},    {10, 0, -30},   {6, 0, 0},    {-14, 0, 0},  {32, 0, -10},  {-10, 0, 0}},
    /* SLIDE */   {{62, 0, 12},  {-22, 0, 0},   {-18, 0, 0},  {40, 0, 70},   {10, 0, -60},   {22, 0, 0},   {-75, 0, 0},  {28, 0, 0},    {-4, 0, 0}},
    /* FALL */    {{-45, 0, 0},  {-15, 0, 0},   {20, 0, 0},   {100, 0, 25},  {100, 0, -25},  {-10, 0, 0},  {-20, 0, 0},  {-20, 0, 0},   {-10, 0, 0}},
    /* LYING */   {{-88, 0, 0},  {0, 0, 0},     {35, 0, 0},   {120, 0, 30},  {120, 0, -30},  {0, 0, 4},    {-8, 0, 0},   {0, 0, -4},    {-8, 0, 0}},
    /* KNEEL */   {{-20, 0, 0},  {-15, 0, 0},   {10, 0, 0},   {20, 0, 10},   {20, 0, -10},   {85, 0, 0},   {-95, 0, 0},  {-30, 0, 0},   {-100, 0, 0}},
    /* TACKLE */  {{0, 15, 0},   {-12, 5, 0},   {-10, 0, 0},  {20, 0, 40},   {-15, 0, -35},  {-8, 0, 0},   {-35, 0, 0},  {62, 0, -12},  {-15, 0, 0}},
    /* KEEP */    {{0, 0, 0},    {-18, 0, 0},   {14, 0, 0},   {35, 0, 30},   {35, 0, -30},   {28, 0, 9},   {-50, 0, 0},  {28, 0, -9},   {-50, 0, 0}},
    /* DIVE */    {{0, 0, 78},   {0, 0, 8},     {0, 0, 10},   {165, 0, 15},  {165, 0, -15},  {0, 0, 12},   {-10, 0, 0},  {14, 0, -4},   {-20, 0, 0}},
    /* CATCH */   {{0, 0, 0},    {-16, 0, 0},   {-10, 0, 0},  {75, 0, 6},    {75, 0, -6},    {15, 0, 4},   {-30, 0, 0},  {15, 0, -4},   {-30, 0, 0}},
    /* HOLD */    {{0, 0, 0},    {-6, 0, 0},    {-5, 0, 0},   {55, 0, 14},   {55, 0, -14},   {0, 0, 3},    {-4, 0, 0},   {0, 0, -3},    {-4, 0, 0}},
    /* THROW_W */ {{0, -25, 0},  {14, -15, 0},  {-4, 0, 0},   {40, 0, 30},   {200, 0, -10},  {10, 0, 0},   {-15, 0, 0},  {-20, 0, 0},   {-20, 0, 0}},
    /* THROW_H */ {{0, 20, 0},   {-16, 15, 0},  {-10, 0, 0},  {-10, 0, 30},  {100, 0, -10},  {-10, 0, 0},  {-20, 0, 0},  {35, 0, 0},    {-25, 0, 0}},
    /* HEAD_W */  {{0, 0, 0},    {18, 0, 0},    {12, 0, 0},   {40, 0, 45},   {40, 0, -45},   {10, 0, 4},   {-35, 0, 0},  {10, 0, -4},   {-35, 0, 0}},
    /* HEAD_H */  {{0, 0, 0},    {-22, 0, 0},   {-25, 0, 0},  {-15, 0, 40},  {-15, 0, -40},  {-5, 0, 4},   {-25, 0, 0},  {-5, 0, -4},   {-25, 0, 0}},
    /* CHEER */   {{0, 0, 0},    {8, 0, 0},     {18, 0, 0},   {165, 0, 25},  {165, 0, -25},  {0, 0, 4},    {-10, 0, 0},  {0, 0, -4},    {-10, 0, 0}},
    /* CHEER2 */  {{0, 0, 0},    {-18, 0, 14},  {12, 0, 0},   {0, 0, 95},    {0, 0, -95},    {25, 0, 0},   {-40, 0, 0},  {-15, 0, 0},   {-30, 0, 0}},
    /* SAD */     {{0, 0, 0},    {-35, 0, 0},   {-25, 0, 0},  {40, 0, 4},    {40, 0, -4},    {25, 0, 4},   {-30, 0, 0},  {25, 0, -4},   {-30, 0, 0}},
};

/* Bewegungsablaeufe: Pose und Dauer bis dorthin (Schritte, 60 pro Sekunde) */
typedef struct { u_char pose, steps; } Key;
static const Key kShot[]   = { {P_STAND, 0}, {P_KICK_W, 6}, {P_KICK_H, 3}, {P_KICK_F, 5}, {P_KICK_F, 4}, {P_STAND, 10} };
static const Key kPass[]   = { {P_STAND, 0}, {P_PASS_W, 4}, {P_PASS_H, 3}, {P_PASS_H, 2}, {P_STAND, 9} };
static const Key kTackle[] = { {P_STAND, 0}, {P_TACKLE, 5}, {P_TACKLE, 8}, {P_STAND, 9} };
static const Key kThrow[]  = { {P_HOLD, 0}, {P_THROW_W, 10}, {P_THROW_H, 5}, {P_STAND, 12} };
static const Key kHead[]   = { {P_STAND, 0}, {P_HEAD_W, 5}, {P_HEAD_H, 4}, {P_STAND, 12} };
#define NKEYS(k) (sizeof(k) / sizeof(Key))
#define SHOT_HIT 9                    /* Schritt, in dem der Fuss den Ball trifft */
#define PASS_HIT 6
#define THROW_HIT 14

/* ================================================================== Spielfeld und Regeln */

#define HALF_L    1800        /* Torlinien bei x = +-1800 cm (36 m Kaefig)  */
#define HALF_W    1000        /* Seitenbanden bei z = +-1000 cm (20 m)      */
#define GOAL_W    150         /* halbe Torbreite (Tor 3 x 2 m)              */
#define GOAL_H    200
#define GOAL_D    100         /* Tiefe des Tores hinter der Linie           */
#define BALL_R    11
#define AREA_R    500         /* Strafraum: Viertelkreise um die Pfosten    */
#define BOARD_H   100         /* Bande                                      */
#define FENCE_H   420         /* Zaun                                       */
#define NP        10          /* 0..4 Mannschaft 0 (0 = Torwart), 5..9 Mannschaft 1 */
#define GRAV      4           /* 1/16 cm pro Schritt^2 (gut 9 m/s^2)        */
#define RUN_V     150         /* 1/16 cm pro Schritt: 5.6 m/s               */
#define SPRINT_V  196
#define ACC       14
#define REC_N     150         /* Wiederholung: 150 Bilder a 2 Schritte = 5 s */
#define CROWD_VOICE 20

/* Positionen werden in 1/16 cm gerechnet (x, z), Tempo in 1/16 cm pro Schritt */
enum { S_PLAY, S_KICK, S_SLIDE, S_TACKLE, S_DOWN, S_DIVE, S_HOLD, S_THROW, S_HEAD, S_CHEER, S_SAD };
enum { K_SHOT, K_PASS, K_LOB };
enum { ACT_NONE, ACT_PASS, ACT_SHOT };
enum { G_TITLE, G_TEAMS, G_INTRO, G_KICKOFF, G_PLAY, G_GOAL, G_REPLAY, G_HALF, G_END, G_PAUSE, G_FOUL };

typedef struct {
    int x, z, vx, vz;           /* Position und Tempo                                 */
    int yaw, wantYaw, want;     /* Blickrichtung; gewuenschte Laufrichtung und Tempo  */
    int team, num;              /* Mannschaft 0/1, Nummer 0 = Torwart                 */
    int state, t, phase;        /* Zustand, Schritte darin, Laufzyklus 0..4095        */
    int kind, kvx, kvz, kvh;    /* laufender Schuss/Pass: Tempo des Balls beim Treffen */
    int hit, mirror;            /* Schritt des Treffens; Pose gespiegelt (links)      */
    int charge;                 /* Schuss aufladen                                    */
    int queued, queuedT;        /* gemerkte Aktion fuer die Direktabnahme             */
    int recv, tx, tz;           /* ist Passempfaenger, Zielpunkt (cm)                 */
    int noTouch;                /* so viele Schritte nimmt er den Ball nicht an       */
    int dz, dv;                 /* Graetsche/Hechtsprung: Richtung (z bzw. Winkel), Tempo */
    int air, airV;              /* Sprung (1/16 cm)                                   */
    int rise, think, onBall;
    const Mesh *mesh;
    Skeleton skel;
    SVECTOR from[NB];
    int blend, blendLen;
    VECTOR pos;                 /* zuletzt gezeichnet                                  */
} Player;

typedef struct {
    int x, z, h, vx, vz, vh;    /* h = Hoehe ueber dem Rasen, nach oben positiv       */
    int owner, last, lastTeam;  /* Ballfuehrer (-1 = frei), zuletzt beruehrt          */
    int shot;                   /* letzter Kontakt war ein Schuss (fuer das "Oooh")   */
    int goal;                   /* +1/-1: liegt im Tor bei x = +-HALF_L               */
    int age;                    /* Schritte seit dem letzten Schuss oder Pass          */
    SVECTOR rot;
} Ball;

typedef struct { const char *name, *abbr; u_char col[3]; } TeamInfo;
static const TeamInfo teamInfo[4] = {
    { "HAFEN",   "HAF", { 60, 100, 220 } },
    { "ZECHE",   "ZEC", { 250, 200, 40 } },
    { "KOLONIE", "KOL", { 50, 175, 80 } },
    { "BAHNHOF", "BHF", { 225, 45, 40 } },
};

/* Formation in Angriffsrichtung (eigenes Tor bei x = -HALF_L): Torwart, 2 hinten, 2 vorn */
static const short form[5][2] = { { -1700, 0 }, { -850, -430 }, { -850, 430 }, { 250, -380 }, { 250, 380 } };

static Player P[NP];
static Ball   ball;
static int    teamOf[2] = { 0, 1 }, side[2], score[2], ctrl[2] = { -1, -1 };
static int    humans, demo, half, clockT, kickTeam, scorer, lastGoalSide;
static int    game, gameT, pausedFrom, menuSel, matchLen = 1, difficulty = 1, frame, fade;
static int    pick[2], picked[2];
static int    foulTeam, foulX, foulZ;           /* Freistoss: Mannschaft und Ort (cm) */
static int    drawFrame;                      /* gezeichnete Bilder (frame zaehlt Logikschritte) */
static int    camX, camZ, camTx, tvCam;      /* tvCam: Fernsehkamera aktiv */
static int    bulge[2];                     /* Netz ausgebeult 0..4096 (links, rechts) */
static int    chaser[2], presser[2], marker[2], poss;
static int    sHud, sMenu;
static char   text[48];

static Mesh   meshTeam[4][3], meshBall, meshGoal, meshMast, floorL, floorR, boardMesh, nearMesh, goalFloor, groundMesh;
static GfxTexture pitchTex, pitchTex2, adsTex, glowTex;
static Pano   sky;
static SoundSample sndKick, sndWhistle, sndWhistleEnd, sndNet, sndBoard, sndPost, sndCheer, sndOoh, sndCrowd, sndMove, sndSelect;
static const XaTrack song = XATRACK_MUSIC;

/* Schwierigkeit: Reaktion und Sprungkraft des Torwarts, Zweikampf, Genauigkeit */
static const short keeperReact[3] = { 14, 9, 5 };
static const short keeperDive[3]  = { 120, 140, 165 };
static const short keeperCatch[3] = { 340, 410, 480 };
static const short aiTackle[3]    = { 20, 35, 60 };      /* pro 1000 und Schritt */
static const short aiPatience[3]  = { 45, 28, 16 };      /* so lange dranbleiben vor dem Angriff */
static const short aiAim[3]       = { 70, 40, 18 };      /* Streuung beim Schuss (4096 = 360 Grad) */
static const short aiThink[3]     = { 14, 9, 6 };        /* Schritte zwischen Entscheidungen */
static const short matchMinutes[3] = { 2, 4, 6 };
static const char *const diffName[3] = { "LEICHT", "NORMAL", "SCHWER" };

/* ------------------------------------------------------------------ kleine Helfer */

static u_long seed = 20261209;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int iabs(int v) { return v < 0 ? -v : v; }
static int isign(int v) { return v < 0 ? -1 : 1; }
static int len2(int dx, int dz) { return SquareRoot0(dx * dx + dz * dz); }
static int pidx(const Player *p) { return (int)(p - P); }
static int is_human(const Player *p) { return ctrl[p->team] == pidx(p); }
static int ball_cm_dist(const Player *p) { return len2((ball.x - p->x) >> 4, (ball.z - p->z) >> 4); }
static int pdist(const Player *a, const Player *b) { return len2((a->x - b->x) >> 4, (a->z - b->z) >> 4); }
/* Winkel von (ax, az) nach (bx, bz), beides in cm */
static int angle_cm(int ax, int az, int bx, int bz) { return r3d_atan2(bx - ax, bz - az) & 4095; }

static void set_game(int g)
{
    game = g;
    gameT = 0;
}

/* im eigenen Strafraum (Viertelkreise um die Pfosten + Rechteck dazwischen)? */
static int in_area(int team, int xcm, int zcm)
{
    int gx = -side[team] * HALF_L, dx = iabs(xcm - gx), dz = iabs(zcm);
    if (side[team] > 0 ? xcm < gx - 30 : xcm > gx + 30) return 0;
    if (dz <= GOAL_W) return dx < AREA_R;
    return len2(dx, dz - GOAL_W) < AREA_R;
}

/* ================================================================== Posen */

static void pose_set(SVECTOR *out, int p)
{
    int i;
    for (i = 0; i < NB; i++) {
        out[i].vx = DEG(poses[p][i][0]);
        out[i].vy = DEG(poses[p][i][1]);
        out[i].vz = DEG(poses[p][i][2]);
    }
}

static void pose_mix(SVECTOR *out, int a, int b, int w)
{
    int i, k, v[3];
    for (i = 0; i < NB; i++) {
        for (k = 0; k < 3; k++) v[k] = poses[a][i][k] + (((poses[b][i][k] - poses[a][i][k]) * w) >> 12);
        out[i].vx = DEG(v[0]);
        out[i].vy = DEG(v[1]);
        out[i].vz = DEG(v[2]);
    }
}

static void rot_mix(SVECTOR *out, const SVECTOR *a, const SVECTOR *b, int w)
{
    int i;
    for (i = 0; i < NB; i++) {
        out[i].vx = a[i].vx + ((r3d_angle_diff(b[i].vx, a[i].vx) * w) >> 12);
        out[i].vy = a[i].vy + ((r3d_angle_diff(b[i].vy, a[i].vy) * w) >> 12);
        out[i].vz = a[i].vz + ((r3d_angle_diff(b[i].vz, a[i].vz) * w) >> 12);
    }
}

/* links und rechts tauschen (Hechtsprung zur anderen Seite) */
static void pose_mirror(SVECTOR *r)
{
    static const u_char swap[NB] = { B_HIPS, B_TORSO, B_HEAD, B_ARM_R, B_ARM_L, B_THIGH_R, B_SHIN_R, B_THIGH_L, B_SHIN_L };
    SVECTOR c[NB];
    int b;
    for (b = 0; b < NB; b++) c[b] = r[b];
    for (b = 0; b < NB; b++) {
        r[b].vx = c[swap[b]].vx;
        r[b].vy = -c[swap[b]].vy;
        r[b].vz = -c[swap[b]].vz;
    }
}

static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

static int keys_length(const Key *k, int n)
{
    int i, s = 0;
    for (i = 1; i < n; i++) s += k[i].steps;
    return s;
}

static void keys_pose(const Key *k, int n, int t, SVECTOR *out)
{
    int i, acc = 0;
    for (i = 1; i < n; i++) {
        if (t < acc + k[i].steps) {
            pose_mix(out, k[i - 1].pose, k[i].pose, ease(((t - acc) << 12) / k[i].steps));
            return;
        }
        acc += k[i].steps;
    }
    pose_set(out, k[n - 1].pose);
}

/* Zustand wechseln; die aktuelle Pose wird ueber blend Schritte in die neue ueberblendet */
static void player_set(Player *p, int state, int blend)
{
    int b;
    for (b = 0; b < NB; b++) p->from[b] = p->skel.rot[b];
    p->blend = p->blendLen = blend;
    p->state = state;
    p->t = 0;
}

static const u_char runKeys[4] = { P_RUN1, P_RUN2, P_RUN3, P_RUN4 };

static void player_target(Player *p, SVECTOR *tgt)
{
    SVECTOR a[NB], b[NB];
    int t = p->t, sp, k;
    switch (p->state) {
    case S_KICK:
        if (p->kind == K_PASS) keys_pose(kPass, NKEYS(kPass), t, tgt);
        else keys_pose(kShot, NKEYS(kShot), t, tgt);
        break;
    case S_TACKLE:
        keys_pose(kTackle, NKEYS(kTackle), t, tgt);
        break;
    case S_THROW:
        keys_pose(kThrow, NKEYS(kThrow), t, tgt);
        break;
    case S_HEAD:
        keys_pose(kHead, NKEYS(kHead), t, tgt);
        break;
    case S_SLIDE:
        if (t < 40) pose_set(tgt, P_SLIDE);
        else if (t < 52) pose_mix(tgt, P_SLIDE, P_KNEEL, ease(((t - 40) << 12) / 12));
        else pose_mix(tgt, P_KNEEL, P_STAND, ease(clampi(((t - 52) << 12) / 12, 0, 4096)));
        break;
    case S_DOWN:
        if (t < 8) pose_set(tgt, P_FALL);
        else if (t < 20) pose_mix(tgt, P_FALL, P_LYING, ease(((t - 8) << 12) / 12));
        else if (t < p->rise) pose_set(tgt, P_LYING);
        else if (t < p->rise + 14) pose_mix(tgt, P_LYING, P_KNEEL, ease(((t - p->rise) << 12) / 14));
        else pose_mix(tgt, P_KNEEL, P_STAND, ease(clampi(((t - p->rise - 14) << 12) / 12, 0, 4096)));
        break;
    case S_DIVE:
        if (t < 36) pose_set(tgt, P_DIVE);
        else if (t < 50) pose_mix(tgt, P_DIVE, P_KNEEL, ease(((t - 36) << 12) / 14));
        else pose_mix(tgt, P_KNEEL, ball.owner == pidx(p) ? P_HOLD : P_KEEP, ease(clampi(((t - 50) << 12) / 12, 0, 4096)));
        if (p->mirror) pose_mirror(tgt);
        break;
    case S_HOLD:
        pose_set(tgt, P_HOLD);
        break;
    case S_CHEER:
        pose_set(tgt, (p->num & 1) ? P_CHEER : P_CHEER2);
        if ((p->num & 1) == 0) tgt[B_HIPS].vz += (isin(frame * 50 + p->num * 700) * 120) >> 12;
        break;
    case S_SAD:
        pose_set(tgt, P_SAD);
        tgt[B_TORSO].vx += (isin(frame * 40 + p->num * 900) * 30) >> 12;
        break;
    default:   /* S_PLAY: Stehen und Laufen, je nach Tempo gemischt */
        sp = len2(p->vx, p->vz);
        pose_set(a, p->num == 0 && ball.owner != pidx(p) && sp < 80 ? P_KEEP : P_STAND);
        if (p->num == 0 && ball.owner == pidx(p)) pose_set(a, P_HOLD);
        k = (p->phase >> 10) & 3;
        pose_mix(b, runKeys[k], runKeys[(k + 1) & 3], (p->phase & 1023) << 2);
        rot_mix(tgt, a, b, clampi((sp << 12) / 110, 0, 4096));
        if (p->charge) {                             /* Schuss aufladen: ausholen */
            pose_mix(a, P_STAND, P_KICK_W, clampi(p->charge * 160, 0, 4096));
            rot_mix(tgt, tgt, a, 2600);
        }
        if (p->num == 0 && ball.owner == pidx(p)) {  /* Torwart haelt den Ball weiter fest */
            tgt[B_ARM_L].vx = DEG(55);
            tgt[B_ARM_R].vx = DEG(55);
        }
        break;
    }
}

/* Pose zum Zeichnen (mit Ueberblendung). Wird nur einmal pro Bild gerechnet, nicht in jedem
   Logikschritt: das spart Rechenzeit, die Ueberblendung zaehlt player_step weiter */
static void player_pose(Player *p)
{
    SVECTOR tgt[NB];
    int b;
    player_target(p, tgt);
    if (p->blend > 0) {
        int w = ((p->blendLen - p->blend) << 12) / p->blendLen;
        rot_mix(p->skel.rot, p->from, tgt, w);
    } else {
        for (b = 0; b < NB; b++) p->skel.rot[b] = tgt[b];
    }
}

/* ================================================================== Ball */

static void kick_sound(int v)
{
    int voice = sound_fx(&sndKick, clampi(0x1200 + v * 24, 0x1200, 0x3fff));
    sound_set_speed(voice, &sndKick, clampi(5200 - v * 4, 3400, 5200));
}

static void take_ball(Player *p);
static void goal_scored(int s);

/* Ball beruehrt Bande, Pfosten oder Netz */
static void walls(void)
{
    int lim, s, bz, bh;

    lim = (HALF_W - BALL_R) << 4;                    /* Seitenbanden */
    if (iabs(ball.z) > lim) {
        s = isign(ball.z);
        ball.z = s * lim;
        if (ball.vz * s > 0) {
            if (iabs(ball.vz) > 90) sound_fx(&sndBoard, clampi(iabs(ball.vz) * 30, 0x800, 0x3000));
            ball.vz = -ball.vz * 10 / 16;
            ball.vx = ball.vx * 14 / 16;
        }
    }
    lim = (HALF_L - BALL_R) << 4;                    /* Ende: Tor oder Bande */
    if (iabs(ball.x) > lim) {
        s = isign(ball.x);
        bz = ball.z >> 4;
        bh = ball.h >> 4;
        if (!ball.goal && (iabs(bz) > GOAL_W - BALL_R || bh > GOAL_H - BALL_R)) {
            int post = (iabs(iabs(bz) - GOAL_W) < BALL_R + 4 && bh < GOAL_H + 4) ||
                       (iabs(bh - GOAL_H) < BALL_R + 4 && iabs(bz) < GOAL_W + 4);
            if (ball.vx * s > 0) {
                if (post) {
                    sound_fx(&sndPost, 0x3000);
                    if (iabs(bh - GOAL_H) < BALL_R + 4) ball.vh = -iabs(ball.vh) / 2 - 20;
                    else ball.vz += isign(bz) * 40 * (iabs(bz) > GOAL_W ? 1 : -1);
                } else if (iabs(ball.vx) > 90) {
                    sound_fx(&sndBoard, clampi(iabs(ball.vx) * 30, 0x800, 0x3000));
                }
                if (ball.shot && (post || iabs(bz) < GOAL_W + 150) && bh < GOAL_H + 120) sound_fx(&sndOoh, 0x2400);
                ball.shot = 0;
                ball.vx = -ball.vx * (post ? 8 : 10) / 16;
            }
            ball.x = s * lim;
        } else {
            if (!ball.goal && iabs(ball.x) > (HALF_L + BALL_R) << 4) {
                ball.goal = s;
                goal_scored(s);
            }
            if (iabs(ball.x) > (HALF_L + GOAL_D - BALL_R) << 4) {         /* Netz hinten */
                ball.x = s * ((HALF_L + GOAL_D - BALL_R) << 4);
                if (ball.vx * s > 0) {
                    if (iabs(ball.vx) > 60) sound_fx(&sndNet, 0x3000);
                    ball.vx = -ball.vx / 8;
                }
                ball.vz = ball.vz / 2;
            }
            if (iabs(ball.x) > (HALF_L + BALL_R) << 4 && iabs(ball.z) > (GOAL_W - BALL_R) << 4) {
                ball.z = isign(ball.z) * ((GOAL_W - BALL_R) << 4);     /* Netz seitlich */
                ball.vz = -ball.vz / 8;
            }
            if (ball.h > (GOAL_H - BALL_R) << 4) {                      /* Netz oben */
                ball.h = (GOAL_H - BALL_R) << 4;
                ball.vh = -iabs(ball.vh) / 4;
            }
        }
    }
    if (ball.h > 1200 << 4) {                         /* der Kaefig hat ein Netz als Dach */
        ball.h = 1200 << 4;
        ball.vh = -iabs(ball.vh) / 2;
    }
}

static void ball_step(void)
{
    if (ball.owner >= 0) {
        Player *o = &P[ball.owner];
        int fx, fz, ahead;
        if (o->num == 0 && (o->state == S_HOLD || o->state == S_DIVE || o->state == S_THROW || o->state == S_PLAY)) {
            ahead = 22;                                /* Torwart: in den Haenden */
            fx = o->x + ((isin(o->yaw) * ahead) >> 8);
            fz = o->z + ((icos(o->yaw) * ahead) >> 8);
            ball.x = fx;
            ball.z = fz;
            ball.h = (o->state == S_DIVE ? 40 : 105) << 4;
            ball.vx = o->vx;
            ball.vz = o->vz;
            ball.vh = 0;
            return;
        }
        /* am Fuss: vor dem Spieler, je schneller er laeuft, desto weiter vorn */
        ahead = 26 + (len2(o->vx, o->vz) >> 4);
        fx = o->x + ((isin(o->yaw) * ahead) >> 8);
        fz = o->z + ((icos(o->yaw) * ahead) >> 8);
        ball.vx = (fx - ball.x) / 2;
        ball.vz = (fz - ball.z) / 2;
        ball.x += ball.vx;
        ball.z += ball.vz;
        ball.h = 0;
        ball.vh = 0;
    } else {
        ball.x += ball.vx;
        ball.z += ball.vz;
        ball.h += ball.vh;
        if (ball.h > 0 || ball.vh > 0) {
            ball.vh -= GRAV;
            ball.vx -= ball.vx >> 9;                   /* Luftwiderstand */
            ball.vz -= ball.vz >> 9;
        }
        if (ball.h <= 0) {
            ball.h = 0;
            if (ball.vh < -28) {                       /* aufspringen */
                ball.vh = -ball.vh * 9 / 16;
                ball.vx = ball.vx * 14 / 16;
                ball.vz = ball.vz * 14 / 16;
            } else {
                ball.vh = 0;
            }
        }
        if (ball.h == 0 && ball.vh == 0) {             /* rollen */
            ball.vx = (ball.vx * 4072) >> 12;
            ball.vz = (ball.vz * 4072) >> 12;
            if (iabs(ball.vx) + iabs(ball.vz) < 6) ball.vx = ball.vz = 0;
        }
    }
    walls();
    /* rollt: Drehung um die Achse quer zur Bewegung */
    ball.age++;
    ball.rot.vx += (ball.vz * 37) / 10;
    ball.rot.vz -= (ball.vx * 37) / 10;
}

/* Ball abgeben: Tempo (1/16 cm pro Schritt) in Richtung ang, nach oben vh */
static void ball_release(Player *p, int vx, int vz, int vh, int shot)
{
    ball.owner = -1;
    ball.vx = vx;
    ball.vz = vz;
    ball.vh = vh;
    if (vh > 0 && ball.h < 16) ball.h = 16;
    ball.last = pidx(p);
    ball.lastTeam = p->team;
    ball.shot = shot;
    ball.age = 0;
    p->noTouch = 16;
}

/* ================================================================== Aktionen */

static void clear_receivers(void)
{
    int i;
    for (i = 0; i < NP; i++) P[i].recv = 0;
}

static void start_kick(Player *p, int kind, int vx, int vz, int vh)
{
    p->charge = 0;
    p->kind = kind;
    p->kvx = vx;
    p->kvz = vz;
    p->kvh = vh;
    p->hit = kind == K_PASS ? PASS_HIT : SHOT_HIT;
    player_set(p, S_KICK, 3);
}

/* wie gefaehrlich ist ein Pass von a nach (bx, bz)? Gegner nahe der Linie */
static int pass_danger(const Player *a, int bx, int bz)
{
    int i, ax = a->x >> 4, az = a->z >> 4, dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz, s = 0;
    if (l2 < 1) l2 = 1;
    for (i = 0; i < NP; i++) {
        const Player *o = &P[i];
        int ox, oz, t, px, pz, d;
        if (o->team == a->team) continue;
        ox = (o->x >> 4) - ax;
        oz = (o->z >> 4) - az;
        t = clampi((int)(((long)ox * dx + (long)oz * dz) / (l2 >> 8 ? l2 >> 8 : 1)), 0, 256);
        px = (dx * t) >> 8;
        pz = (dz * t) >> 8;
        d = len2(ox - px, oz - pz);
        if (d < 160) s += (160 - d) * 6;
    }
    return s;
}

/* bester Mitspieler in Richtung ang (Abweichung hoechstens maxDiff); -1 = keiner */
static int choose_pass(const Player *p, int ang, int maxDiff)
{
    int i, best = -1, bestS = 0x7fffffff;
    for (i = 0; i < NP; i++) {
        const Player *q = &P[i];
        int dx, dz, d, a, s;
        if (q == p || q->team != p->team || q->num == 0) continue;
        dx = (q->x - p->x) >> 4;
        dz = (q->z - p->z) >> 4;
        d = len2(dx, dz);
        if (d < 150 || d > 2600) continue;
        a = iabs(r3d_angle_diff(r3d_atan2(dx, dz), ang));
        if (a > maxDiff) continue;
        s = a * 3 + iabs(d - 800) / 3 + pass_danger(p, q->x >> 4, q->z >> 4);
        if (q->state != S_PLAY) s += 2000;
        if (s < bestS) {
            bestS = s;
            best = i;
        }
    }
    return best;
}

/* Pass (flach) oder Heber zu (tx, tz) in cm */
static void kick_to(Player *p, int kind, int tx, int tz)
{
    int dx = tx - (p->x >> 4), dz = tz - (p->z >> 4), d = len2(dx, dz), ang = r3d_atan2(dx, dz), v, vh = 0;
    if (kind == K_LOB) {
        int steps;
        vh = clampi(70 + d * 45 / 1000, 70, 140);
        steps = 2 * vh / GRAV;
        v = clampi(d * 16 * 80 / 100 / steps, 60, 420);
    } else {
        v = clampi(150 + d * 96 / 1000, 150, 430);
    }
    start_kick(p, kind, (isin(ang) * v) >> 12, (icos(ang) * v) >> 12, vh);
    p->yaw = ang & 4095;
}

/* Pass zu einem Mitspieler; through = in den Lauf (Steilpass) */
static void pass_to(Player *p, int q, int kind, int through)
{
    Player *r = &P[q];
    int tx = r->x >> 4, tz = r->z >> 4, d = pdist(p, r), steps = d * 16 / 220;
    tx += (r->vx * steps) >> 4;                       /* dorthin, wo er dann ist */
    tz += (r->vz * steps) >> 4;
    if (through) tx += side[p->team] * 380;
    tx = clampi(tx, -HALF_L + 60, HALF_L - 60);
    tz = clampi(tz, -HALF_W + 60, HALF_W - 60);
    kick_to(p, kind, tx, tz);
    clear_receivers();
    r->recv = 1;
    r->tx = tx;
    r->tz = tz;
    if (ctrl[p->team] >= 0) ctrl[p->team] = q;        /* der Controller geht mit dem Ball */
}

/* Pass in eine Richtung: zum passenden Mitspieler oder in den freien Raum */
static void pass_dir(Player *p, int ang, int kind, int through)
{
    int q = choose_pass(p, ang, 800);
    if (q >= 0) {
        pass_to(p, q, kind, through);
    } else {
        int d = kind == K_LOB ? 1300 : 900;
        kick_to(p, kind, (p->x >> 4) + ((isin(ang) * d) >> 12), (p->z >> 4) + ((icos(ang) * d) >> 12));
    }
}

/* Schuss aufs Tor; power 0..40, aimZ = Zielpunkt auf der Torlinie (cm), spread = Streuung */
static void shoot(Player *p, int power, int aimZ, int spread)
{
    int gx = side[p->team] * HALF_L, ang, v, vh;
    ang = angle_cm(p->x >> 4, p->z >> 4, gx, aimZ) + rnd(spread * 2 + 1) - spread;
    v = 380 + power * 8;
    vh = 18 + power * power / 12 + rnd(12);
    start_kick(p, K_SHOT, (isin(ang) * v) >> 12, (icos(ang) * v) >> 12, vh);
    p->yaw = ang & 4095;
}

static void human_shot(Player *p, int power, int stickZ)
{
    int aim;
    if (stickZ > 0) aim = GOAL_W - 28;
    else if (stickZ < 0) aim = -(GOAL_W - 28);
    else aim = (p->z > 0 ? -1 : 1) * 70;              /* ohne Richtung: ins lange Eck */
    shoot(p, power, aim, 14 + power * 25 / 40);
}

static void start_slide(Player *p)
{
    player_set(p, S_SLIDE, 3);
    p->dz = p->yaw;
    p->dv = 190;
    p->charge = 0;
    p->kind = 0;                                 /* wird 1, sobald die Graetsche den Ball trifft */
}

static void start_tackle(Player *p)
{
    player_set(p, S_TACKLE, 2);
    p->charge = 0;
}

static void fall_down(Player *p, int rise)
{
    if (ball.owner == pidx(p)) ball.owner = -1;
    player_set(p, S_DOWN, 4);
    p->rise = rise;
    p->charge = 0;
    p->recv = 0;
}

/* Graetsche oder Tackling trifft den Ball (Fusspunkt fx, fz in 1/16 cm); 1 = getroffen */
static int poke_ball(Player *p, int fx, int fz, int reach, int power)
{
    int d;
    if (ball.h > 50 << 4 || ball.goal) return 0;
    if (ball.owner >= 0 && P[ball.owner].team == p->team) return 0;
    if (ball.owner >= 0 && P[ball.owner].num == 0) return 0;
    d = len2((ball.x - fx) >> 4, (ball.z - fz) >> 4);
    if (d > reach) return 0;
    if (ball.owner >= 0) P[ball.owner].noTouch = 26;
    ball.owner = -1;
    ball.vx = (isin(p->yaw) * power) >> 12;
    ball.vz = (icos(p->yaw) * power) >> 12;
    ball.vx += rnd(61) - 30;
    ball.vz += rnd(61) - 30;
    ball.vh = 0;
    ball.last = pidx(p);
    ball.lastTeam = p->team;
    ball.shot = 0;
    ball.age = 0;
    p->noTouch = 0;
    kick_sound(120);
    return 1;
}

/*
 * Foul: die Graetsche hat nur den Gegner getroffen. Pfiff, Freistoss fuer die andere Mannschaft
 * an der Stelle des Balls (im eigenen Strafraum gibt es keinen Elfmeter, nur einen Freistoss).
 */
static void foul(Player *victim)
{
    if (game != G_PLAY) return;
    sound_fx(&sndWhistle, 0x3000);
    foulTeam = victim->team;
    foulX = clampi(ball.x >> 4, -HALF_L + 250, HALF_L - 250);
    foulZ = clampi(ball.z >> 4, -HALF_W + 120, HALF_W - 120);
    set_game(G_FOUL);
}

/* Kopfball: Richtung Tor des Gegners, Verteidiger koepfen nur weg */
static void header(Player *p)
{
    int d = side[p->team], ang, v = 300;
    int toGoal = angle_cm(p->x >> 4, p->z >> 4, d * HALF_L, rnd(161) - 80);
    int dist = len2(d * HALF_L - (p->x >> 4), p->z >> 4);
    ang = dist < 900 ? toGoal : (d > 0 ? 1024 : 3072) + rnd(801) - 400;
    if (dist < 900) v = 420;
    player_set(p, S_HEAD, 2);
    p->airV = 80;
    ball.vx = (isin(ang) * v) >> 12;
    ball.vz = (icos(ang) * v) >> 12;
    ball.vh = dist < 900 ? -10 : 60;
    ball.last = pidx(p);
    ball.lastTeam = p->team;
    ball.shot = dist < 900;
    ball.age = 0;
    p->yaw = ang & 4095;
    p->noTouch = 14;
    kick_sound(200);
    clear_receivers();
}

/* Torwart: fangen oder abwehren */
static void keeper_save(Player *k, int speed)
{
    int catchIt = speed < keeperCatch[difficulty] || (speed < keeperCatch[difficulty] + 120 && rnd(3) == 0);
    clear_receivers();
    ball.shot = 0;
    if (catchIt) {
        ball.owner = pidx(k);
        ball.last = pidx(k);
        ball.lastTeam = k->team;
        ball.vx = ball.vz = ball.vh = 0;
        if (k->state != S_DIVE) {
            player_set(k, S_HOLD, 3);
            k->vx = k->vz = 0;
        }
        kick_sound(60);
        return;
    }
    /* abklatschen: zurueck ins Feld und zur Seite */
    ball.vx = -ball.vx * 3 / 8 + side[k->team] * 40;
    ball.vz = ball.vz / 2 + rnd(201) - 100;
    ball.vh = 40 + rnd(50);
    ball.last = pidx(k);
    ball.lastTeam = k->team;
    k->noTouch = 24;
    kick_sound(160);
}

static void take_ball(Player *p)
{
    ball.owner = pidx(p);
    ball.last = pidx(p);
    ball.lastTeam = p->team;
    ball.vh = 0;
    ball.h = 0;
    ball.shot = 0;
    p->onBall = 0;
    p->think = 0;
    clear_receivers();
    if (ctrl[p->team] >= 0 && p->num != 0) ctrl[p->team] = pidx(p);
    if (p->queued && p->queuedT > 0) {                /* Direktabnahme */
        if (p->queued == ACT_SHOT) human_shot(p, 22, 0);
        else pass_dir(p, p->wantYaw, K_PASS, 0);
        p->queued = 0;
    }
}

/* freier Ball: wer bekommt ihn? Torwart faengt, Kopfball, Annahme, Abprallen */
static void ball_contacts(void)
{
    int i, best = -1, bestD = 9999, bx, bz, bh, speed;
    if (ball.owner >= 0 || ball.goal) return;
    bx = ball.x >> 4;
    bz = ball.z >> 4;
    bh = ball.h >> 4;
    speed = len2(ball.vx, ball.vz);
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int px = p->x >> 4, pz = p->z >> 4, d;
        if (p->noTouch) continue;
        d = len2(bx - px, bz - pz);
        if (p->num == 0 && in_area(p->team, px, pz)) {               /* Torwart: Haende */
            if (p->state == S_DIVE && p->t < 26) {
                int z0 = pz - 30 * p->dv, z1 = pz + 150 * p->dv;
                if (z0 > z1) { int s = z0; z0 = z1; z1 = s; }
                if (iabs(bx - px) < 50 && bz > z0 && bz < z1 && bh < 220) {
                    keeper_save(p, speed);
                    return;
                }
            } else if ((p->state == S_PLAY || p->state == S_HOLD) && d < 62 && bh < 235) {
                keeper_save(p, speed);
                return;
            }
            continue;
        }
        if (p->state != S_PLAY || p->air) continue;
        if (bh < 75 && d < 44 && d < bestD) {
            best = i;
            bestD = d;
        } else if (bh >= 140 && bh < 215 && d < 40 && ball.vh <= 20) {
            header(p);
            return;
        }
    }
    if (best >= 0) {
        Player *p = &P[best];
        if (speed > 470 && !p->recv && ball.lastTeam != p->team) {   /* scharfer Schuss: prallt ab */
            ball.vx = -ball.vx / 4 + rnd(81) - 40;
            ball.vz = -ball.vz / 4 + rnd(81) - 40;
            ball.vh = 30 + rnd(40);
            ball.last = best;
            ball.lastTeam = p->team;
            ball.shot = 0;
            p->noTouch = 10;
            kick_sound(100);
            return;
        }
        take_ball(p);
    }
}

/* ================================================================== Spieler bewegen */

static void steer(Player *p, int txcm, int tzcm, int speed)
{
    int dx = txcm - (p->x >> 4), dz = tzcm - (p->z >> 4), d = len2(dx, dz);
    if (d < 25) {
        p->want = 0;
        p->wantYaw = angle_cm(p->x >> 4, p->z >> 4, ball.x >> 4, ball.z >> 4);
        return;
    }
    p->wantYaw = r3d_atan2(dx, dz) & 4095;
    p->want = d < 200 ? speed * d / 200 + 20 : speed;
    if (p->want > speed) p->want = speed;
}

static int turn_to(int from, int to, int rate)
{
    int d = r3d_angle_diff(to, from);
    if (d > rate) d = rate;
    if (d < -rate) d = -rate;
    return (from + d) & 4095;
}

/* Schritt eines Spielers: Zustaende, Laufen, Ball beruehren */
static void player_step(Player *p)
{
    int sp, tvx, tvz, i;
    p->t++;
    if (p->blend > 0) p->blend--;
    if (p->noTouch) p->noTouch--;
    if (p->queuedT) p->queuedT--;
    if (p->air || p->airV) {                          /* Sprung (Kopfball, Jubel) */
        p->air += p->airV;
        p->airV -= 6;
        if (p->air <= 0) p->air = p->airV = 0;
    }
    switch (p->state) {
    case S_KICK:
        p->vx = p->vx * 13 / 16;
        p->vz = p->vz * 13 / 16;
        if (p->t == p->hit) {
            if (ball.owner == pidx(p) || (ball.owner < 0 && ball_cm_dist(p) < 70 && ball.h < (60 << 4))) {
                ball_release(p, p->kvx, p->kvz, p->kvh, p->kind == K_SHOT);
                kick_sound(len2(p->kvx, p->kvz) / 2);
            }
        }
        if (p->t >= keys_length(kShot, NKEYS(kShot)) || (p->kind == K_PASS && p->t >= keys_length(kPass, NKEYS(kPass))))
            player_set(p, S_PLAY, 4);
        break;
    case S_TACKLE:
        if (p->t < 8) {
            p->vx = (isin(p->yaw) * 90) >> 12;
            p->vz = (icos(p->yaw) * 90) >> 12;
        } else {
            p->vx = p->vz = 0;
        }
        if (p->t >= 3 && p->t <= 10)
            poke_ball(p, p->x + ((isin(p->yaw) * 55) >> 8), p->z + ((icos(p->yaw) * 55) >> 8), 42, 140);
        if (p->t >= keys_length(kTackle, NKEYS(kTackle))) player_set(p, S_PLAY, 4);
        break;
    case S_SLIDE:
        p->vx = (isin(p->dz) * p->dv) >> 12;
        p->vz = (icos(p->dz) * p->dv) >> 12;
        p->dv = p->dv > 5 ? p->dv - 5 : 0;
        if (p->t >= 3 && p->t <= 30) {
            int fx = p->x + ((isin(p->dz) * 80) >> 8), fz = p->z + ((icos(p->dz) * 80) >> 8);
            if (poke_ball(p, fx, fz, 48, 230)) p->kind = 1;      /* Ball gespielt: sauber */
            for (i = 0; i < NP; i++) {                /* Gegner ueber die Beine stolpern lassen */
                Player *o = &P[i];
                if (o->team == p->team || o->state == S_DOWN || o->state == S_HOLD || o->num == 0) continue;
                if (!p->kind && len2((o->x - fx) >> 4, (o->z - fz) >> 4) < 46) {
                    fall_down(o, 40 + rnd(20));
                    foul(o);                                     /* nur den Gegner getroffen */
                }
            }
        }
        if (p->t >= 64) player_set(p, S_PLAY, 4);
        break;
    case S_DOWN:
        p->vx = p->vx * 12 / 16;
        p->vz = p->vz * 12 / 16;
        if (p->t >= p->rise + 26) player_set(p, S_PLAY, 4);
        break;
    case S_DIVE:
        if (p->t < 18) {
            /* zur Seite fliegen (Richtung dv = +1/-1 in z) */
            p->vx = 0;
            p->vz = p->dv * keeperDive[difficulty];
        } else {
            p->vx = p->vz = 0;
        }
        if (p->t >= 62) player_set(p, ball.owner == pidx(p) ? S_HOLD : S_PLAY, 4);
        break;
    case S_HOLD:
        p->vx = p->vz = 0;
        break;
    case S_THROW:
        if (p->t == THROW_HIT && ball.owner == pidx(p)) {
            ball.h = 150 << 4;
            ball_release(p, p->kvx, p->kvz, p->kvh, 0);
        }
        if (p->t >= keys_length(kThrow, NKEYS(kThrow))) player_set(p, S_PLAY, 4);
        break;
    case S_HEAD:
        p->vx = p->vx * 12 / 16;
        p->vz = p->vz * 12 / 16;
        if (p->t >= keys_length(kHead, NKEYS(kHead))) player_set(p, S_PLAY, 4);
        break;
    case S_CHEER:
    case S_SAD:
        tvx = (isin(p->wantYaw) * p->want) >> 12;
        tvz = (icos(p->wantYaw) * p->want) >> 12;
        p->vx += clampi(tvx - p->vx, -ACC, ACC);
        p->vz += clampi(tvz - p->vz, -ACC, ACC);
        if (p->want > 20) p->yaw = turn_to(p->yaw, p->wantYaw, 200);
        if (p->state == S_CHEER && (p->num & 1) && !p->air && p->want < 40 && rnd(30) == 0) p->airV = 64;
        break;
    default:   /* S_PLAY */
        sp = p->want;
        if (ball.owner == pidx(p)) sp = sp * 88 / 100;
        if (p->charge) sp = sp * 60 / 100;
        tvx = (isin(p->wantYaw) * sp) >> 12;
        tvz = (icos(p->wantYaw) * sp) >> 12;
        p->vx += clampi(tvx - p->vx, -ACC, ACC);
        p->vz += clampi(tvz - p->vz, -ACC, ACC);
        sp = len2(p->vx, p->vz);
        if (sp > 30) p->yaw = turn_to(p->yaw, r3d_atan2(p->vx, p->vz) & 4095, ball.owner == pidx(p) ? 120 : 200);
        else if (p->num == 0 || ball.owner != pidx(p))
            p->yaw = turn_to(p->yaw, angle_cm(p->x >> 4, p->z >> 4, ball.x >> 4, ball.z >> 4), 90);
        else p->yaw = turn_to(p->yaw, p->wantYaw, 120);
        p->phase = (p->phase + sp * 5 / 8) & 4095;
        if (ball.owner == pidx(p)) p->onBall++;
        break;
    }
    p->x += p->vx;
    p->z += p->vz;
    p->x = clampi(p->x, (-HALF_L + 25) << 4, (HALF_L - 25) << 4);
    p->z = clampi(p->z, (-HALF_W + 25) << 4, (HALF_W - 25) << 4);
}

/* Spieler duerfen sich nicht durchdringen */
static void separate(void)
{
    int i, j;
    for (i = 0; i < NP; i++)
        for (j = i + 1; j < NP; j++) {
            Player *a = &P[i], *b = &P[j];
            int dx = (b->x - a->x) >> 4, dz = (b->z - a->z) >> 4, d, push;
            if (iabs(dx) > 48 || iabs(dz) > 48) continue;
            d = len2(dx, dz);
            if (d >= 48) continue;
            if (d < 1) { dx = 1; d = 1; }
            push = ((48 - d) << 4) / 2;
            a->x -= dx * push / d;
            a->z -= dz * push / d;
            b->x += dx * push / d;
            b->z += dz * push / d;
        }
}

/* ================================================================== KI */

/* Heimatposition in der Formation (cm), wandert mit dem Ball */
static void home_pos(const Player *p, int *hx, int *hz)
{
    int d = side[p->team], bx = (ball.x >> 4) * d, x;
    x = form[p->num][0] + bx * 55 / 100;
    if (poss == p->team) x += 260;
    else if (poss >= 0) x -= 220;
    if (p->num <= 2) x = clampi(x, -1500, 500);       /* Abwehr */
    else x = clampi(x, -700, 1450);                   /* Sturm */
    *hx = x * d;
    *hz = clampi(form[p->num][1] + (ball.z >> 4) * 30 / 100, -870, 870);
}

/* Teamlage: wer hat den Ball, wer laeuft hin, wer stoert, wer deckt */
static void team_think(void)
{
    int t, i, bx = (ball.x + ball.vx * 14) >> 4, bz = (ball.z + ball.vz * 14) >> 4;
    bx = clampi(bx, -HALF_L, HALF_L);
    bz = clampi(bz, -HALF_W, HALF_W);
    poss = ball.owner >= 0 ? P[ball.owner].team : -1;
    for (t = 0; t < 2; t++) {
        int bestC = -1, dC = 99999, bestP = -1, dP = 99999, bestM = -1, dM = 99999;
        for (i = 0; i < NP; i++) {
            Player *p = &P[i];
            int d;
            if (p->team != t || p->num == 0 || p->state == S_DOWN) continue;
            d = len2(bx - (p->x >> 4), bz - (p->z >> 4));
            if (d < dC) { dC = d; bestC = i; }
            if (poss >= 0 && poss != t) {
                d = pdist(p, &P[ball.owner]);
                if (d < dP) { dP = d; bestP = i; }
            }
        }
        /* Torwart holt freie Baelle im Strafraum selbst */
        for (i = 0; i < NP; i++)
            if (P[i].team == t && P[i].num == 0 && in_area(t, bx, bz) && ball.owner < 0 &&
                len2(bx - (P[i].x >> 4), bz - (P[i].z >> 4)) < dC + 60) bestC = i;
        chaser[t] = bestC;
        presser[t] = bestP;
        /* Deckung: der zweitnaechste nimmt den gefaehrlichsten Angreifer (am naechsten am eigenen Tor) */
        if (poss >= 0 && poss != t) {
            int gx = -side[t] * HALF_L, danger = -1, dd = 99999;
            for (i = 0; i < NP; i++) {
                Player *o = &P[i];
                int d;
                if (o->team == t || o->num == 0 || i == ball.owner) continue;
                d = len2((o->x >> 4) - gx, o->z >> 4);
                if (d < dd) { dd = d; danger = i; }
            }
            if (danger >= 0)
                for (i = 0; i < NP; i++) {
                    Player *p = &P[i];
                    int d;
                    if (p->team != t || p->num == 0 || i == bestP) continue;
                    d = pdist(p, &P[danger]);
                    if (d < dM) { dM = d; bestM = i; }
                }
            marker[t] = bestM >= 0 ? bestM * 16 + danger : -1;
        } else {
            marker[t] = -1;
        }
    }
}

/* Ballfuehrer der KI: schiessen, passen oder dribbeln */
static void carrier_ai(Player *p)
{
    int d = side[p->team], gx = d * HALF_L, px = p->x >> 4, pz = p->z >> 4;
    int dg = len2(gx - px, pz), toGoal = angle_cm(px, pz, gx, 0), i, near = 9999, nearAng = 0, ax = 0, az = 0;
    for (i = 0; i < NP; i++) {
        const Player *o = &P[i];
        int ox, oz, od;
        if (o->team == p->team) continue;
        ox = (o->x >> 4) - px;
        oz = (o->z >> 4) - pz;
        od = len2(ox, oz);
        if (od < 320 && od > 0) {                    /* weg von Gegnern in der Naehe */
            ax -= ox * (320 - od) / od;
            az -= oz * (320 - od) / od;
        }
        if (od < near && o->num != 0) {
            near = od;
            nearAng = r3d_atan2(ox, oz);
        }
    }
    if (p->think > 0) {
        p->think--;
    } else {
        p->think = aiThink[difficulty] + rnd(6);
        /* schiessen: nah genug und nicht zu spitz */
        if (dg < 1150 && iabs(pz) < 700 && (dg < 650 || rnd(100) < 22)) {
            const Player *k = &P[p->team ? 0 : 5];
            int aim = (k->z > 0 ? -1 : 1) * (GOAL_W - 35);
            shoot(p, clampi(18 + dg / 70, 18, 36), aim, aiAim[difficulty]);
            return;
        }
        /* bedraengt: abspielen */
        if (near < 170 && iabs(r3d_angle_diff(nearAng, toGoal)) < 1100 && rnd(100) < 55) {
            int q = choose_pass(p, toGoal, 1700);
            if (q >= 0 && pass_danger(p, P[q].x >> 4, P[q].z >> 4) < 400) {
                pass_to(p, q, rnd(5) == 0 ? K_LOB : K_PASS, 0);
                return;
            }
        }
        /* lange am Ball: einen besser stehenden Mitspieler suchen */
        if (p->onBall > 70 && rnd(100) < 25) {
            int q = choose_pass(p, toGoal, 900);
            if (q >= 0 && (P[q].x >> 4) * d > px * d + 100 && pass_danger(p, P[q].x >> 4, P[q].z >> 4) < 300) {
                pass_to(p, q, K_PASS, rnd(3) == 0);
                return;
            }
        }
    }
    /* dribbeln Richtung Tor, an Gegnern vorbei */
    ax += (isin(toGoal) * 300) >> 12;
    az += (icos(toGoal) * 300) >> 12;
    if (iabs(pz) > HALF_W - 120) az -= isign(pz) * 200;  /* nicht an der Bande kleben */
    p->wantYaw = r3d_atan2(ax, az) & 4095;
    p->want = near > 400 ? SPRINT_V : RUN_V;
}

/* Torwart: stellen, auf Schuesse reagieren, Ball abwerfen */
static void keeper_ai(Player *k)
{
    int d = side[k->team], gx = -d * HALF_L, kx = k->x >> 4, kz = k->z >> 4, bx = ball.x >> 4, bz = ball.z >> 4;
    int tx, tz, dist;
    if (k->state == S_HOLD) {
        if (k->t > (ctrl[k->team] >= 0 ? 70 : 55)) {                  /* abwerfen */
            int q = choose_pass(k, d > 0 ? 1024 : 3072, 1500), tdx, tdz, td, ang, v;
            if (q < 0) q = k->team * 5 + 1 + rnd(4);
            tdx = (P[q].x >> 4) - kx;
            tdz = (P[q].z >> 4) - kz;
            td = len2(tdx, tdz);
            ang = r3d_atan2(tdx, tdz);
            v = clampi(160 + td * 90 / 1000, 160, 380);
            k->kvx = (isin(ang) * v) >> 12;
            k->kvz = (icos(ang) * v) >> 12;
            k->kvh = 30;
            k->yaw = ang & 4095;
            player_set(k, S_THROW, 4);
            clear_receivers();
            P[q].recv = 1;
            P[q].tx = P[q].x >> 4;
            P[q].tz = P[q].z >> 4;
            if (ctrl[k->team] >= 0) ctrl[k->team] = q;
        }
        return;
    }
    if (k->state != S_PLAY) return;
    /* Schuss kommt: wo kreuzt der Ball meine Linie? */
    if (ball.owner < 0 && ball.vx * d < -150 && iabs(bx - gx) < 2200) {
        int steps = ((kx - bx) << 4) / (ball.vx ? ball.vx : 1);
        if (steps > 0 && steps < 70) {
            int zc = bz + ((ball.vz * steps) >> 4), hc = (ball.h + ball.vh * steps - GRAV * steps * steps / 2) >> 4;
            int dz = zc - kz;
            if (iabs(zc) < GOAL_W + 50 && hc < GOAL_H + 40 && iabs(dz) > 50 &&
                ball.age >= keeperReact[difficulty] && iabs(dz) < 260) {
                player_set(k, S_DIVE, 3);
                k->dv = isign(dz);
                /* Pose nach links oder rechts (rechts = in Blickrichtung rechte Hand) */
                k->mirror = (-isin(k->yaw) * dz) < 0;
                k->noTouch = 0;
                return;
            }
        }
    }
    /* freier Ball im Strafraum, ich bin am naechsten: holen */
    if (chaser[k->team] == pidx(k)) {
        steer(k, bx, bz, RUN_V);
        return;
    }
    /* stellen: zwischen Ball und Tormitte, etwas vor der Linie */
    dist = len2(bx - gx, bz);
    tx = gx + d * clampi(50 + dist / 9, 50, 260);
    tz = clampi(bz * 30 / 100, -(GOAL_W - 20), GOAL_W - 20);
    steer(k, tx, tz, RUN_V * 80 / 100);
}

/* Feldspieler der KI */
static void ai_player(Player *p)
{
    int hx, hz, i = pidx(p);
    if (p->num == 0) {
        keeper_ai(p);
        return;
    }
    if (p->state != S_PLAY) return;
    if (ball.owner == i) {
        carrier_ai(p);
        return;
    }
    if (p->recv && ball.owner < 0) {                  /* Pass kommt: entgegenlaufen */
        int bx = ball.x >> 4, bz = ball.z >> 4;
        if (len2(bx - (p->x >> 4), bz - (p->z >> 4)) < 300) steer(p, bx, bz, RUN_V);
        else steer(p, p->tx, p->tz, RUN_V);
        return;
    }
    if (poss < 0 && chaser[p->team] == i) {           /* freier Ball */
        steer(p, (ball.x + ball.vx * 10) >> 4, (ball.z + ball.vz * 10) >> 4, SPRINT_V);
        return;
    }
    if (poss >= 0 && poss != p->team) {
        Player *c = &P[ball.owner];
        if (presser[p->team] == i && !(c->num == 0 && c->state == S_HOLD)) {
            /* stoeren: zwischen Ballfuehrer und eigenes Tor, dann angreifen */
            int gx = -side[p->team] * HALF_L, cx = c->x >> 4, cz = c->z >> 4;
            int a = angle_cm(cx, cz, gx, 0), d = pdist(p, c);
            steer(p, cx + ((isin(a) * 55) >> 12), cz + ((icos(a) * 55) >> 12), d > 250 ? SPRINT_V : RUN_V);
            /* erst eine Weile dranbleiben, dann angreifen: so hat der Ballfuehrer Zeit zu reagieren */
            if (d < 120) p->think++;
            else p->think = 0;
            if (p->noTouch == 0 && d < 95 && p->think > aiPatience[difficulty] && rnd(1000) < aiTackle[difficulty]) {
                p->yaw = angle_cm(p->x >> 4, p->z >> 4, ball.x >> 4, ball.z >> 4);
                if (rnd(5) == 0 && d < 80) start_slide(p);
                else start_tackle(p);
                p->think = 0;
            }
            return;
        }
        if (marker[p->team] >= 0 && marker[p->team] / 16 == i) {
            /* decken: zwischen Gegner und eigenes Tor */
            Player *o = &P[marker[p->team] & 15];
            int gx = -side[p->team] * HALF_L;
            steer(p, ((o->x >> 4) * 70 + gx * 30) / 100, (o->z >> 4) * 85 / 100, RUN_V);
            return;
        }
    }
    home_pos(p, &hx, &hz);
    if (poss == p->team) {                            /* anbieten: Abstand zum naechsten Gegner */
        int j;
        for (j = 0; j < NP; j++) {
            Player *o = &P[j];
            int dx, dz;
            if (o->team == p->team) continue;
            dx = (o->x >> 4) - hx;
            dz = (o->z >> 4) - hz;
            if (iabs(dx) < 180 && iabs(dz) < 180) hz -= isign(dz) * (180 - iabs(dz));
        }
        hz = clampi(hz, -870, 870);
    }
    steer(p, hx, hz, RUN_V);
}

/* ================================================================== Steuerung */

static void switch_player(int team, int except)
{
    int i, best = -1, bd = 99999;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int d;
        if (p->team != team || p->num == 0 || i == except) continue;
        d = ball_cm_dist(p);
        if (p->state == S_DOWN || p->state == S_SLIDE) d += 400;
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) ctrl[team] = best;
}

static void human_control(int team, int port)
{
    Player *p;
    int ix = 0, iz = 0, has;
    if (ctrl[team] < 0) return;
    p = &P[ctrl[team]];
    has = ball.owner == ctrl[team];
    if (pad_held(port, PADLright)) ix++;
    if (pad_held(port, PADLleft)) ix--;
    if (pad_held(port, PADLup)) iz++;
    if (pad_held(port, PADLdown)) iz--;
    if (ix || iz) {
        p->wantYaw = r3d_atan2(ix, iz) & 4095;
        p->want = pad_held(port, PADR1) ? SPRINT_V : RUN_V;
    } else if (p->recv && ball.owner < 0) {
        int bx = ball.x >> 4, bz = ball.z >> 4;       /* ohne Eingabe dem Pass entgegen */
        if (len2(bx - (p->x >> 4), bz - (p->z >> 4)) < 300) steer(p, bx, bz, RUN_V);
        else steer(p, p->tx, p->tz, RUN_V);
    } else {
        p->want = 0;
    }
    if (p->state != S_PLAY) {
        if (pad_pressed(port, PADRdown) && ball.owner != ctrl[team]) switch_player(team, ctrl[team]);
        return;
    }
    if (has && p->num != 0) {
        int dir = (ix || iz) ? p->wantYaw : p->yaw;
        if (p->charge) {                              /* Schuss: so lange Viereck gehalten wird */
            p->charge++;
            if (!pad_held(port, PADRleft) || p->charge >= 40) {
                human_shot(p, p->charge, iz);
                return;
            }
        } else if (pad_pressed(port, PADRleft)) {
            p->charge = 1;
        } else if (pad_pressed(port, PADRdown)) {
            pass_dir(p, dir, K_PASS, 0);
        } else if (pad_pressed(port, PADRright)) {
            pass_dir(p, dir, K_LOB, 0);
        } else if (pad_pressed(port, PADRup)) {
            pass_dir(p, dir, K_PASS, 1);
        }
        return;
    }
    p->charge = 0;
    if (ball.owner >= 0 && P[ball.owner].team == team) return;    /* Torwart hat den Ball */
    {
        int near = ball.owner < 0 && ball_cm_dist(p) < 260;
        if (pad_pressed(port, PADRdown)) {
            if (near && p->recv) {                    /* Direktpass, sobald der Ball da ist */
                p->queued = ACT_PASS;
                p->queuedT = 24;
            } else {
                switch_player(team, ctrl[team]);
            }
        }
        if (pad_pressed(port, PADRleft)) {
            if (near && (p->recv || ball.lastTeam == team)) {
                p->queued = ACT_SHOT;
                p->queuedT = 24;
            } else {
                start_slide(p);
            }
        }
        if (pad_pressed(port, PADRright)) start_tackle(p);
    }
}

/* ================================================================== Spielablauf */

/* Aufstellung zum Anstoss; kick = Mannschaft mit Anstoss */
static void line_up(int kick)
{
    int i;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int d = side[p->team], x = form[p->num][0], z = form[p->num][1];
        if (p->num >= 3) x = p->team == kick ? -60 : -360;
        if (p->team == kick && p->num == 4) { x = -40; z = 0; }
        if (p->team == kick && p->num == 3) { x = -180; z = -300; }
        if (p->team != kick && p->num >= 3) z = z * 3 / 4;
        p->x = (x * d) << 4;
        p->z = z << 4;
        p->vx = p->vz = 0;
        p->want = 0;
        p->yaw = d > 0 ? 1024 : 3072;
        p->wantYaw = p->yaw;
        p->charge = p->queued = p->recv = p->noTouch = p->air = p->airV = 0;
        player_set(p, S_PLAY, 1);
        p->blend = 0;                            /* sofort in der neuen Pose */
    }
    ball.x = ball.z = ball.h = 0;
    ball.vx = ball.vz = ball.vh = 0;
    ball.goal = 0;
    ball.shot = 0;
    ball.owner = kick * 5 + 4;
    ball.last = ball.owner;
    ball.lastTeam = kick;
    P[ball.owner].x = (-side[kick] * 30) << 4;
    if (ctrl[0] >= 0) ctrl[0] = kick == 0 ? 4 : 3;
    if (ctrl[1] >= 0) ctrl[1] = kick == 1 ? 9 : 8;
    camTx = camX = 0;
}

static void setup_teams(void)
{
    int i;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        p->team = i / 5;
        p->num = i % 5;
        p->mesh = &meshTeam[teamOf[p->team]][p->num == 0 ? 2 : (p->num & 1) ? 0 : 1];
        skel_init(&p->skel, p->mesh, kickerBones, NB);
        p->phase = rnd(4096);
    }
    side[0] = 1;
    side[1] = -1;
}

/* Spielzeit in der Anzeige: 2 x 20 Minuten, so schnell, dass es in matchMinutes echten Minuten vorbei ist */
static int shown_seconds(void)
{
    return clockT * 40 / (matchMinutes[matchLen] * 60);
}

/* ------------------------------------------------------------------ Wiederholung */

typedef struct {
    short x, z, yaw;
    u_char rot[NB][3];
    u_char air, pad;
} RecPlayer;
typedef struct {
    short bx, bz, bh, brx, brz;
    RecPlayer p[NP];
} RecFrame;
static RecFrame rec[REC_N];
static int recHead, recCount, replayT;

static void record(void)
{
    RecFrame *f = &rec[recHead];
    int i, b;
    f->bx = ball.x >> 4;
    f->bz = ball.z >> 4;
    f->bh = ball.h >> 4;
    f->brx = ball.rot.vx;
    f->brz = ball.rot.vz;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        RecPlayer *r = &f->p[i];
        r->x = p->x >> 4;
        r->z = p->z >> 4;
        r->yaw = p->yaw;
        r->air = p->air >> 4;
        for (b = 0; b < NB; b++) {
            r->rot[b][0] = (p->skel.rot[b].vx >> 4) & 255;
            r->rot[b][1] = (p->skel.rot[b].vy >> 4) & 255;
            r->rot[b][2] = (p->skel.rot[b].vz >> 4) & 255;
        }
    }
    recHead = (recHead + 1) % REC_N;
    if (recCount < REC_N) recCount++;
}

/* ------------------------------------------------------------------ Tore, Halbzeit, Anstoss */

static void goal_scored(int s)
{
    int t = side[0] == s ? 0 : 1, i;
    if (game != G_PLAY) return;
    score[t]++;
    lastGoalSide = s;
    kickTeam = t ^ 1;
    scorer = ball.lastTeam == t ? ball.last : t * 5 + 4;
    sound_fx(&sndNet, 0x3800);
    if (!demo) sound_fx(&sndCheer, 0x3fff);
    set_game(G_GOAL);
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        p->charge = 0;
        if (p->state == S_DOWN || p->state == S_DIVE || p->state == S_SLIDE) continue;
        player_set(p, p->team == t ? S_CHEER : S_SAD, 8);
        p->want = 0;
    }
}

static void start_kickoff(int team)
{
    line_up(team);
    recCount = recHead = 0;                      /* die Wiederholung zeigt nur Szenen nach dem Anstoss */
    set_game(G_KICKOFF);
    fade = 4;
}

static void start_match(void)
{
    int i;
    setup_teams();
    score[0] = score[1] = 0;
    half = 0;
    clockT = 0;
    recCount = recHead = 0;
    ctrl[0] = demo ? -1 : 4;
    ctrl[1] = humans == 2 ? 9 : -1;
    for (i = 0; i < 2; i++) bulge[i] = 0;
    line_up(0);
}

/* ================================================================== Spielschritt */

static void play_step(int clockRuns)
{
    int i;
    if (clockRuns) clockT++;
    human_control(0, 0);
    human_control(1, 1);
    team_think();
    for (i = 0; i < NP; i++)
        if (!is_human(&P[i])) ai_player(&P[i]);
    for (i = 0; i < NP; i++) player_step(&P[i]);
    separate();
    if (ball.owner >= 0 && P[ball.owner].state != S_PLAY && P[ball.owner].state != S_KICK &&
        P[ball.owner].state != S_HOLD && P[ball.owner].state != S_DIVE && P[ball.owner].state != S_THROW) ball.owner = -1;
    ball_step();
    ball_contacts();
    /* der Gegner hat den Ball: der Controller springt zum naechsten eigenen Spieler.
       Liegt der gesteuerte Spieler am Boden, uebernimmt sofort ein anderer. */
    for (i = 0; i < 2; i++) {
        if (ctrl[i] < 0) continue;
        if (P[ctrl[i]].state == S_DOWN) switch_player(i, ctrl[i]);
        else if (ball.owner >= 0 && P[ball.owner].team != i && P[ctrl[i]].state == S_PLAY &&
                 ball_cm_dist(&P[ctrl[i]]) > 350 && (frame & 15) == 0) switch_player(i, -1);
    }
}

/* Freistoss ausfuehren: Ball an die Stelle des Fouls, der naechste Spieler der gefoulten Mannschaft
   steht dahinter, die Gegner gehen auf Abstand */
static void free_kick(void)
{
    int i, best = -1, bd = 99999, d = side[foulTeam];
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int dist;
        if (p->team != foulTeam || p->num == 0 || p->state == S_DOWN) continue;
        dist = len2((p->x >> 4) - foulX, (p->z >> 4) - foulZ);
        if (dist < bd) { bd = dist; best = i; }
    }
    if (best < 0) best = foulTeam * 5 + 1;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int dx = (p->x >> 4) - foulX, dz = (p->z >> 4) - foulZ, dist = len2(dx, dz);
        if (p->team == foulTeam || p->num == 0 || dist >= 300) continue;
        if (dist < 1) { dx = d; dist = 1; }
        p->x = clampi(foulX + dx * 300 / dist, -HALF_L + 30, HALF_L - 30) << 4;
        p->z = clampi(foulZ + dz * 300 / dist, -HALF_W + 30, HALF_W - 30) << 4;
    }
    ball.x = foulX << 4;
    ball.z = foulZ << 4;
    ball.h = ball.vx = ball.vz = ball.vh = 0;
    P[best].x = (foulX - d * 30) << 4;
    P[best].z = foulZ << 4;
    P[best].vx = P[best].vz = 0;
    P[best].yaw = d > 0 ? 1024 : 3072;
    if (P[best].state != S_PLAY) player_set(&P[best], S_PLAY, 1);
    take_ball(&P[best]);
    fade = 4;
}

/* Netz ausbeulen, solange der Ball darin liegt */
static void update_nets(void)
{
    int s;
    for (s = 0; s < 2; s++) {
        int want = ball.goal == (s ? 1 : -1) ? 4096 : 0;
        bulge[s] += (want - bulge[s]) / 6;
    }
}

static void camera_follow(void)
{
    int want = (ball.x >> 4) + ((ball.vx * 12) >> 4);
    camTx = clampi(want, -(HALF_L - 760), HALF_L - 760);
    camX += (camTx - camX) / 14;
    camZ += ((ball.z >> 4) * 40 / 100 + 60 - camZ) / 14;
}

/* ================================================================== Kulisse bauen */

#define GX 9                              /* Rasengitter je Haelfte: 8 x 10 Vierecke */
#define GZ 11
static SVECTOR floorV[2][GX * GZ];
static PsmFace floorF[2][(GX - 1) * (GZ - 1)];
#define NBOARD 36
static SVECTOR boardV[NBOARD * 8];
static PsmFace boardF[NBOARD * 3];
static SVECTOR goalFloorV[8];
static PsmFace goalFloorF[2];
#define NGROUND 48
static SVECTOR groundV[NGROUND * 4];
static PsmFace groundF[NGROUND];
static int nGround;

/* Betonboden um den Kaefig: ein Viereck von (x0, z0) hinten links bis (x1, z1) vorn rechts */
static void ground_quad(int x0, int z0, int x1, int z1, int light)
{
    SVECTOR *v = &groundV[nGround * 4];
    int k, c = 50 + light;
    v[0].vx = x0; v[0].vz = z0;
    v[1].vx = x1; v[1].vz = z0;
    v[2].vx = x0; v[2].vz = z1;
    v[3].vx = x1; v[3].vz = z1;
    for (k = 0; k < 4; k++) v[k].vy = 0;
    mesh_quad(&groundF[nGround], nGround * 4, nGround * 4 + 1, nGround * 4 + 2, nGround * 4 + 3, c + 4, c + 2, c);
    nGround++;
}

static void build_ground(void)
{
    static const short rows[3] = { 0, 350, 900 };    /* Abstand vom Kaefig: hell (Flutlicht), dann dunkler */
    int i, r, s;
    nGround = 0;
    for (r = 0; r < 2; r++)
        for (i = 0; i < 8; i++) {
            int x0 = -2700 + i * 675, x1 = x0 + 675;
            ground_quad(x0, -HALF_W - rows[r], x1, -HALF_W - rows[r + 1], 26 - r * 14);   /* vorn  */
            ground_quad(x0, HALF_W + rows[r + 1], x1, HALF_W + rows[r], 26 - r * 14);     /* hinten */
        }
    for (s = -1; s <= 1; s += 2)                     /* an den Stirnseiten */
        for (r = 0; r < 2; r++)
            for (i = 0; i < 4; i++) {
                int a = s * (HALF_L + rows[r]), b = s * (HALF_L + rows[r + 1]);
                int z0 = HALF_W - i * HALF_W / 2, z1 = z0 - HALF_W / 2;
                ground_quad(a < b ? a : b, z0, a < b ? b : a, z1, 26 - r * 14);
            }
    mesh_init(&groundMesh, groundV, nGround * 4, groundF, nGround);
    mesh_set_sort(&groundMesh, R3D_SORT_FAR, 200);     /* immer hinter Rasen und Torboden */
}

static void build_floor(void)
{
    int h, i, j, n;
    for (h = 0; h < 2; h++) {
        for (j = 0; j < GZ; j++)
            for (i = 0; i < GX; i++) {
                SVECTOR *v = &floorV[h][j * GX + i];
                v->vx = (h ? 0 : -HALF_L) + i * HALF_L / (GX - 1);
                v->vy = 0;
                v->vz = HALF_W - j * 2 * HALF_W / (GZ - 1);
            }
        n = 0;
        for (j = 0; j < GZ - 1; j++)
            for (i = 0; i < GX - 1; i++) {
                int a = j * GX + i, u0 = i * 256 / (GX - 1), u1 = (i + 1) * 256 / (GX - 1);
                int v0 = j * 256 / (GZ - 1), v1 = (j + 1) * 256 / (GZ - 1);
                PsmFace *f = &floorF[h][n++];
                if (u1 > 255) u1 = 255;
                if (v1 > 255) v1 = 255;
                /* von oben gesehen: oben links = hinten links */
                mesh_quad(f, a, a + 1, a + GX, a + GX + 1, 128, 128, 128);
                mesh_face_uv(f, u0, v0, u1, v0, u0, v1, u1, v1, 40, 110, 40);
            }
        mesh_init(h ? &floorR : &floorL, floorV[h], GX * GZ, floorF[h], n);
        mesh_set_texture(h ? &floorR : &floorL, h ? &pitchTex2 : &pitchTex);
        mesh_set_sort(h ? &floorR : &floorL, R3D_SORT_FAR, 0);
    }
    /* Rasen in den Toren */
    for (h = 0; h < 2; h++) {
        int s = h ? 1 : -1;
        SVECTOR *v = &goalFloorV[h * 4];
        v[0].vx = s * HALF_L;            v[0].vz = GOAL_W;
        v[1].vx = s * (HALF_L + GOAL_D); v[1].vz = GOAL_W;
        v[2].vx = s * HALF_L;            v[2].vz = -GOAL_W;
        v[3].vx = s * (HALF_L + GOAL_D); v[3].vz = -GOAL_W;
        for (i = 0; i < 4; i++) v[i].vy = 0;
        if (s > 0) mesh_quad(&goalFloorF[h], h * 4, h * 4 + 1, h * 4 + 2, h * 4 + 3, 36, 92, 34);
        else mesh_quad(&goalFloorF[h], h * 4 + 1, h * 4, h * 4 + 3, h * 4 + 2, 36, 92, 34);
    }
    mesh_init(&goalFloor, goalFloorV, 8, goalFloorF, 2);
    mesh_set_sort(&goalFloor, R3D_SORT_FAR, 0);
}

/* Bande: je Feld vorne Werbung, oben eine Kante, hinten dunkel */
static int nBoard;
static void board_panel(int x0, int z0, int x1, int z1, int ad)
{
    SVECTOR *v = &boardV[nBoard * 8];
    PsmFace *f = &boardF[nBoard * 3];
    int k, nx = -(z1 - z0), nz = x1 - x0, l = len2(nx, nz);
    int tx = nx * 6 / l, tz = nz * 6 / l;          /* 6 cm dick, nach aussen */
    int base = nBoard * 8, u = (ad & 1) * 96, w = (ad >> 1) * 32;
    v[0].vx = x0; v[0].vz = z0; v[0].vy = -BOARD_H;
    v[1].vx = x1; v[1].vz = z1; v[1].vy = -BOARD_H;
    v[2].vx = x0; v[2].vz = z0; v[2].vy = 0;
    v[3].vx = x1; v[3].vz = z1; v[3].vy = 0;
    for (k = 0; k < 4; k++) {
        v[4 + k] = v[k];
        v[4 + k].vx += tx;
        v[4 + k].vz += tz;
    }
    mesh_quad(&f[0], base + 0, base + 1, base + 2, base + 3, 128, 128, 128);    /* innen: Werbung */
    mesh_face_uv(&f[0], u, w, u + 95, w, u, w + 31, u + 95, w + 31, 120, 90, 60);
    mesh_quad(&f[1], base + 4, base + 5, base + 0, base + 1, 150, 152, 156);    /* Kante oben */
    mesh_quad(&f[2], base + 5, base + 4, base + 7, base + 6, 34, 36, 40);       /* aussen */
    nBoard++;
}

static void build_boards(void)
{
    int i, ad = 0, z;
    nBoard = 0;
    for (i = 0; i < 12; i++) {                       /* hinten (Blick zur Bande: von links nach rechts) */
        board_panel(-HALF_L + i * 300, HALF_W, -HALF_L + (i + 1) * 300, HALF_W, ad);
        ad = (ad + 3) & 7;
    }
    for (z = 0; z < 2; z++) {                        /* Stirnseiten, mit Luecke fuer das Tor */
        int s = z ? 1 : -1;
        for (i = 0; i < 3; i++) {
            int a = HALF_W - i * (HALF_W - GOAL_W) / 3, b = HALF_W - (i + 1) * (HALF_W - GOAL_W) / 3;
            if (s > 0) {
                board_panel(HALF_L, a, HALF_L, b, ad);
                board_panel(HALF_L, -b, HALF_L, -a, (ad + 2) & 7);
            } else {
                board_panel(-HALF_L, b, -HALF_L, a, ad);
                board_panel(-HALF_L, -a, -HALF_L, -b, (ad + 2) & 7);
            }
            ad = (ad + 1) & 7;
        }
    }
    mesh_init(&boardMesh, boardV, nBoard * 8, boardF, nBoard * 3);
    mesh_set_texture(&boardMesh, &adsTex);
    /* vorn: eigenes Mesh. Die Fernsehkamera schaut von aussen darauf und zeichnet dort nur Plexiglas */
    z = nBoard;
    for (i = 0; i < 12; i++) {
        board_panel(HALF_L - i * 300, -HALF_W, HALF_L - (i + 1) * 300, -HALF_W, ad);
        ad = (ad + 5) & 7;
    }
    mesh_init(&nearMesh, boardV, nBoard * 8, boardF + z * 3, (nBoard - z) * 3);
    mesh_set_texture(&nearMesh, &adsTex);
}

/* ================================================================== Zeichnen: Welt */

/* Viereck im Raum, additiv (Zaun: das Flutlicht faengt sich im Drahtgeflecht) */
static void glow_quad(const VECTOR *a, const VECTOR *b, const VECTOR *c, const VECTOR *d, int r, int g, int bl)
{
    int x[4], y[4], z[4], i, zmax = 0;
    POLY_F4 *p;
    DR_TPAGE *tp;
    const VECTOR *v[4];
    v[0] = a; v[1] = b; v[2] = c; v[3] = d;
    for (i = 0; i < 4; i++) {
        z[i] = r3d_project(v[i], &x[i], &y[i]);
        if (z[i] < 32) return;
        if (z[i] > zmax) zmax = z[i];
    }
    p = (POLY_F4 *)gfx_alloc(sizeof(POLY_F4));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!p || !tp) return;
    setPolyF4(p);
    setSemiTrans(p, 1);
    setXY4(p, x[0], y[0], x[1], y[1], x[2], y[2], x[3], y[3]);
    setRGB0(p, r, g, bl);
    addPrim(gfx_ot() + r3d_ot_index(zmax), p);
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));      /* Mischmodus 1: Hintergrund + Farbe */
    addPrim(gfx_ot() + r3d_ot_index(zmax), tp);
}

/* Zaun ueber der Bande: hinten und an den Stirnseiten (vorn wuerde er die Sicht nehmen) */
static void draw_fence(void)
{
    int i;
    VECTOR a, b, c, d;
    a.vy = b.vy = -FENCE_H;
    c.vy = d.vy = -BOARD_H;
    static const short endZ[4] = { HALF_W, GOAL_W, -GOAL_W, -HALF_W };
    for (i = 0; i < 6; i++) {                        /* hinten, in 6 m breiten Feldern */
        a.vx = c.vx = -HALF_L + i * HALF_L / 3;
        b.vx = d.vx = -HALF_L + (i + 1) * HALF_L / 3;
        a.vz = b.vz = c.vz = d.vz = HALF_W + 6;
        glow_quad(&a, &b, &c, &d, 15, 16, 18);
    }
    for (i = 0; i < 2; i++) {                        /* Stirnseiten: ueber der Bande und ueber dem Tor */
        int s = i ? 1 : -1, k;
        for (k = 0; k < 3; k++) {
            a.vx = b.vx = c.vx = d.vx = s * (HALF_L + 6);
            a.vz = c.vz = endZ[k];
            b.vz = d.vz = endZ[k + 1];
            a.vy = b.vy = -FENCE_H;
            c.vy = d.vy = k == 1 ? -GOAL_H : -BOARD_H;
            glow_quad(&a, &b, &c, &d, 15, 16, 18);
        }
    }
    /* Pfosten und oberes Rohr */
    for (i = 0; i <= 6; i++) {
        a.vx = b.vx = -HALF_L + i * HALF_L / 3;
        a.vz = b.vz = HALF_W + 6;
        a.vy = -FENCE_H;
        b.vy = -BOARD_H;
        r3d_line(&a, &b, 70, 74, 80);
    }
    a.vx = -HALF_L; b.vx = HALF_L;
    a.vz = b.vz = HALF_W + 6;
    a.vy = b.vy = -FENCE_H;
    r3d_line(&a, &b, 80, 84, 90);
    if (!tvCam) return;
    /* vordere Bande aus Sicht der Fernsehkamera: Plexiglas mit Rahmen */
    for (i = 0; i < 6; i++) {
        a.vx = c.vx = -HALF_L + i * HALF_L / 3;
        b.vx = d.vx = -HALF_L + (i + 1) * HALF_L / 3;
        a.vz = b.vz = c.vz = d.vz = -HALF_W - 6;
        a.vy = b.vy = -BOARD_H;
        c.vy = d.vy = 0;
        glow_quad(&a, &b, &c, &d, 14, 18, 22);
        b.vx = a.vx;
        b.vy = 0;
        r3d_line(&a, &b, 120, 124, 130);
    }
    a.vx = -HALF_L; b.vx = HALF_L;
    a.vy = b.vy = -BOARD_H;
    a.vz = b.vz = -HALF_W - 6;
    r3d_line(&a, &b, 150, 154, 160);
}

/* Lichtschein der Flutlichter: additives, weiches Sprite, wird mit der Entfernung kleiner */
static void draw_glow(const VECTOR *pos, int size)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 100) return;
    w = size * r3d_projection() / z;
    if (w < 4 || sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXYWH(p, sx - w, sy - w, w * 2, w * 2);
    setUVWH(p, glowTex.u, glowTex.v, glowTex.w - 1, glowTex.h - 1);
    p->tpage = (glowTex.tpage & ~0x60) | (1 << 5);      /* Mischmodus 1: additiv */
    p->clut = glowTex.clut;
    setRGB0(p, 128, 124, 110);
    addPrim(gfx_ot() + R3D_OT_FIRST, p);
}

static const short mastPos[4][2] = { { -2050, 1250 }, { 2050, 1250 }, { -2050, -1250 }, { 2050, -1250 } };

static void draw_masts(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        VECTOR pos, lamp;
        SVECTOR rot = { 0, 0, 0 };
        pos.vx = mastPos[i][0];
        pos.vy = 0;
        pos.vz = mastPos[i][1];
        rot.vy = r3d_atan2(-pos.vx, -pos.vz);        /* Lampen zum Platz */
        if (r3d_sphere_visible(&pos, 1300)) r3d_draw_mesh(&meshMast, &pos, &rot);
        lamp.vx = pos.vx * 98 / 100;
        lamp.vy = -1210;
        lamp.vz = pos.vz * 98 / 100;
        draw_glow(&lamp, 520);
    }
}

/* Spieler zeichnen: Bones rechnen, Fuesse auf den Boden, Schatten der Flutlichter */
static void draw_body(Skeleton *s, int xcm, int zcm, int yaw, int air, int update)
{
    MATRIX world;
    SVECTOR rot;
    VECTOR pos, sh;
    int i, low = -10000;
    pos.vx = xcm;
    pos.vz = zcm;
    pos.vy = -100;
    if (!r3d_sphere_visible(&pos, 140)) return;
    if (update) skel_update(s);                     /* sonst die Bones vom letzten Bild */
    for (i = 0; i < 11; i++) {
        const BodyPoint *p = &groundPts[i];
        const MATRIX *m = &s->mat[p->bone];
        int y = ((m->m[1][0] * p->x + m->m[1][1] * p->y + m->m[1][2] * p->z) >> 12) + m->t[1];
        if (y > low) low = y;
    }
    pos.vy = -air - low;
    rot.vx = rot.vz = 0;
    rot.vy = yaw;
    r3d_object_matrix(&world, &pos, &rot);
    r3d_draw_mesh_bones(s->mesh, s->mat, &world);
    sh.vx = xcm;                                       /* Schatten, etwas zur Kamera versetzt */
    sh.vy = 0;
    sh.vz = zcm - 12;
    r3d_shadow(&sh, 34, 56);
}

static void draw_ball_at(int x, int z, int h, int rx, int rz)
{
    VECTOR pos, sh;
    SVECTOR rot;
    pos.vx = x;
    pos.vz = z;
    pos.vy = -h - BALL_R;
    rot.vx = rx;
    rot.vy = 0;
    rot.vz = rz;
    r3d_draw_mesh(&meshBall, &pos, &rot);
    sh.vx = x;
    sh.vy = 0;
    sh.vz = z;
    r3d_shadow(&sh, clampi(14 - h / 40, 6, 14), clampi(90 - h / 4, 20, 90));
}

static void draw_world(void)
{
    VECTOR zero = { 0, 0, 0 }, pos;
    SVECTOR none = { 0, 0, 0 }, rot = { 0, 0, 0 };
    int s;
    pano_draw(&sky);
    r3d_draw_mesh(&floorL, &zero, &none);
    r3d_draw_mesh(&floorR, &zero, &none);
    r3d_draw_mesh(&goalFloor, &zero, &none);
    r3d_draw_mesh(&groundMesh, &zero, &none);
    r3d_draw_mesh(&boardMesh, &zero, &none);
    if (!tvCam) r3d_draw_mesh(&nearMesh, &zero, &none);
    for (s = 0; s < 2; s++) {
        pos.vx = s ? HALF_L : -HALF_L;
        pos.vy = 0;
        pos.vz = 0;
        rot.vy = s ? 0 : 2048;
        r3d_draw_mesh_anim(&meshGoal, 0, 1, bulge[s], &pos, &rot);
    }
    draw_fence();
    draw_masts();
}

/*
 * Alle Spieler zeichnen. Pose und Bones kosten Rechenzeit (9 Matrizen pro Spieler in Software):
 * die Haelfte der Spieler bekommt sie nur jedes zweite Bild neu, abwechselnd. Der gesteuerte
 * Spieler und der Ballfuehrer werden immer neu gerechnet.
 */
static void draw_players(void)
{
    int i;
    drawFrame++;
    for (i = 0; i < NP; i++) {
        Player *p = &P[i];
        int upd = ((drawFrame + i) & 1) || i == ball.owner || i == ctrl[0] || i == ctrl[1] || p->state != S_PLAY;
        if (upd) player_pose(p);
        draw_body(&p->skel, p->x >> 4, p->z >> 4, p->yaw, p->air >> 4, upd);
    }
    draw_ball_at(ball.x >> 4, ball.z >> 4, ball.h >> 4, ball.rot.vx, ball.rot.vz);
}

/* Wiederholung: Bild f (mit Zwischenschritt w = 0..4096 zum naechsten) */
static void draw_replay_frame(int f, int w)
{
    const RecFrame *a = &rec[f % REC_N], *b = &rec[(f + 1) % REC_N];
    int i, k;
    for (i = 0; i < NP; i++) {
        const RecPlayer *ra = &a->p[i], *rb = &b->p[i];
        Skeleton *s = &P[i].skel;
        for (k = 0; k < NB; k++) {
            SVECTOR va, vb;
            va.vx = ra->rot[k][0] << 4; va.vy = ra->rot[k][1] << 4; va.vz = ra->rot[k][2] << 4;
            vb.vx = rb->rot[k][0] << 4; vb.vy = rb->rot[k][1] << 4; vb.vz = rb->rot[k][2] << 4;
            s->rot[k].vx = va.vx + ((r3d_angle_diff(vb.vx, va.vx) * w) >> 12);
            s->rot[k].vy = va.vy + ((r3d_angle_diff(vb.vy, va.vy) * w) >> 12);
            s->rot[k].vz = va.vz + ((r3d_angle_diff(vb.vz, va.vz) * w) >> 12);
        }
        draw_body(s, ra->x + (((rb->x - ra->x) * w) >> 12), ra->z + (((rb->z - ra->z) * w) >> 12),
                  ra->yaw + ((r3d_angle_diff(rb->yaw, ra->yaw) * w) >> 12), ra->air + (((rb->air - ra->air) * w) >> 12), 1);
    }
    draw_ball_at(a->bx + (((b->bx - a->bx) * w) >> 12), a->bz + (((b->bz - a->bz) * w) >> 12),
                 a->bh + (((b->bh - a->bh) * w) >> 12), a->brx, a->brz);
}

/* ================================================================== Kamera */

static void camera_look(int ex, int ey, int ez, int tx, int ty, int tz)
{
    VECTOR eye, at;
    eye.vx = ex; eye.vy = ey; eye.vz = ez;
    at.vx = tx; at.vy = ty; at.vz = tz;
    r3d_camera_lookat(&eye, &at);
    tvCam = 0;
}

/* Fernsehkamera: hoch an der Seitenlinie, faehrt mit dem Ball */
static void camera_tv(void)
{
    camera_look(camX, -600, -1600, camX, -40, camZ);
    tvCam = 1;
}

/* ================================================================== Schrift und Anzeigen */

/*
 * Grosse Schrift aus dicken Strichen mit Farbverlauf und dunklem Rand. Jedes Zeichen ist eine
 * Liste von Strichen in einem Raster von 5 x 5 Punkten (0..4): "x0 y0 x1 y1".
 */
static const char *const fontAZ[26] = {
    "0401 0110 1030 3041 4144 0242", "0004 0030 3041 4132 0232 3243 4334 3404", "4010 1001 0103 0314 1444",
    "0004 0030 3041 4143 4334 3404", "0004 0040 0232 0444", "0004 0040 0232", "4010 1001 0103 0314 1444 4442 4222",
    "0004 4044 0242", "1030 2024 1434", "4043 4334 3414 1403", "0004 0212 1240 1244", "0004 0444",
    "0400 0022 2240 4044", "0400 0044 4440", "1030 3041 4143 4334 3414 1403 0301 0110", "0004 0030 3041 4132 3202",
    "1030 3041 4143 4334 3414 1403 0301 0110 2344", "0004 0030 3041 4132 3202 2244", "4010 1001 0112 1232 3243 4334 3404",
    "0040 2024", "0003 0314 1434 3443 4340", "0002 0224 2442 4240", "0004 0422 2244 4440", "0044 4004",
    "0022 4022 2224", "0040 4004 0444",
};
static const char *const font09[10] = {
    "1030 3041 4143 4334 3414 1403 0301 0110 4103", "1120 2024 1434", "0110 1030 3041 4142 4204 0444",
    "0030 3041 4132 1232 3243 4334 3404", "0002 0242 3034", "4000 0002 0232 3243 4334 3404",
    "4010 1001 0103 0314 1434 3443 4332 3202", "0040 4014", "1030 3041 4132 3243 4334 3414 1403 0312 1201 0110 1232",
    "0434 3443 4341 4130 3010 1001 0112 1242",
};

static const char *glyph(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return fontAZ[ch - 'A'];
    if (ch >= '0' && ch <= '9') return font09[ch - '0'];
    if (ch == '-') return "1232";
    return "";
}

typedef struct { int y0, h; u_char top[3], bottom[3]; } Grad;
static const Grad gradGold  = { 0, 0, { 255, 240, 160 }, { 220, 120, 30 } };
static const Grad gradWhite = { 0, 0, { 255, 255, 255 }, { 170, 180, 200 } };
static const Grad gradDark  = { 0, 0, { 12, 14, 20 }, { 12, 14, 20 } };

static void grad_color(const Grad *g, int y, u_char *out)
{
    int w = g->h > 0 ? clampi(((y - g->y0) << 8) / g->h, 0, 256) : 0, k;
    for (k = 0; k < 3; k++) out[k] = g->top[k] + (((g->bottom[k] - g->top[k]) * w) >> 8);
}

static void thick_line(int ax, int ay, int bx, int by, int th, const Grad *g, int z)
{
    POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    int dx = bx - ax, dy = by - ay, len = SquareRoot0(dx * dx + dy * dy), nx, ny, ex, ey;
    u_char c[3];
    if (!p) return;
    if (len < 1) len = 1;
    nx = -dy * th / (2 * len);
    ny = dx * th / (2 * len);
    ex = dx * th / (2 * len);
    ey = dy * th / (2 * len);
    if (!nx && !ny) nx = ny = th / 2;
    setPolyG4(p);
    setXY4(p, ax - ex + nx, ay - ey + ny, bx + ex + nx, by + ey + ny, ax - ex - nx, ay - ey - ny, bx + ex - nx, by + ey - ny);
    grad_color(g, ay - ey + ny, c); setRGB0(p, c[0], c[1], c[2]);
    grad_color(g, by + ey + ny, c); setRGB1(p, c[0], c[1], c[2]);
    grad_color(g, ay - ey - ny, c); setRGB2(p, c[0], c[1], c[2]);
    grad_color(g, by + ey - ny, c); setRGB3(p, c[0], c[1], c[2]);
    addPrim(gfx_ot() + z, p);
}

static void big_glyphs(const char *t, int x, int y, int w, int h, int th, const Grad *g, int z)
{
    for (; *t; t++) {
        const char *p = glyph(*t);
        if (*t == '!' || *t == ':' || *t == '.') {
            int dx = *t == '!' ? w / 2 : th / 2;
            if (*t == '!') thick_line(x + dx, y, x + dx, y + h * 2 / 3, th, g, z);
            if (*t == ':') thick_line(x + dx, y + h / 4, x + dx, y + h / 4 + 1, th, g, z);
            thick_line(x + dx, y + h - th / 2, x + dx, y + h - th / 2 + 1, th, g, z);
            x += (*t == '!' ? w : th) + w / 2;
            continue;
        }
        for (; p[0] && p[1] && p[2] && p[3]; p += p[4] ? 5 : 4)
            thick_line(x + (p[0] - '0') * w / 4, y + (p[1] - '0') * h / 4, x + (p[2] - '0') * w / 4, y + (p[3] - '0') * h / 4, th, g, z);
        x += w + w / 2;
    }
}

static int big_width(const char *t, int w, int th)
{
    int n = 0;
    for (; *t; t++) n += (*t == '.' || *t == ':' ? th : w) + w / 2;
    return n ? n - w / 2 : 0;
}

static void big_text(const char *t, int cx, int y, int w, int h, int th, const Grad *g, int z)
{
    Grad gg = *g;
    int x = cx - big_width(t, w, th) / 2;
    gg.y0 = y;
    gg.h = h;
    big_glyphs(t, x, y, w, h, th + 4, &gradDark, z + 1);
    big_glyphs(t, x, y, w, h, th, &gg, z);
}

/* Farbverlauf in den Farben einer Mannschaft */
static void team_grad(int team, Grad *g)
{
    const u_char *c = teamInfo[teamOf[team]].col;
    int k;
    g->y0 = g->h = 0;
    for (k = 0; k < 3; k++) {
        g->top[k] = clampi(c[k] + 90, 0, 255);
        g->bottom[k] = c[k] * 3 / 4;
    }
}

static void shade(int level)
{
    int i;
    for (i = 0; i < level; i++) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, 9);
}

/* Anzeigetafel oben links: Mannschaften, Tore, Spielzeit */
static void draw_scoreboard(void)
{
    int sec = shown_seconds(), t;
    gfx_rect_alpha(8, 8, 176, 17, 0, 0, 0, 6);
    gfx_rect_alpha(8, 8, 176, 17, 0, 0, 0, 6);
    for (t = 0; t < 2; t++) {
        const u_char *c = teamInfo[teamOf[t]].col;
        gfx_rect(t ? 118 : 14, 12, 4, 9, c[0], c[1], c[2], 5);
    }
    FntPrint(sHud, "  %s %d-%d %s   %d%d:%d%d\n", teamInfo[teamOf[0]].abbr, score[0], score[1], teamInfo[teamOf[1]].abbr,
             sec / 600, (sec / 60) % 10, (sec % 60) / 10, sec % 10);
}

/* Uebersichtskarte unten: alle Spieler und der Ball */
static void draw_radar(void)
{
    int i, x0 = 160 - 40, y0 = 196, w = 80, h = 40;
    gfx_rect_alpha(x0 - 2, y0 - 2, w + 4, h + 4, 0, 0, 0, 7);
    hud_line(x0, y0, x0 + w, y0, 160, 170, 160, 6);
    hud_line(x0, y0 + h, x0 + w, y0 + h, 160, 170, 160, 6);
    hud_line(x0, y0, x0, y0 + h, 160, 170, 160, 6);
    hud_line(x0 + w, y0, x0 + w, y0 + h, 160, 170, 160, 6);
    hud_line(x0 + w / 2, y0, x0 + w / 2, y0 + h, 120, 130, 120, 6);
    for (i = 0; i < NP; i++) {
        const Player *p = &P[i];
        const u_char *c = teamInfo[teamOf[p->team]].col;
        int x = x0 + w / 2 + (p->x >> 4) * w / (2 * HALF_L), y = y0 + h / 2 - (p->z >> 4) * h / (2 * HALF_W);
        int big = is_human(p) && (frame & 8);
        gfx_rect(x - 1 - big, y - 1 - big, 3 + big * 2, 3 + big * 2, c[0], c[1], c[2], 5);
    }
    gfx_rect(x0 + w / 2 + (ball.x >> 4) * w / (2 * HALF_L) - 1, y0 + h / 2 - (ball.z >> 4) * h / (2 * HALF_W) - 1, 2, 2, 255, 255, 255, 4);
}

/* Markierung ueber dem gesteuerten Spieler, beim Schuss mit Kraftanzeige */
static void draw_marker(int team)
{
    Player *p;
    VECTOR head;
    int sx, sy, z;
    POLY_F3 *t;
    const u_char *c;
    if (ctrl[team] < 0) return;
    p = &P[ctrl[team]];
    head.vx = p->x >> 4;
    head.vy = -215 - (p->air >> 4);
    head.vz = p->z >> 4;
    z = r3d_project(&head, &sx, &sy);
    if (z < 50) return;
    c = teamInfo[teamOf[team]].col;
    t = (POLY_F3 *)gfx_alloc(sizeof(POLY_F3));
    if (!t) return;
    setPolyF3(t);
    setXY3(t, sx - 5, sy - 7, sx + 5, sy - 7, sx, sy);
    setRGB0(t, clampi(c[0] + 60, 0, 255), clampi(c[1] + 60, 0, 255), clampi(c[2] + 60, 0, 255));
    addPrim(gfx_ot() + 3, t);
    gfx_rect(sx - 6, sy - 8, 12, 9, 10, 10, 14, 4);
    if (p->charge) {
        gfx_rect(sx - 13, sy - 15, 26, 5, 10, 10, 14, 4);
        gfx_rect(sx - 12, sy - 14, p->charge * 24 / 40, 3, 255, clampi(255 - p->charge * 5, 40, 255), 40, 3);
    }
}

/* ================================================================== Menues und Ablauf */

static void title_scene_reset(void)
{
    demo = 1;
    humans = 0;
    teamOf[0] = rnd(4);
    teamOf[1] = (teamOf[0] + 1 + rnd(3)) & 3;
    start_match();
    set_game(G_TITLE);
}

static void to_title(void)
{
    title_scene_reset();
    menuSel = 0;
    sound_stop(CROWD_VOICE);
    if (!music_playing()) music_play(&song, 1);
}

static void to_teams(void)
{
    set_game(G_TEAMS);
    pick[0] = teamOf[0] = 0;
    pick[1] = 1;
    picked[0] = picked[1] = 0;
}

static void begin_match(void)
{
    demo = 0;
    start_match();
    music_stop();
    sound_play(&sndCrowd, CROWD_VOICE, 0x1c00);
    set_game(G_INTRO);
}

static void title_update(void)
{
    rnd(2);                                      /* wie lange der Titel steht, bestimmt den Zufall */
    if (pad_repeat(0, PADLup)) { menuSel = (menuSel + 3) % 4; sound_fx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown)) { menuSel = (menuSel + 1) % 4; sound_fx(&sndMove, 0x2000); }
    if (menuSel >= 2 && (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright))) {
        int d = pad_pressed(0, PADLleft) ? 2 : 1;
        if (menuSel == 2) matchLen = (matchLen + d) % 3;
        else difficulty = (difficulty + d) % 3;
        sound_fx(&sndMove, 0x2000);
    }
    if (menuSel < 2 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
        humans = menuSel + 1;
        sound_fx(&sndSelect, 0x3000);
        to_teams();
    }
}

static void teams_update(void)
{
    int k;
    for (k = 0; k < 2; k++) {
        if ((humans == 1 && k == 1) || picked[k]) continue;
        if (pad_pressed(k, PADLleft)) { pick[k] = (pick[k] + 3) & 3; sound_fx(&sndMove, 0x2000); }
        if (pad_pressed(k, PADLright)) { pick[k] = (pick[k] + 1) & 3; sound_fx(&sndMove, 0x2000); }
        /* beide dieselbe Mannschaft geht nicht: die Trikots waeren gleich */
        if (pad_pressed(k, PADRdown) && !(picked[k ^ 1] && pick[k ^ 1] == pick[k])) {
            picked[k] = 1;
            sound_fx(&sndSelect, 0x3000);
        }
        if (pad_pressed(k, PADRright)) { to_title(); return; }
    }
    if (humans == 1 && picked[0] && !picked[1]) {     /* der Computer waehlt eine andere Mannschaft */
        pick[1] = (pick[0] + 1 + rnd(3)) & 3;
        picked[1] = 1;
    }
    if (!picked[0] || !picked[1]) {
        gameT = 0;
    } else if (gameT > 50) {                         /* kurz zeigen, wer gegen wen spielt */
        teamOf[0] = pick[0];
        teamOf[1] = pick[1];
        begin_match();
    }
}

static void pause_update(void)
{
    if (pad_pressed(0, PADstart) || pad_pressed(1, PADstart)) {
        game = pausedFrom;
        sound_play(&sndCrowd, CROWD_VOICE, 0x1c00);
    } else if (pad_pressed(0, PADselect)) {
        to_title();
    }
}

static void match_update(void)
{
    int i;
    if ((pad_pressed(0, PADstart) || (humans == 2 && pad_pressed(1, PADstart))) && game != G_INTRO && game != G_END) {
        pausedFrom = game;
        game = G_PAUSE;
        sound_stop(CROWD_VOICE);
        return;
    }
    if (fade > 0 && (frame & 3) == 0) fade--;
    switch (game) {
    case G_INTRO:
        if (gameT > 200 || (gameT > 20 && pad_pressed(0, PADRdown))) {
            start_kickoff(0);
            sound_fx(&sndWhistle, 0x3000);
        }
        break;
    case G_KICKOFF:
        camera_follow();
        if (gameT == 30) sound_fx(&sndWhistle, 0x3000);
        if (gameT > 40) set_game(G_PLAY);
        break;
    case G_PLAY:
        play_step(1);
        update_nets();
        camera_follow();
        if (gameT & 1) record();
        if (shown_seconds() >= (half ? 2400 : 1200)) {
            set_game(half ? G_END : G_HALF);
            sound_fx(half ? &sndWhistleEnd : &sndWhistle, 0x3400);
            for (i = 0; i < NP; i++) {
                P[i].charge = 0;
                if (half && P[i].state == S_PLAY) {
                    int win = score[P[i].team] > score[P[i].team ^ 1];
                    player_set(&P[i], win ? S_CHEER : (score[0] == score[1] ? S_PLAY : S_SAD), 8);
                    P[i].want = 0;
                }
            }
            if (half) {
                sound_fx(&sndCheer, 0x2800);
                ctrl[0] = ctrl[1] = -1;
            }
        }
        break;
    case G_GOAL:
        /* weiterspielen lassen (Ball rollt ins Netz), die Torschuetzen jubeln */
        ball_step();
        update_nets();
        for (i = 0; i < NP; i++) {
            Player *p = &P[i];
            if (p->state == S_CHEER && (i == scorer || gameT < 60)) {
                int tx = i == scorer ? (p->x >> 4) * 70 / 100 : (P[scorer].x >> 4), tz = i == scorer ? -820 : (P[scorer].z >> 4);
                steer(p, tx, tz, i == scorer ? SPRINT_V : RUN_V);
                if (i != scorer && pdist(p, &P[scorer]) < 120) p->want = 0;
            } else {                             /* alle anderen bleiben stehen */
                p->want = 0;
            }
            player_step(p);
        }
        separate();
        camera_follow();
        if (gameT < 40 && (gameT & 1)) record();
        if (gameT > (demo ? 100 : 170)) {
            if (demo) {
                start_kickoff(kickTeam);
            } else {
                set_game(G_REPLAY);
                replayT = 0;
            }
        }
        break;
    case G_FOUL:
        /* Pfiff: alle bleiben stehen, nach einer Sekunde geht es mit dem Freistoss weiter */
        for (i = 0; i < NP; i++) {
            P[i].want = 0;
            P[i].charge = 0;
            player_step(&P[i]);
        }
        ball_step();
        camera_follow();
        if (gameT > 70) {
            free_kick();
            set_game(G_PLAY);
        }
        break;
    case G_REPLAY:
        replayT++;
        if (replayT >= (recCount - 1) * 2 || pad_pressed(0, PADRdown) || pad_pressed(1, PADRdown)) start_kickoff(kickTeam);
        break;
    case G_HALF:
        for (i = 0; i < NP; i++) {
            P[i].want = 0;
            player_step(&P[i]);
        }
        ball_step();
        if (gameT > 160) {
            half = 1;
            side[0] = -side[0];
            side[1] = -side[1];
            kickTeam = 1;
            start_kickoff(1);
        }
        break;
    case G_END:
        for (i = 0; i < NP; i++) {
            P[i].want = 0;
            player_step(&P[i]);
        }
        ball_step();
        if (gameT > 90 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) to_title();
        break;
    }
}

static void update(void)
{
    int i;
    frame++;
    gameT++;
    switch (game) {
    case G_TITLE:
        /* im Hintergrund spielt die KI gegen sich selbst */
        if (gameT > 1 && P[0].mesh) {
            play_step(0);
            update_nets();
            camera_follow();
            if (ball.goal) {
                if (++fade > 60) {
                    fade = 0;
                    start_kickoff(ball.goal == side[0] ? 1 : 0);
                    set_game(G_TITLE);
                }
            }
        }
        title_update();
        break;
    case G_TEAMS:
        teams_update();
        break;
    case G_PAUSE:
        pause_update();
        break;
    default:
        match_update();
        break;
    }
}

/* ================================================================== Bildschirme */

static void draw_title(void)
{
    static const char *items[2] = { "1 SPIELER", "2 SPIELER" };
    int i;
    camera_tv();
    draw_world();
    draw_players();
    big_text("BOLZPLATZ", 160, 26, 22, 32, 5, &gradGold, 2);
    big_text("KAEFIGFUSSBALL 5 GEGEN 5", 160, 66, 7, 10, 2, &gradWhite, 2);
    gfx_rect_alpha(44, 130, 232, 60, 0, 0, 0, 8);
    gfx_rect_alpha(44, 130, 232, 60, 0, 0, 0, 8);
    FntPrint(sMenu, "\n\n");
    for (i = 0; i < 2; i++) FntPrint(sMenu, "        %s %s\n", menuSel == i ? ">" : " ", items[i]);
    FntPrint(sMenu, "        %s SPIELZEIT < %d MIN >\n", menuSel == 2 ? ">" : " ", matchMinutes[matchLen]);
    FntPrint(sMenu, "        %s STUFE     < %s >\n", menuSel == 3 ? ">" : " ", diffName[difficulty]);
    FntPrint(sMenu, "\n          STEUERKREUZ  X OK");
}

/* Mannschaftswahl: ein Spieler jeder Mannschaft steht vor der Kamera */
static void draw_teams(void)
{
    int k;
    Grad g;
    camera_look(0, -125, -440, 0, -100, 0);
    pano_draw(&sky);
    {
        VECTOR zero = { 0, 0, 0 };
        SVECTOR none = { 0, 0, 0 };
        r3d_draw_mesh(&floorL, &zero, &none);
        r3d_draw_mesh(&floorR, &zero, &none);
    }
    for (k = 0; k < 2; k++) {
        Skeleton *s = &P[k * 5 + 1].skel;
        skel_init(s, &meshTeam[pick[k]][0], kickerBones, NB);
        if (picked[k]) pose_set(s->rot, P_CHEER);
        else pose_mix(s->rot, P_STAND, P_KEEP, (isin(frame * 30 + k * 2000) + 4096) >> 4);
        draw_body(s, k ? 115 : -115, 0, 2048 + (k ? -250 : 250), picked[k] ? ((isin(frame * 90) + 4096) >> 7) : 0, 1);
    }
    big_text("MANNSCHAFTEN", 160, 14, 12, 18, 3, &gradGold, 2);
    for (k = 0; k < 2; k++) {
        team_grad(k, &g);
        big_text(teamInfo[pick[k]].name, k ? 240 : 80, 182, 10, 16, 3, &g, 2);
        big_text(k == 0 ? "1P" : humans == 2 ? "2P" : "CPU", k ? 240 : 80, 46, 7, 10, 2, &gradWhite, 2);
    }
    FntPrint(sMenu, "\n\n\n\n\n\n\n\n\n\n\n   < > WAEHLEN  X OK  O ZURUECK");
}

static void draw_pause(void)
{
    shade(2);
    big_text("PAUSE", 160, 30, 16, 24, 4, &gradGold, 2);
    FntPrint(sMenu, " STEUERKREUZ  LAUFEN, R1 SPRINT\n\n");
    FntPrint(sMenu, " MIT BALL:\n");
    FntPrint(sMenu, "  X  PASS       VIERECK  SCHUSS\n");
    FntPrint(sMenu, "  O  HEBER     DREIECK STEILPASS\n\n");
    FntPrint(sMenu, " OHNE BALL:\n");
    FntPrint(sMenu, "  X  WECHSELN   VIERECK  GRAETSCHE\n");
    FntPrint(sMenu, "  O  TACKLING\n\n");
    FntPrint(sMenu, " START WEITER    SELECT AUFGEBEN");
}

static void draw_match(void)
{
    int g = game == G_PAUSE ? pausedFrom : game;
    Grad tg;
    if (g == G_INTRO) {
        int t = gameT > 200 ? 200 : gameT;
        camera_look(-HALF_L - 300 + t * 9, -900 + t * 1, -600 - t * 8, t * 4 - 600, -60, 0);
    } else if (g == G_REPLAY) {
        int s = lastGoalSide;
        const RecFrame *r = &rec[(recHead - recCount + replayT / 2 + REC_N) % REC_N];
        camera_look(s * (HALF_L + 420), -260, -560, r->bx, -40 - r->bh / 2, r->bz);
    } else {
        camera_tv();
    }
    draw_world();
    if (g == G_REPLAY) {
        int f = replayT / 2, w = (replayT & 1) << 11;
        draw_replay_frame((recHead - recCount + f + REC_N) % REC_N, w);
        if (frame & 16) big_text("WIEDERHOLUNG", 160, 16, 9, 14, 2, &gradWhite, 2);
        FntPrint(sMenu, "\n\n\n\n\n\n\n\n                 X WEITER");
        gfx_rect_alpha(0, 0, GFX_SCREEN_W, 8, 0, 0, 0, 8);
        gfx_rect_alpha(0, GFX_SCREEN_H - 8, GFX_SCREEN_W, 8, 0, 0, 0, 8);
    } else {
        draw_players();
        if (g == G_PLAY || g == G_KICKOFF) {
            draw_marker(0);
            draw_marker(1);
        }
        if (g != G_INTRO) {
            draw_scoreboard();
            if (g == G_PLAY || g == G_KICKOFF || g == G_FOUL) draw_radar();
        }
    }
    if (g == G_INTRO) {
        team_grad(0, &tg);
        big_text(teamInfo[teamOf[0]].name, 160, 60, 14, 22, 4, &tg, 2);
        big_text("GEGEN", 160, 92, 8, 12, 2, &gradWhite, 2);
        team_grad(1, &tg);
        big_text(teamInfo[teamOf[1]].name, 160, 112, 14, 22, 4, &tg, 2);
    }
    if (g == G_GOAL) {
        int t = side[0] == lastGoalSide ? 0 : 1;
        team_grad(t, &tg);
        big_text("TOR!", 160, 54, 26, 38, 6, &gradGold, 2);
        big_text(teamInfo[teamOf[t]].name, 160, 102, 10, 16, 3, &tg, 2);
    }
    if (g == G_FOUL && gameT < 60) big_text("FOUL", 160, 60, 16, 24, 4, &gradGold, 2);
    if (g == G_HALF) big_text("HALBZEIT", 160, 70, 16, 24, 4, &gradGold, 2);
    if (g == G_END) {
        big_text("ABPFIFF", 160, 50, 16, 24, 4, &gradGold, 2);
        sprintf(text, "%d - %d", score[0], score[1]);
        big_text(text, 160, 86, 16, 24, 4, &gradWhite, 2);
        if (score[0] != score[1]) {
            int w = score[0] > score[1] ? 0 : 1;
            team_grad(w, &tg);
            big_text(teamInfo[teamOf[w]].name, 160, 122, 10, 16, 3, &tg, 2);
            big_text("GEWINNT", 160, 144, 7, 11, 2, &gradWhite, 2);
        } else {
            big_text("UNENTSCHIEDEN", 160, 124, 8, 12, 2, &gradWhite, 2);
        }
    }
    if (fade) shade(fade);
}

static void draw(void)
{
    switch (game == G_PAUSE ? pausedFrom : game) {
    case G_TITLE:
        draw_title();
        break;
    case G_TEAMS:
        draw_teams();
        break;
    default:
        draw_match();
        break;
    }
    if (game == G_PAUSE) draw_pause();
}

/* ================================================================== main */

int main(void)
{
    int i, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();
    music_init();

    mesh_load(&meshTeam[0][0], ASSET_HAFEN_A);
    mesh_load(&meshTeam[0][1], ASSET_HAFEN_B);
    mesh_load(&meshTeam[0][2], ASSET_HAFEN_K);
    mesh_load(&meshTeam[1][0], ASSET_ZECHE_A);
    mesh_load(&meshTeam[1][1], ASSET_ZECHE_B);
    mesh_load(&meshTeam[1][2], ASSET_ZECHE_K);
    mesh_load(&meshTeam[2][0], ASSET_KOLONIE_A);
    mesh_load(&meshTeam[2][1], ASSET_KOLONIE_B);
    mesh_load(&meshTeam[2][2], ASSET_KOLONIE_K);
    mesh_load(&meshTeam[3][0], ASSET_BAHNHOF_A);
    mesh_load(&meshTeam[3][1], ASSET_BAHNHOF_B);
    mesh_load(&meshTeam[3][2], ASSET_BAHNHOF_K);
    mesh_load(&meshBall, ASSET_BALL);
    mesh_load(&meshGoal, ASSET_GOAL);
    mesh_load(&meshMast, ASSET_MAST);

    /* Rasen: 512 x 256 in 8 bpp = zwei Texture Pages nebeneinander (je eine Spielfeldhaelfte) */
    gfx_load_tim((u_long *)ASSET_PITCH, &pitchTex);
    pitchTex2 = pitchTex;
    pitchTex2.tpage = getTPage(1, 0, 704 + 128, 0);
    gfx_load_tim((u_long *)ASSET_ADS, &adsTex);
    gfx_load_tim((u_long *)ASSET_GLOW, &glowTex);

    /* Panorama: 2 Baender a 768 x 128, Horizont in Zeile 100 */
    pano_init(&sky, (u_long *)ASSET_PANO, 2, 100);
    r3d_set_projection(pano_projection(&sky));
    r3d_set_fog(0, 0, 0, 0, 0);
    r3d_set_draw_distance(9000);
    build_floor();
    build_boards();
    build_ground();

    sound_load_vag((u_char *)ASSET_KICK, &sndKick);
    sound_load_vag((u_char *)ASSET_WHISTLE, &sndWhistle);
    sound_load_vag((u_char *)ASSET_WHISTLE_END, &sndWhistleEnd);
    sound_load_vag((u_char *)ASSET_NET, &sndNet);
    sound_load_vag((u_char *)ASSET_BOARD, &sndBoard);
    sound_load_vag((u_char *)ASSET_POST, &sndPost);
    sound_load_vag((u_char *)ASSET_CHEER, &sndCheer);
    sound_load_vag((u_char *)ASSET_OOH, &sndOoh);
    sound_load_vag((u_char *)ASSET_CROWD, &sndCrowd);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);

    sHud = gfx_text_open(12, 12, 304, 8);
    sMenu = gfx_text_open(24, 120, 272, 112);

    to_title();
    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 fps */
        steps = gfx_frame_vblanks();
        if (steps > 3) steps = 3;
        for (i = 0; i < steps; i++) {
            update();
            if (i + 1 < steps) pad_update();
        }
        draw();
        music_update();
        gfx_frame_end();
    }
    return 0;
}
