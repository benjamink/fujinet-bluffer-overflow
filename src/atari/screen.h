/* Private to the Atari's files */
#ifndef BLUFFER_SCREEN_H
#define BLUFFER_SCREEN_H

extern const unsigned char art_logo[];
extern const unsigned char art_faces[256];

/* video.s: the colors of each display list line, set by an interrupt at the
 * end of the one before. A line is a row of text, two for a big one. */
#define MAX_LINES 28
extern unsigned char line_pf0[MAX_LINES], line_pf1[MAX_LINES], line_pf2[MAX_LINES], line_bak[MAX_LINES];

void video_on(void);
void video_off(void);

#endif
