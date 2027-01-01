/* Settings in the FujiNet's app keys: a cartridge or a program from the net has no disk. */
#include <string.h>
#include "bluffer.h"
#ifdef FUJINET_NIO
#include "fn_legacy_appkey.h"
#include "fujinet-nio.h"
#else
#include "fujinet-fuji.h"
#endif
#ifdef __WATCOMC__
#include <dos.h>
#endif

/* Registered at https://github.com/FujiNetWIFI/fujinet-firmware/wiki/AppKey-Registry-Page */
#define CREATOR  0xBEE5
#define APP      2
#define KEY_NAME 0

/* The game lobby's: it puts the server somebody chose there into the game's
 * key and starts the game. The server typed in here goes there, too, so that
 * the last choice counts, wherever it was made. */
#define LOBBY_CREATOR    1
#define LOBBY_APP        1
#define LOBBY_KEY_NAME   0      /* the player's, for all games */
#define LOBBY_KEY_SERVER 0x31

PLACED uint8_t key_data[66];
static uint16_t count;

static uint8_t get(uint8_t key, char *out, uint8_t max)
{
    count = 0;
    if (!fuji_read_appkey(key, &count, key_data) || !count || count > max)
        return 0;
    memcpy(out, key_data, count);
    out[count] = 0;
    return 1;
}

static void put(uint8_t key, const char *s)
{
    strcpy((char *) key_data, s);
    fuji_write_appkey(key, (uint16_t) strlen(s), key_data);
}

static uint8_t open_keys(void)
{
#ifdef FUJINET_NIO
    fn_init();
#elif defined(__WATCOMC__)
    if (!_dos_getvect(0xF5))    /* without FUJINET.SYS a call would end in nowhere */
        return 0;
#endif
    return 1;
}

void cfg_load(config *cfg)
{
    char *s;

    if (!open_keys())
        return;
    fuji_set_appkey_details(CREATOR, APP, DEFAULT);
    if (!get(KEY_NAME, cfg->name, NAME_LEN)) {
        fuji_set_appkey_details(LOBBY_CREATOR, LOBBY_APP, DEFAULT);
        get(LOBBY_KEY_NAME, cfg->name, NAME_LEN);
        for (s = cfg->name; *s; ++s)
            if (*s >= 'a' && *s <= 'z')
                *s -= 32;       /* as it would have been typed here */
    }
    fuji_set_appkey_details(LOBBY_CREATOR, LOBBY_APP, DEFAULT);
    get(LOBBY_KEY_SERVER, cfg->server, SERVER_LEN);
}

void cfg_save(const config *cfg)
{
    if (!open_keys())
        return;
    fuji_set_appkey_details(CREATOR, APP, DEFAULT);
    put(KEY_NAME, cfg->name);
    fuji_set_appkey_details(LOBBY_CREATOR, LOBBY_APP, DEFAULT);
    put(LOBBY_KEY_SERVER, cfg->server);
}
