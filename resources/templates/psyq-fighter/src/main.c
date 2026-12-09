/*
 * STEINKREIS - 3D-Pruegelspiel fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Zeigt, wie ein 3D-Kampfspiel der Zeit aufgebaut ist:
 *   - Kulisse als 360-Grad-Panorama (ps1lib/pano): Berge, Himmel und Sonnenuntergang sind EIN
 *     in Blender gerendertes Bild, das sich mit der Kamera dreht. In 3D sind nur der Boden,
 *     ein Ring aus Menhiren und die beiden Kaempfer
 *   - Kaempfer mit 11 Bones in einer Hierarchie (Huefte > Rumpf > Kopf und Arme, Huefte > Beine).
 *     Posen stehen als Tabellen in Grad im Code und werden weich ineinander ueberblendet.
 *     Die Fuesse stellt das Spiel jedes Bild auf den Boden: Ducken, Fallen und Liegen ergeben
 *     sich so von selbst aus der Pose
 *   - Treffer geometrisch: Faust, Fuss, Knie oder Schulter gegen Trefferkugeln am Koerper des
 *     Gegners. Ein Seitschritt laesst einen geraden Schlag ins Leere gehen, ein hoher Schlag
 *     geht ueber einen geduckten Gegner hinweg
 *   - Blocken (zurueck halten, stehend oder geduckt), Kombos, Konter, Wurf mit Befreien,
 *     Niederschlaege, Trefferstopp, Kamerawackeln und Zeitlupe beim K.O.
 *   - Kamera seitlich zur Kampflinie, zoomt mit dem Abstand der Kaempfer
 *   - Computergegner in drei Stufen, 2 Spieler (Controller 2) und ein Training
 *
 * Panorama und Boden rendert tools/gen-assets/fighter-scene.py in Blender, fighter-art.js macht
 * daraus die Bilder; die Kaempfer erzeugt models.js, Musik und Sounds music.js (stones), sfx.js.
 *
 * Steuerung (vor/zurueck = zum Gegner hin/von ihm weg):
 *   Steuerkreuz = gehen, hoch = springen, runter = ducken, zurueck halten = blocken
 *   Viereck = Faust (Viereck, Viereck, X = Kombo)   X = Tritt   Dreieck = Hammerfaust
 *   vor + Dreieck = Aufwaertshaken   runter + Viereck = tiefer Schlag   runter + X = Feger
 *   vor + X = Spezialangriff   zurueck + X = Drehtritt   Kreis = Wurf (Kreis: befreien)
 *   L1 / R1 = Seitschritt   im Sprung Viereck oder X = Sprungtritt   START = Pause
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

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R,
       B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };

#if ASSET_BRANN_BONES != 11 || ASSET_ILKA_BONES != 11 || ASSET_BRANN_BONE_SHIN_R != 10 || ASSET_ILKA_BONE_HEAD != 2
#error "Die Kaempfer-Modelle brauchen 11 Bones in der Reihenfolge von enum B_..."
#endif

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone:
 *   x: Arme und Beine (haengen nach unten) schwingen bei x > 0 nach vorn; das Schienbein
 *      knickt bei x < 0 im Knie nach hinten. Rumpf und Kopf (zeigen nach oben) neigen
 *      sich bei x > 0 nach hinten, bei x < 0 nach vorn.
 *   y: Drehung um die Hochachse, y > 0 dreht nach rechts (die linke Schulter kommt vor).
 *   z: Arme/Beine links: z > 0 nach aussen, rechts: z < 0 nach aussen.
 * Die Kaempfer stehen in Rechtsauslage: linke Seite, linker Fuss und linke Faust vorn.
 */
enum {
    P_GUARD, P_CROUCH, P_BLOCK, P_CBLOCK,
    P_JAB_W, P_JAB_H, P_STR_H, P_KICK_C, P_KICK_E, P_RH_W, P_RH_H,
    P_HV_W, P_HV_H, P_UP_W, P_UP_H, P_CR_JAB, P_SW_W, P_SW_H,
    P_TH_R, P_TH_HOLD, P_TH_KNEE, P_TH_PUSH, P_JUMP, P_JKICK,
    P_SH_W, P_SH_H, P_KN_W, P_KN_H,
    P_HIT_HIGH, P_HIT_MID, P_HIT_LOW, P_FALL, P_LYING, P_KNEEL,
    P_WIN_B, P_WIN_I, P_LOSE, NPOSE
};

static const short poses[NPOSE][NB][3] = {
    /*            Huefte        Rumpf          Kopf          Oberarm L      Unterarm L   Oberarm R      Unterarm R   Oberschenkel L Schienbein L  Oberschenkel R Schienbein R */
    /* GUARD */  {{0, 20, 0},  {-6, 8, 0},    {2, -28, 0},  {40, -18, -10}, {100, 0, 0}, {25, -10, 12},  {118, 0, 0}, {18, 0, 5},   {-14, 0, 0},  {-14, 0, -5},  {-18, 0, 0}},
    /* CROUCH */ {{0, 20, 0},  {-18, 8, 0},   {12, -28, 0}, {45, -18, -10}, {100, 0, 0}, {30, -10, 12},  {115, 0, 0}, {80, 0, 8},   {-110, 0, 0}, {25, 0, -8},   {-125, 0, 0}},
    /* BLOCK */  {{0, 20, 0},  {-10, 10, 0},  {-4, -30, 0}, {55, -10, -28}, {115, 0, 0}, {50, -5, 28},   {118, 0, 0}, {20, 0, 5},   {-20, 0, 0},  {-12, 0, -5},  {-24, 0, 0}},
    /* CBLOCK */ {{0, 20, 0},  {-20, 10, 0},  {10, -30, 0}, {55, -10, -28}, {115, 0, 0}, {50, -5, 28},   {118, 0, 0}, {80, 0, 8},   {-110, 0, 0}, {25, 0, -8},   {-125, 0, 0}},
    /* JAB_W */  {{0, 22, 0},  {-8, 10, 0},   {3, -32, 0},  {35, -20, -10}, {112, 0, 0}, {25, -10, 12},  {118, 0, 0}, {20, 0, 5},   {-16, 0, 0},  {-15, 0, -5},  {-18, 0, 0}},
    /* JAB_H */  {{0, 30, 0},  {-12, 12, 0},  {4, -42, 0},  {86, -16, 0},   {6, 0, 0},   {28, -10, 14},  {114, 0, 0}, {24, 0, 5},   {-16, 0, 0},  {-18, 0, -5},  {-14, 0, 0}},
    /* STR_H */  {{0, -12, 0}, {-14, -18, 0}, {4, 30, 0},   {40, -10, -10}, {105, 0, 0}, {88, 4, 0},     {5, 0, 0},   {26, 0, 5},   {-20, 0, 0},  {-24, 0, -5},  {-6, 0, 0}},
    /* KICK_C */ {{0, 5, 0},   {6, 5, 0},     {-4, -10, 0}, {45, -15, -15}, {95, 0, 0},  {20, 0, 20},    {110, 0, 0}, {4, 0, 4},    {-12, 0, 0},  {85, 0, -4},   {-95, 0, 0}},
    /* KICK_E */ {{0, 0, 0},   {14, 0, 0},    {-10, 0, 0},  {35, -15, -20}, {90, 0, 0},  {-10, 0, 25},   {60, 0, 0},  {-2, 0, 4},   {-8, 0, 0},   {88, 0, -3},   {-4, 0, 0}},
    /* RH_W */   {{0, 35, 0},  {0, 10, 0},    {0, -45, 0},  {40, -18, -10}, {100, 0, 0}, {25, -10, 12},  {118, 0, 0}, {10, 0, 4},   {-15, 0, 0},  {40, 0, -35},  {-100, 0, 0}},
    /* RH_H */   {{0, -88, 0}, {0, 0, -25},   {0, 78, 10},  {30, 0, 40},    {60, 0, 0},  {10, 0, -30},   {50, 0, 0},  {0, 0, 8},    {-10, 0, 0},  {0, 0, -115},  {-6, 0, 0}},
    /* HV_W */   {{0, 25, 0},  {12, 15, 0},   {-6, -40, 0}, {50, -20, -10}, {95, 0, 0},  {165, 0, 14},   {70, 0, 0},  {22, 0, 5},   {-16, 0, 0},  {-16, 0, -5},  {-20, 0, 0}},
    /* HV_H */   {{0, -10, 0}, {-28, -15, 0}, {18, 25, 0},  {20, -10, -15}, {80, 0, 0},  {70, -5, 12},   {12, 0, 0},  {38, 0, 5},   {-34, 0, 0},  {-26, 0, -5},  {-8, 0, 0}},
    /* UP_W */   {{0, -5, 0},  {-22, -12, 0}, {15, 15, 0},  {45, -15, -10}, {100, 0, 0}, {5, 0, 20},     {95, 0, 0},  {45, 0, 5},   {-60, 0, 0},  {5, 0, -5},    {-60, 0, 0}},
    /* UP_H */   {{0, -20, 0}, {8, -20, 0},   {-12, 25, 0}, {30, -10, -15}, {90, 0, 0},  {150, 0, 30},   {35, 0, 0},  {18, 0, 5},   {-8, 0, 0},   {-12, 0, -5},  {-4, 0, 0}},
    /* CR_JAB */ {{0, 25, 0},  {-28, 15, 0},  {20, -40, 0}, {72, -22, 0},   {5, 0, 0},   {30, -10, 15},  {115, 0, 0}, {80, 0, 8},   {-110, 0, 0}, {25, 0, -8},   {-125, 0, 0}},
    /* SW_W */   {{0, 40, 0},  {-25, 0, 0},   {20, -40, 0}, {30, 0, 20},    {30, 0, 0},  {30, 0, -20},   {30, 0, 0},  {85, 0, 8},   {-120, 0, 0}, {30, 0, -25},  {-110, 0, 0}},
    /* SW_H */   {{0, -85, 0}, {-35, 10, 0},  {25, 75, 0},  {30, 0, 20},    {30, 0, 0},  {30, 0, -20},   {30, 0, 0},  {85, 0, 10},  {-120, 0, 0}, {10, 0, -78},  {-4, 0, 0}},
    /* TH_R */   {{0, 0, 0},   {-15, 0, 0},   {10, 0, 0},   {80, 25, 0},    {20, 0, 0},  {80, -25, 0},   {20, 0, 0},  {25, 0, 5},   {-20, 0, 0},  {-15, 0, -5},  {-15, 0, 0}},
    /* TH_HOLD */{{0, 0, 0},   {-10, 0, 0},   {8, 0, 0},    {65, 25, 0},    {70, 0, 0},  {65, -25, 0},   {70, 0, 0},  {20, 0, 5},   {-18, 0, 0},  {-14, 0, -5},  {-16, 0, 0}},
    /* TH_KNEE */{{0, 0, 0},   {-15, 0, 0},   {12, 0, 0},   {60, 25, 0},    {75, 0, 0},  {60, -25, 0},   {75, 0, 0},  {0, 0, 5},    {-8, 0, 0},   {100, 0, -3},  {-120, 0, 0}},
    /* TH_PUSH */{{0, 0, 0},   {-22, 0, 0},   {15, 0, 0},   {88, 15, 0},    {5, 0, 0},   {88, -15, 0},   {5, 0, 0},   {30, 0, 5},   {-25, 0, 0},  {-28, 0, -5},  {-6, 0, 0}},
    /* JUMP */   {{0, 10, 0},  {-5, 5, 0},    {5, -15, 0},  {40, -18, -10}, {100, 0, 0}, {25, -10, 12},  {118, 0, 0}, {70, 0, 5},   {-100, 0, 0}, {55, 0, -5},   {-110, 0, 0}},
    /* JKICK */  {{0, 0, 0},   {18, 0, 0},    {-15, 0, 0},  {60, 0, 30},    {30, 0, 0},  {20, 0, -40},   {40, 0, 0},  {60, 0, 5},   {-110, 0, 0}, {80, 0, -3},   {-2, 0, 0}},
    /* SH_W */   {{0, 40, 0},  {-15, 30, 0},  {5, -60, 0},  {20, 0, -20},   {100, 0, 0}, {30, 0, 20},    {110, 0, 0}, {28, 0, 5},   {-30, 0, 0},  {-20, 0, -5},  {-28, 0, 0}},
    /* SH_H */   {{0, 70, 0},  {-25, 20, 0},  {15, -85, 0}, {10, 0, -30},   {90, 0, 0},  {40, 0, 25},    {110, 0, 0}, {40, 0, 5},   {-30, 0, 0},  {-35, 0, -5},  {-10, 0, 0}},
    /* KN_W */   {{0, 0, 0},   {-5, 0, 0},    {5, 0, 0},    {60, 15, -5},   {80, 0, 0},  {60, -15, 5},   {80, 0, 0},  {20, 0, 5},   {-40, 0, 0},  {-25, 0, -5},  {-60, 0, 0}},
    /* KN_H */   {{0, 0, 0},   {-12, 0, 0},   {10, 0, 0},   {70, 15, 0},    {55, 0, 0},  {70, -15, 0},   {55, 0, 0},  {-15, 0, 5},  {-35, 0, 0},  {105, 0, -3},  {-130, 0, 0}},
    /* HIT_HI */ {{0, 20, 0},  {22, 10, 0},   {35, -20, 0}, {25, 0, 35},    {35, 0, 0},  {15, 0, -35},   {35, 0, 0},  {8, 0, 5},    {-10, 0, 0},  {-22, 0, -5},  {-14, 0, 0}},
    /* HIT_MID */{{0, 15, 0},  {-38, 5, 0},   {-12, -15, 0},{35, 20, -20},  {70, 0, 0},  {35, -20, 20},  {70, 0, 0},  {30, 0, 5},   {-38, 0, 0},  {-5, 0, -5},   {-36, 0, 0}},
    /* HIT_LOW */{{0, 15, 0},  {-12, 5, 10},  {5, -20, 0},  {20, 0, 40},    {40, 0, 0},  {20, 0, -40},   {40, 0, 0},  {-20, 0, 5},  {-60, 0, 0},  {10, 0, -5},   {-30, 0, 0}},
    /* FALL */   {{45, 0, 0},  {15, 0, 0},    {25, 0, 0},   {60, 0, 45},    {30, 0, 0},  {60, 0, -45},   {30, 0, 0},  {45, 0, 10},  {-40, 0, 0},  {30, 0, -10},  {-30, 0, 0}},
    /* LYING */  {{88, 0, 0},  {0, 0, 0},     {-20, 0, 0},  {15, 0, 55},    {15, 0, 0},  {10, 0, -60},   {25, 0, 0},  {4, 0, 8},    {-4, 0, 0},   {28, 0, -6},   {-50, 0, 0}},
    /* KNEEL */  {{0, 0, 0},   {-30, 0, 0},   {20, 0, 0},   {30, 0, -5},    {40, 0, 0},  {20, 0, 10},    {30, 0, 0},  {95, 0, 5},   {-95, 0, 0},  {0, 0, -5},    {-95, 0, 0}},
    /* WIN_B */  {{0, 0, 0},   {8, 0, 0},     {12, 0, 0},   {10, 0, 10},    {100, 0, 0}, {170, 0, -15},  {15, 0, 0},  {0, 0, 10},   {0, 0, 0},    {0, 0, -10},   {0, 0, 0}},
    /* WIN_I */  {{0, 0, 0},   {6, 0, 0},     {15, 0, 0},   {165, 0, 25},   {10, 0, 0},  {165, 0, -25},  {10, 0, 0},  {0, 0, 8},    {-3, 0, 0},   {0, 0, -8},    {-3, 0, 0}},
    /* LOSE */   {{0, 0, 0},   {-40, 0, 0},   {25, 0, 0},   {40, 0, -10},   {10, 0, 0},  {40, 0, 10},    {10, 0, 0},  {30, 0, 5},   {-30, 0, 0},  {20, 0, -5},   {-30, 0, 0}},
};

#define DEG(d) (((d) * 91) >> 3)            /* Grad -> Winkel (4096 = 360 Grad) */

/* ================================================================== Angriffe */

enum { L_HIGH, L_MID, L_LOW };                     /* Hoehe: bestimmt, wie man blocken muss */
enum { PT_FIST_L, PT_FIST_R, PT_FOOT_L, PT_FOOT_R, PT_KNEE, PT_SHOULDER, NPT };

#define MF_DOWN   1      /* wirft um                                     */
#define MF_LAUNCH 2      /* schleudert hoch und wirft um                 */
#define MF_LOWEND 4      /* endet geduckt                                */
#define MF_GRAB   8      /* Wurfversuch: greift im aktiven Bereich zu    */
#define MF_NOHIT  16     /* trifft nicht selbst (Wurf laeuft per Skript) */
#define MF_AIR    32     /* Sprungangriff: endet mit der Landung         */
#define MF_HOP    64     /* kleiner Sprung am Anfang                     */

/* Schluesselposen: in "frames" Bildern von der vorigen Pose zu dieser */
typedef struct { u_char pose, frames; } Key;

static const Key kJab[]    = { {P_GUARD, 0}, {P_JAB_W, 2}, {P_JAB_H, 3}, {P_JAB_H, 3}, {P_GUARD, 8} };
static const Key kStr[]    = { {P_GUARD, 0}, {P_STR_H, 4}, {P_STR_H, 3}, {P_GUARD, 10} };
static const Key kKick[]   = { {P_GUARD, 0}, {P_KICK_C, 5}, {P_KICK_E, 4}, {P_KICK_E, 4}, {P_KICK_C, 4}, {P_GUARD, 7} };
static const Key kRound[]  = { {P_GUARD, 0}, {P_RH_W, 5}, {P_RH_H, 5}, {P_RH_H, 4}, {P_GUARD, 12} };
static const Key kHeavy[]  = { {P_GUARD, 0}, {P_HV_W, 9}, {P_HV_H, 4}, {P_HV_H, 6}, {P_GUARD, 12} };
static const Key kUpper[]  = { {P_GUARD, 0}, {P_UP_W, 6}, {P_UP_H, 5}, {P_UP_H, 5}, {P_GUARD, 12} };
static const Key kLow[]    = { {P_CROUCH, 0}, {P_CR_JAB, 3}, {P_CR_JAB, 3}, {P_CROUCH, 7} };
static const Key kSweep[]  = { {P_CROUCH, 0}, {P_SW_W, 5}, {P_SW_H, 5}, {P_SW_H, 4}, {P_CROUCH, 12} };
static const Key kGrab[]   = { {P_GUARD, 0}, {P_TH_R, 5}, {P_TH_R, 4}, {P_GUARD, 14} };
static const Key kThrow[]  = { {P_TH_R, 0}, {P_TH_HOLD, 6}, {P_TH_KNEE, 7}, {P_TH_HOLD, 6}, {P_TH_KNEE, 7},
                               {P_TH_HOLD, 6}, {P_TH_PUSH, 6}, {P_TH_PUSH, 6}, {P_GUARD, 12} };
static const Key kJump[]   = { {P_JUMP, 0}, {P_JKICK, 4}, {P_JKICK, 90} };
static const Key kCharge[] = { {P_GUARD, 0}, {P_SH_W, 7}, {P_SH_H, 5}, {P_SH_H, 6}, {P_GUARD, 14} };
static const Key kKnee[]   = { {P_GUARD, 0}, {P_KN_W, 4}, {P_KN_H, 4}, {P_KN_H, 6}, {P_GUARD, 12} };

typedef struct {
    const Key  *keys;
    u_char      nkeys;
    u_char      hitFrom, hitTo;      /* aktiv von .. bis vor (Animationsbilder)      */
    u_char      limb;                /* PT_...: was trifft                            */
    u_char      level;               /* L_...                                         */
    u_char      damage;
    u_char      hitstun, blockstun;  /* Bilder, die der Gegner festsitzt             */
    u_char      push;                /* Rueckstoss in cm                             */
    u_char      flags;
    u_char      advance;             /* Schritt nach vorn bis zum Treffer (cm)       */
    signed char chainP, chainK;      /* Folgeangriff mit Viereck / X, -1 = keiner     */
    u_char      chainFrom;           /* ab diesem Bild wird die Folgetaste angenommen */
} Move;

enum { MV_JAB, MV_STRAIGHT, MV_KICK, MV_ROUND, MV_HEAVY, MV_UPPER, MV_LOW, MV_SWEEP,
       MV_GRAB, MV_THROW, MV_JUMPKICK, MV_CHARGE, MV_KNEE, NMOVE };

#define KEYS(k) k, sizeof(k) / sizeof(Key)

static const Move moves[NMOVE] = {
    /*  Posen            aktiv    trifft       Hoehe   Sch Starre Blk Rueck Flags                adv  Folge P       Folge X   ab */
    { KEYS(kJab),        4, 9,   PT_FIST_L,   L_HIGH, 5,  14, 8,  12, 0,                   8,   MV_STRAIGHT, -1,       3 },
    { KEYS(kStr),        3, 8,   PT_FIST_R,   L_HIGH, 7,  16, 10, 18, 0,                   12,   -1,          MV_ROUND, 3 },
    { KEYS(kKick),       7, 13,  PT_FOOT_R,   L_MID,  10, 18, 12, 26, 0,                   12,  -1,          -1,       0 },
    { KEYS(kRound),      8, 14,  PT_FOOT_R,   L_HIGH, 12, 20, 14, 40, MF_DOWN,             8,   -1,          -1,       0 },
    { KEYS(kHeavy),      11, 16, PT_FIST_R,   L_MID,  16, 22, 16, 36, 0,                   25,  -1,          -1,       0 },
    { KEYS(kUpper),      8, 14,  PT_FIST_R,   L_MID,  13, 20, 14, 20, MF_LAUNCH,           20,  -1,          -1,       0 },
    { KEYS(kLow),        2, 6,   PT_FIST_L,   L_LOW,  5,  12, 8,  10, MF_LOWEND,           18,   -1,          -1,       0 },
    { KEYS(kSweep),      7, 14,  PT_FOOT_R,   L_LOW,  9,  18, 14, 20, MF_DOWN | MF_LOWEND, 0,   -1,          -1,       0 },
    { KEYS(kGrab),       4, 9,   PT_FIST_L,   L_MID,  0,  0,  0,  0,  MF_GRAB | MF_NOHIT,  14,   -1,          -1,       0 },
    { KEYS(kThrow),      0, 0,   PT_FIST_L,   L_MID,  18, 0,  0,  50, MF_NOHIT,            0,   -1,          -1,       0 },
    { KEYS(kJump),       3, 80,  PT_FOOT_R,   L_MID,  11, 18, 12, 30, MF_AIR,              0,   -1,          -1,       0 },
    { KEYS(kCharge),     9, 17,  PT_SHOULDER, L_MID,  14, 22, 16, 50, MF_DOWN,             100, -1,          -1,       0 },
    { KEYS(kKnee),       5, 13,  PT_KNEE,     L_HIGH, 13, 24, 14, 30, MF_HOP,              60,  -1,          -1,       0 },
};

static int move_length(const Move *m)
{
    int i, n = 0;
    for (i = 0; i < m->nkeys; i++) n += m->keys[i].frames;
    return n;
}

/* ================================================================== Kaempfer */

/* Punkt am Koerper: Bone + Lage in der Ruhepose (cm, y nach unten) + Radius */
typedef struct { short bone, x, y, z, r; } BodyPoint;

typedef struct {
    const char     *name, *title, *info1, *info2;
    const SkelBone *bones;
    BodyPoint       hurt[7];        /* Trefferkugeln: Kopf, Brust, Bauch, Oberschenkel, Schienbeine */
    BodyPoint       limb[NPT];      /* was trifft: Faeuste, Fuesse, Knie, Schulter                  */
    BodyPoint       ground[11];     /* Punkte, die den Boden beruehren koennen                       */
    short           speed;          /* Tempo der Angriffe, 256 = normal                              */
    short           power;          /* Schaden, 256 = normal                                         */
    short           walkF, walkB;   /* Gehen in 1/16 cm pro Bild                                     */
    short           weight;         /* schwerer = weniger Rueckstoss, 256 = normal                   */
    short           radius;         /* Koerper fuer das Wegschieben (cm)                             */
    short           winPose, special, grabRange;
} Character;

static const SkelBone brannBones[NB] = {
    { -1,        {   0, -100, 0 } },   /* Huefte (Wurzel)        */
    { B_HIPS,    {   0, -108, 0 } },   /* Rumpf: Taille          */
    { B_TORSO,   {   0, -162, 0 } },   /* Kopf: Hals             */
    { B_TORSO,   { -40, -154, 0 } },   /* Oberarm L: Schulter    */
    { B_UARM_L,  { -43, -120, 0 } },   /* Unterarm L: Ellbogen   */
    { B_TORSO,   {  40, -154, 0 } },
    { B_UARM_R,  {  43, -120, 0 } },
    { B_HIPS,    { -13,  -94, 0 } },   /* Oberschenkel L: Huefte */
    { B_THIGH_L, { -13,  -49, 0 } },   /* Schienbein L: Knie     */
    { B_HIPS,    {  13,  -94, 0 } },
    { B_THIGH_R, {  13,  -49, 0 } },
};

static const SkelBone ilkaBones[NB] = {
    { -1,        {   0,  -92, 0 } },
    { B_HIPS,    {   0,  -99, 0 } },
    { B_TORSO,   {   0, -146, 0 } },
    { B_TORSO,   { -25, -139, 0 } },
    { B_UARM_L,  { -27, -112, 0 } },
    { B_TORSO,   {  25, -139, 0 } },
    { B_UARM_R,  {  27, -112, 0 } },
    { B_HIPS,    { -10,  -85, 0 } },
    { B_THIGH_L, { -10,  -44, 0 } },
    { B_HIPS,    {  10,  -85, 0 } },
    { B_THIGH_R, {  10,  -44, 0 } },
};

static const Character chars[2] = {
    {
        "BRANN", "STEINMETZ", "SCHWER, ZAEH", "HARTE SCHLAEGE", brannBones,
        { {B_HEAD, 0, -176, 0, 15}, {B_TORSO, 0, -140, 0, 24}, {B_HIPS, 0, -100, 0, 21},
          {B_THIGH_L, -13, -70, 0, 15}, {B_THIGH_R, 13, -70, 0, 15}, {B_SHIN_L, -13, -24, 0, 13}, {B_SHIN_R, 13, -24, 0, 13} },
        { {B_LARM_L, -43, -86, 1, 8}, {B_LARM_R, 43, -86, 1, 8}, {B_SHIN_L, -13, -5, 18, 9}, {B_SHIN_R, 13, -5, 18, 9},
          {B_SHIN_R, 13, -49, 10, 10}, {B_UARM_L, -44, -148, 0, 14} },
        { {B_SHIN_L, -13, 0, -10, 0}, {B_SHIN_L, -13, 0, 22, 0}, {B_SHIN_R, 13, 0, -10, 0}, {B_SHIN_R, 13, 0, 22, 0},
          {B_SHIN_L, -13, -49, 10, 0}, {B_SHIN_R, 13, -49, 10, 0}, {B_TORSO, 0, -140, -17, 0}, {B_TORSO, 0, -140, 17, 0},
          {B_HIPS, 0, -100, -15, 0}, {B_HEAD, 0, -176, -14, 0}, {B_HEAD, 0, -176, 14, 0} },
        232, 290, 26, 20, 300, 30, P_WIN_B, MV_CHARGE, 116
    },
    {
        "ILKA", "HIRTIN", "SCHNELL, FLINK", "WEITE TRITTE", ilkaBones,
        { {B_HEAD, 0, -158, 0, 13}, {B_TORSO, 0, -127, 0, 19}, {B_HIPS, 0, -90, 0, 17},
          {B_THIGH_L, -10, -63, 0, 12}, {B_THIGH_R, 10, -63, 0, 12}, {B_SHIN_L, -10, -22, 0, 11}, {B_SHIN_R, 10, -22, 0, 11} },
        { {B_LARM_L, -27, -81, 1, 8}, {B_LARM_R, 27, -81, 1, 8}, {B_SHIN_L, -10, -4, 15, 9}, {B_SHIN_R, 10, -4, 15, 9},
          {B_SHIN_R, 10, -44, 9, 10}, {B_UARM_L, -26, -136, 0, 12} },
        { {B_SHIN_L, -10, 0, -8, 0}, {B_SHIN_L, -10, 0, 19, 0}, {B_SHIN_R, 10, 0, -8, 0}, {B_SHIN_R, 10, 0, 19, 0},
          {B_SHIN_L, -10, -44, 9, 0}, {B_SHIN_R, 10, -44, 9, 0}, {B_TORSO, 0, -127, -12, 0}, {B_TORSO, 0, -127, 12, 0},
          {B_HIPS, 0, -90, -14, 0}, {B_HEAD, 0, -158, -12, 0}, {B_HEAD, 0, -158, 12, 0} },
        284, 230, 33, 26, 225, 26, P_WIN_I, MV_KNEE, 108
    },
};

/* virtuelle Tasten: vor/zurueck sind schon auf den Gegner bezogen (Spieler wie Computer) */
#define IN_FWD  0x001
#define IN_BACK 0x002
#define IN_UP   0x004
#define IN_DOWN 0x008
#define IN_P    0x010    /* Viereck: Faust        */
#define IN_K    0x020    /* X: Tritt              */
#define IN_H    0x040    /* Dreieck: Hammerfaust  */
#define IN_T    0x080    /* Kreis: Wurf           */
#define IN_SL   0x100    /* L1: Seitschritt nach hinten (vom Betrachter weg) */
#define IN_SR   0x200    /* R1: Seitschritt nach vorn                         */
#define IN_ATTACK (IN_P | IN_K | IN_H | IN_T)

enum { S_STAND, S_ATTACK, S_HIT, S_BLOCK, S_JUMP, S_STEP, S_DOWN, S_THROWN, S_KO, S_WIN, S_LOSE };

typedef struct Fighter {
    const Character *ch;
    struct Fighter  *op;          /* Gegner                                     */
    const Mesh      *mesh;
    Skeleton         skel;
    VECTOR           pos;         /* Position (cm); vy ergibt sich aus der Pose */
    int              fx, fz;      /* Position in 1/16 cm                         */
    int              air, vy;     /* Hoehe (1/16 cm, < 0 = in der Luft), Fallgeschwindigkeit */
    int              landed;
    int              jvx;         /* Sprung: Geschwindigkeit nach vorn          */
    int              yaw, sy, cy; /* Blickrichtung und ihr Sinus/Kosinus        */
    int              state, t;    /* Zustand, Zeit darin (1/256 Bilder)          */
    int              move, hitDone, whoosh, chainNext, serial, step;
    int              stun, part;  /* Starre (Bilder), getroffene Kugel           */
    int              kv, kdir;    /* Rueckstoss (1/16 cm pro Bild) und Richtung  */
    int              crouch, blocking, walk, walkDir, stepDir, thud, rise;
    int              hp, shownHp, rounds, combo, comboDmg, comboShow, counterShow;
    int              in, inOld, inPress, latch, buffer, bufferT, right;
    int              blend, blendLen;
    SVECTOR          from[NB];    /* Pose zu Beginn der Ueberblendung            */
} Fighter;

/* ================================================================== Spielzustand */

enum { G_TITLE, G_SELECT, G_INTRO, G_ROUND, G_FIGHT, G_KO, G_RESULT, G_MATCH, G_PAUSE };
enum { M_1P, M_2P, M_TRAIN };

#define ARENA_R    440          /* so weit duerfen die Kaempfer vom Mittelpunkt weg (cm) */
#define ROUND_TIME (60 * 60)
#define AXIS0      1650         /* Kampflinie zu Rundenbeginn: Kamera blickt zur Sonne */
#define JUMP_V     150          /* Absprung in 1/16 cm pro Bild */
#define GRAV       9
#define WIND_VOICE 20

static Fighter F[2];
static Mesh    meshBrann, meshBrann2, meshIlka, meshIlka2, meshMenhir, floorMesh, grassMesh;
static Pano    sky;
static GfxTexture floorTex;
static SoundSample sndWhoosh, sndPunch, sndSmash, sndBlock, sndThud, sndGong, sndKo, sndWind, sndMove, sndSelect;
static const XaTrack song = XATRACK_MUSIC;

static int game, gameT, pausedFrom, mode, difficulty = 1, menuSel, dummyMode;
static int pick[2], picked[2];
static int roundNo, timer, winner, hitstop, shake, slowmo, flash, sep, frame;
static int camYaw, camDist, camAtX, camAtZ;
static int sHud, sMenu;
static char text[48];

/* Funken bei Treffern */
typedef struct { VECTOR p; int t, blocked, big; } Spark;
static Spark sparks[4];

/* ------------------------------------------------------------------ kleine Helfer */

static u_long seed = 20261209;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* eine Textzeile mit a links und b rechts (n Zeichen breit) */
static char *two_cols(const char *a, const char *b, int n)
{
    static char line[48];
    int i, la = 0, lb = 0;
    while (a[la]) la++;
    while (b[lb]) lb++;
    for (i = 0; i < n; i++) line[i] = ' ';
    for (i = 0; i < la && i < n; i++) line[i] = a[i];
    for (i = 0; i < lb && i < n; i++) line[n - lb + i] = b[i];
    line[n] = 0;
    return line;
}

static int angle_to(const Fighter *a, const Fighter *b)
{
    return r3d_atan2((b->fx - a->fx) >> 4, (b->fz - a->fz) >> 4) & 4095;
}

static int distance(const Fighter *a, const Fighter *b)
{
    int dx = (b->fx - a->fx) >> 4, dz = (b->fz - a->fz) >> 4;
    return SquareRoot0(dx * dx + dz * dz);
}

/* in Richtung dir um v (1/16 cm) bewegen */
static void push_dir(Fighter *f, int dir, int v)
{
    f->fx += (isin(dir) * v) >> 12;
    f->fz += (icos(dir) * v) >> 12;
}

static void set_game(int g)
{
    game = g;
    gameT = 0;
}

/* ------------------------------------------------------------------ Posen berechnen */

static void pose_set(SVECTOR *out, int p)
{
    int i;
    for (i = 0; i < NB; i++) {
        out[i].vx = DEG(poses[p][i][0]);
        out[i].vy = DEG(poses[p][i][1]);
        out[i].vz = DEG(poses[p][i][2]);
    }
}

/* zwischen zwei Posen (w = 0..4096), linear in Grad: auch ganze Drehungen sind moeglich */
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

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

/* Pose eines Angriffs zur Zeit t (1/256 Bilder) */
static void move_pose(const Move *m, int t, SVECTOR *out)
{
    int k, acc = 0;
    for (k = 1; k < m->nkeys; k++) {
        int len = m->keys[k].frames << 8;
        if (t < acc + len) {
            pose_mix(out, m->keys[k - 1].pose, m->keys[k].pose, ease(((t - acc) << 12) / len));
            return;
        }
        acc += len;
    }
    pose_set(out, m->keys[m->nkeys - 1].pose);
}

/* Zustand wechseln; die aktuelle Pose wird ueber blend Bilder in die neue ueberblendet */
static void fighter_set(Fighter *f, int state, int blend)
{
    int b;
    for (b = 0; b < NB; b++) f->from[b] = f->skel.rot[b];
    f->blend = f->blendLen = blend;
    f->state = state;
    f->t = 0;
}

static const u_char hitPoses[7] = { P_HIT_HIGH, P_HIT_MID, P_HIT_MID, P_HIT_LOW, P_HIT_LOW, P_HIT_LOW, P_HIT_LOW };

/* Zielpose fuer den aktuellen Zustand */
static void fighter_target(Fighter *f, SVECTOR *tgt)
{
    int t = f->t >> 8, w;
    switch (f->state) {
    case S_ATTACK:
        move_pose(&moves[f->move], f->t, tgt);
        break;
    case S_HIT:
        /* Treffer: erst ganz in die Reaktion, dann zurueck in die Deckung */
        w = t < f->stun / 2 ? 4096 : ((f->stun - t) << 13) / (f->stun + 1);
        pose_mix(tgt, P_GUARD, hitPoses[f->part], clampi(w, 0, 4096));
        break;
    case S_BLOCK:
        pose_set(tgt, f->crouch ? P_CBLOCK : P_BLOCK);
        break;
    case S_JUMP:
        pose_set(tgt, P_JUMP);
        break;
    case S_DOWN:
    case S_KO:
        if (t < 8) pose_set(tgt, P_FALL);
        else if (t < 24) pose_mix(tgt, P_FALL, P_LYING, ease(((t - 8) << 12) / 16));
        else if (f->state == S_KO || t < f->rise) pose_set(tgt, P_LYING);
        else if (t < f->rise + 14) pose_mix(tgt, P_LYING, P_KNEEL, ease(((t - f->rise) << 12) / 14));
        else pose_mix(tgt, P_KNEEL, P_GUARD, ease(clampi(((t - f->rise - 14) << 12) / 12, 0, 4096)));
        break;
    case S_THROWN:
        pose_set(tgt, P_HIT_MID);
        if (t < 8) tgt[B_TORSO].vx -= (8 - t) * 40;
        break;
    case S_WIN:
        pose_mix(tgt, P_GUARD, f->ch->winPose, ease(clampi(t << 7, 0, 4096)));
        tgt[B_HIPS].vy += (isin(frame * 24) * 40) >> 12;
        tgt[B_HEAD].vx += (isin(frame * 48) * 30) >> 12;
        break;
    case S_LOSE:
        pose_mix(tgt, P_GUARD, P_LOSE, ease(clampi(t << 7, 0, 4096)));
        tgt[B_TORSO].vx += (isin(frame * 60) * 25) >> 12;   /* schwer atmen */
        break;
    default:   /* S_STAND, S_STEP */
        if (f->crouch) pose_set(tgt, f->blocking ? P_CBLOCK : P_CROUCH);
        else pose_set(tgt, f->blocking ? P_BLOCK : P_GUARD);
        if (f->walkDir && !f->crouch) {
            /* Gehen: Beine pendeln, das vordere Knie hebt sich */
            int s = isin(f->walk), c = icos(f->walk);
            tgt[B_THIGH_L].vx += (s * 200) >> 12;
            tgt[B_THIGH_R].vx -= (s * 200) >> 12;
            if (c > 0) tgt[B_SHIN_L].vx -= (c * 250) >> 12;
            else tgt[B_SHIN_R].vx += (c * 250) >> 12;
        }
        if (!f->crouch) {
            /* in der Deckung wippen */
            int b = isin(frame * 70 + (f == &F[1] ? 1500 : 0));
            tgt[B_SHIN_L].vx -= (b + 4096) * 50 >> 13;
            tgt[B_SHIN_R].vx -= (b + 4096) * 50 >> 13;
            tgt[B_THIGH_L].vx += (b + 4096) * 25 >> 13;
            tgt[B_UARM_L].vx += (b * 30) >> 12;
            tgt[B_UARM_R].vx -= (b * 30) >> 12;
        }
        if (f->state == S_STEP) tgt[B_TORSO].vz += f->stepDir * 100;
        break;
    }
}

/* Pose uebernehmen (mit Ueberblendung), Bones berechnen und die Figur auf den Boden stellen */
static void fighter_pose(Fighter *f)
{
    SVECTOR tgt[NB];
    int b, i, low = -10000;

    fighter_target(f, tgt);
    if (f->blend > 0) {
        int w = ((f->blendLen - f->blend) << 12) / f->blendLen;
        for (b = 0; b < NB; b++) {
            f->skel.rot[b].vx = f->from[b].vx + ((r3d_angle_diff(tgt[b].vx, f->from[b].vx) * w) >> 12);
            f->skel.rot[b].vy = f->from[b].vy + ((r3d_angle_diff(tgt[b].vy, f->from[b].vy) * w) >> 12);
            f->skel.rot[b].vz = f->from[b].vz + ((r3d_angle_diff(tgt[b].vz, f->from[b].vz) * w) >> 12);
        }
    } else {
        for (b = 0; b < NB; b++) f->skel.rot[b] = tgt[b];
    }
    skel_update(&f->skel);

    /* tiefster Punkt der Pose = Boden (y zeigt nach unten) */
    for (i = 0; i < 11; i++) {
        const BodyPoint *p = &f->ch->ground[i];
        const MATRIX *m = &f->skel.mat[p->bone];
        int y = ((m->m[1][0] * p->x + m->m[1][1] * p->y + m->m[1][2] * p->z) >> 12) + m->t[1];
        if (y > low) low = y;
    }
    f->pos.vy = (f->air >> 4) - low;
    f->pos.vx = f->fx >> 4;
    f->pos.vz = f->fz >> 4;
    f->sy = isin(f->yaw);
    f->cy = icos(f->yaw);
}

/* Weltposition eines Punktes am Koerper (nach fighter_pose) */
static void body_point(const Fighter *f, const BodyPoint *p, VECTOR *out)
{
    const MATRIX *m = &f->skel.mat[p->bone];
    int x = ((m->m[0][0] * p->x + m->m[0][1] * p->y + m->m[0][2] * p->z) >> 12) + m->t[0];
    int y = ((m->m[1][0] * p->x + m->m[1][1] * p->y + m->m[1][2] * p->z) >> 12) + m->t[1];
    int z = ((m->m[2][0] * p->x + m->m[2][1] * p->y + m->m[2][2] * p->z) >> 12) + m->t[2];
    out->vx = f->pos.vx + ((f->cy * x + f->sy * z) >> 12);
    out->vy = f->pos.vy + y;
    out->vz = f->pos.vz + ((f->cy * z - f->sy * x) >> 12);
}

/* ------------------------------------------------------------------ Treffer */

static void spark(const VECTOR *p, int blocked, int big)
{
    static int next;
    Spark *s = &sparks[next];
    next = (next + 1) & 3;
    s->p = *p;
    s->t = 1;
    s->blocked = blocked;
    s->big = big;
}

static void knockdown(Fighter *d, int dir, int push, int launch)
{
    fighter_set(d, d->hp <= 0 ? S_KO : S_DOWN, 5);
    d->kdir = dir;
    d->kv = (push * 3 * 256) / d->ch->weight;
    d->vy = launch ? -170 : -55;
    if (d->air == 0) d->air = -1;
    d->thud = 0;
    d->crouch = 0;
    d->rise = 56;
}

static void hit(Fighter *a, Fighter *d, const Move *m, int part, const VECTOR *at)
{
    int dir = angle_to(a, d), guard, blocked, counter, dmg;

    a->hitDone = 1;
    guard = (d->state == S_STAND || d->state == S_BLOCK) && (d->in & IN_BACK) && d->air == 0;
    /* stehend blockt man hohe und mittlere, geduckt hohe und tiefe Angriffe */
    blocked = guard && (d->crouch ? m->level != L_MID : m->level != L_LOW);
    if (blocked) {
        d->crouch = (d->in & IN_DOWN) != 0;
        fighter_set(d, S_BLOCK, 3);
        d->stun = m->blockstun;
        d->kdir = dir;
        d->kv = (m->push * 2 * 256) / d->ch->weight;
        spark(at, 1, 0);
        sound_fx(&sndBlock, 0x2800);
        hitstop = 4;
        return;
    }
    counter = d->state == S_ATTACK && (d->t >> 8) < moves[d->move].hitFrom;
    dmg = (m->damage * a->ch->power) >> 8;
    if (counter) {
        dmg = dmg * 5 / 4;
        a->counterShow = 50;
    }
    d->hp -= dmg;
    if (d->hp < 0) d->hp = 0;
    if (d->state != S_HIT) d->combo = d->comboDmg = 0;   /* neuer Treffer, keine Kombo */
    d->combo++;
    d->comboDmg += dmg;
    d->comboShow = 80;
    spark(at, 0, dmg >= 12);
    sound_fx(dmg >= 12 ? &sndSmash : &sndPunch, 0x3fff);
    hitstop = dmg >= 12 ? 7 : 4;
    shake = dmg >= 12 ? 6 : 3;
    if (d->hp == 0 || (m->flags & (MF_DOWN | MF_LAUNCH)) || d->air < -128) {
        knockdown(d, dir, m->push, (m->flags & MF_LAUNCH) != 0);
    } else {
        d->crouch = 0;
        fighter_set(d, S_HIT, 2);
        d->stun = m->hitstun;
        d->part = part;
        d->kdir = dir;
        d->kv = (m->push * 3 * 256) / d->ch->weight;
    }
}

/* Schlagpunkt des Angreifers gegen die Trefferkugeln des Gegners */
static void check_hit(Fighter *a)
{
    Fighter *d = a->op;
    const Move *m;
    const BodyPoint *lp;
    VECTOR s, c;
    int at, i;

    if (a->state != S_ATTACK || a->hitDone) return;
    m = &moves[a->move];
    if (m->flags & MF_NOHIT) return;
    at = a->t >> 8;
    if (at < m->hitFrom || at >= m->hitTo) return;
    if (d->state == S_DOWN || d->state == S_KO || d->state == S_THROWN) return;
    lp = &a->ch->limb[m->limb];
    body_point(a, lp, &s);
    for (i = 0; i < 7; i++) {
        const BodyPoint *h = &d->ch->hurt[i];
        int dx, dy, dz, r = h->r + lp->r;
        body_point(d, h, &c);
        dx = s.vx - c.vx;
        dy = s.vy - c.vy;
        dz = s.vz - c.vz;
        if (dx * dx + dy * dy + dz * dz < r * r) {
            hit(a, d, m, i, &s);
            return;
        }
    }
}

/* ------------------------------------------------------------------ Wurf */

static int can_grab(const Fighter *d)
{
    return (d->state == S_STAND || d->state == S_BLOCK || (d->state == S_ATTACK && d->move != MV_GRAB && d->move != MV_THROW))
           && !d->crouch && d->air == 0;
}

static void start_move(Fighter *f, int mv);

static void throw_logic(Fighter *f, int at)
{
    Fighter *o = f->op;
    int dmg;
    if (o->state != S_THROWN) return;
    /* den Gegner vor sich halten */
    o->fx = f->fx + ((isin(f->yaw) * (f->ch->radius + o->ch->radius + 4)) >> 8);
    o->fz = f->fz + ((icos(f->yaw) * (f->ch->radius + o->ch->radius + 4)) >> 8);
    o->yaw = (f->yaw + 2048) & 4095;
    /* befreien: Kreis gleich zu Beginn */
    if (at < 10 && (o->inPress & IN_T)) {
        fighter_set(f, S_HIT, 4);
        f->stun = 14; f->part = 1; f->kdir = (o->yaw); f->kv = 70;
        fighter_set(o, S_HIT, 4);
        o->stun = 14; o->part = 1; o->kdir = f->yaw; o->kv = 70;
        sound_fx(&sndBlock, 0x3fff);
        o->counterShow = -50;                      /* Anzeige "BEFREIT" */
        return;
    }
    if ((at >= 13 && f->step == 0) || (at >= 26 && f->step == 1)) {   /* zwei Kniestoesse */
        VECTOR p;
        f->step++;
        dmg = (3 * f->ch->power) >> 8;
        o->hp -= dmg;
        if (o->hp < 1) o->hp = 1;
        o->combo++;
        o->comboDmg += dmg;
        o->comboShow = 80;
        o->t = 0;                                  /* zusammenzucken */
        body_point(f, &f->ch->limb[PT_KNEE], &p);
        spark(&p, 0, 0);
        sound_fx(&sndPunch, 0x3fff);
        hitstop = 3;
        shake = 2;
    }
    if (at >= 38 && f->step == 2) {                 /* wegstossen */
        f->step++;
        dmg = (12 * f->ch->power) >> 8;
        o->hp -= dmg;
        if (o->hp < 0) o->hp = 0;
        o->combo++;
        o->comboDmg += dmg;
        o->comboShow = 80;
        sound_fx(&sndSmash, 0x3fff);
        shake = 6;
        hitstop = 6;
        knockdown(o, f->yaw, moves[MV_THROW].push, 0);
    }
}

/* ------------------------------------------------------------------ Logik eines Kaempfers */

static void start_move(Fighter *f, int mv)
{
    fighter_set(f, S_ATTACK, 3);
    f->move = mv;
    f->hitDone = 0;
    f->whoosh = 0;
    f->chainNext = -1;
    f->step = 0;
    f->serial++;
    f->walkDir = 0;
    if (f->air == 0) f->yaw = angle_to(f, f->op);   /* zum Gegner hin ausrichten, dann fest */
    if (moves[mv].flags & MF_HOP) {
        f->vy = -80;
        f->air = -1;
    }
}

/* gepufferte Angriffstaste + Richtung -> Angriff */
static int try_attack(Fighter *f)
{
    int b = f->buffer, in = f->in, mv;
    if (!b) return 0;
    if (b & IN_T) mv = MV_GRAB;
    else if (b & IN_P) mv = (in & IN_DOWN) ? MV_LOW : MV_JAB;
    else if (b & IN_K) mv = (in & IN_DOWN) ? MV_SWEEP : (in & IN_FWD) ? f->ch->special : (in & IN_BACK) ? MV_ROUND : MV_KICK;
    else mv = (in & IN_FWD) ? MV_UPPER : MV_HEAVY;
    f->buffer = 0;
    f->bufferT = 0;
    start_move(f, mv);
    return 1;
}

static void attack_logic(Fighter *f)
{
    const Move *m = &moves[f->move];
    int at = f->t >> 8;

    /* Schritt nach vorn bis zum Treffer */
    if (m->advance && at < m->hitTo) push_dir(f, f->yaw, (m->advance * f->ch->speed) / (m->hitTo * 16));
    /* Kombo: Folgetaste im Fenster -> naechster Angriff, sobald dieser vorbei ist */
    if (f->buffer && at >= m->chainFrom) {
        if (m->chainP >= 0 && (f->buffer & IN_P)) { f->chainNext = m->chainP; f->buffer = 0; }
        if (m->chainK >= 0 && (f->buffer & IN_K)) { f->chainNext = m->chainK; f->buffer = 0; }
    }
    if (f->chainNext >= 0 && at >= m->hitTo) {
        start_move(f, f->chainNext);
        return;
    }
    if (!f->whoosh && at >= m->hitFrom && !(m->flags & MF_NOHIT)) {
        f->whoosh = 1;
        sound_fx(&sndWhoosh, 0x2000);
    }
    if ((m->flags & MF_GRAB) && !f->hitDone && at >= m->hitFrom) {
        f->hitDone = 1;
        if (sep < f->ch->grabRange && can_grab(f->op)) {
            start_move(f, MV_THROW);
            fighter_set(f->op, S_THROWN, 4);
            f->op->combo = f->op->comboDmg = 0;
            f->op->kv = 0;
            f->op->walkDir = 0;
            sound_fx(&sndBlock, 0x2000);
            return;
        }
    }
    if (f->move == MV_THROW) throw_logic(f, at);
    if (f->state != S_ATTACK) return;
    if (m->flags & MF_AIR) {
        push_dir(f, f->yaw, f->jvx);
        if (f->landed) fighter_set(f, S_STAND, 5);
        return;
    }
    if (at >= move_length(m) && f->air == 0) {
        f->crouch = (m->flags & MF_LOWEND) && (f->in & IN_DOWN);
        fighter_set(f, S_STAND, 4);
    }
}

static void fighter_logic(Fighter *f)
{
    Fighter *o = f->op;
    int to = angle_to(f, o);

    if (f->blend > 0) f->blend--;
    f->t += f->state == S_ATTACK ? f->ch->speed : 256;
    if (f->comboShow) f->comboShow--;
    if (f->counterShow > 0) f->counterShow--;
    if (f->counterShow < 0) f->counterShow++;
    if (f->shownHp > f->hp && f->state != S_HIT && !hitstop) f->shownHp--;

    /* Angriffstaste merken (kurz vor Ende eines Angriffs gedrueckt = gleich danach) */
    if (f->inPress & IN_ATTACK) {
        f->buffer = f->inPress & IN_ATTACK;
        f->bufferT = 8;
    } else if (f->bufferT > 0 && --f->bufferT == 0) {
        f->buffer = 0;
    }

    /* Rueckstoss und Schwerkraft */
    if (f->kv) {
        push_dir(f, f->kdir, f->kv);
        f->kv = (f->kv * 13) >> 4;
        if (f->kv < 4) f->kv = 0;
    }
    f->landed = 0;
    if (f->air < 0 || f->vy < 0) {
        f->vy += GRAV;
        f->air += f->vy;
        if (f->air >= 0) {
            f->air = 0;
            f->vy = 0;
            f->landed = 1;
        }
    }

    switch (f->state) {
    case S_STAND:
        f->yaw = (f->yaw + r3d_angle_diff(to, f->yaw) / 3) & 4095;
        f->crouch = (f->in & IN_DOWN) != 0;
        f->blocking = (f->in & IN_BACK) && o->state == S_ATTACK && sep < 260;
        f->walkDir = 0;
        if (try_attack(f)) break;
        if ((f->in & IN_UP) && !f->crouch) {
            fighter_set(f, S_JUMP, 4);
            f->vy = -JUMP_V;
            f->air = -1;
            f->jvx = (f->in & IN_FWD) ? 45 : (f->in & IN_BACK) ? -45 : 0;
        } else if (f->inPress & (IN_SL | IN_SR)) {
            fighter_set(f, S_STEP, 3);
            f->stepDir = (f->inPress & IN_SL) ? 1 : -1;
        } else if (!f->crouch && (f->in & IN_FWD) && sep > f->ch->radius + o->ch->radius + 4) {
            push_dir(f, f->yaw, f->ch->walkF);
            f->walkDir = 1;
            f->walk += 150;
        } else if (!f->crouch && (f->in & IN_BACK)) {
            push_dir(f, f->yaw, -f->ch->walkB);
            f->walkDir = -1;
            f->walk -= 130;
        }
        break;
    case S_ATTACK:
        attack_logic(f);
        break;
    case S_HIT:
    case S_BLOCK:
        if ((f->t >> 8) >= f->stun && f->air == 0) {
            f->crouch = f->state == S_BLOCK && (f->in & IN_DOWN);
            fighter_set(f, S_STAND, 6);
        }
        break;
    case S_JUMP:
        push_dir(f, f->yaw, f->jvx);
        if (f->buffer & (IN_P | IN_K)) {
            f->buffer = 0;
            start_move(f, MV_JUMPKICK);
        } else if (f->landed) {
            fighter_set(f, S_STAND, 4);
        }
        break;
    case S_STEP:
        /* Seitschritt: quer zur Kamera, also um den Gegner herum */
        push_dir(f, camYaw, f->stepDir * ((isin(((f->t >> 8) * 2048) / 14) * 90) >> 12));
        f->yaw = (f->yaw + r3d_angle_diff(to, f->yaw) / 3) & 4095;
        if ((f->t >> 8) >= 14) fighter_set(f, S_STAND, 3);
        break;
    case S_DOWN:
    case S_KO:
        if (f->landed && !f->thud) {
            f->thud = 1;
            sound_fx(&sndThud, 0x3fff);
            shake = 3;
        }
        if (f->state == S_DOWN) {
            if ((f->t >> 8) > 30 && (f->inPress & (IN_ATTACK | IN_UP))) f->rise = (f->t >> 8) + 1;  /* schnell aufstehen */
            if ((f->t >> 8) >= f->rise + 26 && f->air == 0) fighter_set(f, S_STAND, 4);
        }
        break;
    default:
        break;
    }
}

/* Kaempfer nicht ineinander laufen lassen, im Steinkreis halten */
static void separate(void)
{
    Fighter *a = &F[0], *b = &F[1];
    int dx, dz, d, min, push, i;
    if (a->state != S_THROWN && b->state != S_THROWN && a->state != S_KO && b->state != S_KO
        && !((a->state == S_DOWN || b->state == S_DOWN) && (a->air < 0 || b->air < 0))) {
        dx = (b->fx - a->fx) >> 4;
        dz = (b->fz - a->fz) >> 4;
        d = SquareRoot0(dx * dx + dz * dz);
        min = a->ch->radius + b->ch->radius;
        if (d < min) {
            if (d < 1) { dx = 1; dz = 0; d = 1; }
            push = ((min - d) << 4) / 2;
            a->fx -= dx * push / d; a->fz -= dz * push / d;
            b->fx += dx * push / d; b->fz += dz * push / d;
        }
    }
    for (i = 0; i < 2; i++) {
        Fighter *f = &F[i];
        int x = f->fx >> 4, z = f->fz >> 4, r = SquareRoot0(x * x + z * z);
        if (r > ARENA_R) {
            f->fx = f->fx * ARENA_R / r;
            f->fz = f->fz * ARENA_R / r;
        }
        f->pos.vx = f->fx >> 4;
        f->pos.vz = f->fz >> 4;
    }
}

/* ================================================================== Eingabe und Computergegner */

/* Liegt der Gegner auf dem Bildschirm rechts? (mit etwas Hysterese) */
static void update_side(Fighter *f)
{
    int dx = (f->op->fx - f->fx) >> 4, dz = (f->op->fz - f->fz) >> 4;
    int d = (dx * icos(camYaw) - dz * isin(camYaw)) >> 12;   /* Abstand entlang "rechts" der Kamera */
    if (d > 20) f->right = 1;
    if (d < -20) f->right = 0;
}

static int human_input(int port, const Fighter *f)
{
    int in = 0;
    if (pad_held(port, PADLright)) in |= f->right ? IN_FWD : IN_BACK;
    if (pad_held(port, PADLleft))  in |= f->right ? IN_BACK : IN_FWD;
    if (pad_held(port, PADLup))    in |= IN_UP;
    if (pad_held(port, PADLdown))  in |= IN_DOWN;
    if (pad_held(port, PADRleft))  in |= IN_P;
    if (pad_held(port, PADRdown))  in |= IN_K;
    if (pad_held(port, PADRup))    in |= IN_H;
    if (pad_held(port, PADRright)) in |= IN_T;
    if (pad_held(port, PADL1))     in |= IN_SL;
    if (pad_held(port, PADR1))     in |= IN_SR;
    return in;
}

typedef struct { int wait, hold, holdT, blockT, blockDelay, blockLow, seen, seenThrow, combo, pressedFor; } Ai;
static Ai ai;
static const u_char aiBlock[3]  = { 25, 50, 75 };   /* % der Angriffe, die er zu blocken versucht */
static const u_char aiDelay[3]  = { 12, 7, 3 };     /* Reaktionszeit in Bildern                   */
static const u_char aiLow[3]    = { 30, 60, 85 };   /* % tiefe Angriffe richtig geduckt geblockt  */
static const u_char aiPause[3]  = { 40, 22, 10 };   /* Bilder zwischen eigenen Aktionen           */
static const u_char aiEscape[3] = { 5, 20, 40 };    /* % Wuerfe, aus denen er sich befreit         */

static int ai_input(Fighter *me)
{
    Fighter *op = me->op;
    int lv = difficulty, r;

    if (mode == M_TRAIN) {
        if (dummyMode == 0) return 0;
        if (dummyMode == 1) {                          /* blockt alles richtig */
            if (op->state != S_ATTACK) return 0;
            return IN_BACK | (moves[op->move].level == L_LOW ? IN_DOWN : 0);
        }
        lv = 1;
    }
    if (me->state == S_THROWN) {
        if (ai.seenThrow != op->serial) {
            ai.seenThrow = op->serial;
            if (rnd(100) < aiEscape[lv]) return IN_T;
        }
        return 0;
    }
    /* neuer Angriff des Gegners: blocken? (mit Reaktionszeit) */
    if (op->state == S_ATTACK && op->serial != ai.seen) {
        ai.seen = op->serial;
        if (sep < 260 && me->state != S_ATTACK && rnd(100) < aiBlock[lv]) {
            ai.blockDelay = aiDelay[lv];
            ai.blockT = move_length(&moves[op->move]) + 4;
            ai.blockLow = moves[op->move].level == L_LOW && rnd(100) < aiLow[lv];
            ai.combo = 0;
        }
    }
    if (ai.blockT > 0) {
        ai.blockT--;
        if (ai.blockDelay > 0) { ai.blockDelay--; return 0; }
        return IN_BACK | (ai.blockLow ? IN_DOWN : 0);
    }
    if (me->state == S_ATTACK) {                       /* Kombo weiterfuehren */
        const Move *m = &moves[me->move];
        if (ai.combo > 0 && ai.pressedFor != me->serial && (me->t >> 8) >= m->chainFrom) {
            ai.pressedFor = me->serial;
            ai.combo--;
            if (m->chainP >= 0) return IN_P;
            if (m->chainK >= 0) return IN_K;
        }
        return 0;
    }
    if (me->state == S_JUMP) return (sep < 170 && rnd(4) == 0) ? IN_K : 0;
    if (me->state == S_DOWN) return (lv == 2 && rnd(20) == 0) ? IN_P : 0;
    if (me->state != S_STAND) return 0;

    /* Schlag des Gegners ging ins Leere: bestrafen */
    if (lv > 0 && op->state == S_ATTACK && !op->hitDone && (op->t >> 8) >= moves[op->move].hitTo
        && sep < 110 && rnd(100) < 10 + lv * 20) {
        ai.wait = aiPause[lv];
        return rnd(2) ? IN_P : (IN_FWD | IN_H);
    }
    if (ai.holdT > 0) { ai.holdT--; return ai.hold; }
    if (ai.wait > 0) { ai.wait--; return sep > 230 ? IN_FWD : 0; }
    ai.wait = aiPause[lv] + rnd(aiPause[lv] + 1);
    r = rnd(100);
    if (sep > 210) {                                   /* weit weg: herankommen */
        if (r < 8) return IN_UP | IN_FWD;
        if (r < 14) return rnd(2) ? IN_SL : IN_SR;
        ai.hold = IN_FWD;
        ai.holdT = 20 + rnd(30);
        ai.wait = 0;
        return IN_FWD;
    }
    if (sep > 120) {                                   /* mittlere Distanz */
        if (r < 30) { ai.hold = IN_FWD; ai.holdT = 10 + rnd(15); return IN_FWD; }
        if (r < 45) return IN_FWD | IN_K;
        if (r < 55) return IN_H;
        if (r < 63) return IN_UP | IN_FWD;
        if (r < 73) return rnd(2) ? IN_SL : IN_SR;
        if (r < 85) return IN_K;
        ai.hold = IN_BACK; ai.holdT = 15; return IN_BACK;
    }
    if (sep < 100 && r < 14) return IN_T;               /* nah dran */
    if (r < 36) { ai.combo = rnd(3); return IN_P; }
    if (r < 50) return IN_K;
    if (r < 60) return IN_DOWN | IN_K;
    if (r < 67) return IN_DOWN | IN_P;
    if (r < 74) return IN_FWD | IN_H;
    if (r < 80) return IN_H;
    if (r < 86) return IN_BACK | IN_K;
    if (r < 92) return rnd(2) ? IN_SL : IN_SR;
    ai.hold = IN_BACK;
    ai.holdT = 12 + rnd(12);
    return IN_BACK;
}

/* ================================================================== Kampf */

static void fight_step(int control)
{
    int i;
    for (i = 0; i < 2; i++) {
        Fighter *f = &F[i];
        update_side(f);
        if (!control) f->in = 0;
        else if (i == 0) f->in = human_input(0, f);
        else f->in = mode == M_2P ? human_input(1, f) : ai_input(f);
        f->latch |= f->in & ~f->inOld;                  /* neu gedrueckte Tasten sammeln */
        f->inOld = f->in;
    }
    if (hitstop > 0) {                                  /* Trefferstopp: alles steht kurz still */
        hitstop--;
        return;
    }
    for (i = 0; i < 2; i++) {
        F[i].inPress = F[i].latch;
        F[i].latch = 0;
    }
    sep = distance(&F[0], &F[1]);
    fighter_logic(&F[0]);
    fighter_logic(&F[1]);
    fighter_pose(&F[0]);
    fighter_pose(&F[1]);
    check_hit(&F[0]);
    check_hit(&F[1]);
    separate();
    for (i = 0; i < 4; i++) if (sparks[i].t) sparks[i].t = sparks[i].t < 8 ? sparks[i].t + 1 : 0;
}

static void fighter_reset(Fighter *f, int side)
{
    int d = side ? 150 : -150, b;
    f->fx = (isin(AXIS0) * d) >> 8;
    f->fz = (icos(AXIS0) * d) >> 8;
    f->yaw = (AXIS0 + (side ? 2048 : 0)) & 4095;
    f->air = f->vy = f->kv = 0;
    f->state = S_STAND;
    f->t = 0;
    f->crouch = f->blocking = f->walkDir = 0;
    f->hp = f->shownHp = 100;
    f->combo = f->comboShow = f->counterShow = 0;
    f->in = f->inOld = f->inPress = f->latch = f->buffer = f->bufferT = 0;
    f->blend = 0;
    f->right = !side;
    for (b = 0; b < NB; b++) f->skel.rot[b].vx = f->skel.rot[b].vy = f->skel.rot[b].vz = 0;
    pose_set(f->skel.rot, P_GUARD);
    fighter_pose(f);
}

static void setup_fighter(int side, int who, int alt)
{
    static Mesh *const meshes[2][2] = { { &meshBrann, &meshBrann2 }, { &meshIlka, &meshIlka2 } };
    Fighter *f = &F[side];
    f->ch = &chars[who];
    f->mesh = meshes[who][alt];
    f->op = &F[side ^ 1];
    skel_init(&f->skel, f->mesh, f->ch->bones, NB);
    f->rounds = 0;
    fighter_reset(f, side);
}

static void round_setup(void)
{
    fighter_reset(&F[0], 0);
    fighter_reset(&F[1], 1);
    camYaw = (AXIS0 - 1024) & 4095;
    camDist = 420;
    camAtX = camAtZ = 0;
    timer = ROUND_TIME;
    hitstop = shake = slowmo = 0;
    ai.wait = 40;
    ai.blockT = ai.holdT = 0;
}

/* ================================================================== Arena */

#define SEG 24
static const short floorR[5] = { 0, 125, 250, 375, 500 };
static const short grassR[12] = { 500, 580, 680, 800, 950, 1130, 1350, 1620, 1950, 2400, 3000, 3700 };
static SVECTOR floorV[1 + 4 * SEG];
static PsmFace floorF[4 * SEG];
static SVECTOR grassV[12 * SEG];
static PsmFace grassF[11 * SEG];
static u_char  grassC[12 * SEG][3];

#define NSTONES 13
static struct { VECTOR p; SVECTOR r; } stones[NSTONES];

static int floor_u(int x) { return clampi(128 + x * 128 / 500, 0, 255); }
static int floor_v(int z) { return clampi(128 - z * 128 / 500, 0, 255); }

/* Boden aus Ringen: innen die Steinplatten (Textur aus Blender), aussen Gras mit Eckfarben */
static void build_arena(void)
{
    int r, s, i, n;
    floorV[0].vx = floorV[0].vy = floorV[0].vz = 0;
    for (r = 1; r < 5; r++)
        for (s = 0; s < SEG; s++) {
            SVECTOR *v = &floorV[1 + (r - 1) * SEG + s];
            int a = s * 4096 / SEG;
            v->vx = (isin(a) * floorR[r]) >> 12;
            v->vy = 0;
            v->vz = (icos(a) * floorR[r]) >> 12;
        }
    n = 0;
    for (s = 0; s < SEG; s++) {                         /* Mitte: Dreiecke */
        int b = 1 + s, c = 1 + (s + 1) % SEG;
        PsmFace *f = &floorF[n++];
        mesh_tri(f, 0, b, c, 128, 128, 128);
        mesh_face_uv(f, 128, 128, floor_u(floorV[b].vx), floor_v(floorV[b].vz), floor_u(floorV[c].vx), floor_v(floorV[c].vz),
                     0, 0, 110, 110, 100);
        f->col[0].cd |= PSM_DOUBLE;
    }
    for (r = 1; r < 4; r++)
        for (s = 0; s < SEG; s++) {
            int a = 1 + (r - 1) * SEG + s, b = 1 + (r - 1) * SEG + (s + 1) % SEG;
            int c = a + SEG, d = b + SEG;
            PsmFace *f = &floorF[n++];
            mesh_quad(f, a, b, c, d, 128, 128, 128);
            mesh_face_uv(f, floor_u(floorV[a].vx), floor_v(floorV[a].vz), floor_u(floorV[b].vx), floor_v(floorV[b].vz),
                         floor_u(floorV[c].vx), floor_v(floorV[c].vz), floor_u(floorV[d].vx), floor_v(floorV[d].vz), 110, 110, 100);
            f->col[0].cd |= PSM_DOUBLE;
        }
    mesh_init(&floorMesh, floorV, 1 + 4 * SEG, floorF, n);
    mesh_set_texture(&floorMesh, &floorTex);
    mesh_set_sort(&floorMesh, R3D_SORT_FAR, 0);

    /* Gras: Farbe am Rand der Bodentextur, nach aussen etwas trockener; der Nebel macht den Rest */
    for (r = 0; r < 12; r++)
        for (s = 0; s < SEG; s++) {
            i = r * SEG + s;
            n = (s * 4096 / SEG) + (r & 1) * (2048 / SEG);
            grassV[i].vx = (isin(n) * grassR[r]) >> 12;
            grassV[i].vy = 0;
            grassV[i].vz = (icos(n) * grassR[r]) >> 12;
            n = rnd(16) - 8 + (r > 2 ? rnd(10) - 5 : 0);
            grassC[i][0] = clampi(97 + n + r, 0, 255);
            grassC[i][1] = clampi(100 + n - r, 0, 255);
            grassC[i][2] = clampi(67 + n / 2, 0, 255);
        }
    n = 0;
    for (r = 0; r < 11; r++)
        for (s = 0; s < SEG; s++) {
            int a = r * SEG + s, b = r * SEG + (s + 1) % SEG, c = a + SEG, d = b + SEG;
            PsmFace *f = &grassF[n++];
            mesh_quad(f, a, b, c, d, 0, 0, 0);
            mesh_face_color(f, 0, grassC[a][0], grassC[a][1], grassC[a][2]);
            mesh_face_color(f, 1, grassC[b][0], grassC[b][1], grassC[b][2]);
            mesh_face_color(f, 2, grassC[c][0], grassC[c][1], grassC[c][2]);
            mesh_face_color(f, 3, grassC[d][0], grassC[d][1], grassC[d][2]);
            f->col[0].cd |= PSM_DOUBLE;
        }
    mesh_init(&grassMesh, grassV, 12 * SEG, grassF, n);
    mesh_set_sort(&grassMesh, R3D_SORT_FAR, 100);

    /* Menhire im Kreis um den Kampfplatz, zwei Luecken */
    for (i = 0; i < NSTONES; i++) {
        int a = i * 4096 / (NSTONES + 2) + rnd(120), d = 1060 + rnd(120);
        if (i >= 7) a += 2 * 4096 / (NSTONES + 2) / 2;
        stones[i].p.vx = (isin(a) * d) >> 12;
        stones[i].p.vy = 10;
        stones[i].p.vz = (icos(a) * d) >> 12;
        stones[i].r.vx = rnd(60) - 30;
        stones[i].r.vy = rnd(4096);
        stones[i].r.vz = rnd(60) - 30;
    }
}

static void draw_fighter(Fighter *f)
{
    MATRIX world;
    SVECTOR rot;
    VECTOR sh, hips;
    rot.vx = rot.vz = 0;
    rot.vy = f->yaw;
    r3d_object_matrix(&world, &f->pos, &rot);
    r3d_draw_mesh_bones(f->mesh, f->skel.mat, &world);
    body_point(f, &f->ch->hurt[2], &hips);
    sh.vx = hips.vx;
    sh.vy = 0;
    sh.vz = hips.vz;
    r3d_shadow(&sh, f->ch->radius + 8 + (f->air >> 7), 90);
}

static void draw_sparks(void)
{
    static const signed char dirs[8][3] = {
        {10, 0, 0}, {-10, 0, 0}, {0, 10, 0}, {0, -10, 0}, {7, 7, 0}, {-7, -7, 0}, {0, 7, 7}, {7, -7, -7}
    };
    int i, k;
    for (i = 0; i < 4; i++) {
        Spark *s = &sparks[i];
        int len, in, c;
        if (!s->t) continue;
        len = (s->big ? 5 : 3) * (s->t + 2);
        in = s->t * 2;
        c = 255 - s->t * 20;
        for (k = 0; k < 8; k++) {
            VECTOR a, b;
            a.vx = s->p.vx + dirs[k][0] * in / 10;
            a.vy = s->p.vy + dirs[k][1] * in / 10;
            a.vz = s->p.vz + dirs[k][2] * in / 10;
            b.vx = s->p.vx + dirs[k][0] * len / 10;
            b.vy = s->p.vy + dirs[k][1] * len / 10;
            b.vz = s->p.vz + dirs[k][2] * len / 10;
            if (s->blocked) r3d_line(&a, &b, c >> 1, c * 3 / 4, c);
            else r3d_line(&a, &b, c, c * 7 / 8, c >> 2);
        }
    }
}

static void draw_world(int fighters)
{
    VECTOR zero = {0, 0, 0};
    SVECTOR none = {0, 0, 0};
    int i;
    pano_draw(&sky);
    r3d_draw_mesh(&grassMesh, &zero, &none);
    r3d_draw_mesh(&floorMesh, &zero, &none);
    for (i = 0; i < NSTONES; i++) {
        int depth = r3d_view_depth(&stones[i].p);
        if (depth > 150) r3d_draw_mesh(&meshMenhir, &stones[i].p, &stones[i].r);
    }
    if (fighters) {
        draw_fighter(&F[0]);
        draw_fighter(&F[1]);
        draw_sparks();
    }
}

/* ================================================================== Kamera */

static void camera_look(int ex, int ey, int ez, int tx, int ty, int tz)
{
    VECTOR eye, at;
    int r = SquareRoot0(ex * ex + ez * ez);
    if (r > 1000) {                                    /* nicht hinter die Menhire */
        ex = ex * 1000 / r;
        ez = ez * 1000 / r;
    }
    eye.vx = ex; eye.vy = ey; eye.vz = ez;
    at.vx = tx; at.vy = ty; at.vz = tz;
    if (shake) {
        eye.vy += rnd(shake * 2 + 1) - shake;
        at.vx += rnd(shake * 2 + 1) - shake;
        at.vy += rnd(shake * 2 + 1) - shake;
    }
    r3d_camera_lookat(&eye, &at);
}

/* seitlich zur Kampflinie: Spieler 1 links, Spieler 2 rechts; weiter weg, wenn sie auseinander sind */
static void camera_fight(void)
{
    int dx = F[1].pos.vx - F[0].pos.vx, dz = F[1].pos.vz - F[0].pos.vz;
    int d = SquareRoot0(dx * dx + dz * dz);
    int want = (r3d_atan2(dx, dz) - 1024) & 4095;
    int dist = clampi(240 + d * 9 / 10, 330, 760);
    if (d > 20) camYaw = (camYaw + r3d_angle_diff(want, camYaw) / 10) & 4095;
    camDist += (dist - camDist) / 12;
    camAtX += ((F[0].pos.vx + F[1].pos.vx) / 2 - camAtX) / 6;
    camAtZ += ((F[0].pos.vz + F[1].pos.vz) / 2 - camAtZ) / 6;
    camera_look(camAtX - ((isin(camYaw) * camDist) >> 12), -150, camAtZ - ((icos(camYaw) * camDist) >> 12),
                camAtX, -100, camAtZ);
}

/* langsam um einen Punkt kreisen */
static void camera_orbit(int angle, int radius, int height, int cx, int cy, int cz)
{
    camera_look(cx - ((isin(angle) * radius) >> 12), height, cz - ((icos(angle) * radius) >> 12), cx, cy, cz);
}

/* ================================================================== Schrift und Anzeigen */

/*
 * Grosse Schrift aus dicken Strichen mit Farbverlauf und dunklem Rand. Jedes Zeichen ist eine
 * Liste von Strichen in einem Raster von 5 x 5 Punkten (0..4): "x0 y0 x1 y1", z. B. "0004" =
 * links von oben nach unten. Die schraegen Ecken geben der Schrift ihren gemeisselten Look.
 */
static const char *const fontAZ[26] = {
    "0401 0110 1030 3041 4144 0242",                  /* A */
    "0004 0030 3041 4132 0232 3243 4334 3404",        /* B */
    "4010 1001 0103 0314 1444",                       /* C */
    "0004 0030 3041 4143 4334 3404",                  /* D */
    "0004 0040 0232 0444",                            /* E */
    "0004 0040 0232",                                 /* F */
    "4010 1001 0103 0314 1444 4442 4222",             /* G */
    "0004 4044 0242",                                 /* H */
    "1030 2024 1434",                                 /* I */
    "4043 4334 3414 1403",                            /* J */
    "0004 0212 1240 1244",                            /* K */
    "0004 0444",                                      /* L */
    "0400 0022 2240 4044",                            /* M */
    "0400 0044 4440",                                 /* N */
    "1030 3041 4143 4334 3414 1403 0301 0110",        /* O */
    "0004 0030 3041 4132 3202",                       /* P */
    "1030 3041 4143 4334 3414 1403 0301 0110 2344",   /* Q */
    "0004 0030 3041 4132 3202 2244",                  /* R */
    "4010 1001 0112 1232 3243 4334 3404",             /* S */
    "0040 2024",                                      /* T */
    "0003 0314 1434 3443 4340",                       /* U */
    "0002 0224 2442 4240",                            /* V */
    "0004 0422 2244 4440",                            /* W */
    "0044 4004",                                      /* X */
    "0022 4022 2224",                                 /* Y */
    "0040 4004 0444",                                 /* Z */
};
static const char *const font09[10] = {
    "1030 3041 4143 4334 3414 1403 0301 0110 4103",   /* 0 */
    "1120 2024 1434",                                 /* 1 */
    "0110 1030 3041 4142 4204 0444",                  /* 2 */
    "0030 3041 4132 1232 3243 4334 3404",             /* 3 */
    "0002 0242 3034",                                 /* 4 */
    "4000 0002 0232 3243 4334 3404",                  /* 5 */
    "4010 1001 0103 0314 1434 3443 4332 3202",        /* 6 */
    "0040 4014",                                      /* 7 */
    "1030 3041 4132 3243 4334 3414 1403 0312 1201 0110 1232", /* 8 */
    "0434 3443 4341 4130 3010 1001 0112 1242",        /* 9 */
};

static const char *glyph(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return fontAZ[ch - 'A'];
    if (ch >= '0' && ch <= '9') return font09[ch - '0'];
    if (ch == '-') return "1232";
    return "";                               /* Leerzeichen */
}

typedef struct { int y0, h; u_char top[3], bottom[3]; } Grad;
static const Grad gradGold  = { 0, 0, { 255, 240, 160 }, { 210, 110, 30 } };
static const Grad gradWhite = { 0, 0, { 255, 255, 255 }, { 170, 180, 200 } };
static const Grad gradRed   = { 0, 0, { 255, 170, 120 }, { 200, 30, 20 } };
static const Grad gradBlue  = { 0, 0, { 190, 230, 255 }, { 40, 90, 200 } };
static const Grad gradDark  = { 0, 0, { 24, 14, 10 }, { 24, 14, 10 } };

static void grad_color(const Grad *g, int y, u_char *out)
{
    int w = g->h > 0 ? clampi(((y - g->y0) << 8) / g->h, 0, 256) : 0, k;
    for (k = 0; k < 3; k++) out[k] = g->top[k] + (((g->bottom[k] - g->top[k]) * w) >> 8);
}

/* dicke Linie als Viereck, an den Enden um die halbe Dicke verlaengert (Ecken schliessen sich) */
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
        if (*t == '.' || *t == '!') {
            int dx = *t == '.' ? th / 2 : w / 2;
            if (*t == '!') thick_line(x + dx, y, x + dx, y + h * 2 / 3, th, g, z);
            thick_line(x + dx, y + h - th / 2, x + dx, y + h - th / 2 + 1, th, g, z);
            x += (*t == '.' ? th : w) + w / 2;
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
    for (; *t; t++) n += (*t == '.' ? th : w) + w / 2;
    return n ? n - w / 2 : 0;
}

/* Text mittig um cx; zuerst der dunkle Rand (eine OT-Stufe weiter hinten), dann die Farbe */
static void big_text(const char *t, int cx, int y, int w, int h, int th, const Grad *g, int z)
{
    Grad gg = *g;
    int x = cx - big_width(t, w, th) / 2;
    gg.y0 = y;
    gg.h = h;
    big_glyphs(t, x, y, w, h, th + 4, &gradDark, z + 1);
    big_glyphs(t, x, y, w, h, th, &gg, z);
}

/* waagerechter Balken mit Verlauf von oben nach unten */
static void grad_rect(int x, int y, int w, int h, int r0, int g0, int b0, int r1, int g1, int b1, int z)
{
    POLY_G4 *p;
    if (w <= 0 || h <= 0) return;
    p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    if (!p) return;
    setPolyG4(p);
    setXY4(p, x, y, x + w, y, x, y + h, x + w, y + h);
    setRGB0(p, r0, g0, b0); setRGB1(p, r0, g0, b0);
    setRGB2(p, r1, g1, b1); setRGB3(p, r1, g1, b1);
    addPrim(gfx_ot() + z, p);
}

#define BAR_W 132
static void health_bar(const Fighter *f, int left)
{
    int x = left ? 160 - 12 - BAR_W : 172, hp = f->hp * BAR_W / 100, tr = f->shownHp * BAR_W / 100;
    int low = f->hp <= 25 && (frame & 16);
    gfx_rect(x - 2, 12, BAR_W + 4, 13, 20, 14, 10, 7);
    gfx_rect(x, 14, BAR_W, 9, 70, 30, 24, 6);
    if (left) {
        grad_rect(x + BAR_W - tr, 14, tr - hp, 9, 255, 120, 60, 170, 40, 20, 5);
        if (low) grad_rect(x + BAR_W - hp, 14, hp, 9, 255, 150, 110, 190, 50, 30, 5);
        else grad_rect(x + BAR_W - hp, 14, hp, 9, 255, 235, 120, 205, 135, 30, 5);
    } else {
        grad_rect(x + hp, 14, tr - hp, 9, 255, 120, 60, 170, 40, 20, 5);
        if (low) grad_rect(x, 14, hp, 9, 255, 150, 110, 190, 50, 30, 5);
        else grad_rect(x, 14, hp, 9, 255, 235, 120, 205, 135, 30, 5);
    }
}

static void round_marks(const Fighter *f, int left)
{
    int i;
    for (i = 0; i < 2; i++) {
        int x = left ? 160 - 12 - 8 - i * 10 : 172 + 2 + i * 10;
        gfx_rect(x - 1, 28, 8, 8, 20, 14, 10, 6);
        if (f->rounds > i) gfx_rect(x, 29, 6, 6, 255, 210, 80, 5);
        else gfx_rect(x, 29, 6, 6, 70, 60, 55, 5);
    }
}

static void draw_hud(void)
{
    int i;
    health_bar(&F[0], 1);
    health_bar(&F[1], 0);
    round_marks(&F[0], 1);
    round_marks(&F[1], 0);
    if (mode == M_TRAIN) {
        big_text("--", 160, 9, 8, 16, 3, &gradWhite, 2);
    } else {
        sprintf(text, "%d%d", (timer / 60 + (timer % 60 != 0)) / 10, (timer / 60 + (timer % 60 != 0)) % 10);
        big_text(text, 160, 9, 8, 16, 3, timer < 10 * 60 && (frame & 8) ? &gradRed : &gradWhite, 2);
    }
    FntPrint(sHud, "%s", two_cols(F[0].ch->name, F[1].ch->name, 37));
    for (i = 0; i < 2; i++) {
        const Fighter *f = &F[i], *o = &F[i ^ 1];
        int cx = i ? 262 : 58;
        if (o->comboShow && o->combo >= 2) {           /* Treffer, die der GEGNER einsteckt */
            sprintf(text, "%d TREFFER", o->combo);
            big_text(text, cx, 48, 7, 11, 2, &gradGold, 2);
            sprintf(text, "%d SCHADEN", o->comboDmg);
            big_text(text, cx, 64, 5, 8, 1, &gradWhite, 2);
        }
        if (f->counterShow > 0) big_text("KONTER", cx, 80, 7, 11, 2, &gradRed, 2);
        if (f->counterShow < 0) big_text("BEFREIT", cx, 80, 7, 11, 2, &gradBlue, 2);
    }
}

/* abdunkeln: jedes halbtransparente Schwarz halbiert die Helligkeit */
static void shade(int level)
{
    int i;
    for (i = 0; i < level; i++) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, 9);
}

/* ================================================================== Ablauf */

static const char *diffName[3] = { "LEICHT", "NORMAL", "SCHWER" };
static const char *dummyName[3] = { "STEHT", "BLOCKT", "KAEMPFT" };

static void to_title(void)
{
    set_game(G_TITLE);
    setup_fighter(0, 0, 0);
    setup_fighter(1, 1, 0);
    F[0].fx = -70 << 4; F[0].fz = 0;
    F[1].fx = 70 << 4;  F[1].fz = 0;
    F[0].yaw = 1024;
    F[1].yaw = 3072;
}

static void to_select(void)
{
    set_game(G_SELECT);
    picked[0] = picked[1] = 0;
    setup_fighter(0, 0, 0);
    setup_fighter(1, 1, 0);
}

static void start_match(void)
{
    int alt = pick[0] == pick[1];
    setup_fighter(0, pick[0], 0);
    setup_fighter(1, pick[1], alt);
    roundNo = 1;
    round_setup();
    set_game(mode == M_TRAIN ? G_ROUND : G_INTRO);
}

static void title_update(void)
{
    rnd(2);                         /* wie lange der Titel steht, bestimmt den Zufall */
    if (pad_repeat(0, PADLup)) { menuSel = (menuSel + 3) % 4; sound_fx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown)) { menuSel = (menuSel + 1) % 4; sound_fx(&sndMove, 0x2000); }
    if (menuSel == 3 && (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright) || pad_pressed(0, PADRdown))) {
        difficulty = (difficulty + (pad_pressed(0, PADLleft) ? 2 : 1)) % 3;
        sound_fx(&sndMove, 0x2000);
        return;
    }
    if (menuSel < 3 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
        mode = menuSel;
        sound_fx(&sndSelect, 0x3000);
        to_select();
    }
}

#define SUN_YAW 626            /* Blickrichtung zur Sonne (Panorama) */

/* Auswahl: beide Kaempfer nebeneinander vor der Kamera, der gewaehlte jubelt */
static void select_scene(void)
{
    int i, rx = icos(SUN_YAW), rz = -isin(SUN_YAW);
    for (i = 0; i < 2; i++) {
        Fighter *f = &F[i];
        int side = i ? 1 : -1;
        int hover = pick[0] == i || ((mode == M_2P || picked[1]) && pick[1] == i);
        f->fx = (rx * side * 80) >> 8;
        f->fz = (rz * side * 80) >> 8;
        f->yaw = (SUN_YAW + 2048 - side * 200) & 4095;
        if (f->state != (hover ? S_WIN : S_STAND)) fighter_set(f, hover ? S_WIN : S_STAND, 8);
        if (f->blend > 0) f->blend--;
        f->t += 256;
        fighter_pose(f);
    }
}

static void select_update(void)
{
    int p;
    for (p = 0; p < 2; p++) {
        int human = p == 0 || mode == M_2P;
        if (!human || picked[p]) continue;
        if (pad_pressed(p, PADLleft) || pad_pressed(p, PADLright)) {
            pick[p] ^= 1;
            sound_fx(&sndMove, 0x2000);
        }
        if (pad_pressed(p, PADRdown) || pad_pressed(p, PADstart)) {
            picked[p] = 1;
            gameT = 0;
            sound_fx(&sndSelect, 0x3000);
        }
    }
    if (picked[0] && !picked[1] && mode != M_2P) {
        pick[1] = rnd(100) < 65 ? pick[0] ^ 1 : pick[0];   /* der Computer waehlt */
        picked[1] = 1;
    }
    if (!picked[0] && pad_pressed(0, PADRright)) to_title();
    if (picked[0] && picked[1] && gameT > 50) start_match();
}

static void pause_update(void)
{
    if (pad_pressed(0, PADstart)) { game = pausedFrom; return; }
    if (pad_pressed(0, PADselect)) to_title();
    if (mode == M_TRAIN && pad_pressed(0, PADRdown)) dummyMode = (dummyMode + 1) % 3;
}

/* Rundenende: Sieger feststellen */
static void round_over(void)
{
    if (F[0].hp == F[1].hp) winner = -1;
    else winner = F[0].hp > F[1].hp ? 0 : 1;
    if (winner >= 0) F[winner].rounds++;
    else { F[0].rounds++; F[1].rounds++; }
}

static void fight_update(void)
{
    int i;
    if (game == G_FIGHT && pad_pressed(0, PADstart)) {
        pausedFrom = game;
        game = G_PAUSE;
        shake = 0;
        return;
    }
    if (shake && (frame & 1)) shake--;
    if (flash) flash--;

    switch (game) {
    case G_INTRO:
        fight_step(0);
        if (gameT > 150 || (gameT > 20 && pad_pressed(0, PADstart | PADRdown))) set_game(G_ROUND);
        break;
    case G_ROUND:
        if (gameT == 1) sound_fx(&sndGong, 0x3fff);
        fight_step(0);
        if (gameT >= (mode == M_TRAIN ? 30 : 100)) set_game(G_FIGHT);
        break;
    case G_FIGHT:
        fight_step(1);
        if (mode == M_TRAIN) {
            /* Training: nach einer Pause ohne Treffer wieder voll, kein K.O. */
            for (i = 0; i < 2; i++) {
                if (F[i].hp < 30) F[i].hp = 30;
                if (F[i].state == S_STAND && F[i].op->state == S_STAND && !F[i].comboShow) F[i].hp = F[i].shownHp = 100;
            }
            break;
        }
        if (timer > 0) timer--;
        if (F[0].hp == 0 || F[1].hp == 0) {
            round_over();
            slowmo = 80;
            flash = 6;
            sound_fx(&sndKo, 0x3fff);
            set_game(G_KO);
        } else if (timer == 0) {
            round_over();
            set_game(G_KO);
        }
        break;
    case G_KO:
        /* Zeitlupe: nur jedes zweite Bild weiterrechnen */
        if (slowmo) slowmo--;
        if (!slowmo || (gameT & 1)) fight_step(0);
        if (gameT > 110) {
            set_game(G_RESULT);
            for (i = 0; i < 2; i++) {
                Fighter *f = &F[i];
                if (f->state == S_KO) continue;
                fighter_set(f, winner == i ? S_WIN : S_LOSE, 10);
            }
        }
        break;
    case G_RESULT:
        fight_step(0);
        if (gameT > 170) {
            if (F[0].rounds >= 2 || F[1].rounds >= 2) set_game(G_MATCH);
            else {
                roundNo++;
                round_setup();
                set_game(G_ROUND);
            }
        }
        break;
    case G_MATCH:
        fight_step(0);
        if (gameT > 60 && (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown))) to_select();
        break;
    }
}

static void update(void)
{
    frame++;
    gameT++;
    switch (game) {
    case G_TITLE:
        fighter_pose(&F[0]);
        fighter_pose(&F[1]);
        title_update();
        break;
    case G_SELECT:
        select_scene();
        select_update();
        break;
    case G_PAUSE:
        pause_update();
        break;
    default:
        fight_update();
        break;
    }
}

/* ================================================================== Zeichnen */

static void draw_title(void)
{
    static const char *items[4] = { "1 SPIELER", "2 SPIELER", "TRAINING", "" };
    int i;
    camera_orbit((SUN_YAW + gameT * 3) & 4095, 520, -175, 0, -100, 0);
    draw_world(1);
    big_text("STEINKREIS", 160, 44, 20, 32, 5, &gradGold, 2);
    FntPrint(sMenu, "\n\n\n");
    for (i = 0; i < 4; i++) {
        if (i == 3) sprintf(text, "STUFE  < %s >", diffName[difficulty]);
        FntPrint(sMenu, "        %s %s\n\n", menuSel == i ? ">" : " ", i == 3 ? text : items[i]);
    }
    FntPrint(sMenu, "\n  STEUERKREUZ  WAEHLEN    X  OK");
    hud_panel(56, 132, 208, 96, 9);
}

static void draw_select(void)
{
    int i, x, fx = isin(SUN_YAW), fz = icos(SUN_YAW);
    camera_look(-((fx * 330) >> 12), -120, -((fz * 330) >> 12), 0, -105, 0);
    draw_world(1);
    big_text("KAEMPFER WAEHLEN", 160, 18, 10, 16, 3, &gradGold, 2);
    for (i = 0; i < 2; i++) {
        /* Marke ueber der Spalte des gewaehlten Kaempfers */
        if (i == 1 && mode != M_2P && !picked[1]) continue;
        x = pick[i] ? 250 : 70;
        if (pick[0] == pick[1]) x += i ? 22 : -22;
        big_text(i == 0 ? "1P" : (mode == M_2P ? "2P" : "CPU"), x, 162, 8, 12, 2,
                 picked[i] ? &gradGold : (i ? &gradBlue : &gradRed), 2);
    }
    FntPrint(sMenu, "\n\n\n\n\n\n\n\n\n %s\n", two_cols(chars[0].name, chars[1].name, 32));
    FntPrint(sMenu, " %s\n", two_cols(chars[0].title, chars[1].title, 32));
    FntPrint(sMenu, " %s\n", two_cols(chars[0].info1, chars[1].info1, 32));
    FntPrint(sMenu, " %s\n", two_cols(chars[0].info2, chars[1].info2, 32));
    hud_panel(16, 180, 288, 52, 9);
    FntPrint(sMenu, "\n   WAEHLEN: LINKS/RECHTS, X = OK");
}

static void draw_pause(void)
{
    shade(2);
    big_text("PAUSE", 160, 30, 14, 22, 4, &gradGold, 2);
    FntPrint(sMenu, " VIERECK      FAUST (2X, DANN X)\n");
    FntPrint(sMenu, " X            TRITT\n");
    FntPrint(sMenu, " DREIECK      HAMMERFAUST\n");
    FntPrint(sMenu, " VOR+DREIECK  AUFWAERTSHAKEN\n");
    FntPrint(sMenu, " RUNTER+VIER. TIEFER SCHLAG\n");
    FntPrint(sMenu, " RUNTER+X     FEGER\n");
    FntPrint(sMenu, " VOR+X        %s\n", F[0].ch->special == MV_CHARGE ? "SCHULTERSTOSS" : "SPRUNGKNIE");
    FntPrint(sMenu, " ZURUECK+X    DREHTRITT\n");
    FntPrint(sMenu, " KREIS        WURF / BEFREIEN\n");
    FntPrint(sMenu, " L1 / R1      SEITSCHRITT\n");
    FntPrint(sMenu, " ZURUECK      BLOCKEN\n\n");
    if (mode == M_TRAIN) FntPrint(sMenu, " X: GEGNER %s\n", dummyName[dummyMode]);
    FntPrint(sMenu, " START WEITER    SELECT TITEL");
}

static void draw_fight_text(void)
{
    const Fighter *w;
    switch (game) {
    case G_INTRO:
        big_text(F[0].ch->name, 160, 150, 14, 22, 4, &gradRed, 2);
        big_text("GEGEN", 160, 180, 7, 11, 2, &gradWhite, 2);
        big_text(F[1].ch->name, 160, 198, 14, 22, 4, &gradBlue, 2);
        break;
    case G_ROUND:
        if (mode == M_TRAIN) break;
        if (gameT < 64) {
            if (F[0].rounds == 1 && F[1].rounds == 1) sprintf(text, "LETZTE RUNDE");
            else sprintf(text, "RUNDE %d", roundNo);
            big_text(text, 160, 92, 16, 26, 4, &gradGold, 2);
        } else {
            big_text("KAMPF!", 160, 88, 20, 32, 5, &gradRed, 2);
        }
        break;
    case G_KO:
        if (F[0].hp == 0 && F[1].hp == 0) big_text("DOPPEL-K.O.", 160, 88, 16, 28, 5, &gradRed, 2);
        else if (F[0].hp == 0 || F[1].hp == 0) big_text("K.O.", 160, 84, 28, 40, 6, &gradRed, 2);
        else big_text("ZEIT!", 160, 88, 20, 32, 5, &gradGold, 2);
        break;
    case G_RESULT:
        if (gameT < 30) break;
        if (winner < 0) big_text("UNENTSCHIEDEN", 160, 180, 12, 20, 3, &gradWhite, 2);
        else {
            w = &F[winner];
            big_text(w->ch->name, 160, 172, 16, 24, 4, winner ? &gradBlue : &gradRed, 2);
            big_text("GEWINNT DIE RUNDE", 160, 204, 7, 11, 2, &gradWhite, 2);
        }
        break;
    case G_MATCH:
        if (F[0].rounds >= 2 && F[1].rounds >= 2) big_text("UNENTSCHIEDEN", 160, 172, 12, 20, 3, &gradWhite, 2);
        else {
            w = &F[F[0].rounds >= 2 ? 0 : 1];
            big_text("SIEGER", 160, 160, 9, 14, 3, &gradWhite, 2);
            big_text(w->ch->name, 160, 182, 20, 30, 5, &gradGold, 2);
        }
        if (gameT > 60 && (frame & 32)) FntPrint(sMenu, "\n\n\n\n\n\n\n\n\n\n\n\n\n            START: WEITER");
        break;
    }
}

static void draw(void)
{
    int g = game == G_PAUSE ? pausedFrom : game;
    switch (g) {
    case G_TITLE:
        draw_title();
        break;
    case G_SELECT:
        draw_select();
        break;
    default:
        if (g == G_INTRO) {
            int t = gameT > 150 ? 150 : gameT;
            camera_orbit((AXIS0 - 1024 - 1100 + t * 7) & 4095, 950 - t * 3, -260 + t / 2, 0, -100, 0);
        } else if (g == G_RESULT || g == G_MATCH) {
            const Fighter *w = &F[winner >= 0 ? winner : 0];
            if (g == G_MATCH) w = &F[F[0].rounds >= 2 ? 0 : 1];
            camera_orbit((camYaw + gameT * 4) & 4095, 300, -140, w->pos.vx, -110, w->pos.vz);
        } else {
            camera_fight();
        }
        draw_world(1);
        if (g != G_INTRO) draw_hud();
        draw_fight_text();
        if (flash) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 255, 255, 255, 9);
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

    mesh_load(&meshBrann, ASSET_BRANN);
    mesh_load(&meshBrann2, ASSET_BRANN2);
    mesh_load(&meshIlka, ASSET_ILKA);
    mesh_load(&meshIlka2, ASSET_ILKA2);
    mesh_load(&meshMenhir, ASSET_MENHIR);
    gfx_load_tim((u_long *)ASSET_FLOOR, &floorTex);

    /* Panorama: 2 Baender a 768 x 128, Horizont in Zeile 104; die Brennweite muss dazu passen */
    pano_init(&sky, (u_long *)ASSET_PANO, 2, 104);
    r3d_set_projection(pano_projection(&sky));
    pano_fill_colors(&sky, sky.top[0], sky.top[1], sky.top[2], 97, 100, 67);
    /* Dunst am Horizont des Panoramas als Nebelfarbe: der Grasring laeuft darin aus */
    r3d_set_fog(800, 3600, 72, 61, 55);
    r3d_set_draw_distance(4500);
    build_arena();

    sound_load_vag((u_char *)ASSET_WHOOSH, &sndWhoosh);
    sound_load_vag((u_char *)ASSET_PUNCH, &sndPunch);
    sound_load_vag((u_char *)ASSET_SMASH, &sndSmash);
    sound_load_vag((u_char *)ASSET_BLOCK, &sndBlock);
    sound_load_vag((u_char *)ASSET_THUD, &sndThud);
    sound_load_vag((u_char *)ASSET_GONG, &sndGong);
    sound_load_vag((u_char *)ASSET_KO, &sndKo);
    sound_load_vag((u_char *)ASSET_WIND, &sndWind);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_play(&sndWind, WIND_VOICE, 0x0c00);           /* als Schleife konvertiert */
    music_play(&song, 1);

    sHud = gfx_text_open(12, 26, 304, 8);
    sMenu = gfx_text_open(24, 112, 272, 120);

    to_title();
    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 fps */
        steps = gfx_frame_vblanks();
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
