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

/* m = a * b (nur Drehanteil, Software - veraendert die GTE-Register nicht) */
static void mul33(const MATRIX *a, const MATRIX *b, MATRIX *m)
{
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            m->m[i][j] = (a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]) >> 12;
}

static void mulv(const MATRIX *a, long x, long y, long z, long *o)
{
    o[0] = (a->m[0][0] * x + a->m[0][1] * y + a->m[0][2] * z) >> 12;
    o[1] = (a->m[1][0] * x + a->m[1][1] * y + a->m[1][2] * z) >> 12;
    o[2] = (a->m[2][0] * x + a->m[2][1] * y + a->m[2][2] * z) >> 12;
}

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
            mul33(pm, &local, m);
            mulv(pm, bone->pivot.vx - p->pivot.vx, bone->pivot.vy - p->pivot.vy, bone->pivot.vz - p->pivot.vz, off);
            s->joint[b].vx = s->joint[bone->parent].vx + off[0];
            s->joint[b].vy = s->joint[bone->parent].vy + off[1];
            s->joint[b].vz = s->joint[bone->parent].vz + off[2];
        }
        /* Translation so, dass der Pivot auf dem Gelenk landet */
        mulv(m, bone->pivot.vx, bone->pivot.vy, bone->pivot.vz, rp);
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
