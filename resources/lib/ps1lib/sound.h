/*
 * sound.h - Soundeffekte (VAG) abspielen (Teil von ps1lib, PS1 IDE)
 *
 *   static SoundSample jump;
 *   sound_init();                                      // einmal beim Start
 *   sound_load_vag((u_char *)ASSET_JUMP, &jump);       // VAG-Asset in den Soundspeicher
 *   sound_play(&jump, 0, 0x3fff);                      // Stimme 0..23, Lautstaerke 0..0x3fff
 *   sound_fx(&jump, 0x3fff);                           // naechste freie Effekt-Stimme (0..7)
 *
 * Endlos-Sounds (z. B. Motor): Asset-Option "In Schleife abspielen" setzen, auf einer eigenen
 * Stimme ab SOUND_FX_VOICES starten und mit sound_set_speed() die Tonhoehe aendern
 * (4096 = Originalgeschwindigkeit, 8192 = doppelt so schnell/eine Oktave hoeher).
 *
 * VAG-Dateien erzeugt die IDE aus WAV/MP3 (Asset-Typ "Soundeffekt -> VAG").
 * Lizenz: MIT
 */
#ifndef PS1LIB_SOUND_H
#define PS1LIB_SOUND_H

#include "sdk.h"

#define SOUND_MAX_SAMPLES 32   /* maximale Anzahl geladener Samples          */
#define SOUND_FX_VOICES   8    /* Stimmen 0..7 fuer sound_fx(), Rest frei     */

typedef struct {
    u_long  addr;   /* Adresse im SPU-RAM                 */
    u_long  size;   /* Groesse der Sampledaten in Byte    */
    u_short pitch;  /* 4096 = 44100 Hz                    */
} SoundSample;

void sound_init(void);
int  sound_load_vag(const u_char *vag, SoundSample *out);   /* 0 = ok, -1 = Fehler */
void sound_play(const SoundSample *s, int voice, int volume);
void sound_stop(int voice);
int  sound_fx(const SoundSample *s, int volume);             /* liefert die benutzte Stimme */
void sound_set_pitch(int voice, int pitch);                  /* SPU-Wert: 4096 = 44100 Hz   */
void sound_set_speed(int voice, const SoundSample *s, int speed); /* 4096 = Original      */
void sound_set_volume(int voice, int left, int right);       /* 0..0x3fff                   */
/* Rohdaten (SPU-ADPCM ohne Header) in den Soundspeicher, z. B. fuer seq.h: Adresse oder 0 = voll */
u_long sound_upload(const u_char *data, u_long size);

#endif
