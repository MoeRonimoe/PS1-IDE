/*
 * menu.c - Einfache Menues mit dem Debug-Font (Teil von ps1lib, PS1 IDE)
 * Lizenz: MIT
 */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "menu.h"
#include "gfx.h"
#include "pad.h"

#define LINE_H   8   /* Zeilenhoehe des Debug-Fonts                  */
#define CHAR_W   8   /* Zeichenbreite des Debug-Fonts                */
#define ITEM_H   16  /* Abstand der Eintraege (doppelte Zeilenhoehe) */
#define MAX_COLS 38  /* maximale Zeichen pro Zeile (320 Pixel)       */

/* Hoehe des Textbereichs: Titel + Leerzeile + Eintraege mit Leerzeilen */
static int menu_height(int count)
{
    return 2 * LINE_H + count * ITEM_H;
}

static int str_len(const char *s)
{
    int n = 0;
    while (s && s[n]) n++;
    return n;
}

static int num_len(int v)
{
    int n = v < 0 ? 2 : 1;
    if (v < 0) v = -v;
    while (v >= 10) { v /= 10; n++; }
    return n;
}

/* Breite des Wertfeldes "< NORMAL >" eines Eintrags (0 = kein Wert) */
static int value_width(const MenuItem *it)
{
    int i, w = 0;
    if (!it->value) return 0;
    if (it->names) {
        for (i = 0; i <= it->max - it->min; i++) {
            int l = str_len(it->names[i]);
            if (l > w) w = l;
        }
    } else {
        w = num_len(it->min);
        if (num_len(it->max) > w) w = num_len(it->max);
    }
    return w + 4;   /* "< " und " >" */
}

void menu_init(Menu *m, const char *title, const MenuItem *items, int count, int x, int y, int w)
{
    int i, labelW = 0, valueW = 0, cols, need;

    m->title   = title;
    m->items   = items;
    m->count   = count;
    m->cursor  = 0;
    m->x       = x;
    m->y       = y;
    m->changed = 0;
    m->moved   = 0;

    /* Breite so waehlen, dass jede Zeile in eine Textzeile passt. Eine zu lange Zeile wuerde
       der Font umbrechen und alle folgenden Eintraege verschieben. */
    for (i = 0; i < count; i++) {
        if (str_len(items[i].label) > labelW) labelW = str_len(items[i].label);
        if (value_width(&items[i]) > valueW) valueW = value_width(&items[i]);
    }
    cols = 2 + labelW + (valueW ? 2 + valueW : 0);
    if (str_len(title) > cols) cols = str_len(title);
    need = (cols + 1) * CHAR_W;          /* eine Spalte Reserve gegen Umbruch */
    if (w < need) w = need;
    if (w > (MAX_COLS + 1) * CHAR_W) w = (MAX_COLS + 1) * CHAR_W;
    if (x + w > GFX_SCREEN_W - 8) {     /* nach links schieben statt abschneiden */
        m->x = GFX_SCREEN_W - 8 - w;
        if (m->x < 8) m->x = 8;
    }
    m->w      = w;
    m->stream = gfx_text_open(m->x, y, w, menu_height(count));
}

int menu_update(Menu *m)
{
    const MenuItem *it;
    int old = m->cursor;

    m->changed = 0;
    m->moved   = 0;
    if (m->count <= 0) return MENU_NONE;

    if (pad_repeat(0, PADLdown)) m->cursor = (m->cursor + 1) % m->count;
    if (pad_repeat(0, PADLup))   m->cursor = (m->cursor + m->count - 1) % m->count;
    m->moved = (m->cursor != old);

    it = &m->items[m->cursor];
    if (it->value) {
        if (pad_repeat(0, PADLright) && *it->value < it->max) { (*it->value)++; m->changed = 1; }
        if (pad_repeat(0, PADLleft)  && *it->value > it->min) { (*it->value)--; m->changed = 1; }
    }

    if (pad_pressed(0, PADRdown) || pad_pressed(0, PADstart)) return m->cursor;
    if (pad_pressed(0, PADRright) || pad_pressed(0, PADRup)) return MENU_BACK;
    return MENU_NONE;
}

/* Text an Position pos in line schreiben (ohne Ueberlauf), liefert neue Position */
static int put_str(char *line, int pos, int cols, const char *s)
{
    while (*s && pos < cols) line[pos++] = *s++;
    return pos;
}

static int put_num(char *line, int pos, int cols, int v)
{
    char tmp[12];
    int n = 0;
    if (v < 0) { if (pos < cols) line[pos++] = '-'; v = -v; }
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n && pos < cols) line[pos++] = tmp[--n];
    return pos;
}

/* Eine Menuezeile: "> LABEL      < WERT >", Wert rechtsbuendig, Name im Feld zentriert */
static void build_line(const Menu *m, int i, char *line, int cols)
{
    const MenuItem *it = &m->items[i];
    int pos, k, vw, inner, len, pad;

    for (k = 0; k < cols; k++) line[k] = ' ';
    line[0] = (i == m->cursor) ? '>' : ' ';
    put_str(line, 2, cols, it->label);

    vw = value_width(it);
    if (vw) {
        pos   = cols - vw;
        if (pos < 2 + str_len(it->label) + 1) pos = 2 + str_len(it->label) + 1;
        inner = vw - 4;
        pos   = put_str(line, pos, cols, "< ");
        if (it->names) {
            const char *name = it->names[*it->value - it->min];
            len = str_len(name);
            pad = (inner - len) / 2;
            pos = put_str(line, pos + pad, cols, name);
            pos += inner - len - pad;
        } else {
            len = num_len(*it->value);
            pos = put_num(line, pos + (inner - len), cols, *it->value);
        }
        put_str(line, pos, cols, " >");
    }
    /* Leerzeichen am Ende abschneiden */
    for (k = cols; k > 0 && line[k - 1] == ' '; k--) ;
    line[k] = 0;
}

void menu_draw(Menu *m)
{
    char line[MAX_COLS + 2];
    int i;
    int cols   = m->w / CHAR_W - 1;
    int height = menu_height(m->count);
    int pulse  = gfx_frame_count() & 31;
    int barY;
    u_char glow;

    if (cols > MAX_COLS) cols = MAX_COLS;
    if (pulse > 15) pulse = 31 - pulse;
    glow = (u_char)(96 + pulse * 6);

    /* Titel, Leerzeile, Eintraege (je mit Leerzeile dazwischen) */
    FntPrint(m->stream, "%s\n\n", m->title);
    for (i = 0; i < m->count; i++) {
        build_line(m, i, line, cols);
        FntPrint(m->stream, "%s\n\n", line);
    }

    /* Markierungsbalken (vorne) und halbtransparenter Hintergrund (dahinter) */
    barY = m->y + 2 * LINE_H + m->cursor * ITEM_H - 4;
    gfx_rect(m->x - 4, barY, m->w + 8, LINE_H + 7, 40, 40, glow, 0);
    gfx_rect_alpha(m->x - 8, m->y - 8, m->w + 16, height + 4, 0, 0, 48, 1);
}
