/* Firmware update over USB: see fwupdate.h. */
#include "fwupdate.h"

#include <stddef.h>

const char fu_title[] = "Update the firmware?";
const char fu_apps_who[] = "You picked Firmware update in SET.";
const char *const fu_link_lines[FU_LINES] = {
    "update this radio's firmware.",
    "Yes restarts the radio for it.",
};
const char *const fu_apps_lines[FU_LINES] = {
    "Yes restarts the radio, ready for",
    "the web app's update over USB.",
};
const char *const fu_serial_lines[FU_LINES] = {
    "send this radio new firmware.",
    "Yes starts it over the link.",
};
const char fu_stock_title[] = "Go back to the stock?";
const char *const fu_stock_lines[FU_STOCK_LINES] = {
    "put the stock firmware back.",
    "Yes erases OpenPMR's channels,",
    "settings and keys on this radio.",
    "Use the version it had before.",
};
const char *const fu_stock_keep_lines[FU_STOCK_LINES] = {
    "put the stock firmware back.",
    "OpenPMR's channels, settings",
    "and keys stay on this radio.",
    "Use the version it had before.",
};
const char *const fu_stock_file_lines[FU_STOCK_LINES] = {
    "put the stock firmware back.",
    "This file erases OpenPMR's settings",
    "and keys. Its channels stay.",
    "Use the version it had before.",
};
const char fu_stock_yes[] = "Yes, go back";
const char fu_stock_go_title[] = "Back to the stock";
const char *const fu_stock_go_lines[FU_STOCK_GO_LINES] = {
    "Erasing OpenPMR's settings.",
    "Then the stock firmware is written.",
    "Don't remove the battery.",
};
const char fu_yes[] = "Yes, update";
const char fu_no[] = "Any other key: No";
const char fu_notice_title[] = "Firmware update";
const char *const fu_notice_link_lines[FU_NOTICE_LINES] = {
    "update this radio's firmware.",
    "Then it restarts for the update.",
    "Any key on the radio cancels.",
};
const char *const fu_notice_serial_lines[FU_NOTICE_LINES] = {
    "send this radio new firmware.",
    "Then the update runs over the link.",
    "Any key on the radio cancels.",
};
const char fu_notice_key[] = "Any key: cancel";
const char fu_go_title[] = "Updating the firmware";
const char *const fu_go_lines[FU_GO_LINES] = {
    "The screen goes dark while the",
    "computer updates the radio.",
    "Don't unplug the cable or turn",
    "the radio off. It restarts by",
    "itself when the update is done.",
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
    f->notice = 0;
    f->since_ms = now_ms;
    return FU_OK;
}

uint8_t fu_notice(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why)
{
    const uint8_t a = fu_request(f, e, now_ms, why);
    if (a == FU_OK)
        f->notice = 1;
    return a;
}

uint8_t fu_notice_poll(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why)
{
    *why = FU_W_NONE;
    if (!f->up || !f->notice || now_ms - f->since_ms < FU_NOTICE_MS)
        return FU_K_NONE;
    f->up = 0;
    f->notice = 0;
    *why = fu_why(e);   /* the state may have moved during the notice */
    return *why ? FU_K_REFUSED : FU_K_GO;
}

uint8_t fu_key(fu_t *f, int confirm, const fu_env_t *e, uint8_t *why)
{
    *why = FU_W_NONE;
    if (!f->up)
        return FU_K_NONE;
    f->up = 0;
    if (!confirm || f->notice)   /* the notice: any key on the radio cancels */
    {
        f->notice = 0;
        return FU_K_CANCEL;
    }
    *why = fu_why(e);   /* the state may have moved while the confirm was up */
    return *why ? FU_K_REFUSED : FU_K_GO;
}

int fu_local_only(const fu_t *f)
{
    return f->up != 0;
}

int fu_poll(fu_t *f, uint32_t now_ms)
{
    if (!f->up || f->notice || now_ms - f->since_ms < FU_TIMEOUT_MS)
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
