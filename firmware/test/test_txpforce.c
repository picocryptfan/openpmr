/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/txprotect/txpforce.h, the forced readings of the test-only image
 * firmware-pmr171-protect (tx-plan section 3 F): each forced value refuses with its text on
 * a press, and no press reaches TX. The harness does what pmr171_txprotect_glue.c does under
 * PMR171_PROTECT_FORCED: the model through txpf_model, the readings through txpf_apply, each
 * shown refusal through txpf_shown; a press switches to TX only on TXPR_OK, as
 * RadioManagement_SwitchTxRx does with Pmr171TxProtect_KeyUp.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "txpforce.h"
#include "txrefuse.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define MODEL_UNSET 0xFFu   /* PMR171_RFPATH_MODEL_UNSET (pmr171_rfpath_glue.h) */

static txpr_t p;
static txpf_t f;
static txpr_in_t real;          /* the radio's own readings */
static uint8_t model_set;
static unsigned switched;       /* presses that would have switched to TX */
static uint32_t clk;

static void fresh(void)
{
    txpf_init(&f);
    model_set = 0xFEu;          /* not set up yet */
    switched = 0;
    real = (txpr_in_t){
        .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1200,
        .freq_hz = 7165000u, .swr_threshold = 3, .tot_s = 60, .dt_ms = 10,
        .fwd_w = 0.0f, .watt_w = TXPR_WATT_HF_DEFAULT,
        .temp_limit_c = TXPR_TEMP_DEFAULT,
    };
}

static txpr_reason_t tick(_Bool forced)
{
    const uint8_t m = forced ? txpf_model(&f, TXPR_PMR171, MODEL_UNSET) : TXPR_PMR171;
    if (m != model_set) {
        txpr_init(&p, m, TXPR_ANY_VARIANT);
        model_set = m;
    }
    txpr_in_t in = real;
    in.clock = ++clk;
    if (forced)
        txpf_apply(&f, &in);
    txpr_out_t out;
    txpr_tick(&p, &in, &out);
    CHECK(!out.unkey && !out.pa_off && !out.power_min && out.tripped == TXPR_OK,
          "unkeyed: no trip action (case %u)", f.c);
    return txpr_keyup(&p);
}

/* one press: the key request's tick, the gate, the text shown, the release */
static txpr_reason_t press(void)
{
    real.key_req = 1;
    tick(1);
    const txpr_reason_t r = txpr_keyup(&p);
    if (r == TXPR_OK)
        switched++;
    else
        txpf_shown(&f, r);
    real.key_req = 0;
    tick(1);
    return r;
}

static void test_baseline(void)
{
    fresh();
    tick(0); tick(0);
    CHECK(tick(0) == TXPR_OK, "the real readings alone allow a key-up: each refusal below is its forced value's");
}

static void test_five_presses(uint32_t hz, const char *band)
{
    static const char *const text[TXPF_COUNT] = {
        "HIGH_TEMP", "HIGH_TEMP", "LOW_VOLTAGE", "HIGH_VOLTAGE", "NO TX: MODEL" };
    fresh();
    real.freq_hz = hz;
    tick(1);
    for (unsigned c = 0; c < TXPF_COUNT; c++) {
        CHECK(f.c == c, "%s: press %u runs case %u", band, c + 1, f.c);
        const txpr_reason_t r = press();
        CHECK(r == txpf_expect(c), "%s: case %u refuses with %d, not %d", band, c, (int)txpf_expect(c), (int)r);
        CHECK(strcmp(txpr_text(r), text[c]) == 0, "%s: case %u shows \"%s\", not \"%s\"", band, c, text[c], txpr_text(r));
        CHECK(f.seen[c] == (uint8_t)txpf_expect(c), "%s: case %u recorded %u", band, c, f.seen[c]);
    }
    CHECK(switched == 0, "%s: no press switches to TX (%u did)", band, switched);
    CHECK(f.c == TXPF_PA_71 && f.shown == TXPF_COUNT, "%s: five refusals, back to the first case", band);
    CHECK(press() == TXPR_HIGH_TEMP && switched == 0, "%s: the sixth press starts again at PA 71 degC", band);
}

static void test_user_limit(void)
{
    fresh();
    real.temp_limit_c = 50;     /* PA TEMP LIMIT set to 50 degC */
    real.temp_c = 44;           /* 6 under it: the next case clears the hot state */
    CHECK(tick(0) == TXPR_OK, "44 degC under a 50 degC limit allows a key-up");
    f.c = TXPF_PA_LIMIT;
    CHECK(press() == TXPR_HIGH_TEMP, "PA at the user's 50 degC refuses");
    CHECK(press() == TXPR_LOW_VOLTAGE, "then 5.50 V refuses as itself: 44 degC clears the hot state");
    CHECK(switched == 0, "no press switches to TX");
}

static void test_limits_of_the_row(void)
{
    /* the real PA within 6 degC of the limit keeps the hot state: the battery case then shows HIGH_TEMP */
    fresh();
    real.temp_c = 66;
    tick(1);
    press(); press();
    CHECK(press() == TXPR_HIGH_TEMP && f.seen[TXPF_BAT_LOW] == TXPR_HIGH_TEMP,
          "66 degC under a 70 degC limit: the battery case is hidden, so the device row needs the PA at 64 degC or below");
    CHECK(switched == 0, "no press switches to TX");
    /* a case never makes a reading better: an unknown PA temperature still refuses in the battery cases */
    fresh();
    real.temp_known = 0;
    f.c = TXPF_BAT_LOW;
    CHECK(press() == TXPR_NO_TEMP, "no PA reading: refused as before");
    CHECK(press() == TXPR_NO_TEMP, "no PA reading: refused as before (18.01 V)");
    CHECK(switched == 0, "no press switches to TX");
}

/* fix-73-1 (Aram's review of e7b98bc1, point 1): the press through the real RadioManagement_Request_TxOn,
 * cut out of radio_management.c (REQ_FRAG), built as the image is (receive only, forced) and as the plain
 * receive-only image. The glue's KeyUp and the showing part of its tick are copied here over the real state. */
#define TXSW_BY_OTHER 0
#define MU_END_TX 0
static struct { _Bool ptt_req; } ts;
static uint8_t tx_by;
__attribute__((unused)) static _Bool tx_refused;         /* fix-366-4: test_stopkeys */
static unsigned ipsr;                                   /* 0: the main loop; else an interrupt */
static unsigned __get_IPSR(void) { return ipsr; }
static int Pmr171Music_End(int why) { (void)why; return 0; }
static unsigned rx_only_refusals, keyups, rx_only_notes, ptt_set;
static uint8_t noted;
static void Pmr171TxPolicy_RxOnlyRefuse(void) { rx_only_refusals++; }
__attribute__((unused)) static int RadioManagement_TxStale(void) { return 0; }   /* page-roll: test_stopkeys */
static void Pmr171TxRefuse_Note(uint8_t r) { noted = r; if (r == TXR_RX_ONLY) rx_only_notes++; }
static txpr_reason_t pend;
static _Bool shown;
__attribute__((unused)) /* unused before fix-73-1: the test then fails, not its build */
static int Pmr171TxProtect_KeyUp(void)                  /* as pmr171_txprotect_glue.c, unkeyed */
{
    keyups++;
    const txpr_reason_t r = txpr_keyup(&p);
    if (r != TXPR_OK && !shown)
        pend = r;
    return (int)r;
}
static txpr_reason_t glue_tick(void)                    /* as Pmr171TxProtect_Tick: the forced tick, then the text */
{
    tick(1);
    if (!real.key_req && pend == TXPR_OK)
        shown = 0;
    if (pend == TXPR_OK)
        return TXPR_OK;
    const txpr_reason_t r = pend;
    txpf_shown(&f, r);
    pend = TXPR_OK;
    shown = 1;
    return r;
}
#define PMR171_BOARD 1
#define PMR171_RX_ONLY 1
#define PMR171_PROTECT_FORCED 1
#define RadioManagement_Request_TxOn req_forced
#include REQ_FRAG
#undef RadioManagement_Request_TxOn
#undef PMR171_PROTECT_FORCED
#define RadioManagement_Request_TxOn req_rx_only
#include REQ_FRAG
#undef RadioManagement_Request_TxOn

/* one mic press through Request_TxOn: held over a tick (the text shows), then released */
static txpr_reason_t press_real(void (*req)(void))
{
    real.key_req = 1;
    ts.ptt_req = 0;
    req();
    ptt_set += ts.ptt_req;
    const txpr_reason_t r = glue_tick();
    real.key_req = 0;
    glue_tick();
    return r;
}

static void fresh_real(void)
{
    fresh();
    rx_only_refusals = keyups = rx_only_notes = ptt_set = 0;
    pend = TXPR_OK;
    shown = 0;
    ipsr = 0;
    glue_tick();                                        /* the main loop ran before the press */
}

static void test_request_txon(void)
{
    fresh_real();
    for (unsigned c = 0; c < TXPF_COUNT; c++) {
        const txpr_reason_t r = press_real(req_forced);
        CHECK(r == txpf_expect(c), "Request_TxOn: press %u shows %u, not %u", c + 1, r, txpf_expect(c));
        CHECK(noted == txr_from_txpr(txpf_expect(c)), "Request_TxOn: press %u tells the links %u, not %u",
              c + 1, noted, txr_from_txpr(txpf_expect(c)));
        CHECK(f.seen[c] == txpf_expect(c), "Request_TxOn: case %u recorded %u", c + 1, f.seen[c]);
    }
    CHECK(keyups == TXPF_COUNT, "Request_TxOn asks the protection once a press (%u for %u)", keyups, TXPF_COUNT);
    CHECK(rx_only_notes == 0, "the receive-only note never covers the protection's text (%u)", rx_only_notes);
    CHECK(rx_only_refusals == TXPF_COUNT && ptt_set == 0, "every press refused: %u refusals, ptt_req set %u times",
          rx_only_refusals, ptt_set);
    CHECK(f.c == TXPF_PA_71, "after five presses the cases start again (%u)", f.c);

    fresh_real();                                       /* a request from an interrupt: the state isn't touched */
    ipsr = 11;
    press_real(req_forced);
    CHECK(keyups == 0 && rx_only_notes == 1 && ptt_set == 0 && f.c == TXPF_PA_71,
          "from an interrupt: receive-only note, no protection asked (%u), no case moved (%u)", keyups, f.c);

    fresh_real();                                       /* the plain receive-only image: as before */
    press_real(req_rx_only);
    CHECK(keyups == 0 && rx_only_notes == 1 && noted == TXR_RX_ONLY && ptt_set == 0,
          "receive-only image: its own note, no protection asked (%u)", keyups);
}

int main(void)
{
    test_request_txon();
    test_baseline();
    test_five_presses(7165000u, "40 m");
    test_five_presses(145500000u, "2 m");
    test_user_limit();
    test_limits_of_the_row();
    printf("txpforce: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
