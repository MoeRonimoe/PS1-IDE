/*
 * menu.h - Einfache Menues mit dem Debug-Font (Teil von ps1lib, PS1 IDE)
 * Benoetigt gfx.c und pad.c.
 *
 *   static const char *diffNames[] = { "EASY", "NORMAL", "HARD" };
 *   static int difficulty = 1;
 *
 *   static const MenuItem items[] = {
 *       { "START GAME" },
 *       { "DIFFICULTY", &difficulty, 0, 2, diffNames },   // mit links/rechts aenderbar
 *       { "CREDITS" },
 *   };
 *   static Menu menu;
 *
 *   menu_init(&menu, "MAIN MENU", items, 3, 96, 80, 128);
 *   ...
 *   int choice = menu_update(&menu);   // pro Frame: Eingabe auswerten
 *   if (choice == 0) start_game();
 *   if (choice == MENU_BACK) ...;      // Kreis oder Dreieck
 *   menu_draw(&menu);                  // pro Frame: zeichnen
 *
 * Lizenz: MIT
 */
#ifndef PS1LIB_MENU_H
#define PS1LIB_MENU_H

#define MENU_NONE (-1)   /* nichts ausgewaehlt          */
#define MENU_BACK (-2)   /* Kreis/Dreieck gedrueckt      */

typedef struct {
    const char         *label;
    int                *value;  /* optional: Wert, aenderbar mit links/rechts */
    int                 min, max;
    const char * const *names;  /* optional: Anzeigenamen fuer value         */
} MenuItem;

typedef struct {
    const char     *title;
    const MenuItem *items;
    int             count;
    int             cursor;
    int             x, y, w;    /* Position und Breite in Pixeln (w waechst bei Bedarf) */
    int             stream;     /* Font-Stream (intern)          */
    int             changed;    /* 1, wenn sich ein Wert in diesem Frame geaendert hat  */
    int             moved;      /* 1, wenn sich der Cursor in diesem Frame bewegt hat   */
} Menu;

void menu_init(Menu *m, const char *title, const MenuItem *items, int count, int x, int y, int w);
int  menu_update(Menu *m);
void menu_draw(Menu *m);

#endif
