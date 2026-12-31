/*
 * The Amiga's screen, from a stock A500 with Kickstart 1.3 up: a low-resolution
 * custom screen in 16 colors, 40K of chip memory at most. Everything is drawn
 * in whole bytes, straight into its bitplanes; Intuition supplies the screen
 * and the keys.
 */
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/audio.h>
#include <devices/inputevent.h>
#include <devices/console.h>
#include <graphics/gfxbase.h>
#include <graphics/text.h>
#include <hardware/dmabits.h>
#include <intuition/intuition.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/console.h>
#include <clib/alib_protos.h>
#include "bluffer.h"
#include "art.h"
#include "type.h"

#define DEPTH 4

/* No bigger stack is asked for: libnix's own way to get one crashes at exit
 * under Kickstart 1.3, and the game stays well inside the Shell's 4096. */

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *ConsoleDevice;

uint8_t ui_hz = TICKS_PER_SECOND;

static struct Screen *screen;
static struct Window *window;
static struct TextFont *font;
static struct IOStdReq console;
static UBYTE *plane[DEPTH];     /* of the 200 lines the game uses */
static UWORD stride;
static UWORD colors[16];
static UWORD *no_pointer;       /* an empty sprite: the mouse has no part in this */

#define POINTER_BYTES 12

static struct TextAttr topaz = { (STRPTR) "topaz.font", 8, FS_NORMAL, FPF_ROMFONT };

/* ---- drawing ---- */

void planar_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pen)
{
    int i, row;

    for (i = 0; i < DEPTH; ++i, pen >>= 1) {
        UBYTE *p = plane[i] + y * stride + x;

        for (row = 0; row < h; ++row, p += stride)
            memset(p, pen & 1 ? 0xFF : 0, w);
    }
}

/* Topaz is 8 pixels wide, so its characters start on byte boundaries. */
static const UBYTE *glyph(unsigned char c)
{
    if (c < font->tf_LoChar || c > font->tf_HiChar)
        c = ' ';
    return (const UBYTE *) font->tf_CharData + (((ULONG *) font->tf_CharLoc)[c - font->tf_LoChar] >> 19);
}

void planar_bits(uint8_t x, uint16_t y, uint8_t w, uint8_t h, uint8_t pen, const unsigned char *bits)
{
    int i, row, k;

    for (i = 0; i < DEPTH; ++i, pen >>= 1) {
        UBYTE *p = plane[i] + y * stride + x;
        const unsigned char *b = bits;

        for (row = h; row; --row, p += stride, b += TYPE_BYTES)
            if (pen & 1)
                for (k = 0; k < w; ++k)
                    p[k] |= b[k];
            else
                for (k = 0; k < w; ++k)
                    p[k] &= (UBYTE) ~b[k];
    }
}

static void put_big(int x, int y, int pens, unsigned char c)
{
    static const UBYTE twice[16] = {
        0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F, 0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF
    };
    const UBYTE *start = glyph(c), *g;
    int i, row, ink = pens >> 4, paper = pens & 15;

    for (i = 0; i < DEPTH; ++i, ink >>= 1, paper >>= 1) {
        UBYTE *p = plane[i] + y * stride + x;
        UBYTE on = ink & 1 ? 0xFF : 0, off = paper & 1 ? 0xFF : 0;

        g = start;
        for (row = 0; row < 16; ++row, p += stride) {
            UBYTE l = twice[*g >> 4], r = twice[*g & 15];

            p[0] = (UBYTE) ((l & on) | (~l & off));
            p[1] = (UBYTE) ((r & on) | (~r & off));
            if (row & 1)
                g += font->tf_Modulo;
        }
    }
}

static UWORD rgb4(const unsigned char *c)
{
    return (UWORD) (c[0] << 8 | c[1] << 4 | c[2]);
}

void ui_clear(uint8_t scene)
{
    planar_box(0, 0, 40, 200, 1);
    colors[1] = rgb4(art_scenes[scene]);
    LoadRGB4(&screen->ViewPort, colors, 16);
}

void ui_logo(void)
{
    static unsigned char row[ART_ROW_BYTES];
    int y, i;

    ui_clear(SC_MENU);
    art_start();
    for (y = 0; y < ART_LOGO_LINES; ++y) {
        art_row(row);
        for (i = 0; i < DEPTH; ++i)
            memcpy(plane[i] + y * stride, row + i * 40, 40);
    }
}

void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    int more = !(style & ST_TALL) ? 0 : style & ST_SMALL ? 1 : 3;

    planar_box(x, y * 8 + (style & ST_HALF ? 4 : 0) - more, w, h * 8 + 2 * more, art_styles[style & ST_MASK] & 15);
}

void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style)
{
    planar_box(x + 1, y * 8 + 4, w, h * 8, 0);
    planar_box(x, y * 8, w, h * 8, art_styles[style] & 15);
}

void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s) { type_text(x, y, style, s); }
void ui_center(uint8_t y, uint8_t style, const char *s) { type_center(y, style, s); }
void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s) { type_right(x, y, style, s); }

void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s)
{
    type_edit(x, y, max, style, s);
}

void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s)
{
    type_paragraph(x, y, w, h, style, s);
}

void ui_big(uint8_t y, uint8_t style, const char *s)
{
    int len = strlen(s), x;

    if (len > UI_COLS / 2)
        len = UI_COLS / 2;
    x = UI_COLS / 2 - len;
    planar_box(0, y * 8, 40, 16, art_styles[style] & 15);
    for (; len--; x += 2)
        put_big(x, y * 8, art_styles[style], *s++);
}

void ui_face(uint8_t x, uint8_t y, uint8_t slot)
{
    const unsigned char *art = art_faces + slot * 128;
    int row, i;

    for (row = 0; row < 16; ++row)
        for (i = 0; i < DEPTH; ++i) {
            UBYTE *p = plane[i] + (y * 8 + row) * stride + x;

            p[0] = *art++;
            p[1] = *art++;
        }
}

/* ---- opening and closing ---- */

void ui_close(void)
{
    if (window) {
        ClearPointer(window);
        CloseWindow(window);
    }
    if (no_pointer)
        FreeMem(no_pointer, POINTER_BYTES);
    no_pointer = 0;
    if (screen)
        CloseScreen(screen);
    if (ConsoleDevice)
        CloseDevice((struct IORequest *) &console);
    if (font)
        CloseFont(font);
    if (GfxBase)
        CloseLibrary((struct Library *) GfxBase);
    if (IntuitionBase)
        CloseLibrary((struct Library *) IntuitionBase);
    window = 0;
    screen = 0;
    ConsoleDevice = 0;
    font = 0;
    GfxBase = 0;
    IntuitionBase = 0;
}

static const char *fail(const char *why)
{
    ui_close();
    return why;
}

const char *ui_open(int argc, char **argv)
{
    static struct NewScreen ns = {
        0, 0, 320, 200, DEPTH, 0, 1, 0, CUSTOMSCREEN | SCREENQUIET, &topaz, 0, 0, 0
    };
    static struct NewWindow nw = {
        0, 0, 320, 200, 0, 1, RAWKEY, BORDERLESS | BACKDROP | ACTIVATE | RMBTRAP | NOCAREREFRESH,
        0, 0, 0, 0, 0, 0, 0, 0, 0, CUSTOMSCREEN
    };
    int i, top;

    (void) argc;
    (void) argv;
    IntuitionBase = (struct IntuitionBase *) OpenLibrary((STRPTR) "intuition.library", 33);
    GfxBase = (struct GfxBase *) OpenLibrary((STRPTR) "graphics.library", 33);
    if (!IntuitionBase || !GfxBase)
        return fail("Kickstart 1.2 or newer is needed");
    font = OpenFont(&topaz);
    if (!font)
        return fail("no topaz font");
    if (OpenDevice((STRPTR) "console.device", -1, (struct IORequest *) &console, 0))
        return fail("no console.device");
    ConsoleDevice = console.io_Device;

    /* All of a PAL display, or Workbench would show under the game */
    if (GfxBase->DisplayFlags & PAL)
        ns.Height = nw.Height = 256;
    screen = OpenScreen(&ns);
    if (!screen)
        return fail("not enough chip memory for the screen");
    nw.Screen = screen;
    window = OpenWindow(&nw);
    if (!window)
        return fail("not enough memory for the window");
    no_pointer = AllocMem(POINTER_BYTES, MEMF_CHIP | MEMF_CLEAR);
    if (no_pointer)
        SetPointer(window, no_pointer, 1, 16, 0, 0);

    top = (ns.Height - 200) / 2;
    stride = screen->BitMap.BytesPerRow;
    for (i = 0; i < DEPTH; ++i)
        plane[i] = (UBYTE *) screen->BitMap.Planes[i] + top * stride;
    for (i = 0; i < 16; ++i)
        colors[i] = rgb4(art_palette + i * 3);
    LoadRGB4(&screen->ViewPort, colors, 16);
    SetRast(&screen->RastPort, 0);
    return 0;
}

/* ---- keys and time ---- */

uint8_t ui_key(void)
{
    struct IntuiMessage *msg;
    struct InputEvent event;
    APTR dead;
    UBYTE c;
    UWORD code;

    while ((msg = (struct IntuiMessage *) GetMsg(window->UserPort)) != 0) {
        code = msg->Code;
        memset(&event, 0, sizeof(event));
        event.ie_Class = IECLASS_RAWKEY;
        event.ie_Code = code;
        event.ie_Qualifier = msg->Qualifier;
        dead = *(APTR *) msg->IAddress;         /* for accents; gone after the reply */
        event.ie_EventAddress = dead;
        ReplyMsg((struct Message *) msg);
        if (code & IECODE_UP_PREFIX)
            continue;
        switch (code) {
        case CURSORUP:   return K_UP;
        case CURSORDOWN: return K_DOWN;
        case CURSORLEFT: return K_BACK;
        }
        if (RawKeyConvert(&event, (STRPTR) &c, 1, 0) != 1)
            continue;
        if (c == 127)                           /* Del */
            c = K_BACK;
        if (c < 127)
            return c;
    }
    return 0;
}

uint16_t ui_ticks(void)
{
    struct DateStamp now;

    DateStamp(&now);
    return (uint16_t) (now.ds_Days * (24UL * 60 * 60 * TICKS_PER_SECOND) +
                       now.ds_Minute * (60UL * TICKS_PER_SECOND) + now.ds_Tick);
}

void ui_idle(void)
{
    Delay(1);
}

/* ---- sound: a square wave on whichever channel is free ---- */

#define NTSC_CLOCK 3579545UL

void ui_sound(uint8_t sound)
{
    static const UWORD tunes[SND_COUNT][5] = {      /* Hz; 80 ms each */
        { 523, 659, 0 },
        { 784, 1047, 0 },
        { 131, 131, 98, 0 },
        { 392, 370, 349, 311, 0 },
        { 523, 659, 784, 1047, 0 }
    };
    static UBYTE channels[] = { 1, 2, 4, 8 };
    const UWORD *t = tunes[sound];
    struct MsgPort *port;
    struct IOAudio *io;
    BYTE *wave;

    port = CreatePort(0, 0);
    io = port ? (struct IOAudio *) CreateExtIO(port, sizeof(*io)) : 0;
    wave = (BYTE *) AllocMem(8, MEMF_CHIP);
    if (io && wave) {
        memset(wave, 100, 4);
        memset(wave + 4, -100, 4);
        io->ioa_Request.io_Message.mn_Node.ln_Pri = 0;
        io->ioa_Data = channels;
        io->ioa_Length = sizeof(channels);
        if (!OpenDevice((STRPTR) AUDIONAME, 0, (struct IORequest *) io, 0)) {
            for (; *t; ++t) {
                io->ioa_Request.io_Command = CMD_WRITE;
                io->ioa_Request.io_Flags = ADIOF_PERVOL | IOF_QUICK;
                io->ioa_Data = (UBYTE *) wave;
                io->ioa_Length = 8;
                io->ioa_Period = (UWORD) (NTSC_CLOCK / 8 / *t);
                io->ioa_Volume = 40;
                io->ioa_Cycles = (UWORD) (*t / 12);
                BeginIO((struct IORequest *) io);
                WaitIO((struct IORequest *) io);
            }
            CloseDevice((struct IORequest *) io);
        }
    }
    if (wave)
        FreeMem(wave, 8);
    if (io)
        DeleteExtIO((struct IORequest *) io);
    if (port)
        DeletePort(port);
}
