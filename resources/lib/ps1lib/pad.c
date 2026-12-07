/*
 * pad.c - Controller-Eingabe (Teil von ps1lib, PS1 IDE)
 * Nutzt PadInit/PadRead aus libetc (digitale 16-Tasten-Abfrage, zwei Controller).
 * Lizenz: MIT
 */
#include "pad.h"

#define REPEAT_DELAY 18   /* Frames bis zur ersten Wiederholung */
#define REPEAT_RATE   5   /* Frames zwischen Wiederholungen      */

static u_short s_now[2];
static u_short s_old[2];
static int     s_hold[2][16];

void pad_init(void)
{
    PadInit(0);
    s_now[0] = s_now[1] = 0;
    s_old[0] = s_old[1] = 0;
}

void pad_update(void)
{
    u_long raw = PadRead(0);
    int p, b;

    s_old[0] = s_now[0];
    s_old[1] = s_now[1];
    s_now[0] = (u_short)(raw & 0xffff);
    s_now[1] = (u_short)(raw >> 16);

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
