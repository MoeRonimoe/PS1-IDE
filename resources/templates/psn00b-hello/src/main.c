/*
 * Hallo Welt fuer die PlayStation (PSn00bSDK)
 *
 * Zeigt Text an und bewegt ein Quadrat mit dem Steuerkreuz.
 * X wechselt die Farbe. Alles steht in dieser einen Datei,
 * damit man die Grundlagen sieht: Bildschirm, Double-Buffering,
 * Ordering Table, Primitive und Controller.
 *
 * PSn00bSDK ist ein freies SDK. Die Grafik-Funktionen heissen fast
 * wie bei Sonys PSYQ (ResetGraph, PutDispEnv, setRGB0 ...), Controller
 * und Text funktionieren etwas anders - siehe Kommentare unten.
 *
 * F5 = bauen und im Emulator starten.
 */
#include <stdint.h>
#include <psxgpu.h>
#include <psxapi.h>
#include <psxpad.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define OT_LEN   8          /* Laenge der Ordering Table (Zeichenreihenfolge) */

static DISPENV  disp[2];    /* zwei Puffer: einer wird angezeigt, ...      */
static DRAWENV  draw[2];    /* ... in den anderen wird gezeichnet          */
static uint32_t ot[2][OT_LEN];
static uint8_t  primbuf[2][4096];
static uint8_t *nextpri;
static int      db = 0;     /* aktueller Puffer (0 oder 1) */
static int      font;       /* Text-Stream von FntOpen */

/* Der BIOS-Controllertreiber schreibt die Tastenzustaende bei jedem
 * Bildaufbau selbst in diese Puffer (einer pro Anschluss). */
static uint8_t  padbuf[2][34];

static void init_graphics(void)
{
    ResetGraph(0);

    SetDefDispEnv(&disp[0], 0, 0,        SCREEN_W, SCREEN_H);
    SetDefDispEnv(&disp[1], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[0], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[1], 0, 0,        SCREEN_W, SCREEN_H);

    /* Hintergrundfarbe: der Zeichenbereich wird jeden Frame damit geloescht */
    setRGB0(&draw[0], 20, 40, 60);
    setRGB0(&draw[1], 20, 40, 60);
    draw[0].isbg = 1;
    draw[1].isbg = 1;

    PutDispEnv(&disp[0]);
    PutDrawEnv(&draw[0]);

    /* Debug-Font in den VRAM laden und Textbereich festlegen.
     * Anders als bei PSYQ bekommt FntPrint die Nummer des Streams. */
    FntLoad(960, 0);
    font = FntOpen(16, 16, SCREEN_W - 32, 64, 0, 256);

    ClearOTagR(ot[0], OT_LEN);
    nextpri = primbuf[0];
    SetDispMask(1);         /* Bild einschalten */
}

static void init_pad(void)
{
    InitPAD(padbuf[0], 34, padbuf[1], 34);
    StartPAD();
    ChangeClearPAD(0);      /* der Treiber soll den VSync-Interrupt nicht quittieren */
}

/* Gedrueckte Tasten von Controller 1 als Bitmaske (PAD_UP, PAD_CROSS ...).
 * Der Treiber liefert gedrueckte Tasten als 0-Bits, darum die Invertierung. */
static uint16_t read_pad(void)
{
    PADTYPE *pad = (PADTYPE *)padbuf[0];

    if (pad->stat != 0)
        return 0;           /* kein Controller angeschlossen */
    /* Nur normale Controller (digital, Analog-Stick, DualShock). Das prueft
     * auch, ob der Treiber schon etwas geschrieben hat: vorher steht nur 0
     * im Puffer, und das saehe aus wie "alle Tasten gedrueckt". */
    if (pad->type != PAD_ID_DIGITAL && pad->type != PAD_ID_ANALOG_STICK && pad->type != PAD_ID_ANALOG)
        return 0;
    return (uint16_t)~pad->btn;
}

static void display(void)
{
    DrawSync(0);            /* warten, bis die GPU fertig ist      */
    VSync(0);               /* warten auf den naechsten Bildaufbau */

    PutDispEnv(&disp[db]);
    PutDrawEnv(&draw[db]);
    DrawOTag(&ot[db][OT_LEN - 1]);
    FntFlush(font);

    db = !db;               /* Puffer tauschen */
    ClearOTagR(ot[db], OT_LEN);
    nextpri = primbuf[db];
}

int main(void)
{
    static const uint8_t colors[4][3] = {
        { 255, 80, 80 }, { 80, 255, 120 }, { 80, 160, 255 }, { 255, 220, 60 }
    };
    int x = SCREEN_W / 2 - 16;
    int y = SCREEN_H / 2;
    int color = 0;
    uint16_t pad, oldPad = 0;
    TILE *tile;

    init_graphics();
    init_pad();

    while (1) {
        pad = read_pad();

        if (pad & PAD_LEFT)  x -= 2;
        if (pad & PAD_RIGHT) x += 2;
        if (pad & PAD_UP)    y -= 2;
        if (pad & PAD_DOWN)  y += 2;
        if ((pad & PAD_CROSS) && !(oldPad & PAD_CROSS)) color = (color + 1) % 4;
        oldPad = pad;

        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > SCREEN_W - 32) x = SCREEN_W - 32;
        if (y > SCREEN_H - 32) y = SCREEN_H - 32;

        /* Ein farbiges Rechteck (TILE) in die Ordering Table haengen */
        tile = (TILE *)nextpri;
        setTile(tile);
        setXY0(tile, x, y);
        setWH(tile, 32, 32);
        setRGB0(tile, colors[color][0], colors[color][1], colors[color][2]);
        addPrim(ot[db], tile);
        nextpri += sizeof(TILE);

        FntPrint(font, "HALLO PLAYSTATION! (PSN00BSDK)\n\n");
        FntPrint(font, "STEUERKREUZ: BEWEGEN\n");
        FntPrint(font, "X: FARBE WECHSELN\n\n");
        FntPrint(font, "POSITION %d, %d\n", x, y);

        display();
    }
    return 0;
}
