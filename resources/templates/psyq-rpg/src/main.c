/*
 * THE THREE CRYSTALS - kleines Top-Down-RPG fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Zeigt, wie ein Abenteuer aufgebaut ist:
 *   - Karten als Text direkt in diesem Quelltext (ein Zeichen = eine 16x16-Kachel aus
 *     assets/tiles.png) und eine Kamera, die dem Helden folgt
 *   - schnelles Zeichnen der Karte: ein SPRT_16 pro Kachel, aber nur EIN DR_TPAGE fuer alle
 *   - Kollision mit Kacheln und Figuren, getrennt nach X und Y (so gleitet man an Waenden
 *     entlang) und mit "Ecken-Hilfe" fuer schmale Durchgaenge
 *   - Held mit Laufanimation in vier Richtungen, Schwert, Rueckstoss und kurzer Unverwundbarkeit
 *   - Gegner (Schleime) mit einfacher KI: herumwandern, verfolgen, nach Treffern zurueckweichen
 *   - Dorfbewohner mit Dialogen (Schreibmaschinen-Text) und Story-Flags (Auftrag, Schluessel, Tor)
 *   - Truhen, Kartenwechsel in die Mine mit Abblende, Herzen und Kristalle als Anzeige
 *   - Spielstand auf der Memory Card (Pause: SAVE GAME, Titel: CONTINUE)
 *   - Musik als XA von der CD (ps1lib/music), Soundeffekte als VAG (ps1lib/sound)
 *
 * Die Grafiken erzeugt tools/gen-assets/rpg-art.js; eigene PNGs mit derselben Aufteilung
 * (16x16-Zellen, 8 pro Zeile) funktionieren genauso.
 *
 * Steuerung: Steuerkreuz = laufen, X = sprechen / oeffnen / Schwert, START = Pause
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/card.h"
#include "assets.h"

/* ---- Kacheln: Nummer = Position in assets/tiles.png (8 pro Zeile) ---------------------- */
enum {
    T_GRASS = 0, T_FLOWERS, T_PATH, T_COBBLE, T_TREE, T_FOREST, T_BUSH,
    T_WATER = 8, T_WATER2, T_BRIDGE, T_ROCK, T_MINE, T_GATE, T_SIGN, T_WELL,
    T_ROOF = 16, T_WALL, T_WINDOW, T_DOOR, T_FENCE, T_CFLOOR, T_CWALL, T_STAIRS,
    T_CRYSTALS = 24,
    T_COUNT = 32
};

/* Zeichen in den Karten -> Kachel, und ob sie den Weg versperrt */
typedef struct { char ch; u_char tile, solid; } TileDef;
static const TileDef tileDefs[] = {
    { '.', T_GRASS, 0 },  { ',', T_FLOWERS, 0 }, { '=', T_PATH, 0 },   { ':', T_COBBLE, 0 },
    { 'T', T_TREE, 1 },   { 'F', T_FOREST, 1 },  { 'b', T_BUSH, 1 },   { '~', T_WATER, 1 },
    { 'B', T_BRIDGE, 0 }, { '#', T_ROCK, 1 },    { 'C', T_MINE, 0 },   { 'G', T_GATE, 1 },
    { 'S', T_SIGN, 1 },   { 'W', T_WELL, 1 },    { 'R', T_ROOF, 1 },   { 'H', T_WALL, 1 },
    { 'O', T_WINDOW, 1 }, { 'D', T_DOOR, 1 },    { '|', T_FENCE, 1 },  { '_', T_CFLOOR, 0 },
    { 'X', T_CWALL, 1 },  { 'E', T_STAIRS, 0 },  { '*', T_CRYSTALS, 1 },
};
#define TILE_DEFS ((int)(sizeof tileDefs / sizeof tileDefs[0]))
static u_char solidTile[T_COUNT];

/* ---- Karten -------------------------------------------------------------------------------- */
#define MAP_VALLEY 0
#define MAP_MINE   1
#define MAP_W_MAX  40
#define MAP_H_MAX  30

static const char *const valleyRows[30] = {
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "TTTTTT#########C########TT~~TTTTTTTTTTTT",
    "TTTTTT#########G########T.~~.FFFFFFFFFFT",
    "TT.............=..........~~..F..FF...FT",
    "T..,...........=.....,....~~.FF.....F.FT",
    "T..RRRRR.RRRRR.=..........~~.F..F..F..FT",
    "T..RRRRR.RRRRR.=....,.....~~.F.....b..FT",
    "T..HODOH.HODOH.=..........~~..F.F.....FT",
    "T..............=..........~~.FF...F...FT",
    "T..:::::::::::.=.|||.|||..~~.F..F.F...FT",
    "T..:::::W:::::.=.|,.,.,|..~~...F....F.FT",
    "T..:::::::::::.=.|.....|..~~.F.....F..FT",
    "T..:::::::::::.=.|,.,.,|..~~..F..F....FT",
    "T..............=.|||||||..~~.F.F..F...FT",
    "T..RRRRR.RRRRR.=..........~~...F...F..FT",
    "T..RRRRR.RRRRR.=...,......~~.F...F....FT",
    "T..HODOH.HODOH.=........S.~~..F.....F.FT",
    "T..=======================BB======....FT",
    "T..........,.........b....~~.F..F.F...FT",
    "T...,.....................~~..F....F..FT",
    "T.......b..........,......~~.FF..F.F..FT",
    "T..,.................,....~~...F......FT",
    "T.....,........b..........~~.F..F.F...FT",
    "T.....................,...~~..F...F...FT",
    "T..b......................~~.F..F...F.FT",
    "T.........,...............~~...F.F....FT",
    "T..................,......~~.F.....F..FT",
    "T.....b...................~~..F.F.....FT",
    "T.........................~~...........T",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
};

static const char *const mineRows[15] = {
    "XXXXXXXXXXXXXXXXXXXX",
    "XX*___XXXXXXX____*XX",
    "X_____XXXXXX______XX",
    "X__X___XXXX___X____X",
    "X__XX_________XX___X",
    "X___X____*____X____X",
    "XX______XXX________X",
    "XX__XX__XXX__XX____X",
    "X___XX_______XX__XXX",
    "X_________*_______XX",
    "X__XXX______XXX___XX",
    "X___X___XX____X____X",
    "XX______XX_________X",
    "XXX_________E_____XX",
    "XXXXXXXXXXXXXXXXXXXX",
};

typedef struct { const char *const *rows; int w, h; } MapDef;
static const MapDef maps[2] = { { valleyRows, 40, 30 }, { mineRows, 20, 15 } };

/* Uebergaenge: wer auf (tx, ty) tritt, landet auf der anderen Karte */
typedef struct { u_char map, tx, ty, toMap, toX, toY, dir; } Warp;

#define DIR_DOWN  0
#define DIR_UP    1
#define DIR_LEFT  2
#define DIR_RIGHT 3
static const int dirX[4] = { 0, 0, -1, 1 };
static const int dirY[4] = { 1, -1, 0, 0 };

static const Warp warps[] = {
    { MAP_VALLEY, 15, 1,  MAP_MINE,   12, 12, DIR_UP },     /* Mineneingang  */
    { MAP_MINE,   12, 13, MAP_VALLEY, 15, 2,  DIR_DOWN },   /* Treppe hinauf */
};
#define WARPS ((int)(sizeof warps / sizeof warps[0]))
#define GATE_X 15                                           /* Tor vor der Mine */
#define GATE_Y 2
#define START_X 8                                           /* Startpunkt im Dorf (Kachel) */
#define START_Y 13

/* ---- Sprites: Zelle = Position in assets/sprites.png (16x16, 8 pro Zeile) --------------- */
#define SPR_HERO        0    /* + (dir >> 1) * 8 + (dir & 1) * 4 + Bild (0 stehen, 1/2 laufen, 3 Schlag) */
#define SPR_VILLAGER    16   /* + (n >> 1) * 8 + (n & 1) * 4 + Richtung */
#define SPR_SLIME       32   /* 2 Bilder */
#define SPR_SLIME_HURT  34
#define SPR_POOF        35
#define SPR_CHEST       36
#define SPR_CHEST_OPEN  37
#define SPR_KEY         38
#define SPR_HEART       39
#define SPR_CRYSTAL     40   /* + 0 rot, 1 gruen, 2 blau */
#define SPR_HEART_EMPTY 43
#define SPR_SWORD       44   /* + Richtung */

/* ---- Tiefe in der Ordering Table (0 = ganz vorne) --------------------------------------- */
#define Z_FADE    1
#define Z_DIALOG  4
#define Z_HUD     8
#define Z_ENTITY  300        /* minus halbe Bildschirm-Y: weiter unten = weiter vorne */
#define Z_MAP     (GFX_OT_LEN - 2)

/* Positionen in 1/16 Pixel, damit auch langsame Bewegungen (z. B. 1,5 px pro Bild) gehen */
#define FX(p) ((p) << 4)
#define PX(f) ((f) >> 4)

/* ---- Figuren und Gegenstaende ------------------------------------------------------------- */
enum { E_NONE, E_NPC, E_CHEST, E_SLIME, E_HEART, E_POOF };
enum { NPC_ELDER, NPC_MIRA, NPC_PIP, NPC_MINER };

typedef struct {
    u_char type, id, dir, hurt;  /* hurt: Bilder, die ein Gegner nach einem Treffer blinkt */
    int    x, y;                 /* 1/16 Pixel, linke obere Ecke des Sprites */
    short  vx, vy, hp, timer;
} Entity;

typedef struct { u_char map, type, id, tx, ty; } Spawn;
static const Spawn spawns[] = {
    { MAP_VALLEY, E_NPC,   NPC_ELDER, 6,  11 },
    { MAP_VALLEY, E_NPC,   NPC_MIRA,  11, 8 },
    { MAP_VALLEY, E_NPC,   NPC_PIP,   16, 11 },
    { MAP_VALLEY, E_NPC,   NPC_MINER, 13, 3 },
    { MAP_VALLEY, E_CHEST, 0, 20, 11 },     /* roter Kristall im Garten  */
    { MAP_VALLEY, E_CHEST, 1, 36, 27 },     /* gruener Kristall im Wald */
    { MAP_MINE,   E_CHEST, 2, 16, 2 },      /* blauer Kristall in der Mine */
    { MAP_VALLEY, E_SLIME, 0, 31, 8 },
    { MAP_VALLEY, E_SLIME, 0, 35, 13 },
    { MAP_VALLEY, E_SLIME, 0, 31, 20 },
    { MAP_VALLEY, E_SLIME, 0, 34, 24 },
    { MAP_VALLEY, E_SLIME, 0, 34, 27 },
    { MAP_MINE,   E_SLIME, 0, 5,  4 },
    { MAP_MINE,   E_SLIME, 0, 12, 9 },
    { MAP_MINE,   E_SLIME, 0, 16, 11 },
    { MAP_MINE,   E_SLIME, 0, 6,  12 },
};
#define SPAWNS ((int)(sizeof spawns / sizeof spawns[0]))
#define MAX_ENTS 24

/* ---- Spielstand: alles, was auf die Memory Card kommt ---------------------------------- */
#define FLAG_QUEST 1         /* mit dem Aeltesten gesprochen  */
#define FLAG_KEY   2         /* Schluessel vom Bergmann        */
#define FLAG_GATE  4         /* Tor zur Mine aufgeschlossen    */
#define MAX_HEARTS 5

typedef struct {
    u_char map, dir, hearts, flags;
    u_char chests;           /* Bit n = Truhe n geoeffnet (= Kristall n gefunden) */
    u_char unused[3];
    short  x, y;             /* Position des Helden in Pixeln */
} SaveData;

static const CardSave saveFile = { "BESLES-99999CRYSTALS", "THE THREE CRYSTALS", (u_long *)ASSET_ICON };

/* ---- Zustand ------------------------------------------------------------------------------ */
typedef enum { STATE_TITLE, STATE_CREDITS, STATE_GAME, STATE_DIALOG, STATE_FADE, STATE_PAUSE, STATE_GAMEOVER, STATE_END } GameState;
static GameState state = STATE_TITLE;

static SaveData game;
static u_char   map[MAP_H_MAX][MAP_W_MAX];
static int      mapW, mapH;
static Entity   ents[MAX_ENTS];

/* Held: Position in 1/16 Pixel, Blickrichtung, Animation, Schwert, Treffer */
static int hx, hy, hdir, hwalk, hattack, hhurt, hknock, hkx, hky;
static int itemShow = -1;    /* Sprite, das der Held gerade hochhaelt (Truhe, Schluessel) */

static GfxTexture  texTiles, texSprites;
static SoundSample sndMove, sndSelect, sndSword, sndHit, sndHurt, sndOpen, sndCollect, sndPoof, sndGate, sndGameOver;
static const XaTrack song = XATRACK_MUSIC;   /* aus assets.h: Datei, XA-File/-Channel, Laenge */

static const MenuItem titleItems[] = { { "NEW GAME" }, { "CONTINUE" }, { "CREDITS" } };
static const MenuItem pauseItems[] = { { "RESUME" }, { "SAVE GAME" }, { "QUIT TO TITLE" } };
static Menu titleMenu, pauseMenu;
static int  titleStream, msgStream, dlgStream[2];   /* Textfeld unten / oben */

static char msgText[40];     /* Meldung am unteren Bildrand (Memory Card) */
static int  msgTimer;
static u_long seed = 0x2468ace;

/* ---- kleine Helfer ------------------------------------------------------------------------ */
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static int sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

static int overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void sfx(const SoundSample *s) { sound_fx(s, 0x3000); }

static int crystals(void)
{
    return (game.chests & 1) + ((game.chests >> 1) & 1) + ((game.chests >> 2) & 1);
}

/* Meldung am unteren Bildrand fuer drei Sekunden (zentriert, 36 Zeichen pro Zeile) */
static void message(const char *text)
{
    int n = 0, pad, i = 0;
    while (text[n]) n++;
    pad = n < 36 ? (36 - n) / 2 : 0;
    while (i < pad) msgText[i++] = ' ';
    while (*text && i < (int)sizeof msgText - 1) msgText[i++] = *text++;
    msgText[i] = 0;
    msgTimer = 180;
}

/* Text sofort zeigen: Zugriffe auf die Memory Card halten das Programm kurz an */
static void message_now(const char *text)
{
    int i;
    message(text);
    for (i = 0; i < 2; i++) {             /* zwei Bilder: Doppelpuffer */
        FntPrint(msgStream, "%s", msgText);
        gfx_frame_end();
    }
}

/* Eine 16x16-Zelle aus sprites.png zeichnen; r, g, b = 128 ist die Originalfarbe */
static void draw_cell_tint(int c, int x, int y, int r, int g, int b, int z)
{
    SPRT_16  *s  = (SPRT_16 *)gfx_alloc(sizeof(SPRT_16));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!s || !tp) return;
    setSprt16(s);
    setXY0(s, x, y);
    setUV0(s, texSprites.u + (c & 7) * 16, texSprites.v + (c >> 3) * 16);
    s->clut = texSprites.clut;
    setRGB0(s, r, g, b);
    addPrim(gfx_ot() + z, s);
    setDrawTPage(tp, 0, 1, texSprites.tpage);   /* SPRT hat keine eigene Texture Page */
    addPrim(gfx_ot() + z, tp);
}
#define draw_cell(c, x, y, z) draw_cell_tint((c), (x), (y), 128, 128, 128, (z))

/* weiter unten auf dem Bildschirm = weiter vorne */
static int entity_z(int screenY)
{
    int z = Z_ENTITY - (screenY >> 1);
    return z < Z_HUD + 4 ? Z_HUD + 4 : z;
}

/* ---- Karte -------------------------------------------------------------------------------- */
static int tile_at(int tx, int ty)
{
    if (tx < 0 || ty < 0 || tx >= mapW || ty >= mapH) return T_ROCK;   /* Rand = Wand */
    return map[ty][tx];
}

static int solid_at(int x, int y)     /* Pixel */
{
    return solidTile[tile_at(x >> 4, y >> 4)];
}

/* Kollisionsrechteck (Pixel) einer Figur: nur die Fuesse, damit Koepfe vor Waende ragen */
static void ent_box(const Entity *e, int *x, int *y, int *w, int *h)
{
    *x = PX(e->x);
    *y = PX(e->y);
    switch (e->type) {
    case E_NPC:   *x += 2; *y += 6;  *w = 12; *h = 10; break;
    case E_CHEST: *x += 1; *y += 5;  *w = 14; *h = 11; break;
    case E_SLIME: *x += 2; *y += 7;  *w = 12; *h = 9;  break;
    default:      *x += 3; *y += 3;  *w = 10; *h = 10; break;
    }
}
#define HERO_BX 3
#define HERO_BY 10
#define HERO_BW 10
#define HERO_BH 6

/* Ist das Rechteck (Pixel) durch Kacheln, Dorfbewohner oder Truhen versperrt? */
static int blocked(int x, int y, int w, int h, int self)
{
    int i, bx, by, bw, bh;
    if (solid_at(x, y) || solid_at(x + w - 1, y) || solid_at(x, y + h - 1) || solid_at(x + w - 1, y + h - 1)) return 1;
    for (i = 0; i < MAX_ENTS; i++) {
        const Entity *e = &ents[i];
        if (i == self || (e->type != E_NPC && e->type != E_CHEST)) continue;
        ent_box(e, &bx, &by, &bw, &bh);
        if (overlap(x, y, w, h, bx, by, bw, bh)) return 1;
    }
    return 0;
}

/* Bewegen, getrennt nach X und Y: an einer Wand bleibt die andere Richtung frei */
static void move_box(int *x, int *y, int dx, int dy, int bx, int by, int bw, int bh, int self)
{
    if (dx && !blocked(PX(*x + dx) + bx, PX(*y) + by, bw, bh, self)) *x += dx;
    if (dy && !blocked(PX(*x) + bx, PX(*y + dy) + by, bw, bh, self)) *y += dy;
}

static void spawn(int type, int id, int px, int py)
{
    int i;
    for (i = 0; i < MAX_ENTS && ents[i].type != E_NONE; i++) ;
    if (i == MAX_ENTS) return;
    ents[i].type  = type;
    ents[i].id    = id;
    ents[i].dir   = DIR_DOWN;
    ents[i].hurt  = 0;
    ents[i].x     = FX(px);
    ents[i].y     = FX(py);
    ents[i].vx    = ents[i].vy = 0;
    ents[i].hp    = 2;
    ents[i].timer = type == E_HEART ? 600 : rnd(60);
}

/* Karte aus dem Text aufbauen und ihre Figuren erzeugen */
static void map_load(int id)
{
    const MapDef *m = &maps[id];
    int x, y, i;

    mapW = m->w;
    mapH = m->h;
    game.map = id;
    for (y = 0; y < mapH; y++) {
        for (x = 0; x < mapW; x++) {
            int t = T_GRASS;
            for (i = 0; i < TILE_DEFS; i++) {
                if (tileDefs[i].ch == m->rows[y][x]) t = tileDefs[i].tile;
            }
            if (t == T_GATE && (game.flags & FLAG_GATE)) t = T_PATH;
            map[y][x] = t;
        }
    }
    for (i = 0; i < MAX_ENTS; i++) ents[i].type = E_NONE;
    for (i = 0; i < SPAWNS; i++) {
        if (spawns[i].map == id) spawn(spawns[i].type, spawns[i].id, spawns[i].tx * 16, spawns[i].ty * 16);
    }
}

/*
 * Nur die sichtbaren Kacheln zeichnen (21 x 16). Alle kommen aus derselben Texture Page:
 * Ein einziges DR_TPAGE am Ende des OT-Eintrags wird zuerst ausgefuehrt und gilt fuer alle.
 */
static void map_draw(int camX, int camY)
{
    u_long *ot = gfx_ot() + Z_MAP;
    int tx0 = camX >> 4, ty0 = camY >> 4;
    int ox = -(camX & 15), oy = -(camY & 15);
    int water = (gfx_frame_count() >> 5) & 1;     /* Wasser wechselt alle 32 Bilder */
    int tx, ty;
    DR_TPAGE *tp;

    for (ty = 0; ty < 16 && ty0 + ty < mapH; ty++) {
        for (tx = 0; tx < 21 && tx0 + tx < mapW; tx++) {
            int t = map[ty0 + ty][tx0 + tx];
            SPRT_16 *s = (SPRT_16 *)gfx_alloc(sizeof(SPRT_16));
            if (!s) break;
            if (t == T_WATER && water) t = T_WATER2;
            setSprt16(s);
            setXY0(s, ox + tx * 16, oy + ty * 16);
            setUV0(s, texTiles.u + (t & 7) * 16, texTiles.v + (t >> 3) * 16);
            s->clut = texTiles.clut;
            setRGB0(s, 128, 128, 128);
            addPrim(ot, s);
        }
    }
    tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (tp) {
        setDrawTPage(tp, 0, 1, texTiles.tpage);
        addPrim(ot, tp);
    }
}

/* Kamera folgt dem Helden, bleibt aber innerhalb der Karte */
static void camera(int *cx, int *cy)
{
    int x = PX(hx) + 8 - GFX_SCREEN_W / 2;
    int y = PX(hy) + 8 - GFX_SCREEN_H / 2;
    int maxX = mapW * 16 - GFX_SCREEN_W;
    int maxY = mapH * 16 - GFX_SCREEN_H;
    *cx = x < 0 ? 0 : x > maxX ? maxX : x;
    *cy = y < 0 ? 0 : y > maxY ? maxY : y;
}

/* ---- Dialoge ------------------------------------------------------------------------------- */
enum { ACT_NONE, ACT_QUEST, ACT_KEY, ACT_GATE, ACT_WIN };

#define DLG_Y_BOTTOM 168     /* Textfeld unten ...                                    */
#define DLG_Y_TOP    24      /* ... oder oben, wenn der Held unten im Bild steht      */

static const char *dlgPages[3];
static int  dlgCount, dlgPage, dlgShown, dlgAction, dlgTop;
static char dlgBuf[96];      /* fuer Texte mit Zahlen (sprintf) */

/* Bis zu drei Seiten Text; action wird ausgefuehrt, wenn die letzte Seite weggedrueckt ist */
static void say(int action, const char *p0, const char *p1, const char *p2)
{
    int camX, camY;
    camera(&camX, &camY);
    dlgTop = PX(hy) - camY > 112;    /* Textfeld soll den Helden nicht verdecken */
    dlgPages[0] = p0;
    dlgPages[1] = p1;
    dlgPages[2] = p2;
    dlgCount  = p2 ? 3 : p1 ? 2 : 1;
    dlgPage   = 0;
    dlgShown  = 0;
    dlgAction = action;
    state = STATE_DIALOG;
}

static void dialog_action(int action)
{
    switch (action) {
    case ACT_QUEST:
        game.flags |= FLAG_QUEST;
        break;
    case ACT_KEY:
        game.flags |= FLAG_KEY;
        break;
    case ACT_GATE:
        game.flags |= FLAG_GATE;
        map[GATE_Y][GATE_X] = T_PATH;
        sfx(&sndGate);
        break;
    case ACT_WIN:
        state = STATE_END;
        sfx(&sndCollect);
        break;
    }
}

static void dialog_update(void)
{
    const char *text = dlgPages[dlgPage];
    int len = 0;
    while (text[len]) len++;

    if (dlgShown < len) {                      /* ein Zeichen pro Bild: Schreibmaschine */
        dlgShown++;
        if ((dlgShown & 3) == 1 && text[dlgShown - 1] > ' ') sound_fx(&sndMove, 0x1200);
    }
    if (pad_pressed(0, PADRdown | PADRright)) {
        if (dlgShown < len) {
            dlgShown = len;                    /* sofort ganze Seite zeigen */
        } else if (++dlgPage < dlgCount) {
            dlgShown = 0;
        } else {
            state = STATE_GAME;
            itemShow = -1;
            dialog_action(dlgAction);
        }
    }
}

static void dialog_draw(void)
{
    static char shown[160];
    const char *text = dlgPages[dlgPage];
    int y = dlgTop ? DLG_Y_TOP : DLG_Y_BOTTOM;
    int i, n = 0;

    for (i = 0; i < dlgShown && n < (int)sizeof shown - 2; i++) {
        shown[n++] = text[i];
        if (text[i] == '\n') shown[n++] = '\n';     /* Leerzeile dazwischen: besser lesbar */
    }
    shown[n] = 0;
    FntPrint(dlgStream[dlgTop], "%s", shown);
    if (!text[dlgShown] && (gfx_frame_count() & 16)) gfx_rect(290, y + 48, 6, 4, 240, 220, 160, Z_DIALOG - 1);
    gfx_rect(18, y + 2, 284, 56, 24, 28, 64, Z_DIALOG);
    gfx_rect(16, y, 288, 60, 240, 220, 160, Z_DIALOG + 1);     /* Rahmen: liegt dahinter */
}

/* ---- Gespraeche: was wer sagt, haengt von den Story-Flags ab -------------------------------- */
static void talk(Entity *e)
{
    int n = crystals();

    switch (e->id) {
    case NPC_ELDER:
        if (n == 3) {
            say(ACT_WIN, "ELDER: THE THREE CRYSTALS!\nTHE VALLEY IS SAVED.",
                         "THANK YOU, YOUNG HERO.\nWE WILL NEVER FORGET\nWHAT YOU DID FOR US.", 0);
        } else if (!(game.flags & FLAG_QUEST)) {
            say(ACT_QUEST, "ELDER: AH, THERE YOU ARE!\nSLIMES HAVE STOLEN OUR\nTHREE MAGIC CRYSTALS.",
                           "WITHOUT THEM THE VALLEY\nWILL WITHER. PLEASE BRING\nTHEM BACK TO ME.",
                           "THE OLD MINER KNOWS THE WAY\nINTO THE MINE. AND DO NOT\nFORGET YOUR SWORD (X)!");
        } else {
            sprintf(dlgBuf, "ELDER: YOU HAVE FOUND %d OF\nTHE THREE CRYSTALS.\nKEEP GOING!", n);
            say(ACT_NONE, dlgBuf, 0, 0);
        }
        break;
    case NPC_MIRA:
        say(ACT_NONE, "MIRA: SLIMES LIVE IN THE\nFOREST EAST OF THE RIVER.",
                      "HIT THEM WITH YOUR SWORD.\nSOMETIMES THEY DROP HEARTS.", 0);
        break;
    case NPC_PIP:
        say(ACT_NONE, "PIP: I SAW SOMETHING SHINY\nIN THE GARDEN! THE WAY IN\nIS ON THE NORTH SIDE.", 0, 0);
        break;
    case NPC_MINER:
        if (!(game.flags & FLAG_QUEST)) {
            say(ACT_NONE, "MINER: THE OLD MINE IS FULL\nOF SLIMES. TALK TO THE\nELDER FIRST.", 0, 0);
        } else if (!(game.flags & FLAG_KEY)) {
            itemShow = SPR_KEY;
            sfx(&sndCollect);
            say(ACT_KEY, "MINER: THE ELDER SENT YOU?\nTHEN TAKE MY KEY. IT OPENS\nTHE GATE TO THE MINE.", 0, 0);
        } else {
            say(ACT_NONE, "MINER: BE CAREFUL DOWN\nTHERE, KID!", 0, 0);
        }
        break;
    }
}

static void open_chest(Entity *e)
{
    static const char *const names[3] = { "RED", "GREEN", "BLUE" };
    if (game.chests & (1 << e->id)) {
        say(ACT_NONE, "THE CHEST IS EMPTY.", 0, 0);
        return;
    }
    game.chests |= 1 << e->id;
    itemShow = SPR_CRYSTAL + e->id;
    sfx(&sndOpen);
    sprintf(dlgBuf, "YOU FOUND THE %s CRYSTAL!\n(%d OF 3)", names[e->id], crystals());
    say(ACT_NONE, dlgBuf, 0, 0);
}

/* X gedrueckt: steht vor dem Helden jemand oder etwas zum Benutzen? (1 = ja) */
static int interact(void)
{
    int px = PX(hx) + 8 + dirX[hdir] * 13;     /* Punkt vor den Fuessen */
    int py = PX(hy) + 12 + dirY[hdir] * 13;
    int i, bx, by, bw, bh;

    for (i = 0; i < MAX_ENTS; i++) {
        Entity *e = &ents[i];
        if (e->type != E_NPC && e->type != E_CHEST) continue;
        ent_box(e, &bx, &by, &bw, &bh);
        if (!overlap(px - 5, py - 5, 10, 10, bx, by, bw, bh)) continue;
        if (e->type == E_NPC) {
            e->dir = hdir ^ 1;                 /* zum Helden drehen (unten<->oben, links<->rechts) */
            talk(e);
        } else {
            open_chest(e);
        }
        return 1;
    }
    switch (tile_at(px >> 4, py >> 4)) {
    case T_SIGN:
        say(ACT_NONE, "NORTH: THE OLD MINE\nEAST:  THE FOREST\nWEST:  THE VILLAGE", 0, 0);
        return 1;
    case T_DOOR:
        say(ACT_NONE, "THE DOOR IS LOCKED.", 0, 0);
        return 1;
    case T_WELL:
        say(ACT_NONE, "A DEEP OLD WELL. YOU HEAR\nWATER FAR BELOW.", 0, 0);
        return 1;
    case T_GATE:
        if (game.flags & FLAG_KEY) say(ACT_GATE, "YOU UNLOCK THE GATE\nWITH THE MINER'S KEY.", 0, 0);
        else                       say(ACT_NONE, "THE GATE IS LOCKED.", 0, 0);
        return 1;
    }
    return 0;
}

/* ---- Held ---------------------------------------------------------------------------------- */
static void hero_place(int tx, int ty, int dir)
{
    hx = FX(tx * 16);
    hy = FX(ty * 16 - 4);
    hdir = dir;
    hattack = hhurt = hknock = 0;
}

static void hero_damage(int fromX, int fromY)    /* Mitte des Angreifers in Pixeln */
{
    int cx = PX(hx) + 8, cy = PX(hy) + 10;
    if (hhurt) return;
    hhurt  = 60;                                 /* eine Sekunde unverwundbar */
    hknock = 10;
    hkx = sign(cx - fromX) * 40;
    hky = sign(cy - fromY) * 40;
    if (--game.hearts <= 0) {
        game.hearts = 0;
        hhurt = 0;                               /* nicht blinkend stehen bleiben */
        sfx(&sndGameOver);
        music_volume(0x1000);
        state = STATE_GAMEOVER;
    } else {
        sfx(&sndHurt);
    }
}

/* in die Laufrichtung bewegen; blockiert eine Ecke knapp, schiebt die Ecken-Hilfe seitlich */
static void hero_move(int dx, int dy)
{
    int ox = hx, oy = hy, s;
    move_box(&hx, &hy, dx, dy, HERO_BX, HERO_BY, HERO_BW, HERO_BH, -1);
    if (dy && !dx && hy == oy) {
        for (s = 1; s <= 6; s++) {
            if (!blocked(PX(hx) + HERO_BX + s, PX(hy + dy) + HERO_BY, HERO_BW, HERO_BH, -1)) { hx += 16; break; }
            if (!blocked(PX(hx) + HERO_BX - s, PX(hy + dy) + HERO_BY, HERO_BW, HERO_BH, -1)) { hx -= 16; break; }
        }
    }
    if (dx && !dy && hx == ox) {
        for (s = 1; s <= 6; s++) {
            if (!blocked(PX(hx + dx) + HERO_BX, PX(hy) + HERO_BY + s, HERO_BW, HERO_BH, -1)) { hy += 16; break; }
            if (!blocked(PX(hx + dx) + HERO_BX, PX(hy) + HERO_BY - s, HERO_BW, HERO_BH, -1)) { hy -= 16; break; }
        }
    }
}

static void sword_box(int *x, int *y, int *w, int *h)
{
    int px = PX(hx), py = PX(hy);
    switch (hdir) {
    case DIR_DOWN:  *x = px + 2;  *y = py + 12; *w = 12; *h = 14; break;
    case DIR_UP:    *x = px + 2;  *y = py - 10; *w = 12; *h = 14; break;
    case DIR_LEFT:  *x = px - 10; *y = py + 4;  *w = 14; *h = 12; break;
    default:        *x = px + 12; *y = py + 4;  *w = 14; *h = 12; break;
    }
}

static void warp_check(void);

static void hero_update(void)
{
    int dx = 0, dy = 0, speed = 24;              /* 24/16 = 1,5 Pixel pro Bild */
    int i, bx, by, bw, bh, sx, sy, sw, sh;

    if (hhurt) hhurt--;
    if (hknock > 0) {                            /* Rueckstoss nach einem Treffer */
        hknock--;
        move_box(&hx, &hy, hkx, hky, HERO_BX, HERO_BY, HERO_BW, HERO_BH, -1);
    } else if (hattack > 0) {
        hattack--;
    } else {
        if (pad_held(0, PADLleft))  dx = -1;
        if (pad_held(0, PADLright)) dx = 1;
        if (pad_held(0, PADLup))    dy = -1;
        if (pad_held(0, PADLdown))  dy = 1;
        if (dx || dy) {
            /* Blickrichtung: beim Schraeglaufen die bisherige behalten, wenn sie passt */
            if (!(dx && dirX[hdir] == dx) && !(dy && dirY[hdir] == dy)) {
                hdir = dx < 0 ? DIR_LEFT : dx > 0 ? DIR_RIGHT : dy < 0 ? DIR_UP : DIR_DOWN;
            }
            hero_move(dx * speed, dy * speed);
            hwalk++;
        } else {
            hwalk = 0;
        }
        if (pad_pressed(0, PADRdown) && !interact()) {
            hattack = 14;
            sfx(&sndSword);
        }
    }

    /* Schwert trifft Schleime (nur in der Mitte des Schlags) */
    if (hattack >= 3 && hattack <= 11) {
        sword_box(&sx, &sy, &sw, &sh);
        for (i = 0; i < MAX_ENTS; i++) {
            Entity *e = &ents[i];
            if (e->type != E_SLIME || e->hurt) continue;
            ent_box(e, &bx, &by, &bw, &bh);
            if (!overlap(sx, sy, sw, sh, bx, by, bw, bh)) continue;
            e->hurt = 20;
            e->vx = dirX[hdir] * 40;
            e->vy = dirY[hdir] * 40;
            if (--e->hp <= 0) {
                e->type = E_POOF;
                e->timer = 16;
                sfx(&sndPoof);
                if (rnd(3) == 0) spawn(E_HEART, 0, PX(e->x), PX(e->y));
            } else {
                sfx(&sndHit);
            }
        }
    }

    /* Beruehrungen: Schleime tun weh, Herzen heilen */
    for (i = 0; i < MAX_ENTS && state == STATE_GAME; i++) {
        Entity *e = &ents[i];
        if (e->type != E_SLIME && e->type != E_HEART) continue;
        ent_box(e, &bx, &by, &bw, &bh);
        if (!overlap(PX(hx) + 3, PX(hy) + 4, 10, 12, bx, by, bw, bh)) continue;
        if (e->type == E_HEART) {
            if (game.hearts < MAX_HEARTS) game.hearts++;
            e->type = E_NONE;
            sfx(&sndCollect);
        } else if (e->hurt < 10) {
            hero_damage(bx + bw / 2, by + bh / 2);
        }
    }
    if (state == STATE_GAME) warp_check();
}

static void hero_draw(int camX, int camY)
{
    static const u_char walkFrames[4] = { 0, 1, 0, 2 };
    static const short swordX[4] = { 1, -1, -11, 11 };
    static const short swordY[4] = { 11, -11, 3, 3 };
    int sx = PX(hx) - camX, sy = PX(hy) - camY, z = entity_z(sy);
    int frame = hattack ? 3 : walkFrames[(hwalk >> 3) & 3];

    if (hhurt & 4) return;                       /* blinken, solange unverwundbar */
    draw_cell(SPR_HERO + (hdir >> 1) * 8 + (hdir & 1) * 4 + frame, sx, sy, z);
    if (hattack) draw_cell(SPR_SWORD + hdir, sx + swordX[hdir], sy + swordY[hdir], hdir == DIR_UP ? z + 1 : z - 1);
    if (itemShow >= 0) draw_cell(itemShow, sx, sy - 15, z - 1);
}

/* ---- Gegner und Gegenstaende ---------------------------------------------------------------- */
static void slime_update(Entity *e, int self)
{
    int dx, dy;

    if (e->hurt) e->hurt--;
    if (e->hurt > 10) {                          /* zurueckgestossen */
        move_box(&e->x, &e->y, e->vx, e->vy, 2, 7, 12, 9, self);
        return;
    }
    dx = PX(hx) - PX(e->x);
    dy = PX(hy) - PX(e->y);
    if (dx * dx + dy * dy < 72 * 72) {           /* Held in der Naehe: verfolgen */
        e->vx = sign(dx) * 9;
        e->vy = sign(dy) * 9;
    } else if (--e->timer <= 0) {                /* sonst ab und zu eine neue Richtung */
        int d = rnd(6);
        e->vx = d < 4 ? dirX[d] * 8 : 0;          /* 4 Richtungen oder ausruhen */
        e->vy = d < 4 ? dirY[d] * 8 : 0;
        e->timer = 40 + rnd(80);
    }
    move_box(&e->x, &e->y, e->vx, e->vy, 2, 7, 12, 9, self);
}

static void ents_update(void)
{
    int i;
    for (i = 0; i < MAX_ENTS; i++) {
        Entity *e = &ents[i];
        switch (e->type) {
        case E_SLIME:
            slime_update(e, i);
            break;
        case E_POOF:
            if (--e->timer <= 0) e->type = E_NONE;
            break;
        case E_HEART:
            if (--e->timer <= 0) e->type = E_NONE;
            break;
        }
    }
}

static void ents_draw(int camX, int camY)
{
    int i;
    for (i = 0; i < MAX_ENTS; i++) {
        const Entity *e = &ents[i];
        int sx = PX(e->x) - camX, sy = PX(e->y) - camY, z;
        if (e->type == E_NONE || sx < -16 || sy < -16 || sx > GFX_SCREEN_W || sy > GFX_SCREEN_H) continue;
        z = entity_z(sy);
        switch (e->type) {
        case E_NPC:
            draw_cell(SPR_VILLAGER + (e->id >> 1) * 8 + (e->id & 1) * 4 + e->dir, sx, sy, z);
            break;
        case E_CHEST:
            draw_cell(game.chests & (1 << e->id) ? SPR_CHEST_OPEN : SPR_CHEST, sx, sy, z);
            break;
        case E_SLIME:
            draw_cell(e->hurt & 2 ? SPR_SLIME_HURT : SPR_SLIME + (((gfx_frame_count() + i * 7) >> 4) & 1), sx, sy, z);
            break;
        case E_HEART:
            if (e->timer > 120 || (e->timer & 4)) draw_cell(SPR_HEART, sx, sy - ((gfx_frame_count() >> 3) & 1), z);
            break;
        case E_POOF:
            draw_cell(SPR_POOF, sx, sy - (16 - e->timer) / 2, z);
            break;
        }
    }
}

/* ---- Kartenwechsel mit Abblende ------------------------------------------------------------ */
#define FADE_STEPS 15
static int fadeStep, fadeDir, fadeWarp;

static void warp_check(void)
{
    int tx = (PX(hx) + 8) >> 4, ty = (PX(hy) + 13) >> 4, i;
    for (i = 0; i < WARPS; i++) {
        if (warps[i].map == game.map && warps[i].tx == tx && warps[i].ty == ty) {
            fadeWarp = i;
            fadeDir  = 1;
            fadeStep = 0;
            state = STATE_FADE;
            return;
        }
    }
}

static void fade_update(void)
{
    fadeStep += fadeDir;
    if (fadeDir > 0 && fadeStep >= FADE_STEPS) {     /* ganz dunkel: Karte tauschen */
        const Warp *w = &warps[fadeWarp];
        map_load(w->toMap);
        hero_place(w->toX, w->toY, w->dir);
        fadeDir = -1;
    } else if (fadeDir < 0 && fadeStep <= 0) {
        state = STATE_GAME;
    }
}

/* Abdunkeln: jede halbtransparente schwarze Flaeche halbiert die Helligkeit */
static void fade_draw(int step)
{
    int i, level = step / 3;
    if (level >= 5) gfx_rect(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_FADE);
    else for (i = 0; i < level; i++) gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_FADE);
}

/* ---- Anzeige: Herzen, Kristalle, Schluessel ------------------------------------------------- */
static void hud_draw(void)
{
    int i;
    for (i = 0; i < MAX_HEARTS; i++) draw_cell(i < game.hearts ? SPR_HEART : SPR_HEART_EMPTY, 6 + i * 13, 4, Z_HUD);
    for (i = 0; i < 3; i++) {
        if (game.chests & (1 << i)) draw_cell(SPR_CRYSTAL + i, 260 + i * 18, 4, Z_HUD);
        else draw_cell_tint(SPR_CRYSTAL + i, 260 + i * 18, 4, 30, 30, 40, Z_HUD);   /* dunkel = fehlt */
    }
    if ((game.flags & FLAG_KEY) && !(game.flags & FLAG_GATE)) draw_cell(SPR_KEY, 238, 4, Z_HUD);
}

/* die Spielwelt (Karte, Figuren, Held, Anzeige) zeichnen */
static void world_draw(void)
{
    int camX, camY;
    camera(&camX, &camY);
    map_draw(camX, camY);
    ents_draw(camX, camY);
    hero_draw(camX, camY);
    hud_draw();
}

/* ---- Spielstand ------------------------------------------------------------------------------ */
static void new_game(void)
{
    game.flags  = 0;
    game.chests = 0;
    game.hearts = MAX_HEARTS;
    map_load(MAP_VALLEY);
    hero_place(START_X, START_Y, DIR_DOWN);
    state = STATE_GAME;
}

static void save_game(void)
{
    int r;
    game.x   = PX(hx);
    game.y   = PX(hy);
    game.dir = hdir;
    message_now("SAVING...");
    r = card_save(CARD_SLOT1, &saveFile, &game, sizeof game);
    message(r == CARD_OK ? "SAVED" : card_message(r));
}

static int load_game(void)
{
    SaveData d;
    int r;
    message_now("LOADING...");
    r = card_load(CARD_SLOT1, &saveFile, &d, sizeof d);
    if (r != CARD_OK) {
        message(r == CARD_NOT_FOUND ? "NO SAVE DATA" : card_message(r));
        return 0;
    }
    game = d;
    if (game.map > MAP_MINE) game.map = MAP_VALLEY;
    if (game.hearts < 1 || game.hearts > MAX_HEARTS) game.hearts = MAX_HEARTS;
    map_load(game.map);
    hx = FX(game.x);
    hy = FX(game.y);
    hdir = game.dir & 3;
    hattack = hhurt = hknock = 0;
    message("GAME LOADED");
    return 1;
}

/* ---- Titelbild: die Karte zieht langsam vorbei ----------------------------------------------- */
static void title_draw(void)
{
    int f = gfx_frame_count();
    int camX = 160 + (isin(f * 3) * 150 >> 12);
    int camY = 120 + (icos(f * 2) * 110 >> 12);
    map_draw(camX, camY);
    gfx_rect_alpha(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, 0, 0, 0, Z_DIALOG + 2);
    gfx_rect_alpha(56, 44, 208, 36, 0, 0, 40, Z_DIALOG);
    draw_cell(SPR_CRYSTAL + 0, 66, 54, Z_DIALOG - 1);
    draw_cell(SPR_CRYSTAL + 2, 238, 54, Z_DIALOG - 1);
    FntPrint(titleStream, "THE THREE CRYSTALS");
}

int main(void)
{
    int i, choice;

    gfx_init(0);                         /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(0, 0, 0);
    pad_init();
    for (i = 0; i < TILE_DEFS; i++) solidTile[tileDefs[i].tile] = tileDefs[i].solid;

    gfx_load_tim(ASSET_TILES, &texTiles);
    gfx_load_tim(ASSET_SPRITES, &texSprites);

    sound_init();
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_SWORD, &sndSword);
    sound_load_vag((u_char *)ASSET_HIT, &sndHit);
    sound_load_vag((u_char *)ASSET_HURT, &sndHurt);
    sound_load_vag((u_char *)ASSET_OPEN, &sndOpen);
    sound_load_vag((u_char *)ASSET_COLLECT, &sndCollect);
    sound_load_vag((u_char *)ASSET_POOF, &sndPoof);
    sound_load_vag((u_char *)ASSET_GATE, &sndGate);
    sound_load_vag((u_char *)ASSET_GAMEOVER, &sndGameOver);
    music_init();
    music_play(&song, 1);

    card_init();
    titleStream = gfx_text_open(88, 58, 144, 8);
    msgStream   = gfx_text_open(16, 222, 288, 8);
    dlgStream[0] = gfx_text_open(28, DLG_Y_BOTTOM + 10, 264, 40);
    dlgStream[1] = gfx_text_open(28, DLG_Y_TOP + 10, 264, 40);
    menu_init(&titleMenu, "MAIN MENU", titleItems, 3, 112, 108, 96);
    menu_init(&pauseMenu, "PAUSE", pauseItems, 3, 96,  80,  128);
    map_load(MAP_VALLEY);                /* Hintergrund fuer das Titelbild */

    while (1) {
        pad_update();

        switch (state) {
        case STATE_TITLE:
            choice = menu_update(&titleMenu);
            if (titleMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0) new_game();
            if (choice == 1 && load_game()) state = STATE_GAME;
            if (choice == 2) state = STATE_CREDITS;
            if (state == STATE_TITLE) {
                menu_draw(&titleMenu);
                title_draw();
            }
            break;

        case STATE_CREDITS:
            FntPrint(gfx_text_debug(), "\n\n\n\n     THE THREE CRYSTALS\n\n");
            FntPrint(gfx_text_debug(), "   MADE WITH PS1 IDE\n\n");
            FntPrint(gfx_text_debug(), "   CHANGE ME IN src/main.c\n\n\n");
            FntPrint(gfx_text_debug(), "   PRESS ANY BUTTON\n");
            if (pad_pressed(0, PADRdown | PADRright | PADRup | PADRleft | PADstart)) {
                sfx(&sndSelect);
                state = STATE_TITLE;
            }
            title_draw();
            break;

        case STATE_GAME:
            if (pad_pressed(0, PADstart)) {
                sfx(&sndSelect);
                pauseMenu.cursor = 0;
                music_volume(0x1000);        /* Musik in der Pause leiser */
                state = STATE_PAUSE;
            } else {
                hero_update();
                ents_update();
            }
            world_draw();
            break;

        case STATE_DIALOG:
            dialog_update();
            if (state == STATE_DIALOG) dialog_draw();   /* nach der letzten Seite nicht mehr */
            world_draw();
            break;

        case STATE_FADE:
            fade_update();
            world_draw();
            fade_draw(fadeStep);
            break;

        case STATE_PAUSE:
            choice = menu_update(&pauseMenu);
            if (pauseMenu.moved) sfx(&sndMove);
            if (choice >= 0) sfx(&sndSelect);
            if (choice == 0 || choice == MENU_BACK) { music_volume(0x3fff); state = STATE_GAME; }
            if (choice == 1) save_game();
            if (choice == 2) { music_volume(0x3fff); titleMenu.cursor = 0; map_load(MAP_VALLEY); state = STATE_TITLE; }
            menu_draw(&pauseMenu);
            world_draw();
            fade_draw(3);                    /* Spielwelt abgedunkelt */
            break;

        case STATE_GAMEOVER:
            FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n            GAME OVER\n\n");
            FntPrint(gfx_text_debug(), "       PRESS X TO TRY AGAIN\n");
            world_draw();
            fade_draw(6);
            if (pad_pressed(0, PADRdown | PADstart)) {   /* Fortschritt bleibt, Leben voll */
                sfx(&sndSelect);
                music_volume(0x3fff);
                game.hearts = MAX_HEARTS;
                map_load(MAP_VALLEY);
                hero_place(START_X, START_Y, DIR_DOWN);
                state = STATE_GAME;
            }
            break;

        case STATE_END:
            FntPrint(gfx_text_debug(), "\n\n\n\n        THE VALLEY IS SAVED!\n\n\n\n\n\n\n\n\n\n");
            FntPrint(gfx_text_debug(), "       THANK YOU FOR PLAYING\n\n");
            FntPrint(gfx_text_debug(), "         MADE WITH PS1 IDE\n");
            /* z = 0: vor der Abdunkelung (Z_FADE) */
            for (i = 0; i < 3; i++) draw_cell(SPR_CRYSTAL + i, 128 + i * 24, 72 - (((gfx_frame_count() >> 3) + i) & 1) * 2, 0);
            draw_cell(SPR_HERO, 152, 96, 0);
            world_draw();
            fade_draw(9);
            if (pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                titleMenu.cursor = 0;
                map_load(MAP_VALLEY);
                state = STATE_TITLE;
            }
            break;
        }

        if (msgTimer > 0) {
            msgTimer--;
            FntPrint(msgStream, "%s", msgText);
        }
        music_update();                      /* Ende des Stuecks erkennen, von vorn beginnen */
        gfx_frame_end();
    }
    return 0;
}
