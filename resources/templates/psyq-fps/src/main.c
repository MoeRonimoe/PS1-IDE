/*
 * STURMFLUT - Ego-Shooter fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Kap Morra: Die Graumaentel haben auf dem Kap eine Kuestenbatterie gebaut, die jede Nacht die
 * Fischerboote der Inseln beschiesst. Du landest in der Abenddaemmerung allein am Strand.
 * Auftraege (Reihenfolge frei): das Geschuetz auf der Plattform sprengen, das Munitionslager im
 * Fels sprengen, im Funkraum der Flotte das Zeichen geben - und dann zurueck zum Boot.
 *
 * Zeigt, wie ein Ego-Shooter der Zeit aufgebaut ist:
 *   - der Level ist EIN Asset (Typ "Level", ps1lib/level): ein OBJ mit Sektoren, aus dem die IDE
 *     Teilstuecke, Kollision (Boeden, Waende) und die vorberechnete Sichtbarkeit (PVS) macht.
 *     Gezeichnet werden nur Sektoren, die man vom eigenen aus sehen kann; Flaechen dicht vor der
 *     Kamera werden zugeschnitten (r3d_set_clip)
 *   - Himmel und Meer sind ein 360-Grad-Panorama (ps1lib/pano)
 *   - Gegner mit 12 Bones und Posen in Grad, die weich ineinander uebergehen. Arme und Waffe sind
 *     im Modell schon im Anschlag; gesenkt, angehoben und beim Fallen gedreht wird alles zusammen
 *   - KI: Wachen und Streifen, Sichtpruefung mit level_line_of_sight (reihum, zwei pro Schritt;
 *     derselbe Strahl blendet weit entfernte verdeckte Gegner aus),
 *     Hoeren von Schuessen und Explosionen, Suchen der letzten bekannten Position, Ausweichen
 *   - Waffen: Karabiner (Kammerverschluss), MP (Dauerfeuer), Handgranaten mit Flugbahn und
 *     Abprallen. Schuesse sind Strahlen: gegen Gegner mit senkrechter Zielhilfe (wie damals
 *     ueblich), gegen Waende mit level_raycast
 *   - die Waffe in der Hand ist ein normales Mesh vor der Kamera, das mit r3d_set_ot_range vor
 *     allem anderen einsortiert wird
 *   - Effekte (Muendungsfeuer, Staub, Explosion, Rauch) als additive/subtraktive Billboards
 *     (die Effekt-Textur hat dafuer das STP-Bit: Asset-Option "Halbtransparent")
 *   - Rechenzeit: weit entfernte Gegner kommen als Grob-Modell (78 statt 180 Flaechen, gleiche
 *     Bones), eingeschwungene Posen werden nicht mehr nachgefuehrt und die Bone-Matrizen nur
 *     nach einer Aenderung neu berechnet. So bleibt das Spiel auch im vollen Hof bei 30 Bildern/s
 *
 * Level und Missionsdaten (mission.h): tools/gen-assets/fps-level.js, Effekte und Panorama:
 * fps-art.js, Modelle: models.js, Musik: music.js (sturm), Geraeusche: sfx.js.
 *
 * Steuerung: Steuerkreuz = gehen und drehen   L1/R1 = seitwaerts   L2/R2 = nach oben/unten sehen
 *            X = schiessen   Viereck = nachladen   Dreieck = Waffe wechseln   Kreis = benutzen
 *            START = Pause mit den Auftraegen
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/level.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/pano.h"
#include "assets.h"
#include "mission.h"

/* ================================================================== Hilfen */

#define DEG(d) ((d) * 91 >> 3)              /* Grad -> 4096 pro Umdrehung */
#define ABS(a) ((a) < 0 ? -(a) : (a))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

static u_long rngState = 0x2a6d365bUL;
static int rnd(int n)
{
    rngState = rngState * 1103515245UL + 12345UL;
    return (int)((rngState >> 16) & 0x7fff) % n;
}

static long isqrt(long v)
{
    long r = 0, b = 1L << 30;
    if (v <= 0) return 0;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static long dist2d(long dx, long dz)
{
    return isqrt(dx * dx + dz * dz);
}

/* ================================================================== Bones und Posen */

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js, soldier) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R,
       B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, B_GUN, NB };

#if ASSET_GRAUMANTEL_BONES != 12 || ASSET_GRAUMANTEL_BONE_GUN != 11 || ASSET_GRAUMANTEL_MP_BONES != 12 || \
    ASSET_GRAUMANTEL_LOD_BONES != 12 || ASSET_GRAUMANTEL_MP_LOD_BONES != 12
#error "Die Soldaten-Modelle brauchen 12 Bones in der Reihenfolge von enum B_..."
#endif

/* Gelenkpunkte in der Ruhepose (Modell: 1 m = 128, y nach oben negativ, vorne = +z).
   Schultern und Waffe liegen auf derselben Hoehe (y -182, z 0) */
static const SkelBone soldierBones[NB] = {
    { -1,        {   0, -118,  0 } },    /* Huefte                     */
    { B_HIPS,    {   0, -134,  0 } },    /* Rumpf: Taille              */
    { B_TORSO,   {   0, -188,  0 } },    /* Kopf: Hals                 */
    { B_TORSO,   { -28, -182,  0 } },    /* Oberarm links: Schulter    */
    { B_UARM_L,  { -17, -156, 32 } },    /* Unterarm links: Ellbogen   */
    { B_TORSO,   {  28, -182,  0 } },
    { B_UARM_R,  {  37, -154, 13 } },
    { B_HIPS,    { -13, -118,  0 } },    /* Oberschenkel: Huefte       */
    { B_THIGH_L, { -13,  -64,  0 } },    /* Schienbein: Knie           */
    { B_HIPS,    {  13, -118,  0 } },
    { B_THIGH_R, {  13,  -64,  0 } },
    { B_TORSO,   {  15, -182,  0 } },    /* Waffe: auf Schulterhoehe   */
};

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone:
 *   x: Arme, Waffe und Beine heben sich bei x > 0 nach vorn/oben; das Schienbein knickt bei x < 0
 *      nach hinten. Huefte, Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   Oberarme und Waffe bekommen immer denselben Winkel: dann bleiben die Haende an der Waffe.
 * poseDrop: so weit sinkt die Huefte (kniend, liegend).
 */
enum { P_READY, P_AIM, P_HIT, P_DIE_B, P_DIE_F, P_KNEEL, NPOSE };

static const short poses[NPOSE][NB][3] = {
    /*            Huefte        Rumpf       Kopf        Oberarm l    Unterarm l Oberarm r     Unterarm r Oberschenkel l Schienbein l Oberschenkel r Schienbein r Waffe */
    /* READY */  {{0, 0, 0},   {-4, 0, 0}, {4, 0, 0},  {-38, 0, 0},  {0, 0, 0}, {-38, 0, 0},  {0, 0, 0}, {0, 0, 2},    {0, 0, 0},   {0, 0, -2},    {0, 0, 0},   {-38, 0, 0}},
    /* AIM */    {{0, 0, 0},   {-6, 0, 0}, {-8, 0, 0}, {0, 0, 0},    {0, 0, 0}, {0, 0, 0},    {0, 0, 0}, {10, 0, 3},   {-8, 0, 0},  {-8, 0, -3},   {-4, 0, 0},  {0, 0, 0}},
    /* HIT */    {{0, 0, 0},   {16, 0, 0}, {22, 0, 0}, {-24, 0, 8},  {0, 0, 0}, {-24, 0, -8}, {0, 0, 0}, {-6, 0, 0},   {-10, 0, 0}, {14, 0, 0},    {-24, 0, 0}, {-24, 0, 0}},
    /* DIE_B */  {{88, 0, 0},  {6, 0, 0},  {-4, 0, 0}, {-90, 0, 10}, {0, 0, 0}, {-90, 0, -10},{0, 0, 0}, {-4, 0, 10},  {-10, 0, 0}, {6, 0, -8},    {-20, 0, 0}, {-90, 0, 0}},
    /* DIE_F */  {{-86, 0, 0}, {-4, 0, 0}, {16, 60, 0},{88, 0, 20},  {0, 0, 0}, {88, 0, -20}, {0, 0, 0}, {4, 0, 6},    {-12, 0, 0}, {-2, 0, -6},   {-6, 0, 0},  {88, 0, 0}},
    /* KNEEL */  {{0, 0, 0},   {-8, 0, 0}, {-6, 0, 0}, {0, 0, 0},    {0, 0, 0}, {0, 0, 0},    {0, 0, 0}, {80, 0, 4},   {-84, 0, 0}, {-12, 0, -4},  {-80, 0, 0}, {0, 0, 0}},
};
static const short poseDrop[NPOSE] = { 0, 0, 0, 94, 98, 52 };

/* Gehen: vier Schritte, nur die Beine (Oberschenkel l, Schienbein l, Oberschenkel r, Schienbein r) */
static const short walkLegs[4][4] = { { 24, -8, -18, -28 }, { -2, -10, 20, -50 }, { -18, -28, 24, -8 }, { 20, -50, -2, -10 } };

static void pose_set(SVECTOR *out, int p)
{
    int i;
    for (i = 0; i < NB; i++) {
        out[i].vx = DEG(poses[p][i][0]);
        out[i].vy = DEG(poses[p][i][1]);
        out[i].vz = DEG(poses[p][i][2]);
    }
}

/* Beine aus dem Gehzyklus (phase 0..4095) */
static void pose_legs(SVECTOR *out, int phase)
{
    int k = (phase >> 10) & 3, w = (phase & 1023) << 2;
    const short *a = walkLegs[k], *b = walkLegs[(k + 1) & 3];
    out[B_THIGH_L].vx = DEG(a[0] + (((b[0] - a[0]) * w) >> 12));
    out[B_SHIN_L].vx  = DEG(a[1] + (((b[1] - a[1]) * w) >> 12));
    out[B_THIGH_R].vx = DEG(a[2] + (((b[2] - a[2]) * w) >> 12));
    out[B_SHIN_R].vx  = DEG(a[3] + (((b[3] - a[3]) * w) >> 12));
    out[B_HIPS].vy = (isin(phase) * DEG(6)) >> 12;
}

/* Punkt im Modell eines Bones (Ruhepose) -> Welt; nach skel_update */
static void bone_point(const Skeleton *s, int bone, int x, int y, int z, const VECTOR *pos, int yaw, VECTOR *out)
{
    const MATRIX *m = &s->mat[bone];
    long mx = ((m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z) >> 12) + m->t[0];
    long my = ((m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z) >> 12) + m->t[1];
    long mz = ((m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z) >> 12) + m->t[2];
    long c = icos(yaw), sn = isin(yaw);
    out->vx = pos->vx + ((mx * c + mz * sn) >> 12);
    out->vy = pos->vy + my;
    out->vz = pos->vz + ((mz * c - mx * sn) >> 12);
}

/* ================================================================== Daten */

static Level lvl;
static GfxTexture atlasTex, fxTex;
static Pano sky;
static Mesh meshSoldier[2], meshSoldierLod[2], meshFp[3], meshNade, meshPickup[3], meshCharge;
static Mesh meshGun[2], meshRadio, meshCrates[2], meshBoat;
static SoundSample sndRifle, sndSmg, sndBolt, sndReload, sndEmpty, sndRicochet, sndBlast, sndClink;
static SoundSample sndGrunt, sndCry, sndHurt, sndBeep, sndMorse, sndAlarm, sndSurf, sndPickup;
static SoundSample sndMove, sndSelect;
static const XaTrack song = XATRACK_MUSIC;

#define VOICE_SURF  22                     /* feste Stimmen fuer Schleifen */
#define VOICE_ALARM 23

#define EYE      200                       /* Augenhoehe ueber dem Boden (1 m = 128) */
#define CHEST    150                       /* Brusthoehe der Gegner (Ziel)           */
#define SIGHT    4200                      /* so weit sehen die Gegner               */

/* Schwierigkeit: Trefferchance der Gegner (von 4096, aus der Naehe), Schaden in %, Reaktionszeit
   bis zum ersten Schuss und Pause zwischen zwei Schuessen (Bilder, 60 pro Sekunde) */
static const char *const diffName[3] = { "REKRUT", "SOLDAT", "VETERAN" };
static const short diffAcc[3]   = { 800, 1250, 1800 };
static const short diffDmg[3]   = { 60, 100, 140 };
static const short diffReact[3] = { 48, 30, 18 };
static const short diffCool[3]  = { 110, 85, 65 };

enum { S_TITLE, S_BRIEF, S_PLAY, S_PAUSE, S_DEAD, S_WON };
static int state, menuSel, menuPage, difficulty = 1;
static int frame, missionTime, stateTime;
static int sMsg, sPrompt, sMenu;

/* ---- Spieler ---- */
enum { W_RIFLE, W_SMG, W_NADE };
enum { ACT_NONE, ACT_BOLT, ACT_RELOAD, ACT_LOWER, ACT_RAISE, ACT_THROW };
static const short clipSize[2]   = { 5, 32 };
static const short maxReserve[2] = { 50, 192 };

typedef struct {
    LevelBody body;
    int yaw, pitch, health;
    int weapon, want;
    int clip[2], reserve[2], grenades;
    int act, actT, actLen;
    int cool, kick, flash, bob, moving, turn;
    int hurt, hurtAng, shake;
    int deadT;
    int shots, hits, kills;
} Player;
static Player pl;
static MATRIX viewFp;                    /* Waffe vor der Kamera (zuletzt gezeichnet) */

/* ---- Gegner ---- */
enum { E_GUARD, E_PATROL, E_ALERT, E_ATTACK, E_SEEK, E_HIT, E_DYING, E_DEAD };

typedef struct {
    LevelBody body;
    Skeleton  skel;
    int  kind;                           /* 0 = Karabiner, 1 = MP */
    int  state, timer, hp;
    int  yaw, wantYaw, homeYaw;
    int  alert, see, seenAgo, react;
    int  cool, burst, strafe, strafeT;
    int  walk, drop, kneel, dieKind, flash, stuck;
    long lastX, lastZ, homeX, homeZ, patX, patZ;
    int  patrol, patLeg;
    int  lastPose, poseT;                /* eingeschwungene Pose wird nicht mehr nachgefuehrt */
    int  skelDirty;                      /* Bone-Matrizen neu berechnen (nur nach Posen-Aenderung) */
    int  hidden;                         /* so oft hintereinander kein freier Blick zum Spieler */
} Enemy;
#define NENEMY MISSION_ENEMIES
static Enemy foes[NENEMY];
static int seeNext;

/* ---- Gegenstaende, Granaten, Effekte ---- */
typedef struct { VECTOR pos; int kind, active, sector; } Pickup;
#define MAX_PICKUPS 32
static Pickup pickups[MAX_PICKUPS];

typedef struct { long x, y, z, vx, vy, vz; int fuse, active, rest; SVECTOR rot; } Grenade;
#define MAX_NADES 6
static Grenade nades[MAX_NADES];

enum { FX_DUST, FX_HIT, FX_FLASH, FX_EXPLO, FX_SMOKE, FX_SPARK };
typedef struct { VECTOR pos; short kind, t, life, size, vy; } Fx;
#define MAX_FX 64
static Fx fxs[MAX_FX];

/* ---- Auftraege ---- */
enum { G_GUN, G_AMMO, G_RADIO, G_BOAT };
typedef struct { int done, charge, timer; VECTOR at, prop; } Goal;
static Goal goals[MISSION_GOALS];
static int alarm, alarmT;
static int propSector[MISSION_PROPS], lampSector[MISSION_LAMPS];

static char msgText[64];
static int msgTime;

static void message(const char *text)
{
    int i;
    for (i = 0; text[i] && i < 63; i++) msgText[i] = text[i];
    msgText[i] = 0;
    msgTime = 200;                           /* Schritte (60 pro Sekunde) */
}

/* ================================================================== Geraeusche */

/* Geraeusch an einem Ort: leiser mit der Entfernung, links/rechts nach der Richtung */
static void sfx_at(const SoundSample *s, const VECTOR *p, int vol, int range)
{
    long dx = p->vx - pl.body.pos.vx, dz = p->vz - pl.body.pos.vz;
    long d = dist2d(dx, dz);
    int v, voice, pan, l, r;
    if (d >= range) return;
    v = (int)((vol * (range - d)) / range);
    pan = isin(r3d_atan2(dx, dz) - pl.yaw);            /* rechts > 0 */
    l = (v * (4096 - (pan >> 1))) >> 12;
    r = (v * (4096 + (pan >> 1))) >> 12;
    voice = sound_fx(s, v);
    sound_set_volume(voice, CLAMP(l, 0, 0x3fff), CLAMP(r, 0, 0x3fff));
}

/* ================================================================== Effekte */

static void fx_add(int kind, const VECTOR *p, int size, int life)
{
    int i, best = 0;
    for (i = 0; i < MAX_FX; i++) {
        if (!fxs[i].life) { best = i; break; }
        if (fxs[i].t > fxs[best].t) best = i;          /* sonst den aeltesten ersetzen */
    }
    fxs[best].pos = *p;
    fxs[best].kind = kind;
    fxs[best].t = 0;
    fxs[best].life = life;
    fxs[best].size = size;
    fxs[best].vy = (kind == FX_SMOKE || kind == FX_DUST) ? -1 - rnd(2) : 0;
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->pos.vy += f->vy;
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png: Ausschnitt (u, v, sz x sz), halbe Groesse in Welteinheiten;
   mode 1 = additiv (Licht, Feuer), 2 = subtraktiv (Rauch) */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > 8000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 240) w = 240;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += fxTex.u;
    v += fxTex.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, c;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;             /* 4096 -> 0 */
        switch (f->kind) {
        case FX_DUST:
            c = (k * 120) >> 12;
            fx_quad(&f->pos, f->size + f->t, 64, 0, 32, c, c, c, 1, -20);
            break;
        case FX_HIT:
            c = (k * 160) >> 12;
            fx_quad(&f->pos, f->size + f->t * 2, 96, 0, 32, c, c, c, 1, -30);
            break;
        case FX_FLASH:
            fx_quad(&f->pos, f->size, 0, 0, 32, 128, 128, 128, 1, -40);
            break;
        case FX_SPARK:
            fx_quad(&f->pos, f->size, 0, 0, 32, 90, 80, 60, 1, -20);
            break;
        case FX_EXPLO:
            fx_quad(&f->pos, f->size + f->t * 4, ((f->t * 4) / f->life) * 32, 32, 32, 128, 128, 128, 1, -60);
            break;
        case FX_SMOKE:
            c = (k * 110) >> 12;
            fx_quad(&f->pos, f->size + f->t, 0, 64, 32, c, c, c, 2, -10);
            break;
        }
    }
}

/* Vollbild-Toenung: mode 1 = additiv (Rot bei Treffer, Blitz), 2 = subtraktiv (Abdunkeln) */
static void screen_tint(int r, int g, int b, int mode, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
    setDrawTPage(tp, 0, 1, getTPage(0, mode, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

/* Bildausschnitt aus fx.png als 2D-Sprite (additiv), Mitte (x, y), halbe Groesse w */
static void sprite_add(int x, int y, int w, int u, int v, int sz, int r, int g, int b, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += fxTex.u;
    v += fxTex.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, x - w, y - w, x + w, y - w, x - w, y + w, x + w, y + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (fxTex.tpage & ~0x60) | (1 << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}

/* ================================================================== Spieler */

static void player_eye(VECTOR *eye)
{
    *eye = pl.body.pos;
    eye->vy -= EYE;
}

static void player_damage(int dmg, int fromAng)
{
    if (pl.health <= 0 || state != S_PLAY) return;
    dmg = dmg * diffDmg[difficulty] / 100;
    pl.health -= dmg;
    pl.hurt = 24;
    pl.hurtAng = fromAng;
    pl.shake = 6;
    sound_fx(&sndHurt, 0x2c00);
    if (pl.health <= 0) {
        pl.health = 0;
        pl.deadT = 0;
        state = S_DEAD;
        stateTime = 0;
        sound_fx(&sndCry, 0x3000);
    }
}

/* ================================================================== Gegner */

static void enemy_alert_others(const Enemy *src, long x, long z)
{
    int i;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        long d;
        if (e == src || e->state >= E_ALERT) continue;
        d = dist2d(e->body.pos.vx - src->body.pos.vx, e->body.pos.vz - src->body.pos.vz);
        if (d > 1800 || !level_sector_visible(&lvl, e->body.sector, src->body.sector)) continue;
        e->alert = 1;
        e->lastX = x;
        e->lastZ = z;
        e->state = E_SEEK;
        e->timer = 400;
    }
}

static void enemy_start_alert(Enemy *e)
{
    e->state = E_ALERT;
    e->react = diffReact[difficulty] + rnd(20) + (e->alert ? 0 : 12);
    e->alert = 1;
    enemy_alert_others(e, pl.body.pos.vx, pl.body.pos.vz);
}

/* Laerm (Schuss, Explosion) an p: Gegner in Hoerweite suchen dort */
static void make_noise(const VECTOR *p, int range)
{
    int i;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        long d;
        if (e->state >= E_HIT || e->state == E_ALERT || e->state == E_ATTACK) continue;
        d = dist2d(e->body.pos.vx - p->vx, e->body.pos.vz - p->vz);
        if (d > range) continue;
        if (d > range / 2 && !level_sector_visible(&lvl, e->body.sector, pl.body.sector)) continue;
        e->alert = 1;
        e->lastX = pl.body.pos.vx;
        e->lastZ = pl.body.pos.vz;
        e->state = E_SEEK;
        e->timer = 500;
    }
}

static void spawn_pickup(const VECTOR *p, int kind)
{
    int i;
    for (i = 0; i < MAX_PICKUPS; i++) {
        if (pickups[i].active) continue;
        pickups[i].pos = *p;
        pickups[i].kind = kind;
        pickups[i].active = 1;
        pickups[i].sector = level_sector_at(&lvl, p);
        return;
    }
}

/* travelAng: Richtung, in die der Schuss flog (vom Schuetzen zum Gegner) */
static void enemy_damage(Enemy *e, int dmg, int travelAng)
{
    VECTOR chest;
    if (e->state >= E_DYING) return;
    chest = e->body.pos;
    chest.vy -= CHEST - e->drop;
    fx_add(FX_HIT, &chest, 26, 14);
    e->hp -= dmg;
    e->alert = 1;
    e->lastX = pl.body.pos.vx;
    e->lastZ = pl.body.pos.vz;
    if (e->hp <= 0) {
        e->state = E_DYING;
        e->timer = 0;
        /* von vorn getroffen: faellt nach hinten */
        e->dieKind = ABS(r3d_angle_diff(e->yaw, travelAng)) > 1024 ? 0 : 1;
        e->flash = 0;
        pl.kills++;
        sfx_at(&sndCry, &e->body.pos, 0x3000, 5000);
        if (rnd(100) < 45) spawn_pickup(&e->body.pos, rnd(100) < 75 ? 1 : 2);
    } else {
        e->state = E_HIT;
        e->timer = 16;
        sfx_at(&sndGrunt, &e->body.pos, 0x3000, 5000);
        enemy_alert_others(e, pl.body.pos.vx, pl.body.pos.vz);
    }
}

#define LOD_DIST 1400                   /* ab hier die Grob-Version der Figur (78 statt 180 Flaechen) */

/* Sichtpruefung (Sichtweite, PVS, Sichtfeld, dann der teure Strahl). Der Strahl dient doppelt:
   sieht der Gegner den Spieler (see), und ist der Gegner fuer den Spieler verdeckt (hidden)?
   Weit entfernte verdeckte Gegner zeichnet draw_enemies nicht - das spart viel Rechenzeit. */
static void enemy_check(Enemy *e)
{
    long dx = pl.body.pos.vx - e->body.pos.vx, dz = pl.body.pos.vz - e->body.pos.vz;
    int alive = e->state < E_DYING && state == S_PLAY && pl.health > 0;
    int fov = e->alert || ABS(r3d_angle_diff(r3d_atan2(dx, dz), e->yaw)) <= 800;
    VECTOR a, b;
    e->see = 0;
    if (ABS(dx) > SIGHT || ABS(dz) > SIGHT || dx * dx + dz * dz > (long)SIGHT * SIGHT ||
        !level_sector_visible(&lvl, e->body.sector, pl.body.sector)) {
        e->hidden = 9;
        return;
    }
    /* nah und abgewandt: wird ohnehin gezeichnet und sieht nichts - kein Strahl noetig */
    if (ABS(dx) < LOD_DIST && ABS(dz) < LOD_DIST && !(alive && fov)) return;
    a = e->body.pos;
    a.vy -= e->state >= E_DYING ? 40 : 190 - e->drop;
    player_eye(&b);
    if (!level_line_of_sight(&lvl, &a, &b)) {
        if (e->hidden < 9) e->hidden++;
        return;
    }
    e->hidden = 0;
    e->see = alive && fov;
}

static void enemy_fire(Enemy *e)
{
    long dx = pl.body.pos.vx - e->body.pos.vx, dz = pl.body.pos.vz - e->body.pos.vz;
    long d = dist2d(dx, dz);
    int chance = diffAcc[difficulty];
    e->flash = 3;
    sfx_at(e->kind ? &sndSmg : &sndRifle, &e->body.pos, 0x3800, 9000);
    make_noise(&e->body.pos, 1500);
    /* aus der Ferne und auf einen laufenden Spieler trifft man schlechter */
    if (d > 700) chance = chance * (4200 - CLAMP(d, 700, 3500)) / 3500;
    if (pl.moving) chance = chance * 3 / 4;
    if (e->kind == 1) chance = chance * 2 / 3;
    if (rnd(4096) < chance) {
        player_damage(e->kind ? 6 + rnd(3) : 12 + rnd(7), r3d_atan2(-dx, -dz));
    } else if (d < 3000) {
        /* daneben: Staub neben dem Spieler, manchmal ein Querschlaeger */
        VECTOR p = pl.body.pos;
        p.vx += rnd(240) - 120;
        p.vz += rnd(240) - 120;
        p.vy -= rnd(160);
        fx_add(FX_DUST, &p, 14, 18);
        if (rnd(3) == 0) sfx_at(&sndRicochet, &p, 0x1800, 2000);
    }
}

static void enemy_pose(Enemy *e, int pose, int legs, int rate)
{
    SVECTOR tgt[NB];
    int i;
    /* steht die Figur schon eine Weile in derselben Pose, ist sie angekommen: Rechenzeit sparen */
    if (legs || e->flash || pose != e->lastPose) {
        e->lastPose = pose;
        e->poseT = 0;
    } else if (e->poseT >= 48) return;
    else e->poseT++;
    e->skelDirty = 1;
    pose_set(tgt, pose);
    if (legs) pose_legs(tgt, e->walk);
    if (pose == P_AIM && e->flash) {                     /* Rueckstoss */
        tgt[B_UARM_L].vx += DEG(6);
        tgt[B_UARM_R].vx += DEG(6);
        tgt[B_GUN].vx += DEG(6);
    }
    for (i = 0; i < NB; i++) {
        SVECTOR *r = &e->skel.rot[i];
        r->vx += ((tgt[i].vx - r->vx) * rate) >> 12;
        r->vy += ((tgt[i].vy - r->vy) * rate) >> 12;
        r->vz += ((tgt[i].vz - r->vz) * rate) >> 12;
    }
    e->drop += ((poseDrop[pose] - e->drop) * rate) >> 12;
}

static void enemy_step(Enemy *e)
{
    long dx = pl.body.pos.vx - e->body.pos.vx, dz = pl.body.pos.vz - e->body.pos.vz;
    long mx = 0, mz = 0, tx, tz, d;
    int toPlayer = e->state == E_ALERT || e->state == E_ATTACK ? r3d_atan2(dx, dz) : 0;
    int pose = P_READY, speed = 0, rate = 700, turn = 40, diff;

    if (e->state == E_DEAD) return;
    if (e->flash) e->flash--;
    if (e->see) {
        e->seenAgo = 0;
        e->lastX = pl.body.pos.vx;
        e->lastZ = pl.body.pos.vz;
    } else if (e->seenAgo < 1000) e->seenAgo++;

    switch (e->state) {
    case E_GUARD:
        if (e->see) { enemy_start_alert(e); break; }
        if (--e->timer <= 0) {
            e->timer = 120 + rnd(200);
            e->wantYaw = e->homeYaw + (e->alert ? rnd(4096) : rnd(900) - 450);
            if (e->patrol && !e->alert) e->state = E_PATROL;
        }
        break;
    case E_PATROL:
        if (e->see) { enemy_start_alert(e); break; }
        tx = e->patLeg ? e->homeX : e->patX;
        tz = e->patLeg ? e->homeZ : e->patZ;
        d = dist2d(tx - e->body.pos.vx, tz - e->body.pos.vz);
        if (d < 48 || e->stuck > 60) {
            e->patLeg ^= 1;
            e->state = E_GUARD;
            e->timer = 90 + rnd(120);
            e->homeYaw = e->yaw;
            e->stuck = 0;
            break;
        }
        e->wantYaw = r3d_atan2(tx - e->body.pos.vx, tz - e->body.pos.vz);
        speed = 4;
        break;
    case E_ALERT:
        e->wantYaw = e->see ? toPlayer : r3d_atan2(e->lastX - e->body.pos.vx, e->lastZ - e->body.pos.vz);
        pose = e->kneel ? P_KNEEL : P_AIM;
        turn = 90;
        if (--e->react <= 0) {
            e->state = E_ATTACK;
            e->cool = rnd(24);
            e->burst = 3 + rnd(3);
        }
        if (e->seenAgo > 50) { e->state = E_SEEK; e->timer = 400; }
        break;
    case E_ATTACK:
        e->wantYaw = e->see ? toPlayer : r3d_atan2(e->lastX - e->body.pos.vx, e->lastZ - e->body.pos.vz);
        pose = e->kneel ? P_KNEEL : P_AIM;
        turn = 90;
        if (e->seenAgo > 60) { e->state = E_SEEK; e->timer = 400; break; }
        if (e->cool > 0) e->cool--;
        else if (e->see && ABS(r3d_angle_diff(e->yaw, toPlayer)) < 160) {
            enemy_fire(e);
            if (e->kind == 1 && --e->burst > 0) e->cool = 7;
            else {
                e->burst = 3 + rnd(3);
                e->cool = diffCool[difficulty] + rnd(60) - (e->kind ? 10 : 0);
            }
        }
        if (!e->kneel) {
            if (e->strafeT > 0) {
                e->strafeT--;
                mx = (icos(toPlayer) * 4 * e->strafe) >> 12;
                mz = (-isin(toPlayer) * 4 * e->strafe) >> 12;
                if (e->body.hitWall) e->strafe = -e->strafe;
            } else if (rnd(200) == 0) {
                e->strafe = rnd(2) ? 1 : -1;
                e->strafeT = 30 + rnd(40);
            }
        }
        break;
    case E_SEEK:
        if (e->see) { e->state = E_ALERT; e->react = 8 + rnd(12); break; }
        d = dist2d(e->lastX - e->body.pos.vx, e->lastZ - e->body.pos.vz);
        if (d < 64 || e->stuck > 40 || --e->timer <= 0) {
            e->state = E_GUARD;
            e->timer = 60;
            e->homeYaw = e->yaw;
            e->stuck = 0;
            break;
        }
        e->wantYaw = r3d_atan2(e->lastX - e->body.pos.vx, e->lastZ - e->body.pos.vz);
        speed = 7;
        break;
    case E_HIT:
        pose = P_HIT;
        rate = 1400;
        if (--e->timer <= 0) {
            e->state = e->see ? E_ATTACK : E_SEEK;
            e->timer = 400;
            e->cool = 20 + rnd(30);
        }
        break;
    case E_DYING:
        pose = e->dieKind ? P_DIE_F : P_DIE_B;
        rate = e->timer < 30 ? 300 + e->timer * 20 : 1200;
        if (++e->timer > 70) e->state = E_DEAD;
        break;
    }

    /* drehen */
    diff = r3d_angle_diff(e->wantYaw, e->yaw);
    if (e->state < E_DYING) e->yaw = (e->yaw + CLAMP(diff, -turn, turn)) & 4095;

    /* gehen (in Blickrichtung) oder ausweichen (seitwaerts) */
    if (speed) {
        mx = (isin(e->yaw) * speed) >> 12;
        mz = (icos(e->yaw) * speed) >> 12;
    }
    if (mx || mz) {
        level_move(&lvl, &e->body, mx, mz);
        if (e->body.hitWall) e->stuck++;
        else if (e->stuck) e->stuck--;
        e->walk = (e->walk + 64 + (speed > 5 ? 32 : 0)) & 4095;
    }
    /* nicht in den Spieler hineinlaufen */
    if (e->state < E_DYING && ABS(dx) < 72 && ABS(dz) < 72) {
        d = dist2d(dx, dz);
        if (d < 72 && d > 0) level_move(&lvl, &e->body, -(dx * (72 - d)) / d, -(dz * (72 - d)) / d);
    }
    enemy_pose(e, pose, (mx || mz) && e->state < E_DYING, rate);
}

/* ================================================================== Granaten und Explosionen */

static void explode(const VECTOR *p, int radius, int dmg)
{
    VECTOR c = *p, t;
    long d;
    int i;
    c.vy -= 40;
    fx_add(FX_EXPLO, &c, 90, 26);
    t = c;
    t.vy -= 60;
    fx_add(FX_SMOKE, &t, 70, 90);
    t.vx += 40;
    fx_add(FX_SMOKE, &t, 60, 110);
    sfx_at(&sndBlast, p, 0x3fff, 12000);
    make_noise(p, 4000);
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        if (e->state >= E_DYING) continue;
        t = e->body.pos;
        t.vy -= 100;
        d = dist2d(t.vx - c.vx, t.vz - c.vz);
        if (d >= radius || ABS(t.vy - c.vy) > radius || !level_line_of_sight(&lvl, &c, &t)) continue;
        enemy_damage(e, dmg * (radius - d) / radius + 30, r3d_atan2(t.vx - c.vx, t.vz - c.vz));
    }
    player_eye(&t);
    t.vy += 100;
    d = dist2d(t.vx - c.vx, t.vz - c.vz);
    if (d < radius && ABS(t.vy - c.vy) < radius && level_line_of_sight(&lvl, &c, &t))
        player_damage(dmg * (radius - d) / radius * 100 / diffDmg[difficulty], r3d_atan2(c.vx - t.vx, c.vz - t.vz));
    d = dist2d(pl.body.pos.vx - c.vx, pl.body.pos.vz - c.vz);
    if (d < 3000) pl.shake = CLAMP(30 - (int)(d / 100), pl.shake, 30);
}

static void throw_grenade(void)
{
    int i;
    VECTOR eye;
    const MATRIX *v = r3d_view();
    for (i = 0; i < MAX_NADES; i++) if (!nades[i].active) break;
    if (i == MAX_NADES) return;
    player_eye(&eye);
    /* Blickrichtung (3. Zeile der Kameramatrix), etwas nach oben geworfen */
    nades[i].x = (eye.vx + (v->m[2][0] * 40 >> 12)) << 4;
    nades[i].y = (eye.vy - 10) << 4;
    nades[i].z = (eye.vz + (v->m[2][2] * 40 >> 12)) << 4;
    nades[i].vx = (v->m[2][0] * 22 * 16) >> 12;
    nades[i].vz = (v->m[2][2] * 22 * 16) >> 12;
    nades[i].vy = ((v->m[2][1] * 22 * 16) >> 12) - 9 * 16;
    nades[i].fuse = 150;
    nades[i].rest = 0;
    nades[i].active = 1;
}

static void nades_update(void)
{
    int i;
    for (i = 0; i < MAX_NADES; i++) {
        Grenade *g = &nades[i];
        VECTOR a, b;
        long floorY;
        if (!g->active) continue;
        if (--g->fuse <= 0) {
            a.vx = g->x >> 4;
            a.vy = g->y >> 4;
            a.vz = g->z >> 4;
            g->active = 0;
            explode(&a, 520, 220);
            continue;
        }
        if (g->rest) continue;
        g->vy += 10;                                    /* Schwerkraft (1/16 Einheiten) */
        a.vx = g->x >> 4;
        a.vy = (g->y >> 4) - 8;
        a.vz = g->z >> 4;
        /* waagerecht: gegen Waende prallen */
        b.vx = (g->x + g->vx) >> 4;
        b.vy = a.vy;
        b.vz = (g->z + g->vz) >> 4;
        if (level_raycast(&lvl, &a, &b, 0)) {
            g->vx = -g->vx / 2;
            g->vz = -g->vz / 2;
            sfx_at(&sndClink, &a, 0x2000, 3000);
        } else {
            g->x += g->vx;
            g->z += g->vz;
        }
        /* senkrecht: Decke und Boden */
        if (g->vy < 0) {
            b.vx = g->x >> 4;
            b.vz = g->z >> 4;
            b.vy = (g->y + g->vy) >> 4;
            a.vx = b.vx;
            a.vz = b.vz;
            if (level_raycast(&lvl, &a, &b, 0)) g->vy = 0;
        }
        g->y += g->vy;
        if (level_floor(&lvl, g->x >> 4, g->z >> 4, (g->y >> 4) - 40, &floorY) >= 0 && (g->y >> 4) >= floorY) {
            g->y = floorY << 4;
            if (g->vy > 40) sfx_at(&sndClink, &a, 0x2000, 3000);
            g->vy = -g->vy * 3 / 10;
            g->vx = g->vx * 6 / 10;
            g->vz = g->vz * 6 / 10;
            if (ABS(g->vy) < 20 && ABS(g->vx) + ABS(g->vz) < 12) g->rest = 1;
        } else if ((g->y >> 4) > 3000) g->active = 0;    /* ins Meer gefallen */
        if (!g->rest) {
            g->rot.vx += 200;
            g->rot.vy += 90;
        }
    }
}

/* ================================================================== Spieler: Waffen */

static void start_act(int act, int len)
{
    pl.act = act;
    pl.actT = 0;
    pl.actLen = len;
}

static int can_reload(void)
{
    return pl.weapon < W_NADE && pl.clip[pl.weapon] < clipSize[pl.weapon] && pl.reserve[pl.weapon] > 0;
}

/* Schuss: Strahl aus dem Auge. Gegner mit Zielhilfe in der Hoehe, Waende mit level_raycast */
static void player_fire(void)
{
    const MATRIX *v = r3d_view();
    VECTOR eye, end, hit;
    long fx = v->m[2][0], fz = v->m[2][2], fl;
    int i, best = -1, spread = 0, width;
    long bestAlong = 7000;
    player_eye(&eye);
    pl.shots++;
    if (pl.weapon == W_SMG) spread = rnd(pl.moving ? 160 : 90) - (pl.moving ? 80 : 45);
    else if (pl.moving) spread = rnd(50) - 25;
    if (spread) {
        long c = icos(spread), s = isin(spread);
        long nx = (fx * c + fz * s) >> 12, nz = (fz * c - fx * s) >> 12;
        fx = nx;
        fz = nz;
    }
    fl = dist2d(fx, fz);
    if (fl < 64) fl = 64;
    width = pl.weapon == W_SMG ? 30 : 26;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        long ex = e->body.pos.vx - eye.vx, ez = e->body.pos.vz - eye.vz, along, lat, ey;
        if (e->state >= E_DYING) continue;
        if (ABS(ex) > 7000 || ABS(ez) > 7000) continue;
        along = (ex * fx + ez * fz) / fl;
        if (along <= 0 || along >= bestAlong) continue;
        lat = (ex * fz - ez * fx) / fl;
        if (ABS(lat) > width) continue;
        ey = e->body.pos.vy - CHEST + e->drop - eye.vy;
        if (ABS(ey) > along) continue;                   /* steiler als 45 Grad: keine Zielhilfe */
        best = i;
        bestAlong = along;
    }
    if (best >= 0) {
        Enemy *e = &foes[best];
        end = e->body.pos;
        end.vy -= CHEST - e->drop;
    } else {
        end.vx = eye.vx + fx * 7000 / 4096;
        end.vy = eye.vy + v->m[2][1] * 7000 / 4096;
        end.vz = eye.vz + fz * 7000 / 4096;
    }
    if (level_raycast(&lvl, &eye, &end, &hit)) {
        /* Wand oder Boden getroffen: Staub, etwas vor der Wand */
        hit.vx -= (fx * 8) >> 12;
        hit.vz -= (fz * 8) >> 12;
        fx_add(FX_DUST, &hit, 16, 24);
        fx_add(FX_SPARK, &hit, 8, 3);
        if (rnd(4) == 0) sfx_at(&sndRicochet, &hit, 0x1800, 3000);
    } else if (best >= 0) {
        pl.hits++;
        enemy_damage(&foes[best], pl.weapon == W_RIFLE ? 100 + rnd(40) : 30 + rnd(12), r3d_atan2(fx, fz));
    }
}

static void weapons_update(void)
{
    int w = pl.weapon;
    if (pl.kick) pl.kick--;
    if (pl.flash) pl.flash--;
    if (pl.cool) pl.cool--;

    if (pl.act != ACT_NONE) {
        pl.actT++;
        switch (pl.act) {
        case ACT_BOLT:
            if (pl.actT == 12) sound_fx(&sndBolt, 0x2800);
            break;
        case ACT_RELOAD:
            if (pl.actT == 2) sound_fx(&sndReload, 0x2800);
            if (pl.actT == pl.actLen) {
                int need = clipSize[w] - pl.clip[w];
                if (need > pl.reserve[w]) need = pl.reserve[w];
                pl.clip[w] += need;
                pl.reserve[w] -= need;
            }
            break;
        case ACT_LOWER:
            if (pl.actT == pl.actLen) {
                pl.weapon = pl.want;
                start_act(ACT_RAISE, 14);
                return;
            }
            break;
        case ACT_THROW:
            if (pl.actT == 12) {
                throw_grenade();
                pl.grenades--;
            }
            if (pl.actT == pl.actLen) {
                if (pl.grenades <= 0) pl.weapon = pl.want = pl.clip[W_SMG] + pl.reserve[W_SMG] > 0 ? W_SMG : W_RIFLE;
                start_act(ACT_RAISE, 14);
                return;
            }
            break;
        }
        if (pl.actT >= pl.actLen) pl.act = ACT_NONE;
        return;
    }

    /* Waffe wechseln: Karabiner -> MP -> Granaten (falls vorhanden) */
    if (pad_pressed(0, PADRup)) {
        int n = (w + 1) % 3;
        if (n == W_NADE && pl.grenades == 0) n = W_RIFLE;
        if (n != w) {
            pl.want = n;
            start_act(ACT_LOWER, 12);
            return;
        }
    }
    if (pad_pressed(0, PADRleft) && can_reload()) {
        start_act(ACT_RELOAD, w == W_RIFLE ? 84 : 96);
        return;
    }
    if (w == W_NADE) {
        if (pad_pressed(0, PADRdown) && pl.grenades > 0) start_act(ACT_THROW, 30);
        return;
    }
    if (pl.cool) return;
    if (w == W_RIFLE ? pad_pressed(0, PADRdown) : pad_held(0, PADRdown)) {
        if (pl.clip[w] == 0) {
            if (can_reload()) start_act(ACT_RELOAD, w == W_RIFLE ? 84 : 96);
            else if (pad_pressed(0, PADRdown)) sound_fx(&sndEmpty, 0x2400);
            return;
        }
        pl.clip[w]--;
        pl.flash = 3;
        pl.kick = w == W_RIFLE ? 10 : 4;
        sound_fx(w == W_RIFLE ? &sndRifle : &sndSmg, 0x3fff);
        player_fire();
        make_noise(&pl.body.pos, w == W_RIFLE ? 3200 : 2600);
        if (w == W_RIFLE) {
            pl.cool = 46;
            if (pl.clip[w] > 0) start_act(ACT_BOLT, 44);
        } else pl.cool = 6;
    }
}

/* ================================================================== Spieler: Bewegung, Benutzen */

static int goal_near(int i)
{
    const Goal *g = &goals[i];
    return dist2d(pl.body.pos.vx - g->at.vx, pl.body.pos.vz - g->at.vz) < 170 && ABS(pl.body.pos.vy - g->at.vy) < 160;
}

static int goals_open(void)
{
    int i, n = 0;
    for (i = 0; i < MISSION_GOALS; i++) if (missionGoals[i].kind != G_BOAT && !goals[i].done) n++;
    return n;
}

static const char *goal_prompt(void)
{
    int i;
    for (i = 0; i < MISSION_GOALS; i++) {
        const Goal *g = &goals[i];
        if (g->done || g->charge || !goal_near(i)) continue;
        switch (missionGoals[i].kind) {
        case G_GUN:
        case G_AMMO:  return "KREIS: SPRENGLADUNG ANBRINGEN";
        case G_RADIO: return g->timer ? 0 : "KREIS: FUNKSPRUCH ABSETZEN";
        case G_BOAT:  return goals_open() ? "ERST ALLE AUFTRAEGE ERFUELLEN" : "KREIS: INS BOOT STEIGEN";
        }
    }
    return 0;
}

static void use_goal(void)
{
    int i;
    for (i = 0; i < MISSION_GOALS; i++) {
        Goal *g = &goals[i];
        if (g->done || g->charge || !goal_near(i)) continue;
        switch (missionGoals[i].kind) {
        case G_GUN:
        case G_AMMO:
            g->charge = 1;
            g->timer = 300;
            message("SPRENGLADUNG GELEGT - IN DECKUNG!");
            sound_fx(&sndBeep, 0x3000);
            return;
        case G_RADIO:
            if (g->timer) return;
            g->timer = 230;
            message("FUNKSPRUCH WIRD ABGESETZT ...");
            sound_fx(&sndMorse, 0x3000);
            return;
        case G_BOAT:
            if (goals_open()) return;
            g->done = 1;
            state = S_WON;
            stateTime = 0;
            sound_stop(VOICE_ALARM);
            return;
        }
    }
}

static void goals_update(void)
{
    int i;
    for (i = 0; i < MISSION_GOALS; i++) {
        Goal *g = &goals[i];
        if (g->done || !g->timer) continue;
        g->timer--;
        if (missionGoals[i].kind == G_RADIO) {
            if (g->timer == 0) {
                g->done = 1;
                message(goals_open() ? "FUNKSPRUCH GESENDET - DIE FLOTTE KOMMT" : "FUNKSPRUCH GESENDET - ZUM BOOT!");
            }
            continue;
        }
        /* Zeitzuender: erst langsam, dann schneller piepen */
        if ((g->timer > 120 && g->timer % 60 == 0) || (g->timer <= 120 && g->timer % 20 == 0))
            sfx_at(&sndBeep, &g->prop, 0x3000, 4000);
        if (g->timer == 0) {
            VECTOR p = g->prop;
            g->done = 1;
            g->charge = 0;
            explode(&p, 760, 260);
            p.vx += 90;
            p.vy -= 120;
            fx_add(FX_EXPLO, &p, 110, 34);
            p.vx -= 180;
            p.vy += 40;
            fx_add(FX_EXPLO, &p, 80, 30);
            p.vy -= 200;
            fx_add(FX_SMOKE, &p, 120, 160);
            pl.shake = 30;
            if (missionGoals[i].kind == G_GUN) message(goals_open() ? "GESCHUETZ ZERSTOERT" : "GESCHUETZ ZERSTOERT - ZUM BOOT!");
            else message(goals_open() ? "MUNITIONSLAGER GESPRENGT" : "MUNITIONSLAGER GESPRENGT - ZUM BOOT!");
            if (!alarm) {
                alarm = 1;
                alarmT = 60 * 12;
                sound_play(&sndAlarm, VOICE_ALARM, 0x1800);
            }
        }
    }
    if (alarm && alarmT && --alarmT == 0) sound_stop(VOICE_ALARM);
}

static void pickups_update(void)
{
    int i;
    for (i = 0; i < MAX_PICKUPS; i++) {
        Pickup *p = &pickups[i];
        if (!p->active) continue;
        if (dist2d(pl.body.pos.vx - p->pos.vx, pl.body.pos.vz - p->pos.vz) > 80 || ABS(pl.body.pos.vy - p->pos.vy) > 120) continue;
        switch (p->kind) {
        case 0:
            if (pl.health >= 100) continue;
            pl.health = pl.health + 40 > 100 ? 100 : pl.health + 40;
            message("VERBANDSKASTEN");
            break;
        case 1:
            if (pl.reserve[W_RIFLE] >= maxReserve[W_RIFLE] && pl.reserve[W_SMG] >= maxReserve[W_SMG]) continue;
            pl.reserve[W_RIFLE] = CLAMP(pl.reserve[W_RIFLE] + 10, 0, maxReserve[W_RIFLE]);
            pl.reserve[W_SMG] = CLAMP(pl.reserve[W_SMG] + 32, 0, maxReserve[W_SMG]);
            message("MUNITION");
            break;
        default:
            if (pl.grenades >= 8) continue;
            pl.grenades = CLAMP(pl.grenades + 2, 0, 8);
            message("HANDGRANATEN");
            break;
        }
        p->active = 0;
        sound_fx(&sndPickup, 0x2c00);
    }
}

static void player_update(void)
{
    long fx = isin(pl.yaw), fz = icos(pl.yaw), dx, dz;
    int fwd = 0, side = 0, turning = 0;

    if (pad_held(0, PADLleft)) turning = -1;
    if (pad_held(0, PADLright)) turning = 1;
    if (turning) {
        /* Drehen beschleunigt: erst fein zielen, dann schnell umdrehen */
        pl.turn = pl.turn < 24 ? pl.turn + 1 : 24;
        pl.yaw = (pl.yaw + turning * (14 + pl.turn)) & 4095;
    } else pl.turn = 0;
    if (pad_held(0, PADLup)) fwd = 11;
    if (pad_held(0, PADLdown)) fwd = -8;
    if (pad_held(0, PADL1)) side = -8;
    if (pad_held(0, PADR1)) side = 8;
    dx = fx * fwd + fz * side;
    dz = fz * fwd - fx * side;
    level_move(&lvl, &pl.body, dx >> 12, dz >> 12);
    pl.moving = fwd || side;
    if (pl.moving) pl.bob = (pl.bob + 150) & 4095;

    /* hoch/runter sehen; beim Gehen pendelt der Blick zurueck in die Waagerechte */
    if (pad_held(0, PADL2)) pl.pitch = pl.pitch < 420 ? pl.pitch + 20 : 420;
    else if (pad_held(0, PADR2)) pl.pitch = pl.pitch > -420 ? pl.pitch - 20 : -420;
    else if (fwd) pl.pitch -= pl.pitch / 12;

    weapons_update();
    pickups_update();
    if (pad_pressed(0, PADRright) && goal_prompt()) use_goal();
    if (pl.hurt) pl.hurt--;
    if (pl.shake) pl.shake--;
}

/* ================================================================== Zeichnen: Welt */

static void draw_props(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    for (i = 0; i < MISSION_PROPS; i++) {
        const MPos *p = &missionProps[i];
        const Mesh *m;
        if (!level_sector_visible(&lvl, pl.body.sector, propSector[i])) continue;
        pos.vx = p->x;
        pos.vy = p->y;
        pos.vz = p->z;
        rot.vx = rot.vz = 0;
        rot.vy = p->ang;
        switch (i) {
        case 0:  m = &meshGun[goals[G_GUN].done]; break;
        case 1:  m = &meshRadio; break;
        default: m = &meshCrates[goals[G_AMMO].done]; break;
        }
        r3d_draw_mesh(m, &pos, &rot);
    }
    /* das Boot schaukelt auf den Wellen */
    pos.vx = missionBoat.x;
    pos.vy = missionBoat.y + (isin(frame * 24) >> 10);
    pos.vz = missionBoat.z;
    rot.vx = isin(frame * 18) >> 8;
    rot.vy = missionBoat.ang;
    rot.vz = isin(frame * 13 + 900) >> 8;
    r3d_draw_mesh(&meshBoat, &pos, &rot);
    /* Sprengladungen mit blinkendem Licht */
    for (i = 0; i < MISSION_GOALS; i++) {
        const Goal *g = &goals[i];
        if (!g->charge) continue;
        pos.vx = (g->prop.vx + g->at.vx) >> 1;
        pos.vy = g->at.vy;
        pos.vz = (g->prop.vz + g->at.vz) >> 1;
        rot.vx = rot.vy = rot.vz = 0;
        r3d_draw_mesh(&meshCharge, &pos, &rot);
        if ((g->timer / (g->timer > 120 ? 30 : 10)) & 1) {
            pos.vy -= 16;
            fx_quad(&pos, 10, 32, 0, 32, 128, 30, 20, 1, -20);
        }
    }
}

static void draw_pickups(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    for (i = 0; i < MAX_PICKUPS; i++) {
        const Pickup *p = &pickups[i];
        if (!p->active || !level_sector_visible(&lvl, pl.body.sector, p->sector)) continue;
        pos = p->pos;
        pos.vy -= 4 + ((isin(frame * 40 + i * 600) * 6) >> 12);
        rot.vx = rot.vz = 0;
        rot.vy = (frame * 20 + i * 500) & 4095;
        r3d_draw_mesh(&meshPickup[p->kind], &pos, &rot);
    }
    for (i = 0; i < MAX_NADES; i++) {
        const Grenade *g = &nades[i];
        if (!g->active) continue;
        pos.vx = g->x >> 4;
        pos.vy = g->y >> 4;
        pos.vz = g->z >> 4;
        r3d_draw_mesh(&meshNade, &pos, &g->rot);
    }
}

static void draw_enemies(void)
{
    int i;
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        VECTOR pos, c;
        SVECTOR rot;
        MATRIX w;
        int far;
        if (!level_sector_visible(&lvl, pl.body.sector, e->body.sector)) continue;
        pos = e->body.pos;
        pos.vy += e->drop;
        c = pos;
        c.vy -= 110;
        if (!r3d_sphere_visible(&c, 150)) continue;
        far = r3d_view_depth(&c) > LOD_DIST;
        if (far && e->hidden >= 2) continue;            /* weit weg und hinter Waenden */
        rot.vx = rot.vz = 0;
        rot.vy = e->yaw;
        if (e->skelDirty) {
            skel_update(&e->skel);
            e->skelDirty = 0;
        }
        r3d_object_matrix(&w, &pos, &rot);
        r3d_draw_mesh_bones(far ? &meshSoldierLod[e->kind] : &meshSoldier[e->kind], e->skel.mat, &w);
        if (e->flash) {
            VECTOR m;
            bone_point(&e->skel, B_GUN, 15, -177, e->kind ? 96 : 142, &pos, e->yaw, &m);
            fx_quad(&m, 22 + rnd(8), 0, 0, 32, 128, 128, 128, 1, -40);
        }
    }
}

static void draw_lamps(void)
{
    int i;
    for (i = 0; i < MISSION_LAMPS; i++) {
        const MItem *l = &missionLamps[i];
        VECTOR p;
        if (!level_sector_visible(&lvl, pl.body.sector, lampSector[i])) continue;
        p.vx = l->x;
        p.vy = l->y;
        p.vz = l->z;
        if (l->kind) fx_quad(&p, 46, 32, 0, 32, 60, 72, 90, 1, -30);
        else fx_quad(&p, 52, 32, 0, 32, 96, 80, 54, 1, -30);
    }
}

/* Die Waffe in der Hand: Mesh vor der Kamera (Kamera kurz auf "keine Drehung" gestellt) */
static void draw_viewmodel(void)
{
    /* Lage vor der Kamera je Waffe: x, y, z (rechts, unten, vorne), Gieren, Nicken */
    static const short base[3][5] = { { 30, 30, 50, -170, 40 }, { 26, 24, 46, -200, 40 }, { 26, 20, 46, -100, 0 } };
    MATRIX saved = *r3d_view(), ident;
    VECTOR pos;
    SVECTOR rot;
    int w = pl.weapon, t = pl.actLen ? (pl.actT << 12) / pl.actLen : 0, lower = 0;
    int bx = (isin(pl.bob) * (pl.moving ? 3 : 0)) >> 12;
    int by = (ABS(icos(pl.bob)) * (pl.moving ? 3 : 0)) >> 12;
    if (pl.health <= 0) return;
    pos.vx = base[w][0] + bx;
    pos.vy = base[w][1] + by;
    pos.vz = base[w][2] - pl.kick;
    rot.vx = base[w][4] + pl.kick * 14;
    rot.vy = base[w][3];
    rot.vz = 0;
    switch (pl.act) {
    case ACT_BOLT:                                       /* Verschluss: kurz kippen */
        rot.vz = isin(t >> 1) >> 4;
        lower = isin(t >> 1) >> 9;
        break;
    case ACT_RELOAD:
        lower = isin(t >> 1) >> 7;
        rot.vz = isin(t >> 1) >> 3;
        rot.vx -= isin(t >> 1) >> 4;
        break;
    case ACT_LOWER: lower = (t * 40) >> 12; break;
    case ACT_RAISE: lower = ((4096 - t) * 40) >> 12; break;
    case ACT_THROW:                                      /* ausholen, dann nach vorn */
        if (t < 1600) { pos.vz -= (t * 20) >> 12; pos.vy -= (t * 8) >> 12; rot.vx -= t >> 3; }
        else { pos.vz += ((t - 1600) * 50) >> 12; rot.vx += (t - 1600) >> 3; lower = ((t - 1600) * 50) >> 12; }
        break;
    }
    pos.vy += lower;
    ident.m[0][0] = ident.m[1][1] = ident.m[2][2] = 4096;
    ident.m[0][1] = ident.m[0][2] = ident.m[1][0] = ident.m[1][2] = ident.m[2][0] = ident.m[2][1] = 0;
    ident.t[0] = ident.t[1] = ident.t[2] = 0;
    r3d_camera_matrix(&ident);
    r3d_object_matrix(&viewFp, &pos, &rot);
    r3d_set_ot_range(2, R3D_OT_FIRST - 1);              /* vor allem anderen einsortieren, */
    r3d_set_ot_shift(4);                                 /* 16 Einheiten pro OT-Eintrag     */
    r3d_draw_mesh_matrix(&meshFp[w], 0, &viewFp);
    r3d_set_ot_shift(3);                                 /* wie r3d_set_draw_distance(8000) */
    r3d_set_ot_range(R3D_OT_FIRST, GFX_OT_LEN - 2);
    r3d_camera_matrix(&saved);

    /* Muendungsfeuer: Punkt an der Muendung auf den Bildschirm */
    if (pl.flash && w != W_NADE) {
        long mz = w == W_RIFLE ? 122 : 72, my = -9;
        long x = ((viewFp.m[0][1] * my + viewFp.m[0][2] * mz) >> 12) + viewFp.t[0];
        long y = ((viewFp.m[1][1] * my + viewFp.m[1][2] * mz) >> 12) + viewFp.t[1];
        long z = ((viewFp.m[2][1] * my + viewFp.m[2][2] * mz) >> 12) + viewFp.t[2];
        if (z > 8) {
            int sx = 160 + (int)(x * r3d_projection() / z), sy = 120 + (int)(y * r3d_projection() / z);
            sprite_add(sx, sy, w == W_RIFLE ? 30 + rnd(6) : 20 + rnd(6), 0, 0, 32, 128, 128, 128, 1);
        }
    }
}

static void camera_setup(int title)
{
    VECTOR eye;
    SVECTOR rot;
    if (title) {
        /* Titel: langsamer Flug ueber dem Hof */
        int a = frame * 3;
        eye.vx = 4600 + (isin(a) * 900 >> 12);
        eye.vy = -900;
        eye.vz = -3900 + (icos(a) * 900 >> 12);
        rot.vx = -260;
        rot.vy = (a + 2048) & 4095;
        rot.vz = 0;
    } else {
        player_eye(&eye);
        rot.vx = pl.pitch;
        rot.vy = pl.yaw;
        rot.vz = 0;
        if (pl.health <= 0) {                                /* gefallen: zur Seite auf den Boden */
            int t = CLAMP(pl.deadT, 0, 40);
            eye.vy += (t * (EYE - 40)) / 40;
            rot.vz = t * 14;
            rot.vx = -t * 4;
        }
        if (pl.shake) {
            eye.vx += rnd(pl.shake + 1) - pl.shake / 2;
            eye.vy += rnd(pl.shake + 1) - pl.shake / 2;
        }
    }
    r3d_camera(&eye, &rot);
}

static void draw_world(int title)
{
    int sector;
    camera_setup(title);
    pano_draw(&sky);
    if (title) {
        VECTOR c;
        c.vx = 4600;
        c.vy = 0;
        c.vz = -3900;
        sector = level_sector_at(&lvl, &c);
    } else sector = pl.body.sector;
    level_draw(&lvl, sector);
    draw_props();
    draw_pickups();
    draw_enemies();
    draw_lamps();
    fx_draw();
}

/* ================================================================== Zeichnen: HUD */

enum { IC_HEALTH, IC_BULLET, IC_NADE, IC_CHARGE, IC_RADIO, IC_BOAT, IC_STAR };

static void icon(int x, int y, int i)
{
    static const u_char uv[7][2] = { { 32, 64 }, { 48, 64 }, { 64, 64 }, { 80, 64 }, { 96, 64 }, { 112, 64 }, { 32, 80 } };
    gfx_sprite_part(&fxTex, x, y, uv[i][0], uv[i][1], 16, 16, 0);
}

static void print_centered(int stream, const char *text)
{
    int n = 0, i;
    while (text[n]) n++;
    for (i = 0; i < (38 - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", text);
}

static void draw_hud(void)
{
    int i, gap, best = -1;
    long bestD = 0x7fffffff;
    const char *prompt;

    if (pl.health > 0 && pl.weapon != W_NADE) {
        /* Fadenkreuz: weiter, wenn man laeuft oder mit der MP schiesst */
        gap = 3 + (pl.moving ? 3 : 0) + (pl.weapon == W_SMG ? 2 : 0) + (pl.kick >> 1);
        hud_line(160 - gap - 5, 120, 160 - gap, 120, 220, 220, 210, 0);
        hud_line(160 + gap, 120, 160 + gap + 5, 120, 220, 220, 210, 0);
        hud_line(160, 120 - gap - 5, 160, 120 - gap, 220, 220, 210, 0);
        hud_line(160, 120 + gap, 160, 120 + gap + 5, 220, 220, 210, 0);
    }

    /* Gesundheit unten links, Munition unten rechts */
    hud_panel(10, 206, 82, 26, 1);
    icon(14, 211, IC_HEALTH);
    if (pl.health > 30) hud_number(36, 212, pl.health, 3, 230, 230, 210, 0);
    else hud_number(36, 212, pl.health, 3, 255, 80, 60, 0);
    if (pl.weapon == W_NADE) {
        hud_panel(256, 206, 54, 26, 1);
        icon(260, 211, IC_NADE);
        hud_number(282, 212, pl.grenades, 2, 230, 230, 210, 0);
    } else {
        hud_panel(196, 206, 114, 26, 1);
        icon(200, 211, IC_BULLET);
        if (pl.clip[pl.weapon]) hud_number(220, 212, pl.clip[pl.weapon], 2, 230, 230, 210, 0);
        else hud_number(220, 212, 0, 2, 255, 80, 60, 0);
        hud_line(245, 225, 251, 213, 160, 160, 150, 0);
        hud_number(254, 212, pl.reserve[pl.weapon], 3, 170, 170, 160, 0);
        if (pl.grenades) {
            icon(290, 190, IC_NADE);
            hud_number(279, 192, pl.grenades, 1, 150, 170, 110, 0);
        }
    }

    /* Auftraege oben links: erledigte mit Stern */
    for (i = 0; i < MISSION_GOALS; i++) {
        static const u_char ic[4] = { IC_CHARGE, IC_CHARGE, IC_RADIO, IC_BOAT };
        int kind = missionGoals[i].kind, x = 10 + kind * 20;
        long d;
        icon(x, 8, ic[kind]);
        if (goals[i].done) icon(x + 6, 14, IC_STAR);
        if (goals[i].done || (kind == G_BOAT && goals_open())) continue;
        d = dist2d(goals[i].at.vx - pl.body.pos.vx, goals[i].at.vz - pl.body.pos.vz);
        if (d < bestD) { bestD = d; best = i; }
    }
    /* Kompass: Pfeil zum naechsten offenen Ziel */
    if (best >= 0 && pl.health > 0) {
        int a = r3d_atan2(goals[best].at.vx - pl.body.pos.vx, goals[best].at.vz - pl.body.pos.vz) - pl.yaw;
        hud_panel(140, 6, 40, 24, 1);
        hud_arrow(160, 18, 9, a & 4095, 240, 210, 90, 0);
    }

    /* Treffer: rot aufblitzen, Pfeil zeigt zum Schuetzen */
    if (pl.hurt) {
        int a = (pl.hurtAng - pl.yaw) & 4095;
        screen_tint(pl.hurt * 3, 0, 0, 1, 1);
        hud_arrow(160 + (isin(a) * 56 >> 12), 120 - (icos(a) * 56 >> 12), 10, a, 255, 60, 40, 0);
    }

    if (msgTime) print_centered(sMsg, msgText);
    prompt = goal_prompt();
    if (prompt && pl.health > 0) print_centered(sPrompt, prompt);
    else if (alarm && alarmT && (frame & 32)) print_centered(sPrompt, "ALARM!");
}

/* ================================================================== Mission */

static void mission_start(void)
{
    int i;
    pl.body.pos.vx = missionStart.x;
    pl.body.pos.vy = missionStart.y;
    pl.body.pos.vz = missionStart.z;
    pl.body.radius = 40;
    pl.body.height = 220;
    pl.body.step = 52;
    pl.body.vy = 0;
    level_place(&lvl, &pl.body);
    pl.yaw = missionStart.ang;
    pl.pitch = 0;
    pl.health = 100;
    pl.weapon = pl.want = W_RIFLE;
    pl.clip[W_RIFLE] = 5;
    pl.reserve[W_RIFLE] = 25;
    pl.clip[W_SMG] = 32;
    pl.reserve[W_SMG] = 64;
    pl.grenades = 3;
    start_act(ACT_RAISE, 20);
    pl.cool = pl.kick = pl.flash = pl.hurt = pl.shake = pl.deadT = pl.moving = pl.turn = 0;
    pl.shots = pl.hits = pl.kills = 0;

    for (i = 0; i < NENEMY; i++) {
        const MEnemy *m = &missionEnemies[i];
        Enemy *e = &foes[i];
        e->body.pos.vx = m->x;
        e->body.pos.vy = m->y;
        e->body.pos.vz = m->z;
        e->body.radius = 36;
        e->body.height = 220;
        e->body.step = 52;
        e->body.vy = 0;
        level_place(&lvl, &e->body);
        e->kind = m->weapon;
        skel_init(&e->skel, &meshSoldier[e->kind], soldierBones, NB);
        e->skelDirty = 1;
        e->lastPose = P_READY;
        e->poseT = 48;
        e->hidden = 0;
        pose_set(e->skel.rot, P_READY);
        e->state = E_GUARD;
        e->timer = rnd(200);
        e->hp = 100;
        e->yaw = e->wantYaw = e->homeYaw = m->ang;
        e->alert = e->see = e->react = e->cool = e->burst = e->strafe = e->strafeT = 0;
        e->seenAgo = 1000;
        e->walk = rnd(4096);
        e->drop = 0;
        e->kneel = e->kind == 0 && (i % 3) == 1;
        e->flash = e->stuck = e->dieKind = 0;
        e->homeX = m->x;
        e->homeZ = m->z;
        e->patX = m->px;
        e->patZ = m->pz;
        e->patrol = m->px || m->pz;
        e->patLeg = 0;
        e->lastX = e->lastZ = 0;
    }
    for (i = 0; i < MAX_PICKUPS; i++) pickups[i].active = 0;
    for (i = 0; i < MISSION_PICKUPS; i++) {
        VECTOR p;
        p.vx = missionPickups[i].x;
        p.vy = missionPickups[i].y;
        p.vz = missionPickups[i].z;
        spawn_pickup(&p, missionPickups[i].kind);
    }
    for (i = 0; i < MAX_NADES; i++) nades[i].active = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    for (i = 0; i < MISSION_GOALS; i++) {
        Goal *g = &goals[i];
        g->done = g->charge = g->timer = 0;
        g->at.vx = missionGoals[i].x;
        g->at.vy = missionGoals[i].y;
        g->at.vz = missionGoals[i].z;
        g->prop = g->at;
        if (missionGoals[i].kind == G_GUN || missionGoals[i].kind == G_AMMO) {
            const MPos *p = &missionProps[missionGoals[i].kind == G_GUN ? 0 : 2];
            g->prop.vx = p->x;
            g->prop.vy = p->y;
            g->prop.vz = p->z;
        }
    }
    alarm = alarmT = 0;
    sound_stop(VOICE_ALARM);
    missionTime = 0;
    seeNext = 0;
    message("KAP MORRA - DIE FESTUNG IST IM NORDEN");
}

static void play_step(void)
{
    int i;
    missionTime++;
    if (msgTime) msgTime--;
    player_update();
    /* Sichtpruefung reihum: zwei Gegner pro Schritt */
    for (i = 0; i < 2; i++) {
        enemy_check(&foes[seeNext]);
        seeNext = (seeNext + 1) % NENEMY;
    }
    for (i = 0; i < NENEMY; i++) {
        Enemy *e = &foes[i];
        /* weit weg und ausser Sicht: schlafen (spart Rechenzeit) */
        if (e->state <= E_PATROL && !level_sector_visible(&lvl, e->body.sector, pl.body.sector) &&
            dist2d(e->body.pos.vx - pl.body.pos.vx, e->body.pos.vz - pl.body.pos.vz) > 4000) continue;
        enemy_step(e);
    }
    nades_update();
    goals_update();
    fx_update();
}

/* ================================================================== Bildschirme */

static void draw_title(void)
{
    hud_panel(40, 40, 240, 168, 1);
    FntPrint(sMenu, "\n            STURMFLUT\n");
    FntPrint(sMenu, "    DIE FESTUNG AUF KAP MORRA\n\n\n");
    if (menuPage == 0) {
        FntPrint(sMenu, "   %c MISSION STARTEN\n\n", menuSel == 0 ? '>' : ' ');
        FntPrint(sMenu, "   %c SCHWIERIGKEIT: %s\n\n", menuSel == 1 ? '>' : ' ', diffName[difficulty]);
        FntPrint(sMenu, "   %c STEUERUNG\n", menuSel == 2 ? '>' : ' ');
    } else {
        FntPrint(sMenu, " STEUERKREUZ  GEHEN, DREHEN\n");
        FntPrint(sMenu, " L1 / R1      SEITWAERTS\n");
        FntPrint(sMenu, " L2 / R2      HOCH / RUNTER SEHEN\n");
        FntPrint(sMenu, " X            SCHIESSEN, WERFEN\n");
        FntPrint(sMenu, " VIERECK      NACHLADEN\n");
        FntPrint(sMenu, " DREIECK      WAFFE WECHSELN\n");
        FntPrint(sMenu, " KREIS        BENUTZEN\n");
        FntPrint(sMenu, " START        PAUSE, AUFTRAEGE\n");
    }
}

static void title_input(void)
{
    if (menuPage) {
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) {
            menuPage = 0;
            sound_fx(&sndMove, 0x2000);
        }
        return;
    }
    if (pad_repeat(0, PADLup) && menuSel > 0) { menuSel--; sound_fx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown) && menuSel < 2) { menuSel++; sound_fx(&sndMove, 0x2000); }
    if (menuSel == 1 && pad_pressed(0, PADLleft) && difficulty > 0) { difficulty--; sound_fx(&sndMove, 0x2000); }
    if (menuSel == 1 && pad_pressed(0, PADLright) && difficulty < 2) { difficulty++; sound_fx(&sndMove, 0x2000); }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 0) { state = S_BRIEF; stateTime = 0; }
        else if (menuSel == 1) difficulty = (difficulty + 1) % 3;
        else menuPage = 1;
    }
}

static void draw_brief(void)
{
    hud_panel(16, 20, 288, 200, 1);
    FntPrint(sMenu, "  EINSATZBEFEHL: KAP MORRA\n\n");
    FntPrint(sMenu, " DIE GRAUMAENTEL HABEN AUF DEM KAP\n");
    FntPrint(sMenu, " EINE KUESTENBATTERIE GEBAUT. SIE\n");
    FntPrint(sMenu, " BESCHIESST JEDE NACHT DIE BOOTE\n");
    FntPrint(sMenu, " DER INSELN. DU LANDEST ALLEIN.\n\n");
    FntPrint(sMenu, " AUFTRAEGE (REIHENFOLGE FREI):\n");
    FntPrint(sMenu, " - DAS GESCHUETZ AUF DER PLATTFORM\n");
    FntPrint(sMenu, "   SPRENGEN\n");
    FntPrint(sMenu, " - DAS MUNITIONSLAGER IM FELS\n");
    FntPrint(sMenu, "   SPRENGEN\n");
    FntPrint(sMenu, " - IM FUNKRAUM DER FLOTTE DAS\n");
    FntPrint(sMenu, "   ZEICHEN GEBEN\n");
    FntPrint(sMenu, " - ZURUECK ZUM BOOT AM STRAND\n\n");
    FntPrint(sMenu, "        X = LOS GEHTS\n");
}

static void draw_pause(void)
{
    static const char *const names[4] = { "GESCHUETZ SPRENGEN", "MUNITIONSLAGER SPRENGEN", "FUNKSPRUCH ABSETZEN", "MIT DEM BOOT ENTKOMMEN" };
    int i;
    hud_panel(40, 50, 240, 140, 1);
    FntPrint(sMenu, "\n              PAUSE\n\n");
    for (i = 0; i < MISSION_GOALS; i++)
        FntPrint(sMenu, "   %s %s\n", goals[i].done ? "[X]" : "[ ]", names[missionGoals[i].kind]);
    FntPrint(sMenu, "\n   GEGNER AUSGESCHALTET: %d / %d\n", pl.kills, NENEMY);
    FntPrint(sMenu, "\n   START = WEITER\n   SELECT = MISSION ABBRECHEN\n");
}

static void draw_end(int won)
{
    int secs = missionTime / 60, acc = pl.shots ? pl.hits * 100 / pl.shots : 0;
    hud_panel(40, 40, 240, 160, 1);
    if (won) {
        FntPrint(sMenu, "\n         MISSION ERFUELLT\n\n");
        FntPrint(sMenu, "   DAS BOOT LEGT AB. HINTER DIR\n   BRENNT KAP MORRA.\n\n");
    } else {
        FntPrint(sMenu, "\n            GEFALLEN\n\n\n\n");
    }
    /* FntPrint kennt keine fuehrenden Nullen und kein %% */
    FntPrint(sMenu, "   ZEIT             %d:%s%d\n", secs / 60, secs % 60 < 10 ? "0" : "", secs % 60);
    FntPrint(sMenu, "   GEGNER           %d / %d\n", pl.kills, NENEMY);
    FntPrint(sMenu, "   TREFFERQUOTE     %d%c\n", acc, 37);
    FntPrint(sMenu, "   SCHWIERIGKEIT    %s\n\n", diffName[difficulty]);
    if (won) {
        const char *rank = pl.kills >= NENEMY - 2 && acc >= 50 ? "TAPFERKEITSORDEN" : pl.kills >= NENEMY / 2 ? "KUESTENSTERN" : "ERINNERUNGSSPANGE";
        FntPrint(sMenu, "   AUSZEICHNUNG: %s\n\n", rank);
    }
    FntPrint(sMenu, "  X = %s  KREIS = TITEL\n", won ? "NOCHMAL" : "NEUER VERSUCH");
}

/* ================================================================== Hauptschleife */

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_ATLAS, &atlasTex);
    gfx_load_tim((u_long *)ASSET_FX, &fxTex);
    pano_init(&sky, (u_long *)ASSET_PANO, 2, 84);
    mesh_load(&meshSoldier[0], (u_long *)ASSET_GRAUMANTEL);
    mesh_load(&meshSoldier[1], (u_long *)ASSET_GRAUMANTEL_MP);
    mesh_load(&meshSoldierLod[0], (u_long *)ASSET_GRAUMANTEL_LOD);
    mesh_load(&meshSoldierLod[1], (u_long *)ASSET_GRAUMANTEL_MP_LOD);
    mesh_load(&meshFp[W_RIFLE], (u_long *)ASSET_FP_KARABINER);
    mesh_load(&meshFp[W_SMG], (u_long *)ASSET_FP_MP);
    mesh_load(&meshFp[W_NADE], (u_long *)ASSET_FP_GRANATE);
    mesh_load(&meshNade, (u_long *)ASSET_GRANATE);
    mesh_load(&meshPickup[0], (u_long *)ASSET_VERBAND);
    mesh_load(&meshPickup[1], (u_long *)ASSET_MUNITION);
    mesh_load(&meshPickup[2], (u_long *)ASSET_GRANATKISTE);
    mesh_load(&meshCharge, (u_long *)ASSET_LADUNG);
    mesh_load(&meshGun[0], (u_long *)ASSET_GESCHUETZ);
    mesh_load(&meshGun[1], (u_long *)ASSET_GESCHUETZ_WRACK);
    mesh_load(&meshRadio, (u_long *)ASSET_FUNKGERAET);
    mesh_load(&meshCrates[0], (u_long *)ASSET_KISTEN);
    mesh_load(&meshCrates[1], (u_long *)ASSET_KISTEN_WRACK);
    mesh_load(&meshBoat, (u_long *)ASSET_BOOT);
    sound_load_vag((u_char *)ASSET_RIFLE, &sndRifle);
    sound_load_vag((u_char *)ASSET_SMG, &sndSmg);
    sound_load_vag((u_char *)ASSET_BOLT, &sndBolt);
    sound_load_vag((u_char *)ASSET_RELOAD, &sndReload);
    sound_load_vag((u_char *)ASSET_EMPTY, &sndEmpty);
    sound_load_vag((u_char *)ASSET_RICOCHET, &sndRicochet);
    sound_load_vag((u_char *)ASSET_BLAST, &sndBlast);
    sound_load_vag((u_char *)ASSET_CLINK, &sndClink);
    sound_load_vag((u_char *)ASSET_GRUNT, &sndGrunt);
    sound_load_vag((u_char *)ASSET_CRY, &sndCry);
    sound_load_vag((u_char *)ASSET_HURT2, &sndHurt);
    sound_load_vag((u_char *)ASSET_BEEP, &sndBeep);
    sound_load_vag((u_char *)ASSET_MORSE, &sndMorse);
    sound_load_vag((u_char *)ASSET_ALARM, &sndAlarm);
    sound_load_vag((u_char *)ASSET_SURF, &sndSurf);
    sound_load_vag((u_char *)ASSET_PICKUP, &sndPickup);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

int main(void)
{
    int i, steps;
    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();
    music_init();
    load_assets();
    if (level_load(&lvl, (u_long *)ASSET_FESTUNG, &atlasTex) != 0) {
        while (1) {
            FntPrint(-1, "LEVEL FEHLT");
            gfx_frame_end();
        }
    }
    r3d_set_projection(pano_projection(&sky));
    r3d_set_near(12);
    r3d_set_clip(1);
    r3d_set_draw_distance(8000);
    sMsg = gfx_text_open(8, 44, 304, 16);
    sPrompt = gfx_text_open(8, 170, 304, 24);
    sMenu = gfx_text_open(24, 48, 280, 176);

    /* Kulissen und Lampen: Sektor einmal bestimmen (fuer die Sichtbarkeit) */
    for (i = 0; i < MISSION_PROPS; i++) {
        VECTOR p;
        p.vx = missionProps[i].x;
        p.vy = missionProps[i].y;
        p.vz = missionProps[i].z;
        propSector[i] = level_sector_at(&lvl, &p);
    }
    for (i = 0; i < MISSION_LAMPS; i++) {
        VECTOR p;
        p.vx = missionLamps[i].x;
        p.vy = missionLamps[i].y;
        p.vz = missionLamps[i].z;
        lampSector[i] = level_sector_at(&lvl, &p);
    }
    mission_start();
    sound_play(&sndSurf, VOICE_SURF, 0x0c00);
    state = S_TITLE;

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 3) steps = 3;
        if (!music_playing() && state != S_PLAY && state != S_PAUSE) music_play(&song, 1);

        switch (state) {
        case S_TITLE:
            frame += steps;
            title_input();
            draw_world(1);
            draw_title();
            break;
        case S_BRIEF:
            frame += steps;
            if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
                sound_fx(&sndSelect, 0x2800);
                mission_start();
                music_stop();
                state = S_PLAY;
                stateTime = 0;
            }
            draw_world(1);
            draw_brief();
            break;
        case S_PLAY:
            for (i = 0; i < steps && state == S_PLAY; i++) {
                frame++;
                play_step();
            }
            if (state == S_PLAY && pad_pressed(0, PADstart)) {
                state = S_PAUSE;
                sound_fx(&sndMove, 0x2000);
            }
            draw_world(0);
            draw_viewmodel();
            draw_hud();
            break;
        case S_PAUSE:
            if (pad_pressed(0, PADstart)) state = S_PLAY;
            else if (pad_pressed(0, PADselect)) {
                state = S_TITLE;
                sound_stop(VOICE_ALARM);
            }
            draw_world(0);
            draw_viewmodel();
            draw_pause();
            break;
        case S_DEAD:
        case S_WON:
            for (i = 0; i < steps; i++) {
                frame++;
                stateTime++;
                pl.deadT++;
                fx_update();
                nades_update();
            }
            if (stateTime > 60) {
                if (pad_pressed(0, PADRdown)) {
                    sound_fx(&sndSelect, 0x2800);
                    mission_start();
                    music_stop();
                    state = S_PLAY;
                } else if (pad_pressed(0, PADRright)) {
                    state = S_TITLE;
                    sound_stop(VOICE_ALARM);
                }
            }
            draw_world(0);
            if (state == S_DEAD) screen_tint(40, 0, 0, 1, 1);
            if (stateTime > 50) draw_end(state == S_WON);
            break;
        }
        gfx_frame_end();
    }
    return 0;
}
