/*
 * FAUSTREGEL - ein Beat'em up fuer die PlayStation (ps1lib, PSYQ und PSn00bSDK)
 *
 * Moewenhafen an der Nordsee, Sommer 1986. Die Bande "Die Kraehen" hat sich den Hafen, die alte
 * Markthalle und den Jahrmarkt auf der Sommerwiese genommen; ihr Anfuehrer Konrad Rabe kassiert
 * bei jeder Bude ab. Jule und Ben Hartmann, deren Eltern die Losbude betreiben, holen sich die
 * Stadt zurueck - Strasse fuer Strasse, nach der Faustregel: wer zuerst zuschlaegt ...
 *
 * Zeigt, wie ein Beat'em up aufgebaut ist:
 *   - drei Abschnitte als Streifen aus Feldern (stages.h, ein Feld = 2,56 m): Boden, Rueckwand
 *     und was dahinter liegt (Wasser, Wiese, ferne Silhouetten) entstehen beim Laden als Meshes
 *     in Kacheln, mit dem Licht der Laternen in den Eckfarben
 *   - die Kamera schaut von vorn auf die Strasse und bleibt in jeder Zone stehen, bis alle
 *     Gegner besiegt sind; dann zeigt ein Pfeil "LOS!" weiter
 *   - Kaempfer mit Bones und Posen: Schlagketten (Jule tritt, Ben boxt), Sprung mit
 *     Sprungangriff, Anlauf mit Angriff aus dem Lauf, Spezialangriff (kostet Leben), Greifen mit
 *     Knie oder Kopfstoss und Wurf (wer geworfen wird, reisst andere mit um)
 *   - Treffer mit Trefferstopp, Funken und Rucken; wer zu viel einsteckt, geht zu Boden und
 *     steht mit kurzer Unverwundbarkeit wieder auf
 *   - Angriffsmarken: hoechstens zwei Gegner greifen einen Spieler gleichzeitig an, die anderen
 *     warten im Halbkreis und lauern
 *   - Gegner mit eigenem Verhalten: Kraehen (flankieren), Spatzen (schnell, treten und weg),
 *     Elstern (werfen Flaschen), Raufbolde (schwer, greifen, rennen los); drei Endgegner
 *   - Kisten und Faesser zum Zerschlagen, darin Essen, Muenzen und das Gluecksschwein
 *   - zwei Spieler zusammen: mit START am zweiten Controller jederzeit einsteigen
 *   - Leben, Fortsetzungen, Punkte, Memory Card (erreichter Abschnitt und Bestwert)
 *
 * Bilder: tools/gen-assets/brawl-art.js, Modelle: models.js, Abschnitte: brawl-stages.js,
 * Musik und Geraeusche: brawl-sound.js.
 *
 * Steuerung: Steuerkreuz = laufen (zweimal kurz = rennen)   Viereck = schlagen (Kette)
 *            X = springen (in der Luft Viereck: Sprungangriff)   Dreieck = Spezialangriff
 *            in einen Gegner hineinlaufen = greifen, dann Viereck = Knie/Kopfstoss,
 *            Kreis oder Viereck mit Richtung weg = werfen     START = Pause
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
#include "ps1lib/card.h"
#include "assets.h"
#include "stages.h"

/* ================================================================== Hilfen */

#define ABS(a) ((a) < 0 ? -(a) : (a))
#define SGN(a) ((a) < 0 ? -1 : 1)
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define DEG(d) ((d) * 91 >> 3)              /* Grad -> 4096 pro Umdrehung */

static u_long rngState = 0x7a11c0deUL;

static int rnd(int n)
{
    rngState = rngState * 1103515245UL + 12345UL;
    return n > 0 ? (int)((rngState >> 16) % (u_long)n) : 0;
}

static int turn_to(int a, int b, int step)
{
    int d = r3d_angle_diff(b, a);
    if (d > step) d = step;
    if (d < -step) d = -step;
    return (a + d) & 4095;
}

/* ================================================================== Welt */

#define Z_FRONT  (-230)                     /* vorderer Rand der Strasse          */
#define Z_BACK   215                        /* hinterer Rand (vor der Rueckwand)  */
#define Z_WALL   256                        /* da steht die Rueckwand             */
#define HALF_W   280                        /* halbe Bildbreite am vorderen Rand der Strasse */
#define GRAVITY  1

/* Kamera: schraeg von vorn oben auf die Strasse, mit langer Brennweite (wenig Verzerrung
   zwischen vorn und hinten); die Bildmitte liegt am Fuss der Rueckwand */
#define CAM_Y    (-350)
#define CAM_Z    (-700)
#define LOOK_Y   0
#define LOOK_Z   Z_WALL
#define PROJ     320

/* halbe Bildbreite in der Tiefe z (hinten sieht man mehr von der Strasse als vorn) */
#define VIEW_HW(z) ((((long)(z) + 700) * 15 >> 5) + 60)

/* ================================================================== Skelette */

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js, mgFigure) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R,
       B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };

#if ASSET_JULE_BONES != 11 || ASSET_BEN_BONES != 11 || ASSET_KRAEHE_BONES != 11 || ASSET_KRAEHE2_BONES != 11 || \
    ASSET_SPATZ_BONES != 11 || ASSET_RAUFBOLD_BONES != 11 || ASSET_ELSTER_BONES != 11 || \
    ASSET_HINNERK_BONES != 11 || ASSET_PIT_BONES != 11 || ASSET_PAT_BONES != 11 || ASSET_RABE_BONES != 11
#error "Die Figuren brauchen die Bones in der Reihenfolge von enum B_..."
#endif

/* Kaempferarten: zuerst die beiden Spielerfiguren, dann die Gegner (Reihenfolge wie EK_ in stages.h) */
enum { FK_JULE, FK_BEN, FK_KRAEHE, FK_KRAEHE2, FK_SPATZ, FK_ELSTER, FK_RAUFBOLD, FK_HINNERK, FK_PIT, FK_PAT, FK_RABE, FK_COUNT };
#define FK_ENEMY(ek) ((ek) + FK_KRAEHE)

/* Gelenkpunkte in der Ruhepose (Modell: 1 m = 100, y nach oben negativ, vorne = +z) */
static const SkelBone juleBones[NB] = {
    { -1, { 0, -86, 0, 0 } }, { B_HIPS, { 0, -95, 0, 0 } }, { B_TORSO, { 0, -139, 0, 0 } },
    { B_TORSO, { -19, -131, 0, 0 } }, { B_UARM_L, { -19, -106, 0, 0 } }, { B_TORSO, { 19, -131, 0, 0 } }, { B_UARM_R, { 19, -106, 0, 0 } },
    { B_HIPS, { -9, -86, 0, 0 } }, { B_THIGH_L, { -9, -46, 0, 0 } }, { B_HIPS, { 9, -86, 0, 0 } }, { B_THIGH_R, { 9, -46, 0, 0 } },
};
static const SkelBone benBones[NB] = {
    { -1, { 0, -91, 0, 0 } }, { B_HIPS, { 0, -102, 0, 0 } }, { B_TORSO, { 0, -151, 0, 0 } },
    { B_TORSO, { -23, -142, 0, 0 } }, { B_UARM_L, { -23, -114, 0, 0 } }, { B_TORSO, { 23, -142, 0, 0 } }, { B_UARM_R, { 23, -114, 0, 0 } },
    { B_HIPS, { -10, -91, 0, 0 } }, { B_THIGH_L, { -10, -49, 0, 0 } }, { B_HIPS, { 10, -91, 0, 0 } }, { B_THIGH_R, { 10, -49, 0, 0 } },
};
static const SkelBone kraeheBones[NB] = {                /* auch Pit und Pat */
    { -1, { 0, -86, 0, 0 } }, { B_HIPS, { 0, -96, 0, 0 } }, { B_TORSO, { 0, -142, 0, 0 } },
    { B_TORSO, { -21, -134, 0, 0 } }, { B_UARM_L, { -21, -108, 0, 0 } }, { B_TORSO, { 21, -134, 0, 0 } }, { B_UARM_R, { 21, -108, 0, 0 } },
    { B_HIPS, { -10, -86, 0, 0 } }, { B_THIGH_L, { -10, -46, 0, 0 } }, { B_HIPS, { 10, -86, 0, 0 } }, { B_THIGH_R, { 10, -46, 0, 0 } },
};
static const SkelBone kraehe2Bones[NB] = {
    { -1, { 0, -88, 0, 0 } }, { B_HIPS, { 0, -98, 0, 0 } }, { B_TORSO, { 0, -145, 0, 0 } },
    { B_TORSO, { -21, -137, 0, 0 } }, { B_UARM_L, { -21, -110, 0, 0 } }, { B_TORSO, { 21, -137, 0, 0 } }, { B_UARM_R, { 21, -110, 0, 0 } },
    { B_HIPS, { -10, -88, 0, 0 } }, { B_THIGH_L, { -10, -47, 0, 0 } }, { B_HIPS, { 10, -88, 0, 0 } }, { B_THIGH_R, { 10, -47, 0, 0 } },
};
static const SkelBone spatzBones[NB] = {
    { -1, { 0, -77, 0, 0 } }, { B_HIPS, { 0, -86, 0, 0 } }, { B_TORSO, { 0, -128, 0, 0 } },
    { B_TORSO, { -19, -121, 0, 0 } }, { B_UARM_L, { -19, -97, 0, 0 } }, { B_TORSO, { 19, -121, 0, 0 } }, { B_UARM_R, { 19, -97, 0, 0 } },
    { B_HIPS, { -9, -77, 0, 0 } }, { B_THIGH_L, { -9, -41, 0, 0 } }, { B_HIPS, { 9, -77, 0, 0 } }, { B_THIGH_R, { 9, -41, 0, 0 } },
};
static const SkelBone elsterBones[NB] = {
    { -1, { 0, -87, 0, 0 } }, { B_HIPS, { 0, -96, 0, 0 } }, { B_TORSO, { 0, -139, 0, 0 } },
    { B_TORSO, { -18, -131, 0, 0 } }, { B_UARM_L, { -18, -106, 0, 0 } }, { B_TORSO, { 18, -131, 0, 0 } }, { B_UARM_R, { 18, -106, 0, 0 } },
    { B_HIPS, { -9, -87, 0, 0 } }, { B_THIGH_L, { -9, -47, 0, 0 } }, { B_HIPS, { 9, -87, 0, 0 } }, { B_THIGH_R, { 9, -47, 0, 0 } },
};
static const SkelBone raufboldBones[NB] = {
    { -1, { 0, -98, 0, 0 } }, { B_HIPS, { 0, -109, 0, 0 } }, { B_TORSO, { 0, -162, 0, 0 } },
    { B_TORSO, { -27, -153, 0, 0 } }, { B_UARM_L, { -27, -123, 0, 0 } }, { B_TORSO, { 27, -153, 0, 0 } }, { B_UARM_R, { 27, -123, 0, 0 } },
    { B_HIPS, { -13, -98, 0, 0 } }, { B_THIGH_L, { -13, -52, 0, 0 } }, { B_HIPS, { 13, -98, 0, 0 } }, { B_THIGH_R, { 13, -52, 0, 0 } },
};
static const SkelBone hinnerkBones[NB] = {
    { -1, { 0, -112, 0, 0 } }, { B_HIPS, { 0, -125, 0, 0 } }, { B_TORSO, { 0, -185, 0, 0 } },
    { B_TORSO, { -31, -174, 0, 0 } }, { B_UARM_L, { -31, -140, 0, 0 } }, { B_TORSO, { 31, -174, 0, 0 } }, { B_UARM_R, { 31, -140, 0, 0 } },
    { B_HIPS, { -14, -112, 0, 0 } }, { B_THIGH_L, { -14, -60, 0, 0 } }, { B_HIPS, { 14, -112, 0, 0 } }, { B_THIGH_R, { 14, -60, 0, 0 } },
};
static const SkelBone rabeBones[NB] = {
    { -1, { 0, -95, 0, 0 } }, { B_HIPS, { 0, -105, 0, 0 } }, { B_TORSO, { 0, -153, 0, 0 } },
    { B_TORSO, { -22, -145, 0, 0 } }, { B_UARM_L, { -22, -117, 0, 0 } }, { B_TORSO, { 22, -145, 0, 0 } }, { B_UARM_R, { 22, -117, 0, 0 } },
    { B_HIPS, { -10, -95, 0, 0 } }, { B_THIGH_L, { -10, -50, 0, 0 } }, { B_HIPS, { 10, -95, 0, 0 } }, { B_THIGH_R, { 10, -50, 0, 0 } },
};

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone (Drehfolge wie r3d_rot_matrix). Die
 * Figur schaut in der Ruhepose nach +z; im Spiel dreht sie sich zur Seite (nach rechts oder
 * links) und ein wenig zur Kamera. Der linke Arm ist dann der hintere (Fuehrhand), der rechte
 * der vordere (Schlaghand).
 *   x: Arme und Beine heben sich bei x > 0 nach vorn/oben, Unterarm und Schienbein knicken
 *      (Unterarm bei x > 0 nach vorn, Schienbein bei x < 0 nach hinten); Huefte, Rumpf und Kopf
 *      neigen sich bei x > 0 nach hinten.
 *   y: dreht nach rechts (zu +x) - am Rumpf bringt y > 0 die linke Schulter nach vorn.
 *   z: Arme und Beine zur Seite - links mit z > 0, rechts mit z < 0.
 */
enum { P_STAND, P_GUARD, P_WALK, P_RUN, P_JAB_A, P_JAB, P_CROSS, P_UPPER_A, P_UPPER, P_KNEEUP,
       P_KICK, P_HIKICK, P_ROUND, P_JUMP, P_JKICK, P_DIVE, P_SLIDE, P_SHOULDER, P_SPIN, P_POUND_A,
       P_POUND, P_HOLD, P_KNEE, P_HEAD_A, P_HEADBUTT, P_THROW_A, P_THROW, P_HELD, P_HURT, P_HURT2,
       P_FALL, P_DOWN, P_GETUP, P_BLOCK, P_TAUNT, P_BOTTLE_A, P_BOTTLE, P_SLAP, P_HAY_A, P_HAY,
       P_STOMP_A, P_CANE_A, P_CANE1, P_CANE2, P_CANE3, P_LEAP, P_SUMMON, P_WIN, NP };

static const short poses[NP][NB][3] = {
    /*              Huefte        Rumpf          Kopf          Oberarm l      Unterarm l   Oberarm r      Unterarm r    Oberschenkel l Schienbein l Oberschenkel r Schienbein r */
    /* STAND */    {{0, 0, 0},    {-2, 0, 0},    {0, 0, 0},    {4, 0, 6},     {14, 0, 0},  {4, 0, -6},    {14, 0, 0},   {2, 0, 3},    {-3, 0, 0},  {-2, 0, -3},   {-3, 0, 0}},
    /* GUARD */    {{0, 10, 0},   {-10, 24, 0},  {6, -28, 0},  {62, 0, 14},   {78, 0, 0},  {34, 0, -16},  {118, 0, 0},  {20, -8, 6},  {-26, 0, 0}, {-16, -8, -6}, {-20, 0, 0}},
    /* WALK */     {{0, 6, 0},    {-8, 16, 0},   {4, -20, 0},  {50, 0, 14},   {84, 0, 0},  {30, 0, -14},  {112, 0, 0},  {0, 0, 4},    {0, 0, 0},   {0, 0, -4},    {0, 0, 0}},
    /* RUN */      {{0, 0, 0},    {-26, 0, 0},   {16, 0, 0},   {-34, 0, 12},  {90, 0, 0},  {50, 0, -12},  {84, 0, 0},   {0, 0, 2},    {0, 0, 0},   {0, 0, -2},    {0, 0, 0}},
    /* JAB_A */    {{0, 14, 0},   {-10, 30, 0},  {6, -36, 0},  {46, 0, 16},   {108, 0, 0}, {34, 0, -16},  {118, 0, 0},  {22, -8, 6},  {-28, 0, 0}, {-18, -8, -6}, {-20, 0, 0}},
    /* JAB */      {{0, 18, 0},   {-14, 40, 0},  {8, -46, 0},  {90, -10, 2},  {6, 0, 0},   {36, 0, -16},  {120, 0, 0},  {26, -8, 6},  {-22, 0, 0}, {-20, -8, -6}, {-14, 0, 0}},
    /* CROSS */    {{0, -16, 0},  {-16, -36, 0}, {8, 44, 0},   {44, 0, 18},   {112, 0, 0}, {90, 12, -4},  {4, 0, 0},    {30, 14, 6},  {-30, 0, 0}, {-26, 14, -6}, {-8, 0, 0}},
    /* UPPER_A */  {{0, 10, 0},   {-30, 20, 0},  {20, -20, 0}, {56, 0, 16},   {96, 0, 0},  {-10, 0, -20}, {100, 0, 0},  {48, 0, 8},   {-64, 0, 0}, {10, 0, -8},   {-52, 0, 0}},
    /* UPPER */    {{0, -20, 0},  {12, -40, 0},  {-14, 40, 0}, {30, 0, 30},   {90, 0, 0},  {170, 20, -6}, {26, 0, 0},   {8, 14, 6},   {-8, 0, 0},  {-18, 14, -6}, {-24, 0, 0}},
    /* KNEEUP */   {{4, 20, 0},   {-10, 20, 0},  {6, -30, 0},  {58, 0, 24},   {84, 0, 0},  {30, 0, -30},  {110, 0, 0},  {-4, 0, 6},   {-10, 0, 0}, {96, 0, -4},   {-120, 0, 0}},
    /* KICK */     {{20, 20, 0},  {-24, 14, 0},  {10, -30, 0}, {50, 0, 30},   {80, 0, 0},  {20, 0, -40},  {90, 0, 0},   {-20, 0, 6},  {-8, 0, 0},  {74, 0, -4},   {-4, 0, 0}},
    /* HIKICK */   {{34, 24, 0},  {-30, 10, 0},  {14, -30, 0}, {40, 0, 40},   {70, 0, 0},  {10, 0, -50},  {70, 0, 0},   {-34, 0, 6},  {-6, 0, 0},  {106, 0, -6},  {-2, 0, 0}},
    /* ROUND */    {{36, 10, 0},  {-30, 30, 0},  {14, -40, 0}, {30, 0, 60},   {40, 0, 0},  {20, 0, -50},  {40, 0, 0},   {-36, 0, 6},  {-4, 0, 0},  {116, 0, -4},  {-2, 0, 0}},
    /* JUMP */     {{0, 0, 0},    {-14, 10, 0},  {8, -10, 0},  {60, 0, 20},   {90, 0, 0},  {50, 0, -20},  {100, 0, 0},  {80, 0, 6},   {-110, 0, 0},{60, 0, -6},   {-90, 0, 0}},
    /* JKICK */    {{24, 10, 0},  {-20, 10, 0},  {10, -20, 0}, {40, 0, 40},   {60, 0, 0},  {20, 0, -40},  {80, 0, 0},   {70, 0, 6},   {-120, 0, 0},{66, 0, -4},   {0, 0, 0}},
    /* DIVE */     {{-30, 0, 0},  {-20, 0, 0},   {30, 0, 0},   {120, 0, 10},  {10, 0, 0},  {120, 0, -10}, {10, 0, 0},   {-20, 0, 6},  {-60, 0, 0}, {-30, 0, -6},  {-50, 0, 0}},
    /* SLIDE */    {{70, 0, 0},   {-40, 0, 0},   {-10, 0, 0},  {-30, 0, 30},  {30, 0, 0},  {-40, 0, -30}, {30, 0, 0},   {10, 0, 6},   {-80, 0, 0}, {16, 0, -4},   {0, 0, 0}},
    /* SHOULDER */ {{0, 20, 0},   {-44, 40, 0},  {30, -40, 0}, {20, 0, 10},   {120, 0, 0}, {10, 0, -10},  {120, 0, 0},  {40, 0, 6},   {-50, 0, 0}, {-30, 0, -6},  {-20, 0, 0}},
    /* SPIN */     {{16, 0, 0},   {-14, 0, 0},   {6, 0, 0},    {40, 0, 80},   {10, 0, 0},  {40, 0, -80},  {10, 0, 0},   {-16, 0, 6},  {-10, 0, 0}, {96, 0, -6},   {0, 0, 0}},
    /* POUND_A */  {{0, 0, 0},    {16, 0, 0},    {-6, 0, 0},   {168, 0, 14},  {30, 0, 0},  {168, 0, -14}, {30, 0, 0},   {8, 0, 10},   {-10, 0, 0}, {8, 0, -10},   {-10, 0, 0}},
    /* POUND */    {{0, 0, 0},    {-60, 0, 0},   {30, 0, 0},   {60, 0, 12},   {-10, 0, 0}, {60, 0, -12},  {-10, 0, 0},  {80, 0, 14},  {-100, 0, 0},{20, 0, -14},  {-90, 0, 0}},
    /* HOLD */     {{0, 0, 0},    {-12, 0, 0},   {6, 0, 0},    {76, 0, -6},   {40, 0, 0},  {76, 0, 6},    {40, 0, 0},   {16, 0, 6},   {-20, 0, 0}, {-12, 0, -6},  {-16, 0, 0}},
    /* KNEE */     {{0, 0, 0},    {-22, 0, 0},   {12, 0, 0},   {66, 0, -6},   {50, 0, 0},  {66, 0, 6},    {50, 0, 0},   {-6, 0, 6},   {-10, 0, 0}, {104, 0, -6},  {-110, 0, 0}},
    /* HEAD_A */   {{0, 0, 0},    {18, 0, 0},    {24, 0, 0},   {76, 0, -6},   {40, 0, 0},  {76, 0, 6},    {40, 0, 0},   {10, 0, 6},   {-12, 0, 0}, {-8, 0, -6},   {-10, 0, 0}},
    /* HEADBUTT */ {{0, 0, 0},    {-30, 0, 0},   {-30, 0, 0},  {66, 0, -6},   {50, 0, 0},  {66, 0, 6},    {50, 0, 0},   {24, 0, 6},   {-30, 0, 0}, {-18, 0, -6},  {-20, 0, 0}},
    /* THROW_A */  {{0, -30, 0},  {20, -40, 0},  {10, 40, 0},  {110, 0, 20},  {30, 0, 0},  {110, 0, -20}, {30, 0, 0},   {20, 0, 8},   {-30, 0, 0}, {-10, 0, -8},  {-30, 0, 0}},
    /* THROW */    {{0, 30, 0},   {-34, 40, 0},  {20, -30, 0}, {140, 0, 30},  {10, 0, 0},  {140, 0, -30}, {10, 0, 0},   {36, 0, 6},   {-40, 0, 0}, {-30, 0, -6},  {-10, 0, 0}},
    /* HELD */     {{-6, 0, 0},   {-20, 0, 0},   {-24, 0, 0},  {-10, 0, 24},  {30, 0, 0},  {-10, 0, -24}, {30, 0, 0},   {10, 0, 4},   {-20, 0, 0}, {6, 0, -4},    {-24, 0, 0}},
    /* HURT */     {{0, 0, 0},    {24, 0, 0},    {24, 0, 0},   {30, 0, 36},   {30, 0, 0},  {30, 0, -36},  {30, 0, 0},   {-10, 0, 4},  {0, 0, 0},   {14, 0, -4},   {-24, 0, 0}},
    /* HURT2 */    {{0, 0, 0},    {-44, 0, 0},   {-10, 0, 0},  {20, 0, 20},   {60, 0, 0},  {20, 0, -20},  {60, 0, 0},   {20, 0, 6},   {-30, 0, 0}, {10, 0, -6},   {-24, 0, 0}},
    /* FALL */     {{60, 0, 0},   {20, 0, 0},    {10, 0, 0},   {150, 0, 30},  {20, 0, 0},  {140, 0, -30}, {20, 0, 0},   {40, 0, 10},  {-40, 0, 0}, {20, 0, -10},  {-60, 0, 0}},
    /* DOWN */     {{86, 0, 0},   {4, 0, 0},     {-6, 30, 0},  {-70, 0, 40},  {20, 0, 0},  {-84, 0, -30}, {30, 0, 0},   {-4, 0, 10},  {-10, 0, 0}, {20, 0, -8},   {-40, 0, 0}},
    /* GETUP */    {{0, 0, 0},    {-30, 0, 0},   {16, 0, 0},   {20, 0, 20},   {40, 0, 0},  {40, 0, -10},  {30, 0, 0},   {80, 0, 6},   {-90, 0, 0}, {-10, 0, -6},  {-110, 0, 0}},
    /* BLOCK */    {{0, 0, 0},    {-6, 0, 0},    {-10, 0, 0},  {80, 0, -20},  {120, 0, 0}, {86, 0, 20},   {110, 0, 0},  {18, 0, 6},   {-24, 0, 0}, {-14, 0, -6},  {-18, 0, 0}},
    /* TAUNT */    {{0, 0, 0},    {10, 0, 0},    {10, 0, 0},   {40, 0, 70},   {60, 0, 0},  {40, 0, -70},  {60, 0, 0},   {6, 0, 10},   {-6, 0, 0},  {-6, 0, -10},  {-6, 0, 0}},
    /* BOTTLE_A */ {{0, -20, 0},  {20, -40, 0},  {-10, 40, 0}, {60, 0, 30},   {40, 0, 0},  {170, 0, -10}, {60, 0, 0},   {20, 0, 6},   {-20, 0, 0}, {-20, 0, -6},  {-10, 0, 0}},
    /* BOTTLE */   {{0, 20, 0},   {-30, 30, 0},  {10, -30, 0}, {20, 0, 30},   {40, 0, 0},  {70, 0, -6},   {0, 0, 0},    {30, 0, 6},   {-30, 0, 0}, {-24, 0, -6},  {-10, 0, 0}},
    /* SLAP */     {{0, 30, 0},   {-10, 50, 0},  {6, -40, 0},  {20, 0, 30},   {40, 0, 0},  {80, 60, -30}, {20, 0, 0},   {20, 0, 6},   {-20, 0, 0}, {-14, 0, -6},  {-16, 0, 0}},
    /* HAY_A */    {{0, -24, 0},  {6, -50, 0},   {0, 40, 0},   {60, 0, 20},   {70, 0, 0},  {40, -30, -80},{70, 0, 0},   {20, 0, 8},   {-20, 0, 0}, {-20, 0, -8},  {-20, 0, 0}},
    /* HAY */      {{0, 24, 0},   {-24, 50, 0},  {12, -40, 0}, {30, 0, 30},   {70, 0, 0},  {96, 40, -20}, {20, 0, 0},   {34, 0, 8},   {-30, 0, 0}, {-30, 0, -8},  {-6, 0, 0}},
    /* STOMP_A */  {{0, 0, 0},    {10, 0, 0},    {10, 0, 0},   {120, 0, 50},  {40, 0, 0},  {120, 0, -50}, {40, 0, 0},   {-4, 0, 6},   {-4, 0, 0},  {100, 0, -8},  {-100, 0, 0}},
    /* CANE_A */   {{0, -10, 0},  {16, -20, 0},  {-6, 20, 0},  {50, 0, 20},   {70, 0, 0},  {170, 0, -10}, {30, 0, 0},   {16, 0, 6},   {-18, 0, 0}, {-14, 0, -6},  {-16, 0, 0}},
    /* CANE1 */    {{0, 10, 0},   {-30, 20, 0},  {20, -20, 0}, {40, 0, 20},   {60, 0, 0},  {70, 0, -6},   {-10, 0, 0},  {34, 0, 6},   {-36, 0, 0}, {-26, 0, -6},  {-10, 0, 0}},
    /* CANE2 */    {{0, 30, 0},   {-14, 50, 0},  {6, -50, 0},  {30, 0, 30},   {60, 0, 0},  {86, -70, -20},{10, 0, 0},   {20, 0, 6},   {-20, 0, 0}, {-16, 0, -6},  {-16, 0, 0}},
    /* CANE3 */    {{0, -20, 0},  {-20, -30, 0}, {12, 30, 0},  {30, 0, 30},   {50, 0, 0},  {90, 0, 0},    {0, 0, 0},    {36, 0, 6},   {-34, 0, 0}, {-30, 0, -6},  {-6, 0, 0}},
    /* LEAP */     {{0, 0, 0},    {10, 0, 0},    {-10, 0, 0},  {90, 0, 40},   {40, 0, 0},  {176, 0, -6},  {20, 0, 0},   {70, 0, 6},   {-100, 0, 0},{40, 0, -6},   {-80, 0, 0}},
    /* SUMMON */   {{0, 0, 0},    {14, 0, 0},    {24, 0, 0},   {170, 0, 20},  {10, 0, 0},  {10, 0, -20},  {10, 0, 0},   {8, 0, 8},    {-8, 0, 0},  {-8, 0, -8},   {-8, 0, 0}},
    /* WIN */      {{0, 0, 0},    {6, 0, 0},     {12, 0, 0},   {20, 0, 20},   {60, 0, 0},  {172, 0, -10}, {20, 0, 0},   {6, 0, 6},    {-6, 0, 0},  {-6, 0, -6},   {-6, 0, 0}},
};
/* so weit sinkt die Huefte in der Pose (Hocke, Ausfallschritt, liegend) */
static const short poseDrop[NP] = {
    0, 6, 4, 6, 6, 8, 8, 24, 0, 2, 6, 4, 6, 0, 0, 0, 56, 10, 4, 0,
    34, 4, 4, 2, 6, 4, 8, 0, 2, 8, 0, 74, 38, 4, 0, 2, 6, 4, 4, 8,
    0, 2, 8, 4, 8, 0, 0, 0 };

/* Gehen: vier Schritte, nur die Beine (Oberschenkel l, Schienbein l, Oberschenkel r, Schienbein r) */
static const short walkLegs[4][4] = { { 26, -8, -20, -30 }, { -2, -12, 22, -54 }, { -20, -30, 26, -8 }, { 22, -54, -2, -12 } };

static void pose_set(SVECTOR *out, int p)
{
    int i;
    for (i = 0; i < NB; i++) {
        out[i].vx = DEG(poses[p][i][0]);
        out[i].vy = DEG(poses[p][i][1]);
        out[i].vz = DEG(poses[p][i][2]);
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
}

/* rot[] laeuft mit rate (4096 = sofort) auf tgt[] zu */
static void pose_ease(SVECTOR *rot, const SVECTOR *tgt, int rate)
{
    int i;
    for (i = 0; i < NB; i++) {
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

static GfxTexture texStage[ST_COUNT], texHud, texFx, texLogo;
static Mesh meshFig[FK_COUNT], meshProp[PK_COUNT], meshItem[IT_COUNT];
static Mesh meshGondola, meshWheelLegs, meshBottle, meshSplinter;
static SoundSample sndSwing, sndKick, sndHit, sndHitHeavy, sndBlock, sndFall, sndJump, sndLand, sndGrab, sndThrow;
static SoundSample sndWood, sndDrum, sndGlass, sndEat, sndCoin, sndLife, sndGo, sndHurt, sndKo, sndBoss, sndStomp;
static SoundSample sndCrow, sndSpecial, sndMove, sndSelect;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackStage[ST_COUNT] = { XATRACK_KAI, XATRACK_MARKT, XATRACK_RUMMEL };
static const XaTrack trackBoss = XATRACK_BOSS;

static const Stage *stg;                    /* der aktuelle Abschnitt (stages.h) */
static int stageNo;                         /* 0 Hafen, 1 Markthalle, 2 Jahrmarkt */
static long stageLen;                       /* Laenge in Einheiten */
static int frame, hitstop, shake;

/* ================================================================== Licht */

#define MAXLIGHT 48
typedef struct { long x, y, z; short r, cr, cg, cb; } Light;
static Light lights[MAXLIGHT];
static int nlights;

static void light_add(long x, long y, long z, int r, int cr, int cg, int cb)
{
    Light *l;
    if (nlights >= MAXLIGHT) return;
    l = &lights[nlights++];
    l->x = x; l->y = y; l->z = z;
    l->r = r; l->cr = cr; l->cg = cg; l->cb = cb;
}

/* Licht an einem Punkt: Grundlicht des Abschnitts plus alle Lampen in Reichweite (128 = Textur
   unveraendert) */
static void light_at(long x, long y, long z, u_char *out)
{
    int i, r = stg->amb[0], g = stg->amb[1], b = stg->amb[2];
    for (i = 0; i < nlights; i++) {
        const Light *l = &lights[i];
        long dx = x - l->x, dy = (y - l->y) >> 1, dz = z - l->z, d, k;          /* Lampen leuchten nach unten weiter */
        if (ABS(dx) >= l->r || ABS(dz) >= l->r || ABS(dy) >= l->r) continue;
        d = (dx * dx + dy * dy + dz * dz) / l->r;
        if (d >= l->r) continue;
        k = ((l->r - d) << 8) / l->r;                       /* 256 direkt an der Lampe */
        r += (l->cr * k) >> 9;
        g += (l->cg * k) >> 9;
        b += (l->cb * k) >> 9;
    }
    out[0] = (u_char)CLAMP(r, 0, 255);
    out[1] = (u_char)CLAMP(g, 0, 255);
    out[2] = (u_char)CLAMP(b, 0, 255);
}

/* Helligkeit 0..255 am Boden (fuer das Abdunkeln der Figuren) */
static int lum_at(long x, long z)
{
    u_char c[3];
    light_at(x, -100, z, c);
    return (c[0] * 5 + c[1] * 9 + c[2] * 2) >> 4;
}

/* ================================================================== Strasse bauen */

/* Felder der Rueckwand: offen (Wasser, Zaun) oder Wand; Tueren */
static int back_open(int c) { return c == 'w' || c == 'O'; }
static int back_door(int c) { return c == 'G' || c == 'S' || c == 'A' || c == 'T'; }

static int seg_back(int i)
{
    if (i < 0) i = 0;
    if (i >= stg->nseg) i = stg->nseg - 1;
    return stg->back[i];
}

static int seg_floor(int i)
{
    if (i < 0) i = 0;
    if (i >= stg->nseg) i = stg->nseg - 1;
    return stg->floor[i];
}

/* Kacheln in den Atlanten (brawl-art.js): 64 x 64, vier je Zeile */
enum { TH_COBBLE, TH_PLANKS, TH_WATER, TH_KERB, TH_BRICK, TH_LOFT, TH_GATE, TH_POSTER, TH_GRAFFITI };
enum { TL_FLOOR, TL_DRAIN, TL_WALL, TL_WALL2, TL_WINDOW, TL_SHUTTER, TL_SIGN1, TL_SIGN2, TL_ARCH, TL_ARCHTOP };
enum { TJ_SAWDUST, TJ_GRASS, TJ_FENCE, TJ_BOOTH, TJ_AWNING, TJ_TENT, TJ_TENTTOP, TJ_GALLERY, TJ_LOSE };

static int floor_tex(int c, int i, int k)
{
    switch (c) {
    case 'p': return TH_PLANKS;
    case 'm': return (i % 5 == 2 && k == 2) ? TL_DRAIN : TL_FLOOR;
    case 's': return TJ_SAWDUST;
    }
    return TH_COBBLE;
}

/* Textur der Rueckwand: unten (upper = 0) und oben; i waehlt Abwandlungen */
static int wall_tex(int c, int upper, int i)
{
    switch (c) {
    case 'H': return upper ? (i % 3 == 1 ? TH_LOFT : TH_BRICK) : TH_BRICK;
    case 'G': return upper ? TH_LOFT : TH_GATE;
    case 'P': return upper ? TH_BRICK : (i & 1 ? TH_POSTER : TH_GRAFFITI);
    case 'M': return upper ? TL_WINDOW : (i % 4 == 2 ? TL_WALL2 : TL_WALL);
    case 'S': return upper ? (i & 1 ? TL_SIGN2 : TL_SIGN1) : TL_SHUTTER;
    case 'A': return upper ? TL_ARCHTOP : TL_ARCH;
    case 'B': return upper ? (i & 1 ? TJ_LOSE : TJ_AWNING) : (i & 1 ? TJ_GALLERY : TJ_BOOTH);
    case 'T': return upper ? TJ_TENTTOP : TJ_TENT;
    }
    return 0;
}

#define MAXSEG   52                         /* Felder eines Abschnitts + Rand                */
#define CHUNK    4                          /* Felder je Kachel                               */
#define NCHUNK   ((MAXSEG + 8 + CHUNK - 1) / CHUNK)
#define POOLV    2600
#define POOLF    1400
#define EXTRA    3                          /* so viele Felder werden links und rechts angebaut */

typedef struct { Mesh floor, wall; long x0; short used, pad; } Chunk;
static Chunk chunks[NCHUNK];
static int nchunks;
static Mesh meshFar, meshSky;               /* fernes Wasser/Wiese und Silhouetten */
static int haveFar, haveSky;

static SVECTOR poolV[POOLV];
static PsmFace poolF[POOLF];
static int nPoolV, nPoolF;
static SVECTOR *bv;
static PsmFace *bf;
static int bnv, bnf, bfull;
static long bcx;                            /* Mitte der Kachel in x (Vertices relativ dazu) */

static void mesh_begin(long cx)
{
    bv = &poolV[nPoolV];
    bf = &poolF[nPoolF];
    bnv = bnf = 0;
    bcx = cx;
}

/* Punkt (Weltkoordinaten) - gleiche Punkte werden geteilt */
static int vtx(long x, long y, long z)
{
    int i;
    short vx = (short)(x - bcx), vy = (short)y, vz = (short)z;
    for (i = bnv - 1; i >= 0 && i >= bnv - 64; i--)
        if (bv[i].vx == vx && bv[i].vy == vy && bv[i].vz == vz) return i;
    if (nPoolV + bnv >= POOLV) { bfull = 1; return 0; }
    bv[bnv].vx = vx;
    bv[bnv].vy = vy;
    bv[bnv].vz = vz;
    bv[bnv].pad = 0;
    return bnv++;
}

/* Viereck aus vier Weltpunkten (oben links, oben rechts, unten links, unten rechts von der
   sichtbaren Seite), Kachel tex mit dem Ausschnitt v0..v1 (in Texeln); das Licht kommt aus
   light_at an jeder Ecke, k/256 dunkelt zusaetzlich ab */
static void tile_quad(const long *p, int tex, int v0, int v1, int k)
{
    PsmFace *f;
    int i, u0, u1, a[4];
    u_char c[3];
    if (bfull || nPoolF + bnf >= POOLF) { bfull = 1; return; }
    for (i = 0; i < 4; i++) a[i] = vtx(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
    f = &bf[bnf++];
    mesh_quad(f, a[0], a[1], a[2], a[3], 128, 128, 128);
    for (i = 0; i < 4; i++) {
        light_at(p[i * 3], p[i * 3 + 1], p[i * 3 + 2], c);
        mesh_face_color(f, i, (u_char)((c[0] * k) >> 8), (u_char)((c[1] * k) >> 8), (u_char)((c[2] * k) >> 8));
    }
    u0 = (tex & 3) * 64;
    u1 = u0 + 63;
    v0 += (tex >> 2) * 64;
    v1 += (tex >> 2) * 64;
    mesh_face_uv(f, u0, v0, u1, v0, u0, v1, u1, v1, 60, 56, 52);
}

/* einfarbiges Viereck (Silhouetten, ohne Textur) */
static void tile_quad_flat(const long *p, int r, int g, int b)
{
    PsmFace *f;
    int i, a[4];
    if (bfull || nPoolF + bnf >= POOLF) { bfull = 1; return; }
    for (i = 0; i < 4; i++) a[i] = vtx(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
    f = &bf[bnf++];
    mesh_quad(f, a[0], a[1], a[2], a[3], (u_char)r, (u_char)g, (u_char)b);
}

/* Bodenflaeche (y fest) von x0..x1, z0 (vorn) .. z1 (hinten) */
static void floor_quad(long x0, long x1, long z0, long z1, long y, int tex, int k)
{
    long p[12];
    p[0] = x0; p[1] = y; p[2] = z1;   p[3] = x1; p[4] = y; p[5] = z1;
    p[6] = x0; p[7] = y; p[8] = z0;   p[9] = x1; p[10] = y; p[11] = z0;
    tile_quad(p, tex, 0, 63, k);
}

/* senkrechte Flaeche bei z (schaut zur Kamera), x0..x1, y0 (oben) .. y1 (unten) */
static void wall_quad(long x0, long x1, long z, long y0, long y1, int tex, int v0, int v1, int k)
{
    long p[12];
    p[0] = x0; p[1] = y0; p[2] = z;   p[3] = x1; p[4] = y0; p[5] = z;
    p[6] = x0; p[7] = y1; p[8] = z;   p[9] = x1; p[10] = y1; p[11] = z;
    tile_quad(p, tex, v0, v1, k);
}

/* Seitenwand bei x, von z0 (vorn) nach z1 (hinten); dir > 0: schaut nach +x */
static void side_quad(long x, long z0, long z1, long y0, long y1, int dir, int tex, int k)
{
    long p[12];
    long za = dir > 0 ? z1 : z0, zb = dir > 0 ? z0 : z1;
    p[0] = x; p[1] = y0; p[2] = za;   p[3] = x; p[4] = y0; p[5] = zb;
    p[6] = x; p[7] = y1; p[8] = za;   p[9] = x; p[10] = y1; p[11] = zb;
    tile_quad(p, tex, 0, 63, k);
}

#define WATER_Y  50                         /* so tief liegt das Wasser unter der Kaikante */
#define WALL_H   256                        /* eine Wandkachel ist 2,56 m hoch             */

/* Boden, Rueckwand und naher Hintergrund eines Feldes i (auch ausserhalb des Abschnitts) */
static void seg_build(int i, int pass)
{
    long x0 = (long)i * ST_SEG, x1 = x0 + ST_SEG, z;
    int c = seg_back(i), f = seg_floor(i), k;
    if (pass == 0) {
        for (z = -384; z < Z_WALL; z += 128)
            for (k = 0; k < 2; k++)
                floor_quad(x0 + k * 128, x0 + k * 128 + 128, z, z + 128, 0, floor_tex(f, i, (int)((z + 384) >> 7)),
                           z + 128 >= Z_WALL ? 220 : 256);   /* am Fuss der Wand etwas dunkler */
        return;
    }
    if (c == 'w') {                          /* Kaimauer ins Wasser, Wasser bis z = 768 */
        wall_quad(x0, x1, Z_WALL, 0, WATER_Y, TH_KERB, 34, 63, 200);
        floor_quad(x0, x1, Z_WALL, 512, WATER_Y, TH_WATER, 230);
        floor_quad(x0, x1, 512, 768, WATER_Y, TH_WATER, 210);
    } else if (c == 'O') {                   /* Bretterzaun, dahinter Wiese */
        wall_quad(x0, x1, Z_WALL, -128, 0, TJ_FENCE, 0, 63, 256);
        floor_quad(x0, x1, Z_WALL, 512, 0, TJ_GRASS, 230);
        floor_quad(x0, x1, 512, 768, 0, TJ_GRASS, 200);
    } else {
        int up = wall_tex(c, 1, i);
        wall_quad(x0, x1, Z_WALL, -WALL_H, 0, wall_tex(c, 0, i), 0, 63, 256);
        wall_quad(x0, x1, Z_WALL, -2 * WALL_H, -WALL_H, up, 0, 63, 230);
        /* Ecke zum offenen Nachbarn: die Seitenwand des Speichers oder der Bude */
        if (back_open(seg_back(i - 1))) {
            side_quad(x0, Z_WALL, Z_WALL + 512, -WALL_H, 0, -1, wall_tex(c == 'G' ? 'H' : c, 0, 0), 170);
            side_quad(x0, Z_WALL, Z_WALL + 512, -2 * WALL_H, -WALL_H, -1, wall_tex(c == 'G' ? 'H' : c, 1, 0), 150);
        }
        if (back_open(seg_back(i + 1))) {
            side_quad(x1, Z_WALL, Z_WALL + 512, -WALL_H, 0, 1, wall_tex(c == 'G' ? 'H' : c, 0, 0), 170);
            side_quad(x1, Z_WALL, Z_WALL + 512, -2 * WALL_H, -WALL_H, 1, wall_tex(c == 'G' ? 'H' : c, 1, 0), 150);
        }
    }
}

static void chunk_build(int ci)
{
    Chunk *ch = &chunks[ci];
    int pass, i, first = ci * CHUNK - EXTRA;
    ch->x0 = (long)first * ST_SEG;
    for (pass = 0; pass < 2; pass++) {
        Mesh *m = pass ? &ch->wall : &ch->floor;
        mesh_begin(ch->x0 + CHUNK * ST_SEG / 2);
        for (i = first; i < first + CHUNK; i++) seg_build(i, pass);
        mesh_init(m, bv, bnv, bf, bnf);
        mesh_set_texture(m, &texStage[stageNo]);
        mesh_set_sort(m, R3D_SORT_FAR, 0);
        nPoolV += bnv;
        nPoolF += bnf;
    }
    ch->used = 1;
}

/* Ferne: Wasser bis zum anderen Kai (Hafen) oder Wiese (Jahrmarkt), in grossen Flaechen, dazu
   Silhouetten von Haeusern und Baeumen am Horizont (einfarbig, der Nebel verschluckt sie halb) */
static void far_build(void)
{
    long x, p[12];
    int i, open = 0;
    for (i = 0; i < stg->nseg; i++) if (back_open(stg->back[i])) open = 1;
    haveFar = haveSky = 0;
    if (!open) return;
    mesh_begin(stageLen / 2);
    for (x = -2048; x < stageLen + 2048; x += 1024) {
        if (stageNo == 0) {
            floor_quad(x, x + 1024, 768, 1536, WATER_Y, TH_WATER, 200);
            floor_quad(x, x + 1024, 1536, 2400, WATER_Y, TH_WATER, 170);
            wall_quad(x, x + 1024, 2400, 0, WATER_Y, TH_KERB, 34, 63, 150);          /* der andere Kai */
            floor_quad(x, x + 1024, 2400, 3200, 0, TH_COBBLE, 150);
        } else {
            floor_quad(x, x + 1024, 768, 1536, 0, TJ_GRASS, 180);
            floor_quad(x, x + 1024, 1536, 3200, 0, TJ_GRASS, 140);
        }
    }
    mesh_init(&meshFar, bv, bnv, bf, bnf);
    mesh_set_texture(&meshFar, &texStage[stageNo]);
    mesh_set_sort(&meshFar, R3D_SORT_FAR, 0);
    nPoolV += bnv;
    nPoolF += bnf;
    haveFar = 1;

    mesh_begin(stageLen / 2);
    rngState = 0x5eed0000UL + stageNo;
    for (x = -2600; x < stageLen + 2600; ) {
        int w = 180 + rnd(360), h = stageNo == 0 ? 300 + rnd(700) : 260 + rnd(300);
        int r = stg->skyTop[0] >> 1, g = stg->skyTop[1] >> 1, b = stg->skyTop[2] >> 1;
        p[0] = x; p[1] = -h; p[2] = 3300;   p[3] = x + w; p[4] = -h; p[5] = 3300;
        p[6] = x; p[7] = 0;  p[8] = 3300;   p[9] = x + w; p[10] = 0; p[11] = 3300;
        if (stageNo == 2) {                     /* Baumkronen: oben schmaler */
            p[0] += w / 4; p[3] -= w / 4;
        }
        tile_quad_flat(p, r, g, b);
        if (stageNo == 0 && rnd(3) == 0) {      /* ein Giebel */
            long q[12];
            q[0] = x + w / 2; q[1] = -h - w / 3; q[2] = 3300;   q[3] = x + w / 2; q[4] = -h - w / 3; q[5] = 3300;
            q[6] = x; q[7] = -h; q[8] = 3300;                   q[9] = x + w; q[10] = -h; q[11] = 3300;
            tile_quad_flat(q, r, g, b);
        }
        x += w + rnd(60);
    }
    mesh_init(&meshSky, bv, bnv, bf, bnf);
    mesh_set_sort(&meshSky, R3D_SORT_FAR, 0);
    nPoolV += bnv;
    nPoolF += bnf;
    haveSky = 1;
}

/* ================================================================== Kulissen */

#define MAXPROP 48
typedef struct { long x, z; short kind, item, hp, broken, shake, yaw; } Prop;
static Prop props[MAXPROP];
static int nprops;

/* Radius fuer Zusammenstoesse (0 = steht nicht im Weg) und Treffer bis zum Zerbrechen */
static const short propRadius[PK_COUNT] = { 34, 30, 40, 20, 14, 0, 30, 18, 0, 0, 0, 0, 0, 0 };
static const short propHp[PK_COUNT]     = {  1,  2,  1,  0,  0, 0,  1,  0, 0, 0, 0, 0, 0, 0 };

static void lights_build(void)
{
    int i;
    nlights = 0;
    for (i = 0; i < stg->nprop; i++) {
        const StProp *p = &stg->props[i];
        if (p->kind == PK_LAMP) light_add(p->x, -420, p->z - 80, 560, stg->lamp[0], stg->lamp[1], stg->lamp[2]);
        else if (p->kind == PK_HLAMP) light_add(p->x, -300, p->z, 520, stg->lamp[0], stg->lamp[1], stg->lamp[2]);
    }
    for (i = -EXTRA; i < stg->nseg + EXTRA; i++) {
        int c = seg_back(i);
        long x = (long)i * ST_SEG + ST_SEG / 2;
        if (c == 'B') light_add(x, -150, 250, 340, 255, 180, 100);               /* Licht aus der Bude */
        else if (c == 'G') light_add(x, -240, 240, 300, 255, 210, 150);          /* Lampe ueber dem Tor */
        else if (c == 'A') light_add(x, -260, 240, 260, 255, 214, 160);
    }
}

static void props_build(void)
{
    int i;
    nprops = 0;
    for (i = 0; i < stg->nprop && nprops < MAXPROP; i++) {
        const StProp *s = &stg->props[i];
        Prop *p = &props[nprops++];
        p->x = s->x;
        p->z = s->z;
        p->kind = s->kind;
        p->item = s->item;
        p->hp = propHp[s->kind];
        p->broken = 0;
        p->shake = 0;
        p->yaw = (short)(rnd(9) * 40 - 160);
        if (s->kind == PK_LAMP || s->kind == PK_STALL || s->kind == PK_FRUIT) p->yaw = 2048;
        if (s->kind == PK_CUTTER || s->kind == PK_CRANE || s->kind == PK_CONTAINER || s->kind == PK_WHEEL) p->yaw = 0;
    }
}

static void stage_build(void)
{
    int i;
    stg = &stages[stageNo];
    stageLen = (long)stg->nseg * ST_SEG;
    lights_build();
    nPoolV = nPoolF = 0;
    bfull = 0;
    nchunks = (stg->nseg + 2 * EXTRA + CHUNK - 1) / CHUNK;
    if (nchunks > NCHUNK) nchunks = NCHUNK;
    for (i = 0; i < nchunks; i++) chunk_build(i);
    far_build();
    props_build();
    if (stg->fogFar > stg->fogNear) r3d_set_fog(stg->fogNear, stg->fogFar, stg->fog[0], stg->fog[1], stg->fog[2]);
    else r3d_set_fog(0, 0, stg->fog[0], stg->fog[1], stg->fog[2]);
    gfx_set_clear_color(stg->fog[0], stg->fog[1], stg->fog[2]);
}

/* ================================================================== Kamera */

static long camX, camTargetX;
static VECTOR camPos, camLook;

static void camera_apply(void)
{
    camPos.vx = camX;
    camPos.vy = CAM_Y;
    camPos.vz = CAM_Z;
    camLook.vx = camX;
    camLook.vy = LOOK_Y;
    camLook.vz = LOOK_Z;
    if (shake) {
        int a = (shake & 1) ? shake : -shake;
        camPos.vy += a * 2;
        camLook.vy += a * 2;
        camPos.vx += a;
        camLook.vx += a;
    }
    r3d_camera_lookat(&camPos, &camLook);
}

/* ================================================================== Strasse zeichnen */

/* Mesh mit Skalierung (scale 4096 = 1): kleine Dinge wie Essen und Flaschen gross genug zum Sehen */
static void draw_scaled(const Mesh *m, long x, long y, long z, int yaw, int scale)
{
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int i, j;
    pos.vx = x; pos.vy = y; pos.vz = z;
    rot.vx = rot.vz = 0;
    rot.vy = (short)yaw;
    r3d_object_matrix(&w, &pos, &rot);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) w.m[i][j] = (short)((w.m[i][j] * scale) >> 12);
    r3d_draw_mesh_matrix(m, 0, &w);
}

static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode, int bias);

static void draw_stage(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    rot.vx = rot.vy = rot.vz = 0;
    pos.vy = 0;
    pos.vz = 0;
    if (stg->fogFar > stg->fogNear) r3d_horizon(stg->skyTop[0], stg->skyTop[1], stg->skyTop[2], stg->skyLow[0], stg->skyLow[1], stg->skyLow[2]);
    if (haveSky) { pos.vx = stageLen / 2; r3d_draw_mesh(&meshSky, &pos, &rot); }
    if (haveFar) { pos.vx = stageLen / 2; r3d_draw_mesh(&meshFar, &pos, &rot); }
    for (i = 0; i < nchunks; i++) {
        Chunk *ch = &chunks[i];
        long cx = ch->x0 + CHUNK * ST_SEG / 2;
        if (ABS(cx - camX) > 1900) continue;
        pos.vx = cx;
        r3d_draw_mesh(&ch->floor, &pos, &rot);
        r3d_draw_mesh(&ch->wall, &pos, &rot);
    }
    /* Kulissen */
    for (i = 0; i < nprops; i++) {
        Prop *p = &props[i];
        long dx = p->x - camX;
        int k = p->kind;
        if (p->broken) continue;
        if (ABS(dx) > (p->z > 600 ? 3200 : 900)) continue;
        pos.vx = p->x;
        pos.vy = 0;
        pos.vz = p->z;
        rot.vx = rot.vz = 0;
        rot.vy = p->yaw;
        if (p->shake) pos.vx += (p->shake & 2) ? 3 : -3;
        switch (k) {
        case PK_HLAMP:
            pos.vy = -300;
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
            pos.vy = -296;
            fx_quad(&pos, 26 + (rnd(3)), 0, 0, 32, 110, 90, 60, 1, -20);
            break;
        case PK_LAMP:
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
            pos.vy = -426;
            pos.vz -= 82;
            fx_quad(&pos, 34, 0, 0, 32, 120, 96, 60, 1, -20);
            break;
        case PK_CUTTER:
            pos.vy = WATER_Y + 30 + ((isin(frame * 20 + (int)p->x) * 8) >> 12);       /* schaukelt */
            rot.vz = (short)((isin(frame * 16 + (int)p->x) * 20) >> 12);
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
            break;
        case PK_CAROUSEL:
            rot.vy = (short)(frame * 10);
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
            break;
        case PK_WHEEL: {
            int a, g;
            r3d_draw_mesh(&meshWheelLegs, &pos, &rot);
            pos.vy = -800;
            a = frame * 3;
            rot.vz = (short)a;
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
            rot.vz = 0;
            for (g = 0; g < 8; g++) {
                VECTOR q;
                int ga = a + g * 512;
                q.vx = pos.vx + ((icos(ga) * 700) >> 12);
                q.vy = pos.vy + ((isin(ga) * 700) >> 12);
                q.vz = pos.vz - 30;
                r3d_draw_mesh(&meshGondola, &q, &rot);
            }
            break;
        }
        default:
            r3d_draw_mesh(&meshProp[k], &pos, &rot);
        }
        if (propRadius[k] && p->z < Z_WALL) {
            pos.vy = 0;
            pos.vx = p->x;
            pos.vz = p->z;
            r3d_shadow(&pos, propRadius[k] + 8, 70);
        }
    }
}

/* ================================================================== Kaempfer */

/* Zustaende */
enum { ST_IDLE, ST_ATTACK, ST_JUMP, ST_HURT, ST_FALL, ST_DOWN, ST_GETUP, ST_GRAB, ST_HELD, ST_THROWN,
       ST_ENTER, ST_BLOCK, ST_TAUNT, ST_DEAD };

typedef struct {
    short hp, speed, zspeed, radius, height;
    short poise;                            /* 0 = jeder Treffer unterbricht, 1 = nur harte, 2 = Endgegner */
    short score;
    const SkelBone *bones;
} KindDef;

static const KindDef kinds[FK_COUNT] = {
    /*  hp  tempo z  r   hoehe ruhe punkte */
    { 100,  4, 3, 26, 170, 0,     0, juleBones },        /* Jule      */
    { 100,  3, 2, 30, 182, 0,     0, benBones },         /* Ben       */
    {  40,  3, 2, 28, 172, 0,   300, kraeheBones },      /* Kraehe    */
    {  46,  3, 2, 28, 175, 0,   350, kraehe2Bones },     /* Kraehe mit Irokesenschnitt */
    {  28,  5, 3, 24, 150, 0,   300, spatzBones },       /* Spatz     */
    {  32,  3, 2, 26, 166, 0,   400, elsterBones },      /* Elster    */
    {  90,  2, 2, 38, 192, 1,   800, raufboldBones },    /* Raufbold  */
    { 300,  2, 2, 46, 226, 2, 10000, hinnerkBones },     /* Hinnerk   */
    { 140,  4, 3, 28, 172, 1,  5000, kraeheBones },      /* Pit       */
    { 140,  4, 3, 28, 172, 1,  5000, kraeheBones },      /* Pat       */
    { 330,  3, 3, 30, 182, 2, 20000, rabeBones },        /* Rabe      */
};

/* Angriffe: Ausholpose, Schlagpose, Ausholen/Schlag/Ausklingen (Schritte zu 1/60 s), Schaden,
   Reichweite nach vorn und hinten, Tiefe (Abstand in z), Vorwaertsschritt, Geraeusch, ob er
   umwirft, wie hart er ist, Kennzeichen und der naechste Schlag der Kette */
enum { MF_AROUND = 1, MF_AIR = 2, MF_BOTTLE = 4, MF_THROW = 8, MF_STOMP = 16, MF_SPECIAL = 32 };
enum { SW_PUNCH, SW_KICK, SW_NONE };
typedef struct {
    u_char poseA, poseB, wind, act, rec, knock, heavy, sfx;
    short dmg, reach, back, depth, lunge;
    u_char flags, next;
} Move;

enum { MV_NONE, MV_J1, MV_J2, MV_J3, MV_J4, MV_JAIR, MV_JDASH, MV_JSPEC, MV_JKNEE, MV_JTHROW,
       MV_B1, MV_B2, MV_B3, MV_BAIR, MV_BDASH, MV_BSPEC, MV_BHEAD, MV_BTHROW,
       MV_PUNCH, MV_PUNCH2, MV_EKICK, MV_EJUMPK, MV_SLAP, MV_BOTTLE, MV_EHEAD, MV_ETHROW, MV_SWING, MV_CHARGE,
       MV_HHAY, MV_HSTOMP, MV_HCHARGE, MV_TCOMBO, MV_TCOMBO2, MV_TDROP,
       MV_RCANE1, MV_RCANE2, MV_RCANE3, MV_RLEAP, MV_RSUMMON, MV_COUNT };

static const Move moves[MV_COUNT] = {
    /* A pose     B pose      aus schl kl um hart ton        schad reich hint tief vor  kennz.      kette */
    { P_GUARD,    P_GUARD,     0,  0,  0, 0, 0, SW_NONE,      0,   0,   0,  0,  0, 0, 0 },
    { P_JAB_A,    P_JAB,       4,  4, 10, 0, 0, SW_PUNCH,     5,  72,   0, 34,  1, 0, MV_J2 },      /* Jule: Gerade          */
    { P_GUARD,    P_CROSS,     4,  4, 10, 0, 0, SW_PUNCH,     5,  74,   0, 34,  1, 0, MV_J3 },      /*       Schlaghand      */
    { P_KNEEUP,   P_KICK,      6,  5, 12, 0, 0, SW_KICK,      8,  92,   0, 36,  1, 0, MV_J4 },      /*       Tritt           */
    { P_KNEEUP,   P_ROUND,     8,  6, 20, 1, 1, SW_KICK,     12,  98,   0, 38,  2, 0, 0 },          /*       hoher Tritt     */
    { P_JUMP,     P_JKICK,     3, 16,  0, 1, 0, SW_KICK,     12,  86,   0, 38,  0, MF_AIR, 0 },     /*       Sprungtritt     */
    { P_SLIDE,    P_SLIDE,     3, 18, 16, 1, 0, SW_KICK,     12,  84,   0, 38,  7, 0, 0 },          /*       Rutschtritt     */
    { P_SPIN,     P_SPIN,      4, 24, 10, 1, 1, SW_KICK,     16, 104, 104, 60,  0, MF_AROUND | MF_SPECIAL, 0 },
    { P_HOLD,     P_KNEE,      6,  4, 10, 0, 0, SW_NONE,      7,  70,   0, 40,  0, 0, 0 },          /*       Knie            */
    { P_THROW_A,  P_THROW,    10,  4, 16, 0, 0, SW_NONE,      0,   0,   0,  0,  0, MF_THROW, 0 },   /*       Wurf            */
    { P_JAB_A,    P_JAB,       5,  4, 11, 0, 0, SW_PUNCH,     6,  72,   0, 34,  1, 0, MV_B2 },      /* Ben: Gerade           */
    { P_GUARD,    P_CROSS,     5,  5, 12, 0, 0, SW_PUNCH,     8,  78,   0, 34,  2, 0, MV_B3 },      /*      Rechte           */
    { P_UPPER_A,  P_UPPER,     8,  6, 22, 1, 1, SW_PUNCH,    16,  74,   0, 38,  2, 0, 0 },          /*      Aufwaertshaken   */
    { P_JUMP,     P_DIVE,      3, 16,  0, 1, 0, SW_PUNCH,    14,  74,   0, 38,  0, MF_AIR, 0 },     /*      Faust von oben   */
    { P_SHOULDER, P_SHOULDER,  3, 16, 16, 1, 1, SW_NONE,     12,  72,   0, 38,  7, 0, 0 },          /*      Schulterstoss    */
    { P_POUND_A,  P_POUND,    14,  6, 18, 1, 1, SW_NONE,     18, 150, 150, 110, 0, MF_AROUND | MF_SPECIAL | MF_STOMP, 0 },
    { P_HEAD_A,   P_HEADBUTT,  7,  4, 10, 0, 0, SW_NONE,      8,  70,   0, 40,  0, 0, 0 },          /*      Kopfstoss        */
    { P_THROW_A,  P_THROW,    10,  4, 16, 0, 0, SW_NONE,      0,   0,   0,  0,  0, MF_THROW, 0 },
    { P_JAB_A,    P_JAB,      14,  4, 18, 0, 0, SW_PUNCH,     6,  68,   0, 30,  1, 0, MV_PUNCH2 },  /* Kraehe: Gerade        */
    { P_GUARD,    P_CROSS,     8,  4, 22, 0, 0, SW_PUNCH,     7,  72,   0, 30,  1, 0, 0 },
    { P_KNEEUP,   P_KICK,     12,  5, 20, 0, 0, SW_KICK,      7,  88,   0, 30,  2, 0, 0 },          /* Spatz: Tritt          */
    { P_JUMP,     P_JKICK,     4, 18,  0, 1, 0, SW_KICK,      9,  82,   0, 32,  0, MF_AIR, 0 },
    { P_GUARD,    P_SLAP,     12,  4, 18, 0, 0, SW_PUNCH,     5,  64,   0, 30,  1, 0, 0 },          /* Elster: Ohrfeige      */
    { P_BOTTLE_A, P_BOTTLE,   18,  4, 22, 0, 0, SW_PUNCH,     0,   0,   0,  0,  0, MF_BOTTLE, 0 },  /*         Flasche       */
    { P_HEAD_A,   P_HEADBUTT, 14,  4, 14, 0, 0, SW_NONE,      6,  70,   0, 40,  0, 0, 0 },          /* Raufbold: Kopfstoss   */
    { P_THROW_A,  P_THROW,    12,  4, 18, 0, 0, SW_NONE,      0,   0,   0,  0,  0, MF_THROW, 0 },
    { P_HAY_A,    P_HAY,      20,  6, 26, 1, 1, SW_PUNCH,    12,  90,   0, 34,  2, 0, 0 },          /*           Schwinger   */
    { P_SHOULDER, P_SHOULDER, 16, 44, 24, 1, 1, SW_NONE,     14,  66,   0, 36,  9, 0, 0 },          /*           Anlauf      */
    { P_HAY_A,    P_HAY,      22,  6, 28, 1, 1, SW_PUNCH,    16, 104,   0, 40,  2, 0, 0 },          /* Hinnerk: Schwinger    */
    { P_STOMP_A,  P_POUND,    26,  6, 30, 1, 1, SW_NONE,     12, 260, 260, 200, 0, MF_AROUND | MF_STOMP, 0 },
    { P_SHOULDER, P_SHOULDER, 22, 50, 30, 1, 1, SW_NONE,     16,  76,   0, 40, 10, 0, 0 },
    { P_JAB_A,    P_JAB,       8,  4,  8, 0, 0, SW_PUNCH,     6,  68,   0, 32,  1, 0, MV_TCOMBO2 }, /* Pit und Pat           */
    { P_KNEEUP,   P_KICK,      6,  5, 20, 1, 0, SW_KICK,      8,  88,   0, 32,  2, 0, 0 },
    { P_JUMP,     P_JKICK,    10, 18,  0, 1, 1, SW_KICK,     12,  86,   0, 36,  0, MF_AIR, 0 },
    { P_CANE_A,   P_CANE1,    12,  5,  8, 0, 0, SW_PUNCH,     7, 112,   0, 36,  1, 0, MV_RCANE2 },  /* Rabe: Stock von oben  */
    { P_CANE1,    P_CANE2,     6,  5,  8, 0, 0, SW_PUNCH,     8, 112,   0, 36,  1, 0, MV_RCANE3 },  /*       quer            */
    { P_CANE2,    P_CANE3,     8,  5, 24, 1, 1, SW_PUNCH,    12, 126,   0, 38,  3, 0, 0 },          /*       Stoss           */
    { P_LEAP,     P_CANE1,     4,  6, 24, 1, 1, SW_NONE,     16, 110, 110, 60,  0, MF_AROUND, 0 },  /*       Sprung          */
    { P_SUMMON,   P_SUMMON,   30,  2, 30, 0, 0, SW_NONE,      0,   0,   0,  0,  0, 0, 0 },          /*       ruft die Kraehen */
};

#define MAXF      8                         /* 2 Spieler + 6 Gegner */
#define INV_GETUP 60
#define INV_SPAWN 120

typedef struct {
    short used, team, kind, boss;           /* team 0 = Spieler, 1 = Kraehen */
    long  x, y, z;                          /* y <= 0: Hoehe ueber dem Boden */
    short vx, vy, vz;
    short face, yaw;                        /* face: +1 rechts, -1 links; yaw: gezeichnete Richtung */
    short hp, hpMax;
    short st, t;                            /* Zustand und Zeit darin */
    short mv, mvT;                          /* Angriff und Zeit darin */
    u_short hitMask;                        /* diese Kaempfer hat der Angriff schon getroffen */
    short chainOk, buffered, special;       /* Kette darf weiter; gepufferter Tastendruck; Spezial traf */
    short inv, stun, dmgAcc, dmgT;          /* unverwundbar, Trefferstarre, Schaden in kurzer Zeit */
    short grab, grabT, grabHits;            /* wen er haelt (oder von wem er gehalten wird) */
    short pose, poseRate, walk, flash;
    short token, target, ai, aiT, tx, tz;   /* Gegner: Angriffsmarke, Ziel, Verhalten */
    short name, lastHit, cooldown, ko, air, phase, rage;
    short runT, tapT, tapDir, running;      /* Spieler: zweimal tippen = rennen */
    Skeleton skel;
    SVECTOR tgt[NB];
} Fighter;

static Fighter F[MAXF];

/* ---- Spieler ---- */
typedef struct {
    short joined, kind, lives, alive, respawnT, continueT;
    long score, nextLife;
    short enemy, enemyT;                    /* zuletzt getroffener Gegner (Anzeige) */
    u_short held, pressed;                  /* Tasten dieses Bildes */
} Player;
static Player pl[2];
static int credits;                         /* Fortsetzungen */

/* ================================================================== Geraeusche */

/* Geraeusch an einem Ort: links/rechts nach der Lage zur Bildmitte */
static void sfx_at(const SoundSample *s, long x, int vol)
{
    int voice, pan = (int)CLAMP(x - camX, -600, 600), l, r;
    l = (vol * (1200 - pan)) / 1200;
    r = (vol * (1200 + pan)) / 1200;
    voice = sound_fx(s, vol);
    sound_set_volume(voice, CLAMP(l, 0, 0x3fff), CLAMP(r, 0, 0x3fff));
}

/* ================================================================== Effekte */

enum { FX_GLOW, FX_DUST, FX_RING, FX_STAR, FX_SHARD, FX_SPARKLE, FX_DIZZY, FX_SPLINTER, FX_DROP };
typedef struct { VECTOR pos; short kind, t, life, size, vx, vy, vz; u_char r, g, b, pad; } Fx;
#define MAX_FX 64
static Fx fxs[MAX_FX];

static Fx *fx_add(int kind, long x, long y, long z, int size, int life)
{
    int i, best = 0;
    Fx *f;
    for (i = 0; i < MAX_FX; i++) {
        if (!fxs[i].life) { best = i; break; }
        if (fxs[i].t > fxs[best].t) best = i;
    }
    f = &fxs[best];
    f->pos.vx = x; f->pos.vy = y; f->pos.vz = z;
    f->kind = kind;
    f->t = 0;
    f->life = life;
    f->size = size;
    f->vx = f->vy = f->vz = 0;
    f->r = f->g = f->b = 128;
    return f;
}

static void fx_color(Fx *f, int r, int g, int b) { f->r = r; f->g = g; f->b = b; }

/* Treffer: ein Stern, ein Lichtschein und ein paar Funken */
static void fx_hit(long x, long y, long z, int heavy)
{
    int i;
    Fx *f = fx_add(FX_STAR, x, y, z, heavy ? 46 : 32, heavy ? 10 : 7);
    fx_color(f, 128, 120, 100);
    f = fx_add(FX_GLOW, x, y, z, heavy ? 70 : 50, 8);
    fx_color(f, 110, 90, 60);
    for (i = 0; i < (heavy ? 6 : 3); i++) {
        f = fx_add(FX_SPARKLE, x, y, z, 10 + rnd(6), 10 + rnd(8));
        f->vx = rnd(13) - 6;
        f->vy = -rnd(7) - 2;
        f->vz = rnd(5) - 2;
        fx_color(f, 128, 110, 70);
    }
}

static void fx_dust(long x, long z, int n, int size)
{
    int i;
    for (i = 0; i < n; i++) {
        Fx *f = fx_add(FX_DUST, x + rnd(41) - 20, -10, z + rnd(21) - 10, size + rnd(size / 2 + 1), 24 + rnd(12));
        f->vx = rnd(5) - 2;
        f->vy = -1;
        fx_color(f, 60, 56, 50);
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
        if (f->kind == FX_SPARKLE || f->kind == FX_SHARD || f->kind == FX_SPLINTER || f->kind == FX_DROP) {
            f->vy += 1;
            if (f->pos.vy > 0) { f->pos.vy = 0; f->vy = -f->vy / 3; f->vx /= 2; f->vz /= 2; }
        }
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png: Ausschnitt (u, v, sz x sz), halbe Groesse in Welteinheiten;
   mode 1 = additiv (Licht), 2 = subtraktiv (Staub, Kraehen) */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > 6000) return;
    w = size * PROJ / z;
    if (w < 1) w = 1;
    if (w > 160) w = 160;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u;
    v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (texFx.tpage & ~0x60) | (mode << 5);
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

/* flach auf dem Boden liegendes Bild (Druckwelle, Lichtfleck), halbe Kantenlaenge size */
static void fx_ground(long cx, long cz, int size, int u, int v, int r, int g, int b, int mode)
{
    VECTOR q;
    int sx[4], sy[4], z, i, zmax = 0;
    POLY_FT4 *p;
    for (i = 0; i < 4; i++) {
        q.vx = cx + ((i & 1) ? size : -size);
        q.vy = -2;
        q.vz = cz + ((i & 2) ? -size : size);
        z = r3d_project(&q, &sx[i], &sy[i]);
        if (z < 16) return;
        if (z > zmax) zmax = z;
    }
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u;
    v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2], sx[3], sy[3]);
    setUV4(p, u, v, u + 31, v, u, v + 31, u + 31, v + 31);
    p->tpage = (texFx.tpage & ~0x60) | (mode << 5);
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(zmax + 30), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, r, g, b;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;
        r = (f->r * k) >> 12;
        g = (f->g * k) >> 12;
        b = (f->b * k) >> 12;
        switch (f->kind) {
        case FX_GLOW:     fx_quad(&f->pos, f->size, 0, 0, 32, r, g, b, 1, -40); break;
        case FX_DUST:     fx_quad(&f->pos, f->size + f->t, 32, 0, 32, r, g, b, 2, -10); break;
        case FX_STAR:     fx_quad(&f->pos, f->size + f->t * 2, 96, 0, 32, r, g, b, 1, -60); break;
        case FX_SPARKLE:  fx_quad(&f->pos, f->size, 80, 32, 16, r, g, b, 1, -30); break;
        case FX_SHARD:    fx_quad(&f->pos, f->size, 64, 32, 16, f->r, f->g, f->b, 1, -20); break;
        case FX_DIZZY:    fx_quad(&f->pos, f->size, 96, 32, 16, r, g, b, 1, -30); break;
        case FX_DROP:     fx_quad(&f->pos, f->size, 112, 32, 16, r, g, b, 1, -20); break;
        case FX_RING:     fx_ground(f->pos.vx, f->pos.vz, f->size + f->t * 12, 64, 0, r, g, b, 1); break;
        case FX_SPLINTER: {
            SVECTOR rot;
            VECTOR p = f->pos;
            rot.vx = (short)(f->t * 180); rot.vy = (short)(f->size * 300); rot.vz = (short)(f->t * 90);
            if (f->t > f->life - 12 && (f->t & 1)) break;
            r3d_draw_mesh(&meshSplinter, &p, &rot);
            break;
        }
        }
    }
}

/* ================================================================== Kaempfer: Hilfen */

static int fighter_active(const Fighter *f) { return f->used && f->st != ST_DEAD; }

/* kann getroffen werden (nicht am Boden, nicht unverwundbar) */
static int hittable(const Fighter *f)
{
    if (!fighter_active(f) || f->inv) return 0;
    return f->st != ST_FALL && f->st != ST_DOWN && f->st != ST_GETUP && f->st != ST_THROWN;
}

static void set_state(Fighter *f, int st)
{
    f->st = (short)st;
    f->t = 0;
}

static void face_to(Fighter *f, long x)
{
    if (x > f->x + 4) f->face = 1;
    else if (x < f->x - 4) f->face = -1;
}

static int is_player(const Fighter *f) { return f->team == 0; }
static int player_of(const Fighter *f) { return (int)(f - F); }

/* Kaempfer in den Laufbereich zurueck (Strasse, Bildrand fuer Spieler) */
static void keep_inside(Fighter *f)
{
    if (f->z < Z_FRONT) f->z = Z_FRONT;
    if (f->z > Z_BACK) f->z = Z_BACK;
    if (f->x < 40) f->x = 40;
    if (f->x > stageLen - 40) f->x = stageLen - 40;
    if (is_player(f)) {
        long hw = VIEW_HW(f->z) - 36;
        if (f->x < camX - hw) f->x = camX - hw;
        if (f->x > camX + hw) f->x = camX + hw;
    }
}

/* Kisten, Faesser, Poller: Kaempfer werden herausgeschoben */
static void push_props(Fighter *f)
{
    int i;
    if (f->y < -60) return;
    for (i = 0; i < nprops; i++) {
        const Prop *p = &props[i];
        long dx, dz, d2, r;
        if (p->broken || !propRadius[p->kind]) continue;
        r = propRadius[p->kind] + kinds[f->kind].radius / 2;
        dx = f->x - p->x;
        dz = (f->z - p->z) * 2;                          /* in der Tiefe zaehlt es doppelt */
        if (ABS(dx) >= r || ABS(dz) >= r) continue;
        d2 = dx * dx + dz * dz;
        if (d2 >= r * r) continue;
        if (ABS(dx) * 2 > ABS(dz)) f->x = p->x + (dx < 0 ? -r : r);
        else f->z = p->z + (dz < 0 ? -r : r) / 2;
    }
}

/* Kaempfer schieben sich sanft auseinander (ausser im Griff) */
static void separate(void)
{
    int i, j;
    for (i = 0; i < MAXF; i++) {
        Fighter *a = &F[i];
        if (!fighter_active(a) || a->st == ST_HELD || a->st == ST_GRAB || a->st == ST_DOWN || a->st == ST_FALL || a->y < -40) continue;
        for (j = i + 1; j < MAXF; j++) {
            Fighter *b = &F[j];
            long dx, dz, r;
            if (!fighter_active(b) || b->st == ST_HELD || b->st == ST_GRAB || b->st == ST_DOWN || b->st == ST_FALL || b->y < -40) continue;
            r = (kinds[a->kind].radius + kinds[b->kind].radius) * 3 / 4;
            dx = b->x - a->x;
            dz = b->z - a->z;
            if (ABS(dx) >= r || ABS(dz) >= 16) continue;
            if (dx == 0) dx = (i & 1) ? 1 : -1;
            if (a->st != ST_ATTACK) a->x -= SGN(dx);
            if (b->st != ST_ATTACK) b->x += SGN(dx);
        }
    }
}

/* ================================================================== Punkte und Anzeige */

static void add_score(Fighter *src, int pts)
{
    int p;
    if (!src || !is_player(src)) return;
    p = player_of(src);
    pl[p].score += pts;
    if (pl[p].score >= pl[p].nextLife) {
        pl[p].nextLife += 50000;
        pl[p].lives++;
        sound_fx(&sndLife, 0x3000);
    }
}

static char msgText[40];
static int msgTime;

static void message(const char *a, int time)
{
    int i;
    for (i = 0; a[i] && i < 39; i++) msgText[i] = a[i];
    msgText[i] = 0;
    msgTime = time;
}

/* ================================================================== Treffer */

static void grab_release(Fighter *f);
static void enemy_defeated(Fighter *e, Fighter *by);
static void player_down(Fighter *f);

/* umwerfen: fliegt ein Stueck weg, landet, bleibt kurz liegen */
static void knock_down(Fighter *t, int dir, int power)
{
    grab_release(t);
    set_state(t, ST_FALL);
    t->vx = (short)(dir * (power ? 6 : 4));
    t->vy = (short)(power ? -11 : -8);
    t->vz = 0;
    t->face = (short)-dir;
    t->mv = MV_NONE;
    t->dmgAcc = 0;
    if (t->y > -1) t->y = -1;
}

/* a trifft t mit dem Angriff m; liefert 1, wenn der Treffer zaehlt */
static int hit_fighter(Fighter *a, Fighter *t, const Move *m, int dmg)
{
    int dir = t->x >= a->x ? 1 : -1, knock = m->knock, heavy = m->heavy;
    long hx, hy;
    if (!hittable(t)) return 0;
    /* Rabe pariert von vorn, solange er in Abwehrhaltung steht (dann schlaegt er zurueck) */
    if (t->st == ST_BLOCK && (a->x - t->x) * t->face > 0) {
        sfx_at(&sndBlock, t->x, 0x2800);
        fx_hit((a->x + t->x) / 2, -130, t->z - 10, 0);
        t->phase = 1;                                   /* Gegenschlag */
        hitstop = 3;
        return 1;
    }
    if (dmg > t->hp && is_player(t) && (m->flags & MF_SPECIAL)) dmg = t->hp;
    t->hp -= dmg;
    t->flash = 6;
    t->dmgAcc += dmg;
    t->dmgT = 90;
    if (t->hp <= 0) { t->hp = 0; knock = 1; heavy = 1; }
    if (t->y < -20) knock = 1;                          /* in der Luft getroffen */
    if (t->dmgAcc >= (t->boss ? 50 : 26)) knock = 1;     /* zu viel auf einmal */
    hx = t->x - dir * kinds[t->kind].radius / 2;
    hy = t->y - (kinds[t->kind].height * 3) / 4;
    fx_hit(hx, hy, t->z - 20, heavy);
    sfx_at(heavy ? &sndHitHeavy : &sndHit, t->x, heavy ? 0x3800 : 0x3000);
    hitstop = heavy ? 7 : 4;
    if (heavy) shake = 6;
    /* festgehalten (Pit haelt, Pat schlaegt): bleibt im Griff, bis er umfaellt */
    if (t->st == ST_HELD && t->grab >= 0 && t->grab != (short)(a - F) && !knock) {
        t->lastHit = (short)(a - F);
        if (is_player(t)) sfx_at(&sndHurt, t->x, 0x2400);
        return 1;
    }
    if (is_player(a)) {
        int p = player_of(a);
        add_score(a, dmg * 10);
        if (!is_player(t)) { pl[p].enemy = (short)(t - F); pl[p].enemyT = 180; }
    }
    t->lastHit = (short)(a - F);
    /* Endgegner und Raufbolde zucken bei leichten Schlaegen nicht, solange sie ausholen */
    if (!knock && kinds[t->kind].poise && (t->st == ST_ATTACK || t->st == ST_GRAB) &&
        (kinds[t->kind].poise == 2 || !heavy)) return 1;
    if (t->boss && knock && t->hp > 0 && !heavy && rnd(2)) knock = 0;
    if (t->st == ST_GRAB || t->st == ST_HELD) grab_release(t);
    if (knock) {
        knock_down(t, dir, heavy);
        if (t->hp <= 0) {
            sfx_at(&sndKo, t->x, 0x3000);
            t->ko = 1;
            if (is_player(t)) player_down(t);
            else enemy_defeated(t, a);
        }
    } else {
        set_state(t, ST_HURT);
        t->stun = (short)(heavy ? 22 : 16);
        t->vx = (short)(dir * 3);
        t->mv = MV_NONE;
        t->pose = (short)(rnd(3) ? P_HURT : P_HURT2);
        t->face = (short)-dir;
    }
    if (is_player(t)) sfx_at(&sndHurt, t->x, 0x2400);
    return 1;
}

/* Kisten und Faesser im Schlagbereich */
static void item_spawn(long x, long z, int kind);

static void hit_props(Fighter *a, const Move *m)
{
    int i;
    for (i = 0; i < nprops; i++) {
        Prop *p = &props[i];
        long dx, dz;
        if (p->broken || !propHp[p->kind]) continue;
        dx = (p->x - a->x) * a->face;
        dz = p->z - a->z;
        if (ABS(dz) > m->depth + 20) continue;
        if (dx < -m->back - 20 || dx > m->reach + propRadius[p->kind]) continue;
        if (--p->hp > 0) {
            p->shake = 12;
            sfx_at(p->kind == PK_DRUM ? &sndDrum : &sndWood, p->x, 0x3000);
            fx_hit(p->x, -60, p->z - 30, 0);
            continue;
        }
        p->broken = 1;
        sfx_at(p->kind == PK_DRUM ? &sndDrum : &sndWood, p->x, 0x3800);
        fx_dust(p->x, p->z, 3, 30);
        if (p->kind != PK_DRUM) {
            int k;
            for (k = 0; k < 5; k++) {
                Fx *f = fx_add(FX_SPLINTER, p->x + rnd(41) - 20, -30 - rnd(30), p->z + rnd(21) - 10, rnd(8), 50 + rnd(20));
                f->vx = rnd(11) - 5;
                f->vy = -6 - rnd(6);
                f->vz = rnd(7) - 3;
            }
        }
        if (p->item) item_spawn(p->x, p->z, p->item);
        else if (p->kind == PK_FRUIT) item_spawn(p->x, p->z, IT_APFEL);
        add_score(a, 100);
    }
}

/* Schlagbereich des laufenden Angriffs pruefen (einmal je Ziel) */
static void attack_hits(Fighter *a)
{
    const Move *m = &moves[a->mv];
    int i, any = 0;
    for (i = 0; i < MAXF; i++) {
        Fighter *t = &F[i];
        long dx, dz, dy;
        if (t == a || !fighter_active(t) || t->team == a->team) continue;
        if (a->hitMask & (1 << i)) continue;
        dx = (t->x - a->x) * a->face;
        dz = t->z - a->z;
        dy = t->y - a->y;
        if (ABS(dz) > m->depth) continue;
        if (dx > m->reach + kinds[t->kind].radius / 2) continue;
        if (dx < -(m->back + kinds[t->kind].radius / 2)) continue;
        if (!(m->flags & MF_AROUND) && dx < -kinds[t->kind].radius / 2) continue;
        if (dy < -110 || dy > 110) continue;             /* zu hoch oder zu tief */
        if ((m->flags & MF_STOMP) && t->y < -30) continue;   /* Druckwelle: Springen hilft */
        if (hit_fighter(a, t, m, m->dmg)) {
            a->hitMask |= (u_short)(1 << i);
            any = 1;
        }
    }
    if (any) {
        a->chainOk = 1;
        if ((m->flags & MF_SPECIAL) && is_player(a) && !a->special) {
            a->special = 1;                              /* der Spezialangriff kostet Leben, wenn er trifft */
            a->hp = a->hp > 6 ? a->hp - 6 : 1;
        }
    }
    if (a->hitMask == 0 || (m->flags & MF_AROUND)) hit_props(a, m);
}

/* ================================================================== Angriffe */

static void bottle_throw(Fighter *a);
static void crows_summon(Fighter *a);

static void attack_start(Fighter *f, int mv)
{
    const Move *m = &moves[mv];
    set_state(f, ST_ATTACK);
    f->mv = (short)mv;
    f->mvT = 0;
    f->hitMask = 0;
    f->chainOk = 0;
    f->buffered = 0;
    f->special = 0;
    if (m->sfx == SW_PUNCH) sfx_at(&sndSwing, f->x, 0x1c00);
    else if (m->sfx == SW_KICK) sfx_at(&sndKick, f->x, 0x2000);
    if (m->flags & MF_SPECIAL) { sfx_at(&sndSpecial, f->x, 0x2c00); f->inv = (short)(m->wind + m->act); }
    if (mv == MV_RSUMMON || mv == MV_HSTOMP) sfx_at(&sndBoss, f->x, 0x3000);
}

/* laufender Angriff: Phasen, Vorwaertsschritt, Treffer; liefert 1, wenn er vorbei ist */
static int attack_step(Fighter *f)
{
    const Move *m = &moves[f->mv];
    int t = f->mvT++;
    if (t < m->wind + m->act && m->lunge) f->x += f->face * m->lunge;
    if (t == m->wind) {
        if (m->flags & MF_BOTTLE) bottle_throw(f);
        if (f->mv == MV_RSUMMON) crows_summon(f);
        if (m->flags & MF_STOMP) {
            Fx *x = fx_add(FX_RING, f->x, 0, f->z, 40, 20);
            fx_color(x, 110, 90, 60);
            fx_dust(f->x, f->z, 6, 40);
            sfx_at(&sndStomp, f->x, 0x3c00);
            shake = 12;
        }
    }
    if (t >= m->wind && t < m->wind + m->act && m->dmg) attack_hits(f);
    return t >= m->wind + m->act + m->rec;
}

/* ================================================================== Greifen und Werfen */

static void grab_release(Fighter *f)
{
    if (f->grab >= 0) {
        Fighter *o = &F[f->grab];
        if (o->grab == (short)(f - F)) {
            o->grab = -1;
            if (o->st == ST_HELD || o->st == ST_GRAB) {
                set_state(o, ST_IDLE);
                o->vx = (short)(o->x < f->x ? -4 : 4);
            }
        }
        f->grab = -1;
    }
    if (f->st == ST_HELD || f->st == ST_GRAB) set_state(f, ST_IDLE);
}

/* a packt t */
static void grab_start(Fighter *a, Fighter *t)
{
    set_state(a, ST_GRAB);
    set_state(t, ST_HELD);
    a->grab = (short)(t - F);
    t->grab = (short)(a - F);
    a->grabT = 110;
    t->grabT = is_player(t) ? 90 : 0;                    /* Spieler koennen sich freistrampeln */
    a->grabHits = 0;
    a->mv = MV_NONE;
    t->mv = MV_NONE;
    face_to(a, t->x);
    t->face = (short)-a->face;
    t->x = a->x + a->face * (kinds[a->kind].radius + kinds[t->kind].radius - 14);
    t->z = a->z;
    t->y = 0;
    sfx_at(&sndGrab, a->x, 0x2800);
}

/* geworfen: fliegt, reisst Gegner um, landet hart */
static void throw_fighter(Fighter *a, Fighter *t)
{
    a->grab = -1;
    t->grab = -1;
    set_state(t, ST_THROWN);
    t->vx = (short)(a->face * 11);
    t->vy = -9;
    t->y = -40;
    t->face = (short)-a->face;
    t->lastHit = (short)(a - F);
    sfx_at(&sndThrow, a->x, 0x3000);
}

/* waehrend des Flugs: andere Gegner am Weg mitreissen */
static void thrown_step(Fighter *t)
{
    int i;
    for (i = 0; i < MAXF; i++) {
        Fighter *o = &F[i];
        if (o == t || !hittable(o) || o->team != t->team) continue;
        if (ABS(o->x - t->x) < kinds[o->kind].radius + 30 && ABS(o->z - t->z) < 40) {
            Fighter *src = &F[t->lastHit];
            o->hp -= 10;
            o->flash = 6;
            fx_hit(o->x, -100, o->z - 20, 1);
            sfx_at(&sndHitHeavy, o->x, 0x3400);
            hitstop = 5;
            add_score(src, 200);
            knock_down(o, SGN(t->vx), 1);
            if (o->hp <= 0) {
                o->hp = 0;
                o->ko = 1;
                if (is_player(o)) player_down(o);
                else enemy_defeated(o, src);
            }
        }
    }
}

/* ================================================================== Flaschen und Kraehen */

#define MAXSHOT 6
typedef struct { long x, y, z; short vx, vy, t, kind, owner, used; } Shot;
enum { SHOT_BOTTLE, SHOT_CROW };
static Shot shots[MAXSHOT];

static Shot *shot_add(int kind, long x, long y, long z, int vx, int vy, int owner)
{
    int i;
    for (i = 0; i < MAXSHOT; i++) if (!shots[i].used) {
        Shot *s = &shots[i];
        s->x = x; s->y = y; s->z = z;
        s->vx = (short)vx; s->vy = (short)vy;
        s->t = 0;
        s->kind = (short)kind;
        s->owner = (short)owner;
        s->used = 1;
        return s;
    }
    return 0;
}

static void bottle_throw(Fighter *a)
{
    Fighter *t = &F[a->target];
    long dx = ABS(t->x - a->x);
    int vx = (int)CLAMP(dx / 22, 5, 14);
    shot_add(SHOT_BOTTLE, a->x + a->face * 30, -150, a->z, a->face * vx, -7, (int)(a - F));
    sfx_at(&sndThrow, a->x, 0x2000);
}

/* Rabe ruft drei Kraehen, die in Kopfhoehe quer durchs Bild fliegen */
static void crows_summon(Fighter *a)
{
    int i, p;
    sfx_at(&sndCrow, a->x, 0x3400);
    for (i = 0; i < 3; i++) {
        int dir = (i & 1) ? -1 : 1;
        p = pl[1].alive && (i == 1) ? 1 : (pl[0].alive ? 0 : 1);
        shot_add(SHOT_CROW, camX - dir * (HALF_W + 200 + i * 160), -130 - rnd(30), F[p].z, dir * 7, 0, (int)(a - F));
    }
}

static void shot_hit_player(Shot *s, int dmg)
{
    int i;
    for (i = 0; i < 2; i++) {
        Fighter *t = &F[i];
        if (!hittable(t)) continue;
        if (ABS(t->x - s->x) < 34 && ABS(t->z - s->z) < 26 && s->y > t->y - kinds[t->kind].height && s->y < t->y + 10) {
            Move m = moves[MV_SLAP];
            m.dmg = (short)dmg;
            hit_fighter(&F[s->owner], t, &m, dmg);
            if (s->kind == SHOT_BOTTLE) {
                int k;
                for (k = 0; k < 5; k++) {
                    Fx *f = fx_add(FX_SHARD, s->x, s->y, s->z - 10, 8, 30);
                    f->vx = rnd(9) - 4; f->vy = -rnd(6) - 1; f->vz = rnd(5) - 2;
                    fx_color(f, 90, 120, 100);
                }
                sfx_at(&sndGlass, s->x, 0x3000);
                s->used = 0;
            }
            return;
        }
    }
}

static void shots_update(void)
{
    int i, k;
    for (i = 0; i < MAXSHOT; i++) {
        Shot *s = &shots[i];
        if (!s->used) continue;
        s->t++;
        s->x += s->vx;
        if (s->kind == SHOT_BOTTLE) {
            if ((s->t & 1) == 0) s->vy++;
            s->y += s->vy;
            if (s->y >= 0) {                             /* zerschellt am Boden */
                for (k = 0; k < 4; k++) {
                    Fx *f = fx_add(FX_SHARD, s->x, -4, s->z, 7, 28);
                    f->vx = rnd(9) - 4; f->vy = -rnd(5) - 2; f->vz = rnd(5) - 2;
                    fx_color(f, 90, 120, 100);
                }
                sfx_at(&sndGlass, s->x, 0x2c00);
                s->used = 0;
                continue;
            }
            shot_hit_player(s, 8);
        } else {
            s->y += (isin(s->t * 160) * 2) >> 12;
            if (s->t % 30 == 0) sfx_at(&sndCrow, s->x, 0x1800);
            shot_hit_player(s, 5);
            if (ABS(s->x - camX) > HALF_W + 700) s->used = 0;
        }
    }
}

/* ================================================================== Fundsachen */

#define MAXITEM 12
typedef struct { long x, y, z; short vy, kind, t, used; } Item;
static Item items[MAXITEM];
static const short itemHeal[IT_COUNT] = { 0, 25, 45, 100, 0, 0 };

static void item_spawn(long x, long z, int kind)
{
    int i;
    for (i = 0; i < MAXITEM; i++) if (!items[i].used) {
        Item *it = &items[i];
        it->x = x; it->y = -20; it->z = z < Z_BACK - 20 ? z : Z_BACK - 20;
        it->vy = -8;
        it->kind = (short)kind;
        it->t = 0;
        it->used = 1;
        return;
    }
}

static void items_update(void)
{
    int i, p;
    for (i = 0; i < MAXITEM; i++) {
        Item *it = &items[i];
        if (!it->used) continue;
        it->t++;
        if (it->y < 0 || it->vy < 0) {
            it->vy++;
            it->y += it->vy;
            if (it->y >= 0) { it->y = 0; it->vy = it->vy > 3 ? -it->vy / 3 : 0; }
        }
        for (p = 0; p < 2; p++) {
            Fighter *f = &F[p];
            if (!pl[p].alive || !fighter_active(f) || f->st != ST_IDLE || f->y < -20) continue;
            if (ABS(f->x - it->x) > 40 || ABS(f->z - it->z) > 26) continue;
            if (itemHeal[it->kind] && f->hp >= f->hpMax) continue;      /* satt: liegen lassen */
            if (itemHeal[it->kind]) {
                f->hp = f->hp + itemHeal[it->kind] > f->hpMax ? f->hpMax : f->hp + itemHeal[it->kind];
                sfx_at(&sndEat, f->x, 0x3000);
                add_score(f, 200);
            } else if (it->kind == IT_MUENZEN) {
                sfx_at(&sndCoin, f->x, 0x3000);
                add_score(f, 1000);
            } else if (it->kind == IT_SCHWEIN) {
                pl[p].lives++;
                sfx_at(&sndLife, f->x, 0x3400);
                message("GLUECKSSCHWEIN: EIN LEBEN MEHR!", 120);
            }
            {
                Fx *x = fx_add(FX_GLOW, it->x, -40, it->z, 60, 14);
                fx_color(x, 120, 110, 70);
            }
            it->used = 0;
            break;
        }
    }
}

/* ================================================================== Bewegung (alle Kaempfer) */

static void held_hit(Fighter *a, Fighter *t, int dmg);

/* gemeinsame Zustaende: Sprung, Treffer, Sturz, Liegen, Aufstehen, Wurf */
static int fighter_physics(Fighter *f)
{
    switch (f->st) {
    case ST_JUMP:
        f->x += f->vx;
        f->z += f->vz;
        f->y += f->vy;
        f->vy += GRAVITY;
        if (f->mv) {
            const Move *m = &moves[f->mv];
            int t = f->mvT++;
            if (t >= m->wind && t < m->wind + m->act && m->dmg && f->mv != MV_RLEAP) attack_hits(f);
        }
        if (f->y >= 0) {
            f->y = 0;
            sfx_at(&sndLand, f->x, 0x1800);
            if (f->mv == MV_RLEAP) {                    /* Rabe landet mit dem Stock voran */
                attack_start(f, MV_RLEAP);
                f->mvT = moves[MV_RLEAP].wind;
                fx_dust(f->x, f->z, 5, 34);
                shake = 8;
                return 1;
            }
            f->mv = MV_NONE;
            set_state(f, ST_HURT);                      /* kurz abfedern */
            f->stun = 5;
            f->pose = P_GUARD;
            f->vx = 0;
        }
        return 1;
    case ST_HURT:
        f->x += f->vx;
        if (f->vx) f->vx -= SGN(f->vx);
        if (--f->stun <= 0) set_state(f, ST_IDLE);
        return 1;
    case ST_FALL:
    case ST_THROWN:
        f->x += f->vx;
        f->y += f->vy;
        f->vy += GRAVITY;
        if (f->st == ST_THROWN) thrown_step(f);
        if (f->y >= 0) {
            f->y = 0;
            if (f->st == ST_THROWN) {                   /* harte Landung */
                Fighter *src = &F[f->lastHit];
                f->hp -= 14;
                add_score(src, 300);
                shake = 6;
                if (f->hp <= 0) {
                    f->hp = 0;
                    f->ko = 1;
                    if (is_player(f)) player_down(f);
                    else enemy_defeated(f, src);
                }
                set_state(f, ST_FALL);
                f->vy = -5;
                f->vx = (short)(f->vx / 2);
                fx_dust(f->x, f->z, 4, 34);
                sfx_at(&sndFall, f->x, 0x3400);
                return 1;
            }
            if (f->vy > 4) {                            /* einmal abprallen */
                f->vy = (short)(-f->vy / 3);
                f->vx = (short)(f->vx / 2);
                fx_dust(f->x, f->z, 3, 30);
                sfx_at(&sndFall, f->x, 0x3000);
                if (f->boss) shake = 6;
            } else {
                set_state(f, ST_DOWN);
                f->vx = f->vy = 0;
            }
        }
        return 1;
    case ST_DOWN:
        if (f->ko) return 1;                            /* besiegt: die Spielregeln kuemmern sich */
        if (f->t >= (is_player(f) ? 34 : (f->boss ? 24 : 44))) set_state(f, ST_GETUP);
        return 1;
    case ST_GETUP:
        if (f->t >= 18) {
            set_state(f, ST_IDLE);
            f->inv = (short)(is_player(f) ? INV_GETUP : 16);
            f->dmgAcc = 0;
        }
        return 1;
    case ST_HELD:
        if (f->grab < 0) { set_state(f, ST_IDLE); return 1; }
        {
            Fighter *h = &F[f->grab];
            f->x = h->x + h->face * (kinds[h->kind].radius + kinds[f->kind].radius - 14);
            if (h->phase == 2) f->x = h->x + h->face * 20;        /* von hinten festgehalten */
            f->z = h->z;
            f->y = 0;
            if (is_player(f)) {                          /* freistrampeln: jede Taste hilft */
                Player *P = &pl[player_of(f)];
                if (P->pressed) f->grabT -= 9;
                if (--f->grabT <= 0) {
                    grab_release(f);
                    f->vx = (short)(f->x < h->x ? -6 : 6);
                    set_state(f, ST_HURT);
                    f->stun = 8;
                    f->pose = P_GUARD;
                    f->inv = 20;
                }
            }
        }
        return 1;
    }
    return 0;
}

/* wer packt (Spieler oder Gegner): Knie oder Kopfstoss, dann der Wurf */
static void grab_step(Fighter *f)
{
    Fighter *t;
    if (f->grab < 0) { set_state(f, ST_IDLE); return; }
    t = &F[f->grab];
    if (t->st != ST_HELD) { f->grab = -1; set_state(f, ST_IDLE); return; }
    if (f->mv) {
        const Move *m = &moves[f->mv];
        int k = f->mvT++;
        if (k == m->wind) {
            if (m->flags & MF_THROW) {                   /* loslassen; der Rest des Wurfs als Angriff ohne Treffer */
                int mv = f->mv;
                throw_fighter(f, t);
                set_state(f, ST_ATTACK);
                f->mv = (short)mv;
                f->mvT = (short)(m->wind + 1);
                f->hitMask = 0xffff;
                return;
            }
            held_hit(f, t, m->dmg);
            if (f->grab < 0) return;
        }
        if (k >= m->wind + m->act + m->rec) f->mv = MV_NONE;
        return;
    }
    if (--f->grabT <= 0) { grab_release(f); return; }
}

static void held_hit(Fighter *a, Fighter *t, int dmg)
{
    t->hp -= dmg;
    t->flash = 6;
    hitstop = 4;
    fx_hit(t->x - a->face * 10, -110, t->z - 24, 0);
    sfx_at(&sndHit, t->x, 0x3000);
    a->grabHits++;
    if (is_player(a)) {
        add_score(a, dmg * 10);
        pl[player_of(a)].enemy = (short)(t - F);
        pl[player_of(a)].enemyT = 180;
    }
    if (t->hp <= 0) {
        t->hp = 0;
        t->ko = 1;
        a->grab = t->grab = -1;
        set_state(a, ST_IDLE);
        knock_down(t, a->face, 1);
        sfx_at(&sndKo, t->x, 0x3000);
        if (is_player(t)) player_down(t);
        else enemy_defeated(t, a);
    }
}

/* ================================================================== Spieler */

static int grab_target(Fighter *f, int dx)
{
    int i;
    for (i = 2; i < MAXF; i++) {
        Fighter *e = &F[i];
        long ex;
        if (!fighter_active(e) || (e->st != ST_IDLE && e->st != ST_HURT) || e->y < -10) continue;
        if (e->kind == FK_HINNERK || e->kind == FK_RABE) continue;        /* zu schwer, zu gerissen */
        ex = (e->x - f->x) * dx;
        if (ex <= 0 || ex > kinds[f->kind].radius + kinds[e->kind].radius + 6) continue;
        if (ABS(e->z - f->z) > 16) continue;
        return i;
    }
    return -1;
}

static void player_step(int p)
{
    Fighter *f = &F[p];
    Player *P = &pl[p];
    u_short h = P->held, pr = P->pressed;
    int dx = 0, dz = 0, spd;
    if (!P->alive || !fighter_active(f)) return;
    if (f->t < 30000) f->t++;                            /* Zeit im Zustand */
    if (f->inv) f->inv--;
    if (f->flash) f->flash--;
    if (f->dmgT && --f->dmgT == 0) f->dmgAcc = 0;
    if (h & PADLleft) dx = -1;
    if (h & PADLright) dx = 1;
    if (h & PADLup) dz = 1;
    if (h & PADLdown) dz = -1;
    if (pr & (PADLleft | PADLright)) {                  /* zweimal kurz tippen = rennen */
        int d = (pr & PADLleft) ? -1 : 1;
        if (f->tapT > 0 && f->tapDir == d) f->running = 1;
        f->tapT = 14;
        f->tapDir = (short)d;
    }
    if (f->tapT) f->tapT--;
    if (!dx || dx != f->tapDir) f->running = 0;

    if (fighter_physics(f)) return;
    switch (f->st) {
    case ST_IDLE:
        if (pr & PADRdown) {                             /* Sprung */
            set_state(f, ST_JUMP);
            f->vy = -15;
            f->vx = (short)(dx * (f->running ? 7 : kinds[f->kind].speed));
            f->vz = (short)(dz * 2);
            f->mv = MV_NONE;
            if (dx) f->face = (short)dx;
            sfx_at(&sndJump, f->x, 0x1c00);
            break;
        }
        if (pr & PADRup) { attack_start(f, f->kind == FK_JULE ? MV_JSPEC : MV_BSPEC); break; }
        if (pr & PADRleft) {
            if (f->running) attack_start(f, f->kind == FK_JULE ? MV_JDASH : MV_BDASH);
            else attack_start(f, f->kind == FK_JULE ? MV_J1 : MV_B1);
            f->running = 0;
            break;
        }
        spd = f->running ? 8 : kinds[f->kind].speed;
        f->x += dx * spd;
        f->z += dz * kinds[f->kind].zspeed;
        if (dx) f->face = (short)dx;
        f->phase = (short)(dx || dz);                    /* laeuft */
        if (dx) {                                        /* in einen Gegner hineinlaufen = greifen */
            int g = grab_target(f, dx);
            if (g >= 0) { if (++f->runT > 3) { grab_start(f, &F[g]); f->runT = 0; f->running = 0; } }
            else f->runT = 0;
        }
        break;
    case ST_ATTACK: {
        const Move *m = &moves[f->mv];
        if (pr & PADRleft) f->buffered = 1;
        if (f->mvT >= m->wind + m->act && f->buffered && f->chainOk && m->next) { attack_start(f, m->next); break; }
        if (attack_step(f)) { set_state(f, ST_IDLE); f->mv = MV_NONE; }
        break;
    }
    case ST_JUMP:
        break;
    case ST_GRAB:
        if (!f->mv) {
            Fighter *t = &F[f->grab];
            if ((pr & PADRright) || ((pr & PADRleft) && dx == -f->face) || ((pr & PADRleft) && f->grabHits >= 3)) {
                if (dx == -f->face) {                    /* nach hinten werfen: erst umdrehen */
                    f->face = (short)-f->face;
                    t->face = (short)-t->face;
                }
                f->mv = f->kind == FK_JULE ? MV_JTHROW : MV_BTHROW;
                f->mvT = 0;
            } else if (pr & PADRleft) {
                f->mv = f->kind == FK_JULE ? MV_JKNEE : MV_BHEAD;
                f->mvT = 0;
            }
        }
        grab_step(f);
        break;
    }
    /* Sprungangriff */
    if (f->st == ST_JUMP && !f->mv && (pr & PADRleft)) {
        f->mv = f->kind == FK_JULE ? MV_JAIR : MV_BAIR;
        f->mvT = 0;
        f->hitMask = 0;
        sfx_at(f->kind == FK_JULE ? &sndKick : &sndSwing, f->x, 0x2000);
    }
}

/* ================================================================== Gegner */

enum { AI_DECIDE, AI_SPOT, AI_HOVER, AI_RETREAT };

static int tokens_on(int p)
{
    int i, n = 0;
    for (i = 2; i < MAXF; i++) if (fighter_active(&F[i]) && F[i].token == p + 1 && !F[i].boss) n++;
    return n;
}

static int nearest_player(const Fighter *e)
{
    int best = -1, p;
    long bd = 0x7fffffff;
    for (p = 0; p < 2; p++) {
        long d;
        if (!pl[p].alive || !fighter_active(&F[p])) continue;
        d = ABS(F[p].x - e->x) + ABS(F[p].z - e->z) * 2;
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}

static void enemy_walk(Fighter *e, long tx, long tz, int spd)
{
    long dx = tx - e->x, dz = tz - e->z;
    int zs = kinds[e->kind].zspeed;
    if (ABS(dx) > spd) e->x += SGN(dx) * spd; else e->x = tx;
    if (ABS(dz) > zs) e->z += SGN(dz) * zs; else e->z = tz;
    e->phase = (short)(ABS(dx) > 2 || ABS(dz) > 2);
}

static int can_grab(const Fighter *t)
{
    return fighter_active(t) && (t->st == ST_IDLE || t->st == ST_HURT) && t->y == 0 && !t->inv;
}

/* Sprungangriff eines Gegners auf das Ziel zu */
static void enemy_jump_attack(Fighter *e, int mv, int speed)
{
    set_state(e, ST_JUMP);
    e->vy = -12;
    e->vx = (short)(e->face * speed);
    e->vz = 0;
    e->mv = (short)mv;
    e->mvT = 0;
    e->hitMask = 0;
    sfx_at(&sndKick, e->x, 0x1c00);
}

/* nach einem Angriff: Marke behalten oder abgeben und zuruecktreten */
static void enemy_after_attack(Fighter *e)
{
    e->mv = MV_NONE;
    set_state(e, ST_IDLE);
    if (e->boss) { e->aiT = (short)(20 + rnd(30)); e->ai = AI_DECIDE; return; }
    if (e->kind == FK_SPATZ || rnd(3) == 0) {
        e->token = 0;
        e->ai = AI_RETREAT;
        e->aiT = (short)(50 + rnd(40));
    } else {
        e->ai = AI_DECIDE;
        e->aiT = (short)(24 + rnd(30));
    }
}

static void boss_think(Fighter *e, Fighter *t, long adx, long adz, int side);

static void enemy_think(Fighter *e)
{
    Fighter *t;
    long adx, adz;
    int side, maxTok = pl[0].alive && pl[1].alive ? 2 : 2, reach;
    if (e->target < 0 || !pl[e->target].alive || (frame & 127) == (e->name & 127)) {
        int n = nearest_player(e);
        if (n != e->target) e->token = 0;
        e->target = (short)n;
    }
    if (e->target < 0) { e->phase = 0; return; }
    t = &F[e->target];
    side = e->x < t->x ? -1 : 1;                         /* auf welcher Seite des Ziels */
    adx = ABS(t->x - e->x);
    adz = ABS(t->z - e->z);
    face_to(e, t->x);
    if (e->aiT > 0) e->aiT--;
    if (e->cooldown > 0) e->cooldown--;

    if (e->boss) { boss_think(e, t, adx, adz, side); return; }

    /* Marke holen, wenn frei */
    if (!e->token && e->ai != AI_RETREAT && tokens_on(e->target) < maxTok && e->kind != FK_ELSTER) e->token = (short)(e->target + 1);

    if (e->kind == FK_ELSTER) {                          /* haelt Abstand und wirft */
        long wantX = t->x + side * 290;
        if (adx < 110 && e->cooldown < 40 && t->st == ST_IDLE && adz < 30) { attack_start(e, MV_SLAP); e->cooldown = 60; return; }
        enemy_walk(e, CLAMP(wantX, camX - VIEW_HW(e->z) + 40, camX + VIEW_HW(e->z) - 40), t->z + (e->tz >> 2), kinds[e->kind].speed);
        if (!e->cooldown && adz < 24 && adx > 160 && adx < 420 && ABS(e->x - camX) < VIEW_HW(e->z) - 20) {
            attack_start(e, MV_BOTTLE);
            e->cooldown = (short)(110 + rnd(60));
        }
        return;
    }

    if (e->ai == AI_RETREAT) {
        enemy_walk(e, t->x + side * 300, t->z + e->tz, kinds[e->kind].speed);
        if (e->aiT <= 0) e->ai = AI_DECIDE;
        return;
    }

    if (e->token) {
        reach = moves[e->kind == FK_SPATZ ? MV_EKICK : e->kind == FK_RAUFBOLD ? MV_SWING : MV_PUNCH].reach;
        /* Anlauf oder Sprungtritt aus der Entfernung */
        if (e->aiT <= 0 && adz < 24 && adx > 170 && adx < 260 && (e->kind == FK_SPATZ || e->kind == FK_KRAEHE2 || e->kind == FK_PAT) && rnd(40) == 0) {
            enemy_jump_attack(e, e->kind == FK_PAT ? MV_TDROP : MV_EJUMPK, 7);
            return;
        }
        if (e->aiT <= 0 && e->kind == FK_RAUFBOLD && adz < 20 && adx > 240 && rnd(60) == 0) {
            attack_start(e, MV_CHARGE);
            return;
        }
        /* Pit geht hinter das Ziel und haelt es fest, Pat schlaegt zu */
        if (e->kind == FK_PIT && F[e->target].st != ST_HELD) {
            long bx = t->x - t->face * 40;
            enemy_walk(e, bx, t->z, kinds[e->kind].speed);
            if (ABS(e->x - bx) < 12 && adz < 10 && can_grab(t) && e->aiT <= 0) {
                grab_start(e, t);
                e->phase = 2;                            /* nur festhalten */
                e->face = t->face;
                e->grabT = 130;
                message("PIT: HAB IHN! PAT, JETZT!", 90);
            }
            return;
        }
        enemy_walk(e, t->x + side * (reach - 10), t->z, kinds[e->kind].speed + (e->rage ? 1 : 0));
        if (adx <= reach + 6 && adz < 12 && e->aiT <= 0 && t->st != ST_DOWN && t->st != ST_FALL && t->st != ST_GETUP) {
            face_to(e, t->x);
            if (e->kind == FK_RAUFBOLD && can_grab(t) && rnd(5) < 2) { grab_start(e, t); return; }
            attack_start(e, e->kind == FK_SPATZ ? MV_EKICK : e->kind == FK_RAUFBOLD ? MV_SWING :
                            (e->kind == FK_PIT || e->kind == FK_PAT) ? MV_TCOMBO : MV_PUNCH);
        }
        return;
    }
    /* ohne Marke: im Halbkreis lauern und ab und zu den Platz wechseln */
    if (e->aiT <= 0) {
        e->tz = (short)(rnd(161) - 80);
        e->tx = (short)(190 + rnd(90));
        e->aiT = (short)(60 + rnd(60));
    }
    enemy_walk(e, t->x + side * e->tx, t->z + e->tz, 2);
}

/* ---- Endgegner ---- */
static void boss_think(Fighter *e, Fighter *t, long adx, long adz, int side)
{
    e->token = (short)(e->target + 1);
    if (e->aiT > 0) {
        enemy_walk(e, t->x + side * (e->kind == FK_RABE ? 110 : 90), t->z, kinds[e->kind].speed);
        return;
    }
    switch (e->kind) {
    case FK_HINNERK:
        if (!e->cooldown && adx < 320) { attack_start(e, MV_HSTOMP); e->cooldown = 360; return; }
        if (adz < 20 && adx > 220 && rnd(3) == 0) { attack_start(e, MV_HCHARGE); return; }
        if (adx < 100 && adz < 14) {
            if (can_grab(t) && rnd(3) == 0) { grab_start(e, t); return; }
            attack_start(e, MV_HHAY);
            return;
        }
        enemy_walk(e, t->x + side * 92, t->z, kinds[e->kind].speed + (e->hp < 120 ? 1 : 0));
        break;
    case FK_RABE:
        if (e->hp < kinds[FK_RABE].hp / 2 && !e->cooldown) { attack_start(e, MV_RSUMMON); e->cooldown = 600; message("RABE: MEINE KRAEHEN!", 90); return; }
        if (adx > 240 && rnd(3) == 0) {
            set_state(e, ST_JUMP);                       /* Sprung auf das Ziel */
            e->vy = -17;
            e->vx = (short)((t->x - e->x) / 34);
            e->vz = (short)((t->z - e->z) / 34);
            e->mv = MV_RLEAP;
            e->mvT = 0;
            sfx_at(&sndJump, e->x, 0x2400);
            return;
        }
        if (adx < 150 && adz < 16) {
            if (rnd(4) == 0) { set_state(e, ST_BLOCK); e->phase = 0; return; }
            attack_start(e, MV_RCANE1);
            return;
        }
        enemy_walk(e, t->x + side * 118, t->z, kinds[e->kind].speed);
        break;
    }
}

/* besiegt: liegen bleiben, blinken, verschwinden */
static void enemy_defeated(Fighter *e, Fighter *by)
{
    e->token = 0;
    e->ko = 1;
    add_score(by, kinds[e->kind].score);
    if (e->boss) {
        hitstop = 30;
        shake = 20;
        sfx_at(&sndBoss, e->x, 0x3c00);
    }
    /* Zwillinge: der andere wird wuetend */
    if (e->kind == FK_PIT || e->kind == FK_PAT) {
        int i;
        for (i = 2; i < MAXF; i++)
            if (fighter_active(&F[i]) && !F[i].ko && (F[i].kind == FK_PIT || F[i].kind == FK_PAT)) {
                F[i].rage = 1;
                message(F[i].kind == FK_PIT ? "PIT: DAS ZAHLST DU MIR!" : "PAT: DAS ZAHLST DU MIR!", 100);
            }
    }
}

static void enemy_step(Fighter *e)
{
    if (e->t < 30000) e->t++;
    if (e->flash) e->flash--;
    if (e->inv) e->inv--;
    if (e->dmgT && --e->dmgT == 0) e->dmgAcc = 0;
    if (e->st == ST_DOWN && e->ko) {                     /* besiegt: nach einer Weile weg */
        if (e->t > 70) { e->used = 0; e->st = ST_DEAD; }
        return;
    }
    if (fighter_physics(e)) return;
    switch (e->st) {
    case ST_ENTER:
        enemy_walk(e, e->tx, e->tz, kinds[e->kind].speed);
        face_to(e, e->tx);
        if (e->x == e->tx && e->z == e->tz) {
            set_state(e, ST_IDLE);
            e->aiT = (short)(10 + rnd(30));
            e->tx = (short)(190 + rnd(90));                 /* ab jetzt: Abstand beim Lauern */
            e->tz = (short)(rnd(161) - 80);
        }
        break;
    case ST_IDLE:
        enemy_think(e);
        break;
    case ST_ATTACK: {
        const Move *m = &moves[e->mv];
        if (e->mvT == m->wind + m->act + 2 && e->chainOk && m->next && (e->boss || rnd(2))) { attack_start(e, m->next); break; }
        if (e->mv == MV_CHARGE || e->mv == MV_HCHARGE) e->phase = 1;
        if (attack_step(e)) enemy_after_attack(e);
        if (e->st == ST_ATTACK && (ABS(e->x - camX) > VIEW_HW(e->z) + 100) && (e->mv == MV_CHARGE || e->mv == MV_HCHARGE)) enemy_after_attack(e);
        break;
    }
    case ST_GRAB:
        if (!e->mv && e->phase != 2) {
            if (e->grabHits >= 3 || (e->kind == FK_HINNERK && e->grabHits >= 2)) { e->mv = MV_ETHROW; e->mvT = 0; }
            else if (e->t > 24 && (e->t % 30) == 0) { e->mv = MV_EHEAD; e->mvT = 0; }
        }
        if (e->phase == 2 && e->grabT <= 1) e->phase = 0;
        grab_step(e);
        if (e->st != ST_GRAB) { e->phase = 0; e->aiT = 30; }
        break;
    case ST_BLOCK:                                      /* Rabe in Abwehrhaltung */
        face_to(e, F[e->target < 0 ? 0 : e->target].x);
        if (e->phase == 1) { attack_start(e, MV_RCANE3); e->mvT = moves[MV_RCANE3].wind - 2; e->phase = 0; break; }
        if (e->t > 50) { set_state(e, ST_IDLE); e->aiT = 10; }
        break;
    case ST_TAUNT:
        if (e->t > 90) { set_state(e, ST_IDLE); e->aiT = 20; }
        break;
    }
    if (e->st != ST_ENTER && e->st != ST_THROWN && e->st != ST_FALL) keep_inside(e);
    push_props(e);
}

/* ================================================================== Spieler: Leben und Einstieg */

static void player_spawn(int p, int drop)
{
    Fighter *f = &F[p];
    int k = pl[p].kind;
    f->used = 1;
    f->team = 0;
    f->kind = (short)k;
    f->boss = 0;
    f->x = camX - 140 + p * 100;
    f->z = -40 - p * 60;
    f->y = drop ? -420 : 0;
    f->vx = f->vy = f->vz = 0;
    f->face = 1;
    f->yaw = 1024;
    f->hp = f->hpMax = kinds[k].hp;
    set_state(f, drop ? ST_JUMP : ST_IDLE);
    f->mv = MV_NONE;
    f->inv = INV_SPAWN;
    f->grab = -1;
    f->ko = 0;
    f->flash = f->stun = f->dmgAcc = f->dmgT = 0;
    f->running = f->tapT = 0;
    f->pose = P_GUARD;
    skel_init(&f->skel, &meshFig[k], kinds[k].bones, NB);
    pose_set(f->skel.rot, P_GUARD);
    pl[p].alive = 1;
}

static void player_down(Fighter *f)
{
    int p = player_of(f);
    pl[p].respawnT = 90;
    f->token = 0;
}

static void players_life(void)
{
    int p;
    for (p = 0; p < 2; p++) {
        Player *P = &pl[p];
        Fighter *f = &F[p];
        if (!P->joined) continue;
        if (P->alive && f->ko && f->st == ST_DOWN && P->respawnT > 0 && --P->respawnT == 0) {
            if (P->lives > 0) {
                P->lives--;
                player_spawn(p, 1);
            } else {
                P->alive = 0;
                f->used = 0;
                P->continueT = 600;
            }
        }
        if (!P->alive && P->continueT > 0) P->continueT--;
    }
}

/* ================================================================== Zonen, Gegner auftauchen lassen */

static int zoneIdx, zoneActive, zoneSpawned, spawnT, goT, bossIntro, bossF = -1;
static long camMin;

static const char *const namesKraehe[]  = { "KALLE", "HOTTE", "ATZE", "MUECKE", "BUTCH", "RUDI", "ZECKE", "KNUT", "BOMMEL", "ELVIS" };
static const char *const namesKraehe2[] = { "ROCKO", "PUNKY", "KRALLE", "IGEL", "SPIKE" };
static const char *const namesSpatz[]   = { "PIEPS", "FLITZER", "ZAPPEL", "FLOH", "WIESEL" };
static const char *const namesElster[]  = { "MONA", "BIGGI", "TANJA", "SANDY", "CONNY", "BABSI" };
static const char *const namesRauf[]    = { "BRUNO", "KLOTZ", "AMBOSS", "BULLE", "TONNE" };

static const char *fighter_name(const Fighter *f)
{
    switch (f->kind) {
    case FK_JULE: return "JULE";
    case FK_BEN: return "BEN";
    case FK_KRAEHE: return namesKraehe[f->name % 10];
    case FK_KRAEHE2: return namesKraehe2[f->name % 5];
    case FK_SPATZ: return namesSpatz[f->name % 5];
    case FK_ELSTER: return namesElster[f->name % 6];
    case FK_RAUFBOLD: return namesRauf[f->name % 5];
    case FK_HINNERK: return "HINNERK";
    case FK_PIT: return "PIT";
    case FK_PAT: return "PAT";
    }
    return "KONRAD RABE";
}

static int enemies_alive(void)
{
    int i, n = 0;
    for (i = 2; i < MAXF; i++) if (F[i].used && F[i].st != ST_DEAD) n++;
    return n;
}

static void enemy_spawn(const StSpawn *s)
{
    int i, k = FK_ENEMY(s->kind);
    Fighter *e = 0;
    for (i = 2; i < MAXF; i++) if (!F[i].used) { e = &F[i]; break; }
    if (!e) return;
    e->used = 1;
    e->team = 1;
    e->kind = (short)k;
    e->boss = (short)(k == FK_HINNERK || k == FK_PIT || k == FK_PAT || k == FK_RABE);
    e->hp = e->hpMax = kinds[k].hp;
    e->y = 0;
    e->vx = e->vy = e->vz = 0;
    e->mv = MV_NONE;
    e->grab = -1;
    e->token = 0;
    e->target = -1;
    e->ai = AI_DECIDE;
    e->aiT = 0;
    e->ko = e->inv = e->flash = e->dmgAcc = e->dmgT = e->cooldown = e->rage = e->phase = 0;
    e->name = (short)rnd(60);
    e->tz = (short)(rnd(161) - 80);
    e->tx = 220;
    if (s->side == SIDE_B) {                             /* aus der naechsten Tuer */
        int j, best = -1;
        long bd = 0x7fffffff;
        for (j = 0; j < stg->nseg; j++)
            if (back_door(stg->back[j])) {
                long d = ABS((long)j * ST_SEG + ST_SEG / 2 - camX);
                if (d < bd) { bd = d; best = j; }
            }
        e->x = (long)best * ST_SEG + ST_SEG / 2;
        e->z = Z_WALL + 10;
        set_state(e, ST_ENTER);
        e->tz = (short)(Z_BACK - 50 - rnd(120));
    } else {
        int dir = s->side == SIDE_L ? -1 : 1;
        e->z = Z_FRONT + 30 + rnd(Z_BACK - Z_FRONT - 60);
        e->x = camX + dir * (VIEW_HW(e->z) + 90);
        set_state(e, ST_ENTER);
        e->tz = (short)e->z;
    }
    e->face = e->x < camX ? 1 : -1;
    e->yaw = e->face > 0 ? 1024 : 3072;
    /* beim Hereinkommen laeuft er bis hierher (aus der Tuer nur nach vorn) */
    e->tx = (short)(s->side == SIDE_B ? e->x : camX - e->face * (VIEW_HW(e->z) - 110 - rnd(110)));
    e->pose = P_WALK;
    skel_init(&e->skel, &meshFig[k], kinds[k].bones, NB);
    pose_set(e->skel.rot, P_GUARD);
    if (e->boss) {
        bossF = (int)(e - F);
        bossIntro = 160;
        sfx_at(&sndBoss, e->x, 0x3400);
    }
}

/* ================================================================== Spielablauf */

enum { S_TITLE, S_SELECT, S_STORY, S_INTRO, S_PLAY, S_PAUSE, S_CLEAR, S_OVER, S_END };
static int state, stateTime, menuSel, menuPage, stageTime, selKind;
static int sP[2], sE[2], sBoss, sMsg, sMenu;

/* ---- Spielstand (Memory Card) ---- */
typedef struct {
    u_char version, stage, kind, pad;
    long best;
} SaveData;
static SaveData save;
static const CardSave saveFile = { "BESLES-99999FAUSTREG", "FAUSTREGEL", (u_long *)ASSET_ICON };
static int haveSave;

static void save_store(void)
{
    save.version = 1;
    card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
}

static void zones_update(void)
{
    const StZone *z;
    int maxAlive = ST_MAXALIVE + (pl[1].joined ? 1 : 0);
    if (goT) goT--;
    if (zoneIdx >= stg->nzone) return;
    z = &stg->zones[zoneIdx];
    if (!zoneActive) {
        if (camX >= z->x - 8) {
            zoneActive = 1;
            zoneSpawned = 0;
            spawnT = stg->spawns[z->first].delay;
            goT = 0;
            if (z->boss) music_play(&trackBoss, 1);
        }
        return;
    }
    if (zoneSpawned < z->count) {
        if (spawnT > 0) spawnT--;
        else if (enemies_alive() < (maxAlive > MAXF - 2 ? MAXF - 2 : maxAlive)) {
            enemy_spawn(&stg->spawns[z->first + zoneSpawned]);
            if (++zoneSpawned < z->count) spawnT = stg->spawns[z->first + zoneSpawned].delay;
        }
    } else if (!enemies_alive()) {
        zoneActive = 0;
        zoneIdx++;
        if (z->boss) {
            state = S_CLEAR;
            stateTime = 0;
            music_stop();
            sound_fx(&sndLife, 0x3400);
        } else {
            goT = 200;
            sound_fx(&sndGo, 0x3000);
        }
    }
}

static void camera_update(int snap)
{
    long minx = 0x7fffffffL, maxx = -0x7fffffffL, target, hi, lo;
    int p, n = 0;
    for (p = 0; p < 2; p++)
        if (pl[p].alive && F[p].used) {
            if (F[p].x < minx) minx = F[p].x;
            if (F[p].x > maxx) maxx = F[p].x;
            n++;
        }
    if (!n) return;
    target = (minx + maxx) / 2 + 60;                     /* etwas vorausschauen */
    hi = zoneIdx < stg->nzone ? stg->zones[zoneIdx].x : stageLen - 480;
    lo = camMin;
    if (target > hi) target = hi;
    if (target < lo) target = lo;
    if (snap) camX = target;
    else if (camX < target) camX += target - camX > 6 ? 6 : target - camX;
    else if (camX > target) camX -= camX - target > 6 ? 6 : camX - target;
    if (camX > minx + HALF_W - 20 && n == 2) camX = minx + HALF_W - 20;   /* keiner faellt hinten heraus */
    if (camX < 480) camX = 480;
    if (camX > stageLen - 480) camX = stageLen - 480;
    if (camX > camMin) camMin = camX;
}

/* ---- Posen waehlen (jeden Schritt) ---- */
static void fighter_animate(Fighter *f)
{
    int pose = P_GUARD, rate = 700, legs = 0, amp = 16, want;
    const Move *m = &moves[f->mv];
    switch (f->st) {
    case ST_IDLE:
    case ST_ENTER:
        if (f->phase || f->st == ST_ENTER) {
            pose = f->running ? P_RUN : P_WALK;
            legs = 1;
            amp = f->running ? 26 : 16;
            f->walk += f->running ? 190 : 110 + kinds[f->kind].speed * 12;
        }
        if (f->boss && f->kind == FK_RABE && !f->phase) pose = P_STAND;
        break;
    case ST_ATTACK:
        pose = f->mvT < m->wind ? m->poseA : m->poseB;
        rate = f->mvT < m->wind ? 1200 : 2600;
        if ((f->mv == MV_CHARGE || f->mv == MV_HCHARGE) && f->mvT >= m->wind) { legs = 1; amp = 26; f->walk += 220; }
        break;
    case ST_JUMP:
        pose = f->mv ? (f->mvT < moves[f->mv].wind ? moves[f->mv].poseA : moves[f->mv].poseB) : P_JUMP;
        rate = 1800;
        break;
    case ST_HURT: pose = f->pose; rate = 2400; break;
    case ST_FALL:
    case ST_THROWN: pose = P_FALL; rate = 1400; break;
    case ST_DOWN: pose = P_DOWN; rate = 1100; break;
    case ST_GETUP: pose = P_GETUP; rate = 900; break;
    case ST_GRAB:
        pose = f->mv ? (f->mvT < moves[f->mv].wind ? moves[f->mv].poseA : moves[f->mv].poseB) : P_HOLD;
        rate = 1800;
        break;
    case ST_HELD: pose = P_HELD; rate = 1600; break;
    case ST_BLOCK: pose = P_BLOCK; rate = 2000; break;
    case ST_TAUNT: pose = (f->t / 30) & 1 ? P_TAUNT : P_GUARD; break;
    }
    pose_set(f->tgt, pose);
    if (legs) pose_legs(f->tgt, f->walk, amp);
    pose_ease(f->skel.rot, f->tgt, rate);
    f->pose = (f->st == ST_HURT) ? f->pose : (short)pose;
    /* Blickrichtung: zur Seite und ein wenig zur Kamera; beim Drehtritt einmal herum */
    want = f->face > 0 ? 1024 + 170 : 3072 - 170;
    if (f->st == ST_HELD && f->grab >= 0 && F[f->grab].phase == 2) want = F[f->grab].face > 0 ? 1024 + 170 : 3072 - 170;
    if (f->st == ST_ATTACK && f->mv == MV_JSPEC && f->mvT >= m->wind && f->mvT < m->wind + m->act)
        f->yaw = (short)((want + ((f->mvT - m->wind) * 4096) / (m->act / 2)) & 4095);
    else f->yaw = (short)turn_to(f->yaw, want, 360);
}

/* ---- ein Schritt des Spiels (60 je Sekunde) ---- */
static void player_join(int p)
{
    Player *P = &pl[p];
    P->joined = 1;
    P->kind = (short)(p == 0 ? selKind : 1 - pl[0].kind);
    P->lives = 2;
    P->score = 0;
    P->nextLife = 50000;
    P->enemy = -1;
    P->continueT = 0;
    player_spawn(p, state == S_PLAY);
}

static void play_step(void)
{
    int i, p;
    if (hitstop) {                                      /* Trefferstopp: alles steht kurz still */
        hitstop--;
        if (shake) shake--;
        return;
    }
    for (p = 0; p < 2; p++) player_step(p);
    for (i = 2; i < MAXF; i++) if (F[i].used) enemy_step(&F[i]);
    separate();
    for (p = 0; p < 2; p++)
        if (pl[p].alive && fighter_active(&F[p])) {
            if (F[p].st != ST_HELD && F[p].st != ST_FALL && F[p].st != ST_THROWN) keep_inside(&F[p]);
            push_props(&F[p]);
        }
    for (i = 0; i < MAXF; i++) if (F[i].used) fighter_animate(&F[i]);
    for (i = 0; i < nprops; i++) if (props[i].shake) props[i].shake--;
    shots_update();
    items_update();
    fx_update();
    zones_update();
    camera_update(0);
    players_life();
    stageTime++;
    if (shake) shake--;
    if (msgTime) msgTime--;
    if (bossIntro) bossIntro--;
    for (p = 0; p < 2; p++) if (pl[p].enemyT) pl[p].enemyT--;
    for (p = 0; p < 2; p++) pl[p].pressed = 0;          /* jeder Tastendruck zaehlt nur einmal */
    /* zweiter Spieler steigt ein, Fortsetzung */
    if (!pl[1].joined && pad_pressed(1, PADstart)) { player_join(1); message("BEN IST DABEI!", 80); if (pl[1].kind == FK_JULE) message("JULE IST DABEI!", 80); }
    for (p = 0; p < 2; p++)
        if (pl[p].joined && !pl[p].alive && pl[p].continueT > 0 && credits > 0 && pad_pressed(p, PADstart)) {
            credits--;
            pl[p].lives = 2;
            pl[p].score = 0;
            pl[p].nextLife = 50000;
            player_spawn(p, 1);
        }
    if ((!pl[0].joined || (!pl[0].alive && !pl[0].continueT)) && (!pl[1].joined || (!pl[1].alive && !pl[1].continueT))) {
        state = S_OVER;
        stateTime = 0;
        music_stop();
    }
}

/* ================================================================== Abschnitt beginnen */

static void fighters_clear(void)
{
    int i;
    for (i = 0; i < MAXF; i++) { F[i].used = 0; F[i].st = ST_DEAD; F[i].grab = -1; }
    for (i = 0; i < MAXSHOT; i++) shots[i].used = 0;
    for (i = 0; i < MAXITEM; i++) items[i].used = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
}

static void stage_start(int s)
{
    int p;
    stageNo = s;
    stage_build();
    fighters_clear();
    zoneIdx = zoneActive = zoneSpawned = goT = bossIntro = 0;
    bossF = -1;
    camX = camMin = 480;
    stageTime = 0;
    hitstop = shake = msgTime = 0;
    for (p = 0; p < 2; p++) if (pl[p].joined) { player_spawn(p, 0); pl[p].enemyT = 0; }
    camera_update(1);
}

static void game_new(int s)
{
    pl[0].joined = pl[1].joined = 0;
    pl[0].alive = pl[1].alive = 0;
    credits = 3;
    stageNo = s;
    player_join(0);
    stage_start(s);
    pl[0].score = 0;
}

/* ================================================================== Zeichnen: Welt */

static void draw_fighter(Fighter *f)
{
    VECTOR pos;
    SVECTOR rot;
    MATRIX w;
    int lum, amount;
    if (!f->used || f->st == ST_DEAD) return;
    if (ABS(f->x - camX) > HALF_W + 400) return;
    if (f->inv > 0 && f->inv < INV_GETUP + 1 && is_player(f) && (frame & 2)) return;   /* blinkt */
    if (f->ko && f->st == ST_DOWN && f->t > 30 && (frame & 2)) return;
    pos.vx = f->x;
    pos.vy = f->y + poseDrop[f->pose];
    pos.vz = f->z;
    rot.vx = rot.vz = 0;
    rot.vy = f->yaw;
    skel_update(&f->skel);
    r3d_object_matrix(&w, &pos, &rot);
    /* im Dunkeln dunkler; ein Treffer laesst kurz hell aufblitzen */
    lum = lum_at(f->x, f->z);
    amount = (150 - lum) * 12;
    if (f->flash) r3d_set_shade(1400, 255, 240, 220);
    else if (amount > 0) r3d_set_shade(amount > 1500 ? 1500 : amount, stg->fog[0] >> 2, stg->fog[1] >> 2, stg->fog[2] >> 1);
    r3d_draw_mesh_bones(&meshFig[f->kind], f->skel.mat, &w);
    r3d_set_shade(0, 0, 0, 0);
    if (stg->fogFar > stg->fogNear) r3d_set_fog(stg->fogNear, stg->fogFar, stg->fog[0], stg->fog[1], stg->fog[2]);
    pos.vy = 0;
    r3d_shadow(&pos, kinds[f->kind].radius + 12 + (f->y < -40 ? -8 : 0), 90);
    if (f->st == ST_GETUP && f->ko == 0 && f->boss == 0 && f->t < 12 && (frame & 4)) {
        VECTOR s = pos;
        s.vy = -kinds[f->kind].height - 10;
        fx_quad(&s, 12, 96, 32, 16, 120, 110, 40, 1, -40);          /* Sterne ueber dem Kopf */
    }
}

static void draw_world(void)
{
    int i;
    camera_apply();
    draw_stage();
    for (i = 0; i < MAXF; i++) draw_fighter(&F[i]);
    for (i = 0; i < MAXITEM; i++) if (items[i].used) {
        Item *it = &items[i];
        VECTOR s;
        draw_scaled(&meshItem[it->kind], it->x, it->y - 6 + ((isin(it->t * 60) * 5) >> 12), it->z, it->t * 40, it->kind == IT_SCHWEIN ? 9000 : 12288);
        s.vx = it->x; s.vy = 0; s.vz = it->z;
        r3d_shadow(&s, 22, 60);
        if ((it->t & 31) < 6) {
            s.vy = -40;
            fx_quad(&s, 14, 80, 32, 16, 110, 100, 70, 1, -30);
        }
    }
    for (i = 0; i < MAXSHOT; i++) if (shots[i].used) {
        Shot *s = &shots[i];
        VECTOR q;
        q.vx = s->x; q.vy = s->y; q.vz = s->z;
        if (s->kind == SHOT_BOTTLE) {
            SVECTOR r;
            MATRIX w;
            int a, b;
            r.vx = 0; r.vy = 0; r.vz = (short)(s->t * 300);
            r3d_object_matrix(&w, &q, &r);
            for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) w.m[a][b] = (short)((w.m[a][b] * 9000) >> 12);
            r3d_draw_mesh_matrix(&meshBottle, 0, &w);
            q.vy = 0;
            r3d_shadow(&q, 14, 50);
        } else {
            fx_quad(&q, 34, (s->t >> 2) & 1 ? 32 : 0, 32, 32, 110, 110, 110, 2, -20);   /* Kraehe, subtraktiv */
        }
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

/* Bild aus hud.png: Portraets 24 x 24 (Zeile 0, das elfte in Zeile 24), Bildchen 16 x 16 */
static void portrait(int x, int y, int kind)
{
    if (kind < 10) gfx_sprite_part(&texHud, x, y, kind * 24, 0, 24, 24, 1);
    else gfx_sprite_part(&texHud, x, y, 0, 24, 24, 24, 1);
}

static void icon(int x, int y, int i) { gfx_sprite_part(&texHud, x, y, 24 + i * 16, 24, 16, 16, 1); }

static void draw_player_panel(int p)
{
    Player *P = &pl[p];
    int x = p ? 164 : 6;
    hud_panel(x, 6, 150, 38, 3);
    if (!P->joined) {
        if (frame & 32) FntPrint(sP[p], "  2P: START");
        return;
    }
    portrait(x + 4, 10, P->kind);
    if (!P->alive) {
        if (P->continueT > 0 && credits > 0) FntPrint(sP[p], "WEITER? %d", P->continueT / 60);
        else FntPrint(sP[p], "ENDE");
    } else {
        FntPrint(sP[p], "%s", P->kind == FK_JULE ? "JULE" : "BEN ");
        hud_bar(x + 32, 20, 112, 6, F[p].hp, F[p].hpMax, F[p].hp < 30 ? 230 : 240, F[p].hp < 30 ? 60 : 200, 40, 2);
        icon(x + 104, 7, 5);
        FntPrint(sP[p], "       x%d", P->lives);
    }
    hud_number(x + 74, 28, (int)(P->score % 10000000L), 7, 250, 230, 160, 2);
    /* der zuletzt getroffene Gegner */
    if (P->enemyT && P->enemy >= 2 && F[P->enemy].used && !F[P->enemy].boss) {
        Fighter *e = &F[P->enemy];
        hud_panel(x, 46, 150, 14, 3);
        FntPrint(sE[p], "%s", fighter_name(e));
        hud_bar(x + 70, 50, 76, 5, e->hp, e->hpMax, 220, 80, 50, 2);
    }
}

static void draw_hud(void)
{
    draw_player_panel(0);
    draw_player_panel(1);
    /* Endgegner unten */
    if (bossF >= 0 && F[bossF].used && F[bossF].boss) {
        Fighter *b = &F[bossF];
        int i, other = -1;
        for (i = 2; i < MAXF; i++) if (i != bossF && F[i].used && F[i].boss) other = i;
        hud_panel(36, 212, 248, 20, 3);
        FntPrint(sBoss, "%s", other >= 0 ? "PIT UND PAT" : fighter_name(b));
        hud_bar(144, 217, other >= 0 ? 64 : 134, 8, b->hp, b->hpMax, 200, 40, 40, 2);
        if (other >= 0) hud_bar(214, 217, 64, 8, F[other].hp, F[other].hpMax, 60, 80, 200, 2);
    }
    /* weiter! */
    if (goT && (frame & 16)) {
        gfx_sprite_part(&texHud, 222, 100, 0, 40, 64, 24, 1);
        gfx_sprite_part(&texHud, 286, 100, 64, 40, 24, 24, 1);
    }
    if (bossIntro > 20 && bossF >= 0 && !F[bossF].ko) {
        static const char *const who[] = { "HINNERK, DER KRANFUEHRER", "PIT UND PAT, DIE ZWILLINGE", "KONRAD RABE, DER BOSS" };
        static const char *const say[] = { "HIER WIRD NUR GELOESCHT!", "ZU ZWEIT SCHLAEGT SICHS BESSER!", "DIE STADT GEHOERT DEN KRAEHEN!" };
        hud_panel(30, 150, 260, 44, 3);
        portrait(36, 160, F[bossF].kind);
        if (stageNo == 1) portrait(60, 160, FK_PAT);
        print_centered(sMsg, who[stageNo], 30);
        print_centered(sMsg, say[stageNo], 30);
    } else if (msgTime) print_centered(sMsg, msgText, 30);
}

/* ================================================================== Bildschirme */

static const char *const storyText[3][8] = {
    { "MOEWENHAFEN, SOMMER 1986.", "", "DIE KRAEHEN HABEN SICH DEN", "HAFEN GENOMMEN. IHR BOSS", "KONRAD RABE KASSIERT BEI", "JEDER BUDE AB - AUCH BEI", "DEN ELTERN VON JULE UND", "BEN HARTMANN. JETZT REICHTS." },
    { "HINNERK LIEGT IM HAFEN-", "BECKEN, DIE KRAEHEN SIND", "IN DIE ALTE MARKTHALLE", "GEFLOHEN.", "", "DORT WARTEN PIT UND PAT,", "RABES ZWILLINGE. IMMER", "ZU ZWEIT. IMMER VON HINTEN." },
    { "DIE MARKTHALLE IST FREI.", "", "BLEIBT DER JAHRMARKT AUF", "DER SOMMERWIESE. ZWISCHEN", "KARUSSELL UND RIESENRAD", "WARTET KONRAD RABE MIT", "SEINEM STOCK UND SEINEN", "KRAEHEN. LETZTE RUNDE." },
};

static void draw_title(void)
{
    gfx_sprite(&texLogo, 160 - texLogo.w / 2, 30, 2);
    if (menuPage == 0) {
        FntPrint(sMenu, "\n\n\n\n\n");
        FntPrint(sMenu, "     %c SPIEL STARTEN\n\n", menuSel == 0 ? '>' : ' ');
        if (haveSave && save.stage > 0) FntPrint(sMenu, "     %c WEITER AB ABSCHNITT %d\n\n", menuSel == 1 ? '>' : ' ', save.stage + 1);
        else FntPrint(sMenu, "\n\n");
        FntPrint(sMenu, "     %c STEUERUNG\n\n\n", menuSel == 2 ? '>' : ' ');
        if (save.best) FntPrint(sMenu, "       BESTWERT %ld\n", save.best);
    } else {
        hud_panel(28, 56, 264, 128, 3);
        FntPrint(sMenu, "STEUERKREUZ  LAUFEN\n");
        FntPrint(sMenu, "  2X TIPPEN  RENNEN\n");
        FntPrint(sMenu, "VIERECK      SCHLAGEN (KETTE)\n");
        FntPrint(sMenu, "  IM RENNEN  ANGRIFF AUS DEM LAUF\n");
        FntPrint(sMenu, "X            SPRINGEN\n");
        FntPrint(sMenu, "  DANN []    SPRUNGANGRIFF\n");
        FntPrint(sMenu, "DREIECK      SPEZIAL (KOSTET\n");
        FntPrint(sMenu, "             LEBEN, WENN ER TRIFFT)\n");
        FntPrint(sMenu, "GEGEN GEGNER LAUFEN = GREIFEN\n");
        FntPrint(sMenu, "  DANN []    KNIE / KOPFSTOSS\n");
        FntPrint(sMenu, "  KREIS      WERFEN\n");
        FntPrint(sMenu, "2. CONTROLLER: START = EINSTEIGEN\n");
    }
}

static void title_input(void)
{
    int canCont = haveSave && save.stage > 0;
    if (menuPage) {
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) { menuPage = 0; sound_fx(&sndMove, 0x2000); }
        return;
    }
    if (pad_repeat(0, PADLup)) { menuSel = menuSel == 2 && !canCont ? 0 : menuSel > 0 ? menuSel - 1 : 2; sound_fx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown)) { menuSel = menuSel == 0 && !canCont ? 2 : menuSel < 2 ? menuSel + 1 : 0; sound_fx(&sndMove, 0x2000); }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 2) { menuPage = 1; return; }
        stageNo = menuSel == 1 ? save.stage : 0;
        selKind = haveSave ? save.kind : FK_JULE;
        state = S_SELECT;
        stateTime = 0;
    }
}

static void draw_select(void)
{
    int k;
    hud_panel(24, 40, 272, 150, 3);
    FntPrint(sMenu, "       WER PRUEGELT SICH DURCH?\n\n\n\n\n\n\n");
    for (k = 0; k < 2; k++) {
        int x = k ? 196 : 76;
        if (selKind == k && (frame & 16)) gfx_rect(x - 4, 76, 32, 32, 240, 200, 60, 2);
        portrait(x, 80, k);
    }
    FntPrint(sMenu, " JULE HARTMANN      BEN HARTMANN\n");
    FntPrint(sMenu, " SCHNELL, TRITTE    STARK, BOXT\n");
    FntPrint(sMenu, " KETTE AUS 4        KETTE AUS 3\n");
    FntPrint(sMenu, " DREHTRITT          BODENSCHLAG\n\n");
    FntPrint(sMenu, "    LINKS/RECHTS, X = LOS\n");
    FntPrint(sMenu, " 2. CONTROLLER: START = ZU ZWEIT\n");
}

static void draw_story(void)
{
    int i;
    hud_panel(24, 50, 272, 124, 3);
    for (i = 0; i < 8; i++) FntPrint(sMenu, "%s\n", storyText[stageNo][i]);
    FntPrint(sMenu, "\n            X = LOS\n");
}

static void draw_intro(void)
{
    hud_panel(50, 84, 220, 54, 3);
    FntPrint(sMenu, "\n\n\n\n");
    {
        char buf[32];
        sprintf(buf, "ABSCHNITT %d", stageNo + 1);
        print_centered(sMenu, buf, 30);
    }
    print_centered(sMenu, stg->name, 30);
    print_centered(sMenu, stg->place, 30);
}


static void draw_clear(void)
{
    hud_panel(40, 70, 240, 90, 3);
    FntPrint(sMenu, "\n\n\n");
    print_centered(sMenu, "ABSCHNITT GESCHAFFT!", 30);
    FntPrint(sMenu, "\n");
    if (stateTime > 40) { char b[32]; sprintf(b, "ZEITBONUS   %d", stageTime < 60 * 300 ? (60 * 300 - stageTime) / 6 : 0); print_centered(sMenu, b, 30); }
    if (stateTime > 80) { char b[32]; sprintf(b, "LEBENSBONUS %d", (F[0].used ? F[0].hp : 0) * 50 + (F[1].used ? F[1].hp : 0) * 50); print_centered(sMenu, b, 30); }
}

static void draw_pause(void)
{
    hud_panel(80, 90, 160, 50, 3);
    FntPrint(sMenu, "\n\n\n\n\n");
    print_centered(sMenu, "PAUSE", 30);
    print_centered(sMenu, "SELECT = ZUM TITEL", 30);
}

static int endScroll;
static const char *const endText[] = {
    "KONRAD RABE IST BESIEGT.", "", "DIE KRAEHEN FLIEGEN DAVON,", "UND AUF DER SOMMERWIESE",
    "DREHT SICH DAS RIESENRAD", "WIEDER FUER ALLE.", "", "JULE UND BEN GEWINNEN", "AN DER LOSBUDE IHRER ELTERN",
    "EINEN RIESIGEN TEDDY.", "", "", "FAUSTREGEL", "", "EIN BEISPIEL FUER DIE", "PS1 IDE - MIT PS1LIB", "",
    "MODELLE, BILDER, MUSIK", "UND GERAEUSCHE ENTSTEHEN", "IN TOOLS/GEN-ASSETS", "", "", "DANKE FUERS SPIELEN!", 0 };

static void draw_end(void)
{
    int i, y = 200 - endScroll / 2;
    hud_panel(24, 20, 272, 200, 3);
    for (i = 0; endText[i]; i++, y += 10)
        if (y >= 28 && y < 204) {
            int n = 0, k;
            while (endText[i][n]) n++;
            for (k = 0; k < (30 - n) / 2; k++) FntPrint(sMenu, " ");
            FntPrint(sMenu, "%s", endText[i]);
            FntPrint(sMenu, "\n");
        }
}

/* ================================================================== Hauptschleife */

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_HAFEN, &texStage[0]);
    gfx_load_tim((u_long *)ASSET_HALLE, &texStage[1]);
    gfx_load_tim((u_long *)ASSET_JAHRMARKT, &texStage[2]);
    gfx_load_tim((u_long *)ASSET_HUD, &texHud);
    gfx_load_tim((u_long *)ASSET_FX, &texFx);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    mesh_load(&meshFig[FK_JULE], (u_long *)ASSET_JULE);
    mesh_load(&meshFig[FK_BEN], (u_long *)ASSET_BEN);
    mesh_load(&meshFig[FK_KRAEHE], (u_long *)ASSET_KRAEHE);
    mesh_load(&meshFig[FK_KRAEHE2], (u_long *)ASSET_KRAEHE2);
    mesh_load(&meshFig[FK_SPATZ], (u_long *)ASSET_SPATZ);
    mesh_load(&meshFig[FK_ELSTER], (u_long *)ASSET_ELSTER);
    mesh_load(&meshFig[FK_RAUFBOLD], (u_long *)ASSET_RAUFBOLD);
    mesh_load(&meshFig[FK_HINNERK], (u_long *)ASSET_HINNERK);
    mesh_load(&meshFig[FK_PIT], (u_long *)ASSET_PIT);
    mesh_load(&meshFig[FK_PAT], (u_long *)ASSET_PAT);
    mesh_load(&meshFig[FK_RABE], (u_long *)ASSET_RABE);
    mesh_load(&meshProp[PK_CRATE], (u_long *)ASSET_HOLZKISTE);
    mesh_load(&meshProp[PK_DRUM], (u_long *)ASSET_OELFASS);
    mesh_load(&meshProp[PK_FISHBOX], (u_long *)ASSET_FISCHKISTEN);
    mesh_load(&meshProp[PK_BOLLARD], (u_long *)ASSET_POLLER);
    mesh_load(&meshProp[PK_LAMP], (u_long *)ASSET_HAFENLAMPE);
    mesh_load(&meshProp[PK_STALL], (u_long *)ASSET_MARKTSTAND);
    mesh_load(&meshProp[PK_FRUIT], (u_long *)ASSET_OBSTKISTE);
    mesh_load(&meshProp[PK_PILLAR], (u_long *)ASSET_HALLENSAEULE);
    mesh_load(&meshProp[PK_HLAMP], (u_long *)ASSET_HAENGELAMPE);
    mesh_load(&meshProp[PK_CUTTER], (u_long *)ASSET_KUTTER);
    mesh_load(&meshProp[PK_CRANE], (u_long *)ASSET_HAFENKRAN);
    mesh_load(&meshProp[PK_CONTAINER], (u_long *)ASSET_CONTAINER);
    mesh_load(&meshProp[PK_CAROUSEL], (u_long *)ASSET_KARUSSELL);
    mesh_load(&meshProp[PK_WHEEL], (u_long *)ASSET_RIESENRAD);
    mesh_load(&meshGondola, (u_long *)ASSET_GONDEL);
    mesh_load(&meshWheelLegs, (u_long *)ASSET_RADFUSS);
    mesh_load(&meshItem[IT_APFEL], (u_long *)ASSET_APFEL);
    mesh_load(&meshItem[IT_FISCH], (u_long *)ASSET_FISCHBROETCHEN);
    mesh_load(&meshItem[IT_WURST], (u_long *)ASSET_BRATWURST);
    mesh_load(&meshItem[IT_MUENZEN], (u_long *)ASSET_MUENZEN);
    mesh_load(&meshItem[IT_SCHWEIN], (u_long *)ASSET_GLUECKSSCHWEIN);
    mesh_load(&meshBottle, (u_long *)ASSET_FLASCHE);
    mesh_load(&meshSplinter, (u_long *)ASSET_SPLITTER);
    sound_load_vag((u_char *)ASSET_SCHLAG, &sndSwing);
    sound_load_vag((u_char *)ASSET_TRITT, &sndKick);
    sound_load_vag((u_char *)ASSET_TREFFER, &sndHit);
    sound_load_vag((u_char *)ASSET_TREFFER_SCHWER, &sndHitHeavy);
    sound_load_vag((u_char *)ASSET_BLOCK, &sndBlock);
    sound_load_vag((u_char *)ASSET_STURZ, &sndFall);
    sound_load_vag((u_char *)ASSET_SPRUNG, &sndJump);
    sound_load_vag((u_char *)ASSET_LANDUNG, &sndLand);
    sound_load_vag((u_char *)ASSET_GRIFF, &sndGrab);
    sound_load_vag((u_char *)ASSET_WURF, &sndThrow);
    sound_load_vag((u_char *)ASSET_HOLZ, &sndWood);
    sound_load_vag((u_char *)ASSET_FASS, &sndDrum);
    sound_load_vag((u_char *)ASSET_GLAS, &sndGlass);
    sound_load_vag((u_char *)ASSET_ESSEN, &sndEat);
    sound_load_vag((u_char *)ASSET_MUENZE, &sndCoin);
    sound_load_vag((u_char *)ASSET_LEBEN, &sndLife);
    sound_load_vag((u_char *)ASSET_LOS, &sndGo);
    sound_load_vag((u_char *)ASSET_AUA, &sndHurt);
    sound_load_vag((u_char *)ASSET_KO, &sndKo);
    sound_load_vag((u_char *)ASSET_BOSS_RUF, &sndBoss);
    sound_load_vag((u_char *)ASSET_STAMPFEN, &sndStomp);
    sound_load_vag((u_char *)ASSET_KRAECHZEN, &sndCrow);
    sound_load_vag((u_char *)ASSET_SPEZIAL, &sndSpecial);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

static void to_title(void)
{
    state = S_TITLE;
    menuPage = 0;
    menuSel = haveSave && save.stage > 0 ? 1 : 0;
    fighters_clear();
    pl[0].joined = pl[1].joined = 0;
    pl[0].alive = pl[1].alive = 0;
    stage_start(0);
    msgTime = 0;
    music_play(&trackTitle, 1);
}

static void input_latch(void)
{
    int p;
    for (p = 0; p < 2; p++) {
        u_short h = 0, pr = 0;
        static const u_short keys[] = { PADLup, PADLdown, PADLleft, PADLright, PADRup, PADRdown, PADRleft, PADRright, PADstart, PADselect };
        int k;
        for (k = 0; k < 10; k++) {
            if (pad_held(p, keys[k])) h |= keys[k];
            if (pad_pressed(p, keys[k])) pr |= keys[k];
        }
        pl[p].held = h;
        pl[p].pressed |= pr;
    }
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
    r3d_set_projection(PROJ);
    r3d_set_clip(1);
    r3d_set_draw_distance(6000);
    sP[0] = gfx_text_open(38, 10, 120, 8);
    sP[1] = gfx_text_open(196, 10, 120, 8);
    sE[0] = gfx_text_open(10, 49, 64, 8);
    sE[1] = gfx_text_open(168, 49, 64, 8);
    sBoss = gfx_text_open(42, 218, 96, 8);
    sMsg = gfx_text_open(40, 118, 240, 16);
    sMenu = gfx_text_open(32, 60, 264, 136);

    haveSave = card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1;
    if (!haveSave) {
        u_char *p = (u_char *)&save;
        for (i = 0; i < (int)sizeof save; i++) p[i] = 0;
    }
    to_title();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 2) steps = 2;            /* lieber kurz langsamer als ein Aufschaukeln */
        input_latch();

        switch (state) {
        case S_TITLE:
        case S_SELECT:
        case S_STORY:
            frame += steps;
            camX = 700 + ((isin(frame * 3) * 260) >> 12);
            for (i = 0; i < steps; i++) fx_update();
            draw_world();
            if (state == S_TITLE) { draw_title(); title_input(); }
            else if (state == S_SELECT) {
                draw_select();
                if (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright)) { selKind ^= 1; sound_fx(&sndMove, 0x2000); }
                if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
                    sound_fx(&sndSelect, 0x2800);
                    game_new(stageNo);
                    if (pad_held(1, PADstart)) player_join(1);
                    state = S_STORY;
                    stateTime = 0;
                }
            } else {
                draw_story();
                if (stateTime++ > 20 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
                    sound_fx(&sndSelect, 0x2800);
                    state = S_INTRO;
                    stateTime = 0;
                    music_play(&trackStage[stageNo], 1);
                    camera_update(1);
                }
            }
            break;
        case S_INTRO:
            for (i = 0; i < steps; i++) {
                int j;
                frame++;
                stateTime++;
                for (j = 0; j < MAXF; j++) if (F[j].used) fighter_animate(&F[j]);
            }
            draw_world();
            draw_intro();
            if (stateTime > 130) {
                state = S_PLAY;
                for (i = 0; i < 2; i++) pl[i].pressed = 0;
                message("LOS!", 60);
                sound_fx(&sndGo, 0x3000);
            }
            break;
        case S_PLAY:
            for (i = 0; i < steps && state == S_PLAY; i++) {
                frame++;
                play_step();
            }
            if (state == S_PLAY && pad_pressed(0, PADstart) && pl[0].alive) {
                state = S_PAUSE;
                music_pause();
                sound_fx(&sndMove, 0x2000);
            }
            draw_world();
            if (state != S_END) draw_hud();
            break;
        case S_PAUSE:
            if (pad_pressed(0, PADstart)) { state = S_PLAY; music_resume(); for (i = 0; i < 2; i++) pl[i].pressed = 0; }
            else if (pad_pressed(0, PADselect)) to_title();
            draw_world();
            draw_hud();
            draw_pause();
            break;
        case S_CLEAR:
            for (i = 0; i < steps; i++) {
                int j;
                frame++;
                stateTime++;
                fx_update();
                for (j = 0; j < MAXF; j++) if (F[j].used) fighter_animate(&F[j]);
            }
            draw_world();
            draw_hud();
            draw_clear();
            if (stateTime > 220) {
                int p, bonus = (stageTime < 60 * 300 ? (60 * 300 - stageTime) / 6 : 0);
                for (p = 0; p < 2; p++) if (pl[p].joined && pl[p].alive) add_score(&F[p], bonus + F[p].hp * 50);
                if (stageNo + 1 < ST_COUNT) {
                    int keep0 = pl[0].alive, keep1 = pl[1].alive;
                    stageNo++;
                    save.stage = (u_char)stageNo;
                    save.kind = (u_char)pl[0].kind;
                    save_store();
                    haveSave = 1;
                    stage_start(stageNo);
                    if (!keep0 && pl[0].joined) { pl[0].alive = 0; F[0].used = 0; }
                    if (!keep1 && pl[1].joined) { pl[1].alive = 0; F[1].used = 0; }
                    state = S_STORY;
                    stateTime = 0;
                } else {
                    long best = pl[0].score > pl[1].score ? pl[0].score : pl[1].score;
                    if (best > save.best) save.best = best;
                    save.stage = 0;
                    save_store();
                    haveSave = 1;
                    state = S_END;
                    stateTime = 0;
                    endScroll = 0;
                    music_play(&trackTitle, 1);
                }
            }
            break;
        case S_OVER:
            for (i = 0; i < steps; i++) { frame++; stateTime++; fx_update(); }
            draw_world();
            hud_panel(70, 96, 180, 40, 3);
            FntPrint(sMenu, "\n\n\n\n\n");
            print_centered(sMenu, "SPIEL VORBEI", 30);
            print_centered(sMenu, "DIE KRAEHEN LACHEN...", 30);
            if (stateTime > 240 || (stateTime > 60 && pad_pressed(0, PADRdown))) {
                long best = pl[0].score > pl[1].score ? pl[0].score : pl[1].score;
                if (best > save.best) { save.best = best; save_store(); haveSave = 1; }
                to_title();
            }
            break;
        case S_END:
            for (i = 0; i < steps; i++) { frame++; stateTime++; endScroll++; }
            camX = 480 + ((stageLen - 960) * (long)(stateTime % 3000)) / 3000;
            draw_world();
            draw_end();
            if (endScroll > 2 * (200 + 24 * 10) && pad_pressed(0, PADRdown)) to_title();
            break;
        }
        gfx_frame_end();
    }
    return 0;
}
