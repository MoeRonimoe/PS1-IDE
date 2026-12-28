/* Der Tisch UHRWERK - erzeugt von tools/gen-assets/pinball-table.js, nicht von Hand aendern.
 * Einheiten: x 0..512 von links nach rechts, z 0..1024 von unten (Flipper) nach oben (Bogen). */

typedef struct { short x, z, ux, uz, len; u_char r, k, id, pad; } TSeg;   /* x, z, len in 1/16 */
typedef struct { short x, z; u_char r, k, id, pad; } TCirc;
typedef struct { short x0, z0, x1, z1; } TTrig;
typedef struct { short x, z; u_char size, r, g, b, pad; } TLamp;

/* Arten der Waende und Pfosten */
enum { K_WALL, K_RUBBER, K_METAL, K_SLING, K_GATE, K_DROP, K_STAND, K_POST, K_BUMPER };
/* Kontakte im Boden */
enum { T_LANE0, T_LANE1, T_LANE2, T_LANE3, T_INLANE_L, T_OUTLANE_L, T_INLANE_R, T_OUTLANE_R, T_RAMP, T_SPINNER, T_SHOOTER, T_COUNT };
/* Lampen */
enum { L_LANE0, L_LANE1, L_LANE2, L_LANE3, L_HOUR0, L_HOUR1, L_HOUR2, L_HOUR3,
       L_HOUR4, L_HOUR5, L_HOUR6, L_HOUR7, L_HOUR8, L_HOUR9, L_HOUR10, L_HOUR11,
       L_DROP0, L_DROP1, L_DROP2, L_DROP3, L_RAMP, L_SPINNER, L_EXTRA, L_MIDNIGHT,
       L_MULT0, L_MULT1, L_MULT2, L_MULT3, L_AGAIN, L_INLANE_L, L_OUTLANE_L, L_INLANE_R,
       L_OUTLANE_R, L_JACKPOT, L_STAND, L_BUMP0, L_BUMP1, L_BUMP2, L_SLING_L, L_SLING_R,
       L_SAUCER, L_COUNT };

#define TABLE_W    512    /* Breite des Tisches */
#define TABLE_L    1024   /* Laenge */
#define LANE_X     474    /* Wand der Abschussbahn (rechts davon: die Bahn) */
#define PLUNGE_X   493    /* hier wartet die Kugel auf den Abschuss */
#define PLUNGE_Z   84    
#define DRAIN_Z    70     /* darunter ist die Kugel verloren */
#define FL_LEN     88     /* Flipper: Laenge, Radius am Drehpunkt und an der Spitze */
#define FL_R1      12    
#define FL_R2      7     
#define FL_LX      135    /* Drehpunkte */
#define FL_RX      339   
#define FL_Z       150   
#define FL_REST    1388   /* Winkel unten / oben links (rechts: 4096 - Winkel) */
#define FL_UP      614   
#define SAUCER_X   114    /* Mulde vor der Kuckucksuhr */
#define SAUCER_Z   622   
#define HOUSE_X    114    /* Kuckucksuhr: Mitte der Vorderseite */
#define HOUSE_Z    652   
#define CLOCK_X    237    /* Zifferblatt */
#define CLOCK_Z    440   
#define CLOCK_R    44    
#define SPIN_X     433    /* Unruh (Drehscheibe) in der rechten Gasse */
#define SPIN_Z     623   
#define SPIN_W     52    
#define LANE_ANG   171    /* Richtung der beiden schraegen Gassen */
#define GATE_X0    474    /* Klappe oben an der Abschussbahn */
#define GATE_Z0    720   
#define GATE_X1    512   
#define GATE_Z1    762   
#define BUMPER_R   24    

/* Waende: Strecke ab (x, z) in Richtung (ux, uz) (4096 = 1) mit der Laenge len, Dicke r,
 * Art k und Nummer id (welche Schleuder, welches Ziel) */
#define NSEGS 64
static const TSeg tSegs[NSEGS] = {
    { 0, 0, 0, 4096, 12640, 0, K_WALL, 0 },
    { 0, 12640, 248, 4088, 397, 0, K_WALL, 0 },
    { 24, 13036, 827, 4012, 396, 0, K_WALL, 0 },
    { 104, 13424, 1271, 3894, 400, 0, K_WALL, 0 },
    { 228, 13804, 1783, 3688, 404, 0, K_WALL, 0 },
    { 404, 14168, 2235, 3432, 411, 0, K_WALL, 0 },
    { 628, 14512, 2587, 3175, 418, 0, K_WALL, 0 },
    { 892, 14836, 2972, 2818, 424, 0, K_WALL, 0 },
    { 1200, 15128, 3249, 2494, 434, 0, K_WALL, 0 },
    { 1544, 15392, 3492, 2140, 436, 0, K_WALL, 0 },
    { 1916, 15620, 3699, 1758, 447, 0, K_WALL, 0 },
    { 2320, 15812, 3856, 1382, 450, 0, K_WALL, 0 },
    { 2744, 15964, 3978, 976, 453, 0, K_WALL, 0 },
    { 3184, 16072, 4056, 574, 457, 0, K_WALL, 0 },
    { 3636, 16136, 4090, 213, 461, 0, K_WALL, 0 },
    { 4096, 16160, 4090, -213, 461, 0, K_WALL, 0 },
    { 4556, 16136, 4056, -574, 457, 0, K_WALL, 0 },
    { 5008, 16072, 3978, -976, 453, 0, K_WALL, 0 },
    { 5448, 15964, 3856, -1382, 450, 0, K_WALL, 0 },
    { 5872, 15812, 3699, -1758, 447, 0, K_WALL, 0 },
    { 6276, 15620, 3492, -2140, 436, 0, K_WALL, 0 },
    { 6648, 15392, 3249, -2494, 434, 0, K_WALL, 0 },
    { 6992, 15128, 2972, -2818, 424, 0, K_WALL, 0 },
    { 7300, 14836, 2587, -3175, 418, 0, K_WALL, 0 },
    { 7564, 14512, 2235, -3432, 411, 0, K_WALL, 0 },
    { 7788, 14168, 1783, -3688, 404, 0, K_WALL, 0 },
    { 7964, 13804, 1271, -3894, 400, 0, K_WALL, 0 },
    { 8088, 13424, 827, -4012, 396, 0, K_WALL, 0 },
    { 8168, 13036, 248, -4088, 397, 0, K_WALL, 0 },
    { 8192, 12640, 0, -4096, 12640, 0, K_WALL, 0 },
    { 7584, 0, 0, 4096, 11520, 3, K_METAL, 0 },
    { 7584, 11520, 2748, 3037, 906, 2, K_GATE, 0 },
    { 0, 11200, 2422, -3303, 1190, 0, K_RUBBER, 0 },
    { 704, 10240, -2531, -3221, 1139, 0, K_WALL, 0 },
    { 544, 6080, 0, -4096, 2304, 4, K_METAL, 0 },
    { 544, 3776, 3206, -2550, 1799, 4, K_METAL, 0 },
    { 7040, 6080, 0, -4096, 2304, 4, K_METAL, 0 },
    { 7040, 3776, -3206, -2550, 1799, 4, K_METAL, 0 },
    { 1248, 5520, 1489, -3816, 2113, 5, K_SLING, 0 },
    { 2016, 3552, -3538, 2064, 889, 5, K_RUBBER, 0 },
    { 1248, 4000, 0, 4096, 1520, 5, K_RUBBER, 0 },
    { 6336, 5520, -1489, -3816, 2113, 5, K_SLING, 1 },
    { 5568, 3552, 3538, 2064, 889, 5, K_RUBBER, 0 },
    { 6336, 4000, 0, 4096, 1520, 5, K_RUBBER, 0 },
    { 1920, 13600, 0, 4096, 880, 4, K_METAL, 0 },
    { 3040, 13600, 0, 4096, 880, 4, K_METAL, 0 },
    { 4160, 13600, 0, 4096, 880, 4, K_METAL, 0 },
    { 5280, 13600, 0, 4096, 880, 4, K_METAL, 0 },
    { 6400, 13600, 0, 4096, 880, 4, K_METAL, 0 },
    { 6912, 8320, 1060, 3956, 2596, 3, K_METAL, 0 },
    { 6108, 8536, 1059, 3957, 4083, 3, K_METAL, 0 },
    { 5368, 8736, 1061, 3956, 1760, 3, K_METAL, 0 },
    { 5824, 10436, 3715, 1726, 997, 3, K_METAL, 0 },
    { 1216, 10432, 4096, 0, 1216, 0, K_WALL, 0 },
    { 2432, 10432, 0, 4096, 1056, 0, K_WALL, 0 },
    { 2432, 11488, -3215, 2538, 775, 0, K_WALL, 0 },
    { 1824, 11968, -3215, -2538, 775, 0, K_WALL, 0 },
    { 1216, 11488, 0, -4096, 1056, 0, K_WALL, 0 },
    { 2880, 8768, 4016, 803, 408, 4, K_DROP, 0 },
    { 3344, 8864, 3983, 956, 411, 4, K_DROP, 1 },
    { 3808, 8960, 3983, 956, 411, 4, K_DROP, 2 },
    { 4272, 9072, 4016, 803, 408, 4, K_DROP, 3 },
    { 684, 10140, -2536, -3217, 433, 3, K_STAND, 0 },
    { 360, 9728, -2512, -3235, 430, 3, K_STAND, 1 },
};

/* Pfosten und Bumper: Mitte, Radius, Art, Nummer */
#define NCIRCS 5
static const TCirc tCircs[NCIRCS] = {
    { 34, 380, 6, K_RUBBER, 0 },
    { 440, 380, 6, K_RUBBER, 0 },
    { 182, 770, 24, K_BUMPER, 0 },
    { 300, 770, 24, K_BUMPER, 1 },
    { 241, 692, 24, K_BUMPER, 2 },
};

/* Raster aus 64 x 64 Einheiten: tList[tCell[i]] .. tList[tCell[i + 1] - 1] sind die Waende
 * (0x8000 | n: Pfosten n) nahe der Zelle i = gz * GRID_X + gx */
#define CELL_SHIFT 6
#define GRID_X 9
#define GRID_Z 17
static const u_short tCell[GRID_X * GRID_Z + 1] = {
    0, 1, 1, 1, 1, 1, 1, 1, 3, 4, 5, 5, 5, 5, 5, 5,
    5, 7, 8, 10, 11, 12, 12, 12, 13, 14, 16, 17, 22, 26, 28, 28,
    28, 32, 37, 41, 42, 48, 51, 52, 52, 52, 55, 60, 64, 65, 70, 72,
    72, 72, 72, 74, 78, 82, 83, 86, 86, 86, 86, 86, 86, 88, 92, 93,
    94, 94, 94, 94, 94, 94, 95, 98, 99, 102, 102, 104, 108, 112, 114, 116,
    119, 120, 127, 129, 131, 134, 136, 139, 142, 145, 146, 152, 155, 158, 159, 160,
    162, 166, 171, 172, 176, 179, 183, 185, 187, 188, 189, 193, 195, 199, 200, 203,
    206, 209, 211, 213, 219, 224, 230, 231, 233, 235, 237, 239, 240, 246, 250, 255,
    261, 263, 265, 267, 269, 275, 280, 280, 280, 285, 290, 294, 298, 303, 308, 308,
    308, 308, 308, 308, 311, 314, 314, 314, 314, 314,
};
static const u_short tList[314] = {
    0, 29, 30, 29, 0, 29, 30, 29, 0, 35, 35, 35, 37, 37,
    29, 30, 29, 0, 34, 35, 39, 40, 35, 38, 39, 40, 38, 39,
    37, 41, 42, 43, 36, 37, 41, 42, 43, 29, 30, 36, 37, 29,
    0, 34, 35, 38, 39, 40, 38, 39, 40, 38, 41, 42, 43, 36,
    37, 41, 42, 43, 29, 30, 36, 37, 29, 0, 34, 38, 40, 0x8000,
    38, 40, 41, 43, 36, 41, 43, 0x8001, 29, 30, 36, 0x8001, 29, 0,
    34, 0x8000, 36, 0x8001, 29, 30, 36, 0x8001, 29, 0, 49, 29, 30, 49,
    29, 0, 33, 63, 58, 59, 58, 59, 60, 61, 51, 59, 60, 61,
    50, 51, 49, 50, 29, 30, 49, 29, 0, 32, 33, 53, 57, 62,
    63, 53, 57, 53, 54, 59, 60, 61, 60, 61, 50, 51, 52, 49,
    50, 52, 29, 30, 49, 29, 0, 32, 33, 53, 57, 62, 53, 56,
    57, 53, 54, 55, 0x8004, 0x8004, 51, 52, 49, 50, 51, 52, 29, 30,
    31, 49, 50, 29, 0, 32, 56, 57, 55, 56, 57, 54, 55, 56,
    0x8002, 0x8002, 0x8004, 0x8003, 0x8004, 0x8003, 50, 29, 30, 31, 50, 29, 31, 0,
    1, 2, 3, 44, 44, 45, 0x8002, 45, 46, 0x8002, 46, 47, 0x8003, 47,
    0x8003, 48, 50, 26, 27, 28, 29, 31, 50, 26, 27, 28, 29, 31,
    1, 2, 3, 4, 5, 6, 44, 44, 45, 45, 46, 46, 47, 47,
    48, 48, 23, 24, 25, 26, 27, 28, 25, 26, 27, 28, 4, 5,
    6, 7, 8, 6, 7, 8, 9, 10, 44, 44, 45, 45, 46, 46,
    47, 47, 48, 19, 20, 21, 22, 23, 48, 21, 22, 23, 24, 25,
    7, 8, 9, 10, 11, 9, 10, 11, 12, 13, 12, 13, 14, 15,
    14, 15, 16, 17, 16, 17, 18, 19, 20, 18, 19, 20, 21, 22,
    13, 14, 15, 14, 15, 16,
};

/* Kontakte im Boden: Linien, die die Kugelmitte kreuzt */
static const TTrig tTrigs[T_COUNT] = {
    { 124, 878, 186, 878 },   /* LANE0 */
    { 194, 878, 256, 878 },   /* LANE1 */
    { 264, 878, 326, 878 },   /* LANE2 */
    { 334, 878, 396, 878 },   /* LANE3 */
    { 34, 300, 78, 300 },   /* INLANE_L */
    { 0, 300, 34, 300 },   /* OUTLANE_L */
    { 396, 300, 440, 300 },   /* INLANE_R */
    { 440, 300, 474, 300 },   /* OUTLANE_R */
    { 351, 604, 397, 592 },   /* RAMP */
    { 408, 630, 458, 617 },   /* SPINNER */
    { 474, 700, 512, 700 },   /* SHOOTER */
};

/* Lampen im Spielfeld: Mitte, Groesse, Farbe */
static const TLamp tLamps[L_COUNT] = {
    { 155, 878, 26, 255, 230, 60 },   /* LANE0 */
    { 225, 878, 26, 255, 230, 60 },   /* LANE1 */
    { 295, 878, 26, 255, 230, 60 },   /* LANE2 */
    { 365, 878, 26, 255, 230, 60 },   /* LANE3 */
    { 267, 492, 14, 255, 170, 40 },   /* HOUR0 */
    { 289, 470, 14, 255, 170, 40 },   /* HOUR1 */
    { 297, 440, 14, 255, 170, 40 },   /* HOUR2 */
    { 289, 410, 14, 255, 170, 40 },   /* HOUR3 */
    { 267, 388, 14, 255, 170, 40 },   /* HOUR4 */
    { 237, 380, 14, 255, 170, 40 },   /* HOUR5 */
    { 207, 388, 14, 255, 170, 40 },   /* HOUR6 */
    { 185, 410, 14, 255, 170, 40 },   /* HOUR7 */
    { 177, 440, 14, 255, 170, 40 },   /* HOUR8 */
    { 185, 470, 14, 255, 170, 40 },   /* HOUR9 */
    { 207, 492, 14, 255, 170, 40 },   /* HOUR10 */
    { 237, 500, 14, 255, 170, 40 },   /* HOUR11 */
    { 198, 525, 16, 70, 255, 90 },   /* DROP0 */
    { 227, 531, 16, 70, 255, 90 },   /* DROP1 */
    { 255, 537, 16, 70, 255, 90 },   /* DROP2 */
    { 284, 543, 16, 70, 255, 90 },   /* DROP3 */
    { 349, 505, 26, 70, 150, 255 },   /* RAMP */
    { 397, 488, 24, 80, 230, 255 },   /* SPINNER */
    { 116, 586, 16, 255, 60, 40 },   /* EXTRA */
    { 120, 556, 20, 200, 90, 255 },   /* MIDNIGHT */
    { 183, 318, 18, 255, 240, 210 },   /* MULT0 */
    { 219, 318, 18, 255, 240, 210 },   /* MULT1 */
    { 255, 318, 18, 255, 240, 210 },   /* MULT2 */
    { 291, 318, 18, 255, 240, 210 },   /* MULT3 */
    { 237, 262, 22, 255, 60, 40 },   /* AGAIN */
    { 56, 270, 14, 255, 230, 60 },   /* INLANE_L */
    { 17, 270, 14, 255, 60, 40 },   /* OUTLANE_L */
    { 418, 270, 14, 255, 230, 60 },   /* INLANE_R */
    { 457, 270, 14, 255, 60, 40 },   /* OUTLANE_R */
    { 340, 468, 22, 200, 90, 255 },   /* JACKPOT */
    { 52, 600, 18, 255, 240, 210 },   /* STAND */
    { 182, 770, 76, 255, 150, 50 },   /* BUMP0 */
    { 300, 770, 76, 255, 150, 50 },   /* BUMP1 */
    { 241, 692, 76, 255, 150, 50 },   /* BUMP2 */
    { 96, 270, 64, 255, 70, 50 },   /* SLING_L */
    { 378, 270, 64, 255, 70, 50 },   /* SLING_R */
    { 114, 622, 44, 255, 230, 160 },   /* SAUCER */
};

/* die Drahtrampe: Weg der Kugelmitte (x, z, Hoehe des Rampenbodens) */
#define NRAMP 43
static const short tRamp[NRAMP][3] = {
    { 374, 598, 0 }, { 379, 614, 4 }, { 385, 637, 9 }, { 390, 660, 14 }, { 395, 680, 19 }, { 399, 700, 25 },
    { 400, 720, 30 }, { 398, 741, 35 }, { 394, 761, 40 }, { 386, 780, 44 }, { 374, 796, 48 }, { 360, 810, 51 },
    { 344, 822, 54 }, { 328, 831, 56 }, { 310, 837, 58 }, { 292, 842, 60 }, { 273, 846, 61 }, { 252, 848, 62 },
    { 232, 848, 62 }, { 211, 847, 62 }, { 190, 843, 61 }, { 170, 838, 60 }, { 150, 831, 59 }, { 130, 821, 58 },
    { 112, 810, 56 }, { 97, 796, 54 }, { 83, 780, 52 }, { 72, 762, 50 }, { 63, 741, 48 }, { 57, 717, 45 },
    { 52, 692, 42 }, { 49, 666, 39 }, { 48, 639, 36 }, { 48, 612, 32 }, { 48, 585, 28 }, { 49, 557, 24 },
    { 50, 530, 20 }, { 51, 502, 16 }, { 53, 475, 12 }, { 54, 450, 8 }, { 55, 427, 5 }, { 56, 406, 2 },
    { 56, 392, 0 },
};

/* Fallziele und Glocken: Mitte und Richtung der Vorderseite (zum Zeichnen) */
static const short tDrop[4][3] = {
    { 193, 551, 1910 },
    { 222, 557, 1910 },
    { 250, 563, 1910 },
    { 279, 569, 1910 },
};
static const short tStand[2][3] = {
    { 34, 623, 1459 },
    { 14, 597, 1454 },
};
