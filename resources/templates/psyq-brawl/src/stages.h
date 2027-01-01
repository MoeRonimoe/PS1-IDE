/* FAUSTREGEL: die drei Abschnitte. Erzeugt von tools/gen-assets/brawl-stages.js - dort aendern und neu
   erzeugen; das Skript prueft Tueren, Zonen, Abstaende und Funde. Ein Feld (Segment) ist 2,56 m lang.
   Rueckwand: w Wasser  H Speicher  G Speichertor  P Plakate  M Hallenwand  S Rollladen  A Torbogen
              B Bude  T Zelteingang  O Zaun mit Jahrmarkt dahinter     Boden: p Bohlen c Pflaster
              m Fliesen s Saegespaene.  Tueren (G S A T): dort kommen Gegner von hinten. */
#ifndef STAGES_H
#define STAGES_H

#define ST_COUNT    3
#define ST_SEG      256       /* Laenge eines Felds                             */
#define ST_MAXALIVE 4         /* so viele Gegner hoechstens gleichzeitig (Normal) */

enum { PK_CRATE, PK_DRUM, PK_FISHBOX, PK_BOLLARD, PK_LAMP, PK_STALL, PK_FRUIT, PK_PILLAR, PK_HLAMP, PK_CUTTER, PK_CRANE, PK_CONTAINER, PK_CAROUSEL, PK_WHEEL, PK_COUNT };
enum { IT_NONE, IT_APFEL, IT_FISCH, IT_WURST, IT_MUENZEN, IT_SCHWEIN, IT_COUNT };
enum { EK_KRAEHE, EK_KRAEHE2, EK_SPATZ, EK_ELSTER, EK_RAUFBOLD, EK_HINNERK, EK_PIT, EK_PAT, EK_RABE, EK_COUNT };
enum { SIDE_L, SIDE_R, SIDE_B };

typedef struct { short x, z; u_char kind, item; } StProp;
typedef struct { short delay; u_char kind, side; } StSpawn;
typedef struct { short x; u_char first, count, boss, pad; } StZone;   /* Kamera steht bei x */
typedef struct {
    const char *name, *place;
    const char *back, *floor;
    short nseg, nprop, nzone, pad;
    const StProp *props;
    const StZone *zones;
    const StSpawn *spawns;
    u_char skyTop[3], skyLow[3], amb[3], lamp[3], fog[3], music;
    short fogNear, fogFar;                  /* 0 = kein Nebel */
} Stage;

static const StProp stProps0[] = {
    { 256, 2700, PK_CONTAINER, 0 }, { 410, 720, PK_CUTTER, 0 }, { 563, 228, PK_BOLLARD, 0 }, { 768, 228, PK_LAMP, 0 },
    { 1050, 228, PK_BOLLARD, 0 }, { 1229, 2640, PK_CRANE, 0 }, { 1536, -120, PK_CRATE, 1 }, { 1690, -30, PK_CRATE, 0 },
    { 2202, 150, PK_DRUM, 0 }, { 2406, 170, PK_FISHBOX, 0 }, { 2714, 200, PK_CRATE, 2 }, { 3123, 228, PK_LAMP, 0 },
    { 3200, 2760, PK_CONTAINER, 0 }, { 3456, 228, PK_BOLLARD, 0 }, { 3584, -180, PK_DRUM, 0 }, { 3738, 760, PK_CUTTER, 0 },
    { 3968, 228, PK_BOLLARD, 0 }, { 4147, -200, PK_CRATE, 4 }, { 4224, 2600, PK_CRANE, 0 }, { 4506, 228, PK_BOLLARD, 0 },
    { 4992, 160, PK_FISHBOX, 0 }, { 5248, -150, PK_CRATE, 2 }, { 5632, 228, PK_LAMP, 0 }, { 5939, 190, PK_DRUM, 0 },
    { 6349, -160, PK_CRATE, 3 }, { 6528, 228, PK_BOLLARD, 0 }, { 6656, 700, PK_CUTTER, 0 }, { 6912, 228, PK_BOLLARD, 0 },
    { 7040, 2680, PK_CONTAINER, 0 }, { 7552, 170, PK_FISHBOX, 0 }, { 7936, -120, PK_DRUM, 0 }, { 8320, 228, PK_LAMP, 0 },
    { 8550, 180, PK_CRATE, 1 }, { 9088, 228, PK_BOLLARD, 0 }, { 9344, 740, PK_CUTTER, 0 }, { 9600, 228, PK_BOLLARD, 0 },
    { 9728, 2700, PK_CRANE, 0 }, { 10035, 228, PK_LAMP, 0 },
};
static const StSpawn stSpawns0[] = {
    { 30, 0, 1 }, { 50, 0, 1 }, { 30, 0, 2 }, { 40, 0, 1 }, { 80, 2, 0 },
    { 60, 1, 1 }, { 30, 2, 1 }, { 30, 2, 0 }, { 90, 0, 1 }, { 40, 1, 0 },
    { 30, 0, 2 }, { 30, 1, 1 }, { 70, 2, 1 }, { 50, 0, 0 }, { 90, 1, 2 },
    { 30, 4, 1 }, { 60, 0, 0 }, { 80, 2, 1 }, { 30, 0, 2 }, { 20, 2, 1 },
    { 60, 1, 0 }, { 90, 4, 1 }, { 60, 2, 0 }, { 30, 5, 1 },
};
static const StZone stZones0[] = {
    { 922, 0, 2, 0, 0 }, { 2099, 2, 4, 0, 0 }, { 3533, 6, 4, 0, 0 }, { 5171, 10, 5, 0, 0 }, { 6451, 15, 3, 0, 0 }, { 7885, 18, 5, 0, 0 }, { 9754, 23, 1, 1, 0 }
};

static const StProp stProps1[] = {
    { 256, 210, PK_PILLAR, 0 }, { 512, 180, PK_STALL, 0 }, { 768, 0, PK_HLAMP, 0 }, { 1075, -140, PK_CRATE, 1 },
    { 1280, 210, PK_PILLAR, 0 }, { 1587, 180, PK_STALL, 0 }, { 1792, 0, PK_HLAMP, 0 }, { 2150, -190, PK_CRATE, 2 },
    { 2304, 210, PK_PILLAR, 0 }, { 2688, 190, PK_FRUIT, 0 }, { 2816, 0, PK_HLAMP, 0 }, { 2816, -60, PK_DRUM, 0 },
    { 3072, 180, PK_STALL, 0 }, { 3328, 210, PK_PILLAR, 0 }, { 3712, -170, PK_CRATE, 4 }, { 3840, 0, PK_HLAMP, 0 },
    { 4096, 180, PK_STALL, 0 }, { 4352, 210, PK_PILLAR, 0 }, { 4608, -120, PK_CRATE, 1 }, { 4864, 0, PK_HLAMP, 0 },
    { 5171, 185, PK_FRUIT, 0 }, { 5376, 210, PK_PILLAR, 0 }, { 5376, -200, PK_DRUM, 0 }, { 5683, 180, PK_STALL, 0 },
    { 5888, 0, PK_HLAMP, 0 }, { 6221, -150, PK_CRATE, 3 }, { 6400, 210, PK_PILLAR, 0 }, { 6656, -40, PK_FRUIT, 0 },
    { 6912, 0, PK_HLAMP, 0 }, { 6912, 180, PK_STALL, 0 }, { 7424, 210, PK_PILLAR, 0 }, { 7475, -180, PK_CRATE, 2 },
    { 7936, 0, PK_HLAMP, 0 }, { 8090, 190, PK_FRUIT, 0 }, { 8320, -130, PK_CRATE, 5 }, { 8448, 210, PK_PILLAR, 0 },
    { 8704, 180, PK_STALL, 0 }, { 8960, 0, PK_HLAMP, 0 },
};
static const StSpawn stSpawns1[] = {
    { 30, 0, 2 }, { 40, 2, 1 }, { 80, 3, 0 }, { 30, 3, 2 }, { 30, 0, 1 },
    { 60, 1, 0 }, { 60, 2, 1 }, { 30, 4, 2 }, { 50, 2, 0 }, { 70, 3, 1 },
    { 30, 0, 2 }, { 20, 1, 1 }, { 60, 3, 0 }, { 60, 2, 1 }, { 80, 0, 2 },
    { 30, 4, 1 }, { 120, 4, 0 }, { 60, 3, 2 }, { 30, 2, 2 }, { 20, 2, 0 },
    { 60, 1, 1 }, { 60, 3, 2 }, { 50, 0, 0 }, { 30, 6, 1 }, { 10, 7, 0 },
};
static const StZone stZones1[] = {
    { 870, 0, 3, 0, 0 }, { 2048, 3, 4, 0, 0 }, { 2970, 7, 3, 0, 0 }, { 4762, 10, 5, 0, 0 }, { 5734, 15, 3, 0, 0 }, { 7014, 18, 5, 0, 0 }, { 8602, 23, 2, 1, 0 }
};

static const StProp stProps2[] = {
    { 384, 900, PK_CAROUSEL, 0 }, { 640, 228, PK_LAMP, 0 }, { 1152, -150, PK_CRATE, 2 }, { 1946, -80, PK_DRUM, 0 },
    { 2432, 228, PK_LAMP, 0 }, { 2560, 2300, PK_WHEEL, 0 }, { 2944, -190, PK_CRATE, 1 }, { 3584, 950, PK_CAROUSEL, 0 },
    { 3891, -140, PK_CRATE, 3 }, { 4352, 228, PK_LAMP, 0 }, { 4992, -60, PK_DRUM, 0 }, { 5760, -180, PK_CRATE, 4 },
    { 6400, 228, PK_LAMP, 0 }, { 6784, -150, PK_CRATE, 2 }, { 7168, 2400, PK_WHEEL, 0 }, { 7680, -100, PK_DRUM, 0 },
    { 8192, 900, PK_CAROUSEL, 0 }, { 8448, 228, PK_LAMP, 0 }, { 9088, -160, PK_CRATE, 3 }, { 9856, -190, PK_CRATE, 5 },
    { 10496, 228, PK_LAMP, 0 }, { 10752, 2200, PK_WHEEL, 0 },
};
static const StSpawn stSpawns2[] = {
    { 30, 0, 1 }, { 30, 1, 0 }, { 60, 2, 1 }, { 60, 3, 2 }, { 30, 4, 1 },
    { 40, 0, 1 }, { 50, 2, 0 }, { 80, 3, 0 }, { 30, 2, 1 }, { 10, 2, 0 },
    { 40, 2, 1 }, { 60, 1, 2 }, { 60, 0, 0 }, { 30, 3, 2 }, { 30, 4, 1 },
    { 80, 3, 0 }, { 60, 0, 1 }, { 30, 4, 0 }, { 10, 4, 1 }, { 90, 2, 2 },
    { 60, 1, 0 }, { 30, 0, 2 }, { 30, 3, 2 }, { 40, 2, 1 }, { 40, 1, 0 },
    { 80, 4, 1 }, { 40, 2, 0 }, { 30, 8, 1 },
};
static const StZone stZones2[] = {
    { 1178, 0, 4, 0, 0 }, { 2406, 4, 4, 0, 0 }, { 3738, 8, 5, 0, 0 }, { 5222, 13, 4, 0, 0 }, { 7168, 17, 4, 0, 0 }, { 8960, 21, 6, 0, 0 }, { 10778, 27, 1, 1, 0 }
};

static const Stage stages[ST_COUNT] = {
    { "DER HAFEN", "MOEWENHAFEN, ABENDS",
      "wwwwwHHGHHPHwwwwwwHHHGHHPwwwwHHGHHHwwwww",
      "pppppcccccccppppppcccccccppppccccccppppp",
      40, 38, 7, 0, stProps0, stZones0, stSpawns0,
      { 40, 30, 74 }, { 236, 128, 76 }, { 96, 84, 96 }, { 255, 196, 120 }, { 200, 112, 84 }, 1, 1600, 4200 },
    { "DIE MARKTHALLE", "HALLE AM FISCHMARKT, NACHTS",
      "MMMSMMMAMMSMMMMAMMMSMMSMMMAMMMSMMMMM",
      "mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm",
      36, 38, 7, 0, stProps1, stZones1, stSpawns1,
      { 10, 12, 26 }, { 30, 34, 60 }, { 70, 72, 86 }, { 255, 214, 150 }, { 18, 20, 30 }, 2, 0, 0 },
    { "DER JAHRMARKT", "SOMMERWIESE, MITTERNACHT",
      "OOOBBTBBOOOOBTBBOOOBBTBOOOOBBTBBOOOBTBBOOOOO",
      "ssssssssssssssssssssssssssssssssssssssssssss",
      44, 22, 7, 0, stProps2, stZones2, stSpawns2,
      { 8, 6, 26 }, { 78, 32, 86 }, { 76, 66, 92 }, { 255, 170, 110 }, { 46, 20, 56 }, 3, 1400, 4600 },
};

#endif
