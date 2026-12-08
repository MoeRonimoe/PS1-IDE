/*
 * pad.c - Controller-Eingabe (Teil von ps1lib, PS1 IDE)
 * PSYQ: PadInit/PadRead aus libetc. PSn00bSDK: Pad-Treiber des BIOS (InitPAD), die Tasten
 * werden in die Bit-Reihenfolge von PadRead umgerechnet. Digitale 16-Tasten-Abfrage, zwei Controller.
 * Lizenz: MIT
 */
#include "pad.h"

#ifdef PSN00BSDK
#include <psxpad.h>
#endif

#define REPEAT_DELAY 18   /* Frames bis zur ersten Wiederholung */
#define REPEAT_RATE   5   /* Frames zwischen Wiederholungen      */

static u_short s_now[2];
static u_short s_old[2];
static int     s_hold[2][16];

#ifdef PSN00BSDK
static u_char s_buf[2][34];

/* Tasten eines Ports wie PadRead: gesetztes Bit = gedrueckt, PADLup = Bit 12 ... */
static u_short read_port(int port)
{
    const PADTYPE *pad = (const PADTYPE *)s_buf[port];
    u_short b;

    /* Die Puffer beginnen mit Nullen (= alle Tasten gedrueckt): nur echte Antworten zaehlen */
    if (pad->stat != 0) return 0;
    if (pad->type != PAD_ID_DIGITAL && pad->type != PAD_ID_ANALOG_STICK && pad->type != PAD_ID_ANALOG)
        return 0;
    b = (u_short)~pad->btn;
    return (u_short)((b >> 8) | (b << 8));
}
#endif

void pad_init(void)
{
#ifdef PSN00BSDK
    InitPAD(s_buf[0], 34, s_buf[1], 34);
    StartPAD();
    ChangeClearPAD(0);   /* der Treiber soll den VSync-Interrupt nicht selbst quittieren */
#else
    PadInit(0);
#endif
    s_now[0] = s_now[1] = 0;
    s_old[0] = s_old[1] = 0;
}

void pad_update(void)
{
    int p, b;

    s_old[0] = s_now[0];
    s_old[1] = s_now[1];
#ifdef PSN00BSDK
    s_now[0] = read_port(0);
    s_now[1] = read_port(1);
#else
    {
        u_long raw = PadRead(0);
        s_now[0] = (u_short)(raw & 0xffff);
        s_now[1] = (u_short)(raw >> 16);
    }
#endif

    for (p = 0; p < 2; p++) {
        for (b = 0; b < 16; b++) {
            if (s_now[p] & (1 << b)) {
                s_hold[p][b]++;
            } else {
                s_hold[p][b] = 0;
            }
        }
    }
}

int pad_held(int port, u_short mask)
{
    return (s_now[port & 1] & mask) != 0;
}

int pad_pressed(int port, u_short mask)
{
    return (s_now[port & 1] & mask) && !(s_old[port & 1] & mask);
}

int pad_released(int port, u_short mask)
{
    return !(s_now[port & 1] & mask) && (s_old[port & 1] & mask);
}

int pad_repeat(int port, u_short mask)
{
    int b, t;
    if (pad_pressed(port, mask)) return 1;
    for (b = 0; b < 16; b++) {
        if (!(mask & (1 << b))) continue;
        t = s_hold[port & 1][b];
        if (t > REPEAT_DELAY && ((t - REPEAT_DELAY) % REPEAT_RATE) == 0) return 1;
    }
    return 0;
}
