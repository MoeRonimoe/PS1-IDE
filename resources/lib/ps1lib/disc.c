/*
 * disc.c - Dateien von der CD laden und die CD wechseln (Teil von ps1lib, PS1 IDE)
 *
 * CdlSetloc setzt die Leseposition und CdRead liest ganze Sektoren per DMA in den Speicher;
 * libcd (PSYQ) und psxcd (PSn00bSDK) haben dafuer die gleichen Funktionen.
 *
 * Das Verzeichnis liest disc_find selbst (ISO 9660): Sektor 16 ist der "Primary Volume
 * Descriptor" mit dem Volume-Namen und der Lage des Hauptverzeichnisses. Das Hauptverzeichnis
 * bleibt im Speicher, bis disc_changed() es verwirft. CdSearchFile der SDKs merkt sich das
 * Verzeichnis ebenfalls, liest es aber nur neu, wenn das Laufwerk "Deckel offen" gemeldet
 * hat - ein Emulator, der die CD ohne Deckel tauscht, bleibt sonst bei der alten CD.
 * Lizenz: MIT
 */
#include "disc.h"

#define PVD_LBA       16
#define ROOT_SECTORS  2            /* so viel vom Hauptverzeichnis bleibt im Speicher (4 KB) */
#define STAT_SHELL    0x10         /* Statusbit "Deckel offen" (CdlStatShellOpen)            */
#define READ_FRAMES   300          /* laenger als 5 Sekunden fuer einen Lesevorgang: Fehler  */

static int    s_ready;
static int    s_rootValid;         /* 1 = s_root ist das Hauptverzeichnis der eingelegten CD */
static long   s_rootLba, s_rootSize;
static u_long s_root[ROOT_SECTORS * DISC_SECTOR / 4];
static u_long s_sec[DISC_SECTOR / 4];   /* ein Sektor fuer PVD und Unterordner */

/* disc_poll */
static int    s_pollReading, s_pollLast = DISC_NONE;
static long   s_pollNext, s_pollStart;
static char   s_volume[33];       /* Volume-Name der zuletzt gelesenen CD */

void disc_init(void)
{
    if (s_ready) return;
    s_ready = 1;
    CdInit();
}

void disc_changed(void)
{
    s_rootValid = 0;
}

/* einen angefangenen Lesevorgang von disc_poll zu Ende bringen (er schreibt per DMA nach s_sec) */
static void poll_finish(void)
{
    long t0 = VSync(-1);
    if (!s_pollReading) return;
    while (CdReadSync(1, 0) > 0) {
        if (VSync(-1) - t0 > READ_FRAMES) {
            CdControlB(CdlPause, 0, 0);
            break;
        }
    }
    s_pollReading = 0;
}

/* n Sektoren ab lba lesen, mit Zeitgrenze (ohne CD darf nichts haengen bleiben) */
static int read_sectors(long lba, int n, u_long *buf)
{
    CdlLOC loc;
    int    tries, r;
    long   t0;

    poll_finish();
    for (tries = 0; tries < 3; tries++) {
        CdIntToPos((int)lba, &loc);
        if (!CdControl(CdlSetloc, (u_char *)&loc, 0)) continue;
        if (!CdRead(n, (void *)buf, CdlModeSpeed)) continue;
        t0 = VSync(-1);
        while ((r = CdReadSync(1, 0)) > 0) {
            if (VSync(-1) - t0 > READ_FRAMES) break;
        }
        if (r == 0) return 1;
        if (r > 0) CdControlB(CdlPause, 0, 0);   /* zu lange: abbrechen */
    }
    return 0;
}

static long le32(const u_char *p)
{
    return (long)p[0] | ((long)p[1] << 8) | ((long)p[2] << 16) | ((long)p[3] << 24);
}

static int is_pvd(const u_char *p)
{
    return p[0] == 1 && p[1] == 'C' && p[2] == 'D' && p[3] == '0' && p[4] == '0' && p[5] == '1';
}

/* Volume-Name aus dem PVD in s_sec merken; 1 = eine andere CD als beim letzten Mal */
static int remember_volume(void)
{
    const u_char *v = (const u_char *)s_sec + 40;
    int len = 32, i, changed = 0;
    while (len > 0 && v[len - 1] == ' ') len--;
    for (i = 0; i < len; i++) {
        if (s_volume[i] != (char)v[i]) changed = 1;
        s_volume[i] = (char)v[i];
    }
    if (s_volume[len]) changed = 1;
    s_volume[len] = 0;
    return changed;
}

static int read_root(void)
{
    const u_char *pvd = (const u_char *)s_sec;
    int n;

    disc_init();
    if (!read_sectors(PVD_LBA, 1, s_sec) || !is_pvd(pvd)) return 0;
    remember_volume();
    s_rootLba  = le32(pvd + 156 + 2);
    s_rootSize = le32(pvd + 156 + 10);
    n = (int)((s_rootSize + DISC_SECTOR - 1) / DISC_SECTOR);
    if (n > ROOT_SECTORS) n = ROOT_SECTORS;
    if (!read_sectors(s_rootLba, n, s_root)) return 0;
    s_rootValid = 1;
    return 1;
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

/* passt der Name eines Verzeichniseintrags (len Zeichen, z. B. "MUSIC.XA;1") zu want? */
static int name_match(const u_char *entry, int len, const char *want, int wlen)
{
    int i;
    for (i = 0; i < wlen; i++) {
        if (i >= len || upper(entry[i]) != upper(want[i])) return 0;
    }
    return i == len || entry[i] == ';';   /* ";1" darf in want fehlen */
}

/* einen Eintrag in den Sektoren buf (bytes Bytes) suchen */
static int scan(const u_char *buf, long bytes, const char *want, int wlen, long *lba, long *size, int *isDir)
{
    long off = 0;
    while (off < bytes) {
        int len = buf[off];
        if (len == 0) {                   /* Rest des Sektors ist leer */
            off = (off / DISC_SECTOR + 1) * DISC_SECTOR;
            continue;
        }
        if (len < 34 || off + len > bytes) return 0;
        if (name_match(buf + off + 33, buf[off + 32], want, wlen)) {
            *lba   = le32(buf + off + 2);
            *size  = le32(buf + off + 10);
            *isDir = (buf[off + 25] & 2) != 0;
            return 1;
        }
        off += len;
    }
    return 0;
}

/* in einem Verzeichnis suchen: Hauptverzeichnis aus dem Speicher, alles andere sektorweise */
static int dir_find(long dirLba, long dirSize, const char *want, int wlen, long *lba, long *size, int *isDir)
{
    long done;
    if (dirLba == s_rootLba) {
        long cached = s_rootSize < ROOT_SECTORS * DISC_SECTOR ? s_rootSize : ROOT_SECTORS * DISC_SECTOR;
        if (scan((const u_char *)s_root, cached, want, wlen, lba, size, isDir)) return 1;
        done = cached;
    } else {
        done = 0;
    }
    for (; done < dirSize; done += DISC_SECTOR) {
        if (!read_sectors(dirLba + done / DISC_SECTOR, 1, s_sec)) return 0;
        if (scan((const u_char *)s_sec, DISC_SECTOR, want, wlen, lba, size, isDir)) return 1;
    }
    return 0;
}

int disc_find(const char *name, CdlFILE *fp)
{
    long lba, size;
    int  isDir = 1, len, i;
    const char *p = name;

    if (!s_rootValid && !read_root()) return 0;
    lba  = s_rootLba;
    size = s_rootSize;
    if (p[0] == 'c' && p[1] == 'd' && p[2] == 'r' && p[3] == 'o' && p[4] == 'm' && p[5] == ':') p += 6;
    while (*p) {
        while (*p == '\\' || *p == '/') p++;
        if (!*p) break;
        for (len = 0; p[len] && p[len] != '\\' && p[len] != '/'; len++) ;
        if (!isDir || !dir_find(lba, size, p, len, &lba, &size, &isDir)) return 0;
        if (!p[len]) {                       /* letzter Teil: die Datei */
            if (isDir) return 0;
            CdIntToPos((int)lba, &fp->pos);
            fp->size = (u_long)size;
            for (i = 0; i < len && i < 15; i++) fp->name[i] = p[i];
            fp->name[i] = 0;
            return 1;
        }
        p += len;
    }
    return 0;
}

long disc_size(const char *name)
{
    CdlFILE f;
    if (!disc_find(name, &f)) return DISC_NOT_FOUND;
    return (long)f.size;
}

long disc_load(const char *name, void *buf, long bufBytes)
{
    CdlFILE f;
    long sectors;

    if (!disc_find(name, &f)) return DISC_NOT_FOUND;
    sectors = ((long)f.size + DISC_SECTOR - 1) / DISC_SECTOR;
    if (sectors * DISC_SECTOR > bufBytes) return DISC_TOO_BIG;
    if (!read_sectors(CdPosToInt(&f.pos), (int)sectors, (u_long *)buf)) return DISC_ERROR;
    return (long)f.size;
}

/* ---- welche CD liegt ein? ---------------------------------------------------------------- */

/* PVD in s_sec: Nummer der CD laut Volume-Name (NAME_n), verglichen mit dem Namen des Spiels */
static int volume_number(const char *volume)
{
    int i, n, len;

    if (!is_pvd((const u_char *)s_sec)) return DISC_NONE;
    if (remember_volume()) disc_changed();     /* eine andere CD: das Verzeichnis gilt nicht mehr */
    for (len = 0; s_volume[len]; len++) ;
    if (volume && volume[0]) {
        for (i = 0; volume[i]; i++) if (i >= len || upper(s_volume[i]) != upper(volume[i])) return DISC_OTHER;
        if (i == len) return 1;                  /* genau der Name: ein Projekt mit einer CD */
        if (s_volume[i] != '_') return DISC_OTHER;
    } else {
        for (i = len - 1; i >= 0 && s_volume[i] != '_'; i--) ;
        if (i < 0) return 1;
    }
    for (n = 0, i++; i < len; i++) {
        if (s_volume[i] < '0' || s_volume[i] > '9') return volume && volume[0] ? DISC_OTHER : 1;
        n = n * 10 + (s_volume[i] - '0');
    }
    return n > 0 ? n : (volume && volume[0] ? DISC_OTHER : 1);
}

int disc_poll(const char *volume)
{
    long now = VSync(-1);
    int  r;
    u_char res[8];
    CdlLOC loc;

    disc_init();
    if (s_pollReading) {
        r = CdReadSync(1, 0);
        if (r > 0 && now - s_pollStart < READ_FRAMES) return s_pollLast;   /* liest noch */
        if (r > 0) CdControlB(CdlPause, 0, 0);
        s_pollReading = 0;
        s_pollNext = now + 30;
        s_pollLast = r == 0 ? volume_number(volume) : DISC_NONE;
        return s_pollLast;
    }
    if (now < s_pollNext) return s_pollLast;
    s_pollNext = now + 30;
    res[0] = 0;
    if (CdControlB(CdlNop, 0, res) && (res[0] & STAT_SHELL)) {
        s_volume[0] = 0;                        /* danach kann jede CD drin sein */
        disc_changed();
        return s_pollLast = DISC_OPEN;
    }
    CdIntToPos(PVD_LBA, &loc);
    if (CdControl(CdlSetloc, (u_char *)&loc, 0) && CdRead(1, (void *)s_sec, CdlModeSpeed)) {
        s_pollReading = 1;
        s_pollStart = now;
    }
    return s_pollLast;
}

int disc_number(const char *volume)
{
    u_char res[8];
    disc_init();
    res[0] = 0;
    if (CdControlB(CdlNop, 0, res) && (res[0] & STAT_SHELL)) {
        s_volume[0] = 0;
        disc_changed();
        return DISC_OPEN;
    }
    if (!read_sectors(PVD_LBA, 1, s_sec)) return DISC_NONE;
    return volume_number(volume);
}
