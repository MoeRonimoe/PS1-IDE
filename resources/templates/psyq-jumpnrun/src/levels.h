/*
 * levels.h - die drei Level von NACHTLICHT als Text-Karten
 *
 * Ein Zeichen = eine 16x16-Kachel. Alle Zeilen eines Levels sollten gleich lang sein
 * (kuerzere werden rechts mit "leer" aufgefuellt). Hoechstens 8192 Kacheln und 128 Zeilen.
 *
 * Fest:          #  Strasse (oben Pflaster, darunter Erde)   b  Mauer        s  Stein
 *                r  Dach    h  Schornstein   x  Kiste   m  Moosstein   @  Gaube (im Dach)
 *                ^  Stacheln (fest, verletzen beim Draufstehen)
 * Nur von oben:  -  Brett    _  Balkon (vor einer Hauswand)    t  Balken (vor dem Turm)
 * Gefahr:        ~  Wasser
 * Deko (man laeuft davor): p Putz  | Balken  = Querbalken  w Fenster hell  o Fenster dunkel
 *                d q  Tuer oben/unten   k  dunkle Mauer   $ Schild   f Blumenkasten
 *                a  Fass   i  Gelaender   T  Turmwand   n  Turmfenster   g  Gitter
 *                e  Efeu   l  Kette   u  dunkler Stein   1 2 / 3 4  Zifferblatt (2x2)
 *                5 6 / 7 8  Zahnrad (2x2)   .  leer (Himmel)
 * Objekte:       P  Start   L  Laterne (Kontrollpunkt)   Z  Ziel-Laterne   *  Funke
 *                S  Stern (3 pro Level)   H  Herz   K  Russkaefer   Y  Stachelkaefer
 *                F  Fledermaus   G  Gespenst   c  broeckelnder Stein   J  Sprungfeder
 *                M>>>>  Plattform, die Pfeile markieren den Weg nach rechts (3 Felder breit)
 *                V      Plattform nach unten: darunter so viele v, wie sie fahren soll
 * Hinter einem Objekt wird die Deko-Kachel links daneben gezeichnet.
 * Lizenz: MIT
 */
#ifndef LEVELS_H
#define LEVELS_H

typedef struct {
    const char        *name;   /* Name auf der Levelkarte */
    const char *const *rows;   /* Zeilen von oben nach unten */
    int                h;      /* Anzahl der Zeilen */
} LevelDef;

/* Level 1: Gassen, Kisten, Kanal, Daecher als Abkuerzung */
static const char *const level1[15] = {
    "....................................................................................................................................................................",
    "....................................................................................................................................................................",
    "....................................................................................................................................................................",
    "...................................................................................*.*.*.......*...S....................*.*.*.......................................",
    "................................................................................................rrrrrrrr............................................................",
    "..rrrrrrrrrr........................S..........................................rrrrrrrrrr...--..rrrrrrrr..............**.H......................S...................",
    "..rrrrrrrrrr...................................................................rrrrrrrrrr.......kwkkkwkk.............bbbbbbbb.......................................",
    "..pwppwppwpp.......................*.*....................*.*.*.*.*............pwppwppwpp.......kkkkkkkk.............bbbbbbbb..................ccc..................",
    "..pfppfppfpp.....*.*.*.........................................................pfppfppfpp--.....kwkkkwkk....................................**......................",
    "..==========.......................xx..........................................==========.......kkkkkkkk...................................*xx......................",
    "..pwpp$ppwpp...**.................xxxx......***......**..M>>>>>>>>>>...........pwpp$ppwpp...F...kokkkokk..................................*xxxx...........*.*.......",
    "..pfppdppfpp..*..*..........*.....xxxx...............--........................pfppdppfpp--.***.kkdkkkkk......................**.........*xxxxxx......***...........",
    ".Pppppqppppp.a.....*.......*.*...xxxxxx...K.......L............................ppppqppppp.......kkqkkkkkK..L.....J....^^^^^^......K......xxxxxxxx......K.........Z..",
    "#####################################################~~~~~~~~~~~~~~~~~~~#############################################bbbbbbbbb######################################",
    "#####################################################~~~~~~~~~~~~~~~~~~~#############################################bbbbbbbbb######################################",
};

/* Level 2: ueber die Daecher - zwischen den Haeusern geht es tief hinunter */
static const char *const level2[15] = {
    "..................................................................S.............................................................................................",
    "................................................................................................................................................................",
    ".................................................................*.*................................................*.*.*.......................................",
    "..........S...........................F.......................................G............................*.*..........................G.......................",
    "..................................*.*.*.................*.*.......................*......*.......................*.......*......................................",
    "...........................*..*.............*.*.*....................*..*............***........................rrrrrrrrrr.F.........*.*.*.*....................",
    ".....*.*.-....*.*..*.h.*.........*.*...*.*.....................J.......K............h....h................V.....rrrrrrrrrr........................*.*.*.........",
    "...**................h..K......rrrrr@rrrrrr.........*.*......rrrrr@rrr@rrrr.........h.Y..h................v.....kwkkwkkwkk--....L..........**...................",
    "..P..............rrrrrrrrrr.cc.rrrrrrrrrrrrM>>>>>..L.........rrrrrrrrrrrrrr.ccc.rrrrrrrrrrrr.......*...*..v.....kkkkkkkkkk....rrrrr@rrrrrr@rrr......*.*.K...Z...",
    "rrrrrrrrrrrrrr...rrrrrrrrrr....pwppwppwppop......rrrrrrrrrr..pwppoppwppwppw.....rrrrrrrrrrrr.....L...H....v.....kkkkkkkkkk....rrrrrrrrrrrrrrrr...rrrrrrrrrrrrrrr",
    "rrrrrrrrrrrrrr...kwkkokkwkk....pfpppppfpppp......rrrrrrrrrr..pfpppppfpppppf.....kwkkwkkokkwk...rrrrrrrrrr.v.....kokkwkkwkk....pwppwppwppwppopp...rrrrrrrrrrrrrrr",
    "pwppwppwppwppo...kkkkkkkkkk....============......kwkkokkwkk..==============.....kkkkkkkkkkkk...rrrrrrrrrr.......kkkkkkkkkk.S.Jppppfpppppfppppp...kokkwkkwkkwkkwk",
    "pfpppppfpppppf...kkkkkkkkkk....pwppwppwppwp......kkkkkkkkkk..pwppwppoppwppw.....kkkkkkkkkkkk...poppwppwpp.......kkkkkkkkkk----================...kkkkkkkkkkkkkkk",
    "==============...kwkkwkkokk....ppppfpppppfp......kkkkkkkkkk..ppppfpppppfppp.....kwkkwkkwkkok...ppppfppppp.......kwkkokkwkk....poppwppwppwppwpp...kkkkkkkkkkkkkkk",
    "poppwppwppwppw...kkkkkkkkkk....============......kwkkwkkokk..==============.....kkkkkkkkkkkk...==========.......kkkkkkkkkk....pfpppppfpppppfpp...kwkkokkwkkwkkwk",
};

/* Level 3: den Uhrturm hinauf */
static const char *const level3[64] = {
    "........................",
    "........................",
    "........................",
    "........................",
    "...........Z............",
    "....rrrrrrrrrrrrrrrr....",
    "..*.rrrrrrrrrrrrrrrr....",
    ".*.*.TTTTTTTTTTTTTT.....",
    ".sss.TTTTTT12TTTTTT.....",
    ".....T*T*TT34TTTTTT.....",
    ".....TTTTTTTTTTTlTT.....",
    ".....ttttTTTTTTTlTT.....",
    ".....TTTTTTT**TTlTT.....",
    ".....TTTTTTTTTTYTTT.....",
    ".....TTTTTTtttttttT.....",
    ".....TTTnTTTT*T*TTT.....",
    ".....TTTTTTTT**TTTT.....",
    ".....TTTTTTTcccTTTT.....",
    ".....TTT*T*TTTTTTGT.....",
    ".....TLTT**TTTTTTTT.....",
    ".....tttttttTTTTTTT.....",
    ".....TTTTTTTTTT*T*T.....",
    ".....TTTTTT*TTTnTTT.....",
    ".....TTTTTTTTTttttT.....",
    ".....eTTTTT**TTTTTT.....",
    ".....eTTTTTTTTTTTTT.....",
    ".....TTTTTVTTTTTTTT.....",
    ".....TTTTTvTTTTTTTT.....",
    ".....TT56TvTTTTTTTT.....",
    ".....TT78TvTTTTTTTT.....",
    ".....TTTTTvTlTTTTTT.....",
    ".....TTTTTvTlTTTTTT.....",
    ".....TTTTTvTlTTTTTT.....",
    ".....T*T*TTTTTTTnTT.....",
    ".....T**TTTTTTTTTTT.....",
    ".....ttttTTTTTTTTTT.....",
    ".....TTTFTTT*T*TTTT.....",
    ".....TTTTTTTTTTTTTT.S...",
    ".....TTTTTTttttTTTT.....",
    ".....TTnTTTTTTTTTT*.....",
    ".....eTTTTTTTTTTTT**....",
    ".....TTTTTTTTTTTTsss....",
    ".....TTTTTTTTT*TTTT.....",
    ".....TTTTTTTTT**TTT.....",
    ".....TTTTTTTTcccTTT.....",
    ".....TT*TTT*TTTTTTT.....",
    "..S..TTTTLTTTTTTTTT.....",
    ".....TttttttTTTTTTT.....",
    ".....TTTTTTTTTT56Te.....",
    "..**.TTTTTTTTTT78Te.....",
    ".sss.TTTTTTTTTTTTTe.....",
    ".....TT*TTTTnTTTTTT.....",
    ".....TTTKTTTTTTTTTT.....",
    ".....TttttTTTTTTTTT.....",
    ".....TTTTTTTT*T*T*T.....",
    ".....TTTTTTTTTTTTTT.....",
    ".....TTTTTTTtttttTT...S.",
    ".....TT*T*TTTTTTTTT.....",
    ".....TTTTnTTTTnTTTT.....",
    ".....TttttTTTTTTTTT..ss.",
    "....*T*TTTTdTTTTTTT.....",
    "..P..TTTTTTqTTTTTTT.....",
    "########################",
    "########################",
};

#define LEVELS 3
static const LevelDef levels[LEVELS] = {
    { "DIE GASSEN",          level1, 15 },
    { "UEBER DEN DAECHERN",  level2, 15 },
    { "DER UHRTURM",         level3, 64 },
};

#endif
