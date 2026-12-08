/*
 * disc.h - Dateien von der CD in den Arbeitsspeicher laden (Teil von ps1lib, PS1 IDE)
 *
 *   static u_long buf[DISC_BUFFER_WORDS(90000)];       // Platz fuer bis zu 90000 Bytes
 *   disc_init();                                       // einmal beim Start
 *   long n = disc_load(DISC_LEVEL1, buf, sizeof(buf)); // Makro aus assets.h ("Auf die CD")
 *   if (n < 0) ...                                     // DISC_NOT_FOUND / DISC_TOO_BIG / DISC_ERROR
 *
 * Gelesen wird immer in ganzen Sektoren zu 2048 Bytes. Der Puffer muss deshalb auf volle
 * Sektoren aufgerundet sein (DISC_BUFFER_WORDS rechnet das aus), sonst lehnt disc_load die Datei
 * mit DISC_TOO_BIG ab. disc_load wartet, bis alles gelesen ist (doppelte Geschwindigkeit:
 * etwa 300 KB pro Sekunde plus Suchzeit), also am besten hinter einer Blende oder einem
 * Ladebildschirm aufrufen.
 *
 * Das Laufwerk kann nur eines: Musik streamen oder Dateien lesen. Vor disc_load music_stop().
 * Laeuft nur von der CD (Ausfuehren mit CD-Image), nicht beim Laden der EXE allein.
 * Lizenz: MIT
 */
#ifndef PS1LIB_DISC_H
#define PS1LIB_DISC_H

#include "sdk.h"

#define DISC_SECTOR    2048
/* Groesse eines u_long-Puffers fuer eine Datei mit bytes Bytes (auf Sektoren aufgerundet) */
#define DISC_BUFFER_WORDS(bytes) ((((bytes) + DISC_SECTOR - 1) / DISC_SECTOR) * (DISC_SECTOR / 4))

#define DISC_NOT_FOUND (-1)   /* Datei nicht im CD-Verzeichnis                 */
#define DISC_TOO_BIG   (-2)   /* Puffer zu klein (mit ganzen Sektoren gerechnet) */
#define DISC_ERROR     (-3)   /* Lesefehler (nach mehreren Versuchen)            */

void disc_init(void);
/* Dateigroesse in Bytes oder DISC_NOT_FOUND. name wie in assets.h: "\\LEVEL1.TIM;1" */
long disc_size(const char *name);
/* Datei nach buf laden (bufBytes = Groesse des Puffers). Liefert die Dateigroesse oder < 0. */
long disc_load(const char *name, void *buf, long bufBytes);

#endif
