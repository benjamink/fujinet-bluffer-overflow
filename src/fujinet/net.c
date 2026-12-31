/* HTTP through fujinet-lib, for FujiNets that run the original firmware. */
#include <string.h>
#include "bluffer.h"
#include "fujinet-network.h"

const char net_firmware[] = "FUJINET";

static uint8_t up;
#ifdef SPEC_AT
#define spec SPEC_AT
#else
static char spec[URL_SIZE + 2];
#endif

#ifdef __C64__
/* The firmware takes names from this bus for PETSCII; replies come as they are. */
static void to_petscii(char *s)
{
    for (; *s; ++s) {
        if (*s >= 'a' && *s <= 'z')
            *s -= 32;
        else if (*s >= 'A' && *s <= 'Z')
            *s += 128;
    }
}
#endif

const char *net_get(const char *url, char *buf, uint16_t size)
{
    static int16_t len;

    buf[0] = 0;
    if (!up) {
        if (network_init() != FN_ERR_OK)
            return "NO FUJINET FOUND";
        up = 1;
    }
    strcpy(spec, "N:");
    strcat(spec, url);
#ifdef __C64__
    to_petscii(spec);
#endif
    if (network_open(spec, OPEN_MODE_HTTP_GET, OPEN_TRANS_NONE) != FN_ERR_OK) {
        network_close(spec);
        return "CANNOT REACH THE SERVER";
    }
    len = network_read(spec, buf, size - 1);
    network_close(spec);
    if (len < 0) {
        buf[0] = 0;
        return "THE SERVER DID NOT ANSWER";
    }
    buf[len] = 0;
    return 0;
}

void net_close(void)
{
    up = 0;
}
