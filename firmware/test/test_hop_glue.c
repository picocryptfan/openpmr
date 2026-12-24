/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_hop_glue: Pmr171Hop_FrameRx, cut out of the fork's pmr171_hop_glue.c by the Makefile, with the real
 * hopsync and crypt: a sync burst's tag is checked with interrupts on, and the clock the retune interrupt reads
 * changes only while they are off. The HMAC is watched on its way through (spy_hmac). */
#include <stdio.h>
#include <string.h>
#include "crypt.h"
#include "hopsync.h"
#include "hoprun.h"

static hs_clock_t clk, seen;                  /* the live clock; as it was when interrupts were last on */
static int masked, hmacs, hmacs_masked, torn, offs;
static void look(void) { if (memcmp(&clk, &seen, sizeof clk)) torn++; }

static void spy_hmac(uint8_t mac[64], const uint8_t *key, size_t klen, const uint8_t *msg, size_t len)
{
    hmacs++;
    if (masked) hmacs_masked++;
    else look();                              /* an interrupt here still reads the old clock, whole */
    crypt_hmac_sha512(mac, key, klen, msg, len);
}
#define crypt_hmac_sha512 spy_hmac
#include "../hop/hopsync.c"
#undef crypt_hmac_sha512

static void __disable_irq(void) { look(); masked = 1; offs++; }
static void __enable_irq(void) { seen = clk; masked = 0; }

static hoprun_t run;
static uint8_t rkey[32];
static uint16_t rdv, kid = 0x1234;
static volatile uint8_t running;
static uint64_t tick;
static uint64_t Pmr171Crypt_TickUs(void) { return tick; }
#include HOPFNS

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

#define T0 5000000000ull
static uint8_t fr[HS_FRAME_MAX];
static size_t fn;

static void start(uint64_t slot)
{
    static const uint8_t master[32] = { 7, 1, 2, 3 };
    memset(&clk, 0, sizeof clk);
    hs_init(&clk, HOP_TIME_AUTO, HOP_DEF_RATE, HOP_DEF_HOLD_S);
    seen = clk;
    CHECK(hs_rendezvous(master, 50, rkey, &rdv) == 0);
    run.clk = &clk; run.ch = rdv; running = 1; tick = T0;
    fn = hs_burst_build(rkey, kid, slot, HOP_DEF_RATE, HS_SRC_GPS, "VE1ABC", fr, sizeof fr);
    CHECK(fn > 20u);
    masked = hmacs = hmacs_masked = torn = offs = 0;
}

int main(void)
{
    /* a good burst: taken as hs_burst_rx takes it */
    start(4000000u);
    hs_clock_t want = clk;
    CHECK(hs_burst_rx(&want, rkey, kid, fr, fn, T0) == 1 && want.have_ref);
    hmacs = hmacs_masked = torn = 0;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    CHECK(hmacs == 1 && hmacs_masked == 0);   /* the tag: interrupts on */
    look();
    CHECK(torn == 0 && !masked && offs == 1); /* the clock: only while off, and on again after */
    CHECK(clk.have_ref && clk.ref_off == want.ref_off && clk.ref_tick == want.ref_tick && clk.burst_slot == want.burst_slot
          && clk.burst_until == want.burst_until && clk.off[HS_SRC_BURST] == want.off[HS_SRC_BURST] && clk.burst_bad == 0u);

    /* the same one again: old, nothing moves */
    want = clk;
    tick += 1000000u;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    look();
    CHECK(hmacs == 2 && hmacs_masked == 0 && torn == 0 && !masked && clk.ref_tick == want.ref_tick && clk.set_tick == want.set_tick);

    /* a wrong tag under the net's key id: counted, nothing else, interrupts on for its HMAC */
    start(4000000u);
    fr[fn - 1u] ^= 1u;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    look();
    CHECK(hmacs == 1 && hmacs_masked == 0 && torn == 0 && !masked);
    CHECK(clk.burst_bad == 1u && !clk.have_ref && !clk.have[HS_SRC_BURST]);

    /* not hopping, or on another channel: not looked at */
    start(4000000u);
    running = 0;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    running = 1; run.ch = (uint16_t)(rdv + 1u);
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    CHECK(hmacs == 0 && offs == 0 && !clk.have_ref);

    printf("test_hop_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
