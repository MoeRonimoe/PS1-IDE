/*
 * hud.h - Anzeigen fuer Spiele (Teil von ps1lib, PS1 IDE)
 *
 * Tacho / Drehzahlmesser, Balken, Rahmen und Ziffern ohne Textur - nur mit
 * Linien und Polygonen gezeichnet, also ohne zusaetzlichen VRAM.
 *
 *   hud_gauge(260, 196, 44, speed, 200, 160, 1);   // Tacho unten rechts
 *   hud_number(234, 214, speed, 3, 255, 255, 255, 1);
 *
 * z = OT-Eintrag (0 = ganz vorne). Mit r3d bleiben 0..R3D_OT_FIRST-1 fuer das HUD frei.
 * Lizenz: MIT
 */
#ifndef PS1LIB_HUD_H
#define PS1LIB_HUD_H

#include "gfx.h"

/* Rundinstrument: value 0..max, ab red rote Skala (0 = keine). 270 Grad Skala. */
void hud_gauge(int cx, int cy, int radius, int value, int max, int red, int z);
/* Balken (z. B. Energie, Turbo): Rahmen + gefuellter Anteil */
void hud_bar(int x, int y, int w, int h, int value, int max, u_char r, u_char g, u_char b, int z);
/* halbtransparenter dunkler Kasten als Hintergrund fuer Text */
void hud_panel(int x, int y, int w, int h, int z);
/* grosse Ziffern im 7-Segment-Stil (digits Stellen, rechtsbuendig), Hoehe 14 Pixel */
void hud_number(int x, int y, int value, int digits, u_char r, u_char g, u_char b, int z);
/* Kompass/Richtungspfeil: angle 0..4096, 0 = nach oben */
void hud_arrow(int cx, int cy, int size, int angle, u_char r, u_char g, u_char b, int z);
/* Linie */
void hud_line(int x0, int y0, int x1, int y1, u_char r, u_char g, u_char b, int z);

#endif
