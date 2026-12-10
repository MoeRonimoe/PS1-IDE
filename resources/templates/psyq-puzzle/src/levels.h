/* levels.h - Level von LICHTWEG (erzeugt von tools/gen-assets/puzzle-levels.js, darf aber
   gern von Hand geaendert werden; "ziel" = kleinste Zahl an Zuegen, vom Loeser berechnet)
 *
 * Ein Zeichen = ein Feld (24x24 Pixel), hoechstens 12 x 8 Felder:
 *   #  Mauer                 .  Boden: hier darf man Teile hinstellen
 *   ,  Schlucht: das Licht geht darueber, hinstellen geht nicht
 *   > < ^ v   Lampe, leuchtet in Pfeilrichtung. Ihre Farbe steht der Reihe nach (von links
 *             oben zeilenweise) in "farben": R G B, Y = R+G, C = G+B, M = R+B, W = weiss
 *   r g b y c m w   Kristall, der genau diese Farbe braucht (y = gelb, c = tuerkis,
 *                   m = magenta, w = weiss); jede andere Mischung zaehlt nicht
 *   / und \  fester Spiegel     % und &  fester Strahlteiler (wie / und \)
 *   R G B Y C M   Farbfilter: laesst nur diese Farbe durch
 *   P  festes Prisma: Rot knickt nach links ab, Gruen geht geradeaus, Blau nach rechts
 * Was der Spieler hinstellen darf, steht in spiegel/teiler/prismen.
 */
#ifndef LEVELS_H
#define LEVELS_H

typedef struct {
    const char *name;
    const char *const *rows;
    int h;                      /* Zeilen; alle gleich lang */
    const char *farben;         /* Farbe jeder Lampe */
    int spiegel, teiler, prismen;
    int ziel;                   /* so wenige Zuege reichen */
} LevelDef;

static const char *const level1[] = {
    "########",
    "#>.....#",
    "#......#",
    "#......#",
    "#....r.#",
    "########",
};
static const char *const level2[] = {
    "#########",
    "#>...#..#",
    "#....#..#",
    "#....#..#",
    "#......r#",
    "#########",
};
static const char *const level3[] = {
    "##########",
    "#>,,.,.,,#",
    "#,,,,,,,,#",
    "#.,,/,,,,#",
    "#,,,,,,,,#",
    "#.,,,,,.g#",
    "##########",
};
static const char *const level4[] = {
    "##########",
    "#>.......#",
    "#........#",
    "#........#",
    "#.^......#",
    "######g#r#",
};
static const char *const level5[] = {
    "###########",
    "#>........#",
    "#.........#",
    "#...###...#",
    "#...#y....#",
    "#...#.....#",
    "#>........#",
    "###########",
};
static const char *const level6[] = {
    "#########",
    "#.....b.#",
    "#.......#",
    "#>......#",
    "#.......#",
    "#.....b.#",
    "#########",
};
static const char *const level7[] = {
    "###########",
    "#>........#",
    "#.........#",
    "#..R...B..#",
    "#.........#",
    "#..r...b..#",
    "###########",
};
static const char *const level8[] = {
    "############",
    "#.....r....#",
    "#..........#",
    "#..........#",
    "#>.........g",
    "#..........#",
    "#...b......#",
    "############",
};
static const char *const level9[] = {
    "############",
    "#>.../....r#",
    "#.....\\.g..#",
    "#./.../....#",
    "#.../.\\....#",
    "#..../\\....#",
    "#>.........#",
    "############",
};
static const char *const level10[] = {
    "############",
    "#>.........#",
    "#..........#",
    "#...,,,,...#",
    "#....,w....#",
    "#....###...#",
    "#^........<#",
    "############",
};
static const char *const level11[] = {
    "############",
    "#>.........#",
    "#..........#",
    "#>......c..#",
    "#..........#",
    "#......m...#",
    "#.........<#",
    "############",
};
static const char *const level12[] = {
    "############",
    "#.,,y,,.,,.#",
    "#,,,,,,,,,,#",
    "#,,,,,,,,,,#",
    "#>.,.,,.,.c#",
    "#,,,,,,,,,,#",
    "#.,,.,,.,,.#",
    "############",
};

#define LEVELS 12
static const LevelDef levels[LEVELS] = {
    { "ERSTES LICHT", level1, 6, "R", 1, 0, 0, 2 },
    { "UM DIE ECKE", level2, 6, "R", 2, 0, 0, 4 },
    { "DIE SCHLUCHT", level3, 7, "G", 3, 0, 0, 5 },
    { "ZWEI FARBEN", level4, 6, "RG", 3, 0, 0, 5 },
    { "GELB", level5, 8, "RG", 3, 0, 0, 4 },
    { "GETEILT", level6, 7, "B", 2, 1, 0, 4 },
    { "FARBFILTER", level7, 7, "W", 1, 1, 0, 4 },
    { "DAS PRISMA", level8, 8, "W", 1, 0, 1, 2 },
    { "SPIEGELKABINETT", level9, 8, "RG", 3, 0, 0, 5 },
    { "WEISS", level10, 8, "RGB", 4, 0, 0, 7 },
    { "TUERKIS UND MAGENTA", level11, 8, "RBG", 3, 1, 0, 7 },
    { "DIE KUPPEL", level12, 8, "W", 3, 1, 1, 7 },
};

#endif
