/*
 * pano.c - Rundum-Panorama als Hintergrund (Teil von ps1lib, PS1 IDE). Lizenz: MIT
 */
#include "pano.h"

/* 15-Bit-Farbe aus dem VRAM-Format in 8 Bit je Kanal */
static void color15(u_short c, int *r, int *g, int *b)
{
    *r += (c & 31) << 3;
    *g += ((c >> 5) & 31) << 3;
    *b += ((c >> 10) & 31) << 3;
}

/* Mittelfarbe einer Bildzeile ueber alle Baender (Zeile row im Band) */
static void row_average(const u_char *pix, const u_short *clut, int mode, int rowBytes,
                        int texels, int height, int bands, int row, u_char out[3])
{
    int r = 0, g = 0, b = 0, n = 0, band, x;
    for (band = 0; band < bands; band++) {
        const u_char *line = pix + (band * height + row) * rowBytes;
        for (x = 0; x < texels; x += 4) {
            u_short c;
            if (mode == 2) c = (u_short)(line[x * 2] | (line[x * 2 + 1] << 8));
            else if (mode == 1) c = clut[line[x]];
            else c = clut[(line[x >> 1] >> ((x & 1) * 4)) & 15];
            color15(c, &r, &g, &b);
            n++;
        }
    }
    if (!n) n = 1;
    out[0] = (u_char)(r / n);
    out[1] = (u_char)(g / n);
    out[2] = (u_char)(b / n);
}

int pano_init(Pano *p, u_long *tim, int bands, int horizonRow)
{
    const u_long *q;
    const u_short *clut = 0;
    RECT *rc;
    int tpw, texels;

    if ((tim[0] & 0xff) != 0x10 || bands < 1) return -1;
    p->mode = (int)(tim[1] & 3);
    q = tim + 2;
    p->clut = 0;
    if (tim[1] & 8) {                                   /* Farbtabelle */
        rc = (RECT *)(q + 1);
        LoadImage(rc, (u_long *)(q + 3));
        p->clut = getClut(rc->x, rc->y);
        clut = (const u_short *)(q + 3);
        q += q[0] / 4;
    }
    rc = (RECT *)(q + 1);
    LoadImage(rc, (u_long *)(q + 3));
    DrawSync(0);

    tpw = p->mode == 0 ? 4 : p->mode == 1 ? 2 : 1;      /* Texel pro Halbwort */
    texels = rc->w * tpw;
    p->baseX = rc->x & ~63;
    p->baseY = rc->y & ~255;
    p->offU = (rc->x - p->baseX) * tpw;
    p->offV = rc->y - p->baseY;
    p->bands = bands;
    p->bandW = texels;
    p->width = texels * bands;
    p->height = rc->h / bands;
    p->horizon = horizonRow;
    row_average((const u_char *)(q + 3), clut, p->mode, rc->w * 2, texels, p->height, bands, 0, p->top);
    row_average((const u_char *)(q + 3), clut, p->mode, rc->w * 2, texels, p->height, bands, p->height - 1, p->bottom);
    p->lastX = p->lastY = 0;
    return 0;
}

int pano_projection(const Pano *p)
{
    return (p->width * 652) / 4096;                     /* Breite / (2 * Pi), 652/4096 = 1/(2 Pi) */
}

void pano_fill_colors(Pano *p, u_char tr, u_char tg, u_char tb, u_char br, u_char bg, u_char bb)
{
    p->top[0] = tr; p->top[1] = tg; p->top[2] = tb;
    p->bottom[0] = br; p->bottom[1] = bg; p->bottom[2] = bb;
}

/* Blickrichtung der Kamera in der Waagerechten (0..4095) und Hoehe des Horizonts auf dem Schirm */
static int view_angles(int *yaw, int *horizonY)
{
    const MATRIX *m = r3d_view();
    long fx = m->m[2][0], fz = m->m[2][2], len, vy, vz;
    len = SquareRoot0(fx * fx + fz * fz);
    if (len < 64) return 0;                             /* senkrecht nach oben oder unten */
    fx = (fx << 12) / len;
    fz = (fz << 12) / len;
    *yaw = r3d_atan2((int)fx, (int)fz) & 4095;
    vy = (m->m[1][0] * fx + m->m[1][2] * fz) >> 12;
    vz = (m->m[2][0] * fx + m->m[2][2] * fz) >> 12;
    if (vz < 16) return 0;
    *horizonY = GFX_SCREEN_H / 2 + (int)((vy * r3d_projection()) / vz);
    return 1;
}

int pano_horizon_y(void)
{
    int yaw, y = GFX_SCREEN_H / 2;
    view_angles(&yaw, &y);
    return y;
}

void pano_draw(Pano *p)
{
    int yaw, hy, top, bottom, col, x, z = GFX_OT_LEN - 1;
    int pageHW = p->mode == 0 ? 64 : p->mode == 1 ? 128 : 256;
    GfxTexture t;

    if (!view_angles(&yaw, &hy)) {
        gfx_rect(0, 0, GFX_SCREEN_W, GFX_SCREEN_H, p->top[0], p->top[1], p->top[2], z);
        return;
    }
    top = hy - p->horizon;
    bottom = top + p->height;
    p->lastY = hy;
    if (top > 0) gfx_rect(0, 0, GFX_SCREEN_W, top, p->top[0], p->top[1], p->top[2], z);
    if (bottom < GFX_SCREEN_H) gfx_rect(0, bottom, GFX_SCREEN_W, GFX_SCREEN_H - bottom, p->bottom[0], p->bottom[1], p->bottom[2], z);
    if (bottom <= 0 || top >= GFX_SCREEN_H) return;

    /* Spalte in der Bildmitte; ein Pixel auf dem Schirm = ein Pixel im Panorama */
    col = (int)(((long)yaw * p->width) >> 12);
    p->lastX = col;
    col -= GFX_SCREEN_W / 2;
    while (col < 0) col += p->width;

    t.clut = p->clut;
    t.mode = (u_char)p->mode;
    t.u = t.v = 0;
    t.w = t.h = 0;
    x = 0;
    while (x < GFX_SCREEN_W) {
        int band = col / p->bandW;
        int u = col - band * p->bandW;                  /* Spalte im Band */
        int local = p->offU + u;                        /* Texel ab dem Beginn der ersten Page */
        int w = 256 - (local & 255);                    /* bis zum Ende der Texture Page */
        if (w > p->bandW - u) w = p->bandW - u;         /* bis zum Ende des Bandes */
        if (w > GFX_SCREEN_W - x) w = GFX_SCREEN_W - x;
        t.tpage = getTPage(p->mode, 0, p->baseX + (local >> 8) * pageHW, p->baseY);
        gfx_sprite_part(&t, x, top, local & 255, p->offV + band * p->height, w, p->height, z);
        x += w;
        col += w;
        if (col >= p->width) col -= p->width;
    }
}
