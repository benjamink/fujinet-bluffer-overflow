/*
 * The C64's screen: the 320 x 200 bitmap, with an ink and a paper of its own
 * for every cell of 8 x 8 pixels. Text is drawn by propfont, at any pixel; the
 * layout keeps different colors in different cells. The logo is in multicolor.
 */
#include <c64.h>
#include <cbm.h>
#include <string.h>
#include "bluffer.h"
#include "fonts.h"
#include "propfont.h"
#include "pf_wrap.h"
#include "screen.h"

#define COLOR_MEM  ((uint8_t *) 0xD800)
#define CTRL1      (*(uint8_t *) 0xD011)
#define VMEM       (*(uint8_t *) 0xD018)
#define CIA2_A     (*(uint8_t *) 0xDD00)
#define JOYSTICK   (*(volatile uint8_t *) 0xDC00)
#define TOD_10     (*(volatile uint8_t *) 0xDC08)
#define TOD_SEC    (*(volatile uint8_t *) 0xDC09)
#define TOD_MIN    (*(volatile uint8_t *) 0xDC0A)
#define TOD_HR     (*(volatile uint8_t *) 0xDC0B)
#define CIA1_CRA   (*(volatile uint8_t *) 0xDC0E)
#define PAL_FLAG   (*(uint8_t *) 0x02A6)
#define KEYS_HELD  (*(volatile uint8_t *) 0xC6)

#define LOGO_CELLS (LOGO_ROWS * 40)

uint8_t ui_hz = 10;             /* the CIA's clock: the bus stops the KERNAL's */

static uint8_t capitals[512];   /* the ROM's characters, for ui_big() */
static uint8_t bar[UI_ROWS];    /* 1 where a line of choices, two rows high, begins */
static uint8_t scene_paper;
static char text[UI_COLS + 1];

static const uint8_t scenes[SC_COUNT] = {
    COLOR_BLUE, COLOR_PURPLE, COLOR_GRAY1, COLOR_BROWN, COLOR_BLUE, COLOR_GRAY1
};
static const uint8_t inks[ST_COUNT] = {
    COLOR_WHITE, COLOR_CYAN, COLOR_YELLOW, COLOR_BLACK, COLOR_BLACK, COLOR_WHITE, COLOR_BLACK, COLOR_WHITE
};
static const uint8_t papers[ST_COUNT] = {       /* the first two have the scene's */
    0, 0, COLOR_BLACK, COLOR_WHITE, COLOR_YELLOW, COLOR_BLACK, COLOR_LIGHTGREEN, COLOR_RED
};
static const uint8_t face_inks[MAX_PLAYERS] = {
    COLOR_LIGHTRED, COLOR_CYAN, COLOR_YELLOW, COLOR_LIGHTGREEN,
    COLOR_GRAY3, COLOR_ORANGE, COLOR_LIGHTBLUE, COLOR_WHITE
};

/* ---- cells ---- */

static uint8_t *cell(uint8_t x, uint8_t y)
{
    return BITMAP + y * 320 + x * 8;
}

static uint8_t pens(uint8_t style)
{
    return inks[style] << 4 | (style <= ST_DIM ? scene_paper : papers[style]);
}

static void color(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t pair)
{
    static uint8_t *p;

    for (p = COLORS + y * 40 + x; h; --h, p += 40)
        memset(p, pair, w);
}

static void wipe(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
    static uint8_t *p;

    for (p = cell(x, y); h; --h, p += 320)
        memset(p, 0, w * 8);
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

/* Chooses a font for text; returns the row of pixels it starts on. */
static uint8_t place(uint8_t y, uint8_t style)
{
    static uint8_t line;

    line = y * 8;
    if (style & ST_HALF)
        line += 4;
    if (style & ST_TALL) {
        pf_set_font(font_large);
        if (pf_text_width(text) < 256)
            return bar[y] ? line + 1 : line - 2;
        if (bar[y])
            line += 3;
    }
    if (!(style & ST_SMALL) && (style & (ST_TALL | ST_WORDS)) != ST_WORDS) {
        pf_set_font(font_plain);
        if (pf_text_width(text) < 256)
            return line;
    }
    pf_set_font(font_small);    /* the only one with room for a g in one row */
    return line - 1;
}

static void put(unsigned x, uint8_t line)
{
    rom_out();
    pf_draw(x, line, text);
    rom_in();
}

/* The cells under a line of text: cleared and in its colors */
static void prepare(unsigned x, unsigned w, uint8_t y, uint8_t style, uint8_t pair)
{
    static uint8_t left, cells, h;

    left = x >> 3;
    cells = (uint8_t) ((x + w + 7) >> 3) - left;
    h = 1;
    if (style & ST_HALF)
        h = 2;
    else if (bar[y])
        return;                 /* ui_fill() has done it */
    wipe(left, y, cells, h);
    color(left, y, cells, h, pair);
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    static uint8_t line, pair;
    static unsigned at;

    if (!*s)
        return;
    take(s, style);
    line = place(y, style);
    at = x * 8;
    if (style & ST_SMALL)
        ++at;
    pair = pens(style & ST_MASK);
    if ((style & ST_HALF) && (style & ST_MASK) >= ST_PICK) /* no room for a box: bright ink */
        pair = papers[style & ST_MASK] << 4 | scene_paper;
    prepare(at, pf_text_width(text), y, style, pair);
    put(at, line);
}

void ui_center(uint8_t y, uint8_t style, const char *s)
{
    static uint8_t line;
    static unsigned at, w;

    if (!*s)
        return;
    take(s, style);
    line = place(y, style);
    w = pf_text_width(text);
    at = (320 - w) / 2;
    prepare(at - 3, w + 6, y, style, pens(style & ST_MASK));
    put(at, line);
}

void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    static uint8_t line;
    static unsigned w;

    take(s, style);
    line = place(y, style);
    w = pf_text_width(text);
    prepare(x * 8 - w, w, y, style, pens(style & ST_MASK));
    put(x * 8 - w, line);
}

void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    static uint8_t len;

    wipe(x, y, max + 1, 2);
    color(x, y, max + 1, 2, pens(style & ST_MASK));
    take(s, style);
    len = (uint8_t) strlen(text);
    text[len] = '_';            /* the cursor */
    text[len + 1] = 0;
    pf_set_font(font_large);
    if (pf_text_width(text) > (max + 1) * 8)
        pf_set_font(font_small);
    put(x * 8 + 2, y * 8 + 1);
}

void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    static const char *rest;
    static uint8_t lines, step;
    static unsigned width;

    (void) style;
    width = w * 8;
    step = 14;
    pf_set_font(font_large);
    for (;;) {
        lines = 0;
        for (rest = s; (rest = pf_wrap(text, sizeof(text), rest, width)) != 0; ++lines)
            ;
        if (lines * step <= h * 8 || step == 11)
            break;
        step = 11;
        pf_set_font(font_plain);
    }
    h = y * 8 + (uint8_t) (h * 8 - lines * step) / 2 + 1;
    for (rest = s; (rest = pf_wrap(text, sizeof(text), rest, width)) != 0; h += step)
        put(x * 8, h);
}

void ui_big(uint8_t y, uint8_t style, const char *s)
{
    static const uint8_t twice[16] = {
        0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F, 0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF
    };
    static uint8_t len, c, i, bits;
    static uint8_t *p, *q, *from;

    wipe(0, y, 40, 2);
    color(0, y, 40, 2, pens(style));
    len = (uint8_t) strlen(s);
    if (len > 20)
        len = 20;
    p = cell(20 - len, y);
    for (; len; --len, p += 16) {
        c = *s++;
        if (c >= 64)
            c -= 64;            /* the ROM's order */
        from = capitals + (c & 63) * 8;
        for (i = 0; i < 8; ++i) {
            bits = *from++;
            q = p + (i & 3) * 2;
            if (i & 4)
                q += 320;
            q[0] = q[1] = twice[bits >> 4];
            q[8] = q[9] = twice[bits & 15];
        }
    }
}

/* ---- areas ---- */

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t i;
    static uint8_t *p;

    if ((style & (ST_TALL | ST_SMALL)) == ST_TALL) {
        h = 2;                  /* a choice has two rows, */
        bar[y] = 1;
    }
    wipe(x, y, w, h);
    color(x, y, w, h, pens(style & ST_MASK));
    if (h == 2 && bar[y] && (style & ST_MASK) >= ST_CARD) {
        p = cell(x, y + 1) + 6; /* the last two lines of them black, to divide */
        for (i = w; i; --i, p += 8)
            p[0] = p[1] = 0xFF;
    }
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    static uint8_t i;
    static uint8_t *p;

    ui_fill(x, y, w, h, style);
    if (x + w < UI_COLS) {      /* the shadow starts half a row down */
        color(x + w, y, 1, h, scene_paper);
        for (i = y; i < y + h; ++i)
            memset(cell(x + w, i), 0xFF, 8);
        memset(cell(x + w, y), 0, 4);
    }
    i = x + w < UI_COLS ? w : UI_COLS - 1 - x;
    color(x + 1, y + h, i, 1, scene_paper);
    for (p = cell(x + 1, y + h); i; --i, p += 8) {
        memset(p, 0xFF, 4);
        memset(p + 4, 0, 4);
    }
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    static const uint8_t *art;

    art = art_faces + slot * 32;
    color(x, y, 2, 2, face_inks[slot] << 4 | scene_paper);
    memcpy(cell(x, y), art, 16);
    memcpy(cell(x, y + 1), art + 16, 16);
}

void ui_clear(uint8_t scene)
{
    split_off();
    scene_paper = scenes[scene];
    memset(bar, 0, sizeof(bar));
    memset(COLORS, scene_paper << 4 | scene_paper, 1000);
    memset(BITMAP, 0, 8000);
}

/* ---- the logo: PackBits of bitmap, cell colors, and color memory ---- */

static const uint8_t *src;

static void unpack(uint8_t *d, unsigned count)
{
    static uint8_t n;
    static uint8_t *end;

    for (end = d + count; d < end; d += n) {
        n = *src++;
        if (n > 127) {
            n = 1 - n;          /* 257 - n */
            memset(d, *src++, n);
        } else {
            ++n;
            memcpy(d, src, n);
            src += n;
        }
    }
}

void ui_logo(void)
{
    ui_clear(SC_MENU);
    memset(COLORS, 0, LOGO_CELLS);
    memset(COLOR_MEM, 0, LOGO_CELLS);
    split_on();
    src = art_logo;
    unpack(BITMAP, LOGO_CELLS * 8);
    unpack(COLORS, LOGO_CELLS);
    unpack(COLOR_MEM, LOGO_CELLS);
}

/* ---- opening and closing ---- */

const char *ui_open(int argc, char **argv)
{
    (void) argc;
    (void) argv;
    if (PAL_FLAG)
        CIA1_CRA |= 0x80;       /* a clock from 50 Hz */
    else
        CIA1_CRA &= 0x7F;
    TOD_HR = 0;
    TOD_MIN = 0;
    TOD_SEC = 0;
    TOD_10 = 0;                 /* it starts */

    read_charset(capitals);
    sys_start();
    rom_out();
    pf_init(BITMAP);
    pf_set_mode(PF_OR);
    rom_in();
    memset(COLORS, 0, 1000);
    VIC.bordercolor = COLOR_BLACK;
    VIC.bgcolor0 = COLOR_BLACK;
    CIA2_A &= 0xFC;             /* the VIC sees $C000 to $FFFF, */
    VMEM = 0x38;                /* colors at $CC00, bitmap at $E000 */
    CTRL1 = 0x3B;
    SID.amp = 15;
    return 0;
}

/* BASIC's memory in the zero page is gone: start the machine again. */
void ui_close(void)
{
    sys_stop();
    __asm__("jmp $FCE2");
}

char *ui_memory(void)
{
    static char replies[2 * REPLY_SIZE];

    return replies;
}

/* ---- keys, time, sound ---- */

uint8_t ui_key(void)
{
    static uint8_t held;        /* the joystick, until it is let go */
    static uint8_t c;

    c = JOYSTICK;
    c = !(c & 1) ? K_UP : !(c & 2) ? K_DOWN : !(c & 16) ? K_ENTER : 0;
    if (c != held) {
        held = c;
        if (c)
            return c;
    }
    if (!KEYS_HELD)
        return 0;
    c = cbm_k_getin();
    if (c >= 0x41 && c <= 0x5A) /* letters without Shift */
        return c + 32;
    if (c >= 0xC1 && c <= 0xDA)
        return c - 128;
    switch (c) {
    case CH_ENTER:      return K_ENTER;
    case CH_DEL:        return K_BACK;
    case CH_CURS_LEFT:  return K_BACK;
    case CH_CURS_UP:    return K_UP;
    case CH_CURS_DOWN:  return K_DOWN;
    case CH_F1:         return K_TAB;
    case CH_STOP:       return K_ESC;
    }
    return c < 0x60 ? c : 0;
}

/* Tenths of a second, as long as somebody asks once a minute */
uint16_t ui_ticks(void)
{
    static uint16_t ticks, last, now;
    static uint8_t s, t;

    do {
        s = TOD_SEC;
        t = TOD_10;
    } while (s != TOD_SEC);
    now = ((s >> 4) * 10 + (s & 15)) * 10 + (t & 15);
    ticks += now >= last ? now - last : now + 600 - last;
    last = now;
    return ticks;
}

void ui_idle(void)
{
    waitvsync();
}

void ui_sound(uint8_t sound)
{
    static const uint16_t tunes[SND_COUNT][5] = {       /* the SID's frequencies */
        { 8779, 11060, 0 },
        { 13153, 17557, 0 },
        { 2195, 2195, 1643, 0 },
        { 6577, 6207, 5859, 5220, 0 },
        { 8779, 11060, 13153, 17557, 0 }
    };
    static const uint16_t *t;
    static uint8_t i;

    SID.v1.ad = 0x09;
    SID.v1.sr = 0x00;
    SID.v1.pw = 0x0800;
    for (t = tunes[sound]; *t; ++t) {
        SID.v1.freq = *t;
        SID.v1.ctrl = 0x41;     /* a pulse, from the start */
        for (i = 0; i < 5; ++i)
            waitvsync();
        SID.v1.ctrl = 0x40;
    }
}
