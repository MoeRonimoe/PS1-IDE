/*
 * disc.h - Dateien von der CD laden und die CD wechseln (Teil von ps1lib, PS1 IDE)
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
 * Dateien sucht disc_find im Verzeichnis der CD (wie CdSearchFile). Anders als CdSearchFile
 * merkt es einen CD-Wechsel: disc_poll() liest das Verzeichnis neu, sobald eine andere CD im
 * Laufwerk liegt. music.c, video.c und disc_load suchen ihre Dateien damit.
 *
 * Spiele auf mehreren CDs (Projekteinstellung "Anzahl CDs"): Jede CD bekommt den Volume-Namen
 * DISC_VOLUME "_1", "_2", ... (Makros in assets.h). So erkennt das Spiel, welche CD eingelegt ist:
 *
 *   music_stop();                                     // das Laufwerk wird gebraucht
 *   while (disc_poll(DISC_VOLUME) != 2) {             // jedes Bild aufrufen, wartet nie
 *       ... "Bitte CD 2 einlegen" zeichnen ...
 *   }
 *   // ab hier kommen alle Dateien von CD 2
 *
 * Das Laufwerk kann nur eines: Musik streamen oder Dateien lesen. Vor disc_load und waehrend
 * disc_poll music_stop().
 * Laeuft nur von der CD (Ausfuehren mit CD-Image), nicht beim Laden der EXE allein.
 * Lizenz: MIT
 */
#ifndef PS1LIB_DISC_H
#define PS1LIB_DISC_H

#include "sdk.h"
#ifdef PSN00BSDK
#include <psxcd.h>
#else
#include <libcd.h>
#endif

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

/* Datei suchen: 1 = gefunden (fp->pos und fp->size gesetzt), 0 = nicht da. Unterordner mit
 * "\\ORDNER\\DATEI.BIN;1"; ";1" darf fehlen, Gross- und Kleinschreibung zaehlt nicht. */
int  disc_find(const char *name, CdlFILE *fp);
/* das Verzeichnis beim naechsten disc_find neu lesen (disc_poll ruft das selbst auf) */
void disc_changed(void);

/* ---- mehrere CDs ------------------------------------------------------------------------- */
#define DISC_NONE   0       /* keine lesbare CD (Laufwerk leer, laeuft gerade an)            */
#define DISC_OTHER  (-1)    /* eine fremde CD                                                */
#define DISC_OPEN   (-2)    /* der Deckel ist offen                                          */

/* Welche CD liegt im Laufwerk? Einmal pro Bild aufrufen: schaut zweimal pro Sekunde nach und
 * wartet nie (bis zur ersten Antwort kommt DISC_NONE). Ergebnis: Nummer der CD (1, 2, ...),
 * DISC_NONE, DISC_OTHER oder DISC_OPEN. volume = DISC_VOLUME aus assets.h. Eine CD ohne "_n"
 * am Namen (Projekt mit einer CD) zaehlt als 1. Liegt eine andere CD ein als beim letzten Mal,
 * wird das Verzeichnis neu gelesen. */
int disc_poll(const char *volume);
/* dasselbe, aber wartet auf die Antwort (fuer den Start, z. B. "mit CD 2 gebootet?") */
int disc_number(const char *volume);

#endif
