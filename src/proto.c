/* The server's replies: lines of a letter and fields between bars. */
#include <string.h>
#include "bluffer.h"

#define LF 10                   /* '\n' is something else to cc65 on the Atari */

static char empty[1];

uint8_t reply_complete(const char *buf)
{
    uint16_t len = (uint16_t) strlen(buf);

    return len >= 2 && buf[len - 1] == LF && buf[len - 2] == '.' && (len == 2 || buf[len - 3] == LF);
}

uint16_t number(const char *s)
{
    uint16_t n = 0;

    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

char *split(char *line, char **field, uint8_t count)
{
    uint8_t i;

    for (i = 0; i < count; ++i)
        field[i] = empty;
    field[0] = line;
    i = 1;
    while (*line && *line != LF) {
        if (*line == '|') {
            *line = 0;
            if (i < count)
                field[i++] = line + 1;
        }
        ++line;
    }
    if (*line)
        *line++ = 0;
    return line;
}

static uint8_t flags_of(const char *s)
{
    uint8_t flags = 0;

    for (; *s; ++s) {
        switch (*s) {
        case 'H': flags |= PF_HOST; break;
        case 'B': flags |= PF_BOT; break;
        case 'D': flags |= PF_DONE; break;
        case 'X': flags |= PF_AWAY; break;
        case 'K': flags |= PF_PICKER; break;
        }
    }
    return flags;
}

uint8_t parse_state(char *buf, game *g)
{
    static char *f[5];
    static player_info *p;
    char tag;

    if (!reply_complete(buf))
        return PARSE_BAD;
    if (*buf == '=') {
        g->secs = number(buf + 1);
        return PARSE_UNCHANGED;
    }
    if (*buf != 'V')
        return PARSE_BAD;

    memset(g, 0, sizeof(*g));
    g->version = g->code = g->number = g->total = g->truth = g->fool = empty;
    g->question = g->category = g->answer = empty;
    g->points = g->text = g->authors = g->pickers = empty;

    while ((tag = *buf) != 0 && tag != '.') {
        buf = split(buf + 1, f, 5);
        switch (tag) {
        case 'V': g->version = f[0]; break;
        case 'P': g->phase = f[0][0]; break;
        case 'T': g->secs = number(f[0]); break;
        case 'G': g->code = f[0]; break;
        case 'M': g->me = (uint8_t) number(f[0]); break;
        case 'X': g->question = f[0]; break;
        case 'C': g->category = f[0]; break;
        case 'A': g->answer = f[0]; break;
        case 'Q':
            g->number = f[0];
            g->total = f[1];
            g->truth = f[2];
            g->fool = f[3];
            break;
        case 'U':
            if (g->players < MAX_PLAYERS) {
                p = &g->player[g->players++];
                p->slot = (uint8_t) (number(f[0]) & 7);
                p->name = f[1];
                p->score = f[2];
                p->delta = f[3];
                p->flags = flags_of(f[4]);
            }
            break;
        case 'O':
            if (g->options < MAX_OPTIONS) {
                g->option[g->options].mine = f[0][0] == 'Y';
                g->option[g->options++].text = f[1];
            }
            break;
        case 'R':
            g->kind = f[0][0];
            g->points = f[1];
            g->text = f[2];
            g->authors = f[3];
            g->pickers = f[4];
            break;
        }
    }
    return PARSE_STATE;
}
