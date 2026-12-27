/*
 * video.c - STR-Videos von der CD abspielen (Teil von ps1lib, PS1 IDE)
 *
 * Ablauf pro Bild:
 *   1. Das Laufwerk liest die Datei, ein komprimiertes Bild verteilt sich auf mehrere Sektoren.
 *      PSYQ: libcd sammelt sie im Ringpuffer (CdRead2 mit CdlModeStream), StGetNext() liefert
 *      ein vollstaendiges Bild. PSn00bSDK: der CD-Interrupt (cd_ready) holt jeden Sektor ab
 *      und setzt die Bilder selbst zusammen (drei Puffer: wird gefuellt, fertig, in Arbeit).
 *   2. DecDCTvlc() entpackt den Bitstrom (Software) in Lauflaengen-Codes.
 *   3. Der Bild-Dekoder (MDEC) rechnet daraus Pixel: DecDCTin() schickt die Codes hin,
 *      DecDCTout() holt jeweils einen 16 Pixel breiten Streifen ab, LoadImage() kopiert ihn
 *      in den Bildspeicher, der gerade nicht angezeigt wird.
 *   4. Nach dem letzten Streifen wird auf diesen Puffer umgeschaltet.
 * Audio-Sektoren im Datenstrom spielt das Laufwerk selbst ab (CdlModeRT).
 * Lizenz: MIT
 */
#include "gfx.h"
#include "pad.h"
#include "music.h"
#include "disc.h"
#include "video.h"
#ifdef PSN00BSDK
#include <psxcd.h>
#include <psxpress.h>
#else
#include <libcd.h>
#include <libpress.h>
#endif

#define MAX_W        GFX_SCREEN_W
#define MAX_H        GFX_SCREEN_H
#define VLC_WORDS    (MAX_W * MAX_H / 2)                 /* 150 KB entpackte Codes    */
#define SLICE_WORDS  (16 * MAX_H / 2)                    /* ein Streifen, 16 Bit/Pixel */
#define DCT_16BIT    2                                    /* 16 Bit Farbe (+ STP-Bit)   */
#define TIMEOUT      120                                  /* VBlanks ohne neues Bild    */

static u_long s_vlc[VLC_WORDS];
static u_long s_slice[SLICE_WORDS];

#ifdef PSN00BSDK

#define CHUNK_WORDS  (2016 / 4)       /* Bilddaten in einem Video-Sektor (nach dem Kopf) */
#define MAX_CHUNKS   16               /* hoechstens 31 KB pro komprimiertem Bild          */
#define NBUF         3

/* Kopf jedes Video-Sektors einer STR-Datei (32 Byte) */
typedef struct {
    u_short magic;                    /* 0x0160                         */
    u_short type;                     /* 0x8001 = Bilddaten fuer den MDEC */
    u_short chunk, chunks;            /* Sektor im Bild, Sektoren pro Bild */
    u_long  frame;                    /* Bildnummer ab 1                */
    u_long  bytes;
    u_short width, height;
    u_long  rest[3];
} StrSector;

static StrSector    s_head;
static u_long       s_bs[NBUF][MAX_CHUNKS * CHUNK_WORDS];
static long         s_bsFrame[NBUF];
static long         s_frameNo;
static int          s_chunksLeft;
static volatile int s_fill, s_ready, s_busy, s_end, s_pending, s_mdecOut;

/* einen Sektor abholen und an seinen Platz im Bild legen (im Interrupt oder gesperrt) */
static void take_sector(void)
{
    int i;

    CdGetSector(&s_head, sizeof(s_head) / 4);
    if (s_head.magic != 0x0160) {                         /* keine Videodaten mehr */
        s_end = 1;
        return;
    }
    if (s_head.type != 0x8001) return;
    if ((long)s_head.frame < s_frameNo) {                 /* Zaehler springt zurueck: andere Datei */
        s_end = 1;
        return;
    }
    if ((long)s_head.frame != s_frameNo) {                /* neues Bild; ein unvollstaendiges verfaellt */
        s_frameNo    = s_head.frame;
        s_chunksLeft = s_head.chunks <= MAX_CHUNKS ? s_head.chunks : 0;
    }
    if (s_chunksLeft <= 0 || s_head.chunk >= MAX_CHUNKS) return;
    CdGetSector(&s_bs[s_fill][s_head.chunk * CHUNK_WORDS], CHUNK_WORDS);
    if (--s_chunksLeft) return;

    /* Bild vollstaendig: als fertig melden und einen freien Puffer zum Fuellen nehmen */
    s_bsFrame[s_fill] = s_frameNo;
    s_ready = s_fill;
    for (i = 0; i < NBUF; i++) {
        if (i != s_ready && i != s_busy) {
            s_fill = i;
            break;
        }
    }
}

static void cd_ready(CdlIntrResult r, u_char *result)
{
    (void)result;
    if (r != CdlDataReady) return;
    /* CD-DMA und MDEC-Ausgabe duerfen nicht gleichzeitig laufen: dann spaeter abholen */
    if (s_mdecOut) s_pending = 1;
    else take_sector();
}

/* nachgeholte Sektoren abholen (zwischen den Streifen) */
static void take_pending(void)
{
    EnterCriticalSection();
    if (s_pending) {
        s_pending = 0;
        take_sector();
    }
    ExitCriticalSection();
}

/* der Bitstrom-Entpacker von PSn00bSDK rechnet mit dem GTE: ggf. einschalten */
static void need_gte(void)
{
    u_long sr;
    __asm__ volatile("mfc0 %0, $12" : "=r"(sr));
    if (!(sr & (1UL << 30))) InitGeom();
}

static void clear_vram(int x, int y, int w, int h)
{
    FILL f;
    setFill(&f);
    setXY0(&f, x, y);
    setWH(&f, w, h);
    setRGB0(&f, 0, 0, 0);
    DrawPrim((const uint32_t *)&f);
    DrawSync(0);
}

#else

#define RING_SECTORS 32                                  /* 64 KB Ringpuffer          */
static u_long s_ring[RING_SECTORS * SECTOR_SIZE];

#endif

/* ein Bild aus s_vlc dekodieren und an (x, y) in den Bildspeicher legen */
static void decode_frame(int x, int y, int w, int h)
{
    RECT slice;

    setRECT(&slice, x, y, 16, h);
    DecDCTin(s_vlc, DCT_16BIT);
    for (; slice.x < x + w; slice.x += 16) {
#ifdef PSN00BSDK
        s_mdecOut = 1;
        DecDCTout(s_slice, 16 * h / 2);
        DecDCToutSync(0);
        s_mdecOut = 0;
        take_pending();
#else
        DecDCTout(s_slice, 16 * h / 2);
        DecDCToutSync(0);
#endif
        LoadImage(&slice, s_slice);
        DrawSync(0);
    }
}

int video_play(const VideoFile *v, int skipButtons)
{
    CdlFILE  fp;
    DISPENV  disp[2];
    u_char   mode = CdlModeSpeed;
    int      w, h, x, y, i, back, deadline, frameNo;
    int      result = VIDEO_DONE;
#ifdef PSN00BSDK
    VLC_Context vlc;
    int      buf;
#else
    RECT     clear;
    u_long  *frame;
    u_long  *header;
    int      lastNo = 0;
#endif

    /* der MDEC arbeitet in 16x16-Bloecken: Groesse auf 16 runden und begrenzen */
    w = (v->width + 15) & ~15;
    h = (v->height + 15) & ~15;
    if (w > MAX_W) w = MAX_W;
    if (h > MAX_H) h = MAX_H;
    x = (MAX_W - w) / 2;
    y = (MAX_H - h) / 2;

    music_init();                 /* CD-Ton an den Soundchip (nur beim ersten Mal) */
    music_stop();                 /* das Laufwerk wird fuer das Video gebraucht    */
    if (!disc_find(v->file, &fp)) return VIDEO_NOT_FOUND;

    /* zwei Anzeigepuffer wie bei gfx: oben (0,0) und unten (0,240), beide schwarz */
    for (i = 0; i < 2; i++) {
        SetDefDispEnv(&disp[i], 0, i * MAX_H, MAX_W, MAX_H);
#ifndef PSN00BSDK
        if (GetVideoMode() == MODE_PAL) disp[i].screen.y += 8;
#endif
    }
    DrawSync(0);
#ifdef PSN00BSDK
    clear_vram(0, 0, MAX_W, MAX_H * 2);
#else
    setRECT(&clear, 0, 0, MAX_W, MAX_H * 2);
    ClearImage(&clear, 0, 0, 0);
    DrawSync(0);
#endif
    back = 1;

    DecDCTReset(0);
#ifdef PSN00BSDK
    need_gte();
    s_frameNo = 0;
    s_chunksLeft = 0;
    s_fill = 0;
    s_ready = s_busy = -1;
    s_end = s_pending = s_mdecOut = 0;
    EnterCriticalSection();
    CdReadyCallback(cd_ready);
    ExitCriticalSection();
    mode = CdlModeSpeed | CdlModeRT;
    CdControlB(CdlSetmode, &mode, 0);
    CdControl(CdlReadS, &fp.pos, 0);
#else
    StSetRing(s_ring, RING_SECTORS);
    /* 0 = 16 Bit, ab Bild 1. Kein Endbild angeben: libcd liefert das Endbild selbst nicht mehr
     * aus, das Ende erkennt die Schleife unten an der Bildnummer. */
    StSetStream(0, 1, 0xffffffff, 0, 0);
    CdControlB(CdlSetloc, (u_char *)&fp.pos, 0);
    CdControlB(CdlSetmode, &mode, 0);
    CdRead2(CdlModeStream | CdlModeSpeed | CdlModeRT);
#endif

    for (;;) {
        /* auf das naechste vollstaendige Bild warten */
        deadline = VSync(-1) + TIMEOUT;
#ifdef PSN00BSDK
        while (s_ready < 0 && !s_end) {
            if (VSync(-1) > deadline) goto done;   /* keine Daten mehr */
        }
        if (s_ready < 0) break;                    /* Ende der Datei */
        EnterCriticalSection();
        buf = s_ready;
        s_ready = -1;
        s_busy = buf;
        ExitCriticalSection();
        frameNo = s_bsFrame[buf];

        /* Bitstrom entpacken; zu grosse Bilder (passt nicht in s_vlc) werden uebersprungen */
        i = DecDCTvlcStart(&vlc, s_vlc, VLC_WORDS, s_bs[buf]) == 0;
        s_busy = -1;
#else
        while (StGetNext(&frame, &header)) {
            if (VSync(-1) > deadline) goto done;   /* keine Daten mehr: Ende der Datei */
        }
        frameNo = ((StHEADER *)header)->frameCount;
        if (frameNo < lastNo) {                    /* Zaehler springt zurueck: fremde Daten */
            StFreeRing(frame);
            break;
        }
        lastNo = frameNo;

        /* Bitstrom entpacken; zu grosse Bilder (passt nicht in s_vlc) werden uebersprungen */
        i = DecDCTBufSize(frame) <= VLC_WORDS;
        if (i) DecDCTvlc(frame, s_vlc);
        StFreeRing(frame);
#endif

        if (i) {
            decode_frame(x, y + back * MAX_H, w, h);
            VSync(0);
            PutDispEnv(&disp[back]);
            back ^= 1;
        }

        pad_update();
        if (skipButtons && pad_pressed(0, (u_short)skipButtons)) {
            result = VIDEO_SKIPPED;
            break;
        }
        if (v->frames > 0 && frameNo >= v->frames) break;
    }

done:
#ifdef PSN00BSDK
    CdReadyCallback(0);
#else
    StUnSetRing();                 /* gibt auch die Callbacks von CdRead2 wieder frei */
#endif
    CdControlB(CdlPause, 0, 0);
    DecDCTReset(0);
    return result;
}
