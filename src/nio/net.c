/* HTTP through fujinet-nio-lib, for FujiNets that run fujinet-nio. */
#include "bluffer.h"
#include "fujinet-nio.h"

#define WAIT_SECS 15

const char net_firmware[] = "FUJINET-NIO";

static uint8_t up;

static const char *problem(uint8_t err)
{
    switch (err) {
    case FN_ERR_NOT_FOUND:
        return "FUJINET DRIVER NOT LOADED";
    case FN_ERR_TRANSPORT:
        up = 0;
        return "NO ANSWER FROM THE FUJINET";
    case FN_ERR_NOT_READY:
    case FN_ERR_TIMEOUT:
        return "THE SERVER TAKES TOO LONG";
    case FN_ERR_URL_TOO_LONG:
        return "TOO LONG. SAY IT SHORTER";
    case FN_ERR_IO:
        return "CANNOT REACH THE SERVER";
    }
    return "THE FUJINET REPORTS AN ERROR";
}

const char *net_get(const char *url, char *buf, uint16_t size)
{
    static fn_handle_t handle;
    static uint16_t len, want, got, start;
    static uint8_t flags, err;

    buf[0] = 0;
    if (!up) {
        err = fn_init();
        if (err != FN_OK)
            return problem(err);
        up = 1;
    }
    err = fn_open(&handle, FN_METHOD_GET, url, FN_OPEN_FOLLOW_REDIR | FN_OPEN_ALLOW_EVICT);
    if (err != FN_OK)
        return problem(err);

    len = 0;
    start = ui_ticks();
    while (len < size - 1) {
        got = 0;
        flags = 0;
        want = size - 1 - len;
        if (want > FN_MAX_CHUNK_SIZE)
            want = FN_MAX_CHUNK_SIZE;
        err = fn_read(handle, len, (uint8_t *) buf + len, want, &got, &flags);
        if (err == FN_ERR_NOT_READY || err == FN_ERR_BUSY) {
            if ((uint16_t) (ui_ticks() - start) > (uint16_t) WAIT_SECS * ui_hz)
                break;
            ui_idle();
            continue;
        }
        if (err != FN_OK)
            break;
        len += got;
        if ((flags & FN_READ_EOF) || !got)
            break;
    }
    buf[len] = 0;
    fn_close(handle);
    return err == FN_OK ? 0 : problem(err);
}

void net_close(void)
{
#ifdef __AMIGA__
    if (up)
        fn_shutdown();          /* closes fujinet-nio.device */
#endif
    up = 0;
}
