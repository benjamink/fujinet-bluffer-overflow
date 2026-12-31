/*
 * Proportional text. A line is put together in memory, a bit a pixel, and
 * then painted in one go, so letters can begin at any pixel while the screen
 * is only written in bytes.
 *
 * The fonts are .pf files: https://github.com/nwah/propfont
 */
#include <string.h>
#include "art.h"
#include "type.h"

#define WIDEST 256              /* longer lines take a smaller font */

static unsigned char bits[TYPE_ROWS][TYPE_BYTES];

/* the font in use */
static const unsigned char *widths, *pixels;
static uint8_t lift;            /* its letters start this much above their row */
static uint8_t rows, first, count, columns;

static void use(const unsigned char *font)
{
    uint8_t wide = font[0] & 0x80;

    rows = font[0] & 0x7F;
    first = font[1];
    count = font[2];
    columns = (uint8_t) (count + (wide ? font[4] : 0));
    widths = font + (wide ? 5 : 4);
    pixels = widths + columns;
    lift = font == font_large ? 2 : font == font_small ? 1 : 0;
}

/* TOY SOLDIERS -> Toy Soldiers */
static uint8_t cased(uint8_t c, uint8_t before, uint8_t style)
{
    if ((style & ST_WORDS) && c >= 'A' && c <= 'Z' && before != ' ')
        c += 'a' - 'A';
    return c;
}

/* The width in pixels; with put, also adds the text to bits from pixel x on */
static uint16_t set(const char *s, uint8_t len, uint8_t style, uint16_t x, uint8_t put)
{
    uint16_t start = x;
    uint8_t c, before = ' ', glyph, w, more, r, shift;
    const unsigned char *g;
    unsigned char *b;
    uint16_t two;

    for (; len; --len, before = c) {
        c = (uint8_t) *s++;
        glyph = (uint8_t) (cased(c, before, style) - first);
        if (glyph >= count)
            continue;
        do {                    /* wide letters come in pieces of 8 pixels */
            w = widths[glyph];
            more = w & 0x80;
            if (put && (x >> 3) < TYPE_BYTES - 1) {
                g = pixels + glyph;
                b = bits[0] + (x >> 3);
                shift = (uint8_t) (8 - (x & 7));
                for (r = rows; r; --r) {
                    if (*g) {
                        two = (uint16_t) *g << shift;
                        b[0] |= (unsigned char) (two >> 8);
                        b[1] |= (unsigned char) two;
                    }
                    g += columns;
                    b += TYPE_BYTES;
                }
            }
            if (more) {
                glyph = (uint8_t) (count + (w - 136));
                w = 8;
            }
            x += w;
        } while (more);
    }
    return x - start;
}

/* Chooses the font for a style; returns the text's width */
static uint16_t choose(const char *s, uint8_t style)
{
    uint8_t len = (uint8_t) strlen(s);
    uint16_t w;

    if (style & ST_TALL) {
        use(font_large);
        w = set(s, len, style, 0, 0);
        if (w <= WIDEST)
            return w;
    }
    if (!(style & ST_SMALL)) {
        use(font_plain);
        w = set(s, len, style, 0, 0);
        if (w <= WIDEST)
            return w;
    }
    use(font_small);
    return set(s, len, style, 0, 0);
}

/* The first pixel row of the letters for a row of cells */
static uint16_t top(uint8_t y, uint8_t style)
{
    return (uint16_t) (y * 8 + (style & ST_HALF ? 4 : 0) - lift);
}

static void paint(const char *s, uint8_t len, uint8_t style, uint16_t x, uint16_t line, uint16_t w)
{
    memset(bits, 0, (uint16_t) rows * TYPE_BYTES);
    set(s, len, style, x & 7, 1);
    planar_bits((uint8_t) (x >> 3), line, (uint8_t) (((x & 7) + w + 7) >> 3), rows,
                art_styles[style & ST_MASK] >> 4, bits[0]);
}

/* A line on its paper, which reaches some pixels to both sides */
static void draw(const char *s, uint8_t style, uint16_t x, uint8_t y, uint16_t w, uint8_t side)
{
    uint8_t left = (uint8_t) ((x - side) >> 3);
    uint8_t right = (uint8_t) ((x + w + side + 7) >> 3);
    uint16_t line = (uint16_t) (y * 8 + (style & ST_HALF ? 4 : 0));

    if (!*s)
        return;
    if (right > UI_COLS)
        right = UI_COLS;
    if (style & ST_TALL)
        planar_box(left, line - 2, right - left, 12, art_styles[style & ST_MASK] & 15);
    else
        planar_box(left, line, right - left, 8, art_styles[style & ST_MASK] & 15);
    paint(s, (uint8_t) strlen(s), style, x, top(y, style), w);
}

void type_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    uint8_t side = style & ST_SMALL ? 1 : (style & (ST_HALF | ST_TALL)) == (ST_HALF | ST_TALL) ? 3 : 0;

    draw(s, style, x * 8 + side, y, choose(s, style), side);
}

void type_center(uint8_t y, uint8_t style, const char *s)
{
    uint16_t w = choose(s, style);

    draw(s, style, (320 - w) >> 1, y, w, 4);
}

void type_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    uint16_t w = choose(s, style);

    draw(s, style, x * 8 - w, y, w, 0);
}

void type_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    uint16_t w = choose(s, style), at = x * 8 + 2;
    uint8_t r;

    planar_box(x, y * 8 - 3, max + 1, 14, art_styles[style & ST_MASK] & 15);
    if (*s)
        paint(s, (uint8_t) strlen(s), style, at, top(y, style), w);
    at += w + 1;                /* the cursor: 6 x 9 pixels */
    for (r = 0; r < 9; ++r) {
        uint16_t bar = (uint16_t) (0xFC00 >> (at & 7));

        bits[r][0] = (unsigned char) (bar >> 8);
        bits[r][1] = (unsigned char) bar;
    }
    planar_bits((uint8_t) (at >> 3), y * 8 - 1, 2, 9, art_styles[ST_PICK] & 15, bits[0]);
}

/* How much of s goes into a line of w pixels; whole words if at all possible */
static uint8_t fit(const char *s, uint8_t style, uint16_t w)
{
    uint8_t len = 0, cut = 0;
    uint16_t x = 0;

    while (s[len]) {
        if (s[len] == ' ')
            cut = len;
        x += set(s + len, 1, style, 0, 0);
        if (x > w)
            return cut ? cut : len;
        ++len;
    }
    return len;
}

static uint8_t lines(const char *s, uint8_t style, uint16_t w, uint8_t x, uint16_t y, uint8_t step, uint8_t show)
{
    uint8_t n = 0, len;

    while (*s) {
        len = fit(s, style, w);
        if (show)
            paint(s, len, style, x * 8, y + n * step, w);
        ++n;
        s += len;
        while (*s == ' ')
            ++s;
    }
    return n;
}

void type_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    uint8_t step = 14, n;

    use(font_large);
    n = lines(s, style, w * 8, 0, 0, 0, 0);
    if (n * step > h * 8) {
        use(font_plain);
        step = 11;
        n = lines(s, style, w * 8, 0, 0, 0, 0);
    }
    lines(s, style, w * 8, x, y * 8 + ((h * 8 - n * step) >> 1) + 1, step, 1);
}
