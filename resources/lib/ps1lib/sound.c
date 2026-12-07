/*
 * sound.c - Soundeffekte (VAG) abspielen (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 */
#include <sys/types.h>
#include <libspu.h>
#include "sound.h"

#define VAG_HEADER_SIZE 48

static char s_mallocTable[SPU_MALLOC_RECSIZ * (SOUND_MAX_SAMPLES + 1)];

/* Werte im VAG-Header sind Big Endian */
static u_long read_be32(const u_char *p)
{
    return ((u_long)p[0] << 24) | ((u_long)p[1] << 16) | ((u_long)p[2] << 8) | (u_long)p[3];
}

static int s_ready;

/* nur beim ersten Aufruf wirksam: ein zweites SpuInit() wuerde z. B. die XA-Musik stummschalten */
void sound_init(void)
{
    SpuCommonAttr attr;

    if (s_ready) return;
    s_ready = 1;
    SpuInit();
    SpuInitMalloc(SOUND_MAX_SAMPLES, s_mallocTable);

    attr.mask       = SPU_COMMON_MVOLL | SPU_COMMON_MVOLR;
    attr.mvol.left  = 0x3fff;   /* Master-Lautstaerke */
    attr.mvol.right = 0x3fff;
    SpuSetCommonAttr(&attr);
    SpuSetIRQ(SPU_OFF);
}

int sound_load_vag(const u_char *vag, SoundSample *out)
{
    long addr;
    u_long freq;

    if (vag[0] != 'V' || vag[1] != 'A' || vag[2] != 'G' || vag[3] != 'p') return -1;

    out->size = read_be32(vag + 12);
    freq      = read_be32(vag + 16);
    out->pitch = (u_short)((freq << 12) / 44100);

    addr = SpuMalloc(out->size);
    if (addr < 0) return -1;            /* Soundspeicher voll */
    out->addr = (u_long)addr;

    SpuSetTransferMode(SpuTransByDMA);
    SpuSetTransferStartAddr(out->addr);
    SpuWrite((u_char *)vag + VAG_HEADER_SIZE, out->size);
    SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
    return 0;
}

void sound_play(const SoundSample *s, int voice, int volume)
{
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
}

void sound_stop(int voice)
{
    SpuSetKey(SpuOff, 1L << voice);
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
