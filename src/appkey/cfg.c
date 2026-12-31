/* Settings in the FujiNet's app keys: a cartridge or a program from the net has no disk. */
#include <string.h>
#include "bluffer.h"
#ifdef FUJINET_NIO
#include "fn_legacy_appkey.h"
#include "fujinet-nio.h"
#else
#include "fujinet-fuji.h"
#endif

#define CREATOR 0xB1FF
#define APP     1
#define KEY_NAME   0
#define KEY_SERVER 1

static uint8_t data[66];
static uint16_t count;

static void get(uint8_t key, char *out, uint8_t max)
{
    count = 0;
    if (!fuji_read_appkey(key, &count, data) || !count || count > max)
        return;
    memcpy(out, data, count);
    out[count] = 0;
}

static void put(uint8_t key, const char *s)
{
    strcpy((char *) data, s);
    fuji_write_appkey(key, (uint16_t) strlen(s), data);
}

static void open_keys(void)
{
#ifdef FUJINET_NIO
    fn_init();
#endif
    fuji_set_appkey_details(CREATOR, APP, DEFAULT);
}

void cfg_load(config *cfg)
{
    open_keys();
    get(KEY_NAME, cfg->name, NAME_LEN);
    get(KEY_SERVER, cfg->server, SERVER_LEN);
}

void cfg_save(const config *cfg)
{
    open_keys();
    put(KEY_NAME, cfg->name);
    put(KEY_SERVER, cfg->server);
}
