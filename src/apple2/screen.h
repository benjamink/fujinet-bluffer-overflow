/* Private to the Apple II's files */
#ifndef BLUFFER_SCREEN_H
#define BLUFFER_SCREEN_H

extern const unsigned char art_logo[];
extern const unsigned char art_faces[256];

#define SCREEN ((unsigned char *) 0x2000)       /* hi-res page 1 */

/* sys.s */
extern unsigned char box_x, box_line, box_w, box_h; /* in bytes and lines */
extern unsigned char box_even, box_odd;             /* for the bytes of even and odd columns */
void box(void);

/* Eight rows of 140 pixels from a line on, twice as wide and 14 lines high ... */
void __fastcall__ grab(unsigned char line);
/* ... on the screen: sets those pixels, or clears them. Keeps the colors. */
void __fastcall__ stamp_set(unsigned char line);
void __fastcall__ stamp_clear(unsigned char line);

extern unsigned char sys_speed;             /* how many times 1 MHz */
extern unsigned int sys_ticks;
void sys_wait(void);                        /* one 60th of a second, and counts it */
void __fastcall__ sys_beep(unsigned char half, unsigned int count);

#endif
