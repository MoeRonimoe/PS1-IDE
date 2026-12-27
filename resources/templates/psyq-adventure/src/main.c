/*
 * WURZELTEMPEL - Action-Adventure in 3D - Vorlage der PS1 IDE
 *
 * Die Quelle des Dorfes ist versiegt: unter dem alten Tempel waechst die Dornwurz und trinkt
 * ihr Wasser. Fenn steigt mit einem kurzen Schwert hinab, loest die Raetsel der Tempelhueter,
 * findet den Glutstab und den grossen Schluessel und stellt sich der Dornwurz im Wurzelherz.
 *
 * Steuerung:  Steuerkreuz = laufen (8 Richtungen), X = Schwert / lesen / oeffnen,
 *             Kreis = Rolle (kurz unverwundbar), Quadrat = Feuerball (mit dem Glutstab),
 *             START = Pause mit Karte und Speichern
 *
 * Was hier gezeigt wird:
 *   - Raeume als Text-Karten (13 x 9 Kacheln), daraus baut das Spiel zur Laufzeit ein Mesh mit
 *     Boden, Waenden und Gruben, texturiert aus einem Kachel-Atlas. Das Licht der Fackeln wird
 *     in die Eckfarben gebacken und neu gerechnet, sobald eine Fackel angeht oder ausgeht
 *   - feste, schraeg von oben blickende Kamera, die Fenn im Raum folgt und beim Wechsel durch
 *     eine Tuer weich in den Nachbarraum gleitet (beide Raeume werden dann gezeichnet)
 *   - Kollision eines Kreises (als Quadrat) mit den Kacheln, Rutschen an Kanten, Gruben,
 *     Stacheln, Bloecke schieben, Druckplatten, Truhen, Schluessel- und Wurzeltueren, Gitter,
 *     die sich hinter Fenn schliessen, bis der Raum geschafft ist
 *   - Echtzeitkampf: Schwerthieb mit Trefferbogen, Rolle mit Unverwundbarkeit, Feuerball,
 *     Rueckstoss; Gegner mit kleinen Zustandsautomaten (Moosling huepft, Dornkaefer rennt los
 *     und ist vorne gepanzert, Irrlicht schwebt, schiesst und blaest Fackeln aus)
 *   - Endgegner aus mehreren Teilen: vier Ranken (Segmente entlang einer Kurve), die man mit
 *     Feuer verbrennt, dann oeffnet sich die Bluete und der Kern ist verwundbar
 *   - Fenn hat Bones (skel.h), Posen als Tabellen in Grad, weich ueberblendet
 *   - Lebenstropfen, Karte des Tempels, Textfenster, Spielstand auf der Memory Card,
 *     Musik als XA, Sounds als VAG
 *
 * Einheiten: 100 = 1 Meter, eine Kachel ist 128 breit. y zeigt nach UNTEN (oben ist negativ).
 * Winkel: 4096 = 360 Grad, 0 = Norden (+z, auf dem Bildschirm oben), 1024 = Osten (+x).
 * Jeder Raum hat eigene Koordinaten mit (0, 0) in der Mitte. Die Spiellogik laeuft mit 60
 * Schritten pro Sekunde (gfx_frame_vblanks), auch wenn ein Bild einmal laenger braucht.
 */
#include <sys/types.h>
#include "assets.h"
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"

#define iabs(a) ((a) < 0 ? -(a) : (a))
#define DEG(d)  (((d) * 91) >> 3)           /* Grad -> Winkel (4096 = 360 Grad) */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned long rndState = 20261228;
static int rnd(int n)
{
    rndState = rndState * 1103515245 + 12345;
    return (int)((rndState >> 16) & 0x7fff) % n;
}

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

/* Laenge eines Vektors (x, z) */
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
static int dist2d(long dx, long dz) { return isqrt((unsigned long)(dx * dx + dz * dz)); }

/* ================================================================== der Tempel */

#define T      128                  /* eine Kachel                      */
#define RW     13                   /* Kacheln pro Raum: Breite ...      */
#define RH     9                    /* ... und Tiefe                     */
#define ROOMS  9
#define HALF_W (RW * T / 2)         /* 832: Rand des Raumes in x         */
#define HALF_H (RH * T / 2)         /* 576: Rand des Raumes in z         */

/* Kachel -> Mitte in Raumkoordinaten (Spalte 0 = Westen, Zeile 0 = Norden) */
#define TILE_X(c) ((c) * T - HALF_W + T / 2)
#define TILE_Z(r) (HALF_H - (r) * T - T / 2)

/* Raumkoordinaten -> Kachel (ausserhalb: -1 oder RW/RH) */
static int tile_c(long x) { long v = x + HALF_W; return v < 0 ? -1 : v >= RW * T ? RW : (int)(v >> 7); }
static int tile_r(long z) { long v = HALF_H - z; return v < 0 ? -1 : v >= RH * T ? RH : (int)(v >> 7); }

/* Die Karten:  # Wand   . Boden   : Weg   (Leerzeichen) Grube   ^ Stacheln   O Druckplatte
 *              B Block zum Schieben   T Fackel (aus)   t Fackel (brennt)   C Truhe
 *              c Truhe, die erst nach dem Ereignis des Raumes erscheint   J Krug   , Gras
 *              S Saeule   * Baum   P Steintafel   Q Quelle (Brunnen)   + Tuer (siehe doors[])
 *              m Moosling   b Dornkaefer   i Irrlicht   X Panzerkaefer   Z Dornwurz   @ Start
 * Tueren liegen immer in der Mitte einer Seite: Norden (6,0), Osten (12,4), Sueden (6,8),
 * Westen (0,4). */
static const char *const roomMap[ROOMS][RH] = {
    {   /* 0 vor dem Tempel */
        "**####+####**",
        "*,,S..:..S,,*",
        "*,....:....,*",
        "*.....:.....*",
        "*.Q...:...m.*",
        "*,....:.P..,*",
        "*,,...@...,,*",
        "**,,.....,,**",
        "*************",
    },
    {   /* 1 Vorhalle */
        "######+######",
        "#t.........t#",
        "#..S.....S..#",
        "#...........#",
        "#J...m.m...J#",
        "#...........#",
        "#..S..P..S..#",
        "#JJ.......JJ#",
        "######+######",
    },
    {   /* 2 Brunnenhalle */
        "######+######",
        "#t.........t#",
        "#.SS.....SS.#",
        "#.....b.....#",
        "+.....Q.....+",
        "#...........#",
        "#.SS..b..SS.#",
        "#t..J...J..t#",
        "######+######",
    },
    {   /* 3 Steinkammer: den Block auf die Platte schieben */
        "######+######",
        "#t..S...S..t#",
        "#.........O.#",
        "#...........#",
        "#...B.......+",
        "#...........#",
        "#.P.....m...#",
        "#t..J...J..t#",
        "#############",
    },
    {   /* 4 Panzerhalle: der Panzerkaefer bewacht den Glutstab */
        "######+######",
        "#t.........t#",
        "#...........#",
        "#..S.....S..#",
        "+.....X.....#",
        "#..S.....S..#",
        "#.....c.....#",
        "#t.........t#",
        "#############",
    },
    {   /* 5 Moosgruft: alle Gegner besiegen */
        "#############",
        "#t.........t#",
        "#..m.....m..#",
        "#....S.S....#",
        "#.b...c.....#",
        "#....S.S....#",
        "#.....i.....#",
        "#t.........t#",
        "######+######",
    },
    {   /* 6 Grubensaal: ein Block fuellt die Grube vor der Truhe */
        "######+######",
        "#t.^...^. .C#",
        "#......B. ..#",
        "#  ..^.^.   #",
        "#  .........+",
        "#  ^.......^#",
        "#t   ...   t#",
        "#.  ^...^  .#",
        "######+######",
    },
    {   /* 7 Fackelsaal: vier Fackeln zugleich entzuenden */
        "#############",
        "#T....S....T#",
        "#...........#",
        "#..i.....i..#",
        "+.....c.....#",
        "#...........#",
        "#.....P.....#",
        "#T.........T#",
        "######+######",
    },
    {   /* 8 Wurzelherz: die Dornwurz */
        "#############",
        "#t.........t#",
        "#...........#",
        "#...........#",
        "#.....Z.....#",
        "#...........#",
        "#...........#",
        "#t.........t#",
        "######+######",
    },
};

/* Lage der Raeume auf der Karte des Tempels (Spalte, Zeile; Zeile 0 = Norden) */
static const signed char roomGrid[ROOMS][2] = {
    {1, 4}, {1, 3}, {1, 2}, {0, 2}, {2, 2}, {0, 1}, {1, 1}, {2, 1}, {1, 0},
};

enum { ST_OUTDOOR, ST_TEMPLE, ST_HEART };
typedef struct {
    const char *name;
    char        style, ambient;     /* Grundhelligkeit (128 = volles Licht)  */
    char        chest;              /* Inhalt der Truhe                       */
    char        music;              /* 0 Titel, 1 Tempel, 2 Endgegner          */
} RoomDef;

enum { IT_NONE, IT_KEY, IT_ROD, IT_BIGKEY, IT_SEED };

static const RoomDef roomDefs[ROOMS] = {
    { "VOR DEM TEMPEL", ST_OUTDOOR, 124, IT_NONE,   0 },
    { "VORHALLE",       ST_TEMPLE,   72, IT_NONE,   1 },
    { "BRUNNENHALLE",   ST_TEMPLE,   72, IT_NONE,   1 },
    { "STEINKAMMER",    ST_TEMPLE,   66, IT_NONE,   1 },
    { "PANZERHALLE",    ST_TEMPLE,   62, IT_ROD,    1 },
    { "MOOSGRUFT",      ST_TEMPLE,   56, IT_KEY,    1 },
    { "GRUBENSAAL",     ST_TEMPLE,   62, IT_SEED,   1 },
    { "FACKELSAAL",     ST_TEMPLE,   30, IT_BIGKEY, 1 },
    { "WURZELHERZ",     ST_HEART,    58, IT_NONE,   2 },
};

/* Tueren: Raum a (Seite sa) <-> Raum b (Seite sb). Seiten: 0 Norden, 1 Osten, 2 Sueden, 3 Westen.
   shut: in diesem Raum schliesst sich die Tuer hinter Fenn, bis der Raum geschafft ist */
enum { SIDE_N, SIDE_E, SIDE_S, SIDE_W };
enum { DK_OPEN, DK_KEY, DK_BIGKEY, DK_ROOTS, DK_BARS };
typedef struct { signed char a, sa, b, sb, kind, shut; } DoorDef;

#define DOORS 9
static const DoorDef doors[DOORS] = {
    { 0, SIDE_N, 1, SIDE_S, DK_OPEN,   -1 },
    { 1, SIDE_N, 2, SIDE_S, DK_OPEN,   -1 },
    { 2, SIDE_W, 3, SIDE_E, DK_OPEN,   -1 },
    { 2, SIDE_E, 4, SIDE_W, DK_KEY,     4 },
    { 2, SIDE_N, 6, SIDE_S, DK_ROOTS,  -1 },
    { 3, SIDE_N, 5, SIDE_S, DK_BARS,    5 },    /* das Gitter oeffnet die Platte in Raum 3 */
    { 4, SIDE_N, 7, SIDE_S, DK_ROOTS,  -1 },
    { 7, SIDE_W, 6, SIDE_E, DK_OPEN,   -1 },
    { 6, SIDE_N, 8, SIDE_S, DK_BIGKEY,  8 },
};
#define DOOR_PLATE 5                /* diese Tuer oeffnet sich mit dem Ereignis von Raum 3 */

static const signed char sideTile[4][2] = { {6, 0}, {12, 4}, {6, 8}, {0, 4} };

/* ---------------------------------------------------------------- Texte */

static const char *const tabletText[ROOMS] = {
    "WURZELTEMPEL. WER DIE QUELLE\n\nSUCHT, FOLGE DEN WURZELN\n\nHINAB IN DIE TIEFE.",
    "HIER WACHTEN DIE HUETER DER\n\nQUELLE. IHRE SCHAETZE LIEGEN\n\nHINTER VERSCHLOSSENEN TUEREN.",
    0,
    "EIN SCHWERER STEIN AUF DER\n\nPLATTE OEFFNET DAS GITTER.\n\nHINAUSGEHEN SETZT IHN ZURUECK.",
    0, 0, 0,
    "VIER FEUER MUESSEN ZUGLEICH\n\nBRENNEN. DOCH DIE IRRLICHTER\n\nFRESSEN JEDE FLAMME.",
    0,
};

static const char *const itemText[5] = {
    0,
    "EIN KLEINER SCHLUESSEL!\n\nER OEFFNET EINE VERSCHLOSSENE\n\nTUER IM TEMPEL.",
    "DER GLUTSTAB! QUADRAT WIRFT\n\nEINEN FEUERBALL: ER ENTZUENDET\n\nFACKELN UND BRENNT WURZELN WEG.",
    "DER GROSSE SCHLUESSEL!\n\nER OEFFNET DAS SCHWERE TOR\n\nZUM WURZELHERZ.",
    "EIN LEBENSKERN!\n\nDU HAST JETZT EINEN TROPFEN\n\nLEBEN MEHR.",
};

static const char *const doorText[5] = {
    0,
    "VERSCHLOSSEN. DU BRAUCHST\n\nEINEN KLEINEN SCHLUESSEL.",
    "EIN SCHWERES TOR MIT EINEM\n\nGROSSEN SCHLOSS.",
    "DICHTE WURZELN. MIT DEM\n\nSCHWERT KOMMST DU NICHT DURCH.",
    "EIN GITTER. IRGENDWO MUSS ES\n\nEINEN MECHANISMUS GEBEN.",
};

/* ================================================================== Spielstand */

#define SAVE_VERSION 1
typedef struct {
    u_char  version, room, maxHp, keys;
    u_char  rod, bigKey, won, pad;
    u_short doorsOpen;              /* Bit je Tuer: aufgeschlossen, verbrannt, geoeffnet */
    u_short done;                   /* Bit je Raum: Ereignis geschafft                  */
    u_short chests;                 /* Bit je Raum: Truhe geoeffnet                     */
    u_short visited;                /* Bit je Raum: schon betreten (Karte)              */
    short   x, z;                   /* Eintrittspunkt im Raum                           */
} SaveData;

static SaveData save;
static int hasSave, cardMsg, cardMsgT, cardRoom, cardWon;
static const CardSave saveFile = { "BESLES-99999WURZELTP", "WURZELTEMPEL", (u_long *)ASSET_ICON };

#define HAS(bits, i) (((bits) >> (i)) & 1)

/* ================================================================== Assets */

enum { M_FENN, M_FACKEL, M_TRUHE, M_DECKEL, M_KRUG, M_BLOCK, M_RAHMEN, M_GITTER, M_TUER, M_BOSSTUER,
       M_WURZELN, M_SCHLUESSEL, M_GROSSERSCHLUESSEL, M_GLUTSTAB, M_LEBENSKERN, M_BEERE, M_GRAS,
       M_STACHELN, M_PLATTE, M_QUELLE, M_TAFEL, M_QUELLSTEIN, M_MOOSLING, M_KAEFER, M_PANZERKAEFER,
       M_IRRLICHT, M_WURZSTOCK, M_BLUETE, M_KERN, M_RANKE, M_SAEULE, M_TANNE, M_LAUBBAUM, M_COUNT };

static Mesh meshes[M_COUNT];
static GfxTexture tileTex, fxTex, hudTex, logoTex;
static SoundSample sndSchwert, sndTreffer, sndKlirr, sndRolle, sndFeuer, sndZuenden, sndBrennen,
                   sndAutsch, sndSturz, sndKrug, sndGras, sndSchieben, sndKlick, sndTuer, sndTruhe,
                   sndFund, sndAufheben, sndSchluessel, sndPuff, sndSchrei, sndRaetsel,
                   sndMove, sndSelect, sndBack, sndDeny, sndText;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackTemple = XATRACK_TEMPEL;
static const XaTrack trackBoss = XATRACK_BOSS;
static const XaTrack trackEnd = XATRACK_ENDE;
static int musicOn = -1;

static int txtDbg;

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

static void music(int which)    /* 0 Titel, 1 Tempel, 2 Endgegner, 3 Ende, -1 aus */
{
    if (musicOn == which) return;
    music_stop();
    if (which == 0) music_play(&trackTitle, 1);
    if (which == 1) music_play(&trackTemple, 1);
    if (which == 2) music_play(&trackBoss, 1);
    if (which == 3) music_play(&trackEnd, 1);
    musicOn = which;
}

/* ================================================================== Effekte */

/* Ausschnitte aus fx.png (grau, wird eingefaerbt und addiert): u, v, Groesse */
enum { C_GLOW, C_SPARK, C_FLAME, C_PUFF, C_RING, C_ARC, C_LEAF, C_DROP, C_SHARD, C_ORB };
static const u_char cells[10][3] = {
    {0, 0, 32}, {32, 0, 16}, {48, 0, 16}, {32, 16, 16}, {48, 16, 16},
    {0, 32, 32}, {32, 32, 16}, {48, 32, 16}, {32, 48, 16}, {48, 48, 16},
};

typedef struct {
    long   x, y, z;               /* 1/16 Einheiten   */
    short  vx, vy, vz, grav;
    short  life, t, size, grow;
    u_char cell, mode, r, g, b;
} Fx;
#define MAX_FX 120
static Fx fxs[MAX_FX];

/* mode 1 = Licht (addieren), 2 = Schatten (abziehen) */
static Fx *fx_add(int cell, long x, long y, long z, int vx, int vy, int vz, int life, int size, int grow,
                  int r, int g, int b, int mode)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (f->life) continue;
        f->x = x << 4; f->y = y << 4; f->z = z << 4;
        f->vx = (short)vx; f->vy = (short)vy; f->vz = (short)vz; f->grav = 0;
        f->life = (short)life; f->t = 0; f->size = (short)size; f->grow = (short)grow;
        f->cell = (u_char)cell; f->mode = (u_char)mode;
        f->r = (u_char)r; f->g = (u_char)g; f->b = (u_char)b;
        return f;
    }
    return 0;
}

/* wie fx_add, mit Schwerkraft (Splitter, Blaetter) */
static void fx_drop(int cell, long x, long y, long z, int vx, int vy, int vz, int grav, int life, int size,
                    int r, int g, int b, int mode)
{
    Fx *f = fx_add(cell, x, y, z, vx, vy, vz, life, size, 0, r, g, b, mode);
    if (f) f->grav = (short)grav;
}

static void fx_update(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        if (!f->life) continue;
        f->x += f->vx; f->y += f->vy; f->z += f->vz;
        f->vy += f->grav;
        if (f->grav && f->y > 0) { f->y = 0; f->vx /= 2; f->vz /= 2; f->vy = (short)(-f->vy / 3); }
        if (++f->t >= f->life) f->life = 0;
    }
}

/* Billboard aus fx.png, halbe Groesse in Welteinheiten */
static void fx_quad(const VECTOR *pos, int size, int cell, int r, int g, int b, int mode, int bias)
{
    int sx, sy, w, u, v, sz, z = r3d_project(pos, &sx, &sy);
    POLY_FT4 *p;
    if (z < 24 || z > 9000) return;
    w = size * r3d_projection() / z;
    if (w < 1) w = 1;
    if (w > 200) w = 200;
    if (sx + w < 0 || sx - w > GFX_SCREEN_W || sy + w < 0 || sy - w > GFX_SCREEN_H) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u = fxTex.u + cells[cell][0];
    v = fxTex.v + cells[cell][1];
    sz = cells[cell][2];
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx - w, sy - w, sx + w, sy - w, sx - w, sy + w, sx + w, sy + w);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(z + bias > 0 ? z + bias : 0), p);
}

/* Schwertbogen: der Ausschnitt C_ARC liegt flach auf dem Boden, gedreht in Blickrichtung.
   Zeichnet ein Viereck aus vier projizierten Punkten. */
static void fx_flat(const VECTOR *c, int size, int angle, int cell, int r, int g, int b, int mode)
{
    static const signed char corner[4][2] = { {-1, 1}, {1, 1}, {-1, -1}, {1, -1} };
    int sx[4], sy[4], i, zs = 0, zi, u, v, sz, cs = icos(angle), sn = isin(angle);
    POLY_FT4 *p;
    for (i = 0; i < 4; i++) {
        VECTOR q;
        long lx = corner[i][0] * size, lz = corner[i][1] * size;    /* lokal: +z = vorne */
        q.vx = c->vx + ((lx * cs + lz * sn) >> 12);
        q.vy = c->vy;
        q.vz = c->vz + ((-lx * sn + lz * cs) >> 12);
        zi = r3d_project(&q, &sx[i], &sy[i]);
        if (zi <= 0) return;
        zs += zi;
    }
    zs >>= 2;
    if (zs < 24) return;
    p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    u = fxTex.u + cells[cell][0];
    v = fxTex.v + cells[cell][1];
    sz = cells[cell][2];
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setXY4(p, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2], sx[3], sy[3]);
    setUV4(p, u, v, u + sz - 1, v, u, v + sz - 1, u + sz - 1, v + sz - 1);
    p->tpage = (fxTex.tpage & ~0x60) | (mode << 5);
    p->clut = fxTex.clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + r3d_ot_index(zs - 60 > 0 ? zs - 60 : 0), p);
}

static void fx_draw(void)
{
    int i;
    for (i = 0; i < MAX_FX; i++) {
        Fx *f = &fxs[i];
        VECTOR p;
        int k, s;
        if (!f->life) continue;
        k = 4096 - (f->t << 12) / f->life;             /* 4096 -> 0 */
        if (f->t < 3) k = (k * (f->t + 1)) / 4;         /* weich einblenden */
        s = f->size + ((f->grow * f->t) >> 4);
        if (s < 1) continue;
        p.vx = f->x >> 4; p.vy = f->y >> 4; p.vz = f->z >> 4;
        fx_quad(&p, s, f->cell, (f->r * k) >> 12, (f->g * k) >> 12, (f->b * k) >> 12, f->mode, -20);
    }
}

/* Rauchwolke und Funken: ein Gegner verschwindet, ein Krug zerbricht ... */
static void fx_puff(long x, long y, long z, int n, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++)
        fx_add(C_PUFF, x + rnd(40) - 20, y - rnd(30), z + rnd(40) - 20, rnd(41) - 20, -rnd(24) - 6, rnd(41) - 20,
               24 + rnd(12), 22 + rnd(10), 8, r, g, b, 1);
}

static void fx_sparks(long x, long y, long z, int n, int r, int g, int b)
{
    int i;
    for (i = 0; i < n; i++)
        fx_add(C_SPARK, x, y, z, rnd(97) - 48, -rnd(70) - 10, rnd(97) - 48, 14 + rnd(10), 10 + rnd(6), -4, r, g, b, 1);
}

/* Lichtblitz ueber den ganzen Bildschirm (addiert) */
static int flashT, flashR, flashG, flashB;
static void flash(int frames, int r, int g, int b) { flashT = frames; flashR = r; flashG = g; flashB = b; }

static void light_rect(int r, int g, int b)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, 0, 0);
    setWH(t, GFX_SCREEN_W, GFX_SCREEN_H);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + 12, t);
    setDrawTPage(tp, 0, 1, getTPage(0, 1, 0, 0));
    addPrim(gfx_ot() + 12, tp);
}

static int shakeT;

/* ================================================================== Raeume zur Laufzeit */

enum { F_FLOOR, F_PATH, F_WALL, F_PIT, F_SPIKE, F_PLATE, F_DOOR, F_TREE };
enum { PR_TORCH, PR_CHEST, PR_JAR, PR_BLOCK, PR_STATUE, PR_TREE, PR_GRASS, PR_TABLET, PR_SPRING,
       PR_STONE, PR_SPIKES, PR_PLATE };

typedef struct {
    char  kind, c, r, state;      /* state: Fackel 1 = brennt, Truhe 1 = offen, Krug/Gras/Block 0 = weg */
    char  hidden, var;            /* hidden: erscheint erst mit dem Ereignis des Raumes             */
    short t;                      /* Animation: Truhe oeffnet, Block rutscht, Fackel brennt noch t  */
    short x, z;                   /* Mitte in Raumkoordinaten (ein rutschender Block bewegt sich)   */
    short fromX, fromZ;           /* Block: Start der Bewegung                                       */
} Prop;

enum { EN_MOOS, EN_KAEFER, EN_IRR, EN_PANZER };

typedef struct {
    char  kind, alive, hp, state;
    long  x, z;
    short y, face, t, hurt, stun, inv;
    short kx, kz;                 /* Rueckstoss (Einheiten pro Schritt)          */
    short dx, dz;                 /* Laufrichtung (Einheiten pro Schritt)         */
    short gone;                   /* verschwindet: 1..24                           */
    short phase;                  /* Bewegung (Huepfen, Schweben)                  */
    signed char swing, target;    /* letzter Schwerthieb, der traf; Ziel-Fackel   */
} Enemy;

#define MAX_PROPS 56
#define MAX_EN 8
#define LEVELS 6
#define GRIDV ((RW + 1) * (RH + 1))
#define MAX_FLOORF 240
#define MAX_WALLF 300

typedef struct { u_char r, g, b, pad; } Rgb;

typedef struct {
    int         id;                       /* Raumnummer oder -1                  */
    u_char      floor[RH][RW];
    signed char obj[RH][RW];              /* Index in props[] oder -1             */
    signed char door[4];                  /* Tuer je Seite oder -1                */
    short       doorOpen[4];              /* 0 = zu .. 32 = offen (Animation)     */
    Prop        props[MAX_PROPS];
    int         nprops;
    Enemy       en[MAX_EN];
    int         nen, boss;
    long        startX, startZ;           /* '@' der Karte                        */
    SVECTOR     verts[LEVELS * GRIDV];
    PsmFace     floorF[MAX_FLOORF], wallF[MAX_WALLF];
    int         nfloor, nwall;
    Mesh        floorMesh, wallMesh;
    Rgb         light[RH + 1][RW + 1];    /* Licht an den Ecken der Kacheln       */
} Room;

static Room roomSlots[2];
static Room *cur = &roomSlots[0], *nxt = &roomSlots[1];

/* Hoehen der Eckpunkte: Boden, Nordwand, Seitenwaende, Wand im Raum, Suedwand (niedrig, damit
   sie Fenn nicht verdeckt), Grund der Gruben */
static const short levelY[LEVELS] = { 0, -200, -168, -120, -44, 220 };
enum { LV_FLOOR, LV_NORTH, LV_SIDE, LV_INNER, LV_SOUTH, LV_PIT };

static int vid(int level, int c, int r) { return level * GRIDV + r * (RW + 1) + c; }

static int wall_level(int c, int r)
{
    if (r == RH - 1) return LV_SOUTH;
    if (r == 0) return LV_NORTH;
    if (c == 0 || c == RW - 1) return LV_SIDE;
    return LV_INNER;
}

/* Kacheln im Atlas kacheln.png (8 je Zeile, 32 x 32) */
enum { TX_STONE, TX_CRACK, TX_MOSS, TX_HEART, TX_GRASS, TX_FLOWERS, TX_PATH, TX_RUNE,
       TX_WALLTOP, TX_WALL, TX_WALLMOSS, TX_CLIFFTOP, TX_CLIFF, TX_FRONT, TX_PITSIDE, TX_WATER };

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

static int is_wall(const Room *rm, int c, int r)
{
    if (c < 0 || r < 0 || c >= RW || r >= RH) return 0;
    return rm->floor[r][c] == F_WALL;
}

static int is_pit(const Room *rm, int c, int r)
{
    if (c < 0 || r < 0 || c >= RW || r >= RH) return 0;
    return rm->floor[r][c] == F_PIT;
}

/* ---------------------------------------------------------------- Licht */

static int torch_lit(const Prop *p) { return p->kind == PR_TORCH && p->state; }

static void room_light(Room *rm)
{
    const RoomDef *d = &roomDefs[rm->id];
    int a = d->ambient, c, r, i;
    if (rm->id == 7 && HAS(save.done, 7)) a = 60;          /* der Fackelsaal ist hell, wenn er geloest ist */
    for (r = 0; r <= RH; r++) {
        for (c = 0; c <= RW; c++) {
            long x = c * T - HALF_W, z = HALF_H - r * T;
            int lr, lg, lb;
            if (d->style == ST_OUTDOOR) {
                /* draussen: warmes Tageslicht, zum Rand hin etwas dunkler (Baeume) */
                int edge = (c == 0 || c == RW || r == 0 || r == RH) ? 26 : 0;
                lr = a - edge; lg = a - edge; lb = a - 8 - edge;
            } else {
                lr = (a * 7) >> 3; lg = (a * 15) >> 4; lb = a;   /* kuehles Grundlicht */
            }
            for (i = 0; i < rm->nprops; i++) {
                const Prop *p = &rm->props[i];
                long dx, dz, d2;
                if (!torch_lit(p)) continue;
                dx = x - p->x; dz = z - p->z;
                d2 = (dx * dx + dz * dz) >> 6;                   /* R = 4.5 Kacheln: 576^2 / 64 */
                if (d2 < 5184) {
                    int k = (int)(((5184 - d2) << 8) / 5184);
                    k = (k * k) >> 8;
                    lr += (120 * k) >> 8; lg += (86 * k) >> 8; lb += (44 * k) >> 8;
                }
            }
            rm->light[r][c].r = (u_char)clampi(lr, 0, 220);
            rm->light[r][c].g = (u_char)clampi(lg, 0, 220);
            rm->light[r][c].b = (u_char)clampi(lb, 0, 220);
        }
    }
}

static Rgb shade_rgb(const Rgb *l, int k)      /* k: 256 = gleich */
{
    Rgb o;
    o.r = (u_char)((l->r * k) >> 8); o.g = (u_char)((l->g * k) >> 8); o.b = (u_char)((l->b * k) >> 8); o.pad = 0;
    return o;
}

/* ---------------------------------------------------------------- Mesh des Raumes */

static void face_add(Room *rm, int wall, int v0, int v1, int v2, int v3, int cell,
                     Rgb l0, Rgb l1, Rgb l2, Rgb l3, int flipU)
{
    PsmFace *f;
    int u = (cell & 7) * 32, v = (cell >> 3) * 32, u1 = u + 31;
    if (wall) { if (rm->nwall >= MAX_WALLF) return; f = &rm->wallF[rm->nwall++]; }
    else { if (rm->nfloor >= MAX_FLOORF) return; f = &rm->floorF[rm->nfloor++]; }
    mesh_quad(f, v0, v1, v2, v3, l0.r, l0.g, l0.b);
    mesh_face_color(f, 1, l1.r, l1.g, l1.b);
    mesh_face_color(f, 2, l2.r, l2.g, l2.b);
    mesh_face_color(f, 3, l3.r, l3.g, l3.b);
    if (flipU) { int t = u; u = u1; u1 = t; }
    mesh_face_uv(f, u, v, u1, v, u, v + 31, u1, v + 31, 96, 92, 86);
}

static int floor_cell(const Room *rm, int c, int r)
{
    int h = hash2(c + rm->id * 17, r * 3 + rm->id), style = roomDefs[rm->id].style;
    if (rm->floor[r][c] == F_PATH) return TX_PATH;
    if (style == ST_OUTDOOR) return h < 70 ? TX_FLOWERS : TX_GRASS;
    if (style == ST_HEART) return (c == 6 && r == 4) ? TX_RUNE : h < 60 ? TX_STONE : TX_HEART;
    if (rm->floor[r][c] == F_DOOR) return TX_STONE;
    return h < 36 ? TX_CRACK : h < 70 ? TX_MOSS : TX_STONE;
}

/* eine Seitenflaeche einer Wand von der Hoehe lo bis hi (Eckpunkte a = links, b = rechts,
   von aussen gesehen; Hoehen als Ebenen) */
static void wall_side(Room *rm, int ca, int ra, int cb, int rb, int lo, int hi, int cell)
{
    Rgb ta = rm->light[ra][ca], tb = rm->light[rb][cb];
    Rgb ba = shade_rgb(&ta, lo == LV_FLOOR ? 150 : 220), bb = shade_rgb(&tb, lo == LV_FLOOR ? 150 : 220);
    face_add(rm, 1, vid(hi, ca, ra), vid(hi, cb, rb), vid(lo, ca, ra), vid(lo, cb, rb), cell, ta, tb, ba, bb, 0);
}

static void room_mesh(Room *rm)
{
    int c, r, lv, style = roomDefs[rm->id].style;
    int top = style == ST_OUTDOOR ? TX_CLIFFTOP : TX_WALLTOP;
    rm->nfloor = rm->nwall = 0;
    for (lv = 0; lv < LEVELS; lv++)
        for (r = 0; r <= RH; r++)
            for (c = 0; c <= RW; c++) {
                SVECTOR *v = &rm->verts[vid(lv, c, r)];
                v->vx = (short)(c * T - HALF_W);
                v->vy = levelY[lv];
                v->vz = (short)(HALF_H - r * T);
                v->pad = 0;
            }
    for (r = 0; r < RH; r++) {
        for (c = 0; c < RW; c++) {
            int f = rm->floor[r][c];
            Rgb l0 = rm->light[r][c], l1 = rm->light[r][c + 1], l2 = rm->light[r + 1][c], l3 = rm->light[r + 1][c + 1];
            if (f == F_WALL) {
                int h = wall_level(c, r), side, nh;
                int sideCell = style == ST_OUTDOOR ? (r == 0 ? TX_FRONT : TX_CLIFF) : (hash2(c, r + rm->id) < 80 ? TX_WALLMOSS : TX_WALL);
                face_add(rm, 1, vid(h, c, r), vid(h, c + 1, r), vid(h, c, r + 1), vid(h, c + 1, r + 1), top,
                         shade_rgb(&l0, 290), shade_rgb(&l1, 290), shade_rgb(&l2, 290), shade_rgb(&l3, 290), 0);
                /* Sueden (zur Kamera) */
                if (r == RH - 1 || !is_wall(rm, c, r + 1)) wall_side(rm, c, r + 1, c + 1, r + 1, LV_FLOOR, h, sideCell);
                else if (levelY[nh = wall_level(c, r + 1)] > levelY[h]) wall_side(rm, c, r + 1, c + 1, r + 1, nh, h, sideCell);
                /* Osten und Westen (nach aussen nie sichtbar) */
                for (side = 0; side < 2; side++) {
                    int nc = side ? c - 1 : c + 1;
                    if (nc < 0 || nc >= RW) continue;
                    if (!is_wall(rm, nc, r)) nh = LV_FLOOR;
                    else if (levelY[wall_level(nc, r)] > levelY[h]) nh = wall_level(nc, r);
                    else continue;
                    if (side) wall_side(rm, c, r, c, r + 1, nh, h, sideCell);           /* Westseite: von Westen gesehen links = Norden */
                    else wall_side(rm, c + 1, r + 1, c + 1, r, nh, h, sideCell);        /* Ostseite: links = Sueden */
                }
                continue;
            }
            if (f == F_PIT) {
                Rgb dark = { 0, 0, 0, 0 };
                if (!is_pit(rm, c, r - 1) && r > 0)
                    face_add(rm, 0, vid(LV_FLOOR, c, r), vid(LV_FLOOR, c + 1, r), vid(LV_PIT, c, r), vid(LV_PIT, c + 1, r), TX_PITSIDE, l0, l1, dark, dark, 0);
                if (!is_pit(rm, c - 1, r) && c > 0)
                    face_add(rm, 0, vid(LV_FLOOR, c, r + 1), vid(LV_FLOOR, c, r), vid(LV_PIT, c, r + 1), vid(LV_PIT, c, r), TX_PITSIDE, l2, l0, dark, dark, 0);
                if (!is_pit(rm, c + 1, r) && c < RW - 1)
                    face_add(rm, 0, vid(LV_FLOOR, c + 1, r), vid(LV_FLOOR, c + 1, r + 1), vid(LV_PIT, c + 1, r), vid(LV_PIT, c + 1, r + 1), TX_PITSIDE, l1, l3, dark, dark, 0);
                continue;
            }
            face_add(rm, 0, vid(LV_FLOOR, c, r), vid(LV_FLOOR, c + 1, r), vid(LV_FLOOR, c, r + 1), vid(LV_FLOOR, c + 1, r + 1),
                     floor_cell(rm, c, r), l0, l1, l2, l3, hash2(r, c) & 1);
        }
    }
    mesh_init(&rm->floorMesh, rm->verts, LEVELS * GRIDV, rm->floorF, rm->nfloor);
    mesh_set_texture(&rm->floorMesh, &tileTex);
    mesh_set_sort(&rm->floorMesh, R3D_SORT_FAR, 0);
    mesh_init(&rm->wallMesh, rm->verts, LEVELS * GRIDV, rm->wallF, rm->nwall);
    mesh_set_texture(&rm->wallMesh, &tileTex);
}

/* Licht und Mesh neu (eine Fackel geht an oder aus, eine Grube wird gefuellt) */
static void room_rebuild(Room *rm)
{
    room_light(rm);
    room_mesh(rm);
}

/* ---------------------------------------------------------------- Tueren */

static int door_at(int room, int side)
{
    int d;
    for (d = 0; d < DOORS; d++) {
        if (doors[d].a == room && doors[d].sa == side) return d;
        if (doors[d].b == room && doors[d].sb == side) return d;
    }
    return -1;
}

/* anderer Raum hinter der Tuer d, von Raum room aus gesehen (und seine Seite) */
static int door_other(int d, int room, int *side)
{
    if (doors[d].a == room) { if (side) *side = doors[d].sb; return doors[d].b; }
    if (side) *side = doors[d].sa;
    return doors[d].a;
}

static int shutActive;                  /* Gitter hinter Fenn geschlossen (Raum nicht geschafft) */

/* Ist die Tuer auf dieser Seite des Raumes offen? (ohne Animation) */
static int door_is_open(const Room *rm, int side)
{
    int d = rm->door[side];
    if (d < 0) return 0;
    if (rm == cur && shutActive && doors[d].shut == rm->id) return 0;
    if (doors[d].kind == DK_OPEN) return 1;
    return HAS(save.doorsOpen, d);
}

static int side_of_tile(int c, int r)
{
    int s;
    for (s = 0; s < 4; s++) if (sideTile[s][0] == c && sideTile[s][1] == r) return s;
    return -1;
}

/* ---------------------------------------------------------------- Raum laden */

static int prop_solid(const Prop *p)
{
    if (p->hidden) return 0;
    switch (p->kind) {
    case PR_JAR: case PR_BLOCK: return p->state != 0;
    case PR_GRASS: case PR_SPIKES: case PR_PLATE: return 0;
    default: return 1;
    }
}

static Prop *prop_add(Room *rm, int kind, int c, int r)
{
    Prop *p;
    if (rm->nprops >= MAX_PROPS) return 0;
    p = &rm->props[rm->nprops];
    p->kind = (char)kind; p->c = (char)c; p->r = (char)r;
    p->state = 1; p->hidden = 0; p->var = 0; p->t = 0;
    p->x = p->fromX = (short)TILE_X(c);
    p->z = p->fromZ = (short)TILE_Z(r);
    if (kind != PR_GRASS && kind != PR_SPIKES && kind != PR_PLATE) rm->obj[r][c] = (signed char)rm->nprops;
    rm->nprops++;
    return p;
}

static void enemy_add(Room *rm, int kind, int c, int r);
static void boss_reset(void);

static void room_load(Room *rm, int id)
{
    int c, r, s, plate = -1, block = -1;
    rm->id = id;
    rm->nprops = rm->nen = rm->boss = 0;
    rm->startX = 0; rm->startZ = 0;
    for (r = 0; r < RH; r++) {
        for (c = 0; c < RW; c++) {
            char ch = roomMap[id][r][c];
            Prop *p;
            rm->obj[r][c] = -1;
            rm->floor[r][c] = F_FLOOR;
            switch (ch) {
            case '#': rm->floor[r][c] = F_WALL; break;
            case ' ': rm->floor[r][c] = F_PIT; break;
            case ':': rm->floor[r][c] = F_PATH; break;
            case '+': rm->floor[r][c] = F_DOOR; break;
            case '^': rm->floor[r][c] = F_SPIKE; prop_add(rm, PR_SPIKES, c, r); break;
            case 'O': rm->floor[r][c] = F_PLATE; prop_add(rm, PR_PLATE, c, r); plate = rm->nprops - 1; break;
            case 'T': case 't':
                p = prop_add(rm, PR_TORCH, c, r);
                if (p) { p->var = ch == 't'; p->state = ch == 't' || (id == 7 && HAS(save.done, 7)); }
                break;
            case 'C': case 'c':
                p = prop_add(rm, PR_CHEST, c, r);
                if (p) { p->state = (char)HAS(save.chests, id); p->hidden = ch == 'c' && !HAS(save.done, id); if (p->state) p->t = 30; }
                break;
            case 'J': prop_add(rm, PR_JAR, c, r); break;
            case 'B': prop_add(rm, PR_BLOCK, c, r); block = rm->nprops - 1; break;
            case 'S': prop_add(rm, PR_STATUE, c, r); break;
            case '*': p = prop_add(rm, PR_TREE, c, r); if (p) p->var = (char)(hash2(c, r) & 3); rm->floor[r][c] = F_TREE; break;
            case ',': prop_add(rm, PR_GRASS, c, r); break;
            case 'P': prop_add(rm, PR_TABLET, c, r); break;
            case 'Q': prop_add(rm, PR_SPRING, c, r); break;
            case 'm': enemy_add(rm, EN_MOOS, c, r); break;
            case 'b': enemy_add(rm, EN_KAEFER, c, r); break;
            case 'i': enemy_add(rm, EN_IRR, c, r); break;
            case 'X': enemy_add(rm, EN_PANZER, c, r); break;
            case 'Z': rm->boss = !HAS(save.done, id); break;
            case '@': rm->startX = TILE_X(c); rm->startZ = TILE_Z(r); break;
            }
        }
    }
    /* geschaffte Raeume: keine Gegner mehr in Gruft, Halle und Fackelsaal; der Block liegt auf der Platte */
    if (HAS(save.done, id) && (id == 4 || id == 5 || id == 7)) rm->nen = 0;
    if (HAS(save.done, id) && plate >= 0 && block >= 0) {
        Prop *b = &rm->props[block], *pl = &rm->props[plate];
        rm->obj[(int)b->r][(int)b->c] = -1;
        b->c = pl->c; b->r = pl->r;
        b->x = b->fromX = pl->x; b->z = b->fromZ = pl->z;
        rm->obj[(int)b->r][(int)b->c] = (signed char)block;
        pl->state = 0;                                       /* gedrueckt */
    }
    if (id == 8 && HAS(save.done, 8)) {
        Prop *p = prop_add(rm, PR_STONE, 6, 4);              /* der Quellstein bleibt stehen */
        (void)p;
    }
    for (s = 0; s < 4; s++) {
        rm->door[s] = (signed char)door_at(id, s);
        rm->doorOpen[s] = 0;
    }
    for (s = 0; s < 4; s++) if (door_is_open(rm, s)) rm->doorOpen[s] = 32;
    room_rebuild(rm);
}

/* Raum im Raster: Versatz des Nachbarn in den Koordinaten des Raumes from */
static void room_offset(int from, int to, long *dx, long *dz)
{
    *dx = (long)(roomGrid[to][0] - roomGrid[from][0]) * (RW * T);
    *dz = (long)(roomGrid[from][1] - roomGrid[to][1]) * (RH * T);
}

/* ---------------------------------------------------------------- Kollision mit den Kacheln */

/* fest fuer Fenn? (Wand, Baum, Saeule, zu Tuer, Truhe ...) */
static int solid_at(int c, int r)
{
    int o, f, s;
    if (c < 0 || r < 0 || c >= RW || r >= RH) return 1;
    f = cur->floor[r][c];
    if (f == F_WALL) return 1;
    if (f == F_DOOR) {
        s = side_of_tile(c, r);
        return s < 0 || cur->doorOpen[s] < 32;
    }
    o = cur->obj[r][c];
    return o >= 0 && prop_solid(&cur->props[o]);
}

/* fuer Gegner sind auch Gruben, Stacheln und Tueren fest */
static int blocked_for_enemy(int c, int r)
{
    int f;
    if (solid_at(c, r)) return 1;
    f = cur->floor[r][c];
    return f == F_PIT || f == F_DOOR || f == F_SPIKE;
}

/* Quadrat mit halber Breite h frei? enemy: andere Regeln */
static int box_free(long x, long z, int h, int enemy)
{
    int c0 = tile_c(x - h), c1 = tile_c(x + h - 1), r0 = tile_r(z + h - 1), r1 = tile_r(z - h), c, r;
    for (r = r0; r <= r1; r++)
        for (c = c0; c <= c1; c++)
            if (enemy ? blocked_for_enemy(c, r) : solid_at(c, r)) return 0;
    return 1;
}

static int floor_at(long x, long z)
{
    int c = tile_c(x), r = tile_r(z);
    if (c < 0 || r < 0 || c >= RW || r >= RH) return F_WALL;
    return cur->floor[r][c];
}

static int all_pit(long x, long z, int h)
{
    return floor_at(x - h, z - h) == F_PIT && floor_at(x + h, z - h) == F_PIT &&
           floor_at(x - h, z + h) == F_PIT && floor_at(x + h, z + h) == F_PIT;
}

/* ================================================================== Fenn */

#define NB 11
enum { B_HIPS, B_TORSO, B_HEAD, B_UARM_L, B_LARM_L, B_UARM_R, B_LARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R };

#if ASSET_FENN_BONES != NB || ASSET_FENN_BONE_SHIN_R != 10 || ASSET_FENN_BONE_HEAD != 2
#error "Fenn braucht die 11 Bones hips, torso, head, uarm_l ... shin_r in dieser Reihenfolge"
#endif

/* Gelenke in der Ruhepose (Modelleinheiten wie im konvertierten Mesh, y nach unten).
   tools/gen-assets/models.js gibt sie beim Erzeugen des Modells mit aus. */
static const SkelBone fennBones[NB] = {
    { -1, {0, -81, 0} }, { B_HIPS, {0, -90, 0} }, { B_TORSO, {0, -133, 0} },
    { B_TORSO, {-20, -126, 0} }, { B_UARM_L, {-20, -102, 0} }, { B_TORSO, {20, -126, 0} }, { B_UARM_R, {20, -102, 0} },
    { B_HIPS, {-9, -81, 0} }, { B_THIGH_L, {-9, -43, 0} }, { B_HIPS, {9, -81, 0} }, { B_THIGH_R, {9, -43, 0} },
};
#define FENN_TOE  13
#define FENN_HEEL (-6)
static const short bladeTip[3] = { 19, -76, 53 };      /* Spitze des Schwerts am rechten Unterarm */

/* Posen in Grad, je Bone {x, y, z} (wie in der Rundenkampf-Vorlage):
 *   x: Arme und Beine schwingen bei x > 0 nach vorn, das Schienbein knickt bei x < 0 nach
 *      hinten; Rumpf und Kopf neigen sich bei x > 0 nach hinten.
 *   y: Drehung um die Hochachse.  z: linker Arm/linkes Bein z > 0 nach aussen, rechts z < 0.
 * Das Schwert zeigt in der Ruhepose (Arm haengt) nach vorn. */
enum { P_IDLE, P_RUN1, P_RUN2, P_SWING_A, P_SWING_B, P_ROLL, P_HURT, P_HOLD, P_PUSH1, P_PUSH2, P_CAST,
       P_FALL, P_DEAD, NPOSE };

static const short poses[NPOSE][NB][3] = {
    /*            Huefte        Rumpf         Kopf          Oberarm L     Unterarm L  Oberarm R      Unterarm R  Oberschenkel L Schienbein L Oberschenkel R Schienbein R */
    /* IDLE */   {{0, 0, 0},   {-4, 0, 0},   {4, 0, 0},    {12, 0, 10},  {30, 0, 0}, {18, 0, -10},  {50, 0, 0}, {6, 0, 4},    {-6, 0, 0},  {-4, 0, -4},   {-6, 0, 0}},
    /* RUN1 */   {{0, 0, 0},   {-14, 0, 0},  {10, 0, 0},   {-30, 0, 8},  {50, 0, 0}, {35, 0, -8},   {55, 0, 0}, {40, 0, 0},   {-30, 0, 0}, {-30, 0, 0},   {-60, 0, 0}},
    /* RUN2 */   {{0, 0, 0},   {-14, 0, 0},  {10, 0, 0},   {35, 0, 8},   {50, 0, 0}, {-20, 0, -8},  {55, 0, 0}, {-30, 0, 0},  {-60, 0, 0}, {40, 0, 0},    {-30, 0, 0}},
    /* SWING_A */{{0, -15, 0}, {-8, -40, 0}, {4, 30, 0},   {20, 0, 25},  {50, 0, 0}, {40, 0, -80},  {15, 0, 0}, {25, 0, 5},   {-25, 0, 0}, {-15, 0, -5},  {-10, 0, 0}},
    /* SWING_B */{{0, 20, 0},  {-14, 45, 0}, {6, -35, 0},  {-10, 0, 20}, {40, 0, 0}, {85, 0, 25},   {5, 0, 0},  {-10, 0, 5},  {-15, 0, 0}, {30, 0, -5},   {-30, 0, 0}},
    /* ROLL */   {{0, 0, 0},   {-55, 0, 0},  {-25, 0, 0},  {70, 0, 20},  {70, 0, 0}, {70, 0, -20},  {70, 0, 0}, {110, 0, 10}, {-140, 0, 0},{110, 0, -10}, {-140, 0, 0}},
    /* HURT */   {{0, 0, 0},   {22, 0, 0},   {15, 0, 0},   {30, 0, 30},  {40, 0, 0}, {20, 0, -30},  {40, 0, 0}, {20, 0, 5},   {-30, 0, 0}, {-10, 0, -5},  {-30, 0, 0}},
    /* HOLD */   {{0, 0, 0},   {6, 0, 0},    {-16, 0, 0},  {165, 0, 22}, {15, 0, 0}, {165, 0, -22}, {15, 0, 0}, {0, 0, 6},    {0, 0, 0},   {0, 0, -6},    {0, 0, 0}},
    /* PUSH1 */  {{0, 0, 0},   {-30, 0, 0},  {16, 0, 0},   {80, 0, 10},  {25, 0, 0}, {80, 0, -10},  {25, 0, 0}, {35, 0, 0},   {-45, 0, 0}, {-25, 0, 0},   {-15, 0, 0}},
    /* PUSH2 */  {{0, 0, 0},   {-30, 0, 0},  {16, 0, 0},   {80, 0, 10},  {25, 0, 0}, {80, 0, -10},  {25, 0, 0}, {-25, 0, 0},  {-15, 0, 0}, {35, 0, 0},    {-45, 0, 0}},
    /* CAST */   {{0, 15, 0},  {-6, 20, 0},  {0, -20, 0},  {90, 0, 5},   {5, 0, 0},  {-10, 0, -15}, {40, 0, 0}, {20, 0, 5},   {-20, 0, 0}, {-10, 0, -5},  {-10, 0, 0}},
    /* FALL */   {{0, 0, 0},   {10, 0, 0},   {-10, 0, 0},  {150, 0, 35}, {20, 0, 0}, {150, 0, -35}, {20, 0, 0}, {50, 0, 10},  {-70, 0, 0}, {30, 0, -10},  {-50, 0, 0}},
    /* DEAD */   {{0, 0, 0},   {-40, 0, 0},  {-20, 0, 0},  {10, 0, 10},  {20, 0, 0}, {10, 0, -10},  {20, 0, 0}, {90, 0, 5},   {-90, 0, 0}, {0, 0, -5},    {-100, 0, 0}},
};

enum { H_WALK, H_SWING, H_ROLL, H_CAST, H_HURT, H_FALL, H_HOLD, H_DEAD, H_AUTO };

#define HR       30          /* halbe Breite von Fenn fuer die Kollision */
#define WALK     7           /* Einheiten pro Schritt (60 pro Sekunde)    */

typedef struct {
    long     x, z;
    short    y, face, act, t;
    short    inv, cool, kx, kz;
    short    pushT, bumpT, walkPh, speed;
    short    hp, holdItem, swingNo;
    long     autoDX, autoDZ;               /* H_AUTO: Schritt pro Bild             */
    long     entryX, entryZ;               /* Rueckkehrpunkt (Eintritt in den Raum) */
    Skeleton skel;
    SVECTOR  from[NB];
    short    blend, blendLen, lift, pose;
} Hero;

static Hero hero;
static int frame;

/* ---------------------------------------------------------------- Posen */

static void pose_mix(SVECTOR *out, int a, int b, int w)
{
    int i, k, v[3];
    for (i = 0; i < NB; i++) {
        for (k = 0; k < 3; k++) v[k] = poses[a][i][k] + (((poses[b][i][k] - poses[a][i][k]) * w) >> 12);
        out[i].vx = DEG(v[0]);
        out[i].vy = DEG(v[1]);
        out[i].vz = DEG(v[2]);
    }
}

static void hero_blend(int frames)
{
    int b;
    for (b = 0; b < NB; b++) hero.from[b] = hero.skel.rot[b];
    hero.blend = hero.blendLen = (short)frames;
}

static void hero_act(int act)
{
    hero.act = (short)act;
    hero.t = 0;
    hero_blend(act == H_SWING ? 3 : 6);
}

static void hero_target(SVECTOR *tgt)
{
    Hero *h = &hero;
    int t = h->t;
    switch (h->act) {
    case H_SWING:
        if (t < 4) pose_mix(tgt, P_SWING_A, P_SWING_A, 0);
        else if (t < 10) pose_mix(tgt, P_SWING_A, P_SWING_B, ease(((t - 4) << 12) / 6));
        else pose_mix(tgt, P_SWING_B, P_SWING_B, 0);
        break;
    case H_ROLL: pose_mix(tgt, P_ROLL, P_ROLL, 0); break;
    case H_CAST: pose_mix(tgt, P_CAST, P_CAST, 0); break;
    case H_HURT: pose_mix(tgt, P_HURT, P_HURT, 0); break;
    case H_HOLD: pose_mix(tgt, P_HOLD, P_HOLD, 0); break;
    case H_FALL: pose_mix(tgt, P_FALL, P_FALL, 0); break;
    case H_DEAD: pose_mix(tgt, P_DEAD, P_DEAD, 0); break;
    default:
        if (h->pushT > 4) {
            int ph = (frame >> 2) % 16;
            pose_mix(tgt, P_PUSH1, P_PUSH2, ph < 8 ? ph << 9 : (16 - ph) << 9);
        } else if (h->speed > 0) {
            int ph = (h->walkPh >> 4) & 15;
            pose_mix(tgt, P_RUN1, P_RUN2, ph < 8 ? ph << 9 : (16 - ph) << 9);
        } else {
            pose_mix(tgt, P_IDLE, P_IDLE, 0);
            tgt[B_TORSO].vx += (short)((isin(frame * 30) * 16) >> 12);       /* atmen */
        }
        break;
    }
}

/* Pose uebernehmen (mit Ueberblendung), Bones berechnen und Fenn auf den Boden stellen */
static void hero_pose(void)
{
    Hero *h = &hero;
    SVECTOR tgt[NB];
    int b, s, low = -10000;
    hero_target(tgt);
    if (h->blend > 0) {
        int w = ease(((h->blendLen - h->blend) << 12) / h->blendLen);
        for (b = 0; b < NB; b++) {
            h->skel.rot[b].vx = h->from[b].vx + ((r3d_angle_diff(tgt[b].vx, h->from[b].vx) * w) >> 12);
            h->skel.rot[b].vy = h->from[b].vy + ((r3d_angle_diff(tgt[b].vy, h->from[b].vy) * w) >> 12);
            h->skel.rot[b].vz = h->from[b].vz + ((r3d_angle_diff(tgt[b].vz, h->from[b].vz) * w) >> 12);
        }
        h->blend--;
    } else {
        for (b = 0; b < NB; b++) h->skel.rot[b] = tgt[b];
    }
    skel_update(&h->skel);
    /* tiefster Punkt von Knien, Fussspitzen und Fersen = Boden (y zeigt nach unten) */
    for (s = B_SHIN_L; s <= B_SHIN_R; s += 2) {
        const MATRIX *m = &h->skel.mat[s];
        int px = fennBones[s].pivot.vx, k, y;
        int pts[3][3];
        pts[0][0] = px; pts[0][1] = fennBones[s].pivot.vy; pts[0][2] = 8;
        pts[1][0] = px; pts[1][1] = 0; pts[1][2] = FENN_TOE;
        pts[2][0] = px; pts[2][1] = 0; pts[2][2] = FENN_HEEL;
        for (k = 0; k < 3; k++) {
            y = ((m->m[1][0] * pts[k][0] + m->m[1][1] * pts[k][1] + m->m[1][2] * pts[k][2]) >> 12) + m->t[1];
            if (y > low) low = y;
        }
    }
    h->lift = (short)-low;
}

/* Weltposition eines Punktes an Fenn (Modellkoordinaten der Ruhepose) */
static void hero_point(int bone, int px, int py, int pz, VECTOR *out)
{
    const MATRIX *m = &hero.skel.mat[bone];
    long x = ((m->m[0][0] * px + m->m[0][1] * py + m->m[0][2] * pz) >> 12) + m->t[0];
    long y = ((m->m[1][0] * px + m->m[1][1] * py + m->m[1][2] * pz) >> 12) + m->t[1];
    long z = ((m->m[2][0] * px + m->m[2][1] * py + m->m[2][2] * pz) >> 12) + m->t[2];
    int c = icos(hero.face), s = isin(hero.face);
    out->vx = hero.x + ((x * c + z * s) >> 12);
    out->vy = hero.y + hero.lift + y;
    out->vz = hero.z + ((-x * s + z * c) >> 12);
}

/* ---------------------------------------------------------------- Bewegung */

/* Steuerkreuz -> Winkel (0 = Norden) oder -1 */
static int pad_angle(void)
{
    static const short ang[3][3] = { { 2560, 2048, 1536 }, { 3072, -1, 1024 }, { 3584, 0, 512 } };
    int dx = 0, dz = 0;
    if (pad_held(0, PADLup)) dz = 1;
    if (pad_held(0, PADLdown)) dz = -1;
    if (pad_held(0, PADLright)) dx = 1;
    if (pad_held(0, PADLleft)) dx = -1;
    return ang[dz + 1][dx + 1];
}

/* um d auf einer Achse verschieben, so weit es geht; 1 = angestossen */
static int move_axis(long *x, long *z, long d, int axisX, int h, int enemy)
{
    long s = d > 0 ? 1 : -1, n;
    if (!d) return 0;
    if (box_free(axisX ? *x + d : *x, axisX ? *z : *z + d, h, enemy)) {
        if (axisX) *x += d; else *z += d;
        return 0;
    }
    for (n = 0; n != d; n += s) {
        if (!box_free(axisX ? *x + s : *x, axisX ? *z : *z + s, h, enemy)) break;
        if (axisX) *x += s; else *z += s;
    }
    return 1;
}

static void block_push(Prop *b, int dc, int dr);
static void door_bump(int side);

/* Fenn bewegen: gleitet an Kanten entlang, wird in Tueroeffnungen geschoben, schiebt Bloecke */
static void hero_walk(long mx, long mz, int pushing)
{
    Hero *h = &hero;
    int bx = move_axis(&h->x, &h->z, mx, 1, HR, 0);
    int bz = move_axis(&h->x, &h->z, mz, 0, HR, 0);
    int ahead = -1;
    /* an einer Ecke vorbei: liegt vor der Mitte von Fenn eine freie Kachel, zur Mitte hin schieben */
    if (bz && iabs(mx) < 2) {
        int r = tile_r(h->z + (mz > 0 ? HR + 2 : -HR - 2)), c = tile_c(h->x);
        long cx = TILE_X(c), off = h->x - cx;
        if (!solid_at(c, r)) move_axis(&h->x, &h->z, clampi((int)(cx - h->x), -3, 3), 1, HR, 0);
        else if (iabs(off) > 30) {
            int c2 = off > 0 ? c + 1 : c - 1;
            if (!solid_at(c2, r)) move_axis(&h->x, &h->z, off > 0 ? 3 : -3, 1, HR, 0);
        }
        ahead = mz > 0 ? 0 : 2;
    }
    if (bx && iabs(mz) < 2) {
        int c = tile_c(h->x + (mx > 0 ? HR + 2 : -HR - 2)), r = tile_r(h->z);
        long cz = TILE_Z(r), off = h->z - cz;
        if (!solid_at(c, r)) move_axis(&h->x, &h->z, clampi((int)(cz - h->z), -3, 3), 0, HR, 0);
        else if (iabs(off) > 30) {
            int r2 = off > 0 ? r - 1 : r + 1;
            if (!solid_at(c, r2)) move_axis(&h->x, &h->z, off > 0 ? 3 : -3, 0, HR, 0);
        }
        ahead = mx > 0 ? 1 : 3;
    }
    /* gegen einen Block oder eine Tuer gelaufen? */
    if (pushing && ahead >= 0) {
        static const signed char dc[4] = { 0, 1, 0, -1 }, dr[4] = { -1, 0, 1, 0 };
        int c = tile_c(h->x), r = tile_r(h->z), tc = c + dc[ahead], tr = r + dr[ahead], o, s;
        long off = ahead & 1 ? h->z - TILE_Z(r) : h->x - TILE_X(c);
        if (tc >= 0 && tr >= 0 && tc < RW && tr < RH && iabs(off) < 34) {
            o = cur->obj[tr][tc];
            if (o >= 0 && cur->props[o].kind == PR_BLOCK && cur->props[o].state && cur->props[o].t == 0) {
                if (++h->pushT >= 22) { block_push(&cur->props[o], dc[ahead], dr[ahead]); h->pushT = 0; }
                return;
            }
            s = side_of_tile(tc, tr);
            if (cur->floor[tr][tc] == F_DOOR && s >= 0) {
                if (++h->bumpT >= 10) { door_bump(s); h->bumpT = -50; }
                h->pushT = 0;
                return;
            }
        }
    }
    h->pushT = 0;
    if (h->bumpT > 0) h->bumpT = 0;
    else if (h->bumpT < 0) h->bumpT++;          /* Pause nach einer Meldung */
}

/* ================================================================== Textfenster */

static const char *msgText;
static int msgOpen, msgLen, msgShown;
static int fundT;                       /* Fanfare kurz nach dem Oeffnen einer Truhe */

static void say(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    msgText = s;
    msgLen = n;
    msgShown = 0;
    msgOpen = 1;
}

/* ================================================================== Schuesse, Beeren */

enum { SH_FIRE, SH_ORB, SH_SEED };
typedef struct { char kind, alive; short t; long x, z; short y, vx, vz; } Shot;
#define MAX_SHOTS 12
static Shot shots[MAX_SHOTS];

static void shot_add(int kind, long x, long z, int y, int vx, int vz)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (s->alive) continue;
        s->kind = (char)kind; s->alive = 1; s->t = 0;
        s->x = x; s->z = z; s->y = (short)y; s->vx = (short)vx; s->vz = (short)vz;
        return;
    }
}

typedef struct { char alive, pad; short t; long x, z; } Drop;
#define MAX_DROPS 8
static Drop drops[MAX_DROPS];

static void drop_berry(long x, long z, int chance)
{
    int i;
    if (rnd(100) >= chance) return;
    for (i = 0; i < MAX_DROPS; i++) {
        if (drops[i].alive) continue;
        drops[i].alive = 1; drops[i].t = 0; drops[i].x = x; drops[i].z = z;
        return;
    }
}

/* ================================================================== Gegner */

typedef struct { char hp, radius, damage, pad; } EnemyDef;
static const EnemyDef enemyDefs[4] = { { 2, 34, 1 }, { 3, 44, 1 }, { 2, 28, 1 }, { 9, 92, 2 } };

static void enemy_add(Room *rm, int kind, int c, int r)
{
    Enemy *e;
    if (rm->nen >= MAX_EN) return;
    e = &rm->en[rm->nen++];
    e->kind = (char)kind; e->alive = 1; e->hp = enemyDefs[kind].hp; e->state = 0;
    e->x = TILE_X(c); e->z = TILE_Z(r); e->y = 0;
    e->face = 2048; e->t = 30 + rnd(40); e->hurt = e->stun = e->inv = 0;
    e->kx = e->kz = e->dx = e->dz = 0; e->gone = 0; e->phase = (short)rnd(4096);
    e->swing = -1; e->target = -1;
}

static int heroHpMax(void) { return save.maxHp; }
static void hero_hurt(int dmg, long fromX, long fromZ);
static void room_check_clear(void);

/* ein Treffer (Schwert oder Feuer) von der Stelle (fromX, fromZ) aus */
static void enemy_hit(Enemy *e, int dmg, long fromX, long fromZ, int fire)
{
    int a, k;
    if (e->inv > 0 || e->gone || !e->alive) return;
    if (e->kind == EN_KAEFER || e->kind == EN_PANZER) {
        /* vorne gepanzert, ausser wenn er nach einem Aufprall benommen ist */
        a = r3d_atan2((int)(fromX - e->x), (int)(fromZ - e->z));
        if (e->state != 3 && iabs(r3d_angle_diff(a, e->face)) < (e->kind == EN_PANZER ? 1000 : 800)) {
            sfx(&sndKlirr);
            fx_sparks((e->x + fromX) / 2, -50, (e->z + fromZ) / 2, 6, 255, 240, 180);
            e->inv = 10;
            if (!fire) {
                hero.kx = (short)((isin(a + 2048) * 8) >> 12);
                hero.kz = (short)((icos(a + 2048) * 8) >> 12);
                hero_act(H_HURT);
                hero.t = 6;
            }
            return;
        }
    }
    e->hp -= (char)dmg;
    e->inv = 14;
    e->hurt = e->kind == EN_PANZER ? 6 : 10;
    a = r3d_atan2((int)(e->x - fromX), (int)(e->z - fromZ));
    k = e->kind == EN_PANZER ? 3 : 9;
    e->kx = (short)((isin(a) * k) >> 12);
    e->kz = (short)((icos(a) * k) >> 12);
    sfx(&sndTreffer);
    fx_sparks(e->x, -40, e->z, 5, 255, 255, 220);
    if (e->kind == EN_PANZER && e->state == 3 && ++e->target >= 2) { e->state = 0; e->t = 20; e->target = -1; }
    if (e->hp <= 0) {
        e->gone = 1;
        sfx(&sndPuff);
        fx_puff(e->x, -30, e->z, e->kind == EN_PANZER ? 14 : 6, 160, 150, 140);
        drop_berry(e->x, e->z, e->kind == EN_PANZER ? 100 : 40);
        if (e->kind == EN_PANZER) { shakeT = 12; flash(6, 120, 110, 90); }
    }
}

/* freie Sicht zwischen zwei Punkten (fuer Gegner) */
static int line_free(long x0, long z0, long x1, long z1)
{
    int n = dist2d(x1 - x0, z1 - z0) / 48 + 1, i;
    for (i = 1; i < n; i++) {
        long x = x0 + (x1 - x0) * i / n, z = z0 + (z1 - z0) * i / n;
        if (blocked_for_enemy(tile_c(x), tile_r(z))) return 0;
    }
    return 1;
}

static int nearest_lit_torch(const Enemy *e)
{
    int i, best = -1, bd = 1 << 30;
    for (i = 0; i < cur->nprops; i++) {
        const Prop *p = &cur->props[i];
        int d;
        if (p->kind != PR_TORCH || !p->state || p->var) continue;
        d = dist2d(p->x - e->x, p->z - e->z);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static void torch_set(Prop *p, int on);

static void enemy_update(Enemy *e)
{
    const EnemyDef *d = &enemyDefs[(int)e->kind];
    int r = d->radius, dist, a;
    long hx = hero.x - e->x, hz = hero.z - e->z;
    if (!e->alive) return;
    if (e->gone) { if (++e->gone > 24) { e->alive = 0; room_check_clear(); } return; }
    if (e->inv > 0) e->inv--;
    e->phase += 40;
    if (e->hurt > 0) {
        e->hurt--;
        move_axis(&e->x, &e->z, e->kx, 1, r - 6, e->kind != EN_IRR);
        move_axis(&e->x, &e->z, e->kz, 0, r - 6, e->kind != EN_IRR);
        if (e->kind == EN_MOOS) e->y = 0;
        return;
    }
    dist = dist2d(hx, hz);
    switch (e->kind) {
    case EN_MOOS:
        if (e->state == 0) {
            if (--e->t <= 0) {
                e->state = 1;
                e->t = 26;
                a = dist < 760 ? r3d_atan2((int)hx, (int)hz) + rnd(700) - 350 : rnd(4096);
                e->face = (short)(a & 4095);
                e->dx = (short)((isin(a) * 4) >> 12);
                e->dz = (short)((icos(a) * 4) >> 12);
            }
        } else {
            move_axis(&e->x, &e->z, e->dx, 1, r - 4, 1);
            move_axis(&e->x, &e->z, e->dz, 0, r - 4, 1);
            e->y = (short)-((isin(((26 - e->t) * 2048) / 26) * 36) >> 12);
            if (--e->t <= 0) { e->state = 0; e->y = 0; e->t = 24 + rnd(40); }
        }
        break;
    case EN_KAEFER: case EN_PANZER: {
        int big = e->kind == EN_PANZER, sp;
        switch (e->state) {
        case 0:     /* laufen */
            sp = big ? 2 : 2;
            if (move_axis(&e->x, &e->z, e->dx, 1, r - 6, 1) | move_axis(&e->x, &e->z, e->dz, 0, r - 6, 1) || --e->t <= 0) {
                int k = rnd(4);
                if (rnd(2)) k = iabs(hx) > iabs(hz) ? (hx > 0 ? 1 : 3) : (hz > 0 ? 0 : 2);
                e->dx = (short)(k == 1 ? sp : k == 3 ? -sp : 0);
                e->dz = (short)(k == 0 ? sp : k == 2 ? -sp : 0);
                e->t = 40 + rnd(60);
            }
            a = r3d_atan2(e->dx, e->dz);
            e->face = (short)((e->face + clampi(r3d_angle_diff(a, e->face), -90, 90)) & 4095);
            /* auf einer Linie mit Fenn und freie Bahn? Dann los (der Panzerkaefer zielt direkt) */
            if (hero.act != H_DEAD && dist < 900 && (big ? e->t % 50 == 0 : (iabs(hx) < 40 || iabs(hz) < 40)) &&
                line_free(e->x, e->z, hero.x, hero.z)) {
                e->state = 1;
                e->t = big ? 34 : 22;
                e->face = (short)(big ? r3d_atan2((int)hx, (int)hz) : iabs(hx) < 40 ? (hz > 0 ? 0 : 2048) : (hx > 0 ? 1024 : 3072));
            }
            break;
        case 1:     /* Anlauf: zittern */
            if (big) e->face = (short)((e->face + clampi(r3d_angle_diff(r3d_atan2((int)hx, (int)hz), e->face), -40, 40)) & 4095);
            if (--e->t <= 0) {
                sp = big ? (e->hp <= 4 ? 12 : 10) : 9;
                e->state = 2;
                e->dx = (short)((isin(e->face) * sp) >> 12);
                e->dz = (short)((icos(e->face) * sp) >> 12);
                e->t = 0;
            }
            break;
        case 2:     /* rennen, bis er an etwas stoesst */
            if ((frame & 3) == 0) fx_add(C_PUFF, e->x - e->dx * 6, -10, e->z - e->dz * 6, 0, -6, 0, 20, 14, 10, 90, 80, 70, 1);
            if (move_axis(&e->x, &e->z, e->dx, 1, r - 6, 1) | move_axis(&e->x, &e->z, e->dz, 0, r - 6, 1) || ++e->t > 160) {
                e->state = 3;
                e->t = big ? 140 : 80;
                if (big && e->hp <= 4 && e->stun == 0) { e->t = 26; e->stun = 1; }  /* gleich noch einmal */
                else e->stun = 0;
                sfx(big ? &sndTuer : &sndTreffer);
                shakeT = big ? 10 : 3;
                fx_puff(e->x + e->dx * 5, -20, e->z + e->dz * 5, big ? 8 : 4, 120, 110, 100);
            }
            break;
        default:    /* benommen */
            if (--e->t <= 0) {
                if (e->stun) { e->state = 1; e->t = 16; e->face = (short)r3d_atan2((int)hx, (int)hz); }
                else { e->state = 0; e->t = 30; }
            }
            break;
        }
        break;
    }
    case EN_IRR: {
        long tx, tz;
        int sp = 2;
        e->y = (short)(-92 + ((isin(e->phase) * 14) >> 12));
        if (cur->id == 7 && !HAS(save.done, 7) && (e->target = (signed char)nearest_lit_torch(e)) >= 0) {
            Prop *p = &cur->props[(int)e->target];
            tx = p->x; tz = p->z; sp = 3;
            if (dist2d(tx - e->x, tz - e->z) < 110) {           /* die Fackel ist fest: daneben reicht */
                torch_set(p, 0);
                sfx(&sndPuff);
                e->t = 60;
            }
        } else {
            tx = hero.x + ((isin(e->phase / 3) * 300) >> 12);
            tz = hero.z + ((icos(e->phase / 3) * 260) >> 12);
            if (--e->t <= 0) {
                e->t = 150 + rnd(70);
                if (dist < 1000 && hero.act != H_DEAD) {
                    a = r3d_atan2((int)hx, (int)hz);
                    shot_add(SH_ORB, e->x, e->z, -80, (isin(a) * 3) >> 12, (icos(a) * 3) >> 12);
                }
            }
        }
        a = r3d_atan2((int)(tx - e->x), (int)(tz - e->z));
        e->face = (short)a;
        move_axis(&e->x, &e->z, (isin(a) * sp) >> 12, 1, 24, 0);
        move_axis(&e->x, &e->z, (icos(a) * sp) >> 12, 0, 24, 0);
        break;
    }
    }
    /* Beruehrung */
    if (dist < HR + r - 8 && e->state != 3)
        hero_hurt(e->kind == EN_KAEFER && e->state == 2 ? 2 : d->damage, e->x, e->z);
}

/* ================================================================== Dinge im Raum */

#define TORCH_TIME 900          /* so lange brennt eine Fackel im Fackelsaal (15 Sekunden) */

static void event_done(int room);

static void torch_set(Prop *p, int on)
{
    if (p->state == on) return;
    p->state = (char)on;
    p->t = on && cur->id == 7 && !HAS(save.done, 7) ? TORCH_TIME : 0;
    if (on) { sfx(&sndZuenden); fx_sparks(p->x, -96, p->z, 8, 255, 180, 80); }
    else fx_puff(p->x, -100, p->z, 4, 70, 70, 80);
    room_rebuild(cur);
    if (on && cur->id == 7 && !HAS(save.done, 7)) {
        int i, n = 0;
        for (i = 0; i < cur->nprops; i++) if (cur->props[i].kind == PR_TORCH && !cur->props[i].var && cur->props[i].state) n++;
        if (n == 4) event_done(7);
    }
}

static void jar_break(Prop *p)
{
    int i;
    p->state = 0;
    cur->obj[(int)p->r][(int)p->c] = -1;
    sfx(&sndKrug);
    for (i = 0; i < 7; i++)
        fx_drop(C_SHARD, p->x, -30, p->z, rnd(41) - 20, -rnd(40) - 20, rnd(41) - 20, 4, 40, 9, 200, 120, 70, 1);
    drop_berry(p->x, p->z, 45);
}

static void grass_cut(Prop *p)
{
    int i;
    p->state = 0;
    sfx(&sndGras);
    for (i = 0; i < 5; i++)
        fx_drop(C_LEAF, p->x + rnd(40) - 20, -20, p->z + rnd(40) - 20, rnd(31) - 15, -rnd(30) - 10, rnd(31) - 15, 2, 40, 8, 90, 170, 60, 1);
    drop_berry(p->x, p->z, 20);
}

static void chest_open(Prop *p)
{
    int item = roomDefs[cur->id].chest;
    p->state = 1;
    p->t = 0;
    save.chests |= (u_short)(1 << cur->id);
    sfx(&sndTruhe);
    fundT = 22;
    hero_act(H_HOLD);
    hero.holdItem = (short)item;
    hero.face = (short)r3d_atan2((int)(p->x - hero.x), (int)(p->z - hero.z));
    if (item == IT_KEY) save.keys++;
    if (item == IT_ROD) save.rod = 1;
    if (item == IT_BIGKEY) save.bigKey = 1;
    if (item == IT_SEED) { save.maxHp += 2; hero.hp = (short)save.maxHp; }
    say(itemText[item]);
}

static void block_push(Prop *b, int dc, int dr)
{
    static const signed char inside[4][2] = { {6, 1}, {11, 4}, {6, 7}, {1, 4} };
    int c = b->c + dc, r = b->r + dr, f, i;
    if (c < 1 || r < 1 || c >= RW - 1 || r >= RH - 1) return;
    if (cur->floor[(int)b->r][(int)b->c] == F_PLATE && HAS(save.done, cur->id)) return;   /* bleibt auf der Platte */
    /* nie direkt vor eine Tuer: sonst koennte Fenn sich einsperren */
    for (i = 0; i < 4; i++) if (cur->door[i] >= 0 && c == inside[i][0] && r == inside[i][1]) return;
    f = cur->floor[r][c];
    if (cur->obj[r][c] >= 0 || (f != F_FLOOR && f != F_PLATE && f != F_PIT && f != F_PATH)) return;
    for (i = 0; i < cur->nen; i++)
        if (cur->en[i].alive && tile_c(cur->en[i].x) == c && tile_r(cur->en[i].z) == r) return;
    cur->obj[(int)b->r][(int)b->c] = -1;
    if (cur->floor[(int)b->r][(int)b->c] == F_PLATE) {
        for (i = 0; i < cur->nprops; i++)
            if (cur->props[i].kind == PR_PLATE && cur->props[i].c == b->c && cur->props[i].r == b->r) cur->props[i].state = 1;
    }
    b->fromX = b->x; b->fromZ = b->z;
    b->c = (char)c; b->r = (char)r;
    b->t = 1;
    cur->obj[r][c] = (signed char)(b - cur->props);
    sfx(&sndSchieben);
}

/* ein rutschender Block kommt an: in die Grube (fuellt sie) oder auf die Platte */
static void block_arrive(Prop *b)
{
    int f = cur->floor[(int)b->r][(int)b->c], i;
    b->t = 0;
    b->x = (short)TILE_X(b->c);
    b->z = (short)TILE_Z(b->r);
    if (f == F_PIT) {
        b->state = 0;
        cur->obj[(int)b->r][(int)b->c] = -1;
        cur->floor[(int)b->r][(int)b->c] = F_FLOOR;
        fx_puff(b->x, -10, b->z, 8, 110, 100, 90);
        sfx(&sndTuer);
        shakeT = 6;
        room_rebuild(cur);
        return;
    }
    if (f == F_PLATE) {
        for (i = 0; i < cur->nprops; i++)
            if (cur->props[i].kind == PR_PLATE && cur->props[i].c == b->c && cur->props[i].r == b->r) cur->props[i].state = 0;
        sfx(&sndKlick);
        if (cur->id == 3 && !HAS(save.done, 3)) event_done(3);
    }
}

static void props_update(void)
{
    int i;
    for (i = 0; i < cur->nprops; i++) {
        Prop *p = &cur->props[i];
        switch (p->kind) {
        case PR_BLOCK:
            if (p->t > 0 && p->state) {
                int k = ease((p->t << 12) / 18);
                p->x = (short)(p->fromX + (((TILE_X(p->c) - p->fromX) * k) >> 12));
                p->z = (short)(p->fromZ + (((TILE_Z(p->r) - p->fromZ) * k) >> 12));
                if (++p->t > 18) block_arrive(p);
            }
            break;
        case PR_CHEST:
            if (p->state && p->t < 30) p->t++;
            if (p->hidden && p->t > 0 && --p->t == 0) p->hidden = 0;     /* erscheint */
            break;
        case PR_TORCH:
            if (p->state && p->t > 0 && --p->t == 0) torch_set(p, 0);  /* im Fackelsaal: brennt aus */
            if (p->state && (frame & 7) == (i & 7))
                fx_add(C_FLAME, p->x + rnd(16) - 8, -100, p->z + rnd(16) - 8, rnd(5) - 2, -18 - rnd(10), rnd(5) - 2, 18, 14 + rnd(6), -6, 255, 130, 50, 1);
            break;
        case PR_STONE:
            if (p->t > 0) p->t--;                                    /* steigt aus dem Boden */
            break;
        }
    }
}

/* ================================================================== Fenn: Aktionen */

static void start_ending(void);
static void boss_sword(void);
static int boss_fire(const Shot *s);

/* liegt der Punkt im Bogen des Schwerts? */
static int in_arc(long x, long z, int reach, int half)
{
    long dx = x - hero.x, dz = z - hero.z;
    int d = dist2d(dx, dz);
    if (d > reach) return 0;
    if (d < 40) return 1;
    return iabs(r3d_angle_diff(r3d_atan2((int)dx, (int)dz), hero.face)) < half;
}

static void sword_hits(void)
{
    int i;
    for (i = 0; i < cur->nen; i++) {
        Enemy *e = &cur->en[i];
        if (!e->alive || e->gone || e->swing == (signed char)hero.swingNo) continue;
        if (in_arc(e->x, e->z, 140 + enemyDefs[(int)e->kind].radius, 1100)) {
            e->swing = (signed char)hero.swingNo;
            enemy_hit(e, 1, hero.x, hero.z, 0);
        }
    }
    for (i = 0; i < cur->nprops; i++) {
        Prop *p = &cur->props[i];
        if (!p->state) continue;
        if (p->kind == PR_JAR && in_arc(p->x, p->z, 170, 1000)) jar_break(p);
        if (p->kind == PR_GRASS && in_arc(p->x, p->z, 160, 1100)) grass_cut(p);
    }
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (s->alive && s->kind != SH_FIRE && in_arc(s->x, s->z, 150, 1100)) {
            s->alive = 0;
            fx_sparks(s->x, s->y, s->z, 6, 180, 255, 180);
            sfx(&sndKlirr);
        }
    }
    boss_sword();
}

/* X: lesen, Truhe oeffnen, den Quellstein beruehren - sonst schlagen */
static int interact(void)
{
    long px = hero.x + ((isin(hero.face) * 100) >> 12), pz = hero.z + ((icos(hero.face) * 100) >> 12);
    int c = tile_c(px), r = tile_r(pz), o;
    Prop *p;
    if (c < 0 || r < 0 || c >= RW || r >= RH || (o = cur->obj[r][c]) < 0) return 0;
    p = &cur->props[o];
    if (p->hidden) return 0;
    if (p->kind == PR_TABLET && tabletText[cur->id]) { sfx(&sndSelect); say(tabletText[cur->id]); return 1; }
    if (p->kind == PR_CHEST && !p->state) { chest_open(p); return 1; }
    if (p->kind == PR_STONE) { start_ending(); return 1; }
    return 0;
}

static void shot_fire(void)
{
    int i;
    VECTOR hand;
    for (i = 0; i < MAX_SHOTS; i++) if (shots[i].alive && shots[i].kind == SH_FIRE) return;
    hero_point(B_LARM_L, -19, -76, 10, &hand);
    shot_add(SH_FIRE, hand.vx, hand.vz, -70, (isin(hero.face) * 11) >> 12, (icos(hero.face) * 11) >> 12);
    sfx(&sndFeuer);
}

static void hero_die(void);

static void hero_hurt(int dmg, long fromX, long fromZ)
{
    Hero *h = &hero;
    int a;
    if (h->inv > 0 || msgOpen || h->act == H_FALL || h->act == H_DEAD || h->act == H_HOLD || h->act == H_AUTO) return;
    if (h->act == H_ROLL && h->t < 16) return;               /* die Rolle macht kurz unverwundbar */
    h->hp -= (short)dmg;
    a = r3d_atan2((int)(h->x - fromX), (int)(h->z - fromZ));
    h->kx = (short)((isin(a) * 10) >> 12);
    h->kz = (short)((icos(a) * 10) >> 12);
    h->inv = 70;
    shakeT = 5;
    sfx(&sndAutsch);
    if (h->hp <= 0) { h->hp = 0; hero_die(); return; }
    hero_act(H_HURT);
}

static void hero_update(void)
{
    Hero *h = &hero;
    int a = pad_angle();
    long mx = 0, mz = 0;
    h->t++;
    if (h->inv > 0) h->inv--;
    if (h->cool > 0) h->cool--;
    h->speed = 0;
    switch (h->act) {
    case H_WALK:
        if (a >= 0) {
            h->face = (short)((h->face + clampi(r3d_angle_diff(a, h->face), -600, 600)) & 4095);
            mx = (isin(a) * WALK) >> 12;
            mz = (icos(a) * WALK) >> 12;
            h->speed = WALK;
            h->walkPh += WALK * 3;
        }
        if (pad_pressed(0, PADRdown)) {
            if (!interact()) { if (a >= 0) h->face = (short)a; hero_act(H_SWING); h->swingNo++; sfx(&sndSchwert); }
        } else if (pad_pressed(0, PADRright) && h->cool == 0) {
            if (a >= 0) h->face = (short)a;
            hero_act(H_ROLL);
            sfx(&sndRolle);
        } else if (pad_pressed(0, PADRleft) && save.rod && h->cool == 0) {
            if (a >= 0) h->face = (short)a;
            hero_act(H_CAST);
        }
        if (h->act == H_WALK) hero_walk(mx, mz, a >= 0 && (a & 1023) == 0);
        break;
    case H_SWING:
        if (h->t >= 4 && h->t <= 11) sword_hits();
        if (h->t >= 17) hero_act(H_WALK);
        break;
    case H_ROLL: {
        int s = h->t < 12 ? 14 : 14 - (h->t - 12) * 2;
        if (s < 0) s = 0;
        hero_walk((isin(h->face) * s) >> 12, (icos(h->face) * s) >> 12, 0);
        if (h->t % 4 == 0) fx_add(C_PUFF, h->x, -8, h->z, 0, -4, 0, 18, 12, 8, 70, 66, 60, 1);
        if (h->t >= 20) { hero_act(H_WALK); h->cool = 8; }
        break;
    }
    case H_CAST:
        if (h->t == 6) shot_fire();
        if (h->t >= 16) { hero_act(H_WALK); h->cool = 6; }
        break;
    case H_HURT:
        hero_walk(h->kx, h->kz, 0);
        h->kx = (short)(h->kx * 7 / 8);
        h->kz = (short)(h->kz * 7 / 8);
        if (h->t >= 14) hero_act(H_WALK);
        break;
    case H_FALL:
        h->y += (short)(h->t > 10 ? 7 : 1);
        if (h->t >= 46) {
            h->x = h->entryX; h->z = h->entryZ; h->y = 0;
            hero_act(H_WALK);
            h->blend = 0;
            h->inv = 0;
            hero_hurt(2, h->x, h->z);
            if (h->act != H_DEAD) { hero_act(H_WALK); h->inv = 70; }
        }
        break;
    case H_AUTO:
        h->x += h->autoDX;
        h->z += h->autoDZ;
        h->speed = WALK;
        h->walkPh += WALK * 3;
        break;
    default:
        break;
    }
    /* Gruben und Stacheln */
    if (h->act == H_WALK || h->act == H_SWING || h->act == H_CAST || h->act == H_HURT || h->act == H_ROLL) {
        if (all_pit(h->x, h->z, 12)) { hero_act(H_FALL); sfx(&sndSturz); }
        else if (floor_at(h->x, h->z) == F_SPIKE) hero_hurt(1, h->x - ((isin(h->face) * 40) >> 12), h->z - ((icos(h->face) * 40) >> 12));
    }
    hero_pose();
}

/* ---------------------------------------------------------------- Schuesse und Beeren */

static void door_burn(int side);

static void shots_update(void)
{
    int i, k;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        int c, r, o, dead = 0;
        if (!s->alive) continue;
        s->t++;
        s->x += s->vx;
        s->z += s->vz;
        c = tile_c(s->x);
        r = tile_r(s->z);
        if (s->kind == SH_FIRE) {
            if (s->t & 1) fx_add(C_FLAME, s->x, s->y, s->z, -s->vx * 4, -6, -s->vz * 4, 14, 16, -10, 255, 140, 50, 1);
            if (c < 0 || r < 0 || c >= RW || r >= RH) dead = 1;
            else {
                int f = cur->floor[r][c], sd = side_of_tile(c, r);
                if (f == F_WALL) dead = 1;
                if (f == F_DOOR && sd >= 0 && cur->doorOpen[sd] < 32) { door_burn(sd); dead = 1; }
                if ((o = cur->obj[r][c]) >= 0) {
                    Prop *p = &cur->props[o];
                    if (prop_solid(p)) {
                        if (p->kind == PR_TORCH) torch_set(p, 1);
                        if (p->kind == PR_JAR) jar_break(p);
                        dead = 1;
                    }
                }
                for (k = 0; k < cur->nen && !dead; k++) {
                    Enemy *e = &cur->en[k];
                    if (!e->alive || e->gone) continue;
                    if (dist2d(e->x - s->x, e->z - s->z) < enemyDefs[(int)e->kind].radius + 24) {
                        if (e->kind == EN_IRR) { fx_sparks(s->x, s->y, s->z, 8, 120, 255, 160); sfx(&sndPuff); }
                        else enemy_hit(e, 2, s->x - s->vx * 4, s->z - s->vz * 4, 1);
                        dead = 1;
                    }
                }
                if (!dead && boss_fire(s)) dead = 1;
            }
            if (s->t > 72) dead = 1;
            if (dead) fx_puff(s->x, s->y, s->z, 4, 255, 120, 40);
        } else {
            if (c < 0 || r < 0 || c >= RW || r >= RH || cur->floor[r][c] == F_WALL) dead = 1;
            else if (dist2d(hero.x - s->x, hero.z - s->z) < 44) { hero_hurt(1, s->x - s->vx * 8, s->z - s->vz * 8); dead = 1; }
            if (s->t > 320) dead = 1;
            if (dead) fx_sparks(s->x, s->y, s->z, 4, s->kind == SH_ORB ? 120 : 200, 255, 120);
        }
        if (dead) s->alive = 0;
    }
}

static void drops_update(void)
{
    int i;
    for (i = 0; i < MAX_DROPS; i++) {
        Drop *d = &drops[i];
        if (!d->alive) continue;
        if (++d->t > 600) { d->alive = 0; continue; }
        if (d->t > 20 && dist2d(hero.x - d->x, hero.z - d->z) < 60 && hero.act != H_DEAD) {
            d->alive = 0;
            hero.hp = (short)clampi(hero.hp + 2, 0, heroHpMax());
            sfx(&sndAufheben);
            fx_sparks(d->x, -30, d->z, 5, 255, 120, 160);
        }
    }
}

/* ================================================================== die Dornwurz */

#define RANKEN    4
#define SEGS      8             /* Glieder je Ranke                         */
#define SEG_LEN   58            /* Laenge eines Glieds                      */
#define BOSS_HP   9
#define BOSS_R    150           /* Wurzelstock: Fenn kommt nicht hinein     */

enum { RS_IDLE, RS_RAISE, RS_SLAM, RS_GROUND, RS_BACK, RS_BURN, RS_GONE, RS_GROW };
enum { BS_SLEEP, BS_RISE, BS_FIGHT, BS_OPEN, BS_CLOSE, BS_DIE, BS_DEAD };

typedef struct {
    short state, t, home;           /* home: Richtung vom Stock aus               */
    long  bx, bz;                   /* Fuss der Ranke am Stock                    */
    long  tx, tz;                   /* Spitze (Boden)                              */
    short ty;                       /* Hoehe der Spitze (negativ = oben)           */
    long  aimX, aimZ;               /* Ziel des Schlags                            */
    short grow;                     /* 0..4096: wie weit die Ranke heraus ist      */
    VECTOR seg[SEGS + 1];           /* Punkte entlang der Ranke (fuer Zeichnen und Treffer) */
} Ranke;

typedef struct {
    short state, t, hp, hits, open;  /* open: Bluete 0 = zu .. 4096 = offen          */
    short attackT, seedT, rise, hurtT;
    Ranke r[RANKEN];
} Boss;

static Boss boss;

static void boss_reset(void)
{
    int i;
    boss.state = BS_SLEEP; boss.t = 0; boss.hp = BOSS_HP; boss.hits = 0; boss.open = 0;
    boss.attackT = 120; boss.seedT = 150; boss.rise = 0; boss.hurtT = 0;
    for (i = 0; i < RANKEN; i++) {
        Ranke *r = &boss.r[i];
        r->home = (short)(512 + i * 1024);
        r->bx = (isin(r->home) * 120) >> 12;
        r->bz = (icos(r->home) * 120) >> 12;
        r->state = RS_IDLE; r->t = rnd(200); r->grow = 4096;
        r->tx = r->bx; r->tz = r->bz; r->ty = -100;
    }
}

static int ranken_alive(void)
{
    int i, n = 0;
    for (i = 0; i < RANKEN; i++) if (boss.r[i].state < RS_BURN || boss.r[i].state == RS_GROW) n++;
    return n;
}

/* Punkte der Ranke: eine Kurve vom Fuss (Boden) ueber einen hohen Bogen zur Spitze */
static void ranke_shape(Ranke *r)
{
    int k;
    long cx = r->bx + ((r->tx - r->bx) * 3) / 10, cz = r->bz + ((r->tz - r->bz) * 3) / 10;
    int cy = -170 - (iabs(r->ty) >> 1);
    for (k = 0; k <= SEGS; k++) {
        int t = (k << 12) / SEGS, u = 4096 - t;
        long a = (u * u) >> 12, b = (2 * u * t) >> 12, c = (t * t) >> 12;
        VECTOR *p = &r->seg[k];
        p->vx = (a * r->bx + b * cx + c * r->tx) >> 12;
        p->vy = (b * cy + c * r->ty) >> 12;
        p->vz = (a * r->bz + b * cz + c * r->tz) >> 12;
        /* eine verbrannte oder wachsende Ranke ist kuerzer */
        if (r->grow < 4096) {
            p->vx = r->bx + (((p->vx - r->bx) * r->grow) >> 12);
            p->vy = ((p->vy * r->grow) >> 12);
            p->vz = r->bz + (((p->vz - r->bz) * r->grow) >> 12);
        }
    }
}

static int boss_phase(void) { return boss.hp > 6 ? 1 : boss.hp > 3 ? 2 : 3; }

static void ranke_update(Ranke *r, int i)
{
    int sway = (isin(frame * 20 + i * 900) * 260) >> 12, d, reach = SEGS * SEG_LEN + 40;
    long idleX = r->bx + ((isin(r->home + sway) * 330) >> 12), idleZ = r->bz + ((icos(r->home + sway) * 330) >> 12);
    r->t++;
    switch (r->state) {
    case RS_IDLE:
        r->tx += (idleX - r->tx) / 8; r->tz += (idleZ - r->tz) / 8; r->ty += (-110 - r->ty) / 8;
        break;
    case RS_RAISE: {
        /* hebt sich ueber das Ziel und zittert: Zeit zum Ausweichen */
        int k = clampi(r->t * 100, 0, 4096);
        r->tx += ((r->aimX - r->tx) * k) >> 15;
        r->tz += ((r->aimZ - r->tz) * k) >> 15;
        r->ty += (-300 - r->ty) / 6;
        if (r->t > 30) { r->tx += rnd(9) - 4; r->tz += rnd(9) - 4; }
        if (r->t >= 44) { r->state = RS_SLAM; r->t = 0; }
        break;
    }
    case RS_SLAM:
        r->tx += (r->aimX - r->tx) / 2; r->tz += (r->aimZ - r->tz) / 2;
        r->ty += (0 - r->ty) / 2 + 8;
        if (r->ty > 0) r->ty = 0;
        if (r->t >= 6) {
            r->state = RS_GROUND; r->t = 0; r->ty = 0;
            shakeT = 6;
            sfx(&sndTuer);
            fx_puff(r->tx, -10, r->tz, 5, 110, 90, 70);
            if (dist2d(hero.x - r->tx, hero.z - r->tz) < 110) hero_hurt(2, r->tx, r->tz);
        }
        break;
    case RS_GROUND:
        if (r->t >= 60) { r->state = RS_BACK; r->t = 0; }
        break;
    case RS_BACK:
        r->tx += (idleX - r->tx) / 6; r->tz += (idleZ - r->tz) / 6; r->ty += (-110 - r->ty) / 6;
        if (r->t >= 24) { r->state = RS_IDLE; r->t = 0; }
        break;
    case RS_BURN:
        r->grow = (short)clampi(4096 - r->t * 110, 0, 4096);
        if ((frame & 1) == 0) {
            int k = rnd(SEGS + 1);
            fx_add(C_FLAME, r->seg[k].vx, r->seg[k].vy - 20, r->seg[k].vz, 0, -14, 0, 20, 26, -8, 255, 130, 40, 1);
        }
        if (r->grow == 0) { r->state = RS_GONE; r->t = 0; }
        break;
    case RS_GONE:
        /* waechst nach zwoelf Sekunden: alle vier rasch genug verbrennen! */
        if (boss.state == BS_FIGHT && r->t >= 720) { r->state = RS_GROW; r->t = 0; }
        break;
    case RS_GROW:
        r->grow = (short)clampi(r->t * 100, 0, 4096);
        r->tx += (idleX - r->tx) / 6; r->tz += (idleZ - r->tz) / 6; r->ty += (-110 - r->ty) / 6;
        if (r->grow == 4096) { r->state = RS_IDLE; r->t = 0; }
        break;
    }
    /* nie weiter als die Ranke lang ist */
    d = dist2d(r->tx - r->bx, r->tz - r->bz);
    if (d > reach) { r->tx = r->bx + (r->tx - r->bx) * reach / d; r->tz = r->bz + (r->tz - r->bz) * reach / d; }
    ranke_shape(r);
}

static void boss_spawn_moos(void)
{
    int n = 0, i;
    for (i = 0; i < cur->nen; i++) if (cur->en[i].alive) n++;
    if (n >= 2) return;
    enemy_add(cur, EN_MOOS, 3, 6);
    enemy_add(cur, EN_MOOS, 9, 6);
    fx_puff(TILE_X(3), -20, TILE_Z(6), 6, 90, 140, 60);
    fx_puff(TILE_X(9), -20, TILE_Z(6), 6, 90, 140, 60);
}

static void boss_update(void)
{
    int i, ph;
    if (!cur->boss || boss.state == BS_DEAD) return;
    boss.t++;
    if (boss.hurtT > 0) boss.hurtT--;
    ph = boss_phase();
    switch (boss.state) {
    case BS_SLEEP:
        break;
    case BS_RISE:
        boss.rise = (short)clampi(boss.t * 60, 0, 4096);
        if ((frame & 3) == 0) fx_puff(rnd(400) - 200, -10, rnd(400) - 200, 1, 100, 80, 60);
        if (boss.t == 40) { sfx(&sndSchrei); shakeT = 30; }
        if (boss.t >= 90) { boss.state = BS_FIGHT; boss.t = 0; music(2); }
        break;
    case BS_FIGHT:
        if (--boss.attackT <= 0) {
            int pick = -1, k;
            for (k = 0; k < RANKEN; k++) {
                Ranke *r = &boss.r[(k + frame) % RANKEN];
                if (r->state == RS_IDLE) { pick = (k + frame) % RANKEN; break; }
            }
            if (pick >= 0) {
                Ranke *r = &boss.r[pick];
                r->state = RS_RAISE; r->t = 0;
                r->aimX = hero.x; r->aimZ = hero.z;
            }
            boss.attackT = (short)(ph == 1 ? 100 : ph == 2 ? 80 : 64);
        }
        if (ph >= 2 && --boss.seedT <= 0) {
            int a = r3d_atan2((int)hero.x, (int)hero.z), k;
            for (k = -1; k <= 1; k++)
                shot_add(SH_SEED, (isin(a + k * 300) * 90) >> 12, (icos(a + k * 300) * 90) >> 12, -110,
                         (isin(a + k * 300) * 4) >> 12, (icos(a + k * 300) * 4) >> 12);
            sfx(&sndPuff);
            boss.seedT = (short)(ph == 2 ? 170 : 130);
        }
        if (ranken_alive() == 0) { boss.state = BS_OPEN; boss.t = 0; boss.hits = 0; sfx(&sndSchrei); }
        break;
    case BS_OPEN:
        boss.open = (short)clampi(boss.t * 140, 0, 4096);
        if (boss.t >= 330 || boss.hits >= 3) { boss.state = BS_CLOSE; boss.t = 0; }
        break;
    case BS_CLOSE:
        boss.open = (short)clampi(4096 - boss.t * 140, 0, 4096);
        if (boss.t == 30) {
            for (i = 0; i < RANKEN; i++) { boss.r[i].state = RS_GROW; boss.r[i].t = 0; }
            if (ph == 3) boss_spawn_moos();
            sfx(&sndSchrei);
        }
        if (boss.t >= 70) { boss.state = BS_FIGHT; boss.t = 0; boss.attackT = 60; }
        break;
    case BS_DIE:
        boss.open = (short)clampi(4096 - boss.t * 40, 0, 4096);
        boss.rise = (short)clampi(4096 - (boss.t - 60) * 40, 0, 4096);
        if ((frame & 3) == 0) fx_puff(rnd(300) - 150, -40 - rnd(80), rnd(300) - 150, 2, 200, 150, 90);
        if (boss.t % 20 == 0) flash(4, 140, 120, 80);
        shakeT = 2;
        if (boss.t >= 170) { boss.state = BS_DEAD; event_done(8); }
        break;
    }
    if (boss.state != BS_SLEEP && boss.state != BS_DIE) for (i = 0; i < RANKEN; i++) ranke_update(&boss.r[i], i);
    if (boss.state == BS_DIE) for (i = 0; i < RANKEN; i++) { boss.r[i].grow = (short)clampi(boss.r[i].grow - 80, 0, 4096); ranke_shape(&boss.r[i]); }
    /* Beruehrung: eine Ranke am Boden oder beim Schlagen */
    for (i = 0; i < RANKEN; i++) {
        Ranke *r = &boss.r[i];
        int k;
        if (r->state >= RS_BURN || boss.state == BS_DIE) continue;
        for (k = SEGS / 2; k <= SEGS; k++)
            if (r->seg[k].vy > -60 && dist2d(hero.x - r->seg[k].vx, hero.z - r->seg[k].vz) < HR + 22) { hero_hurt(1, r->seg[k].vx, r->seg[k].vz); break; }
    }
    /* der Wurzelstock ist fest: Fenn wird hinausgeschoben */
    if (boss.state != BS_DEAD && boss.rise > 1000) {
        int d = dist2d(hero.x, hero.z);
        if (d < BOSS_R + HR && d > 0) { hero.x = hero.x * (BOSS_R + HR) / d; hero.z = hero.z * (BOSS_R + HR) / d; }
    }
}

/* Schwert: die Ranken weichen nicht (klirr), der offene Kern nimmt Schaden */
static void boss_sword(void)
{
    int i, k;
    if (!cur->boss || boss.state == BS_SLEEP || boss.state >= BS_DIE) return;
    if (boss.open > 3000 && boss.hurtT == 0 && in_arc(0, 0, BOSS_R + 150, 900)) {
        boss.hp--;
        boss.hits++;
        boss.hurtT = 20;
        sfx(&sndTreffer);
        fx_sparks(0, -110, 0, 10, 255, 240, 120);
        flash(3, 120, 100, 60);
        if (boss.hp <= 0) { boss.state = BS_DIE; boss.t = 0; sfx(&sndSchrei); music(-1); }
        return;
    }
    for (i = 0; i < RANKEN; i++) {
        Ranke *r = &boss.r[i];
        if (r->state >= RS_BURN) continue;
        for (k = 2; k <= SEGS; k++)
            if (r->seg[k].vy > -150 && in_arc(r->seg[k].vx, r->seg[k].vz, 150, 1000)) {
                if (boss.hurtT == 0) {
                    sfx(&sndKlirr);
                    fx_sparks(r->seg[k].vx, r->seg[k].vy, r->seg[k].vz, 5, 200, 255, 140);
                    boss.hurtT = 12;
                }
                return;
            }
    }
}

/* Feuerball: eine Ranke faengt Feuer */
static int boss_fire(const Shot *s)
{
    int i, k;
    if (!cur->boss || boss.state == BS_SLEEP || boss.state >= BS_DIE) return 0;
    for (i = 0; i < RANKEN; i++) {
        Ranke *r = &boss.r[i];
        if (r->state >= RS_BURN) continue;
        for (k = 1; k <= SEGS; k++)
            if (r->seg[k].vy > s->y - 90 && dist2d(s->x - r->seg[k].vx, s->z - r->seg[k].vz) < 56) {
                r->state = RS_BURN; r->t = 0;
                sfx(&sndBrennen);
                return 1;
            }
    }
    if (dist2d(s->x, s->z) < BOSS_R - 20) return 1;      /* prallt am Stock ab */
    return 0;
}

/* ================================================================== Tueren und Ereignisse */

static int bannerT;                     /* Name des Raumes einblenden                   */
static int shutSoundT;                  /* das Gitter faellt kurz nach dem Eintreten zu */

static void door_bump(int side)
{
    int d = cur->door[side], k;
    if (d < 0 || (shutActive && doors[d].shut == cur->id)) return;
    k = doors[d].kind;
    if (HAS(save.doorsOpen, d) || k == DK_OPEN) return;
    if (k == DK_KEY && save.keys > 0) {
        save.keys--;
        save.doorsOpen |= (u_short)(1 << d);
        sfx(&sndSchluessel);
        return;
    }
    if (k == DK_BIGKEY && save.bigKey) {
        save.doorsOpen |= (u_short)(1 << d);
        sfx(&sndSchluessel);
        shakeT = 8;
        return;
    }
    if (doorText[k]) say(doorText[k]);
}

static void door_burn(int side)
{
    int d = cur->door[side];
    if (d < 0 || doors[d].kind != DK_ROOTS || HAS(save.doorsOpen, d)) return;
    save.doorsOpen |= (u_short)(1 << d);
    sfx(&sndBrennen);
}

/* Tueren gehen auf und zu (Gitter fahren hoch, Wurzeln verbrennen) */
static void doors_update(Room *rm)
{
    int s;
    for (s = 0; s < 4; s++) {
        int d = rm->door[s], want, k;
        if (d < 0) continue;
        want = door_is_open(rm, s) ? 32 : 0;
        k = doors[d].kind;
        if (rm->doorOpen[s] < want) {
            int roots = k == DK_ROOTS && !(rm == cur && shutActive && doors[d].shut == rm->id);
            rm->doorOpen[s] += roots ? 1 : 2;
            if (roots && (frame & 1)) {
                long x = TILE_X(sideTile[s][0]), z = TILE_Z(sideTile[s][1]);
                fx_add(C_FLAME, x + rnd(100) - 50, -rnd(120), z + rnd(60) - 30, 0, -16, 0, 22, 26, -8, 255, 130, 40, 1);
            }
        }
        if (rm->doorOpen[s] > want) {
            rm->doorOpen[s] -= 4;
            if (rm->doorOpen[s] <= 0) { rm->doorOpen[s] = 0; sfx(&sndTuer); shakeT = 4; }
        }
    }
}

static void event_done(int room)
{
    int i;
    save.done |= (u_short)(1 << room);
    sfx(&sndRaetsel);
    if (room == 3) save.doorsOpen |= 1 << DOOR_PLATE;
    for (i = 0; i < cur->nprops; i++) {
        Prop *p = &cur->props[i];
        if (p->kind == PR_CHEST && p->hidden) {
            p->t = 50;
            fx_sparks(p->x, -40, p->z, 12, 255, 240, 160);
            fx_puff(p->x, -20, p->z, 6, 160, 150, 120);
        }
        if (room == 7 && p->kind == PR_TORCH) p->t = 0;            /* brennen jetzt fuer immer */
    }
    if (room == 7) {
        for (i = 0; i < cur->nen; i++)
            if (cur->en[i].alive && cur->en[i].kind == EN_IRR && !cur->en[i].gone) {
                cur->en[i].gone = 1;
                fx_puff(cur->en[i].x, -90, cur->en[i].z, 6, 120, 255, 160);
            }
        room_rebuild(cur);
    }
    if (room == 8) {
        Prop *p = prop_add(cur, PR_STONE, 6, 4);
        if (p) { p->t = 60; fx_sparks(p->x, -60, p->z, 16, 140, 220, 255); }
        for (i = 0; i < cur->nen; i++) if (cur->en[i].alive && !cur->en[i].gone) cur->en[i].gone = 1;
        cur->boss = 0;
        music(1);
    }
    shutActive = 0;
}

static void room_check_clear(void)
{
    int i;
    if (HAS(save.done, cur->id) || (cur->id != 4 && cur->id != 5)) return;
    for (i = 0; i < cur->nen; i++) if (cur->en[i].alive) return;
    event_done(cur->id);
}

/* ================================================================== Kamera */

#define CAM_H   1020            /* ueber dem Blickpunkt        */
#define CAM_D   700             /* suedlich vom Blickpunkt     */
#define CAM_CX  250             /* so weit folgt sie in x ...  */
#define CAM_ZS  (-190)          /* ... und in z (Sueden, Norden) */
#define CAM_ZN  110

static VECTOR camAt, camEye;
static long camGX, camGZ;

static void cam_goal(long hx, long hz, long *gx, long *gz)
{
    *gx = clampi((int)hx, -CAM_CX, CAM_CX);
    *gz = clampi((int)hz, CAM_ZS, CAM_ZN);
}

static void camera_set(long x, long z, int k)    /* k: 64 = sofort */
{
    camAt.vx += ((x - camAt.vx) * k) >> 6;
    camAt.vy = -40;
    camAt.vz += ((z - camAt.vz) * k) >> 6;
    camEye.vx = camAt.vx;
    camEye.vy = camAt.vy - CAM_H;
    camEye.vz = camAt.vz - CAM_D;
}

static void camera_apply(void)
{
    VECTOR eye = camEye, at = camAt;
    if (shakeT > 0) {
        int s = (shakeT & 1) ? shakeT * 2 : -shakeT * 2;
        eye.vy += s; at.vy += s;
        shakeT--;
    }
    r3d_camera_lookat(&eye, &at);
}

/* ================================================================== Raumwechsel */

#define TRANS_LEN 52
static int transT, transTo;
static long transDX, transDZ, transAX, transAZ, transBX, transBZ;

static void room_enter(void)
{
    int s;
    const RoomDef *d = &roomDefs[cur->id];
    save.visited |= (u_short)(1 << cur->id);
    save.room = (u_char)cur->id;
    save.x = (short)hero.entryX;
    save.z = (short)hero.entryZ;
    bannerT = 150;
    shutActive = 0;
    for (s = 0; s < 4; s++) {
        int dd = cur->door[s];
        if (dd >= 0 && doors[dd].shut == cur->id && !HAS(save.done, cur->id)) { shutActive = 1; shutSoundT = 1; }
    }
    if (cur->id == 8 && !HAS(save.done, 8)) {
        music(-1);
        boss_reset();
        boss.state = BS_RISE;
    } else {
        music(d->music);
    }
    if (d->style == ST_OUTDOOR) { r3d_set_fog(0, 0, 0, 0, 0); gfx_set_clear_color(24, 40, 20); }
    else r3d_set_fog(1500, 4600, 0, 0, 0);
}

static void transition_start(int side)
{
    static const signed char inX[4] = { 0, -1, 0, 1 }, inZ[4] = { -1, 0, 1, 0 };
    int d = cur->door[side], toSide, i;
    long ex, ez;
    if (d < 0) return;
    transTo = door_other(d, cur->id, &toSide);
    room_load(nxt, transTo);
    room_offset(cur->id, transTo, &transDX, &transDZ);
    /* Ziel: eine Kachel hinter der Tuer des neuen Raumes (in seinen Koordinaten) */
    ex = TILE_X(sideTile[toSide][0]) + inX[toSide] * T;
    ez = TILE_Z(sideTile[toSide][1]) + inZ[toSide] * T;
    hero.entryX = ex;
    hero.entryZ = ez;
    hero_act(H_AUTO);
    hero.face = (short)(side * 1024);
    hero.autoDX = (ex + transDX - hero.x) / TRANS_LEN;
    hero.autoDZ = (ez + transDZ - hero.z) / TRANS_LEN;
    transAX = camAt.vx; transAZ = camAt.vz;
    cam_goal(ex, ez, &transBX, &transBZ);
    transBX += transDX; transBZ += transDZ;
    transT = 1;
    for (i = 0; i < MAX_SHOTS; i++) shots[i].alive = 0;
    for (i = 0; i < MAX_DROPS; i++) drops[i].alive = 0;
}

static void transition_update(void)
{
    int k = ease((transT << 12) / TRANS_LEN), i;
    camAt.vx = transAX + (((transBX - transAX) * k) >> 12);
    camAt.vz = transAZ + (((transBZ - transAZ) * k) >> 12);
    camera_set(camAt.vx, camAt.vz, 0);
    if (++transT <= TRANS_LEN) return;
    /* angekommen: der neue Raum wird der aktuelle, alles rueckt in seine Koordinaten */
    { Room *t = cur; cur = nxt; nxt = t; }
    nxt->id = -1;
    hero.x = hero.entryX;
    hero.z = hero.entryZ;
    camAt.vx -= transDX; camAt.vz -= transDZ;
    camera_set(camAt.vx, camAt.vz, 0);
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    transT = 0;
    hero_act(H_WALK);
    room_enter();
}

/* geht Fenn durch eine offene Tuer hinaus? */
static void check_exit(void)
{
    int s, c = tile_c(hero.x), r = tile_r(hero.z);
    for (s = 0; s < 4; s++) {
        if (cur->door[s] < 0 || c != sideTile[s][0] || r != sideTile[s][1] || cur->doorOpen[s] < 32) continue;
        if ((s == SIDE_N && hero.z > HALF_H - 40) || (s == SIDE_S && hero.z < -HALF_H + 40) ||
            (s == SIDE_E && hero.x > HALF_W - 40) || (s == SIDE_W && hero.x < -HALF_W + 40)) {
            transition_start(s);
            return;
        }
    }
}

/* ================================================================== Zeichnen: die Welt */

#define RANKE_LEN 99            /* Laenge des Ranken-Glieds im Mesh (Skalierung 150) */

static int showHero;            /* auf dem Titelbild steht Fenn nicht im Bild */

static void draw_mesh_at(int m, long x, long y, long z, int rotY)
{
    VECTOR pos;
    SVECTOR rot;
    pos.vx = x; pos.vy = y; pos.vz = z;
    rot.vx = 0; rot.vy = (short)rotY; rot.vz = 0;
    r3d_draw_mesh(&meshes[m], &pos, &rot);
}

/* Mesh mit Nicken rx, Gieren ry und Skalierung je Achse (4096 = 1) */
static void draw_mesh_scaled(int m, long x, long y, long z, int rx, int ry, int sx, int sy, int sz)
{
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int i;
    pos.vx = x; pos.vy = y; pos.vz = z;
    rot.vx = (short)rx; rot.vy = (short)ry; rot.vz = 0;
    r3d_object_matrix(&w, &pos, &rot);
    for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * sx) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * sy) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * sz) >> 12);
    }
    r3d_draw_mesh_matrix(&meshes[m], 0, &w);
}

static void glow(long x, long y, long z, int size, int r, int g, int b)
{
    VECTOR p;
    p.vx = x; p.vy = y; p.vz = z;
    fx_quad(&p, size, C_GLOW, r, g, b, 1, -30);
}

/* Rahmen und Verschluss der Tueren. Die Suedwand ist niedrig: dort kein Rahmen, und der
   Verschluss ist flacher, damit er Fenn nicht verdeckt */
static void draw_doors(Room *rm, long ox, long oz)
{
    int s;
    for (s = 0; s < 4; s++) {
        int d = rm->door[s], open = rm->doorOpen[s], k, m, rot = (s & 1) ? 1024 : 0, low = s == SIDE_S;
        long x = TILE_X(sideTile[s][0]) + ox, z = TILE_Z(sideTile[s][1]) + oz;
        if (d < 0) continue;
        if (s == SIDE_N) draw_mesh_at(M_RAHMEN, x, 0, z, rot);
        else if (!low) draw_mesh_scaled(M_RAHMEN, x, 0, z, 0, rot, 4096, 3530, 4096);   /* Seitenwand ist niedriger */
        if (open >= 32) continue;
        k = doors[d].kind;
        if (rm == cur && shutActive && doors[d].shut == rm->id) k = DK_BARS;
        if (k == DK_ROOTS) {
            int sc = ((32 - open) << 12) / 32;
            if (sc > 0) draw_mesh_scaled(M_WURZELN, x, 0, z, 0, rot, 4096, low ? sc * 2 / 5 : sc, 4096);
            continue;
        }
        m = k == DK_KEY ? M_TUER : k == DK_BIGKEY ? M_BOSSTUER : M_GITTER;
        if (low) draw_mesh_scaled(m, x, 0, z, 0, rot, 4096, ((32 - open) * 1640) >> 5, 4096);
        else draw_mesh_at(m, x, -open * 5, z, rot);
    }
}

static void draw_props(Room *rm, long ox, long oz)
{
    int i;
    for (i = 0; i < rm->nprops; i++) {
        Prop *p = &rm->props[i];
        long x = p->x + ox, z = p->z + oz;
        if (p->hidden) {
            /* die Truhe erscheint: waechst blinkend aus dem Boden */
            if (p->t > 0 && (frame & 2)) {
                int k = 4096 - p->t * 60;
                draw_mesh_scaled(M_TRUHE, x, 0, z, 0, 2048, k, k, k);
            }
            continue;
        }
        switch (p->kind) {
        case PR_TORCH:
            draw_mesh_at(M_FACKEL, x, 0, z, 0);
            if (p->state) {
                int f = 190 + ((isin(frame * 90 + i * 700) * 40) >> 12) + rnd(20);
                if (p->t > 0 && p->t < 180 && (frame & 4)) f = f * 2 / 3;   /* brennt bald aus */
                glow(x, -100, z, 90, f, (f * 120) >> 8, (f * 50) >> 8);
                glow(x, -96, z, 30, 255, 220, 140);
            }
            break;
        case PR_CHEST: {
            VECTOR pos;
            SVECTOR rot;
            draw_mesh_at(M_TRUHE, x, 0, z, 2048);
            /* der Deckel dreht sich um sein Scharnier an der Rueckseite */
            pos.vx = x; pos.vy = -48; pos.vz = z + 28;
            rot.vx = (short)(p->state ? clampi(p->t * 50, 0, 1400) : 0); rot.vy = 2048; rot.vz = 0;
            r3d_draw_mesh(&meshes[M_DECKEL], &pos, &rot);
            if (p->state && p->t < 30) glow(x, -60, z, 70, 200, 180, 100);
            break;
        }
        case PR_JAR: if (p->state) draw_mesh_at(M_KRUG, x, 0, z, (p->c * 300) & 4095); break;
        case PR_BLOCK: if (p->state) draw_mesh_at(M_BLOCK, x, 0, z, 0); break;
        case PR_STATUE: draw_mesh_at(M_SAEULE, x, 0, z, (hash2(p->c, p->r) << 4) & 4095); break;
        case PR_TREE:
            /* die unterste Reihe steht zwischen Kamera und Fenn: dort nur niedrige Buesche */
            if (p->r == RH - 1) draw_mesh_scaled(M_LAUBBAUM, x, 0, z, 0, p->c << 9, 3600, 1500, 3600);
            else draw_mesh_at(p->var & 1 ? M_LAUBBAUM : M_TANNE, x, 0, z, (p->var << 10) + (p->c << 7));
            break;
        case PR_GRASS: if (p->state) draw_mesh_at(M_GRAS, x, 0, z, (p->c * 700 + p->r * 300) & 4095); break;
        case PR_TABLET: draw_mesh_at(M_TAFEL, x, 0, z, 2048); break;
        case PR_SPRING:
            draw_mesh_at(M_QUELLE, x, 0, z, 2048);
            if (HAS(save.done, 8)) {                    /* die Quelle fliesst wieder */
                VECTOR c;
                c.vx = x; c.vy = -34; c.vz = z;
                fx_flat(&c, 60, frame * 4, C_RING, 50, 120, 200, 1);
                if ((frame & 1) == 0)
                    fx_drop(C_DROP, x + rnd(10) - 5, -70, z + rnd(10) - 5, rnd(17) - 8, -70 - rnd(30), rnd(17) - 8,
                            4, 44, 7, 120, 190, 255, 1);
            }
            break;
        case PR_STONE: {
            int up = p->t * 3;                          /* steigt aus dem Boden */
            draw_mesh_scaled(M_QUELLSTEIN, x, 0, z, 0, frame * 8, 4096, 4096 - p->t * 60, 4096);
            glow(x, -70 + up, z, 100 + ((isin(frame * 50) * 20) >> 12), 60, 140, 200);
            break;
        }
        case PR_SPIKES: draw_mesh_at(M_STACHELN, x, 0, z, 0); break;
        case PR_PLATE: draw_mesh_at(M_PLATTE, x, p->state ? 0 : 6, z, 0); break;
        }
    }
}

static void draw_room(Room *rm, long ox, long oz)
{
    VECTOR pos;
    SVECTOR rot;
    if (rm->id < 0) return;
    pos.vx = ox; pos.vy = 0; pos.vz = oz;
    rot.vx = rot.vy = rot.vz = 0;
    r3d_draw_mesh(&rm->floorMesh, &pos, &rot);
    r3d_draw_mesh(&rm->wallMesh, &pos, &rot);
    draw_props(rm, ox, oz);
    draw_doors(rm, ox, oz);
}

static void draw_enemy(const Enemy *e, long ox, long oz)
{
    VECTOR pos;
    int sx = 4096, sy = 4096, pitch = 0, m;
    long x = e->x + ox, z = e->z + oz, y = e->y;
    if (!e->alive) return;
    if (e->inv > 0 && (frame & 2) && !e->gone) return;          /* blinkt nach einem Treffer */
    switch (e->kind) {
    case EN_MOOS:
        m = M_MOOSLING;
        if (e->state == 0) { int s = isin(frame * 60 + e->phase); sy = 4096 + s / 10; sx = 4096 - s / 20; }
        else { sy = 4096 + 600; sx = 4096 - 400; }                /* im Sprung gestreckt */
        break;
    case EN_KAEFER: case EN_PANZER:
        m = e->kind == EN_PANZER ? M_PANZERKAEFER : M_KAEFER;
        y += (isin(frame * 66 + e->phase) * 3) >> 12;
        if (e->state == 1) { pitch = -DEG(5); x += rnd(5) - 2; }  /* Anlauf: duckt sich und zittert */
        if (e->state == 2) pitch = -DEG(8);
        if (e->state == 3) pitch = DEG(10) + ((isin(frame * 120) * DEG(5)) >> 12);   /* benommen */
        break;
    default:
        m = M_IRRLICHT;
        break;
    }
    if (e->gone) { sx = sy = 4096 - e->gone * 160; if (sx <= 0) return; }
    pos.vx = x; pos.vy = 0; pos.vz = z;
    r3d_shadow(&pos, enemyDefs[(int)e->kind].radius, e->kind == EN_IRR ? 50 : 90);
    draw_mesh_scaled(m, x, y, z, pitch, e->face, sx, sy, sx);
    if (e->kind == EN_IRR) {
        int f = 170 + ((isin(frame * 150 + e->phase) * 50) >> 12);
        if (e->gone) f = (f * (24 - e->gone)) / 24;
        if (f > 0) glow(x, y, z, 70, (f * 140) >> 8, f, (f * 120) >> 8);
    }
    if (e->state == 3 && e->kind != EN_MOOS && e->kind != EN_IRR) {     /* Sterne ueber dem Kopf */
        int a = frame * 80;
        glow(x + ((isin(a) * 40) >> 12), -100 - enemyDefs[(int)e->kind].radius / 2, z + ((icos(a) * 40) >> 12), 14, 255, 240, 120);
    }
}

static void draw_hero(void)
{
    Hero *h = &hero;
    MATRIX w;
    VECTOR pos;
    SVECTOR rot;
    int i, k = 4096;
    if (h->inv > 0 && (frame & 2) && h->act != H_HOLD) return;
    pos.vx = h->x; pos.vy = 0; pos.vz = h->z;
    if (h->act != H_FALL) r3d_shadow(&pos, 30, 60);
    pos.vy = h->y + h->lift;
    rot.vx = 0; rot.vy = h->face; rot.vz = 0;
    if (h->act == H_ROLL) rot.vx = (short)-clampi((h->t * 4096) / 18, 0, 4096);   /* Rolle vorwaerts */
    if (h->act == H_FALL) k = clampi(4096 - h->t * 70, 600, 4096);                  /* faellt in die Tiefe */
    r3d_object_matrix(&w, &pos, &rot);
    if (h->act == H_ROLL) {
        /* um die Koerpermitte (45 ueber dem Boden) drehen statt um die Fuesse */
        w.t[0] += (w.m[0][1] * 45) >> 12;
        w.t[1] += ((w.m[1][1] * 45) >> 12) - 45;
        w.t[2] += (w.m[2][1] * 45) >> 12;
    }
    if (k != 4096) for (i = 0; i < 3; i++) {
        w.m[i][0] = (short)((w.m[i][0] * k) >> 12);
        w.m[i][1] = (short)((w.m[i][1] * k) >> 12);
        w.m[i][2] = (short)((w.m[i][2] * k) >> 12);
    }
    r3d_draw_mesh_bones(&meshes[M_FENN], h->skel.mat, &w);
    /* Schwertbogen flach vor Fenn */
    if (h->act == H_SWING && h->t >= 2 && h->t <= 10) {
        VECTOR c;
        int a = 255 - (h->t - 2) * 26;
        c.vx = h->x + ((isin(h->face) * 100) >> 12);
        c.vy = -60;
        c.vz = h->z + ((icos(h->face) * 100) >> 12);
        fx_flat(&c, 120, h->face, C_ARC, (a * 200) >> 8, (a * 230) >> 8, a, 1);
    }
    /* der gefundene Gegenstand ueber dem Kopf */
    if (h->act == H_HOLD && h->holdItem) {
        static const char itemMesh[5] = { 0, M_SCHLUESSEL, M_GLUTSTAB, M_GROSSERSCHLUESSEL, M_LEBENSKERN };
        draw_mesh_at(itemMesh[h->holdItem], h->x, -200, h->z, frame * 24);
        glow(h->x, -190, h->z, 80, 160, 150, 100);
    }
    /* Feuer in der Hand beim Werfen */
    if (h->act == H_CAST && h->t < 8) {
        VECTOR hand;
        hero_point(B_LARM_L, -19, -76, 10, &hand);
        fx_quad(&hand, 26, C_GLOW, 255, 140, 50, 1, -30);
    }
}

static void draw_boss(void)
{
    int i, k, rise = boss.rise, sxz, sy;
    if (!cur->boss || boss.state == BS_SLEEP || rise <= 0) return;
    /* waechst aus dem Boden: in der Hoehe gestaucht (ein abgesenktes Mesh waere durch den
       Boden zu sehen, die PS1 hat keinen Tiefenpuffer) */
    sy = clampi(rise, 300, 4096);
    sxz = 2400 + ((rise * 1696) >> 12);
    draw_mesh_scaled(M_WURZSTOCK, 0, 0, 0, 0, 0, sxz, sy, sxz);
    if (rise > 1500) {
        for (i = 0; i < 5; i++) {
            int pitch = 1100 - ((950 * boss.open) >> 12), yaw = i * 819 + frame * 3;
            VECTOR pos;
            SVECTOR rot;
            pos.vx = (isin(yaw) * 26) >> 12; pos.vy = (-60 * sy) >> 12; pos.vz = (icos(yaw) * 26) >> 12;
            rot.vx = (short)pitch; rot.vy = (short)yaw; rot.vz = 0;
            r3d_draw_mesh(&meshes[M_BLUETE], &pos, &rot);
        }
        {
            int up = ((-90 - ((boss.open * 40) >> 12)) * sy) >> 12, f = 150 + ((isin(frame * 70) * 60) >> 12);
            draw_mesh_at(M_KERN, 0, up, 0, frame * 10);
            if (boss.hurtT > 0 && boss.open > 2000) glow(0, up, 0, 140, 255, 80, 60);
            else if (boss.open > 2000) glow(0, up, 0, 130, f, (f * 220) >> 8, (f * 90) >> 8);
            else glow(0, up, 0, 60, f / 2, f / 3, f / 6);
        }
    }
    for (i = 0; i < RANKEN; i++) {
        Ranke *r = &boss.r[i];
        int shake = r->state == RS_RAISE && r->t > 30 ? rnd(7) - 3 : 0;
        if (r->grow <= 0) continue;
        /* jedes Glied zeigt von seinem Punkt zum naechsten und wird auf dessen Abstand gestreckt */
        for (k = 0; k < SEGS; k++) {
            const VECTOR *a = &r->seg[k], *b = &r->seg[k + 1];
            long dx = b->vx - a->vx, dy = b->vy - a->vy, dz = b->vz - a->vz;
            int hl = dist2d(dx, dz), len = dist2d(hl, dy), th = 4096 - k * 220;
            if (len < 2) continue;
            draw_mesh_scaled(M_RANKE, a->vx + shake, a->vy, a->vz, r3d_atan2((int)-dy, hl), r3d_atan2((int)dx, (int)dz),
                             th, th, (len << 12) / RANKE_LEN);
        }
        if (r->state == RS_RAISE) glow(r->seg[SEGS].vx, r->seg[SEGS].vy, r->seg[SEGS].vz, 50, 150, 70, 40);
    }
}

static void draw_shots(void)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        VECTOR p;
        if (!s->alive) continue;
        p.vx = s->x; p.vy = s->y; p.vz = s->z;
        if (s->kind == SH_FIRE) {
            fx_quad(&p, 56, C_GLOW, 255, 140, 50, 1, -30);
            fx_quad(&p, 22, C_ORB, 255, 230, 160, 1, -40);
        } else if (s->kind == SH_ORB) {
            fx_quad(&p, 40, C_GLOW, 90, 220, 120, 1, -30);
            fx_quad(&p, 14, C_ORB, 200, 255, 200, 1, -40);
        } else {
            fx_quad(&p, 30, C_GLOW, 200, 160, 60, 1, -30);
            fx_quad(&p, 12, C_ORB, 230, 200, 120, 1, -40);
        }
        p.vy = 0;
        r3d_shadow(&p, 16, 60);
    }
    for (i = 0; i < MAX_DROPS; i++) {
        Drop *d = &drops[i];
        if (!d->alive || (d->t > 480 && (frame & 4))) continue;     /* blinkt, bevor sie vergeht */
        draw_mesh_at(M_BEERE, d->x, -12 + ((isin(frame * 60 + i * 500) * 8) >> 12), d->z, frame * 16);
    }
}

static void draw_world(void)
{
    int i;
    if (cur->id < 0) return;
    draw_room(cur, 0, 0);
    for (i = 0; i < cur->nen; i++) draw_enemy(&cur->en[i], 0, 0);
    if (transT) {
        draw_room(nxt, transDX, transDZ);
        for (i = 0; i < nxt->nen; i++) draw_enemy(&nxt->en[i], transDX, transDZ);
    }
    draw_boss();
    if (showHero) draw_hero();
    draw_shots();
    fx_draw();
}

/* ================================================================== Ablauf */

enum { S_TITLE, S_HELP, S_STORY, S_PLAY, S_PAUSE, S_OVER, S_END };
static int state, stateT, helpPage, deadT, txtMsg;

static const MenuItem titleItems[] = { { "NEUES SPIEL" }, { "WEITERSPIELEN" }, { "ANLEITUNG" } };
static const MenuItem overItems[]  = { { "WEITER" }, { "SPEICHERN" }, { "ZUM TITEL" } };
static const MenuItem pauseItems[] = { { "WEITER" }, { "SPEICHERN" }, { "ZUM TITEL" } };
static Menu titleMenu, overMenu, pauseMenu;

static void set_state(int s) { state = s; stateT = 0; }

static void room_style(int id)
{
    if (roomDefs[id].style == ST_OUTDOOR) { r3d_set_fog(0, 0, 0, 0, 0); gfx_set_clear_color(24, 40, 20); }
    else r3d_set_fog(1500, 4600, 0, 0, 0);
}

static void clear_world(void)
{
    int i;
    for (i = 0; i < MAX_SHOTS; i++) shots[i].alive = 0;
    for (i = 0; i < MAX_DROPS; i++) drops[i].alive = 0;
    for (i = 0; i < MAX_FX; i++) fxs[i].life = 0;
    nxt->id = -1;
    transT = 0;
    msgOpen = 0;
    fundT = 0;
    shutActive = 0;
}

static void camera_follow(int k)
{
    cam_goal(hero.x, hero.z, &camGX, &camGZ);
    camera_set(camGX, camGZ, k);
}

static void new_game(void)
{
    int i;
    for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
    save.version = SAVE_VERSION;
    save.maxHp = 6;                         /* drei Lebenstropfen, jeder hat zwei Haelften */
}

static void save_card(void)
{
    save.version = SAVE_VERSION;
    cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardMsgT = 150;
    if (cardMsg == CARD_OK) { hasSave = 1; cardRoom = save.room; cardWon = save.won; sfx(&sndSelect); }
    else sfx(&sndDeny);
}

/* Titelbild: der Platz vor dem Tempel, die Kamera schwenkt langsam */
static void go_title(void)
{
    clear_world();
    room_load(cur, 0);
    room_style(0);
    showHero = 0;
    cardMsgT = 0;
    set_state(S_TITLE);
}

/* ins Spiel: neu am Start oder am Eintrittspunkt des gespeicherten Raumes */
static void start_play(int fresh)
{
    Hero *h = &hero;
    clear_world();
    room_load(cur, fresh ? 0 : save.room);
    h->x = fresh ? cur->startX : save.x;
    h->z = fresh ? cur->startZ : save.z;
    h->entryX = h->x; h->entryZ = h->z;
    h->y = 0; h->face = 0; h->inv = 0; h->cool = 0; h->kx = h->kz = 0;
    h->pushT = h->bumpT = 0; h->speed = 0; h->holdItem = 0;
    h->hp = (short)save.maxHp;
    hero_act(H_WALK);
    h->blend = 0;
    hero_pose();
    if (!fresh) h->inv = 90;                /* nach dem Weiterspielen kurz unverwundbar */
    showHero = 1;
    deadT = 0;
    cam_goal(h->x, h->z, &camGX, &camGZ);
    camAt.vx = camGX; camAt.vz = camGZ;
    camera_set(camGX, camGZ, 64);
    room_enter();
    set_state(S_PLAY);
}

static void hero_die(void)
{
    hero_act(H_DEAD);
    hero.inv = 0;
    deadT = 0;
    music(-1);
    flash(8, 140, 0, 0);
}

/* der Quellstein ist beruehrt: weisses Licht, dann der Platz vor dem Tempel */
static void start_ending(void)
{
    flash(40, 160, 200, 255);
    sfx(&sndRaetsel);
    set_state(S_END);
}

/* ---------------------------------------------------------------- Textfenster */

static void msg_update(void)
{
    if (msgShown < msgLen) {
        msgShown += 2;
        if ((frame & 3) == 0) sfx(&sndText);
        if (pad_pressed(0, PADRdown)) msgShown = msgLen;           /* X: alles auf einmal */
        if (msgShown > msgLen) msgShown = msgLen;
        return;
    }
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright)) {
        msgOpen = 0;
        sfx(&sndBack);
        if (hero.act == H_HOLD) { hero_act(H_WALK); hero.holdItem = 0; }
        hero.cool = 6;
    }
}

/* ---------------------------------------------------------------- Zustaende */

static void update_title(void)
{
    int c;
    music(0);
    camera_set((isin(frame * 4) * 240) >> 12, -90, 64);
    if (state == S_HELP) {
        if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); if (++helpPage > 1) { helpPage = 0; set_state(S_TITLE); } }
        if (pad_pressed(0, PADRright)) { sfx(&sndBack); helpPage = 0; set_state(S_TITLE); }
        return;
    }
    if (state == S_STORY) {
        if (stateT > 30 && pad_pressed(0, PADRdown)) { sfx(&sndSelect); start_play(1); }
        return;
    }
    c = menu_update(&titleMenu);
    if (titleMenu.moved) sfx(&sndMove);
    if (c == 0) { sfx(&sndSelect); new_game(); set_state(S_STORY); }
    if (c == 1) {
        /* immer den Stand von der Karte holen, nicht den eines eben abgebrochenen Spiels */
        if (hasSave && card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == SAVE_VERSION) {
            sfx(&sndSelect);
            start_play(0);
        } else sfx(&sndDeny);
    }
    if (c == 2) { sfx(&sndSelect); helpPage = 0; set_state(S_HELP); }
}

static void update_play(void)
{
    int i;
    if (pad_pressed(0, PADstart) && !msgOpen && !transT && hero.act != H_DEAD && hero.act != H_FALL) {
        sfx(&sndSelect);
        pauseMenu.cursor = 0;
        cardMsgT = 0;
        set_state(S_PAUSE);
        music_pause();
        return;
    }
    if (fundT > 0 && --fundT == 0) sfx(&sndFund);
    if (bannerT > 0) bannerT--;
    if (msgOpen) { msg_update(); hero_pose(); camera_follow(6); return; }
    if (transT) { hero_update(); transition_update(); return; }
    hero_update();
    props_update();
    for (i = 0; i < cur->nen; i++) enemy_update(&cur->en[i]);
    boss_update();
    shots_update();
    drops_update();
    doors_update(cur);
    if (hero.act == H_DEAD) {
        if (++deadT > 110) { overMenu.cursor = 0; cardMsgT = 0; set_state(S_OVER); }
    } else if (hero.act == H_WALK) check_exit();
    if (state == S_PLAY && !transT) camera_follow(6);
}

static void update_end(void)
{
    Hero *h = &hero;
    if (stateT == 1) {
        clear_world();
        save.won = 1;
        save.room = 0;
        room_load(cur, 0);
        room_style(0);
        h->x = TILE_X(3) + 20; h->z = TILE_Z(4);
        h->y = 0; h->face = 3072; h->inv = 0; h->holdItem = 0;
        hero_act(H_HOLD);                   /* beide Arme hoch */
        save.x = (short)h->x; save.z = (short)h->z;
        showHero = 1;
        cam_goal(h->x, h->z, &camGX, &camGZ);
        camAt.vx = camGX; camAt.vz = camGZ;
        camera_set(camGX, camGZ, 64);
        music(3);
        save_card();                        /* der Sieg kommt auf die Karte */
        cardMsgT = 240;
    }
    hero_pose();
    if (stateT > 200 && pad_pressed(0, PADRdown)) { sfx(&sndSelect); go_title(); }
}

static void update(void)
{
    int c;
    frame++;
    stateT++;
    if (state != S_PAUSE) {               /* in der Pause steht alles still */
        fx_update();
        if (flashT > 0) flashT--;
    }
    if (cardMsgT > 0) cardMsgT--;
    switch (state) {
    case S_TITLE: case S_HELP: case S_STORY:
        update_title();
        break;
    case S_PLAY:
        update_play();
        break;
    case S_PAUSE:
        c = menu_update(&pauseMenu);
        if (pauseMenu.moved) sfx(&sndMove);
        if (pad_pressed(0, PADstart) || c == 0 || c == MENU_BACK) { sfx(&sndBack); set_state(S_PLAY); music_resume(); }
        else if (c == 1) save_card();
        else if (c == 2) { sfx(&sndBack); music_stop(); musicOn = -1; go_title(); }
        break;
    case S_OVER:
        c = menu_update(&overMenu);
        if (overMenu.moved) sfx(&sndMove);
        if (c == 0) { sfx(&sndSelect); start_play(0); }
        if (c == 1) save_card();
        if (c == 2) { sfx(&sndBack); go_title(); }
        break;
    case S_END:
        update_end();
        break;
    }
}

/* ================================================================== Zeichnen: HUD und Bildschirme */

static void center(int stream, const char *s, int cols)
{
    int n = 0, i;
    while (s[n]) n++;
    for (i = 0; i < (cols - n) / 2; i++) FntPrint(stream, " ");
    FntPrint(stream, "%s\n", s);
}

static void spaces(int stream, int n) { while (n-- > 0) FntPrint(stream, " "); }
static void lines(int stream, int n) { while (n-- > 0) FntPrint(stream, "\n"); }

static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* Ziffern aus hud.png: 0..9, 10 = 'x' */
static void hud_digit(int x, int y, int d) { gfx_sprite_part(&hudTex, x, y, d * 7, 17, 7, 9, 2); }

static void draw_hud(void)
{
    int i, n = save.maxHp / 2, x;
    /* Lebenstropfen: voll, halb, leer */
    for (i = 0; i < n; i++) {
        int u = hero.hp >= (i + 1) * 2 ? 0 : hero.hp == i * 2 + 1 ? 12 : 24;
        if (hero.hp <= 2 && hero.hp > 0 && i == 0 && (frame & 16)) u = 24;     /* knapp: blinkt */
        gfx_sprite_part(&hudTex, 12 + i * 13, 10, u, 0, 12, 14, 2);
    }
    /* Gegenstaende oben rechts */
    x = GFX_SCREEN_W - 12;
    if (save.bigKey && !HAS(save.doorsOpen, 8)) { x -= 16; gfx_sprite_part(&hudTex, x, 10, 46, 0, 14, 14, 2); }
    if (save.rod) { x -= 16; gfx_sprite_part(&hudTex, x, 10, 60, 0, 14, 14, 2); }
    if (save.keys) {
        x -= 26;
        gfx_sprite_part(&hudTex, x, 10, 36, 0, 10, 14, 2);
        hud_digit(x + 11, 15, 10);
        hud_digit(x + 18, 15, save.keys % 10);
    }
}

/* Name des Raumes oben in der Mitte, kurz nach dem Eintreten */
static void draw_banner(void)
{
    const char *name = roomDefs[cur->id].name;
    int n = str_len(name), col = (36 - n) / 2;
    if (bannerT <= 0 || bannerT > 140) return;
    lines(txtDbg, 3);
    center(txtDbg, name, 36);
    hud_panel(16 + col * 8 - 10, 36, n * 8 + 20, 20, 6);
}

static void draw_msg(void)
{
    char buf[160];
    int i, n = msgShown < 159 ? msgShown : 159;
    for (i = 0; i < n; i++) buf[i] = msgText[i];
    buf[n] = 0;
    FntPrint(txtMsg, "%s", buf);
    hud_panel(16, 162, 288, 60, 6);
    if (msgShown >= msgLen && (frame & 16)) gfx_rect(290, 210, 6, 6, 230, 200, 120, 2);
}

/* Karte des Tempels: besuchte Raeume, Tueren dazwischen, offene Truhen, Fenn */
#define MAP_X0 32
#define MAP_Y0 40
#define MAP_CW 44
#define MAP_CH 28
#define MAP_SX 52
#define MAP_SY 34

static void draw_map(void)
{
    int i, d;
    for (d = 0; d < DOORS; d++) {
        int a = doors[d].a, b = doors[d].b, ax, ay, bx, by, open;
        u_char r, g, bl;
        if (!HAS(save.visited, a) && !HAS(save.visited, b)) continue;
        ax = MAP_X0 + roomGrid[a][0] * MAP_SX; ay = MAP_Y0 + roomGrid[a][1] * MAP_SY;
        bx = MAP_X0 + roomGrid[b][0] * MAP_SX; by = MAP_Y0 + roomGrid[b][1] * MAP_SY;
        open = doors[d].kind == DK_OPEN || HAS(save.doorsOpen, d);
        r = open ? 120 : 220; g = open ? 110 : 170; bl = open ? 96 : 60;
        if (doors[d].kind == DK_ROOTS && !open) { r = 70; g = 150; bl = 60; }
        if (ay == by) gfx_rect((ax < bx ? ax : bx) + MAP_CW, ay + MAP_CH / 2 - 3, MAP_SX - MAP_CW, 6, r, g, bl, 4);
        else gfx_rect(ax + MAP_CW / 2 - 4, (ay < by ? ay : by) + MAP_CH, 8, MAP_SY - MAP_CH, r, g, bl, 4);
    }
    for (i = 0; i < ROOMS; i++) {
        int x = MAP_X0 + roomGrid[i][0] * MAP_SX, y = MAP_Y0 + roomGrid[i][1] * MAP_SY;
        if (!HAS(save.visited, i)) continue;
        if (i == cur->id) {
            int k = (frame & 16) ? 200 : 150;
            gfx_rect(x, y, MAP_CW, MAP_CH, (u_char)k, (u_char)(k * 5 / 6), (u_char)(k / 2), 4);
            /* Fenn als Punkt */
            gfx_rect(x + (int)((hero.x + HALF_W) * MAP_CW / (RW * T)) - 2, y + (int)((HALF_H - hero.z) * MAP_CH / (RH * T)) - 2,
                     4, 4, 255, 255, 255, 2);
        } else if (i == 8) gfx_rect(x, y, MAP_CW, MAP_CH, 120, 50, 50, 4);
        else gfx_rect(x, y, MAP_CW, MAP_CH, 84, 76, 66, 4);
        if (roomDefs[i].chest && !HAS(save.chests, i)) gfx_rect(x + MAP_CW - 10, y + 4, 6, 6, 240, 200, 80, 3);
    }
    hud_panel(MAP_X0 - 12, MAP_Y0 - 12, 2 * MAP_SX + MAP_CW + 24, 4 * MAP_SY + MAP_CH + 24, 6);
}

static void draw_items_panel(int x, int y)
{
    int n = save.maxHp / 2, i;
    for (i = 0; i < n; i++) gfx_sprite_part(&hudTex, x + i * 13, y, 0, 0, 12, 14, 2);
    y += 20;
    gfx_sprite_part(&hudTex, x, y, 36, 0, 10, 14, 2);
    hud_digit(x + 11, y + 5, 10);
    hud_digit(x + 18, y + 5, save.keys % 10);
    if (save.rod) gfx_sprite_part(&hudTex, x + 32, y, 60, 0, 14, 14, 2);
    if (save.bigKey) gfx_sprite_part(&hudTex, x + 50, y, 46, 0, 14, 14, 2);
    hud_panel(x - 10, y - 30, 92, 54, 6);
}

static void draw_card_msg(int line)
{
    if (cardMsgT <= 0) return;
    lines(txtDbg, line);
    center(txtDbg, cardMsg == CARD_OK ? "AUF MEMORY CARD GESPEICHERT" : card_message(cardMsg), 36);
}

static void draw_screens(void)
{
    if (state == S_TITLE || state == S_HELP || state == S_STORY) {
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 24, 2);
        if (state == S_TITLE) {
            lines(txtDbg, 6);
            center(txtDbg, "EIN ABENTEUER IM ALTEN TEMPEL", 36);
            menu_draw(&titleMenu);
            hud_panel(titleMenu.x - 8, 128, titleMenu.w + 16, 80, 6);
            lines(txtDbg, 18);
            if (hasSave && cardWon) center(txtDbg, "DIE QUELLE FLIESST WIEDER", 36);
            else if (hasSave) {
                const char *name = roomDefs[cardRoom].name;
                spaces(txtDbg, (36 - 12 - str_len(name)) / 2);
                FntPrint(txtDbg, "SPIELSTAND: %s\n", name);
            } else center(txtDbg, "KEIN SPIELSTAND AUF DER KARTE", 36);
            return;
        }
        lines(txtDbg, 7);
        if (state == S_STORY) {
            FntPrint(txtDbg, "  DIE QUELLE DES DORFES IST\n\n"
                             "  VERSIEGT. TIEF IM ALTEN\n\n"
                             "  WURZELTEMPEL TRINKT DIE\n\n"
                             "  DORNWURZ IHR WASSER.\n\n"
                             "  FENN NIMMT DAS KURZE SCHWERT\n\n"
                             "  UND STEIGT HINAB.\n\n\n"
                             "              X LOS\n");
        } else if (helpPage == 0) {
            FntPrint(txtDbg, "  STEUERKREUZ  LAUFEN\n\n"
                             "  X            SCHWERT, LESEN,\n\n"
                             "               TRUHE OEFFNEN\n\n"
                             "  KREIS        ROLLE\n\n"
                             "  QUADRAT      FEUER (GLUTSTAB)\n\n"
                             "  START        KARTE, SPEICHERN\n");
        } else {
            FntPrint(txtDbg, "  GEGEN EINEN BLOCK LAUFEN\n\n"
                             "  SCHIEBT IHN. KRUEGE UND GRAS\n\n"
                             "  VERSTECKEN BEEREN, DIE\n\n"
                             "  LEBENSTROPFEN AUFFUELLEN.\n\n"
                             "  DORNKAEFER SIND VORNE\n\n"
                             "  GEPANZERT: VON DER SEITE!\n");
        }
        if (state == S_HELP) FntPrint(txtDbg, "\n\n            SEITE %d/2 - X\n", helpPage + 1);
        hud_panel(16, 66, 288, 140, 6);
        return;
    }
    if (state == S_END) {
        if (stateT < 30) return;
        lines(txtDbg, 1);
        center(txtDbg, "DIE QUELLE FLIESST WIEDER", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "DIE DORNWURZ IST VERBRANNT,", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "UND DAS DORF HAT WIEDER WASSER.", 36);
        FntPrint(txtDbg, "\n");
        center(txtDbg, "DANKE FUERS SPIELEN!", 36);
        hud_panel(8, 12, 304, 72, 6);
        if (cardMsgT > 0) draw_card_msg(15);
        else if (stateT > 200) {
            lines(txtDbg, 15);
            center(txtDbg, "X TITEL", 36);
            hud_panel(112, 202, 96, 20, 6);
        }
        return;
    }
    if (state == S_PAUSE) {
        center(txtDbg, roomDefs[cur->id].name, 36);
        draw_map();
        menu_draw(&pauseMenu);
        hud_panel(pauseMenu.x - 8, pauseMenu.y - 8, pauseMenu.w + 16, 72, 6);
        draw_items_panel(206, 150);
        draw_card_msg(23);
        return;
    }
    if (state == S_OVER) {
        menu_draw(&overMenu);
        hud_panel(overMenu.x - 8, 128, overMenu.w + 16, 80, 6);
        draw_card_msg(24);
        gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 60, 0, 0, 8);
        return;
    }
    /* im Spiel */
    draw_hud();
    draw_banner();
    if (msgOpen) draw_msg();
}

static void draw_overlays(void)
{
    if (flashT > 0) {
        int k = flashT;
        light_rect(clampi((flashR * k) / 6, 0, 255), clampi((flashG * k) / 6, 0, 255), clampi((flashB * k) / 6, 0, 255));
    }
}

/* ================================================================== main */

static void load_sound(u_long *data, SoundSample *s) { sound_load_vag((u_char *)data, s); }

int main(void)
{
    int i, steps;

    gfx_init(0);
    pad_init();
    r3d_init();
    sound_init();
    music_init();
    card_init();

    gfx_load_tim(ASSET_KACHELN, &tileTex);
    gfx_load_tim(ASSET_FX, &fxTex);
    gfx_load_tim(ASSET_HUD, &hudTex);
    gfx_load_tim(ASSET_LOGO, &logoTex);
    mesh_load(&meshes[M_FENN], ASSET_FENN);
    mesh_load(&meshes[M_FACKEL], ASSET_FACKEL);
    mesh_load(&meshes[M_TRUHE], ASSET_TRUHE);
    mesh_load(&meshes[M_DECKEL], ASSET_DECKEL);
    mesh_load(&meshes[M_KRUG], ASSET_KRUG);
    mesh_load(&meshes[M_BLOCK], ASSET_BLOCK);
    mesh_load(&meshes[M_RAHMEN], ASSET_RAHMEN);
    mesh_load(&meshes[M_GITTER], ASSET_GITTER);
    mesh_load(&meshes[M_TUER], ASSET_TUER);
    mesh_load(&meshes[M_BOSSTUER], ASSET_BOSSTUER);
    mesh_load(&meshes[M_WURZELN], ASSET_WURZELN);
    mesh_load(&meshes[M_SCHLUESSEL], ASSET_SCHLUESSEL);
    mesh_load(&meshes[M_GROSSERSCHLUESSEL], ASSET_GROSSERSCHLUESSEL);
    mesh_load(&meshes[M_GLUTSTAB], ASSET_GLUTSTAB);
    mesh_load(&meshes[M_LEBENSKERN], ASSET_LEBENSKERN);
    mesh_load(&meshes[M_BEERE], ASSET_BEERE);
    mesh_load(&meshes[M_GRAS], ASSET_GRAS);
    mesh_load(&meshes[M_STACHELN], ASSET_STACHELN);
    mesh_load(&meshes[M_PLATTE], ASSET_PLATTE);
    mesh_load(&meshes[M_QUELLE], ASSET_QUELLE);
    mesh_load(&meshes[M_TAFEL], ASSET_TAFEL);
    mesh_load(&meshes[M_QUELLSTEIN], ASSET_QUELLSTEIN);
    mesh_load(&meshes[M_MOOSLING], ASSET_MOOSLING);
    mesh_load(&meshes[M_KAEFER], ASSET_KAEFER);
    mesh_load(&meshes[M_PANZERKAEFER], ASSET_PANZERKAEFER);
    mesh_load(&meshes[M_IRRLICHT], ASSET_IRRLICHT);
    mesh_load(&meshes[M_WURZSTOCK], ASSET_WURZSTOCK);
    mesh_load(&meshes[M_BLUETE], ASSET_BLUETE);
    mesh_load(&meshes[M_KERN], ASSET_KERN);
    mesh_load(&meshes[M_RANKE], ASSET_RANKE);
    mesh_load(&meshes[M_SAEULE], ASSET_SAEULE);
    mesh_load(&meshes[M_TANNE], ASSET_TANNE);
    mesh_load(&meshes[M_LAUBBAUM], ASSET_LAUBBAUM);
    load_sound(ASSET_SCHWERT, &sndSchwert);
    load_sound(ASSET_TREFFER, &sndTreffer);
    load_sound(ASSET_KLIRR, &sndKlirr);
    load_sound(ASSET_ROLLE, &sndRolle);
    load_sound(ASSET_FEUER, &sndFeuer);
    load_sound(ASSET_ZUENDEN, &sndZuenden);
    load_sound(ASSET_BRENNEN, &sndBrennen);
    load_sound(ASSET_AUTSCH, &sndAutsch);
    load_sound(ASSET_STURZ, &sndSturz);
    load_sound(ASSET_SCHERBEN, &sndKrug);
    load_sound(ASSET_RASCHELN, &sndGras);
    load_sound(ASSET_SCHIEBEN, &sndSchieben);
    load_sound(ASSET_KLICK, &sndKlick);
    load_sound(ASSET_RUMPELN, &sndTuer);
    load_sound(ASSET_KNARREN, &sndTruhe);
    load_sound(ASSET_FUND, &sndFund);
    load_sound(ASSET_AUFHEBEN, &sndAufheben);
    load_sound(ASSET_SCHLOSS, &sndSchluessel);
    load_sound(ASSET_PUFF, &sndPuff);
    load_sound(ASSET_SCHREI, &sndSchrei);
    load_sound(ASSET_RAETSEL, &sndRaetsel);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);
    load_sound(ASSET_TEXT, &sndText);

    r3d_set_draw_distance(5200);
    txtDbg = gfx_text_debug();
    /* Titel- und Niederlage-Menue liegen am gleichen Platz mit gleich vielen Eintraegen und
       teilen sich einen Text-Stream (das Zeichenbudget von 1024 reicht so fuer alles) */
    menu_init(&titleMenu, "START", titleItems, 3, 64, 136, 192);
    menu_init(&overMenu, "FENN IST ERSCHOEPFT", overItems, 3, 64, 136, 192);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 204, 48, 96);
    txtMsg = gfx_text_open(28, 172, 272, 40);
    skel_init(&hero.skel, &meshes[M_FENN], fennBones, NB);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) == CARD_OK && save.version == SAVE_VERSION) {
        hasSave = 1;
        cardRoom = save.room;
        cardWon = save.won;
    } else {
        new_game();
    }
    roomSlots[0].id = roomSlots[1].id = -1;
    go_title();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
        for (i = 0; i < steps; i++) {
            update();
            if (i + 1 < steps) pad_update();
        }
        camera_apply();
        draw_world();
        draw_overlays();
        draw_screens();
        gfx_frame_end();
    }
    return 0;
}
