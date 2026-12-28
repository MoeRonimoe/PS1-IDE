/*
 * SCHICHTWECHSEL - ein Dungeon Crawler fuer die PlayStation (ps1lib, PSYQ und PSn00bSDK)
 *
 * Silberbach im Erzgebirge, im November 1897. Die Nachtschicht der Grube "Tiefe Hoffnung" ist nicht
 * ausgefahren. Auf der dritten Sohle hatte sie den Alten Mann angeschlagen, die verlassenen Baue
 * der Alten, und dahinter Silber gefunden. Seither kommt kein Klopfzeichen mehr herauf.
 * Die Fruehschicht faehrt ein: Jost, der Hauer, Rieke, die Schiessmeisterin, und Anselm, der
 * Steiger. Zum Schichtwechsel sollen alle wieder oben sein.
 *
 * Zeigt, wie ein Dungeon Crawler in Feldern aufgebaut ist:
 *   - drei Sohlen als Text-Karten (levels.h): ein Zeichen ist ein Feld von 2,56 m. Beim Laden
 *     entstehen daraus Sohle, Stoesse (Waende) und Firste als Meshes in Kacheln von 4 x 4 Feldern,
 *     mit Texturen aus einem Atlas und dem Licht von Grubenlampen und Kristallen in den Eckfarben
 *   - Bewegung Feld fuer Feld mit weichem Uebergang, Drehen in Vierteln, seitlich gehen
 *   - drei Figuren mit je eigener Taste und Abklingzeit, Lebenspunkten und Ohnmacht
 *   - Kreaturen, die per Breitensuche Feld fuer Feld nachruecken, deutlich ausholen und auch von
 *     der Seite oder von hinten angreifen; Kobolde werfen aus der Ferne, Irrlichter explodieren
 *   - Tueren, Gitter mit Hebeln und Trittplatten, ein Hunt zum Schieben, Bruchgestein zum
 *     Aufhauen, Wasser, das eine Pumpe abzieht, Schlagwetter, die Feuer und Dynamit entzuenden
 *   - die Grubenlampe brennt Oel; wird es knapp, wird es dunkel (Nebel in Schwarz)
 *   - Karte der Grube (SELECT), Tafeln mit Notizen, der Foerderkorb als Rast- und Speicherpunkt
 *
 * Bilder: tools/gen-assets/crawl-art.js, Modelle: models.js, Musik und Geraeusche: crawl-sound.js.
 *
 * Steuerung: Steuerkreuz hoch/runter = vor/zurueck, links/rechts = drehen, L1/R1 = seitlich gehen
 *            Viereck = Jost (Keilhaue)   Dreieck = Rieke (Zwille)   Kreis = Anselm (Barte)
 *            R2 = Dynamit werfen   L2 = verbinden / Riechsalz   X = benutzen
 *            SELECT = Karte   START = Pause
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

static u_long rngState = 0x2c1b3c6dUL;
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

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int t)
{
    return (int)(((long)t * t * (3 * 4096 - 2 * t)) >> 24);
}

/* ================================================================== Welt und Felder */

#define T        256                        /* ein Feld: 2,56 m (1 m = 100)                   */
#define HALF     128
#define EYE_Y    (-150)                     /* Augenhoehe                                      */
#define CHUNK    4                          /* Felder je Kachel-Mesh                           */
#define NCH      (CR_W / CHUNK)

/* Richtungen: 0 Norden (auf der Karte oben), 1 Osten, 2 Sueden, 3 Westen.
   In der Welt ist Norden +z und Osten +x: weil y nach unten zeigt, waere die Karte sonst
   gespiegelt. Ein Modell schaut nach +z, also dreht YAW(d) es in Richtung d. */
enum { DN, DE, DS, DW };
static const signed char MDX[4] = { 0, 1, 0, -1 };
static const signed char MDY[4] = { -1, 0, 1, 0 };
#define WX(x) ((long)(x) * T + HALF)
#define WZ(y) ((long)(CR_H - 1 - (y)) * T + HALF)
#define YAW(d) ((d) * 1024)

/* Art des Streckenbodens (aus den Zeichen . , _ : = der Karte) */
enum { ST_GALLERY, ST_TUNNEL, ST_STATION, ST_HALL, ST_RAILS };

static int         lvl;                         /* 0..2: die Sohle                    */
static const CrLevel *L;
static char        cell[CR_H][CR_W];            /* das Zeichen jedes Feldes (aendert sich) */
static u_char      style[CR_H][CR_W];
static u_char      gas[CR_H][CR_W];             /* Schlagwetter, 0 = frische Wetter    */
static u_char      water[CR_H][CR_W];           /* Wasserbereich + 1, 0 = trocken      */
static signed char objAt[CR_H][CR_W];           /* Objekt auf dem Feld, -1 = keins     */
static signed char monAt[CR_H][CR_W];           /* Kreatur auf dem Feld, -1 = keine    */
static u_char      seen[3][CR_H][CR_W];         /* fuer die Karte (je Sohle)          */

static int in_map(int x, int y) { return x >= 0 && y >= 0 && x < CR_W && y < CR_H; }

static int is_wall_ch(int c) { return c == '#' || c == 'B' || c == '$' || c == 'x'; }

static int is_wall(int x, int y) { return !in_map(x, y) || is_wall_ch(cell[y][x]); }

static int style_of(int c)
{
    switch (c) {
    case '.': case '%': return ST_GALLERY;
    case ',': return ST_TUNNEL;
    case '_': return ST_STATION;
    case ':': return ST_HALL;
    case '=': return ST_RAILS;
    default: return -1;
    }
}

/* Firsthoehe: Hallen 5,12 m, sonst 2,56 m */
static int ceil_h(int x, int y) { return style[y][x] == ST_HALL ? 512 : 256; }

/* Gleise laufen in Ost-West-Richtung, wenn links oder rechts auch Gleis liegt */
static int rails_x(int x, int y)
{
    return (in_map(x - 1, y) && style[y][x - 1] == ST_RAILS && !is_wall(x - 1, y)) ||
           (in_map(x + 1, y) && style[y][x + 1] == ST_RAILS && !is_wall(x + 1, y));
}

/* Feld ohne eigene Bodenart (Gegenstand, Kreatur, Tuer ...): die Art des Nachbarn */
static void styles_fill(void)
{
    int x, y, d, k;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int s = style_of(cell[y][x]);
            if (s < 0 && !is_wall_ch(cell[y][x])) {
                for (k = 1; k <= 2 && s < 0; k++)
                    for (d = 0; d < 4 && s < 0; d++) {
                        int nx = x + MDX[d] * k, ny = y + MDY[d] * k;
                        if (in_map(nx, ny)) s = style_of(cell[ny][nx]);
                    }
            }
            style[y][x] = (u_char)(s < 0 ? ST_GALLERY : s);
        }
}

/* ================================================================== Licht */

/* Licht je Gitterpunkt (halbe Felder): 128 = Textur unveraendert */
#define GW (2 * CR_W + 1)
#define GH (2 * CR_H + 1)
static u_char light[GH][GW][3];

/* Sichtlinie zwischen zwei Feldern (Waende halten Licht auf, Tueren nicht) */
static int tile_los(int x0, int y0, int x1, int y1)
{
    int dx = ABS(x1 - x0), dy = ABS(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    while (x0 != x1 || y0 != y1) {
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        if ((x0 != x1 || y0 != y1) && is_wall(x0, y0)) return 0;
    }
    return 1;
}

typedef struct { int x, y, r, g, b, rad; } LightSrc;

static void light_build(void)
{
    LightSrc src[40];
    int ns = 0, gx, gz, x, y, i;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W && ns < 40; x++) {
            int c = L->rows[y][x];
            LightSrc *s = &src[ns];
            s->x = x; s->y = y;
            if (c == 'l') { s->r = 112; s->g = 78; s->b = 38; s->rad = 840; ns++; }
            else if (c == 'c') { s->r = 40; s->g = 96; s->b = 160; s->rad = 700; ns++; }
            else if (c == 'K') { s->r = 80; s->g = 62; s->b = 34; s->rad = 640; ns++; }
        }
    for (gz = 0; gz < GH; gz++)
        for (gx = 0; gx < GW; gx++) {
            long px = gx * HALF, pz = gz * HALF;
            int r = L->ambR, g = L->ambG, b = L->ambB, k;
            /* die Felder an diesem Punkt (fuer Sichtlinie und Fuellort-Licht) */
            int tx[4], ty[4], nt = 0;
            for (k = 0; k < 4; k++) {
                int cx = (int)((px + ((k & 1) ? 8 : -8)) / T), cz = (int)((pz + ((k & 2) ? 8 : -8)) / T);
                int ty0 = CR_H - 1 - cz;
                if (cx < 0 || cz < 0 || cx >= CR_W || ty0 < 0 || ty0 >= CR_H || is_wall(cx, ty0)) continue;
                tx[nt] = cx; ty[nt] = ty0; nt++;
            }
            for (k = 0; k < nt; k++)
                if (style[ty[k]][tx[k]] == ST_STATION) { r += 24; g += 18; b += 8; break; }
            for (i = 0; i < ns; i++) {
                const LightSrc *s = &src[i];
                long dx = px - WX(s->x), dz = pz - WZ(s->y), d;
                if (ABS(dx) > s->rad || ABS(dz) > s->rad) continue;
                d = isqrt(dx * dx + dz * dz);
                if (d >= s->rad) continue;
                for (k = 0; k < nt; k++) if (tile_los(s->x, s->y, tx[k], ty[k])) break;
                if (k == nt) continue;
                {
                    int f = (int)(((s->rad - d) << 8) / s->rad);
                    f = (f * f) >> 8;
                    r += (s->r * f) >> 8; g += (s->g * f) >> 8; b += (s->b * f) >> 8;
                }
            }
            light[gz][gx][0] = (u_char)CLAMP(r, 0, 220);
            light[gz][gx][1] = (u_char)CLAMP(g, 0, 220);
            light[gz][gx][2] = (u_char)CLAMP(b, 0, 220);
        }
}

/* ================================================================== Stollen-Meshes */

/* Texturen im Atlas stollen.png (64 x 64, vier je Zeile) */
enum { TX_ROCK, TX_TIMBER, TX_BRICK, TX_BRITTLE, TX_ORE, TX_OLD, TX_CAVE, TX_WET,
       TX_GRAVEL, TX_RAILS, TX_MUD, TX_PLANKS, TX_CEIL, TX_CEILTIMBER, TX_WATER, TX_CAVEFLOOR,
       TX_BLACK };

/* Hoehenstufen der Eckpunkte (y nach unten): Schachtboden ... Sohle ... First ... Schachtkopf */
static const short LY[] = { 512, 256, 0, -128, -256, -384, -512, -768, -1024 };
enum { LY_DOWN2, LY_DOWN1, LY_FLOOR, LY_M1, LY_CEIL, LY_M3, LY_HALL, LY_UP1, LY_UP2, NLY };

#define POOLV 4600                          /* reicht fuer jede der drei Sohlen (je ~3500)  */
#define POOLF 3200                          /* (je ~2400 Flaechen)                          */
static SVECTOR poolV[POOLV];
static PsmFace poolF[POOLF];
static int     nPoolV, nPoolF;

typedef struct {
    Mesh   floor, walls;                 /* Sohle (nach hinten sortiert) und der Rest */
    VECTOR pos;                          /* Mitte der Kachel                          */
    int    nfaces;
} Chunk;
static Chunk   chunks[NCH][NCH];
static GfxTexture texStollen, texHud, texFx, texLogo;

/* Werkzeuge fuer den Bau einer Kachel: Eckpunkte nur einmal anlegen */
static short   vtab[NLY * 9 * 9];
static int     bgx0, bgz0, bnv, bnf, bfull;
static long    bcx, bcz;
static SVECTOR *bv;
static PsmFace *bf;

static int vtx(int gx, int gz, int ly)
{
    int i = (ly * 9 + (gz - bgz0)) * 9 + (gx - bgx0);
    if (vtab[i] < 0) {
        SVECTOR *v;
        if (nPoolV + bnv >= POOLV) { bfull = 1; return 0; }
        v = &bv[bnv];
        v->vx = (short)(gx * HALF - bcx);
        v->vy = LY[ly];
        v->vz = (short)(gz * HALF - bcz);
        v->pad = 0;
        vtab[i] = (short)bnv++;
    }
    return vtab[i];
}

static void mesh_begin(int gx0, int gz0)
{
    int i;
    for (i = 0; i < NLY * 81; i++) vtab[i] = -1;
    bgx0 = gx0; bgz0 = gz0;
    bv = &poolV[nPoolV]; bf = &poolF[nPoolF];
    bnv = bnf = 0;
}

/* Licht an einem Gitterpunkt, mit k/256 */
static void lit(int gx, int gz, int k, u_char *out)
{
    const u_char *l = light[gz][gx];
    out[0] = (u_char)CLAMP((l[0] * k) >> 8, 0, 255);
    out[1] = (u_char)CLAMP((l[1] * k) >> 8, 0, 255);
    out[2] = (u_char)CLAMP((l[2] * k) >> 8, 0, 255);
}

/* Viereck a b c d (oben links, oben rechts, unten links, unten rechts von der sichtbaren Seite),
   Textur tex, Ausschnitt (su, sv) mit Groesse sz, rot = 1: um 90 Grad gedreht */
static void face4(int a, int b, int c, int d, int tex, int su, int sv, int sz, int rot,
                 const u_char *l0, const u_char *l1, const u_char *l2, const u_char *l3)
{
    PsmFace *f;
    int u0, v0, u1, v1;
    if (bfull || nPoolF + bnf >= POOLF) { bfull = 1; return; }
    f = &bf[bnf++];
    mesh_quad(f, a, b, c, d, l0[0], l0[1], l0[2]);
    mesh_face_color(f, 1, l1[0], l1[1], l1[2]);
    mesh_face_color(f, 2, l2[0], l2[1], l2[2]);
    mesh_face_color(f, 3, l3[0], l3[1], l3[2]);
    if (tex == TX_BLACK) return;                       /* ohne Textur: nur die Eckfarben */
    u0 = (tex & 3) * 64 + su; v0 = (tex >> 2) * 64 + sv;
    u1 = u0 + sz - 1; v1 = v0 + sz - 1;
    if (rot) mesh_face_uv(f, u0, v1, u0, v0, u1, v1, u1, v0, 60, 56, 52);
    else mesh_face_uv(f, u0, v0, u1, v0, u0, v1, u1, v1, 60, 56, 52);
}

/* Ecken eines Feldes im Uhrzeigersinn von oben gesehen: NW, NO, SO, SW (Gitterpunkte) */
static void corners(int x, int y, int *cx, int *cz)
{
    int gx0 = 2 * x, gzS = 2 * (CR_H - 1 - y);
    cx[0] = gx0;     cz[0] = gzS + 2;
    cx[1] = gx0 + 2; cz[1] = gzS + 2;
    cx[2] = gx0 + 2; cz[2] = gzS;
    cx[3] = gx0;     cz[3] = gzS;
}

/* Stoss (Wand) auf der Seite d des Feldes, von der Hoehe lo (unten) bis hi (oben), in Reihen
   von 128 (Stollen) oder 256 (Schaechte), zwei Spalten breit */
static void wall_face(int x, int y, int d, int lo, int hi, int tex, int k0, int k1)
{
    int cx[4], cz[4], ax, az, bx, bz, mx, mz, col, ly;
    corners(x, y, cx, cz);
    ax = cx[d]; az = cz[d]; bx = cx[(d + 1) & 3]; bz = cz[(d + 1) & 3];
    mx = (ax + bx) >> 1; mz = (az + bz) >> 1;
    for (ly = lo; ly < hi; ly++) {
        int step = (ly == LY_DOWN2 || ly == LY_DOWN1 || ly >= LY_HALL) ? 1 : 1;
        int ytop = LY[ly + step], ybot = LY[ly];
        int vt = ((ytop + 1024) & 255) >> 2, sz = (ybot - ytop) >> 2;
        int kb = k0 + ((k1 - k0) * (ly - lo)) / (hi - lo), kt = k0 + ((k1 - k0) * (ly + 1 - lo)) / (hi - lo);
        if (sz > 64) sz = 64;
        if (vt + sz > 64) vt = 64 - sz;
        for (col = 0; col < 2; col++) {
            int lx = col ? mx : ax, lz = col ? mz : az, rx = col ? bx : mx, rz = col ? bz : mz;
            u_char c0[3], c1[3], c2[3], c3[3];
            lit(lx, lz, kt, c0); lit(rx, rz, kt, c1); lit(lx, lz, kb, c2); lit(rx, rz, kb, c3);
            if (sz == 64) {          /* hohe Reihe (Schacht): die ganze Textur, halb so breit */
                PsmFace *f;
                face4(vtx(lx, lz, ly + 1), vtx(rx, rz, ly + 1), vtx(lx, lz, ly), vtx(rx, rz, ly), tex, col * 32, 0, 32, 0, c0, c1, c2, c3);
                if (!bfull && tex != TX_BLACK) {                /* Ausschnitt 32 breit, 64 hoch */
                    f = &bf[bnf - 1];
                    f->uv[2][1] = f->uv[3][1] = (u_char)(f->uv[0][1] + 63);
                }
            } else {
                face4(vtx(lx, lz, ly + 1), vtx(rx, rz, ly + 1), vtx(lx, lz, ly), vtx(rx, rz, ly), tex, col * 32, vt, 32, 0, c0, c1, c2, c3);
            }
        }
    }
}

static int wall_tex(int wch, int st, int x, int y, int d)
{
    if (wch == 'B') return TX_BRICK;
    if (wch == 'x') return TX_BRITTLE;
    if (wch == '$') return TX_ORE;
    switch (st) {
    case ST_GALLERY: case ST_RAILS: return TX_TIMBER;
    case ST_STATION: return TX_BRICK;
    case ST_HALL: return L->rock ? TX_CAVE : ((hash2(x * 4 + d, y) & 3) ? TX_ROCK : TX_WET);
    default: return L->rock ? TX_OLD : ((hash2(x * 4 + d, y) & 3) ? TX_ROCK : TX_WET);
    }
}

static int floor_tex(int c, int st)
{
    if (c == '~' || c == 'w') return TX_MUD;
    switch (st) {
    case ST_STATION: return TX_PLANKS;
    case ST_HALL: return TX_CAVEFLOOR;
    case ST_RAILS: return TX_RAILS;
    default: return TX_GRAVEL;
    }
}

static int ceil_tex(int st)
{
    switch (st) {
    case ST_GALLERY: case ST_RAILS: return TX_CEILTIMBER;
    case ST_STATION: return TX_PLANKS;
    default: return TX_CEIL;
    }
}

/* Sohle eines Feldes (2 x 2 Teile; die Textur dreht sich mit dem Gleis) */
static void floor_face(int x, int y, int ly, int tex, int rot, int k)
{
    int cx[4], cz[4], i, j;
    corners(x, y, cx, cz);
    for (j = 0; j < 2; j++)
        for (i = 0; i < 2; i++) {
            int gx = cx[0] + i, gz = cz[0] - j;       /* von Nordwest aus */
            u_char c0[3], c1[3], c2[3], c3[3];
            int su = rot ? (1 - j) * 32 : i * 32, sv = rot ? i * 32 : j * 32;
            lit(gx, gz, k, c0); lit(gx + 1, gz, k, c1); lit(gx, gz - 1, k, c2); lit(gx + 1, gz - 1, k, c3);
            /* von oben: oben links = Nordwest, unten links = Suedwest */
            face4(vtx(gx, gz, ly), vtx(gx + 1, gz, ly), vtx(gx, gz - 1, ly), vtx(gx + 1, gz - 1, ly), tex, su, sv, 32, rot, c0, c1, c2, c3);
        }
}

/* First (von unten gesehen: oben links = Nordost), ein Stueck je Feld */
static void ceil_face(int x, int y, int ly, int tex, int k)
{
    int cx[4], cz[4];
    u_char c0[3], c1[3], c2[3], c3[3];
    corners(x, y, cx, cz);
    lit(cx[1], cz[1], k, c0); lit(cx[0], cz[0], k, c1); lit(cx[2], cz[2], k, c2); lit(cx[3], cz[3], k, c3);
    face4(vtx(cx[1], cz[1], ly), vtx(cx[0], cz[0], ly), vtx(cx[2], cz[2], ly), vtx(cx[3], cz[3], ly), tex, 0, 0, 64, 0, c0, c1, c2, c3);
}

static void chunk_build(int ccx, int ccz)
{
    Chunk *ch = &chunks[ccz][ccx];
    int pass, x, y, d;
    ch->pos.vx = (ccx * CHUNK + CHUNK / 2) * T;
    ch->pos.vy = 0;
    ch->pos.vz = (ccz * CHUNK + CHUNK / 2) * T;
    bcx = ch->pos.vx; bcz = ch->pos.vz;
    ch->nfaces = 0;
    for (pass = 0; pass < 2; pass++) {
        Mesh *m = pass ? &ch->walls : &ch->floor;
        mesh_begin(ccx * CHUNK * 2, ccz * CHUNK * 2);
        for (y = CR_H - 1 - (ccz * CHUNK + CHUNK - 1); y <= CR_H - 1 - ccz * CHUNK; y++)
            for (x = ccx * CHUNK; x < ccx * CHUNK + CHUNK; x++) {
                int c = cell[y][x], st = style[y][x], top;
                if (is_wall_ch(c)) continue;
                top = st == ST_HALL ? LY_HALL : LY_CEIL;
                if (pass == 0) {
                    if (c != '>') floor_face(x, y, LY_FLOOR, floor_tex(c, st), st == ST_RAILS && rails_x(x, y), 256);
                    else {                                           /* Rolloch nach unten */
                        for (d = 0; d < 4; d++) wall_face(x, y, d, LY_DOWN2, LY_FLOOR, TX_ROCK, 40, 200);
                        floor_face(x, y, LY_DOWN2, TX_BLACK, 0, 0);
                    }
                    continue;
                }
                if (c != '<' && c != 'K') ceil_face(x, y, top, ceil_tex(st), st == ST_HALL ? 150 : 190);
                else {                                               /* Schacht nach oben */
                    for (d = 0; d < 4; d++) wall_face(x, y, d, top, LY_UP2, (c == 'K' && L->rock == 0) ? TX_BRICK : TX_ROCK, 190, 30);
                }
                for (d = 0; d < 4; d++) {
                    int nx = x + MDX[d], ny = y + MDY[d];
                    if (is_wall(nx, ny)) {
                        int wch = in_map(nx, ny) ? cell[ny][nx] : '#';
                        wall_face(x, y, d, LY_FLOOR, top, wall_tex(wch, st, x, y, d), 236, st == ST_HALL ? 150 : 196);
                    } else if (top == LY_HALL && style[ny][nx] != ST_HALL) {
                        wall_face(x, y, d, LY_CEIL, LY_HALL, wall_tex('#', st, x, y, d), 196, 150);
                    }
                }
            }
        mesh_init(m, bv, bnv, bf, bnf);
        mesh_set_texture(m, &texStollen);
        if (pass == 0) mesh_set_sort(m, R3D_SORT_FAR, 0);
        nPoolV += bnv; nPoolF += bnf;
        ch->nfaces += bnf;
    }
}

/* ---- Wasser: eine Flaeche je Bereich, die beim Abpumpen sinkt ---- */

#define MAXWATER 4
#define WATER_Y  (-60)
typedef struct {
    Mesh   mesh;
    VECTOR pos;
    short  drop;                         /* 0 = voll ... 70 = abgelaufen (dann weg) */
    short  draining;
} Water;
static Water waters[MAXWATER];
static int   nWater;

static void water_build(void)
{
    int w, x, y, d;
    for (w = 0; w < nWater; w++) {
        Water *wa = &waters[w];
        int minx = CR_W, maxx = 0, miny = CR_H, maxy = 0;
        u_char cw[3];
        for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) if (water[y][x] == w + 1) {
            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
        }
        if (minx > maxx) { wa->mesh.nfaces = 0; continue; }
        wa->pos.vx = (minx + maxx + 1) * HALF;
        wa->pos.vy = 0;
        wa->pos.vz = (CR_H * 2 - 1 - miny - maxy) * HALF + HALF;
        bcx = wa->pos.vx; bcz = wa->pos.vz;
        mesh_begin(0, 0);
        /* eigene Eckpunkte: Wasserspiegel und Sohle, ohne Tabelle (kleine Flaechen) */
        for (y = miny; y <= maxy; y++)
            for (x = minx; x <= maxx; x++) {
                int cx[4], cz[4], i;
                SVECTOR *v;
                if (water[y][x] != w + 1) continue;
                corners(x, y, cx, cz);
                if (nPoolV + bnv + 8 > POOLV || nPoolF + bnf + 5 > POOLF) break;
                v = &bv[bnv];
                for (i = 0; i < 4; i++) {
                    v[i].vx = (short)(cx[i] * HALF - bcx); v[i].vy = WATER_Y; v[i].vz = (short)(cz[i] * HALF - bcz); v[i].pad = 0;
                    v[i + 4] = v[i]; v[i + 4].vy = 0;
                }
                lit(cx[0], cz[0], 200, cw);
                /* Spiegel: von oben oben links = NW (0), oben rechts = NO (1), unten links = SW (3) */
                face4(bnv + 0, bnv + 1, bnv + 3, bnv + 2, TX_WATER, 0, 0, 64, 0, cw, cw, cw, cw);
                bf[bnf - 1].col[0].cd |= PSM_SEMI;
                /* Kante zu trockenem Boden: senkrechte Wasserwand */
                for (d = 0; d < 4; d++) {
                    int nx = x + MDX[d], ny = y + MDY[d], a = d, b = (d + 1) & 3;
                    if (is_wall(nx, ny) || water[ny][nx] == w + 1) continue;
                    /* von aussen gesehen: links = Ecke b, rechts = Ecke a */
                    face4(bnv + b, bnv + a, bnv + 4 + b, bnv + 4 + a, TX_WATER, 0, 0, 32, 0, cw, cw, cw, cw);
                    bf[bnf - 1].col[0].cd |= PSM_SEMI;
                }
                bnv += 8;
            }
        mesh_init(&wa->mesh, bv, bnv, bf, bnf);
        mesh_set_texture(&wa->mesh, &texStollen);
        nPoolV += bnv; nPoolF += bnf;
    }
}

static void world_build(void)
{
    int cx, cz;
    styles_fill();                      /* aufgehauene oder trockene Felder bekommen ihre Art */
    nPoolV = nPoolF = 0;
    bfull = 0;
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) chunk_build(cx, cz);
    water_build();
}

/* ================================================================== Spielstand */

enum { S_TITLE, S_STORY, S_PLAY, S_PAUSE, S_MAP, S_NOTE, S_REST, S_DEAD, S_END };
static int state, frame, playFrames;

/* Meldung in der Mitte (zwei Zeilen) */
static char msgText[40], msgText2[40];
static int  msgTime;
static void msg2(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 39 && a[i]; i++) msgText[i] = a[i];
    msgText[i] = 0;
    for (i = 0; b && i < 39 && b[i]; i++) msgText2[i] = b[i];
    msgText2[i] = 0;
    msgTime = 150;
}
static void msg(const char *a) { msg2(a, 0); }

/* Geraeusche und Musik */
static SoundSample sndStep, sndPick, sndHit, sndSling, sndStone, sndAxe, sndFuse, sndBoom, sndCollapse;
static SoundSample sndDoor, sndLever, sndGrate, sndPump, sndGas, sndRat, sndIsopod, sndKobold, sndWisp;
static SoundSample sndGhost, sndQueen, sndMonk, sndOuch, sndFaint, sndBandage, sndPickup, sndGlueckauf;
static SoundSample sndCage, sndMove, sndSelect, sndOil, sndCart, sndPage;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackMine = XATRACK_SOHLE;
static const XaTrack trackBoss = XATRACK_BOSS;

/* Tasten, die in diesem Bild neu gedrueckt wurden (siehe pressed) */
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

/* ================================================================== Objekte */

enum { OB_DOOR, OB_WDOOR, OB_LOCKED, OB_GRATE, OB_LEVER, OB_PLATE, OB_PUMP, OB_CART, OB_CAGE,
       OB_UP, OB_DOWN, OB_NOTE, OB_LAMP, OB_CRYSTAL, OB_KUMPEL, OB_ITEM };
enum { IT_NONE, IT_OEL, IT_DYNAMIT, IT_VERBAND, IT_BROT, IT_SCHLUESSEL, IT_SILBER, IT_SALZ, NIT };

#define MAXOBJ 96
typedef struct {
    u_char      type, x, y, dir;   /* dir: Blickrichtung, bei Tueren und Gittern der Durchgang (0 = N-S) */
    u_char      state;             /* 1 = offen / umgelegt / genommen / gerettet */
    u_char      sub;               /* Gegenstand, Nummer der Tafel           */
    short       anim;              /* 0 .. 4096 (Tuer auf, Gitter oben, ...) */
    short       timer;             /* Kumpel: Zeit seit der Rettung          */
    signed char swing;             /* Tuer: in welche Richtung sie aufgeht   */
    signed char link;              /* Hebel, Platte, Pumpe: Nummer in L->links, sonst -1 */
} Obj;
static Obj objs[MAXOBJ];
static int nObj, cartObj;

/* Hunt: rollt von Feld zu Feld */
static int cartFromX, cartFromY, cartT, cartDir;

static int cart_at(int x, int y)
{
    return cartObj >= 0 && objs[cartObj].x == x && objs[cartObj].y == y;
}

static int obj_blocks(const Obj *o)
{
    switch (o->type) {
    case OB_DOOR: case OB_WDOOR: case OB_LOCKED: return o->anim < 3600;
    case OB_GRATE: return o->anim < 3300;
    case OB_LEVER: case OB_PUMP: case OB_CAGE: case OB_UP: case OB_DOWN: case OB_NOTE: return 1;
    case OB_KUMPEL: return o->state == 0;
    default: return 0;
    }
}

/* Feld versperrt (Fels, geschlossene Tuer, Ding, Hunt, tiefes Wasser)? Kreaturen zaehlen nicht */
static int blocked(int x, int y)
{
    if (is_wall(x, y)) return 1;
    if (cell[y][x] == '~') return 1;
    if (objAt[y][x] >= 0 && obj_blocks(&objs[objAt[y][x]])) return 1;
    return cart_at(x, y);
}

/* Blickrichtung eines Dings: lieber vom Fels weg (gegenueber ist Fels), sonst die erste freie */
static int open_dir(int x, int y)
{
    int d;
    for (d = 0; d < 4; d++)
        if (!is_wall(x + MDX[d], y + MDY[d]) && is_wall(x - MDX[d], y - MDY[d])) return d;
    for (d = 0; d < 4; d++) if (!is_wall(x + MDX[d], y + MDY[d])) return d;
    return 0;
}

static int item_of(int c)
{
    return (c >= '1' && c <= '7') ? c - '0' : 0;
}

static void objects_build(void)
{
    int x, y, i;
    nObj = 0;
    cartObj = -1;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int c = L->rows[y][x], t = -1;
            Obj *o;
            objAt[y][x] = -1;
            switch (c) {
            case 'D': t = OB_DOOR; break;
            case 'W': t = OB_WDOOR; break;
            case 'L': t = OB_LOCKED; break;
            case 'G': t = OB_GRATE; break;
            case 'h': t = OB_LEVER; break;
            case 'o': t = OB_PLATE; break;
            case 'P': t = OB_PUMP; break;
            case 'H': t = OB_CART; break;
            case 'K': t = OB_CAGE; break;
            case '<': t = OB_UP; break;
            case '>': t = OB_DOWN; break;
            case 'n': t = OB_NOTE; break;
            case 'l': t = OB_LAMP; break;
            case 'c': t = OB_CRYSTAL; break;
            case 'M': t = OB_KUMPEL; break;
            default: if (item_of(c)) t = OB_ITEM; break;
            }
            if (t < 0 || nObj >= MAXOBJ) continue;
            o = &objs[nObj];
            o->type = (u_char)t; o->x = (u_char)x; o->y = (u_char)y;
            o->state = 0; o->anim = 0; o->timer = 0; o->swing = 1; o->link = -1;
            o->sub = (u_char)item_of(c);
            o->dir = (u_char)open_dir(x, y);
            if (t == OB_DOOR || t == OB_WDOOR || t == OB_LOCKED || t == OB_GRATE)
                o->dir = (u_char)(is_wall(x - 1, y) && is_wall(x + 1, y) ? 0 : 1);
            if (t == OB_CART) o->dir = (u_char)(rails_x(x, y) ? 1 : 0);
            if (t == OB_NOTE) {
                /* Tafeln stehen in Nischen: zur Strecke hin (lieber nach Sueden, dann O, W, N) */
                static const u_char pref[4] = { DS, DE, DW, DN };
                for (i = 0; i < 4; i++) if (!is_wall(x + MDX[pref[i]], y + MDY[pref[i]])) { o->dir = pref[i]; break; }
                for (i = 0; i < L->nnotes; i++) if (L->notes[i].x == x && L->notes[i].y == y) o->sub = (u_char)i;
            }
            for (i = 0; i < L->nlinks; i++) if (L->links[i].fx == x && L->links[i].fy == y) o->link = (signed char)i;
            if (t == OB_CART) cartObj = nObj;
            else objAt[y][x] = (signed char)nObj;
            nObj++;
        }
}

/* ---- Wasser und Schlagwetter als Bereiche (Fuellen von einem Feld aus) ---- */

static void regions_build(void)
{
    static u_char qx[CR_W * CR_H], qy[CR_W * CR_H];
    int x, y;
    nWater = 0;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            water[y][x] = 0;
            gas[y][x] = cell[y][x] == '%';
        }
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int h = 0, t = 0, d;
            if (cell[y][x] != '~' || water[y][x] || nWater >= MAXWATER) continue;
            water[y][x] = (u_char)(nWater + 1);
            qx[t] = (u_char)x; qy[t] = (u_char)y; t++;
            while (h < t) {
                int cx = qx[h], cy = qy[h];
                h++;
                for (d = 0; d < 4; d++) {
                    int nx = cx + MDX[d], ny = cy + MDY[d];
                    if (!in_map(nx, ny) || cell[ny][nx] != '~' || water[ny][nx]) continue;
                    water[ny][nx] = (u_char)(nWater + 1);
                    qx[t] = (u_char)nx; qy[t] = (u_char)ny; t++;
                }
            }
            waters[nWater].drop = 0;
            waters[nWater].draining = 0;
            nWater++;
        }
}

/* Schlagwetter-Feld in der Naehe (fuer die blaue Flamme und das Zuenden) */
static int gas_near(int x, int y, int r)
{
    int i, j;
    for (j = -r; j <= r; j++)
        for (i = -r; i <= r; i++)
            if (in_map(x + i, y + j) && gas[y + j][x + i]) return 1;
    return 0;
}

/* ================================================================== Der Trupp */

enum { P_JOST, P_RIEKE, P_ANSELM, NPARTY };
typedef struct {
    const char *name;
    short hp, maxhp;
    short cd, cdMax;           /* Abklingzeit der Aktion */
    short hurt;                /* Aufblitzen nach einem Treffer */
    short act;                 /* Werkzeug im Bild (Zeit seit der Aktion) */
} Member;
static Member party[NPARTY];

static int px, py, pdir;                   /* Feld und Blickrichtung */
static int fromX, fromY, moveT;            /* Schritt: von (fromX, fromY), 0..MOVE_T */
static int yawFrom, yawTo, turnT;          /* Drehung */
static int bumpT;                          /* gegen den Fels gelaufen */
static int queued;                         /* gepufferte Eingabe */
static int shakeT, shakeAmp;               /* Wackeln (Explosionen, Einsturz) */
static int flashT, flashR, flashG, flashB; /* Bildschirm aufblitzen */
#define MOVE_T 14
#define TURN_T 12

static int oil;                            /* Lampenoel 0..OIL_MAX */
#define OIL_MAX 1000
#define OIL_RATE 40                        /* Bilder je Einheit: volle Lampe ~ 11 Minuten */
static int inv[NIT];                       /* Vorraete, inv[IT_SILBER] = Silber */
static int rescued, darkT, keysUsed;
static int visited[CR_LEVELS];

static int alive(int m) { return party[m].hp > 0; }
static int party_alive(void) { return alive(0) || alive(1) || alive(2); }

static void party_new(void)
{
    static const char *const names[NPARTY] = { "JOST", "RIEKE", "ANSELM" };
    static const short hp[NPARTY] = { 96, 72, 84 };
    static const short cdm[NPARTY] = { 48, 40, 44 };
    int i;
    for (i = 0; i < NPARTY; i++) {
        party[i].name = names[i];
        party[i].hp = party[i].maxhp = hp[i];
        party[i].cd = 0; party[i].cdMax = cdm[i];
        party[i].hurt = 0; party[i].act = 0;
    }
    for (i = 0; i < NIT; i++) inv[i] = 0;
    inv[IT_DYNAMIT] = 2;
    inv[IT_VERBAND] = 2;
    oil = OIL_MAX;
    rescued = 0;
    darkT = 0;
}

static void shake(int t, int amp)
{
    if (t > shakeT) shakeT = t;
    if (amp > shakeAmp) shakeAmp = amp;
}

static void flash(int t, int r, int g, int b)
{
    flashT = t; flashR = r; flashG = g; flashB = b;
}

/* Schaden fuer ein Mitglied; liefert 1, wenn es dabei in Ohnmacht faellt */
static int member_hurt(int m, int dmg)
{
    Member *p = &party[m];
    if (p->hp <= 0 || dmg <= 0) return 0;
    p->hp -= dmg;
    p->hurt = 24;
    shake(10, 4);
    flash(6, 120, 20, 10);
    if (p->hp <= 0) {
        p->hp = 0;
        sound_fx(&sndFaint, 0x3000);
        msg2(p->name, "IST BEWUSSTLOS!");
        return 1;
    }
    sound_fx(&sndOuch, 0x2c00);
    return 0;
}

/* ein Angriff auf den Trupp: von vorn trifft er eher Jost, sonst irgendwen */
static void party_hit(int dmg, int fromFront)
{
    static const u_char wFront[NPARTY] = { 6, 2, 3 }, wSide[NPARTY] = { 3, 3, 3 };
    const u_char *w = fromFront ? wFront : wSide;
    int i, sum = 0, r;
    for (i = 0; i < NPARTY; i++) if (alive(i)) sum += w[i];
    if (!sum) return;
    r = rnd(sum);
    for (i = 0; i < NPARTY; i++) {
        if (!alive(i)) continue;
        if (r < w[i]) { member_hurt(i, dmg); return; }
        r -= w[i];
    }
}

static void party_hit_all(int dmg)
{
    int i;
    for (i = 0; i < NPARTY; i++) member_hurt(i, dmg * (90 + rnd(21)) / 100);
}

/* ================================================================== Kamera */

static VECTOR camEye;
static int    camYaw;

static void camera_update(void)
{
    long x0 = WX(fromX), z0 = WZ(fromY), x1 = WX(px), z1 = WZ(py);
    int t = moveT ? ease((MOVE_T - moveT) * 4096 / MOVE_T) : 4096;
    long x = x0 + (((x1 - x0) * t) >> 12), z = z0 + (((z1 - z0) * t) >> 12);
    int bob = moveT ? (gfx_sin(t / 2) * 7) >> 12 : 0;
    int yaw = turnT ? yawFrom + (((yawTo - yawFrom) * ease((TURN_T - turnT) * 4096 / TURN_T)) >> 12) : yawTo;
    int back = 56, push = 0;
    if (bumpT) push = (gfx_sin((10 - bumpT) * 205) * 34) >> 12;     /* kurz nach vorn und zurueck */
    camYaw = yaw;
    camEye.vx = x - ((gfx_sin(yaw) * (back - push)) >> 12);
    camEye.vz = z - ((gfx_sin(yaw + 1024) * (back - push)) >> 12);
    camEye.vy = EYE_Y - bob;
    if (shakeT) {
        camEye.vx += rnd(shakeAmp * 2 + 1) - shakeAmp;
        camEye.vy += rnd(shakeAmp * 2 + 1) - shakeAmp;
    }
}

static void camera_apply(void)
{
    VECTOR tgt;
    tgt.vx = camEye.vx + ((gfx_sin(camYaw) * 256) >> 12);
    tgt.vy = camEye.vy + 6;
    tgt.vz = camEye.vz + ((gfx_sin(camYaw + 1024) * 256) >> 12);
    r3d_camera_lookat(&camEye, &tgt);
}

/* ================================================================== Kreaturen (Daten) */

enum { MK_RAT, MK_ISOPOD, MK_KOBOLD, MK_WISP, MK_GHOST, MK_QUEEN, MK_MONK, NMK };
typedef struct {
    const char *name;
    short hp, dmgMin, dmgMax, wind, rest, speed, sight, xp;
} MonKind;
static const MonKind kinds[NMK] = {
    /* Name           LP   Schaden  Ausholen Ruhe Schritt Sicht */
    { "RATTE",        18,  4,  6,   18,  40,  16, 6, 0 },
    { "ASSEL",        46,  8, 11,   30,  70,  30, 5, 0 },
    { "KOBOLD",       30,  6,  9,   26,  80,  20, 7, 0 },
    { "IRRLICHT",     10, 20, 20,   24,  30,  40, 6, 0 },
    { "ALTER",        50,  9, 13,   34,  70,  26, 6, 0 },
    { "DIE KOENIGIN",600, 12, 17,   40,  60,  34, 9, 0 },
    { "DER BERGMOENCH",1100,18, 26, 44,  56,  30, 12, 0 },
};

enum { MS_IDLE, MS_CHASE, MS_WIND, MS_REST, MS_ROLL, MS_DYING, MS_DEAD };
#define MAXMON 32
typedef struct {
    u_char   kind, state;
    u_char   x, y, dir;
    u_char   fx, fy;              /* Feld vor dem Schritt */
    short    hp;
    short    t, moveT;            /* Zeit im Zustand, Schritt (0 = steht) */
    short    hurt;                /* Aufblitzen */
    short    spawnT;              /* Koenigin: Brut, Moench: Sprung */
    short    special;             /* Kobold: Wurf, Moench: Dunkelheit */
    short    anim;
    short    lastHit;             /* wer zuletzt getroffen hat (fuer die Meldung) */
    short    hits;                /* Treffer seit dem letzten Sprung (Bergmoench) */
    short    phase;               /* Endgegner: 1 = zweite Phase hat begonnen   */
} Mon;
static Mon mons[MAXMON];
static int nMon;
static int boss = -1, bossFight, bossBar;

static void mon_place(Mon *m, int x, int y)
{
    monAt[m->y][m->x] = -1;
    m->x = (u_char)x; m->y = (u_char)y;
    monAt[y][x] = (signed char)(m - mons);
}

/* Breitensuche vom Trupp aus: Schritte bis zum Trupp (255 = unerreichbar) */
static u_char dist[CR_H][CR_W];
static int distDirty = 1;

static void dist_build(void)
{
    static u_char qx[CR_W * CR_H], qy[CR_W * CR_H];
    int x, y, h = 0, t = 0, d;
    for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) dist[y][x] = 255;
    dist[py][px] = 0;
    qx[t] = (u_char)px; qy[t] = (u_char)py; t++;
    while (h < t) {
        int cx = qx[h], cy = qy[h];
        h++;
        if (dist[cy][cx] >= 30) continue;
        for (d = 0; d < 4; d++) {
            int nx = cx + MDX[d], ny = cy + MDY[d];
            if (!in_map(nx, ny) || dist[ny][nx] != 255 || blocked(nx, ny)) continue;
            dist[ny][nx] = (u_char)(dist[cy][cx] + 1);
            qx[t] = (u_char)nx; qy[t] = (u_char)ny; t++;
        }
    }
    distDirty = 0;
}

/* freie Sichtlinie in gerader Linie (fuer Zwille, Kobolde, Rollen) */
static int line_clear(int x0, int y0, int d, int n, int *hx, int *hy)
{
    int i, x = x0, y = y0;
    for (i = 0; i < n; i++) {
        x += MDX[d]; y += MDY[d];
        if (blocked(x, y)) break;
        if (monAt[y][x] >= 0 || (x == px && y == py)) { *hx = x; *hy = y; return i + 1; }
    }
    *hx = x; *hy = y;
    return 0;
}

/* ================================================================== Bewegung des Trupps */

static void level_change(int to, int viaDir);
static void kumpel_talk(Obj *o);
static void note_open(int n);
static void rest_open(void);
static void drain_start(int w);
static void grate_set(int x, int y, int open);
static void dust(const VECTOR *p, int n, int spread);
static void sparks(const VECTOR *p, int n);
static void glow_at(const VECTOR *p, int size, int r, int g, int b, int life);

static void pick_up(Obj *o)
{
    static const char *const names[NIT] = { "", "OELKANNE: DIE LAMPE BRENNT WIEDER HELL",
        "DYNAMIT", "VERBAND", "BROT: ALLE ESSEN SICH SATT", "SCHLUESSEL", "SILBERSTUFE", "RIECHSALZ" };
    int i;
    o->state = 1;
    switch (o->sub) {
    case IT_OEL: oil += 500; if (oil > OIL_MAX) oil = OIL_MAX; sound_fx(&sndOil, 0x3000); break;
    case IT_BROT:
        for (i = 0; i < NPARTY; i++) if (alive(i)) { party[i].hp += 20; if (party[i].hp > party[i].maxhp) party[i].hp = party[i].maxhp; }
        sound_fx(&sndPickup, 0x3000);
        break;
    default: inv[o->sub]++; sound_fx(&sndPickup, 0x3000); break;
    }
    msg(names[o->sub]);
}

/* ein Feld weiter (in Richtung d) */
static void try_step(int d)
{
    int nx = px + MDX[d], ny = py + MDY[d];
    if (blocked(nx, ny) || monAt[ny][nx] >= 0) {
        if (!bumpT) {
            bumpT = 10;
            if (cell[ny][nx] == '~') msg2("DAS WASSER STEHT ZU HOCH.", "DIE PUMPE MUSS LAUFEN.");
            sound_fx(&sndStone, 0x1400);
        }
        return;
    }
    fromX = px; fromY = py;
    px = nx; py = ny;
    moveT = MOVE_T;
    distDirty = 1;
    sound_fx(&sndStep, 0x1c00 + rnd(0x800));
    seen[lvl][py][px] = 1;
}

static void turn(int by)
{
    yawFrom = camYaw;
    pdir = (pdir + by) & 3;
    yawTo = yawFrom + by * 1024;
    turnT = TURN_T;
}

/* Sicht: Fels und geschlossene Tueren halten den Blick auf (Gitter nicht) */
static int sight_blocked(int x, int y)
{
    int o;
    if (is_wall(x, y)) return 1;
    o = objAt[y][x];
    if (o < 0) return 0;
    switch (objs[o].type) {
    case OB_DOOR: case OB_WDOOR: case OB_LOCKED: return objs[o].anim < 2048;
    default: return 0;
    }
}

static int view_los(int x0, int y0, int x1, int y1)
{
    int dx = ABS(x1 - x0), dy = ABS(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    while (x0 != x1 || y0 != y1) {
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        if ((x0 != x1 || y0 != y1) && sight_blocked(x0, y0)) return 0;
    }
    return 1;
}

/* alles in Sichtweite (4 Felder) als gesehen markieren (fuer die Karte) */
static void reveal(void)
{
    int x, y;
    for (y = py - 4; y <= py + 4; y++)
        for (x = px - 4; x <= px + 4; x++)
            if (in_map(x, y) && !seen[lvl][y][x] && view_los(px, py, x, y)) seen[lvl][y][x] = 1;
}

/* ein angekommener Schritt: Gegenstaende aufheben, Trittplatte */
static void arrive(void)
{
    int o = objAt[py][px];
    reveal();
    if (o >= 0) {
        Obj *b = &objs[o];
        if (b->type == OB_ITEM && !b->state) pick_up(b);
    }
}

/* ---- Benutzen (X) ---- */

static void use_front(void)
{
    int fx = px + MDX[pdir], fy = py + MDY[pdir], o = in_map(fx, fy) ? objAt[fy][fx] : -1;
    if (cart_at(fx, fy)) {
        /* Hunt anschieben: rollt, bis etwas im Weg ist */
        Obj *c = &objs[cartObj];
        int nx = fx + MDX[pdir], ny = fy + MDY[pdir];
        if (cartT) return;
        if ((c->dir == 1) != (pdir == DE || pdir == DW) || blocked(nx, ny) || monAt[ny][nx] >= 0 ||
            style[ny][nx] != ST_RAILS) {
            msg("DER HUNT LAESST SICH SO NICHT SCHIEBEN.");
            return;
        }
        cartDir = pdir;
        cartFromX = fx; cartFromY = fy;
        c->x = (u_char)nx; c->y = (u_char)ny;
        cartT = 16;
        sound_fx(&sndCart, 0x3000);
        distDirty = 1;
        return;
    }
    if (o < 0) {
        if (in_map(fx, fy) && (cell[fy][fx] == 'x' || cell[fy][fx] == '$'))
            msg2(cell[fy][fx] == 'x' ? "BRUECHIGES GESTEIN." : "EIN SILBERGANG!", "JOST KANN ES AUFHAUEN (VIERECK).");
        return;
    }
    {
        Obj *b = &objs[o];
        switch (b->type) {
        case OB_LOCKED:
            if (b->state) break;
            if (inv[IT_SCHLUESSEL] <= 0) { msg2("VERSCHLOSSEN.", "WO IST DER SCHLUESSEL?"); sound_fx(&sndLever, 0x1800); break; }
            inv[IT_SCHLUESSEL]--;
            keysUsed++;
            msg("DER SCHLUESSEL PASST.");
            /* fall through - weiter wie eine Tuer */
        case OB_DOOR: case OB_WDOOR:
            if (!b->state) {
                b->state = 1;
                b->swing = (signed char)((pdir == DN || pdir == DW) ? -1 : 1);
                sound_fx(&sndDoor, 0x3000);
                distDirty = 1;
                if (b->type == OB_WDOOR) {
                    int i, j, any = 0;
                    for (j = -1; j <= 1; j++) for (i = -1; i <= 1; i++)
                        if (in_map(fx + i, fy + j) && gas[fy + j][fx + i]) any = 1;
                    if (any) msg2("FRISCHE WETTER ZIEHEN DURCH.", "DIE SCHLAGWETTER VERFLIEGEN.");
                }
            } else if (b->anim >= 4096) {
                b->state = 0;
                sound_fx(&sndDoor, 0x2400);
                distDirty = 1;
            }
            break;
        case OB_GRATE:
            msg2("EIN GITTER.", "IRGENDWO MUSS ES SICH HEBEN.");
            break;
        case OB_LEVER: case OB_PUMP:
            if (b->type == OB_PUMP && b->state) { msg("DIE PUMPE LAEUFT."); break; }
            b->state ^= 1;
            sound_fx(b->type == OB_PUMP ? &sndPump : &sndLever, 0x3000);
            if (b->link >= 0) {
                const CrLink *k = &L->links[b->link];
                if (b->type == OB_PUMP) {
                    if (water[k->ty][k->tx]) drain_start(water[k->ty][k->tx] - 1);
                    msg2("DIE PUMPE STAMPFT LOS.", "DAS WASSER SINKT.");
                } else grate_set(k->tx, k->ty, b->state);
            }
            break;
        case OB_CAGE: rest_open(); break;
        case OB_UP: level_change(lvl - 1, pdir); break;
        case OB_DOWN: level_change(lvl + 1, pdir); break;
        case OB_NOTE: note_open(b->sub); break;
        case OB_KUMPEL: if (!b->state) kumpel_talk(b); break;
        default: break;
        }
    }
}

/* Gitter heben oder senken */
static void grate_set(int x, int y, int open)
{
    int o = objAt[y][x];
    if (o < 0 || objs[o].type != OB_GRATE || objs[o].state == open) return;
    objs[o].state = (u_char)open;
    sound_fx(&sndGrate, 0x3000);
    distDirty = 1;
    if (open && ABS(x - px) + ABS(y - py) > 2) msg("IRGENDWO RASSELT EIN GITTER.");
}

/* Trittplatten: offen, solange der Hunt darauf steht oder der Trupp */
static void plates_update(void)
{
    int i;
    for (i = 0; i < nObj; i++) {
        Obj *o = &objs[i];
        int on;
        if (o->type != OB_PLATE || o->link < 0) continue;
        on = (cart_at(o->x, o->y) && !cartT) || (px == o->x && py == o->y && !moveT);
        if (on != o->state) {
            o->state = (u_char)on;
            sound_fx(&sndLever, 0x2000);
            grate_set(L->links[o->link].tx, L->links[o->link].ty, on);
        }
    }
}

/* Kumpel retten */
static void kumpel_talk(Obj *o)
{
    if (gas_near(o->x, o->y, 1)) {
        msg2("ER RINGT NACH LUFT.", "ER BRAUCHT FRISCHE WETTER!");
        return;
    }
    o->state = 1;
    o->timer = 0;
    o->dir = (u_char)(px > o->x ? DE : px < o->x ? DW : py > o->y ? DS : DN);   /* zum Trupp */
    rescued++;
    sound_fx(&sndGlueckauf, 0x3800);
    {
        static char line[24];
        sprintf(line, "KUMPEL GERETTET: %d/8", rescued);
        msg2("GLUECK AUF! ICH FIND DEN WEG.", line);
    }
}

/* ================================================================== Effekte */

/* Bilder in fx.png: 32 x 32 (Schein, Explosion, Staub, Schlagwetter, Irrlicht, Geisterlicht),
   dann 16 x 16 (Funke, Silberglanz, Steinsplitter, Tropfen) */
enum { FX_GLOW, FX_BOOM, FX_DUST, FX_VEIL, FX_WISP, FX_GHOST, FX_SPARK, FX_SILVER, FX_CHIP, FX_DROP };
typedef struct {
    VECTOR pos;
    short  vx, vy, vz, t, life, size;
    u_char kind, r, g, b, mode;
} Fx;
#define MAX_FX 56
static Fx fxs[MAX_FX];

static Fx *fx_new(int kind, const VECTOR *p, int life, int size)
{
    int i, best = 0;
    for (i = 0; i < MAX_FX; i++) {
        if (!fxs[i].life) { best = i; break; }
        if (fxs[i].t * 4 > fxs[best].t * 4) best = i;
    }
    {
        Fx *f = &fxs[best];
        f->pos = *p;
        f->vx = f->vy = f->vz = 0;
        f->t = 0; f->life = (short)life; f->size = (short)size;
        f->kind = (u_char)kind;
        f->r = f->g = f->b = 128;
        f->mode = 1;
        return f;
    }
}

static void dust(const VECTOR *p, int n, int spread)
{
    int i;
    for (i = 0; i < n; i++) {
        Fx *f = fx_new(FX_DUST, p, 40 + rnd(30), 50 + rnd(40));
        f->pos.vx += rnd(spread * 2 + 1) - spread;
        f->pos.vz += rnd(spread * 2 + 1) - spread;
        f->pos.vy += rnd(60) - 30;
        f->vx = (short)(rnd(5) - 2); f->vz = (short)(rnd(5) - 2); f->vy = (short)(-rnd(2));
        f->r = 70; f->g = 62; f->b = 52;
        f->mode = 1;
    }
}

static void sparks(const VECTOR *p, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        Fx *f = fx_new(FX_SPARK, p, 14 + rnd(10), 10);
        f->vx = (short)(rnd(13) - 6); f->vz = (short)(rnd(13) - 6); f->vy = (short)(-rnd(8));
        f->r = 200; f->g = 150; f->b = 80;
    }
}

static void chips(const VECTOR *p, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        Fx *f = fx_new(FX_CHIP, p, 20 + rnd(10), 9 + rnd(5));
        f->vx = (short)(rnd(11) - 5); f->vz = (short)(rnd(11) - 5); f->vy = (short)(-2 - rnd(6));
        f->r = 120; f->g = 110; f->b = 96;
        f->mode = 0;
    }
}

static void glow_at(const VECTOR *p, int size, int r, int g, int b, int life)
{
    Fx *f = fx_new(FX_GLOW, p, life, size);
    f->r = (u_char)r; f->g = (u_char)g; f->b = (u_char)b;
}

static void boom_at(const VECTOR *p, int size)
{
    Fx *f = fx_new(FX_BOOM, p, 26, size);
    f->r = 160; f->g = 130; f->b = 100;
    glow_at(p, size * 2, 120, 70, 30, 20);
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->pos.vx += f->vx;
        f->pos.vy += f->vy;
        f->pos.vz += f->vz;
        if (f->kind == FX_SPARK || f->kind == FX_CHIP || f->kind == FX_DROP || f->kind == FX_SILVER) {
            f->vy += 1;
            if (f->pos.vy > -4) { f->pos.vy = -4; f->vy = (short)(-f->vy / 3); f->vx /= 2; f->vz /= 2; }
        }
        if (++f->t >= f->life) f->life = 0;
    }
}

/* ================================================================== Kreaturen */

static void mon_new(int kind, int x, int y, int dir)
{
    Mon *m;
    if (nMon >= MAXMON) return;
    m = &mons[nMon];
    m->kind = (u_char)kind;
    m->state = MS_IDLE;
    m->x = m->fx = (u_char)x; m->y = m->fy = (u_char)y;
    m->dir = (u_char)dir;
    m->hp = kinds[kind].hp;
    m->t = m->moveT = m->hurt = m->spawnT = m->special = m->anim = 0;
    m->lastHit = 0;
    m->hits = m->phase = 0;
    monAt[y][x] = (signed char)nMon;
    if (kind == MK_QUEEN || kind == MK_MONK) boss = nMon;
    nMon++;
}

static void mons_build(void)
{
    int x, y;
    nMon = 0;
    boss = -1;
    bossFight = 0;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int k = -1;
            monAt[y][x] = -1;
            switch (L->rows[y][x]) {
            case 'r': k = MK_RAT; break;
            case 'a': k = MK_ISOPOD; break;
            case 'k': k = MK_KOBOLD; break;
            case 'i': k = MK_WISP; break;
            case 'A': k = MK_GHOST; break;
            case 'Q': k = MK_QUEEN; break;
            case 'X': k = MK_MONK; break;
            }
            if (k >= 0) mon_new(k, x, y, rnd(4));
        }
    /* zweiter Durchgang: monAt erst jetzt sicher leer gemacht */
    for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) monAt[y][x] = -1;
    for (x = 0; x < nMon; x++) monAt[mons[x].y][mons[x].x] = (signed char)x;
}

static int mon_alive(const Mon *m) { return m->state != MS_DYING && m->state != MS_DEAD; }

static int count_kind(int kind)
{
    int i, n = 0;
    for (i = 0; i < nMon; i++) if (mons[i].kind == kind && mon_alive(&mons[i])) n++;
    return n;
}

/* Kreatur von Feld zu Feld: Mitte in der Welt (mit Schritt) */
static void mon_pos(const Mon *m, VECTOR *p)
{
    const MonKind *k = &kinds[m->kind];
    int t = m->moveT ? 4096 - m->moveT * 4096 / k->speed : 4096;
    if (m->state == MS_ROLL) t = 4096 - m->moveT * 4096 / 6;
    p->vx = WX(m->fx) + (((WX(m->x) - WX(m->fx)) * t) >> 12);
    p->vz = WZ(m->fy) + (((WZ(m->y) - WZ(m->fy)) * t) >> 12);
    p->vy = 0;
}

static void explode(int x, int y, int big);
static void gas_ignite(int x, int y);
static void ending_start(void);
static void boss_defeated(Mon *m);

static void mon_kill(Mon *m)
{
    VECTOR p;
    mon_pos(m, &p);
    m->state = MS_DYING;
    m->t = 0;
    m->moveT = 0;
    m->fx = m->x; m->fy = m->y;
    switch (m->kind) {
    case MK_RAT: sound_fx(&sndRat, 0x2c00); break;
    case MK_ISOPOD: sound_fx(&sndIsopod, 0x2c00); break;
    case MK_KOBOLD: sound_fx(&sndKobold, 0x3000); break;
    case MK_GHOST: sound_fx(&sndGhost, 0x3000); p.vy = -120; glow_at(&p, 160, 60, 80, 110, 50); break;
    default: break;
    }
    distDirty = 1;
    if (m - mons == boss) boss_defeated(m);
}

/* Schaden an einer Kreatur (who: wer zugeschlagen hat, -1 = Explosion) */
static void mon_damage(Mon *m, int dmg, int who)
{
    VECTOR p;
    if (!mon_alive(m)) return;
    mon_pos(m, &p);
    if (m->kind == MK_WISP) {                 /* Irrlichter platzen bei jedem Treffer */
        m->hp = 0;
        m->state = MS_DEAD;
        monAt[m->y][m->x] = -1;
        explode(m->x, m->y, 0);
        return;
    }
    m->hp -= dmg;
    m->hurt = 12;
    m->lastHit = (short)who;
    m->hits++;
    p.vy = m->kind == MK_RAT ? -30 : -100;
    sparks(&p, 4);
    sound_fx(&sndHit, 0x3000);
    if (m->state == MS_IDLE) m->state = MS_CHASE;
    if (m->hp <= 0) { m->hp = 0; mon_kill(m); }
}

/* freie Felder um (x, y) im Abstand r (fuer Brut und Sprung) */
static int free_cell_near(int x, int y, int rmin, int rmax, int *ox, int *oy)
{
    int tries;
    for (tries = 0; tries < 40; tries++) {
        int nx = x + rnd(rmax * 2 + 1) - rmax, ny = y + rnd(rmax * 2 + 1) - rmax;
        int dd = ABS(nx - px) + ABS(ny - py);
        if (!in_map(nx, ny) || blocked(nx, ny) || monAt[ny][nx] >= 0 || (nx == px && ny == py)) continue;
        if (ABS(nx - x) + ABS(ny - y) < rmin || dd < 2) continue;
        if (dist[ny][nx] == 255) continue;
        *ox = nx; *oy = ny;
        return 1;
    }
    return 0;
}

/* ---- Wuerfe: Steine der Zwille und der Kobolde, Dynamit ---- */

enum { SH_STONE, SH_ROCK, SH_DYN };
typedef struct {
    short active, kind, x, y, dir, t, n, fuse;
} Shot;
#define MAX_SHOTS 8
static Shot shots[MAX_SHOTS];

static void shot_new(int kind, int x, int y, int dir)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (s->active) continue;
        s->active = 1; s->kind = (short)kind;
        s->x = (short)x; s->y = (short)y;
        s->dir = (short)dir; s->t = 0; s->n = 0; s->fuse = 0;
        return;
    }
}

/* Stueck des Wurfs in der Welt: unterwegs von (x, y) zum naechsten Feld */
static void shot_pos(const Shot *s, VECTOR *p)
{
    int per = s->kind == SH_DYN ? 12 : 4, t = (s->t * 4096) / per, a;
    if (s->kind == SH_DYN && s->fuse) {
        p->vx = WX(s->x); p->vz = WZ(s->y); p->vy = -8;
        return;
    }
    p->vx = WX(s->x) + MDX[s->dir] * ((T * t) >> 12);
    p->vz = WZ(s->y) - MDY[s->dir] * ((T * t) >> 12);
    if (s->kind == SH_DYN) {
        a = ((s->n * per + s->t) * 4096) / (2 * per);           /* Bogen ueber zwei Felder */
        p->vy = -120 - ((gfx_sin(a / 2) * 90) >> 12) + ((a * 110) >> 12);
    } else p->vy = s->kind == SH_ROCK ? -110 : -128;
}

static void shots_update(void)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        int per, nx, ny;
        VECTOR p;
        if (!s->active) continue;
        if (s->kind == SH_DYN && s->fuse) {               /* liegt und brennt */
            shot_pos(s, &p);
            if ((frame & 3) == 0) { Fx *f = fx_new(FX_SPARK, &p, 10, 8); f->vy = -3; f->vx = (short)(rnd(5) - 2); f->r = 230; f->g = 170; f->b = 70; }
            if (--s->fuse == 0) { s->active = 0; explode(s->x, s->y, 1); }
            continue;
        }
        per = s->kind == SH_DYN ? 12 : 4;
        nx = s->x + MDX[s->dir]; ny = s->y + MDY[s->dir];
        if (s->t == 0) {                                   /* Beginn eines Feldes: frei? */
            if (s->kind == SH_DYN) {
                if (s->n >= 2 || blocked(nx, ny) || (s->n > 0 && monAt[s->y][s->x] >= 0)) {
                    s->fuse = 90;                          /* liegen geblieben (oder vor die Fuesse) */
                    sound_fx(&sndFuse, 0x2c00);
                    continue;
                }
            } else if (blocked(nx, ny) || s->n >= 6) {
                s->active = 0;
                p.vx = WX(s->x) + MDX[s->dir] * 120; p.vz = WZ(s->y) - MDY[s->dir] * 120; p.vy = -120;
                chips(&p, 3);
                sound_fx(&sndStone, 0x2000);
                continue;
            }
        }
        if (++s->t < per) continue;
        s->t = 0;
        s->x = (short)nx; s->y = (short)ny;
        s->n++;
        if (s->kind == SH_STONE && monAt[ny][nx] >= 0) {
            s->active = 0;
            mon_damage(&mons[monAt[ny][nx]], 8 + rnd(5), P_RIEKE);
        } else if (s->kind == SH_ROCK && nx == px && ny == py) {
            s->active = 0;
            party_hit(kinds[MK_KOBOLD].dmgMin + rnd(kinds[MK_KOBOLD].dmgMax - kinds[MK_KOBOLD].dmgMin + 1), s->dir == ((pdir + 2) & 3));
        }
    }
}

/* ---- Explosionen und Schlagwetter ---- */

static u_char fire[CR_H][CR_W];          /* brennende Schlagwetter: Verzoegerung */
static int    rebuildT;                   /* Stollen neu bauen (aufgehauen, gesprengt) */

static void explode(int x, int y, int big)
{
    int i, j, r = big ? 1 : 0, hitParty = 0, ignite = 0;
    VECTOR p;
    p.vx = WX(x); p.vz = WZ(y); p.vy = -90;
    boom_at(&p, big ? 150 : 90);
    dust(&p, big ? 6 : 2, 90);
    sound_fx(&sndBoom, big ? 0x3fff : 0x2c00);
    shake(big ? 24 : 12, big ? 9 : 4);
    flash(big ? 10 : 6, 140, 90, 40);
    for (j = -1; j <= 1; j++)
        for (i = -1; i <= 1; i++) {
            int cx = x + i, cy = y + j;
            if (!in_map(cx, cy)) continue;
            if (gas[cy][cx]) ignite = 1;
            if (ABS(i) > r || ABS(j) > r) {
                if (!big && cx == px && cy == py && ABS(i) + ABS(j) == 1) hitParty = 1;
                continue;
            }
            if (cx == px && cy == py) hitParty = 1;
            if (monAt[cy][cx] >= 0) mon_damage(&mons[monAt[cy][cx]], big ? 60 : 20, -1);
            if (big && cell[cy][cx] == 'x') {
                cell[cy][cx] = ',';
                p.vx = WX(cx); p.vz = WZ(cy);
                dust(&p, 4, 100);
                rebuildT = 2;
                distDirty = 1;
                sound_fx(&sndCollapse, 0x3800);
            }
        }
    if (hitParty) party_hit_all(20);
    if (ignite) {
        for (j = -1; j <= 1; j++)
            for (i = -1; i <= 1; i++)
                if (in_map(x + i, y + j) && gas[y + j][x + i]) { gas_ignite(x + i, y + j); return; }
    }
}

/* Schlagwetter brennen ab: der ganze zusammenhaengende Bereich, von (x, y) aus */
static void gas_ignite(int x, int y)
{
    static u_char qx[CR_W * CR_H], qy[CR_W * CR_H], dd[CR_W * CR_H];
    int h = 0, t = 0, d, near = 0;
    if (!gas[y][x]) return;
    qx[0] = (u_char)x; qy[0] = (u_char)y; dd[0] = 0; t = 1;
    gas[y][x] = 0;
    while (h < t) {
        int cx = qx[h], cy = qy[h], k = dd[h];
        h++;
        fire[cy][cx] = (u_char)(1 + k * 3);
        if (ABS(cx - px) <= 1 && ABS(cy - py) <= 1 && ABS(cx - px) + ABS(cy - py) <= 1) near = 1;
        if (monAt[cy][cx] >= 0) mon_damage(&mons[monAt[cy][cx]], 40, -1);
        for (d = 0; d < 4; d++) {
            int nx = cx + MDX[d], ny = cy + MDY[d];
            if (!in_map(nx, ny) || !gas[ny][nx]) continue;
            gas[ny][nx] = 0;
            qx[t] = (u_char)nx; qy[t] = (u_char)ny; dd[t] = (u_char)(k + 1); t++;
        }
    }
    sound_fx(&sndGas, 0x3fff);
    shake(40, 8);
    flash(14, 160, 110, 50);
    if (near) {
        party_hit_all(30);
        msg2("DIE SCHLAGWETTER BRENNEN AB!", "ZU NAH DRAN.");
    } else msg2("DIE SCHLAGWETTER BRENNEN AB!", "DIE STRECKE IST FREI.");
}

/* Schlagwetter sieht man kaum: ab und zu ein blasser Schleier ueber einem Feld in der Naehe */
static void gas_veil(void)
{
    int x = px + rnd(9) - 4, y = py + rnd(9) - 4;
    VECTOR p;
    Fx *f;
    if ((frame & 7) || !in_map(x, y) || !gas[y][x]) return;
    p.vx = WX(x) + rnd(160) - 80; p.vz = WZ(y) + rnd(160) - 80; p.vy = -60 - rnd(120);
    f = fx_new(FX_VEIL, &p, 70, 130);
    f->r = 18; f->g = 26; f->b = 14;
    f->vx = (short)(rnd(3) - 1); f->vz = (short)(rnd(3) - 1);
}

static void fire_update(void)
{
    int x, y;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            if (!fire[y][x]) continue;
            if (--fire[y][x] == 0) {
                VECTOR p;
                Fx *f;
                p.vx = WX(x) + rnd(80) - 40; p.vz = WZ(y) + rnd(80) - 40; p.vy = -60 - rnd(120);
                f = fx_new(FX_BOOM, &p, 30, 120 + rnd(40));
                f->r = 120; f->g = 120; f->b = 150;
                f = fx_new(FX_VEIL, &p, 40, 150);
                f->r = 90; f->g = 60; f->b = 30; f->vy = -2;
            }
        }
}

/* Wettertueren: eine offene Tuer drueckt frische Wetter in die Strecke. Alle 16 Bilder wird das
   Schlagwetter-Feld frei, das dem Durchgang am naechsten liegt (Breitensuche bis 8 Felder) */
static void wetter_update(void)
{
    static u_char qx[CR_W * CR_H], qy[CR_W * CR_H], dd[CR_W * CR_H], vis[CR_H][CR_W];
    int i, x, y;
    if (frame & 15) return;
    for (i = 0; i < nObj; i++) {
        Obj *o = &objs[i];
        int h = 0, t = 0, k;
        if (o->type != OB_WDOOR || !o->state) continue;
        for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) vis[y][x] = 0;
        qx[0] = o->x; qy[0] = o->y; dd[0] = 0; t = 1; vis[o->y][o->x] = 1;
        while (h < t) {
            int cx = qx[h], cy = qy[h], cd = dd[h];
            h++;
            if (gas[cy][cx]) {
                VECTOR p;
                Fx *f;
                gas[cy][cx] = 0;
                p.vx = WX(cx); p.vz = WZ(cy); p.vy = -140;
                f = fx_new(FX_VEIL, &p, 50, 140);
                f->r = 30; f->g = 50; f->b = 40; f->vy = -1;
                break;
            }
            if (cd >= 8) continue;
            for (k = 0; k < 4; k++) {
                int nx = cx + MDX[k], ny = cy + MDY[k];
                if (!in_map(nx, ny) || vis[ny][nx] || is_wall(nx, ny)) continue;
                vis[ny][nx] = 1;
                qx[t] = (u_char)nx; qy[t] = (u_char)ny; dd[t] = (u_char)(cd + 1); t++;
            }
        }
    }
}

/* ---- Wasser abpumpen ---- */

static void drain_start(int w)
{
    if (w < 0 || w >= nWater || waters[w].draining) return;
    waters[w].draining = 1;
}

static void water_update(void)
{
    int w, x, y;
    for (w = 0; w < nWater; w++) {
        Water *wa = &waters[w];
        if (!wa->draining || wa->drop >= 70) continue;
        if ((frame & 3) == 0) wa->drop++;
        if (wa->drop >= 70) {
            for (y = 0; y < CR_H; y++)
                for (x = 0; x < CR_W; x++)
                    if (water[y][x] == w + 1) { cell[y][x] = 'w'; water[y][x] = 0; }
            distDirty = 1;
            msg("DIE STRECKE IST WIEDER TROCKEN.");
        }
    }
}

/* ---- Kreaturen: Verhalten ---- */

static int adjacent(int x, int y) { return ABS(x - px) + ABS(y - py) == 1; }

static int dir_to(int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0;
    if (ABS(dx) >= ABS(dy)) return dx > 0 ? DE : DW;
    return dy > 0 ? DS : DN;
}

static void mon_step_towards(Mon *m)
{
    int d, best = -1, bd = dist[m->y][m->x], k = rnd(4);
    for (d = 0; d < 4; d++) {
        int dd = (d + k) & 3, nx = m->x + MDX[dd], ny = m->y + MDY[dd];
        if (!in_map(nx, ny) || blocked(nx, ny) || monAt[ny][nx] >= 0 || (nx == px && ny == py)) continue;
        if (m->kind == MK_KOBOLD && dist[ny][nx] < 2) continue;           /* haelt Abstand */
        if (dist[ny][nx] < bd) { bd = dist[ny][nx]; best = dd; }
    }
    if (best < 0) return;
    m->fx = m->x; m->fy = m->y;
    mon_place(m, m->x + MDX[best], m->y + MDY[best]);
    m->dir = (u_char)best;
    m->moveT = kinds[m->kind].speed;
}

static void boss_spawn(Mon *m, int kind, int n)
{
    int i, x, y;
    for (i = 0; i < n; i++)
        if (free_cell_near(m->x, m->y, 1, 2, &x, &y)) {
            VECTOR p;
            mon_new(kind, x, y, dir_to(x, y, px, py));
            mons[nMon - 1].state = MS_CHASE;
            p.vx = WX(x); p.vz = WZ(y); p.vy = -60;
            dust(&p, 3, 60);
        }
}

static void mon_update(Mon *m)
{
    const MonKind *k = &kinds[m->kind];
    int idx = (int)(m - mons), aligned, d, n, hx, hy;
    if (m->hurt) m->hurt--;
    m->anim++;
    if (m->moveT) m->moveT--;
    switch (m->state) {
    case MS_DEAD: return;
    case MS_DYING:
        if (++m->t > 40) { m->state = MS_DEAD; monAt[m->y][m->x] = -1; }
        return;
    case MS_IDLE:
        if ((frame + idx) & 7) return;
        if (dist[m->y][m->x] <= k->sight && view_los(m->x, m->y, px, py)) {
            m->state = MS_CHASE;
            m->t = 0;
            if (m->kind == MK_RAT) sound_fx(&sndRat, 0x2000);
            else if (m->kind == MK_KOBOLD) sound_fx(&sndKobold, 0x2400);
            else if (m->kind == MK_WISP) sound_fx(&sndWisp, 0x2400);
            else if (m->kind == MK_GHOST) sound_fx(&sndGhost, 0x2400);
        }
        return;
    case MS_CHASE:
        if (m->moveT) return;
        if (dist[m->y][m->x] > 24 && idx != boss) { m->state = MS_IDLE; return; }
        /* Endgegner: Brut, Sprung, Dunkelheit */
        if (m->kind == MK_QUEEN && ++m->spawnT > 600) {
            m->spawnT = 0;
            if (count_kind(MK_ISOPOD) < 3) { boss_spawn(m, MK_ISOPOD, 1); sound_fx(&sndQueen, 0x3000); }
        }
        if (m->kind == MK_MONK) {
            int phase2 = m->hp * 2 < k->hp;
            if (phase2 && !m->phase) {                    /* zweite Phase: die Alten kommen */
                m->phase = 1;
                m->anim = 0;
                boss_spawn(m, MK_GHOST, 2);
                msg2("DER BERGMOENCH RUFT DIE ALTEN.", "DIE BARTE HILFT GEGEN SIE.");
            }
            if ((++m->spawnT > (phase2 ? 300 : 420) && !adjacent(m->x, m->y)) || m->hits >= 5) {
                int nx, ny;
                m->spawnT = 0;
                m->hits = 0;
                if (free_cell_near(px, py, 0, 4, &nx, &ny)) {
                    VECTOR p;
                    mon_pos(m, &p); p.vy = -120; dust(&p, 5, 80);
                    mon_place(m, nx, ny);
                    m->fx = m->x; m->fy = m->y;
                    m->dir = (u_char)dir_to(nx, ny, px, py);
                    p.vx = WX(nx); p.vz = WZ(ny); dust(&p, 5, 80);
                    sound_fx(&sndMonk, 0x3000);
                    distDirty = 1;
                    return;
                }
            }
            if (++m->special > 600) {
                m->special = 0;
                darkT = 360;
                msg2("DIE LAMPE WIRD GANZ KLEIN.", "ER NIMMT DAS LICHT.");
                sound_fx(&sndMonk, 0x3800);
            }
            if (phase2 && m->anim % 900 == 899 && count_kind(MK_GHOST) < 3) boss_spawn(m, MK_GHOST, 2);
        }
        if (adjacent(m->x, m->y)) {
            m->dir = (u_char)dir_to(m->x, m->y, px, py);
            m->state = MS_WIND;
            m->t = 0;
            m->special = m->kind == MK_MONK ? m->special : 0;
            if (m->kind == MK_WISP) sound_fx(&sndWisp, 0x3000);
            return;
        }
        /* in gerader Linie: Kobold wirft, die Koenigin rollt */
        aligned = (m->x == px || m->y == py);
        if (aligned && (m->kind == MK_KOBOLD || m->kind == MK_QUEEN)) {
            d = dir_to(m->x, m->y, px, py);
            n = line_clear(m->x, m->y, d, m->kind == MK_KOBOLD ? 5 : 6, &hx, &hy);
            if (n >= 2 && hx == px && hy == py && rnd(3) == 0) {
                m->dir = (u_char)d;
                m->state = m->kind == MK_KOBOLD ? MS_WIND : MS_ROLL;
                m->t = 0;
                m->spawnT = m->kind == MK_KOBOLD ? m->spawnT : m->spawnT;
                if (m->kind == MK_QUEEN) { m->special = 1; sound_fx(&sndQueen, 0x3800); }
                else m->special = 1;
                return;
            }
        }
        if (dist[m->y][m->x] < 255) mon_step_towards(m);
        return;
    case MS_WIND:
        if (++m->t < k->wind) return;
        if (m->kind == MK_KOBOLD && m->special) {            /* Wurf */
            m->special = 0;
            shot_new(SH_ROCK, m->x, m->y, m->dir);
            sound_fx(&sndSling, 0x2000);
        } else if (m->kind == MK_WISP) {
            m->hp = 0;
            m->state = MS_DEAD;
            monAt[m->y][m->x] = -1;
            explode(m->x, m->y, 0);
            return;
        } else if (adjacent(m->x, m->y)) {
            int front = (m->x == px + MDX[pdir] && m->y == py + MDY[pdir]);
            party_hit(k->dmgMin + rnd(k->dmgMax - k->dmgMin + 1), front);
            if (m->kind == MK_GHOST) {
                oil -= 80;
                if (oil < 0) oil = 0;
                msg("DER ALTE SAUGT AN DER FLAMME.");
            }
            switch (m->kind) {
            case MK_RAT: sound_fx(&sndRat, 0x2800); break;
            case MK_ISOPOD: sound_fx(&sndIsopod, 0x2800); break;
            case MK_KOBOLD: sound_fx(&sndKobold, 0x2800); break;
            case MK_GHOST: sound_fx(&sndGhost, 0x2800); break;
            case MK_QUEEN: sound_fx(&sndQueen, 0x3000); break;
            case MK_MONK: sound_fx(&sndMonk, 0x3000); break;
            }
        }
        m->state = MS_REST;
        m->t = 0;
        return;
    case MS_ROLL:
        /* Koenigin: eingerollt warten, dann die Linie entlang rollen */
        if (m->special) {
            if (++m->t < 50) return;
            m->special = 0;
            m->t = 0;
        }
        if (m->moveT) return;
        {
            int nx = m->x + MDX[m->dir], ny = m->y + MDY[m->dir];
            if (nx == px && ny == py) {
                party_hit_all(14);
                shake(20, 8);
                sound_fx(&sndCollapse, 0x3000);
                m->state = MS_REST; m->t = 0;
                return;
            }
            if (blocked(nx, ny) || monAt[ny][nx] >= 0) {
                VECTOR p;
                p.vx = WX(m->x); p.vz = WZ(m->y); p.vy = -60;
                dust(&p, 4, 100);
                shake(10, 4);
                m->state = MS_REST; m->t = 0;
                return;
            }
            m->fx = m->x; m->fy = m->y;
            mon_place(m, nx, ny);
            m->moveT = 6;
            distDirty = 1;
        }
        return;
    case MS_REST:
        if (++m->t >= k->rest) { m->state = MS_CHASE; m->t = 0; }
        return;
    }
}

static void mons_update(void)
{
    int i;
    if (distDirty) dist_build();
    for (i = 0; i < nMon; i++) mon_update(&mons[i]);
    if (boss >= 0) {
        Mon *b = &mons[boss];
        if (!bossFight && b->state != MS_IDLE && mon_alive(b)) {
            bossFight = 1;
            music_play(&trackBoss, 1);
        }
        if (bossFight && bossBar < 4096) bossBar += 64;
    }
}

/* ================================================================== Aktionen des Trupps */

static int crackX = -1, crackY, crackN;

static void act_impact(int who)
{
    int fx = px + MDX[pdir], fy = py + MDY[pdir];
    VECTOR p;
    p.vx = (WX(px) + WX(fx)) / 2; p.vz = (WZ(py) + WZ(fy)) / 2; p.vy = -120;
    if (!in_map(fx, fy)) return;
    if (monAt[fy][fx] >= 0) {
        Mon *m = &mons[monAt[fy][fx]];
        int dmg = who == P_JOST ? 14 + rnd(7) : 9 + rnd(5);
        if (who == P_ANSELM && m->kind == MK_GHOST) dmg *= 2;
        if (who == P_ANSELM && m->kind == MK_MONK) dmg = dmg * 3 / 2;
        mon_damage(m, dmg, who);
        return;
    }
    if (who == P_JOST && (cell[fy][fx] == 'x' || cell[fy][fx] == '$')) {
        p.vx = WX(px) + MDX[pdir] * 120; p.vz = WZ(py) - MDY[pdir] * 120;
        chips(&p, 5);
        sparks(&p, 2);
        sound_fx(&sndPick, 0x3400);
        shake(4, 2);
        if (crackX != fx || crackY != fy) { crackX = fx; crackY = fy; crackN = 0; }
        if (++crackN >= 3) {
            crackX = -1;
            if (cell[fy][fx] == 'x') {
                cell[fy][fx] = ',';
                msg("DER FELS BRICHT.");
                sound_fx(&sndCollapse, 0x3800);
                distDirty = 1;
            } else {
                Fx *f;
                cell[fy][fx] = '#';
                inv[IT_SILBER]++;
                f = fx_new(FX_SILVER, &p, 30, 16);
                f->vy = -4;
                msg("SILBER! DER GANG IST ABGEBAUT.");
                sound_fx(&sndPickup, 0x3000);
            }
            p.vy = -100;
            dust(&p, 5, 90);
            rebuildT = 2;
        }
        return;
    }
    if (blocked(fx, fy)) {
        p.vx = WX(px) + MDX[pdir] * 120; p.vz = WZ(py) - MDY[pdir] * 120;
        sparks(&p, 2);
        sound_fx(&sndStone, 0x2000);
    }
}

static void member_act(int who)
{
    Member *m = &party[who];
    if (!alive(who) || m->cd) return;
    m->cd = m->cdMax;
    m->act = 1;
    switch (who) {
    case P_JOST: sound_fx(&sndAxe, 0x2400); break;
    case P_RIEKE: sound_fx(&sndSling, 0x2c00); shot_new(SH_STONE, px, py, pdir); break;
    case P_ANSELM: sound_fx(&sndAxe, 0x2000); break;
    }
}

static void throw_dynamite(void)
{
    Member *m = &party[P_RIEKE];
    if (!alive(P_RIEKE)) { msg("RIEKE IST BEWUSSTLOS."); return; }
    if (m->cd) return;
    if (inv[IT_DYNAMIT] <= 0) { msg("KEIN DYNAMIT MEHR."); return; }
    if (blocked(px + MDX[pdir], py + MDY[pdir])) { msg("ZU NAH AM FELS."); return; }
    inv[IT_DYNAMIT]--;
    m->cd = 120;
    m->act = 1;
    shot_new(SH_DYN, px, py, pdir);
    sound_fx(&sndFuse, 0x3000);
}

/* Anselm: Riechsalz fuer Bewusstlose, sonst Verband fuer den, dem es am schlechtesten geht */
static void anselm_care(void)
{
    Member *a = &party[P_ANSELM];
    int i, best = -1;
    if (!alive(P_ANSELM)) { msg("ANSELM IST BEWUSSTLOS."); return; }
    if (a->cd) return;
    for (i = 0; i < NPARTY; i++) if (!alive(i)) best = i;
    if (best >= 0) {
        if (inv[IT_SALZ] <= 0) { msg2("KEIN RIECHSALZ.", "IM KORB KOMMEN ALLE ZU SICH."); return; }
        inv[IT_SALZ]--;
        party[best].hp = party[best].maxhp * 3 / 10;
        a->cd = 90;
        sound_fx(&sndBandage, 0x3000);
        msg2(party[best].name, "KOMMT WIEDER ZU SICH.");
        return;
    }
    for (i = 0; i < NPARTY; i++)
        if (party[i].hp < party[i].maxhp && (best < 0 || party[i].hp * 100 / party[i].maxhp < party[best].hp * 100 / party[best].maxhp)) best = i;
    if (best < 0) { msg("ALLE SIND HEIL."); return; }
    if (inv[IT_VERBAND] <= 0) { msg("KEIN VERBAND MEHR."); return; }
    inv[IT_VERBAND]--;
    party[best].hp += 30;
    if (party[best].hp > party[best].maxhp) party[best].hp = party[best].maxhp;
    a->cd = 90;
    sound_fx(&sndBandage, 0x3000);
    msg2("ANSELM VERBINDET", party[best].name);
}

static void party_update(void)
{
    int i;
    for (i = 0; i < NPARTY; i++) {
        Member *m = &party[i];
        if (m->cd) m->cd--;
        if (m->hurt) m->hurt--;
        if (m->act) {
            m->act++;
            if (m->act == 10 && (i == P_JOST || i == P_ANSELM)) act_impact(i);
            if (m->act > 26) m->act = 0;
        }
    }
}

/* ================================================================== Modelle und Figuren */

enum { PR_VERSCHLAG, PR_TUER, PR_WETTERTUER, PR_SCHLOSS, PR_GITTER, PR_HEBEL, PR_HEBELARM, PR_PUMPE,
       PR_HUNT, PR_FAHRT_AB, PR_FAHRT_AUF, PR_KORB, PR_TAFEL, PR_LAMPE, PR_KRISTALL, PR_PLATTE,
       PR_STANGE, PR_STEIN, NPR };
static Mesh meshProp[NPR], meshItem[NIT], meshMon[NMK], meshKumpel, meshTool[NPARTY];

/* Bones der Figuren (Reihenfolge wie in den OBJ-Dateien, siehe models.js) */
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, NB };
enum { R_BODY, R_HEAD, R_TAIL, NB_RAT };
enum { I_MID, I_FRONT, I_HEAD, I_BACK, I_TAIL, NB_ISO };

#if ASSET_KUMPEL_BONES != 11 || ASSET_KOBOLD_BONES != 11 || ASSET_ALTER_BONES != 11 || \
    ASSET_MOENCH_BONES != 11 || ASSET_RATTE_BONES != 3 || ASSET_ASSEL_BONES != 5 || ASSET_KOENIGIN_BONES != 5
#error "Die Figuren brauchen die Bones in der Reihenfolge von enum B_..., R_... und I_..."
#endif

/* Gelenkpunkte in der Ruhepose (1 m = 100, y nach oben negativ, vorne = +z) */
static const SkelBone kumpelBones[NB] = {          /* auch der Alte */
    { -1, { 0, -86, 0, 0 } }, { B_HIPS, { 0, -96, 0, 0 } }, { B_TORSO, { 0, -142, 0, 0 } },
    { B_TORSO, { -21, -134, 0, 0 } }, { B_UARM_L, { -21, -108, 0, 0 } }, { B_TORSO, { 21, -134, 0, 0 } }, { B_UARM_R, { 21, -108, 0, 0 } },
    { B_HIPS, { -10, -86, 0, 0 } }, { B_THIGH_L, { -10, -46, 0, 0 } }, { B_HIPS, { 10, -86, 0, 0 } }, { B_THIGH_R, { 10, -46, 0, 0 } },
};
static const SkelBone koboldBones[NB] = {
    { -1, { 0, -53, 0, 0 } }, { B_HIPS, { 0, -60, 0, 0 } }, { B_TORSO, { 0, -84, 0, 0 } },
    { B_TORSO, { -13, -83, 0, 0 } }, { B_UARM_L, { -13, -67, 0, 0 } }, { B_TORSO, { 13, -83, 0, 0 } }, { B_UARM_R, { 13, -67, 0, 0 } },
    { B_HIPS, { -6, -53, 0, 0 } }, { B_THIGH_L, { -6, -29, 0, 0 } }, { B_HIPS, { 6, -53, 0, 0 } }, { B_THIGH_R, { 6, -29, 0, 0 } },
};
static const SkelBone moenchBones[NB] = {
    { -1, { 0, -119, 0, 0 } }, { B_HIPS, { 0, -132, 0, 0 } }, { B_TORSO, { 0, -196, 0, 0 } },
    { B_TORSO, { -29, -185, 0, 0 } }, { B_UARM_L, { -29, -149, 0, 0 } }, { B_TORSO, { 29, -185, 0, 0 } }, { B_UARM_R, { 29, -149, 0, 0 } },
    { B_HIPS, { -13, -119, 0, 0 } }, { B_THIGH_L, { -13, -63, 0, 0 } }, { B_HIPS, { 13, -119, 0, 0 } }, { B_THIGH_R, { 13, -63, 0, 0 } },
};
static const SkelBone ratBones[NB_RAT] = {
    { -1, { 0, -14, -2, 0 } }, { R_BODY, { 0, -15, 18, 0 } }, { R_BODY, { 0, -13, -24, 0 } },
};
static const SkelBone asselBones[NB_ISO] = {
    { -1, { 0, -22, 0, 0 } }, { I_MID, { 0, -22, 13, 0 } }, { I_FRONT, { 0, -20, 40, 0 } },
    { I_MID, { 0, -22, -14, 0 } }, { I_BACK, { 0, -20, -40, 0 } },
};
static const SkelBone koeniginBones[NB_ISO] = {
    { -1, { 0, -42, 0, 0 } }, { I_MID, { 0, -42, 25, 0 } }, { I_FRONT, { 0, -38, 76, 0 } },
    { I_MID, { 0, -42, -27, 0 } }, { I_BACK, { 0, -38, -76, 0 } },
};
static Skeleton skMon[NMK], skKumpel;

/* Menschen: Gehen, Ausholen, Zuschlagen (Winkel in Grad, siehe DEG) */
static void pose_human(SVECTOR *r, int walk, int wind, int strike, int sway)
{
    int s = gfx_sin(walk), i;
    for (i = 0; i < NB; i++) r[i].vx = r[i].vy = r[i].vz = 0;
    r[B_TORSO].vx = (short)DEG(-6);
    r[B_UARM_L].vx = (short)(DEG(14) - (s * DEG(22) >> 12)); r[B_UARM_L].vz = (short)DEG(8);
    r[B_LARM_L].vx = (short)DEG(24);
    r[B_UARM_R].vx = (short)(DEG(14) + (s * DEG(22) >> 12)); r[B_UARM_R].vz = (short)DEG(-8);
    r[B_LARM_R].vx = (short)DEG(24);
    r[B_THIGH_L].vx = (short)(s * DEG(26) >> 12);
    r[B_SHIN_L].vx = (short)(-DEG(8) - (ABS(s) * DEG(26) >> 12));
    r[B_THIGH_R].vx = (short)(-s * DEG(26) >> 12);
    r[B_SHIN_R].vx = (short)(-DEG(8) - (ABS(s) * DEG(26) >> 12));
    r[B_HEAD].vy = (short)(gfx_sin(sway) * DEG(10) >> 12);
    if (wind) {                    /* rechter Arm hoch, Oberkoerper zurueck */
        r[B_UARM_R].vx = (short)(DEG(30) + wind * DEG(130) / 4096);
        r[B_LARM_R].vx = (short)DEG(30);
        r[B_TORSO].vx = (short)(DEG(-6) + wind * DEG(16) / 4096);
        r[B_UARM_L].vx = (short)(DEG(14) + wind * DEG(40) / 4096);
    }
    if (strike) {                  /* niederschlagen */
        r[B_UARM_R].vx = (short)(DEG(160) - strike * DEG(150) / 4096);
        r[B_LARM_R].vx = (short)DEG(10);
        r[B_TORSO].vx = (short)(DEG(10) - strike * DEG(36) / 4096);
    }
}

/* Haltung beim Sterben: zusammensacken */
static int pose_dying(SVECTOR *r, int t)
{
    int k = t > 30 ? 4096 : t * 4096 / 30;
    r[B_HIPS].vx = (short)(-k * DEG(70) / 4096);
    r[B_TORSO].vx = (short)(-k * DEG(20) / 4096);
    r[B_THIGH_L].vx = r[B_THIGH_R].vx = (short)(k * DEG(80) / 4096);
    r[B_SHIN_L].vx = r[B_SHIN_R].vx = (short)(-k * DEG(110) / 4096);
    return k * 60 / 4096;          /* so weit sinkt die Huefte */
}

/* Kumpel sitzt erschoepft am Stoss (state 0) oder steht und winkt (gerettet) */
static void pose_kumpel(SVECTOR *r, const Obj *o, int *drop)
{
    int i;
    for (i = 0; i < NB; i++) r[i].vx = r[i].vy = r[i].vz = 0;
    if (!o->state) {
        r[B_THIGH_L].vx = r[B_THIGH_R].vx = (short)DEG(84);
        r[B_THIGH_L].vz = (short)DEG(10); r[B_THIGH_R].vz = (short)DEG(-10);
        r[B_SHIN_L].vx = r[B_SHIN_R].vx = (short)DEG(-70);
        r[B_TORSO].vx = (short)(DEG(8) + (gfx_sin(frame * 40) * DEG(3) >> 12));   /* atmet schwer */
        r[B_HEAD].vx = (short)DEG(-24);
        r[B_UARM_L].vx = r[B_UARM_R].vx = (short)DEG(30);
        r[B_LARM_L].vx = r[B_LARM_R].vx = (short)DEG(50);
        *drop = 62;
    } else {
        r[B_UARM_R].vx = (short)DEG(150);
        r[B_UARM_R].vz = (short)(DEG(-20) + (gfx_sin(o->timer * 200) * DEG(24) >> 12));
        r[B_LARM_R].vx = (short)DEG(20);
        r[B_UARM_L].vx = (short)DEG(10);
        r[B_HEAD].vx = (short)DEG(10);
        *drop = o->timer < 20 ? 62 - o->timer * 3 : 0;
    }
}

/* ================================================================== Zeichnen: Welt */

static const SVECTOR rot0 = { 0, 0, 0, 0 };
static int fogNear, fogFar;

static void fog_update(void)
{
    int n = 300 + oil * 4 / 10, f = 1000 + oil * 12 / 10;
    if (darkT) {
        int k = darkT > 300 ? (360 - darkT) * 4096 / 60 : darkT < 60 ? darkT * 4096 / 60 : 4096;
        n -= (n - 140) * k >> 12;
        f -= (f - 520) * k >> 12;
    }
    f += (gfx_sin(frame * 37) * 24 >> 12) + (gfx_sin(frame * 91) * 14 >> 12);
    fogNear = n; fogFar = f;
    r3d_set_fog(n, f, 0, 0, 0);
    r3d_set_draw_distance(f + 160);
}

/* Abstand zur Kamera grob (fuer das Weglassen ferner Dinge) */
static int near_cam(long x, long z, int r)
{
    long dx = x - camEye.vx, dz = z - camEye.vz;
    long lim = fogFar + r;
    return ABS(dx) < lim && ABS(dz) < lim;
}

/* Billboard aus fx.png (Ausschnitt u, v, Groesse sz); mode 1 = additiv, 2 = abziehen, 0 = halb */
static void fx_quad(const VECTOR *pos, int size, int u, int v, int sz, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > fogFar + 200) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 220) w = 220;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > 184) return;
    if (z > fogNear) {                                   /* im Nebel dunkler (Nebel ist schwarz) */
        int k = (z - fogNear) * 4096 / (fogFar - fogNear + 1);
        if (k > 4096) k = 4096;
        r -= (r * k) >> 12; g -= (g * k) >> 12; b -= (b * k) >> 12;
    }
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u += texFx.u;
    v += texFx.v;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (texFx.tpage & ~0x60) | (mode << 5);
    p->clut = texFx.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

static void draw_prop(int pr, long x, long y, long z, int yaw)
{
    VECTOR p;
    SVECTOR r;
    p.vx = x; p.vy = y; p.vz = z;
    r.vx = 0; r.vy = (short)yaw; r.vz = 0;
    r3d_draw_mesh(&meshProp[pr], &p, &r);
}

/* Punkt (lx, lz) im Raum eines Dings mit Drehung yaw in die Welt */
static void local_to_world(long cx, long cz, int yaw, int lx, int lz, long *wx, long *wz)
{
    int s = gfx_sin(yaw), c = gfx_sin(yaw + 1024);
    *wx = cx + ((c * lx + s * lz) >> 12);
    *wz = cz + ((-s * lx + c * lz) >> 12);
}

/* Gitter: die Staebe stauchen sich unter der First zusammen statt hindurchzuragen */
static void draw_grate(const Obj *o, long cx, long cz)
{
    static SVECTOR gv[400];
    const Mesh *m = &meshProp[PR_GITTER];
    int i, lift = (o->anim * 236) >> 12, top = -ceil_h(o->x, o->y) + 4;
    MATRIX w;
    VECTOR p;
    SVECTOR r;
    if (m->nverts > 400) return;
    for (i = 0; i < m->nverts; i++) {
        gv[i] = m->verts[i];
        gv[i].vy = (short)(gv[i].vy - lift);
        if (gv[i].vy < top) gv[i].vy = (short)top;
    }
    p.vx = cx; p.vy = 0; p.vz = cz;
    r.vx = 0; r.vy = (short)(o->dir ? 1024 : 0); r.vz = 0;
    r3d_object_matrix(&w, &p, &r);
    r3d_draw_mesh_verts(m, gv, &w);
}

static void draw_object(Obj *o)
{
    long cx = WX(o->x), cz = WZ(o->y), wx, wz;
    int yaw = YAW(o->dir), hall = ceil_h(o->x, o->y) - 256;
    VECTOR p;
    SVECTOR r;
    if (!near_cam(cx, cz, 300)) return;
    switch (o->type) {
    case OB_DOOR: case OB_WDOOR: case OB_LOCKED: {
        int base = o->dir ? 1024 : 0, a = o->swing * ((o->anim * 1000) >> 12);
        draw_prop(PR_VERSCHLAG, cx, 0, cz, base);
        local_to_world(cx, cz, base, -62, 0, &wx, &wz);
        draw_prop(o->type == OB_WDOOR ? PR_WETTERTUER : PR_TUER, wx, 0, wz, (base + a) & 4095);
        if (o->type == OB_LOCKED && !o->state) {
            int k;
            for (k = -1; k <= 1; k += 2) {                 /* Schloss auf beiden Seiten */
                local_to_world(cx, cz, base, 46, k * 8, &wx, &wz);
                draw_prop(PR_SCHLOSS, wx, -100, wz, k < 0 ? base : base + 2048);
            }
        }
        break;
    }
    case OB_GRATE: draw_grate(o, cx, cz); break;
    case OB_LEVER:
        draw_prop(PR_HEBEL, cx, 0, cz, yaw);
        p.vx = cx; p.vy = -95; p.vz = cz;
        r.vx = (short)(-420 + ((o->anim * 840) >> 12)); r.vy = (short)yaw; r.vz = 0;
        r3d_draw_mesh(&meshProp[PR_HEBELARM], &p, &r);
        break;
    case OB_PLATE: draw_prop(PR_PLATTE, cx, o->state ? 3 : 0, cz, 0); break;
    case OB_PUMP:
        draw_prop(PR_PUMPE, cx, 0, cz, yaw);
        local_to_world(cx, cz, yaw, -44, -10, &wx, &wz);
        p.vx = wx; p.vy = -82; p.vz = wz;
        r.vx = (short)(o->state ? (gfx_sin(frame * 70) * 380 >> 12) : -380); r.vy = (short)yaw; r.vz = 0;
        r3d_draw_mesh(&meshProp[PR_HEBELARM], &p, &r);
        break;
    case OB_CART: {
        long x = cx, z = cz;
        if (cartT) {
            int t = 4096 - cartT * 4096 / 16;
            x = WX(cartFromX) + (((cx - WX(cartFromX)) * t) >> 12);
            z = WZ(cartFromY) + (((cz - WZ(cartFromY)) * t) >> 12);
        }
        draw_prop(PR_HUNT, x, 0, z, o->dir ? 1024 : 0);
        break;
    }
    case OB_CAGE: draw_prop(PR_KORB, cx, 0, cz, yaw); break;
    case OB_UP: draw_prop(PR_FAHRT_AUF, cx, 0, cz, yaw); break;
    case OB_DOWN: draw_prop(PR_FAHRT_AB, cx, 0, cz, yaw); break;
    case OB_NOTE: draw_prop(PR_TAFEL, cx - MDX[o->dir] * 70, 0, cz + MDY[o->dir] * 70, yaw); break;
    case OB_LAMP: draw_prop(PR_LAMPE, cx, -hall, cz, 0); break;
    case OB_CRYSTAL: {
        int d;
        long x = cx, z = cz;
        for (d = 0; d < 4; d++) if (is_wall(o->x + MDX[d], o->y + MDY[d])) { x += MDX[d] * 84; z -= MDY[d] * 84; break; }
        draw_prop(PR_KRISTALL, x, 0, z, o->x * 700);
        break;
    }
    case OB_KUMPEL: {
        int drop = 0;
        if (o->state && o->timer > 110) break;
        pose_kumpel(skKumpel.rot, o, &drop);
        p.vx = cx - MDX[o->dir] * 40; p.vy = drop; p.vz = cz + MDY[o->dir] * 40;
        r.vx = 0; r.vy = (short)yaw; r.vz = 0;
        skel_draw(&skKumpel, &p, &r);
        break;
    }
    case OB_ITEM:
        if (o->state) break;
        p.vx = cx; p.vy = -14 - (gfx_sin(frame * 60 + o->x * 300) * 6 >> 12); p.vz = cz;
        r.vx = 0; r.vy = (short)(frame * 20 + o->y * 500); r.vz = 0;
        r3d_draw_mesh(&meshItem[o->sub], &p, &r);
        break;
    }
}

static void draw_mon(Mon *m)
{
    const MonKind *k = &kinds[m->kind];
    Skeleton *sk = &skMon[m->kind];
    VECTOR p;
    SVECTOR r;
    int walk, wind = 0, strike = 0, drop = 0, i;
    if (m->state == MS_DEAD) return;
    mon_pos(m, &p);
    if (!near_cam(p.vx, p.vz, 300)) return;
    r.vx = 0; r.vy = (short)YAW(m->dir); r.vz = 0;
    walk = m->moveT ? (k->speed - m->moveT) * 4096 / k->speed * 2 : 0;
    if (m->state == MS_WIND) wind = m->t * 4096 / k->wind;
    if (m->state == MS_REST && m->t < 10) strike = m->t * 4096 / 10;
    if (m->hurt) { p.vx += rnd(9) - 4; p.vz += rnd(9) - 4; }
    switch (m->kind) {
    case MK_WISP: {
        int s = 60 + (gfx_sin(m->anim * 90) * 12 >> 12) + wind * 40 / 4096;
        p.vy = -110 + (gfx_sin(m->anim * 40) * 20 >> 12);
        r.vy = (short)(m->anim * 60);
        r3d_draw_mesh(&meshMon[MK_WISP], &p, &r);
        fx_quad(&p, s, 0, 32, 32, 90, 130, 170, 1, 20);
        return;
    }
    case MK_RAT:
        for (i = 0; i < NB_RAT; i++) sk->rot[i].vx = sk->rot[i].vy = sk->rot[i].vz = 0;
        sk->rot[R_TAIL].vy = (short)(gfx_sin(m->anim * 80) * DEG(25) >> 12);
        sk->rot[R_HEAD].vx = (short)(-(gfx_sin(walk * 2) * DEG(10) >> 12) - wind * DEG(30) / 4096 + strike * DEG(40) / 4096);
        if (m->state == MS_DYING) { r.vz = (short)(m->t > 20 ? 2048 : m->t * 100); drop = -10; }
        p.vy = drop;
        if (wind) { p.vx -= MDX[m->dir] * (wind * 30 >> 12); p.vz += MDY[m->dir] * (wind * 30 >> 12); }
        if (strike) { p.vx += MDX[m->dir] * 60; p.vz -= MDY[m->dir] * 60; }
        skel_draw(sk, &p, &r);
        return;
    case MK_ISOPOD: case MK_QUEEN: {
        int curl = 0, wig = gfx_sin(walk * 2 + m->anim * 20);
        for (i = 0; i < NB_ISO; i++) sk->rot[i].vx = sk->rot[i].vy = sk->rot[i].vz = 0;
        if (m->state == MS_ROLL || m->state == MS_DYING || (m->hurt && m->kind == MK_ISOPOD)) curl = 4096;
        if (m->state == MS_ROLL && m->special) curl = m->t * 4096 / 50 > 4096 ? 4096 : m->t * 4096 / 50;
        sk->rot[I_FRONT].vy = (short)(wig * DEG(8) >> 12);
        sk->rot[I_BACK].vy = (short)(-wig * DEG(8) >> 12);
        sk->rot[I_HEAD].vx = (short)(-wind * DEG(25) / 4096 + strike * DEG(30) / 4096);
        sk->rot[I_FRONT].vx = (short)(curl * DEG(50) / 4096);
        sk->rot[I_HEAD].vx += (short)(curl * DEG(70) / 4096);
        sk->rot[I_BACK].vx = (short)(-curl * DEG(50) / 4096);
        sk->rot[I_TAIL].vx = (short)(-curl * DEG(70) / 4096);
        if (m->state == MS_ROLL && !m->special) r.vx = (short)(m->anim * 300);
        if (m->state == MS_DYING) r.vz = (short)(m->t > 20 ? 2048 : m->t * 100);
        p.vy = -(curl * (m->kind == MK_QUEEN ? 30 : 14) >> 12);
        skel_draw(sk, &p, &r);
        return;
    }
    default: {       /* Kobold, Alter, Bergmoench */
        int sway = m->anim * 30;
        pose_human(sk->rot, walk, wind, strike, sway);
        if (m->kind == MK_KOBOLD && m->state == MS_WIND && m->special) {
            sk->rot[B_UARM_R].vx = (short)(DEG(40) + wind * DEG(120) / 4096);
        }
        if (m->kind == MK_GHOST) {
            p.vy = -16 + (gfx_sin(m->anim * 50) * 8 >> 12);      /* schwebt */
            sk->rot[B_THIGH_L].vx = sk->rot[B_THIGH_R].vx = (short)DEG(10);
            sk->rot[B_SHIN_L].vx = sk->rot[B_SHIN_R].vx = (short)DEG(-20);
        }
        if (m->state == MS_DYING) drop = pose_dying(sk->rot, m->t);
        p.vy += drop;
        skel_draw(sk, &p, &r);
        if (m->kind == MK_GHOST || m->kind == MK_MONK) {        /* fahles Licht */
            p.vy = m->kind == MK_MONK ? -150 : -120;
            fx_quad(&p, m->kind == MK_MONK ? 160 : 110, 32, 32, 32, 30, 46, 60, 1, 60);
        }
        return;
    }
    }
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        int k, u, v, sz, size;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;
        if (f->kind < FX_SPARK) { u = (f->kind & 3) * 32; v = (f->kind >> 2) * 32; sz = 32; }
        else { u = 64 + (f->kind - FX_SPARK) * 16; v = 32; sz = 16; }
        size = f->size;
        if (f->kind == FX_BOOM) size = f->size * (2048 + (4096 - k) / 2) >> 12;
        if (f->kind == FX_DUST || f->kind == FX_VEIL) size = f->size * (3072 + (4096 - k) / 2) >> 12;
        fx_quad(&f->pos, size, u, v, sz, f->r * k >> 12, f->g * k >> 12, f->b * k >> 12, f->mode, f->kind == FX_GLOW ? 60 : 0);
    }
}

/* Licht der Grubenlampen und Kristalle (Schein um die Flamme) */
static void lamps_glow(void)
{
    int i;
    for (i = 0; i < nObj; i++) {
        Obj *o = &objs[i];
        VECTOR p;
        int fl;
        if (o->type != OB_LAMP && o->type != OB_CRYSTAL && o->type != OB_CAGE) continue;
        p.vx = WX(o->x); p.vz = WZ(o->y);
        if (!near_cam(p.vx, p.vz, 200)) continue;
        fl = 4096 + (gfx_sin(frame * 53 + o->x * 700) * 500 >> 12) + rnd(200);
        if (o->type == OB_LAMP) {
            p.vy = -198 - (ceil_h(o->x, o->y) - 256);
            fx_quad(&p, 46, 0, 0, 32, 130 * fl >> 12, 92 * fl >> 12, 46 * fl >> 12, 1, 40);
        } else if (o->type == OB_CRYSTAL) {
            int d;
            for (d = 0; d < 4; d++) if (is_wall(o->x + MDX[d], o->y + MDY[d])) { p.vx += MDX[d] * 84; p.vz -= MDY[d] * 84; break; }
            p.vy = -40;
            fx_quad(&p, 60, 0, 0, 32, 20, 50, 90, 1, 40);
        } else {
            p.vy = -240;
            fx_quad(&p, 50, 0, 0, 32, 90, 70, 40, 1, 40);
        }
    }
}

static void draw_shots(void)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        VECTOR p;
        SVECTOR r;
        if (!s->active) continue;
        shot_pos(s, &p);
        r.vx = (short)(frame * 160); r.vy = (short)YAW(s->dir); r.vz = 0;
        if (s->kind == SH_DYN) {
            r3d_draw_mesh(&meshProp[PR_STANGE], &p, &r);
            if (s->fuse) fx_quad(&p, 24 + rnd(10), 0, 0, 32, 160, 110, 50, 1, 0);
        } else r3d_draw_mesh(&meshProp[PR_STEIN], &p, &r);
    }
}

/* Werkzeug in der Hand (vor allem anderen gezeichnet). Keilhaue und Barte drehen sich um den Griff:
   ausholen (Kopf nach hinten), niederschlagen (Kopf vor und nach unten) */
static void draw_tools(void)
{
    static const short side[NPARTY] = { 40, 0, -40 };
    int i, s = gfx_sin(camYaw), c = gfx_sin(camYaw + 1024);
    r3d_set_ot_range(5, R3D_OT_FIRST - 1);          /* ueber der Welt, unter dem HUD (0..4) */
    for (i = 0; i < NPARTY; i++) {
        Member *m = &party[i];
        VECTOR p;
        SVECTOR r;
        int t = m->act, lift, a, f, down, len, sa, ca, oy, oz;
        if (!t) continue;
        lift = t < 6 ? (6 - t) * 14 : t > 20 ? (t - 20) * 16 : 0;
        if (i == P_RIEKE) {
            f = 90; down = 30 + lift; len = 0;
            a = t >= 7 && t < 10 ? -160 : 0;          /* Rueckstoss beim Schuss */
        } else {
            f = 110; down = 48 + lift; len = i == P_JOST ? 45 : 42;
            a = t < 8 ? 200 + t * 20 : t < 11 ? 360 - (t - 8) * 360 : -720;
        }
        sa = gfx_sin(a); ca = gfx_sin(a + 1024);
        oy = (-len * ca) >> 12; oz = (-len * sa) >> 12;   /* vom Griff zur Mitte des Werkzeugs */
        p.vx = camEye.vx + ((s * (f + oz) + c * side[i]) >> 12);
        p.vz = camEye.vz + ((c * (f + oz) - s * side[i]) >> 12);
        p.vy = camEye.vy + down + oy;
        r.vx = (short)a; r.vy = (short)camYaw; r.vz = (short)(i == P_JOST ? -120 : i == P_ANSELM ? 120 : 0);
        r3d_draw_mesh(&meshTool[i], &p, &r);
    }
    r3d_set_ot_range(R3D_OT_FIRST, GFX_OT_LEN - 2);
}

static void draw_world(void)
{
    int cx, cz, i;
    fog_update();
    camera_apply();
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            Chunk *ch = &chunks[cz][cx];
            if (!near_cam(ch->pos.vx, ch->pos.vz, 740)) continue;
            r3d_draw_mesh(&ch->floor, &ch->pos, &rot0);
            r3d_draw_mesh(&ch->walls, &ch->pos, &rot0);
        }
    for (i = 0; i < nWater; i++) {
        Water *w = &waters[i];
        VECTOR p;
        if (w->drop >= 70 || !w->mesh.nfaces) continue;
        p = w->pos;
        p.vy = w->drop;
        r3d_draw_mesh(&w->mesh, &p, &rot0);
    }
    for (i = 0; i < nObj; i++) draw_object(&objs[i]);
    for (i = 0; i < nMon; i++) draw_mon(&mons[i]);
    draw_shots();
    lamps_glow();
    fx_draw();
    draw_tools();
}

/* ================================================================== HUD */

/* Rechteck mit Mischmodus: 1 = aufhellen, 2 = abdunkeln */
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

static int sNames, sMsg, sPanel;

static void icon(int x, int y, int i, int z)
{
    gfx_sprite_part(&texHud, x, y, i * 16, 40, 16, 16, z);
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
    while (s[n]) n++;
    print_at(stream, (width - n) / 2 > 0 ? (width - n) / 2 : 0, s);
    FntPrint(stream, "\n");
}

enum { IC_LAMP, IC_FLAME, IC_GAS, IC_DYN, IC_BANDAGE, IC_SALTS, IC_KEY, IC_SILVER, IC_MINER, IC_BREAD };

/* das Ding vor dem Trupp, das X benutzen wuerde */
static int front_usable(void)
{
    int fx = px + MDX[pdir], fy = py + MDY[pdir], o;
    if (!in_map(fx, fy)) return 0;
    if (cart_at(fx, fy)) return 1;
    o = objAt[fy][fx];
    if (o < 0) return 0;
    switch (objs[o].type) {
    case OB_DOOR: case OB_WDOOR: case OB_LOCKED: return objs[o].anim == 0 || objs[o].anim == 4096;
    case OB_LEVER: case OB_PUMP: case OB_CAGE: case OB_UP: case OB_DOWN: case OB_NOTE: return 1;
    case OB_KUMPEL: return !objs[o].state;
    default: return 0;
    }
}

static void draw_hud(void)
{
    static const u_char btn[NPARTY] = { 0, 1, 2 }, col[NPARTY] = { 6, 19, 32 };
    char names[40];
    int i, j;
    for (i = 0; i < 39; i++) names[i] = ' ';
    names[39] = 0;
    /* unten: die drei Bergleute */
    gfx_rect(0, 184, 320, 56, 18, 14, 11, 3);
    gfx_rect(0, 184, 320, 1, 70, 56, 40, 2);
    for (i = 0; i < NPARTY; i++) {
        Member *m = &party[i];
        int x = 4 + i * 105;
        hud_panel(x, 187, 101, 50, 2);
        gfx_sprite_part(&texHud, x + 3, 192, i * 40, 0, 40, 40, 1);
        if (!alive(i)) blend_rect(x + 3, 192, 40, 40, 110, 110, 100, 2, 0);
        else if (m->hurt) blend_rect(x + 3, 192, 40, 40, m->hurt * 7, 0, 0, 1, 0);
        for (j = 0; m->name[j]; j++) names[col[i] + j] = m->name[j];
        hud_bar(x + 48, 202, 49, 6, m->hp, m->maxhp, m->hp * 4 < m->maxhp ? 200 : 150, m->hp * 4 < m->maxhp ? 40 : 40, 30, 1);
        hud_number(x + 48, 212, m->hp, 2, 200, 190, 170, 1);
        gfx_sprite_part(&texHud, x + 84, 213, 160 + btn[i] * 12, 40, 12, 12, 1);
        if (m->cd) hud_bar(x + 48, 230, 49, 3, m->cdMax - m->cd, m->cdMax, 110, 100, 80, 1);
        else if (alive(i)) gfx_rect(x + 48, 230, 49, 3, 200, 180, 110, 1);
    }
    FntPrint(sNames, "%s\n", names);
    /* oben links: Lampe und Oel */
    hud_panel(4, 4, 100, 22, 2);
    icon(6, 7, IC_LAMP, 1);
    icon(22, 7, gas_near(px, py, 2) ? IC_GAS : IC_FLAME, 1);
    hud_bar(40, 12, 60, 6, oil, OIL_MAX, oil < 200 ? 210 : 200, oil < 200 ? 80 : 150, 50, 1);
    /* Vorraete */
    hud_panel(110, 4, 170, 22, 2);
    icon(112, 7, IC_DYN, 1);     hud_number(128, 8, inv[IT_DYNAMIT], 1, 220, 200, 170, 1);
    icon(140, 7, IC_BANDAGE, 1); hud_number(156, 8, inv[IT_VERBAND], 1, 220, 200, 170, 1);
    icon(168, 7, IC_SALTS, 1);   hud_number(184, 8, inv[IT_SALZ], 1, 220, 200, 170, 1);
    icon(196, 7, IC_KEY, 1);     hud_number(212, 8, inv[IT_SCHLUESSEL], 1, 220, 200, 170, 1);
    icon(224, 7, IC_SILVER, 1);  hud_number(240, 8, inv[IT_SILBER], 2, 220, 220, 230, 1);
    icon(262, 7, IC_MINER, 1);   hud_number(278, 8, rescued, 1, 230, 190, 110, 1);
    /* Kompass: Norden */
    hud_panel(292, 4, 24, 22, 2);
    hud_arrow(304, 15, 9, -camYaw, 200, 60, 40, 1);
    hud_arrow(304, 15, 9, 2048 - camYaw, 120, 120, 120, 1);
    /* X, wenn vorn etwas zu benutzen ist */
    if (front_usable() && !moveT && !turnT) gfx_sprite_part(&texHud, 154, 166, 160 + 3 * 12, 40, 12, 12, 1);
    /* Endgegner */
    if (bossFight && boss >= 0 && mon_alive(&mons[boss])) {
        const Mon *b = &mons[boss];
        hud_panel(58, 30, 204, 12, 2);
        hud_bar(60, 33, (200 * bossBar) >> 12, 6, b->hp, kinds[b->kind].hp, 140, 40, 120, 1);
    }
    if (msgTime) {
        print_centered(sMsg, msgText, 36);
        if (msgText2[0]) print_centered(sMsg, msgText2, 36);
    }
    if (flashT) blend_rect(0, 0, 320, 184, flashR * flashT / 10, flashG * flashT / 10, flashB * flashT / 10, 1, 4);
}

/* ---- Grubenkarte (SELECT) ---- */

static void draw_map(void)
{
    int x, y, cs = 7, x0 = 160 - CR_W * 7 / 2, y0 = 12;
    gfx_rect(x0 - 6, y0 - 6, CR_W * cs + 12, CR_H * cs + 12, 26, 22, 16, 3);
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int c = cell[y][x], o = objAt[y][x], r = 120, g = 104, b = 80;
            if (!seen[lvl][y][x]) continue;
            if (is_wall_ch(c)) {
                gfx_rect(x0 + x * cs, y0 + y * cs, cs - 1, cs - 1, c == '$' ? 90 : 52, c == '$' ? 90 : 42, c == '$' ? 100 : 32, 2);
                continue;
            }
            if (c == '~') { r = 40; g = 70; b = 130; }
            else if (gas[y][x]) { r = 90; g = 120; b = 60; }
            else if (style[y][x] == ST_HALL) { r = 104; g = 100; b = 96; }
            else if (style[y][x] == ST_STATION) { r = 150; g = 120; b = 80; }
            if (o >= 0) {
                switch (objs[o].type) {
                case OB_DOOR: case OB_WDOOR: case OB_LOCKED: r = 160; g = 90; b = 40; break;
                case OB_GRATE: r = objs[o].state ? 110 : 60; g = objs[o].state ? 100 : 60; b = objs[o].state ? 90 : 70; break;
                case OB_UP: case OB_DOWN: r = 230; g = 200; b = 60; break;
                case OB_CAGE: r = 240; g = 240; b = 230; break;
                case OB_KUMPEL: if (!objs[o].state && (frame & 16)) { r = 240; g = 120; b = 30; } break;
                case OB_NOTE: r = 200; g = 190; b = 160; break;
                default: break;
                }
            }
            gfx_rect(x0 + x * cs, y0 + y * cs, cs - 1, cs - 1, r, g, b, 2);
        }
    hud_arrow(x0 + px * cs + 3, y0 + py * cs + 3, 5, pdir * 1024, 230, 60, 40, 1);
    print_centered(sMsg, L->name, 36);
    {
        static char line[40];
        sprintf(line, "KUMPEL %d/8   SILBER %d", rescued, inv[IT_SILBER]);
        print_centered(sMsg, line, 36);
    }
}

/* ================================================================== Ueberblendungen */

static int fadeT, fadeTo = -1, fadeDir;      /* Sohlenwechsel: abblenden, laden, aufblenden */

/* ================================================================== Speichern */

typedef struct {
    u_char visited, cartX, cartY, nMon;
    char   cells[CR_H][CR_W];
    u_char seenBits[CR_H * CR_W / 8];
    u_char gasBits[CR_H * CR_W / 8];
    u_char objState[MAXOBJ];
    u_char monX[MAXMON], monY[MAXMON];
    short  monHp[MAXMON];
} LevelSave;

typedef struct {
    u_short   version, level;
    u_char    px, py, pdir, rescued;
    u_char    monkDead, pad[3];
    short     hp[NPARTY];
    short     oil;
    short     inv[NIT];
    long      playFrames;
    LevelSave lv[CR_LEVELS];
} SaveData;

static SaveData save;
static int haveSave, monkDead;
static const CardSave saveFile = { "BESLES-99999SCHICHTW", "SCHICHTWECHSEL", (u_long *)ASSET_ICON };

static void level_store(void)
{
    LevelSave *s = &save.lv[lvl];
    int x, y, i;
    s->visited = 1;
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            int b = y * CR_W + x;
            s->cells[y][x] = cell[y][x];
            if (!(b & 7)) { s->seenBits[b >> 3] = 0; s->gasBits[b >> 3] = 0; }
            if (seen[lvl][y][x]) s->seenBits[b >> 3] |= (u_char)(1 << (b & 7));
            if (gas[y][x]) s->gasBits[b >> 3] |= (u_char)(1 << (b & 7));
        }
    for (i = 0; i < nObj && i < MAXOBJ; i++) s->objState[i] = objs[i].state;
    s->cartX = cartObj >= 0 ? objs[cartObj].x : 0;
    s->cartY = cartObj >= 0 ? objs[cartObj].y : 0;
    /* Kreaturen aus der Karte (die Brut der Endgegner nicht) */
    for (i = 0; i < s->nMon && i < nMon; i++) {
        s->monX[i] = mons[i].x; s->monY[i] = mons[i].y;
        s->monHp[i] = mon_alive(&mons[i]) ? mons[i].hp : 0;
    }
}

/* ================================================================== Sohle laden */

static void level_load(int arriveCh)
{
    LevelSave *s = &save.lv[lvl];
    int x, y, i, mapMons;
    L = &crLevels[lvl];
    for (y = 0; y < CR_H; y++)
        for (x = 0; x < CR_W; x++) {
            cell[y][x] = s->visited ? s->cells[y][x] : L->rows[y][x];
            fire[y][x] = 0;
        }
    styles_fill();
    light_build();
    objects_build();
    regions_build();
    mons_build();
    mapMons = nMon;
    if (s->visited) {
        for (y = 0; y < CR_H; y++)
            for (x = 0; x < CR_W; x++) {
                int b = y * CR_W + x;
                seen[lvl][y][x] = (u_char)((s->seenBits[b >> 3] >> (b & 7)) & 1);
                gas[y][x] = (u_char)((s->gasBits[b >> 3] >> (b & 7)) & 1);
            }
        for (i = 0; i < nObj; i++) {
            Obj *o = &objs[i];
            o->state = s->objState[i];
            if (o->type == OB_PLATE) o->state = 0;
            o->anim = o->state ? 4096 : 0;
            if (o->type == OB_KUMPEL && o->state) o->timer = 999;
            if (o->type == OB_PUMP && o->state && o->link >= 0) {
                const CrLink *k = &L->links[o->link];
                if (water[k->ty][k->tx]) drain_start(water[k->ty][k->tx] - 1);
            }
        }
        if (cartObj >= 0) {
            objs[cartObj].x = s->cartX;
            objs[cartObj].y = s->cartY;
        }
        for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) monAt[y][x] = -1;
        for (i = 0; i < mapMons && i < s->nMon; i++) {
            Mon *m = &mons[i];
            m->x = m->fx = s->monX[i]; m->y = m->fy = s->monY[i];
            m->hp = s->monHp[i];
            if (m->hp <= 0) { m->state = MS_DEAD; continue; }
            monAt[m->y][m->x] = (signed char)i;
        }
        /* Endgegner schon besiegt: Gitter offen lassen */
        if (boss >= 0 && mons[boss].state == MS_DEAD)
            for (i = 0; i < L->nlinks; i++)
                if (L->links[i].fx < 0 && objAt[L->links[i].ty][L->links[i].tx] >= 0) {
                    Obj *g = &objs[objAt[L->links[i].ty][L->links[i].tx]];
                    g->state = 1; g->anim = 4096;
                }
    } else {
        for (y = 0; y < CR_H; y++) for (x = 0; x < CR_W; x++) seen[lvl][y][x] = 0;
        s->nMon = (u_char)mapMons;
    }
    world_build();
    for (i = 0; i < MAX_SHOTS; i++) shots[i].active = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    /* Ankunft: an der Fahrt (Leiter), von ihr weg blickend */
    if (arriveCh) {
        for (y = 0; y < CR_H; y++)
            for (x = 0; x < CR_W; x++)
                if (cell[y][x] == arriveCh) {
                    int d;
                    for (d = 0; d < 4; d++) {
                        int nx = x + MDX[d], ny = y + MDY[d];
                        if (!blocked(nx, ny)) { px = nx; py = ny; pdir = d; break; }
                    }
                }
    }
    fromX = px; fromY = py;
    moveT = turnT = bumpT = queued = 0;
    yawTo = camYaw = pdir * 1024;
    cartT = 0;
    crackX = -1;
    rebuildT = 0;
    distDirty = 1;
    dist_build();
    reveal();
}

static void level_change(int to, int viaDir)
{
    (void)viaDir;
    if (to < 0) { msg2("OBEN IST DER SCHACHT VERSTUERZT.", "NUR DER KORB FAEHRT NOCH."); return; }
    if (to >= CR_LEVELS) return;
    sound_fx(&sndStep, 0x2000);
    fadeTo = to;
    fadeT = 0;
    fadeDir = 1;
}

/* Abblenden fertig: Sohle wechseln */
static void level_switch(void)
{
    int from = lvl;
    level_store();
    lvl = fadeTo;
    fadeTo = -1;
    level_load(lvl > from ? '<' : '>');
    if (!visited[lvl]) {
        visited[lvl] = 1;
        msg2(L->name, lvl == 2 ? "HIER HABEN DIE ALTEN GEGRABEN." : "GLUECK AUF.");
    } else msg(L->name);
    if (bossFight) bossFight = 0;
    music_play(&trackMine, 1);
}

static void save_write(void)
{
    int i, r;
    level_store();
    save.version = 1;
    save.level = (u_short)lvl;
    save.px = (u_char)px; save.py = (u_char)py; save.pdir = (u_char)pdir;
    save.rescued = (u_char)rescued;
    save.monkDead = (u_char)monkDead;
    for (i = 0; i < NPARTY; i++) save.hp[i] = party[i].hp;
    save.oil = (short)oil;
    for (i = 0; i < NIT; i++) save.inv[i] = (short)inv[i];
    save.playFrames = playFrames;
    r = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    if (r == CARD_OK) { haveSave = 1; msg2("GERASTET UND GESPEICHERT.", "GLUECK AUF!"); }
    else msg2("NICHT GESPEICHERT:", card_message(r));
}

static void game_load(void)
{
    int i;
    party_new();
    lvl = save.level;
    px = save.px; py = save.py; pdir = save.pdir;
    rescued = save.rescued;
    monkDead = save.monkDead;
    for (i = 0; i < NPARTY; i++) party[i].hp = save.hp[i];
    oil = save.oil;
    for (i = 0; i < NIT; i++) inv[i] = save.inv[i];
    playFrames = save.playFrames;
    for (i = 0; i < CR_LEVELS; i++) visited[i] = save.lv[i].visited;
    level_load(0);
    music_play(&trackMine, 1);
}

static void game_new(void)
{
    u_char *p = (u_char *)&save.lv[0];
    int i;
    /* Zustand der Sohlen loeschen (der Spielstand auf der Karte bleibt) */
    for (i = 0; i < (int)sizeof save.lv; i++) p[i] = 0;
    party_new();
    playFrames = 0;
    monkDead = 0;
    for (i = 0; i < CR_LEVELS; i++) visited[i] = 0;
    lvl = 0;
    L = &crLevels[0];
    px = L->startX; py = L->startY; pdir = L->startDir;
    level_load(0);
    visited[0] = 1;
    msg2(L->name, "GLUECK AUF!");
    music_play(&trackMine, 1);
}

/* ================================================================== Endgegner und Abspann */

static int endT;

static void boss_defeated(Mon *m)
{
    int i;
    music_play(&trackMine, 1);
    bossFight = 0;
    if (m->kind == MK_QUEEN) {
        sound_fx(&sndQueen, 0x3fff);
        for (i = 0; i < L->nlinks; i++) if (L->links[i].fx < 0) grate_set(L->links[i].tx, L->links[i].ty, 1);
        msg2("DIE KOENIGIN IST TOT.", "HINTEN HEBT SICH DAS GITTER.");
        shake(30, 6);
    } else if (m->kind == MK_MONK) {
        sound_fx(&sndMonk, 0x3fff);
        monkDead = 1;
        darkT = 0;
        for (i = 0; i < nMon; i++) if (mons[i].kind == MK_GHOST && mon_alive(&mons[i])) mon_kill(&mons[i]);
        msg2("DER BERGMOENCH VERGEHT.", "DER BERG WIRD STILL. ZUM KORB!");
        shake(40, 6);
        flash(16, 24, 32, 50);
    }
}

static void ending_start(void)
{
    state = S_END;
    endT = 0;
    music_play(&trackTitle, 1);
}

/* ================================================================== Menues und Tafeln */

static int menuSel, menuN, noteIdx, storyPage;

static void note_open(int n)
{
    noteIdx = n;
    state = S_NOTE;
    sound_fx(&sndPage, 0x3000);
}

static void rest_open(void)
{
    state = S_REST;
    menuSel = 0;
    menuN = monkDead ? 3 : 2;
    sound_fx(&sndCage, 0x2c00);
}

static void menu_cursor(void)
{
    if (pad_repeat(0, PADLup) && menuSel > 0) { menuSel--; sound_fx(&sndMove, 0x2000); }
    if (pad_repeat(0, PADLdown) && menuSel < menuN - 1) { menuSel++; sound_fx(&sndMove, 0x2000); }
}

static void print_menu(int stream, const char *const *items, int n, int width)
{
    int i;
    char line[40];
    for (i = 0; i < n; i++) {
        sprintf(line, "%s %s", i == menuSel ? ">" : " ", items[i]);
        print_centered(stream, line, width);
    }
}

static void rest_input(void)
{
    menu_cursor();
    if (pressed(PADRdown)) {
        int i;
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 0) {
            for (i = 0; i < NPARTY; i++) party[i].hp = party[i].maxhp;
            oil = OIL_MAX;
            save_write();
            state = S_PLAY;
        } else if (menuSel == 1 && monkDead) ending_start();
        else state = S_PLAY;
    } else if (pressed(PADRright) || pressed(PADstart)) state = S_PLAY;
}

static void draw_rest(void)
{
    static const char *const items2[] = { "RASTEN UND SPEICHERN", "WEITER" };
    static const char *const items3[] = { "RASTEN UND SPEICHERN", "AUSFAHREN (ENDE)", "WEITER" };
    hud_panel(40, 52, 240, 92, 1);
    print_centered(sPanel, "DER FOERDERKORB", 32);
    FntPrint(sPanel, "\n");
    print_centered(sPanel, "HIER KOMMEN ALLE ZU SICH,", 32);
    print_centered(sPanel, "UND DIE LAMPE WIRD GEFUELLT.", 32);
    FntPrint(sPanel, "\n");
    print_menu(sPanel, monkDead ? items3 : items2, menuN, 32);
}

static void draw_note(void)
{
    const char *t = L->notes[noteIdx].text;
    gfx_rect(36, 36, 248, 120, 150, 140, 112, 1);
    blend_rect(38, 38, 244, 116, 30, 28, 24, 2, 0);
    FntPrint(sPanel, "\n");
    while (*t) {
        char line[40];
        int n = 0;
        while (*t && *t != '\n' && n < 31) line[n++] = *t++;
        line[n] = 0;
        if (*t == '\n') t++;
        FntPrint(sPanel, " %s\n", line);
    }
}

static void draw_pause(void)
{
    hud_panel(80, 70, 160, 60, 1);
    FntPrint(sPanel, "\n\n\n");
    print_centered(sPanel, "PAUSE", 32);
    FntPrint(sPanel, "\n");
    print_centered(sPanel, "START: WEITER", 32);
    print_centered(sPanel, "SELECT: ZUM TITEL", 32);
}

/* ---- Titel, Vorgeschichte, Abspann ---- */

static const char *const story[4] = {
    "SILBERBACH IM ERZGEBIRGE,\nNOVEMBER 1897.\n\nDIE NACHTSCHICHT DER GRUBE\nTIEFE HOFFNUNG IST NICHT\nAUSGEFAHREN. ACHT MANN FEHLEN.",
    "AUF DER DRITTEN SOHLE HATTEN\nSIE DEN ALTEN MANN ANGE-\nSCHLAGEN: DIE BAUE DER ALTEN,\nVOR HUNDERTEN VON JAHREN\nVERLASSEN. SEITHER KOMMT KEIN\nKLOPFZEICHEN MEHR HERAUF.",
    "DIE FRUEHSCHICHT FAEHRT EIN:\n\nJOST, DER HAUER.\nRIEKE, DIE SCHIESSMEISTERIN.\nANSELM, DER STEIGER.\n\nZUM SCHICHTWECHSEL SOLLEN\nALLE WIEDER OBEN SEIN.",
    "STEUERKREUZ  GEHEN, DREHEN\nL1 R1        SEITLICH GEHEN\nVIERECK      JOST: KEILHAUE\nDREIECK      RIEKE: ZWILLE\nKREIS        ANSELM: BARTE\nR2           DYNAMIT WERFEN\nL2           VERBINDEN\nX            BENUTZEN\nSELECT       GRUBENKARTE",
};

static void print_block(int stream, const char *t, int indent)
{
    while (*t) {
        char line[40];
        int n = 0, i;
        while (*t && *t != '\n' && n < 32) line[n++] = *t++;
        line[n] = 0;
        if (*t == '\n') t++;
        for (i = 0; i < indent; i++) FntPrint(stream, " ");
        FntPrint(stream, "%s\n", line);
    }
}

static void title_camera(void)
{
    /* Fuellort der ersten Sohle: langsamer Blick umher */
    camEye.vx = WX(4) + 40;
    camEye.vz = WZ(6) + 40;
    camEye.vy = EYE_Y + 10;
    camYaw = 3400 + (gfx_sin(frame * 3) * 560 >> 12);
}

static void title_input(void)
{
    menuN = haveSave ? 2 : 1;
    menu_cursor();
    if (pressed(PADRdown) || pressed(PADstart)) {
        sound_fx(&sndSelect, 0x2800);
        if (menuSel == 1 && haveSave) {
            game_load();
            state = S_PLAY;
        } else {
            storyPage = 0;
            state = S_STORY;
        }
    }
}

static void draw_title(void)
{
    static const char *const items[2] = { "NEUE SCHICHT", "FORTSETZEN" };
    gfx_sprite(&texLogo, 160 - texLogo.w / 2, 24, 1);
    FntPrint(sPanel, "\n\n\n\n\n\n\n\n");
    print_menu(sPanel, items, haveSave ? 2 : 1, 32);
    FntPrint(sPanel, "\n\n\n\n");
    print_centered(sPanel, "SILBERBACH, NOVEMBER 1897", 32);
    blend_rect(0, 184, 320, 56, 200, 200, 200, 2, 3);
}

static void draw_story(void)
{
    hud_panel(28, 28, 264, 132, 1);
    FntPrint(sPanel, "\n");
    print_block(sPanel, story[storyPage], 1);
    print_centered(sMsg, storyPage < 3 ? "X: WEITER" : "X: EINFAHREN", 36);
    blend_rect(0, 184, 320, 56, 200, 200, 200, 2, 3);
}

static void draw_end(void)
{
    char line[40];
    int s = playFrames / 60;
    gfx_rect(0, 0, 320, 240, 8, 6, 5, 2);
    if (endT > 30) gfx_sprite(&texLogo, 160 - texLogo.w / 2, 12, 1);
    if (endT < 60) return;
    FntPrint(sPanel, "\n\n\n\n\n");
    print_centered(sPanel, "GLUECK AUF!", 32);
    FntPrint(sPanel, "\n");
    if (rescued == 8) {
        print_centered(sPanel, "ALLE ACHT SIND WIEDER OBEN.", 32);
        print_centered(sPanel, "IN SILBERBACH BRENNT", 32);
        print_centered(sPanel, "IN JEDEM FENSTER EIN LICHT.", 32);
    } else {
        sprintf(line, "%d VON 8 SIND WIEDER OBEN.", rescued);
        print_centered(sPanel, line, 32);
        print_centered(sPanel, "DIE ANDEREN BEHAELT DER BERG,", 32);
        print_centered(sPanel, "BIS ZUR NAECHSTEN SCHICHT.", 32);
    }
    FntPrint(sPanel, "\n");
    sprintf(line, "SILBER: %d   ZEIT: %d:%02d", inv[IT_SILBER], s / 60, s % 60);
    print_centered(sPanel, line, 32);
}

static void draw_dead(void)
{
    blend_rect(0, 0, 320, 184, endT * 3 > 200 ? 200 : endT * 3, endT * 4 > 220 ? 220 : endT * 4, endT * 4 > 220 ? 220 : endT * 4, 2, 0);
    if (endT < 50) return;
    FntPrint(sPanel, "\n\n\n\n");
    print_centered(sPanel, "DER BERG HAT EUCH BEHALTEN.", 32);
    FntPrint(sPanel, "\n");
    print_centered(sPanel, haveSave ? "X: ZUM LETZTEN KORB" : "X: NOCH EINMAL EINFAHREN", 32);
}

/* ================================================================== Spielschritt */

static int input_move(void)
{
    if (pad_held(0, PADLup)) return 1;
    if (pad_held(0, PADLdown)) return 2;
    if (pad_held(0, PADLleft)) return 3;
    if (pad_held(0, PADLright)) return 4;
    if (pad_held(0, PADL1)) return 5;
    if (pad_held(0, PADR1)) return 6;
    return 0;
}

static int input_move_pressed(void)
{
    if (padNew & PADLup) return 1;
    if (padNew & PADLdown) return 2;
    if (padNew & PADLleft) return 3;
    if (padNew & PADLright) return 4;
    if (padNew & PADL1) return 5;
    if (padNew & PADR1) return 6;
    return 0;
}

static void do_move(int a)
{
    switch (a) {
    case 1: try_step(pdir); break;
    case 2: try_step((pdir + 2) & 3); break;
    case 3: turn(-1); break;
    case 4: turn(1); break;
    case 5: try_step((pdir + 3) & 3); break;
    case 6: try_step((pdir + 1) & 3); break;
    }
}

static void objects_update(void)
{
    int i;
    for (i = 0; i < nObj; i++) {
        Obj *o = &objs[i];
        int tgt = o->state ? 4096 : 0, sp = o->type == OB_GRATE ? 64 : o->type == OB_LEVER ? 400 : 180;
        if (o->type == OB_KUMPEL && o->state && o->timer < 999) {
            if (++o->timer == 110) {
                VECTOR p;
                p.vx = WX(o->x); p.vz = WZ(o->y); p.vy = -80;
                dust(&p, 4, 60);
            }
        }
        if (o->anim < tgt) { o->anim += sp; if (o->anim > tgt) o->anim = tgt; }
        else if (o->anim > tgt) { o->anim -= sp; if (o->anim < tgt) o->anim = tgt; }
    }
    if (cartT && --cartT == 0) {
        /* weiterrollen, bis etwas im Weg ist */
        Obj *c = &objs[cartObj];
        int nx = c->x + MDX[cartDir], ny = c->y + MDY[cartDir];
        if (!blocked(nx, ny) && monAt[ny][nx] < 0 && !(nx == px && ny == py) && style[ny][nx] == ST_RAILS) {
            cartFromX = c->x; cartFromY = c->y;
            c->x = (u_char)nx; c->y = (u_char)ny;
            cartT = 12;
            distDirty = 1;
        } else {
            VECTOR p;
            p.vx = WX(c->x); p.vz = WZ(c->y); p.vy = -40;
            dust(&p, 2, 60);
            sound_fx(&sndStone, 0x2800);
        }
    }
}

static void play_step(void)
{
    int a;
    playFrames++;
    if (msgTime) msgTime--;
    if (shakeT && --shakeT == 0) shakeAmp = 0;
    if (flashT) flashT--;
    if (darkT) darkT--;
    if (bumpT) bumpT--;
    if (oil > 0 && playFrames % OIL_RATE == 0) {
        oil--;
        if (oil == 200) msg2("DAS OEL WIRD KNAPP.", "DIE LAMPE WIRD KLEINER.");
        if (oil == 0) msg2("DIE LAMPE IST AUS!", "OEL ODER DER KORB HELFEN.");
    }
    /* Bewegung: ein Schritt oder eine Drehung nach der anderen, ein Druck wird vorgemerkt */
    if (moveT && --moveT == 0) arrive();
    if (turnT) turnT--;
    a = input_move_pressed();
    if (moveT || turnT) {
        if (a) queued = a;
    } else if (fadeTo < 0) {
        if (!a) a = queued;
        if (!a) a = input_move();
        queued = 0;
        if (a) do_move(a);
    }
    padNew &= (u_short)~(PADLup | PADLdown | PADLleft | PADLright | PADL1 | PADR1);
    /* Werkzeuge und Vorraete: jederzeit */
    if (pressed(PADRleft)) member_act(P_JOST);
    if (pressed(PADRup)) member_act(P_RIEKE);
    if (pressed(PADRright)) member_act(P_ANSELM);
    if (pressed(PADR2)) throw_dynamite();
    if (pressed(PADL2)) anselm_care();
    if (!moveT && !turnT && pressed(PADRdown)) use_front();
    party_update();
    shots_update();
    mons_update();
    fire_update();
    gas_veil();
    wetter_update();
    water_update();
    plates_update();
    objects_update();
    fx_update();
    if (rebuildT && --rebuildT == 0) world_build();
    if (!party_alive() && state == S_PLAY) {
        state = S_DEAD;
        endT = 0;
        music_stop();
    }
}

/* ================================================================== Laden und Hauptschleife */

static void load_assets(void)
{
    gfx_load_tim((u_long *)ASSET_STOLLEN, &texStollen);
    gfx_load_tim((u_long *)ASSET_HUD, &texHud);
    gfx_load_tim((u_long *)ASSET_FX, &texFx);
    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    mesh_load(&meshProp[PR_VERSCHLAG], (u_long *)ASSET_VERSCHLAG);
    mesh_load(&meshProp[PR_TUER], (u_long *)ASSET_TUER);
    mesh_load(&meshProp[PR_WETTERTUER], (u_long *)ASSET_WETTERTUER);
    mesh_load(&meshProp[PR_SCHLOSS], (u_long *)ASSET_SCHLOSS);
    mesh_load(&meshProp[PR_GITTER], (u_long *)ASSET_GITTER);
    mesh_load(&meshProp[PR_HEBEL], (u_long *)ASSET_HEBEL);
    mesh_load(&meshProp[PR_HEBELARM], (u_long *)ASSET_HEBELARM);
    mesh_load(&meshProp[PR_PUMPE], (u_long *)ASSET_PUMPE);
    mesh_load(&meshProp[PR_HUNT], (u_long *)ASSET_HUNT);
    mesh_load(&meshProp[PR_FAHRT_AB], (u_long *)ASSET_FAHRT_AB);
    mesh_load(&meshProp[PR_FAHRT_AUF], (u_long *)ASSET_FAHRT_AUF);
    mesh_load(&meshProp[PR_KORB], (u_long *)ASSET_KORB);
    mesh_load(&meshProp[PR_TAFEL], (u_long *)ASSET_TAFEL);
    mesh_load(&meshProp[PR_LAMPE], (u_long *)ASSET_GRUBENLAMPE);
    mesh_load(&meshProp[PR_KRISTALL], (u_long *)ASSET_KRISTALL);
    mesh_load(&meshProp[PR_PLATTE], (u_long *)ASSET_TRITTPLATTE);
    mesh_load(&meshProp[PR_STANGE], (u_long *)ASSET_STANGE);
    mesh_load(&meshProp[PR_STEIN], (u_long *)ASSET_STEIN);
    mesh_load(&meshItem[IT_OEL], (u_long *)ASSET_OELKANNE);
    mesh_load(&meshItem[IT_DYNAMIT], (u_long *)ASSET_DYNAMIT);
    mesh_load(&meshItem[IT_VERBAND], (u_long *)ASSET_VERBAND);
    mesh_load(&meshItem[IT_BROT], (u_long *)ASSET_BROT);
    mesh_load(&meshItem[IT_SCHLUESSEL], (u_long *)ASSET_SCHLUESSEL);
    mesh_load(&meshItem[IT_SILBER], (u_long *)ASSET_SILBER);
    mesh_load(&meshItem[IT_SALZ], (u_long *)ASSET_RIECHSALZ);
    mesh_load(&meshMon[MK_RAT], (u_long *)ASSET_RATTE);
    mesh_load(&meshMon[MK_ISOPOD], (u_long *)ASSET_ASSEL);
    mesh_load(&meshMon[MK_KOBOLD], (u_long *)ASSET_KOBOLD);
    mesh_load(&meshMon[MK_WISP], (u_long *)ASSET_IRRLICHT);
    mesh_load(&meshMon[MK_GHOST], (u_long *)ASSET_ALTER);
    mesh_load(&meshMon[MK_QUEEN], (u_long *)ASSET_KOENIGIN);
    mesh_load(&meshMon[MK_MONK], (u_long *)ASSET_MOENCH);
    mesh_load(&meshKumpel, (u_long *)ASSET_KUMPEL);
    mesh_load(&meshTool[P_JOST], (u_long *)ASSET_FP_KEILHAUE);
    mesh_load(&meshTool[P_RIEKE], (u_long *)ASSET_FP_ZWILLE);
    mesh_load(&meshTool[P_ANSELM], (u_long *)ASSET_FP_BARTE);
    skel_init(&skMon[MK_RAT], &meshMon[MK_RAT], ratBones, NB_RAT);
    skel_init(&skMon[MK_ISOPOD], &meshMon[MK_ISOPOD], asselBones, NB_ISO);
    skel_init(&skMon[MK_QUEEN], &meshMon[MK_QUEEN], koeniginBones, NB_ISO);
    skel_init(&skMon[MK_KOBOLD], &meshMon[MK_KOBOLD], koboldBones, NB);
    skel_init(&skMon[MK_GHOST], &meshMon[MK_GHOST], kumpelBones, NB);
    skel_init(&skMon[MK_MONK], &meshMon[MK_MONK], moenchBones, NB);
    skel_init(&skKumpel, &meshKumpel, kumpelBones, NB);
    sound_load_vag((u_char *)ASSET_SCHRITT, &sndStep);
    sound_load_vag((u_char *)ASSET_HACKE, &sndPick);
    sound_load_vag((u_char *)ASSET_TREFFER, &sndHit);
    sound_load_vag((u_char *)ASSET_SCHLEUDER, &sndSling);
    sound_load_vag((u_char *)ASSET_KLICK, &sndStone);
    sound_load_vag((u_char *)ASSET_BARTE, &sndAxe);
    sound_load_vag((u_char *)ASSET_LUNTE, &sndFuse);
    sound_load_vag((u_char *)ASSET_EXPLOSION, &sndBoom);
    sound_load_vag((u_char *)ASSET_EINSTURZ, &sndCollapse);
    sound_load_vag((u_char *)ASSET_KNARREN, &sndDoor);
    sound_load_vag((u_char *)ASSET_KLACK, &sndLever);
    sound_load_vag((u_char *)ASSET_RASSELN, &sndGrate);
    sound_load_vag((u_char *)ASSET_STAMPFEN, &sndPump);
    sound_load_vag((u_char *)ASSET_VERPUFFUNG, &sndGas);
    sound_load_vag((u_char *)ASSET_FIEPEN, &sndRat);
    sound_load_vag((u_char *)ASSET_KLACKERN, &sndIsopod);
    sound_load_vag((u_char *)ASSET_KICHERN, &sndKobold);
    sound_load_vag((u_char *)ASSET_ZISCHEN, &sndWisp);
    sound_load_vag((u_char *)ASSET_SEUFZEN, &sndGhost);
    sound_load_vag((u_char *)ASSET_KREISCHEN, &sndQueen);
    sound_load_vag((u_char *)ASSET_GROLLEN, &sndMonk);
    sound_load_vag((u_char *)ASSET_AUTSCH, &sndOuch);
    sound_load_vag((u_char *)ASSET_OHNMACHT, &sndFaint);
    sound_load_vag((u_char *)ASSET_VERBINDEN, &sndBandage);
    sound_load_vag((u_char *)ASSET_AUFHEBEN, &sndPickup);
    sound_load_vag((u_char *)ASSET_GLUECKAUF, &sndGlueckauf);
    sound_load_vag((u_char *)ASSET_SIGNAL, &sndCage);
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_OEL, &sndOil);
    sound_load_vag((u_char *)ASSET_ROLLEN, &sndCart);
    sound_load_vag((u_char *)ASSET_SEITE, &sndPage);
}

static void title_enter(int reload)
{
    state = S_TITLE;
    menuSel = haveSave ? 1 : 0;
    lvl = 0;
    L = &crLevels[0];
    /* Spielstand frisch von der Karte (fuer FORTSETZEN); als Kulisse Sohle 1 wie neu */
    if (haveSave && reload) card_load(CARD_SLOT1, &saveFile, &save, sizeof save);
    else {
        int i;
        for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
    }
    {
        u_char keep = save.lv[0].visited;
        save.lv[0].visited = 0;
        px = 3; py = 5; pdir = DE;
        level_load(0);
        save.lv[0].visited = keep;
    }
    msgTime = 0;
    music_play(&trackTitle, 1);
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
    r3d_set_center(160, 92);
    r3d_set_projection(190);
    r3d_set_near(10);
    r3d_set_clip(1);
    gfx_set_clear_color(0, 0, 0);
    sNames = gfx_text_open(4, 190, 312, 8);
    sMsg = gfx_text_open(16, 150, 288, 16);
    sPanel = gfx_text_open(32, 32, 256, 120);

    haveSave = card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == 1;
    title_enter(0);

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        if (steps > 2) steps = 2;
        input_latch();

        switch (state) {
        case S_TITLE:
        case S_STORY:
            frame += steps;
            title_camera();
            if (state == S_TITLE) title_input();
            else if (pressed(PADRdown) || pressed(PADstart)) {
                sound_fx(&sndPage, 0x2800);
                if (++storyPage > 3) {
                    game_new();
                    state = S_PLAY;
                    padNew = 0;
                }
            }
            for (i = 0; i < steps; i++) fx_update();
            draw_world();
            if (state == S_TITLE) draw_title();
            else if (state == S_STORY) draw_story();
            break;
        case S_PLAY:
            for (i = 0; i < steps && state == S_PLAY; i++) {
                frame++;
                play_step();
                if (fadeTo >= 0 && ++fadeT >= 16) level_switch();
                else if (fadeTo < 0 && fadeT > 0 && fadeDir) { fadeT -= 2; if (fadeT <= 0) { fadeT = 0; fadeDir = 0; } }
            }
            if (state == S_PLAY) {
                if (pressed(PADstart)) { state = S_PAUSE; music_pause(); sound_fx(&sndMove, 0x2000); }
                else if (pressed(PADselect)) { state = S_MAP; sound_fx(&sndPage, 0x2400); }
            }
            camera_update();
            draw_world();
            draw_hud();
            if (fadeT) blend_rect(0, 0, 320, 240, fadeT * 16, fadeT * 16, fadeT * 16, 2, 0);
            break;
        case S_PAUSE:
            if (pressed(PADstart)) { state = S_PLAY; music_resume(); }
            else if (pressed(PADselect)) { title_enter(1); break; }
            camera_update();
            draw_world();
            draw_hud();
            draw_pause();
            break;
        case S_MAP:
            frame += steps;
            if (pressed(PADselect) || pressed(PADRdown) || pressed(PADRright) || pressed(PADstart)) state = S_PLAY;
            draw_map();
            break;
        case S_NOTE:
            if (pressed(PADRdown) || pressed(PADRright) || pressed(PADstart)) state = S_PLAY;
            camera_update();
            draw_world();
            draw_hud();
            draw_note();
            break;
        case S_REST:
            rest_input();
            camera_update();
            draw_world();
            draw_hud();
            if (state == S_REST) draw_rest();
            break;
        case S_DEAD:
            endT += steps;
            for (i = 0; i < steps; i++) { frame++; fx_update(); party_update(); }
            if (endT > 60 && pressed(PADRdown)) {
                if (haveSave && card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK) game_load();
                else game_new();
                state = S_PLAY;
                break;
            }
            camera_update();
            draw_world();
            draw_hud();
            draw_dead();
            break;
        case S_END:
            endT += steps;
            if (endT > 120 && (pressed(PADRdown) || pressed(PADstart))) { title_enter(1); break; }
            draw_end();
            break;
        }
#ifdef CRAWL_STATS
        FntPrint(gfx_text_debug(), "F%d S%d\n", r3d_faces_drawn(), steps);
#endif
        gfx_frame_end();
    }
    return 0;
}
