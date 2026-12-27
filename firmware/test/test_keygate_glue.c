/* SPDX-License-Identifier: GPL-3.0-or-later
 * relay-rest-hf-2 (review-255b, rank 3): the real key-up gate, cut out of the fork's own text by the Makefile.
 * KEYGATE: pmr171_tuner_glue.c's tx_hz, rly_quiet and Pmr171Tuner_KeyGate (built as with PMR171_TUNER_RELAYS);
 * VUPATH: pmr171_txswitch_glue.c's row and Pmr171TxSwitch_VuPath.  Over the real engine (tuner.c, txswitch.c).
 * Stubbed: RadioManagement_GetTXDialFrequency (the TX VFO in split: RadioManagement's choice, not cut here),
 * XIT, the CW offset, the expanders' rest write and the bus, the probe, and recall_due (its hz is recorded).
 * The gate runs only on receive to TX (radio_management.c, SwitchTxRx), so every check here is in receive.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tuner.h"
#include "txswitch.h"
#include "pmr171_tuner_glue.h"

static int fails, checks;
#define CHECK(x, ...) do { checks++; if (!(x)) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* review-255b rank 2; relay-vuhf (the owner's yes, 22 Dec 2026): a V/UHF key-up no longer waits while the HF
 * relays move or settle (rly_quiet), and is never refused as LATE for them.  1: the checks of the old behaviour. */
#define VU_WAITS_FOR_HF_RELAYS 0
#define VU_BUSY_RESULT (VU_WAITS_FOR_HF_RELAYS ? PMR171_TUNER_WAIT : PMR171_TUNER_GO)

_Static_assert(PMR171_TUNER_GO == (int)TUN_GATE_GO && PMR171_TUNER_WAIT == (int)TUN_GATE_WAIT &&
               PMR171_TUNER_LATE == (int)TUN_GATE_LATE, "the gate's values");

/* ---- the TX switch glue's world ---- */
static uint8_t pmr171_rfpath_model = TXSW_PMR171;
static uint8_t Pmr171TxSwitch_Model(void) { return pmr171_rfpath_model; }   /* #318: as the glue's */
#include VUPATH

/* ---- the tuner glue's world ---- */
enum { TRX_MODE_RX, TRX_MODE_TX };
static struct { uint8_t txrx_mode; } ts;
static uint32_t dial_hz;
static int32_t xit_hz, cw_hz, recall_hz;
static uint32_t RadioManagement_GetTXDialFrequency(void) { return dial_hz; }
static int32_t Pmr171UiKeys_XitHz(void) { return xit_hz; }
static int32_t Pmr171TxCarrier_CwOffset(uint32_t hz) { (void)hz; return cw_hz; }
#define TUN_RELAYS_ON 1
static tun_t tn;
static tun_rly_t rly;
static tun_rly_clk_t rly_clk;
static tun_kwait_t kwait;
static uint8_t inited, tuning, pend_start, recall;
static uint32_t last_ms;
static struct { uint8_t rest_due; } pmr171_expanders;
static unsigned rest_writes;
static int expander_relay_rest(void *e) { (void)e; rest_writes++; return 1; }   /* the write fails: still due */
static int Pmr171Codec_BusFree(void) { return 1; }
static _Bool rly_probe(void *ctx) { (void)ctx; return 0; }   /* rows 5 and 6 silent: no retry round */
static int rows_up = 1;          /* relay-follow: rows 5 and 6 started */
static unsigned restarts;
static int expander_relay_rows(void *e) { (void)e; return rows_up; }
static int expander_relay_restart(void *e) { (void)e; restarts++; return 1; }   /* still silent */
static int pins_bad;             /* relay-follow-2: expander_relay_mismatch */
static int expander_relay_mismatch(void *e) { (void)e; return pins_bad; }
static int no_row;               /* relay-follow-2: no relay wiring row (wiring() NULL) */
static const void *wiring(void) { return no_row ? NULL : (const void *)&rows_up; }
static int recall_due(uint32_t hz) { recall_hz = (int32_t)hz; return recall; }
#include KEYGATE

/* the relays: known (at rest, quiet), unknown (writes stopped, DEAD), or a retry round under way (busy) */
enum { KNOWN, UNKNOWN, BUSY, SETTLING };
static void relays(int s)
{
    memset(&rly, 0, sizeof rly);
    tun_rly_startup(&rly, tun_layout(TUN_PMR171, 0)->rly);
    if (s == UNKNOWN) rly.known = 0, rly.failed = TUN_RLY_DEAD;
    if (s == BUSY) rly.known = 0, rly.failed = TUN_RLY_FALLBACK;
    if (s == SETTLING) rly.quiet_ms = 0;
    memset(&rly_clk, 0, sizeof rly_clk);
    memset(&kwait, 0, sizeof kwait);
    pmr171_expanders.rest_due = 0;
    inited = 1, tuning = pend_start = recall = 0, recall_hz = -1;
    ts.txrx_mode = TRX_MODE_RX;
}
static int key(uint32_t dial, int32_t xit, int32_t cw)
{
    dial_hz = dial, xit_hz = xit, cw_hz = cw;
    return Pmr171Tuner_KeyGate();
}
/* asks again every 100 ms (under TUN_KEY_GAP_MS) while it waits, 100 tries at most; *ms: the time it took */
static int key_on(uint32_t dial, uint32_t *ms)
{
    const uint32_t t0 = last_ms;
    int r = key(dial, 0, 0);
    for (unsigned n = 0; r == PMR171_TUNER_WAIT && n < 100u; n++) {
        last_ms += 100u;
        r = key(dial, 0, 0);
    }
    *ms = last_ms - t0;
    return r;
}

int main(void)
{
    tn.cfg.settle_ms = 50u;
    last_ms = 1000u;

    /* HF and V/UHF key-ups with the relays not known */
    relays(UNKNOWN);
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_UNKNOWN && !kwait.on, "HF, relays not known: refused");
    pins_bad = 1;   /* relay-follow-2 (#283 review, medium 2): rows 5, 6 keep reading back wrong */
    relays(UNKNOWN);
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_PINS && !kwait.on, "HF, relay rows not reading back: its own reason");
    relays(UNKNOWN);
    CHECK(key(145500000u, 0, 0) == PMR171_TUNER_GO, "V/UHF, relay rows not reading back: keys as before");
    pins_bad = 0;
    relays(UNKNOWN);
    CHECK(Pmr171TxSwitch_VuPath(145500000u) && key(145500000u, 0, 0) == PMR171_TUNER_GO,
          "V/UHF, relays not known: keys");
    relays(UNKNOWN);
    inited = 0;
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_GO, "HF, no tuner set up, no rest due: keys");

    /* a rest write due (and failing) */
    relays(KNOWN);
    pmr171_expanders.rest_due = 1, rest_writes = 0;
    CHECK(key(7074000u, 0, 0) == PMR171_TUNER_UNKNOWN && rest_writes == 1, "HF, a rest write due: written again, refused");
    CHECK(key(432100000u, 0, 0) == PMR171_TUNER_GO && rest_writes == 2, "V/UHF, a rest write due: written again, keys");

    /* relay-follow (#255 review, 1): rows 5 and 6 not started (a start-up NACK): the key-up check starts them again */
    relays(KNOWN);
    rows_up = 0, restarts = 0, no_row = 1;   /* relay-follow-2 (low 2): no relay row: nothing written again */
    CHECK(key(145500000u, 0, 0) == PMR171_TUNER_GO && restarts == 0, "V/UHF, no relay row: no restart");
    no_row = 0;
    CHECK(key(145500000u, 0, 0) == PMR171_TUNER_GO && restarts == 1, "V/UHF, rows not started: started again, keys");
    rows_up = 1;
    CHECK(key(145500000u, 0, 0) == PMR171_TUNER_GO && restarts == 1, "V/UHF, rows started: no restart");

    /* split: the TX VFO decides (RadioManagement_GetTXDialFrequency's value) */
    relays(UNKNOWN);
    CHECK(key(14074000u, 0, 0) == PMR171_TUNER_UNKNOWN, "split, TX VFO on HF: refused");
    relays(UNKNOWN);
    CHECK(key(144300000u, 0, 0) == PMR171_TUNER_GO, "split, TX VFO on V/UHF: keys");

    /* XIT across the path edges: HF ends 73.999999 MHz, V/UHF starts 118 MHz */
    relays(UNKNOWN);
    CHECK(!Pmr171TxSwitch_VuPath(117998000u) && key(117998000u, 3000, 0) == PMR171_TUNER_GO,
          "XIT from no path onto V/UHF: keys");
    relays(UNKNOWN);
    CHECK(key(118001000u, -3000, 0) == PMR171_TUNER_UNKNOWN, "XIT from V/UHF onto no path: not V/UHF, refused");
    relays(UNKNOWN);
    CHECK(key(73999000u, 2000, 0) == PMR171_TUNER_UNKNOWN, "XIT off HF onto no path: refused");
    /* the CW offset across 118 MHz, as tx_hz adds it (review-255b rank 3: the switch checks the dial without it) */
    relays(UNKNOWN);
    CHECK(key(117999500u, 0, 700) == PMR171_TUNER_GO, "CW offset onto V/UHF: keys");
    relays(UNKNOWN);
    CHECK(key(118000300u, 0, -700) == PMR171_TUNER_UNKNOWN, "CW offset off V/UHF: refused (the safe direction)");

    /* replaces test_tuner's "keyed, XIT not added again": in receive, XIT and the CW offset are added once each,
     * and the recall check gets that frequency */
    relays(KNOWN);
    CHECK(key(14200000u, 500, 700) == PMR171_TUNER_GO && recall_hz == 14201200, "receive: XIT and CW added once (%ld)",
          (long)recall_hz);

    /* HF relays known and quiet; the recall for the TX frequency still due: wait, then LATE */
    relays(KNOWN);
    recall = 1;
    uint32_t ms;
    const uint32_t wait = tun_key_wait_ms(rly.map, tn.cfg.settle_ms);
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_WAIT && kwait.on, "HF, a recall due: waits");
    CHECK(key_on(14200000u, &ms) == PMR171_TUNER_LATE && !kwait.on && ms >= wait && ms < wait + 100u,
          "HF, a recall due past the wait: LATE (%lu ms)", (unsigned long)ms);

    /* V/UHF while the HF relays move (a retry round) or settle: keys (relay-vuhf; VU_WAITS_FOR_HF_RELAYS) */
    relays(BUSY);
    CHECK(key(145500000u, 0, 0) == VU_BUSY_RESULT, "V/UHF, HF relays moving: %s",
          VU_WAITS_FOR_HF_RELAYS ? "waits" : "keys");
    relays(SETTLING);
    CHECK(key(145500000u, 0, 0) == VU_BUSY_RESULT, "V/UHF, HF relays settling: %s",
          VU_WAITS_FOR_HF_RELAYS ? "waits" : "keys");
    relays(BUSY);
    CHECK(key_on(145500000u, &ms) == (VU_WAITS_FOR_HF_RELAYS ? PMR171_TUNER_LATE : PMR171_TUNER_GO),
          "V/UHF, HF relays still moving: %s (%lu ms)", VU_WAITS_FOR_HF_RELAYS ? "LATE past the wait" : "keys",
          (unsigned long)ms);
    relays(BUSY);
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_WAIT, "HF, relays moving: waits");
    /* relay-vuhf: an HF key-up waiting, then the TX moved to V/UHF: keys, and the wait ends */
    CHECK(kwait.on && key(145500000u, 0, 0) == PMR171_TUNER_GO && !kwait.on,
          "relay-vuhf: HF waiting, then V/UHF: keys, the wait ends");
    relays(SETTLING);
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_WAIT, "relay-vuhf: HF, relays settling: waits");
    /* relay-vuhf: the recall wait is the HF tuner's too: a V/UHF key-up never waits for it */
    relays(KNOWN);
    recall = 1;
    CHECK(key(145500000u, 0, 0) == PMR171_TUNER_GO && !kwait.on, "relay-vuhf: V/UHF, an HF recall due: keys");
    CHECK(key(14200000u, 0, 0) == PMR171_TUNER_WAIT, "relay-vuhf: HF, a recall due: still waits");

    printf("keygate glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
