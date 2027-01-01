/*
 * BRUECKENSCHLAG - Rollenspiel in 3D - Vorlage der PS1 IDE
 *
 * Greta ist Zimmerin auf der Walz. Sie kommt nach Lindenau, kurz nachdem das Hochwasser die
 * Bruecke ueber die Lind fortgerissen hat. Lindenau und Birkenfeld am anderen Ufer geben
 * einander die Schuld, und im Moor staut der Moorwicht den Bach. Mit der Kraeuterfrau Alwine
 * und dem Jungen Fips baut Greta erst einen Steg und dann, mit beiden Doerfern, die neue Bruecke.
 *
 * Steuerung:  Steuerkreuz = gehen (Quadrat halten = laufen), X = sprechen, untersuchen,
 *             bestaetigen, Kreis = zurueck, L1/R1 = Kamera drehen, START = Menue
 *
 * Was hier gezeigt wird:
 *   - Die Welt steht als Text in tools/gen-assets/quest-world.js: Karten aus Zeichen, Figuren,
 *     Gegenstaende, Laeden, Auftraege und Dialoge in einer kleinen Skriptsprache. Der Generator
 *     prueft alles und schreibt src/world.h (Tabellen und Befehlsfolgen), main.c fuehrt sie aus
 *   - Karten in 3D, schraeg von oben: Boden in Kacheln aus einem Texturatlas mit eingebackenem
 *     Sonnenlicht und Schatten, Wald als dichtes Laubdach, Fachwerkhaeuser mit Satteldach (aus
 *     jedem Rechteck aus H entsteht ein Haus), Wasser mit schimmernden Farben. Verdeckt ein Haus
 *     die Heldin, wird es durchsichtig. L1/R1 drehen die Kamera um 90 Grad
 *   - Figuren mit Bones (skel.h) laufen, reden und arbeiten; die Gruppe folgt der Heldin auf
 *     ihrem Weg (eine Spur aus Positionen). Leute im Dorf gehen umher, Huehner picken
 *   - Dialoge mit Bildern der Sprecher, Schreibmaschinen-Text in einer eigenen Schrift mit
 *     Umlauten (font.png, Breiten aus world.h), Antworten zur Auswahl, Bedingungen und Merker
 *   - Auftraege im Wanderbuch, Gegenstaende, Ausruestung (Waffe, Kleidung, Talisman), Laeden,
 *     Gasthaeuser, Truhen, Bildstoecke zum Speichern, Spielstand auf der Memory Card
 *   - Gegner laufen sichtbar ueber die Karte und jagen die Gruppe; wer sie beruehrt, kaempft.
 *     Die Kaempfe sind rundenbasiert wie in der Vorlage MONDKLINGE: Zugreihenfolge nach Tempo,
 *     Techniken, Kraeuter und Kniffe, Feuer und Kraut mit Schwaechen, Gift, Schlaf, Mut und
 *     Wurzeln, Stehlen, Fliehen, Endgegner mit zweiter Phase, Erfahrung, Stufen und Taler
 *
 * Einheiten: 100 = 1 Meter, ein Feld der Karte ist 128 gross. y zeigt nach UNTEN (oben ist
 * negativ). Winkel: 4096 = 360 Grad, 0 = Blick nach +z (Norden), 1024 = nach +x (Osten).
 * Texte: Umlaute stehen in C-Zeichenketten als DIN 66003 ({ = ae, | = oe, } = ue, [ = Ae,
 * \\ = Oe, ] = Ue, ~ = ss), die Schrift zeigt sie richtig an.
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"

/* Laeuft die Spiellogik zweimal in einem Bild (das Bild hat zwei VBlanks gebraucht), zaehlt ein
   Tastendruck nur im ersten Schritt: padMute blendet ihn im zweiten aus */
static int padMute;
static int q_pressed(int port, u_short mask) { return !padMute && pad_pressed(port, mask); }
static int q_repeat(int port, u_short mask) { return !padMute && pad_repeat(port, mask); }
#define pad_pressed q_pressed
#define pad_repeat  q_repeat

#define iabs(a) ((a) < 0 ? -(a) : (a))
#define F(n)    ((n) * 3)                   /* n Bilder in Kampfzeit (Drittel) */
#define DEG(d)  (((d) * 91) >> 3)           /* Grad -> Winkel (4096 = 360 Grad) */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned long rndState = 20270101;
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

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

/* Winkel a in Schritten von hoechstens step nach b drehen */
static int turn_to(int a, int b, int step)
{
    int d = r3d_angle_diff(b, a);
    if (d > step) d = step;
    if (d < -step) d = -step;
    return (a + d) & 4095;
}

static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* kleine Textbausteine ohne sprintf: an b anhaengen, n = Groesse von b */
static void str_cat(char *b, int n, const char *s)
{
    int i = str_len(b);
    while (*s && i < n - 1) b[i++] = *s++;
    b[i] = 0;
}
static void str_num(char *b, int n, long v)
{
    char d[12];
    int k = 0;
    if (v < 0) { str_cat(b, n, "-"); v = -v; }
    do { d[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 11);
    while (k > 0) { char c[2]; c[0] = d[--k]; c[1] = 0; str_cat(b, n, c); }
}

/* ================================================================== Regeln */

enum { E_NONE, E_FIRE, E_PLANT };
#define EB(e) (1 << (e))

/* Ziel aus Sicht des Handelnden: ENEMY = einer von der anderen Seite, ALLY = einer der eigenen */
enum { TG_ENEMY, TG_ENEMIES, TG_ALLY, TG_ALLIES, TG_DEAD, TG_SELF };
enum { AK_PHYS, AK_SHOT, AK_MAGIC, AK_HEAL, AK_REVIVE, AK_MP, AK_GUARD, AK_SLEEP, AK_POISON,
       AK_DRAIN, AK_ROOTS, AK_COURAGE, AK_STEAL, AK_SHIELD, AK_FLEE };
enum { FX_SLASH, FX_SHOT, FX_FIRE, FX_PLANT, FX_HEAL, FX_LIFE, FX_POTION, FX_TEA, FX_POISON,
       FX_SLEEP, FX_ROOTS, FX_COURAGE, FX_MUD, FX_SHIELD, FX_STEAL, FX_STOMP };

typedef struct {
    const char *name;
    char        kind, target, elem, fx;
    short       power;          /* Hiebe/Schuesse: Prozent des Angriffs; Kraeuter: Grundwert   */
    char        mp, level;      /* Kosten (KP), ab welcher Stufe                               */
    short       delay;          /* Wartezeit danach in Prozent eines normalen Zuges            */
    signed char flag;           /* braucht diesen Merker (-1 = keinen)                         */
    char        extra;          /* Nebenwirkung: Gift, Verteidigung halbieren, Wurzeln ...     */
    const char *desc;
} Skill;

enum { X_NONE, X_POISON, X_BREAK, X_DELAY, X_TWICE, X_CURE };

enum {
    SK_ATTACK, SK_SHOT, SK_GUARD, SK_FLEE,
    SK_KRAFTSCHLAG, SK_KEIL, SK_RUNDUM, SK_RICHTSPRUCH,
    SK_KAMILLE, SK_NESSEL, SK_WURZEL, SK_LINDE, SK_HOLUNDER, SK_MONDTAU,
    SK_STIBITZEN, SK_GLUTKIESEL, SK_DOPPEL, SK_PFIFF,
    SK_TRANK, SK_TEE, SK_WEGERICH, SK_RIECHSALZ, SK_BROTZEIT, SK_GLUTSTEIN,
    SK_RAMMEN, SK_HAUER, SK_STURZFLUG, SK_BOHREN, SK_HARZ, SK_PANZER, SK_IRRLICHT, SK_LOCKEN,
    SK_SPEICHEL, SK_ZUNGE, SK_SCHLAMM, SK_KLAMMERN, SK_TORFFAUST, SK_MOORFLUT, SK_MOORSOG,
    SK_COUNT
};

/* ---------------------------------------------------------------- Figuren mit Bones */

#define NB 11
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R };

#if ASSET_GRETA_BONES != NB || ASSET_FIPS_BONES != NB || ASSET_MOORWICHT_BONES != NB || ASSET_ANSELM_BONES != NB || ASSET_GRETA_BONE_SHIN_R != 10
#error "Die Figuren brauchen die 11 Bones hips, torso, head, uarm_l ... shin_r in dieser Reihenfolge"
#endif

/* Koerperbau: die Gelenke haengen nur davon ab (Modelleinheiten, y nach unten).
   tools/gen-assets/models.js gibt sie beim Erzeugen der Modelle mit aus. FB_TIER: feste Meshes */
enum { FB_MANN, FB_FRAU, FB_KIND, FB_DICK, FB_WICHT, FB_TIER };

static const SkelBone bodyBones[5][NB] = {
    { { -1, {0, -86, 0} }, { B_HIPS, {0, -96, 0} }, { B_TORSO, {0, -142, 0} },
      { B_TORSO, {-21, -134, 0} }, { B_UARM_L, {-21, -108, 0} }, { B_TORSO, {21, -134, 0} }, { B_UARM_R, {21, -108, 0} },
      { B_HIPS, {-10, -86, 0} }, { B_THIGH_L, {-10, -46, 0} }, { B_HIPS, {10, -86, 0} }, { B_THIGH_R, {10, -46, 0} } },
    { { -1, {0, -82, 0} }, { B_HIPS, {0, -91, 0} }, { B_TORSO, {0, -135, 0} },
      { B_TORSO, {-20, -127, 0} }, { B_UARM_L, {-20, -103, 0} }, { B_TORSO, {20, -127, 0} }, { B_UARM_R, {20, -103, 0} },
      { B_HIPS, {-9, -82, 0} }, { B_THIGH_L, {-9, -44, 0} }, { B_HIPS, {9, -82, 0} }, { B_THIGH_R, {9, -44, 0} } },
    { { -1, {0, -62, 0} }, { B_HIPS, {0, -69, 0} }, { B_TORSO, {0, -102, 0} },
      { B_TORSO, {-15, -96, 0} }, { B_UARM_L, {-15, -78, 0} }, { B_TORSO, {15, -96, 0} }, { B_UARM_R, {15, -78, 0} },
      { B_HIPS, {-7, -62, 0} }, { B_THIGH_L, {-7, -33, 0} }, { B_HIPS, {7, -62, 0} }, { B_THIGH_R, {7, -33, 0} } },
    { { -1, {0, -86, 0} }, { B_HIPS, {0, -96, 0} }, { B_TORSO, {0, -142, 0} },
      { B_TORSO, {-25, -134, 0} }, { B_UARM_L, {-25, -108, 0} }, { B_TORSO, {25, -134, 0} }, { B_UARM_R, {25, -108, 0} },
      { B_HIPS, {-10, -86, 0} }, { B_THIGH_L, {-10, -46, 0} }, { B_HIPS, {10, -86, 0} }, { B_THIGH_R, {10, -46, 0} } },
    { { -1, {0, -101, 0} }, { B_HIPS, {0, -112, 0} }, { B_TORSO, {0, -170, 0} },
      { B_TORSO, {-30, -161, 0} }, { B_UARM_L, {-30, -128, 0} }, { B_TORSO, {30, -161, 0} }, { B_UARM_R, {30, -128, 0} },
      { B_HIPS, {-12, -101, 0} }, { B_THIGH_L, {-12, -54, 0} }, { B_HIPS, {12, -101, 0} }, { B_THIGH_R, {12, -54, 0} } },
};
/* Fussspitze und Ferse (z) fuer den Bodenkontakt, Kopfhoehe (fuer Sprechblasen und Zeiger) */
static const short bodyToe[5] = { 14, 13, 10, 14, 18 };
static const short bodyHeel[5] = { -6, -6, -5, -6, -8 };
static const short bodyHead[5] = { 172, 164, 124, 172, 214 };

/* Posen in Grad, je Bone {x, y, z} (wie in MONDKLINGE):
 *   x: Arme und Beine (haengen nach unten) schwingen bei x > 0 nach vorn, das Schienbein
 *      knickt bei x < 0 nach hinten; Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: Drehung um die Hochachse.  z: linker Arm/linkes Bein z > 0 nach aussen, rechts z < 0.
 * Werkzeuge (Hammer, Stab, Schleuder) zeigen in der Ruhepose nach vorn: mit dem Unterarm um
 * 50 Grad gehoben zeigen sie schraeg nach oben. */
enum { P_STAND, P_WALK1, P_WALK2, P_RUN1, P_RUN2, P_WORK1, P_WORK2, P_TALK,
       P_IDLE, P_WIND, P_SWING, P_CAST, P_THRUST, P_HURT, P_GUARD, P_KO, P_WIN, P_ITEM, P_WEAK, P_AIM, NPOSE };

static const short poses[NPOSE][NB][3] = {
    /*            Huefte       Rumpf         Kopf          Oberarm L     Unterarm L  Oberarm R      Unterarm R  Oberschenkel L Schienbein L Oberschenkel R Schienbein R */
    /* STAND */  {{0, 0, 0},  {-2, 0, 0},   {2, 0, 0},    {4, 0, 8},    {12, 0, 0}, {6, 0, -8},    {50, 0, 0}, {2, 0, 2},    {-2, 0, 0},  {-2, 0, -2},   {-2, 0, 0}},
    /* WALK1 */  {{0, 0, 0},  {-5, 0, 0},   {4, 0, 0},    {-20, 0, 8},  {20, 0, 0}, {22, 0, -8},   {55, 0, 0}, {24, 0, 0},   {-10, 0, 0}, {-18, 0, 0},   {-34, 0, 0}},
    /* WALK2 */  {{0, 0, 0},  {-5, 0, 0},   {4, 0, 0},    {22, 0, 8},   {20, 0, 0}, {-14, 0, -8},  {55, 0, 0}, {-18, 0, 0},  {-34, 0, 0}, {24, 0, 0},    {-10, 0, 0}},
    /* RUN1 */   {{0, 0, 0},  {-15, 0, 0},  {10, 0, 0},   {-30, 0, 8},  {50, 0, 0}, {35, 0, -8},   {60, 0, 0}, {40, 0, 0},   {-30, 0, 0}, {-30, 0, 0},   {-60, 0, 0}},
    /* RUN2 */   {{0, 0, 0},  {-15, 0, 0},  {10, 0, 0},   {35, 0, 8},   {50, 0, 0}, {-30, 0, -8},  {60, 0, 0}, {-30, 0, 0},  {-60, 0, 0}, {40, 0, 0},    {-30, 0, 0}},
    /* WORK1 */  {{0, 0, 0},  {-10, 0, 0},  {-6, 0, 0},   {30, 0, 10},  {60, 0, 0}, {140, 0, -8},  {40, 0, 0}, {6, 0, 4},    {-6, 0, 0},  {-4, 0, -4},   {-6, 0, 0}},
    /* WORK2 */  {{0, 0, 0},  {-22, 0, 0},  {-12, 0, 0},  {30, 0, 10},  {60, 0, 0}, {60, 0, -8},   {20, 0, 0}, {8, 0, 4},    {-8, 0, 0},  {-4, 0, -4},   {-8, 0, 0}},
    /* TALK */   {{0, 0, 0},  {0, 6, 0},    {-4, -6, 0},  {20, 0, 14},  {60, 0, 0}, {6, 0, -8},    {50, 0, 0}, {2, 0, 2},    {-2, 0, 0},  {-2, 0, -2},   {-2, 0, 0}},
    /* IDLE */   {{0, 0, 0},  {-5, 8, 0},   {4, -8, 0},   {25, 0, 12},  {60, 0, 0}, {12, 0, -10},  {60, 0, 0}, {15, 0, 5},   {-12, 0, 0}, {-10, 0, -5},  {-12, 0, 0}},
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
    /* AIM */    {{0, 0, 0},  {-6, -20, 0}, {0, 20, 0},   {80, 0, -30}, {10, 0, 0}, {80, 0, 20},   {10, 0, 0}, {20, 0, 6},   {-16, 0, 0}, {-10, 0, -6},  {-10, 0, 0}},
};

/* ---------------------------------------------------------------- Helden und Monster */

#define HEROES 3
#define MAX_LEVEL 20

typedef struct {
    const char *name, *job, *menu;
    short       hp, mp;
    char        atk, def, mag, spd;             /* auf Stufe 1                              */
    char        ghp, gmp, gatk, gdef, gmag;     /* dazu je Stufe (Tempo: +1 je 3 Stufen)    */
    signed char skills[6];
    char        body, attack;                   /* Koerperbau, Grundangriff (Hieb/Schuss)   */
    char        weapon, clothes;                /* Ausruestung am Anfang (IT_...)           */
} HeroDef;

typedef struct {
    const char *name;
    short       hp;
    char        atk, def, mag, spd;
    char        weak, resist;       /* Element-Bits EB(E_FIRE) ...                           */
    char        fly, boss;          /* fly: Hiebe treffen nur halb (Schuesse voll)            */
    short       xp, gold;
    signed char skill1, chance1, skill2, chance2;   /* Spezialangriffe, % je Zug             */
    signed char drop, dropPct, steal;               /* Beute (IT_...) und was Fips stibitzt  */
    short       head, reach, radius;                /* Hoehe, Nahkampf-Abstand, Schatten     */
    char        icon, scale;                        /* Bild in der Zugleiste, Groesse in %/4 */
} MonDef;

enum { MK_FRISCHLING, MK_KRAEHE, MK_BORKENKAEFER, MK_KEILER, MK_BORKENFUERST, MK_IRRWISCH,
       MK_MOORKROETE, MK_SCHLAMMLING, MK_MOORWICHT, MK_COUNT };

/* Erfahrung, ab der die naechste Stufe erreicht ist */
static short xp_next(int level) { return (short)(12 * level + 4 * level * level); }

/* ================================================================== Die Welt (world.h) */

/* Modelle, in der Reihenfolge der Tabelle meshData (main) */
enum {
    M_GRETA, M_ALWINE, M_FIPS, M_ANSELM, M_ROSA, M_KORBINIAN, M_HANNE, M_LENE, M_VEIT, M_WENDELIN,
    M_JAKOB, M_MARTHE, M_DORLE, M_OTTOKAR, M_KNECHT, M_MAGD, M_BUB, M_MOORWICHT,
    M_STROLCH, M_MINKA, M_HUHN, M_HENNE,
    M_FRISCHLING, M_KEILER, M_KRAEHE, M_BORKENKAEFER, M_BORKENFUERST, M_IRRWISCH, M_MOORKROETE, M_SCHLAMMLING,
    M_WALDBAUM, M_OBSTBAUM, M_WALDTANNE, M_WEISSBIRKE, M_LINDE, M_HASEL, M_FINDLING, M_SCHILF, M_BAUMSTUMPF,
    M_BIERFASS, M_KISTENSTAPEL, M_DORFLATERNE, M_ZIEHBRUNNEN, M_DORFBANK, M_MOORBAUM,
    M_ALTEICHE, M_MEILER, M_WEGWEISER, M_BILDSTOCK, M_MUEHLRAD, M_HOLZSTOSS, M_PFEILERSTUMPF, M_STEGPFOSTEN,
    M_GELAENDER, M_SCHATZKISTE, M_KISTENDECKEL, M_DAMM,
    M_TRESEN, M_WIRTSTISCH, M_HOCKER, M_REGAL, M_KAMIN, M_AMBOSS, M_ESSE, M_KRAMBUDE, M_HEUWAGEN, M_KAHN,
    M_COUNT
};

enum { ST_DORF, ST_WALD, ST_MOOR, ST_INNEN };                  /* Aussehen einer Karte      */
enum { AR_WALD, AR_EICHE, AR_MOOR, AR_DAMM, AR_COUNT };        /* Kampfplaetze              */
enum { IK_USE, IK_EQUIP, IK_KEY };                             /* Arten von Gegenstaenden   */
enum { EQ_WEAPON, EQ_CLOTHES, EQ_CHARM };
enum { OB_PROP, OB_NPC, OB_CHEST, OB_FOE, OB_WARP, OB_DOOR, OB_STEP, OB_LOOK, OB_CRITTER, OB_ALT, OB_SHRINE };

typedef struct {
    const char *name, *desc;
    short       price;
    char        kind, slot;         /* IK_..., bei Ausruestung der Platz EQ_...           */
    signed char use;                /* Technik beim Benutzen (SK_...) oder -1             */
    signed char atk, def, mag, spd;
    char        who;                /* Bits: wer es tragen kann (1 Greta, 2 Alwine, 4 Fips) */
} ItemDef;
typedef struct { const char *name; char count; char items[8]; } ShopDef;
typedef struct { signed char mons[4]; char arena, boss; } Formation;
typedef struct { const char *name; signed char portrait; } Speaker;
typedef struct { char speaker, model, body, idle; short script; } NpcDef;
typedef struct { const char *name; char steps, first; } QuestDef;
/* ein Ding auf der Karte: cond 0 = immer, f+1 = wenn Merker f, -(f+1) = wenn nicht */
typedef struct { char kind; u_char x, y, dir; short cond, a, b, c; } QObj;
typedef struct {
    const char *name;
    char        w, h, floor, style, music, arena;
    const char *tiles;
    const QObj *objs;
    short       nobjs;
} QMap;

#include "world.h"

#define NOF -1
static const Skill skills[SK_COUNT] = {
    { "Angriff",      AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   100,  0, 1, 100, NOF, X_NONE,   "Mit der Waffe zuschlagen." },
    { "Schuss",       AK_SHOT,    TG_ENEMY,   E_NONE,  FX_SHOT,    100,  0, 1,  90, NOF, X_NONE,   "Ein Kiesel aus der Schleuder. Trifft auch Fliegende." },
    { "Abwehr",       AK_GUARD,   TG_SELF,    E_NONE,  FX_SHIELD,    0,  0, 1,  60, NOF, X_NONE,   "Halber Schaden, bald wieder dran." },
    { "Flucht",       AK_FLEE,    TG_SELF,    E_NONE,  FX_SHIELD,    0,  0, 1, 100, NOF, X_NONE,   "Davonlaufen. Klappt nicht immer." },
    /* Greta: HANDWERK */
    { "Kraftschlag",  AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   175,  4, 1, 120, NOF, X_NONE,   "Ein wuchtiger Hieb mit dem ganzen Gewicht." },
    { "Keil treiben", AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   100,  5, 3, 100, NOF, X_BREAK,  "Spaltet die Deckung: Verteidigung halbiert." },
    { "Rundumschlag", AK_PHYS,    TG_ENEMIES, E_NONE,  FX_SLASH,    75,  8, 5, 110, NOF, X_NONE,   "Ein Hieb im Kreis, trifft alle Gegner." },
    { "Richtspruch",  AK_COURAGE, TG_ALLIES,  E_NONE,  FX_COURAGE,   4, 10, 7, 100, NOF, X_NONE,   "Der Spruch der Zimmerleute: die Gruppe fasst Mut." },
    /* Alwine: KRAEUTER */
    { "Kamille",      AK_HEAL,    TG_ALLY,    E_NONE,  FX_HEAL,     26,  4, 1, 100, NOF, X_CURE,   "Heilt eine Person und zieht Gift heraus." },
    { "Brennnessel",  AK_MAGIC,   TG_ENEMY,   E_PLANT, FX_PLANT,    14,  4, 2, 100, NOF, X_POISON, "Brennende Bl{tter auf einen Gegner, oft mit Gift." },
    { "Wurzelgriff",  AK_ROOTS,   TG_ENEMY,   E_PLANT, FX_ROOTS,     8,  6, 3, 100, NOF, X_DELAY,  "Wurzeln halten einen Gegner fest: er zieht sp{ter." },
    { "Lindenbl}te",  AK_HEAL,    TG_ALLIES,  E_NONE,  FX_HEAL,     16, 10, 5, 110, NOF, X_NONE,   "Heilt die ganze Gruppe." },
    { "Holunder",     AK_REVIVE,  TG_DEAD,    E_NONE,  FX_LIFE,     50, 12, 6, 120, NOF, X_NONE,   "Weckt einen Ohnm{chtigen mit halben LP auf." },
    { "Mondtau",      AK_HEAL,    TG_ALLIES,  E_NONE,  FX_LIFE,     34, 16, 1, 120, F_MONDKRAUT, X_CURE, "Heilt die ganze Gruppe viel und vertreibt Gift." },
    /* Fips: KNIFFE */
    { "Stibitzen",    AK_STEAL,   TG_ENEMY,   E_NONE,  FX_STEAL,     0,  2, 1,  90, NOF, X_NONE,   "Einem Gegner etwas aus der Tasche ziehen." },
    { "Glutkiesel",   AK_MAGIC,   TG_ENEMY,   E_FIRE,  FX_FIRE,     18,  5, 2, 100, NOF, X_NONE,   "Ein gl}hender Kiesel: Feuer auf einen Gegner." },
    { "Doppelschuss", AK_SHOT,    TG_ENEMY,   E_NONE,  FX_SHOT,     75,  5, 3, 110, NOF, X_TWICE,  "Zwei Kiesel kurz hintereinander." },
    { "Pfiff",        AK_ROOTS,   TG_ENEMIES, E_NONE,  FX_SLEEP,     0,  8, 5, 100, NOF, X_DELAY,  "Ein gellender Pfiff: alle Gegner zucken zusammen." },
    /* Gegenstaende */
    { "Heiltrank",    AK_HEAL,    TG_ALLY,    E_NONE,  FX_POTION,   80,  0, 1,  80, NOF, X_NONE,   "" },
    { "Honigtee",     AK_MP,      TG_ALLY,    E_NONE,  FX_TEA,      30,  0, 1,  80, NOF, X_NONE,   "" },
    { "Wegerich",     AK_HEAL,    TG_ALLY,    E_NONE,  FX_POTION,   40,  0, 1,  80, NOF, X_CURE,   "" },
    { "Riechsalz",    AK_REVIVE,  TG_DEAD,    E_NONE,  FX_LIFE,     50,  0, 1,  80, NOF, X_NONE,   "" },
    { "Brotzeit",     AK_HEAL,    TG_ALLIES,  E_NONE,  FX_POTION,   60,  0, 1,  90, NOF, X_NONE,   "" },
    { "Glutstein",    AK_MAGIC,   TG_ENEMY,   E_FIRE,  FX_FIRE,     40,  0, 1,  80, NOF, X_NONE,   "" },
    /* Gegner */
    { "Rammen",       AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   140,  0, 1, 110, NOF, X_NONE,   "" },
    { "Hauer",        AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   180,  0, 1, 120, NOF, X_NONE,   "" },
    { "Sturzflug",    AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   135,  0, 1, 100, NOF, X_NONE,   "" },
    { "Bohren",       AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   130,  0, 1, 110, NOF, X_BREAK,  "" },
    { "Harzflut",     AK_ROOTS,   TG_ENEMIES, E_NONE,  FX_MUD,      14,  0, 1, 120, NOF, X_DELAY,  "" },
    { "Rindenpanzer", AK_SHIELD,  TG_SELF,    E_NONE,  FX_SHIELD,    3,  0, 1,  90, NOF, X_NONE,   "" },
    { "Irrlicht",     AK_MAGIC,   TG_ENEMY,   E_FIRE,  FX_FIRE,     15,  0, 1, 100, NOF, X_NONE,   "" },
    { "Locken",       AK_SLEEP,   TG_ENEMY,   E_NONE,  FX_SLEEP,     2,  0, 1, 100, NOF, X_NONE,   "" },
    { "Speichel",     AK_POISON,  TG_ENEMY,   E_NONE,  FX_POISON,    4,  0, 1, 100, NOF, X_NONE,   "" },
    { "Zunge",        AK_PHYS,    TG_ENEMY,   E_NONE,  FX_SLASH,   150,  0, 1, 100, NOF, X_NONE,   "" },
    { "Schlammwurf",  AK_MAGIC,   TG_ENEMIES, E_NONE,  FX_MUD,      10,  0, 1, 110, NOF, X_NONE,   "" },
    { "Klammern",     AK_PHYS,    TG_ENEMY,   E_NONE,  FX_MUD,     110,  0, 1, 100, NOF, X_DELAY,  "" },
    { "Torffaust",    AK_PHYS,    TG_ENEMY,   E_NONE,  FX_STOMP,   165,  0, 1, 110, NOF, X_NONE,   "" },
    { "Moorflut",     AK_MAGIC,   TG_ENEMIES, E_NONE,  FX_MUD,      20,  0, 1, 120, NOF, X_NONE,   "" },
    { "Moorsog",      AK_DRAIN,   TG_ENEMY,   E_NONE,  FX_MUD,      26,  0, 1, 100, NOF, X_NONE,   "" },
};

static const HeroDef heroDefs[HEROES] = {
    { "Greta",  "Zimmerin",     "Handwerk", 104, 14, 14, 10,  4, 10, 13, 2, 2, 2, 1,
      { SK_KRAFTSCHLAG, SK_KEIL, SK_RUNDUM, SK_RICHTSPRUCH, -1, -1 }, FB_FRAU, SK_ATTACK, IT_HAMMER, IT_KLUFT },
    { "Alwine", "Kr{uterfrau",  "Kr{uter",   80, 26,  9,  8, 12,  9,  9, 4, 1, 1, 2,
      { SK_KAMILLE, SK_NESSEL, SK_WURZEL, SK_LINDE, SK_HOLUNDER, SK_MONDTAU }, FB_FRAU, SK_ATTACK, IT_HASELSTAB, IT_KRAEUTERKLEID },
    { "Fips",   "Lausbub",      "Kniffe",    76, 18, 12,  7,  8, 15, 10, 3, 2, 1, 1,
      { SK_STIBITZEN, SK_GLUTKIESEL, SK_DOPPEL, SK_PFIFF, -1, -1 }, FB_KIND, SK_SHOT, IT_ASTSCHLEUDER, IT_LEDERHOSE },
};

static const MonDef monDefs[MK_COUNT] = {
    { "Frischling",   34, 11,  4,  2,  9, 0,           0,           0, 0,   5,  5, SK_RAMMEN,    30, -1,           0, IT_HEILTRANK, 12, IT_HEILTRANK,  70,  90, 40, 3, 4 },
    { "Kr{he",        26, 10,  3,  4, 14, 0,           0,           1, 0,   5,  4, SK_STURZFLUG, 35, -1,           0, IT_WEGERICH,  15, IT_WEGERICH,  110,  80, 30, 4, 4 },
    { "Borkenk{fer",  52, 14, 12,  3,  6, EB(E_FIRE),  EB(E_PLANT), 0, 0,   8,  8, SK_BOHREN,    30, -1,           0, IT_WEGERICH,  10, IT_HONIGTEE,   70, 110, 44, 5, 4 },
    { "Keiler",       88, 17,  9,  2,  8, 0,           0,           0, 0,  14, 14, SK_RAMMEN,    25, SK_HAUER,    20, IT_HEILTRANK, 25, IT_BROTZEIT,  104, 130, 56, 6, 4 },
    { "Borkenf}rst", 420, 22, 16,  8,  7, EB(E_FIRE),  EB(E_PLANT), 0, 1,  60, 80, SK_HARZ,      25, SK_PANZER,   15, -1,            0, IT_RIECHSALZ, 150, 190, 90, 7, 4 },
    { "Irrwisch",     60,  8,  6, 16, 15, EB(E_PLANT), EB(E_FIRE),  1, 0,  11, 10, SK_IRRLICHT,  45, SK_LOCKEN,   20, IT_HONIGTEE,  15, IT_HONIGTEE,  160,  90, 26, 8, 4 },
    { "Moorkr|te",   110, 18, 10, 10,  7, EB(E_FIRE),  0,           0, 0,  15, 12, SK_SPEICHEL,  30, SK_ZUNGE,    25, IT_WEGERICH,  20, IT_RIECHSALZ,  80, 120, 52, 9, 4 },
    { "Schlammling",  92, 16, 14,  8,  5, EB(E_PLANT), 0,           0, 0,  13, 10, SK_KLAMMERN,  30, SK_SCHLAMM,  20, IT_HEILTRANK, 15, IT_GLUTKIESEL,100, 110, 50, 10, 4 },
    { "Moorwicht",   900, 26, 15, 20, 10, EB(E_FIRE),  EB(E_PLANT), 0, 1,   0,  0, SK_TORFFAUST, 30, SK_MOORFLUT, 25, -1,            0, IT_BROTZEIT,  214, 140, 60, 11, 4 },
};
static const char monMesh[MK_COUNT] = { M_FRISCHLING, M_KRAEHE, M_BORKENKAEFER, M_KEILER, M_BORKENFUERST, M_IRRWISCH,
                                        M_MOORKROETE, M_SCHLAMMLING, M_MOORWICHT };

/* ================================================================== Schrift und Fenster */

/* font.png: Zeichen 32..127 in Zellen 8 x 12, 16 je Zeile, weisse Tinte mit Schatten.
   Jedes Zeichen ist ein SPRT; die Texture Page setzt EIN DR_TPAGE je benutzter Ebene der
   Ordering Table (txt_flush), das spart Platz. In diesen Ebenen liegt deshalb nur Text.
   Ebenen (0 = ganz vorn): 0 Abblenden, Fenster in drei Lagen zu je vier Ebenen (Text, Bilder,
   Rahmen, Hintergrund), 13..15 Anzeigen in der Welt. */
static GfxTexture fontTex, picTex, fxTex, atlasTex, logoTex;
static u_char txtUsed[16];

#define LZ(layer) (1 + (layer) * 4)                 /* Textebene einer Fensterlage */

enum { TC_WHITE, TC_DIM, TC_GOLD, TC_GREEN, TC_RED, TC_BLUE, TC_GREY };
static const u_char tcol[7][3] = { { 128, 128, 128 }, { 96, 96, 100 }, { 128, 110, 58 }, { 80, 124, 72 },
                                   { 128, 70, 60 }, { 88, 106, 128 }, { 64, 64, 70 } };

static int glyph_w(int c) { return c >= 32 && c < 128 ? fontW[c - 32] + 1 : 0; }

static int txt_width(const char *s)
{
    int w = 0, best = 0;
    for (; *s; s++) {
        if (*s == '\n') { if (w > best) best = w; w = 0; continue; }
        w += glyph_w((u_char)*s);
    }
    if (w > best) best = w;
    return best > 0 ? best - 1 : 0;
}

/* Text ab x, y (Zeilen mit \n, 12 Pixel hoch); n = hoechstens so viele Zeichen (-1 = alle) */
static int txt_draw_n(int x, int y, const char *s, int n, int col, int z)
{
    int x0 = x, r = tcol[col][0], g = tcol[col][1], b = tcol[col][2];
    for (; *s && n != 0; s++, n--) {
        int c = (u_char)*s;
        SPRT *p;
        if (c == '\n') { x = x0; y += 12; continue; }
        if (c < 32 || c > 127) continue;
        if (c != ' ' && x > -8 && x < GFX_SCREEN_W && y > -12 && y < GFX_SCREEN_H) {
            p = (SPRT *)gfx_alloc(sizeof(SPRT));
            if (!p) break;
            setSprt(p);
            setXY0(p, x, y);
            setWH(p, 8, 12);
            setUV0(p, fontTex.u + ((c - 32) & 15) * 8, fontTex.v + ((c - 32) >> 4) * 12);
            p->clut = fontTex.clut;
            setRGB0(p, r, g, b);
            addPrim(gfx_ot() + z, p);
        }
        x += glyph_w(c);
    }
    txtUsed[z] = 1;
    return x - x0;
}
static int txt_draw(int x, int y, const char *s, int col, int z) { return txt_draw_n(x, y, s, -1, col, z); }
static void txt_right(int x, int y, const char *s, int col, int z) { txt_draw(x - txt_width(s), y, s, col, z); }
static void txt_center(int cx, int y, const char *s, int col, int z) { txt_draw(cx - txt_width(s) / 2, y, s, col, z); }

static void txt_num(int xr, int y, long v, int col, int z)
{
    char b[12];
    b[0] = 0;
    str_num(b, sizeof b, v);
    txt_right(xr, y, b, col, z);
}

/* nach allem Text: je Ebene die Texture Page der Schrift (wird zuerst gezeichnet) */
static void txt_flush(void)
{
    int z;
    for (z = 0; z < 16; z++) {
        DR_TPAGE *tp;
        if (!txtUsed[z]) continue;
        txtUsed[z] = 0;
        tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
        if (!tp) return;
        setDrawTPage(tp, 0, 1, fontTex.tpage);
        addPrim(gfx_ot() + z, tp);
    }
}

/* Fenster: Verlauf von Nachtblau nach unten dunkler, heller Rahmen */
static void win(int x, int y, int w, int h, int layer)
{
    int z = LZ(layer);
    POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
    if (!p) return;
    setPolyG4(p);
    setXYWH(p, x, y, w, h);
    setRGB0(p, 44, 58, 98); setRGB1(p, 38, 50, 90);
    setRGB2(p, 18, 24, 50); setRGB3(p, 16, 20, 44);
    addPrim(gfx_ot() + z + 3, p);
    hud_line(x, y, x + w - 1, y, 226, 210, 164, z + 2);
    hud_line(x, y + h - 1, x + w - 1, y + h - 1, 150, 136, 100, z + 2);
    hud_line(x, y, x, y + h - 1, 200, 186, 142, z + 2);
    hud_line(x + w - 1, y, x + w - 1, y + h - 1, 150, 136, 100, z + 2);
    hud_line(x + 1, y + 1, x + w - 2, y + 1, 10, 12, 26, z + 2);
}

/* Markierung hinter einer Zeile */
static void win_bar(int x, int y, int w, int layer)
{
    gfx_rect_alpha(x, y - 1, w, 13, 70, 76, 110, LZ(layer) + 2);
}

static void portrait(int p, int x, int y, int layer)
{
    if (p < 0) return;
    gfx_sprite_part(&picTex, x, y, (p & 7) * 32, (p >> 3) * 32, 32, 32, LZ(layer) + 1);
    hud_line(x - 1, y - 1, x + 32, y - 1, 226, 210, 164, LZ(layer) + 1);
    hud_line(x - 1, y + 32, x + 32, y + 32, 150, 136, 100, LZ(layer) + 1);
    hud_line(x - 1, y - 1, x - 1, y + 32, 200, 186, 142, LZ(layer) + 1);
    hud_line(x + 32, y - 1, x + 32, y + 32, 150, 136, 100, LZ(layer) + 1);
}

/* Bilder 20 x 20 in der Zugleiste: 0 Greta, 1 Alwine, 2 Fips, 3.. die Monster */
static void icon20(int i, int x, int y, int z) { gfx_sprite_part(&picTex, x, y, i * 20, 64, 20, 20, z); }

/* kleine Zeichen 8 x 8 */
enum { I8_POISON, I8_SLEEP, I8_COURAGE, I8_ROOTS, I8_MARK, I8_POTION, I8_HERB, I8_WEAPON, I8_CLOTHES,
       I8_CHARM, I8_KEY, I8_COIN };
static void icon8(int i, int x, int y, int z) { gfx_sprite_part(&picTex, x, y, i * 8, 84, 8, 8, z); }

/* Abblenden: 0 = klar, 255 = schwarz (abziehen, ganz vorn) */
static int fadeLevel, fadeGoal, fadeSpeed = 16;

static void draw_fade(void)
{
    TILE *t;
    DR_TPAGE *tp;
    if (fadeLevel <= 0) return;
    t = (TILE *)gfx_alloc(sizeof(TILE));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, fadeLevel, fadeLevel, fadeLevel);
    addPrim(gfx_ot(), t);
    setDrawTPage(tp, 0, 1, getTPage(0, 2, 0, 0));
    addPrim(gfx_ot(), tp);
}

static void fade_update(void)
{
    if (fadeLevel < fadeGoal) { fadeLevel += fadeSpeed; if (fadeLevel > fadeGoal) fadeLevel = fadeGoal; }
    if (fadeLevel > fadeGoal) { fadeLevel -= fadeSpeed; if (fadeLevel < fadeGoal) fadeLevel = fadeGoal; }
}
static int fade_done(void) { return fadeLevel == fadeGoal; }

/* ================================================================== Spielstand */

typedef struct {
    u_char      level, joined;
    short       xp, hp, mp;
    signed char equip[3];           /* IT_... oder -1 (Waffe, Kleidung, Talisman) */
    u_char      pad;
} HeroSave;

#define SAVE_VERSION 1
typedef struct {
    u_char   version, map, px, py, dir;         /* wo die Gruppe steht                     */
    u_char   restMap, restX, restY, restDir;    /* letzte Rast: dort erwacht, wer verliert  */
    u_char   party[HEROES], nparty;             /* Reihenfolge der Gruppe (Greta vorn)      */
    u_char   tempo, pad0, pad1, pad2;
    u_char   flags[32];                         /* Merker aus world.h (F_...) als Bits      */
    u_char   quest[QW_QUESTS];                  /* Schritt je Auftrag (0 = noch nicht)      */
    u_char   inv[QW_ITEMS];                     /* Anzahl je Gegenstand (ohne Angelegtes)   */
    long     gold;
    long     frames;                            /* Spielzeit in Bildern                     */
    HeroSave hero[HEROES];
} SaveData;

static SaveData save;
static int hasSave;
static const CardSave saveFile = { "BESLES-99999BRUECKEN", "BRUECKENSCHLAG", (u_long *)ASSET_ICON };

static int flag_get(int f) { return (save.flags[f >> 3] >> (f & 7)) & 1; }
static void flag_set(int f, int on)
{
    if (on) save.flags[f >> 3] |= (u_char)(1 << (f & 7));
    else save.flags[f >> 3] &= (u_char)~(1 << (f & 7));
}
/* Bedingung eines Dings auf der Karte: 0 = immer, f+1 = Merker f gesetzt, -(f+1) = nicht */
static int cond_ok(int c)
{
    if (!c) return 1;
    if (c > 0) return flag_get(c - 1);
    return !flag_get(-c - 1);
}

static int in_party(int h)
{
    int i;
    for (i = 0; i < save.nparty; i++) if (save.party[i] == h) return 1;
    return 0;
}

static void inv_add(int it, int n)
{
    int v = save.inv[it] + n;
    save.inv[it] = (u_char)clampi(v, 0, 99);
}

/* Werte einer Heldin mit Stufe und Ausruestung */
typedef struct { short mhp, mmp, atk, def, mag, spd; } Stats;

static void hero_base(int h, int level, Stats *s)
{
    const HeroDef *d = &heroDefs[h];
    int l = level - 1;
    s->mhp = (short)(d->hp + d->ghp * l);
    s->mmp = (short)(d->mp + d->gmp * l);
    s->atk = (short)(d->atk + d->gatk * l);
    s->def = (short)(d->def + d->gdef * l);
    s->mag = (short)(d->mag + d->gmag * l);
    s->spd = (short)(d->spd + l / 3);
}

static void hero_stats(int h, Stats *s)
{
    int k;
    hero_base(h, save.hero[h].level, s);
    for (k = 0; k < 3; k++) {
        int it = save.hero[h].equip[k];
        if (it < 0) continue;
        s->atk += items[it].atk; s->def += items[it].def; s->mag += items[it].mag; s->spd += items[it].spd;
    }
    if (s->spd < 1) s->spd = 1;
}

static int hero_knows(int h, int sk)
{
    return skills[sk].level <= save.hero[h].level && (skills[sk].flag < 0 || flag_get(skills[sk].flag));
}

static void party_heal(int full)
{
    int h;
    for (h = 0; h < HEROES; h++) {
        Stats s;
        hero_stats(h, &s);
        if (full || save.hero[h].hp > 0) { save.hero[h].hp = s.mhp; save.hero[h].mp = s.mmp; }
    }
}

static void new_game(void)
{
    int h;
    for (h = 0; h < (int)sizeof save; h++) ((u_char *)&save)[h] = 0;
    save.version = SAVE_VERSION;
    save.map = QW_START_MAP; save.px = QW_START_X; save.py = QW_START_Y; save.dir = QW_START_DIR;
    save.restMap = QW_START_MAP; save.restX = QW_START_X; save.restY = QW_START_Y; save.restDir = QW_START_DIR;
    save.party[0] = 0; save.nparty = 1;
    save.gold = 20;
    for (h = 0; h < HEROES; h++) {
        HeroSave *hs = &save.hero[h];
        hs->level = 1;
        hs->equip[EQ_WEAPON] = heroDefs[h].weapon;
        hs->equip[EQ_CLOTHES] = heroDefs[h].clothes;
        hs->equip[EQ_CHARM] = -1;
    }
    save.hero[0].joined = 1;
    /* Alwine und Fips stossen spaeter dazu, etwas staerker als Greta am Anfang */
    save.hero[1].level = 3;
    save.hero[1].xp = xp_next(1) + xp_next(2);
    save.hero[2].level = 5;
    save.hero[2].xp = xp_next(1) + xp_next(2) + xp_next(3) + xp_next(4);
    party_heal(1);
    inv_add(IT_HEILTRANK, 2);
}

/* ================================================================== Klaenge und Musik */

static SoundSample sndMove, sndSelect, sndBack, sndDeny, sndText, sndTruhe, sndTaler, sndTuer, sndHammer,
                   sndHieb, sndSchuss, sndBiss, sndZauber, sndHeilung, sndGift, sndWurzel, sndFeuer, sndTod,
                   sndKo, sndSieg, sndStufe, sndFlucht, sndKampf, sndQuest, sndBellen, sndPlatsch;

/* die Klaenge der Skripte (gleiche Reihenfolge wie SCRIPT_SOUNDS in quest-world.js) */
static SoundSample *const scriptSfx[QW_SOUNDS] = { &sndHammer, &sndPlatsch, &sndBellen, &sndHeilung, &sndStufe,
                                                   &sndQuest, &sndTuer, &sndTaler };

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

/* Musik: gleiche Reihenfolge wie MUSIC in quest-world.js */
enum { MU_TITEL, MU_DORF, MU_WALD, MU_MOOR, MU_KAMPF, MU_BOSS, MU_FEST };
static const XaTrack tracks[QW_MUSIC] = { XATRACK_TITEL, XATRACK_DORF, XATRACK_WALD, XATRACK_MOOR,
                                          XATRACK_KAMPF, XATRACK_BOSS, XATRACK_FEST };
static int musicOn = -1;

static void music_to(int which)
{
    if (musicOn == which) return;
    music_stop();
    if (which >= 0) music_play(&tracks[which], 1);
    musicOn = which;
}

/* ================================================================== Zustand des Spiels */

enum { S_TITLE, S_FIELD, S_MENU, S_SHOP, S_BATTLE, S_ENDING, S_GAMEOVER };
static int state, stateT, frame;
static int mapNo = -1;                  /* geladene Karte                              */
static const QMap *MP;
static int MW, MH;                      /* Groesse der Karte in Feldern                 */
static char tile[40][48];               /* Felder der Karte (mit den Wechselfeldern)    */

#define T    128
#define HALF 64
#define WX(x)     ((long)(x) * T + HALF)
#define WZ(y)     ((long)(MH - 1 - (y)) * T + HALF)
#define TILE_X(w) ((int)((w) >> 7))
#define TILE_Y(w) (MH - 1 - (int)((w) >> 7))
static const signed char DX4[4] = { 0, 1, 0, -1 };      /* N O S W auf der Karte (y nach unten) */
static const signed char DY4[4] = { -1, 0, 1, 0 };

static int in_map(int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH; }
static int tile_at(int x, int y) { return in_map(x, y) ? tile[y][x] : 'W'; }

/* ================================================================== Karte in 3D bauen */

/* Texturen im Atlas atlas.png (64 x 64, vier je Zeile) */
enum { TX_GRAS, TX_WIESE, TX_WEG, TX_PFLASTER, TX_DIELE, TX_WASSER, TX_MOOR, TX_KIES, TX_FELS, TX_MOOS,
       TX_WALDRAND, TX_LAUB, TX_FACHWERK, TX_FENSTER, TX_TUER, TX_DACH };

/* Hoehenstufen (y nach unten): Wasser, Boden, Zaun, niedrige Wand, Hecke, Wand, Laubdach */
static const short LY[] = { 22, 0, -70, -40, -112, -280, -300 };
enum { LY_WATER, LY_0, LY_FENCE, LY_LOW, LY_HEDGE, LY_WALL, LY_CANOPY, NLY };

/* Kacheln aus 4 x 4 Feldern: Was nicht im Bild liegt, faellt schon beim Kugeltest von r3d
   weg. Bei 8 x 8 Feldern ragt fast jede Kachel ins Bild, und r3d muss alle Flaechen pruefen */
#define CH     4                                /* Felder je Kachel-Mesh                */
#define MAXCH  12                               /* hoechstens 48 / 4 Kacheln je Richtung */
#define POOLV  5600
#define POOLF  4200
static SVECTOR poolV[POOLV];
static PsmFace poolF[POOLF];
static int     nPoolV, nPoolF;

typedef struct { Mesh floor, block; char used; } Chunk;
static Chunk chunks[10][MAXCH];
static int   nchx, nchz;

#define MAXHOUSE 8
typedef struct { Mesh mesh; short x0, y0, x1, y1; u_short first, count; char semi; long cx, cz; } House;
static House houses[MAXHOUSE];
static int   nHouse;

#define MAXWATER 700
static u_short waterF[MAXWATER];                /* Wasserflaechen (ihre Farben schimmern) */
static u_char  waterB[MAXWATER][4];
static int     nWater;
static u_char  waterCol[320][3];                /* Farbe je Helligkeit (Index = Helligkeit + 32) */

static int isWalkable(int c);
static u_short tfFirst[40][48];                 /* Flaechen eines Blockfeldes (Durchsichtigmachen) */
static u_char  tfCount[40][48];

/* Art eines Feldes fuer den Aufbau */
static int tile_ly(int x, int y)
{
    int c = tile_at(x, y);
    switch (c) {
    case 'W': return LY_CANOPY;
    case '#': return (MP->style == ST_INNEN && y == MH - 1) ? LY_LOW : LY_WALL;
    case '|': return LY_FENCE;
    case '"': return LY_HEDGE;
    case '~': return LY_WATER;
    case 'H': case 'D': return -1;              /* Haus: eigenes Mesh */
    }
    return LY_0;
}

static int ground_char(int x, int y)
{
    int c = tile_at(x, y);
    if (c == 'X') c = MP->floor;
    return c;
}

static int ground_tex(int c)
{
    switch (c) {
    case ',': return TX_WIESE;
    case ':': return TX_WEG;
    case '=': return TX_PFLASTER;
    case '_': return TX_DIELE;
    case '~': return TX_WASSER;
    case '%': return TX_MOOR;
    case ';': return TX_KIES;
    case '#': return TX_FELS;
    }
    return TX_GRAS;
}

/* Licht: Farbe der Sonne je Kartenart und Helligkeit je Gitterpunkt */
static const u_char sunCol[4][3] = { { 136, 128, 112 }, { 112, 124, 104 }, { 108, 116, 120 }, { 136, 116, 92 } };

static int tall(int x, int y)
{
    int c = tile_at(x, y);
    return c == 'W' || c == 'H' || c == 'D' || c == '#';
}

/* Gitterpunkt (gx, gy) = Ecke links oben des Feldes (gx, gy). Schatten fallen nach Nordwesten
   (die Sonne steht im Suedosten), Ecken an hohen Bloecken werden dunkler. */
static int grid_light(int gx, int gy)
{
    int l = 236, k;
    if (tall(gx - 1, gy - 1) || tall(gx, gy - 1) || tall(gx - 1, gy) || tall(gx, gy)) l -= 40;
    for (k = 0; k < 3; k++) if (tall(gx + k, gy + k) || tall(gx + k + 1, gy + k)) { l -= 70 - k * 18; break; }
    l += (int)(hash2(gx * 3 + 1, gy * 7 + 2) & 31) - 16;
    if (MP->style == ST_INNEN) l = 220 + (int)(hash2(gx, gy) & 15) - ((gx == 1 || gy == 1) ? 40 : 0);
    return clampi(l, 60, 255);
}

static void face_light(PsmFace *f, int corner, int l)
{
    const u_char *s = sunCol[(int)MP->style];
    mesh_face_color(f, corner, (u_char)((s[0] * l) >> 8), (u_char)((s[1] * l) >> 8), (u_char)((s[2] * l) >> 8));
}

/* ---- Bauen einer Kachel ---- */

static short    vtab[NLY * (CH + 1) * (CH + 1)];
static int      bgx0, bgy0, bnv, bnf, bfull;
static long     bcx, bcz;
static SVECTOR *bv;
static PsmFace *bf;

/* Hoehe eines Gitterpunkts auf einer Stufe; das Laubdach ist uneben */
static int ly_height(int gx, int gy, int ly)
{
    if (ly == LY_CANOPY) return LY[ly] + (int)(hash2(gx * 5 + 11, gy * 3 + 7) & 63) - 24;
    return LY[ly];
}

/* Gitterpunkt -> Vertex der Kachel (gemeinsam genutzt) */
static int vtx(int gx, int gy, int ly)
{
    int i = (ly * (CH + 1) + (gy - bgy0)) * (CH + 1) + (gx - bgx0);
    if (vtab[i] < 0) {
        SVECTOR *v;
        if (nPoolV + bnv >= POOLV) { bfull = 1; return 0; }
        v = &bv[bnv];
        v->vx = (short)((long)gx * T - bcx);
        v->vy = (short)ly_height(gx, gy, ly);
        v->vz = (short)((long)(MH - gy) * T - bcz);
        v->pad = 0;
        vtab[i] = (short)bnv++;
    }
    return vtab[i];
}

static void kachel_begin(int gx0, int gy0)
{
    int i;
    for (i = 0; i < NLY * (CH + 1) * (CH + 1); i++) vtab[i] = -1;
    bgx0 = gx0; bgy0 = gy0;
    bv = &poolV[nPoolV]; bf = &poolF[nPoolF];
    bnv = bnf = 0;
}

/* Viereck a b c d (oben links, oben rechts, unten links, unten rechts von der sichtbaren Seite)
   mit Textur tex, Ausschnitt v0..v1 und Licht je Ecke */
static PsmFace *face4(int a, int b, int c, int d, int tex, int v0, int v1, int l0, int l1, int l2, int l3)
{
    PsmFace *f;
    int u0 = (tex & 3) * 64, vv = (tex >> 2) * 64;
    if (bfull || nPoolF + bnf >= POOLF) { bfull = 1; return 0; }
    f = &bf[bnf++];
    mesh_quad(f, a, b, c, d, 128, 128, 128);
    face_light(f, 0, l0); face_light(f, 1, l1); face_light(f, 2, l2); face_light(f, 3, l3);
    mesh_face_uv(f, u0, vv + v0, u0 + 63, vv + v0, u0, vv + v1, u0 + 63, vv + v1, 90, 100, 70);
    return f;
}

/* Ecken eines Feldes als Gitterpunkte, im Uhrzeigersinn von oben: NW, NO, SO, SW */
static const signed char CGX[4] = { 0, 1, 1, 0 }, CGY[4] = { 0, 0, 1, 1 };

static void top_face(int x, int y, int ly, int tex, int lk)
{
    int l[4], i;
    PsmFace *f;
    for (i = 0; i < 4; i++) l[i] = (grid_light(x + CGX[i], y + CGY[i]) * lk) >> 8;
    f = face4(vtx(x, y, ly), vtx(x + 1, y, ly), vtx(x, y + 1, ly), vtx(x + 1, y + 1, ly), tex, 0, 63, l[0], l[1], l[3], l[2]);
    if (f && tex == TX_WASSER && nWater < MAXWATER) {
        waterF[nWater] = (u_short)(f - poolF);
        waterB[nWater][0] = (u_char)l[0]; waterB[nWater][1] = (u_char)l[1];
        waterB[nWater][2] = (u_char)l[3]; waterB[nWater][3] = (u_char)l[2];
        nWater++;
    }
}

/* senkrechte Flaeche auf der Seite d (N O S W) des Feldes, nach aussen schauend, von Stufe lo bis hi */
static const short sideLight[4] = { 150, 200, 250, 170 };   /* nach N, O, S, W */
static void side_face(int x, int y, int d, int lo, int hi, int tex, int v0, int v1)
{
    static const signed char A[4] = { 1, 2, 3, 0 }, B[4] = { 0, 1, 2, 3 };
    int a = A[d], b = B[d], l = sideLight[d];
    int ax = x + CGX[a], ay = y + CGY[a], bx = x + CGX[b], by = y + CGY[b];
    int lt = l, lb = (l * 3) >> 2;
    if (hi == LY_CANOPY) lb = l >> 1;                      /* unter dem Laub ist es dunkel */
    face4(vtx(ax, ay, hi), vtx(bx, by, hi), vtx(ax, ay, lo), vtx(bx, by, lo), tex, v0, v1, lt, lt, lb, lb);
}

static int side_tex(int c)
{
    switch (c) {
    case 'W': return TX_WALDRAND;
    case '"': return TX_LAUB;
    case '|': return TX_DIELE;
    }
    return MP->style == ST_INNEN ? TX_FACHWERK : TX_FELS;
}

static void block_faces(int x, int y);
static void block_tile(int x, int y)
{
    int n0 = nPoolF + bnf;
    block_faces(x, y);
    if (tile_ly(x, y) > LY_0) { tfFirst[y][x] = (u_short)n0; tfCount[y][x] = (u_char)(nPoolF + bnf - n0); }
}

static void block_faces(int x, int y)
{
    int c = tile_at(x, y), h = tile_ly(x, y), d;
    if (h <= LY_0) {
        if (h == LY_0) {                                   /* Ufer: Kante hinunter zum Wasser */
            for (d = 0; d < 4; d++)
                if (in_map(x + DX4[d], y + DY4[d]) && tile_ly(x + DX4[d], y + DY4[d]) == LY_WATER)
                    side_face(x, y, d, LY_WATER, LY_0, TX_KIES, 40, 63);
        }
        return;
    }
    for (d = 0; d < 4; d++) {
        int nx = x + DX4[d], ny = y + DY4[d], nh, lo;
        if (!in_map(nx, ny)) continue;
        nh = tile_ly(nx, ny);
        if (nh >= h || (nh < 0 && h != LY_CANOPY)) continue;
        lo = nh == LY_WATER ? LY_WATER : LY_0;
        if (nh < 0) lo = LY_0;
        side_face(x, y, d, lo, h, side_tex(c), h == LY_FENCE ? 20 : 0, 63);
    }
    /* Krone: Laub, Hecke, Zaun; Waende innen nur, wenn ein Nachbar niedriger ist */
    if (c == 'W') top_face(x, y, h, TX_LAUB, 230);
    else if (c == '"') top_face(x, y, h, TX_LAUB, 250);
    else if (c == '|') top_face(x, y, h, TX_DIELE, 200);
    else if (c == '#') top_face(x, y, h, TX_FACHWERK, 110);
}

static void chunk_build(int ccx, int ccz)
{
    Chunk *ch = &chunks[ccz][ccx];
    int pass, x, y, x0 = ccx * CH, y0 = ccz * CH;
    bcx = (long)(x0 + CH / 2) * T;
    bcz = (long)(MH - y0 - CH / 2) * T;
    ch->used = 0;
    for (pass = 0; pass < 2; pass++) {
        Mesh *m = pass ? &ch->block : &ch->floor;
        kachel_begin(x0, y0);
        for (y = y0; y < y0 + CH && y < MH; y++)
            for (x = x0; x < x0 + CH && x < MW; x++) {
                int h = tile_ly(x, y);
                if (pass == 1) { block_tile(x, y); continue; }
                if (h == LY_WATER) top_face(x, y, LY_WATER, TX_WASSER, 200);
                else if (h >= LY_0 && h != LY_CANOPY && h != LY_WALL) top_face(x, y, LY_0, ground_tex(ground_char(x, y)), 255);
                else if (h == LY_WALL && MP->style != ST_INNEN) top_face(x, y, LY_0, TX_FELS, 200);
            }
        mesh_init(m, bv, bnv, bf, bnf);
        mesh_set_texture(m, &atlasTex);
        mesh_set_sort(m, R3D_SORT_FAR, pass ? 0 : 60);
        if (bnf) ch->used |= (char)(1 << pass);
        nPoolV += bnv; nPoolF += bnf;
    }
}

/* ---- Haeuser: jedes Rechteck aus H (und D fuer Tueren) wird ein Fachwerkhaus ---- */

static u_char houseMark[40][48];

static int is_house(int x, int y) { int c = tile_at(x, y); return in_map(x, y) && (c == 'H' || c == 'D'); }

static int hv(long x, long y, long z)
{
    SVECTOR *v;
    if (nPoolV + bnv >= POOLV) { bfull = 1; return 0; }
    v = &bv[bnv];
    v->vx = (short)(x - bcx); v->vy = (short)y; v->vz = (short)(z - bcz); v->pad = 0;
    return bnv++;
}

/* Wandstueck zwischen den Weltpunkten (xa, za) und (xb, zb) von Hoehe ya bis yb */
static void house_quad(long xa, long za, long xb, long zb, int ya, int yb, int tex, int l)
{
    face4(hv(xa, ya, za), hv(xb, ya, zb), hv(xa, yb, za), hv(xb, yb, zb), tex, 0, 63, l, l, (l * 7) >> 3, (l * 7) >> 3);
}

static void house_build(int x0, int y0, int x1, int y1, int roofTint)
{
    House *hs = &houses[nHouse];
    long wx0 = (long)x0 * T, wx1 = (long)(x1 + 1) * T, zn = (long)(MH - y0) * T, zs = (long)(MH - 1 - y1) * T;
    int w = x1 - x0 + 1, dpt = y1 - y0 + 1, along = w >= dpt, i, d;
    const int EH = -288, MIDH = -150, OV = 26;
    int rh, span;
    long zm = (zn + zs) / 2, xm = (wx0 + wx1) / 2;
    if (nHouse >= MAXHOUSE) return;
    hs->x0 = (short)x0; hs->y0 = (short)y0; hs->x1 = (short)x1; hs->y1 = (short)y1;
    hs->cx = xm; hs->cz = zm;
    bcx = xm; bcz = zm;
    bv = &poolV[nPoolV]; bf = &poolF[nPoolF];
    bnv = bnf = 0;
    /* Waende: Seite d, Felder entlang der Seite; unten Fenster oder Tuer, oben Fachwerk */
    for (d = 0; d < 4; d++) {
        int n = (d == 0 || d == 2) ? w : dpt, l = sideLight[d] - 30;
        for (i = 0; i < n; i++) {
            int tx = d == 0 || d == 2 ? x0 + i : d == 1 ? x1 : x0;
            int ty = d == 1 || d == 3 ? y0 + i : d == 0 ? y0 : y1;
            int lower = (i % 2 == 1 && i < n - 1) ? TX_FENSTER : TX_FACHWERK;
            int upper = (i % 3 == 1 && i < n - 1) ? TX_FENSTER : TX_FACHWERK;
            long xa, za, xb, zb;
            if (tile_at(tx, ty) == 'D' && !is_house(tx + DX4[d], ty + DY4[d])) lower = TX_TUER;
            /* von aussen gesehen: links -> rechts */
            if (d == 2) { xa = (long)tx * T; xb = xa + T; za = zb = zs; }               /* Sued: links ist Westen  */
            else if (d == 0) { xa = (long)(tx + 1) * T; xb = xa - T; za = zb = zn; }    /* Nord: links ist Osten   */
            else if (d == 1) { za = (long)(MH - 1 - ty) * T; zb = za + T; xa = xb = wx1; } /* Ost: links ist Sueden */
            else { za = (long)(MH - ty) * T; zb = za - T; xa = xb = wx0; }              /* West: links ist Norden  */
            house_quad(xa, za, xb, zb, MIDH, 0, lower, l);
            house_quad(xa, za, xb, zb, EH, MIDH, upper, l);
        }
    }
    /* Dach mit First entlang der langen Seite, Giebel als Dreiecke */
    span = along ? dpt * T / 2 : w * T / 2;
    rh = EH - (span * 3) / 4;
    if (along) {
        for (i = 0; i < w; i++) {
            long xa = wx0 + (long)i * T - (i == 0 ? OV : 0), xb = wx0 + (long)(i + 1) * T + (i == w - 1 ? OV : 0);
            PsmFace *f;
            f = face4(hv(xa, rh, zm), hv(xb, rh, zm), hv(xa, EH + 18, zs - OV), hv(xb, EH + 18, zs - OV), TX_DACH, 0, 63, 250, 250, 200, 200);
            if (f) { int c; for (c = 0; c < 4; c++) { f->col[c].g = (u_char)((f->col[c].g * roofTint) >> 8); f->col[c].b = (u_char)((f->col[c].b * roofTint) >> 8); } }
            f = face4(hv(xb, rh, zm), hv(xa, rh, zm), hv(xb, EH + 18, zn + OV), hv(xa, EH + 18, zn + OV), TX_DACH, 0, 63, 140, 140, 110, 110);
            if (f) { int c; for (c = 0; c < 4; c++) { f->col[c].g = (u_char)((f->col[c].g * roofTint) >> 8); f->col[c].b = (u_char)((f->col[c].b * roofTint) >> 8); } }
        }
        /* Giebel O und W */
        for (d = 0; d < 2; d++) {
            long x = d ? wx1 : wx0;
            PsmFace *f;
            int a = hv(x, EH, d ? zs : zn), b = hv(x, EH, d ? zn : zs), c = hv(x, rh, zm);
            if (bfull || nPoolF + bnf >= POOLF) break;
            f = &bf[bnf++];
            mesh_tri(f, c, b, a, 128, 128, 128);
            face_light(f, 0, d ? 180 : 130); face_light(f, 1, d ? 160 : 110); face_light(f, 2, d ? 160 : 110);
            mesh_face_uv(f, (TX_FACHWERK & 3) * 64 + 32, (TX_FACHWERK >> 2) * 64, (TX_FACHWERK & 3) * 64, (TX_FACHWERK >> 2) * 64 + 63,
                         (TX_FACHWERK & 3) * 64 + 63, (TX_FACHWERK >> 2) * 64 + 63, 0, 0, 120, 100, 80);
        }
    } else {
        for (i = 0; i < dpt; i++) {
            long za = zn - (long)i * T + (i == 0 ? OV : 0), zb = zn - (long)(i + 1) * T - (i == dpt - 1 ? OV : 0);
            PsmFace *f;
            f = face4(hv(xm, rh, zb), hv(xm, rh, za), hv(wx1 + OV, EH + 18, zb), hv(wx1 + OV, EH + 18, za), TX_DACH, 0, 63, 220, 220, 180, 180);
            if (f) { int c; for (c = 0; c < 4; c++) { f->col[c].g = (u_char)((f->col[c].g * roofTint) >> 8); f->col[c].b = (u_char)((f->col[c].b * roofTint) >> 8); } }
            f = face4(hv(xm, rh, za), hv(xm, rh, zb), hv(wx0 - OV, EH + 18, za), hv(wx0 - OV, EH + 18, zb), TX_DACH, 0, 63, 150, 150, 120, 120);
            if (f) { int c; for (c = 0; c < 4; c++) { f->col[c].g = (u_char)((f->col[c].g * roofTint) >> 8); f->col[c].b = (u_char)((f->col[c].b * roofTint) >> 8); } }
        }
        for (d = 0; d < 2; d++) {
            long z = d ? zs : zn;
            PsmFace *f;
            int a = hv(d ? wx0 : wx1, EH, z), b = hv(d ? wx1 : wx0, EH, z), c = hv(xm, rh, z);
            if (bfull || nPoolF + bnf >= POOLF) break;
            f = &bf[bnf++];
            mesh_tri(f, c, b, a, 128, 128, 128);
            face_light(f, 0, d ? 220 : 120); face_light(f, 1, d ? 200 : 100); face_light(f, 2, d ? 200 : 100);
            mesh_face_uv(f, (TX_FACHWERK & 3) * 64 + 32, (TX_FACHWERK >> 2) * 64, (TX_FACHWERK & 3) * 64, (TX_FACHWERK >> 2) * 64 + 63,
                         (TX_FACHWERK & 3) * 64 + 63, (TX_FACHWERK >> 2) * 64 + 63, 0, 0, 120, 100, 80);
        }
    }
    mesh_init(&hs->mesh, bv, bnv, bf, bnf);
    mesh_set_texture(&hs->mesh, &atlasTex);
    hs->first = (u_short)nPoolF;
    hs->count = (u_short)bnf;
    hs->semi = 0;
    nPoolV += bnv; nPoolF += bnf;
    nHouse++;
}

static void houses_build(void)
{
    int x, y, x1, y1;
    nHouse = 0;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) houseMark[y][x] = 0;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            if (!is_house(x, y) || houseMark[y][x]) continue;
            x1 = x; while (is_house(x1 + 1, y)) x1++;
            y1 = y; while (is_house(x, y1 + 1)) y1++;
            {
                int a, b;
                for (b = y; b <= y1; b++) for (a = x; a <= x1; a++) houseMark[b][a] = 1;
            }
            house_build(x, y, x1, y1, mapNo == 5 ? 170 : 210);
        }
}

/* Wasser schimmert: die Farben der Wasserflaechen wandern mit der Zeit */
/* Wellen ueber das Wasser: Helligkeit jeder Ecke schwingt. Sinus und Farben kommen aus
   Tabellen, sonst kostet das bei 130 Wasserfeldern mehr als die ganze uebrige Spiellogik */
static void water_colors(void)
{
    const u_char *s = sunCol[(int)MP->style];
    int l;
    for (l = 0; l < 320; l++) {
        waterCol[l][0] = (u_char)clampi((s[0] * (l - 32)) >> 8, 0, 255);
        waterCol[l][1] = (u_char)clampi((s[1] * (l - 32)) >> 8, 0, 255);
        waterCol[l][2] = (u_char)clampi((s[2] * (l - 32)) >> 8, 0, 255);
    }
}

static void water_update(void)
{
    int i, c, k;
    short wave[64];
    if (!nWater) return;
    for (k = 0; k < 64; k++) wave[k] = (short)((isin(frame * 40 + k * 64) * 26) >> 12);
    /* je Aufruf die Haelfte der Flaechen: das Schimmern ist langsam genug */
    for (i = (frame >> 1) & 1; i < nWater; i += 2) {
        PsmFace *f = &poolF[waterF[i]];
        int p = i * 300;
        for (c = 0; c < 4; c++) {
            const u_char *s = waterCol[waterB[i][c] + 32 + wave[((p + c * 700) >> 6) & 63]];
            f->col[c].r = s[0]; f->col[c].g = s[1]; f->col[c].b = s[2];
        }
    }
}

static void houses_semi(int i, int on)
{
    House *h = &houses[i];
    PsmFace *f = &poolF[h->first];
    int k;
    if (h->semi == on) return;
    h->semi = (char)on;
    for (k = 0; k < h->count; k++, f++) {
        if (on) f->col[0].cd |= PSM_SEMI;
        else f->col[0].cd &= ~PSM_SEMI;
    }
}

static void world_build(void)
{
    int cx, cz;
    nPoolV = nPoolF = 0;
    nWater = 0;
    bfull = 0;
    nchx = (MW + CH - 1) / CH;
    nchz = (MH + CH - 1) / CH;
    for (cz = 0; cz < nchz; cz++)
        for (cx = 0; cx < nchx; cx++) chunk_build(cx, cz);
    houses_build();
    water_colors();
}

/* ================================================================== Figuren mit Bones */

/* figs[0..2]: die Gruppe (auf der Karte und im Kampf), figs[3]: Endgegner im Kampf,
   ab figs[4]: Leute auf der Karte */
#define MAX_FIG 16
#define FIG_NPC0 4
enum { FA_STAND, FA_WALK, FA_RUN, FA_WORK, FA_TALK };

typedef struct {
    Skeleton skel;
    SVECTOR  from[NB];
    short    blend, blendLen, lift, phase;
    char     body, mode, lastMode, used;
} Fig;
static Fig figs[MAX_FIG];
static Mesh meshes[M_COUNT];
/* Bones nur im letzten Logikschritt eines Bildes: die Schritte davor zeichnet niemand */
static char bonesNow = 1;

static void pose_mix(SVECTOR *out, int a, int b, int w)
{
    int i, k, v[3];
    for (i = 0; i < NB; i++) {
        for (k = 0; k < 3; k++) v[k] = poses[a][i][k] + (((poses[b][i][k] - poses[a][i][k]) * w) >> 12);
        out[i].vx = (short)DEG(v[0]);
        out[i].vy = (short)DEG(v[1]);
        out[i].vz = (short)DEG(v[2]);
    }
}

static void fig_apply(Fig *f, const SVECTOR *tgt, int step);

static void fig_setup(Fig *f, int mesh, int body)
{
    skel_init(&f->skel, &meshes[mesh], bodyBones[body], NB);
    pose_mix(f->skel.rot, P_STAND, P_STAND, 0);
    f->body = (char)body;
    f->blend = 0; f->phase = 0;
    f->mode = f->lastMode = FA_STAND;
    f->used = 1;
    {   /* Bones gleich berechnen: die Figur kann stehen, bevor sie sich bewegt */
        char keep = bonesNow;
        bonesNow = 1;
        fig_apply(f, f->skel.rot, 1);
        bonesNow = keep;
    }
}

/* Pose uebernehmen (weich ueberblendet), Bones berechnen, Fuesse auf den Boden */
static void fig_apply(Fig *f, const SVECTOR *tgt, int step)
{
    int b, s, low = -10000;
    const SkelBone *bones = bodyBones[(int)f->body];
    if (f->blend > 0) {
        int w = ease(((f->blendLen - f->blend) << 12) / f->blendLen);
        for (b = 0; b < NB; b++) {
            f->skel.rot[b].vx = (short)(f->from[b].vx + ((r3d_angle_diff(tgt[b].vx, f->from[b].vx) * w) >> 12));
            f->skel.rot[b].vy = (short)(f->from[b].vy + ((r3d_angle_diff(tgt[b].vy, f->from[b].vy) * w) >> 12));
            f->skel.rot[b].vz = (short)(f->from[b].vz + ((r3d_angle_diff(tgt[b].vz, f->from[b].vz) * w) >> 12));
        }
        f->blend = (short)(f->blend - step);
    } else {
        for (b = 0; b < NB; b++) f->skel.rot[b] = tgt[b];
    }
    if (!bonesNow) return;
    skel_update(&f->skel);
    for (s = B_SHIN_L; s <= B_SHIN_R; s += 2) {
        const MATRIX *m = &f->skel.mat[s];
        int px = bones[s].pivot.vx, k, y;
        int pts[3][3];
        pts[0][0] = px; pts[0][1] = bones[s].pivot.vy; pts[0][2] = 8;
        pts[1][0] = px; pts[1][1] = 0; pts[1][2] = bodyToe[(int)f->body];
        pts[2][0] = px; pts[2][1] = 0; pts[2][2] = bodyHeel[(int)f->body];
        for (k = 0; k < 3; k++) {
            y = ((m->m[1][0] * pts[k][0] + m->m[1][1] * pts[k][1] + m->m[1][2] * pts[k][2]) >> 12) + m->t[1];
            if (y > low) low = y;
        }
    }
    f->lift = (short)-low;
}

static void fig_start_blend(Fig *f, int len)
{
    int b;
    for (b = 0; b < NB; b++) f->from[b] = f->skel.rot[b];
    f->blend = f->blendLen = (short)len;
}

/* Figur auf der Karte: stehen, gehen, laufen, arbeiten, reden; speed = Schritt je Bild */
static void fig_field(Fig *f, int mode, int speed)
{
    SVECTOR tgt[NB];
    int ph;
    if (mode != f->lastMode) { fig_start_blend(f, 8); f->lastMode = (char)mode; }
    f->phase = (short)(f->phase + (mode == FA_WALK || mode == FA_RUN ? speed * 28 : 64));
    ph = f->phase & 4095;
    switch (mode) {
    case FA_WALK: pose_mix(tgt, P_WALK1, P_WALK2, (isin(ph) + 4096) >> 1); break;
    case FA_RUN:  pose_mix(tgt, P_RUN1, P_RUN2, (isin(ph) + 4096) >> 1); break;
    case FA_WORK: pose_mix(tgt, P_WORK1, P_WORK2, ph < 2400 ? ease((ph << 12) / 2400) : ease(((4096 - ph) << 12) / 1696)); break;
    case FA_TALK:
        pose_mix(tgt, P_STAND, P_TALK, (isin(ph >> 1) + 4096) >> 1);
        break;
    default:
        pose_mix(tgt, P_STAND, P_STAND, 0);
        tgt[B_TORSO].vx = (short)(tgt[B_TORSO].vx + ((isin(ph >> 1) * 14) >> 12));
        break;
    }
    fig_apply(f, tgt, 1);
}

static void fig_draw(Fig *f, int mesh, long x, long y, long z, int yaw)
{
    VECTOR pos;
    SVECTOR rot;
    MATRIX w;
    pos.vx = x; pos.vy = y + f->lift; pos.vz = z;
    rot.vx = 0; rot.vy = (short)yaw; rot.vz = 0;
    r3d_object_matrix(&w, &pos, &rot);
    r3d_draw_mesh_bones(&meshes[mesh], f->skel.mat, &w);
}

/* ================================================================== Dinge auf der Karte */

enum { FS_IDLE, FS_WALK, FS_CHASE, FS_DEAD, FS_STUN };

/* Mitte des sichtbaren Bodens (vor dem Blickpunkt), gesetzt beim Zeichnen der Karte */
static VECTOR viewC;

static int in_view(long x, long z, long r)
{
    return iabs(x - viewC.vx) < r && iabs(z - viewC.vz) < r;
}

typedef struct {
    char  kind, on, mesh, fig;          /* fig: Figur (figs[]) oder -1                  */
    char  st, body, idle, pad;
    short q;                            /* Eintrag in MP->objs                          */
    short radius, yaw, homeYaw, t, wait;
    long  x, z, hx, hz, tx, tz;
} FObj;
#define MAX_OBJ 240
static FObj obj[MAX_OBJ];
static int  nObj;

static const QObj *qo(const FObj *o) { return &MP->objs[o->q]; }

/* Kollision der Kulisse (0 = man geht hindurch) */
static int prop_radius(int m)
{
    switch (m) {
    case M_WALDBAUM: case M_OBSTBAUM: return 36;
    case M_WALDTANNE: return 42;
    case M_WEISSBIRKE: case M_MOORBAUM: case M_BAUMSTUMPF: return 28;
    case M_HASEL: return 40;
    case M_FINDLING: return 46;
    case M_BIERFASS: return 28;
    case M_KISTENSTAPEL: return 50;
    case M_DORFLATERNE: return 14;
    case M_ZIEHBRUNNEN: return 52;
    case M_DORFBANK: return 40;
    case M_KRAMBUDE: case M_HEUWAGEN: return 64;
    case M_KAHN: return 50;
    }
    return 0;
}

static int isWalkable(int c)
{
    switch (c) {
    case '.': case ',': case ':': case '=': case '_': case '%': case ';': return 1;
    }
    return 0;
}

static int figNext;
static int objsDirty = 1;                       /* objs_refresh: Bedingungen neu pruefen */

static void objs_build(void)
{
    int i;
    nObj = 0;
    objsDirty = 1;
    figNext = FIG_NPC0;
    for (i = 0; i < MP->nobjs && nObj < MAX_OBJ; i++) {
        const QObj *q = &MP->objs[i];
        FObj *o = &obj[nObj];
        o->kind = q->kind; o->q = (short)i; o->fig = -1; o->st = FS_IDLE; o->t = (short)rnd(200); o->wait = 0;
        o->x = o->hx = o->tx = WX(q->x);
        o->z = o->hz = o->tz = WZ(q->y);
        o->yaw = o->homeYaw = (short)(q->dir * 1024);
        o->radius = 0; o->mesh = 0; o->body = FB_TIER; o->idle = 0;
        switch (q->kind) {
        case OB_PROP:
            o->mesh = (char)q->a;
            o->x += q->b; o->z += q->c;
            o->radius = (short)prop_radius(q->a);
            break;
        case OB_NPC: {
            const NpcDef *n = &npcs[q->a];
            o->mesh = n->model; o->body = n->body; o->idle = n->idle;
            o->radius = 30;
            if (n->body != FB_TIER && figNext < MAX_FIG) { o->fig = (char)figNext; fig_setup(&figs[figNext++], n->model, n->body); }
            break;
        }
        case OB_CRITTER: o->mesh = (char)q->a; break;
        case OB_CHEST: o->mesh = M_SCHATZKISTE; break;
        case OB_SHRINE: o->mesh = M_BILDSTOCK; break;
        case OB_FOE: o->mesh = monMesh[(int)forms[q->a].mons[0]]; o->radius = 0; break;
        case OB_ALT: continue;                          /* schon beim Laden eingesetzt */
        }
        nObj++;
    }
}

/* Leute kommen und gehen mit den Merkern: nur neu pruefen, wenn sich ein Merker geaendert
   hat (oder die Karte neu gebaut wurde) */
static u_char refFlags[32];
static void objs_refresh(void)
{
    int i, same = !objsDirty;
    for (i = 0; i < 32 && same; i++) same = refFlags[i] == save.flags[i];
    if (same) return;
    for (i = 0; i < 32; i++) refFlags[i] = save.flags[i];
    objsDirty = 0;
    for (i = 0; i < nObj; i++) obj[i].on = (char)cond_ok(qo(&obj[i])->cond);
}

static int hero_tile_free(int x, int y) { return isWalkable(tile_at(x, y)); }

/* Leute, Huehner und Gegner bewegen sich; hx/hz ist ihr Zuhause */
static long heroX, heroZ;
static int  talkObj = -1;               /* mit wem gerade gesprochen wird */
static int  fieldLock;                  /* Skript, Menue, Uebergang: niemand jagt  */
static int  battlePending = -1;         /* Kampf angefordert: erst abblenden       */
static int  startFight(int form, int objIndex);

static void walker_step(FObj *o, int speed)
{
    long dx = o->tx - o->x, dz = o->tz - o->z, d = isqrt(dx * dx + dz * dz);
    long nx, nz;
    if (d < speed + 1) { o->x = o->tx; o->z = o->tz; o->st = FS_IDLE; o->wait = (short)(60 + rnd(150)); return; }
    nx = o->x + dx * speed / d;
    nz = o->z + dz * speed / d;
    if (!hero_tile_free(TILE_X(nx), TILE_Y(nz))) { o->st = FS_IDLE; o->wait = 40; return; }
    o->x = nx; o->z = nz;
    o->yaw = (short)turn_to(o->yaw, r3d_atan2((int)dx, (int)dz), 160);
}

static void walker_pick(FObj *o, int tiles)
{
    int k;
    for (k = 0; k < 6; k++) {
        int x = TILE_X(o->hx) + rnd(tiles * 2 + 1) - tiles, y = TILE_Y(o->hz) + rnd(tiles * 2 + 1) - tiles;
        if (!hero_tile_free(x, y)) continue;
        o->tx = WX(x) + rnd(41) - 20;
        o->tz = WZ(y) + rnd(41) - 20;
        o->st = FS_WALK;
        return;
    }
    o->wait = 60;
}

/* Bones nur fuer Leute im Bild: Sichtfeld des letzten Bildes, mit Rand */
static int fig_seen(const FObj *o)
{
    VECTOR c;
    if (!in_view(o->x, o->z, 1250)) return 0;
    c.vx = o->x; c.vy = -90; c.vz = o->z;
    return r3d_sphere_visible(&c, 110);
}

static void objs_update(void)
{
    int i;
    for (i = 0; i < nObj; i++) {
        FObj *o = &obj[i];
        const QObj *q = qo(o);
        if (!o->on) continue;
        o->t++;
        switch (o->kind) {
        case OB_NPC: {
            int mode = o->idle ? FA_WORK : FA_STAND;
            if (i == talkObj) {
                o->yaw = (short)turn_to(o->yaw, r3d_atan2((int)(heroX - o->x), (int)(heroZ - o->z)), 200);
                mode = FA_TALK;
            } else if (q->c > 0 && !fieldLock) {                /* umhergehen */
                if (o->st == FS_WALK) { walker_step(o, 2); mode = FA_WALK; }
                else if (--o->wait <= 0) walker_pick(o, q->c);
            } else {
                o->yaw = (short)turn_to(o->yaw, o->homeYaw, 40);
            }
            if (o->fig >= 0 && fig_seen(o)) fig_field(&figs[(int)o->fig], mode, 2);
            break;
        }
        case OB_CRITTER:
            if (o->st == FS_WALK) walker_step(o, 1);
            else if (--o->wait <= 0) walker_pick(o, q->b > 0 ? q->b : 2);
            break;
        case OB_FOE: {
            long dx = heroX - o->x, dz = heroZ - o->z, d;
            if (o->st == FS_DEAD) break;
            if (o->st == FS_STUN) { if (--o->wait <= 0) o->st = FS_IDLE; break; }
            d = iabs(dx) + iabs(dz);
            if (!fieldLock && d < 4 * T) {                      /* jagen */
                o->tx = heroX; o->tz = heroZ;
                o->st = FS_CHASE;
                walker_step(o, 3);
                o->st = FS_CHASE;
                if (d < 70) { startFight(q->a, i); return; }
            } else if (o->st == FS_CHASE) {
                o->tx = o->hx; o->tz = o->hz; o->st = FS_WALK;
            } else if (o->st == FS_WALK) walker_step(o, 2);
            else if (--o->wait <= 0) walker_pick(o, q->b > 0 ? q->b : 2);
            break;
        }
        }
    }
}

/* ================================================================== Auf der Karte */

static int  heroYaw, heroMode, heroSpeed, heroTx, heroTy, invulT;
static int  camYaw, camRot;
static VECTOR camPos, camLook;
#define CAM_BACK 700
#define CAM_UP   860

/* Spur der Heldin: die anderen gehen ihr nach */
#define TRAIL 48
static long trailX[TRAIL], trailZ[TRAIL];
static int  trailHead;
typedef struct { long x, z; int yaw, mode, speed; } Follower;
static Follower fol[3];                 /* 0, 1: Gruppe hinter Greta, 2: Strolch */

/* Durchsichtig machen: Waende und Laub zwischen Kamera und Heldin (tfFirst/tfCount: Aufbau) */
#define MAXCUT 8
static signed char cutX[MAXCUT], cutY[MAXCUT];
static int nCut;

/* Warten auf einen Kartenwechsel (hinter dem Abblenden) */
static int warpPending, warpMap, warpX, warpY, warpDir;

static void script_start(int s, int npcObj);
static void box_msg(const char *s);
static int  scActive;

static void style_setup(void)
{
    /* Sichtweite = Ende des Nebels: dahinter hat jede Flaeche schon die Farbe des Hintergrunds */
    switch (MP->style) {
    case ST_WALD:  r3d_set_fog(1500, 2900, 38, 56, 36); r3d_set_draw_distance(2900); break;
    case ST_MOOR:  r3d_set_fog(1200, 2600, 70, 80, 78); r3d_set_draw_distance(2600); break;
    case ST_INNEN: r3d_set_fog(3000, 4000, 0, 0, 0);    r3d_set_draw_distance(4000); break;
    default:       r3d_set_fog(1700, 3100, 62, 84, 52); r3d_set_draw_distance(3100); break;
    }
}

static void trail_reset(void)
{
    int i;
    for (i = 0; i < TRAIL; i++) { trailX[i] = heroX; trailZ[i] = heroZ; }
    trailHead = 0;
    for (i = 0; i < 3; i++) { fol[i].x = heroX - ((isin(heroYaw) * (i + 1) * 30) >> 12); fol[i].z = heroZ - ((icos(heroYaw) * (i + 1) * 30) >> 12); fol[i].yaw = heroYaw; fol[i].mode = FA_STAND; }
}

static void hero_place(int x, int y, int dir)
{
    heroX = WX(x); heroZ = WZ(y);
    heroYaw = (dir & 3) * 1024;
    heroTx = x; heroTy = y;
    heroMode = FA_STAND;
    trail_reset();
}

static void camera_snap(void);

/* Karte laden: Felder kopieren, Wechselfelder nach den Merkern, 3D aufbauen, Dinge setzen */
static void map_load(int m, int x, int y, int dir)
{
    int i, j;
    mapNo = m;
    MP = &maps[m];
    MW = MP->w; MH = MP->h;
    for (j = 0; j < MH; j++) for (i = 0; i < MW; i++) tile[j][i] = MP->tiles[j * MW + i];
    for (i = 0; i < MP->nobjs; i++) {
        const QObj *q = &MP->objs[i];
        if (q->kind == OB_ALT) tile[q->y][q->x] = (char)(cond_ok(q->cond) ? q->b : q->a);
    }
    for (j = 0; j < 40; j++) for (i = 0; i < 48; i++) tfCount[j][i] = 0;
    nCut = 0;
    world_build();
    objs_build();
    objs_refresh();
    hero_place(x, y, dir);
    if (MP->style == ST_INNEN) camRot = 0;
    camYaw = camRot * 1024;
    camera_snap();
    style_setup();
    music_to(MP->music);
}

/* gleiche Karte neu bauen (nach Wechselfeldern), die Gruppe bleibt, wo sie ist */
static void map_reload(void)
{
    long x = heroX, z = heroZ;
    int yaw = heroYaw, i;
    Follower f[3];
    for (i = 0; i < 3; i++) f[i] = fol[i];
    map_load(mapNo, TILE_X(x), TILE_Y(z), 0);
    heroX = x; heroZ = z; heroYaw = yaw;
    trail_reset();
    for (i = 0; i < 3; i++) fol[i] = f[i];
}

static void warp_start(int m, int x, int y, int dir)
{
    warpPending = 1; warpMap = m; warpX = x; warpY = y; warpDir = dir;
    fadeGoal = 255;
}

static void warp_update(void)
{
    if (!warpPending || !fade_done()) return;
    map_load(warpMap, warpX, warpY, warpDir);
    warpPending = 0;
    fadeGoal = 0;
    invulT = 60;
}

/* ---- Kollision ---- */

static int blocked(int x, int y) { return !isWalkable(tile_at(x, y)); }

static void collide(long *px, long *pz, int r)
{
    int it, i, j;
    for (it = 0; it < 2; it++) {
        int tx = TILE_X(*px), ty = TILE_Y(*pz);
        for (j = -1; j <= 1; j++)
            for (i = -1; i <= 1; i++) {
                int x = tx + i, y = ty + j;
                long bx0, bz0, cx, cz, dx, dz, d2;
                if (!blocked(x, y)) continue;
                bx0 = (long)x * T;
                bz0 = (long)(MH - 1 - y) * T;
                cx = clampi(*px, bx0, bx0 + T);
                cz = clampi(*pz, bz0, bz0 + T);
                dx = *px - cx; dz = *pz - cz;
                d2 = dx * dx + dz * dz;
                if (d2 >= (long)r * r) continue;
                if (d2 == 0) {
                    long l = *px - bx0, rt = bx0 + T - *px, b = *pz - bz0, tp = bz0 + T - *pz;
                    if (l <= rt && l <= b && l <= tp) *px = bx0 - r;
                    else if (rt <= b && rt <= tp) *px = bx0 + T + r;
                    else if (b <= tp) *pz = bz0 - r;
                    else *pz = bz0 + T + r;
                } else {
                    long d = isqrt(d2);
                    *px = cx + dx * r / d;
                    *pz = cz + dz * r / d;
                }
            }
    }
    /* runde Dinge: Baeume, Leute, Faesser */
    for (i = 0; i < nObj; i++) {
        FObj *o = &obj[i];
        long dx, dz, d2, rr;
        if (!o->on || !o->radius) continue;
        dx = *px - o->x; dz = *pz - o->z;
        if (iabs(dx) > 160 || iabs(dz) > 160) continue;
        rr = o->radius + r;
        d2 = dx * dx + dz * dz;
        if (d2 >= rr * rr) continue;
        if (d2 == 0) { *px += rr; continue; }
        {
            long d = isqrt(d2);
            *px = o->x + dx * rr / d;
            *pz = o->z + dz * rr / d;
        }
    }
}

/* ---- Kamera ---- */

static void camera_target(long *tx, long *tz)
{
    if (MP->style == ST_INNEN) {
        *tx = (long)MW * T / 2 + (heroX - (long)MW * T / 2) / 4;
        *tz = (long)MH * T / 2 - 120 + (heroZ - (long)MH * T / 2) / 4;
        return;
    }
    *tx = clampi(heroX + ((isin(heroYaw) * 60) >> 12), 5 * T, (MW - 5) * T);
    *tz = clampi(heroZ + ((icos(heroYaw) * 60) >> 12), 4 * T, (MH - 4) * T);
}

static void camera_place(void)
{
    camPos.vx = camLook.vx - ((isin(camYaw) * CAM_BACK) >> 12);
    camPos.vy = -CAM_UP;
    camPos.vz = camLook.vz - ((icos(camYaw) * CAM_BACK) >> 12);
}

static void camera_snap(void)
{
    long tx, tz;
    camera_target(&tx, &tz);
    camLook.vx = tx; camLook.vz = tz; camLook.vy = -60;
    camYaw = camRot * 1024;
    camera_place();
}

static void camera_update(void)
{
    long tx, tz;
    camYaw = turn_to(camYaw, (camRot & 3) * 1024, 64);
    camera_target(&tx, &tz);
    camLook.vx += (tx - camLook.vx) >> 3;
    camLook.vz += (tz - camLook.vz) >> 3;
    camera_place();
}

/* Steuerkreuz -> Richtung in der Welt (relativ zur Kamera) */
static int pad_dir(long *dx, long *dz)
{
    int fx = 0, fz = 0;
    long s = isin(camYaw), c = icos(camYaw);
    if (pad_held(0, PADLup)) fz++;
    if (pad_held(0, PADLdown)) fz--;
    if (pad_held(0, PADLright)) fx++;
    if (pad_held(0, PADLleft)) fx--;
    if (!fx && !fz) return 0;
    *dx = fz * s + fx * c;
    *dz = fz * c - fx * s;
    if (fx && fz) { *dx = (*dx * 2896) >> 12; *dz = (*dz * 2896) >> 12; }
    return 1;
}

/* ---- Durchsichtig ---- */

static void cut_tile(int x, int y, int on)
{
    int i, n = tfCount[y][x];
    PsmFace *f = &poolF[tfFirst[y][x]];
    for (i = 0; i < n; i++, f++) {
        if (on) f->col[0].cd |= PSM_SEMI;
        else f->col[0].cd &= ~PSM_SEMI;
    }
}

static void cutaway_update(void)
{
    static const signed char BX[4] = { 0, -1, 0, 1 }, BY[4] = { 1, 0, -1, 0 };
    signed char nx[MAXCUT], ny[MAXCUT];
    int n = 0, k, l, i, j, q = camRot & 3;
    long sx, sz;
    for (k = 1; k <= 2; k++)
        for (l = -1; l <= 1; l++) {
            int x = heroTx + BX[q] * k - BY[q] * l, y = heroTy + BY[q] * k + BX[q] * l;
            if (!in_map(x, y) || !tfCount[y][x] || n >= MAXCUT) continue;
            nx[n] = (signed char)x; ny[n] = (signed char)y; n++;
        }
    for (i = 0; i < nCut; i++) {
        for (j = 0; j < n; j++) if (nx[j] == cutX[i] && ny[j] == cutY[i]) break;
        if (j == n) cut_tile(cutX[i], cutY[i], 0);
    }
    for (j = 0; j < n; j++) {
        for (i = 0; i < nCut; i++) if (nx[j] == cutX[i] && ny[j] == cutY[i]) break;
        if (i == nCut) cut_tile(nx[j], ny[j], 1);
    }
    for (j = 0; j < n; j++) { cutX[j] = nx[j]; cutY[j] = ny[j]; }
    nCut = n;
    /* Haeuser: liegt eines zwischen Kamera und Heldin? (Bodenpunkte zur Kamera hin) */
    for (i = 0; i < nHouse; i++) {
        const House *h = &houses[i];
        int hit = 0;
        for (k = 1; k <= 7 && !hit; k++) {
            int x, y;
            sx = heroX - ((isin(camYaw) * k * 64) >> 12);
            sz = heroZ - ((icos(camYaw) * k * 64) >> 12);
            x = TILE_X(sx); y = TILE_Y(sz);
            if (x >= h->x0 && x <= h->x1 && y >= h->y0 && y <= h->y1) hit = 1;
        }
        houses_semi(i, hit);
    }
}

/* ---- Gruppe ---- */

static void trail_update(void)
{
    int last = (trailHead + TRAIL - 1) % TRAIL;
    long dx = heroX - trailX[last], dz = heroZ - trailZ[last];
    if (dx * dx + dz * dz < 12 * 12) return;
    trailX[trailHead] = heroX; trailZ[trailHead] = heroZ;
    trailHead = (trailHead + 1) % TRAIL;
}

static int strolch_follows(void) { return flag_get(F_STROLCH_GEFUNDEN) && !flag_get(F_STROLCH_DAHEIM); }

static void followers_update(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        Follower *f = &fol[i];
        int back = i == 2 ? (save.nparty) * 6 + 5 : (i + 1) * 6;
        int k = (trailHead + TRAIL * 2 - 1 - back) % TRAIL;
        long dx = trailX[k] - f->x, dz = trailZ[k] - f->z, d = isqrt(dx * dx + dz * dz);
        if (i < 2 && i + 1 >= save.nparty) continue;
        if (i == 2 && !strolch_follows()) continue;
        if (d > 6) {
            long sp = d > 60 ? 9 : d > 30 ? 6 : 3;
            if (sp > d) sp = d;
            f->x += dx * sp / d; f->z += dz * sp / d;
            f->yaw = turn_to(f->yaw, r3d_atan2((int)dx, (int)dz), 240);
            f->mode = sp > 6 ? FA_RUN : FA_WALK;
            f->speed = (int)sp;
        } else { f->mode = FA_STAND; f->speed = 0; }
        if (i < 2) fig_field(&figs[save.party[i + 1]], f->mode, f->speed);
    }
}

/* ---- was vor der Heldin liegt ---- */

static int obj_at_tile(int kind, int x, int y)
{
    int i;
    for (i = 0; i < nObj; i++) if (obj[i].kind == kind && obj[i].on && qo(&obj[i])->x == x && qo(&obj[i])->y == y) return i;
    return -1;
}

static void chest_open(int i);
static void door_use(int i);

/* X: mit wem reden, was untersuchen? */
static void interact(void)
{
    int i, best = -1, fx, fy, k;
    long bd = 0, px, pz;
    long s = isin(heroYaw), c = icos(heroYaw);
    for (i = 0; i < nObj; i++) {
        FObj *o = &obj[i];
        long dx, dz, d, along;
        if (!o->on || o->kind != OB_NPC) continue;
        dx = o->x - heroX; dz = o->z - heroZ;
        if (iabs(dx) > 240 || iabs(dz) > 240) continue;
        d = isqrt(dx * dx + dz * dz);
        along = (dx * s + dz * c) >> 12;                   /* vor der Heldin? */
        if (d > 210 || along * 10 < d * 6) continue;
        if (d > 110) {                                     /* weiter weg nur ueber einen Tresen */
            int mx = TILE_X((heroX + o->x) / 2), my = TILE_Y((heroZ + o->z) / 2);
            if (isWalkable(tile_at(mx, my))) continue;
        }
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    if (best >= 0) { script_start(qo(&obj[best])->b, best); return; }
    /* das Feld vor ihr (und das, auf dem sie steht) */
    for (k = 0; k < 2; k++) {
        px = heroX + ((s * (k ? 0 : 100)) >> 12);
        pz = heroZ + ((c * (k ? 0 : 100)) >> 12);
        fx = TILE_X(px); fy = TILE_Y(pz);
        if ((i = obj_at_tile(OB_CHEST, fx, fy)) >= 0) { chest_open(i); return; }
        if ((i = obj_at_tile(OB_SHRINE, fx, fy)) >= 0) { save.restMap = (u_char)mapNo; save.restX = (u_char)heroTx; save.restY = (u_char)heroTy; script_start(qo(&obj[i])->b, -1); return; }
        if ((i = obj_at_tile(OB_LOOK, fx, fy)) >= 0) { script_start(qo(&obj[i])->a, -1); return; }
        if ((i = obj_at_tile(OB_DOOR, fx, fy)) >= 0) { door_use(i); return; }
    }
}

static void door_use(int i)
{
    const QObj *q = qo(&obj[i]);
    sfx(&sndTuer);
    if (q->a == -1) { box_msg("Die T}r ist verschlossen."); return; }
    if (q->a == -2) { script_start(q->b, -1); return; }
    fieldLock = 1;
    warp_start(q->a, q->b & 255, q->b >> 8, q->c);
}

static void chest_open(int i)
{
    const QObj *q = qo(&obj[i]);
    static char buf[64];
    if (flag_get(q->c)) { box_msg("Die Truhe ist leer."); return; }
    flag_set(q->c, 1);
    obj[i].t = 0;
    buf[0] = 0;
    if (q->a < 0) {
        save.gold += q->b;
        str_num(buf, sizeof buf, q->b);
        str_cat(buf, sizeof buf, " Taler gefunden!");
        sfx(&sndTaler);
    } else {
        inv_add(q->a, q->b);
        str_cat(buf, sizeof buf, items[q->a].name);
        if (q->b > 1) { str_cat(buf, sizeof buf, " *"); str_num(buf, sizeof buf, q->b); }
        str_cat(buf, sizeof buf, " gefunden!");
        sfx(&sndTruhe);
    }
    box_msg(buf);
}

/* Felder, die beim Betreten etwas ausloesen: Ausgaenge und Schritt-Skripte */
static void tile_entered(int x, int y)
{
    int i;
    if ((i = obj_at_tile(OB_WARP, x, y)) >= 0) {
        const QObj *q = qo(&obj[i]);
        if (q->a >= 0) { fieldLock = 1; warp_start(q->a, q->b & 255, q->b >> 8, q->c); }
        return;
    }
    if ((i = obj_at_tile(OB_STEP, x, y)) >= 0) script_start(qo(&obj[i])->a, -1);
}

static void hero_update(void)
{
    long dx, dz;
    int moving = 0;
    if (invulT > 0) invulT--;
    if (!fieldLock && !scActive && pad_dir(&dx, &dz)) {
        int run = pad_held(0, PADRleft), sp = run ? 8 : 5;
        long nx = heroX + ((dx * sp) >> 12), nz = heroZ + ((dz * sp) >> 12);
        heroYaw = turn_to(heroYaw, r3d_atan2((int)dx, (int)dz), 360);
        collide(&nx, &nz, 26);
        /* gegen eine Tuer laufen: hinein */
        {
            int fx = TILE_X(heroX + ((dx * 48) >> 12)), fy = TILE_Y(heroZ + ((dz * 48) >> 12)), i;
            if (tile_at(fx, fy) == 'D' && (i = obj_at_tile(OB_DOOR, fx, fy)) >= 0) { door_use(i); return; }
        }
        moving = nx != heroX || nz != heroZ;
        heroX = nx; heroZ = nz;
        heroMode = moving ? (run ? FA_RUN : FA_WALK) : FA_STAND;
        heroSpeed = sp;
    } else heroMode = FA_STAND;
    fig_field(&figs[0], heroMode, heroSpeed);
    if (TILE_X(heroX) != heroTx || TILE_Y(heroZ) != heroTy) {
        heroTx = TILE_X(heroX); heroTy = TILE_Y(heroZ);
        if (!fieldLock && !scActive) tile_entered(heroTx, heroTy);
    }
    trail_update();
}

static void menu_open(void);

static void field_update(void)
{
    objs_refresh();
    if (!fieldLock && !scActive) {
        if (pad_pressed(0, PADRdown)) interact();
        else if (pad_pressed(0, PADstart)) { menu_open(); return; }
        if (MP->style != ST_INNEN) {
            if (pad_pressed(0, PADL1)) camRot = (camRot + 3) & 3;
            if (pad_pressed(0, PADR1)) camRot = (camRot + 1) & 3;
        }
    }
    hero_update();
    followers_update();
    objs_update();
    camera_update();
    cutaway_update();
    if ((frame & 1) == 0) water_update();
    warp_update();
    if (!warpPending && !scActive && battlePending < 0) fieldLock = 0;
}

/* ================================================================== Skripte (aus world.h) */

/* Befehle, wie sie quest-world.js schreibt */
enum { OP_END, OP_SAY, OP_ASK, OP_JMP, OP_JF, OP_SET, OP_CLR, OP_QUEST, OP_GIVE, OP_TAKE, OP_GOLD, OP_JOIN,
       OP_FIGHT, OP_SHOP, OP_REST, OP_SAVE, OP_HEAL, OP_WARP, OP_SOUND, OP_WAIT, OP_FADE, OP_RELOAD, OP_MUSIC,
       OP_ENDING, OP_INN, OP_TURN, OP_CALL };
enum { SC_RUN, SC_SAY, SC_ASK, SC_WAIT, SC_FADE, SC_WARP, SC_SHOP, SC_FIGHT, SC_INN };

static int scPc, scState, scT, scStack[4], scSp, scNpc = -1;
static int innStep;

/* Seite im Textkasten: Sprecher (-1 = Erzaehler) und Text */
static const char *boxText;
static char  boxBuf[128];
static int   boxSpeaker, boxShown, boxLen;
static int   textFast;

/* Auswahl: Frage im Kasten, Antworten rechts daneben; Ziel -1.. = eigene Aktionen */
static const char *askQ, *askOpt[4];
static int askN, askCursor, askTarget[4];
enum { ASK_SAVE_YES = -10, ASK_SAVE_NO = -11 };

/* Hinweis oben, wenn sich das Wanderbuch aendert */
static char toast[48];
static int  toastT;

static int fightResult;                 /* 1 gewonnen, 0 verloren, 2 geflohen */
static int endingPending;

static void box_page(int speaker, const char *s)
{
    boxSpeaker = speaker;
    boxText = s;
    boxShown = 0;
    boxLen = str_len(s);
    scState = SC_SAY;
}

static void box_c(const char *s)
{
    int i;
    for (i = 0; s[i] && i < (int)sizeof boxBuf - 1; i++) boxBuf[i] = s[i];
    boxBuf[i] = 0;
    box_page(-1, boxBuf);
}

/* kurze Meldung ausserhalb eines Skripts (Truhe, Tuer): wie ein Skript mit einer Seite */
static void box_msg(const char *s)
{
    scActive = 1;
    scPc = -1;
    scSp = 0;
    box_c(s);
}

static void script_start(int s, int npcObj)
{
    scActive = 1;
    scPc = scriptAt[s];
    scSp = 0;
    scState = SC_RUN;
    scNpc = npcObj;
    talkObj = npcObj;
}

static void script_end(void)
{
    scActive = 0;
    scState = SC_RUN;
    talkObj = -1;
    scNpc = -1;
    if (endingPending) { endingPending = 0; state = S_ENDING; stateT = 0; }
}

static void ask_internal(const char *q, const char *a, int ta, const char *b, int tb)
{
    askQ = q; askN = 2; askCursor = 0;
    askOpt[0] = a; askTarget[0] = ta;
    askOpt[1] = b; askTarget[1] = tb;
    scState = SC_ASK;
}

static int cmp_ok(int cmp, int a, int b)
{
    switch (cmp) {
    case 0: return a == b;
    case 1: return a != b;
    case 2: return a < b;
    case 3: return a <= b;
    case 4: return a > b;
    }
    return a >= b;
}

static int cond_word(int w0, int w1)
{
    int type = w0 >> 12, cmp = (w0 >> 9) & 7, a = w0 & 511;
    switch (type) {
    case 0: return flag_get(a) == w1;
    case 1: return cmp_ok(cmp, save.quest[a], w1);
    case 2: return cmp_ok(cmp, save.inv[a], w1);
    case 3: return cmp_ok(cmp, (int)(save.gold > 30000 ? 30000 : save.gold), w1);
    case 4: return in_party(a) == w1;
    }
    return 0;
}

static void do_save(void)
{
    int r;
    save.map = (u_char)mapNo;
    save.px = (u_char)heroTx; save.py = (u_char)heroTy; save.dir = (u_char)(((heroYaw + 512) >> 10) & 3);
    save.restMap = save.map; save.restX = save.px; save.restY = save.py; save.restDir = save.dir;
    r = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    if (r == CARD_OK) { hasSave = 1; sfx(&sndSelect); box_c("Gespeichert."); }
    else { sfx(&sndDeny); box_c(card_message(r)); }
}

static void quest_set(int q, int v)
{
    if (save.quest[q] == v) return;
    save.quest[q] = (u_char)v;
    toast[0] = 0;
    str_cat(toast, sizeof toast, v >= quests[q].steps ? "Erledigt: " : "Wanderbuch: ");
    str_cat(toast, sizeof toast, quests[q].name);
    toastT = 150;
    sfx(&sndQuest);
}

static void party_join(int h)
{
    Stats s;
    if (in_party(h)) return;
    save.party[save.nparty++] = (u_char)h;
    save.hero[h].joined = 1;
    hero_stats(h, &s);
    save.hero[h].hp = s.mhp; save.hero[h].mp = s.mmp;
    fol[save.nparty - 2].x = heroX; fol[save.nparty - 2].z = heroZ;
    sfx(&sndStufe);
    boxBuf[0] = 0;
    str_cat(boxBuf, sizeof boxBuf, heroDefs[h].name);
    str_cat(boxBuf, sizeof boxBuf, " geh|rt jetzt zur Gruppe.");
    box_page(-1, boxBuf);
}

static void shop_open(int s);
static void battle_start(int form, int scripted);

/* Befehle ausfuehren, bis einer warten muss */
static void script_run(void)
{
    int guard = 0;
    while (scState == SC_RUN && guard++ < 400) {
        const u_short *c;
        if (scPc < 0) { script_end(); return; }
        c = &scriptCode[scPc];
        switch (c[0]) {
        case OP_END:
            if (scSp > 0) { scPc = scStack[--scSp]; break; }
            script_end();
            return;
        case OP_SAY:
            scPc += 3;
            box_page((int)c[1] - 1, texts[c[2]]);
            break;
        case OP_ASK: {
            int i;
            askQ = texts[c[1]];
            askN = c[2];
            for (i = 0; i < askN; i++) { askOpt[i] = texts[c[3 + i * 2]]; askTarget[i] = c[4 + i * 2]; }
            askCursor = 0;
            scPc += 3 + askN * 2;
            scState = SC_ASK;
            break;
        }
        case OP_JMP: scPc = c[1]; break;
        case OP_JF: {
            int n = c[1], i, ok = 1;
            for (i = 0; i < n; i++) if (!cond_word(c[2 + i * 2], c[3 + i * 2])) ok = 0;
            scPc = ok ? scPc + 3 + n * 2 : c[2 + n * 2];
            break;
        }
        case OP_SET: flag_set(c[1], 1); scPc += 2; break;
        case OP_CLR: flag_set(c[1], 0); scPc += 2; break;
        case OP_QUEST: quest_set(c[1], c[2]); scPc += 3; break;
        case OP_GIVE:
            inv_add(c[1], c[2]);
            scPc += 3;
            sfx(items[c[1]].kind == IK_KEY ? &sndQuest : &sndTruhe);
            boxBuf[0] = 0;
            str_cat(boxBuf, sizeof boxBuf, items[c[1]].name);
            if (c[2] > 1) { str_cat(boxBuf, sizeof boxBuf, " *"); str_num(boxBuf, sizeof boxBuf, c[2]); }
            str_cat(boxBuf, sizeof boxBuf, " erhalten.");
            box_page(-1, boxBuf);
            break;
        case OP_TAKE: inv_add(c[1], -(int)c[2]); scPc += 3; break;
        case OP_GOLD: {
            int v = (short)c[1];
            save.gold += v;
            if (save.gold < 0) save.gold = 0;
            scPc += 2;
            if (v > 0) {
                sfx(&sndTaler);
                boxBuf[0] = 0;
                str_num(boxBuf, sizeof boxBuf, v);
                str_cat(boxBuf, sizeof boxBuf, " Taler erhalten.");
                box_page(-1, boxBuf);
            }
            break;
        }
        case OP_JOIN: scPc += 2; party_join(c[1]); break;
        case OP_FIGHT: scPc += 2; scState = SC_FIGHT; battle_start(c[1], 1); return;
        case OP_SHOP: scPc += 2; scState = SC_SHOP; shop_open(c[1]); return;
        case OP_REST: case OP_HEAL: party_heal(1); scPc += 1; break;
        case OP_SAVE: scPc += 1; do_save(); break;
        case OP_WARP: {
            int v = c[2];
            scPc += 3;
            warp_start(c[1], v & 255, (v >> 8) & 63, v >> 14);
            scState = SC_WARP;
            break;
        }
        case OP_SOUND: sfx(scriptSfx[c[1]]); scPc += 2; break;
        case OP_WAIT: scT = c[1]; scPc += 2; scState = SC_WAIT; break;
        case OP_FADE: fadeGoal = c[1] ? 0 : 255; scPc += 2; scState = SC_FADE; break;
        case OP_RELOAD: map_reload(); scPc += 1; break;
        case OP_MUSIC: music_to(c[1] == 255 ? MP->music : c[1]); scPc += 2; break;
        case OP_ENDING: scPc += 1; endingPending = 1; break;
        case OP_INN:
            scPc += 2;
            if (save.gold < (long)c[1]) { sfx(&sndDeny); box_c("Daf}r reicht dein Geld nicht."); break; }
            save.gold -= c[1];
            sfx(&sndTaler);
            innStep = 0;
            scState = SC_INN;
            break;
        case OP_TURN: {
            int i;
            for (i = 0; i < nObj; i++) if (obj[i].kind == OB_NPC && qo(&obj[i])->a == c[1]) obj[i].homeYaw = obj[i].yaw = (short)(c[2] * 1024);
            scPc += 3;
            break;
        }
        case OP_CALL:
            if (scSp < 4) scStack[scSp++] = scPc + 2;
            scPc = scriptAt[c[1]];
            break;
        default:
            script_end();
            return;
        }
    }
}

static void script_update(void)
{
    if (!scActive) return;
    switch (scState) {
    case SC_RUN: script_run(); break;
    case SC_SAY:
        if (boxShown < boxLen) {
            int step = textFast || pad_held(0, PADRdown) ? 3 : 1;
            boxShown += step;
            if ((frame & 3) == 0 && boxText[boxShown < boxLen ? boxShown : boxLen - 1] != ' ') sound_fx(&sndText, 0x1400);
            if (boxShown > boxLen) boxShown = boxLen;
            if (pad_pressed(0, PADRdown) && boxShown > 2) boxShown = boxLen;
        } else if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright)) {
            sfx(&sndMove);
            scState = SC_RUN;
            script_run();
        }
        break;
    case SC_ASK:
        if (pad_repeat(0, PADLup)) { askCursor = (askCursor + askN - 1) % askN; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { askCursor = (askCursor + 1) % askN; sfx(&sndMove); }
        if (pad_pressed(0, PADRright)) askCursor = askN - 1;
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright)) {
            int t = askTarget[askCursor];
            sfx(&sndSelect);
            scState = SC_RUN;
            if (t == ASK_SAVE_YES) do_save();
            else if (t == ASK_SAVE_NO) { }
            else scPc = t;
            if (scState == SC_RUN) script_run();
        }
        break;
    case SC_WAIT:
        if (--scT <= 0) { scState = SC_RUN; script_run(); }
        break;
    case SC_FADE:
        if (fade_done()) { scState = SC_RUN; script_run(); }
        break;
    case SC_WARP:
        if (!warpPending) { scState = SC_RUN; script_run(); }
        break;
    case SC_INN:
        /* abblenden, schlafen, aufblenden, fragen */
        if (innStep == 0) { fadeGoal = 255; innStep = 1; }
        else if (innStep == 1 && fade_done()) { party_heal(1); sfx(&sndHeilung); scT = 70; innStep = 2; }
        else if (innStep == 2 && --scT <= 0) { fadeGoal = 0; innStep = 3; }
        else if (innStep == 3 && fade_done()) ask_internal("Gut geschlafen! Spielstand speichern?", "Ja", ASK_SAVE_YES, "Nein", ASK_SAVE_NO);
        break;
    }
}

/* ---- Textkasten und Auswahl zeichnen ---- */

static void draw_box(void)
{
    int x = 8, y = 172, w = 304, h = 60, tx = 18, z = LZ(0);
    if (!scActive) return;
    if (scState == SC_SAY || scState == SC_ASK) {
        const char *s = scState == SC_SAY ? boxText : askQ;
        int n = scState == SC_SAY ? boxShown : -1;
        win(x, y, w, h, 0);
        if (scState == SC_SAY && boxSpeaker >= 0) {
            const Speaker *sp = &speakers[boxSpeaker];
            int nw = txt_width(sp->name) + 16;
            win(x + 8, y - 13, nw, 15, 0);
            txt_draw(x + 16, y - 11, sp->name, TC_GOLD, z);
            if (sp->portrait >= 0) { portrait(sp->portrait, x + 10, y + 14, 0); tx = 52; }
        }
        txt_draw_n(x + tx, y + 10, s, n, TC_WHITE, z);
        if (scState == SC_SAY && boxShown >= boxLen && (frame & 16)) txt_draw(x + w - 14, y + h - 14, "`", TC_GOLD, z);
    }
    if (scState == SC_ASK) {
        int i, ow = 0, bx, by, bh;
        for (i = 0; i < askN; i++) { int tw = txt_width(askOpt[i]); if (tw > ow) ow = tw; }
        ow += 28;
        bh = askN * 14 + 10;
        bx = x + w - ow;
        by = y - bh - 4;
        win(bx, by, ow, bh, 0);
        for (i = 0; i < askN; i++) {
            if (i == askCursor) { win_bar(bx + 4, by + 6 + i * 14, ow - 8, 0); txt_draw(bx + 7, by + 6 + i * 14, ">", TC_GOLD, z); }
            txt_draw(bx + 18, by + 6 + i * 14, askOpt[i], i == askCursor ? TC_GOLD : TC_WHITE, z);
        }
    }
}

static void draw_toast(void)
{
    int w;
    if (toastT <= 0) return;
    toastT--;
    w = txt_width(toast) + 24;
    win(160 - w / 2, 10, w, 18, 1);
    txt_center(160, 13, toast, TC_GOLD, LZ(1));
}

/* ================================================================== Menue (START) und Laden */

enum { MN_MAIN, MN_ITEMS, MN_ITEMTGT, MN_EQUIP, MN_EQLIST, MN_STATUS, MN_QUESTS, MN_OPTIONS };
static int mnPage, mnCursor, mnSub, mnHero, mnScroll, mnList[QW_ITEMS + 1], mnCount, mnItem, mnMsgT;
static const char *mnMsg;
static int tempo;                       /* Kampftempo 0 normal, 1 schnell */

static const char *const mainEntries[6] = { "Gegenst{nde", "Ausr}stung", "Gruppe", "Wanderbuch", "Optionen", "Zur}ck" };
static const char *const slotNames[3] = { "Waffe", "Kleidung", "Talisman" };

/* Erfahrung, ab der Stufe level + 1 erreicht ist */
static int xp_total(int level)
{
    int k, t = 0;
    for (k = 1; k <= level; k++) t += xp_next(k);
    return t;
}

static void menu_open(void)
{
    sfx(&sndSelect);
    state = S_MENU; stateT = 0;
    mnPage = MN_MAIN; mnCursor = 0; mnHero = 0; mnMsgT = 0;
}

static void menu_msg(const char *s) { mnMsg = s; mnMsgT = 90; }

static void list_items(void)
{
    int i;
    mnCount = 0;
    for (i = 0; i < QW_ITEMS; i++) if (save.inv[i]) mnList[mnCount++] = i;
}

/* Kandidaten fuer einen Ausruestungsplatz: passende Dinge aus dem Beutel, dazu "ablegen" */
static void list_equip(int h, int slot)
{
    int i;
    mnCount = 0;
    for (i = 0; i < QW_ITEMS; i++)
        if (save.inv[i] && items[i].kind == IK_EQUIP && items[i].slot == slot && (items[i].who >> h & 1)) mnList[mnCount++] = i;
    mnList[mnCount++] = -1;
}

static void equip_set(int h, int slot, int it)
{
    int old = save.hero[h].equip[slot];
    Stats s;
    if (old >= 0) inv_add(old, 1);
    if (it >= 0) inv_add(it, -1);
    save.hero[h].equip[slot] = (signed char)it;
    hero_stats(h, &s);
    if (save.hero[h].hp > s.mhp) save.hero[h].hp = s.mhp;
    if (save.hero[h].mp > s.mmp) save.hero[h].mp = s.mmp;
}

/* Gegenstand auf der Karte benutzen (nur Heilendes) */
static int item_use_field(int it, int h)
{
    const Skill *s;
    HeroSave *hs = &save.hero[h];
    Stats st;
    int k, used = 0;
    if (items[it].use < 0) return 0;
    s = &skills[(int)items[it].use];
    for (k = 0; k < HEROES; k++) {
        HeroSave *o = &save.hero[k];
        if (s->target == TG_ALLIES ? !in_party(k) : k != h) continue;
        hero_stats(k, &st);
        switch (s->kind) {
        case AK_HEAL:
            if (o->hp <= 0 || o->hp >= st.mhp) break;
            o->hp = (short)clampi(o->hp + s->power, 0, st.mhp); used = 1;
            break;
        case AK_MP:
            if (o->hp <= 0 || o->mp >= st.mmp) break;
            o->mp = (short)clampi(o->mp + s->power, 0, st.mmp); used = 1;
            break;
        case AK_REVIVE:
            if (o->hp > 0) break;
            o->hp = (short)((st.mhp * s->power) / 100); used = 1;
            break;
        }
    }
    (void)hs;
    if (used) { inv_add(it, -1); sfx(&sndHeilung); }
    return used;
}

static void menu_update(void)
{
    int up = pad_repeat(0, PADLup), down = pad_repeat(0, PADLdown), ok = pad_pressed(0, PADRdown), back = pad_pressed(0, PADRright);
    int left = pad_repeat(0, PADLleft), right = pad_repeat(0, PADLright);
    if (mnMsgT > 0) mnMsgT--;
    switch (mnPage) {
    case MN_MAIN:
        if (up) { mnCursor = (mnCursor + 5) % 6; sfx(&sndMove); }
        if (down) { mnCursor = (mnCursor + 1) % 6; sfx(&sndMove); }
        if (back || pad_pressed(0, PADstart) || (ok && mnCursor == 5)) { sfx(&sndBack); state = S_FIELD; return; }
        if (ok) {
            sfx(&sndSelect);
            mnSub = 0; mnScroll = 0; mnHero = 0;
            if (mnCursor == 0) { list_items(); mnPage = MN_ITEMS; }
            if (mnCursor == 1) mnPage = MN_EQUIP;
            if (mnCursor == 2) mnPage = MN_STATUS;
            if (mnCursor == 3) mnPage = MN_QUESTS;
            if (mnCursor == 4) mnPage = MN_OPTIONS;
        }
        break;
    case MN_ITEMS:
        if (back) { sfx(&sndBack); mnPage = MN_MAIN; break; }
        if (!mnCount) break;
        if (up) { mnSub = (mnSub + mnCount - 1) % mnCount; sfx(&sndMove); }
        if (down) { mnSub = (mnSub + 1) % mnCount; sfx(&sndMove); }
        if (mnSub < mnScroll) mnScroll = mnSub;
        if (mnSub >= mnScroll + 9) mnScroll = mnSub - 8;
        if (ok) {
            int it = mnList[mnSub];
            if (items[it].kind != IK_USE || items[it].use < 0 || skills[(int)items[it].use].kind == AK_MAGIC) {
                sfx(&sndDeny);
                menu_msg(items[it].kind == IK_KEY ? "Das brauchst du noch." : items[it].kind == IK_EQUIP ? "Anlegen unter Ausr}stung." : "Das hilft nur im Kampf.");
            } else { sfx(&sndSelect); mnItem = it; mnHero = 0; mnPage = MN_ITEMTGT; }
        }
        break;
    case MN_ITEMTGT:
        if (back) { sfx(&sndBack); mnPage = MN_ITEMS; break; }
        if (up) { mnHero = (mnHero + save.nparty - 1) % save.nparty; sfx(&sndMove); }
        if (down) { mnHero = (mnHero + 1) % save.nparty; sfx(&sndMove); }
        if (ok) {
            if (!item_use_field(mnItem, save.party[mnHero])) { sfx(&sndDeny); menu_msg("Das hilft gerade nicht."); }
            else if (!save.inv[mnItem]) { list_items(); if (mnSub >= mnCount) mnSub = mnCount - 1; if (mnSub < 0) mnSub = 0; mnPage = MN_ITEMS; }
        }
        break;
    case MN_EQUIP:
        if (back) { sfx(&sndBack); mnPage = MN_MAIN; break; }
        if (left) { mnHero = (mnHero + save.nparty - 1) % save.nparty; sfx(&sndMove); }
        if (right) { mnHero = (mnHero + 1) % save.nparty; sfx(&sndMove); }
        if (up) { mnSub = (mnSub + 2) % 3; sfx(&sndMove); }
        if (down) { mnSub = (mnSub + 1) % 3; sfx(&sndMove); }
        if (ok) { sfx(&sndSelect); list_equip(save.party[mnHero], mnSub); mnItem = 0; mnPage = MN_EQLIST; }
        break;
    case MN_EQLIST:
        if (back) { sfx(&sndBack); mnPage = MN_EQUIP; break; }
        if (up) { mnItem = (mnItem + mnCount - 1) % mnCount; sfx(&sndMove); }
        if (down) { mnItem = (mnItem + 1) % mnCount; sfx(&sndMove); }
        if (ok) { sfx(&sndSelect); equip_set(save.party[mnHero], mnSub, mnList[mnItem]); mnPage = MN_EQUIP; }
        break;
    case MN_STATUS:
        if (back || ok) { sfx(&sndBack); mnPage = MN_MAIN; break; }
        if (left || up) { mnHero = (mnHero + save.nparty - 1) % save.nparty; sfx(&sndMove); }
        if (right || down) { mnHero = (mnHero + 1) % save.nparty; sfx(&sndMove); }
        break;
    case MN_QUESTS: {
        int i, n = 0;
        for (i = 0; i < QW_QUESTS; i++) if (save.quest[i]) n++;
        if (back) { sfx(&sndBack); mnPage = MN_MAIN; break; }
        if (n && up) { mnSub = (mnSub + n - 1) % n; sfx(&sndMove); }
        if (n && down) { mnSub = (mnSub + 1) % n; sfx(&sndMove); }
        break;
    }
    case MN_OPTIONS:
        if (back) { sfx(&sndBack); save.tempo = (u_char)(tempo | textFast << 1); mnPage = MN_MAIN; break; }
        if (up || down) { mnSub ^= 1; sfx(&sndMove); }
        if (left || right || ok) {
            sfx(&sndMove);
            if (mnSub == 0) tempo ^= 1; else textFast ^= 1;
        }
        break;
    }
}

/* ---- zeichnen ---- */

static void bar(int x, int y, int w, int v, int m, int r, int g, int b, int z)
{
    hud_bar(x, y, w, 3, v, m > 0 ? m : 1, (u_char)r, (u_char)g, (u_char)b, z);
}

/* eine Zeile der Gruppe: Bild, Name, Stufe, LP und KP */
static void party_row(int h, int x, int y, int layer, int hi)
{
    const HeroSave *hs = &save.hero[h];
    Stats s;
    char b[24];
    int z = LZ(layer);
    hero_stats(h, &s);
    portrait(h, x, y, layer);
    txt_draw(x + 40, y, heroDefs[h].name, hi ? TC_GOLD : TC_WHITE, z);
    b[0] = 0; str_cat(b, sizeof b, "Stufe "); str_num(b, sizeof b, hs->level);
    txt_right(x + 168, y, b, TC_DIM, z);
    txt_draw(x + 40, y + 12, "LP", TC_DIM, z);
    b[0] = 0; str_num(b, sizeof b, hs->hp); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, s.mhp);
    txt_right(x + 110, y + 12, b, hs->hp <= 0 ? TC_RED : TC_WHITE, z);
    bar(x + 56, y + 24, 54, hs->hp, s.mhp, 110, 220, 90, z + 1);
    txt_draw(x + 118, y + 12, "KP", TC_DIM, z);
    b[0] = 0; str_num(b, sizeof b, hs->mp);
    txt_right(x + 168, y + 12, b, TC_WHITE, z);
    bar(x + 134, y + 24, 34, hs->mp, s.mmp, 90, 150, 255, z + 1);
}

static void stat_line(int x, int y, const char *name, int v, int nv, int z)
{
    txt_draw(x, y, name, TC_DIM, z);
    txt_num(x + 62, y, v, TC_WHITE, z);
    if (nv != v) {
        txt_draw(x + 68, y, ">", TC_DIM, z);
        txt_num(x + 96, y, nv, nv > v ? TC_GREEN : TC_RED, z);
    }
}

static void draw_menu(void)
{
    int i, z0 = LZ(0), z1 = LZ(1);
    char b[40];
    /* links die Gruppe, rechts die Eintraege, unten Taler und Ort */
    if (mnPage == MN_MAIN || mnPage == MN_ITEMTGT) {
        win(8, 8, 200, 20 + save.nparty * 44, 1);
        for (i = 0; i < save.nparty; i++) {
            if (mnPage == MN_ITEMTGT && i == mnHero) win_bar(12, 16 + i * 44, 192, 1);
            party_row(save.party[i], 16, 16 + i * 44, 1, mnPage == MN_ITEMTGT && i == mnHero);
        }
    }
    if (mnPage == MN_MAIN) {
        win(216, 8, 96, 92, 1);
        for (i = 0; i < 6; i++) {
            if (i == mnCursor) win_bar(220, 16 + i * 13, 88, 1);
            txt_draw(228, 16 + i * 13, mainEntries[i], i == mnCursor ? TC_GOLD : TC_WHITE, z1);
        }
        win(216, 184, 96, 48, 1);
        icon8(I8_COIN, 224, 194, z1 + 1);
        txt_num(302, 192, save.gold, TC_WHITE, z1);
        b[0] = 0;
        str_num(b, sizeof b, save.frames / 216000); str_cat(b, sizeof b, ":");
        if ((save.frames / 3600) % 60 < 10) str_cat(b, sizeof b, "0");
        str_num(b, sizeof b, (save.frames / 3600) % 60);
        txt_draw(224, 206, "Zeit", TC_DIM, z1);
        txt_right(302, 206, b, TC_WHITE, z1);
        txt_center(264, 218, MP->name, TC_DIM, z1);
        return;
    }
    if (mnPage == MN_ITEMS || mnPage == MN_ITEMTGT) {
        int layer = mnPage == MN_ITEMS ? 1 : 2, z = LZ(layer);
        int x = mnPage == MN_ITEMS ? 8 : 112;
        win(x, 8, 200, 136, layer);
        txt_draw(x + 8, 12, "Gegenst{nde", TC_GOLD, z);
        if (!mnCount) txt_draw(x + 12, 30, "Der Beutel ist leer.", TC_DIM, z);
        for (i = mnScroll; i < mnCount && i < mnScroll + 9; i++) {
            int it = mnList[i], y = 28 + (i - mnScroll) * 12;
            int ic = items[it].kind == IK_KEY ? I8_KEY : items[it].kind == IK_EQUIP ? (items[it].slot == 0 ? I8_WEAPON : items[it].slot == 1 ? I8_CLOTHES : I8_CHARM) : items[it].use == SK_WEGERICH ? I8_HERB : I8_POTION;
            if (i == mnSub) win_bar(x + 4, y, 192, layer);
            icon8(ic, x + 8, y + 2, z + 1);
            txt_draw(x + 20, y, items[it].name, i == mnSub ? TC_GOLD : TC_WHITE, z);
            b[0] = 0; str_cat(b, sizeof b, "*"); str_num(b, sizeof b, save.inv[it]);
            txt_right(x + 192, y, b, TC_DIM, z);
        }
        if (mnCount > 9) txt_draw(x + 188, 132, mnScroll + 9 < mnCount ? "`" : "^", TC_DIM, z);
        if (mnCount) { win(8, 196, 304, 36, 1); txt_draw(16, 202, items[mnList[mnSub]].desc, TC_WHITE, z1); }
        if (mnPage == MN_ITEMTGT) {
            win(8, 152, 100, 20, 0);
            txt_draw(14, 156, "F}r wen?", TC_GOLD, z0);
        }
    }
    if (mnPage == MN_EQUIP || mnPage == MN_EQLIST) {
        int h = save.party[mnHero];
        Stats s, n;
        win(8, 8, 304, 108, 1);
        portrait(h, 16, 16, 1);
        txt_draw(56, 16, heroDefs[h].name, TC_GOLD, z1);
        txt_draw(56, 28, heroDefs[h].job, TC_DIM, z1);
        if (save.nparty > 1) txt_right(304, 16, "< >", TC_DIM, z1);
        for (i = 0; i < 3; i++) {
            int it = save.hero[h].equip[i], y = 56 + i * 16;
            if (i == mnSub) win_bar(12, y, 160, 1);
            txt_draw(18, y, slotNames[i], TC_DIM, z1);
            txt_draw(80, y, it >= 0 ? items[it].name : "-", i == mnSub ? TC_GOLD : TC_WHITE, z1);
        }
        hero_stats(h, &s);
        n = s;
        if (mnPage == MN_EQLIST) {
            signed char keep = save.hero[h].equip[mnSub];
            int it = mnList[mnItem];
            save.hero[h].equip[mnSub] = (signed char)it;
            hero_stats(h, &n);
            save.hero[h].equip[mnSub] = keep;
        }
        stat_line(192, 44, "Angriff", s.atk, n.atk, z1);
        stat_line(192, 56, "Abwehr", s.def, n.def, z1);
        stat_line(192, 68, "Kr{uter", s.mag, n.mag, z1);
        stat_line(192, 80, "Tempo", s.spd, n.spd, z1);
        if (mnPage == MN_EQLIST) {
            win(8, 124, 304, 14 + mnCount * 12, 2);
            for (i = 0; i < mnCount; i++) {
                int it = mnList[i], y = 130 + i * 12;
                if (i == mnItem) win_bar(12, y, 296, 2);
                txt_draw(20, y, it >= 0 ? items[it].name : "(ablegen)", i == mnItem ? TC_GOLD : TC_WHITE, LZ(2));
                if (it >= 0) { b[0] = 0; str_cat(b, sizeof b, "*"); str_num(b, sizeof b, save.inv[it]); txt_right(300, y, b, TC_DIM, LZ(2)); }
            }
            if (mnList[mnItem] >= 0) { win(8, 204, 304, 28, 1); txt_draw(16, 208, items[mnList[mnItem]].desc, TC_WHITE, z1); }
        }
    }
    if (mnPage == MN_STATUS) {
        int h = save.party[mnHero], k, y;
        const HeroSave *hs = &save.hero[h];
        Stats s;
        hero_stats(h, &s);
        win(8, 8, 304, 224, 1);
        portrait(h, 18, 18, 1);
        txt_draw(60, 18, heroDefs[h].name, TC_GOLD, z1);
        txt_draw(60, 30, heroDefs[h].job, TC_DIM, z1);
        if (save.nparty > 1) txt_right(302, 18, "< >", TC_DIM, z1);
        b[0] = 0; str_cat(b, sizeof b, "Stufe "); str_num(b, sizeof b, hs->level);
        txt_draw(60, 42, b, TC_WHITE, z1);
        b[0] = 0; str_cat(b, sizeof b, "EP "); str_num(b, sizeof b, hs->xp);
        if (hs->level < MAX_LEVEL) { str_cat(b, sizeof b, " / "); str_num(b, sizeof b, xp_total(hs->level)); }
        txt_draw(160, 42, b, TC_DIM, z1);
        b[0] = 0; str_cat(b, sizeof b, "LP "); str_num(b, sizeof b, hs->hp); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, s.mhp);
        txt_draw(20, 62, b, TC_WHITE, z1);
        b[0] = 0; str_cat(b, sizeof b, "KP "); str_num(b, sizeof b, hs->mp); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, s.mmp);
        txt_draw(110, 62, b, TC_WHITE, z1);
        stat_line(20, 80, "Angriff", s.atk, s.atk, z1);
        stat_line(20, 92, "Abwehr", s.def, s.def, z1);
        stat_line(20, 104, "Kr{uter", s.mag, s.mag, z1);
        stat_line(20, 116, "Tempo", s.spd, s.spd, z1);
        for (k = 0; k < 3; k++) {
            int it = hs->equip[k];
            txt_draw(120, 80 + k * 12, slotNames[k], TC_DIM, z1);
            txt_draw(182, 80 + k * 12, it >= 0 ? items[it].name : "-", TC_WHITE, z1);
        }
        txt_draw(20, 138, heroDefs[h].menu, TC_GOLD, z1);
        y = 152;
        for (k = 0; k < 6; k++) {
            int sk = heroDefs[h].skills[k];
            if (sk < 0) continue;
            if (!hero_knows(h, sk)) continue;
            txt_draw(24, y, skills[sk].name, TC_WHITE, z1);
            b[0] = 0; str_num(b, sizeof b, skills[sk].mp); str_cat(b, sizeof b, " KP");
            txt_right(134, y, b, TC_DIM, z1);
            txt_draw(144, y, skills[sk].desc, TC_DIM, z1);
            y += 12;
        }
    }
    if (mnPage == MN_QUESTS) {
        int n = 0, sel = -1, y = 28;
        win(8, 8, 304, 224, 1);
        txt_draw(16, 12, "Wanderbuch", TC_GOLD, z1);
        for (i = 0; i < QW_QUESTS; i++) {
            int done;
            if (!save.quest[i]) continue;
            done = save.quest[i] >= quests[i].steps;
            if (n == mnSub) { win_bar(12, y, 296, 1); sel = i; }
            txt_draw(18, y, done ? " " : "#", TC_GOLD, z1);
            txt_draw(28, y, quests[i].name, n == mnSub ? TC_GOLD : done ? TC_DIM : TC_WHITE, z1);
            if (done) txt_right(304, y, "erledigt", TC_DIM, z1);
            y += 12; n++;
        }
        if (!n) txt_draw(18, 30, "Noch keine Eintr{ge.", TC_DIM, z1);
        if (sel >= 0) {
            int st = save.quest[sel];
            if (st > quests[sel].steps) st = quests[sel].steps;
            win(16, 150, 288, 74, 0);
            txt_draw(26, 156, texts[questText[quests[sel].first + st - 1]], TC_WHITE, z0);
        }
    }
    if (mnPage == MN_OPTIONS) {
        win(60, 60, 200, 64, 1);
        txt_draw(68, 64, "Optionen", TC_GOLD, z1);
        for (i = 0; i < 2; i++) {
            int y = 84 + i * 14;
            if (i == mnSub) win_bar(64, y, 192, 1);
            txt_draw(72, y, i ? "Text" : "Kampftempo", i == mnSub ? TC_GOLD : TC_WHITE, z1);
            txt_right(248, y, (i ? textFast : tempo) ? "< schnell >" : "< normal >", TC_WHITE, z1);
        }
    }
    if (mnMsgT > 0 && mnMsg) {
        int w = txt_width(mnMsg) + 20;
        win(160 - w / 2, 150, w, 20, 0);
        txt_center(160, 154, mnMsg, TC_WHITE, z0);
    }
}

/* ---- Laden ---- */

static int shopNo, shopMode, shopCursor, shopList[QW_ITEMS], shopCount, shopScroll;   /* shopMode: 0 Auswahl, 1 kaufen, 2 verkaufen */

static void shop_open(int s)
{
    shopNo = s; shopMode = 0; shopCursor = 0; shopScroll = 0;
    state = S_SHOP; stateT = 0;
}

static void shop_list_sell(void)
{
    int i;
    shopCount = 0;
    for (i = 0; i < QW_ITEMS; i++) if (save.inv[i] && items[i].kind != IK_KEY && items[i].price > 0) shopList[shopCount++] = i;
}

static void shop_update(void)
{
    const ShopDef *sh = &shops[shopNo];
    int up = pad_repeat(0, PADLup), down = pad_repeat(0, PADLdown), ok = pad_pressed(0, PADRdown), back = pad_pressed(0, PADRright);
    if (mnMsgT > 0) mnMsgT--;
    if (shopMode == 0) {
        if (up || down) { shopCursor = (shopCursor + (up ? 2 : 1)) % 3; sfx(&sndMove); }
        if (back || (ok && shopCursor == 2)) { sfx(&sndBack); state = S_FIELD; scState = SC_RUN; return; }
        if (ok) {
            sfx(&sndSelect);
            shopMode = shopCursor + 1;
            if (shopMode == 1) { shopCount = sh->count; for (shopCursor = 0; shopCursor < sh->count; shopCursor++) shopList[shopCursor] = sh->items[shopCursor]; }
            else shop_list_sell();
            shopCursor = 0; shopScroll = 0;
        }
        return;
    }
    if (back) { sfx(&sndBack); shopCursor = shopMode - 1; shopMode = 0; return; }
    if (!shopCount) return;
    if (up) { shopCursor = (shopCursor + shopCount - 1) % shopCount; sfx(&sndMove); }
    if (down) { shopCursor = (shopCursor + 1) % shopCount; sfx(&sndMove); }
    if (shopCursor < shopScroll) shopScroll = shopCursor;
    if (shopCursor >= shopScroll + 8) shopScroll = shopCursor - 7;
    if (ok) {
        int it = shopList[shopCursor];
        if (shopMode == 1) {
            if (save.gold < items[it].price) { sfx(&sndDeny); menu_msg("Nicht genug Taler."); }
            else if (save.inv[it] >= 99) sfx(&sndDeny);
            else { save.gold -= items[it].price; inv_add(it, 1); sfx(&sndTaler); }
        } else {
            save.gold += items[it].price / 2;
            inv_add(it, -1);
            sfx(&sndTaler);
            if (!save.inv[it]) { shop_list_sell(); if (shopCursor >= shopCount) shopCursor = shopCount - 1; if (shopCursor < 0) shopCursor = 0; }
        }
    }
}

static void draw_shop(void)
{
    const ShopDef *sh = &shops[shopNo];
    int i, z1 = LZ(1), z0 = LZ(0);
    char b[24];
    win(8, 8, 196, 20, 1);
    txt_draw(16, 12, sh->name, TC_GOLD, z1);
    win(216, 8, 96, 20, 1);
    icon8(I8_COIN, 222, 14, z1 + 1);
    txt_num(304, 12, save.gold, TC_WHITE, z1);
    if (shopMode == 0) {
        static const char *const e[3] = { "Kaufen", "Verkaufen", "Fertig" };
        win(8, 34, 100, 48, 1);
        for (i = 0; i < 3; i++) {
            if (i == shopCursor) win_bar(12, 40 + i * 13, 92, 1);
            txt_draw(20, 40 + i * 13, e[i], i == shopCursor ? TC_GOLD : TC_WHITE, z1);
        }
    } else {
        win(8, 34, 304, 112, 1);
        if (!shopCount) txt_draw(20, 42, "Nichts zu verkaufen.", TC_DIM, z1);
        for (i = shopScroll; i < shopCount && i < shopScroll + 8; i++) {
            int it = shopList[i], y = 40 + (i - shopScroll) * 12, price = shopMode == 1 ? items[it].price : items[it].price / 2;
            if (i == shopCursor) win_bar(12, y, 296, 1);
            txt_draw(20, y, items[it].name, i == shopCursor ? TC_GOLD : (shopMode == 1 && save.gold < price ? TC_GREY : TC_WHITE), z1);
            b[0] = 0; str_cat(b, sizeof b, "*"); str_num(b, sizeof b, save.inv[it]);
            txt_right(230, y, b, TC_DIM, z1);
            txt_num(296, y, price, TC_WHITE, z1);
            icon8(I8_COIN, 298, y + 2, z1 + 1);
        }
        if (shopCount) {
            int it = shopList[shopCursor], h;
            win(8, 152, 304, 80, 1);
            txt_draw(16, 158, items[it].desc, TC_WHITE, z1);
            if (items[it].kind == IK_EQUIP) {
                /* wer es tragen kann und was es ihr bringt */
                int x = 16;
                for (h = 0; h < HEROES; h++) {
                    Stats s, n;
                    signed char keep;
                    int d;
                    if (!(items[it].who >> h & 1) || !save.hero[h].joined) continue;
                    hero_stats(h, &s);
                    keep = save.hero[h].equip[(int)items[it].slot];
                    save.hero[h].equip[(int)items[it].slot] = (signed char)it;
                    hero_stats(h, &n);
                    save.hero[h].equip[(int)items[it].slot] = keep;
                    icon20(h, x, 190, z1 + 1);
                    d = (n.atk - s.atk) + (n.def - s.def) + (n.mag - s.mag) + (n.spd - s.spd);
                    b[0] = 0;
                    if (keep == it) str_cat(b, sizeof b, "angelegt");
                    else { if (d >= 0) str_cat(b, sizeof b, "+"); str_num(b, sizeof b, d); }
                    txt_draw(x + 24, 194, b, keep == it ? TC_DIM : d > 0 ? TC_GREEN : d < 0 ? TC_RED : TC_WHITE, z1);
                    x += 90;
                }
            }
        }
    }
    if (mnMsgT > 0 && mnMsg) {
        int w = txt_width(mnMsg) + 20;
        win(160 - w / 2, 110, w, 20, 0);
        txt_center(160, 114, mnMsg, TC_WHITE, z0);
    }
}

/* ================================================================== Kampf (Runden nach Tempo wie in MONDKLINGE) */

enum { A_IDLE, A_RUN, A_STRIKE, A_CAST, A_HURT, A_ITEM, A_WIN, A_AIM };

typedef struct {
    signed char used, side, kind, fig;  /* side 0 = Gruppe, 1 = Gegner; kind: Heldin 0..2 / MK_...; fig: figs[] oder -1 */
    char  name[18];
    short hp, mhp, mp, mmp, atk, def, mag, spd;
    short wait;                         /* Zeit bis zum naechsten Zug                       */
    char  poison, sleep, shield, guard; /* Runden, die ein Zustand noch haelt               */
    char  courage, broken, roots, phase;
    char  stolen, lastBase, anim, pad;
    long  hx, hz, x, y, z;              /* Platz in der Aufstellung, jetzt (y: oben negativ) */
    short face, homeFace, at, hurt, gone;
} Unit;

#define MAX_UNITS 7
static Unit units[MAX_UNITS];           /* 0..2 die Gruppe (in ihrer Reihenfolge), 3..6 die Gegner */
#define FIRST_MON 3

enum { B_INTRO, B_NEXT, B_TURN, B_MENU, B_LIST, B_TARGET, B_ACT, B_WAIT, B_WIN, B_LOSE, B_FLED };
static int bstate, bt, waitNext, waitLen, turn = -1;
static int formNo, fightObj = -1, fightScripted, battleLeaving;
static int cmdCursor, listCursor, listScroll, listMode, listCount, listItem[QW_ITEMS];
static int tgtSkill, tgtItem, tgtCursor, tgtCount, tgtList[MAX_UNITS];
static int xpGain, goldGain, lvBefore[HEROES], learned[HEROES][2], fleeTries;
static signed char dropItem[6];
static u_char dropCount[6];
static int nDrop;
static int msgT;
static char msgText[48];
static int arenaNo = -1;

static int tick(void) { return tempo ? 5 : 3; }

static void bmsg(const char *a, const char *b)
{
    msgText[0] = 0;
    str_cat(msgText, sizeof msgText, a);
    if (b) { str_cat(msgText, sizeof msgText, ": "); str_cat(msgText, sizeof msgText, b); }
    msgT = F(70);
}

/* ---------------------------------------------------------------- Effekte aus fx.png */

enum { C_GLOW, C_SPARK, C_FLAME, C_LEAF, C_RING, C_PEBBLE, C_DROP, C_PUFF, C_ROOT, C_STAR };
static const u_char cells[10][3] = { { 0, 0, 32 }, { 32, 0, 16 }, { 48, 0, 16 }, { 32, 16, 16 }, { 48, 16, 16 },
                                     { 64, 0, 16 }, { 64, 16, 16 }, { 80, 0, 32 }, { 112, 0, 16 }, { 112, 16, 16 } };

typedef struct {
    long   x, y, z;                     /* 1/16 Einheiten */
    short  vx, vy, vz, grav;
    short  life, t, size, grow;
    u_char cell, mode, r, g, b;
} Fx;
#define MAX_FX 96
static Fx fxs[MAX_FX];

static Fx *fx_add(int cell, long x, long y, long z, int vx, int vy, int vz, int life, int size, int grow,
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
        return f;
    }
    return 0;
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->x += f->vx; f->y += f->vy; f->z += f->vz;
        f->vy = (short)(f->vy + f->grav);
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard, halbe Groesse in Welteinheiten; mode 1 = Licht (addieren), 2 = Schatten (abziehen) */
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
    p->tpage = (u_short)((fxTex.tpage & ~0x60) | (mode << 5));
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
        k = 4096 - (f->t << 12) / f->life;
        if (f->t < 3) k = (k * (f->t + 1)) / 4;
        s = f->size + ((f->grow * f->t) >> 4);
        if (s < 1) continue;
        p.vx = f->x >> 4; p.vy = f->y >> 4; p.vz = f->z >> 4;
        fx_quad(&p, s, f->cell, (f->r * k) >> 12, (f->g * k) >> 12, (f->b * k) >> 12, f->mode, -40);
    }
}

/* Lichtblitz ueber das ganze Bild */
static int flashT, flashR, flashG, flashB, shakeT;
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
    addPrim(gfx_ot() + 15, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + 15, tp);
}

/* Zahlen und Woerter ueber den Koepfen (in der Schrift) */
enum { PK_DAMAGE, PK_HEAL, PK_MP, PK_WORD };
enum { W_WEAK, W_RESIST, W_MISS, W_CRIT, W_POISON, W_SLEEP, W_SHIELD, W_REVIVE, W_COURAGE, W_ROOTS,
       W_STOLEN, W_NOTHING, W_BREAK, W_CURE, W_HALF, W_WAKE, W_FLINCH };
static const char *const words[] = { "Schw{che!", "Widersteht", "Daneben", "Volltreffer!", "Gift", "Schlaf",
                                     "Panzer", "Wach!", "Mut!", "Festgehalten", "Stibitzt!", "Nichts",
                                     "Deckung weg", "Entgiftet", "Fliegt: halb", "Aufgewacht", "Schreckt auf" };

typedef struct { signed char unit, kind, word, row; short value, t; } Popup;
#define MAX_POPS 12
static Popup pops[MAX_POPS];

static void popup(int unit, int kind, int value)
{
    int i, row = 0;
    for (i = 0; i < MAX_POPS; i++) if (pops[i].t < 6 && pops[i].unit == unit) row++;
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

/* Geschoss: Kiesel aus der Schleuder oder Glutkiesel, fliegt im Bogen */
typedef struct { short t, len, fire; long x0, y0, z0, x1, y1, z1; } Shot;
static Shot shots[2];

/* ---------------------------------------------------------------- Einheiten */

static int alive(int i) { return units[i].used && units[i].hp > 0; }

static void unit_anim(Unit *u, int anim)
{
    if (u->fig >= 0) fig_start_blend(&figs[(int)u->fig], F(6));
    u->anim = (char)anim;
    u->at = 0;
}

static int base_pose(const Unit *u)
{
    if (u->hp <= 0) return P_KO;
    if (u->guard) return P_GUARD;
    if (u->sleep || u->hp * 4 < u->mhp) return P_WEAK;
    return P_IDLE;
}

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
    case A_AIM:                          /* zielen, loslassen, nachschwingen */
        if (t < 14) pose_mix(tgt, b, P_AIM, ease((t << 12) / 14));
        else if (t < 18) pose_mix(tgt, P_AIM, P_THRUST, ease(((t - 14) << 12) / 4));
        else if (t < 24) pose_mix(tgt, P_THRUST, P_AIM, ease(((t - 18) << 12) / 6));
        else pose_mix(tgt, P_AIM, P_AIM, 0);
        break;
    case A_HURT: pose_mix(tgt, P_HURT, P_HURT, 0); break;
    case A_ITEM: pose_mix(tgt, b, P_ITEM, ease(clampi(t << 8, 0, 4096))); break;
    case A_WIN:
        pose_mix(tgt, P_WIN, P_WIN, 0);
        tgt[B_UARM_R].vx = (short)(tgt[B_UARM_R].vx + ((isin(frame * 40) * DEG(12)) >> 12));
        break;
    default:
        pose_mix(tgt, b, b, 0);
        tgt[B_TORSO].vx = (short)(tgt[B_TORSO].vx + ((isin((frame + u->kind * 300) * 36) * 18) >> 12));
        break;
    }
}

/* Weltposition eines Punktes am Koerper (Modellkoordinaten der Ruhepose) */
static void body_point(const Unit *u, int bone, int px, int py, int pz, VECTOR *out)
{
    const MATRIX *m = &figs[(int)u->fig].skel.mat[bone];
    long x = ((m->m[0][0] * px + m->m[0][1] * py + m->m[0][2] * pz) >> 12) + m->t[0];
    long y = ((m->m[1][0] * px + m->m[1][1] * py + m->m[1][2] * pz) >> 12) + m->t[1];
    long z = ((m->m[2][0] * px + m->m[2][1] * py + m->m[2][2] * pz) >> 12) + m->t[2];
    int c = icos(u->face), s = isin(u->face);
    out->vx = u->x + ((x * c + z * s) >> 12);
    out->vy = u->y + figs[(int)u->fig].lift + y;
    out->vz = u->z + ((-x * s + z * c) >> 12);
}

/* Hand (rechter Unterarm, etwas unterhalb des Ellbogens und nach vorn: dort sitzt das Werkzeug) */
static void hand_point(const Unit *u, int fwd, VECTOR *out)
{
    const SkelBone *bn;
    if (u->fig < 0) { out->vx = u->x; out->vy = u->y - monDefs[(int)u->kind].head / 2; out->vz = u->z; return; }
    bn = &bodyBones[(int)figs[(int)u->fig].body][B_LARM_R];
    body_point(u, B_LARM_R, bn->pivot.vx, bn->pivot.vy + 24, fwd, out);
}

static int unit_head(const Unit *u)
{
    if (u->side == 0) return u->hp > 0 ? bodyHead[(int)heroDefs[(int)u->kind].body] + 8 : 80;
    return monDefs[(int)u->kind].head;
}

/* schwebt (Kraehe, Irrwisch): so hoch ueber dem Boden */
static int unit_float(const Unit *u)
{
    if (u->side == 0) return 0;
    if (u->kind == MK_KRAEHE) return 96;
    if (u->kind == MK_IRRWISCH) return 104;
    return 0;
}

static void unit_center(const Unit *u, VECTOR *p)
{
    p->vx = u->x;
    p->vy = u->y - unit_float(u) - (unit_float(u) ? 20 : unit_head(u) / 2);
    p->vz = u->z;
}

static void unit_name(Unit *u, const char *base, int letter)
{
    int n = 0;
    while (base[n] && n < 15) { u->name[n] = base[n]; n++; }
    if (letter) { u->name[n++] = ' '; u->name[n++] = (char)letter; }
    u->name[n] = 0;
}

static void unit_clear(Unit *u)
{
    u->poison = u->sleep = u->shield = u->guard = u->courage = u->broken = u->roots = u->phase = 0;
    u->stolen = 0;
    u->y = 0; u->anim = A_IDLE; u->at = 0; u->hurt = 0; u->gone = 0;
}

/* ---------------------------------------------------------------- Kampfplatz */

#define GRID 12
#define CELL 240
static SVECTOR groundV[(GRID + 1) * (GRID + 1)];
static PsmFace groundF[GRID * GRID];
static Mesh ground;

typedef struct { short mesh, x, z, rot; } BProp;
static BProp bprops[18];
static int nbprops;

typedef struct {
    signed char tex, alt, path;         /* Boden, Flecken, Pfad in der Mitte (-1 = keiner) */
    u_char fog[3], sky[3];
    signed char props[4];               /* Kulisse ringsum                                 */
    signed char center;                 /* grosses Stueck hinten in der Mitte (-1 = keins)  */
} Arena;
static const Arena arenas[4] = {
    { TX_GRAS, TX_MOOS, TX_WEG,  { 44, 62, 40 }, { 120, 150, 150 }, { M_WALDBAUM, M_WALDTANNE, M_HASEL, M_BAUMSTUMPF }, -1 },
    { TX_MOOS, TX_GRAS, -1,      { 40, 56, 36 }, { 110, 140, 130 }, { M_WALDBAUM, M_HASEL, M_WALDTANNE, M_FINDLING }, M_ALTEICHE },
    { TX_MOOR, TX_KIES, -1,      { 70, 80, 78 }, { 130, 136, 140 }, { M_MOORBAUM, M_SCHILF, M_WEISSBIRKE, M_FINDLING }, -1 },
    { TX_MOOR, TX_KIES, TX_WASSER, { 64, 72, 72 }, { 110, 116, 124 }, { M_SCHILF, M_MOORBAUM, M_SCHILF, M_FINDLING }, M_DAMM },
};

/* Plaetze fuer die Kulisse: ringsum, vor der Kamera (-z) bleibt es frei */
static const short spots[15][3] = {
    { -900, 700, 300 }, { -420, 1000, 1200 }, { 200, 1120, 2400 }, { 820, 900, 600 }, { 1250, 420, 3000 },
    { -1300, 160, 1800 }, { -1250, -520, 900 }, { 1350, -380, 200 }, { -620, 1520, 3500 }, { 700, 1600, 1500 },
    { -1700, 900, 2600 }, { 1720, 1000, 3300 }, { 250, 1750, 400 }, { -1650, -1100, 1100 }, { 1650, -1000, 2800 },
};

static void arena_build(int a)
{
    const Arena *ar = &arenas[a];
    int x, z, i, nv = 0, nf = 0;
    if (arenaNo == a) return;
    arenaNo = a;
    for (z = 0; z <= GRID; z++)
        for (x = 0; x <= GRID; x++) {
            SVECTOR *v = &groundV[nv++];
            v->vx = (short)((x - GRID / 2) * CELL);
            v->vz = (short)((z - GRID / 2) * CELL);
            v->vy = (short)((x == 0 || z == 0 || x == GRID || z == GRID) ? -30 : 0);
            v->pad = 0;
        }
    for (z = 0; z < GRID; z++)
        for (x = 0; x < GRID; x++) {
            int v0 = z * (GRID + 1) + x, c, tex = ar->tex, u0, vv;
            PsmFace *f = &groundF[nf++];
            if (ar->path >= 0 && ar->path != TX_WASSER && (x == 5 || x == 6) && z < GRID - 2) tex = ar->path;
            if (ar->path == TX_WASSER && z >= GRID - 2) tex = TX_WASSER;
            else if ((hash2(x * 7 + a, z * 5) & 7) == 0) tex = ar->alt;
            u0 = (tex & 3) * 64; vv = (tex >> 2) * 64;
            /* Ecken: hinten links, hinten rechts, vorn links, vorn rechts (von oben) */
            mesh_quad(f, v0 + GRID + 1, v0 + GRID + 2, v0, v0 + 1, 128, 128, 128);
            for (c = 0; c < 4; c++) {
                static const signed char cx[4] = { 0, 1, 0, 1 }, cz[4] = { 1, 1, 0, 0 };
                int gx = x + cx[c], gz = z + cz[c];
                int l = 200 + (int)(hash2(gx * 3, gz * 11) & 31) - ((gx == 0 || gz == 0 || gx == GRID || gz == GRID) ? 90 : 0);
                mesh_face_color(f, c, (u_char)((sunCol[a >= AR_MOOR ? ST_MOOR : ST_WALD][0] * l) >> 8),
                                (u_char)((sunCol[a >= AR_MOOR ? ST_MOOR : ST_WALD][1] * l) >> 8),
                                (u_char)((sunCol[a >= AR_MOOR ? ST_MOOR : ST_WALD][2] * l) >> 8));
            }
            mesh_face_uv(f, u0, vv, u0 + 63, vv, u0, vv + 63, u0 + 63, vv + 63, 90, 100, 70);
        }
    mesh_init(&ground, groundV, nv, groundF, nf);
    mesh_set_texture(&ground, &atlasTex);
    mesh_set_sort(&ground, R3D_SORT_FAR, 60);
    nbprops = 0;
    if (ar->center >= 0) {
        BProp *p = &bprops[nbprops++];
        p->mesh = ar->center; p->x = -150; p->z = 1250; p->rot = 0;
    }
    for (i = 0; i < 15; i++) {
        BProp *p = &bprops[nbprops];
        if (ar->center >= 0 && iabs(spots[i][0] + 150) < 700 && spots[i][1] > 900) continue;   /* Platz fuer das grosse Stueck */
        p->mesh = ar->props[i & 3];
        p->x = spots[i][0]; p->z = spots[i][1]; p->rot = spots[i][2];
        nbprops++;
    }
}

static void arena_style(void)
{
    const Arena *ar = &arenas[arenaNo];
    r3d_set_fog(1400, 3900, ar->fog[0], ar->fog[1], ar->fog[2]);
    gfx_set_clear_color(ar->fog[0], ar->fog[1], ar->fog[2]);
    r3d_set_draw_distance(4200);
}

/* ---------------------------------------------------------------- Zugreihenfolge */

#define WAIT_BASE 1200
static int wait_time(const Unit *u, int delay) { return (WAIT_BASE * delay / 100) / (u->spd > 0 ? u->spd : 1); }

static int next_turn(void)
{
    int i, best = -1;
    for (i = 0; i < MAX_UNITS; i++) if (alive(i) && (best < 0 || units[i].wait < units[best].wait)) best = i;
    if (best < 0) return -1;
    {
        int w = units[best].wait;
        for (i = 0; i < MAX_UNITS; i++) if (alive(i)) units[i].wait = (short)(units[i].wait - w);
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
        for (i = 0; i < MAX_UNITS; i++) if (alive(i)) w[i] = (short)(w[i] - k);
        w[best] = (short)wait_time(&units[best], 100);
    }
    return cnt;
}

/* ---------------------------------------------------------------- Kampfregeln */

static int pct(int v, int p) { return (v * p) / 100; }

/* Hieb oder Schuss; *how: 0 normal, 1 Volltreffer, 2 halb (Fliegende gegen Hiebe) */
static int phys_damage(const Unit *a, const Unit *d, const Skill *s, int *how)
{
    int atk = a->atk + (a->courage ? a->atk / 4 : 0), def = d->broken ? d->def / 2 : d->def;
    int dmg = atk * 2 - def;
    if (dmg < 2) dmg = 2;
    dmg = pct(dmg, s->power);
    dmg = pct(dmg, 90 + rnd(21));
    *how = 0;
    if (rnd(14) == 0) { dmg = (dmg * 3) / 2; *how = 1; }
    if (s->kind == AK_PHYS && d->side == 1 && monDefs[(int)d->kind].fly) { dmg /= 2; *how = 2; }
    if (d->shield) dmg /= 2;
    if (d->guard) dmg /= 2;
    return dmg < 1 ? 1 : dmg;
}

/* Kraeuter, Feuer, Schlamm; *how: 0 normal, 1 Schwaeche, 2 widersteht */
static int magic_damage(const Unit *a, const Unit *d, const Skill *s, int item, int *how)
{
    int dmg = item ? s->power : s->power + (a->mag * 3) / 2 - d->mag / 2;
    if (dmg < 2) dmg = 2;
    dmg = pct(dmg, 90 + rnd(21));
    *how = 0;
    if (s->elem && d->side == 1) {
        if (monDefs[(int)d->kind].weak & EB(s->elem)) { dmg *= 2; *how = 1; }
        else if (monDefs[(int)d->kind].resist & EB(s->elem)) { dmg /= 2; *how = 2; }
    }
    if (d->guard) dmg /= 2;
    return dmg < 1 ? 1 : dmg;
}

static int heal_amount(const Unit *a, const Skill *s, int item)
{
    if (item) return s->power;
    return pct(s->power + a->mag * 2, 92 + rnd(17));
}

/* ---------------------------------------------------------------- Aktionen */

enum { ACT_MELEE, ACT_SHOT, ACT_SPELL, ACT_GUARD, ACT_ITEM, ACT_FLEE };

typedef struct {
    int  user, skill, item;             /* item: IT_... oder -1                 */
    int  n;
    signed char tg[MAX_UNITS];
    int  kind, t, prev;                 /* Zeit in Dritteln                     */
    int  run, impact, impact2, back, len;
    long sx, sz;                        /* Nahkampf: Standpunkt beim Zuschlagen */
} Action;
static Action cur;

static int crossed(int at) { return cur.prev < at && cur.t >= at; }

static void unit_dies(int i)
{
    Unit *u = &units[i];
    u->hp = 0;
    u->poison = u->sleep = u->shield = u->guard = u->courage = u->broken = u->roots = 0;
    if (u->side == 1) {
        const MonDef *m = &monDefs[(int)u->kind];
        u->gone = 1;
        xpGain += m->xp;
        goldGain += m->gold;
        if (m->drop >= 0 && rnd(100) < m->dropPct) {
            int k;
            for (k = 0; k < nDrop && dropItem[k] != m->drop; k++) { }
            if (k == nDrop && nDrop < 6) { dropItem[nDrop] = m->drop; dropCount[nDrop++] = 0; }
            if (k < 6) dropCount[k]++;
        }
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
    u->hp = (short)(u->hp - dmg);
    if (u->sleep) { u->sleep = 0; popup(i, PK_WORD, W_WAKE); }
    if (u->hp <= 0) { unit_dies(i); return; }
    u->hurt = 14;
    if (u->fig >= 0 && u->anim == A_IDLE) unit_anim(u, A_HURT);
}

static int fx_r(const Unit *u) { return 24 + (u->side == 1 ? monDefs[(int)u->kind].radius / 2 : 20); }

/* Partikel, solange die Wirkung unterwegs ist (jedes Bild) */
static void fx_stream(int type, const Unit *u)
{
    VECTOR c;
    int r = fx_r(u);
    Fx *f;
    unit_center(u, &c);
    switch (type) {
    case FX_FIRE:
        fx_add(C_FLAME, u->x + rnd(r * 2) - r, u->y - unit_float(u) - rnd(30), u->z + rnd(r * 2) - r, rnd(9) - 4, -30 - rnd(20), rnd(9) - 4,
               18 + rnd(8), 22 + rnd(14), 6, 255, 130, 40, 1);
        break;
    case FX_PLANT:                      /* Brennnesselblaetter wirbeln um das Ziel */
        if (frame & 1) {
            int a = frame * 180 + rnd(400);
            fx_add(C_LEAF, c.vx + ((icos(a) * r) >> 12), c.vy - 60 + rnd(40), c.vz + ((isin(a) * r) >> 12),
                   (isin(a) * 20) >> 12, 20, -(icos(a) * 20) >> 12, 22, 14, 0, 110, 210, 70, 1);
        }
        break;
    case FX_HEAL: case FX_LIFE: case FX_POTION: case FX_TEA: {
        int cr = type == FX_TEA ? 240 : type == FX_LIFE ? 255 : type == FX_POTION ? 255 : 130;
        int cg = type == FX_TEA ? 180 : type == FX_LIFE ? 230 : type == FX_POTION ? 120 : 255;
        int cb = type == FX_TEA ? 60 : type == FX_LIFE ? 140 : type == FX_POTION ? 140 : 140;
        fx_add(type == FX_HEAL ? C_LEAF : C_SPARK, u->x + rnd(r * 2) - r, u->y - rnd(20), u->z + rnd(r * 2) - r, 0, -40 - rnd(30), 0, 24, 10 + rnd(8), 0, cr, cg, cb, 1);
        break;
    }
    case FX_SHIELD: {
        int a = frame * 200;
        fx_add(C_SPARK, u->x + ((icos(a) * 60) >> 12), c.vy + 40 - (frame & 15) * 4, u->z + ((isin(a) * 60) >> 12), 0, -8, 0, 14, 12, 0, 200, 170, 90, 1);
        break;
    }
    case FX_POISON:
        if (frame & 1) fx_add(C_GLOW, c.vx + rnd(40) - 20, c.vy + 20, c.vz + rnd(40) - 20, 0, -24, 0, 20, 8 + rnd(6), 1, 170, 70, 230, 1);
        break;
    case FX_SLEEP:
        if (frame & 1) fx_add(C_RING, c.vx + rnd(30) - 15, c.vy - 20, c.vz, 6, -20, 0, 26, 8, 3, 110, 130, 255, 1);
        break;
    case FX_ROOTS:                      /* Wurzeln wachsen aus dem Boden */
        if (frame & 1) fx_add(C_ROOT, u->x + rnd(r * 2) - r, -6, u->z + rnd(r * 2) - r, 0, -10, 0, 24, 16 + rnd(8), 4, 170, 130, 70, 1);
        break;
    case FX_COURAGE:
        if (frame & 1) fx_add(C_STAR, u->x + rnd(r * 2) - r, u->y - rnd(40), u->z + rnd(r * 2) - r, 0, -36, 0, 22, 10, 0, 255, 210, 90, 1);
        break;
    case FX_MUD:                        /* Schlamm faellt auf das Ziel */
        f = fx_add(C_DROP, c.vx + rnd(r * 2) - r, c.vy - 220, c.vz + rnd(r * 2) - r, 0, 60, 0, 16, 14, 0, 90, 100, 120, 2);
        if (f) f->grav = 20;
        break;
    case FX_STEAL:
        if (frame & 1) fx_add(C_STAR, c.vx + rnd(40) - 20, c.vy, c.vz + rnd(40) - 20, 0, -20, 0, 14, 8, 0, 255, 240, 160, 1);
        break;
    }
}

/* Partikel im Moment der Wirkung */
static void fx_burst(int type, const Unit *u)
{
    VECTOR c;
    int i;
    Fx *f;
    unit_center(u, &c);
    switch (type) {
    case FX_SLASH: case FX_SHOT:
        for (i = 0; i < 6; i++) fx_add(C_SPARK, c.vx, c.vy, c.vz, rnd(97) - 48, rnd(97) - 48, rnd(97) - 48, 12, 14, -8, 255, 240, 170, 1);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 10, 40, 16, 255, 230, 180, 1);
        break;
    case FX_STOMP:
        for (i = 0; i < 10; i++) {
            int a = i * 410;
            fx_add(C_PUFF, u->x, -10, u->z, (icos(a) * 140) >> 12, -4, (isin(a) * 140) >> 12, 22, 30, 12, 60, 64, 70, 2);
        }
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 10, 50, 16, 255, 220, 160, 1);
        shakeT = 14;
        break;
    case FX_FIRE:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 18, 70, 24, 255, 120, 40, 1);
        for (i = 0; i < 6; i++) fx_add(C_FLAME, c.vx, c.vy, c.vz, rnd(65) - 32, -20 - rnd(40), rnd(65) - 32, 16, 26, 8, 255, 150, 50, 1);
        break;
    case FX_PLANT:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 14, 50, 14, 130, 230, 90, 1);
        for (i = 0; i < 6; i++) fx_add(C_LEAF, c.vx, c.vy, c.vz, rnd(81) - 40, rnd(81) - 50, rnd(81) - 40, 18, 14, 0, 110, 220, 80, 1);
        break;
    case FX_HEAL: case FX_LIFE: case FX_POTION: case FX_TEA:
        fx_add(C_RING, u->x, u->y - 20, u->z, 0, -12, 0, 22, 40, 24, type == FX_TEA ? 240 : 140, type == FX_TEA ? 180 : 255, 150, 1);
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 18, 60, 10, type == FX_LIFE ? 255 : 120, type == FX_LIFE ? 230 : 255, 150, 1);
        if (type == FX_LIFE) flash(5, 90, 80, 40);
        break;
    case FX_SHIELD:
        fx_add(C_RING, c.vx, c.vy, c.vz, 0, 0, 0, 18, 50, 30, 220, 180, 100, 1);
        break;
    case FX_POISON:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 16, 50, 10, 170, 70, 230, 1);
        break;
    case FX_SLEEP:
        fx_add(C_RING, c.vx, c.vy, c.vz, 0, 0, 0, 16, 40, 30, 110, 120, 255, 1);
        break;
    case FX_ROOTS:
        for (i = 0; i < 6; i++) { int a = i * 682; fx_add(C_ROOT, u->x + ((icos(a) * 40) >> 12), -10, u->z + ((isin(a) * 40) >> 12), 0, -16, 0, 30, 22, 2, 190, 150, 80, 1); }
        break;
    case FX_COURAGE:
        fx_add(C_GLOW, c.vx, c.vy, c.vz, 0, 0, 0, 18, 60, 10, 255, 210, 90, 1);
        break;
    case FX_MUD:
        fx_add(C_PUFF, c.vx, c.vy, c.vz, 0, 0, 0, 18, 50, 20, 80, 90, 110, 2);
        for (i = 0; i < 5; i++) { f = fx_add(C_DROP, c.vx, c.vy, c.vz, rnd(81) - 40, -40 - rnd(30), rnd(81) - 40, 18, 12, 0, 90, 100, 120, 2); if (f) f->grav = 8; }
        break;
    case FX_STEAL:
        fx_add(C_STAR, c.vx, c.vy - 20, c.vz, 0, -30, 0, 20, 16, 0, 255, 240, 160, 1);
        break;
    }
}

static int action_kind(int skill, int item)
{
    const Skill *s = &skills[skill];
    if (skill == SK_GUARD) return ACT_GUARD;
    if (skill == SK_FLEE) return ACT_FLEE;
    if (s->kind == AK_SHOT || skill == SK_GLUTKIESEL || skill == SK_GLUTSTEIN) return ACT_SHOT;
    if (item >= 0) return ACT_ITEM;
    if (s->kind == AK_PHYS) return ACT_MELEE;
    return ACT_SPELL;
}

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

static void shot_start(int k, const Unit *u, const Unit *d, int fire)
{
    VECTOR h, c;
    Shot *s = &shots[k];
    if (u->fig >= 0) hand_point(u, 30, &h); else unit_center(u, &h);
    unit_center(d, &c);
    s->x0 = h.vx; s->y0 = h.vy; s->z0 = h.vz;
    s->x1 = c.vx; s->y1 = c.vy; s->z1 = c.vz;
    s->t = 0; s->len = (short)F(10); s->fire = (short)fire;
    sfx(&sndSchuss);
}

static void action_start(int user, int skill, int item, int target)
{
    Unit *u = &units[user];
    const Skill *s = &skills[skill];
    cur.user = user; cur.skill = skill; cur.item = item;
    cur.t = cur.prev = 0;
    cur.impact2 = -1;
    collect_targets(&cur, target);
    if (item < 0) u->mp = (short)(u->mp - s->mp);
    if (skill != SK_ATTACK && skill != SK_SHOT) bmsg(u->name, item >= 0 ? items[item].name : s->name);
    cur.kind = action_kind(skill, item);
    switch (cur.kind) {
    case ACT_GUARD:
        cur.impact = F(8); cur.len = F(26);
        u->guard = 1;
        unit_anim(u, A_IDLE);
        break;
    case ACT_FLEE:
        cur.impact = F(20); cur.len = F(40);
        break;
    case ACT_ITEM:
        cur.impact = F(22); cur.len = F(44);
        if (u->fig >= 0) unit_anim(u, A_ITEM);
        break;
    case ACT_SHOT:
        cur.impact = F(16) + F(10);
        if (s->extra == X_TWICE) cur.impact2 = F(24) + F(10);
        cur.len = cur.impact2 > 0 ? F(48) : F(40);
        unit_anim(u, u->fig >= 0 ? A_AIM : A_CAST);
        break;
    case ACT_MELEE: {
        long tx = 0, tz = 0;
        int i, reach = 110;
        for (i = 0; i < cur.n; i++) { tx += units[(int)cur.tg[i]].hx; tz += units[(int)cur.tg[i]].hz; }
        tx /= cur.n; tz /= cur.n;
        if (u->side == 0) {
            if (cur.n == 1) reach = monDefs[(int)units[(int)cur.tg[0]].kind].reach;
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
        break;
    }
    default:
        cur.impact = F(34); cur.len = F(58);
        unit_anim(u, A_CAST);
        sfx(&sndZauber);
        break;
    }
}

/* Stibitzen: was der Gegner bei sich hat */
static void do_steal(int ti)
{
    Unit *d = &units[ti];
    const MonDef *m = &monDefs[(int)d->kind];
    if (d->stolen || m->steal < 0) { popup(ti, PK_WORD, W_NOTHING); return; }
    if (rnd(100) >= (m->boss ? 35 : 65)) { popup(ti, PK_WORD, W_MISS); return; }
    d->stolen = 1;
    inv_add(m->steal, 1);
    popup(ti, PK_WORD, W_STOLEN);
    bmsg("Stibitzt", items[(int)m->steal].name);
    sfx(&sndTaler);
}

/* Wirkung auf ein Ziel; second: zweiter Schuss des Doppelschusses */
static void apply_one(int ti, int second)
{
    Unit *u = &units[cur.user], *d = &units[ti];
    const Skill *s = &skills[cur.skill];
    int v, how;
    if (!d->used) return;
    if (s->kind == AK_REVIVE ? d->hp > 0 : d->hp <= 0) return;
    if (s->fx != FX_SHOT || !second) fx_burst(s->fx, d);
    else fx_burst(FX_SHOT, d);
    switch (s->kind) {
    case AK_PHYS: case AK_SHOT:
        if (!d->sleep && rnd(100) < 5) { popup(ti, PK_WORD, W_MISS); return; }
        v = phys_damage(u, d, s, &how);
        if (how == 1) { popup(ti, PK_WORD, W_CRIT); flash(4, 80, 70, 40); }
        if (how == 2) popup(ti, PK_WORD, W_HALF);
        damage_unit(ti, v);
        break;
    case AK_MAGIC: case AK_DRAIN: case AK_ROOTS:
        if (s->power > 0) {
            v = magic_damage(u, d, s, cur.item >= 0, &how);
            if (how == 1) popup(ti, PK_WORD, W_WEAK);
            if (how == 2) popup(ti, PK_WORD, W_RESIST);
            damage_unit(ti, v);
            if (s->kind == AK_DRAIN && u->hp > 0) {
                int h = v / 2;
                if (u->hp + h > u->mhp) h = u->mhp - u->hp;
                u->hp = (short)(u->hp + h);
                popup(cur.user, PK_HEAL, h);
            }
        }
        if (s->kind == AK_ROOTS && d->hp > 0) {
            if (s->fx == FX_SLEEP) popup(ti, PK_WORD, W_FLINCH);
            else { d->roots = 2; popup(ti, PK_WORD, W_ROOTS); }
        }
        break;
    case AK_HEAL:
        v = heal_amount(u, s, cur.item >= 0);
        if (d->hp + v > d->mhp) v = d->mhp - d->hp;
        d->hp = (short)(d->hp + v);
        popup(ti, PK_HEAL, v);
        if (s->extra == X_CURE && d->poison) { d->poison = 0; popup(ti, PK_WORD, W_CURE); }
        break;
    case AK_MP:
        v = s->power;
        if (d->mp + v > d->mmp) v = d->mmp - d->mp;
        d->mp = (short)(d->mp + v);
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
    case AK_COURAGE:
        d->courage = (char)s->power;
        popup(ti, PK_WORD, W_COURAGE);
        break;
    case AK_SLEEP:
        if (rnd(100) < 70) { d->sleep = (char)s->power; popup(ti, PK_WORD, W_SLEEP); }
        else popup(ti, PK_WORD, W_MISS);
        break;
    case AK_POISON:
        if (rnd(100) < 75) { d->poison = (char)s->power; popup(ti, PK_WORD, W_POISON); }
        else popup(ti, PK_WORD, W_MISS);
        break;
    case AK_STEAL:
        do_steal(ti);
        break;
    }
    if (d->hp <= 0) return;
    switch (s->extra) {
    case X_POISON: if (!d->poison && rnd(100) < 50) { d->poison = 3; popup(ti, PK_WORD, W_POISON); } break;
    case X_BREAK:  d->broken = 3; popup(ti, PK_WORD, W_BREAK); break;
    case X_DELAY:  d->wait = (short)(d->wait + wait_time(d, 60)); break;
    }
}

static void action_apply(int second)
{
    Unit *u = &units[cur.user];
    const Skill *s = &skills[cur.skill];
    int i;
    if (!second && cur.item >= 0) inv_add(cur.item, -1);
    for (i = 0; i < cur.n; i++) apply_one(cur.tg[i], second);
    switch (s->fx) {
    case FX_SLASH: case FX_STOMP:
        sfx(u->side == 1 && (u->kind == MK_FRISCHLING || u->kind == MK_KEILER || u->kind == MK_MOORKROETE || u->kind == MK_KRAEHE) ? &sndBiss : &sndHieb);
        break;
    case FX_SHOT:   sfx(&sndHieb); break;
    case FX_FIRE:   sfx(&sndFeuer); break;
    case FX_PLANT: case FX_ROOTS: sfx(&sndWurzel); break;
    case FX_HEAL: case FX_LIFE: case FX_POTION: case FX_TEA: case FX_COURAGE: sfx(&sndHeilung); break;
    case FX_POISON: case FX_MUD: sfx(&sndGift); break;
    case FX_SLEEP: case FX_SHIELD: sfx(&sndZauber); break;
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

static int check_end(void)
{
    if (!count_side(1)) { bwait(B_WIN, 40); return 1; }
    if (!count_side(0)) { bwait(B_LOSE, 50); return 1; }
    return 0;
}

static void flee_try(void)
{
    int i, chance = 55 + fleeTries * 15;
    if (fightScripted || forms[formNo].boss) chance = 0;
    if (rnd(100) < chance) {
        sfx(&sndFlucht);
        for (i = 0; i < FIRST_MON; i++) if (alive(i)) { units[i].face = 1024; unit_anim(&units[i], A_RUN); }
        bset(B_FLED);
        return;
    }
    fleeTries++;
    sfx(&sndDeny);
    bmsg(fightScripted || forms[formNo].boss ? "Hier gibt es kein Entkommen!" : "Die Flucht misslingt!", 0);
}

static void action_update(void)
{
    Unit *u = &units[cur.user];
    int w;
    cur.prev = cur.t;
    cur.t += tick();

    switch (cur.kind) {
    case ACT_MELEE:
        if (cur.t < cur.run) {                                          /* hinlaufen */
            w = ease((cur.t << 12) / cur.run);
            u->x = u->hx + (((cur.sx - u->hx) * w) >> 12);
            u->z = u->hz + (((cur.sz - u->hz) * w) >> 12);
            u->face = (short)r3d_atan2((int)(cur.sx - u->hx), (int)(cur.sz - u->hz));
            if (u->fig < 0 && !unit_float(u)) u->y = -((iabs(isin(cur.t * 40)) * 24) >> 12);
        } else if (cur.t < cur.back) {                                 /* zuschlagen */
            if (cur.prev < cur.run) { unit_anim(u, A_STRIKE); u->x = cur.sx; u->z = cur.sz; u->y = 0; u->face = u->homeFace; }
        } else if (cur.t < cur.len) {                                  /* zurueckspringen */
            w = ease(((cur.t - cur.back) << 12) / (cur.len - cur.back));
            if (cur.prev < cur.back) unit_anim(u, A_IDLE);
            u->x = cur.sx + (((u->hx - cur.sx) * w) >> 12);
            u->z = cur.sz + (((u->hz - cur.sz) * w) >> 12);
            u->y = -((isin(w >> 1) * 40) >> 12);
        }
        break;
    case ACT_SHOT: {
        const Unit *d = &units[(int)cur.tg[0]];
        int fire = cur.skill != SK_SHOT && cur.skill != SK_DOPPEL;
        if (crossed(F(16))) shot_start(0, u, d, fire);
        if (cur.impact2 > 0 && crossed(F(24))) { shot_start(1, u, d, fire); if (u->fig >= 0) { unit_anim(u, A_AIM); u->at = (short)F(12); } }
        if (crossed(cur.len - F(12))) unit_anim(u, A_IDLE);
        break;
    }
    case ACT_SPELL: {
        int i;
        if (cur.t >= F(16) && cur.t < cur.impact)
            for (i = 0; i < cur.n; i++) fx_stream(skills[cur.skill].fx, &units[(int)cur.tg[i]]);
        if (crossed(cur.len - F(14))) unit_anim(u, A_IDLE);
        break;
    }
    case ACT_ITEM: {
        int i;
        if (cur.t >= F(8) && cur.t < cur.impact)
            for (i = 0; i < cur.n; i++) fx_stream(skills[cur.skill].fx, &units[(int)cur.tg[i]]);
        if (crossed(cur.len - F(12))) unit_anim(u, A_IDLE);
        break;
    }
    case ACT_GUARD:
        if (cur.t < F(16)) fx_stream(FX_SHIELD, u);
        break;
    }

    if (crossed(cur.impact)) {
        if (cur.kind == ACT_GUARD) { fx_burst(FX_SHIELD, u); sfx(&sndZauber); }
        else if (cur.kind == ACT_FLEE) { flee_try(); if (bstate == B_FLED) return; }
        else action_apply(0);
    }
    if (cur.impact2 > 0 && crossed(cur.impact2)) action_apply(1);
    if (cur.t >= cur.len) {
        u->x = u->hx; u->z = u->hz; u->y = 0; u->face = u->homeFace;
        if (u->anim != A_IDLE) unit_anim(u, A_IDLE);
        u->wait = (short)wait_time(u, skills[cur.skill].delay);
        if (!check_end()) bwait(B_NEXT, 10);
    }
}

/* ---------------------------------------------------------------- Gegner-KI */

static int ai_pick_hero(int skill)
{
    int i, n = 0, cand[HEROES], low = -1;
    const Skill *s = &skills[skill];
    for (i = 0; i < FIRST_MON; i++) {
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
    /* der Borkenfuerst panzert sich, wenn er verletzt ist; der Moorwicht saugt Kraft aus dem Moor */
    if (u->kind == MK_BORKENFUERST) {
        if (sk == SK_PANZER && u->shield) sk = SK_HARZ;
        if (!u->shield && u->hp * 10 < u->mhp * 6 && rnd(100) < 35) sk = SK_PANZER;
    }
    if (u->kind == MK_MOORWICHT && u->phase && rnd(100) < 25) sk = SK_MOORSOG;
    if (skills[sk].target == TG_SELF) { action_start(ui, sk, -1, ui); bset(B_ACT); return; }
    t = ai_pick_hero(sk);
    if (t < 0) { sk = SK_ATTACK; t = ai_pick_hero(sk); }
    if (t < 0) { u->wait = (short)wait_time(u, 100); bwait(B_NEXT, 8); return; }
    action_start(ui, sk, -1, t);
    bset(B_ACT);
}

/* ---------------------------------------------------------------- Aufstellung */

static const short heroHome[3][3][2] = {
    { { 300, 0 } },
    { { 260, -130 }, { 330, 130 } },
    { { 230, -190 }, { 300, 0 }, { 370, 190 } },
};
static const short monSlots[4][4][2] = {
    { { -300, 10 } },
    { { -280, -130 }, { -250, 150 } },
    { { -340, 10 }, { -240, -200 }, { -240, 220 } },
    { { -330, -60 }, { -240, -230 }, { -240, 210 }, { -390, 170 } },
};

static VECTOR camEye, camAt, goalEye, goalAt;
static int camOrbit, camOrbitGoal;

/* Kampf anfordern: abblenden, dann battle_begin */
static void battle_start(int form, int scripted)
{
    formNo = form;
    fightScripted = scripted;
    battlePending = form;
    fieldLock = 1;
    fadeSpeed = 32;
    fadeGoal = 255;
    sfx(&sndKampf);
    music_to(-1);
}

/* Gegner auf der Karte beruehrt */
static int startFight(int form, int objIndex)
{
    if (invulT > 0 || scActive || fieldLock || battlePending >= 0) return 0;
    fightObj = objIndex;
    battle_start(form, 0);
    return 1;
}

static void battle_begin(void)
{
    const Formation *fo = &forms[formNo];
    int i, k, n = 0, order[4];
    battlePending = -1;
    for (i = 0; i < MAX_UNITS; i++) units[i].used = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    for (i = 0; i < MAX_POPS; i++) pops[i].t = 99;
    shots[0].len = shots[1].len = 0;
    arena_build(fo->arena);
    arena_style();
    /* die Gruppe rechts */
    for (i = 0; i < save.nparty; i++) {
        int h = save.party[i];
        Unit *u = &units[i];
        Stats s;
        hero_stats(h, &s);
        u->used = 1; u->side = 0; u->kind = (char)h; u->fig = (char)h;
        unit_name(u, heroDefs[h].name, 0);
        u->mhp = s.mhp; u->mmp = s.mmp; u->atk = s.atk; u->def = s.def; u->mag = s.mag; u->spd = s.spd;
        u->hp = save.hero[h].hp; u->mp = save.hero[h].mp;
        unit_clear(u);
        u->hx = u->x = heroHome[save.nparty - 1][i][0];
        u->hz = u->z = heroHome[save.nparty - 1][i][1];
        u->face = u->homeFace = 3072;
        fig_start_blend(&figs[h], F(4));
        u->lastBase = (signed char)base_pose(u);
    }
    /* die Gegner links, ein Endgegner steht in der Mitte */
    for (i = 0; i < 4; i++) if (fo->mons[i] >= 0) order[n++] = i;
    for (i = 1; i < n; i++) if (monDefs[(int)fo->mons[order[i]]].boss) { k = order[0]; order[0] = order[i]; order[i] = k; }
    for (i = 0; i < n; i++) {
        Unit *u = &units[FIRST_MON + i];
        int mk = fo->mons[order[i]], same = 0, before = 0;
        const MonDef *m = &monDefs[mk];
        for (k = 0; k < n; k++) if (fo->mons[order[k]] == mk) { same++; if (k < i) before++; }
        u->used = 1; u->side = 1; u->kind = (char)mk; u->fig = -1;
        unit_name(u, m->name, same > 1 ? 'A' + before : 0);
        u->hp = u->mhp = m->hp; u->mp = u->mmp = 0;
        u->atk = m->atk; u->def = m->def; u->mag = m->mag; u->spd = m->spd;
        unit_clear(u);
        u->hx = u->x = monSlots[n - 1][i][0];
        u->hz = u->z = monSlots[n - 1][i][1];
        u->face = u->homeFace = 1024;
        if (mk == MK_MOORWICHT) { u->fig = 3; fig_setup(&figs[3], M_MOORWICHT, FB_WICHT); }
        u->lastBase = (signed char)base_pose(u);
    }
    for (i = 0; i < MAX_UNITS; i++) if (units[i].used) units[i].wait = (short)((wait_time(&units[i], 100) * (40 + rnd(60))) / 100);
    xpGain = goldGain = nDrop = 0;
    fleeTries = 0;
    turn = -1;
    msgT = 0; flashT = 0; shakeT = 0;
    camOrbit = camOrbitGoal = 0;
    camEye.vx = 900; camEye.vy = -900; camEye.vz = -1700;
    camAt.vx = 0; camAt.vy = -100; camAt.vz = 0;
    music_to(fo->boss ? MU_BOSS : MU_KAMPF);
    /* wer auftaucht */
    msgText[0] = 0;
    for (i = 0; i < n && i < 2; i++) {
        if (i) str_cat(msgText, sizeof msgText, n == 2 ? " und " : ", ");
        str_cat(msgText, sizeof msgText, monDefs[(int)fo->mons[order[i]]].name);
    }
    if (n > 2) str_cat(msgText, sizeof msgText, " und mehr");
    str_cat(msgText, sizeof msgText, n > 1 ? " greifen an!" : " greift an!");
    msgT = F(80);
    state = S_BATTLE; stateT = 0;
    fadeGoal = 0;
    bset(B_INTRO);
}

/* zurueck auf die Karte: abblenden, dann battle_return */
static int fightOutcome;
static void battle_leave(int outcome)
{
    fightOutcome = outcome;
    battleLeaving = 1;
    fadeSpeed = 24;
    fadeGoal = 255;
}

static void battle_return(void)
{
    int i;
    battleLeaving = 0;
    /* LP und KP der Gruppe zurueck in den Spielstand */
    for (i = 0; i < save.nparty; i++) {
        HeroSave *hs = &save.hero[save.party[i]];
        if (fightOutcome != 0) { hs->hp = (short)(units[i].hp > 0 ? units[i].hp : 0); hs->mp = units[i].mp; }
    }
    fightResult = fightOutcome;
    state = S_FIELD; stateT = 0;
    style_setup();
    fadeGoal = 0; fadeSpeed = 16;
    musicOn = -2;
    if (fightOutcome == 0) {
        /* verloren: an der letzten Rast aufwachen, die Haelfte der Taler ist fort */
        if (scActive) script_end();
        save.gold /= 2;
        party_heal(1);
        map_load(save.restMap, save.restX, save.restY, save.restDir);
        invulT = 120;
        box_msg("Du erwachst an der letzten Rast. Die H{lfte deiner Taler ist fort.");
    } else {
        music_to(MP->music);
        if (fightObj >= 0) {
            FObj *o = &obj[fightObj];
            if (fightOutcome == 1) o->st = FS_DEAD;
            else { o->st = FS_STUN; o->wait = 180; }
        }
        invulT = fightOutcome == 2 ? 150 : 60;
        if (fightScripted && scActive) { scState = SC_RUN; }
    }
    fightObj = -1;
    fieldLock = 0;
    camera_snap();
}

static void battle_won(void)
{
    int i, h;
    sfx(&sndSieg);
    music_to(-1);
    save.gold += goldGain;
    for (i = 0; i < nDrop; i++) inv_add(dropItem[i], dropCount[i]);
    for (i = 0; i < save.nparty; i++) {
        HeroSave *hs;
        Stats before, after;
        int k;
        h = save.party[i];
        hs = &save.hero[h];
        hs->hp = (short)(units[i].hp > 0 ? units[i].hp : 0);
        hs->mp = units[i].mp;
        lvBefore[i] = hs->level;
        learned[i][0] = learned[i][1] = -1;
        hero_stats(h, &before);
        hs->xp = (short)clampi(hs->xp + xpGain, 0, 30000);
        while (hs->level < MAX_LEVEL && hs->xp >= xp_total(hs->level)) hs->level++;
        hero_stats(h, &after);
        if (hs->hp > 0) hs->hp = (short)(hs->hp + after.mhp - before.mhp);
        hs->mp = (short)(hs->mp + after.mmp - before.mmp);
        units[i].hp = hs->hp; units[i].mp = hs->mp; units[i].mhp = after.mhp; units[i].mmp = after.mmp;
        for (k = 0; k < 6; k++) {
            int sk = heroDefs[h].skills[k];
            if (sk < 0 || skills[sk].level <= lvBefore[i] || skills[sk].level > hs->level) continue;
            if (skills[sk].flag >= 0 && !flag_get(skills[sk].flag)) continue;
            if (learned[i][0] < 0) learned[i][0] = sk; else learned[i][1] = sk;
        }
        if (units[i].hp > 0) unit_anim(&units[i], A_WIN);
    }
}

/* Kandidaten fuer die Zielwahl, das vorderste zuerst */
static void target_list(int user, int skill)
{
    const Skill *s = &skills[skill];
    int i, k, side = units[user].side;
    tgtCount = 0;
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used) continue;
        if ((s->target == TG_ENEMY || s->target == TG_ENEMIES) && (u->side == side || u->hp <= 0)) continue;
        if ((s->target == TG_ALLY || s->target == TG_ALLIES) && (u->side != side || u->hp <= 0)) continue;
        if (s->target == TG_DEAD && (u->side != side || u->hp > 0)) continue;
        if (s->target == TG_SELF && i != user) continue;
        tgtList[tgtCount++] = i;
    }
    for (i = 1; i < tgtCount; i++)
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
    int h = units[turn].kind, k;
    listMode = mode;
    listCount = 0;
    if (mode == 0) {
        for (k = 0; k < 6; k++) {
            int s = heroDefs[h].skills[k];
            if (s >= 0 && hero_knows(h, s)) listItem[listCount++] = s;
        }
    } else {
        for (k = 0; k < QW_ITEMS; k++) if (save.inv[k] && items[k].kind == IK_USE && items[k].use >= 0) listItem[listCount++] = k;
    }
    if (!listCount) { sfx(&sndDeny); bmsg(mode ? "Kein passender Gegenstand" : "Noch nichts gelernt", 0); return; }
    if (listCursor >= listCount) listCursor = 0;
    listScroll = 0;
    bset(B_LIST);
}

static int list_skill(int i) { return listMode == 0 ? listItem[i] : items[listItem[i]].use; }

static int cmd_skill(int c)
{
    int h = units[turn].kind;
    return c == 0 ? heroDefs[h].attack : c == 3 ? SK_GUARD : c == 4 ? SK_FLEE : -1;
}

static int preview_delay(void)
{
    if (bstate == B_MENU) { int s = cmd_skill(cmdCursor); return s >= 0 ? skills[s].delay : 100; }
    if (bstate == B_LIST) return skills[list_skill(listCursor)].delay;
    if (bstate == B_TARGET) return skills[tgtSkill].delay;
    if (bstate == B_ACT && turn == cur.user) return skills[cur.skill].delay;
    return 100;
}

static void battle_input(void)
{
    Unit *u = &units[turn];
    if (bstate == B_MENU) {
        if (pad_repeat(0, PADLup))   { cmdCursor = (cmdCursor + 4) % 5; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { cmdCursor = (cmdCursor + 1) % 5; sfx(&sndMove); }
        if (pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (cmdCursor == 0) open_targets(heroDefs[(int)u->kind].attack, -1);
            if (cmdCursor == 1) { listCursor = 0; open_list(0); }
            if (cmdCursor == 2) { listCursor = 0; open_list(1); }
            if (cmdCursor == 3) { action_start(turn, SK_GUARD, -1, turn); bset(B_ACT); }
            if (cmdCursor == 4) { action_start(turn, SK_FLEE, -1, turn); bset(B_ACT); }
        }
    } else if (bstate == B_LIST) {
        if (pad_repeat(0, PADLup))   { listCursor = (listCursor + listCount - 1) % listCount; sfx(&sndMove); }
        if (pad_repeat(0, PADLdown)) { listCursor = (listCursor + 1) % listCount; sfx(&sndMove); }
        if (listCursor < listScroll) listScroll = listCursor;
        if (listCursor >= listScroll + 6) listScroll = listCursor - 5;
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); bset(B_MENU); }
        if (pad_pressed(0, PADRdown)) {
            int skill = list_skill(listCursor);
            int ok = listMode == 0 ? u->mp >= skills[skill].mp : save.inv[listItem[listCursor]] > 0;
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
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); bset(tgtSkill == heroDefs[(int)u->kind].attack && tgtItem < 0 ? B_MENU : B_LIST); }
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
    if (battleLeaving) { if (fade_done()) battle_return(); return; }
    bt += tick();
    if (msgT > 0) msgT -= tick();

    switch (bstate) {
    case B_INTRO:
        if (bt >= F(70) || (bt > F(10) && pad_pressed(0, PADRdown))) { msgT = 0; bset(B_NEXT); }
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
            if (u->courage > 0) u->courage--;
            if (u->broken > 0) u->broken--;
            if (u->roots > 0) u->roots--;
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
        if (u->side == 0) { cmdCursor = 0; bset(B_MENU); }
        else {
            if (u->kind == MK_MOORWICHT && !u->phase && u->hp * 2 < u->mhp) {
                u->phase = 1;
                u->spd = (short)(u->spd + 3);
                u->atk = (short)(u->atk + 4);
                bmsg("Der Moorwicht saugt das Moor in sich auf!", 0);
                msgT = F(90);
                flash(8, 40, 70, 60);
                shakeT = 20;
                sfx(&sndWurzel);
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
    case B_FLED:
        for (i = 0; i < FIRST_MON; i++) if (alive(i)) units[i].x += 14;
        if (bt >= F(30) && !battleLeaving) battle_leave(2);
        break;
    case B_WIN:
        if (bt == tick()) battle_won();
        if (bt >= F(50) && bt - tick() < F(50)) {
            for (i = 0; i < save.nparty; i++) if (save.hero[save.party[i]].level > lvBefore[i]) break;
            if (i < save.nparty) sfx(&sndStufe);
        }
        if (bt > F(70) && pad_pressed(0, PADRdown)) { sfx(&sndSelect); battle_leave(1); }
        break;
    case B_LOSE:
        if (bt == tick()) { sfx(&sndKo); music_to(-1); }
        if (bt > F(80) && pad_pressed(0, PADRdown)) { sfx(&sndSelect); battle_leave(0); }
        break;
    }
    if (pad_pressed(0, PADL1)) camOrbitGoal -= 384;
    if (pad_pressed(0, PADR1)) camOrbitGoal += 384;
    camOrbitGoal = clampi(camOrbitGoal, -768, 768);
}

/* Bewegung und Posen aller Figuren (jedes Bild) */
static void units_update(void)
{
    int i, k;
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used) continue;
        u->at = (short)(u->at + tick());
        if (u->hurt > 0) u->hurt--;
        if (u->anim == A_HURT && u->at > F(14)) unit_anim(u, A_IDLE);
        if (u->fig >= 0) {
            SVECTOR tgt[NB];
            int b = base_pose(u);
            if (b != u->lastBase) { if (u->anim == A_IDLE) unit_anim(u, A_IDLE); u->lastBase = (signed char)b; }
            figure_target(u, tgt);
            fig_apply(&figs[(int)u->fig], tgt, tick());
        }
        if (u->gone > 0 && u->gone < 40) {
            VECTOR c;
            u->gone++;
            unit_center(u, &c);
            if (u->gone < 30 && (frame & 1)) fx_add(C_PUFF, c.vx + rnd(60) - 30, c.vy + rnd(60) - 30, c.vz + rnd(40) - 20, 0, -20, 0, 20, 20, 4, 120, 110, 90, 1);
        }
        if (u->roots > 0 && (frame & 7) == 0) fx_add(C_ROOT, u->x + rnd(50) - 25, -4, u->z + rnd(50) - 25, 0, -4, 0, 16, 14, 0, 150, 120, 60, 1);
    }
    for (k = 0; k < 2; k++) {
        Shot *s = &shots[k];
        VECTOR p;
        int w;
        if (s->len <= 0) continue;
        s->t = (short)(s->t + tick());
        if (s->t >= s->len) { s->len = 0; continue; }
        w = (s->t << 12) / s->len;
        p.vx = s->x0 + (((s->x1 - s->x0) * w) >> 12);
        p.vy = s->y0 + (((s->y1 - s->y0) * w) >> 12) - ((isin(w >> 1) * 60) >> 12);
        p.vz = s->z0 + (((s->z1 - s->z0) * w) >> 12);
        if (s->fire) fx_add(C_FLAME, p.vx, p.vy, p.vz, 0, -10, 0, 10, 16, -1, 255, 140, 50, 1);
        else if (frame & 1) fx_add(C_SPARK, p.vx, p.vy, p.vz, 0, 0, 0, 6, 6, 0, 160, 160, 150, 1);
        fx_add(s->fire ? C_GLOW : C_PEBBLE, p.vx, p.vy, p.vz, 0, 0, 0, 2, s->fire ? 18 : 9, 0, s->fire ? 255 : 200, s->fire ? 170 : 190, s->fire ? 70 : 170, 1);
    }
    for (i = 0; i < MAX_POPS; i++) if (pops[i].t < 99) pops[i].t++;
    fx_update();
    if (flashT > 0) flashT--;
}

/* ---------------------------------------------------------------- Kamera */

static void cam_goal(long ax, long ay, long az, long dist, long height, int yaw)
{
    goalAt.vx = ax; goalAt.vy = ay; goalAt.vz = az;
    goalEye.vx = ax + ((isin(yaw) * dist) >> 12);
    goalEye.vy = ay + height;
    goalEye.vz = az + ((icos(yaw) * dist) >> 12);
}

static void bcam_follow(int k)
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
    int sway = (isin(frame * 6) * 110) >> 12;
    int yaw = 1940 + camOrbit + sway;
    camOrbit += (camOrbitGoal - camOrbit) / 8;
    if (bstate == B_ACT) {
        const Unit *u = &units[cur.user];
        const Unit *t = &units[(int)cur.tg[0]];
        long ax = (u->x + t->x) / 2, az = (u->z + t->z) / 4;
        int dist = 900;
        if ((cur.kind == ACT_SPELL || cur.kind == ACT_SHOT) && cur.t > F(18)) ax = (u->x + t->x * 2) / 3;
        if (cur.kind == ACT_GUARD || cur.kind == ACT_FLEE || cur.n > 1) { ax = u->x / 3; az = u->z / 4; dist = 1000; }
        cam_goal(ax, -100, az, dist, -300, yaw + (u->side == 0 ? -120 : 160));
    } else if (bstate == B_WIN) {
        long cx = 0, cz = 0;
        int i, n = 0;
        for (i = 0; i < FIRST_MON; i++) if (units[i].used) { cx += units[i].x; cz += units[i].z; n++; }
        if (n) { cx /= n; cz /= n; }
        cam_goal(cx, -140, cz, 560, -110, 2700 + (bt / 3) * 2);
    } else if (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET) {
        const Unit *u = &units[turn];
        cam_goal(u->x / 3, -100, u->z / 3, 960, -320, yaw);
    } else {
        cam_goal(0, -100, 0, 1000, -340, yaw);
    }
    bcam_follow(bstate == B_INTRO ? 3 : 5);
}

static void battle_camera_apply(void)
{
    VECTOR eye = camEye;
    if (shakeT > 0) { eye.vy += (shakeT & 1) ? shakeT * 2 : -shakeT * 2; shakeT--; }
    r3d_camera_lookat(&eye, &camAt);
}

/* ================================================================== Zeichnen: Karte */

static void draw_at(int mesh, long x, long y, long z, int yaw)
{
    VECTOR pos;
    SVECTOR rot;
    pos.vx = x; pos.vy = y; pos.vz = z;
    rot.vx = 0; rot.vy = (short)yaw; rot.vz = 0;
    r3d_draw_mesh(&meshes[mesh], &pos, &rot);
}

static void shadow_at(long x, long z, int r, int dark)
{
    VECTOR pos;
    pos.vx = x; pos.vy = 0; pos.vz = z;
    r3d_shadow(&pos, r, dark);
}

static void glow_at(long x, long y, long z, int size, int r, int g, int b)
{
    VECTOR pos;
    pos.vx = x; pos.vy = y; pos.vz = z;
    fx_quad(&pos, size, C_GLOW, r, g, b, 1, -20);
}

/* Truhe mit Deckel: das Scharnier sitzt an der Rueckseite, offen klappt er nach hinten */
static void draw_chest(const FObj *o, int open)
{
    VECTOR pos;
    SVECTOR rot;
    int s = isin(o->yaw), c = icos(o->yaw);
    draw_at(M_SCHATZKISTE, o->x, 0, o->z, o->yaw);
    pos.vx = o->x - ((23 * s) >> 12); pos.vy = -40; pos.vz = o->z - ((23 * c) >> 12);
    rot.vx = (short)(open ? 1300 : 0); rot.vy = o->yaw; rot.vz = 0;
    r3d_draw_mesh(&meshes[M_KISTENDECKEL], &pos, &rot);
}

/* Tier oder Gegner ohne Bones: huepft beim Gehen, schwebt, pickt */
static void draw_critter(int mesh, long x, long z, int yaw, int moving, int t)
{
    VECTOR pos;
    SVECTOR rot;
    pos.vx = x; pos.vy = 0; pos.vz = z;
    rot.vx = 0; rot.vy = (short)yaw; rot.vz = 0;
    switch (mesh) {
    case M_KRAEHE: pos.vy = -90 + ((isin(t * 60) * 10) >> 12); rot.vz = (short)((isin(t * 30) * 80) >> 12); break;
    case M_IRRWISCH: pos.vy = -100 + ((isin(t * 40) * 14) >> 12); break;
    case M_HUHN: case M_HENNE: if (!moving && (t & 63) < 12) rot.vx = DEG(30); break;
    }
    if (moving && mesh != M_KRAEHE && mesh != M_IRRWISCH) pos.vy -= (iabs(isin(t * 160)) * 6) >> 12;
    r3d_draw_mesh(&meshes[mesh], &pos, &rot);
    if (mesh == M_IRRWISCH) glow_at(x, pos.vy, z, 60, 120, 200, 150);
}

static void draw_objects(void)
{
    int i;
    for (i = 0; i < nObj; i++) {
        FObj *o = &obj[i];
        const QObj *q = qo(o);
        if (!o->on || !in_view(o->x, o->z, 1250)) continue;
        switch (o->kind) {
        case OB_PROP:
            if (o->mesh == M_MUEHLRAD) {
                VECTOR pos;
                SVECTOR rot;
                pos.vx = o->x; pos.vy = -110; pos.vz = o->z;
                rot.vx = (short)(flag_get(F_BACH) ? frame * 14 : 0); rot.vy = o->yaw; rot.vz = 0;
                r3d_draw_mesh(&meshes[M_MUEHLRAD], &pos, &rot);
                break;
            }
            draw_at(o->mesh, o->x, 0, o->z, o->yaw);
            if (o->mesh == M_MEILER && (frame & 7) == 0)
                fx_add(C_PUFF, o->x + rnd(40) - 20, -120, o->z + rnd(40) - 20, rnd(5) - 2, -14, rnd(5) - 2, 60, 26, 10, 46, 46, 50, 2);
            if (o->mesh == M_ESSE) glow_at(o->x, -60, o->z, 70, 200 + rnd(40), 90, 30);
            if (o->mesh == M_KAMIN) glow_at(o->x, -40, o->z, 80, 190 + rnd(40), 100, 40);
            break;
        case OB_NPC:
            shadow_at(o->x, o->z, 30, 90);
            if (o->fig >= 0) fig_draw(&figs[(int)o->fig], o->mesh, o->x, 0, o->z, o->yaw);
            else draw_critter(o->mesh, o->x, o->z, o->yaw, o->st == FS_WALK, o->t);
            break;
        case OB_CRITTER:
            shadow_at(o->x, o->z, 16, 70);
            draw_critter(o->mesh, o->x, o->z, o->yaw, o->st == FS_WALK, o->t);
            break;
        case OB_FOE:
            if (o->st == FS_DEAD) break;
            if (o->st == FS_STUN && (frame & 4)) break;
            shadow_at(o->x, o->z, 34, 90);
            draw_critter(o->mesh, o->x, o->z, o->yaw, o->st == FS_WALK || o->st == FS_CHASE, o->t);
            break;
        case OB_CHEST:
            shadow_at(o->x, o->z, 40, 80);
            draw_chest(o, flag_get(q->c));
            break;
        case OB_SHRINE:
            draw_at(M_BILDSTOCK, o->x, 0, o->z, o->yaw);
            glow_at(o->x, -150, o->z, 46 + ((isin(frame * 40) * 8) >> 12), 150, 130, 80);
            break;
        case OB_LOOK:
            if (q->c && ((frame + i * 37) & 127) < 20) {
                int k = ((frame + i * 37) & 127) < 10 ? ((frame + i * 37) & 127) : 20 - ((frame + i * 37) & 127);
                VECTOR p;
                p.vx = o->x; p.vy = -40; p.vz = o->z;
                fx_quad(&p, 8 + k, C_STAR, 25 * k, 24 * k, 18 * k, 1, -30);
            }
            break;
        }
    }
}

static void draw_party_field(void)
{
    int i;
    shadow_at(heroX, heroZ, 30, 100);
    fig_draw(&figs[0], M_GRETA, heroX, 0, heroZ, heroYaw);
    for (i = 0; i < 2 && i + 1 < save.nparty; i++) {
        int h = save.party[i + 1];
        shadow_at(fol[i].x, fol[i].z, 28, 90);
        fig_draw(&figs[h], M_GRETA + h, fol[i].x, 0, fol[i].z, fol[i].yaw);
    }
    if (strolch_follows()) {
        shadow_at(fol[2].x, fol[2].z, 20, 80);
        draw_critter(M_STROLCH, fol[2].x, fol[2].z, fol[2].yaw, fol[2].mode != FA_STAND, frame);
    }
}

static void draw_map_world(int party)
{
    VECTOR pos;
    SVECTOR rot;
    int cx, cz, i;
    viewC.vx = camLook.vx + ((isin(camYaw) * 260) >> 12);
    viewC.vz = camLook.vz + ((icos(camYaw) * 260) >> 12);
    rot.vx = rot.vy = rot.vz = 0;
    for (cz = 0; cz < nchz; cz++)
        for (cx = 0; cx < nchx; cx++) {
            Chunk *ch = &chunks[cz][cx];
            pos.vx = (long)(cx * CH + CH / 2) * T;
            pos.vz = (long)(MH - cz * CH - CH / 2) * T;
            pos.vy = 0;
            if (!ch->used || !in_view(pos.vx, pos.vz, CH * T / 2 + 1000)) continue;
            if (ch->used & 1) r3d_draw_mesh(&ch->floor, &pos, &rot);
            if (ch->used & 2) r3d_draw_mesh(&ch->block, &pos, &rot);
        }
    for (i = 0; i < nHouse; i++) {
        House *h = &houses[i];
        if (!in_view(h->cx, h->cz, 1600)) continue;
        pos.vx = h->cx; pos.vy = 0; pos.vz = h->cz;
        r3d_draw_mesh(&h->mesh, &pos, &rot);
    }
    draw_objects();
    if (party) draw_party_field();
    fx_draw();
}

/* Name des Ortes beim Betreten */
static int lastMapShown = -1, mapNameT;

static void draw_field_hud(void)
{
    if (mapNo != lastMapShown) { lastMapShown = mapNo; mapNameT = 150; }
    if (mapNameT > 0 && !scActive) {
        int w = txt_width(MP->name) + 28, a = mapNameT;
        mapNameT--;
        if (a > 20 || (frame & 1)) {
            win(160 - w / 2, 14, w, 20, 1);
            txt_center(160, 18, MP->name, TC_GOLD, LZ(1));
        }
    }
    draw_toast();
    draw_box();
}

/* ================================================================== Zeichnen: Kampf */

static void draw_rigid_monster(Unit *u)
{
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    const MonDef *md = &monDefs[(int)u->kind];
    int t = frame * 3 + u->name[0] * 37 + (int)(u->hz & 255), sx = md->scale * 1024, sy = sx, pitch = 0, roll = 0, i;
    long y = u->y - unit_float(u), knock = u->hurt > 0 ? -(u->hurt * u->hurt) / 3 : 0;

    switch (u->kind) {
    case MK_FRISCHLING: case MK_KEILER:
        sy += isin(t * 18) / 40;
        if (u->anim == A_RUN) pitch = DEG(8);
        if (u->anim == A_STRIKE) pitch = DEG(12);
        break;
    case MK_KRAEHE:
        y += (isin(t * 40) * 10) >> 12;
        roll = (isin(t * 20) * 90) >> 12;
        if (u->anim == A_STRIKE) { int a = u->at / 3; y += a < 10 ? a * 7 : 70 - (a - 10) * 7; pitch = DEG(30); }
        break;
    case MK_BORKENKAEFER: case MK_BORKENFUERST:
        y += (isin(t * 22) * 3) >> 12;
        if (u->anim == A_STRIKE) pitch = DEG(14);
        if (u->anim == A_CAST) pitch = -DEG(12);
        break;
    case MK_IRRWISCH:
        y += (isin(t * 14) * 16) >> 12;
        if (u->anim == A_CAST) y -= 30;
        break;
    case MK_MOORKROETE: case MK_SCHLAMMLING: {
        int s = isin(t * 16);
        sy += s / 12; sx -= s / 24;
        if (u->anim == A_STRIKE) { sy += 900; sx -= 500; }
        if (u->anim == A_CAST) { sy -= (isin(u->at * 40) * 600) >> 12; sx += 300; }
        break;
    }
    }
    if (u->anim == A_STRIKE) {
        int a = u->at / 3;
        knock += a < 8 ? a * 6 : a < 16 ? 48 - (a - 8) * 6 : 0;
    }
    if (u->gone) { int k = 4096 - u->gone * 128; if (k <= 0) return; sx = (sx * k) >> 12; sy = (sy * k) >> 12; y += u->gone; }
    if (u->sleep) { roll += DEG(10); }
    pos.vx = u->x + knock; pos.vy = y; pos.vz = u->z;
    rot.vx = (short)pitch; rot.vy = u->face; rot.vz = (short)roll;
    r3d_object_matrix(&w, &pos, &rot);
    for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * sx) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * sy) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * sx) >> 12);
    }
    r3d_draw_mesh_matrix(&meshes[(int)monMesh[(int)u->kind]], 0, &w);
    if (u->kind == MK_IRRWISCH) {
        int f = 170 + ((isin(t * 50) * 50) >> 12);
        if (u->gone) f = (f * (32 - u->gone)) / 32;
        if (f > 0) fx_quad(&pos, 70, C_GLOW, (f * 120) >> 8, f, (f * 150) >> 8, 1, -20);
    }
    if (u->shield && (frame & 1)) fx_quad(&pos, md->radius + 20, C_RING, 90, 70, 30, 1, -30);
}

static void draw_unit_figure(Unit *u)
{
    Fig *f = &figs[(int)u->fig];
    int mesh = u->side == 0 ? M_GRETA + u->kind : M_MOORWICHT;
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int i, k = 4096;
    long knock = u->hurt > 0 ? (u->hurt * u->hurt) / 4 : 0;
    if (u->side == 1) knock = -knock;
    if (u->gone) { k = 4096 - u->gone * 128; if (k <= 0) return; }
    pos.vx = u->x + knock; pos.vy = u->y + f->lift; pos.vz = u->z;
    rot.vx = 0; rot.vy = u->face; rot.vz = 0;
    r3d_object_matrix(&w, &pos, &rot);
    if (k != 4096) for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * k) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * k) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * k) >> 12);
    }
    r3d_draw_mesh_bones(&meshes[mesh], f->skel.mat, &w);
    /* Glanz an der Hand beim Zaubern und Benutzen; der Moorwicht glimmt, wenn er das Moor in sich hat */
    if (u->anim == A_CAST || u->anim == A_ITEM || (u->side == 1 && u->phase)) {
        VECTOR tip;
        int g = u->anim == A_CAST ? clampi(u->at * 3, 0, 200) : u->anim == A_ITEM ? 160 : 90 + ((isin(frame * 40) * 40) >> 12);
        hand_point(u, 34, &tip);
        if (u->side == 1) fx_quad(&tip, 40, C_GLOW, (g * 90) >> 8, (g * 200) >> 8, (g * 140) >> 8, 1, -30);
        else if (u->kind == 1) fx_quad(&tip, 30, C_GLOW, (g * 150) >> 8, (g * 230) >> 8, (g * 120) >> 8, 1, -30);
        else fx_quad(&tip, 26, C_GLOW, (g * 230) >> 8, (g * 180) >> 8, (g * 100) >> 8, 1, -30);
    }
}

static void draw_battle_world(void)
{
    const Arena *ar = &arenas[arenaNo];
    VECTOR pos;
    SVECTOR rot;
    int i;
    r3d_horizon(ar->sky[0], ar->sky[1], ar->sky[2], ar->fog[0], ar->fog[1], ar->fog[2]);
    pos.vx = 0; pos.vy = 0; pos.vz = 0;
    rot.vx = 0; rot.vy = 0; rot.vz = 0;
    r3d_draw_mesh(&ground, &pos, &rot);
    for (i = 0; i < nbprops; i++) draw_at(bprops[i].mesh, bprops[i].x, 0, bprops[i].z, bprops[i].rot);
    for (i = 0; i < MAX_UNITS; i++) {
        Unit *u = &units[i];
        if (!u->used || u->gone >= 32) continue;
        shadow_at(u->x, u->z, u->side == 0 ? 36 : monDefs[(int)u->kind].radius, u->gone ? 40 : 90);
        if (u->fig >= 0) draw_unit_figure(u);
        else draw_rigid_monster(u);
        if (u->courage && (frame & 3) == 0) { VECTOR c; unit_center(u, &c); fx_add(C_STAR, c.vx + rnd(40) - 20, c.vy - 40, c.vz, 0, -20, 0, 14, 6, 0, 200, 170, 70, 1); }
        if (u->poison && (frame & 7) == 0) { VECTOR c; unit_center(u, &c); fx_add(C_GLOW, c.vx + rnd(30) - 15, c.vy - 20, c.vz, 0, -16, 0, 18, 8, 0, 130, 50, 170, 1); }
        if (u->sleep && (frame & 15) == 0) { VECTOR c; unit_center(u, &c); fx_add(C_RING, c.vx, c.vy - 50, c.vz, 6, -14, 0, 30, 6, 2, 100, 110, 200, 1); }
    }
    fx_draw();
}

/* ---- Anzeigen ---- */

static int unit_screen(const Unit *u, int up, int *sx, int *sy)
{
    VECTOR p;
    p.vx = u->x; p.vy = u->y - unit_float(u) - unit_head(u) - up; p.vz = u->z;
    return r3d_project(&p, sx, sy) > 0;
}

static void draw_pointer(const Unit *u)
{
    int sx, sy;
    if (!unit_screen(u, 14, &sx, &sy)) return;
    sy -= (iabs(isin(frame * 60)) * 8) >> 12;
    txt_draw(sx - 4, sy - 12, "`", TC_GOLD, 13);
}

static void draw_overlays(void)
{
    int i, sx, sy;
    char b[12];
    if (bstate == B_MENU || bstate == B_LIST) draw_pointer(&units[turn]);
    if (bstate == B_TARGET) {
        for (i = 0; i < tgtCount; i++) {
            const Unit *u = &units[tgtList[i]];
            if (!group_target(tgtSkill) && i != tgtCursor) continue;
            draw_pointer(u);
            if (u->side == 1 && unit_screen(u, 6, &sx, &sy)) hud_bar(sx - 16, sy, 32, 4, u->hp, u->mhp, 240, 90, 70, 14);
        }
    }
    for (i = 0; i < MAX_POPS; i++) {
        Popup *pp = &pops[i];
        const Unit *u;
        int col;
        if (pp->t >= 60 || pp->unit < 0) continue;
        u = &units[(int)pp->unit];
        if (!unit_screen(u, 0, &sx, &sy)) continue;
        sy -= (pp->t < 10 ? pp->t * 2 : 20 + (pp->t - 10) / 3) + pp->row * 12;
        sx = clampi(sx, 40, GFX_SCREEN_W - 40);
        if (pp->kind == PK_WORD) { txt_center(sx, sy - 2, words[(int)pp->word], TC_GOLD, 13); continue; }
        b[0] = 0;
        str_num(b, sizeof b, pp->value);
        col = pp->kind == PK_HEAL ? TC_GREEN : pp->kind == PK_MP ? TC_BLUE : u->side == 0 ? TC_RED : TC_WHITE;
        txt_center(sx, sy, b, col, 13);
    }
    if (flashT > 0) light_rect((flashR * flashT) / 6, (flashG * flashT) / 6, (flashB * flashT) / 6);
}

/* Leiste oben: wer ist wann dran? */
static void draw_order(void)
{
    signed char ord[8];
    int n, i, mark = -1, delay = preview_delay(), actor;
    if (turn < 0 || bstate == B_WIN || bstate == B_LOSE || bstate == B_INTRO || bstate == B_FLED) return;
    if (bstate == B_WAIT && (waitNext == B_WIN || waitNext == B_LOSE)) return;
    actor = (bstate == B_TURN || bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET || bstate == B_ACT) && alive(turn) ? turn : -1;
    n = order_preview(actor, delay, ord, 8);
    for (i = 1; i < n; i++) if (ord[i] == turn) { mark = i; break; }
    for (i = 0; i < n; i++) {
        const Unit *u = &units[(int)ord[i]];
        int x = 10 + i * 24, y = 6, icon = u->side == 0 ? u->kind : monDefs[(int)u->kind].icon;
        icon20(icon, x, y, 6);
        if (i == 0) gfx_rect(x - 2, y - 2, 24, 24, 255, 220, 110, 7);
        else if (u->side == 0) gfx_rect(x - 1, y - 1, 22, 22, 70, 100, 190, 7);
        else gfx_rect(x - 1, y - 1, 22, 22, 150, 60, 60, 7);
        if (i == mark && (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET)) icon8(I8_MARK, x + 6, y + 22, 6);
    }
}

static void draw_party_panel(void)
{
    int i, z = LZ(1);
    char b[16];
    win(110, 166, 204, 14 + save.nparty * 18, 1);
    for (i = 0; i < save.nparty; i++) {
        const Unit *u = &units[i];
        int y = 172 + i * 18, low = u->hp * 4 < u->mhp;
        if (i == turn && (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET)) win_bar(114, y, 196, 1);
        txt_draw(118, y, u->name, u->hp <= 0 ? TC_RED : i == turn ? TC_GOLD : TC_WHITE, z);
        if (u->sleep) icon8(I8_SLEEP, 164, y + 2, z + 1);
        else if (u->poison) icon8(I8_POISON, 164, y + 2, z + 1);
        else if (u->roots) icon8(I8_ROOTS, 164, y + 2, z + 1);
        if (u->courage) icon8(I8_COURAGE, 174, y + 2, z + 1);
        b[0] = 0; str_num(b, sizeof b, u->hp > 0 ? u->hp : 0); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, u->mhp);
        txt_right(246, y, b, low ? TC_RED : TC_WHITE, z);
        hud_bar(188, y + 12, 58, 3, u->hp > 0 ? u->hp : 0, u->mhp, low ? 250 : 110, low ? 90 : 220, 90, z + 1);
        txt_draw(254, y, "KP", TC_DIM, z);
        txt_num(304, y, u->mp, TC_WHITE, z);
        hud_bar(270, y + 12, 34, 3, u->mp, u->mmp, 90, 150, 255, z + 1);
    }
}

static void top_msg(const char *s)
{
    int w = txt_width(s) + 24;
    if (w > 304) w = 304;
    win(160 - w / 2, 34, w, 20, 1);
    txt_center(160, 38, s, TC_WHITE, LZ(1));
}

static void draw_battle_hud(void)
{
    int i, z0 = LZ(0), z1 = LZ(1);
    char b[48];
    draw_order();
    if (bstate == B_WIN && bt > F(50)) {
        int y = 44;
        win(24, 20, 272, 40 + save.nparty * 26 + (nDrop ? 14 : 0), 0);
        txt_center(160, 26, "Sieg!", TC_GOLD, z0);
        b[0] = 0; str_cat(b, sizeof b, "Erfahrung +"); str_num(b, sizeof b, xpGain);
        txt_draw(40, y - 4, b, TC_WHITE, z0);
        b[0] = 0; str_num(b, sizeof b, goldGain); str_cat(b, sizeof b, " Taler");
        txt_right(278, y - 4, b, TC_WHITE, z0);
        y += 14;
        for (i = 0; i < save.nparty; i++) {
            int h = save.party[i], lv = save.hero[h].level;
            icon20(h, 36, y, z0 + 1);
            txt_draw(62, y, heroDefs[h].name, TC_WHITE, z0);
            b[0] = 0; str_cat(b, sizeof b, "Stufe ");
            if (lv > lvBefore[i]) { str_num(b, sizeof b, lvBefore[i]); str_cat(b, sizeof b, " > "); }
            str_num(b, sizeof b, lv);
            txt_draw(124, y, b, lv > lvBefore[i] ? TC_GREEN : TC_DIM, z0);
            if (learned[i][0] >= 0) {
                b[0] = 0; str_cat(b, sizeof b, "Neu: "); str_cat(b, sizeof b, skills[learned[i][0]].name);
                if (learned[i][1] >= 0) { str_cat(b, sizeof b, ", "); str_cat(b, sizeof b, skills[learned[i][1]].name); }
                txt_draw(124, y + 11, b, TC_GOLD, z0);
            }
            y += 26;
        }
        if (nDrop) {
            int x = 40;
            txt_draw(x, y, "Gefunden:", TC_DIM, z0);
            x += txt_width("Gefunden:") + 6;
            for (i = 0; i < nDrop && x < 270; i++) {
                b[0] = 0; str_cat(b, sizeof b, items[(int)dropItem[i]].name);
                if (dropCount[i] > 1) { str_cat(b, sizeof b, " *"); str_num(b, sizeof b, dropCount[i]); }
                if (i + 1 < nDrop) str_cat(b, sizeof b, ",");
                x += txt_draw(x, y, b, TC_WHITE, z0) + 6;
            }
        }
        if (bt > F(70) && (frame & 32)) txt_center(160, 222, "X  weiter", TC_GOLD, z0);
        return;
    }
    if (bstate == B_LOSE && bt > F(50)) {
        win(50, 84, 220, 52, 0);
        txt_center(160, 92, "Die Gruppe ist ersch|pft ...", TC_WHITE, z0);
        if (bt > F(80)) txt_center(160, 112, "X  aufwachen", TC_GOLD, z0);
        return;
    }
    if (bstate == B_FLED) { top_msg("Die Gruppe l{uft davon!"); return; }
    /* oben: was geschieht, was ein Befehl tut, wen man waehlt */
    if (bstate == B_LIST) top_msg(listMode == 0 ? skills[list_skill(listCursor)].desc : items[listItem[listCursor]].desc);
    else if (bstate == B_TARGET) {
        if (group_target(tgtSkill)) top_msg(skills[tgtSkill].target == TG_ENEMIES ? "Alle Gegner" : "Die ganze Gruppe");
        else {
            const Unit *u = &units[tgtList[tgtCursor]];
            b[0] = 0; str_cat(b, sizeof b, u->name);
            if (u->side == 0) { str_cat(b, sizeof b, "   LP "); str_num(b, sizeof b, u->hp); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, u->mhp); }
            top_msg(b);
        }
    } else if (msgT > 0) top_msg(msgText);
    if (bstate == B_MENU || bstate == B_LIST || bstate == B_TARGET) {
        const Unit *u = &units[turn];
        const HeroDef *d = &heroDefs[(int)u->kind];
        static const char *const cmd[5] = { 0, 0, "Gegenst{nde", "Abwehr", "Flucht" };
        win(6, 166, 100, 68, 1);
        for (i = 0; i < 5; i++) {
            const char *s = i == 0 ? skills[(int)d->attack].name : i == 1 ? d->menu : cmd[i];
            int y = 171 + i * 12;
            if (i == cmdCursor) win_bar(10, y, 92, 1);
            txt_draw(18, y, s, i == cmdCursor ? TC_GOLD : (i == 4 && (fightScripted || forms[formNo].boss)) ? TC_GREY : TC_WHITE, z1);
        }
    }
    if (bstate == B_LIST || (bstate == B_TARGET && (tgtItem >= 0 || tgtSkill != heroDefs[(int)units[turn].kind].attack))) {
        const Unit *u = &units[turn];
        int rows = listCount < 6 ? listCount : 6, y0 = 160 - (12 + rows * 12);
        win(110, y0, 204, 10 + rows * 12, 0);
        for (i = listScroll; i < listCount && i < listScroll + 6; i++) {
            int sk = list_skill(i), y = y0 + 5 + (i - listScroll) * 12, ok;
            ok = listMode == 0 ? u->mp >= skills[sk].mp : 1;
            if (i == listCursor) win_bar(114, y, 196, 0);
            txt_draw(122, y, listMode == 0 ? skills[sk].name : items[listItem[i]].name, i == listCursor ? TC_GOLD : ok ? TC_WHITE : TC_GREY, z0);
            b[0] = 0;
            if (listMode == 0) { str_num(b, sizeof b, skills[sk].mp); str_cat(b, sizeof b, " KP"); }
            else { str_cat(b, sizeof b, "*"); str_num(b, sizeof b, save.inv[listItem[i]]); }
            txt_right(304, y, b, ok ? TC_DIM : TC_GREY, z0);
        }
        if (listCount > 6) txt_draw(296, y0 - 4, listScroll + 6 < listCount ? "`" : "^", TC_DIM, z0);
    }
    draw_party_panel();
}

/* ================================================================== Titel */

static int titleCursor, titleGo, endLeaving;

static void to_title(void)
{
    state = S_TITLE; stateT = 0;
    titleCursor = hasSave ? 1 : 0;
    titleGo = 0;
    if (scActive) script_end();
    map_load(0, QW_START_X, QW_START_Y, QW_START_DIR);      /* Lindenau als Hintergrund */
    r3d_set_fog(1700, 2500, 62, 84, 52);                    /* oben steht das Logo: nicht so weit sehen */
    r3d_set_draw_distance(2500);
    heroX = heroZ = -100000;
    music_to(MU_TITEL);
    fadeSpeed = 16;
    fadeGoal = 0;
}

static void title_update(void)
{
    stateT++;
    objs_refresh();
    objs_update();
    if ((frame & 1) == 0) water_update();
    fx_update();
    if (titleGo) {
        if (!fade_done()) return;
        if (titleGo == 1) {
            new_game();
            tempo = 0; textFast = 0;
            map_load(QW_START_MAP, QW_START_X, QW_START_Y, QW_START_DIR);
            state = S_FIELD; stateT = 0;
            script_start(S_INTRO, -1);
        } else {
            /* den Spielstand frisch von der Karte: im Speicher kann ein spaeterer Stand stehen */
            if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != SAVE_VERSION) {
                hasSave = 0; titleGo = 0; new_game(); fadeGoal = 0; sfx(&sndDeny);
                return;
            }
            tempo = save.tempo & 1; textFast = (save.tempo >> 1) & 1;
            map_load(save.map, save.px, save.py, save.dir);
            state = S_FIELD; stateT = 0;
        }
        titleGo = 0;
        fadeGoal = 0;
        return;
    }
    if (stateT < 30) return;
    if (pad_repeat(0, PADLup) || pad_repeat(0, PADLdown)) { titleCursor ^= 1; sfx(&sndMove); }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
        if (titleCursor == 1 && !hasSave) { sfx(&sndDeny); return; }
        sfx(&sndSelect);
        titleGo = titleCursor + 1;
        fadeGoal = 255;
    }
}

static void draw_title(void)
{
    static const char *const entries[2] = { "Neues Spiel", "Weiter" };
    int i, z = LZ(1), w = logoTex.w, h = logoTex.h;
    gfx_sprite_part(&logoTex, 160 - w / 2, 34, 0, 0, w, h, LZ(1) + 1);
    txt_center(160, 34 + h + 4, "Zwei D|rfer, ein Fluss und keine Br}cke", TC_WHITE, z);
    win(110, 150, 100, 40, 1);
    for (i = 0; i < 2; i++) {
        int y = 157 + i * 14, col = i == 1 && !hasSave ? TC_GREY : i == titleCursor ? TC_GOLD : TC_WHITE;
        if (i == titleCursor) win_bar(114, y, 92, 1);
        txt_center(160, y, entries[i], col, z);
    }
    txt_center(160, 222, "Eine Vorlage der PS1 IDE", TC_DIM, z);
}

/* Kamera kreist langsam ueber dem Dorf */
static void title_camera(void)
{
    VECTOR eye, at;
    int a = frame * 3;
    at.vx = (long)MW * T / 2; at.vy = -40; at.vz = (long)MH * T / 2 - 200;
    eye.vx = at.vx - ((isin(a) * 1180) >> 12);
    eye.vy = -830;
    eye.vz = at.vz - ((icos(a) * 1180) >> 12);
    camLook = at; camYaw = a;
    r3d_camera_lookat(&eye, &at);
}

/* ================================================================== Abspann */

static const char *const credits[] = {
    "BR]CKENSCHLAG", "", "Lindenau und Birkenfeld, im Herbst", "", "",
    "Greta", "Zimmerin auf der Walz", "",
    "Alwine", "Kr{uterfrau im Eichwald", "",
    "Fips und Strolch", "ein Lausbub und sein Hund", "",
    "Anselm", "B}rgermeister von Lindenau", "",
    "Wendelin", "M}ller in Birkenfeld", "",
    "Lene und Jakob", "schreiben sich jetzt jeden Tag", "",
    "Korbinian, Hanne, Rosa, Veit", "Schmied, Kr{merin, Wirtin, K|hler", "",
    "Ottokar, Marthe, Dorle", "Wirt, Torfstecherin, Mutter", "",
    "Minka", "wieder daheim", "",
    "Der Moorwicht", "h}tet sein Moor, jetzt mit Bach", "", "",
    "Eine Vorlage der PS1 IDE", "Figuren, Orte und Musik sind erfunden.", "", "", "",
    "Ende",
};
#define NCREDITS ((int)(sizeof credits / sizeof credits[0]))

static void ending_update(void)
{
    if (stateT == 0) { music_to(MU_FEST); fadeGoal = 0; endLeaving = 0; }
    stateT++;
    fieldLock = 1;
    objs_refresh();
    objs_update();
    fig_field(&figs[0], FA_STAND, 0);
    if ((frame & 1) == 0) water_update();
    fx_update();
    if (endLeaving) { if (fade_done()) to_title(); return; }
    if (stateT > NCREDITS * 32 + 200 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
        sfx(&sndSelect);
        endLeaving = 1;
        fadeGoal = 255;
    }
}

static void ending_camera(void)
{
    VECTOR eye, at;
    int a = 2048 + stateT * 2;
    at.vx = heroX; at.vy = -60; at.vz = heroZ;
    eye.vx = at.vx - ((isin(a) * 1000) >> 12);
    eye.vy = -760;
    eye.vz = at.vz - ((icos(a) * 1000) >> 12);
    camLook = at; camYaw = a;
    r3d_camera_lookat(&eye, &at);
}

static void draw_credits(void)
{
    int i, scroll = stateT / 2, last = 240 - scroll + (NCREDITS - 1) * 14;
    if (last < 112) scroll -= 112 - last;                   /* "Ende" bleibt in der Mitte stehen */
    hud_panel(48, 0, 224, 240, LZ(1) + 3);
    for (i = 0; i < NCREDITS; i++) {
        int y = 240 - scroll + i * 14;
        int title = i == 0 || i == NCREDITS - 1 || (i > 4 && credits[i - 1][0] == 0 && credits[i][0]);
        if (y < -12 || y > 240) continue;
        txt_center(160, y, credits[i], title ? TC_GOLD : TC_WHITE, LZ(1));
    }
}

/* ================================================================== Laden und Hauptschleife */

static u_long *const meshData[M_COUNT] = {
    (u_long *)ASSET_GRETA, (u_long *)ASSET_ALWINE, (u_long *)ASSET_FIPS, (u_long *)ASSET_ANSELM, (u_long *)ASSET_ROSA,
    (u_long *)ASSET_KORBINIAN, (u_long *)ASSET_HANNE, (u_long *)ASSET_LENE, (u_long *)ASSET_VEIT, (u_long *)ASSET_WENDELIN,
    (u_long *)ASSET_JAKOB, (u_long *)ASSET_MARTHE, (u_long *)ASSET_DORLE, (u_long *)ASSET_OTTOKAR, (u_long *)ASSET_KNECHT,
    (u_long *)ASSET_MAGD, (u_long *)ASSET_BUB, (u_long *)ASSET_MOORWICHT,
    (u_long *)ASSET_STROLCH, (u_long *)ASSET_MINKA, (u_long *)ASSET_HUHN, (u_long *)ASSET_HENNE,
    (u_long *)ASSET_FRISCHLING, (u_long *)ASSET_KEILER, (u_long *)ASSET_KRAEHE, (u_long *)ASSET_BORKENKAEFER,
    (u_long *)ASSET_BORKENFUERST, (u_long *)ASSET_IRRWISCH, (u_long *)ASSET_MOORKROETE, (u_long *)ASSET_SCHLAMMLING,
    (u_long *)ASSET_WALDBAUM, (u_long *)ASSET_OBSTBAUM, (u_long *)ASSET_WALDTANNE, (u_long *)ASSET_WEISSBIRKE,
    (u_long *)ASSET_LINDE, (u_long *)ASSET_HASEL, (u_long *)ASSET_FINDLING, (u_long *)ASSET_SCHILF, (u_long *)ASSET_BAUMSTUMPF,
    (u_long *)ASSET_BIERFASS, (u_long *)ASSET_KISTENSTAPEL, (u_long *)ASSET_DORFLATERNE, (u_long *)ASSET_ZIEHBRUNNEN,
    (u_long *)ASSET_DORFBANK, (u_long *)ASSET_MOORBAUM,
    (u_long *)ASSET_ALTEICHE, (u_long *)ASSET_MEILER, (u_long *)ASSET_WEGWEISER, (u_long *)ASSET_BILDSTOCK,
    (u_long *)ASSET_MUEHLRAD, (u_long *)ASSET_HOLZSTOSS, (u_long *)ASSET_PFEILERSTUMPF, (u_long *)ASSET_STEGPFOSTEN,
    (u_long *)ASSET_GELAENDER, (u_long *)ASSET_SCHATZKISTE, (u_long *)ASSET_KISTENDECKEL, (u_long *)ASSET_DAMM,
    (u_long *)ASSET_TRESEN, (u_long *)ASSET_WIRTSTISCH, (u_long *)ASSET_HOCKER, (u_long *)ASSET_REGAL, (u_long *)ASSET_KAMIN,
    (u_long *)ASSET_AMBOSS, (u_long *)ASSET_ESSE, (u_long *)ASSET_KRAMBUDE, (u_long *)ASSET_HEUWAGEN, (u_long *)ASSET_KAHN,
};

typedef struct { u_char *data; SoundSample *s; } SoundAsset;
static const SoundAsset soundData[] = {
    { (u_char *)ASSET_MENU_MOVE, &sndMove }, { (u_char *)ASSET_MENU_SELECT, &sndSelect }, { (u_char *)ASSET_MENU_BACK, &sndBack },
    { (u_char *)ASSET_DENY, &sndDeny }, { (u_char *)ASSET_TEXT, &sndText }, { (u_char *)ASSET_TRUHE, &sndTruhe },
    { (u_char *)ASSET_TALER, &sndTaler }, { (u_char *)ASSET_TUER, &sndTuer }, { (u_char *)ASSET_HAMMER, &sndHammer },
    { (u_char *)ASSET_HIEB, &sndHieb }, { (u_char *)ASSET_SCHUSS, &sndSchuss }, { (u_char *)ASSET_BISS, &sndBiss },
    { (u_char *)ASSET_ZAUBER, &sndZauber }, { (u_char *)ASSET_HEILUNG, &sndHeilung }, { (u_char *)ASSET_GIFT, &sndGift },
    { (u_char *)ASSET_WURZEL, &sndWurzel }, { (u_char *)ASSET_FEUER, &sndFeuer }, { (u_char *)ASSET_TOD, &sndTod },
    { (u_char *)ASSET_KO, &sndKo }, { (u_char *)ASSET_SIEG, &sndSieg }, { (u_char *)ASSET_STUFE, &sndStufe },
    { (u_char *)ASSET_FLUCHT, &sndFlucht }, { (u_char *)ASSET_ANGRIFF, &sndKampf }, { (u_char *)ASSET_QUEST, &sndQuest },
    { (u_char *)ASSET_BELLEN, &sndBellen }, { (u_char *)ASSET_PLATSCH, &sndPlatsch },
};

static void load_assets(void)
{
    int i;
    gfx_load_tim((u_long *)ASSET_ATLAS, &atlasTex);
    gfx_load_tim((u_long *)ASSET_FONT, &fontTex);
    gfx_load_tim((u_long *)ASSET_FX, &fxTex);
    gfx_load_tim((u_long *)ASSET_BILDER, &picTex);
    gfx_load_tim((u_long *)ASSET_LOGO, &logoTex);
    for (i = 0; i < M_COUNT; i++) mesh_load(&meshes[i], meshData[i]);
    for (i = 0; i < (int)(sizeof soundData / sizeof soundData[0]); i++) sound_load_vag(soundData[i].data, soundData[i].s);
    for (i = 0; i < HEROES; i++) fig_setup(&figs[i], M_GRETA + i, heroDefs[i].body);
}

/* ein Schritt der Spiellogik (1/60 Sekunde) */
static void step(void)
{
    frame++;
    switch (state) {
    case S_TITLE: title_update(); break;
    case S_FIELD:
        save.frames++;
        if (battlePending >= 0) {
            if (fade_done()) { battle_begin(); break; }
            fig_field(&figs[0], FA_STAND, 0);
            break;
        }
        field_update();
        if (state == S_FIELD) script_update();
        fx_update();
        break;
    case S_MENU: save.frames++; menu_update(); break;
    case S_SHOP: save.frames++; shop_update(); break;
    case S_BATTLE:
        save.frames++;
        battle_update();
        if (state == S_BATTLE) { units_update(); battle_camera(); }
        break;
    case S_ENDING: ending_update(); break;
    }
    fade_update();
}

static void draw(void)
{
    switch (state) {
    case S_TITLE:
        title_camera();
        draw_map_world(0);
        draw_title();
        break;
    case S_FIELD: case S_MENU: case S_SHOP:
        r3d_camera_lookat(&camPos, &camLook);
        draw_map_world(1);
        if (state == S_FIELD) draw_field_hud();
        else if (state == S_MENU) draw_menu();
        else draw_shop();
        break;
    case S_BATTLE:
        battle_camera_apply();
        draw_battle_world();
        draw_overlays();
        draw_battle_hud();
        break;
    case S_ENDING:
        ending_camera();
        draw_map_world(1);
        draw_credits();
        break;
    }
    draw_fade();
    txt_flush();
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
    r3d_set_clip(1);
    hasSave = card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == SAVE_VERSION;
    if (!hasSave) new_game();
    fadeLevel = 255;
    to_title();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps < 1) steps = 1;
        if (steps > 2) steps = 2;                   /* lieber kurz langsamer als ein Aufschaukeln */
        for (i = 0; i < steps; i++) {
            padMute = i > 0;
            bonesNow = i == steps - 1;
            step();
        }
        padMute = 0;
        bonesNow = 1;
        draw();
        gfx_frame_end();
    }
    return 0;
}
