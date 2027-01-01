/*
 * HOEHENRAUSCH - ein Rallye-Spiel fuer die PlayStation (ps1lib, PSYQ und PSn00bSDK)
 *
 * Rallye Wolfsgrat, Oktober 1985. Drei Wertungspruefungen gegen die Uhr, jede auf einer anderen
 * Hoehe: Schotter durch die Wiesen und Waelder am Hollerbach, Asphalt in Kehren den Wolfsgrat
 * hinauf, Schnee und Eis ueber das Hochkar und hinab ins Tal. Vera Kessler faehrt, Tobias Brandl
 * liest den Aufschrieb vor - und wer ihm zuhoert, weiss hinter jeder Kuppe, wohin es geht.
 *
 * Zeigt, wie ein Rallye-Spiel aufgebaut ist:
 *   - die Strecke als Kette von Abschnitten alle 4 m (stages.h): Mitte, Richtung, Querneigung und
 *     ein Querprofil mit vier Gelaendepunkten je Seite. Daraus entstehen beim Laden Fahrbahn,
 *     Bankett, Wiesen, Felswaende und Abgruende als Meshes in Kacheln, mit eingebackenem
 *     Sonnenlicht; dieselben Daten liefern der Physik die Hoehe und Neigung unter jedem Rad
 *   - Fahrphysik mit vier Raedern: Federn und Daempfer, Nicken und Wanken, dadurch
 *     Lastwechsel (Bremsen = mehr Grip vorn), Reifen mit Schraeglaufwinkel und Haftgrenze je
 *     Untergrund (Asphalt, Schotter, Schnee, Eis, Gras), Kreis der Kraefte (wer am Kurvenausgang
 *     zu viel Gas gibt, dreht die Hinterraeder durch und das Heck kommt), Handbremse, Spruenge mit
 *     Flugphase und Landung, Motor mit Drehmomentkurve und fuenf Gaengen
 *   - zwei Autos: der FALKE mit Heckantrieb (leicht und quirlig) und der BISON mit Allrad
 *     (schwerer, gutmuetig auf Schnee)
 *   - der Beifahrer sagt jede Kurve an ("L3", "R5 lang", "Kuppe", "Sprung!"), rechtzeitig nach
 *     dem Tempo; oben im Bild stehen die naechsten zwei Ansagen
 *   - Verfolgerkamera, die in Drifts der Fahrtrichtung folgt, nah, weit oder von der Motorhaube
 *   - Zwischenzeiten, Hoehenprofil der Pruefung mit dem eigenen Punkt, Strafzeit fuers
 *     Zuruecksetzen, Staub, Schneestaub und Wasser, Funken an der Leitplanke
 *   - Rallye ueber drei Pruefungen gegen sieben Konkurrenten oder einzelne Pruefungen,
 *     Bestzeiten auf der Memory Card
 *
 * Bilder: tools/gen-assets/rally-art.js, Modelle: models.js, Pruefungen: rally-stages.js,
 * Musik und Geraeusche: rally-sound.js.
 *
 * Steuerung: Steuerkreuz = lenken   X = Gas   Viereck = Bremse (im Stand: rueckwaerts)
 *            Kreis = Handbremse   R1/L1 = hoch/runter schalten (Schaltung "Hand")
 *            Dreieck = Kamera   SELECT = zuruecksetzen (+10 s)   START = Pause
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/hud.h"
#include "ps1lib/pano.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"
#include "stages.h"

/* ================================================================== Hilfen */

#define ABS(a) ((a) < 0 ? -(a) : (a))
#define SGN(a) ((a) < 0 ? -1 : 1)
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define DEG(d) ((d) * 91 >> 3)              /* Grad -> 4096 pro Umdrehung */

typedef long long i64;                      /* beide SDKs (GCC) kennen 64 Bit */

static u_long rngState = 0x5a11e7e5UL;

static int rnd(int n)
{
    rngState = rngState * 1103515245UL + 12345UL;
    return n > 0 ? (int)((rngState >> 16) % (u_long)n) : 0;
}

static long isqrt(u_long v)
{
    u_long r = 0, b = 1UL << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return (long)r;
}

/* a * b / 4096 ohne Ueberlauf */
static long fmul(long a, long b) { return (long)(((i64)a * b) >> 12); }

/* ================================================================== Strecke */

static const Stage  *stg;                   /* die aktuelle Pruefung (stages.h) */
static const RsSec  *sec;
static int           nsec, stageNo;
static short         secSin[RS_MAXSEC], secCos[RS_MAXSEC];   /* Richtung je Abschnitt (4096 = 1) */
static short         waterY[RS_MAXSEC];     /* Wasserspiegel (relativ zur Fahrbahn) in Furten */

#define NPROF 11                            /* Punkte im Querprofil: 4 links, Rand, Mitte, Rand, 4 rechts */

/* Querprofil des Abschnitts i: Abstand von der Mitte (cm, links negativ) und Hoehe (y, nach unten) */
static void prof_points(int i, long *t, long *y)
{
    const RsSec *s = &sec[i];
    long hw = s->hw * 10, yl = s->y + s->bank, yr = s->y - s->bank;
    int k;
    for (k = 0; k < 4; k++) {
        t[3 - k] = -(hw + s->off[k] * 25);
        y[3 - k] = yl - s->h[k];
        t[7 + k] = hw + s->off[4 + k] * 25;
        y[7 + k] = yr - s->h[4 + k];
    }
    t[4] = -hw; y[4] = yl;
    t[5] = 0;   y[5] = s->y;
    t[6] = hw;  y[6] = yr;
}

/* Kachel des Streifens j (0..9, zwischen Profilpunkt j und j + 1) */
static int strip_tile(int i, int j)
{
    const RsSec *s = &sec[i];
    if (j == 4 || j == 5) return (s->flags & RS_WATER) ? TL_SCHLAMM : TL_ASPHALT + s->surf;
    return j < 4 ? s->tile[3 - j] : s->tile[j - 2];
}

typedef struct {
    long y;                                 /* Hoehe (nach unten)                              */
    long y8;                                /* dieselbe in 1/256 cm (fuer die Federn)          */
    int  gx, gz;                            /* Gefaelle dy/dx, dy/dz (4096 = 45 Grad abwaerts) */
    int  tile;                              /* Kachel unter dem Punkt (TL_...)                 */
    long t;                                 /* Abstand von der Fahrbahnmitte (cm)              */
    int  outside;                           /* -1/1: jenseits des letzten Profilpunkts links/rechts */
    int  sec;                               /* Abschnitt davor                                 */
} Ground;

/* Hoehe des Querprofils von Abschnitt i beim Querabstand t (in 1/256 cm): Steigung quer
   (4096 = 1), Kachel */
static long prof_height(int i, long t, int *slope, int *tile, int *outside)
{
    long pt[NPROF], py[NPROF];
    int k;
    prof_points(i, pt, py);
    *outside = 0;
    if (t <= pt[0]) { *slope = 0; *tile = strip_tile(i, 0); *outside = -1; return py[0] << 8; }
    if (t >= pt[NPROF - 1]) { *slope = 0; *tile = strip_tile(i, NPROF - 2); *outside = 1; return py[NPROF - 1] << 8; }
    k = 0;
    while (k < NPROF - 2 && t > pt[k + 1]) k++;
    {
        long dt = pt[k + 1] - pt[k];
        *tile = strip_tile(i, k);
        if (*tile == RS_NOTILE) *tile = TL_GEROELL;
        if (dt < 4) { *slope = 0; return py[k + 1] << 8; }
        *slope = (int)(((py[k + 1] - py[k]) << 12) / dt);
        return (py[k] << 8) + (((long)*slope * (t - pt[k])) >> 4);    /* ohne 64-Bit-Division */
    }
}

/* Abstand des Punkts vor (> 0) oder hinter der Linie von Abschnitt i, und seitlich davon */
static long sec_fwd(int i, long x, long z)
{
    return (long)((((i64)(x - sec[i].x)) * secSin[i] + ((i64)(z - sec[i].z)) * secCos[i]) >> 12);
}
static long sec_side(int i, long x, long z)
{
    return (long)((((i64)(x - sec[i].x)) * secCos[i] - ((i64)(z - sec[i].z)) * secSin[i]) >> 12);
}

/* Abschnitt, hinter dessen Linie der Punkt liegt (Suche ab *si, wird nachgefuehrt) */
static int sec_find(int s, long x, long z)
{
    int n;
    for (n = 0; n < 24 && s < nsec - 2 && sec_fwd(s + 1, x, z) >= 0; n++) s++;
    for (n = 0; n < 24 && s > 0 && sec_fwd(s, x, z) < 0; n++) s--;
    return s;
}

/* Boden unter dem Weltpunkt (x, z) */
static void ground(long x, long z, int *si, Ground *g)
{
    int s = sec_find(*si, x, z), sl0, sl1, tl0, tl1, o0, o1;
    long d0 = sec_fwd(s, x, z), d1 = sec_fwd(s + 1, x, z), len = d0 - d1, u, t0, t1, y0, y1, st;
    if (len < 50) len = 50;
    u = CLAMP((d0 << 12) / len, 0, 4096);
    t0 = sec_side(s, x, z);
    t1 = sec_side(s + 1, x, z);
    y0 = prof_height(s, t0, &sl0, &tl0, &o0);
    y1 = prof_height(s + 1, t1, &sl1, &tl1, &o1);
    g->y8 = y0 + fmul(y1 - y0, u);
    g->y = g->y8 >> 8;
    g->t = t0 + fmul(t1 - t0, u);
    st = ((y1 - y0) << 4) / len;                             /* Gefaelle laengs          */
    sl0 = sl0 + (int)fmul(sl1 - sl0, u);                      /* Gefaelle quer            */
    g->gx = (int)((st * secSin[s] + (long)sl0 * secCos[s]) >> 12);
    g->gz = (int)((st * secCos[s] - (long)sl0 * secSin[s]) >> 12);
    g->tile = u < 2048 ? tl0 : tl1;
    g->outside = u < 2048 ? o0 : o1;
    g->sec = s;
    *si = s;
}

/* Hoehe der Fahrbahnmitte an einem Abschnitt (fuer Kamera und Zuruecksetzen) */

static void stage_prepare(int n)
{
    int i, j;
    stageNo = n;
    stg = &stages[n];
    sec = stg->sec;
    nsec = stg->nsec;
    for (i = 0; i < nsec; i++) {
        secSin[i] = (short)isin(sec[i].yaw);
        secCos[i] = (short)icos(sec[i].yaw);
        waterY[i] = 0;
    }
    /* Furten: der Wasserspiegel liegt 30 cm ueber der tiefsten Stelle */
    for (i = 0; i < nsec; i++) {
        if (!(sec[i].flags & RS_WATER) || (i && (sec[i - 1].flags & RS_WATER))) continue;
        {
            long deep = sec[i].y;
            for (j = i; j < nsec && (sec[j].flags & RS_WATER); j++) if (sec[j].y > deep) deep = sec[j].y;
            for (j = i; j < nsec && (sec[j].flags & RS_WATER); j++) waterY[j] = (short)(deep - 30 - sec[j].y);
        }
    }
}

/* ================================================================== Fahrphysik */

/* Einheiten: Ort in 1/256 cm, Tempo V in cm/s * 16, Beschleunigung A in cm/s^2 * 16, Winkel in
   1/65536 Umdrehung (r3d-Winkel * 16), Drehraten in Winkel pro Sekunde. Alle Kraefte sind durch
   die Masse geteilt (Beschleunigungen), so faellt die Masse aus der Rechnung. Die Physik rechnet
   120 Schritte pro Sekunde (zwei pro Bild). */
#define SUBSTEPS   2
#define G_ACC      15696                    /* 9,81 m/s^2                                   */
#define DT(a)      ((long)(((i64)(a) * 546) >> 16))      /* a / 120 (eine Schrittdauer)      */
#define DTP(v)     ((long)(((i64)(v) * 8738) >> 16))     /* Tempo -> Weg in 1/256 cm         */
#define KMH(v)     ((int)(((v) * 9) >> 12))              /* V -> km/h (gerundet ab)          */
#define WHEEL_R    31                       /* Radhalbmesser (cm)                          */
#define C0         11                       /* Einfederung in Ruhe (cm)                    */
#define V0         2400                     /* 1,5 m/s: darunter wird der Schraeglauf weich */
#define BODY_LOW   20                       /* Unterboden so weit unter dem Schwerpunkt (cm) */
#define ANG_PER_RAD 10430                   /* 65536 / (2 * Pi)                            */

enum { W_FL, W_FR, W_RL, W_RR, NW };

/* Untergrund je Kachel: Haftung (256 = 1,0), Rollwiderstand (256 = Radlast), Schraeglaufwinkel
   mit der groessten Seitenkraft (tan, 4096 = 1), Haftung beim Rutschen (256 = wie Spitze) */
static const u_char tileGrip[TL_COUNT]  = { 250, 208, 156, 92, 170, 136, 136, 132, 200, 150, 120, 120, 140, 110, 136, 128 };
static const u_char tileRoll[TL_COUNT]  = { 4, 9, 12, 3, 14, 24, 24, 26, 8, 20, 30, 30, 20, 40, 18, 10 };
static const short  tilePeak[TL_COUNT]  = { 460, 700, 820, 520, 700, 820, 820, 820, 520, 760, 900, 900, 760, 900, 820, 600 };
static const u_char tileSlide[TL_COUNT] = { 190, 226, 232, 214, 222, 226, 226, 226, 200, 222, 232, 232, 222, 232, 228, 210 };
/* was unter dem Rad aufstaubt: 0 nichts, 1 Staub, 2 Schnee, 3 Wasser, 4 Erde/Gras */
static const u_char tileDust[TL_COUNT]  = { 0, 1, 2, 2, 1, 4, 4, 4, 0, 1, 2, 2, 3, 4, 2, 0 };

typedef struct {
    const char *name, *drive;               /* "FALKE", "HECKANTRIEB"                    */
    short wx, zf, zr;                       /* Raeder: halbe Spur, Achsen vor/hinter dem Schwerpunkt (cm) */
    short cgH;                              /* Schwerpunkt ueber dem Boden in Ruhe (cm)  */
    short rgYaw, rgPitch, rgRoll;           /* Traegheitsradien (cm)                     */
    short front;                            /* Antrieb vorn (256 = alles, 0 = Heckantrieb) */
    short brakeF;                           /* Anteil der Bremse vorn (256 = alles)       */
    short brake;                            /* Bremsverzoegerung (cm/s^2)                */
    short grip;                             /* Reifen vorn (256 = normal)                */
    short gripR;                            /* Reifen hinten                             */
    short arbF, arbR;                       /* Stabilisatoren vorn/hinten (256 = wie die Feder) */
    short steer;                            /* groesster Lenkeinschlag (r3d-Winkel)      */
    short acc[5];                           /* Vortrieb je Gang bei voller Leistung (cm/s^2) */
    short top[5];                           /* Tempo je Gang bei 7500/min (km/h)         */
    u_char stat[3];                         /* fuers Menue: Leistung, Grip, Wendigkeit (0..10) */
} CarSpec;

static const CarSpec carSpecs[2] = {
    { "FALKE", "HECKANTRIEB", 76, 124, -110, 46, 108, 100, 58, 0, 150, 1000, 262, 292, 300, 60, 330,
      { 760, 530, 390, 305, 246 }, { 58, 84, 113, 144, 181 }, { 9, 6, 9 } },
    { "BISON", "ALLRAD", 78, 112, -136, 50, 116, 106, 62, 96, 160, 960, 266, 300, 260, 80, 318,
      { 720, 505, 372, 292, 236 }, { 56, 82, 110, 141, 178 }, { 8, 9, 6 } },
};

typedef struct {
    const CarSpec *cs;
    long px, py, pz;                        /* Schwerpunkt (1/256 cm)                    */
    long vx, vy, vz;                        /* Tempo (V)                                 */
    long yaw, pitch, roll;                  /* Gieren, Nicken (> 0: Nase hoch), Wanken (> 0: rechts hoch) */
    long wy, wp, wr;                        /* Drehraten (Winkel pro Sekunde)            */
    int  steer;                             /* Lenkwinkel (r3d-Winkel, rechts > 0)       */
    int  throttle, brake, hand;             /* Eingaben 0..4096                          */
    int  gear;                              /* 0 = rueckwaerts, 1..5                     */
    int  rpm, shift;                        /* Drehzahl, Schaltpause (Schritte)          */
    int  revT;                              /* so lange steht er schon mit Bremse (Bilder) */
    int  sec;                               /* Abschnitt unter dem Schwerpunkt           */
    long comp[NW];                          /* Einfederung (1/256 cm, < 0 = Rad haengt)  */
    long load[NW];                          /* Radlast (A)                               */
    int  wsec[NW], tile[NW], slip[NW], spin[NW], rot[NW];
    int  contacts, air;                     /* Raeder am Boden, Schritte in der Luft     */
    int  water;                             /* Raeder im Wasser                          */
    int  hit, hitKind;                      /* staerkster Aufprall dieses Bilds (V)      */
    int  scrape;                            /* schleift an Leitplanke oder Fels          */
    int  landing;                           /* Staerke der letzten Landung (V)           */
    long kF, kR;                            /* Federrate je Rad (A pro cm)               */
    long iY, iP, iR;                        /* 652 / Traegheitsradius^2 (65536 = 1), spart Divisionen */
    int  dF, dR;                            /* Daempfung je Rad (A pro V, 256 = 1)       */
} Car;

enum { HIT_GROUND, HIT_RAIL, HIT_SOLID, HIT_POST, HIT_BOTTOM };

static Car car;
static int driveHelp = 1;                   /* Fahrhilfen: Schlupf beim Anfahren und Blockieren beim Bremsen (Optionen) */

/* Drehmomentkurve des Motors (256 = Spitze) bei 0, 1000 ... 8000/min */
static const short torqueCurve[9] = { 120, 150, 186, 218, 240, 252, 256, 246, 214 };

static int torque(int rpm)
{
    int i = CLAMP(rpm / 1000, 0, 7), f = rpm - i * 1000;
    return torqueCurve[i] + (torqueCurve[i + 1] - torqueCurve[i]) * CLAMP(f, 0, 1000) / 1000;
}

#define RPM_IDLE  900
#define RPM_LIMIT 7800
#define RPM_UP    7350
#define RPM_DOWN  3700

/* Drehzahl aus dem Tempo an den angetriebenen Raedern (V) */
static int rpm_for(const Car *c, long v, int gear)
{
    if (gear == 0) return (int)(ABS(v) * 7500 / (28 * 444));
    return (int)(ABS(v) * 7500 / ((long)c->cs->top[gear - 1] * 444));
}

/* Vortrieb aller angetriebenen Raeder zusammen (A); dreht die Drehzahl nach */
static long engine(Car *c, long vDrive, int spinning)
{
    int rpm = rpm_for(c, vDrive, c->gear), tgt;
    long a;
    /* beim Anfahren schleift die Kupplung, durchdrehende Raeder lassen den Motor hochdrehen */
    tgt = rpm;
    if (c->gear <= 1 && rpm < 3200) tgt = CLAMP(RPM_IDLE + (c->throttle * 2400 >> 12), rpm, 3200);
    if (spinning) tgt += c->throttle * 1800 >> 12;
    if (tgt < RPM_IDLE) tgt = RPM_IDLE;
    c->rpm += (tgt - c->rpm) >> 2;
    if (c->shift > 0 || c->rpm >= RPM_LIMIT) return 0;
    if (c->gear == 0) return -(long)(c->throttle * 340 >> 12) * 16;
    a = (long)c->cs->acc[c->gear - 1] * 16 * torque(c->rpm) >> 8;
    return a * c->throttle >> 12;
}

static void car_reset(Car *c, int s, const CarSpec *cs)
{
    int i;
    long share;
    c->cs = cs;
    s = CLAMP(s, 2, nsec - 3);
    c->sec = s;
    c->px = sec[s].x << 8;
    c->pz = sec[s].z << 8;
    c->py = (sec[s].y - cs->cgH) << 8;
    c->vx = c->vy = c->vz = 0;
    c->yaw = (long)sec[s].yaw << 4;
    c->pitch = c->roll = 0;
    c->wy = c->wp = c->wr = 0;
    c->steer = 0;
    c->gear = 1;
    c->rpm = RPM_IDLE;
    c->shift = 0;
    c->air = 0;
    /* Federn: jede traegt ihren Teil des Gewichts mit C0 Einfederung; Daempfung gut 40 % */
    share = (long)(-cs->zr) * 256 / (cs->zf - cs->zr);           /* Anteil der Vorderachse */
    c->kF = (long)G_ACC * share / 512 / C0;
    c->kR = (long)G_ACC * (256 - share) / 512 / C0;
    c->iY = (652L << 16) / ((long)cs->rgYaw * cs->rgYaw);
    c->iP = (652L << 16) / ((long)cs->rgPitch * cs->rgPitch);
    c->iR = (652L << 16) / ((long)cs->rgRoll * cs->rgRoll);
    c->dF = (int)(share * 4);
    c->dR = (int)((256 - share) * 4);
    for (i = 0; i < NW; i++) {
        c->comp[i] = C0 << 8;
        c->wsec[i] = s;
        c->tile[i] = TL_KIESWEG;
        c->slip[i] = c->spin[i] = 0;
        c->load[i] = 0;
    }
}

/* Tempo vorwaerts (V) */
static long car_speed(const Car *c)
{
    return (long)((((i64)c->vx) * isin(c->yaw >> 4) + ((i64)c->vz) * icos(c->yaw >> 4)) >> 12);
}

/* ein Physikschritt (1/120 s) */
static void car_step(Car *c)
{
    const CarSpec *cs = c->cs;
    int ya = (int)(c->yaw >> 4), sy = isin(ya), cy = icos(ya);
    int sp = isin((int)(c->pitch >> 4)), sr = isin((int)(c->roll >> 4));
    int sd = isin(c->steer), cd = icos(c->steer);
    long x = c->px >> 8, z = c->pz >> 8;
    long vf = (long)((((i64)c->vx) * sy + ((i64)c->vz) * cy) >> 12);
    long vs = (long)((((i64)c->vx) * cy - ((i64)c->vz) * sy) >> 12);
    long af = 0, as = 0, ay = G_ACC, ax = 0, az = 0, tq = 0, tp = 0, tr = 0, drive, vDrive = 0, sp2;
    int i, nDrive = 0, spinning = 0, water = 0;
    Ground g;

    /* Vortrieb: Tempo an den angetriebenen Raedern, durchdrehen aus dem letzten Schritt */
    for (i = 0; i < NW; i++) {
        int driven = i < 2 ? cs->front > 0 : cs->front < 256;
        if (!driven) continue;
        vDrive += vf;
        nDrive++;
        if (c->spin[i] > 0) spinning = 1;
    }
    vDrive /= nDrive ? nDrive : 1;
    drive = engine(c, vDrive, spinning);
    if (c->shift > 0) c->shift--;

    c->contacts = 0;
    for (i = 0; i < NW; i++) {
        int wx = (i & 1) ? cs->wx : -cs->wx, wz = i < 2 ? cs->zf : cs->zr, front = i < 2;
        long hx = x + ((wx * cy + wz * sy) >> 12), hz = z + ((-wx * sy + wz * cy) >> 12);
        /* Radmitte ganz ausgefedert: C0 unter ihrer Lage in Ruhe */
        long hub = c->py + ((long)(cs->cgH - WHEEL_R + C0) << 8) - (((long)wz * sp + (long)wx * sr) >> 4);
        long cp, F = 0, k = front ? c->kF : c->kR;
        int d = front ? c->dF : c->dR;
        ground(hx, hz, &c->wsec[i], &g);
        c->tile[i] = g.tile;
        cp = hub + (WHEEL_R << 8) - g.y8;
        if (waterY[g.sec] && g.y > sec[g.sec].y + waterY[g.sec] - 20 && ABS(g.t) < sec[g.sec].hw * 10 + 600) water++;
        if (cp > 0) {
            long dc = (cp - c->comp[i]) * 15 >> 1;           /* Einfedertempo (V) */
            /* Stabilisator: federt ein Rad mehr ein als das gegenueber, drueckt es zusaetzlich */
            long other = c->comp[i ^ 1] > 0 ? c->comp[i ^ 1] : 0;
            F = ((k * cp) >> 8) + ((d * dc) >> 8) + ((((k * (cp - other)) >> 8) * (front ? cs->arbF : cs->arbR)) >> 8);
            if (cp > (28L << 8)) F += (k * 6 * (cp - (28L << 8))) >> 8;     /* Anschlag */
            if (cp > (36L << 8)) {                                          /* durchgeschlagen */
                c->py -= (cp - (36L << 8)) >> 2;
                if (c->vy > 0) {
                    if (c->vy > c->hit) { c->hit = (int)c->vy; c->hitKind = HIT_BOTTOM; }
                    c->vy -= c->vy >> 2;
                }
                cp = 36L << 8;
            }
            if (F < 0) F = 0;
            c->contacts++;
        } else if (cp < -(12L << 8)) cp = -(12L << 8);      /* Rad haengt ganz aus */
        c->comp[i] = cp;
        c->load[i] = F;
        c->spin[i] = 0;
        c->slip[i] = 0;
        if (F <= 0) continue;

        /* Federkraft: nach oben, am Hang auch ein Stueck hangabwaerts */
        ay -= F;
        ax += (F * CLAMP(g.gx, -3000, 3000)) >> 12;
        az += (F * CLAMP(g.gz, -3000, 3000)) >> 12;
        tp += F * wz;
        tr += F * wx;

        /* Reifen */
        {
            /* Haftgrenze: Reibwert mal Last, bei viel Last etwas weniger (Lastempfindlichkeit) */
            long Fmax = (F * ((tileGrip[g.tile] * (front ? cs->grip : cs->gripR)) >> 8)) >> 8, sens;
            long vfi = vf - c->wy * wx / 652, vsi = vs + c->wy * wz / 652;
            long vl = front ? (vsi * sd + vfi * cd) >> 12 : vfi;
            long vt = front ? (vsi * cd - vfi * sd) >> 12 : vsi;
            long Fl = 0, Ft, lim, r, xr, f, s2;
            int share = front ? cs->front >> 1 : (256 - cs->front) >> 1;
            sens = 294 - (F * 38 / (G_ACC >> 2));           /* 256 bei einem Viertel des Gewichts */
            Fmax = (Fmax * CLAMP(sens, 150, 294)) >> 8;
            /* laengs: Antrieb, Bremse, Handbremse, Rollwiderstand */
            Fl = (drive * share) >> 8;
            if (c->brake && c->gear > 0) {
                long B = ((long)cs->brake * 16 * c->brake >> 12) * (front ? cs->brakeF : 256 - cs->brakeF) >> 9;
                if (driveHelp && B > (Fmax * 236 >> 8)) B = Fmax * 236 >> 8;   /* blockiert nicht */
                Fl -= SGN(vl) * (B < ABS(vl) * 40 ? B : ABS(vl) * 40);
            }
            if (c->hand && !front) {
                long H = (Fmax * 220) >> 8;
                Fl = -SGN(vl) * (H < ABS(vl) * 40 ? H : ABS(vl) * 40);
            }
            r = (F * tileRoll[g.tile]) >> 8;
            Fl -= SGN(vl) * (r < ABS(vl) * 40 ? r : ABS(vl) * 40);
            /* quer: Schraeglauf, bis zur Spitze steigend, danach rutscht der Reifen */
            r = CLAMP(vt, -200000, 200000);
            r = CLAMP((r << 10) / (ABS(vl) + V0), -16384, 16384) << 2;
            xr = (r << 12) / tilePeak[g.tile];
            if (ABS(xr) <= 4096) f = (xr * (6144 - ((xr * xr) >> 13))) >> 12;
            else {
                long e = (ABS(xr) - 4096) >> 1;
                if (e > 4096) e = 4096;
                f = SGN(xr) * (4096 - (((4096 - tileSlide[g.tile] * 16) * e) >> 12));
            }
            Ft = -((Fmax * f) >> 12);
            if (c->hand && !front) Ft = (Ft * 115) >> 8;
            /* Kreis der Kraefte: was laengs gebraucht wird, fehlt quer */
            if (ABS(Fl) > Fmax) {
                c->spin[i] = 1;
                Fl = SGN(Fl) * Fmax;
                lim = (Fmax * 100) >> 8;
            } else {
                long a = Fmax >> 4, b = Fl >> 4;
                lim = isqrt((u_long)(a * a - b * b)) << 4;
            }
            Ft = CLAMP(Ft, -lim, lim);
            c->slip[i] = (int)(ABS(vt) + (c->spin[i] ? 3000 : 0) + ((c->hand && !front) ? ABS(vl) >> 1 : 0));
            /* zurueck ins Fahrzeug */
            {
                long Fs = front ? (Ft * cd + Fl * sd) >> 12 : Ft;
                long Ff = front ? (Fl * cd - Ft * sd) >> 12 : Fl;
                af += Ff;
                as += Fs;
                tq += wz * Fs - wx * Ff;
            }
            s2 = vl * 45 >> 12;
            if (c->spin[i] && Fl * SGN(drive) > 0) s2 += SGN(drive) * 90;
            c->rot[i] = (c->rot[i] + (int)s2) & 4095;
        }
    }
    c->water = water;

    /* Kraefte am Boden unter dem Schwerpunkt lassen die Karosserie nicken und wanken */
    tp += af * cs->cgH;
    tr += as * cs->cgH;

    /* Fahrzeug -> Welt, Luftwiderstand, Wasser */
    ax += (af * sy + as * cy) >> 12;
    az += (af * cy - as * sy) >> 12;
    sp2 = isqrt((u_long)(((c->vx >> 4) * (c->vx >> 4)) + ((c->vz >> 4) * (c->vz >> 4)))) << 4;
    ax -= (long)(((i64)c->vx * sp2 * 1020) >> 32);
    az -= (long)(((i64)c->vz * sp2 * 1020) >> 32);
    if (water) {
        ax -= c->vx * water >> 5;
        az -= c->vz * water >> 5;
    }

    c->vx += DT(ax);
    c->vy += DT(ay);
    c->vz += DT(az);
    c->px += DTP(c->vx);
    c->py += DTP(c->vy);
    c->pz += DTP(c->vz);

    /* Drehungen: Drehmoment / Traegheit -> Winkelbeschleunigung */
    c->wy += DT((long)(((i64)tq * c->iY) >> 16));
    c->wp += DT((long)(((i64)tp * c->iP) >> 16));
    c->wr += DT((long)(((i64)tr * c->iR) >> 16));
    c->wp -= c->wp >> 6;
    c->wr -= c->wr >> 6;
    if (!c->contacts) {                     /* in der Luft: richtet sich langsam gerade */
        c->wp -= c->pitch >> 9;
        c->wr -= c->roll >> 8;
        c->wy -= c->wy >> 8;
        c->air++;
    } else {
        if (c->air > 12) c->landing = (int)c->vy;
        c->air = 0;
    }
    c->yaw += DT(c->wy);
    c->pitch = CLAMP(c->pitch + DT(c->wp), -10000, 10000);
    c->roll = CLAMP(c->roll + DT(c->wr), -9000, 9000);
}

/* ================================================================== Aufprall */

/* Objekte am Rand: Radius fuer den Aufprall (cm, 0 = nicht fest), umfahrbar (Pfosten) */
static const short objRadius[OB_COUNT] = {
    45, 45, 30, 45, 110, 0, 0, 150, 480, 340, 300, 28, 0, 0, 0, 0, 0, 0,
};
static const u_char objBreak[OB_COUNT] = { 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1 };
static u_char objDown[RS_MAXOBJ];           /* umgefahrene Pfosten und Stangen              */
static short  objFirst[RS_MAXSEC + 1];      /* erstes Objekt je Abschnitt (nach Abschnitt sortiert) */

static void objects_prepare(void)
{
    int i, o = 0;
    for (i = 0; i <= nsec; i++) {
        while (o < stg->nobj && stg->obj[o].sec < i) o++;
        objFirst[i] = (short)o;
    }
    for (i = 0; i < stg->nobj; i++) objDown[i] = 0;
}

static void note_hit(Car *c, long v, int kind)
{
    if (v > c->hit) { c->hit = (int)v; c->hitKind = kind; }
}

/* den Wagen um (dx, dz) cm verschieben und das Tempo in Richtung (nx, nz) (4096 = 1, zeigt vom
   Hindernis weg) abfangen; e = Rueckprall (256 = voll), fr = Reibung entlang (256 = keine) */
static void push_out(Car *c, long dx, long dz, int nx, int nz, int e, int fr, int lx, int lz, int kind)
{
    long vn = (c->vx * nx + c->vz * nz) >> 12, tx, tz;
    c->px += dx << 8;
    c->pz += dz << 8;
    if (vn >= 0) return;
    tx = c->vx - ((vn * nx) >> 12);
    tz = c->vz - ((vn * nz) >> 12);
    tx = (tx * fr) >> 8;
    tz = (tz * fr) >> 8;
    c->vx = tx - ((vn * nx) >> 12) * e / 256;
    c->vz = tz - ((vn * nz) >> 12) * e / 256;
    /* Stoss an einer Ecke dreht den Wagen: Hebelarm (lx, lz) im Fahrzeug */
    {
        int ya = (int)(c->yaw >> 4), sy = isin(ya), cy = icos(ya);
        long ix = -(vn * nx) >> 12, iz = -(vn * nz) >> 12;              /* Stossimpuls (V) */
        long fs = (ix * cy - iz * sy) >> 12, ff = (ix * sy + iz * cy) >> 12;
        c->wy += (long)(((i64)(lz * fs - lx * ff) * (c->iY * 40 / 652)) >> 16);
    }
    note_hit(c, -vn, kind);
}

/* Karosserie gegen steiles Gelaende (Fels, Schneewall, Boeschung), Leitplanken und das Ende des
   Gelaendes; Ecken und Seitenmitten der Karosserie */
static void collide_terrain(Car *c)
{
    static const short cxs[6] = { -86, 86, -86, 86, -90, 90 };
    static const short czs[6] = { 205, 205, -198, -198, 0, 0 };
    int ya = (int)(c->yaw >> 4), sy = isin(ya), cy = icos(ya);
    int sp = isin((int)(c->pitch >> 4)), sr = isin((int)(c->roll >> 4));
    int i, scrape = 0;
    Ground g;
    for (i = 0; i < 6; i++) {
        long x = (c->px >> 8) + ((cxs[i] * cy + czs[i] * sy) >> 12);
        long z = (c->pz >> 8) + ((-cxs[i] * sy + czs[i] * cy) >> 12);
        long bottom = (c->py >> 8) + BODY_LOW - (((long)czs[i] * sp + (long)cxs[i] * sr) >> 12);
        long pen, hw, lim;
        int si = c->sec, side;
        ground(x, z, &si, &g);
        pen = bottom - g.y;
        if (pen > 0) {
            long mag = isqrt((u_long)((long)g.gx * g.gx + (long)g.gz * g.gz));
            if (mag > 1500) {                                   /* Wand: seitlich hinaus */
                int nx = (int)((long)g.gx * 4096 / mag), nz = (int)((long)g.gz * 4096 / mag);
                long d = CLAMP(pen * 4096 / mag, 1, 40);
                push_out(c, (d * nx) >> 12, (d * nz) >> 12, nx, nz, 60, 235, cxs[i], czs[i], HIT_GROUND);
                scrape = 1;
            } else if (pen > 4) {                               /* Kuppe unterm Bauch: aufsetzen */
                c->py -= (pen - 4) << 7;
                if (c->vy > 0) { note_hit(c, c->vy, HIT_BOTTOM); c->vy >>= 1; }
            }
        }
        /* Leitplanke 55 cm neben der Fahrbahn, sonst das Ende des Gelaendes (ausser am Abgrund) */
        side = g.t < 0 ? 0 : 1;
        hw = sec[g.sec].hw * 10;
        lim = 0;
        if (sec[g.sec].flags & (side ? RS_RAIL_R : RS_RAIL_L)) lim = hw + 55;
        else if (g.outside && !(sec[g.sec].flags & (side ? RS_DROP_R : RS_DROP_L))) lim = ABS(g.t) - 1;
        if (lim && ABS(g.t) >= lim && (!(sec[g.sec].flags & (side ? RS_RAIL_R : RS_RAIL_L)) || ABS(g.t) < hw + 160)) {
            int s = g.sec, nx = side ? -secCos[s] : secCos[s], nz = side ? secSin[s] : -secSin[s];
            long d = CLAMP(ABS(g.t) - lim + 1, 1, 60);
            push_out(c, (d * nx) >> 12, (d * nz) >> 12, nx, nz, 50, 240, cxs[i], czs[i], lim == hw + 55 ? HIT_RAIL : HIT_GROUND);
            scrape = 1;
        }
    }
    c->scrape = scrape;
}

/* Baeume, Felsen, Haeuser (fest) und Pfosten (fallen um) */
static void collide_objects(Car *c, int *knocked)
{
    int ya = (int)(c->yaw >> 4), sy = isin(ya), cy = icos(ya);
    long x = c->px >> 8, z = c->pz >> 8;
    int s0 = CLAMP(c->sec - 8, 0, nsec), s1 = CLAMP(c->sec + 9, 0, nsec), o;
    *knocked = -1;
    for (o = objFirst[s0]; o < objFirst[s1]; o++) {
        const RsObj *ob = &stg->obj[o];
        long dx = ob->x - x, dz = ob->z - z, lx, lz, r = objRadius[ob->kind] * ob->scale / 100, px, pz;
        if (objDown[o]) continue;
        if (!r && !objBreak[ob->kind]) continue;
        if (ABS(dx) > 800 || ABS(dz) > 800) continue;
        if (ABS(ob->y - (c->py >> 8)) > 500) continue;
        if (objBreak[ob->kind]) r = 14;
        lx = (dx * cy - dz * sy) >> 12;                         /* im Fahrzeug: rechts, vorn */
        lz = (dx * sy + dz * cy) >> 12;
        px = 88 + r - ABS(lx);
        pz = 208 + r - ABS(lz);
        if (px <= 0 || pz <= 0) continue;
        if (objBreak[ob->kind]) {                               /* Pfosten fallen einfach um */
            objDown[o] = 1;
            *knocked = o;
            c->vx -= c->vx >> 5;
            c->vz -= c->vz >> 5;
            note_hit(c, 800, HIT_POST);
            continue;
        }
        if (px < pz) {                                          /* seitlich getroffen */
            int sg = lx > 0 ? -1 : 1, nx = sg * cy, nz = -sg * sy;
            push_out(c, (px * nx) >> 12, (px * nz) >> 12, nx, nz, 70, 220, (int)(lx > 0 ? 88 : -88), (int)lz, HIT_SOLID);
        } else {                                                /* vorn oder hinten */
            int sg = lz > 0 ? -1 : 1, nx = sg * sy, nz = sg * cy;
            push_out(c, (pz * nx) >> 12, (pz * nz) >> 12, nx, nz, 70, 200, (int)lx, (int)(lz > 0 ? 208 : -208), HIT_SOLID);
        }
    }
}

/* ================================================================== Fahren (ein Bild) */

/* Lenkung, Gas und Bremse (0..4096), Handbremse; auto = Automatik. Liefert umgefahrenes Objekt */
static int car_frame(Car *c, int steerIn, int gas, int brk, int hand, int autoBox, int shiftUp, int shiftDown)
{
    long v = car_speed(c);
    int maxSteer, tgt, n, knocked;
    /* weniger Einschlag bei Tempo, voller Einschlag zum Gegenlenken im Drift */
    maxSteer = (int)((long)c->cs->steer * 22400 / (22400 + ABS(v))) + 40;
    {
        int ya = (int)(c->yaw >> 4);
        long vs = (long)((((i64)c->vx) * icos(ya) - ((i64)c->vz) * isin(ya)) >> 12);
        if (steerIn && vs * steerIn > 1600 && ABS(v) > 3000) maxSteer = c->cs->steer;
    }
    tgt = steerIn * maxSteer;
    if (tgt > c->steer) c->steer = c->steer + 28 < tgt ? c->steer + 28 : tgt;
    if (tgt < c->steer) c->steer = c->steer - 28 > tgt ? c->steer - 28 : tgt;
    if (!steerIn) c->steer -= c->steer / 3;

    /* Rueckwaerts: im Stand die Bremse halten; vorwaerts: Gas geben */
    if (c->gear > 0 && brk && !gas && v < 300) { if (++c->revT > 30) { c->gear = 0; c->revT = 0; } }
    else {
        c->revT = 0;
        if (c->gear == 0 && gas && v > -300) c->gear = 1;
    }
    if (c->gear == 0) { int t = gas; gas = brk; brk = t; }
    /* das Gaspedal geht in gut 0,2 s ganz durch; drehen die Antriebsraeder durch, nimmt die
       Antriebsschlupfregelung Gas weg (mit einem Steuerkreuz gibt es nur Vollgas oder nichts) */
    if (gas > c->throttle + 300) gas = c->throttle + 300;
    if (driveHelp && gas && c->gear > 0) {
        int i, sp = 0;
        for (i = 0; i < NW; i++) if (c->spin[i] && (i < 2 ? c->cs->front > 0 : c->cs->front < 256)) sp++;
        if (sp) gas = c->throttle - 700 > 1200 ? c->throttle - 700 : 1200;
    }
    c->throttle = gas;
    c->brake = brk;
    c->hand = hand;

    /* Schalten */
    if (c->gear > 0 && c->shift <= 0) {
        if (autoBox) {
            if (c->rpm > RPM_UP && c->gear < 5 && c->contacts) { c->gear++; c->shift = 14; }
            else if (c->gear > 1 && c->rpm < RPM_DOWN && rpm_for(c, v, c->gear - 1) < RPM_UP - 600) { c->gear--; c->shift = 8; }
        } else {
            if (shiftUp && c->gear < 5) { c->gear++; c->shift = 10; }
            if (shiftDown && c->gear > 1 && rpm_for(c, v, c->gear - 1) < RPM_LIMIT + 200) { c->gear--; c->shift = 8; }
        }
    }

    c->hit = 0;
    for (n = 0; n < SUBSTEPS; n++) {
        car_step(c);
        collide_terrain(c);
    }
    c->sec = sec_find(c->sec, c->px >> 8, c->pz >> 8);
    collide_objects(c, &knocked);
    return knocked;
}

/* ================================================================== Bilder, Modelle */

#define PROJ_NEAR  16

static GfxTexture texAtlas, texHud, texFx, texLogo;
static Pano       sky;
static Mesh       meshObj[OB_COUNT], meshFar[OB_COUNT];   /* Far: einfache Fassung (Baeume) */
static Mesh       meshCar[2], meshWheel;
static u_char     haveFar[OB_COUNT];
static u_char     tileLod[TL_COUNT][3];    /* mittlere Farbe jeder Kachel (fuer die LOD-Stufe) */

/* mittlere Farbe der 64 x 64-Kacheln aus der 8-Bit-TIM des Atlas (liegt noch im Speicher) */
static void atlas_average(const u_long *tim)
{
    const u_long *q = tim + 2;
    const u_short *clut;
    const u_char *pix;
    int w, t, x, y;
    if (!(tim[1] & 8)) return;
    clut = (const u_short *)(q + 3);
    q += q[0] / 4;
    w = (int)((q[2] & 0xffff) * 2);                     /* Breite in Texeln (8 Bit) */
    pix = (const u_char *)(q + 3);
    for (t = 0; t < TL_COUNT; t++) {
        long r = 0, g = 0, b = 0;
        int u0 = (t & 3) * 64, v0 = (t >> 2) * 64;
        for (y = 0; y < 64; y += 2)
            for (x = 0; x < 64; x += 2) {
                u_short c = clut[pix[(v0 + y) * w + u0 + x]];
                r += c & 31; g += (c >> 5) & 31; b += (c >> 10) & 31;
            }
        /* 32 x 32 Proben zu 5 Bit -> 8 Bit (so wirkt die Farbe wie die Textur mit Farbe 128) */
        tileLod[t][0] = (u_char)(r >> 7);
        tileLod[t][1] = (u_char)(g >> 7);
        tileLod[t][2] = (u_char)(b >> 7);
    }
}

/* ================================================================== Licht */

static int sunX, sunY, sunZ, sunFlat;      /* Richtung zur Sonne (4096 = 1, y nach unten) */

static void light_setup(void)
{
    int cp = icos(stg->sunPitch), sp = isin(stg->sunPitch);
    sunX = (isin(stg->sunYaw) * cp) >> 12;
    sunZ = (icos(stg->sunYaw) * cp) >> 12;
    sunY = -sp;
    sunFlat = sp > 700 ? sp : 700;
}

/* Farbe fuer eine Flaechennormale (4096 = 1, ny < 0 zeigt nach oben); ebener Boden wird
   etwa 130 (128 = Textur unveraendert), der Sonne zugewandte Haenge heller, abgewandte
   dunkler; k/256 dunkelt zusaetzlich ab */
static void shade(int nx, int ny, int nz, int k, u_char *out)
{
    long d = ((long)nx * sunX + (long)ny * sunY + (long)nz * sunZ) >> 12;
    int c;
    if (d < 0) d = 0;
    d = (d << 12) / sunFlat;
    if (d > 6800) d = 6800;
    for (c = 0; c < 3; c++) {
        long v = ((long)stg->amb[c] * 128 + (((long)stg->sun[c] * d) >> 12) * 78) >> 8;
        v = (v * k) >> 8;
        out[c] = (u_char)(v > 255 ? 255 : v);
    }
}

/* ================================================================== Gelaende bauen */

#define CH_SEC  8                                   /* Abschnitte je Kachel               */
#define MAXCH   (RS_MAXSEC / CH_SEC + 2)
#define POOLV   13900
#define POOLF   10600
#define CH_NEAR 9000                                /* bis hierher die feine Kachel, dahinter die grobe */

typedef struct { Mesh m, far; VECTOR pos; short s0, s1; } Chunk;
static Chunk   chunks[MAXCH];
static int     nchunks;
static Mesh    meshWater;
static VECTOR  waterPos;
static int     haveWater;
static SVECTOR poolV[POOLV];
static PsmFace poolF[POOLF];
static int     nPoolV, nPoolF, poolFull;

/* Weltpunkt des Querprofils: Abschnitt i (auch vor dem Anfang/hinter dem Ende), Punkt k */
static void grid_point(int i, int k, long *x, long *y, long *z)
{
    long pt[NPROF], py[NPROF];
    int j = CLAMP(i, 0, nsec - 1);
    prof_points(j, pt, py);
    *x = sec[j].x + ((pt[k] * secCos[j]) >> 12);
    *y = py[k];
    *z = sec[j].z - ((pt[k] * secSin[j]) >> 12);
    if (i != j) {                                   /* ueber die Enden hinaus verlaengern */
        long d = (long)(i - j) * RS_SEC;
        *x += (d * secSin[j]) >> 12;
        *z += (d * secCos[j]) >> 12;
    }
}

/* Licht an Profilpunkt (i, k): Normale aus den Nachbarpunkten quer und laengs */
static void grid_light(int i, int k, u_char *out)
{
    long ax, ay, az, bx, by, bz, x0, y0, z0, x1, y1, z1, nx, ny, nz, len;
    int kl = k > 0 ? k - 1 : k, kr = k < NPROF - 1 ? k + 1 : k, dark = 256;
    grid_point(i, kl, &x0, &y0, &z0);
    grid_point(i, kr, &x1, &y1, &z1);
    ax = x1 - x0; ay = y1 - y0; az = z1 - z0;                   /* nach rechts */
    grid_point(i - 1, k, &x0, &y0, &z0);
    grid_point(i + 1, k, &x1, &y1, &z1);
    bx = x1 - x0; by = y1 - y0; bz = z1 - z0;                   /* nach vorn   */
    while (ABS(ax) > 2000 || ABS(ay) > 2000 || ABS(az) > 2000) { ax >>= 1; ay >>= 1; az >>= 1; }
    while (ABS(bx) > 2000 || ABS(by) > 2000 || ABS(bz) > 2000) { bx >>= 1; by >>= 1; bz >>= 1; }
    /* vorn x rechts zeigt bei y nach unten nach oben */
    nx = by * az - bz * ay;
    ny = bz * ax - bx * az;
    nz = bx * ay - by * ax;
    while (ABS(nx) > 16000 || ABS(ny) > 16000 || ABS(nz) > 16000) { nx >>= 1; ny >>= 1; nz >>= 1; }
    len = isqrt((u_long)(nx * nx + ny * ny + nz * nz));
    if (len < 1) len = 1;
    if (ny > 0) { nx = -nx; ny = -ny; nz = -nz; }
    dark += ((i * 7 + k * 13) & 15) - 8;                         /* etwas Unruhe */
    shade((int)(nx * 4096 / len), (int)(ny * 4096 / len), (int)(nz * 4096 / len), dark, out);
}

static SVECTOR *bv;
static PsmFace *bf;
static int      bnv, bnf;
static VECTOR   bc;                                 /* Mitte der Kachel (Vertices relativ dazu) */

static void build_begin(long x, long y, long z)
{
    bv = &poolV[nPoolV];
    bf = &poolF[nPoolF];
    bnv = bnf = 0;
    bc.vx = x; bc.vy = y; bc.vz = z;
}

static int build_vtx(long x, long y, long z)
{
    if (nPoolV + bnv >= POOLV) { poolFull = 1; return 0; }
    bv[bnv].vx = (short)(x - bc.vx);
    bv[bnv].vy = (short)(y - bc.vy);
    bv[bnv].vz = (short)(z - bc.vz);
    bv[bnv].pad = 0;
    return bnv++;
}

static PsmFace *build_face(void)
{
    if (nPoolF + bnf >= POOLF) { poolFull = 1; return 0; }
    return &bf[bnf++];
}

static void build_end(Mesh *m)
{
    mesh_init(m, bv, bnv, bf, bnf);
    mesh_set_texture(m, &texAtlas);
    nPoolV += bnv;
    nPoolF += bnf;
}

/* Kachel aus dem Atlas: u quer von ua nach ub (0..63), v laengs von va nach vb */
static void face_tile(PsmFace *f, int tile, int ua, int ub, int va, int vb)
{
    int u0 = (tile & 3) * 64, v0 = (tile >> 2) * 64;
    mesh_face_uv(f, u0 + ua, v0 + vb, u0 + ub, v0 + vb, u0 + ua, v0 + va, u0 + ub, v0 + va,
                 tileLod[tile][0], tileLod[tile][1], tileLod[tile][2]);
}

/* Leitplanke (Holm und Pfosten) an Abschnitt i, Seite side (0 links, 1 rechts) */
static void build_rail(int i, int side)
{
    long pt[NPROF], py[NPROF], t, x[2], y[2], z[2];
    int k, a[4];
    PsmFace *f;
    u_char c[3];
    for (k = 0; k < 2; k++) {
        int j = CLAMP(i + k, 0, nsec - 1);
        prof_points(j, pt, py);
        t = side ? sec[j].hw * 10 + 55 : -(sec[j].hw * 10 + 55);
        x[k] = sec[j].x + ((t * secCos[j]) >> 12);
        z[k] = sec[j].z - ((t * secSin[j]) >> 12);
        y[k] = py[side ? 6 : 4];
    }
    shade(0, -4096, 0, 250, c);
    /* Holm von 42 bis 76 cm ueber der Kante, von beiden Seiten sichtbar */
    a[0] = build_vtx(x[1], y[1] - 76, z[1]);
    a[1] = build_vtx(x[0], y[0] - 76, z[0]);
    a[2] = build_vtx(x[1], y[1] - 42, z[1]);
    a[3] = build_vtx(x[0], y[0] - 42, z[0]);
    if (!(f = build_face())) return;
    mesh_quad(f, a[0], a[1], a[2], a[3], c[0], c[1], c[2]);
    face_tile(f, TL_PLANKE, 0, 63, 0, 31);
    f->col[0].cd |= PSM_DOUBLE;
    /* Pfosten */
    a[0] = build_vtx(x[0] - 6, y[0] - 44, z[0]);
    a[1] = build_vtx(x[0] + 6, y[0] - 44, z[0]);
    a[2] = build_vtx(x[0] - 6, y[0] + 6, z[0]);
    a[3] = build_vtx(x[0] + 6, y[0] + 6, z[0]);
    if (!(f = build_face())) return;
    mesh_quad(f, a[0], a[1], a[2], a[3], (u_char)(c[0] * 3 / 4), (u_char)(c[1] * 3 / 4), (u_char)(c[2] * 3 / 4));
    face_tile(f, TL_PLANKE, 24, 39, 34, 63);
    f->col[0].cd |= PSM_DOUBLE;
}

/* weisse Linie quer ueber die Fahrbahn (Start, Ziel) */
static void build_line(int i)
{
    long pt[NPROF], py[NPROF];
    int a[4], k;
    PsmFace *f;
    prof_points(i, pt, py);
    for (k = 0; k < 4; k++) {
        long t = (k & 1) ? pt[6] : pt[4], d = (k & 2) ? 0 : 60;
        a[k] = build_vtx(sec[i].x + ((t * secCos[i] + d * secSin[i]) >> 12), ((k & 1) ? py[6] : py[4]) - 2,
                         sec[i].z + ((-t * secSin[i] + d * secCos[i]) >> 12));
    }
    if (!(f = build_face())) return;
    mesh_quad(f, a[0], a[1], a[2], a[3], 200, 200, 196);
}

static u_char lit[CH_SEC + 1][NPROF][3];           /* Licht an jedem Gitterpunkt der Kachel */

/* grobe Fassung fuer die Ferne: jeder zweite Abschnitt und jeder zweite Profilpunkt, ein
   Viertel der Flaechen, ohne Leitplanken; die Fahrbahn ohne Linien (u mitten aus der Kachel) */
static void chunk_build_far(Chunk *ch, int s0, int rows)
{
    static const u_char pts[6] = { 0, 2, 4, 6, 8, 10 }, strip[5][2] = { { 1, 0 }, { 2, 3 }, { 4, 4 }, { 7, 6 }, { 8, 9 } };
    int rr[CH_SEC / 2 + 2], nr = 0, r, k, base;
    long x, y, z;
    for (r = 0; r < rows - 1; r += 2) rr[nr++] = r;
    rr[nr++] = rows - 1;
    build_begin(ch->pos.vx, ch->pos.vy, ch->pos.vz);
    base = bnv;
    for (r = 0; r < nr; r++)
        for (k = 0; k < 6; k++) {
            grid_point(s0 + rr[r], pts[k], &x, &y, &z);
            build_vtx(x, y, z);
        }
    for (r = 0; r + 1 < nr; r++)
        for (k = 0; k < 5; k++) {
            int i0 = s0 + rr[r], tile = strip_tile(i0, strip[k][0]), c, dark;
            PsmFace *f;
            const u_char *col[4];
            if (tile == RS_NOTILE) tile = strip_tile(i0, strip[k][1]);
            if (tile == RS_NOTILE) continue;
            if (!(f = build_face())) break;
            mesh_quad(f, base + (r + 1) * 6 + k, base + (r + 1) * 6 + k + 1, base + r * 6 + k, base + r * 6 + k + 1, 128, 128, 128);
            {
                int va = (r & 1) ? 63 : 0, vb = 63 - va;
                if (k == 2) face_tile(f, tile, 20, 44, va, vb);
                else if (k < 2) face_tile(f, tile, 63, 0, va, vb);
                else face_tile(f, tile, 0, 63, va, vb);
            }
            col[0] = lit[rr[r + 1]][pts[k]];
            col[1] = lit[rr[r + 1]][pts[k + 1]];
            col[2] = lit[rr[r]][pts[k]];
            col[3] = lit[rr[r]][pts[k + 1]];
            dark = tile == TL_WALDBODEN ? 204 : tile == TL_EISWEG ? 236 : 256;
            for (c = 0; c < 4; c++)
                mesh_face_color(f, c, (u_char)((col[c][0] * dark) >> 8), (u_char)((col[c][1] * dark) >> 8), (u_char)((col[c][2] * dark) >> 8));
        }
    build_end(&ch->far);
    mesh_set_sort(&ch->far, R3D_SORT_FAR, 0);
}

static void chunk_build(Chunk *ch, int s0, int s1)
{
    int i, k, r, base, rows = s1 - s0 + 1, m = (s0 + s1) >> 1;
    long x, y, z;
    build_begin(sec[m].x, sec[m].y, sec[m].z);
    ch->s0 = (short)s0;
    ch->s1 = (short)s1;
    /* Gitter: rows x NPROF Punkte */
    base = bnv;
    for (i = s0; i <= s1; i++)
        for (k = 0; k < NPROF; k++) {
            grid_point(i, k, &x, &y, &z);
            build_vtx(x, y, z);
            grid_light(i, k, lit[i - s0][k]);
        }
    for (r = 0; r + 1 < rows; r++) {
        int i0 = s0 + r;
        for (k = 0; k < NPROF - 1; k++) {
            int tile = strip_tile(i0, k), ua, ub, va = (r & 1) ? 63 : 0, vb = (r & 1) ? 0 : 63, c, dark;
            PsmFace *f;
            const u_char *col[4];
            if (tile == RS_NOTILE) continue;
            if (!(f = build_face())) break;
            mesh_quad(f, base + (r + 1) * NPROF + k, base + (r + 1) * NPROF + k + 1, base + r * NPROF + k, base + r * NPROF + k + 1, 128, 128, 128);
            /* u: an der Fahrbahn 0, nach aussen 63; die Fahrbahn gespiegelt um die Mitte */
            if (k == 4) { ua = 0; ub = 63; }
            else if (k == 5) { ua = 63; ub = 0; }
            else if (k < 4) { ua = 63; ub = 0; }
            else { ua = 0; ub = 63; }
            face_tile(f, tile, ua, ub, va, vb);
            col[0] = lit[r + 1][k];
            col[1] = lit[r + 1][k + 1];
            col[2] = lit[r][k];
            col[3] = lit[r][k + 1];
            dark = tile == TL_WALDBODEN ? 204 : tile == TL_EISWEG ? 236 : 256;   /* unter den Baeumen dunkler */
            for (c = 0; c < 4; c++)
                mesh_face_color(f, c, (u_char)((col[c][0] * dark) >> 8), (u_char)((col[c][1] * dark) >> 8), (u_char)((col[c][2] * dark) >> 8));
        }
    }
    for (i = s0; i < s1; i++) {
        if (sec[i].flags & RS_RAIL_L) build_rail(i, 0);
        if (sec[i].flags & RS_RAIL_R) build_rail(i, 1);
        if (i == stg->startSec || i == stg->finishSec) build_line(i);
    }
    build_end(&ch->m);
    mesh_set_sort(&ch->m, R3D_SORT_FAR, 0);
    ch->pos = bc;
    chunk_build_far(ch, s0, rows);
}

/* Wasser in den Furten: halbdurchsichtig ueber dem Bachbett */
static void water_build(void)
{
    int i, first = -1;
    haveWater = 0;
    for (i = 0; i < nsec - 1; i++) if (waterY[i]) { first = i; break; }
    if (first < 0) return;
    build_begin(sec[first].x, sec[first].y, sec[first].z);
    for (i = first; i < nsec - 1; i++) {
        long pt[NPROF], py[NPROF];
        int a[4], k;
        PsmFace *f;
        if (!waterY[i] || !waterY[i + 1]) continue;
        for (k = 0; k < 4; k++) {
            int j = i + ((k & 2) ? 0 : 1);
            long t;
            prof_points(j, pt, py);
            t = (k & 1) ? pt[8] : pt[2];
            a[k] = build_vtx(sec[j].x + ((t * secCos[j]) >> 12), sec[j].y + waterY[j], sec[j].z - ((t * secSin[j]) >> 12));
        }
        if (!(f = build_face())) break;
        mesh_quad(f, a[0], a[1], a[2], a[3], 110, 120, 130);
        face_tile(f, TL_WASSER, 0, 63, (i & 1) ? 63 : 0, (i & 1) ? 0 : 63);
        f->col[0].cd |= PSM_SEMI;
    }
    build_end(&meshWater);
    waterPos = bc;
    mesh_set_sort(&meshWater, R3D_SORT_NEAR, -8);
    haveWater = meshWater.nfaces > 0;
}

static void terrain_build(void)
{
    int s;
    nPoolV = nPoolF = nchunks = poolFull = 0;
    light_setup();
    for (s = 0; s < nsec - 1 && nchunks < MAXCH; s += CH_SEC) {
        int e = s + CH_SEC < nsec - 1 ? s + CH_SEC : nsec - 1;
        chunk_build(&chunks[nchunks++], s, e);
    }
    water_build();
}

/* ================================================================== Kamera */

enum { CAM_CHASE, CAM_FAR, CAM_BONNET, CAM_COUNT };
static int    camMode;
static VECTOR camEye, camAt;
static int    camSec;
static long   camYaw;                              /* folgt der Fahrtrichtung weich (65536 = 360) */
static int    shake;

static void camera_reset(const Car *c)
{
    camYaw = c->yaw;
    camSec = c->sec;
}

/* Verfolgerkamera: schaut weich in Fahrtrichtung (im Drift nicht stur aufs Heck), bleibt ueber
   dem Gelaende und wackelt bei harten Landungen */
static void camera_update(const Car *c, int snap)
{
    static const short back[CAM_COUNT] = { 560, 860, -70 }, up[CAM_COUNT] = { 170, 300, 92 };
    long v = isqrt((u_long)((c->vx >> 4) * (c->vx >> 4) + (c->vz >> 4) * (c->vz >> 4)));
    long want = c->yaw, d;
    int ya, sy, cy;
    Ground g;
    if (v > 300 && camMode != CAM_BONNET) {
        /* bei Tempo zwischen Blickrichtung und Fahrtrichtung, rueckwaerts bleibt die Nase */
        long mv = (long)r3d_atan2((int)(c->vx >> 4), (int)(c->vz >> 4)) << 4;
        long diff = (long)(short)(mv - c->yaw);
        if (ABS(diff) < 12000) want = c->yaw + diff / 2;
    }
    d = (long)(short)(want - camYaw);
    if (snap) camYaw = want;
    else camYaw += camMode == CAM_BONNET ? d : d / 8;
    ya = (int)(camYaw >> 4);
    sy = isin(ya);
    cy = icos(ya);
    if (camMode == CAM_BONNET) {
        int sp = isin((int)(c->pitch >> 4)), sr = isin((int)(c->roll >> 4));
        long fx = (c->px >> 8) + ((sy * 60L) >> 12), fz = (c->pz >> 8) + ((cy * 60L) >> 12);
        camEye.vx = fx;
        camEye.vz = fz;
        camEye.vy = (c->py >> 8) - up[CAM_BONNET] - ((60L * sp) >> 12);
        camAt.vx = fx + ((sy * 2000L) >> 12);
        camAt.vz = fz + ((cy * 2000L) >> 12);
        camAt.vy = camEye.vy - ((2000L * sp) >> 12) + 30;
        (void)sr;
    } else {
        long bx = (c->px >> 8) - ((sy * (long)back[camMode]) >> 12), bz = (c->pz >> 8) - ((cy * (long)back[camMode]) >> 12);
        long by = (c->py >> 8) - up[camMode], gy;
        camSec = sec_find(camSec, bx, bz);
        {
            int si = camSec;
            ground(bx, bz, &si, &g);
            gy = g.y - 110;                              /* nie im Hang oder im Fels */
        }
        if (by > gy) by = gy;
        if (snap) { camEye.vx = bx; camEye.vy = by; camEye.vz = bz; }
        else {
            camEye.vx += (bx - camEye.vx) / 2;
            camEye.vz += (bz - camEye.vz) / 2;
            camEye.vy += (by - camEye.vy) / 4;
            if (camEye.vy > gy) camEye.vy = gy;
        }
        camAt.vx = (c->px >> 8) + ((sy * 500L) >> 12);
        camAt.vz = (c->pz >> 8) + ((cy * 500L) >> 12);
        camAt.vy = (c->py >> 8) - 40 - (camMode == CAM_FAR ? 60 : 0);
    }
    if (shake > 0) {
        camEye.vy += (rnd(shake * 2 + 1) - shake);
        camAt.vy += (rnd(shake + 1) - shake / 2);
        shake -= 1 + shake / 8;
    }
    camSec = sec_find(camSec, camEye.vx, camEye.vz);
}

/* ================================================================== Welt zeichnen */

static int sunCol;                                 /* Spalte der Sonne im Panorama */

/* Objekt mit Skalierung (100 = 1), umgefallene Pfosten liegen */
static void draw_object(const Mesh *m, const RsObj *ob, int down, int dy)
{
    MATRIX w;
    SVECTOR rot;
    int s = ob->scale * 4096 / 100, i, j;
    rot.vx = (short)(down ? 1024 : 0);
    rot.vy = ob->yaw;
    rot.vz = 0;
    r3d_rot_matrix(&rot, &w);
    if (s != 4096)
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++) w.m[i][j] = (short)((w.m[i][j] * s) >> 12);
    w.t[0] = ob->x;
    w.t[1] = ob->y + dy;
    w.t[2] = ob->z;
    r3d_draw_mesh_matrix(m, 0, &w);
}

/* Zuschauer springen zurueck, wenn der Wagen kommt (und jubeln) */
static int crowd_dodge(const RsObj *ob, int o);

/* die Objekte der Abschnitte s0 .. s1 - 1 (nur aus sichtbaren Kacheln, siehe draw_world) */
static void draw_objects(int s0, int s1, long range)
{
    int o;
    long ex = camEye.vx, ez = camEye.vz;
    int fy = isin((int)(camYaw >> 4)), fz = icos((int)(camYaw >> 4));
    for (o = objFirst[s0]; o < objFirst[s1]; o++) {
        const RsObj *ob = &stg->obj[o];
        long dx = ob->x - ex, dz = ob->z - ez, ad = ABS(dx) + ABS(dz), ahead;
        const Mesh *m = &meshObj[ob->kind];
        int dy = 0;
        if (ad > range) continue;
        ahead = (dx * fy + dz * fz) >> 12;                       /* hinter der Kamera: weg */
        if (ahead < -1200) continue;
        if (ob->kind == OB_LEITPFOSTEN || ob->kind == OB_SCHNEESTANGE || ob->kind == OB_ZAUN) { if (ad > 7000) continue; }
        else if (ob->kind == OB_ZUSCHAUER) { if (ad > 9000) continue; dy = crowd_dodge(ob, o); }
        else if (ob->kind == OB_HEU && ad > 11000) continue;
        if (haveFar[ob->kind] && ad > 3600) m = &meshFar[ob->kind];
        draw_object(m, ob, objDown[o], dy);
    }
}

static void fx_draw(void);

/* Auto: Karosserie im Schwerpunkt, Raeder an den Naben mit Einfedern, Lenkeinschlag und Drehung */
/* Schatten: dunkles Viereck unter dem Wagen, auf den Boden gelegt. Er kommt vor den Boden,
   aber hinter den Wagen: dafuer sortiert der Wagen um CAR_BIAS nach vorn (load_assets). */
#define CAR_BIAS 480
static void draw_shadow(const Car *c)
{
    int i, sx[4], sy[4], z, zmin = 1 << 30, si = c->sec, ya = (int)(c->yaw >> 4), sn = isin(ya), cs = icos(ya), d;
    long lift;
    VECTOR p;
    Ground g;
    POLY_F4 *q;
    DR_TPAGE *tp;
    u_long *ot;
    ground(c->px >> 8, c->pz >> 8, &si, &g);
    lift = g.y - (c->py >> 8) - c->cs->cgH;          /* > 0: in der Luft */
    d = 84 - (int)(lift > 0 ? lift / 3 : 0);
    if (d < 16) return;
    for (i = 0; i < 4; i++) {
        long lx = (i & 1) ? c->cs->wx + 30 : -(c->cs->wx + 30), lz = (i & 2) ? c->cs->zr - 84 : c->cs->zf + 92;
        p.vx = (c->px >> 8) + ((lx * cs + lz * sn) >> 12);
        p.vz = (c->pz >> 8) + ((-lx * sn + lz * cs) >> 12);
        ground(p.vx, p.vz, &si, &g);
        p.vy = g.y - 3;
        z = r3d_project(&p, &sx[i], &sy[i]);
        if (z < 40) return;
        if (z < zmin) zmin = z;
    }
    q = (POLY_F4 *)gfx_alloc(sizeof(POLY_F4));
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!q || !tp) return;
    setPolyF4(q);
    setSemiTrans(q, 1);
    setXY4(q, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2], sx[3], sy[3]);
    setRGB0(q, d, d, d);
    i = r3d_ot_index(zmin) - 1;
    ot = gfx_ot() + (i < R3D_OT_FIRST ? R3D_OT_FIRST : i);
    addPrim(ot, q);
    setDrawTPage(tp, 0, 1, getTPage(0, 2, 0, 0));    /* Mischmodus 2: Hintergrund minus Farbe */
    addPrim(ot, tp);
}

static void draw_car(const Car *c, int ci)
{
    MATRIX body, rel, out;
    SVECTOR rot;
    int i;
    rot.vx = (short)(c->pitch >> 4);
    rot.vy = (short)(c->yaw >> 4);
    rot.vz = (short)(-(c->roll >> 4));
    r3d_rot_matrix(&rot, &body);
    body.t[0] = c->px >> 8;
    body.t[1] = c->py >> 8;
    body.t[2] = c->pz >> 8;
    if (camMode == CAM_BONNET) return;
    r3d_draw_mesh_matrix(&meshCar[ci], 0, &body);
    for (i = 0; i < NW; i++) {
        int wx = (i & 1) ? c->cs->wx : -c->cs->wx, wz = i < 2 ? c->cs->zf : c->cs->zr;
        long drop = C0 - (c->comp[i] >> 8);                  /* Rad unter der Ruhelage */
        drop = CLAMP(drop, -14, 24);
        rot.vx = (short)((i & 1) ? c->rot[i] : -c->rot[i]);
        rot.vy = (short)((i < 2 ? c->steer : 0) + ((i & 1) ? 0 : 2048));
        rot.vz = 0;
        r3d_rot_matrix(&rot, &rel);
        rel.t[0] = wx;
        rel.t[1] = c->cs->cgH - WHEEL_R + drop;
        rel.t[2] = wz;
        r3d_matrix_compose(&body, &rel, &out);
        r3d_draw_mesh_matrix(&meshWheel, 0, &out);
    }
    draw_shadow(c);                                  /* danach: im selben OT-Eintrag zuerst gezeichnet */
}

static void draw_world(const Car *c, int ci)
{
    int i;
    long far, range;
    SVECTOR rot0;
    rot0.vx = rot0.vy = rot0.vz = 0;
    r3d_camera_lookat(&camEye, &camAt);
    pano_draw(&sky);
    /* Kacheln hinter dem Nebel fallen weg, ferne kommen grob; Objekte nur aus den sichtbaren */
    far = stg->fogFar + 2400;
    range = stg->fogFar * 4 / 5 < 17000 ? stg->fogFar * 4 / 5 : 17000;
    for (i = 0; i < nchunks; i++) {
        Chunk *ch = &chunks[i];
        long dx = ch->pos.vx - camEye.vx, dz = ch->pos.vz - camEye.vz, ad = ABS(dx) + ABS(dz);
        if (ad > far) continue;
        r3d_draw_mesh(ad > CH_NEAR ? &ch->far : &ch->m, &ch->pos, &rot0);
        if (ad < range + 2400) draw_objects(ch->s0, ch->s1, range);
    }
    if (haveWater) r3d_draw_mesh(&meshWater, &waterPos, &rot0);
    if (c) draw_car(c, ci);
    fx_draw();
    (void)sunCol;
}

/* ================================================================== Staub, Schnee, Wasser, Funken */

#define MAX_FX 72
enum { FX_DUST, FX_SNOW, FX_SPLASH, FX_SPARK, FX_SMOKE, FX_CLOD };
typedef struct {
    VECTOR pos;
    short  vx, vy, vz;                     /* cm pro Bild * 16 */
    short  t, life, size;
    u_char kind, r, g, b;
} Fx;
static Fx  fxs[MAX_FX];
static int fxNext;

static void fx_clear(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
}

static void fx_add(int kind, long x, long y, long z, int vx, int vy, int vz, int life, int size, const u_char *col)
{
    Fx *f = &fxs[fxNext];
    fxNext = (fxNext + 1) % MAX_FX;
    f->kind = (u_char)kind;
    f->pos.vx = x; f->pos.vy = y; f->pos.vz = z;
    f->vx = (short)vx; f->vy = (short)vy; f->vz = (short)vz;
    f->t = 0;
    f->life = (short)life;
    f->size = (short)size;
    f->r = col[0]; f->g = col[1]; f->b = col[2];
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->pos.vx += f->vx >> 4;
        f->pos.vy += f->vy >> 4;
        f->pos.vz += f->vz >> 4;
        switch (f->kind) {
        case FX_SPLASH: case FX_SPARK: case FX_CLOD:
            f->vy += 5;                                   /* faellt */
            break;
        default:                                          /* Staub steigt langsam und bremst */
            f->vx -= f->vx >> 4;
            f->vz -= f->vz >> 4;
            f->vy -= f->vy >> 4;
            if (f->vy > -12) f->vy -= 1;
            break;
        }
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png: Ausschnitt (u, v, sz x sz), halbe Groesse in Welteinheiten;
   mode 0 = halb durchsichtig, 1 = additiv (Funken) */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 150 || z > 9000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 40) w = 40;                             /* dicht vor der Kamera keine grossen Bloecke */
    if (z < 550 && mode >= 0) {                     /* und dort ausblenden */
        r = r * (z - 150) / 400;
        g = g * (z - 150) / 400;
        b = b * (z - 150) / 400;
    }
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u;
    v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, mode >= 0);                     /* mode -1: deckend, 0: halb, 1: dazu addiert */
    if (mode < 0) mode = 0;
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (texFx.tpage & ~0x60) | (mode << 5);
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z - 20 > 0 ? z - 20 : 0), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, r, g, b, grow;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;
        r = (f->r * k) >> 12;
        g = (f->g * k) >> 12;
        b = (f->b * k) >> 12;
        grow = f->size + f->t * 2;
        switch (f->kind) {
        /* Staub, Schnee und Wasser werden addiert und blenden so zum Ende hin aus */
        case FX_DUST:   fx_quad(&f->pos, grow, 0, 0, 32, r, g, b, 1); break;
        case FX_SMOKE:  fx_quad(&f->pos, grow, 0, 0, 32, r, g, b, 1); break;
        case FX_SNOW:   fx_quad(&f->pos, grow, 32, 0, 32, r, g, b, 1); break;
        case FX_SPLASH: fx_quad(&f->pos, f->size + f->t, 64, 0, 32, r, g, b, 1); break;
        case FX_SPARK:  fx_quad(&f->pos, f->size, 96, 0, 16, r, g, b, 1); break;
        case FX_CLOD:   fx_quad(&f->pos, f->size, 112, 0, 16, f->r, f->g, f->b, -1); break;
        }
    }
}

/* Was die Raeder aufwirbeln: nach Untergrund (tileDust), Tempo und Schlupf */
static void fx_wheels(const Car *c, int frameNo)
{
    static const u_char snowCol[3] = { 92, 96, 108 }, waterCol[3] = { 76, 88, 100 }, smokeCol[3] = { 54, 54, 58 };
    static const u_char sparkCol[3] = { 255, 200, 90 };
    long v = car_speed(c);
    int i, ya = (int)(c->yaw >> 4), sy = isin(ya), cy = icos(ya);
    long av = ABS(v);
    for (i = 0; i < NW; i++) {
        int wx = (i & 1) ? c->cs->wx : -c->cs->wx, wz = i < 2 ? c->cs->zf : c->cs->zr, kind, amount, life;
        long x, y, z, gy;
        u_char col[3];
        if (c->load[i] <= 0) continue;
        kind = tileDust[c->tile[i]];
        amount = (int)(av >> 7) + (c->slip[i] >> 6);          /* 0 .. etwa 80 */
        if (!kind || amount < 10) continue;
        if (i < 2 && c->slip[i] < 2000 && kind != 3) continue; /* vorn nur, wenn sie rutschen */
        if (((frameNo + i * 3) & 3) && amount < 60) continue;
        x = (c->px >> 8) + ((wx * cy + wz * sy) >> 12);
        z = (c->pz >> 8) + ((-wx * sy + wz * cy) >> 12);
        gy = (c->py >> 8) + c->cs->cgH - 10;
        y = gy;
        life = 30 + (amount >> 1);
        switch (kind) {
        case 1:                                           /* Schotterstaub in der Farbe des Bodens */
            col[0] = (u_char)((tileLod[c->tile[i]][0] >> 1) + 8);
            col[1] = (u_char)((tileLod[c->tile[i]][1] >> 1) + 7);
            col[2] = (u_char)((tileLod[c->tile[i]][2] >> 1) + 5);
            fx_add(FX_DUST, x, y, z, (int)(-c->vx >> 5) + rnd(40) - 20, -20 - rnd(30), (int)(-c->vz >> 5) + rnd(40) - 20, life, 40, col);
            if (c->slip[i] > 3000 && rnd(3) == 0) {
                col[0] = tileLod[c->tile[i]][0]; col[1] = tileLod[c->tile[i]][1]; col[2] = tileLod[c->tile[i]][2];
                fx_add(FX_CLOD, x, y - 10, z, (int)(-c->vx >> 4) + rnd(60) - 30, -60 - rnd(60), (int)(-c->vz >> 4) + rnd(60) - 30, 26, 8, col);
            }
            break;
        case 2:                                           /* Schnee */
            fx_add(FX_SNOW, x, y, z, (int)(-c->vx >> 5) + rnd(50) - 25, -30 - rnd(40), (int)(-c->vz >> 5) + rnd(50) - 25, life, 36, snowCol);
            break;
        case 3:                                           /* Wasser */
            if (av > 1600) fx_add(FX_SPLASH, x, y - 20, z, (int)(c->vx >> 5) + rnd(80) - 40, -120 - rnd(80), (int)(c->vz >> 5) + rnd(80) - 40, 34, 40, waterCol);
            break;
        case 4:                                           /* Gras und Erde: Brocken */
            col[0] = tileLod[c->tile[i]][0]; col[1] = tileLod[c->tile[i]][1]; col[2] = tileLod[c->tile[i]][2];
            fx_add(FX_CLOD, x, y - 10, z, (int)(-c->vx >> 4) + rnd(60) - 30, -50 - rnd(60), (int)(-c->vz >> 4) + rnd(60) - 30, 24, 8, col);
            break;
        }
    }
    /* quietschende Reifen auf Asphalt: Rauch */
    for (i = 2; i < NW; i++) {
        if (c->load[i] <= 0 || c->tile[i] != TL_ASPHALT || c->slip[i] < 3500 || ((frameNo + i) & 3)) continue;
        {
            int wx = (i & 1) ? c->cs->wx : -c->cs->wx, wz = c->cs->zr;
            long x = (c->px >> 8) + ((wx * cy + wz * sy) >> 12), z = (c->pz >> 8) + ((-wx * sy + wz * cy) >> 12);
            fx_add(FX_SMOKE, x, (c->py >> 8) + c->cs->cgH - 20, z, rnd(30) - 15, -14, rnd(30) - 15, 50, 46, smokeCol);
        }
    }
    /* Funken an Leitplanke und Fels */
    if (c->scrape && av > 900) {
        int side = rnd(2) ? 1 : -1;
        long x = (c->px >> 8) + ((side * 90 * cy) >> 12), z = (c->pz >> 8) + ((-side * 90 * sy) >> 12);
        for (i = 0; i < 2; i++)
            fx_add(FX_SPARK, x, (c->py >> 8) + 10, z, (int)(c->vx >> 5) + rnd(120) - 60, -60 - rnd(80), (int)(c->vz >> 5) + rnd(120) - 60, 14 + rnd(8), 6, sparkCol);
    }
}

/* ================================================================== Anzeige */

static SoundSample sndEngine, sndGravel, sndSkid, sndBeep, sndGo, sndShift, sndLand, sndCrash, sndRail;
static SoundSample sndSplash, sndPost, sndCheer, sndNote, sndMove, sndSelect, sndFinish;

static int sNote, sMsg, sTop, sSmall, sMenu;
static char msgText[40];
static int  msgTime;

static void message(const char *t, int frames)
{
    int i;
    for (i = 0; i < 39 && t[i]; i++) msgText[i] = t[i];
    msgText[i] = 0;
    msgTime = frames;
}

static void print_centered(int stream, const char *text, int cols)
{
    int n = 0, i;
    while (text[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", text);
}

/* Text auf n Zeichen bringen, links- oder rechtsbuendig (FntPrint kennt keine Feldbreiten);
   gibt das Ende zurueck, damit man weiter anhaengen kann */
static char *pad_text(char *d, const char *s, int n, int right)
{
    int l = 0, i;
    while (s[l]) l++;
    if (l > n) l = n;
    if (right) for (i = l; i < n; i++) *d++ = ' ';
    for (i = 0; i < l; i++) *d++ = s[i];
    if (!right) for (i = l; i < n; i++) *d++ = ' ';
    *d = 0;
    return d;
}

/* Zeit in Bildern (60 pro s) als "1:23.45" */
static void time_text(char *b, long t, int sign)
{
    long a = t < 0 ? -t : t, m = a / 3600, s = (a / 60) % 60, h = (a % 60) * 100 / 60;
    if (sign) sprintf(b, "%c%ld.%02ld", t < 0 ? '-' : '+', a / 60, h);
    else sprintf(b, "%ld:%02ld.%02ld", m, s, h);
}

/* grosse Zeit aus 7-Segment-Ziffern: m:ss.hh */
static void draw_time(int x, int y, long t, u_char r, u_char g, u_char b)
{
    long m = t / 3600, s = (t / 60) % 60, h = (t % 60) * 100 / 60;
    if (m > 9) m = 9;
    hud_number(x, y, (int)m, 1, r, g, b, 1);
    gfx_rect(x + 12, y + 3, 2, 2, r, g, b, 1);
    gfx_rect(x + 12, y + 9, 2, 2, r, g, b, 1);
    /* Ziffer fuer Ziffer: hud_number zeigt fuehrende Nullen dunkel, die Uhr soll sie zeigen */
    hud_number(x + 16, y, (int)(s / 10), 1, r, g, b, 1);
    hud_number(x + 27, y, (int)(s % 10), 1, r, g, b, 1);
    gfx_rect(x + 39, y + 12, 2, 2, r, g, b, 1);
    hud_number(x + 43, y, (int)(h / 10), 1, r, g, b, 1);
    hud_number(x + 54, y, (int)(h % 10), 1, r, g, b, 1);
}

/* Ausschnitt aus hud.png verkleinert zeichnen (u, v, 32 x 32 -> sz x sz) */
static void hud_icon_small(int x, int y, int u, int v, int sz)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texHud.u;
    v += texHud.v;
    setPolyFT4(p);
    setXY4(p, x, y, x + sz, y, x, y + sz, x + sz, y + sz);
    setUV4(p, u, v, u + 31, v, u, v + 31, u + 31, v + 31);
    p->tpage = texHud.tpage;
    p->clut = texHud.clut;
    setRGB0(p, 128, 128, 128);
    addPrim(gfx_ot() + 2, p);
}

/* ---- Ansagen: Bildchen aus hud.png (32 x 32): Zeile 0 links K, 1..6, Zeile 1 rechts,
        Zeile 2 Kuppe, Sprung, Senke, Wellen, Furt, Eis, Ziel, Achtung ---- */
static void note_icon(int x, int y, const RsNote *n, int small)
{
    int u, v;
    if (n->kind == NT_LINKS || n->kind == NT_RECHTS) { u = n->grade * 32; v = n->kind == NT_LINKS ? 0 : 32; }
    else { u = (n->kind - NT_KUPPE) * 32; v = 64; }
    if (small) hud_icon_small(x, y, u, v, 24);
    else gfx_sprite_part(&texHud, x, y, u, v, 32, 32, 2);
}

static int noteIdx, noteShown, noteAnim;

/* welche Ansage kommt als naechste: die erste, deren Stelle noch vor dem Wagen liegt */
static void notes_update(const Car *c)
{
    while (noteIdx < stg->nnote && stg->note[noteIdx].sec < c->sec - 1) noteIdx++;
}

/* so weit voraus sagt der Beifahrer an (Abschnitte): 4,5 s bei Tempo, mindestens 70 m */
static int note_reach(const Car *c)
{
    long v = car_speed(c) / 16;                  /* cm/s */
    long d = v * 45 / 10 / RS_SEC;
    return (int)(d < 18 ? 18 : d > 70 ? 70 : d);
}

static void note_text(char *b, const RsNote *n)
{
    b[0] = 0;
    if ((n->kind == NT_LINKS || n->kind == NT_RECHTS) && !n->grade) strcat(b, "KEHRE ");
    if (n->x & NX_LANG) strcat(b, "LANG ");
    if (n->x & NX_ENG) strcat(b, "ZIEHT ZU ");
    if (n->x & NX_OEFFNET) strcat(b, "OEFFNET ");
    if (n->x & NX_KUPPE) strcat(b, "UEB. KUPPE ");
    if (n->x & NX_SPRUNG) strcat(b, "SPRUNG ");
    if (n->x & NX_ACHTUNG) strcat(b, "ACHTUNG! ");
}

static void draw_notes(const Car *c, int showNotes)
{
    int reach = note_reach(c), i, shown = 0;
    const RsNote *n0, *n1;
    char b[40];
    if (!showNotes || noteIdx >= stg->nnote) return;
    n0 = &stg->note[noteIdx];
    if (n0->sec - c->sec > reach) return;
    if (noteShown != noteIdx) { noteShown = noteIdx; noteAnim = 12; sound_fx(&sndNote, 0x1800); }
    hud_panel(104, 6, 112, 52, 3);
    i = noteAnim > 0 ? noteAnim-- * 3 : 0;
    note_icon(110 - i, 10, n0, 0);
    if ((n0->kind == NT_LINKS || n0->kind == NT_RECHTS) && n0->grade) hud_number(146 - i, 19, n0->grade, 1, 255, 236, 140, 2);
    shown = 1;
    note_text(b, n0);
    if (n0->kind == NT_LINKS || n0->kind == NT_RECHTS) { if (b[0]) FntPrint(sNote, "%s\n", b); else FntPrint(sNote, "\n"); }
    else FntPrint(sNote, "%s\n", n0->kind == NT_KUPPE ? "KUPPE" : n0->kind == NT_SPRUNG ? "SPRUNG!" : n0->kind == NT_SENKE ? "SENKE" :
                  n0->kind == NT_WELLEN ? "WELLEN" : n0->kind == NT_FURT ? "FURT" : n0->kind == NT_EIS ? "EIS!" : "ZIEL");
    /* die naechste dahinter, klein: "IN" = direkt, sonst der Abstand */
    if (noteIdx + 1 < stg->nnote && (n0->dist == 0 || (n0->x & NX_KURZ))) {
        n1 = &stg->note[noteIdx + 1];
        if (n1->sec - c->sec <= reach + 25) {
            note_icon(176, 14, n1, 1);
            if ((n1->kind == NT_LINKS || n1->kind == NT_RECHTS) && n1->grade) hud_number(201, 19, n1->grade, 1, 200, 190, 120, 2);
        }
        FntPrint(sNote, (n0->x & NX_KURZ) ? "  IN" : "  DANN");
    } else if (n0->dist) FntPrint(sNote, "  %d", n0->dist * 10);
    (void)shown;
}

/* Hoehenprofil der Pruefung mit dem eigenen Punkt (unten links) */
static void draw_profile(const Car *c, int x, int y, int w, int h)
{
    int i, px = 0, py = 0, cx;
    const u_char *p = stg->profile;
    hud_panel(x - 3, y - 3, w + 6, h + 6, 3);
    for (i = 0; i <= 32; i++) {
        int k = i * 127 / 32, nx = x + i * w / 32, ny = y + h - p[k] * h / 63;
        if (i) hud_line(px, py, nx, ny, 170, 190, 210, 2);
        px = nx; py = ny;
    }
    for (i = 0; i < 2; i++) {
        int sx = x + (int)((long)stg->split[i] * w / nsec);
        hud_line(sx, y + h - 2, sx, y + h + 2, 240, 210, 80, 2);
    }
    cx = x + (int)((long)CLAMP(c->sec, 0, nsec - 1) * w / nsec);
    {
        int k = CLAMP(c->sec, 0, nsec - 1) * 127 / (nsec - 1), cy = y + h - p[k] * h / 63;
        gfx_rect(cx - 2, cy - 2, 5, 5, 255, 80, 40, 1);
    }
}

/* Tacho: Drehzahl als Rundinstrument, km/h und Gang darunter */
static void draw_speedo(const Car *c, int manual)
{
    int kmh = KMH(ABS(car_speed(c)));
    hud_gauge(276, 196, 34, c->rpm, 8000, 7000, 2);
    hud_number(255, 208, kmh, 3, 255, 255, 255, 1);
    if (c->gear > 0) hud_number(270, 180, c->gear, 1, 255, 200, 80, 1);
    else FntPrint(sSmall, "   R");
    FntPrint(sSmall, manual ? "\n\n\n\n  KM/H  HAND" : "\n\n\n\n  KM/H");
}

/* ================================================================== Geraeusche */

static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackResult = XATRACK_ZIEL;

#define VOICE_ENGINE (SOUND_FX_VOICES)
#define VOICE_GRAVEL (SOUND_FX_VOICES + 1)
#define VOICE_SKID   (SOUND_FX_VOICES + 2)

static int loopsOn;

static void loops_start(void)
{
    sound_play(&sndEngine, VOICE_ENGINE, 0x1000);
    sound_play(&sndGravel, VOICE_GRAVEL, 0);
    sound_play(&sndSkid, VOICE_SKID, 0);
    loopsOn = 1;
}

static void loops_stop(void)
{
    if (!loopsOn) return;
    sound_stop(VOICE_ENGINE);
    sound_stop(VOICE_GRAVEL);
    sound_stop(VOICE_SKID);
    loopsOn = 0;
}

/* Motor nach Drehzahl und Gas, Schotter- und Schneeknirschen nach Tempo, Quietschen nach Schlupf */
static void loops_update(const Car *c, int fakeRpm)
{
    int rpm = fakeRpm ? fakeRpm : c->rpm, i, loose = 0, slip = 0, n = 0;
    long v = ABS(car_speed(c));
    int vol;
    if (!loopsOn) return;
    sound_set_speed(VOICE_ENGINE, &sndEngine, 1500 + rpm * 9 / 16);
    vol = 0x1400 + (c->throttle >> 1);
    sound_set_volume(VOICE_ENGINE, vol, vol);
    for (i = 0; i < NW; i++) {
        if (c->load[i] <= 0) continue;
        n++;
        if (tileDust[c->tile[i]]) loose++;
        if (c->slip[i] > slip) slip = c->slip[i];
    }
    vol = loose && n ? (int)CLAMP(v / 3, 0, 0x2400) * loose / n : 0;
    sound_set_volume(VOICE_GRAVEL, vol, vol);
    sound_set_speed(VOICE_GRAVEL, &sndGravel, 2800 + (int)CLAMP(v / 24, 0, 2400));
    vol = (!loose && slip > 2200 && v > 500) ? CLAMP((slip - 2200) * 3, 0, 0x2800) : 0;
    sound_set_volume(VOICE_SKID, vol, vol);
}

/* ================================================================== Spielstand */

typedef struct {
    u_char version, gears, help, notes;
    u_char cam, pad[3];
    long   best[RS_COUNT][2];               /* Bestzeit je Pruefung und Auto (Bilder, 0 = keine) */
    long   rally[2];                        /* beste Gesamtzeit der Rallye je Auto               */
} SaveData;
static SaveData save;
static const CardSave saveFile = { "BESLES-99999HOEHENR", "HOEHENRAUSCH", (u_long *)ASSET_ICON };

static void save_store(void)
{
    save.version = 1;
    save.help = (u_char)driveHelp;
    save.cam = (u_char)camMode;
    card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
}

/* ================================================================== Konkurrenten */

#define NRIVAL 7
static const char *const rivalName[NRIVAL] = { "A. HUBMAYR", "G. VOSS", "P. RINNE", "J.-L. MAROT", "U. ASKE", "K. WEIDINGER", "R. FALDI" };
/* Tempo je Pruefung (1000 = Referenzzeit der Pruefung): jeder hat seinen Lieblingsbelag */
static const short rivalPace[NRIVAL][RS_COUNT] = {
    { 986, 1002, 994 }, { 1004, 990, 1008 }, { 1010, 1018, 988 }, { 1016, 1006, 1030 },
    { 1034, 1040, 1012 }, { 1046, 1030, 1058 }, { 1072, 1060, 1090 },
};

static long rival_time(int r, int s)
{
    return stages[s].refTime * rivalPace[r][s] / 1000;
}

/* ================================================================== Spielzustand */

enum { S_TITLE, S_CARSEL, S_STAGESEL, S_INTRO, S_COUNT, S_DRIVE, S_FINISH, S_RESULT, S_STAND, S_RECORDS, S_OPTIONS, S_PAUSE, S_END };
static int  state, stateTime, menuSel, frameNo, optSel;
static int  carSel, rallyMode, rallyStage, stageSel;
static long stageTime, penalty, splitTime[2], rallyTime[RS_COUNT];
static int  splitMsg, lastSplit, resetTimer, wrongWay, cheerSec, lastWater, lastAir, newRecord;
static int  pauseSel, resultRank;

static void to_title(void);

static void stage_load(int n)
{
    stage_prepare(n);
    objects_prepare();
    terrain_build();
    pano_init(&sky, (u_long *)(n == 0 ? ASSET_HIMMEL1 : n == 1 ? ASSET_HIMMEL2 : ASSET_HIMMEL3), 2, 66);
    r3d_set_fog(stg->fogNear, stg->fogFar, stg->haze[0], stg->haze[1], stg->haze[2]);
    r3d_set_lod(stg->fogNear - 2000);
    fx_clear();
    noteIdx = 0;
    noteShown = -1;
}

static void car_place(int s)
{
    car_reset(&car, s, &carSpecs[carSel]);
    camera_reset(&car);
    camera_update(&car, 1);
}

/* auf die Fahrbahn zuruecksetzen: ein paar Abschnitte zurueck, mittig, ohne Tempo */
static void car_rescue(void)
{
    int s = CLAMP(car.sec - 3, stg->startSec, nsec - 4);
    car_reset(&car, s, &carSpecs[carSel]);
    penalty += 600;
    message("ZURUECKGESETZT  +10 S", 120);
    camera_reset(&car);
    camera_update(&car, 1);
    resetTimer = 0;
}

static void stage_begin(void)
{
    stage_load(rallyMode ? rallyStage : stageSel);
    car_place(stg->startSec);
    stageTime = penalty = 0;
    splitTime[0] = splitTime[1] = 0;
    lastSplit = 0;
    splitMsg = 0;
    wrongWay = 0;
    cheerSec = -1;
    lastWater = lastAir = 0;
    msgTime = 0;
    state = S_INTRO;
    stateTime = 0;
    music_stop();
}

/* ---- Fahren ---- */

static int stuck_check(void)
{
    Ground g;
    int si = car.sec;
    ground(car.px >> 8, car.pz >> 8, &si, &g);
    /* weit neben der Strasse, tief unten oder auf dem Dach: nach 2 s von selbst zuruecksetzen */
    if (ABS(g.t) > sec[car.sec].hw * 10 + 1400 || (car.py >> 8) > sec[car.sec].y + 900 || ABS(car.roll) > 7000)
        return ++resetTimer > 120;
    if (ABS(car_speed(&car)) < 200 && ABS(g.t) > sec[car.sec].hw * 10 + 300) return ++resetTimer > 300;
    resetTimer = 0;
    return 0;
}

static void drive_step(int control)
{
    int steer = 0, gas = 0, brk = 0, hand = 0, up = 0, down = 0, knocked;
    long v;
    if (control) {
        if (pad_held(0, PADLleft)) steer = -1;
        if (pad_held(0, PADLright)) steer = 1;
        if (pad_held(0, PADRdown)) gas = 4096;
        if (pad_held(0, PADRleft)) brk = 4096;
        if (pad_held(0, PADRright)) hand = 4096;
        up = pad_pressed(0, PADR1);
        down = pad_pressed(0, PADL1);
    } else {
        brk = car_speed(&car) > 100 ? 4096 : 0;                 /* nach dem Ziel: anhalten */
        hand = brk ? 0 : 4096;
    }
    {
        int g0 = car.gear;
        knocked = car_frame(&car, steer, gas, brk, hand, !save.gears, up, down);
        if (car.gear != g0 && car.gear > 0 && g0 > 0) sound_fx(&sndShift, 0x1400);
    }
    v = ABS(car_speed(&car));
    if (knocked >= 0) sound_fx(&sndPost, 0x2400);
    if (car.hit > 2600) {
        int vol = CLAMP(car.hit, 0x1800, 0x3fff);
        if (car.hitKind == HIT_RAIL) sound_fx(&sndRail, vol);
        else if (car.hitKind == HIT_SOLID || car.hitKind == HIT_GROUND) { sound_fx(&sndCrash, vol); shake = CLAMP(car.hit / 800, 2, 10); }
        else if (car.hitKind == HIT_BOTTOM) sound_fx(&sndLand, vol);
    }
    if (car.scrape && v > 900 && (frameNo & 15) == 0) sound_fx(&sndRail, 0x1400);
    if (car.contacts && lastAir > 20) {
        sound_fx(&sndLand, CLAMP(0x1800 + lastAir * 120, 0x1800, 0x3fff));
        if (lastAir > 30) shake = lastAir / 8;
    }
    lastAir = car.contacts ? 0 : lastAir + 1;
    if (car.water && !lastWater && v > 800) sound_fx(&sndSplash, 0x3000);
    lastWater = car.water;
    /* Zuschauer jubeln, wenn man vorbeifliegt */
    {
        int o;
        for (o = objFirst[CLAMP(car.sec, 0, nsec)]; o < objFirst[CLAMP(car.sec + 3, 0, nsec)]; o++)
            if (stg->obj[o].kind == OB_ZUSCHAUER && cheerSec != stg->obj[o].sec && v > 1200) {
                cheerSec = stg->obj[o].sec + 4;
                sound_fx(&sndCheer, 0x2800);
                break;
            }
    }
    fx_wheels(&car, frameNo);
    fx_update();
    notes_update(&car);
}

static void splits_check(void)
{
    int i;
    for (i = lastSplit; i < 2; i++)
        if (car.sec >= stg->split[i]) {
            splitTime[i] = stageTime + penalty;
            splitMsg = 240;
            lastSplit = i + 1;
        }
}

/* ---- Ergebnis ---- */

typedef struct { long t; signed char who; } Entry;   /* who: -1 = Vera Kessler, sonst Konkurrent */

static int sort_entries(Entry *e, int n)
{
    int i, j, rank = 0;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && e[j].t < e[j - 1].t; j--) { Entry x = e[j]; e[j] = e[j - 1]; e[j - 1] = x; }
    for (i = 0; i < n; i++) if (e[i].who < 0) rank = i;
    return rank;
}

static void result_list(Entry *e, int stage, int total)
{
    int r, s;
    e[0].who = -1;
    e[0].t = 0;
    for (r = 0; r < NRIVAL; r++) { e[r + 1].who = (signed char)r; e[r + 1].t = 0; }
    for (s = total ? 0 : stage; s <= stage; s++) {
        e[0].t += total ? rallyTime[s] : stageTime + penalty;
        for (r = 0; r < NRIVAL; r++) e[r + 1].t += rival_time(r, s);
    }
}

/* Wertung: Platz, Name, Zeit, Abstand; die eigene Zeile hinterlegt, darunter footer */
static void draw_table(const char *title, int stage, int total, const char *footer)
{
    Entry e[NRIVAL + 1];
    int i, m = gfx_text_debug();
    char b[16], d[16], row[40], *p;
    result_list(e, stage, total);
    resultRank = sort_entries(e, NRIVAL + 1);
    hud_panel(24, 30, 272, 134, 3);
    FntPrint(m, "\n\n\n");
    print_centered(m, title, 34);
    FntPrint(m, "\n\n");
    for (i = 0; i <= NRIVAL; i++) {
        time_text(b, e[i].t, 0);
        if (i) time_text(d, e[i].t - e[0].t, 1); else { d[0] = '-'; d[1] = 0; }
        row[0] = ' '; row[1] = (char)('1' + i); row[2] = '.'; row[3] = ' ';
        p = pad_text(row + 4, e[i].who < 0 ? "V. KESSLER" : rivalName[(int)e[i].who], 12, 0);
        *p++ = ' ';
        p = pad_text(p, b, 7, 1);
        *p++ = ' '; *p++ = ' ';
        pad_text(p, d, 7, 1);
        FntPrint(m, "%s\n", row);
    }
    if (footer) { FntPrint(m, "\n\n"); print_centered(m, footer, 34); }
    gfx_rect_alpha(28, 63 + resultRank * 8, 264, 9, 120, 90, 20, 2);
}

/* ================================================================== Menues */

static void draw_logo(int y)
{
    gfx_sprite(&texLogo, (GFX_SCREEN_W - texLogo.w) / 2, y, 1);
}

static int menu_input(int n)
{
    if (pad_pressed(0, PADLup)) { menuSel = (menuSel + n - 1) % n; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADLdown)) { menuSel = (menuSel + 1) % n; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) { sound_fx(&sndSelect, 0x2400); return 1; }
    return 0;
}

static void draw_menu(const char *const *items, int n, int y)
{
    int i, m = gfx_text_debug();
    char b[40];
    for (i = 0; i < y; i++) FntPrint(m, "\n");
    for (i = 0; i < n; i++) {
        sprintf(b, i == menuSel ? "> %s <" : "%s", items[i]);
        print_centered(m, b, 36);
        FntPrint(m, "\n");
    }
}

/* Kamera kreist um den Wagen (Titel, Auswahl) */
static void orbit_camera(int dist, int height, int speed)
{
    int a = frameNo * speed;
    camEye.vx = (car.px >> 8) + ((isin(a) * (long)dist) >> 12);
    camEye.vz = (car.pz >> 8) + ((icos(a) * (long)dist) >> 12);
    camEye.vy = (car.py >> 8) - height;
    camAt.vx = car.px >> 8;
    camAt.vy = (car.py >> 8) - 40;
    camAt.vz = car.pz >> 8;
    camSec = sec_find(car.sec, camEye.vx, camEye.vz);
}

static void to_title(void)
{
    loops_stop();
    rallyMode = 0;
    if (stageNo != 0 || !nchunks) stage_load(0);
    car_place(stg->startSec + 2);
    state = S_TITLE;
    stateTime = 0;
    menuSel = 0;
    music_play(&trackTitle, 1);
}

static void title_frame(void)
{
    static const char *const items[] = { "RALLYE WOLFSGRAT", "EINZELNE PRUEFUNG", "BESTZEITEN", "OPTIONEN" };
    int m = gfx_text_debug();
    orbit_camera(720, 220, 6);
    draw_world(&car, carSel);
    draw_logo(18);
    if (stateTime < 30) return;
    hud_panel(76, 114, 168, 66, 3);
    draw_menu(items, 4, 13);                    /* unter dem Logo: Zeilen 13, 15, 17, 19 */
    FntPrint(m, "\n");
    print_centered(m, "VERA KESSLER UND TOBIAS BRANDL", 36);
    if (menu_input(4)) {
        switch (menuSel) {
        case 0: rallyMode = 1; rallyStage = 0; state = S_CARSEL; break;
        case 1: rallyMode = 0; state = S_CARSEL; break;
        case 2: state = S_RECORDS; break;
        case 3: state = S_OPTIONS; optSel = 0; break;
        }
        stateTime = 0;
        menuSel = 0;
    }
}

static void carsel_frame(void)
{
    int m = gfx_text_debug(), i;
    const CarSpec *cs = &carSpecs[carSel];
    static const char *const statName[3] = { "LEISTUNG", "GRIP", "WENDIG" };
    orbit_camera(600, 160, 10);
    draw_world(&car, carSel);
    hud_panel(40, 24, 240, 52, 3);
    FntPrint(m, "\n");
    print_centered(m, "WAGEN WAEHLEN", 36);
    FntPrint(m, "\n");
    {
        char b[40];
        sprintf(b, "<  %s  >", cs->name);
        print_centered(m, b, 36);
        print_centered(m, cs->drive, 36);
    }
    hud_panel(60, 178, 200, 48, 3);
    for (i = 0; i < 3; i++) hud_bar(150, 184 + i * 16, 100, 7, cs->stat[i], 10, 240, 190, 60, 2);   /* neben den Textzeilen */
    FntPrint(m, "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n");
    for (i = 0; i < 3; i++) FntPrint(m, "       %s\n\n", statName[i]);
    if (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright)) {
        carSel ^= 1;
        car_place(stg->startSec + 2);
        sound_fx(&sndMove, 0x1800);
    }
    if (pad_pressed(0, PADRright) || pad_pressed(0, PADRup)) { to_title(); return; }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) {
        sound_fx(&sndSelect, 0x2400);
        if (rallyMode) stage_begin();
        else { state = S_STAGESEL; stateTime = 0; }
    }
}

static void stagesel_frame(void)
{
    int m = gfx_text_debug(), i, x = 60, y = 150, w = 200, h = 40;
    const Stage *s = &stages[stageSel];
    char b[40], t[16];
    orbit_camera(600, 160, 10);
    draw_world(&car, carSel);
    hud_panel(36, 40, 248, 164, 3);
    FntPrint(m, "\n\n\n");
    print_centered(m, "PRUEFUNG WAEHLEN", 36);
    FntPrint(m, "\n");
    sprintf(b, "<  %s  >", s->name);
    print_centered(m, b, 36);
    print_centered(m, s->info, 36);
    FntPrint(m, "\n");
    print_centered(m, s->place, 36);
    sprintf(b, "%d.%02d KM   %d - %d M", (s->finishSec - s->startSec) * 4 / 1000, (s->finishSec - s->startSec) * 4 % 1000 / 10, s->minH, s->maxH);
    print_centered(m, b, 36);
    if (save.best[stageSel][carSel]) { time_text(t, save.best[stageSel][carSel], 0); sprintf(b, "BESTZEIT %s", t); }
    else sprintf(b, "NOCH KEINE BESTZEIT");
    print_centered(m, b, 36);
    for (i = 0; i < 32; i++) {
        int k0 = i * 127 / 32, k1 = (i + 1) * 127 / 32;
        hud_line(x + i * w / 32, y + h - s->profile[k0] * h / 63, x + (i + 1) * w / 32, y + h - s->profile[k1] * h / 63, 170, 200, 230, 2);
    }
    if (pad_pressed(0, PADLleft)) { stageSel = (stageSel + RS_COUNT - 1) % RS_COUNT; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADLright)) { stageSel = (stageSel + 1) % RS_COUNT; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADRright) || pad_pressed(0, PADRup)) { state = S_CARSEL; return; }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) { sound_fx(&sndSelect, 0x2400); stage_begin(); }
}

static void records_frame(void)
{
    int m = gfx_text_debug(), s, k;
    char b[2][16], row[40], *p;
    orbit_camera(720, 220, 4);
    draw_world(&car, carSel);
    hud_panel(28, 40, 264, 160, 3);
    FntPrint(m, "\n\n\n");
    print_centered(m, "BESTZEITEN", 36);
    FntPrint(m, "\n                   FALKE    BISON\n\n");
    for (s = 0; s <= RS_COUNT; s++) {
        long *t = s < RS_COUNT ? save.best[s] : save.rally;
        row[0] = ' ';
        if (s < RS_COUNT) { row[1] = 'W'; row[2] = 'P'; row[3] = (char)('1' + s); row[4] = ' '; p = pad_text(row + 5, stages[s].name, 12, 0); }
        else p = pad_text(row + 1, "RALLYE GESAMT", 16, 0);
        for (k = 0; k < 2; k++) {
            if (t[k]) time_text(b[k], t[k], 0); else { b[k][0] = '-'; b[k][1] = 0; }
            *p++ = ' ';
            p = pad_text(p, b[k], 7, 1);
            if (!k) *p++ = ' ';
        }
        FntPrint(m, "%s\n\n", row);
    }
    if (stateTime > 10 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright) || pad_pressed(0, PADstart))) { sound_fx(&sndSelect, 0x2000); to_title(); }
}

static void options_frame(void)
{
    static const char *const camName[CAM_COUNT] = { "NAH", "WEIT", "HAUBE" };
    int m = gfx_text_debug(), i;
    char b[5][40];
    orbit_camera(720, 220, 4);
    draw_world(&car, carSel);
    hud_panel(40, 56, 240, 120, 3);
    sprintf(b[0], "SCHALTUNG   %s", save.gears ? "HAND" : "AUTOMATIK");
    sprintf(b[1], "FAHRHILFEN  %s", driveHelp ? "AN" : "AUS");
    sprintf(b[2], "ANSAGEN     %s", save.notes ? "AN" : "AUS");
    sprintf(b[3], "KAMERA      %s", camName[camMode]);
    sprintf(b[4], "ZURUECK");
    FntPrint(m, "\n\n\n\n\n");
    print_centered(m, "OPTIONEN", 36);
    FntPrint(m, "\n");
    for (i = 0; i < 5; i++) {
        char c[44];
        sprintf(c, i == optSel ? "> %s <" : "%s", b[i]);
        print_centered(m, c, 36);
        FntPrint(m, "\n");
    }
    print_centered(m, "FAHRHILFEN: KEIN DURCHDREHEN,", 36);
    print_centered(m, "KEIN BLOCKIEREN", 36);
    if (pad_pressed(0, PADLup)) { optSel = (optSel + 4) % 5; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADLdown)) { optSel = (optSel + 1) % 5; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADLleft) || pad_pressed(0, PADLright) || pad_pressed(0, PADRdown)) {
        sound_fx(&sndSelect, 0x2000);
        switch (optSel) {
        case 0: save.gears ^= 1; break;
        case 1: driveHelp ^= 1; break;
        case 2: save.notes ^= 1; break;
        case 3: camMode = (camMode + (pad_pressed(0, PADLleft) ? CAM_COUNT - 1 : 1)) % CAM_COUNT; break;
        case 4: save_store(); to_title(); return;
        }
    }
    if (pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) { save_store(); to_title(); }
}

/* ================================================================== Fahrt: Anzeige */

static void draw_hud(void)
{
    char b[40], t[16];
    long shownTime = stageTime + penalty;
    hud_panel(4, 4, 92, 38, 3);
    draw_time(10, 8, shownTime, 255, 255, 255);
    FntPrint(sTop, "WP%d %s\n", stageNo + 1, stg->name);
    if (penalty) { time_text(t, penalty, 0); FntPrint(sTop, "STRAFE %s", t + 2); }
    draw_notes(&car, save.notes);
    draw_profile(&car, 12, 206, 96, 22);
    draw_speedo(&car, save.gears);
    if (splitMsg > 0) {
        long best = save.best[stageNo][carSel];
        int i = lastSplit - 1;
        time_text(t, splitTime[i], 0);
        sprintf(b, "ZWISCHENZEIT %d   %s", i + 1, t);
        print_centered(sMsg, b, 32);
        /* Vergleich mit dem Schnellsten der Konkurrenz, anteilig auf die Strecke umgelegt */
        {
            long lead = rival_time(0, stageNo), r;
            int k;
            for (k = 1; k < NRIVAL; k++) if (rival_time(k, stageNo) < lead) lead = rival_time(k, stageNo);
            r = lead * (stg->split[i] - stg->startSec) / (stg->finishSec - stg->startSec);
            time_text(t, splitTime[i] - r, 1);
            sprintf(b, "ZUR SPITZE %s", t);
            print_centered(sMsg, b, 32);
        }
        (void)best;
        splitMsg--;
    } else if (msgTime > 0) { print_centered(sMsg, msgText, 32); msgTime--; }
    else if (wrongWay > 90) print_centered(sMsg, "FALSCHE RICHTUNG!", 32);
}

/* Schneefall (WP 3): Flocken vor der Kamera, sie wandern beim Drehen mit */
#define NFLAKE 40
static short flakeX[NFLAKE], flakeY[NFLAKE];
static long  flakeYaw;

static void draw_snowfall(void)
{
    int i, turn = (int)((short)(camYaw - flakeYaw)) / 40;
    flakeYaw = camYaw;
    for (i = 0; i < NFLAKE; i++) {
        flakeX[i] = (short)(flakeX[i] - turn + ((i * 7 + frameNo) % 5 == 0 ? 1 : 0));
        flakeY[i] = (short)(flakeY[i] + 1 + (i & 1));
        if (flakeY[i] > GFX_SCREEN_H) { flakeY[i] = 0; flakeX[i] = (short)rnd(GFX_SCREEN_W); }
        if (flakeX[i] < 0) flakeX[i] += GFX_SCREEN_W;
        if (flakeX[i] >= GFX_SCREEN_W) flakeX[i] -= GFX_SCREEN_W;
        gfx_rect(flakeX[i], flakeY[i], (i & 3) ? 2 : 3, (i & 3) ? 2 : 3, 236, 240, 250, 4);
    }
}

static int crowd_dodge(const RsObj *ob, int o)
{
    long dx = ob->x - (car.px >> 8), dz = ob->z - (car.pz >> 8);
    if (ABS(dx) + ABS(dz) > 3000 || state != S_DRIVE) return 0;
    return -(int)((ABS(isin((frameNo + o * 97) * 90)) * 30L) >> 12);
}

/* ================================================================== Ablauf */

static void intro_frame(int steps)
{
    int m = gfx_text_debug(), t = stateTime;
    char b[40], tm[16];
    /* Kamera schwebt von hoch oben hinter den Wagen */
    {
        long k = CLAMP(t * 4096L / 200, 0, 4096), far = 2600 - (2600 * k >> 12) + 560, up = 900 - (900 * k >> 12) + 170;
        int ya = (int)(car.yaw >> 4) + (int)(((4096 - k) * 900) >> 12), sy = isin(ya), cy = icos(ya);
        camEye.vx = (car.px >> 8) - ((sy * far) >> 12);
        camEye.vz = (car.pz >> 8) - ((cy * far) >> 12);
        camEye.vy = (car.py >> 8) - up;
        camAt.vx = (car.px >> 8) + ((isin((int)(car.yaw >> 4)) * 500L) >> 12);
        camAt.vz = (car.pz >> 8) + ((icos((int)(car.yaw >> 4)) * 500L) >> 12);
        camAt.vy = (car.py >> 8) - 40;
        camSec = sec_find(car.sec, camEye.vx, camEye.vz);
    }
    draw_world(&car, carSel);
    hud_panel(40, 150, 240, 64, 3);
    FntPrint(m, "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n");
    sprintf(b, "%s - %s", stg->info, stg->name);
    print_centered(m, b, 36);
    print_centered(m, stg->place, 36);
    sprintf(b, "%d.%02d KM    %d - %d M", (stg->finishSec - stg->startSec) * 4 / 1000, (stg->finishSec - stg->startSec) * 4 % 1000 / 10, stg->minH, stg->maxH);
    print_centered(m, b, 36);
    if (save.best[stageNo][carSel]) { time_text(tm, save.best[stageNo][carSel], 0); sprintf(b, "BESTZEIT %s", tm); print_centered(m, b, 36); }
    stateTime += steps;
    if (stateTime > 240 || (stateTime > 30 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)))) {
        state = S_COUNT;
        stateTime = 0;
        camera_reset(&car);
        camera_update(&car, 1);
        loops_start();
    }
}

static void count_frame(int steps)
{
    int i, n;
    for (i = 0; i < steps; i++) {
        int before = stateTime / 60;
        stateTime++;
        car_frame(&car, 0, 0, 0, 4096, 1, 0, 0);              /* steht mit angezogener Handbremse */
        camera_update(&car, 0);
        if (stateTime / 60 != before && stateTime < 240) sound_fx(stateTime >= 180 ? &sndGo : &sndBeep, 0x2c00);
    }
    loops_update(&car, pad_held(0, PADRdown) ? 5200 : 1100);
    draw_world(&car, carSel);
    draw_hud();
    n = 3 - stateTime / 60;
    if (n > 0) { hud_panel(142, 94, 36, 30, 3); hud_number(155, 102, n, 1, 255, 220, 80, 1); }
    if (stateTime >= 180) {
        state = S_DRIVE;
        stateTime = 0;
        message("LOS!", 60);
    }
}

static void finish_record(void)
{
    long t = stageTime + penalty;
    newRecord = 0;
    if (!save.best[stageNo][carSel] || t < save.best[stageNo][carSel]) { save.best[stageNo][carSel] = t; newRecord = 1; }
    if (rallyMode) rallyTime[rallyStage] = t;
    save_store();
}

static void drive_frame(int steps)
{
    int i;
    for (i = 0; i < steps && state == S_DRIVE; i++) {
        frameNo++;
        stateTime++;
        drive_step(1);
        camera_update(&car, 0);
        stageTime++;
        splits_check();
        /* Fahrtrichtung: rueckwaerts gegen die Strecke zaehlt */
        if (r3d_angle_diff((int)(car.yaw >> 4), sec[car.sec].yaw) > 1400 || r3d_angle_diff((int)(car.yaw >> 4), sec[car.sec].yaw) < -1400) wrongWay++;
        else wrongWay = 0;
        if (pad_pressed(0, PADselect) || stuck_check()) car_rescue();
        if (pad_pressed(0, PADRup)) { camMode = (camMode + 1) % CAM_COUNT; camera_update(&car, 1); }
        if (car.sec >= stg->finishSec) {
            state = S_FINISH;
            stateTime = 0;
            finish_record();
            sound_fx(&sndFinish, 0x3000);
            {
                char b[32], t[16];
                time_text(t, stageTime + penalty, 0);
                sprintf(b, "ZIEL!  %s", t);
                message(b, 400);
            }
        }
    }
    loops_update(&car, 0);
    draw_world(&car, carSel);
    if (stg->weather) draw_snowfall();
    draw_hud();
    if (state == S_DRIVE && pad_pressed(0, PADstart)) { state = S_PAUSE; pauseSel = 0; loops_stop(); sound_fx(&sndMove, 0x2000); }
}

static void finish_frame(int steps)
{
    int i;
    for (i = 0; i < steps; i++) {
        frameNo++;
        stateTime++;
        drive_step(0);
        camera_update(&car, 0);
    }
    loops_update(&car, 0);
    draw_world(&car, carSel);
    if (stg->weather) draw_snowfall();
    draw_hud();
    if (stateTime > 200 || (stateTime > 60 && pad_pressed(0, PADRdown))) {
        loops_stop();
        state = S_RESULT;
        stateTime = 0;
        music_play(&trackResult, 1);
    }
}

static void result_frame(void)
{
    char b[40];
    orbit_camera(640, 190, 5);
    draw_world(&car, carSel);
    sprintf(b, "ERGEBNIS WP%d %s", stageNo + 1, stg->name);
    draw_table(b, stageNo, 0, newRecord && (frameNo & 32) ? "NEUE BESTZEIT!" : 0);
    frameNo++;
    if (stateTime++ > 30 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
        sound_fx(&sndSelect, 0x2400);
        stateTime = 0;
        if (rallyMode) state = S_STAND;
        else to_title();
    }
}

static void stand_frame(void)
{
    char b[40];
    orbit_camera(640, 190, 5);
    draw_world(&car, carSel);
    sprintf(b, "RALLYE NACH WP%d", rallyStage + 1);
    draw_table(b, rallyStage, 1, rallyStage + 1 < RS_COUNT ? "GESAMTWERTUNG" : "ENDSTAND");
    frameNo++;
    if (stateTime++ > 30 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) {
        sound_fx(&sndSelect, 0x2400);
        if (rallyStage + 1 < RS_COUNT) { rallyStage++; stage_begin(); }
        else {
            long total = rallyTime[0] + rallyTime[1] + rallyTime[2];
            if (!save.rally[carSel] || total < save.rally[carSel]) { save.rally[carSel] = total; save_store(); }
            state = S_END;
            stateTime = 0;
        }
    }
}

static void end_frame(void)
{
    static const char *const place[3] = { "SIEG! VERA KESSLER GEWINNT", "ZWEITER PLATZ", "DRITTER PLATZ" };
    int m = gfx_text_debug();
    char b[40], t[16];
    orbit_camera(700, 260, 3);
    draw_world(&car, carSel);
    draw_logo(24);
    hud_panel(40, 120, 240, 76, 3);
    FntPrint(m, "\n\n\n\n\n\n\n\n\n\n\n\n");
    print_centered(m, "RALLYE WOLFSGRAT 1985", 36);
    FntPrint(m, "\n");
    print_centered(m, resultRank < 3 ? place[resultRank] : "ANKUNFT IM ZIEL", 36);
    sprintf(b, "PLATZ %d VON %d", resultRank + 1, NRIVAL + 1);
    print_centered(m, b, 36);
    time_text(t, rallyTime[0] + rallyTime[1] + rallyTime[2], 0);
    sprintf(b, "GESAMTZEIT %s", t);
    print_centered(m, b, 36);
    frameNo++;
    if (stateTime++ > 60 && (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))) { sound_fx(&sndSelect, 0x2400); to_title(); }
}

static void pause_frame(void)
{
    static const char *const items[3] = { "WEITER", "NEU STARTEN", "AUFGEBEN" };
    int m = gfx_text_debug(), i;
    draw_world(&car, carSel);
    draw_hud();
    hud_panel(90, 80, 140, 76, 3);
    FntPrint(m, "\n\n\n\n\n\n\n\n");
    print_centered(m, "PAUSE", 36);
    FntPrint(m, "\n");
    for (i = 0; i < 3; i++) {
        char b[32];
        sprintf(b, i == pauseSel ? "> %s <" : "%s", items[i]);
        print_centered(m, b, 36);
    }
    if (pad_pressed(0, PADLup)) { pauseSel = (pauseSel + 2) % 3; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADLdown)) { pauseSel = (pauseSel + 1) % 3; sound_fx(&sndMove, 0x1800); }
    if (pad_pressed(0, PADstart) || pad_pressed(0, PADRdown)) {
        sound_fx(&sndSelect, 0x2000);
        if (pauseSel == 0) { state = S_DRIVE; loops_start(); }
        else if (pauseSel == 1) stage_begin();
        else to_title();
    }
}

/* ================================================================== Start */

static void load_assets(void)
{
    static const u_long *const objData[OB_COUNT] = {
        (u_long *)ASSET_FICHTE, (u_long *)ASSET_SCHNEEFICHTE, (u_long *)ASSET_BIRKE, (u_long *)ASSET_BUCHE,
        (u_long *)ASSET_FELS, (u_long *)ASSET_LEITPFOSTEN, (u_long *)ASSET_SCHNEESTANGE, (u_long *)ASSET_HEU,
        (u_long *)ASSET_SCHEUNE, (u_long *)ASSET_HUETTE, (u_long *)ASSET_KAPELLE, (u_long *)ASSET_MAST,
        (u_long *)ASSET_ZUSCHAUER, (u_long *)ASSET_STARTBOGEN, (u_long *)ASSET_ZIELBOGEN, (u_long *)ASSET_SPLITTAFEL,
        (u_long *)ASSET_STOPPTAFEL, (u_long *)ASSET_ZAUN,
    };
    int i;
    gfx_load_tim((u_long *)ASSET_ATLAS, &texAtlas);
    gfx_load_tim((u_long *)ASSET_HUD, &texHud);
    gfx_load_tim((u_long *)ASSET_FX, &texFx);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    atlas_average((u_long *)ASSET_ATLAS);
    for (i = 0; i < OB_COUNT; i++) mesh_load(&meshObj[i], (u_long *)objData[i]);
    mesh_load(&meshFar[OB_FICHTE], (u_long *)ASSET_FICHTE_FERN);
    mesh_load(&meshFar[OB_SCHNEEFICHTE], (u_long *)ASSET_SCHNEEFICHTE_FERN);
    mesh_load(&meshFar[OB_BIRKE], (u_long *)ASSET_BIRKE_FERN);
    mesh_load(&meshFar[OB_BUCHE], (u_long *)ASSET_BUCHE_FERN);
    haveFar[OB_FICHTE] = haveFar[OB_SCHNEEFICHTE] = haveFar[OB_BIRKE] = haveFar[OB_BUCHE] = 1;
    mesh_load(&meshCar[0], (u_long *)ASSET_FALKE);
    mesh_load(&meshCar[1], (u_long *)ASSET_BISON);
    mesh_load(&meshWheel, (u_long *)ASSET_RAD);
    for (i = 0; i < 2; i++) mesh_set_sort(&meshCar[i], R3D_SORT_AVG, -CAR_BIAS);   /* vor seinen Schatten */
    mesh_set_sort(&meshWheel, R3D_SORT_AVG, -CAR_BIAS);
    sound_load_vag((u_char *)ASSET_MOTOR, &sndEngine);
    sound_load_vag((u_char *)ASSET_KIES, &sndGravel);
    sound_load_vag((u_char *)ASSET_RUTSCHEN, &sndSkid);
    sound_load_vag((u_char *)ASSET_PIEP, &sndBeep);
    sound_load_vag((u_char *)ASSET_LOS, &sndGo);
    sound_load_vag((u_char *)ASSET_SCHALTEN, &sndShift);
    sound_load_vag((u_char *)ASSET_LANDUNG, &sndLand);
    sound_load_vag((u_char *)ASSET_KRACH, &sndCrash);
    sound_load_vag((u_char *)ASSET_PLANKE, &sndRail);
    sound_load_vag((u_char *)ASSET_PLATSCH, &sndSplash);
    sound_load_vag((u_char *)ASSET_PFOSTEN, &sndPost);
    sound_load_vag((u_char *)ASSET_JUBEL, &sndCheer);
    sound_load_vag((u_char *)ASSET_ANSAGE, &sndNote);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_ZIELHUPE, &sndFinish);
}

int main(void)
{
    int steps, i;
    gfx_init(0);
    pad_init();
    card_init();
    r3d_init();
    sound_init();
    music_init();
    load_assets();
    r3d_set_clip(1);
    r3d_set_near(PROJ_NEAR);
    r3d_set_draw_distance(26000);
    pano_init(&sky, (u_long *)ASSET_HIMMEL1, 2, 66);
    r3d_set_projection(pano_projection(&sky));
    sNote = gfx_text_open(110, 46, 112, 16);
    sTop = gfx_text_open(8, 28, 128, 16);
    sMsg = gfx_text_open(32, 86, 256, 24);
    sSmall = gfx_text_open(244, 180, 76, 48);
    sMenu = gfx_text_debug();
    for (i = 0; i < NFLAKE; i++) { flakeX[i] = (short)rnd(GFX_SCREEN_W); flakeY[i] = (short)rnd(GFX_SCREEN_H); }

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != 1) {
        u_char *p = (u_char *)&save;
        for (i = 0; i < (int)sizeof save; i++) p[i] = 0;
        save.notes = 1;
        save.help = 1;
    }
    driveHelp = save.help;
    camMode = save.cam % CAM_COUNT;
    to_title();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;               /* lieber kurz langsamer als ein Aufschaukeln */
        switch (state) {
        case S_TITLE:    frameNo += steps; stateTime += steps; title_frame(); break;
        case S_CARSEL:   frameNo += steps; carsel_frame(); break;
        case S_STAGESEL: frameNo += steps; stagesel_frame(); break;
        case S_RECORDS:  frameNo += steps; stateTime += steps; records_frame(); break;
        case S_OPTIONS:  frameNo += steps; options_frame(); break;
        case S_INTRO:    frameNo += steps; intro_frame(steps); break;
        case S_COUNT:    frameNo += steps; count_frame(steps); break;
        case S_DRIVE:    drive_frame(steps); break;
        case S_FINISH:   finish_frame(steps); break;
        case S_RESULT:   result_frame(); break;
        case S_STAND:    stand_frame(); break;
        case S_END:      end_frame(); break;
        case S_PAUSE:    pause_frame(); break;
        }
        (void)sMenu;
        gfx_frame_end();
    }
    return 0;
}
