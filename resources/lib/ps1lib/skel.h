/*
 * skel.h - Skelett-Animation mit Bones (Teil von ps1lib, PS1 IDE)
 *
 * Ein Mesh mit Bones entsteht aus einer OBJ-Datei, deren Objekte/Gruppen
 * (z. B. "body", "head", "arm_l") im Asset als Bones markiert sind
 * (Option "OBJ-Objekte/Gruppen als Bones"). Jeder Vertex gehoert genau einem Bone;
 * Flaechen duerfen Vertices verschiedener Bones verbinden - die Haut dehnt sich dann
 * an den Gelenken mit (wie bei vielen spaeteren PS1-Spielen).
 *
 * Gelenke und Hierarchie legst du im Code fest (Bone-Nummern aus assets.h):
 *
 *   static const SkelBone heroBones[] = {
 *       { -1,                   {0, -60, 0} },  // ASSET_HERO_BONE_BODY: Huefte
 *       { ASSET_HERO_BONE_BODY, {0, -110, 0} }, // ASSET_HERO_BONE_HEAD: Hals
 *       ...
 *   };
 *   skel_init(&hero, &heroMesh, heroBones, ASSET_HERO_BONES);
 *   skel_play(&hero, &walkAnim, frame);         // Pose aus Schluesselbildern
 *   hero.rot[ASSET_HERO_BONE_HEAD].vy = 300;    // oder Bones direkt drehen
 *   skel_draw(&hero, &pos, &rot);
 *
 * Eltern muessen in der Liste vor ihren Kindern stehen. Pivot = Gelenkpunkt im
 * Modell (Ruhepose, in Modelleinheiten wie im konvertierten Mesh).
 * Lizenz: MIT
 */
#ifndef PS1LIB_SKEL_H
#define PS1LIB_SKEL_H

#include "r3d.h"

#ifndef SKEL_MAX_BONES
#define SKEL_MAX_BONES 32
#endif

typedef struct {
    int     parent;     /* Index des Eltern-Bones, -1 = Wurzel */
    SVECTOR pivot;      /* Gelenkpunkt im Modell               */
} SkelBone;

/* Schluesselbild-Animation: nkeys Posen mit je nbones Drehungen */
typedef struct {
    int            nbones;
    int            nkeys;
    int            frames_per_key;  /* Bilder (1/60 s) von einer Pose zur naechsten */
    int            loop;            /* 1 = wiederholen, 0 = auf letzter Pose stehen bleiben */
    const SVECTOR *keys;            /* nkeys * nbones Winkel (4096 = 360 Grad) */
} SkelAnim;

typedef struct {
    const Mesh     *mesh;
    const SkelBone *bones;
    int             count;
    SVECTOR         rot[SKEL_MAX_BONES];   /* aktuelle Pose (lokal zum Eltern-Bone) */
    MATRIX          mat[SKEL_MAX_BONES];   /* berechnet: Bone -> Modell             */
    VECTOR          joint[SKEL_MAX_BONES]; /* berechnet: Gelenkpunkte im Modell     */
} Skeleton;

void skel_init(Skeleton *s, const Mesh *mesh, const SkelBone *bones, int count);
void skel_reset(Skeleton *s);                                   /* Ruhepose */
/* Pose zum Zeitpunkt time (in Bildern) aus einer Animation setzen */
void skel_play(Skeleton *s, const SkelAnim *a, int time);
/* zwei Animationen mischen: w = 0 (nur a) .. 4096 (nur b) - z. B. Gehen -> Rennen */
void skel_play_blend(Skeleton *s, const SkelAnim *a, int ta, const SkelAnim *b, int tb, int w);
int  skel_anim_length(const SkelAnim *a);                       /* Laenge in Bildern */
void skel_update(Skeleton *s);                                  /* mat[] aus rot[] berechnen */
int  skel_draw(Skeleton *s, const VECTOR *pos, const SVECTOR *rot);
/* Weltposition eines Gelenks (z. B. Hand fuer ein Schwert), nach skel_draw/skel_update */
void skel_joint_world(const Skeleton *s, int bone, const VECTOR *pos, const SVECTOR *rot, VECTOR *out);

#endif
