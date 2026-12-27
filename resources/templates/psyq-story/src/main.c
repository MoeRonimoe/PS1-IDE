/*
 * LEUCHTFEUER - eine Bildergeschichte auf zwei CDs (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Mira huetet den alten Leuchtturm an der Kueste. In einer stuermischen Nacht zeigt ihr Licht
 * einem kleinen Boot den Weg an den Felsen vorbei.
 *
 * Zeigt, wie ein Spiel auf mehreren CDs aufgebaut ist:
 *   - Projekteinstellung "Anzahl CDs" = 2: die IDE baut zwei CD-Images (..._cd1, ..._cd2) und
 *     eine Liste fuer Emulatoren (.m3u). Jedes Asset hat die Einstellung "Auf CD": die Bilder
 *     und die Musik von Kapitel 1 liegen nur auf CD 1, die von Kapitel 2 nur auf CD 2. Das
 *     Programm, das Titelbild und die Titelmusik liegen auf beiden CDs
 *   - welche CD liegt im Laufwerk? Jede CD hat einen eigenen Namen (DISC_VOLUME und "_1", "_2").
 *     disc_number() fragt das beim Start (mit CD 2 gestartet: das Menue steht auf Kapitel 2),
 *     disc_poll() jedes Bild auf dem Bildschirm "Bitte CD 2 einlegen" (wartet nie und meldet
 *     auch Deckel offen oder eine fremde CD)
 *   - nach dem Wechsel findet disc_load die Dateien der neuen CD (ps1lib liest dann das
 *     Verzeichnis der CD neu, CdSearchFile allein wuerde noch die alte CD sehen)
 *   - Bilder von der CD laden (disc_load + gfx_load_tim) und den VRAM wiederverwenden: die drei
 *     Bilder eines Kapitels liegen an denselben drei Stellen wie die des anderen Kapitels
 *   - das Laufwerk kann nur eins: Musik streamen ODER Dateien lesen. Deshalb Musik anhalten,
 *     das ganze Kapitel laden, dann die Musik des Kapitels starten
 *   - Effekte ueber den Bildern: Lichtkegel des Leuchtturms (additive Dreiecke), funkelnde
 *     Sterne, Regen, Blitz mit Donner, Glitzern auf dem Wasser, Moewen
 *
 * Im Emulator der IDE wechselst du die CD ueber Build > CD wechseln (oder die CD-Auswahl in der
 * Werkzeugleiste). Bilder: tools/gen-assets/story-art.js (schreibt auch scenes.h),
 * Musik und Sounds: tools/gen-assets/story-music.js.
 *
 * Steuerung: X oder rechts = weiter, Kreis oder links = zurueck, START = zum Titel.
 */
#include <sys/types.h>
#include <stdio.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/disc.h"
#include "assets.h"
#include "scenes.h"

/* ---- Auf welcher CD liegt was? ---------------------------------------------------------------
 * Bei mehreren CDs schreibt die IDE zu jeder Datei ein Makro DISC_<NAME>_CD in assets.h
 * (0 = auf jeder CD). Mit "Anzahl CDs" = 1 liegt alles auf CD 1. */
#if DISC_COUNT > 1
#define CHAPTER1_CD DISC_PAGE1_CD
#define CHAPTER2_CD DISC_PAGE4_CD
#else
#define CHAPTER1_CD 1
#define CHAPTER2_CD 1
#endif

/* ---- Bildschirm --------------------------------------------------------------------------------- */
#define PIC_X     32           /* Bild auf den Seiten der Geschichte (256 x 144) */
#define PIC_Y     28
#define COVER_X   32           /* Titelbild                                      */
#define COVER_Y   12
#define CD_X      136          /* das CD-Symbol (48 x 48)                        */

/* Ebenen der Ordering Table (kleiner = weiter vorn; was zuletzt in eine Ebene kommt, laeuft zuerst) */
#define Z_UI      2
#define Z_FX      6            /* additive Effekte ueber dem Bild */
#define Z_BIRDS   7
#define Z_PIC     10
#define Z_FRAME   12

/* ---- Die Seiten der Geschichte -------------------------------------------------------------------- */
#define FX_BEAM     1          /* drehender Lichtkegel des Leuchtturms         */
#define FX_STARS    2          /* funkelnde Sterne                             */
#define FX_LANTERN  4          /* flackernde Laterne des Boots                 */
#define FX_RAIN     8          /* Regen                                        */
#define FX_FLASH    16         /* Blitz und Donner                             */
#define FX_GLITTER  32         /* Glitzern in der Spiegelung von Sonne/Mond    */
#define FX_GULLS    64         /* fliegende Moewen                             */
#define FX_SPOT     128        /* Lichtkegel fest auf das Boot gerichtet       */

typedef struct {
    const char *file;          /* Datei auf der CD (Makro aus assets.h)        */
    int         fx;            /* FX_...                                       */
    short       lampX, lampY;  /* Lampe des Leuchtturms im Bild (scenes.h)     */
    short       boatX, boatY;  /* Laterne des Boots                            */
    short       horizon, reflX;
    const char *text[3];       /* Bildunterschrift, je hoechstens 32 Zeichen    */
} Page;

static const Page coverPage = {
    DISC_COVER, FX_BEAM | FX_STARS, COVER_LAMP_X, COVER_LAMP_Y, -1, -1, COVER_HORIZON, COVER_REFL_X, { 0, 0, 0 }
};

static const Page pages[6] = {
    /* Kapitel 1 (CD 1) */
    { DISC_PAGE1, FX_GLITTER, PAGE1_LAMP_X, PAGE1_LAMP_Y, -1, -1, PAGE1_HORIZON, PAGE1_REFL_X,
      { "JEDEN ABEND STEIGT MIRA DIE 108", "STUFEN IHRES LEUCHTTURMS HINAUF,", "WAEHREND DIE SONNE VERSINKT." } },
    { DISC_PAGE2, FX_BEAM | FX_STARS, PAGE2_LAMP_X, PAGE2_LAMP_Y, -1, -1, PAGE2_HORIZON, PAGE2_REFL_X,
      { "OBEN ZUENDET SIE DAS FEUER AN.", "SEIN LICHT DREHT SICH UND REICHT", "WEIT HINAUS AUFS DUNKLE MEER." } },
    { DISC_PAGE3, FX_BEAM | FX_STARS | FX_LANTERN, PAGE3_LAMP_X, PAGE3_LAMP_Y, PAGE3_BOAT_X, PAGE3_BOAT_Y, PAGE3_HORIZON, -1,
      { "DA SIEHT MIRA EIN KLEINES BOOT", "AM HORIZONT. UND VON WESTEN HER", "ZIEHEN SCHWERE WOLKEN AUF." } },
    /* Kapitel 2 (CD 2) */
    { DISC_PAGE4, FX_BEAM | FX_RAIN | FX_FLASH | FX_LANTERN, PAGE4_LAMP_X, PAGE4_LAMP_Y, PAGE4_BOAT_X, PAGE4_BOAT_Y, PAGE4_HORIZON, -1,
      { "DER STURM IST DA. DIE WELLEN", "WERFEN DAS BOOT HIN UND HER.", "ES TREIBT AUF DIE FELSEN ZU." } },
    { DISC_PAGE5, FX_SPOT | FX_RAIN | FX_LANTERN, PAGE5_LAMP_X, PAGE5_LAMP_Y, PAGE5_BOAT_X, PAGE5_BOAT_Y, PAGE5_HORIZON, -1,
      { "MIRA RICHTET DAS LICHT AUF DAS", "BOOT. ES ZEIGT DEN WEG DURCH", "DIE LUECKE ZWISCHEN DEN FELSEN." } },
    { DISC_PAGE6, FX_GLITTER | FX_GULLS, PAGE6_LAMP_X, PAGE6_LAMP_Y, -1, -1, PAGE6_HORIZON, PAGE6_REFL_X,
      { "AM MORGEN LIEGT DAS BOOT SICHER", "IM HAFEN. DAS FEUER HAT DIE", "GANZE NACHT GEWACHT." } },
};

static const XaTrack musicTitle = XATRACK_TITEL;      /* auf jeder CD */
static const XaTrack musicChapter1 = XATRACK_KAPITEL1; /* nur auf CD 1 */
static const XaTrack musicChapter2 = XATRACK_KAPITEL2; /* nur auf CD 2 */

typedef struct {
    const char    *name;
    const XaTrack *music;
    int            first;      /* erste Seite in pages[] */
    int            cd;         /* auf dieser CD liegt das Kapitel */
} Chapter;

static const Chapter chapters[2] = {
    { "KAPITEL 1: DAS LICHT", &musicChapter1, 0, CHAPTER1_CD },
    { "KAPITEL 2: DER STURM", &musicChapter2, 3, CHAPTER2_CD },
};

/* ---- Zustand ------------------------------------------------------------------------------------- */
enum { S_TITLE, S_INFO, S_SWAP, S_LOAD, S_PAGE, S_END };
#define TO_END    (-1)         /* Ziel nach dem Ausblenden: Kapitelende */
#define TO_TITLE  (-2)         /*                           Titel      */

static GfxTexture texLogo, texCd, texCover, texPage[3];
static int        coverOk, pageOk[3];
static SoundSample sndPage, sndThunder;
/* eine TIM-Datei von der CD (256 x 144 mit 8 bpp: etwa 37 KB, auf ganze Sektoren aufgerundet) */
static u_long     fileBuf[DISC_BUFFER_WORDS(40 * 1024)];

static int   txtHead, txtCap, txtFoot, txtSub;
static Menu  menu;
static char  menuTitle[24];
static const MenuItem menuItems[] = {
    { "KAPITEL 1: DAS LICHT" }, { "KAPITEL 2: DER STURM" }, { "UEBER DIESES BEISPIEL" },
};

static int state, stateT;
static int disc = 1;           /* die zuletzt erkannte CD im Laufwerk        */
static int chapter, page;      /* Kapitel 0/1, Seite 0..2 im Kapitel          */
static int loaded = -1;        /* welches Kapitel gerade im VRAM liegt        */
static int bright, fade;       /* Helligkeit des Bildes 0..128, fade -1/0/+1  */
static int target;             /* wohin nach dem Ausblenden (Seite, TO_...)   */
static int shown;              /* sichtbare Zeichen der Bildunterschrift      */
static int swapWant, swapSeen, swapFound;

/* ---- Hilfen -------------------------------------------------------------------------------------- */
static unsigned long seed = 20261227;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (unsigned)n);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int str_len(const char *s)
{
    int n = 0;
    while (s && s[n]) n++;
    return n;
}

/* eine Zeile mittig in einen Textbereich mit cols Spalten; '#' wird durch die Zahl n ersetzt */
static void say(int stream, int cols, const char *s, int n)
{
    char line[48];
    int i, k = 0, pad = (cols - str_len(s)) / 2;
    for (i = 0; i < pad && k < 40; i++) line[k++] = ' ';
    for (i = 0; s[i] && k < 46; i++) line[k++] = (s[i] == '#') ? (char)('0' + n) : s[i];
    line[k] = 0;
    FntPrint(stream, "%s\n\n", line);
}

static void skip_lines(int stream, int n)
{
    while (n-- > 0) FntPrint(stream, "\n");
}

/* ---- Zeichnen: Grundbausteine ---------------------------------------------------------------------- */

/* Bild (256 breit = eine Texture Page) mit Helligkeit 0..128 (128 = Originalfarben) */
static void picture(const GfxTexture *t, int x, int y, int b, int z)
{
    SPRT *s = (SPRT *)gfx_alloc(sizeof(SPRT));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!s || !tp) return;
    setSprt(s);
    setXY0(s, x, y);
    setWH(s, t->w, t->h);
    setUV0(s, t->u, t->v);
    s->clut = t->clut;
    setRGB0(s, b, b, b);
    addPrim(gfx_ot() + z, s);
    setDrawTPage(tp, 0, 1, t->tpage);
    addPrim(gfx_ot() + z, tp);
}

/* Dreieck mit Farbverlauf (Ecke 0 in Farbe 0, Ecken 1 und 2 in Farbe 1), halbtransparent */
static void tri_g(int x0, int y0, int x1, int y1, int x2, int y2, int r0, int g0, int b0, int r1, int g1, int b1, int z)
{
    POLY_G3 *p = (POLY_G3 *)gfx_alloc(sizeof(POLY_G3));
    if (!p) return;
    setPolyG3(p);
    setSemiTrans(p, 1);
    setXY3(p, x0, y0, x1, y1, x2, y2);
    setRGB0(p, r0, g0, b0);
    setRGB1(p, r1, g1, b1);
    setRGB2(p, r1, g1, b1);
    addPrim(gfx_ot() + z, p);
}

static void tile_add(int x, int y, int w, int h, int r, int g, int b, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    if (!t) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
}

static void line_add(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int r1, int g1, int b1, int z)
{
    LINE_G2 *l = (LINE_G2 *)gfx_alloc(sizeof(LINE_G2));
    if (!l) return;
    setLineG2(l);
    setSemiTrans(l, 1);
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r0, g0, b0);
    setRGB1(l, r1, g1, b1);
    addPrim(gfx_ot() + z, l);
}

static void line_solid(int x0, int y0, int x1, int y1, int r, int g, int b, int z)
{
    LINE_F2 *l = (LINE_F2 *)gfx_alloc(sizeof(LINE_F2));
    if (!l) return;
    setLineF2(l);
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r, g, b);
    addPrim(gfx_ot() + z, l);
}

/* Mischmodus der Primitive ohne Textur einer Ebene: 0 = halb, 1 = additiv. Muss NACH ihnen in
 * dieselbe Ebene (laeuft dann zuerst). */
static void layer_mode(int z, int abr)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, abr, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

/* weiches Licht: eine Raute aus vier Dreiecken, innen hell, aussen schwarz (additiv = kein Licht) */
static void glow(int x, int y, int r, int cr, int cg, int cb)
{
    tri_g(x, y, x - r, y, x, y - r, cr, cg, cb, 0, 0, 0, Z_FX);
    tri_g(x, y, x, y - r, x + r, y, cr, cg, cb, 0, 0, 0, Z_FX);
    tri_g(x, y, x + r, y, x, y + r, cr, cg, cb, 0, 0, 0, Z_FX);
    tri_g(x, y, x, y + r, x - r, y, cr, cg, cb, 0, 0, 0, Z_FX);
}

/* Rahmen um ein Bild */
static void frame(int x, int y)
{
    gfx_rect(x - 2, y - 2, ART_W + 4, ART_H + 4, 92, 78, 66, Z_FRAME);
    gfx_rect(x - 4, y - 4, ART_W + 8, ART_H + 8, 26, 22, 28, Z_FRAME + 1);
}

/* ---- Effekte ueber den Bildern -------------------------------------------------------------------- */
#define MAX_DROPS  72
#define MAX_STARS  14
#define MAX_GLINTS 18
#define MAX_GULLS  3

static short dropX[MAX_DROPS], dropY[MAX_DROPS];
static short starX[MAX_STARS], starY[MAX_STARS], starPh[MAX_STARS];
static short glintX[MAX_GLINTS], glintY[MAX_GLINTS], glintLife[MAX_GLINTS];
static int   gullX[MAX_GULLS], gullY[MAX_GULLS], gullPh[MAX_GULLS];
static int   fxT, beamA, flashT, flashNext, thunderT, lanternI;

static void glint_spawn(const Page *pg, int i)
{
    int y = pg->horizon + 2 + rnd(ART_H - pg->horizon - 4);
    int spread = 3 + (y - pg->horizon) * 22 / (ART_H - pg->horizon);
    glintY[i] = (short)y;
    glintX[i] = (short)clampi(pg->reflX - spread + rnd(2 * spread + 1), 1, ART_W - 3);
    glintLife[i] = (short)(4 + rnd(16));
}

/* Effekte einer Seite vorbereiten */
static void fx_start(const Page *pg)
{
    int i;
    fxT = 0;
    beamA = rnd(4096);
    flashT = 0;
    flashNext = 90 + rnd(120);
    thunderT = 0;
    for (i = 0; i < MAX_DROPS; i++) {
        dropX[i] = (short)(6 + rnd(ART_W - 8));
        dropY[i] = (short)rnd(ART_H - 8);
    }
    for (i = 0; i < MAX_STARS; i++) {
        starX[i] = (short)(2 + rnd(ART_W - 4));
        starY[i] = (short)(2 + rnd(pg->horizon > 24 ? pg->horizon - 20 : 4));
        starPh[i] = (short)rnd(4096);
    }
    for (i = 0; i < MAX_GLINTS; i++) {
        glint_spawn(pg, i);
        glintLife[i] = (short)rnd(20);
    }
    for (i = 0; i < MAX_GULLS; i++) {
        gullX[i] = (40 + i * 80 + rnd(30)) << 8;
        gullY[i] = 20 + i * 11 + rnd(10);
        gullPh[i] = rnd(4096);
    }
}

/* Lichtkegel: zwei gegenueberliegende Kegel drehen sich um den Turm. Von der Seite gesehen wird
 * ein Kegel kuerzer, wenn er zum Betrachter oder von ihm weg zeigt (dann blitzt die Lampe auf). */
static void fx_beam(const Page *pg, int ox, int oy, int len, int k)
{
    int i, c, f, r, lum;
    for (i = 0; i < 2; i++) {
        int a = beamA + i * 2048;
        int l, tx, w;
        c = icos(a);
        l = (len * (c < 0 ? -c : c)) >> 12;
        if (l < 6) continue;
        tx  = clampi(pg->lampX + (c < 0 ? -l : l), 0, ART_W - 1);
        w   = 2 + l / 6;
        lum = (70 + ((isin(a) + 4096) * 50 >> 13)) * k >> 7;   /* nach vorn gedreht heller */
        tri_g(ox + pg->lampX, oy + pg->lampY, ox + tx, oy + clampi(pg->lampY - w, 0, ART_H - 1),
              ox + tx, oy + clampi(pg->lampY + w, 0, ART_H - 1), lum, lum * 7 / 8, lum * 5 / 8, 0, 0, 0, Z_FX);
        w = w * 2 + 4;                                           /* weicher Schein darum */
        tri_g(ox + pg->lampX, oy + pg->lampY, ox + tx, oy + clampi(pg->lampY - w, 0, ART_H - 1),
              ox + tx, oy + clampi(pg->lampY + w, 0, ART_H - 1), lum / 3, lum / 4, lum / 6, 0, 0, 0, Z_FX);
    }
    c   = icos(beamA);
    f   = 4096 - (c < 0 ? -c : c);                               /* 4096 = Kegel zeigt nach vorn */
    r   = 5 + (f * 12 >> 12);
    lum = (50 + (f * 80 >> 12)) * k >> 7;
    glow(ox + pg->lampX, oy + pg->lampY, r, lum, lum * 7 / 8, lum * 5 / 8);
}

/* Lichtkegel fest auf das Boot */
static void fx_spot(const Page *pg, int ox, int oy, int k)
{
    int tx = pg->boatX - 2, ty = pg->boatY + 12;
    int dx = tx - pg->lampX, dy = ty - pg->lampY;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int len = (adx > ady ? adx + ady / 2 : ady + adx / 2) + 1;
    int px = -dy * 14 / len, py = dx * 14 / len;                 /* quer zum Kegel, 14 Pixel */
    int lum = (96 + (isin(fxT * 24) * 16 >> 12)) * k >> 7;
    tri_g(ox + pg->lampX, oy + pg->lampY, ox + tx + px, oy + ty + py, ox + tx - px, oy + ty - py,
          lum, lum * 7 / 8, lum * 5 / 8, lum / 3, lum / 4, lum / 6, Z_FX);
    glow(ox + tx, oy + ty, 18, lum / 2, lum * 7 / 16, lum / 3);
    glow(ox + pg->lampX, oy + pg->lampY, 9, lum, lum * 7 / 8, lum * 5 / 8);
}

/* Effekte einer Seite fortschreiben und zeichnen; k = Helligkeit 0..128 (blendet mit dem Bild) */
static void fx_frame(const Page *pg, int ox, int oy, int k)
{
    int i;
    fxT++;
    beamA = (beamA + 22) & 4095;

    if (pg->fx & FX_STARS) {
        for (i = 0; i < MAX_STARS; i++) {
            int lum = ((isin(fxT * (18 + (i & 3) * 6) + starPh[i]) + 4096) * 110 >> 13) * k >> 7;
            if (lum > 16) tile_add(ox + starX[i], oy + starY[i], 1, 1, lum, lum, lum + 12, Z_FX);
            if (lum > 80) {
                tile_add(ox + starX[i] - 1, oy + starY[i], 3, 1, lum / 3, lum / 3, lum / 3, Z_FX);
                tile_add(ox + starX[i], oy + starY[i] - 1, 1, 3, lum / 3, lum / 3, lum / 3, Z_FX);
            }
        }
    }
    if (pg->fx & FX_BEAM) fx_beam(pg, ox, oy, pg->lampY > 30 ? 90 : 150, k);
    if (pg->fx & FX_SPOT) fx_spot(pg, ox, oy, k);
    if (pg->fx & FX_LANTERN) {
        if ((fxT & 3) == 0) lanternI = 60 + rnd(50);
        i = lanternI * k >> 7;
        glow(ox + pg->boatX, oy + pg->boatY, 6, i, i * 3 / 4, i / 3);
    }
    if (pg->fx & FX_GLITTER) {
        for (i = 0; i < MAX_GLINTS; i++) {
            int lum;
            if (--glintLife[i] <= 0) glint_spawn(pg, i);
            lum = clampi(glintLife[i] * 9, 0, 120) * k >> 7;
            tile_add(ox + glintX[i], oy + glintY[i], 2, 1, lum, lum * 85 / 100, lum * 6 / 10, Z_FX);
        }
    }
    if (pg->fx & FX_RAIN) {
        for (i = 0; i < MAX_DROPS; i++) {
            int x = dropX[i], y = dropY[i];
            int lum = (36 + (i & 7) * 4) * k >> 7;
            line_add(ox + x, oy + y, ox + x - 2, oy + y + 6, lum / 3, lum / 3, lum / 3, lum, lum, lum + 8, Z_FX);
            y += 4 + (i & 1);
            x -= 1;
            if (y > ART_H - 8) { y = rnd(8); x = 6 + rnd(ART_W - 8); }
            if (x < 4) x += ART_W - 8;
            dropX[i] = (short)x;
            dropY[i] = (short)y;
        }
    }
    if (pg->fx & FX_FLASH) {
        static const u_char flash[8] = { 120, 96, 36, 0, 80, 50, 20, 6 };
        if (flashT > 0) {
            int lum = flash[8 - flashT] * k >> 7;
            if (lum) tile_add(ox, oy, ART_W, ART_H, lum, lum, lum + 10, Z_FX);
            flashT--;
        } else if (--flashNext <= 0) {
            flashT = 8;
            flashNext = 200 + rnd(260);
            thunderT = 20 + rnd(40);                  /* der Donner kommt etwas spaeter */
        }
        if (thunderT > 0 && --thunderT == 0) sound_fx(&sndThunder, 0x3fff);
    }
    if (pg->fx & FX_GULLS) {
        for (i = 0; i < MAX_GULLS; i++) {
            int x = gullX[i] >> 8, y = gullY[i];
            int wy = isin(fxT * 170 + gullPh[i]) * 2 >> 12;
            int c = 64 * k >> 7;
            gullX[i] += 56 + i * 20;
            if (x > ART_W + 8) gullX[i] = -8 << 8;
            if (x < 5 || x > ART_W - 6) continue;
            line_solid(ox + x - 4, oy + y + wy, ox + x, oy + y, c, c * 7 / 8, c + 10, Z_BIRDS);
            line_solid(ox + x, oy + y, ox + x + 4, oy + y + wy, c, c * 7 / 8, c + 10, Z_BIRDS);
        }
    }
    layer_mode(Z_FX, 1);                                  /* alles in Z_FX: additiv */
}

/* ---- Laden von der CD ------------------------------------------------------------------------------ */

/* ein Bild von der CD in den VRAM (die Stelle im VRAM steht in der TIM-Datei) */
static int load_picture(const char *file, GfxTexture *tex)
{
    long n = disc_load(file, fileBuf, sizeof fileBuf);
    if (n <= 0) return 0;                       /* DISC_NOT_FOUND, DISC_TOO_BIG oder DISC_ERROR */
    return gfx_load_tim(fileBuf, tex) == 0;
}

/* das ganze Kapitel laden: drei Bilder, dann die Musik starten */
static void load_chapter(int c)
{
    int i;
    music_stop();                               /* das Laufwerk wird zum Lesen gebraucht */
    for (i = 0; i < 3; i++) pageOk[i] = load_picture(pages[chapters[c].first + i].file, &texPage[i]);
    loaded = c;
    music_play(chapters[c].music, 1);
}

/* ---- Wechsel zwischen den Bildschirmen -------------------------------------------------------------- */

static void set_state(int s)
{
    state = s;
    stateT = 0;
}

static void go_title(void)
{
    set_state(S_TITLE);
    bright = 0;
    fade = 1;
    fx_start(&coverPage);
    {   /* Menuetitel: welche CD im Laufwerk liegt */
        const char *t = DISC_COUNT > 1 ? "CD # IM LAUFWERK" : "INHALT";
        int i;
        for (i = 0; t[i]; i++) menuTitle[i] = (t[i] == '#') ? (char)('0' + disc) : t[i];
        menuTitle[i] = 0;
    }
    music_stop();
    music_play(&musicTitle, 1);                 /* liegt auf jeder CD */
}

/* ein Kapitel beginnen: liegt es auf einer anderen CD, erst den Wechsel-Bildschirm zeigen */
static void start_chapter(int c)
{
    chapter = c;
    if (DISC_COUNT > 1 && disc != chapters[c].cd) {
        music_stop();                           /* disc_poll braucht das Laufwerk */
        swapWant = chapters[c].cd;
        swapSeen = DISC_NONE;
        swapFound = 0;
        set_state(S_SWAP);
    } else {
        set_state(S_LOAD);
    }
}

static void show_page(int p)
{
    page = p;
    shown = 0;
    fx_start(&pages[chapters[chapter].first + p]);
}

/* ausblenden, danach weiter mit Seite t oder TO_END / TO_TITLE */
static void leave(int t)
{
    target = t;
    fade = -1;
    if (t >= 0) sound_fx(&sndPage, 0x2800);
}

static int caption_len(const Page *pg)
{
    return str_len(pg->text[0]) + str_len(pg->text[1]) + str_len(pg->text[2]);
}

static void print_caption(const Page *pg, int n)
{
    char buf[120];
    int i, k = 0, j;
    for (i = 0; i < 3 && n > 0; i++) {
        for (j = 0; pg->text[i][j] && n > 0 && k < 110; j++, n--) buf[k++] = pg->text[i][j];
        if (n > 0 && i < 2) { buf[k++] = '\n'; buf[k++] = '\n'; }
    }
    buf[k] = 0;
    FntPrint(txtCap, "%s", buf);
}

/* ---- Die Bildschirme ------------------------------------------------------------------------------- */

static void title_screen(void)
{
    int choice;
    if (fade > 0 && (bright += 4) >= 128) { bright = 128; fade = 0; }
    if (coverOk) {
        picture(&texCover, COVER_X, COVER_Y, bright, Z_PIC);
        fx_frame(&coverPage, COVER_X, COVER_Y, bright);
    }
    frame(COVER_X, COVER_Y);
    if (bright > 64) {
        gfx_sprite(&texLogo, COVER_X + 12, COVER_Y + 10, Z_UI);
        FntPrint(txtSub, "EINE GESCHICHTE\n\n%s", DISC_COUNT > 1 ? "AUF ZWEI CDS" : "AUF EINER CD");
    }
    if (!coverOk) {
        FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n");
        say(gfx_text_debug(), 36, "TITELBILD NICHT GEFUNDEN:", 0);
        say(gfx_text_debug(), 36, "MIT CD-IMAGE AUSFUEHREN", 0);
    }
    choice = menu_update(&menu);
    if (choice == 0 || choice == 1) {
        sound_fx(&sndPage, 0x2800);
        start_chapter(choice);
    } else if (choice == 2) {
        sound_fx(&sndPage, 0x2800);
        set_state(S_INFO);
    }
    menu_draw(&menu);
}

/* Ueber dieses Beispiel */
static void info_screen(void)
{
    int d = gfx_text_debug();
    gfx_sprite(&texCd, CD_X, 8, Z_UI);
    skip_lines(d, 6);
    say(d, 36, "LEUCHTFEUER LIEGT AUF ZWEI CDS:", 0);
    say(d, 36, "KAPITEL 1 AUF CD 1, KAPITEL 2", 0);
    say(d, 36, "AUF CD 2. TITELBILD UND MUSIK", 0);
    say(d, 36, "DES TITELS SIND AUF BEIDEN.", 0);
    skip_lines(d, 1);
    say(d, 36, "IM EMULATOR DER IDE WECHSELST DU", 0);
    say(d, 36, "DIE CD MIT BUILD > CD WECHSELN.", 0);
    skip_lines(d, 1);
    say(d, 36, "STARTEST DU MIT CD 2, STEHT DAS", 0);
    say(d, 36, "MENUE GLEICH AUF KAPITEL 2.", 0);
    say(txtFoot, 33, "X ODER KREIS: ZURUECK", 0);
    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADRright)) set_state(S_TITLE);
}

/* "Bitte CD n einlegen": disc_poll jedes Bild, bis die richtige CD erkannt ist */
static void swap_screen(void)
{
    int d = gfx_text_debug();
    int bob = isin(stateT * 48) * 3 >> 12;
    int now = disc_poll(DISC_VOLUME);           /* wartet nie, schaut zweimal pro Sekunde nach */

    if (now > 0) disc = now;
    if (now != DISC_NONE) swapSeen = now;
    if (swapFound) {
        if (++swapFound > 45) set_state(S_LOAD); /* kurz "gefunden" zeigen */
    } else if (now == swapWant) {
        swapFound = 1;
        sound_fx(&sndPage, 0x3000);
    } else if (pad_pressed(0, PADRright)) {
        go_title();
        return;
    }

    gfx_sprite(&texCd, CD_X, 32 + bob, Z_UI);
    skip_lines(d, 10);
    if (swapFound) {
        say(d, 36, "CD # GEFUNDEN", swapWant);
        return;
    }
    say(d, 36, "BITTE CD # EINLEGEN", swapWant);
    if (swapSeen == DISC_OPEN) {
        say(d, 36, "DER DECKEL IST OFFEN:", 0);
        say(d, 36, "CD # EINLEGEN UND SCHLIESSEN", swapWant);
    } else if (swapSeen == DISC_OTHER) {
        say(d, 36, "DAS IST NICHT LEUCHTFEUER", 0);
        skip_lines(d, 2);
    } else if (swapSeen > 0) {
        say(d, 36, "IM LAUFWERK LIEGT CD #", swapSeen);
        skip_lines(d, 2);
    } else {
        say(d, 36, "SUCHE ...", 0);
        skip_lines(d, 2);
    }
    skip_lines(d, 2);
    say(d, 36, "IM EMULATOR DER IDE:", 0);
    say(d, 36, "BUILD > CD WECHSELN > CD #", swapWant);
    say(txtFoot, 33, "KREIS: ZURUECK ZUM TITEL", 0);
}

/* Ladebildschirm: erst ein Bild zeigen, dann laden (das dauert etwa eine Sekunde) */
static void load_screen(void)
{
    int d = gfx_text_debug();
    if (stateT == 2) {
        if (loaded != chapter) load_chapter(chapter);
        else music_play(chapters[chapter].music, 1);
        set_state(S_PAGE);
        show_page(0);
        bright = 0;
        fade = 1;
        return;
    }
    if (DISC_COUNT > 1) gfx_sprite(&texCd, CD_X, 32, Z_UI);
    skip_lines(d, 10);
    say(d, 36, chapter ? "KAPITEL 2 WIRD GELADEN" : "KAPITEL 1 WIRD GELADEN", 0);
}

static void page_screen(void)
{
    const Page *pg = &pages[chapters[chapter].first + page];
    int len = caption_len(pg);
    char head[40];
    int i, k;

    if (fade) {
        bright += fade * 8;
        if (bright >= 128) { bright = 128; fade = 0; }
        if (bright <= 0) {
            bright = 0;
            fade = 1;
            if (target >= 0) show_page(target);
            else if (target == TO_END) set_state(S_END);
            else { go_title(); return; }
            pg = &pages[chapters[chapter].first + page];
        }
    } else {
        if (shown < len && (stateT & 1)) shown++;
        if (pad_pressed(0, PADRdown) || pad_pressed(0, PADLright)) {
            if (shown < len) shown = len;       /* erst den ganzen Text zeigen */
            else leave(page < 2 ? page + 1 : TO_END);
        } else if ((pad_pressed(0, PADRright) || pad_pressed(0, PADLleft)) && page > 0) {
            leave(page - 1);
        } else if (pad_pressed(0, PADstart)) {
            leave(TO_TITLE);
        }
    }
    if (state != S_PAGE) return;

    if (pageOk[page]) {
        picture(&texPage[page], PIC_X, PIC_Y, bright, Z_PIC);
        fx_frame(pg, PIC_X, PIC_Y, bright);
    } else {
        FntPrint(gfx_text_debug(), "\n\n\n\n\n\n\n\n");
        say(gfx_text_debug(), 36, "BILD NICHT GEFUNDEN:", 0);
        say(gfx_text_debug(), 36, "MIT CD-IMAGE AUSFUEHREN", 0);
    }
    frame(PIC_X, PIC_Y);

    /* Kopfzeile: Kapitel links, Seite rechts */
    for (k = 0; k < 32; k++) head[k] = ' ';
    for (i = 0; chapters[chapter].name[i] && i < 28; i++) head[i] = chapters[chapter].name[i];
    head[29] = (char)('1' + page);
    head[30] = '/';
    head[31] = '3';
    head[32] = 0;
    FntPrint(txtHead, "%s", head);

    print_caption(pg, shown);
    if (!fade && shown >= len && (stateT & 32)) {
        FntPrint(txtFoot, page > 0 ? "< KREIS                  WEITER X" : "                         WEITER X");
    }
}

static void end_screen(void)
{
    int d = gfx_text_debug();
    if (pageOk[2]) picture(&texPage[2], PIC_X, PIC_Y, 36, Z_PIC);
    frame(PIC_X, PIC_Y);
    skip_lines(d, 8);
    if (chapter == 0) {
        say(d, 36, "ENDE VON KAPITEL 1", 0);
        skip_lines(d, 1);
        if (DISC_COUNT > 1 && CHAPTER2_CD != CHAPTER1_CD) {
            say(d, 36, "DIE GESCHICHTE GEHT", 0);
            say(d, 36, "AUF CD # WEITER.", CHAPTER2_CD);
        } else {
            say(d, 36, "GLEICH GEHT ES WEITER.", 0);
        }
        say(txtFoot, 33, "KREIS: TITEL     X: KAPITEL 2", 0);
        if (pad_pressed(0, PADRdown)) { sound_fx(&sndPage, 0x2800); start_chapter(1); }
    } else {
        say(d, 36, "ENDE", 0);
        skip_lines(d, 1);
        say(d, 36, "DANKE FUERS LESEN!", 0);
        say(txtFoot, 33, "X: ZUM TITEL", 0);
        if (pad_pressed(0, PADRdown)) go_title();
    }
    if (pad_pressed(0, PADRright) || pad_pressed(0, PADstart)) go_title();
}

/* ---- Hauptprogramm ---------------------------------------------------------------------------------- */
int main(void)
{
    gfx_init(0);                                /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(8, 10, 20);
    pad_init();
    sound_init();
    music_init();                               /* startet auch das CD-Laufwerk (disc_init) */

    gfx_load_tim((u_long *)ASSET_LOGO, &texLogo);
    gfx_load_tim((u_long *)ASSET_CD, &texCd);
    sound_load_vag((u_char *)ASSET_BLATT, &sndPage);
    sound_load_vag((u_char *)ASSET_DONNER, &sndThunder);

    txtHead = gfx_text_open(28, 14, 264, 8);
    txtCap  = gfx_text_open(28, 182, 264, 40);
    txtFoot = gfx_text_open(28, 228, 264, 8);
    txtSub  = gfx_text_open(COVER_X + 14, COVER_Y + 34, 128, 24);
    menu_init(&menu, menuTitle, menuItems, 3, 64, 170, 192);

    /* mit welcher CD wurde gestartet? (wartet auf die Antwort; keine oder fremde CD: wie CD 1) */
    disc = disc_number(DISC_VOLUME);
    if (disc < 1) disc = 1;
    coverOk = load_picture(DISC_COVER, &texCover);   /* liegt auf jeder CD */
    go_title();
    if (DISC_COUNT > 1 && disc == CHAPTER2_CD) menu.cursor = 1;   /* mit CD 2: gleich Kapitel 2 */

    while (1) {
        pad_update();
        music_update();
        switch (state) {
        case S_TITLE: title_screen(); break;
        case S_INFO:  info_screen();  break;
        case S_SWAP:  swap_screen();  break;
        case S_LOAD:  load_screen();  break;
        case S_PAGE:  page_screen();  break;
        case S_END:   end_screen();   break;
        }
        stateT++;
        gfx_frame_end();
    }
    return 0;
}
