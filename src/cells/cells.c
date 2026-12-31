/* Placing text on screens where every character takes one cell */
#include <string.h>
#include "bluffer.h"

void cell_center(uint8_t y, uint8_t style, const char *s)
{
    ui_text((uint8_t) ((UI_COLS - (uint8_t) strlen(s)) / 2), y, style, s);
}

void cell_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    ui_text((uint8_t) (x - (uint8_t) strlen(s)), y, style, s);
}

void cell_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    static uint8_t len;

    len = (uint8_t) strlen(s);
    style &= ST_MASK;
    ui_text(x, y, style, s);
    ui_fill((uint8_t) (x + len), y, 1, 1, ST_PICK);
    if (len < max)
        ui_fill((uint8_t) (x + len + 1), y, (uint8_t) (max - len), 1, style);
}

/* Lays words out in lines of w; draws them unless y is 0xFF. Returns the lines. */
static uint8_t wrap(uint8_t x, uint8_t y, uint8_t w, uint8_t style, const char *s)
{
    static char line[UI_COLS + 1];
    static uint8_t lines, len, cut;

    for (lines = 0; *s; ++lines) {
        cut = len = 0;
        while (s[len] && len < w) {
            if (s[len] == ' ')
                cut = len;
            ++len;
        }
        if (!s[len] || s[len] == ' ' || !cut)
            cut = len;
        if (y != 0xFF) {
            memcpy(line, s, cut);
            line[cut] = 0;
            ui_text(x, (uint8_t) (y + lines), style, line);
        }
        s += cut;
        while (*s == ' ')
            ++s;
    }
    return lines;
}

void cell_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    wrap(x, (uint8_t) (y + (h - wrap(0, 0xFF, w, 0, s)) / 2), w, style, s);
}
