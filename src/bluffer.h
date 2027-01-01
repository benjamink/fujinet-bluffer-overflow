/*
 * What the parts of the client know about each other. The game itself
 * (main.c, proto.c) is the same everywhere; each platform supplies the screen
 * and keyboard (ui_*), each kind of firmware the network (net_*).
 *
 * C89, and no more than 16 bits in an int.
 */
#ifndef BLUFFER_H
#define BLUFFER_H

#include <stdint.h>
#ifdef __C64__
#include <ascii_charmap.h>      /* strings in ASCII, like the server's: not PETSCII */
#endif

#define VERSION        "1.0"
#define DEFAULT_SERVER "http://bluffer-overflow.skdev.org"

#define NAME_LEN    10
#define SERVER_LEN  40          /* leaves room for a request in fujinet-nio-lib's 128 on cc65 */
#define LIE_LEN     28
#ifdef _CMOC_VERSION_
#define REPLY_SIZE  904         /* the server's tests keep every reply under this */
#else
#define REPLY_SIZE  1024
#endif
#if defined(__CC65__) && defined(FUJINET_NIO)
#define URL_SIZE    200         /* every byte counts; the library takes 128 */
#else
#define URL_SIZE    256         /* fujinet-lib always sends 256 bytes on the Atari and CoCo */
#endif

#ifdef _CMOC_VERSION_
#define PLACED extern           /* in memory that BASIC does not need any more: src/coco/sys.s */
#else
#define PLACED static
#endif

#define MAX_PLAYERS 8
#define MAX_OPTIONS 9

/* ---- settings ---- */

typedef struct {
    char name[NAME_LEN + 1];
    char server[SERVER_LEN + 1];
} config;

void cfg_load(config *cfg);     /* leaves what it cannot find as it is */
void cfg_save(const config *cfg);

/* ---- network: src/nio or src/fujinet ---- */

extern const char net_firmware[];

/* GET url (http://...) into buf, NUL terminated. 0, or a message to show. */
const char *net_get(const char *url, char *buf, uint16_t size);
void net_close(void);

/* ---- protocol: PROTOCOL.md ---- */

#define PF_HOST   0x01
#define PF_BOT    0x02
#define PF_DONE   0x04
#define PF_AWAY   0x08
#define PF_PICKER 0x10

typedef struct {
    uint8_t slot;
    uint8_t flags;
    char   *name;
    char   *score;
    char   *delta;
} player_info;

typedef struct {
    char   *text;
    uint8_t mine;
} option_info;

typedef struct {
    char   *version;
    char    phase;              /* L C W V R S F */
    uint16_t secs;              /* 0 = no limit */
    char   *code;
    uint8_t me;                 /* my slot; MAX_PLAYERS when only watching */
    char   *number, *total;     /* question n of m */
    char   *truth, *fool;       /* points */
    uint8_t players;
    player_info player[MAX_PLAYERS];
    char   *question;
    char   *category;
    char   *answer;             /* what I have sent */
    uint8_t options;
    option_info option[MAX_OPTIONS];
    char    kind;               /* reveal: L a lie, D the house's lie, T the truth */
    char   *points;
    char   *text;
    char   *authors, *pickers;  /* slot digits */
} game;

#define PARSE_BAD       0
#define PARSE_STATE     1
#define PARSE_UNCHANGED 2       /* only secs is new */

/* Complete replies end in a line with a dot. */
uint8_t reply_complete(const char *buf);
/* Cuts one line into fields at '|'; returns the next line. */
char *split(char *line, char **field, uint8_t count);
uint16_t number(const char *s);
/* Cuts buf up; g points into it afterwards. */
uint8_t parse_state(char *buf, game *g);

/* ---- user interface: src/<platform> ---- */

/* The game is laid out on 40 x 24 character cells. */
#define UI_COLS 40
#define UI_ROWS 24
#define LOGO_ROWS 14

enum {                          /* styles: ink on paper */
    ST_BACK,                    /* on the scene's background */
    ST_DIM,
    ST_TITLE,
    ST_CARD,                    /* a sheet of paper */
    ST_PICK,                    /* the chosen one of several */
    ST_INPUT,
    ST_GOOD,
    ST_BAD,
    ST_COUNT
};

/* With a style; for screens that place things finer than a row. */
#define ST_HALF  0x80           /* text: half a row lower, beside a face */
#define ST_TALL  0x40           /* there is room above and below: ui_fill of one row
                                 * uses some of it (little with ST_SMALL), text can be larger */
#define ST_WORDS 0x20           /* an answer or a topic: may be shown as Words */
#define ST_SMALL 0x10           /* rows above or below are taken: better small */
#define ST_MASK  0x0F

enum {                          /* scenes: each has its own background color */
    SC_MENU, SC_PICK, SC_WRITE, SC_VOTE, SC_REVEAL, SC_SCORES, SC_COUNT
};

enum { SND_PHASE, SND_OK, SND_ERROR, SND_LIE, SND_TRUTH, SND_COUNT };

/* Keys that are not ASCII characters */
/* What the keys are called; not all have a Tab and an Esc. */
#ifdef __C64__
#define NAME_TAB "F1"
#define NAME_ESC "STOP"
#elif defined(_CMOC_VERSION_)
#define NAME_TAB "CLEAR"
#define NAME_ESC "BREAK"
#else
#define NAME_TAB "TAB"
#define NAME_ESC "ESC"
#endif
#define K_TAB   9
#define K_ENTER 13
#define K_ESC   27
#define K_BACK  8
#define K_UP    0x81
#define K_DOWN  0x82

extern uint8_t ui_hz;           /* ui_ticks() per second */

/* Takes the platform's own options out of the arguments. 0, or why not. */
const char *ui_open(int argc, char **argv);
void ui_close(void);

/* Two replies' worth of memory. It may be the logo's: ui_logo() ruins it. */
char *ui_memory(void);

void ui_logo(void);             /* clear, with the logo on the first LOGO_ROWS */
void ui_clear(uint8_t scene);
void ui_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style);
void ui_card(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style); /* with a shadow */
void ui_text(uint8_t x, uint8_t y, uint8_t style, const char *s);
void ui_center(uint8_t y, uint8_t style, const char *s);
void ui_right(uint8_t x, uint8_t y, uint8_t style, const char *s);  /* ends before x */
/* a line being typed, in a field for max characters and the cursor */
void ui_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s);
/* wrapped, in the middle of an empty h rows */
void ui_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s);

/* The last four for screens of plain character cells: src/cells */
void cell_center(uint8_t y, uint8_t style, const char *s);
void cell_right(uint8_t x, uint8_t y, uint8_t style, const char *s);
void cell_edit(uint8_t x, uint8_t y, uint8_t max, uint8_t style, const char *s);
void cell_paragraph(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t style, const char *s);
#ifdef __ATARI__
#define ui_center    cell_center
#define ui_right     cell_right
#define ui_edit      cell_edit
#define ui_paragraph cell_paragraph
#endif

void ui_big(uint8_t y, uint8_t style, const char *s); /* two rows, centered, 20 at most */
void ui_face(uint8_t x, uint8_t y, uint8_t slot);     /* 2 x 2 */
void ui_sound(uint8_t sound);

uint8_t ui_key(void);           /* 0 = none */
uint16_t ui_ticks(void);
void ui_idle(void);             /* nothing to do for a tick */

#endif
