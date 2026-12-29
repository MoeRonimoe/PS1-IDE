/* Die drei Ebenen von KATZENSPRUNG als Text-Karten (32 x 32 Felder, ein Feld = 1,28 m).
 * Erzeugt von tools/gen-assets/sneak-levels.js (prueft auch Wege und Erreichbarkeit).
 *
 * hoch (halten Weg und Sicht auf):
 *   #  Wand / Hauswand   M  Gartenmauer   H  Hecke   B  Buecherregal   E  Ausgang
 *   S  Schrank (Versteck)   G  Gebuesch (Versteck)   c  Statue   C  Standuhr (sichert)
 *   U  Springbrunnen   D  Tuer   Q  verschlossene Tuer (Dietrich)
 * niedrig (halten den Weg auf, verdecken nur, wer sich duckt):
 *   h  Beet   T  Tisch   O  Sofa   k  Kiste   o  Pflanzkuebel   X  Tresor   P  Gemaelde
 * nur der Weg:  ~  Wasser   l  Lampe (innen)   p  Laterne (Park)
 * Boeden:  .  Rasen / Parkett   ,  Kies (laut)   _  Teppich (leise)   :  Stein   =  Dielen (knarren)
 *          w  Bretter   m  Mondlicht (Fenster)   s  Lichtschalter   F  Sicherungskasten   @  Start
 * Funde:   1 Kiesel  2 Aether  3 Schluessel  4 Notiz  5 Ring  6 Taschenuhr  7 Geldboerse
 *          8 Silberbesteck  9 Perlenkette
 *
 * Wachen: Art w Wachmann, d Hund, b Diener, k Oberwachtmeister (Taschenlampe);
 * Wegpunkte mit Wartezeit (1/10 s) und Blickrichtung (0 N ... 7 NW, -1 = Laufrichtung).
 */
#ifndef LEVELS_H
#define LEVELS_H

#define KZ_W 32
#define KZ_H 32
#define KZ_LEVELS 3
#define KZ_MAXGUARDS 6
#define KZ_MAXWAY 12

typedef struct { signed char x, y; unsigned char wait; signed char look; } KzWay;
typedef struct { char kind; signed char nway; const char *name; const KzWay *way; } KzGuard;
typedef struct { signed char x, y; const char *text; } KzNote;
typedef struct {
    const char    *name, *sub;
    const char    *rows[KZ_H];
    signed char    startX, startY, startDir;  /* Richtung 0 N, 2 O, 4 S, 6 W */
    unsigned char  outdoor;                   /* 1 = Park: Rasen, Hecken, Mondlicht */
    unsigned char  ambR, ambG, ambB;          /* Grundlicht                        */
    signed char    nguards, nnotes;
    const KzGuard *guards;
    const KzNote  *notes;
    unsigned char  code[3];                   /* Zahlen des Tresors                */
} KzLevel;

static const KzWay kzWay0_0[] = {
    { 12, 4, 20, 6 }, { 13, 10, 0, -1 }, { 12, 14, 0, -1 }, { 12, 19, 0, -1 }, { 15, 27, 40, 4 }, { 15, 27, 25, 2 }, { 15, 27, 25, 6 }, { 19, 19, 0, -1 }, { 19, 12, 0, -1 }, { 18, 6, 0, -1 }, { 19, 4, 20, 2 },
};
static const KzWay kzWay0_1[] = {
    { 16, 3, 50, 4 }, { 16, 3, 30, 3 }, { 16, 3, 50, 4 }, { 16, 3, 30, 5 },
};
static const KzWay kzWay0_2[] = {
    { 21, 8, 10, -1 }, { 29, 8, 10, -1 }, { 29, 12, 0, -1 }, { 24, 11, 10, -1 }, { 21, 11, 0, -1 },
};
static const KzGuard kzGuards0[] = {
    { 'w', 11, "ERNST", kzWay0_0 },
    { 'w', 4, "BRUNO", kzWay0_1 },
    { 'd', 5, "HASSO", kzWay0_2 },
};
static const KzNote kzNotes0[] = {
    { 24, 25, "ZETTEL AM SCHUPPENTOR:\nDER SCHLUESSEL ZUM WINTERGARTEN\nHAENGT HINTEN AN DER WAND.\nHAUPTSCHALTER DER LATERNEN\nNICHT ANFASSEN!\n          - GAERTNER POHL" },
};

static const KzWay kzWay1_0[] = {
    { 15, 10, 30, 0 }, { 20, 11, 20, 1 }, { 20, 21, 20, 3 }, { 15, 22, 30, 4 }, { 11, 21, 20, 5 }, { 11, 11, 20, 7 },
};
static const KzWay kzWay1_1[] = {
    { 11, 2, 20, 6 }, { 20, 3, 0, -1 }, { 20, 6, 20, 2 }, { 11, 6, 0, -1 }, { 8, 4, 0, -1 }, { 2, 9, 30, 4 }, { 8, 4, 0, -1 }, { 11, 6, 10, 0 },
};
static const KzWay kzWay1_2[] = {
    { 27, 20, 40, 4 }, { 24, 15, 30, 0 }, { 26, 12, 0, -1 }, { 12, 12, 0, -1 }, { 5, 12, 0, -1 }, { 2, 15, 30, 7 }, { 7, 21, 20, 4 }, { 5, 12, 0, -1 }, { 12, 12, 0, -1 }, { 26, 12, 0, -1 },
};
static const KzWay kzWay1_3[] = {
    { 24, 12, 30, 6 }, { 29, 12, 30, 2 },
};
static const KzGuard kzGuards1[] = {
    { 'w', 6, "KARL", kzWay1_0 },
    { 'w', 8, "OTTO", kzWay1_1 },
    { 'b', 10, "ANTON", kzWay1_2 },
    { 'w', 2, "FRANZ", kzWay1_3 },
};
static const KzNote kzNotes1[] = {
    { 7, 9, "IM BUCH \"ZAHLEN UND ZINSEN\":\nTRESOR ARBEITSZIMMER\n      17 - 42 - 8\nDER KONSUL VERGISST ZAHLEN,\nABER NIE SEIN GELD." },
};

static const KzWay kzWay2_0[] = {
    { 3, 16, 40, 6 }, { 14, 16, 0, -1 }, { 28, 16, 40, 2 }, { 28, 13, 20, 0 }, { 17, 13, 0, -1 }, { 3, 17, 0, -1 },
};
static const KzWay kzWay2_1[] = {
    { 24, 26, 40, 4 }, { 25, 21, 0, -1 }, { 25, 18, 20, 6 }, { 25, 13, 20, 0 }, { 25, 17, 0, -1 }, { 24, 26, 30, 2 },
};
static const KzWay kzWay2_2[] = {
    { 6, 22, 30, 4 }, { 6, 18, 0, -1 }, { 6, 13, 0, -1 }, { 6, 9, 20, 0 }, { 6, 13, 0, -1 }, { 10, 16, 20, 2 }, { 6, 18, 0, -1 },
};
static const KzWay kzWay2_3[] = {
    { 15, 8, 50, 0 }, { 15, 13, 0, -1 }, { 11, 14, 0, -1 }, { 6, 13, 0, -1 }, { 6, 7, 40, 6 }, { 6, 13, 0, -1 }, { 15, 13, 0, -1 },
};
static const KzGuard kzGuards2[] = {
    { 'k', 6, "KROLL", kzWay2_0 },
    { 'w', 6, "EMIL", kzWay2_1 },
    { 'w', 7, "PAUL", kzWay2_2 },
    { 'b', 7, "ANTON", kzWay2_3 },
};
static const KzNote kzNotes2[] = {
    { 22, 9, "DER NACHTFALTER, OEL, 1911.\nERWORBEN AUS DEM NACHLASS FINK.\nKLINGELDRAHT AM RAHMEN:\nWER IHN ABNIMMT, WECKT DAS HAUS." },
};

static const KzLevel kzLevels[KZ_LEVELS] = {
    { "I. DER PARK", "UEBER DIE MAUER IST ES NUR EIN KATZENSPRUNG", {
        "################################", /* 0 */
        "###############E################",
        "M.....o::::::::::::::::::o.....M",
        "M.....:::p::::::::::::p:::.....M",
        "M.....::::::::::::::::::::.....M", /* 4 */
        "Mhhhhhhhhhhhh.h,,h.hhhhhhhhhhhhM",
        "MHHHHHHHHHHH...,,...HHHHHHHHHHHM",
        "M1.........H...,,...HG........6M",
        "M.hhh.hhhT7H...,,...H..........M", /* 8 */
        "M.............p,,p.....HH.HH...M",
        "M.hh.hhhh......,,..............M",
        "M..........H...,,...H..c....G..M",
        "MG.......c.H,,,,,,,,H..........M", /* 12 */
        "MHHHH.HHHHHH,,,,,,,,HHHHH.HHHHHM",
        "M...........,,~~~~,,...........M",
        "M.,,,,,,,,,,,,~UU~,,,,,,,,,,,,.M",
        "M.,,,,,,,,,,,,~UU~,,,,,,,,,,,,.M", /* 16 */
        "M...........,,~~~~,,...........M",
        "MHHHH.HHHHHH,,,,,,,,HHHHH.HHHHHM",
        "M..........H,,,,,,,,H..........M",
        "M.........1H...,,...H.......1..M", /* 20 */
        "M..G...G...H...,,...H.########.M",
        "M..........H..p,,p....#kk8wwF#.M",
        "M..............,,.....#wwwwww#.M",
        "M.....G........,,...H.Dwwwwww#.M", /* 24 */
        "M..........H...,,...H.#w4wwww#.M",
        "M..........H...,,...H.#wwww3w#.M",
        "M..G.....G.H...,,...HG#2wwTwk#.M",
        "M......2...H...,,...H.########.M", /* 28 */
        "M@.........H...,,...H..........M",
        "MHHHHHHHHHHH........HHHHHHHHHHHM",
        "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM",
      }, 1, 29, 0, 1, 44, 52, 78,
      3, 1, kzGuards0, kzNotes0, { 0, 0, 0 } },
    { "II. DIE VILLA", "DER KONSUL VERGISST NIE EINE ZAHL", {
        "################################", /* 0 */
        "#l______l#l..........l#l______X#",
        "#______T_#..._O__O_.9.#________#",
        "#__B_B___#...______...#___T____#",
        "#__B_B___D...__T___...Q____7___#", /* 4 */
        "#1_B_B___#m..______...#________#",
        "#__B_B_5_#...______...#_______m#",
        "#__B_B___#.........S.s#________#",
        "#__B_B___###D##E#######__O_____#", /* 8 */
        "#m_____4_#l::::::::::l#________#",
        "#__O____s#::c::::::c::#s______l#",
        "####D#####::::::::::::####D#####",
        "#========D::::____::::D========#", /* 12 */
        "####D#####S:::____::::##D#######",
        "#l......s#::::____::::#l:::::S:#",
        "#m.......#::::____:::C#::::::::#",
        "#........#::::____::::#:::::::1#", /* 16 */
        "#.8TTTT..D::::____::::#::TTTT::#",
        "#..TTTT8.#::::____::::D::TTTT::#",
        "#........#::::____::::#:::::::F#",
        "#m......2#::::::::::::#::::::::#", /* 20 */
        "#........#::::::::::::#:6::2:::#",
        "#...S...l#ls:::::::::l#:::::::l#",
        "###############D################",
        "##########o::::::::::o##########", /* 24 */
        "##########::::::::::G:##########",
        "##########::m::::::m::##########",
        "##########:::o::::o:::##########",
        "##########:1:::m::::::##########", /* 28 */
        "##########::m::::::m::##########",
        "##########o::::@:::::o##########",
        "################################",
      }, 15, 30, 0, 0, 24, 24, 34,
      4, 1, kzGuards1, kzNotes1, { 17, 42, 8 } },
    { "III. DIE GALERIE", "DER NACHTFALTER FLIEGT HEUTE NACHT", {
        "################################", /* 0 */
        "#l________l#l......l#l________l#",
        "#__T9______#...T....#_c__P__c__#",
        "#_______O__#......S.#__________#",
        "#_________s#.......m#m_________#", /* 4 */
        "####D###D###........#__________#",
        "#S....m...S#7.......#G_________#",
        "#......5...#........#_______6__#",
        "#S.........#.......s#__________#", /* 8 */
        "#..........#........#_4________#",
        "#..........#........#s_________#",
        "######D########D#########Q######",
        "#l===c====c======l===c====c===l#", /* 12 */
        "#==============================#",
        "#=____________________________=#",
        "E=______m______________m______=#",
        "#=____________________________=#", /* 16 */
        "#==============================#",
        "#l===c====c======s===c====c===l#",
        "######D########__########D######",
        "#s..........#::__::#::::::::::l#", /* 20 */
        "#..........l#::__::#:::::::::::#",
        "#...........#::__::#:::::::::::#",
        "#.........8.#::__::#::::::::1::#",
        "#....T......#o:__:o#::::T::::::#", /* 24 */
        "#...........#::__::#:::::::::::#",
        "#...........#::__::#:::::::::::#",
        "#..S.....O..#::__:C#:::::::S:::#",
        "#.....2.....#::__::#:2:::::::::#", /* 28 */
        "#l.........m#1:@_::#l::::::::s:#",
        "################################",
        "################################",
      }, 15, 29, 0, 0, 22, 22, 32,
      4, 1, kzGuards2, kzNotes2, { 0, 0, 0 } },
};

#endif
