/*
 * sound.c - Soundeffekte (VAG) abspielen (Teil von ps1lib, PS1 IDE)
 * PSYQ: libspu mit SpuMalloc. PSn00bSDK: psxspu, Samples liegen einfach hintereinander im
 * Soundspeicher, die Stimmen werden direkt ueber die SPU-Register gesteuert.
 * Lizenz: MIT
 */
#include "sound.h"

#ifdef PSN00BSDK
#include <psxspu.h>
/* Die ersten 4 KB belegen die Aufnahmepuffer, dahinter legt psxspu ein Leer-Sample ab */
#define SPU_ALLOC_START 0x1010
#define SPU_RAM_END     0x80000
static u_long s_next;
#else
#include <libspu.h>
static char s_mallocTable[SPU_MALLOC_RECSIZ * (SOUND_MAX_SAMPLES + 1)];
#endif

#define VAG_HEADER_SIZE 48

/* Werte im VAG-Header sind Big Endian */
static u_long read_be32(const u_char *p)
{
    return ((u_long)p[0] << 24) | ((u_long)p[1] << 16) | ((u_long)p[2] << 8) | (u_long)p[3];
}

static int s_ready;

/* nur beim ersten Aufruf wirksam: ein zweites SpuInit() wuerde z. B. die XA-Musik stummschalten */
void sound_init(void)
{
#ifndef PSN00BSDK
    SpuCommonAttr attr;
#endif

    if (s_ready) return;
    s_ready = 1;
    SpuInit();
#ifdef PSN00BSDK
    s_next = SPU_ALLOC_START;
    SpuSetCommonMasterVolume(0x3fff, 0x3fff);
#else
    SpuInitMalloc(SOUND_MAX_SAMPLES, s_mallocTable);

    attr.mask       = SPU_COMMON_MVOLL | SPU_COMMON_MVOLR;
    attr.mvol.left  = 0x3fff;   /* Master-Lautstaerke */
    attr.mvol.right = 0x3fff;
    SpuSetCommonAttr(&attr);
    SpuSetIRQ(SPU_OFF);
#endif
}

/* Rohdaten (SPU-ADPCM ohne Header) in den Soundspeicher: Adresse oder 0 = voll */
u_long sound_upload(const u_char *data, u_long size)
{
#ifdef PSN00BSDK
    u_long addr;
    size = (size + 63) & ~63;           /* die DMA uebertraegt 64-Byte-Bloecke */
    if (!s_ready) sound_init();
    if (s_next + size > SPU_RAM_END) return 0;   /* Soundspeicher voll */
    addr = s_next;
    s_next += size;

    SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
    SpuSetTransferStartAddr(addr);
    SpuWrite((const uint32_t *)data, size);
    SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
    return addr;
#else
    long addr;
    if (!s_ready) sound_init();
    addr = SpuMalloc(size);
    if (addr < 0) return 0;             /* Soundspeicher voll */

    SpuSetTransferMode(SpuTransByDMA);
    SpuSetTransferStartAddr(addr);
    SpuWrite((u_char *)data, size);
    SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
    return (u_long)addr;
#endif
}

int sound_load_vag(const u_char *vag, SoundSample *out)
{
    u_long freq;

    if (vag[0] != 'V' || vag[1] != 'A' || vag[2] != 'G' || vag[3] != 'p') return -1;

    out->size = read_be32(vag + 12);
    freq      = read_be32(vag + 16);
    out->pitch = (u_short)((freq << 12) / 44100);
    out->addr = sound_upload(vag + VAG_HEADER_SIZE, out->size);
    return out->addr ? 0 : -1;
}

void sound_play(const SoundSample *s, int voice, int volume)
{
#ifdef PSN00BSDK
    SPU_CH_VOL_L(voice) = (u_short)volume;
    SPU_CH_VOL_R(voice) = (u_short)volume;
    SPU_CH_FREQ(voice)  = s->pitch;
    SPU_CH_ADDR(voice)  = getSPUAddr(s->addr);
    SPU_CH_ADSR1(voice) = 0x000f;       /* sofort volle Lautstaerke, Sustain-Pegel maximal */
    SPU_CH_ADSR2(voice) = 0x0000;       /* Release sofort */
    SpuSetKey(1, 1L << voice);
#else
    SpuVoiceAttr v;

    v.mask = SPU_VOICE_VOLL | SPU_VOICE_VOLR | SPU_VOICE_PITCH | SPU_VOICE_WDSA |
             SPU_VOICE_ADSR_AMODE | SPU_VOICE_ADSR_SMODE | SPU_VOICE_ADSR_RMODE |
             SPU_VOICE_ADSR_AR | SPU_VOICE_ADSR_DR | SPU_VOICE_ADSR_SR |
             SPU_VOICE_ADSR_RR | SPU_VOICE_ADSR_SL;
    v.voice        = 1L << voice;
    v.volume.left  = (short)volume;
    v.volume.right = (short)volume;
    v.pitch        = s->pitch;
    v.addr         = s->addr;
    v.a_mode       = SPU_VOICE_LINEARIncN;
    v.s_mode       = SPU_VOICE_LINEARIncN;
    v.r_mode       = SPU_VOICE_LINEARDecN;
    v.ar           = 0x0;
    v.dr           = 0x0;
    v.sr           = 0x0;
    v.rr           = 0x0;
    v.sl           = 0xf;
    SpuSetVoiceAttr(&v);
    SpuSetKey(SpuOn, 1L << voice);
#endif
}

void sound_stop(int voice)
{
#ifdef PSN00BSDK
    SpuSetKey(0, 1L << voice);
#else
    SpuSetKey(SpuOff, 1L << voice);
#endif
}

/* Soundeffekt auf der naechsten freien Effekt-Stimme (reihum 0..SOUND_FX_VOICES-1) */
int sound_fx(const SoundSample *s, int volume)
{
    static int next = 0;
    int voice = next;
    next = (next + 1) % SOUND_FX_VOICES;
    sound_play(s, voice, volume);
    return voice;
}

void sound_set_pitch(int voice, int pitch)
{
    if (pitch < 0) pitch = 0;
    if (pitch > 0x3fff) pitch = 0x3fff;
    SpuSetVoicePitch(voice, (u_short)pitch);
}

void sound_set_speed(int voice, const SoundSample *s, int speed)
{
    sound_set_pitch(voice, (s->pitch * speed) >> 12);
}

void sound_set_volume(int voice, int left, int right)
{
    SpuSetVoiceVolume(voice, (short)left, (short)right);
}
