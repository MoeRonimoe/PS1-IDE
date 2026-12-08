/*
 * Survival-Horror mit festen Kameras - Vorlage der PS1 IDE
 *
 * Eine Sturmnacht im Haus des Leuchtturmwaerters: das Leuchtfeuer ist aus. Finde die
 * Ersatzsicherung und den Turmschluessel, bring die Sicherung in den Turm - und halte dir
 * die Tang-Gestalten mit der Signalpistole vom Leib.
 *
 * Steuerung ("Panzersteuerung": die Richtung haengt nicht an der Kamera)
 *   oben/unten = vor/zurueck, links/rechts = drehen, QUADRAT halten = rennen
 *   R1 halten = zielen (dreht zum naechsten Gegner), X = schiessen
 *   X = untersuchen, aufheben, Tuer oeffnen, Text weiter
 *   START = Pause mit Inventar
 *
 * Was hier gezeigt wird:
 *   - Kulisse aus Blender (blender/level.blend): je Kamera ein vorgerendertes Hintergrundbild,
 *     dazu Boden, Kamerazonen, Ausloeser, Tueren und Marken als Daten (src/level.c, stage.h)
 *   - Verdecker: Tisch, Pfosten, Treppe ... werden vor Figuren gezeichnet, die dahinter stehen
 *   - Raeume: hinter der Tuer-Blende laedt stage_load_room alle Kamerabilder von der CD
 *   - Figuren mit Bones (skel.h) in normalem 3D davor; einfache Gegner-KI
 *   - Sturm als endlos laufender Soundeffekt, Blitze und Donner
 *
 * Szene aendern: blender/level.blend in Blender oeffnen, Kamera, Moebel, Boden oder Zonen
 * verschieben, speichern und "Build > Blender-Szene > Exportieren" waehlen. Neue Marken,
 * Ausloeser und Kameras tauchen danach in src/level.h auf (LEVEL_MARK_..., LEVEL_TRIG_...).
 *
 * Einheiten: 100 = 1 Meter. y zeigt nach UNTEN. Winkel: 4096 = 360 Grad, 0 = +z, 1024 = +x.
 */
#include <sys/types.h>
#include "assets.h"
#include "level.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/stage.h"

#define FIX          16          /* Tempo in 1/16 Einheiten pro Frame */
#define WALK_SPEED   43          /* 1,6 m/s  */
#define RUN_SPEED    85          /* 3,2 m/s  */
#define BACK_SPEED   26
#define TURN_SPEED   32          /* ~170 Grad pro Sekunde */
#define AIM_TURN     22
#define RADIUS       28          /* Abstand der Figuren zu Waenden und Kanten */
#define PICK_DIST    80          /* so nah muss man an einem Gegenstand stehen */
#define SHOT_RANGE   1100
#define SHOT_CONE    170         /* ~15 Grad: so genau muss man zielen */
#define START_AMMO   3
#define STORM_VOICE  20          /* eigene Stimme fuer den Sturm (sound_fx nimmt 0..7) */

static u_long pool[LEVEL_POOL_WORDS];   /* Kamerabilder des aktuellen Raums */

/* ------------------------------------------------------------------ Figuren */

static Mesh meshKeeper, meshCreature, meshKey, meshFuse, meshAmmo;
static SoundSample sndStep, sndFlare, sndSplat, sndGrowl, sndOuch, sndDoor, sndPickup, sndThunder, sndStorm, sndPower;

/* Bones in der Reihenfolge der Gruppen in keeper.obj / creature.obj (Nummern aus assets.h) */
static const SkelBone keeperBones[ASSET_KEEPER_BONES] = {
    { -1,                     {  0,  -80, 0} },   /* BODY:  Huefte    */
    { ASSET_KEEPER_BONE_BODY, {  0, -146, 0} },   /* HEAD:  Hals      */
    { ASSET_KEEPER_BONE_BODY, {-37, -140, 0} },   /* ARM_L: Schulter  */
    { ASSET_KEEPER_BONE_BODY, { 37, -140, 0} },   /* ARM_R: haelt die Signalpistole */
    { ASSET_KEEPER_BONE_BODY, {-13,  -62, 0} },   /* LEG_L            */
    { ASSET_KEEPER_BONE_BODY, { 13,  -62, 0} },   /* LEG_R            */
};
/* Posen je Bone {x, y, z}; x > 0 schwingt nach vorne */
static const SVECTOR keeperIdle[] = {
    {  0, 0, 0}, {  0, 0, 0}, { 30, 0, -40}, { 30, 0, 40}, {0, 0, 0}, {0, 0, 0},
    {-25, 0, 0}, { 40, 0, 0}, { 10, 0, -60}, { 10, 0, 60}, {0, 0, 0}, {0, 0, 0},
};
static const SVECTOR keeperWalk[] = {
    {-60, 0, 0}, { 50, 0, 0}, {-380, 0, -40}, { 380, 0, 40}, { 480, 0, 0}, {-480, 0, 0},
    {-60, 0, 0}, { 50, 0, 0}, { 380, 0, -40}, {-380, 0, 40}, {-480, 0, 0}, { 480, 0, 0},
};
static const SVECTOR keeperAim[] = {
    { 0, 0, 0}, {-40, 0, 0}, {250, 0, -220}, {1010, 0, 0}, { 120, 0, 0}, {-120, 0, 0},
};
static const SVECTOR keeperHurt[] = {
    {200, 0, 0}, {-250, 0, 0}, {-400, 0, -300}, {-400, 0, 300}, {-200, 0, 0}, {150, 0, 0},
};
static const SkelAnim keeperIdleAnim = { ASSET_KEEPER_BONES, 2, 70, 1, keeperIdle };
static const SkelAnim keeperWalkAnim = { ASSET_KEEPER_BONES, 2, 48, 1, keeperWalk };  /* Zeit = Weg */
static const SkelAnim keeperAimAnim  = { ASSET_KEEPER_BONES, 1, 1, 0, keeperAim };
static const SkelAnim keeperHurtAnim = { ASSET_KEEPER_BONES, 1, 1, 0, keeperHurt };

static const SkelBone creatureBones[ASSET_CREATURE_BONES] = {
    { -1,                       {  0,  -80,  0} },
    { ASSET_CREATURE_BONE_BODY, {  0, -138, 15} },
    { ASSET_CREATURE_BONE_BODY, {-40, -136, 12} },
    { ASSET_CREATURE_BONE_BODY, { 40, -136, 12} },
    { ASSET_CREATURE_BONE_BODY, {-15,  -65,  0} },
    { ASSET_CREATURE_BONE_BODY, { 15,  -65,  0} },
};
static const SVECTOR creatureIdle[] = {
    {120, 0,  50}, {-80, 0, 0}, {250, 0, -60}, {200, 0, 60}, {0, 0, 0}, {0, 0, 0},
    {160, 0, -50}, {-40, 0, 0}, {180, 0, -40}, {260, 0, 40}, {0, 0, 0}, {0, 0, 0},
};
static const SVECTOR creatureWalk[] = {
    {150, 0,  70}, {-60, 0, 0}, {620, 0, -80}, {420, 0, 80}, { 320, 0, 0}, {-320, 0, 0},
    {150, 0, -70}, {-60, 0, 0}, {420, 0, -80}, {620, 0, 80}, {-320, 0, 0}, { 320, 0, 0},
};
static const SVECTOR creatureGrab[] = {
    { 20, 0, 0}, {-200, 0, 0}, {1300, 0, -150}, {1300, 0, 150}, {  0, 0, 0}, {  0, 0, 0},
    {380, 0, 0}, { -20, 0, 0}, { 500, 0,  -60}, { 500, 0,  60}, {150, 0, 0}, {-100, 0, 0},
};
static const SVECTOR creatureStun[] = {
    {-220, 0, 0}, {-300, 0, 0}, {-300, 0, -350}, {-300, 0, 350}, {150, 0, 0}, {-150, 0, 0},
};
static const SkelAnim creatureIdleAnim = { ASSET_CREATURE_BONES, 2, 80, 1, creatureIdle };
static const SkelAnim creatureWalkAnim = { ASSET_CREATURE_BONES, 2, 40, 1, creatureWalk };
static const SkelAnim creatureGrabAnim = { ASSET_CREATURE_BONES, 2, 24, 0, creatureGrab };
static const SkelAnim creatureStunAnim = { ASSET_CREATURE_BONES, 1, 1, 0, creatureStun };

typedef struct {
    VECTOR pos;
    long   fx, fz;              /* Nachkommastellen der Bewegung */
    int    yaw, speed;
    int    hp, hurt, aim, cool, fall;
    int    walk, step;          /* Animationsweg, Weg bis zum naechsten Schritt-Geraeusch */
    int    ammo, hasKey, hasFuse, doorOpen;
} Player;

enum { E_IDLE, E_CHASE, E_GRAB, E_RECOVER, E_STUN, E_DEAD };

typedef struct {
    int      mark;              /* Startpunkt (Marke aus Blender) */
    VECTOR   pos;
    long     fx, fz;
    int      yaw, hp, state, timer, walk, fall, growl;
    Skeleton skel;
} Enemy;

static Player  pl;
static Skeleton keeperSkel;
static Enemy   enemies[] = { { LEVEL_MARK_GEGNER_KAMMER }, { LEVEL_MARK_GEGNER_TURM } };
#define NENEMY ((int)(sizeof(enemies) / sizeof(enemies[0])))

/* Gegenstaende liegen an Marken aus Blender */
typedef struct { int mark; const Mesh *mesh; int taken; } Item;
enum { IT_KEY, IT_FUSE, IT_AMMO, NITEM };
static Item items[NITEM] = {
    { LEVEL_MARK_SCHLUESSEL, &meshKey },
    { LEVEL_MARK_SICHERUNG,  &meshFuse },
    { LEVEL_MARK_MUNITION,   &meshAmmo },
};

/* ------------------------------------------------------------------ Spielzustand */

enum { G_TITLE, G_PLAY, G_READ, G_PAUSE, G_DOOR, G_DEAD, G_WIN };
static int state = G_TITLE, stateTime, frame, playTime;
static const char *readText;          /* Text im Kasten unten (G_READ) */
static int toastTime;                 /* kurzer Hinweis waehrend des Spielens */
static const char *toastText;
static int doorTarget;                /* Ziel-Marke der Tuer */
static int flash, thunderIn, nextBolt;
static VECTOR shotFrom, shotTo;
static int shotTime, shotHit;
static int msgStream, infoStream, ammoStream;
static u_long seed = 12345;

static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void set_state(int s)
{
    state = s;
    stateTime = 0;
}

static void read_text(const char *t)
{
    readText = t;
    set_state(G_READ);
}

static void toast(const char *t)
{
    toastText = t;
    toastTime = 120;
}

/* Bewegung mit Nachkommastellen: speed in 1/16 Einheiten, Richtung heading */
static int body_move(VECTOR *p, long *fx, long *fz, int heading, int speed)
{
    long ax = *fx + ((isin(heading) * speed) >> 12);
    long az = *fz + ((icos(heading) * speed) >> 12);
    long dx = ax / FIX, dz = az / FIX;
    *fx = ax - dx * FIX;
    *fz = az - dz * FIX;
    if (!dx && !dz) return 0;
    return stage_move(p, dx, dz, RADIUS);
}

static int dist_xz(const VECTOR *a, const VECTOR *b)
{
    VECTOR p = *a, q = *b;
    p.vy = q.vy = 0;
    return r3d_distance(&p, &q);
}

static int angle_to(const VECTOR *from, const VECTOR *to)
{
    return r3d_atan2(to->vx - from->vx, to->vz - from->vz);
}

/* ------------------------------------------------------------------ Raeume */

static void place_at_mark(int mark)
{
    const StageMark *m = stage_mark(mark);
    pl.pos.vx = m->x; pl.pos.vy = m->y; pl.pos.vz = m->z;
    pl.fx = pl.fz = 0;
    pl.yaw = m->yaw;
    pl.speed = 0;
}

/* Raum der Marke laden (falls noetig), Held hinstellen, passende Kamera waehlen */
static void enter(int mark)
{
    int room = stage_mark(mark)->room;
    if (stage_room() != room) stage_load_room(room);
    place_at_mark(mark);
    stage_follow(&pl.pos);
}

static void new_game(void)
{
    int i;
    pl.hp = 100;
    pl.hurt = pl.aim = pl.cool = pl.fall = 0;
    pl.ammo = START_AMMO;
    pl.hasKey = pl.hasFuse = pl.doorOpen = 0;
    for (i = 0; i < NITEM; i++) items[i].taken = 0;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &enemies[i];
        const StageMark *m = stage_mark(e->mark);
        e->pos.vx = m->x; e->pos.vy = m->y; e->pos.vz = m->z;
        e->fx = e->fz = 0;
        e->yaw = m->yaw;
        e->hp = 3;
        e->state = E_IDLE;
        e->timer = e->fall = 0;
        e->growl = 120 + rnd(240);
    }
    playTime = 0;
    nextBolt = 300;
    enter(LEVEL_MARK_START);
}

/* zurueck zum Titel: alles auf Anfang (laedt den ersten Raum, falls noetig) */
static void to_title(void)
{
    new_game();
    set_state(G_TITLE);
}

/* ------------------------------------------------------------------ Held */

static Enemy *aim_target(int cone)
{
    Enemy *best = 0;
    int i, bestD = SHOT_RANGE;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &enemies[i];
        int d, a;
        if (e->state == E_DEAD || stage_mark(e->mark)->room != stage_room()) continue;
        d = dist_xz(&pl.pos, &e->pos);
        a = r3d_angle_diff(angle_to(&pl.pos, &e->pos), pl.yaw);
        if (d < bestD && a > -cone && a < cone) { best = e; bestD = d; }
    }
    return best;
}

static void shoot(void)
{
    Enemy *e;
    int i;
    if (pl.ammo == 0) {
        toast("KLICK - KEINE PATRONEN MEHR.");
        pl.cool = 30;
        return;
    }
    pl.ammo--;
    pl.cool = 45;
    sound_fx(&sndFlare, 0x3000);
    shotFrom.vx = pl.pos.vx + ((isin(pl.yaw) * 70) >> 12);
    shotFrom.vy = pl.pos.vy - 132;
    shotFrom.vz = pl.pos.vz + ((icos(pl.yaw) * 70) >> 12);
    shotTime = 10;
    e = aim_target(SHOT_CONE);
    if (e) {
        shotTo = e->pos;
        shotTo.vy -= 120;
        shotHit = 1;
        sound_fx(&sndSplat, 0x3800);
        if (--e->hp <= 0) {
            e->state = E_DEAD;
            e->fall = e->timer = 0;
        } else {
            e->state = E_STUN;
            e->timer = 50;
        }
        return;
    }
    /* daneben: die Leuchtkugel fliegt, bis der Boden darunter endet (Wand) */
    shotHit = 0;
    shotTo = shotFrom;
    for (i = 0; i < SHOT_RANGE / 50; i++) {
        long y;
        VECTOR n = shotTo;
        n.vx += (isin(pl.yaw) * 50) >> 12;
        n.vz += (icos(pl.yaw) * 50) >> 12;
        if (!stage_floor(n.vx, pl.pos.vy, n.vz, &y)) break;
        shotTo = n;
    }
}

/* X: Gegenstand aufheben, Tuer oeffnen oder Ausloeser untersuchen */
static void action(void)
{
    int i, door, trig;

    for (i = 0; i < NITEM; i++) {
        const StageMark *m = stage_mark(items[i].mark);
        VECTOR at = { m->x, m->y, m->z };
        if (items[i].taken || m->room != stage_room() || dist_xz(&pl.pos, &at) > PICK_DIST) continue;
        items[i].taken = 1;
        sound_fx(&sndPickup, 0x3000);
        if (i == IT_KEY) { pl.hasKey = 1; read_text("DU HAST DEN TURMSCHLUESSEL.\nER IST SCHWER UND KALT."); }
        if (i == IT_FUSE) { pl.hasFuse = 1; read_text("EINE ERSATZSICHERUNG.\nDAMIT LAEUFT DAS LEUCHTFEUER."); }
        if (i == IT_AMMO) { pl.ammo += 4; read_text("VIER LEUCHTPATRONEN\nFUER DIE SIGNALPISTOLE."); }
        return;
    }

    door = stage_door(&pl.pos);
    if (door >= 0) {
        if (door == LEVEL_MARK_TURM_EINGANG && !pl.doorOpen) {
            if (!pl.hasKey) { read_text("DIE TUER ZUM TURM\nIST VERSCHLOSSEN."); return; }
            pl.doorOpen = 1;
        }
        doorTarget = door;
        sound_fx(&sndDoor, 0x3400);
        set_state(G_DOOR);
        return;
    }

    trig = stage_trigger(&pl.pos);
    if (trig == LEVEL_TRIG_NOTIZ) {
        read_text("EIN NOTIZBUCH, ZITTRIGE SCHRIFT:\n"
                  "'DAS LICHT IST AUS. DIE SICHERUNG\n"
                  "LIEGT IN DER KAMMER, DER TURM-\n"
                  "SCHLUESSEL BEIM KAMIN. DRAUSSEN\n"
                  "KRATZT ETWAS AN DEN WAENDEN...'");
    } else if (trig == LEVEL_TRIG_KAMIN) {
        read_text("DIE GLUT WAERMT KAUM NOCH.");
    } else if (trig == LEVEL_TRIG_KASTEN) {
        if (pl.hasFuse) {
            sound_fx(&sndPower, 0x3fff);
            flash = 30;
            set_state(G_WIN);
        } else {
            read_text("DER SICHERUNGSKASTEN DES FEUERS.\nEINE SICHERUNG IST DURCHGEBRANNT.");
        }
    }
}

static void player_update(void)
{
    int up = pad_held(0, PADLup), down = pad_held(0, PADLdown);
    int left = pad_held(0, PADLleft), right = pad_held(0, PADLright);
    int limp = pl.hp <= 34;

    if (pl.cool) pl.cool--;
    if (pl.hurt) pl.hurt--;

    if (pad_held(0, PADR1)) {
        /* zielen: stehen bleiben, zum naechsten Gegner vor einem drehen */
        Enemy *e;
        if (pl.aim == 0) pl.speed = 0;
        if (pl.aim < 12) pl.aim++;
        e = aim_target(1200);
        if (e && !left && !right) pl.yaw = (pl.yaw + clampi(r3d_angle_diff(angle_to(&pl.pos, &e->pos), pl.yaw), -AIM_TURN, AIM_TURN)) & 4095;
        if (left) pl.yaw = (pl.yaw - AIM_TURN) & 4095;
        if (right) pl.yaw = (pl.yaw + AIM_TURN) & 4095;
        if (pl.aim >= 10 && pl.cool == 0 && pad_pressed(0, PADRdown)) shoot();
        return;
    }
    if (pl.aim) pl.aim = pl.aim > 3 ? pl.aim - 3 : 0;

    if (left) pl.yaw = (pl.yaw - TURN_SPEED) & 4095;
    if (right) pl.yaw = (pl.yaw + TURN_SPEED) & 4095;
    if (up) pl.speed = pad_held(0, PADRleft) && !limp ? RUN_SPEED : (limp ? WALK_SPEED * 3 / 4 : WALK_SPEED);
    else if (down) pl.speed = -BACK_SPEED;
    else pl.speed = 0;

    if (pl.speed) {
        int s = pl.speed > 0 ? pl.speed : -pl.speed;
        if (pl.speed > 0) body_move(&pl.pos, &pl.fx, &pl.fz, pl.yaw, pl.speed);
        else body_move(&pl.pos, &pl.fx, &pl.fz, (pl.yaw + 2048) & 4095, s);
        pl.walk += s;
        pl.step += s;
        if (pl.step > 46 * FIX) {
            pl.step = 0;
            sound_fx(&sndStep, 0x1c00);
        }
    }
    if (pad_pressed(0, PADRdown)) action();
}

static void player_animate(void)
{
    if (state == G_DEAD) {
        skel_play(&keeperSkel, &keeperHurtAnim, 0);
    } else if (pl.aim) {
        skel_play_blend(&keeperSkel, &keeperIdleAnim, frame, &keeperAimAnim, 0, pl.aim * 4096 / 12);
    } else if (pl.speed) {
        skel_play(&keeperSkel, &keeperWalkAnim, pl.walk / FIX);
    } else {
        skel_play(&keeperSkel, &keeperIdleAnim, frame);
    }
    if (pl.hurt > 40 && state != G_DEAD)
        skel_play_blend(&keeperSkel, &keeperIdleAnim, frame, &keeperHurtAnim, 0, (pl.hurt - 40) * 4096 / 20);
}

static void player_hit(Enemy *e)
{
    int away;
    if (pl.hurt || state != G_PLAY) return;
    pl.hp -= 34;
    pl.hurt = 60;
    pl.aim = 0;
    sound_fx(&sndOuch, 0x3800);
    away = angle_to(&e->pos, &pl.pos);
    stage_move(&pl.pos, (isin(away) * 45) >> 12, (icos(away) * 45) >> 12, RADIUS);
    if (pl.hp <= 0) {
        pl.hp = 0;
        set_state(G_DEAD);
    }
}

/* ------------------------------------------------------------------ Gegner */

static void enemy_update(Enemy *e)
{
    int d, want, sx, sy;
    VECTOR head;

    if (stage_mark(e->mark)->room != stage_room()) return;   /* nur im aktuellen Raum */
    d = dist_xz(&e->pos, &pl.pos);
    want = angle_to(&e->pos, &pl.pos);

    switch (e->state) {
    case E_IDLE:
        /* wird wach, wenn er im Bild ist und der Held nah genug */
        head = e->pos;
        head.vy -= 120;
        if (d < 700 && r3d_project(&head, &sx, &sy) > 0 && sx > 0 && sx < GFX_SCREEN_W && sy > 0 && sy < GFX_SCREEN_H) {
            e->state = E_CHASE;
            sound_fx(&sndGrowl, 0x3000);
        }
        break;
    case E_CHASE:
        e->yaw = (e->yaw + clampi(r3d_angle_diff(want, e->yaw), -18, 18)) & 4095;
        if (d > 70) {
            body_move(&e->pos, &e->fx, &e->fz, e->yaw, 27);
            e->walk += 27;
        }
        if (d < 95 && state == G_PLAY) {
            e->state = E_GRAB;
            e->timer = 0;
        }
        if (--e->growl <= 0) {
            e->growl = 200 + rnd(300);
            sound_fx(&sndGrowl, 0x2400);
        }
        break;
    case E_GRAB:
        /* Arme hoch, dann zupacken: wer dann noch in Reichweite steht, wird getroffen */
        if (++e->timer == 24 && d < 110) player_hit(e);
        if (e->timer >= 48) {
            e->state = E_RECOVER;
            e->timer = 40;
        }
        break;
    case E_RECOVER:
    case E_STUN:
        if (e->state == E_STUN) body_move(&e->pos, &e->fx, &e->fz, (e->yaw + 2048) & 4095, 10);
        if (--e->timer <= 0) e->state = E_CHASE;
        break;
    case E_DEAD:
        /* umfallen, kurz liegen bleiben, dann zerfallen (flackernd verschwinden) */
        if (e->fall < 1024) e->fall += 48;
        else if (e->timer < 120) e->timer++;
        break;
    }
    /* Figuren nicht ineinander laufen lassen */
    if (e->state != E_DEAD && d < 60) {
        int away = angle_to(&pl.pos, &e->pos);
        stage_move(&e->pos, (isin(away) * 4) >> 12, (icos(away) * 4) >> 12, RADIUS);
    }
}

static void enemy_draw(Enemy *e)
{
    SVECTOR rot = {0, 0, 0};
    if (stage_mark(e->mark)->room != stage_room()) return;
    if (e->state == E_DEAD && (e->timer >= 120 || (e->timer > 60 && (e->timer & 2)))) return;
    switch (e->state) {
    case E_CHASE:   skel_play(&e->skel, &creatureWalkAnim, e->walk / FIX); break;
    case E_GRAB:    skel_play(&e->skel, &creatureGrabAnim, e->timer); break;
    case E_STUN:    skel_play(&e->skel, &creatureStunAnim, 0); break;
    case E_DEAD:    skel_play(&e->skel, &creatureStunAnim, 0); break;
    default:        skel_play(&e->skel, &creatureIdleAnim, frame + e->mark * 37); break;
    }
    rot.vx = e->state == E_DEAD ? -e->fall : 0;   /* nach hinten umfallen */
    rot.vy = e->yaw;
    skel_draw(&e->skel, &e->pos, &rot);
    if (e->state != E_DEAD) r3d_shadow(&e->pos, 45, 90);
}

/* ------------------------------------------------------------------ Ablauf */

static void storm(void)
{
    /* Blitz: zweimal hell aufflackern, der Donner kommt etwas spaeter */
    if (--nextBolt <= 0) {
        nextBolt = 420 + rnd(600);
        flash = 7;
        thunderIn = 25 + rnd(60);
    }
    if (thunderIn && --thunderIn == 0) sound_fx(&sndThunder, 0x3fff);
}

static void update(void)
{
    int i;
    stateTime++;
    frame++;
    if (flash) flash--;
    if (toastTime) toastTime--;
    if (shotTime) shotTime--;

    switch (state) {
    case G_TITLE:
        storm();
        if (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown)) {
            set_state(G_PLAY);
            read_text("DER STURM HAT DAS LEUCHTFEUER\nGELOESCHT. DRAUSSEN TREIBT EIN\nSCHIFF AUF DIE KLIPPEN ZU.");
        }
        break;
    case G_PLAY:
        playTime++;
        storm();
        player_update();
        for (i = 0; i < NENEMY; i++) enemy_update(&enemies[i]);
        stage_follow(&pl.pos);
        if (state == G_PLAY && pad_pressed(0, PADstart)) set_state(G_PAUSE);
        break;
    case G_READ:
        storm();
        if (stateTime > 15 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) set_state(G_PLAY);
        break;
    case G_PAUSE:
        if (pad_pressed(0, PADstart)) set_state(G_PLAY);
        if (pad_pressed(0, PADselect)) to_title();
        break;
    case G_DOOR:
        /* abblenden, Raum laden (dauert etwas), aufblenden */
        if (stateTime == 24) {
            enter(doorTarget);
            pl.aim = 0;
        }
        if (stateTime >= 48) set_state(G_PLAY);
        break;
    case G_DEAD:
        if (pl.fall < 1024) pl.fall += 32;
        if (pl.hurt) pl.hurt--;                         /* sonst bleibt das rote Aufblitzen stehen */
        for (i = 0; i < NENEMY; i++) enemy_update(&enemies[i]);
        if (stateTime > 120 && pad_pressed(0, PADstart)) to_title();
        break;
    case G_WIN:
        if (stateTime > 200 && pad_pressed(0, PADstart)) to_title();
        break;
    }
    player_animate();
}

/* ------------------------------------------------------------------ Zeichnen */

static void draw_items(void)
{
    SVECTOR rot = {0, 0, 0};
    int i;
    for (i = 0; i < NITEM; i++) {
        const StageMark *m = stage_mark(items[i].mark);
        VECTOR p = { m->x, m->y, m->z };
        if (items[i].taken || m->room != stage_room()) continue;
        rot.vy = (frame * 12) & 4095;
        r3d_draw_mesh(items[i].mesh, &p, &rot);
        /* kurzes Glitzern, damit man den Gegenstand im dunklen Bild findet */
        if ((frame + i * 40) % 100 < 10) {
            int s = 6 + ((frame + i * 40) % 100);
            VECTOR a = p, b = p;
            a.vy = b.vy = p.vy - 30;
            a.vx -= s; b.vx += s;
            r3d_line(&a, &b, 255, 240, 180);
            a = b = p;
            a.vy = p.vy - 30 - s; b.vy = p.vy - 30 + s;
            r3d_line(&a, &b, 255, 240, 180);
        }
    }
}

static void draw_shot(void)
{
    int i;
    if (!shotTime) return;
    r3d_line(&shotFrom, &shotTo, 255, 140 + shotTime * 10, 40);
    for (i = 0; i < 6; i++) {
        VECTOR s = shotTo;
        s.vx += rnd(60) - 30;
        s.vy += rnd(60) - 30;
        s.vz += rnd(60) - 30;
        r3d_line(&shotTo, &s, 255, shotHit ? 60 : 200, 20);
    }
}

static void draw_world(void)
{
    SVECTOR rot = {0, 0, 0};
    int i;

    stage_draw();
    draw_items();
    for (i = 0; i < NENEMY; i++) enemy_draw(&enemies[i]);
    rot.vx = state == G_DEAD ? -pl.fall : 0;
    rot.vy = pl.yaw;
    skel_draw(&keeperSkel, &pl.pos, &rot);
    if (state != G_DEAD) r3d_shadow(&pl.pos, 42, 90);
    draw_shot();
}

/* Abdunkeln in Stufen: jedes halbtransparente Schwarz halbiert die Helligkeit */
static void shade(int level, u_char r, u_char g, u_char b)
{
    int i;
    if (level >= 5) { gfx_rect(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, r, g, b, 1); return; }
    for (i = 0; i < level; i++) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, r, g, b, 1);
}

/* Bild toenen, indem die Farbe abgezogen wird (Mischmodus 2: Hintergrund - Farbe).
   (0, 90, 90) nimmt Gruen und Blau weg: die Szene bleibt sichtbar, nur blutrot. */
static void tint(u_char r, u_char g, u_char b)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + 1, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 2, 0, 0));   /* wird vor dem TILE ausgefuehrt */
    addPrim(gfx_ot() + 1, tp);
}

static const char *condition(void)
{
    return pl.hp > 67 ? "GUT" : pl.hp > 34 ? "ANGESCHLAGEN" : "KRITISCH";
}

static void draw_hud(void)
{
    int s;
    if (flash > 4 || (flash > 0 && flash < 3)) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 200, 210, 255, 1);
    if (pl.hurt > 50) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 170, 0, 0, 1);

    switch (state) {
    case G_TITLE:
        shade(2, 0, 0, 0);
        FntPrint(infoStream, "\n         LEUCHTFEUER\n\n");
        FntPrint(infoStream, "       START DRUECKEN\n\n");
        FntPrint(infoStream, " STEUERKREUZ GEHEN, DREHEN\n QUADRAT     RENNEN\n R1 + X      ZIELEN, FEUERN\n X           UNTERSUCHEN\n");
        hud_panel(32, 56, 256, 112, 2);
        return;
    case G_READ:
        FntPrint(msgStream, "%s\n", readText);
        hud_panel(16, 168, 288, 60, 2);
        break;
    case G_PAUSE:
        shade(2, 0, 0, 0);
        FntPrint(infoStream, "          INVENTAR\n\n");
        FntPrint(infoStream, " SIGNALPISTOLE   PATRONEN %d\n", pl.ammo);
        if (pl.hasKey) FntPrint(infoStream, " TURMSCHLUESSEL\n");
        if (pl.hasFuse) FntPrint(infoStream, " ERSATZSICHERUNG\n");
        FntPrint(infoStream, "\n ZUSTAND: %s\n\n START WEITER  SELECT TITEL\n", condition());
        hud_panel(32, 56, 256, 112, 2);
        break;
    case G_DOOR:
        s = stateTime < 24 ? stateTime / 5 : (48 - stateTime) / 5;
        shade(s, 0, 0, 0);
        break;
    case G_DEAD:
        if (stateTime > 30) {
            s = clampi((stateTime - 30) / 6, 0, 12) * 9;
            tint(0, s, s);
            if (stateTime > 90) shade(1, 0, 0, 0);
        }
        if (stateTime > 90) {
            FntPrint(msgStream, "\n      DIE SEE HAT DICH GEHOLT.\n\n        START: NOCHMAL\n");
            hud_panel(16, 168, 288, 60, 2);
        }
        break;
    case G_WIN:
        if (stateTime > 60) {
            s = playTime / 60;
            FntPrint(msgStream, " DIE SICHERUNG SITZT. OBEN IM\n TURM FLAMMT DAS LEUCHTFEUER AUF.\n DAS SCHIFF DREHT AB - GESCHAFFT!\n");
            FntPrint(msgStream, " ZEIT %d:%d%d    START: TITEL\n", s / 60, (s % 60) / 10, s % 10);
            hud_panel(16, 168, 288, 60, 2);
        }
        break;
    default:
        break;
    }
    if (state == G_PLAY && toastTime) {
        FntPrint(msgStream, "%s\n", toastText);
        hud_panel(16, 196, 288, 24, 2);
    }
    if (pl.aim >= 10 && state == G_PLAY) FntPrint(ammoStream, "PATRONEN %d", pl.ammo);
}

/* ================================================================== main */

int main(void)
{
    int i, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();

    mesh_load(&meshKeeper, ASSET_KEEPER);
    mesh_load(&meshCreature, ASSET_CREATURE);
    mesh_load(&meshKey, ASSET_KEY);
    mesh_load(&meshFuse, ASSET_FUSE);
    mesh_load(&meshAmmo, ASSET_AMMO);
    skel_init(&keeperSkel, &meshKeeper, keeperBones, ASSET_KEEPER_BONES);
    for (i = 0; i < NENEMY; i++) skel_init(&enemies[i].skel, &meshCreature, creatureBones, ASSET_CREATURE_BONES);

    sound_load_vag((u_char *)ASSET_STEP, &sndStep);
    sound_load_vag((u_char *)ASSET_FLARE, &sndFlare);
    sound_load_vag((u_char *)ASSET_SPLAT, &sndSplat);
    sound_load_vag((u_char *)ASSET_GROWL, &sndGrowl);
    sound_load_vag((u_char *)ASSET_OUCH, &sndOuch);
    sound_load_vag((u_char *)ASSET_DOOR, &sndDoor);
    sound_load_vag((u_char *)ASSET_PICKUP, &sndPickup);
    sound_load_vag((u_char *)ASSET_THUNDER, &sndThunder);
    sound_load_vag((u_char *)ASSET_STORM, &sndStorm);
    sound_load_vag((u_char *)ASSET_POWER, &sndPower);
    sound_play(&sndStorm, STORM_VOICE, 0x1400);         /* der Sound ist als Schleife konvertiert */

    r3d_set_draw_distance(8000);
    /* schwarzer "Nebel" schon vor der Kamera: die Figuren werden mit der Entfernung dunkler
       und leuchten nicht aus dem duesteren vorgerenderten Bild heraus */
    r3d_set_fog(-1000, 2400, 0, 0, 0);
    stage_init(&level, pool, sizeof(pool));
    msgStream = gfx_text_open(24, 174, 272, 52);
    infoStream = gfx_text_open(40, 64, 240, 100);
    ammoStream = gfx_text_open(224, 16, 88, 12);

    new_game();                                         /* laedt den ersten Raum von der CD */

    while (1) {
        pad_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 fps */
        steps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            if (i + 1 < steps) pad_update();
        }
        draw_world();
        draw_hud();
        gfx_frame_end();
    }
    return 0;
}
