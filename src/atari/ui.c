/*
 * The Atari's screen, on any 48K machine: 40 columns of text whose colors
 * change on every row, titles in the large character mode, faces in the
 * character set, and the logo in 160 x 112 pixels of four colors.
 *
 * A row has one ink and one paper, so a style given to most of a row colors
 * all of it; in a few cells it shows as inverse video.
 */
#include <atari.h>
#include <conio.h>
#include <string.h>
#include "bluffer.h"
#include "screen.h"

#define MEMTOP   (*(unsigned *) 0x2E5)
#define SDLST    (*(unsigned *) 0x230)
#define SDMCTL   (*(unsigned char *) 0x22F)
#define CHBAS    (*(unsigned char *) 0x2F4)
#define STICK    (*(unsigned char *) 0x278)
#define TRIGGER  (*(unsigned char *) 0x284)
#define CLOCK_LO (*(volatile unsigned char *) 0x14)
#define CLOCK_HI (*(volatile unsigned char *) 0x13)

#define RESERVED   0x1C20       /* __RESERVED_MEMORY__ in the Makefile: from a 1K boundary to the OS's screen */
#define LOGO_BYTES 4480
#define WIDE       28           /* cells that make a style the row's */
#define FACES      64           /* the first character of the faces */
#define BIG        0x80         /* with a row's style: large characters */

uint8_t ui_hz = 60;

static uint8_t *charset, *cells, *logo;
static uint8_t *dlist;                  /* the one shown */
static unsigned old_list;
static uint8_t old_charset;

static uint8_t row_style[UI_ROWS];
static uint8_t row_line[UI_ROWS];       /* the row's display list line */
static uint8_t scene_now, logo_on;

/* scene backgrounds: blue, purple, steel, red, violet, green */
static const uint8_t scenes[SC_COUNT] = { 0x82, 0x54, 0x92, 0x34, 0x62, 0xB2 };

static const uint8_t papers[ST_COUNT] = { 0, 0, 0x00, 0x0C, 0x1A, 0x00, 0xCA, 0x34 };
static const uint8_t inks[ST_COUNT] = { 0x0E, 0x0A, 0x1C, 0x00, 0x00, 0x0C, 0x00, 0x0E };

static void color_row(uint8_t y)
{
    static uint8_t style, line, paper;

    line = row_line[y];
    style = row_style[y] & ~BIG;
    paper = style <= ST_DIM ? scenes[scene_now] : papers[style];
    if (y == UI_ROWS - 1 && style == ST_INPUT)
        paper = 0x10;                   /* the clock's bar takes its hue */
    line_pf0[line] = 0;
    line_pf1[line] = inks[style];
    line_pf2[line] = paper;
    line_bak[line] = row_style[y] & BIG ? paper : scenes[scene_now];
}

/* The display list for the logo or the title, and the rows as they are now.
 * It is made beside the one in use, and shown before anything talks to the
 * FujiNet: during SIO the OS leaves ANTIC's pointer alone. */
static void build(void)
{
    static uint8_t *d;
    static uint8_t y, line;
    static unsigned at;

    dlist = charset + (dlist == charset + 0x800 ? 0x900 : 0x800);
    d = dlist;
    line = 0;
    y = 0;
    *d++ = 0x70;
    *d++ = 0x70;
    *d++ = 0x70;
    if (logo_on) {
        at = (unsigned) logo;
        for (y = 0; y < 112; ++y) {
            *d = 0x0E;
            if (y == 0 || (at & 0xFFF) == 0) {
                *d++ = 0x4E;
                *d++ = (uint8_t) at;
                *d = at >> 8;
            } else if (y == 58 || y == 111) {
                *d = 0x8E;              /* new colors after this one */
            }
            ++d;
            at += 40;
        }
        line_pf0[0] = line_pf0[1] = 0x84;
        line_pf1[0] = 0x1C;             /* yellow, then green */
        line_pf1[1] = 0xCA;
        line_pf2[0] = line_pf2[1] = 0x0E;
        line_bak[0] = line_bak[1] = 0x00;
        line = 2;
        y = LOGO_ROWS;
    }
    for (; y < UI_ROWS; ++y) {
        at = (unsigned) cells + y * 40;
        row_line[y] = line;
        if (row_style[y] & BIG) {
            *d++ = 0xC7;
            row_line[y + 1] = line;
        } else {
            *d++ = 0xC2;
        }
        *d++ = (uint8_t) at;
        *d++ = at >> 8;
        color_row(y);
        if (row_style[y] & BIG)
            ++y;
        ++line;
    }
    /* the interrupts read two more */
    for (y = 0; y < 2; ++y, ++line) {
        line_pf0[line] = line_pf1[line] = 0;
        line_pf2[line] = line_bak[line] = scenes[scene_now];
    }
    *d++ = 0x41;
    *d++ = (uint8_t) (unsigned) dlist;
    *d = (unsigned) dlist >> 8;
    SDLST = (unsigned) dlist;
    SDMCTL = 0x22;
    ui_idle();
}

char *ui_memory(void)
{
    return (char *) logo;
}

static uint8_t code(uint8_t c)
{
    return c < 32 ? c + 64 : c < 96 ? c - 32 : c;
}

static uint8_t stands_out(uint8_t style)
{
    return style == ST_PICK || style >= ST_GOOD;
}

const char *ui_open(int argc, char **argv)
{
    unsigned base;

    (void) argc;
    (void) argv;
    ui_hz = get_tv() == AT_PAL ? 50 : 60;
    base = MEMTOP + 1 - RESERVED;
    charset = (uint8_t *) base;
    cells = charset + 0x400;            /* within 1K, so no row crosses 4K */
    logo = charset + 0xA00;             /* after two display lists; 4K may end only between its lines */
    logo += (0x1000 - ((unsigned) logo & 0xFFF)) % 40;

    memcpy(charset, (void *) 0xE000, 1024);
    memcpy(charset + FACES * 8, art_faces, 256);
    old_list = SDLST;
    old_charset = CHBAS;
    memset(cells, 0, UI_ROWS * 40);
    build();
    CHBAS = (unsigned) charset >> 8;
    video_on();
    return 0;
}

void ui_close(void)
{
    video_off();
    CHBAS = old_charset;
    SDLST = old_list;
    clrscr();
}

void ui_clear(uint8_t scene)
{
    scene_now = scene;
    logo_on = 0;
    memset(cells, 0, UI_ROWS * 40);
    memset(row_style, ST_BACK, UI_ROWS);
    build();
}

static void unpack_logo(void)
{
    static const uint8_t *s;
    static uint8_t *d, *end;
    static uint8_t n;

    s = art_logo;
    d = logo;
    end = logo + LOGO_BYTES;
    while (d < end) {
        n = *s++;
        if (n > 127) {
            n = 1 - n;                  /* 257 - n */
            memset(d, *s++, n);
        } else {
            ++n;
            memcpy(d, s, n);
            s += n;
        }
        d += n;
    }
}

void ui_logo(void)
{
    ui_clear(SC_MENU);
    unpack_logo();
    logo_on = 1;
    build();
}

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t blank;

    style &= ST_MASK;
    for (; h; --h, ++y) {
        blank = 0;
        if (y == UI_ROWS - 1 && stands_out(style)) {
            blank = 0x80;               /* the clock's bar */
        } else if (w >= WIDE) {
            row_style[y] = style;
            color_row(y);
        } else if (stands_out(style)) {
            blank = 0x80;
        }
        memset(cells + y * 40 + x, blank, w);
    }
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    ui_fill(x, y, w, h, style);
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    static uint8_t *p;
    static uint8_t flip, c;

    style &= ST_MASK;
    p = cells + y * 40 + x;
    flip = stands_out(style) && row_style[y] != style ? 0x80 : 0;
    while ((c = *s++) != 0)
        *p++ = code(c) | flip;
}

void ui_big(uint8_t y, uint8_t style, const char *s)
{
    static uint8_t len, c;
    static uint8_t *p;

    len = (uint8_t) strlen(s);
    if (len > 20)
        len = 20;
    p = cells + y * 40;
    memset(p, 0, 40);
    p += (20 - len) >> 1;
    for (; len; --len) {
        c = *s++;
        if (c >= 'a' && c <= 'z')
            c -= 32;
        *p++ = code(c) | 0x40;          /* color register 1, the ink */
    }
    row_style[y] = style | BIG;
    build();
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    static uint8_t *p;

    p = cells + y * 40 + x;
    slot = FACES + slot * 4;
    p[0] = slot;
    p[1] = slot + 1;
    p[40] = slot + 2;
    p[41] = slot + 3;
}

uint16_t ui_ticks(void)
{
    static uint8_t hi, lo;

    do {
        hi = CLOCK_HI;
        lo = CLOCK_LO;
    } while (hi != CLOCK_HI);
    return (uint16_t) hi << 8 | lo;
}

void ui_idle(void)
{
    static uint8_t t;

    t = CLOCK_LO;
    while (t == CLOCK_LO)
        ;
}

void ui_sound(uint8_t sound)
{
    static const uint8_t tunes[SND_COUNT][5] = {
        { 60, 47, 0 },
        { 40, 30, 0 },
        { 243, 243, 255, 0 },
        { 81, 85, 91, 102, 0 },
        { 60, 47, 40, 30, 0 }
    };
    static const uint8_t *t;
    static uint8_t i;

    for (t = tunes[sound]; *t; ++t) {
        _sound(0, *t, 10, 8);
        for (i = 0; i < 5; ++i)
            ui_idle();
    }
    _sound(0, 0, 0, 0);
}

uint8_t ui_key(void)
{
    static uint8_t held;                /* the joystick, until it is let go */
    static uint8_t c;

    c = !(STICK & 1) ? K_UP : !(STICK & 2) ? K_DOWN : !TRIGGER ? K_ENTER : 0;
    if (c != held) {
        held = c;
        if (c)
            return c;
    }
    if (!kbhit())
        return 0;
    c = cgetc();
    switch (c) {
    case CH_ENTER: return K_ENTER;
    case CH_DEL:   return K_BACK;
    case CH_TAB:   return K_TAB;
    case CH_ESC:   return K_ESC;
    case CH_CURS_UP:    return K_UP;
    case CH_CURS_DOWN:  return K_DOWN;
    case CH_CURS_LEFT:  return K_BACK;
    }
    return c & 0x7F;                    /* the inverse key changes nothing */
}
