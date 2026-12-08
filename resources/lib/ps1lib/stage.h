/*
 * stage.h - Kulissen mit festen Kameras und vorgerenderten Hintergruenden (Teil von ps1lib, PS1 IDE)
 *
 * Die Szene wird in Blender gebaut: Kameras, Boden zum Laufen, Kamerazonen, Ausloeser, Tueren und
 * Marken. blender/ps1_export.py rendert daraus pro Kamera ein Hintergrundbild (auf der CD) und
 * schreibt alles andere nach src/level.c und src/level.h (siehe README des Projekts).
 *
 *   static u_long pool[LEVEL_POOL_WORDS];          // Platz fuer die Kamerabilder eines Raums
 *   stage_init(&level, pool, sizeof(pool));
 *   stage_load_room(level.marks[LEVEL_MARK_START].room);   // laedt die Bilder von der CD
 *   ...
 *   stage_move(&pos, dx, dz, 30);                  // laufen, Waende/Kanten bremsen
 *   stage_follow(&pos);                            // Kamera passend zur Zone waehlen
 *   stage_draw();                                  // Hintergrund + Verdecker in die OT
 *   skel_draw(...);                                // Figuren ganz normal mit r3d zeichnen
 *
 * Verdecker: Teile des Hintergrunds, die vor Figuren liegen koennen (Saeulen, Moebel), stehen
 * als Ausschnitte unter dem Bild (ab Zeile 256) und werden mit ihrer Tiefe einsortiert. Figuren
 * dahinter verschwinden so hinter dem gemalten Objekt.
 * Lizenz: MIT
 */
#ifndef PS1LIB_STAGE_H
#define PS1LIB_STAGE_H

#include "r3d.h"
#include "disc.h"

#ifndef STAGE_MAX_CAMS
#define STAGE_MAX_CAMS 16   /* Kameras pro Raum */
#endif
#ifndef STAGE_STEP
#define STAGE_STEP 40       /* hoechste Stufe, die eine Figur hinauf- oder hinabgeht (40 cm) */
#endif

/* Dreieck des begehbaren Bodens (Welt: y zeigt nach unten, 100 = 1 m) */
typedef struct {
    short x[3], y[3], z[3];
} StageTri;

/* Dreieck in der Draufsicht: Kamerazone, Ausloeser oder Tuer */
typedef struct {
    short x[3], z[3];
    short y;                /* mittlere Hoehe (nur fuer stage_debug) */
    short id;               /* Kamera, Ausloeser-Nummer oder Ziel-Marke */
} StageArea;

/* Ausschnitt des Kamerabilds, der vor Figuren gezeichnet wird */
typedef struct {
    short sx, sy;           /* Position auf dem Bildschirm               */
    short u, v;             /* Position im Kamerabild (v >= 256)         */
    short w, h;
    long  depth;            /* Kameratiefe des Verdeckers (wie r3d_view_depth) */
} StageMask;

typedef struct {
    MATRIX           view;  /* Welt -> Kamera (r3d_camera_matrix)        */
    short            h;     /* Brennweite (r3d_set_projection)           */
    short            room;
    const char      *file;  /* Kamerabild auf der CD (TIM)               */
    long             bytes; /* Groesse auf ganze Sektoren aufgerundet    */
    short            nmasks;
    const StageMask *masks;
} StageCamera;

/* Marke: Startpunkt, Gegenstand, Gegner ... (ein "Empty" in Blender) */
typedef struct {
    short x, y, z;
    short yaw;              /* Blickrichtung 0..4095 (0 = +z, 1024 = +x) */
    short room;
} StageMark;

typedef struct {
    short cam0, ncam;       /* Ausschnitte der globalen Listen */
    short floor0, nfloor;
    short zone0, nzone;
    short trig0, ntrig;
    short door0, ndoor;
} StageRoom;

typedef struct {
    short              nrooms;
    const StageRoom   *rooms;
    const StageCamera *cams;
    const StageTri    *floor;
    const StageArea   *zones;   /* id = Kamera                        */
    const StageArea   *trigs;   /* id = Ausloeser (LEVEL_TRIG_...)     */
    const StageArea   *doors;   /* id = Ziel-Marke (LEVEL_MARK_...)    */
    short              nmarks;
    const StageMark   *marks;
} Stage;

void stage_init(const Stage *s, u_long *pool, long poolBytes);
/* Kamerabilder eines Raums von der CD laden (blockiert ~0,3 s pro Bild). 0 = ok, < 0 = DISC_... */
int  stage_load_room(int room);
int  stage_room(void);
void stage_set_camera(int cam);              /* Bild in den VRAM, r3d-Kamera setzen */
int  stage_camera(void);                     /* aktuelle Kamera, -1 = keine          */
/* Kamera nach der Zone unter pos waehlen. Liefert 1, wenn die Kamera gewechselt hat. */
int  stage_follow(const VECTOR *pos);
void stage_draw(void);                       /* Hintergrund + Verdecker einsortieren */

/* Boden unter (x, z), der y am naechsten liegt. 1 = gefunden, Hoehe in *floorY */
int  stage_floor(long x, long y, long z, long *floorY);
/* pos um (dx, dz) bewegen, ohne den Boden zu verlassen (Figur mit Radius r, gleitet an Kanten).
   pos->vy folgt dem Boden. Liefert 0 = frei, 1 = an einer Kante entlang, 2 = blockiert */
int  stage_move(VECTOR *pos, long dx, long dz, int r);
int  stage_trigger(const VECTOR *pos);        /* Ausloeser unter pos oder -1          */
int  stage_door(const VECTOR *pos);           /* Ziel-Marke der Tuer unter pos oder -1 */
const StageMark *stage_mark(int id);

/* Hilfslinien: 1 = Boden, 2 = Kamerazonen, 4 = Ausloeser und Tueren (kombinierbar) */
void stage_debug(int what);

#endif
