/* vubench: the bench-only V/UHF image over the real TX switch.
 * test_txrxswitch.c's frame (RadioManagement_SwitchTxRx as built, the whole of pmr171_txswitch_glue.c) with
 * PMR171_VU_BENCH set as the Makefile's target gives it.  Built twice more: with made-up meter numbers (VUB_FILLED), and
 * with the switch off (test_vubench_off), where every V/UHF frequency must be refused with 57. */
#include <stdint.h>
#include <string.h>
#include "rfp_board.h"
#include "vubench.h"

static uint8_t set_step = 1u;               /* the power step set */
static rfp_board_t pmr171_board;            /* the board found at start-up */
static uint8_t RadioManagement_PowerStepSet(void) { return set_step; }
static uint8_t RadioManagement_PowerStepUse(uint8_t s) { return s; }
static void Board_SetPaBiasValue(uint16_t v);
#define main txrx_main
#include "test_txrxswitch.c"
#undef main

static void Board_SetPaBiasValue(uint16_t v)
{
    if (v == 0u) { hw.dac[1] = hw.dac[2] = 0u; }
}

/* a unit whose own numbers give the stock's keyed DAC values, as the 22 Dec check found on the bench radio:
 * vu_power + trim - 100 = 25 at index 12, vu_power - 4 + trim - 100 = 6 or 7 at 13, 2 x level = 140 and 100 */
static void unit(uint8_t range)
{
    memset(&pmr171_txcal, 0, sizeof pmr171_txcal);
    pmr171_txcal.ok = pmr171_txcal.vu_ok = 1u;
    pmr171_txcal.range = range;
    pmr171_txcal.hf_power = 23u;
    pmr171_txcal.vu_power = 36u;
    memset(pmr171_txcal.trim, 90, sizeof pmr171_txcal.trim);
    memset(pmr171_txcal.level, 50, sizeof pmr171_txcal.level);
    pmr171_txcal.trim[12] = 89u;
    pmr171_txcal.level[12] = 70u;
    pmr171_txcal.trim[13] = range ? 74u : 75u;
    pmr171_txcal.level[13] = 50u;
    pmr171_board.model = TXSW_PMR171;
    pmr171_board.a = 2u;
}

static uint8_t why(uint32_t hz, uint8_t mode)       /* a key-up asked for: 0 it keyed (then unkeyed), else the reason */
{
    df.tune_new = hz;
    ts.dmod_mode = mode;
    run(TRX_MODE_TX, false, NULL);
    const uint8_t r = ts.txrx_mode == TRX_MODE_TX ? 0u : noted;
#if PMR171_VU_BENCH
    if (!r) Pmr171VuBench_Tick();   /* a key-up lasts a millisecond at least */
#endif
    if (r) CHECK(tx_dead(), "%u: refused with %u, and something was left on: %s", hz, r, rec);
    if (!r) run(TRX_MODE_RX, false, NULL);
    CHECK(tx_dead(), "%u: TX off after", hz);
    return r;
}

#if PMR171_VU_BENCH
#define TWO  146520000u
#define SEVN 446000000u
static void ticks(uint32_t n) { while (n--) Pmr171VuBench_Tick(); }
static uint8_t rested(uint32_t hz, uint8_t mode) { ts.ptt_req = false; ticks(VUB_REST_MS + 1u); return why(hz, mode); }

static void rules(void)
{
    txsw_cal_check_t k = { .magic = TXSW_CHECK_MAGIC, .hz = TWO, .ok = 1u, .range = 1u, .vu_ok = 1u, .band_index = 12u, .computed = 1u,
                           .dac = { 0x64u, 0x8Cu } };
    CHECK(vub_open(6u, 2u, TWO, &k) == 1, "the bench radio on 2 m");
    CHECK(!vub_open(6u, 1u, TWO, &k) && !vub_open(6u, 3u, TWO, &k) && !vub_open(6u, 0u, TWO, &k), "another variant");
    CHECK(!vub_open(5u, 2u, TWO, &k) && !vub_open(3u, 2u, TWO, &k), "another model");
    CHECK(!vub_open(6u, 2u, TWO + 1u, &k), "values worked out for another frequency");
    CHECK(!vub_open(6u, 2u, TWO, NULL), "no values");
    for (unsigned c = 0; c < 2; c++) { txsw_cal_check_t b = k; b.dac[c] ^= 1u; CHECK(!vub_open(6u, 2u, TWO, &b), "DAC %u one off", c + 1u); }
    k.range = 2u; CHECK(!vub_open(6u, 2u, TWO, &k), "a range not 0 or 1");
    k.range = 1u; k.computed = 0u; CHECK(!vub_open(6u, 2u, TWO, &k), "nothing computed");
    static const struct { uint32_t hz; int in; } e[] = { { 144009999u, 0 }, { 144010000u, 1 }, { 147990000u, 1 }, { 147990001u, 0 },
        { 430009999u, 0 }, { 430010000u, 1 }, { 449990000u, 1 }, { 449990001u, 0 }, { 160000000u, 0 }, { 222000000u, 0 }, { 14200000u, 0 } };
    for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++)
        CHECK((vub_band(6u, 2u, e[i].hz) != NULL) == e[i].in, "%u: in a band %d", e[i].hz, e[i].in);
    CHECK(vub_key_ms(6u, 2u, 160000000u) == 0u && vub_key_ms(6u, 1u, TWO) == 0u, "no band: cut at once");
    CHECK(vub_step(0, 25u) == 1u && vub_step(0, 0u) == 0u && vub_step(1, 25u) == 25u, "the step");
    CHECK(vub_pa_level(5, 3u) == 3 && vub_pa_level(3, 5u) == 3 && vub_pa_level(5, 0xffu) == 5 && vub_pa_level(-1, 0u) == -1
          && vub_pa_level(5, 0u) == 0, "register 0x36's level only goes down");
    CHECK(vub_ch1(100u, 1u) == 50u && vub_ch1(100u, 2u) == 25u && vub_ch1(100u, 0u) == 100u && vub_ch1(100u, 3u) == 100u
          && vub_ch1(100u, 0xffu) == 100u, "channel 1 only goes down, to the stock's ramp values");
}

static void cut(uint32_t hz, uint32_t limit)
{
    ticks(VUB_REST_MS + 1u);
    df.tune_new = hz; ts.dmod_mode = DEMOD_FM;
    run(TRX_MODE_TX, false, NULL);
    CHECK(ts.txrx_mode == TRX_MODE_TX && hw.pa9 && !hw.pb1 && hw.dac[1] && hw.dac[2], "%u: keyed on PA9 (reason %u)", hz, noted);
    ticks(limit - 1u);
    CHECK(hw.pa9 && hw.dac[1] && !Pmr171VuBench_Cut(), "%u: still keyed at %u ms", hz, limit - 1u);
    ticks(1u);
    CHECK(!hw.pa9 && !hw.pb1 && !hw.dac[1] && !hw.dac[2] && Pmr171VuBench_Cut(), "%u: the pin and both DACs low at %u ms", hz, limit);
    hw.pa9 = 1; hw.dac[1] = 9u;     /* a key-up step that runs late */
    ticks(1u);
    CHECK(!hw.pa9 && !hw.dac[1], "%u: low again a millisecond later", hz);
    run(TRX_MODE_RX, false, NULL);  /* the main loop's unkey */
    ticks(1u);
    CHECK(tx_dead() && !Pmr171VuBench_Cut(), "%u: unkeyed", hz);
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: a key-up right after waits", hz);
    ticks(VUB_REST_MS - 2u);
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: and until 30 s are over", hz);
    ticks(1u);
    CHECK(why(hz, DEMOD_FM) == 0u, "%u: then keys (reason %u)", hz, noted);
    ts.ptt_req = true; ticks(VUB_REST_MS + 1u); ts.ptt_req = false;
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: a request held through the pause starts it over", hz);
}

static void image(void)
{
    static const uint32_t shut[] = { 118100000u, 143990000u, 144000000u, 148000000u, 160000000u, 222000000u, 300000000u, 429990000u,
                                     430000000u, 450000000u, 462600000u, 520000000u };
    unit(1u);
    df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL); run(TRX_MODE_RX, false, NULL);
    CHECK(why(TWO, DEMOD_FM) == TXR_BUSY && why(SEVN, DEMOD_FM) == TXR_BUSY, "no V/UHF key-up in the first 30 s");
    CHECK(why(7100000u, DEMOD_USB) == 0u, "HF keys at once, as before");
    for (uint8_t r = 0; r < 2u; r++)
    {
        unit(r);
        CHECK(rested(TWO, DEMOD_FM) == 0u && rested(SEVN, DEMOD_FM) == 0u, "range %u: both bands key in FM (%u)", r, noted);
        for (unsigned i = 0; i < sizeof shut / sizeof shut[0]; i++)
            CHECK(rested(shut[i], DEMOD_FM) == TXR_VU_UNKNOWN, "%u: refused with 57 (%u)", shut[i], noted);
        CHECK(rested(TWO, DEMOD_USB) == TXR_VU_MODE && rested(SEVN, DEMOD_CW) == TXR_VU_MODE, "FM only (%u)", noted);
        pmr171_board.a = 1u; CHECK(rested(TWO, DEMOD_FM) == TXR_VU_UNKNOWN, "variant 1"); pmr171_board.a = 2u;
        pmr171_board.a = RFP_BOARD_UNKNOWN; CHECK(rested(TWO, DEMOD_FM) == TXR_VU_UNKNOWN, "a board not known"); pmr171_board.a = 2u;
        pmr171_txcal.level[12]++; pmr171_txcal.trim[13]++;
        CHECK(rested(TWO, DEMOD_FM) == TXR_VU_UNKNOWN && rested(SEVN, DEMOD_FM) == TXR_VU_UNKNOWN, "a unit with other DAC values");
        unit(r);
        pmr171_txcal.ok = 0u; CHECK(rested(TWO, DEMOD_FM) == TXR_VU_UNKNOWN, "calibration not loaded");
    }
    unit(1u);
    set_step = 2u;
#ifdef VUB_FILLED
    CHECK(rested(TWO, DEMOD_FM) == 0u, "the watts known: another step keys (%u)", noted);
    cut(TWO, VUB_KEY_MS);
#else
    CHECK(rested(TWO, DEMOD_FM) != 0u && rested(SEVN, DEMOD_FM) != 0u, "the watts not known: step 1 only");
    CHECK(why(7100000u, DEMOD_USB) == 0u, "HF keeps its steps");
    set_step = 1u;
    cut(TWO, VUB_FIRST_MS);
#endif
    set_step = 1u;
    cut(SEVN, VUB_KEY_MS);

    /* no move while keyed on V/UHF, not even inside the band; HF as before */
    ticks(VUB_REST_MS + 1u);
    df.tune_new = TWO; ts.dmod_mode = DEMOD_FM; run(TRX_MODE_TX, false, NULL);
    CHECK(ts.txrx_mode == TRX_MODE_TX && !Pmr171TxSwitch_MoveRefused(TWO), "keyed where it is");
    CHECK(Pmr171TxSwitch_MoveRefused(160000000u) && Pmr171TxSwitch_MoveRefused(TWO + 5000u) && Pmr171TxSwitch_MoveRefused(SEVN)
          && Pmr171TxSwitch_MoveRefused(7100000u), "keyed on 2 m: every move is refused");
    run(TRX_MODE_RX, false, NULL);
    df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL);
    CHECK(!Pmr171TxSwitch_MoveRefused(7101000u) && Pmr171TxSwitch_MoveRefused(TWO), "keyed on HF: as before");
    ticks(5000u);
    CHECK(hw.pb1 && hw.dac[2] && !Pmr171VuBench_Cut(), "HF has no cut");
    run(TRX_MODE_RX, false, NULL);

    /* the two knobs: channel 1 halved, channel 2 as it was, and off again */
    ticks(VUB_REST_MS + 1u);
    pmr171_vub_knobs.ch1_shift = 1u;
    df.tune_new = TWO; ts.dmod_mode = DEMOD_FM; run(TRX_MODE_TX, false, NULL);
    CHECK(hw.dac[1] == 0x32u && hw.dac[2] == 0x8Cu, "channel 1 halved: %x %x", hw.dac[1], hw.dac[2]);
    run(TRX_MODE_RX, false, NULL);
    df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL);
    const unsigned hf = hw.dac[1];
    run(TRX_MODE_RX, false, NULL);
    pmr171_vub_knobs.ch1_shift = 0u;
    run(TRX_MODE_TX, false, NULL);
    CHECK(hw.dac[1] == hf, "the knob leaves HF alone");
    run(TRX_MODE_RX, false, NULL);
}
#endif

int main(void)
{
#if PMR171_VU_BENCH
    rules();
    image();
#else
    /* the switch off: every V/UHF frequency refused with 57, in FM on the very unit the bench image would open */
    unit(1u);
    unsigned n = 0;
    for (uint32_t mhz = 118u; mhz <= 520u; mhz++)
        if (mhz <= 225u || mhz >= 300u) { n++; CHECK(why(mhz * 1000000u, DEMOD_FM) == TXR_VU_UNKNOWN, "%u MHz: refused with 57 (%u)", mhz, noted); }
    CHECK(n == 108u + 221u, "%u frequencies", n);
    CHECK(why(7100000u, DEMOD_USB) == 0u, "HF keys");
#endif
    (void)txrx_main; (void)set_step;
    (void)RadioManagement_PowerStepSet; (void)RadioManagement_PowerStepUse; (void)Board_SetPaBiasValue;
    printf("vubench (switch %d): %d checks, %d failed\n", PMR171_VU_BENCH, checks, fails);
    return fails != 0;
}
