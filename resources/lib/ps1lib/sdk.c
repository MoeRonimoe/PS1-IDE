/*
 * sdk.c - Ergaenzungen fuer PSn00bSDK (Teil von ps1lib, PS1 IDE)
 * Mit PSYQ ist diese Datei leer.
 * Lizenz: MIT
 */
#include "sdk.h"

#ifdef PSN00BSDK

/* atan fuer t = 0..4096 (0..1), Ergebnis 0..512 (0..45 Grad); Fehler unter 0,1 Grad */
static int atan_01(int t)
{
    int u = (t * (4096 - t)) >> 12;
    return (t >> 3) + (u * (1595 + ((432 * t) >> 12))) / 40960;
}

int ratan2(int y, int x)
{
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;

    if (!ax && !ay) return 0;
    /* bei grossen Werten Genauigkeit statt Ueberlauf: beide gleich verkleinern */
    while (ax > 0x7ffff || ay > 0x7ffff) {
        ax >>= 1;
        ay >>= 1;
    }
    if (ax >= ay) a = atan_01((ay << 12) / ax);
    else          a = 1024 - atan_01((ax << 12) / ay);
    if (x < 0) a = 2048 - a;
    return y < 0 ? -a : a;
}

#else

typedef int ps1lib_sdk_psyq;   /* leere Datei vermeiden */

#endif
