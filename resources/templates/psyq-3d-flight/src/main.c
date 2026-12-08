/*
 * 3D-Flugspiel - Vorlage der PS1 IDE
 *
 * Steuerung:  Steuerkreuz links/rechts = Kurve (Rollen), hoch/runter = Nase runter/hoch
 *             wie ein Steuerknueppel (INVERT_Y auf 0 setzen fuer "hoch = steigen"),
 *             X = schneller, Quadrat = langsamer, START = Pause
 *
 * Was hier gezeigt wird:
 *   - Gelaende aus einer Hoehenkarte (weiches Rauschen + Inselform + ein Berg), geteilt in
 *     Meshes zu 8x8 Feldern, damit nur sichtbare Teile transformiert werden
 *   - Farben nach Hoehe (Strand, Wiese, Fels, Schnee) und Sonnenlicht in die Eckfarben
 *     eingebacken, darueber eine graue Detailtextur (Textur * Farbe / 128)
 *   - LOD-System: ferne Flaechen untexturiert, dann Nebel. Das Meer ist kein Mesh, sondern der
 *     Boden von r3d_horizon - der Verlauf passt sich der Flughoehe an
 *   - Flugzeug aus OBJ, Propeller als eigenes Mesh: Weltmatrix = Flugzeug * Propeller
 *   - Kamera folgt weich und rollt mit, Wolken als Billboards, Schatten auf dem Gelaende
 *   - Ringe als Parcours, Pfeil zeigt zum naechsten Ring
 *
 * Einheiten: 100 = 1 Meter. y zeigt nach UNTEN (Meer = 0, oben ist negativ).
 * Winkel: 4096 = 360 Grad.
 */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"

#define INVERT_Y   1                   /* 1: hoch = Nase runter (wie im Flugzeug) */

/* ------------------------------------------------------------------ Welt */

#define GRID       64                  /* Felder pro Seite                    */
#define CELL       1024                /* Feldgroesse (gut 10 m)              */
#define CHUNK      8                   /* Felder pro Mesh-Seite               */
#define NCH        (GRID / CHUNK)
#define HALF       (GRID * CELL / 2)   /* Inselmitte liegt bei x = z = 0      */
#define CVERTS     ((CHUNK + 1) * (CHUNK + 1))
#define FVERTS     ((CHUNK / 2 + 1) * (CHUNK / 2 + 1))
#define FAR_DIST   9500                /* ab dieser Tiefe (Mitte des Stuecks) grobe Stufe */

#define FOG_NEAR   6000
#define FOG_FAR    15000
#define LOD_DIST   5000
#define SKY        60, 115, 205
#define HAZE       175, 200, 225
#define SEA        35, 85, 150

static short   height[GRID + 1][GRID + 1];       /* [z][x]: Hoehe ueber dem Meer (oben = +, Meer = 0) */
static CVECTOR terrainCol[GRID + 1][GRID + 1];   /* Eckfarben mit eingebackenem Licht */
/* zwei LOD-Stufen je Stueck: nah jedes Feld texturiert, fern jedes zweite Feld ohne Textur */
static SVECTOR chunkVerts[NCH * NCH][CVERTS], farVerts[NCH * NCH][FVERTS];
static PsmFace chunkFaces[NCH * NCH][CHUNK * CHUNK], farFaces[NCH * NCH][CHUNK * CHUNK / 4];
static Mesh    chunkMesh[NCH * NCH], farMesh[NCH * NCH];
static MeshLod chunkLod[NCH * NCH];
static VECTOR  chunkPos[NCH * NCH];
static int     chunkCount;

#define NCLOUDS 18
static VECTOR  cloudPos[NCLOUDS];
static short   cloudSize[NCLOUDS];

/* Ringe: Feld x, Feld z (relativ zur Inselmitte), Hoehe ueber Grund */
#define NRINGS 10
static const short ringDef[NRINGS][3] = {
    { -4, -18, 1300}, {  6, -17, 2300}, { 15, -11, 1500}, { 18,   0, 1300}, { 13,  10, 1700},
    {  4,   4, 1200}, { -4,  14, 1500}, {-14,  11, 1400}, {-19,   1, 1300}, {-14, -10, 1800}
};
static VECTOR  ringPos[NRINGS];
static short   ringYaw[NRINGS];

/* ------------------------------------------------------------------ Assets */

static GfxTexture terrainTex, cloudTex;
static Mesh meshPlane, meshProp, meshRing;
static SoundSample sndEngine, sndRing, sndCrash, sndGo, sndDone;
#define VOICE_ENGINE SOUND_FX_VOICES   /* eigene Stimme fuer den Endlos-Motorsound */

/* ------------------------------------------------------------------ Flugzeug */

#define MIN_SPEED  (36 << 4)           /* Einheiten pro Frame, 4 Bit Nachkomma */
#define MAX_SPEED  (110 << 4)
#define MAX_BANK   700                 /* groesste Schraeglage (~60 Grad)      */
#define MAX_PITCH  900
#define CEILING    12000               /* Gipfelhoehe                          */
#define PROP_Z     148                 /* Propeller vor der Nase (Modellkoord.) */

typedef struct {
    long x, y, z;           /* Position * 16                 */
    int  yaw, pitch, roll;  /* Kurs, Nase hoch (+), rechts runter (+) */
    int  speed;             /* * 16                          */
    int  throttle;          /* Gas 0..4096                   */
} Plane;

static Plane plane;
static int   propAngle;

/* ------------------------------------------------------------------ Spielzustand */

enum { ST_TITLE, ST_FLY, ST_PAUSE, ST_CRASH, ST_DONE };
static int state = ST_TITLE;
static int stateTime;
static int nextRing, ringSide, flyTime, bestTime;
static int camYaw, camPitch, camRoll;
static int infoStream, msgStream, altStream;
static int frameSteps;       /* VBlanks des letzten Frames: 1 = 60 fps, 2 = 30 fps */
static int cpuLines;         /* Rechenzeit des letzten Frames in Bildzeilen */
static VECTOR crashPos;      /* Ort der Explosion */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ================================================================== Gelaende */

/* Pseudozufall je Gitterpunkt: -2048..2047 */
static int hash2(int x, int z)
{
    u_long h = (u_long)x * 374761393UL + (u_long)z * 668265263UL;
    h = (h ^ (h >> 13)) * 1274126177UL;
    return (int)((h ^ (h >> 16)) & 4095) - 2048;
}

/* weiches Rauschen: Zufallswerte im Abstand step, dazwischen weich (smoothstep) gemischt */
static int value_noise(int x, int z, int step)
{
    int gx = x / step, gz = z / step;
    int fx = ((x % step) << 12) / step, fz = ((z % step) << 12) / step;
    int a, b, c, d, top, bot;
    fx = (((fx * fx) >> 12) * (3 * 4096 - 2 * fx)) >> 12;
    fz = (((fz * fz) >> 12) * (3 * 4096 - 2 * fz)) >> 12;
    a = hash2(gx, gz);
    b = hash2(gx + 1, gz);
    c = hash2(gx, gz + 1);
    d = hash2(gx + 1, gz + 1);
    top = a + (((b - a) * fx) >> 12);
    bot = c + (((d - c) * fx) >> 12);
    return top + (((bot - top) * fz) >> 12);
}

static int island_height(int i, int j)
{
    int dx = i - GRID / 2, dz = j - GRID / 2, bx = i - 40, bz = j - 24;
    int h = 2200 - (dx * dx + dz * dz) * 4;            /* Inselform: Mitte hoch, Rand im Meer */
    h += (value_noise(i, j, 16) * 1600) >> 11;         /* grosse Huegel       */
    h += (value_noise(i + 100, j, 6) * 700) >> 11;     /* kleinere            */
    h += (value_noise(i, j + 100, 2) * 160) >> 11;     /* Unebenheiten        */
    if (bx * bx + bz * bz < 64) h += (64 - bx * bx - bz * bz) * 75;   /* ein Berg */
    return h;
}

/* Gelaendehoehe an einer Weltposition (bilinear), Meer = 0 */
static int ground_at(long x, long z)
{
    long gx = x + HALF, gz = z + HALF;
    int i, j, fx, fz, top, bot, h;
    if (gx < 0 || gz < 0 || gx >= GRID * CELL || gz >= GRID * CELL) return 0;
    i = gx / CELL;
    j = gz / CELL;
    fx = gx % CELL;
    fz = gz % CELL;
    top = height[j][i] + (((height[j][i + 1] - height[j][i]) * fx) / CELL);
    bot = height[j + 1][i] + (((height[j + 1][i + 1] - height[j + 1][i]) * fx) / CELL);
    h = top + (((bot - top) * fz) / CELL);
    return h;
}

/* Sonnenlicht aus der Normale der Hoehenkarte: 4096 = volle Helligkeit */
#define SUN_X  -1670
#define SUN_Y   3440
#define SUN_Z  -1475
static int terrain_light(int i, int j)
{
    long nx = height[j][i > 0 ? i - 1 : i] - height[j][i < GRID ? i + 1 : i];
    long nz = height[j > 0 ? j - 1 : j][i] - height[j < GRID ? j + 1 : j][i];
    long ny = 2 * CELL, len, d;
    len = SquareRoot0(nx * nx + ny * ny + nz * nz);
    d = (nx * SUN_X + ny * SUN_Y + nz * SUN_Z) / len;
    if (d < 0) d = 0;
    return 1700 + ((d * 2600) >> 12);              /* Umgebungslicht + Sonne */
}

static void terrain_color(int i, int j, CVECTOR *c)
{
    static const u_char sea[3] = { SEA };
    int h = height[j][i], hh = h + (hash2(i * 7, j * 13) >> 4), r, g, b, light;
    if (h == 0) { c->r = sea[0]; c->g = sea[1]; c->b = sea[2]; return; }
    if (hh < 140)       { r = 205; g = 190; b = 135; }                      /* Strand */
    else if (hh < 2600) { r = 80 - hh / 110; g = 152 - hh / 70; b = 55 - hh / 260; }   /* Wiese -> Wald */
    else if (hh < 4300) { r = 128; g = 116; b = 100; }                      /* Fels   */
    else                { r = 236; g = 236; b = 242; }                      /* Schnee */
    light = terrain_light(i, j);
    c->r = clampi((r * light) >> 12, 0, 255);
    c->g = clampi((g * light) >> 12, 0, 255);
    c->b = clampi((b * light) >> 12, 0, 255);
}

/* Gitter-Mesh fuer ein Stueck ab Feld (i0, j0): step 1 = jedes Feld, 2 = jedes zweite */
static int build_grid(SVECTOR *v, PsmFace *f, int i0, int j0, int step, const VECTOR *pos, int textured)
{
    int n = CHUNK / step + 1, a, b, k, nf = 0;
    for (b = 0; b < n; b++) {
        for (a = 0; a < n; a++) {
            int i = i0 + a * step, j = j0 + b * step;
            v[b * n + a].vx = i * CELL - HALF - pos->vx;   /* relativ zur Mitte des Stuecks */
            v[b * n + a].vy = -height[j][i];
            v[b * n + a].vz = j * CELL - HALF - pos->vz;
        }
    }
    for (b = 0; b + 1 < n; b++) {
        for (a = 0; a + 1 < n; a++) {
            /* von oben gesehen: oben = +z, rechts = +x */
            static const char corner[4][2] = { {0, 1}, {1, 1}, {0, 0}, {1, 0} };
            int vi[4], ci[4], cj[4], wet = 0;
            PsmFace *q;
            for (k = 0; k < 4; k++) {
                vi[k] = (b + corner[k][1]) * n + a + corner[k][0];
                ci[k] = i0 + (a + corner[k][0]) * step;
                cj[k] = j0 + (b + corner[k][1]) * step;
                if (height[cj[k]][ci[k]] == 0) wet++;
            }
            if (wet == 4) continue;                /* ganz im Meer: dort sieht man den Hintergrund */
            q = &f[nf++];
            mesh_quad(q, vi[0], vi[1], vi[2], vi[3], 128, 128, 128);
            for (k = 0; k < 4; k++) {
                const CVECTOR *c = &terrainCol[cj[k]][ci[k]];
                mesh_face_color(q, k, c->r, c->g, c->b);
            }
            /* Detailtextur 64x64 je Feld; LOD-Farbe = mittlere Texturhelligkeit */
            if (textured) mesh_face_uv(q, 0, 0, 63, 0, 0, 63, 63, 63, 127, 127, 127);
        }
    }
    return nf;
}

static void build_terrain(void)
{
    int i, j, cx, cz;

    for (j = 0; j <= GRID; j++)
        for (i = 0; i <= GRID; i++) height[j][i] = clampi(island_height(i, j), 0, 9000);
    /* Raender der Stuecke: die grobe Stufe hat dort nur jeden zweiten Punkt. Liegen die
       Zwischenpunkte genau auf der Linie, entstehen zwischen nah und fern keine Spalten. */
    for (j = 0; j <= GRID; j += CHUNK)
        for (i = 1; i < GRID; i += 2) height[j][i] = (height[j][i - 1] + height[j][i + 1]) / 2;
    for (i = 0; i <= GRID; i += CHUNK)
        for (j = 1; j < GRID; j += 2) height[j][i] = (height[j - 1][i] + height[j + 1][i]) / 2;
    for (j = 0; j <= GRID; j++)
        for (i = 0; i <= GRID; i++) terrain_color(i, j, &terrainCol[j][i]);

    chunkCount = 0;
    for (cz = 0; cz < NCH; cz++) {
        for (cx = 0; cx < NCH; cx++) {
            int c = chunkCount, nf, nfar;
            VECTOR *pos = &chunkPos[c];
            MeshLod *lod = &chunkLod[c];
            pos->vx = (cx * CHUNK + CHUNK / 2) * CELL - HALF;
            pos->vy = 0;
            pos->vz = (cz * CHUNK + CHUNK / 2) * CELL - HALF;
            nf = build_grid(chunkVerts[c], chunkFaces[c], cx * CHUNK, cz * CHUNK, 1, pos, 1);
            if (nf == 0) continue;                 /* nur Meer: kein Mesh */
            nfar = build_grid(farVerts[c], farFaces[c], cx * CHUNK, cz * CHUNK, 2, pos, 0);
            mesh_init(&chunkMesh[c], chunkVerts[c], CVERTS, chunkFaces[c], nf);
            mesh_set_texture(&chunkMesh[c], &terrainTex);
            mesh_init(&farMesh[c], farVerts[c], FVERTS, farFaces[c], nfar);
            /* Gelaende nach dem hintersten Eckpunkt einsortieren: im Tiefflug wird so keine
               grosse Bodenflaeche ueber das Flugzeug gemalt (r3d.h: R3D_SORT_FAR) */
            mesh_set_sort(&chunkMesh[c], R3D_SORT_FAR, 0);
            mesh_set_sort(&farMesh[c], R3D_SORT_FAR, 0);
            lod->mesh[0] = &chunkMesh[c];
            lod->mesh[1] = nfar ? &farMesh[c] : 0;
            lod->dist[0] = FAR_DIST;
            lod->dist[1] = 0x7fff;
            lod->count = 2;
            lod->level = 0;
            chunkCount++;
        }
    }

    /* Wolken ueber der Insel verteilen */
    for (i = 0; i < NCLOUDS; i++) {
        cloudPos[i].vx = (hash2(i, 1) * 15) - 0;
        cloudPos[i].vz = (hash2(i, 2) * 15);
        cloudPos[i].vy = -7000 - (hash2(i, 3) & 1023) * 2;
        cloudSize[i] = 5000 + (hash2(i, 4) & 2047) * 2;
    }

    /* Ringe: Position ueber dem Gelaende, Ausrichtung entlang des Kurses */
    for (i = 0; i < NRINGS; i++) {
        ringPos[i].vx = ringDef[i][0] * CELL;
        ringPos[i].vz = ringDef[i][1] * CELL;
        ringPos[i].vy = -(ground_at(ringPos[i].vx, ringPos[i].vz) + ringDef[i][2]);
    }
    for (i = 0; i < NRINGS; i++) {
        const VECTOR *a0 = &ringPos[(i + NRINGS - 1) % NRINGS], *a1 = &ringPos[(i + 1) % NRINGS];
        ringYaw[i] = r3d_atan2(a1->vx - a0->vx, a1->vz - a0->vz);
    }
}

/* ================================================================== Flugphysik */

/* rollIn/pitchIn: -4096..4096, thrIn: -1/0/1 */
static void plane_fly(Plane *p, int rollIn, int pitchIn, int thrIn)
{
    int target, sy, cy, sx, cx;

    /* Rollen: Eingabe = gewuenschte Schraeglage, ohne Eingabe zurueck in die Waagerechte */
    target = (rollIn * MAX_BANK) >> 12;
    p->roll += clampi(target - p->roll, -28, 28);
    /* Nicken */
    p->pitch = clampi(p->pitch + ((pitchIn * 16) >> 12), -MAX_PITCH, MAX_PITCH);
    if (-(p->y >> 4) > CEILING && p->pitch > 0) p->pitch -= 24;     /* Gipfelhoehe */
    /* Schraeglage lenkt: der Auftrieb zeigt zur Seite */
    p->yaw = (p->yaw + ((isin(p->roll) * 22) >> 12)) & 4095;

    /* Gas, im Sturzflug schneller, im Steigflug langsamer */
    p->throttle = clampi(p->throttle + thrIn * 48, 0, 4096);
    target = MIN_SPEED + (((MAX_SPEED - MIN_SPEED) * p->throttle) >> 12);
    target -= (isin(p->pitch) * (40 << 4)) >> 12;
    p->speed += (target - p->speed) >> 6;
    if (p->speed < MIN_SPEED / 2) p->speed = MIN_SPEED / 2;

    /* vorwaerts entlang der Nase: (sin Kurs * cos Nicken, -sin Nicken, cos Kurs * cos Nicken) */
    sy = isin(p->yaw); cy = icos(p->yaw);
    sx = isin(p->pitch); cx = icos(p->pitch);
    p->x += (((sy * cx) >> 12) * p->speed) >> 12;
    p->y -= (sx * p->speed) >> 12;
    p->z += (((cy * cx) >> 12) * p->speed) >> 12;
}

/* Autopilot (Titel-Demo): Kurs und Hoehe auf einen Zielpunkt ausrichten */
static void autopilot(const Plane *p, const VECTOR *t, int *rollIn, int *pitchIn)
{
    long dx = (t->vx - (p->x >> 4)) >> 4, dz = (t->vz - (p->z >> 4)) >> 4;
    long dy = ((p->y >> 4) - t->vy) >> 4;              /* > 0: Ziel liegt hoeher */
    long dist = SquareRoot0(dx * dx + dz * dz);
    long px = p->x >> 4, pz = p->z >> 4, alt = -(p->y >> 4);
    int turn = r3d_angle_diff(r3d_atan2(dx, dz), p->yaw);
    int climb = clampi(r3d_angle_diff(r3d_atan2(dy, dist), 0), -500, 500);
    int k, safe = 0;
    /* Gelaende voraus pruefen: zu niedrig -> steigen */
    for (k = 1; k <= 3; k++) {
        int g = ground_at(px + ((isin(p->yaw) * 2000 * k) >> 12), pz + ((icos(p->yaw) * 2000 * k) >> 12));
        if (g > safe) safe = g;
    }
    if (alt < safe + 900) climb = 500;
    *rollIn = clampi(turn * 10, -4096, 4096);
    *pitchIn = clampi((climb - p->pitch) * 24, -4096, 4096);
}

/* Abstand vor (-) bzw. hinter (+) der Ebene von Ring r */
static int ring_side(int r)
{
    long dx = (plane.x >> 4) - ringPos[r].vx, dz = (plane.z >> 4) - ringPos[r].vz;
    return (dx * isin(ringYaw[r]) + dz * icos(ringYaw[r])) >> 12;
}

/* Ebene gekreuzt - auch innerhalb des Rings? */
static int ring_passed(int r, int before, int after)
{
    long dx, dy, dz, lat;
    if ((before < 0) == (after < 0)) return 0;
    if (before > 2000 || before < -2000) return 0;         /* Sprung (Neustart) */
    dx = (plane.x >> 4) - ringPos[r].vx;
    dy = (plane.y >> 4) - ringPos[r].vy;
    dz = (plane.z >> 4) - ringPos[r].vz;
    lat = (dx * icos(ringYaw[r]) - dz * isin(ringYaw[r])) >> 12;
    if (lat > 600 || lat < -600 || dy > 600 || dy < -600) return 0;
    return lat * lat + dy * dy < 560 * 560;
}

/* vor Ring r starten (r = 0: Start, sonst nach einem Absturz) */
static void place_plane(int r)
{
    int yaw = ringYaw[r], back = r == 0 ? 9000 : 5000;
    plane.yaw = yaw;
    plane.pitch = plane.roll = 0;
    plane.x = (ringPos[r].vx - ((isin(yaw) * back) >> 12)) << 4;
    plane.z = (ringPos[r].vz - ((icos(yaw) * back) >> 12)) << 4;
    plane.y = (long)ringPos[r].vy << 4;
    {   /* nicht im Berg starten */
        int g = ground_at(plane.x >> 4, plane.z >> 4) + 900;
        if (-(plane.y >> 4) < g) plane.y = (long)-g << 4;
    }
    plane.throttle = 2048;
    plane.speed = MIN_SPEED + (MAX_SPEED - MIN_SPEED) / 2;
    camYaw = yaw;
    camPitch = camRoll = 0;
    ringSide = ring_side(r);
}

static void set_state(int s)
{
    state = s;
    stateTime = 0;
}

static void start_flight(void)
{
    nextRing = 0;
    flyTime = 0;
    place_plane(0);
    sound_fx(&sndGo, 0x3fff);
    sound_play(&sndEngine, VOICE_ENGINE, 0x1800);
    set_state(ST_FLY);
}

/* ================================================================== Ablauf */

static void update(void)
{
    int rollIn = 0, pitchIn = 0, thr = 0, side, alt;

    stateTime++;
    switch (state) {
    case ST_TITLE:
        autopilot(&plane, &ringPos[nextRing], &rollIn, &pitchIn);
        plane_fly(&plane, rollIn, pitchIn, 0);
        side = ring_side(nextRing);
        if (ring_passed(nextRing, ringSide, side)) {
            nextRing = (nextRing + 1) % NRINGS;
            side = ring_side(nextRing);
        }
        ringSide = side;
        if (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown)) start_flight();
        break;

    case ST_FLY:
        if (pad_pressed(0, PADstart)) {
            sound_stop(VOICE_ENGINE);
            set_state(ST_PAUSE);
            break;
        }
        if (pad_held(0, PADLleft)) rollIn = -4096;
        if (pad_held(0, PADLright)) rollIn = 4096;
        if (pad_held(0, PADLup)) pitchIn = INVERT_Y ? -4096 : 4096;
        if (pad_held(0, PADLdown)) pitchIn = INVERT_Y ? 4096 : -4096;
        if (pad_held(0, PADRdown)) thr = 1;
        if (pad_held(0, PADRleft)) thr = -1;
        plane_fly(&plane, rollIn, pitchIn, thr);
        flyTime++;

        side = ring_side(nextRing);
        if (ring_passed(nextRing, ringSide, side)) {
            nextRing++;
            if (nextRing == NRINGS) {
                sound_fx(&sndDone, 0x3fff);
                sound_stop(VOICE_ENGINE);
                if (!bestTime || flyTime < bestTime) bestTime = flyTime;
                set_state(ST_DONE);
                break;
            }
            sound_fx(&sndRing, 0x3fff);
            side = ring_side(nextRing);
        }
        ringSide = side;

        alt = -(plane.y >> 4);
        if (alt < ground_at(plane.x >> 4, plane.z >> 4) + 40) {   /* Boden oder Wasser beruehrt */
            crashPos.vx = plane.x >> 4;
            crashPos.vy = (plane.y >> 4) - 150;
            crashPos.vz = plane.z >> 4;
            sound_fx(&sndCrash, 0x3fff);
            sound_stop(VOICE_ENGINE);
            set_state(ST_CRASH);
        }
        break;

    case ST_PAUSE:
        if (pad_pressed(0, PADstart)) {
            sound_play(&sndEngine, VOICE_ENGINE, 0x1800);
            set_state(ST_FLY);
        } else if (pad_pressed(0, PADselect)) {
            set_state(ST_TITLE);
        }
        break;

    case ST_CRASH:
        flyTime++;                                    /* die Uhr laeuft weiter */
        if (stateTime > 120) {
            place_plane(nextRing);                    /* vor dem naechsten Ring weiter */
            sound_play(&sndEngine, VOICE_ENGINE, 0x1800);
            set_state(ST_FLY);
        }
        break;

    case ST_DONE:
        autopilot(&plane, &ringPos[0], &rollIn, &pitchIn);   /* Ehrenrunde mit Autopilot */
        plane_fly(&plane, rollIn, pitchIn, 0);
        if (stateTime > 60 && (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown))) start_flight();
        break;
    }
}

/* ================================================================== Zeichnen */

static void camera(void)
{
    MATRIX m;
    SVECTOR rot;
    VECTOR eye;
    long px = plane.x >> 4, py = plane.y >> 4, pz = plane.z >> 4;
    int g, back = 1150, up = 260;

    if (state == ST_CRASH) {                          /* nach dem Absturz zurueckfahren */
        back += stateTime * 10;
        up += stateTime * 4;
    } else {                                          /* weich folgen, Rollen nur zum Teil */
        camYaw = (camYaw + r3d_angle_diff(plane.yaw, camYaw) / 6) & 4095;
        camPitch += ((plane.pitch * 3) / 4 - camPitch) / 6;
        camRoll += ((plane.roll * 2) / 3 - camRoll) / 6;
    }
    rot.vx = camPitch - 60;                           /* etwas nach unten schauen */
    rot.vy = camYaw;
    rot.vz = camRoll;
    r3d_rot_matrix(&rot, &m);
    /* hinter und ueber dem Flugzeug: - vorne * back + oben * up (vorne = Spalte 2, oben = -Spalte 1) */
    eye.vx = px - ((m.m[0][2] * back) >> 12) - ((m.m[0][1] * up) >> 12);
    eye.vy = py - ((m.m[1][2] * back) >> 12) - ((m.m[1][1] * up) >> 12);
    eye.vz = pz - ((m.m[2][2] * back) >> 12) - ((m.m[2][1] * up) >> 12);
    g = ground_at(eye.vx, eye.vz) + 120;
    if (-eye.vy < g) eye.vy = -g;                     /* Kamera nicht unter den Boden */
    r3d_camera(&eye, &rot);
}

static void draw_world(void)
{
    static const SVECTOR none = {0, 0, 0};
    MATRIX mPlane, mLocal, mProp;
    VECTOR pos, shadow;
    SVECTOR rot;
    int i, alt, ground;

    r3d_horizon(SKY, SEA);
    for (i = 0; i < chunkCount; i++) r3d_draw_lod(&chunkLod[i], &chunkPos[i], &none);
    for (i = 0; i < NCLOUDS; i++) r3d_billboard(&cloudTex, &cloudPos[i], cloudSize[i], 128, 128, 128);

    /* Ringe: der naechste dreht sich */
    for (i = (state == ST_FLY || state == ST_CRASH || state == ST_PAUSE) ? nextRing : 0; i < NRINGS; i++) {
        if (state == ST_DONE) break;
        rot.vx = 0;
        rot.vy = ringYaw[i];
        rot.vz = (i == nextRing) ? (VSync(-1) * 12) & 4095 : 0;
        r3d_draw_mesh(&meshRing, &ringPos[i], &rot);
    }

    if (state == ST_CRASH) {
        /* Explosion: die weisse Wolkentextur, eingefaerbt (128 = unveraendert, 255 = doppelt hell),
           waechst und wird von Feuer zu Rauch */
        int t = stateTime > 120 ? 120 : stateTime;
        VECTOR smoke = crashPos;
        smoke.vy -= t * 6;
        r3d_billboard(&cloudTex, &smoke, 300 + t * 8, 100 - t / 3, 100 - t / 3, 100 - t / 3);
        if (t < 60) r3d_billboard(&cloudTex, &crashPos, 200 + t * 10, 255, 200 - t * 2, 90 - t);
        return;                                       /* Flugzeug ist weg */
    }
    pos.vx = plane.x >> 4;
    pos.vy = plane.y >> 4;
    pos.vz = plane.z >> 4;
    rot.vx = plane.pitch;
    rot.vy = plane.yaw;
    rot.vz = plane.roll;
    r3d_object_matrix(&mPlane, &pos, &rot);
    r3d_draw_mesh_matrix(&meshPlane, 0, &mPlane);

    /* Propeller: eigene Drehung um die Laengsachse, dann mit der Flugzeugmatrix verketten */
    pos.vx = 0; pos.vy = 0; pos.vz = PROP_Z;
    rot.vx = 0; rot.vy = 0; rot.vz = propAngle;
    r3d_object_matrix(&mLocal, &pos, &rot);
    r3d_matrix_compose(&mPlane, &mLocal, &mProp);
    r3d_draw_mesh_matrix(&meshProp, 0, &mProp);

    /* Schatten: je hoeher, desto blasser */
    ground = ground_at(plane.x >> 4, plane.z >> 4);
    alt = -(plane.y >> 4) - ground;
    if (alt < 3000) {
        shadow.vx = plane.x >> 4;
        shadow.vy = -ground;
        shadow.vz = plane.z >> 4;
        r3d_shadow(&shadow, 300, 90 - alt * 90 / 3000);
    }
}

static void print_time(int stream, const char *label, int frames)
{
    int s = frames / 60, h = ((frames % 60) * 100) / 60;
    /* FntPrint kennt kein %02d: fuehrende Nullen selbst ausgeben */
    FntPrint(stream, "%s%d:%d%d.%d%d\n", label, s / 60, (s % 60) / 10, s % 10, h / 10, h % 10);
}

static void draw_hud(void)
{
    int kmh = (plane.speed * 27) / 200;              /* (Einheiten/Frame * 16) -> km/h */
    int alt = -(plane.y >> 4) / 100;                  /* Meter ueber dem Meer */

#ifdef DEBUG
    /* nur im Debug-Build: gezeichnete/gepruefte Flaechen, CPU-Zeit in Bildzeilen (263 = ein
       ganzes Bild bei NTSC), VBlanks pro Bild (1 = 60 fps, 2 = 30 fps) */
    FntPrint(infoStream, "%d/%d FL %d ZL %d VB\n", r3d_faces_drawn(), r3d_faces_tested(), cpuLines, frameSteps);
#endif
    if (state == ST_TITLE) {
        FntPrint(msgStream, "     PS1 FLIEGER\n\n    START DRUECKEN\n\n\n KREUZ  KURVE/STEIGEN\n X/[]  GAS\n");
        hud_panel(76, 70, 168, 76, 2);
        return;
    }
    FntPrint(infoStream, "RINGE %d/%d\n", nextRing, NRINGS);
    print_time(infoStream, "ZEIT  ", flyTime);
    if (bestTime) print_time(infoStream, "BESTE ", bestTime);

    /* Pfeil zum naechsten Ring (oben = geradeaus) und Entfernung in Metern */
    if (nextRing < NRINGS && state != ST_DONE) {
        long dx = ringPos[nextRing].vx - (plane.x >> 4), dz = ringPos[nextRing].vz - (plane.z >> 4);
        int dir = r3d_angle_diff(r3d_atan2(dx, dz), plane.yaw) & 4095;
        VECTOR p;
        p.vx = plane.x >> 4; p.vy = plane.y >> 4; p.vz = plane.z >> 4;
        hud_arrow(160, 30, 14, dir, 255, 220, 40, 1);
        hud_number(182, 23, r3d_distance(&p, &ringPos[nextRing]) / 100, 3, 255, 220, 40, 1);
    }

    hud_gauge(268, 196, 38, kmh, 260, 220, 2);
    hud_number(252, 208, kmh, 3, 255, 255, 255, 1);
    FntPrint(altStream, "HOEHE M\n");
    hud_number(20, 212, alt, 3, 160, 255, 160, 1);
    hud_panel(14, 196, 62, 34, 2);

    if (state == ST_FLY) {
        int above = -(plane.y >> 4) - ground_at(plane.x >> 4, plane.z >> 4);
        if (above < 500 && plane.pitch <= 0 && (stateTime & 16)) FntPrint(msgStream, "\n\n     HOCHZIEHEN!\n");
        else if (stateTime < 90 && nextRing == 0) FntPrint(msgStream, "\n\n   FLIEG DURCH DIE\n   GOLDENEN RINGE!\n");
    } else if (state == ST_PAUSE) {
        FntPrint(msgStream, "\n        PAUSE\n\n    START WEITER\n    SELECT ENDE\n");
        hud_panel(92, 70, 136, 50, 2);
    } else if (state == ST_CRASH) {
        FntPrint(msgStream, "\n\n     ABGESTUERZT!\n");
    } else if (state == ST_DONE) {
        FntPrint(msgStream, "\n   ALLE RINGE!\n\n");
        print_time(msgStream, "   ZEIT  ", flyTime);
        print_time(msgStream, "   BESTE ", bestTime);
        FntPrint(msgStream, "\n    START NOCHMAL\n");
        hud_panel(92, 70, 136, 70, 2);
    }
}

/* ================================================================== main */

int main(void)
{
    int i, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();

    gfx_load_tim(ASSET_TERRAIN_TEX, &terrainTex);
    gfx_load_tim(ASSET_CLOUD_TEX, &cloudTex);
    mesh_load(&meshPlane, ASSET_PLANE);
    mesh_load(&meshProp, ASSET_PROP);
    mesh_load(&meshRing, ASSET_RING);
    sound_load_vag((u_char *)ASSET_ENGINE, &sndEngine);
    sound_load_vag((u_char *)ASSET_RING_SND, &sndRing);
    sound_load_vag((u_char *)ASSET_CRASH, &sndCrash);
    sound_load_vag((u_char *)ASSET_GO, &sndGo);
    sound_load_vag((u_char *)ASSET_DONE, &sndDone);

    build_terrain();
    r3d_set_fog(FOG_NEAR, FOG_FAR, HAZE);
    r3d_set_draw_distance(FOG_FAR + 500);
    r3d_set_lod(LOD_DIST);
    r3d_set_ground_level(0);                          /* Meeresspiegel fuer den Horizont-Boden */
    infoStream = gfx_text_open(16, 12, 136, 40);
    msgStream = gfx_text_open(72, 72, 184, 72);
    altStream = gfx_text_open(18, 199, 64, 10);

    place_plane(0);                                   /* Titel-Demo: Autopilot fliegt die Ringe */

    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60, 30 oder 20 fps */
        steps = frameSteps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            propAngle = (propAngle + 300 + (plane.speed >> 3)) & 4095;
            /* erneut lesen: "gerade gedrueckt" gilt so nur im ersten Tick dieses Frames */
            if (i + 1 < steps) pad_update();
        }
        if (state == ST_FLY) sound_set_speed(VOICE_ENGINE, &sndEngine, 2000 + plane.speed * 2);

        camera();
        draw_world();
        draw_hud();
        cpuLines = VSync(1);                          /* Bildzeilen seit dem letzten VBlank */
        gfx_frame_end();
    }
    return 0;
}
