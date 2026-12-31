/* The artwork for screens with four bitplanes, 320 pixels wide */
#ifndef ART_H
#define ART_H

#define ART_LOGO_LINES 112
#define ART_ROW_BYTES  160      /* four planes of 40 */

extern const unsigned char art_palette[48];
extern const unsigned char art_logo[];
extern const unsigned char art_faces[1024];

/* Unpacks the logo row by row, from the top after art_start(). */
void art_start(void);
void art_row(unsigned char *row);

/* ink * 16 + paper for each style, in pens */
extern const unsigned char art_styles[];
/* pen 1's color in each scene: 4-bit red, green, blue */
extern const unsigned char art_scenes[][3];

#endif
