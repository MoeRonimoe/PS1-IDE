/* level.h - erzeugt von blender/ps1_export.py aus blender/level.blend. Nicht von Hand aendern. */
#ifndef LEVEL_H
#define LEVEL_H

#include "ps1lib/stage.h"

extern const Stage level;

/* Speicher fuer die Kamerabilder des groessten Raums: static u_long pool[LEVEL_POOL_WORDS]; */
#define LEVEL_POOL_BYTES 475136
#define LEVEL_POOL_WORDS (LEVEL_POOL_BYTES / 4)

#define LEVEL_ROOMS 2
#define LEVEL_ROOM_HAUS 0
#define LEVEL_ROOM_TURM 1

#define LEVEL_CAMS 6
#define LEVEL_CAM_FLUR 0
#define LEVEL_CAM_KAMMER 1
#define LEVEL_CAM_STUBE_NORD 2
#define LEVEL_CAM_STUBE_SUED 3
#define LEVEL_CAM_TURM_KASTEN 4
#define LEVEL_CAM_TURM_TUER 5

#define LEVEL_TRIGS 3
#define LEVEL_TRIG_NOTIZ 0
#define LEVEL_TRIG_KAMIN 1
#define LEVEL_TRIG_KASTEN 2

#define LEVEL_MARKS 8
#define LEVEL_MARK_GEGNER_KAMMER 0
#define LEVEL_MARK_HAUS_TUER 1
#define LEVEL_MARK_MUNITION 2
#define LEVEL_MARK_SCHLUESSEL 3
#define LEVEL_MARK_SICHERUNG 4
#define LEVEL_MARK_START 5
#define LEVEL_MARK_GEGNER_TURM 6
#define LEVEL_MARK_TURM_EINGANG 7

#endif
