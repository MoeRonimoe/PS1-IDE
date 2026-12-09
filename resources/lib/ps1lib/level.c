/*
 * level.c - Level aus Sektoren mit Kollision und PVS (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 */
#include "level.h"

/* a / b als 12-Bit-Festkomma, ohne Ueberlauf bei grossen Werten */
static long frac12(long a, long b)
{
    while (a > 0x7ffff || a < -0x7ffff || b > 0x7ffff || b < -0x7ffff) {
        a >>= 1;
        b >>= 1;
    }
    return b ? (a << 12) / b : 0;
}

int level_load(Level *l, u_long *data, const GfxTexture *tex)
{
    const u_char *base = (const u_char *)data;
    const u_short *h16 = (const u_short *)data;
    const long *h32 = (const long *)data;
    int s;

    if (!data || base[0] != 'L' || base[1] != 'V' || base[2] != 'L' || base[3] != '1') return -1;
    l->nsectors = h16[4];
    l->pvsBytes = h16[5];
    l->nfloors = h16[6];
    l->nwalls = h16[7];
    l->gx = h32[4];
    l->gz = h32[5];
    l->gw = h16[12];
    l->gh = h16[13];
    l->shift = h16[14];
    l->eyeHeight = h16[15];
    l->sec = (const LevelSector *)(base + h32[8]);
    l->floors = (const LevelFloor *)(base + h32[9]);
    l->walls = (const LevelWall *)(base + h32[10]);
    l->cells = (const u_long *)(base + h32[11]);
    l->list = (const u_short *)(base + h32[12]);
    l->pvs = base + h32[13];
    l->chunks = (const LevelChunk *)(base + h32[14]);
    l->nchunks = h16[3];
    l->drawn = 0;
    if (l->nsectors > LEVEL_MAX_SECTORS) return -2;
    if (l->nchunks > LEVEL_MAX_CHUNKS) return -3;

    for (s = 0; s < l->nchunks; s++) {
        if (mesh_load(&l->mesh[s], (u_long *)(base + l->chunks[s].ofsPsm)) == 0) mesh_set_texture(&l->mesh[s], tex);
        else l->mesh[s].nfaces = 0;
    }
    return 0;
}

int level_sector_visible(const Level *l, int from, int to)
{
    if (from < 0 || to < 0 || from >= l->nsectors || to >= l->nsectors) return 1;
    return (l->pvs[from * l->pvsBytes + (to >> 3)] >> (to & 7)) & 1;
}

int level_draw(Level *l, int sector)
{
    static MATRIX m = { { { 4096, 0, 0 }, { 0, 4096, 0 }, { 0, 0, 4096 } }, { 0, 0, 0 } };
    const u_char *vis = 0;
    int s, c, n = 0;
    if (sector >= 0 && sector < l->nsectors) vis = l->pvs + sector * l->pvsBytes;
    l->drawn = 0;
    for (s = 0; s < l->nsectors; s++) {
        const LevelSector *sc = &l->sec[s];
        int f = 0;
        if (vis && !((vis[s >> 3] >> (s & 7)) & 1)) continue;
        for (c = sc->firstChunk; c < sc->firstChunk + sc->nchunks; c++) {
            const LevelChunk *ch = &l->chunks[c];
            if (!l->mesh[c].nfaces) continue;
            m.t[0] = ch->cx;
            m.t[1] = ch->cy;
            m.t[2] = ch->cz;
            f += r3d_draw_mesh_matrix(&l->mesh[c], 0, &m);
        }
        if (f) l->drawn++;
        n += f;
    }
    return n;
}

/* Liste der Zelle unter (x, z): Anzahl Boeden, Boeden, Anzahl Waende, Waende */
static const u_short *cell_list(const Level *l, long x, long z)
{
    long cx = (x - l->gx) >> l->shift;
    long cz = (z - l->gz) >> l->shift;
    if (cx < 0 || cz < 0 || cx >= l->gw || cz >= l->gh) return 0;
    return l->list + l->cells[cz * l->gw + cx];
}

/* Kantenfunktion: >= 0 links der Kante a -> b (die Ecken sind passend sortiert) */
#define EDGE(ax, az, bx, bz, x, z) (((long)(bx) - (ax)) * ((z) - (az)) - ((long)(bz) - (az)) * ((x) - (ax)))

static int floor_inside(const LevelFloor *f, long x, long z)
{
    return EDGE(f->v[0][0], f->v[0][1], f->v[1][0], f->v[1][1], x, z) >= 0 &&
           EDGE(f->v[1][0], f->v[1][1], f->v[2][0], f->v[2][1], x, z) >= 0 &&
           EDGE(f->v[2][0], f->v[2][1], f->v[0][0], f->v[0][1], x, z) >= 0;
}

static long floor_y(const LevelFloor *f, long x, long z)
{
    if (!f->dydx && !f->dydz) return f->y0;     /* ebener Boden (der haeufigste Fall): keine Multiplikation */
    return f->y0 + (((x - f->v[0][0]) * f->dydx + (z - f->v[0][1]) * f->dydz) >> 12);
}

int level_floor(const Level *l, long x, long z, long ymin, long *floorY)
{
    const u_short *list = cell_list(l, x, z);
    int n, best = -1;
    long by = 0;
    if (!list) return -1;
    n = *list++;
    while (n-- > 0) {
        const LevelFloor *f = &l->floors[*list++];
        long fy;
        if (f->flags & LEVEL_CEILING) continue;
        if (!floor_inside(f, x, z)) continue;
        fy = floor_y(f, x, z);
        if (fy < ymin) continue;
        if (best < 0 || fy < by) {
            best = f->sector;
            by = fy;
        }
    }
    if (best >= 0 && floorY) *floorY = by;
    return best;
}

int level_sector_at(const Level *l, const VECTOR *feet)
{
    return level_floor(l, feet->vx, feet->vz, feet->vy - 64, 0);
}

/* Kreis (p, r) aus einer Wand schieben */
static int push_out(const LevelWall *w, VECTOR *p, long r)
{
    long dx = w->x1 - w->x0, dz = w->z1 - w->z0;
    long px = p->vx - w->x0, pz = p->vz - w->z0;
    long len2 = dx * dx + dz * dz;
    long dot = px * dx + pz * dz;
    long t, ex, ez, d2, d;

    if (len2 < 16) return 0;
    if (dot <= 0) t = 0;
    else if (dot >= len2) t = 4096;
    else t = frac12(dot, len2);
    ex = px - ((dx * t) >> 12);
    ez = pz - ((dz * t) >> 12);
    if (ex >= r || ex <= -r || ez >= r || ez <= -r) return 0;
    d2 = ex * ex + ez * ez;
    if (d2 >= r * r) return 0;
    if (d2 == 0) {
        p->vx += (w->nx * r) >> 12;
        p->vz += (w->nz * r) >> 12;
        return 1;
    }
    d = SquareRoot0(d2);
    if (d < 1) d = 1;
    p->vx += (ex * (r - d + 1)) / d;
    p->vz += (ez * (r - d + 1)) / d;
    return 1;
}

static int push_walls(const Level *l, LevelBody *b)
{
    long top = b->pos.vy - b->height, low = b->pos.vy - b->step;
    int it, hit = 0;
    for (it = 0; it < 3; it++) {
        const u_short *list = cell_list(l, b->pos.vx, b->pos.vz);
        int n, moved = 0;
        if (!list) break;
        n = *list++;
        list += n;
        n = *list++;
        while (n-- > 0) {
            const LevelWall *w = &l->walls[*list++];
            if (w->ytop >= low || w->ybot <= top) continue;   /* Stufe oder ueber dem Kopf */
            if (push_out(w, &b->pos, b->radius)) moved = 1;
        }
        if (!moved) break;
        hit = 1;
    }
    return hit;
}

void level_place(const Level *l, LevelBody *b)
{
    long fy;
    int s = level_floor(l, b->pos.vx, b->pos.vz, b->pos.vy - 4096, &fy);
    b->sector = s;
    b->vy = 0;
    b->hitWall = 0;
    if (s >= 0) {
        b->pos.vy = fy;
        b->floorY = fy;
        b->onGround = 1;
    } else {
        b->onGround = 0;
    }
}

void level_move(const Level *l, LevelBody *b, long dx, long dz)
{
    long ox = b->pos.vx, oz = b->pos.vz, fy;
    int s;

    b->pos.vx += dx;
    b->pos.vz += dz;
    b->hitWall = push_walls(l, b);
    s = level_floor(l, b->pos.vx, b->pos.vz, b->pos.vy - b->step, &fy);
    if (s < 0) {                            /* kein Boden (Rand, Abgrund ohne Boden): stehen bleiben */
        b->pos.vx = ox;
        b->pos.vz = oz;
        b->hitWall = 1;
        s = level_floor(l, ox, oz, b->pos.vy - b->step, &fy);
    }
    b->sector = s;
    if (s < 0) {
        b->onGround = 0;
        return;
    }
    b->floorY = fy;
    if (b->vy < 0 || fy > b->pos.vy + (b->onGround ? b->step : 0)) {
        /* in der Luft */
        b->vy += LEVEL_GRAVITY;
        if (b->vy > LEVEL_MAX_FALL) b->vy = LEVEL_MAX_FALL;
        b->pos.vy += b->vy;
        if (b->vy >= 0 && b->pos.vy >= fy) {
            b->pos.vy = fy;
            b->vy = 0;
            b->onGround = 1;
        } else {
            b->onGround = 0;
        }
    } else {
        b->pos.vy = fy;                     /* Stufe hinauf oder Treppe hinunter */
        b->vy = 0;
        b->onGround = 1;
    }
}

/* ---- Strahlen ---- */

/* Strecke (a + t * d) gegen Wand: t (0..4096) oder 4097 */
static long ray_wall(const LevelWall *w, long ax, long ay, long az, long dx, long dy, long dz)
{
    long wx = w->x1 - w->x0, wz = w->z1 - w->z0;
    long ex = w->x0 - ax, ez = w->z0 - az;
    long den = dx * wz - dz * wx;
    long tn, un, t, y;
    if (den == 0) return 4097;
    tn = ex * wz - ez * wx;
    un = ex * dz - ez * dx;
    if (den > 0) {
        if (tn < 0 || tn > den || un < 0 || un > den) return 4097;
    } else {
        if (tn > 0 || tn < den || un > 0 || un < den) return 4097;
    }
    t = frac12(tn, den);
    y = ay + ((dy * t) >> 12);
    if (y < w->ytop || y > w->ybot) return 4097;
    return t;
}

/* Strecke gegen Boden-/Deckendreieck */
static long ray_floor(const LevelFloor *f, long ax, long ay, long az, long dx, long dy, long dz)
{
    long fa = ay - floor_y(f, ax, az);
    long fb = (ay + dy) - floor_y(f, ax + dx, az + dz);
    long t;
    if ((fa > 0 && fb > 0) || (fa < 0 && fb < 0) || fa == fb) return 4097;
    t = frac12(fa, fa - fb);
    if (!floor_inside(f, ax + ((dx * t) >> 12), az + ((dz * t) >> 12))) return 4097;
    return t;
}

int level_raycast(const Level *l, const VECTOR *a, const VECTOR *b, VECTOR *hit)
{
    long dx = b->vx - a->vx, dy = b->vy - a->vy, dz = b->vz - a->vz;
    long adx = dx < 0 ? -dx : dx, adz = dz < 0 ? -dz : dz;
    long best = 4097;
    int steps = (int)((adx > adz ? adx : adz) >> (l->shift - 2)) + 1;
    /* Abtastpunkte in 1/256 Einheiten weiterschieben (keine Division pro Schritt) */
    long x = (a->vx - l->gx) << 8, z = (a->vz - l->gz) << 8;
    long sx = (dx << 8) / steps, sz = (dz << 8) / steps;
    long tstep = 4096 / steps, tcur = 0;
    long ylo = dy < 0 ? b->vy : a->vy, yhi = dy < 0 ? a->vy : b->vy;
    int i, last = -1, sh = l->shift + 8;

    for (i = 0; i <= steps; i++, x += sx, z += sz, tcur += tstep) {
        long cx = x >> sh, cz = z >> sh;
        const u_short *list;
        int cell, n;
        if (best <= 4096 && tcur > best + 2 * tstep) break;
        if (x < 0 || z < 0 || cx >= l->gw || cz >= l->gh) continue;
        cell = cz * l->gw + cx;
        if (cell == last) continue;
        last = cell;
        list = l->list + l->cells[cell];
        n = *list++;
        while (n-- > 0) {
            long t = ray_floor(&l->floors[*list++], a->vx, a->vy, a->vz, dx, dy, dz);
            if (t < best) {
                if (!hit) return 1;            /* Sichtpruefung: jeder Treffer genuegt */
                best = t;
            }
        }
        n = *list++;
        while (n-- > 0) {
            const LevelWall *w = &l->walls[*list++];
            long t;
            if (w->ybot < ylo || w->ytop > yhi) continue;   /* ganz ueber oder unter dem Strahl */
            t = ray_wall(w, a->vx, a->vy, a->vz, dx, dy, dz);
            if (t < best) {
                if (!hit) return 1;
                best = t;
            }
        }
    }
    if (best > 4096) return 0;
    if (hit) {
        hit->vx = a->vx + ((dx * best) >> 12);
        hit->vy = a->vy + ((dy * best) >> 12);
        hit->vz = a->vz + ((dz * best) >> 12);
    }
    return 1;
}
