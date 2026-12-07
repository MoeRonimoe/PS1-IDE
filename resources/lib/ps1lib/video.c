/*
 * video.c - STR-Videos von der CD abspielen (Teil von ps1lib, PS1 IDE)
 *
 * Ablauf pro Bild:
 *   1. Das Laufwerk liest die Datei als Datenstrom (CdRead2 mit CdlModeStream) in einen
 *      Ringpuffer. StGetNext() liefert ein vollstaendiges komprimiertes Bild.
 *   2. DecDCTvlc() entpackt den Bitstrom (Software) in Lauflaengen-Codes.
 *   3. Der Bild-Dekoder (MDEC) rechnet daraus Pixel: DecDCTin() schickt die Codes hin,
 *      DecDCTout() holt jeweils einen 16 Pixel breiten Streifen ab, LoadImage() kopiert ihn
 *      in den Bildspeicher, der gerade nicht angezeigt wird.
 *   4. Nach dem letzten Streifen wird auf diesen Puffer umgeschaltet.
 * Audio-Sektoren im Datenstrom spielt das Laufwerk selbst ab (CdlModeRT).
 * Lizenz: MIT
 */
#include <sys/types.h>
#include <libetc.h>
#include <libgte.h>
#include <libgpu.h>
#include <libcd.h>
#include <libpress.h>
#include "gfx.h"
#include "pad.h"
#include "music.h"
#include "video.h"

#define RING_SECTORS 32                                  /* 64 KB Ringpuffer          */
#define MAX_W        GFX_SCREEN_W
#define MAX_H        GFX_SCREEN_H
#define VLC_WORDS    (MAX_W * MAX_H / 2)                 /* 150 KB entpackte Codes    */
#define SLICE_WORDS  (16 * MAX_H / 2)                    /* ein Streifen, 16 Bit/Pixel */
#define DCT_16BIT    2                                    /* 16 Bit Farbe (+ STP-Bit)   */
#define TIMEOUT      120                                  /* VBlanks ohne neues Bild    */

static u_long s_ring[RING_SECTORS * SECTOR_SIZE];
static u_long s_vlc[VLC_WORDS];
static u_long s_slice[SLICE_WORDS];

/* ein Bild aus s_vlc dekodieren und an (x, y) in den Bildspeicher legen */
static void decode_frame(int x, int y, int w, int h)
{
    RECT slice;

    setRECT(&slice, x, y, 16, h);
    DecDCTin(s_vlc, DCT_16BIT);
    for (; slice.x < x + w; slice.x += 16) {
        DecDCTout(s_slice, 16 * h / 2);
        DecDCToutSync(0);
        LoadImage(&slice, s_slice);
        DrawSync(0);
    }
}

int video_play(const VideoFile *v, int skipButtons)
{
    CdlFILE  fp;
    DISPENV  disp[2];
    RECT     clear;
    u_long  *frame;
    u_long  *header;
    u_char   mode = CdlModeSpeed;
    int      w, h, x, y, i, back, deadline, frameNo, lastNo = 0;
    int      result = VIDEO_DONE;

    /* der MDEC arbeitet in 16x16-Bloecken: Groesse auf 16 runden und begrenzen */
    w = (v->width + 15) & ~15;
    h = (v->height + 15) & ~15;
    if (w > MAX_W) w = MAX_W;
    if (h > MAX_H) h = MAX_H;
    x = (MAX_W - w) / 2;
    y = (MAX_H - h) / 2;

    music_init();                 /* CD-Ton an den Soundchip (nur beim ersten Mal) */
    music_stop();                 /* das Laufwerk wird fuer das Video gebraucht    */
    if (!CdSearchFile(&fp, (char *)v->file)) return VIDEO_NOT_FOUND;

    /* zwei Anzeigepuffer wie bei gfx: oben (0,0) und unten (0,240), beide schwarz */
    for (i = 0; i < 2; i++) {
        SetDefDispEnv(&disp[i], 0, i * MAX_H, MAX_W, MAX_H);
        if (GetVideoMode() == MODE_PAL) disp[i].screen.y += 8;
    }
    DrawSync(0);
    setRECT(&clear, 0, 0, MAX_W, MAX_H * 2);
    ClearImage(&clear, 0, 0, 0);
    DrawSync(0);
    back = 1;

    DecDCTReset(0);
    StSetRing(s_ring, RING_SECTORS);
    /* 0 = 16 Bit, ab Bild 1. Kein Endbild angeben: libcd liefert das Endbild selbst nicht mehr
     * aus, das Ende erkennt die Schleife unten an der Bildnummer. */
    StSetStream(0, 1, 0xffffffff, 0, 0);
    CdControlB(CdlSetloc, (u_char *)&fp.pos, 0);
    CdControlB(CdlSetmode, &mode, 0);
    CdRead2(CdlModeStream | CdlModeSpeed | CdlModeRT);

    for (;;) {
        /* auf das naechste vollstaendige Bild warten */
        deadline = VSync(-1) + TIMEOUT;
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
    StUnSetRing();                 /* gibt auch die Callbacks von CdRead2 wieder frei */
    CdControlB(CdlPause, 0, 0);
    DecDCTReset(0);
    return result;
}
