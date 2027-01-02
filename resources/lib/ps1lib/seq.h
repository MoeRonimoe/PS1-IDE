/*
 * seq.h - Musik aus SoundFont und MIDI auf dem Soundchip (Teil von ps1lib, PS1 IDE)
 *
 *   static SeqBank bank;
 *   sound_init();                                              // einmal beim Start
 *   seq_load_bank((const u_char *)ASSET_INSTRUMENTE, &bank);  // Samples in den Soundspeicher
 *   seq_play((const u_char *)ASSET_TITEL, &bank, 1);          // 1 = endlos wiederholen
 *   ...
 *   seq_update();                                              // einmal pro Bild
 *
 * Die Instrumente kommen aus einem SoundFont (Asset-Typ "SoundFont (SF2) -> Instrumente"), die
 * Songs aus MIDI-Dateien (Asset-Typ "MIDI -> Song"). Die Musik spielt der Soundchip selbst aus
 * dem Soundspeicher: sie braucht keine CD und kaum Rechenzeit (seq_update liest nur die Noten).
 * Die Soundeffekte (sound.h) laufen parallel auf den Stimmen 0..7, die Musik nimmt sich
 * standardmaessig die Stimmen 8..23 (seq_voices). Kanal 10 spielt wie bei MIDI das Schlagzeug.
 *
 * Schleifen: Marker "loopStart" und "loopEnd" im MIDI (oder Controller 111 als Anfang), sonst
 * wiederholt sich das ganze Stueck. Fuer Spiele im Takt meldet seq_events() jeden Schlag
 * (SEQ_EV_BEAT, SEQ_EV_BAR am Taktanfang) und jeden Marker im MIDI (SEQ_EV_MARK, seq_mark()).
 * seq_note_on() spielt einzelne Noten mit den Instrumenten, z. B. fuer Jingles oder Effekte.
 * Lizenz: MIT
 */
#ifndef PS1LIB_SEQ_H
#define PS1LIB_SEQ_H

#include "sdk.h"

#define SEQ_EV_BEAT  1      /* ein Schlag (seq_beat(): 0 = erster im Takt)       */
#define SEQ_EV_BAR   2      /* ein neuer Takt                                    */
#define SEQ_EV_MARK  4      /* ein Marker aus dem MIDI (seq_mark(): Nummer)       */
#define SEQ_EV_LOOP  8      /* zurueck zum Schleifenanfang                        */
#define SEQ_EV_END   16     /* das Stueck ist zu Ende (ohne Schleife)             */

typedef struct {
    const u_char *data;     /* die Bank (Asset)                                   */
    u_long        spu;      /* Adresse der Samples im Soundspeicher               */
    int           presets;  /* Anzahl der Instrumente                             */
} SeqBank;

/* Samples der Bank in den Soundspeicher: 0 = ok, -1 = keine Bank, -2 = Soundspeicher voll */
int  seq_load_bank(const u_char *data, SeqBank *b);
/* Stimmen fuer die Musik: first..first+count-1 (Standard 8, 16; hoechstens 24 insgesamt) */
void seq_voices(int first, int count);

int  seq_play(const u_char *song, const SeqBank *b, int loop);   /* 0 = ok, -1 = kein Song */
void seq_stop(void);                  /* Noten klingen aus                               */
void seq_pause(void);
void seq_resume(void);
void seq_update(void);                /* einmal pro Bild aufrufen                        */
int  seq_playing(void);               /* 1 = ein Stueck laeuft (auch pausiert)           */

void seq_volume(int volume);          /* 0..0x3fff, Start: 0x3fff                        */
void seq_fade(int volume, int frames);/* sanft zur Lautstaerke; bei 0 haelt es danach an  */
void seq_speed(int speed);            /* Tempo: 4096 = wie im Song, 8192 = doppelt       */
void seq_transpose(int semitones);    /* alle Noten hoeher oder tiefer (ohne Schlagzeug)  */
/* Lautstaerke eines MIDI-Kanals 0..15 als Faktor 0..127 (127 = wie im Song), z. B. um
   Ebenen der Musik ein- und auszublenden */
void seq_channel_volume(int channel, int volume);

long seq_time(void);                  /* Position im Stueck in ms                        */
int  seq_events(void);                /* SEQ_EV_... seit dem letzten seq_update          */
int  seq_beat(void);                  /* Schlag im Takt (0 = erster)                     */
long seq_beats(void);                 /* Schlaege seit dem Start                         */
int  seq_mark(void);                  /* Nummer des letzten Markers                      */
int  seq_bpm(void);                   /* Tempo am Anfang des Stuecks                     */

/* eine Note mit einem Instrument der Bank (bank 0 = Instrumente, 128 = Schlagzeug), pan
   0..127 (64 = Mitte); liefert die Stimme (fuer seq_note_off) oder -1 */
int  seq_note_on(const SeqBank *b, int bank, int program, int key, int velocity, int pan);
void seq_note_off(int voice);

#endif
