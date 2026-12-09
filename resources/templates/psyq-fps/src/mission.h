/* mission.h - Kap Morra: Start, Gegner, Gegenstaende und Ziele (PS1-Einheiten, y nach unten).
 * Erzeugt von tools/gen-assets/fps-level.js zusammen mit assets/festung.obj. */
#ifndef MISSION_H
#define MISSION_H

typedef struct { short x, y, z, ang; } MPos;
typedef struct { short x, y, z, ang, weapon, px, pz; } MEnemy;   /* px/pz: Patrouillenziel (0/0 = keins) */
typedef struct { short x, y, z, kind; } MItem;

static const MPos missionStart = { 3456, 384, -7296, 430 };
static const MPos missionBoat = { 2432, 448, -7834, 1024 };

#define MISSION_ENEMIES 21
static const MEnemy missionEnemies[MISSION_ENEMIES] = {
    { 4224, 64, -5990, 2048, 0, 0, 0 },
    { 4352, 0, -5504, 2048, 1, 0, 0 },
    { 3072, 0, -5376, 1024, 0, 0, 0 },
    { 3533, 0, -5274, 2048, 0, 0, 0 },
    { 3072, 0, -4096, 1024, 0, 5376, -4736 },
    { 6400, 0, -4736, 3072, 1, 0, 0 },
    { 5248, 0, -3840, 2048, 0, 0, 0 },
    { 2816, 0, -2816, 1024, 0, 6144, -3456 },
    { 6784, 0, -3200, 3072, 0, 0, 0 },
    { 3840, -192, -1152, 2048, 0, 0, 0 },
    { 5248, -192, -1536, 3072, 1, 0, 0 },
    { 2560, -192, -1024, 1024, 0, 0, 0 },
    { 1920, 0, -2560, 2048, 0, 2048, -4736 },
    { 768, 0, -2560, 1024, 0, 0, 0 },
    { 1152, 0, -3200, 0, 1, 0, 0 },
    { 768, 0, -4352, 1024, 0, 0, 0 },
    { 1280, 0, -4864, 0, 0, 0, 0 },
    { 7680, 0, -3584, 2048, 1, 0, 0 },
    { 8192, 0, -4352, 3072, 0, 0, 0 },
    { 7424, 384, -1280, 1024, 0, 0, 0 },
    { 8832, 384, -1792, 3072, 1, 0, 0 },
};

/* 0 = Verbandskasten, 1 = Munition, 2 = Granaten */
#define MISSION_PICKUPS 10
static const MItem missionPickups[MISSION_PICKUPS] = {
    { 3456, 0, -5504, 1 },
    { 640, 0, -3200, 0 },
    { 1408, 0, -3968, 1 },
    { 1408, 0, -4736, 2 },
    { 6784, 0, -2688, 1 },
    { 2944, -192, -896, 0 },
    { 8320, 0, -3456, 0 },
    { 9088, 384, -896, 1 },
    { 7296, 384, -2176, 2 },
    { 5504, -192, -2432, 1 },
};

/* Ziele: 0 = Geschuetz, 1 = Munitionslager, 2 = Funkgeraet, 3 = Boot */
#define MISSION_GOALS 4
static const MItem missionGoals[MISSION_GOALS] = {
    { 4480, -192, -1075, 0 },
    { 8192, 384, -870, 1 },
    { 2406, -192, -1152, 2 },
    { 2688, 384, -7501, 3 },
};

/* Kulisse: 0 = Geschuetz, 1 = Funkgeraet, 2 = Munitionskisten */
#define MISSION_PROPS 3
static const MPos missionProps[MISSION_PROPS] = {
    { 4480, -192, -896, 0 },   /* Geschuetz */
    { 2381, -192, -1152, 1024 },   /* Funkgeraet */
    { 8192, 384, -845, 2048 },   /* Munition */
};

#define MISSION_LAMPS 15
static const MItem missionLamps[MISSION_LAMPS] = {   /* kind: 0 = warm, 1 = kalt */
    { 2048, -346, -2816, 0 },
    { 2048, -346, -4352, 0 },
    { 1024, -346, -2816, 0 },
    { 1024, -346, -4352, 0 },
    { 3328, -346, -5504, 0 },
    { 4352, -461, -5504, 0 },
    { 2816, -525, -1280, 1 },
    { 7936, -307, -3840, 1 },
    { 7936, 0, -2688, 1 },
    { 7680, 38, -1280, 1 },
    { 8704, 38, -1536, 1 },
    { 2714, -538, -2714, 0 },
    { 7014, -538, -4710, 0 },
    { 7014, -538, -2714, 0 },
    { 2714, -538, -4710, 0 },
};

#endif
