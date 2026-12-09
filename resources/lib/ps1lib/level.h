/*
 * level.h - Level aus Sektoren mit Kollision und vorberechneter Sichtbarkeit
 *           (Teil von ps1lib, PS1 IDE; PSYQ und PSn00bSDK)
 *
 * Die IDE macht aus einer OBJ-Datei (Asset-Typ „Level (OBJ mit Sektoren)“) eine LVL-Datei:
 *   - jedes Objekt/jede Gruppe der OBJ ist ein Sektor (Raum, Gang, Hof ...) mit eigenem Mesh,
 *   - Boden und Waende fuer die Kollision, in einem Raster nach Ort sortiert,
 *   - PVS: fuer jeden Sektor die Liste der Sektoren, die man von dort aus sehen kann.
 *     Gezeichnet werden nur diese, der Rest kostet nichts.
 *
 *   #include "ps1lib/level.h"
 *   static Level lvl;
 *   static LevelBody player = { {x, 0, z}, 40, 220, 48 };   // Fusspunkt, Radius, Hoehe, Stufe
 *
 *   level_load(&lvl, ASSET_KARTE, &atlasTex);    // Textur vorher mit gfx_load_tim laden
 *   r3d_set_clip(1);                             // Waende direkt vor der Kamera zuschneiden
 *   level_place(&lvl, &player);                  // auf den Boden stellen
 *   while (1) {
 *       level_move(&lvl, &player, dx, dz);       // gleitet an Waenden entlang, Treppen, Fallen
 *       eye = player.pos; eye.vy -= 200;         // Augenhoehe
 *       r3d_camera(&eye, &look);
 *       level_draw(&lvl, player.sector);         // nur die von dort sichtbaren Sektoren
 *       if (level_sector_visible(&lvl, player.sector, enemy.sector)) ... Gegner zeichnen
 *       if (level_line_of_sight(&lvl, &enemyEye, &eye)) ... Gegner sieht den Spieler
 *   }
 *
 * Koordinaten wie in r3d: y zeigt nach UNTEN. Der Fusspunkt liegt auf dem Boden, der Kopf
 * bei pos.vy - height.
 * Lizenz: MIT - frei in eigenen Spielen verwendbar.
 */
#ifndef PS1LIB_LEVEL_H
#define PS1LIB_LEVEL_H

#include "r3d.h"

#ifndef LEVEL_MAX_SECTORS
#define LEVEL_MAX_SECTORS 64
#endif
#ifndef LEVEL_MAX_CHUNKS
#define LEVEL_MAX_CHUNKS  256     /* Teilstuecke aller Sektoren (je eigenes Mesh) */
#endif
#define LEVEL_GRAVITY   3       /* Fallbeschleunigung je level_move */
#define LEVEL_MAX_FALL  64      /* hoechste Fallgeschwindigkeit     */

#define LEVEL_CEILING   1       /* LevelFloor.flags: Decke (zeigt nach unten) */

/* Daten aus der LVL-Datei */
typedef struct {
    long  cx, cy, cz;           /* Mittelpunkt (Ursprung des Sektor-Meshes) */
    long  radius;
    u_short firstChunk, nchunks;    /* Teilstuecke dieses Sektors */
    short minx, minz, maxx, maxz, miny, maxy;
} LevelSector;

typedef struct {
    long  cx, cy, cz;           /* Ursprung des Teilstueck-Meshes */
    u_long ofsPsm;
} LevelChunk;

typedef struct {
    short v[3][2];              /* Ecken (x, z) */
    short y0;                   /* Hoehe an Ecke 0 */
    u_char sector, flags;
    long  dydx, dydz;           /* Steigung (4096 = 1.0) */
} LevelFloor;

typedef struct {
    short x0, z0, x1, z1;       /* Strecke von oben gesehen */
    short ytop, ybot;           /* Ober- und Unterkante */
    short nx, nz;               /* Normale (4096 = 1.0) */
} LevelWall;

typedef struct {
    const LevelSector *sec;
    const LevelFloor  *floors;
    const LevelWall   *walls;
    const u_long      *cells;
    const u_short     *list;
    const u_char      *pvs;
    const LevelChunk  *chunks;
    int   nsectors, nchunks, nfloors, nwalls, pvsBytes;
    long  gx, gz;               /* Raster: Ursprung, Groesse, Zellgroesse = 1 << shift */
    int   gw, gh, shift;
    int   eyeHeight;            /* Augenhoehe, mit der die Sichtbarkeit berechnet wurde */
    int   drawn;                /* Sektoren beim letzten level_draw */
    Mesh  mesh[LEVEL_MAX_CHUNKS];
} Level;

/* Etwas, das sich durch den Level bewegt (Spieler, Gegner) */
typedef struct {
    VECTOR pos;                 /* Fusspunkt */
    short  radius;              /* Abstand zu Waenden (hoechstens 128) */
    short  height;              /* Koerperhoehe: Waende darueber stoeren nicht */
    short  step;                /* hoechste Stufe, die man ohne Springen hinaufgeht */
    short  vy;                  /* Fallgeschwindigkeit (< 0: Sprung nach oben) */
    long   floorY;              /* Boden unter dem Fusspunkt */
    short  sector;              /* Sektor dieses Bodens, -1 = keiner */
    short  onGround;            /* 1 = steht */
    short  hitWall;             /* 1 = beim letzten level_move an einer Wand entlanggerutscht */
    short  pad;
} LevelBody;

/* 0 = ok, -1 = keine LVL-Daten, -2 = mehr Sektoren als LEVEL_MAX_SECTORS,
   -3 = mehr Teilstuecke als LEVEL_MAX_CHUNKS */
int  level_load(Level *l, u_long *data, const GfxTexture *tex);

/* Zeichnet die von sector aus sichtbaren Sektoren (sector < 0: alle). Liefert die Flaechenzahl. */
int  level_draw(Level *l, int sector);
/* Kann man von Sektor from etwas in Sektor to sehen? (vorberechnet, kostet nichts) */
int  level_sector_visible(const Level *l, int from, int to);

/* Hoechster Boden unter (x, z), der nicht hoeher als ymin liegt (y nach unten: fy >= ymin).
   Liefert den Sektor oder -1 (kein Boden), *floorY = Bodenhoehe. */
int  level_floor(const Level *l, long x, long z, long ymin, long *floorY);
/* Sektor unter einem Fusspunkt */
int  level_sector_at(const Level *l, const VECTOR *feet);

/* Auf den Boden stellen (nach dem Setzen von pos) */
void level_place(const Level *l, LevelBody *b);
/* Bewegen (dx, dz kleiner als der Radius): Waende schieben zurueck, Stufen bis step werden
   hinaufgegangen, ueber Kanten faellt man (vy, LEVEL_GRAVITY). Ohne Boden bleibt man stehen. */
void level_move(const Level *l, LevelBody *b, long dx, long dz);

/* Strecke a -> b gegen Waende, Boeden und Decken: 1 = getroffen, *hit = Trefferpunkt (darf 0 sein) */
int  level_raycast(const Level *l, const VECTOR *a, const VECTOR *b, VECTOR *hit);
#define level_line_of_sight(l, a, b) (!level_raycast((l), (a), (b), 0))

#endif
