/*
 * stage.c - Kulissen mit festen Kameras (Teil von ps1lib, PS1 IDE)
 *
 * Ein Raum = mehrere Kamerabilder (TIM-Dateien auf der CD). stage_load_room liest sie alle in
 * den Pool im Arbeitsspeicher, damit ein Kameraschnitt nur noch ein schnelles LoadImage ist.
 * Das Bild liegt im VRAM an seiner TIM-Position (die IDE setzt sie fest auf 320,0); es ist breiter
 * als eine Texture Page (256 Texel) und wird deshalb in Streifen gezeichnet.
 * Lizenz: MIT
 */
#include "stage.h"

static const Stage *s_stage;
static u_long      *s_pool;
static long         s_poolBytes;
static int          s_room = -1;
static int          s_cam  = -1;
static long         s_off[STAGE_MAX_CAMS];   /* Byte-Position der Bilder im Pool (-1 = fehlt) */
static int          s_imgX, s_imgY, s_mode, s_hasImage;
static u_short      s_clut;

void stage_init(const Stage *s, u_long *pool, long poolBytes)
{
    s_stage = s;
    s_pool = pool;
    s_poolBytes = poolBytes;
    s_room = -1;
    s_cam = -1;
    s_hasImage = 0;
}

int stage_room(void)
{
    return s_room;
}

int stage_camera(void)
{
    return s_cam;
}

const StageMark *stage_mark(int id)
{
    return &s_stage->marks[id];
}

int stage_load_room(int room)
{
    const StageRoom *r = &s_stage->rooms[room];
    long off = 0, n;
    int i, err = 0;

    s_room = room;
    s_cam = -1;
    s_hasImage = 0;
    for (i = 0; i < r->ncam && i < STAGE_MAX_CAMS; i++) {
        const StageCamera *c = &s_stage->cams[r->cam0 + i];
        n = disc_load(c->file, (u_char *)s_pool + off, s_poolBytes - off);
        if (n < 0) {
            s_off[i] = -1;
            err = (int)n;
            continue;
        }
        s_off[i] = off;
        off += (n + DISC_SECTOR - 1) & ~(long)(DISC_SECTOR - 1);
    }
    return err;
}

/* TIM aus dem Pool in den VRAM kopieren (Kopf: ID, Flags, [CLUT-Block], Bild-Block) */
static void upload_tim(const u_long *p)
{
    long flags = (long)p[1];
    const u_long *q = p + 2;
    RECT *rc;

    s_mode = (int)(flags & 3);
    s_clut = 0;
    if (flags & 8) {
        rc = (RECT *)(q + 1);
        gfx_load_image(rc, (u_long *)(q + 3));
        s_clut = getClut(rc->x, rc->y);
        q += q[0] / 4;
    }
    rc = (RECT *)(q + 1);
    gfx_load_image(rc, (u_long *)(q + 3));
    s_imgX = rc->x;
    s_imgY = rc->y;
    s_hasImage = 1;
}

void stage_set_camera(int cam)
{
    const StageCamera *c = &s_stage->cams[cam];
    int i = cam - s_stage->rooms[c->room].cam0;

    s_cam = cam;
    r3d_set_projection(c->h);
    r3d_camera_matrix(&c->view);
    if (c->room == s_room && i >= 0 && i < STAGE_MAX_CAMS && s_off[i] >= 0) {
        upload_tim((const u_long *)((const u_char *)s_pool + s_off[i]));
    } else {
        s_hasImage = 0;   /* Bild fehlt (z. B. ohne CD gestartet): nur 3D */
    }
}

/* ---------------------------------------------------------------- Flaechen */

static long long edge(long ax, long az, long bx, long bz, long px, long pz)
{
    return (long long)(bx - ax) * (pz - az) - (long long)(bz - az) * (px - ax);
}

static int area_has(const StageArea *a, long x, long z)
{
    long long e0 = edge(a->x[0], a->z[0], a->x[1], a->z[1], x, z);
    long long e1 = edge(a->x[1], a->z[1], a->x[2], a->z[2], x, z);
    long long e2 = edge(a->x[2], a->z[2], a->x[0], a->z[0], x, z);
    return (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
}

static int area_find(const StageArea *list, int first, int count, const VECTOR *pos)
{
    int i;
    for (i = first; i < first + count; i++)
        if (area_has(&list[i], pos->vx, pos->vz)) return list[i].id;
    return -1;
}

int stage_follow(const VECTOR *pos)
{
    const StageRoom *r;
    int i, found = -1;

    if (s_room < 0) return 0;
    r = &s_stage->rooms[s_room];
    for (i = r->zone0; i < r->zone0 + r->nzone; i++) {
        const StageArea *a = &s_stage->zones[i];
        if (!area_has(a, pos->vx, pos->vz)) continue;
        if (a->id == s_cam) return 0;           /* noch in einer Zone der aktuellen Kamera */
        if (found < 0) found = a->id;
    }
    if (found < 0 && s_cam < 0 && r->ncam > 0) found = r->cam0;
    if (found < 0) return 0;
    stage_set_camera(found);
    return 1;
}

int stage_trigger(const VECTOR *pos)
{
    const StageRoom *r;
    if (s_room < 0) return -1;
    r = &s_stage->rooms[s_room];
    return area_find(s_stage->trigs, r->trig0, r->ntrig, pos);
}

int stage_door(const VECTOR *pos)
{
    const StageRoom *r;
    if (s_room < 0) return -1;
    r = &s_stage->rooms[s_room];
    return area_find(s_stage->doors, r->door0, r->ndoor, pos);
}

/* Hoehe auf einem Bodendreieck (baryzentrisch); 0 = Punkt liegt nicht darauf */
static int tri_height(const StageTri *t, long x, long z, long *y)
{
    long long w0 = edge(t->x[1], t->z[1], t->x[2], t->z[2], x, z);
    long long w1 = edge(t->x[2], t->z[2], t->x[0], t->z[0], x, z);
    long long w2 = edge(t->x[0], t->z[0], t->x[1], t->z[1], x, z);
    long long sum;

    if (!((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0))) return 0;
    sum = w0 + w1 + w2;
    if (sum == 0) return 0;
    if (sum < 0) { sum = -sum; w1 = -w1; w2 = -w2; }
    while (sum > 0x7fff) { sum >>= 1; w1 >>= 1; w2 >>= 1; }   /* 32-Bit-Rechnung reicht dann */
    if (sum == 0) sum = 1;
    *y = t->y[0] + ((long)w1 * (t->y[1] - t->y[0]) + (long)w2 * (t->y[2] - t->y[0])) / (long)sum;
    return 1;
}

int stage_floor(long x, long y, long z, long *floorY)
{
    const StageRoom *r;
    long best = 0, bestD = 0x7fffffff, h, d;
    int i, found = 0;

    if (s_room < 0) return 0;
    r = &s_stage->rooms[s_room];
    for (i = r->floor0; i < r->floor0 + r->nfloor; i++) {
        if (!tri_height(&s_stage->floor[i], x, z, &h)) continue;
        d = h > y ? h - y : y - h;
        if (d < bestD) { bestD = d; best = h; found = 1; }
    }
    if (found) *floorY = best;
    return found;
}

/* Steht eine Figur mit Radius r bei (x, z) sicher? Mitte und 8 Punkte am Rand brauchen Boden. */
static int can_stand(long x, long y, long z, int r, long *ny)
{
    static const signed char dir[8][2] = { {16, 0}, {-16, 0}, {0, 16}, {0, -16}, {11, 11}, {-11, 11}, {11, -11}, {-11, -11} };
    long cy, ey;
    int i;

    if (!stage_floor(x, y, z, &cy)) return 0;
    if (cy - y > STAGE_STEP || y - cy > STAGE_STEP) return 0;
    for (i = 0; r > 0 && i < 8; i++) {
        if (!stage_floor(x + dir[i][0] * r / 16, cy, z + dir[i][1] * r / 16, &ey)) return 0;
        if (ey - cy > STAGE_STEP || cy - ey > STAGE_STEP) return 0;
    }
    *ny = cy;
    return 1;
}

int stage_move(VECTOR *pos, long dx, long dz, int r)
{
    long ny;
    if (can_stand(pos->vx + dx, pos->vy, pos->vz + dz, r, &ny)) {
        pos->vx += dx; pos->vz += dz; pos->vy = ny;
        return 0;
    }
    if (dx && can_stand(pos->vx + dx, pos->vy, pos->vz, r, &ny)) {
        pos->vx += dx; pos->vy = ny;
        return 1;
    }
    if (dz && can_stand(pos->vx, pos->vy, pos->vz + dz, r, &ny)) {
        pos->vz += dz; pos->vy = ny;
        return 1;
    }
    return 2;
}

/* ---------------------------------------------------------------- Zeichnen */

/* Ausschnitt des Kamerabilds zeichnen, an den Grenzen der Texture Pages (256 Texel) geteilt */
static void blit(int u, int v, int w, int h, int sx, int sy, int ot)
{
    GfxTexture t;
    int pageW = s_mode == 0 ? 64 : s_mode == 1 ? 128 : 256;   /* Halbwoerter pro Page */
    int cw;

    t.clut = s_clut;
    t.mode = (u_char)s_mode;
    t.v = 0;
    while (w > 0) {
        t.u = 0;
        cw = 256 - (u & 255);
        if (cw > w) cw = w;
        t.tpage = getTPage(s_mode, 0, s_imgX + (u >> 8) * pageW, s_imgY + (v & ~255));
        gfx_sprite_part(&t, sx, sy, u & 255, v & 255, cw, h, ot);
        u += cw;
        sx += cw;
        w -= cw;
    }
}

void stage_draw(void)
{
    const StageCamera *c;
    int i;

    if (s_cam < 0 || !s_hasImage) return;
    c = &s_stage->cams[s_cam];
    blit(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, GFX_OT_LEN - 1);
    for (i = 0; i < c->nmasks; i++) {
        const StageMask *m = &c->masks[i];
        blit(m->u, m->v, m->w, m->h, m->sx, m->sy, r3d_ot_index((int)m->depth));
    }
}

static void debug_areas(const StageArea *list, int first, int count, u_char r, u_char g, u_char b)
{
    int i, k;
    for (i = first; i < first + count; i++) {
        const StageArea *a = &list[i];
        for (k = 0; k < 3; k++) {
            int n = k == 2 ? 0 : k + 1;
            VECTOR p, q;
            p.vx = a->x[k]; p.vy = a->y; p.vz = a->z[k];
            q.vx = a->x[n]; q.vy = a->y; q.vz = a->z[n];
            r3d_line(&p, &q, r, g, b);
        }
    }
}

void stage_debug(int what)
{
    const StageRoom *r;
    int i, k;

    if (s_room < 0) return;
    r = &s_stage->rooms[s_room];
    if (what & 1) {
        for (i = r->floor0; i < r->floor0 + r->nfloor; i++) {
            const StageTri *t = &s_stage->floor[i];
            for (k = 0; k < 3; k++) {
                int n = k == 2 ? 0 : k + 1;
                VECTOR p, q;
                p.vx = t->x[k]; p.vy = t->y[k]; p.vz = t->z[k];
                q.vx = t->x[n]; q.vy = t->y[n]; q.vz = t->z[n];
                r3d_line(&p, &q, 40, 200, 60);
            }
        }
    }
    if (what & 2) debug_areas(s_stage->zones, r->zone0, r->nzone, 60, 120, 255);
    if (what & 4) {
        debug_areas(s_stage->trigs, r->trig0, r->ntrig, 255, 220, 40);
        debug_areas(s_stage->doors, r->door0, r->ndoor, 255, 60, 40);
    }
}
