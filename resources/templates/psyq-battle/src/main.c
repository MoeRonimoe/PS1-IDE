/*
 * MONDKLINGE - Rundenkampf-RPG in 3D - Vorlage der PS1 IDE
 *
 * Der Schattenritter hat die Mondklinge aus dem Tempel geraubt. Runa (Kriegerin), Elio
 * (Magier) und Ilva (Heilerin) folgen ihm in sechs Kaempfen vom Waldrand bis zum Mondtempel.
 * Zwischen den Kaempfen rastet die Gruppe im Lager: dort erholt sie sich und speichert.
 *
 * Steuerung:  Steuerkreuz = waehlen, X = bestaetigen, Kreis = zurueck,
 *             L1/R1 = Kamera drehen (im Kampf), START = Pause
 *
 * Was hier gezeigt wird:
 *   - Zugreihenfolge nach Tempo: jede Figur hat eine Wartezeit, wer zuerst bei 0 ist, ist
 *     dran. Die Leiste oben zeigt die naechsten Zuege. Beim Waehlen eines Befehls zeigt ein
 *     Pfeil, wann der Held wieder dran ist (ABWEHR geht schnell, MONDHIEB dauert laenger)
 *   - Kampfmenue mit Untermenues fuer Techniken, Zauber und Gegenstaende, Zielwahl
 *   - Elemente Feuer, Frost und Blitz mit Schwaechen (doppelter Schaden) und Resistenzen
 *     (halber Schaden), Zustaende Gift, Schlaf, Schutz und Abwehr
 *   - Helden, Steinwaechter und Schattenritter haben Bones (skel.h): Posen als Tabellen in
 *     Grad, weich ueberblendet, die Fuesse bleiben auf dem Boden. Die kleinen Monster sind
 *     feste Meshes, die per Matrix gestaucht, geneigt und beim Verschwinden geschrumpft werden
 *   - Effekte als additive Billboards (Feuer, Eis, Funken, Licht), Blitze mit r3d_line,
 *     Schadenszahlen als Sprites, eine Kamera, die zum Geschehen faehrt
 *   - Erfahrung, Stufenaufstieg mit neuen Faehigkeiten, Lager zwischen den Kaempfen,
 *     Spielstand auf der Memory Card, Musik als XA, Sounds als VAG
 *
 * Einheiten: 100 = 1 Meter. y zeigt nach UNTEN (oben ist negativ). Winkel: 4096 = 360 Grad,
 * 0 = Blick nach +z, 1024 = nach +x. Die Gruppe steht rechts (x > 0) und schaut nach -x.
 * Zeiten laufen in Dritteln eines Bildes (F(n) = n Bilder): bei TEMPO SCHNELL zaehlt jedes
 * Bild 5 statt 3, so laufen Animationen und Kampfablauf gemeinsam schneller.
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"

#define iabs(a) ((a) < 0 ? -(a) : (a))
#define F(n)    ((n) * 3)                   /* n Bilder in Spielzeit (Drittel) */
#define DEG(d)  (((d) * 91) >> 3)           /* Grad -> Winkel (4096 = 360 Grad) */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned long rndState = 20261227;
static int rnd(int n)
{
    rndState = rndState * 1103515245 + 12345;
    return (int)((rndState >> 16) & 0x7fff) % n;
}

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

/* ================================================================== Regeln */

enum { E_NONE, E_FIRE, E_ICE, E_BOLT };
#define EB(e) (1 << (e))

/* Ziel aus Sicht des Handelnden: ENEMY = einer von der anderen Seite, ALLY = einer der eigenen */
enum { TG_ENEMY, TG_ENEMIES, TG_ALLY, TG_ALLIES, TG_DEAD, TG_SELF };
enum { AK_PHYS, AK_MAGIC, AK_HEAL, AK_REVIVE, AK_SHIELD, AK_SLEEP, AK_POISON, AK_DRAIN, AK_GUARD, AK_MP };
enum { FX_SLASH, FX_FIRE, FX_ICE, FX_BOLT, FX_HEAL, FX_SHIELD, FX_LIFE, FX_POISON, FX_SLEEP, FX_DARK,
       FX_STOMP, FX_POTION, FX_ETHER };

typedef struct {
    const char *name;
    char        kind, target, elem, fx;
    short       power;          /* Hiebe: Prozent des Angriffs; Magie/Heilung: Grundwert */
    char        mp, level;      /* Kosten, ab welcher Stufe                               */
    short       delay;          /* Wartezeit danach in Prozent eines normalen Zuges       */
    const char *desc;
} Skill;

enum {
    SK_ATTACK, SK_SHIELDBASH, SK_WHIRL, SK_MOONCUT,
    SK_FIRE, SK_FROST, SK_BOLT, SK_FIRESTORM,
    SK_HEAL, SK_PROTECT, SK_LIGHTRAIN, SK_LIFE,
    SK_GUARD, SK_POTION, SK_ETHER, SK_HERB,
    SK_SPORES, SK_THORN, SK_WISPFIRE, SK_SLUMBER, SK_FROSTBREATH, SK_STOMP,
    SK_SHADOWCUT, SK_DARKNESS, SK_MOONDRAIN, SK_COUNT
};

static const Skill skills[SK_COUNT] = {
    { "ANGRIFF",      AK_PHYS,   TG_ENEMY,   E_NONE, FX_SLASH,  100,  0, 1, 100, "MIT DER WAFFE ZUSCHLAGEN" },
    { "SCHILDSCHLAG", AK_PHYS,   TG_ENEMY,   E_NONE, FX_SLASH,  110,  4, 1, 100, "SCHLAG, GEGNER ZIEHT SPAETER" },
    { "WIRBEL",       AK_PHYS,   TG_ENEMIES, E_NONE, FX_SLASH,   70,  8, 3, 110, "HIEB GEGEN ALLE GEGNER" },
    { "MONDHIEB",     AK_PHYS,   TG_ENEMY,   E_NONE, FX_SLASH,  220, 12, 5, 140, "STARKER HIEB, DAUERT LAENGER" },
    { "FEUER",        AK_MAGIC,  TG_ENEMY,   E_FIRE, FX_FIRE,    16,  5, 1, 100, "FEUER AUF EINEN GEGNER" },
    { "FROST",        AK_MAGIC,  TG_ENEMY,   E_ICE,  FX_ICE,     16,  5, 1, 100, "EIS AUF EINEN GEGNER" },
    { "BLITZ",        AK_MAGIC,  TG_ENEMY,   E_BOLT, FX_BOLT,    24,  7, 2, 100, "BLITZ AUF EINEN GEGNER" },
    { "FEUERSTURM",   AK_MAGIC,  TG_ENEMIES, E_FIRE, FX_FIRE,    14, 14, 4, 120, "FEUER AUF ALLE GEGNER" },
    { "HEILUNG",      AK_HEAL,   TG_ALLY,    E_NONE, FX_HEAL,    24,  4, 1, 100, "HEILT EINEN, HEBT GIFT AUF" },
    { "SCHUTZ",       AK_SHIELD, TG_ALLY,    E_NONE, FX_SHIELD,   3,  5, 2, 100, "HIEBE TREFFEN NUR HALB" },
    { "LICHTREGEN",   AK_HEAL,   TG_ALLIES,  E_NONE, FX_HEAL,    16, 10, 3, 110, "HEILT DIE GANZE GRUPPE" },
    { "LEBEN",        AK_REVIVE, TG_DEAD,    E_NONE, FX_LIFE,    50, 12, 4, 120, "WECKT EINEN GEFALLENEN AUF" },
    { "ABWEHR",       AK_GUARD,  TG_SELF,    E_NONE, FX_SHIELD,   0,  0, 1,  60, "HALBER SCHADEN, BALD DRAN" },
    { "HEILTRANK",    AK_HEAL,   TG_ALLY,    E_NONE, FX_POTION,  60,  0, 1,  80, "HEILT 60 LP UND GIFT" },
    { "AETHER",       AK_MP,     TG_ALLY,    E_NONE, FX_ETHER,   15,  0, 1,  80, "GIBT 15 MP ZURUECK" },
    { "LEBENSKRAUT",  AK_REVIVE, TG_DEAD,    E_NONE, FX_LIFE,    25,  0, 1,  80, "WECKT MIT 25% LP AUF" },
    { "SPOREN",       AK_POISON, TG_ENEMY,   E_NONE, FX_POISON,   4,  0, 1, 100, "" },
    { "DORNSTOSS",    AK_PHYS,   TG_ENEMY,   E_NONE, FX_SLASH,  150,  0, 1, 110, "" },
    { "IRRFEUER",     AK_MAGIC,  TG_ENEMY,   E_FIRE, FX_FIRE,    14,  0, 1, 100, "" },
    { "SCHLUMMER",    AK_SLEEP,  TG_ENEMY,   E_NONE, FX_SLEEP,    2,  0, 1, 100, "" },
    { "EISATEM",      AK_MAGIC,  TG_ENEMIES, E_ICE,  FX_ICE,     10,  0, 1, 110, "" },
    { "STAMPFER",     AK_PHYS,   TG_ENEMIES, E_NONE, FX_STOMP,   60,  0, 1, 120, "" },
    { "SCHATTENHIEB", AK_PHYS,   TG_ENEMY,   E_NONE, FX_SLASH,  150,  0, 1, 110, "" },
    { "FINSTERNIS",   AK_MAGIC,  TG_ENEMIES, E_NONE, FX_DARK,    16,  0, 1, 120, "" },
    { "MONDSOG",      AK_DRAIN,  TG_ENEMY,   E_NONE, FX_DARK,    22,  0, 1, 100, "" },
};

#define ITEMS 3
static const char itemSkill[ITEMS] = { SK_POTION, SK_ETHER, SK_HERB };

/* ---------------------------------------------------------------- Figuren mit Bones */

#define NB 11
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R };

#if ASSET_RUNA_BONES != NB || ASSET_ELIO_BONES != NB || ASSET_ILVA_BONES != NB || ASSET_RITTER_BONES != NB || \
    ASSET_WAECHTER_BONES != NB || ASSET_RUNA_BONE_SHIN_R != 10 || ASSET_WAECHTER_BONE_HEAD != 2
#error "Die Figuren brauchen die 11 Bones hips, torso, head, uarm_l ... shin_r in dieser Reihenfolge"
#endif

/* Gelenke in der Ruhepose (Modelleinheiten wie im konvertierten Mesh, y nach unten).
   tools/gen-assets/models.js gibt sie beim Erzeugen der Modelle mit aus. */
static const SkelBone runaBones[NB] = {
    { -1, {0, -83, 0} }, { B_HIPS, {0, -93, 0} }, { B_TORSO, {0, -138, 0} },
    { B_TORSO, {-20, -130, 0} }, { B_UARM_L, {-20, -105, 0} }, { B_TORSO, {20, -130, 0} }, { B_UARM_R, {20, -105, 0} },
    { B_HIPS, {-9, -83, 0} }, { B_THIGH_L, {-9, -45, 0} }, { B_HIPS, {9, -83, 0} }, { B_THIGH_R, {9, -45, 0} },
};
static const SkelBone elioBones[NB] = {
    { -1, {0, -86, 0} }, { B_HIPS, {0, -96, 0} }, { B_TORSO, {0, -142, 0} },
    { B_TORSO, {-21, -134, 0} }, { B_UARM_L, {-21, -108, 0} }, { B_TORSO, {21, -134, 0} }, { B_UARM_R, {21, -108, 0} },
    { B_HIPS, {-10, -86, 0} }, { B_THIGH_L, {-10, -46, 0} }, { B_HIPS, {10, -86, 0} }, { B_THIGH_R, {10, -46, 0} },
};
static const SkelBone ilvaBones[NB] = {
    { -1, {0, -82, 0} }, { B_HIPS, {0, -91, 0} }, { B_TORSO, {0, -135, 0} },
    { B_TORSO, {-20, -127, 0} }, { B_UARM_L, {-20, -103, 0} }, { B_TORSO, {20, -127, 0} }, { B_UARM_R, {20, -103, 0} },
    { B_HIPS, {-9, -82, 0} }, { B_THIGH_L, {-9, -44, 0} }, { B_HIPS, {9, -82, 0} }, { B_THIGH_R, {9, -44, 0} },
};
static const SkelBone ritterBones[NB] = {
    { -1, {0, -105, 0} }, { B_HIPS, {0, -117, 0} }, { B_TORSO, {0, -173, 0} },
    { B_TORSO, {-27, -163, 0} }, { B_UARM_L, {-27, -132, 0} }, { B_TORSO, {27, -163, 0} }, { B_UARM_R, {27, -132, 0} },
    { B_HIPS, {-12, -105, 0} }, { B_THIGH_L, {-12, -56, 0} }, { B_HIPS, {12, -105, 0} }, { B_THIGH_R, {12, -56, 0} },
};
static const SkelBone waechterBones[NB] = {
    { -1, {0, -90, 0} }, { B_HIPS, {0, -102, 0} }, { B_TORSO, {0, -170, 0} },
    { B_TORSO, {-44, -156, 0} }, { B_UARM_L, {-44, -124, 0} }, { B_TORSO, {44, -156, 0} }, { B_UARM_R, {44, -124, 0} },
    { B_HIPS, {-18, -90, 0} }, { B_THIGH_L, {-18, -52, 0} }, { B_HIPS, {18, -90, 0} }, { B_THIGH_R, {18, -52, 0} },
};

/* Posen in Grad, je Bone {x, y, z} (wie in der Pruegelspiel-Vorlage):
 *   x: Arme und Beine (haengen nach unten) schwingen bei x > 0 nach vorn, das Schienbein
 *      knickt bei x < 0 nach hinten; Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: Drehung um die Hochachse.  z: linker Arm/linkes Bein z > 0 nach aussen, rechts z < 0.
 * Schwert und Stab zeigen in der Ruhepose nach vorn: ist der Unterarm um 90 Grad gehoben,
 * steht der Stab senkrecht. */
enum { P_IDLE_W, P_IDLE_M, P_RUN1, P_RUN2, P_WIND, P_SWING, P_CAST, P_THRUST, P_HURT, P_GUARD,
       P_KO, P_WIN, P_ITEM, P_WEAK, NPOSE };

static const short poses[NPOSE][NB][3] = {
    /*            Huefte       Rumpf         Kopf          Oberarm L     Unterarm L  Oberarm R      Unterarm R  Oberschenkel L Schienbein L Oberschenkel R Schienbein R */
    /* IDLE_W */ {{0, 0, 0},  {-5, 8, 0},   {4, -8, 0},   {25, 0, 12},  {70, 0, 0}, {12, 0, -10},  {40, 0, 0}, {15, 0, 5},   {-12, 0, 0}, {-10, 0, -5},  {-12, 0, 0}},
    /* IDLE_M */ {{0, 0, 0},  {-3, 0, 0},   {3, 0, 0},    {8, 0, 10},   {25, 0, 0}, {14, 0, -12},  {72, 0, 0}, {6, 0, 4},    {-6, 0, 0},  {-4, 0, -4},   {-6, 0, 0}},
    /* RUN1 */   {{0, 0, 0},  {-15, 0, 0},  {10, 0, 0},   {-30, 0, 8},  {50, 0, 0}, {35, 0, -8},   {50, 0, 0}, {40, 0, 0},   {-30, 0, 0}, {-30, 0, 0},   {-60, 0, 0}},
    /* RUN2 */   {{0, 0, 0},  {-15, 0, 0},  {10, 0, 0},   {35, 0, 8},   {50, 0, 0}, {-30, 0, -8},  {50, 0, 0}, {-30, 0, 0},  {-60, 0, 0}, {40, 0, 0},    {-30, 0, 0}},
    /* WIND */   {{0, -10, 0},{8, -15, 0},  {-6, 10, 0},  {40, 0, 15},  {60, 0, 0}, {165, 0, -10}, {45, 0, 0}, {25, 0, 5},   {-20, 0, 0}, {-20, 0, -5},  {-10, 0, 0}},
    /* SWING */  {{0, 10, 0}, {-25, 15, 0}, {15, -10, 0}, {10, 0, 25},  {30, 0, 0}, {75, 0, -5},   {5, 0, 0},  {45, 0, 5},   {-45, 0, 0}, {-25, 0, -5},  {-15, 0, 0}},
    /* CAST */   {{0, 0, 0},  {8, 0, 0},    {-12, 0, 0},  {110, 0, 25}, {20, 0, 0}, {100, 0, -10}, {-5, 0, 0}, {8, 0, 10},   {-4, 0, 0},  {-6, 0, -10},  {-4, 0, 0}},
    /* THRUST */ {{0, 0, 0},  {-12, 0, 0},  {8, 0, 0},    {50, 0, 25},  {40, 0, 0}, {85, 0, -5},   {40, 0, 0}, {25, 0, 5},   {-25, 0, 0}, {-15, 0, -5},  {-10, 0, 0}},
    /* HURT */   {{0, 0, 0},  {22, 0, 0},   {15, 0, 0},   {30, 0, 30},  {40, 0, 0}, {20, 0, -30},  {40, 0, 0}, {20, 0, 5},   {-30, 0, 0}, {-10, 0, -5},  {-30, 0, 0}},
    /* GUARD */  {{0, 0, 0},  {-15, 0, 0},  {10, 0, 0},   {65, -15, 0}, {75, 0, 0}, {40, 0, -10},  {70, 0, 0}, {40, 0, 8},   {-50, 0, 0}, {10, 0, -8},   {-50, 0, 0}},
    /* KO */     {{0, 0, 0},  {-40, 0, 0},  {-20, 0, 0},  {10, 0, 10},  {20, 0, 0}, {10, 0, -10},  {20, 0, 0}, {90, 0, 5},   {-90, 0, 0}, {0, 0, -5},    {-100, 0, 0}},
    /* WIN */    {{0, 0, 0},  {6, 0, 0},    {-10, 0, 0},  {20, 0, 15},  {40, 0, 0}, {150, 0, -8},  {-30, 0, 0},{0, 0, 6},    {0, 0, 0},   {0, 0, -6},    {0, 0, 0}},
    /* ITEM */   {{0, 0, 0},  {-5, 0, 0},   {-8, 0, 0},   {120, 0, -10},{60, 0, 0}, {15, 0, -10},  {50, 0, 0}, {8, 0, 4},    {-6, 0, 0},  {-4, 0, -4},   {-6, 0, 0}},
    /* WEAK */   {{0, 0, 0},  {-25, 0, 0},  {10, 0, 0},   {20, 0, 10},  {40, 0, 0}, {15, 0, -10},  {45, 0, 0}, {30, 0, 5},   {-35, 0, 0}, {5, 0, -5},    {-30, 0, 0}},
};

enum { M_RUNA, M_ELIO, M_ILVA, M_RITTER, M_WAECHTER, M_MOOSLING, M_KAEFER, M_IRRLICHT, M_WOLF,
       M_TANNE, M_SCHNEETANNE, M_LAUBBAUM, M_FELS, M_TOTBAUM, M_BUSCH, M_SAEULE, M_KRISTALL,
       M_LAGERFEUER, M_ZEIGER, M_COUNT };

enum { FIG_RUNA, FIG_ELIO, FIG_ILVA, FIG_RITTER, FIG_WAECHTER, FIG_COUNT };

typedef struct {
    const SkelBone *bones;
    char            mesh, idle;     /* Mesh und Ruhepose                                    */
    short           toe, heel;      /* Fussspitze und Ferse (z) fuer den Bodenkontakt       */
    short           tip[3];         /* Spitze von Stab/Schwert, am rechten Unterarm (Modell) */
} Figure;

static const Figure figs[FIG_COUNT] = {
    { runaBones,     M_RUNA,     P_IDLE_W, 14,  -6, { 20, -79, 58 } },
    { elioBones,     M_ELIO,     P_IDLE_M, 14,  -6, { 21, -80, 87 } },
    { ilvaBones,     M_ILVA,     P_IDLE_M, 13,  -6, { 20, -76, 92 } },
    { ritterBones,   M_RITTER,   P_IDLE_W, 18,  -8, { 27, -99, 98 } },
    { waechterBones, M_WAECHTER, P_IDLE_W, 24, -14, { 46, -83, 2 } },
};

/* ---------------------------------------------------------------- Helden und Monster */

#define HEROES 3
#define MAX_LEVEL 9

typedef struct {
    const char *name, *job, *menu;
    short       hp, mp;
    char        atk, def, mag, spd;             /* auf Stufe 1                  */
    char        ghp, gmp, gatk, gdef, gmag;     /* dazu je Stufe (Tempo: +1 je 2 Stufen) */
    signed char skills[4];
    signed char fig, icon;
} HeroDef;

static const HeroDef heroDefs[HEROES] = {
    { "RUNA", "KRIEGERIN", "TECHNIK", 110, 12, 15, 11,  4, 10, 14, 2, 2, 2, 1,
      { SK_SHIELDBASH, SK_WHIRL, SK_MOONCUT, -1 }, FIG_RUNA, 0 },
    { "ELIO", "MAGIER",    "ZAUBER",   72, 30,  7,  6, 15, 12,  8, 4, 1, 1, 2,
      { SK_FIRE, SK_FROST, SK_BOLT, SK_FIRESTORM }, FIG_ELIO, 1 },
    { "ILVA", "HEILERIN",  "ZAUBER",   82, 26,  9,  8, 12, 11, 10, 4, 1, 1, 2,
      { SK_HEAL, SK_PROTECT, SK_LIGHTRAIN, SK_LIFE }, FIG_ILVA, 2 },
};

/* Erfahrung, ab der die naechste Stufe erreicht ist (Stufe 1 -> 2 bei 10 ...) */
static const short xpNext[MAX_LEVEL] = { 10, 26, 48, 78, 118, 170, 240, 330, 32767 };

enum { MK_MOOS, MK_KAEFER, MK_IRRLICHT, MK_WOLF, MK_WAECHTER, MK_RITTER, MK_COUNT };

typedef struct {
    const char *name;
    short       hp;
    char        atk, def, mag, spd;
    char        weak, resist;       /* Element-Bits EB(E_FIRE) ...           */
    char        physHalf, xp;       /* physHalf: Hiebe treffen nur halb       */
    signed char skill1, chance1, skill2, chance2;   /* Spezialangriffe, % je Zug */
    signed char mesh, fig;          /* fig: Figur mit Bones oder -1           */
    short       head, reach, radius;/* Hoehe ueber dem Boden, Nahkampf-Abstand, Schatten */
    char        icon;
} MonDef;

static const MonDef monDefs[MK_COUNT] = {
    { "MOOSLING",        46, 13,  4,  3,  7, EB(E_FIRE), 0,                   0,  6, SK_SPORES,      25, -1,          0, M_MOOSLING, -1,            92, 100, 46, 3 },
    { "DORNKAEFER",      90, 19, 14,  4,  6, EB(E_FIRE), EB(E_ICE),           0, 10, SK_THORN,       30, -1,          0, M_KAEFER,   -1,            76, 130, 60, 4 },
    { "IRRLICHT",        52,  6,  6, 17, 15, EB(E_ICE),  EB(E_FIRE),          1, 12, SK_WISPFIRE,    50, SK_SLUMBER, 20, M_IRRLICHT, -1,           150,  90, 26, 5 },
    { "FROSTWOLF",      110, 24,  8,  8, 16, EB(E_FIRE), EB(E_ICE),           0, 16, SK_FROSTBREATH, 25, -1,          0, M_WOLF,     -1,           108, 130, 56, 6 },
    { "STEINWAECHTER",  300, 30, 20,  6,  5, EB(E_BOLT), EB(E_FIRE)|EB(E_ICE), 0, 34, SK_STOMP,       35, -1,          0, M_WAECHTER, FIG_WAECHTER, 196, 130, 70, 7 },
    { "SCHATTENRITTER", 760, 31, 16, 26, 12, 0,          0,                   0,  0, SK_SHADOWCUT,   30, SK_DARKNESS, 25, M_RITTER,   FIG_RITTER,   222, 120, 52, 8 },
};

/* ---------------------------------------------------------------- die Reise */

typedef struct {
    const char *name;           /* Ort des Kampfes                  */
    const char *camp;           /* Lager davor                      */
    const char *text[2];
    signed char mons[4];
    u_char      sky[3], fog[3], g1[3], g2[3];
    char        props[3];       /* Deko rund um den Kampfplatz      */
    char        reward[ITEMS];  /* Gegenstaende nach dem Sieg       */
} Stage;

#define STAGES 6
static const Stage stages[STAGES] = {
    { "WALDRAND", "LAGER AM WALDRAND", { "MOOSLINGE VERSPERREN DEN PFAD.", "EIN GUTER ANFANG ZUM UEBEN." },
      { MK_MOOS, MK_MOOS, -1, -1 }, {128, 176, 232}, {150, 182, 206}, {86, 132, 62}, {66, 108, 50},
      { M_TANNE, M_LAUBBAUM, M_FELS }, {1, 0, 0} },
    { "DORNENHAIN", "LAGER VOR DEM DORNENHAIN", { "DORNKAEFER: DICKER PANZER,", "ABER FEUER MOEGEN SIE NICHT." },
      { MK_KAEFER, MK_MOOS, MK_MOOS, -1 }, {232, 168, 120}, {204, 156, 116}, {104, 112, 56}, {82, 86, 42},
      { M_BUSCH, M_LAUBBAUM, M_FELS }, {0, 1, 0} },
    { "NEBELMOOR", "LAGER AM NEBELMOOR", { "IRRLICHTER TANZEN UEBERM MOOR.", "HIEBE GEHEN HALB HINDURCH." },
      { MK_IRRLICHT, MK_KAEFER, MK_IRRLICHT, -1 }, {70, 94, 104}, {70, 92, 96}, {58, 78, 62}, {42, 58, 50},
      { M_TOTBAUM, M_BUSCH, M_FELS }, {1, 0, 1} },
    { "FROSTPASS", "LAGER UNTER DEM FROSTPASS", { "FROSTWOELFE SIND SCHNELL.", "FEUER HAELT SIE AUF ABSTAND." },
      { MK_WOLF, MK_IRRLICHT, MK_WOLF, -1 }, {176, 196, 226}, {196, 206, 224}, {216, 224, 238}, {184, 194, 214},
      { M_SCHNEETANNE, M_FELS, M_SCHNEETANNE }, {2, 0, 0} },
    { "STEINBRUECKE", "LAGER AN DER STEINBRUECKE", { "EIN WAECHTER AUS FELS ERWACHT.", "BLITZE SPRENGEN STEIN." },
      { MK_WAECHTER, MK_WOLF, -1, -1 }, {150, 140, 172}, {150, 140, 160}, {122, 118, 110}, {98, 94, 88},
      { M_SAEULE, M_FELS, M_SAEULE }, {0, 1, 1} },
    { "MONDTEMPEL", "LAGER VOR DEM MONDTEMPEL", { "DORT WARTET DER SCHATTENRITTER.", "HOLT DIE MONDKLINGE ZURUECK!" },
      { MK_RITTER, MK_IRRLICHT, MK_IRRLICHT, -1 }, {44, 34, 84}, {60, 50, 100}, {72, 68, 98}, {54, 50, 80},
      { M_KRISTALL, M_SAEULE, M_KRISTALL }, {0, 0, 0} },
};

/* ================================================================== Spielzustand */

enum { A_IDLE, A_RUN, A_STRIKE, A_CAST, A_HURT, A_ITEM, A_WIN };

typedef struct {
    signed char used, side, kind, fig;   /* side 0 = Gruppe, 1 = Gegner; kind: Held 0..2 / MK_...; fig: Bones oder -1 */
    char     name[18];
    short    hp, mhp, mp, mmp, atk, def, mag, spd;
    short    wait;                    /* Zugreihenfolge: Zeit bis zum naechsten Zug      */
    char     poison, sleep, shield, guard;
    char     phase;                   /* Schattenritter: 1 = die Klinge glueht            */
    signed char lastBase;             /* letzte Grundpose (fuer weiche Wechsel)           */
    /* Darstellung */
    long     hx, hz;                  /* Platz in der Aufstellung                         */
    long     x, y, z;                 /* jetzt (y: Sprung, negativ = oben)               */
    short    face, homeFace;
    char     anim;
    short    at;                      /* Zeit in der Animation (Drittel)                  */
    short    hurt;                    /* Rueckstoss nach einem Treffer                    */
    short    gone;                    /* Gegner verschwindet: 1..32                       */
    short    lift;                    /* Bodenkontakt der Pose                            */
    Skeleton skel;
    SVECTOR  from[NB];
    short    blend, blendLen;
} Unit;

#define MAX_UNITS 7
static Unit units[MAX_UNITS];            /* 0..2 die Gruppe, 3..6 die Gegner */

typedef struct { u_char level, pad; short xp; } HeroSave;
typedef struct {
    u_char   version, stage, cleared, tempo;
    HeroSave hero[HEROES];
    u_char   items[ITEMS], pad;
} SaveData;
static SaveData save;
static int hasSave, cardStage, cardCleared, cardMsg, cardMsgT;
static const CardSave saveFile = { "BESLES-99999MONDKLNG", "MONDKLINGE", (u_long *)ASSET_ICON };

enum { S_TITLE, S_HELP, S_STORY, S_CAMP, S_PARTY, S_BATTLE, S_PAUSE, S_END };
enum { B_INTRO, B_NEXT, B_TURN, B_MENU, B_LIST, B_TARGET, B_ACT, B_WAIT, B_WIN, B_LOSE };

static int state, stateT, frame, helpPage, tempo;
static int bstate, bt, waitNext, waitLen;
static int stageNo, turn = -1;
static int cmdCursor, listCursor, listMode, listCount, listItem[4];
static int tgtSkill, tgtItem, tgtCursor, tgtCount, tgtList[MAX_UNITS];
static int xpGain, lvBefore[HEROES], learned[HEROES];
static u_char itemsAtStart[ITEMS];
static int msgUnit = -1, msgSkill, msgT;

static int tick(void) { return tempo ? 5 : 3; }

/* ================================================================== Assets */

static Mesh meshes[M_COUNT];
static GfxTexture logoTex, fxTex, numTex, picTex;
static SoundSample sndHieb, sndSchlag, sndBiss, sndStampf, sndFeuer, sndFrost, sndBlitz, sndZauber,
                   sndHeilung, sndSchutz, sndGift, sndSchlaf, sndTrank, sndTod, sndKo, sndSieg,
                   sndStufe, sndNiederlage, sndMove, sndSelect, sndBack, sndDeny;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackBattle = XATRACK_KAMPF;
static const XaTrack trackBoss = XATRACK_BOSS;
static const XaTrack trackCamp = XATRACK_LAGER;
static int musicOn = -1;

static int txtDbg, txtCmd, txtList, txtTop;

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

static void music(int which)    /* 0 Titel, 1 Kampf, 2 Endgegner, 3 Lager, -1 aus */
{
    if (musicOn == which) return;
    music_stop();
    if (which == 0) music_play(&trackTitle, 1);
    if (which == 1) music_play(&trackBattle, 1);
    if (which == 2) music_play(&trackBoss, 1);
    if (which == 3) music_play(&trackCamp, 1);
    musicOn = which;
}

/* ================================================================== Effekte */

/* Ausschnitte aus fx.png (grau, wird eingefaerbt und addiert) */
enum { C_GLOW, C_SPARK, C_FLAME, C_SHARD, C_RING };
static const u_char cells[5][3] = { {0, 0, 32}, {32, 0, 16}, {48, 0, 16}, {32, 16, 16}, {48, 16, 16} };

typedef struct {
    long   x, y, z;               /* 1/16 Einheiten   */
    short  vx, vy, vz, grav;
    short  life, t, size, grow;
    u_char cell, mode, r, g, b;
} Fx;
#define MAX_FX 96
static Fx fxs[MAX_FX];

static void fx_add(int cell, long x, long y, long z, int vx, int vy, int vz, int life, int size, int grow,
                   int r, int g, int b, int mode)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (f->life) continue;
        f->x = x << 4; f->y = y << 4; f->z = z << 4;
        f->vx = (short)vx; f->vy = (short)vy; f->vz = (short)vz; f->grav = 0;
        f->life = (short)life; f->t = 0; f->size = (short)size; f->grow = (short)grow;
        f->cell = (u_char)cell; f->mode = (u_char)mode;
        f->r = (u_char)r; f->g = (u_char)g; f->b = (u_char)b;
        return;
    }
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->x += f->vx; f->y += f->vy; f->z += f->vz;
        f->vy += f->grav;
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png, halbe Groesse in Welteinheiten; mode 1 = Licht (addieren),
   2 = Rauch (abziehen) */
static void fx_quad(const VECTOR *pos, int size, int cell, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, u, v, sz, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > 9000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 200) w = 200;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u = fxTex.u + cells[cell][0];
    v = fxTex.v + cells[cell][1];
    sz = cells[cell][2];
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        VECTOR p;
        int k, s;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;             /* 4096 -> 0 */
        if (f->t < 3) k = (k * (f->t + 1)) / 4;         /* weich einblenden */
        s = f->size + ((f->grow * f->t) >> 4);
        if (s < 1) continue;
        p.vx = f->x >> 4; p.vy = f->y >> 4; p.vz = f->z >> 4;
        fx_quad(&p, s, f->cell, (f->r * k) >> 12, (f->g * k) >> 12, (f->b * k) >> 12, f->mode, -40);
    }
}

/* Lichtblitz ueber den ganzen Bildschirm (addiert) */
static int flashT, flashR, flashG, flashB;
static void flash(int frames, int r, int g, int b) { flashT = frames; flashR = r; flashG = g; flashB = b; }

static void light_rect(int r, int g, int b)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + 12, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + 12, tp);
}

/* Schadenszahlen und Woerter ueber den Koepfen */
enum { PK_DAMAGE, PK_HEAL, PK_MP, PK_WORD };
enum { W_WEAK, W_RESIST, W_MISS, W_CRIT, W_POISON, W_SLEEP, W_SHIELD, W_REVIVE };
static const u_char wordW[8] = { 43, 53, 49, 45, 23, 37, 37, 37 };

typedef struct { signed char unit, kind, word, row; short value, t; } Popup;
#define MAX_POPS 12
static Popup pops[MAX_POPS];

static void popup(int unit, int kind, int value)
{
    int i, row = 0;
    for (i = 0; i < MAX_POPS; i++) if (pops[i].t < 40 && pops[i].unit == unit && pops[i].t < 6) row++;
    for (i = 0; i < MAX_POPS; i++) {
        if (pops[i].t < 60) continue;
        pops[i].unit = (signed char)unit;
        pops[i].kind = (signed char)kind;
        pops[i].word = (signed char)(kind == PK_WORD ? value : 0);
        pops[i].value = (short)value;
        pops[i].row = (signed char)row;
        pops[i].t = 0;
        return;
    }
}

static int shakeT;
static int boltT, boltUnit;

/* ================================================================== Einheiten */

static int alive(int i) { return units[i].used && units[i].hp > 0; }

static void unit_anim(Unit *u, int anim)
{
    int b;
    if (u->fig >= 0) {
        for (b = 0; b < NB; b++) u->from[b] = u->skel.rot[b];
        u->blend = u->blendLen = F(6);
    }
    u->anim = (char)anim;
    u->at = 0;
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

static int base_pose(const Unit *u)
{
    if (u->hp <= 0) return P_KO;
    if (u->guard) return P_GUARD;
    if (u->sleep || u->hp * 4 < u->mhp) return P_WEAK;
    return figs[(int)u->fig].idle;
}

/* Zielpose der Animation */
static void figure_target(const Unit *u, SVECTOR *tgt)
{
    int t = u->at / 3, b = base_pose(u);
    switch (u->anim) {
    case A_RUN: {
        int ph = t % 16;
        pose_mix(tgt, P_RUN1, P_RUN2, ph < 8 ? ph << 9 : (16 - ph) << 9);
        break;
    }
    case A_STRIKE:
        if (t < 10) pose_mix(tgt, b, P_WIND, ease((t << 12) / 10));
        else if (t < 16) pose_mix(tgt, P_WIND, P_SWING, ease(((t - 10) << 12) / 6));
        else pose_mix(tgt, P_SWING, P_SWING, 0);
        break;
    case A_CAST:
        if (t < 16) pose_mix(tgt, b, P_CAST, ease((t << 12) / 16));
        else if (t < 24) pose_mix(tgt, P_CAST, P_THRUST, ease(((t - 16) << 12) / 8));
        else pose_mix(tgt, P_THRUST, P_THRUST, 0);
        break;
    case A_HURT:
        pose_mix(tgt, P_HURT, P_HURT, 0);
        break;
    case A_ITEM:
        pose_mix(tgt, b, P_ITEM, ease(clampi(t << 8, 0, 4096)));
        break;
    case A_WIN:
        pose_mix(tgt, P_WIN, P_WIN, 0);
        tgt[B_UARM_R].vx += (short)((isin(frame * 40) * DEG(12)) >> 12);
        break;
    default:
        pose_mix(tgt, b, b, 0);
        tgt[B_TORSO].vx += (short)((isin((frame + u->kind * 300) * 36) * 18) >> 12);    /* atmen */
        break;
    }
}

/* Pose uebernehmen (mit Ueberblendung), Bones berechnen und die Figur auf den Boden stellen */
static void figure_pose(Unit *u)
{
    const Figure *fg = &figs[(int)u->fig];
    SVECTOR tgt[NB];
    int b, s, low = -10000;

    figure_target(u, tgt);
    if (u->blend > 0) {
        int w = ease(((u->blendLen - u->blend) << 12) / u->blendLen);
        for (b = 0; b < NB; b++) {
            u->skel.rot[b].vx = u->from[b].vx + ((r3d_angle_diff(tgt[b].vx, u->from[b].vx) * w) >> 12);
            u->skel.rot[b].vy = u->from[b].vy + ((r3d_angle_diff(tgt[b].vy, u->from[b].vy) * w) >> 12);
            u->skel.rot[b].vz = u->from[b].vz + ((r3d_angle_diff(tgt[b].vz, u->from[b].vz) * w) >> 12);
        }
        u->blend -= tick();
    } else {
        for (b = 0; b < NB; b++) u->skel.rot[b] = tgt[b];
    }
    skel_update(&u->skel);

    /* tiefster Punkt von Knien, Fussspitzen und Fersen = Boden (y zeigt nach unten) */
    for (s = B_SHIN_L; s <= B_SHIN_R; s += 2) {
        const MATRIX *m = &u->skel.mat[s];
        int px = fg->bones[s].pivot.vx, k, y;
        int pts[3][3];
        pts[0][0] = px; pts[0][1] = fg->bones[s].pivot.vy; pts[0][2] = 8;
        pts[1][0] = px; pts[1][1] = 0; pts[1][2] = fg->toe;
        pts[2][0] = px; pts[2][1] = 0; pts[2][2] = fg->heel;
        for (k = 0; k < 3; k++) {
            y = ((m->m[1][0] * pts[k][0] + m->m[1][1] * pts[k][1] + m->m[1][2] * pts[k][2]) >> 12) + m->t[1];
            if (y > low) low = y;
        }
    }
    u->lift = (short)-low;
}

/* Weltposition eines Punktes am Koerper (Modellkoordinaten der Ruhepose) */
static void body_point(const Unit *u, int bone, int px, int py, int pz, VECTOR *out)
{
    const MATRIX *m = &u->skel.mat[bone];
    long x = ((m->m[0][0] * px + m->m[0][1] * py + m->m[0][2] * pz) >> 12) + m->t[0];
    long y = ((m->m[1][0] * px + m->m[1][1] * py + m->m[1][2] * pz) >> 12) + m->t[1];
    long z = ((m->m[2][0] * px + m->m[2][1] * py + m->m[2][2] * pz) >> 12) + m->t[2];
    int c = icos(u->face), s = isin(u->face);
    out->vx = u->x + ((x * c + z * s) >> 12);
    out->vy = u->y + u->lift + y;
    out->vz = u->z + ((-x * s + z * c) >> 12);
}

static int unit_head(const Unit *u)
{
    if (u->side == 0) return u->hp > 0 ? 182 : 120;
    return monDefs[(int)u->kind].head;
}

/* Mitte des Koerpers (fuer Effekte) */
static void unit_center(const Unit *u, VECTOR *p)
{
    p->vx = u->x;
    p->vy = u->y - unit_head(u) / 2;
    p->vz = u->z;
    if (u->side == 1 && u->kind == MK_IRRLICHT) p->vy = u->y - 110;
}

static void unit_name(Unit *u, const char *base, int letter)
{
    int n = 0;
    while (base[n] && n < 15) { u->name[n] = base[n]; n++; }
    if (letter) { u->name[n++] = ' '; u->name[n++] = (char)letter; }
    u->name[n] = 0;
}

static void hero_stats(Unit *u, int h, int level)
{
    const HeroDef *d = &heroDefs[h];
    int l = level - 1;
    u->mhp = (short)(d->hp + d->ghp * l);
    u->mmp = (short)(d->mp + d->gmp * l);
    u->atk = (short)(d->atk + d->gatk * l);
    u->def = (short)(d->def + d->gdef * l);
    u->mag = (short)(d->mag + d->gmag * l);
    u->spd = (short)(d->spd + l / 2);
}

static void unit_setup_figure(Unit *u, int fig)
{
    u->fig = (char)fig;
    if (fig >= 0) {
        skel_init(&u->skel, &meshes[(int)figs[fig].mesh], figs[fig].bones, NB);
        pose_mix(u->skel.rot, figs[fig].idle, figs[fig].idle, 0);
        u->blend = 0;
        u->lastBase = (signed char)base_pose(u);
        figure_pose(u);
    }
}

static void hero_place(int h, long x, long z, int face)
{
    Unit *u = &units[h];
    u->used = 1; u->side = 0; u->kind = (char)h;
    unit_name(u, heroDefs[h].name, 0);
    hero_stats(u, h, save.hero[h].level);
    u->hp = u->mhp; u->mp = u->mmp;
    u->poison = u->sleep = u->shield = u->guard = 0;
    u->hx = u->x = x; u->hz = u->z = z; u->y = 0;
    u->face = u->homeFace = (short)face;
    u->anim = A_IDLE; u->at = 0; u->hurt = 0; u->gone = 0;
    unit_setup_figure(u, heroDefs[h].fig);
}

/* ================================================================== Kampfplatz */

#define GRID 12
#define CELL 240
static SVECTOR groundV[(GRID + 1) * (GRID + 1)];
static PsmFace groundF[GRID * GRID];
static Mesh ground;

typedef struct { short mesh, x, z, rot; } Prop;
static Prop props[20];
static int nprops, arenaStage = -1, campFire;

/* Plaetze fuer die Deko: rund um den Kampfplatz, vor der Kamera bleibt es frei */
static const short spots[15][3] = {
    { -900, 700, 300 }, { -420, 1000, 1200 }, { 200, 1120, 2400 }, { 820, 900, 600 }, { 1250, 420, 3000 },
    { -1300, 160, 1800 }, { -1250, -520, 900 }, { 1350, -380, 200 }, { -620, 1520, 3500 }, { 700, 1600, 1500 },
    { -1700, 900, 2600 }, { 1720, 1000, 3300 }, { 0, 1750, 400 }, { -1650, -1100, 1100 }, { 1650, -1000, 2800 },
};

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

static void arena_build(int st)
{
    const Stage *s = &stages[st];
    int x, z, i, nv = 0, nf = 0;
    if (arenaStage == st) return;
    arenaStage = st;
    for (z = 0; z <= GRID; z++) {
        for (x = 0; x <= GRID; x++) {
            SVECTOR *v = &groundV[nv++];
            v->vx = (short)((x - GRID / 2) * CELL);
            v->vz = (short)((z - GRID / 2) * CELL);
            v->vy = 0;
            v->pad = 0;
        }
    }
    /* Ecken: 0 hinten links, 1 hinten rechts, 2 vorne links, 3 vorne rechts (von oben) */
    for (z = 0; z < GRID; z++) {
        for (x = 0; x < GRID; x++) {
            int a = z * (GRID + 1) + x, c;
            PsmFace *f = &groundF[nf++];
            mesh_quad(f, a + GRID + 1, a + GRID + 2, a, a + 1, s->g1[0], s->g1[1], s->g1[2]);
            for (c = 0; c < 4; c++) {
                static const signed char cx[4] = { 0, 1, 0, 1 }, cz[4] = { 1, 1, 0, 0 };
                int k = hash2(x + cx[c], z + cz[c]);
                mesh_face_color(f, c, (u_char)(s->g2[0] + (((s->g1[0] - s->g2[0]) * k) >> 8)),
                                (u_char)(s->g2[1] + (((s->g1[1] - s->g2[1]) * k) >> 8)),
                                (u_char)(s->g2[2] + (((s->g1[2] - s->g2[2]) * k) >> 8)));
            }
        }
    }
    mesh_init(&ground, groundV, nv, groundF, nf);
    mesh_set_sort(&ground, R3D_SORT_FAR, 0);
    nprops = 0;
    for (i = 0; i < 15; i++) {
        Prop *p = &props[nprops++];
        p->mesh = s->props[i % 3];
        p->x = spots[i][0];
        p->z = spots[i][1];
        p->rot = spots[i][2];
    }
    r3d_set_fog(1300, 3800, s->fog[0], s->fog[1], s->fog[2]);
    gfx_set_clear_color(s->fog[0], s->fog[1], s->fog[2]);
}

/* ================================================================== Zugreihenfolge */

#define WAIT_BASE 1200
static int wait_time(const Unit *u, int delay) { return (WAIT_BASE * delay / 100) / (u->spd > 0 ? u->spd : 1); }

/* wer ist als naechstes dran? Die Wartezeiten aller laufen um die kleinste herunter */
static int next_turn(void)
{
    int i, best = -1;
    for (i = 0; i < MAX_UNITS; i++) if (alive(i) && (best < 0 || units[i].wait < units[best].wait)) best = i;
    if (best < 0) return -1;
    {
        int w = units[best].wait;
        for (i = 0; i < MAX_UNITS; i++) if (alive(i)) units[i].wait -= w;
    }
    return best;
}

/* die naechsten n Zuege, wenn der Handelnde cur jetzt eine Aktion mit dieser Wartezeit waehlt */
static int order_preview(int cur, int delay, signed char *out, int n)
{
    short w[MAX_UNITS];
    int i, k, cnt = 0;
    for (i = 0; i < MAX_UNITS; i++) w[i] = units[i].wait;
    if (cur >= 0 && alive(cur)) { out[cnt++] = (signed char)cur; w[cur] = (short)wait_time(&units[cur], delay); }
    while (cnt < n) {
        int best = -1;
        for (i = 0; i < MAX_UNITS; i++) if (alive(i) && (best < 0 || w[i] < w[best])) best = i;
        if (best < 0) break;
        out[cnt++] = (signed char)best;
        k = w[best];
        for (i = 0; i < MAX_UNITS; i++) if (alive(i)) w[i] -= k;
        w[best] = (short)wait_time(&units[best], 100);
    }
    return cnt;
}

/* ================================================================== Kampfregeln */

static int scale(int v, int pct) { return (v * pct) / 100; }

static int phys_damage(const Unit *a, const Unit *d, int power, int *crit)
{
    int dmg = a->atk * 2 - d->def;
    if (dmg < 2) dmg = 2;
    dmg = scale(dmg, power);
    dmg = scale(dmg, 90 + rnd(21));
    *crit = rnd(12) == 0;
    if (*crit) dmg = (dmg * 3) / 2;
    if (d->side == 1 && monDefs[(int)d->kind].physHalf) dmg /= 2;
    if (d->shield) dmg /= 2;
    if (d->guard) dmg /= 2;
    return dmg < 1 ? 1 : dmg;
}

/* *how: 0 normal, 1 Schwaeche, 2 Resistenz */
static int magic_damage(const Unit *a, const Unit *d, int power, int elem, int *how)
{
    int dmg = power + (a->mag * 3) / 2 - d->mag / 2;
    if (dmg < 2) dmg = 2;
    dmg = scale(dmg, 90 + rnd(21));
    *how = 0;
    if (elem && d->side == 1) {
        if (monDefs[(int)d->kind].weak & EB(elem)) { dmg *= 2; *how = 1; }
        else if (monDefs[(int)d->kind].resist & EB(elem)) { dmg /= 2; *how = 2; }
    }
    if (d->guard) dmg /= 2;
    return dmg < 1 ? 1 : dmg;
}

static int heal_amount(const Unit *a, const Skill *s, int item)
{
    if (item) return s->power;
    return scale(s->power + a->mag * 2, 92 + rnd(17));
}

/* ================================================================== Aktionen */

enum { ACT_MELEE, ACT_SPELL, ACT_GUARD, ACT_ITEM, ACT_STOMP };

typedef struct {
    int  user, skill, item;        /* item: Platz im Inventar oder -1        */
    int  n;                        /* Anzahl Ziele                           */
    signed char tg[MAX_UNITS];
    int  kind, t, prev;            /* Zeit in Dritteln                       */
    int  run, impact, back, len;   /* Abschnitte                             */
    long sx, sz;                   /* Nahkampf: Standpunkt beim Zuschlagen   */
} Action;
static Action cur;

static int crossed(int at) { return cur.prev < at && cur.t >= at; }

static void unit_dies(int i)
{
    Unit *u = &units[i];
    u->hp = 0;
    u->poison = u->sleep = u->shield = u->guard = 0;
    if (u->side == 1) {
        u->gone = 1;
        xpGain += monDefs[(int)u->kind].xp;
        sfx(&sndTod);
    } else {
        unit_anim(u, A_IDLE);
        sfx(&sndKo);
    }
}

static void damage_unit(int i, int dmg)
{
    Unit *u = &units[i];
    popup(i, PK_DAMAGE, dmg);
    u->hp -= dmg;
    if (u->sleep) u->sleep = 0;               /* wer getroffen wird, wacht auf */
    if (u->hp <= 0) { unit_dies(i); return; }
    u->hurt = 14;
    if (u->fig >= 0 && u->anim == A_IDLE) unit_anim(u, A_HURT);
}

/* Partikel, solange der Zauber unterwegs ist (jedes Bild) */
static void fx_stream(int type, const Unit *u)
{
    VECTOR c;
    int r = 24 + (u->side == 1 ? monDefs[(int)u->kind].radius / 2 : 20);
    unit_center(u, &c);
    switch (type) {
    case FX_FIRE:
        fx_add(C_FLAME, u->x + rnd(r * 2) - r, u->y - rnd(30), u->z + rnd(r * 2) - r, rnd(9) - 4, -30 - rnd(20), rnd(9) - 4,
               18 + rnd(8), 22 + rnd(14), 6, 255, 130, 40, 1);
        break;
    case FX_ICE:
        if (frame & 1) fx_add(C_SHARD, c.vx + rnd(r * 2) - r, c.vy - 220, c.vz + rnd(r * 2) - r, 0, 210, 0, 16, 18, 0, 140, 210, 255, 1);
        break;
    case FX_HEAL: case FX_LIFE: case FX_POTION: case FX_ETHER: {
        int cr = type == FX_ETHER ? 110 : type == FX_LIFE ? 255 : 120;
        int cg = type == FX_ETHER ? 170 : type == FX_LIFE ? 230 : 255;
        int cb = type == FX_ETHER ? 255 : type == FX_LIFE ? 140 : 150;
        fx_add(C_SPARK, u->x + rnd(r * 2) - r, u->y - rnd(20), u->z + rnd(r * 2) - r, 0, -40 - rnd(30), 0, 24, 10 + rnd(8), 0, cr, cg, cb, 1);
        break;
    }
    case FX_SHIELD: {
        int a = frame * 200;
        fx_add(C_SPARK, u->x + ((icos(a) * 60) >> 12), c.vy + 40 - (frame & 15) * 4, u->z + ((isin(a) * 60) >> 12), 0, -8, 0, 14, 12, 0, 120, 220, 255, 1);
        break;
    }
    case FX_POISON:
        if (frame & 1) fx_add(C_GLOW, c.vx + rnd(40) - 20, c.vy + 20, c.vz + rnd(40) - 20, 0, -24, 0, 20, 8 + rnd(6), 1, 170, 70, 230, 1);
        break;
    case FX_SLEEP:
        if (frame & 1) fx_add(C_RING, c.vx + rnd(30) - 15, c.vy - 20, c.vz, 6, -20, 0, 26, 8, 3, 110, 130, 255, 1);
        break;
    case FX_DARK:
        fx_add(C_GLOW, c.vx + rnd(60) - 30, c.vy + rnd(60) - 30, c.vz + rnd(60) - 30, 0, -10, 0, 20, 30, 4, 90, 90, 90, 2);
        if (frame & 1) fx_add(C_SPARK, c.vx + rnd(60) - 30, c.vy + rnd(60) - 30, c.vz + rnd(60) - 30, 0, -12, 0, 16, 14, 0, 170, 80, 255, 1);
        break;
    }
}

/* Partikel im Moment des Treffers */
static void fx_burst(int type, const Unit *u)
{
    VECTOR c;
    int i;
    unit_center(u, &c);
    switch (type) {
    case FX_SLASH:
        for (i = 0; i < 6; i++) fx_add(C_SPARK, c.vx, c.vy, c.vz, rnd(97) - 48, rnd(97) - 48, rnd(97) - 48, 12, 14, -8, 255, 240, 170, 1);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 10, 40, 16, 255, 230, 180, 1);
        break;
    case FX_FIRE:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 18, 70, 24, 255, 120, 40, 1);
        for (i = 0; i < 6; i++) fx_add(C_FLAME, c.vx, c.vy, c.vz, rnd(65) - 32, -20 - rnd(40), rnd(65) - 32, 16, 26, 8, 255, 150, 50, 1);
        break;
    case FX_ICE:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 16, 60, 20, 120, 200, 255, 1);
        for (i = 0; i < 8; i++) fx_add(C_SHARD, c.vx, c.vy, c.vz, rnd(97) - 48, rnd(97) - 60, rnd(97) - 48, 16, 16, -6, 180, 230, 255, 1);
        break;
    case FX_BOLT:
        boltT = 10;
        boltUnit = (int)(u - units);
        flash(6, 150, 150, 200);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 14, 80, 20, 220, 220, 255, 1);
        for (i = 0; i < 8; i++) fx_add(C_SPARK, c.vx, c.vy, c.vz, rnd(129) - 64, rnd(129) - 64, rnd(129) - 64, 12, 14, -6, 255, 255, 200, 1);
        break;
    case FX_HEAL: case FX_LIFE: case FX_POTION: case FX_ETHER:
        fx_add(C_RING, u->x, u->y - 20, u->z, 0, -12, 0, 22, 40, 24, type == FX_ETHER ? 110 : 140, type == FX_ETHER ? 170 : 255, type == FX_ETHER ? 255 : 160, 1);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 18, 60, 10, type == FX_LIFE ? 255 : 120, type == FX_LIFE ? 230 : 255, 150, 1);
        if (type == FX_LIFE) flash(5, 90, 80, 40);
        break;
    case FX_SHIELD:
        fx_add(C_RING, c.vx, c.vy, c.vz, 0, 0, 0, 18, 50, 30, 120, 220, 255, 1);
        break;
    case FX_POISON:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 16, 50, 10, 170, 70, 230, 1);
        break;
    case FX_SLEEP:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 16, 50, 10, 110, 120, 255, 1);
        break;
    case FX_DARK:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 20, 70, 20, 120, 120, 120, 2);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 14, 50, 20, 170, 70, 255, 1);
        break;
    case FX_STOMP:
        for (i = 0; i < 10; i++) {
            int a = i * 410;
            fx_add(C_GLOW, u->x, -10, u->z, (icos(a) * 140) >> 12, -4, (isin(a) * 140) >> 12, 22, 30, 12, 70, 66, 60, 2);
        }
        break;
    }
}

static int is_melee(int skill)
{
    return skills[skill].kind == AK_PHYS && skill != SK_STOMP;
}

/* Ziele sammeln; t = gewaehltes Ziel (bei Einzelzielen) */
static void collect_targets(Action *a, int t)
{
    const Skill *s = &skills[a->skill];
    int side = units[a->user].side, i;
    a->n = 0;
    if (s->target == TG_ENEMIES || s->target == TG_ALLIES) {
        int want = s->target == TG_ENEMIES ? !side : side;
        for (i = 0; i < MAX_UNITS; i++) if (alive(i) && units[i].side == want) a->tg[a->n++] = (signed char)i;
    } else if (s->target == TG_SELF) {
        a->tg[a->n++] = (signed char)a->user;
    } else {
        a->tg[a->n++] = (signed char)t;
    }
}

static void action_start(int user, int skill, int item, int target)
{
    Unit *u = &units[user];
    const Skill *s = &skills[skill];
    cur.user = user; cur.skill = skill; cur.item = item;
    cur.t = cur.prev = 0;
    collect_targets(&cur, target);
    if (item < 0) u->mp -= s->mp;
    msgUnit = user; msgSkill = skill; msgT = skill == SK_ATTACK ? 0 : F(70);

    if (skill == SK_GUARD) {
        cur.kind = ACT_GUARD; cur.impact = F(8); cur.len = F(26);
        u->guard = 1;
        unit_anim(u, A_IDLE);
    } else if (item >= 0) {
        cur.kind = ACT_ITEM; cur.impact = F(22); cur.len = F(44);
        if (u->fig >= 0) unit_anim(u, A_ITEM);
    } else if (skill == SK_STOMP) {
        cur.kind = ACT_STOMP; cur.impact = F(16); cur.len = F(50);
        unit_anim(u, A_STRIKE);
    } else if (is_melee(skill)) {
        long tx = 0, tz = 0;
        int i, reach = 110;
        cur.kind = ACT_MELEE;
        for (i = 0; i < cur.n; i++) { tx += units[(int)cur.tg[i]].hx; tz += units[(int)cur.tg[i]].hz; }
        tx /= cur.n; tz /= cur.n;
        if (u->side == 0) {
            int k = units[(int)cur.tg[0]].kind;
            if (cur.n == 1) reach = monDefs[k].reach;
            cur.sx = tx + reach;
        } else {
            reach = monDefs[(int)u->kind].reach;
            cur.sx = tx - reach;
        }
        cur.sz = tz;
        cur.run = F(16);
        cur.impact = F(16 + 13);
        cur.back = F(16 + 26);
        cur.len = F(16 + 26 + 16);
        unit_anim(u, A_RUN);
    } else {
        cur.kind = ACT_SPELL; cur.impact = F(34); cur.len = F(58);
        unit_anim(u, A_CAST);
        sfx(&sndZauber);
    }
}

/* Wirkung auf alle Ziele */
static void action_apply(void)
{
    Unit *u = &units[cur.user];
    const Skill *s = &skills[cur.skill];
    int i, hitSound = 0;

    if (cur.item >= 0 && save.items[cur.item]) save.items[cur.item]--;
    for (i = 0; i < cur.n; i++) {
        int ti = cur.tg[i], v, how, crit;
        Unit *d = &units[ti];
        if (!d->used) continue;
        if (s->kind == AK_REVIVE ? d->hp > 0 : d->hp <= 0) continue;
        fx_burst(s->fx, d);
        switch (s->kind) {
        case AK_PHYS:
            if (!d->sleep && rnd(100) < 5) { popup(ti, PK_WORD, W_MISS); break; }
            v = phys_damage(u, d, s->power, &crit);
            if (crit) popup(ti, PK_WORD, W_CRIT);
            else if (d->side == 1 && monDefs[(int)d->kind].physHalf) popup(ti, PK_WORD, W_RESIST);
            if (cur.skill == SK_SHIELDBASH) d->wait += wait_time(d, 50);
            damage_unit(ti, v);
            hitSound = 1;
            if (crit) flash(4, 80, 70, 40);
            break;
        case AK_MAGIC:
        case AK_DRAIN:
            v = magic_damage(u, d, s->power, s->elem, &how);
            if (how == 1) popup(ti, PK_WORD, W_WEAK);
            if (how == 2) popup(ti, PK_WORD, W_RESIST);
            damage_unit(ti, v);
            if (s->kind == AK_DRAIN && u->hp > 0) {
                int h = v / 2;
                if (u->hp + h > u->mhp) h = u->mhp - u->hp;
                u->hp += (short)h;
                popup(cur.user, PK_HEAL, h);
            }
            break;
        case AK_HEAL:
            v = heal_amount(u, s, cur.item >= 0);
            if (d->hp + v > d->mhp) v = d->mhp - d->hp;
            d->hp += (short)v;
            d->poison = 0;
            popup(ti, PK_HEAL, v);
            break;
        case AK_MP:
            v = s->power;
            if (d->mp + v > d->mmp) v = d->mmp - d->mp;
            d->mp += (short)v;
            popup(ti, PK_MP, v);
            break;
        case AK_REVIVE:
            d->hp = (short)((d->mhp * s->power) / 100);
            if (d->hp < 1) d->hp = 1;
            d->wait = (short)wait_time(d, 50);
            popup(ti, PK_WORD, W_REVIVE);
            popup(ti, PK_HEAL, d->hp);
            unit_anim(d, A_IDLE);
            break;
        case AK_SHIELD:
            d->shield = (char)s->power;
            popup(ti, PK_WORD, W_SHIELD);
            break;
        case AK_SLEEP:
            if (rnd(100) < 70) { d->sleep = (char)s->power; popup(ti, PK_WORD, W_SLEEP); }
            else popup(ti, PK_WORD, W_MISS);
            break;
        case AK_POISON:
            if (rnd(100) < 75) { d->poison = (char)s->power; popup(ti, PK_WORD, W_POISON); }
            else popup(ti, PK_WORD, W_MISS);
            break;
        }
    }
    switch (s->fx) {
    case FX_SLASH:  if (hitSound) sfx(u->side == 0 && u->kind == 0 ? &sndHieb : u->side == 1 && u->kind == MK_WOLF ? &sndBiss : u->side == 1 && u->fig < 0 ? &sndSchlag : &sndHieb); break;
    case FX_FIRE:   sfx(&sndFeuer); break;
    case FX_ICE:    sfx(&sndFrost); break;
    case FX_BOLT:   sfx(&sndBlitz); break;
    case FX_HEAL: case FX_LIFE: sfx(&sndHeilung); break;
    case FX_POTION: case FX_ETHER: sfx(&sndTrank); break;
    case FX_SHIELD: sfx(&sndSchutz); break;
    case FX_POISON: sfx(&sndGift); break;
    case FX_SLEEP:  sfx(&sndSchlaf); break;
    case FX_DARK:   sfx(&sndBlitz); break;
    case FX_STOMP:  sfx(&sndStampf); shakeT = 14; break;
    }
}

static int count_side(int side)
{
    int i, n = 0;
    for (i = 0; i < MAX_UNITS; i++) if (alive(i) && units[i].side == side) n++;
    return n;
}

static void bset(int s) { bstate = s; bt = 0; }
static void bwait(int s, int frames) { bstate = B_WAIT; bt = 0; waitNext = s; waitLen = F(frames); }

static void battle_won(void);
static void battle_lost(void);

/* nach jeder Aktion und jedem Giftschaden: ist der Kampf vorbei? */
static int check_end(void)
{
    if (!count_side(1)) { bwait(B_WIN, 40); return 1; }
    if (!count_side(0)) { bwait(B_LOSE, 50); return 1; }
    return 0;
}

static void action_update(void)
{
    Unit *u = &units[cur.user];
    int w;
    cur.prev = cur.t;
    cur.t += tick();

    if (cur.kind == ACT_MELEE) {
        if (cur.t < cur.run) {                                      /* hinlaufen */
            w = ease((cur.t << 12) / cur.run);
            u->x = u->hx + (((cur.sx - u->hx) * w) >> 12);
            u->z = u->hz + (((cur.sz - u->hz) * w) >> 12);
            u->face = (short)r3d_atan2((int)(cur.sx - u->hx), (int)(cur.sz - u->hz));
            if (u->fig < 0) u->y = -((iabs(isin(cur.t * 40)) * 24) >> 12);
        } else if (cur.t < cur.back) {                             /* zuschlagen */
            if (cur.prev < cur.run) { unit_anim(u, A_STRIKE); u->x = cur.sx; u->z = cur.sz; u->y = 0; u->face = u->homeFace; }
        } else if (cur.t < cur.len) {                              /* zurueckspringen */
            w = ease(((cur.t - cur.back) << 12) / (cur.len - cur.back));
            if (cur.prev < cur.back) unit_anim(u, A_IDLE);
            u->x = cur.sx + (((u->hx - cur.sx) * w) >> 12);
            u->z = cur.sz + (((u->hz - cur.sz) * w) >> 12);
            u->y = -((isin(w >> 1) * 40) >> 12);
        }
    } else if (cur.kind == ACT_SPELL) {
        int i;
        if (cur.t >= F(16) && cur.t < cur.impact)
            for (i = 0; i < cur.n; i++) fx_stream(skills[cur.skill].fx, &units[(int)cur.tg[i]]);
        if (crossed(cur.len - F(14))) unit_anim(u, A_IDLE);
    } else if (cur.kind == ACT_ITEM) {
        int i;
        if (cur.t >= F(8) && cur.t < cur.impact)
            for (i = 0; i < cur.n; i++) fx_stream(skills[cur.skill].fx, &units[(int)cur.tg[i]]);
        if (crossed(cur.len - F(12))) unit_anim(u, A_IDLE);
    } else if (cur.kind == ACT_STOMP) {
        if (crossed(cur.len - F(16))) unit_anim(u, A_IDLE);
    } else if (cur.kind == ACT_GUARD) {
        if (cur.t < F(16)) fx_stream(FX_SHIELD, u);
    }

    if (crossed(cur.impact)) {
        if (cur.kind == ACT_GUARD) { fx_burst(FX_SHIELD, u); sfx(&sndSchutz); }
        else action_apply();
    }
    if (cur.t >= cur.len) {
        u->x = u->hx; u->z = u->hz; u->y = 0; u->face = u->homeFace;
        if (u->anim != A_IDLE) unit_anim(u, A_IDLE);
        u->wait = (short)wait_time(u, skills[cur.skill].delay);
        if (!check_end()) bwait(B_NEXT, 10);
    }
}

/* ================================================================== Gegner-KI */

static int ai_pick_hero(int skill)
{
    int i, n = 0, cand[HEROES], low = -1;
    const Skill *s = &skills[skill];
    for (i = 0; i < HEROES; i++) {
        if (!alive(i)) continue;
        if (s->kind == AK_SLEEP && units[i].sleep) continue;
        if (s->kind == AK_POISON && units[i].poison) continue;
        cand[n++] = i;
        if (low < 0 || units[i].hp * 100 / units[i].mhp < units[low].hp * 100 / units[low].mhp) low = i;
    }
    if (!n) return -1;
    if (low >= 0 && rnd(100) < 40) return low;
    return cand[rnd(n)];
}

static void ai_turn(int ui)
{
    Unit *u = &units[ui];
    const MonDef *m = &monDefs[(int)u->kind];
    int sk = SK_ATTACK, r = rnd(100), t;

    if (m->skill2 >= 0 && r < m->chance2) sk = m->skill2;
    else if (m->skill1 >= 0 && r < m->chance1 + (m->skill2 >= 0 ? m->chance2 : 0)) sk = m->skill1;
    if (u->kind == MK_RITTER) {
        /* der Schattenritter: verletzt saugt er Leben, mit gluehender Klinge wird er schneller */
        if (u->hp * 10 < u->mhp * 7 && rnd(100) < 25) sk = SK_MOONDRAIN;
        if (u->phase && rnd(100) < 20) sk = SK_DARKNESS;
    }
    t = ai_pick_hero(sk);
    if (t < 0) { sk = SK_ATTACK; t = ai_pick_hero(sk); }
    if (t < 0) { u->wait = (short)wait_time(u, 100); bwait(B_NEXT, 8); return; }
    action_start(ui, sk, -1, t);
    bset(B_ACT);
}

/* ================================================================== Kampf */

static const short heroHome[HEROES][2] = { { 230, -190 }, { 300, 0 }, { 370, 190 } };
static const short monSlots[4][4][2] = {
    { { -290, 10 } },
    { { -280, -120 }, { -250, 150 } },
    { { -320, 10 }, { -240, -190 }, { -240, 210 } },
    { { -320, -60 }, { -240, -220 }, { -240, 200 }, { -380, 160 } },
};

static VECTOR camEye, camAt, goalEye, goalAt;
static int camOrbit, camOrbitGoal;

static void battle_setup(int st)
{
    const Stage *s = &stages[st];
    int i, n = 0, k;
    for (i = 0; i < MAX_UNITS; i++) units[i].used = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    for (i = 0; i < MAX_POPS; i++) pops[i].t = 99;
    stageNo = st;
    arena_build(st);
    for (i = 0; i < HEROES; i++) hero_place(i, heroHome[i][0], heroHome[i][1], 3072);
    for (i = 0; i < 4; i++) if (s->mons[i] >= 0) n++;
    for (i = 0; i < n; i++) {
        Unit *u = &units[HEROES + i];
        const MonDef *m = &monDefs[(int)s->mons[i]];
        int same = 0, before = 0;
        for (k = 0; k < n; k++) if (s->mons[k] == s->mons[i]) { same++; if (k < i) before++; }
        u->used = 1; u->side = 1; u->kind = s->mons[i];
        unit_name(u, m->name, same > 1 ? 'A' + before : 0);
        u->hp = u->mhp = m->hp; u->mp = u->mmp = 0;
        u->atk = m->atk; u->def = m->def; u->mag = m->mag; u->spd = m->spd;
        u->poison = u->sleep = u->shield = u->guard = 0; u->phase = 0;
        u->hx = u->x = monSlots[n - 1][i][0];
        u->hz = u->z = monSlots[n - 1][i][1];
        u->y = 0;
        u->face = u->homeFace = 1024;
        u->anim = A_IDLE; u->at = 0; u->hurt = 0; u->gone = 0;
        unit_setup_figure(u, m->fig);
    }
    for (i = 0; i < MAX_UNITS; i++) if (units[i].used) units[i].wait = (short)((wait_time(&units[i], 100) * (40 + rnd(60))) / 100);
    for (i = 0; i < ITEMS; i++) itemsAtStart[i] = save.items[i];
    xpGain = 0;
    turn = -1;
    msgT = 0; flashT = 0; boltT = 0; shakeT = 0;
    camOrbit = camOrbitGoal = 0;
    camEye.vx = 900; camEye.vy = -900; camEye.vz = -1700;
    camAt.vx = 0; camAt.vy = -100; camAt.vz = 0;
    music(st == STAGES - 1 ? 2 : 1);
    state = S_BATTLE; stateT = 0;
    bset(B_INTRO);
}

static void battle_won(void)
{
    int h;
    sfx(&sndSieg);
    music(-1);
    for (h = 0; h < HEROES; h++) {
        HeroSave *hs = &save.hero[h];
        int k;
        lvBefore[h] = hs->level;
        learned[h] = -1;
        hs->xp += (short)xpGain;
        while (hs->level < MAX_LEVEL && hs->xp >= xpNext[hs->level - 1]) {
            hs->level++;
            for (k = 0; k < 4; k++) if (heroDefs[h].skills[k] >= 0 && skills[(int)heroDefs[h].skills[k]].level == hs->level) learned[h] = heroDefs[h].skills[k];
        }
        if (units[h].hp > 0) unit_anim(&units[h], A_WIN);
    }
    for (h = 0; h < ITEMS; h++) {
        int v = save.items[h] + stages[stageNo].reward[h];
        save.items[h] = (u_char)(v > 9 ? 9 : v);
    }
}

static void battle_lost(void)
{
    sfx(&sndNiederlage);
    music(-1);
}

/* Kandidaten fuer die Zielwahl (sortiert nach z: oben auf dem Bild = hinten) */
static void target_list(int user, int skill)
{
    const Skill *s = &skills[skill];
    int i, k, side = units[user].side;
    tgtCount = 0;
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used) continue;
        if (s->target == TG_ENEMY && (u->side == side || u->hp <= 0)) continue;
        if (s->target == TG_ALLY && (u->side != side || u->hp <= 0)) continue;
        if (s->target == TG_DEAD && (u->side != side || u->hp > 0)) continue;
        if (s->target == TG_ENEMIES && (u->side == side || u->hp <= 0)) continue;
        if (s->target == TG_ALLIES && (u->side != side || u->hp <= 0)) continue;
        if (s->target == TG_SELF && i != user) continue;
        tgtList[tgtCount++] = i;
    }
    for (i = 1; i < tgtCount; i++)               /* nach z sortieren, das vorderste zuerst */
        for (k = i; k > 0 && units[tgtList[k]].hz < units[tgtList[k - 1]].hz; k--) {
            int t = tgtList[k]; tgtList[k] = tgtList[k - 1]; tgtList[k - 1] = t;
        }
}

static int group_target(int skill) { return skills[skill].target == TG_ENEMIES || skills[skill].target == TG_ALLIES; }

static void open_targets(int skill, int item)
{
    int i, best = 0;
    tgtSkill = skill;
    tgtItem = item;
    target_list(turn, skill);
    /* Heilen: der am schwersten Verletzte zuerst */
    if (skills[skill].target == TG_ALLY) {
        for (i = 1; i < tgtCount; i++) {
            const Unit *a = &units[tgtList[i]], *b = &units[tgtList[best]];
            if (a->hp * 100 / a->mhp < b->hp * 100 / b->mhp) best = i;
        }
    }
    tgtCursor = best;
    bset(B_TARGET);
}

static void open_list(int mode)
{
    const HeroDef *d = &heroDefs[(int)units[turn].kind];
    int k;
    listMode = mode;
    listCount = 0;
    if (mode == 0) {
        for (k = 0; k < 4; k++) {
            int s = d->skills[k];
            if (s >= 0 && skills[s].level <= save.hero[(int)units[turn].kind].level) listItem[listCount++] = s;
        }
    } else {
        for (k = 0; k < ITEMS; k++) listItem[listCount++] = k;
    }
    if (listCursor >= listCount) listCursor = 0;
    bset(B_LIST);
}

/* Wartezeit des Befehls, auf dem der Cursor steht (fuer die Vorschau der Zugreihenfolge) */
static int preview_delay(void)
{
    if (bstate == B_MENU) {
        if (cmdCursor == 0) return skills[SK_ATTACK].delay;
        if (cmdCursor == 3) return skills[SK_GUARD].delay;
        return 100;
    }
    if (bstate == B_LIST) return listMode == 0 ? skills[listItem[listCursor]].delay : skills[(int)itemSkill[listItem[listCursor]]].delay;
    if (bstate == B_TARGET) return skills[tgtSkill].delay;
    if (bstate == B_ACT && turn == cur.user) return skills[cur.skill].delay;
    return 100;
}

static void battle_input(void)
{
    Unit *u = &units[turn];
    if (bstate == B_MENU) {
        if (pad_repeat(0, PADLup))   { cmdCursor = (cmdCursor + 3) & 3; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { cmdCursor = (cmdCursor + 1) & 3; sfx(&sndMove); }
        if (pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (cmdCursor == 0) open_targets(SK_ATTACK, -1);
            if (cmdCursor == 1) { listCursor = 0; open_list(0); }
            if (cmdCursor == 2) { listCursor = 0; open_list(1); }
            if (cmdCursor == 3) { action_start(turn, SK_GUARD, -1, turn); bset(B_ACT); }
        }
    } else if (bstate == B_LIST) {
        if (pad_repeat(0, PADLup))   { listCursor = (listCursor + listCount - 1) % listCount; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { listCursor = (listCursor + 1) % listCount; sfx(&sndMove); }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); bset(B_MENU); }
        if (pad_pressed(0, PADRdown)) {
            int skill = listMode == 0 ? listItem[listCursor] : itemSkill[listItem[listCursor]];
            int ok = listMode == 0 ? u->mp >= skills[skill].mp : save.items[listItem[listCursor]] > 0;
            target_list(turn, skill);
            if (!ok || !tgtCount) { sfx(&sndDeny); return; }
            sfx(&sndSelect);
            open_targets(skill, listMode == 1 ? listItem[listCursor] : -1);
        }
    } else if (bstate == B_TARGET) {
        if (!group_target(tgtSkill) && tgtCount > 1) {
            if (pad_repeat(0, PADLup | PADLright)) { tgtCursor = (tgtCursor + 1) % tgtCount; sfx(&sndMove); }
            if (pad_repeat(0, PADLdown | PADLleft)) { tgtCursor = (tgtCursor + tgtCount - 1) % tgtCount; sfx(&sndMove); }
        }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); bset(tgtSkill == SK_ATTACK ? B_MENU : B_LIST); }
        if (pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            action_start(turn, tgtSkill, tgtItem, tgtList[tgtCursor]);
            bset(B_ACT);
        }
    }
}

static void battle_update(void)
{
    int i;
    bt += tick();
    if (msgT > 0) msgT -= tick();

    switch (bstate) {
    case B_INTRO:
        if (bt >= F(80) || pad_pressed(0, PADRdown)) bset(B_NEXT);
        break;
    case B_WAIT:
        if (bt >= waitLen) bset(waitNext);
        break;
    case B_NEXT:
        turn = next_turn();
        if (turn < 0) break;
        {
            Unit *u = &units[turn];
            u->guard = 0;
            if (u->shield > 0) u->shield--;
            if (u->poison > 0) {
                int d = u->mhp / 12 + 1;
                u->poison--;
                fx_burst(FX_POISON, u);
                sfx(&sndGift);
                damage_unit(turn, d);
                if (u->hp <= 0) { u->wait = 0; if (!check_end()) bwait(B_NEXT, 30); break; }
                bwait(B_TURN, 30);
                break;
            }
        }
        bset(B_TURN);
        break;
    case B_TURN: {
        Unit *u = &units[turn];
        if (u->sleep > 0) {
            u->sleep--;
            popup(turn, PK_WORD, W_SLEEP);
            fx_burst(FX_SLEEP, u);
            u->wait = (short)wait_time(u, 100);
            bwait(B_NEXT, 30);
            break;
        }
        if (u->side == 0) { cmdCursor = 0; msgT = 0; bset(B_MENU); }
        else {
            if (u->kind == MK_RITTER && !u->phase && u->hp * 2 < u->mhp) {
                u->phase = 1;
                u->spd += 4;
                msgUnit = turn; msgSkill = -1; msgT = F(90);
                flash(8, 60, 90, 120);
                sfx(&sndSchutz);
            }
            ai_turn(turn);
        }
        break;
    }
    case B_MENU: case B_LIST: case B_TARGET:
        battle_input();
        break;
    case B_ACT:
        action_update();
        break;
    case B_WIN:
        if (bt == tick()) battle_won();
        if (bt >= F(60) && bt - tick() < F(60)) {
            for (i = 0; i < HEROES; i++) if (save.hero[i].level > lvBefore[i]) break;
            if (i < HEROES) sfx(&sndStufe);
        }
        if (bt > F(90) && pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (stageNo + 1 >= STAGES) {
                save.cleared = 1;
                save.stage = 0;
                state = S_END; stateT = 0;
                if (card_save(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK) { hasSave = 1; cardStage = 0; cardCleared = 1; }
            } else {
                save.stage = (u_char)(stageNo + 1);
                state = S_CAMP; stateT = 0;
            }
        }
        break;
    case B_LOSE:
        if (bt == tick()) battle_lost();
        if (bt > F(90)) {
            if (pad_pressed(0, PADRdown)) {
                sfx(&sndSelect);
                for (i = 0; i < ITEMS; i++) save.items[i] = itemsAtStart[i];
                battle_setup(stageNo);
            } else if (pad_pressed(0, PADRright)) {
                sfx(&sndBack);
                for (i = 0; i < ITEMS; i++) save.items[i] = itemsAtStart[i];
                state = S_TITLE; stateT = 0;
            }
        }
        break;
    }
    if (pad_pressed(0, PADL1)) camOrbitGoal -= 384;
    if (pad_pressed(0, PADR1)) camOrbitGoal += 384;
    camOrbitGoal = clampi(camOrbitGoal, -768, 768);
}

/* Bewegung und Posen aller Figuren (jedes Bild) */
static void units_update(void)
{
    int i;
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used) continue;
        u->at += tick();
        if (u->hurt > 0) u->hurt--;
        if (u->anim == A_HURT && u->at > F(14)) unit_anim(u, A_IDLE);
        if (u->fig >= 0) {
            /* Grundpose wechselt (Abwehr, Schlaf, schwach, KO): weich ueberblenden */
            int b = base_pose(u);
            if (b != u->lastBase) { if (u->anim == A_IDLE) unit_anim(u, A_IDLE); u->lastBase = (signed char)b; }
        }
        if (u->gone > 0 && u->gone < 40) {
            VECTOR c;
            u->gone++;
            unit_center(u, &c);
            if (u->gone < 30 && (frame & 1)) fx_add(C_SPARK, c.vx + rnd(60) - 30, c.vy + rnd(60) - 30, c.vz + rnd(40) - 20, 0, -30, 0, 20, 12, 0, 190, 120, 255, 1);
        }
        if (u->fig >= 0) figure_pose(u);
    }
    for (i = 0; i < MAX_POPS; i++) if (pops[i].t < 99) pops[i].t++;
}

/* ================================================================== Kamera */

static void cam_goal(long ax, long ay, long az, long dist, long height, int yaw)
{
    goalAt.vx = ax; goalAt.vy = ay; goalAt.vz = az;
    goalEye.vx = ax + ((isin(yaw) * dist) >> 12);
    goalEye.vy = ay + height;
    goalEye.vz = az + ((icos(yaw) * dist) >> 12);
}

static void camera_update(int k)
{
    camEye.vx += ((goalEye.vx - camEye.vx) * k) >> 6;
    camEye.vy += ((goalEye.vy - camEye.vy) * k) >> 6;
    camEye.vz += ((goalEye.vz - camEye.vz) * k) >> 6;
    camAt.vx += ((goalAt.vx - camAt.vx) * k) >> 6;
    camAt.vy += ((goalAt.vy - camAt.vy) * k) >> 6;
    camAt.vz += ((goalAt.vz - camAt.vz) * k) >> 6;
}

static void battle_camera(void)
{
    /* Grundstellung: von vorne (-z) auf beide Seiten, die Gruppe rechts; L1/R1 drehen, sanftes Pendeln */
    int sway = (isin(frame * 6) * 110) >> 12;
    int yaw = 1940 + camOrbit + sway;
    camOrbit += (camOrbitGoal - camOrbit) / 8;
    if (bstate == B_ACT) {
        const Unit *u = &units[cur.user];
        const Unit *t = &units[(int)cur.tg[0]];
        long ax = (u->x + t->x) / 2, az = (u->z + t->z) / 4;
        int dist = 900;
        if (cur.kind == ACT_SPELL && cur.t > F(18)) ax = (u->x + t->x * 2) / 3;
        if (cur.kind == ACT_GUARD || cur.kind == ACT_STOMP || cur.n > 1) { ax = u->x / 3; az = u->z / 4; dist = 1000; }
        /* ueber die Schulter des Handelnden: Kamera ein Stueck auf seine Seite drehen */
        cam_goal(ax, -100, az, dist, -300, yaw + (u->side == 0 ? -120 : 160));
    } else if (bstate == B_WIN) {
        cam_goal(300, -150, 0, 600, -120, 2700 + (bt / 3) * 2);   /* von vorn um die Gruppe */
    } else if (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET) {
        const Unit *u = &units[turn];
        cam_goal(u->x / 3, -100, u->z / 3, 960, -320, yaw);
    } else {
        cam_goal(0, -100, 0, 1000, -340, yaw);
    }
    camera_update(bstate == B_INTRO ? 3 : 5);
}

static void scene_heroes(long r, int faceIn)
{
    int h;
    for (h = 0; h < HEROES; h++) {
        int a = 3072 + h * 1365;            /* Runa vorn in der Mitte */
        long x = (icos(a) * r) >> 12, z = (isin(a) * r) >> 12;
        hero_place(h, x, z, faceIn ? r3d_atan2((int)-x, (int)-z) : 2048);
    }
}

static void camera_apply(void)
{
    VECTOR eye = camEye;
    if (shakeT > 0) { eye.vy += (shakeT & 1) ? shakeT * 2 : -shakeT * 2; shakeT--; }
    r3d_camera_lookat(&eye, &camAt);
}

/* ================================================================== Ablauf */

static const char *tempoNames[] = { "NORMAL", "SCHNELL" };
static const MenuItem titleItems[] = {
    { "NEUE REISE" },
    { "WEITERREISEN" },
    { "TEMPO", &tempo, 0, 1, tempoNames },
    { "ANLEITUNG" },
};
static const MenuItem campItems[] = {
    { "WEITERZIEHEN" },
    { "GRUPPE" },
    { "SPEICHERN" },
    { "ZUM TITEL" },
};
static const MenuItem pauseItems[] = {
    { "WEITER" },
    { "TEMPO", &tempo, 0, 1, tempoNames },
    { "NEU BEGINNEN" },
    { "ZUM TITEL" },
};
static Menu titleMenu, campMenu, pauseMenu;

static void set_state(int s) { state = s; stateT = 0; }

static void new_game(void)
{
    int h;
    for (h = 0; h < (int)sizeof save; h++) ((u_char *)&save)[h] = 0;
    save.version = 1;
    save.tempo = (u_char)tempo;
    for (h = 0; h < HEROES; h++) save.hero[h].level = 1;
    save.items[0] = 3; save.items[1] = 1; save.items[2] = 1;
}

static void enter_scene(int st, int faceIn, long r)
{
    int i;
    for (i = 0; i < MAX_UNITS; i++) units[i].used = 0;
    for (i = 0; i < MAX_POPS; i++) pops[i].t = 99;
    arena_build(st);
    scene_heroes(r, faceIn);
}

static void update_title(void)
{
    int c;
    if (stateT == 1) { enter_scene(STAGES - 1, 0, 170); campFire = 0; }
    music(0);
    cam_goal(0, -40, 0, 730, -150, 2048 + ((isin(stateT * 3) * 500) >> 12));
    camera_update(stateT < 3 ? 64 : 4);
    if (state == S_HELP) {
        if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); if (++helpPage > 2) { helpPage = 0; set_state(S_TITLE); stateT = 2; } }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); helpPage = 0; set_state(S_TITLE); stateT = 2; }
        return;
    }
    if (state == S_STORY) {
        if (stateT > 30 && pad_pressed(0, PADRdown)) { sfx(&sndSelect); set_state(S_CAMP); }
        return;
    }
    c = menu_update(&titleMenu);
    if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
    if (c == 0) { sfx(&sndSelect); new_game(); set_state(S_STORY); stateT = 2; }
    if (c == 1) {
        /* immer den Stand von der Karte holen, nicht den einer eben abgebrochenen Reise */
        if (hasSave && card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1) {
            sfx(&sndSelect);
            tempo = save.tempo;
            set_state(S_CAMP);
        } else sfx(&sndDeny);
    }
    if (c == 3) { sfx(&sndSelect); helpPage = 0; set_state(S_HELP); stateT = 2; }
}

static void update_camp(void)
{
    int c, i;
    if (stateT == 1) {
        enter_scene(save.stage, 1, 150);
        campFire = 1;
        cardMsgT = 0;
        campMenu.cursor = 0;
        for (i = 0; i < HEROES; i++) units[i].anim = A_IDLE;
    }
    music(3);
    cam_goal(0, -40, 0, 820, -300, 3400 + stateT * 3);
    camera_update(stateT < 3 ? 64 : 4);
    if (cardMsgT > 0) cardMsgT--;
    if (frame % 3 == 0) fx_add(C_FLAME, rnd(30) - 15, -10, rnd(30) - 15, rnd(5) - 2, -22 - rnd(12), rnd(5) - 2, 22, 22 + rnd(10), -6, 255, 130, 40, 1);
    if (state == S_PARTY) {
        if (pad_pressed(0, PADRright) || pad_pressed(0, PADRdown)) { sfx(&sndBack); set_state(S_CAMP); stateT = 2; }
        return;
    }
    c = menu_update(&campMenu);
    if (campMenu.moved) sfx(&sndMove);
    if (c == 0) { sfx(&sndSelect); campFire = 0; battle_setup(save.stage); }
    if (c == 1) { sfx(&sndSelect); set_state(S_PARTY); stateT = 2; }
    if (c == 2) {
        save.tempo = (u_char)tempo;
        cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
        cardMsgT = 150;
        if (cardMsg == CARD_OK) { hasSave = 1; cardStage = save.stage; cardCleared = save.cleared; sfx(&sndSelect); }
        else sfx(&sndDeny);
    }
    if (c == 3) { sfx(&sndBack); set_state(S_TITLE); }
}

static void update(void)
{
    frame++;
    stateT++;
    if (state != S_PAUSE) {               /* in der Pause steht alles still */
        fx_update();
        units_update();
        if (flashT > 0) flashT--;
        if (boltT > 0) boltT--;
    }
    switch (state) {
    case S_TITLE: case S_HELP: case S_STORY:
        update_title();
        break;
    case S_CAMP: case S_PARTY:
        update_camp();
        break;
    case S_BATTLE:
        if (pad_pressed(0, PADstart)) { sfx(&sndSelect); pauseMenu.cursor = 0; state = S_PAUSE; music_pause(); break; }
        battle_update();
        battle_camera();
        if (stageNo == 3 && (frame & 3) == 0)      /* Schnee am Frostpass */
            fx_add(C_SPARK, rnd(2400) - 1200, -60 - rnd(600), rnd(2000) - 600, 6, 28, 0, 60, 7, 0, 200, 210, 230, 1);
        if (stageNo == 5 && (frame & 7) == 0)      /* Mondstaub im Tempel */
            fx_add(C_SPARK, rnd(2000) - 1000, -rnd(100), rnd(1600) - 400, 0, -14, 0, 70, 8, 0, 90, 110, 200, 1);
        break;
    case S_PAUSE: {
        int c = menu_update(&pauseMenu);
        if (pauseMenu.moved || pauseMenu.changed) sfx(&sndMove);
        if (c == 0 || c == MENU_BACK || pad_pressed(0, PADstart)) { sfx(&sndBack); state = S_BATTLE; music_resume(); }
        if (c == 2) { int i; sfx(&sndSelect); for (i = 0; i < ITEMS; i++) save.items[i] = itemsAtStart[i]; musicOn = -2; battle_setup(stageNo); }
        if (c == 3) { int i; sfx(&sndBack); for (i = 0; i < ITEMS; i++) save.items[i] = itemsAtStart[i]; set_state(S_TITLE); }
        break;
    }
    case S_END:
        if (stateT == 1) { enter_scene(STAGES - 1, 0, 170); campFire = 0; { int h; for (h = 0; h < HEROES; h++) unit_anim(&units[h], A_WIN); } }
        music(0);
        cam_goal(0, -150, 0, 700, -130, 2048 + ((isin(stateT * 4) * 600) >> 12));
        camera_update(stateT < 3 ? 64 : 4);
        if ((frame & 3) == 0) fx_add(C_SPARK, rnd(800) - 400, -rnd(300), rnd(800) - 400, 0, -20, 0, 60, 10, 0, 150, 170, 255, 1);
        if (stateT > 120 && pad_pressed(0, PADRdown)) { sfx(&sndSelect); set_state(S_TITLE); }
        break;
    }
}

/* ================================================================== Zeichnen */

static void draw_rigid_monster(Unit *u)
{
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int t = frame * 3 + u->name[0] * 37 + (int)(u->hz & 255), sx = 4096, sy = 4096, pitch = 0, i;
    long y = u->y, knock = u->hurt > 0 ? -(u->hurt * u->hurt) / 3 : 0;
    const Mesh *m = &meshes[(int)monDefs[(int)u->kind].mesh];

    switch (u->kind) {
    case MK_MOOS: {
        int s = isin(t * 16);
        sy = 4096 + s / 12;
        sx = 4096 - s / 24;
        if (u->anim == A_STRIKE) { sy = 4096 + 900; sx = 4096 - 500; }
        if (u->anim == A_CAST) { sy = 4096 - ((isin(u->at * 40) * 600) >> 12); sx = 4096 + 300; }
        break;
    }
    case MK_KAEFER:
        y += (isin(t * 22) * 3) >> 12;
        if (u->anim == A_STRIKE) pitch = DEG(14);
        break;
    case MK_IRRLICHT:
        y += -110 + ((isin(t * 14) * 16) >> 12);
        if (u->anim == A_CAST) y -= 30;
        break;
    case MK_WOLF:
        sy = 4096 + isin(t * 18) / 40;
        if (u->anim == A_RUN) pitch = DEG(8);
        if (u->anim == A_STRIKE) pitch = -DEG(6);
        if (u->anim == A_CAST) pitch = -DEG(16);
        break;
    }
    if (u->anim == A_STRIKE) {
        int a = u->at / 3;
        knock += a < 8 ? a * 6 : a < 16 ? 48 - (a - 8) * 6 : 0;          /* zustossen */
    }
    if (u->gone) { sx = sy = 4096 - u->gone * 128; if (sx < 0) return; y += u->gone; }
    pos.vx = u->x + knock;
    pos.vy = y;
    pos.vz = u->z;
    rot.vx = (short)pitch; rot.vy = u->face; rot.vz = 0;
    r3d_object_matrix(&w, &pos, &rot);
    for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * sx) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * sy) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * sx) >> 12);
    }
    r3d_draw_mesh_matrix(m, 0, &w);
    if (u->kind == MK_IRRLICHT) {
        int f = 170 + ((isin(t * 50) * 50) >> 12);
        if (u->gone) f = (f * (32 - u->gone)) / 32;
        if (f > 0) fx_quad(&pos, 70, C_GLOW, (f * 140) >> 8, f, (f * 120) >> 8, 1, -20);
    }
}

static void draw_figure(Unit *u)
{
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int i, k = 4096;
    long knock = u->hurt > 0 ? (u->hurt * u->hurt) / 4 : 0;
    if (u->side == 1) knock = -knock;
    if (u->gone) { k = 4096 - u->gone * 128; if (k <= 0) return; }
    pos.vx = u->x + knock;
    pos.vy = u->y + u->lift;
    pos.vz = u->z;
    rot.vx = 0; rot.vy = u->face; rot.vz = 0;
    r3d_object_matrix(&w, &pos, &rot);
    if (k != 4096) for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * k) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * k) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * k) >> 12);
    }
    r3d_draw_mesh_bones(&meshes[(int)figs[(int)u->fig].mesh], u->skel.mat, &w);
    /* Glanz an der Stabspitze beim Zaubern; die Mondklinge leuchtet immer */
    if (u->anim == A_CAST || u->anim == A_ITEM || (u->side == 1 && u->kind == MK_RITTER)) {
        const Figure *fg = &figs[(int)u->fig];
        VECTOR tip;
        int g = u->anim == A_CAST ? clampi(u->at * 3, 0, 200) : 90 + ((isin(frame * 40) * 40) >> 12);
        if (u->side == 1 && u->phase) g += 60;
        if (u->anim == A_ITEM) { body_point(u, B_LARM_L, -fg->tip[0], fg->tip[1], 0, &tip); g = 160; }
        else body_point(u, B_LARM_R, fg->tip[0], fg->tip[1], fg->tip[2], &tip);
        fx_quad(&tip, u->anim == A_CAST ? 34 : 24, C_GLOW, (g * 200) >> 8, (g * 230) >> 8, g, 1, -30);
    }
}

static void draw_bolt(void)
{
    VECTOR a, b, c;
    int i;
    if (boltT <= 0) return;
    unit_center(&units[boltUnit], &c);
    a.vx = c.vx + rnd(80) - 40; a.vy = c.vy - 900; a.vz = c.vz + rnd(80) - 40;
    for (i = 1; i <= 6; i++) {
        b.vx = a.vx + (c.vx - a.vx) / (7 - i) + (i < 6 ? rnd(90) - 45 : 0);
        b.vy = a.vy + (c.vy - a.vy) / (7 - i);
        b.vz = a.vz + (c.vz - a.vz) / (7 - i) + (i < 6 ? rnd(60) - 30 : 0);
        r3d_line(&a, &b, 230, 240, 255);
        a.vx += 3;
        b.vx += 3;
        r3d_line(&a, &b, 120, 140, 255);
        a = b;
    }
}

static void draw_world(void)
{
    const Stage *s = &stages[arenaStage < 0 ? 0 : arenaStage];
    VECTOR pos;
    SVECTOR rot;
    int i;
    r3d_horizon(s->sky[0], s->sky[1], s->sky[2], s->g2[0], s->g2[1], s->g2[2]);
    pos.vx = 0; pos.vy = 0; pos.vz = 0;
    rot.vx = 0; rot.vy = 0; rot.vz = 0;
    r3d_draw_mesh(&ground, &pos, &rot);
    for (i = 0; i < nprops; i++) {
        pos.vx = props[i].x; pos.vy = 0; pos.vz = props[i].z;
        rot.vy = props[i].rot;
        r3d_draw_mesh(&meshes[props[i].mesh], &pos, &rot);
    }
    if (campFire) {
        pos.vx = 0; pos.vy = 0; pos.vz = 0; rot.vy = 0;
        r3d_draw_mesh(&meshes[M_LAGERFEUER], &pos, &rot);
        pos.vy = -40;
        i = 200 + ((isin(frame * 70) * 40) >> 12);
        fx_quad(&pos, 120, C_GLOW, i, (i * 120) >> 8, (i * 50) >> 8, 1, 0);
    }
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used || u->gone >= 32) continue;
        pos.vx = u->x; pos.vy = 0; pos.vz = u->z;
        r3d_shadow(&pos, u->side == 0 ? 40 : monDefs[(int)u->kind].radius, u->gone ? 40 : 90);
        if (u->fig >= 0) draw_figure(u);
        else draw_rigid_monster(u);
    }
    fx_draw();
    draw_bolt();
}

/* Zahl als Sprite-Ziffern (row 0 Schaden, 1 Heilung, 2 MP), x = Mitte */
static void draw_number(int x, int y, int value, int row)
{
    char d[5];
    int n = 0, i;
    if (value < 0) value = 0;
    do { d[n++] = (char)(value % 10); value /= 10; } while (value && n < 5);
    x -= n * 4;
    for (i = n - 1; i >= 0; i--, x += 8) gfx_sprite_part(&numTex, x, y, d[i] * 8, row * 10, 8, 10, 9);
}

static void draw_pointer(const Unit *u, int bob)
{
    VECTOR pos;
    SVECTOR rot;
    pos.vx = u->x;
    pos.vy = u->y - unit_head(u) - 22 - ((iabs(isin(frame * 60)) * bob) >> 12);
    pos.vz = u->z;
    rot.vx = 0; rot.vy = (short)(frame * 40); rot.vz = 0;
    r3d_draw_mesh(&meshes[M_ZEIGER], &pos, &rot);
}

static void draw_overlays(void)
{
    int i, sx, sy;
    if (state != S_BATTLE && state != S_PAUSE) return;
    /* Zeiger: wer dran ist / wen man waehlt */
    if (bstate == B_MENU || bstate == B_LIST) draw_pointer(&units[turn], 14);
    if (bstate == B_TARGET) {
        for (i = 0; i < tgtCount; i++) {
            const Unit *u = &units[tgtList[i]];
            VECTOR p;
            if (!group_target(tgtSkill) && i != tgtCursor) continue;
            draw_pointer(u, 14);
            /* Lebensbalken des Ziels */
            p.vx = u->x; p.vy = u->y - unit_head(u) - 14; p.vz = u->z;
            if (u->side == 1 && r3d_project(&p, &sx, &sy) > 0) hud_bar(sx - 16, sy, 32, 4, u->hp, u->mhp, 240, 90, 70, 10);
        }
    }
    for (i = 0; i < MAX_POPS; i++) {
        Popup *pp = &pops[i];
        const Unit *u;
        VECTOR p;
        if (pp->t >= 60 || pp->unit < 0) continue;
        u = &units[(int)pp->unit];
        p.vx = u->x; p.vy = u->y - unit_head(u) - 6; p.vz = u->z;
        if (r3d_project(&p, &sx, &sy) <= 0) continue;
        sy -= (pp->t < 10 ? pp->t * 2 : 20 + (pp->t - 10) / 3) + pp->row * 12;
        sx = clampi(sx, 32, GFX_SCREEN_W - 32);             /* Woerter nicht am Rand abschneiden */
        if (pp->kind == PK_WORD) gfx_sprite_part(&numTex, sx - wordW[(int)pp->word] / 2, sy - 2, 0, 30 + pp->word * 10, wordW[(int)pp->word], 10, 9);
        else draw_number(sx, sy, pp->value, pp->kind == PK_DAMAGE ? 0 : pp->kind == PK_HEAL ? 1 : 2);
    }
    if (flashT > 0) light_rect((flashR * flashT) / 6, (flashG * flashT) / 6, (flashB * flashT) / 6);
}

static void center(int stream, const char *s, int cols)
{
    int n = 0, i;
    while (s[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", s);
}

static void spaces(int stream, int n) { while (n-- > 0) FntPrint(stream, " "); }
static void lines(int stream, int n) { while (n-- > 0) FntPrint(stream, "\n"); }

/* Zahl rechtsbuendig in w Stellen */
static void num(int stream, int v, int w)
{
    int d = v >= 100 ? 3 : v >= 10 ? 2 : 1;
    spaces(stream, w - d);
    FntPrint(stream, "%d", v);
}

/* Leiste oben: wer ist wann dran? */
static void draw_order(void)
{
    signed char ord[8];
    int n, i, mark = -1, delay = preview_delay(), actor;
    if (turn < 0 || bstate == B_WIN || bstate == B_LOSE || bstate == B_INTRO) return;
    if (bstate == B_WAIT && (waitNext == B_WIN || waitNext == B_LOSE)) return;
    /* wer gerade handelt, hat noch keine neue Wartezeit: sie haengt vom gewaehlten Befehl ab */
    actor = (bstate == B_TURN || bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET || bstate == B_ACT) && alive(turn) ? turn : -1;
    n = order_preview(actor, delay, ord, 8);
    for (i = 1; i < n; i++) if (ord[i] == turn) { mark = i; break; }
    for (i = 0; i < n; i++) {
        const Unit *u = &units[(int)ord[i]];
        int x = 10 + i * 24, y = 8, icon = u->side == 0 ? heroDefs[(int)u->kind].icon : monDefs[(int)u->kind].icon;
        gfx_sprite_part(&picTex, x, y, icon * 20, 0, 20, 20, 3);
        if (i == 0) gfx_rect(x - 2, y - 2, 24, 24, 255, 220, 110, 4);
        else if (u->side == 0) gfx_rect(x - 1, y - 1, 22, 22, 70, 100, 190, 4);
        else gfx_rect(x - 1, y - 1, 22, 22, 150, 60, 60, 4);
        if (i == mark && (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET)) gfx_sprite_part(&picTex, x + 6, y + 22, 24, 20, 8, 8, 3);
    }
}

static void print_party_row(int h)
{
    const Unit *u = &units[h];
    spaces(txtDbg, 14);
    FntPrint(txtDbg, "%s  LP ", u->name);
    num(txtDbg, u->hp, 3);
    FntPrint(txtDbg, "  MP ");
    num(txtDbg, u->mp, 2);
    FntPrint(txtDbg, "\n\n");
}

static void draw_party(void)
{
    int h, y;
    lines(txtDbg, 20);
    for (h = 0; h < HEROES; h++) {
        const Unit *u = &units[h];
        y = 16 + (20 + h * 2) * 8;
        print_party_row(h);
        hud_bar(176, y + 9, 40, 3, u->hp, u->mhp, u->hp * 4 < u->mhp ? 250 : 110, u->hp * 4 < u->mhp ? 90 : 220, 90, 5);
        hud_bar(240, y + 9, 24, 3, u->mp, u->mmp, 90, 150, 255, 5);
        if (u->sleep) gfx_sprite_part(&picTex, 162, y, 8, 20, 8, 8, 5);
        else if (u->poison) gfx_sprite_part(&picTex, 162, y, 0, 20, 8, 8, 5);
        else if (u->shield) gfx_sprite_part(&picTex, 162, y, 16, 20, 8, 8, 5);
        if (h == turn && (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET)) gfx_rect_alpha(126, y - 3, 188, 14, 70, 80, 130, 7);
    }
    hud_panel(124, 168, 192, 64, 8);
}

static void draw_battle_hud(void)
{
    int i;
    draw_order();
    if (bstate == B_INTRO) {
        const Stage *s = &stages[stageNo];
        center(txtTop, s->name, 36);
        hud_panel(88, 42, 144, 14, 6);
        draw_party();
        return;
    }
    if (bstate == B_WIN && bt > F(60)) {
        /* oben die Tafel, darunter jubelt die Gruppe */
        FntPrint(txtDbg, "  S I E G !        ERFAHRUNG +%d\n\n", xpGain);
        for (i = 0; i < HEROES; i++) {
            FntPrint(txtDbg, "  %s  STUFE ", heroDefs[i].name);
            if (save.hero[i].level > lvBefore[i]) FntPrint(txtDbg, "%d>%d", lvBefore[i], save.hero[i].level);
            else FntPrint(txtDbg, "%d", save.hero[i].level);
            if (learned[i] >= 0) FntPrint(txtDbg, "  NEU: %s", skills[learned[i]].name);
            FntPrint(txtDbg, "\n\n");
        }
        {
            const Stage *s = &stages[stageNo];
            int any = 0;
            FntPrint(txtDbg, "  GEFUNDEN:");
            for (i = 0; i < ITEMS; i++) if (s->reward[i]) {
                FntPrint(txtDbg, " %s", skills[(int)itemSkill[i]].name);
                if (s->reward[i] > 1) FntPrint(txtDbg, " x%d", s->reward[i]);
                any = 1;
            }
            if (!any) FntPrint(txtDbg, " -");
            FntPrint(txtDbg, "\n");
        }
        hud_panel(8, 8, 304, 80, 6);
        lines(txtDbg, 16);
        center(txtDbg, stageNo + 1 >= STAGES ? "X WEITER" : "X ZUM LAGER", 36);
        hud_panel(96, 210, 128, 20, 6);
        return;
    }
    if (bstate == B_LOSE && bt > F(60)) {
        lines(txtDbg, 9);
        center(txtDbg, "DIE GRUPPE IST GEFALLEN", 36);
        FntPrint(txtDbg, "\n\n");
        center(txtDbg, "X NOCHMAL     KREIS TITEL", 36);
        hud_panel(40, 80, 240, 44, 6);
        return;
    }
    /* oben: Name der Aktion, Beschreibung oder das Ziel */
    if (bstate == B_LIST) {
        int sk = listMode == 0 ? listItem[listCursor] : itemSkill[listItem[listCursor]];
        FntPrint(txtTop, "%s", skills[sk].desc);
        hud_panel(8, 42, 304, 14, 6);
    } else if (bstate == B_TARGET) {
        if (group_target(tgtSkill)) FntPrint(txtTop, skills[tgtSkill].target == TG_ENEMIES ? "ALLE GEGNER" : "DIE GANZE GRUPPE");
        else {
            const Unit *u = &units[tgtList[tgtCursor]];
            FntPrint(txtTop, "%s  LP %d/%d", u->name, u->hp, u->mhp);
        }
        hud_panel(8, 42, 304, 14, 6);
    } else if (msgT > 0 && msgUnit >= 0) {
        if (msgSkill < 0) FntPrint(txtTop, "DIE MONDKLINGE GLUEHT AUF!");
        else FntPrint(txtTop, "%s: %s", units[msgUnit].name, skills[msgSkill].name);
        hud_panel(8, 42, 304, 14, 6);
    }
    /* Befehle */
    if (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET) {
        static const char *cmd[4] = { "ANGRIFF", "", "GEGENSTAND", "ABWEHR" };
        const HeroDef *d = &heroDefs[(int)units[turn].kind];
        for (i = 0; i < 4; i++)
            FntPrint(txtCmd, "%s%s%s", i == cmdCursor ? "> " : "  ", i == 1 ? d->menu : cmd[i], i < 3 ? "\n\n" : "\n");
        hud_panel(6, 168, 116, 64, 8);
    }
    if (bstate == B_LIST || (bstate == B_TARGET && tgtSkill != SK_ATTACK)) {
        const Unit *u = &units[turn];
        for (i = 0; i < listCount; i++) {
            int sk = listMode == 0 ? listItem[i] : itemSkill[listItem[i]], n = 0;
            const char *name = skills[sk].name;
            while (name[n]) n++;
            FntPrint(txtList, "%s%s", i == listCursor ? "> " : "  ", name);
            spaces(txtList, 13 - n);
            if (listMode == 0) { num(txtList, skills[sk].mp, 2); FntPrint(txtList, u->mp >= skills[sk].mp ? " MP" : " --"); }
            else { FntPrint(txtList, "x"); num(txtList, save.items[listItem[i]], 1); }
            FntPrint(txtList, i + 1 < listCount ? "\n\n" : "\n");
        }
        hud_panel(120, 94, 196, 8 + listCount * 16, 8);
    }
    draw_party();
}

static void draw_screens(void)
{
    int h;
    if (state == S_TITLE || state == S_HELP || state == S_STORY) {
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 14, 2);
        if (state == S_TITLE) {
            lines(txtDbg, 5);
            center(txtDbg, "EIN RUNDENKAMPF IM MONDLICHT", 36);
            menu_draw(&titleMenu);
            hud_panel(56, 128, 240, 84, 6);
            lines(txtDbg, 19);
            if (hasSave && cardCleared) center(txtDbg, "DIE MONDKLINGE IST ZURUECK", 36);
            else if (hasSave) FntPrint(txtDbg, "       SPIELSTAND: ETAPPE %d VON %d\n", cardStage + 1, STAGES);
            else center(txtDbg, "KEIN SPIELSTAND AUF DER KARTE", 36);
            return;
        }
        lines(txtDbg, 7);
        if (state == S_STORY) {
            FntPrint(txtDbg, "  DER SCHATTENRITTER HAT DIE\n\n"
                             "  MONDKLINGE GERAUBT. OHNE SIE\n\n"
                             "  BLEIBT DIE NACHT OHNE LICHT.\n\n"
                             "  RUNA, ELIO UND ILVA FOLGEN\n\n"
                             "  SEINER SPUR, SECHS KAEMPFE WEIT.\n\n\n"
                             "              X LOS\n");
        } else if (helpPage == 0) {
            FntPrint(txtDbg, "  WER WANN DRAN IST, ZEIGT OBEN\n\n"
                             "  DIE LEISTE. SCHNELLE ZIEHEN OFT.\n\n"
                             "  DER PFEIL ZEIGT, WANN DER HELD\n\n"
                             "  NACH DIESEM BEFEHL WIEDER DRAN\n\n"
                             "  IST. ABWEHR: HALBER SCHADEN\n\n"
                             "  UND SCHNELL WIEDER AM ZUG.\n");
        } else if (helpPage == 1) {
            FntPrint(txtDbg, "  FEUER, FROST UND BLITZ: VIELE\n\n"
                             "  GEGNER HABEN EINE SCHWAECHE,\n\n"
                             "  DIE DOPPELT TRIFFT. IRRLICHTER\n\n"
                             "  SPUEREN HIEBE NUR HALB.\n\n"
                             "  SCHILDSCHLAG WIRFT DEN GEGNER\n\n"
                             "  IN DER LEISTE NACH HINTEN.\n");
        } else {
            FntPrint(txtDbg, "  NACH JEDEM SIEG GIBT ES\n\n"
                             "  ERFAHRUNG, NEUE STUFEN UND\n\n"
                             "  NEUE TECHNIKEN UND ZAUBER.\n\n"
                             "  IM LAGER ERHOLT SICH DIE\n\n"
                             "  GRUPPE, DORT SPEICHERST DU.\n\n"
                             "  L1/R1 DREHEN DIE KAMERA.\n");
        }
        if (state == S_HELP) FntPrint(txtDbg, "\n            SEITE %d/3 - X\n", helpPage + 1);
        hud_panel(16, 66, 288, 140, 6);
        return;
    }
    if (state == S_CAMP || state == S_PARTY) {
        const Stage *s = &stages[save.stage];
        if (state == S_PARTY) {
            lines(txtDbg, 1);
            for (h = 0; h < HEROES; h++) {
                Unit tmp;
                const HeroSave *hs = &save.hero[h];
                hero_stats(&tmp, h, hs->level);
                FntPrint(txtDbg, "  %s (%s)  STUFE %d\n\n", heroDefs[h].name, heroDefs[h].job, hs->level);
                FntPrint(txtDbg, "  LP %d  MP %d  EP %d/%d\n\n", tmp.mhp, tmp.mmp, hs->xp, hs->level < MAX_LEVEL ? xpNext[hs->level - 1] : hs->xp);
                FntPrint(txtDbg, "  ANG %d VER %d MAG %d TEM %d\n\n\n", tmp.atk, tmp.def, tmp.mag, tmp.spd);
            }
            FntPrint(txtDbg, "  TRANK %d  AETHER %d  KRAUT %d\n\n", save.items[0], save.items[1], save.items[2]);
            FntPrint(txtDbg, "            KREIS ZURUECK\n");
            hud_panel(8, 12, 304, 216, 6);
            return;
        }
        center(txtDbg, s->camp, 36);
        FntPrint(txtDbg, "\n");
        spaces(txtDbg, 11);
        FntPrint(txtDbg, "ETAPPE %d VON %d\n\n", save.stage + 1, STAGES);
        center(txtDbg, s->text[0], 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, s->text[1], 36);
        hud_panel(16, 8, 288, 72, 6);
        menu_draw(&campMenu);
        hud_panel(56, 128, 240, 84, 6);
        if (cardMsgT > 0) {
            lines(txtDbg, 18);
            center(txtDbg, cardMsg == CARD_OK ? "AUF MEMORY CARD GESPEICHERT" : card_message(cardMsg), 36);
        }
        return;
    }
    if (state == S_END) {
        center(txtDbg, "DIE MONDKLINGE IST ZURUECK", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "DER SCHATTENRITTER IST BESIEGT,", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "UND DER MOND SCHEINT WIEDER", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "UEBER DEM TEMPEL.", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "DANKE FUERS SPIELEN!", 36);
        hud_panel(8, 8, 304, 80, 6);
        if (stateT > 120) {
            lines(txtDbg, 16);
            center(txtDbg, "X TITEL", 36);
            hud_panel(112, 210, 96, 20, 6);
        }
        return;
    }
    if (state == S_PAUSE) {
        menu_draw(&pauseMenu);
        hud_panel(56, 128, 240, 84, 6);
        return;
    }
    draw_battle_hud();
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
    gfx_load_tim(ASSET_FX, &fxTex);
    gfx_load_tim(ASSET_ZAHLEN, &numTex);
    gfx_load_tim(ASSET_BILDER, &picTex);
    mesh_load(&meshes[M_RUNA], ASSET_RUNA);
    mesh_load(&meshes[M_ELIO], ASSET_ELIO);
    mesh_load(&meshes[M_ILVA], ASSET_ILVA);
    mesh_load(&meshes[M_RITTER], ASSET_RITTER);
    mesh_load(&meshes[M_WAECHTER], ASSET_WAECHTER);
    mesh_load(&meshes[M_MOOSLING], ASSET_MOOSLING);
    mesh_load(&meshes[M_KAEFER], ASSET_KAEFER);
    mesh_load(&meshes[M_IRRLICHT], ASSET_IRRLICHT);
    mesh_load(&meshes[M_WOLF], ASSET_WOLF);
    mesh_load(&meshes[M_TANNE], ASSET_TANNE);
    mesh_load(&meshes[M_SCHNEETANNE], ASSET_SCHNEETANNE);
    mesh_load(&meshes[M_LAUBBAUM], ASSET_LAUBBAUM);
    mesh_load(&meshes[M_FELS], ASSET_FELS);
    mesh_load(&meshes[M_TOTBAUM], ASSET_TOTBAUM);
    mesh_load(&meshes[M_BUSCH], ASSET_BUSCH);
    mesh_load(&meshes[M_SAEULE], ASSET_SAEULE);
    mesh_load(&meshes[M_KRISTALL], ASSET_KRISTALL);
    mesh_load(&meshes[M_LAGERFEUER], ASSET_LAGERFEUER);
    mesh_load(&meshes[M_ZEIGER], ASSET_ZEIGER);
    load_sound(ASSET_HIEB, &sndHieb);
    load_sound(ASSET_SCHLAG, &sndSchlag);
    load_sound(ASSET_BISS, &sndBiss);
    load_sound(ASSET_STAMPF, &sndStampf);
    load_sound(ASSET_FEUER, &sndFeuer);
    load_sound(ASSET_FROST, &sndFrost);
    load_sound(ASSET_BLITZ, &sndBlitz);
    load_sound(ASSET_ZAUBER, &sndZauber);
    load_sound(ASSET_HEILUNG, &sndHeilung);
    load_sound(ASSET_SCHUTZ, &sndSchutz);
    load_sound(ASSET_GIFT, &sndGift);
    load_sound(ASSET_SCHLAF, &sndSchlaf);
    load_sound(ASSET_TRANK, &sndTrank);
    load_sound(ASSET_TOD, &sndTod);
    load_sound(ASSET_KO, &sndKo);
    load_sound(ASSET_SIEG, &sndSieg);
    load_sound(ASSET_STUFE, &sndStufe);
    load_sound(ASSET_NIEDERLAGE, &sndNiederlage);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);

    r3d_set_draw_distance(4400);
    txtDbg  = gfx_text_debug();
    /* drei Menues am gleichen Platz mit gleich vielen Eintraegen: ein gemeinsamer Text-Stream, */
    /* gleich breit (224 reicht fuer "TEMPO < SCHNELL >"), sonst waechst ein Menue und braucht
       einen eigenen Stream: das Zeichenbudget von 1024 reicht dann nicht fuer alle */
    menu_init(&titleMenu, "REISE", titleItems, 4, 64, 136, 224);
    menu_init(&campMenu, "LAGER", campItems, 4, 64, 136, 224);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 4, 64, 136, 224);
    txtCmd  = gfx_text_open(16, 174, 104, 56);
    txtList = gfx_text_open(128, 100, 176, 56);
    txtTop  = gfx_text_open(16, 46, 288, 8);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1) {
        hasSave = 1;
        cardStage = save.stage;
        cardCleared = save.cleared;
        tempo = save.tempo;
    } else {
        new_game();
    }
    for (i = 0; i < MAX_POPS; i++) pops[i].t = 99;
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
        draw_screens();
        gfx_frame_end();
    }
    return 0;
}
