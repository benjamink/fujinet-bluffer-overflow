/* Proportional text for screens with four bitplanes, 320 pixels wide */
#ifndef TYPE_H
#define TYPE_H

#include "bluffer.h"
#include "fonts.h"

#define TYPE_ROWS  16
#define TYPE_BYTES 42           /* a line of the screen, and room to run over */

/* The ui_* functions of the same names, in cells of 8 x 8 pixels */
void type_text(uint8_t x, uint8_t y, uint8_t style, const char *s);
void type_center(uint8_t y, uint8_t style, const char *s);
void type_right(uint8_t x, uint8_t y, uint8_t style, const char *s);
void type_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s);
void type_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s);

/* From the platform: x and w in bytes, y and h in pixels */
void planar_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pen);
/* Paints pen where bits has ones, rows of TYPE_BYTES, over what is there */
void planar_bits(uint8_t x, uint16_t y, uint8_t w, uint8_t h, uint8_t pen, const unsigned char *bits);

#endif
