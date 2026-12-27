/*
 * music.h - XA-Musik von der CD streamen (Teil von ps1lib, PS1 IDE)
 *
 *   static XaTrack song = XATRACK_MUSIC;   // Makro aus assets.h (Asset-Typ "Musik -> XA")
 *   music_init();                          // einmal beim Start (ruft sound_init() mit auf)
 *   music_play(&song, 1);                  // 1 = endlos wiederholen, 0 = einmal
 *   ...
 *   music_update();                        // einmal pro Bild, z. B. vor VSync()
 *
 * Die Musik laeuft ohne CPU-Last: das CD-Laufwerk dekodiert XA selbst und gibt den Ton an den
 * Soundchip weiter. Sie braucht keinen Soundspeicher, die Soundeffekte (sound.h) laufen parallel.
 * Die IDE verteilt die Sektoren beim Konvertieren passend auf der CD ("Interleaving").
 *
 * Fuer Rhythmusspiele: music_time() liefert die Zeit im Stueck in Millisekunden, passend zu dem,
 * was gerade aus dem Laufwerk kommt (auch wenn das Anlaufen der CD dauert oder ein Bild ruckelt).
 *
 * Das Laufwerk kann nur eines: Musik streamen oder Dateien laden. Vor CdRead()/CdReadFile()
 * music_stop() aufrufen und die Musik danach wieder starten.
 * Laeuft nur von der CD (Ausfuehren mit CD-Image), nicht beim Laden der EXE allein.
 * Lizenz: MIT
 */
#ifndef PS1LIB_MUSIC_H
#define PS1LIB_MUSIC_H

#include "sdk.h"

typedef struct {
    const char *file;     /* Dateiname auf der CD, z. B. "\\MUSIC.XA;1"           */
    u_char      xaFile;   /* XA-File-Nummer (Asset-Option, meist 1)               */
    u_char      xaChannel;/* XA-Channel 0..31                                     */
    long        sectors;  /* Laenge in Sektoren, 0 = Groesse aus dem Verzeichnis   */
} XaTrack;

void music_init(void);
int  music_play(const XaTrack *t, int loop);   /* 0 = ok, -1 = Datei nicht gefunden */
void music_stop(void);
void music_pause(void);
void music_resume(void);
void music_update(void);                      /* einmal pro Bild aufrufen          */
int  music_playing(void);                     /* 1 = spielt gerade                 */
void music_volume(int volume);                /* 0..0x3fff, Start: 0x3fff          */
long music_position(void);                    /* gespielte Sektoren seit dem Start */
long music_time(void);                        /* Zeit im Stueck in ms (0 bis die CD laeuft) */

#endif
