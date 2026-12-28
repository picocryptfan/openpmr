/* vubench: the bench-only V/UHF image over the real TX switch.
 * test_txrxswitch.c's frame (RadioManagement_SwitchTxRx as built, the whole of pmr171_txswitch_glue.c), here with the whole
 * of pmr171_txcarrier_glue.c too (vub_carrier.h), so a key-up's step 8 is the real one, with
 * PMR171_VU_BENCH set as the Makefile's target gives it.  Built twice more: with made-up meter numbers (VUB_FILLED), and
 * with the switch off (test_vubench_off), where every V/UHF frequency must be refused with 57. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "rfp_board.h"
#include "vubench.h"

static uint8_t set_step = 1u;               /* the power step set */
static rfp_board_t pmr171_board;            /* the board found at start-up */
static uint8_t RadioManagement_PowerStepSet(void) { return set_step; }
static uint8_t RadioManagement_PowerStepUse(uint8_t s) { return s; }
static void Board_SetPaBiasValue(uint16_t v);
static void irq(void);
static unsigned txlast_starts;
void Pmr171Meters_TxLastStart(void);
void Pmr171Meters_TxLastStart(void) { txlast_starts++; }     /* the record's own is run in test_vub_meters.c */
#define TXRX_IRQ() irq()
#define TXRX_CARRIER "vub_carrier.h"
#define TXRX_FACTOR  "vub_factor_frame.h"
#define FLAGS1_MUTE_LINEOUT_TX 0x04u
#define FLAGS2_FM_MODE_DEVIATION_5KHZ 0x02u
#if PMR171_VU_BENCH
#define CARRIER_CUT() (Pmr171VuBench_Cut() != 0)
#else
#define CARRIER_CUT() 0
#endif
#define main txrx_main
#include "test_txrxswitch.c"
#undef main

static void Board_SetPaBiasValue(uint16_t v)
{
    if (v == 0u) { hw.dac[1] = hw.dac[2] = 0u; }
}

/* SysTick inside a key-up or an unkey: irq_ms milliseconds go by at the irq_at-th place one may come (before and after each
 * write, after each other step), then irq_each at every later one */
#if PMR171_VU_BENCH
static unsigned irq_n, irq_at, irq_ms, irq_each;
static int irq_in, irq_cut;       /* irq_cut: it cut there */
/* the probe writing the two words in the middle of a key-up: at the spoil_at-th place */
extern volatile vub_if_t pmr171_vub_if;
static unsigned spoil_n, spoil_at;
static vub_if_t spoil_to;
static int spoil_gain = -1;       /* 0-255: it writes the gain byte there instead */
extern volatile vub_knobs_t pmr171_vub_knobs;
#endif
static void irq(void)
{
#if PMR171_VU_BENCH
    if (spoil_at && ++spoil_n == spoil_at) { if (spoil_gain >= 0) pmr171_vub_knobs.gain = (uint8_t)spoil_gain; else pmr171_vub_if = spoil_to; }
    if (irq_in || !irq_at) return;
    irq_in = 1;
    for (unsigned n = ++irq_n == irq_at ? irq_ms : irq_n > irq_at ? irq_each : 0u; n; n--) Pmr171VuBench_Tick();
    if (irq_n == irq_at) irq_cut = Pmr171VuBench_Cut();
    irq_in = 0;
#endif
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
    else CHECK(bk_tx(), "%u: keyed with no carrier: %s", hz, rec);
    if (!r) run(TRX_MODE_RX, false, NULL);
    CHECK(tx_dead() && !bk_tx(), "%u: TX off after", hz);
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
    CHECK(vub_pa_level(5, 0xffu) == 0 && vub_pa_level(5, 0u) == 0 && vub_pa_level(5, 8u) == 0, "register 0x36 starts at level 0");
    CHECK(vub_pa_level(5, 3u) == 3 && vub_pa_level(5, 5u) == 5 && vub_pa_level(5, 7u) == 5 && vub_pa_level(3, 5u) == 3
          && vub_pa_level(0, 7u) == 0, "and goes up to the band's own level, no further");
    CHECK(vub_pa_level(-1, 0u) == -1 && vub_pa_level(-1, 0xffu) == -1, "the band's own level not known: refused");
    const vub_band_t *two = vub_band(6u, 2u, TWO), *sevn = vub_band(6u, 2u, SEVN);
    for (unsigned s = 0; s < 256u; s++)
    {
        static const uint8_t of100[8] = { 100u, 50u, 25u, 12u, 6u, 3u, 1u, 0u };
        CHECK(vub_ch1(two, 100u, (uint8_t)s) == (s < 8u ? of100[s] : 25u) && vub_ch1(sevn, 100u, (uint8_t)s) == 100u
              && vub_ch1(NULL, 100u, (uint8_t)s) == 0u, "channel 1 with %u: 2 m a quarter unless 0 to 7, 70 cm its own", s);
        for (unsigned own = 0; own < 256u; own++)
            CHECK(vub_ch1(two, (uint16_t)own, (uint8_t)s) <= own >> (s < 2u ? s : 2u), "channel 1, %u with %u: over the last image's", own, s);
    }
    const vub_knobs_t rest = VUB_KNOBS_OFF;
    CHECK(rest.pa_level == 0xffu && rest.ch1_shift == 2u && pmr171_vub_knobs.ch1_shift == 2u, "a start gives 2");
    CHECK(rest.ch2_pct == 100u && rest.gain == 0xffu && pmr171_vub_knobs.ch2_pct == 100u && pmr171_vub_knobs.gain == 0xffu && sizeof rest == 4u
          && offsetof(vub_knobs_t, ch2_pct) == 2u && offsetof(vub_knobs_t, gain) == 3u, "a start leaves channel 2 and the gain bits alone: FF 02 64 FF");
    /* the two that only lower, at every byte, over every value they can be given */
    bk4819_vub_gain(1);
    for (unsigned k = 0; k < 256u; k++)
    {
        CHECK(vub_knobs_ok((uint8_t)k, 0xffu) == (k <= 100u) && vub_knobs_ok(100u, (uint8_t)k) == (k <= 7u || k == 0xffu)
              && !vub_knobs_ok(101u, (uint8_t)k) && !vub_knobs_ok((uint8_t)k, 8u), "%u: a value that means nothing is refused", k);
        for (unsigned own = 0; own < 256u; own++)
        {
            const unsigned v = vub_ch2((uint16_t)own, (uint8_t)k);
            CHECK(v <= own && v == (k <= 100u ? own * k / 100u : 0u), "channel 2, %u of %u: %u", k, own, v);
        }
        for (unsigned low = 0; low < 64u; low++)
        {
            const int32_t own = (int32_t)(0xFF80u | low), v = vub_pa36(own, (uint8_t)k);
            const unsigned g = low >> 3, want = k == 0xffu ? g : k > 7u ? 0u : k < g ? k : g;
            CHECK(v <= own && v == (int32_t)(0xFF80u | want << 3 | (low & 7u)), "0x36 %04x, gain %u: %04x", (unsigned)own, k, (unsigned)v);
            CHECK(bk4819_tx_value_is_stock(0x36u, (uint16_t)v), "0x36 %04x: let through", (unsigned)v);
        }
        CHECK(vub_pa36(-1, (uint8_t)k) == -1, "no level held: refused, whatever the gain");
    }
    bk4819_vub_gain(0);
    for (unsigned v = 0; v < 0x10000u; v++)
        CHECK(bk4819_tx_value_is_stock(0x36u, (uint16_t)v) == ((v >= 0xFFB8u && v <= 0xFFBFu) || (v >= 0xFF90u && v <= 0xFF97u)), "0x36 %04x with the gain knob's gate shut: every other build's 16 values", v);
    bk4819_vub_gain(1);
    for (unsigned v = 0; v < 0x10000u; v++)      /* any bias, any gain bits; never without bit 7, never bit 6: so none is over 0xFFBF */
        CHECK(bk4819_tx_value_is_stock(0x36u, (uint16_t)v) == ((v & 0xFFu) >= 0x80u && (v & 0xFFu) <= 0xBFu), "0x36 %04x with the gate open", v);
    bk4819_vub_gain(0);
}

/* the two words: what each may hold, and the factor */
static void words(void)
{
    const vub_if_t rest = VUB_IF_OFF;
    vub_ifset_t s;
    CHECK(rest.path == 0x00FFFF00u && rest.iq == 0xFFFF0000u && sizeof rest == 8u, "at a start: %08x %08x", (unsigned)rest.path, (unsigned)rest.iq);
    const vub_band_t *band[2] = { vub_band(6u, 2u, TWO), vub_band(6u, 2u, SEVN) };
    CHECK(vub_if_set(NULL, &rest, 0xffu, 0xffu, &s) == -1, "no band");
    for (unsigned b = 0; b < 2u; b++)
    {
        const unsigned most = 4000u;
        CHECK(band[b]->iq_max == most, "the factor's most, the same on both bands");
        CHECK(vub_if_set(band[b], &rest, 0xffu, 0xffu, &s) == 0 && s.path == 0u && s.bias == 0xffu && s.iq == 0u, "at a start: the BK4819's own FM, the stock's bias");
        CHECK(vub_if_set(band[b], &rest, 3u, 1u, &s) == 0, "and there pa_level and gain may be set");
        for (unsigned p = 0; p < 0x10000u; p++)
        {
            const vub_if_t w = { VUB_WORD(p), VUB_WORD(0u) };
            const int r = vub_if_set(band[b], &w, 0xffu, 0xffu, &s), want = (p & 0xFFu) == 0u ? 0 : (p & 0xFFu) == 1u ? 1 : -1;
            CHECK(r == want && s.path == (r == 1) && s.bias == (r < 0 ? 0u : p >> 8) && s.iq == 0u, "path word %04x: %d", p, r);
            const vub_if_t v = { VUB_WORD(0xFF01u), VUB_WORD(p) };
            const int q = vub_if_set(band[b], &v, 0xffu, 0xffu, &s);
            CHECK(q == (p <= most ? 1 : -1) && s.iq == (q == 1 ? p : 0u), "I/Q %u: %d", p, q);
            const vub_if_t u = { VUB_WORD(0xFF00u), VUB_WORD(p) };
            CHECK(vub_if_set(band[b], &u, 0xffu, 0xffu, &s) == (p ? -1 : 0), "I/Q %u with the BK4819's own FM: means nothing", p);
        }
        for (unsigned k = 0; k < 255u; k++)
        {
            const vub_if_t w = { VUB_WORD(0xFF01u), VUB_WORD(1u) };
            CHECK(vub_if_set(band[b], &w, (uint8_t)k, 0xffu, &s) == -1 && s.gain == 0u && s.iq == 0u, "the IF path with pa_level %u", k);
            CHECK(vub_if_set(band[b], &w, (uint8_t)k, 3u, &s) == -1, "the IF path with pa_level %u and a good gain", k);
        }
        /* its gain: 0-7, or 0xff for the stock's 7; at every byte, with every bias: the word step 8 writes, none over the stock's */
        for (unsigned k = 0; k < 256u; k++)
        {
            const vub_if_t w = { VUB_WORD(0xFF01u), VUB_WORD(1u) };
            const int r = vub_if_set(band[b], &w, 0xffu, (uint8_t)k, &s);
            CHECK(r == (k <= 7u || k == 0xffu ? 1 : -1), "the IF path with gain %u: %d", k, r);
            if (r < 0) { CHECK(s.path == 0u && s.bias == 0u && s.iq == 0u && s.gain == 0u, "gain %u refused: the least of each", k); continue; }
            CHECK(s.gain == k && vub_step36(0xFFB8, &s) == (int32_t)(0xFF80u | (k & 7u) << 3), "gain %u: %04x", k, (unsigned)vub_step36(0xFFB8, &s));
            for (unsigned p = 0; p < 256u; p++)
            {
                s.bias = (uint8_t)p;
                const int32_t v = vub_step36(0xFFB8, &s);
                CHECK(v == (int32_t)(p << 8 | 0x80u | (k & 7u) << 3) && v <= 0xFFB8 && (v & 0xFF) <= 0xB8, "gain %u, bias %u: %04x", k, p, (unsigned)v);
            }
            s.bias = 0xffu;
            CHECK(vub_step36(-1, &s) == -1, "0x36 not known: refused, whatever the gain");
        }
        const vub_ifset_t own = { VUB_PATH_BK, 0x40u, 0u, 0u, 0u, 0u, 0u };
        CHECK(vub_step36(0xFF90, &own) == 0x4090, "the BK4819's own FM: the bias here, its gain is in the word already");
        /* one bit wrong, or one half still the old one's */
        const vub_if_t good = { VUB_WORD(0x4001u), VUB_WORD(20u) };
        CHECK(vub_if_set(band[b], &good, 0xffu, 0xffu, &s) == 1 && s.bias == 0x40u && s.iq == 20u, "a good pair");
        for (unsigned i = 0; i < 32u; i++)
        {
            vub_if_t w = good; w.path ^= 1u << i;
            CHECK(vub_if_set(band[b], &w, 0xffu, 0xffu, &s) == -1 && s.path == 0u && s.bias == 0u && s.iq == 0u, "path word, bit %u wrong", i);
            w = good; w.iq ^= 1u << i;
            CHECK(vub_if_set(band[b], &w, 0xffu, 0xffu, &s) == -1 && s.iq == 0u, "I/Q word, bit %u wrong", i);
        }
        vub_if_t half = { (rest.path & 0xFFFF0000u) | (good.path & 0xFFFFu), good.iq };
        CHECK(vub_if_set(band[b], &half, 0xffu, 0xffu, &s) == -1, "half written: path");
        half = (vub_if_t){ good.path, (rest.iq & 0xFFFFu) | (good.iq & 0xFFFF0000u) };
        CHECK(vub_if_set(band[b], &half, 0xffu, 0xffu, &s) == -1, "half written: I/Q");
        half = (vub_if_t){ 0u, 0u };
        CHECK(vub_if_set(band[b], &half, 0xffu, 0xffu, &s) == -1, "both cleared");
        /* the factor */
        static const float one[2] = { 1.0f, 1.0f }, none[2] = { 0.0f, 0.0f };
        for (unsigned n = 0; n < 0x10000u; n += n < 5000u ? 1u : 997u)
        {
            const float f = vub_iq(band[b], (uint16_t)n, one, one, none), want = (float)(n < most ? n : most) / 10000.0f;
            CHECK(f == want && f <= 0.4f, "I/Q %u: %f", n, (double)f);
        }
        static const struct { float i[2], q[2], p[2], over; } bal[] = {
            { { 1.0f, 1.0f }, { 1.0f, 1.0f }, { 0.0f, 0.0f }, 1.0f }, { { 1.27f, 1.0f }, { 0.73f, 1.0f }, { 0.0f, 0.0f }, 1.27f },
            { { 0.5f, 1.0f }, { 0.5f, -2.5f }, { 0.0f, 0.0f }, 2.5f }, { { 1.0f, 1.0f }, { 1.0f, 1.0f }, { 0.0f, -0.5f }, 1.5f },
            { { 2.0f, 1.0f }, { 0.0f, 1.0f }, { 0.25f, 0.0f }, 2.5f }, { { 0.1f, 0.1f }, { 0.1f, 0.1f }, { 0.0f, 0.0f }, 1.0f } };
        for (unsigned i = 0; i < sizeof bal / sizeof bal[0]; i++)
        {
            const float f = vub_iq(band[b], (uint16_t)most, bal[i].i, bal[i].q, bal[i].p), want = (float)most / 10000.0f / bal[i].over;
            CHECK(f > want * 0.9999f && f < want * 1.0001f, "balance %u: %f, not %f", i, (double)f, (double)want);
        }
        static const float bad[2] = { 1.0f, NAN }, inf[2] = { INFINITY, 1.0f };
        CHECK(vub_iq(band[b], 50u, bad, one, none) == 0.0f && vub_iq(band[b], 50u, one, bad, none) == 0.0f && vub_iq(band[b], 50u, one, one, bad) == 0.0f
              && vub_iq(band[b], 50u, inf, one, none) == 0.0f && vub_iq(band[b], 50u, one, one, inf) == 0.0f, "a balance that is not a number: nothing");
    }
    CHECK(vub_iq(NULL, 50u, (const float[2]){ 1.0f, 1.0f }, (const float[2]){ 1.0f, 1.0f }, (const float[2]){ 0.0f, 0.0f }) == 0.0f, "no band: nothing");
    for (unsigned k = 0; k < 256u; k++)
    {
        CHECK(vub_bias(0xFFB8, (uint8_t)k) == (int32_t)(k << 8 | 0xB8u) && vub_bias(0xFFB8, (uint8_t)k) <= 0xFFB8 && vub_bias(0xFF90, (uint8_t)k) == (int32_t)(k << 8 | 0x90u), "bias %u", k);
        CHECK(vub_bias(-1, (uint8_t)k) == -1, "0x36 not known: refused, whatever the bias");
    }
}

static void cut(uint32_t hz, uint32_t limit)
{
    ticks(VUB_REST_MS + 1u);
    df.tune_new = hz; ts.dmod_mode = DEMOD_FM;
    run(TRX_MODE_TX, false, NULL);
    CHECK(ts.txrx_mode == TRX_MODE_TX && hw.pa9 && !hw.pb1 && hw.dac[1] && hw.dac[2], "%u: keyed on PA9 (reason %u)", hz, noted);
    ticks(limit - 1u);
    CHECK(hw.pa9 && hw.dac[1] && !Pmr171VuBench_Cut(), "%u: still keyed at %u ms", hz, limit - 1u);
    CHECK(bk_tx(), "%u: with a carrier", hz);
    ticks(1u);
    CHECK(!hw.pa9 && !hw.pb1 && !hw.dac[1] && !hw.dac[2] && Pmr171VuBench_Cut(), "%u: the pin and both DACs low at %u ms", hz, limit);
    hw.pa9 = 1; hw.dac[1] = 9u;     /* a key-up step that runs late */
    ticks(1u);
    CHECK(!hw.pa9 && !hw.dac[1], "%u: low again a millisecond later", hz);
    run(TRX_MODE_RX, false, NULL);  /* the main loop's unkey */
    ticks(1u);
    CHECK(tx_dead() && !bk_tx() && !Pmr171VuBench_Cut(), "%u: unkeyed", hz);
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: a key-up right after waits", hz);
    ticks(VUB_REST_MS - 2u);
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: and until 30 s are over", hz);
    ticks(1u);
    CHECK(why(hz, DEMOD_FM) == 0u, "%u: then keys (reason %u)", hz, noted);
    ts.ptt_req = true; ticks(VUB_REST_MS + 1u); ts.ptt_req = false;
    CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u: a request held through the pause starts it over", hz);
}

/* SysTick's cut at every place of the key-up, the limit gone by in one go there; each: 0 no further tick before the key-up
 * ends, 1 one at each later place.  With the main loop's next turn as Pmr171TxProtect_Tick has it: .cut, so unkey. */
static void cut_everywhere(uint32_t hz, unsigned each)
{
    unsigned cuts = 0, stopped_in = 0, late = 0, k = 1u;
    for (;; k++)
    {
        irq_at = 0;
        ts.ptt_req = false;
        ticks(VUB_REST_MS + 1u);
        df.tune_new = hz; ts.dmod_mode = DEMOD_FM; ts.ptt_req = true;
        irq_n = 0; irq_at = k; irq_each = each; irq_cut = 0;
        irq_ms = vub_key_ms(6u, 2u, hz);
        bk_late = 0;
        run(TRX_MODE_TX, false, NULL);
        const unsigned places = irq_n;
        irq_at = 0;
        if (k > places) { run(TRX_MODE_RX, false, NULL); break; }
        if (!irq_cut) { CHECK(ts.txrx_mode == TRX_MODE_TX && hw.pa9 && hw.dac[1], "%u, place %u: before the first step: keys", hz, k); run(TRX_MODE_RX, false, NULL); continue; }
        cuts++;
        /* what may still be up is the one store SysTick came just before; a millisecond ends it */
        const int up = hw.pa9 + hw.pb1 + (hw.dac[1] != 0u) + (hw.dac[2] != 0u);
        CHECK(up <= 1 && !hw.pb1, "%u, place %u: %d things up after the cut: %s", hz, k, up, rec);
        CHECK(bk_late == 0u, "%u, place %u: %u writes of the carrier begun after the cut: %s", hz, k, bk_late, rec);
        late += up != 0;
        if (ts.txrx_mode == TRX_MODE_RX)
        {
            stopped_in++;
            CHECK(!up && !bk_tx() && noted == TXR_SWITCH_FAILED && !ts.ptt_req, "%u, place %u: stopped, unkeyed and said (%u)", hz, k, noted);
        }
        else
        {
            CHECK(Pmr171VuBench_Cut(), "%u, place %u: in TX, and the main loop is asked for the unkey", hz, k);
            ticks(1u);
            CHECK(!hw.pa9 && !hw.pb1 && !hw.dac[1] && !hw.dac[2], "%u, place %u: all low a millisecond on", hz, k);
            ts.ptt_req = false;
            run(TRX_MODE_RX, false, NULL);
        }
        ticks(1u);
        CHECK(tx_dead() && !bk_tx() && !Pmr171VuBench_Cut() && hw.codec == TRX_MODE_RX, "%u, place %u: unkeyed after: %s", hz, k, rec);
        CHECK(!Pmr171TxCarrier_Faulted(), "%u, place %u: a cut is not a fault", hz, k);
        CHECK(why(hz, DEMOD_FM) == TXR_BUSY, "%u, place %u: and the pause runs", hz, k);
    }
    CHECK(cuts >= 50u && stopped_in >= 40u && cuts > stopped_in, "%u: %u places cut, %u of them in the key-up's first steps", hz, cuts, stopped_in);
    CHECK(each ? late == 0u || late == 1u : late >= 1u, "%u: %u with a store on its way", hz, late);
    printf("  cut at every place, %u MHz, %u ms at each later one: %u places, %u cut, %u stopped in the key-up, %u with a store on its way\n",
           hz / 1000000u, each, k - 1u, cuts, stopped_in, late);
}

/* and of the unkey: a cut there changes nothing in what it leaves */
static void cut_unkey(uint32_t hz)
{
    for (unsigned k = 1u;; k++)
    {
        irq_at = 0; ts.ptt_req = false;
        ticks(VUB_REST_MS + 1u);
        df.tune_new = hz; ts.dmod_mode = DEMOD_FM;
        run(TRX_MODE_TX, false, NULL);
        CHECK(hw.pa9, "%u: keyed (%u)", hz, noted);
        irq_n = 0; irq_at = k; irq_each = 1u; irq_ms = vub_key_ms(6u, 2u, hz);
        run(TRX_MODE_RX, false, NULL);
        const unsigned places = irq_n;
        irq_at = 0;
        ticks(1u);
        CHECK(tx_dead() && !bk_tx() && !Pmr171VuBench_Cut() && ts.txrx_mode == TRX_MODE_RX && hw.codec == TRX_MODE_RX, "%u, unkey place %u: %s", hz, k, rec);
        if (k > places) break;
    }
}

/* ---- step 8 on V/UHF: the BK4819 set to transmit, in the stock's place (docs/hardware-reference.md, "TX/RX sequence") */
static uint8_t press(uint32_t hz)        /* rested, then keyed in FM and left keyed: 0, else the reason */
{
    ts.ptt_req = false;
    ticks(VUB_REST_MS + 1u);
    df.tune_new = hz; ts.dmod_mode = DEMOD_FM;
    bk_n = si_n = 0;
    run(TRX_MODE_TX, false, NULL);
    return ts.txrx_mode == TRX_MODE_TX ? 0u : noted;
}
static uint8_t why_hf(void)     /* a key-up asked for on HF, whatever the BK4819's stand-in was left with */
{
    df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB;
    run(TRX_MODE_TX, false, NULL);
    return ts.txrx_mode == TRX_MODE_TX ? 0u : noted;
}
static void release(void) { run(TRX_MODE_RX, false, NULL); ticks(1u); }
/* channel 1's knob at every byte, on both paths: each of the ramp's three writes, none over the last image's, the rest of the
 * key-up as it was, the byte in the record, and 0 again at the unkey and at SysTick's cut */
static unsigned ch1_writes(uint16_t *v)      /* channel 1's writes in rec, in their order, 8 at most */
{
    unsigned n = 0;
    for (const char *p = rec; n < 8u && (p = strstr(p, "DAC1=")) != NULL; p++) v[n++] = (uint16_t)strtoul(p + 5, NULL, 10);
    return n;
}
static void channel1(uint32_t hz, unsigned path)
{
    const uint16_t own = hz == TWO ? 0x64u : pmr171_txcal.range ? 0x18u : 0x1Cu, own2 = hz == TWO ? 0x8Cu : 0x64u;
    uint16_t v[8];
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_vub_if = (vub_if_t){ VUB_WORD(0xFF00u | path), VUB_WORD(path ? 243u : 0u) };
    CHECK(press(hz) == 0u, "%u, path %u: keys (%u)", hz, path, noted);
    const uint16_t r36 = bk[0x36], r30 = bk[0x30];
    const uint32_t used = Pmr171VuBench_UsedWord();
    release();
    for (unsigned s = 0; s < 256u; s++)
    {
        pmr171_vub_knobs.ch1_shift = (uint8_t)s;
        CHECK(press(hz) == 0u && hw.pa9 && !hw.pb1 && bk[0x36] == r36 && bk[0x30] == r30, "%u, path %u, %u: keyed, all else as at rest (%u)", hz, path, s, noted);
        const unsigned n = ch1_writes(v), was = s < 2u ? s : 2u;
        CHECK(n == 3u, "%u, path %u, %u: %u writes of channel 1: %s", hz, path, s, n, rec);
        for (unsigned i = 0; i < n && i < 3u; i++)
        {
            const unsigned ramp = own >> (2u - i), today = hz == TWO ? ramp >> was : ramp;
            const unsigned want = hz != TWO ? ramp : s == 7u ? 0u : ramp >> (s < 7u ? s : 2u);
            CHECK(v[i] == want && v[i] <= today, "%u, path %u, %u: write %u is %u, not %u; the last image's %u", hz, path, s, i, v[i], want, today);
        }
        CHECK(n == 3u && hw.dac[1] == v[2] && hw.dac[2] == own2, "%u, path %u, %u: %u %u", hz, path, s, hw.dac[1], hw.dac[2]);
        CHECK(Pmr171VuBench_UsedWord() == ((used & ~0xFF00u) | s << 8), "%u, path %u, %u: the record's byte %08x", hz, path, s, (unsigned)Pmr171VuBench_UsedWord());
        pmr171_vub_knobs.ch1_shift = 0u;             /* written while keyed: nothing until the next key-up */
        for (unsigned i = 0; i < 20u; i++) { Pmr171VuBench_Tick(); Pmr171TxCarrier_Reading(0.09f, 0.09f); }
        CHECK(n == 3u && hw.dac[1] == v[2] && hw.dac[2] == own2, "%u, path %u, %u: written while keyed: %u", hz, path, s, hw.dac[1]);
        if (s & 1u)
        {
            ticks(VUB_KEY_MS);
            CHECK(Pmr171VuBench_Cut() && !hw.pa9 && !hw.dac[1] && !hw.dac[2], "%u, path %u, %u: SysTick's cut", hz, path, s);
        }
        release();
        const unsigned d = ch1_writes(v);
        CHECK(d >= 1u && v[d - 1u] == 0u && !hw.dac[1] && !hw.dac[2] && tx_dead(), "%u, path %u, %u: the unkey ends at 0: %s", hz, path, s, rec);
    }
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_vub_if = (vub_if_t)VUB_IF_OFF;
}
static uint16_t level36(uint32_t hz, uint8_t knob)     /* what a key-up with the knob there writes to 0x36 */
{
    pmr171_vub_knobs.pa_level = knob;
    bk[0x36] = 0u;
    const uint8_t r = press(hz);
    CHECK(r == 0u, "%u, level %u: keys (%u)", hz, knob, r);
    const uint16_t v = bk[0x36];
    /* taken at the key-up only: set while keyed, and with the power loop's readings, 0x36 stays */
    const unsigned n = bk_writes;
    pmr171_vub_knobs.pa_level = 7u;
    for (unsigned i = 0; i < 100u; i++) Pmr171TxCarrier_Reading(0.09f, 0.09f);
    CHECK(bk_writes == n, "%u, level %u: written while keyed", hz, knob);
    release();
    pmr171_vub_knobs.pa_level = 0xffu;
    return v;
}
static void carrier(uint32_t hz)
{
    static char key[sizeof rec];
    CHECK(press(hz) == 0u && bk_tx(), "%u: keyed with a carrier (%u): %s", hz, noted, rec);
    snprintf(key, sizeof key, "%s", rec);
    CHECK((bk[0x38] | (uint32_t)bk[0x39] << 16) == hz / 10u, "%u: the carrier's frequency", hz);
    CHECK(bk[0x36] == 0xFF90u && bk[0x30] == 0xC1FEu && bk[0x43] == 0x3028u && !strstr(key, "si"), "%u: the BK4819's own FM, level 0: %s", hz, key);
    CHECK((hw.exp[7] & 0x9800u) == 0x1800u, "%u: expander 7 bits 11, 12 and 15: %04x", hz, hw.exp[7]);
    static const char *const up[] = { "bias0", "codec:prepare", "exp6:000f=0007", "PA9=1", "freq:TX", "bk50=3b20", "bk38=", "bk36=ff90", "hold200", "bk30=c1fe",
        "exp7:8000=0000", "exp7:1800=1800", "codec:TX", "DAC1=", "DAC2=", "watch" };
    for (unsigned i = 1; i < sizeof up / sizeof up[0]; i++)
        CHECK(*at(key, up[i]) && at(key, up[i - 1u]) < at(key, up[i]), "%u: %s before %s: %s", hz, up[i - 1u], up[i], key);
    release();
    static const char *const down[] = { "bias0", "bk30=0000", "freq:RX", "bk37=1f0f", "bk30=bff1", "DAC1=0", "PA9=0", "codec:RX" };
    for (unsigned i = 1; i < sizeof down / sizeof down[0]; i++)
        CHECK(*at(rec, down[i]) && at(rec, down[i - 1u]) < at(rec, down[i]), "%u: %s before %s: %s", hz, down[i - 1u], down[i], rec);
    CHECK(tx_dead() && !bk_tx(), "%u: off", hz);

    /* 0x36: level 0 unless the knob says more, never over the band's own */
    static const uint16_t want[][2] = { { 0xffu, 0u }, { 0u, 0u }, { 1u, 1u }, { 3u, 3u }, { 5u, 5u }, { 6u, 5u }, { 7u, 5u }, { 8u, 0u }, { 0x83u, 0u } };
    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++)
    {
        const uint16_t v = level36(hz, (uint8_t)want[i][0]);
        CHECK(v == (0xFF90u | want[i][1]), "%u, knob %u: 0x36 %04x", hz, want[i][0], v);
    }
    own_level = 0; CHECK(level36(hz, 7u) == 0xFF90u, "%u: a band whose own level is 0 stays there", hz); own_level = 5;

    /* what can't go by the BK4819's own FM, or has no level: refused, nothing written */
    const unsigned n = bk_writes;
    own_level = -1; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u: no level held (%u)", hz, noted); own_level = 5;
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u: 5 kHz deviation (%u)", hz, noted); ts.flags2 = 0;
    ts.tx_audio_source = TX_AUDIO_DIG; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u: USB sound (%u)", hz, noted); ts.tx_audio_source = TX_AUDIO_MIC;
    ts.tune = 1u; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u: TUNE (%u)", hz, noted); ts.tune = 0;
    CHECK(bk_writes == n && tx_dead(), "%u: refused with nothing written", hz);
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(Pmr171TxCarrier_Refused(hz) != 0u, "%u: the carrier's own check too", hz); ts.flags2 = 0;
    CHECK(Pmr171TxCarrier_Refused(hz) == 0u, "%u: and passes without it", hz);
    /* and at step 8 itself, had the setting changed after the checks, or the frequency not the switch's */
    latch.keyed = 1u; latch.key_hz = hz; vub_keyed = 1u; pmr171_vub_timer.cut = 0u;
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u: step 8 with 5 kHz deviation", hz); ts.flags2 = 0;
    CHECK(Pmr171TxCarrier_Key(hz + 5000u) == 1, "%u: step 8 at another frequency", hz);
    pmr171_board.a = 1u; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u: step 8 on another variant", hz); pmr171_board.a = 2u;
    pmr171_vub_timer.cut = 1u; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u: step 8 after the cut", hz); pmr171_vub_timer.cut = 0u;
    latch.keyed = 0u; vub_keyed = 0u;
    CHECK(Pmr171TxCarrier_Key(hz) == 0, "%u: nothing keyed: no step 8", hz);
    CHECK(bk_writes == n && !txc_keyed, "%u: and none of them began", hz);
}
/* channel 2's share and the gain bits at every byte, through the whole key-up: every write of the drive and of 0x36 in it is
 * at or under the one today's image makes, once each, 0x36 before the carrier and before any drive */
static unsigned most(const char *r, const char *what, int base, unsigned *writes)   /* the largest value written, and how many not 0 */
{
    unsigned m = 0;
    *writes = 0;
    for (const char *p = r; (p = strstr(p, what)) != NULL; p++)
    {
        const unsigned v = (unsigned)strtoul(p + strlen(what), NULL, base);
        if (v > m) m = v;
        *writes += v != 0u;
    }
    return m;
}
/* the four bytes in the order the probe reads them; what the key-up's record says it read */
static uint32_t word(uint8_t pa, uint8_t c1, uint8_t c2, uint8_t g) { return pa | (uint32_t)c1 << 8 | (uint32_t)c2 << 16 | (uint32_t)g << 24; }
#define UNUSED word(0xEEu, 0xEEu, 0xEEu, 0xEEu)
static void lower(uint32_t hz)
{
    static const uint8_t lv[] = { 0xffu, 7u };
    unsigned w, keyed = 0, shut = 0;
    for (unsigned l = 0; l < 2u; l++)
    {
        pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
        pmr171_vub_knobs.pa_level = lv[l];
        CHECK(press(hz) == 0u, "%u: today's (%u)", hz, noted);
        const uint16_t d1 = hw.dac[1], d2 = hw.dac[2], r36 = bk[0x36];
        CHECK(d2 != 0u && r36 == (lv[l] == 7u ? 0xFF95u : 0xFF90u), "%u: today's %u, %04x", hz, d2, r36);
        release();
        for (unsigned knob = 0; knob < 2u; knob++)
            for (unsigned k = 0; k < 256u; k++)
            {
                if (knob) pmr171_vub_knobs.gain = (uint8_t)k; else pmr171_vub_knobs.ch2_pct = (uint8_t)k;
                const unsigned b0 = bk_writes;
                const uint8_t why_not = press(hz);
                if (knob ? k > 7u && k != 0xffu : k > 100u)
                {
                    shut++;
                    CHECK(why_not == TXR_BAD_SETTING && tx_dead() && bk_writes == b0 && !strstr(rec, "PA9=1"), "%u, knob %u at %u: refused, nothing written (%u)", hz, knob, k, why_not);
                }
                else
                {
                    keyed++;
                    const uint16_t want2 = knob ? d2 : (uint16_t)(d2 * k / 100u);
                    const uint16_t want36 = knob && k < 2u ? (uint16_t)((r36 & 0xFFC7u) | k << 3) : r36;
                    CHECK(why_not == 0u && hw.dac[1] == d1 && hw.dac[2] == want2 && bk[0x36] == want36, "%u, knob %u at %u: %u %u %04x (%u)", hz, knob, k, hw.dac[1], hw.dac[2], bk[0x36], why_not);
                    CHECK(most(rec, "DAC2=", 10, &w) == want2 && want2 <= d2 && w == (want2 != 0u), "%u, knob %u at %u: channel 2 once, never over: %s", hz, knob, k, rec);
                    CHECK(most(rec, "bk36=", 16, &w) == want36 && want36 <= r36 && w == 1u, "%u, knob %u at %u: 0x36 once, never over: %s", hz, knob, k, rec);
                    const char *a = at(rec, "bk36="), *b = at(rec, "bk30=c1fe"), *c = strstr(b, "DAC1=");
                    const uint32_t used = knob ? word(lv[l], 2u, 100u, (uint8_t)k) : word(lv[l], 2u, (uint8_t)k, 0xffu);
                    CHECK(Pmr171VuBench_UsedWord() == used, "%u, knob %u at %u: the record's bytes %08x", hz, knob, k, (unsigned)Pmr171VuBench_UsedWord());
                    CHECK(!bk4819_tx_value_is_stock(0x36u, 0xFF80u), "%u, knob %u at %u: 0x36's gate left open after step 8", hz, knob, k);
                    CHECK(*a && *b && c && a < b && !strstr(a, "PA9=1"), "%u, knob %u at %u: 0x36, the carrier, then the drive: %s", hz, knob, k, rec);
                    /* set while keyed: taken at the next key-up only, whatever is written */
                    const unsigned b1 = bk_writes;
                    pmr171_vub_knobs.ch2_pct = 100u; pmr171_vub_knobs.gain = 0xffu; pmr171_vub_knobs.pa_level = 7u;
                    for (unsigned i = 0; i < 20u; i++) { Pmr171VuBench_Tick(); Pmr171TxCarrier_Reading(0.09f, 0.09f); }
                    CHECK(bk_writes == b1 && hw.dac[2] == want2, "%u, knob %u at %u: written while keyed", hz, knob, k);
                    CHECK(Pmr171VuBench_UsedWord() == used, "%u, knob %u at %u: the record follows a byte written while keyed", hz, knob, k);
                }
                release();
                pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
                pmr171_vub_knobs.pa_level = lv[l];
            }
    }
    CHECK(keyed == 2u * (101u + 9u) && shut == 2u * (155u + 247u), "%u: %u keyed, %u refused", hz, keyed, shut);
    /* a value that means nothing written inside the key-up, after its check: the least, not the unit's own */
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    CHECK(press(hz) == 0u, "%u: keys (%u)", hz, noted);
    pmr171_vub_knobs.ch2_pct = 200u; pmr171_vub_knobs.gain = 9u;
    txsw_op_t ops[TXSW_MAX_OPS];
    const unsigned n = Pmr171TxSwitch_DriveOps(ops);
    unsigned two = 0;
    for (unsigned i = 0; i < n; i++) if (ops[i].kind == TXSW_OP_DAC && ops[i].a == 2u) { two++; CHECK(ops[i].v == 0u, "%u: channel 2 at %u", hz, ops[i].v); }
    txc_in_t in;
    CHECK(two == 1u && txc_fill(&in, hz) && in.pa36_fm_hi == 0xFF80, "%u: 0x36 %04x", hz, (unsigned)in.pa36_fm_hi);
    release();
    /* all four bytes cleared by one 32-bit write: channel 2 at nothing, the least gain */
    pmr171_vub_knobs = (vub_knobs_t){ 0u, 0u, 0u, 0u };
    CHECK(press(hz) == 0u && hw.dac[2] == 0u && bk[0x36] == 0xFF80u, "%u: all four 0: %u, %04x", hz, hw.dac[2], bk[0x36]);
    release();
    /* HF and 10 m never look at them */
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_spur_tx = 1u;
    df.tune_new = 28500000u; ts.dmod_mode = DEMOD_FM; run(TRX_MODE_TX, false, NULL);
    const uint16_t h1 = hw.dac[1], h2 = hw.dac[2], h36 = bk[0x36];
    run(TRX_MODE_RX, false, NULL);
    for (unsigned k = 0; k < 256u; k += 51u)
    {
        pmr171_vub_knobs.ch2_pct = (uint8_t)k; pmr171_vub_knobs.gain = (uint8_t)(k / 51u + 7u * (k > 100u));
        run(TRX_MODE_TX, false, NULL);
        CHECK(Pmr171VuBench_UsedWord() == UNUSED, "10 m with %u: the record says a V/UHF byte was read: %08x", k, (unsigned)Pmr171VuBench_UsedWord());
        CHECK(!bk4819_tx_value_is_stock(0x36u, 0xFF80u), "10 m with %u: 0x36's gate open on HF", k);
        CHECK(ts.txrx_mode == TRX_MODE_TX && h2 != 0u && hw.dac[1] == h1 && hw.dac[2] == h2 && bk[0x36] == h36, "10 m with %u: as before (%u)", k, noted);
        run(TRX_MODE_RX, false, NULL);
    }
    pmr171_spur_tx = 0u;
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
}
/* after an unkey the BK4819 did not hear: the main loop's tries (Pmr171TxProtect_Tick's call, each 10 ms) */
static void left(uint32_t hz)
{
    uint32_t t = 0xFFFFFE00u;        /* over the counter's end */
    for (unsigned n = 0; n < 2u; n++)
    {
        txc_fault = 0u; bk[0x30] = 0u;
        CHECK(press(hz) == 0u && bk_tx() && Pmr171TxCarrier_LeftTick(t) == 0 && bk_tx(), "%u: keyed, nothing to try", hz);
        bk_dead = true; release();
        CHECK(tx_dead() && bk_tx(), "%u: PA9 and the DACs down, the chip's own carrier left", hz);
        const uint32_t t0 = t;
        unsigned w = 0;
        while (t - t0 < (n ? 5000u : 1500u)) { const int r = Pmr171TxCarrier_LeftTick(t); w += r == 1; CHECK(r == (t - t0 < VUB_LEFT_MS ? 1 : 2), "%u: %d at %u ms", hz, r, t - t0); t += 10u; }
        CHECK(w == (n ? VUB_LEFT_MS / 10u : 150u), "%u: %u tries", hz, w);
        bk_dead = false;
        const int r = Pmr171TxCarrier_LeftTick(t);
        CHECK(n ? r == 2 && bk_tx() : r == 0 && !bk_tx() && bk[0x30] == 0xBFF1u && bk[0x37] == 0x1F0Fu, "%u: %s", hz, n ? "given up for good" : "the bus back: off, and receive on");
        const unsigned b0 = bk_writes;
        CHECK(Pmr171TxCarrier_LeftTick(t + 10u) == r && bk_writes == b0, "%u: and nothing more written", hz);
        CHECK(press(hz) == TXR_UNKEY_FAILED && why_hf() == TXR_UNKEY_FAILED, "%u: no key-up on any band until a restart (%u)", hz, noted);
        txc_left = 0u;               /* the restart */
    }
    /* the first of the round's writes out and a later one not: tried again, with the carrier down from the first */
    txc_fault = 0u; bk[0x30] = 0u;
    CHECK(press(hz) == 0u, "%u: keyed (%u)", hz, noted);
    bk_dead = true; release(); bk_dead = false;
    bk_lost = 2;
    CHECK(Pmr171TxCarrier_LeftTick(t) == 1 && !bk_tx(), "%u: the second write lost", hz);
    CHECK(Pmr171TxCarrier_LeftTick(t + 10u) == 0 && bk[0x30] == 0xBFF1u, "%u: then all of them", hz);
    CHECK(strlen(VUB_LEFT_TEXT) <= 47u, "the text fits the strip");
}
/* each of the key-up's BK4819 writes failing in turn: unkeyed at once, and latched until a restart, HF too */
static void carrier_fails(uint32_t hz, unsigned writes)
{
    unsigned k = 0;
    for (; k < 40u; k++)
    {
        bk_fail = (int)k;
        const uint8_t r = press(hz);
        bk_fail = -1;
        if (r == 0u) { release(); break; }
        CHECK(r == TXR_SWITCH_FAILED && tx_dead() && !bk_tx() && !strstr(rec, "DAC1=100"), "%u, write %u failed: unkeyed (%u): %s", hz, k, r, rec);
        CHECK(press(hz) == TXR_UNKEY_FAILED && why(7100000u, DEMOD_USB) == TXR_UNKEY_FAILED, "%u, write %u failed: latched (%u)", hz, k, noted);
        txc_fault = 0u;      /* the restart */
    }
    CHECK(k == writes, "%u: %u writes", hz, k);
    for (int e = 0; e < 20; e++)     /* the expanders' too: unkeyed */
    {
        fail_exp = e;
        const uint8_t r = press(hz);
        fail_exp = -1;
        if (r == 0u) { release(); CHECK(e >= 3, "%u: %d expander writes", hz, e); break; }
        CHECK(r == TXR_SWITCH_FAILED && tx_dead() && !bk_tx(), "%u, expander write %d failed: unkeyed (%u)", hz, e, r);
        txc_fault = 0u;
    }
    /* the unkey's: PA9 and the DACs still go down, and it latches */
    CHECK(press(hz) == 0u, "%u: keyed (%u)", hz, noted);
    bk_dead = true; release(); bk_dead = false;
    CHECK(tx_dead() && Pmr171TxCarrier_Faulted(), "%u: an unkey with the BK4819 not answering", hz);
    CHECK(press(hz) == TXR_UNKEY_FAILED, "%u: refused after it (%u)", hz, noted);
    left(hz);
    txc_fault = 0u; bk[0x30] = 0u;
    /* HF as before: a key-up's failed write unkeys, and does not latch */
    bk_n = 0; bk_fail = 3;
    CHECK(why(7100000u, DEMOD_USB) == TXR_SWITCH_FAILED && !Pmr171TxCarrier_Faulted(), "HF: a failed write unkeys only (%u)", noted);
    bk_fail = -1;
    CHECK(why(7100000u, DEMOD_USB) == 0u, "HF: and keys again (%u)", noted);
}

/* ---- vu-superhet: the IF path and 0x36's bias byte, by the two words */
#define SET(p, bias, n) (pmr171_vub_if = (vub_if_t){ VUB_WORD((unsigned)(bias) << 8 | (p)), VUB_WORD(n) })
static uint32_t used_if(unsigned p, unsigned bias, unsigned n) { return p | bias << 8 | (uint32_t)n << 16; }
#define NOT_USED 0xEEEEEEEEu
static void superhet(uint32_t hz)
{
    static char key[sizeof rec];
    const unsigned most_iq = 4000u;
    unsigned w;
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_vub_if = (vub_if_t)VUB_IF_OFF;
    /* at rest: the BK4819's own FM, the factor the table's */
    CHECK(press(hz) == 0u && bk[0x30] == 0xC1FEu && Pmr171VuBench_UsedIf() == used_if(0u, 0xFFu, 0u), "%u: at rest (%u) %08x", hz, noted, (unsigned)Pmr171VuBench_UsedIf());
    const uint16_t d1 = hw.dac[1], d2 = hw.dac[2];
    CHECK(d1 && d2 && ts.tx_power_factor == (hz == TWO ? 0.0005f : 0.020f), "%u: %u %u, factor %f", hz, d1, d2, (double)ts.tx_power_factor);
    release();

    /* the IF path, the factor 0: the stock's writes for it, in its order, and the same drive */
    SET(1u, 0xFFu, 0u);
    CHECK(press(hz) == 0u && bk_tx() && ts.tx_power_factor == 0.0f, "%u: keyed (%u), factor %f", hz, noted, (double)ts.tx_power_factor);
    snprintf(key, sizeof key, "%s", rec);
    CHECK((bk[0x38] | (uint32_t)bk[0x39] << 16) == (hz + 58500000u) / 10u, "%u: the BK4819 at the dial and the IF", hz);
    CHECK(bk[0x36] == 0xFFB8u && bk[0x30] == 0xC0FAu && bk[0x43] == 0x0050u && bk[0x40] == 0u && bk[0x50] == 0xBB20u, "%u: %s", hz, key);
    CHECK((hw.exp[7] & 0x9800u) == 0x8800u && (hw.exp[0] & 4u), "%u: expanders 7 and 0: %04x %04x", hz, hw.exp[7], hw.exp[0]);
    CHECK(hw.pa9 && !hw.pb1 && hw.dac[1] == d1 && hw.dac[2] == d2, "%u: PA9 and the same two DACs: %u %u", hz, hw.dac[1], hw.dac[2]);
    static const char *const up[] = { "bias0", "codec:prepare", "exp6:000f=0007", "PA9=1", "freq:TX", "si", "bk50=bb20", "bk38=", "bk36=ffb8", "hold150", "bk30=c0fa",
        "exp0:0004=0004", "exp7:8000=8000", "exp7:1800=0800", "codec:TX", "DAC1=", "DAC2=", "watch" };
    for (unsigned i = 1; i < sizeof up / sizeof up[0]; i++)
        CHECK(*at(key, up[i]) && at(key, up[i - 1u]) < at(key, up[i]), "%u: %s before %s: %s", hz, up[i - 1u], up[i], key);
    /* 0x36 stays, and the unkey is the same */
    const unsigned n0 = bk_writes;
    for (unsigned i = 0; i < 100u; i++) Pmr171TxCarrier_Reading(0.09f, 0.09f);
    CHECK(bk_writes == n0, "%u: written while keyed", hz);
    release();
    static const char *const down[] = { "bias0", "bk30=0000", "si", "freq:RX", "bk37=1f0f", "bk30=bff1", "DAC1=0", "PA9=0", "codec:RX" };
    for (unsigned i = 1; i < sizeof down / sizeof down[0]; i++)
        CHECK(*at(rec, down[i]) && at(rec, down[i - 1u]) < at(rec, down[i]), "%u: %s before %s: %s", hz, down[i - 1u], down[i], rec);
    CHECK(tx_dead() && !bk_tx(), "%u: off", hz);

    /* the factor: the word's, whatever the step; a number over the band's most, or with the other path, keys nothing */
    static const uint16_t iqs[] = { 0u, 1u, 2u, 5u, 10u, 50u, 99u, 100u, 101u, 200u, 1000u, 3999u, 4000u, 4001u, 10000u, 0xFFFFu };
    for (unsigned i = 0; i < sizeof iqs / sizeof iqs[0]; i++)
    {
        const unsigned b0 = bk_writes;
        SET(1u, 0xFFu, iqs[i]);
        const uint8_t r = press(hz);
        if (iqs[i] > most_iq)
            CHECK(r == TXR_BAD_SETTING && tx_dead() && bk_writes == b0 && !strstr(rec, "PA9=1"), "%u, I/Q %u: refused, nothing written (%u)", hz, iqs[i], r);
        else
        {
            CHECK(r == 0u && ts.tx_power_factor == (float)iqs[i] / 10000.0f, "%u, I/Q %u: %f (%u)", hz, iqs[i], (double)ts.tx_power_factor, r);
            CHECK(Pmr171VuBench_UsedIf() == used_if(1u, 0xFFu, iqs[i]) && Pmr171VuBench_UsedWord() == word(0xEEu, 2u, 100u, 0xFFu), "%u, I/Q %u: the record's %08x %08x", hz, iqs[i],
                  (unsigned)Pmr171VuBench_UsedIf(), (unsigned)Pmr171VuBench_UsedWord());
            /* written while keyed, a good word and a bad one: nothing moves until the next key-up */
            SET(0u, 0u, 0u); RadioManagement_SetPowerLevel(NULL, 0u);
            CHECK(ts.tx_power_factor == (float)iqs[i] / 10000.0f, "%u, I/Q %u: the word written while keyed", hz, iqs[i]);
            pmr171_vub_if.iq = 0u; RadioManagement_SetPowerLevel(NULL, 0u);
            CHECK(ts.tx_power_factor == (float)iqs[i] / 10000.0f && Pmr171VuBench_UsedIf() == used_if(1u, 0xFFu, iqs[i]), "%u, I/Q %u: a bad word written while keyed", hz, iqs[i]);
        }
        release();
        CHECK(tx_dead() && !bk_tx(), "%u, I/Q %u: off after", hz, iqs[i]);
        SET(0u, 0xFFu, iqs[i]);
        CHECK((press(hz) == 0u) == (iqs[i] == 0u), "%u, I/Q %u with the BK4819's own FM (%u)", hz, iqs[i], noted);
        release();
    }
    /* the I/Q balance drawn on from HF never lifts it over the word */
    SET(1u, 0xFFu, most_iq);
    ts.tx_adj_gain_var[1].i = 1.6f; ts.tx_adj_gain_var[1].q = 0.4f; ads.iq_phase_balance_tx[1] = 0.25f;
    CHECK(press(hz) == 0u && ts.tx_power_factor * 1.6f * 1.25f <= (float)most_iq / 10000.0f * 1.0001f && ts.tx_power_factor > 0.0f, "%u: the balance: %f (%u)", hz, (double)ts.tx_power_factor, noted);
    release();
    ts.tx_adj_gain_var[1].i = ts.tx_adj_gain_var[1].q = 1.0f; ads.iq_phase_balance_tx[1] = 0.0f;

    /* the bias byte, on both paths: that byte alone, written once, never over the stock's word */
    for (unsigned p = 0; p < 2u; p++)
        for (unsigned k = 0; k < 256u; k++)
        {
            SET(p, k, 0u);
            const unsigned low = p ? 0xB8u : 0x90u;
            CHECK(press(hz) == 0u && bk[0x36] == (k << 8 | low) && most(rec, "bk36=", 16, &w) == (k << 8 | low) && w == 1u, "%u, path %u, bias %02x: %04x (%u)", hz, p, k, bk[0x36], noted);
            CHECK(hw.dac[1] == d1 && hw.dac[2] == d2 && Pmr171VuBench_UsedIf() == used_if(p, k, 0u), "%u, path %u, bias %02x: %08x", hz, p, k, (unsigned)Pmr171VuBench_UsedIf());
            CHECK(!bk4819_tx_value_is_stock(0x36u, 0x7FB8u), "%u, path %u, bias %02x: 0x36's gate left open", hz, p, k);
            release();
        }
    SET(0u, 0x20u, 0u); pmr171_vub_knobs.pa_level = 7u; pmr171_vub_knobs.gain = 1u;
    CHECK(press(hz) == 0u && bk[0x36] == 0x208Du, "%u: with the level and the gain bits: %04x", hz, bk[0x36]);
    release();

    /* the gain on the IF path, at every byte: the oscillator's level, that word alone and once; the rest of the key-up the same */
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    for (unsigned g = 0; g < 256u; g++)
        for (unsigned p = 0; p < 2u; p++)
        {
            const unsigned bias = p ? 0x40u : 0xFFu, want = bias << 8 | 0x80u | (g & 7u) << 3, b0 = bk_writes;
            SET(1u, bias, 5u);
            pmr171_vub_knobs.gain = (uint8_t)g;
            const uint8_t r = press(hz);
            if (g > 7u && g != 0xFFu)
            {
                CHECK(r == TXR_BAD_SETTING && tx_dead() && bk_writes == b0 && !strstr(rec, "PA9=1"), "%u, IF, gain %u: refused, nothing written (%u)", hz, g, r);
                continue;
            }
            CHECK(r == 0u && bk[0x36] == want && bk[0x36] <= 0xFFB8u && most(rec, "bk36=", 16, &w) == want && w == 1u, "%u, IF, gain %u, bias %02x: %04x (%u)", hz, g, bias, bk[0x36], r);
            CHECK(bk[0x30] == 0xC0FAu && bk[0x43] == 0x0050u && bk[0x50] == 0xBB20u && hw.dac[1] == d1 && hw.dac[2] == d2 && ts.tx_power_factor == 0.0005f, "%u, IF, gain %u: the rest as at 7", hz, g);
            CHECK(Pmr171VuBench_UsedWord() == word(0xEEu, 2u, 100u, g) && Pmr171VuBench_UsedIf() == used_if(1u, bias, 5u), "%u, IF, gain %u: the record's %08x %08x", hz, g,
                  (unsigned)Pmr171VuBench_UsedWord(), (unsigned)Pmr171VuBench_UsedIf());
            /* written while keyed: nothing moves */
            const unsigned n = bk_writes;
            pmr171_vub_knobs.gain = 7u;
            for (unsigned i = 0; i < 20u; i++) Pmr171TxCarrier_Reading(0.09f, 0.09f);
            CHECK(bk_writes == n && bk[0x36] == want, "%u, IF, gain %u: written while keyed", hz, g);
            CHECK(!bk4819_tx_value_is_stock(0x36u, 0xFF80u), "%u, IF, gain %u: 0x36's gate left open", hz, g);
            release();
        }
    /* the probe writing the gain at every place of the key-up: the old one or the new, and the record says which; a bad one keys nothing */
    static const uint8_t gto[] = { 0u, 7u, 0xFFu, 8u, 0xFEu };
    for (unsigned t = 0; t < sizeof gto; t++)
    {
        unsigned old = 0, new = 0, none = 0;
        for (unsigned k = 1u; ; k++)
        {
            ts.ptt_req = false; ticks(VUB_REST_MS + 1u);
            SET(1u, 0xFFu, 5u); pmr171_vub_knobs.gain = 3u;
            spoil_gain = gto[t]; spoil_n = 0; spoil_at = k;
            const uint8_t r = press(hz);
            const unsigned places = spoil_n;
            spoil_at = 0; spoil_gain = -1;
            if (k > places) { CHECK(r == 0u, "%u: the last (%u)", hz, r); release(); break; }
            const unsigned g = Pmr171VuBench_UsedWord() >> 24;
            if (r) { none++; CHECK(t >= 3u && tx_dead() && !bk_tx() && !strstr(rec, "DAC1=1") && !strstr(rec, "DAC1=2"), "%u, gain to %u at place %u: refused (%u): %s", hz, gto[t], k, r, rec); txc_fault = 0u; }
            else { if (g == 3u) old++; else new++; CHECK((g == 3u || (t < 3u && g == gto[t])) && bk[0x36] == (0xFF80u | (g & 7u) << 3), "%u, gain to %u at place %u: %u, %04x", hz, gto[t], k, g, bk[0x36]); }
            release();
        }
        CHECK(old >= 20u && (t < 3u ? new >= 1u && !none : none >= 1u && !new), "%u, gain to %u: %u old, %u new, %u none", hz, gto[t], old, new, none);
    }
    /* the level does nothing there, so it must be at rest, with a good gain too */
    SET(1u, 0xFFu, 1u);
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    for (unsigned g = 0; g < 2u; g++)
        for (unsigned p = 0; p < 255u; p++)
        {
            const unsigned b0 = bk_writes;
            pmr171_vub_knobs.gain = g ? 0xFFu : 3u; pmr171_vub_knobs.pa_level = (uint8_t)p;
            CHECK(press(hz) == TXR_BAD_SETTING && tx_dead() && bk_writes == b0, "%u, IF, level %u: refused (%u)", hz, p, noted);
        }
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    pmr171_vub_knobs.ch2_pct = 50u;
    CHECK(press(hz) == 0u && hw.dac[2] == d2 / 2u && hw.dac[1] == d1, "%u: half of channel 2: %u (%u)", hz, hw.dac[2], noted);
    release();
    pmr171_vub_knobs.ch2_pct = 101u; CHECK(press(hz) == TXR_BAD_SETTING, "%u: 101 %% (%u)", hz, noted);
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;

    /* a word with one bit wrong, or cleared: refused with 42, nothing written; HF keys all the same */
    for (unsigned i = 0; i < 66u; i++)
    {
        SET(1u, 0xFFu, 1u);
        if (i < 32u) pmr171_vub_if.path ^= 1u << i; else if (i < 64u) pmr171_vub_if.iq ^= 1u << (i - 32u);
        else if (i == 64u) pmr171_vub_if.path = 0u; else pmr171_vub_if.iq = 0u;
        const unsigned b0 = bk_writes;
        CHECK(press(hz) == TXR_BAD_SETTING && tx_dead() && bk_writes == b0 && !strstr(rec, "PA9=1"), "%u, wrong %u: refused, nothing written (%u)", hz, i, noted);
        if (i % 16u == 0u) CHECK(why(7100000u, DEMOD_USB) == 0u, "HF with a wrong word (%u)", noted);
    }

    /* what else goes by the IF is still refused with either path: only the microphone's narrow FM */
    for (unsigned p = 0; p < 2u; p++)
    {
        SET(p, 0xFFu, 0u);
        const unsigned b0 = bk_writes;
        ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(press(hz) == TXR_FM_HI_UNKNOWN && Pmr171TxCarrier_Refused(hz) != 0u, "%u, path %u: 5 kHz deviation (%u)", hz, p, noted); ts.flags2 = 0;
        ts.tx_audio_source = TX_AUDIO_DIG; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u, path %u: USB sound (%u)", hz, p, noted); ts.tx_audio_source = TX_AUDIO_MIC;
        ts.tune = 1u; CHECK(press(hz) == TXR_FM_HI_UNKNOWN, "%u, path %u: TUNE (%u)", hz, p, noted); ts.tune = 0;
        CHECK(rested(hz, DEMOD_USB) == TXR_VU_MODE && rested(hz, DEMOD_CW) == TXR_VU_MODE && rested(hz, DEMOD_AM) == TXR_VU_MODE, "%u, path %u: FM only (%u)", hz, p, noted);
        CHECK(rested(hz == TWO ? 144000000u : 450000000u, DEMOD_FM) == TXR_VU_UNKNOWN && rested(160000000u, DEMOD_FM) == TXR_VU_UNKNOWN, "%u, path %u: outside the rows (%u)", hz, p, noted);
        CHECK(bk_writes == b0 && tx_dead(), "%u, path %u: refused with nothing written", hz, p);
        /* and at step 8 itself, had it changed after the checks */
        latch.keyed = 1u; latch.key_hz = hz; vub_keyed = 1u; pmr171_vub_timer.cut = 0u;
        vub_if_is = vub_if_read(hz, &vub_if_now);
        CHECK(vub_if_is == (int)p, "%u: path %u", hz, p);
        ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u, path %u: step 8 with 5 kHz deviation", hz, p); ts.flags2 = 0;
        ts.tx_audio_source = TX_AUDIO_DIG; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u, path %u: step 8 with USB sound", hz, p); ts.tx_audio_source = TX_AUDIO_MIC;
        vub_if_is = -1; CHECK(Pmr171TxCarrier_Key(hz) == 1, "%u, path %u: step 8 with the words refused", hz, p);
        txsw_op_t ops[TXSW_MAX_OPS];
        CHECK(Pmr171TxSwitch_DriveOps(ops) == 0u, "%u, path %u: a drive with the words refused", hz, p);
        latch.keyed = 0u; vub_keyed = 0u;
        CHECK(bk_writes == b0 && !txc_keyed, "%u, path %u: none of them began", hz, p);
    }

    /* the probe writing at every place of the key-up: it goes by the old words or the new, whole, or keys nothing */
    static const vub_if_t to[] = { { 0u, 0u }, { VUB_WORD(0xFF01u), VUB_WORD(50u) }, VUB_IF_OFF, { VUB_WORD(0x4001u), VUB_WORD(0xFFFFu) } };
    const uint32_t was = used_if(1u, 0xFFu, 5u);
    for (unsigned t = 0; t < sizeof to / sizeof to[0]; t++)
    {
        unsigned k = 1u, old = 0, new = 0, none = 0;
        for (;; k++)
        {
            ts.ptt_req = false; ticks(VUB_REST_MS + 1u);
            SET(1u, 0xFFu, 5u);
            spoil_to = to[t]; spoil_n = 0; spoil_at = k;
            const uint8_t r = press(hz);
            spoil_at = 0;
            const unsigned places = spoil_n;
            if (k > places) { CHECK(r == 0u, "%u: the last (%u)", hz, r); release(); break; }
            const uint32_t u = Pmr171VuBench_UsedIf();
            const int next = t == 1u || t == 2u;
            if (r) { none++; CHECK(!next && tx_dead() && !bk_tx() && !strstr(rec, "DAC1=1") && !strstr(rec, "DAC1=2"), "%u, words %u at place %u: refused (%u): %s", hz, t, k, r, rec); txc_fault = 0u; }
            else if (u == was) { old++; CHECK(ts.tx_power_factor == 0.0005f && bk[0x30] == 0xC0FAu && bk[0x36] == 0xFFB8u, "%u, words %u at place %u: the old ones, whole: %f", hz, t, k, (double)ts.tx_power_factor); }
            else { new++; CHECK(next && u == (t == 1u ? used_if(1u, 0xFFu, 50u) : used_if(0u, 0xFFu, 0u)) && bk[0x30] == (t == 1u ? 0xC0FAu : 0xC1FEu)
                         && ts.tx_power_factor == (t == 1u ? 0.0050f : hz == TWO ? 0.0005f : 0.020f), "%u, words %u at place %u: the new ones, whole: %08x %f", hz, t, k, (unsigned)u, (double)ts.tx_power_factor); }
            release();
        }
        CHECK(old >= 20u && (t == 1u || t == 2u ? new >= 1u : none >= 1u), "%u, words %u: %u old, %u new, %u none", hz, t, old, new, none);
    }

    /* the drive's own look: the sound not scaled by this key-up's word, no DAC comes on */
    SET(1u, 0xFFu, 5u);
    factor_stuck = 1; ts.tx_power_factor = 0.0004f;
    CHECK(press(hz) == 0u && !hw.dac[1] && !hw.dac[2], "%u: the factor never set: %u %u", hz, hw.dac[1], hw.dac[2]);
    release();
    factor_stuck = 2;       /* set, then raised by something else */
    CHECK(press(hz) == 0u && !hw.dac[1] && !hw.dac[2], "%u: over the word: %u %u, %f", hz, hw.dac[1], hw.dac[2], (double)ts.tx_power_factor);
    release();
    factor_stuck = 0;

    /* the timer, the rest, SysTick's cut at every place, each write failing, the unkey that tries again: as on the other path */
    SET(1u, 0xFFu, 5u);
    cut(hz, vub_key_ms(6u, 2u, hz));
    CHECK(vub_key_ms(6u, 2u, hz) <= (hz == TWO ? 3000u : VUB_KEY_MS), "%u: the limit", hz);
    for (unsigned each = 0; each < 2u; each++) cut_everywhere(hz, each);
    cut_unkey(hz);
    carrier_fails(hz, 10u);
    unsigned k = 0;
    for (; k < 20u; k++)
    {
        si_fail = (int)k;
        const uint8_t r = press(hz);
        si_fail = -1;
        if (r == 0u) { release(); break; }
        CHECK(r == TXR_SWITCH_FAILED && tx_dead() && !bk_tx() && press(hz) == TXR_UNKEY_FAILED, "%u, Si5351 write %u failed: unkeyed and latched (%u)", hz, k, noted);
        txc_fault = 0u;
    }
    CHECK(k >= 3u, "%u: %u Si5351 writes", hz, k);
    CHECK(Pmr171TxSwitch_MoveRefused(hz + 5000u) == 0 && press(hz) == 0u && Pmr171TxSwitch_MoveRefused(hz + 5000u), "%u: no move while keyed", hz);
    release();

    /* HF and 10 m never look at the words */
    pmr171_spur_tx = 1u;
    for (unsigned i = 0; i < 4u; i++)
    {
        if (i == 0u) pmr171_vub_if = (vub_if_t)VUB_IF_OFF; else if (i == 1u) SET(1u, 0x10u, 1u); else if (i == 2u) SET(0u, 0u, 0u); else pmr171_vub_if = (vub_if_t){ 0u, 0u };
        df.tune_new = 28500000u; ts.dmod_mode = DEMOD_FM; run(TRX_MODE_TX, false, NULL);
        CHECK(ts.txrx_mode == TRX_MODE_TX && bk[0x36] == 0xFFB8u && hw.dac[1] && hw.dac[2] && Pmr171VuBench_UsedIf() == NOT_USED, "10 m FM, words %u: %04x %08x (%u)", i, bk[0x36], (unsigned)Pmr171VuBench_UsedIf(), noted);
        run(TRX_MODE_RX, false, NULL);
        df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL);
        CHECK(ts.txrx_mode == TRX_MODE_TX && bk[0x36] == 0xFFB8u && hw.dac[1] && hw.dac[2] && Pmr171VuBench_UsedIf() == NOT_USED, "40 m, words %u: %04x (%u)", i, bk[0x36], noted);
        run(TRX_MODE_RX, false, NULL);
    }
    pmr171_spur_tx = 0u;
    pmr171_vub_if = (vub_if_t)VUB_IF_OFF;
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
    for (unsigned each = 0; each < 2u; each++) { cut_everywhere(TWO, each); cut_everywhere(SEVN, each); }
    cut_unkey(TWO);
    cut_unkey(SEVN);
    carrier(TWO); carrier(SEVN);
    carrier_fails(TWO, 12u); carrier_fails(SEVN, 12u);
    for (uint8_t r = 0; r < 2u; r++) { unit(r); lower(TWO); lower(SEVN); superhet(TWO); superhet(SEVN);
        for (unsigned p = 0; p < 2u; p++) { channel1(TWO, p); channel1(SEVN, p); } }
    unit(1u);
    /* 6 m FM in this image: HF's own rule, whatever the knob (10 m keys by the IF, as the release) */
    pmr171_spur_tx = 1u; pmr171_vub_knobs.pa_level = 5u;
    CHECK(why(52500000u, DEMOD_FM) == 0u && bk[0x36] == 0xFF90u && txc_fmpl_p == TXC_FMPL_START, "6 m: the loop's start (%u, %04x)", noted, bk[0x36]);
    pmr171_spur_tx = 0u; pmr171_vub_knobs.pa_level = 0xffu;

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

    /* channel 1's knob: 2 m by what is written there, 70 cm its own, channel 2 as it was */
    static const struct { uint8_t s; uint16_t two; } kn[] = { { 2u, 0x19u }, { 1u, 0x32u }, { 0u, 0x64u }, { 3u, 0x0Cu }, { 6u, 1u }, { 7u, 0u }, { 8u, 0x19u }, { 0xffu, 0x19u } };
    CHECK(pmr171_vub_knobs.ch1_shift == 2u, "at rest: 2");
    for (unsigned i = 0; i < sizeof kn / sizeof kn[0]; i++)
    {
        pmr171_vub_knobs.ch1_shift = kn[i].s;
        CHECK(press(TWO) == 0u && hw.dac[1] == kn[i].two && hw.dac[2] == 0x8Cu, "2 m, %u: %x %x", kn[i].s, hw.dac[1], hw.dac[2]);
        release();
        CHECK(press(SEVN) == 0u && hw.dac[1] == (pmr171_txcal.range ? 0x18u : 0x1Cu) && hw.dac[2] == 0x64u, "70 cm, %u: %x %x", kn[i].s, hw.dac[1], hw.dac[2]);
        release();
    }
    pmr171_vub_knobs.ch1_shift = 1u;
    df.tune_new = 7100000u; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL);
    const unsigned hf = hw.dac[1];
    run(TRX_MODE_RX, false, NULL);
    pmr171_vub_knobs.ch1_shift = 2u;
    run(TRX_MODE_TX, false, NULL);
    CHECK(hw.dac[1] == hf, "the knob leaves HF alone");
    run(TRX_MODE_RX, false, NULL);
}
#endif

#if PMR171_VU_BENCH
/* the words the probe reads and writes: none of them loaded, so a start sets each, whatever the DTCM held */
#include "vub_runwords.h"
#include "vub_osc.h"

static void start(void)
{
    const uintptr_t lo = (uintptr_t)__start_vub_ram, hi = (uintptr_t)__stop_vub_ram, k = (uintptr_t)&pmr171_vub_knobs, t = (uintptr_t)&pmr171_vub_timer;
    CHECK(k >= lo && k + sizeof pmr171_vub_knobs <= hi && t >= lo && t + sizeof pmr171_vub_timer <= hi, "the knobs and the timer are not both in VUB_RAM");
    memset(__start_vub_ram, 0xA5, hi - lo);
    Pmr171VuBench_Start();
    static const uint8_t at_start[4] = { 0xFFu, 0x02u, 0x64u, 0xFFu };
    CHECK(memcmp((const void *)&pmr171_vub_knobs, at_start, 4) == 0, "the four bytes at a start");
    static const uint32_t words_at[2] = { 0x00FFFF00u, 0xFFFF0000u };
    const uintptr_t f = (uintptr_t)&pmr171_vub_if;
    CHECK(f >= lo && f + sizeof pmr171_vub_if <= hi && memcmp((const void *)&pmr171_vub_if, words_at, 8) == 0 && Pmr171VuBench_UsedIf() == NOT_USED, "the two words at a start");
    CHECK(pmr171_vub_timer.on_ms == 0u && pmr171_vub_timer.rest_ms == VUB_REST_MS && pmr171_vub_timer.cut == 0u, "the timer at a start: %u", (unsigned)pmr171_vub_timer.rest_ms);
    for (const uint8_t *p = (const uint8_t *)lo; p < (const uint8_t *)hi; p++) CHECK(*p != 0xA5u, "a byte left as the DTCM had it");
    CHECK(txlast_starts == 1u && Pmr171VuBench_UsedWord() == UNUSED, "the record at a start");
}
#endif

int main(void)
{
    ts.tx_audio_source = TX_AUDIO_MIC;
    ts.iq_freq_mode = 4;
    ts.cw_sidetone_freq = 750u;
    for (unsigned i = 0; i < 2u; i++) ts.tx_adj_gain_var[i].i = ts.tx_adj_gain_var[i].q = 1.0f;
#if PMR171_VU_BENCH
    start();
    rules();
    words();
    image();
    runwords();
    osc();
#else
    /* the switch off: every V/UHF frequency refused with 57, in FM on the very unit the bench image would open */
    unit(1u);
    unsigned n = 0;
    for (uint32_t mhz = 118u; mhz <= 520u; mhz++)
        if (mhz <= 225u || mhz >= 300u) { n++; CHECK(why(mhz * 1000000u, DEMOD_FM) == (mhz >= 144u && mhz <= 148u ? TXR_SPUR : TXR_VU_UNKNOWN), "%u MHz: refused with 57, 2 m with 76 (%u)", mhz, noted); }
    CHECK(n == 108u + 221u, "%u frequencies", n);
    CHECK(bk_writes == 0u, "not one write to the BK4819 (%u)", bk_writes);
    /* and were the switch keyed there all the same: no step 8, as every build but the bench image */
    static const uint32_t vu[] = { 146520000u, 446000000u };
    ts.dmod_mode = DEMOD_FM;
    for (unsigned i = 0; i < 2u; i++)
    {
        latch.keyed = 1u; latch.key_hz = latch.check_hz = vu[i];
        CHECK(!Pmr171TxSwitch_HfKeyed(vu[i]) && Pmr171TxCarrier_Key(vu[i]) == 0 && bk_writes == 0u && !bk_tx(), "%u: step 8 written", vu[i]);
    }
    latch.keyed = 0u;
    CHECK(why(7100000u, DEMOD_USB) == 0u && bk_writes != 0u, "HF keys, with its step 8");
    (void)bk_dead; (void)bk_fail; (void)bk_late;
#endif
    (void)txrx_main; (void)set_step; (void)txlast_starts;
    (void)RadioManagement_PowerStepSet; (void)RadioManagement_PowerStepUse; (void)Board_SetPaBiasValue;
    printf("vubench (switch %d): %d checks, %d failed\n", PMR171_VU_BENCH, checks, fails);
    return fails != 0;
}
