/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the bench image's lines in the meters and the TX protection glue, both files whole, in test_meters_glue.c's
 * frame with PMR171_VU_BENCH on.  Built twice: the bench image's own meter numbers, and made-up ones (VUB_FILLED). */
#include <math.h>
#include "rfp_board.h"
#include "vubench.h"
int Pmr171VuBench_Cut(void);
uint32_t Pmr171VuBench_UsedWord(void);
uint32_t Pmr171VuBench_UsedIf(void);
uint32_t Pmr171VuBench_UsedMore(void);
uint32_t Pmr171VuBench_UsedOsc(void);
uint32_t Pmr171VuBench_UsedWrote(void);
int Pmr171VuBench_W15(void);
void Pmr171VuBench_Record(uint16_t fwd, uint16_t rev);
void Pmr171VuBench_StepTick(void);
void Pmr171Meters_TxLastStart(void);
rfp_board_t pmr171_board;
#define main mtr_main
#include "test_meters_glue.c"
#undef main

static int bench_cut;
int Pmr171VuBench_Cut(void) { return bench_cut; }
static uint32_t used = 0xEEEEEEEEu;     /* the bytes the switch and carrier glue say the key-up read */
uint32_t Pmr171VuBench_UsedWord(void) { return used; }
uint32_t Pmr171VuBench_UsedIf(void) { return ~used; }
static unsigned recs, steps;
static uint32_t rec_last;
void Pmr171VuBench_Record(uint16_t f, uint16_t r) { recs++; rec_last = (uint32_t)f | (uint32_t)r << 16; }
void Pmr171VuBench_StepTick(void) { steps++; }
uint32_t Pmr171VuBench_UsedMore(void) { return used ^ 0x55u; }
uint32_t Pmr171VuBench_UsedOsc(void) { return used ^ 0x56u; }
uint32_t Pmr171VuBench_UsedWrote(void) { return used ^ 0x57u; }
static int w15;                         /* the switch glue's: this key-up took the 15 W stop */
int Pmr171VuBench_W15(void) { return w15 && ts.txrx_mode == TRX_MODE_TX; }

/* the row's V/UHF factor the glue has in use at hz, and the forward watts Watt protection got at a fixed reading */
static uint16_t factor(uint32_t hz)
{
    dial_hz = hz;
    (void)Pmr171Meters_VuUncal();
    return Pmr171Meters_State()->b->limit_x100[1];
}
static float limit_at(uint32_t hz, uint16_t count)
{
    dial_hz = hz;
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(count, 60);
    Pmr171Meters_PwrRestart();
    CHECK(updates(5) == 5, "%u Hz: no result", (unsigned)hz);
    ts.txrx_mode = TRX_MODE_RX;
    return fwd_last;
}

static float limit_w(uint32_t hz) { return limit_at(hz, 1500u); }

static void t_factor(void)
{
    static const uint32_t none[] = { 14200000u, 118000000u, 143990000u, 160000000u, 222000000u, 460000000u };
    const uint16_t hf = bd()->limit_x100[0];
    CHECK(factor(146520000u) != 0u && Pmr171Meters_VuUncal() == 0, "2 m: its watts known");
    CHECK(factor(446000000u) != 0u && Pmr171Meters_VuUncal() == 0, "70 cm: its watts known");
    pmr171_board.a = 1u;
    CHECK(factor(146520000u) == 0u && Pmr171Meters_VuUncal() != 0, "another variant: not known");
    pmr171_board.a = 2u;
    for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++)
        CHECK(factor(none[i]) == 0u && Pmr171Meters_VuUncal() != 0, "%u Hz: outside the bench bands, not known", (unsigned)none[i]);
    CHECK(Pmr171Meters_State()->b->limit_x100[0] == hf && Pmr171Meters_State()->b->in.fwd_ch == bd()->in.fwd_ch, "the rest of the row as it was");
    CHECK(bd()->limit_x100[1] == 0u, "the table itself is not written");
}

static void t_limit(void)
{
    const float hf = limit_w(14200000u), x1 = hf * 100.0f / (float)bd()->limit_x100[0];
    const float two = limit_w(146520000u), svn = limit_w(446000000u), air = limit_w(160000000u);
    CHECK(hf > 0.0f && isnan(air), "HF read %.3f W; at 160 MHz not known, as over: %.3f", (double)hf, (double)air);
    /* the dial goes straight from band to band: each reading by its own band's line, not the last one's */
#ifdef VUB_FILLED
    CHECK(fabsf(two - 1440.0f / 50.0f) < 0.01f && fabsf(svn - 1440.0f / 40.0f) < 0.01f, "the watts Watt protection gets: %.3f and %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
#else
    CHECK(fabsf(two - 1440.0f / 51.0f) < 0.01f && fabsf(svn - 1440.0f / 30.0f) < 0.01f, "the watts Watt protection gets: %.3f and %.3f, x1 %.3f", (double)two, (double)svn, (double)x1);
    /* Aram's keyed readings of the stock, 25 Dec 2026: counts against the analyzer's watts, within 3 percent */
    static const struct { uint32_t hz; uint16_t count; float w; } a[] = { { 449900000u, 212u, 5.01f }, { 449900000u, 216u, 5.16f }, { 446000000u, 230u, 5.66f },
        { 446000000u, 240u, 5.95f }, { 430100000u, 247u, 6.23f }, { 446000000u, 262u, 6.75f }, { 446000000u, 265u, 6.83f }, { 144200000u, 643u, 11.4f }, { 147900000u, 656u, 11.5f } };
    for (unsigned i = 0; i < sizeof a / sizeof a[0]; i++)
    {
        const float w = limit_at(a[i].hz, a[i].count);
        CHECK(fabsf(w - a[i].w) < 0.03f * a[i].w, "%u Hz, %u counts: %.2f W, measured %.2f", (unsigned)a[i].hz, a[i].count, (double)w, (double)a[i].w);
    }
    /* whatever the unit's own forward trim: it is the stock's curve's, not the line's */
    trim_v = 20u;
    CHECK(fabsf(limit_at(446000000u, 240u) - 6.0f) < 0.01f, "70 cm with a forward trim of x0.2: the same watts");
    trim_v = 100u;
    CHECK(limit_at(446000000u, 60u) < 0.1f && limit_at(146520000u, 56u) < 0.1f, "at rest: no watts");
#endif
    dial_hz = 14200000u;
}

#ifndef VUB_FILLED
/* what that does: 2 m at the stock's watts is over the 6 W cap, and is unkeyed for it; 70 cm at 5 W is not */
static uint16_t rev_count = 60u;
static uint16_t settled;       /* what forward reads from 300 ms on; 0: the same all along */
static unsigned keyed_ms(uint32_t hz, uint16_t count, unsigned max)
{
    dial_hz = hz;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    set_pwr(60, 60);
    for (unsigned i = 0; i < 1000u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    (void)Pmr171TxProtect_KeyUp();
    set_pwr(count, rev_count);
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true;
    Pmr171TxProtect_DriveOn();
    const uint32_t t0 = now_ms;
    while (ts.txrx_mode == TRX_MODE_TX && now_ms - t0 < max)
    {
        if (settled != 0u && now_ms - t0 >= 300u) set_pwr(settled, rev_count);
        tick();
        (void)Pmr171TxProtect_Tick(now_ms);
    }
    const unsigned ms = now_ms - t0;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    return ms;
}
static void t_cap(void)
{
    ts.vswr_protection_threshold = 3;
    trim_v = 20u;          /* the stock's curve then reads about a hundredth of the watts, as on Aram's radio */
    const unsigned svn = keyed_ms(446000000u, 212u, 3000u), two = keyed_ms(146520000u, 650u, 3000u);
    trim_v = 100u;
    CHECK(svn >= 3000u, "70 cm at 5 W: stays keyed (%u ms, trip %u)", svn, pmr171_txpr_trip_last);
    CHECK(two < 1000u, "2 m at 11.5 W: unkeyed (%u ms, trip %u)", two, pmr171_txpr_trip_last);
    printf("  2 m at 650 counts: unkeyed %u ms after the drive, trip %u\n", two, pmr171_txpr_trip_last);
    /* vu-bench-11: the 15 W stop.  (count - 60) / 51: 8.9 W is 514, 14.5 W 800, 16 W 876, 18.8 W, twice 8.9 as the detector starts, 1020 */
    CHECK(keyed_ms(146520000u, 514u, 3000u) < 1000u && pmr171_txpr_trip_last == TXPR_WATT_HIGH, "2 m at 8.9 W without it: unkeyed");
    w15 = 1;
    CHECK(keyed_ms(146520000u, 514u, 3000u) >= 3000u, "8.9 W with it: stays keyed (trip %u)", pmr171_txpr_trip_last);
    CHECK(keyed_ms(146520000u, 800u, 3000u) >= 3000u, "14.5 W with it: stays keyed (trip %u)", pmr171_txpr_trip_last);
    const unsigned sixteen = keyed_ms(146520000u, 876u, 3000u);
    CHECK(sixteen < 1600u && pmr171_txpr_trip_last == TXPR_WATT_HIGH, "16 W with it: unkeyed (%u ms, trip %u)", sixteen, pmr171_txpr_trip_last);
    printf("  2 m with the 15 W stop, 16 W: unkeyed %u ms after the drive\n", sixteen);
    settled = 514u;
    CHECK(keyed_ms(146520000u, 1020u, 3000u) >= 3000u, "8.9 W, read as 18.8 for the first 300 ms: stays keyed (trip %u)", pmr171_txpr_trip_last);
    settled = 0u;
    CHECK(keyed_ms(146520000u, 1020u, 3000u) <= 1100u, "18.8 W all along: unkeyed, with nothing taken off for the detector's start");
    CHECK(keyed_ms(146520000u, 1500u, 3000u) <= 750u, "28 W: sooner");
    pmr171_watt_w = 5u;
    CHECK(keyed_ms(146520000u, 514u, 3000u) <= 1000u, "a lower limit the user set still holds");
    pmr171_watt_w = TXPR_WATT_HF_DEFAULT;
    w15 = 0;
    CHECK(keyed_ms(146520000u, 514u, 3000u) < 1000u && Pmr171TxProtect_WattLimit(146520000u) == 6u, "the next key-up without it: 6 W again");
    /* 70 cm at 3.3 W with half of it back: the SWR trip, on the reflected side read at forward's counts a watt */
    rev_count = 60u + 50u;
    const unsigned bad = keyed_ms(446000000u, 160u, 3000u);
    rev_count = 60u;
    CHECK(bad < 3000u && pmr171_txpr_trip_last == TXPR_VSWR_HIGH, "half of it back: unkeyed (%u ms, trip %u)", bad, pmr171_txpr_trip_last);
    printf("  70 cm, SWR 5.8: unkeyed %u ms after the drive\n", bad);
    dial_hz = 14200000u;
}
#endif

/* the false SWR (row 2, 25 Dec 2026: 5.37 on 2 m into a good load, reflected at rest): none at any forward count of a
 * key-up's rise, whatever the unit's trims; a real mismatch still reads and still unkeys; the record says at what counts */
static void t_swr(void)
{
    static const uint32_t hz[] = { 144010000u, 146520000u, 147990000u, 430010000u, 446000000u, 449990000u };
    static const uint16_t rest[] = { 42u, 62u, 66u };
    const meters_t *m = Pmr171Meters_State();
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++)
        for (unsigned t = 20u; t <= 100u; t += 40u)
        {
            float worst = 0.0f;
            trim_v = (uint16_t)t;
            dial_hz = hz[i];
            ts.txrx_mode = TRX_MODE_TX;
            meters_txlast_key(&pmr171_txlast, true, 1000, hz[i], 25);
            for (unsigned r = 0; r < 3u; r++)
                for (uint16_t f = 60u; f <= 700u; f += 4u)
                {
                    set_pwr(f, rest[r]);
                    Pmr171Meters_PwrRestart();
                    CHECK(updates(5) == 5, "no result");
                    if (!(m->trip_swr <= worst)) worst = m->trip_swr;
                }
            CHECK(worst == 1.0f && pmr171_txlast.swr_x100 == 100u, "%u Hz, trim %u: reflected at rest reads SWR %.2f", (unsigned)hz[i], t, (double)worst);
            /* reflected at a quarter of forward's counts over the rest: 3.0 on the line, if both sides read alike */
            const uint16_t f = 60u + 240u, rv = 60u + 60u;
            set_pwr(f, rv);
            Pmr171Meters_PwrRestart();
            (void)updates(5);
#ifndef VUB_FILLED
            CHECK(m->trip_swr > 2.99f && m->trip_swr < (hz[i] < 200000000u ? 3.4f : 3.01f), "%u Hz: a mismatch reads %.2f", (unsigned)hz[i], (double)m->trip_swr);
#endif
            CHECK(m->trip_swr > 2.0f && pmr171_txlast.at_swr.counts == (f | (uint32_t)rv << 16) && pmr171_txlast.at_swr.fwd_mw > 1000u, "%u Hz: the record at the highest SWR: %08x", (unsigned)hz[i], (unsigned)pmr171_txlast.at_swr.counts);
            set_pwr(200, 62);
            for (unsigned k = 0; k < 8u; k++) { Pmr171Meters_PwrRestart(); (void)updates(5); }     /* reflected under 72 counts: the mean of eight */
            Pmr171Meters_PwrRestart();
            (void)updates(5);
            CHECK(pmr171_txlast.at_end.counts == (200u | 62u << 16) && pmr171_txlast.at_end.rev_mw == 1u && pmr171_txlast.at_swr.counts == (f | (uint32_t)rv << 16), "%u Hz: and at the end: %08x", (unsigned)hz[i], (unsigned)pmr171_txlast.at_end.counts);
            meters_txlast_key(&pmr171_txlast, false, 2000, hz[i], 25);
            ts.txrx_mode = TRX_MODE_RX;
        }
    trim_v = 100u;
    dial_hz = 14200000u;
    ts.txrx_mode = TRX_MODE_TX; set_pwr(2000, 200); Pmr171Meters_PwrRestart(); (void)updates(5);
    CHECK(m->vu_row == NULL, "HF keeps its own meter");
    ts.txrx_mode = TRX_MODE_RX;
}

/* Watt protection on V/UHF never under the stock's curve at either trim with the Power meter scale, nor under the line:
 * so it never acts later than the image of 77511782e, which took the larger of the two */
static void t_larger(void)
{
    static const uint32_t hz[] = { 146520000u, 446000000u };
    static const uint16_t trims[] = { 20u, 100u, 200u }, scales[] = { 50u, 100u, 1400u, 2300u, 5000u };
    const uint16_t scale = pmr171_meter_scale;
    unsigned over = 0, line = 0;
    meters_board_t b = *bd();
    b.fwd_curve_a = 0.0f;
    for (unsigned i = 0; i < 2u; i++)
        for (unsigned t = 0; t < 3u; t++)
            for (unsigned s = 0; s < 5u; s++)
                for (uint16_t c = 60u; c <= 860u; c += 5u)
                {
                    trim_v = trims[t]; pmr171_meter_scale = scales[s];
                    const float got = limit_at(hz[i], c), l = vub_watts(vub_band(6u, 2u, hz[i]), c);
                    meters_power_t p = { .swr = 1.0f };
                    meters_power_scaled(&b, c, 60.0f, swrm.sensor_null, 100u, trims[t], scales[s], &p);
                    const float want = p.shown_w > l ? p.shown_w : l;
                    CHECK(fabsf(got - want) <= 0.011f, "%u Hz, %u counts, trim %u, scale %u: %.2f W, the larger is %.2f", (unsigned)hz[i], c, trims[t], scales[s], (double)got, (double)want);
                    if (p.shown_w > l && l > 0.5f && l < 15.0f) { over++; CHECK(scales[s] > 100u, "the curve is the larger at scale %u", scales[s]); }
                    else line++;
                }
    CHECK(over > 100u && line > 100u, "each is the larger somewhere: %u, %u", over, line);
    trim_v = 100u; pmr171_meter_scale = scale;
    dial_hz = 14200000u;
}

/* the record's last word: the four bytes the key-up read, past the unkey, and the next key-up's own */
static void t_used(void)
{
    extern uint32_t __start_vub_ram[], __stop_vub_ram[];
    CHECK((uintptr_t)&pmr171_txlast >= (uintptr_t)__start_vub_ram && (uintptr_t)&pmr171_txlast + sizeof pmr171_txlast <= (uintptr_t)__stop_vub_ram, "the record is not in VUB_RAM");
    CHECK(offsetof(meters_txlast_t, vub_used) == 52u * 4u && offsetof(meters_txlast_t, vub_if) == 53u * 4u && offsetof(meters_txlast_t, vub_factor) == 54u * 4u
          && offsetof(meters_txlast_t, vub_more) == 55u * 4u && offsetof(meters_txlast_t, vub_osc) == 56u * 4u && offsetof(meters_txlast_t, vub_wrote) == 57u * 4u && sizeof(meters_txlast_t) == 58u * 4u, "the bytes are word 52, the words' 53, the factor 54, the run word 55, the osc word 56 and what 0x36 got 57, of 58");
    memset(&pmr171_txlast, 0xA5, sizeof pmr171_txlast);
    Pmr171Meters_TxLastStart();
    CHECK(pmr171_txlast.magic == METERS_TXLAST_MAGIC && pmr171_txlast.keyups == 0u && pmr171_txlast.flags == 0u, "the record at a start");
    static const uint32_t w[] = { 0xFF4B02FFu, 0x006402FFu, 0xEEEEEEEEu };
    for (unsigned i = 0; i < 3u; i++)
    {
        used = w[i];
        Pmr171Meters_TxLastKey(1, 1000u * i, 446000000u, 1, 25);
        CHECK(pmr171_txlast.vub_used == w[i] && pmr171_txlast.keyups == i + 1u, "key-up %u: its bytes %08x", i + 1u, (unsigned)pmr171_txlast.vub_used);
        Pmr171Meters_TxLastKey(0, 1000u * i + 500u, 446000000u, 1, 25);
        used = 0x12345678u;
        Pmr171Meters_TxLastKey(0, 1000u * i + 600u, 446000000u, 1, 25);
        CHECK(pmr171_txlast.vub_used == w[i] && pmr171_txlast.vub_if == ~w[i] && pmr171_txlast.vub_more == (w[i] ^ 0x55u) && pmr171_txlast.vub_osc == (w[i] ^ 0x56u) && pmr171_txlast.vub_wrote == (w[i] ^ 0x57u), "after key-up %u: %08x %08x", i + 1u, (unsigned)pmr171_txlast.vub_used, (unsigned)pmr171_txlast.vub_if);
    }
    used = 0xEEEEEEEEu;
}

/* word 54: the highest factor at a reading of the key-up, in millionths; the next key-up starts it again */
static void t_highest(void)
{
    static const float pf[] = { 0.0001f, 0.0100f, 0.0005f, 0.4f, NAN, -1.0f };
    static const uint32_t want[] = { 100u, 10000u, 10000u, 400000u, 400000u, 400000u };
    ts.txrx_mode = TRX_MODE_TX;
    dial_hz = 446000000u;
    Pmr171Meters_TxLastKey(0, now_ms, dial_hz, 1, 25);
    Pmr171Meters_TxLastKey(1, now_ms, dial_hz, 1, 25);
    CHECK(pmr171_txlast.vub_factor == 0u, "a key-up starts at 0: %u", (unsigned)pmr171_txlast.vub_factor);
    for (unsigned i = 0; i < sizeof pf / sizeof pf[0]; i++)
    {
        ts.tx_power_factor = pf[i];
        for (unsigned n = 0; n < 40u; n++) tick();
        CHECK(pmr171_txlast.vub_factor == want[i], "%f: %u", (double)pf[i], (unsigned)pmr171_txlast.vub_factor);
    }
    ts.tx_power_factor = 1.0f;
    ts.txrx_mode = TRX_MODE_RX;
    Pmr171Meters_TxLastKey(0, now_ms, dial_hz, 1, 25);
    for (unsigned n = 0; n < 40u; n++) tick();
    CHECK(pmr171_txlast.vub_factor == 400000u, "and stays past the unkey: %u", (unsigned)pmr171_txlast.vub_factor);
    Pmr171Meters_TxLastKey(1, now_ms, dial_hz, 1, 25);
    CHECK(pmr171_txlast.vub_factor == 0u, "the next starts at 0: %u", (unsigned)pmr171_txlast.vub_factor);
    Pmr171Meters_TxLastKey(0, now_ms, dial_hz, 1, 25);
    dial_hz = 14200000u;
}

/* word 8: the two DACs as keyed, channel 1 in the low half, also when no power was ever read (channel 1 at 0) */
static void t_dacs(void)
{
    static const uint32_t ch1[] = { 0u, 1u, 3u, 6u, 12u, 25u };
    for (unsigned i = 0; i < 2u * (sizeof ch1 / sizeof ch1[0]); i++)
    {
        const uint32_t v = ch1[i / 2u] << 4;
        ts.txrx_mode = TRX_MODE_RX;
        dial_hz = 146520000u;
        set_pwr(60, 60);
        for (unsigned n = 0; n < 40u; n++) tick();
        Pmr171Meters_TxLastKey(0, now_ms, dial_hz, 1, 25);
        Pmr171Meters_TxLastKey(1, now_ms, dial_hz, 1, 25);
        ts.txrx_mode = TRX_MODE_TX;
        dac_out[1] = v; dac_out[2] = 0x8C0u;
        set_pwr(i & 1u ? 134 : 60, 60);          /* some power, or none at all */
        for (unsigned n = 0; n < 40u; n++) tick();
        CHECK(pmr171_txlast.dac == (v | 0x8C00000u), "channel 1 at %u: word 8 is %08x", (unsigned)ch1[i / 2u], (unsigned)pmr171_txlast.dac);
        dac_out[1] = dac_out[2] = 0u;
        ts.txrx_mode = TRX_MODE_RX;
        Pmr171Meters_TxLastKey(0, now_ms, dial_hz, 1, 25);
        for (unsigned n = 0; n < 40u; n++) tick();
        CHECK(pmr171_txlast.dac == (v | 0x8C00000u), "and past the unkey: %08x", (unsigned)pmr171_txlast.dac);
    }
    dial_hz = 14200000u;
}

/* .cut, and nothing else wrong: the main loop unkeys at its next turn, with the PTT still held */
static void t_cut(void)
{
    ts.vswr_protection_threshold = 3;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false;
    set_pwr(300, 0);
    for (unsigned i = 0; i < 200u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    const int k = Pmr171TxProtect_KeyUp();
    CHECK(k == TXPR_OK, "a key-up is allowed: %s", txpr_text((txpr_reason_t)k));
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true;
    Pmr171TxProtect_DriveOn();
    unsigned u0 = unkeys;
    for (unsigned i = 0; i < 20u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    CHECK(unkeys == u0 && ts.txrx_mode == TRX_MODE_TX, "keyed 200 ms, no cut: stays keyed (trip %u)", pmr171_txpr_trip_last);
    bench_cut = 1;
    tick(); (void)Pmr171TxProtect_Tick(now_ms);
    CHECK(unkeys == u0 + 1u && ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req, "the cut: unkeyed at the next turn, the PTT request dropped (%u)", unkeys - u0);
    bench_cut = 0;
}

/* a carrier the unkey could not take down: nothing said while it is tried, then the words, again and again */
static void t_left(void)
{
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false;
    unsigned said = 0;
    for (unsigned i = 0; i < 200u; i++) { left = i & 1u; tick(); const char *t = Pmr171TxProtect_Tick(now_ms); said += t != NULL; }
    CHECK(said == 0u, "%u texts while it is tried", said);
    left = 2;
    const uint32_t t0 = now_ms;
    for (unsigned i = 0; i < 1000u; i++) { tick(); const char *t = Pmr171TxProtect_Tick(now_ms); if (t) { CHECK(strstr(t, "CARRIER MAY STILL BE ON") != NULL, "%s", t); said++; } }
    CHECK(said >= (now_ms - t0) / 1000u && said >= 2u, "said %u times in %u ms", said, (unsigned)(now_ms - t0));
    left = 0;
}

int main(void)
{
    ts.voltmeter_calibrate = 100;
    swrm.sensor_null = 100;
    ts.power_level = 20;
    ts.tx_power_factor = 1.0f;
    pmr171_board.model = METERS_PMR171;
    pmr171_board.a = 2u;
    good_adc1();
    for (unsigned i = 0; i < 700u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }   /* 7 s of receive: the PA temperature and the supply read */
    t_used();
    t_factor();
    t_limit();
    t_larger();
    t_swr();
    t_cut();
    t_left();
    t_highest();
    t_dacs();
#ifndef VUB_FILLED
    t_cap();
#endif
    (void)mtr_main;
    printf("vubench meters and protection glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
