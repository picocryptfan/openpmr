/* Firmware update over USB: see fwupdate.h. */
#include "fwupdate.h"

#include <stddef.h>

const char *const fu_lines[FU_LINES] = {
    "Firmware update (USB)",
    "The radio restarts into its USB",
    "updater. Connect the USB cable and",
    "open the web app's update section.",
    "The screen may keep this picture or",
    "go dark (not yet tested).",
    "To leave: the web app's restart, or",
    "power off and on (not yet tested).",
    "\xe2\x96\xb6 restart, any other key cancels",
};

const char *fu_why_text(uint8_t why)
{
    switch (why) {
    case FU_W_TX:         return "Not while transmitting";
    case FU_W_TX_PENDING: return "Not while a send waits";
    case FU_W_BATTERY:    return "Battery low: charge first";
    default:              return "";
    }
}

uint8_t fu_why(const fu_env_t *e)
{
    if (e->tx)
        return FU_W_TX;
    if (e->tx_pending)
        return FU_W_TX_PENDING;
    if (e->battery_low)
        return FU_W_BATTERY;
    return FU_W_NONE;
}

uint8_t fu_request(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why)
{
    *why = fu_why(e);
    if (*why)
        return FU_REFUSED;
    if (f->up)
        return FU_BUSY;
    f->up = 1;
    f->since_ms = now_ms;
    return FU_OK;
}

uint8_t fu_key(fu_t *f, int confirm, const fu_env_t *e, uint8_t *why)
{
    *why = FU_W_NONE;
    if (!f->up)
        return FU_K_NONE;
    f->up = 0;
    if (!confirm)
        return FU_K_CANCEL;
    *why = fu_why(e);   /* the state may have moved while the confirm was up */
    return *why ? FU_K_REFUSED : FU_K_GO;
}

int fu_poll(fu_t *f, uint32_t now_ms)
{
    if (!f->up || now_ms - f->since_ms < FU_TIMEOUT_MS)
        return 0;
    f->up = 0;
    return 1;
}

uint8_t fu_enter(const fu_env_t *e, const fu_hooks_t *h)
{
    const uint8_t why = fu_why(e);
    if (why)
        return why;
    h->save(h->ctx);
    h->word(h->ctx, FU_BOOT_WORD);
    h->barrier(h->ctx);
    h->clean(h->ctx);
    h->reset(h->ctx);
    return FU_W_NONE;
}
