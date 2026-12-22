/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the USB serial port's RTS rule (rtsrule.h, docs/protocol.md 6.5). */
#include <stdio.h>
#include "rtsrule.h"
#include "txpolicy.h"
#include "txprotect.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* dead-settings-2: PTT on RTS meets the TX lock, the watt limit and the SWR trip as every key request
 * does.  The fork's chain (CatDriver_PTTKeyPressed, CatDriver_CatEnableTX, RadioManagement_Request_TxOn)
 * doesn't build on the host; this is its order: the RTS rule, then the TX policy's check (TX lock),
 * then the protections' answer, with the RTS key as a key request (CatDriver_CatPttActive) so a trip's
 * latch holds while RTS stays high. */
static txpr_t pr;
static txpr_in_t pin;
static txpr_out_t pout;
static void ptick(unsigned n) { while (n--) { pin.clock++; txpr_tick(&pr, &pin, &pout); } }
static void pfresh(void)
{
    txpr_init(&pr, TXPR_PMR171, TXPR_ANY_VARIANT);
    pin = (txpr_in_t){ .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380,
                       .freq_hz = 14200000u, .swr_threshold = 3, .tot_s = 60, .temp_limit_c = 70, .dt_ms = 10,
                       .watt_w = TXPR_WATT_HF_DEFAULT };   /* watt-protect: always on, the store's default */
    ptick(1);
}
static int rts_keys(const txp_settings_t *s, bool rts)
{
    if (!rtsrule_ptt(true, rts)) return 0;
    pin.key_req = 1;
    ptick(1);
    return txp_check(s, 14200000u, TXP_MODE_USB) == TXP_OK && txpr_keyup(&pr) == TXPR_OK;
}
static void result(float swr, float fwd_w, unsigned n)
{
    pin.swr_new = 1; pin.swr = swr; pin.fwd_w = fwd_w;
    while (n--) ptick(1);
    pin.swr_new = 0;
}
static void test_rts_tx(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    pfresh();
    CHECK(rts_keys(&s, true), "RTS with TX lock off: no key-up");
    CHECK(txp_set_tx_lock(&s, true) == TXP_OK && !rts_keys(&s, true), "RTS with TX lock on: keyed");
    txp_set_tx_lock(&s, false);

    pfresh(); pin.watt_w = 21;
    CHECK(rts_keys(&s, true), "RTS, watt limit on, under it: no key-up");
    pin.keyed = 1; result(1.0f, 24.3f, 25);
    CHECK(pout.unkey && pout.pa_off && pout.tripped == TXPR_WATT_HIGH, "RTS keyed over the watt limit: no trip");
    pin.keyed = 0; ptick(1);
    CHECK(!rts_keys(&s, true) && txpr_keyup(&pr) == TXPR_WATT_HIGH, "RTS still high after a watt trip: keyed again");

    pfresh();
    CHECK(rts_keys(&s, true), "RTS, SWR fine: no key-up");
    pin.keyed = 1; result(3.5f, 5.0f, 25);
    CHECK(pout.unkey && pout.pa_off && pout.tripped == TXPR_VSWR_HIGH, "RTS keyed at SWR 3.5: no trip");
    pin.keyed = 0; ptick(1);
    CHECK(!rts_keys(&s, true) && txpr_keyup(&pr) == TXPR_VSWR_HIGH, "RTS still high after an SWR trip: keyed again");
}

int main(void)
{
    struct rtsrule r;

    /* an opening: one request raising DTR and RTS together keys nothing, held or not */
    rtsrule_init(&r);
    CHECK(!rtsrule_lines(&r, true, true, 1000), "open with RTS high keyed");
    CHECK(!rtsrule_lines(&r, true, true, 5000), "RTS held from the opening keyed");
    CHECK(rtsrule_open(&r), "open not seen");

    /* a session with no frame for RTSRULE_IDLE_MS is idle: closed as DTR falling (HUPCL off) */
    rtsrule_init(&r);
    CHECK(!rtsrule_idle(&r, 0, 100000), "idle without a HELLO");
    (void)rtsrule_lines(&r, true, false, 100);
    rtsrule_hello(&r);
    CHECK(!rtsrule_idle(&r, 1000, 1000 + RTSRULE_IDLE_MS - 1), "idle at 4999 ms");
    CHECK(rtsrule_idle(&r, 1000, 1000 + RTSRULE_IDLE_MS), "not idle at 5000 ms");
    CHECK(!rtsrule_idle(&r, 0xFFFFF000u, 0xFFFFF000u + RTSRULE_IDLE_MS - 1), "idle early across the tick wrap");
    CHECK(rtsrule_idle(&r, 0xFFFFF000u, 0xFFFFF000u + RTSRULE_IDLE_MS), "not idle across the tick wrap");
    CHECK(!rtsrule_idle(&r, 1001, 1000), "idle with a packet stamped 1 ms after now");
    CHECK(!rtsrule_idle(&r, 0, 0xFFFFFFFFu), "idle with a packet stamped 1 ms after now, across the wrap");
    rtsrule_close(&r);
    CHECK(!rtsrule_idle(&r, 1000, 100000), "idle after the close");

    /* an opening in two requests (DTR, then RTS soon after): still no key */
    rtsrule_init(&r);
    CHECK(!rtsrule_lines(&r, true, false, 100), "DTR alone keyed");
    CHECK(!rtsrule_lines(&r, true, true, 100 + RTSRULE_SETTLE_MS - 1), "RTS 499 ms after DTR keyed");
    CHECK(!rtsrule_lines(&r, true, true, 100 + 4000), "a repeat of the early rise keyed");
    CHECK(!rtsrule_lines(&r, true, false, 4200), "RTS low keyed");
    CHECK(rtsrule_lines(&r, true, true, 4300), "a late rise after the early one did not key");

    /* a late rise: Hamlib-style, open, lower RTS, key later */
    rtsrule_init(&r);
    (void)rtsrule_lines(&r, true, true, 0);
    CHECK(!rtsrule_lines(&r, true, false, 20), "RTS lowered after opening keyed");
    CHECK(rtsrule_lines(&r, true, true, RTSRULE_SETTLE_MS), "a rise at exactly 500 ms did not key");
    CHECK(rtsrule_lines(&r, true, true, 9000), "RTS held high unkeyed");
    /* a fall unkeys at once */
    CHECK(!rtsrule_lines(&r, true, false, 9001), "RTS falling did not unkey");
    CHECK(rtsrule_lines(&r, true, true, 9100), "a second late rise did not key");
    CHECK(!rtsrule_lines(&r, false, true, 9101), "DTR falling did not unkey");
    CHECK(!rtsrule_keyed(&r) && !rtsrule_open(&r), "closed port still keyed or open");

    /* DTR low: RTS alone never keys, early or late */
    rtsrule_init(&r);
    CHECK(!rtsrule_lines(&r, false, true, 100), "RTS with DTR low keyed");
    CHECK(!rtsrule_lines(&r, false, false, 2000), "RTS low with DTR low keyed");
    CHECK(!rtsrule_lines(&r, false, true, 4000), "late RTS with DTR low keyed");
    /* and DTR rising later with RTS high is an opening, not a key */
    CHECK(!rtsrule_lines(&r, true, true, 6000), "DTR rising with RTS high keyed");

    /* a HELLO seen: RTS keys nothing until DTR falls, and a keyed RTS drops */
    rtsrule_init(&r);
    (void)rtsrule_lines(&r, true, false, 0);
    CHECK(rtsrule_lines(&r, true, true, 800), "late rise before HELLO did not key");
    rtsrule_hello(&r);
    CHECK(!rtsrule_keyed(&r), "HELLO did not unkey");
    CHECK(!rtsrule_lines(&r, true, true, 900), "RTS held after HELLO keyed");
    CHECK(!rtsrule_lines(&r, true, false, 1000), "RTS low after HELLO keyed");
    CHECK(!rtsrule_lines(&r, true, true, 3000), "a late rise after HELLO keyed");
    /* the port closes and opens again: the HELLO is forgotten, the rule starts over */
    (void)rtsrule_lines(&r, false, false, 4000);
    CHECK(!rtsrule_lines(&r, true, true, 5000), "reopening keyed");
    CHECK(!rtsrule_lines(&r, true, false, 5010), "lowering after reopening keyed");
    CHECK(rtsrule_lines(&r, true, true, 5600), "a late rise after reopening did not key");

    /* the port gone (USB unplugged): as both lines falling */
    rtsrule_close(&r);
    CHECK(!rtsrule_keyed(&r) && !rtsrule_open(&r), "close left it keyed or open");

    /* the settle time across the tick counter's wrap */
    rtsrule_init(&r);
    (void)rtsrule_lines(&r, true, false, 0xFFFFFF00u);
    CHECK(!rtsrule_lines(&r, true, true, 0xFFFFFF00u + 499u), "wrap: 499 ms keyed");
    (void)rtsrule_lines(&r, true, false, 0xFFFFFF00u + 499u);
    CHECK(rtsrule_lines(&r, true, true, 0xFFFFFF00u + 500u), "wrap: 500 ms did not key");

    /* dead-settings: PTT by USB RTS: off never keys; RTS falling, the port closing or a HELLO unkeys at once */
    rtsrule_init(&r);
    (void)rtsrule_lines(&r, true, false, 1000);
    CHECK(rtsrule_lines(&r, true, true, 2000) && rtsrule_ptt(true, rtsrule_keyed(&r)), "RTS PTT on: no key");
    CHECK(!rtsrule_ptt(false, rtsrule_keyed(&r)), "RTS PTT off: keyed");
    (void)rtsrule_lines(&r, true, false, 2001);
    CHECK(!rtsrule_ptt(true, rtsrule_keyed(&r)), "RTS fell: still keyed");
    (void)rtsrule_lines(&r, true, true, 3000);
    CHECK(rtsrule_ptt(true, rtsrule_keyed(&r)), "RTS PTT on again: no key");
    rtsrule_close(&r);
    CHECK(!rtsrule_ptt(true, rtsrule_keyed(&r)), "port closed: still keyed");
    (void)rtsrule_lines(&r, true, false, 4000);
    (void)rtsrule_lines(&r, true, true, 5000);
    rtsrule_hello(&r);
    CHECK(!rtsrule_ptt(true, rtsrule_keyed(&r)), "HELLO: still keyed");

    printf("rtsrule: %d failed\n", fails);
    test_rts_tx();
    return fails != 0;
}
