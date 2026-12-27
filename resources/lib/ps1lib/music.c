/*
 * music.c - XA-Musik von der CD streamen (Teil von ps1lib, PS1 IDE)
 *
 * Ablauf: CdlSetfilter waehlt File/Channel, CdlSetmode schaltet doppelte Geschwindigkeit und
 * XA-Wiedergabe ein, CdlReadS liest ab dem Dateianfang. Audio-Sektoren gehen direkt an den
 * Soundchip. Am Ende der Datei steht ein Daten-Sektor (von der IDE angehaengt): den meldet das
 * Laufwerk der CPU (CdReadyCallback), dann springt music_update() zum Anfang zurueck.
 * libcd (PSYQ) und psxcd (PSn00bSDK) sind hier fast gleich, nur die CD-Lautstaerke im
 * Soundchip wird unterschiedlich gesetzt.
 * Lizenz: MIT
 */
#include "sound.h"
#include "music.h"
#include "disc.h"
#ifdef PSN00BSDK
#include <psxcd.h>
#include <psxspu.h>
typedef CdlIntrResult CdIntr;
#else
#include <libcd.h>
#include <libspu.h>
typedef u_char CdIntr;
#endif

#define STATE_STOPPED 0
#define STATE_PLAYING 1
#define STATE_PAUSED  2

static int          s_state;
static int          s_loop;
static long         s_start, s_end, s_resume;   /* Sektornummern (LBA) */
static int          s_volume = 0x3fff;
static int          s_ready;
static int          s_poll;
static volatile int s_ended;

/* Uhr fuer music_time(): letzte gemessene CD-Position und der VBlank-Zaehler dazu */
static long s_syncLba, s_syncV, s_lastMs, s_waitLba, s_staleLba;
static int  s_synced;

static void set_cd_volume(int v)
{
#ifdef PSN00BSDK
    SpuSetCommonCDVolume(v * 2, v * 2);   /* 0..0x7ffe */
    SPU_CTRL |= 0x0001;                   /* CD-Ton in den Soundchip mischen */
#else
    SpuCommonAttr attr;

    attr.mask            = SPU_COMMON_CDVOLL | SPU_COMMON_CDVOLR | SPU_COMMON_CDMIX;
    attr.cd.volume.left  = v * 2;   /* 0..0x7ffe */
    attr.cd.volume.right = v * 2;
    attr.cd.mix          = SPU_ON;
    SpuSetCommonAttr(&attr);
#endif
}

/* Laeuft im Interrupt: im XA-Modus kommen hier nur Daten-Sektoren (Ende-Markierung oder die
 * naechste Datei) und Lesefehler an. Nur merken, music_update() erledigt den Rest. */
static void ready_cb(CdIntr intr, u_char *result)
{
    (void)intr;
    (void)result;
    if (s_state == STATE_PLAYING) s_ended = 1;
}

static long read_lba(void);

static void start_read(long lba)
{
    CdlLOC loc;

    /* music_time() wartet, bis das Laufwerk wirklich an der neuen Stelle liest: bis dahin meldet
     * es noch die alte Position (s_staleLba) */
    s_staleLba = read_lba();
    s_waitLba  = lba;
    s_synced   = 0;
    CdIntToPos(lba, &loc);
    CdControl(CdlSetloc, (u_char *)&loc, 0);
    CdControlF(CdlReadS, 0);
    s_ended = 0;
    s_poll  = 0;
}

/* aktuelle Lesekopf-Position (LBA), -1 = unbekannt */
static long read_lba(void)
{
    u_char r[8];
    CdlLOC loc;

    if (!CdControl(CdlGetlocP, 0, r)) return -1;
    loc.minute = r[5];
    loc.second = r[6];
    loc.sector = r[7];
    loc.track  = 0;
    return CdPosToInt(&loc);
}

void music_init(void)
{
    CdlATV atv;

    if (s_ready) return;   /* nur einmal noetig (video_play ruft es auch auf) */
    s_ready = 1;
    sound_init();   /* Soundchip vorbereiten (falls noch nicht geschehen) */
    disc_init();    /* CdInit, nur einmal (disc.c) */
    /* Achtung: die Kommentare in libcd.h vertauschen val2 und val3. Tatsaechlich gilt:
     * val0 = links->links, val1 = links->rechts, val2 = rechts->rechts, val3 = rechts->links */
    atv.val0 = 0x80;   /* 0x80 = 100 % */
    atv.val1 = 0x00;
    atv.val2 = 0x80;
    atv.val3 = 0x00;
    CdMix(&atv);
    set_cd_volume(s_volume);
}

int music_play(const XaTrack *t, int loop)
{
    CdlFILE   fp;
    CdlFILTER filter;
    u_char    mode = CdlModeSpeed | CdlModeRT | CdlModeSF;

    s_state = STATE_STOPPED;
    CdControlB(CdlPause, 0, 0);
    if (!disc_find(t->file, &fp)) return -1;   /* merkt auch einen CD-Wechsel (disc.h) */

    s_start = CdPosToInt(&fp.pos);
    s_lastMs = 0;
    s_end   = s_start + (t->sectors > 0 ? t->sectors : (long)((fp.size + 2047) / 2048));
    s_loop  = loop;

    filter.file = t->xaFile;
    filter.chan = t->xaChannel;
    filter.pad  = 0;
    CdControlB(CdlSetfilter, (u_char *)&filter, 0);
    CdControlB(CdlSetmode, &mode, 0);
    VSync(3);   /* Laufwerk braucht einen Moment fuer den Geschwindigkeitswechsel */

    CdReadyCallback(ready_cb);
    s_state = STATE_PLAYING;
    start_read(s_start);
    return 0;
}

void music_stop(void)
{
    if (s_state == STATE_STOPPED) return;
    s_state = STATE_STOPPED;
    CdControlF(CdlPause, 0);
    CdReadyCallback(0);
}

void music_pause(void)
{
    if (s_state != STATE_PLAYING) return;
    s_resume = read_lba();
    s_state  = STATE_PAUSED;
    CdControlF(CdlPause, 0);
}

void music_resume(void)
{
    if (s_state != STATE_PAUSED) return;
    s_state = STATE_PLAYING;
    start_read(s_resume > s_start && s_resume < s_end ? s_resume : s_start);
}

void music_update(void)
{
    long lba;

    if (s_state != STATE_PLAYING) return;

    /* Ersatz fuer XA-Dateien ohne Ende-Markierung: etwa jede halbe Sekunde die Position pruefen */
    if (!s_ended && ++s_poll >= 30) {
        s_poll = 0;
        lba = read_lba();
        if (lba >= s_end) s_ended = 1;
    }
    if (!s_ended) return;

    if (s_loop) {
        s_lastMs = 0;
        start_read(s_start);
    } else {
        music_stop();
    }
}

int music_playing(void)
{
    return s_state == STATE_PLAYING;
}

void music_volume(int volume)
{
    if (volume < 0) volume = 0;
    if (volume > 0x3fff) volume = 0x3fff;
    s_volume = volume;
    set_cd_volume(volume);
}

/* Sektoren in Millisekunden: doppelte Geschwindigkeit = 150 Sektoren pro Sekunde */
#define SECTOR_MS(n) ((n) * 20 / 3)

long music_time(void)
{
    long v, lba, ms;
    int  hz;

    if (s_state != STATE_PLAYING) return s_lastMs;
    v = VSync(-1);
    /* die CD-Position nur alle 10 Bilder abfragen (das Kommando wartet auf das Laufwerk), bis
     * zur ersten gueltigen Antwort nach dem Start aber in jedem Bild */
    if (!s_synced || v - s_syncV >= 10) {
        lba = read_lba();
        if (lba >= s_waitLba && lba < s_end && (s_synced || (lba != s_staleLba && lba < s_waitLba + 300))) {
            s_syncLba = lba;
            s_syncV   = v;
            s_synced  = 1;
        }
    }
    if (!s_synced) return s_lastMs;      /* die CD laeuft noch an */
    hz = GetVideoMode() == MODE_PAL ? 50 : 60;
    ms = SECTOR_MS(s_syncLba - s_start) + (v - s_syncV) * 1000 / hz;
    if (ms > s_lastMs) s_lastMs = ms;    /* nie rueckwaerts: kleine Korrekturen werden ein Halt */
    return s_lastMs;
}

long music_position(void)
{
    long lba;

    if (s_state == STATE_STOPPED) return 0;
    if (s_state == STATE_PAUSED) return s_resume - s_start;
    lba = read_lba();
    return lba < s_start ? 0 : lba - s_start;
}
