/*
 * MORGENGRAUEN - Action in der dritten Person fuer die PlayStation (ps1lib, PSYQ und PSn00bSDK)
 *
 * Nebelfurt, eine Hafenstadt im Nebel. In dieser Nacht ist ein Bann ueber die Stadt gefallen: die
 * Leute wandeln als Gebannte durch die Gassen, Hunde und Fledermaeuse sind verwildert, aus dem Moor
 * sind Ungeheuer heraufgekommen. Nur Wendel, der Nachtwaechter, ist bei Verstand geblieben. Mit
 * Hellebarde und Laterne zieht er vom Hafen durch die Altstadt hinauf zum Dom: Wenn bei
 * Morgengrauen die grosse Glocke laeutet, ist der Bann gebrochen.
 *
 * Zeigt, wie ein Actionspiel mit Nahkampf in der dritten Person aufgebaut ist:
 *   - drei Gebiete als Level-Assets (Sektoren, Kollision, PVS); Laternen und erleuchtete Fenster
 *     sind in die Eckfarben gebacken, ihr Schein kommt als additive Billboards dazu (levels.h)
 *   - Kamera hinter der Figur, die sanft nachfuehrt, mit Zielerfassung (R1) und Kollision mit den
 *     Waenden (level_raycast); L2 stellt sie hinter die Figur
 *   - Wendel mit 11 Bones und Posen in Grad: Angriffe bestehen aus Ausholen, Schlag und Ausklingen,
 *     die Pose laeuft jeweils mit eigener Geschwindigkeit auf das Ziel zu
 *   - Kampf: drei leichte Schlaege als Kette, schwerer Schlag, nach der Kette ein Rundumschlag,
 *     Ausweichrolle mit Unverwundbarkeit, Blocken mit Parade im ersten Moment, danach der
 *     Gnadenstoss. Ausdauer fuer alles, Trefferstopp und Wackeln der Kamera geben den Schlaegen
 *     Gewicht. Die Klinge zieht eine Spur, mit Lampenoel brennt sie eine Weile
 *   - Kreaturen mit deutlichem Ausholen (Telegrafieren), Zurueckweichen, Taumeln nach einer Parade;
 *     besiegte Kreaturen loesen sich in Nebel auf
 *   - zwei Endgegner mit Kampfplatz, Lebensbalken und eigener Musik
 *   - Brunnen als Rastplaetze: Leben auffuellen, Tinkturen nachfuellen, auf der Memory Card sichern
 *
 * Level und levels.h: tools/gen-assets/slash-level.js, Modelle: models.js, Bilder: slash-art.js,
 * Musik und Geraeusche: slash-sound.js.
 *
 * Steuerung: Steuerkreuz = laufen (zur Kamera)   Viereck = leichter Schlag   Dreieck = schwerer Schlag
 *            Kreuz = Ausweichrolle   L1 = blocken (frueh: Parade)   R1 = Ziel erfassen
 *            Kreis = Tinktur trinken / am Brunnen rasten   R2 = Klinge mit Oel entzuenden
 *            L2 = Kamera hinter die Figur   START = Pause
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/level.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"
#include "levels.h"

/* ================================================================== Hilfen */

#define DEG(d) ((d) * 91 >> 3)              /* Grad -> 4096 pro Umdrehung */
#define ABS(a) ((a) < 0 ? -(a) : (a))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

static u_long rngState = 0x5ee1d9a3UL;
static int rnd(int n)
{
    rngState = rngState * 1103515245UL + 12345UL;
    return (int)((rngState >> 16) & 0x7fff) % n;
}

static long isqrt(long v)
{
    long r = 0, b = 1L << 30;
    if (v <= 0) return 0;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static long dist2d(long dx, long dz)
{
    if (ABS(dx) > 20000 || ABS(dz) > 20000) return 20000;
    return isqrt(dx * dx + dz * dz);
}

/* ================================================================== Skelette */

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js, mgFigure) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R,
       B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };
enum { B_WING_L = NB, B_WING_R, B_TAIL, NB_SPEIER };
enum { D_HIPS, D_CHEST, D_HEAD, D_LEG_FL, D_LEG_FR, D_LEG_BL, D_LEG_BR, D_TAIL, NB_HUND };
enum { F_BODY, F_WING_L, F_WING_R, NB_BAT };
#define MAXB NB_SPEIER

#if ASSET_WENDEL_BONES != 11 || ASSET_GEBANNTER_BONES != 11 || ASSET_GEBANNTE_BONES != 11 || \
    ASSET_MOORBRUT_BONES != 11 || ASSET_SCHLACHTER_BONES != 11 || ASSET_WASSERSPEIER_BONES != 14 || \
    ASSET_HUND_BONES != 8 || ASSET_FLEDERMAUS_BONES != 3
#error "Die Figuren brauchen die Bones in der Reihenfolge von enum B_..., D_... und F_..."
#endif

/* Gelenkpunkte in der Ruhepose (Modell: 1 m = 100, y nach oben negativ, vorne = +z) */
static const SkelBone wendelBones[NB] = {
    { -1,        {   0,  -86, 0, 0 } },     /* Huefte                   */
    { B_HIPS,    {   0,  -96, 0, 0 } },     /* Rumpf: Taille            */
    { B_TORSO,   {   0, -142, 0, 0 } },     /* Kopf: Hals               */
    { B_TORSO,   { -21, -134, 0, 0 } },     /* Oberarm links: Schulter  */
    { B_UARM_L,  { -21, -108, 0, 0 } },     /* Unterarm links: Ellbogen */
    { B_TORSO,   {  21, -134, 0, 0 } },
    { B_UARM_R,  {  21, -108, 0, 0 } },
    { B_HIPS,    { -10,  -86, 0, 0 } },     /* Oberschenkel: Huefte     */
    { B_THIGH_L, { -10,  -46, 0, 0 } },     /* Schienbein: Knie         */
    { B_HIPS,    {  10,  -86, 0, 0 } },
    { B_THIGH_R, {  10,  -46, 0, 0 } },
};
static const SkelBone gebannterBones[NB] = {      /* auch die Gebannte */
    { -1, { 0, -84, 0, 0 } }, { B_HIPS, { 0, -94, 0, 0 } }, { B_TORSO, { 0, -139, 0, 0 } },
    { B_TORSO, { -21, -131, 0, 0 } }, { B_UARM_L, { -21, -106, 0, 0 } }, { B_TORSO, { 21, -131, 0, 0 } }, { B_UARM_R, { 21, -106, 0, 0 } },
    { B_HIPS, { -9, -84, 0, 0 } }, { B_THIGH_L, { -9, -45, 0, 0 } }, { B_HIPS, { 9, -84, 0, 0 } }, { B_THIGH_R, { 9, -45, 0, 0 } },
};
static const SkelBone moorbrutBones[NB] = {
    { -1, { 0, -114, 0, 0 } }, { B_HIPS, { 0, -127, 0, 0 } }, { B_TORSO, { 0, -180, 0, 0 } },
    { B_TORSO, { -40, -172, 0, 0 } }, { B_UARM_L, { -40, -129, 0, 0 } }, { B_TORSO, { 40, -172, 0, 0 } }, { B_UARM_R, { 40, -129, 0, 0 } },
    { B_HIPS, { -13, -114, 0, 0 } }, { B_THIGH_L, { -13, -61, 0, 0 } }, { B_HIPS, { 13, -114, 0, 0 } }, { B_THIGH_R, { 13, -61, 0, 0 } },
};
static const SkelBone schlachterBones[NB] = {
    { -1, { 0, -112, 0, 0 } }, { B_HIPS, { 0, -125, 0, 0 } }, { B_TORSO, { 0, -185, 0, 0 } },
    { B_TORSO, { -34, -174, 0, 0 } }, { B_UARM_L, { -34, -140, 0, 0 } }, { B_TORSO, { 34, -174, 0, 0 } }, { B_UARM_R, { 34, -140, 0, 0 } },
    { B_HIPS, { -12, -112, 0, 0 } }, { B_THIGH_L, { -12, -60, 0, 0 } }, { B_HIPS, { 12, -112, 0, 0 } }, { B_THIGH_R, { 12, -60, 0, 0 } },
};
static const SkelBone speierBones[NB_SPEIER] = {
    { -1, { 0, -125, 0, 0 } }, { B_HIPS, { 0, -139, 0, 0 } }, { B_TORSO, { 0, -206, 0, 0 } },
    { B_TORSO, { -39, -194, 0, 0 } }, { B_UARM_L, { -39, -157, 0, 0 } }, { B_TORSO, { 39, -194, 0, 0 } }, { B_UARM_R, { 39, -157, 0, 0 } },
    { B_HIPS, { -14, -125, 0, 0 } }, { B_THIGH_L, { -14, -67, 0, 0 } }, { B_HIPS, { 14, -125, 0, 0 } }, { B_THIGH_R, { 14, -67, 0, 0 } },
    { B_TORSO, { -17, -191, -20, 0 } },     /* Fluegel links            */
    { B_TORSO, {  17, -191, -20, 0 } },
    { B_HIPS,  {   0, -119, -17, 0 } },     /* Schwanz                  */
};
static const SkelBone hundBones[NB_HUND] = {
    { -1,      {   0, -56, -16, 0 } },      /* Becken                   */
    { D_HIPS,  {   0, -58,   2, 0 } },      /* Brust                    */
    { D_CHEST, {   0, -68,  32, 0 } },      /* Kopf                     */
    { D_CHEST, { -10, -52,  22, 0 } },      /* Vorderbeine              */
    { D_CHEST, {  10, -52,  22, 0 } },
    { D_HIPS,  { -10, -52, -30, 0 } },      /* Hinterbeine              */
    { D_HIPS,  {  10, -52, -30, 0 } },
    { D_HIPS,  {   0, -62, -42, 0 } },      /* Rute                     */
};
static const SkelBone batBones[NB_BAT] = {
    { -1, { 0, 0, 0, 0 } }, { F_BODY, { -5, -2, 0, 0 } }, { F_BODY, { 5, -2, 0, 0 } },
};

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone (Drehfolge wie r3d_rot_matrix):
 *   x: Arme und Beine heben sich bei x > 0 nach vorn/oben, das Schienbein knickt bei x < 0 nach
 *      hinten; Huefte, Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: dreht nach rechts (zu +x). Am Unterarm dreht y die Hellebarde waagerecht (sie steckt quer
 *      in der Faust und zeigt in der Ruhepose nach vorn).
 *   z: Arme zur Seite - links mit z > 0, rechts mit z < 0.
 * Die Summe der x-Winkel von Ober- und Unterarm bestimmt, wie steil die Hellebarde steht:
 * 0 = waagerecht nach vorn, 90 = senkrecht nach oben, < 0 = Spitze nach unten.
 */
enum { HP_IDLE, HP_L1A, HP_L1B, HP_L2B, HP_L3A, HP_L3B, HP_HVA, HP_HVB, HP_SPIN, HP_ROLL,
       HP_BLOCK, HP_DRINK, HP_OIL, HP_HURT, HP_DEAD, HP_RIPB, HP_REST, NHP };

static const short heroPoses[NHP][NB][3] = {
    /*            Huefte       Rumpf         Kopf          Oberarm l     Unterarm l   Oberarm r      Unterarm r     Oberschenkel l Schienbein l Oberschenkel r Schienbein r */
    /* IDLE */  {{0, 0, 0},   {-6, -8, 0},  {4, 8, 0},    {18, 0, 10},  {30, 0, 0},  {28, 0, -8},   {18, 0, 0},    {14, 0, 4},   {-16, 0, 0}, {-6, 0, -4},   {-10, 0, 0}},
    /* L1A */   {{0, 15, 0},  {-4, 45, 0},  {4, -40, 0},  {40, 0, 22},  {40, 0, 0},  {52, 0, -34},  {-46, 25, 0},  {22, 0, 6},   {-22, 0, 0}, {-10, 0, -6},  {-10, 0, 0}},
    /* L1B */   {{0, -15, 0}, {-10, -45, 0},{6, 40, 0},   {12, 0, 30},  {20, 0, 0},  {58, 0, -18},  {-52, -60, 0}, {24, 0, 6},   {-24, 0, 0}, {-12, 0, -6},  {-12, 0, 0}},
    /* L2B */   {{0, 15, 0},  {-10, 55, 0}, {6, -45, 0},  {30, 0, 20},  {30, 0, 0},  {50, 0, -42},  {-44, 40, 0},  {20, 0, 6},   {-20, 0, 0}, {-12, 0, -6},  {-14, 0, 0}},
    /* L3A */   {{0, 10, 0},  {-4, 30, 0},  {2, -26, 0},  {30, 0, 14},  {40, 0, 0},  {-18, 0, -14}, {18, 0, 0},    {16, 0, 4},   {-18, 0, 0}, {-8, 0, -4},   {-14, 0, 0}},
    /* L3B */   {{0, -6, 0},  {-16, -20, 0},{10, 22, 0},  {-20, 0, 14}, {30, 0, 0},  {78, 0, -4},   {-78, 0, 0},   {42, 0, 2},   {-34, 0, 0}, {-26, 0, -2},  {-10, 0, 0}},
    /* HVA */   {{0, 0, 0},   {14, 0, 0},   {-10, 0, 0},  {150, 0, 12}, {40, 0, 0},  {165, 0, -10}, {30, 0, 0},    {12, 0, 4},   {-14, 0, 0}, {-12, 0, -4},  {-8, 0, 0}},
    /* HVB */   {{0, 0, 0},   {-32, 0, 0},  {24, 0, 0},   {52, 0, 10},  {-18, 0, 0}, {48, 0, -6},   {-78, 0, 0},   {44, 0, 3},   {-40, 0, 0}, {-28, 0, -3},  {-14, 0, 0}},
    /* SPIN */  {{0, 0, 0},   {-12, -30, 0},{6, 30, 0},   {40, 0, 70},  {10, 0, 0},  {62, 0, -26},  {-56, -62, 0}, {20, 0, 10},  {-30, 0, 0}, {-16, 0, -10}, {-24, 0, 0}},
    /* ROLL */  {{0, 0, 0},   {-55, 0, 0},  {-20, 0, 0},  {70, 0, 10},  {70, 0, 0},  {64, 0, -10},  {30, 0, 0},    {115, 0, 4},  {-135, 0, 0},{110, 0, -4},  {-135, 0, 0}},
    /* BLOCK */ {{0, -12, 0}, {6, -18, 0},  {-4, 24, 0},  {72, 0, 24},  {50, 0, 0},  {62, 0, -8},   {-6, -90, 0},  {22, 0, 8},   {-26, 0, 0}, {-16, 0, -8},  {-16, 0, 0}},
    /* DRINK */ {{0, 0, 0},   {6, 0, 0},    {28, 0, 0},   {125, 0, 16}, {55, 0, 0},  {12, 0, -10},  {30, 0, 0},    {6, 0, 4},    {-8, 0, 0},  {-4, 0, -4},   {-6, 0, 0}},
    /* OIL */   {{0, 0, 0},   {-4, 18, 0},  {-14, 20, 0}, {88, 0, -30}, {34, 0, 0},  {36, 0, -10},  {40, 0, 0},    {10, 0, 4},   {-12, 0, 0}, {-6, 0, -4},   {-8, 0, 0}},
    /* HURT */  {{0, 0, 0},   {22, 0, 0},   {22, 0, 0},   {30, 0, 34},  {10, 0, 0},  {30, 0, -34},  {20, 0, 0},    {-10, 0, 0},  {0, 0, 0},   {16, 0, 0},    {-22, 0, 0}},
    /* DEAD */  {{84, 0, 0},  {6, 0, 0},    {-4, 30, 0},  {-80, 0, 30}, {10, 0, 0},  {-80, 0, -30}, {30, 0, 0},    {-4, 0, 10},  {-10, 0, 0}, {8, 0, -8},    {-30, 0, 0}},
    /* RIPB */  {{0, -6, 0},  {-34, -10, 0},{26, 10, 0},  {-10, 0, 14}, {40, 0, 0},  {82, 0, -4},   {-102, 0, 0},  {48, 0, 2},   {-46, 0, 0}, {-30, 0, -2},  {-12, 0, 0}},
    /* REST */  {{0, 0, 0},   {-34, 0, 0},  {10, 0, 0},   {60, 0, 10},  {40, 0, 0},  {40, 0, -10},  {50, 0, 0},    {100, 0, 4},  {-120, 0, 0},{80, 0, -4},   {-150, 0, 0}},
};
/* so weit sinkt die Huefte in der Pose (Hocke, Ausfallschritt, liegend) */
static const short heroDrop[NHP] = { 3, 4, 4, 4, 2, 10, 2, 12, 6, 44, 6, 0, 0, 0, 72, 14, 40 };

/* Kreaturen mit menschlichem Skelett (Gebannte, Moorbrut, Schlachter, Wasserspeier) */
enum { MP_IDLE, MP_WALK, MP_RAISE, MP_SMASH, MP_SWA, MP_SWB, MP_HURT, MP_STAGGER, MP_DIE, MP_CHARGE,
       MP_ROAR, MP_FLY, MP_PERCH, NMP };

static const short monPoses[NMP][NB][3] = {
    /*             Huefte       Rumpf         Kopf          Oberarm l     Unterarm l   Oberarm r      Unterarm r     Oberschenkel l Schienbein l Oberschenkel r Schienbein r */
    /* IDLE */    {{0, 0, 0},   {-22, 0, 0},  {18, 0, 0},   {16, 0, 8},   {22, 0, 0},  {16, 0, -8},   {22, 0, 0},    {10, 0, 2},   {-16, 0, 0}, {6, 0, -2},    {-12, 0, 0}},
    /* WALK */    {{0, 0, 0},   {-18, 0, 0},  {14, 0, 0},   {58, 0, 10},  {10, 0, 0},  {52, 0, -12},  {14, 0, 0},    {0, 0, 2},    {0, 0, 0},   {0, 0, -2},    {0, 0, 0}},
    /* RAISE */   {{0, 0, 0},   {14, 0, 0},   {12, 0, 0},   {150, 0, 22}, {30, 0, 0},  {150, 0, -22}, {30, 0, 0},    {8, 0, 4},    {-12, 0, 0}, {-6, 0, -4},   {-8, 0, 0}},
    /* SMASH */   {{0, 0, 0},   {-42, 0, 0},  {22, 0, 0},   {48, 0, 10},  {-10, 0, 0}, {48, 0, -10},  {-10, 0, 0},   {32, 0, 3},   {-34, 0, 0}, {-16, 0, -3},  {-10, 0, 0}},
    /* SWA */     {{0, 12, 0},  {-10, 40, 0}, {10, -30, 0}, {30, 0, 16},  {30, 0, 0},  {70, 0, -64},  {30, 0, 0},    {18, 0, 4},   {-20, 0, 0}, {-8, 0, -4},   {-10, 0, 0}},
    /* SWB */     {{0, -12, 0}, {-26, -44, 0},{14, 34, 0},  {14, 0, 30},  {20, 0, 0},  {82, 0, 12},   {12, 0, 0},    {26, 0, 4},   {-26, 0, 0}, {-12, 0, -4},  {-12, 0, 0}},
    /* HURT */    {{0, 0, 0},   {26, 0, 0},   {26, 0, 0},   {24, 0, 30},  {16, 0, 0},  {24, 0, -30},  {16, 0, 0},    {-8, 0, 0},   {0, 0, 0},   {14, 0, 0},    {-20, 0, 0}},
    /* STAGGER */ {{0, 0, 0},   {30, 0, 10},  {34, 20, 0},  {60, 0, 50},  {20, 0, 0},  {40, 0, -60},  {10, 0, 0},    {32, 0, 4},   {-62, 0, 0}, {-10, 0, -6},  {-20, 0, 0}},
    /* DIE */     {{-80, 0, 0}, {-10, 0, 0},  {30, 30, 0},  {100, 0, 24}, {0, 0, 0},   {100, 0, -24}, {0, 0, 0},     {10, 0, 6},   {-20, 0, 0}, {-6, 0, -6},   {-10, 0, 0}},
    /* CHARGE */  {{0, 0, 0},   {-36, 0, 0},  {26, 0, 0},   {-30, 0, 14}, {60, 0, 0},  {-30, 0, -14}, {60, 0, 0},    {0, 0, 2},    {0, 0, 0},   {0, 0, -2},    {0, 0, 0}},
    /* ROAR */    {{0, 0, 0},   {26, 0, 0},   {34, 0, 0},   {60, 0, 72},  {40, 0, 0},  {60, 0, -72},  {40, 0, 0},    {20, 0, 8},   {-26, 0, 0}, {-12, 0, -8},  {-16, 0, 0}},
    /* FLY */     {{0, 0, 0},   {-30, 0, 0},  {24, 0, 0},   {70, 0, 20},  {30, 0, 0},  {70, 0, -20},  {30, 0, 0},    {60, 0, 6},   {-90, 0, 0}, {60, 0, -6},   {-90, 0, 0}},
    /* PERCH */   {{0, 0, 0},   {-40, 0, 0},  {36, 0, 0},   {40, 0, 30},  {60, 0, 0},  {40, 0, -30},  {60, 0, 0},    {100, 0, 10}, {-140, 0, 0},{100, 0, -10}, {-140, 0, 0}},
};

/* Hund: Becken, Brust, Kopf, Beine vorn l/r, hinten l/r, Rute */
enum { DP_IDLE, DP_RUN, DP_CROUCH, DP_LEAP, DP_BITE, DP_HURT, DP_DIE, NDP };
static const short houndPoses[NDP][NB_HUND][3] = {
    /*            Becken        Brust         Kopf          vorn l        vorn r        hinten l      hinten r      Rute */
    /* IDLE */   {{0, 0, 0},   {0, 0, 0},    {-8, 0, 0},   {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {-20, 0, 0}},
    /* RUN */    {{0, 0, 0},   {-6, 0, 0},   {6, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {10, 0, 0}},
    /* CROUCH */ {{8, 0, 0},   {-14, 0, 0},  {-14, 0, 0},  {30, 0, 0},   {30, 0, 0},   {-30, 0, 0},  {-30, 0, 0},  {-35, 0, 0}},
    /* LEAP */   {{-8, 0, 0},  {10, 0, 0},   {16, 0, 0},   {60, 0, 0},   {56, 0, 0},   {-60, 0, 0},  {-56, 0, 0},  {20, 0, 0}},
    /* BITE */   {{0, 0, 0},   {-10, 0, 0},  {-24, 0, 0},  {24, 0, 0},   {20, 0, 0},   {-10, 0, 0},  {-10, 0, 0},  {0, 0, 0}},
    /* HURT */   {{0, 0, 0},   {16, 0, 0},   {20, 20, 0},  {-20, 0, 0},  {-24, 0, 0},  {20, 0, 0},   {24, 0, 0},   {-30, 0, 0}},
    /* DIE */    {{0, 0, 0},   {0, 0, 0},    {-20, 30, 0}, {40, 0, 20},  {40, 0, -20}, {-40, 0, 20}, {-40, 0, -20},{-40, 0, 0}},
};

/* Gehen: vier Schritte, nur die Beine (Oberschenkel l, Schienbein l, Oberschenkel r, Schienbein r) */
static const short walkLegs[4][4] = { { 26, -8, -20, -30 }, { -2, -12, 22, -54 }, { -20, -30, 26, -8 }, { 22, -54, -2, -12 } };

static void pose_set(SVECTOR *out, const short (*p)[3], int n)
{
    int i;
    for (i = 0; i < n; i++) {
        out[i].vx = DEG(p[i][0]);
        out[i].vy = DEG(p[i][1]);
        out[i].vz = DEG(p[i][2]);
    }
}

/* Beine aus dem Gehzyklus (phase 0..4095), amp in 1/16 */
static void pose_legs(SVECTOR *out, int phase, int amp)
{
    int k = (phase >> 10) & 3, w = (phase & 1023) << 2;
    const short *a = walkLegs[k], *b = walkLegs[(k + 1) & 3];
    out[B_THIGH_L].vx += DEG((a[0] + (((b[0] - a[0]) * w) >> 12)) * amp >> 4);
    out[B_SHIN_L].vx  += DEG((a[1] + (((b[1] - a[1]) * w) >> 12)) * amp >> 4);
    out[B_THIGH_R].vx += DEG((a[2] + (((b[2] - a[2]) * w) >> 12)) * amp >> 4);
    out[B_SHIN_R].vx  += DEG((a[3] + (((b[3] - a[3]) * w) >> 12)) * amp >> 4);
    out[B_HIPS].vy += (isin(phase) * DEG(5)) >> 12;
}

/* rot[] laeuft mit rate (4096 = sofort) auf tgt[] zu */
static void pose_ease(SVECTOR *rot, const SVECTOR *tgt, int n, int rate)
{
    int i;
    for (i = 0; i < n; i++) {
        rot[i].vx += ((tgt[i].vx - rot[i].vx) * rate) >> 12;
        rot[i].vy += ((tgt[i].vy - rot[i].vy) * rate) >> 12;
        rot[i].vz += ((tgt[i].vz - rot[i].vz) * rate) >> 12;
    }
}

/* Punkt im Modell eines Bones (Ruhepose) -> Welt; nach skel_update. yaw dreht um die Hochachse */
static void bone_point(const Skeleton *s, int bone, int x, int y, int z, const VECTOR *pos, int yaw, VECTOR *out)
{
    const MATRIX *m = &s->mat[bone];
    long mx = ((m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z) >> 12) + m->t[0];
    long my = ((m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z) >> 12) + m->t[1];
    long mz = ((m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z) >> 12) + m->t[2];
    long c = icos(yaw), sn = isin(yaw);
    out->vx = pos->vx + ((mx * c + mz * sn) >> 12);
    out->vy = pos->vy + my;
    out->vz = pos->vz + ((mz * c - mx * sn) >> 12);
}

/* ================================================================== Daten */

static Level lvl;
static GfxTexture stadtTex, fxTex, logoTex;
static Mesh meshWendel, meshMon[EK_COUNT], meshProp[PR_COUNT], meshItem[IT_COUNT];
static Mesh meshLamp, meshFountain, meshBell;
static SoundSample sndSwing, sndSwingHeavy, sndHit, sndHitHeavy, sndBlock, sndParry, sndRoll, sndHurt;
static SoundSample sndFall, sndGroan, sndShriek, sndBark, sndBat, sndRoar, sndBoss, sndScreech, sndSlam;
static SoundSample sndIgnite, sndDrink, sndPickup, sndFountain, sndBell, sndGate, sndWood, sndFog;
static SoundSample sndMove, sndSelect;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackNight = XATRACK_NACHT;
static const XaTrack trackBoss = XATRACK_KAMPF;

#define FOG_R 14                            /* Nebel: dunkles Nachtblau */
#define FOG_G 18
#define FOG_B 34
#define FOG_NEAR 800                        /* dichter Nebel: dahinter verschwindet die Stadt, */
#define FOG_FAR 2700                        /* und was ganz darin liegt, wird nicht gezeichnet */
#define VIEW_FAR 2900

static const LvInfo *cur;                   /* Daten des aktuellen Gebiets (levels.h) */
static int area;                            /* 0 Hafen, 1 Altstadt, 2 Domberg */
static const char *const areaName[3] = { "I. DER HAFEN", "II. DIE ALTSTADT", "III. DER DOMBERG" };
static const char *const areaSub[3] = { "DIE FISCHER SCHLAFEN NICHT MEHR", "WO DIE GLOCKEN SCHWEIGEN", "DER WAECHTER AUF DEM DACH" };

enum { S_TITLE, S_STORY, S_PLAY, S_PAUSE, S_DEAD, S_END };
static int state, menuSel, menuPage, frame, stateTime, playTime;
static int sMsg, sPrompt, sBoss, sMenu;
static int hitstop, shake;
static char msgText[40], msgText2[40];
static int msgTime;

static void message(const char *a, const char *b, int time)
{
    int i;
    for (i = 0; a && a[i] && i < 39; i++) msgText[i] = a[i];
    msgText[i] = 0;
    for (i = 0; b && b[i] && i < 39; i++) msgText2[i] = b[i];
    msgText2[i] = 0;
    msgTime = time;
}

/* ---- Spielstand (Memory Card) ---- */
typedef struct {
    u_char version, level, fountain, finished;
    u_char tonics, oil, pad0, pad1;
    u_long items[3];                        /* aufgesammelte Gegenstaende je Gebiet (Bit = Nummer in der Liste) */
    u_long kills[3];                        /* besiegte Kreaturen je Gebiet */
    long   time;                            /* Spielzeit in Schritten (60 pro Sekunde) */
    short  deaths, tokens;
} SaveData;
static SaveData save;
static const CardSave saveFile = { "BESLES-99999MORGENGR", "MORGENGRAUEN", (u_long *)ASSET_ICON };
static int haveSave, cardMsg;

/* ================================================================== Figuren */

enum { A_NONE, A_L1, A_L2, A_L3, A_HEAVY, A_SPIN, A_RIPOSTE, A_ROLL, A_DRINK, A_OIL, A_HURT, A_DOWN, A_REST, A_DEAD };

/* Angriffe: Ausholen, Schlag, Ausklingen (Schritte zu 1/60 s), Posen, Schaden, Ausdauer,
   Reichweite, halber Winkel (4096 = Vollkreis), Vorwaertsschritt je Schritt waehrend des Schlags */
typedef struct {
    u_char wind, strike, recover, poseA, poseB;
    short dmg, stam, reach, arc, lunge;
} AttackDef;
static const AttackDef attacks[A_RIPOSTE + 1] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 8, 7, 18, HP_L1A, HP_L1B, 22, 14, 205, 900, 3 },      /* leichter Schlag 1: von rechts quer */
    { 6, 7, 18, HP_L1B, HP_L2B, 24, 14, 205, 900, 3 },      /* 2: zurueck von links              */
    { 10, 8, 24, HP_L3A, HP_L3B, 34, 18, 235, 380, 6 },     /* 3: Stoss nach vorn                */
    { 20, 8, 26, HP_HVA, HP_HVB, 56, 30, 220, 520, 4 },     /* schwerer Schlag von oben          */
    { 6, 22, 18, HP_L1A, HP_SPIN, 40, 34, 220, 2048, 0 },   /* Rundumschlag nach der Kette       */
    { 12, 8, 26, HP_L3A, HP_RIPB, 150, 0, 210, 640, 5 },    /* Gnadenstoss nach einer Parade     */
};

#define HERO_R    30
#define HERO_H    170
#define HERO_RUN  8                         /* Einheiten je Schritt (1 m = 100): 4.8 m/s */
#define STAM_MAX  100
#define PARRY_T   9                         /* so viele Schritte nach dem Druecken von L1 pariert man */
#define ROLL_T    24
#define BURN_T    (60 * 30)

typedef struct {
    LevelBody body;
    Skeleton skel;
    int yaw, moveYaw, moving, walk, drop;
    int hp, hpMax, stam, stamWait;
    int act, actT, actLen, chain, buffered, swingId, hitDone;
    int iframes, guard, blockT;
    int tonics, oil, burn, tokens;
    int lock, deathT, lean;
    int lastTip;                            /* Spur der Klinge gueltig */
    VECTOR tip, mid;
    int fountain;                           /* letzter Brunnen (-1 = Start des Gebiets) */
} Hero;
static Hero hero;

/* ---- Kreaturen ---- */
enum { E_IDLE, E_CHASE, E_WIND, E_STRIKE, E_RECOVER, E_HURT, E_STAGGER, E_CIRCLE, E_DYING, E_GONE,
       E_PERCH, E_LAND, E_ROAR, E_FLY, E_SWOOP };

typedef struct {
    short hp, speed, radius, height, sight, reach, poise, dmg, wind, strike, recover;
} KindDef;
/* poise: 0 = jeder Treffer unterbricht, 1 = nur schwere Schlaege, 2 = nie (nur die Parade) */
static const KindDef kinds[EK_COUNT] = {
    /* hp  tempo  r   hoehe sicht reich poise schaden aus schlag erholen */
    {  70,  3,   30, 170, 1400, 150,  0,  16,  30, 10, 34 },   /* Gebannter    */
    {  55,  4,   28, 165, 1500, 150,  0,  12,  20,  8, 26 },   /* Gebannte     */
    {  40, 11,   30,  80, 1800, 380,  0,  14,  18, 18, 36 },   /* Hund         */
    {  16,  9,   24,  60, 1500, 420,  0,   8,  12, 34, 40 },   /* Fledermaus   */
    { 230,  3,   46, 230, 1300, 200,  1,  32,  44, 12, 50 },   /* Moorbrut     */
    { 650,  4,   44, 240, 1600, 225,  2,  28,  32, 10, 36 },   /* Schlachter   */
    { 900,  5,   48, 270, 2000, 240,  2,  30,  30, 10, 34 },   /* Wasserspeier */
};
static const char *const bossName[EK_COUNT] = { 0, 0, 0, 0, 0, "DER SCHLACHTER VOM FISCHMARKT", "DER WASSERSPEIER" };

typedef struct {
    LevelBody body;
    Skeleton skel;
    short kind, state, timer, hp;
    short yaw, wantYaw, homeYaw, drop, walk;
    short pose, poseRate, lastPose, poseT, skelDirty;
    short attack, hitDone, hitBy, alert, glint, fade;
    short knock, knockYaw, flyY, circle, phase, combo, ent, src, hidden;
    long homeX, homeY, homeZ, tx, tz;
} Enemy;
#define MAX_ENEMY LV_MAX_ENEMIES
static Enemy foes[MAX_ENEMY];
static int nfoes, boss = -1, bossFight, bossDone, bossBar;

/* ---- Gegenstaende, Kulissen, Brunnen, Laternen ---- */
typedef struct { VECTOR pos; short kind, ent, sector, taken; } Item;
typedef struct { VECTOR pos; short kind, ang, sector, broken, hp; } Prop;
typedef struct { VECTOR pos; short sector, ent; } Spot;
static Item items[LV_MAX_ITEMS];
static Prop props[LV_MAX_PROPS];
static Spot fountains[LV_MAX_FOUNTAINS], lamps[LV_MAX_LAMPS], glows[LV_MAX_GLOWS];
static int nitems, nprops, nfount, nlamps, nglows, gateProp = -1, gateOpen, gateLift;

/* ---- Effekte ---- */
enum { FX_GLOW, FX_FOG, FX_SPARK, FX_FLAME, FX_RING, FX_SPLINTER, FX_DUST };
typedef struct { VECTOR pos; short kind, t, life, size, vx, vy, vz; u_char r, g, b, pad; } Fx;
#define MAX_FX 72
static Fx fxs[MAX_FX];

#define TRAIL 6                             /* Spur der Klinge: so viele Stellen */
static VECTOR trailTip[TRAIL], trailMid[TRAIL];
static int trailN, trailFade;

/* ================================================================== Geraeusche */

static int camYaw;                          /* Blickrichtung der Kamera */

/* Geraeusch an einem Ort: leiser mit der Entfernung, links/rechts nach der Richtung zur Kamera */
static void sfx_at(const SoundSample *s, const VECTOR *p, int vol, int range)
{
    long dx = p->vx - hero.body.pos.vx, dz = p->vz - hero.body.pos.vz;
    long d = dist2d(dx, dz);
    int v, voice, pan, l, r;
    if (d >= range) return;
    v = (int)((vol * (range - d)) / range);
    pan = isin(r3d_atan2(dx, dz) - camYaw);             /* rechts > 0 */
    l = (v * (4096 - (pan >> 1))) >> 12;
    r = (v * (4096 + (pan >> 1))) >> 12;
    voice = sound_fx(s, v);
    sound_set_volume(voice, CLAMP(l, 0, 0x3fff), CLAMP(r, 0, 0x3fff));
}

/* ================================================================== Effekte */

static Fx *fx_add(int kind, const VECTOR *p, int size, int life)
{
    int i, best = 0;
    Fx *f;
    for (i = 0; i < MAX_FX; i++) {
        if (!fxs[i].life) { best = i; break; }
        if (fxs[i].t > fxs[best].t) best = i;          /* sonst den aeltesten ersetzen */
    }
    f = &fxs[best];
    f->pos = *p;
    f->kind = kind;
    f->t = 0;
    f->life = life;
    f->size = size;
    f->vx = f->vy = f->vz = 0;
    f->r = f->g = f->b = 128;
    return f;
}

static void fx_color(Fx *f, int r, int g, int b)
{
    f->r = r;
    f->g = g;
    f->b = b;
}

/* Funken in alle Richtungen (Treffer, Parade) */
static void fx_sparks(const VECTOR *p, int n, int r, int g, int b)
{
    int i;
    Fx *f = fx_add(FX_GLOW, p, 34, 8);
    fx_color(f, r, g, b);
    for (i = 0; i < n; i++) {
        f = fx_add(FX_SPARK, p, 6 + rnd(5), 12 + rnd(10));
        f->vx = rnd(17) - 8;
        f->vy = -rnd(9) - 2;
        f->vz = rnd(17) - 8;
        fx_color(f, r, g, b);
    }
}

/* Nebelschwaden (eine Kreatur loest sich auf, Kampfplatz) */
static void fx_fog(const VECTOR *p, int n, int spread, int size)
{
    int i;
    for (i = 0; i < n; i++) {
        VECTOR q = *p;
        Fx *f;
        q.vx += rnd(spread * 2 + 1) - spread;
        q.vz += rnd(spread * 2 + 1) - spread;
        q.vy -= rnd(spread + 1);
        f = fx_add(FX_FOG, &q, size + rnd(size), 50 + rnd(40));
        f->vy = -1 - rnd(2);
        f->vx = rnd(3) - 1;
        fx_color(f, 60, 72, 96);
    }
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->pos.vx += f->vx;
        f->pos.vy += f->vy;
        f->pos.vz += f->vz;
        if (f->kind == FX_SPARK || f->kind == FX_SPLINTER) f->vy += 1;     /* fallen */
        if (f->kind == FX_FLAME && (f->t & 3) == 0) f->vy--;              /* steigen */
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png: Ausschnitt (u, v, 32 x 32), halbe Groesse in Welteinheiten;
   mode 1 = additiv (Licht, Feuer), 2 = subtraktiv (Schatten, Rauch) */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > 5000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 200) w = 200;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += fxTex.u;
    v += fxTex.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + 31, v, u, v + 31, u + 31, v + 31);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

/* flach auf dem Boden liegendes Bild (Schein der Laterne, Druckwelle), halbe Kantenlaenge size */
static void fx_ground(const VECTOR *c, int size, int u, int v, int r, int g, int b, int mode)
{
    VECTOR q[4];
    int sx[4], sy[4], z[4], i, zmax = 0;
    POLY_FT4 *p;
    for (i = 0; i < 4; i++) {
        q[i] = *c;
        q[i].vy -= 3;
        q[i].vx += (i & 1) ? size : -size;
        q[i].vz += (i & 2) ? -size : size;
        z[i] = r3d_project(&q[i], &sx[i], &sy[i]);
        if (z[i] < 16) return;
        if (z[i] > zmax) zmax = z[i];
    }
    if (zmax > 5000) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += fxTex.u;
    v += fxTex.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2], sx[3], sy[3]);
    setUV4(p, u, v, u + 31, v, u, v + 31, u + 31, v + 31);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(zmax + 40), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, r, g, b;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;             /* 4096 -> 0 */
        r = (f->r * k) >> 12;
        g = (f->g * k) >> 12;
        b = (f->b * k) >> 12;
        switch (f->kind) {
        case FX_GLOW:     fx_quad(&f->pos, f->size, 0, 0, r, g, b, 1, -30); break;
        case FX_FOG:      fx_quad(&f->pos, f->size + (f->t >> 1), 32, 0, r, g, b, 1, -10); break;
        case FX_DUST:     fx_quad(&f->pos, f->size + f->t, 32, 0, r, g, b, 2, -10); break;
        case FX_SPARK:    fx_quad(&f->pos, f->size, 64, 0, r, g, b, 1, -20); break;
        case FX_FLAME:    fx_quad(&f->pos, f->size - (f->t * f->size) / (f->life * 2), 96, 0, r, g, b, 1, -20); break;
        case FX_SPLINTER: fx_quad(&f->pos, f->size, 32, 32, f->r, f->g, f->b, 1, -10); break;
        case FX_RING:     fx_ground(&f->pos, f->size + f->t * 14, 0, 32, r, g, b, 1); break;
        }
    }
}

/* Spur der Klinge: Streifen zwischen den letzten Stellen von Spitze und Mitte (additiv). Alle
   Streifen kommen in denselben OT-Eintrag (Tiefe der Figur), davor die Umschaltung auf additive
   Mischung: einfarbige halbtransparente Flaechen mischen so, wie die zuletzt gezeichnete
   Textur-Seite es vorgibt */
static void trail_draw(void)
{
    int i, n = 0, r = 90, g = 96, b = 110, slot, z;
    DR_TPAGE *tp;
    if (trailN < 2 || trailFade <= 0) return;
    if (hero.burn) { r = 140; g = 80; b = 24; }
    r = r * trailFade >> 4;
    g = g * trailFade >> 4;
    b = b * trailFade >> 4;
    z = r3d_view_depth(&hero.body.pos);
    slot = r3d_ot_index(z > 80 ? z - 80 : 0);
    for (i = 0; i + 1 < trailN; i++) {
        int x0, y0, x1, y1, x2, y2, x3, y3, k0, k1;
        POLY_G4 *p;
        if (r3d_project(&trailTip[i], &x0, &y0) < 16 || r3d_project(&trailMid[i], &x1, &y1) < 16 ||
            r3d_project(&trailTip[i + 1], &x2, &y2) < 16 || r3d_project(&trailMid[i + 1], &x3, &y3) < 16) continue;
        p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
        if (!p) break;
        k0 = 4096 - (i << 12) / trailN;                 /* Stelle 0 ist die neueste */
        k1 = 4096 - ((i + 1) << 12) / trailN;
        setPolyG4(p);
        setSemiTrans(p, 1);
        setXY4(p, x0, y0, x1, y1, x2, y2, x3, y3);
        setRGB0(p, r * k0 >> 12, g * k0 >> 12, b * k0 >> 12);
        setRGB1(p, (r * k0 >> 12) >> 2, (g * k0 >> 12) >> 2, (b * k0 >> 12) >> 2);
        setRGB2(p, r * k1 >> 12, g * k1 >> 12, b * k1 >> 12);
        setRGB3(p, (r * k1 >> 12) >> 2, (g * k1 >> 12) >> 2, (b * k1 >> 12) >> 2);
        addPrim(gfx_ot() + slot, p);
        n++;
    }
    if (!n) return;
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + slot, tp);
}

/* Vollbild-Toenung: mode 1 = additiv, 2 = subtraktiv */
static void screen_tint(int r, int g, int b, int mode, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
    setDrawTPage(tp, 0, 1, getTPage(0, mode, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

/* Bildchen aus fx.png (Zeile ab v = 64, 16 x 16) als 2D-Sprite */
enum { IC_TONIC, IC_OIL, IC_TOKEN, IC_FLAME, IC_SKULL, IC_LOCK };
static void icon(int x, int y, int i)
{
    gfx_sprite_part(&fxTex, x, y, i * 16, 64, 16, 16, 0);
}

/* ================================================================== Kreaturen: Hilfen */

static int enemy_alive(const Enemy *e)
{
    return e->state < E_DYING || e->state >= E_PERCH;
}

/* Mitte des Koerpers (Ziel fuer Funken, Zielerfassung) */
static void enemy_center(const Enemy *e, VECTOR *c)
{
    *c = e->body.pos;
    c->vy -= e->flyY + kinds[e->kind].height / 2 - e->drop;
}

static void save_store(void);
static void enemy_reset(Enemy *e);

/* Ist eine wache Kreatur in der Naehe? Dann gibt es keine Rast am Brunnen */
static int foes_near(int range)
{
    int i;
    for (i = 0; i < nfoes; i++) {
        const Enemy *e = &foes[i];
        long dx = e->body.pos.vx - hero.body.pos.vx, dz = e->body.pos.vz - hero.body.pos.vz;
        if (!e->alert || !enemy_alive(e) || e->state == E_PERCH) continue;
        if (ABS(dx) < range && ABS(dz) < range) return 1;
    }
    return 0;
}

static void boss_finished(Enemy *e)
{
    bossFight = 0;
    bossDone = 1;
    music_play(&trackNight, 1);
    if (e->kind == EK_SCHLACHTER) {
        message("DER SCHLACHTER IST GEFALLEN", "DAS STADTTOR IST OFFEN", 300);
        gateOpen = 1;
        sound_fx(&sndGate, 0x3000);
    } else message("DER WASSERSPEIER IST GEFALLEN", "LAEUTE DIE GLOCKE IM DOM", 300);
}

/* Treffer von Wendel; heavy: schwerer Schlag (bringt auch die Moorbrut aus dem Tritt) */
static void enemy_damage(Enemy *e, int dmg, int heavy, int riposte)
{
    VECTOR c;
    const KindDef *k = &kinds[e->kind];
    if (!enemy_alive(e) || e->state == E_PERCH) return;
    enemy_center(e, &c);
    if (hero.burn) {
        Fx *f;
        dmg = dmg * 3 / 2;
        f = fx_add(FX_FLAME, &c, 26, 24);
        fx_color(f, 128, 90, 40);
    }
    fx_sparks(&c, heavy || riposte ? 7 : 4, 120, 110, 90);
    sfx_at(heavy || riposte ? &sndHitHeavy : &sndHit, &c, 0x3400, 3000);
    hitstop = riposte ? 10 : heavy ? 6 : 3;
    shake = riposte ? 9 : heavy ? 6 : 3;
    e->hp -= dmg;
    e->alert = 1;
    if (e->hp <= 0) {
        e->hp = 0;
        e->state = E_DYING;
        e->timer = 0;
        e->flyY = e->kind == EK_FLEDERMAUS ? e->flyY : 0;
        save.kills[area] |= 1UL << e->ent;
        if (e->kind == EK_SCHLACHTER || e->kind == EK_WASSERSPEIER) {
            sfx_at(e->kind == EK_SCHLACHTER ? &sndBoss : &sndScreech, &c, 0x3fff, 6000);
            hitstop = 16;
            shake = 14;
            boss_finished(e);
        } else sfx_at(e->kind == EK_HUND ? &sndBark : e->kind == EK_FLEDERMAUS ? &sndBat : &sndGroan, &c, 0x2400, 3000);
        return;
    }
    if (riposte || k->poise == 0 || (k->poise == 1 && heavy) || e->state == E_STAGGER) {
        if (e->state >= E_FLY) return;                      /* fliegender Wasserspeier bleibt oben */
        e->state = E_HURT;
        e->timer = riposte ? 34 : heavy ? 22 : 14;
        e->knock = riposte ? 9 : heavy ? 7 : 4;
        e->knockYaw = r3d_atan2(e->body.pos.vx - hero.body.pos.vx, e->body.pos.vz - hero.body.pos.vz);
    }
}

/* ================================================================== Wendel: Schaden */

static void hero_die(void)
{
    hero.hp = 0;
    hero.act = A_DEAD;
    hero.actT = 0;
    hero.lock = -1;
    hero.guard = 0;
    sound_fx(&sndFall, 0x3400);
    save.deaths++;
}

/* Rueckgabe: 0 = getroffen, 1 = geblockt, 2 = pariert, 3 = ausgewichen.
   heavy: wuchtig (wirft um, laesst sich nicht parieren, durchschlaegt den Block teilweise) */
static int hero_hurt(int dmg, const VECTOR *from, int heavy, Enemy *src)
{
    int ang, front;
    VECTOR c;
    if (hero.act == A_DEAD || state != S_PLAY) return 3;
    if (hero.iframes) return 3;
    ang = r3d_atan2(from->vx - hero.body.pos.vx, from->vz - hero.body.pos.vz);
    front = ABS(r3d_angle_diff(ang, hero.yaw)) < 1100;
    c = hero.body.pos;
    c.vy -= 110;
    c.vx += isin(ang) * 30 >> 12;
    c.vz += icos(ang) * 30 >> 12;
    if (hero.guard && front) {
        if (hero.blockT < PARRY_T && src && !heavy) {
            /* Parade: der Angreifer taumelt, jetzt sitzt der Gnadenstoss */
            src->state = E_STAGGER;
            src->timer = src->kind >= EK_SCHLACHTER ? 70 : 90;
            fx_sparks(&c, 9, 140, 130, 90);
            sound_fx(&sndParry, 0x3800);
            hitstop = 8;
            shake = 4;
            message("PARADE", 0, 50);
            return 2;
        }
        hero.stam -= heavy ? dmg * 2 : dmg * 3 / 2;
        hero.stamWait = 40;
        fx_sparks(&c, 4, 110, 100, 80);
        sound_fx(&sndBlock, 0x3000);
        hitstop = 3;
        if (hero.stam < 0 || heavy) {
            /* Deckung durchbrochen (oder wuchtiger Schlag): ein Teil kommt durch */
            hero.hp -= hero.stam < 0 ? dmg / 2 : dmg * 3 / 10;
            hero.stam = hero.stam < 0 ? 0 : hero.stam;
            hero.act = A_HURT;
            hero.actT = 0;
            hero.actLen = 34;
            hero.guard = 0;
            if (hero.hp <= 0) hero_die();
        }
        return 1;
    }
    hero.hp -= dmg;
    shake = heavy ? 10 : 6;
    hitstop = 4;
    sound_fx(&sndHurt, 0x3400);
    if (hero.hp <= 0) {
        hero_die();
        return 0;
    }
    hero.guard = 0;
    hero.act = heavy ? A_DOWN : A_HURT;
    hero.actT = 0;
    hero.actLen = heavy ? 56 : 18;
    hero.lean = ang;                                    /* weg vom Angreifer */
    return 0;
}

/* ================================================================== Wendel: Angriffe */

/* fass und kiste gehen zu Bruch */
static void prop_break(Prop *p)
{
    int i;
    VECTOR c = p->pos;
    c.vy -= 40;
    p->broken = 1;
    sfx_at(&sndWood, &c, 0x3000, 3000);
    for (i = 0; i < 7; i++) {
        Fx *f = fx_add(FX_SPLINTER, &c, 8 + rnd(6), 24 + rnd(14));
        f->vx = rnd(13) - 6;
        f->vy = -4 - rnd(6);
        f->vz = rnd(13) - 6;
        fx_color(f, 70, 52, 30);
    }
}

/* waehrend des Schlags: alle Kreaturen im Bogen vor Wendel (je Schlag einmal) */
static void hero_strike(void)
{
    const AttackDef *a = &attacks[hero.act];
    int i, heavy = hero.act == A_HEAVY || hero.act == A_SPIN, ripo = hero.act == A_RIPOSTE;
    for (i = 0; i < nfoes; i++) {
        Enemy *e = &foes[i];
        long dx, dz, d, top, bot;
        if (!enemy_alive(e) || e->state == E_PERCH || e->hitBy == hero.swingId) continue;
        dx = e->body.pos.vx - hero.body.pos.vx;
        dz = e->body.pos.vz - hero.body.pos.vz;
        if (ABS(dx) > 600 || ABS(dz) > 600) continue;
        d = dist2d(dx, dz);
        if (d > a->reach + kinds[e->kind].radius) continue;
        bot = e->body.pos.vy - e->flyY;
        top = bot - kinds[e->kind].height;
        if (top > hero.body.pos.vy - 20 || bot < hero.body.pos.vy - 230) continue;   /* zu hoch, zu tief */
        if (a->arc < 2048 && d > 40 && ABS(r3d_angle_diff(r3d_atan2(dx, dz), hero.yaw)) > a->arc) continue;
        if (ripo && e->state != E_STAGGER) continue;
        e->hitBy = hero.swingId;
        enemy_damage(e, a->dmg + rnd(a->dmg / 6 + 1), heavy, ripo);
        hero.hitDone = 1;
    }
    for (i = 0; i < nprops; i++) {
        Prop *p = &props[i];
        long dx, dz;
        if (p->broken || (p->kind != PR_FASS && p->kind != PR_KISTE)) continue;
        dx = p->pos.vx - hero.body.pos.vx;
        dz = p->pos.vz - hero.body.pos.vz;
        if (ABS(dx) > 300 || ABS(dz) > 300 || dist2d(dx, dz) > a->reach + 30) continue;
        if (a->arc < 2048 && ABS(r3d_angle_diff(r3d_atan2(dx, dz), hero.yaw)) > a->arc) continue;
        prop_break(p);
    }
}

/* naechste lebende Kreatur vor der Kamera (fuer die Zielerfassung), -1 = keine */
static int find_target(int maxDist, int around)
{
    int i, best = -1;
    long bestScore = 0x7fffffff;
    for (i = 0; i < nfoes; i++) {
        const Enemy *e = &foes[i];
        long dx = e->body.pos.vx - hero.body.pos.vx, dz = e->body.pos.vz - hero.body.pos.vz, d, score;
        int diff;
        if (!enemy_alive(e) || e->state == E_PERCH || e->hidden) continue;
        if (ABS(dx) > maxDist || ABS(dz) > maxDist) continue;
        d = dist2d(dx, dz);
        if (d > maxDist) continue;
        diff = ABS(r3d_angle_diff(r3d_atan2(dx, dz), around));
        if (diff > 1300) continue;
        score = d + diff;                                   /* nah und mittig bevorzugt */
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best;
}

static void attack_start(int act)
{
    const AttackDef *a = &attacks[act];
    int t;
    hero.act = act;
    hero.actT = 0;
    hero.actLen = a->wind + a->strike + a->recover;
    hero.buffered = 0;
    hero.hitDone = 0;
    hero.swingId++;
    hero.stam -= a->stam;
    hero.stamWait = 36;
    /* Richtung: auf das erfasste Ziel, sonst Hilfe auf die naechste Kreatur knapp voraus */
    if (hero.lock >= 0) t = hero.lock;
    else t = find_target(330, hero.moving ? hero.moveYaw : hero.yaw);
    if (t >= 0) hero.yaw = r3d_atan2(foes[t].body.pos.vx - hero.body.pos.vx, foes[t].body.pos.vz - hero.body.pos.vz);
    else if (hero.moving) hero.yaw = hero.moveYaw;
}

/* Ziel des Gnadenstosses: taumelnde Kreatur nah vor Wendel */
static int riposte_target(void)
{
    int i;
    for (i = 0; i < nfoes; i++) {
        const Enemy *e = &foes[i];
        long dx = e->body.pos.vx - hero.body.pos.vx, dz = e->body.pos.vz - hero.body.pos.vz;
        if (e->state != E_STAGGER || ABS(dx) > 260 || ABS(dz) > 260) continue;
        if (dist2d(dx, dz) > 250) continue;
        return i;
    }
    return -1;
}

/* ================================================================== Wendel: Steuerung */

/* Tasten, die in diesem Bild neu gedrueckt wurden. Ein Bild umfasst oft zwei Spielschritte:
   jeder Druck wird nur vom ersten Schritt verbraucht, der ihn abfragt */
static u_short padNew;

static void input_latch(void)
{
    int b;
    padNew = 0;
    for (b = 0; b < 16; b++) if (pad_pressed(0, (u_short)(1 << b))) padNew |= (u_short)(1 << b);
}

static int pressed(u_short m)
{
    if (!(padNew & m)) return 0;
    padNew &= (u_short)~m;
    return 1;
}

static void hero_target_pose(SVECTOR *tgt, int *rate)
{
    const AttackDef *a;
    int p = HP_IDLE, t = hero.actT, legs = 0, amp = 16, drop;
    *rate = 900;
    switch (hero.act) {
    case A_L1: case A_L2: case A_L3: case A_HEAVY: case A_SPIN: case A_RIPOSTE:
        a = &attacks[hero.act];
        if (t < a->wind) { p = a->poseA; *rate = 4096 / (a->wind > 2 ? a->wind - 1 : 1) + 200; }
        else if (t < a->wind + a->strike) { p = a->poseB; *rate = 1900; }
        else { p = t < a->wind + a->strike + (a->recover >> 1) ? a->poseB : HP_IDLE; *rate = 500; }
        break;
    case A_ROLL:   p = t < ROLL_T - 5 ? HP_ROLL : HP_IDLE; *rate = 1800; break;
    case A_DRINK:  p = t > 8 && t < 42 ? HP_DRINK : HP_IDLE; *rate = 700; break;
    case A_OIL:    p = t > 6 && t < 44 ? HP_OIL : HP_IDLE; *rate = 700; break;
    case A_HURT:   p = t < 10 ? HP_HURT : HP_IDLE; *rate = 1400; break;
    case A_DOWN:   p = t < 40 ? HP_DEAD : HP_IDLE; *rate = t < 40 ? 1300 : 500; break;
    case A_REST:   p = t > 6 && t < 60 ? HP_REST : HP_IDLE; *rate = 500; break;
    case A_DEAD:   p = HP_DEAD; *rate = 700; break;
    default:
        if (hero.guard) { p = HP_BLOCK; *rate = 1800; legs = hero.moving; amp = 8; }
        else { legs = hero.moving; }
        break;
    }
    pose_set(tgt, heroPoses[p], NB);
    drop = heroDrop[p];
    if (legs) {
        pose_legs(tgt, hero.walk, amp);
        if (!hero.guard) {                                  /* Laufen: vorgebeugt, linker Arm pendelt */
            tgt[B_TORSO].vx -= DEG(8);
            tgt[B_UARM_L].vx += (isin(hero.walk + 2048) * DEG(26)) >> 12;
        }
        drop += (ABS(isin(hero.walk * 2)) * 4) >> 12;
    }
    hero.drop += ((drop - hero.drop) * 1200) >> 12;
}

static void hero_update(void)
{
    int ix = 0, iz = 0, speed = 0, a = hero.act, t;
    const AttackDef *ad = &attacks[a <= A_RIPOSTE ? a : 0];

    if (hero.act != A_DEAD) {
        if (pad_held(0, PADLleft)) ix = -1;
        if (pad_held(0, PADLright)) ix = 1;
        if (pad_held(0, PADLup)) iz = 1;
        if (pad_held(0, PADLdown)) iz = -1;
    }
    hero.moving = ix || iz;
    if (hero.moving) hero.moveYaw = (camYaw + r3d_atan2(ix, iz)) & 4095;
    if (hero.iframes) hero.iframes--;
    if (hero.burn && --hero.burn == 0) message("DIE FLAMME IST ERLOSCHEN", 0, 120);

    /* Zielerfassung */
    if (hero.lock >= 0 && (!enemy_alive(&foes[hero.lock]) || foes[hero.lock].state == E_PERCH ||
        dist2d(foes[hero.lock].body.pos.vx - hero.body.pos.vx, foes[hero.lock].body.pos.vz - hero.body.pos.vz) > 1800))
        hero.lock = find_target(900, hero.yaw);
    if (pressed(PADR1) && hero.act != A_DEAD) {
        if (hero.lock >= 0) hero.lock = -1;
        else hero.lock = find_target(1400, camYaw);
        sound_fx(&sndMove, 0x1800);
    }

    hero.actT++;
    switch (a) {
    case A_NONE:
        hero.guard = pad_held(0, PADL1) && hero.stam > 0;
        if (hero.guard) hero.blockT++;
        else hero.blockT = 0;
        if (pressed(PADRleft) && hero.stam > 0) {
            int r = riposte_target();
            if (r >= 0) {
                attack_start(A_RIPOSTE);
                hero.yaw = r3d_atan2(foes[r].body.pos.vx - hero.body.pos.vx, foes[r].body.pos.vz - hero.body.pos.vz);
                message("GNADENSTOSS", 0, 70);
            } else attack_start(A_L1);
            hero.guard = 0;
        } else if (pressed(PADRup) && hero.stam > 0) {
            attack_start(A_HEAVY);
            hero.guard = 0;
        } else if (pressed(PADRdown) && hero.stam > 0) {
            hero.act = A_ROLL;
            hero.actT = 0;
            hero.actLen = ROLL_T;
            hero.stam -= 22;
            hero.stamWait = 36;
            hero.guard = 0;
            hero.yaw = hero.moving ? hero.moveYaw : hero.yaw;
            sound_fx(&sndRoll, 0x2800);
        } else if (pressed(PADRright)) {
            int i, near = -1;
            for (i = 0; i < nfount; i++)
                if (dist2d(fountains[i].pos.vx - hero.body.pos.vx, fountains[i].pos.vz - hero.body.pos.vz) < 170) near = i;
            if (near >= 0 && !bossFight && !foes_near(900)) {
                hero.act = A_REST;
                hero.actT = 0;
                hero.actLen = 76;
                hero.fountain = near;
                hero.guard = 0;
            } else if (hero.tonics > 0 && hero.hp < hero.hpMax) {
                hero.act = A_DRINK;
                hero.actT = 0;
                hero.actLen = 50;
                hero.guard = 0;
                sound_fx(&sndDrink, 0x2800);
            }
        } else if (pressed(PADR2) && hero.oil > 0 && hero.burn < BURN_T - 600) {
            hero.act = A_OIL;
            hero.actT = 0;
            hero.actLen = 50;
            hero.guard = 0;
        }
        if (hero.act == A_NONE) speed = hero.guard ? 3 : HERO_RUN;
        break;

    case A_L1: case A_L2: case A_L3: case A_HEAVY: case A_SPIN: case A_RIPOSTE:
        t = hero.actT;
        if (t == ad->wind) {
            sfx_at(a == A_HEAVY || a == A_SPIN ? &sndSwingHeavy : &sndSwing, &hero.body.pos, 0x3000, 2000);
            trailN = 0;
        }
        if (t >= ad->wind && t < ad->wind + ad->strike) {
            if (t < ad->wind + 5 || a == A_SPIN) hero_strike();
            speed = ad->lunge;
            if (a == A_SPIN) hero.yaw = (hero.yaw + 4096 / ad->strike) & 4095;
        }
        /* Eingabe fuer den naechsten Schlag merken (Kette: 1 -> 2 -> 3, Dreieck = Rundumschlag) */
        if (t > ad->wind) {
            if (pressed(PADRleft)) hero.buffered = PADRleft;
            if (pressed(PADRup)) hero.buffered = PADRup;
            if (pressed(PADRdown)) hero.buffered = PADRdown;
        }
        if (t >= ad->wind + ad->strike + 3 && hero.buffered && hero.stam > 0) {
            int b = hero.buffered, next = 0;
            if (b == PADRleft) next = a == A_L1 ? A_L2 : a == A_L2 ? A_L3 : A_L1;
            else if (b == PADRup) next = (a == A_L1 || a == A_L2 || a == A_L3) ? A_SPIN : A_HEAVY;
            if (b == PADRdown) {
                hero.act = A_ROLL;
                hero.actT = 0;
                hero.actLen = ROLL_T;
                hero.stam -= 22;
                hero.stamWait = 36;
                hero.yaw = hero.moving ? hero.moveYaw : hero.yaw;
                sound_fx(&sndRoll, 0x2800);
            } else if (next) attack_start(next);
            break;
        }
        if (t >= hero.actLen) hero.act = A_NONE;
        break;

    case A_ROLL:
        t = hero.actT;
        hero.iframes = t >= 2 && t < 15 ? 1 : 0;
        speed = t < 18 ? 13 : 4;
        if (t >= hero.actLen) hero.act = A_NONE;
        break;

    case A_DRINK:
        speed = 2;
        if (hero.actT == 30) {
            hero.tonics--;
            hero.hp = hero.hp + 45 > hero.hpMax ? hero.hpMax : hero.hp + 45;
        }
        if (hero.actT >= hero.actLen) hero.act = A_NONE;
        break;

    case A_OIL:
        speed = 2;
        if (hero.actT == 28) {
            hero.oil--;
            hero.burn = BURN_T;
            sound_fx(&sndIgnite, 0x3000);
            message("DIE KLINGE BRENNT", 0, 100);
        }
        if (hero.actT >= hero.actLen) hero.act = A_NONE;
        break;

    case A_HURT:
        speed = hero.actT < 8 ? 4 : 0;                      /* zurueckgestossen */
        if (hero.actT >= hero.actLen) hero.act = A_NONE;
        break;

    case A_DOWN:
        speed = hero.actT < 12 ? 9 : 0;
        hero.iframes = hero.actT < 46;
        if (hero.actT >= hero.actLen) hero.act = A_NONE;
        break;

    case A_REST:
        if (hero.actT == 30) {
            Spot *f = &fountains[hero.fountain];
            VECTOR p = f->pos;
            int i;
            hero.hp = hero.hpMax;
            if (hero.tonics < 3) hero.tonics = 3;
            p.vy -= 90;
            fx_fog(&p, 6, 50, 26);
            sound_fx(&sndFountain, 0x3000);
            /* lebende Kreaturen kehren an ihren Platz zurueck (besiegte bleiben fort) */
            for (i = 0; i < nfoes; i++) {
                Enemy *e = &foes[i];
                if (!enemy_alive(e) || e->state == E_PERCH) continue;
                enemy_reset(e);
            }
            save_store();
            message("DU HAST AM BRUNNEN GERASTET", cardMsg ? "AUF DER MEMORY CARD GESICHERT" : 0, 180);
        }
        if (hero.actT >= hero.actLen) hero.act = A_NONE;
        break;

    case A_DEAD:
        break;
    }

    /* drehen und bewegen */
    if (hero.act == A_NONE || (hero.act == A_ROLL && hero.actT < 3)) {
        if (hero.lock >= 0 && hero.act == A_NONE) {
            const Enemy *e = &foes[hero.lock];
            int want = r3d_atan2(e->body.pos.vx - hero.body.pos.vx, e->body.pos.vz - hero.body.pos.vz);
            int d = r3d_angle_diff(want, hero.yaw);
            hero.yaw = (hero.yaw + CLAMP(d, -180, 180)) & 4095;
        } else if (hero.moving) {
            int d = r3d_angle_diff(hero.moveYaw, hero.yaw);
            hero.yaw = (hero.yaw + CLAMP(d, -260, 260)) & 4095;
        }
    }
    if (speed) {
        int dir = hero.yaw;
        if (hero.act == A_NONE) {
            if (!hero.moving) speed = 0;
            dir = hero.moveYaw;
        } else if (hero.act == A_HURT || hero.act == A_DOWN) dir = (hero.lean + 2048) & 4095;
        if (speed) {
            level_move(&lvl, &hero.body, (isin(dir) * speed) >> 12, (icos(dir) * speed) >> 12);
            if (hero.act == A_NONE) hero.walk = (hero.walk + (hero.guard ? 70 : 150)) & 4095;
        }
    }

    /* Ausdauer: erholt sich, wenn eine Weile keine verbraucht wurde (beim Blocken langsamer) */
    if (hero.stamWait) hero.stamWait--;
    else if (hero.stam < STAM_MAX && (!hero.guard || (frame & 1))) hero.stam++;
    if (hero.stam < 0) hero.stam = 0;
}

/* Spitze und Mitte der Klinge in der Welt (nach skel_update) */
static void hero_blade(void)
{
    bone_point(&hero.skel, B_LARM_R, 21, -81, 172, &hero.body.pos, hero.yaw, &hero.tip);
    bone_point(&hero.skel, B_LARM_R, 21, -81, 112, &hero.body.pos, hero.yaw, &hero.mid);
    hero.tip.vy += hero.drop;
    hero.mid.vy += hero.drop;
}

/* je Schritt: Pose weiter annaehern */
static void hero_pose_step(void)
{
    SVECTOR tgt[NB];
    int rate;
    hero_target_pose(tgt, &rate);
    pose_ease(hero.skel.rot, tgt, NB, rate);
}

/* je Bild: Bone-Matrizen, Klinge, Spur, Flammen */
static void hero_animate(void)
{
    int a = hero.act;
    skel_update(&hero.skel);
    hero_blade();
    /* Spur: waehrend des Schlags (und kurz danach) die Stellen der Klinge sammeln */
    if (a >= A_L1 && a <= A_RIPOSTE && hero.actT >= attacks[a].wind && hero.actT < attacks[a].wind + attacks[a].strike + 3) {
        int i;
        for (i = TRAIL - 1; i > 0; i--) {
            trailTip[i] = trailTip[i - 1];
            trailMid[i] = trailMid[i - 1];
        }
        trailTip[0] = hero.tip;
        trailMid[0] = hero.mid;
        if (trailN < TRAIL) trailN++;
        trailFade = 16;
    } else if (trailFade > 0) {
        trailFade -= 3;
        if (trailFade <= 0) trailN = 0;
    }
    /* brennende Klinge */
    if (hero.burn && (frame & 3) == 0) {
        VECTOR p;
        Fx *f;
        p.vx = (hero.tip.vx * 3 + hero.mid.vx) >> 2;
        p.vy = (hero.tip.vy * 3 + hero.mid.vy) >> 2;
        p.vz = (hero.tip.vz * 3 + hero.mid.vz) >> 2;
        f = fx_add(FX_FLAME, &p, 12 + rnd(6), 18 + rnd(8));
        fx_color(f, 128, 80 + rnd(20), 30);
    }
}

/* ================================================================== Kamera */

static VECTOR camPos, camLook;
static int camInit;

static void camera_update(int snap)
{
    VECTOR look, want, hit;
    int dist = 380, height = 150, d;
    long hx, hz;
    look = hero.body.pos;
    look.vy -= 135;
    if (hero.lock >= 0) {
        const Enemy *e = &foes[hero.lock];
        int ty = r3d_atan2(e->body.pos.vx - hero.body.pos.vx, e->body.pos.vz - hero.body.pos.vz);
        d = r3d_angle_diff(ty, camYaw);
        camYaw = (camYaw + d / 6) & 4095;
        look.vx += (e->body.pos.vx - hero.body.pos.vx) / 4;
        look.vz += (e->body.pos.vz - hero.body.pos.vz) / 4;
        look.vy -= e->kind >= EK_MOORBRUT ? 30 : 0;
        if (e->kind >= EK_SCHLACHTER) { dist = 470; height = 200; }
    } else if (snap) {
        camYaw = hero.yaw;
    } else if (hero.moving && hero.act == A_NONE) {
        /* nachfuehren - aber nicht, wenn man auf die Kamera zulaeuft */
        d = r3d_angle_diff(hero.moveYaw, camYaw);
        if (ABS(d) < 1500) camYaw = (camYaw + d / 40) & 4095;
    }
    if (pressed(PADL2)) camYaw = hero.yaw;
    hx = (isin(camYaw) * dist) >> 12;
    hz = (icos(camYaw) * dist) >> 12;
    want.vx = look.vx - hx;
    want.vy = look.vy - height + 100;
    want.vz = look.vz - hz;
    /* nicht durch Waende: Strahl vom Blickpunkt zur Kamera */
    if (level_raycast(&lvl, &look, &want, &hit)) {
        want.vx = hit.vx + ((look.vx - hit.vx) >> 3);
        want.vy = hit.vy + ((look.vy - hit.vy) >> 3);
        want.vz = hit.vz + ((look.vz - hit.vz) >> 3);
        snap = 1;
    }
    if (snap || !camInit) {
        camPos = want;
        camInit = 1;
    } else {
        camPos.vx += (want.vx - camPos.vx) >> 2;
        camPos.vy += (want.vy - camPos.vy) >> 2;
        camPos.vz += (want.vz - camPos.vz) >> 2;
    }
    camLook = look;
}

static void camera_apply(void)
{
    VECTOR eye = camPos, at = camLook;
    if (shake) {
        eye.vx += rnd(shake * 2 + 1) - shake;
        eye.vy += rnd(shake * 2 + 1) - shake;
        at.vy += rnd(shake + 1) - shake / 2;
    }
    r3d_camera_lookat(&eye, &at);
}

/* ================================================================== Kreaturen */

static int seeNext;

static void enemy_face(Enemy *e, int want, int turn)
{
    int d = r3d_angle_diff(want, e->yaw);
    e->yaw = (e->yaw + CLAMP(d, -turn, turn)) & 4095;
}

static void enemy_move(Enemy *e, int dir, int speed)
{
    level_move(&lvl, &e->body, (isin(dir) * speed) >> 12, (icos(dir) * speed) >> 12);
    e->walk = (e->walk + speed * 16) & 4095;
}

/* Pose der Kreatur: Ziel aus der Tabelle, weich angenaehert; eingeschwungen wird nichts mehr
   gerechnet (spart Zeit fuer die Bone-Matrizen) */
static void enemy_pose(Enemy *e, int pose, int legs, int rate)
{
    SVECTOR tgt[MAXB];
    int n = e->kind == EK_HUND ? NB_HUND : e->kind == EK_WASSERSPEIER ? NB_SPEIER : NB;
    if (e->kind == EK_FLEDERMAUS) {
        int flap = isin(e->walk) * (e->state == E_STRIKE ? DEG(20) : DEG(50)) >> 12;
        e->skel.rot[F_WING_L].vz = flap;
        e->skel.rot[F_WING_R].vz = -flap;
        e->skel.rot[F_BODY].vx = e->state == E_STRIKE ? -DEG(30) : DEG(10);
        e->skelDirty = 1;
        return;
    }
    if (legs || pose != e->lastPose || e->kind == EK_WASSERSPEIER) {
        e->lastPose = pose;
        e->poseT = 0;
    } else if (e->poseT >= 40) return;
    else e->poseT++;
    e->skelDirty = 1;
    if (e->kind == EK_HUND) {
        pose_set(tgt, houndPoses[pose], NB_HUND);
        if (legs) {
            /* Galopp: Vorder- und Hinterbeine gegeneinander */
            int s = isin(e->walk), c = icos(e->walk);
            tgt[D_LEG_FL].vx += (s * DEG(38)) >> 12;
            tgt[D_LEG_FR].vx += (s * DEG(30)) >> 12;
            tgt[D_LEG_BL].vx -= (c * DEG(38)) >> 12;
            tgt[D_LEG_BR].vx -= (c * DEG(30)) >> 12;
            tgt[D_CHEST].vx += (c * DEG(6)) >> 12;
        }
        tgt[D_TAIL].vy = (isin(frame * 70 + e->ent * 300) * DEG(24)) >> 12;
    } else {
        pose_set(tgt, monPoses[pose], NB);
        if (legs) pose_legs(tgt, e->walk, e->kind == EK_GEBANNTER ? 10 : 14);
        if (e->kind == EK_WASSERSPEIER) {
            /* Fluegel: in der Luft schlagen, am Boden halb angelegt; der Schwanz pendelt */
            int fly = e->flyY > 40 || e->state == E_LAND || e->state == E_SWOOP;
            int flap = fly ? (isin(e->walk) * DEG(46)) >> 12 : DEG(8);
            tgt[B_WING_L].vx = 0;
            tgt[B_WING_L].vy = fly ? DEG(10) : DEG(36);
            tgt[B_WING_L].vz = flap - (fly ? 0 : DEG(10));
            tgt[B_WING_R].vx = 0;
            tgt[B_WING_R].vy = fly ? -DEG(10) : -DEG(36);
            tgt[B_WING_R].vz = -flap + (fly ? 0 : DEG(10));
            tgt[B_TAIL].vx = -DEG(20);
            tgt[B_TAIL].vy = (isin(frame * 40) * DEG(30)) >> 12;
            tgt[B_TAIL].vz = 0;
            if (fly) e->walk = (e->walk + 300) & 4095;
        }
    }
    pose_ease(e->skel.rot, tgt, n, rate);
}

/* Treffer der Kreatur auf Wendel pruefen (je Angriff hoechstens einmal) */
static int enemy_hit_check(Enemy *e, int reach, int arc, int dmg, int heavy)
{
    long dx = hero.body.pos.vx - e->body.pos.vx, dz = hero.body.pos.vz - e->body.pos.vz, d;
    if (e->hitDone || hero.act == A_DEAD) return 0;
    if (ABS(dx) > reach + 60 || ABS(dz) > reach + 60) return 0;
    d = dist2d(dx, dz);
    if (d > reach + HERO_R) return 0;
    if (ABS(hero.body.pos.vy - (e->body.pos.vy - e->flyY)) > 160) return 0;
    if (arc < 2048 && d > 40 && ABS(r3d_angle_diff(r3d_atan2(dx, dz), e->yaw)) > arc) return 0;
    e->hitDone = 1;
    return hero_hurt(dmg, &e->body.pos, heavy, e) + 1;
}

/* Druckwelle beim Aufschlag (Moorbrut, Schlachter, Wasserspeier) */
static void slam_fx(Enemy *e, int forward)
{
    VECTOR p = e->body.pos;
    Fx *f;
    p.vx += (isin(e->yaw) * forward) >> 12;
    p.vz += (icos(e->yaw) * forward) >> 12;
    f = fx_add(FX_RING, &p, 30, 22);
    fx_color(f, 90, 80, 70);
    p.vy -= 20;
    fx_add(FX_DUST, &p, 40, 30);
    sfx_at(&sndSlam, &p, 0x3800, 5000);
    if (dist2d(hero.body.pos.vx - p.vx, hero.body.pos.vz - p.vz) < 1200) shake = shake > 8 ? shake : 8;
}

static void enemy_wake(Enemy *e)
{
    int i;
    if (e->alert) return;
    e->alert = 1;
    switch (e->kind) {
    case EK_HUND:       sfx_at(&sndBark, &e->body.pos, 0x3000, 4000); break;
    case EK_FLEDERMAUS: sfx_at(&sndBat, &e->body.pos, 0x2400, 3000); break;
    case EK_GEBANNTE:   sfx_at(&sndShriek, &e->body.pos, 0x2800, 4000); break;
    case EK_MOORBRUT:   sfx_at(&sndRoar, &e->body.pos, 0x3000, 5000); break;
    default:            sfx_at(&sndGroan, &e->body.pos, 0x2800, 4000); break;
    }
    if (e->state == E_IDLE) e->state = e->kind == EK_FLEDERMAUS ? E_CIRCLE : E_CHASE;
    e->timer = 60 + rnd(60);
    /* Rudel: wer in der Naehe wartet, kommt mit */
    for (i = 0; i < nfoes; i++) {
        Enemy *o = &foes[i];
        if (o == e || o->alert || o->state != E_IDLE || o->kind >= EK_SCHLACHTER) continue;
        if (ABS(o->body.pos.vx - e->body.pos.vx) > 700 || ABS(o->body.pos.vz - e->body.pos.vz) > 700) continue;
        o->alert = 1;
        o->state = o->kind == EK_FLEDERMAUS ? E_CIRCLE : E_CHASE;
        o->timer = 80 + rnd(80);
    }
}

/* Sehen: reihum je Schritt eine Kreatur (Sichtweite, Blickwinkel, dann der teure Strahl).
   Derselbe Strahl sagt auch, ob die Kreatur fuer die Kamera hinter einer Wand steckt */
static void enemy_look(Enemy *e)
{
    long dx = hero.body.pos.vx - e->body.pos.vx, dz = hero.body.pos.vz - e->body.pos.vz, d;
    VECTOR a, b;
    if (e->state == E_GONE || e->kind >= EK_SCHLACHTER) return;
    if (ABS(dx) > 3000 || ABS(dz) > 3000) { e->hidden = 1; return; }
    d = dist2d(dx, dz);
    a = e->body.pos;
    a.vy -= e->flyY + kinds[e->kind].height - 20;
    b = hero.body.pos;
    b.vy -= 140;
    e->hidden = !level_line_of_sight(&lvl, &a, &b);
    if (e->alert || hero.act == A_DEAD || e->hidden) return;
    if (d > kinds[e->kind].sight) return;
    if (d > 420 && ABS(r3d_angle_diff(r3d_atan2(dx, dz), e->yaw)) > 1200) return;   /* hinter dem Ruecken */
    enemy_wake(e);
}

static void enemy_common_end(Enemy *e, int pose, int legs, int rate)
{
    if (e->knock) {
        enemy_move(e, e->knockYaw, e->knock);
        e->knock = e->knock > 1 ? e->knock - 1 : 0;
    }
    if (e->glint) e->glint--;
    enemy_pose(e, pose, legs, rate);
}

static void dying_step(Enemy *e, int pose)
{
    VECTOR c;
    e->timer++;
    if (e->kind == EK_FLEDERMAUS && e->flyY > 0) e->flyY = e->flyY > 12 ? e->flyY - 12 : 0;
    if (e->timer == 40) {
        enemy_center(e, &c);
        fx_fog(&c, e->kind >= EK_MOORBRUT ? 12 : 7, kinds[e->kind].radius + 20, e->kind >= EK_MOORBRUT ? 40 : 26);
        sfx_at(&sndFog, &c, 0x2800, 3000);
    }
    if (e->timer > 80) e->state = E_GONE;
    enemy_common_end(e, pose, 0, e->timer < 20 ? 900 : 400);
}

/* ---- Gebannte und Moorbrut ---- */
static void walker_step(Enemy *e, long d, int toHero)
{
    const KindDef *k = &kinds[e->kind];
    int pose = MP_IDLE, legs = 0, rate = 600, r;
    switch (e->state) {
    case E_IDLE:
        if ((frame + e->ent * 37) % 240 == 0) e->wantYaw = (e->homeYaw + rnd(700) - 350) & 4095;
        enemy_face(e, e->wantYaw, 8);
        break;
    case E_CHASE:
        enemy_face(e, toHero, e->kind == EK_MOORBRUT ? 30 : 46);
        if (d > k->reach - 30) {
            enemy_move(e, e->yaw, k->speed);
            legs = 1;
            pose = MP_WALK;
        }
        if (d < k->reach + 30 && ABS(r3d_angle_diff(toHero, e->yaw)) < 420 && hero.act != A_DEAD) {
            e->state = E_WIND;
            e->timer = k->wind + rnd(10);
            e->attack = e->kind == EK_GEBANNTE || (e->kind == EK_MOORBRUT && d < 120) ? 1 : rnd(3) == 0;
            e->combo = e->kind == EK_GEBANNTE ? 1 : 0;
            e->hitDone = 0;
            if (rnd(3) == 0) sfx_at(e->kind == EK_MOORBRUT ? &sndRoar : e->kind == EK_GEBANNTE ? &sndShriek : &sndGroan, &e->body.pos, 0x2000, 3000);
        }
        break;
    case E_WIND:
        enemy_face(e, toHero, 22);
        pose = e->attack ? MP_SWA : MP_RAISE;
        rate = 4096 / (k->wind / 2 + 1);
        if (e->timer == 10) e->glint = 12;
        if (--e->timer <= 0) {
            e->state = E_STRIKE;
            e->timer = k->strike;
            e->hitDone = 0;
            sfx_at(&sndSwingHeavy, &e->body.pos, 0x2400, 2500);
            if (e->kind == EK_MOORBRUT && !e->attack) slam_fx(e, 140);
        }
        break;
    case E_STRIKE:
        pose = e->attack ? MP_SWB : MP_SMASH;
        rate = 2000;
        if (e->timer > k->strike / 2) enemy_move(e, e->yaw, k->speed + 3);
        if (e->timer <= k->strike - 2) {
            if (e->kind == EK_MOORBRUT && !e->attack) r = enemy_hit_check(e, 250, 2048, k->dmg, 1);
            else r = enemy_hit_check(e, k->reach + 20, e->attack ? 1000 : 600, e->attack ? k->dmg * 3 / 4 : k->dmg, e->kind == EK_MOORBRUT);
            if (r == 3) { e->combo = 0; break; }        /* pariert: der Gegner taumelt schon */
        }
        if (--e->timer <= 0) {
            if (e->combo > 0) {
                e->combo--;
                e->attack = 1;
                e->state = E_WIND;
                e->timer = k->wind / 2;
            } else {
                e->state = E_RECOVER;
                e->timer = k->recover + rnd(16);
            }
        }
        break;
    case E_RECOVER:
        rate = 400;
        enemy_face(e, toHero, 12);
        if (--e->timer <= 0) e->state = E_CHASE;
        break;
    case E_HURT:
        pose = MP_HURT;
        rate = 1700;
        if (--e->timer <= 0) { e->state = E_CHASE; e->timer = 0; }
        break;
    case E_STAGGER:
        pose = MP_STAGGER;
        rate = 1000;
        if (--e->timer <= 0) { e->state = E_RECOVER; e->timer = 10; }
        break;
    case E_DYING:
        dying_step(e, MP_DIE);
        return;
    }
    enemy_common_end(e, pose, legs, rate);
}

/* ---- Hund: umkreist Wendel, duckt sich, springt ---- */
static void hound_step(Enemy *e, long d, int toHero)
{
    const KindDef *k = &kinds[e->kind];
    int pose = DP_IDLE, legs = 0, rate = 800, dir;
    switch (e->state) {
    case E_IDLE:
        break;
    case E_CHASE:
        enemy_face(e, toHero, 90);
        enemy_move(e, e->yaw, k->speed);
        legs = 1;
        pose = DP_RUN;
        if (d < 480) { e->state = E_CIRCLE; e->timer = 40 + rnd(70); e->circle = rnd(2) ? 1 : -1; }
        break;
    case E_CIRCLE:
        dir = toHero + e->circle * 1024;
        if (d > 440) dir = toHero + e->circle * 600;
        else if (d < 300) dir = toHero + e->circle * 1500;
        enemy_face(e, dir & 4095, 120);
        enemy_move(e, e->yaw, 7);
        if (e->body.hitWall) e->circle = -e->circle;
        legs = 1;
        pose = DP_RUN;
        if (d > 700) e->state = E_CHASE;
        if (--e->timer <= 0 && hero.act != A_DEAD) {
            e->state = E_WIND;
            e->timer = k->wind;
            sfx_at(&sndBark, &e->body.pos, 0x2800, 3000);
        }
        break;
    case E_WIND:
        enemy_face(e, toHero, 160);
        pose = DP_CROUCH;
        rate = 1400;
        if (e->timer == 8) e->glint = 10;
        if (--e->timer <= 0) {
            e->state = E_STRIKE;
            e->timer = k->strike;
            e->hitDone = 0;
            e->knockYaw = toHero;
        }
        break;
    case E_STRIKE:
        pose = DP_LEAP;
        rate = 1800;
        if (e->timer > 3) enemy_move(e, e->knockYaw, 17);
        e->flyY = (isin(((k->strike - e->timer) << 11) / k->strike) * 60) >> 12;
        if (enemy_hit_check(e, 70, 1400, k->dmg, 0) == 3) e->flyY = 0;
        if (--e->timer <= 0) { e->state = E_RECOVER; e->timer = k->recover; e->flyY = 0; }
        break;
    case E_RECOVER:
        pose = e->timer > k->recover - 10 ? DP_BITE : DP_IDLE;
        if (--e->timer <= 0) { e->state = E_CIRCLE; e->timer = 50 + rnd(80); }
        break;
    case E_HURT:
        pose = DP_HURT;
        rate = 1700;
        e->flyY = 0;
        if (--e->timer <= 0) { e->state = E_CIRCLE; e->timer = 30 + rnd(40); }
        break;
    case E_STAGGER:
        pose = DP_HURT;
        if (--e->timer <= 0) { e->state = E_CIRCLE; e->timer = 30; }
        break;
    case E_DYING:
        dying_step(e, DP_DIE);
        return;
    }
    enemy_common_end(e, pose, legs, rate);
}

/* ---- Fledermaus: kreist ueber Wendel und stoesst herab ---- */
static void bat_step(Enemy *e, long d, int toHero)
{
    const KindDef *k = &kinds[e->kind];
    int want = 240, dir;
    e->walk = (e->walk + (e->state == E_STRIKE ? 260 : 420)) & 4095;
    switch (e->state) {
    case E_IDLE:
        want = 260;
        break;
    case E_CHASE:
    case E_CIRCLE:
        dir = toHero + e->circle * 1024;
        if (d > 360) dir = toHero + e->circle * 500;
        else if (d < 220) dir = toHero + e->circle * 1600;
        enemy_face(e, dir & 4095, 140);
        enemy_move(e, e->yaw, k->speed);
        if (e->body.hitWall) e->circle = -e->circle;
        if (!e->circle) e->circle = 1;
        if (--e->timer <= 0 && hero.act != A_DEAD && d < 600) {
            e->state = E_WIND;
            e->timer = k->wind;
            sfx_at(&sndBat, &e->body.pos, 0x2800, 3000);
        }
        break;
    case E_WIND:
        enemy_face(e, toHero, 200);
        if (e->timer == 6) e->glint = 8;
        if (--e->timer <= 0) { e->state = E_STRIKE; e->timer = k->strike; e->hitDone = 0; }
        break;
    case E_STRIKE:
        want = 115;
        enemy_face(e, toHero, 60);
        enemy_move(e, e->yaw, 12);
        enemy_hit_check(e, 46, 2048, k->dmg, 0);
        if (--e->timer <= 0 || e->hitDone) { e->state = E_RECOVER; e->timer = k->recover; }
        break;
    case E_RECOVER:
        want = 280;
        enemy_move(e, (toHero + 2048 + e->circle * 400) & 4095, 8);
        if (--e->timer <= 0) { e->state = E_CIRCLE; e->timer = 70 + rnd(90); }
        break;
    case E_HURT:
    case E_STAGGER:
        want = 200;
        if (--e->timer <= 0) { e->state = E_RECOVER; e->timer = 30; }
        break;
    case E_DYING:
        dying_step(e, 0);
        return;
    }
    e->flyY += (want - e->flyY) / 10;
    enemy_common_end(e, 0, 0, 0);
}

/* ---- Endgegner ---- */
static void boss_attack(Enemy *e, long d)
{
    const KindDef *k = &kinds[e->kind];
    e->hitDone = 0;
    e->combo = 0;
    if (e->kind == EK_SCHLACHTER && d > 480 && d < 1300 && rnd(3) == 0) e->attack = 2;   /* Ansturm */
    else if (e->kind == EK_WASSERSPEIER && d < 260 && rnd(3) == 0) e->attack = 4;     /* Schwanz rundum */
    else if (rnd(2)) { e->attack = 1; e->combo = 1; }                               /* zwei Hiebe quer */
    else e->attack = 0;                                                             /* von oben */
    e->state = E_WIND;
    e->timer = k->wind + (e->attack == 2 ? 6 : 0);
    if (e->phase) e->timer = e->timer * 3 / 4;
}

static void boss_step(Enemy *e, long d, int toHero)
{
    const KindDef *k = &kinds[e->kind];
    int pose = MP_IDLE, legs = 0, rate = 600, r;
    long t;
    switch (e->state) {
    case E_IDLE:
        pose = MP_IDLE;
        break;
    case E_PERCH:                                   /* Wasserspeier auf dem Dom: wartet */
        pose = MP_PERCH;
        enemy_face(e, toHero, 10);
        break;
    case E_LAND:                                    /* vom Dach herab auf den Platz */
        pose = MP_FLY;
        e->timer++;
        t = e->timer;
        e->body.pos.vx = e->tx + (((e->homeX - e->tx) * t) / 60);
        e->body.pos.vz = e->tz + (((e->homeZ - e->tz) * t) / 60);
        e->flyY = (short)(((60 - t) * 900) / 60 + ((isin((int)(t * 2048 / 60)) * 200) >> 12));
        enemy_face(e, toHero, 60);
        if (t >= 60) {
            e->flyY = 0;
            level_place(&lvl, &e->body);
            slam_fx(e, 0);
            e->state = E_ROAR;
            e->timer = 56;
            sfx_at(&sndScreech, &e->body.pos, 0x3fff, 6000);
        }
        break;
    case E_ROAR:
        pose = MP_ROAR;
        rate = 900;
        enemy_face(e, toHero, 30);
        if (e->timer == 50) shake = 10;
        if (--e->timer <= 0) { e->state = E_CHASE; e->timer = 200 + rnd(200); }
        break;
    case E_CHASE:
        enemy_face(e, toHero, 40);
        if (d > k->reach - 30) {
            enemy_move(e, e->yaw, k->speed + e->phase);
            legs = 1;
            pose = MP_WALK;
        }
        if (e->phase && e->kind == EK_WASSERSPEIER && --e->timer <= 0 && d > 300) {
            e->state = E_FLY;
            e->timer = 0;
            sfx_at(&sndScreech, &e->body.pos, 0x3000, 6000);
            break;
        }
        if ((d < k->reach + 30 && ABS(r3d_angle_diff(toHero, e->yaw)) < 500) ||
            (e->kind == EK_SCHLACHTER && d > 480 && d < 1300 && rnd(160) == 0)) {
            if (hero.act != A_DEAD) boss_attack(e, d);
        }
        break;
    case E_WIND:
        enemy_face(e, toHero, e->attack == 2 ? 60 : 20);
        pose = e->attack == 2 ? MP_CHARGE : e->attack == 4 ? MP_SWA : e->attack == 3 ? MP_SWB : e->attack ? MP_SWA : MP_RAISE;
        rate = 4096 / (k->wind / 2 + 1);
        if (e->timer == 12) e->glint = 14;
        if (--e->timer <= 0) {
            e->state = E_STRIKE;
            e->timer = e->attack == 2 ? 70 : e->attack == 4 ? 22 : k->strike;
            e->hitDone = 0;
            e->knockYaw = toHero;
            sfx_at(&sndSwingHeavy, &e->body.pos, 0x3000, 3000);
            if (e->attack == 0) slam_fx(e, 170);
            if (e->attack == 2) sfx_at(e->kind == EK_SCHLACHTER ? &sndBoss : &sndScreech, &e->body.pos, 0x3000, 5000);
        }
        break;
    case E_STRIKE:
        switch (e->attack) {
        case 2:                                     /* Ansturm: geradeaus, bis eine Wand kommt */
            pose = MP_CHARGE;
            legs = 1;
            enemy_face(e, toHero, 6);
            enemy_move(e, e->yaw, 15);
            r = enemy_hit_check(e, 70, 1100, 26, 1);
            if (e->body.hitWall && e->timer < 64) {
                slam_fx(e, 60);
                e->state = E_STAGGER;               /* gegen die Wand gerannt: Gelegenheit! */
                e->timer = 70;
                break;
            }
            if (--e->timer <= 0 || r) { e->state = E_RECOVER; e->timer = 50; }
            break;
        case 4:                                     /* Schwanz: einmal um sich selbst */
            pose = MP_SWB;
            rate = 1600;
            e->yaw = (e->yaw + 4096 / 22) & 4095;
            enemy_hit_check(e, 270, 2048, 20, 0);
            if (--e->timer <= 0) { e->state = E_RECOVER; e->timer = 40; }
            break;
        default:
            pose = e->attack == 3 ? MP_SWA : e->attack ? MP_SWB : MP_SMASH;
            rate = 2000;
            if (e->timer > k->strike / 2) enemy_move(e, e->yaw, k->speed + 4);
            if (e->timer <= k->strike - 2) {
                r = e->attack ? enemy_hit_check(e, k->reach + 30, 1000, k->dmg * 3 / 4, 0)
                              : enemy_hit_check(e, k->reach + 40, 520, k->dmg + 6, 1);
                if (r == 3) { e->combo = 0; break; }
            }
            if (--e->timer <= 0) {
                if (e->combo > 0) {
                    e->combo--;
                    e->attack = e->attack == 1 ? 3 : 1;
                    e->state = E_WIND;
                    e->timer = k->wind / 2;
                    e->hitDone = 0;
                } else { e->state = E_RECOVER; e->timer = k->recover + rnd(20); }
            }
            break;
        }
        break;
    case E_FLY:                                     /* Wasserspeier steigt auf und folgt Wendel */
        pose = MP_FLY;
        e->timer++;
        if (e->flyY < 520) e->flyY += 13;
        enemy_face(e, toHero, 60);
        if (d > 80) enemy_move(e, toHero, 6);
        if (e->timer > 100) {
            e->state = E_SWOOP;
            e->timer = 0;
            e->tx = hero.body.pos.vx;
            e->tz = hero.body.pos.vz;
            e->homeX = e->body.pos.vx;
            e->homeZ = e->body.pos.vz;
            e->glint = 14;
            sfx_at(&sndScreech, &e->body.pos, 0x3fff, 6000);
        }
        break;
    case E_SWOOP:                                   /* Sturzflug auf die gemerkte Stelle */
        pose = MP_SMASH;
        rate = 1200;
        e->timer++;
        t = e->timer;
        {
            long nx = e->homeX + (((e->tx - e->homeX) * t) / 26);
            long nz = e->homeZ + (((e->tz - e->homeZ) * t) / 26);
            level_move(&lvl, &e->body, nx - e->body.pos.vx, nz - e->body.pos.vz);
        }
        e->flyY = (short)((520 * (26 - t)) / 26);
        if (t >= 26) {
            e->flyY = 0;
            slam_fx(e, 0);
            e->hitDone = 0;
            enemy_hit_check(e, 280, 2048, 34, 1);
            e->state = E_RECOVER;
            e->timer = 70;
            e->homeX = e->body.pos.vx;
            e->homeZ = e->body.pos.vz;
        }
        break;
    case E_RECOVER:
        rate = 400;
        enemy_face(e, toHero, 14);
        if (--e->timer <= 0) { e->state = E_CHASE; e->timer = 240 + rnd(200); }
        break;
    case E_HURT:
        pose = MP_HURT;
        rate = 1600;
        if (--e->timer <= 0) { e->state = E_CHASE; e->timer = 200; }
        break;
    case E_STAGGER:
        pose = MP_STAGGER;
        rate = 1000;
        if (--e->timer <= 0) { e->state = E_RECOVER; e->timer = 12; }
        break;
    case E_DYING:
        dying_step(e, MP_DIE);
        return;
    }
    /* zweite Haelfte: einmal bruellen, danach schneller */
    if (!e->phase && e->hp < kinds[e->kind].hp / 2 && (e->state == E_CHASE || e->state == E_RECOVER)) {
        e->phase = 1;
        e->state = E_ROAR;
        e->timer = 56;
        sfx_at(e->kind == EK_SCHLACHTER ? &sndBoss : &sndScreech, &e->body.pos, 0x3fff, 6000);
        message(e->kind == EK_SCHLACHTER ? "DER SCHLACHTER RAST VOR WUT" : "DER WASSERSPEIER ERHEBT SICH", 0, 120);
    }
    enemy_common_end(e, pose, legs, rate);
}

static void enemies_update(void)
{
    int i, j;
    if (nfoes) {
        for (i = 0; i < 2; i++) {
            enemy_look(&foes[seeNext]);
            seeNext = (seeNext + 1) % nfoes;
        }
    }
    for (i = 0; i < nfoes; i++) {
        Enemy *e = &foes[i];
        long dx = hero.body.pos.vx - e->body.pos.vx, dz = hero.body.pos.vz - e->body.pos.vz, d;
        int toHero;
        if (e->state == E_GONE) continue;
        /* weit weg und ruhig: schlafen */
        if (!e->alert && e->state == E_IDLE && (ABS(dx) > 2600 || ABS(dz) > 2600)) continue;
        d = dist2d(dx, dz);
        toHero = r3d_atan2(dx, dz);
        if (e->alert && d > 3200 && e->kind < EK_SCHLACHTER) continue;
        switch (e->kind) {
        case EK_HUND:         hound_step(e, d, toHero); break;
        case EK_FLEDERMAUS:   bat_step(e, d, toHero); break;
        case EK_SCHLACHTER:
        case EK_WASSERSPEIER: boss_step(e, d, toHero); break;
        default:              walker_step(e, d, toHero); break;
        }
        if (!enemy_alive(e) || e->state == E_PERCH || e->state == E_LAND) continue;
        /* nicht ineinander laufen: Wendel und die anderen wegschieben */
        if (e->kind != EK_FLEDERMAUS && hero.act != A_DEAD && ABS(dx) < 160 && ABS(dz) < 160 && e->flyY < 100) {
            int rr = kinds[e->kind].radius + HERO_R;
            if (d < rr && d > 0) {
                level_move(&lvl, &hero.body, (dx * (rr - d)) / d * 2 / 3, (dz * (rr - d)) / d * 2 / 3);
                level_move(&lvl, &e->body, -(dx * (rr - d)) / d / 3, -(dz * (rr - d)) / d / 3);
            }
        }
        if (!e->alert || e->kind == EK_FLEDERMAUS) continue;
        for (j = i + 1; j < nfoes; j++) {
            Enemy *o = &foes[j];
            long ox = o->body.pos.vx - e->body.pos.vx, oz = o->body.pos.vz - e->body.pos.vz, od;
            int rr;
            if (!enemy_alive(o) || o->kind == EK_FLEDERMAUS || o->state == E_PERCH) continue;
            rr = kinds[e->kind].radius + kinds[o->kind].radius;
            if (ABS(ox) >= rr || ABS(oz) >= rr) continue;
            od = dist2d(ox, oz);
            if (od >= rr || od == 0) continue;
            level_move(&lvl, &o->body, (ox * (rr - od)) / od / 2, (oz * (rr - od)) / od / 2);
            level_move(&lvl, &e->body, -(ox * (rr - od)) / od / 2, -(oz * (rr - od)) / od / 2);
        }
    }
}

/* ================================================================== Gebiete */

static u_long *areaData(int a)
{
    if (a == 0) return (u_long *)ASSET_HAFEN;
    if (a == 1) return (u_long *)ASSET_ALTSTADT;
    return (u_long *)ASSET_DOMBERG;
}

static const SkelBone *kind_bones(int k, int *n)
{
    *n = NB;
    switch (k) {
    case EK_HUND:         *n = NB_HUND; return hundBones;
    case EK_FLEDERMAUS:   *n = NB_BAT; return batBones;
    case EK_MOORBRUT:     return moorbrutBones;
    case EK_SCHLACHTER:   return schlachterBones;
    case EK_WASSERSPEIER: *n = NB_SPEIER; return speierBones;
    default:              return gebannterBones;
    }
}

static void enemy_reset(Enemy *e)
{
    const LvEnt *en = &cur->ents[e->src];
    const KindDef *k = &kinds[e->kind];
    int n, i;
    const SkelBone *b = kind_bones(e->kind, &n);
    e->body.pos.vx = en->x;
    e->body.pos.vy = en->y;
    e->body.pos.vz = en->z;
    e->body.radius = k->radius;
    e->body.height = k->height;
    e->body.step = 46;
    e->body.vy = 0;
    level_place(&lvl, &e->body);
    e->homeX = en->x;
    e->homeY = en->y;
    e->homeZ = en->z;
    e->yaw = e->wantYaw = e->homeYaw = en->ang;
    e->state = E_IDLE;
    e->timer = rnd(100);
    e->hp = k->hp;
    e->alert = e->glint = e->fade = e->knock = e->phase = e->combo = e->hidden = e->drop = 0;
    e->hitBy = -1;
    e->hitDone = 0;
    e->flyY = e->kind == EK_FLEDERMAUS ? 260 : 0;
    e->circle = rnd(2) ? 1 : -1;
    e->walk = rnd(4096);
    skel_init(&e->skel, &meshMon[e->kind], b, n);
    for (i = 0; i < n; i++) e->skel.rot[i].vx = e->skel.rot[i].vy = e->skel.rot[i].vz = 0;
    e->lastPose = -1;
    e->poseT = 0;
    e->skelDirty = 1;
    if (e->kind == EK_WASSERSPEIER) {
        /* sitzt oben am Dom ueber dem Portal */
        e->state = E_PERCH;
        e->tx = en->x;
        e->tz = en->z + 560;
        e->body.pos.vz = e->tz;
        e->flyY = 900;
        e->yaw = 2048;
    }
    enemy_pose(e, e->kind == EK_HUND ? DP_IDLE : e->kind == EK_WASSERSPEIER ? MP_PERCH : MP_IDLE, 0, 4096);
}

/* Wendel an den Start des Gebiets oder vor einen Brunnen stellen */
static void hero_place(int fount)
{
    if (fount >= 0 && fount < nfount) {
        hero.body.pos = fountains[fount].pos;
        hero.body.pos.vz += 150;
        hero.yaw = 2048;
    } else {
        hero.body.pos.vx = cur->sx;
        hero.body.pos.vy = cur->sy;
        hero.body.pos.vz = cur->sz;
        hero.yaw = cur->sang;
    }
    hero.body.pos.vy -= 40;
    hero.body.vy = 0;
    level_place(&lvl, &hero.body);
    hero.moveYaw = hero.yaw;
    camYaw = hero.yaw;
    camInit = 0;
    hero.act = A_NONE;
    hero.actT = 0;
    hero.guard = hero.iframes = hero.blockT = 0;
    hero.lock = -1;
    hero.drop = 0;
    hero.stam = STAM_MAX;
    hero.stamWait = 0;
    trailN = 0;
    pose_set(hero.skel.rot, heroPoses[HP_IDLE], NB);
}

static void area_start(int a, int fount)
{
    int i;
    area = a;
    cur = &levelInfo[a];
    level_load(&lvl, areaData(a), &stadtTex);
    nfoes = nitems = nprops = nfount = 0;
    boss = -1;
    gateProp = -1;
    bossFight = 0;
    for (i = 0; i < cur->nents; i++) {
        const LvEnt *en = &cur->ents[i];
        VECTOR p;
        p.vx = en->x;
        p.vy = en->y;
        p.vz = en->z;
        switch (en->type) {
        case LE_ENEMY: {
            Enemy *e = &foes[nfoes];
            e->kind = en->kind;
            e->src = i;
            e->ent = nfoes;
            enemy_reset(e);
            if (save.kills[a] & (1UL << nfoes)) e->state = E_GONE;
            if (e->kind == EK_SCHLACHTER || e->kind == EK_WASSERSPEIER) boss = nfoes;
            nfoes++;
            break;
        }
        case LE_ITEM: {
            Item *it = &items[nitems];
            it->pos = p;
            it->kind = en->kind;
            it->ent = nitems;
            it->sector = level_sector_at(&lvl, &p);
            it->taken = (save.items[a] >> nitems) & 1;
            nitems++;
            break;
        }
        case LE_PROP: {
            Prop *pr = &props[nprops];
            pr->pos = p;
            pr->kind = en->kind;
            pr->ang = en->ang;
            pr->broken = 0;
            pr->sector = level_sector_at(&lvl, &p);
            if (pr->kind == PR_TOR) gateProp = nprops;
            nprops++;
            break;
        }
        case LE_FOUNTAIN:
            fountains[nfount].pos = p;
            fountains[nfount].sector = level_sector_at(&lvl, &p);
            nfount++;
            break;
        }
    }
    nlamps = cur->nlamps;
    for (i = 0; i < nlamps; i++) {
        lamps[i].pos.vx = cur->lamps[i].x;
        lamps[i].pos.vy = cur->lamps[i].y;
        lamps[i].pos.vz = cur->lamps[i].z;
        lamps[i].sector = level_sector_at(&lvl, &lamps[i].pos);
    }
    nglows = cur->nglows;
    for (i = 0; i < nglows; i++) {
        glows[i].pos.vx = cur->glows[i].x;
        glows[i].pos.vy = cur->glows[i].y;
        glows[i].pos.vz = cur->glows[i].z;
        glows[i].sector = level_sector_at(&lvl, &glows[i].pos);
    }
    bossDone = boss < 0 || foes[boss].state == E_GONE;
    gateOpen = a == 1 || (a == 0 && bossDone);
    gateLift = gateOpen ? 200 : 0;
    hero.fountain = fount;
    hero_place(fount);
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    hitstop = shake = 0;
    message(areaName[a], areaSub[a], 260);
    r3d_set_fog(FOG_NEAR, FOG_FAR, FOG_R, FOG_G, FOG_B);
    music_play(&trackNight, 1);
}

/* ================================================================== Spielstand */

static void save_store(void)
{
    save.version = 1;
    save.level = area;
    save.fountain = hero.fountain < 0 ? 255 : hero.fountain;
    save.tonics = hero.tonics;
    save.oil = hero.oil;
    save.tokens = hero.tokens;
    save.time = playTime;
    cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK;
    if (cardMsg) haveSave = 1;
}

static void hero_new(void)
{
    hero.hpMax = 100;
    hero.hp = 100;
    hero.tonics = 3;
    hero.oil = 1;
    hero.burn = 0;
    hero.tokens = 0;
    hero.swingId = 0;
    skel_init(&hero.skel, &meshWendel, wendelBones, NB);
    hero.body.radius = HERO_R;
    hero.body.height = HERO_H;
    hero.body.step = 46;
}

static void game_new(void)
{
    int i;
    u_char *p = (u_char *)&save;
    for (i = 0; i < (int)sizeof save; i++) p[i] = 0;
    save.version = 1;
    playTime = 0;
    hero_new();
    area_start(0, -1);
}

static void game_continue(void)
{
    hero_new();
    hero.tonics = save.tonics;
    hero.oil = save.oil;
    hero.tokens = save.tokens;
    playTime = save.time;
    area_start(save.level < 3 ? save.level : 0, save.fountain == 255 ? -1 : save.fountain);
}

static void respawn(void)
{
    int i;
    for (i = 0; i < nfoes; i++) {
        Enemy *e = &foes[i];
        if (e->state == E_DYING) e->state = E_GONE;
        if (e->state != E_GONE) enemy_reset(e);
    }
    bossFight = 0;
    hero.hp = hero.hpMax;
    if (hero.tonics < 3) hero.tonics = 3;
    hero.burn = 0;
    hero_place(hero.fountain);
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    music_play(&trackNight, 1);
    state = S_PLAY;
}

/* ================================================================== Welt: Schritt */

static void items_update(void)
{
    int i;
    for (i = 0; i < nitems; i++) {
        Item *it = &items[i];
        long dx = it->pos.vx - hero.body.pos.vx, dz = it->pos.vz - hero.body.pos.vz;
        if (it->taken || ABS(dx) > 90 || ABS(dz) > 90 || ABS(it->pos.vy - hero.body.pos.vy) > 120) continue;
        if (dist2d(dx, dz) > 80) continue;
        switch (it->kind) {
        case IT_TINKTUR:
            if (hero.tonics >= 5) {
                if (hero.hp >= hero.hpMax) continue;
                hero.hp = hero.hp + 30 > hero.hpMax ? hero.hpMax : hero.hp + 30;
                message("TINKTUR GETRUNKEN", "(DU TRAEGST SCHON FUENF)", 120);
            } else {
                hero.tonics++;
                message("HEILTINKTUR", "KREIS = TRINKEN", 120);
            }
            break;
        case IT_OEL:
            if (hero.oil >= 3) continue;
            hero.oil++;
            message("LAMPENOEL", "R2 = KLINGE ENTZUENDEN", 120);
            break;
        default:
            hero.tokens++;
            message("PILGERZEICHEN", hero.tokens >= LV_TOKENS ? "ALLE GEFUNDEN!" : 0, 120);
            break;
        }
        it->taken = 1;
        save.items[area] |= 1UL << it->ent;
        sound_fx(&sndPickup, 0x2c00);
    }
}

/* Wendel aus Kulissen, Laternen und Brunnen schieben */
static void push_from(const VECTOR *c, int r)
{
    long dx = hero.body.pos.vx - c->vx, dz = hero.body.pos.vz - c->vz, d;
    int rr = r + HERO_R;
    if (ABS(dx) >= rr || ABS(dz) >= rr) return;
    d = dist2d(dx, dz);
    if (d >= rr) return;
    if (d == 0) { dx = 1; d = 1; }
    level_move(&lvl, &hero.body, (dx * (rr - d)) / d, (dz * (rr - d)) / d);
}

static void obstacles_update(void)
{
    static const short propR[PR_COUNT] = { 30, 40, 28, 18, 0, 0 };
    int i;
    for (i = 0; i < nprops; i++)
        if (!props[i].broken && propR[props[i].kind]) push_from(&props[i].pos, propR[props[i].kind]);
    for (i = 0; i < nlamps; i++) push_from(&lamps[i].pos, 12);
    for (i = 0; i < nfount; i++) push_from(&fountains[i].pos, 98);
}

static void boss_update(void)
{
    Enemy *e;
    long dx, dz, d;
    if (boss < 0) return;
    e = &foes[boss];
    dx = hero.body.pos.vx - cur->ax;
    dz = hero.body.pos.vz - cur->az;
    d = dist2d(dx, dz);
    if (!bossDone && !bossFight && hero.act != A_DEAD && enemy_alive(e) && d < cur->ar - 140) {
        bossFight = 1;
        bossBar = 0;
        e->alert = 1;
        if (e->kind == EK_WASSERSPEIER) { e->state = E_LAND; e->timer = 0; }
        else {
            e->state = E_ROAR;
            e->timer = 56;
            sfx_at(&sndBoss, &e->body.pos, 0x3fff, 6000);
        }
        music_play(&trackBoss, 1);
    }
    if (bossFight) {
        /* Kampfplatz: eine Nebelwand haelt Wendel im Kreis */
        int r = cur->ar - 40;
        if (d > r && d > 0) level_move(&lvl, &hero.body, -(dx * (d - r)) / d, -(dz * (d - r)) / d);
        if (bossBar < 4096) bossBar += 40;
        if ((frame & 7) == 0) {
            VECTOR p;
            int a = rnd(4096);
            p.vx = cur->ax + ((isin(a) * cur->ar) >> 12);
            p.vz = cur->az + ((icos(a) * cur->ar) >> 12);
            p.vy = hero.body.pos.vy - 40;
            if (dist2d(p.vx - hero.body.pos.vx, p.vz - hero.body.pos.vz) < 1400) fx_fog(&p, 1, 30, 60);
        }
    }
}

/* Ausgang: Stadttor (Hafen, Altstadt) oder das Portal des Doms */
static void exit_update(void)
{
    long x = hero.body.pos.vx, z = hero.body.pos.vz;
    int open = gateOpen || (area == 2 && bossDone);
    if (x < cur->ex0 - 20 || x > cur->ex1 + 20) return;
    if (!open) {
        if (z > cur->ez0 - HERO_R) {
            hero.body.pos.vz = cur->ez0 - HERO_R;
            if (!msgTime) message(area == 2 ? "DAS PORTAL IST VERSCHLOSSEN" : "DAS TOR IST VERSCHLOSSEN", 0, 90);
        }
        return;
    }
    if (z < cur->ez0 + 70 || x < cur->ex0 || x > cur->ex1 || hero.act == A_DEAD) return;
    if (area < 2) {
        save.tonics = hero.tonics;
        area_start(area + 1, -1);
        save_store();
    } else {
        save.finished = 1;
        save_store();
        state = S_END;
        stateTime = 0;
        music_stop();
    }
}

static void play_step(void)
{
    playTime++;
    if (msgTime) msgTime--;
    if (shake) shake--;
    fx_update();
    if (hitstop) {                                     /* Trefferstopp: alles haelt kurz an */
        hitstop--;
        return;
    }
    hero_update();
    hero_pose_step();
    enemies_update();
    obstacles_update();
    items_update();
    boss_update();
    exit_update();
    if (gateOpen && gateLift < 200) gateLift += 3;
    camera_update(0);
    if (hero.act == A_DEAD && hero.actT > 80 && state == S_PLAY) {
        state = S_DEAD;
        stateTime = 0;
    }
}

/* ================================================================== Zeichnen: Welt */

static int seen(int sector)
{
    return sector < 0 || level_sector_visible(&lvl, hero.body.sector, sector);
}

static int near_cam(const VECTOR *p, int range)
{
    long dx = p->vx - camPos.vx, dz = p->vz - camPos.vz;
    if (ABS(dx) >= range || ABS(dz) >= range) return 0;
    return dx * dx + dz * dz < (long)range * range;
}

static void draw_figure_shadow(const VECTOR *p, int r)
{
    VECTOR s = *p;
    r3d_shadow(&s, r, 90);
}

static void draw_enemies(void)
{
    int i;
    for (i = 0; i < nfoes; i++) {
        Enemy *e = &foes[i];
        VECTOR pos, c;
        SVECTOR rot;
        MATRIX w;
        if (e->state == E_GONE) continue;
        if (e->state != E_PERCH && e->state != E_LAND && !seen(e->body.sector)) continue;
        if (!near_cam(&e->body.pos, FOG_FAR + 100)) continue;
        /* hinter einem Haus (die Kreatur sieht Wendel nicht, enemy_look): nicht zeichnen */
        if (e->hidden && e->state != E_PERCH && e->state != E_LAND && !near_cam(&e->body.pos, 700)) continue;
        pos = e->body.pos;
        pos.vy += e->drop - e->flyY;
        if (e->state == E_DYING && e->timer > 40) pos.vy += (e->timer - 40) * 3;     /* versinkt im Nebel */
        c = pos;
        c.vy -= kinds[e->kind].height / 2;
        if (!r3d_sphere_visible(&c, kinds[e->kind].height)) continue;
        rot.vx = rot.vz = 0;
        rot.vy = e->yaw;
        if (e->kind == EK_HUND && e->state == E_DYING) rot.vz = DEG(e->timer < 16 ? e->timer * 5 : 80);
        /* weiter weg genuegt die neue Pose in jedem zweiten Bild (spart die Bone-Matrizen) */
        if (e->skelDirty && (((frame + i) & 1) == 0 || near_cam(&pos, 1400))) {
            skel_update(&e->skel);
            e->skelDirty = 0;
        }
        r3d_object_matrix(&w, &pos, &rot);
        r3d_draw_mesh_bones(&meshMon[e->kind], e->skel.mat, &w);
        if ((e->kind != EK_FLEDERMAUS || e->flyY < 300) && near_cam(&pos, 1800)) {
            VECTOR s = e->body.pos;
            draw_figure_shadow(&s, kinds[e->kind].radius + 10 + (e->flyY > 100 ? 20 : 0));
        }
        if (e->glint) {                                 /* Ausholen: Augen blitzen auf */
            VECTOR g = pos;
            g.vy -= kinds[e->kind].height - (e->kind == EK_HUND ? 10 : 24);
            g.vx += isin(e->yaw) * 14 >> 12;
            g.vz += icos(e->yaw) * 14 >> 12;
            fx_quad(&g, 16 + e->glint * 2, 64, 0, 128, 60, 30, 1, -40);
        }
    }
}

static void draw_hero(void)
{
    VECTOR pos = hero.body.pos, lan;
    SVECTOR rot;
    MATRIX w;
    pos.vy += hero.drop;
    rot.vx = rot.vz = 0;
    rot.vy = hero.yaw;
    if (hero.act == A_ROLL && hero.actT < ROLL_T - 5) {
        /* Rolle vorwaerts um die Mitte der geduckten Figur */
        int th = -(hero.actT * 4096) / (ROLL_T - 5);
        long sx = isin(th), cx = icos(th), sy = isin(hero.yaw), cy = icos(hero.yaw);
        rot.vx = th;
        pos.vx += (45 * ((sy * sx) >> 12)) >> 12;
        pos.vy += -45 + ((45 * cx) >> 12);
        pos.vz += (45 * ((cy * sx) >> 12)) >> 12;
    }
    r3d_object_matrix(&w, &pos, &rot);
    r3d_draw_mesh_bones(&meshWendel, hero.skel.mat, &w);
    draw_figure_shadow(&hero.body.pos, 44);
    /* die Laterne am Guertel: kleiner Schein und ein warmer Fleck auf dem Boden */
    bone_point(&hero.skel, B_HIPS, -22, -74, 3, &hero.body.pos, hero.yaw, &lan);
    lan.vy += hero.drop;
    fx_quad(&lan, 14 + (rnd(3)), 0, 0, 120, 96, 52, 1, -20);
    fx_ground(&hero.body.pos, 150, 0, 0, 34, 26, 12, 1);
    /* in der Hand: Tinktur oder Oelflasche */
    if ((hero.act == A_DRINK && hero.actT > 8 && hero.actT < 42) || (hero.act == A_OIL && hero.actT > 6 && hero.actT < 44)) {
        VECTOR h;
        SVECTOR r0;
        bone_point(&hero.skel, B_LARM_L, -21, -84, 4, &pos, hero.yaw, &h);
        r0.vx = r0.vz = 0;
        r0.vy = hero.yaw;
        r3d_draw_mesh(&meshItem[hero.act == A_DRINK ? IT_TINKTUR : IT_OEL], &h, &r0);
    }
}

static void draw_props(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    rot.vx = rot.vz = 0;
    for (i = 0; i < nprops; i++) {
        const Prop *p = &props[i];
        if (p->broken || !seen(p->sector) || !near_cam(&p->pos, FOG_FAR)) continue;
        pos = p->pos;
        rot.vx = rot.vz = 0;
        rot.vy = p->ang;
        if (p->kind == PR_RUDERBOOT) {                  /* schaukelt auf dem Wasser */
            pos.vy += isin(frame * 22 + i * 900) >> 10;
            rot.vx = isin(frame * 17 + i * 500) >> 8;
            rot.vz = isin(frame * 13 + i * 700) >> 8;
        }
        if (p->kind == PR_TOR) pos.vy -= gateLift;
        r3d_draw_mesh(&meshProp[p->kind], &pos, &rot);
    }
    rot.vx = rot.vz = rot.vy = 0;
    for (i = 0; i < nfount; i++) {
        const Spot *f = &fountains[i];
        VECTOR g;
        if (!seen(f->sector) || !near_cam(&f->pos, FOG_FAR + 100)) continue;
        r3d_draw_mesh(&meshFountain, &f->pos, &rot);
        g = f->pos;
        g.vy -= 70;
        fx_quad(&g, 40 + (isin(frame * 30) >> 10), 0, 0, i == hero.fountain ? 60 : 30, i == hero.fountain ? 80 : 40, i == hero.fountain ? 110 : 60, 1, -10);
    }
    for (i = 0; i < nitems; i++) {
        const Item *it = &items[i];
        VECTOR g;
        if (it->taken || !seen(it->sector) || !near_cam(&it->pos, 2200)) continue;
        pos = it->pos;
        pos.vy -= 30 + ((isin(frame * 40 + i * 600) * 8) >> 12);
        rot.vy = (frame * 24 + i * 500) & 4095;
        r3d_draw_mesh(&meshItem[it->kind], &pos, &rot);
        g = pos;
        g.vy -= 10;
        fx_quad(&g, 22, 0, 0, it->kind == IT_ZEICHEN ? 90 : 60, it->kind == IT_ZEICHEN ? 80 : 60, it->kind == IT_ZEICHEN ? 40 : 70, 1, -10);
    }
}

/* Lichtschein (additiv, ohne Nebel) zur Grenze hin ausblenden: 256 = voll */
static int glow_fade(const VECTOR *p, int range)
{
    long d = dist2d(p->vx - camPos.vx, p->vz - camPos.vz);
    if (d <= FOG_NEAR) return 256;
    if (d >= range) return 0;
    return (int)((range - d) * 256 / (range - FOG_NEAR));
}

static void draw_lights(void)
{
    int i;
    VECTOR p;
    SVECTOR rot;
    rot.vx = rot.vy = rot.vz = 0;
    for (i = 0; i < nlamps; i++) {
        const Spot *l = &lamps[i];
        int k;
        if (!seen(l->sector) || !near_cam(&l->pos, FOG_FAR + 300)) continue;
        k = glow_fade(&l->pos, FOG_FAR + 300);
        if (k > 128) r3d_draw_mesh(&meshLamp, &l->pos, &rot);
        p = l->pos;
        p.vy -= 284;
        fx_quad(&p, 50 + (rnd(3)), 0, 0, 100 * k >> 8, 80 * k >> 8, 44 * k >> 8, 1, -30);
    }
    for (i = 0; i < nglows; i++) {
        const Spot *g = &glows[i];
        int f;
        if (!seen(g->sector) || !near_cam(&g->pos, 2300)) continue;
        f = (60 + ((isin(frame * 9 + i * 1300) * 8) >> 12)) * glow_fade(&g->pos, 2300) >> 8;   /* Kerzenlicht flackert leicht */
        fx_quad(&g->pos, 28, 0, 0, f, (f * 7) >> 3, f >> 1, 1, -20);
    }
}

static void draw_world(void)
{
    int sector = hero.body.sector;
    camera_apply();
    if (state == S_TITLE || state == S_STORY) sector = level_sector_at(&lvl, &camLook);
    level_draw(&lvl, sector);
    draw_lights();
    draw_props();
    draw_enemies();
    if (state != S_TITLE && state != S_STORY) {
        hero_animate();
        draw_hero();
        trail_draw();
    }
    fx_draw();
}

/* ================================================================== Zeichnen: Anzeige */

static void print_centered(int stream, const char *text, int cols)
{
    int n = 0, i;
    while (text[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", text);
}

static int near_fountain(void)
{
    int i;
    for (i = 0; i < nfount; i++)
        if (dist2d(fountains[i].pos.vx - hero.body.pos.vx, fountains[i].pos.vz - hero.body.pos.vz) < 170) return 1;
    return 0;
}

static void draw_hud(void)
{
    int x;
    /* Leben, Ausdauer */
    hud_panel(6, 6, 118, 24, 1);
    hud_bar(12, 11, 106, 6, hero.hp, hero.hpMax, 170, 34, 26, 0);
    hud_bar(12, 21, 106 * STAM_MAX / 100, 4, hero.stam, STAM_MAX, hero.stam < 25 ? 200 : 170, hero.stam < 25 ? 90 : 160, 70, 0);
    /* Vorraete unten links, Pilgerzeichen unten rechts */
    hud_panel(6, 210, 98, 24, 1);
    icon(10, 214, IC_TONIC);
    hud_number(28, 218, hero.tonics, 1, 220, 210, 200, 0);
    icon(42, 214, IC_OIL);
    hud_number(60, 218, hero.oil, 1, 220, 210, 200, 0);
    if (hero.burn) {
        icon(74, 214, IC_FLAME);
        hud_bar(90, 219, 10, 8, hero.burn, BURN_T, 220, 120, 40, 0);
    }
    hud_panel(262, 210, 52, 24, 1);
    icon(266, 214, IC_TOKEN);
    hud_number(281, 218, hero.tokens, 1, 230, 200, 120, 0);
    hud_line(293, 230, 298, 218, 130, 120, 100, 0);
    hud_number(301, 218, LV_TOKENS, 1, 130, 120, 100, 0);
    /* Zielerfassung */
    if (hero.lock >= 0) {
        VECTOR c;
        int sx, sy;
        enemy_center(&foes[hero.lock], &c);
        if (r3d_project(&c, &sx, &sy) > 16) gfx_sprite_part(&fxTex, sx - 8, sy - 8, IC_LOCK * 16, 64, 16, 16, 0);
    }
    /* Endgegner */
    if (bossFight && boss >= 0) {
        const Enemy *e = &foes[boss];
        x = (200 * bossBar) >> 12;
        hud_panel(56, 192, 208, 14, 1);
        hud_bar(60, 196, x, 6, e->hp, kinds[e->kind].hp, 150, 24, 20, 0);
        print_centered(sBoss, bossName[e->kind], 30);
    }
    if (msgTime) {
        print_centered(sMsg, msgText, 36);
        if (msgText2[0]) print_centered(sMsg, msgText2, 36);
    }
    if (hero.act == A_NONE && near_fountain() && !bossFight)
        print_centered(sPrompt, foes_near(900) ? "KEINE RAST, SOLANGE FEINDE NAHE SIND" : "KREIS: AM BRUNNEN RASTEN", 36);
    else if (hero.act == A_NONE && riposte_target() >= 0) print_centered(sPrompt, "VIERECK: GNADENSTOSS", 36);
    if ((hero.act == A_HURT || hero.act == A_DOWN) && hero.actT < 8) screen_tint(60 - hero.actT * 6, 0, 0, 1, 1);
    if (hero.hp > 0 && hero.hp < 25 && (frame & 32)) screen_tint(24, 0, 0, 1, 1);
}

/* ================================================================== Bildschirme */

static void title_camera(void)
{
    int a = frame * 2;
    camPos.vx = 3200 + ((isin(a) * 2400) >> 12);
    camPos.vy = -380;
    camPos.vz = -4100;
    camLook.vx = camPos.vx + ((isin(a + 1024) * 500) >> 12);
    camLook.vy = -230;
    camLook.vz = -2700;
}

static void draw_title(void)
{
    gfx_sprite(&logoTex, 32, 28, 1);
    if (menuPage == 0) {
        FntPrint(sMenu, "\n\n\n\n\n");
        FntPrint(sMenu, "       %c NEUES SPIEL\n\n", menuSel == 0 ? '>' : ' ');
        if (haveSave) FntPrint(sMenu, "       %c FORTSETZEN\n\n", menuSel == 1 ? '>' : ' ');
        else FntPrint(sMenu, "\n\n");
        FntPrint(sMenu, "       %c STEUERUNG\n", menuSel == 2 ? '>' : ' ');
    } else {
        hud_panel(36, 54, 248, 118, 2);
        FntPrint(sMenu, "STEUERKREUZ  LAUFEN\n");
        FntPrint(sMenu, "VIERECK      LEICHTER SCHLAG\n");
        FntPrint(sMenu, "DREIECK      SCHWERER SCHLAG\n");
        FntPrint(sMenu, "             (NACH DER KETTE:\n");
        FntPrint(sMenu, "              RUNDUMSCHLAG)\n");
        FntPrint(sMenu, "KREUZ        AUSWEICHROLLE\n");
        FntPrint(sMenu, "L1           BLOCKEN/PARADE\n");
        FntPrint(sMenu, "R1           ZIEL ERFASSEN\n");
        FntPrint(sMenu, "KREIS        TINKTUR, RASTEN\n");
        FntPrint(sMenu, "R2           KLINGE MIT OEL\n");
        FntPrint(sMenu, "L2           KAMERA HINTEN\n");
    }
}

static void title_input(void)
{
    if (menuPage) {
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) {
            menuPage = 0;
            sound_fx(&sndMove, 0x2000);
        }
        return;
    }
    if (pad_repeat(0, PADLup)) {
        menuSel = menuSel == 2 && !haveSave ? 0 : menuSel > 0 ? menuSel - 1 : 2;
        sound_fx(&sndMove, 0x2000);
    }
    if (pad_repeat(0, PADLdown)) {
        menuSel = menuSel == 0 && !haveSave ? 2 : menuSel < 2 ? menuSel + 1 : 0;
        sound_fx(&sndMove, 0x2000);
    }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 0) { state = S_STORY; stateTime = 0; }
        else if (menuSel == 1) {
            game_continue();
            state = S_PLAY;
        } else menuPage = 1;
    }
}

static void draw_story(void)
{
    hud_panel(28, 44, 264, 132, 2);
    FntPrint(sMenu, "NEBELFURT, IN DER NACHT\n");
    FntPrint(sMenu, "VOR ALLERHEILIGEN.\n\n");
    FntPrint(sMenu, "EIN BANN IST UEBER DIE\n");
    FntPrint(sMenu, "STADT GEFALLEN. NUR DU,\n");
    FntPrint(sMenu, "WENDEL DER NACHTWAECHTER,\n");
    FntPrint(sMenu, "BIST WACH GEBLIEBEN.\n\n");
    FntPrint(sMenu, "STEIG HINAUF ZUM DOM UND\n");
    FntPrint(sMenu, "LAEUTE BEI MORGENGRAUEN\n");
    FntPrint(sMenu, "DIE GROSSE GLOCKE.\n\n");
    FntPrint(sMenu, "        X = LOS\n");
}

static void draw_pause(void)
{
    int secs = playTime / 60;
    hud_panel(48, 56, 224, 116, 2);
    FntPrint(sMenu, "\n          PAUSE\n\n");
    FntPrint(sMenu, "  %s\n\n", areaName[area]);
    FntPrint(sMenu, "  PILGERZEICHEN   %d / %d\n", hero.tokens, LV_TOKENS);
    if (secs % 60 < 10) FntPrint(sMenu, "  ZEIT            %d:0%d\n", secs / 60, secs % 60);
    else FntPrint(sMenu, "  ZEIT            %d:%d\n", secs / 60, secs % 60);
    FntPrint(sMenu, "  GEFALLEN        %d\n\n", save.deaths);
    FntPrint(sMenu, "  START  = WEITER\n");
    FntPrint(sMenu, "  SELECT = ZUM TITEL\n");
}

/* Ende: die Glocke laeutet, der Nebel wird hell */
/* Balken, an dem die Glocke vor der Fassade haengt: ein Kasten per Code (Ursprung = Joch der
   Glocke, +z fuehrt in die Wand), nur die Seiten, die man von unten und vorn sieht */
static SVECTOR beamVerts[8];
static PsmFace beamFaces[4];
static Mesh meshBeam;

static void beam_build(void)
{
    int i;
    for (i = 0; i < 8; i++) {
        beamVerts[i].vx = (i & 1) ? 11 : -11;
        beamVerts[i].vy = (i & 2) ? -8 : -40;
        beamVerts[i].vz = (i & 4) ? 150 : -24;
        beamVerts[i].pad = 0;
    }
    mesh_quad(&beamFaces[0], 0, 1, 2, 3, 92, 62, 36);      /* Stirnseite */
    mesh_quad(&beamFaces[1], 6, 7, 2, 3, 58, 38, 22);      /* Unterseite */
    mesh_quad(&beamFaces[2], 4, 0, 6, 2, 74, 50, 29);      /* links      */
    mesh_quad(&beamFaces[3], 1, 5, 3, 7, 74, 50, 29);      /* rechts     */
    mesh_init(&meshBeam, beamVerts, 8, beamFaces, 4);
}

static void draw_end(void)
{
    int t = stateTime, k = t > 360 ? 4096 : (t << 12) / 360, secs = playTime / 60, amp;
    VECTOR bell, feet, yoke;
    SVECTOR rot;
    long base;
    r3d_set_fog(FOG_NEAR + (k * 1700 >> 12), FOG_FAR + (k * 2500 >> 12),
                FOG_R + ((150 - FOG_R) * k >> 12), FOG_G + ((96 - FOG_G) * k >> 12), FOG_B + ((86 - FOG_B) * k >> 12));
    /* Hintergrund gedeckter als der Nebel: durch feine Spalten zwischen den Teilstuecken des
       Levels scheint er durch, das helle Morgenrot faellt dort sonst als Linie auf */
    gfx_set_clear_color((FOG_R + ((150 - FOG_R) * k >> 12)) * 9 >> 4, (FOG_G + ((96 - FOG_G) * k >> 12)) * 9 >> 4,
                        (FOG_B + ((86 - FOG_B) * k >> 12)) * 9 >> 4);
    base = hero.body.pos.vy;
    /* vor dem Portal nach oben zur Glocke, sie haengt im oberen Teil ueber der Tafel */
    camPos.vx = cur->ax;
    camPos.vy = base - 250;
    camPos.vz = cur->ez0 - 700;
    camLook.vx = cur->ax;
    camLook.vy = base - 840;
    camLook.vz = cur->ez0 - 130;
    camera_apply();
    feet = camPos;
    feet.vy = base;
    level_draw(&lvl, level_sector_at(&lvl, &feet));
    draw_lights();
    /* die Glocke schwingt um ihr Joch (1,25 m ueber dem Ursprung des Modells), 1,3 m vor der Wand */
    yoke.vx = cur->ax;
    yoke.vy = base - 1275;
    yoke.vz = cur->ez0 - 130;
    rot.vx = rot.vy = rot.vz = 0;
    r3d_draw_mesh(&meshBeam, &yoke, &rot);
    amp = t < 240 ? DEG(25) : t < 420 ? DEG(25) - (t - 240) : DEG(25) - 180;
    rot.vx = isin(t * 26) * amp >> 12;
    bell.vx = yoke.vx;
    bell.vy = yoke.vy + (icos(rot.vx) * 125 >> 12);
    bell.vz = yoke.vz + (isin(rot.vx) * 125 >> 12);
    r3d_draw_mesh(&meshBell, &bell, &rot);
    if (t == 39 || t == 118 || t == 197) {             /* anschlagen, wenn sie ganz ausgeschwungen ist */
        sound_fx(&sndBell, 0x3fff);
        shake = 4;
    }
    if (t > 300) {
        hud_panel(40, 76, 240, 108, 2);
        FntPrint(sMenu, "\n\n        MORGENGRAUEN\n\n");
        FntPrint(sMenu, "  DIE GLOCKE HAT GELAEUTET,\n");
        FntPrint(sMenu, "  DER BANN IST GEBROCHEN.\n\n");
        /* %02d kennt FntPrint nicht, ein leeres %s wird zum Leerzeichen: zwei Formate */
        if (secs % 60 < 10) FntPrint(sMenu, "  ZEIT           %d:0%d\n", secs / 60, secs % 60);
        else FntPrint(sMenu, "  ZEIT           %d:%d\n", secs / 60, secs % 60);
        FntPrint(sMenu, "  PILGERZEICHEN  %d / %d\n", hero.tokens, LV_TOKENS);
        FntPrint(sMenu, "  GEFALLEN       %d\n\n", save.deaths);
        FntPrint(sMenu, "  X = ZUM TITEL\n");
    }
}

/* ================================================================== Hauptschleife */

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_STADT, &stadtTex);
    gfx_load_tim((u_long *)ASSET_FX, &fxTex);
    gfx_load_tim((u_long *)ASSET_LOGO, &logoTex);
    mesh_load(&meshWendel, (u_long *)ASSET_WENDEL);
    mesh_load(&meshMon[EK_GEBANNTER], (u_long *)ASSET_GEBANNTER);
    mesh_load(&meshMon[EK_GEBANNTE], (u_long *)ASSET_GEBANNTE);
    mesh_load(&meshMon[EK_HUND], (u_long *)ASSET_HUND);
    mesh_load(&meshMon[EK_FLEDERMAUS], (u_long *)ASSET_FLEDERMAUS);
    mesh_load(&meshMon[EK_MOORBRUT], (u_long *)ASSET_MOORBRUT);
    mesh_load(&meshMon[EK_SCHLACHTER], (u_long *)ASSET_SCHLACHTER);
    mesh_load(&meshMon[EK_WASSERSPEIER], (u_long *)ASSET_WASSERSPEIER);
    mesh_load(&meshProp[PR_FASS], (u_long *)ASSET_FASS);
    mesh_load(&meshProp[PR_KISTE], (u_long *)ASSET_KISTE);
    mesh_load(&meshProp[PR_GRABSTEIN], (u_long *)ASSET_GRABSTEIN);
    mesh_load(&meshProp[PR_GRABKREUZ], (u_long *)ASSET_GRABKREUZ);
    mesh_load(&meshProp[PR_RUDERBOOT], (u_long *)ASSET_RUDERBOOT);
    mesh_load(&meshProp[PR_TOR], (u_long *)ASSET_TOR);
    mesh_load(&meshItem[IT_TINKTUR], (u_long *)ASSET_TINKTUR);
    mesh_load(&meshItem[IT_OEL], (u_long *)ASSET_OEL);
    mesh_load(&meshItem[IT_ZEICHEN], (u_long *)ASSET_ZEICHEN);
    mesh_load(&meshLamp, (u_long *)ASSET_GASLATERNE);
    mesh_load(&meshFountain, (u_long *)ASSET_BRUNNEN);
    mesh_load(&meshBell, (u_long *)ASSET_DOMGLOCKE);
    beam_build();
    sound_load_vag((u_char *)ASSET_SWING, &sndSwing);
    sound_load_vag((u_char *)ASSET_WUCHT, &sndSwingHeavy);
    sound_load_vag((u_char *)ASSET_TREFFER, &sndHit);
    sound_load_vag((u_char *)ASSET_TREFFER_SCHWER, &sndHitHeavy);
    sound_load_vag((u_char *)ASSET_BLOCK, &sndBlock);
    sound_load_vag((u_char *)ASSET_PARADE, &sndParry);
    sound_load_vag((u_char *)ASSET_ROLLE, &sndRoll);
    sound_load_vag((u_char *)ASSET_AUTSCH, &sndHurt);
    sound_load_vag((u_char *)ASSET_STURZ, &sndFall);
    sound_load_vag((u_char *)ASSET_STOEHNEN, &sndGroan);
    sound_load_vag((u_char *)ASSET_KREISCHEN, &sndShriek);
    sound_load_vag((u_char *)ASSET_BELLEN, &sndBark);
    sound_load_vag((u_char *)ASSET_FLATTERN, &sndBat);
    sound_load_vag((u_char *)ASSET_BRUELLEN, &sndRoar);
    sound_load_vag((u_char *)ASSET_SCHLACHTER_RUF, &sndBoss);
    sound_load_vag((u_char *)ASSET_SPEIER_RUF, &sndScreech);
    sound_load_vag((u_char *)ASSET_AUFSCHLAG, &sndSlam);
    sound_load_vag((u_char *)ASSET_FLAMME, &sndIgnite);
    sound_load_vag((u_char *)ASSET_TRINKEN, &sndDrink);
    sound_load_vag((u_char *)ASSET_AUFHEBEN, &sndPickup);
    sound_load_vag((u_char *)ASSET_BRUNNEN_KLANG, &sndFountain);
    sound_load_vag((u_char *)ASSET_GLOCKE, &sndBell);
    sound_load_vag((u_char *)ASSET_TOR_AUF, &sndGate);
    sound_load_vag((u_char *)ASSET_HOLZ, &sndWood);
    sound_load_vag((u_char *)ASSET_NEBEL, &sndFog);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

int main(void)
{
    int i, steps;
    gfx_init(0);
    pad_init();
    card_init();
    r3d_init();
    sound_init();
    music_init();
    load_assets();
    r3d_set_projection(270);
    r3d_set_near(12);
    r3d_set_clip(1);
    r3d_set_draw_distance(VIEW_FAR);
    sMsg = gfx_text_open(16, 34, 288, 16);
    sPrompt = gfx_text_open(16, 178, 288, 8);
    sBoss = gfx_text_open(40, 182, 240, 8);
    sMenu = gfx_text_open(40, 62, 248, 104);

    haveSave = card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1;
    if (!haveSave) {
        u_char *p = (u_char *)&save;
        for (i = 0; i < (int)sizeof save; i++) p[i] = 0;
    }
    menuSel = haveSave ? 1 : 0;
    hero_new();
    area_start(0, -1);
    msgTime = 0;
    state = S_TITLE;
    music_play(&trackTitle, 1);

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 2) steps = 2;            /* lieber kurz langsamer als ein Aufschaukeln */
        input_latch();

        switch (state) {
        case S_TITLE:
        case S_STORY:
            frame += steps;
            title_camera();
            if (state == S_TITLE) title_input();
            else if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
                sound_fx(&sndSelect, 0x2800);
                game_new();
                state = S_PLAY;
                padNew = 0;
            }
            for (i = 0; i < steps; i++) fx_update();
            draw_world();
            if (state == S_TITLE) draw_title();
            else if (state == S_STORY) draw_story();
            break;
        case S_PLAY:
            for (i = 0; i < steps && state == S_PLAY; i++) {
                frame++;
                play_step();
            }
            if (state == S_PLAY && pad_pressed(0, PADstart)) {
                state = S_PAUSE;
                music_pause();
                sound_fx(&sndMove, 0x2000);
            }
            draw_world();
            if (state == S_PLAY || state == S_PAUSE) draw_hud();
            break;
        case S_PAUSE:
            if (pad_pressed(0, PADstart)) {
                state = S_PLAY;
                music_resume();
            } else if (pad_pressed(0, PADselect)) {
                state = S_TITLE;
                menuPage = 0;
                area_start(0, -1);
                msgTime = 0;
                music_play(&trackTitle, 1);
            }
            draw_world();
            draw_pause();
            break;
        case S_DEAD:
            for (i = 0; i < steps; i++) {
                frame++;
                stateTime++;
                fx_update();
                hero_pose_step();
            }
            draw_world();
            screen_tint(CLAMP(stateTime, 0, 60), CLAMP(stateTime, 0, 60), CLAMP(stateTime, 0, 60) / 2, 2, 1);
            if (stateTime > 30) print_centered(sMsg, "DU BIST GEFALLEN", 36);
            if (stateTime > 140 || (stateTime > 50 && pad_pressed(0, PADRdown))) respawn();
            break;
        case S_END:
            for (i = 0; i < steps; i++) {
                frame++;
                stateTime++;
                if (shake) shake--;
            }
            draw_end();
            if (stateTime > 320 && pad_pressed(0, PADRdown)) {
                state = S_TITLE;
                menuPage = 0;
                menuSel = 0;
                area_start(0, -1);
                msgTime = 0;
                music_play(&trackTitle, 1);
            }
            break;
        }
        gfx_frame_end();
    }
    return 0;
}
