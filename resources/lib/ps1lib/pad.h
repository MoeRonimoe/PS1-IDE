/*
 * pad.h - Controller-Eingabe (Teil von ps1lib, PS1 IDE)
 *
 *   pad_init();
 *   while (1) {
 *       pad_update();                              // einmal pro Frame
 *       if (pad_held(0, PADLleft))  x--;           // solange gedrueckt
 *       if (pad_pressed(0, PADRdown)) springen();  // nur im Moment des Drueckens (X)
 *       if (pad_repeat(0, PADLdown)) cursor++;     // mit Tastenwiederholung (Menues)
 *       ...
 *   }
 *
 * Tasten: PADLup/PADLdown/PADLleft/PADLright (Steuerkreuz),
 *         PADRup (Dreieck), PADRdown (X), PADRleft (Viereck), PADRright (Kreis),
 *         PADL1, PADL2, PADR1, PADR2, PADstart, PADselect
 * Lizenz: MIT
 */
#ifndef PS1LIB_PAD_H
#define PS1LIB_PAD_H

#include <sys/types.h>
#include <libetc.h>

void pad_init(void);
void pad_update(void);
int  pad_held(int port, u_short mask);
int  pad_pressed(int port, u_short mask);
int  pad_released(int port, u_short mask);
int  pad_repeat(int port, u_short mask);

#endif
