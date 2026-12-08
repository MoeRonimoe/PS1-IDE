/*
 * card.c - Spielstaende auf der Memory Card (Teil von ps1lib, PS1 IDE)
 *
 * Nutzt die Dateifunktionen des BIOS (open/read/write auf "bu00:" bzw. "bu10:") im blockierenden
 * Modus. Aufbau eines Spielstands (ein Block = 8 KB):
 *   0x000  "SC"-Kopf: Icon-Modus, Blockanzahl, Titel (Shift-JIS), 16-Farben-Palette
 *   0x080  Icon 16x16 Pixel, 4 Bit
 *   0x100  Groesse und Pruefsumme der Daten (von ps1lib), danach die Daten
 * Ob eine Karte steckt, zeigt ein Lesezugriff auf Sektor 0 (Ereignisse HwCARD). _get_errno()
 * wird nicht benutzt, und Loeschen fehlt: beides haelt OpenBIOS (Standard-BIOS des Emulators) an.
 * PSYQ (libapi) und PSn00bSDK (psxapi) rufen fast dieselben BIOS-Funktionen auf. Unter PSn00bSDK
 * werden drei direkt aufgerufen: format() fehlt dort, und _bu_init/_card_clear benutzen andere
 * BIOS-Eintraege (A(55h), A(AFh)), die aeltere OpenBIOS-Versionen nicht kennen (Programm haelt
 * an). Hier laufen sie wie bei PSYQ ueber A(70h) bzw. _new_card + _card_write.
 * Lizenz: MIT
 */
#include "card.h"
#ifdef PSN00BSDK
#include <sys/fcntl.h>
#define O_RDONLY FREAD
#define O_WRONLY FWRITE
#define O_CREAT  FCREATE
#define BU_INIT()     bu_init()
#define CARD_CLEAR(c) card_clear(c)
#else
#include <sys/file.h>
#include <kernel.h>
#include <libapi.h>
#define BU_INIT()     _bu_init()
#define CARD_CLEAR(c) _card_clear(c)
#endif

#define HEADER 256
#define META   8
#define BLOCK  8192
#define BLOCKS 15
#define EV_OK      0
#define EV_ERROR   1
#define EV_TIMEOUT 2
#define EV_NEW     3

static u_char s_buf[BLOCK];
static int    s_ready;
static long   s_ev[4];

/* ASCII 0x20..0x7e als Shift-JIS (volle Breite), so zeigt das BIOS-Menue den Titel an */
static const u_short SJIS[95] = {
    0x8140, 0x8149, 0x8168, 0x8194, 0x8190, 0x8193, 0x8195, 0x8166, 0x8169, 0x816a, 0x8196, 0x817b,
    0x8143, 0x817c, 0x8144, 0x815e, 0x824f, 0x8250, 0x8251, 0x8252, 0x8253, 0x8254, 0x8255, 0x8256,
    0x8257, 0x8258, 0x8146, 0x8147, 0x8183, 0x8181, 0x8184, 0x8148, 0x8197, 0x8260, 0x8261, 0x8262,
    0x8263, 0x8264, 0x8265, 0x8266, 0x8267, 0x8268, 0x8269, 0x826a, 0x826b, 0x826c, 0x826d, 0x826e,
    0x826f, 0x8270, 0x8271, 0x8272, 0x8273, 0x8274, 0x8275, 0x8276, 0x8277, 0x8278, 0x8279, 0x816d,
    0x815f, 0x816e, 0x814f, 0x8151, 0x814d, 0x8281, 0x8282, 0x8283, 0x8284, 0x8285, 0x8286, 0x8287,
    0x8288, 0x8289, 0x828a, 0x828b, 0x828c, 0x828d, 0x828e, 0x828f, 0x8290, 0x8291, 0x8292, 0x8293,
    0x8294, 0x8295, 0x8296, 0x8297, 0x8298, 0x8299, 0x829a, 0x816f, 0x8162, 0x8170, 0x8150,
};

/* eingebautes Icon: kleine Diskette */
static const char *const DEFAULT_ICON[16] = {
    "................", ".11111111111111.", ".12222222222221.", ".12233333333221.",
    ".12233333333221.", ".12233333553221.", ".12233333553221.", ".12222222222221.",
    ".12222222222221.", ".12244444444221.", ".12244444444221.", ".12244444444221.",
    ".12244444444221.", ".12244444444221.", ".11111111111111.", "................",
};
#define RGB15(r, g, b) ((u_short)(((r) >> 3) | (((g) >> 3) << 5) | (((b) >> 3) << 10)))
static const u_short DEFAULT_CLUT[6] = {
    0, RGB15(16, 16, 40), RGB15(70, 90, 210), RGB15(200, 200, 215), RGB15(245, 245, 245), RGB15(30, 30, 60),
};

static u_long rd32(const u_char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u_long)p[3] << 24); }
static void   wr32(u_char *p, u_long v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static void path_of(char *out, int slot, const char *name)
{
    const char *dev = slot == CARD_SLOT2 ? "bu10:" : "bu00:";
    int i = 0;
    while (*dev) out[i++] = *dev++;
    while (*name && i < 5 + 20) out[i++] = *name++;
    out[i] = 0;
}

/* Icon aus einem TIM (4 Bit, 16x16) uebernehmen; 0 = passt nicht */
static int icon_from_tim(u_char *h, const u_long *tim)
{
    const u_char *t = (const u_char *)tim, *img;
    int i;

    if (!t || rd32(t) != 0x10) return 0;
    if ((rd32(t + 4) & 0x0f) != 0x08) return 0;          /* 4 Bit mit Palette */
    img = t + 8 + rd32(t + 8);                           /* Bildblock hinter dem Palettenblock */
    if (img[8] != 4 || img[9] != 0 || img[10] != 16 || img[11] != 0) return 0;   /* 16x16 */
    for (i = 0; i < 32; i++) h[0x60 + i] = t[20 + i];    /* 16 Farben */
    for (i = 0; i < 128; i++) h[0x80 + i] = img[12 + i];
    return 1;
}

static void default_icon(u_char *h)
{
    int x, y, a, b;
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x += 2) {
            a = DEFAULT_ICON[y][x] == '.' ? 0 : DEFAULT_ICON[y][x] - '0';
            b = DEFAULT_ICON[y][x + 1] == '.' ? 0 : DEFAULT_ICON[y][x + 1] - '0';
            h[0x80 + y * 8 + x / 2] = a | (b << 4);      /* linkes Pixel im unteren Halbbyte */
        }
    }
    for (x = 0; x < 6; x++) {
        h[0x60 + x * 2]     = DEFAULT_CLUT[x] & 0xff;
        h[0x60 + x * 2 + 1] = DEFAULT_CLUT[x] >> 8;
    }
}

#ifdef PSN00BSDK
/* BIOS-Funktion A(0x70): _bu_init() wie bei PSYQ (PSn00bSDK nimmt A(0x55)) */
static void bu_init(void)
{
    __asm__ volatile(
        "li $9, 0x70\n\t"
        "li $8, 0xa0\n\t"
        "jalr $8\n\t"
        "nop"
        :
        :
        : "$2", "$3", "$4", "$5", "$6", "$7", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15",
          "$24", "$25", "$31", "memory");
}

/* _card_clear wie bei PSYQ: Karte als bekannt markieren und den Test-Sektor 63 schreiben */
static void card_clear(long chan)
{
    static u_char zero[128];
    _new_card();
    _card_write(chan, 0x3f, zero);
}

/* BIOS-Funktion B(0x41): format(device) */
static int format(const char *dev)
{
    register const char *a0 __asm__("$4") = dev;
    register int v0 __asm__("$2");
    __asm__ volatile(
        "li $9, 0x41\n\t"
        "li $8, 0xb0\n\t"
        "jalr $8\n\t"
        "nop"
        : "=r"(v0), "+r"(a0)
        :
        : "$3", "$5", "$6", "$7", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15",
          "$24", "$25", "$31", "memory");
    return v0;
}
#endif

static u_long checksum(const u_char *p, int n)
{
    u_long sum = 0x5053;   /* "PS" */
    while (n--) sum = (sum << 5) + (sum >> 27) + *p++;
    return sum;
}

void card_init(void)
{
    static const long spec[4] = { EvSpIOE, EvSpERROR, EvSpTIMOUT, EvSpNEW };
    int i;

    if (s_ready) return;
    s_ready = 1;
    InitCARD(1);   /* 1 = Controller laufen ueber dieselbe Schnittstelle weiter */
    StartCARD();
    BU_INIT();
    EnterCriticalSection();
    for (i = 0; i < 4; i++) s_ev[i] = OpenEvent(HwCARD, spec[i], EvMdNOINTR, NULL);
    ExitCriticalSection();
    for (i = 0; i < 4; i++) EnableEvent(s_ev[i]);
}

static void clear_events(void)
{
    int i;
    for (i = 0; i < 4; i++) TestEvent(s_ev[i]);
}

/* Ergebnis des letzten Kartenzugriffs abwarten (hoechstens 2 Sekunden) */
static int wait_event(void)
{
    long start = VSync(-1);
    int  i;

    for (;;) {
        for (i = 0; i < 4; i++) if (TestEvent(s_ev[i]) == 1) return i;
        if (VSync(-1) - start > 120) return EV_TIMEOUT;
    }
}

/* Steckt eine formatierte Karte? Liest dazu Sektor 0 ("MC") */
static int probe(int slot)
{
    long chan = slot == CARD_SLOT2 ? 0x10 : 0x00;
    int  tries, ev;

    for (tries = 0; tries < 2; tries++) {
        clear_events();
        s_buf[0] = 0;
        if (!_card_read(chan, 0, s_buf)) return CARD_ERROR;
        ev = wait_event();
        if (ev == EV_OK)      return s_buf[0] == 'M' && s_buf[1] == 'C' ? CARD_OK : CARD_UNFORMATTED;
        if (ev == EV_TIMEOUT) return CARD_NO_CARD;
        if (ev == EV_ERROR)   return CARD_ERROR;
        /* neu eingesteckte Karte: bestaetigen und Verzeichnis neu lesen */
        clear_events();
        CARD_CLEAR(chan);
        wait_event();
        BU_INIT();
    }
    return CARD_ERROR;
}

static int used_blocks(int slot)
{
    char path[8];
    struct DIRENTRY entry;
    int used = 0;

    path_of(path, slot, "*");
    if (firstfile(path, &entry)) {
        do used += (entry.size + BLOCK - 1) / BLOCK; while (nextfile(&entry));
    }
    return used;
}

int card_save(int slot, const CardSave *s, const void *data, int size)
{
    char   path[32];
    long   fd;
    int    i, n, r;
    u_char *h = s_buf;

    if (size < 0 || size > CARD_MAX_DATA) return CARD_ERROR;
    card_init();
    if ((r = probe(slot)) != CARD_OK) return r;
    path_of(path, slot, s->name);

    n = (HEADER + META + size + 127) & ~127;            /* Karten schreiben in 128-Byte-Schritten */
    for (i = 0; i < n; i++) h[i] = 0;
    h[0] = 'S';
    h[1] = 'C';
    h[2] = 0x11;                                         /* ein Icon-Bild, keine Animation */
    h[3] = 1;                                            /* ein Block */
    for (i = 0; i < 32 && s->title && s->title[i]; i++) {
        u_char c = (u_char)s->title[i];
        u_short j = (c >= 0x20 && c < 0x7f) ? SJIS[c - 0x20] : 0x8140;
        h[4 + i * 2]     = j >> 8;
        h[4 + i * 2 + 1] = j & 0xff;
    }
    if (!icon_from_tim(h, s->icon)) default_icon(h);
    wr32(h + HEADER, size);
    for (i = 0; i < size; i++) h[HEADER + META + i] = ((const u_char *)data)[i];
    wr32(h + HEADER + 4, checksum(h + HEADER + META, size));

    fd = open(path, O_WRONLY);
    if (fd < 0) {
        fd = open(path, O_CREAT | (1 << 16));             /* neue Datei mit einem Block */
        if (fd < 0) return used_blocks(slot) >= BLOCKS ? CARD_FULL : CARD_ERROR;
        close(fd);
        fd = open(path, O_WRONLY);
        if (fd < 0) return CARD_ERROR;
    }
    r = write(fd, s_buf, n);
    close(fd);
    return r == n ? CARD_OK : CARD_ERROR;
}

int card_load(int slot, const CardSave *s, void *data, int size)
{
    char path[32];
    long fd;
    int  i, n, r;

    if (size < 0 || size > CARD_MAX_DATA) return CARD_ERROR;
    card_init();
    if ((r = probe(slot)) != CARD_OK) return r;
    path_of(path, slot, s->name);

    fd = open(path, O_RDONLY);
    if (fd < 0) return CARD_NOT_FOUND;
    n = (HEADER + META + size + 127) & ~127;
    r = read(fd, s_buf, n);
    close(fd);
    if (r != n) return CARD_BROKEN;                     /* Datei kuerzer: andere Datenstruktur */

    if (s_buf[0] != 'S' || s_buf[1] != 'C' || (int)rd32(s_buf + HEADER) != size ||
        rd32(s_buf + HEADER + 4) != checksum(s_buf + HEADER + META, size)) return CARD_BROKEN;
    for (i = 0; i < size; i++) ((u_char *)data)[i] = s_buf[HEADER + META + i];
    return CARD_OK;
}

int card_exists(int slot, const CardSave *s)
{
    char path[32];
    struct DIRENTRY entry;

    card_init();
    if (probe(slot) != CARD_OK) return 0;
    path_of(path, slot, s->name);
    return firstfile(path, &entry) != 0;
}

int card_free_blocks(int slot)
{
    int r;

    card_init();
    if ((r = probe(slot)) != CARD_OK) return r;
    return BLOCKS - used_blocks(slot);
}

int card_format(int slot)
{
    int r;

    card_init();
    r = probe(slot);
    if (r != CARD_OK && r != CARD_UNFORMATTED) return r;
    return format(slot == CARD_SLOT2 ? "bu10:" : "bu00:") ? CARD_OK : CARD_ERROR;
}

const char *card_message(int result)
{
    switch (result) {
    case CARD_OK:          return "OK";
    case CARD_NO_CARD:     return "NO MEMORY CARD";
    case CARD_NOT_FOUND:   return "NO SAVE DATA";
    case CARD_FULL:        return "MEMORY CARD FULL";
    case CARD_BROKEN:      return "SAVE DATA DAMAGED";
    case CARD_UNFORMATTED: return "MEMORY CARD NOT FORMATTED";
    default:               return "MEMORY CARD ERROR";
    }
}
