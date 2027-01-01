/* Private to the CoCo's files */
#ifndef BLUFFER_SCREEN_H
#define BLUFFER_SCREEN_H

/* Memory: 32K are enough. BASIC's variables stay, for its keyboard routine.
 * Its text screen and Disk BASIC's buffers from $0400 on have the server's
 * replies, and these and other buffers some of our variables: see sys.s. The
 * picture is at $0C00, the program from $2400 on, and the stack below $8000. */
#define REPLIES ((char *) 0x0400)
#define SCREEN  ((unsigned char *) 0x0C00)
#define STRIDE  32

/* Every other pixel: a television makes blue and orange of them, or orange and
 * blue, as the machine happens to start. Other screens show fine stripes. */
#define COLOR_1 0x55
#define COLOR_2 0xAA

extern const unsigned char art_logo[];
extern const unsigned char art_faces[256];

/* sys.s */
extern unsigned int sys_ticks;                  /* 60 a second */
extern unsigned char blit_rows, blit_step;
void sys_start(void);                           /* the clock, and the picture */
void sys_restart(void);
unsigned char sys_key(void);
void sys_wait(void);                            /* for the next picture */
void sys_beep(unsigned int half, unsigned int count);

/* Pixels from x on, in every line the same byte */
void box(int x, unsigned char line, int w, unsigned char h, unsigned char value);
#define SET   0
#define CLEAR 1
/* A piece of a letter; the factor shifts it: 1 << (8 - pixels) */
void blit(const unsigned char *from, unsigned char *to, unsigned char factor, unsigned char mode);
/* 8 lines of 16 bytes to twice their size */
void expand(const unsigned char *from, unsigned char *to, unsigned char mode);

#endif
