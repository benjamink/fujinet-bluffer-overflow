/*
 * The Apple II's screen: hi-res, 280 x 192. Its bytes of 7 pixels are just the
 * 40 columns of the layout. Pixels that stand alone have a color by their
 * column and bit 7 of their byte; two beside each other are white. Text is
 * drawn by propfont, which leaves bit 7 alone.
 */
#include <apple2.h>
#include <string.h>
#include "bluffer.h"
#include "fonts.h"
#include "propfont.h"
#include "pf_wrap.h"
#include "screen.h"

#define POKE(address)  (*(volatile uint8_t *) (address) = 0)
#define TOUCH(address) __asm__("bit %w", address)     /* cc65 leaves out a read for nothing */
#define KEYBOARD       (*(volatile uint8_t *) 0xC000)

#define WIDEST 268

enum { BLACK, WHITE, VIOLET, GREEN, BLUE, ORANGE };

/* What their bytes are in even and odd columns */
static const uint8_t evens[] = { 0x00, 0x7F, 0x55, 0x2A, 0xD5, 0xAA };
static const uint8_t odds[]  = { 0x00, 0x7F, 0x2A, 0x55, 0xAA, 0xD5 };

uint8_t ui_hz = 60;

static uint8_t title_color, shadow_color;
static char text[UI_COLS + 1];
static const uint8_t *font;     /* the one chosen */

static const uint8_t scenes[SC_COUNT][2] = {
    { VIOLET, BLUE }, { ORANGE, VIOLET }, { BLUE, ORANGE }, { VIOLET, GREEN }, { BLUE, VIOLET }, { VIOLET, BLUE }
};
static const uint8_t papers[ST_COUNT] = {
    BLACK, BLACK, BLACK, WHITE, BLUE, BLACK, GREEN, ORANGE
};
static const uint8_t face_colors[MAX_PLAYERS] = {
    ORANGE, BLUE, WHITE, GREEN, VIOLET, ORANGE, BLUE, WHITE
};

/* ---- areas ---- */

static void fill(uint8_t x, uint8_t line, uint8_t w, uint8_t h, uint8_t color)
{
    if (h > 192 - line)         /* text on the last row has its descenders below */
        h = 192 - line;
    box_x = x;
    box_line = line;
    box_w = w;
    box_h = h;
    box_even = evens[color];
    box_odd = odds[color];
    box();
}

/* Colors have a white frame, which shows them on screens without colors, too. */
static void area(uint8_t x, uint8_t line, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t color;
    static uint8_t *p;

    color = papers[style];
    if (h <= 8 || (color <= WHITE && style != ST_INPUT)) {
        fill(x, line, w, h, color);
        return;
    }
    fill(x, line, w, h, WHITE);
    fill(x, line + 1, w, h - 2, color);
    w += x - 1;
    for (h -= 2; h; --h) {
        p = pf_line(++line);
        p[x] |= 0x03;
        p[w] |= 0x60;
    }
}

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t line;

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
    area(x, line, w, h, style & ST_MASK);
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t line;

    line = y * 8 + 2;           /* some air above */
    h = h * 8 - 2;
    fill(x + 1, line + 5, x + w < UI_COLS ? w : w - 1, h, shadow_color);
    area(x, line, w, h, style);
}

void ui_clear(uint8_t scene)
{
    title_color = scenes[scene][0];
    shadow_color = scenes[scene][1];
    memset(SCREEN, 0, 0x2000);
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    static const uint8_t *art;
    static uint8_t *p;
    static uint8_t i, a, b;

    art = art_faces + slot * 32;
    i = face_colors[slot];
    a = evens[i];
    b = odds[i];
    if (x & 1) {
        i = a;
        a = b;
        b = i;
    }
    y *= 8;
    for (i = 16; i; --i) {
        if (i == 11)            /* only ears and hair are colored: eyes need all pixels */
            a = b = 0x7F;
        p = pf_line(y++) + x;
        p[0] = a & (*art++ | 0x80);
        p[1] = b & (*art++ | 0x80);
    }
}

/* Packed by lz() in tools/mkart.py, as differences from the line above */
void ui_logo(void)
{
    static uint8_t ring[256];
    static uint8_t above[UI_COLS];
    static const uint8_t *src;
    static uint8_t *p;
    static uint8_t n, at, back, col, line, c;

    ui_clear(SC_MENU);
    memset(above, 0, sizeof(above));
    src = art_logo;
    at = col = line = 0;
    p = pf_line(0);
    while (line < LOGO_ROWS * 8) {
        n = *src++;
        if (n < 128) {
            ++n;
            back = 0;
        } else {
            n -= 126;
            back = *src++;
        }
        for (; n; --n) {
            c = back ? ring[(uint8_t) (at - back)] : *src++;
            ring[at++] = c;
            p[col] = above[col] ^= c;
            if (++col == UI_COLS) {
                col = 0;
                p = pf_line(++line);
            }
        }
    }
}

/* ---- text ---- */

/* TOY SOLDIERS -> Toy Soldiers, in a copy */
static void take(const char *s, uint8_t style)
{
    static uint8_t i, c, before;

    before = ' ';
    for (i = 0; i < UI_COLS && (c = s[i]) != 0; ++i) {
        if ((style & ST_WORDS) && c >= 'A' && c <= 'Z' && before != ' ')
            c += 32;
        text[i] = before = c;
    }
    text[i] = 0;
}

static unsigned use(const uint8_t *f)
{
    font = f;
    pf_set_font(f);
    return pf_text_width(text);
}

/* Chooses a font for s, in text from now on; returns its width. */
static unsigned choose(const char *s, uint8_t style)
{
    static unsigned w;

    take(s, style);
    if (style & ST_TALL) {
        w = use(font_large);
        if (w <= WIDEST)
            return w;
    }
    if (!(style & ST_SMALL)) {
        w = use(font_plain);
        if (w <= WIDEST)
            return w;
    }
    return use(font_small);
}

static uint8_t top(uint8_t y, uint8_t style)
{
    y *= 8;
    if (style & ST_HALF)
        y += 4;
    return font == font_plain ? y : y - 1;
}

static void put(uint8_t mode, int x, uint8_t line)
{
    pf_set_mode(mode);
    pf_draw(x, line, text);
}

static void draw(uint8_t style, int x, uint8_t line, unsigned w, uint8_t chip)
{
    static const signed char around[12] = { -1, -1, 1, -1, -1, 1, 1, 1, -2, 0, 2, 0 };
    static uint8_t left, i, h;

    i = font == font_small ? 2 : 0;     /* its empty rows */
    h = (font[0] & 0x7F) - i;
    left = (uint8_t) ((unsigned) x / 7);
    if (chip) {                         /* a white label */
        fill(left, line + i - 1, (uint8_t) ((unsigned) (x + w + 6) / 7) - left, h, WHITE);
        put(PF_ERASE, x, line);
        return;
    }
    switch (style & ST_MASK) {
    case ST_CARD:
        put(PF_ERASE, x, line);
        return;
    case ST_BACK:
    case ST_DIM:
        fill(left, line + i, (uint8_t) ((unsigned) (x + w + 6) / 7) - left, h, BLACK);
        break;
    case ST_PICK:                       /* on a color: with an outline */
    case ST_GOOD:
    case ST_BAD:
        for (i = 0; i < sizeof(around); i += 2)
            put(PF_ERASE, x + around[i], line + around[i + 1]);
    }
    put(PF_OR, x, line);
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    static unsigned w;
    static uint8_t chip;

    if (!*s)
        return;
    w = choose(s, style);
    chip = (style & ST_MASK) >= ST_PICK && !(style & ST_WORDS) &&
           ((style & ST_SMALL) || (style & (ST_TALL | ST_HALF)) == (ST_TALL | ST_HALF));
    draw(style, x * 7 + (chip ? 2 : 0), top(y, style), w, chip);
}

void ui_center(uint8_t y, uint8_t style, const char *s)
{
    static unsigned w;

    if (!*s)
        return;
    w = choose(s, style & ~ST_SMALL);
    draw(style, (280 - w) >> 1, top(y, style), w, (style & ST_MASK) >= ST_PICK && (style & ST_SMALL));
}

void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    static unsigned w;

    w = choose(s, style);
    draw(style, x * 7 - w, top(y, style), w, 0);
}

void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    static uint8_t line;
    static unsigned room, w;

    room = (max + 1) * 7;
    line = y * 8;
    fill(x, line - 3, max + 1, 15, BLACK);
    if (!(style & ST_WORDS))
        fill(x, line + 12, max + 1, 1, WHITE);
    for (; (w = choose(s, style)) > room - 8; ++s)
        ;                               /* the end of it is what counts */
    put(PF_OR, x * 7 + 1, top(y, style));
    text[0] = '_';                      /* the cursor */
    text[1] = 0;
    put(PF_OR, x * 7 + 2 + w, top(y, style));
}

void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    static const char *rest;
    static uint8_t lines, step;
    static unsigned width;

    (void) style;
    width = w * 7;
    h *= 8;
    step = 14;
    pf_set_font(font_large);
    for (;;) {
        lines = 0;
        for (rest = s; (rest = pf_wrap(text, sizeof(text), rest, width)) != 0; ++lines)
            ;
        if (lines * step <= h || step == 11)
            break;
        step = 11;
        pf_set_font(font_plain);
    }
    h = y * 8 + (uint8_t) (h - lines * step) / 2 + 1;
    for (rest = s; (rest = pf_wrap(text, sizeof(text), rest, width)) != 0; h += step)
        put(PF_ERASE, x * 7, h);
}

/* Letters at twice their size on a band of color; they are first drawn
 * below it, where nothing is yet. */
void ui_big(uint8_t y, uint8_t style, const char *s)
{
    static uint8_t line, below;
    static unsigned w;

    line = y * 8;
    below = line + 22;
    fill(0, line, UI_COLS, 16, style == ST_TITLE ? title_color : papers[style]);
    take(s, 0);
    w = use(font_plain);
    if (w > 136) {
        w = choose(s, ST_TALL);
        draw(ST_PICK, (280 - w) >> 1, line + 2, w, 0);
        return;
    }
    w = (140 - w) >> 1;
    put(PF_OR, w - 1, below);
    put(PF_OR, w + 1, below);
    grab(below);
    stamp_clear(line);
    stamp_clear(line + 2);
    fill(0, below, UI_COLS / 2, 12, BLACK);
    put(PF_OR, w, below);
    grab(below);
    stamp_set(line + 1);
    fill(0, below, UI_COLS / 2, 12, BLACK);
}

/* ---- opening and closing ---- */

const char *ui_open(int argc, char **argv)
{
    (void) argc;
    (void) argv;
    if (get_ostype() >= APPLE_IIGS)
        sys_speed = 3;
    pf_init(SCREEN);
    memset(SCREEN, 0, 0x2000);
    POKE(0xC000);               /* IIe: no 80 columns, */
    POKE(0xC00C);               /* nor their memory */
    TOUCH(0xC054);              /* page 1 */
    TOUCH(0xC057);              /* hi-res */
    TOUCH(0xC052);              /* without text below */
    TOUCH(0xC050);              /* graphics */
    return 0;
}

void ui_close(void)
{
    TOUCH(0xC051);
    TOUCH(0xC056);
}

#pragma bss-name(push, "HIBSS")
static char replies[2 * REPLY_SIZE];
#pragma bss-name(pop)

char *ui_memory(void)
{
    return replies;
}

/* ---- keys, time, sound ---- */

uint8_t ui_key(void)
{
    static uint8_t c;

    c = KEYBOARD;
    if (!(c & 0x80))
        return 0;
    TOUCH(0xC010);              /* taken */
    c &= 0x7F;
    switch (c) {
    case 0x0B: return K_UP;
    case 0x0A:
    case 0x15: return K_DOWN;   /* the right arrow: a II+ has only that and the left */
    case 0x7F: return K_BACK;
    }
    return c;                   /* Tab, Return, Esc and the left arrow are right as they are */
}

/* There is no clock. This one stops for the network and for drawing; the
 * server's time puts it right every few seconds. */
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
        sys_beep(*t, 9000 / *t);
}
