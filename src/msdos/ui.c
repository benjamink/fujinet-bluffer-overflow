/*
 * The PC's screens, from an 8088 with DOS 3.3 up.
 *
 *   VGA:            320x200 in 16 colors of our own (BIOS mode 0Dh)
 *   EGA:            the same mode with the nearest fixed colors
 *   CGA, MCGA:      the logo in 320x200x4, the game in 40-column text
 *   MDA, Hercules:  80-column text, the game's 40 columns in the middle
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include "bluffer.h"
#include "art.h"
#include "type.h"

enum { AUTO, MONO, CGA, EGA, VGA };

uint8_t ui_hz = 18;

static uint8_t adapter;
static uint8_t old_mode;
static uint8_t scene_now;
static unsigned char __far *vram;       /* graphics: A000, text: B800 or B000 */
static unsigned char __far *font;       /* 8x8 characters */

/* ---- BIOS ---- */

static uint16_t video(uint16_t ax, uint16_t bx, uint16_t cx)
{
    union REGS r;

    r.w.ax = ax;
    r.w.bx = bx;
    r.w.cx = cx;
    int86(0x10, &r, &r);
    return ax >> 8 == 0x12 ? r.w.bx : r.w.ax;
}

static uint8_t detect(void)
{
    union REGS r;

    r.w.ax = 0x1A00;
    int86(0x10, &r, &r);
    if (r.h.al == 0x1A && (r.h.bl == 7 || r.h.bl == 8))
        return VGA;
    /* BH = 1 is an EGA on a monochrome monitor, BL = 0 one with only 64K */
    r.w.ax = 0x1200;
    r.w.bx = 0xFF10;
    int86(0x10, &r, &r);
    if (r.h.bl != 0x10)
        return r.h.bh ? MONO : EGA;
    int86(0x11, &r, &r);
    return (r.w.ax & 0x30) == 0x30 ? MONO : CGA;
}

static void set_mode(uint8_t mode)
{
    video(mode, 0, 0);
}

/* Bright papers instead of blinking ink */
static void no_blink(void)
{
    video(0x1003, 0, 0);        /* EGA and VGA; nothing on a CGA */
    if (adapter == CGA)
        outp(0x3D8, 0x08);      /* 40 columns, color, on, no blink */
    else
        outp(0x3B8, 0x09);
}

/* ---- four planes (EGA and VGA) ---- */

#define GC(reg, val) outpw(0x3CE, (unsigned) ((val) << 8 | (reg)))
#define SEQ_PLANES(m) outpw(0x3C4, (unsigned) ((m) << 8 | 2))

/* EGA colors for pen 1, by scene: blue, magenta, blue, red, magenta, green */
static const uint8_t ega_scene[SC_COUNT] = { 1, 5, 1, 4, 5, 2 };

static void dac(uint8_t index, const unsigned char *rgb)
{
    outp(0x3C8, index);
    outp(0x3C9, rgb[0] * 17 >> 2);
    outp(0x3C9, rgb[1] * 17 >> 2);
    outp(0x3C9, rgb[2] * 17 >> 2);
}

static void planar_scene(uint8_t scene)
{
    if (adapter == VGA)
        dac(1, art_scenes[scene]);
    else
        video(0x1000, (uint16_t) (ega_scene[scene] << 8 | 1), 0);
}

static void planar_start(void)
{
    uint8_t i;

    set_mode(0x0D);
    if (adapter == VGA)         /* this mode's pens 8 to 15 are DAC 10h to 17h */
        for (i = 0; i < 16; ++i)
            dac((uint8_t) (i < 8 ? i : i + 8), art_palette + i * 3);
    vram = (unsigned char __far *) MK_FP(0xA000, 0);
    font = *(unsigned char __far * __far *) MK_FP(0, 0x43 * 4);
}

/* A box in pixel rows and byte columns, in one pen */
void planar_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pen)
{
    unsigned char __far *p = vram + y * 40 + x;

    GC(0, pen);                 /* set/reset ... */
    GC(1, 0x0F);                /* ... in every plane */
    while (h--) {
        _fmemset(p, 0xFF, w);
        p += 40;
    }
    GC(1, 0);
}

void planar_bits(uint8_t x, uint16_t y, uint8_t w, uint8_t h, uint8_t pen, const unsigned char *bits)
{
    unsigned char __far *p = vram + y * 40 + x;
    uint8_t k;

    GC(0, pen);
    GC(1, 0x0F);
    outp(0x3CE, 8);             /* bit mask */
    for (; h; --h) {
        for (k = 0; k < w; ++k)
            if (bits[k]) {
                outp(0x3CF, bits[k]);
                p[k] |= 0xFF;   /* the read fills the latches */
            }
        p += 40;
        bits += TYPE_BYTES;
    }
    outp(0x3CF, 0xFF);
    GC(1, 0);
}

static void planar_big_ink(uint16_t x, uint16_t y, uint8_t pen, unsigned char c)
{
    static const uint8_t twice[16] = {
        0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F, 0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF
    };
    unsigned char __far *p = vram + y * 40 + x;
    const unsigned char __far *g = font + c * 8;
    uint8_t i;

    GC(0, pen);
    GC(1, 0x0F);
    outp(0x3CE, 8);
    for (i = 0; i < 16; ++i) {
        outp(0x3CF, twice[*g >> 4]);
        p[0] |= 0xFF;
        outp(0x3CF, twice[*g & 15]);
        p[1] |= 0xFF;
        if (i & 1)
            ++g;
        p += 40;
    }
    outp(0x3CF, 0xFF);
    GC(1, 0);
}

static void planar_logo(void)
{
    static unsigned char row[ART_ROW_BYTES];
    unsigned char __far *p = vram;
    uint8_t y, plane;

    art_start();
    for (y = 0; y < ART_LOGO_LINES; ++y) {
        art_row(row);
        for (plane = 0; plane < 4; ++plane) {
            SEQ_PLANES(1 << plane);
            _fmemcpy(p, row + plane * 40, 40);
        }
        p += 40;
    }
    SEQ_PLANES(15);
}

/* Around the head the art has pen 1, the scene's own color */
static void planar_face(uint8_t x, uint8_t y, uint8_t slot)
{
    const unsigned char *art = art_faces + slot * 128;
    unsigned char __far *p = vram + y * 320 + x;
    uint8_t i, b, plane;

    for (i = 0; i < 16; ++i) {
        for (plane = 0; plane < 4; ++plane) {
            SEQ_PLANES(1 << plane);
            for (b = 0; b < 2; ++b)
                p[b] = *art++;
        }
        p += 40;
    }
    SEQ_PLANES(15);
}

/* ---- text (CGA, MDA) ---- */

static const uint8_t cga_attr[ST_COUNT] = { 0x1F, 0x1B, 0x0E, 0xF0, 0xE0, 0x0F, 0xA0, 0x4F };
static const uint8_t mono_attr[ST_COUNT] = { 0x07, 0x07, 0x0F, 0x07, 0x70, 0x0F, 0x0F, 0x70 };
static const uint8_t cga_scene[SC_COUNT] = { 1, 5, 1, 4, 5, 2 };
static const uint8_t face_attr[MAX_PLAYERS] = { 0xC0, 0xB0, 0xE0, 0xA0, 0xD0, 0x60, 0x90, 0x70 };
static const char face_eyes[] = "^^[]\"\"@@**-o==oo";
static const char face_mouth[] = "\\/##><()\\_~~_/\xDB\xDB";

static uint8_t attr_of(uint8_t style)
{
    if (adapter == MONO)
        return mono_attr[style];
    if (style <= ST_DIM)
        return (uint8_t) ((cga_attr[style] & 15) | cga_scene[scene_now] << 4);
    return cga_attr[style];
}

static void text_put(uint8_t x, uint8_t y, unsigned char c, uint8_t attr)
{
    unsigned char __far *p;

    p = adapter == MONO ? vram + (y * 80 + x + 20) * 2 : vram + (y * 40 + x) * 2;
    p[0] = c;
    p[1] = attr;
}

static void text_start(void)
{
    if (adapter == MONO) {
        set_mode(7);
        vram = (unsigned char __far *) MK_FP(0xB000, 0);
    } else {
        set_mode(1);
        vram = (unsigned char __far *) MK_FP(0xB800, 0);
    }
    no_blink();
    video(0x0100, 0, 0x2000);   /* no cursor */
}

static uint8_t pen_at(const unsigned char *row, uint16_t x)
{
    uint8_t shift = (uint8_t) (7 - (x & 7)), b = (uint8_t) (x >> 3), pen = 0, plane;

    for (plane = 0; plane < 4; ++plane)
        pen |= (uint8_t) ((row[plane * 40 + b] >> shift & 1) << plane);
    return pen;
}

/* The logo in half blocks: a pixel of every four, across 80 columns */
static void mono_logo(void)
{
    static unsigned char row[ART_ROW_BYTES];
    static uint8_t upper[80];
    unsigned char __far *p = vram;
    uint8_t y, x, pen, lit;

    art_start();
    for (y = 0; y < ART_LOGO_LINES; ++y) {
        art_row(row);
        if ((y & 3) != 2)
            continue;
        for (x = 0; x < 80; ++x) {
            pen = pen_at(row, x * 4 + 2);
            lit = pen >= 10 || pen == 6;
            if (!(y & 4)) {
                upper[x] = lit;
                continue;
            }
            *p++ = (unsigned char) (upper[x] ? (lit ? 0xDB : 0xDF) : (lit ? 0xDC : ' '));
            *p++ = 0x0F;
        }
    }
}

/* Mode 4 on black with bright green, red and yellow. Each pen becomes a pair
 * of colors, set like a checkerboard. */
static void cga_logo(void)
{
    static const uint8_t mix[16] = {
        0x00, 0x00, 0x05, 0x01, 0x0A, 0x02, 0x0B, 0x0F, 0x00, 0x01, 0x05, 0x05, 0x0A, 0x0B, 0x0F, 0x0F
    };
    static unsigned char row[ART_ROW_BYTES];
    unsigned char __far *p;
    uint8_t y, x, i, m, pen, p0, p1, p2, p3;
    uint16_t two;

    set_mode(4);
    outp(0x3D9, 0x10);          /* palette 0, bright, on black */
    vram = (unsigned char __far *) MK_FP(0xB800, 0);
    art_start();
    for (y = 0; y < ART_LOGO_LINES; ++y) {
        art_row(row);
        p = vram + (y >> 1) * 80 + (y & 1 ? 0x2000 : 0);
        for (x = 0; x < 40; ++x) {
            p0 = row[x];
            p1 = row[x + 40];
            p2 = row[x + 80];
            p3 = row[x + 120];
            two = 0;            /* by hand: a loop over planes takes an 8088 seconds */
            for (i = 0; i < 8; ++i) {
                pen = 0;
                if (p0 & 0x80) pen = 1;
                if (p1 & 0x80) pen |= 2;
                if (p2 & 0x80) pen |= 4;
                if (p3 & 0x80) pen |= 8;
                p0 <<= 1;
                p1 <<= 1;
                p2 <<= 1;
                p3 <<= 1;
                m = mix[pen];
                two = two << 2 | ((i ^ y) & 1 ? m & 3 : m >> 2);
            }
            *p++ = (unsigned char) (two >> 8);
            *p++ = (unsigned char) two;
        }
    }
    font = (unsigned char __far *) MK_FP(0xF000, 0xFA6E);
}

/* Text on the CGA's logo screen: 2 bits a pixel */
static void cga_put(uint8_t x, uint8_t y, unsigned char c, uint8_t ink, uint8_t paper)
{
    static const uint8_t twice[16] = {
        0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F, 0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF
    };
    const unsigned char __far *g = font + c * 8;
    unsigned char __far *p = vram + y * 320 + x * 2;
    uint8_t i, m, k;

    ink *= 0x55;
    paper *= 0x55;
    for (i = 0; i < 8; ++i) {
        for (k = 0; k < 2; ++k) {
            m = twice[k ? *g & 15 : *g >> 4];
            p[(i & 1 ? 0x2000 : 0) + k] = (uint8_t) ((m & ink) | (~m & paper));
        }
        ++g;
        if (i & 1)
            p += 80;
    }
}

static uint8_t in_logo;         /* the CGA is in its graphics mode */

static void put(uint8_t x, uint8_t y, unsigned char c, uint8_t style)
{
    if (in_logo)
        cga_put(x, y, c, style == ST_PICK ? 0 : style <= ST_DIM ? 3 : style == ST_INPUT ? 1 : 3,
                style == ST_PICK ? 3 : style == ST_BAD ? 2 : 0);
    else
        text_put(x, y, c, attr_of(style));
}

/* ---- what the game calls ---- */

const char *ui_open(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; ++i) {
        if (argv[i][0] != '/' && argv[i][0] != '-')
            continue;
        if (!stricmp(argv[i] + 1, "MONO"))
            adapter = MONO;
        else if (!stricmp(argv[i] + 1, "CGA"))
            adapter = CGA;
        else if (!stricmp(argv[i] + 1, "EGA"))
            adapter = EGA;
        else
            return "usage: BLUFFER [server] [/EGA | /CGA | /MONO]";
    }
    if (!adapter)
        adapter = detect();
    old_mode = (uint8_t) video(0x0F00, 0, 0);
    if (adapter >= EGA)
        planar_start();
    else
        text_start();
    return 0;
}

void ui_close(void)
{
    set_mode(old_mode);
}

void ui_clear(uint8_t scene)
{
    uint16_t i;

    scene_now = scene;
    if (adapter >= EGA) {
        planar_box(0, 0, 40, 200, 1);
        planar_scene(scene);
        return;
    }
    if (in_logo) {
        in_logo = 0;
        text_start();
    }
    if (adapter == MONO)
        for (i = 0; i < 2000; ++i)
            ((uint16_t __far *) vram)[i] = 0x0720;
    else
        ui_fill(0, 0, UI_COLS, 25, ST_BACK);
}

void ui_logo(void)
{
    if (adapter == CGA) {
        in_logo = 1;
        cga_logo();
        return;
    }
    ui_clear(SC_MENU);
    if (adapter == MONO)
        mono_logo();
    else
        planar_logo();
}

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t i;

    if (adapter >= EGA) {
        i = !(style & ST_TALL) ? 0 : style & ST_SMALL ? 1 : 3;
        planar_box(x, (uint16_t) (y * 8 + (style & ST_HALF ? 4 : 0) - i), w, (uint16_t) (h * 8 + i + i), art_styles[style & ST_MASK] & 15);
        return;
    }
    style &= ST_MASK;
    for (; h--; ++y)
        for (i = 0; i < w; ++i)
            /* the clock's bar has to show on a monochrome screen, too */
            put((uint8_t) (x + i), y,
                (unsigned char) (adapter == MONO && style == ST_INPUT ? 0xB0 : ' '), style);
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t i;

    if (adapter >= EGA) {
        /* the shadow is half a character wide */
        planar_box(x + 1, (uint16_t) (y * 8 + 4), w, (uint16_t) (h * 8), 0);
        planar_box(x, (uint16_t) (y * 8), w, (uint16_t) (h * 8), art_styles[style] & 15);
        return;
    }
    if (adapter == MONO) {      /* a frame instead of paper */
        uint8_t r = (uint8_t) (x + w - 1), b = (uint8_t) (y + h - 1);

        for (i = y; i <= b; ++i) {
            uint8_t j;

            for (j = x; j <= r; ++j)
                text_put(j, i, (unsigned char)
                         (i == y ? (j == x ? 0xC9 : j == r ? 0xBB : 0xCD) :
                          i == b ? (j == x ? 0xC8 : j == r ? 0xBC : 0xCD) :
                          j == x || j == r ? 0xBA : ' '), attr_of(style));
        }
        return;
    }
    ui_fill(x, y, w, h, style);
    if (in_logo)
        return;
    for (i = 0; i < h; ++i)
        if (x + w < UI_COLS)
            text_put((uint8_t) (x + w), (uint8_t) (y + i), i ? 0xDB : 0xDC,
                     (uint8_t) (cga_scene[scene_now] << 4));
    for (i = 1; i <= w; ++i)
        if (x + i < UI_COLS)
            text_put((uint8_t) (x + i), (uint8_t) (y + h), 0xDF, (uint8_t) (cga_scene[scene_now] << 4));
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    if (adapter >= EGA) {
        type_text(x, y, style, s);
        return;
    }
    style &= ST_MASK;
    while (*s)
        put(x++, y, *s++, style);
}

void ui_center(uint8_t y, uint8_t style, const char *s)
{
    if (adapter >= EGA)
        type_center(y, style, s);
    else
        cell_center(y, style, s);
}

void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s)
{
    if (adapter >= EGA)
        type_right(x, y, style, s);
    else
        cell_right(x, y, style, s);
}

void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    if (adapter >= EGA)
        type_edit(x, y, max, style, s);
    else
        cell_edit(x, y, max, style, s);
}

void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    if (adapter >= EGA)
        type_paragraph(x, y, w, h, style, s);
    else
        cell_paragraph(x, y, w, h, style, s);
}

void ui_big(uint8_t y, uint8_t style, const char *s)
{
    uint8_t len = (uint8_t) strlen(s), x;

    ui_fill(0, y, UI_COLS, 2, style);
    if (len > UI_COLS / 2)
        len = UI_COLS / 2;
    x = (uint8_t) (UI_COLS / 2 - len);
    if (adapter >= EGA) {
        for (; len--; x += 2)
            planar_big_ink(x, (uint16_t) (y * 8), art_styles[style] >> 4, *s++);
        return;
    }
    for (; len--; x += 2)
        put(x, y, *s++, style);
    for (x = 0; x < UI_COLS; ++x)
        put(x, (uint8_t) (y + 1), 0xC4, style);
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    uint8_t i, attr;

    if (adapter >= EGA) {
        planar_face(x, y, slot);
        return;
    }
    attr = adapter == MONO ? 0x70 : face_attr[slot];
    for (i = 0; i < 2; ++i) {
        text_put((uint8_t) (x + i), y, face_eyes[slot * 2 + i], attr);
        text_put((uint8_t) (x + i), (uint8_t) (y + 1), face_mouth[slot * 2 + i], attr);
    }
}

/* ---- sound, keys, time ---- */

uint16_t ui_ticks(void)
{
    return *(volatile uint16_t __far *) MK_FP(0x40, 0x6C);
}

void ui_idle(void)
{
    union REGS r;

    int86(0x28, &r, &r);
}

void ui_sound(uint8_t snd)
{
    /* PIT divisors, a tick (55 ms) each */
    static const uint16_t tunes[SND_COUNT][5] = {
        { 2280, 1810, 0 },              /* phase: C, E */
        { 1521, 1140, 0 },              /* ok: G, C */
        { 9121, 9121, 12000, 0 },       /* error */
        { 3043, 3225, 3416, 3834, 0 },  /* lie: sliding down */
        { 2280, 1810, 1521, 1140, 0 }   /* truth: a fanfare */
    };
    const uint16_t *t = tunes[snd];
    uint16_t start;

    outp(0x61, inp(0x61) | 3);
    for (; t < tunes[snd] + 5 && *t; ++t) {
        outp(0x43, 0xB6);
        outp(0x42, *t & 255);
        outp(0x42, *t >> 8);
        start = ui_ticks();
        while ((uint16_t) (ui_ticks() - start) < 2)
            ;
    }
    outp(0x61, inp(0x61) & ~3);
}

uint8_t ui_key(void)
{
    uint8_t c;

    if (!kbhit())
        return 0;
    c = (uint8_t) getch();
    if (c)
        return c;
    switch (getch()) {
    case 0x48: return K_UP;
    case 0x50: return K_DOWN;
    case 0x4B: return K_BACK;
    }
    return 0;
}
