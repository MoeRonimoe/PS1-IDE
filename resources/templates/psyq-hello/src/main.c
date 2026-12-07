/*
 * Hallo Welt fuer die PlayStation (PSYQ)
 *
 * Zeigt Text an und bewegt ein Quadrat mit dem Steuerkreuz.
 * X wechselt die Farbe. Alles steht in dieser einen Datei,
 * damit man die Grundlagen sieht: Bildschirm, Double-Buffering,
 * Ordering Table, Primitive und Controller.
 *
 * F5 = bauen und im Emulator starten.
 */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libetc.h>
#include <libgpu.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define OT_LEN   8          /* Laenge der Ordering Table (Zeichenreihenfolge) */

static DISPENV disp[2];     /* zwei Puffer: einer wird angezeigt, ...      */
static DRAWENV draw[2];     /* ... in den anderen wird gezeichnet          */
static u_long  ot[2][OT_LEN];
static char    primbuf[2][4096];
static char   *nextpri;
static int     db = 0;      /* aktueller Puffer (0 oder 1) */

static void init_graphics(void)
{
    ResetGraph(0);

    SetDefDispEnv(&disp[0], 0, 0,        SCREEN_W, SCREEN_H);
    SetDefDispEnv(&disp[1], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[0], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[1], 0, 0,        SCREEN_W, SCREEN_H);

    /* Hintergrundfarbe: der Zeichenbereich wird jeden Frame damit geloescht */
    setRGB0(&draw[0], 30, 20, 60);
    setRGB0(&draw[1], 30, 20, 60);
    draw[0].isbg = 1;
    draw[1].isbg = 1;

    PutDispEnv(&disp[0]);
    PutDrawEnv(&draw[0]);

    /* Debug-Font in den VRAM laden und Textbereich festlegen */
    FntLoad(960, 0);
    FntOpen(16, 16, SCREEN_W - 32, 64, 0, 256);

    ClearOTagR(ot[0], OT_LEN);
    nextpri = primbuf[0];
    SetDispMask(1);         /* Bild einschalten */
}

static void display(void)
{
    DrawSync(0);            /* warten, bis die GPU fertig ist      */
    VSync(0);               /* warten auf den naechsten Bildaufbau */

    PutDispEnv(&disp[db]);
    PutDrawEnv(&draw[db]);
    DrawOTag(&ot[db][OT_LEN - 1]);
    FntFlush(-1);

    db = !db;               /* Puffer tauschen */
    ClearOTagR(ot[db], OT_LEN);
    nextpri = primbuf[db];
}

int main(void)
{
    static const u_char colors[4][3] = {
        { 255, 80, 80 }, { 80, 255, 120 }, { 80, 160, 255 }, { 255, 220, 60 }
    };
    int x = SCREEN_W / 2 - 16;
    int y = SCREEN_H / 2;
    int color = 0;
    u_long pad, oldPad = 0;
    TILE *tile;

    init_graphics();
    PadInit(0);

    while (1) {
        pad = PadRead(0);

        if (pad & PADLleft)  x -= 2;
        if (pad & PADLright) x += 2;
        if (pad & PADLup)    y -= 2;
        if (pad & PADLdown)  y += 2;
        if ((pad & PADRdown) && !(oldPad & PADRdown)) color = (color + 1) % 4;   /* X */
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

        FntPrint("HALLO PLAYSTATION!\n\n");
        FntPrint("STEUERKREUZ: BEWEGEN\n");
        FntPrint("X: FARBE WECHSELN\n\n");
        FntPrint("POSITION %d, %d\n", x, y);

        display();
    }
    return 0;
}
