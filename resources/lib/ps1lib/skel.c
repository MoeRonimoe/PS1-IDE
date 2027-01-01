/*
 * skel.c - Skelett-Animation mit Bones (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 *
 * Fuer jeden Bone b (Eltern zuerst):
 *   R_b   = R_eltern * Drehung(rot[b])
 *   J_b   = R_eltern * (pivot_b - pivot_eltern) + J_eltern     (Gelenk im Modell)
 *   mat_b = Vertex -> Modell:  v' = R_b * (v - pivot_b) + J_b
 */
#include "skel.h"

void skel_init(Skeleton *s, const Mesh *mesh, const SkelBone *bones, int count)
{
    s->mesh = mesh;
    s->bones = bones;
    s->count = count > SKEL_MAX_BONES ? SKEL_MAX_BONES : count;
    skel_reset(s);
}

void skel_reset(Skeleton *s)
{
    int i;
    for (i = 0; i < s->count; i++) s->rot[i].vx = s->rot[i].vy = s->rot[i].vz = 0;
}

/* o = a * (x, y, z) in Software */
static void mulv(const MATRIX *a, long x, long y, long z, long *o)
{
    o[0] = (a->m[0][0] * x + a->m[0][1] * y + a->m[0][2] * z) >> 12;
    o[1] = (a->m[1][0] * x + a->m[1][1] * y + a->m[1][2] * z) >> 12;
    o[2] = (a->m[2][0] * x + a->m[2][1] * y + a->m[2][2] * z) >> 12;
}

#if defined(__mips__)
/* ---- mit der GTE -----------------------------------------------------------
 * Je Bone fallen eine Matrix mal Matrix und zwei Matrix mal Vektor an: in Software rund 45
 * Multiplikationen (je bis zu 13 Takte), mit der GTE ein MVMVA-Befehl (8 Takte) je Spalte
 * und Vektor - dasselbe Ergebnis, Bit fuer Bit (beide schieben um 12 nach rechts).
 * Veraendert die Drehmatrix der GTE; r3d laedt sie vor jedem Zeichnen neu.
 * Eigene Makros statt inline_c.h: die Fassungen in PSYQ und PSn00bSDK unterscheiden sich in
 * den Clobber-Listen, hier lesen und schreiben alle ausdruecklich den Speicher ("memory"). */
#define SK_SETROT(mat) __asm__ volatile ( \
    "lw $12, 0(%0); lw $13, 4(%0); ctc2 $12, $0; ctc2 $13, $1; " \
    "lw $12, 8(%0); lw $13, 12(%0); lw $14, 16(%0); ctc2 $12, $2; ctc2 $13, $3; ctc2 $14, $4" \
    : : "r"(mat) : "$12", "$13", "$14", "memory")
#define SK_LDV0(v)  __asm__ volatile ("lwc2 $0, 0(%0); lwc2 $1, 4(%0)" : : "r"(v) : "memory")
#define SK_RTV0()   __asm__ volatile ("nop; nop; cop2 0x0486012" : : : "memory")   /* MAC = R * V0 >> 12 */
#define SK_STMAC(o) __asm__ volatile ("swc2 $25, 0(%0); swc2 $26, 4(%0); swc2 $27, 8(%0)" : : "r"(o) : "memory")

typedef union { SVECTOR s; long align; } SkVec;    /* lwc2 braucht 4-Byte-Ausrichtung */

/* o = (geladene Drehmatrix a) * (x, y, z); ausserhalb von 16 Bit in Software */
static void mulv_loaded(const MATRIX *a, long x, long y, long z, long *o)
{
    SkVec v;
    if (x < -32768 || x > 32767 || y < -32768 || y > 32767 || z < -32768 || z > 32767) {
        mulv(a, x, y, z, o);
        return;
    }
    v.s.vx = (short)x; v.s.vy = (short)y; v.s.vz = (short)z; v.s.pad = 0;
    SK_LDV0(&v.s);
    SK_RTV0();
    SK_STMAC(o);
}

/* m = a * b (nur Drehanteil); a bleibt danach in der GTE geladen */
static void mul33(const MATRIX *a, const MATRIX *b, MATRIX *m)
{
    long o[3];
    int j;
    SK_SETROT(a);
    for (j = 0; j < 3; j++) {
        mulv_loaded(a, b->m[0][j], b->m[1][j], b->m[2][j], o);
        m->m[0][j] = (short)o[0];
        m->m[1][j] = (short)o[1];
        m->m[2][j] = (short)o[2];
    }
}
#define LOAD_ROT(mat) SK_SETROT(mat)

#else
/* ---- ohne GTE (z. B. Tests auf dem PC) ---- */
static void mul33(const MATRIX *a, const MATRIX *b, MATRIX *m)
{
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            m->m[i][j] = (a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]) >> 12;
}
#define mulv_loaded mulv
#define LOAD_ROT(mat) ((void)0)
#endif

void skel_update(Skeleton *s)
{
    int b;
    for (b = 0; b < s->count; b++) {
        const SkelBone *bone = &s->bones[b];
        MATRIX local;
        MATRIX *m = &s->mat[b];
        long off[3], rp[3];
        r3d_rot_matrix(&s->rot[b], &local);
        if (bone->parent < 0 || bone->parent >= b) {
            *m = local;
            s->joint[b].vx = bone->pivot.vx;
            s->joint[b].vy = bone->pivot.vy;
            s->joint[b].vz = bone->pivot.vz;
        } else {
            const SkelBone *p = &s->bones[bone->parent];
            const MATRIX *pm = &s->mat[bone->parent];
            mul33(pm, &local, m);           /* laedt pm in die GTE */
            mulv_loaded(pm, bone->pivot.vx - p->pivot.vx, bone->pivot.vy - p->pivot.vy, bone->pivot.vz - p->pivot.vz, off);
            s->joint[b].vx = s->joint[bone->parent].vx + off[0];
            s->joint[b].vy = s->joint[bone->parent].vy + off[1];
            s->joint[b].vz = s->joint[bone->parent].vz + off[2];
        }
        /* Translation so, dass der Pivot auf dem Gelenk landet */
        LOAD_ROT(m);
        mulv_loaded(m, bone->pivot.vx, bone->pivot.vy, bone->pivot.vz, rp);
        m->t[0] = s->joint[b].vx - rp[0];
        m->t[1] = s->joint[b].vy - rp[1];
        m->t[2] = s->joint[b].vz - rp[2];
    }
}

int skel_draw(Skeleton *s, const VECTOR *pos, const SVECTOR *rot)
{
    MATRIX world;
    skel_update(s);
    r3d_object_matrix(&world, pos, rot);
    return r3d_draw_mesh_bones(s->mesh, s->mat, &world);
}

void skel_joint_world(const Skeleton *s, int bone, const VECTOR *pos, const SVECTOR *rot, VECTOR *out)
{
    MATRIX w;
    long o[3];
    r3d_rot_matrix(rot, &w);
    mulv(&w, s->joint[bone].vx, s->joint[bone].vy, s->joint[bone].vz, o);
    out->vx = pos->vx + o[0];
    out->vy = pos->vy + o[1];
    out->vz = pos->vz + o[2];
}

int skel_anim_length(const SkelAnim *a)
{
    return a->loop ? a->nkeys * a->frames_per_key : (a->nkeys - 1) * a->frames_per_key;
}

/* kuerzester Weg zwischen zwei Winkeln */
static int lerp_angle(int a, int b, int t)
{
    int d = ((b - a + 2048) & 4095) - 2048;
    return a + ((d * t) >> 12);
}

/* Pose einer Animation zum Zeitpunkt time in out[] */
static void sample(const SkelAnim *a, int time, int bone, SVECTOR *out)
{
    int fpk = a->frames_per_key > 0 ? a->frames_per_key : 1;
    int k0, k1, t;
    const SVECTOR *p0, *p1;
    if (a->nkeys <= 1) {
        *out = a->keys[bone];
        return;
    }
    if (time < 0) time = 0;
    if (a->loop) {
        time %= a->nkeys * fpk;
    } else if (time >= (a->nkeys - 1) * fpk) {
        *out = a->keys[(a->nkeys - 1) * a->nbones + bone];
        return;
    }
    k0 = time / fpk;
    k1 = (k0 + 1) % a->nkeys;
    t = ((time % fpk) << 12) / fpk;
    p0 = &a->keys[k0 * a->nbones + bone];
    p1 = &a->keys[k1 * a->nbones + bone];
    out->vx = lerp_angle(p0->vx, p1->vx, t);
    out->vy = lerp_angle(p0->vy, p1->vy, t);
    out->vz = lerp_angle(p0->vz, p1->vz, t);
}

void skel_play(Skeleton *s, const SkelAnim *a, int time)
{
    int b, n = a->nbones < s->count ? a->nbones : s->count;
    for (b = 0; b < n; b++) sample(a, time, b, &s->rot[b]);
}

void skel_play_blend(Skeleton *s, const SkelAnim *a, int ta, const SkelAnim *b, int tb, int w)
{
    int i, n = s->count;
    SVECTOR pa, pb;
    if (a->nbones < n) n = a->nbones;
    if (b->nbones < n) n = b->nbones;
    for (i = 0; i < n; i++) {
        sample(a, ta, i, &pa);
        sample(b, tb, i, &pb);
        s->rot[i].vx = lerp_angle(pa.vx, pb.vx, w);
        s->rot[i].vy = lerp_angle(pa.vy, pb.vy, w);
        s->rot[i].vz = lerp_angle(pa.vz, pb.vz, w);
    }
}
