/*
 * KATZENSPRUNG - ein Schleichspiel fuer die PlayStation (ps1lib, PSYQ und PSn00bSDK)
 *
 * Herbst 1928. In der Villa des Konsuls Kaspar Brack am See haengt ein Bild, das ihm nicht
 * gehoert: "Der Nachtfalter", gemalt von Martha Fink. Ihre Enkelin Ida war frueher "die Katze",
 * die Seiltaenzerin im Zirkus Fink. Heute Nacht holt sie das Bild zurueck: durch den Park, durch
 * die Villa, hinauf in die Galerie und ueber die Daecher davon - nur ein Katzensprung.
 *
 * Zeigt, wie ein Schleichspiel aufgebaut ist:
 *   - drei Ebenen als Text-Karten (levels.h, ein Feld = 1,28 m). Beim Laden entstehen daraus
 *     Boeden, Waende, Hecken und Mauern als Meshes in Kacheln von 4 x 4 Feldern, mit dem Licht
 *     der Lampen in den Eckfarben. Geht eine Lampe aus, faerbt das Spiel nur die Ecken neu: je
 *     Lampe ist gespeichert, welche Gitterpunkte sie wie hell macht
 *   - Kamera schraeg von oben, in Vierteln drehbar; Waende zwischen Kamera und Ida werden
 *     durchsichtig
 *   - Wachen laufen Patrouillen aus Wegpunkten (mit Wartezeit und Blickrichtung). Ihr Sichtkegel
 *     liegt auf dem Boden und endet an Waenden. Wie weit eine Wache sieht, haengt vom Licht ab,
 *     in dem Ida steht, und davon, ob sie sich duckt oder rennt
 *   - Verdacht fuellt sich langsam ("?"), dann Alarm ("!"): verfolgen, suchen, pfeifen, die Glocke.
 *     Wachen gehen per Breitensuche zu Geraeuschen, zu ausgeschalteten Lampen und zu Kollegen,
 *     die betaeubt am Boden liegen
 *   - Geraeusche: Kies und knarrende Dielen sind laut, Teppich ist leise, Steinchen lenken ab;
 *     wie weit ein Geraeusch traegt, zeigt ein Ring auf dem Boden
 *   - Verstecke (Schrank, Gebuesch), Aether von hinten, Dietrich (ein Zeitspiel), ein Tresor mit
 *     Zahlenschloss, Lichtschalter und Sicherungskasten
 *   - Standuhren sichern den Stand: wer erwischt wird, beginnt dort neu. Wertung je Ebene,
 *     Memory Card zu Beginn jeder Ebene
 *
 * Bilder: tools/gen-assets/sneak-art.js, Modelle: models.js, Karten: sneak-levels.js,
 * Musik und Geraeusche: sneak-sound.js.
 *
 * Steuerung: Steuerkreuz = gehen (wie die Kamera schaut)   Kreis = ducken an/aus   R2 = rennen
 *            X = benutzen (Tuer, Schalter, Versteck, Schloss, Tresor, Bild, Standuhr)
 *            Viereck = Aether (von hinten)   Dreieck halten = zielen, loslassen = Steinchen werfen
 *            L1/R1 = Kamera drehen   L2 halten = umsehen   SELECT = Grundriss   START = Pause
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"
#include "levels.h"

/* ================================================================== Hilfen */

#define ABS(a) ((a) < 0 ? -(a) : (a))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define DEG(d) ((d) * 91 >> 3)              /* Grad -> 4096 pro Umdrehung */

static u_long rngState = 0x51a7c0deUL;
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

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

/* Winkel a laeuft hoechstens um step auf b zu */
static int turn_to(int a, int b, int step)
{
    int d = r3d_angle_diff(b, a);
    if (d > step) d = step;
    if (d < -step) d = -step;
    return (a + d) & 4095;
}

/* ================================================================== Welt und Felder */

#define T      128                          /* ein Feld: 1,28 m (1 m = 100)                   */
#define HALF   64
#define MW     KZ_W
#define MH     KZ_H
#define CHUNK  4                            /* Felder je Kachel-Mesh                           */
#define NCH    (MW / CHUNK)

/* Auf der Karte ist Norden oben (y - 1). In der Welt ist Norden +z und Osten +x: weil y auf der
   Karte nach unten zeigt, waere sie sonst gespiegelt. Ein Modell schaut nach +z, Gieren 1024
   dreht es nach Osten. Richtungen: 4 (N, O, S, W) und 8 (N, NO, O, ... wie in levels.h). */
static const signed char DX4[4] = { 0, 1, 0, -1 };
static const signed char DY4[4] = { -1, 0, 1, 0 };
static const signed char DX8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
static const signed char DY8[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
#define WX(x)     ((long)(x) * T + HALF)
#define WZ(y)     ((long)(MH - 1 - (y)) * T + HALF)
#define TILE_X(w) ((int)((w) >> 7))
#define TILE_Y(w) (MH - 1 - (int)((w) >> 7))

static int lvl;                                 /* 0..2: Park, Villa, Galerie          */
static const KzLevel *L;
static char        cell[MH][MW];                /* das Zeichen jedes Feldes (Funde verschwinden) */
static char        flo[MH][MW];                 /* der Boden darunter                  */
static u_char      region[MH][MW];              /* Raum (Tueren trennen), 0 = Wand      */
static signed char doorAt[MH][MW];              /* Tuer auf dem Feld, -1 = keine        */
static int         nRegion;

static int in_map(int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH; }

/* Arten von Feldern */
enum { CL_FLOOR, CL_LOW, CL_POST, CL_TALL, CL_DOOR, CL_WATER };

static int cls_of(int c)
{
    switch (c) {
    case '#': case 'M': case 'H': case 'B': case 'S': case 'G': case 'c': case 'C': case 'U': case 'E':
        return CL_TALL;                         /* halten Weg und Sicht auf       */
    case 'D': case 'Q':
        return CL_DOOR;
    case 'h': case 'T': case 'O': case 'k': case 'o': case 'X': case 'P':
        return CL_LOW;                          /* verdecken nur, wer sich duckt   */
    case 'l': case 'p':
        return CL_POST;                         /* Lampen: nur der Weg             */
    case '~':
        return CL_WATER;
    }
    return CL_FLOOR;
}

static int cls(int x, int y) { return in_map(x, y) ? cls_of(cell[y][x]) : CL_TALL; }

/* ---- Typen des Spielstands ---- */

#define MAXDOOR 24
typedef struct {
    signed char x, y;
    u_char      axis;                           /* 0: Blatt laeuft in x (Durchgang N-S), 1: in z */
    u_char      locked;                         /* Q: erst mit dem Dietrich                 */
    u_char      open, t;                        /* Ziel 0/1, Stand 0..DOOR_T                */
    signed char by;                             /* Wache, die sie hinter sich schliesst      */
    signed char swing;                          /* Richtung, in die das Blatt aufgeht        */
} Door;
#define DOOR_T 16

#define MAXLAMP 24
typedef struct { signed char x, y; char kind; u_char region; u_short c0, cn; } Lamp;

#define MAXITEM 24
typedef struct { char kind; signed char x, y; } Item;

/* Wachen */
enum { GS_PATROL, GS_WAIT, GS_SUSPECT, GS_INVEST, GS_LOOK, GS_ALERT, GS_SEARCH, GS_RETURN,
       GS_SLEEP, GS_WAKE, GS_RELIGHT, GS_HELP, GS_CATCH };
enum { GK_WACHE, GK_HUND, GK_DIENER, GK_KROLL, NGK };
typedef struct {
    long        x, z;
    short       yaw, head;                      /* Koerper, Kopf (zum Koerper)        */
    short       timer, susp, lost, anim;
    short       speed;                          /* Einheiten je Bild * 16             */
    u_char      kind, state;
    signed char wp;                             /* naechster Wegpunkt                 */
    signed char gx, gy;                         /* Ziel (Feld)                         */
    signed char nx, ny;                         /* naechstes Feld auf dem Weg          */
    signed char lastX, lastY;                   /* zuletzt gesehen oder gehoert        */
    signed char doorBy;                         /* Tuer, die er hinter sich schliesst  */
    signed char help;                           /* Kollege, den er weckt               */
    signed char sx, sy;                         /* Schalter, zu dem er geht            */
    u_char      run, moving, searchN, said;
    u_char      sawHide;                        /* hat gesehen, wie Ida sich versteckt  */
} Guard;

/* Ida */
enum { IS_FREE, IS_HIDE, IS_AIM, IS_PICK, IS_SAFE, IS_TAKE, IS_USE, IS_CAUGHT, IS_EXIT, IS_PAINT };
typedef struct {
    long        x, z;
    short       yaw, t, speed;
    long        aimX, aimZ;
    u_char      state, crouch, run, moving;
    signed char hideX, hideY;
    u_char      pebbles, ether, key, gkey, paint, notes;
    short       loot, nloot;
} Ida;

/* alles, was die Standuhr sichert (und was beim Erwischtwerden zurueckkommt) */
typedef struct {
    Ida    ida;
    Guard  guard[KZ_MAXGUARDS];
    Door   door[MAXDOOR];
    u_char lampOn[MAXLAMP];
    u_char taken[MAXITEM];
    u_char fuse;                                /* 1 = Sicherung herausgedreht        */
    u_char safeOpen, safeStep, paintTaken;
    u_char alarm;                               /* 0..3                                */
    short  alarmT;
} Play;
static Play P, chk;
static int  nGuard, nDoor, nLamp, nItem;
static Lamp lamps[MAXLAMP];
static Item items[MAXITEM];

/* ================================================================== Licht */

/* Licht an den Ecken der Felder: 128 = Textur unveraendert */
#define GN (MW + 1)
#define NG (GN * (MH + 1))
#define GI(gx, gz) ((gz) * GN + (gx))
static short  lbase[NG][3];                     /* Grundlicht und Mondlicht (bleibt)  */
static short  lumBase[NG];
static u_char lgrid[NG][3];
static u_char lumG[NG];                         /* Helligkeit aus Lampen und Mond: wie gut man Ida sieht */
static u_char tileL[MH][MW];                    /* Licht je Feld (fuer Moebel und Figuren) */

/* Lampen: l = Stehlampe, p = Laterne im Park, m = Mondlicht durchs Fenster */
enum { LK_LAMP, LK_LANTERN, LK_MOON };
static const u_char lampCol[3][3] = { { 172, 128, 66 }, { 156, 132, 88 }, { 50, 66, 116 } };
static const short  lampRad[3] = { 600, 540, 290 };

#define MAXCONTRIB 3600
static u_short cIdx[MAXCONTRIB];               /* je Lampe: welche Gitterpunkte ...  */
static u_char  cF[MAXCONTRIB];                 /* ... wie hell (0..255)               */
static int     nContrib;

static int light_kind(int c) { return c == 'l' ? LK_LAMP : c == 'p' ? LK_LANTERN : LK_MOON; }

/* Sichtlinie fuer Licht: nur hohe Dinge halten es auf, Tueren nicht */
static int light_los(int x0, int y0, int x1, int y1)
{
    int dx = ABS(x1 - x0), dy = ABS(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    while (x0 != x1 || y0 != y1) {
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        if ((x0 != x1 || y0 != y1) && cls(x0, y0) == CL_TALL) return 0;
    }
    return 1;
}

/* wie hell die Lampe i jeden Gitterpunkt macht, einmal beim Laden */
static void lamp_contrib(int i)
{
    Lamp *l = &lamps[i];
    int rad = lampRad[(int)l->kind], gx0, gx1, gz0, gz1, gx, gz, k;
    long lx = WX(l->x), lz = WZ(l->y);
    l->c0 = (u_short)nContrib;
    gx0 = (int)((lx - rad) / T); gx1 = (int)((lx + rad) / T) + 1;
    gz0 = (int)((lz - rad) / T); gz1 = (int)((lz + rad) / T) + 1;
    for (gz = gz0; gz <= gz1; gz++)
        for (gx = gx0; gx <= gx1; gx++) {
            long d;
            int f, ok = 0;
            if (gx < 0 || gz < 0 || gx > MW || gz > MH) continue;
            d = dist2d((long)gx * T - lx, (long)gz * T - lz);
            if (d >= rad) continue;
            /* reicht das Licht zu einem der vier Felder an diesem Punkt? */
            for (k = 0; k < 4 && !ok; k++) {
                int tx = gx - 1 + (k & 1), ty = MH - gz + ((k >> 1) & 1) - 1;
                if (!in_map(tx, ty) || cls(tx, ty) == CL_TALL) continue;
                ok = light_los(l->x, l->y, tx, ty);
            }
            if (!ok || nContrib >= MAXCONTRIB) continue;
            f = (int)(((rad - d) << 8) / rad);
            f = (f * f) >> 8;
            if (f < 4) continue;
            cIdx[nContrib] = (u_short)GI(gx, gz);
            cF[nContrib] = (u_char)CLAMP(f, 0, 255);
            nContrib++;
        }
    l->cn = (u_short)(nContrib - l->c0);
}

static void light_build(void)
{
    int i, j, ar = L->ambR + (L->ambR >> 1), ag = L->ambG + (L->ambG >> 1), ab = L->ambB + (L->ambB >> 1);
    nContrib = 0;
    for (i = 0; i < NG; i++) {
        lbase[i][0] = (short)ar; lbase[i][1] = (short)ag; lbase[i][2] = (short)ab;
        lumBase[i] = 0;
    }
    for (i = 0; i < nLamp; i++) {
        lamp_contrib(i);
        if (lamps[i].kind == LK_MOON) {         /* Mondlicht ist immer da: gleich ins Grundlicht */
            const u_char *c = lampCol[LK_MOON];
            for (j = lamps[i].c0; j < lamps[i].c0 + lamps[i].cn; j++) {
                short *b = lbase[cIdx[j]];
                b[0] += (c[0] * cF[j]) >> 8; b[1] += (c[1] * cF[j]) >> 8; b[2] += (c[2] * cF[j]) >> 8;
                lumBase[cIdx[j]] += (130 * cF[j]) >> 8;
            }
        }
    }
}

/* ---- die Meshes von Boden und Waenden: Puffer fuer alle Kacheln einer Ebene ---- */

#define POOLV 4200
#define POOLF 3000
static SVECTOR poolV[POOLV];
static PsmFace poolF[POOLF];
static u_short fcG[POOLF][4];                   /* Gitterpunkt je Ecke ...             */
static u_char  fcK[POOLF][4];                   /* ... und wie viel davon (256 = ganz) */
static int     nPoolV, nPoolF;

static void faces_recolor(void);

static int lamp_lit(int i) { return lamps[i].kind == LK_MOON || (P.lampOn[i] && !P.fuse); }

/* Licht neu: Grundlicht + alle brennenden Lampen, dann die Ecken aller Flaechen neu faerben */
static void light_update(void)
{
    static short acc[NG][3];
    static short lum[NG];
    int i, j, x, y;
    for (i = 0; i < NG; i++) {
        acc[i][0] = lbase[i][0]; acc[i][1] = lbase[i][1]; acc[i][2] = lbase[i][2];
        lum[i] = lumBase[i];
    }
    for (i = 0; i < nLamp; i++) {
        const u_char *c = lampCol[(int)lamps[i].kind];
        if (lamps[i].kind == LK_MOON || !lamp_lit(i)) continue;
        for (j = lamps[i].c0; j < lamps[i].c0 + lamps[i].cn; j++) {
            short *a = acc[cIdx[j]];
            int f = cF[j];
            a[0] += (c[0] * f) >> 8; a[1] += (c[1] * f) >> 8; a[2] += (c[2] * f) >> 8;
            lum[cIdx[j]] += (230 * f) >> 8;
        }
    }
    for (i = 0; i < NG; i++) {
        lgrid[i][0] = (u_char)CLAMP(acc[i][0], 0, 230);
        lgrid[i][1] = (u_char)CLAMP(acc[i][1], 0, 230);
        lgrid[i][2] = (u_char)CLAMP(acc[i][2], 0, 230);
        lumG[i] = (u_char)CLAMP(lum[i], 0, 255);
    }
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            int zi = MH - 1 - y, s = 0, k;
            for (k = 0; k < 4; k++) {
                const u_char *g = lgrid[GI(x + (k & 1), zi + (k >> 1))];
                int m = g[0] > g[1] ? g[0] : g[1];
                s += m > g[2] ? m : g[2];
            }
            tileL[y][x] = (u_char)(s >> 2);
        }
    faces_recolor();
}

/* Helligkeit fuer die Sichtbarkeit an einem Weltpunkt (zwischen den vier Ecken gemischt) */
static int lum_at(long wx, long wz)
{
    int gx = (int)(wx >> 7), gz = (int)(wz >> 7), fx = (int)(wx & 127), fz = (int)(wz & 127);
    int a, b, c, d;
    if (gx < 0 || gz < 0 || gx >= MW || gz >= MH) return 0;
    a = lumG[GI(gx, gz)]; b = lumG[GI(gx + 1, gz)];
    c = lumG[GI(gx, gz + 1)]; d = lumG[GI(gx + 1, gz + 1)];
    a = a + (((b - a) * fx) >> 7);
    c = c + (((d - c) * fx) >> 7);
    return a + (((c - a) * fz) >> 7);
}

/* ================================================================== Boden- und Wand-Meshes */

/* Texturen im Atlas villa.png (64 x 64, vier je Zeile) */
enum { TX_LAWN, TX_GRAVEL, TX_PARQUET, TX_CARPET, TX_MARBLE, TX_BOARDS, TX_PLANKS, TX_WATER,
       TX_HEDGE, TX_HEDGETOP, TX_GWALL, TX_FACADE, TX_GREEN, TX_RED, TX_BOOKS, TX_DOOR2 };

/* Hoehenstufen (y nach unten): Wasserspiegel, Boden, Beet, Wandmitte, Hecke, Mauer, Regal,
   Tuersturz, Wandkrone */
static const short LY[] = { 20, 0, -56, -128, -176, -192, -224, -232, -256 };
enum { LY_POOL, LY_0, LY_LOW, LY_MID, LY_HEDGE, LY_GWALL, LY_SHELF, LY_LINTEL, LY_TOP, NLY };

typedef struct { Mesh floor, walls; } Chunk;
static Chunk      chunks[NCH][NCH];
static GfxTexture texVilla, texHud, texFx, texLogo;
static u_short    tfFirst[MH][MW];             /* Flaechen eines Wandfeldes (fuer das Durchsichtigmachen) */
static u_char     tfCount[MH][MW];

static short    vtab[NLY * (CHUNK + 1) * (CHUNK + 1)];
static int      bgx0, bgz0, bnv, bnf, bfull;
static long     bcx, bcz;
static SVECTOR *bv;
static PsmFace *bf;

static int tile_ly(int x, int y)
{
    if (!in_map(x, y)) return LY_TOP;
    switch (cell[y][x]) {
    case '#': case 'E': return LY_TOP;
    case 'B': return LY_SHELF;
    case 'M': return LY_GWALL;
    case 'H': return LY_HEDGE;
    case 'h': return LY_LOW;
    case '~': case 'U': return LY_POOL;
    }
    return LY_0;
}

static int vtx(int gx, int gz, int ly)
{
    int i = (ly * (CHUNK + 1) + (gz - bgz0)) * (CHUNK + 1) + (gx - bgx0);
    if (vtab[i] < 0) {
        SVECTOR *v;
        if (nPoolV + bnv >= POOLV) { bfull = 1; return 0; }
        v = &bv[bnv];
        v->vx = (short)(gx * T - bcx);
        v->vy = LY[ly];
        v->vz = (short)(gz * T - bcz);
        v->pad = 0;
        vtab[i] = (short)bnv++;
    }
    return vtab[i];
}

static void mesh_begin(int gx0, int gz0)
{
    int i;
    for (i = 0; i < NLY * (CHUNK + 1) * (CHUNK + 1); i++) vtab[i] = -1;
    bgx0 = gx0; bgz0 = gz0;
    bv = &poolV[nPoolV]; bf = &poolF[nPoolF];
    bnv = bnf = 0;
}

/* Viereck aus den Ecken a b c d (oben links, oben rechts, unten links, unten rechts von der
   sichtbaren Seite), Textur tex mit dem Ausschnitt u0..u1, v0..v1; je Ecke ein Gitterpunkt fuer
   das Licht und wie viel davon (k/256). Die Farben setzt faces_recolor */
static void face4(int a, int b, int c, int d, int tex, int u0, int v0, int u1, int v1,
                  int g0, int g1, int g2, int g3, int k0, int k1, int k2, int k3)
{
    PsmFace *f;
    int n = nPoolF + bnf;
    if (bfull || n >= POOLF) { bfull = 1; return; }
    f = &bf[bnf++];
    mesh_quad(f, a, b, c, d, 128, 128, 128);
    mesh_face_color(f, 1, 128, 128, 128);
    mesh_face_color(f, 2, 128, 128, 128);
    mesh_face_color(f, 3, 128, 128, 128);
    fcG[n][0] = (u_short)g0; fcG[n][1] = (u_short)g1; fcG[n][2] = (u_short)g2; fcG[n][3] = (u_short)g3;
    fcK[n][0] = (u_char)k0; fcK[n][1] = (u_char)k1; fcK[n][2] = (u_char)k2; fcK[n][3] = (u_char)k3;
    u0 += (tex & 3) * 64; u1 += (tex & 3) * 64;
    v0 += (tex >> 2) * 64; v1 += (tex >> 2) * 64;
    mesh_face_uv(f, u0, v0, u1, v0, u0, v1, u1, v1, 60, 56, 50);
}

static void faces_recolor(void)
{
    int f, i;
    for (f = 0; f < nPoolF; f++) {
        CVECTOR *c = poolF[f].col;
        for (i = 0; i < 4; i++) {
            const u_char *l = lgrid[fcG[f][i]];
            int k = fcK[f][i];
            c[i].r = (u_char)((l[0] * k) >> 8);
            c[i].g = (u_char)((l[1] * k) >> 8);
            c[i].b = (u_char)((l[2] * k) >> 8);
        }
    }
}

/* Ecken eines Feldes (Gitterpunkte) im Uhrzeigersinn von oben: NW, NO, SO, SW */
static void corners(int x, int y, int *cx, int *cz)
{
    int zi = MH - 1 - y;
    cx[0] = x;     cz[0] = zi + 1;
    cx[1] = x + 1; cz[1] = zi + 1;
    cx[2] = x + 1; cz[2] = zi;
    cx[3] = x;     cz[3] = zi;
}

static int floor_tex(int c)
{
    switch (c) {
    case ',': return TX_GRAVEL;
    case '_': return TX_CARPET;
    case ':': return TX_MARBLE;
    case '=': return TX_BOARDS;
    case 'w': return TX_PLANKS;
    case '~': case 'U': return TX_WATER;
    }
    return L->outdoor ? TX_LAWN : TX_PARQUET;
}

/* Textur einer Wandseite: nach der Art der Wand und dem Raum, in den sie schaut */
static int side_tex(int c, int y, int ax, int ay)
{
    int f;
    switch (c) {
    case 'M': return TX_GWALL;
    case 'H': case 'h': return TX_HEDGE;
    case 'B': return TX_BOOKS;
    case 'E': return TX_DOOR2;
    }
    if (L->outdoor) return y <= 1 ? TX_FACADE : TX_PLANKS;    /* Villa / Gartenschuppen */
    f = flo[ay][ax];
    switch (f) {
    case '_': return TX_RED;
    case ':': return TX_FACADE;
    case 'w': return TX_PLANKS;
    case '=': return lvl == 2 ? TX_RED : TX_GREEN;
    }
    return TX_GREEN;
}

/* Hoehe, ueber die sich die Textur einer Wandart erstreckt */
static int tex_height(int c)
{
    switch (c) {
    case 'M': return 192;
    case 'H': return 176;
    case 'h': return 128;
    case 'B': return 224;
    }
    return 256;
}

static int tex_v(int ly, int th)
{
    int v = 64 + (LY[ly] * 64) / th;
    return CLAMP(v, 0, 64);
}

/* senkrechte Flaeche auf der Seite d des Feldes (x, y), nach aussen in das Nachbarfeld schauend,
   von Stufe lo bis hi */
static void side_face(int x, int y, int d, int lo, int hi, int tex, int th)
{
    int cx[4], cz[4], a = (d + 1) & 3, b = d, vt, vb;
    corners(x, y, cx, cz);
    vt = tex_v(hi, th);
    vb = tex_v(lo, th) - 1;
    if (lo == LY_POOL) { vt = 52; vb = 63; }               /* Rand des Beckens: Steinsockel */
    if (vb < vt) vb = vt;
    face4(vtx(cx[a], cz[a], hi), vtx(cx[b], cz[b], hi), vtx(cx[a], cz[a], lo), vtx(cx[b], cz[b], lo),
          tex, 0, vt, 63, vb, GI(cx[a], cz[a]), GI(cx[b], cz[b]), GI(cx[a], cz[a]), GI(cx[b], cz[b]),
          lo == LY_POOL ? 150 : 196, lo == LY_POOL ? 150 : 196, lo == LY_POOL ? 120 : 250, lo == LY_POOL ? 120 : 250);
}

/* waagerechte Flaeche (Boden oder Wandkrone) des Feldes auf Stufe ly */
static void top_face(int x, int y, int ly, int tex, int v0, int v1, int k)
{
    int cx[4], cz[4];
    corners(x, y, cx, cz);
    face4(vtx(cx[0], cz[0], ly), vtx(cx[1], cz[1], ly), vtx(cx[3], cz[3], ly), vtx(cx[2], cz[2], ly),
          tex, 0, v0, 63, v1, GI(cx[0], cz[0]), GI(cx[1], cz[1]), GI(cx[3], cz[3]), GI(cx[2], cz[2]), k, k, k, k);
}

static int is_door_tile(int x, int y) { return in_map(x, y) && cls_of(cell[y][x]) == CL_DOOR; }

/* Wandkrone: wenn irgendein Nachbar (auch schraeg) niedriger ist; tiefe Mauerbloecke bleiben
   offen und zeigen den schwarzen Hintergrund */
static int needs_cap(int x, int y, int h)
{
    int d;
    for (d = 0; d < 8; d++) {
        int nx = x + DX8[d], ny = y + DY8[d];
        if (in_map(nx, ny) && (tile_ly(nx, ny) < h || is_door_tile(nx, ny))) return 1;
    }
    return 0;
}

static void cap_face(int x, int y, int c, int ly)
{
    switch (c) {
    case 'H': case 'h': top_face(x, y, ly, TX_HEDGETOP, 0, 63, 236); break;
    case 'M': top_face(x, y, ly, TX_GWALL, 0, 13, 210); break;
    case 'B': top_face(x, y, ly, TX_BOOKS, 0, 5, 170); break;
    default:  top_face(x, y, ly, L->outdoor && y > 1 ? TX_PLANKS : TX_FACADE, 2, 14, 120); break;
    }
}

static void wall_tile(int x, int y)
{
    int c = cell[y][x], h = tile_ly(x, y), d, n0 = nPoolF + bnf;
    if (is_door_tile(x, y)) {                              /* Tuersturz ueber dem Durchgang */
        for (d = 0; d < 4; d++) {
            int nx = x + DX4[d], ny = y + DY4[d];
            if (in_map(nx, ny) && tile_ly(nx, ny) < LY_LINTEL && !is_door_tile(nx, ny))
                side_face(x, y, d, LY_LINTEL, LY_TOP, side_tex('#', y, nx, ny), 256);
        }
        cap_face(x, y, '#', LY_TOP);
    } else if (h > LY_0) {
        for (d = 0; d < 4; d++) {
            int nx = x + DX4[d], ny = y + DY4[d], nh, top = h;
            if (!in_map(nx, ny)) continue;
            nh = tile_ly(nx, ny);
            if (is_door_tile(nx, ny) && top > LY_LINTEL) top = LY_LINTEL;
            if (nh >= top) continue;
            if (nh < LY_0) nh = LY_0;
            {
                int tex = side_tex(c, y, nx, ny), th = tex_height(c);
                if (c == '#' && nh < LY_MID && top > LY_MID) {
                    side_face(x, y, d, nh, LY_MID, tex, th);
                    side_face(x, y, d, LY_MID, top, tex, th);
                } else side_face(x, y, d, nh, top, tex, th);
            }
        }
        if (needs_cap(x, y, h)) cap_face(x, y, c, h);
    } else if (h == LY_0) {                                /* Rand eines Beckens */
        for (d = 0; d < 4; d++) {
            int nx = x + DX4[d], ny = y + DY4[d];
            if (in_map(nx, ny) && tile_ly(nx, ny) == LY_POOL) side_face(x, y, d, LY_POOL, LY_0, TX_FACADE, 256);
        }
    }
    tfFirst[y][x] = (u_short)n0;
    tfCount[y][x] = (u_char)(nPoolF + bnf - n0);
}

static void chunk_build(int ccx, int ccz)
{
    Chunk *ch = &chunks[ccz][ccx];
    int pass, x, y, zi;
    bcx = (long)(ccx * CHUNK + CHUNK / 2) * T;
    bcz = (long)(ccz * CHUNK + CHUNK / 2) * T;
    for (pass = 0; pass < 2; pass++) {
        Mesh *m = pass ? &ch->walls : &ch->floor;
        mesh_begin(ccx * CHUNK, ccz * CHUNK);
        for (zi = ccz * CHUNK + CHUNK - 1; zi >= ccz * CHUNK; zi--)
            for (x = ccx * CHUNK; x < ccx * CHUNK + CHUNK; x++) {
                int h;
                y = MH - 1 - zi;
                h = tile_ly(x, y);
                if (pass == 1) { wall_tile(x, y); continue; }
                if (h <= LY_0) top_face(x, y, h, floor_tex(h == LY_POOL ? '~' : flo[y][x]), 0, 63, h == LY_POOL ? 210 : 255);
            }
        mesh_init(m, bv, bnv, bf, bnf);
        mesh_set_texture(m, &texVilla);
        if (pass == 1) mesh_set_sort(m, R3D_SORT_FAR, 0);
        nPoolV += bnv; nPoolF += bnf;
    }
}

static void world_build(void)
{
    int cx, cz;
    nPoolV = nPoolF = 0;
    bfull = 0;
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) chunk_build(cx, cz);
}

/* ---- Waende zwischen Kamera und Ida durchsichtig ---- */

#define MAXCUT 8
static signed char cutX[MAXCUT], cutY[MAXCUT];
static int nCut;

static void cut_tile(int x, int y, int on)
{
    int i, n = tfCount[y][x];
    PsmFace *f = &poolF[tfFirst[y][x]];
    for (i = 0; i < n; i++, f++) {
        if (on) f->col[0].cd |= PSM_SEMI;
        else f->col[0].cd &= ~PSM_SEMI;
    }
}

/* q = Viertel der Kamera (0: sie schaut nach Norden, steht also suedlich von Ida) */
static void cutaway_update(int ix, int iy, int q, int off)
{
    static const signed char BX[4] = { 0, -1, 0, 1 }, BY[4] = { 1, 0, -1, 0 };
    signed char nx[MAXCUT], ny[MAXCUT];
    int n = 0, k, l, i, j;
    if (!off)
        for (k = 1; k <= 2; k++)
            for (l = -1; l <= 1; l++) {
                int x = ix + BX[q] * k - BY[q] * l, y = iy + BY[q] * k + BX[q] * l;
                if (!in_map(x, y) || !tfCount[y][x] || n >= MAXCUT) continue;
                if (tile_ly(x, y) <= LY_LOW && !is_door_tile(x, y)) continue;
                nx[n] = (signed char)x; ny[n] = (signed char)y; n++;
            }
    for (i = 0; i < nCut; i++) {                           /* was nicht mehr davor liegt */
        for (j = 0; j < n; j++) if (nx[j] == cutX[i] && ny[j] == cutY[i]) break;
        if (j == n) cut_tile(cutX[i], cutY[i], 0);
    }
    for (j = 0; j < n; j++) {
        for (i = 0; i < nCut; i++) if (nx[j] == cutX[i] && ny[j] == cutY[i]) break;
        if (i == nCut) cut_tile(nx[j], ny[j], 1);
    }
    for (j = 0; j < n; j++) { cutX[j] = nx[j]; cutY[j] = ny[j]; }
    nCut = n;
}

/* ================================================================== Moebel, Tueren, Funde */

enum { PR_SCHRANK, PR_BUSCH, PR_STATUE, PR_UHR, PR_BRUNNEN, PR_TRESOR, PR_STAFFELEI, PR_TISCH,
       PR_SOFA, PR_KISTE, PR_KUEBEL, PR_LAMPE, PR_LATERNE, PR_SCHALTER, PR_SICHERUNG, NPR };
typedef struct { u_char kind; signed char x, y; short yaw; long wx, wz; } Prop;
#define MAXPROP 128
static Prop props[MAXPROP];
static int  nProp, safeProp = -1, paintProp = -1;

/* Funde: 1 Kiesel, 2 Aether, 3 Schluessel, 4 Notiz, 5..9 Beute */
enum { IT_NONE, IT_KIESEL, IT_AETHER, IT_KEY, IT_NOTE, IT_RING, IT_UHR, IT_BOERSE, IT_BESTECK, IT_PERLEN, NIT };
static const short lootValue[NIT] = { 0, 0, 0, 0, 0, 400, 250, 120, 300, 600 };
static const char *const itemName[NIT] = { "", "KIESELSTEINE", "AETHER", "SCHLUESSEL", "NOTIZ",
    "SCHMUCKKAESTCHEN", "TASCHENUHR", "GELDBOERSE", "SILBERBESTECK", "PERLENKETTE" };
static int lootTotal;                           /* Beute der Ebene (Mark)              */

static int walk_open(int x, int y)              /* frei fuer Moebel, die zu einem Gang schauen */
{
    int c = cls(x, y);
    return c == CL_FLOOR || c == CL_DOOR;
}

/* Richtung (0..3) mit dem meisten freien Platz vor dem Feld */
static int face_dir(int x, int y)
{
    int d, best = 2, bn = -1;
    for (d = 0; d < 4; d++) {
        int n = 0, k;
        for (k = 1; k <= 3; k++) {
            if (!walk_open(x + DX4[d] * k, y + DY4[d] * k)) break;
            n++;
        }
        if (n > bn || (n == bn && d == 2)) { bn = n; best = d; }
    }
    return best;
}

/* Richtung (0..3) zu einer Wand, an der etwas haengt */
static int wall_dir(int x, int y)
{
    int d;
    for (d = 0; d < 4; d++) {
        int nx = x + DX4[d], ny = y + DY4[d];
        if (!in_map(nx, ny)) return d;
        switch (cell[ny][nx]) { case '#': case 'B': case 'M': case 'H': return d; }
    }
    return 0;
}

static void prop_add(int kind, int x, int y, int d, int back)
{
    Prop *p;
    if (nProp >= MAXPROP) return;
    p = &props[nProp++];
    p->kind = (u_char)kind;
    p->x = (signed char)x; p->y = (signed char)y;
    p->yaw = (short)(d * 1024);
    /* back > 0: so weit nach hinten (weg von d) geschoben, an die Wand */
    p->wx = WX(x) - DX4[d] * back;
    p->wz = WZ(y) + DY4[d] * back;
}

static void props_build(void)
{
    int x, y, d;
    nProp = 0;
    safeProp = paintProp = -1;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            switch (cell[y][x]) {
            case 'S': prop_add(PR_SCHRANK, x, y, face_dir(x, y), 26); break;
            case 'G': prop_add(PR_BUSCH, x, y, (int)(hash2(x, y) & 3), 0); break;
            case 'c': prop_add(PR_STATUE, x, y, face_dir(x, y), 0); break;
            case 'C': prop_add(PR_UHR, x, y, face_dir(x, y), 36); break;
            case 'U':
                if (cell[y][x - 1] != 'U' && cell[y - 1][x] != 'U') {
                    prop_add(PR_BRUNNEN, x, y, 0, 0);
                    props[nProp - 1].wx += HALF;
                    props[nProp - 1].wz -= HALF;
                }
                break;
            case 'X': safeProp = nProp; prop_add(PR_TRESOR, x, y, face_dir(x, y), 20); break;
            case 'P': paintProp = nProp; prop_add(PR_STAFFELEI, x, y, face_dir(x, y), 0); break;
            case 'T': prop_add(PR_TISCH, x, y, 0, 0); break;
            case 'O': d = wall_dir(x, y); prop_add(PR_SOFA, x, y, (d + 2) & 3, 20); break;
            case 'k': prop_add(PR_KISTE, x, y, 0, 0); props[nProp - 1].yaw = (short)(hash2(x, y) * 3); break;
            case 'o': prop_add(PR_KUEBEL, x, y, 0, 0); break;
            case 'l': prop_add(PR_LAMPE, x, y, 0, 0); break;
            case 'p': prop_add(PR_LATERNE, x, y, 0, 0); break;
            case 's': d = wall_dir(x, y); prop_add(PR_SCHALTER, x, y, (d + 2) & 3, HALF - 6); break;
            case 'F': d = wall_dir(x, y); prop_add(PR_SICHERUNG, x, y, (d + 2) & 3, HALF - 10); break;
            }
        }
}

static void doors_build(void)
{
    int x, y;
    nDoor = 0;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            Door *d;
            doorAt[y][x] = -1;
            if (cls_of(cell[y][x]) != CL_DOOR || nDoor >= MAXDOOR) continue;
            d = &P.door[nDoor];
            d->x = (signed char)x; d->y = (signed char)y;
            /* Waende links und rechts: das Blatt laeuft in x, man geht von Nord nach Sued */
            d->axis = (cls(x - 1, y) == CL_TALL && cls(x + 1, y) == CL_TALL) ? 0 : 1;
            d->locked = cell[y][x] == 'Q';
            d->open = d->t = 0;
            d->by = -1;
            if (d->axis == 0) d->swing = walk_open(x, y + 1) ? 1 : -1;     /* nach Sueden auf */
            else d->swing = walk_open(x + 1, y) ? -1 : 1;                 /* nach Osten auf  */
            doorAt[y][x] = (signed char)nDoor++;
        }
}

static int door_passable(int x, int y)
{
    int i = doorAt[y][x];
    return i >= 0 && P.door[i].t >= DOOR_T - 4;
}

/* Raeume: zusammenhaengende Felder ohne Waende, Tueren trennen */
static void regions_build(void)
{
    static signed char qx[MW * MH], qy[MW * MH];
    int x, y;
    nRegion = 0;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) region[y][x] = 0;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            int h = 0, t = 0, c = cls(x, y);
            if (region[y][x] || c == CL_TALL || c == CL_DOOR) continue;
            nRegion++;
            region[y][x] = (u_char)nRegion;
            qx[t] = (signed char)x; qy[t] = (signed char)y; t++;
            while (h < t) {
                int cx = qx[h], cy = qy[h], d;
                h++;
                for (d = 0; d < 4; d++) {
                    int nx = cx + DX4[d], ny = cy + DY4[d], nc;
                    if (!in_map(nx, ny) || region[ny][nx]) continue;
                    nc = cls(nx, ny);
                    if (nc == CL_TALL || nc == CL_DOOR) continue;
                    region[ny][nx] = (u_char)nRegion;
                    qx[t] = (signed char)nx; qy[t] = (signed char)ny; t++;
                }
            }
        }
}

/* Boden unter Moebeln, Funden und Schaltern: der haeufigste Boden ringsum */
static int is_floor_char(int c)
{
    return c == '.' || c == ',' || c == '_' || c == ':' || c == '=' || c == 'w';
}

static void floors_fill(void)
{
    int x, y, pass;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) flo[y][x] = is_floor_char(cell[y][x]) ? cell[y][x] : 0;
    for (pass = 0; pass < 4; pass++)
        for (y = 0; y < MH; y++)
            for (x = 0; x < MW; x++) {
                int d, cnt[6] = { 0, 0, 0, 0, 0, 0 }, best = -1, bn = 0;
                static const char fc[6] = { '.', ',', '_', ':', '=', 'w' };
                if (flo[y][x]) continue;
                for (d = 0; d < 8; d++) {
                    int nx = x + DX8[d], ny = y + DY8[d], k;
                    if (!in_map(nx, ny) || !flo[ny][nx]) continue;
                    for (k = 0; k < 6; k++) if (flo[ny][nx] == fc[k]) cnt[k] += (d & 1) ? 1 : 2;
                }
                for (d = 0; d < 6; d++) if (cnt[d] > bn) { bn = cnt[d]; best = d; }
                if (best >= 0) flo[y][x] = fc[best];
                else if (pass == 3) flo[y][x] = '.';
            }
}

/* ================================================================== Spielstand, Meldungen, Ton */

enum { S_TITLE, S_STORY, S_INTRO, S_PLAY, S_PAUSE, S_MAP, S_NOTE, S_CAUGHT, S_RESULT, S_END };
static int state, stateT, frame;

/* Wertung der Ebene (bleibt beim Erwischtwerden) */
static long lvTime;
static int  lvSeen, lvKnock, lvCaught;

static char msgText[40], msgText2[40];
static int  msgTime;
static void msg2(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 39 && a[i]; i++) msgText[i] = a[i];
    msgText[i] = 0;
    for (i = 0; b && i < 39 && b[i]; i++) msgText2[i] = b[i];
    msgText2[i] = 0;
    msgTime = 160;
}
static void msg(const char *a) { msg2(a, 0); }

/* "NAME: text" */
static void say(const char *name, const char *text)
{
    static char line[40];
    int i = 0, j;
    for (j = 0; name[j] && i < 20; j++) line[i++] = name[j];
    line[i++] = ':';
    line[i++] = ' ';
    for (j = 0; text[j] && i < 39; j++) line[i++] = text[j];
    line[i] = 0;
    msg(line);
}

static SoundSample sndStep, sndGravel, sndCreak, sndDoor, sndSwitch, sndPin, sndSlip, sndDial;
static SoundSample sndSafe, sndPickup, sndEther, sndSnore, sndHm, sndHe, sndWhistle, sndBark;
static SoundSample sndThrow, sndPebble, sndSplash, sndCaught, sndClock, sndBell, sndPage, sndMove, sndSelect;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackSneak = XATRACK_SCHLEICHEN;
static const XaTrack trackAlarm = XATRACK_ALARM;
static int musicNow = -1;                       /* 0 Titel, 1 Schleichen, 2 Alarm      */

static void music_to(int which)
{
    if (which == musicNow) return;
    musicNow = which;
    music_play(which == 0 ? &trackTitle : which == 1 ? &trackSneak : &trackAlarm, 1);
}

static int camYaw;                              /* Blickrichtung der Kamera            */

/* Geraeusch an einem Ort: leiser mit der Entfernung zu Ida, links/rechts nach der Kamera */
static void sfx_at(const SoundSample *s, long wx, long wz, int vol)
{
    long dx = wx - P.ida.x, dz = wz - P.ida.z, d = dist2d(dx, dz);
    int v, voice, pan, l, r;
    if (d >= 2000) return;
    v = (int)((vol * (2000 - d)) / 2000);
    pan = isin(r3d_atan2((int)dx, (int)dz) - camYaw);
    l = (v * (4096 - (pan >> 1))) >> 12;
    r = (v * (4096 + (pan >> 1))) >> 12;
    voice = sound_fx(s, v);
    sound_set_volume(voice, CLAMP(l, 0, 0x3fff), CLAMP(r, 0, 0x3fff));
}

static u_short padNew;
static void input_latch(void)
{
    int b;
    padNew = 0;
    for (b = 0; b < 16; b++) if (pad_pressed(0, (u_short)(1 << b))) padNew |= (u_short)(1 << b);
}

static int pressed(u_short m)
{
    if (!(padNew & m)) return 0;
    padNew &= (u_short)~m;
    return 1;
}

/* ================================================================== Effekte */

enum { FX_GLOW, FX_DUST, FX_SPARK, FX_ZZZ };
typedef struct { VECTOR pos; short kind, t, life, size, vx, vy, vz; u_char r, g, b, pad; } Fx;
#define MAX_FX 40
static Fx fxs[MAX_FX];

static Fx *fx_add(int kind, long x, long y, long z, int size, int life, int r, int g, int b)
{
    int i, best = 0;
    Fx *f;
    for (i = 0; i < MAX_FX; i++) {
        if (!fxs[i].life) { best = i; break; }
        if (fxs[i].t > fxs[best].t) best = i;
    }
    f = &fxs[best];
    f->pos.vx = x; f->pos.vy = y; f->pos.vz = z;
    f->kind = (short)kind;
    f->t = 0;
    f->life = (short)life;
    f->size = (short)size;
    f->vx = f->vy = f->vz = 0;
    f->r = (u_char)r; f->g = (u_char)g; f->b = (u_char)b;
    return f;
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->pos.vx += f->vx; f->pos.vy += f->vy; f->pos.vz += f->vz;
        if (f->kind == FX_SPARK) f->vy += 1;
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Ringe auf dem Boden: wie weit ein Geraeusch traegt */
#define MAXRING 6
typedef struct { long x, z; short r, t; u_char loud; } Ring;
static Ring rings[MAXRING];

static void ring_add(long x, long z, int r, int loud)
{
    int i, best = 0;
    for (i = 0; i < MAXRING; i++) {
        if (!rings[i].t) { best = i; break; }
        if (rings[i].t > rings[best].t) best = i;
    }
    rings[best].x = x; rings[best].z = z;
    rings[best].r = (short)r;
    rings[best].t = 1;
    rings[best].loud = (u_char)loud;
}

/* ================================================================== Sicht und Geraeusch */

/* haelt die Sicht auf? low = 1: auch Niedriges (das Ziel duckt sich) */
static int sight_block(int x, int y, int low)
{
    int c = cls(x, y);
    if (c == CL_TALL) return 1;
    if (c == CL_DOOR) return !door_passable(x, y);
    return low && c == CL_LOW;
}

/* Sichtlinie zwischen zwei Weltpunkten, in Schritten von 32 abgetastet */
static int sight_los(long x0, long z0, long x1, long z1, int low)
{
    long dx = x1 - x0, dz = z1 - z0, d = dist2d(dx, dz);
    int n = (int)(d >> 5), i, sx = TILE_X(x0), sy = TILE_Y(z0), ex = TILE_X(x1), ey = TILE_Y(z1);
    for (i = 1; i < n; i++) {
        long px = x0 + dx * i / n, pz = z0 + dz * i / n;
        int tx = TILE_X(px), ty = TILE_Y(pz);
        if ((tx == sx && ty == sy) || (tx == ex && ty == ey)) continue;
        if (sight_block(tx, ty, low)) return 0;
    }
    return 1;
}

/* Wege fuer Wachen: Boden und Tueren (verschlossene erst, wenn Ida sie geknackt hat) */
static int guard_walk(int x, int y)
{
    int c = cls(x, y);
    if (c == CL_FLOOR) return 1;
    if (c == CL_DOOR) return !P.door[(int)doorAt[y][x]].locked;
    return 0;
}

static u_char nd[MH][MW];                       /* Breitensuche fuer Geraeusche */
static void guard_hear(int g, int x, int y, int loud);

/* Ein Geraeusch auf Feld (x, y) traegt r Felder weit, um Ecken herum; geschlossene Tueren
   daempfen. Wachen in Reichweite hoeren es. */
static void noise(int x, int y, int r, int loud)
{
    static signed char qx[MW * MH], qy[MW * MH];
    int h = 0, t = 0, i, rr;
    if (r <= 0 || !in_map(x, y)) return;
    for (i = 0; i < MW * MH; i++) ((u_char *)nd)[i] = 255;
    nd[y][x] = 0;
    qx[t] = (signed char)x; qy[t] = (signed char)y; t++;
    while (h < t) {
        int cx = qx[h], cy = qy[h], d;
        h++;
        if (nd[cy][cx] >= r + 2) continue;
        for (d = 0; d < 4; d++) {
            int nx = cx + DX4[d], ny = cy + DY4[d], c, cost;
            if (!in_map(nx, ny)) continue;
            c = cls(nx, ny);
            if (c == CL_TALL) continue;
            cost = (c == CL_DOOR && !door_passable(nx, ny)) ? 3 : 1;
            if (nd[cy][cx] + cost >= nd[ny][nx] || t >= MW * MH) continue;
            nd[ny][nx] = (u_char)(nd[cy][cx] + cost);
            qx[t] = (signed char)nx; qy[t] = (signed char)ny; t++;
        }
    }
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        int gx = TILE_X(g->x), gy = TILE_Y(g->z);
        rr = r + (g->kind == GK_HUND ? 2 : 0);
        if (in_map(gx, gy) && nd[gy][gx] <= rr) guard_hear(i, x, y, loud);
    }
    ring_add(WX(x), WZ(y), r * T, loud);
}

/* ================================================================== Tueren, Lampen, Sicherung */

/* loud: Ida war es (die Wachen hoeren es); oeffnet eine Wache, wundert sich niemand */
static void door_set(int i, int open, int loud)
{
    Door *d = &P.door[i];
    if (d->open == open) return;
    d->open = (u_char)open;
    sfx_at(&sndDoor, WX(d->x), WZ(d->y), 0x2200);
    if (loud) noise(d->x, d->y, 2, 0);
}

static void doors_update(void)
{
    int i;
    for (i = 0; i < nDoor; i++) {
        Door *d = &P.door[i];
        if (d->open && d->t < DOOR_T) d->t++;
        else if (!d->open && d->t > 0) d->t--;
    }
}

/* Lichtschalter: alle Lampen im Raum des Schalters an oder aus */
static int region_lit(int reg)
{
    int i;
    for (i = 0; i < nLamp; i++) if (lamps[i].region == reg && lamps[i].kind != LK_MOON && P.lampOn[i]) return 1;
    return 0;
}

static void switch_flip(int x, int y, int on)
{
    int i, reg = region[y][x];
    for (i = 0; i < nLamp; i++) if (lamps[i].region == reg && lamps[i].kind != LK_MOON) P.lampOn[i] = (u_char)on;
    sfx_at(&sndSwitch, WX(x), WZ(y), 0x2400);
    light_update();
}

static void guards_lights_out(int x, int y, int fuse);

/* ================================================================== Kamera */

static int    camRot;                           /* Ziel in Vierteln                     */
static VECTOR camPos, camLook;
static long   leadX, leadZ, panX, panZ;
/* nicht zu steil und nicht zu weitwinklig: sonst sieht man Figuren am unteren Bildrand
   fast senkrecht von oben, und sie wirken, als laegen sie */
#define CAM_BACK 760
#define CAM_UP   900

static void camera_update(int snap)
{
    long tx, tz, ex, ez;
    camYaw = turn_to(camYaw, (camRot & 3) * 1024, snap ? 4096 : 56);
    tx = CLAMP(P.ida.x + leadX + panX, 4 * T, (MW - 4) * T);
    tz = CLAMP(P.ida.z + leadZ + panZ, 4 * T, (MH - 4) * T);
    if (snap) { camLook.vx = tx; camLook.vz = tz; }
    camLook.vx += (tx - camLook.vx) >> 3;
    camLook.vz += (tz - camLook.vz) >> 3;
    camLook.vy = -40;
    ex = camLook.vx - ((isin(camYaw) * CAM_BACK) >> 12);
    ez = camLook.vz - ((icos(camYaw) * CAM_BACK) >> 12);
    camPos.vx = ex;
    camPos.vy = -CAM_UP;
    camPos.vz = ez;
}

static void camera_apply(void)
{
    r3d_camera_lookat(&camPos, &camLook);
}

/* Steuerkreuz -> Richtung in der Welt (relativ zur Kamera), 4096 = 1; 0 = nichts gedrueckt */
static int pad_dir(long *dx, long *dz)
{
    int fx = 0, fz = 0;
    long s = isin(camYaw), c = icos(camYaw);
    if (pad_held(0, PADLup)) fz++;
    if (pad_held(0, PADLdown)) fz--;
    if (pad_held(0, PADLright)) fx++;
    if (pad_held(0, PADLleft)) fx--;
    if (!fx && !fz) return 0;
    /* vorne = (sin, cos) der Kamera, rechts = (cos, -sin) */
    *dx = fz * s + fx * c;
    *dz = fz * c - fx * s;
    if (fx && fz) { *dx = (*dx * 2896) >> 12; *dz = (*dz * 2896) >> 12; }
    return 1;
}

/* ================================================================== Ida */

#define IDA_R      30
#define SPD_SNEAK  40                           /* Einheiten je Bild * 16 */
#define SPD_WALK   70
#define SPD_RUN    118

static int stepAcc, stepN, idaPhase;
static int pickPins, pickT, pickC, pickW, pickDoor;
static int dialVal, dialHold;
static int noteIdx;
static long pebX, pebZ, pebX0, pebZ0;
static int pebT, pebOn;
#define PEB_T 26

static int ida_blocked(int x, int y)
{
    int c = cls(x, y);
    if (c == CL_FLOOR) return 0;
    if (c == CL_DOOR) return !door_passable(x, y);
    return 1;
}

/* Kreis gegen die Felder ringsum: hinausschieben, so gleitet sie an Waenden entlang */
static void collide(long *px, long *pz, int r)
{
    int it, i, j;
    for (it = 0; it < 2; it++) {
        int tx = TILE_X(*px), ty = TILE_Y(*pz);
        for (j = -1; j <= 1; j++)
            for (i = -1; i <= 1; i++) {
                int x = tx + i, y = ty + j;
                long bx0, bz0, cx, cz, dx, dz, d2;
                if (!ida_blocked(x, y)) continue;
                bx0 = (long)x * T;
                bz0 = (long)(MH - 1 - y) * T;
                cx = CLAMP(*px, bx0, bx0 + T);
                cz = CLAMP(*pz, bz0, bz0 + T);
                dx = *px - cx; dz = *pz - cz;
                d2 = dx * dx + dz * dz;
                if (d2 >= (long)r * r) continue;
                if (d2 == 0) {                          /* Mitte im Feld: zur naechsten Kante */
                    long l = *px - bx0, rt = bx0 + T - *px, b = *pz - bz0, tp = bz0 + T - *pz;
                    if (l <= rt && l <= b && l <= tp) *px = bx0 - r;
                    else if (rt <= b && rt <= tp) *px = bx0 + T + r;
                    else if (b <= tp) *pz = bz0 - r;
                    else *pz = bz0 + T + r;
                } else {
                    long d = isqrt(d2);
                    *px = cx + dx * r / d;
                    *pz = cz + dz * r / d;
                }
            }
    }
}

static int ida_tx(void) { return TILE_X(P.ida.x); }
static int ida_ty(void) { return TILE_Y(P.ida.z); }

/* Fund aufheben */
static void item_take(int i)
{
    const Item *it = &items[i];
    Ida *a = &P.ida;
    static char line[40];
    P.taken[i] = 1;
    cell[(int)it->y][(int)it->x] = flo[(int)it->y][(int)it->x];
    switch (it->kind) {
    case IT_KIESEL: a->pebbles += 3; msg("KIESELSTEINE (+3)"); break;
    case IT_AETHER: a->ether++; msg("EIN FLAESCHCHEN AETHER"); break;
    case IT_KEY: a->key = 1; msg2("DER SCHLUESSEL ZUM WINTERGARTEN", "JETZT ZUR TUER DER VILLA"); break;
    case IT_NOTE: {
        int n;
        a->notes++;
        noteIdx = -1;
        for (n = 0; n < L->nnotes; n++) if (L->notes[n].x == it->x && L->notes[n].y == it->y) noteIdx = n;
        if (noteIdx >= 0) { state = S_NOTE; stateT = 0; sound_fx(&sndPage, 0x2800); }
        break;
    }
    default:
        a->loot += lootValue[(int)it->kind];
        a->nloot++;
        sprintf(line, "%s (+%d M)", itemName[(int)it->kind], lootValue[(int)it->kind]);
        msg(line);
        break;
    }
    sfx_at(&sndPickup, WX(it->x), WZ(it->y), 0x2600);
    fx_add(FX_GLOW, WX(it->x), -30, WZ(it->y), 40, 16, 120, 110, 70);
}

static void items_check(void)
{
    int i;
    for (i = 0; i < nItem; i++) {
        if (P.taken[i]) continue;
        if (ABS(WX(items[i].x) - P.ida.x) < 60 && ABS(WZ(items[i].y) - P.ida.z) < 60) item_take(i);
    }
}

/* Schritte: wie laut, haengt vom Boden ab (Kies, knarrende Dielen laut, Teppich leise) */
static void footstep(void)
{
    Ida *a = &P.ida;
    int x = ida_tx(), y = ida_ty(), f = in_map(x, y) ? flo[y][x] : '.', r = 0, vol = 0x1000;
    const SoundSample *s = &sndStep;
    stepN++;
    if (f == ',') { s = &sndGravel; r = a->run ? 6 : a->crouch ? 1 : 3; vol = a->crouch ? 0x1400 : 0x2400; }
    else if (f == '=') {
        if ((stepN & 1) || a->run) { s = &sndCreak; r = a->run ? 5 : a->crouch ? 2 : 3; vol = 0x2400; }
        else { r = a->run ? 5 : a->crouch ? 0 : 1; }
    } else if (f == '_') { r = a->run ? 2 : 0; vol = 0x0a00; }
    else { r = a->run ? 4 : a->crouch ? 0 : 1; vol = a->crouch ? 0x0800 : 0x1400; }
    if (a->run) vol += 0x0800;
    sound_fx(s, vol);
    if (r > 0) noise(x, y, r, a->run);
}

/* Was Ida mit X benutzen kann: das Feld vor ihr (oder ihr eigenes) */
enum { U_NONE, U_DOOR, U_PICK, U_SWITCH, U_FUSE, U_HIDE, U_SAFE, U_PAINT, U_CLOCK, U_EXIT };
static int useX, useY;

static int use_kind(int x, int y, int own)
{
    int c;
    if (!in_map(x, y)) return U_NONE;
    c = cell[y][x];
    if (own) return c == 's' ? U_SWITCH : c == 'F' ? U_FUSE : U_NONE;
    switch (c) {
    case 'D': return U_DOOR;
    case 'Q': return P.door[(int)doorAt[y][x]].locked ? U_PICK : U_DOOR;
    case 's': return U_SWITCH;
    case 'F': return U_FUSE;
    case 'S': case 'G': return U_HIDE;
    case 'X': return P.safeOpen ? U_NONE : U_SAFE;
    case 'P': return P.paintTaken ? U_NONE : U_PAINT;
    case 'C': return U_CLOCK;
    case 'E': return U_EXIT;
    }
    return U_NONE;
}

static int use_find(void)
{
    int x = ida_tx(), y = ida_ty(), d, best = U_NONE, bestDot = -9999, k;
    long fx = isin(P.ida.yaw), fz = icos(P.ida.yaw);
    k = use_kind(x, y, 1);
    if (k) { useX = x; useY = y; return k; }
    for (d = 0; d < 8; d++) {
        int nx = x + DX8[d], ny = y + DY8[d], dot;
        long ox, oz;
        k = use_kind(nx, ny, 0);
        if (!k) continue;
        ox = WX(nx) - P.ida.x; oz = WZ(ny) - P.ida.z;
        if (dist2d(ox, oz) > ((d & 1) ? 150 : 128)) continue;
        dot = (int)((ox * fx + oz * fz) >> 12);
        if ((k == U_DOOR || k == U_PICK || k == U_EXIT) && (d & 1)) continue;   /* Tueren nur gerade */
        if (dot > bestDot) { bestDot = dot; best = k; useX = nx; useY = ny; }
    }
    return best;
}

static long guard_sees(int i);
static void guard_goto(int i, int x, int y);
static void checkpoint(void);
static void level_done(void);
static void caught_start(int g);
static int  guards_hunting(void);

static void ida_use(int k)
{
    Ida *a = &P.ida;
    int i;
    switch (k) {
    case U_DOOR:
        i = doorAt[useY][useX];
        if (P.door[i].open && TILE_X(a->x) == useX && TILE_Y(a->z) == useY) break;
        door_set(i, !P.door[i].open, 1);
        a->state = IS_USE; a->t = 0;
        break;
    case U_PICK:
        pickDoor = doorAt[useY][useX];
        pickPins = 0; pickT = 0;
        pickC = 30 + rnd(40); pickW = 13;
        a->state = IS_PICK;
        break;
    case U_SWITCH: {
        int on = !region_lit(region[useY][useX]);
        switch_flip(useX, useY, on);
        if (!on) guards_lights_out(useX, useY, 0);
        a->state = IS_USE; a->t = 0;
        break;
    }
    case U_FUSE:
        P.fuse = !P.fuse;
        sfx_at(&sndSwitch, WX(useX), WZ(useY), 0x3000);
        noise(useX, useY, 2, 0);
        light_update();
        if (P.fuse) {
            msg2("ALLE LAMPEN SIND AUS.", "GLEICH KOMMT JEMAND NACHSEHEN");
            guards_lights_out(useX, useY, 1);
        }
        a->state = IS_USE; a->t = 0;
        break;
    case U_HIDE:
        a->hideX = (signed char)ida_tx(); a->hideY = (signed char)ida_ty();
        /* wer gerade zusieht, weiss, wo sie steckt */
        for (i = 0; i < nGuard; i++) {
            Guard *g = &P.guard[i];
            if ((g->state != GS_ALERT && g->susp < 600) || !guard_sees(i)) continue;
            g->sawHide = 1;
            g->lastX = a->hideX; g->lastY = a->hideY;
            if (g->state == GS_ALERT) guard_goto(i, a->hideX, a->hideY);
        }
        a->state = IS_HIDE;
        a->t = 0;
        a->x = WX(useX); a->z = WZ(useY);
        sfx_at(cell[useY][useX] == 'S' ? &sndDoor : &sndGravel, a->x, a->z, 0x1800);
        break;
    case U_SAFE:
        dialVal = 0; dialHold = 0;
        a->state = IS_SAFE;
        break;
    case U_PAINT:
        a->state = IS_PAINT; a->t = 0;
        break;
    case U_CLOCK:
        if (guards_hunting()) { msg2("NICHT JETZT -", "SIE SUCHEN NOCH NACH DIR"); break; }
        checkpoint();
        sfx_at(&sndClock, WX(useX), WZ(useY), 0x3000);
        msg2("DIE STANDUHR SCHLAEGT.", "(BIS HIERHER GESICHERT)");
        break;
    case U_EXIT:
        if (lvl == 0 && !a->key) { msg2("DIE TUER ZUM WINTERGARTEN", "IST VERSCHLOSSEN"); break; }
        if (lvl == 1 && !a->gkey) { msg2("DIE TREPPE ZUR GALERIE IST ZU.", "DER SCHLUESSEL LIEGT IM TRESOR"); break; }
        if (lvl == 2 && !a->paint) { msg2("NICHT OHNE DEN NACHTFALTER!", 0); break; }
        a->state = IS_EXIT; a->t = 0;
        a->yaw = (short)r3d_atan2((int)(WX(useX) - a->x), (int)(WZ(useY) - a->z));
        sfx_at(&sndDoor, a->x, a->z, 0x2800);
        break;
    }
}

/* ---- Dietrich: eine Nadel schwingt, X im hellen Bereich setzt einen Stift ---- */
static int pick_needle(void) { return 50 + ((isin(pickT * (26 + pickPins * 8)) * 48) >> 12); }

static void pick_update(void)
{
    Ida *a = &P.ida;
    pickT++;
    if (pressed(PADRright)) { a->state = IS_FREE; return; }
    if (pressed(PADRdown)) {
        int n = pick_needle();
        if (ABS(n - pickC) <= pickW) {
            pickPins++;
            sound_fx(&sndPin, 0x2c00);
            if (pickPins >= 3) {
                Door *d = &P.door[pickDoor];
                d->locked = 0;
                door_set(pickDoor, 1, 1);
                msg("DAS SCHLOSS IST OFFEN");
                a->state = IS_FREE;
                return;
            }
            pickC = 20 + rnd(60);
            pickW -= 3;
        } else {
            if (pickPins > 0) pickPins--;
            sound_fx(&sndSlip, 0x2c00);
            noise(ida_tx(), ida_ty(), 2, 0);
        }
    }
}

/* ---- Tresor: Zahlenrad 0..99, bei der richtigen Zahl klickt es leise ---- */
static void safe_update(void)
{
    Ida *a = &P.ida;
    int dir = 0, old = dialVal;
    if (pressed(PADRright)) { a->state = IS_FREE; return; }
    if (pad_held(0, PADLleft)) dir = -1;
    if (pad_held(0, PADLright)) dir = 1;
    if (dir) {
        dialHold++;
        if (dialHold == 1 || (dialHold > 16 && (dialHold & 1)) || (dialHold > 40)) dialVal = (dialVal + dir + 100) % 100;
    } else dialHold = 0;
    if (dialVal != old) {
        if (dialVal == L->code[P.safeStep]) sound_fx(&sndDial, 0x3400);
        else if ((dialVal & 1) == 0) sound_fx(&sndDial, 0x0800);
    }
    if (pressed(PADRdown)) {
        if (dialVal == L->code[P.safeStep]) {
            P.safeStep++;
            sound_fx(&sndPin, 0x3000);
            if (P.safeStep >= 3) {
                P.safeOpen = 1;
                a->gkey = 1;
                a->loot += 900;
                a->nloot++;
                sound_fx(&sndSafe, 0x3800);
                msg2("BANKNOTEN (+900 M) UND DER", "SCHLUESSEL ZUR GALERIE!");
                a->state = IS_FREE;
            }
        } else {
            P.safeStep = 0;
            sound_fx(&sndSlip, 0x3000);
        }
    }
}

/* ---- Steinchen: zielen und werfen ---- */
static void aim_clamp(void)
{
    Ida *a = &P.ida;
    long dx = a->aimX - a->x, dz = a->aimZ - a->z, d = dist2d(dx, dz);
    if (d > 7 * T) { a->aimX = a->x + dx * 7 * T / d; a->aimZ = a->z + dz * 7 * T / d; }
}

/* Wo landet das Steinchen? Vor der ersten Wand auf dem Weg */
static void throw_target(long *ox, long *oz)
{
    Ida *a = &P.ida;
    long dx = a->aimX - a->x, dz = a->aimZ - a->z, d = dist2d(dx, dz);
    int n = (int)(d >> 4), i;
    *ox = a->x; *oz = a->z;
    for (i = 1; i <= n; i++) {
        long px = a->x + dx * i / n, pz = a->z + dz * i / n;
        int c = cls(TILE_X(px), TILE_Y(pz));
        if (c == CL_TALL || (c == CL_DOOR && !door_passable(TILE_X(px), TILE_Y(pz)))) break;
        *ox = px; *oz = pz;
    }
}

static void pebble_update(void)
{
    if (!pebOn) return;
    if (++pebT < PEB_T) return;
    pebOn = 0;
    {
        int x = TILE_X(pebX), y = TILE_Y(pebZ), c = cls(x, y);
        if (c == CL_WATER || (in_map(x, y) && cell[y][x] == 'U')) sfx_at(&sndSplash, pebX, pebZ, 0x3000);
        else sfx_at(&sndPebble, pebX, pebZ, 0x3400);
        noise(x, y, 6, 1);
        fx_add(FX_DUST, pebX, -6, pebZ, 14, 20, 60, 56, 50);
    }
}

/* Aether von hinten: eine Wache nah vor Ida, die sie nicht sieht und ihr den Ruecken zukehrt */
static int takedown_target(void)
{
    Ida *a = &P.ida;
    int i, best = -1;
    long bd = 100;
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        long dx = g->x - a->x, dz = g->z - a->z, d = dist2d(dx, dz);
        int toG = r3d_atan2((int)dx, (int)dz);
        if (g->state == GS_SLEEP || g->state == GS_ALERT || g->state == GS_CATCH || g->state == GS_WAKE) continue;
        if (d >= bd) continue;
        if (ABS(r3d_angle_diff(toG, a->yaw)) > DEG(70)) continue;       /* vor Ida          */
        if (ABS(r3d_angle_diff(toG, g->yaw + g->head)) > DEG(80)) continue;     /* sie steht hinter ihm */
        bd = d; best = i;
    }
    return best;
}

static void guard_knockout(int i);

static void ida_update(void)
{
    Ida *a = &P.ida;
    long dx, dz;
    int k;
    a->moving = 0;
    switch (a->state) {
    case IS_HIDE:
        a->t++;
        if (a->t > 20 && (pressed(PADRdown) || pad_dir(&dx, &dz))) {
            a->x = WX(a->hideX); a->z = WZ(a->hideY);
            a->state = IS_FREE;
            sfx_at(&sndDoor, a->x, a->z, 0x1400);
        }
        return;
    case IS_PICK: pick_update(); return;
    case IS_SAFE: safe_update(); return;
    case IS_USE:
        if (++a->t > 14) a->state = IS_FREE;
        return;
    case IS_TAKE:
        if (++a->t > 44) a->state = IS_FREE;
        return;
    case IS_PAINT:
        if (++a->t == 40) {
            int i;
            a->paint = 1;
            P.paintTaken = 1;
            P.alarm = 3; P.alarmT = 0;
            sound_fx(&sndBell, 0x3fff);
            msg2("DER KLINGELDRAHT!", "DAS GANZE HAUS IST WACH - RAUS!");
            for (i = 0; i < nGuard; i++) {
                Guard *g = &P.guard[i];
                if (g->state == GS_SLEEP) continue;
                guard_hear(i, useX, useY, 2);
            }
        }
        if (a->t > 60) a->state = IS_FREE;
        return;
    case IS_EXIT:
        a->t++;
        idaPhase += 90;
        a->x += (isin(a->yaw) * 2) >> 12;
        a->z += (icos(a->yaw) * 2) >> 12;
        if (a->t == 50) level_done();
        return;
    case IS_CAUGHT:
        a->t++;
        return;
    case IS_AIM:
        if (pad_dir(&dx, &dz)) {
            a->aimX += (dx * 12) >> 12;
            a->aimZ += (dz * 12) >> 12;
            aim_clamp();
        }
        a->yaw = (short)turn_to(a->yaw, r3d_atan2((int)(a->aimX - a->x), (int)(a->aimZ - a->z)), 160);
        if (!pad_held(0, PADRup)) {
            throw_target(&pebX, &pebZ);
            pebX0 = a->x; pebZ0 = a->z;
            pebT = 0; pebOn = 1;
            a->pebbles--;
            sound_fx(&sndThrow, 0x2400);
            a->state = IS_USE; a->t = 0;
        } else if (pressed(PADRright)) a->state = IS_FREE;
        return;
    }

    /* frei: gehen, ducken, rennen */
    if (pressed(PADRright)) {
        a->crouch = !a->crouch;
        sound_fx(&sndMove, 0x1000);
    }
    a->run = pad_held(0, PADR2) && !pad_held(0, PADL2);
    if (a->run) a->crouch = 0;
    if (!pad_held(0, PADL2) && pad_dir(&dx, &dz)) {
        int spd = a->run ? SPD_RUN : a->crouch ? SPD_SNEAK : SPD_WALK, want = r3d_atan2((int)dx, (int)dz);
        long ox = a->x, oz = a->z, moved;
        a->speed = (short)spd;
        a->yaw = (short)turn_to(a->yaw, want, a->run ? 260 : 200);
        a->x += (dx * spd) >> 16;
        a->z += (dz * spd) >> 16;
        collide(&a->x, &a->z, IDA_R);
        moved = dist2d(a->x - ox, a->z - oz);
        if (moved > 0) {
            a->moving = 1;
            idaPhase += a->run ? 150 : a->crouch ? 70 : 96;
        }
        stepAcc += (int)moved;
        if (stepAcc > (a->run ? 92 : a->crouch ? 60 : 72)) { stepAcc = 0; footstep(); }
        /* Fuehrung der Kamera in Laufrichtung */
        leadX += ((((dx * 110) >> 12) - leadX) >> 4);
        leadZ += ((((dz * 110) >> 12) - leadZ) >> 4);
    } else a->speed = 0;
    /* L2: umsehen */
    if (pad_held(0, PADL2) && pad_dir(&dx, &dz)) {
        panX += (dx * 14) >> 12;
        panZ += (dz * 14) >> 12;
        {
            long d = dist2d(panX, panZ);
            if (d > 760) { panX = panX * 760 / d; panZ = panZ * 760 / d; }
        }
    } else if (!pad_held(0, PADL2)) {
        panX -= panX >> 3;
        panZ -= panZ >> 3;
    }
    if (pressed(PADL1)) { camRot = (camRot + 1) & 3; sound_fx(&sndMove, 0x0c00); }
    if (pressed(PADR1)) { camRot = (camRot + 3) & 3; sound_fx(&sndMove, 0x0c00); }

    items_check();
    if (state != S_PLAY) return;

    if (pressed(PADRdown)) {
        k = use_find();
        if (k) ida_use(k);
    } else if (pressed(PADRleft)) {
        k = takedown_target();
        if (k >= 0 && a->ether > 0) {
            a->ether--;
            a->state = IS_TAKE; a->t = 0;
            a->yaw = (short)r3d_atan2((int)(P.guard[k].x - a->x), (int)(P.guard[k].z - a->z));
            guard_knockout(k);
        } else if (k >= 0) msg("KEIN AETHER MEHR");
        else if (a->ether > 0) msg2("AETHER WIRKT NUR VON HINTEN,", "SO NAH, DASS MAN IHN RIECHT");
    } else if (pressed(PADRup)) {
        if (a->pebbles > 0 && !pebOn) {
            a->state = IS_AIM;
            a->aimX = a->x + ((isin(a->yaw) * 3 * T) >> 12);
            a->aimZ = a->z + ((icos(a->yaw) * 3 * T) >> 12);
        } else if (!a->pebbles) msg("KEINE KIESELSTEINE MEHR");
    }
}

/* ================================================================== Wachen */

/* Wachmann, Hund, Diener, Oberwachtmeister: wie weit sie sehen (Felder * 16), wie schnell sie
   gehen und laufen (Einheiten je Bild * 16) */
static const short gkRange[NGK] = { 104, 72, 84, 116 };
static const short gkWalk[NGK]  = { 46, 54, 42, 48 };
static const short gkRun[NGK]   = { 94, 126, 84, 100 };
#define SUSP_SEE   300                          /* ab hier "?" */
#define SUSP_ALERT 1000                         /* ab hier "!" */
#define CONE_HALF  DEG(42)

static u_char gdist[KZ_MAXGUARDS][MH][MW];      /* Weg zum Ziel: Schritte je Feld (Breitensuche) */
static short  swX[64], swY[64];                 /* ein Lichtschalter je Raum                     */
static u_char lampInit[MAXLAMP];
static int    huntQuiet;                        /* Bilder ohne Jagd (fuer die Musik)             */

static const char *gname(int i) { return L->guards[i].name; }

/* Breitensuche vom Ziel aus ueber alle Felder, die Wachen betreten */
static void path_build(int i, int tx, int ty)
{
    static signed char qx[MW * MH], qy[MW * MH];
    u_char (*dd)[MW] = gdist[i];
    int h = 0, t = 0, k;
    Guard *g = &P.guard[i];
    for (k = 0; k < MW * MH; k++) ((u_char *)dd)[k] = 255;
    g->gx = (signed char)tx; g->gy = (signed char)ty;
    g->nx = (signed char)TILE_X(g->x); g->ny = (signed char)TILE_Y(g->z);
    if (!in_map(tx, ty)) return;
    dd[ty][tx] = 0;
    qx[t] = (signed char)tx; qy[t] = (signed char)ty; t++;
    while (h < t) {
        int cx = qx[h], cy = qy[h], d;
        h++;
        for (d = 0; d < 4; d++) {
            int nx = cx + DX4[d], ny = cy + DY4[d];
            if (!in_map(nx, ny) || dd[ny][nx] != 255 || !guard_walk(nx, ny)) continue;
            dd[ny][nx] = (u_char)(dd[cy][cx] + 1 < 254 ? dd[cy][cx] + 1 : 254);
            qx[t] = (signed char)nx; qy[t] = (signed char)ny; t++;
        }
    }
}

/* naechstes Feld: das mit dem kleinsten Abstand zum Ziel, schraeg nur ohne Ecken zu schneiden */
static int path_next(int i, int x, int y, int *ox, int *oy)
{
    u_char (*dd)[MW] = gdist[i];
    int d, best = dd[y][x] * 10 + 10, bx = x, by = y;
    for (d = 0; d < 8; d++) {
        int nx = x + DX8[d], ny = y + DY8[d], v;
        if (!in_map(nx, ny) || !guard_walk(nx, ny)) continue;
        v = dd[ny][nx];
        if (v == 255) continue;
        if (d & 1) {                                    /* schraeg: 1,4 Schritte */
            if (!guard_walk(x + DX8[d], y) || !guard_walk(x, y + DY8[d])) continue;
            if (cls(nx, ny) == CL_DOOR || cls(x, y) == CL_DOOR) continue;
            v = v * 10 + 14;
        } else v = v * 10 + 10;
        if (v < best) { best = v; bx = nx; by = ny; }
    }
    *ox = bx; *oy = by;
    return bx != x || by != y;
}

/* ein Schritt auf dem Weg; 1 = am Ziel angekommen */
static int guard_move(int i, int spd)
{
    Guard *g = &P.guard[i];
    long tx = WX(g->nx), tz = WZ(g->ny), dx = tx - g->x, dz = tz - g->z, d = dist2d(dx, dz);
    int step = (spd + ((frame * 7 + i * 5) & 15)) >> 4, di;
    g->moving = 0;
    if (d <= step) {
        int nx, ny;
        g->x = tx; g->z = tz;
        /* Tuer hinter sich schliessen, wenn er sie geoeffnet hat */
        if (g->doorBy >= 0) {
            Door *dr = &P.door[(int)g->doorBy];
            int ix = TILE_X(P.ida.x), iy = TILE_Y(P.ida.z);
            if ((dr->x != g->nx || dr->y != g->ny) && (ix != dr->x || iy != dr->y)) {
                door_set(g->doorBy, 0, 0);
                g->doorBy = -1;
            }
        }
        if (g->nx == g->gx && g->ny == g->gy) return 1;
        if (!path_next(i, g->nx, g->ny, &nx, &ny)) return 1;          /* kommt nicht weiter */
        di = in_map(nx, ny) ? doorAt[ny][nx] : -1;
        if (di >= 0 && !door_passable(nx, ny)) {                    /* Tuer oeffnen und warten */
            if (!P.door[di].open) {
                door_set(di, 1, 0);
                if (g->doorBy < 0) g->doorBy = (signed char)di;
            }
            g->yaw = (short)turn_to(g->yaw, r3d_atan2((int)(WX(nx) - g->x), (int)(WZ(ny) - g->z)), 90);
            return 0;
        }
        g->nx = (signed char)nx; g->ny = (signed char)ny;
        return 0;
    }
    g->x += dx * step / d;
    g->z += dz * step / d;
    g->moving = 1;
    g->anim += (short)(spd * 3);
    g->yaw = (short)turn_to(g->yaw, r3d_atan2((int)dx, (int)dz), g->run ? 140 : 90);
    return 0;
}

static void guard_goto(int i, int x, int y)
{
    Guard *g = &P.guard[i];
    if (g->gx == x && g->gy == y && gdist[i][TILE_Y(g->z)][TILE_X(g->x)] != 255) return;
    path_build(i, x, y);
}

static void guard_state(int i, int s, int timer)
{
    Guard *g = &P.guard[i];
    g->state = (u_char)s;
    g->timer = (short)timer;
    if (s != GS_ALERT && s != GS_INVEST) g->run = 0;
}

/* zurueck auf die Runde */
static void guard_return(int i)
{
    Guard *g = &P.guard[i];
    const KzWay *w = &L->guards[i].way[(int)g->wp];
    guard_state(i, GS_RETURN, 0);
    guard_goto(i, w->x, w->y);
}

/* Ida als Feld, an dem man sie sucht (versteckt: das Feld vor dem Versteck) */
static void ida_spot(int *x, int *y)
{
    if (P.ida.state == IS_HIDE) { *x = P.ida.hideX; *y = P.ida.hideY; }
    else { *x = TILE_X(P.ida.x); *y = TILE_Y(P.ida.z); }
}

static void alarm_raise(void)
{
    if (P.alarm < 3) P.alarm++;
    P.alarmT = 0;
}

static void guard_alert(int i)
{
    Guard *g = &P.guard[i];
    int x, y;
    if (g->state == GS_ALERT) return;
    ida_spot(&x, &y);
    g->lastX = (signed char)x; g->lastY = (signed char)y;
    g->susp = SUSP_ALERT;
    g->lost = 0;
    guard_state(i, GS_ALERT, 0);
    g->run = 1;
    guard_goto(i, x, y);
    lvSeen++;
    alarm_raise();
    if (g->kind == GK_HUND) {
        sfx_at(&sndBark, g->x, g->z, 0x3800);
        noise(TILE_X(g->x), TILE_Y(g->z), 8, 2);
    } else if (g->kind == GK_DIENER) {
        say(gname(i), "EINBRECHER! ZU HILFE!");
        sfx_at(&sndBell, g->x, g->z, 0x3000);
        noise(TILE_X(g->x), TILE_Y(g->z), 14, 2);
    } else {
        say(gname(i), lvSeen & 1 ? "HE! STEHENBLEIBEN!" : "DA IST JEMAND!");
        sfx_at(&sndWhistle, g->x, g->z, 0x3800);
        noise(TILE_X(g->x), TILE_Y(g->z), 9, 2);
    }
    sfx_at(&sndHe, g->x, g->z, 0x3000);
}

/* Geraeusch gehoert: hinsehen, dann hingehen (loud 2: Pfiff, Glocke - sofort hinlaufen) */
static void guard_hear(int i, int x, int y, int loud)
{
    Guard *g = &P.guard[i];
    switch (g->state) {
    case GS_SLEEP: case GS_WAKE: case GS_CATCH:
        return;
    case GS_ALERT:
        if (loud == 2 && g->lost > 30) { g->lastX = (signed char)x; g->lastY = (signed char)y; guard_goto(i, x, y); }
        return;
    }
    g->lastX = (signed char)x; g->lastY = (signed char)y;
    if (loud == 2) {
        guard_state(i, GS_INVEST, 0);
        g->run = 1;
        guard_goto(i, x, y);
        return;
    }
    if (g->state == GS_INVEST || g->state == GS_SEARCH || g->state == GS_LOOK) {
        int was = g->state;
        guard_state(i, GS_INVEST, 0);
        g->run = (u_char)(was == GS_SEARCH);
        guard_goto(i, x, y);
        return;
    }
    guard_state(i, GS_SUSPECT, 50);
    if (!g->said) {
        sfx_at(g->kind == GK_HUND ? &sndBark : &sndHm, g->x, g->z, 0x2800);
        if (g->kind != GK_HUND) say(gname(i), loud ? "WAS WAR DAS?" : "HM? HAT DA WAS GEKNARRT?");
        g->said = 1;
    }
}

static void guard_knockout(int i)
{
    Guard *g = &P.guard[i];
    guard_state(i, GS_SLEEP, 60 * 60);
    g->susp = 0;
    g->run = 0;
    lvKnock++;
    sfx_at(&sndEther, g->x, g->z, 0x3000);
    noise(TILE_X(g->x), TILE_Y(g->z), 1, 0);
}

/* jemand hat das Licht ausgemacht: die naechste Wache im Raum (oder der Diener fuer die
   Sicherung) geht hin und macht es wieder an */
static void guards_lights_out(int x, int y, int fuse)
{
    int i, best = -1, bd = 9999;
    for (i = 0; i < nGuard; i++)                        /* schon jemand unterwegs? */
        if (P.guard[i].state == GS_RELIGHT && P.guard[i].sx == x && P.guard[i].sy == y) return;
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        int d;
        if (g->state == GS_SLEEP || g->state == GS_WAKE || g->state == GS_ALERT || g->state == GS_CATCH ||
            g->state == GS_RELIGHT || g->kind == GK_HUND) continue;
        d = ABS(TILE_X(g->x) - x) + ABS(TILE_Y(g->z) - y);
        if (fuse && g->kind == GK_DIENER) d -= 100;
        if (!fuse && region[TILE_Y(g->z)][TILE_X(g->x)] != region[y][x] && d > 6) continue;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return;
    {
        Guard *g = &P.guard[best];
        g->sx = (signed char)x; g->sy = (signed char)y;
        guard_state(best, GS_RELIGHT, 0);
        g->said = 2;
        guard_goto(best, x, y);
        say(gname(best), fuse ? "DIE SICHERUNG! ICH SEH NACH." : "WER HAT DAS LICHT AUSGEMACHT?");
        sfx_at(&sndHm, g->x, g->z, 0x2800);
    }
}

/* ---- Sehen ---- */

/* Wie hell Ida fuer die Wache i ist: Lampen und Mond, dazu die Laternen der Wachen und die
   Taschenlampe von Kroll */
static int ida_light(int i)
{
    Ida *a = &P.ida;
    int l = lum_at(a->x, a->z), j;
    for (j = 0; j < nGuard; j++) {
        Guard *g = &P.guard[j];
        long d;
        if (g->state == GS_SLEEP) continue;
        d = dist2d(g->x - a->x, g->z - a->z);
        if (g->kind == GK_WACHE && d < 220) l = l > 170 - (int)(d >> 1) ? l : 170 - (int)(d >> 1);
        if (g->kind == GK_KROLL && j == i && d < 6 * T &&
            ABS(r3d_angle_diff(r3d_atan2((int)(a->x - g->x), (int)(a->z - g->z)), g->yaw + g->head)) < DEG(20)) l = 230;
    }
    return l;
}

/* sieht die Wache Ida? Liefert den Abstand (0 = nein) */
/* wie weit die Wache i Ida gerade sehen wuerde: nach Licht, Haltung, Zustand und Alarm
   (so lang zeichnet sich auch der Sichtkegel) */
static long guard_range(int i)
{
    Guard *g = &P.guard[i];
    Ida *a = &P.ida;
    int l = ida_light(i);
    long range = (long)gkRange[g->kind] * T >> 4;
    range = range * (90 + l * 166 / 255) >> 8;
    if (a->crouch) range = range * (a->moving ? 210 : 180) >> 8;
    if (a->run && a->moving) range = range * 320 >> 8;
    if (g->state == GS_SUSPECT || g->state == GS_INVEST || g->state == GS_SEARCH || g->state == GS_LOOK) range = range * 300 >> 8;
    if (g->state == GS_ALERT) range = range * 384 >> 8;
    return range * (8 + P.alarm) >> 3;
}

static long guard_sees(int i)
{
    Guard *g = &P.guard[i];
    Ida *a = &P.ida;
    long dx = a->x - g->x, dz = a->z - g->z, d, range;
    int ang, half = g->state == GS_ALERT ? DEG(70) : CONE_HALF;
    if (a->state == IS_HIDE || a->state == IS_EXIT) return 0;
    if (ABS(dx) > 9 * T || ABS(dz) > 9 * T) return 0;
    d = dist2d(dx, dz);
    if (d < 1) d = 1;
    /* der Hund riecht sie rundherum */
    if (g->kind == GK_HUND && d < (a->crouch ? 150 : 270) && sight_los(g->x, g->z, a->x, a->z, 0)) return d;
    if (d < 52) return d;                                           /* angerempelt */
    range = guard_range(i);
    if (d > range) return 0;
    ang = r3d_atan2((int)dx, (int)dz);
    if (ABS(r3d_angle_diff(ang, g->yaw + g->head)) > half && d > 90) return 0;
    if (!sight_los(g->x, g->z, a->x, a->z, a->crouch)) return 0;
    return d | ((long)range << 16);
}

/* sieht die Wache i den betaeubten Kollegen j? */
static int guard_sees_body(int i, int j)
{
    Guard *g = &P.guard[i], *o = &P.guard[j];
    long dx = o->x - g->x, dz = o->z - g->z, d;
    if (ABS(dx) > 5 * T || ABS(dz) > 5 * T) return 0;
    d = dist2d(dx, dz);
    if (d > 5 * T) return 0;
    if (ABS(r3d_angle_diff(r3d_atan2((int)dx, (int)dz), g->yaw + g->head)) > CONE_HALF) return 0;
    return sight_los(g->x, g->z, o->x, o->z, 1);
}

static int guards_hunting(void)
{
    int i;
    for (i = 0; i < nGuard; i++) if (P.guard[i].state == GS_ALERT || P.guard[i].state == GS_SEARCH) return 1;
    return 0;
}

/* einen Punkt zum Suchen in der Naehe des zuletzt gesehenen Felds */
static void search_next(int i)
{
    Guard *g = &P.guard[i];
    int tries, x = g->lastX, y = g->lastY;
    for (tries = 0; tries < 20; tries++) {
        int tx = g->lastX + rnd(9) - 4, ty = g->lastY + rnd(9) - 4;
        if (!in_map(tx, ty) || cls(tx, ty) != CL_FLOOR) continue;
        if (ABS(tx - TILE_X(g->x)) + ABS(ty - TILE_Y(g->z)) < 2) continue;
        x = tx; y = ty;
        break;
    }
    guard_goto(i, x, y);
    if (gdist[i][TILE_Y(g->z)][TILE_X(g->x)] == 255) guard_goto(i, g->lastX, g->lastY);
}

static void guard_new(int i)
{
    Guard *g = &P.guard[i];
    const KzGuard *k = &L->guards[i];
    switch (k->kind) {
    case 'd': g->kind = GK_HUND; break;
    case 'b': g->kind = GK_DIENER; break;
    case 'k': g->kind = GK_KROLL; break;
    default:  g->kind = GK_WACHE; break;
    }
    g->x = WX(k->way[0].x);
    g->z = WZ(k->way[0].y);
    g->yaw = (short)(k->way[0].look >= 0 ? k->way[0].look * 512 : 0);
    g->head = 0;
    g->wp = 0;
    g->susp = g->lost = g->anim = 0;
    g->doorBy = g->help = -1;
    g->run = g->moving = g->searchN = g->said = g->sawHide = 0;
    g->gx = g->gy = -1;
    guard_state(i, GS_PATROL, 0);
    path_build(i, k->way[0].x, k->way[0].y);
}

/* Kopf: beim Warten und Umsehen hin und her, sonst geradeaus */
static void guard_head(Guard *g, int sweep)
{
    int want = sweep ? (isin(g->anim) * sweep) >> 12 : 0;
    g->head = (short)(g->head + ((want - g->head) >> 3));
}

static void guard_update(int i)
{
    Guard *g = &P.guard[i];
    const KzGuard *k = &L->guards[i];
    int walk = gkWalk[g->kind] + P.alarm * 3, run = gkRun[g->kind] + P.alarm * 4;
    long seen;
    int ix, iy;

    if (g->state == GS_SLEEP) {
        g->head = 0;
        if ((frame & 255) == (i * 40 & 255)) sfx_at(&sndSnore, g->x, g->z, 0x1800);
        if ((frame & 63) == 0) fx_add(FX_ZZZ, g->x, -60, g->z, 12, 60, 110, 120, 160);
        if (--g->timer <= 0) {
            guard_state(i, GS_WAKE, 120);
            say(gname(i), "WAS... WO BIN ICH?");
        }
        return;
    }
    if (g->state == GS_CATCH) return;

    /* sehen */
    seen = guard_sees(i);
    if (seen) {
        long d = seen & 0xffff, range = seen >> 16;
        int gain;
        if (range <= 0) range = 200;
        gain = 14 + (int)(64 * (range - d > 0 ? range - d : 0) / range);
        if (g->kind == GK_KROLL) gain += 8;
        if (d < 60) gain = 2000;
        g->susp += (short)gain;
        g->lost = 0;
        ida_spot(&ix, &iy);
        if (g->susp >= SUSP_SEE) { g->lastX = (signed char)ix; g->lastY = (signed char)iy; }
        if (g->susp >= SUSP_ALERT) {
            g->susp = SUSP_ALERT;
            guard_alert(i);
        } else if (g->susp >= SUSP_SEE && g->state != GS_SUSPECT && g->state != GS_ALERT) {
            guard_state(i, GS_SUSPECT, 90);
            if (!g->said) {
                sfx_at(g->kind == GK_HUND ? &sndBark : &sndHm, g->x, g->z, 0x2400);
                if (g->kind != GK_HUND) say(gname(i), "HM? IST DA JEMAND?");
                g->said = 1;
            }
        }
    } else {
        if (g->lost < 30000) g->lost++;
        if (g->state != GS_ALERT && g->susp > 0) g->susp -= g->state == GS_SUSPECT ? 3 : 5;
        if (g->susp < 0) g->susp = 0;
    }

    switch (g->state) {
    case GS_PATROL:
        guard_head(g, 0);
        if (guard_move(i, walk)) {
            const KzWay *w = &k->way[(int)g->wp];
            if (w->wait) guard_state(i, GS_WAIT, w->wait * 6);
            else {
                g->wp = (signed char)((g->wp + 1) % k->nway);
                guard_goto(i, k->way[(int)g->wp].x, k->way[(int)g->wp].y);
            }
        }
        break;
    case GS_WAIT: {
        const KzWay *w = &k->way[(int)g->wp];
        g->anim += 40;
        if (w->look >= 0) g->yaw = (short)turn_to(g->yaw, w->look * 512, 60);
        guard_head(g, DEG(38));
        if (--g->timer <= 0) {
            g->wp = (signed char)((g->wp + 1) % k->nway);
            guard_state(i, GS_PATROL, 0);
            guard_goto(i, k->way[(int)g->wp].x, k->way[(int)g->wp].y);
        }
        break;
    }
    case GS_SUSPECT:
        /* stehen bleiben und hinsehen */
        g->yaw = (short)turn_to(g->yaw, r3d_atan2((int)(WX(g->lastX) - g->x), (int)(WZ(g->lastY) - g->z)), 70);
        guard_head(g, 0);
        if (--g->timer <= 0 && !seen) {
            guard_state(i, GS_INVEST, 0);
            guard_goto(i, g->lastX, g->lastY);
        } else if (seen) g->timer = 40;
        break;
    case GS_INVEST:
        guard_head(g, 0);
        if (guard_move(i, g->run ? run : walk + 6)) {
            guard_state(i, GS_LOOK, 150);
            g->searchN = 0;
        }
        break;
    case GS_LOOK:
        g->anim += 36;
        guard_head(g, DEG(70));
        if (g->timer < 110 && g->timer > 20) g->yaw = (short)((g->yaw + 11) & 4095);
        if (--g->timer <= 0) {
            g->said = 0;
            if (g->searchN > 0 && g->searchN < 3) { guard_state(i, GS_SEARCH, 0); search_next(i); }
            else guard_return(i);
        }
        break;
    case GS_ALERT:
        guard_head(g, 0);
        if (seen) {
            ida_spot(&ix, &iy);
            if (ix != g->gx || iy != g->gy) guard_goto(i, ix, iy);
        }
        if (P.ida.state != IS_HIDE && dist2d(P.ida.x - g->x, P.ida.z - g->z) < 64 && seen) {
            caught_start(i);
            return;
        }
        if (P.ida.state == IS_HIDE && g->sawHide && TILE_X(g->x) == P.ida.hideX && TILE_Y(g->z) == P.ida.hideY) {
            say(gname(i), "DA BIST DU JA!");
            caught_start(i);
            return;
        }
        if (guard_move(i, run)) {
            if (g->lost > 90) {
                guard_state(i, GS_SEARCH, 0);
                g->searchN = 1;
                g->said = 0;
                say(gname(i), g->kind == GK_HUND ? "(SCHNUEFFELT)" : "WO IST SIE HIN?");
                search_next(i);
            }
        }
        break;
    case GS_SEARCH:
        guard_head(g, DEG(30));
        g->anim += 20;
        if (guard_move(i, walk + 14)) {
            g->searchN++;
            guard_state(i, GS_LOOK, 100);
        }
        if (g->searchN == 0) g->searchN = 1;
        break;
    case GS_RETURN:
        guard_head(g, 0);
        if (guard_move(i, walk)) {
            g->said = 0;
            g->sawHide = 0;
            guard_state(i, GS_PATROL, 0);
            guard_goto(i, k->way[(int)g->wp].x, k->way[(int)g->wp].y);
        }
        break;
    case GS_WAKE:
        if (--g->timer <= 0) {
            g->lastX = (signed char)TILE_X(g->x); g->lastY = (signed char)TILE_Y(g->z);
            guard_state(i, GS_SEARCH, 0);
            g->searchN = 1;
            alarm_raise();
            search_next(i);
        }
        break;
    case GS_RELIGHT:
        guard_head(g, 0);
        if (guard_move(i, walk + 8)) {
            if (g->timer == 0) g->timer = 50;
            if (--g->timer == 0) {
                if (cell[(int)g->sy][(int)g->sx] == 'F') {
                    P.fuse = 0;
                    sfx_at(&sndSwitch, g->x, g->z, 0x2c00);
                    light_update();
                } else switch_flip(g->sx, g->sy, 1);
                g->said = 0;
                guard_return(i);
            }
        }
        break;
    case GS_HELP: {
        Guard *o = &P.guard[(int)g->help];
        guard_head(g, 0);
        if (o->state != GS_SLEEP) { guard_return(i); break; }
        if (guard_move(i, run) || dist2d(o->x - g->x, o->z - g->z) < 100) {
            g->moving = 0;
            g->yaw = (short)turn_to(g->yaw, r3d_atan2((int)(o->x - g->x), (int)(o->z - g->z)), 80);
            if (++g->timer > 100) {
                guard_state(g->help, GS_WAKE, 60);
                g->lastX = (signed char)TILE_X(o->x); g->lastY = (signed char)TILE_Y(o->z);
                guard_state(i, GS_SEARCH, 0);
                g->searchN = 1;
                alarm_raise();
                say(gname(i), "AUFWACHEN! HIER WAR JEMAND!");
                search_next(i);
            }
        }
        break;
    }
    }
}

static void guards_update(void)
{
    int i, j, hunting = 0;
    for (i = 0; i < nGuard && state == S_PLAY; i++) guard_update(i);
    if (state != S_PLAY) return;
    /* Ida rempelt keine Wache um: hinausschieben */
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        long dx = P.ida.x - g->x, dz = P.ida.z - g->z, d;
        if (P.ida.state == IS_HIDE || ABS(dx) > 70 || ABS(dz) > 70) continue;
        d = dist2d(dx, dz);
        if (d < 56 && d > 0) {
            P.ida.x = g->x + dx * 56 / d;
            P.ida.z = g->z + dz * 56 / d;
            collide(&P.ida.x, &P.ida.z, IDA_R);
        }
    }
    /* betaeubte Kollegen und dunkle Raeume bemerken (nicht in jedem Bild) */
    if ((frame & 15) == 0)
        for (i = 0; i < nGuard; i++) {
            Guard *g = &P.guard[i];
            int reg;
            if (g->state != GS_PATROL && g->state != GS_WAIT && g->state != GS_RETURN && g->state != GS_INVEST) continue;
            for (j = 0; j < nGuard; j++) {
                if (j == i || P.guard[j].state != GS_SLEEP || !guard_sees_body(i, j)) continue;
                g->help = (signed char)j;
                guard_state(i, GS_HELP, 0);
                g->run = 1;
                guard_goto(i, TILE_X(P.guard[j].x), TILE_Y(P.guard[j].z));
                say(gname(i), "WAS IST DENN MIT DEM LOS?");
                sfx_at(&sndHe, g->x, g->z, 0x2800);
                break;
            }
            if (g->state == GS_HELP || g->kind == GK_HUND) continue;
            reg = region[TILE_Y(g->z)][TILE_X(g->x)];
            if (reg && !P.fuse && swX[reg] >= 0 && !region_lit(reg)) {
                int l, was = 0;
                for (l = 0; l < nLamp; l++) if (lamps[l].region == reg && lampInit[l]) was = 1;
                if (was) guards_lights_out(swX[reg], swY[reg], 0);
            }
        }
    /* Alarmstufe sinkt langsam wieder, Musik */
    for (i = 0; i < nGuard; i++) if (P.guard[i].state == GS_ALERT) hunting = 1;
    if (hunting) { huntQuiet = 0; P.alarmT = 0; music_to(2); }
    else {
        if (++huntQuiet == 600) music_to(1);
        if (P.alarm > 0 && ++P.alarmT > 45 * 60) { P.alarm--; P.alarmT = 0; }
    }
}

/* ================================================================== Figuren */

/* Reihenfolge der Gruppen in den OBJ-Dateien (tools/gen-assets/models.js, mgFigure, kzDog) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R,
       B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };
enum { D_HIPS, D_CHEST, D_HEAD, D_LEG_FL, D_LEG_FR, D_LEG_BL, D_LEG_BR, D_TAIL, NB_DOG };

#if ASSET_IDA_BONES != 11 || ASSET_WACHMANN_BONES != 11 || ASSET_KROLL_BONES != 11 || \
    ASSET_DIENER_BONES != 11 || ASSET_WACHHUND_BONES != 8
#error "Die Figuren brauchen die Bones in der Reihenfolge von enum B_... und D_..."
#endif

/* Gelenkpunkte in der Ruhepose (Modell: 1 m = 100, y nach oben negativ, vorne = +z) */
static const SkelBone idaBones[NB] = {
    { -1,        {   0,  -84, 0, 0 } },     /* Huefte                   */
    { B_HIPS,    {   0,  -93, 0, 0 } },     /* Rumpf: Taille            */
    { B_TORSO,   {   0, -137, 0, 0 } },     /* Kopf: Hals               */
    { B_TORSO,   { -18, -129, 0, 0 } },     /* Oberarm links: Schulter  */
    { B_UARM_L,  { -18, -104, 0, 0 } },     /* Unterarm links: Ellbogen */
    { B_TORSO,   {  18, -129, 0, 0 } },
    { B_UARM_R,  {  18, -104, 0, 0 } },
    { B_HIPS,    {  -9,  -84, 0, 0 } },     /* Oberschenkel: Huefte     */
    { B_THIGH_L, {  -9,  -45, 0, 0 } },     /* Schienbein: Knie         */
    { B_HIPS,    {   9,  -84, 0, 0 } },
    { B_THIGH_R, {   9,  -45, 0, 0 } },
};
static const SkelBone wachBones[NB] = {
    { -1, { 0, -86, 0, 0 } }, { B_HIPS, { 0, -96, 0, 0 } }, { B_TORSO, { 0, -142, 0, 0 } },
    { B_TORSO, { -21, -134, 0, 0 } }, { B_UARM_L, { -21, -108, 0, 0 } }, { B_TORSO, { 21, -134, 0, 0 } }, { B_UARM_R, { 21, -108, 0, 0 } },
    { B_HIPS, { -10, -86, 0, 0 } }, { B_THIGH_L, { -10, -46, 0, 0 } }, { B_HIPS, { 10, -86, 0, 0 } }, { B_THIGH_R, { 10, -46, 0, 0 } },
};
static const SkelBone krollBones[NB] = {
    { -1, { 0, -90, 0, 0 } }, { B_HIPS, { 0, -101, 0, 0 } }, { B_TORSO, { 0, -149, 0, 0 } },
    { B_TORSO, { -22, -141, 0, 0 } }, { B_UARM_L, { -22, -113, 0, 0 } }, { B_TORSO, { 22, -141, 0, 0 } }, { B_UARM_R, { 22, -113, 0, 0 } },
    { B_HIPS, { -10, -90, 0, 0 } }, { B_THIGH_L, { -10, -48, 0, 0 } }, { B_HIPS, { 10, -90, 0, 0 } }, { B_THIGH_R, { 10, -48, 0, 0 } },
};
static const SkelBone dienerBones[NB] = {
    { -1, { 0, -88, 0, 0 } }, { B_HIPS, { 0, -98, 0, 0 } }, { B_TORSO, { 0, -144, 0, 0 } },
    { B_TORSO, { -21, -136, 0, 0 } }, { B_UARM_L, { -21, -110, 0, 0 } }, { B_TORSO, { 21, -136, 0, 0 } }, { B_UARM_R, { 21, -110, 0, 0 } },
    { B_HIPS, { -10, -88, 0, 0 } }, { B_THIGH_L, { -10, -47, 0, 0 } }, { B_HIPS, { 10, -88, 0, 0 } }, { B_THIGH_R, { 10, -47, 0, 0 } },
};
static const SkelBone hundBones[NB_DOG] = {
    { -1,      {   0, -56, -16, 0 } },      /* Becken                   */
    { D_HIPS,  {   0, -58,   2, 0 } },      /* Brust                    */
    { D_CHEST, {   0, -68,  32, 0 } },      /* Kopf                     */
    { D_CHEST, { -10, -52,  22, 0 } },      /* Vorderbeine              */
    { D_CHEST, {  10, -52,  22, 0 } },
    { D_HIPS,  { -10, -52, -30, 0 } },      /* Hinterbeine              */
    { D_HIPS,  {  10, -52, -30, 0 } },
    { D_HIPS,  {   0, -62, -42, 0 } },      /* Rute                     */
};

/*
 * Posen in Grad, je Bone {x, y, z}, relativ zum Eltern-Bone (Drehfolge wie r3d_rot_matrix):
 *   x: Arme und Beine heben sich bei x > 0 nach vorn/oben, das Schienbein knickt bei x < 0 nach
 *      hinten; Huefte, Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: dreht nach rechts (zu +x).   z: Arme zur Seite - links mit z > 0, rechts mit z < 0.
 */
enum { P_IDLE, P_SNEAK, P_RUN, P_AIM, P_THROW, P_TAKE, P_USE, P_KNEEL, P_HANDSUP, P_CARRY,
       P_SLEEP, P_WAKE, P_ALERT, P_WHISTLE, P_REACH, NPOSE };
static const short poses[NPOSE][NB][3] = {
    /*             Huefte       Rumpf         Kopf          Oberarm l     Unterarm l   Oberarm r      Unterarm r     Oberschenkel l Schienbein l Oberschenkel r Schienbein r */
    /* IDLE */    {{0, 0, 0},   {-4, 0, 0},   {4, 0, 0},    {8, 0, 7},    {16, 0, 0},  {8, 0, -7},    {16, 0, 0},    {4, 0, 2},    {-6, 0, 0},  {-2, 0, -2},   {-4, 0, 0}},
    /* SNEAK */   {{0, 0, 0},   {-34, 0, 0},  {28, 0, 0},   {34, 0, 12},  {54, 0, 0},  {34, 0, -12},  {54, 0, 0},    {66, 0, 4},   {-96, 0, 0}, {54, 0, -4},   {-92, 0, 0}},
    /* RUN */     {{0, 0, 0},   {-20, 0, 0},  {14, 0, 0},   {10, 0, 8},   {70, 0, 0},  {10, 0, -8},   {70, 0, 0},    {0, 0, 2},    {0, 0, 0},   {0, 0, -2},    {0, 0, 0}},
    /* AIM */     {{0, -14, 0}, {-4, -24, 0}, {0, 30, 0},   {60, 0, 12},  {20, 0, 0},  {150, 0, -16}, {50, 0, 0},    {14, 0, 4},   {-12, 0, 0}, {-12, 0, -4},  {-8, 0, 0}},
    /* THROW */   {{0, 14, 0},  {-16, 24, 0}, {6, -26, 0},  {10, 0, 16},  {10, 0, 0},  {76, 0, -8},   {0, 0, 0},     {20, 0, 4},   {-20, 0, 0}, {-16, 0, -4},  {-10, 0, 0}},
    /* TAKE */    {{0, 0, 0},   {-22, 0, 0},  {10, 0, 0},   {84, 0, 4},   {34, 0, 0},  {88, 0, -4},   {30, 0, 0},    {34, 0, 4},   {-30, 0, 0}, {-12, 0, -4},  {-10, 0, 0}},
    /* USE */     {{0, 0, 0},   {-6, 6, 0},   {6, 0, 0},    {8, 0, 7},    {16, 0, 0},  {74, 0, -6},   {24, 0, 0},    {4, 0, 2},    {-6, 0, 0},  {-2, 0, -2},   {-4, 0, 0}},
    /* KNEEL */   {{0, 0, 0},   {-22, 0, 0},  {12, 0, 0},   {62, 0, 10},  {40, 0, 0},  {66, 0, -10},  {44, 0, 0},    {90, 0, 4},   {-90, 0, 0}, {0, 0, -4},    {-92, 0, 0}},
    /* HANDSUP */ {{0, 0, 0},   {6, 0, 0},    {14, 0, 0},   {168, 0, 22}, {12, 0, 0},  {168, 0, -22}, {12, 0, 0},    {4, 0, 3},    {-4, 0, 0},  {-2, 0, -3},   {-2, 0, 0}},
    /* CARRY */   {{0, 0, 0},   {4, 0, 0},    {-4, 0, 0},   {64, 0, 8},   {56, 0, 0},  {64, 0, -8},   {56, 0, 0},    {4, 0, 2},    {-6, 0, 0},  {-2, 0, -2},   {-4, 0, 0}},
    /* SLEEP */   {{84, 0, 0},  {6, 0, 0},    {-4, 30, 0},  {-70, 0, 30}, {10, 0, 0},  {-76, 0, -34}, {30, 0, 0},    {-4, 0, 10},  {-10, 0, 0}, {8, 0, -8},    {-30, 0, 0}},
    /* WAKE */    {{40, 0, 0},  {-40, 0, 0},  {-10, 20, 0}, {-30, 0, 24}, {20, 0, 0},  {40, 0, -10},  {60, 0, 0},    {50, 0, 8},   {-60, 0, 0}, {80, 0, -8},   {-100, 0, 0}},
    /* ALERT */   {{0, 0, 0},   {-16, 0, 0},  {10, 0, 0},   {40, 0, 14},  {60, 0, 0},  {50, 0, -10},  {50, 0, 0},    {10, 0, 4},   {-14, 0, 0}, {-6, 0, -4},   {-10, 0, 0}},
    /* WHISTLE */ {{0, 0, 0},   {4, 0, 0},    {12, 0, 0},   {8, 0, 7},    {16, 0, 0},  {110, 0, -36}, {120, 0, 0},   {4, 0, 2},    {-6, 0, 0},  {-2, 0, -2},   {-4, 0, 0}},
    /* REACH */   {{0, 0, 0},   {2, 0, 0},    {10, 0, 0},   {8, 0, 7},    {16, 0, 0},  {110, 0, -6},  {10, 0, 0},    {4, 0, 2},    {-6, 0, 0},  {-2, 0, -2},   {-4, 0, 0}},
};
/* so weit sinkt die Huefte in der Pose */
static const short poseDrop[NPOSE] = { 1, 30, 3, 2, 4, 6, 1, 40, 0, 1, 72, 40, 4, 1, 0 };

enum { DP_IDLE, DP_RUN, DP_SNIFF, DP_SLEEP, NDP };
static const short dogPoses[NDP][NB_DOG][3] = {
    /*            Becken        Brust         Kopf          vorn l        vorn r        hinten l      hinten r      Rute */
    /* IDLE */   {{0, 0, 0},   {0, 0, 0},    {-8, 0, 0},   {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {-20, 0, 0}},
    /* RUN */    {{0, 0, 0},   {-6, 0, 0},   {6, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {0, 0, 0},    {10, 0, 0}},
    /* SNIFF */  {{6, 0, 0},   {-16, 0, 0},  {-30, 0, 0},  {24, 0, 0},   {24, 0, 0},   {-6, 0, 0},   {-6, 0, 0},   {20, 0, 0}},
    /* SLEEP */  {{0, 0, 80},  {0, 0, 0},    {-10, 30, 0}, {40, 0, 10},  {40, 0, -10}, {-40, 0, 10}, {-40, 0, -10},{-40, 0, 0}},
};

/* Gehen: vier Schritte (Oberschenkel l, Schienbein l, Oberschenkel r, Schienbein r) */
static const short walkLegs[4][4] = { { 26, -8, -20, -30 }, { -2, -12, 22, -54 }, { -20, -30, 26, -8 }, { 22, -54, -2, -12 } };

static void pose_set(SVECTOR *out, const short (*p)[3], int n)
{
    int i;
    for (i = 0; i < n; i++) {
        out[i].vx = (short)DEG(p[i][0]);
        out[i].vy = (short)DEG(p[i][1]);
        out[i].vz = (short)DEG(p[i][2]);
    }
}

/* Beine und Arme aus dem Gehzyklus (phase 0..4095), amp in 1/16 */
static void pose_walk(SVECTOR *out, int phase, int amp, int arms)
{
    int k = (phase >> 10) & 3, w = (phase & 1023) << 2;
    const short *a = walkLegs[k], *b = walkLegs[(k + 1) & 3];
    out[B_THIGH_L].vx += (short)DEG((a[0] + (((b[0] - a[0]) * w) >> 12)) * amp >> 4);
    out[B_SHIN_L].vx  += (short)DEG((a[1] + (((b[1] - a[1]) * w) >> 12)) * amp >> 4);
    out[B_THIGH_R].vx += (short)DEG((a[2] + (((b[2] - a[2]) * w) >> 12)) * amp >> 4);
    out[B_SHIN_R].vx  += (short)DEG((a[3] + (((b[3] - a[3]) * w) >> 12)) * amp >> 4);
    out[B_HIPS].vy += (short)((isin(phase) * DEG(5)) >> 12);
    if (arms) {
        int s = (isin(phase + 1024) * DEG(arms)) >> 12;
        out[B_UARM_L].vx += (short)s;
        out[B_UARM_R].vx -= (short)s;
    }
}

static void pose_ease(SVECTOR *rot, const SVECTOR *tgt, int n, int rate)
{
    int i;
    for (i = 0; i < n; i++) {
        rot[i].vx += (short)(((tgt[i].vx - rot[i].vx) * rate) >> 12);
        rot[i].vy += (short)(((tgt[i].vy - rot[i].vy) * rate) >> 12);
        rot[i].vz += (short)(((tgt[i].vz - rot[i].vz) * rate) >> 12);
    }
}

static Mesh meshIda, meshGuard[NGK], meshProp[NPR], meshItem[NIT], meshDoor, meshSafeDoor, meshPainting, meshPebble;
static Skeleton skIda, skG[KZ_MAXGUARDS];
static int idaDrop, gDrop[KZ_MAXGUARDS];

static void ida_animate(void)
{
    Ida *a = &P.ida;
    SVECTOR tgt[NB];
    int p = P_IDLE, rate = 700;
    switch (a->state) {
    case IS_AIM: p = P_AIM; break;
    case IS_USE: p = P_USE; break;
    case IS_TAKE: p = P_TAKE; break;
    case IS_PICK: case IS_SAFE: p = P_KNEEL; break;
    case IS_CAUGHT: p = P_HANDSUP; rate = 500; break;
    case IS_PAINT: p = a->t < 30 ? P_REACH : P_CARRY; break;
    default:
        if (a->paint) p = P_CARRY;
        else if (a->crouch) p = P_SNEAK;
        else if (a->run && a->moving) p = P_RUN;
        break;
    }
    if (pebOn && pebT < 8) p = P_THROW;
    pose_set(tgt, poses[p], NB);
    if (a->moving && a->state == IS_FREE)
        pose_walk(tgt, idaPhase, a->run ? 26 : a->crouch ? 12 : 16, p == P_CARRY ? 0 : a->run ? 30 : 18);
    else if (a->state == IS_EXIT) pose_walk(tgt, idaPhase, 16, 18);
    pose_ease(skIda.rot, tgt, NB, rate);
    idaDrop += (poseDrop[p] - idaDrop) >> 2;
}

static void guard_animate(int i)
{
    Guard *g = &P.guard[i];
    SVECTOR tgt[NB];
    int p = P_IDLE, rate = 650;
    if (g->kind == GK_HUND) {
        int ph = g->anim * 2, s;
        p = g->state == GS_SLEEP ? DP_SLEEP : (g->state == GS_SUSPECT || g->state == GS_LOOK || g->state == GS_SEARCH) && !g->moving ? DP_SNIFF :
            g->moving ? DP_RUN : DP_IDLE;
        pose_set(tgt, dogPoses[p], NB_DOG);
        if (g->moving) {
            s = (isin(ph) * DEG(g->run ? 44 : 28)) >> 12;
            tgt[D_LEG_FL].vx += (short)s; tgt[D_LEG_BR].vx += (short)s;
            tgt[D_LEG_FR].vx -= (short)s; tgt[D_LEG_BL].vx -= (short)s;
            tgt[D_CHEST].vx += (short)((isin(ph * 2) * DEG(4)) >> 12);
        }
        tgt[D_TAIL].vy += (short)((isin(frame * 90 + i * 300) * DEG(g->state == GS_ALERT ? 10 : 30)) >> 12);
        tgt[D_HEAD].vy += g->head;
        pose_ease(skG[i].rot, tgt, NB_DOG, rate);
        gDrop[i] = g->state == GS_SLEEP ? 26 : 0;
        return;
    }
    switch (g->state) {
    case GS_SLEEP: p = P_SLEEP; rate = 900; break;
    case GS_WAKE: p = g->timer > 60 ? P_WAKE : P_IDLE; rate = 300; break;
    case GS_ALERT: p = g->moving ? P_RUN : P_ALERT; break;
    case GS_HELP: p = g->moving ? P_RUN : P_KNEEL; break;
    case GS_RELIGHT: p = g->moving ? P_IDLE : P_REACH; break;
    case GS_SUSPECT: p = P_ALERT; break;
    case GS_CATCH: p = P_TAKE; break;
    }
    if (g->state == GS_ALERT && g->lost < 20 && !g->moving && (frame & 64)) p = P_WHISTLE;
    pose_set(tgt, poses[p], NB);
    if (g->moving) pose_walk(tgt, g->anim, g->run ? 24 : 15, g->run ? 26 : 14);
    tgt[B_HEAD].vy += g->head;
    if (g->kind == GK_KROLL && p != P_SLEEP) {          /* die Taschenlampe nach vorn */
        tgt[B_UARM_R].vx = (short)DEG(60); tgt[B_LARM_R].vx = (short)DEG(20);
        tgt[B_UARM_R].vy = (short)(g->head >> 1);
    }
    pose_ease(skG[i].rot, tgt, NB, rate);
    gDrop[i] += (poseDrop[p] - gDrop[i]) >> 2;
}

/* ================================================================== Zeichnen: Hilfen */

#define OT_FLOOR      (GFX_OT_LEN - 2)
#define OT_CONE       (GFX_OT_LEN - 3)
#define OT_WORLD_LAST (GFX_OT_LEN - 5)

static const SVECTOR rot0 = { 0, 0, 0, 0 };

static int near_cam(long x, long z, int r)
{
    long dx = x - camLook.vx, dz = z - camLook.vz;
    return ABS(dx) < 1250 + r && ABS(dz) < 1250 + r;
}

/* Moebel und Figuren im Dunkeln abdunkeln: nach dem Licht ihres Feldes */
static void shade_tile(int x, int y)
{
    int l = in_map(x, y) ? tileL[y][x] : 0, a;
    a = l >= 150 ? 0 : (150 - l) * 2600 / 150;
    r3d_set_shade(a, 6, 8, 20);
}

/* Ida: im Dunkeln dunkler, aber nie ganz weg (man muss sie noch sehen) */
static void shade_lum(int l)
{
    r3d_set_shade(l >= 170 ? 0 : (170 - l) * 1700 / 170, 6, 8, 20);
}

/* Billboard aus fx.png: Ausschnitt (u, v) mit Kante sz, halbe Groesse in Welteinheiten;
   mode 1 = additiv (Licht), 2 = subtraktiv (Schatten) */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 32 || z > 4000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 160) w = 160;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u; v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (u_short)((texFx.tpage & ~0x60) | (mode << 5));
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

/* flach auf dem Boden: Lichtfleck, Ring; slot < 0: nach Tiefe einsortieren */
static void fx_ground(long cx, long cz, int size, int u, int v, int r, int g, int b, int mode, int slot)
{
    VECTOR q;
    int sx[4], sy[4], z[4], i, zmax = 0;
    POLY_FT4 *p;
    for (i = 0; i < 4; i++) {
        q.vx = cx + ((i & 1) ? size : -size);
        q.vy = -3;
        q.vz = cz + ((i & 2) ? -size : size);
        z[i] = r3d_project(&q, &sx[i], &sy[i]);
        if (z[i] < 16 || sx[i] < -900 || sx[i] > 1200 || sy[i] < -900 || sy[i] > 1100) return;
        if (z[i] > zmax) zmax = z[i];
    }
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u; v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2], sx[3], sy[3]);
    setUV4(p, u, v, u + 31, v, u, v + 31, u + 31, v + 31);
    p->tpage = (u_short)((texFx.tpage & ~0x60) | (mode << 5));
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + (slot >= 0 ? slot : r3d_ot_index(zmax + 20)), p);
}

/* additive Mischung fuer die einfarbigen Kegel: einmal je Bild ans Ende ihres OT-Eintrags */
static void cone_blend_mode(void)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + OT_CONE, tp);
}

static int cone_tri(const int *sx, const int *sy, int a, int b, int c, const u_char *c0, const u_char *c1, const u_char *c2)
{
    POLY_G3 *p = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
    if (!p) return 0;
    setPolyG3(p);
    setSemiTrans(p, 1);
    setXY3(p, sx[a], sy[a], sx[b], sy[b], sx[c], sy[c]);
    setRGB0(p, c0[0], c0[1], c0[2]);
    setRGB1(p, c1[0], c1[1], c1[2]);
    setRGB2(p, c2[0], c2[1], c2[2]);
    addPrim(gfx_ot() + OT_CONE, p);
    return 1;
}

/* Sichtkegel auf dem Boden: Strahlen enden an der ersten Wand */
#define CONE_RAYS 9
static void draw_cone(int i)
{
    Guard *g = &P.guard[i];
    VECTOR v;
    int sx[CONE_RAYS + 1], sy[CONE_RAYS + 1], ok[CONE_RAYS + 1], k, half, yaw, range, r, cg, b, boost;
    u_char c0[3], cz[3];
    if (g->state == GS_SLEEP || g->state == GS_WAKE) return;
    if (!near_cam(g->x, g->z, 900)) return;
    half = g->state == GS_ALERT ? DEG(70) : CONE_HALF;
    yaw = g->yaw + g->head;
    range = (int)guard_range(i);
    if (range < 96) range = 96;
    switch (g->state) {
    case GS_ALERT: r = 70; cg = 10; b = 6; break;
    case GS_SUSPECT: case GS_INVEST: case GS_LOOK: case GS_SEARCH: r = 52; cg = 34; b = 4; break;
    default:
        if (g->kind == GK_KROLL) { r = 52; cg = 50; b = 32; }
        else { r = 30; cg = 28; b = 12; }
        break;
    }
    boost = 256 + (g->susp >> 2);
    c0[0] = (u_char)CLAMP(r * boost >> 8, 0, 255); c0[1] = (u_char)CLAMP(cg * boost >> 8, 0, 255); c0[2] = (u_char)CLAMP(b * boost >> 8, 0, 255);
    cz[0] = cz[1] = cz[2] = 0;
    v.vx = g->x; v.vy = -2; v.vz = g->z;
    ok[0] = r3d_project(&v, &sx[0], &sy[0]) > 16;
    if (!ok[0]) return;
    for (k = 0; k < CONE_RAYS; k++) {
        int a = yaw - half + (2 * half * k) / (CONE_RAYS - 1), len, s = isin(a), c = icos(a);
        for (len = 48; len < range; len += 32) {
            long px = g->x + ((s * len) >> 12), pz = g->z + ((c * len) >> 12);
            if (sight_block(TILE_X(px), TILE_Y(pz), 0)) break;
        }
        if (len > range) len = range;
        v.vx = g->x + ((s * len) >> 12);
        v.vz = g->z + ((c * len) >> 12);
        ok[k + 1] = r3d_project(&v, &sx[k + 1], &sy[k + 1]) > 16 &&
                    sx[k + 1] > -800 && sx[k + 1] < 1100 && sy[k + 1] > -800 && sy[k + 1] < 1000;
    }
    for (k = 0; k < CONE_RAYS - 1; k++) {
        if (!ok[k + 1] || !ok[k + 2]) continue;
        cone_tri(sx, sy, 0, k + 1, k + 2, c0, cz, cz);
    }
}

/* ================================================================== Zeichnen: Welt */

static void draw_chunks(void)
{
    int cx, cz;
    VECTOR pos;
    r3d_set_shade(0, 0, 0, 0);
    pos.vy = 0;
    r3d_set_ot_range(OT_FLOOR, OT_FLOOR);
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            pos.vx = (long)(cx * CHUNK + CHUNK / 2) * T;
            pos.vz = (long)(cz * CHUNK + CHUNK / 2) * T;
            if (!near_cam(pos.vx, pos.vz, 300)) continue;
            r3d_draw_mesh(&chunks[cz][cx].floor, &pos, &rot0);
        }
    r3d_set_ot_range(R3D_OT_FIRST, OT_WORLD_LAST);
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            pos.vx = (long)(cx * CHUNK + CHUNK / 2) * T;
            pos.vz = (long)(cz * CHUNK + CHUNK / 2) * T;
            if (!near_cam(pos.vx, pos.vz, 300)) continue;
            r3d_draw_mesh(&chunks[cz][cx].walls, &pos, &rot0);
        }
}

/* lokaler Punkt (lx, lz) eines Moebels mit Drehung yaw -> Welt */
static void local_pt(long px, long pz, int yaw, int lx, int lz, VECTOR *out)
{
    long c = icos(yaw), s = isin(yaw);
    out->vx = px + ((lx * c + lz * s) >> 12);
    out->vz = pz + ((lz * c - lx * s) >> 12);
}

static void draw_props(void)
{
    int i;
    VECTOR pos;
    SVECTOR rot;
    rot.vx = rot.vz = 0;
    for (i = 0; i < nProp; i++) {
        const Prop *p = &props[i];
        if (!near_cam(p->wx, p->wz, 200)) continue;
        pos.vx = p->wx; pos.vy = 0; pos.vz = p->wz;
        rot.vy = p->yaw;
        shade_tile(p->x, p->y);
        r3d_draw_mesh(&meshProp[p->kind], &pos, &rot);
        if (p->kind == PR_TRESOR) {                    /* Tuer am Scharnier vorn links */
            VECTOR h;
            SVECTOR r2;
            local_pt(p->wx, p->wz, p->yaw, -35, 36, &h);
            h.vy = 0;
            r2.vx = r2.vz = 0;
            r2.vy = (short)(p->yaw - (P.safeOpen ? 1300 : 0));
            r3d_draw_mesh(&meshSafeDoor, &h, &r2);
        } else if (p->kind == PR_STAFFELEI && !P.paintTaken) {
            r3d_draw_mesh(&meshPainting, &pos, &rot);
        }
    }
    /* Tueren */
    for (i = 0; i < nDoor; i++) {
        const Door *d = &P.door[i];
        int open = (d->t * 1600) / DOOR_T;
        if (!near_cam(WX(d->x), WZ(d->y), 200)) continue;
        shade_tile(d->x, d->y);
        if (d->axis == 0) { pos.vx = WX(d->x) - HALF + 4; pos.vz = WZ(d->y); rot.vy = (short)(d->swing * open); }
        else { pos.vx = WX(d->x); pos.vz = WZ(d->y) + HALF - 4; rot.vy = (short)(1024 + d->swing * open); }
        pos.vy = 0;
        r3d_draw_mesh(&meshDoor, &pos, &rot);
    }
    /* Funde: drehen sich langsam, ein Funkeln macht sie im Dunkeln sichtbar */
    for (i = 0; i < nItem; i++) {
        const Item *it = &items[i];
        VECTOR g;
        if (P.taken[i] || !near_cam(WX(it->x), WZ(it->y), 100)) continue;
        pos.vx = WX(it->x); pos.vy = 0; pos.vz = WZ(it->y);
        rot.vy = (short)((frame * 12 + i * 700) & 4095);
        shade_tile(it->x, it->y);
        r3d_draw_mesh(&meshItem[(int)it->kind], &pos, &rot);
        g = pos;
        g.vy = -30;
        if (((frame + i * 37) & 63) < 24) {
            int k = (frame + i * 37) & 63, a = k < 12 ? k : 24 - k;
            fx_quad(&g, 10 + a, 96, 0, 16, 40 + a * 8, 36 + a * 7, 20 + a * 4, 1, -30);
        }
    }
    r3d_set_shade(0, 0, 0, 0);
}

/* Lichtschein der Lampen, Mondlicht, Laternen der Wachen, die Taschenlampe */
static void draw_lights(void)
{
    int i;
    VECTOR p;
    for (i = 0; i < nLamp; i++) {
        const Lamp *l = &lamps[i];
        long x = WX(l->x), z = WZ(l->y);
        if (!near_cam(x, z, 300) || !lamp_lit(i)) continue;
        p.vx = x; p.vz = z;
        if (l->kind == LK_MOON) {
            fx_ground(x, z, 110 + (isin(frame * 6 + i * 900) >> 9), 32, 0, 8, 11, 18, 1, OT_CONE);
            continue;
        }
        p.vy = l->kind == LK_LAMP ? -150 : -292;
        fx_quad(&p, l->kind == LK_LAMP ? 46 : 54, 0, 0, 32, 96, 74, 40, 1, -40);
    }
    for (i = 0; i < nGuard; i++) {
        const Guard *g = &P.guard[i];
        VECTOR h;
        if (g->state == GS_SLEEP || !near_cam(g->x, g->z, 300)) continue;
        if (g->kind == GK_WACHE) {
            local_pt(g->x, g->z, g->yaw, -20, 3, &h);
            h.vy = -74 + gDrop[i];
            fx_quad(&h, 18 + rnd(3), 0, 0, 32, 110, 90, 50, 1, -20);
            fx_ground(g->x, g->z, 200, 32, 0, 30, 24, 12, 1, OT_CONE);
        } else if (g->kind == GK_KROLL) {
            long s = isin(g->yaw + g->head), c = icos(g->yaw + g->head);
            fx_ground(g->x + ((s * 300) >> 12), g->z + ((c * 300) >> 12), 150, 32, 0, 50, 48, 34, 1, OT_CONE);
        }
    }
}

static void draw_rings(void)
{
    int i;
    for (i = 0; i < MAXRING; i++) {
        Ring *r = &rings[i];
        int k, sz;
        if (!r->t) continue;
        k = 24 - r->t;
        sz = r->r * (8 + r->t) / 32;
        if (k > 0) fx_ground(r->x, r->z, sz, 64, 0, r->loud ? 9 * k / 2 : 3 * k, r->loud ? 3 * k / 2 : 3 * k, r->loud ? k : 4 * k, 1, OT_CONE);
        if (++r->t >= 24) r->t = 0;
    }
}

static void draw_figure(const Mesh *m, Skeleton *s, long x, long z, int drop, int yaw)
{
    VECTOR pos;
    SVECTOR rot;
    MATRIX w;
    pos.vx = x; pos.vy = drop; pos.vz = z;
    rot.vx = rot.vz = 0;
    rot.vy = (short)yaw;
    skel_update(s);
    r3d_object_matrix(&w, &pos, &rot);
    r3d_draw_mesh_bones(m, s->mat, &w);
}

static void draw_guards(void)
{
    int i;
    VECTOR c;
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        if (!near_cam(g->x, g->z, 200)) continue;
        c.vx = g->x; c.vy = -90; c.vz = g->z;
        if (!r3d_sphere_visible(&c, 120)) continue;
        guard_animate(i);
        shade_tile(TILE_X(g->x), TILE_Y(g->z));
        draw_figure(&meshGuard[g->kind], &skG[i], g->x, g->z, gDrop[i], g->yaw);
        c.vy = 0;
        r3d_shadow(&c, g->kind == GK_HUND ? 30 : 34, 60);
    }
    r3d_set_shade(0, 0, 0, 0);
}

static void draw_ida(void)
{
    Ida *a = &P.ida;
    VECTOR c;
    if (a->state == IS_HIDE) return;
    ida_animate();
    shade_lum(lum_at(a->x, a->z));
    draw_figure(&meshIda, &skIda, a->x, a->z, idaDrop, a->yaw);
    if (a->paint) {                                     /* den Nachtfalter in den Armen */
        VECTOR h;
        SVECTOR r;
        local_pt(a->x, a->z, a->yaw, 0, 46, &h);
        h.vy = idaDrop + 70;
        r.vx = r.vz = 0;
        r.vy = a->yaw;
        r3d_draw_mesh(&meshPainting, &h, &r);
    }
    r3d_set_shade(0, 0, 0, 0);
    c.vx = a->x; c.vy = 0; c.vz = a->z;
    r3d_shadow(&c, 30, 60);
    {   /* dezenter Schein unter Ida, damit man sie im Dunkeln findet: kalt im Schatten, warm im Licht */
        int l = lum_at(a->x, a->z);
        fx_ground(a->x, a->z, 46, 32, 0, 10 + l / 12, 10 + l / 14, 18, 1, OT_CONE);
    }
    /* fliegendes Steinchen */
    if (pebOn) {
        VECTOR p;
        int s = (pebT << 12) / PEB_T;
        p.vx = pebX0 + (((pebX - pebX0) * s) >> 12);
        p.vz = pebZ0 + (((pebZ - pebZ0) * s) >> 12);
        p.vy = -((90 * (4096 - s)) >> 12) - ((((long)s * (4096 - s)) >> 12) * 420 >> 12);
        r3d_draw_mesh(&meshPebble, &p, &rot0);
    }
    /* Ziel beim Werfen: Ring auf dem Boden und Punkte auf der Flugbahn */
    if (a->state == IS_AIM) {
        long tx, tz;
        int k;
        throw_target(&tx, &tz);
        fx_ground(tx, tz, 40 + (isin(frame * 80) >> 10), 64, 0, 70, 70, 40, 1, OT_CONE);
        for (k = 1; k < 6; k++) {
            VECTOR p;
            int s = k * 4096 / 6;
            p.vx = a->x + (((tx - a->x) * s) >> 12);
            p.vz = a->z + (((tz - a->z) * s) >> 12);
            p.vy = -((90 * (4096 - s)) >> 12) - ((((long)s * (4096 - s)) >> 12) * 420 >> 12);
            fx_quad(&p, 6, 96, 0, 16, 60, 60, 40, 1, -10);
        }
    }
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, r, g, b;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;
        r = (f->r * k) >> 12; g = (f->g * k) >> 12; b = (f->b * k) >> 12;
        switch (f->kind) {
        case FX_GLOW: fx_quad(&f->pos, f->size, 0, 0, 32, r, g, b, 1, -30); break;
        case FX_DUST: fx_quad(&f->pos, f->size + f->t, 32, 32, 32, r, g, b, 1, -10); break;
        case FX_SPARK: fx_quad(&f->pos, f->size, 96, 0, 16, r, g, b, 1, -20); break;
        case FX_ZZZ: {
            VECTOR p = f->pos;
            p.vy -= f->t;
            p.vx += isin(f->t * 60) >> 9;
            fx_quad(&p, f->size, 64, 32, 32, r, g, b, 1, -40);
            break;
        }
        }
    }
}

static void draw_world(void)
{
    int i;
    camera_apply();
    draw_chunks();
    for (i = 0; i < nGuard; i++) draw_cone(i);
    draw_rings();
    draw_lights();
    cone_blend_mode();
    draw_props();
    draw_guards();
    if (state != S_TITLE && state != S_STORY) draw_ida();
    fx_draw();
}

/* ================================================================== Anzeige */

static int sMsg, sPrompt, sMenu;

enum { IC_KIESEL, IC_AETHER, IC_KEY, IC_NOTE, IC_LOOT, IC_EYE, IC_EYE_HALF, IC_EYE_SHUT, IC_QUEST,
       IC_ALERT, IC_ZZZ, IC_PICK, IC_MOON, IC_BELL, IC_PAW, IC_BOOTS };
enum { BT_SQUARE, BT_TRIANGLE, BT_CIRCLE, BT_CROSS };

static void icon(int x, int y, int i, int z)
{
    gfx_sprite_part(&texHud, x, y, i * 16, 0, 16, 16, z);
}

static void button(int x, int y, int b, int z)
{
    gfx_sprite_part(&texHud, x, y, b * 12, 16, 12, 12, z);
}

static void print_at(int stream, int col, const char *s)
{
    int i;
    for (i = 0; i < col; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s", s);
}

static void print_centered(int stream, const char *s, int width)
{
    int n = 0;
    while (s[n] && s[n] != '\n') n++;
    print_at(stream, (width - n) / 2 > 0 ? (width - n) / 2 : 0, s);
    FntPrint(stream, "\n");
}

static void blend_rect(int x, int y, int w, int h, int r, int g, int b, int abr, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, CLAMP(r, 0, 255), CLAMP(g, 0, 255), CLAMP(b, 0, 255));
    addPrim(gfx_ot() + z, t);
    setDrawTPage(tp, 0, 1, getTPage(0, abr, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

static const char *use_text(int k)
{
    switch (k) {
    case U_DOOR: return P.door[(int)doorAt[useY][useX]].open ? "TUER SCHLIESSEN" : "TUER OEFFNEN";
    case U_PICK: return "SCHLOSS KNACKEN";
    case U_SWITCH: return region_lit(region[useY][useX]) ? "LICHT AUS" : "LICHT AN";
    case U_FUSE: return P.fuse ? "SICHERUNG EINDREHEN" : "SICHERUNG HERAUSDREHEN";
    case U_HIDE: return cell[useY][useX] == 'S' ? "IM SCHRANK VERSTECKEN" : "INS GEBUESCH";
    case U_SAFE: return "TRESOR OEFFNEN";
    case U_PAINT: return "DEN NACHTFALTER NEHMEN";
    case U_CLOCK: return "STANDUHR: SICHERN";
    case U_EXIT: return lvl == 0 ? "IN DIE VILLA" : lvl == 1 ? "HINAUF ZUR GALERIE" : "AUFS DACH";
    }
    return "";
}

/* Zeichen ueber den Koepfen der Wachen: ?, ! und Z */
static void draw_marks(void)
{
    int i;
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        VECTOR h;
        int sx, sy, ic = -1;
        if (g->state == GS_SLEEP) continue;
        if (g->state == GS_ALERT || g->state == GS_HELP) ic = IC_ALERT;
        else if (g->susp > 40 || g->state == GS_SUSPECT || g->state == GS_INVEST || g->state == GS_SEARCH || g->state == GS_LOOK) ic = IC_QUEST;
        if (ic < 0) continue;
        h.vx = g->x; h.vy = g->kind == GK_HUND ? -110 : -205; h.vz = g->z;
        if (r3d_project(&h, &sx, &sy) < 16 || sx < 8 || sx > 312 || sy < 20 || sy > 230) continue;
        icon(sx - 8, sy - 16, ic, 2);
        if (ic == IC_QUEST && g->state != GS_INVEST && g->state != GS_SEARCH) hud_bar(sx - 8, sy + 1, 16, 3, g->susp, SUSP_ALERT, 230, 190, 60, 2);
    }
}

static void draw_hud(void)
{
    Ida *a = &P.ida;
    int l = lum_at(a->x, a->z), eye, k;
    static char line[16];
    /* wie gut man Ida sieht */
    eye = a->state == IS_HIDE ? IC_EYE_SHUT : l < 60 ? IC_EYE_SHUT : l < 130 ? IC_EYE_HALF : IC_EYE;
    hud_panel(6, 6, 72, 24, 3);
    icon(10, 10, eye, 2);
    hud_bar(30, 15, 42, 6, a->state == IS_HIDE ? 0 : l, 255, 220, 200, 120, 2);
    if (a->crouch || (a->run && a->moving)) icon(80, 10, a->crouch ? IC_PAW : IC_BOOTS, 2);
    /* Beute */
    hud_panel(244, 6, 72, 24, 3);
    icon(248, 10, IC_LOOT, 2);
    hud_number(266, 11, a->loot, 4, 240, 210, 120, 2);
    /* Alarm */
    if (P.alarm) {
        hud_panel(136, 6, 48, 22, 3);
        icon(140, 9, IC_BELL, 2);
        for (k = 0; k < 3; k++) gfx_rect(160 + k * 7, 13, 5, 8, k < P.alarm ? 220 : 60, k < P.alarm ? 50 : 40, 30, 2);
    }
    /* Vorraete */
    hud_panel(6, 210, 92 + (a->key || a->gkey ? 20 : 0), 24, 3);
    icon(10, 214, IC_KIESEL, 2);
    hud_number(28, 215, a->pebbles, 2, 220, 210, 200, 2);
    icon(54, 214, IC_AETHER, 2);
    hud_number(72, 215, a->ether, 2, 220, 210, 200, 2);
    if (a->key || a->gkey) icon(96, 214, IC_KEY, 2);
    draw_marks();
    if (msgTime) {
        print_centered(sMsg, msgText, 36);
        if (msgText2[0]) print_centered(sMsg, msgText2, 36);
    }
    /* was X jetzt taete */
    if (a->state == IS_FREE) {
        k = use_find();
        if (k) {
            const char *t = use_text(k);
            int n = 0;
            while (t[n]) n++;
            button(160 - (n + 3) * 4, 194, BT_CROSS, 2);
            sprintf(line, "  %s", t);
            print_centered(sPrompt, line, 36);
        } else if (takedown_target() >= 0 && a->ether) {
            button(160 - 9 * 4, 194, BT_SQUARE, 2);
            print_centered(sPrompt, "  BETAEUBEN", 36);
        }
    } else if (a->state == IS_HIDE) print_centered(sPrompt, "VERSTECKT  (X: HERAUS)", 36);
    else if (a->state == IS_AIM) print_centered(sPrompt, "ZIELEN - DREIECK LOSLASSEN: WERFEN", 36);
    /* Dietrich */
    if (a->state == IS_PICK) {
        int n = pick_needle(), x0 = 90, w = 140, i;
        hud_panel(x0 - 10, 136, w + 20, 52, 2);
        gfx_rect(x0 + n * w / 100 - 1, 154, 2, 20, 230, 230, 220, 0);
        gfx_rect(x0 + (pickC - pickW) * w / 100, 160, (2 * pickW + 1) * w / 100, 8, 150, 136, 70, 0);
        gfx_rect(x0, 160, w, 8, 30, 24, 20, 1);
        for (i = 0; i < 3; i++) gfx_rect(x0 + 50 + i * 16, i < pickPins ? 142 : 146, 8, 8, i < pickPins ? 200 : 90, i < pickPins ? 180 : 80, 90, 1);
        print_centered(sPrompt, "X IM HELLEN FELD - KREIS: LASSEN", 36);
    }
    /* Tresor */
    if (a->state == IS_SAFE) {
        int i;
        hud_panel(96, 128, 128, 60, 2);
        hud_number(144, 140, dialVal, 2, 240, 230, 200, 0);
        hud_arrow(128, 148, 8, 3072, 200, 200, 180, 0);
        hud_arrow(192, 148, 8, 1024, 200, 200, 180, 0);
        for (i = 0; i < 3; i++) gfx_rect(130 + i * 22, 170, 16, 6, i < P.safeStep ? 120 : 50, i < P.safeStep ? 200 : 50, i < P.safeStep ? 90 : 50, 1);
        print_centered(sPrompt, "DREHEN - X: ZAHL - KREIS: LASSEN", 36);
    }
}

/* Grundriss (SELECT): die Karte der Ebene, Ida, Ausgang und Funde */
static void map_color(int c, int *r, int *g, int *b)
{
    *r = *g = *b = 0;
    switch (c) {
    case '#': case 'B': *r = 92; *g = 84; *b = 76; break;
    case 'M': *r = 110; *g = 110; *b = 104; break;
    case 'H': case 'h': case 'G': *r = 34; *g = 70; *b = 34; break;
    case 'D': *r = 140; *g = 96; *b = 50; break;
    case 'Q': *r = 160; *g = 60; *b = 40; break;
    case 'E': *r = 90; *g = 200; *b = 120; break;
    case '~': case 'U': *r = 40; *g = 70; *b = 130; break;
    case 'S': case 'T': case 'O': case 'k': case 'o': case 'X': case 'P': case 'c': case 'C': *r = 64; *g = 50; *b = 40; break;
    default: *r = 22; *g = 22; *b = 30; break;
    }
}

static void draw_map(void)
{
    int x, y, ox = 64, oy = 48, s = 6, i;
    hud_panel(ox - 4, oy - 4, MW * s + 8, MH * s + 4, 4);
    for (y = 0; y < MH; y++) {
        int x0 = 0, r0, g0, b0;
        map_color(cell[y][0], &r0, &g0, &b0);
        for (x = 1; x <= MW; x++) {
            int r = -1, g = 0, b = 0;
            if (x < MW) map_color(cell[y][x], &r, &g, &b);
            if (x == MW || r != r0 || g != g0 || b != b0) {
                gfx_rect(ox + x0 * s, oy + y * s, (x - x0) * s, s, r0, g0, b0, 3);
                x0 = x; r0 = r; g0 = g; b0 = b;
            }
        }
    }
    for (i = 0; i < nItem; i++) {
        if (P.taken[i]) continue;
        gfx_rect(ox + items[i].x * s + 1, oy + items[i].y * s + 1, 4, 4,
                 items[i].kind >= IT_RING ? 230 : 200, items[i].kind >= IT_RING ? 190 : 200, items[i].kind >= IT_RING ? 60 : 200, 2);
    }
    if (frame & 16) gfx_rect(ox + ida_tx() * s, oy + ida_ty() * s, s, s, 255, 255, 255, 1);
    FntPrint(sMsg, "  %s - GRUNDRISS\n", L->name);
}

/* ================================================================== Speichern */

typedef struct {
    u_char version, level, pad0, pad1;      /* level: die naechste Ebene (0..2)   */
    long   loot, time;
    short  seen, knock, caught, pad2;
} SaveData;
static SaveData save;
static int haveSave;
static const CardSave saveFile = { "BESLES-99999KATZENSP", "KATZENSPRUNG", (u_long *)ASSET_ICON };
static long totLoot, totTime;
static int  totSeen, totKnock, totCaught;

static void save_write(void)
{
    save.version = 1;
    save.level = (u_char)lvl;
    save.loot = totLoot; save.time = totTime;
    save.seen = (short)totSeen; save.knock = (short)totKnock; save.caught = (short)totCaught;
    if (card_save(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK) haveSave = 1;
}

/* ================================================================== Ebene laden */

static void level_load(int n)
{
    int x, y, i;
    u_char *p = (u_char *)&P;
    for (i = 0; i < (int)sizeof P; i++) p[i] = 0;
    lvl = n;
    L = &kzLevels[n];
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) cell[y][x] = L->rows[y][x];
    floors_fill();
    nItem = nLamp = 0;
    lootTotal = n == 1 ? 900 : 0;                       /* Banknoten im Tresor */
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++) {
            int c = cell[y][x];
            if (c >= '1' && c <= '9' && nItem < MAXITEM) {
                items[nItem].kind = (char)(c - '0');
                items[nItem].x = (signed char)x; items[nItem].y = (signed char)y;
                lootTotal += lootValue[c - '0'];
                nItem++;
            }
            if ((c == 'l' || c == 'p' || c == 'm') && nLamp < MAXLAMP) {
                lamps[nLamp].x = (signed char)x; lamps[nLamp].y = (signed char)y;
                lamps[nLamp].kind = (char)light_kind(c);
                nLamp++;
            }
        }
    doors_build();
    regions_build();
    for (i = 0; i < 64; i++) swX[i] = swY[i] = -1;
    for (y = 0; y < MH; y++)
        for (x = 0; x < MW; x++)
            if (cell[y][x] == 's' && region[y][x] < 64) { swX[region[y][x]] = (short)x; swY[region[y][x]] = (short)y; }
    for (i = 0; i < nLamp; i++) {
        lamps[i].region = region[(int)lamps[i].y][(int)lamps[i].x];
        P.lampOn[i] = lampInit[i] = 1;
    }
    props_build();
    light_build();
    world_build();
    light_update();
    nGuard = L->nguards;
    for (i = 0; i < nGuard; i++) {
        guard_new(i);
        switch (P.guard[i].kind) {
        case GK_HUND:   skel_init(&skG[i], &meshGuard[GK_HUND], hundBones, NB_DOG); break;
        case GK_DIENER: skel_init(&skG[i], &meshGuard[GK_DIENER], dienerBones, NB); break;
        case GK_KROLL:  skel_init(&skG[i], &meshGuard[GK_KROLL], krollBones, NB); break;
        default:        skel_init(&skG[i], &meshGuard[GK_WACHE], wachBones, NB); break;
        }
        gDrop[i] = 0;
    }
    P.ida.x = WX(L->startX);
    P.ida.z = WZ(L->startY);
    P.ida.yaw = (short)(L->startDir * 512);
    P.ida.pebbles = 4;
    P.ida.ether = 1;
    P.ida.state = IS_FREE;
    skel_reset(&skIda);
    idaDrop = 0;
    pebOn = 0;
    nCut = 0;
    camRot = (L->startDir >> 1) & 3;
    camYaw = camRot * 1024;
    leadX = leadZ = panX = panZ = 0;
    camera_update(1);
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    for (i = 0; i < MAXRING; i++) rings[i].t = 0;
    lvTime = 0;
    lvSeen = lvKnock = lvCaught = 0;
    msgTime = 0;
    huntQuiet = 0;
    chk = P;
}

static void checkpoint(void)
{
    chk = P;
}

/* zurueck zur letzten Standuhr (oder zum Anfang der Ebene) */
static void checkpoint_restore(void)
{
    int i;
    cutaway_update(0, 0, 0, 1);
    P = chk;
    for (i = 0; i < nItem; i++)
        cell[(int)items[i].y][(int)items[i].x] = P.taken[i] ? flo[(int)items[i].y][(int)items[i].x] : (char)('0' + items[i].kind);
    light_update();
    for (i = 0; i < nGuard; i++) {
        Guard *g = &P.guard[i];
        if (g->gx >= 0) path_build(i, g->gx, g->gy);
    }
    pebOn = 0;
    leadX = leadZ = panX = panZ = 0;
    camera_update(1);
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    for (i = 0; i < MAXRING; i++) rings[i].t = 0;
    musicNow = -1;
    music_to(1);
}

static void caught_start(int g)
{
    Guard *gd = &P.guard[g];
    if (state != S_PLAY) return;
    state = S_CAUGHT;
    stateT = 0;
    P.ida.state = IS_CAUGHT;
    P.ida.t = 0;
    P.ida.yaw = (short)r3d_atan2((int)(gd->x - P.ida.x), (int)(gd->z - P.ida.z));
    gd->state = GS_CATCH;
    gd->yaw = (short)((P.ida.yaw + 2048) & 4095);
    lvCaught++;
    sound_fx(&sndCaught, 0x3800);
    if (!msgTime || msgText[0] == 0) say(gname(g), "HAB ICH DICH!");
    else msg2(msgText, "ERWISCHT!");
}

static int resultRank;
static const char *const rankName[4] = { "GEIST", "SCHATTEN", "KATZE", "LEHRLING" };

static void level_done(void)
{
    state = S_RESULT;
    stateT = 0;
    resultRank = lvCaught ? 3 : lvSeen ? 2 : lvKnock ? 1 : 0;
    totLoot += P.ida.loot;
    totTime += lvTime;
    totSeen += lvSeen; totKnock += lvKnock; totCaught += lvCaught;
    sound_fx(&sndSelect, 0x3000);
    music_to(0);
}

/* ================================================================== Bildschirme */

static int menuSel, menuPage, storyPage;

static void print_time(int stream, const char *label, long frames)
{
    long secs = frames / 60;
    /* %02d kennt FntPrint nicht: zwei Formate */
    if (secs % 60 < 10) FntPrint(stream, "%s%d:0%d\n", label, (int)(secs / 60), (int)(secs % 60));
    else FntPrint(stream, "%s%d:%d\n", label, (int)(secs / 60), (int)(secs % 60));
}

static void title_camera(void)
{
    int a = frame * 3;
    camYaw = (a >> 2) & 4095;
    camLook.vx = 16 * T + ((isin(a) * 700) >> 12);
    camLook.vy = -40;
    camLook.vz = 16 * T + ((icos(a * 2 / 3) * 600) >> 12);
    camPos.vx = camLook.vx - ((isin(camYaw) * 900) >> 12);
    camPos.vy = -1300;
    camPos.vz = camLook.vz - ((icos(camYaw) * 900) >> 12);
}

static void title_enter(void)
{
    level_load(0);
    state = S_TITLE;
    menuPage = 0;
    menuSel = haveSave ? 1 : 0;
    music_to(0);
}

static void game_start(int n)
{
    level_load(n);
    lvl = n;
    save_write();
    state = S_INTRO;
    stateT = 0;
    musicNow = -1;
    music_to(1);
}

static void draw_title(void)
{
    gfx_sprite(&texLogo, 82, 24, 1);
    if (menuPage == 0) {
        FntPrint(sMenu, "\n\n\n\n\n\n");
        FntPrint(sMenu, "          %c NEUES SPIEL\n\n", menuSel == 0 ? '>' : ' ');
        if (haveSave) FntPrint(sMenu, "          %c FORTSETZEN\n\n", menuSel == 1 ? '>' : ' ');
        else FntPrint(sMenu, "\n\n");
        FntPrint(sMenu, "          %c STEUERUNG\n", menuSel == 2 ? '>' : ' ');
    } else {
        hud_panel(30, 52, 260, 128, 2);
        FntPrint(sMenu, "STEUERKREUZ  GEHEN\n");
        FntPrint(sMenu, "KREIS        DUCKEN AN/AUS\n");
        FntPrint(sMenu, "R2           RENNEN (LAUT)\n");
        FntPrint(sMenu, "X            BENUTZEN\n");
        FntPrint(sMenu, "VIERECK      AETHER (HINTEN)\n");
        FntPrint(sMenu, "DREIECK      HALTEN: ZIELEN,\n");
        FntPrint(sMenu, "             LOS: STEIN WERFEN\n");
        FntPrint(sMenu, "L1/R1        KAMERA DREHEN\n");
        FntPrint(sMenu, "L2           UMSEHEN\n");
        FntPrint(sMenu, "SELECT       GRUNDRISS\n\n");
        FntPrint(sMenu, "IM DUNKELN SIEHT MAN DICH\n");
        FntPrint(sMenu, "SCHLECHTER. KIES KNIRSCHT.\n");
    }
}

static void title_input(void)
{
    if (menuPage) {
        if (pressed(PADRdown) || pressed(PADRright) || pressed(PADstart)) { menuPage = 0; sound_fx(&sndMove, 0x2000); }
        return;
    }
    if (pad_repeat(0, PADLup)) {
        menuSel = menuSel == 2 && !haveSave ? 0 : menuSel > 0 ? menuSel - 1 : 2;
        sound_fx(&sndMove, 0x2000);
    }
    if (pad_repeat(0, PADLdown)) {
        menuSel = menuSel == 0 && !haveSave ? 2 : menuSel < 2 ? menuSel + 1 : 0;
        sound_fx(&sndMove, 0x2000);
    }
    if (pressed(PADRdown) || pressed(PADstart)) {
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 0) { state = S_STORY; storyPage = 0; }
        else if (menuSel == 1) {
            totLoot = save.loot; totTime = save.time;
            totSeen = save.seen; totKnock = save.knock; totCaught = save.caught;
            game_start(save.level < KZ_LEVELS ? save.level : 0);
        } else menuPage = 1;
    }
}

static const char *const story[3] = {
    "HERBST 1928.\n\nIN DER VILLA DES KONSULS\nKASPAR BRACK AM SEE HAENGT\nEIN BILD, DAS IHM NICHT\nGEHOERT: DER NACHTFALTER,\nGEMALT VON MARTHA FINK.",
    "IHRE ENKELIN IDA WAR FRUEHER\nDIE KATZE - SEILTAENZERIN\nIM ZIRKUS FINK.\n\nHEUTE NACHT GIBT DER KONSUL\nEIN FEST IN DER STADT. NUR\nDIE WACHEN SIND IM HAUS.",
    "DURCH DEN PARK, DURCH DIE\nVILLA, HINAUF IN DIE GALERIE\nUND UEBER DIE DAECHER DAVON.\n\nLEISE, IM SCHATTEN.\nES IST NUR EIN\nKATZENSPRUNG.",
};

static void draw_story(void)
{
    hud_panel(30, 52, 260, 124, 2);
    FntPrint(sMenu, "%s\n\n", story[storyPage]);
    FntPrint(sMenu, "                    X = WEITER\n");
}

/* lange Zeile am letzten Leerzeichen vor width umbrechen */
static void print_wrapped(int stream, const char *s, int width)
{
    static char line[40];
    int n = 0, cut = -1, i;
    while (s[n]) n++;
    if (n <= width) { print_centered(stream, s, width); return; }
    for (i = 0; i < width && s[i]; i++) if (s[i] == ' ') cut = i;
    if (cut < 0) cut = width;
    for (i = 0; i < cut && i < 39; i++) line[i] = s[i];
    line[i] = 0;
    print_centered(stream, line, width);
    print_centered(stream, s + cut + (s[cut] == ' '), width);
}

static void draw_intro(void)
{
    int t = stateT;
    if (t > 200) return;
    hud_panel(40, 92, 240, 56, 2);
    FntPrint(sMenu, "\n\n\n\n\n");
    print_centered(sMenu, L->name, 31);
    FntPrint(sMenu, "\n");
    print_wrapped(sMenu, L->sub, 31);
}

static void draw_pause(void)
{
    hud_panel(40, 52, 240, 128, 2);
    FntPrint(sMenu, "\n");
    print_centered(sMenu, "PAUSE", 31);
    FntPrint(sMenu, "\n  %s\n\n", L->name);
    print_time(sMenu, "  ZEIT          ", lvTime);
    FntPrint(sMenu, "  BEUTE         %d / %d M\n", P.ida.loot, lootTotal);
    FntPrint(sMenu, "  ENTDECKT      %d\n", lvSeen);
    FntPrint(sMenu, "  ERWISCHT      %d\n\n", lvCaught);
    FntPrint(sMenu, "  START  = WEITER\n");
    FntPrint(sMenu, "  SELECT = ZUM TITEL\n");
}

static void draw_note(void)
{
    hud_panel(36, 60, 248, 110, 2);
    icon(42, 64, IC_NOTE, 1);
    FntPrint(sMenu, "\n\n%s\n\n", noteIdx >= 0 ? L->notes[noteIdx].text : "");
    FntPrint(sMenu, "                    X = WEITER\n");
}

static void draw_result(void)
{
    hud_panel(40, 46, 240, 140, 2);
    FntPrint(sMenu, "\n");
    print_centered(sMenu, L->name, 31);
    print_centered(sMenu, "GESCHAFFT", 31);
    FntPrint(sMenu, "\n");
    print_time(sMenu, "  ZEIT          ", lvTime);
    FntPrint(sMenu, "  BEUTE         %d / %d M\n", P.ida.loot, lootTotal);
    FntPrint(sMenu, "  ENTDECKT      %d\n", lvSeen);
    FntPrint(sMenu, "  BETAEUBT      %d\n", lvKnock);
    FntPrint(sMenu, "  ERWISCHT      %d\n\n", lvCaught);
    FntPrint(sMenu, "  RANG          %s\n\n", rankName[resultRank]);
    if (stateT > 60) FntPrint(sMenu, "                    X = WEITER\n");
}

/* ---- Abspann: ueber die Daecher davon, vor dem Mond ---- */

/* Ausschnitt einer Textur, auf w x h gestreckt */
static void sprite_part_scaled(const GfxTexture *t, int x, int y, int w, int h, int u, int v, int uw, int vh,
                               int r, int g, int b, int semi, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += t->u; v += t->v;
    setPolyFT4(p);
    setXY4(p, x, y, x + w, y, x, y + h, x + w, y + h);
    setUV4(p, u, v, u + uw - 1, v, u, v + vh - 1, u + uw - 1, v + vh - 1);
    setRGB0(p, r, g, b);
    p->tpage = (u_short)((t->tpage & ~0x60) | (semi << 5));
    p->clut = t->clut;
    if (semi) setSemiTrans(p, 1);
    addPrim(gfx_ot() + z, p);
}

static void roof_rect(long x0, long x1, long y, int r, int g, int b)
{
    VECTOR a, c;
    int sx0, sy0, sx1, sy1;
    a.vx = x0; a.vy = y; a.vz = 0;
    c.vx = x1; c.vy = y; c.vz = 0;
    r3d_project(&a, &sx0, &sy0);
    r3d_project(&c, &sx1, &sy1);
    if (sx1 < sx0) { int s = sx0; sx0 = sx1; sx1 = s; }
    sx0 = CLAMP(sx0, 0, 320); sx1 = CLAMP(sx1, 0, 320);
    if (sy0 < 0) sy0 = 0;
    if (sx1 > sx0 && sy0 < 240) gfx_rect(sx0, sy0, sx1 - sx0, 240 - sy0, r, g, b, GFX_OT_LEN - 3);
}

static void draw_end(void)
{
    int t = stateT, k;
    VECTOR eye, at;
    long x, y;
    SVECTOR tgt[NB];
    /* Himmel (ganz hinten), davor Sterne und Mond, davor die Daecher */
    for (k = 0; k < 8; k++) gfx_rect(0, k * 30, 320, 30, 8 + k * 3, 10 + k * 3, 30 + k * 4, GFX_OT_LEN - 1);
    for (k = 0; k < 28; k++) {
        int sx = hash2(k, 3) % 320, sy = hash2(k, 7) % 120, l = 70 + (hash2(k, 11) & 63);
        if (((t >> 3) + k) % 11 == 0) l += 60;                          /* funkeln */
        gfx_rect(sx, sy, 1, 1, (u_char)l, (u_char)l, (u_char)(l + 20), GFX_OT_LEN - 2);
    }
    sprite_part_scaled(&texFx, 214, 20, 84, 84, 0, 32, 32, 32, 128, 128, 120, 0, GFX_OT_LEN - 2);
    sprite_part_scaled(&texFx, 186, -8, 140, 140, 0, 0, 32, 32, 40, 40, 50, 1, GFX_OT_LEN - 2);
    eye.vx = 0; eye.vy = -150; eye.vz = -700;
    at.vx = 0; at.vy = -100; at.vz = 0;
    r3d_camera_lookat(&eye, &at);
    roof_rect(-900, -70, 0, 14, 12, 20);
    roof_rect(70, 900, 20, 14, 12, 20);
    roof_rect(-520, -460, -120, 14, 12, 20);
    roof_rect(300, 360, -100, 14, 12, 20);
    /* Ida laeuft, springt hinueber, laeuft aus und bleibt vor dem Mond stehen */
    if (t < 64) { x = -440 + t * 6; y = 0; }
    else if (t < 100) {
        int s = ((t - 64) << 12) / 36;
        x = -56 + (((long)s * 200) >> 12);
        y = (20 * s >> 12) - ((((long)s * (4096 - s)) >> 12) * 380 >> 12);
    } else if (t < 112) { x = 144 + (t - 100) * 5; y = 20; }
    else { x = 204; y = 20; }
    {
        pose_set(tgt, poses[t >= 64 && t < 100 ? P_SNEAK : P_CARRY], NB);
        if (t < 64 || (t >= 100 && t < 112)) { idaPhase += 150; pose_walk(tgt, idaPhase, 22, 0); }
        else if (t >= 112) tgt[B_HEAD].vx -= (short)DEG(12);           /* sieht zum Mond hinauf */
        pose_ease(skIda.rot, tgt, NB, 900);
        r3d_set_shade(3000, 4, 4, 12);
        draw_figure(&meshIda, &skIda, x, 0, (int)y + (t >= 64 && t < 100 ? 30 : 0), 1024);
        {
            VECTOR h;
            SVECTOR r;
            h.vx = x + 40; h.vy = y + 70; h.vz = 0;
            r.vx = r.vz = 0; r.vy = 1024;
            r3d_draw_mesh(&meshPainting, &h, &r);
        }
        r3d_set_shade(0, 0, 0, 0);
    }
    if (t > 150) {                                      /* oben links im Himmel, neben dem Mond */
        hud_panel(32, 52, 178, 76, 2);
        FntPrint(sMenu, "NUR EIN KATZENSPRUNG.\n\n");
        print_time(sMenu, "ZEIT         ", totTime);
        FntPrint(sMenu, "BEUTE        %d M\n", (int)totLoot);
        FntPrint(sMenu, "ENTDECKT     %d\n", totSeen);
        FntPrint(sMenu, "ERWISCHT     %d\n\n", totCaught);
        if (t > 220) FntPrint(sMenu, "       X = TITEL\n");
    }
}

/* ================================================================== Hauptschleife */

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_VILLA, &texVilla);
    gfx_load_tim((u_long *)ASSET_HUD, &texHud);
    gfx_load_tim((u_long *)ASSET_FX, &texFx);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    mesh_load(&meshIda, (u_long *)ASSET_IDA);
    mesh_load(&meshGuard[GK_WACHE], (u_long *)ASSET_WACHMANN);
    mesh_load(&meshGuard[GK_HUND], (u_long *)ASSET_WACHHUND);
    mesh_load(&meshGuard[GK_DIENER], (u_long *)ASSET_DIENER);
    mesh_load(&meshGuard[GK_KROLL], (u_long *)ASSET_KROLL);
    mesh_load(&meshProp[PR_SCHRANK], (u_long *)ASSET_SCHRANK);
    mesh_load(&meshProp[PR_BUSCH], (u_long *)ASSET_BUSCH);
    mesh_load(&meshProp[PR_STATUE], (u_long *)ASSET_STATUE);
    mesh_load(&meshProp[PR_UHR], (u_long *)ASSET_STANDUHR);
    mesh_load(&meshProp[PR_BRUNNEN], (u_long *)ASSET_SPRINGBRUNNEN);
    mesh_load(&meshProp[PR_TRESOR], (u_long *)ASSET_TRESOR);
    mesh_load(&meshProp[PR_STAFFELEI], (u_long *)ASSET_STAFFELEI);
    mesh_load(&meshProp[PR_TISCH], (u_long *)ASSET_TISCH);
    mesh_load(&meshProp[PR_SOFA], (u_long *)ASSET_SOFA);
    mesh_load(&meshProp[PR_KISTE], (u_long *)ASSET_KISTE);
    mesh_load(&meshProp[PR_KUEBEL], (u_long *)ASSET_KUEBEL);
    mesh_load(&meshProp[PR_LAMPE], (u_long *)ASSET_STEHLAMPE);
    mesh_load(&meshProp[PR_LATERNE], (u_long *)ASSET_GASLATERNE);
    mesh_load(&meshProp[PR_SCHALTER], (u_long *)ASSET_SCHALTER);
    mesh_load(&meshProp[PR_SICHERUNG], (u_long *)ASSET_SICHERUNG);
    mesh_load(&meshItem[IT_KIESEL], (u_long *)ASSET_KIESEL);
    mesh_load(&meshItem[IT_AETHER], (u_long *)ASSET_AETHER);
    mesh_load(&meshItem[IT_KEY], (u_long *)ASSET_SCHLUESSEL);
    mesh_load(&meshItem[IT_NOTE], (u_long *)ASSET_NOTIZ);
    mesh_load(&meshItem[IT_RING], (u_long *)ASSET_RING);
    mesh_load(&meshItem[IT_UHR], (u_long *)ASSET_TASCHENUHR);
    mesh_load(&meshItem[IT_BOERSE], (u_long *)ASSET_GELDBOERSE);
    mesh_load(&meshItem[IT_BESTECK], (u_long *)ASSET_BESTECK);
    mesh_load(&meshItem[IT_PERLEN], (u_long *)ASSET_PERLEN);
    mesh_load(&meshDoor, (u_long *)ASSET_TUER);
    mesh_load(&meshSafeDoor, (u_long *)ASSET_TRESORTUER);
    mesh_load(&meshPainting, (u_long *)ASSET_GEMAELDE);
    mesh_load(&meshPebble, (u_long *)ASSET_STEIN);
    skel_init(&skIda, &meshIda, idaBones, NB);
    sound_load_vag((u_char *)ASSET_SCHRITT, &sndStep);
    sound_load_vag((u_char *)ASSET_KIES, &sndGravel);
    sound_load_vag((u_char *)ASSET_KNARREN, &sndCreak);
    sound_load_vag((u_char *)ASSET_TUERKLINKE, &sndDoor);
    sound_load_vag((u_char *)ASSET_KLICK, &sndSwitch);
    sound_load_vag((u_char *)ASSET_SCHLOSS, &sndPin);
    sound_load_vag((u_char *)ASSET_DIETRICH, &sndSlip);
    sound_load_vag((u_char *)ASSET_ZAHLENRAD, &sndDial);
    sound_load_vag((u_char *)ASSET_TRESOR_AUF, &sndSafe);
    sound_load_vag((u_char *)ASSET_AUFHEBEN, &sndPickup);
    sound_load_vag((u_char *)ASSET_AETHERTUCH, &sndEther);
    sound_load_vag((u_char *)ASSET_SCHNARCHEN, &sndSnore);
    sound_load_vag((u_char *)ASSET_HM, &sndHm);
    sound_load_vag((u_char *)ASSET_HE, &sndHe);
    sound_load_vag((u_char *)ASSET_PFEIFE, &sndWhistle);
    sound_load_vag((u_char *)ASSET_BELLEN, &sndBark);
    sound_load_vag((u_char *)ASSET_WURF, &sndThrow);
    sound_load_vag((u_char *)ASSET_AUFPRALL, &sndPebble);
    sound_load_vag((u_char *)ASSET_PLATSCH, &sndSplash);
    sound_load_vag((u_char *)ASSET_ERWISCHT, &sndCaught);
    sound_load_vag((u_char *)ASSET_UHR, &sndClock);
    sound_load_vag((u_char *)ASSET_KLINGEL, &sndBell);
    sound_load_vag((u_char *)ASSET_SEITE, &sndPage);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
}

static void play_step(void)
{
    frame++;
    lvTime++;
    if (msgTime) msgTime--;
    ida_update();
    if (state != S_PLAY) return;
    doors_update();
    guards_update();
    pebble_update();
    fx_update();
    camera_update(0);
}

static void screen_tint(int r, int g, int b, int abr)
{
    blend_rect(0, 0, 320, 240, r, g, b, abr, 1);
}

int main(void)
{
    int i, steps;
    gfx_init(0);
    pad_init();
    card_init();
    r3d_init();
    sound_init();
    music_init();
    load_assets();
    r3d_set_projection(300);
    r3d_set_ot_shift(1);
    r3d_set_near(16);
    r3d_set_draw_distance(2600);
    r3d_set_ot_range(R3D_OT_FIRST, OT_WORLD_LAST);
    gfx_set_clear_color(0, 0, 0);
    sMsg = gfx_text_open(16, 34, 288, 16);
    sPrompt = gfx_text_open(16, 196, 288, 8);
    sMenu = gfx_text_open(40, 58, 248, 168);

    haveSave = card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1;
    title_enter();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 2) steps = 2;               /* lieber kurz langsamer als ein Aufschaukeln */
        input_latch();

        switch (state) {
        case S_TITLE:
        case S_STORY:
            frame += steps;
            title_camera();
            if (state == S_TITLE) title_input();
            else if (pressed(PADRdown) || pressed(PADstart)) {
                sound_fx(&sndPage, 0x2800);
                if (++storyPage >= 3) {
                    totLoot = totTime = 0;
                    totSeen = totKnock = totCaught = 0;
                    game_start(0);
                }
            }
            draw_world();
            if (state == S_TITLE) draw_title();
            else if (state == S_STORY) draw_story();
            break;
        case S_INTRO:
            stateT += steps;
            for (i = 0; i < steps; i++) { frame++; fx_update(); camera_update(0); }
            if (stateT > 200 || (stateT > 20 && pressed(PADRdown))) { state = S_PLAY; padNew = 0; }
            cutaway_update(ida_tx(), ida_ty(), ((camYaw + 512) >> 10) & 3, 0);
            draw_world();
            draw_intro();
            break;
        case S_PLAY:
            for (i = 0; i < steps && state == S_PLAY; i++) play_step();
            if (state == S_PLAY && pressed(PADstart)) {
                state = S_PAUSE;
                music_pause();
                sound_fx(&sndMove, 0x2000);
            } else if (state == S_PLAY && pressed(PADselect)) {
                state = S_MAP;
                sound_fx(&sndPage, 0x2000);
            }
            cutaway_update(ida_tx(), ida_ty(), ((camYaw + 512) >> 10) & 3, P.ida.state == IS_HIDE);
            draw_world();
            if (state == S_PLAY || state == S_PAUSE || state == S_MAP) draw_hud();
            break;
        case S_PAUSE:
            if (pressed(PADstart)) { state = S_PLAY; music_resume(); }
            else if (pressed(PADselect)) {
                cutaway_update(0, 0, 0, 1);
                title_enter();
                break;
            }
            draw_world();
            draw_pause();
            break;
        case S_MAP:
            frame += steps;
            if (pressed(PADselect) || pressed(PADRdown) || pressed(PADRright) || pressed(PADstart)) state = S_PLAY;
            draw_map();
            draw_world();
            break;
        case S_NOTE:
            stateT += steps;
            if (stateT > 20 && (pressed(PADRdown) || pressed(PADRright))) { state = S_PLAY; sound_fx(&sndPage, 0x2000); }
            draw_world();
            draw_note();
            break;
        case S_CAUGHT:
            for (i = 0; i < steps; i++) {
                frame++;
                stateT++;
                fx_update();
                if (msgTime) msgTime--;
            }
            draw_world();
            screen_tint(CLAMP(stateT, 0, 70), 0, 0, 1);
            if (stateT > 100) screen_tint(CLAMP((stateT - 100) * 4, 0, 200), CLAMP((stateT - 100) * 4, 0, 200), CLAMP((stateT - 100) * 4, 0, 200), 2);
            if (msgTime) {
                print_centered(sMsg, msgText, 36);
                print_centered(sMsg, "ERWISCHT!", 36);
            }
            if (stateT > 160) {
                checkpoint_restore();
                state = S_PLAY;
                msg2("NOCH EINMAL -", "VON DER LETZTEN STANDUHR AN");
            }
            break;
        case S_RESULT:
            stateT += steps;
            frame += steps;
            draw_world();
            draw_result();
            if (stateT > 60 && pressed(PADRdown)) {
                cutaway_update(0, 0, 0, 1);
                if (lvl + 1 < KZ_LEVELS) game_start(lvl + 1);
                else {
                    state = S_END;
                    stateT = 0;
                    lvl = 0;
                    save.level = 0;
                    save_write();
                }
            }
            break;
        case S_END:
            stateT += steps;
            draw_end();
            if (stateT > 220 && pressed(PADRdown)) title_enter();
            break;
        }
        gfx_frame_end();
    }
    return 0;
}
