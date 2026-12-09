/*
 * pano.h - Rundum-Panorama als Hintergrund fuer 3D-Szenen (Teil von ps1lib, PS1 IDE)
 *
 * Ferne Berge, Himmel und Wolken als ein einziges 360-Grad-Bild statt als Polygone: das Bild
 * dreht sich mit der Kamera mit und sitzt immer am Horizont. Davor zeichnest du die Szene ganz
 * normal mit r3d (Boden, Figuren, nahe Objekte). So sehen viele 3D-Kampfspiele der Zeit aus.
 *
 * Das Rundum-Bild ist z. B. 1536 x 128 Pixel gross (gerendert in Blender mit einer Panorama-
 * Kamera, links = Blick nach +z, ein Viertel weiter = Blick nach +x). So breit passt es nicht am
 * Stueck in den VRAM, deshalb liegt es in Baendern untereinander in einer TIM: 2 Baender a
 * 768 x 128 ergeben ein Bild von 768 x 256. Die TIM darf im VRAM nicht ueber eine 256er-Zeile
 * gehen (z. B. Platzierung "manuell" bei y = 0 oder 256).
 *
 *   static Pano sky;
 *   pano_init(&sky, (u_long *)ASSET_PANO, 2, 104);   // 2 Baender, Horizont in Zeile 104
 *   r3d_set_projection(pano_projection(&sky));       // Brennweite passend zur Bildbreite
 *   ...
 *   r3d_camera_lookat(&eye, &target);                // jedes Bild: erst die Kamera,
 *   pano_draw(&sky);                                 // dann das Panorama (ganz hinten in der OT)
 *
 * Passt die Brennweite nicht zur Bildbreite, laeuft das Panorama beim Drehen schneller oder
 * langsamer als die 3D-Szene. Fuer ein Bild mit Breite B gilt: Brennweite = B / (2 * Pi).
 * Kamera-Rollen (Neigung zur Seite) beachtet pano_draw nicht.
 * Lizenz: MIT
 */
#ifndef PS1LIB_PANO_H
#define PS1LIB_PANO_H

#include "r3d.h"

typedef struct {
    u_short clut;
    int     mode;        /* 0 = 4 bpp, 1 = 8 bpp, 2 = 16 bpp */
    int     baseX, baseY;/* VRAM: Beginn der ersten Page, Versatz des Bildes darin (in Texeln) */
    int     offU, offV;
    int     width;       /* ganzes Rundum-Bild in Pixeln (= 360 Grad) */
    int     bandW;       /* Breite eines Bandes = Breite der TIM */
    int     height;      /* Hoehe eines Bandes */
    int     bands;
    int     horizon;     /* Zeile im Band, die auf dem Horizont liegt */
    u_char  top[3];      /* Farbe ueber dem Bild (Mittel der obersten Zeile)  */
    u_char  bottom[3];   /* Farbe unter dem Bild (Mittel der untersten Zeile) */
    int     lastX, lastY;/* zuletzt gezeichnet: Spalte in der Bildmitte, Horizont auf dem Schirm */
} Pano;

/* TIM laden (in den VRAM) und auswerten; bands = Anzahl Baender untereinander.
   0 = ok, -1 = keine gueltige TIM */
int  pano_init(Pano *p, u_long *tim, int bands, int horizonRow);
/* Brennweite, bei der Panorama und 3D-Szene gleich schnell drehen (fuer r3d_set_projection) */
int  pano_projection(const Pano *p);
/* Farben ueber und unter dem Bild selbst festlegen (sonst aus dem Bild genommen) */
void pano_fill_colors(Pano *p, u_char tr, u_char tg, u_char tb, u_char br, u_char bg, u_char bb);
/* Panorama passend zur aktuellen r3d-Kamera ganz hinten in die OT legen */
void pano_draw(Pano *p);
/* Horizont auf dem Bildschirm (y) fuer die aktuelle Kamera, z. B. fuer Nebel oder Sonne */
int  pano_horizon_y(void);

#endif
