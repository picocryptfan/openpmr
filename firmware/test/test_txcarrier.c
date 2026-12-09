/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txcarrier: the stock's TX frequency set (key-up step 8) for HF SSB at
 * 14.2 MHz and FM at 14.2 and 29.6 MHz, its undo, and the refusals that list nothing.
 * The FM-from-17-MHz PA and bandwidth words here are made up: their stock values are
 * not known (txcarrier.h). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "txcarrier.h"
#include "bk4819.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint8_t kind, a, b, n; uint16_t v; } want_t;

static int plan_eq(const si5351_plan_t *a, const si5351_plan_t *b)
{
    if (a->n != b->n)
    {
        return 0;
    }
    for (unsigned i = 0; i < a->n; i++)
    {
        if (a->w[i].reg != b->w[i].reg || a->w[i].len != b->w[i].len || memcmp(a->w[i].val, b->w[i].val, a->w[i].len) != 0)
        {
            return 0;
        }
    }
    return 1;
}
#define BKW(r, v) { TXC_OP_BK, r, 0, 0, v }
#define EXPW(e, b, n, v) { TXC_OP_EXP, e, b, n, v }
#define WAITW { TXC_OP_WAIT, 0, 0, 0, TXC_WAIT_MS }
#define LO(hz) ((uint16_t)(((hz) / 10u) & 0xFFFFu))
#define HI(hz) ((uint16_t)(((hz) / 10u) >> 16))

static txc_in_t base(uint32_t hz, uint8_t mode)
{
    txc_in_t in;
    memset(&in, 0, sizeof in);
    in.dial_hz = hz;
    in.mode = mode;
    in.xtal_hz = 26000000u;
    in.tx_if_hz = TXC_TX_IF_DEFAULT;
    in.pa36_fm_hi = -1;
    in.bw43_fm_hi = -1;
    in.iq_path = TXC_IQ_PLAIN;   /* the tests before tx-review-5: a plain exciter */
    return in;
}

/* nsi Si5351 writes first (plan order), then the tail */
static void expect(const char *what, const txc_seq_t *s, unsigned nsi, const want_t *w, unsigned nw)
{
    CHECK(s->n == nsi + nw, "%s: %u ops, want %u", what, s->n, nsi + nw);
    for (unsigned i = 0; i < s->n && i < nsi + nw; i++)
    {
        const txc_op_t *o = &s->op[i];
        if (i < nsi)
        {
            CHECK(o->kind == TXC_OP_SI && o->a == i, "%s: op %u not Si5351 write %u", what, i, i);
            continue;
        }
        const want_t *x = &w[i - nsi];
        CHECK(o->kind == x->kind && o->a == x->a && o->b == x->b && o->n == x->n && o->v == x->v,
              "%s: op %u is %u %02x %u %u %04x, want %u %02x %u %u %04x", what, i,
              o->kind, o->a, o->b, o->n, o->v, x->kind, x->a, x->b, x->n, x->v);
    }
}

#define HF_TAIL(bkhz, field) { \
    BKW(0x50, 0xBB20), BKW(0x38, LO(bkhz)), BKW(0x39, HI(bkhz)), BKW(0x36, 0xFFB8), \
    BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0), BKW(0x40, 0), BKW(0x43, 0x0050), \
    WAITW, BKW(0x30, 0xC0FA), EXPW(0, 2, 1, 1), EXPW(7, 15, 1, 1), EXPW(7, 11, 2, field) }

static void key_if(const char *what, const txc_in_t *in, uint32_t bkhz, const want_t *tail, unsigned nt)
{
    txc_seq_t s;
    si5351_plan_t p;
    uint32_t out = 0;
    CHECK(si5351_tx_plan(in->xtal_hz, in->tx_if_hz, in->si_offset_hz, &p, &out) == 0, "%s: plan", what);
    CHECK(txc_bk_hz(in) == bkhz, "%s: BK4819 at %u", what, (unsigned)txc_bk_hz(in));
    CHECK(txc_key(in, &s) == TXC_MAY, "%s: refused", what);
    CHECK(plan_eq(&s.si, &p), "%s: not the TX plan", what);
    CHECK(out == 4u * in->tx_if_hz, "%s: CLK2 %u", what, (unsigned)out);
    expect(what, &s, p.n, tail, nt);
}

static void refused(const char *what, const txc_in_t *in, txc_refuse_t want)
{
    txc_seq_t s;
    s.n = 5;
    s.si.n = 3;
    CHECK(txc_refused(in) == want, "%s: refused %d, want %d", what, (int)txc_refused(in), (int)want);
    CHECK(txc_key(in, &s) == want && s.n == 0 && s.si.n == 0, "%s: listed %u ops, %u Si5351", what, s.n, s.si.n);
}

/* Key-up then unkey on a register model: every register the key-up set to a TX value is back */
static void round_trip(const char *what, const txc_in_t *in)
{
    uint16_t reg[128];
    uint8_t si3 = 0;
    txc_seq_t s;
    memset(reg, 0, sizeof reg);
    for (int pass = 0; pass < 2; pass++)
    {
        if (pass == 0)
        {
            CHECK(txc_key(in, &s) == TXC_MAY, "%s: key refused", what);
        }
        else
        {
            CHECK(txc_unkey(in, &s) == 0, "%s: unkey failed", what);
        }
        for (unsigned i = 0; i < s.n; i++)
        {
            const txc_op_t *o = &s.op[i];
            if (o->kind == TXC_OP_BK)
            {
                reg[o->a & 0x7F] = o->v;
            }
            if (o->kind == TXC_OP_SI && s.si.w[o->a].reg <= 3 && s.si.w[o->a].reg + s.si.w[o->a].len > 3)
            {
                si3 = s.si.w[o->a].val[3 - s.si.w[o->a].reg];
            }
        }
        if (pass == 0)
        {
            CHECK(bk4819_write_is_tx(0x30, reg[0x30]), "%s: keyed 0x30 %04x", what, reg[0x30]);
        }
    }
    CHECK(!bk4819_write_is_tx(0x30, reg[0x30]) && reg[0x30] == 0xBFF1 && reg[0x37] == 0x1F0F,
          "%s: after unkey 0x30 %04x 0x37 %04x", what, reg[0x30], reg[0x37]);
    CHECK(si3 == SI5351_RX_REG3 || txc_fm_hi(in), "%s: Si5351 reg 3 %02x", what, si3);
}

int main(void)
{
    {   /* tx-vu: FM from 17 MHz with a BK4819 direct value not known is its own refusal (TXR_FM_HI_UNKNOWN) */
        txc_in_t in = base(146520000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 1, "146.52 FM: 0x36 not read");
        in = base(50200000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 1, "50.2 FM: 0x36 not read");
        in.tone = 1; in.pa36_fm_hi = 0xFFBA; in.bw43_fm_hi = 0x1234;   /* made up */
        CHECK(txc_fm_hi_unknown(&in) == 1, "a sub-tone: the tone table not decoded");
        in.tone = 0;
        CHECK(txc_fm_hi_unknown(&in) == 0, "both values known, no tone: not this reason");
        in = base(7240000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 0, "FM below 17 MHz: the Si5351 path");
        in = base(50125000u, TXC_SSB);
        CHECK(txc_fm_hi_unknown(&in) == 0, "USB: not FM");
    }
    /* HF SSB at 14.2 MHz: Si5351 TX plan, BK4819 at 59.2 MHz, its transmit-on, exp writes */
    {
        const want_t t[] = HF_TAIL(59200000u, 2);
        txc_in_t in = base(14200000u, TXC_SSB);
        key_if("SSB 14.2", &in, 59200000u, t, sizeof t / sizeof t[0]);
        in.code_swap = 1;   /* variant A 2 or 3: code 1 is sent as 2 */
        const want_t t2[] = HF_TAIL(59200000u, 1);
        key_if("SSB 14.2 swapped", &in, 59200000u, t2, sizeof t2 / sizeof t2[0]);
        in = base(14200000u, TXC_AM);
        key_if("AM 14.2", &in, 59200000u, t, sizeof t / sizeof t[0]);
    }
    /* FM at 14.2 MHz: below 17 MHz it goes through the IF like SSB */
    {
        const want_t t[] = HF_TAIL(59200000u, 2);
        txc_in_t in = base(14200000u, TXC_FM);
        CHECK(!txc_fm_hi(&in), "FM 14.2 taken as FM from 17 MHz");
        key_if("FM 14.2", &in, 59200000u, t, sizeof t / sizeof t[0]);
        in = base(16999999u, TXC_FM);
        CHECK(!txc_fm_hi(&in), "FM 16.999999 taken as FM from 17 MHz");
        in = base(29600000u, TXC_FM);
        in.fm_5k = 1;       /* 5 kHz deviation: the IF path at any frequency */
        const want_t t5[] = HF_TAIL(74600000u, 2);
        key_if("FM 29.6 5 kHz", &in, 74600000u, t5, sizeof t5 / sizeof t5[0]);
    }
    /* FM at 29.6 MHz: no Si5351 write, BK4819 at the dial, the FM transmit-on, exp 7 bit 15 low */
    {
        const want_t t[] = {
            BKW(0x50, 0x3B20), BKW(0x51, 0), BKW(0x38, LO(29600000u)), BKW(0x39, HI(29600000u)),
            BKW(0x36, 0xFFBA), BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0),
            BKW(0x40, 0x34D0), BKW(0x43, 0x7F20), BKW(0x43, 0x1234), WAITW, BKW(0x30, 0xC1FE),
            EXPW(7, 15, 1, 0), EXPW(7, 11, 2, 3) };
        txc_in_t in = base(29600000u, TXC_FM);
        txc_seq_t s;
        in.pa36_fm_hi = 0xFFBA;   /* made up */
        in.bw43_fm_hi = 0x1234;   /* made up */
        CHECK(txc_fm_hi(&in) && txc_bk_hz(&in) == 29600000u, "FM 29.6 not FM from 17 MHz");
        CHECK(txc_key(&in, &s) == TXC_MAY && s.si.n == 0, "FM 29.6 refused or Si5351 listed");
        expect("FM 29.6", &s, 0, t, sizeof t / sizeof t[0]);
        round_trip("FM 29.6", &in);
        in.tone = 1;
        refused("FM 29.6 tone", &in, TXC_NK_TONE);
        in.tone = 0;
        in.bw43_fm_hi = -1;
        refused("FM 29.6 bandwidth not known", &in, TXC_NK_FM_BW);
        in.pa36_fm_hi = -1;
        refused("FM 29.6 PA not known", &in, TXC_NK_FM_PA);
        in.pa36_fm_hi = 0xFFFF;
        in.bw43_fm_hi = 0x1234;
        refused("FM 29.6 PA not a stock value", &in, TXC_NK_FM_PA);
    }
    /* refusals list nothing */
    {
        txc_in_t in = base(14200000u, TXC_CW);
        refused("CW", &in, TXC_NK_CW);
        in.mode = TXC_OTHER;
        refused("other mode", &in, TXC_NK_MODE);
        in = base(14200000u, TXC_SSB);
        in.bk_cal = BK4819_FREQ_CAL_MAX + 1;
        refused("calibration out of range", &in, TXC_BAD);
        in = base(14200000u, TXC_SSB);
        in.tx_if_hz = 0;            /* txif-import: an IF the Si5351 can't make is now refused as not known first */
        refused("Si5351 out of range", &in, TXC_NK_IF);
        in = base(10000000u, TXC_FM);
        in.tx_if_hz = 1000000u;     /* BK4819 at 11 MHz: below its band, and below the IF's range */
        refused("BK4819 out of band", &in, TXC_NK_IF);
    }
    /* unkey: Si5351 receive state, the tune, the BK4819 receive-on, the exp 7 code */
    {
        const want_t t[] = { { TXC_OP_TUNE, 0, 0, 0, 0 }, BKW(0x37, 0x1F0F), BKW(0x30, 0), BKW(0x30, 0xBFF1), EXPW(7, 11, 2, 2) };
        txc_in_t in = base(14200000u, TXC_SSB);
        txc_seq_t s;
        si5351_plan_t p;
        CHECK(si5351_rx_plan(in.xtal_hz, &p) == 0, "rx plan");
        CHECK(txc_unkey(&in, &s) == 0 && plan_eq(&s.si, &p), "unkey: not the receive plan");
        expect("unkey SSB 14.2", &s, p.n, t, sizeof t / sizeof t[0]);
        round_trip("SSB 14.2", &in);
        in = base(14200000u, TXC_FM);
        round_trip("FM 14.2", &in);
    }
    /* tx-carrier-2, finding 1: the Si5351 offset follows ts.iq_freq_mode by the stock's rule,
     * and the RF at 14.2 MHz is the dial: BK4819 - CLK2/4 + our DSP's translation */
    {
        static const int32_t tr[5] = { 0, 6000, -6000, 12000, -12000 };  /* UHSDR's GetTranslateFreq */
        for (int32_t m = 0; m <= 4; m++)
        {
            txc_in_t in = base(14200000u, TXC_SSB);
            txc_seq_t s;
            si5351_plan_t p;
            uint32_t out = 0;
            in.si_offset_hz = txc_si_offset(m, TXC_SSB, 0, TXC_IQ_PLAIN);
            CHECK(in.si_offset_hz == tr[m], "iq mode %d: offset %ld", (int)m, (long)in.si_offset_hz);
            CHECK(txc_key(&in, &s) == TXC_MAY, "iq mode %d: key", (int)m);
            CHECK(si5351_tx_plan(in.xtal_hz, in.tx_if_hz, tr[m], &p, &out) == 0 && plan_eq(&s.si, &p),
                  "iq mode %d: CLK2 not 4 x (IF + offset)", (int)m);
            uint32_t bk_hz = 0;
            for (unsigned i = 0; i < s.n; i++)
            {
                if (s.op[i].kind == TXC_OP_BK && s.op[i].a == 0x38) bk_hz |= s.op[i].v;
                if (s.op[i].kind == TXC_OP_BK && s.op[i].a == 0x39) bk_hz |= (uint32_t)s.op[i].v << 16;
            }
            const int64_t rf = (int64_t)bk_hz * 10 - (int64_t)out / 4 + tr[m];
            CHECK(rf == 14200000, "iq mode %d: RF %lld, not the dial", (int)m, (long long)rf);
        }
        CHECK(txc_si_offset(4, TXC_CW, 0, TXC_IQ_PLAIN) == 0 && txc_si_offset(3, TXC_SSB, 1, TXC_IQ_PLAIN) == 0
              && txc_si_offset(5, TXC_SSB, 0, TXC_IQ_PLAIN) == 0 && txc_si_offset(-1, TXC_AM, 0, TXC_IQ_PLAIN) == 0
              && txc_si_offset(1, TXC_AM, 0, TXC_IQ_PLAIN) == 6000 && txc_si_offset(2, TXC_FM, 0, TXC_IQ_PLAIN) == -6000,
              "no offset in CW, at zero IF or outside 1-4");
    }
    /* finding 5: a TX move re-runs the frequency set: the Si5351 TX state, then 0x38/0x39 */
    {
        txc_in_t in = base(14250000u, TXC_SSB);
        txc_seq_t s;
        si5351_plan_t p;
        uint32_t out;
        in.si_offset_hz = -12000;
        CHECK(txc_retune(&in, &s) == TXC_MAY, "retune 14.25");
        CHECK(si5351_tx_plan(in.xtal_hz, in.tx_if_hz, -12000, &p, &out) == 0 && plan_eq(&s.si, &p), "retune: Si5351 TX plan");
        const want_t w[] = { BKW(0x38, LO(59250000u)), BKW(0x39, HI(59250000u)) };
        expect("retune 14.25", &s, p.n, w, 2);
        in = base(14250000u, TXC_CW);
        CHECK(txc_retune(&in, &s) == TXC_NK_CW && s.n == 0 && s.si.n == 0, "a refused retune lists nothing");
        in = base(145500000u, TXC_FM);
        in.pa36_fm_hi = 0xFFB8;
        in.bw43_fm_hi = 0x0000;
        CHECK(txc_retune(&in, &s) == TXC_MAY && s.si.n == 0, "FM from 17 MHz: no Si5351 write");
        const want_t w2[] = { BKW(0x38, LO(145500000u)), BKW(0x39, HI(145500000u)) };
        expect("retune FM 145.5", &s, 0, w2, 2);
    }
    printf("txcarrier: %s\n", fails ? "FAILED" : "ok");
    /* tx-carrier-3, tx-review-5 finding 1: the exciter modelled, plain (IF = LO + bb) and mirrored
     * (IF = LO - bb), then the BK4819's high-side mix (RF = BK - IF). UHSDR's TX puts the carrier at
     * baseband -t and a 1 kHz tone at -t + 1000 (USB) or -t - 1000 (LSB, its is_lsb). The carrier must
     * land on the dial and the tone on the sideband the mode names, at every translation. */
    {
        static const int32_t tr[5] = { 0, 6000, -6000, 12000, -12000 };
        for (uint8_t iq = TXC_IQ_PLAIN; iq <= TXC_IQ_MIRROR; iq++)
            for (int32_t m = 0; m <= 4; m++)
                for (int lsb = 0; lsb <= 1; lsb++)
                {
                    txc_in_t in = base(14200000u, TXC_SSB);
                    si5351_plan_t p;
                    uint32_t out = 0;
                    in.iq_path = iq;
                    in.si_offset_hz = txc_si_offset(m, TXC_SSB, 0, iq);
                    CHECK(txc_refused(&in) == TXC_MAY && si5351_tx_plan(in.xtal_hz, in.tx_if_hz, in.si_offset_hz, &p, &out) == 0,
                          "iq %u mode %d: may key", iq, (int)m);
                    const int64_t q = iq == TXC_IQ_PLAIN ? 1 : -1, lo = (int64_t)out / 4, bk = (int64_t)txc_bk_hz(&in);
                    const int dsp_lsb = lsb != txc_invert_sb(iq);          /* the is_lsb the fork passes */
                    const int64_t bb_c = -tr[m], bb_t = -tr[m] + (dsp_lsb ? -1000 : 1000);
                    const int64_t rf_c = bk - (lo + q * bb_c), rf_t = bk - (lo + q * bb_t);
                    CHECK(rf_c == 14200000 && rf_t == 14200000 + (lsb ? -1000 : 1000),
                          "iq %u mode %d %s: carrier %lld, tone %lld", iq, (int)m, lsb ? "LSB" : "USB", (long long)rf_c, (long long)rf_t);
                }
        /* txif-import: the PMR-171 (model 6) on A 2 plain, from the IF sweep; every other row not known:
         * SSB refused there, a translated AM or FM refused */
        for (uint8_t a = 0; a <= 4; a++)
            for (uint8_t b = 0; b <= 9; b++)
                CHECK(txc_iq_path(a, b) == ((a == 2u && b == 6u) ? TXC_IQ_PLAIN : TXC_IQ_NK), "table %u/%u", a, b);
        txc_in_t in = base(14200000u, TXC_SSB);
        in.iq_path = TXC_IQ_NK;
        CHECK(txc_refused(&in) == TXC_NK_IQ, "not known: SSB at zero translation refused");
        in.mode = TXC_AM;
        CHECK(txc_refused(&in) == TXC_MAY, "not known: AM at zero translation may key");
        in.si_offset_hz = txc_si_offset(4, TXC_AM, 0, TXC_IQ_NK);
        CHECK(in.si_offset_hz != 0 && txc_refused(&in) == TXC_NK_IQ, "not known: translated AM refused");
        in.mode = TXC_FM;
        CHECK(txc_refused(&in) == TXC_NK_IQ, "not known: translated FM below 17 MHz refused");
        in = base(14200000u, TXC_CW);
        in.iq_path = TXC_IQ_NK;
        CHECK(txc_refused(&in) == TXC_NK_CW, "CW: its own refusal, unchanged");
        CHECK(txc_si_offset(4, TXC_SSB, 0, TXC_IQ_MIRROR) == 12000 && txc_si_offset(3, TXC_SSB, 0, TXC_IQ_PLAIN) == 12000
              && txc_invert_sb(TXC_IQ_PLAIN) && !txc_invert_sb(TXC_IQ_MIRROR) && !txc_invert_sb(TXC_IQ_NK), "sign and sideband rule");
    }
    {   /* txif-import: the unit's TX IF in 45-200 MHz, else every key-up that uses it refused (TXC_NK_IF) */
        static const uint32_t ok[] = { 45000000u, 71250000u, 200000000u };
        static const uint32_t bad[] = { 0u, 44999999u, 200000001u };
        static const uint8_t modes[] = { TXC_SSB, TXC_AM, TXC_FM };
        txc_seq_t s;
        for (unsigned m = 0; m < 3; m++)
        {
            for (unsigned i = 0; i < 3; i++)
            {
                txc_in_t in = base(14200000u, modes[m]);
                in.tx_if_hz = ok[i];
                CHECK(txc_refused(&in) == TXC_MAY && txc_bk_hz(&in) == 14200000u + ok[i], "IF %u mode %u: may key", (unsigned)ok[i], m);
                in.tx_if_hz = bad[i];
                CHECK(txc_refused(&in) == TXC_NK_IF && txc_key(&in, &s) == TXC_NK_IF && s.n == 0,
                      "IF %u mode %u: refused, nothing listed", (unsigned)bad[i], m);
                in.iq_path = TXC_IQ_NK;
                CHECK(txc_refused(&in) == TXC_NK_IF, "IF %u mode %u: before the I/Q path", (unsigned)bad[i], m);
            }
        }
        txc_in_t in = base(145000000u, TXC_FM);  /* FM from 17 MHz: no IF, no IF refusal */
        in.tx_if_hz = 0;
        CHECK(txc_refused(&in) != TXC_NK_IF, "FM from 17 MHz: the IF not needed");
        CHECK(txc_if_ok(45000000u) && txc_if_ok(200000000u) && !txc_if_ok(44999999u) && !txc_if_ok(200000001u), "IF range");
    }
    return fails != 0;
}
