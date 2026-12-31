/* Settings in BLUFFER.CFG in the current directory: the name, then the server. */
#include <stdio.h>
#include <string.h>
#include "bluffer.h"

#define FILE_NAME "bluffer.cfg"

static void read_line(FILE *f, char *out, uint8_t max)
{
    char buf[80];

    if (!fgets(buf, sizeof(buf), f))
        return;
    buf[strcspn(buf, "\r\n")] = 0;
    if (!buf[0])
        return;
    strncpy(out, buf, max);
    out[max] = 0;
}

void cfg_load(config *cfg)
{
    FILE *f = fopen(FILE_NAME, "r");

    if (!f)
        return;
    read_line(f, cfg->name, NAME_LEN);
    read_line(f, cfg->server, SERVER_LEN);
    fclose(f);
}

void cfg_save(const config *cfg)
{
    FILE *f = fopen(FILE_NAME, "w");

    if (!f)
        return;                 /* a write-protected disk: they last until the end */
    fprintf(f, "%s\n%s\n", cfg->name, cfg->server);
    fclose(f);
}
