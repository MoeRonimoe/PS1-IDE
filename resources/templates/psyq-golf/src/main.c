/*
 * SOMMERBAHN - Minigolf in 3D - Vorlage der PS1 IDE
 *
 * Der Minigolfplatz im Stadtpark hat Saison. Neun Bahnen warten: ein Knick, ein Huegel, ein Teich
 * mit schmaler Bruecke, die Windmuehle, der Trichter, die Schlange, die Schanze und die Kreisel.
 * Bis zu vier Spieler spielen reihum, jeder hoechstens sieben Schlaege pro Bahn; wer am Ende die
 * wenigsten Schlaege hat, gewinnt.
 *
 * Steuerung:  links/rechts = zielen (L1/R1 fein), X halten = Kraft holen, loslassen = Schlag,
 *             Kreis = Schlag abbrechen, Dreieck = Ueberblick ueber die Bahn, START = Pause
 *
 * Was hier gezeigt wird:
 *   - Bahnen als Text-Karten mit einer Hoehe je Kachelecke (src/holes.h, erzeugt von
 *     tools/gen-assets/golf-holes.js). Das Spiel baut daraus beim Laden ein Mesh in Stuecken zu
 *     8 x 8 Kacheln (jedes Stueck faellt als Ganzes weg, wenn es nicht im Bild ist); gleiche
 *     Kacheln einer Zeile werden zu einer Flaeche zusammengefasst, das Licht nach der Neigung
 *     in die Eckfarben gebacken
 *   - Ballphysik in Festkomma (1/256 Einheit): Hangabtrieb auf den beiden Dreiecken jeder
 *     Kachel (so, wie die GPU das Viereck teilt), Rollreibung, Sand bremst, Abprall an Banden
 *     (Quadrate und schraege Haelften) und federnden Pfosten, Abheben an Kanten, Fluege und
 *     Landen mit kleinem Huepfer, Teilschritte bei hoher Geschwindigkeit. Das Loch faengt langsame
 *     Baelle, schnelle springen ueber den Rand
 *   - bewegliche Hindernisse: Kreisel (ein drehender Balken schiebt den Ball mit seiner
 *     Geschwindigkeit) und Windmuehle (die Fluegel streifen durch den Tunnel)
 *   - der Ball ist ein Ikosaeder aus 80 Dreiecken; sein Licht wird jedes Bild aus den gedrehten
 *     Flaechennormalen neu gerechnet, damit er sichtbar rollt und trotzdem oben hell bleibt
 *   - Kameras: hinter dem Ball beim Zielen, folgt beim Rollen, Ueberblick, Flug ueber die Bahn
 *     zu Beginn, Kreis um das Loch nach dem Einlochen
 *   - Kraftbalken, Ziellinie auf dem Boden, Zaehlkarte fuer bis zu vier Spieler, Rekorde auf
 *     der Memory Card, Musik als XA und Geraeusche als VAG
 *
 * Einheiten: eine Kachel ist 32 breit, der Ball hat den Radius 10. Die Physik rechnet
 * mit der Hoehe nach OBEN (h); gezeichnet wird mit y = -h, weil y auf der PlayStation nach unten
 * zeigt. Winkel: 4096 = 360 Grad, 0 = Norden (+z), 1024 = Osten (+x). Jede Bahn liegt mit ihrer
 * Suedwestecke im Ursprung. Die Logik laeuft mit 60 Schritten pro Sekunde (gfx_frame_vblanks).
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

#define iabs(a) ((a) < 0 ? -(a) : (a))

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static long clampl(long v, long lo, long hi) { return v < lo ? lo : v > hi ? hi : v; }

/* weicher Verlauf 0..4096 -> 0..4096 */
static int ease(int w)
{
    int w2 = (w * w) >> 12;
    return (w2 * (3 * 4096 - 2 * w)) >> 12;
}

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

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}

/* ================================================================== die Bahnen */

#define HOLES   9
#define T       32                  /* eine Kachel                                      */
#define MAXW    24                  /* groesste Bahn in Kacheln (Breite ...)            */
#define MAXH    40                  /* ... und Tiefe)                                   */
#define RAIL    22                  /* so hoch steht die Bande ueber dem Teppich        */
#define WATER   10                  /* Wasser liegt so tief unter dem Ufer              */
#define BALL_R  10
#define CUP_R   17
#define MAX_STROKES 7               /* mehr Schlaege zaehlen nicht                      */

enum { OB_SPIN, OB_MILL, OB_DUCK };
typedef struct {
    u_char kind;                    /* OB_...                                           */
    short  x, z;                    /* Mitte in Einheiten (Kreisel, Ente) bzw. Nabe     */
    short  len;                     /* halbe Laenge des Balkens, Fluegel, Kreis der Ente */
    short  speed;                   /* Drehung je Schritt (4096 = eine Umdrehung)       */
    short  angle;                   /* Anfangswinkel                                    */
} HoleObj;

typedef struct {
    const char         *name;
    u_char              w, h, par, nobjs;
    const char *const  *map;        /* h Zeilen mit w Zeichen                           */
    const signed char  *height;     /* (w + 1) * (h + 1) Ecken, 1 = 2 Einheiten         */
    const HoleObj      *objs;
} HoleDef;

#include "holes.h"

static const HoleDef *hd;
static int  holeNo;                         /* 0 .. HOLES - 1                           */
static int  HW, HH;                         /* Groesse der aktuellen Bahn in Kacheln     */
static char tiles[MAXH][MAXW];
static short hc[MAXH + 1][MAXW + 1];        /* Hoehe der Ecken in Einheiten              */
static u_char shade[MAXH + 1][MAXW + 1];    /* Licht an den Ecken (256 = voll)           */
static long teeX, teeZ, cupX, cupZ;         /* Mitte von Abschlag und Loch (Einheiten)   */
static int  cupH;                           /* Hoehe des Lochs                           */
static int  frame;

static int is_diag(int ch) { return ch >= 'A' && ch <= 'D'; }
/* darauf kann der Ball liegen (Wasser auch, dort geht er unter) */
static int is_play(int ch)
{
    return ch == '.' || ch == ',' || ch == 's' || ch == 'w' || ch == '@' || ch == 'O' || ch == 'b' || ch == '~';
}
static int tile_at(int c, int r)
{
    if (c < 0 || r < 0 || c >= HW || r >= HH) return ' ';
    return tiles[r][c];
}
static int col_of(long x) { return x < 0 ? -1 : (int)(x / T); }
static int row_of(long z) { return z < 0 ? HH : HH - 1 - (int)(z / T); }
static long tile_x0(int c) { return (long)c * T; }
static long tile_z0(int r) { return (long)(HH - 1 - r) * T; }      /* Suedkante */

static int water_level(int c, int r)
{
    int m = hc[r][c];
    if (hc[r][c + 1] < m) m = hc[r][c + 1];
    if (hc[r + 1][c] < m) m = hc[r + 1][c];
    if (hc[r + 1][c + 1] < m) m = hc[r + 1][c + 1];
    return m - WATER;
}

/* Hoehe des Bodens bei (x, z) - alles in 1/256 Einheiten - und seine Neigung dh/dx, dh/dz
   (256 = 45 Grad). Jede Kachel besteht aus zwei Dreiecken mit der Diagonale von Nordost nach
   Suedwest, genau wie die GPU das Viereck des Meshes zeichnet */
static long ground(long x8, long z8, int *gx, int *gz)
{
    int c = col_of(x8 >> 8), r = row_of(z8 >> 8);
    long a, b, nw, ne, sw, se;
    if (gx) *gx = 0;
    if (gz) *gz = 0;
    if (c < 0 || r < 0 || c >= HW || r >= HH) return 0;
    if (tiles[r][c] == '~') return (long)water_level(c, r) << 8;
    nw = hc[r][c]; ne = hc[r][c + 1]; sw = hc[r + 1][c]; se = hc[r + 1][c + 1];
    a = x8 - tile_x0(c) * 256;                      /* 0 .. T * 256 von West nach Ost  */
    b = (tile_z0(r) + T) * 256 - z8;                /* 0 .. T * 256 von Nord nach Sued */
    if (a + b < T * 256) {
        if (gx) *gx = (int)((ne - nw) * 256 / T);
        if (gz) *gz = (int)(-(sw - nw) * 256 / T);
        return (nw << 8) + ((ne - nw) * a + (sw - nw) * b) / T;
    }
    if (gx) *gx = (int)((se - sw) * 256 / T);
    if (gz) *gz = (int)(-(se - ne) * 256 / T);
    return (se << 8) + ((sw - se) * (T * 256 - a) + (ne - se) * (T * 256 - b)) / T;
}

/* ================================================================== Spieler und Rekorde */

#define MAX_PLAYERS 4
typedef struct {
    u_char strokes[HOLES];                  /* 0 = noch nicht gespielt                  */
    u_char r, g, b;                         /* Farbe des Streifens auf dem Ball          */
} Player;
static Player players[MAX_PLAYERS];
static int numPlayers = 1, cur;             /* Anzahl, wer gerade spielt                 */
static int strokes;                         /* Schlaege auf dieser Bahn                  */
static int practice;                        /* 1: nur eine Bahn ueben                    */
static int practiceHole = 1;

static const char *const playerNames[MAX_PLAYERS] = { "ROT", "GELB", "BLAU", "GRUEN" };
static const u_char playerColor[MAX_PLAYERS][3] = { { 220, 50, 40 }, { 240, 200, 40 }, { 50, 110, 230 }, { 50, 180, 70 } };

#define SAVE_VERSION 1
typedef struct {
    u_char version, aces, pad0, pad1;
    u_char best[HOLES];                     /* wenigste Schlaege je Bahn (0 = noch keine) */
    u_char pad2[3];
    u_short bestRound;                      /* beste Runde ueber alle neun Bahnen         */
    u_short rounds;                         /* gespielte Runden                           */
} SaveData;
static SaveData save;
static int cardMsg, cardMsgT;
static const CardSave saveFile = { "BESLES-99999SOMMERBN", "SOMMERBAHN MINIGOLF", (u_long *)ASSET_ICON };

static int player_total(const Player *p)
{
    int i, n = 0;
    for (i = 0; i < HOLES; i++) n += p->strokes[i];
    return n;
}

/* ================================================================== Assets und Klang */

enum { M_WIMPEL, M_MUEHLE, M_FLUEGEL, M_KREISEL, M_PFOSTEN, M_ENTE, M_SCHLAEGER, M_BAUM, M_TANNE,
       M_BUSCH, M_BLUMEN, M_BANK, M_LATERNE, M_COUNT };
static Mesh meshes[M_COUNT];
static GfxTexture logoTex, wordTex;
static SoundSample sndPutt, sndSchlag, sndBande, sndPfosten, sndLoch, sndRand, sndPlatsch, sndJubel,
                   sndLand, sndSand, sndMove, sndSelect, sndBack, sndDeny;
static const XaTrack trackTitle = XATRACK_TITEL;
static const XaTrack trackPark = XATRACK_PARK;
static const XaTrack trackEnd = XATRACK_SIEGER;
static int musicOn = -1;

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }
static void sfx_vol(const SoundSample *s, int v) { sound_fx(s, clampi(v, 0x0600, 0x3fff)); }

static void music(int which)    /* 0 Titel, 1 Park, 2 Siegerehrung, -1 aus */
{
    if (musicOn == which) return;
    music_stop();
    if (which == 0) music_play(&trackTitle, 1);
    if (which == 1) music_play(&trackPark, 1);
    if (which == 2) music_play(&trackEnd, 1);
    musicOn = which;
}

/* ================================================================== der Ball */

#define GRAV    77              /* 0.30 Einheiten je Schritt^2 (in 1/256)              */
#define DRAG    4053            /* Geschwindigkeit * DRAG / 4096 je Schritt (Luft, Filz) */
#define F_ROLL  6               /* Rollreibung auf Teppich (1/256 Einheiten je Schritt^2) */
#define F_SAND  46              /* ... und im Sand                                      */
#define V_MAX   3584            /* staerkster Schlag: 14 Einheiten je Schritt            */
#define V_MIN   200
#define V_CUP   1536            /* bis 6 Einheiten je Schritt faellt der Ball ins Loch    */
#define E_WALL  184             /* Abprall an der Bande (256 = ganz)                     */
#define E_POST  330             /* Pfosten federn und geben etwas dazu                   */
#define E_OBJ   150             /* Kreisel und Fluegel                                    */
#define R8      (BALL_R * 256)

typedef struct {
    long   x, z, h;             /* Mitte unten, 1/256 Einheiten (h = Hoehe des Auflagepunkts) */
    long   vx, vz, vh;          /* je Schritt in 1/256                                  */
    int    air;                 /* fliegt                                               */
    int    moving;              /* rollt (sonst liegt er)                               */
    MATRIX rot;                 /* wie er gerade gedreht ist (Rollen)                   */
    long   lastX, lastZ;        /* hier lag er vor dem Schlag (Strafschlag, Wasser)     */
} Ball;
static Ball ball;

/* was im letzten Schritt passiert ist */
enum { BE_WALL = 1, BE_POST = 2, BE_OBJ = 4, BE_LAND = 8, BE_LIP = 16, BE_CUP = 32, BE_WATER = 64, BE_OUT = 128 };
static int ballEvents, ballHit, lipT;

static long ball_speed(void) { return isqrt((unsigned long)(ball.vx * ball.vx + ball.vz * ball.vz)); }

/* Beruehrung mit dem Punkt (qx, qz) eines Hindernisses (1/256): Abstand rad, Abprall e,
   Geschwindigkeit des Hindernisses (bvx, bvz). Schiebt den Ball hinaus und spiegelt seine
   Geschwindigkeit relativ zum Hindernis */
static int touch(long qx, long qz, long rad, int e, long bvx, long bvz, int event)
{
    long dx = ball.x - qx, dz = ball.z - qz, d, nx, nz, rvx, rvz, vn, j;
    if (dx >= rad || dx <= -rad || dz >= rad || dz <= -rad) return 0;
    d = isqrt((unsigned long)(dx * dx + dz * dz));
    if (d >= rad) return 0;
    if (d < 4) { dx = -ball.vx; dz = -ball.vz; d = isqrt((unsigned long)(dx * dx + dz * dz)); if (d < 1) { dx = 0; dz = 256; d = 256; } }
    nx = dx * 4096 / d;
    nz = dz * 4096 / d;
    ball.x = qx + (nx * rad >> 12);
    ball.z = qz + (nz * rad >> 12);
    rvx = ball.vx - bvx;
    rvz = ball.vz - bvz;
    vn = (rvx * nx + rvz * nz) >> 12;
    if (vn < 0) {
        j = vn * (256 + e) >> 8;
        rvx -= j * nx >> 12;
        rvz -= j * nz >> 12;
        rvx = rvx * 250 >> 8;                       /* ein wenig Reibung an der Kante */
        rvz = rvz * 250 >> 8;
        ball.vx = rvx + bvx;
        ball.vz = rvz + bvz;
        if (-vn > ballHit) ballHit = (int)-vn;
        ballEvents |= event;
    }
    return 1;
}

/* naechster Punkt der Strecke a-b zu p (alles 1/256) */
static void seg_closest(long px, long pz, long ax, long az, long bx, long bz, long *qx, long *qz)
{
    long dx = bx - ax, dz = bz - az, l2 = (dx >> 4) * (dx >> 4) + (dz >> 4) * (dz >> 4), t;
    if (l2 <= 0) { *qx = ax; *qz = az; return; }
    t = (((px - ax) >> 4) * (dx >> 4) + ((pz - az) >> 4) * (dz >> 4)) / (l2 >> 12 > 0 ? l2 >> 12 : 1);
    t = clampl(t, 0, 4096);
    *qx = ax + (dx >> 6) * t / 64;
    *qz = az + (dz >> 6) * t / 64;
}

/* Kante, wenn die Mitte des Balls schon im Kasten steckt: zur naechsten Seite hinaus */
static void touch_box(long x0, long z0, long x1, long z1)
{
    long qx = clampl(ball.x, x0, x1), qz = clampl(ball.z, z0, z1);
    if (qx == ball.x && qz == ball.z) {
        long l = ball.x - x0, r = x1 - ball.x, s = ball.z - z0, n = z1 - ball.z, m = l;
        if (r < m) m = r;
        if (s < m) m = s;
        if (n < m) m = n;
        if (m == l) { qx = x0; ball.x = x0 - 8; }
        else if (m == r) { qx = x1; ball.x = x1 + 8; }
        else if (m == s) { qz = z0; ball.z = z0 - 8; }
        else { qz = z1; ball.z = z1 + 8; }
    }
    touch(qx, qz, R8, E_WALL, 0, 0, BE_WALL);
}

/* schraege Bande: feste Haelfte als Dreieck p0 p1 p2, p0-p1 ist die Diagonale; (ox, oz) zeigt
   von der Diagonale zur offenen Seite */
static void touch_tri(long ax, long az, long bx, long bz, long cx, long cz, int ox, int oz)
{
    long qx, qz, bqx = 0, bqz = 0, best = 0x7fffffff, d;
    long side = ((ball.x - ax) >> 4) * ox + ((ball.z - az) >> 4) * oz;     /* > 0: offene Seite */
    int k;
    for (k = 0; k < 3; k++) {
        if (k == 0) seg_closest(ball.x, ball.z, ax, az, bx, bz, &qx, &qz);
        else if (k == 1) seg_closest(ball.x, ball.z, bx, bz, cx, cz, &qx, &qz);
        else seg_closest(ball.x, ball.z, cx, cz, ax, az, &qx, &qz);
        d = ((ball.x - qx) >> 4) * ((ball.x - qx) >> 4) + ((ball.z - qz) >> 4) * ((ball.z - qz) >> 4);
        if (d < best) { best = d; bqx = qx; bqz = qz; }
    }
    if (side < 0) {
        /* Mitte steckt im Dreieck: auf die Diagonale zurueck, dann normal abprallen */
        seg_closest(ball.x, ball.z, ax, az, bx, bz, &bqx, &bqz);
        ball.x = bqx + ox * 16;
        ball.z = bqz + oz * 16;
    }
    touch(bqx, bqz, R8, E_WALL, 0, 0, BE_WALL);
}

static void collide_tile(int c, int r)
{
    int ch = tile_at(c, r);
    long x0 = tile_x0(c) << 8, z0 = tile_z0(r) << 8, x1 = x0 + T * 256, z1 = z0 + T * 256;
    if (ch == 'b') { touch(x0 + T * 128, z0 + T * 128, R8 + 9 * 256, E_POST, 0, 0, BE_POST); return; }
    if (is_play(ch)) return;
    switch (ch) {
    case 'A': touch_tri(x1, z1, x0, z0, x0, z1, 1, -1); break;     /* NO-SW, fest NW */
    case 'B': touch_tri(x0, z1, x1, z0, x1, z1, -1, -1); break;    /* NW-SO, fest NO */
    case 'C': touch_tri(x0, z1, x1, z0, x0, z0, 1, 1); break;      /* NW-SO, fest SW */
    case 'D': touch_tri(x1, z1, x0, z0, x1, z0, -1, 1); break;     /* NO-SW, fest SO */
    default: touch_box(x0, z0, x1, z1); break;                    /* Bande, Muehle, Rasen */
    }
}

/* ---------------------------------------------------------------- bewegliche Hindernisse */

#define MAX_OBJS 4
#define MILL_HUB 140                /* Hoehe der Fluegelnabe                              */
static int objAngle[MAX_OBJS];      /* aktueller Winkel jedes Hindernisses                */

/* Winkelgeschwindigkeit (4096 je Umdrehung und Schritt) -> 1/65536 rad je Schritt */
#define OMEGA16(s) ((long)(s) * 101)

static void collide_objs(void)
{
    int i, k;
    for (i = 0; i < hd->nobjs; i++) {
        const HoleObj *o = &hd->objs[i];
        long cx = (long)o->x << 8, cz = (long)o->z << 8;
        int a = objAngle[i];
        if (o->kind == OB_SPIN) {
            /* Balken von -len bis +len durch die Mitte, Dicke 6, dazu die Nabe */
            long ux = isin(a), uz = icos(a), qx, qz, s, w = OMEGA16(o->speed), bvx, bvz;
            long ex = ux * o->len >> 4, ez = uz * o->len >> 4;                 /* 1/256 */
            seg_closest(ball.x, ball.z, cx - ex, cz - ez, cx + ex, cz + ez, &qx, &qz);
            s = (((qx - cx) >> 4) * ux + ((qz - cz) >> 4) * uz) >> 8;          /* 1/256 entlang */
            bvx = (s * w >> 16) * icos(a) >> 12;
            bvz = -(s * w >> 16) * isin(a) >> 12;
            touch(qx, qz, R8 + 6 * 256, E_OBJ, bvx, bvz, BE_OBJ);
            touch(cx, cz, R8 + 9 * 256, E_OBJ, 0, 0, BE_OBJ);
        } else if (o->kind == OB_MILL) {
            /* vier Fluegel; einer, der fast senkrecht nach unten zeigt, streift den Boden */
            for (k = 0; k < 4; k++) {
                int d = r3d_angle_diff((a + k * 1024) & 4095, 2048);
                long tip = MILL_HUB * 4096L - (long)o->len * icos(d), bx, bvx;
                if (tip > 20 * 4096L) continue;
                bx = cx - ((long)o->len * isin(d) >> 4);
                bvx = -(((long)o->len * icos(d) >> 4) * OMEGA16(o->speed) >> 16);
                {
                    long qx, qz;
                    seg_closest(ball.x, ball.z, bx - 14 * 256, cz, bx + 14 * 256, cz, &qx, &qz);
                    touch(qx, qz, R8 + 4 * 256, E_OBJ, bvx, 0, BE_OBJ);
                }
            }
        }
    }
}

/* ---------------------------------------------------------------- ein Schritt (1/60 s) */

static void ball_substep(int n)
{
    int c, r, dc, dr, ch;
    long nh, dx, dz, d2;
    ball.x += ball.vx / n;
    ball.z += ball.vz / n;
    c = col_of(ball.x >> 8);
    r = row_of(ball.z >> 8);
    for (dr = -1; dr <= 1; dr++)
        for (dc = -1; dc <= 1; dc++) collide_tile(c + dc, r + dr);
    if (hd->nobjs) collide_objs();
    nh = ground(ball.x, ball.z, 0, 0);
    if (!ball.air) {
        /* noch am Boden? Faellt der Boden schneller weg, als der Ball fallen wuerde, hebt er ab */
        long pred = ball.h + ball.vh / n - GRAV / (2 * n * n);
        if (nh < pred - 256) {
            ball.air = 1;
            ball.h = pred;
            ball.vh -= GRAV / n;
        } else {
            ball.vh = (nh - ball.h) * n;
            ball.h = nh;
        }
    } else {
        ball.vh -= GRAV / n;
        ball.h += ball.vh / n;
        if (ball.h <= nh) {
            ball.h = nh;
            if (ball.vh < -640) {                       /* hart gelandet: kleiner Huepfer */
                ballEvents |= BE_LAND;
                if (-ball.vh > ballHit) ballHit = (int)-ball.vh;
                ball.vh = -ball.vh * 3 / 10;
                ball.vx = ball.vx * 7 / 8;
                ball.vz = ball.vz * 7 / 8;
            } else {
                ball.air = 0;
                ball.vh = 0;
            }
        }
    }
    /* Wasser, Rasen (dorthin kommt er eigentlich nie) */
    c = col_of(ball.x >> 8);
    r = row_of(ball.z >> 8);
    ch = tile_at(c, r);
    if (ch == '~' && ball.h <= ((long)water_level(c, r) << 8) + 512) { ballEvents |= BE_WATER; return; }
    if (!is_play(ch) && !is_diag(ch)) { ballEvents |= BE_OUT; return; }
    /* das Loch: langsam faellt er hinein, schnell springt er ueber den Rand */
    dx = ball.x - (cupX << 8);
    dz = ball.z - (cupZ << 8);
    if (iabs(dx) < CUP_R * 256 && iabs(dz) < CUP_R * 256 && !ball.air) {
        d2 = (dx >> 4) * (dx >> 4) + (dz >> 4) * (dz >> 4);
        if (d2 < (14L * 16) * (14L * 16) && ball_speed() < V_CUP) { ballEvents |= BE_CUP; return; }
        if (d2 < (CUP_R * 16L) * (CUP_R * 16L) && lipT == 0 && ball_speed() >= V_CUP) {
            /* am Rand vorbei: zur Seite gelenkt und gebremst */
            long sgn = (dx >> 4) * (ball.vz >> 4) - (dz >> 4) * (ball.vx >> 4) > 0 ? 1 : -1;
            long vx = ball.vx, vz = ball.vz;
            ball.vx = (vx * 3900 + sgn * vz * 900) >> 12;
            ball.vz = (vz * 3900 - sgn * vx * 900) >> 12;
            ball.vx = ball.vx * 7 / 8;
            ball.vz = ball.vz * 7 / 8;
            ballEvents |= BE_LIP;
            lipT = 12;
        }
    }
}

/* Ball um einen Schritt weiter. Liefert die Ereignisse (BE_...) */
static int ball_step(void)
{
    int gx, gz, n, ch, i;
    long s, f, ax, az, dx, dz, d;
    ballEvents = 0;
    ballHit = 0;
    if (lipT > 0) lipT--;
    if (!ball.moving) return 0;
    ch = tile_at(col_of(ball.x >> 8), row_of(ball.z >> 8));
    if (!ball.air) {
        ground(ball.x, ball.z, &gx, &gz);
        ax = -(long)GRAV * gx >> 8;                    /* Hangabtrieb */
        az = -(long)GRAV * gz >> 8;
        ball.vx += ax;
        ball.vz += az;
        ball.vx = ball.vx * DRAG >> 12;
        ball.vz = ball.vz * DRAG >> 12;
        f = ch == 's' ? F_SAND : F_ROLL;
        if (ch == 's') { ball.vx = ball.vx * 3950 >> 12; ball.vz = ball.vz * 3950 >> 12; }
        /* kurz vor dem Loch zieht der Rand ein wenig */
        dx = (cupX << 8) - ball.x;
        dz = (cupZ << 8) - ball.z;
        if (iabs(dx) < 22 * 256 && iabs(dz) < 22 * 256) {
            d = isqrt((unsigned long)((dx >> 4) * (dx >> 4) + (dz >> 4) * (dz >> 4))) << 4;
            if (d > 0 && d < 22 * 256) {
                ball.vx += dx * 8 / d * (22 * 256 - d) / (22 * 256);
                ball.vz += dz * 8 / d * (22 * 256 - d) / (22 * 256);
            }
        }
        s = ball_speed();
        if (s <= f) {
            /* steht still - wenn der Hang ihn nicht weiterzieht. Liegt seine Mitte ueber dem Loch,
               faellt er hinein */
            if (iabs(dx) < CUP_R * 256 && iabs(dz) < CUP_R * 256 &&
                (dx >> 4) * (dx >> 4) + (dz >> 4) * (dz >> 4) < (CUP_R * 16L) * (CUP_R * 16L)) {
                ballEvents |= BE_CUP;
                return ballEvents;
            }
            if (isqrt((unsigned long)(ax * ax + az * az)) <= f + 2) {
                ball.vx = ball.vz = 0;
                ball.moving = 0;
                return 0;
            }
        } else {
            ball.vx -= ball.vx * f / s;
            ball.vz -= ball.vz * f / s;
        }
    }
    s = ball_speed();
    if (s > V_MAX + V_MAX / 2) { ball.vx = ball.vx * (V_MAX + V_MAX / 2) / s; ball.vz = ball.vz * (V_MAX + V_MAX / 2) / s; s = V_MAX + V_MAX / 2; }
    n = 1 + (int)(s / 1536);
    if (ball.air && n < 2) n = 2;
    for (i = 0; i < n; i++) {
        ball_substep(n);
        if (ballEvents & (BE_CUP | BE_WATER | BE_OUT)) break;
    }
    return ballEvents;
}

/* ---------------------------------------------------------------- Rollen (nur Darstellung) */

static void mat_mul(const MATRIX *a, const MATRIX *b, MATRIX *o)
{
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o->m[i][j] = (short)(((long)a->m[i][0] * b->m[0][j] + (long)a->m[i][1] * b->m[1][j] + (long)a->m[i][2] * b->m[2][j]) >> 12);
}

/* Spalten wieder senkrecht zueinander und auf Laenge 4096 bringen (Rundungsfehler) */
static void mat_fix(MATRIX *m)
{
    long a[3], b[3], c[3], l, d;
    int i;
    for (i = 0; i < 3; i++) { a[i] = m->m[i][0]; b[i] = m->m[i][1]; }
    l = isqrt((unsigned long)(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]));
    if (l < 1) return;
    for (i = 0; i < 3; i++) a[i] = a[i] * 4096 / l;
    d = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) >> 12;
    for (i = 0; i < 3; i++) b[i] -= a[i] * d >> 12;
    l = isqrt((unsigned long)(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));
    if (l < 1) return;
    for (i = 0; i < 3; i++) b[i] = b[i] * 4096 / l;
    c[0] = (a[1] * b[2] - a[2] * b[1]) >> 12;
    c[1] = (a[2] * b[0] - a[0] * b[2]) >> 12;
    c[2] = (a[0] * b[1] - a[1] * b[0]) >> 12;
    for (i = 0; i < 3; i++) { m->m[i][0] = (short)a[i]; m->m[i][1] = (short)b[i]; m->m[i][2] = (short)c[i]; }
}

static void ball_roll(long dx8, long dz8)
{
    long d = isqrt((unsigned long)((dx8 >> 2) * (dx8 >> 2) + (dz8 >> 2) * (dz8 >> 2))) << 2, ux, uz, c, s, t;
    MATRIX r, o;
    int ang;
    if (d < 16) return;
    ang = (int)(d * 652 / R8);                      /* Weg / Radius, 4096 = 360 Grad */
    ux = dz8 * 4096 / d;                            /* Drehachse: waagerecht, quer zur Bahn */
    uz = -dx8 * 4096 / d;
    c = icos(ang); s = isin(ang); t = 4096 - c;
    r.m[0][0] = (short)(c + (t * (ux * ux >> 12) >> 12));
    r.m[0][1] = (short)(-(s * uz >> 12));
    r.m[0][2] = (short)(t * (ux * uz >> 12) >> 12);
    r.m[1][0] = (short)(s * uz >> 12);
    r.m[1][1] = (short)c;
    r.m[1][2] = (short)(-(s * ux >> 12));
    r.m[2][0] = (short)(t * (ux * uz >> 12) >> 12);
    r.m[2][1] = (short)(s * ux >> 12);
    r.m[2][2] = (short)(c + (t * (uz * uz >> 12) >> 12));
    mat_mul(&r, &ball.rot, &o);
    mat_fix(&o);
    ball.rot = o;
}

static void ball_place(long x, long z)
{
    int i, j;
    ball.x = x << 8;
    ball.z = z << 8;
    ball.h = ground(ball.x, ball.z, 0, 0);
    ball.vx = ball.vz = ball.vh = 0;
    ball.air = 0;
    ball.moving = 0;
    ball.lastX = x;
    ball.lastZ = z;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) ball.rot.m[i][j] = (short)(i == j ? 4096 : 0);
}

/* ================================================================== die Bahn als Mesh */

#define CH      8                               /* Kacheln je Stueck                     */
#define MAXCHUNK ((MAXW / CH + 1) * (MAXH / CH + 1))
#define VPOOL   2400                            /* die groessten Bahnen brauchen etwa 650 */
#define FPOOL   1600                            /* ... und etwa 420 Flaechen             */
typedef struct { Mesh mesh; VECTOR pos; } Chunk;
static SVECTOR vpool[VPOOL];
static PsmFace fpool[FPOOL];
static int     nvp, nfp;
static Chunk   chunks[MAXCHUNK];
static int     nchunks;
static short   vidx[3][CH + 1][CH + 1];         /* Ecken des Stuecks je Ebene              */
static int     chC0, chR0, chV0;                /* Stueck, das gerade entsteht             */
static long    chOX, chOZ;
static PsmFace dummyFace;
enum { LV_SURF, LV_RAIL, LV_LAWN };

static int new_vert(long x, long h, long z)
{
    SVECTOR *v;
    if (nvp >= VPOOL) return 0;
    v = &vpool[nvp];
    v->vx = (short)(x - chOX);
    v->vy = (short)-h;
    v->vz = (short)(z - chOZ);
    v->pad = 0;
    return nvp++ - chV0;
}

/* Ecke (c, r) auf einer Ebene: Teppich, Oberkante der Bande, Rasen */
static int cv(int lv, int c, int r)
{
    short *p = &vidx[lv][r - chR0][c - chC0];
    if (*p < 0) {
        long h = lv == LV_LAWN ? 0 : hc[r][c] + (lv == LV_RAIL ? RAIL : 0);
        *p = (short)new_vert((long)c * T, h, (long)(HH - r) * T);
    }
    return *p;
}

static PsmFace *new_face(void)
{
    if (nfp >= FPOOL) return &dummyFace;
    return &fpool[nfp++];
}

static u_char cl(int v) { return (u_char)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* Viereck mit Licht der Ecken (c, r) */
static void quad_lit(int a, int b, int c, int d, const u_char *col, int ca, int ra, int cb, int rb, int cc, int rc, int cd, int rd)
{
    PsmFace *f = new_face();
    int k[4], i;
    k[0] = shade[ra][ca]; k[1] = shade[rb][cb]; k[2] = shade[rc][cc]; k[3] = shade[rd][cd];
    mesh_quad(f, a, b, c, d, 0, 0, 0);
    for (i = 0; i < 4; i++) mesh_face_color(f, i, cl(col[0] * k[i] >> 8), cl(col[1] * k[i] >> 8), cl(col[2] * k[i] >> 8));
}

static void quad_flat(int a, int b, int c, int d, int r, int g, int bl)
{
    mesh_quad(new_face(), a, b, c, d, cl(r), cl(g), cl(bl));
}

static void tri_flat(int a, int b, int c, int r, int g, int bl)
{
    mesh_tri(new_face(), a, b, c, cl(r), cl(g), cl(bl));
}

/* Farbe des Bodens einer Kachel (Maehstreifen alle zwei Zeilen) */
static void floor_color(int ch, int c, int r, u_char *o)
{
    int s = ((r >> 1) & 1) ? 8 : 0;
    (void)c;
    switch (ch) {
    case ',': o[0] = 178; o[1] = (u_char)(74 + s); o[2] = 56; break;
    case 's': o[0] = 222; o[1] = 198; o[2] = (u_char)(136 + s); break;
    case 'w': o[0] = (u_char)((r & 1) ? 158 : 140); o[1] = (u_char)((r & 1) ? 108 : 94); o[2] = 60; break;
    case '@': o[0] = 96; o[1] = 186; o[2] = 104; break;
    default:  o[0] = (u_char)(44 + s); o[1] = (u_char)(150 + s * 2); o[2] = (u_char)(66 + s); break;
    }
}

/* senkrechte Flaeche zwischen den Ecken a (links) und b (rechts), so gesehen, wie man davor
   steht: oben auf Ebene top, unten auf Ebene bot */
static void side(int ca, int ra, int cb, int rb, int top, int bot, int r, int g, int b)
{
    quad_flat(cv(top, ca, ra), cv(top, cb, rb), cv(bot, ca, ra), cv(bot, cb, rb), r, g, b);
}

/* Seiten einer festen Kachel zu ihren Nachbarn: innen Holz bis zum Teppich, aussen bis zum Rasen.
   edges: Bits N 1, O 2, S 4, W 8, welche Kanten fest sind */
static int solid_edge(int ch, int dir)
{
    switch (ch) {
    case 'A': return dir == 0 || dir == 3;
    case 'B': return dir == 0 || dir == 1;
    case 'C': return dir == 2 || dir == 3;
    case 'D': return dir == 2 || dir == 1;
    }
    return ch == '#' || ch == 'M';
}

static void solid_sides(int c, int r, int ch)
{
    static const signed char dc[4] = { 0, 1, 0, -1 }, dr[4] = { -1, 0, 1, 0 };
    int d, n, open, out;
    for (d = 0; d < 4; d++) {
        if (!solid_edge(ch, d)) continue;
        n = tile_at(c + dc[d], r + dr[d]);
        if (solid_edge(n, (d + 2) & 3)) continue;           /* Nachbar ist auf dieser Kante fest */
        open = is_play(n) || is_diag(n);
        out = !open;
        /* Ecken links und rechts, von aussen gesehen */
        switch (d) {
        case 0: side(c + 1, r, c, r, LV_RAIL, out ? LV_LAWN : LV_SURF, out ? 120 : 150, out ? 92 : 104, out ? 60 : 64); break;
        case 1: side(c + 1, r + 1, c + 1, r, LV_RAIL, out ? LV_LAWN : LV_SURF, out ? 106 : 132, out ? 80 : 92, out ? 52 : 56); break;
        case 2: side(c, r + 1, c + 1, r + 1, LV_RAIL, out ? LV_LAWN : LV_SURF, out ? 150 : 176, out ? 114 : 124, out ? 74 : 78); break;
        default: side(c, r, c, r + 1, LV_RAIL, out ? LV_LAWN : LV_SURF, out ? 112 : 140, out ? 86 : 98, out ? 56 : 60); break;
        }
    }
}

static int same_row(int r, int c, int c2)     /* Kachel c2 laesst sich an c anhaengen? */
{
    return hc[r][c2] == hc[r][c] && hc[r][c2 + 1] == hc[r][c] && hc[r + 1][c2] == hc[r + 1][c] && hc[r + 1][c2 + 1] == hc[r + 1][c] &&
           shade[r][c2 + 1] == shade[r][c] && shade[r + 1][c2 + 1] == shade[r + 1][c] && shade[r][c2] == shade[r][c] && shade[r + 1][c2] == shade[r + 1][c];
}

/* das Loch: ein dunkles Achteck in der Mitte der Kachel, ringsum Teppich (auch am Hang) */
static int ground_vert(long x, long z) { return new_vert(x, ground(x << 8, z << 8, 0, 0) >> 8, z); }

static void cup_faces(int c, int r)
{
    static const signed char bx[8] = { 16, 32, 32, 32, 16, 0, 0, 0 }, bz[8] = { 32, 32, 16, 0, 0, 0, 16, 32 };
    static const short ang[8] = { 0, 512, 1024, 1536, 2048, 2560, 3072, 3584 };
    int bv[8], ov[8], i;
    u_char col[3];
    long x0 = tile_x0(c), z0 = tile_z0(r);
    floor_color('.', c, r, col);
    for (i = 0; i < 8; i++) {
        bv[i] = (i & 1) ? cv(LV_SURF, c + (bx[i] ? 1 : 0), r + (bz[i] ? 0 : 1)) : ground_vert(x0 + bx[i], z0 + bz[i]);
        ov[i] = ground_vert(x0 + 16 + (isin(ang[i]) * CUP_R >> 12), z0 + 16 + (icos(ang[i]) * CUP_R >> 12));
    }
    for (i = 0; i < 8; i++) {
        int k = shade[r][c];
        quad_flat(bv[i], bv[(i + 1) & 7], ov[i], ov[(i + 1) & 7], col[0] * k >> 8, col[1] * k >> 8, col[2] * k >> 8);
    }
    for (i = 1; i < 7; i++) tri_flat(ov[0], ov[i], ov[i + 1], 14, 22, 14);
}

/* Wasser: flach unter dem Ufer, Ufer als senkrechte Flaechen */
static void water_faces(int c, int r, int c2)
{
    long x0 = tile_x0(c), x1 = tile_x0(c2 + 1), z0 = tile_z0(r), z1 = z0 + T;
    int wl = water_level(c, r), k, n;
    int a = new_vert(x0, wl, z1), b = new_vert(x1, wl, z1), d = new_vert(x0, wl, z0), e = new_vert(x1, wl, z0);
    PsmFace *f = new_face();
    mesh_quad(f, a, b, d, e, 52, 112, 196);
    mesh_face_color(f, 1, 70, 136, 214);
    mesh_face_color(f, 2, 44, 100, 184);
    mesh_face_color(f, 3, 60, 124, 204);
    for (k = c; k <= c2; k++) {
        long kx0 = tile_x0(k), kx1 = kx0 + T;
        n = tile_at(k, r - 1);                          /* Ufer im Norden */
        if (n != '~') quad_flat(cv(LV_SURF, k, r), cv(LV_SURF, k + 1, r), new_vert(kx0, wl, z1), new_vert(kx1, wl, z1), 112, 92, 64);
        n = tile_at(k, r + 1);                          /* ... im Sueden  */
        if (n != '~') quad_flat(cv(LV_SURF, k + 1, r + 1), cv(LV_SURF, k, r + 1), new_vert(kx1, wl, z0), new_vert(kx0, wl, z0), 86, 70, 48);
    }
    if (tile_at(c - 1, r) != '~') quad_flat(cv(LV_SURF, c, r + 1), cv(LV_SURF, c, r), new_vert(x0, wl, z0), new_vert(x0, wl, z1), 100, 82, 56);
    if (tile_at(c2 + 1, r) != '~') quad_flat(cv(LV_SURF, c2 + 1, r), cv(LV_SURF, c2 + 1, r + 1), new_vert(x1, wl, z1), new_vert(x1, wl, z0), 100, 82, 56);
}

static void build_chunk(int c0, int r0)
{
    int c, r, ch, c2, i, j, k, cmax = c0 + CH < HW ? c0 + CH : HW, rmax = r0 + CH < HH ? r0 + CH : HH, f0 = nfp;
    u_char col[3];
    Chunk *k_;
    chC0 = c0; chR0 = r0; chV0 = nvp;
    chOX = (long)c0 * T;
    chOZ = (long)(HH - r0) * T;
    for (k = 0; k < 3; k++) for (j = 0; j <= CH; j++) for (i = 0; i <= CH; i++) vidx[k][j][i] = -1;
    for (r = r0; r < rmax; r++)
        for (c = c0; c < cmax; c = c2 + 1) {
            ch = tiles[r][c];
            c2 = c;
            if (ch == 'O') { cup_faces(c, r); continue; }
            if (ch == '~') {
                while (c2 + 1 < cmax && tiles[r][c2 + 1] == '~' && water_level(c2 + 1, r) == water_level(c, r)) c2++;
                water_faces(c, r, c2);
                continue;
            }
            if (is_play(ch)) {
                floor_color(ch, c, r, col);
                while (c2 + 1 < cmax && tiles[r][c2 + 1] == ch && ch != 'b' && same_row(r, c, c2 + 1)) c2++;
                quad_lit(cv(LV_SURF, c, r), cv(LV_SURF, c2 + 1, r), cv(LV_SURF, c, r + 1), cv(LV_SURF, c2 + 1, r + 1), col,
                         c, r, c2 + 1, r, c, r + 1, c2 + 1, r + 1);
                continue;
            }
            if (ch == '#') {
                /* Oberkante der Bande (zusammengefasst), dann die Seiten jeder Kachel */
                while (c2 + 1 < cmax && tiles[r][c2 + 1] == '#' && same_row(r, c, c2 + 1)) c2++;
                quad_flat(cv(LV_RAIL, c, r), cv(LV_RAIL, c2 + 1, r), cv(LV_RAIL, c, r + 1), cv(LV_RAIL, c2 + 1, r + 1), 236, 228, 204);
                for (i = c; i <= c2; i++) solid_sides(i, r, '#');
                continue;
            }
            if (is_diag(ch)) {
                int nw = cv(LV_SURF, c, r), ne = cv(LV_SURF, c + 1, r), sw = cv(LV_SURF, c, r + 1), se = cv(LV_SURF, c + 1, r + 1);
                int tnw = cv(LV_RAIL, c, r), tne = cv(LV_RAIL, c + 1, r), tsw = cv(LV_RAIL, c, r + 1), tse = cv(LV_RAIL, c + 1, r + 1);
                int s = shade[r][c];
                floor_color(',' == tile_at(c + 1, r) || ',' == tile_at(c - 1, r) ? ',' : '.', c, r, col);
                switch (ch) {
                case 'A':

                    tri_flat(ne, se, sw, col[0] * s >> 8, col[1] * s >> 8, col[2] * s >> 8);
                    tri_flat(tnw, tne, tsw, 236, 228, 204);
                    quad_flat(tsw, tne, sw, ne, 168, 118, 72);
                    break;
                case 'B':
                    tri_flat(nw, se, sw, col[0] * s >> 8, col[1] * s >> 8, col[2] * s >> 8);
                    tri_flat(tnw, tne, tse, 236, 228, 204);
                    quad_flat(tnw, tse, nw, se, 150, 104, 64);
                    break;
                case 'C':
                    tri_flat(nw, ne, se, col[0] * s >> 8, col[1] * s >> 8, col[2] * s >> 8);
                    tri_flat(tnw, tse, tsw, 236, 228, 204);
                    quad_flat(tse, tnw, se, nw, 150, 104, 64);
                    break;
                default:
                    tri_flat(nw, ne, sw, col[0] * s >> 8, col[1] * s >> 8, col[2] * s >> 8);
                    tri_flat(tne, tse, tsw, 236, 228, 204);
                    quad_flat(tne, tsw, ne, sw, 130, 92, 56);
                    break;
                }
                solid_sides(c, r, ch);
                continue;
            }
            /* 'M': dort steht das Haus der Windmuehle (eigenes Modell) */
        }
    if (nfp == f0) { nvp = chV0; return; }
    k_ = &chunks[nchunks++];
    mesh_init(&k_->mesh, &vpool[chV0], nvp - chV0, &fpool[f0], nfp - f0);
    mesh_set_sort(&k_->mesh, R3D_SORT_FAR, 0);
    k_->pos.vx = chOX;
    k_->pos.vy = 0;
    k_->pos.vz = chOZ;
}

/* Licht an den Ecken aus der Neigung: Sonne von links oben */
static void build_shade(void)
{
    int c, r;
    for (r = 0; r <= HH; r++)
        for (c = 0; c <= HW; c++) {
            int l = hc[r][c > 0 ? c - 1 : c], rr = hc[r][c < HW ? c + 1 : c];
            int n = hc[r > 0 ? r - 1 : r][c], s = hc[r < HH ? r + 1 : r][c];
            long gx = (long)(rr - l) * 4096 / (2 * T), gz = (long)(n - s) * 4096 / (2 * T);    /* dh/dx, dh/dz */
            long len = isqrt((unsigned long)(gx * gx + gz * gz + 4096L * 4096L));
            /* Licht aus (-0.45, 0.80, -0.40) (Westen, oben, Sueden) */
            long d = (gx * 1843 + 4096L * 3277 + gz * 1638) / len;      /* Normale (-gx, 1, -gz) / len */
            shade[r][c] = (u_char)clampi((int)(150 + (d * 106 >> 12)), 120, 255);
        }
}

static void build_course(void)
{
    int c, r;
    nvp = nfp = nchunks = 0;
    build_shade();
    for (r = 0; r < HH; r += CH)
        for (c = 0; c < HW; c += CH) build_chunk(c, r);
}

/* ================================================================== Bahn laden */

static void hole_load(int n)
{
    int c, r, i;
    holeNo = n;
    hd = &holeDefs[n];
    HW = hd->w;
    HH = hd->h;
    for (r = 0; r < HH; r++)
        for (c = 0; c < HW; c++) {
            int ch = hd->map[r][c];
            tiles[r][c] = (char)ch;
            if (ch == '@') { teeX = tile_x0(c) + T / 2; teeZ = tile_z0(r) + T / 2; }
            if (ch == 'O') { cupX = tile_x0(c) + T / 2; cupZ = tile_z0(r) + T / 2; }
        }
    for (r = 0; r <= HH; r++)
        for (c = 0; c <= HW; c++) hc[r][c] = (short)(hd->height[r * (HW + 1) + c] * 2);
    cupH = (int)(ground(cupX << 8, cupZ << 8, 0, 0) >> 8);

    for (i = 0; i < MAX_OBJS; i++) objAngle[i] = i < hd->nobjs ? hd->objs[i].angle : 0;
    build_course();
}

static void objs_update(void)
{
    int i;
    for (i = 0; i < hd->nobjs; i++) objAngle[i] = (objAngle[i] + hd->objs[i].speed) & 4095;
}

/* ================================================================== der Ball als Mesh */

/* Ikosaeder, jede Flaeche in vier geteilt: 42 Ecken, 80 Dreiecke. Die Ecken liegen viermal so
   weit aussen wie der Ball gross ist, die Matrix beim Zeichnen teilt durch vier - so werden die
   Koordinaten nicht zu grob */
#define BALL_NV 42
#define BALL_NF 80
#define BALL_K  4
static SVECTOR ballV[BALL_NV];
static PsmFace ballF[BALL_NF];
static short   ballN[BALL_NF][3];          /* Flaechennormale (x, Hoehe, z), 4096 = 1      */
static u_char  ballBand[BALL_NF];          /* 1 = farbiger Streifen um den Aequator        */
static Mesh    ballMesh;
static long    icoP[BALL_NV][3];
static u_char  edgeA[30], edgeB[30], edgeM[30];
static int     icoN, icoE, icoF;

static const u_char icoFaces[20][3] = {
    { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
    { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
    { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 }
};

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
    long n[3], e1[3], e2[3], x[3];
    int i, t;
    for (i = 0; i < 3; i++) n[i] = icoP[a][i] + icoP[b][i] + icoP[c][i];
    ico_norm(n);
    /* Windung pruefen (in PS1-Koordinaten, y nach unten): (b - a) x (c - a) muss nach innen zeigen */
    for (i = 0; i < 3; i++) { e1[i] = (icoP[b][i] - icoP[a][i]) >> 4; e2[i] = (icoP[c][i] - icoP[a][i]) >> 4; }
    e1[1] = -e1[1]; e2[1] = -e2[1];
    x[0] = e1[1] * e2[2] - e1[2] * e2[1];
    x[1] = e1[2] * e2[0] - e1[0] * e2[2];
    x[2] = e1[0] * e2[1] - e1[1] * e2[0];
    if ((x[0] >> 4) * (n[0] >> 4) - (x[1] >> 4) * (n[1] >> 4) + (x[2] >> 4) * (n[2] >> 4) > 0) { t = b; b = c; c = t; }
    mesh_tri(&ballF[icoF], a, b, c, 230, 230, 230);
    for (i = 0; i < 3; i++) ballN[icoF][i] = (short)n[i];
    ballBand[icoF] = (u_char)(iabs(n[1]) < 1300);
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

/* Licht jeder Flaeche aus ihrer gedrehten Normale; Sonne von links oben (wie die Bahn) */
static void ball_shade(int pr, int pg, int pb)
{
    int f;
    for (f = 0; f < BALL_NF; f++) {
        const short *n = ballN[f];
        const MATRIX *m = &ball.rot;
        long wx = ((long)m->m[0][0] * n[0] + (long)m->m[0][1] * n[1] + (long)m->m[0][2] * n[2]) >> 12;
        long wy = ((long)m->m[1][0] * n[0] + (long)m->m[1][1] * n[1] + (long)m->m[1][2] * n[2]) >> 12;
        long wz = ((long)m->m[2][0] * n[0] + (long)m->m[2][1] * n[1] + (long)m->m[2][2] * n[2]) >> 12;
        long d = (-wx * 1843 + wy * 3277 - wz * 1638) >> 12;
        int k = 120 + (d > 0 ? (int)(d * 140 >> 12) : (int)(d * 30 >> 12));
        int r = 232, g = 232, b = 226;
        if (d > 3600) k += 24;                                  /* Glanzpunkt */
        if (ballBand[f]) { r = pr; g = pg; b = pb; }
        ballF[f].col[0].r = cl(r * k >> 8);
        ballF[f].col[0].g = cl(g * k >> 8);
        ballF[f].col[0].b = cl(b * k >> 8);
    }
}

static int ballHidden;              /* im Loch versunken oder im Wasser */
static int ballSink;                /* so tief ist er schon eingesunken  */

static void ball_draw(void)
{
    MATRIX w;
    VECTOR p;
    int i, j;
    const Player *pl = &players[cur];
    if (ballHidden) return;
    ball_shade(pl->r, pl->g, pl->b);
    /* Rollmatrix (y nach oben) in PS1-Koordinaten (y nach unten) und durch BALL_K teilen */
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) {
            int v = ball.rot.m[i][j];
            if ((i == 1) != (j == 1)) v = -v;
            w.m[i][j] = (short)(v / BALL_K);
        }
    w.t[0] = ball.x >> 8;
    w.t[1] = -((ball.h >> 8) + BALL_R - ballSink);
    w.t[2] = ball.z >> 8;
    r3d_draw_mesh_matrix(&ballMesh, 0, &w);
    if (!ballSink) {
        p.vx = w.t[0];
        p.vy = -(ground(ball.x, ball.z, 0, 0) >> 8) - 1;
        p.vz = w.t[2];
        r3d_shadow(&p, ball.air ? 9 : 11, ball.air ? 60 : 90);
    }
}

/* ================================================================== Zeichnen der Welt */

enum { CAM_AIM, CAM_FOLLOW, CAM_OVER, CAM_FLY, CAM_ORBIT, CAM_TITLE };
static int camMode, camT;
static VECTOR camEye, camAt;            /* Kamera: Auge und Blickpunkt                  */
static long camYaw;                     /* Blickrichtung fuer Zielen und Verfolgen      */


static const SVECTOR zeroRot = { 0, 0, 0, 0 };

static void draw_mesh(int m, long x, long h, long z, int yaw)
{
    VECTOR p;
    SVECTOR r;
    p.vx = x; p.vy = -h; p.vz = z;
    r.vx = 0; r.vy = (short)yaw; r.vz = 0; r.pad = 0;
    r3d_draw_mesh(&meshes[m], &p, &r);
}

static long muehleX, muehleZ;               /* Mitte des Hauses der Windmuehle */
static int  hasMuehle;

static void find_muehle(void)
{
    int c, r, c0 = 99, c1 = -1, r0 = 99, r1 = -1;
    for (r = 0; r < HH; r++)
        for (c = 0; c < HW; c++)
            if (tiles[r][c] == 'M') {
                if (c < c0) c0 = c;
                if (c > c1) c1 = c;
                if (r < r0) r0 = r;
                if (r > r1) r1 = r;
            }
    hasMuehle = c1 >= 0;
    if (!hasMuehle) return;
    muehleX = (long)(c0 + c1 + 1) * T / 2;
    muehleZ = (tile_z0(r1) + tile_z0(r0) + T) / 2;
}

/* der Wimpel steckt im Loch; kommt der Ball nahe, wird er herausgezogen */
static int flagLift;

static void draw_objects(void)
{
    int i, c, r;
    long bx = ball.x >> 8, bz = ball.z >> 8;
    long d = iabs(bx - cupX) + iabs(bz - cupZ);
    int want = (ball.moving && d < 110) || ballSink ? 70 : 0;
    flagLift += (want - flagLift) / 6;
    {
        VECTOR p;
        p.vx = cupX; p.vy = -(cupH + flagLift); p.vz = cupZ;
        r3d_draw_mesh_frame(&meshes[M_WIMPEL], (frame >> 3) & 3, &p, &zeroRot);
    }
    for (i = 0; i < hd->nobjs; i++) {
        const HoleObj *o = &hd->objs[i];
        int a = objAngle[i];
        int h = hc[row_of(o->z)][col_of(o->x)];
        if (o->kind == OB_SPIN) draw_mesh(M_KREISEL, o->x, h, o->z, a);
        else if (o->kind == OB_MILL) {
            VECTOR p;
            SVECTOR rr;
            p.vx = o->x; p.vy = -(h + MILL_HUB); p.vz = o->z;
            rr.vx = 0; rr.vy = 0; rr.vz = (short)a; rr.pad = 0;
            r3d_draw_mesh(&meshes[M_FLUEGEL], &p, &rr);
        } else if (o->kind == OB_DUCK) {
            long x = o->x + (isin(a) * o->len >> 12), z = o->z + (icos(a) * o->len >> 12);
            int wl = water_level(col_of(x), row_of(z));
            draw_mesh(M_ENTE, x, wl + (isin(frame * 40) >> 11), z, a + 1024);
        }
    }
    if (hasMuehle) {
        /* steht das Haus zwischen Kamera und Ball, wird es durchscheinend */
        long z0 = muehleZ - 64, z1 = muehleZ + 64, zc = camEye.vz, zb = ball.z >> 8;
        int see = !ballHidden && iabs((ball.x >> 8) - muehleX) < 150 &&
                  (zc < zb ? zc : zb) < z1 && (zc > zb ? zc : zb) > z0 - 20 && -camEye.vy < 300;
        Mesh *m = &meshes[M_MUEHLE];
        for (i = 0; i < m->nfaces; i++) {
            if (see) m->faces[i].col[0].cd |= PSM_SEMI;
            else m->faces[i].col[0].cd &= ~PSM_SEMI;
        }
        draw_mesh(M_MUEHLE, muehleX, hc[row_of(muehleZ)][col_of(muehleX)], muehleZ, 2048);
    }

    /* Schmuck auf dem Rasen */
    for (r = 0; r < HH; r++)
        for (c = 0; c < HW; c++) {
            int ch = tiles[r][c], m = -1;
            switch (ch) {
            case 'T': m = M_BAUM; break;
            case 'Y': m = M_TANNE; break;
            case 'k': m = M_BUSCH; break;
            case 'f': m = M_BLUMEN; break;
            case 'P': m = M_BANK; break;
            case 'L': m = M_LATERNE; break;
            case 'b': m = M_PFOSTEN; break;
            }
            if (m == M_PFOSTEN) draw_mesh(m, tile_x0(c) + T / 2, hc[r][c], tile_z0(r) + T / 2, 0);
            else if (m >= 0) draw_mesh(m, tile_x0(c) + T / 2, 0, tile_z0(r) + T / 2, (int)(hash2(c, r + holeNo * 41) * 16));
        }
    /* ein paar grosse Baeume weiter draussen */
    for (i = 0; i < 10; i++) {
        unsigned h = hash2(i, holeNo + 7);
        long z = (long)(i / 2) * HH * T / 5 + (long)(h & 63) + T * 2;
        long x = (i & 1) ? (long)(HW + 4) * T + (long)(h & 127) : -(long)4 * T - (long)((h >> 1) & 127);
        draw_mesh((h & 1) ? M_TANNE : M_BAUM, x, 0, z, (int)(h * 16));
    }
}

static void draw_course(void)
{
    int i;
    for (i = 0; i < nchunks; i++) r3d_draw_mesh(&chunks[i].mesh, &chunks[i].pos, &zeroRot);
}

/* ================================================================== Zielen und Schlag */

static int aimDir;                  /* Richtung des Schlags (4096 = 360 Grad)            */
static int power, powerDir;         /* 0 .. 4096 und ob sie gerade steigt oder faellt      */
static int charging;                /* X wird gehalten                                    */
static int swingT, swingPower;      /* Schwung des Schlaegers                             */
static int overview;                /* Dreieck: Ueberblick                                */

static int lastPower;               /* Kraft des letzten Schlags (Strich am Kraftbalken)   */

static long shot_speed(int p)
{
    long p2 = (long)p * p >> 12;
    return V_MIN + ((V_MAX - V_MIN) * p2 >> 12);
}

static void shoot(int p)
{
    long v = shot_speed(p);
    ball.lastX = ball.x >> 8;
    ball.lastZ = ball.z >> 8;
    ball.vx = v * isin(aimDir) >> 12;
    ball.vz = v * icos(aimDir) >> 12;
    ball.vh = 0;
    ball.moving = 1;
    strokes++;
    lastPower = p;
    if (p > 2600) sfx_vol(&sndSchlag, 0x1800 + p);
    else sfx_vol(&sndPutt, 0x1400 + p * 2);
}

/* Ziellinie: kleine Pfeilspitzen auf dem Boden in Schlagrichtung, mehr und roeter mit mehr Kraft */
static SVECTOR arrowV[4] = { { 0, 0, 7, 0 }, { 7, 0, -3, 0 }, { 0, 0, 0, 0 }, { -7, 0, -3, 0 } };
static PsmFace arrowF[2];
static Mesh arrowMesh;

static void arrow_build(void)
{
    mesh_tri(&arrowF[0], 0, 1, 2, 255, 255, 255);
    mesh_tri(&arrowF[1], 0, 2, 3, 255, 255, 255);
    arrowF[0].col[0].cd |= PSM_DOUBLE;
    arrowF[1].col[0].cd |= PSM_DOUBLE;
    mesh_init(&arrowMesh, arrowV, 4, arrowF, 2);
    mesh_set_sort(&arrowMesh, R3D_SORT_NEAR, 0);
}

static void draw_aim_line(void)
{
    int i, n = 3 + power * 8 / 4096, k;
    long sx = isin(aimDir), sz = icos(aimDir);
    SVECTOR rot;
    rot.vx = 0; rot.vy = (short)aimDir; rot.vz = 0; rot.pad = 0;
    for (i = 0; i < n; i++) {
        long d = 26 + i * 20;
        long ax = ball.x + (sx * d >> 4), az = ball.z + (sz * d >> 4);
        int ch = tile_at(col_of(ax >> 8), row_of(az >> 8)), pulse = ((frame >> 2) - i) & 7;
        VECTOR p;
        if (!is_play(ch)) break;                                /* an der Bande endet sie */
        /* von Weiss ueber Gelb nach Rot; ein heller Schimmer laeuft nach vorne */
        k = i * 4096 / 11;
        for (ch = 0; ch < 2; ch++) {
            arrowF[ch].col[0].r = 255;
            arrowF[ch].col[0].g = (u_char)clampi(255 - k / 24 + (pulse == 0 ? 40 : 0), 70, 255);
            arrowF[ch].col[0].b = (u_char)clampi(240 - k / 14 + (pulse == 0 ? 60 : 0), 30, 255);
        }
        p.vx = ax >> 8; p.vz = az >> 8; p.vy = -(ground(ax, az, 0, 0) >> 8) - 1;
        r3d_draw_mesh(&arrowMesh, &p, &rot);
    }
}

/* der Putter: steht hinter dem Ball, holt mit der Kraft aus und schwingt durch */
static void draw_club(void)
{
    long back;
    if (swingT > 0) {
        /* 6 Schritte bis zum Ball, dann 10 Schritte Durchschwung */
        int t = swingT;
        long start = 6 + swingPower * 60 / 4096;
        back = t <= 6 ? start - (start + 2) * t / 6 : -2 - (t - 6) * 3;
    } else back = 6 + power * 60 / 4096;
    {
        long d = BALL_R + 2 + back;
        long x = (ball.x >> 8) - (isin(aimDir) * d >> 12);
        long z = (ball.z >> 8) - (icos(aimDir) * d >> 12);
        draw_mesh(M_SCHLAEGER, x, ground((long)x << 8, (long)z << 8, 0, 0) >> 8, z, aimDir);
    }
}

/* ================================================================== Kamera */


static void cam_toward(VECTOR *cur_, long x, long y, long z, int k)   /* k: 64 = sofort */
{
    cur_->vx += ((x - cur_->vx) * k) >> 6;
    cur_->vy += ((y - cur_->vy) * k) >> 6;
    cur_->vz += ((z - cur_->vz) * k) >> 6;
}

static void camera_update(void)
{
    long bx = ball.x >> 8, bz = ball.z >> 8, bh = (ball.h >> 8) + BALL_R;
    long cx = (long)HW * T / 2, cz = (long)HH * T / 2;
    long ex, ez, eh;
    camT++;
    switch (camMode) {
    case CAM_AIM:
    case CAM_FOLLOW: {
        long dist = 230, up = 96, lim;
        if (camMode == CAM_AIM) camYaw += r3d_angle_diff(aimDir, (int)camYaw) / 5;
        else if (ball_speed() > 260) {
            int va = r3d_atan2((int)(ball.vx >> 4), (int)(ball.vz >> 4));
            camYaw += r3d_angle_diff(va, (int)camYaw) / 28;
            dist = 250; up = 112;
        }
        camYaw &= 4095;
        /* nicht weit hinaus in den Park: naeher heran und dafuer hoeher */
        for (lim = dist; lim > 110; lim -= 20) {
            ex = bx - (isin((int)camYaw) * lim >> 12);
            ez = bz - (icos((int)camYaw) * lim >> 12);
            if (ex > -T && ez > -T && ex < (HW + 1) * T && ez < (HH + 1) * T) break;
        }
        ex = bx - (isin((int)camYaw) * lim >> 12);
        ez = bz - (icos((int)camYaw) * lim >> 12);
        eh = bh + up + (dist - lim) / 2;

        {   /* nicht in einen Huegel hinter dem Ball und nicht in die Windmuehle */
            long g = ground(ex << 8, ez << 8, 0, 0) >> 8;
            if (eh < g + 70) eh = g + 70;
            if (hasMuehle && iabs(ex - muehleX) < 112 + 90 && iabs(ez - muehleZ) < 64 + 90 && eh < 320) eh = 320;
        }
        cam_toward(&camEye, ex, -eh, ez, camMode == CAM_AIM ? 10 : 8);
        cam_toward(&camAt, bx + (isin((int)camYaw) * 50 >> 12), -(bh + 8), bz + (icos((int)camYaw) * 50 >> 12), 14);
        break;
    }
    case CAM_OVER: {
        long size = HH * T > HW * T * 4 / 3 ? HH * T : HW * T * 4 / 3;
        cam_toward(&camEye, cx, -(size * 9 / 10), cz - size * 11 / 20, 6);
        cam_toward(&camAt, cx, 0, cz + T, 6);
        break;
    }
    case CAM_FLY: {
        /* vom Loch zum Abschlag, von hinten oben */
        int w = ease(clampi(camT * 4096 / 200, 0, 4096));
        long ax = cupX + ((teeX - cupX) * w >> 12), az = cupZ + ((teeZ - cupZ) * w >> 12);
        long ah = cupH + (((ground(teeX << 8, teeZ << 8, 0, 0) >> 8) - cupH) * w >> 12);
        camAt.vx = ax; camAt.vy = -(ah + 10); camAt.vz = az;
        camEye.vx = ax - 40; camEye.vy = -(ah + 260 - (w >> 5)); camEye.vz = az - 300;
        camYaw = 0;
        break;
    }
    case CAM_ORBIT: {
        int a = (int)(camYaw + camT * 7);
        cam_toward(&camAt, cupX, -(cupH + 10), cupZ, 10);
        cam_toward(&camEye, cupX - (isin(a) * 210 >> 12), -(cupH + 150), cupZ - (icos(a) * 210 >> 12), 6);
        break;
    }
    case CAM_TITLE: {
        /* ein langsamer Kreis um die Bahn, leicht von oben */
        int a = camT * 3 + 300;
        camAt.vx = cx; camAt.vy = -60; camAt.vz = cz - T * 2;
        camEye.vx = cx - (isin(a) * 560 >> 12); camEye.vy = -300; camEye.vz = cz - T * 2 - (icos(a) * 560 >> 12);
        break;
    }
    }
}

static void camera_set_mode(int m)
{
    camMode = m;
    camT = 0;
}

/* ================================================================== Spielablauf */

enum { S_TITLE, S_RECORDS, S_INTRO, S_AIM, S_SWING, S_ROLL, S_SPLASH, S_HOLED, S_MAXED, S_CARD, S_END, S_PAUSE };
static int state, stateT, pauseFrom, cardFromPause;
static int word = -1;                   /* Wort-Sprite in der Mitte (W_...)                 */
static int newRecord;                   /* Bits 0..8: Bahnen mit neuem Rekord, Bit 9: Runde  */
static int saveDirty;
static int rollT, lastTile;
static int txtDbg;

enum { W_ASS, W_EAGLE, W_BIRDIE, W_PAR, W_BOGEY, W_DRIN, W_WASSER, W_AUS, W_REKORD, W_SIEGER, W_COUNT };
#define WORD_H 24                       /* jedes Wort ist eine Zeile in worte.png             */
static const u_char wordW[W_COUNT] = { 63, 99, 105, 57, 93, 177, 117, 63, 155, 111 };

static const char *const numNames[4] = { "1", "2", "3", "4" };
static const char *const holeNames[9] = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };
static const MenuItem titleItems[] = { { "SPIELEN" }, { "SPIELER", &numPlayers, 1, 4, numNames }, { "UEBEN: BAHN", &practiceHole, 1, 9, holeNames }, { "REKORDE" } };
static const MenuItem pauseItems[] = { { "WEITER" }, { "ZAEHLKARTE" }, { "ZUM TITEL" } };
static Menu titleMenu, pauseMenu;

static void set_state(int s) { state = s; stateT = 0; }

static void save_card(void)
{
    save.version = SAVE_VERSION;
    cardMsg = card_save(CARD_SLOT1, &saveFile, &save, sizeof save);
    cardMsgT = 150;
    if (cardMsg == CARD_OK) saveDirty = 0;
}

static void go_title(void)
{
    if (saveDirty) save_card();
    hole_load(4);                       /* hinter dem Titel dreht sich die Windmuehle */
    find_muehle();
    ballHidden = 1;
    word = -1;
    camera_set_mode(CAM_TITLE);
    music(0);
    set_state(S_TITLE);
}

/* ist der Weg vom Ball zum Loch frei? Dann zielt der naechste Schlag dorthin */
static int clear_line(long x0, long z0, long x1, long z1)
{
    long dx = x1 - x0, dz = z1 - z0, d = isqrt((unsigned long)(dx * dx + dz * dz)), i;
    for (i = 0; i < d; i += 8) {
        int ch = tile_at(col_of(x0 + dx * i / d), row_of(z0 + dz * i / d));
        if (!is_play(ch) || ch == '~') return 0;
    }
    return 1;
}

static void aim_at_cup(void)
{
    long bx = ball.x >> 8, bz = ball.z >> 8;
    if (clear_line(bx, bz, cupX, cupZ)) aimDir = r3d_atan2((int)(cupX - bx), (int)(cupZ - bz));
    else aimDir = (int)camYaw;
}

static void turn_start(void)
{
    strokes = 0;
    ball_place(teeX, teeZ);
    ballHidden = 0;
    ballSink = 0;
    aimDir = 0;
    camYaw = 0;
    power = 0;
    lastPower = 0;
    charging = 0;
    swingT = 0;
    overview = 0;
    word = -1;
    camera_set_mode(CAM_AIM);
    set_state(S_AIM);
}

static void hole_start(int n)
{
    hole_load(n);
    find_muehle();
    cur = 0;
    ball_place(teeX, teeZ);
    ballHidden = 0;
    ballSink = 0;
    word = -1;
    camera_set_mode(CAM_FLY);
    music(1);
    set_state(S_INTRO);
}

static void start_round(int practiceOnly)
{
    int i, k;
    practice = practiceOnly;
    for (i = 0; i < MAX_PLAYERS; i++) {
        for (k = 0; k < HOLES; k++) players[i].strokes[k] = 0;
        players[i].r = playerColor[i][0];
        players[i].g = playerColor[i][1];
        players[i].b = playerColor[i][2];
    }
    newRecord = 0;
    hole_start(practice ? practiceHole - 1 : 0);
}

/* Bahn fuer den aktuellen Spieler beendet (score = notierte Schlaege) */
static void turn_done(int score)
{
    players[cur].strokes[holeNo] = (u_char)score;
    if (save.best[holeNo] == 0 || score < save.best[holeNo]) {
        save.best[holeNo] = (u_char)score;
        newRecord |= 1 << holeNo;
        saveDirty = 1;
    }
    if (score == 1) { save.aces++; saveDirty = 1; }
}

static void next_turn(void)
{
    if (++cur < numPlayers) { turn_start(); return; }
    cur = numPlayers - 1;
    cardFromPause = 0;
    ballHidden = 1;
    camera_set_mode(CAM_OVER);
    set_state(S_CARD);
}

static void finish_round(void)
{
    int i, best = 0;
    save.rounds++;
    for (i = 0; i < numPlayers; i++) {
        int t = player_total(&players[i]);
        if (best == 0 || t < best) best = t;
    }
    if (save.bestRound == 0 || best < save.bestRound) { save.bestRound = (u_short)best; newRecord |= 1 << 9; }
    save_card();
    word = W_SIEGER;
    camera_set_mode(CAM_TITLE);
    music(2);
    set_state(S_END);
}

static int score_word(int s, int par)
{
    if (s == 1) return W_ASS;
    if (s - par <= -2) return W_EAGLE;
    if (s - par == -1) return W_BIRDIE;
    if (s == par) return W_PAR;
    if (s - par == 1) return W_BOGEY;
    return W_DRIN;
}

static void update_aim(void)
{
    int turn = 0;
    if (pad_held(0, PADLleft)) turn -= 18;
    if (pad_held(0, PADLright)) turn += 18;
    if (pad_held(0, PADL1)) turn -= 3;
    if (pad_held(0, PADR1)) turn += 3;
    aimDir = (aimDir + turn) & 4095;
    if (pad_pressed(0, PADRup)) {
        overview = !overview;
        camera_set_mode(overview ? CAM_OVER : CAM_AIM);
        sfx(&sndMove);
    }
    if (pad_pressed(0, PADstart)) { pauseFrom = state; music_pause(); sfx(&sndSelect); set_state(S_PAUSE); return; }
    if (pad_pressed(0, PADRdown)) { charging = 1; power = 0; powerDir = 1; }
    if (charging) {
        if (pad_pressed(0, PADRright)) { charging = 0; power = 0; sfx(&sndBack); return; }
        /* die Kraft steigt, und oben angekommen faellt sie wieder */
        power += powerDir * (40 + power / 40);
        if (power >= 4096) { power = 4096; powerDir = -1; }
        if (power <= 0) { power = 0; powerDir = 1; }
        if (!pad_held(0, PADRdown)) {
            charging = 0;
            if (power < 60) { power = 0; return; }
            swingPower = power;
            swingT = 0;
            overview = 0;
            set_state(S_SWING);
        }
    }
}

static void update_roll(void)
{
    long ox = ball.x, oz = ball.z;
    int ev = ball_step(), ch;
    ball_roll(ball.x - ox, ball.z - oz);
    rollT++;
    ch = tile_at(col_of(ball.x >> 8), row_of(ball.z >> 8));
    if (ch == 's' && lastTile != 's' && !ball.air) sfx_vol(&sndSand, 0x1800);
    lastTile = ch;
    if (ev & BE_WALL) sfx_vol(&sndBande, ballHit * 6);
    if (ev & BE_OBJ) sfx_vol(&sndBande, 0x2000 + ballHit * 4);
    if (ev & BE_POST) sfx_vol(&sndPfosten, 0x2000 + ballHit * 4);
    if (ev & BE_LAND) sfx_vol(&sndLand, ballHit * 8);
    if (ev & BE_LIP) sfx(&sndRand);
    if (ev & BE_CUP) {
        sfx(&sndLoch);
        ball.moving = 0;
        word = score_word(strokes, hd->par);
        if (strokes <= hd->par) sfx(&sndJubel);
        camYaw = r3d_atan2((int)(ball.vx >> 4), (int)(ball.vz >> 4));
        camera_set_mode(CAM_ORBIT);
        set_state(S_HOLED);
        return;
    }
    if (ev & (BE_WATER | BE_OUT)) {
        if (ev & BE_WATER) sfx(&sndPlatsch);
        else sfx(&sndBande);
        word = (ev & BE_WATER) ? W_WASSER : W_AUS;
        strokes++;                                  /* ein Strafschlag */
        ball.moving = 0;
        set_state(S_SPLASH);
        return;
    }
    if (rollT > 1500) ball.moving = 0;              /* zur Sicherheit: nach 25 s ist Schluss */
    if (!ball.moving) {
        if (strokes >= MAX_STROKES - 1) { set_state(S_MAXED); return; }
        aim_at_cup();
        camera_set_mode(CAM_AIM);
        set_state(S_AIM);
    }
}

static void update_play(void)
{
    switch (state) {
    case S_INTRO:
        if (stateT > 200 || (stateT > 20 && pad_pressed(0, PADRdown))) turn_start();
        break;
    case S_AIM:
        update_aim();
        break;
    case S_SWING:
        swingT++;
        if (swingT == 6) {
            shoot(swingPower);
            power = 0;
            rollT = 0;
            lastTile = '.';
            camera_set_mode(CAM_FOLLOW);
            set_state(S_ROLL);
        }
        break;
    case S_ROLL:
        if (swingT > 0 && ++swingT > 22) swingT = 0;
        update_roll();
        break;
    case S_SPLASH:
        if (stateT == 12) ballHidden = 1;
        if (stateT > 80) {
            word = -1;
            if (strokes >= MAX_STROKES - 1) { set_state(S_MAXED); break; }
            ball_place(ball.lastX, ball.lastZ);
            ballHidden = 0;
            aim_at_cup();
            camera_set_mode(CAM_AIM);
            set_state(S_AIM);
        }
        break;
    case S_HOLED:
        /* der Ball rutscht zur Mitte und versinkt */
        ball.x += ((cupX << 8) - ball.x) / 4;
        ball.z += ((cupZ << 8) - ball.z) / 4;
        if (ballSink < 26) ballSink += 2;
        else ballHidden = 1;
        if (stateT == 1) turn_done(strokes);
        if (stateT > 170 || (stateT > 50 && pad_pressed(0, PADRdown))) { word = -1; next_turn(); }
        break;
    case S_MAXED:
        if (stateT == 1) turn_done(MAX_STROKES);
        if (stateT > 120 || (stateT > 30 && pad_pressed(0, PADRdown))) next_turn();
        break;
    }
}

static void update(void)
{
    int c;
    frame++;
    stateT++;
    if (cardMsgT > 0) cardMsgT--;
    if (state != S_PAUSE && !(state == S_CARD && cardFromPause)) { objs_update(); camera_update(); }
    switch (state) {
    case S_TITLE:
        c = menu_update(&titleMenu);
        if (titleMenu.moved || titleMenu.changed) sfx(&sndMove);
        if (c == 0 || c == 1) { sfx(&sndSelect); start_round(0); }
        else if (c == 2) { sfx(&sndSelect); start_round(1); }
        else if (c == 3) { sfx(&sndSelect); set_state(S_RECORDS); }
        break;
    case S_RECORDS:
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright)) { sfx(&sndBack); set_state(S_TITLE); }
        break;
    case S_PAUSE:
        c = menu_update(&pauseMenu);
        if (pauseMenu.moved) sfx(&sndMove);
        if (pad_pressed(0, PADstart) || c == 0 || c == MENU_BACK) { sfx(&sndBack); music_resume(); state = pauseFrom; }
        else if (c == 1) { sfx(&sndSelect); cardFromPause = 1; set_state(S_CARD); }
        else if (c == 2) { sfx(&sndBack); music_stop(); musicOn = -1; go_title(); }
        break;
    case S_CARD:
        if (cardFromPause) {
            if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) { sfx(&sndBack); set_state(S_PAUSE); }
            break;
        }
        if (stateT < 30) break;
        if (practice) {
            if (pad_pressed(0, PADRdown)) { sfx(&sndSelect); hole_start(holeNo); }
            else if (pad_pressed(0, PADRright)) { sfx(&sndBack); go_title(); }
        } else if (pad_pressed(0, PADRdown)) {
            sfx(&sndSelect);
            if (holeNo + 1 < HOLES) hole_start(holeNo + 1);
            else finish_round();
        }
        break;
    case S_END:
        if (stateT > 90 && pad_pressed(0, PADRdown)) { sfx(&sndSelect); word = -1; go_title(); }
        break;
    default:
        update_play();
        break;
    }
}

/* ================================================================== Zeichnen: HUD und Bildschirme */

static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void spaces(int n) { while (n-- > 0) FntPrint(txtDbg, " "); }
static void lines(int n) { while (n-- > 0) FntPrint(txtDbg, "\n"); }
static void center(const char *s)
{
    spaces((36 - str_len(s)) / 2);
    FntPrint(txtDbg, "%s\n", s);
}

/* Spalte (0..35) und Zeile des Debug-Textes in Bildpunkten */
#define TX(col) (16 + (col) * 8)
#define TY(row) (16 + (row) * 8)

static void draw_word(void)
{
    int w, x, y, t;
    if (word < 0) return;
    w = wordW[word];
    t = clampi(stateT * 4096 / 14, 0, 4096);
    x = (GFX_SCREEN_W - w) / 2;
    y = 70 - ((4096 - ease(t)) * 60 >> 12) + (isin(frame * 48) >> 10);
    gfx_sprite_part(&wordTex, x, y, 0, word * WORD_H, w, WORD_H, 2);
}

/* Kraftbalken rechts: 20 Stufen von Gruen ueber Gelb nach Rot */
static void draw_power(void)
{
    int i, n, p = state == S_SWING || (state == S_ROLL && swingT > 0) ? swingPower : power;
    const int x = 290, y0 = 196, seg = 5;
    if (state != S_AIM && state != S_SWING && !(state == S_ROLL && swingT > 0)) return;
    n = p * 20 / 4096;
    for (i = 0; i < 20; i++) {
        int r = i < 10 ? 60 + i * 19 : 250, g = i < 10 ? 220 : 220 - (i - 10) * 19, y = y0 - (i + 1) * seg;
        if (i < n) gfx_rect(x, y + 1, 14, seg - 1, (u_char)r, (u_char)g, 40, 2);
        else gfx_rect(x, y + 1, 14, seg - 1, (u_char)(r / 5), (u_char)(g / 5), 10, 2);
    }
    if (lastPower > 0) {
        int y = y0 - lastPower * 100 / 4096;
        gfx_rect(x - 4, y, 22, 1, 255, 255, 255, 1);
    }
    gfx_rect(x - 2, y0 - 102, 18, 104, 10, 14, 10, 3);
}

static void draw_hud(void)
{
    const Player *pl = &players[cur];
    /* "BAHN 3  PAR 2" links, Name und Schlag rechts */
    FntPrint(txtDbg, "BAHN %d  PAR %d", holeNo + 1, hd->par);
    spaces(35 - 13 - str_len(playerNames[cur]) - 10);           /* 35: eine volle Zeile wuerde umbrechen */
    {   /* beim Zielen zaehlt der naechste Schlag schon mit */
        int st = state == S_PAUSE ? pauseFrom : state;
        FntPrint(txtDbg, "%s  SCHLAG %d\n", playerNames[cur], strokes + (st == S_AIM || st == S_SWING ? 1 : 0));
    }


    gfx_rect(TX(35 - str_len(playerNames[cur]) - 10) - 12, TY(0), 8, 8, pl->r, pl->g, pl->b, 2);
    hud_panel(8, 10, GFX_SCREEN_W - 16, 18, 6);
    if (state == S_AIM && !charging) {
        lines(24);
        FntPrint(txtDbg, overview ? "  DREIECK: ZURUECK ZUM BALL\n" : "<-> ZIELEN  X HALTEN  DREIECK BLICK\n");
        hud_panel(8, TY(24) - 5, GFX_SCREEN_W - 16, 18, 6);
    }
    draw_power();
}

static void draw_intro(void)
{
    lines(2);
    FntPrint(txtDbg, "            BAHN %d VON 9\n\n", holeNo + 1);
    center(hd->name);
    lines(1);
    FntPrint(txtDbg, "                PAR %d\n", hd->par);
    if (save.best[holeNo]) { lines(1); FntPrint(txtDbg, "              REKORD %d\n", save.best[holeNo]); }
    hud_panel(80, 26, 160, save.best[holeNo] ? 60 : 44, 6);
    lines(16 - (save.best[holeNo] ? 2 : 0));
    if (numPlayers > 1) {
        spaces((36 - str_len(playerNames[cur]) - 13) / 2);
        FntPrint(txtDbg, "%s BEGINNT - X LOS\n", playerNames[cur]);
    } else center("X LOS");
}

/* Zaehlkarte: alle Spieler, alle Bahnen */
static void draw_card(void)
{
    int i, h, y0, parSum = 0;
    lines(2);
    center("ZAEHLKARTE");
    lines(1);
    FntPrint(txtDbg, "   BAHN  ");
    for (h = 0; h < HOLES; h++) FntPrint(txtDbg, "%d ", h + 1);
    FntPrint(txtDbg, " SUM\n\n   PAR   ");
    for (h = 0; h < HOLES; h++) { FntPrint(txtDbg, "%d ", holeDefs[h].par); parSum += holeDefs[h].par; }
    FntPrint(txtDbg, "  %d\n", parSum);
    for (i = 0; i < numPlayers; i++) {
        const Player *p = &players[i];
        int t = player_total(p);
        FntPrint(txtDbg, "\n   %s", playerNames[i]);
        spaces(6 - str_len(playerNames[i]));
        for (h = 0; h < HOLES; h++) {
            if (p->strokes[h]) FntPrint(txtDbg, "%d ", p->strokes[h]);
            else FntPrint(txtDbg, "- ");
        }
        spaces(t < 10 ? 2 : 1);
        FntPrint(txtDbg, " %d\n", t);
        gfx_rect(TX(1) + 2, TY(8 + i * 2), 8, 8, p->r, p->g, p->b, 2);
    }
    lines(2);
    if (cardFromPause) center("X ZURUECK");
    else if (newRecord & (1 << holeNo)) center("NEUER BAHNREKORD!");
    else lines(1);
    if (!cardFromPause) {
        lines(1);
        if (practice) center("X NOCHMAL   KREIS TITEL");
        else if (holeNo + 1 < HOLES) center("X NAECHSTE BAHN");
        else center("X ZUR SIEGEREHRUNG");
    }
    /* Spalte der aktuellen Bahn hervorheben */
    y0 = TY(4) - 4;
    gfx_rect(TX(9 + holeNo * 2) - 2, y0, 11, TY(8 + numPlayers * 2) - y0 - 4, 60, 80, 120, 5);
    hud_panel(24, 26, GFX_SCREEN_W - 48, TY(14 + numPlayers * 2) - 26, 6);
}

static void draw_end(void)
{
    int order[MAX_PLAYERS], i, k, parSum = 0;
    for (i = 0; i < HOLES; i++) parSum += holeDefs[i].par;
    for (i = 0; i < numPlayers; i++) order[i] = i;
    for (i = 0; i < numPlayers; i++)
        for (k = i + 1; k < numPlayers; k++)
            if (player_total(&players[order[k]]) < player_total(&players[order[i]])) { int t = order[i]; order[i] = order[k]; order[k] = t; }
    if (numPlayers == 1) word = -1;
    lines(10);
    if (numPlayers == 1) {
        int t = player_total(&players[0]);
        center("RUNDE BEENDET");
        lines(1);
        spaces(9);
        FntPrint(txtDbg, "%d SCHLAEGE (PAR %d)\n", t, parSum);
    } else {
        for (i = 0; i < numPlayers; i++) {
            const Player *p = &players[order[i]];
            int rank = 1;
            /* Platz = 1 + Spieler mit weniger Schlaegen (gleich viele: gleicher Platz) */
            for (k = 0; k < numPlayers; k++) if (player_total(&players[k]) < player_total(p)) rank++;
            spaces(10);
            FntPrint(txtDbg, "%d. %s", rank, playerNames[order[i]]);

            spaces(8 - str_len(playerNames[order[i]]));
            FntPrint(txtDbg, "%d\n\n", player_total(p));
            gfx_rect(TX(8), TY(10 + i * 2), 8, 8, p->r, p->g, p->b, 2);
        }
    }
    lines(1);
    if (newRecord & (1 << 9)) center("NEUER RUNDENREKORD!");
    else lines(1);
    if (cardMsgT > 0 && cardMsg != CARD_OK) { lines(1); center(card_message(cardMsg)); }
    hud_panel(48, TY(10) - 8, GFX_SCREEN_W - 96, numPlayers == 1 ? 60 : numPlayers * 16 + 40, 6);
    if (stateT > 90) { lines(3); center("X WEITER"); }
}

static void draw_records(void)
{
    int h;
    lines(1);
    center("REKORDE");
    lines(1);
    for (h = 0; h < HOLES; h++) {
        const HoleDef *d = &holeDefs[h];
        FntPrint(txtDbg, "   %d %s", h + 1, d->name);
        spaces(12 - str_len(d->name));
        FntPrint(txtDbg, "PAR %d   ", d->par);
        if (save.best[h]) FntPrint(txtDbg, "%d\n\n", save.best[h]);
        else FntPrint(txtDbg, "-\n\n");
    }
    if (save.bestRound) FntPrint(txtDbg, "   BESTE RUNDE %d", save.bestRound);
    else FntPrint(txtDbg, "   BESTE RUNDE -");
    FntPrint(txtDbg, "   ASSE %d\n", save.aces);
    hud_panel(24, 10, GFX_SCREEN_W - 48, 206, 6);
}

static void draw_screens(void)
{
    switch (state) {
    case S_TITLE:
        gfx_sprite(&logoTex, (GFX_SCREEN_W - logoTex.w) / 2, 22, 2);
        menu_draw(&titleMenu);
        lines(23);
        if (save.bestRound) { spaces(11); FntPrint(txtDbg, "BESTE RUNDE %d\n", save.bestRound); }
        else center("NEUN BAHNEN IM STADTPARK");
        if (cardMsgT > 0 && cardMsg != CARD_OK) center(card_message(cardMsg));
        return;
    case S_RECORDS:
        draw_records();
        return;
    case S_INTRO:
        draw_intro();
        return;
    case S_CARD:
        draw_card();
        return;
    case S_END:
        draw_end();
        draw_word();
        return;
    case S_PAUSE:
        draw_hud();
        menu_draw(&pauseMenu);
        return;
    case S_MAXED:
        draw_hud();
        lines(8);
        center("HOECHSTENS 7 SCHLAEGE");
        hud_panel(60, TY(9) - 6, 200, 20, 6);
        return;
    default:
        draw_hud();
        draw_word();
        if (state == S_HOLED && stateT > 40) {
            lines(19);
            spaces(10);
            FntPrint(txtDbg, "%s: %d SCHL%s\n", playerNames[cur], strokes, strokes == 1 ? "AG" : "AEGE");
        }
        return;
    }
}

static void draw_world(void)
{
    r3d_camera_lookat(&camEye, &camAt);
    r3d_horizon(120, 176, 236, 76, 146, 62);
    draw_course();
    draw_objects();
    if (state == S_AIM && !overview) draw_aim_line();
    if (state == S_AIM || state == S_SWING || (state == S_ROLL && swingT > 0) || (state == S_PAUSE && pauseFrom == S_AIM)) draw_club();
    ball_draw();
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

    gfx_load_tim(ASSET_LOGO, &logoTex);
    gfx_load_tim(ASSET_WORTE, &wordTex);
    mesh_load(&meshes[M_WIMPEL], ASSET_WIMPEL);
    mesh_load(&meshes[M_MUEHLE], ASSET_MUEHLE);
    mesh_load(&meshes[M_FLUEGEL], ASSET_FLUEGEL);
    mesh_load(&meshes[M_KREISEL], ASSET_KREISEL);
    mesh_load(&meshes[M_PFOSTEN], ASSET_PFOSTEN);
    mesh_load(&meshes[M_ENTE], ASSET_ENTE);
    mesh_load(&meshes[M_SCHLAEGER], ASSET_SCHLAEGER);
    mesh_load(&meshes[M_BAUM], ASSET_PARKBAUM);
    mesh_load(&meshes[M_TANNE], ASSET_PARKTANNE);
    mesh_load(&meshes[M_BUSCH], ASSET_STRAUCH);
    mesh_load(&meshes[M_BLUMEN], ASSET_BLUMEN);
    mesh_load(&meshes[M_BANK], ASSET_BANK);
    mesh_load(&meshes[M_LATERNE], ASSET_LATERNE);
    load_sound(ASSET_PUTT, &sndPutt);
    load_sound(ASSET_SCHLAG, &sndSchlag);
    load_sound(ASSET_BANDE, &sndBande);
    load_sound(ASSET_BOING, &sndPfosten);
    load_sound(ASSET_LOCH, &sndLoch);
    load_sound(ASSET_RAND, &sndRand);
    load_sound(ASSET_PLATSCH, &sndPlatsch);
    load_sound(ASSET_JUBEL, &sndJubel);
    load_sound(ASSET_LANDEN, &sndLand);
    load_sound(ASSET_SAND, &sndSand);
    load_sound(ASSET_MENU_MOVE, &sndMove);
    load_sound(ASSET_MENU_SELECT, &sndSelect);
    load_sound(ASSET_MENU_BACK, &sndBack);
    load_sound(ASSET_DENY, &sndDeny);
    ball_build();
    arrow_build();


    r3d_set_draw_distance(5000);
    r3d_set_fog(1900, 4200, 150, 196, 236);
    r3d_set_ground_level(0);
    r3d_set_clip(1);
    txtDbg = gfx_text_debug();
    menu_init(&titleMenu, "SOMMERBAHN", titleItems, 4, 72, 120, 176);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 192, 44, 112);

    if (card_load(CARD_SLOT1, &saveFile, &save, sizeof save) != CARD_OK || save.version != SAVE_VERSION) {
        for (i = 0; i < (int)sizeof save; i++) ((u_char *)&save)[i] = 0;
        save.version = SAVE_VERSION;
    }
    go_title();

    while (1) {
        pad_update();
        music_update();
        steps = gfx_frame_vblanks();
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
