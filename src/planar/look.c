/* Colors and unpacking shared by the four-plane screens */
#include "bluffer.h"
#include "art.h"

const unsigned char art_styles[ST_COUNT] = {
    0xF1,                       /* back: white on the scene */
    0xB1,                       /* dim: light cyan on the scene */
    0xE0,                       /* title: yellow on black */
    0x0F,                       /* card: black on white */
    0x0E,                       /* pick: black on yellow */
    0xF0,                       /* input: white on black */
    0x0A,                       /* good: black on light green */
    0xF4                        /* bad: white on red */
};

const unsigned char art_scenes[SC_COUNT][3] = {
    { 0x2, 0x3, 0xA },          /* menu: blue */
    { 0x7, 0x1, 0x8 },          /* pick: purple */
    { 0x1, 0x4, 0x8 },          /* write: steel */
    { 0x9, 0x1, 0x5 },          /* vote: raspberry */
    { 0x3, 0x1, 0x7 },          /* reveal: night */
    { 0x0, 0x6, 0x5 }           /* scores: teal */
};

char *ui_memory(void)
{
    static char replies[2 * REPLY_SIZE];

    return replies;
}

static const unsigned char *src;
static unsigned char left, repeat;

void art_start(void)
{
    src = art_logo;
    left = 0;
}

void art_row(unsigned char *row)
{
    unsigned char n;

    for (n = ART_ROW_BYTES; n; --n) {
        if (!left) {
            left = *src++;
            repeat = left > 127;
            left = repeat ? (unsigned char) (257 - left) : (unsigned char) (left + 1);
        }
        *row++ = *src;
        if (--left == 0 || !repeat)
            ++src;
    }
}
