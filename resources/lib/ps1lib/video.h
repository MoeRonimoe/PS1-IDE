/*
 * video.h - STR-Videos von der CD abspielen (Teil von ps1lib, PS1 IDE)
 *
 *   static const VideoFile intro = VIDEO_INTRO;   // Makro aus assets.h (Asset-Typ "Video -> STR")
 *   video_play(&intro, PADRdown | PADstart);      // spielt das Video, X oder START bricht ab
 *
 * video_play() kehrt erst zurueck, wenn das Video zu Ende ist (oder abgebrochen wurde). Danach
 * zeichnet das Spiel wie gewohnt weiter. Der Ton des Videos laeuft ueber das CD-Laufwerk;
 * laufende XA-Musik (music.h) wird dafuer angehalten.
 *
 * Bild: 16 Bit Farbe, hoechstens 320x240 Pixel, kleinere Videos werden zentriert.
 * Die IDE erzeugt STR-Dateien aus MP4/AVI usw. (Codec v2, dekodieren PSYQ und PSn00bSDK).
 * Speicherbedarf waehrend des ganzen Programms: ca. 230 KB (Ringpuffer und Dekodierpuffer).
 * Laeuft nur von der CD (Ausfuehren mit CD-Image).
 * Lizenz: MIT
 */
#ifndef PS1LIB_VIDEO_H
#define PS1LIB_VIDEO_H

#include "sdk.h"

typedef struct {
    const char *file;     /* Dateiname auf der CD, z. B. "\\INTRO.STR;1" */
    int         width;    /* Bildgroesse in Pixeln                       */
    int         height;
    int         frames;   /* Anzahl Bilder, 0 = bis die Daten enden       */
} VideoFile;

#define VIDEO_DONE      0   /* bis zum Ende abgespielt        */
#define VIDEO_SKIPPED   1   /* mit einer Taste abgebrochen    */
#define VIDEO_NOT_FOUND (-1)

/* skipButtons: Tasten (PADRdown, PADstart ...), die das Video abbrechen, 0 = keine */
int video_play(const VideoFile *v, int skipButtons);

#endif
