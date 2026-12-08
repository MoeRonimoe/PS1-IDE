/*
 * disc.c - Dateien von der CD laden (Teil von ps1lib, PS1 IDE)
 *
 * CdSearchFile sucht die Datei im ISO-Verzeichnis, CdlSetloc setzt die Leseposition und CdRead
 * liest ganze Sektoren per DMA in den Speicher. libcd (PSYQ) und psxcd (PSn00bSDK) haben dafuer
 * die gleichen Funktionen.
 * Lizenz: MIT
 */
#include "disc.h"
#ifdef PSN00BSDK
#include <psxcd.h>
#else
#include <libcd.h>
#endif

static int s_ready;

void disc_init(void)
{
    if (s_ready) return;
    s_ready = 1;
    CdInit();
}

long disc_size(const char *name)
{
    CdlFILE f;
    disc_init();
    if (!CdSearchFile(&f, (char *)name)) return DISC_NOT_FOUND;
    return (long)f.size;
}

long disc_load(const char *name, void *buf, long bufBytes)
{
    CdlFILE f;
    long sectors;
    int  tries;

    disc_init();
    if (!CdSearchFile(&f, (char *)name)) return DISC_NOT_FOUND;
    sectors = ((long)f.size + DISC_SECTOR - 1) / DISC_SECTOR;
    if (sectors * DISC_SECTOR > bufBytes) return DISC_TOO_BIG;

    for (tries = 0; tries < 3; tries++) {
        CdControl(CdlSetloc, (u_char *)&f.pos, 0);
        if (!CdRead((int)sectors, (u_long *)buf, CdlModeSpeed)) continue;
        if (CdReadSync(0, 0) >= 0) return (long)f.size;   /* wartet bis zum letzten Sektor */
    }
    return DISC_ERROR;
}
