/*
 * The CoCo's screen: PMODE 4, 256 x 192 pixels in black and white, and in the
 * colors that a television makes of stripes. The 40 columns of the layout are
 * 6.4 pixels wide here; the letters are proportional, so the text fits.
 *
 * The fonts are .pf files: https://github.com/nwah/propfont
 */
#include <string.h>
#include "bluffer.h"
#include "fonts.h"
#include "screen.h"

/* cmoc multiplies bytes to a byte: hence the casts */
#define X(cell)    ((int) (cell) * 32 / 5)      /* cells to pixels */
#define LINE(y)    (SCREEN + (uint16_t) (y) * STRIDE)
#define WIDEST  250

uint8_t ui_hz = 60;

static uint8_t title_color;     /* the scene's; the shadows have the other */

static const uint8_t scenes[SC_COUNT] = { COLOR_1, COLOR_2, COLOR_1, COLOR_2, COLOR_1, COLOR_2 };

char *strncat(char *to, const char *from, size_t max)
{
    char *end = to + strlen(to);

    while (max-- && *from)
        *end++ = *from++;
    *end = 0;
    return to;
}

/* ---- areas ---- */

static uint8_t paper(uint8_t style)
{
    switch (style & ST_MASK) {
    case ST_CARD: return 0xFF;
    case ST_PICK:
    case ST_GOOD: return COLOR_1;
    case ST_BAD:  return COLOR_2;
    }
    return 0;
}

/* The bytes that some columns of cells take */
static uint8_t edge(uint8_t x)
{
    return (uint8_t) ((x * 4 + 2) / 5);
}

static void area(uint8_t x, uint8_t line, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t left, value;
    int wide;

    left = edge(x);
    wide = (int) (edge(x + w) - left) * 8;
    x = left * 8;
    value = paper(style);
    style &= ST_MASK;
    if (!wide)
        return;
    if (h > 8 && (value == COLOR_1 || style == ST_INPUT)) {
        box(x, line, wide, h, 0xFF);            /* a frame, for screens without colors, too */
        x += 2;
        wide -= 4;
        ++line;
        h -= 2;
    }
    box(x, line, wide, h, value);
}

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t line;

    line = y * 8;
    h *= 8;
    if (style & ST_TALL) {
        if (style & ST_SMALL) { /* a row and a half for each */
            line += style & ST_HALF ? 3 : -1;
            h = 11;
        } else {
            line -= 2;
            h = 14;
        }
    } else if (h > 8 && !(style & ST_MASK)) {
        if (h == 32) {          /* a question under the menu, whose last line is half a row lower */
            line += 4;
            h = 28;
        } else {
            line -= 2;          /* what stands out above the first row */
            h += 2;
        }
    }
    if (h == 24 && (style & ST_MASK)) {         /* like ui_card() */
        line += 2;
        h = 22;
    }
    area(x, line, w, h, style);
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t left, right, line;

    left = edge(x) * 8;
    right = edge(x + w) * 8;
    line = y * 8;
    h *= 8;
    line += 2;                  /* some air above */
    h -= 2;
    box(left + 6, line + 5, right - left, h, (uint8_t) ~title_color);
    area(x, line, w, h, style);
}

void ui_clear(uint8_t scene)
{
    title_color = scenes[scene];
    memset(SCREEN, 0, 6144);
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    static const uint8_t *art;
    uint8_t *p;
    uint8_t i;

    art = art_faces + (uint16_t) slot * 32;
    p = LINE(y * 8) + edge(x);
    for (i = 0; i < 16; ++i) {
        p[0] = *art++;
        p[1] = *art++;
        p += STRIDE;
    }
}

/* Packed by lz() in tools/mkart.py, as differences from the line above */
void ui_logo(void)
{
    const uint8_t *src = art_logo, *from;
    uint8_t *d = SCREEN;
    uint8_t n;

    ui_clear(SC_MENU);
    while (d < LINE(LOGO_ROWS * 8)) {
        n = *src++;
        if (n < 128) {
            from = src;
            src += ++n;
        } else {
            n -= 126;
            from = d - *src++;
        }
        for (; n; --n)
            *d++ = *from++;
    }
    for (d = SCREEN + STRIDE; d < LINE(LOGO_ROWS * 8); ++d)
        *d ^= d[-STRIDE];
}

/* ---- letters ---- */

static const uint8_t *widths, *pixels;
static uint8_t first, count;
static uint8_t words;           /* TOY SOLDIERS -> Toy Soldiers */

static void use(const uint8_t *f)
{
    blit_rows = f[0] & 0x7F;
    first = f[1];
    count = f[2];
    blit_step = count;
    if (f[0] & 0x80) {          /* some letters have several pieces */
        blit_step += f[4];
        ++f;
    }
    widths = f + 4;
    pixels = widths + blit_step;
}

/* The width in pixels. With a mode that is not MEASURE, draws it, too. */
#define MEASURE 2

static int set(const char *s, uint8_t len, int x, uint8_t line, uint8_t mode)
{
    uint8_t *row, *to;
    uint8_t c, before, glyph, piece, shift;
    int start;

    start = x;
    before = ' ';
    row = LINE(line);
    for (; len; --len, before = c) {
        c = *s++;
        glyph = c - first;
        if (count > 64) {
            if (words && c >= 'A' && c <= 'Z' && before != ' ')
                glyph += 32;
        } else if (c >= 'a')
            glyph -= 32;        /* the small font has capitals only */
        if (glyph >= count)
            continue;
        for (;;) {
            piece = widths[glyph];
            if (mode != MEASURE) {
                shift = (uint8_t) (x & 7);
                to = row + (x >> 3);
                if (shift)
                    shift = (uint8_t) (1 << (8 - shift));
                else {
                    shift = 1;  /* the second of the two bytes */
                    --to;
                }
                blit(pixels + glyph, to, shift, mode);
            }
            if (!(piece & 0x80))
                break;
            glyph = piece - 136 + count;
            x += 8;
        }
        x += piece;
    }
    return x - start;
}

/* Chooses a font for a line, whose width it returns. */
static int choose(const char *s, uint8_t style)
{
    uint8_t len;
    int w;

    words = style & ST_WORDS;
    len = (uint8_t) strlen(s);
    if (style & ST_TALL) {
        use(font_large);
        w = set(s, len, 0, 0, MEASURE);
        if (w <= WIDEST)
            return w;
    }
    if (!(style & ST_SMALL)) {
        use(font_plain);
        w = set(s, len, 0, 0, MEASURE);
        if (w <= WIDEST)
            return w;
    }
    use(font_small);
    return set(s, len, 0, 0, MEASURE);
}

static uint8_t top(uint8_t y, uint8_t style)
{
    y *= 8;
    if (style & ST_HALF)
        y += 4;
    return blit_rows == 10 && count > 64 ? y : y - 1;
}

static void draw(const char *s, uint8_t style, int x, uint8_t line, int w, uint8_t chip)
{
    static const int8_t around[12] = { -1, -1, 1, -1, -1, 1, 1, 1, -2, 0, 2, 0 };
    uint8_t len, lead;

    len = (uint8_t) strlen(s);
    lead = count <= 64 ? 2 : 0;          /* empty rows */
    if (chip) {                                 /* a white label */
        box(x - 2, line + lead - 1, w + 3, blit_rows - lead + 1, 0xFF);
        set(s, len, x, line, CLEAR);
        return;
    }
    switch (style & ST_MASK) {
    case ST_CARD:
        set(s, len, x, line, CLEAR);
        return;
    case ST_BACK:
    case ST_DIM:
        box(x, line + lead, w, blit_rows - lead, 0);
        break;
    case ST_PICK:                               /* on stripes: with an outline */
    case ST_GOOD:
    case ST_BAD:
        for (lead = 0; lead < sizeof(around); lead += 2)
            set(s, len, x + around[lead], line + around[lead + 1], CLEAR);
    }
    set(s, len, x, line, SET);
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    int w;
    uint8_t chip;

    if (!*s)
        return;
    w = choose(s, style);
    chip = (uint8_t) ((style & ST_MASK) >= ST_PICK && !(style & ST_WORDS) &&
                      ((style & ST_SMALL) || (style & (ST_TALL | ST_HALF)) == (ST_TALL | ST_HALF)));
    x = (uint8_t) X(x);
    if (chip || ((style & ST_MASK) <= ST_DIM && !(style & ST_WORDS)))
        x += 3;                                 /* off the face beside it */
    draw(s, style, x, top(y, style), w, chip);
}

void ui_center(uint8_t y, uint8_t style, const char *s)
{
    int w;

    if (!*s)
        return;
    w = choose(s, style & ~ST_SMALL);
    draw(s, style, (256 - w) >> 1, top(y, style), w,
         (uint8_t) ((style & ST_MASK) >= ST_PICK && (style & ST_SMALL)));
}

void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    int w;

    w = choose(s, style);
    draw(s, style, X(x) - w, top(y, style), w, 0);
}

void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    int left, w, room;
    uint8_t line;

    left = X(x);
    room = X(max + 1);
    line = y * 8;
    box(left, line - 3, room, 14, 0);
    if (!(style & ST_WORDS))
        box(left, line + 12, room, 1, 0xFF);
    w = choose(s, style);
    while (w > room - 10)                       /* the end of it is what counts */
        w = set(++s, (uint8_t) strlen(s), 0, 0, MEASURE);
    if (*s)
        draw(s, ST_INPUT, left + 2, top(y, style), w, 0);
    box(left + w + 3, line - 1, 6, 10, 0xFF);   /* the cursor */
}

/* How much of s goes into a line; whole words if at all possible */
static uint8_t fit(const char *s, int w)
{
    uint8_t len, cut;

    cut = 0;
    for (len = 0; s[len]; ++len) {
        if (s[len] == ' ')
            cut = len;
        w -= set(s + len, 1, 0, 0, MEASURE);
        if (w < 0)
            return cut ? cut : len;
    }
    return len;
}

static uint8_t lines(const char *s, int x, uint8_t line, int w, uint8_t step, uint8_t show)
{
    uint8_t n, len;

    for (n = 0; *s; ++n) {
        len = fit(s, w);
        if (show)
            set(s, len, x, line, CLEAR);
        line += step;
        s += len;
        while (*s == ' ')
            ++s;
    }
    return n;
}

void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    uint8_t step;
    int left, wide;

    words = 0;
    left = X(x);
    wide = X(w);
    h *= 8;
    step = 14;
    use(font_large);
    style = lines(s, 0, 0, wide, 0, 0) * step;
    if (style > h) {
        step = 11;
        use(font_plain);
        style = lines(s, 0, 0, wide, 0, 0) * step;
    }
    lines(s, left, y * 8 + ((h - style) >> 1) + 1, wide, step, 1);
}

/* Small letters at twice their size on a band of color; they are first drawn
 * below it, where nothing is yet. */
void ui_big(uint8_t y, uint8_t style, const char *s)
{
    uint8_t line, len, i, color;
    uint8_t *to, *from;
    int x;

    line = y * 8;
    color = paper(style);
    if ((style & ST_MASK) == ST_TITLE)
        color = title_color;
    box(0, line, 256, 16, color);
    to = LINE(line);
    from = to + 24 * STRIDE;
    words = 0;
    len = (uint8_t) strlen(s);
    use(font_small);
    x = set(s, len, 0, 0, MEASURE);
    if (x > 124) {
        x = choose(s, ST_TALL);
        draw(s, ST_PICK, (256 - x) >> 1, line + 2, x, 0);
        return;
    }
    x = (128 - x) >> 1;
    for (i = 0; i < 3; ++i) {
        box(0, line + 22, 256, 12, 0);
        use(font_small);
        set(s, len, i == 0 ? x - 1 : i == 1 ? x + 1 : x, line + 22, SET);
        expand(from, i == 0 ? to : i == 1 ? to + 2 * STRIDE : to + STRIDE, i < 2 ? CLEAR : SET);
    }
    box(0, line + 16, 256, 18, 0);
}

/* ---- opening and closing ---- */

const char *ui_open(int argc, char **argv)
{
    (void) argc;
    (void) argv;
    memset(SCREEN, 0, 6144);
    sys_start();
    return 0;
}

void ui_close(void)
{
    sys_restart();
}

char *ui_memory(void)
{
    return REPLIES;
}

/* ---- keys, time, sound ---- */

uint8_t ui_key(void)
{
    uint8_t c;

    c = sys_key();
    switch (c) {
    case 3:    return K_ESC;            /* Break */
    case 12:   return K_TAB;            /* Clear */
    case 10:   return K_DOWN;
    case 0x5E: return K_UP;
    }
    return c;                           /* Enter and the left arrow are right as they are */
}

uint16_t ui_ticks(void)
{
    return sys_ticks;
}

void ui_idle(void)
{
    sys_wait();
}

void ui_sound(uint8_t sound)
{
    static const uint8_t tunes[SND_COUNT][5] = {        /* half a wave in steps of 9 us */
        { 107, 85, 0, 0, 0 },
        { 71, 53, 0, 0, 0 },
        { 250, 250, 0, 0, 0 },
        { 142, 151, 160, 180, 0 },
        { 107, 85, 71, 53, 0 }
    };
    static const uint8_t *t;

    for (t = tunes[sound]; *t; ++t)
        sys_beep(*t, 18000 / *t);
}
