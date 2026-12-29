/*
 * r3d.h - 3D-Grundlagen (Teil von ps1lib, PS1 IDE; PSYQ und PSn00bSDK)
 *
 * Kamera, Meshes aus OBJ-Dateien (von der IDE ins PSM-Format konvertiert),
 * Nebel, LOD-System, Billboards und Schatten.
 *
 *   #include "ps1lib/r3d.h"
 *   static Mesh car;
 *   VECTOR  pos = {0, 0, 0};
 *   SVECTOR rot = {0, 0, 0};
 *
 *   gfx_init(0);
 *   r3d_init();
 *   mesh_load(&car, ASSET_CAR);                  // OBJ-Asset aus assets.h
 *   r3d_set_fog(3000, 8000, 90, 140, 200);       // Nebel ab 3000, voll bei 8000
 *   while (1) {
 *       r3d_camera_lookat(&eye, &pos);
 *       rot.vy += 16;                            // 4096 = 360 Grad
 *       r3d_draw_mesh(&car, &pos, &rot);
 *       gfx_frame_end();
 *   }
 *
 * Koordinaten wie auf der PS1 ueblich: x nach rechts, y nach UNTEN, z nach vorne
 * (in den Bildschirm). Der OBJ-Konverter dreht Modelle aus Blender & Co. passend.
 * Winkel: 4096 = 360 Grad. Festkomma: 4096 = 1.0.
 *
 * Ordering Table: Eintraege 0..R3D_OT_FIRST-1 bleiben frei fuer HUD und 2D
 * (vorne), dahinter liegt die 3D-Welt.
 * Lizenz: MIT - frei in eigenen Spielen verwendbar.
 */
#ifndef PS1LIB_R3D_H
#define PS1LIB_R3D_H

#include "gfx.h"
#include <inline_c.h>

/*
 * GTE-Befehle. Die Makros aus PSYQs inline_c.h/inline_o.h schreiben nur Platzhalter
 * (.word 0x...3f), die Sonys DMPSX-Werkzeug nachtraeglich im Objektcode ersetzt (PSn00bSDK
 * hat echte Befehle, die Definitionen hier sind dieselben).
 * Mit GCC ohne DMPSX fuehrt das zu einer Exception - darum hier die echten COP2-Befehle.
 * Lade-/Speicher-Makros (gte_ldv3, gte_stsxy3, ...) aus inline_c.h funktionieren normal.
 * Wichtig: inline_c.h nicht nach r3d.h noch einmal einbinden.
 */
#undef gte_rtps
#undef gte_rtpt
#undef gte_nclip
#undef gte_avsz3
#undef gte_avsz4
#undef gte_dpcs
#undef gte_dpct
#undef gte_intpl
#undef gte_ncs
#undef gte_nct
#undef gte_nccs
#undef gte_ncct
#undef gte_ncds
#undef gte_ncdt
#undef gte_cc
#undef gte_cdp
#undef gte_sqr0
#undef gte_sqr12
#undef gte_op0
#undef gte_op12
#undef gte_gpf0
#undef gte_gpf12
#undef gte_gpl0
#undef gte_gpl12
#define R3D_COP2(op) __asm__ volatile ("nop; nop; cop2 " #op : : : "memory")
#define gte_rtps()  R3D_COP2(0x0180001)   /* einen Punkt drehen, verschieben, projizieren */
#define gte_rtpt()  R3D_COP2(0x0280030)   /* drei Punkte auf einmal                     */
#define gte_nclip() R3D_COP2(0x1400006)   /* Flaechenorientierung (Rueckseite?)         */
#define gte_avsz3() R3D_COP2(0x158002D)   /* mittlere Tiefe von 3 Punkten -> OTZ        */
#define gte_avsz4() R3D_COP2(0x168002E)   /* mittlere Tiefe von 4 Punkten -> OTZ        */
#define gte_dpcs()  R3D_COP2(0x0780010)   /* Farbe Richtung Nebelfarbe ziehen           */
#define gte_dpct()  R3D_COP2(0x0F8002A)
#define gte_intpl() R3D_COP2(0x0980011)
#define gte_ncs()   R3D_COP2(0x0C8041E)   /* Lichtberechnung aus Normale                */
#define gte_nct()   R3D_COP2(0x0D80420)
#define gte_nccs()  R3D_COP2(0x108041B)
#define gte_ncct()  R3D_COP2(0x118043F)
#define gte_ncds()  R3D_COP2(0x0E80413)
#define gte_ncdt()  R3D_COP2(0x0F80416)
#define gte_cc()    R3D_COP2(0x138041C)
#define gte_cdp()   R3D_COP2(0x1280414)
#define gte_sqr0()  R3D_COP2(0x0A00428)
#define gte_sqr12() R3D_COP2(0x0A80428)
#define gte_op0()   R3D_COP2(0x170000C)
#define gte_op12()  R3D_COP2(0x178000C)
#define gte_gpf0()  R3D_COP2(0x190003D)
#define gte_gpf12() R3D_COP2(0x198003D)
#define gte_gpl0()  R3D_COP2(0x1A0003E)
#define gte_gpl12() R3D_COP2(0x1A8003E)

#ifndef R3D_MAX_VERTS
#define R3D_MAX_VERTS 1536      /* Vertices pro Mesh (Puffer fuer transformierte Punkte) */
#endif
#ifndef R3D_OT_FIRST
#define R3D_OT_FIRST  16        /* erster OT-Eintrag fuer 3D */
#endif
#define R3D_ONE       4096      /* 1.0 in Festkomma */

/* Flaechen-Flags (PsmFace.col[0].cd) */
#define PSM_QUAD      1
#define PSM_TEXTURED  2
#define PSM_GOURAUD   4
#define PSM_DOUBLE    8
#define PSM_SEMI      16

/* ---- PSM-Format (siehe IDE: src/main/convert/obj.js) ---- */
typedef struct {
    u_short v[4];       /* Vertex-Indizes (Dreieck: v[3] unbenutzt)              */
    CVECTOR col[4];     /* Eckfarben, Licht eingebacken; col[0].cd = Flags        */
    u_char  uv[4][2];   /* Texturkoordinaten relativ zur Textur                  */
    CVECTOR lod;        /* mittlere Texturfarbe fuer die untexturierte LOD-Stufe  */
} PsmFace;

typedef struct {
    u_short first, count;   /* Vertices eines Bones (nach Bone sortiert) */
} PsmBone;

typedef struct {
    char    magic[4];       /* "PSM1" */
    u_short version, flags;
    u_short nverts, nfaces, nframes, nbones;
    short   radius;
    u_short texw, texh;
    short   pad;
    short   bmin[3], bmax[3];
    u_long  ofsVerts, ofsFaces, ofsBones;
} PsmHeader;

typedef struct {
    SVECTOR          *verts;    /* nframes * nverts Punkte          */
    PsmFace          *faces;
    PsmBone          *bones;
    int               nverts, nfaces, nframes, nbones;
    int               radius;   /* Kugel um den Ursprung (Culling)  */
    const GfxTexture *tex;      /* 0 = untexturiert zeichnen        */
    short             sort;     /* R3D_SORT_... (mesh_set_sort)     */
    short             zbias;    /* Tiefenversatz beim Einsortieren  */
} Mesh;

/* Tiefensortierung: Die PS1 hat keinen Z-Buffer. Jede Flaeche kommt nach EINER Tiefe
   in die Ordering Table, weiter hinten liegende werden zuerst gezeichnet.
   Grosse Flaechen (Boden, Plattformen) haben ihre Mitte oft naeher an der Kamera als
   eine Figur, die hinten darauf steht -> der Boden wird ueber die Figur gemalt.
   R3D_SORT_FAR sortiert solche Meshes nach ihrem hintersten Eckpunkt ein.
   Ausserdem faellt eine Flaeche ganz weg, sobald eine Ecke hinter der Kamera liegt: grosse
   Flaechen deshalb beim Konvertieren unterteilen (Asset-Option "Flaechen unterteilen"). */
#define R3D_SORT_AVG  0   /* Mitte der Flaeche (Standard, fuer Figuren und Objekte)      */
#define R3D_SORT_FAR  1   /* hinterster Eckpunkt: Boeden, Plattformen, Strassen         */
#define R3D_SORT_NEAR 2   /* vorderster Eckpunkt: Dinge, die eher vorne liegen sollen    */

/* PSM-Daten (z. B. ASSET_CAR) eintragen. 0 = ok, -1 = keine PSM-Datei. */
int  mesh_load(Mesh *m, u_long *data);
void mesh_set_texture(Mesh *m, const GfxTexture *tex);
/* Sortierung fuer dieses Mesh (R3D_SORT_...). bias > 0 schiebt es zusaetzlich nach hinten
   (in Tiefeneinheiten, z. B. halbe Figurenbreite), bias < 0 nach vorne. */
void mesh_set_sort(Mesh *m, int mode, int bias);

/* Mesh per Code erzeugen (Strecken, Gelaende, ...): eigene Arrays, Radius wird berechnet */
void mesh_init(Mesh *m, SVECTOR *verts, int nverts, PsmFace *faces, int nfaces);
/* Viereck wie bei POLY_F4: v0 oben links, v1 oben rechts, v2 unten links, v3 unten rechts
   - so von der sichtbaren Seite aus gesehen. Farbe 128 = Textur unveraendert. */
void mesh_quad(PsmFace *f, int v0, int v1, int v2, int v3, u_char r, u_char g, u_char b);
/* Dreieck, von der sichtbaren Seite aus gesehen im Uhrzeigersinn */
void mesh_tri(PsmFace *f, int v0, int v1, int v2, u_char r, u_char g, u_char b);
/* einzelne Eckfarbe (macht die Flaeche gouraud-schattiert) */
void mesh_face_color(PsmFace *f, int corner, u_char r, u_char g, u_char b);
/* Texturkoordinaten (in Texeln, relativ zur Textur) + Farbe fuer die untexturierte LOD-Stufe */
void mesh_face_uv(PsmFace *f, int u0, int v0, int u1, int v1, int u2, int v2, int u3, int v3,
                  u_char lodR, u_char lodG, u_char lodB);

/* ---- Einrichtung und Kamera ---- */
void r3d_init(void);                         /* nach gfx_init() aufrufen */
void r3d_set_projection(int h);              /* Brennweite (Standard 300 ~ 56 Grad) */
int  r3d_projection(void);                    /* aktuelle Brennweite */
/* Bildmitte der 3D-Ansicht (Standard 160, 120), z. B. hoeher, wenn unten eine Leiste liegt:
   r3d_set_center(160, 96). Projektion, Zuschneiden und Sichtpruefung richten sich danach. */
void r3d_set_center(int x, int y);
void r3d_camera_lookat(const VECTOR *eye, const VECTOR *target);
void r3d_camera(const VECTOR *pos, const SVECTOR *rot);  /* Position + Blickrichtung */
const MATRIX *r3d_view(void);                /* aktuelle Welt -> Kamera Matrix */
/* Welt -> Kamera Matrix direkt setzen (Zeilen: rechts, unten, vorne; t = -R * Auge),
   z. B. eine aus Blender exportierte feste Kamera (stage.h) */
void r3d_camera_matrix(const MATRIX *view);

/* Drehmatrix: zuerst Rollen (z), dann Nicken (x), dann Gieren (y) */
void r3d_rot_matrix(const SVECTOR *rot, MATRIX *m);
/* Objekt -> Welt (Drehung + Position) */
void r3d_object_matrix(MATRIX *m, const VECTOR *pos, const SVECTOR *rot);
/* out = parent * child (mit Verschiebung), z. B. Propeller am Flugzeug, Rad am Auto */
void r3d_matrix_compose(const MATRIX *parent, const MATRIX *child, MATRIX *out);

/* ---- Darstellung ---- */
/* Nebel: ab Tiefe near einblenden, ab far volle Nebelfarbe (near >= far: aus).
   Setzt auch die Hintergrundfarbe auf die Nebelfarbe. */
void r3d_set_fog(int near, int far, u_char r, u_char g, u_char b);
/* Abdunkeln: alles danach Gezeichnete gleichmaessig um amount/4096 Richtung (r, g, b) ziehen,
   unabhaengig von der Tiefe - z. B. Figuren und Moebel im Schatten (4096 = ganz die Farbe).
   Nutzt den Nebel und ersetzt ihn; 0 schaltet beides aus. Die Hintergrundfarbe bleibt. */
void r3d_set_shade(int amount, u_char r, u_char g, u_char b);
/* Alles hinter far wird nicht gezeichnet (Standard 12000) */
void r3d_set_draw_distance(int far);
/* LOD-System: texturierte Flaechen hinter dist werden einfarbig (mittlere Texturfarbe)
   und laufen sauber in den Nebel. 0 = aus. */
void r3d_set_lod(int dist);
/* Tiefe >> shift = OT-Eintrag (Standard 3: 8 Einheiten pro Eintrag) */
void r3d_set_ot_shift(int shift);
/* OT-Eintraege fuer 3D (Standard R3D_OT_FIRST .. GFX_OT_LEN - 2). Z. B. die Waffe in der
   Ego-Perspektive vor allem anderen: r3d_set_ot_range(2, R3D_OT_FIRST - 1), zeichnen, dann
   r3d_set_ot_range(R3D_OT_FIRST, GFX_OT_LEN - 2) */
void r3d_set_ot_range(int first, int last);
/* Nahebene: Flaechen mit einer Ecke naeher als z (Standard 16) fallen weg ... */
void r3d_set_near(int z);
/* ... ausser Zuschneiden ist an (Standard aus): dann werden sie (und fuer die GPU zu grosse
   Flaechen) an der Nahebene und am Bildrand zugeschnitten. Fuer Ego-Perspektive und Raeume,
   in denen man dicht vor Waenden steht. Gilt nicht fuer Bone-Meshes. */
void r3d_set_clip(int on);
/* OT-Eintrag fuer eine Kameratiefe, z. B. um ein 2D-Sprite zwischen 3D-Flaechen einzusortieren:
   gfx_sprite(&t, x, y, r3d_ot_index(r3d_view_depth(&pos))) */
int  r3d_ot_index(int depth);

/* ---- Meshes zeichnen (liefern die Anzahl gezeichneter Flaechen) ---- */
int  r3d_draw_mesh(const Mesh *m, const VECTOR *pos, const SVECTOR *rot);
int  r3d_draw_mesh_frame(const Mesh *m, int frame, const VECTOR *pos, const SVECTOR *rot);
/* Vertex-Animation: zwischen Bild a und b ueberblenden, t = 0..4096 */
int  r3d_draw_mesh_anim(const Mesh *m, int a, int b, int t, const VECTOR *pos, const SVECTOR *rot);
/* mit fertiger Objekt->Welt-Matrix (z. B. fuer Fahrzeuge auf schraegem Boden) */
int  r3d_draw_mesh_matrix(const Mesh *m, int frame, const MATRIX *world);
/* eigene Vertex-Daten (z. B. per Code verformt), gleiche Anzahl wie m->nverts */
int  r3d_draw_mesh_verts(const Mesh *m, const SVECTOR *verts, const MATRIX *world);
/* Bones: je Bone eine Bone->Objekt-Matrix (siehe skel.h) */
int  r3d_draw_mesh_bones(const Mesh *m, const MATRIX *bones, const MATRIX *world);

/* LOD-Stufen: mesh[0] = detailliert, je weiter weg desto einfacher */
#define R3D_LOD_LEVELS 4
typedef struct {
    const Mesh *mesh[R3D_LOD_LEVELS];
    int         dist[R3D_LOD_LEVELS];   /* ab dieser Tiefe Stufe i+1 */
    int         count;
    int         level;                  /* aktuell gewaehlte Stufe   */
} MeshLod;
const Mesh *r3d_lod_select(MeshLod *l, int depth);   /* mit Hysterese gegen Flackern */
int  r3d_draw_lod(MeshLod *l, const VECTOR *pos, const SVECTOR *rot);

/* Himmel und Boden als Hintergrund (hinter allem): Verlauf von sky (oben) zur
   Horizontfarbe (= Nebelfarbe) und von dort zu ground. Folgt Neigen und Rollen der Kamera.
   Spart riesige Bodenpolygone: nur die Naehe muss aus Meshes bestehen.
   Mit Nebel passt der Bodenverlauf zur Kamerahoehe ueber dem Boden (y = 0, siehe
   r3d_set_ground_level): so geht ein flaches Boden-Mesh nahtlos in den Hintergrund ueber. */
void r3d_horizon(u_char skyR, u_char skyG, u_char skyB, u_char groundR, u_char groundG, u_char groundB);
void r3d_set_ground_level(long y);

/* ---- Hilfen ---- */
/* Weltpunkt -> Bildschirm. Liefert die Tiefe (<= 0: hinter der Kamera). */
int  r3d_project(const VECTOR *world, int *sx, int *sy);
int  r3d_view_depth(const VECTOR *world);
int  r3d_sphere_visible(const VECTOR *center, int radius);
/* Textur als Billboard (immer zur Kamera gedreht), size = Breite in Welteinheiten */
void r3d_billboard(const GfxTexture *t, const VECTOR *pos, int size, u_char r, u_char g, u_char b);
/* runder Schatten auf dem Boden unter pos (y = Bodenhoehe) */
void r3d_shadow(const VECTOR *pos, int radius, int darkness);
void r3d_line(const VECTOR *a, const VECTOR *b, u_char r, u_char g, u_char bl);
int  r3d_distance(const VECTOR *a, const VECTOR *b);
/* Winkel des Vektors (x, z): 0 = +z (vorne), 1024 = +x (rechts); 4096 = 360 Grad */
int  r3d_atan2(int x, int z);
/* kuerzeste Differenz zweier Winkel (-2048..2047) */
#define r3d_angle_diff(a, b) ((((a) - (b) + 2048) & 4095) - 2048)
int  r3d_faces_drawn(void);                 /* Flaechen im letzten Frame (Statistik) */
int  r3d_faces_tested(void);                /* davon geprueft (sichtbare Meshes, alle Flaechen) */

#endif
