/* Private to the C64's files */
#ifndef BLUFFER_SCREEN_H
#define BLUFFER_SCREEN_H

extern const unsigned char art_logo[];
extern const unsigned char art_faces[256];

#define BITMAP ((unsigned char *) 0xE000)       /* RAM under the KERNAL */
#define COLORS ((unsigned char *) 0xCC00)       /* ink * 16 + paper of each cell */

/* sys.s */
void sys_start(void);           /* interrupts that work with the KERNAL away, too */
void sys_stop(void);
void rom_out(void);             /* to read the bitmap; writing always reaches it */
void rom_in(void);
void split_on(void);            /* the first 112 lines in multicolor */
void split_off(void);
void __fastcall__ read_charset(unsigned char *to); /* 512 bytes: capitals and digits */

#endif
