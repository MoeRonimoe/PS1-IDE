/*
 * 3D-Rennspiel - Vorlage der PS1 IDE
 *
 * Steuerung:  X = Gas, Quadrat = Bremse/Rueckwaerts, Steuerkreuz = Lenken,
 *             START = Pause, Dreieck = Kamera wechseln
 *
 * Was hier gezeigt wird:
 *   - Strecke per Code erzeugt (Catmull-Rom-Spline), in Abschnitte (Meshes) geteilt,
 *     damit die Teile hinter der Kamera gar nicht erst transformiert werden
 *   - Textur-Atlas (Fahrbahn, Gras, Startlinie) in einer TIM
 *   - LOD wie in Spyro: ab LOD_DIST werden Flaechen untexturiert gezeichnet und laufen
 *     in den Nebel; Baeume haben zusaetzlich ein einfaches Modell fuer die Ferne
 *   - Autos aus OBJ-Dateien (assets/), KI folgt der Ideallinie und bremst vor Kurven
 *   - Tacho, Minikarte, Rundenzeiten, Motorsound mit Drehzahl (Tonhoehe)
 *
 * Einheiten: 100 = 1 Meter. y zeigt nach UNTEN (Boden = 0, oben ist negativ).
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

/* ------------------------------------------------------------------ Strecke */

#define SEGS       156                 /* Abschnitte der ganzen Runde               */
#define PER_SPAN   12                  /* Abschnitte zwischen zwei Kontrollpunkten   */
#define CHUNK      12                  /* Abschnitte pro Mesh                        */
#define NCHUNK     (SEGS / CHUNK)
#define COLS       5                   /* Gras | Fahrbahn | Mitte | Fahrbahn | Gras   */
#define ROAD_HALF  450                 /* halbe Fahrbahnbreite                       */
#define VERGE      700                 /* Grasstreifen neben der Fahrbahn            */
#define WALL       (ROAD_HALF + VERGE + 200)
#define LAPS       3

#define FOG_NEAR   2600
#define FOG_FAR    6200
#define LOD_DIST   3000
#define SKY        70, 120, 200
#define HAZE       170, 190, 215
#define GROUND     85, 150, 58

/* Kontrollpunkte der Strecke (x, z). Einfach verschieben fuer eine neue Strecke! */
static const short ctrl[SEGS / PER_SPAN][2] = {
    {    0, -6000}, { 4500, -6500}, { 8000, -4000}, { 8500,     0}, { 6000,  2500},
    { 7000,  6000}, { 3000,  8000}, {-1500,  6000}, {-4500,  8000}, {-8000,  5000},
    {-7500,     0}, {-8000, -4000}, {-4500, -6500}
};
static const short offsets[COLS] = { -(ROAD_HALF + VERGE), -ROAD_HALF, 0, ROAD_HALF, ROAD_HALF + VERGE };

static VECTOR  center[SEGS];           /* Mittellinie                        */
static short   dirX[SEGS], dirZ[SEGS]; /* Fahrtrichtung (4096 = Laenge 1)     */
static short   segYaw[SEGS];           /* Fahrtrichtung als Winkel           */
static SVECTOR trackVerts[NCHUNK][(CHUNK + 1) * COLS];
static PsmFace trackFaces[NCHUNK][CHUNK * (COLS - 1)];
static Mesh    trackMesh[NCHUNK];
static VECTOR  chunkPos[NCHUNK];

#define MAX_TREES 40
static VECTOR  treePos[MAX_TREES];
static MeshLod treeLod[MAX_TREES];
static int     treeCount;
#define MAX_CONES 8
static VECTOR  conePos[MAX_CONES];
static int     coneCount;

/* ------------------------------------------------------------------ Assets */

static GfxTexture trackTex;
static Mesh meshCar[3], meshTree, meshTreeLow, meshCone;
static SoundSample sndEngine, sndBeep, sndGo, sndBump, sndLap;
#define VOICE_ENGINE SOUND_FX_VOICES   /* eigene Stimme fuer den Endlos-Motorsound */

/* ------------------------------------------------------------------ Autos */

#define MAX_SPEED  (64 << 8)           /* Einheiten pro Frame, 8 Bit Nachkomma */
#define GRASS_MAX  (24 << 8)

typedef struct {
    long x, z;              /* Position * 256 */
    int  yaw;               /* Fahrtrichtung  */
    int  speed;             /* * 256          */
    int  seg;               /* naechster Streckenabschnitt */
    int  progress;          /* zurueckgelegte Abschnitte seit dem Start */
    int  lane;              /* KI: seitlicher Versatz der Ideallinie */
    int  topSpeed;          /* KI: Hoechstgeschwindigkeit */
    int  finished;          /* Zielzeit in Frames, 0 = faehrt noch */
    const Mesh *mesh;
} Car;

#define NCARS 3
static Car cars[NCARS];      /* cars[0] = Spieler */

/* ------------------------------------------------------------------ Spielzustand */

enum { ST_TITLE, ST_COUNTDOWN, ST_RACE, ST_PAUSE, ST_FINISH };
static int state = ST_TITLE;
static int stateTime;        /* Frames seit dem letzten Zustandswechsel */
static int raceTime, lapStart, bestLap, lastLap;
static int camMode, camYaw;
static int infoStream, msgStream;

/* ================================================================== Strecke bauen */

/* Catmull-Rom-Spline durch p1..p2, t = 0..4096 */
static int spline(int p0, int p1, int p2, int p3, int t)
{
    int t2 = (t * t) >> 12, t3 = (t2 * t) >> 12;
    return (2 * p1 * 4096 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
            (3 * p1 - p0 - 3 * p2 + p3) * t3) >> 13;
}

static int near_track(long x, long z, int dist)
{
    int i;
    for (i = 0; i < SEGS; i++) {
        long dx = x - center[i].vx, dz = z - center[i].vz;
        if (dx > -dist && dx < dist && dz > -dist && dz < dist && dx * dx + dz * dz < (long)dist * dist) return 1;
    }
    return 0;
}

static void build_track(void)
{
    int i, c, k, r, n = SEGS / PER_SPAN;

    for (i = 0; i < SEGS; i++) {
        int s = i / PER_SPAN, t = ((i % PER_SPAN) << 12) / PER_SPAN;
        const short *p0 = ctrl[(s + n - 1) % n], *p1 = ctrl[s], *p2 = ctrl[(s + 1) % n], *p3 = ctrl[(s + 2) % n];
        center[i].vx = spline(p0[0], p1[0], p2[0], p3[0], t);
        center[i].vy = 0;
        center[i].vz = spline(p0[1], p1[1], p2[1], p3[1], t);
    }
    for (i = 0; i < SEGS; i++) {
        const VECTOR *a = &center[(i + SEGS - 1) % SEGS], *b = &center[(i + 1) % SEGS];
        long dx = b->vx - a->vx, dz = b->vz - a->vz, len = SquareRoot0(dx * dx + dz * dz);
        if (len == 0) len = 1;
        dirX[i] = (dx << 12) / len;
        dirZ[i] = (dz << 12) / len;
        segYaw[i] = r3d_atan2(dx, dz);
    }

    /* Meshes: je CHUNK Abschnitte, Vertices relativ zur Mitte des Stuecks */
    for (c = 0; c < NCHUNK; c++) {
        SVECTOR *v = trackVerts[c];
        PsmFace *f = trackFaces[c];
        int first = c * CHUNK, nf = 0;
        chunkPos[c] = center[(first + CHUNK / 2) % SEGS];
        for (r = 0; r <= CHUNK; r++) {
            int s = (first + r) % SEGS;
            for (k = 0; k < COLS; k++) {
                /* rechts von der Fahrtrichtung (dx, dz) liegt (dz, -dx) */
                v[r * COLS + k].vx = center[s].vx + ((dirZ[s] * offsets[k]) >> 12) - chunkPos[c].vx;
                v[r * COLS + k].vy = 0;
                v[r * COLS + k].vz = center[s].vz - ((dirX[s] * offsets[k]) >> 12) - chunkPos[c].vz;
            }
        }
        for (r = 0; r < CHUNK; r++) {
            int seg = first + r, vb = (seg == 0) ? 64 : 0;     /* Startlinie: karierte Fahrbahn */
            int nearRow = r * COLS, farRow = (r + 1) * COLS;
            for (k = 0; k < COLS - 1; k++) {
                PsmFace *q = &f[nf++];
                /* von oben gesehen: oben = weiter vorne auf der Strecke, links = k */
                mesh_quad(q, farRow + k, farRow + k + 1, nearRow + k, nearRow + k + 1, 128, 128, 128);
                if (k == 0 || k == 3)                          /* Gras (Atlas u 64..127) */
                    mesh_face_uv(q, 64, 0, 127, 0, 64, 63, 127, 63, 78, 140, 56);
                else if (k == 1)                               /* Randstein links -> Mitte */
                    mesh_face_uv(q, 0, vb, 63, vb, 0, vb + 63, 63, vb + 63, 92, 92, 96);
                else                                           /* Mitte -> Randstein rechts */
                    mesh_face_uv(q, 63, vb, 0, vb, 63, vb + 63, 0, vb + 63, 92, 92, 96);
            }
        }
        mesh_init(&trackMesh[c], v, (CHUNK + 1) * COLS, f, nf);
        mesh_set_texture(&trackMesh[c], &trackTex);
        /* Boden nach seinem hintersten Punkt einsortieren: sonst kann ein langes
           Fahrbahnstueck ueber ein Auto gemalt werden, das hinten darauf faehrt */
        mesh_set_sort(&trackMesh[c], R3D_SORT_FAR, 0);
    }

    /* Baeume neben der Strecke (nicht auf anderen Streckenteilen), mit zwei LOD-Stufen */
    treeCount = 0;
    for (i = 0; i < SEGS && treeCount < MAX_TREES; i += 4) {
        int side = (i & 4) ? 1 : -1;
        int off = side * (WALL + 300 + (i * 97) % 900);
        long x = center[i].vx + ((dirZ[i] * off) >> 12);
        long z = center[i].vz - ((dirX[i] * off) >> 12);
        if (near_track(x, z, WALL + 150)) continue;
        treePos[treeCount].vx = x;
        treePos[treeCount].vy = 0;
        treePos[treeCount].vz = z;
        treeLod[treeCount].mesh[0] = &meshTree;     /* nah: detailliert      */
        treeLod[treeCount].mesh[1] = &meshTreeLow;  /* fern: 7 Flaechen       */
        treeLod[treeCount].mesh[2] = 0;             /* ganz fern: weglassen   */
        treeLod[treeCount].dist[0] = 2200;
        treeLod[treeCount].dist[1] = FOG_FAR;
        treeLod[treeCount].count = 3;
        treeLod[treeCount].level = 0;
        treeCount++;
    }
    /* Pylonen an der Startlinie */
    coneCount = 0;
    for (k = -1; k <= 1; k += 2) {
        for (i = 0; i < 2; i++) {
            int s = (i == 0) ? 0 : SEGS - 2, off = k * (ROAD_HALF + 80);
            conePos[coneCount].vx = center[s].vx + ((dirZ[s] * off) >> 12);
            conePos[coneCount].vy = 0;
            conePos[coneCount].vz = center[s].vz - ((dirX[s] * off) >> 12);
            coneCount++;
        }
    }
}

/* ================================================================== Fahrphysik */

static int car_lateral(const Car *c)          /* Abstand zur Mittellinie, + = rechts */
{
    long dx = (c->x >> 8) - center[c->seg].vx, dz = (c->z >> 8) - center[c->seg].vz;
    return (dx * dirZ[c->seg] - dz * dirX[c->seg]) >> 12;
}

/* naechsten Abschnitt suchen und Fortschritt zaehlen */
static void car_track(Car *c)
{
    int i, best = c->seg, delta;
    long bestD = 0x7fffffff, px = c->x >> 8, pz = c->z >> 8;
    for (i = -3; i <= 4; i++) {
        int s = (c->seg + i + SEGS) % SEGS;
        long dx = px - center[s].vx, dz = pz - center[s].vz, d;
        if (dx > 20000 || dx < -20000 || dz > 20000 || dz < -20000) continue;
        d = dx * dx + dz * dz;
        if (d < bestD) { bestD = d; best = s; }
    }
    delta = best - c->seg;
    if (delta > SEGS / 2) delta -= SEGS;
    if (delta < -SEGS / 2) delta += SEGS;
    c->progress += delta;
    c->seg = best;
}

/* steer: -4096 (links) .. 4096 (rechts), gas: 1 = Gas, -1 = Bremse, 0 = rollen */
static void car_drive(Car *c, int steer, int gas)
{
    int lat, limit, turn, absSpeed;

    lat = car_lateral(c);
    limit = (lat > ROAD_HALF + 60 || lat < -ROAD_HALF - 60) ? GRASS_MAX : c->topSpeed;

    if (gas > 0) {
        if (c->speed < limit) c->speed += ((limit - c->speed) >> 7) + 6;
    } else if (gas < 0) {
        c->speed -= 72;
        if (c->speed < -MAX_SPEED / 4) c->speed = -MAX_SPEED / 4;
    } else {
        c->speed -= c->speed >> 7;
        if (c->speed > -8 && c->speed < 8) c->speed = 0;
    }
    if (c->speed > limit) c->speed -= (c->speed - limit) >> 4;      /* Gras bremst */

    /* Lenken wirkt erst mit Fahrt, rueckwaerts umgekehrt */
    absSpeed = c->speed < 0 ? -c->speed : c->speed;
    if (absSpeed > 8192) absSpeed = 8192;
    turn = (steer * ((30 * absSpeed) >> 13)) >> 12;
    c->yaw = (c->yaw + (c->speed < 0 ? -turn : turn)) & 4095;

    c->x += (isin(c->yaw) * c->speed) >> 12;
    c->z += (icos(c->yaw) * c->speed) >> 12;
    car_track(c);

    /* unsichtbare Bande am Rand des Grasstreifens */
    lat = car_lateral(c);
    if (lat > WALL || lat < -WALL) {
        int push = lat > 0 ? lat - WALL : lat + WALL;
        c->x -= (long)((dirZ[c->seg] * push) >> 12) << 8;
        c->z += (long)((dirX[c->seg] * push) >> 12) << 8;
        c->speed -= c->speed >> 3;
    }
}

/* KI: auf einen Punkt einige Abschnitte voraus zielen, vor Kurven bremsen */
static void car_ai(Car *c)
{
    int look = (c->seg + 5) % SEGS, aim, bend, target, steer;
    long tx = center[look].vx + ((dirZ[look] * c->lane) >> 12);
    long tz = center[look].vz - ((dirX[look] * c->lane) >> 12);
    aim = r3d_atan2(tx - (c->x >> 8), tz - (c->z >> 8));
    steer = r3d_angle_diff(aim, c->yaw) * 48;
    if (steer > 4096) steer = 4096;
    if (steer < -4096) steer = -4096;

    bend = r3d_angle_diff(segYaw[(c->seg + 10) % SEGS], segYaw[c->seg]);
    if (bend < 0) bend = -bend;
    target = c->topSpeed - (c->topSpeed * bend) / 1400;
    car_drive(c, steer, c->speed < target ? 1 : (c->speed > target + 512 ? -1 : 0));
}

/* Autos schieben sich auseinander, wenn sie sich beruehren */
static void car_collisions(void)
{
    int i, j;
    for (i = 0; i < NCARS; i++) {
        for (j = i + 1; j < NCARS; j++) {
            long dx = (cars[j].x - cars[i].x) >> 8, dz = (cars[j].z - cars[i].z) >> 8, d2;
            if (dx > 400 || dx < -400 || dz > 400 || dz < -400) continue;
            d2 = dx * dx + dz * dz;
            if (d2 < 300 * 300) {
                int d = SquareRoot0(d2) + 1, push = (300 - d) * 128;
                cars[i].x -= (dx * push) / d; cars[i].z -= (dz * push) / d;
                cars[j].x += (dx * push) / d; cars[j].z += (dz * push) / d;
                cars[i].speed -= cars[i].speed >> 3;
                cars[j].speed -= cars[j].speed >> 3;
                if (i == 0 && state == ST_RACE && stateTime % 16 == 0) sound_fx(&sndBump, 0x2800);
            }
        }
    }
}

static int race_position(void)
{
    const Car *p = &cars[0];
    int i, pos = 1;
    for (i = 1; i < NCARS; i++) {
        if (p->finished) {
            if (cars[i].finished && cars[i].finished < p->finished) pos++;
        } else if (cars[i].finished || cars[i].progress > p->progress) {
            pos++;
        }
    }
    return pos;
}

/* ================================================================== Ablauf */

static void reset_race(void)
{
    static const Mesh *meshes[NCARS] = { &meshCar[0], &meshCar[1], &meshCar[2] };
    /* Startaufstellung hinter der Linie: KI vorne links/rechts, Spieler dahinter in der Mitte */
    static const short lane[NCARS] = { 0, -230, 230 };
    static const short row[NCARS] = { 5, 2, 3 };
    int i;
    for (i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        int s = SEGS - row[i];
        int off = lane[i];
        c->x = (long)(center[s].vx + ((dirZ[s] * off) >> 12)) << 8;
        c->z = (long)(center[s].vz - ((dirX[s] * off) >> 12)) << 8;
        c->yaw = segYaw[s];
        c->speed = 0;
        c->seg = s;
        c->progress = s - SEGS;                        /* Startlinie = Fortschritt 0 */
        c->lane = lane[i];
        c->topSpeed = (i == 0) ? MAX_SPEED : MAX_SPEED - (5 + i * 2) * 256;
        c->finished = 0;
        c->mesh = meshes[i];
    }
    camYaw = cars[0].yaw;
    raceTime = lapStart = 0;
    bestLap = lastLap = 0;
}

static void set_state(int s)
{
    state = s;
    stateTime = 0;
}

static int lap_of(const Car *c)
{
    return c->progress < 0 ? 0 : c->progress / SEGS;
}

/* eine Logik-Tick (1/60 s) */
static void update(void)
{
    int i, steer = 0, gas = 0;
    Car *p = &cars[0];

    stateTime++;
    switch (state) {
    case ST_TITLE:
        for (i = 0; i < NCARS; i++) car_ai(&cars[i]);   /* Demo: alle Autos fahren alleine */
        car_collisions();
        if (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown)) {
            reset_race();
            sound_fx(&sndGo, 0x3000);
            set_state(ST_COUNTDOWN);
        }
        break;

    case ST_COUNTDOWN:
        if (stateTime % 60 == 1 && stateTime < 180) sound_fx(&sndBeep, 0x3fff);
        if (stateTime >= 180) {
            sound_fx(&sndGo, 0x3fff);
            sound_play(&sndEngine, VOICE_ENGINE, 0x1c00);
            set_state(ST_RACE);
        }
        break;

    case ST_RACE:
        if (pad_held(0, PADLleft)) steer = -4096;
        if (pad_held(0, PADLright)) steer = 4096;
        if (pad_held(0, PADRdown)) gas = 1;
        else if (pad_held(0, PADRleft)) gas = -1;
        if (p->finished) { steer = 0; gas = 0; }
        car_drive(p, steer, gas);
        for (i = 1; i < NCARS; i++) {
            /* Gummiband: KI holt etwas auf, wenn sie weit zurueckliegt */
            cars[i].topSpeed = MAX_SPEED - (5 + i * 2) * 256 + (cars[i].progress < p->progress - 6 ? 1024 : 0);
            car_ai(&cars[i]);
        }
        car_collisions();
        raceTime++;

        for (i = 0; i < NCARS; i++) {                      /* Ziel erreicht? */
            if (!cars[i].finished && cars[i].progress >= LAPS * SEGS) {
                cars[i].finished = raceTime;
                if (i == 0) {
                    sound_fx(&sndLap, 0x3fff);
                    sound_stop(VOICE_ENGINE);
                    set_state(ST_FINISH);
                }
            }
        }
        if (pad_pressed(0, PADstart)) {
            sound_set_volume(VOICE_ENGINE, 0, 0);
            set_state(ST_PAUSE);
        }
        break;

    case ST_PAUSE:
        if (pad_pressed(0, PADstart)) {
            sound_set_volume(VOICE_ENGINE, 0x1c00, 0x1c00);
            state = ST_RACE;
        }
        if (pad_pressed(0, PADselect)) {
            sound_stop(VOICE_ENGINE);
            set_state(ST_TITLE);
        }
        break;

    case ST_FINISH:
        car_ai(p);                                         /* Auslaufrunde mit Autopilot */
        for (i = 1; i < NCARS; i++) {
            car_ai(&cars[i]);
            if (!cars[i].finished && cars[i].progress >= LAPS * SEGS) cars[i].finished = raceTime + stateTime;
        }
        car_collisions();
        if (stateTime > 60 && (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown))) set_state(ST_TITLE);
        break;
    }

    if (pad_pressed(0, PADRup)) camMode ^= 1;
}

/* Runden-Zeiten: wird jeden Tick aufgerufen, merkt sich die Zeit beim Ueberqueren der Linie */
static void lap_timing(void)
{
    static int lastLapNo;
    int lap = lap_of(&cars[0]);
    if (state != ST_RACE) { lastLapNo = lap; return; }
    if (lap > lastLapNo) {
        lastLap = raceTime - lapStart;
        lapStart = raceTime;
        if (bestLap == 0 || lastLap < bestLap) bestLap = lastLap;
        if (lap < LAPS) sound_fx(&sndLap, 0x3000);
    }
    lastLapNo = lap;
}

/* ================================================================== Zeichnen */

static void print_time(int stream, const char *label, int frames)
{
    int s = frames / 60, h = ((frames % 60) * 100) / 60;
    /* FntPrint kennt kein %02d: fuehrende Nullen selbst ausgeben */
    FntPrint(stream, "%s%d:%d%d.%d%d\n", label, s / 60, (s % 60) / 10, s % 10, h / 10, h % 10);
}

static void camera(void)
{
    const Car *c = &cars[0];
    VECTOR eye, at;
    long cx = c->x >> 8, cz = c->z >> 8;
    int back = camMode ? 420 : 720, height = camMode ? -170 : -280;

    if (state == ST_TITLE) {                      /* langsame Kamerafahrt um das Auto */
        camYaw = (camYaw + 6) & 4095;
        back = 900; height = -330;
    } else {
        camYaw = (camYaw + r3d_angle_diff(c->yaw, camYaw) / 8) & 4095;
    }
    eye.vx = cx - ((isin(camYaw) * back) >> 12);
    eye.vz = cz - ((icos(camYaw) * back) >> 12);
    eye.vy = height;
    at.vx = cx + ((isin(camYaw) * 400) >> 12);
    at.vz = cz + ((icos(camYaw) * 400) >> 12);
    at.vy = -60;
    r3d_camera_lookat(&eye, &at);
}

static void draw_minimap(int z)
{
    int i, mx = 274, my = 52;
    for (i = 0; i < SEGS; i += 4) {
        int j = (i + 4) % SEGS;
        hud_line(mx + center[i].vx / 220, my - center[i].vz / 220, mx + center[j].vx / 220, my - center[j].vz / 220,
                 220, 220, 220, z);
    }
    for (i = NCARS - 1; i >= 0; i--) {
        int x = mx + (cars[i].x >> 8) / 220, y = my - (cars[i].z >> 8) / 220;
        static const u_char col[NCARS][3] = { {255, 40, 30}, {60, 110, 255}, {40, 220, 80} };
        gfx_rect(x - 2, y - 2, 4, 4, col[i][0], col[i][1], col[i][2], z);
    }
    hud_panel(mx - 44, my - 44, 88, 88, z + 1);
}

static void draw_world(void)
{
    int i;
    SVECTOR none = {0, 0, 0};

    r3d_horizon(SKY, GROUND);
    for (i = 0; i < NCHUNK; i++) r3d_draw_mesh(&trackMesh[i], &chunkPos[i], &none);
    for (i = 0; i < treeCount; i++) {
        SVECTOR r = {0, 0, 0};
        r.vy = i * 700;                                /* jeder Baum etwas anders gedreht */
        r3d_draw_lod(&treeLod[i], &treePos[i], &r);
    }
    for (i = 0; i < coneCount; i++) r3d_draw_mesh(&meshCone, &conePos[i], &none);
    for (i = 0; i < NCARS; i++) {
        VECTOR pos;
        SVECTOR rot = {0, 0, 0};
        pos.vx = cars[i].x >> 8;
        pos.vy = 0;
        pos.vz = cars[i].z >> 8;
        rot.vy = cars[i].yaw;
        r3d_draw_mesh(cars[i].mesh, &pos, &rot);
        r3d_shadow(&pos, 210, 70);
    }
}

static void draw_hud(void)
{
    const Car *p = &cars[0];
    int kmh = (p->speed < 0 ? -p->speed : p->speed) * 216 / (100 << 8);   /* Einheiten/Frame -> km/h */
    int lap = lap_of(p) + 1;

    if (state == ST_TITLE) {
        FntPrint(msgStream, "      PS1 RACER\n\n    START DRUECKEN\n\n\n  X  GAS   [] BREMSE\n\n  /\\ KAMERA\n");
        hud_panel(76, 70, 168, 76, 2);
        return;
    }
    if (lap > LAPS) lap = LAPS;
    FntPrint(infoStream, "RUNDE %d/%d  PLATZ %d/%d\n", lap, LAPS, race_position(), NCARS);
    print_time(infoStream, "ZEIT  ", raceTime);
    if (bestLap) print_time(infoStream, "BESTE ", bestLap);

    hud_gauge(268, 196, 38, kmh, 160, 130, 2);
    hud_number(252, 208, kmh, 3, 255, 255, 255, 1);
    draw_minimap(3);

    if (state == ST_COUNTDOWN) {
        hud_number(149, 92, 3 - stateTime / 60, 1, 255, 220, 40, 1);
        hud_panel(140, 86, 30, 26, 2);
    } else if (state == ST_RACE && stateTime < 60) FntPrint(msgStream, "\n\n         LOS!\n");
    else if (state == ST_PAUSE) {
        FntPrint(msgStream, "\n        PAUSE\n\n    START WEITER\n    SELECT ENDE\n");
        hud_panel(92, 70, 136, 50, 2);
    } else if (state == ST_FINISH) {
        hud_panel(92, 70, 136, 62, 2);
        FntPrint(msgStream, "\n        ZIEL!\n\n       PLATZ %d\n", race_position());
        print_time(msgStream, "     ", p->finished);
        FntPrint(msgStream, "\n    START DRUECKEN\n");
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

    gfx_load_tim(ASSET_TRACK_TEX, &trackTex);
    mesh_load(&meshCar[0], ASSET_CAR_RED);
    mesh_load(&meshCar[1], ASSET_CAR_BLUE);
    mesh_load(&meshCar[2], ASSET_CAR_GREEN);
    mesh_load(&meshTree, ASSET_TREE);
    mesh_load(&meshTreeLow, ASSET_TREE_LOW);
    mesh_load(&meshCone, ASSET_CONE);
    sound_load_vag((u_char *)ASSET_ENGINE, &sndEngine);
    sound_load_vag((u_char *)ASSET_BEEP, &sndBeep);
    sound_load_vag((u_char *)ASSET_GO, &sndGo);
    sound_load_vag((u_char *)ASSET_BUMP, &sndBump);
    sound_load_vag((u_char *)ASSET_LAP, &sndLap);

    build_track();
    r3d_set_fog(FOG_NEAR, FOG_FAR, HAZE);
    r3d_set_draw_distance(FOG_FAR + 300);
    r3d_set_lod(LOD_DIST);
    infoStream = gfx_text_open(16, 12, 200, 32);
    msgStream = gfx_text_open(72, 72, 184, 72);

    reset_race();
    for (i = 0; i < NCARS; i++) cars[i].speed = MAX_SPEED / 2;   /* Demo faehrt gleich los */

    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 fps */
        steps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            lap_timing();
            /* erneut lesen: "gerade gedrueckt" gilt so nur im ersten Tick dieses Frames */
            if (i + 1 < steps) pad_update();
        }
        if (state == ST_RACE) {
            int s = cars[0].speed < 0 ? -cars[0].speed : cars[0].speed;
            sound_set_speed(VOICE_ENGINE, &sndEngine, 2600 + (s >> 3));   /* Drehzahl = Tonhoehe */
        }

        camera();
        draw_world();
        draw_hud();
        gfx_frame_end();
    }
    return 0;
}
