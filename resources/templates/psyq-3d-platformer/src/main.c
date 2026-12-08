/*
 * 3D-Jump'n'Run - Vorlage der PS1 IDE
 *
 * Steuerung:  Steuerkreuz = laufen (relativ zur Kamera), X = springen (kurz tippen =
 *             kleiner Sprung), L1/R1 = Kamera drehen, START = Pause
 *
 * Was hier gezeigt wird:
 *   - Held mit Bones (skel.h): Steh-, Lauf- und Sprungpose als Schluesselbilder;
 *     Stehen und Laufen werden je nach Tempo gemischt
 *   - Sprungphysik in Festkomma, Kollision gegen Boxen (Plattformen, Kisten);
 *     bewegliche Plattformen nehmen den Helden mit
 *   - eine OBJ-Datei als zwei Assets mit verschiedener Groesse (platform, platform_big)
 *   - Zielflagge als Vertex-Animation (8 OBJ-Dateien, weich ueberblendet)
 *   - runder Schatten unter dem Helden: ohne ihn sind Spruenge in 3D kaum einzuschaetzen
 *   - Tiefensortierung ohne Z-Buffer: Plattformen nach ihrem hintersten Punkt (mesh_set_sort)
 *   - grosse Flaechen beim Konvertieren unterteilt (Asset-Option "Flaechen unterteilen"):
 *     eine Flaeche mit einer Ecke hinter der Kamera faellt ganz weg - bei kleinen Stuecken
 *     nur die Stuecke, die ohnehin nicht im Bild sind
 *   - Kamera folgt weich und laesst sich drehen; Nebel, LOD und Himmel als Hintergrund
 *
 * Einheiten: 100 = 1 Meter. y zeigt nach UNTEN (oben ist negativ). Winkel: 4096 = 360 Grad.
 */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"

#define FOG_NEAR   2200
#define FOG_FAR    6000
#define LOD_DIST   2600
#define SKY        50, 95, 195
#define HAZE       200, 195, 230
#define DEPTH      30, 40, 95          /* Farbe des Abgrunds unter den Inseln */

/* ------------------------------------------------------------------ Held */

#define FIX         16                 /* Position und Tempo * 16 (4 Bit Nachkomma)   */
#define GRAVITY     18                 /* Schwerkraft pro Frame (* 16)                 */
#define JUMP_SPEED  (23 * FIX)         /* Absprung: knapp 2,4 m hoch                   */
#define JUMP_CUT    (8 * FIX)          /* Taste losgelassen: hoechstens noch so schnell */
#define RUN_SPEED   (11 * FIX)
#define MAX_FALL    (40 * FIX)
#define RADIUS      40                 /* Kollisionszylinder */
#define HEIGHT      190
#define FALL_Y      2600               /* tiefer gefallen = abgestuerzt */

typedef struct {
    long x, y, z;           /* Fusspunkt * FIX            */
    int  vy;                /* senkrechtes Tempo * FIX    */
    int  speed, heading;    /* Lauftempo * FIX, Laufrichtung */
    int  facing;            /* Blickrichtung des Modells  */
    int  ground;            /* Box unter den Fuessen, -1 = in der Luft */
    int  runTime;           /* Fortschritt der Laufanimation */
} Hero;

static Hero hero;
static Skeleton heroSkel;

/* Gelenke der Bones (Reihenfolge wie in hero.obj, Nummern aus assets.h) */
static const SkelBone heroBones[ASSET_HERO_BONES] = {
    { -1,                   {  0,  -75, 0} },   /* BODY:  Huefte   */
    { ASSET_HERO_BONE_BODY, {  0, -145, 0} },   /* HEAD:  Hals     */
    { ASSET_HERO_BONE_BODY, {-42, -140, 0} },   /* ARM_L: Schulter */
    { ASSET_HERO_BONE_BODY, { 42, -140, 0} },   /* ARM_R           */
    { ASSET_HERO_BONE_BODY, {-15,  -68, 0} },   /* LEG_L: Huefte   */
    { ASSET_HERO_BONE_BODY, { 15,  -68, 0} },   /* LEG_R           */
};
/* Posen: je Bone eine Drehung {x, y, z}. x > 0 schwingt Arm/Bein nach vorne. */
static const SVECTOR idleKeys[] = {
    {  0, 0, 0}, {  0, 0, 0}, { 60, 0, -70}, { 60, 0,  70}, {  0, 0, 0}, {  0, 0, 0},
    {-30, 0, 0}, { 50, 0, 0}, {-50, 0, -110}, {-50, 0, 110}, {  0, 0, 0}, {  0, 0, 0},
};
static const SVECTOR runKeys[] = {
    {-140, 0, 0}, { 80, 0, 0}, { 650, 0, -80}, {-650, 0, 80}, {-650, 0, 0}, { 650, 0, 0},
    {-140, 0, 0}, { 80, 0, 0}, {-650, 0, -80}, { 650, 0, 80}, { 650, 0, 0}, {-650, 0, 0},
};
static const SVECTOR jumpKeys[] = {
    {-100, 0, 0}, {120, 0, 0}, {1500, 0, -350}, {1500, 0, 350}, { 550, 0, 0}, {-250, 0, 0},
};
static const SkelAnim idleAnim = { ASSET_HERO_BONES, 2, 50, 1, idleKeys };
static const SkelAnim runAnim  = { ASSET_HERO_BONES, 2, 64, 1, runKeys };   /* Zeit = Weg */
static const SkelAnim jumpAnim = { ASSET_HERO_BONES, 1, 1, 0, jumpKeys };

/* ------------------------------------------------------------------ Level */

typedef struct {
    short x, y, z;          /* Mitte der Oberseite                                 */
    char  big;              /* 0 = 3 x 3 m, 1 = 6 x 6 m                            */
    char  axis;             /* Bewegung: 0 = keine, 1 = x, 2 = y (auf/ab), 3 = z   */
    short range, period;    /* Ausschlag und Dauer einer Hin- und Rueckfahrt (Frames) */
} PlatDef;

static const PlatDef platDef[] = {
    {    0,    0,    0, 1, 0,   0,   0 },   /* Start                  */
    {    0,    0,  600, 1, 0,   0,   0 },
    {  520, -140, 1100, 0, 0,   0,   0 },
    {  520, -280, 1560, 0, 0,   0,   0 },
    {    0, -280, 2050, 0, 1, 380, 300 },   /* faehrt hin und her     */
    { -560, -420, 2450, 0, 0,   0,   0 },
    { -560, -420, 3050, 1, 0,   0,   0 },   /* Kisten                 */
    {    0, -560, 3600, 0, 0,   0,   0 },
    {  540, -560, 4000, 0, 2, 260, 240 },   /* faehrt auf und ab      */
    {  540, -820, 4600, 1, 0,   0,   0 },   /* Ziel                   */
};
#define NPLAT ((int)(sizeof(platDef) / sizeof(platDef[0])))

/* Kisten: Mitte unten (eine Kiste ist 1 m gross) */
static const short crateDef[][3] = {
    { -720, -420, 3200 }, { -420, -420, 2930 }, { -420, -520, 2930 }, { -600, -420, 2860 },
};
#define NCRATE ((int)(sizeof(crateDef) / sizeof(crateDef[0])))

static const short gemDef[][3] = {
    { -150,  -80, -100 }, {  150,  -80,  150 }, {    0,  -80,  650 }, {  520, -220, 1100 },
    {  520, -360, 1560 }, {    0, -380, 2050 }, { -560, -500, 2450 }, { -760, -500, 2900 },
    { -420, -700, 2930 }, {    0, -640, 3600 }, {  540, -900, 4000 }, {  380, -900, 4500 },
};
#define NGEM ((int)(sizeof(gemDef) / sizeof(gemDef[0])))
static char gemTaken[NGEM];

static const VECTOR flagPos = { 700, -820, 4750 };

/* Kollisionsboxen (Plattformen + Kisten), jedes Frame neu */
typedef struct {
    long x, y, z;           /* Mitte der Oberseite */
    int  hw, hd, th;        /* halbe Breite/Tiefe, Dicke */
    int  dx, dy, dz;        /* Bewegung seit dem letzten Frame */
    int  moving;
} Box;
#define NBOX (NPLAT + NCRATE)
static Box boxes[NBOX];

/* ------------------------------------------------------------------ Assets */

static GfxTexture platformTex, crateTex;
static Mesh meshHero, meshPlatform, meshPlatformBig, meshCrate, meshGem, meshFlag;
static SoundSample sndJump, sndLand, sndCollect, sndGoal, sndFall;

/* ------------------------------------------------------------------ Spielzustand */

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_FALL, ST_DONE };
static int state = ST_TITLE;
static int stateTime, levelTime, playTime, bestTime;
static int gems, checkpoint;
static int camYaw, camDist = 720;
static VECTOR camAt;
static int infoStream, msgStream;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ================================================================== Level */

/* Plattformen an die Position zum Zeitpunkt t setzen */
static void update_boxes(int t)
{
    int i;
    for (i = 0; i < NPLAT; i++) {
        const PlatDef *d = &platDef[i];
        Box *b = &boxes[i];
        long x = d->x, y = d->y, z = d->z;
        if (d->axis) {
            int off = (d->range * isin((t * 4096) / d->period)) >> 12;
            if (d->axis == 1) x += off;
            else if (d->axis == 2) y += off;
            else z += off;
        }
        b->dx = x - b->x;
        b->dy = y - b->y;
        b->dz = z - b->z;
        b->x = x;
        b->y = y;
        b->z = z;
        b->hw = b->hd = d->big ? 300 : 150;
        b->th = d->big ? 120 : 60;
        b->moving = d->axis != 0;
    }
    for (i = 0; i < NCRATE; i++) {
        Box *b = &boxes[NPLAT + i];
        b->x = crateDef[i][0];
        b->y = crateDef[i][1] - 100;               /* Oberseite der Kiste */
        b->z = crateDef[i][2];
        b->hw = b->hd = 50;
        b->th = 100;
        b->dx = b->dy = b->dz = 0;
        b->moving = 0;
    }
}

/* Oberseite der hoechsten Box unter dem Punkt (x, z) ab Hoehe y, sonst 0x7fffffff */
static long ground_below(long x, long z, long y)
{
    long best = 0x7fffffff;
    int i;
    for (i = 0; i < NBOX; i++) {
        const Box *b = &boxes[i];
        if (x < b->x - b->hw || x > b->x + b->hw || z < b->z - b->hd || z > b->z + b->hd) continue;
        if (b->y >= y - 4 && b->y < best) best = b->y;
    }
    return best;
}

/* ================================================================== Held */

static void hero_spawn(int plat)
{
    hero.x = boxes[plat].x * FIX;                          /* aktuelle Lage der Plattform */
    hero.y = (boxes[plat].y - 10) * FIX;
    hero.z = (boxes[plat].z - (plat == 0 ? 150 : 0)) * FIX;
    hero.vy = 0;
    hero.speed = 0;
    hero.ground = -1;
    hero.heading = hero.facing = camYaw;
}

/* seitlich aus Boxen herausschieben (kuerzester Weg) */
static void hero_push_out(void)
{
    long px = hero.x / FIX, py = hero.y / FIX, pz = hero.z / FIX;
    int i;
    for (i = 0; i < NBOX; i++) {
        const Box *b = &boxes[i];
        long ox, oz;
        /* drueber oder drunter; faehrt die Box nach oben, darf der Fuss um ihren
           Weg eintauchen: das Landen setzt ihn danach wieder obendrauf */
        if (py <= b->y + 2 + (b->dy < 0 ? -b->dy : 0) || py - HEIGHT >= b->y + b->th) continue;
        ox = b->hw + RADIUS - (px > b->x ? px - b->x : b->x - px);
        oz = b->hd + RADIUS - (pz > b->z ? pz - b->z : b->z - pz);
        if (ox <= 0 || oz <= 0) continue;
        if (ox < oz) px += px > b->x ? ox : -ox;
        else pz += pz > b->z ? oz : -oz;
    }
    hero.x = px * FIX + (hero.x % FIX);
    hero.z = pz * FIX + (hero.z % FIX);
}

static void hero_update(int inX, int inZ, int jumpPressed, int jumpHeld)
{
    long oldFeet, feet, head;
    int i, wasAir = hero.ground < 0, fallSpeed = hero.vy;

    /* auf einer beweglichen Plattform: mitfahren */
    if (hero.ground >= 0) {
        const Box *b = &boxes[hero.ground];
        hero.x += b->dx * FIX;
        hero.y += b->dy * FIX;
        hero.z += b->dz * FIX;
    }

    /* Laufen: Richtung relativ zur Kamera */
    if (inX || inZ) {
        int want = (camYaw + r3d_atan2(inX, inZ)) & 4095;
        int turn = r3d_angle_diff(want, hero.heading);
        int rate = hero.ground >= 0 ? 400 : 120;           /* in der Luft weniger wendig */
        hero.heading = (hero.heading + clampi(turn, -rate, rate)) & 4095;
        hero.speed += hero.ground >= 0 ? 2 * FIX : FIX / 2;
        if (hero.speed > RUN_SPEED) hero.speed = RUN_SPEED;
    } else {
        hero.speed -= hero.ground >= 0 ? 3 * FIX : FIX / 4;
        if (hero.speed < 0) hero.speed = 0;
    }
    if (hero.speed) hero.facing = (hero.facing + r3d_angle_diff(hero.heading, hero.facing) / 3) & 4095;
    hero.x += (isin(hero.heading) * hero.speed) >> 12;
    hero.z += (icos(hero.heading) * hero.speed) >> 12;
    hero_push_out();

    /* Springen: kurz tippen = kleiner Sprung */
    if (jumpPressed && hero.ground >= 0) {
        hero.vy = -JUMP_SPEED;
        hero.ground = -1;
        sound_fx(&sndJump, 0x3000);
    }
    if (!jumpHeld && hero.vy < -JUMP_CUT) hero.vy = -JUMP_CUT;

    /* Schwerkraft, Landen und Kopfstoss */
    hero.vy += GRAVITY;
    if (hero.vy > MAX_FALL) hero.vy = MAX_FALL;
    oldFeet = hero.y / FIX;
    hero.y += hero.vy;
    feet = hero.y / FIX;
    head = feet - HEIGHT;
    hero.ground = -1;
    for (i = 0; i < NBOX; i++) {
        const Box *b = &boxes[i];
        long px = hero.x / FIX, pz = hero.z / FIX;
        /* etwas Kulanz an den Kanten: halber Radius */
        if (px < b->x - b->hw - RADIUS / 2 || px > b->x + b->hw + RADIUS / 2) continue;
        if (pz < b->z - b->hd - RADIUS / 2 || pz > b->z + b->hd + RADIUS / 2) continue;
        /* Landen: vorher ueber der Oberseite (bewegte Plattformen: plus ihr Weg), jetzt darauf */
        if (hero.vy >= 0 && oldFeet <= b->y + 6 + (b->dy < 0 ? -b->dy : b->dy) && feet >= b->y) {
            hero.y = (long)b->y * FIX;
            hero.vy = 0;
            hero.ground = i;
            feet = b->y;
        } else if (hero.vy < 0 && head < b->y + b->th && oldFeet - HEIGHT >= b->y + b->th) {
            hero.y = (long)(b->y + b->th + HEIGHT) * FIX;     /* Kopf an der Unterseite */
            hero.vy = 0;
        }
    }
    if (hero.ground >= 0) {
        if (wasAir && fallSpeed > 12 * FIX) sound_fx(&sndLand, 0x2c00);
        if (hero.ground < NPLAT && !boxes[hero.ground].moving) checkpoint = hero.ground;
    }

    /* Laufanimation: Fortschritt = zurueckgelegter Weg */
    hero.runTime += hero.speed / FIX;
}

static void hero_animate(void)
{
    static int air;                                        /* 0 = Boden .. 4096 = Sprungpose */
    air = clampi(air + (hero.ground < 0 ? 700 : -900), 0, 4096);
    if (air > 0) {
        /* Sprungpose weich ein- und ausblenden */
        skel_play_blend(&heroSkel, &runAnim, hero.runTime, &jumpAnim, 0, air);
    } else {
        int w = (hero.speed * 4096) / RUN_SPEED;           /* 0 = stehen .. 4096 = rennen */
        skel_play_blend(&heroSkel, &idleAnim, levelTime, &runAnim, hero.runTime, w);
    }
}

/* ================================================================== Ablauf */

static void set_state(int s)
{
    state = s;
    stateTime = 0;
}

static void start_game(void)
{
    int i;
    for (i = 0; i < NGEM; i++) gemTaken[i] = 0;
    gems = 0;
    playTime = 0;
    checkpoint = 0;
    camYaw = 0;
    hero_spawn(0);
    sound_fx(&sndGoal, 0x3000);
    set_state(ST_PLAY);
}

static void update(void)
{
    int inX = 0, inZ = 0, i;

    stateTime++;
    /* Pause vor dem Bewegen der Plattformen: sonst faehrt eine Plattform
       in diesem Frame noch los, der Held aber nicht mehr mit */
    if (state == ST_PLAY && pad_pressed(0, PADstart)) {
        set_state(ST_PAUSE);
        return;
    }
    if (state != ST_PAUSE) {
        levelTime++;
        update_boxes(levelTime);
    }

    switch (state) {
    case ST_TITLE:
        camYaw = (camYaw + 6) & 4095;                      /* Kamera kreist um den Start */
        hero.speed = 0;
        hero_update(0, 0, 0, 0);
        if (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown)) start_game();
        break;

    case ST_PLAY:
        if (pad_held(0, PADLleft)) inX = -1;
        if (pad_held(0, PADLright)) inX = 1;
        if (pad_held(0, PADLup)) inZ = 1;
        if (pad_held(0, PADLdown)) inZ = -1;
        if (pad_held(0, PADL1)) camYaw = (camYaw - 32) & 4095;
        if (pad_held(0, PADR1)) camYaw = (camYaw + 32) & 4095;
        hero_update(inX, inZ, pad_pressed(0, PADRdown), pad_held(0, PADRdown));
        playTime++;

        /* Kamera dreht sich beim Laufen langsam hinter den Helden */
        if (hero.speed > RUN_SPEED / 2 && inZ >= 0)
            camYaw = (camYaw + r3d_angle_diff(hero.heading, camYaw) / 48) & 4095;

        for (i = 0; i < NGEM; i++) {                        /* Edelsteine einsammeln */
            long dx, dy, dz;
            if (gemTaken[i]) continue;
            dx = hero.x / FIX - gemDef[i][0];
            dy = hero.y / FIX - 90 - gemDef[i][1];
            dz = hero.z / FIX - gemDef[i][2];
            if (dx * dx + dy * dy + dz * dz < 110 * 110) {
                gemTaken[i] = 1;
                gems++;
                sound_fx(&sndCollect, 0x3800);
            }
        }
        {   /* Ziel: Flagge beruehrt */
            long dx = hero.x / FIX - flagPos.vx, dz = hero.z / FIX - flagPos.vz;
            if (dx * dx + dz * dz < 140 * 140 && hero.y / FIX > flagPos.vy - 200) {
                if (!bestTime || playTime < bestTime) bestTime = playTime;
                sound_fx(&sndGoal, 0x3fff);
                set_state(ST_DONE);
            }
        }
        if (hero.y / FIX > FALL_Y) {                         /* in den Abgrund gefallen */
            sound_fx(&sndFall, 0x3000);
            set_state(ST_FALL);
        }
        break;

    case ST_PAUSE:
        if (pad_pressed(0, PADstart)) set_state(ST_PLAY);
        else if (pad_pressed(0, PADselect)) set_state(ST_TITLE);
        break;

    case ST_FALL:
        hero_update(0, 0, 0, 0);
        if (stateTime > 70) {
            hero_spawn(checkpoint);
            set_state(ST_PLAY);
        }
        break;

    case ST_DONE:
        hero.speed = 0;
        hero_update(0, 0, 0, 0);
        hero.facing = (hero.facing + 40) & 4095;           /* Jubeldrehung */
        if (stateTime > 60 && (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown))) start_game();
        break;
    }
    hero_animate();
}

/* ================================================================== Zeichnen */

static void camera(void)
{
    VECTOR eye, at;
    long hx = hero.x / FIX, hy = hero.y / FIX, hz = hero.z / FIX;

    /* Blickpunkt folgt weich; beim Fallen bleibt die Kamera oben */
    at.vx = hx;
    at.vy = (state == ST_FALL) ? camAt.vy : hy - 120;
    if (at.vy > 100) at.vy = 100;                         /* nicht in den Abgrund folgen */
    at.vz = hz;
    camAt.vx += (at.vx - camAt.vx) / 4;
    camAt.vy += (at.vy - camAt.vy) / 8;
    camAt.vz += (at.vz - camAt.vz) / 4;
    eye.vx = camAt.vx - ((isin(camYaw) * camDist) >> 12);
    eye.vy = camAt.vy - 300;
    eye.vz = camAt.vz - ((icos(camYaw) * camDist) >> 12);
    r3d_camera_lookat(&eye, &camAt);
}

static void draw_world(void)
{
    static const SVECTOR none = {0, 0, 0};
    VECTOR pos;
    SVECTOR rot = {0, 0, 0};
    long shadowY;
    int i;

    r3d_horizon(SKY, DEPTH);
    for (i = 0; i < NPLAT; i++) {
        pos.vx = boxes[i].x; pos.vy = boxes[i].y; pos.vz = boxes[i].z;
        r3d_draw_mesh(platDef[i].big ? &meshPlatformBig : &meshPlatform, &pos, &none);
    }
    for (i = 0; i < NCRATE; i++) {
        pos.vx = crateDef[i][0]; pos.vy = crateDef[i][1]; pos.vz = crateDef[i][2];
        r3d_draw_mesh(&meshCrate, &pos, &none);
    }
    /* Edelsteine drehen sich und schweben auf und ab */
    for (i = 0; i < NGEM; i++) {
        if (gemTaken[i]) continue;
        pos.vx = gemDef[i][0];
        pos.vy = gemDef[i][1] + ((isin(levelTime * 40 + i * 500) * 18) >> 12);
        pos.vz = gemDef[i][2];
        rot.vy = (levelTime * 24) & 4095;
        r3d_draw_mesh(&meshGem, &pos, &rot);
    }
    /* Zielflagge: 8 Bilder, je 8 Frames, dazwischen weich ueberblendet */
    rot.vy = 0;
    r3d_draw_mesh_anim(&meshFlag, levelTime / 8, levelTime / 8 + 1, (levelTime & 7) << 9, &flagPos, &rot);

    /* Held + Schatten auf der Box darunter */
    pos.vx = hero.x / FIX;
    pos.vy = hero.y / FIX;
    pos.vz = hero.z / FIX;
    rot.vy = hero.facing;
    skel_draw(&heroSkel, &pos, &rot);
    shadowY = ground_below(pos.vx, pos.vz, pos.vy);
    if (shadowY != 0x7fffffff) {
        int h = shadowY - pos.vy;                          /* Hoehe ueber dem Boden */
        pos.vy = shadowY;
        r3d_shadow(&pos, 60 - h / 20 > 25 ? 60 - h / 20 : 25, 110 - h / 6 > 30 ? 110 - h / 6 : 30);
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
    if (state == ST_TITLE) {
        FntPrint(msgStream, "     INSELHOPSER\n\n    START DRUECKEN\n\n\n KREUZ  LAUFEN\n X      SPRINGEN\n L1/R1  KAMERA\n");
        hud_panel(76, 70, 168, 84, 2);
        return;
    }
    FntPrint(infoStream, "EDELSTEINE %d/%d\n", gems, NGEM);
    print_time(infoStream, "ZEIT  ", playTime);
    if (bestTime) print_time(infoStream, "BESTE ", bestTime);
    hud_bar(16, 44, 100, 6, gems, NGEM, 80, 255, 120, 1);

    if (state == ST_PAUSE) {
        FntPrint(msgStream, "\n        PAUSE\n\n    START WEITER\n    SELECT ENDE\n");
        hud_panel(92, 70, 136, 50, 2);
    } else if (state == ST_FALL) {
        FntPrint(msgStream, "\n\n      HOPPLA!\n");
    } else if (state == ST_DONE) {
        FntPrint(msgStream, "\n      GESCHAFFT!\n\n  EDELSTEINE %d/%d\n", gems, NGEM);
        print_time(msgStream, "  ZEIT  ", playTime);
        FntPrint(msgStream, "\n    START NOCHMAL\n");
        hud_panel(84, 70, 152, 70, 2);
    } else if (stateTime < 120 && playTime < 120) {
        FntPrint(msgStream, "\n\n  ZUR FLAGGE LAUFEN!\n");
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

    gfx_load_tim(ASSET_PLATFORM_TEX, &platformTex);
    gfx_load_tim(ASSET_CRATE_TEX, &crateTex);
    mesh_load(&meshHero, ASSET_HERO);
    mesh_load(&meshPlatform, ASSET_PLATFORM);
    mesh_load(&meshPlatformBig, ASSET_PLATFORM_BIG);
    mesh_load(&meshCrate, ASSET_CRATE);
    mesh_load(&meshGem, ASSET_GEM);
    mesh_load(&meshFlag, ASSET_FLAG);
    mesh_set_texture(&meshPlatform, &platformTex);
    mesh_set_texture(&meshPlatformBig, &platformTex);
    mesh_set_texture(&meshCrate, &crateTex);
    /* Alles, worauf der Held stehen kann, nach dem hintersten Eckpunkt einsortieren
       (plus halbe Heldenbreite): sonst malt die grosse Oberseite ueber seine Beine,
       sobald er im hinteren Teil einer Plattform steht. Siehe r3d.h: R3D_SORT_FAR */
    mesh_set_sort(&meshPlatform, R3D_SORT_FAR, RADIUS);
    mesh_set_sort(&meshPlatformBig, R3D_SORT_FAR, RADIUS);
    mesh_set_sort(&meshCrate, R3D_SORT_FAR, RADIUS);
    skel_init(&heroSkel, &meshHero, heroBones, ASSET_HERO_BONES);
    sound_load_vag((u_char *)ASSET_JUMP, &sndJump);
    sound_load_vag((u_char *)ASSET_LAND, &sndLand);
    sound_load_vag((u_char *)ASSET_COLLECT, &sndCollect);
    sound_load_vag((u_char *)ASSET_GOAL, &sndGoal);
    sound_load_vag((u_char *)ASSET_FALL, &sndFall);

    r3d_set_fog(FOG_NEAR, FOG_FAR, HAZE);
    r3d_set_draw_distance(FOG_FAR + 500);
    r3d_set_lod(LOD_DIST);
    r3d_set_ground_level(FALL_Y);                     /* tief unten: der Abgrund */
    infoStream = gfx_text_open(16, 12, 160, 32);
    msgStream = gfx_text_open(72, 72, 184, 80);

    update_boxes(0);
    update_boxes(0);                                  /* zweimal: Bewegung seit "vorher" = 0 */
    hero_spawn(0);
    camAt.vx = 0; camAt.vy = -120; camAt.vz = 0;

    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 fps */
        steps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            /* erneut lesen: "gerade gedrueckt" gilt so nur im ersten Tick dieses Frames */
            if (i + 1 < steps) pad_update();
        }
        camera();
        draw_world();
        draw_hud();
        gfx_frame_end();
    }
    return 0;
}
