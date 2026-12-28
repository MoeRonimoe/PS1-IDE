/* Die drei Sohlen von SCHICHTWECHSEL als Text-Karten (24 x 24 Felder, ein Feld = 2,56 m).
 *
 * Stoesse:  #  Fels   B  Mauerung   $  Silbererz (aufhauen)   x  Bruchgestein (aufhauen, Dynamit)
 * Strecken: .  Ausbau (Holz)   ,  Fels   _  Fuellort   :  Halle (5 m hoch)   =  Gleis
 *           %  Schlagwetter   ~  Wasser (abpumpen)   S  Start
 * Dinge:    l  Grubenlampe   c  Kristall   o  Trittplatte   h  Hebel   P  Pumpe   H  Hunt
 *           K  Foerderkorb (Rast)   <  >  Fahrt nach oben / unten   n  Tafel   M  Kumpel
 *           D  Tuer   W  Wettertuer   L  verschlossene Tuer   G  Gitter
 * Funde:    1 Oel  2 Dynamit  3 Verband  4 Brot  5 Schluessel  6 Silber  7 Riechsalz
 * Wesen:    r Ratte  a Assel  k Kobold  i Irrlicht  A Alter  Q Koenigin  X Bergmoench
 *
 * links: Hebel, Platte oder Pumpe (fx, fy) -> Gitter oder Wasser (tx, ty); fx = -1: der Endgegner
 */
#ifndef LEVELS_H
#define LEVELS_H

#define CR_W 24
#define CR_H 24
#define CR_LEVELS 3

typedef struct { signed char fx, fy, tx, ty; } CrLink;
typedef struct { signed char x, y; const char *text; } CrNote;
typedef struct {
    const char   *name;
    const char   *rows[CR_H];
    signed char   startX, startY, startDir;   /* Richtung: 0 N, 1 O, 2 S, 3 W */
    signed char   nlinks, nnotes;
    const CrLink *links;
    const CrNote *notes;
    unsigned char rock;                       /* 0 = Fels, 1 = Alter Mann (alte Baue, Hoehlen) */
    unsigned char ambR, ambG, ambB;           /* Grundlicht                                 */
} CrLevel;

static const CrLink crLinks0[] = {
    { 20, 5, 19, 7 },
    { 22, 14, 8, 19 },
};
static const CrNote crNotes0[] = {
    { 2, 4, "SCHICHTBUCH, NACHTSCHICHT:\nAM ALTEN MANN DURCHGESCHLAGEN.\nDAHINTER SILBER WIE NIE.\nOBERSTEIGER BRANDT SAGT: WEITER.\n\nSEITHER KEINE MELDUNG." },
    { 14, 1, "KOBOLDE IN DER STRECKE!\nSIE WERFEN MIT STEINEN UND\nHALTEN SICH AUF ABSTAND.\nRIEKES SCHLEUDER REICHT WEIT." },
    { 10, 11, "HIER KLINGT DER FELS HOHL.\nBRUECHIGES GESTEIN HAUT JOST\nMIT DER KEILHAUE AUF." },
    { 9, 17, "DIE FAHRT ZUR ZWEITEN SOHLE\nIST ABGESCHLOSSEN. DEN\nSCHLUESSEL HAT DER STEIGER\nHINTER DAS GITTER GELEGT.\nDAS GITTER HEBT SICH, WENN\nDER HUNT AUF DER PLATTE STEHT." },
};

static const CrLink crLinks1[] = {
    { 13, 3, 12, 10 },
    { -1, -1, 21, 18 },
};
static const CrNote crNotes1[] = {
    { 2, 2, "ZWEITE SOHLE. DIE PUMPE STEHT\nSTILL, DIE HAUPTSTRECKE LAEUFT\nVOLL. IM WESTEN SAMMELN SICH\nSCHLAGWETTER: KEIN FEUER DORT!" },
    { 9, 2, "DIE PUMPE HAELT DIE SOHLE\nTROCKEN. HEBEL UMLEGEN, DANN\nLAEUFT DAS WASSER AB." },
    { 3, 12, "WETTERTUER AUF, DANN ZIEHEN\nFRISCHE WETTER DURCH DIE\nSTRECKE. SCHLAGWETTER\nBRENNEN SONST WIE PULVER." },
};

static const CrLink crLinks2[] = {
    { 0, 0, 0, 0 },
};
static const CrNote crNotes2[] = {
    { 9, 3, "SCHLAEGEL UND EISEN, IN DEN\nFELS GEHAUEN. HIER HABEN DIE\nALTEN GEGRABEN, VOR\nHUNDERTEN VON JAHREN." },
    { 19, 6, "SCHLAGWETTER! DIE ALTEN HATTEN\nKEINE WETTERTUEREN. SIE HABEN\nES ABGEBRANNT, AUS SICHERER\nENTFERNUNG." },
};

static const CrLevel crLevels[CR_LEVELS] = {
    { "ERSTE SOHLE", {
        "########################", /* 0 */
        "########1,l,3#n..l.2####",
        "########,r,,r#....k.####",
        "#BBBBBBB##.###......####",
        "#Bn____B##.#####.#######", /* 4 */
        "#K_S___D===H========o###",
        "#B__l__B#####.#####.####",
        "#B_____B#####.#####G#$##",
        "#BBBBBBB#####.####.....#", /* 8 */
        "#############.####..l..#",
        "#############.####1...5#",
        "##,,,,####n,,,,,,#######",
        "##M,,,x,,,,,,l,,,...l..#", /* 12 */
        "##,,,,####,r,,,a,##.a..#",
        "##,,,4#######.#####...h#",
        "#############D#####..a.#",
        "#############.##########", /* 16 */
        "#########n........#...M#",
        "##6,,,,,#.......r.#....#",
        "##,,a,,,G..#.l.#..L.l..#",
        "##,,,,,,#.k.....r.#....#", /* 20 */
        "##7,,,2,#.........#...>#",
        "########################",
        "########################",
      }, 3, 5, 1, 2, 4, crLinks0, crNotes0,
      0, 92, 84, 70 },
    { "ZWEITE SOHLE", {
        "########################", /* 0 */
        "#BBBBBBB#######2,,,,,M##",
        "#Bn___<B#nk,,,#,,l,k,,$#",
        "#K__l__B#,,l,P#,,,,,,,##",
        "#B__S__B#,,,,,#,2,,,,,##", /* 4 */
        "#B_____B#,,,k,####.#####",
        "#BBBDBBB#.########x#####",
        "####.####.########.#####",
        "####.####.########.#####", /* 8 */
        "####.####.########.#####",
        "####==r==a==~~~====#####",
        "####.#####.######.######",
        "###n.#####.######.######", /* 12 */
        "####.#####.######.######",
        "####W####,,r#:l:::::l###",
        "##%%%%%1#,r,#::::::::###",
        "##%i%%%%#,l,$::#::#::###", /* 16 */
        "##%%%%i%#r,,#::::::::###",
        "##M%%%%%#4,6#:::Q::::G>#",
        "####D########::#::#::###",
        "##7,,,l,,####::::::::###", /* 20 */
        "##,,,a,,,####:l:::::l###",
        "##3,,,,,M###############",
        "########################",
      }, 4, 4, 2, 2, 3, crLinks1, crNotes1,
      0, 84, 84, 90 },
    { "DER ALTE MANN", {
        "########################", /* 0 */
        "#########,<,K,##5,,,k,$#",
        "#########,,S,c##,,,c,1##",
        "#########n,,,,##,,,,,k##",
        "###########,######,#####", /* 4 */
        "###########,######,#####",
        "#####,,A,,,,,,,,,,,n####",
        "#####,############,#####",
        "#####,############,#####", /* 8 */
        "#####,############,#####",
        "##c:::6::########%%%%%##",
        "##:::::::$#######%%i%%##",
        "#$:A:#::c########2%%%M##", /* 12 */
        "##:::::::,k,,###########",
        "##:::::A:###,###########",
        "##M:c::::###D###########",
        "#####L###c::::2:::::c###", /* 16 */
        "###,,,,A#::::::::::::###",
        "###,,,,,#::#::::::#::###",
        "###M,3,7#::::::X:::::$##",
        "#########::::::::::::###", /* 20 */
        "#########::#::::::#::###",
        "#########c::::::::::c###",
        "########################",
      }, 11, 2, 2, 0, 2, crLinks2, crNotes2,
      1, 76, 80, 98 },
};

#endif
