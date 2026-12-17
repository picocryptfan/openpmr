/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's tx-carrier glue (pmr171_txcarrier_glue.c, included with its
 * hardware calls recorded; tx-carrier-2, the fixes of tx-review-4's findings 1, 2, 5, 6;
 * tx-carrier-3, tx-review-5's findings 1, 3, 4).
 */
#include <stdio.h>
#include <string.h>
#include "rfpath.h"
#include GLUE_SRC

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

stub_ts_t ts;
enum { EV_SI = 1, EV_BK, EV_EXP, EV_TUNE, EV_SW };
static struct { int ev; unsigned a, v; } evs[256];
static unsigned nev, delays;
static uint32_t busy_ms;        /* SPI2 busy this long: every unkey BK4819 write fails */
static unsigned si_fail, exp_fail;   /* tries of each that fail */
static int zero_if;
static int cal_ok = 1;
static int32_t cal;
int Pmr171EepromCal_BkCal(int32_t *c) { if (!cal_ok) return -1; *c = cal; return 0; }
/* txc-fm-digi-3: the band index is 20 + the dial in MHz / 100; the level of each band is in fm_lvl[], -1 not held */
static uint8_t plan_v = EEPROMCAL_PLAN_ALL, pwr_step = 5;
static int fm_lvl[256];
uint8_t Pmr171EepromCal_Plan(void) { return plan_v; }
uint8_t Pmr171EepromCal_BandIndex(uint32_t hz) { return (uint8_t)(20u + hz / 100000000u); }
int Pmr171EepromCal_FmPaLevel(uint8_t band) { return fm_lvl[band]; }
uint8_t RadioManagement_PowerStepSet(void) { return pwr_step; }
static uint8_t pwr_now;   /* fm-10m: the step in effect, 0 none (then the step set, as radio_management.c) */
uint8_t RadioManagement_PowerStep(void) { return pwr_now ? pwr_now : pwr_step; }
static int if_ok = 1;
static uint32_t if_hz = 58500000u;  /* made up: the imported TX IF */
int Pmr171EepromCal_TxIf(uint32_t *hz) { if (!if_ok) return -1; *hz = if_hz; return 0; }

static void ev(int e, unsigned a, unsigned v)
{
    if (nev < 256u) { evs[nev].ev = e; evs[nev].a = a; evs[nev].v = v; nev++; }
}
static uint8_t var_a = 1, var_b = 0;
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { memset(v, 0, sizeof *v); v->a = var_a; v->b = var_b; return 1; }
bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t g) { (void)g; return d == DEMOD_CW || zero_if; }
void HAL_Delay(uint32_t ms) { delays++; busy_ms = busy_ms > ms ? busy_ms - ms : 0; }
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len) { (void)val; if (si_fail) { si_fail--; return 1; } ev(EV_SI, reg, (unsigned)len); return 0; }
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t v, int keyed)
{
    if (busy_ms != 0u) return 1;  /* the BK4819 glue drops a write while SPI2 isn't free */
    (void)keyed;
    ev(EV_BK, reg, v);
    return 0;
}
int Pmr171TxSwitch_HfKeyed(uint32_t hz) { return hz < 30000000u; }
int Pmr171TxSwitch_Other(const txsw_op_t *o) { if (exp_fail) { exp_fail--; return 1; } ev(EV_EXP, o->a, o->v); return 0; }
unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops) { (void)ops; return 3u; }
unsigned Pmr171TxSwitch_Run(const txsw_op_t *ops, unsigned n, int stop) { (void)ops; ev(EV_SW, n, (unsigned)stop); return n; }
static void rx_tune(void) { ev(EV_TUNE, 0, 0); }

static int find(int e, unsigned a, unsigned v, unsigned from)
{
    for (unsigned i = from; i < nev; i++)
        if (evs[i].ev == e && (a == 0xFFFFu || evs[i].a == a) && (v == 0xFFFFFu || evs[i].v == v)) return (int)i;
    return -1;
}
static unsigned count(int e) { unsigned n = 0; for (unsigned i = 0; i < nev; i++) n += evs[i].ev == e; return n; }
static uint32_t bk_hz(void)     /* the last 0x38/0x39 pair in tens of Hz, as Hz */
{
    uint32_t lo = 0, hi = 0;
    for (unsigned i = 0; i < nev; i++)
    {
        if (evs[i].ev == EV_BK && evs[i].a == 0x38) lo = evs[i].v;
        if (evs[i].ev == EV_BK && evs[i].a == 0x39) hi = evs[i].v;
    }
    return (lo | hi << 16) * 10u;
}
static int plan_eq(const si5351_plan_t *a, const si5351_plan_t *b)
{
    if (a->n != b->n) return 0;
    for (unsigned i = 0; i < a->n; i++)
        if (a->w[i].reg != b->w[i].reg || a->w[i].len != b->w[i].len || memcmp(a->w[i].val, b->w[i].val, a->w[i].len) != 0) return 0;
    return 1;
}
static void unkey(void) { Pmr171TxCarrier_Unkey(0); Pmr171TxCarrier_Unkey(1); }

int main(void)
{
    /* tx-review-5 finding 1: the exciter's mirror not known on any board (the model table): SSB
     * refused at every translation, AM and FM refused when translated, AM at zero translation keys
     * with CLK2 = 4 x IF and the BK4819 at dial + IF; the TX DSP's sideband is left as UHSDR's */
    for (int32_t m = 0; m <= 4; m++)
    {
        ts.dmod_mode = DEMOD_USB;
        ts.iq_freq_mode = m;
        nev = 0;
        CHECK(Pmr171TxCarrier_Refused(14200000u) == (unsigned)TXC_NK_IQ && Pmr171TxCarrier_Key(14200000u) == 1
              && nev == 0, "USB, iq mode %d: refused, nothing written", (int)m);
        ts.dmod_mode = DEMOD_AM;
        CHECK((Pmr171TxCarrier_Refused(14200000u) == 0u) == (m == 0), "AM, iq mode %d: %s", (int)m, m ? "refused" : "may key");
    }
    {
        txc_in_t in;
        si5351_plan_t p;
        uint32_t out = 0;
        ts.dmod_mode = DEMOD_AM;
        ts.iq_freq_mode = 0;
        nev = 0;
        CHECK(txc_fill(&in, 14200000u) && in.iq_path == TXC_IQ_NK && in.si_offset_hz == 0, "AM: not known, no offset");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && !Pmr171TxCarrier_InvertSb(), "AM at zero translation: keys, sideband as UHSDR's");
        CHECK(in.tx_if_hz == if_hz, "the imported TX IF filled");   /* txif-import */
        CHECK(si5351_tx_plan(SI5351_CLK0_HZ, if_hz, 0, &p, &out) == 0 && plan_eq(&p, &txc_seq.si)
              && bk_hz() == 14200000u + if_hz && bk_hz() - out / 4u == 14200000u, "AM: the carrier on the dial, at the imported IF");
        unkey();
    }
    {
        txc_in_t in;
        ts.iq_freq_mode = 4;
        zero_if = 1;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == 0, "zero IF: no offset");
        zero_if = 0;
        ts.dmod_mode = DEMOD_CW;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == 0, "CW: no offset");
        ts.dmod_mode = DEMOD_AM;
        ts.iq_freq_mode = 0;
    }
    /* finding 5: a keyed move rewrites the Si5351 TX state and 0x38/0x39; none unkeyed or unmoved */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key 14.2");
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14200000u) == 0 && nev == 0, "no move: nothing written");
        CHECK(Pmr171TxCarrier_Move(14250000u) == 0, "move to 14.25");
        const int i38 = find(EV_BK, 0x38, 0xFFFFFu, 0);
        CHECK(count(EV_SI) == txc_seq.si.n && txc_seq.si.n > 0 && evs[0].ev == EV_SI && i38 > 0
              && find(EV_SI, 0xFFFFu, 0xFFFFFu, (unsigned)i38) < 0, "move: the Si5351 first, then 0x38/0x39");
        CHECK(bk_hz() == 14250000u - 12000u + if_hz + 12000u, "move: BK4819 at %lu, the imported IF", (unsigned long)bk_hz());
        CHECK(count(EV_BK) == 2u && count(EV_EXP) == 0u, "move: only 0x38/0x39");
        CHECK(!Pmr171TxCarrier_MoveRefused(14260000u), "an AM move may go on");
        ts.dmod_mode = DEMOD_CW;
        nev = 0;
        CHECK(Pmr171TxCarrier_MoveRefused(14260000u) && Pmr171TxCarrier_Move(14260000u) != 0 && nev == 0,
              "a move step 8 refuses writes nothing and unkeys");
        ts.dmod_mode = DEMOD_AM;
        unkey();
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14300000u) == 0 && nev == 0 && !Pmr171TxCarrier_MoveRefused(14300000u), "unkeyed: no move");
    }
    /* finding 4: the BK4819 calibration c from id 546 at key-up; not loaded refuses */
    {
        txc_in_t in;
        cal = 1000;     /* made up: +100 ppm */
        CHECK(txc_fill(&in, 14200000u) && in.bk_cal == 1000, "c from the store: %ld", (long)in.bk_cal);
        CHECK(Pmr171TxCarrier_Refused(14200000u) == 0u, "c loaded: may key");
        cal_ok = 0;
        CHECK(!txc_fill(&in, 14200000u) && Pmr171TxCarrier_Refused(14200000u) != 0u, "c not loaded: refused");
        cal_ok = 1;
        cal = 0;
    }
    /* finding 6: step 8's failure path in the stock's unkey order */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        Pmr171TxCarrier_Abort(rx_tune);
        const int si = find(EV_SI, 0xFFFFu, 0xFFFFFu, 0), tn = find(EV_TUNE, 0, 0, 0);
        const int on = find(EV_BK, 0x30, 0xBFF1, 0), sw = find(EV_SW, 3, 0, 0);
        CHECK(si == 0 && tn > si && on > tn && sw > on && sw == (int)nev - 1,
              "abort order: Si5351 %d, tune %d, BK4819 receive-on %d, switch %d", si, tn, on, sw);
        nev = 0;
        Pmr171TxCarrier_Abort(rx_tune);   /* refused: nothing of step 8 was written */
        CHECK(nev == 2u && evs[0].ev == EV_TUNE && evs[1].ev == EV_SW, "abort unkeyed: the tune and the switch only");
    }
    /* finding 2: a busy SPI2 at unkey still writes the receive values; one that never frees latches */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        delays = 0;
        busy_ms = 20u;
        unkey();
        CHECK(find(EV_BK, 0x37, 0x1F0F, 0) >= 0 && find(EV_BK, 0x30, 0, 0) >= 0 && find(EV_BK, 0x30, 0xBFF1, 0) >= 0,
              "busy SPI2: the receive values written");
        CHECK(delays >= 20u && !Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 0u
              && Pmr171TxCarrier_Refused(14200000u) == 0u, "busy SPI2: waited, no fault");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        delays = 0;
        busy_ms = 1000000u;
        unkey();
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 3u, "never free: latched, %u counted", (unsigned)pmr171_txc_unkey_fails);
        CHECK(delays == 3u * (TXC_UNKEY_TRIES - 1u), "bounded: %u waits", delays);
        busy_ms = 0;
        CHECK(Pmr171TxCarrier_Refused(14200000u) != 0u && Pmr171TxCarrier_Refused(7100000u) != 0u
              && Pmr171TxCarrier_Faulted(), "every key-up refused until a restart");
    }
    /* tx-review-5 finding 3: a keyed move whose write fails refuses every move from then, so the
     * caller's off-band path (RadioManagement_ChangeFrequency, called again) unkeys at once */
    {
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        si_fail = 1000000u;     /* the move's Si5351 TX state doesn't go out */
        CHECK(Pmr171TxCarrier_Move(14250000u) != 0 && nev == 0, "failed move: 1, nothing written");
        si_fail = 0;
        CHECK(Pmr171TxCarrier_MoveRefused(14250000u) && Pmr171TxCarrier_MoveRefused(14200000u), "failed move: every move refused");
        unkey();
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && !Pmr171TxCarrier_MoveRefused(14250000u), "a new key-up clears it");
        nev = 0;
        busy_ms = 1000000u;     /* 0x38/0x39 dropped */
        CHECK(Pmr171TxCarrier_Move(14300000u) != 0 && count(EV_BK) == 0u && Pmr171TxCarrier_MoveRefused(14300000u),
              "dropped 0x38: refused, the caller unkeys");
        busy_ms = 0;
        unkey();
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && Pmr171TxCarrier_Move(14350000u) == 0
              && !Pmr171TxCarrier_MoveRefused(14360000u), "a move that goes out: no refusal");
        unkey();
    }
    /* tx-review-5 finding 4: the unkey's Si5351 receive state and exp 7 code retried and latched */
    {
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        si_fail = 5u;
        exp_fail = 5u;
        unkey();
        CHECK(!Pmr171TxCarrier_Faulted() && find(EV_SI, 0xFFFFu, 0xFFFFFu, 0) >= 0 && find(EV_EXP, 0xFFFFu, 0xFFFFFu, 0) >= 0,
              "a few failed tries: retried, written, no latch");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        si_fail = 1000000u;
        delays = 0;
        Pmr171TxCarrier_Unkey(0);
        si_fail = 0;
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails >= 1u && Pmr171TxCarrier_Refused(14200000u) == 0x200u,
              "Si5351 receive state never out: latched, %u counted", (unsigned)pmr171_txc_unkey_fails);
        Pmr171TxCarrier_Unkey(1);
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        txc_keyed = 1;          /* as after a key-up */
        exp_fail = 1000000u;
        Pmr171TxCarrier_Unkey(1);
        exp_fail = 0;
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 1u, "exp 7 code never out: latched");
    }
    printf("txc glue: %s\n", fails ? "FAILED" : "ok");
    {   /* txif-import: the TX IF not loaded, or out of range: a key-up that uses it refused, nothing written */
        static const struct { int ok; uint32_t hz; } c[] = { { 0, 58500000u }, { 1, 44999999u }, { 1, 200000001u } };
        ts.iq_freq_mode = 0;
        busy_ms = 0;
        for (unsigned i = 0; i < 3; i++)
        {
            txc_fault = 0;
            if_ok = c[i].ok;
            if_hz = c[i].hz;
            ts.dmod_mode = DEMOD_AM;
            nev = 0;
            CHECK(Pmr171TxCarrier_IfRefused(14200000u) && Pmr171TxCarrier_Refused(14200000u) == (unsigned)TXC_NK_IF
                  && Pmr171TxCarrier_Key(14200000u) == 1 && nev == 0, "AM, TX IF case %u: refused, nothing written (%d %u %u)", i, Pmr171TxCarrier_IfRefused(14200000u), Pmr171TxCarrier_Refused(14200000u), nev);
            ts.dmod_mode = DEMOD_FM;
            CHECK(!Pmr171TxCarrier_IfRefused(145000000u), "FM from 17 MHz, TX IF case %u: no IF needed", i);
        }
        if_ok = 1;
        if_hz = 58500000u;
        ts.dmod_mode = DEMOD_AM;
        CHECK(!Pmr171TxCarrier_IfRefused(14200000u), "AM, the TX IF loaded: not refused for it (%u)", Pmr171TxCarrier_Refused(14200000u));
    }
    {   /* txif-import: the PMR-171 (model 6) on A 2 plain: FM translated -12 kHz keys with CLK2 at
         * 4 x (IF - 12 kHz), as the sweep passed; another model, or the PMR-171 on another A, still refused */
        static const struct { uint8_t a, b; unsigned want; } r[] = {
            { 2, 6, 0u }, { 2, 5, (unsigned)TXC_NK_IQ }, { 2, 7, (unsigned)TXC_NK_IQ }, { 1, 6, (unsigned)TXC_NK_IQ }, { 3, 6, (unsigned)TXC_NK_IQ } };
        txc_in_t in;
        txc_fault = 0;
        busy_ms = 0;
        ts.dmod_mode = DEMOD_FM;
        ts.iq_freq_mode = 4;    /* FREQ_IQ_CONV_M12KHZ */
        for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++)
        {
            var_a = r[i].a;
            var_b = r[i].b;
            CHECK(Pmr171TxCarrier_Refused(7240000u) == r[i].want, "FM 7.24, A %u model %u: %u", r[i].a, r[i].b, Pmr171TxCarrier_Refused(7240000u));
        }
        var_a = 2;
        var_b = 6;
        CHECK(txc_fill(&in, 7240000u) && in.iq_path == TXC_IQ_PLAIN && in.si_offset_hz == -12000, "PMR-171 A 2: plain, CLK2's offset -12 kHz");
        ts.dmod_mode = DEMOD_USB;
        CHECK(Pmr171TxCarrier_Refused(7240000u) == 0u, "PMR-171 A 2: SSB passes step 8 (its sideband waits on the receiver check)");
        var_a = 1;
        var_b = 0;
        ts.iq_freq_mode = 0;
    }
    {   /* txc-cw-tone: the stock's CW offset inputs and the tone in 0.1 Hz from ours's table */
        txc_in_t in;
        ts.dmod_mode = DEMOD_CW;
        ts.cw_offset_mode = 7; ts.cw_lsb = 1; ts.tune = 1; ts.cw_sidetone_freq = 650;
        (void)txc_fill(&in, 7030000u);
        CHECK(in.mode == TXC_CW && in.cw_offset_mode == 7 && in.cw_lsb == 1 && in.tune == 1 && in.cw_sidetone_hz == 650,
              "CW inputs: %u %u %u %u", in.cw_offset_mode, in.cw_lsb, in.tune, (unsigned)in.cw_sidetone_hz);
        ts.cw_offset_mode = 0; ts.cw_lsb = 0; ts.tune = 0;
        ts.dmod_mode = DEMOD_FM;
        ts.fm_subaudible_tone_gen_select = 3;
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 719, "tone 3: 71.9 Hz (%u)", in.tone_dhz);
        ts.fm_subaudible_tone_gen_select = 4;       /* past the table */
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 0xFFFFu, "tone past the table: refused (%u)", in.tone_dhz);
        ts.fm_subaudible_tone_gen_select = 0;
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 0, "tone off (%u)", in.tone_dhz);
    }
#ifndef PMR171_FM_LEVEL_HOLD
    {   /* txc-fm-digi-3: FM from 28 MHz takes the band's level from Pmr171EepromCal_FmPaLevel(BandIndex(dial)) */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;   /* every other band: 3, so a wrong band index shows */
        fm_lvl[21] = 6;                                      /* 145 MHz -> band 21 */
        fm_lvl[20] = -1;                                     /* 70 MHz class (band 20): not held */
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        var_a = 2;
        var_b = 6;
        plan_v = EEPROMCAL_PLAN_ITU2;
        (void)txc_fill(&in, 145000000u);
        CHECK(txc_fill_lvl == 6 && in.pa36_fm_hi == txc_fm_pa36(6, TXC_FMPL_START, 6, 1), "FM 145 MHz: the band's level 6 (%d, %d)", txc_fill_lvl, (int)in.pa36_fm_hi);
        fm_lvl[21] = 2;
        (void)txc_fill(&in, 145000000u);
        CHECK(txc_fill_lvl == 2 && in.pa36_fm_hi == txc_fm_pa36(2, TXC_FMPL_START, 6, 1), "FM 145 MHz, the level changed to 2: followed (%d)", txc_fill_lvl);
        fm_lvl[21] = -1;
        (void)txc_fill(&in, 145000000u);
        CHECK(txc_fill_lvl == -1 && in.pa36_fm_hi == -1, "FM 145 MHz, level not held: -1, refused (%d)", (int)in.pa36_fm_hi);
        fm_lvl[21] = 6;
        plan_v = EEPROMCAL_PLAN_ITU1;
        var_b = 3;
        (void)txc_fill(&in, 145000000u);
        CHECK(txc_fill_itu == 1 && txc_fill_b == 3 && in.pa36_fm_hi == txc_fm_pa36(6, TXC_FMPL_START, 3, 1), "ITU 1, model 3: the region flag set");
        plan_v = EEPROMCAL_PLAN_ALL;
        (void)txc_fill(&in, 145000000u);
        CHECK(txc_fill_itu == 0, "plan ALL: not ITU");
        var_a = 1;
        var_b = 0;
    }
    {   /* fm-10m (PR #36 review, points 1 and 2): the glue's reading path runs the guarded loop, capped by the
         * step in effect. A meter that can't see the carrier (0.01 W) climbs P to the cap and no further. */
        static const struct { uint8_t set, now; } c[3] = { { 1, 0 }, { 10, 0 }, { 25, 1 } };
        for (unsigned k = 0; k < 3u; k++)
        {
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
            ts.dmod_mode = DEMOD_FM;
            ts.tune = 0;
            var_a = 2;
            var_b = 6;
            pwr_step = c[k].set;
            pwr_now = c[k].now;
            nev = 0;
            const int key = Pmr171TxCarrier_Key(28500000u);   /* 10 m: the switch stub keys HF under 30 MHz */
            const uint8_t eff = c[k].now ? c[k].now : c[k].set;
            unsigned over = 0;
            for (unsigned i = 0; i < 200u; i++)
            {
                Pmr171TxCarrier_Reading(0.01f);
                over += txc_fmpl_p > txc_fmpl_cap(eff);
            }
            const int w36 = find(EV_BK, 0x36, txc_fm_pa36(7, txc_fmpl_cap(eff), 6, 0) & 0xFFFFu, 0);
            CHECK(key == 0 && txc_fmpl_on && over == 0 && txc_fmpl_p == txc_fmpl_cap(eff) && (eff > 2u ? w36 >= 0 : 1),
                  "FM 28.5 MHz, step set %u in effect %u, meter blind: key %d, P %u (cap %u), %u over, 0x36 %d",
                  c[k].set, c[k].now, key, txc_fmpl_p, txc_fmpl_cap(eff), over, w36);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        pwr_step = 5;
        pwr_now = 0;
        var_a = 1;
        var_b = 0;
    }
    {   /* fm-level: the normal image holds nothing: at step 8, 0x36 is the loop's start (level 7 x 10 / 100: 0) */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        var_a = 2;
        var_b = 6;
        plan_v = EEPROMCAL_PLAN_ALL;
        pwr_step = 8;
        pwr_now = 0;
        (void)txc_fill(&in, 28500000u);
        CHECK(TXC_FMHOLD_ON == 0 && in.pa36_fm_hi == txc_fm_pa36(7, TXC_FMPL_START, 6, 0),
              "normal image: no hold, 0x36 the loop's start at step 8 (%d)", (int)in.pa36_fm_hi);
        pwr_step = 5;
        var_a = 1;
        var_b = 0;
    }
#else
    {   /* fm-level: the test-only image (-DPMR171_FM_LEVEL_HOLD) holds the step's level, 10 m and 6 m */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        var_a = 2;
        var_b = 6;
        plan_v = EEPROMCAL_PLAN_ALL;
        pwr_now = 0;
        static const uint32_t hz[2] = { 28500000u, 50100000u };
        unsigned bad = 0;
        for (unsigned b = 0; b < 2u; b++)
        {
            for (unsigned st = 0; st <= 26u; st++)
            {
                pwr_step = (uint8_t)st;
                (void)txc_fill(&in, hz[b]);
                const int want = st >= 1u && st <= 8u ? (int)st - 1 : 0;
                bad += in.pa36_fm_hi != txc_fm_pa36(want, 100u, 6, 0) || (in.pa36_fm_hi & 7) != want
                       || pmr171_fm_level_hold != want;
            }
        }
        CHECK(TXC_FMHOLD_ON == 1 && bad == 0, "hold image: steps 1-8 hold levels 0-7 on 10 m and 6 m, others 0 (%u wrong)", bad);
        pwr_step = 8;
        pwr_now = 3;
        (void)txc_fill(&in, 28500000u);
        CHECK((in.pa36_fm_hi & 7) == 2, "hold image: step set 8, in effect 3: level 2 (%d)", (int)(in.pa36_fm_hi & 7));
        pwr_now = 0;
        fm_lvl[20] = -1;   /* 28.5 and 50.1 MHz: band 20 in the stub */
        (void)txc_fill(&in, 28500000u);
        CHECK(in.pa36_fm_hi == -1, "hold image: the band's level not held: still refused (%d)", (int)in.pa36_fm_hi);
        fm_lvl[20] = 7;
        pwr_step = 6;
        nev = 0;
        const int key = Pmr171TxCarrier_Key(28500000u);
        const int k36 = find(EV_BK, 0x36, txc_fm_pa36(5, 100u, 6, 0) & 0xFFFFu, 0);
        const unsigned n0 = nev;
        unsigned moved = 0, w36 = 0;
        for (unsigned i = 0; i < 100u; i++)
        {
            Pmr171TxCarrier_Reading(i & 1u ? 0.01f : 50.0f);   /* a blind meter and one far over target, in turn */
            moved += txc_fmpl_p != TXC_FMPL_START;
        }
        for (unsigned i = n0; i < nev; i++) w36 += evs[i].ev == EV_BK && evs[i].a == 0x36u;
        CHECK(key == 0 && k36 >= 0 && moved == 0 && w36 == 0 && pmr171_fm_level_hold == 5,
              "hold image, step 6 keyed at 28.5 MHz: 0x36 at level 5 from the key-up (%d), the loop never moves it (%u, %u)",
              k36, moved, w36);
        pwr_step = 2;
        const unsigned n1 = nev;
        Pmr171TxCarrier_Reading(1.0f);
        CHECK(find(EV_BK, 0x36, txc_fm_pa36(1, 100u, 6, 0) & 0xFFFFu, n1) >= 0 && pmr171_fm_level_hold == 1,
              "hold image: the step changed to 2 while keyed: level 1 written");
        Pmr171TxCarrier_Abort(rx_tune);
        pwr_step = 5;
        var_a = 1;
        var_b = 0;
    }
#endif
    return fails != 0;
}
