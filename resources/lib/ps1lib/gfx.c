/*
 * gfx.c - Grafik-Grundgeruest (Teil von ps1lib, PS1 IDE; PSYQ und PSn00bSDK)
 * Lizenz: MIT
 */
#include "gfx.h"

static DISPENV s_disp[2];
static DRAWENV s_draw[2];
static u_long  s_ot[2][GFX_OT_LEN];
static char    s_prim[2][GFX_PRIMBUF_SIZE];
static char   *s_next;
static int     s_db;
static int     s_frame;
static int     s_streams[8];
static short   s_streamRect[8][4];
static int     s_streamCount;
static int     s_debugStream = -1;
static int     s_charBudget;
static int     s_overflow, s_lastOverflow;
static int     s_vblank, s_vblanks = 1;

/*
 * Ordering Table leeren (rueckwaerts verkettet wie ClearOTagR, Ende = 0xffffff).
 * Bewusst per CPU: ClearOTagR arbeitet per DMA, und bei langen OTs war die DMA noch
 * nicht fertig, wenn schon neue Primitive eingetragen wurden (Endlosschleife in der Liste).
 */
static void clear_ot(u_long *ot, int n)
{
    int i;
    ot[0] = 0x00ffffff;
    for (i = 1; i < n; i++) ot[i] = (u_long)&ot[i - 1] & 0x00ffffff;
}

void gfx_init(int pal)
{
    ResetGraph(0);

    /* Puffer 0 wird oben angezeigt, waehrend unten gezeichnet wird - und umgekehrt */
    SetDefDispEnv(&s_disp[0], 0, 0, GFX_SCREEN_W, GFX_SCREEN_H);
    SetDefDispEnv(&s_disp[1], 0, GFX_SCREEN_H, GFX_SCREEN_W, GFX_SCREEN_H);
    SetDefDrawEnv(&s_draw[0], 0, GFX_SCREEN_H, GFX_SCREEN_W, GFX_SCREEN_H);
    SetDefDrawEnv(&s_draw[1], 0, 0, GFX_SCREEN_W, GFX_SCREEN_H);

    if (pal) {
        SetVideoMode(MODE_PAL);
#ifndef PSN00BSDK                   /* PSn00bSDK zentriert das Bild selbst */
        s_disp[0].screen.y += 8;
        s_disp[1].screen.y += 8;
#endif
    }

    s_draw[0].isbg = 1;
    s_draw[1].isbg = 1;
    gfx_set_clear_color(0, 0, 0);

    s_db = 0;
    s_frame = 0;
    s_next = s_prim[0];
    clear_ot(s_ot[0], GFX_OT_LEN);
    clear_ot(s_ot[1], GFX_OT_LEN);

    PutDispEnv(&s_disp[0]);
    PutDrawEnv(&s_draw[0]);

    /* Debug-Font laden und einen bildschirmfuellenden Textbereich oeffnen */
    FntLoad(GFX_FONT_X, GFX_FONT_Y);
    s_streamCount = 0;
    s_charBudget  = 1024;
    s_debugStream = -1;
    s_debugStream = gfx_text_open(16, 16, GFX_SCREEN_W - 32, GFX_SCREEN_H - 32);
#ifndef PSN00BSDK
    SetDumpFnt(s_debugStream);
#endif

    SetDispMask(1);
}

void gfx_set_clear_color(u_char r, u_char g, u_char b)
{
    setRGB0(&s_draw[0], r, g, b);
    setRGB0(&s_draw[1], r, g, b);
}

int gfx_text_open(int x, int y, int w, int h)
{
    int i, id, chars;

    /* gleicher Bereich schon offen? Dann wiederverwenden (max. 8 Streams) */
    for (i = 0; i < s_streamCount; i++) {
        if (s_streamRect[i][0] == x && s_streamRect[i][1] == y &&
            s_streamRect[i][2] == w && s_streamRect[i][3] == h) return s_streams[i];
    }
    if (s_streamCount >= 8) return s_debugStream;

    /* Alle Streams teilen sich ein Budget von 1024 Zeichen:
       jeder bekommt so viele, wie in sein Fenster passen (Debug-Bereich max. 384) */
    chars = (w / 8) * (h / 8);
    if (s_debugStream < 0 && chars > 384) chars = 384;
    if (chars > s_charBudget) chars = s_charBudget;
    if (chars < 8) return s_debugStream;
    s_charBudget -= chars;

    id = FntOpen(x, y, w, h, 0, chars);
    s_streams[s_streamCount] = id;
    s_streamRect[s_streamCount][0] = x;
    s_streamRect[s_streamCount][1] = y;
    s_streamRect[s_streamCount][2] = w;
    s_streamRect[s_streamCount][3] = h;
    s_streamCount++;

#ifndef PSN00BSDK
    /* FntPrint ohne ID soll weiter im Debug-Bereich landen */
    if (s_debugStream >= 0) SetDumpFnt(s_debugStream);
#endif
    return id;
}

int gfx_text_debug(void)
{
    return s_debugStream;
}

u_long *gfx_ot(void)
{
    return s_ot[s_db];
}

void *gfx_alloc(int size)
{
    void *p = s_next;
    size = (size + 3) & ~3;
    if (s_next + size > s_prim[s_db] + GFX_PRIMBUF_SIZE) {
        s_overflow++;
        return 0;
    }
    s_next += size;
    return p;
}

char *gfx_prim_free(char **end)
{
    *end = s_prim[s_db] + GFX_PRIMBUF_SIZE;
    return s_next;
}

void gfx_prim_commit(char *next)
{
    s_next = next;
}

int gfx_prim_used(void)
{
    return s_next - s_prim[s_db];
}

int gfx_prim_overflow(void)
{
    return s_lastOverflow;
}

int gfx_sin(int angle)
{
    /* Polynom 4. Ordnung (nach J. Vijn, "isin_S4"), 32768 Einheiten pro Kreis intern */
    int x = angle << 3, c, y;
    c = (int)((unsigned)x << 17);           /* Halbkreis -> Vorzeichen */
    x -= 1 << 13;                           /* Sinus ueber den Kosinus berechnen */
    x = (int)((unsigned)x << 18) >> 18;     /* auf -1/4 .. 1/4 Kreis falten */
    x = (x * x) >> 12;
    y = 19900 - ((x * 3516) >> 14);
    y = 4096 - ((x * y) >> 16);
    return c >= 0 ? y : -y;
}

int gfx_frame_count(void)
{
    return s_frame;
}

int gfx_frame_vblanks(void)
{
    return s_vblanks;
}

void gfx_frame_end(void)
{
    int i;

    DrawSync(0);          /* letzten Frame fertig zeichnen lassen */
    VSync(0);             /* auf den naechsten Bildaufbau warten   */
    i = VSync(-1);        /* VBlank-Zaehler seit dem Start */
    s_vblanks = i - s_vblank;
    if (s_vblanks < 1) s_vblanks = 1;
    if (s_vblanks > 4) s_vblanks = 4;
    s_vblank = i;

    PutDispEnv(&s_disp[s_db]);
    PutDrawEnv(&s_draw[s_db]);
    DrawOTag(&s_ot[s_db][GFX_OT_LEN - 1]);
    for (i = 0; i < s_streamCount; i++) FntFlush(s_streams[i]);

    /* Puffer tauschen und neuen Frame vorbereiten */
    s_db ^= 1;
    s_next = s_prim[s_db];
    s_lastOverflow = s_overflow;
    s_overflow = 0;
    clear_ot(s_ot[s_db], GFX_OT_LEN);
    s_frame++;
}

#ifdef PSN00BSDK
/*
 * LoadImage von PSn00bSDK schickt ab 32 Pixeln nur ganze DMA-Bloecke zu 16 Woertern und
 * rundet dafuer auf: bis zu 15 Woerter HINTER den Bilddaten gehen mit an die GPU, die sie
 * als Befehle ausfuehrt (dabei geht z. B. die folgende Farbtabelle verloren - das Bild
 * bleibt unsichtbar). Darum: moeglichst viele ganze Zeilen direkt laden (Wortzahl durch 16
 * teilbar), den Rest ueber einen kleinen Puffer, hinter dem nur Nullen (GP0-NOPs) stehen.
 * Ungerade Pixelzahlen kann PSn00bSDK gar nicht senden: dann eine Zeile bzw. Spalte
 * doppelt laden.
 */
#define GFX_TAIL_PIX 1024
static u_long s_tail[GFX_TAIL_PIX / 2 + 16];

static void load_tail(int x, int y, int w, int h, const u_short *src, int stride)
{
    RECT rc;
    u_short *d = (u_short *)s_tail;
    int i, j, words = (w * h) / 2;              /* w * h ist hier immer gerade */

    for (j = 0; j < h; j++, src += stride)
        for (i = 0; i < w; i++) *d++ = src[i];
    for (i = words; i < words + 16; i++) s_tail[i] = 0;
    setRECT(&rc, x, y, w, h);
    LoadImage(&rc, s_tail);
    DrawSync(0);
}

void gfx_load_image(RECT *r, u_long *data)
{
    const u_short *src = (const u_short *)data;
    int w = r->w, h = r->h, n = w * h, g, y, k, kmax;
    RECT rc;

    if (w <= 0 || h <= 0) return;
    if (!(n & 1) && (n < 32 || !(n & 31))) {    /* passt genau in die DMA-Bloecke */
        LoadImage(r, data);
        DrawSync(0);
        return;
    }
    if (n == 1 || ((w & 1) && w > GFX_TAIL_PIX / 2)) {  /* exotisch: wie bisher */
        LoadImage(r, data);
        DrawSync(0);
        return;
    }

    for (g = 1; (w * g) & 31; g <<= 1) ;        /* je g Zeilen ergeben ganze Bloecke */
    y = h - h % g;
    if (y) {
        setRECT(&rc, r->x, r->y, w, y);
        LoadImage(&rc, data);
        DrawSync(0);
    }

    kmax = GFX_TAIL_PIX / w;
    if (w & 1) kmax &= ~1;
    for (; y < h; y += k) {
        k = h - y;
        if (k > kmax) k = kmax;
        if (w & k & 1) {                        /* ungerade Pixelzahl im letzten Stueck */
            if (y > 0) {
                load_tail(r->x, r->y + y - 1, w, k + 1, src + (y - 1) * w, w);
            } else if (h > 1) {
                load_tail(r->x, r->y, w, h - 1, src, w);
                load_tail(r->x, r->y + h - 2, w, 2, src + (h - 2) * w, w);
            } else {
                load_tail(r->x, r->y, w - 1, 1, src, w);
                load_tail(r->x + w - 2, r->y, 2, 1, src + w - 2, w);
            }
            break;
        }
        load_tail(r->x, r->y + y, w, k, src + y * w, w);
    }
}
#else
void gfx_load_image(RECT *r, u_long *data)
{
    LoadImage(r, data);
    DrawSync(0);
}
#endif

int gfx_load_tim(u_long *tim, GfxTexture *tex)
{
    TIM_IMAGE img;
    int mul;

    if (tim == 0 || tim[0] != 0x10) return -1;   /* keine TIM-Datei */

#ifdef PSN00BSDK
    GetTimInfo(tim, &img);
#else
    OpenTIM(tim);
    ReadTIM(&img);
#endif

    gfx_load_image(img.prect, (u_long *)img.paddr);
    if (img.mode & 8)                            /* hat eine Farbtabelle (CLUT) */
        gfx_load_image(img.crect, (u_long *)img.caddr);

    tex->mode  = img.mode & 3;
    tex->tpage = getTPage(tex->mode, 0, img.prect->x, img.prect->y);
    tex->clut  = (img.mode & 8) ? getClut(img.crect->x, img.crect->y) : 0;
    mul        = (tex->mode == 0) ? 4 : (tex->mode == 1) ? 2 : 1;
    tex->u     = (img.prect->x & 63) * mul;
    tex->v     = img.prect->y & 255;
    tex->w     = img.prect->w * mul;
    tex->h     = img.prect->h;
    return 0;
}

void gfx_rect(int x, int y, int w, int h, u_char r, u_char g, u_char b, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    if (!t) return;
    setTile(t);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
}

void gfx_rect_alpha(int x, int y, int w, int h, u_char r, u_char g, u_char b, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!t || !tp) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    addPrim(gfx_ot() + z, t);
    /* Mischmodus 0 = 50 % Hintergrund + 50 % Farbe */
    setDrawTPage(tp, 0, 1, getTPage(0, 0, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

void gfx_sprite_part(const GfxTexture *t, int x, int y, int u, int v, int w, int h, int z)
{
    SPRT *s = (SPRT *)gfx_alloc(sizeof(SPRT));
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!s || !tp) return;
    setSprt(s);
    setXY0(s, x, y);
    setWH(s, w, h);
    setUV0(s, t->u + u, t->v + v);
    s->clut = t->clut;
    setRGB0(s, 128, 128, 128);         /* 128 = Originalfarbe */
    addPrim(gfx_ot() + z, s);
    /* SPRT hat keine eigene Texture Page: vorher setzen (wird zuerst gezeichnet) */
    setDrawTPage(tp, 0, 1, t->tpage);
    addPrim(gfx_ot() + z, tp);
}

void gfx_sprite(const GfxTexture *t, int x, int y, int z)
{
    gfx_sprite_part(t, x, y, 0, 0, t->w, t->h, z);
}

void gfx_sprite_scaled(const GfxTexture *t, int x, int y, int w, int h, u_char r, u_char g, u_char b, int z)
{
    POLY_FT4 *p = (POLY_FT4 *)gfx_alloc(sizeof(POLY_FT4));
    if (!p) return;
    setPolyFT4(p);
    setXYWH(p, x, y, w, h);
    setUVWH(p, t->u, t->v, t->w - 1, t->h - 1);
    p->tpage = t->tpage;
    p->clut  = t->clut;
    setRGB0(p, r, g, b);
    addPrim(gfx_ot() + z, p);
}
