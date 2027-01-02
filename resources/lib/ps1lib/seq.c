/*
 * seq.c - Musik aus SoundFont und MIDI auf dem Soundchip (Teil von ps1lib, PS1 IDE)
 * Die Stimmen werden bei beiden SDKs direkt ueber die SPU-Register gesteuert (Tonhoehe,
 * Lautstaerke, Adresse, ADSR, Key On/Off). Die Samples laedt sound_upload() hoch.
 * Aufbau der Bank und der Songs: src/main/convert/sf2.js und midi.js der IDE.
 * Lizenz: MIT
 */
#include "seq.h"
#include "sound.h"

/* SPU-Register ab 0x1F801C00 (fuer Tests auf dem PC umlenkbar) */
#ifndef SEQ_REG
#define SEQ_REG(off) (*(volatile u_short *)(0x1F801C00 + (off)))
#endif
#define V_VOLL(v)   SEQ_REG(((v) << 4) + 0)
#define V_VOLR(v)   SEQ_REG(((v) << 4) + 2)
#define V_PITCH(v)  SEQ_REG(((v) << 4) + 4)
#define V_ADDR(v)   SEQ_REG(((v) << 4) + 6)
#define V_ADSR1(v)  SEQ_REG(((v) << 4) + 8)
#define V_ADSR2(v)  SEQ_REG(((v) << 4) + 10)
#define V_ENV(v)    SEQ_REG(((v) << 4) + 12)
#define R_KON_LO    SEQ_REG(0x188)
#define R_KON_HI    SEQ_REG(0x18a)
#define R_KOFF_LO   SEQ_REG(0x18c)
#define R_KOFF_HI   SEQ_REG(0x18e)
#define R_ENDX_LO   SEQ_REG(0x19c)
#define R_ENDX_HI   SEQ_REG(0x19e)

#define SEQ_MAXV    24
#define SEQ_NCH     17          /* 16 MIDI-Kanaele und einer fuer seq_note_on */
#define SEQ_FXCH    16

#define VS_FREE     0
#define VS_ON       1           /* Taste gedrueckt                          */
#define VS_HELD     2           /* losgelassen, aber das Pedal haelt sie    */
#define VS_OFF      3           /* klingt aus                               */

/* so liegen die Daten in der Bank (siehe sf2.js) */
typedef struct { u_char bank, program; u_short first, count, pad; } SeqPreset;
typedef struct {
    u_char  keyLo, keyHi, velLo, velHi;
    u_short sample;
    short   tune;               /* Cent                                     */
    u_short scale;              /* Cent je Taste (meist 100)                */
    u_short adsr1, adsr2;
    u_char  vol;                /* 255 = voll                               */
    signed char pan;            /* -64..63                                  */
    u_char  root, excl, flags, pad;
} SeqZone;
typedef struct { u_long offset, size, pitch16, flags; } SeqSample;

typedef struct {
    u_char state, ch, key, note, vel, frames;
    const SeqZone *zone;
    const SeqBank *bank;
    u_long age;
} SeqVoice;

typedef struct {
    const SeqBank   *bank;
    const SeqPreset *preset;
    u_char vol, expr, pan, sustain, mul;
    short  bend;                /* Cent                                     */
} SeqChan;

static SeqVoice sv[SEQ_MAXV];
static SeqChan  sc[SEQ_NCH];
static int      svFirst = 8, svCount = 16;
static u_long   svAge, sKon, sKoff, sKoffLater;

static const u_char  *sPos, *sLoop;
static const SeqBank *sBank;
static long sUs, sNext, sLoopMs, sBeats, sLastVs = -1, sFrameUs = 16715;
static int  sPlaying, sPaused, sLoopOn, sEvents, sStartEvents, sBeat, sMark, sBpm, sTranspose;
static int  sVolume = 0x3fff, sMaster = 0x3fff, sFadeFrom, sFadeTo, sFadeT, sFadeN, sFadeBack, sSpeed = 4096;

/* 4096 * 2^(i/12) und 4096 * 2^(i/1200) */
static const u_short semiTab[12] = { 4096, 4340, 4598, 4871, 5161, 5468, 5793, 6137, 6502, 6889, 7298, 7732 };
static const u_short centTab[100] = {
    4096, 4098, 4101, 4103, 4105, 4108, 4110, 4113, 4115, 4117,
    4120, 4122, 4124, 4127, 4129, 4132, 4134, 4136, 4139, 4141,
    4144, 4146, 4148, 4151, 4153, 4156, 4158, 4160, 4163, 4165,
    4168, 4170, 4172, 4175, 4177, 4180, 4182, 4184, 4187, 4189,
    4192, 4194, 4197, 4199, 4201, 4204, 4206, 4209, 4211, 4214,
    4216, 4218, 4221, 4223, 4226, 4228, 4231, 4233, 4236, 4238,
    4240, 4243, 4245, 4248, 4250, 4253, 4255, 4258, 4260, 4263,
    4265, 4267, 4270, 4272, 4275, 4277, 4280, 4282, 4285, 4287,
    4290, 4292, 4295, 4297, 4300, 4302, 4305, 4307, 4310, 4312,
    4315, 4317, 4320, 4322, 4325, 4327, 4330, 4332, 4335, 4337,
};

static int rd16(const u_char *p) { return p[0] | (p[1] << 8); }
static u_long rd32(const u_char *p) { return (u_long)p[0] | ((u_long)p[1] << 8) | ((u_long)p[2] << 16) | ((u_long)p[3] << 24); }

static const SeqPreset *bank_presets(const SeqBank *b) { return (const SeqPreset *)(b->data + 20); }
static const SeqZone *bank_zones(const SeqBank *b) { return (const SeqZone *)(b->data + 20 + rd16(b->data + 4) * 8); }
static const SeqSample *bank_samples(const SeqBank *b)
{
    return (const SeqSample *)(b->data + 20 + rd16(b->data + 4) * 8 + rd16(b->data + 6) * 20);
}

int seq_load_bank(const u_char *data, SeqBank *b)
{
    u_long size;
    b->data = 0;
    b->spu = 0;
    b->presets = 0;
    if (!data || data[0] != 'S' || data[1] != 'B' || data[2] != 'K' || data[3] != '1') return -1;
    size = rd32(data + 16);
    sound_init();
    if (size) {
        b->spu = sound_upload(data + rd32(data + 12), size);
        if (!b->spu) return -2;
    }
    b->data = data;
    b->presets = rd16(data + 4);
    return 0;
}

void seq_voices(int first, int count)
{
    int i;
    if (first < 0) first = 0;
    if (first > SEQ_MAXV - 1) first = SEQ_MAXV - 1;
    if (count < 1) count = 1;
    if (first + count > SEQ_MAXV) count = SEQ_MAXV - first;
    for (i = svFirst; i < svFirst + svCount; i++) if (sv[i].state != VS_FREE) { sv[i].state = VS_FREE; sKoff |= 1L << i; }
    svFirst = first;
    svCount = count;
}

/* gleiche Wahl wie in der IDE: fehlende Kits -> Kit 0, andere Baenke -> Bank 0, sonst das erste */
static const SeqPreset *find_preset(const SeqBank *b, int bank, int program)
{
    const SeqPreset *p;
    int i;
    if (!b || !b->data) return 0;
    p = bank_presets(b);
    for (i = 0; i < b->presets; i++) if (p[i].bank == bank && p[i].program == program) return &p[i];
    for (i = 0; i < b->presets; i++)
        if (bank == 128 ? (p[i].bank == 128 && p[i].program == 0) : (p[i].bank == 0 && p[i].program == program)) return &p[i];
    return b->presets ? &p[0] : 0;
}

/* ---------------------------------------------------------------- Stimmen */

static u_short voice_pitch(const SeqVoice *v)
{
    const SeqZone *z = v->zone;
    const SeqSample *s = bank_samples(v->bank) + z->sample;
    long c = ((long)v->note - z->root) * z->scale + z->tune + sc[v->ch].bend;
    int oct = 0;
    u_long p;
    while (c < 0 && oct > -16) { c += 1200; oct--; }
    while (c >= 1200 && oct < 8) { c -= 1200; oct++; }
    if (c < 0 || c >= 1200) return c < 0 ? 1 : 0x3fff;
    p = (s->pitch16 * semiTab[c / 100]) >> 12;
    p = (p * centTab[c % 100]) >> 12;
    if (oct > 0) p <<= oct;
    else p >>= -oct;
    p >>= 4;
    if (p < 1) p = 1;
    if (p > 0x3fff) p = 0x3fff;
    return (u_short)p;
}

static void voice_volume(int i)
{
    const SeqVoice *v = &sv[i];
    const SeqChan *c = &sc[v->ch];
    long a = ((long)v->zone->vol * v->vel * v->vel) >> 8;      /* 0..16066 */
    int pan;
    a = (a * c->vol * c->vol) >> 14;
    a = (a * c->expr * c->expr) >> 14;
    if (v->ch != SEQ_FXCH) {
        a = (a * c->mul * c->mul) >> 14;
        a = (a * sMaster) >> 14;
    }
    pan = c->pan + v->zone->pan;                              /* 0..127 mit 64 = Mitte */
    if (pan < 0) pan = 0;
    if (pan > 127) pan = 127;
    V_VOLL(i) = (u_short)(pan <= 64 ? a : (a * (127 - pan) * 2) >> 7);
    V_VOLR(i) = (u_short)(pan >= 64 ? a : (a * pan * 2) >> 7);
}

static void voice_release(int i)
{
    u_long bit = 1L << i;
    sv[i].state = VS_OFF;
    if (sKon & bit) sKoffLater |= bit;      /* erst im naechsten Bild: sonst klaenge sie nie an */
    else sKoff |= bit;
}

static int voice_alloc(void)
{
    int i, best = -1, bestRank = 9;
    u_long bestAge = 0xffffffffUL;
    for (i = svFirst; i < svFirst + svCount; i++) {
        const SeqVoice *v = &sv[i];
        int rank;
        if (v->state == VS_FREE) return i;
        rank = v->state == VS_OFF ? 0 : v->state == VS_HELD ? 1 : 2;
        if (rank < bestRank || (rank == bestRank && v->age < bestAge)) { best = i; bestRank = rank; bestAge = v->age; }
    }
    return best;
}

static void voice_start(int i, const SeqBank *b, const SeqZone *z, int ch, int key, int note, int vel)
{
    SeqVoice *v = &sv[i];
    const SeqSample *s = bank_samples(b) + z->sample;
    u_long bit = 1L << i;
    v->state = VS_ON;
    v->ch = (u_char)ch;
    v->key = (u_char)key;
    v->note = (u_char)note;
    v->vel = (u_char)vel;
    v->zone = z;
    v->bank = b;
    v->age = ++svAge;
    v->frames = 0;
    V_ADDR(i) = (u_short)((b->spu + s->offset) >> 3);
    V_ADSR1(i) = z->adsr1;
    V_ADSR2(i) = z->adsr2;
    V_PITCH(i) = voice_pitch(v);
    voice_volume(i);
    sKon |= bit;
    sKoff &= ~bit;
    sKoffLater &= ~bit;
}

/* freie Stimmen finden: ausgeklungen, (einmalige Samples) am Ende angekommen oder
   (gezupfte Instrumente mit Schleife) still geworden, obwohl die Taste noch gedrueckt ist */
static void voices_check(void)
{
    u_long endx = (u_long)R_ENDX_LO | ((u_long)R_ENDX_HI << 16);
    int i;
    for (i = svFirst; i < svFirst + svCount; i++) {
        SeqVoice *v = &sv[i];
        if (v->state == VS_FREE) continue;
        if (v->frames < 255) v->frames++;
        if (v->state == VS_OFF) {
            if (V_ENV(i) == 0) v->state = VS_FREE;
        } else if ((endx & (1L << i)) && !(bank_samples(v->bank)[v->zone->sample].flags & 1)) {
            v->state = VS_FREE;
        } else if (v->frames > 30 && V_ENV(i) == 0) {
            v->state = VS_FREE;
            sKoff |= 1L << i;
        }
    }
}

static void flush(void)
{
    if (sKoff) { R_KOFF_LO = (u_short)(sKoff & 0xffff); R_KOFF_HI = (u_short)(sKoff >> 16); }
    if (sKon)  { R_KON_LO = (u_short)(sKon & 0xffff); R_KON_HI = (u_short)(sKon >> 16); }
    sKon = 0;
    sKoff = sKoffLater;
    sKoffLater = 0;
}

/* ---------------------------------------------------------------- Kanaele */

static void note_off(int ch, int key)
{
    int i;
    for (i = svFirst; i < svFirst + svCount; i++) {
        SeqVoice *v = &sv[i];
        if (v->state != VS_ON || v->ch != ch || v->key != key) continue;
        if (sc[ch].sustain) v->state = VS_HELD;
        else voice_release(i);
    }
}

static int note_on(int ch, int key, int vel)
{
    const SeqChan *c = &sc[ch];
    const SeqZone *z;
    int k, i, note = key, first = -1;
    if (!c->preset || !c->bank) return -1;
    if (ch != SEQ_FXCH && ch != 9) note += sTranspose;     /* das Schlagzeug bleibt, wie es ist */
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    /* dieselbe Taste noch einmal: die alte hoert auf */
    for (i = svFirst; i < svFirst + svCount; i++)
        if ((sv[i].state == VS_ON || sv[i].state == VS_HELD) && sv[i].ch == ch && sv[i].key == key) voice_release(i);
    z = bank_zones(c->bank) + c->preset->first;
    for (k = 0; k < c->preset->count; k++, z++) {
        if (note < z->keyLo || note > z->keyHi || vel < z->velLo || vel > z->velHi) continue;
        if (z->excl) {
            /* Gruppe (z. B. offene und geschlossene Hi-Hat): die andere verstummt */
            for (i = svFirst; i < svFirst + svCount; i++)
                if (sv[i].state != VS_FREE && sv[i].state != VS_OFF && sv[i].ch == ch && sv[i].zone->excl == z->excl) voice_release(i);
        }
        i = voice_alloc();
        if (i < 0) break;
        voice_start(i, c->bank, z, ch, key, note, vel);
        if (first < 0) first = i;
    }
    return first;
}

static void chan_update(int ch, int pitch)
{
    int i;
    for (i = svFirst; i < svFirst + svCount; i++) {
        if (sv[i].state == VS_FREE || sv[i].ch != ch) continue;
        if (pitch) V_PITCH(i) = voice_pitch(&sv[i]);
        else voice_volume(i);
    }
}

static void chan_sustain(int ch, int on)
{
    int i;
    sc[ch].sustain = (u_char)on;
    if (on) return;
    for (i = svFirst; i < svFirst + svCount; i++) if (sv[i].state == VS_HELD && sv[i].ch == ch) voice_release(i);
}

static void chan_all_off(int ch)
{
    int i;
    for (i = svFirst; i < svFirst + svCount; i++)
        if (sv[i].state != VS_FREE && sv[i].state != VS_OFF && (ch < 0 ? sv[i].ch != SEQ_FXCH : sv[i].ch == ch)) voice_release(i);
}

static void chan_reset(int ch)
{
    SeqChan *c = &sc[ch];
    c->bank = sBank;
    c->preset = find_preset(sBank, ch == 9 ? 128 : 0, 0);
    c->vol = 100;
    c->expr = 127;
    c->pan = 64;
    c->sustain = 0;
    c->mul = 127;
    c->bend = 0;
}

/* ---------------------------------------------------------------- Song */

static long read_var(void)
{
    long v = 0;
    u_char b;
    do {
        b = *sPos++;
        v = (v << 7) | (b & 127);
    } while (b & 128);
    return v;
}

static void song_end(void)
{
    chan_all_off(-1);
    sPlaying = 0;
    sEvents |= SEQ_EV_END;
}

static void loop_back(void)
{
    long over = sUs - sNext * 1000;         /* so weit lag das Ende schon zurueck */
    chan_all_off(-1);
    sPos = sLoop;
    sUs = sLoopMs * 1000 + over;
    sNext = sLoopMs + read_var();
    sEvents |= SEQ_EV_LOOP;
}

static void run_events(void)
{
    int guard = 0;
    while (sPlaying && sNext * 1000 <= sUs && guard++ < 4000) {
        u_char st = *sPos++;
        int ch = st & 15;
        switch (st & 0xf0) {
        case 0x00: note_off(ch, sPos[0]); sPos += 1; break;
        case 0x10: note_on(ch, sPos[0], sPos[1]); sPos += 2; break;
        case 0x20: sc[ch].preset = find_preset(sBank, sPos[0], sPos[1]); sPos += 2; break;
        case 0x30: sc[ch].vol = sPos[0]; sPos += 1; chan_update(ch, 0); break;
        case 0x40: sc[ch].expr = sPos[0]; sPos += 1; chan_update(ch, 0); break;
        case 0x50: sc[ch].pan = sPos[0]; sPos += 1; chan_update(ch, 0); break;
        case 0x60: chan_sustain(ch, sPos[0]); sPos += 1; break;
        case 0x70: sc[ch].bend = (short)(sPos[0] | (sPos[1] << 8)); sPos += 2; chan_update(ch, 1); break;
        case 0x80: chan_all_off(ch); break;
        case 0xf0:
            if (st == 0xf0) {
                sBeat = sPos[0];
                sPos += 2;
                sBeats++;
                sEvents |= SEQ_EV_BEAT | (sBeat ? 0 : SEQ_EV_BAR);
            } else if (st == 0xf1) {
                sMark = sPos[0];
                sPos += 1;
                sEvents |= SEQ_EV_MARK;
            } else if (st == 0xf3 || st == 0xff) {
                if (sLoopOn) { loop_back(); continue; }
                if (st == 0xff) { song_end(); return; }
            }
            break;
        default:
            song_end();
            return;
        }
        sNext += read_var();
    }
}

static void master_set(int v)
{
    int i;
    if (v < 0) v = 0;
    if (v > 0x3fff) v = 0x3fff;
    if (v == sMaster) return;
    sMaster = v;
    for (i = svFirst; i < svFirst + svCount; i++) if (sv[i].state != VS_FREE && sv[i].ch != SEQ_FXCH) voice_volume(i);
}

int seq_play(const u_char *song, const SeqBank *b, int loop)
{
    int ch;
    if (!song || song[0] != 'S' || song[1] != 'N' || song[2] != 'G' || song[3] != '1' || !b || !b->data) return -1;
    chan_all_off(-1);
    sBank = b;
    sPos = song + rd32(song + 8);
    sLoop = sPos + rd32(song + 12);
    sLoopMs = (long)rd32(song + 16);
    sBpm = rd16(song + 28);
    for (ch = 0; ch < 16; ch++) chan_reset(ch);
    sFrameUs = GetVideoMode() == MODE_PAL ? 20096 : 16715;   /* 49.76 und 59.83 Bilder pro Sekunde */
    sUs = 0;
    sNext = read_var();
    sBeat = 0;
    sBeats = 0;
    sMark = -1;
    sLoopOn = loop;
    sPaused = 0;
    sPlaying = 1;
    sLastVs = VSync(-1);
    if (sFadeN && sFadeTo == 0) { sFadeN = 0; sVolume = sFadeBack; }  /* Ausblenden endet hier */
    if (!sFadeN) master_set(sVolume);
    sEvents = 0;
    run_events();       /* was am Anfang steht, klingt sofort */
    sStartEvents = sEvents;   /* meldet das naechste seq_update */
    flush();
    return 0;
}

void seq_stop(void)
{
    chan_all_off(-1);
    sPlaying = 0;
    sStartEvents = 0;
    flush();
}

void seq_pause(void)
{
    if (!sPlaying) return;
    sPaused = 1;
    chan_all_off(-1);
    flush();
}

void seq_resume(void)
{
    sPaused = 0;
    sLastVs = VSync(-1);
}

int seq_playing(void) { return sPlaying; }

void seq_update(void)
{
    long now = VSync(-1), frames = sLastVs < 0 ? 1 : now - sLastVs;
    sLastVs = now;
    sEvents = sStartEvents;
    sStartEvents = 0;
    if (frames < 0) frames = 0;
    if (frames > 8) frames = 8;
    voices_check();
    if (sFadeN > 0) {
        sFadeT += (int)frames;
        if (sFadeT >= sFadeN) {
            sFadeN = 0;
            sVolume = sFadeTo;
            master_set(sVolume);
            if (sVolume == 0) {
                /* ausgeblendet: anhalten, das naechste Stueck hat wieder die alte Lautstaerke */
                chan_all_off(-1);
                sPlaying = 0;
                sVolume = sFadeBack;
            }
        } else master_set(sFadeFrom + (sFadeTo - sFadeFrom) * sFadeT / sFadeN);
    } else master_set(sVolume);
    if (sPlaying && !sPaused) {
        sUs += (frames * sFrameUs * sSpeed) >> 12;
        run_events();
    }
    flush();
}

void seq_volume(int volume)
{
    sFadeN = 0;
    sVolume = volume < 0 ? 0 : volume > 0x3fff ? 0x3fff : volume;
    master_set(sVolume);
}

void seq_fade(int volume, int frames)
{
    if (volume < 0) volume = 0;
    if (volume > 0x3fff) volume = 0x3fff;
    if (frames <= 0) {
        seq_volume(volume);
        if (!volume) seq_stop();
        return;
    }
    if (!sFadeN) sFadeBack = sVolume ? sVolume : 0x3fff;
    sFadeFrom = sMaster;
    sFadeTo = volume;
    sFadeT = 0;
    sFadeN = frames;
}

void seq_speed(int speed) { sSpeed = speed < 256 ? 256 : speed > 32768 ? 32768 : speed; }
void seq_transpose(int semitones) { sTranspose = semitones; }

void seq_channel_volume(int channel, int volume)
{
    if (channel < 0 || channel > 15) return;
    sc[channel].mul = (u_char)(volume < 0 ? 0 : volume > 127 ? 127 : volume);
    chan_update(channel, 0);
}

long seq_time(void) { return sUs / 1000; }
int  seq_events(void) { return sEvents; }
int  seq_beat(void) { return sBeat; }
long seq_beats(void) { return sBeats; }
int  seq_mark(void) { return sMark; }
int  seq_bpm(void) { return sBpm; }

int seq_note_on(const SeqBank *b, int bank, int program, int key, int velocity, int pan)
{
    SeqChan *c = &sc[SEQ_FXCH];
    int v;
    c->bank = b;
    c->preset = find_preset(b, bank, program);
    c->vol = 127;
    c->expr = 127;
    c->pan = (u_char)(pan < 0 ? 0 : pan > 127 ? 127 : pan);
    c->mul = 127;
    c->bend = 0;
    c->sustain = 0;
    if (key < 0 || key > 127) return -1;
    v = note_on(SEQ_FXCH, key, velocity < 1 ? 1 : velocity > 127 ? 127 : velocity);
    flush();
    return v;
}

void seq_note_off(int voice)
{
    int i, key;
    if (voice < svFirst || voice >= svFirst + svCount || sv[voice].ch != SEQ_FXCH || sv[voice].state != VS_ON) return;
    key = sv[voice].key;
    for (i = svFirst; i < svFirst + svCount; i++)
        if (sv[i].state == VS_ON && sv[i].ch == SEQ_FXCH && sv[i].key == key) voice_release(i);
    flush();
}
