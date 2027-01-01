/*
 * sdk.c - Ergaenzungen fuer PSn00bSDK (Teil von ps1lib, PS1 IDE)
 * Mit PSYQ ist diese Datei leer.
 * Lizenz: MIT
 */
#include "sdk.h"

#ifdef PSN00BSDK

/* atan fuer t = 0..4096 (0..1), Ergebnis 0..512 (0..45 Grad); Fehler unter 0,1 Grad */
static int atan_01(int t)
{
    int u = (t * (4096 - t)) >> 12;
    return (t >> 3) + (u * (1595 + ((432 * t) >> 12))) / 40960;
}

int ratan2(int y, int x)
{
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;

    if (!ax && !ay) return 0;
    /* bei grossen Werten Genauigkeit statt Ueberlauf: beide gleich verkleinern */
    while (ax > 0x7ffff || ay > 0x7ffff) {
        ax >>= 1;
        ay >>= 1;
    }
    if (ax >= ay) a = atan_01((ay << 12) / ax);
    else          a = 1024 - atan_01((ax << 12) / ay);
    if (x < 0) a = 2048 - a;
    return y < 0 ? -a : a;
}

/* Zeile i der Matrix mal Vektor (32 Bit), 4096 = 1 */
static long mat_row(const MATRIX *m, int i, long x, long y, long z)
{
    return (long)(((long long)m->m[i][0] * x + (long long)m->m[i][1] * y + (long long)m->m[i][2] * z) >> 12);
}

VECTOR *ps1_apply_matrix_lv(const MATRIX *m, const VECTOR *v, VECTOR *out)
{
    long x = v->vx, y = v->vy, z = v->vz;
    out->vx = mat_row(m, 0, x, y, z);
    out->vy = mat_row(m, 1, x, y, z);
    out->vz = mat_row(m, 2, x, y, z);
    return out;
}

/* c = a * b: Drehung mit der GTE (MulMatrix0, 16 Bit reichen), Verschiebung a.R * b.t + a.t in
   32 Bit. c darf a oder b sein. */
MATRIX *ps1_comp_matrix_lv(const MATRIX *a, const MATRIX *b, MATRIX *c)
{
    MATRIX r;
    long t0 = a->t[0] + mat_row(a, 0, b->t[0], b->t[1], b->t[2]);
    long t1 = a->t[1] + mat_row(a, 1, b->t[0], b->t[1], b->t[2]);
    long t2 = a->t[2] + mat_row(a, 2, b->t[0], b->t[1], b->t[2]);
    int i, j;
    MulMatrix0((MATRIX *)a, (MATRIX *)b, &r);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) c->m[i][j] = r.m[i][j];
    c->t[0] = t0;
    c->t[1] = t1;
    c->t[2] = t2;
    return c;
}

#else

typedef int ps1lib_sdk_psyq;   /* leere Datei vermeiden */

#endif
