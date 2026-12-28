/*
 * gfx.h - Grafik-Grundgeruest (Teil von ps1lib, PS1 IDE; PSYQ und PSn00bSDK)
 *
 * Kuemmert sich um Double-Buffering, Ordering Table, Primitive-Speicher,
 * den Debug-Font und das Laden von TIM-Texturen.
 *
 *   gfx_init(0);                  // 0 = NTSC, 1 = PAL
 *   while (1) {
 *       gfx_rect(10, 10, 50, 50, 255, 0, 0, 1);
 *       FntPrint(gfx_text_debug(), "Hallo!\n");
 *       gfx_frame_end();          // zeichnen, auf VSync warten, Puffer tauschen
 *   }
 *
 * Tiefe z: 0 = ganz vorne, GFX_OT_LEN-1 = ganz hinten.
 * Lizenz: MIT - frei in eigenen Spielen verwendbar.
 */
#ifndef PS1LIB_GFX_H
#define PS1LIB_GFX_H

#include "sdk.h"

/* Sinus/Kosinus in Festkomma: Winkel 4096 = 360 Grad, Ergebnis 4096 = 1.0.
   Eigene Umsetzung, weil rcos() aus libgte falsche Werte liefert (z. B. rcos(2000) = 0)
   und rsin/rcos negative Winkel nicht vertragen. Fehler < 0.3 %, beliebige Winkel. */
int gfx_sin(int angle);
#define isin(a) gfx_sin(a)
#define icos(a) gfx_sin((a) + 1024)

#define GFX_SCREEN_W     320
#define GFX_SCREEN_H     240

/* Laenge der Ordering Table und Groesse des Primitive-Speichers pro Puffer.
   Lassen sich in den Projekteinstellungen (Defines) ueberschreiben,
   z. B. GFX_OT_LEN=1024 fuer 3D-Spiele mit vielen Tiefenstufen. */
#ifndef GFX_OT_LEN
#define GFX_OT_LEN       1024
#endif
#ifndef GFX_PRIMBUF_SIZE
#define GFX_PRIMBUF_SIZE 65536
#endif

/* VRAM-Position des Debug-Fonts (von der IDE fuer Texturen reserviert) */
#define GFX_FONT_X 960
#define GFX_FONT_Y 0

/* Eine in den VRAM geladene Textur (aus einer TIM-Datei) */
typedef struct {
    u_short tpage;  /* Texture Page (fuer Primitive) */
    u_short clut;   /* Farbtabelle, 0 bei 16 bpp     */
    u_char  u, v;   /* Position innerhalb der Texture Page */
    u_short w, h;   /* Groesse in Pixeln              */
    u_char  mode;   /* 0 = 4 bpp, 1 = 8 bpp, 2 = 16 bpp */
} GfxTexture;

void     gfx_init(int pal);
void     gfx_set_clear_color(u_char r, u_char g, u_char b);
void     gfx_frame_end(void);
u_long  *gfx_ot(void);
int      gfx_frame_count(void);
/* Bildwiederholungen (VBlanks), die der letzte Frame gedauert hat: 1 = 60 fps (NTSC),
   2 = 30 fps ... Spiel-Logik so oft ausfuehren, dann bleibt das Tempo gleich. */
int      gfx_frame_vblanks(void);

/* Speicher fuer ein Primitive dieses Frames. Liefert 0, wenn der Puffer voll ist
   (dann das Primitive einfach weglassen). */
void    *gfx_alloc(int size);
/* Fuer schnelle Zeichenschleifen (r3d): den freien Rest des Puffers holen, selbst
   hineinschreiben (Groessen in ganzen Woertern) und danach mit gfx_prim_commit das neue
   Ende melden. Dazwischen kein gfx_alloc aufrufen. Spart je Primitive einen Aufruf. */
char    *gfx_prim_free(char **end);
void     gfx_prim_commit(char *next);
int      gfx_prim_used(void);       /* belegte Bytes im aktuellen Frame        */
int      gfx_prim_overflow(void);   /* Anzahl abgewiesener gfx_alloc im letzten Frame */

/* Eigener Textbereich fuer FntPrint(id, ...); liefert die Stream-ID */
int      gfx_text_open(int x, int y, int w, int h);
/* Stream-ID des bildschirmfuellenden Debug-Textbereichs (mit PSYQ geht auch FntPrint ohne ID) */
int      gfx_text_debug(void);

/* TIM aus dem Speicher (z. B. ASSET_PLAYER aus assets.h) in den VRAM laden */
int      gfx_load_tim(u_long *tim, GfxTexture *tex);

/* Pixeldaten in den VRAM kopieren und warten, bis sie dort sind. Wie LoadImage + DrawSync,
   aber mit PSn00bSDK auch fuer jede Bildgroesse sicher (siehe gfx.c). */
void     gfx_load_image(RECT *rect, u_long *data);

/* Zeichnen */
void     gfx_rect(int x, int y, int w, int h, u_char r, u_char g, u_char b, int z);
void     gfx_rect_alpha(int x, int y, int w, int h, u_char r, u_char g, u_char b, int z);
void     gfx_sprite(const GfxTexture *t, int x, int y, int z);
void     gfx_sprite_part(const GfxTexture *t, int x, int y, int u, int v, int w, int h, int z);
void     gfx_sprite_scaled(const GfxTexture *t, int x, int y, int w, int h, u_char r, u_char g, u_char b, int z);

#endif
