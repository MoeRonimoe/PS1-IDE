/*
 * BRETTSPIEL - Skateboard in 3D - Vorlage der PS1 IDE (ps1lib, PSYQ und PSn00bSDK)
 *
 * Sommer 1989 in Kesselheim. Das Freibad ist seit dem Fruehjahr geschlossen und das Becken leer,
 * am Gueterbahnhof haben die Skater aus Paletten eine Halfpipe gebaut, und abends gehoert der
 * Marktplatz ihnen. Zwei Minuten je Runde: Punkte, Buchstaben B-R-E-T-T, Luecken, Aufgaben.
 *
 * Steuerung:  Steuerkreuz = lenken, oben = anschieben, unten = bremsen
 *             X halten und loslassen = Ollie (je laenger gehalten, desto hoeher)
 *             Viereck + Richtung = Flip-Trick in der Luft      Kreis + Richtung = Grab (halten!)
 *             Dreieck + Richtung = Grind an Kante oder Rohr, am Beckenrand ohne Fahrt = Lip-Trick
 *             oben, unten = Manual        unten, oben = Nose-Manual (Gleichgewicht halten)
 *             links/rechts in der Luft = drehen (L1/R1 ebenso)   R2 bei der Landung in der Rampe = Revert
 *             Spezialbalken voll: Rechts, Unten + Viereck = SPIRALFLIP, Links, Unten + Kreis =
 *             SCHWALBENFLUG, Oben, Unten + Dreieck = FUNKENGRIND, im Manual Rechts, Links + Dreieck = KOPFSTAND
 *             START = Pause mit Zielen, SELECT = Kamera nah/weit
 *
 * Was hier gezeigt wird:
 *   - Die Parks stehen als Liste von Bauteilen in tools/gen-assets/skate-parks.js: Kaesten, Schraegen,
 *     Quarterpipes (Rundung mit Radius, darueber senkrecht = "Vert"), runde Ecken, leere Becken,
 *     Rohre und Kanten zum Grinden, Modelle mit Kollision, Buchstaben, Luecken und Ziele. Der Generator
 *     prueft alles und schreibt src/parks.h; daraus entstehen beim Laden die Meshes (Texturatlas,
 *     eingebackenes Sonnenlicht) und ein Raster fuer die Kollision
 *   - Physik: der Skater ist ein Punkt am Brett. Jedes Bauteil liefert den naechsten Punkt seiner
 *     Oberflaeche und die Normale (Quarterpipes als hohler Zylinder, Ecken als hohle Kugel), Waende
 *     findet die Position davor. Am Boden folgt die Fahrt dem Brett (die Rollen rutschen nicht seitlich),
 *     die Schwerkraft zieht entlang der Oberflaeche - so faehrt man Rampen hinauf und wieder hinunter.
 *     Oben an einer senkrechten Kante geht es gerade hinauf und zurueck in die Rampe
 *   - Tricks: Ollie, Flips, Grabs, Drehungen, Grinds mit Gleichgewicht, Lip-Tricks am Beckenrand,
 *     Manuals, Reverts, Spezialtricks. Eine Combo zaehlt Summe mal Anzahl, Wiederholungen bringen
 *     weniger; wer schief landet, faellt, und die Combo ist weg
 *   - Figur mit Bones (skel.h) in Posen fuer jeden Trick, das Brett dreht sich bei Flips um die eigene Achse
 *   - Karriere: je Park neun Ziele, neue Parks werden frei, Rekorde auf der Memory Card
 *
 * Einheiten: 100 = 1 Meter. Die Physik rechnet mit y = Hoehe nach OBEN und Positionen in 1/256 cm,
 * gezeichnet wird wie ueblich mit y nach unten (Vorzeichen beim Zeichnen). Winkel: 4096 = 360 Grad.
 * Texte: Umlaute als DIN 66003 ({ = ae, | = oe, } = ue, [ = Ae, \\ = Oe, ] = Ue, ~ = ss), die Schrift
 * zeigt sie richtig an.
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "parks.h"

#define iabs(a) ((a) < 0 ? -(a) : (a))
#define DEG(d)  (((d) * 91) >> 3)           /* Grad -> Winkel (4096 = 360 Grad) */
typedef long long i64;                      /* beide SDKs (GCC) kennen 64 Bit */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned long rndState = 19890704;
static int rnd(int n)
{
    rndState = rndState * 1103515245 + 12345;
    return n > 0 ? (int)((rndState >> 16) & 0x7fff) % n : 0;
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

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* kleine Textbausteine ohne sprintf: an b anhaengen, n = Groesse von b */
static void str_cat(char *b, int n, const char *s)
{
    int i = str_len(b);
    while (*s && i < n - 1) b[i++] = *s++;
    b[i] = 0;
}
static void str_num(char *b, int n, long v)
{
    char d[12];
    int k = 0;
    if (v < 0) { str_cat(b, n, "-"); v = -v; }
    do { d[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 11);
    while (k > 0) { char c[2]; c[0] = d[--k]; c[1] = 0; str_cat(b, n, c); }
}
/* Zahl mit Tausenderpunkten: 12345 -> "12.345" */
static void str_pts(char *b, int n, long v)
{
    char t[16];
    int i, k, len;
    t[0] = 0;
    str_num(t, sizeof t, v < 0 ? -v : v);
    if (v < 0) str_cat(b, n, "-");
    len = str_len(t);
    for (i = 0; i < len; i++) {
        char c[2];
        c[0] = t[i]; c[1] = 0;
        str_cat(b, n, c);
        k = len - 1 - i;
        if (k > 0 && k % 3 == 0) str_cat(b, n, ".");
    }
}

/* ---------------------------------------------------------------- Vektoren */

/* Positionen in 1/256 cm, Richtungen mit 4096 = 1 */
typedef struct { long x, y, z; } V3;

static long dot12(const V3 *a, const V3 *b)      /* (a . b) >> 12, fuer Einheitsvektor mal Groesse */
{
    return (long)(((i64)a->x * b->x + (i64)a->y * b->y + (i64)a->z * b->z) >> 12);
}
static void v_set(V3 *v, long x, long y, long z) { v->x = x; v->y = y; v->z = z; }
static void v_add_scaled(V3 *v, const V3 *d, long k)   /* v += d * k / 4096 */
{
    v->x += (long)(((i64)d->x * k) >> 12);
    v->y += (long)(((i64)d->y * k) >> 12);
    v->z += (long)(((i64)d->z * k) >> 12);
}
static void v_cross(V3 *o, const V3 *a, const V3 *b)  /* Einheitsvektoren: Ergebnis wieder 4096 = 1 */
{
    V3 t;
    t.x = (a->y * b->z - a->z * b->y) >> 12;
    t.y = (a->z * b->x - a->x * b->z) >> 12;
    t.z = (a->x * b->y - a->y * b->x) >> 12;
    *o = t;
}
static long v_len(const V3 *v)
{
    /* grosse Werte erst verkleinern, damit das Quadrat in 32 Bit passt */
    long ax = iabs(v->x), ay = iabs(v->y), az = iabs(v->z), m = ax > ay ? ax : ay;
    int sh = 0;
    if (az > m) m = az;
    while ((m >> sh) > 20000) sh++;
    return isqrt(((ax >> sh) * (ax >> sh)) + ((ay >> sh) * (ay >> sh)) + ((az >> sh) * (az >> sh))) << sh;
}
/* auf Laenge 4096 bringen; 0 = Nullvektor (dann bleibt v) */
static int v_norm(V3 *v)
{
    long l = v_len(v);
    if (l <= 0) return 0;
    v->x = (long)(((i64)v->x << 12) / l);
    v->y = (long)(((i64)v->y << 12) / l);
    v->z = (long)(((i64)v->z << 12) / l);
    return 1;
}
/* v um die Achse a (Einheitsvektor) um den Winkel ang drehen (Rodrigues) */
static void v_rotate(V3 *v, const V3 *a, int ang)
{
    int s = isin(ang), c = icos(ang);
    V3 k, o;
    long d = dot12(a, v);
    v_cross(&k, a, v);
    o.x = ((v->x * c) >> 12) + ((k.x * s) >> 12) + (((a->x * d) >> 12) * (4096 - c) >> 12);
    o.y = ((v->y * c) >> 12) + ((k.y * s) >> 12) + (((a->y * d) >> 12) * (4096 - c) >> 12);
    o.z = ((v->z * c) >> 12) + ((k.z * s) >> 12) + (((a->z * d) >> 12) * (4096 - c) >> 12);
    *v = o;
}

/* ---------------------------------------------------------------- Eingaben */

/* Eingaben des aktuellen Logikschritts; die Hauptschleife setzt sie aus pad_held/pad_pressed.
   Laeuft die Logik zweimal in einem Bild, zaehlt ein Druck nur im ersten Schritt. */
static u_short inHeld, inPressed, inReleased;
#define IN(m)      ((inHeld & (m)) != 0)
#define IN_NEW(m)  ((inPressed & (m)) != 0)
#define IN_UP_(m)  ((inReleased & (m)) != 0)
#define B_UP     PADLup
#define B_DOWN   PADLdown
#define B_LEFT   PADLleft
#define B_RIGHT  PADLright
#define B_X      PADRdown
#define B_SQUARE PADRleft
#define B_CIRCLE PADRright
#define B_TRI    PADRup
#define B_L1     PADL1
#define B_R1     PADR1
#define B_L2     PADL2
#define B_R2     PADR2

/* Richtung des Steuerkreuzes als 0 (keine), 1 oben, 2 oben-rechts ... 8 oben-links */
static int in_dir(void)
{
    int u = IN(B_UP), d = IN(B_DOWN), l = IN(B_LEFT), r = IN(B_RIGHT);
    if (u && r) return 2;
    if (d && r) return 4;
    if (d && l) return 6;
    if (u && l) return 8;
    if (u) return 1;
    if (r) return 3;
    if (d) return 5;
    if (l) return 7;
    return 0;
}

/* die letzten neu gedrueckten Richtungen (fuer Manuals und Spezialtricks) */
#define DIRHIST 4
static u_char dirHist[DIRHIST];
static int dirHistT[DIRHIST];
static int stepCount;                       /* Logikschritte seit dem Start (60 je Sekunde) */

static void in_track(void)
{
    static const u_short m[4] = { B_UP, B_RIGHT, B_DOWN, B_LEFT };
    int i, k;
    for (i = 0; i < 4; i++)
        if (IN_NEW(m[i])) {
            for (k = DIRHIST - 1; k > 0; k--) { dirHist[k] = dirHist[k - 1]; dirHistT[k] = dirHistT[k - 1]; }
            dirHist[0] = (u_char)(i + 1);       /* 1 oben, 2 rechts, 3 unten, 4 links */
            dirHistT[0] = stepCount;
        }
}
/* wurden zuletzt a und dann b gedrueckt, beide innerhalb von within Schritten? */
static int in_seq(int a, int b, int within)
{
    return dirHist[0] == b && dirHist[1] == a && stepCount - dirHistT[1] <= within;
}
static void in_seq_clear(void) { dirHist[0] = dirHist[1] = 0; }

/* ================================================================== Park und Kollision */

#define FX 8                                /* Positionen in 1/256 cm */
#define CM(v) ((long)(v) << FX)
#define STEP_UP  6                          /* so hohe Kanten faehrt man ohne Ollie hinauf (cm) */
#define WALL_R   22                         /* Abstand des Koerpers zu Waenden (cm) */

static const SkPark *park;
static int parkNo;

/* Raster: Zellen von 256 cm, je Zelle die Teile und Schienen, die hineinreichen */
#define CELL_SH  8
#define GRID_MAX 28
#define CELL_LIST 3200
#define RAIL_LIST 1600
static int gridW, gridD;
static short cellFirst[GRID_MAX * GRID_MAX + 1], railFirst[GRID_MAX * GRID_MAX + 1];
static short cellList[CELL_LIST], railList[RAIL_LIST];

#define MAX_PIECES 200
#define MAX_RAILS 120
static short pcDmax[MAX_PIECES];            /* QP, Ecke: Tiefe der Rundung (cm) */

/* Schienen: Richtung, Laenge, angrenzende Schienen an Anfang und Ende */
typedef struct {
    V3   a, dir;                            /* Anfang (1/256 cm), Richtung (4096 = 1) */
    long len;                               /* Laenge (1/256 cm) */
    short next, prev;                       /* -1 = offenes Ende */
    char nextRev, prevRev;                  /* 1 = die Nachbarschiene wird rueckwaerts befahren */
} RailInfo;
static RailInfo rails[MAX_RAILS];

static int cell_of(long v, int n) { int c = (int)(v >> (FX + CELL_SH)); return c < 0 ? 0 : c >= n ? n - 1 : c; }

static void park_grid(void)
{
    int i, cx, cz, n = 0, nr = 0, c;
    gridW = clampi((park->w >> CELL_SH) + 1, 1, GRID_MAX);
    gridD = clampi((park->d >> CELL_SH) + 1, 1, GRID_MAX);
    for (c = 0; c < gridW * gridD; c++) {
        cx = c % gridW; cz = c / gridW;
        cellFirst[c] = (short)n;
        for (i = 0; i < park->npieces && n < CELL_LIST; i++) {
            const SkPiece *k = &park->pieces[i];
            int m = WALL_R + 8;
            if (k->x1 + m < (cx << CELL_SH) || k->x0 - m > ((cx + 1) << CELL_SH)) continue;
            if (k->z1 + m < (cz << CELL_SH) || k->z0 - m > ((cz + 1) << CELL_SH)) continue;
            cellList[n++] = (short)i;
        }
        railFirst[c] = (short)nr;
        for (i = 0; i < park->nrails && nr < RAIL_LIST; i++) {
            const SkRail *r = &park->rails[i];
            int m = 80, lx = r->x0 < r->x1 ? r->x0 : r->x1, hx = r->x0 < r->x1 ? r->x1 : r->x0;
            int lz = r->z0 < r->z1 ? r->z0 : r->z1, hz = r->z0 < r->z1 ? r->z1 : r->z0;
            if (hx + m < (cx << CELL_SH) || lx - m > ((cx + 1) << CELL_SH)) continue;
            if (hz + m < (cz << CELL_SH) || lz - m > ((cz + 1) << CELL_SH)) continue;
            railList[nr++] = (short)i;
        }
    }
    cellFirst[gridW * gridD] = (short)n;
    railFirst[gridW * gridD] = (short)nr;
}

static void park_rails(void)
{
    int i, j;
    for (i = 0; i < park->nrails && i < MAX_RAILS; i++) {
        const SkRail *r = &park->rails[i];
        RailInfo *ri = &rails[i];
        V3 d;
        v_set(&ri->a, CM(r->x0), CM(r->y0), CM(r->z0));
        v_set(&d, (r->x1 - r->x0) << 4, (r->y1 - r->y0) << 4, (r->z1 - r->z0) << 4);
        ri->len = v_len(&d) << (FX - 4);
        v_norm(&d);
        ri->dir = d;
        ri->next = ri->prev = -1;
        ri->nextRev = ri->prevRev = 0;
    }
    /* Enden, die aufeinandertreffen (Beckenrand, Rohr mit Knick), verbinden */
    for (i = 0; i < park->nrails && i < MAX_RAILS; i++) {
        const SkRail *a = &park->rails[i];
        for (j = 0; j < park->nrails && j < MAX_RAILS; j++) {
            const SkRail *b = &park->rails[j];
            if (i == j) continue;
            if (iabs(a->x1 - b->x0) < 4 && iabs(a->y1 - b->y0) < 4 && iabs(a->z1 - b->z0) < 4) { rails[i].next = (short)j; rails[i].nextRev = 0; }
            if (iabs(a->x1 - b->x1) < 4 && iabs(a->y1 - b->y1) < 4 && iabs(a->z1 - b->z1) < 4) { rails[i].next = (short)j; rails[i].nextRev = 1; }
            if (iabs(a->x0 - b->x1) < 4 && iabs(a->y0 - b->y1) < 4 && iabs(a->z0 - b->z1) < 4) { rails[i].prev = (short)j; rails[i].prevRev = 0; }
            if (iabs(a->x0 - b->x0) < 4 && iabs(a->y0 - b->y0) < 4 && iabs(a->z0 - b->z0) < 4) { rails[i].prev = (short)j; rails[i].prevRev = 1; }
        }
    }
}

static void park_load(int no)
{
    int i;
    parkNo = no;
    park = &parks[no];
    for (i = 0; i < park->npieces && i < MAX_PIECES; i++) {
        const SkPiece *k = &park->pieces[i];
        int R = k->r, H = k->y1 - k->y0;
        pcDmax[i] = (short)(k->kind == PK_QP || k->kind == PK_CORNER ? (H >= R ? R : (int)isqrt((long)R * R - (long)(R - H) * (R - H))) : 0);
    }
    park_grid();
    park_rails();
}

/* ---------------------------------------------------------------- Kontakt mit einem Bauteil */

typedef struct {
    long  pen;                              /* Eindringtiefe (1/256 cm), > 0 = im Festen */
    V3    n;                                /* Normale (4096 = 1), zeigt ins Freie */
    short piece;
    char  wall;                             /* 1 = seitliche Wand, 0 = Oberflaeche zum Fahren */
    char  grass;
} Contact;

/* Richtung, in die eine Bank/QP ansteigt, als Vektor */
static const signed char dirX[4] = { 0, 1, 0, -1 }, dirZ[4] = { 1, 0, -1, 0 };

/* Wand an einer Seite (0 N, 1 O, 2 S, 3 W) eines Rechtecks mit Rand m. allow: erlaubte Seiten (Bits),
   needPrev: nur die Seite, ueber die man hereingekommen ist (sonst die naechste) */
static int box_wall(const SkPiece *k, const V3 *p, const V3 *prev, long m, int wallTop, int allow, int needPrev, Contact *c)
{
    long X0 = CM(k->x0) - m, X1 = CM(k->x1) + m, Z0 = CM(k->z0) - m, Z1 = CM(k->z1) + m;
    long pen[4], best = 0x7fffffff;
    int s, side = -1;
    if (p->y >= CM(wallTop - STEP_UP)) return 0;
    if (k->y0 > 0 && p->y < CM(k->y0)) return 0;    /* unter einem schwebenden Kasten (Sprungbrett) */
    pen[0] = Z1 - p->z; pen[1] = X1 - p->x; pen[2] = p->z - Z0; pen[3] = p->x - X0;
    /* die Seite, ueber die man hereingekommen ist */
    allow &= ~k->flags & 15;
    if (prev->z > Z1 && (allow & 1)) side = 0;
    else if (prev->x > X1 && (allow & 2)) side = 1;
    else if (prev->z < Z0 && (allow & 4)) side = 2;
    else if (prev->x < X0 && (allow & 8)) side = 3;
    if (side < 0 && !needPrev)
        for (s = 0; s < 4; s++)
            if ((allow & (1 << s)) && pen[s] < best) { best = pen[s]; side = s; }
    if (side < 0) return 0;
    c->pen = pen[side];
    v_set(&c->n, dirX[side] << 12, 0, dirZ[side] << 12);
    c->wall = 1;
    return 1;
}

/* Hoehe einer Bank am Punkt (cm) */
static int bank_height(const SkPiece *k, long px, long pz)
{
    long t, len;
    switch (k->dir) {
    case 0: t = pz - CM(k->z0); len = k->z1 - k->z0; break;
    case 1: t = px - CM(k->x0); len = k->x1 - k->x0; break;
    case 2: t = CM(k->z1) - pz; len = k->z1 - k->z0; break;
    default: t = CM(k->x1) - px; len = k->x1 - k->x0; break;
    }
    t = clampi((int)(t >> FX), 0, (int)len);
    return k->y0 + (int)((long)(k->y1 - k->y0) * t / len);
}

static int contact_piece(int i, const V3 *p, const V3 *prev, long snap, Contact *c)
{
    const SkPiece *k = &park->pieces[i];
    long m = (k->flags & PF_GROUND) ? 0 : CM(WALL_R);
    int inside = p->x >= CM(k->x0) && p->x <= CM(k->x1) && p->z >= CM(k->z0) && p->z <= CM(k->z1);
    c->piece = (short)i;
    c->wall = 0;
    c->grass = (k->flags & PF_GRASS) != 0;
    if (p->x < CM(k->x0) - m || p->x > CM(k->x1) + m || p->z < CM(k->z0) - m || p->z > CM(k->z1) + m) return 0;

    if (k->kind == PK_BOX) {
        long top = CM(k->y1);
        if (k->flags & PF_GROUND) {
            /* Boden: nur von oben (in einem Becken neben der Kante liegt er ueber dem Skater) */
            if (!inside || (prev->y < top - CM(STEP_UP) && p->y < top - CM(STEP_UP))) return 0;
            c->pen = top - p->y;
            v_set(&c->n, 0, 4096, 0);
            return c->pen > -snap;
        }
        if (inside && (prev->y >= top - CM(STEP_UP) || p->y >= top - CM(STEP_UP))) {
            if (k->y0 > 0 && p->y < CM(k->y0)) return 0; /* unter einem schwebenden Brett */
            c->pen = top - p->y;
            v_set(&c->n, 0, 4096, 0);
            return c->pen > -snap;
        }
        return box_wall(k, p, prev, m, k->y1, 15, 0, c);
    }

    if (k->kind == PK_BANK) {
        int h = bank_height(k, p->x, p->z), hp = bank_height(k, prev->x, prev->z);
        if (inside && (prev->y >= CM(hp - STEP_UP) || p->y >= CM(h - STEP_UP))) {
            long dy = k->y1 - k->y0, len = (k->dir & 1) ? k->x1 - k->x0 : k->z1 - k->z0;
            V3 n;
            c->pen = CM(h) - p->y;
            /* Normale einer schiefen Ebene: (-steigung * richtung, 1) normiert */
            v_set(&n, -dirX[k->dir] * dy * 4096 / len, 4096, -dirZ[k->dir] * dy * 4096 / len);
            v_norm(&n);
            c->n = n;
            return c->pen > -snap;
        }
        /* Wand: so hoch wie die Bank an der Stelle, an der man hereinkommt */
        return box_wall(k, p, prev, m, inside ? h : bank_height(k, prev->x, prev->z) > h ? bank_height(k, prev->x, prev->z) : h, 15, 0, c);
    }

    if (k->kind == PK_QP) {
        /* lokale Lage: d = Abstand vom Fuss in Steigrichtung, a = entlang der Kante */
        long d, a, a0, a1, yl = p->y - CM(k->y0), R = CM(k->r), H = CM(k->y1 - k->y0), dmax = CM(pcDmax[i]);
        long dd, dy, dist, R4 = (long)k->r << 4;
        int dir = k->dir;
        switch (dir) {
        case 0: d = p->z - CM(k->z0); a = p->x; a0 = CM(k->x0); a1 = CM(k->x1); break;
        case 1: d = p->x - CM(k->x0); a = p->z; a0 = CM(k->z0); a1 = CM(k->z1); break;
        case 2: d = CM(k->z1) - p->z; a = p->x; a0 = CM(k->x0); a1 = CM(k->x1); break;
        default: d = CM(k->x1) - p->x; a = p->z; a0 = CM(k->z0); a1 = CM(k->z1); break;
        }
        if (d < 0) return 0;
        if (yl > H + CM(4)) return 0;
        /* neben den Enden: Wand so hoch wie die Rundung dort (nur beim Hineinfahren) */
        if (a < a0 || a > a1) {
            int h;
            long dc = d > R ? R : d;
            if (a < a0 - m || a > a1 + m) return 0;
            h = d >= dmax ? k->y1 : k->y0 + k->r - (int)isqrt((long)k->r * k->r - (dc >> FX) * (dc >> FX));
            return box_wall(k, p, prev, m, h, (dir & 1) ? 5 : 10, 1, c);
        }
        /* dahinter (ohne Deck): Rueckwand */
        if (d > dmax + CM(12)) return box_wall(k, p, prev, m, k->y1, 1 << dir, 1, c);
        /* auf dem Deck hinter der Kante faehrt man nicht auf der Rampe */
        if (d > dmax && yl >= H - CM(STEP_UP)) return 0;
        if (yl < R || H < R) {
            dd = d >> 4;
            dy = (yl - R) >> 4;
            dist = isqrt(dd * dd + dy * dy);
            if (dist <= 0) return 0;
            c->pen = (dist - R4) << 4;
            {
                long nd = -dd * 4096 / dist, ny = -dy * 4096 / dist;
                v_set(&c->n, dirX[dir] * nd, ny, dirZ[dir] * nd);
            }
        } else {
            c->pen = d - R;                               /* senkrechter Teil ueber der Rundung */
            v_set(&c->n, -dirX[dir] * 4096, 0, -dirZ[dir] * 4096);
        }
        return c->pen > -snap;
    }

    if (k->kind == PK_CORNER) {
        long dx = p->x - CM(k->cx), dz = p->z - CM(k->cz), yl = p->y - CM(k->y0), R = CM(k->r), H = CM(k->y1 - k->y0);
        long dx4 = dx >> 4, dz4 = dz >> 4, dh = isqrt(dx4 * dx4 + dz4 * dz4), R4 = (long)k->r << 4;
        if (!inside) return 0;
        if (dh >= ((long)pcDmax[i] + 12) << 4 || yl > H + CM(4) || (dh > (long)pcDmax[i] << 4 && yl >= H - CM(STEP_UP))) {
            /* Ecke des Quadrats ausserhalb der Rundung: flach auf Hoehe der Kante */
            if (dh <= (long)pcDmax[i] << 4) return 0;
            c->pen = CM(k->y1) - p->y;
            v_set(&c->n, 0, 4096, 0);
            return c->pen > -snap;
        }
        if (yl < R || H < R) {
            long dy4 = (yl - R) >> 4, dist = isqrt(dx4 * dx4 + dy4 * dy4 + dz4 * dz4);
            if (dist <= 0) return 0;
            c->pen = (dist - R4) << 4;
            v_set(&c->n, -dx4 * 4096 / dist, -dy4 * 4096 / dist, -dz4 * 4096 / dist);
        } else {
            if (dh <= 0) return 0;
            c->pen = (dh - R4) << 4;
            v_set(&c->n, -dx4 * 4096 / dh, 0, -dz4 * 4096 / dh);
        }
        return c->pen > -snap;
    }
    return 0;
}

/* Bester Kontakt am Punkt p: die Oberflaeche, in der p am tiefsten steckt (bzw. die naechste
   darunter innerhalb von snap), Waende getrennt davon in wall. Liefert 1, wenn eine Oberflaeche da ist. */
static int park_contact(const V3 *p, const V3 *prev, long snap, Contact *surf, Contact *wall)
{
    int c = cell_of(p->z, gridD) * gridW + cell_of(p->x, gridW), j, got = 0;
    Contact t;
    wall->pen = 0;
    wall->wall = 0;
    surf->pen = -0x7fffffff;
    for (j = cellFirst[c]; j < cellFirst[c + 1]; j++) {
        if (!contact_piece(cellList[j], p, prev, snap, &t)) continue;
        if (t.wall) { if (t.pen > wall->pen) *wall = t; continue; }
        if (t.pen > surf->pen) { *surf = t; got = 1; }
    }
    return got;
}

/* Hoehe des Bodens unter (x, z) von oben gesehen (cm), z. B. fuer Schatten und Kamera */
static int park_floor(long x, long z, long fromY)
{
    V3 p, q;
    Contact s, w;
    v_set(&p, x, fromY, z);
    q = p;
    if (!park_contact(&p, &q, CM(2000), &s, &w)) return -1000;
    return (int)((fromY + s.pen) >> FX);
}

/* naechster Punkt auf Schiene i zu p: Parameter t (1/256 cm ab Anfang) */
static long rail_param(int i, const V3 *p)
{
    const RailInfo *r = &rails[i];
    V3 d;
    long t;
    v_set(&d, (p->x - r->a.x) >> 4, (p->y - r->a.y) >> 4, (p->z - r->a.z) >> 4);
    t = dot12(&d, &r->dir) << 4;
    return t < 0 ? 0 : t > r->len ? r->len : t;
}
static void rail_point(int i, long t, V3 *out)
{
    const RailInfo *r = &rails[i];
    *out = r->a;
    v_add_scaled(out, &r->dir, t);
}

/* ================================================================== Skater: Physik */

/* Tempo: cm/s -> 1/256 cm je Teilschritt (120 Teilschritte je Sekunde) */
#define CMS(v)    ((long)(v) * 32 / 15)
#define GRAV      16                        /* 900 cm/s^2 - etwas weniger als auf der Erde, mehr Luft */
#define SNAP      14                        /* so weit haelt die Fahrt Kontakt ueber Kuppen (cm) */

enum { SS_RIDE, SS_AIR, SS_GRIND, SS_MANUAL, SS_LIP, SS_BAIL };

/* die Skater: Werte 1..10 fuer Tempo, Sprungkraft, Drehen, Gleichgewicht, Flips */
typedef struct { const char *name, *style; u_char speed, air, spin, balance, flip; } SkaterDef;
#define SKATERS 3
static const SkaterDef skDefs[SKATERS] = {
    { "NELE", "TECHNIK", 6, 5, 6, 9, 8 },
    { "KALLE", "H\\HE", 8, 9, 5, 4, 5 },
    { "HORST", "BADEMEISTER", 5, 6, 9, 7, 6 },
};

typedef struct {
    V3    p, v;                             /* Position (1/256 cm), Tempo (1/256 cm je Teilschritt) */
    V3    f, u;                             /* Brett: Nase vorne, oben (4096 = 1) */
    V3    n;                                /* Normale des Bodens unter dem Brett */
    int   state, t;                         /* Zustand, Logikschritte darin */
    short piece;
    char  grass, pushing, braking, fakie, grounded;
    char  crouch; short crouchT;            /* X gehalten: Ollie laden */
    /* Luft */
    V3    axis;                             /* Drehachse: senkrecht oder die Normale der Kante */
    int   spin, spinV;                      /* gedreht seit dem Absprung (4096 = 360 Grad) */
    char  vert; short vertPiece;
    short airT;
    long  takeX, takeZ, topY;
    /* Grind und Lip */
    short rail; long rt, rv; char slide;    /* rt: Stelle auf der Schiene, rv: Tempo entlang */
    long  grindDist;                        /* gegrindete Strecke (1/256 cm) */
    int   bal, balV;                        /* Gleichgewicht -4096..4096 (Grind, Manual, Lip) */
    V3    lipN;
    /* Landung, Sturz */
    short landT;
    short lastRail; short railGap;          /* fuer Luecken von Schiene zu Schiene */
    V3    boardP, boardV; int boardSpin;
    int   def;                              /* Index in skDefs */
    int   events;                           /* SE_... dieses Schritts (Geraeusche, Funken) */
    int   wallHit;
} Skater;
static Skater sk;

/* Ereignisse fuer Geraeusche und Effekte (die Physik zeichnet und spielt nichts selbst) */
#define SE_OLLIE  1
#define SE_LAND   2
#define SE_BAIL   4
#define SE_GRIND  8
#define SE_WALL  16
#define SE_LIP   32
#define SE_FLIP  64
#define SE_REVERT 128
#define SE_SPARK 256

static long pushMax, ollieMin, ollieMax;
static int spinRate, balGain;

static void sk_stats(int def)
{
    const SkaterDef *d = &skDefs[def];
    sk.def = def;
    pushMax  = CMS(560 + 22 * d->speed);
    ollieMin = CMS(300 + 8 * d->air);
    ollieMax = CMS(390 + 11 * d->air);
    spinRate = DEG(6) + d->spin * 4;        /* je Logikschritt */
    balGain  = 20 - d->balance;
}

static void sk_frame_fix(void)
{
    long d;
    v_norm(&sk.u);
    d = dot12(&sk.f, &sk.u);
    v_add_scaled(&sk.f, &sk.u, -d);
    if (!v_norm(&sk.f)) { v_set(&sk.f, 0, 0, 4096); }
}

static void sk_place(long x, long y, long z, int yaw)
{
    v_set(&sk.p, CM(x), CM(y), CM(z));
    v_set(&sk.v, 0, 0, 0);
    v_set(&sk.u, 0, 4096, 0);
    v_set(&sk.n, 0, 4096, 0);
    v_set(&sk.f, isin(yaw), 0, icos(yaw));
    sk.state = SS_RIDE;
    sk.t = 0;
    sk.crouch = 0;
    sk.bal = sk.balV = 0;
    sk.vert = 0;
    sk.rail = sk.lastRail = sk.railGap = -1;
}

/* Tempo entlang der Oberflaeche */
static long sk_speed(void) { return v_len(&sk.v); }

/* ---------------------------------------------------------------- Uebergaenge */

static void combo_trick(int id, int extra);
static void combo_bail(void);
static void combo_bank(void);
static void combo_air_start(void);
static int  combo_air_end(int ok);
static void gap_takeoff(void);
static void gap_land(int ok);

static void sk_bail(void)
{
    if (sk.state == SS_BAIL) return;
    sk.grounded = (char)(sk.state == SS_RIDE || sk.state == SS_MANUAL);
    sk.state = SS_BAIL;
    sk.t = 0;
    sk.crouch = 0;
    sk.events |= SE_BAIL;
    /* das Brett fliegt weiter, der Skater rutscht hinterher */
    sk.boardP = sk.p;
    sk.boardV = sk.v;
    sk.boardV.y += CMS(150);
    sk.boardSpin = 180 + rnd(160);
    combo_bail();
}

/* abheben: vert = ueber eine senkrechte Kante (zurueck in dieselbe Rampe) */
static void sk_takeoff(int vert, const V3 *lipN)
{
    sk.state = SS_AIR;
    sk.t = 0;
    sk.airT = 0;
    sk.spin = 0;
    sk.spinV = 0;
    sk.vert = (char)vert;
    sk.takeX = sk.p.x;
    sk.takeZ = sk.p.z;
    sk.topY = sk.p.y;
    if (vert) {
        long out;
        V3 nh = *lipN;
        nh.y = 0;
        v_norm(&nh);
        sk.lipN = nh;
        sk.axis = nh;
        /* nur senkrecht hinauf: nichts nach aussen, ein wenig zurueck in die Rampe */
        out = dot12(&sk.v, &nh);
        v_add_scaled(&sk.v, &nh, CMS(10) - out);
        v_add_scaled(&sk.p, &nh, CM(6));
        sk.vertPiece = sk.piece;
    } else {
        v_set(&sk.axis, 0, 4096, 0);
    }
    combo_air_start();
    gap_takeoff();
}

static void sk_ollie(void)
{
    long k = ollieMin + (ollieMax - ollieMin) * clampi(sk.crouchT, 0, 20) / 20;
    V3 up = sk.n;
    if (sk.state == SS_GRIND || sk.state == SS_LIP) v_set(&up, 0, 4096, 0);
    /* auf schraegem Boden halb senkrecht, halb entlang der Normalen */
    up.x /= 2; up.z /= 2;
    v_norm(&up);
    v_add_scaled(&sk.v, &up, k);
    sk.p.y += CM(2);
    sk.crouch = 0;
    sk.events |= SE_OLLIE;
    sk_takeoff(0, &sk.n);
}

/* Landung pruefen: schief, mitten im Flip oder mit gehaltenem Grab = Sturz */
static int trickBusy(void);
static void sk_land(const Contact *c)
{
    long vn = dot12(&sk.v, &c->n), vt, spd;
    V3 tv = sk.v, ft = sk.f;
    int ok = 1;
    v_add_scaled(&tv, &c->n, -vn);                /* Tempo entlang der Oberflaeche */
    v_add_scaled(&ft, &c->n, -dot12(&ft, &c->n));
    spd = v_len(&tv);
    if (trickBusy()) ok = 0;
    if (spd > CMS(90) && v_norm(&ft)) {
        V3 dv = tv;
        v_norm(&dv);
        vt = dot12(&ft, &dv);
        if (iabs(vt) < 3137) ok = 0;              /* mehr als 40 Grad quer zur Fahrt */
    }
    if (-vn > CMS(260) && dot12(&sk.u, &c->n) < 2048) ok = 0;   /* mit dem Kopf voran */
    sk.p.x += (c->n.x * c->pen) >> 12;
    sk.p.y += (c->n.y * c->pen) >> 12;
    sk.p.z += (c->n.z * c->pen) >> 12;
    sk.v = tv;
    sk.n = c->n;
    sk.piece = c->piece;
    sk.grass = c->grass;
    if (!ok) {
        gap_land(0);
        combo_air_end(0);
        sk_bail();
        return;
    }
    /* harter Aufprall kostet etwas Tempo */
    if (-vn > CMS(300)) { sk.v.x = sk.v.x * 15 / 16; sk.v.y = sk.v.y * 15 / 16; sk.v.z = sk.v.z * 15 / 16; }
    sk.u = c->n;
    if (v_norm(&ft)) sk.f = ft;
    sk_frame_fix();
    sk.state = SS_RIDE;
    sk.t = 0;
    sk.landT = 0;
    sk.vert = 0;
    sk.events |= SE_LAND;
    gap_land(1);
    combo_air_end(1);
}

/* ---------------------------------------------------------------- Teilschritte */

static void sk_wall(const Contact *w, int ground)
{
    long vn;
    sk.p.x += (w->n.x * w->pen) >> 12;
    sk.p.z += (w->n.z * w->pen) >> 12;
    vn = dot12(&sk.v, &w->n);
    if (vn >= 0) return;
    sk.wallHit = 1;
    if (ground && -vn > CMS(380) && (sk.state == SS_RIDE || sk.state == SS_MANUAL)) {
        /* frontal gegen die Wand */
        v_add_scaled(&sk.v, &w->n, -vn * 3 / 2);
        sk.events |= SE_WALL;
        sk_bail();
        return;
    }
    v_add_scaled(&sk.v, &w->n, ground ? -vn : -vn * 13 / 10);
    if (ground) { sk.v.x = sk.v.x * 31 / 32; sk.v.z = sk.v.z * 31 / 32; }
    sk.events |= SE_WALL;
}

/* Vom Deck ueber die Kante einer senkrechten Rampe gerollt: der Skater kippt auf die Rampe (Drop-in).
   Was zur Rampe hin zeigte, zeigt jetzt nach unten, was entlang der Kante lief, bleibt. */
static int sk_dropin(void)
{
    int c = cell_of(sk.p.z, gridD) * gridW + cell_of(sk.p.x, gridW), j;
    for (j = cellFirst[c]; j < cellFirst[c + 1]; j++) {
        int i = cellList[j];
        const SkPiece *k = &park->pieces[i];
        long yl = sk.p.y - CM(k->y0), H = CM(k->y1 - k->y0), dmax = CM(pcDmax[i]), d, in;
        V3 nf, v;
        if ((k->kind != PK_QP && k->kind != PK_CORNER) || k->y1 - k->y0 < k->r) continue;
        if (yl < H - CM(12) || yl > H + CM(4)) continue;
        if (k->kind == PK_QP) {
            long a;
            int dir = k->dir;
            if (sk.p.x < CM(k->x0) || sk.p.x > CM(k->x1) || sk.p.z < CM(k->z0) || sk.p.z > CM(k->z1)) continue;
            switch (dir) {
            case 0: d = sk.p.z - CM(k->z0); a = sk.p.x; break;
            case 1: d = sk.p.x - CM(k->x0); a = sk.p.z; break;
            case 2: d = CM(k->z1) - sk.p.z; a = sk.p.x; break;
            default: d = CM(k->x1) - sk.p.x; a = sk.p.z; break;
            }
            (void)a;
            v_set(&nf, -dirX[dir] * 4096, 0, -dirZ[dir] * 4096);
        } else {
            long dx = sk.p.x - CM(k->cx), dz = sk.p.z - CM(k->cz), dh;
            if (sk.p.x < CM(k->x0) || sk.p.x > CM(k->x1) || sk.p.z < CM(k->z0) || sk.p.z > CM(k->z1)) continue;
            dh = isqrt((dx >> 4) * (dx >> 4) + (dz >> 4) * (dz >> 4));
            if (dh <= 0) continue;
            d = dh << 4;
            v_set(&nf, -(dx >> 4) * 4096 / dh, 0, -(dz >> 4) * 4096 / dh);
        }
        if (d > dmax || d < dmax - CM(40)) continue;
        in = dot12(&sk.v, &nf);                    /* Tempo ueber die Kante hinein */
        if (in <= 0 || in > CMS(450)) continue;    /* zu schnell: dann fliegt man hinein */
        v = sk.v;
        v_add_scaled(&v, &nf, -in);
        v.y = -(in > CMS(80) ? in : CMS(80));
        /* an die Wand setzen, knapp unter die Kante */
        v_add_scaled(&sk.p, &nf, d - dmax + CM(1));
        sk.p.y = CM(k->y1) - CM(4);
        sk.v = v;
        sk.u = nf;
        sk.n = nf;
        sk.f = v;
        if (!v_norm(&sk.f)) v_set(&sk.f, 0, -4096, 0);
        if (sk.fakie) { sk.f.x = -sk.f.x; sk.f.y = -sk.f.y; sk.f.z = -sk.f.z; }
        sk_frame_fix();
        sk.piece = (short)i;
        sk.events |= SE_LAND;
        return 1;
    }
    return 0;
}

static void sk_sub_ground(void)
{
    V3 prev = sk.p, r;
    long vf, lat;
    Contact cs, cw;
    int ok;
    sk.v.y -= GRAV;
    vf = dot12(&sk.v, &sk.f);
    sk.fakie = vf < -CMS(20);
    if (sk.state == SS_RIDE && sk.n.y > 3500) {
        if (sk.pushing && iabs(vf) < pushMax) v_add_scaled(&sk.v, &sk.f, vf >= 0 ? CMS(3) : -CMS(3));
        if (sk.braking) v_add_scaled(&sk.v, &sk.f, vf > CMS(8) ? -CMS(4) : vf < -CMS(8) ? CMS(4) : -vf);
    }
    /* Rollwiderstand (auf Rasen deutlich mehr), beim Sturz rutscht der Koerper */
    if (sk.state == SS_BAIL) { sk.v.x -= sk.v.x / 24; sk.v.z -= sk.v.z / 24; }
    else if (sk.grass) { sk.v.x -= sk.v.x / 256; sk.v.y -= sk.v.y / 256; sk.v.z -= sk.v.z / 256; }
    else { sk.v.x -= sk.v.x / 2048; sk.v.y -= sk.v.y / 2048; sk.v.z -= sk.v.z / 2048; }
    if (sk_speed() > CMS(1500)) { sk.v.x = sk.v.x * 63 / 64; sk.v.y = sk.v.y * 63 / 64; sk.v.z = sk.v.z * 63 / 64; }
    /* die Rollen rutschen nicht seitlich: quer zum Brett bleibt kaum Tempo */
    if (sk.state != SS_BAIL) {
        v_cross(&r, &sk.u, &sk.f);
        lat = dot12(&sk.v, &r);
        v_add_scaled(&sk.v, &r, -lat * 3 / 4);
    }
    sk.p.x += sk.v.x; sk.p.y += sk.v.y; sk.p.z += sk.v.z;
    ok = park_contact(&sk.p, &prev, CM(SNAP), &cs, &cw);
    if (cw.wall) {
        sk_wall(&cw, 1);
        if (sk.state == SS_AIR) return;
        ok = park_contact(&sk.p, &prev, CM(SNAP), &cs, &cw);
    }
    /* vom flachen Deck ueber die Kante einer senkrechten Rampe */
    if (sk.state != SS_BAIL && sk.n.y > 3500 && (!ok || cs.n.y < 2048) && prev.y >= sk.p.y - CM(1) && sk_dropin()) return;
    if (ok) {
        long vn = dot12(&sk.v, &cs.n);
        if (cs.pen < 0 && vn > CMS(130) && sk.state != SS_BAIL) ok = 0;   /* ueber eine Kante geflogen */
        else {
            sk.p.x += (cs.n.x * cs.pen) >> 12;
            sk.p.y += (cs.n.y * cs.pen) >> 12;
            sk.p.z += (cs.n.z * cs.pen) >> 12;
            v_add_scaled(&sk.v, &cs.n, -vn);
            sk.n = cs.n;
            sk.piece = cs.piece;
            sk.grass = cs.grass;
            if (sk.state != SS_BAIL) { sk.u = cs.n; sk_frame_fix(); }
        }
    }
    if (!ok) {
        /* vom Boden abgekommen: Kante hinunter oder ueber eine Kuppe */
        if (sk.state == SS_BAIL) { sk.grounded = 0; return; }
        sk_takeoff(0, &sk.n);
        return;
    }
    /* oben an einer senkrechten Rampe: gerade hinauf in die Luft */
    if (sk.state != SS_BAIL && sk.n.y < 1400 && sk.v.y > CMS(60)) {
        const SkPiece *k = &park->pieces[sk.piece];
        if ((k->kind == PK_QP || k->kind == PK_CORNER) && k->y1 - k->y0 >= k->r && sk.p.y > CM(k->y1 - 30))
            sk_takeoff(1, &sk.n);
    }
}

static void sk_sub_air(void)
{
    V3 prev = sk.p;
    Contact cs, cw;
    sk.v.y -= GRAV;
    sk.p.x += sk.v.x; sk.p.y += sk.v.y; sk.p.z += sk.v.z;
    if (sk.p.y > sk.topY) sk.topY = sk.p.y;
    if (park_contact(&sk.p, &prev, 0, &cs, &cw) && cs.pen >= 0) {
        if (sk.state == SS_BAIL) {
            long vn = dot12(&sk.v, &cs.n);
            sk.p.x += (cs.n.x * cs.pen) >> 12; sk.p.y += (cs.n.y * cs.pen) >> 12; sk.p.z += (cs.n.z * cs.pen) >> 12;
            v_add_scaled(&sk.v, &cs.n, -vn);
            sk.n = cs.n;
            sk.piece = cs.piece;
            sk.grounded = 1;
            return;
        }
        sk_land(&cs);
        return;
    }
    if (cw.wall) sk_wall(&cw, 0);
}

/* ---------------------------------------------------------------- Grind */

static void sk_grind_leave(int pop)
{
    const RailInfo *r = &rails[sk.rail];
    V3 up;
    v_set(&up, 0, 4096, 0);
    sk.v = r->dir;
    sk.v.x = (sk.v.x * sk.rv) >> 12; sk.v.y = (sk.v.y * sk.rv) >> 12; sk.v.z = (sk.v.z * sk.rv) >> 12;
    sk.v.y += pop ? 0 : CMS(50);
    sk.p.y += CM(3);
    sk.lastRail = sk.rail;
    sk.u = up;
    if (sk.slide) v_cross(&sk.f, &sk.u, &sk.f);   /* quer stehendes Brett wieder laengs */
    sk_frame_fix();
    sk.slide = 0;
    combo_trick(-1, 0);                           /* Grind abschliessen */
    if (pop) { sk.state = SS_RIDE; sk.n = up; sk.crouchT = 12; sk_ollie(); }
    else sk_takeoff(0, &up);
}

static void sk_sub_grind(void)
{
    const RailInfo *r = &rails[sk.rail];
    long step;
    sk.rv -= (GRAV * r->dir.y) >> 12;             /* bergab schneller, bergauf langsamer */
    sk.rv -= sk.rv / 1024;
    step = sk.rv;
    sk.rt += step;
    sk.grindDist += iabs(step);
    if (sk.rt < 0 || sk.rt > r->len) {
        int end = sk.rt > r->len, nx = end ? r->next : r->prev, rev = end ? r->nextRev : r->prevRev;
        if (nx >= 0) {
            const RailInfo *q = &rails[nx];
            V3 d = q->dir;
            long over = end ? sk.rt - r->len : -sk.rt;
            if (rev) { d.x = -d.x; d.y = -d.y; d.z = -d.z; }
            if (dot12(&d, &r->dir) * (end ? 1 : -1) > 2048) {
                /* weiter auf der angrenzenden Schiene (Beckenrand, Knick im Rohr) */
                int fwd = end ? !rev : rev;        /* auf q vorwaerts? */
                sk.rail = (short)nx;
                sk.rt = fwd ? over : q->len - over;
                sk.rv = fwd ? iabs(sk.rv) : -iabs(sk.rv);
                r = q;
            } else { sk.rt = end ? r->len : 0; sk_grind_leave(0); return; }
        } else { sk.rt = end ? r->len : 0; sk_grind_leave(0); return; }
    }
    rail_point(sk.rail, sk.rt, &sk.p);
    sk.p.y += CM(3);
    sk.v = r->dir;
    sk.v.x = (sk.v.x * sk.rv) >> 12; sk.v.y = (sk.v.y * sk.rv) >> 12; sk.v.z = (sk.v.z * sk.rv) >> 12;
    if (iabs(sk.rv) < CMS(40)) sk_grind_leave(0);  /* stehen geblieben: absteigen */
}

/* eine Schiene in Reichweite? (Fuesse bis 45 cm daneben, 35 cm darunter bis 90 cm darueber) */
static int sk_find_rail(int fromGround, long *tOut)
{
    int c = cell_of(sk.p.z, gridD) * gridW + cell_of(sk.p.x, gridW), j, best = -1;
    long bestD = CM(45), t;
    for (j = railFirst[c]; j < railFirst[c + 1]; j++) {
        int i = railList[j];
        V3 q;
        long dx, dz, dy, dh, along;
        if (i == sk.lastRail && sk.airT < 12) continue;
        t = rail_param(i, &sk.p);
        rail_point(i, t, &q);
        dx = sk.p.x - q.x; dz = sk.p.z - q.z; dy = sk.p.y - q.y;
        dh = isqrt((dx >> 6) * (dx >> 6) + (dz >> 6) * (dz >> 6)) << 6;
        if (dy < (fromGround ? -CM(95) : -CM(40)) || dy > CM(90)) continue;
        along = dot12(&sk.v, &rails[i].dir);
        if (iabs(along) < CMS(70) && park->rails[i].kind != RL_COPING) continue;
        if (dh < bestD) { bestD = dh; best = i; *tOut = t; }
    }
    return best;
}

static const signed char grindSlide[9] = { 0, 0, 0, 1, 0, 0, 0, 1, 1 };
static void trick_start_grind(int dir, int special);

static void sk_grind_start(int i, long t, int dir, int special)
{
    const RailInfo *r = &rails[i];
    long along = dot12(&sk.v, &r->dir);
    sk.state = SS_GRIND;
    sk.t = 0;
    sk.rail = (short)i;
    sk.rt = t;
    sk.rv = along;
    if (iabs(sk.rv) < CMS(240)) sk.rv = along < 0 ? -CMS(240) : CMS(240);   /* jeder Grind hat etwas Schwung */
    sk.grindDist = 0;
    sk.bal = (rnd(2) ? 1 : -1) * 200;
    sk.balV = 0;
    sk.slide = grindSlide[dir];
    /* Brett entlang der Schiene (beim Slide quer dazu), oben = senkrecht */
    v_set(&sk.u, 0, 4096, 0);
    sk.f.x = sk.rv < 0 ? -r->dir.x : r->dir.x; sk.f.y = 0; sk.f.z = sk.rv < 0 ? -r->dir.z : r->dir.z;
    if (sk.slide) v_cross(&sk.f, &sk.f, &sk.u);
    sk_frame_fix();
    rail_point(i, t, &sk.p);
    sk.p.y += CM(3);
    sk.events |= SE_GRIND;
    sk.railGap = (short)(sk.lastRail >= 0 && sk.lastRail != i ? sk.lastRail : -1);
    trick_start_grind(dir, special);
}

/* ---------------------------------------------------------------- Lip-Trick an der Kante */

static void trick_start_lip(int dir);
static void sk_lip_start(int i, long t, int dir)
{
    sk.state = SS_LIP;
    sk.t = 0;
    sk.rail = (short)i;
    sk.rt = t;
    rail_point(i, t, &sk.p);
    sk.p.y += CM(4);
    v_set(&sk.v, 0, 0, 0);
    sk.bal = (rnd(2) ? 1 : -1) * 300;
    sk.balV = 0;
    /* Brett steht auf der Kante, die Nase zeigt nach oben aus der Rampe */
    v_set(&sk.f, 0, 4096, 0);
    sk.u = sk.lipN;
    sk_frame_fix();
    sk.events |= SE_LIP;
    trick_start_lip(dir);
}

static void sk_lip_leave(void)
{
    /* zurueck in die Rampe, rueckwaerts (fakie): die Nase zeigt weiter nach oben */
    sk.p.x += (sk.lipN.x * CM(14)) >> 12;
    sk.p.z += (sk.lipN.z * CM(14)) >> 12;
    sk.p.y -= CM(6);
    v_set(&sk.v, (sk.lipN.x * CMS(30)) >> 12, -CMS(80), (sk.lipN.z * CMS(30)) >> 12);
    v_set(&sk.f, 0, 4096, 0);
    sk.u = sk.lipN;
    sk_frame_fix();
    combo_trick(-1, 0);
    sk.state = SS_AIR;
    sk.t = 0;
    sk.airT = 20;
    sk.vert = 1;
    sk.axis = sk.lipN;
    sk.spin = 0; sk.spinV = 0;
}

/* ---------------------------------------------------------------- Gleichgewicht */

/* Nadel faellt umso schneller, je weiter sie aussen steht und je laenger es dauert;
   input -1/0/+1 stemmt dagegen. Liefert 1, wenn sie umkippt. */
static int sk_balance(int input, int longer)
{
    int drift = balGain * (8 + clampi(longer, 0, 240) / 12);
    sk.balV += (sk.bal * drift) >> 14;
    sk.balV += (rnd(33) - 16) * drift >> 8;
    sk.balV -= input * 28;
    sk.balV = clampi(sk.balV, -260, 260);
    sk.bal += sk.balV;
    return iabs(sk.bal) >= 4096;
}

/* ================================================================== Tricks und Combos */

/* Posen der Figur (Winkel in figPoses[] weiter unten) */
enum { P_RIDE, P_CROUCH, P_PUSH1, P_PUSH2, P_AIR, P_FLIP, P_GRAB_TOE, P_GRAB_NOSE, P_GRAB_TAIL, P_GRAB_HEEL,
       P_GRAB_ONEFOOT, P_GRAB_SPREAD, P_GRIND, P_GRIND_NOSE, P_GRIND_TAIL, P_SLIDE, P_MANUAL, P_NOSEMANUAL,
       P_HANDSTAND, P_LIP, P_BAIL1, P_BAIL2, P_STAND, P_CHEER, NPOSE };

enum { TK_FLIP, TK_GRAB, TK_GRIND, TK_LIP, TK_MANUAL, TK_REVERT, TK_SPIN, TK_GAP };
typedef struct {
    const char *name;
    u_char kind, pose;
    short pts;                              /* Grundwert */
    short len;                              /* Flip: Schritte fuer die Brettdrehung, Grab: bis gegriffen */
    signed char roll, yaw, pitch;           /* Flip: Brettdrehung in halben Umdrehungen */
    char slide;                             /* Grind: Brett quer zur Schiene */
} Trick;

/* Reihenfolge je Gruppe nach Richtung: keine, oben, oben-rechts, rechts ... oben-links */
#define TR_FLIP 0
#define TR_GRAB 9
#define TR_GRIND 18
#define TR_LIP 27
#define TR_MANUAL 32
#define TR_NOSEMANUAL 33
#define TR_REVERT 34
#define TR_SPIRAL 35
#define TR_SCHWALBE 36
#define TR_FUNKEN 37
#define TR_KOPFSTAND 38
#define TR_SPIN 39
#define TR_GAP 40
static const Trick tricks[] = {
    { "KICKFLIP",        TK_FLIP, P_FLIP, 100, 20, 2, 0, 0, 0 },
    { "IMPOSSIBLE",      TK_FLIP, P_FLIP, 150, 22, 0, 0, 2, 0 },
    { "HARDFLIP",        TK_FLIP, P_FLIP, 200, 24, 2, 1, 0, 0 },
    { "HEELFLIP",        TK_FLIP, P_FLIP, 100, 20, -2, 0, 0, 0 },
    { "VARIAL HEELFLIP", TK_FLIP, P_FLIP, 150, 22, -2, -1, 0, 0 },
    { "POP SHOVE-IT",    TK_FLIP, P_AIR,  100, 16, 0, 1, 0, 0 },
    { "360 FLIP",        TK_FLIP, P_FLIP, 250, 26, 2, 2, 0, 0 },
    { "VARIAL KICKFLIP", TK_FLIP, P_FLIP, 150, 22, 2, 1, 0, 0 },
    { "360 SHOVE-IT",    TK_FLIP, P_AIR,  200, 22, 0, 2, 0, 0 },
    { "INDY",            TK_GRAB, P_GRAB_TOE, 100, 8, 0, 0, 0, 0 },
    { "NOSEGRAB",        TK_GRAB, P_GRAB_NOSE, 100, 8, 0, 0, 0, 0 },
    { "CROSSBONE",       TK_GRAB, P_GRAB_TOE, 150, 9, 0, 0, 0, 0 },
    { "MELON",           TK_GRAB, P_GRAB_HEEL, 100, 8, 0, 0, 0, 0 },
    { "JAPAN",           TK_GRAB, P_GRAB_TOE, 150, 9, 0, 0, 0, 0 },
    { "TAILGRAB",        TK_GRAB, P_GRAB_TAIL, 100, 8, 0, 0, 0, 0 },
    { "BENIHANA",        TK_GRAB, P_GRAB_ONEFOOT, 200, 10, 0, 0, 0, 0 },
    { "STALEFISH",       TK_GRAB, P_GRAB_HEEL, 150, 9, 0, 0, 0, 0 },
    { "METHOD",          TK_GRAB, P_GRAB_HEEL, 150, 9, 0, 0, 0, 0 },
    { "50-50",           TK_GRIND, P_GRIND, 100, 0, 0, 0, 0, 0 },
    { "NOSEGRIND",       TK_GRIND, P_GRIND_NOSE, 150, 0, 0, 0, 0, 0 },
    { "CROOKED",         TK_GRIND, P_GRIND_NOSE, 200, 0, 0, 0, 0, 0 },
    { "BOARDSLIDE",      TK_GRIND, P_SLIDE, 150, 0, 0, 0, 0, 1 },
    { "FEEBLE",          TK_GRIND, P_GRIND_TAIL, 200, 0, 0, 0, 0, 0 },
    { "5-0 GRIND",       TK_GRIND, P_GRIND_TAIL, 150, 0, 0, 0, 0, 0 },
    { "SMITH",           TK_GRIND, P_GRIND_TAIL, 200, 0, 0, 0, 0, 0 },
    { "LIPSLIDE",        TK_GRIND, P_SLIDE, 200, 0, 0, 0, 0, 1 },
    { "NOSESLIDE",       TK_GRIND, P_SLIDE, 200, 0, 0, 0, 0, 1 },
    { "ROCK TO FAKIE",   TK_LIP, P_LIP, 150, 0, 0, 0, 0, 0 },
    { "NOSE STALL",      TK_LIP, P_LIP, 150, 0, 0, 0, 0, 0 },
    { "BLUNT STALL",     TK_LIP, P_LIP, 200, 0, 0, 0, 0, 0 },
    { "AXLE STALL",      TK_LIP, P_LIP, 150, 0, 0, 0, 0, 0 },
    { "EINARM-HANDSTAND",TK_LIP, P_HANDSTAND, 300, 0, 0, 0, 0, 0 },
    { "MANUAL",          TK_MANUAL, P_MANUAL, 80, 0, 0, 0, 0, 0 },
    { "NOSE MANUAL",     TK_MANUAL, P_NOSEMANUAL, 100, 0, 0, 0, 0, 0 },
    { "REVERT",          TK_REVERT, P_RIDE, 100, 0, 0, 0, 0, 0 },
    { "SPIRALFLIP",      TK_FLIP, P_FLIP, 1200, 40, 4, 2, 0, 0 },
    { "SCHWALBENFLUG",   TK_GRAB, P_GRAB_SPREAD, 1000, 12, 0, 0, 0, 0 },
    { "FUNKENGRIND",     TK_GRIND, P_GRIND, 900, 0, 0, 0, 0, 0 },
    { "KOPFSTAND",       TK_MANUAL, P_HANDSTAND, 900, 0, 0, 0, 0, 0 },
    { "DREHUNG",         TK_SPIN, P_AIR, 0, 0, 0, 0, 0, 0 },
    { "LUECKE",          TK_GAP, P_AIR, 0, 0, 0, 0, 0, 0 },
};
static const u_char lipOfDir[9] = { 0, 1, 1, 2, 3, 3, 3, 4, 1 };

/* ---------------------------------------------------------------- Combo */

#define COMBO_MAX 32
typedef struct {
    short trick;                            /* Index in tricks[], bei Luecken die Nummer der Luecke */
    u_char spin, dbl;                       /* halbe Umdrehungen, Doppel-Flip */
    char gap;
    long pts;
} ComboEntry;

static struct {
    ComboEntry e[COMBO_MAX];
    int  n;
    long base;                              /* Summe der Werte */
    int  held;                              /* laufender Trick mit Wert pro Zeit (-1 = keiner) */
    int  heldT;
    int  airFirst;                          /* erster Eintrag dieses Sprungs (fuer die Drehung) */
} combo;

static long sessScore, bestCombo;           /* Punkte der Runde, beste Combo der Runde */
static long lastBank;                       /* zuletzt gewertete Combo (Anzeige) */
static int  lastBankT, lastBankFail;        /* Anzeige: Schritte seit der Wertung, 1 = gestuerzt */
static int  special;                        /* Spezialbalken 0..4096 */
#define SPECIAL_ON (special >= 3600)

/* Lauf in der Luft */
static short airTrick = -1, airTrickT, airGrabRel;
static char  airDouble, airGrab;
static short airEntry = -1;
static short triBuf, revBuf, manBuf, manBufNose;

static int  combo_mult(void) { return combo.n; }

static long trick_degrade(int id, long v)
{
    static const short f[5] = { 4096, 3072, 2048, 1024, 410 };
    int i, k = 0;
    for (i = 0; i < combo.n; i++) if (combo.e[i].trick == id && !combo.e[i].gap) k++;
    return (v * f[k > 4 ? 4 : k]) >> 12;
}

static int combo_add(int id, long pts, int gap)
{
    ComboEntry *e;
    if (combo.n >= COMBO_MAX) {
        /* volle Liste: aelteste Eintraege zusammenfassen (zaehlen weiter) */
        int i;
        for (i = 1; i < COMBO_MAX; i++) combo.e[i - 1] = combo.e[i];
        combo.n--;
        if (combo.held > 0) combo.held--;
        if (combo.airFirst > 0) combo.airFirst--;
        if (airEntry > 0) airEntry--;
    }
    e = &combo.e[combo.n];
    e->trick = (short)id;
    e->spin = 0;
    e->dbl = 0;
    e->gap = (char)gap;
    e->pts = gap ? pts : trick_degrade(id, pts);
    combo.base += e->pts;
    if (combo.airFirst < 0 && sk.state == SS_AIR && !gap) combo.airFirst = combo.n;
    special = clampi(special + (int)(e->pts >> 2) + 40, 0, 4096);
    return combo.n++;
}

/* Trick mit Wert pro Zeit (Grind, Manual, Lip) beginnen bzw. mit id = -1 abschliessen */
static void combo_trick(int id, int extra)
{
    (void)extra;
    if (id < 0) { combo.held = -1; return; }
    combo.held = combo_add(id, tricks[id].pts, 0);
    combo.heldT = 0;
}

/* jede Sekunde im Trick bringt mehr */
static void combo_hold_tick(int perStep)
{
    ComboEntry *e;
    if (combo.held < 0) return;
    e = &combo.e[combo.held];
    combo.heldT++;
    if (combo.heldT > 10 && combo.heldT < 600) { e->pts += perStep; combo.base += perStep; }
}

static void combo_air_start(void)
{
    combo.held = -1;
    combo.airFirst = -1;
    airTrick = -1;
    airEntry = -1;
    airGrab = 0;
    airGrabRel = 0;
    airDouble = 0;
}

/* Drehung am Ende eines Sprungs werten */
static int combo_air_end(int ok)
{
    int half = (iabs(sk.spin) + 1024) / 2048;
    if (!ok) return 0;
    if (half > 0) {
        if (combo.airFirst >= 0 && combo.airFirst < combo.n) {
            ComboEntry *e = &combo.e[combo.airFirst];
            long add = (e->pts * half) >> 1;          /* 180 = +50 %, 360 = +100 % ... */
            e->spin = (u_char)half;
            e->pts += add;
            combo.base += add;
        } else {
            static const short sp[6] = { 0, 50, 150, 300, 500, 750 };
            int k = combo_add(TR_SPIN, sp[half > 5 ? 5 : half], 0);
            combo.e[k].spin = (u_char)half;
            combo.e[k].dbl = (u_char)(sk.spin < 0);
        }
    }
    airTrick = -1;
    airGrab = 0;
    return 1;
}

static void goal_combo_banked(long total);
static u_long gapCombo;
static void combo_bank(void)
{
    long total;
    if (!combo.n) return;
    total = combo.base * combo_mult();
    sessScore += total;
    if (total > bestCombo) bestCombo = total;
    lastBank = total;
    lastBankT = 0;
    lastBankFail = 0;
    goal_combo_banked(total);
    combo.n = 0;
    combo.base = 0;
    combo.held = -1;
    combo.airFirst = -1;
}

static void combo_bail(void)
{
    if (combo.n) {
        lastBank = combo.base * combo_mult();
        lastBankT = 0;
        lastBankFail = 1;
    }
    combo.n = 0;
    combo.base = 0;
    combo.held = -1;
    combo.airFirst = -1;
    special = 0;
    airTrick = -1;
    airGrab = 0;
}

/* Name eines Eintrags ("360 KICKFLIP", "DOPPEL-HEELFLIP", "FS 540", "L}CKE: RUTSCHE") */
static void combo_name(const ComboEntry *e, char *b, int n)
{
    b[0] = 0;
    if (e->gap) { str_cat(b, n, park->gaps[e->trick].name); return; }
    if (e->trick == TR_SPIN) { str_cat(b, n, e->dbl ? "BS " : "FS "); str_num(b, n, e->spin * 180); return; }
    if (e->spin) { str_num(b, n, e->spin * 180); str_cat(b, n, " "); }
    if (e->dbl) str_cat(b, n, "DOPPEL-");
    str_cat(b, n, tricks[e->trick].name);
}

/* beschaeftigt: Flip dreht noch, Grab wird gehalten oder losgelassen -> Landung = Sturz */
static int trickBusy(void)
{
    if (airTrick >= 0 && tricks[airTrick].kind == TK_FLIP) {
        int len = tricks[airTrick].len * (airDouble ? 2 : 1);
        if (airTrickT < len - 3) return 1;
    }
    return airGrab || airGrabRel > 0;
}

static int flipLen(int id) { return tricks[id].len + 4 - skDefs[sk.def].flip / 2; }

static void trick_flip(int id)
{
    airTrick = (short)id;
    airTrickT = 0;
    airDouble = 0;
    airEntry = (short)combo_add(id, tricks[id].pts, 0);
    sk.events |= SE_FLIP;
}

static void trick_grab(int id)
{
    airTrick = (short)id;
    airTrickT = 0;
    airGrab = 1;
    airEntry = (short)combo_add(id, tricks[id].pts, 0);
    combo.held = airEntry;
    combo.heldT = 0;
}

static short grindTrick = TR_GRIND, lipTrick = TR_LIP, manualTrick = TR_MANUAL;
static void trick_start_grind(int dir, int special_)
{
    grindTrick = (short)(special_ ? TR_FUNKEN : TR_GRIND + dir);
    combo_trick(grindTrick, 0);
}
static void trick_start_lip(int dir)
{
    lipTrick = (short)(TR_LIP + lipOfDir[dir]);
    combo_trick(lipTrick, 0);
}
static void trick_start_manual(int nose)
{
    manualTrick = (short)(nose ? TR_NOSEMANUAL : TR_MANUAL);
    sk.state = SS_MANUAL;
    sk.t = 0;
    sk.bal = (rnd(2) ? 1 : -1) * 250;
    sk.balV = 0;
    combo_trick(manualTrick, 0);
}

static void sk_revert(void)
{
    /* auf der Rampe um 180 Grad herumreissen: die Combo laeuft weiter */
    sk.f.x = -sk.f.x; sk.f.y = -sk.f.y; sk.f.z = -sk.f.z;
    combo_add(TR_REVERT, tricks[TR_REVERT].pts, 0);
    sk.landT = 0;
    sk.events |= SE_REVERT;
}

/* ---------------------------------------------------------------- ein Logikschritt (60 je Sekunde) */

static int revertT;                         /* Schritte seit einem Revert (Drehung der Figur) */
static int sk_outside(void);

static void sk_update(void)
{
    int dir = in_dir(), i, st;
    long t;
    sk.events = 0;
    sk.wallHit = 0;
    stepCount++;
    in_track();
    sk.t++;
    if (lastBankT < 1000) lastBankT++;
    if (revertT < 100) revertT++;
    if (special > 0 && !SPECIAL_ON) special -= 2;
    else if (SPECIAL_ON) special -= 1;
    if (special < 0) special = 0;
    if (triBuf) triBuf--;
    if (revBuf) revBuf--;
    if (manBuf) manBuf--;
    if (IN_NEW(B_TRI)) triBuf = 10;
    if (IN_NEW(B_R2)) revBuf = 9;

    st = sk.state;
    if (st == SS_RIDE || st == SS_MANUAL) {
        int steer = IN(B_LEFT) ? -1 : IN(B_RIGHT) ? 1 : 0;
        long spd = sk_speed();
        int rate = spd > CMS(700) ? DEG(2) : DEG(3);
        if (st == SS_MANUAL) steer = 0;            /* im Manual lenkt man mit dem Gewicht nicht */
        if (steer) v_rotate(&sk.f, &sk.u, steer * rate), sk_frame_fix();
        sk.pushing = (char)(st == SS_RIDE && IN(B_UP) && !sk.crouch);
        sk.braking = (char)(st == SS_RIDE && IN(B_DOWN) && !IN(B_UP));
        if (IN(B_X)) { if (!sk.crouch) { sk.crouch = 1; sk.crouchT = 0; } else sk.crouchT++; }
        else if (sk.crouch) { sk_ollie(); goto physics; }
        sk.landT++;
        /* Manual: oben, unten (Nose-Manual: unten, oben) */
        if (st == SS_RIDE && sk.landT > 2) {
            if (in_seq(1, 3, 12)) { in_seq_clear(); trick_start_manual(0); }
            else if (in_seq(3, 1, 12)) { in_seq_clear(); trick_start_manual(1); }
        }
        /* Revert kurz nach der Landung in einer Rampe */
        if (st == SS_RIDE && revBuf && sk.landT < 10 && sk.n.y < 3900 && combo.n) { revBuf = 0; revertT = 0; sk_revert(); }
        /* vom Boden auf eine Schiene (springt selbst hinauf) */
        if (triBuf && (i = sk_find_rail(1, &t)) >= 0 && park->rails[i].kind != RL_COPING) {
            int sp = SPECIAL_ON && in_seq(1, 3, 20);
            triBuf = 0;
            sk.airT = 20;
            combo_air_start();
            sk_grind_start(i, t, dir, sp);
            goto physics;
        }
        if (st == SS_MANUAL) {
            int in = IN(B_UP) ? 1 : IN(B_DOWN) ? -1 : 0;
            combo_hold_tick(manualTrick == TR_KOPFSTAND ? 4 : 1);
            if (manualTrick != TR_KOPFSTAND && SPECIAL_ON && triBuf && in_seq(2, 4, 20)) {
                triBuf = 0; in_seq_clear();
                combo_trick(-1, 0);
                manualTrick = TR_KOPFSTAND;
                combo_trick(TR_KOPFSTAND, 0);
            }
            if (sk_balance(in, sk.t)) { sk_bail(); goto physics; }
            if (spd < CMS(40)) { sk.state = SS_RIDE; combo_trick(-1, 0); sk.landT = 0; }
        } else if (sk.state == SS_RIDE && sk.landT > 16 && combo.n) combo_bank();
    } else if (st == SS_AIR) {
        int want = 0, lvl;
        sk.airT++;
        if (IN(B_LEFT) || IN(B_L1)) want = -spinRate;
        if (IN(B_RIGHT) || IN(B_R1)) want = spinRate;
        sk.spinV += (want - sk.spinV) / 3;
        if (!want && iabs(sk.spinV) < 8) sk.spinV = 0;
        if (sk.spinV) {
            v_rotate(&sk.f, &sk.axis, sk.spinV);
            v_rotate(&sk.u, &sk.axis, sk.spinV);
            sk.spin += sk.spinV;
        }
        /* nach einem schraegen Absprung richtet sich der Skater wieder auf */
        if (!sk.vert && sk.u.y < 4060) {
            V3 up, ax;
            v_set(&up, 0, 4096, 0);
            v_cross(&ax, &sk.u, &up);
            if (v_norm(&ax)) {
                lvl = DEG(3);
                v_rotate(&sk.f, &ax, lvl);
                v_rotate(&sk.u, &ax, lvl);
            }
        }
        sk_frame_fix();
        /* Tricks */
        if (airTrick >= 0) airTrickT++;
        if (airGrabRel > 0) airGrabRel--;
        if (IN_NEW(B_SQUARE)) {
            if (airTrick >= 0 && tricks[airTrick].kind == TK_FLIP && !airDouble && airTrickT < flipLen(airTrick) * 2 / 3 && airTrick != TR_SPIRAL) {
                ComboEntry *e = &combo.e[airEntry];
                airDouble = 1;
                combo.base += e->pts;
                e->pts *= 2;
                e->dbl = 1;
            } else if (!trickBusy()) {
                if (SPECIAL_ON && in_seq(2, 3, 20)) { in_seq_clear(); trick_flip(TR_SPIRAL); }
                else trick_flip(TR_FLIP + dir);
            }
        }
        if (IN_NEW(B_CIRCLE) && !trickBusy()) {
            if (SPECIAL_ON && in_seq(4, 3, 20)) { in_seq_clear(); trick_grab(TR_SCHWALBE); }
            else trick_grab(TR_GRAB + dir);
        }
        if (airGrab) {
            combo_hold_tick(airTrick == TR_SCHWALBE ? 6 : 2);
            if (!IN(B_CIRCLE)) { airGrab = 0; airGrabRel = 6; combo.held = -1; }
        }
        /* Dreieck: Grind auf Rohr oder Kante, an der Beckenkante ohne Fahrt ein Lip-Trick */
        if (triBuf && (i = sk_find_rail(0, &t)) >= 0 && !trickBusy()) {
            long along = iabs(dot12(&sk.v, &rails[i].dir));
            int sp = SPECIAL_ON && in_seq(1, 3, 20);
            triBuf = 0;
            if (park->rails[i].kind == RL_COPING && sk.vert && along < CMS(160)) sk_lip_start(i, t, dir);
            else if (along >= CMS(70)) { combo_air_end(1); sk_grind_start(i, t, dir, sp); }
            goto physics;
        }
        if (in_seq(1, 3, 12)) { manBuf = 12; manBufNose = 0; }
        if (in_seq(3, 1, 12)) { manBuf = 12; manBufNose = 1; }
    } else if (st == SS_GRIND) {
        int in = IN(B_LEFT) ? -1 : IN(B_RIGHT) ? 1 : 0;
        combo_hold_tick(grindTrick == TR_FUNKEN ? 6 : 2);
        if (grindTrick == TR_FUNKEN || (sk.t & 7) == 0) sk.events |= SE_SPARK;
        if (IN_NEW(B_X)) { sk_grind_leave(1); goto physics; }
        if (sk_balance(in, sk.t)) {
            /* zur Seite vom Rohr */
            V3 side;
            v_cross(&side, &rails[sk.rail].dir, &sk.u);
            v_norm(&side);
            sk.state = SS_AIR;
            sk.v.x += (side.x * CMS(sk.bal > 0 ? 120 : -120)) >> 12;
            sk.v.z += (side.z * CMS(sk.bal > 0 ? 120 : -120)) >> 12;
            sk_bail();
            goto physics;
        }
    } else if (st == SS_LIP) {
        int in = IN(B_UP) ? 1 : IN(B_DOWN) ? -1 : 0;
        combo_hold_tick(3);
        if (IN_NEW(B_X) || sk.t > 160) sk_lip_leave();
        else if (sk_balance(in, sk.t * 2)) { sk_lip_leave(); sk_bail(); }
    } else if (st == SS_BAIL) {
        if (sk.t > 96 && sk.grounded && sk_speed() < CMS(80) && sk.n.y > 3000) {
            V3 fl = sk.f;
            fl.y = 0;
            if (!v_norm(&fl)) v_set(&fl, 0, 0, 4096);
            sk.state = SS_RIDE;
            sk.t = 0;
            v_set(&sk.v, 0, 0, 0);
            sk.u = sk.n;
            sk.f = fl;
            sk_frame_fix();
            sk.landT = 100;
        }
    }

physics:
    for (i = 0; i < 2; i++) {
        switch (sk.state) {
        case SS_RIDE: case SS_MANUAL: sk_sub_ground(); break;
        case SS_AIR: sk_sub_air(); break;
        case SS_GRIND: sk_sub_grind(); break;
        case SS_BAIL: if (sk.grounded) sk_sub_ground(); else sk_sub_air(); break;
        default: break;
        }
    }
    /* gerade gelandet: Manual aus dem Puffer, Revert aus dem Puffer */
    if (st == SS_AIR && sk.state == SS_RIDE) {
        if (manBuf) { manBuf = 0; trick_start_manual(manBufNose); }
        else if (revBuf && sk.n.y < 3900 && combo.n) { revBuf = 0; revertT = 0; sk_revert(); }
    }
    if (sk_outside()) {
        /* aus dem Park gefallen (oder irgendwo festgeklemmt): zurueck zum Start */
        combo_bail();
        sk_place(park->spawnX, 0, park->spawnZ, park->spawnYaw);
    }
}

static int sk_outside(void)
{
    return sk.p.x < CM(20) || sk.p.z < CM(20) || sk.p.x > CM(park->w - 20) || sk.p.z > CM(park->d - 20) || sk.p.y < -CM(600);
}

/* ================================================================== Runde, Ziele, Luecken */

#define SESSION_STEPS (120 * 60)            /* zwei Minuten */
#define MAX_ITEMS 24

/* Spielstand auf der Memory Card */
typedef struct {
    char   magic[4];                        /* "BRT1" */
    u_char skater, music, sfx, cam;
    u_short goals[PARK_COUNT];              /* geschaffte Ziele je Park (Bits) */
    u_long gaps[PARK_COUNT];                /* gefundene Luecken je Park (Bits) */
    long   best[PARK_COUNT], bestCombo[PARK_COUNT];
    u_char stickers, pad[3];
} Save;
static Save save;

static int  sessT, sessFree, sessOver;      /* Schritte der Runde, Freies Fahren, Zeit um */
static u_char itemGot[MAX_ITEMS];
static int  lettersGot;                     /* Bits 0..4 = B R E T T */
static int  collectGot[4];
static u_long gapsGot, airOver;
static u_short goalsRun;                    /* in dieser Runde geschafft */
static int  goalMsg = -1, goalMsgT;         /* Anzeige "ZIEL GESCHAFFT" */
static int  gapMsg = -1, gapMsgT, gapMsgNew;
static int  itemEvent;                      /* 1 Buchstabe, 2 Aufkleber, 3 Sammelding (fuer Geraeusche) */
static int  itemEventIdx;
static int  gapEvent, goalEvent;           /* in diesem Schritt: Luecke gewertet, Ziel neu geschafft */

static int bits(u_long v) { int n = 0; while (v) { n += (int)(v & 1); v >>= 1; } return n; }
static int goals_done(int p) { return bits(save.goals[p]); }
static int goals_total(void) { int p, n = 0; for (p = 0; p < PARK_COUNT; p++) n += goals_done(p); return n; }
/* Park p ist frei: Gueterbahnhof ab 4 Zielen, Marktplatz ab 10 */
static const u_char parkNeed[3] = { 0, 4, 10 };
static int park_open(int p) { return p < 3 ? goals_total() >= parkNeed[p] : 1; }
static int skater_open(int s) { return s < 2 || save.stickers == (1 << PARK_COUNT) - 1; }

static void session_start(int freeRide)
{
    int i;
    sessT = 0;
    sessFree = freeRide;
    sessOver = 0;
    sessScore = 0;
    bestCombo = 0;
    lastBank = 0;
    lastBankT = 1000;
    special = 0;
    for (i = 0; i < MAX_ITEMS; i++) itemGot[i] = 0;
    lettersGot = 0;
    for (i = 0; i < 4; i++) collectGot[i] = 0;
    gapsGot = gapCombo = airOver = 0;
    goalsRun = 0;
    goalMsg = gapMsg = -1;
    combo.n = 0; combo.base = 0; combo.held = -1; combo.airFirst = -1;
    /* der Aufkleber bleibt weg, wenn er schon gefunden ist */
    for (i = 0; i < park->nitems && i < MAX_ITEMS; i++)
        if (park->items[i].kind == IT_STICKER && (save.stickers & (1 << parkNo))) itemGot[i] = 1;
}

static void goal_done(int g)
{
    int bit = 1 << g;
    if (goalsRun & bit) return;
    goalsRun |= (u_short)bit;
    if (save.goals[parkNo] & bit) return;        /* frueher schon geschafft */
    save.goals[parkNo] |= (u_short)bit;
    goalMsg = g;
    goalMsgT = 0;
    goalEvent = 1;
}

static void goals_check(void)
{
    int g;
    for (g = 0; g < park->ngoals; g++) {
        const SkGoal *q = &park->goals[g];
        int ok = 0;
        switch (q->type) {
        case G_SCORE:   ok = sessScore >= q->value; break;
        case G_LETTERS: ok = lettersGot == 31; break;
        case G_STICKER: ok = (save.stickers >> parkNo) & 1; break;
        case G_GAP:     ok = (gapsGot >> q->arg) & 1; break;
        case G_COLLECT: ok = collectGot[q->arg & 3] >= q->value; break;
        case G_GAPS:    ok = bits(save.gaps[parkNo]) >= q->value; break;
        default: break;
        }
        if (ok) goal_done(g);
    }
}

static void goal_combo_banked(long total)
{
    int g;
    for (g = 0; g < park->ngoals; g++)
        if (park->goals[g].type == G_COMBO && total >= park->goals[g].value) goal_done(g);
    gapCombo = 0;
}

/* ---------------------------------------------------------------- Luecken */

static int in_rect_m(const short *r, long x, long z, int m)
{
    x >>= FX; z >>= FX;
    return x >= r[0] - m && x <= r[2] + m && z >= r[1] - m && z <= r[3] + m;
}
#define in_rect(r, x, z) in_rect_m(r, x, z, 0)
/* abgesprungen wird oft knapp hinter der Kante */
#define in_take(r) in_rect_m(r, sk.takeX, sk.takeZ, 40)

static void gap_award(int g)
{
    u_long bit = 1UL << g;
    if (gapCombo & bit) return;
    gapCombo |= bit;
    gapsGot |= bit;
    if (park->gaps[g].pts > 0) combo_add(g, park->gaps[g].pts, 1);
    gapMsgNew = !(save.gaps[parkNo] & bit);
    save.gaps[parkNo] |= bit;
    if (!park->gaps[g].hidden) { gapMsg = g; gapMsgT = 0; gapEvent = 1; }
}

static void gap_takeoff(void) { airOver = 0; }

static void gap_air_tick(void)
{
    int g;
    for (g = 0; g < park->ngaps; g++) {
        const SkGap *q = &park->gaps[g];
        if (q->type == GAP_OVER && in_rect(q->A, sk.p.x, sk.p.z) && sk.p.y > CM(q->a * 10)) airOver |= 1UL << g;
    }
}

static void gap_land(int ok)
{
    int g;
    if (!ok) return;
    for (g = 0; g < park->ngaps; g++) {
        const SkGap *q = &park->gaps[g];
        switch (q->type) {
        case GAP_AIR:
            if (in_take(q->A) && in_rect(q->B, sk.p.x, sk.p.z)) gap_award(g);
            break;
        case GAP_OVER:
            if ((airOver >> g) & 1) gap_award(g);
            break;
        case GAP_SPIN:
            if (in_take(q->A) && iabs(sk.spin) >= q->a * 1024 - 300) gap_award(g);
            break;
        default: break;
        }
    }
    airOver = 0;
}

static void gap_grind_end(void)
{
    int g, grp = sk.rail >= 0 ? park->rails[sk.rail].group : 0;
    for (g = 0; g < park->ngaps; g++) {
        const SkGap *q = &park->gaps[g];
        if (q->type == GAP_GRIND && grp && q->a == grp && sk.grindDist >= CM(q->b * 10)) gap_award(g);
    }
}

static void gap_rail_start(int from, int to)
{
    int g, a = park->rails[from].group, b = park->rails[to].group;
    for (g = 0; g < park->ngaps; g++) {
        const SkGap *q = &park->gaps[g];
        if (q->type == GAP_RAILS && q->a == a && q->b == b) gap_award(g);
    }
}

/* ---------------------------------------------------------------- Dinge einsammeln */

static void items_tick(void)
{
    int i;
    long cx = sk.p.x + ((sk.u.x * CM(70)) >> 12), cy = sk.p.y + ((sk.u.y * CM(70)) >> 12), cz = sk.p.z + ((sk.u.z * CM(70)) >> 12);
    itemEvent = 0;
    for (i = 0; i < park->nitems && i < MAX_ITEMS; i++) {
        const SkItem *it = &park->items[i];
        long dx, dy, dz;
        if (itemGot[i]) continue;
        dx = (cx >> FX) - it->x; dy = (cy >> FX) - it->y; dz = (cz >> FX) - it->z;
        if (iabs(dx) > 90 || iabs(dy) > 110 || iabs(dz) > 90) continue;
        if (dx * dx + dz * dz + (dy * dy >> 1) > 80 * 80) continue;
        itemGot[i] = 1;
        itemEventIdx = i;
        if (it->kind == IT_LETTER) { lettersGot |= 1 << it->group; itemEvent = 1; }
        else if (it->kind == IT_STICKER) { save.stickers |= (u_char)(1 << parkNo); itemEvent = 2; }
        else { collectGot[it->group & 3]++; itemEvent = 3; }
    }
}

/* ein Logikschritt der Runde: Skater, Luecken, Dinge, Ziele, Zeit */
static void session_step(void)
{
    int st0 = sk.state;
    short rail0 = sk.rail;
    gapEvent = goalEvent = 0;
    sk_update();
    if (sk.state == SS_AIR) gap_air_tick();
    if (st0 == SS_GRIND && sk.state != SS_GRIND && sk.state != SS_BAIL) gap_grind_end();
    if (sk.state == SS_GRIND && (st0 != SS_GRIND || sk.rail != rail0)) {
        if (st0 == SS_AIR) gap_land(1);
        if (sk.railGap >= 0 && sk.railGap != sk.rail) gap_rail_start(sk.railGap, sk.rail);
        sk.railGap = -1;
    }
    if (sk.state == SS_BAIL || combo.n == 0) gapCombo = 0;
    items_tick();
    goals_check();
    if (goalMsg >= 0 && ++goalMsgT > 200) goalMsg = -1;
    if (gapMsg >= 0 && ++gapMsgT > 90) gapMsg = -1;
    if (!sessFree && !sessOver) {
        if (sessT < SESSION_STEPS) sessT++;
        /* die letzte Combo darf noch landen */
        else if (sk.state == SS_RIDE && combo.n == 0) sessOver = 1;
        else if (sk.state == SS_BAIL) sessOver = 1;
    }
}

/* ================================================================ 06 Welt: Meshes aus den Bauteilen */
/*
 * Beim Laden eines Parks entstehen aus seinen Bauteilen Meshes in Kacheln von 8 x 8 m
 * (was nicht im Bild ist, faellt als Ganzes weg). Boden und Deckel bestehen aus Texturkacheln
 * von 2 x 2 m, Banks, Rundungen von Quarterpipes und Ecken aus Streifen, dazu Waende, Treppen,
 * Copings und Gelaender als Rohre. Das Sonnenlicht ist in die Eckfarben eingebacken: Flaechen
 * zur Sonne hell, abgewandte im Licht des Himmels, und wo ein Strahl zur Sonne an einem
 * Bauteil haengen bleibt, liegt Schatten.
 * Jede Kachel hat zwei Meshes: die befahrbaren Flaechen werden nach ihrem hintersten Punkt
 * einsortiert (der Skater steht immer davor), Waende und Rohre nach ihrer Mitte.
 */

#define TILE     200                /* eine Texturkachel deckt 2 x 2 m                   */
#define CHUNK    800                /* Mesh-Kachel 8 x 8 m                               */
#define CHMAX    8                  /* Parks bis 64 x 64 m                               */
#define WPOOLV   9600
#define WPOOLF   6800
#define VHASH    2048
#define ARC_N    4                  /* Streifen einer Viertelrundung                     */

enum { WL_RIDE, WL_WALL };         /* Schicht einer Flaeche */

typedef struct { Mesh m[2]; long cx, cz; u_char used; } WChunk;
static WChunk wch[CHMAX][CHMAX];
static int    wchW, wchD;
static SVECTOR wV[WPOOLV];
static PsmFace wF[WPOOLF];
static int    wnV, wnF, wOverflow;
static GfxTexture atlasTex;
static Mesh   propMesh[PR_COUNT];

typedef struct { long x, y, z; } WP;            /* Weltpunkt in cm, y nach oben */

static long     bx0, bz0, bx1, bz1, bcx, bcz;  /* Kachel im Bau */
static int      bnV, bnF, bLayer;
static SVECTOR *bV;
static PsmFace *bF;
static short    vHash[VHASH];
static signed char vShadow[R3D_MAX_VERTS];
static V3       sunDir;                         /* zur Sonne (4096 = 1) */

/* mittlere Farbe jeder Atlas-Zelle (fuer die einfarbige Stufe in der Ferne) */
static const u_char matAvg[MAT_COUNT][3] = {
    { 150, 148, 142 }, { 176, 144, 102 }, { 134, 184, 202 }, { 115, 161, 188 },
    { 211, 212, 206 }, {  86,  86,  90 }, {  92, 143,  55 }, { 171, 123,  76 },
    { 122, 113,  99 }, { 108,  99,  88 }, { 165, 106,  85 }, { 198, 186, 160 },
    { 147, 155, 162 }, { 144, 139, 134 }, { 187, 173, 152 }, { 177, 170, 157 },
};

static long fdiv(long a, long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* ---------------------------------------------------------------- Hoehen fuer Schatten */

static int qp_height_d(int i, long d)
{
    const SkPiece *k = &park->pieces[i];
    long R = k->r;
    if (d <= 0) return k->y0;
    if (d >= pcDmax[i]) return k->y1;
    return k->y0 + (int)(R - isqrt(R * R - d * d));
}

static int piece_top(int i, long x, long z)
{
    const SkPiece *k = &park->pieces[i];
    long d;
    switch (k->kind) {
    case PK_BOX:  return k->y1;
    case PK_BANK: return bank_height(k, CM(x), CM(z));
    case PK_QP:
        switch (k->dir) {
        case 0: d = z - k->z0; break;
        case 1: d = x - k->x0; break;
        case 2: d = k->z1 - z; break;
        default: d = k->x1 - x; break;
        }
        return qp_height_d(i, d);
    default:
        d = isqrt((x - k->cx) * (x - k->cx) + (z - k->cz) * (z - k->cz));
        return qp_height_d(i, d);
    }
}

/* hoechste feste Oberflaeche bei (x, z) in cm */
static int solid_top(long x, long z)
{
    int c, j, best = -1000;
    if (x < 0 || z < 0 || x >= park->w || z >= park->d) return -1000;
    c = cell_of(CM(z), gridD) * gridW + cell_of(CM(x), gridW);
    for (j = cellFirst[c]; j < cellFirst[c + 1]; j++) {
        int i = cellList[j], h;
        const SkPiece *k = &park->pieces[i];
        if (x < k->x0 || x > k->x1 || z < k->z0 || z > k->z1) continue;
        h = piece_top(i, x, z);
        if (h > best) best = h;
    }
    return best;
}

/* Strahl vom Punkt zur Sonne: bleibt er an einem Bauteil haengen? */
static int in_shadow(long x, long y, long z)
{
    static const short T[8] = { 20, 45, 80, 130, 200, 290, 400, 540 };
    int i;
    for (i = 0; i < 8; i++) {
        long t = T[i];
        long qx = x + ((sunDir.x * t) >> 12), qy = y + ((sunDir.y * t) >> 12), qz = z + ((sunDir.z * t) >> 12);
        if (solid_top(qx, qz) > qy + 2) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- Flaechen ausgeben */

static int wvert(const WP *p)
{
    long x = p->x - bcx, y = -p->y, z = p->z - bcz;
    u_long h = ((u_long)(x * 73) ^ (u_long)(y * 151) ^ (u_long)(z * 199)) & (VHASH - 1);
    while (vHash[h] >= 0) {
        SVECTOR *v = &bV[vHash[h]];
        if (v->vx == x && v->vy == y && v->vz == z) return vHash[h];
        h = (h + 1) & (VHASH - 1);
    }
    if (bnV >= R3D_MAX_VERTS || wnV + bnV >= WPOOLV) { wOverflow = 1; return -1; }
    bV[bnV].vx = (short)x; bV[bnV].vy = (short)y; bV[bnV].vz = (short)z; bV[bnV].pad = 0;
    vShadow[bnV] = -1;
    vHash[h] = (short)bnV;
    return bnV++;
}

/* Licht einer Ecke: Himmel je nach Neigung, Sonne je nach Winkel und Schatten, dark = Winkel unten */
static void wcolor(PsmFace *f, int c, int vi, const WP *p, const V3 *n, int dark)
{
    long nl = dot12(n, &sunDir), amb = 2500 + (n->y * 1100 >> 12);
    int ch, col[3];
    if (nl > 0) {
        if (vShadow[vi] < 0) vShadow[vi] = (signed char)in_shadow(p->x, p->y, p->z);
        if (vShadow[vi]) nl = 0;
    } else nl = 0;
    for (ch = 0; ch < 3; ch++) {
        long v = (((long)park->shade[ch] * amb >> 12) * 118 >> 8) + (((long)park->sun[ch] * nl >> 12) * 104 >> 8);
        if (dark) v = v * 3 / 4;
        col[ch] = clampi((int)v, 0, 255);
    }
    mesh_face_color(f, c, (u_char)col[0], (u_char)col[1], (u_char)col[2]);
}

/* Viereck (nq = 4: oben links, oben rechts, unten links, unten rechts) oder Dreieck (nq = 3) aus
   Weltpunkten. n = Normale zur sichtbaren Seite; stimmt die Reihenfolge nicht, wird gespiegelt.
   cn = Normale je Ecke fuers Licht (0: n), uv in Texeln der Zelle (0..63), dark: Bits je Ecke */
static void wface(const WP *q, int nq, const V3 *n, const V3 *cn, int mat, const u_char (*uv)[2], int dark, int layer)
{
    int o[4] = { 0, 1, 2, 3 }, vi[4], i;
    long mx = 0, mz = 0;
    PsmFace *f;
    if (layer != bLayer) return;
    for (i = 0; i < nq; i++) { mx += q[i].x; mz += q[i].z; }
    mx /= nq; mz /= nq;
    if (mx < bx0 || mx >= bx1 || mz < bz0 || mz >= bz1) return;
    {
        /* Bildschirmreihenfolge pruefen (y nach unten): (BL - TL) x (TR - TL) zeigt zum Betrachter */
        long ax = q[2].x - q[0].x, ay = q[0].y - q[2].y, az = q[2].z - q[0].z;
        long bx = q[1].x - q[0].x, by = q[0].y - q[1].y, bz = q[1].z - q[0].z;
        i64 cx = (i64)ay * bz - (i64)az * by, cy = (i64)az * bx - (i64)ax * bz, cz = (i64)ax * by - (i64)ay * bx;
        i64 d = cx * n->x - cy * n->y + cz * n->z;
        if (d == 0 && nq == 4) {       /* oberes Dreieck zusammengefallen: mit dem unteren pruefen */
            ax = q[2].x - q[3].x; ay = q[3].y - q[2].y; az = q[2].z - q[3].z;
            bx = q[1].x - q[3].x; by = q[3].y - q[1].y; bz = q[1].z - q[3].z;
            cx = (i64)ay * bz - (i64)az * by; cy = (i64)az * bx - (i64)ax * bz; cz = (i64)ax * by - (i64)ay * bx;
            d = -(cx * n->x - cy * n->y + cz * n->z);
        }
        if (d < 0) {
            if (nq == 4) { o[0] = 1; o[1] = 0; o[2] = 3; o[3] = 2; }
            else { o[1] = 2; o[2] = 1; }
        }
    }
    if (bnF >= 1400 || wnF + bnF >= WPOOLF) { wOverflow = 1; return; }
    for (i = 0; i < nq; i++) if ((vi[i] = wvert(&q[o[i]])) < 0) return;
    f = &bF[bnF++];
    if (nq == 4) mesh_quad(f, vi[0], vi[1], vi[2], vi[3], 128, 128, 128);
    else mesh_tri(f, vi[0], vi[1], vi[2], 128, 128, 128);
    for (i = 0; i < nq; i++) wcolor(f, i, vi[i], &q[o[i]], cn ? &cn[o[i]] : n, (dark >> o[i]) & 1);
    {
        int u0 = (mat & 3) * 64, v0 = (mat >> 2) * 64;
        const u_char *a = uv[o[0]], *b = uv[o[1]], *c = uv[o[2]], *d = uv[nq == 4 ? o[3] : o[0]];
        mesh_face_uv(f, u0 + a[0], v0 + a[1], u0 + b[0], v0 + b[1], u0 + c[0], v0 + c[1], u0 + d[0], v0 + d[1],
                     matAvg[mat][0], matAvg[mat][1], matAvg[mat][2]);
    }
}

static void wp_set(WP *p, long x, long y, long z) { p->x = x; p->y = y; p->z = z; }
static int  tex_of(long a, long t0) { return clampi((int)((a - t0) * 63 / TILE), 0, 63); }

/* ---------------------------------------------------------------- Bauformen */

/* Flaeche von oben (oder unten, n.y < 0) in 2-m-Kacheln, Hoehe je Punkt ueber hf */
typedef int (*HeightFn)(int i, long x, long z);
static int flat_h;
static int h_flat(int i, long x, long z) { (void)i; (void)x; (void)z; return flat_h; }
static int h_bank(int i, long x, long z) { return bank_height(&park->pieces[i], CM(x), CM(z)); }

/* steht auf der Bodenkachel ein Bauteil, das sie ganz verdeckt? */
static int ground_hidden(long x0, long z0, long x1, long z1, int y)
{
    int c = cell_of(CM((z0 + z1) / 2), gridD) * gridW + cell_of(CM((x0 + x1) / 2), gridW), j;
    for (j = cellFirst[c]; j < cellFirst[c + 1]; j++) {
        const SkPiece *k = &park->pieces[cellList[j]];
        if (k->flags & (PF_GROUND | PF_NOTOP)) continue;
        if (k->y0 > y || k->y1 <= y) continue;
        if (k->x0 <= x0 && k->x1 >= x1 && k->z0 <= z0 && k->z1 >= z1) return 1;
    }
    return 0;
}

static void w_top(int pi, long x0, long z0, long x1, long z1, HeightFn hf, const V3 *n, int mat, int layer, int isGround)
{
    long tx, tz, xs = x0 > bx0 ? x0 : bx0, xe = x1 < bx1 ? x1 : bx1, zs = z0 > bz0 ? z0 : bz0, ze = z1 < bz1 ? z1 : bz1;
    if (xs >= xe || zs >= ze || layer != bLayer) return;
    for (tz = fdiv(zs, TILE) * TILE; tz < ze; tz += TILE)
        for (tx = fdiv(xs, TILE) * TILE; tx < xe; tx += TILE) {
            long a0 = tx > x0 ? tx : x0, a1 = tx + TILE < x1 ? tx + TILE : x1;
            long c0 = tz > z0 ? tz : z0, c1 = tz + TILE < z1 ? tz + TILE : z1;
            WP q[4];
            u_char uv[4][2];
            if (a0 >= a1 || c0 >= c1) continue;
            if (isGround && ground_hidden(a0, c0, a1, c1, flat_h)) continue;
            wp_set(&q[0], a0, hf(pi, a0, c1), c1); wp_set(&q[1], a1, hf(pi, a1, c1), c1);
            wp_set(&q[2], a0, hf(pi, a0, c0), c0); wp_set(&q[3], a1, hf(pi, a1, c0), c0);
            uv[0][0] = uv[2][0] = (u_char)tex_of(a0, tx); uv[1][0] = uv[3][0] = (u_char)tex_of(a1, tx);
            uv[0][1] = uv[1][1] = (u_char)(63 - tex_of(c1, tz)); uv[2][1] = uv[3][1] = (u_char)(63 - tex_of(c0, tz));
            wface(q, 4, n, 0, mat, (const u_char (*)[2])uv, 0, layer);
        }
}

/* senkrechte Wand von A nach B (achsparallel), unten ylo, oben tA bei A und tB bei B,
   in Kacheln von 2 m; die unterste Reihe ist an Boden-Winkeln etwas dunkler */
static void w_wall(long ax, long az, long bx, long bz, long ylo, long tA, long tB, const V3 *n, int mat, int layer)
{
    int alongX = az == bz;
    long s0 = alongX ? ax : az, s1 = alongX ? bx : bz, fixed = alongX ? az : ax, ts, lo, hi;
    if (layer != bLayer) return;
    if (s0 > s1) { long t = s0; s0 = s1; s1 = t; t = tA; tA = tB; tB = t; }
    /* nur, was in dieser Kachel liegen kann */
    if (alongX ? (fixed < bz0 - 1 || fixed > bz1 + 1) : (fixed < bx0 - 1 || fixed > bx1 + 1)) return;
    lo = alongX ? bx0 : bz0; hi = alongX ? bx1 : bz1;
    for (ts = fdiv(s0 > lo ? s0 : lo, TILE) * TILE; ts < s1 && ts < hi; ts += TILE) {
        long c0 = ts > s0 ? ts : s0, c1 = ts + TILE < s1 ? ts + TILE : s1;
        long hA = tA + (tB - tA) * (c0 - s0) / (s1 - s0), hB = tA + (tB - tA) * (c1 - s0) / (s1 - s0);
        long top = hA > hB ? hA : hB, r0, r1;
        if (c0 >= c1) continue;
        for (r0 = ylo; r0 < top; r0 = r1) {
            WP q[4];
            u_char uv[4][2];
            long ya, yb;
            r1 = (fdiv(r0, TILE) + 1) * TILE;
            ya = hA < r1 ? hA : r1; yb = hB < r1 ? hB : r1;
            if (ya < r0) ya = r0;
            if (yb < r0) yb = r0;
            if (alongX) {
                wp_set(&q[0], c0, ya, fixed); wp_set(&q[1], c1, yb, fixed);
                wp_set(&q[2], c0, r0, fixed); wp_set(&q[3], c1, r0, fixed);
            } else {
                wp_set(&q[0], fixed, ya, c0); wp_set(&q[1], fixed, yb, c1);
                wp_set(&q[2], fixed, r0, c0); wp_set(&q[3], fixed, r0, c1);
            }
            uv[0][0] = uv[2][0] = (u_char)tex_of(c0, ts); uv[1][0] = uv[3][0] = (u_char)tex_of(c1, ts);
            uv[0][1] = (u_char)clampi((int)((r1 - ya) * 63 / TILE), 0, 63);
            uv[1][1] = (u_char)clampi((int)((r1 - yb) * 63 / TILE), 0, 63);
            uv[2][1] = uv[3][1] = (u_char)clampi((int)((r1 - r0) * 63 / TILE), 0, 63);
            wface(q, 4, n, 0, mat, (const u_char (*)[2])uv, r0 == ylo && ylo <= 0 ? 12 : 0, layer);
        }
    }
}

static void n_side(V3 *n, int s) { v_set(n, dirX[s] * 4096, 0, dirZ[s] * 4096); }

/* Seite s (0 N, 1 O, 2 S, 3 W) eines Rechtecks als Punkte A, B */
static void rect_side(const SkPiece *k, int s, long *ax, long *az, long *bx, long *bz)
{
    switch (s) {
    case 0: *ax = k->x0; *az = k->z1; *bx = k->x1; *bz = k->z1; break;
    case 1: *ax = k->x1; *az = k->z0; *bx = k->x1; *bz = k->z1; break;
    case 2: *ax = k->x0; *az = k->z0; *bx = k->x1; *bz = k->z0; break;
    default: *ax = k->x0; *az = k->z0; *bx = k->x0; *bz = k->z1; break;
    }
}

static void build_box(int i)
{
    const SkPiece *k = &park->pieces[i];
    V3 up, n;
    int s;
    v_set(&up, 0, 4096, 0);
    flat_h = k->y1;
    if (k->flags & PF_GROUND) { w_top(i, k->x0, k->z0, k->x1, k->z1, h_flat, &up, k->top, WL_RIDE, 1); return; }
    w_top(i, k->x0, k->z0, k->x1, k->z1, h_flat, &up, k->top, WL_RIDE, 0);
    for (s = 0; s < 4; s++) {
        long ax, az, bx, bz;
        if (k->flags & (1 << s)) continue;
        rect_side(k, s, &ax, &az, &bx, &bz);
        n_side(&n, s);
        w_wall(ax, az, bx, bz, k->y0, k->y1, k->y1, &n, k->side, WL_WALL);
    }
    if (k->y0 > 0) {                                  /* schwebt (Sprungbrett): Unterseite */
        v_set(&n, 0, -4096, 0);
        flat_h = k->y0;
        w_top(i, k->x0, k->z0, k->x1, k->z1, h_flat, &n, k->side, WL_WALL, 0);
    }
}

/* Laenge der Bank in Steigrichtung und Lage eines Punkts darauf */
static long bank_len(const SkPiece *k) { return (k->dir & 1) ? k->x1 - k->x0 : k->z1 - k->z0; }

/* Punkt auf der Bank: t = Abstand von der niedrigen Kante, a = quer dazu (Weltkoordinate) */
static void bank_point(const SkPiece *k, long t, long a, long y, WP *p)
{
    switch (k->dir) {
    case 0: wp_set(p, a, y, k->z0 + t); break;
    case 1: wp_set(p, k->x0 + t, y, a); break;
    case 2: wp_set(p, a, y, k->z1 - t); break;
    default: wp_set(p, k->x1 - t, y, a); break;
    }
}

static void build_bank(int i)
{
    const SkPiece *k = &park->pieces[i];
    long len = bank_len(k), dy = k->y1 - k->y0;
    int back = k->dir, front = (k->dir + 2) & 3, s;
    V3 n;
    if (k->flags & PF_STEPS) {
        /* Treppe: Stufen, deren Kanten auf der schiefen Ebene liegen, auf der der Skater faehrt */
        int st, ns = k->r > 0 ? k->r : 4;
        long a0 = (k->dir & 1) ? k->z0 : k->x0, a1 = (k->dir & 1) ? k->z1 : k->x1;
        V3 up, rn;
        v_set(&up, 0, 4096, 0);
        v_set(&rn, -dirX[k->dir] * 4096, 0, -dirZ[k->dir] * 4096);
        for (st = 1; st <= ns; st++) {
            long t = len * st / ns, t1 = len * (st + 1) / ns, ylo = k->y0 + dy * (st - 1) / ns, yhi = k->y0 + dy * st / ns;
            long ta;
            for (ta = fdiv(a0, TILE) * TILE; ta < a1; ta += TILE) {
                long c0 = ta > a0 ? ta : a0, c1 = ta + TILE < a1 ? ta + TILE : a1;
                WP q[4];
                u_char uv[4][2] = { { 0, 0 }, { 63, 0 }, { 0, 12 }, { 63, 12 } };
                uv[0][0] = uv[2][0] = (u_char)tex_of(c0, ta); uv[1][0] = uv[3][0] = (u_char)tex_of(c1, ta);
                /* Setzstufe */
                bank_point(k, t, c0, yhi, &q[0]); bank_point(k, t, c1, yhi, &q[1]);
                bank_point(k, t, c0, ylo, &q[2]); bank_point(k, t, c1, ylo, &q[3]);
                wface(q, 4, &rn, 0, k->side, (const u_char (*)[2])uv, 12, WL_RIDE);
                /* Trittflaeche */
                if (st < ns) {
                    uv[2][1] = uv[3][1] = (u_char)clampi((int)((t1 - t) * 63 / TILE), 4, 63);
                    bank_point(k, t1, c0, yhi, &q[0]); bank_point(k, t1, c1, yhi, &q[1]);
                    bank_point(k, t, c0, yhi, &q[2]); bank_point(k, t, c1, yhi, &q[3]);
                    wface(q, 4, &up, 0, k->top, (const u_char (*)[2])uv, 0, WL_RIDE);
                }
            }
        }
        /* Seiten als Treppenprofil */
        for (s = 0; s < 4; s++) {
            long ax, az, bx, bz;
            if (s == back || s == front || (k->flags & (1 << s))) continue;
            rect_side(k, s, &ax, &az, &bx, &bz);
            n_side(&n, s);
            for (st = 0; st < ns; st++) {
                long t0 = len * st / ns, t1 = len * (st + 1) / ns, h = k->y0 + dy * st / ns;
                WP p0, p1;
                bank_point(k, t0, (k->dir & 1) ? az : ax, 0, &p0);
                bank_point(k, t1, (k->dir & 1) ? az : ax, 0, &p1);
                if (h > 0) w_wall(p0.x, p0.z, p1.x, p1.z, 0, h, h, &n, k->side, WL_WALL);
            }
        }
    } else {
        /* schiefe Ebene */
        v_set(&n, -dirX[k->dir] * dy * 4096 / len, 4096, -dirZ[k->dir] * dy * 4096 / len);
        v_norm(&n);
        w_top(i, k->x0, k->z0, k->x1, k->z1, h_bank, &n, k->top, WL_RIDE, 0);
        for (s = 0; s < 4; s++) {
            long ax, az, bx, bz;
            if (s == back || s == front || (k->flags & (1 << s))) continue;
            rect_side(k, s, &ax, &az, &bx, &bz);
            n_side(&n, s);
            w_wall(ax, az, bx, bz, 0, bank_height(k, CM(ax), CM(az)), bank_height(k, CM(bx), CM(bz)), &n, k->side, WL_WALL);
        }
    }
    /* hohe Kante hinten, niedrige vorne (wenn sie ueber dem Boden liegt) */
    if (!(k->flags & (1 << back))) {
        long ax, az, bx, bz;
        rect_side(k, back, &ax, &az, &bx, &bz);
        n_side(&n, back);
        w_wall(ax, az, bx, bz, 0, k->y1, k->y1, &n, k->side, WL_WALL);
    }
    if (k->y0 > 0 && !(k->flags & (1 << front))) {
        long ax, az, bx, bz;
        rect_side(k, front, &ax, &az, &bx, &bz);
        n_side(&n, front);
        w_wall(ax, az, bx, bz, 0, k->y0, k->y0, &n, k->side, WL_WALL);
    }
}

/* Ringe einer Rundung mit Radius R bis Winkel amax: Abstand d und Hoehe y je Ring, dazu die
   Bogenlaenge; liefert die Zahl der Ringe - 1 */
static int arc_rings(long R, long H, long *d, long *y, long *s, long *ny, long *nd)
{
    int n, j;
    long amax;
    if (H >= R) amax = 1024;
    else amax = r3d_atan2((int)isqrt(R * R - (R - H) * (R - H)), (int)(R - H));
    n = amax > 700 ? ARC_N : amax > 400 ? 3 : 2;
    for (j = 0; j <= n; j++) {
        long a = amax * j / n, sn = gfx_sin((int)a), cs = gfx_sin((int)a + 1024);
        d[j] = (R * sn) >> 12;
        y[j] = R - ((R * cs) >> 12);
        s[j] = R * a * 1571 / 1024000;                 /* Bogenlaenge in cm (2 pi / 4096 / 1000), ohne Ueberlauf bis 13 m */
        ny[j] = cs; nd[j] = -sn;                      /* Normale zur Mitte der Rundung */
    }
    if (H < R) { d[n] = isqrt(R * R - (R - H) * (R - H)); y[n] = H; }
    return n;
}

static void qp_point(const SkPiece *k, long d, long a, long y, WP *p)
{
    switch (k->dir) {
    case 0: wp_set(p, a, y, k->z0 + d); break;
    case 1: wp_set(p, k->x0 + d, y, a); break;
    case 2: wp_set(p, a, y, k->z1 - d); break;
    default: wp_set(p, k->x1 - d, y, a); break;
    }
}

static void build_qp(int i)
{
    const SkPiece *k = &park->pieces[i];
    long R = k->r, H = k->y1 - k->y0, d[ARC_N + 1], y[ARC_N + 1], s[ARC_N + 1], ny[ARC_N + 1], nd[ARC_N + 1];
    long a0 = (k->dir & 1) ? k->z0 : k->x0, a1 = (k->dir & 1) ? k->z1 : k->x1, ta;
    int n = arc_rings(R, H, d, y, s, ny, nd), j, dir = k->dir, e;
    V3 nf, cn[4];
    for (ta = fdiv(a0, TILE) * TILE; ta < a1; ta += TILE) {
        long c0 = ta > a0 ? ta : a0, c1 = ta + TILE < a1 ? ta + TILE : a1;
        int ua = tex_of(c0, ta), ub = tex_of(c1, ta);
        for (j = 0; j < n; j++) {
            WP q[4];
            u_char uv[4][2];
            long vlen = clampi((int)((s[j + 1] - s[j]) * 63 / TILE), 4, 63);
            qp_point(k, d[j + 1], c0, k->y0 + y[j + 1], &q[0]); qp_point(k, d[j + 1], c1, k->y0 + y[j + 1], &q[1]);
            qp_point(k, d[j], c0, k->y0 + y[j], &q[2]); qp_point(k, d[j], c1, k->y0 + y[j], &q[3]);
            v_set(&cn[0], dirX[dir] * nd[j + 1], ny[j + 1], dirZ[dir] * nd[j + 1]); cn[1] = cn[0];
            v_set(&cn[2], dirX[dir] * nd[j], ny[j], dirZ[dir] * nd[j]); cn[3] = cn[2];
            nf.x = (cn[0].x + cn[2].x) / 2; nf.y = (cn[0].y + cn[2].y) / 2; nf.z = (cn[0].z + cn[2].z) / 2;
            uv[0][0] = uv[2][0] = (u_char)ua; uv[1][0] = uv[3][0] = (u_char)ub;
            uv[0][1] = uv[1][1] = 0; uv[2][1] = uv[3][1] = (u_char)vlen;
            wface(q, 4, &nf, cn, k->top, (const u_char (*)[2])uv, 0, WL_RIDE);
        }
        /* senkrechter Teil ueber der Rundung */
        if (H > R) {
            WP p0, p1;
            qp_point(k, R, c0, 0, &p0); qp_point(k, R, c1, 0, &p1);
            v_set(&nf, -dirX[dir] * 4096, 0, -dirZ[dir] * 4096);
            w_wall(p0.x, p0.z, p1.x, p1.z, k->y0 + R, k->y1, k->y1, &nf, k->top, WL_RIDE);
        }
    }
    /* Enden: die Flaeche unter der Rundung */
    for (e = 0; e < 2; e++) {
        int side = (dir & 1) ? (e ? 0 : 2) : (e ? 1 : 3);
        long a = e ? a1 : a0;
        if (k->flags & (1 << side)) continue;
        n_side(&nf, side);
        for (j = 0; j < n; j++) {
            WP p0, p1;
            qp_point(k, d[j], a, 0, &p0); qp_point(k, d[j + 1], a, 0, &p1);
            w_wall(p0.x, p0.z, p1.x, p1.z, k->y0, k->y0 + y[j], k->y0 + y[j + 1], &nf, k->side, WL_WALL);
        }
    }
    /* Rueckseite eines Kickers ohne Deck */
    if (!(k->flags & (1 << dir)) && H < R) {
        long ax, az, bx, bz;
        rect_side(k, dir, &ax, &az, &bx, &bz);
        n_side(&nf, dir);
        w_wall(ax, az, bx, bz, k->y0, k->y1, k->y1, &nf, k->side, WL_WALL);
    }
}

/* Ecke: Kugelviertel (unten), Zylinder (oben), draussen flach auf Hoehe der Kante */
static void corner_point(const SkPiece *k, int q, long dd, long psi, long y, WP *p)
{
    long a = psi + q * 1024;                         /* Peilung: 0 = Norden, 1024 = Osten */
    wp_set(p, k->cx + ((dd * gfx_sin((int)a)) >> 12), y, k->cz + ((dd * gfx_sin((int)a + 1024)) >> 12));
}

static void build_corner(int i)
{
    const SkPiece *k = &park->pieces[i];
    long R = k->r, H = k->y1 - k->y0, d[ARC_N + 1], y[ARC_N + 1], s[ARC_N + 1], ny[ARC_N + 1], nd[ARC_N + 1];
    int n = arc_rings(R, H, d, y, s, ny, nd), j, m, q = k->dir, M = 4;
    long dm = pcDmax[i];
    V3 nf, cn[4];
    for (m = 0; m < M; m++) {
        long p0 = 1024 * m / M, p1 = 1024 * (m + 1) / M;
        long sx0 = gfx_sin((int)(p0 + q * 1024)), cz0 = gfx_sin((int)(p0 + q * 1024 + 1024));
        long sx1 = gfx_sin((int)(p1 + q * 1024)), cz1 = gfx_sin((int)(p1 + q * 1024 + 1024));
        WP w[4], F;
        u_char uv[4][2] = { { 0, 0 }, { 63, 0 }, { 0, 20 }, { 63, 20 } };
        for (j = 0; j < n; j++) {
            long vlen = clampi((int)((s[j + 1] - s[j]) * 63 / TILE), 4, 63);
            corner_point(k, q, d[j + 1], p0, k->y0 + y[j + 1], &w[0]);
            corner_point(k, q, d[j + 1], p1, k->y0 + y[j + 1], &w[1]);
            corner_point(k, q, d[j], p0, k->y0 + y[j], &w[2]);
            corner_point(k, q, d[j], p1, k->y0 + y[j], &w[3]);
            /* Normale zur Mitte der Kugel: waagerecht nach innen, dazu nach oben */
            v_set(&cn[0], (sx0 * nd[j + 1]) >> 12, ny[j + 1], (cz0 * nd[j + 1]) >> 12);
            v_set(&cn[1], (sx1 * nd[j + 1]) >> 12, ny[j + 1], (cz1 * nd[j + 1]) >> 12);
            v_set(&cn[2], (sx0 * nd[j]) >> 12, ny[j], (cz0 * nd[j]) >> 12);
            v_set(&cn[3], (sx1 * nd[j]) >> 12, ny[j], (cz1 * nd[j]) >> 12);
            nf.x = (cn[0].x + cn[1].x + cn[2].x + cn[3].x) / 4;
            nf.y = (cn[0].y + cn[1].y + cn[2].y + cn[3].y) / 4;
            nf.z = (cn[0].z + cn[1].z + cn[2].z + cn[3].z) / 4;
            uv[2][1] = uv[3][1] = (u_char)vlen;
            if (j == 0) {
                /* unten laufen alle Streifen in einem Punkt zusammen */
                WP t[3];
                V3 tn[3];
                t[0] = w[0]; t[1] = w[1]; t[2] = w[2];
                tn[0] = cn[0]; tn[1] = cn[1]; tn[2] = cn[2];
                wface(t, 3, &nf, tn, k->top, (const u_char (*)[2])uv, 0, WL_RIDE);
            } else wface(w, 4, &nf, cn, k->top, (const u_char (*)[2])uv, 0, WL_RIDE);
        }
        if (H > R) {
            /* senkrechter Teil: Zylinderstreifen */
            V3 hn;
            corner_point(k, q, R, p0, k->y1, &w[0]); corner_point(k, q, R, p1, k->y1, &w[1]);
            corner_point(k, q, R, p0, k->y0 + R, &w[2]); corner_point(k, q, R, p1, k->y0 + R, &w[3]);
            v_set(&cn[0], -sx0, 0, -cz0); cn[2] = cn[0];
            v_set(&cn[1], -sx1, 0, -cz1); cn[3] = cn[1];
            v_set(&hn, -(sx0 + sx1) / 2, 0, -(cz0 + cz1) / 2);
            uv[2][1] = uv[3][1] = (u_char)clampi((int)((H - R) * 63 / TILE), 4, 63);
            wface(w, 4, &hn, cn, k->top, (const u_char (*)[2])uv, 0, WL_RIDE);
        }
        /* flaches Stueck zwischen Kreis und Ecke des Quadrats */
        {
            WP t[3];
            V3 up;
            u_char tuv[3][2] = { { 0, 0 }, { 63, 0 }, { 0, 63 } };
            long fx = (q == 0 || q == 1) ? dm : -dm, fz = (q == 0 || q == 3) ? dm : -dm;
            v_set(&up, 0, 4096, 0);
            wp_set(&F, k->cx + fx, k->y1, k->cz + fz);
            corner_point(k, q, dm, p0, k->y1, &t[0]);
            t[1] = F;
            corner_point(k, q, dm, p1, k->y1, &t[2]);
            wface(t, 3, &up, 0, k->side, (const u_char (*)[2])tuv, 0, WL_RIDE);
        }
    }
}

/* Rohr von a nach b (cm, y oben), Radius r, in Stuecken bis 2 m; half = nur die obere Haelfte
   (Coping, das in der Kante steckt) */
static void w_pipe(const WP *a, const WP *b, int r, int half, int mat)
{
    long dx = b->x - a->x, dz = b->z - a->z, hl = isqrt(dx * dx + dz * dz), len, st, nseg, j, k;
    V3 off[4];
    if (bLayer != WL_WALL) return;
    len = isqrt(hl * hl + (b->y - a->y) * (b->y - a->y));
    if (len <= 0 || hl <= 0) return;
    /* quer zum Rohr waagerecht, dazu senkrecht nach oben */
    v_set(&off[0], 0, 4096, 0);
    v_set(&off[1], dz * 4096 / hl, 0, -dx * 4096 / hl);
    v_set(&off[2], 0, -4096, 0);
    v_set(&off[3], -off[1].x, 0, -off[1].z);
    nseg = (len + TILE - 1) / TILE;
    for (st = 0; st < nseg; st++) {
        WP p0, p1;
        p0.x = a->x + (b->x - a->x) * st / nseg; p0.y = a->y + (b->y - a->y) * st / nseg; p0.z = a->z + (b->z - a->z) * st / nseg;
        p1.x = a->x + (b->x - a->x) * (st + 1) / nseg; p1.y = a->y + (b->y - a->y) * (st + 1) / nseg; p1.z = a->z + (b->z - a->z) * (st + 1) / nseg;
        for (j = 0; j < 4; j++) {
            int j1 = (j + 1) & 3;
            WP q[4];
            V3 nf, cn[4];
            u_char uv[4][2] = { { 0, 0 }, { 63, 0 }, { 0, 8 }, { 63, 8 } };
            if (half && (j == 1 || j == 2)) continue;
            k = j == 3 ? 3 : j;
            (void)k;
            wp_set(&q[0], p0.x + (off[j].x * r >> 12), p0.y + (off[j].y * r >> 12), p0.z + (off[j].z * r >> 12));
            wp_set(&q[1], p1.x + (off[j].x * r >> 12), p1.y + (off[j].y * r >> 12), p1.z + (off[j].z * r >> 12));
            wp_set(&q[2], p0.x + (off[j1].x * r >> 12), p0.y + (off[j1].y * r >> 12), p0.z + (off[j1].z * r >> 12));
            wp_set(&q[3], p1.x + (off[j1].x * r >> 12), p1.y + (off[j1].y * r >> 12), p1.z + (off[j1].z * r >> 12));
            nf.x = off[j].x + off[j1].x; nf.y = off[j].y + off[j1].y; nf.z = off[j].z + off[j1].z;
            v_norm(&nf);
            cn[0] = cn[1] = off[j]; cn[2] = cn[3] = off[j1];
            wface(q, 4, &nf, cn, mat, (const u_char (*)[2])uv, 0, WL_WALL);
        }
    }
}

/* Pfosten eines Gelaenders: vom Boden bis unter das Rohr */
static void w_post(long x, long z, long ytop)
{
    int base = solid_top(x, z), s;
    WP c;
    if (base < -400 || ytop - base < 8) return;
    for (s = 0; s < 4; s++) {
        V3 n;
        long ax, az, bx, bz;
        n_side(&n, s);
        ax = bx = x; az = bz = z;
        if (s == 0 || s == 2) { ax = x - 3; bx = x + 3; az = bz = z + (s == 0 ? 3 : -3); }
        else { az = z - 3; bz = z + 3; ax = bx = x + (s == 1 ? 3 : -3); }
        w_wall(ax, az, bx, bz, base, ytop - 3, ytop - 3, &n, MAT_BLECH, WL_WALL);
    }
    (void)c;
}

static void build_rail(int i)
{
    const SkRail *r = &park->rails[i];
    WP a, b;
    wp_set(&a, r->x0, r->y0, r->z0);
    wp_set(&b, r->x1, r->y1, r->z1);
    if (r->kind == RL_COPING) { a.y -= 1; b.y -= 1; w_pipe(&a, &b, 5, 1, MAT_BLECH); return; }
    if (!r->draw) return;
    w_pipe(&a, &b, 4, 0, MAT_BLECH);
    {
        long dx = r->x1 - r->x0, dz = r->z1 - r->z0, hl = isqrt(dx * dx + dz * dz), np, j;
        np = hl / 240 + 1;
        for (j = 0; j <= np; j++) {
            long t = j * 4096 / np, tt = clampi((int)t, 200, 3896);
            w_post(r->x0 + dx * tt / 4096, r->z0 + dz * tt / 4096, r->y0 + (r->y1 - r->y0) * tt / 4096);
        }
    }
}

/* ---------------------------------------------------------------- Aufbau und Zeichnen */

static int overlaps(long x0, long z0, long x1, long z1, long m)
{
    return x1 + m >= bx0 && x0 - m <= bx1 && z1 + m >= bz0 && z0 - m <= bz1;
}

static void chunk_build(int cx, int cz)
{
    WChunk *ch = &wch[cz][cx];
    int layer, i;
    bx0 = (long)cx * CHUNK; bz0 = (long)cz * CHUNK; bx1 = bx0 + CHUNK; bz1 = bz0 + CHUNK;
    bcx = bx0 + CHUNK / 2; bcz = bz0 + CHUNK / 2;
    ch->cx = bcx; ch->cz = bcz; ch->used = 0;
    for (layer = 0; layer < 2; layer++) {
        bLayer = layer;
        bV = &wV[wnV]; bF = &wF[wnF];
        bnV = bnF = 0;
        for (i = 0; i < VHASH; i++) vHash[i] = -1;
        for (i = 0; i < park->npieces; i++) {
            const SkPiece *k = &park->pieces[i];
            if (k->flags & PF_NOTOP) continue;        /* Kollision eines Modells */
            if (!overlaps(k->x0, k->z0, k->x1, k->z1, 20)) continue;
            switch (k->kind) {
            case PK_BOX: build_box(i); break;
            case PK_BANK: build_bank(i); break;
            case PK_QP: build_qp(i); break;
            default: build_corner(i); break;
            }
        }
        for (i = 0; i < park->nrails; i++) {
            const SkRail *r = &park->rails[i];
            if (!overlaps(r->x0 < r->x1 ? r->x0 : r->x1, r->z0 < r->z1 ? r->z0 : r->z1,
                          r->x0 > r->x1 ? r->x0 : r->x1, r->z0 > r->z1 ? r->z0 : r->z1, 20)) continue;
            build_rail(i);
        }
        mesh_init(&ch->m[layer], bV, bnV, bF, bnF);
        mesh_set_texture(&ch->m[layer], &atlasTex);
        mesh_set_sort(&ch->m[layer], layer == WL_RIDE ? R3D_SORT_FAR : R3D_SORT_AVG, layer == WL_RIDE ? 40 : 8);
        if (bnF) ch->used |= (u_char)(1 << layer);
        wnV += bnV; wnF += bnF;
    }
}

static void world_build(void)
{
    int x, z;
    if (park->evening) v_set(&sunDir, -3000, 1900, -1900);   /* Abend: tief im Suedwesten */
    else v_set(&sunDir, 1843, 3154, -1843);        /* Sonne im Suedosten, gut 50 Grad hoch */
    v_norm(&sunDir);
    wnV = wnF = 0; wOverflow = 0;
    wchW = clampi((park->w + CHUNK - 1) / CHUNK, 1, CHMAX);
    wchD = clampi((park->d + CHUNK - 1) / CHUNK, 1, CHMAX);
    for (z = 0; z < wchD; z++)
        for (x = 0; x < wchW; x++) chunk_build(x, z);
}

static void world_draw(void)
{
    int x, z, l;
    static const SVECTOR rot0 = { 0, 0, 0, 0 };
    for (z = 0; z < wchD; z++)
        for (x = 0; x < wchW; x++) {
            WChunk *ch = &wch[z][x];
            VECTOR pos;
            pos.vx = ch->cx; pos.vy = 0; pos.vz = ch->cz;
            for (l = 0; l < 2; l++)
                if (ch->used & (1 << l)) r3d_draw_mesh(&ch->m[l], &pos, &rot0);
        }
}

static void props_draw(void)
{
    int i;
    for (i = 0; i < park->nprops; i++) {
        const SkProp *p = &park->props[i];
        VECTOR pos;
        SVECTOR rot;
        if (!propMesh[p->model].nfaces) continue;
        pos.vx = p->x; pos.vy = -p->y; pos.vz = p->z;
        rot.vx = 0; rot.vy = (short)(p->rot * 1024); rot.vz = 0; rot.pad = 0;
        r3d_draw_mesh(&propMesh[p->model], &pos, &rot);
    }
}

/* ================================================================ 07 Skater und Brett zeichnen */
/*
 * Der Skater steht quer auf dem Brett: seine Vorderseite (Modell +z) zeigt zur rechten Seite der
 * Fahrtrichtung, die Brettnase liegt links von ihm (Modell -x). Der Rahmen kommt aus der Physik
 * (f = Nase, u = oben), Posen werden weich ueberblendet, und die Fuesse stehen immer auf dem
 * Deck: die Figur wird um den tiefsten Fusspunkt angehoben oder abgesenkt.
 * Beim Flip dreht sich das Brett unter den Fuessen um seine Mitte, beim Sturz fliegt es allein
 * weiter.
 */

#define NB 11
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R };
#define DECK_TOP 11                             /* Oberseite des Decks ueber dem Boden (cm) */

/* Gelenke der drei Skater (Modelleinheiten = cm, y nach unten), von models.js ausgegeben */
static const SkelBone skBones[3][NB] = {
    { { -1, {0, -82, 0, 0} }, { B_HIPS, {0, -91, 0, 0} }, { B_TORSO, {0, -135, 0, 0} },
      { B_TORSO, {-20, -127, 0, 0} }, { B_UARM_L, {-20, -103, 0, 0} }, { B_TORSO, {20, -127, 0, 0} }, { B_UARM_R, {20, -103, 0, 0} },
      { B_HIPS, {-9, -82, 0, 0} }, { B_THIGH_L, {-9, -44, 0, 0} }, { B_HIPS, {9, -82, 0, 0} }, { B_THIGH_R, {9, -44, 0, 0} } },
    { { -1, {0, -83, 0, 0} }, { B_HIPS, {0, -93, 0, 0} }, { B_TORSO, {0, -138, 0, 0} },
      { B_TORSO, {-20, -130, 0, 0} }, { B_UARM_L, {-20, -105, 0, 0} }, { B_TORSO, {20, -130, 0, 0} }, { B_UARM_R, {20, -105, 0, 0} },
      { B_HIPS, {-9, -83, 0, 0} }, { B_THIGH_L, {-9, -45, 0, 0} }, { B_HIPS, {9, -83, 0, 0} }, { B_THIGH_R, {9, -45, 0, 0} } },
    { { -1, {0, -88, 0, 0} }, { B_HIPS, {0, -98, 0, 0} }, { B_TORSO, {0, -145, 0, 0} },
      { B_TORSO, {-26, -137, 0, 0} }, { B_UARM_L, {-26, -110, 0, 0} }, { B_TORSO, {26, -137, 0, 0} }, { B_UARM_R, {26, -110, 0, 0} },
      { B_HIPS, {-10, -88, 0, 0} }, { B_THIGH_L, {-10, -47, 0, 0} }, { B_HIPS, {10, -88, 0, 0} }, { B_THIGH_R, {10, -47, 0, 0} } },
};

/* Posen in Grad je Bone {x, y, z}:
 *   x: Arme und Beine schwingen bei x > 0 nach vorn (zur Brustseite = Zehenkante), das Schienbein
 *      knickt bei x < 0 nach hinten; Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: Drehung um die Hochachse (negativ = zur Nase hin).  z: linker Arm/linkes Bein z > 0 nach
 *      aussen (zur Nase), rechts z < 0 (zum Tail); der Rumpf kippt bei z < 0 zur Nase.
 * Oberschenkel a und Schienbein -2a lassen die Fuesse unter der Huefte. */
static const short figPoses[NPOSE][NB][3] = {
    /*               Huefte        Rumpf          Kopf          Oberarm L      Unterarm L   Oberarm R      Unterarm R   Oberschenkel L Schienbein L Oberschenkel R Schienbein R */
    /* RIDE */      {{0, 0, 0},   {-8, -18, 0},  {4, -52, 0},  {6, 0, 22},    {24, 0, 0},  {-4, 0, -20},  {22, 0, 0},  {20, 0, 13},   {-40, 0, 0}, {20, 0, -13},  {-40, 0, 0}},
    /* CROUCH */    {{0, 0, 0},   {-28, -16, 0}, {18, -50, 0}, {30, 0, 28},   {40, 0, 0},  {24, 0, -26},  {40, 0, 0},  {48, 0, 14},   {-96, 0, 0}, {48, 0, -14},  {-96, 0, 0}},
    /* PUSH1 */     {{0, -64, 0}, {-14, 8, 0},   {6, -6, 0},   {-18, 0, 10},  {20, 0, 0},  {24, 0, -10},  {20, 0, 0},  {26, 0, 6},    {-46, 0, 0}, {34, 0, -4},   {-36, 0, 0}},
    /* PUSH2 */     {{0, -64, 0}, {-18, 8, 0},   {8, -6, 0},   {26, 0, 10},   {20, 0, 0},  {-20, 0, -10}, {20, 0, 0},  {30, 0, 6},    {-52, 0, 0}, {-38, 0, -4},  {-12, 0, 0}},
    /* AIR */       {{0, 0, 0},   {-14, -14, 0}, {8, -46, 0},  {20, 0, 46},   {30, 0, 0},  {10, 0, -44},  {30, 0, 0},  {40, 0, 12},   {-80, 0, 0}, {40, 0, -12},  {-80, 0, 0}},
    /* FLIP */      {{0, 0, 0},   {-20, -10, 0}, {16, -30, 0}, {24, 0, 58},   {36, 0, 0},  {18, 0, -58},  {36, 0, 0},  {58, 0, 16},   {-110, 0, 0},{54, 0, -16},  {-100, 0, 0}},
    /* GRAB_TOE */  {{0, 0, 0},   {-34, -8, 0},  {24, -40, 0}, {30, 0, 50},   {30, 0, 0},  {62, 0, -6},   {34, 0, 0},  {76, 0, 10},   {-130, 0, 0},{76, 0, -10},  {-130, 0, 0}},
    /* GRAB_NOSE */ {{0, 0, 0},   {-30, -20, -18},{24, -46, 0},{58, 0, 28},   {30, 0, 0},  {10, 0, -52},  {30, 0, 0},  {80, 0, 20},   {-126, 0, 0},{60, 0, -8},   {-116, 0, 0}},
    /* GRAB_TAIL */ {{0, 0, 0},   {-30, -12, 18},{22, -50, 0}, {10, 0, 52},   {30, 0, 0},  {60, 0, -28},  {30, 0, 0},  {60, 0, 8},    {-116, 0, 0},{80, 0, -20},  {-126, 0, 0}},
    /* GRAB_HEEL */ {{0, 0, 0},   {-24, 20, 0},  {14, -60, 0}, {-30, 0, 24},  {20, 0, 0},  {20, 0, -56},  {30, 0, 0},  {64, 0, 14},   {-120, 0, 0},{64, 0, -14},  {-120, 0, 0}},
    /* GRAB_ONEF */ {{0, 0, 0},   {-10, -10, 0}, {8, -40, 0},  {50, 0, 40},   {30, 0, 0},  {10, 0, -60},  {30, 0, 0},  {70, 0, 14},   {-124, 0, 0},{-30, 0, -30}, {-10, 0, 0}},
    /* GRAB_SPRD */ {{0, 0, 0},   {12, -6, 0},   {-12, -40, 0},{10, 0, 96},   {0, 0, 0},   {10, 0, -96},  {0, 0, 0},   {44, 0, 20},   {-80, 0, 0}, {-34, 0, -20}, {-30, 0, 0}},
    /* GRIND */     {{0, 0, 0},   {-20, -16, 0}, {12, -50, 0}, {24, 0, 50},   {30, 0, 0},  {14, 0, -48},  {30, 0, 0},  {30, 0, 13},   {-60, 0, 0}, {30, 0, -13},  {-60, 0, 0}},
    /* GRIND_NOSE */{{0, 0, 0},   {-24, -20, -14},{14, -56, 0},{30, 0, 56},   {30, 0, 0},  {10, 0, -40},  {30, 0, 0},  {36, 0, 10},   {-72, 0, 0}, {14, 0, -20},  {-34, 0, 0}},
    /* GRIND_TAIL */{{0, 0, 0},   {-18, -12, 14},{10, -48, 0}, {20, 0, 44},   {30, 0, 0},  {26, 0, -56},  {30, 0, 0},  {14, 0, 20},   {-34, 0, 0}, {36, 0, -10},  {-72, 0, 0}},
    /* SLIDE */     {{0, 30, 0},  {-22, -40, 0}, {10, -40, 0}, {20, 0, 60},   {30, 0, 0},  {20, 0, -60},  {30, 0, 0},  {32, 0, 13},   {-64, 0, 0}, {32, 0, -13},  {-64, 0, 0}},
    /* MANUAL */    {{0, 0, 0},   {-4, -16, 18}, {0, -50, 0},  {30, 0, 60},   {24, 0, 0},  {0, 0, -70},   {24, 0, 0},  {10, 0, 20},   {-24, 0, 0}, {30, 0, -6},   {-60, 0, 0}},
    /* NOSEMANUAL */{{0, 0, 0},   {-14, -20, -18},{6, -54, 0}, {10, 0, 70},   {24, 0, 0},  {24, 0, -60},  {24, 0, 0},  {34, 0, 6},    {-66, 0, 0}, {12, 0, -20},  {-26, 0, 0}},
    /* HANDSTAND */ {{0, 0, 180}, {0, 0, 0},     {20, 0, 0},   {0, 0, -176},  {0, 0, 0},   {0, 0, 160},   {0, 0, 0},   {10, 0, 20},   {-20, 0, 0}, {10, 0, -20},  {-20, 0, 0}},
    /* LIP */       {{0, 0, 0},   {-30, -10, -20},{20, -40, 0},{50, 0, 40},   {40, 0, 0},  {30, 0, -40},  {40, 0, 0},  {40, 0, 12},   {-80, 0, 0}, {40, 0, -12},  {-80, 0, 0}},
    /* BAIL1 */     {{0, 0, 0},   {24, 0, 0},    {24, 0, 0},   {-60, 0, 70},  {20, 0, 0},  {-60, 0, -70}, {20, 0, 0},  {40, 0, 20},   {-40, 0, 0}, {-20, 0, -20}, {-20, 0, 0}},
    /* BAIL2 */     {{0, 0, 0},   {10, 0, 0},    {10, 0, 0},   {-10, 0, 60},  {30, 0, 0},  {10, 0, -50},  {40, 0, 0},  {20, 0, 14},   {-30, 0, 0}, {10, 0, -14},  {-50, 0, 0}},
    /* STAND */     {{0, 0, 0},   {-2, 0, 0},    {2, 0, 0},    {4, 0, 8},     {12, 0, 0},  {6, 0, -8},    {14, 0, 0},  {2, 0, 2},     {-2, 0, 0},  {-2, 0, -2},   {-2, 0, 0}},
    /* CHEER */     {{0, 0, 0},   {6, 0, 0},     {-10, 0, 0},  {150, 0, 14},  {-10, 0, 0}, {150, 0, -14}, {-10, 0, 0}, {0, 0, 6},     {0, 0, 0},   {0, 0, -6},    {0, 0, 0}},
};
/* Fussspitze und Ferse unter dem Schienbein (Modell z) fuer den tiefsten Fusspunkt */
#define TOE 16
#define HEEL -7

typedef struct {
    Skeleton skel;
    SVECTOR  from[NB];
    short    blend, blendLen;
    short    pose, pose2, lift;
    short    phase;
    short    lipK;                  /* 0..4096: beim Lip-Trick aufgerichtet */
} Fig;
static Fig fig;
static Mesh skMesh[3], boardMesh[3];

static void pose_mix(SVECTOR *out, int a, int b, int w)
{
    int i, k, v[3];
    for (i = 0; i < NB; i++) {
        for (k = 0; k < 3; k++) v[k] = figPoses[a][i][k] + (((figPoses[b][i][k] - figPoses[a][i][k]) * w) >> 12);
        out[i].vx = (short)DEG(v[0]); out[i].vy = (short)DEG(v[1]); out[i].vz = (short)DEG(v[2]);
    }
}

static void fig_setup(int who)
{
    skel_init(&fig.skel, &skMesh[who], skBones[who], NB);
    pose_mix(fig.skel.rot, P_RIDE, P_RIDE, 0);
    fig.blend = 0; fig.pose = P_RIDE; fig.pose2 = -1; fig.phase = 0;
    skel_update(&fig.skel);
}

/* tiefster Punkt der Fuesse (Modell y nach unten, also der groesste Wert); im Handstand die Haende */
static int fig_low(int onlyLeft)
{
    int s, k, low = -10000;
    const SkelBone *bones = fig.skel.bones;
    if (fig.pose == P_HANDSTAND) {
        for (s = B_LARM_L; s <= B_LARM_R; s += 2) {
            const MATRIX *m = &fig.skel.mat[s];
            int px = bones[s].pivot.vx, py = bones[s].pivot.vy + 30;
            int y = ((m->m[1][0] * px + m->m[1][1] * py) >> 12) + m->t[1];
            if (y > low) low = y;
        }
        return low;
    }
    for (s = B_SHIN_L; s <= B_SHIN_R; s += 2) {
        const MATRIX *m = &fig.skel.mat[s];
        int px = bones[s].pivot.vx, pts[2][3];
        if (onlyLeft && s == B_SHIN_R) continue;
        pts[0][0] = px; pts[0][1] = 0; pts[0][2] = TOE;
        pts[1][0] = px; pts[1][1] = 0; pts[1][2] = HEEL;
        for (k = 0; k < 2; k++) {
            int y = ((m->m[1][0] * pts[k][0] + m->m[1][1] * pts[k][1] + m->m[1][2] * pts[k][2]) >> 12) + m->t[1];
            if (y > low) low = y;
        }
    }
    return low;
}

/* Pose uebernehmen: weich von der alten her, bei Wechsel in blendLen Bildern */
static void fig_pose(int pose, int pose2, int w, int blendLen)
{
    SVECTOR tgt[NB];
    int b;
    if (pose != fig.pose || pose2 != fig.pose2) {
        for (b = 0; b < NB; b++) fig.from[b] = fig.skel.rot[b];
        fig.blend = fig.blendLen = (short)blendLen;
        fig.pose = (short)pose; fig.pose2 = (short)pose2;
    }
    pose_mix(tgt, pose, pose2 >= 0 ? pose2 : pose, w);
    /* Gleichgewicht: der Rumpf kippt mit */
    if (sk.state == SS_GRIND || sk.state == SS_MANUAL || sk.state == SS_LIP) {
        int lean = sk.bal * 20 / 4096;
        if (sk.state == SS_GRIND) tgt[B_TORSO].vz = (short)(tgt[B_TORSO].vz + DEG(lean));
        else tgt[B_TORSO].vx = (short)(tgt[B_TORSO].vx + DEG(sk.state == SS_LIP ? lean : -lean));
        tgt[B_UARM_L].vz = (short)(tgt[B_UARM_L].vz + DEG(iabs(lean)));
        tgt[B_UARM_R].vz = (short)(tgt[B_UARM_R].vz - DEG(iabs(lean)));
    }
    if (fig.blend > 0) {
        int t = ease(((fig.blendLen - fig.blend) << 12) / fig.blendLen);
        for (b = 0; b < NB; b++) {
            fig.skel.rot[b].vx = (short)(fig.from[b].vx + ((r3d_angle_diff(tgt[b].vx, fig.from[b].vx) * t) >> 12));
            fig.skel.rot[b].vy = (short)(fig.from[b].vy + ((r3d_angle_diff(tgt[b].vy, fig.from[b].vy) * t) >> 12));
            fig.skel.rot[b].vz = (short)(fig.from[b].vz + ((r3d_angle_diff(tgt[b].vz, fig.from[b].vz) * t) >> 12));
        }
        fig.blend--;
    } else for (b = 0; b < NB; b++) fig.skel.rot[b] = tgt[b];
}

/* die Pose zum Zustand des Skaters (einmal je Bild) */
static void fig_update(void)
{
    int st = sk.state, p = P_RIDE, p2 = -1, w = 0, bl = 6, onlyLeft = 0;
    switch (st) {
    case SS_RIDE:
        if (sk.crouch) { p = P_CROUCH; bl = 8; }
        else if (sk.pushing) {
            fig.phase = (short)(fig.phase + 150);
            p = P_PUSH1; p2 = P_PUSH2; w = (gfx_sin(fig.phase) + 4096) >> 1; bl = 10; onlyLeft = 1;
        } else if (sk.landT < 8) { p = P_CROUCH; p2 = P_RIDE; w = sk.landT << 9; bl = 2; }
        break;
    case SS_MANUAL: p = manualTrick == TR_NOSEMANUAL ? P_NOSEMANUAL : manualTrick == TR_KOPFSTAND ? P_HANDSTAND : P_MANUAL; bl = 8; break;
    case SS_GRIND:  p = tricks[grindTrick].pose; bl = 5; break;
    case SS_LIP:    p = lipTrick == TR_LIP + 4 ? P_HANDSTAND : P_LIP; bl = 8; break;
    case SS_BAIL:   p = sk.t < 30 ? P_BAIL1 : P_BAIL2; bl = 12; break;
    case SS_AIR:
        if (airTrick >= 0 && tricks[airTrick].kind == TK_GRAB && (airGrab || airGrabRel > 0)) {
            p = tricks[airTrick].pose;
            bl = tricks[airTrick].len;
        } else if (airTrick >= 0 && tricks[airTrick].kind == TK_FLIP && airTrickT < flipLen(airTrick)) { p = P_FLIP; bl = 4; }
        else { p = P_AIR; bl = 10; }
        break;
    }
    fig.lipK = (short)(st == SS_LIP ? (fig.lipK > 4096 - 640 ? 4096 : fig.lipK + 640) : (fig.lipK < 640 ? 0 : fig.lipK - 640));
    fig_pose(p, p2, w, bl);
    skel_update(&fig.skel);
    fig.lift = (short)-fig_low(onlyLeft);
}

/* ---------------------------------------------------------------- Rahmen aus der Physik */

/* Spalten einer Drehmatrix in Bildraum (y nach unten) */
static void mat_cols(MATRIX *m, const V3 *cx, const V3 *cy, const V3 *cz)
{
    m->m[0][0] = (short)cx->x; m->m[1][0] = (short)cx->y; m->m[2][0] = (short)cx->z;
    m->m[0][1] = (short)cy->x; m->m[1][1] = (short)cy->y; m->m[2][1] = (short)cy->z;
    m->m[0][2] = (short)cz->x; m->m[1][2] = (short)cz->y; m->m[2][2] = (short)cz->z;
}

static void v_cross12(V3 *o, const V3 *a, const V3 *b)
{
    o->x = ((i64)a->y * b->z - (i64)a->z * b->y) >> 12;
    o->y = ((i64)a->z * b->x - (i64)a->x * b->z) >> 12;
    o->z = ((i64)a->x * b->y - (i64)a->y * b->x) >> 12;
}

/* Brett: z = Nase, y = -oben; Skater: x = -Nase, y = -oben, z = x * y (Brustseite) */
static void frame_board(MATRIX *m, const V3 *f, const V3 *u)
{
    V3 F, D, X;
    v_set(&F, f->x, -f->y, f->z);
    v_set(&D, -u->x, u->y, -u->z);
    v_cross12(&X, &D, &F);
    mat_cols(m, &X, &D, &F);
}
static void frame_skater(MATRIX *m, const V3 *f, const V3 *u)
{
    V3 X, D, Z;
    v_set(&X, -f->x, f->y, -f->z);
    v_set(&D, -u->x, u->y, -u->z);
    v_cross12(&Z, &X, &D);
    mat_cols(m, &X, &D, &Z);
}

static void mat_mul(MATRIX *o, const MATRIX *a, const MATRIX *b)
{
    int i, j;
    MATRIX t;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            t.m[i][j] = (short)(((long)a->m[i][0] * b->m[0][j] + (long)a->m[i][1] * b->m[1][j] + (long)a->m[i][2] * b->m[2][j]) >> 12);
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o->m[i][j] = t.m[i][j];
}

static void mat_rot(MATRIX *m, int rx, int ry, int rz)
{
    SVECTOR r;
    r.vx = (short)rx; r.vy = (short)ry; r.vz = (short)rz; r.pad = 0;
    r3d_rot_matrix(&r, m);
}

/* Punkt p (Physik, 1/256 cm) + k * Achse (4096) in cm, Bildraum */
static void draw_point(VECTOR *o, const V3 *p, const V3 *ax, long k)
{
    o->vx = (p->x >> FX) + ((ax->x * k) >> 12);
    o->vy = -((p->y >> FX) + ((ax->y * k) >> 12));
    o->vz = (p->z >> FX) + ((ax->z * k) >> 12);
}

/*
 * Auf der Kante steht der Skater aufrecht: die Physik haelt Brett und Koerper an der Wand (Nase
 * nach oben, oben = aus der Wand), gezeichnet wird er in wenigen Bildern um die Kante herum
 * aufgestellt, die Nase zeigt dann auf das Deck (beim Axle Stall entlang der Kante).
 */
static void lip_frame(V3 *f, V3 *u)
{
    V3 tf;
    long k = fig.lipK, j = 4096 - k;
    *f = sk.f; *u = sk.u;
    if (k <= 0 || sk.state == SS_BAIL) return;
    if (lipTrick == TR_LIP + 3) v_set(&tf, sk.lipN.z, 0, -sk.lipN.x);
    else v_set(&tf, -sk.lipN.x, 0, -sk.lipN.z);
    v_set(u, (sk.u.x * j) >> 12, (sk.u.y * j + 4096 * k) >> 12, (sk.u.z * j) >> 12);
    if (!v_norm(u)) v_set(u, 0, 4096, 0);
    v_set(f, (sk.f.x * j + tf.x * k) >> 12, (sk.f.y * j) >> 12, (sk.f.z * j + tf.z * k) >> 12);
    v_add_scaled(f, u, -dot12(f, u));
    if (!v_norm(f)) *f = tf;
}

/* ---------------------------------------------------------------- Brett beim Sturz */

static void board_tick(void)
{
    int fl;
    if (sk.state != SS_BAIL) return;
    sk.boardV.y -= GRAV * 2;
    sk.boardP.x += sk.boardV.x * 2; sk.boardP.y += sk.boardV.y * 2; sk.boardP.z += sk.boardV.z * 2;
    fl = park_floor(sk.boardP.x, sk.boardP.z, sk.boardP.y + CM(40));
    if (fl > -1000 && sk.boardP.y < CM(fl)) {
        sk.boardP.y = CM(fl);
        if (sk.boardV.y < -CMS(120)) sk.boardV.y = -sk.boardV.y / 3;
        else sk.boardV.y = 0;
        sk.boardV.x = sk.boardV.x * 7 / 8; sk.boardV.z = sk.boardV.z * 7 / 8;
        sk.boardSpin = sk.boardSpin * 3 / 4;
    }
}

/* ---------------------------------------------------------------- Zeichnen */

static int skWho;                                  /* 0 NELE, 1 KALLE, 2 HORST */

/* Brett an den Fuessen (Handstand auf der Kante): Lage aus den Schienbeinen der Figur */
static void board_at_feet(MATRIX *mb, VECTOR *pos)
{
    MATRIX ms;
    VECTOR sp;
    V3 f, up, F, D, X, n;
    long q[3] = { 0, 0, 0 }, w[3];
    int s, i;
    lip_frame(&f, &up);
    frame_skater(&ms, &f, &up);
    draw_point(&sp, &sk.p, &up, DECK_TOP - fig.lift);
    v_set(&n, 0, 0, 0);
    for (s = B_SHIN_L; s <= B_SHIN_R; s += 2) {
        const MATRIX *m = &fig.skel.mat[s];
        int px = fig.skel.bones[s].pivot.vx, pz = (TOE + HEEL) / 2;
        for (i = 0; i < 3; i++) q[i] += ((m->m[i][0] * px + m->m[i][2] * pz) >> 12) + m->t[i];
        n.x -= m->m[0][1]; n.y -= m->m[1][1]; n.z -= m->m[2][1];      /* zum Knie hin */
    }
    for (i = 0; i < 3; i++) q[i] /= 2;
    for (i = 0; i < 3; i++) w[i] = (ms.m[i][0] * q[0] + ms.m[i][1] * q[1] + ms.m[i][2] * q[2]) >> 12;
    v_set(&D, -((ms.m[0][0] * n.x + ms.m[0][1] * n.y + ms.m[0][2] * n.z) >> 12),
              -((ms.m[1][0] * n.x + ms.m[1][1] * n.y + ms.m[1][2] * n.z) >> 12),
              -((ms.m[2][0] * n.x + ms.m[2][1] * n.y + ms.m[2][2] * n.z) >> 12));
    if (!v_norm(&D)) v_set(&D, 0, 4096, 0);
    v_set(&F, f.x, -f.y, f.z);
    v_add_scaled(&F, &D, -dot12(&F, &D));
    if (!v_norm(&F)) v_set(&F, 0, 0, 4096);
    v_cross12(&X, &D, &F);
    mat_cols(mb, &X, &D, &F);
    pos->vx = sp.vx + w[0] + ((D.x * DECK_TOP) >> 12);
    pos->vy = sp.vy + w[1] + ((D.y * DECK_TOP) >> 12);
    pos->vz = sp.vz + w[2] + ((D.z * DECK_TOP) >> 12);
}

static void board_draw(void)
{
    MATRIX m, r;
    VECTOR pos;
    V3 up;
    if (sk.state == SS_LIP && lipTrick == TR_LIP + 4) board_at_feet(&m, &pos);
    else if (sk.state == SS_BAIL) {
        /* frei: dreht sich um die Laengsachse und kommt zur Ruhe */
        v_set(&up, 0, 4096, 0);
        frame_board(&m, &sk.f, &up);
        mat_rot(&r, 0, sk.t * sk.boardSpin / 8, sk.grounded && sk.t > 60 ? 2048 : sk.t * 90);
        mat_mul(&m, &m, &r);
        draw_point(&pos, &sk.boardP, &up, 0);
    } else {
        static const signed char lipPitch[5] = { -6, -16, 14, 0, 20 };   /* Nase hoch + */
        int roll = 0, yaw = 0, pitch = 0;
        V3 f, u;
        lip_frame(&f, &u);
        frame_board(&m, &f, &u);
        if (sk.state == SS_AIR && airTrick >= 0 && tricks[airTrick].kind == TK_FLIP) {
            const Trick *t = &tricks[airTrick];
            int len = flipLen(airTrick), k = airTrickT >= len ? 4096 : (airTrickT << 12) / len;
            long turn = (long)(airDouble ? 2 : 1) * 2048 * k >> 12;
            roll = (int)(t->roll * turn); yaw = (int)(t->yaw * turn); pitch = (int)(t->pitch * turn);
        }
        if (sk.state == SS_MANUAL) pitch = manualTrick == TR_NOSEMANUAL ? -DEG(12) : DEG(12);
        if (sk.state == SS_GRIND && tricks[grindTrick].pose == P_GRIND_NOSE) pitch = -DEG(10);
        if (sk.state == SS_GRIND && tricks[grindTrick].pose == P_GRIND_TAIL) pitch = DEG(10);
        if (sk.state == SS_LIP) pitch = lipPitch[lipTrick - TR_LIP] * 91 / 8;
        draw_point(&pos, &sk.p, &u, 0);
        if (roll || yaw || pitch) {
            /* um die Mitte des Decks drehen (9 cm ueber den Raedern): t = p + F*C - F*R*C */
            long cy0 = m.m[0][1], cy1 = m.m[1][1], cy2 = m.m[2][1];
            mat_rot(&r, pitch, yaw, roll);
            mat_mul(&m, &m, &r);
            pos.vx += ((m.m[0][1] - cy0) * 9) >> 12;
            pos.vy += ((m.m[1][1] - cy1) * 9) >> 12;
            pos.vz += ((m.m[2][1] - cy2) * 9) >> 12;
        }
    }
    m.t[0] = pos.vx; m.t[1] = pos.vy; m.t[2] = pos.vz;
    r3d_draw_mesh_matrix(&boardMesh[skWho], 0, &m);
}

static void skater_draw(void)
{
    MATRIX m;
    VECTOR pos;
    V3 up, f;
    long k;
    if (sk.state == SS_BAIL) {
        /* der Koerper kippt nach hinten um und rutscht liegend aus */
        MATRIX r;
        int fall = clampi(sk.t * 60, 0, 1024);
        f = sk.f; f.y = 0;
        if (!v_norm(&f)) v_set(&f, 0, 0, 4096);
        v_set(&up, 0, 4096, 0);
        frame_skater(&m, &f, &up);
        mat_rot(&r, fall, 0, 0);
        mat_mul(&m, &m, &r);
        k = DECK_TOP - fig.lift;
        if (sk.grounded) k = 6 - fig.lift * (1024 - fall) / 1024;
        draw_point(&pos, &sk.p, &up, k);
    } else {
        lip_frame(&f, &up);
        frame_skater(&m, &f, &up);
        k = DECK_TOP - fig.lift;
        if (sk.state == SS_MANUAL) k += 2;
        draw_point(&pos, &sk.p, &up, k);
    }
    m.t[0] = pos.vx; m.t[1] = pos.vy; m.t[2] = pos.vz;
    r3d_draw_mesh_bones(&skMesh[skWho], fig.skel.mat, &m);
}

/* runder Schatten unter Skater und Brett auf der hoechsten Flaeche darunter */
static void shadow_draw(void)
{
    VECTOR pos;
    long x = sk.p.x >> FX, z = sk.p.z >> FX, y = sk.p.y >> FX;
    int top = solid_top(x, z), d;
    if (top > y + 20) top = park_floor(sk.p.x, sk.p.z, sk.p.y + CM(20));
    if (top <= -1000) return;
    if (sk.state != SS_AIR && sk.n.y < 3400) return;       /* auf steilen Rampen ohne */
    d = (int)(y - top);
    if (d > 600) return;
    pos.vx = x; pos.vy = -top - 1; pos.vz = z;
    r3d_shadow(&pos, 34 - d / 30, clampi(72 - d / 9, 16, 72));
}

/* ================================================================ 08 Kamera und Effekte */
/*
 * Die Kamera haengt hinter dem Skater und schaut knapp ueber ihn hinweg. Sie dreht sich weich in
 * die Fahrtrichtung, aber nur bei Tempo und nicht in steilen Rampen: wer eine Quarterpipe hinauf,
 * durch die Luft und wieder hinab faehrt, behaelt das Bild, erst unten dreht die Kamera nach.
 * Steht etwas Hohes zwischen Skater und Kamera, rueckt sie sofort heran; ueber niedrige Kanten
 * und Rampen hebt sie sich. Gerechnet wird wie in der Physik mit y nach oben, in cm.
 */

enum { CAM_NEAR, CAM_FAR, CAM_COUNT };
static int  camMode;
static int  camYaw;                         /* Blickrichtung (4096 = 360 Grad, 0 = +z, 1024 = +x) */
static long camDist, camEy, camAy;          /* Abstand, Augenhoehe, Zielhoehe (geglaettet) */
static V3   camE, camA;                     /* Auge und Ziel (cm) */
static int  camShake;
static long camVertY;                       /* Hoehe der Kante beim Vert-Sprung */
static char camInVert;

/* die Richtung, in die die Kamera schauen moechte */
static int cam_want_yaw(void)
{
    long vx = sk.v.x, vz = sk.v.z, hs = isqrt(vx * vx + vz * vz);
    if (sk.state == SS_LIP || sk.state == SS_BAIL) return camYaw;
    if (sk.state == SS_AIR && sk.vert) return camYaw;           /* senkrecht hinaus: Bild halten */
    if (sk.state == SS_RIDE && sk.n.y < 3000) return camYaw;    /* steile Rampe */
    if (hs < CMS(150)) return camYaw;
    return r3d_atan2((int)vx, (int)vz);
}

/* snap = 1: sofort an den Platz (Start, nach dem Sturz) */
static void cam_update(int snap)
{
    static const short back[CAM_COUNT] = { 310, 470 }, up[CAM_COUNT] = { 150, 240 };
    long feet = sk.p.y >> FX, ax = sk.p.x >> FX, az = sk.p.z >> FX, ay, ex, ey, ez, dist = back[camMode], h = up[camMode];
    int want = cam_want_yaw(), d = r3d_angle_diff(want, camYaw), i, sy, cy;
    if (sk.state == SS_BAIL) { ax = sk.boardP.x >> FX; az = sk.boardP.z >> FX; feet = sk.boardP.y >> FX; }
    if (snap) camYaw = want;
    else camYaw = (camYaw + (sk.state == SS_AIR ? d / 16 : d / 10)) & 4095;
    sy = isin(camYaw); cy = icos(camYaw);
    ay = feet + (sk.state == SS_BAIL ? 40 : 90);
    if (sk.state == SS_LIP) { ay = feet + 60; h += 60; dist += 40; }   /* auf der Kante: etwas von oben */
    if (sk.state == SS_AIR && sk.vert) {
        /* ueber der Kante: die Kamera bleibt unten und schaut hinauf, der Skater bleibt im Bild */
        if (!camInVert) { camVertY = feet; camInVert = 1; }
        camAy = feet + 40;
        ay = camAy;
        feet = camVertY - 70 - h;                    /* Auge 70 cm unter der Kante */
        dist += 70;
    } else {
        camInVert = 0;
        if (snap) camAy = ay;
        else camAy += (ay - camAy) / 3;
        ay = camAy;
    }
    /* Sicht nach hinten pruefen: 6 Proben vom Skater zur gewuenschten Kameraposition */
    ex = ax - ((sy * dist) >> 12);
    ez = az - ((cy * dist) >> 12);
    ey = feet + h;
    for (i = 1; i <= 6; i++) {
        long qx = ax + (ex - ax) * i / 6, qz = az + (ez - az) * i / 6, qy = ay + (ey - ay) * i / 6;
        int top = (qx < 30 || qz < 30 || qx > park->w - 30 || qz > park->d - 30) ? 30000 : solid_top(qx, qz);
        if (top + 40 <= qy) continue;
        if (top + 40 - feet < 170) { ey = top + 40 > ey ? top + 40 : ey; continue; }   /* darueber hinweg */
        /* zu hoch: naeher heran, bei einer Wand direkt hinter dem Skater von oben */
        dist = dist * (i - 1) / 6;
        if (dist < 70) { dist = 50; h = 230; }
        ex = ax - ((sy * dist) >> 12);
        ez = az - ((cy * dist) >> 12);
        if (ey < feet + h) ey = feet + h;
        break;
    }
    if (snap || dist < camDist) camDist = dist;                 /* heran sofort, weg langsam */
    else camDist += (dist - camDist) / 8;
    if (snap) camEy = ey;
    else camEy += (ey - camEy) / 4;
    camE.x = ax - ((sy * camDist) >> 12);
    camE.z = az - ((cy * camDist) >> 12);
    i = solid_top(camE.x, camE.z);                              /* nie im Boden */
    if (camEy < i + 30) camEy = i + 30;
    camE.y = camEy;
    camA.x = ax + ((sy * 60) >> 12);
    camA.z = az + ((cy * 60) >> 12);
    camA.y = ay;
    if (camShake > 0) {
        camE.y += rnd(camShake * 2 + 1) - camShake;
        camA.x += rnd(camShake + 1) - camShake / 2;
        camShake -= 1 + camShake / 6;
    }
}

/* Kamera frei setzen (Vorspann, Menues): Auge und Ziel in cm, Physik */
static void cam_set(long ex, long ey, long ez, long ax, long ay, long az)
{
    v_set(&camE, ex, ey, ez);
    v_set(&camA, ax, ay, az);
}

static void cam_apply(void)
{
    VECTOR e, a;
    e.vx = camE.x; e.vy = -camE.y; e.vz = camE.z;
    a.vx = camA.x; a.vy = -camA.y; a.vz = camA.z;
    r3d_camera_lookat(&e, &a);
}

/* ---------------------------------------------------------------- Teilchen */

/* fx.png: 16 x 16-Zellen Funke, Staub, Tropfen, Schein */
enum { FXK_SPARK, FXK_DUST, FXK_DROP, FXK_GLOW };
#define NFX 96
typedef struct { short x, y, z, vx, vy, vz; u_char kind, life, size, pad; } Fx;   /* Tempo in 1/16 cm je Bild */
static Fx fx[NFX];
static int fxNext;
static GfxTexture fxTex, hudTex, fontTex, logoTex;

static void fx_add(int kind, long x, long y, long z, int vx, int vy, int vz, int life, int size)
{
    Fx *f = &fx[fxNext];
    fxNext = (fxNext + 1) % NFX;
    f->x = (short)x; f->y = (short)y; f->z = (short)z;
    f->vx = (short)vx; f->vy = (short)vy; f->vz = (short)vz;
    f->kind = (u_char)kind; f->life = (u_char)life; f->size = (u_char)size;
}

static void fx_clear(void) { int i; for (i = 0; i < NFX; i++) fx[i].life = 0; }

/* Position mit 1/16 cm fuer ruhige Bahnen waere schoener, reicht aber so: cm plus Tempo/16 */
static void fx_tick(void)
{
    int i;
    for (i = 0; i < NFX; i++) {
        Fx *f = &fx[i];
        if (!f->life) continue;
        f->life--;
        f->x = (short)(f->x + (f->vx >> 4));
        f->y = (short)(f->y + (f->vy >> 4));
        f->z = (short)(f->z + (f->vz >> 4));
        if (f->kind == FXK_DUST) { f->vx = (short)(f->vx * 7 / 8); f->vz = (short)(f->vz * 7 / 8); f->vy = (short)(f->vy + 1); }
        else f->vy = (short)(f->vy - (f->kind == FXK_DROP ? 14 : 10));
    }
}

/* Viereck zum Betrachter im Raum; semi: 0 = deckend, 1 = halb, 2 = hell dazu. wk skaliert die Breite (Drehen) */
static void bill(const GfxTexture *t, int u, int v, int w, int h, long x, long y, long z, int size, int wk,
                 u_char r, u_char g, u_char b, int semi)
{
    VECTOR p;
    POLY_FT4 *q;
    int sx, sy, d, hw, hh;
    p.vx = x; p.vy = -y; p.vz = z;
    d = r3d_project(&p, &sx, &sy);
    if (d < 40 || d > 4000) return;
    hh = size * r3d_projection() / d;
    hw = (hh * w / h) * wk >> 12;
    if (hh < 1 || hh > 200) return;
    if (sx + hw < 0 || sx - hw >= GFX_SCREEN_W || sy + hh < 0 || sy - hh >= GFX_SCREEN_H) return;
    q = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!q) return;
    setPolyFT4(q);
    setXY4(q, sx - hw, sy - hh, sx + hw, sy - hh, sx - hw, sy + hh, sx + hw, sy + hh);
    setUVWH(q, t->u + u, t->v + v, w - 1, h - 1);
    q->clut = t->clut;
    q->tpage = t->tpage;
    setRGB0(q, r, g, b);
    if (semi) { setSemiTrans(q, 1); q->tpage = (u_short)((t->tpage & ~0x60) | ((semi - 1) << 5)); }
    addPrim(gfx_ot() + r3d_ot_index(d), q);
}

static void fx_draw(void)
{
    static const u_char col[4][3] = { { 128, 110, 70 }, { 92, 86, 76 }, { 80, 110, 128 }, { 128, 120, 90 } };
    int i;
    for (i = 0; i < NFX; i++) {
        const Fx *f = &fx[i];
        int k, s;
        if (!f->life) continue;
        k = f->kind;
        s = f->size;
        if (k == FXK_DUST) s += (30 - f->life) / 2;
        bill(&fxTex, k * 16, 0, 16, 16, f->x, f->y, f->z, s, 4096, col[k][0], col[k][1], col[k][2], k == FXK_DUST || k == FXK_DROP ? 1 : 2);
    }
}

/* Effekte zu den Ereignissen der Physik */
static void fx_events(void)
{
    long x = sk.p.x >> FX, y = sk.p.y >> FX, z = sk.p.z >> FX;
    int i;
    if (sk.events & SE_SPARK)
        for (i = 0; i < 2; i++)
            fx_add(FXK_SPARK, x, y + 2, z, -(int)(sk.v.x >> 5) + rnd(160) - 80, rnd(120) + 40, -(int)(sk.v.z >> 5) + rnd(160) - 80, 10 + rnd(8), 3);
    if (sk.events & (SE_LAND | SE_BAIL)) {
        for (i = 0; i < 6; i++)
            fx_add(FXK_DUST, x + rnd(30) - 15, y + 4, z + rnd(30) - 15, rnd(200) - 100, rnd(24), rnd(200) - 100, 30, 8);
        if (sk.events & SE_BAIL) camShake = 8;
        else if (sk.airT > 50) camShake = 4;
    }
    if (sk.events & SE_WALL) camShake = 5;
}

/* ================================================================ 09 Schrift und Anzeige */
/*
 * font.png: Zeichen 32..127 in Zellen 8 x 12, 16 je Zeile, weisse Tinte mit Schatten, Breiten in
 * skatefont.h. Kleine Schrift: ein SPRT je Zeichen, die Texture Page setzt ein DR_TPAGE je
 * benutzter Ebene (txt_flush). Grosse Schrift: POLY_FT4 in doppelter Groesse (mit eigener Page).
 * OT-Ebenen 0..15 gehoeren der Anzeige (0 = ganz vorn): 0 Abblenden, 1 Text, 2 Bilder, 3 Flaechen.
 */
#include "skatefont.h"

enum { TC_WHITE, TC_DIM, TC_YELLOW, TC_GREEN, TC_RED, TC_BLUE, TC_ORANGE, TC_GREY };
static const u_char tcol[8][3] = { { 128, 128, 128 }, { 92, 92, 100 }, { 128, 118, 40 }, { 70, 128, 70 },
                                   { 128, 56, 48 }, { 80, 110, 128 }, { 128, 84, 30 }, { 60, 60, 66 } };
static u_char txtUsed[16];
#define ZT 1                                /* Text */
#define ZI 2                                /* Bilder */
#define ZP 3                                /* Flaechen */

static int glyph_w(int c) { return c >= 32 && c < 128 ? fontW[c - 32] + 1 : 0; }

static int txt_width(const char *s)
{
    int w = 0, best = 0;
    for (; *s; s++) {
        if (*s == '\n') { if (w > best) best = w; w = 0; continue; }
        w += glyph_w((u_char)*s);
    }
    if (w > best) best = w;
    return best > 0 ? best - 1 : 0;
}

static int txt_draw(int x, int y, const char *s, int col, int z)
{
    int x0 = x, r = tcol[col][0], g = tcol[col][1], b = tcol[col][2];
    for (; *s; s++) {
        int c = (u_char)*s;
        SPRT *p;
        if (c == '\n') { x = x0; y += 12; continue; }
        if (c < 32 || c > 127) continue;
        if (c != ' ' && x > -8 && x < GFX_SCREEN_W && y > -12 && y < GFX_SCREEN_H) {
            p = (SPRT *)gfx_alloc(sizeof(SPRT));
            if (!p) break;
            setSprt(p);
            setXY0(p, x, y);
            setWH(p, 8, 12);
            setUV0(p, fontTex.u + ((c - 32) & 15) * 8, fontTex.v + ((c - 32) >> 4) * 12);
            p->clut = fontTex.clut;
            setRGB0(p, r, g, b);
            addPrim(gfx_ot() + z, p);
        }
        x += glyph_w(c);
    }
    txtUsed[z] = 1;
    return x - x0;
}
static void txt_center(int cx, int y, const char *s, int col, int z) { txt_draw(cx - txt_width(s) / 2, y, s, col, z); }
static void txt_right(int xr, int y, const char *s, int col, int z) { txt_draw(xr - txt_width(s), y, s, col, z); }

static void txt_flush(void)
{
    int z;
    for (z = 0; z < 16; z++) {
        DR_TPAGE *tp;
        if (!txtUsed[z]) continue;
        txtUsed[z] = 0;
        tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
        if (!tp) return;
        setDrawTPage(tp, 0, 1, fontTex.tpage);
        addPrim(gfx_ot() + z, tp);
    }
}

/* grosse Schrift (doppelt), Farbe als r, g, b */
static int big_width(const char *s) { return txt_width(s) * 2; }
static void big_draw(int x, int y, const char *s, int r, int g, int b, int z)
{
    for (; *s; s++) {
        int c = (u_char)*s;
        POLY_FT4 *p;
        if (c < 32 || c > 127) continue;
        if (c != ' ' && x > -16 && x < GFX_SCREEN_W) {
            int u = fontTex.u + ((c - 32) & 15) * 8, v = fontTex.v + ((c - 32) >> 4) * 12;
            p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
            if (!p) return;
            setPolyFT4(p);
            setXYWH(p, x, y, 16, 24);
            setUVWH(p, u, v, 7, 11);
            p->tpage = fontTex.tpage;
            p->clut = fontTex.clut;
            setRGB0(p, r, g, b);
            addPrim(gfx_ot() + z, p);
        }
        x += glyph_w(c) * 2;
    }
}
static void big_center(int cx, int y, const char *s, int col, int z)
{
    big_draw(cx - big_width(s) / 2, y, s, tcol[col][0], tcol[col][1], tcol[col][2], z);
}

/* Ausschnitt aus hud.png, auf w x h gestreckt; semi wie bei bill() */
static void hud_pic(int u, int v, int tw, int th, int x, int y, int w, int h, int r, int g, int b, int semi, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    setXYWH(p, x, y, w, h);
    setUVWH(p, hudTex.u + u, hudTex.v + v, tw - 1, th - 1);
    p->tpage = hudTex.tpage;
    p->clut = hudTex.clut;
    setRGB0(p, r, g, b);
    if (semi) { setSemiTrans(p, 1); p->tpage = (u_short)((hudTex.tpage & ~0x60) | ((semi - 1) << 5)); }
    addPrim(gfx_ot() + z, p);
}

/* Gesicht eines Skaters (hud.png 32 x 32 ab y 64) */
static void hud_face(int who, int x, int y, int size, int dim)
{
    int c = dim ? 50 : 128;
    hud_pic(who * 32, 64, 32, 32, x, y, size, size, c, c, c, 0, ZI);
}

/* Buchstabe B R E T T (hud.png oben) */
static void hud_letter(int i, int x, int y, int size, int on)
{
    static const u_char col[5] = { 0, 1, 2, 3, 3 };
    if (on) hud_pic(col[i] * 32, 0, 32, 32, x, y, size, size, 128, 128, 128, 0, ZI);
    else hud_pic(col[i] * 32, 0, 32, 32, x, y, size, size, 40, 40, 44, 1, ZI);
}

/* Gleichgewicht: Balken mit Zeiger; vertikal fuer Manual und Lip, waagerecht fuer Grinds */
static void hud_balance(int vertical, int bal)
{
    int off = bal * 30 / 4096;
    if (!vertical) {
        /* ueber dem Kopf des Skaters */
        VECTOR hp;
        int x = 128, y = 60, sx, sy;
        hp.vx = (sk.p.x >> FX) + ((sk.u.x * 205) >> 12);
        hp.vy = -((sk.p.y >> FX) + ((sk.u.y * 205) >> 12));
        hp.vz = (sk.p.z >> FX) + ((sk.u.z * 205) >> 12);
        if (r3d_project(&hp, &sx, &sy) > 40) { x = clampi(sx - 32, 8, GFX_SCREEN_W - 72); y = clampi(sy - 12, 30, 150); }
        hud_pic(66, 32, 7, 11, x + 32 - off - 3, y - 2, 7, 11, 128, 128, 128, 0, ZI);
        hud_pic(0, 32, 64, 8, x, y, 64, 8, 128, 128, 128, 0, ZI);
    } else {
        POLY_FT4 *p;
        int x = 212, y = 84;
        int k;
        for (k = 0; k < 2; k++) {
            /* gedreht: das linke Ende des Bildes liegt unten */
            int u = hudTex.u + (k ? 66 : 0), v = hudTex.v + 32, tw = k ? 7 : 64, th = k ? 11 : 8;
            int x0 = k ? x - 2 : x, y0 = k ? y + 32 + off - 3 : y, w = k ? 11 : 8, h = k ? 7 : 64;
            p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
            if (!p) return;
            setPolyFT4(p);
            setXYWH(p, x0, y0, w, h);
            setUV4(p, u + tw - 1, v, u + tw - 1, v + th - 1, u, v, u, v + th - 1);
            p->tpage = hudTex.tpage;
            p->clut = hudTex.clut;
            setRGB0(p, 128, 128, 128);
            addPrim(gfx_ot() + ZI, p);
        }
    }
}

/* Namen der Tricks der laufenden Combo, hoechstens zwei Zeilen, vorne gekuerzt */
static void hud_combo_names(int y)
{
    char line[2][96], name[40];
    int i, first = 0, total, l;
    for (;;) {
        line[0][0] = line[1][0] = 0;
        l = 0;
        if (first > 0) str_cat(line[0], 96, "... + ");
        for (i = first; i < combo.n; i++) {
            combo_name(&combo.e[i], name, sizeof name);
            if (i > first) str_cat(line[l], 96, " + ");
            if (txt_width(line[l]) + txt_width(name) > 300 && l == 0 && i > first) l = 1;
            str_cat(line[l], 96, name);
        }
        total = txt_width(line[1]);
        if (total <= 300 || first >= combo.n - 1) break;
        first++;
    }
    if (line[1][0]) { txt_center(160, y - 12, line[0], TC_WHITE, ZT); txt_center(160, y, line[1], TC_WHITE, ZT); }
    else txt_center(160, y, line[0], TC_WHITE, ZT);
}

static int frameNo;

/* alles waehrend der Runde */
static void hud_run(int showTime)
{
    char b[48];
    int i;
    /* Punkte und Spezialbalken */
    b[0] = 0; str_pts(b, sizeof b, sessScore);
    big_draw(10, 8, b, 128, 128, 128, ZT);
    hud_bar(11, 34, 84, 5, special, 4096, SPECIAL_ON ? ((frameNo & 8) ? 255 : 200) : 80,
            SPECIAL_ON ? ((frameNo & 8) ? 230 : 150) : 150, SPECIAL_ON ? 40 : 230, ZP);
    /* Zeit */
    if (showTime) {
        int left = (SESSION_STEPS - sessT + 59) / 60;
        b[0] = 0;
        str_num(b, sizeof b, left / 60); str_cat(b, sizeof b, ":");
        if (left % 60 < 10) str_cat(b, sizeof b, "0");
        str_num(b, sizeof b, left % 60);
        if (left <= 10 && (frameNo & 16)) big_draw(310 - big_width(b), 8, b, 128, 50, 40, ZT);
        else big_draw(310 - big_width(b), 8, b, 128, 128, 128, ZT);
        /* Buchstaben */
        for (i = 0; i < 5; i++) hud_letter(i, 118 + i * 17, 9, 16, (lettersGot >> i) & 1);
    } else txt_right(310, 10, "FREIES FAHREN", TC_DIM, ZT);
    /* Gleichgewicht */
    if (sk.state == SS_GRIND) hud_balance(0, sk.bal);
    else if (sk.state == SS_MANUAL || sk.state == SS_LIP) hud_balance(1, sk.bal);
    /* Combo */
    if (combo.n > 0) {
        hud_combo_names(196);
        b[0] = 0; str_pts(b, sizeof b, combo.base); str_cat(b, sizeof b, " X "); str_num(b, sizeof b, combo.n);
        big_center(160, 210, b, TC_YELLOW, ZT);
    } else if (lastBankT < 80 && lastBank > 0) {
        b[0] = 0;
        if (lastBankFail) { big_center(160, 210, "GEST]RZT!", TC_RED, ZT); }
        else { str_cat(b, sizeof b, "+"); str_pts(b, sizeof b, lastBank); big_center(160, 210, b, TC_GREEN, ZT); }
    }
    /* Luecke */
    if (gapMsg >= 0) {
        b[0] = 0;
        str_cat(b, sizeof b, park->gaps[gapMsg].name);
        txt_center(160, 30, b, TC_YELLOW, ZT);
        b[0] = 0;
        if (gapMsgNew) str_cat(b, sizeof b, "NEUE L}CKE!  ");
        str_cat(b, sizeof b, "+"); str_num(b, sizeof b, park->gaps[gapMsg].pts);
        txt_center(160, 42, b, gapMsgNew ? TC_ORANGE : TC_DIM, ZT);
    }
    /* Ziel geschafft */
    if (goalMsg >= 0 && goalMsgT < 200) {
        int y = 92, w = txt_width(park->goals[goalMsg].text) + 24;
        if (w < 180) w = 180;
        big_center(160, y, "ZIEL GESCHAFFT!", (frameNo & 8) ? TC_GREEN : TC_YELLOW, ZT);
        txt_center(160, y + 28, park->goals[goalMsg].text, TC_WHITE, ZT);
        gfx_rect_alpha(160 - w / 2, y - 6, w, 50, 0, 0, 0, ZP);
    }
}

/* Dinge im Park: Buchstaben drehen sich, Aufkleber und Sammeldinge (Duschhahn, Paket, Taube) schweben */
static void items_draw(void)
{
    int i;
    for (i = 0; i < park->nitems && i < MAX_ITEMS; i++) {
        const SkItem *it = &park->items[i];
        long dx = it->x - camE.x, dz = it->z - camE.z;
        int wk = icos((frameNo * 40 + i * 300) & 4095), bob = isin((frameNo * 50 + i * 500) & 4095) * 6 >> 12;
        if (itemGot[i] || iabs(dx) + iabs(dz) > 3200) continue;
        if (it->kind == IT_LETTER) {
            static const u_char col[5] = { 0, 1, 2, 3, 3 };
            if (sessFree) continue;
            bill(&hudTex, col[it->group] * 32, 0, 32, 32, it->x, it->y + bob, it->z, 30, iabs(wk) < 600 ? 600 : iabs(wk), 128, 128, 128, 0);
        } else if (it->kind == IT_STICKER) {
            bill(&hudTex, 128, 0, 32, 32, it->x, it->y + bob, it->z, 28, iabs(wk) < 600 ? 600 : iabs(wk), 128, 128, 128, 0);
        } else {
            static const u_char cu[3] = { 160, 224, 96 }, cv[3] = { 0, 0, 32 };
            int k = park->collect < 3 ? park->collect : 0;
            bill(&hudTex, cu[k], cv[k], 32, 32, it->x, it->y + bob, it->z, 22, 4096, 128, 128, 128, 0);
        }
        bill(&fxTex, 48, 0, 16, 16, it->x, it->y + bob, it->z, 44, 4096, 60, 56, 40, 2);
    }
}

/* aufgescheuchte Tauben fliegen davon */
#define NBIRD 8
typedef struct { short x, y, z, vx, vy, vz; u_char life, pad; } Bird;   /* Tempo in 1/16 cm je Bild */
static Bird birds[NBIRD];

static void birds_draw(void)
{
    int i;
    for (i = 0; i < NBIRD; i++) {
        const Bird *b = &birds[i];
        int flap = ((frameNo + i * 3) & 4) ? 4096 : 2600;
        if (b->life) bill(&hudTex, 96, 32, 32, 32, b->x, b->y, b->z, 16, flap, 128, 128, 128, 0);
    }
}

/* Lampen leuchten am Abend */
static void lamps_draw(void)
{
    int i;
    if (!park->evening) return;
    for (i = 0; i < park->nprops; i++) {
        const SkProp *p = &park->props[i];
        long dx = p->x - camE.x, dz = p->z - camE.z;
        if (p->model != PR_LATERNE || iabs(dx) + iabs(dz) > 3600) continue;
        bill(&fxTex, 48, 0, 16, 16, p->x, p->y + 355, p->z, 80, 4096, 110, 86, 44, 2);
        bill(&fxTex, 48, 0, 16, 16, p->x, p->y + 355, p->z, 30, 4096, 120, 110, 80, 2);
    }
}

/* Sammeldinge: beim Einsammeln ein Effekt je Park; aufgedrehte Duschen spritzen, solange man nahe ist */
static void collect_tick(void)
{
    int i;
    for (i = 0; i < NBIRD; i++) {
        Bird *b = &birds[i];
        if (!b->life) continue;
        b->life--;
        b->x = (short)(b->x + (b->vx >> 4)); b->y = (short)(b->y + (b->vy >> 4)); b->z = (short)(b->z + (b->vz >> 4));
        b->vy = (short)(b->vy + 3);
    }
    if (itemEvent == 3) {
        const SkItem *it = &park->items[itemEventIdx];
        int k;
        if (park->collect == 2) {
            for (k = 0; k < 5; k++) {
                Bird *b = &birds[(itemEventIdx * 5 + k) % NBIRD];
                int a = (k * 819 + rnd(300)) & 4095;
                b->x = (short)(it->x + rnd(40) - 20); b->y = (short)it->y; b->z = (short)(it->z + rnd(40) - 20);
                b->vx = (short)(isin(a) * 60 >> 12); b->vz = (short)(icos(a) * 60 >> 12); b->vy = (short)(30 + rnd(30));
                b->life = (u_char)(70 + rnd(30));
            }
            for (k = 0; k < 8; k++) fx_add(FXK_DUST, it->x + rnd(30) - 15, it->y, it->z + rnd(30) - 15, rnd(80) - 40, 20 + rnd(30), rnd(80) - 40, 24, 5);
        } else if (park->collect == 1) {
            for (k = 0; k < 10; k++) fx_add(FXK_SPARK, it->x, it->y, it->z, rnd(160) - 80, 60 + rnd(80), rnd(160) - 80, 18 + rnd(10), 4);
        }
    }
    if (park->collect != 0) return;
    for (i = 0; i < park->nitems && i < MAX_ITEMS; i++) {
        const SkItem *it = &park->items[i];
        long dx = it->x - camE.x, dz = it->z - camE.z;
        if (it->kind != IT_COLLECT || !itemGot[i] || (frameNo & 1) || iabs(dx) + iabs(dz) > 1800) continue;
        fx_add(FXK_DROP, it->x + rnd(16) - 8, it->y + 100, it->z + rnd(16) - 8, rnd(60) - 30, -40, rnd(60) - 30, 24, 4);
    }
}

/* ================================================================ 10 Ton, Spielstand, Menues, Ablauf */

/* ---------------------------------------------------------------- Geraeusche und Musik */

static SoundSample sndRoll, sndGrind, sndOllie, sndLand, sndBail, sndWall, sndEdge, sndFlip, sndLetter,
                   sndSticker, sndShower, sndParcel, sndPigeons, sndGap, sndGoal, sndWhistle, sndMove, sndSelect;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackPark[3] = { XATRACK_FREIBAD, XATRACK_BAHNHOF, XATRACK_MARKT };
#define VOICE_ROLL  (SOUND_FX_VOICES)
#define VOICE_GRIND (SOUND_FX_VOICES + 1)
static int loopsOn, musicNow = -1;

static void sfx(const SoundSample *s, int vol) { if (save.sfx) sound_fx(s, vol); }

/* 0 = Titel, 1.. = Musik eines Parks */
static void music_to(int t)
{
    if (t == musicNow) return;
    musicNow = t;
    music_stop();
    if (save.music) music_play(t == 0 ? &trackTitle : &trackPark[(t - 1) % 3], 1);
}

static void loops_start(void)
{
    sound_play(&sndRoll, VOICE_ROLL, 0);
    sound_play(&sndGrind, VOICE_GRIND, 0);
    loopsOn = 1;
}
static void loops_stop(void)
{
    if (!loopsOn) return;
    sound_stop(VOICE_ROLL);
    sound_stop(VOICE_GRIND);
    loopsOn = 0;
}
/* Rollen nach Tempo (auf Rasen dumpfer), Grinden laut */
static void loops_update(void)
{
    int v = (int)(sk_speed() * 15 / 32), roll = 0, gr = 0;
    if (!loopsOn) return;
    if (save.sfx && (sk.state == SS_RIDE || sk.state == SS_MANUAL) && sk.grounded) roll = clampi(v * 9, 0, sk.grass ? 0x1400 : 0x2600);
    if (save.sfx && sk.state == SS_GRIND) gr = 0x2a00;
    sound_set_volume(VOICE_ROLL, roll, roll);
    sound_set_speed(VOICE_ROLL, &sndRoll, (sk.grass ? 1800 : 2600) + clampi(v * 3, 0, 3000));
    sound_set_volume(VOICE_GRIND, gr, gr);
    sound_set_speed(VOICE_GRIND, &sndGrind, 3300 + clampi(v * 2, 0, 1500));
}

static void sound_events(void)
{
    int e = sk.events;
    if (e & SE_OLLIE) sfx(&sndOllie, 0x3000);
    if (e & SE_LAND) sfx(&sndLand, 0x3400);
    if (e & SE_BAIL) sfx(&sndBail, 0x3800);
    if (e & (SE_GRIND | SE_LIP)) sfx(&sndEdge, 0x3000);
    if (e & SE_WALL) sfx(&sndWall, 0x2c00);
    if (e & SE_FLIP) sfx(&sndFlip, 0x2000);
    if (e & SE_REVERT) sfx(&sndWall, 0x1800);
    if (itemEvent == 1) sfx(&sndLetter, 0x3000);
    else if (itemEvent == 2) sfx(&sndSticker, 0x3400);
    else if (itemEvent == 3) sfx(park->collect == 2 ? &sndPigeons : park->collect == 1 ? &sndParcel : &sndShower, 0x3000);
    if (gapEvent) sfx(&sndGap, 0x2c00);
    if (goalEvent) sfx(&sndGoal, 0x3400);
}

/* ---------------------------------------------------------------- Spielstand */

static const CardSave saveFile = { "BESLES-99999BRETTSP", "BRETTSPIEL", (u_long *)ASSET_ICON };

static void save_defaults(void)
{
    u_char *p = (u_char *)&save;
    int i;
    for (i = 0; i < (int)sizeof save; i++) p[i] = 0;
    save.magic[0] = 'B'; save.magic[1] = 'R'; save.magic[2] = 'T'; save.magic[3] = '1';
    save.music = 1;
    save.sfx = 1;
}
static void save_load(void)
{
    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK ||
        save.magic[0] != 'B' || save.magic[1] != 'R' || save.magic[2] != 'T' || save.magic[3] != '1') save_defaults();
    camMode = save.cam % CAM_COUNT;
}
static void save_store(void)
{
    save.cam = (u_char)camMode;
    card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
}

/* ---------------------------------------------------------------- Laden */

static void load_assets(void)
{
    static const u_long *const propData[PR_COUNT] = { PROP_ASSETS };
    int i;
    gfx_load_tim((u_long *)ASSET_ATLAS, &atlasTex);
    gfx_load_tim((u_long *)ASSET_FONT, &fontTex);
    gfx_load_tim((u_long *)ASSET_HUD, &hudTex);
    gfx_load_tim((u_long *)ASSET_FX, &fxTex);
    gfx_load_tim((u_long *)ASSET_LOGO, &logoTex);
    for (i = 0; i < PR_COUNT; i++) mesh_load(&propMesh[i], (u_long *)propData[i]);
    mesh_load(&skMesh[0], (u_long *)ASSET_NELE);
    mesh_load(&skMesh[1], (u_long *)ASSET_KALLE);
    mesh_load(&skMesh[2], (u_long *)ASSET_HORST);
    mesh_load(&boardMesh[0], (u_long *)ASSET_BRETT_NELE);
    mesh_load(&boardMesh[1], (u_long *)ASSET_BRETT_KALLE);
    mesh_load(&boardMesh[2], (u_long *)ASSET_BRETT_HORST);
    /* Skater und Brett vor ihren Schatten und vor dem Boden, auf dem sie stehen */
    for (i = 0; i < 3; i++) { mesh_set_sort(&skMesh[i], R3D_SORT_AVG, -6); mesh_set_sort(&boardMesh[i], R3D_SORT_NEAR, -4); }
    sound_load_vag((u_char *)ASSET_ROLLEN, &sndRoll);
    sound_load_vag((u_char *)ASSET_GRIND, &sndGrind);
    sound_load_vag((u_char *)ASSET_OLLIE, &sndOllie);
    sound_load_vag((u_char *)ASSET_LANDUNG, &sndLand);
    sound_load_vag((u_char *)ASSET_STURZ, &sndBail);
    sound_load_vag((u_char *)ASSET_WAND, &sndWall);
    sound_load_vag((u_char *)ASSET_KANTE, &sndEdge);
    sound_load_vag((u_char *)ASSET_FLIP, &sndFlip);
    sound_load_vag((u_char *)ASSET_BUCHSTABE, &sndLetter);
    sound_load_vag((u_char *)ASSET_AUFKLEBER, &sndSticker);
    sound_load_vag((u_char *)ASSET_DUSCHE, &sndShower);
    sound_load_vag((u_char *)ASSET_PAKET, &sndParcel);
    sound_load_vag((u_char *)ASSET_TAUBEN, &sndPigeons);
    sound_load_vag((u_char *)ASSET_LUECKE, &sndGap);
    sound_load_vag((u_char *)ASSET_ZIEL, &sndGoal);
    sound_load_vag((u_char *)ASSET_PFIFF, &sndWhistle);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

/* einen Park laden: Kollision, Meshes, Licht und Nebel */
static int parkBuilt = -1;
static void park_enter(int no)
{
    if (parkBuilt != no) {
        park_load(no);
        world_build();
        parkBuilt = no;
    }
    r3d_set_fog(park->fogNear, park->fogFar, park->fog[0], park->fog[1], park->fog[2]);
    r3d_set_draw_distance(park->fogFar + 200);
    gfx_set_clear_color(park->fog[0], park->fog[1], park->fog[2]);
}

/* ---------------------------------------------------------------- Zeichnen */

static void draw_scene(int withSkater)
{
    r3d_horizon(park->sky[0], park->sky[1], park->sky[2], park->fog[0], park->fog[1], park->fog[2]);
    world_draw();
    props_draw();
    lamps_draw();
    items_draw();
    birds_draw();
    if (withSkater) {
        skater_draw();
        board_draw();
        shadow_draw();
    }
    fx_draw();
}

/* dunkle Flaeche mit hellem Rand */
static void panel(int x, int y, int w, int h)
{
    hud_line(x, y, x + w - 1, y, 240, 210, 120, ZP);
    hud_line(x, y + h - 1, x + w - 1, y + h - 1, 240, 210, 120, ZP);
    hud_line(x, y, x, y + h - 1, 240, 210, 120, ZP);
    hud_line(x + w - 1, y, x + w - 1, y + h - 1, 240, 210, 120, ZP);
    gfx_rect_alpha(x, y, w, h, 0, 0, 0, ZP + 1);
    gfx_rect_alpha(x + 2, y + 2, w - 4, h - 4, 0, 0, 0, ZP + 1);
}

/* Liste untereinander, die Auswahl gelb mit Pfeil */
static void menu_draw(int cx, int y, const char *const *it, int n, int sel)
{
    int i;
    for (i = 0; i < n; i++) {
        if (i == sel) {
            int w = txt_width(it[i]);
            txt_draw(cx - w / 2 - 12 - ((frameNo >> 3) & 1), y + i * 16, ">", TC_YELLOW, ZT);
            txt_center(cx, y + i * 16, it[i], TC_YELLOW, ZT);
        } else txt_center(cx, y + i * 16, it[i], TC_WHITE, ZT);
    }
}
static int menu_move(int sel, int n)
{
    if (pad_repeat(0, PADLup)) { sel = (sel + n - 1) % n; sfx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown)) { sel = (sel + 1) % n; sfx(&sndMove, 0x2000); }
    return sel;
}
#define OK_PRESSED   (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart))
#define BACK_PRESSED (pad_pressed(0, PADRup))

/* Liste der Ziele: geschafft (je) = Haken, in dieser Runde = gruen */
static void goals_list(int x, int y, int run)
{
    int g;
    for (g = 0; g < park->ngoals; g++) {
        int done = (save.goals[parkNo] >> g) & 1, now = (goalsRun >> g) & 1;
        txt_draw(x, y + g * 12, done ? "*" : "-", now ? TC_GREEN : done ? TC_YELLOW : TC_DIM, ZT);
        txt_draw(x + 10, y + g * 12, park->goals[g].text, run && now ? TC_GREEN : done ? TC_WHITE : TC_DIM, ZT);
    }
}

/* Kamera kreist langsam um einen Punkt (Titel, Vorspann) */
static void cam_orbit(long cx, long cy, long cz, long r, long h, int ang)
{
    cam_set(cx + ((isin(ang) * r) >> 12), cy + h, cz + ((icos(ang) * r) >> 12), cx, cy + 60, cz);
}

/* ---------------------------------------------------------------- Zustaende */

enum { S_TITLE, S_MAIN, S_SKATER, S_PARK, S_OPTIONS, S_INTRO, S_RUN, S_PAUSE, S_END };
static int state, stateT, sel, careerMode, endPhase;
static long endBest;
static int  endNewRecord, endParkOpen, endSkaterOpen, goalsBefore;

static void to_state(int s) { state = s; stateT = 0; sel = 0; }

static void to_title(void)
{
    loops_stop();
    park_enter(0);
    music_to(0);
    to_state(S_TITLE);
}

/* Runde beginnen: Skater an den Start, Kamera dahinter */
static void run_start(void)
{
    int i;
    session_start(!careerMode);
    sk_stats(skWho);
    sk_place(park->spawnX, 0, park->spawnZ, park->spawnYaw);
    fig_setup(skWho);
    fx_clear();
    for (i = 0; i < NBIRD; i++) birds[i].life = 0;
    camYaw = park->spawnYaw & 4095;
    cam_update(1);
    goalsBefore = goals_total();
    endParkOpen = -1;
    endSkaterOpen = skater_open(2);
    loops_start();
    music_to(park->music);
    to_state(S_RUN);
}

static void title_frame(void)
{
    cam_orbit(park->w / 2, 0, park->d / 2, 1900, 760, stateT * 3);
    cam_apply();
    draw_scene(0);
    gfx_sprite(&logoTex, 160 - logoTex.w / 2, 46, ZI);
    txt_center(160, 110, "KESSELHEIM, SOMMER 1989", TC_WHITE, ZT);
    if ((stateT >> 4) & 1) txt_center(160, 176, "DR]CKE START", TC_YELLOW, ZT);
    if (stateT > 20 && OK_PRESSED) { sfx(&sndSelect, 0x2c00); to_state(S_MAIN); }
}

static void main_frame(void)
{
    static const char *const it[3] = { "KARRIERE", "FREIES FAHREN", "EINSTELLUNGEN" };
    cam_orbit(park->w / 2, 0, park->d / 2, 1900, 760, (frameNo * 3) & 4095);
    cam_apply();
    draw_scene(0);
    gfx_sprite(&logoTex, 160 - logoTex.w / 2, 30, ZI);
    panel(100, 110, 120, 66);
    sel = menu_move(sel, 3);
    menu_draw(160, 118, it, 3, sel);
    if (OK_PRESSED) {
        sfx(&sndSelect, 0x2c00);
        if (sel == 2) to_state(S_OPTIONS);
        else { careerMode = sel == 0; to_state(S_SKATER); sel = save.skater % SKATERS; }
    } else if (BACK_PRESSED) to_state(S_TITLE);
}

static void options_frame(void)
{
    char l[3][32];
    const char *it[4];
    int i;
    l[0][0] = l[1][0] = l[2][0] = 0;
    str_cat(l[0], 32, save.music ? "MUSIK: AN" : "MUSIK: AUS");
    str_cat(l[1], 32, save.sfx ? "GER[USCHE: AN" : "GER[USCHE: AUS");
    str_cat(l[2], 32, camMode == CAM_NEAR ? "KAMERA: NAH" : "KAMERA: WEIT");
    for (i = 0; i < 3; i++) it[i] = l[i];
    it[3] = "ZUR]CK";
    cam_orbit(park->w / 2, 0, park->d / 2, 1900, 760, (frameNo * 3) & 4095);
    cam_apply();
    draw_scene(0);
    panel(90, 80, 140, 84);
    big_center(160, 52, "EINSTELLUNGEN", TC_WHITE, ZT);
    sel = menu_move(sel, 4);
    menu_draw(160, 90, it, 4, sel);
    if (OK_PRESSED || pad_pressed(0, PADLleft) || pad_pressed(0, PADLright)) {
        sfx(&sndSelect, 0x2400);
        if (sel == 0) { save.music ^= 1; musicNow = -1; music_to(0); }
        else if (sel == 1) save.sfx ^= 1;
        else if (sel == 2) camMode = (camMode + 1) % CAM_COUNT;
        else if (OK_PRESSED) { save_store(); to_state(S_MAIN); sel = 2; }
    } else if (BACK_PRESSED) { save_store(); to_state(S_MAIN); sel = 2; }
}

static void skater_frame(void)
{
    static const char *const statName[5] = { "TEMPO", "SPRUNG", "DREHEN", "BALANCE", "FLIPS" };
    int i, open;
    const SkaterDef *d;
    if (pad_repeat(0, PADLleft)) { sel = (sel + SKATERS - 1) % SKATERS; sfx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLright)) { sel = (sel + 1) % SKATERS; sfx(&sndMove, 0x2000); }
    cam_orbit(park->w / 2, 0, park->d / 2, 1900, 760, (frameNo * 3) & 4095);
    cam_apply();
    draw_scene(0);
    big_center(160, 18, "WER F[HRT?", TC_WHITE, ZT);
    for (i = 0; i < SKATERS; i++) {
        int x = 64 + i * 96, y = 52, on = skater_open(i);
        hud_face(i, x - 24, y, 48, !on);
        txt_center(x, y + 52, skDefs[i].name, i == sel ? TC_YELLOW : on ? TC_WHITE : TC_GREY, ZT);
        if (i == sel) {
            hud_line(x - 27, y - 3, x + 26, y - 3, 255, 220, 80, ZI);
            hud_line(x - 27, y + 50, x + 26, y + 50, 255, 220, 80, ZI);
            hud_line(x - 27, y - 3, x - 27, y + 50, 255, 220, 80, ZI);
            hud_line(x + 26, y - 3, x + 26, y + 50, 255, 220, 80, ZI);
        }
    }
    d = &skDefs[sel];
    open = skater_open(sel);
    panel(70, 124, 180, 90);
    txt_center(160, 130, d->style, TC_ORANGE, ZT);
    for (i = 0; i < 5; i++) {
        int v = i == 0 ? d->speed : i == 1 ? d->air : i == 2 ? d->spin : i == 3 ? d->balance : d->flip;
        txt_draw(84, 146 + i * 12, statName[i], TC_WHITE, ZT);
        hud_bar(150, 148 + i * 12, 86, 6, v, 10, 90, 170, 240, ZP);
    }
    if (!open) txt_center(160, 220, "FINDE DEN AUFKLEBER IN JEDEM PARK", (frameNo & 16) ? TC_RED : TC_DIM, ZT);
    if (OK_PRESSED && open) {
        sfx(&sndSelect, 0x2c00);
        skWho = sel;
        save.skater = (u_char)sel;
        to_state(S_PARK);
    } else if (BACK_PRESSED) to_state(S_MAIN);
}

static void park_frame(void)
{
    int i;
    char b[48];
    if (PARK_COUNT > 1) sel = menu_move(sel, PARK_COUNT);
    cam_orbit(park->w / 2, 0, park->d / 2, 1900, 760, (frameNo * 3) & 4095);
    cam_apply();
    draw_scene(0);
    big_center(160, 18, careerMode ? "KARRIERE" : "FREIES FAHREN", TC_WHITE, ZT);
    panel(50, 52, 220, 20 + PARK_COUNT * 34);
    for (i = 0; i < PARK_COUNT; i++) {
        int y = 60 + i * 34, open = park_open(i) || !careerMode, c = i == sel ? TC_YELLOW : open ? TC_WHITE : TC_GREY;
        txt_draw(70, y, parks[i].name, c, ZT);
        if (i == sel) txt_draw(58 - ((frameNo >> 3) & 1), y, ">", TC_YELLOW, ZT);
        b[0] = 0;
        if (!park_open(i)) { str_cat(b, sizeof b, "FREI AB "); str_num(b, sizeof b, parkNeed[i]); str_cat(b, sizeof b, " ZIELEN"); }
        else {
            str_cat(b, sizeof b, "ZIELE "); str_num(b, sizeof b, goals_done(i)); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, parks[i].ngoals);
            str_cat(b, sizeof b, "   REKORD "); str_pts(b, sizeof b, save.best[i]);
        }
        txt_draw(70, y + 12, b, open ? TC_DIM : TC_GREY, ZT);
    }
    b[0] = 0;
    str_cat(b, sizeof b, "ALLE ZIELE: "); str_num(b, sizeof b, goals_total());
    txt_center(160, 214, b, TC_DIM, ZT);
    if (OK_PRESSED && (park_open(sel) || !careerMode)) {
        sfx(&sndSelect, 0x2c00);
        park_enter(sel);
        to_state(S_INTRO);
    } else if (BACK_PRESSED) { to_state(S_SKATER); sel = skWho; }
}

/* Vorspann: die Kamera kreist um den Start, dazu Park und Ziele */
static void intro_frame(void)
{
    long r = 900 - clampi(stateT * 4, 0, 500);
    cam_orbit(park->spawnX, 0, park->spawnZ, r, 260 + r / 3, (park->spawnYaw + 2048 + clampi(900 - stateT * 6, 0, 900)) & 4095);
    cam_apply();
    draw_scene(0);
    big_center(160, 14, park->name, TC_WHITE, ZT);
    if (careerMode) {
        panel(24, 44, 272, 16 + park->ngoals * 12);
        goals_list(34, 52, 0);
    } else txt_center(160, 46, "OHNE ZEIT, OHNE ZIELE", TC_DIM, ZT);
    if ((stateT >> 4) & 1) txt_center(160, 214, "X: LOS GEHT'S", TC_YELLOW, ZT);
    if (stateT > 20 && OK_PRESSED) { sfx(&sndSelect, 0x2c00); run_start(); }
    else if (BACK_PRESSED) { to_state(S_PARK); sel = parkNo; }
}

/* ein Logikschritt mit den Eingaben dieses Bildes (ein Druck zaehlt nur im ersten Schritt) */
static void logic_step(u_short held, u_short pressed, u_short released)
{
    inHeld = held; inPressed = pressed; inReleased = released;
    session_step();
    board_tick();
    fig_update();
    fx_events();
    sound_events();
    fx_tick();
    collect_tick();
    cam_update(0);
    stepCount++;
    frameNo++;
    if (lastBankT < 1000) lastBankT++;
}

static u_short pad_mask(int (*fn)(int, u_short))
{
    u_short m = 0;
    int b;
    for (b = 0; b < 16; b++) if (fn(0, (u_short)(1 << b))) m |= (u_short)(1 << b);
    return m;
}

static void end_begin(void);

static void run_frame(int steps)
{
    u_short held = pad_mask(pad_held), pr = pad_mask(pad_pressed), rel = pad_mask(pad_released);
    int i;
    if (pad_pressed(0, PADstart)) { loops_stop(); sfx(&sndMove, 0x2400); to_state(S_PAUSE); return; }
    if (pad_pressed(0, PADselect)) { camMode = (camMode + 1) % CAM_COUNT; }
    for (i = 0; i < steps; i++) {
        logic_step(held, i ? 0 : pr, i ? 0 : rel);
        if (sk_outside()) { sk_place(park->spawnX, 0, park->spawnZ, park->spawnYaw); cam_update(1); }
        if (sessOver) { end_begin(); break; }
    }
    loops_update();
    cam_apply();
    draw_scene(1);
    hud_run(!sessFree);
}

static void pause_frame(void)
{
    static const char *const it[4] = { "WEITER", "NEU STARTEN", "KAMERA WECHSELN", "AUFH\\REN" };
    cam_apply();
    draw_scene(1);
    big_center(160, 8, "PAUSE", TC_WHITE, ZT);
    panel(100, 38, 120, 72);
    sel = menu_move(sel, 4);
    menu_draw(160, 46, it, 4, sel);
    if (careerMode) { panel(24, 116, 272, 12 + park->ngoals * 12); goals_list(34, 122, 1); }
    if (OK_PRESSED) {
        sfx(&sndSelect, 0x2400);
        if (sel == 0 || pad_pressed(0, PADstart)) { loops_start(); state = S_RUN; }
        else if (sel == 1) run_start();
        else if (sel == 2) { camMode = (camMode + 1) % CAM_COUNT; save_store(); }
        else { save_store(); to_title(); to_state(S_MAIN); }
    } else if (BACK_PRESSED) { loops_start(); state = S_RUN; }
}

/* Zeit um: Pfiff, die letzte Combo wurde gewertet; Rekord und Ziele auf die Karte */
static void end_begin(void)
{
    int p;
    loops_stop();
    sfx(&sndWhistle, 0x3400);
    endBest = sessScore;
    endNewRecord = sessScore > save.best[parkNo];
    if (endNewRecord) save.best[parkNo] = sessScore;
    if (bestCombo > save.bestCombo[parkNo]) save.bestCombo[parkNo] = bestCombo;
    endParkOpen = -1;
    for (p = 0; p < PARK_COUNT; p++)
        if (goalsBefore < parkNeed[p] && goals_total() >= parkNeed[p]) endParkOpen = p;
    endSkaterOpen = !endSkaterOpen && skater_open(2);
    save_store();
    endPhase = 0;
    to_state(S_END);
}

static void end_frame(int steps)
{
    static const char *const it[3] = { "NOCHMAL", "ANDERER PARK", "HAUPTMEN]" };
    char b[48];
    int i, y = 80;
    for (i = 0; i < steps && stateT < 90; i++) { logic_step(0, 0, 0); stateT++; }
    if (stateT >= 90) stateT++;
    cam_apply();
    draw_scene(1);
    if (stateT < 90) { big_center(160, 100, "ZEIT UM!", (frameNo & 8) ? TC_YELLOW : TC_WHITE, ZT); return; }
    big_center(160, 18, park->name, TC_WHITE, ZT);
    panel(40, 48, 240, 132);
    b[0] = 0; str_cat(b, sizeof b, "PUNKTE: "); str_pts(b, sizeof b, sessScore);
    big_center(160, 56, b, endNewRecord ? TC_YELLOW : TC_WHITE, ZT);
    if (endNewRecord) txt_center(160, y + 4, "NEUER REKORD!", (frameNo & 16) ? TC_YELLOW : TC_ORANGE, ZT);
    y += 20;
    b[0] = 0; str_cat(b, sizeof b, "BESTE COMBO: "); str_pts(b, sizeof b, bestCombo);
    txt_center(160, y, b, TC_WHITE, ZT); y += 12;
    b[0] = 0; str_cat(b, sizeof b, "L}CKEN: "); str_num(b, sizeof b, bits(gapsGot));
    str_cat(b, sizeof b, "   GEFUNDEN: "); str_num(b, sizeof b, bits(save.gaps[parkNo])); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, park->ngaps);
    txt_center(160, y, b, TC_WHITE, ZT); y += 16;
    if (careerMode) {
        int g, n = 0;
        for (g = 0; g < park->ngoals; g++) if (((goalsRun >> g) & 1)) n++;
        b[0] = 0; str_cat(b, sizeof b, "ZIELE IN DIESER RUNDE: "); str_num(b, sizeof b, n);
        str_cat(b, sizeof b, "   IM PARK: "); str_num(b, sizeof b, goals_done(parkNo)); str_cat(b, sizeof b, "/"); str_num(b, sizeof b, park->ngoals);
        txt_center(160, y, b, TC_GREEN, ZT); y += 14;
        if (endParkOpen >= 0) { b[0] = 0; str_cat(b, sizeof b, "NEUER PARK: "); str_cat(b, sizeof b, parks[endParkOpen].name); txt_center(160, y, b, TC_ORANGE, ZT); y += 12; }
        if (endSkaterOpen) { txt_center(160, y, "HORST F[HRT JETZT MIT!", TC_ORANGE, ZT); y += 12; }
    }
    sel = menu_move(sel, 3);
    menu_draw(160, 190, it, 3, sel);
    if (stateT > 110 && OK_PRESSED) {
        sfx(&sndSelect, 0x2c00);
        if (sel == 0) run_start();
        else if (sel == 1) { music_to(0); to_state(S_PARK); sel = parkNo; }
        else { to_title(); to_state(S_MAIN); }
    }
}

/* ---------------------------------------------------------------- Start */

int main(void)
{
    int steps;
    gfx_init(0);
    pad_init();
    card_init();
    r3d_init();
    sound_init();
    music_init();
    load_assets();
    r3d_set_clip(1);
    r3d_set_near(16);
    r3d_set_projection(250);
    r3d_set_lod(2400);
    save_load();
    skWho = save.skater % SKATERS;
    if (!skater_open(skWho)) skWho = 0;
    fig_setup(skWho);
    to_title();
    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;
        if (state != S_RUN && !(state == S_END && stateT < 90)) frameNo += steps;
        stateT += state == S_END ? 0 : steps;
        switch (state) {
        case S_TITLE:   title_frame(); break;
        case S_MAIN:    main_frame(); break;
        case S_OPTIONS: options_frame(); break;
        case S_SKATER:  skater_frame(); break;
        case S_PARK:    park_frame(); break;
        case S_INTRO:   intro_frame(); break;
        case S_RUN:     run_frame(steps); break;
        case S_PAUSE:   pause_frame(); break;
        case S_END:     end_frame(steps); break;
        }
        txt_flush();
        gfx_frame_end();
    }
    return 0;
}
