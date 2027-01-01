/*
 * hud.c - Anzeigen fuer Spiele (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 */
#include "hud.h"

void hud_line(int x0, int y0, int x1, int y1, u_char r, u_char g, u_char b, int z)
{
    LINE_F2 *l = (LINE_F2 *)gfx_alloc(sizeof(LINE_F2));
    if (!l) return;
    setLineF2(l);
    setXY2(l, x0, y0, x1, y1);
    setRGB0(l, r, g, b);
    addPrim(gfx_ot() + z, l);
}

static void tri(int x0, int y0, int x1, int y1, int x2, int y2, u_char r, u_char g, u_char b, int semi, int z)
{
    POLY_F3 *p = (POLY_F3 *)gfx_alloc(sizeof(POLY_F3));
    if (!p) return;
    setPolyF3(p);
    setXY3(p, x0, y0, x1, y1, x2, y2);
    setRGB0(p, r, g, b);
    if (semi) setSemiTrans(p, 1);
    addPrim(gfx_ot() + z, p);
}

/* Mischmodus fuer nachfolgend gezeichnete halbtransparente Primitive (0 = 50/50) */
static void blend_mode(int abr, int z)
{
    DR_TPAGE *tp = (DR_TPAGE *)gfx_alloc(sizeof(DR_TPAGE));
    if (!tp) return;
    setDrawTPage(tp, 0, 1, getTPage(0, abr, 0, 0));
    addPrim(gfx_ot() + z, tp);
}

/* Winkel auf der Skala: 0 -> 225 Grad (links unten), max -> -45 Grad (rechts unten) */
static int gauge_angle(int value, int max)
{
    if (value < 0) value = 0;
    if (value > max) value = max;
    return 2560 - (3072 * value) / (max ? max : 1);
}

void hud_gauge(int cx, int cy, int radius, int value, int max, int red, int z)
{
    int i, a, x0, y0, x1, y1, ticks = 20;

    /* Zeiger (liegt vor der Skala: zuerst einsortiert = zuletzt gezeichnet) */
    a = gauge_angle(value, max);
    x0 = cx + ((icos(a) * (radius - 4)) >> 12);
    y0 = cy - ((isin(a) * (radius - 4)) >> 12);
    x1 = cx + ((icos(a + 1024) * 3) >> 12);
    y1 = cy - ((isin(a + 1024) * 3) >> 12);
    tri(x0, y0, x1, y1, cx * 2 - x1, cy * 2 - y1, 255, 60, 40, 0, z);
    tri(cx - 3, cy - 3, cx + 3, cy - 3, cx, cy + 4, 200, 200, 200, 0, z);

    /* Skalenstriche */
    for (i = 0; i <= ticks; i++) {
        int v = (max * i) / ticks;
        int len = (i % 5 == 0) ? 8 : 4;
        int isRed = red > 0 && v >= red;
        a = gauge_angle(v, max);
        x0 = cx + ((icos(a) * radius) >> 12);
        y0 = cy - ((isin(a) * radius) >> 12);
        x1 = cx + ((icos(a) * (radius - len)) >> 12);
        y1 = cy - ((isin(a) * (radius - len)) >> 12);
        hud_line(x0, y0, x1, y1, isRed ? 255 : 230, isRed ? 50 : 230, isRed ? 40 : 230, z);
    }

    /* dunkle runde Scheibe als Hintergrund (halbtransparent) */
    blend_mode(0, z);   /* danach wieder 50/50 (wird nach der Scheibe ausgefuehrt) */
    for (i = 0; i < 16; i++) {
        int a0 = i * 256, a1 = (i + 1) * 256;
        tri(cx, cy,
            cx + ((icos(a0) * (radius + 4)) >> 12), cy - ((isin(a0) * (radius + 4)) >> 12),
            cx + ((icos(a1) * (radius + 4)) >> 12), cy - ((isin(a1) * (radius + 4)) >> 12),
            40, 40, 48, 1, z);
    }
    blend_mode(2, z);   /* abdunkeln */
}

void hud_bar(int x, int y, int w, int h, int value, int max, u_char r, u_char g, u_char b, int z)
{
    int fill;
    if (value < 0) value = 0;
    if (value > max) value = max;
    fill = max ? ((w - 2) * value) / max : 0;
    if (fill > 0) gfx_rect(x + 1, y + 1, fill, h - 2, r, g, b, z);
    hud_line(x, y, x + w - 1, y, 230, 230, 230, z);
    hud_line(x, y + h - 1, x + w - 1, y + h - 1, 230, 230, 230, z);
    hud_line(x, y, x, y + h - 1, 230, 230, 230, z);
    hud_line(x + w - 1, y, x + w - 1, y + h - 1, 230, 230, 230, z);
    hud_panel(x, y, w, h, z);
}

void hud_panel(int x, int y, int w, int h, int z)
{
    TILE *t = (TILE *)gfx_alloc(sizeof(TILE));
    if (!t) return;
    setTile(t);
    setSemiTrans(t, 1);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, 60, 60, 60);
    blend_mode(0, z);   /* danach wieder 50/50 (wird nach der Flaeche ausgefuehrt) */
    addPrim(gfx_ot() + z, t);
    blend_mode(2, z);
}

/* Segmente:  a oben, b rechts oben, c rechts unten, d unten, e links unten, f links oben, g Mitte */
static const u_char s_seg[10] = {
    0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f
};

static void digit(int x, int y, int d, u_char r, u_char g, u_char b, int z)
{
    int s = s_seg[d];
    if (s & 0x01) gfx_rect(x + 1, y, 6, 2, r, g, b, z);
    if (s & 0x02) gfx_rect(x + 7, y + 1, 2, 6, r, g, b, z);
    if (s & 0x04) gfx_rect(x + 7, y + 7, 2, 6, r, g, b, z);
    if (s & 0x08) gfx_rect(x + 1, y + 12, 6, 2, r, g, b, z);
    if (s & 0x10) gfx_rect(x, y + 7, 2, 6, r, g, b, z);
    if (s & 0x20) gfx_rect(x, y + 1, 2, 6, r, g, b, z);
    if (s & 0x40) gfx_rect(x + 1, y + 6, 6, 2, r, g, b, z);
}

void hud_number(int x, int y, int value, int digits, u_char r, u_char g, u_char b, int z)
{
    int i;
    if (value < 0) value = 0;
    for (i = digits - 1; i >= 0; i--) {
        int d = value % 10;
        value /= 10;
        /* fuehrende Nullen dunkel (wie bei echten Digitalanzeigen) */
        if (value == 0 && d == 0 && i < digits - 1) digit(x + i * 11, y, 8, r >> 3, g >> 3, b >> 3, z);
        else digit(x + i * 11, y, d, r, g, b, z);
    }
}

void hud_arrow(int cx, int cy, int size, int angle, u_char r, u_char g, u_char b, int z)
{
    int s = isin(angle), c = icos(angle);
    /* Spitze nach oben bei angle = 0, im Uhrzeigersinn drehen */
    int tx = cx + ((s * size) >> 12), ty = cy - ((c * size) >> 12);
    int lx = cx + ((-s * size / 2 - c * size / 2) >> 12), ly = cy - ((-c * size / 2 + s * size / 2) >> 12);
    int rx = cx + ((-s * size / 2 + c * size / 2) >> 12), ry = cy - ((-c * size / 2 - s * size / 2) >> 12);
    tri(tx, ty, lx, ly, cx, cy, r, g, b, 0, z);
    tri(tx, ty, cx, cy, rx, ry, r >> 1, g >> 1, b >> 1, 0, z);
}
