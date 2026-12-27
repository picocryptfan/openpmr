/* The restart into the ROM's USB updater: refusals, the confirm, its cancel and timeout, the order. */
#include "fwupdate.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char order[16];
static uint32_t word_seen;
static void add(char c) { size_t n = strlen(order); if (n + 1 < sizeof order) { order[n] = c; order[n + 1] = 0; } }
static void h_save(void *x) { (void)x; add('S'); }
static void h_word(void *x, uint32_t v) { (void)x; word_seen = v; add('W'); }
static void h_dsb(void *x) { (void)x; add('B'); }
static void h_clean(void *x) { (void)x; add('C'); }
static void h_reset(void *x) { (void)x; add('R'); }
static const fu_hooks_t hooks = { h_save, h_word, h_dsb, h_clean, h_reset, NULL };

/* the glue's path: a key on the confirm, and the restart only on GO */
static uint8_t key(fu_t *f, int confirm, const fu_env_t *e)
{
    uint8_t why;
    const uint8_t k = fu_key(f, confirm, e, &why);
    if (k == FU_K_GO)
        fu_enter(e, &hooks);
    return k;
}

int main(void)
{
    const fu_env_t ok = { 0, 0, 0 }, tx = { 1, 0, 0 }, pend = { 0, 1, 0 }, low = { 0, 0, 1 };
    fu_t f = { 0 };
    uint8_t why;

    /* only the radio's own keys answer: fu_local_only is on from the request (the ROM update's
     * and the serial update's both ask fu_request in the glue) until the answer, a cancel or
     * the timeout, and off again after each */
    {
        fu_t g = { 0 };
        CHECK(!fu_local_only(&g), "no question: link keys pass");
        CHECK(fu_request(&g, &tx, 0, &why) == FU_REFUSED && !fu_local_only(&g), "a refused request: link keys pass");
        CHECK(fu_request(&g, &ok, 10, &why) == FU_OK && fu_local_only(&g), "question up: link keys refused");
        CHECK(fu_key(&g, 0, &ok, &why) == FU_K_CANCEL && !fu_local_only(&g), "cancelled: link keys pass");
        CHECK(fu_request(&g, &ok, 20, &why) == FU_OK && fu_local_only(&g), "up again: refused");
        CHECK(fu_key(&g, 1, &ok, &why) == FU_K_GO && !fu_local_only(&g), "answered: link keys pass");
        CHECK(fu_request(&g, &ok, 30, &why) == FU_OK && fu_local_only(&g), "up a third time");
        CHECK(fu_poll(&g, 30 + FU_TIMEOUT_MS) == 1 && !fu_local_only(&g), "timed out: link keys pass");
    }

    /* refused while TX, with TX pending, on a low battery: no confirm, no restart */
    CHECK(fu_request(&f, &tx, 0, &why) == FU_REFUSED && why == FU_W_TX && !f.up, "TX refused");
    CHECK(fu_request(&f, &pend, 0, &why) == FU_REFUSED && why == FU_W_TX_PENDING && !f.up, "TX pending refused");
    CHECK(fu_request(&f, &low, 0, &why) == FU_REFUSED && why == FU_W_BATTERY && !f.up, "low battery refused");
    CHECK(fu_enter(&tx, &hooks) == FU_W_TX && fu_enter(&pend, &hooks) == FU_W_TX_PENDING && order[0] == 0, "enter refuses");
    CHECK(fu_why_text(FU_W_TX)[0] && fu_why_text(FU_W_TX_PENDING)[0] && fu_why_text(FU_W_BATTERY)[0], "reasons have text");

    /* a request alone restarts nothing: the confirm is up, a second request is BUSY, time passes */
    CHECK(fu_request(&f, &ok, 1000, &why) == FU_OK && f.up && why == 0, "confirm up");
    CHECK(fu_request(&f, &ok, 1001, &why) == FU_BUSY && f.up, "second request busy");
    CHECK(fu_poll(&f, 1000 + FU_TIMEOUT_MS - 1) == 0 && f.up && order[0] == 0, "nothing before the key");

    /* any other key cancels */
    CHECK(key(&f, 0, &ok) == FU_K_CANCEL && !f.up && order[0] == 0, "other key cancels");
    CHECK(key(&f, 1, &ok) == FU_K_NONE && order[0] == 0, "a confirm key with no confirm up does nothing");

    /* 30 s cancels */
    CHECK(fu_request(&f, &ok, 0xFFFFF000u, &why) == FU_OK, "up again, near the tick's wrap");
    CHECK(fu_poll(&f, 0xFFFFF000u + FU_TIMEOUT_MS) == 1 && !f.up && order[0] == 0, "timeout cancels");
    CHECK(fu_poll(&f, 0xFFFFF000u + 2 * FU_TIMEOUT_MS) == 0, "timeout once");
    CHECK(key(&f, 1, &ok) == FU_K_NONE && order[0] == 0, "no restart after the timeout");

    /* TX keyed while the confirm was up: the key is refused */
    fu_request(&f, &ok, 0, &why);
    CHECK(key(&f, 1, &tx) == FU_K_REFUSED && !f.up && order[0] == 0, "TX during the confirm refused");

    /* the key press: save, word 0x99, barrier, cache clean, reset */
    fu_request(&f, &ok, 0, &why);
    CHECK(key(&f, 1, &ok) == FU_K_GO && !f.up, "confirm key goes");
    CHECK(strcmp(order, "SWBCR") == 0, "order %s", order);
    CHECK(word_seen == 0x99u, "word %#x", (unsigned)word_seen);

    const char *all[] = { fu_title, fu_apps_who, fu_yes, fu_no, fu_go_title, fu_link_lines[0], fu_link_lines[1],
                          fu_apps_lines[0], fu_apps_lines[1], fu_go_lines[0], fu_go_lines[1], fu_go_lines[2],
                          fu_go_lines[3], fu_go_lines[4], FU_WHO_FMT, FU_LEFT_FMT };
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++)
        CHECK(all[i] && all[i][0] && strlen(all[i]) <= 40, "line %u", i);

    {   /* a link's request: a notice that goes ahead after FU_NOTICE_MS with no key; any key on the
         * radio cancels it; a link's keys are refused while it is up (fu_local_only); the guards hold */
        fu_t n = { 0 };
        const fu_env_t nok = { 0, 0, 0 }, ntx = { 1, 0, 0 }, npend = { 0, 1, 0 }, nlow = { 0, 0, 1 };
        uint8_t w = 9;
        CHECK(fu_notice(&n, &ntx, 0, &w) == FU_REFUSED && w == FU_W_TX && !n.up, "notice: refused while transmitting");
        CHECK(fu_notice(&n, &npend, 0, &w) == FU_REFUSED && w == FU_W_TX_PENDING && !n.up, "notice: refused while a send waits");
        CHECK(fu_notice(&n, &nlow, 0, &w) == FU_REFUSED && w == FU_W_BATTERY && !n.up, "notice: refused on a low battery");
        CHECK(fu_notice(&n, &nok, 100, &w) == FU_OK && n.up && n.notice && fu_local_only(&n), "notice up: a link's keys refused");
        CHECK(fu_request(&n, &nok, 101, &w) == FU_BUSY && fu_notice(&n, &nok, 101, &w) == FU_BUSY && n.notice, "one at a time");
        CHECK(fu_notice_poll(&n, &nok, 100 + FU_NOTICE_MS - 1, &w) == FU_K_NONE && n.up, "nothing before 5 s");
        CHECK(fu_poll(&n, 100 + FU_TIMEOUT_MS) == 0 && n.up, "the question's time-out is not the notice's");
        CHECK(fu_notice_poll(&n, &nok, 100 + FU_NOTICE_MS, &w) == FU_K_GO && w == FU_W_NONE && !n.up && !fu_local_only(&n), "goes ahead after 5 s, no key");
        CHECK(fu_notice_poll(&n, &nok, 100 + 2 * FU_NOTICE_MS, &w) == FU_K_NONE, "goes once");
        CHECK(fu_notice(&n, &nok, 200, &w) == FU_OK && fu_key(&n, 1, &nok, &w) == FU_K_CANCEL && !n.up && !n.notice, "the confirm key cancels a notice too");
        CHECK(fu_notice_poll(&n, &nok, 200 + FU_NOTICE_MS, &w) == FU_K_NONE && !n.up, "cancelled: nothing goes");
        CHECK(fu_notice(&n, &nok, 300, &w) == FU_OK && fu_key(&n, 0, &nok, &w) == FU_K_CANCEL && !fu_local_only(&n), "any other key cancels");
        CHECK(fu_notice(&n, &nok, 400, &w) == FU_OK && fu_notice_poll(&n, &ntx, 400 + FU_NOTICE_MS, &w) == FU_K_REFUSED && w == FU_W_TX && !n.up, "TX keyed during the notice: refused at its end");
        CHECK(fu_notice(&n, &nok, 500, &w) == FU_OK && fu_notice_poll(&n, &nlow, 500 + FU_NOTICE_MS, &w) == FU_K_REFUSED && w == FU_W_BATTERY, "battery low by its end: refused");
        CHECK(fu_notice(&n, &nok, 0xFFFFF000u, &w) == FU_OK && fu_notice_poll(&n, &nok, 0xFFFFF000u + FU_NOTICE_MS - 1, &w) == FU_K_NONE
              && fu_notice_poll(&n, &nok, 0xFFFFF000u + FU_NOTICE_MS, &w) == FU_K_GO, "across the tick's wrap");
        CHECK(fu_request(&n, &nok, 600, &w) == FU_OK && !n.notice && fu_notice_poll(&n, &nok, 600 + FU_NOTICE_MS, &w) == FU_K_NONE && n.up, "the question is no notice");
        CHECK(fu_key(&n, 1, &nok, &w) == FU_K_GO, "the question's key still goes");
        for (unsigned i = 0; i < FU_STOCK_LINES; i++)
            CHECK(strlen(fu_stock_lines[i]) <= 35 && (i >= FU_STOCK_GO_LINES || strlen(fu_stock_go_lines[i]) <= 35), "back to the stock: a line fits");
        CHECK(strstr(fu_stock_lines[1], "erases") && strstr(fu_stock_lines[1], "channels") && strstr(fu_stock_lines[2], "settings")
              && strstr(fu_stock_lines[2], "keys"), "back to the stock: the question says what goes");
        CHECK(strstr(fu_stock_keep_lines[1], "channels, settings") && strstr(fu_stock_keep_lines[2], "keys stay"), "back to the stock: or what stays");
        CHECK(strstr(fu_stock_file_lines[1], "erases") && strstr(fu_stock_file_lines[1], "settings") && strstr(fu_stock_file_lines[2], "keys")
              && strstr(fu_stock_file_lines[2], "channels stay"), "back to the stock: or what a file past sector 9 takes from the older layout");
        CHECK(strstr(fu_stock_lines[3], "version it had before") && strstr(fu_stock_keep_lines[3], "version it had before")
              && strstr(fu_stock_file_lines[3], "version it had before"), "back to the stock: and which version to take");
        for (unsigned i = 0; i < FU_STOCK_LINES; i++) CHECK(strlen(fu_stock_keep_lines[i]) <= 35 && strlen(fu_stock_file_lines[i]) <= 35, "back to the stock: a line fits");
    }
    printf("test_fwupdate: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
