/*
 * r3d.c - 3D-Grundlagen fuer PSYQ (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 *
 * Ablauf pro Mesh:
 *   1. Kugeltest gegen das Sichtfeld (ganze Objekte ausserhalb kosten fast nichts)
 *   2. alle Vertices mit der GTE transformieren (RTPT: drei Punkte auf einmal)
 *   3. je Flaeche: Rueckseiten entfernen, Tiefe -> OT-Eintrag, Nebel, Primitive erzeugen
 */
#include "r3d.h"

static MATRIX  s_view;                  /* Welt -> Kamera */
static int     s_h = 300;               /* Brennweite     */
static int     s_cx = GFX_SCREEN_W / 2, s_cy = GFX_SCREEN_H / 2;   /* Bildmitte (r3d_set_center) */
static int     s_near = 16;
static int     s_far = 12000;
static int     s_otShift = 3;
static int     s_lod;
static int     s_fogOn, s_fogNear, s_fogFar, s_fogMul;
static int     s_fogConst = -1;         /* >= 0: fester Anteil statt Nebel nach Tiefe (r3d_set_shade) */
static long    s_eyeY, s_groundY;       /* Kamerahoehe und Bodenhoehe fuer r3d_horizon */
static u_char  s_fogR, s_fogG, s_fogB;
static int     s_faces, s_facesLast, s_tested, s_testedLast, s_statFrame = -1;
static int     s_clip;                  /* Flaechen an Nahebene und Bildrand zuschneiden */
static int     s_inside;                /* aktuelles Mesh liegt ganz im Bild (sphere_inside) */
static MATRIX  s_cur;                   /* Objekt -> Kamera des gerade gezeichneten Meshes */
static const SVECTOR *s_curVerts;       /* dessen Vertices (0 = Zuschneiden nicht moeglich) */
static const GfxTexture *s_curTex;

static long    s_sxy[R3D_MAX_VERTS];    /* Bildschirmposition (x | y << 16) */
static long    s_sz[R3D_MAX_VERTS];     /* Tiefe */
static SVECTOR s_tmp[R3D_MAX_VERTS];    /* ueberblendete Vertex-Animation */

#define SX(v) ((short)(v))
#define SY(v) ((short)((v) >> 16))
#define SETXY(dst, v) (*(long *)&(dst) = (v))
/* Die GTE-Lade-Makros lesen Speicher, ohne es dem Compiler zu sagen: vorher alles schreiben */
#define GTE_BARRIER() __asm__ volatile("" ::: "memory")

/* ------------------------------------------------------------------------- */

int mesh_load(Mesh *m, u_long *data)
{
    PsmHeader *h = (PsmHeader *)data;
    if (!data || h->magic[0] != 'P' || h->magic[1] != 'S' || h->magic[2] != 'M' || h->magic[3] != '1') return -1;
    m->verts   = (SVECTOR *)((char *)data + h->ofsVerts);
    m->faces   = (PsmFace *)((char *)data + h->ofsFaces);
    m->bones   = h->ofsBones ? (PsmBone *)((char *)data + h->ofsBones) : 0;
    m->nverts  = h->nverts;
    m->nfaces  = h->nfaces;
    m->nframes = h->nframes ? h->nframes : 1;
    m->nbones  = h->nbones;
    m->radius  = h->radius;
    m->tex     = 0;
    m->sort    = R3D_SORT_AVG;
    m->zbias   = 0;
    return 0;
}

void mesh_set_texture(Mesh *m, const GfxTexture *tex)
{
    m->tex = tex;
}

void mesh_set_sort(Mesh *m, int mode, int bias)
{
    m->sort = mode;
    m->zbias = bias;
}

void mesh_init(Mesh *m, SVECTOR *verts, int nverts, PsmFace *faces, int nfaces)
{
    int i;
    long r2 = 0;
    for (i = 0; i < nverts; i++) {
        long x = verts[i].vx, y = verts[i].vy, z = verts[i].vz;
        long d = (x * x + y * y + z * z) >> 2;          /* /4 gegen Ueberlauf */
        if (d > r2) r2 = d;
    }
    m->verts = verts;
    m->faces = faces;
    m->bones = 0;
    m->nverts = nverts;
    m->nfaces = nfaces;
    m->nframes = 1;
    m->nbones = 0;
    m->radius = (SquareRoot0(r2) << 1) + 1;
    m->tex = 0;
    m->sort = R3D_SORT_AVG;
    m->zbias = 0;
}

static void face_init(PsmFace *f, int n, u_char r, u_char g, u_char b)
{
    int k;
    for (k = 0; k < 4; k++) {
        f->col[k].r = r; f->col[k].g = g; f->col[k].b = b; f->col[k].cd = 0;
        f->uv[k][0] = f->uv[k][1] = 0;
    }
    f->col[0].cd = n == 4 ? PSM_QUAD : 0;
    f->lod.r = r; f->lod.g = g; f->lod.b = b; f->lod.cd = 0;
}

void mesh_quad(PsmFace *f, int v0, int v1, int v2, int v3, u_char r, u_char g, u_char b)
{
    face_init(f, 4, r, g, b);
    f->v[0] = v0; f->v[1] = v1; f->v[2] = v2; f->v[3] = v3;
}

void mesh_tri(PsmFace *f, int v0, int v1, int v2, u_char r, u_char g, u_char b)
{
    face_init(f, 3, r, g, b);
    f->v[0] = v0; f->v[1] = v1; f->v[2] = v2; f->v[3] = v0;
}

void mesh_face_color(PsmFace *f, int corner, u_char r, u_char g, u_char b)
{
    f->col[corner].r = r;
    f->col[corner].g = g;
    f->col[corner].b = b;
    f->col[0].cd |= PSM_GOURAUD;
}

void mesh_face_uv(PsmFace *f, int u0, int v0, int u1, int v1, int u2, int v2, int u3, int v3,
                  u_char lodR, u_char lodG, u_char lodB)
{
    f->uv[0][0] = u0; f->uv[0][1] = v0;
    f->uv[1][0] = u1; f->uv[1][1] = v1;
    f->uv[2][0] = u2; f->uv[2][1] = v2;
    f->uv[3][0] = u3; f->uv[3][1] = v3;
    f->lod.r = lodR; f->lod.g = lodG; f->lod.b = lodB;
    f->col[0].cd |= PSM_TEXTURED;
}

/* ------------------------------------------------------------------------- */

void r3d_init(void)
{
    InitGeom();
    r3d_set_center(GFX_SCREEN_W / 2, GFX_SCREEN_H / 2);
    r3d_set_projection(300);
    r3d_set_draw_distance(12000);
    s_fogOn = 0;
    s_fogConst = -1;
    s_lod = 0;
    {
        VECTOR eye, at;
        eye.vx = eye.vy = 0;
        eye.vz = -1000;
        at.vx = at.vy = at.vz = 0;
        r3d_camera_lookat(&eye, &at);
    }
}

void r3d_set_center(int x, int y)
{
    s_cx = x;
    s_cy = y;
    SetGeomOffset(x, y);
}

void r3d_set_projection(int h)
{
    s_h = h;
    SetGeomScreen(h);
}

int r3d_projection(void)
{
    return s_h;
}

const MATRIX *r3d_view(void)
{
    return &s_view;
}

void r3d_rot_matrix(const SVECTOR *rot, MATRIX *m)
{
    /* M = Ry(gieren) * Rx(nicken) * Rz(rollen) */
    int sy = isin(rot->vy), cy = icos(rot->vy);
    int sx, cx, sz, cz, sysx, cysx;
    if (rot->vx == 0 && rot->vz == 0) {
        /* nur gieren (der haeufigste Fall): dasselbe Ergebnis wie unten mit sin 0 = 0 und
           cos 0 = 4096, aber ohne vier Sinus-Rechnungen und neun Multiplikationen */
        m->m[0][0] = cy; m->m[0][1] = 0;    m->m[0][2] = sy;
        m->m[1][0] = 0;  m->m[1][1] = 4096; m->m[1][2] = 0;
        m->m[2][0] = -sy; m->m[2][1] = 0;   m->m[2][2] = cy;
        return;
    }
    sx = isin(rot->vx); cx = icos(rot->vx);
    sz = isin(rot->vz); cz = icos(rot->vz);
    sysx = (sy * sx) >> 12; cysx = (cy * sx) >> 12;

    m->m[0][0] = (cy * cz + sysx * sz) >> 12;
    m->m[0][1] = (-cy * sz + sysx * cz) >> 12;
    m->m[0][2] = (sy * cx) >> 12;
    m->m[1][0] = (cx * sz) >> 12;
    m->m[1][1] = (cx * cz) >> 12;
    m->m[1][2] = -sx;
    m->m[2][0] = (-sy * cz + cysx * sz) >> 12;
    m->m[2][1] = (sy * sz + cysx * cz) >> 12;
    m->m[2][2] = (cy * cx) >> 12;
}

void r3d_object_matrix(MATRIX *m, const VECTOR *pos, const SVECTOR *rot)
{
    r3d_rot_matrix(rot, m);
    m->t[0] = pos->vx;
    m->t[1] = pos->vy;
    m->t[2] = pos->vz;
}

void r3d_matrix_compose(const MATRIX *parent, const MATRIX *child, MATRIX *out)
{
    CompMatrixLV((MATRIX *)parent, (MATRIX *)child, out);
}

static void view_translation(const VECTOR *eye)
{
    VECTOR t;
    s_eyeY = eye->vy;
    ApplyMatrixLV(&s_view, (VECTOR *)eye, &t);
    s_view.t[0] = -t.vx;
    s_view.t[1] = -t.vy;
    s_view.t[2] = -t.vz;
}

void r3d_camera(const VECTOR *pos, const SVECTOR *rot)
{
    MATRIX m;
    int i, j;
    r3d_rot_matrix(rot, &m);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) s_view.m[i][j] = m.m[j][i];   /* Kamera-Drehung umkehren */
    view_translation(pos);
}

void r3d_camera_matrix(const MATRIX *view)
{
    s_view = *view;
    /* Augenhoehe fuer r3d_horizon: Auge = -R^T * t */
    s_eyeY = -(((long)s_view.m[0][1] * s_view.t[0] + (long)s_view.m[1][1] * s_view.t[1] +
                (long)s_view.m[2][1] * s_view.t[2]) >> 12);
}

void r3d_camera_lookat(const VECTOR *eye, const VECTOR *target)
{
    long dx = target->vx - eye->vx, dy = target->vy - eye->vy, dz = target->vz - eye->vz;
    long len, fx, fy, fz, rx, rz, rl;

    while (dx > 16383 || dx < -16383 || dy > 16383 || dy < -16383 || dz > 16383 || dz < -16383) {
        dx >>= 1; dy >>= 1; dz >>= 1;
    }
    len = SquareRoot0(dx * dx + dy * dy + dz * dz);
    if (len == 0) return;
    fx = (dx << 12) / len;
    fy = (dy << 12) / len;
    fz = (dz << 12) / len;

    /* rechts = (unten x vorne), normiert; unten = vorne x rechts */
    rl = SquareRoot0(fx * fx + fz * fz);
    if (rl == 0) { rx = 4096; rz = 0; }        /* senkrecht nach oben/unten */
    else { rx = (fz << 12) / rl; rz = (-fx << 12) / rl; }

    s_view.m[0][0] = rx;  s_view.m[0][1] = 0;  s_view.m[0][2] = rz;
    s_view.m[1][0] = (fy * rz) >> 12;
    s_view.m[1][1] = (fz * rx - fx * rz) >> 12;
    s_view.m[1][2] = (-fy * rx) >> 12;
    s_view.m[2][0] = fx;  s_view.m[2][1] = fy; s_view.m[2][2] = fz;
    view_translation(eye);
}

/* ------------------------------------------------------------------------- */

void r3d_set_ground_level(long y)
{
    s_groundY = y;
}

void r3d_set_fog(int near, int far, u_char r, u_char g, u_char b)
{
    s_fogConst = -1;
    if (near >= far) {
        s_fogOn = 0;
        return;
    }
    s_fogOn = 1;
    s_fogNear = near;
    s_fogFar = far;
    s_fogMul = (4096 << 8) / (far - near);
    s_fogR = r; s_fogG = g; s_fogB = b;
    SetFarColor(r, g, b);                   /* Zielfarbe fuer GTE-Depth-Cueing (DPCS) */
    gfx_set_clear_color(r, g, b);
}

void r3d_set_shade(int amount, u_char r, u_char g, u_char b)
{
    s_fogConst = -1;
    if (amount <= 0) {
        s_fogOn = 0;
        return;
    }
    s_fogOn = 1;
    s_fogConst = amount > 4096 ? 4096 : amount;
    s_fogNear = -1;                         /* jede Flaeche bekommt den festen Anteil */
    s_fogFar = 0x7fffffff;
    s_fogMul = 0;
    s_fogR = r; s_fogG = g; s_fogB = b;
    SetFarColor(r, g, b);
}

void r3d_set_draw_distance(int far)
{
    s_far = far;
    /* OT-Aufloesung so waehlen, dass die ganze Sichtweite hineinpasst */
    s_otShift = 0;
    while ((far >> s_otShift) >= GFX_OT_LEN - R3D_OT_FIRST) s_otShift++;
}

void r3d_set_lod(int dist)
{
    s_lod = dist;
}

void r3d_set_ot_shift(int shift)
{
    s_otShift = shift;
}

/* Bereich der OT fuer 3D (Standard R3D_OT_FIRST .. GFX_OT_LEN - 2) */
static int s_otFirst = R3D_OT_FIRST, s_otLast = GFX_OT_LEN - 2;

void r3d_set_ot_range(int first, int last)
{
    s_otFirst = first;
    s_otLast = last;
}

/* letzter OT-Eintrag bleibt fuer den Hintergrund (r3d_horizon) */
static int ot_index(int z)
{
    int i = s_otFirst + (z >> s_otShift);
    if (i < s_otFirst) return s_otFirst;
    return i < s_otLast ? i : s_otLast;
}

int r3d_ot_index(int depth)
{
    return ot_index(depth);
}

/* Nebelanteil 0..4096 fuer eine Tiefe */
static int fog_amount(int z)
{
    if (s_fogConst >= 0) return s_fogConst;
    if (z <= s_fogNear) return 0;
    if (z >= s_fogFar) return 4096;
    return ((z - s_fogNear) * s_fogMul) >> 8;
}

static void stat_add(int n, int tested)
{
    int f = gfx_frame_count();
    if (f != s_statFrame) {
        s_facesLast = s_faces;
        s_testedLast = s_tested;
        s_faces = s_tested = 0;
        s_statFrame = f;
    }
    s_faces += n;
    s_tested += tested;
}

int r3d_faces_drawn(void)
{
    return s_facesLast;
}

int r3d_faces_tested(void)
{
    return s_testedLast;
}

/* ------------------------------------------------------------------------- */

/* Vertices first..first+count-1 mit der aktuellen GTE-Matrix transformieren */
static void transform(const SVECTOR *v, int first, int count)
{
    int i = first, end = first + count;
    GTE_BARRIER();
    for (; i + 2 < end; i += 3) {
        gte_ldv3(&v[i], &v[i + 1], &v[i + 2]);
        gte_rtpt();
        gte_stsxy3(&s_sxy[i], &s_sxy[i + 1], &s_sxy[i + 2]);
        gte_stsz3(&s_sz[i], &s_sz[i + 1], &s_sz[i + 2]);
    }
    for (; i < end; i++) {
        gte_ldv0(&v[i]);
        gte_rtps();
        gte_stsxy(&s_sxy[i]);
        gte_stsz(&s_sz[i]);
    }
}

/* Liegt eine Kugel (Mittelpunkt im Kameraraum) im Sichtfeld? */
static int sphere_in_view(const long *c, int r)
{
    if (c[2] + r < s_near || c[2] - r > s_far) return 0;
    if (c[0] > ((c[2] + r) * (GFX_SCREEN_W - s_cx + 8)) / s_h + r) return 0;
    if (c[0] < -(((c[2] + r) * (s_cx + 8)) / s_h + r)) return 0;
    if (c[1] > ((c[2] + r) * (GFX_SCREEN_H - s_cy + 8)) / s_h + r) return 0;
    if (c[1] < -(((c[2] + r) * (s_cy + 8)) / s_h + r)) return 0;
    return 1;
}

/* Liegt die Kugel ganz im Bild (8 Pixel Rand) und ganz vor der Nahebene? Dann ragt keine
   Flaeche des Meshes ueber den Rand und keine ist fuer die GPU zu gross. Rechnung fuer die
   Ecke, die am weitesten aussen und am naechsten liegt: (|x| + r) * h / (z - r) im Bild.
   4 Einheiten dazu, weil mesh_init den Radius nur ungefaehr bestimmt. */
static int sphere_inside(const long *c, int r)
{
    long zmin;
    r += 4;
    zmin = c[2] - r;
    if (zmin < s_near || c[2] + r >= s_far) return 0;
    if (c[0] > (zmin * (GFX_SCREEN_W - s_cx - 8)) / s_h - r) return 0;
    if (c[0] < -((zmin * (s_cx - 8)) / s_h - r)) return 0;
    if (c[1] > (zmin * (GFX_SCREEN_H - s_cy - 8)) / s_h - r) return 0;
    if (c[1] < -((zmin * (s_cy - 8)) / s_h - r)) return 0;
    return 1;
}

int r3d_sphere_visible(const VECTOR *center, int radius)
{
    VECTOR v;
    long c[3];
    ApplyMatrixLV(&s_view, (VECTOR *)center, &v);
    c[0] = v.vx + s_view.t[0];
    c[1] = v.vy + s_view.t[1];
    c[2] = v.vz + s_view.t[2];
    return sphere_in_view(c, radius);
}

/* Farbe eines Ecks berechnen (Nebel, LOD) */
static void corner_color(const PsmFace *f, int k, int textured, int fog, u_long *out)
{
    CVECTOR *o = (CVECTOR *)out;
    if (textured) {
        *out = *(u_long *)&f->col[k];
        if (fog) {   /* Modulationsfarbe (128 = neutral) Richtung halbe Nebelfarbe ziehen */
            o->r += (((s_fogR >> 1) - o->r) * fog) >> 12;
            o->g += (((s_fogG >> 1) - o->g) * fog) >> 12;
            o->b += (((s_fogB >> 1) - o->b) * fog) >> 12;
        }
        return;
    }
    if (f->col[0].cd & PSM_TEXTURED) {          /* LOD: Licht * mittlere Texturfarbe */
        int r = (f->col[k].r * f->lod.r) >> 7;
        int g = (f->col[k].g * f->lod.g) >> 7;
        int b = (f->col[k].b * f->lod.b) >> 7;
        o->r = r > 255 ? 255 : r;
        o->g = g > 255 ? 255 : g;
        o->b = b > 255 ? 255 : b;
        o->cd = 0;
    } else {
        *out = *(u_long *)&f->col[k];
    }
    if (fog) {                                  /* GTE-Depth-Cueing: Farbe + fog * (Nebel - Farbe) */
        gte_lddp(fog);
        GTE_BARRIER();
        gte_ldrgb(out);
        gte_dpcs();
        gte_strgb(out);
    }
}

#define CV(c) ((CVECTOR *)&(c))
#define CRGB0(p, c) setRGB0(p, CV(c)->r, CV(c)->g, CV(c)->b)
#define CRGB1(p, c) setRGB1(p, CV(c)->r, CV(c)->g, CV(c)->b)
#define CRGB2(p, c) setRGB2(p, CV(c)->r, CV(c)->g, CV(c)->b)
#define CRGB3(p, c) setRGB3(p, CV(c)->r, CV(c)->g, CV(c)->b)

/* ---- Zuschneiden (r3d_set_clip) ------------------------------------------
 * Flaechen, die die Nahebene schneiden oder fuer die GPU zu gross waeren, werden in
 * Software im Kameraraum an der Nahebene und an den vier Bildraendern (mit etwas Rand)
 * zugeschnitten und als Faecher aus Dreiecken gezeichnet. So verschwindet eine Wand
 * nicht, wenn man direkt davor steht. Kostet Rechenzeit, betrifft aber nur wenige
 * Flaechen nahe der Kamera.
 */
#define CLIP_GUARD 32
#define CLIP_MAX   12

typedef struct { long x, y, z; int u, v, r, g, b; } ClipV;

void r3d_set_near(int z)
{
    s_near = z < 2 ? 2 : z;
}

void r3d_set_clip(int on)
{
    s_clip = on;
}

static long clip_dist(const ClipV *p, int plane)
{
    switch (plane) {
    case 0:  return p->z - s_near;
    case 1:  return (long)(GFX_SCREEN_W - s_cx + CLIP_GUARD) * p->z - (long)s_h * p->x;
    case 2:  return (long)(s_cx + CLIP_GUARD) * p->z + (long)s_h * p->x;
    case 3:  return (long)(GFX_SCREEN_H - s_cy + CLIP_GUARD) * p->z - (long)s_h * p->y;
    default: return (long)(s_cy + CLIP_GUARD) * p->z + (long)s_h * p->y;
    }
}

static void clip_lerp(const ClipV *a, const ClipV *b, long da, long db, ClipV *o)
{
    long t, den;
    while (da > 0x7ffff || da < -0x7ffff || db > 0x7ffff || db < -0x7ffff) {
        da >>= 1;
        db >>= 1;
    }
    den = da - db;
    t = den ? (da << 12) / den : 0;           /* 0..4096 */
    o->x = a->x + (((b->x - a->x) * t) >> 12);
    o->y = a->y + (((b->y - a->y) * t) >> 12);
    o->z = a->z + (((b->z - a->z) * t) >> 12);
    o->u = a->u + (((b->u - a->u) * t) >> 12);
    o->v = a->v + (((b->v - a->v) * t) >> 12);
    o->r = a->r + (((b->r - a->r) * t) >> 12);
    o->g = a->g + (((b->g - a->g) * t) >> 12);
    o->b = a->b + (((b->b - a->b) * t) >> 12);
}

/* Sutherland-Hodgman an einer Ebene; liefert die neue Eckenzahl */
static int clip_plane(const ClipV *in, int n, ClipV *out, int plane)
{
    const ClipV *a = &in[n - 1];
    long d0 = clip_dist(a, plane), d1;
    int i, m = 0;
    for (i = 0; i < n; i++) {
        const ClipV *b = &in[i];
        d1 = clip_dist(b, plane);
        if (d0 >= 0) {
            if (d1 >= 0) out[m++] = *b;
            else clip_lerp(a, b, d0, d1, &out[m++]);
        } else if (d1 >= 0) {
            clip_lerp(a, b, d0, d1, &out[m++]);
            out[m++] = *b;
        }
        if (m > CLIP_MAX - 2) break;
        a = b;
        d0 = d1;
    }
    return m;
}

static int clip_face(const PsmFace *f, int nc, int flags, int sort, int bias, u_long *ot)
{
    static ClipV bufA[CLIP_MAX], bufB[CLIP_MAX];
    static const u_char order[4] = { 0, 1, 3, 2 };      /* Viereck 0 1 / 2 3 -> Umriss */
    const GfxTexture *tex = s_curTex;
    const MATRIX *m = &s_cur;
    ClipV *in = bufA, *out = bufB, *sw;
    long sx[CLIP_MAX], sy[CLIP_MAX], area, s;
    int textured = (flags & PSM_TEXTURED) && tex;
    int smooth = (flags & PSM_GOURAUD) || s_fogOn;
    int n = 0, k, plane, idx, drawn = 0;
    u_long c0;

    for (k = 0; k < nc; k++) {
        int ci = nc == 4 ? order[k] : k;
        const SVECTOR *v = &s_curVerts[f->v[ci]];
        ClipV *o = &in[n++];
        u_long col;
        o->x = ((m->m[0][0] * v->vx + m->m[0][1] * v->vy + m->m[0][2] * v->vz) >> 12) + m->t[0];
        o->y = ((m->m[1][0] * v->vx + m->m[1][1] * v->vy + m->m[1][2] * v->vz) >> 12) + m->t[1];
        o->z = ((m->m[2][0] * v->vx + m->m[2][1] * v->vy + m->m[2][2] * v->vz) >> 12) + m->t[2];
        o->u = f->uv[ci][0];
        o->v = f->uv[ci][1];
        if (smooth) {
            corner_color(f, ci, textured, s_fogOn ? fog_amount(o->z > 0 ? o->z : 0) : 0, &col);
        } else {
            if (k == 0) corner_color(f, 0, textured, 0, &c0);
            col = c0;
        }
        o->r = CV(col)->r;
        o->g = CV(col)->g;
        o->b = CV(col)->b;
    }

    /* ganz ausserhalb einer Ebene? */
    for (plane = 0; plane < 5; plane++) {
        for (k = 0; k < n; k++)
            if (clip_dist(&in[k], plane) >= 0) break;
        if (k == n) return 0;
    }

    for (plane = 0; plane < 5 && n >= 3; plane++) {
        for (k = 0; k < n; k++)
            if (clip_dist(&in[k], plane) < 0) break;
        if (k == n) continue;                  /* ganz innerhalb dieser Ebene */
        n = clip_plane(in, n, out, plane);
        sw = in; in = out; out = sw;
    }
    if (n < 3) return 0;

    /* projizieren, Tiefe bestimmen */
    s = 0;
    for (k = 0; k < n; k++) {
        long z = in[k].z < s_near ? s_near : in[k].z;
        sx[k] = s_cx + (in[k].x * s_h) / z;
        sy[k] = s_cy + (in[k].y * s_h) / z;
        if (sort == R3D_SORT_FAR) { if (z > s) s = z; }
        else if (sort == R3D_SORT_NEAR) { if (k == 0 || z < s) s = z; }
        else s += z;
    }
    if (sort == R3D_SORT_AVG) s /= n;
    if (s >= s_far) return 0;

    /* Rueckseite? (Flaechensumme des Umrisses, wie NCLIP: positiv = vorne) */
    if (!(flags & PSM_DOUBLE)) {
        area = 0;
        for (k = 0; k < n; k++) {
            int j = k + 1 == n ? 0 : k + 1;
            area += sx[k] * sy[j] - sx[j] * sy[k];
        }
        if (area <= 0) return 0;
    }
    s += bias;
    idx = ot_index(s > 0 ? s : 0);

    /* Faecher aus Dreiecken */
    for (k = 1; k + 1 < n; k++) {
        const ClipV *a = &in[0], *b = &in[k], *c = &in[k + 1];
        void *prim;
        if (textured) {
            POLY_GT3 *p = (POLY_GT3 *)gfx_alloc(sizeof(POLY_GT3));
            if (!p) break;
            setPolyGT3(p);
            setXY3(p, sx[0], sy[0], sx[k], sy[k], sx[k + 1], sy[k + 1]);
            setRGB0(p, a->r, a->g, a->b);
            setRGB1(p, b->r, b->g, b->b);
            setRGB2(p, c->r, c->g, c->b);
            setUV3(p, tex->u + a->u, tex->v + a->v, tex->u + b->u, tex->v + b->v, tex->u + c->u, tex->v + c->v);
            p->tpage = tex->tpage;
            p->clut = tex->clut;
            prim = p;
        } else {
            POLY_G3 *p = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
            if (!p) break;
            setPolyG3(p);
            setXY3(p, sx[0], sy[0], sx[k], sy[k], sx[k + 1], sy[k + 1]);
            setRGB0(p, a->r, a->g, a->b);
            setRGB1(p, b->r, b->g, b->b);
            setRGB2(p, c->r, c->g, c->b);
            prim = p;
        }
        if (flags & PSM_SEMI) setSemiTrans(prim, 1);
        addPrim(ot + idx, prim);
        drawn++;
    }
    return drawn;
}

/* Platz fuer ein Primitive direkt im Puffer nehmen (pn/pe aus gfx_prim_free). Ist er voll,
   wie bei gfx_alloc: Primitive weglassen (gfx_alloc zaehlt den Ueberlauf), Schleife enden */
#define PRIM_TAKE(w, size)                                                    \
    if (pn + (size) > pe) { gfx_prim_commit(pn); gfx_alloc(size); break; }   \
    w = (u_long *)pn;                                                         \
    pn += (size)

#define BOX_ADD(p) {                    \
        int bx = SX(p), by = SY(p);     \
        if (bx < minx) minx = bx;       \
        if (bx > maxx) maxx = bx;       \
        if (by < miny) miny = by;       \
        if (by > maxy) maxy = by;       \
    }

/* Farbe einer Ecke im Nebel, wie corner_color: texturiert wird die Modulationsfarbe Richtung
   halbe Nebelfarbe gezogen, ohne Textur mischt die GTE (Depth-Cueing) Richtung Nebelfarbe */
static u_long fog_corner(u_long c, long z, int textured)
{
    int fog = fog_amount(z);
    if (!fog) return c & 0xffffff;
    if (textured) {
        int r = c & 0xff, g = (c >> 8) & 0xff, b = (c >> 16) & 0xff;
        r += (((s_fogR >> 1) - r) * fog) >> 12;
        g += (((s_fogG >> 1) - g) * fog) >> 12;
        b += (((s_fogB >> 1) - b) * fog) >> 12;
        return r | (g << 8) | ((u_long)b << 16);
    }
    gte_lddp(fog);
    GTE_BARRIER();
    gte_ldrgb(&c);
    gte_dpcs();
    gte_strgb(&c);
    return c & 0xffffff;
}

static int draw_faces(const Mesh *m)
{
    const PsmFace *f = m->faces;
    const GfxTexture *tex = m->tex;
    u_long *ot = gfx_ot();
    int i, k, drawn = 0, nfaces = m->nfaces;
    int sort = m->sort, bias = m->zbias;
    /* Was sich waehrend eines Meshes nicht aendert, einmal in lokale Variablen: in der
       Schleife kommt es dann aus Registern statt aus dem Hauptspeicher (die PS1 hat keinen
       Daten-Cache, jeder Speicherzugriff kostet einige Takte) */
    const long *sxy = s_sxy, *sz = s_sz;
    long nearZ = s_near, farZ = s_far;
    int inside = s_inside, fogOn = s_fogOn, lod = s_lod;
    long fogNear = s_fogNear;
    int otFirst = s_otFirst, otLast = s_otLast, otShift = s_otShift;
    char *pe, *pn = gfx_prim_free(&pe);

    for (i = 0; i < nfaces; i++, f++) {
        int flags = f->col[0].cd;
        int quad = flags & PSM_QUAD, nc = quad ? 4 : 3;
        long xy0, xy1, xy2, xy3 = 0, z0, z1, z2, z3 = 0;   /* Ecken: einzeln, damit in Registern */
        long xy[4], z[4];                                    /* nur fuer den langsamen Weg */
        u_long c[4];
        int fog[4];
        int minx, maxx, miny, maxy, otz, idx, textured, smooth, anyFog, fogged;
        void *prim;

        z0 = sz[f->v[0]];
        z1 = sz[f->v[1]];
        z2 = sz[f->v[2]];
        if (quad) z3 = sz[f->v[3]];
        if (z0 < nearZ || z1 < nearZ || z2 < nearZ || (quad && z3 < nearZ)) {
            /* Ecke hinter der Kamera / zu nah: zuschneiden, wenn die Flaeche die Nahebene
               schneidet (eine Ecke davor) */
            if (s_clip && s_curVerts &&
                (z0 >= nearZ || z1 >= nearZ || z2 >= nearZ || (quad && z3 >= nearZ))) {
                gfx_prim_commit(pn);
                drawn += clip_face(f, nc, flags, sort, bias, ot);
                pn = gfx_prim_free(&pe);
            }
            continue;
        }
        xy0 = sxy[f->v[0]];
        xy1 = sxy[f->v[1]];
        xy2 = sxy[f->v[2]];
        if (quad) xy3 = sxy[f->v[3]];

        /* Rueckseite? (Vorderseiten haben positives NCLIP) */
        if (!(flags & PSM_DOUBLE)) {
            int x0 = SX(xy0), y0 = SY(xy0);
            if ((SX(xy1) - x0) * (SY(xy2) - y0) - (SY(xy1) - y0) * (SX(xy2) - x0) <= 0) continue;
        }

        /* ausserhalb des Bildes oder fuer die GPU zu gross? Liegt das ganze Mesh sicher im
           Bild (inside), kann das bei keiner Flaeche passieren: die Pruefung entfaellt */
        if (!inside) {
            minx = maxx = SX(xy0);
            miny = maxy = SY(xy0);
            BOX_ADD(xy1);
            BOX_ADD(xy2);
            if (quad) BOX_ADD(xy3);
            if (maxx < 0 || minx >= GFX_SCREEN_W || maxy < 0 || miny >= GFX_SCREEN_H) continue;
            if (minx <= -1024 || maxx >= 1023 || miny <= -1024 || maxy >= 1023 ||
                maxx - minx > 1023 || maxy - miny > 511) {   /* fuer die GPU zu gross */
                if (s_clip && s_curVerts) {
                    gfx_prim_commit(pn);
                    drawn += clip_face(f, nc, flags, sort, bias, ot);
                    pn = gfx_prim_free(&pe);
                }
                continue;
            }
        }

        otz = quad ? (z0 + z1 + z2 + z3) >> 2 : ((z0 + z1 + z2) * 0x555) >> 12;
        if (otz >= farZ) continue;
        {
            long s = otz;
            if (sort == R3D_SORT_FAR) {          /* hinterster Eckpunkt */
                s = z0;
                if (z1 > s) s = z1;
                if (z2 > s) s = z2;
                if (quad && z3 > s) s = z3;
            } else if (sort != R3D_SORT_AVG) {   /* vorderster Eckpunkt */
                s = z0;
                if (z1 < s) s = z1;
                if (z2 < s) s = z2;
                if (quad && z3 < s) s = z3;
            }
            s += bias;
            idx = otFirst + ((s > 0 ? s : 0) >> otShift);   /* wie ot_index */
            if (idx < otFirst) idx = otFirst;
            if (idx > otLast) idx = otLast;
        }

        textured = (flags & PSM_TEXTURED) && tex && (lod == 0 || otz < lod);
        /* Nebel nur, wenn eine Ecke hinter dem Nebelbeginn liegt: Flaechen davor nehmen
           die schnellen Wege wie ohne Nebel */
        fogged = fogOn && (z0 > fogNear || z1 > fogNear || z2 > fogNear || (quad && z3 > fogNear));

        /* schneller Weg ohne Textur und Nebel (Figuren mit gebackenem Licht) */
        if (!(flags & PSM_TEXTURED) && !fogged) {
            const u_long *col = (const u_long *)f->col;
            u_long code = (flags & PSM_SEMI) ? 0x02000000 : 0;
            u_long *w;
            if (flags & PSM_GOURAUD) {
                if (quad) {
                    PRIM_TAKE(w, sizeof(POLY_G4));
                    setPolyG4((POLY_G4 *)w);
                    w[1] = (col[0] & 0xffffff) | 0x38000000 | code;
                    w[2] = xy0;
                    w[3] = col[1] & 0xffffff;
                    w[4] = xy1;
                    w[5] = col[2] & 0xffffff;
                    w[6] = xy2;
                    w[7] = col[3] & 0xffffff;
                    w[8] = xy3;
                } else {
                    PRIM_TAKE(w, sizeof(POLY_G3));
                    setPolyG3((POLY_G3 *)w);
                    w[1] = (col[0] & 0xffffff) | 0x30000000 | code;
                    w[2] = xy0;
                    w[3] = col[1] & 0xffffff;
                    w[4] = xy1;
                    w[5] = col[2] & 0xffffff;
                    w[6] = xy2;
                }
            } else if (quad) {
                PRIM_TAKE(w, sizeof(POLY_F4));
                setPolyF4((POLY_F4 *)w);
                w[1] = (col[0] & 0xffffff) | 0x28000000 | code;
                w[2] = xy0;
                w[3] = xy1;
                w[4] = xy2;
                w[5] = xy3;
            } else {
                PRIM_TAKE(w, sizeof(POLY_F3));
                setPolyF3((POLY_F3 *)w);
                w[1] = (col[0] & 0xffffff) | 0x20000000 | code;
                w[2] = xy0;
                w[3] = xy1;
                w[4] = xy2;
            }
            addPrim(ot + idx, w);
            drawn++;
            continue;
        }

        /* schneller Weg: texturiert, Gouraud, ohne Nebel - Primitive wortweise schreiben
           (der haeufigste Fall bei Levels; spart viele Byte-Zugriffe auf den Hauptspeicher) */
        if (textured && (flags & PSM_GOURAUD) && !fogged) {
            const u_long *col = (const u_long *)f->col;
            u_long code = (flags & PSM_SEMI) ? 0x02000000 : 0;
            u_long uvoff = tex->u | (tex->v << 8);
            u_long *w;
            if (quad) {
                PRIM_TAKE(w, sizeof(POLY_GT4));
                setPolyGT4((POLY_GT4 *)w);
                w[1] = (col[0] & 0xffffff) | 0x3c000000 | code;
                w[2] = xy0;
                w[3] = (*(const u_short *)f->uv[0] + uvoff) | ((u_long)tex->clut << 16);
                w[4] = col[1] & 0xffffff;
                w[5] = xy1;
                w[6] = (*(const u_short *)f->uv[1] + uvoff) | ((u_long)tex->tpage << 16);
                w[7] = col[2] & 0xffffff;
                w[8] = xy2;
                w[9] = *(const u_short *)f->uv[2] + uvoff;
                w[10] = col[3] & 0xffffff;
                w[11] = xy3;
                w[12] = *(const u_short *)f->uv[3] + uvoff;
            } else {
                PRIM_TAKE(w, sizeof(POLY_GT3));
                setPolyGT3((POLY_GT3 *)w);
                w[1] = (col[0] & 0xffffff) | 0x34000000 | code;
                w[2] = xy0;
                w[3] = (*(const u_short *)f->uv[0] + uvoff) | ((u_long)tex->clut << 16);
                w[4] = col[1] & 0xffffff;
                w[5] = xy1;
                w[6] = (*(const u_short *)f->uv[1] + uvoff) | ((u_long)tex->tpage << 16);
                w[7] = col[2] & 0xffffff;
                w[8] = xy2;
                w[9] = *(const u_short *)f->uv[2] + uvoff;
            }
            addPrim(ot + idx, w);
            drawn++;
            continue;
        }

        /* im Nebel: texturiert mit Gouraud oder ohne Textur (nicht LOD) - Eckfarben wie im
           langsamen Weg mischen, Primitive aber wortweise schreiben */
        if ((textured && (flags & PSM_GOURAUD)) || !(flags & PSM_TEXTURED)) {
            const u_long *col = (const u_long *)f->col;
            u_long code = (flags & PSM_SEMI) ? 0x02000000 : 0;
            u_long c0, c1, c2, c3 = 0, *w;
            c0 = fog_corner(col[0], z0, textured);
            c1 = fog_corner(col[1], z1, textured);
            c2 = fog_corner(col[2], z2, textured);
            if (quad) c3 = fog_corner(col[3], z3, textured);
            if (textured) {
                u_long uvoff = tex->u | (tex->v << 8);
                if (quad) {
                    PRIM_TAKE(w, sizeof(POLY_GT4));
                    setPolyGT4((POLY_GT4 *)w);
                    w[1] = c0 | 0x3c000000 | code;
                    w[2] = xy0;
                    w[3] = (*(const u_short *)f->uv[0] + uvoff) | ((u_long)tex->clut << 16);
                    w[4] = c1;
                    w[5] = xy1;
                    w[6] = (*(const u_short *)f->uv[1] + uvoff) | ((u_long)tex->tpage << 16);
                    w[7] = c2;
                    w[8] = xy2;
                    w[9] = *(const u_short *)f->uv[2] + uvoff;
                    w[10] = c3;
                    w[11] = xy3;
                    w[12] = *(const u_short *)f->uv[3] + uvoff;
                } else {
                    PRIM_TAKE(w, sizeof(POLY_GT3));
                    setPolyGT3((POLY_GT3 *)w);
                    w[1] = c0 | 0x34000000 | code;
                    w[2] = xy0;
                    w[3] = (*(const u_short *)f->uv[0] + uvoff) | ((u_long)tex->clut << 16);
                    w[4] = c1;
                    w[5] = xy1;
                    w[6] = (*(const u_short *)f->uv[1] + uvoff) | ((u_long)tex->tpage << 16);
                    w[7] = c2;
                    w[8] = xy2;
                    w[9] = *(const u_short *)f->uv[2] + uvoff;
                }
            } else if (!(flags & PSM_GOURAUD) && c0 == (col[0] & 0xffffff) && c1 == (col[1] & 0xffffff) &&
                       c2 == (col[2] & 0xffffff) && (!quad || c3 == (col[3] & 0xffffff))) {
                /* flach und doch kein Nebel abbekommen (sehr knapp hinter dem Nebelbeginn) */
                if (quad) {
                    PRIM_TAKE(w, sizeof(POLY_F4));
                    setPolyF4((POLY_F4 *)w);
                    w[1] = c0 | 0x28000000 | code;
                    w[2] = xy0;
                    w[3] = xy1;
                    w[4] = xy2;
                    w[5] = xy3;
                } else {
                    PRIM_TAKE(w, sizeof(POLY_F3));
                    setPolyF3((POLY_F3 *)w);
                    w[1] = c0 | 0x20000000 | code;
                    w[2] = xy0;
                    w[3] = xy1;
                    w[4] = xy2;
                }
            } else if (quad) {
                PRIM_TAKE(w, sizeof(POLY_G4));
                setPolyG4((POLY_G4 *)w);
                w[1] = c0 | 0x38000000 | code;
                w[2] = xy0;
                w[3] = c1;
                w[4] = xy1;
                w[5] = c2;
                w[6] = xy2;
                w[7] = c3;
                w[8] = xy3;
            } else {
                PRIM_TAKE(w, sizeof(POLY_G3));
                setPolyG3((POLY_G3 *)w);
                w[1] = c0 | 0x30000000 | code;
                w[2] = xy0;
                w[3] = c1;
                w[4] = xy1;
                w[5] = c2;
                w[6] = xy2;
            }
            addPrim(ot + idx, w);
            drawn++;
            continue;
        }

        /* langsamer Weg (LOD, flach texturiert): Felder und gfx_alloc */
        gfx_prim_commit(pn);
        xy[0] = xy0; xy[1] = xy1; xy[2] = xy2; xy[3] = xy3;
        z[0] = z0; z[1] = z1; z[2] = z2; z[3] = z3;
        anyFog = 0;
        for (k = 0; k < nc; k++) {
            fog[k] = s_fogOn ? fog_amount(z[k]) : 0;
            anyFog |= fog[k];
            corner_color(f, k, textured, fog[k], &c[k]);
        }
        smooth = (flags & PSM_GOURAUD) || anyFog;

        if (textured) {
            int u0 = tex->u, v0 = tex->v;
            if (nc == 4 && smooth) {
                POLY_GT4 *p = (POLY_GT4 *)gfx_alloc(sizeof(POLY_GT4));
                if (!p) break;
                setPolyGT4(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]); SETXY(p->x3, xy[3]);
                CRGB0(p, c[0]); CRGB1(p, c[1]); CRGB2(p, c[2]); CRGB3(p, c[3]);
                setUV4(p, u0 + f->uv[0][0], v0 + f->uv[0][1], u0 + f->uv[1][0], v0 + f->uv[1][1],
                          u0 + f->uv[2][0], v0 + f->uv[2][1], u0 + f->uv[3][0], v0 + f->uv[3][1]);
                p->tpage = tex->tpage; p->clut = tex->clut;
                prim = p;
            } else if (nc == 4) {
                POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
                if (!p) break;
                setPolyFT4(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]); SETXY(p->x3, xy[3]);
                CRGB0(p, c[0]);
                setUV4(p, u0 + f->uv[0][0], v0 + f->uv[0][1], u0 + f->uv[1][0], v0 + f->uv[1][1],
                          u0 + f->uv[2][0], v0 + f->uv[2][1], u0 + f->uv[3][0], v0 + f->uv[3][1]);
                p->tpage = tex->tpage; p->clut = tex->clut;
                prim = p;
            } else if (smooth) {
                POLY_GT3 *p = (POLY_GT3 *)gfx_alloc(sizeof(POLY_GT3));
                if (!p) break;
                setPolyGT3(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]);
                CRGB0(p, c[0]); CRGB1(p, c[1]); CRGB2(p, c[2]);
                setUV3(p, u0 + f->uv[0][0], v0 + f->uv[0][1], u0 + f->uv[1][0], v0 + f->uv[1][1],
                          u0 + f->uv[2][0], v0 + f->uv[2][1]);
                p->tpage = tex->tpage; p->clut = tex->clut;
                prim = p;
            } else {
                POLY_FT3 *p = (POLY_FT3 *)gfx_alloc(sizeof(POLY_FT3));
                if (!p) break;
                setPolyFT3(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]);
                CRGB0(p, c[0]);
                setUV3(p, u0 + f->uv[0][0], v0 + f->uv[0][1], u0 + f->uv[1][0], v0 + f->uv[1][1],
                          u0 + f->uv[2][0], v0 + f->uv[2][1]);
                p->tpage = tex->tpage; p->clut = tex->clut;
                prim = p;
            }
        } else if (nc == 4) {
            if (smooth) {
                POLY_G4 *p = (POLY_G4 *)gfx_alloc(sizeof(POLY_G4));
                if (!p) break;
                setPolyG4(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]); SETXY(p->x3, xy[3]);
                CRGB0(p, c[0]); CRGB1(p, c[1]); CRGB2(p, c[2]); CRGB3(p, c[3]);
                prim = p;
            } else {
                POLY_F4 *p = (POLY_F4 *)gfx_alloc(sizeof(POLY_F4));
                if (!p) break;
                setPolyF4(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]); SETXY(p->x3, xy[3]);
                CRGB0(p, c[0]);
                prim = p;
            }
        } else {
            if (smooth) {
                POLY_G3 *p = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
                if (!p) break;
                setPolyG3(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]);
                CRGB0(p, c[0]); CRGB1(p, c[1]); CRGB2(p, c[2]);
                prim = p;
            } else {
                POLY_F3 *p = (POLY_F3 *)gfx_alloc(sizeof(POLY_F3));
                if (!p) break;
                setPolyF3(p);
                SETXY(p->x0, xy[0]); SETXY(p->x1, xy[1]); SETXY(p->x2, xy[2]);
                CRGB0(p, c[0]);
                prim = p;
            }
        }
        if (flags & PSM_SEMI) setSemiTrans(prim, 1);
        addPrim(ot + idx, prim);
        drawn++;
        pn = gfx_prim_free(&pe);
    }
    gfx_prim_commit(pn);
    stat_add(drawn, m->nfaces);
    return drawn;
}

/* ------------------------------------------------------------------------- */

int r3d_draw_mesh_verts(const Mesh *m, const SVECTOR *verts, const MATRIX *world)
{
    MATRIX c;
    if (!m || m->nverts > R3D_MAX_VERTS) return 0;
    CompMatrixLV(&s_view, (MATRIX *)world, &c);
    if (!sphere_in_view(c.t, m->radius)) return 0;
    s_inside = sphere_inside(c.t, m->radius);
    SetRotMatrix(&c);
    SetTransMatrix(&c);
    transform(verts, 0, m->nverts);
    if (s_clip) {
        int n;
        s_cur = c;
        s_curVerts = verts;
        s_curTex = m->tex;
        n = draw_faces(m);
        s_curVerts = 0;
        return n;
    }
    return draw_faces(m);
}

int r3d_draw_mesh_matrix(const Mesh *m, int frame, const MATRIX *world)
{
    if (!m) return 0;
    if (frame < 0 || frame >= m->nframes) frame = 0;
    return r3d_draw_mesh_verts(m, m->verts + frame * m->nverts, world);
}

int r3d_draw_mesh(const Mesh *m, const VECTOR *pos, const SVECTOR *rot)
{
    MATRIX w;
    r3d_object_matrix(&w, pos, rot);
    return r3d_draw_mesh_matrix(m, 0, &w);
}

int r3d_draw_mesh_frame(const Mesh *m, int frame, const VECTOR *pos, const SVECTOR *rot)
{
    MATRIX w;
    if (!m) return 0;
    r3d_object_matrix(&w, pos, rot);
    return r3d_draw_mesh_matrix(m, frame % m->nframes, &w);
}

int r3d_draw_mesh_anim(const Mesh *m, int a, int b, int t, const VECTOR *pos, const SVECTOR *rot)
{
    MATRIX w;
    const SVECTOR *va, *vb;
    int i;
    if (!m || m->nverts > R3D_MAX_VERTS) return 0;
    va = m->verts + (a % m->nframes) * m->nverts;
    vb = m->verts + (b % m->nframes) * m->nverts;
    for (i = 0; i < m->nverts; i++) {
        s_tmp[i].vx = va[i].vx + (((vb[i].vx - va[i].vx) * t) >> 12);
        s_tmp[i].vy = va[i].vy + (((vb[i].vy - va[i].vy) * t) >> 12);
        s_tmp[i].vz = va[i].vz + (((vb[i].vz - va[i].vz) * t) >> 12);
    }
    r3d_object_matrix(&w, pos, rot);
    return r3d_draw_mesh_verts(m, s_tmp, &w);
}

int r3d_draw_mesh_bones(const Mesh *m, const MATRIX *bones, const MATRIX *world)
{
    MATRIX vw, c;
    int b;
    if (!m || !m->bones || m->nverts > R3D_MAX_VERTS) return 0;
    CompMatrixLV(&s_view, (MATRIX *)world, &vw);
    if (!sphere_in_view(vw.t, m->radius + (m->radius >> 1))) return 0;   /* Pose kann groesser sein */
    s_inside = 0;                                                       /* darum immer je Flaeche pruefen */
    for (b = 0; b < m->nbones; b++) {
        CompMatrixLV(&vw, (MATRIX *)&bones[b], &c);
        SetRotMatrix(&c);
        SetTransMatrix(&c);
        transform(m->verts, m->bones[b].first, m->bones[b].count);
    }
    return draw_faces(m);
}

/* ------------------------------------------------------------------------- */

const Mesh *r3d_lod_select(MeshLod *l, int depth)
{
    int lv = l->level;
    if (l->count <= 0) return 0;
    if (lv >= l->count) lv = l->count - 1;
    if (lv < 0) lv = 0;
    /* 1/16 Hysterese: an der Grenze wird nicht jeden Frame umgeschaltet */
    while (lv < l->count - 1 && depth > l->dist[lv] + (l->dist[lv] >> 4)) lv++;
    while (lv > 0 && depth < l->dist[lv - 1] - (l->dist[lv - 1] >> 4)) lv--;
    l->level = lv;
    return l->mesh[lv];
}

int r3d_draw_lod(MeshLod *l, const VECTOR *pos, const SVECTOR *rot)
{
    const Mesh *m = r3d_lod_select(l, r3d_view_depth(pos));
    return m ? r3d_draw_mesh(m, pos, rot) : 0;
}

/* ------------------------------------------------------------------------- */

static void to_view(const VECTOR *w, VECTOR *v)
{
    ApplyMatrixLV(&s_view, (VECTOR *)w, v);
    v->vx += s_view.t[0];
    v->vy += s_view.t[1];
    v->vz += s_view.t[2];
}

int r3d_view_depth(const VECTOR *world)
{
    VECTOR v;
    to_view(world, &v);
    return v.vz;
}

int r3d_project(const VECTOR *world, int *sx, int *sy)
{
    VECTOR v;
    to_view(world, &v);
    if (v.vz <= 0) return v.vz;
    *sx = s_cx + (v.vx * s_h) / v.vz;
    *sy = s_cy + (v.vy * s_h) / v.vz;
    return v.vz;
}

void r3d_billboard(const GfxTexture *t, const VECTOR *pos, int size, u_char r, u_char g, u_char b)
{
    int sx, sy, w, hh, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < s_near || z >= s_far) return;
    w = (size * s_h) / z;
    hh = (w * t->h) / t->w;
    if (w < 1 || w > 1000 || hh > 500) return;
    if (sx + w / 2 < 0 || sx - w / 2 >= GFX_SCREEN_W || sy + hh / 2 < 0 || sy - hh / 2 >= GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    setXYWH(p, sx - w / 2, sy - hh / 2, w, hh);
    setUVWH(p, t->u, t->v, t->w - 1, t->h - 1);
    p->tpage = t->tpage;
    p->clut = t->clut;
    if (s_fogOn) {
        int f = fog_amount(z);
        r += (((s_fogR >> 1) - r) * f) >> 12;
        g += (((s_fogG >> 1) - g) * f) >> 12;
        b += (((s_fogB >> 1) - b) * f) >> 12;
    }
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + ot_index(z), p);
    stat_add(1, 1);
}

void r3d_shadow(const VECTOR *pos, int radius, int darkness)
{
    static const short ring[8][2] = {
        {4096, 0}, {2896, 2896}, {0, 4096}, {-2896, 2896},
        {-4096, 0}, {-2896, -2896}, {0, -4096}, {2896, -2896}
    };
    MATRIX w, c;
    SVECTOR v;
    long sxy[9], sz[9];
    u_long *ot;
    DR_TPAGE *tp;
    int i, idx;

    w.m[0][0] = 4096; w.m[0][1] = 0;    w.m[0][2] = 0;
    w.m[1][0] = 0;    w.m[1][1] = 4096; w.m[1][2] = 0;
    w.m[2][0] = 0;    w.m[2][1] = 0;    w.m[2][2] = 4096;
    w.t[0] = pos->vx; w.t[1] = pos->vy; w.t[2] = pos->vz;
    CompMatrixLV(&s_view, &w, &c);
    if (!sphere_in_view(c.t, radius)) return;
    SetRotMatrix(&c);
    SetTransMatrix(&c);
    v.vx = v.vy = v.vz = 0;
    GTE_BARRIER();
    gte_ldv0(&v);
    gte_rtps();
    gte_stsxy(&sxy[8]);
    gte_stsz(&sz[8]);
    for (i = 0; i < 8; i++) {
        v.vx = (ring[i][0] * radius) >> 12;
        v.vz = (ring[i][1] * radius) >> 12;
        GTE_BARRIER();
        gte_ldv0(&v);
        gte_rtps();
        gte_stsxy(&sxy[i]);
        gte_stsz(&sz[i]);
        if (sz[i] < s_near) return;
    }
    if (sz[8] < s_near || sz[8] >= s_far) return;
    idx = ot_index(sz[8]) - 2;                  /* knapp vor dem Boden einsortieren */
    if (idx < R3D_OT_FIRST) idx = R3D_OT_FIRST;
    ot = gfx_ot() + idx;
    /* nach den Dreiecken wieder Mischmodus 0 (50/50): sonst dunkeln alle spaeter gezeichneten
       halbtransparenten Flaechen ohne Textur ebenfalls ab */
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, 0, 0, 0));
    addPrim(ot, tp);
    for (i = 0; i < 8; i++) {
        POLY_F3 *p = (POLY_F3 *)gfx_alloc(sizeof(POLY_F3));
        if (!p) return;
        setPolyF3(p);
        setSemiTrans(p, 1);
        SETXY(p->x0, sxy[8]);
        SETXY(p->x1, sxy[i]);
        SETXY(p->x2, sxy[(i + 1) & 7]);
        setRGB0(p, darkness, darkness, darkness);
        addPrim(ot, p);
    }
    /* Mischmodus 2 = Hintergrund minus Farbe (abdunkeln); wird vor den Dreiecken ausgefuehrt */
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, 2, 0, 0));
    addPrim(ot, tp);
}

void r3d_line(const VECTOR *a, const VECTOR *b, u_char r, u_char g, u_char bl)
{
    int x0, y0, x1, y1, z0, z1;
    LINE_F2 *l;
    z0 = r3d_project(a, &x0, &y0);
    z1 = r3d_project(b, &x1, &y1);
    if (z0 < s_near || z1 < s_near) return;
    if (x0 < -1000 || x0 > 1000 || x1 < -1000 || x1 > 1000 || y0 < -1000 || y0 > 1000 || y1 < -1000 || y1 > 1000) return;
    l = (LINE_F2 *)gfx_alloc(sizeof(LINE_F2));
    if (!l) return;
    setLineF2(l);
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r, g, bl);
    addPrim(gfx_ot() + ot_index((z0 + z1) >> 1), l);
}

/* ------------------------------------------------------------------------- */

typedef struct { int x, y, d; } HPoint;
#define HPOLY_MAX 10

/* konvexes Polygon an der Linie d == thr teilen: a = Teil mit d >= thr, b = Teil mit d <= thr */
static void horizon_split(const HPoint *in, int n, int thr, HPoint *a, int *na, HPoint *b, int *nb)
{
    int i;
    *na = *nb = 0;
    for (i = 0; i < n; i++) {
        const HPoint *p = &in[i], *q = &in[i + 1 < n ? i + 1 : 0];
        if (p->d >= thr && *na < HPOLY_MAX) a[(*na)++] = *p;
        if (p->d <= thr && *nb < HPOLY_MAX) b[(*nb)++] = *p;
        if ((p->d > thr && q->d < thr) || (p->d < thr && q->d > thr)) {
            HPoint r;
            int num = p->d - thr, den = p->d - q->d;
            r.x = p->x + ((q->x - p->x) * num) / den;
            r.y = p->y + ((q->y - p->y) * num) / den;
            r.d = thr;
            if (*na < HPOLY_MAX) a[(*na)++] = r;
            if (*nb < HPOLY_MAX) b[(*nb)++] = r;
        }
    }
}

/* Farbverlauf: Abstand off..off+span zur Horizontlinie -> Farbe h..far */
static void horizon_poly(const HPoint *p, int n, int sign, int off, int span, const CVECTOR *h, const CVECTOR *far)
{
    u_long *ot = gfx_ot() + GFX_OT_LEN - 1;
    int i, k;
    CVECTOR col[HPOLY_MAX];
    for (i = 0; i < n; i++) {
        int t = ((p[i].d * sign - off) * 4096) / span;
        if (t < 0) t = 0;
        if (t > 4096) t = 4096;
        col[i].r = h->r + (((far->r - h->r) * t) >> 12);
        col[i].g = h->g + (((far->g - h->g) * t) >> 12);
        col[i].b = h->b + (((far->b - h->b) * t) >> 12);
    }
    for (k = 1; k + 1 < n; k++) {
        POLY_G3 *g = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
        if (!g) return;
        setPolyG3(g);
        setXY3(g, p[0].x, p[0].y, p[k].x, p[k].y, p[k + 1].x, p[k + 1].y);
        setRGB0(g, col[0].r, col[0].g, col[0].b);
        setRGB1(g, col[k].r, col[k].g, col[k].b);
        setRGB2(g, col[k + 1].r, col[k + 1].g, col[k + 1].b);
        addPrim(ot, g);
    }
}

/* Bildschirmpunkt einer Weltrichtung (nur Drehung). 0 = hinter der Kamera. */
static int dir_to_screen(long dx, long dy, long dz, long *sx, long *sy)
{
    long vx = (s_view.m[0][0] * dx + s_view.m[0][1] * dy + s_view.m[0][2] * dz) >> 12;
    long vy = (s_view.m[1][0] * dx + s_view.m[1][1] * dy + s_view.m[1][2] * dz) >> 12;
    long vz = (s_view.m[2][0] * dx + s_view.m[2][1] * dy + s_view.m[2][2] * dz) >> 12;
    if (vz < 16) return 0;
    *sx = s_cx + (vx * s_h) / vz;
    *sy = s_cy + (vy * s_h) / vz;
    return 1;
}

void r3d_horizon(u_char skyR, u_char skyG, u_char skyB, u_char groundR, u_char groundG, u_char groundB)
{
    static const short rx[4] = {0, GFX_SCREEN_W, GFX_SCREEN_W, 0};
    static const short ry[4] = {0, 0, GFX_SCREEN_H, GFX_SCREEN_H};
    CVECTOR sky, ground, hz;
    HPoint up[8], down[8];
    long fx = s_view.m[2][0], fz = s_view.m[2][2], len, x1, y1, x2, y2, x3, y3, lx, ly;
    int i, nu = 0, nd = 0, side[4], spanUp = 1, spanDown = 1;

    sky.r = skyR; sky.g = skyG; sky.b = skyB;
    ground.r = groundR; ground.g = groundG; ground.b = groundB;
    if (s_fogOn) { hz.r = s_fogR; hz.g = s_fogG; hz.b = s_fogB; }
    else { hz.r = (skyR + groundR) >> 1; hz.g = (skyG + groundG) >> 1; hz.b = (skyB + groundB) >> 1; }

    /* waagerechte Blickrichtung und zwei Punkte auf dem Horizont */
    len = SquareRoot0(fx * fx + fz * fz);
    if (len < 64) {                                   /* senkrecht nach oben/unten */
        HPoint all[4];
        for (i = 0; i < 4; i++) { all[i].x = rx[i]; all[i].y = ry[i]; all[i].d = 0; }
        horizon_poly(all, 4, 1, 0, 1, s_view.m[2][1] > 0 ? &ground : &sky, s_view.m[2][1] > 0 ? &ground : &sky);
        return;
    }
    fx = (fx << 12) / len;
    fz = (fz << 12) / len;
    if (!dir_to_screen(fx + (fz >> 1), 0, fz - (fx >> 1), &x1, &y1)) return;
    if (!dir_to_screen(fx - (fz >> 1), 0, fz + (fx >> 1), &x2, &y2)) return;
    if (!dir_to_screen(fx, -2048, fz, &x3, &y3)) { x3 = x1; y3 = y1 - 1000; }   /* Richtung Himmel */
    lx = x2 - x1;
    ly = y2 - y1;
    while (lx > 1024 || lx < -1024 || ly > 1024 || ly < -1024) { lx >>= 1; ly >>= 1; }
    len = SquareRoot0(lx * lx + ly * ly);
    if (len == 0) return;
    /* Abstand (vorzeichenbehaftet, in Pixeln) der Ecken zur Horizontlinie; > 0 = Himmelseite */
    {
        long s3 = lx * (y3 - y1) - ly * (x3 - x1);
        int flip = s3 < 0 ? -1 : 1;
        for (i = 0; i < 4; i++) side[i] = flip * (lx * (ry[i] - y1) - ly * (rx[i] - x1)) / len;
    }
    /* Bildschirmrechteck an der Linie teilen */
    for (i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        HPoint p;
        p.x = rx[i]; p.y = ry[i]; p.d = side[i];
        if (side[i] >= 0) up[nu++] = p;
        if (side[i] <= 0) down[nd++] = p;
        if ((side[i] > 0 && side[j] < 0) || (side[i] < 0 && side[j] > 0)) {
            HPoint q;
            q.x = rx[i] + ((rx[j] - rx[i]) * side[i]) / (side[i] - side[j]);
            q.y = ry[i] + ((ry[j] - ry[i]) * side[i]) / (side[i] - side[j]);
            q.d = 0;
            up[nu++] = q;
            down[nd++] = q;
        }
    }
    for (i = 0; i < nu; i++) if (up[i].d > spanUp) spanUp = up[i].d;
    for (i = 0; i < nd; i++) if (-down[i].d > spanDown) spanDown = -down[i].d;
    if (spanUp < 160) spanUp = 160;                   /* Verlauf nicht zu hart */
    if (spanDown < 120) spanDown = 120;
    if (nu >= 3) horizon_poly(up, nu, 1, 0, spanUp, &hz, &sky);
    if (nd < 3) return;
    if (s_fogOn && s_fogConst < 0 && s_groundY > s_eyeY) {
        /* Boden y = s_groundY im Abstand d erscheint s_h * Hoehe / d Pixel unter dem Horizont:
           bis zur Nebel-Ferne reiner Dunst, bis zur Nebel-Naehe Verlauf, danach Bodenfarbe */
        HPoint a[HPOLY_MAX], b[HPOLY_MAX], c[HPOLY_MAX], e[HPOLY_MAX];
        long hgt = s_groundY - s_eyeY;
        int na, nb, nc, ne;
        long pFar, pNear;
        if (hgt > 100000) hgt = 100000;
        pFar = (s_h * hgt) / s_fogFar;
        pNear = (s_h * hgt) / (s_fogNear > 0 ? s_fogNear : 1);
        if (pFar > 2000) pFar = 2000;
        if (pNear > 2000) pNear = 2000;
        if (pNear < pFar + 2) pNear = pFar + 2;
        horizon_split(down, nd, -pFar, a, &na, b, &nb);         /* a: Dunststreifen */
        if (na >= 3) horizon_poly(a, na, -1, 0, 1, &hz, &hz);
        if (nb < 3) return;
        horizon_split(b, nb, -pNear, c, &nc, e, &ne);           /* c: Verlauf, e: Boden */
        if (nc >= 3) horizon_poly(c, nc, -1, pFar, pNear - pFar, &hz, &ground);
        if (ne >= 3) horizon_poly(e, ne, -1, 0, 1, &ground, &ground);
    } else {
        horizon_poly(down, nd, -1, 0, spanDown, &hz, &ground);
    }
}

int r3d_atan2(int x, int z)
{
    int ax = x < 0 ? -x : x, az = z < 0 ? -z : z, t, a;
    if (ax == 0 && az == 0) return 0;
    while (ax > 0x7ffff || az > 0x7ffff) { ax >>= 1; az >>= 1; }
    /* atan(r) ~ r * pi/4 + 0.273 * r * (1 - r) fuer 0 <= r <= 1 (Fehler < 0.3 Grad) */
    if (az >= ax) {
        t = (ax << 12) / az;
        a = ((t * 512) >> 12) + ((178 * ((t * (4096 - t)) >> 12)) >> 12);
    } else {
        t = (az << 12) / ax;
        a = 1024 - (((t * 512) >> 12) + ((178 * ((t * (4096 - t)) >> 12)) >> 12));
    }
    if (z < 0) a = 2048 - a;
    if (x < 0) a = -a;
    return a & 4095;
}

int r3d_distance(const VECTOR *a, const VECTOR *b)
{
    long dx = a->vx - b->vx, dy = a->vy - b->vy, dz = a->vz - b->vz;
    int shift = 0;
    while (dx > 16383 || dx < -16383 || dy > 16383 || dy < -16383 || dz > 16383 || dz < -16383) {
        dx >>= 1; dy >>= 1; dz >>= 1; shift++;
    }
    return SquareRoot0(dx * dx + dy * dy + dz * dz) << shift;
}
