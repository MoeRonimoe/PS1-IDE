/*
 * card.h - Spielstaende auf der Memory Card (Teil von ps1lib, PS1 IDE)
 *
 *   typedef struct { int best; int level; } SaveData;
 *   static SaveData save;
 *   static const CardSave slot = { "BESLES-99999MYGAME", "MEIN SPIEL", (u_long *)ASSET_ICON };
 *
 *   card_init();                                           // einmal beim Start, nach pad_init()
 *   if (card_load(CARD_SLOT1, &slot, &save, sizeof save) != CARD_OK) { ... Standardwerte ... }
 *   card_save(CARD_SLOT1, &slot, &save, sizeof save);      // z. B. nach einem neuen Rekord
 *
 * Ein Spielstand belegt einen Block (8 KB) und darf bis CARD_MAX_DATA Byte gross sein. Im
 * Memory-Card-Menue der PlayStation erscheint er mit Titel und Icon. Das Icon ist ein TIM-Asset
 * mit 16x16 Pixeln und 4 Bit (16 Farben); 0 = eingebautes Disketten-Icon.
 * Dateinamen: "B" + Region (E = Europa, A = USA, I = Japan) + "SLES-" + 5 Ziffern + bis zu
 * 8 Zeichen, zusammen hoechstens 20 Zeichen, z. B. "BESLES-99999MYGAME".
 * Speichern dauert etwa eine halbe Sekunde; das Programm wartet so lange. Steckt keine Karte,
 * melden card_save/card_load nach spaetestens zwei Sekunden CARD_NO_CARD.
 * Lizenz: MIT
 */
#ifndef PS1LIB_CARD_H
#define PS1LIB_CARD_H

#include <sys/types.h>

#define CARD_SLOT1 0
#define CARD_SLOT2 1

#define CARD_OK           0
#define CARD_NO_CARD     (-1)   /* keine Karte im Steckplatz                     */
#define CARD_NOT_FOUND   (-2)   /* kein Spielstand mit diesem Namen              */
#define CARD_FULL        (-3)   /* kein freier Block                             */
#define CARD_BROKEN      (-4)   /* Spielstand beschaedigt oder von anderer Groesse */
#define CARD_ERROR       (-5)   /* Lese-/Schreibfehler                           */
#define CARD_UNFORMATTED (-6)   /* Karte steckt, ist aber nicht formatiert       */

#define CARD_MAX_DATA    (8192 - 256 - 8)

typedef struct {
    const char   *name;    /* Dateiname auf der Karte (max. 20 Zeichen)            */
    const char   *title;   /* Anzeige im Memory-Card-Menue (max. 32 Zeichen ASCII)  */
    const u_long *icon;    /* TIM, 16x16 Pixel, 4 Bit - oder 0 fuer das Standard-Icon */
} CardSave;

void card_init(void);
int  card_save(int slot, const CardSave *s, const void *data, int size);
int  card_load(int slot, const CardSave *s, void *data, int size);
int  card_exists(int slot, const CardSave *s);   /* 1 = Spielstand vorhanden */
int  card_free_blocks(int slot);                  /* freie Bloecke (0..15) oder Fehlercode < 0 */
int  card_format(int slot);                       /* Karte formatieren: LOESCHT ALLE Spielstaende! */
const char *card_message(int result);            /* kurzer Text fuer FntPrint */

#endif
