/*
 * UHRWERK - Flipper in 3D - Vorlage der PS1 IDE
 *
 * Ein Flippertisch im Inneren einer alten Uhr: drei Zahnrad-Bumper, die Bahnen Z E I T, vier
 * Fallziele, zwei Glocken, die Unruh in der rechten Gasse, eine Drahtrampe ueber die Bumper und
 * die Kuckucksuhr mit ihrer Mulde. Jedes erfuellte Ziel stellt die Uhr in der Mitte eine Stunde
 * weiter; um sechs gibt es eine Extrakugel, um Mitternacht startet die Kuckucksuhr den Multiball
 * mit drei Kugeln und dem Jackpot auf der Rampe. Bis zu vier Spieler, drei Kugeln je Spieler.
 *
 * Steuerung:  L1 / L2 / links  = linker Flipper     R1 / R2 / Kreis = rechter Flipper
 *             X halten         = Abschuss spannen,  loslassen = Kugel abschiessen
 *             Dreieck          = am Tisch ruetteln (zu oft: TILT)
 *             SELECT           = Kamera (Kugel folgen / ganzer Tisch), START = Pause
 *
 * Was hier gezeigt wird:
 *   - der Tisch als Daten (src/table.h, erzeugt von tools/gen-assets/pinball-table.js): Waende als
 *     Strecken mit Dicke, Pfosten und Bumper als Kreise, Kontakte im Boden als Linien, Lampen,
 *     der Weg der Drahtrampe und ein Raster, das zu jeder Zelle die nahen Waende auflistet.
 *     Derselbe Generator malt das Spielfeld (tisch.png) und baut die Waende als Mesh
 *   - Kugelphysik in Festkomma (1/256 Einheit) mit 60 Schritten pro Sekunde und Teilschritten je
 *     nach Tempo, damit eine schnelle Kugel nicht durch eine Wand rutscht; Abprall je nach Material,
 *     Bumper und Schleudern geben Schwung dazu, Kugeln stossen sich gegenseitig
 *   - Flipper als drehende Strecken mit dickem Drehpunkt und duenner Spitze: die Geschwindigkeit
 *     des Flippers an der Stelle, an der er die Kugel trifft, geht in den Stoss ein - wer frueh
 *     oder spaet schlaegt, schiesst in eine andere Richtung
 *   - Einweg-Klappe oben an der Abschussbahn, Fallziele, die nach einem Treffer verschwinden, die
 *     Unruh, die sich je nach Tempo dreht, die Mulde, die die Kugel faengt und wieder auswirft, und
 *     die Rampe als vorgegebener Weg in der Luft
 *   - Lampen als additiv gemischte Lichtflecken auf dem Spielfeld (ein Mesh, das jedes Bild nur
 *     die leuchtenden Lampen enthaelt), Anzeige mit Punktmatrix-Ziffern und -Woertern
 *   - Regeln: Skill Shot, Bahnwechsel mit den Flippern, Bonus-Multiplikator, Stunden auf der Uhr,
 *     Extrakugel, Multiball mit Jackpot, Kugelretter, Ruetteln und TILT, Bonus am Ende der Kugel,
 *     Bestenliste mit Namen auf der Memory Card, Musik als XA und Geraeusche als VAG
 *
 * Einheiten: der Tisch ist 512 breit (x) und 1024 lang (z, 0 = unten bei den Flippern), die Kugel
 * hat den Radius 12. Die Hoehe zeigt nach oben; gezeichnet wird mit y = -Hoehe, weil y auf der
 * PlayStation nach unten zeigt. Winkel: 4096 = 360 Grad, 0 = +z (den Tisch hinauf), 1024 = +x.
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/hud.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "table.h"

#define iabs(a) ((a) < 0 ? -(a) : (a))

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static long clampl(long v, long lo, long hi) { return v < lo ? lo : v > hi ? hi : v; }

static int isqrt(unsigned long v)
{
    unsigned long r = 0, b = 1UL << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return (int)r;
}

static unsigned long rndState = 12345;
static int rnd(int n)                           /* 0 .. n-1 */
{
    rndState = rndState * 1103515245UL + 12345UL;
    return (int)((rndState >> 16) % (unsigned long)n);
}

/* ================================================================== Spieler und Bestenliste */

#define MAX_PLAYERS 4
#define BALLS_PER_GAME 3
typedef struct {
    long score;
    int  ball;                  /* die wievielte Kugel (1..3)                     */
    int  extra;                 /* Extrakugeln, die noch warten                   */
    int  hours;                 /* Stunden auf der Uhr (0..12)                    */
    int  extraDone;             /* die Extrakugel um sechs gab es schon           */
    long jackpot;               /* Wert des naechsten Jackpots                    */
} Player;
static Player players[MAX_PLAYERS];
static int numPlayers = 1, cur;

#define NBEST 5
#define SAVE_VERSION 1
typedef struct {
    char name[4];
    long score;
} BestEntry;
typedef struct {
    u_char version, pad0, pad1, pad2;
    BestEntry best[NBEST];
    u_short games, pad3;
} SaveData;
static SaveData save;
static int cardMsg, cardMsgT, saveDirty;
static const CardSave saveFile = { "BESLES-99999UHRWERK", "UHRWERK FLIPPER", (u_long *)ASSET_ICON };

static void best_defaults(void)
{
    static const char *const names[NBEST] = { "UHR", "ZAP", "TIK", "TAK", "KUK" };
    int i, k;
    for (i = 0; i < NBEST; i++) {
        for (k = 0; k < 3; k++) save.best[i].name[k] = names[i][k];
        save.best[i].name[3] = 0;
        save.best[i].score = 500000L - i * 100000L;
    }
}

/* ================================================================== Assets und Klang */

enum { M_WAENDE, M_RAMPE, M_FLIPPER, M_BUMPER, M_FALLZIEL, M_GLOCKE, M_UNRUH, M_HALTER, M_KLAPPE,
       M_UHR, M_KUCKUCK, M_STUNDE, M_MINUTE, M_STOESSEL, M_COUNT };
static Mesh meshes[M_COUNT];
static GfxTexture tischTex, tischTex2, logoTex, glowTex, glowAdd, digitTex, wordTex;
static SoundSample sndFlipper, sndBumper, sndSling, sndKontakt, sndFallziel, sndGlocke, sndUnruh,
                   sndMulde, sndAuswurf, sndKuckuck, sndRampe, sndAbschuss, sndAus, sndTilt, sndJackpot,
                   sndExtra, sndGong, sndGerettet, sndBonus, sndMove, sndSelect, sndBack, sndDeny;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackPlay = XATRACK_SPIEL;
static const XaTrack trackMidnight = XATRACK_MITTERNACHT;
static int musicOn = -1;

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }
static void sfx_vol(const SoundSample *s, int v) { sound_fx(s, clampi(v, 0x0800, 0x3fff)); }

static void music(int which)    /* 0 Titel, 1 Spiel, 2 Mitternacht, -1 aus */
{
    if (musicOn == which) return;
    music_stop();
    if (which == 0) music_play(&trackTitle, 1);
    if (which == 1) music_play(&trackPlay, 1);
    if (which == 2) music_play(&trackMidnight, 1);
    musicOn = which;
}


/* ================================================================== Lampen */

static u_char lampMode[L_COUNT];        /* 0 aus, 1 an, 2 blinkt langsam, 3 blinkt schnell   */
static u_char lampFlash[L_COUNT];       /* kurzes Aufleuchten (Bumper, Schleudern ...)        */
static u_char lampBright[L_COUNT];      /* aktuelle Helligkeit 0..255 (blendet weich)        */
static int frame;

enum { LAMP_OFF, LAMP_ON, LAMP_SLOW, LAMP_FAST };

static void lamps_fade(void)
{
    int i;
    for (i = 0; i < L_COUNT; i++) {
        int want = 0, b = lampBright[i];
        switch (lampMode[i]) {
        case LAMP_ON:   want = 255; break;
        case LAMP_SLOW: want = (frame & 32) ? 255 : 0; break;
        case LAMP_FAST: want = (frame & 8) ? 255 : 0; break;
        }
        if (lampFlash[i]) { want = 255; lampFlash[i]--; }
        if (want > b) { b += 80; if (b > want) b = want; }     /* an schnell, aus langsam wie eine Gluehlampe */
        else { b -= 28; if (b < want) b = want; }
        lampBright[i] = (u_char)b;
    }
}

static void flash(int lamp, int frames) { lampFlash[lamp] = (u_char)frames; }

/* ================================================================== Kugeln und Physik */

#define BALL_R      12
#define MAXBALLS    3
#define GRAV        79          /* 0.31 Einheiten je Schritt^2 (1/256)                   */
#define VMAX        11776       /* hoechstens 46 Einheiten je Schritt                    */
#define FL_W_UP     228         /* Flipper: Drehung je Schritt beim Hochschlagen (20 Grad) */
#define FL_W_DOWN   137         /* ... und beim Zurueckfallen (12 Grad)                  */
#define E_FLIP      51          /* Abprall am Flipper (256 = ganz)                       */
#define MU_FLIP     38          /* Griff des Gummis: so viel vom Gleiten geht verloren   */
#define KICK_BUMPER 2816        /* Bumper und Schleudern geben 11 bzw. 9 Einheiten dazu   */
#define KICK_SLING  2304
#define V_SLING     384         /* so schnell muss die Kugel kommen, damit die Schleuder ausloest */
#define V_RAMP      1792        /* Tempo die Gasse hinauf, das fuer die Rampe reicht     */
#define V_SAUCER    7680        /* langsamer als 30 Einheiten: die Mulde faengt die Kugel */

/* Abprall je Art (K_WALL ... K_BUMPER), 256 = ganz */
static const u_char elast[9] = { 108, 169, 82, 154, 77, 77, 102, 154, 128 };

enum { B_OFF, B_PLAY, B_RAMP, B_SAUCER };
typedef struct {
    int  state;
    long x, z;                  /* Mitte in 1/256 Einheit                                */
    long vx, vz;                /* Geschwindigkeit in 1/256 Einheit je Schritt           */
    long px, pz;                /* Lage vor dem Teilschritt (fuer die Kontakte)          */
    int  h;                     /* Hoehe der Kugelmitte ueber dem Spielfeld               */
    int  seg;                   /* Rampe: Stueck des Weges, Weg darin, Tempo (1/256)     */
    long segPos, rampV;
    int  still;                 /* Schritte fast ohne Bewegung (dann hilft ein Stups)    */
    int  autoT;                 /* > 0: wird gleich automatisch abgeschossen             */
} Ball;
static Ball balls[MAXBALLS];

typedef struct {
    long a16;                   /* Winkel * 16 (fuer die Teilschritte)                   */
    int  w;                     /* Drehung in diesem Schritt (+ = im Uhrzeigersinn)      */
    int  px, pz, rest, up;      /* Drehpunkt, Winkel unten und oben                      */
    int  held;
    long ux, uz;                /* Richtung zur Spitze (4096 = 1)                        */
} Flipper;
static Flipper flips[2];

static int  rampLen[NRAMP];             /* Laenge der Stuecke der Rampe (Einheiten)      */
static int  plungerPull;                /* 0..4096: so weit ist der Stoessel gespannt    */
static int  plungerKick;                /* Bilder, die der Stoessel nach vorn schnellt   */
static long hitSpeed;                   /* Aufprall-Tempo des letzten Treffers (1/256)   */

/* Spielzustand, den die Physik ausloest (siehe "Regeln") */
static void ev_bumper(int id);
static void ev_sling(int id);
static void ev_drop(int id);
static void ev_stand(int id);
static void ev_trigger(Ball *b, int t, int up);
static void ev_saucer(Ball *b);
static void ev_wall(int kind);
static int  dropUp[4];
static int  gateAng, gateW;             /* Klappe: Winkel und Schwung                   */

static void flipper_dir(Flipper *f)
{
    int a = (int)(f->a16 >> 4);
    f->ux = isin(a);
    f->uz = icos(a);
}

/* die Kugel prallt von einer Flaeche mit der Normalen n (4096 = 1) ab */
static void bounce(Ball *b, long nx, long nz, int e, long kick)
{
    long vn = (b->vx * nx + b->vz * nz) >> 12, out;
    hitSpeed = -vn;
    if (vn >= 0) return;
    out = (-vn * e >> 8) + kick;
    b->vx += (out - vn) * nx >> 12;
    b->vz += (out - vn) * nz >> 12;
}

/* Beruehrt die Kugel die Strecke s? Dann: Normale nach n, Lage ausserhalb nach (ox, oz) */
static int seg_contact(const Ball *b, const TSeg *s, long *nx, long *nz, long *ox, long *oz)
{
    long bx = b->x >> 4, bz = b->z >> 4;            /* 1/16 Einheit reicht hier */
    long dx = bx - s->x, dz = bz - s->z, t, qx, qz, ex, ez, rr, d2, d;
    t = (dx * s->ux + dz * s->uz) >> 12;
    if (t < 0) t = 0;
    else if (t > s->len) t = s->len;
    qx = s->x + (s->ux * t >> 12);
    qz = s->z + (s->uz * t >> 12);
    ex = bx - qx;
    ez = bz - qz;
    rr = (long)(BALL_R + s->r) << 4;
    if (ex >= rr || ex <= -rr || ez >= rr || ez <= -rr) return 0;
    d2 = ex * ex + ez * ez;
    if (d2 >= rr * rr) return 0;
    d = isqrt((unsigned long)d2);
    if (d < 1) { *nx = -s->uz; *nz = s->ux; }
    else { *nx = ex * 4096 / d; *nz = ez * 4096 / d; }
    *ox = (qx << 4) + (*nx * rr >> 8);
    *oz = (qz << 4) + (*nz * rr >> 8);
    return 1;
}

static int circ_contact(Ball *b, const TCirc *c, long *nx, long *nz)
{
    long ex = (b->x >> 4) - ((long)c->x << 4), ez = (b->z >> 4) - ((long)c->z << 4);
    long rr = (long)(BALL_R + c->r) << 4, d2, d;
    if (ex >= rr || ex <= -rr || ez >= rr || ez <= -rr) return 0;
    d2 = ex * ex + ez * ez;
    if (d2 >= rr * rr) return 0;
    d = isqrt((unsigned long)d2);
    if (d < 1) { *nx = 0; *nz = 4096; }
    else { *nx = ex * 4096 / d; *nz = ez * 4096 / d; }
    b->x = ((long)c->x << 8) + (*nx * rr >> 8);
    b->z = ((long)c->z << 8) + (*nz * rr >> 8);
    return 1;
}

/* Flipper als Strecke vom Drehpunkt zur Spitze, dick am Drehpunkt, duenn an der Spitze */
static void flipper_contact(Ball *b, const Flipper *f)
{
    const long L16 = (long)FL_LEN << 4;
    long bx = b->x >> 4, bz = b->z >> 4, px = (long)f->px << 4, pz = (long)f->pz << 4;
    long dx = bx - px, dz = bz - pz, t, qx, qz, ex, ez, rf, rr, d2, d, nx, nz, cx, cz, sx, sz, vn, vt;
    if (dx > L16 + 512 || dx < -L16 - 512 || dz > L16 + 512 || dz < -L16 - 512) return;
    t = clampl((dx * f->ux + dz * f->uz) >> 12, 0, L16);
    qx = px + (f->ux * t >> 12);
    qz = pz + (f->uz * t >> 12);
    ex = bx - qx;
    ez = bz - qz;
    rf = ((long)FL_R1 * (L16 - t) + (long)FL_R2 * t) * 16 / L16;       /* Dicke an dieser Stelle (1/16) */
    rr = ((long)BALL_R << 4) + rf;
    if (ex >= rr || ex <= -rr || ez >= rr || ez <= -rr) return;
    d2 = ex * ex + ez * ez;
    if (d2 >= rr * rr) return;
    d = isqrt((unsigned long)d2);
    if (d < 1) { nx = -f->uz; nz = f->ux; }
    else { nx = ex * 4096 / d; nz = ez * 4096 / d; }
    b->x = (qx << 4) + (nx * rr >> 8);
    b->z = (qz << 4) + (nz * rr >> 8);
    /* der Punkt der Oberflaeche, der die Kugel trifft, bewegt sich mit w * Abstand (quer dazu);
       101/4096 = 2 pi / 4096 Winkel * 16 (1/16 -> 1/256) */
    cx = qx - px + (nx * rf >> 12);
    cz = qz - pz + (nz * rf >> 12);
    sx = (long)f->w * cz * 101 >> 12;
    sz = -(long)f->w * cx * 101 >> 12;
    vn = ((b->vx - sx) * nx + (b->vz - sz) * nz) >> 12;
    if (vn >= 0) return;
    vn = vn * (256 + E_FLIP) >> 8;
    b->vx -= vn * nx >> 12;
    b->vz -= vn * nz >> 12;
    /* der Gummi greift: das Gleiten entlang des Flippers wird gebremst */
    vt = ((b->vx - sx) * -nz + (b->vz - sz) * nx) >> 12;
    vt = vt * MU_FLIP >> 8;
    b->vx -= vt * -nz >> 12;
    b->vz -= vt * nx >> 12;
}

/* Kontakte im Boden: hat die Kugelmitte eine der Linien gekreuzt? */
static void check_triggers(Ball *b)
{
    int t;
    long x0 = b->px >> 4, z0 = b->pz >> 4, x1 = b->x >> 4, z1 = b->z >> 4;
    for (t = 0; t < T_COUNT; t++) {
        const TTrig *g = &tTrigs[t];
        long ax = (long)g->x0 << 4, az = (long)g->z0 << 4, dx = (long)(g->x1 - g->x0) << 4, dz = (long)(g->z1 - g->z0) << 4;
        long s0, s1, p;
        long lo = dx < 0 ? ax + dx : ax, hi = dx < 0 ? ax : ax + dx;
        if ((x0 < lo && x1 < lo) || (x0 > hi && x1 > hi)) continue;     /* ganz links oder rechts daneben */
        s0 = (dx * (z0 - az) - dz * (x0 - ax)) >> 4;
        s1 = (dx * (z1 - az) - dz * (x1 - ax)) >> 4;
        if ((s0 < 0) == (s1 < 0)) continue;
        p = ((x1 - ax) * dx + (z1 - az) * dz) >> 4;
        if (p < 0 || p > (dx * dx + dz * dz) >> 4) continue;
        ev_trigger(b, t, s1 >= 0);
    }
}

static long plunger_top(void) { return ((long)PLUNGE_Z - (plungerPull * 40 >> 12)) << 8; }

static void ball_substep(Ball *b, int n)
{
    long nx, nz, ox, oz;
    int gx, gz, c, k;
    b->px = b->x;
    b->pz = b->z;
    b->x += b->vx / n;
    b->z += b->vz / n;
    /* in der Abschussbahn liegt die Kugel unten auf dem Stoessel */
    if (b->x > ((long)LANE_X << 8) && b->z < plunger_top()) {
        b->z = plunger_top();
        if (b->vz < 0) b->vz = b->vz < -512 ? -b->vz / 4 : 0;
    }
    gx = clampi((int)(b->x >> (8 + CELL_SHIFT)), 0, GRID_X - 1);
    gz = clampi((int)(b->z >> (8 + CELL_SHIFT)), 0, GRID_Z - 1);
    c = gz * GRID_X + gx;
    for (k = tCell[c]; k < tCell[c + 1]; k++) {
        int e = tList[k];
        if (e & 0x8000) {
            const TCirc *o = &tCircs[e & 0x7fff];
            if (!circ_contact(b, o, &nx, &nz)) continue;
            if (o->k == K_BUMPER) {
                bounce(b, nx, nz, elast[K_BUMPER], KICK_BUMPER);
                ev_bumper(o->id);
            } else {
                bounce(b, nx, nz, elast[o->k], 0);
                ev_wall(o->k);
            }
            continue;
        } else {
            const TSeg *s = &tSegs[e];
            if (s->k == K_DROP && !dropUp[s->id]) continue;
            if (!seg_contact(b, s, &nx, &nz, &ox, &oz)) continue;
            if (s->k == K_GATE) {
                /* Einweg-Klappe: haelt nur Kugeln auf, die von oben links kommen */
                long bn = (-(long)s->uz * nx + (long)s->ux * nz) >> 12;
                long vn = (b->vx * nx + b->vz * nz) >> 12;
                if (bn <= 0 || vn >= 0) {
                    if (gateW < 40 && gateAng < 300) gateW = 120;           /* die Klappe schwingt auf */
                    continue;
                }
            }
            b->x = ox;
            b->z = oz;
            if (s->k == K_SLING) {
                long vn = -((b->vx * nx + b->vz * nz) >> 12);
                bounce(b, nx, nz, elast[K_SLING], vn > V_SLING ? KICK_SLING : 0);
                if (vn > V_SLING) ev_sling(s->id);
            } else {
                bounce(b, nx, nz, elast[s->k], 0);
                if (s->k == K_DROP) ev_drop(s->id);
                else if (s->k == K_STAND) ev_stand(s->id);
                else ev_wall(s->k);
            }
        }
    }
    flipper_contact(b, &flips[0]);
    flipper_contact(b, &flips[1]);
    check_triggers(b);
    /* die Mulde vor der Kuckucksuhr */
    {
        long ex = (b->x >> 8) - SAUCER_X, ez = (b->z >> 8) - SAUCER_Z;
        if (ex * ex + ez * ez < 100 && iabs(b->vx) + iabs(b->vz) < V_SAUCER) ev_saucer(b);
    }
}

/* zwei Kugeln stossen sich (gleiche Masse: sie tauschen das Tempo entlang der Verbindung) */
static void balls_collide(Ball *a, Ball *b)
{
    long ex = (a->x - b->x) >> 4, ez = (a->z - b->z) >> 4, rr = (long)BALL_R << 5, d2, d, nx, nz, push, vn;
    if (ex >= rr || ex <= -rr || ez >= rr || ez <= -rr) return;
    d2 = ex * ex + ez * ez;
    if (d2 >= rr * rr) return;
    d = isqrt((unsigned long)d2);
    if (d < 1) { nx = 4096; nz = 0; d = 0; }
    else { nx = ex * 4096 / d; nz = ez * 4096 / d; }
    push = (rr - d) * 8;                                     /* je die Haelfte, in 1/256 */
    a->x += nx * push >> 12; a->z += nz * push >> 12;
    b->x -= nx * push >> 12; b->z -= nz * push >> 12;
    vn = ((a->vx - b->vx) * nx + (a->vz - b->vz) * nz) >> 12;
    if (vn >= 0) return;
    vn = vn * 243 >> 8;                                      /* (1 + 0.9) / 2 */
    a->vx -= vn * nx >> 12; a->vz -= vn * nz >> 12;
    b->vx += vn * nx >> 12; b->vz += vn * nz >> 12;
}

/* die Rampe: die Kugel folgt dem Weg aus table.h, bergauf wird sie langsamer */
static void ramp_step(Ball *b)
{
    b->segPos += b->rampV;
    while (b->seg < NRAMP - 1 && b->segPos >= ((long)rampLen[b->seg] << 8)) {
        b->segPos -= (long)rampLen[b->seg] << 8;
        b->seg++;
    }
    if (b->seg >= NRAMP - 1) {
        /* unten angekommen: weiter auf dem Spielfeld in Richtung des letzten Stuecks */
        const short *p = tRamp[NRAMP - 2], *q = tRamp[NRAMP - 1];
        int len = rampLen[NRAMP - 2];
        b->state = B_PLAY;
        b->x = (long)q[0] << 8;
        b->z = (long)q[1] << 8;
        b->vx = (long)(q[0] - p[0]) * b->rampV / len;
        b->vz = (long)(q[1] - p[1]) * b->rampV / len;
        b->h = BALL_R;
        return;
    }
    {
        const short *p = tRamp[b->seg], *q = tRamp[b->seg + 1];
        int len = rampLen[b->seg];
        long f = b->segPos / len;                               /* 0..256 */
        b->x = ((long)p[0] << 8) + (q[0] - p[0]) * f;
        b->z = ((long)p[1] << 8) + (q[1] - p[1]) * f;
        b->h = p[2] + (int)(((q[2] - p[2]) * f) >> 8) + BALL_R;
        b->rampV -= (long)GRAV * (q[2] - p[2]) / len;
        if (b->rampV < 1024) b->rampV = 1024;
        if (b->rampV > 4096) b->rampV = 4096;
    }
}

static void physics_step(void)
{
    int i, j, s, n, moving = 0;
    long maxv = 0;
    for (i = 0; i < 2; i++) {
        Flipper *f = &flips[i];
        int target = f->held ? f->up : f->rest, d = target - (int)(f->a16 >> 4), sp = f->held ? FL_W_UP : FL_W_DOWN;
        f->w = d > sp ? sp : d < -sp ? -sp : d;
        if (f->w) moving = 1;
    }
    for (i = 0; i < MAXBALLS; i++) {
        Ball *b = &balls[i];
        long v;
        if (b->state == B_RAMP) { ramp_step(b); continue; }
        if (b->state != B_PLAY) continue;
        b->vz -= GRAV;
        b->vx -= b->vx * 5 >> 12;                               /* Luft und Rollen bremsen ein wenig */
        b->vz -= b->vz * 5 >> 12;
        b->vx = clampl(b->vx, -VMAX, VMAX);
        b->vz = clampl(b->vz, -VMAX, VMAX);
        v = isqrt((unsigned long)(b->vx * b->vx + b->vz * b->vz));
        if (v > VMAX) { b->vx = b->vx * VMAX / v; b->vz = b->vz * VMAX / v; v = VMAX; }
        if (v > maxv) maxv = v;
        /* liegt die Kugel irgendwo still (nicht auf dem Stoessel, nicht auf einem Flipper)? */
        if (v < 40 && b->x < ((long)LANE_X << 8) && !flips[0].held && !flips[1].held) {
            if (++b->still > 180) { b->vz += 640; b->vx += rnd(640) - 320; b->still = 0; }
        } else b->still = 0;
    }
    /* Teilschritte: hoechstens 5 Einheiten Weg je Teilschritt, mehr, solange ein Flipper schlaegt */
    n = (int)(maxv / 1280) + 1;
    if (moving && n < 4) n = 4;
    if (n > 12) n = 12;
    for (s = 0; s < n; s++) {
        for (i = 0; i < 2; i++) {
            Flipper *f = &flips[i];
            if (!f->w) continue;
            f->a16 += (long)f->w * 16 * (s + 1) / n - (long)f->w * 16 * s / n;
            flipper_dir(f);
        }
        for (i = 0; i < MAXBALLS; i++) if (balls[i].state == B_PLAY) ball_substep(&balls[i], n);
        for (i = 0; i < MAXBALLS; i++)
            for (j = i + 1; j < MAXBALLS; j++)
                if (balls[i].state == B_PLAY && balls[j].state == B_PLAY) balls_collide(&balls[i], &balls[j]);
    }
}

static void physics_init(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        Flipper *f = &flips[i];
        f->px = i ? FL_RX : FL_LX;
        f->pz = FL_Z;
        f->rest = i ? 4096 - FL_REST : FL_REST;
        f->up = i ? 4096 - FL_UP : FL_UP;
        f->a16 = (long)f->rest << 4;
        f->held = 0;
        f->w = 0;
        flipper_dir(f);
    }
    for (i = 0; i + 1 < NRAMP; i++) {
        long dx = tRamp[i + 1][0] - tRamp[i][0], dz = tRamp[i + 1][1] - tRamp[i][1], dh = tRamp[i + 1][2] - tRamp[i][2];
        rampLen[i] = isqrt((unsigned long)(dx * dx + dz * dz + dh * dh));
        if (rampLen[i] < 1) rampLen[i] = 1;
    }
}

/* ================================================================== Regeln */

enum { S_TITLE, S_RECORDS, S_PLAY, S_PAUSE, S_BONUS, S_NAME, S_OVER };
static int state, stateT, pauseFrom;

/* Woerter in worte.png: je Wort Spalte, Zeile und Breite (der Generator packt sie in Zeilen von 24
   Pixeln, damit das ganze Bild in eine Texture Page passt - tools/gen-assets/pinball-art.js) */
enum { W_JACKPOT, W_MITTERNACHT, W_EXTRABALL, W_SKILL, W_KUCKUCK, W_GERETTET, W_TILT, W_SPIELENDE,
       W_BONUS, W_REKORD, W_UHR, W_RAMPE, W_ZEIT, W_NOCHMAL, W_COUNT };
#define WORD_H 24
static const u_char wordUV[W_COUNT][3] = {
    { 0, 144, 133 }, { 0, 24, 193 }, { 0, 72, 163 }, { 0, 48, 169 }, { 0, 168, 133 }, { 0, 120, 145 }, { 136, 144, 67 },
    { 0, 96, 157 }, { 164, 72, 91 }, { 0, 0, 211 }, { 148, 120, 103 }, { 160, 96, 91 }, { 172, 48, 73 }, { 0, 192, 127 }
};
static int word = -1, wordT, wordAge;
static const char *msg;                 /* kleine Zeile unter dem Wort               */
static int msgT;

static void show_word(int w) { word = w; wordT = 100; wordAge = 0; }
static void show_msg(const char *s) { msg = s; msgT = 100; }

/* Zustand der aktuellen Kugel */
static int lanes;                       /* Bahnen Z E I T (Bits 0..3)                 */
static int mult;                        /* Bonus-Multiplikator 1..5                   */
static int skillLane, skillOn;          /* Skill Shot: diese Bahn, noch moeglich?     */
static int dropT;                       /* Fallziele stellen sich wieder auf          */
static int standLit;                    /* Glocken getroffen (Bits 0, 1)              */
static int spinnerLit;                  /* die Unruh zaehlt vierfach                  */
static int ballSaveT;                   /* > 0: Kugel wird noch gerettet, -1: startet beim Abschuss */
static int ballLaunched;                /* die Kugel hat die Abschussbahn verlassen   */
static int tiltMeter, tiltWarn, tilted;
static int multiball, launchQueue, launchT;
static int saucerT, saucerBall, saucerAward;    /* Mulde: Haltezeit (< 0: Sperre), welche Kugel, was es gibt */
static int birdT;                       /* der Kuckuck schaut heraus                  */
static int bonusBanks, bonusRamps, bonusLanes;          /* fuer den Bonus am Ende der Kugel */
static int spinAng, spinW, spinCount;   /* Unruh: Winkel, Schwung, halbe Drehungen    */
static int bumpT[3], slingT[2];         /* kurz angeschlagen (fuers Zeichnen)         */
static int hourAng, minuteAng;          /* Zeiger der Uhr (laufen weich nach)        */
static long bonusTotal, bonusShown;

static void add_score(long pts) { if (!tilted) players[cur].score += pts; }

static void add_hours(int n)
{
    Player *p = &players[cur];
    int before = p->hours;
    if (multiball || tilted) return;
    p->hours = clampi(p->hours + n, 0, 12);
    if (p->hours == before) return;
    if (before < 6 && p->hours >= 6 && !p->extraDone) {
        p->extraDone = 1;
        lampMode[L_EXTRA] = LAMP_ON;
        show_msg("EXTRAKUGEL AN DER KUCKUCKSUHR");
    } else if (p->hours == 12) show_msg("MITTERNACHT: AB IN DIE UHR!");
    else if (word < 0 || wordT < 40) show_word(W_UHR);
}

static void ev_wall(int kind) { (void)kind; if (hitSpeed > 1200) sfx_vol(&sndKontakt, (int)(hitSpeed * 2)); }

static void ev_bumper(int id)
{
    add_score(100);
    flash(L_BUMP0 + id, 6);
    bumpT[id] = 8;
    skillOn = 0;
    sfx(&sndBumper);
}

static void ev_sling(int id)
{
    add_score(10);
    flash(L_SLING_L + id, 5);
    slingT[id] = 6;
    sfx(&sndSling);
}

static void ev_drop(int id)
{
    int i, n = 0;
    dropUp[id] = 0;
    add_score(500);
    sfx(&sndFallziel);
    for (i = 0; i < 4; i++) n += dropUp[i];
    if (n == 0) {
        add_score(5000);
        bonusBanks++;
        add_hours(2);
        dropT = 90;                                     /* gleich stehen sie wieder auf */
    }
}

static void ev_stand(int id)
{
    add_score(1000);
    sfx(&sndGlocke);
    standLit |= 1 << id;
    if (standLit == 3) {
        add_score(4000);
        add_hours(1);
        standLit = 0;
        spinnerLit = 1;
    }
}

static void lanes_complete(void)
{
    add_score(5000);
    bonusLanes++;
    lanes = 0;
    if (mult < 5) mult++;
    spinnerLit = 1;
    show_word(W_ZEIT);
    show_msg(mult == 5 ? "BONUS 5X - MEHR GEHT NICHT" : mult == 4 ? "BONUS 4X" : mult == 3 ? "BONUS 3X" : "BONUS 2X");
    sfx(&sndExtra);
}

static void ev_trigger(Ball *b, int t, int up)
{
    switch (t) {
    case T_LANE0: case T_LANE1: case T_LANE2: case T_LANE3:
        if (up) break;                                  /* zaehlt beim Herunterrollen */
        add_score(500);
        sfx(&sndKontakt);
        if (skillOn && t - T_LANE0 == skillLane) {
            add_score(25000);
            show_word(W_SKILL);
            sfx(&sndJackpot);
        }
        skillOn = 0;
        lanes |= 1 << (t - T_LANE0);
        if (lanes == 15) lanes_complete();
        break;
    case T_INLANE_L: case T_INLANE_R:
        if (up) break;
        add_score(1000);
        flash(t == T_INLANE_L ? L_INLANE_L : L_INLANE_R, 20);
        sfx(&sndKontakt);
        break;
    case T_OUTLANE_L: case T_OUTLANE_R:
        if (up) break;
        add_score(2000);
        flash(t == T_OUTLANE_L ? L_OUTLANE_L : L_OUTLANE_R, 30);
        sfx(&sndKontakt);
        break;
    case T_RAMP:
        if (!up) break;
        /* schnell genug die Gasse hinauf? Dann faehrt die Kugel auf die Drahtrampe */
        if (((b->vx * isin(LANE_ANG) + b->vz * icos(LANE_ANG)) >> 12) < V_RAMP) break;
        b->state = B_RAMP;
        b->seg = 0;
        b->segPos = 0;
        b->rampV = clampl(isqrt((unsigned long)(b->vx * b->vx + b->vz * b->vz)) * 3 / 4, 2560, 3584);
        bonusRamps++;
        sfx(&sndRampe);
        if (multiball) {
            add_score(players[cur].jackpot);
            players[cur].jackpot += 25000;
            show_word(W_JACKPOT);
            sfx(&sndJackpot);
        } else {
            add_score(5000);
            show_word(W_RAMPE);
            add_hours(1);
        }
        break;
    case T_SPINNER:
        /* die Unruh dreht sich so schnell, wie die Kugel durchfaehrt */
        spinW = clampi((int)((iabs(b->vx) + iabs(b->vz)) >> 5), 60, 420) * (up ? 1 : -1);
        break;
    case T_SHOOTER:
        if (!up || ballLaunched) break;
        ballLaunched = 1;
        if (ballSaveT < 0) ballSaveT = 600;             /* 10 Sekunden Kugelretter */
        break;
    }
}

static void ev_saucer(Ball *b)
{
    Player *p = &players[cur];
    if (b->state != B_PLAY || saucerT != 0) return;     /* < 0: eben erst ausgeworfen */
    b->state = B_SAUCER;
    b->x = (long)SAUCER_X << 8;
    b->z = (long)SAUCER_Z << 8;
    b->vx = b->vz = 0;
    saucerBall = (int)(b - balls);
    saucerT = 80;
    birdT = 70;
    add_score(3000);
    sfx(&sndMulde);
    flash(L_SAUCER, 40);
    saucerAward = 0;
    if (lampMode[L_EXTRA] == LAMP_ON) {
        lampMode[L_EXTRA] = LAMP_OFF;
        p->extra++;
        show_word(W_EXTRABALL);
        sfx(&sndExtra);
        saucerT = 140;
    } else if (p->hours == 12 && !multiball && !tilted) {
        /* Mitternacht: zwoelf Schlaege und drei Kugeln */
        saucerAward = 1;
        saucerT = 200;
        show_word(W_MITTERNACHT);
        show_msg("MULTIBALL - JACKPOT AUF DER RAMPE");
        sfx(&sndGong);
        music(-1);
    } else {
        show_word(W_KUCKUCK);
        sfx(&sndKuckuck);
    }
}

/* ================================================================== Kugeln ins Spiel bringen */

static int balls_in_play(void)
{
    int i, n = 0;
    for (i = 0; i < MAXBALLS; i++) if (balls[i].state != B_OFF) n++;
    return n;
}

/* eine Kugel auf den Stoessel legen; autoT > 0: der Automat schiesst sie ab */
static int ball_place(int autoT)
{
    int i;
    for (i = 0; i < MAXBALLS; i++) {
        Ball *b = &balls[i];
        if (b->state != B_OFF) continue;
        b->state = B_PLAY;
        b->x = (long)PLUNGE_X << 8;
        b->z = (long)PLUNGE_Z << 8;
        b->vx = b->vz = 0;
        b->h = BALL_R;
        b->still = 0;
        b->autoT = autoT;
        return i;
    }
    return -1;
}

static void lamps_for_ball(void)
{
    int i;
    for (i = 0; i < L_COUNT; i++) { lampMode[i] = LAMP_OFF; lampFlash[i] = 0; }
}

static void ball_start(void)
{
    int i;
    for (i = 0; i < MAXBALLS; i++) balls[i].state = B_OFF;
    for (i = 0; i < 4; i++) dropUp[i] = 1;
    lanes = 0;
    mult = 1;
    skillLane = rnd(4);
    skillOn = 1;
    standLit = 0;
    spinnerLit = 0;
    ballSaveT = -1;
    ballLaunched = 0;
    tiltMeter = tiltWarn = tilted = 0;
    multiball = launchQueue = 0;
    saucerT = birdT = 0;
    bonusBanks = bonusRamps = bonusLanes = spinCount = 0;
    plungerPull = 0;
    lamps_for_ball();
    if (players[cur].extraDone && players[cur].hours >= 6 && players[cur].extra == 0) lampMode[L_EXTRA] = LAMP_OFF;
    ball_place(0);
    music(1);
    state = S_PLAY;
    stateT = 0;
}

static void start_game(void)
{
    int i;
    for (i = 0; i < MAX_PLAYERS; i++) {
        players[i].score = 0;
        players[i].ball = 1;
        players[i].extra = 0;
        players[i].hours = 0;
        players[i].extraDone = 0;
        players[i].jackpot = 50000;
    }
    cur = 0;
    rndState += (unsigned long)frame * 7919UL;
    save.games++;
    saveDirty = 1;
    hourAng = 0;
    ball_start();
}

static int nameFor, nameLen;            /* Namenseingabe: fuer welchen Spieler, Buchstaben */
static char nameBuf[4];

static int best_rank(long score)
{
    int i;
    for (i = 0; i < NBEST; i++) if (score > save.best[i].score) return i;
    return -1;
}

static void save_card(void)
{
    save.version = SAVE_VERSION;
    cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardMsgT = 150;
    if (cardMsg == CARD_OK) saveDirty = 0;
}

static void go_title(void);

/* nach der letzten Kugel: wer in die Bestenliste kommt, gibt seinen Namen ein */
static void next_name(void)
{
    while (++nameFor < numPlayers) {
        if (best_rank(players[nameFor].score) >= 0) {
            nameBuf[0] = 'A'; nameBuf[1] = nameBuf[2] = ' '; nameBuf[3] = 0;
            nameLen = 0;
            state = S_NAME;
            stateT = 0;
            show_word(W_REKORD);
            return;
        }
    }
    if (saveDirty) save_card();
    show_word(W_SPIELENDE);
    state = S_OVER;

    stateT = 0;
}

static void enter_name(void)
{
    int r = best_rank(players[nameFor].score), i;
    if (r >= 0) {
        for (i = NBEST - 1; i > r; i--) save.best[i] = save.best[i - 1];
        for (i = 0; i < 3; i++) save.best[r].name[i] = nameBuf[i];
        save.best[r].name[3] = 0;
        save.best[r].score = players[nameFor].score;
        saveDirty = 1;
    }
    next_name();
}

static void game_over(void)
{
    show_word(W_SPIELENDE);
    music(0);
    nameFor = -1;
    next_name();
}

/* Bonus gezaehlt: Extrakugel, naechster Spieler oder Ende */
static void after_bonus(void)
{
    Player *p = &players[cur];
    int i;
    if (p->extra > 0 && !tilted) {
        p->extra--;
        show_word(W_NOCHMAL);
        ball_start();
        return;
    }
    for (i = 0; i < numPlayers; i++) {
        cur = (cur + 1) % numPlayers;
        if (cur == 0) {
            int k;
            for (k = 0; k < numPlayers; k++) players[k].ball++;
        }
        if (players[cur].ball <= BALLS_PER_GAME) {
            hourAng = players[cur].hours * 4096 / 12 % 4096;
            ball_start();
            if (numPlayers > 1) show_msg(cur == 0 ? "SPIELER 1" : cur == 1 ? "SPIELER 2" : cur == 2 ? "SPIELER 3" : "SPIELER 4");
            return;
        }
    }
    game_over();
}

static void end_ball(void)
{
    bonusTotal = tilted ? 0 : ((long)players[cur].hours * 1000 + bonusBanks * 2500L + bonusRamps * 2000L + bonusLanes * 3000L + spinCount * 10L) * mult;
    bonusShown = 0;
    state = S_BONUS;
    stateT = 0;
    if (!tilted) show_word(W_BONUS);
}

static void ball_lost(Ball *b)
{
    int left;
    b->state = B_OFF;
    left = balls_in_play() + launchQueue;
    if (left == 0) {
        if (ballSaveT > 0 && !tilted) {
            ballSaveT = 0;
            show_word(W_GERETTET);
            sfx(&sndGerettet);
            ball_place(40);
            return;
        }
        sfx(&sndAus);
        end_ball();
        return;
    }
    if (multiball && left == 1) {
        /* Multiball vorbei: die Uhr faengt wieder bei null an */
        multiball = 0;
        players[cur].hours = 0;
        lampMode[L_JACKPOT] = LAMP_OFF;
        show_msg("DIE UHR BEGINNT VON VORN");
        music(1);
    }
}

/* ================================================================== Spielablauf in jedem Schritt */

static void nudge(int dx, int dz)
{
    int i;
    for (i = 0; i < MAXBALLS; i++)
        if (balls[i].state == B_PLAY && balls[i].x < ((long)LANE_X << 8)) { balls[i].vx += dx; balls[i].vz += dz; }
    tiltMeter += 70;
    if (tiltMeter > 150 && !tilted) {
        tiltMeter = 60;
        if (++tiltWarn >= 3) {
            tilted = 1;
            flips[0].held = flips[1].held = 0;
            show_word(W_TILT);
            show_msg("FLIPPER AUS - DIE KUGEL IST VERLOREN");
            for (i = 0; i < L_COUNT; i++) lampMode[i] = LAMP_OFF;
        } else show_msg("VORSICHT!");
        sfx(&sndTilt);
    }
}

static void play_lamps(void)
{
    const Player *p = &players[cur];
    int i;
    if (tilted) return;
    for (i = 0; i < 4; i++) {
        lampMode[L_LANE0 + i] = (lanes >> i) & 1 ? LAMP_ON : LAMP_OFF;
        if (skillOn && i == skillLane && !ballLaunched) lampMode[L_LANE0 + i] = LAMP_FAST;
        if (skillOn && i == skillLane && ballLaunched) lampMode[L_LANE0 + i] = LAMP_FAST;
        lampMode[L_DROP0 + i] = dropUp[i] ? LAMP_ON : LAMP_OFF;
        lampMode[L_MULT0 + i] = mult >= i + 2 ? LAMP_ON : LAMP_OFF;
    }
    for (i = 0; i < 12; i++) lampMode[L_HOUR0 + i] = i < p->hours ? LAMP_ON : i == p->hours ? LAMP_SLOW : LAMP_OFF;
    if (multiball) for (i = 0; i < 12; i++) lampMode[L_HOUR0 + i] = ((frame >> 2) % 12) == i ? LAMP_ON : LAMP_SLOW;
    lampMode[L_RAMP] = multiball ? LAMP_FAST : LAMP_SLOW;
    lampMode[L_JACKPOT] = multiball ? LAMP_FAST : LAMP_OFF;
    lampMode[L_SPINNER] = spinnerLit ? LAMP_ON : LAMP_OFF;
    lampMode[L_MIDNIGHT] = p->hours == 12 && !multiball ? LAMP_FAST : LAMP_OFF;
    lampMode[L_AGAIN] = p->extra > 0 ? LAMP_ON : ballSaveT > 0 ? LAMP_SLOW : LAMP_OFF;
    lampMode[L_STAND] = standLit == 3 ? LAMP_ON : standLit ? LAMP_SLOW : LAMP_OFF;
}

static void update_play(void)
{
    int i, held;
    Player *p = &players[cur];

    /* Flipper: links L1, L2 oder Steuerkreuz links; rechts R1, R2 oder Kreis */
    if (!tilted) {
        int l = pad_held(0, PADL1 | PADL2 | PADLleft), r = pad_held(0, PADR1 | PADR2 | PADRright);
        if ((l && !flips[0].held) || (r && !flips[1].held)) sfx(&sndFlipper);
        /* Bahnwechsel: jeder Druck schiebt die leuchtenden Bahnen (und den Skill Shot) weiter */
        if (pad_pressed(0, PADL1 | PADL2 | PADLleft)) { lanes = ((lanes >> 1) | (lanes << 3)) & 15; skillLane = (skillLane + 3) & 3; }
        if (pad_pressed(0, PADR1 | PADR2 | PADRright)) { lanes = ((lanes << 1) | (lanes >> 3)) & 15; skillLane = (skillLane + 1) & 3; }
        flips[0].held = l;
        flips[1].held = r;
    }
    /* Abschuss: X halten spannt den Stoessel, loslassen schiesst ab */
    held = pad_held(0, PADRdown | PADLdown);
    if (held && plungerPull < 4096) plungerPull += 4096 / 50;
    if (!held && plungerPull > 0) {
        long v = 2560 + (long)plungerPull * 7680 / 4096;            /* 10 .. 40 Einheiten je Schritt */
        for (i = 0; i < MAXBALLS; i++) {
            Ball *b = &balls[i];
            if (b->state == B_PLAY && b->x > ((long)LANE_X << 8) && b->z < plunger_top() + 1024) b->vz = v;
        }
        if (plungerPull > 600) sfx(&sndAbschuss);
        plungerPull = 0;
        plungerKick = 6;
    }
    /* Ruetteln */
    if (pad_pressed(0, PADRup)) nudge(rnd(512) - 256, 768);
    if (tiltMeter > 0) tiltMeter--;

    /* der Automat: Kugeln fuer den Multiball und den Kugelretter */
    for (i = 0; i < MAXBALLS; i++) {
        Ball *b = &balls[i];
        if (b->state == B_PLAY && b->autoT > 0 && --b->autoT == 0) { b->vz = 7424 + rnd(768); sfx(&sndAbschuss); }
    }
    if (launchQueue > 0 && --launchT <= 0) {
        if (ball_place(30) >= 0) launchQueue--;
        launchT = 70;
    }

    physics_step();

    /* unten raus (die Abschussbahn zaehlt nicht: dort liegt die Kugel auf dem Stoessel) */
    for (i = 0; i < MAXBALLS; i++)
        if (balls[i].state == B_PLAY && balls[i].z < ((long)DRAIN_Z << 8) && balls[i].x < ((long)LANE_X << 8)) ball_lost(&balls[i]);
    if (state != S_PLAY) return;

    /* die Mulde: Kugel halten, Kuckuck rufen lassen, auswerfen */
    if (saucerT > 0) {
        Ball *b = &balls[saucerBall];
        if (saucerAward == 1 && saucerT % 16 == 0 && saucerT > 40) flash(L_SAUCER, 8);
        if (--saucerT == 0) {
            if (saucerAward == 1) {
                multiball = 1;
                launchQueue = 2;
                launchT = 10;
                ballSaveT = 900;
                music(2);
            }
            b->state = B_PLAY;
            b->vx = 900 + rnd(200);
            b->vz = -2100;
            b->z -= 4 << 8;
            sfx(&sndAuswurf);
            saucerT = -30;                              /* eine halbe Sekunde nicht wieder fangen */
        }
    } else if (saucerT < 0) saucerT++;
    if (birdT > 0) birdT--;
    if (dropT > 0 && --dropT == 0) for (i = 0; i < 4; i++) dropUp[i] = 1;
    if (ballSaveT > 0 && ballLaunched) ballSaveT--;
    if (skillOn && ballLaunched && stateT > 600) skillOn = 0;

    /* die Unruh: dreht weiter und wird langsamer; jede halbe Drehung zaehlt */
    if (spinW) {
        int before = spinAng >> 11;
        spinAng = (spinAng + spinW) & 0xffff;
        if ((spinAng >> 11) != before) {
            add_score(spinnerLit ? 400 : 100);
            spinCount++;
            sfx_vol(&sndUnruh, 0x2000);
        }
        spinW = spinW * 61 / 64;
        if (iabs(spinW) < 12) spinW = 0;
    }
    /* die Klappe faellt nach dem Aufschwingen zurueck */
    gateAng += gateW;
    gateW -= 14;
    if (gateAng <= 0) { gateAng = 0; gateW = 0; }
    for (i = 0; i < 3; i++) if (bumpT[i]) bumpT[i]--;
    for (i = 0; i < 2; i++) if (slingT[i]) slingT[i]--;
    play_lamps();
    (void)p;
}

/* ================================================================== Kamera */

enum { CAM_FOLLOW, CAM_TABLE };
static int camMode = CAM_FOLLOW;
static long camFocus = 250L << 8;       /* weich nachgefuehrte Tiefe (z) des Blickpunkts */
static VECTOR camEye, camAt;

static void camera_update(void)
{
    long target = 300L << 8;
    int i, found = 0;
    if (state == S_TITLE || state == S_RECORDS || state == S_NAME || state == S_OVER) {
        /* Vorfuehrung: langsam den Tisch hinauf und wieder hinab */
        long t = isin(frame * 6) + 4096;                        /* 0..8192 */
        camEye.vx = 237 + (isin(frame * 4) >> 6);
        camEye.vy = -520;
        camEye.vz = 40 + (t * 380 >> 13) - 360;
        camAt.vx = 237;
        camAt.vy = 0;
        camAt.vz = camEye.vz + 620;
        return;
    }
    for (i = 0; i < MAXBALLS; i++) {
        const Ball *b = &balls[i];
        if (b->state == B_OFF) continue;
        if (!found || b->z < target) target = b->z;              /* bei mehreren Kugeln: die unterste */
        found = 1;
    }
    /* die Kamera faehrt nur ein Stueck mit: unten (Kugel bis z 300) sieht man die Flipper und den
       ganzen Tisch, ist die Kugel oben, rueckt das Bild bis zu 150 Einheiten hinauf */
    target = (250L << 8) + (clampl(target, 300L << 8, 800L << 8) - (300L << 8)) * 150 / 500;
    camFocus += (target - camFocus) / 8;
    if (camMode == CAM_TABLE) {
        camEye.vx = 256; camEye.vy = -1000; camEye.vz = -40;
        camAt.vx = 256; camAt.vy = 0; camAt.vz = 470;
    } else {
        long f = camFocus >> 8;
        camEye.vx = 250; camEye.vy = -580; camEye.vz = f - 430;
        camAt.vx = 250; camAt.vy = 0; camAt.vz = f + 190;
    }
}

/* ================================================================== Die Uhr in der Mitte */

/* der Stundenzeiger laeuft immer vorwaerts zur Stunde des Spielers, der Minutenzeiger zwoelfmal
   so schnell mit; im Multiball drehen sich beide immer weiter */
static void clock_update(void)
{
    int target = state == S_PLAY || state == S_BONUS ? players[cur].hours * 4096 / 12 % 4096 : 0;
    if (multiball) hourAng = (hourAng + 6) & 4095;
    else {
        int d = (target - hourAng) & 4095;
        if (d) hourAng = (hourAng + (d < 14 ? d : 14)) & 4095;
    }
    minuteAng = (hourAng * 12) & 4095;
}

/* ================================================================== Meshes, die das Spiel selbst baut */

/* das Spielfeld: je Haelfte 16 x 8 Felder, jede Haelfte liegt in ihrer eigenen Texture Page */
#define FX 16
#define FZ 8
static SVECTOR floorV[2][(FX + 1) * (FZ + 1)];
static PsmFace floorF[2][FX * FZ];
static Mesh floorMesh[2];

static void build_floor(void)
{
    int h, i, j, n;
    for (h = 0; h < 2; h++) {                       /* 0: obere Haelfte (z 1024..512), 1: untere */
        int zTop = h ? 512 : 1024;
        for (j = 0; j <= FZ; j++)
            for (i = 0; i <= FX; i++) {
                SVECTOR *v = &floorV[h][j * (FX + 1) + i];
                v->vx = (short)(i * TABLE_W / FX);
                v->vy = 0;
                v->vz = (short)(zTop - j * 512 / FZ);
            }
        n = 0;
        for (j = 0; j < FZ; j++)
            for (i = 0; i < FX; i++) {
                int a = j * (FX + 1) + i, u0 = i * 256 / FX, u1 = (i + 1) * 256 / FX, v0 = j * 256 / FZ, v1 = (j + 1) * 256 / FZ;
                PsmFace *f = &floorF[h][n++];
                if (u1 > 255) u1 = 255;
                if (v1 > 255) v1 = 255;
                /* von oben gesehen: oben links = hinten links */
                mesh_quad(f, a, a + 1, a + FX + 1, a + FX + 2, 128, 128, 128);
                mesh_face_uv(f, u0, v0, u1, v0, u0, v1, u1, v1, 30, 50, 110);
            }
        mesh_init(&floorMesh[h], floorV[h], (FX + 1) * (FZ + 1), floorF[h], n);
        mesh_set_texture(&floorMesh[h], h ? &tischTex2 : &tischTex);
        /* ganz nach hinten in die Ordering Table: der Boden verdeckt nie etwas */
        mesh_set_sort(&floorMesh[h], R3D_SORT_FAR, 30000);
    }
}

/* Lampen: je Lampe ein Viereck mit dem Lichtfleck, additiv gemischt; jedes Bild kommen nur die
   leuchtenden hinein, ihre Farbe ist die Helligkeit */
static SVECTOR lampV[L_COUNT * 4];
static PsmFace lampF[L_COUNT];
static Mesh lampMesh;

static void build_lamps(void)
{
    int i, k;
    for (i = 0; i < L_COUNT; i++) {
        const TLamp *l = &tLamps[i];
        int s = l->size * 3 / 4;
        for (k = 0; k < 4; k++) {
            SVECTOR *v = &lampV[i * 4 + k];
            v->vx = (short)(l->x + ((k & 1) ? s : -s));
            v->vy = -1;
            v->vz = (short)(l->z + ((k & 2) ? -s : s));
        }
    }
    mesh_init(&lampMesh, lampV, L_COUNT * 4, lampF, L_COUNT);
    mesh_set_texture(&lampMesh, &glowAdd);
    mesh_set_sort(&lampMesh, R3D_SORT_FAR, 30000);
}

static void lamps_mesh_update(void)
{
    int i, n = 0;
    for (i = 0; i < L_COUNT; i++) {
        const TLamp *l = &tLamps[i];
        int b = lampBright[i];
        PsmFace *f;
        if (b < 8) continue;
        f = &lampF[n++];
        mesh_quad(f, i * 4, i * 4 + 1, i * 4 + 2, i * 4 + 3, (u_char)(l->r * b >> 8), (u_char)(l->g * b >> 8), (u_char)(l->b * b >> 8));
        mesh_face_uv(f, 0, 0, 31, 0, 0, 31, 31, 31, 0, 0, 0);
        f->col[0].cd |= PSM_SEMI;
    }
    lampMesh.nfaces = n;
}

/* die Kugel: Ikosaeder, jedes Dreieck geviertelt (80 Flaechen). Chrom spiegelt die Umgebung, die
   sich mit der Kugel nicht dreht: deshalb reicht eine feste Faerbung je Flaeche - oben das helle
   Licht ueber dem Tisch, ein dunkles Band (die Waende), unten das blaue Spielfeld */
#define BALL_NV 42
#define BALL_NF 80
#define BALL_K  4                       /* Punkte 4-fach gross gespeichert (genauer), die Matrix teilt */
static SVECTOR ballV[BALL_NV];
static PsmFace ballF[BALL_NF];
static Mesh    ballMesh;
static long    icoP[BALL_NV][3];
static u_char  edgeA[30], edgeB[30], edgeM[30];
static int     icoN, icoE, icoF;

static const u_char icoFaces[20][3] = {
    { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
    { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
    { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 }
};

static u_char cl(int v) { return (u_char)clampi(v, 0, 255); }

static void ico_norm(long *p)
{
    long l = isqrt((unsigned long)(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]));
    if (l > 0) { p[0] = p[0] * 4096 / l; p[1] = p[1] * 4096 / l; p[2] = p[2] * 4096 / l; }
}

static int ico_mid(int a, int b)
{
    int i;
    for (i = 0; i < icoE; i++)
        if ((edgeA[i] == a && edgeB[i] == b) || (edgeA[i] == b && edgeB[i] == a)) return edgeM[i];
    for (i = 0; i < 3; i++) icoP[icoN][i] = (icoP[a][i] + icoP[b][i]) / 2;
    ico_norm(icoP[icoN]);
    edgeA[icoE] = (u_char)a; edgeB[icoE] = (u_char)b; edgeM[icoE] = (u_char)icoN;
    icoE++;
    return icoN++;
}

static void ico_face(int a, int b, int c)
{
    long n[3], e1[3], e2[3], x[3], d;
    int i, t, k, r, g, bl;
    for (i = 0; i < 3; i++) n[i] = icoP[a][i] + icoP[b][i] + icoP[c][i];
    ico_norm(n);
    /* Windung pruefen (in PS1-Koordinaten, y nach unten): (b - a) x (c - a) muss nach innen zeigen */
    for (i = 0; i < 3; i++) { e1[i] = (icoP[b][i] - icoP[a][i]) >> 4; e2[i] = (icoP[c][i] - icoP[a][i]) >> 4; }
    e1[1] = -e1[1]; e2[1] = -e2[1];
    x[0] = e1[1] * e2[2] - e1[2] * e2[1];
    x[1] = e1[2] * e2[0] - e1[0] * e2[2];
    x[2] = e1[0] * e2[1] - e1[1] * e2[0];
    if ((x[0] >> 4) * (n[0] >> 4) - (x[1] >> 4) * (n[1] >> 4) + (x[2] >> 4) * (n[2] >> 4) > 0) { t = b; b = c; c = t; }
    k = (int)((n[1] + 4096) >> 5);                  /* 0 (unten) .. 256 (oben) */
    k = k * k >> 8;
    r = 46 + k * 200 / 256;
    g = 52 + k * 196 / 256;
    bl = 104 + k * 140 / 256;
    if (iabs((int)n[1]) < 900) { r = r * 9 / 16; g = g * 9 / 16; bl = bl * 9 / 16; }
    d = (-n[0] * 1300 + n[1] * 3400 - n[2] * 1800) >> 12;   /* Glanzpunkt: Licht links oben vorn */
    if (d > 3300) { r = 255; g = 255; bl = 248; }
    mesh_tri(&ballF[icoF], a, b, c, cl(r), cl(g), cl(bl));
    icoF++;
}

static void ball_build(void)
{
    static const signed char base[12][3] = {
        { -1, 2, 0 }, { 1, 2, 0 }, { -1, -2, 0 }, { 1, -2, 0 }, { 0, -1, 2 }, { 0, 1, 2 },
        { 0, -1, -2 }, { 0, 1, -2 }, { 2, 0, -1 }, { 2, 0, 1 }, { -2, 0, -1 }, { -2, 0, 1 }
    };
    int i, k;
    for (i = 0; i < 12; i++)
        for (k = 0; k < 3; k++) {
            int s = base[i][k];
            icoP[i][k] = s == 1 ? 2153 : s == -1 ? -2153 : s == 2 ? 3485 : s == -2 ? -3485 : 0;
        }
    icoN = 12; icoE = 0; icoF = 0;
    for (i = 0; i < 20; i++) {
        int a = icoFaces[i][0], b = icoFaces[i][1], c = icoFaces[i][2];
        int ab = ico_mid(a, b), bc = ico_mid(b, c), ca = ico_mid(c, a);
        ico_face(a, ab, ca);
        ico_face(b, bc, ab);
        ico_face(c, ca, bc);
        ico_face(ab, bc, ca);
    }
    for (i = 0; i < BALL_NV; i++) {
        ballV[i].vx = (short)(icoP[i][0] * BALL_R * BALL_K / 4096);
        ballV[i].vy = (short)(-icoP[i][1] * BALL_R * BALL_K / 4096);
        ballV[i].vz = (short)(icoP[i][2] * BALL_R * BALL_K / 4096);
    }
    mesh_init(&ballMesh, ballV, BALL_NV, ballF, BALL_NF);
}

/* ================================================================== Zeichnen der Welt */

static SVECTOR rotv;
static VECTOR posv;
static int bumpX[3], bumpZ[3];

static void draw_mesh_at(const Mesh *m, long x, long h, long z, int yaw, int pitch)
{
    posv.vx = x; posv.vy = -h; posv.vz = z;
    rotv.vx = (short)pitch; rotv.vy = (short)yaw; rotv.vz = 0;
    r3d_draw_mesh(m, &posv, &rotv);
}

static void draw_table(void)
{
    int i;
    /* erst die Lampen, dann der Boden: beide liegen im hintersten Fach der Ordering Table, und
       im selben Fach zeichnet die GPU das zuletzt Eingetragene zuerst */
    lamps_mesh_update();
    if (lampMesh.nfaces) draw_mesh_at(&lampMesh, 0, 0, 0, 0, 0);
    draw_mesh_at(&floorMesh[0], 0, 0, 0, 0, 0);
    draw_mesh_at(&floorMesh[1], 0, 0, 0, 0, 0);
    draw_mesh_at(&meshes[M_WAENDE], 0, 0, 0, 0, 0);
    draw_mesh_at(&meshes[M_RAMPE], 0, 0, 0, 0, 0);
    for (i = 0; i < 3; i++) draw_mesh_at(&meshes[M_BUMPER], bumpX[i], bumpT[i] ? -4 : 0, bumpZ[i], frame * 6 + i * 700, 0);
    for (i = 0; i < 2; i++) draw_mesh_at(&meshes[M_FLIPPER], flips[i].px, 0, flips[i].pz, (int)(flips[i].a16 >> 4), 0);
    for (i = 0; i < 4; i++) if (dropUp[i]) draw_mesh_at(&meshes[M_FALLZIEL], tDrop[i][0], 0, tDrop[i][1], tDrop[i][2], 0);
    for (i = 0; i < 2; i++) draw_mesh_at(&meshes[M_GLOCKE], tStand[i][0], 0, tStand[i][1], tStand[i][2], 0);
    /* die Unruh haengt an ihrem Draht quer ueber der Gasse, die Klappe oben an der Abschussbahn */
    draw_mesh_at(&meshes[M_HALTER], SPIN_X, 0, SPIN_Z, LANE_ANG, 0);
    draw_mesh_at(&meshes[M_UNRUH], SPIN_X, 24, SPIN_Z, LANE_ANG, spinAng >> 4);
    draw_mesh_at(&meshes[M_HALTER], (GATE_X0 + GATE_X1) / 2, 0, (GATE_Z0 + GATE_Z1) / 2, 3551, 0);
    draw_mesh_at(&meshes[M_KLAPPE], (GATE_X0 + GATE_X1) / 2, 24, (GATE_Z0 + GATE_Z1) / 2, 3551, -gateAng);
    draw_mesh_at(&meshes[M_UHR], HOUSE_X, 0, HOUSE_Z, 0, 0);
    if (birdT > 0) {
        int out = birdT > 52 ? (70 - birdT) : birdT > 18 ? 18 : birdT;     /* heraus, rufen, zurueck */
        draw_mesh_at(&meshes[M_KUCKUCK], HOUSE_X, 78, HOUSE_Z + 6 - out, 2048, 0);
    }
    draw_mesh_at(&meshes[M_STUNDE], CLOCK_X, 0, CLOCK_Z, hourAng, 0);
    draw_mesh_at(&meshes[M_MINUTE], CLOCK_X, 1, CLOCK_Z, minuteAng, 0);
    draw_mesh_at(&meshes[M_STOESSEL], PLUNGE_X, 0, (plunger_top() >> 8) - BALL_R + (plungerKick > 0 ? 10 : 0), 0, 0);
}

static void draw_balls(void)
{
    static MATRIX w;
    int i;
    w.m[0][0] = w.m[1][1] = w.m[2][2] = 4096 / BALL_K;
    for (i = 0; i < MAXBALLS; i++) {
        const Ball *b = &balls[i];
        if (b->state == B_OFF) continue;
        w.t[0] = b->x >> 8;
        w.t[1] = -(b->state == B_SAUCER ? BALL_R - 7 : b->h);
        w.t[2] = b->z >> 8;
        r3d_draw_mesh_matrix(&ballMesh, 0, &w);
        if (b->state == B_SAUCER) continue;
        posv.vx = w.t[0];
        posv.vy = -1;
        posv.vz = w.t[2];
        r3d_shadow(&posv, b->state == B_RAMP ? 9 : 11, b->state == B_RAMP ? 40 : 90);
    }
}

static void draw_world(void)
{
    r3d_set_projection(camMode == CAM_TABLE && state != S_TITLE && state != S_RECORDS && state != S_NAME && state != S_OVER ? 290 : 260);
    r3d_camera_lookat(&camEye, &camAt);

    draw_table();
    draw_balls();
}

/* ================================================================== Anzeige: Ziffern, Woerter, Text */

static int txtDbg;
static Menu titleMenu, pauseMenu;
static const char *const numNames[4] = { "1", "2", "3", "4" };
static const char *const camNames[2] = { "KUGEL", "TISCH" };
static const MenuItem titleItems[] = { { "SPIELEN" }, { "SPIELER", &numPlayers, 1, 4, numNames }, { "BESTENLISTE" } };
static const MenuItem pauseItems[] = { { "WEITER" }, { "KAMERA", &camMode, 0, 1, camNames }, { "ZUM TITEL" } };

static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void spaces(int n) { while (n-- > 0) FntPrint(txtDbg, " "); }
static void lines(int n) { while (n-- > 0) FntPrint(txtDbg, "\n"); }
static void center(const char *s)
{
    spaces((36 - str_len(s)) / 2);
    FntPrint(txtDbg, "%s\n", s);
}
static int digits(long v) { int n = 1; while (v >= 10) { v /= 10; n++; } return n; }
static void num_right(long v, int width) { spaces(width - digits(v)); FntPrint(txtDbg, "%d", (int)v); }

/* Spalte (0..35) und Zeile des Debug-Textes in Bildpunkten */
#define TX(col) (16 + (col) * 8)
#define TY(row) (16 + (row) * 8)

/* Punktestand als orange Punktmatrix, mit Punkten nach je drei Ziffern */
static void draw_score(long s, int cx, int y)
{
    u_char d[10];
    int n = 0, i, w, x;
    do { d[n++] = (u_char)(s % 10); s /= 10; } while (s > 0 && n < 10);
    if (n < 2) d[n++] = 0;
    w = n * 16 + ((n - 1) / 3) * 6 - 1;
    x = cx - w / 2;
    hud_panel(x - 6, y - 4, w + 12, 29, 6);
    for (i = n - 1; i >= 0; i--) {
        gfx_sprite_part(&digitTex, x, y, d[i] * 16, 0, 15, 21, 2);
        x += 16;
        if (i > 0 && i % 3 == 0) { gfx_sprite_part(&digitTex, x, y, 160, 0, 5, 21, 2); x += 6; }
    }
}

static void draw_word(void)
{
    int w, x, y;
    if (word < 0) return;
    w = wordUV[word][2];
    x = (GFX_SCREEN_W - w) / 2;
    y = 44 - (wordAge < 12 ? (12 - wordAge) * 2 : 0);

    if (wordAge > 12 && wordAge < 40 && (wordAge & 4)) return;      /* blinkt nach dem Erscheinen */
    gfx_sprite_part(&wordTex, x, y, wordUV[word][0], wordUV[word][1], w, WORD_H, 2);

    hud_panel(x - 6, y - 2, w + 12, WORD_H + 2, 6);
}

/* Abschuss-Kraft rechts unten, solange X gehalten wird */
static void draw_plunger(void)
{
    int i, n = plungerPull * 16 / 4096;
    const int x = 296, y0 = 212;
    if (plungerPull <= 0) return;
    for (i = 0; i < 16; i++) {
        int g = 230 - i * 12, y = y0 - (i + 1) * 6;
        if (i < n) gfx_rect(x, y + 1, 12, 5, 255, (u_char)g, 40, 2);
        else gfx_rect(x, y + 1, 12, 5, 50, 30, 10, 2);
    }
    hud_panel(x - 3, y0 - 99, 18, 102, 6);
}

static void draw_hud(void)
{
    const Player *p = &players[cur];
    draw_score(p->score + (state == S_BONUS ? bonusShown : 0), GFX_SCREEN_W / 2, 8);
    /* Zeile 0: links die Kugel, rechts der Spieler (bei mehreren) */
    FntPrint(txtDbg, "KUGEL %d", p->ball > BALLS_PER_GAME ? BALLS_PER_GAME : p->ball);
    if (numPlayers > 1) { spaces(35 - 7 - 9); FntPrint(txtDbg, "SPIELER %d", cur + 1); }
    FntPrint(txtDbg, "\n");
    if (state != S_PLAY && state != S_PAUSE) return;
    if (msg) {
        lines(6);
        center(msg);
        hud_panel(0, TY(7) - 3, GFX_SCREEN_W, 13, 6);
        lines(17);
    } else lines(24);
    /* Zeile 25: Hinweise */
    if (multiball) {
        spaces(10);
        FntPrint(txtDbg, "JACKPOT RAMPE ");
        num_right(p->jackpot, 1);
    } else if (!ballLaunched && balls[0].state == B_PLAY && balls[0].x > ((long)LANE_X << 8))
        center(skillOn ? "X HALTEN: ABSCHUSS - SKILL SHOT" : "X HALTEN: ABSCHUSS");
}

static void draw_bonus(void)
{
    lines(8);
    if (tilted) {
        center("TILT - KEIN BONUS");
        hud_panel(64, TY(9) - 6, GFX_SCREEN_W - 128, 20, 6);
        return;
    }
    spaces(7); FntPrint(txtDbg, "STUNDEN   "); num_right(players[cur].hours, 3); FntPrint(txtDbg, " X 1000\n\n");
    spaces(7); FntPrint(txtDbg, "FALLZIELE "); num_right(bonusBanks, 3); FntPrint(txtDbg, " X 2500\n\n");
    spaces(7); FntPrint(txtDbg, "RAMPEN    "); num_right(bonusRamps, 3); FntPrint(txtDbg, " X 2000\n\n");
    spaces(7); FntPrint(txtDbg, "ZEIT      "); num_right(bonusLanes, 3); FntPrint(txtDbg, " X 3000\n\n");
    spaces(7); FntPrint(txtDbg, "UNRUH     "); num_right(spinCount, 3); FntPrint(txtDbg, " X   10\n\n");
    spaces(7); FntPrint(txtDbg, "MULTIPLIKATOR      %dX\n\n\n", mult);
    spaces(7); FntPrint(txtDbg, "BONUS"); num_right(bonusShown, 17); FntPrint(txtDbg, "\n");
    hud_panel(40, TY(9) - 6, GFX_SCREEN_W - 80, TY(22) - TY(9) + 18, 6);
    hud_panel(40, TY(9) - 6, GFX_SCREEN_W - 80, TY(22) - TY(9) + 18, 6);
    gfx_rect(56, TY(21) + 3, GFX_SCREEN_W - 112, 1, 200, 140, 60, 5);
}

static const char nameChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-. ";

static void draw_name(void)
{
    int rank = best_rank(players[nameFor].score);
    lines(9);
    if (numPlayers > 1) { spaces(9); FntPrint(txtDbg, "SPIELER %d - PLATZ %d\n\n", nameFor + 1, rank + 1); }
    else { spaces(14); FntPrint(txtDbg, "PLATZ %d\n\n", rank + 1); }
    spaces(14);
    FntPrint(txtDbg, "%c  %c  %c\n\n\n", nameBuf[0], nameLen >= 1 ? nameBuf[1] : '-', nameLen >= 2 ? nameBuf[2] : '-');
    center("HOCH/RUNTER  X WEITER  O ZURUECK");
    gfx_rect(TX(14 + nameLen * 3) - 1, TY(11) + 9, 10, 2, 255, 200, 90, 2);
    hud_panel(16, TY(9) - 6, GFX_SCREEN_W - 32, TY(14) - TY(9) + 20, 6);
    hud_panel(16, TY(9) - 6, GFX_SCREEN_W - 32, TY(14) - TY(9) + 20, 6);
}

static void draw_over(void)
{
    int i;
    lines(9);
    for (i = 0; i < numPlayers; i++) {
        spaces(8);
        FntPrint(txtDbg, "SPIELER %d", i + 1);
        num_right(players[i].score, 11);
        FntPrint(txtDbg, "\n\n");
    }
    hud_panel(48, TY(9) - 6, GFX_SCREEN_W - 96, numPlayers * 16 + 6, 6);
    hud_panel(48, TY(9) - 6, GFX_SCREEN_W - 96, numPlayers * 16 + 6, 6);
    if (cardMsgT > 0 && cardMsg != CARD_OK) { lines(1); center(card_message(cardMsg)); }
    if (stateT > 60) { lines(2); center("X WEITER"); }
}

static void draw_records(void)
{
    int i;
    lines(5);
    center("BESTENLISTE");
    lines(1);
    for (i = 0; i < NBEST; i++) {
        spaces(9);
        FntPrint(txtDbg, "%d.  %s", i + 1, save.best[i].name);
        num_right(save.best[i].score, 12);
        FntPrint(txtDbg, "\n\n");
    }
    spaces(9);
    FntPrint(txtDbg, "GESPIELT %d\n", save.games);
    hud_panel(48, TY(5) - 8, GFX_SCREEN_W - 96, TY(18) - TY(5) + 14, 6);
    hud_panel(48, TY(5) - 8, GFX_SCREEN_W - 96, TY(18) - TY(5) + 14, 6);
}

static void draw_screens(void)
{
    switch (state) {
    case S_TITLE:
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 14, 2);
        menu_draw(&titleMenu);
        lines(24);
        spaces(8);
        FntPrint(txtDbg, "BESTER: %s ", save.best[0].name);
        num_right(save.best[0].score, 1);
        FntPrint(txtDbg, "\n");
        hud_panel(72, TY(24) - 4, GFX_SCREEN_W - 144, 16, 6);

        if (cardMsgT > 0 && cardMsg != CARD_OK) center(card_message(cardMsg));
        return;
    case S_RECORDS:
        draw_records();
        return;
    case S_PAUSE:
        draw_hud();
        menu_draw(&pauseMenu);
        return;
    case S_BONUS:
        draw_hud();
        draw_bonus();
        draw_word();
        return;
    case S_NAME:
        draw_name();
        draw_word();
        return;
    case S_OVER:
        draw_over();
        draw_word();
        return;
    default:
        draw_hud();
        draw_word();
        draw_plunger();
        return;
    }
}

/* ================================================================== Zustaende */

static void go_title(void)
{
    int i;
    for (i = 0; i < MAXBALLS; i++) balls[i].state = B_OFF;
    for (i = 0; i < 4; i++) dropUp[i] = 1;
    flips[0].held = flips[1].held = 0;
    multiball = 0;
    word = -1;
    msg = 0;
    plungerPull = 0;
    music(0);
    state = S_TITLE;
    stateT = 0;
}

/* auf dem Titel laeuft ein Lauflicht ueber den Tisch */
static void attract_lamps(void)
{
    int i;
    for (i = 0; i < L_COUNT; i++) lampMode[i] = ((i + (frame >> 3)) % 7) == 0 ? LAMP_ON : LAMP_OFF;
    for (i = 0; i < 12; i++) lampMode[L_HOUR0 + i] = ((frame >> 3) % 12) == i ? LAMP_ON : LAMP_OFF;
}

static void bonus_update(void)
{
    if (stateT < 40) return;
    if (bonusShown < bonusTotal) {
        long step = bonusTotal / 60 + 10;
        if (pad_pressed(0, PADRdown)) step = bonusTotal;
        bonusShown += step;
        if (bonusShown >= bonusTotal) { bonusShown = bonusTotal; stateT = 40; sfx(&sndSelect); }
        else if ((stateT & 3) == 0) sfx(&sndBonus);
        return;
    }
    if (stateT > (tilted ? 120 : 90) || (stateT > 50 && pad_pressed(0, PADRdown))) {
        players[cur].score += bonusTotal;
        bonusShown = 0;
        word = -1;
        after_bonus();
    }
}

static void name_update(void)
{
    int k = 0, n = (int)sizeof nameChars - 1;
    while (k < n && nameChars[k] != nameBuf[nameLen]) k++;
    if (k >= n) k = 0;
    if (pad_pressed(0, PADLup)) { nameBuf[nameLen] = nameChars[(k + 1) % n]; sfx(&sndMove); }
    if (pad_pressed(0, PADLdown)) { nameBuf[nameLen] = nameChars[(k + n - 1) % n]; sfx(&sndMove); }
    if (pad_pressed(0, PADRdown)) {
        sfx(&sndSelect);
        if (++nameLen >= 3) { nameLen = 2; enter_name(); }
        else if (nameBuf[nameLen] == ' ') nameBuf[nameLen] = nameBuf[nameLen - 1];
    } else if (pad_pressed(0, PADRright) && nameLen > 0) {
        sfx(&sndBack);
        nameBuf[nameLen] = ' ';
        nameLen--;
    }
}

static void update(void)
{
    int c;
    frame++;
    stateT++;
    wordAge++;
    if (cardMsgT > 0) cardMsgT--;
    if (plungerKick > 0) plungerKick--;
    switch (state) {
    case S_TITLE:
        attract_lamps();
        c = menu_update(&titleMenu);
        if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
        if (c == 0 || c == 1) { sfx(&sndSelect); start_game(); }
        else if (c == 2) { sfx(&sndSelect); state = S_RECORDS; stateT = 0; }
        break;
    case S_RECORDS:
        attract_lamps();
        if (pad_pressed(0, PADRdown | PADRright | PADstart)) { sfx(&sndBack); state = S_TITLE; stateT = 0; }
        break;
    case S_PLAY:
        if (wordT > 0 && --wordT == 0) word = -1;
        if (msgT > 0 && --msgT == 0) msg = 0;
        if (pad_pressed(0, PADstart)) {
            sfx(&sndSelect);
            pauseMenu.cursor = 0;
            pauseFrom = state;
            state = S_PAUSE;
            music_pause();
            break;
        }
        if (pad_pressed(0, PADselect)) { camMode ^= 1; sfx(&sndMove); }
        update_play();
        break;
    case S_PAUSE:
        c = menu_update(&pauseMenu);
        if (pauseMenu.moved || pauseMenu.changed) sfx(&sndMove);
        if (pad_pressed(0, PADstart) || c == 0 || c == MENU_BACK) { sfx(&sndBack); music_resume(); state = pauseFrom; }
        else if (c == 2) { sfx(&sndBack); music_stop(); musicOn = -1; go_title(); }
        break;
    case S_BONUS:
        bonus_update();
        break;
    case S_NAME:
        name_update();
        break;
    case S_OVER:
        if (stateT > 60 && pad_pressed(0, PADRdown | PADstart)) { sfx(&sndSelect); go_title(); }
        break;
    }
    if (state != S_PAUSE) {
        lamps_fade();
        clock_update();
        camera_update();
    }
}

/* ================================================================== main */

static void load_sound(u_long *data, SoundSample *s) { sound_load_vag((u_char *)data, s); }

int main(void)
{
    int i, k, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();
    music_init();
    card_init();

    /* das Spielfeld: 256 x 512 in 8 bpp = zwei Texture Pages untereinander (obere, untere Haelfte) */
    gfx_load_tim(ASSET_TISCH, &tischTex);
    tischTex2 = tischTex;
    tischTex2.tpage = getTPage(1, 0, 768, 256);
    gfx_load_tim(ASSET_LOGO, &logoTex);
    gfx_load_tim(ASSET_ZIFFERN, &digitTex);
    gfx_load_tim(ASSET_WORTE, &wordTex);
    /* der Lichtfleck der Lampen: dieselbe Textur, aber mit Mischmodus 1 (Hintergrund + Farbe) */
    gfx_load_tim(ASSET_GLOW, &glowTex);
    glowAdd = glowTex;
    glowAdd.tpage = (u_short)((glowTex.tpage & ~0x60) | (1 << 5));

    mesh_load(&meshes[M_WAENDE], ASSET_WAENDE);
    mesh_load(&meshes[M_RAMPE], ASSET_RAMPE);
    mesh_load(&meshes[M_FLIPPER], ASSET_FLIPPER);
    mesh_load(&meshes[M_BUMPER], ASSET_BUMPER);
    mesh_load(&meshes[M_FALLZIEL], ASSET_FALLZIEL);
    mesh_load(&meshes[M_GLOCKE], ASSET_GLOCKE);
    mesh_load(&meshes[M_UNRUH], ASSET_UNRUH);
    mesh_load(&meshes[M_HALTER], ASSET_HALTER);
    mesh_load(&meshes[M_KLAPPE], ASSET_KLAPPE);
    mesh_load(&meshes[M_UHR], ASSET_KUCKUCKSUHR);
    mesh_load(&meshes[M_KUCKUCK], ASSET_KUCKUCK);
    mesh_load(&meshes[M_STUNDE], ASSET_STUNDENZEIGER);
    mesh_load(&meshes[M_MINUTE], ASSET_MINUTENZEIGER);
    mesh_load(&meshes[M_STOESSEL], ASSET_STOESSEL);

    load_sound(ASSET_SND_FLIPPER, &sndFlipper);
    load_sound(ASSET_SND_BUMPER, &sndBumper);
    load_sound(ASSET_SND_SCHLEUDER, &sndSling);
    load_sound(ASSET_SND_KONTAKT, &sndKontakt);
    load_sound(ASSET_SND_FALLZIEL, &sndFallziel);
    load_sound(ASSET_SND_GLOCKE, &sndGlocke);
    load_sound(ASSET_SND_UNRUH, &sndUnruh);
    load_sound(ASSET_SND_MULDE, &sndMulde);
    load_sound(ASSET_SND_AUSWURF, &sndAuswurf);
    load_sound(ASSET_SND_KUCKUCK, &sndKuckuck);
    load_sound(ASSET_SND_RAMPE, &sndRampe);
    load_sound(ASSET_SND_ABSCHUSS, &sndAbschuss);
    load_sound(ASSET_SND_AUS, &sndAus);
    load_sound(ASSET_SND_TILT, &sndTilt);
    load_sound(ASSET_SND_JACKPOT, &sndJackpot);
    load_sound(ASSET_SND_EXTRABALL, &sndExtra);
    load_sound(ASSET_SND_GONG, &sndGong);
    load_sound(ASSET_SND_GERETTET, &sndGerettet);
    load_sound(ASSET_SND_BONUS, &sndBonus);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);

    physics_init();
    build_floor();
    build_lamps();
    ball_build();
    for (i = 0; i < NCIRCS; i++)
        if (tCircs[i].k == K_BUMPER && tCircs[i].id < 3) { k = tCircs[i].id; bumpX[k] = tCircs[i].x; bumpZ[k] = tCircs[i].z; }

    r3d_set_projection(260);
    r3d_set_draw_distance(4000);
    r3d_set_clip(1);
    gfx_set_clear_color(6, 6, 14);
    txtDbg = gfx_text_debug();
    menu_init(&titleMenu, "UHRWERK", titleItems, 3, 96, 128, 128);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 104, 84, 112);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != SAVE_VERSION) {
        for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
        save.version = SAVE_VERSION;
        best_defaults();
    }
    go_title();

    while (1) {
        pad_update();
        music_update();
        /* Logik so oft wie VBlanks vergangen sind: gleiches Tempo bei 60 und 30 Bildern pro Sekunde */
        steps = gfx_frame_vblanks();
        if (steps > 3) steps = 3;
        for (i = 0; i < steps; i++) {
            update();
            if (i + 1 < steps) pad_update();
        }
        draw_world();
        draw_screens();
        gfx_frame_end();
    }
    return 0;
}
