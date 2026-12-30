/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txcarrier: the stock's TX frequency set (key-up step 8) for HF SSB at
 * 14.2 MHz, CW, FM at 14.2 and 29.6 MHz with and without a sub-tone, its undo, and the refusals
 * that list nothing. The FM-from-28-MHz PA and bandwidth words here are made up: their stock values are
 * not known (txcarrier.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "txcarrier.h"
#include "vu_bench.h"
#include "bk4819.h"
#include "eepromcal.h"
#include "meters.h"
#include <math.h>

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
#define WAITW { TXC_OP_WAIT_US, 0, 0, 0, 150 }   /* stock-gaps: microseconds, as the stock's */
#define WAITF { TXC_OP_WAIT_US, 0, 0, 0, 200 }   /* V3.7.7's FM-from-28-MHz wait */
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
/* sweep-fix: a retune's first write, the carrier off, taken out of the list (checked where it is asked for) */
static void off_first(txc_seq_t *s)
{
    if (s->n != 0u) { s->n--; memmove(&s->op[0], &s->op[1], s->n * sizeof s->op[0]); }
}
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

/* fm-10m (issue #15): the FM loop from 28 MHz against the meter's real formula (meters_power_scaled, PMR-171,
 * scale x1). The meter reads a carrier of real W as real / f (f: how far it reads low; 40 m measured about 23,
 * 10 m not measured; 480 / 34 is the loop's own x 16 x 30 / 34, so the loop's measure is then the real W).
 * Made-up plants: real W = 1.25 x (0x36's level bits + 1) for a band level 0-7, or 0.25 x P (fine-grained). */
static float mtr_tab[4096];
static void mtr_init(void)
{
    const meters_board_t *b = meters_board(METERS_PMR171, 0);
    meters_power_t p;
    for (unsigned c = 0; c < 4096u; c++)
    {
        meters_power_scaled(b, (float)c, 0.0f, 100, 100, 100, METERS_SCALE_DEFAULT, &p);
        mtr_tab[c] = p.fwd_w;
    }
}
static float mtr_read_t(const float *tab, float real, float f)
{
    const float r = real / f;
    for (unsigned c = 0; c < 4096u; c++)
    {
        if (tab[c] >= r && tab[c] >= 0.05f)
        {
            return r < 0.05f ? tab[0] : tab[c];   /* under the floor the meter shows its no-carrier value */
        }
    }
    return tab[4095];
}
static float mtr_read(float real, float f) { return mtr_read_t(mtr_tab, real, f); }
static float fmpl_real(uint16_t p, int level)
{
    return level < 0 ? 0.25f * p : 1.25f * (float)((txc_fm_pa36(level, p, 6, 0) & 7) + 1);
}
/* 200 readings from the key-up; the last P, the largest P and the last real W */
static uint16_t fmpl_run(int guarded, uint8_t step, int level, float f, uint16_t *pmax, float *real)
{
    uint16_t p = TXC_FMPL_START, hi = p;
    for (unsigned i = 0; i < 200u; i++)
    {
        const float fwd = mtr_read(fmpl_real(p, level), f);
        p = guarded ? txc_fmpl_next(p, step, fwd, 1) : txc_fmpl_step(p, step, fwd, 1);
        hi = p > hi ? p : hi;
    }
    *pmax = hi;
    *real = fmpl_real(p, level);
    return p;
}

/* meter-reads: the FM loop's first step after a key-up, with receive reads in the 5-read average. The glue
 * order (pmr171_meters_glue.c): meters_key, the counts, then the loop (pmr171_txcarrier_glue.c: fresh 1). */
static uint16_t rd_first_step(int restart, uint16_t tx_count, uint16_t p0, uint8_t step)
{
    meters_t m;
    meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
    for (unsigned i = 0; i < METERS_PWR_SAMPLES - 1u; i++) {
        if (restart)
            meters_key(&m, false);
        (void)meters_feed_pwr_trip(&m, 0, 0, 100, 100, 100, 100);   /* receive: no forward */
    }
    for (unsigned i = 0; i < 20u; i++) {
        if (restart)
            meters_key(&m, true);
        if (meters_feed_pwr_trip(&m, tx_count, 0, 100, 100, 100, 100))
            return txc_fmpl_held(p0, step, step, m.loop_fwd_w, 1);
    }
    return 0xFFFFu;
}
static void test_reads_fm_first_step(void)
{
    const uint8_t step = 10u;
    const uint16_t p0 = 30u;
    const float t = txc_fmpl_target_w(step);
    uint16_t c = 0;
    for (uint16_t k = 1; k < 4096u && !c; k++) {   /* a TX count the loop reads on target (within 5 %) */
        meters_t m;
        meters_init(&m, METERS_PMR171, METERS_ANY_VARIANT);
        for (unsigned i = 0; i < METERS_PWR_SAMPLES; i++)
            (void)meters_feed_pwr_trip(&m, k, 0, 100, 100, 100, 100);
        const float w = txc_fmpl_meas_w(m.loop_fwd_w);
        if (w > t * 0.95f && w < t * 1.05f)
            c = k;
    }
    if (!c) {
        CHECK(0, "no count on the FM loop's target");
        return;
    }
    CHECK(txc_fmpl_cap(step) > p0, "P under its cap: a step up would show");
    const uint16_t before = rd_first_step(0, c, p0, step);
    CHECK(before > p0, "without the restart (as before): 4 receive reads in the first result step P up, %u to %u", p0, before);
    const uint16_t after = rd_first_step(1, c, p0, step);
    CHECK(after == p0, "restarted at the key-up: P holds on target, %u to %u", p0, after);
}

/* tx-guards: under the meter's floor P never goes up; down, and up from a real reading, as before */
static int seen_bad(void)
{
    int bad = 0;
    for (uint16_t was = 0; was <= 100u; was++)
        for (uint16_t next = 0; next <= 100u; next++) {
            bad += txc_fmpl_seen(was, next, 0.01f) != (next > was ? was : next);
            bad += txc_fmpl_seen(was, next, 0.0799f) != (next > was ? was : next);
            bad += txc_fmpl_seen(was, next, NAN) != (next > was ? was : next);
            bad += txc_fmpl_seen(was, next, 0.08f) != next;
        }
    return bad;
}

/* vu-drive: a made-up band whose watts at each level are lvl[]; one key-up of n results, the first of each change half
 * of the one before.  Returns the most watts after the start; *end the level it stays at */
static int vu_low;           /* and its low, at the end */
static float vu_run_w(const float lvl[8], int own, float least, uint8_t step, unsigned n, uint8_t *end)
{
    txc_vu_loop_t l;
    txc_vu_start(&l, own, least);
    float was = 0.0f, most = 0.0f;
    uint8_t at = l.level;
    for (unsigned i = 0; i < n; i++) {
        const float now = lvl[at];
        const uint8_t next = txc_vu_next(&l, txc_vu_target_w(step), (was + now) / 2.0f);
        if (now > most)
            most = now;
        was = now;
        at = next;
    }
    *end = at;
    vu_low = l.low;
    return most;
}
static float vu_run(const float lvl[8], int own, uint8_t step, unsigned n, uint8_t *end) { return vu_run_w(lvl, own, 0.0f, step, n, end); }

#define VC(c) CHECK(c, "%s", #c)
static void vu_drive_test(void)
{
    VC(txc_vu_target_w(0) == 0.0f && txc_vu_target_w(31) == 0.0f && txc_vu_target_w(1) == TXC_VU_LOW_W
          && txc_vu_target_w(25) == TXC_VU_TOP_W && txc_vu_target_w(30) == TXC_VU_TOP_W && txc_vu_target_w(13) == 3.0f);
    VC(TXC_VU_TOP_W * TXC_VU_DOWN < TXC_VU_CAP_W);
    for (unsigned model = 0; model < 8; model++)
        for (unsigned va = 0; va < 8; va++)
            VC(txc_vu_ready(txc_vu_band((uint8_t)model, (uint8_t)va, 446000000u)) == (model == 6u && va == 2u));
    VC(txc_vu_band(6, 2, 146520000u) && !txc_vu_ready(txc_vu_band(6, 2, 146520000u)));   /* 2 m: its control not known */
    VC(!txc_vu_ready(txc_vu_band(6, 2, 429999999u)) && !txc_vu_ready(txc_vu_band(6, 2, 450000001u)) && !txc_vu_ready(NULL));
    /* 446 MHz as read, 430 and 450 MHz from their level 0 and the same steps up */
    static const float at446[8] = { 2.18f, 3.95f, 5.71f, 6.86f, 6.86f, 6.86f, 6.86f, 6.86f };
    static const float at430[8] = { 5.47f, 9.9f, 12.0f, 13.0f, 13.0f, 13.0f, 13.0f, 13.0f };
    static const float at450[8] = { 1.46f, 2.64f, 3.82f, 4.6f, 4.6f, 4.6f, 4.6f, 4.6f };
    uint8_t end;
    for (uint8_t step = 1; step <= 30; step++) {
        const float t = txc_vu_target_w(step);
        const float a = vu_run(at446, 3, step, 60, &end);
        VC(a <= (t > 2.18f * 1.1f ? t * 1.1f : 2.18f) && end == (t >= 3.95f * 1.02f ? 1u : 0u));
        VC(vu_run(at430, 3, step, 60, &end) == 5.47f && end == 0u);      /* never climbs where level 0 is enough */
        VC(vu_run(at450, 3, step, 60, &end) < TXC_VU_CAP_W && end <= 2u);
    }
    VC(vu_run(at450, 1, 25, 60, &end) == 2.64f && end == 1u);            /* never over the unit's own level */
    VC(vu_run(at450, 0, 25, 60, &end) == 1.46f && vu_run(at450, -1, 25, 60, &end) == 1.46f && vu_run(at450, 9, 25, 60, &end) == 1.46f);
    txc_vu_loop_t l;
    txc_vu_start(&l, 3, 0.0f);              /* no power read, or not a number: nothing climbs */
    for (unsigned i = 0; i < 20; i++)
        VC(txc_vu_next(&l, 5.0f, i & 1u ? 0.0f : __builtin_nanf("")) == 0u);
    VC(txc_vu_next(&l, 5.0f, 1.0f) == 0u && txc_vu_next(&l, 5.0f, 1.0f) == 1u);     /* two results for a climb */
    VC(txc_vu_next(&l, 5.0f, 1.0f) == 1u && txc_vu_next(&l, 5.0f, 1.0f) == 2u);
    VC(txc_vu_next(&l, 1.0f, 2.0f) == 1u && txc_vu_next(&l, 1.0f, 0.51f) == 1u && txc_vu_next(&l, 1.0f, 0.51f) == 1u);  /* down, and no way back */
    VC(txc_vu_next(&l, 5.0f, 1.0f) == 1u && txc_vu_next(&l, 5.0f, 1.0f) == 2u);     /* a higher step opens it again */
    VC(txc_vu_next(&l, 5.0f, TXC_VU_CAP_W) == 0u);                                  /* the cap: to 0, for this key-up */
    for (unsigned i = 0; i < 20; i++)
        VC(txc_vu_next(&l, i & 1u ? 4.0f : 5.0f, 1.0f) == 0u);
    txc_vu_start(&l, 3, 0.0f);
    VC(l.level == 0u && !l.capped && l.top == 3u);
    VC(txc_vu_next(&l, __builtin_nanf(""), 1.0f) == 0u && l.target_w == TXC_VU_TOP_W && txc_vu_next(&l, 50.0f, 5.6f) == 0u && l.target_w == TXC_VU_TOP_W);
}

/* vu-join: at no step does a key-up settle under the band's least watts, nor at the cap: it climbs past the step, or says low.  Level 0
 * from 0.6 to 5.9 W with the bench's steps up, and the unit's own level from 0 to 7 */
static void vu_least_test(void)
{
    static const float g[8] = { 1.0f, 1.812f, 2.62f, 3.147f, 3.147f, 3.147f, 3.147f, 3.147f };
    const float least = txc_vu_band(6, 2, 446000000u)->least_w;
    VC(least == 3.0f && txc_vu_band(6, 2, 146520000u)->least_w == 2.0f);
    VC(least * TXC_VU_UP < TXC_VU_CAP_W);        /* a level up from under the least stays under the cap */
    VC(txc_vu_aim_w(1.0f, least) == least && txc_vu_aim_w(4.0f, least) == 4.0f && txc_vu_aim_w(9.0f, least) == TXC_VU_TOP_W && txc_vu_aim_w(__builtin_nanf(""), least) == TXC_VU_TOP_W);
    unsigned lows = 0, keyed = 0;
    for (float p0 = 0.6f; p0 < 5.95f; p0 += 0.01f)
        for (int own = 0; own < 8; own++)
            for (uint8_t step = 1; step <= 30u; step += (uint8_t)(step == 25u ? 5u : 6u)) {
                float lvl[8];
                uint8_t end;
                for (unsigned i = 0; i < 8; i++) lvl[i] = p0 * g[i];
                const float most = vu_run_w(lvl, own, least, step, 80, &end), t = txc_vu_aim_w(txc_vu_target_w(step), least);
                /* vu-open: with VU70_HOLD a level just under the least stays when the next would pass the top: from 2.7 W */
                int can = lvl[own] >= least, held = 0;
                for (int i = 0; i < own; i++) held |= VU70_HOLD != 0u && lvl[i] < least && lvl[i] * TXC_VU_UP > TXC_VU_TOP_W;
                can |= held;
                CHECK(!held || (vu_low == 0u && lvl[end] >= TXC_VU_TOP_W / TXC_VU_UP && lvl[end] < least && most <= least), "level 0 %.2f W, own %d: held at %.2f, most %.2f", (double)p0, own, (double)lvl[end], (double)most);
                CHECK(vu_low == !can && (vu_low || held || lvl[end] >= least) && most < TXC_VU_CAP_W, "level 0 %.2f W, own %d, step %u: level %u, %.2f W, most %.2f, low %d", (double)p0, own, step, end, (double)lvl[end], (double)most, vu_low);
                CHECK(vu_low || end == 0u || lvl[end] <= t * TXC_VU_DOWN || lvl[end - 1u] < least, "level 0 %.2f W, own %d, step %u: %.2f W, over what is needed", (double)p0, own, step, (double)lvl[end]);
                if (vu_low) lows++; else keyed++;
            }
    VC(lows > 100u && keyed > 1000u);
    static const float dead[8] = { 0 }, at450[8] = { 1.46f, 2.64f, 3.82f, 4.6f, 4.6f, 4.6f, 4.6f, 4.6f };
    static const float read450[8] = { 1.45f, 2.92f, 5.02f, 6.53f, 6.53f, 6.53f, 6.53f, 6.53f };     /* rows 12 and 45, 449.990 */
    uint8_t end;
    (void)vu_run_w(dead, 3, least, 1, TXC_VU_STUCK + 1u, &end);
    VC(vu_low && end == 0u);                     /* no power read: low, and nothing climbed */
    (void)vu_run_w(at450, 3, least, 1, 60, &end);
    VC(!vu_low && end == 2u);                    /* step 1 on 449.990: 3.8 W, not 1.5 */
    (void)vu_run_w(read450, 3, least, 1, 60, &end);
    VC(!vu_low && end == (VU70_HOLD != 0u ? 1u : 2u));      /* as read there, with a least of 3 W: 5.02 W, or 2.92 held */
    for (uint8_t step = 1; step <= 25u; step += 12u) {      /* and with the least row 13 gives if reflected reads as forward: level 1, where row 45's stray signals are */
        const float most = vu_run_w(read450, 3, 2.31f, step, 60, &end);
        VC(!vu_low && end == 1u && most == 2.92f);
    }
    /* vu-70fm-open: with that least, the watts the screen has near each place read are those a key-up settles at there, at any step, and the only ones */
    static const struct { uint32_t hz; float lvl[8]; } rd[] = { { 435000000u, { 4.763f, 7.5f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f } }, { 440000000u, { 3.50f, 5.7f, 8.0f, 9.0f, 9.0f, 9.0f, 9.0f, 9.0f } },
        { 446000000u, { 2.13f, 3.86f, 5.7f, 6.9f, 6.9f, 6.9f, 6.9f, 6.9f } }, { 449990000u, { 1.45f, 2.92f, 5.02f, 6.53f, 6.53f, 6.53f, 6.53f, 6.53f } } };    /* 435 and 440 over level 0: worked out */
    txc_vu_t b13 = *txc_vu_band(6, 2, 446000000u);
    b13.least_w = 2.31f;
    for (unsigned i = 0; i < sizeof rd / sizeof rd[0]; i++)
        for (uint8_t step = 1; step <= 25u; step += 6u) {
            (void)vu_run_w(rd[i].lvl, 3, 2.31f, step, 60, &end);
            const float w = rd[i].lvl[end];
            const uint16_t dw = (uint16_t)(w * 10.0f + 0.5f);
            CHECK(!vu_low && txc_vu_known(&b13, rd[i].hz) && txc_vu_need_w(&b13, rd[i].hz) == w && txc_vu_stop(&b13, rd[i].hz, 0u, 1) == dw && txc_vu_stop(&b13, rd[i].hz, dw, 1) == 0u
                  && txc_vu_fit(&b13, rd[i].hz, 50u) == dw, "%u Hz, step %u: settles at %.2f W, the table has %.2f, the screen %u", (unsigned)rd[i].hz, step, (double)w, (double)txc_vu_need_w(&b13, rd[i].hz), txc_vu_fit(&b13, rd[i].hz, 50u));
        }
    /* 449.990's steps up, x2.014, 1.719 and 1.3 (rows 12 and 45), are over TXC_VU_UP: from any level 0, at any step and with the highest least that
     * row 45's stray signal allows (2.92 W), a climb still ends under the 6 W cap */
    for (unsigned mw = 500u; mw < 6000u; mw += 10u)
        for (uint8_t step = 1; step <= 25u; step += 6u)
            for (unsigned hi = 0; hi < 2u; hi++) {
                const float a = (float)mw / 1000.0f, up[8] = { a, a * 2.014f, a * 3.462f, a * 4.503f, a * 4.503f, a * 4.503f, a * 4.503f, a * 4.503f };
                const float most = vu_run_w(up, 3, hi ? 2.92f : 2.31f, step, 60, &end);
                CHECK(most < TXC_VU_CAP_W, "level 0 at %.2f W, step %u: a climb gave %.2f W", (double)a, step, (double)most);
            }
    VC(!txc_vu_known(&b13, 442000000u) && txc_vu_need_w(&b13, 442000000u) == 2.31f);     /* not read at the level it settles at: the band's least */
    txc_vu_loop_t l;
    txc_vu_start(&l, 3, least);
    for (unsigned i = 0; i < 6u; i++) (void)txc_vu_next(&l, 1.0f, at450[l.level]);
    VC(l.level == 2u && l.floor == 2u);
    txc_vu_moved(&l);                            /* moved to where a lower level is enough: it may go down, and comes back up if not */
    VC(txc_vu_next(&l, 1.0f, 5.6f) == 1u && txc_vu_next(&l, 1.0f, 4.0f) == 0u);
    VC(txc_vu_next(&l, 1.0f, 2.2f) == 0u && txc_vu_next(&l, 1.0f, 2.2f) == 1u && txc_vu_next(&l, 1.0f, 4.0f) == 1u && !l.low);
    /* vu-70-mend: 446.000 settled at level 1, moved to 430.010: from level 0 (9.9 W, as it was, if the level is kept), and up again elsewhere */
    static const float w446[2] = { 2.13f, 3.86f }, w430[2] = { 5.45f, 9.86f };
    txc_vu_loop_t far;
    txc_vu_start(&far, 3, least);
    for (unsigned i = 0; i < 20u; i++) (void)txc_vu_next(&far, 1.0f, w446[far.level]);
    VC(far.level == 1u && far.floor == 1u);
    txc_vu_restart(&far);
    VC(far.level == 0u && far.floor == 0u && far.top == 3u && far.n == 0u && far.stuck == 0u);
    for (unsigned i = 0; i < 40u; i++) { VC(w430[far.level] < TXC_VU_CAP_W); (void)txc_vu_next(&far, 5.0f, w430[far.level]); }
    VC(far.level == 0u && !far.capped);
    txc_vu_restart(&far);
    for (unsigned i = 0; i < 20u; i++) (void)txc_vu_next(&far, 1.0f, w446[far.level]);
    txc_vu_moved(&far);
    VC(txc_vu_next(&far, 1.0f, 5.6f) == 0u && far.top == 0u);    /* too much there: no way back up, until it starts over elsewhere */
    txc_vu_restart(&far);
    VC(far.top == 3u);
    for (unsigned i = 0; i < 20u; i++) (void)txc_vu_next(&far, 1.0f, w446[far.level]);
    VC(far.level == 1u);
    (void)txc_vu_next(&far, 1.0f, TXC_VU_CAP_W);
    txc_vu_restart(&far);                        /* a cap stays: no way up for the rest of the key-up */
    VC(far.level == 0u && far.top == 0u && far.capped);
    (void)txc_vu_next(&l, 1.0f, TXC_VU_CAP_W);   /* the cap: level 0 for good, and under the least there: low */
    for (unsigned i = 0; i < TXC_VU_STUCK; i++) VC(!l.low && txc_vu_next(&l, 5.0f, 2.2f) == 0u);
    VC(l.low);
}

/* vu-2m-drive: the I/Q factor's rule against the bench's own curve (rows 24 and 25), moved: a radio that needs more or less drive,
 * gives more or less of it, or whose forward detector reads low, late, high after a step, or nothing */
typedef struct { float drive_db, gain, det; unsigned late, high; } vuf_pa_t;
static float vuf_w(const vuf_pa_t *p, float f)
{
    static const float at[6][2] = { { 125, 0.002f }, { 156, 0.049f }, { 195, 0.318f }, { 243, 1.16f }, { 303, 2.93f }, { 378, 4.94f } };
    const float x = f * 10000.0f * powf(10.0f, p->drive_db / 20.0f);
    if (!(x > 0.0f))
        return 0.0f;
    unsigned i = 1;
    while (i < 5u && x > at[i][0]) i++;
    return p->gain * at[i - 1u][1] * powf(x / at[i - 1u][0], log10f(at[i][1] / at[i - 1u][1]) / log10f(at[i][0] / at[i - 1u][0]));
}
/* one key-up of n results, 50 ms each, the first five not handed over (the meters glue).  The most real watts on the way */
static float vuf_run(txc_vuf_t *l, const vuf_pa_t *p, float target, unsigned n, unsigned *changes)
{
    float was = vuf_w(p, l->f), most = was;
    unsigned since = 5u;
    *changes = 0;
    for (unsigned i = 0; i < n; i++, since++) {
        const float f0 = l->f, now = vuf_w(p, f0);
        float r = i < p->late ? 0.0f : (was + now) / 2.0f * p->det;
        if (p->high && since < 5u) r *= TXC_VUF_HIGH;
        const float f = txc_vuf_next(l, target, r > 0.01f ? r : 0.01f, r > 0.01f ? r : 0.01f, since < 5u);
        const float w = vuf_w(p, f);
        CHECK(f == l->f && f <= l->b->f_top, "factor %.4f, top %.4f", (double)f, (double)l->b->f_top);
        CHECK(f <= f0 || (since >= 6u && 10.0f * log10f(txc_vuc_w(l->b, f) / txc_vuc_w(l->b, f0)) < TXC_VUF_STEP_DB * 1.02f),
              "result %u: %.4f to %.4f, %u results after the last step", i, (double)f0, (double)f, since);
        was = now;
        most = w > most ? w : most;
        *changes += i + 40u >= n && f != f0;
        if (f != f0) since = (unsigned)-1;
    }
    return most;
}
static void test_vuf(void)
{
    const txc_vu_t *row = txc_vu_band(6, 2, 146520000u);
    txc_vu_t b = *row;
    b.ready = 1u;
    unsigned ch;
    txc_vuf_t l;
    /* the row: one place says the path, and 2 m waits on the bench; numbers out of bounds are not ready */
    VC(txc_vu_path(6, 2, 146520000u) == TXC_VU_IF && txc_vu_path(6, 2, 446000000u) == TXC_VU_CHIP);
    VC(txc_vu_path(6, 2, 143999999u) == TXC_VU_NONE && txc_vu_path(6, 1, 146520000u) == TXC_VU_NONE && txc_vu_path(0, 2, 146520000u) == TXC_VU_NONE
       && txc_vu_path(6, 2, 14200000u) == TXC_VU_NONE);
    VC(row->ready == 0u && !txc_vu_ready(row) && txc_vu_band(6, 2, 446000000u)->ready == 1u && txc_vu_ready(&b));
    static const txc_vuc_t fall[3] = { { 0.0125f, 0.002f }, { 0.02f, 2.0f }, { 0.0378f, 1.9f } }, back[3] = { { 0.0125f, 0.002f }, { 0.0378f, 0.3f }, { 0.0378f, 4.9f } };
    for (unsigned k = 0; k < 17u; k++) {
        txc_vu_t x = b;
        if (k == 0) x.ready = 0u;
        if (k == 1) x.f_start = 0.0124f;        /* off the curve */
        if (k == 2) x.f_start = 0.0215f;        /* reads at the band's strong end */
        if (k == 3) x.f_top = x.f_start;
        if (k == 4) x.f_top = 0.0379f;          /* off the curve */
        if (k == 5) x.hi_g = 2.1f;              /* further apart than any band end read */
        if (k == 6) x.hi_g = __builtin_nanf("");
        if (k == 7) x.hi_g = 0.9f;
        if (k == 8) x.lo_g = 0.0f;
        if (k == 9) x.lo_g = 1.1f;
        if (k == 10) x.curve = NULL;
        if (k == 11) x.n = 1u;
        if (k == 12) x.curve = fall, x.n = 3u;
        if (k == 13) x.curve = back, x.n = 3u;
        if (k == 14) x.f_start = __builtin_nanf("");
        if (k == 15) x.path = TXC_VU_NONE;
        if (k == 16) x.n = 5u;                  /* the top past the last row, its watts still in bounds */
        CHECK(!txc_vu_ready(&x), "row with entry %u wrong: ready", k);
    }
    /* the settle time is the meters row's own */
    VC(meters_vu_band(METERS_PMR171, 2u, 146520000u)->settle_ms == txc_vuf_settle_ms(146520000u) && txc_vuf_settle_ms(146520000u) == VU2M_SETTLE);
    /* the curve goes through the bench's rows both ways, and rises */
    const vuf_pa_t bench = { 0.0f, 1.0f, 1.0f, 0u, 0u };
    for (unsigned i = 0; i < b.n; i++)
        VC(fabsf(txc_vuc_w(&b, b.curve[i].f) / b.curve[i].w - 1.0f) < 1e-3f && fabsf(txc_vuc_f(&b, b.curve[i].w) / b.curve[i].f - 1.0f) < 1e-3f);
    for (float f = 0.0100f; f < 0.0370f; f += 0.0001f)
        VC(fabsf(txc_vuc_w(&b, f) / vuf_w(&bench, f) - 1.0f) < 2e-3f && fabsf(txc_vuc_f(&b, txc_vuc_w(&b, f)) / f - 1.0f) < 1e-3f);
    VC(fabsf(txc_vuc_w(&b, 0.0756f) - 4.0f * 4.94f) < 0.05f && txc_vuc_w(&b, 0.0f) == 0.0f && txc_vuc_f(&b, 0.0f) == 0.0f);
    /* vu-2m-next: the top by the frequency: 4.2 W by the curve and the row's two ends, or the last factor read; it falls as the band rises */
    float was_top = 1.0f;
    for (uint32_t at = b.lo_hz; at <= b.hi_hz; at += 10000u) {
        const float top = txc_vuf_top(&b, at), w = txc_vuc_w(&b, top) * txc_vuf_gain(&b, at);
        CHECK(top <= b.f_top && top <= was_top && w <= TXC_VUF_TOP_W * 1.0001f && (top == b.f_top || w >= TXC_VUF_TOP_W * 0.9999f), "top at %u: %.4f, %.2f W", at, (double)top, (double)w);
        was_top = top;
    }
    VC(txc_vuf_top(&b, 144010000u) == 0.0378f && fabsf(txc_vuf_top(&b, 146520000u) - 0.0352f) < 1e-4f && fabsf(txc_vuf_top(&b, 147990000u) - 0.0330f) < 1e-4f);
    VC(txc_vuf_aim_w(&b, 144010000u, 5.0f, 0) == TXC_VUF_AIM_W && txc_vuf_aim_w(&b, 147990000u, 5.0f, 1) == TXC_VUF_AIM_W && TXC_VUF_AIM_W * TXC_VU_DOWN < 0.7079f * TXC_VU_CAP_W);
    VC(TXC_VUF_AIM_W * TXC_VUF_HIGH < 5.34f);      /* read that high after a step it doesn't reach the 6 W stop, at 5.34 W here (test_meters) */
    /* keyed at the top at one end and moved to the other: down to the top there at once, and never up by a move */
    txc_vuf_start(&l, &b, b.lo_hz, 1.0f, 3.8f, 0);
    VC(l.f == 0.0378f && l.top == l.f);
    txc_vuf_moved(&l, b.hi_hz);
    VC(l.f == txc_vuf_top(&b, b.hi_hz) && l.top == l.f);
    const float low_f = l.f;
    txc_vuf_moved(&l, b.lo_hz);
    VC(l.f == low_f && l.top == 0.0378f);
    VC(txc_vuf_blind(&b) < 0.0278f && txc_vuf_blind(&b) > 0.0275f);
    VC(fabsf(txc_vuf_out(0.02f, TXC_VUF_AMP_FM) - 0.02f) < 1e-7f && fabsf(txc_vuf_out(0.02f, TXC_VUF_AMP_REST) - 0.016876f) < 1e-6f && txc_vuf_out(0.02f, 0.0f) == 0.0f);
    /* FM's path: the row's, not the edge alone; and 70 cm nothing but the BK4819's own FM */
    txc_in_t in = { .dial_hz = 146520000u, .mode = TXC_FM, .iq_path = TXC_IQ_PLAIN, .tx_if_hz = 58500000u, .xtal_hz = 26000000u,
                    .pa36_fm_hi = 0xFF90, .bw43_fm_hi = TXC_FM_BW43, .si_offset_hz = 6000 };
    in.vu_path = TXC_VU_CHIP;
    VC(txc_fm_hi(&in) && txc_refused(&in) != TXC_NK_VU);
    in.vu_path = TXC_VU_IF;
    VC(!txc_fm_hi(&in) && txc_bk_hz(&in) == 205020000u && txc_refused(&in) == TXC_MAY);
    in.vu_path = TXC_VU_CHIP;
    for (unsigned k = 0; k < 6u; k++) {
        txc_in_t x = in;
        if (k < 4u) x.mode = (uint8_t[]){ TXC_SSB, TXC_AM, TXC_CW, TXC_DIGI }[k];
        if (k == 4u) x.fm_5k = 1;
        if (k == 5u) x.dsp_sound = 1;
        CHECK(txc_refused(&x) == (k < 4u ? TXC_NK_VU : k == 4u ? TXC_NK_VU_NARROW : TXC_NK_VU_MIC), "70 cm, case %u: %d", k, (int)txc_refused(&x));
    }
    {   /* both: the sound first; a mode before either */
        txc_in_t x = in;
        x.fm_5k = x.dsp_sound = 1;
        VC(txc_refused(&x) == TXC_NK_VU_MIC);
        x.mode = TXC_DIGI;
        VC(txc_refused(&x) == TXC_NK_VU);
    }
    /* what a key-up starts at, with nothing remembered: a steady carrier 3 dB under its aim at the band's strong end, a held one a
     * margin under it, over TXC_VU_SEEN_W at the weak end, and neither over the aim nor the top */
    const txc_vuf_was_t none = { 0 };
    const uint32_t hz = 146520000u;
#define FIRST(ww, h, ms, aim, held) txc_vuf_first(&b, ww, h, ms, aim, held)
#define NEARLY(x, y) (fabsf((x) - (y)) < 2e-6f)
    for (uint8_t step = 1; step <= 30u; step++) {
        const float a0 = txc_vuf_aim_w(&b, hz, txc_vu_target_w(step), 0), a1 = txc_vuf_aim_w(&b, hz, txc_vu_target_w(step), 1);
        const float s = FIRST(&none, hz, 5u, a0, 0), h = FIRST(&none, hz, 5u, a1, 1);
        CHECK(fabsf(vuf_w(&bench, s) * b.hi_g / a0 - 0.5f) < 0.01f, "step %u: FM starts at %.2f W for %.2f", step, (double)(vuf_w(&bench, s) * b.hi_g), (double)a0);
        CHECK(vuf_w(&bench, h) * b.hi_g < a1 * 0.9f && vuf_w(&bench, h) * b.lo_g >= 0.499f && h < b.f_top, "step %u: SSB at %.2f to %.2f W for %.2f", step,
              (double)(vuf_w(&bench, h) * b.lo_g), (double)(vuf_w(&bench, h) * b.hi_g), (double)a1);
        /* a radio that needs 2 dB less drive than the one measured stays under the cap at once */
        const vuf_pa_t hot = { 2.0f, b.hi_g, 1.0f, 0u, 0u };
        CHECK(vuf_w(&hot, h) < TXC_VU_CAP_W && vuf_w(&hot, s) < TXC_VU_CAP_W, "step %u, 2 dB hotter: %.2f W", step, (double)vuf_w(&hot, h));
    }
    VC(vuf_w(&bench, FIRST(&none, hz, 5u, 0.3f, 1)) * b.hi_g < 0.27f && txc_vuf_aim_w(&b, hz, 0.3f, 1) == 0.3f);     /* watts set under what the meter sees */
    VC(txc_vuf_aim_w(&b, hz, 1.0f, 0) == 2.0f && txc_vuf_aim_w(&b, hz, 1.0f, 1) == 1.0f && txc_vuf_aim_w(&b, hz, 20.0f, 1) == TXC_VUF_AIM_W
       && txc_vuf_aim_w(&b, hz, 20.0f, 0) == txc_vuf_aim_w(&b, hz, 20.0f, 1));
    /* a steady carrier: every step, radios that need 3 dB more drive to 2.5 dB less, both ends of the band, detectors that read right, half, late, and high after a step */
    unsigned short_n = 0;
    for (int d = -6; d <= 5; d++)
        for (unsigned g = 0; g < 2u; g++)
            for (unsigned k = 0; k < 4u; k++)
                for (uint8_t step = 1; step <= 30u; step++) {
                    const vuf_pa_t p = { 0.5f * (float)d, g ? b.hi_g : b.lo_g, k == 1u ? 0.5f : 1.0f, k == 2u ? 6u : 0u, k == 3u };
                    const uint32_t end_hz = g ? b.hi_hz : b.lo_hz;
                    const float t = txc_vu_target_w(step), aim = txc_vuf_aim_w(&b, end_hz, t, 0);
                    txc_vuf_start(&l, &b, end_hz, FIRST(&none, end_hz, 5u, aim, 0), aim, 0);
                    const float most = vuf_run(&l, &p, t, 200, &ch), end = vuf_w(&p, l.f), can = vuf_w(&p, l.top) * p.det;
                    /* the detector reading half is bounded by the top alone: 6 W holds up to the 1.3 dB of drive the row leaves */
                    CHECK(most < TXC_VU_CAP_W || (k == 1u && p.drive_db > 1.3f), "drive %+.1f dB, x%.2f, detector %u, step %u: %.2f W on the way to %.2f",
                          (double)p.drive_db, (double)p.gain, k, step, (double)most, (double)aim);
                    /* the start is 3 dB of watts under the aim, 1.4 dB of drive: a stronger radio starts over it and comes down */
                    CHECK(k == 1u || p.drive_db > 1.4f || most <= aim * TXC_VU_DOWN * 1.06f, "drive %+.1f dB, x%.2f, detector %u, step %u: %.2f W over %.2f", (double)p.drive_db, (double)p.gain, k, step,
                          (double)most, (double)aim);
                    CHECK(ch == 0u, "drive %+.1f dB, x%.2f, detector %u, step %u: %u changes at the end", (double)p.drive_db, (double)p.gain, k, step, ch);
                    if (l.low) {
                        CHECK(l.f == 0.0f, "low with drive");
                        /* only a radio that can't give the least, one 2 dB weaker, or a reading high after a step near the cap */
                        CHECK(can < b.least_w || p.drive_db < -1.4f || (k == 3u && aim * TXC_VUF_HIGH * TXC_VU_DOWN * 1.06f >= TXC_VU_CAP_W), "drive %+.1f dB, x%.2f, detector %u, step %u: low",
                              (double)p.drive_db, (double)p.gain, k, step);
                    } else {
                        CHECK(end * p.det >= b.least_w * 0.999f, "settled at %.2f W", (double)end);
                        short_n += can >= aim && end * p.det * TXC_VU_DOWN < aim * 0.98f;
                    }
                }
    CHECK(short_n == 0u, "%u settled short", short_n);
    /* a dead detector: the key-up ends, no drive, long before the top, on any radio; one that never reads a number, at once */
    for (int d = -6; d <= 5; d++)
        for (uint8_t step = 1; step <= 30u; step++) {
            const vuf_pa_t p = { 0.5f * (float)d, b.hi_g, 0.0f, 0u, 0u };
            const float t = txc_vu_target_w(step), aim = txc_vuf_aim_w(&b, hz, t, 0);
            txc_vuf_start(&l, &b, hz, FIRST(&none, hz, 5u, aim, 0), aim, 0);
            float top = l.f;
            unsigned n = 0;
            for (unsigned since = 5u; !l.low && n < 100u; n++, since++) {
                const float f0 = l.f, f = txc_vuf_next(&l, t, 0.01f, 0.01f, since < 5u);
                if (f > top) top = f;
                if (f != f0) since = (unsigned)-1;
            }
            CHECK(l.low && l.f == 0.0f && top <= txc_vuf_blind(&b) && vuf_w(&p, top) < TXC_VU_CAP_W && n < 60u, "dead, drive %+.1f dB, step %u: %.4f, %.2f W, %u results",
                  (double)p.drive_db, step, (double)top, (double)vuf_w(&p, top), n);
        }
    txc_vuf_start(&l, &b, hz, 0.02f, 4.0f, 0);
    for (unsigned i = 0; i < TXC_VU_STUCK; i++)
        VC(!l.low && l.f == 0.02f && txc_vuf_next(&l, 4.0f, __builtin_nanf(""), __builtin_nanf(""), 0) <= 0.02f);
    VC(l.low && l.f == 0.0f);
    /* a remembered factor over where a dead detector ends it: it stays there while the detector may only be late, and goes on once it reads */
    txc_vuf_start(&l, &b, hz, 0.0300f, 4.0f, 0);
    for (unsigned i = 0; i + 1u < TXC_VU_STUCK; i++) VC(txc_vuf_next(&l, 4.0f, 0.01f, 0.01f, 0) == 0.0300f);
    for (unsigned i = 0; i < 9u; i++) (void)txc_vuf_next(&l, 4.0f, 3.0f, 3.0f, 0);
    VC(!l.low && l.f > 0.0300f);
    /* what it reads in the settle time doesn't count towards the end, but the time a cut drive has been off does */
    txc_vuf_start(&l, &b, hz, 0.0300f, 4.0f, 0);
    for (unsigned i = 0; i < 20u; i++) VC(txc_vuf_next(&l, 4.0f, 0.01f, 0.01f, 1) == 0.0300f && !l.low);
    (void)txc_vuf_next(&l, 4.0f, 6.0f, 6.0f, 1);
    for (unsigned i = 0; i < TXC_VU_STUCK; i++) (void)txc_vuf_next(&l, 4.0f, 0.01f, 0.01f, 1);
    VC(l.low && l.f == 0.0f);
    /* point 2 of the review: 2.9 W read, 5 W wanted, a radio whose true slope there is 2.1 to 4.2 dB a dB: never 6 W.  Also on a row that lets it aim at 5 W */
    txc_vu_t five = b;
    five.f_top = 0.0378f, five.hi_g = 1.02f;
    for (unsigned r = 0; r < 2u; r++)
        for (float s = 1.0f; s <= 4.21f; s += 0.1f)
            for (float f0 = 0.0220f; f0 < 0.0330f; f0 += 0.0010f) {
                const txc_vu_t *rb = r ? &five : &b;
                txc_vuf_start(&l, rb, hz, f0, txc_vuf_aim_w(rb, hz, 5.0f, 0), 0);
                float w = 2.9f, most = w;
                for (unsigned i = 0; i < 300u; i++) {
                    w = 2.9f * powf(txc_vuf_next(&l, 5.0f, w, w, i % 7u < 5u) / f0, 2.0f * s);
                    most = w > most ? w : most;
                }
                CHECK(most < TXC_VU_CAP_W - 0.3f && !l.low, "row %u, slope %.1f from %.4f: %.2f W", r, (double)s, (double)f0, (double)most);
            }
    /* a radio weaker than the curve: little read at a factor where the curve is flatter; the step takes the steeper of the two slopes */
    txc_vuf_start(&l, &b, hz, 0.0300f, 4.0f, 0);
    for (unsigned i = 0; i < 2u; i++) (void)txc_vuf_next(&l, 4.0f, 0.6f, 0.6f, 0);
    VC(l.f > 0.0300f && 20.0f * log10f(l.f / 0.0300f) < 1.01f / 2.94f);
    /* within the settle time after a step: no step up; a reading high by TXC_VUF_HIGH is no reason to come down, more is; 6 W always is */
    txc_vuf_start(&l, &b, hz, 0.0250f, 2.0f, 0);
    for (unsigned i = 0; i < 20u; i++) VC(txc_vuf_next(&l, 2.0f, 1.0f, 1.0f, 1) == 0.0250f && txc_vuf_next(&l, 2.0f, 3.2f, 3.2f, 1) == 0.0250f);
    VC(txc_vuf_next(&l, 2.0f, 3.4f, 3.4f, 1) < 0.0250f);
    txc_vuf_start(&l, &b, hz, 0.0250f, 4.0f, 0);
    VC(txc_vuf_next(&l, 4.0f, 6.0f, 6.0f, 1) == 0.0f && l.capped);
    /* a step that jumps over the aim, steeper than any slope read: down at once, the least reached by the factor just over, held */
    txc_vuf_start(&l, &b, hz, 0.0230f, 2.0f, 0);
    (void)txc_vuf_next(&l, 1.0f, 1.2f, 1.2f, 0);
    VC(l.f == 0.0230f && txc_vuf_next(&l, 1.0f, 1.2f, 1.2f, 0) > 0.0230f);
    VC(txc_vuf_next(&l, 1.0f, 5.0f, 5.0f, 0) == 0.0230f);             /* the first result over it, half old or not */
    VC(txc_vuf_next(&l, 1.0f, 4.0f, 4.0f, 0) == 0.0230f);             /* holds reads from before: not a second step down */
    unsigned over = 0;
    for (unsigned i = 0; i < 300u; i++) {
        const float w = l.f >= 0.0236f ? 3.0f : 1.2f;
        over += i >= 250u && w > 2.2f;
        (void)txc_vuf_next(&l, 1.0f, w, w, 0);
    }
    VC(l.f >= 0.0236f && l.f < 0.0236f * TXC_VUF_GAP * TXC_VUF_GAP && over == 50u && !l.low);
    /* the same jump with the lower side at the least or more: the lower side is the last */
    txc_vuf_start(&l, &b, hz, 0.0230f, 4.0f, 0);
    over = 0;
    for (unsigned i = 0; i < 300u; i++) {
        const float w = l.f >= 0.0236f ? 5.5f : 2.3f;
        over += i >= 250u && w > 4.4f;
        (void)txc_vuf_next(&l, 4.0f, w, w, 0);
    }
    VC(l.f < 0.0236f && l.f * TXC_VUF_GAP * TXC_VUF_GAP > 0.0236f && over == 0u && !l.low);
    /* the 6 W stop: 0 at once, for this key-up, and low (79) */
    txc_vuf_start(&l, &b, hz, 0.0230f, 2.0f, 0);
    VC(txc_vuf_next(&l, 1.0f, TXC_VU_CAP_W, TXC_VU_CAP_W, 0) == 0.0f);
    for (unsigned i = 0; i < TXC_VU_STUCK; i++)
        VC(txc_vuf_next(&l, 5.0f, 0.0f, 0.0f, 0) == 0.0f);
    VC(l.low);
    /* the top gives less than the least: low, and no drive; the least or more, under the aim: it stays there */
    txc_vuf_start(&l, &b, hz, b.f_top, 4.0f, 0);
    for (unsigned i = 0; i < 20u; i++) (void)txc_vuf_next(&l, 5.0f, 1.9f, 1.9f, 0);
    VC(l.low && l.f == 0.0f);
    txc_vuf_start(&l, &b, hz, b.f_top, 4.0f, 0);
    for (unsigned i = 0; i < 20u; i++) (void)txc_vuf_next(&l, 5.0f, 2.1f, 2.1f, 0);
    VC(!l.low && l.f == txc_vuf_top(&b, hz));
    /* the PA warms and falls under the least where a factor just over it had read too much: up again */
    txc_vuf_start(&l, &b, hz, 0.0250f, 2.0f, 0);
    l.lo = 0.0250f, l.hi = 0.0255f;
    for (unsigned i = 0; i < 2u; i++) (void)txc_vuf_next(&l, 1.0f, 1.8f, 1.8f, 0);
    VC(l.f == 0.0255f);
    for (unsigned i = 0; i < 6u; i++) (void)txc_vuf_next(&l, 1.0f, 1.8f, 1.8f, 0);
    VC(l.f > 0.0255f);
    /* the first result after a step up holds reads from before it: no proof that the new factor is under the least */
    txc_vuf_start(&l, &b, hz, 0.0250f, 2.0f, 0);
    l.lo = 0.0250f, l.hi = 0.0255f;
    for (unsigned i = 0; i < 3u; i++) (void)txc_vuf_next(&l, 1.0f, 1.8f, 1.8f, 0);
    for (unsigned i = 0; i < 10u; i++) VC(txc_vuf_next(&l, 1.0f, 3.0f, 3.0f, 0) == 0.0255f);
    /* held (SSB, AM, CW, data): never up whatever is read; down at once over the aim, or as the step is held down, both by the curve; no least */
    const float a5 = txc_vuf_aim_w(&b, hz, 5.0f, 1);
    txc_vuf_start(&l, &b, hz, 0.0275f, a5, 1);
    for (unsigned i = 0; i < 100u; i++)
        VC(txc_vuf_next(&l, 5.0f, (float[]){ 0.0f, 0.3f, 1.0f, 3.6f, 3.8f }[i % 5u], (float[]){ 0.0f, 0.3f, 1.0f, 3.6f, 3.8f }[i % 5u], i % 3u == 0u) == 0.0275f);
    VC(!l.low);
    VC(NEARLY(txc_vuf_next(&l, 5.0f, 5.6f, 5.6f, 0), 0.0275f * txc_vuc_f(&b, a5) / txc_vuc_f(&b, 5.6f)) && vuf_w(&bench, l.f) / vuf_w(&bench, 0.0275f) <= a5 / 5.6f);
    const float cut = l.f;
    VC(NEARLY(txc_vuf_next(&l, 1.0f, 1.0f, 1.0f, 0), cut * txc_vuc_f(&b, 1.0f) / txc_vuc_f(&b, a5)));      /* 1 W for 3.5: by the curve, not by the watts' own ratio */
    VC(FIRST(&none, hz, 5u, a5, 1) * txc_vuc_f(&b, 1.0f) / txc_vuc_f(&b, a5) > 0.0200f);     /* over 0.37 W from the curve's start, not 0.15 */
    const float f = l.f;
    VC(txc_vuf_next(&l, 5.0f, 1.0f, 1.0f, 0) == f && txc_vuf_next(&l, 5.0f, 6.0f, 6.0f, 0) == 0.0f);
    /* from the last steady carrier, in place of the curve: for a radio that needs less drive too */
    txc_vuf_was_t w = { 146520000u, 1000u, 0.0260f, 4.0f, 0u };
    VC(NEARLY(FIRST(&w, hz, 5000u, 4.0f, 0), 0.0208f) && NEARLY(FIRST(&w, hz, 5000u, 4.2f, 0), 0.0208f));
    VC(NEARLY(FIRST(&w, hz, 5000u, 2.0f, 1), 0.0260f * txc_vuc_f(&b, 2.0f) / txc_vuc_f(&b, 4.0f) / 1.1f));
    VC(NEARLY(FIRST(&w, hz, 5000u, 4.0f, 1), 0.0260f / 1.1f));
    VC(NEARLY(FIRST(&w, hz + 500000u, 601000u, 4.0f, 0), 0.0208f));
    const float n0 = FIRST(&none, hz, 5u, 4.0f, 0);
    VC(FIRST(&w, hz + 500001u, 5000u, 4.0f, 0) == n0 && FIRST(&w, hz, 601001u, 4.0f, 0) == n0 && FIRST(&w, hz, 500u, 4.0f, 0) == n0);   /* the clock behind it: over the age */
    w.f = 0.05f;
    VC(FIRST(&w, hz, 5000u, 4.0f, 0) == txc_vuf_top(&b, hz) && FIRST(&w, hz, 5000u, 4.0f, 1) == txc_vuf_held_top(&b, hz));
    w.f = 0.0200f;
    VC(FIRST(&w, hz, 5000u, 4.0f, 0) == b.f_start && FIRST(&w, hz, 5000u, 4.0f, 1) < b.f_start);
    /* after a key-up cut at 6 W or ended with 79: the row's start, anywhere on the band, for as long */
    w = (txc_vuf_was_t){ 144100000u, 1000u, b.f_start, 4.0f, 1u };
    VC(FIRST(&w, 147900000u, 600000u, 4.0f, 0) == b.f_start && FIRST(&w, 147900000u, 600000u, 4.0f, 1) <= b.f_start && FIRST(&w, 147900000u, 601001u, 4.0f, 0) == n0);
    /* a remembered factor and a PA that gives more now: by up to the margin, nothing over what it settled at; then it settles as before */
    for (int d = -2; d <= 6; d++)
        for (uint8_t step = 1; step <= 25u; step += 4u) {
            vuf_pa_t p = { 0.5f * (float)d, 1.0f, 1.0f, 0u, 0u };
            const float aim = txc_vuf_aim_w(&b, hz, txc_vu_target_w(step), 0);
            txc_vuf_start(&l, &b, hz, FIRST(&none, hz, 9u, aim, 0), aim, 0);
            (void)vuf_run(&l, &p, aim, 200, &ch);
            const float end = vuf_w(&p, l.f);
            VC(!l.low);
            const txc_vuf_was_t r = { hz, 0u, l.f, end, 0u };
            for (unsigned g = 0; g < 3u; g++) {
                vuf_pa_t q = p;
                q.drive_db += (float[]){ 0.0f, 0.8f, 1.9f }[g];
                txc_vuf_start(&l, &b, hz, FIRST(&r, hz, 9u, aim, 0), aim, 0);
                CHECK(vuf_w(&q, l.f) <= end * 1.001f || l.f == b.f_start, "drive %+.1f dB step %u, %u: starts at %.2f W, was %.2f", (double)p.drive_db, step, g, (double)vuf_w(&q, l.f), (double)end);
                CHECK(vuf_run(&l, &q, aim, 200, &ch) < TXC_VU_CAP_W && ch == 0u && vuf_w(&q, l.f) >= b.least_w * 0.999f, "and settles");
            }
        }
}

/* vu-2m-numbers: a two-tone sound through the bench's curve, with and without its inverse, on a radio that needs drive_db less
 * drive than the curve says: the third-order products under one tone, dB.  Level alone: the curve says nothing of the phase */
static float vue_two(const txc_vue_t *t, float f, float (*pa)(const vuf_pa_t *, float), const vuf_pa_t *p, float *peak_w);
static float vue_im3(const txc_vue_t *t, float f, float drive_db, float *peak_w)
{
    const vuf_pa_t p = { drive_db, 1.0f, 1.0f, 0u, 0u };
    return vue_two(t, f, vuf_w, &p, peak_w);
}
static float vue_two(const txc_vue_t *t, float f, float (*pa)(const vuf_pa_t *, float), const vuf_pa_t *p, float *peak_w)
{
    double c1 = 0.0, c3 = 0.0;
    *peak_w = 0.0f;
    for (unsigned k = 0; k < 4096u; k++) {
        const double th = 6.283185307179586 * (k + 0.5) / 4096.0;
        float i = 0.5f * (float)cos(th) * 0.6f, q = 0.5f * (float)cos(th) * 0.8f;       /* peak 0.5, off the I axis */
        if (t != NULL) txc_vue_apply(t, &i, &q, 1u, 1.0f);
        const float e = 0.6f * i + 0.8f * q, w = pa(p, f * fabsf(e) / 0.5f);
        const double y = (e < 0.0f ? -1.0 : 1.0) * sqrt((double)w);
        if (w > *peak_w) *peak_w = w;
        c1 += y * cos(th), c3 += y * cos(3.0 * th);
    }
    return (float)(20.0 * log10(fabs(c1) / fabs(c3)));
}
static void test_vue(void)
{
    txc_vu_t b = *txc_vu_band(6, 2, 146520000u);
    txc_vue_t t;
    float w, w0;
    /* only on a band by the IF path with a good row */
    VC(!txc_vue_set(&t, txc_vu_band(6, 2, 446000000u), 1.0f, 0.03f, 0.5f) && !txc_vue_set(&t, NULL, 1.0f, 0.03f, 0.5f) && !txc_vue_set(&t, &b, 1.0f, 0.0f, 0.5f) && !txc_vue_set(&t, &b, 1.0f, 0.03f, 0.0f)
       && !txc_vue_set(&t, &b, 0.0f, 0.03f, 0.5f) && !txc_vue_set(&t, &b, __builtin_nanf(""), 0.03f, 0.5f));
    float i = 0.1f, q = 0.2f;
    txc_vue_apply(&t, &i, &q, 1u, 1.0f);
    VC(i == 0.1f && q == 0.2f);
    b.lo_g = 0.0f;
    VC(!txc_vue_set(&t, &b, 1.0f, 0.03f, 0.5f));
    b.lo_g = 0.78f;
    /* the watts follow the sound's square, the angle stays, and nothing is over the peak */
    const vuf_pa_t bench = { 0.0f, 1.0f, 1.0f, 0u, 0u };
    for (unsigned r = 0; r < 3u; r++) {
        const float f = (float[]){ 0.0215f, 0.0280f, 0.0330f }[r], top = vuf_w(&bench, f);
        VC(txc_vue_set(&t, &b, 1.0f, f, 0.5f));
        float was = 0.0f;
        for (unsigned k = 0; k <= 700u; k++) {
            const float a = (float)k / 500.0f;
            i = 0.5f * a * -0.6f, q = 0.5f * a * 0.8f;
            txc_vue_apply(&t, &i, &q, 1u, 1.0f);
            const float e = sqrtf(i * i + q * q) / 0.5f, out = vuf_w(&bench, f * e);
            CHECK(e <= 1.000001f && e >= was - 1e-6f && fabsf(i * 0.8f + q * 0.6f) < 1e-6f, "factor %.4f, %.3f of the peak: drive %.4f after %.4f", (double)f, (double)a, (double)e, (double)was);
            if (a >= 0.05f && a <= 1.0f)
                CHECK(fabsf(sqrtf(out / top) - a) < 0.012f, "factor %.4f: %.3f of the peak comes out as %.3f", (double)f, (double)a, (double)sqrtf(out / top));
            was = e;
        }
    }
    i = __builtin_nanf(""), q = 0.1f;
    txc_vue_apply(&t, &i, &q, 1u, 1.0f);
    VC(i == 0.0f && q == 0.0f);
    i = q = 0.0f;
    txc_vue_apply(&t, &i, &q, 1u, 1.0f);
    VC(i == 0.0f && q == 0.0f);
    VC(txc_vue_set(&t, &b, 1.0f, 0.5f, 0.5f));        /* a factor over the row's top: the table is the top's */
    const txc_vue_t top_t = t;
    VC(txc_vue_set(&t, &b, 1.0f, b.f_top, 0.5f) && memcmp(&t, &top_t, sizeof t) == 0);
    /* two tones */
    for (unsigned r = 0; r < 2u; r++) {
        const float f = r ? 0.0330f : 0.0240f;
        VC(txc_vue_set(&t, &b, 1.0f, f, 0.5f));
        for (int d = -2; d <= 2; d++) {
            const float without = vue_im3(NULL, f, (float)d, &w0), with = vue_im3(&t, f, (float)d, &w);
            if (getenv("VUE_SHOW"))
                printf("factor %.4f, drive %+d dB: third order %.1f dB under a tone without, %.1f with; peak %.2f W\n", (double)f, d, (double)without, (double)with, (double)w);
            CHECK(fabsf(w - w0) < 0.01f * w0 && with > without + 4.0f && (d != 0 || with > 35.0f), "factor %.4f, drive %+d dB: %.1f and %.1f dB, %.2f W", (double)f, d,
                  (double)without, (double)with, (double)w);
        }
    }
}

/* vu-2m-next: another radio's curve bent, not only moved: its dB of watts a dB of drive 15 % less or more all the way, about 2 W */
static float vue_bend = 1.0f;
static float vue_bent(const vuf_pa_t *p, float f)
{
    const float w = vuf_w(p, f);
    return w > 0.0f ? 2.0f * powf(w / 2.0f, vue_bend) : 0.0f;
}
/* a unit's curve from its own steady carrier, then two tones: raw, by the bench's curve before any carrier, and by what was learned */
static void test_vul(void)
{
    const txc_vu_t *b = txc_vu_band(6, 2, 146520000u);
    static const struct { float drive, gain, bend; } unit[] = { { 0, 0, 1 }, { 2, 0, 1 }, { 3, 0, 1 }, { -2, 0, 1 }, { 0, 2, 1 }, { 0, 3, 1 }, { 0, -2, 1 }, { 2, 1, 1 },
        { 0, 0, 0.85f }, { 0, 0, 1.15f }, { 0, 0, 0.7f }, { 0, 0, 1.3f } };
    const txc_vuf_was_t none = { 0 };
    const uint32_t hz = 146520000u;
    for (unsigned k = 0; k < sizeof unit / sizeof unit[0]; k++) {
        const vuf_pa_t p = { unit[k].drive, powf(10.0f, unit[k].gain / 10.0f), 1.0f, 0u, 0u };
        vue_bend = unit[k].bend;
        txc_vul_t u = { 0 };
        txc_vuf_t l;
        float drive = 9.0f, w_raw, w_no, w_yes;
        VC(!txc_vul_fit(&u, b, &drive) && drive == 1.0f);
        const float aim = txc_vuf_aim_w(b, hz, 5.0f, 0);
        float read = 0.0f, first = 0.0f;
        txc_vuf_was_t was = none;
        for (unsigned ku = 0; ku < 2u; ku++) {      /* two FM key-ups */
        txc_vuf_start(&l, b, hz, txc_vuf_first(b, &was, hz, 1500u, aim, 0), aim, 0);
        unsigned since = 5u;
        for (unsigned i = 0; i < 200u; i++, since++) {
            const float f0 = l.f, noise = 1.0f + 0.02f * (float)((int)(i * 7u % 5u) - 2) / 2.0f;
            read = vue_bent(&p, f0) * noise;
            if (since >= 5u && l.wait == 0u && !l.capped) txc_vul_add(&u, b, hz, f0, read);    /* as the glue */
            if (txc_vuf_next(&l, 5.0f, read, read, since < 5u) != f0) since = 0u;
        }
        VC(!l.capped);
        was = (txc_vuf_was_t){ hz, 1000u, l.f, read, 0u };
        if (ku == 0u) {
            txc_vue_t t;
            VC(txc_vul_fit(&u, b, &drive) && txc_vue_set(&t, b, drive, l.f / TXC_VU_DOWN, 0.5f));
            first = vue_two(&t, l.f / TXC_VU_DOWN, vue_bent, &p, &w_yes);
        }
        }
        const int got = txc_vul_fit(&u, b, &drive);
        /* the peak: with nothing known, and after that carrier */
        const float h = txc_vuf_aim_w(b, hz, 5.0f, 1), f_no = txc_vuf_first(b, &none, hz, 5u, h, 1), f_yes = txc_vuf_first(b, &was, hz, 2000u, h, 1);
        txc_vue_t t0, t1;
        VC(txc_vue_set(&t0, b, 1.0f, f_no, 0.5f) && txc_vue_set(&t1, b, drive, f_yes, 0.5f));
        const float raw = vue_two(NULL, f_yes, vue_bent, &p, &w_raw), no = vue_two(&t0, f_no, vue_bent, &p, &w_no), yes = vue_two(&t1, f_yes, vue_bent, &p, &w_yes);
        if (getenv("VUE_SHOW"))
            printf("unit drive %+.0f dB, gain %+.0f dB, bend %.2f: third order raw %.0f (%.1f W), bench's curve %.0f (%.1f W), after one FM key-up %.0f, two %.0f (%.1f W); drive read %+.2f dB\n", (double)unit[k].drive,
                   (double)unit[k].gain, (double)vue_bend, (double)raw, (double)w_raw, (double)no, (double)w_no, (double)first, (double)yes, (double)w_yes, 20.0 * log10((double)drive));
        CHECK(w_no < TXC_VU_CAP_W && w_yes < TXC_VU_CAP_W && w_raw < TXC_VU_CAP_W, "unit %u: peaks %.2f, %.2f W", k, (double)w_no, (double)w_yes);
        CHECK(yes > raw + 6.0f && first > raw + 6.0f, "unit %u: learned %.1f dB, raw %.1f", k, (double)yes, (double)raw);
        if (vue_bend == 1.0f)
            CHECK(got && fabsf(20.0f * log10f(drive) - unit[k].drive) < 0.5f && yes > 28.0f, "unit %u: %d, drive %.2f dB, %.1f dB", k, got, 20.0 * log10((double)drive), (double)yes);
    }
    vue_bend = 1.0f;
    /* with nothing known, 3 dB either way stays under the cap at the peak, at every frequency */
    for (uint32_t at = b->lo_hz; at <= b->hi_hz; at += 20000u) {
        const float f = txc_vuf_held_top(b, at), g = txc_vuf_gain(b, at);
        const vuf_pa_t more = { 0.0f, TXC_VUF_STRONG * g, 1.0f, 0u, 0u };
        CHECK(vuf_w(&more, f) < TXC_VU_CAP_W && txc_vuc_w(b, f * sqrtf(TXC_VUF_STRONG)) * g < TXC_VU_CAP_W && f <= txc_vuf_top(b, at), "held top at %u: %.4f", at, (double)f);
    }
    txc_vuf_t l;
    /* after any steady carrier, whatever its factor or how near, a held one starts at the held top at most, and a move takes the top there */
    for (float f0 = 0.0200f; f0 < 0.0380f; f0 += 0.0010f) {
        const txc_vuf_was_t was = { hz, 1000u, f0, 3.0f, 0u };
        const float h = txc_vuf_first(b, &was, hz, 2000u, 3.0f, 1), top = txc_vuf_held_top(b, hz);
        CHECK(h <= top && fabsf(h - (f0 / TXC_VU_DOWN < top ? f0 / TXC_VU_DOWN : top)) < 1e-6f, "after FM at %.4f: %.4f", (double)f0, (double)h);
    }
    txc_vuf_start(&l, b, hz, 0.0330f, 3.5f, 1);
    VC(l.f == txc_vuf_held_top(b, hz) && l.f < 0.0300f);
    txc_vuf_restart(&l, 0.5f * l.f);             /* vu-70-mend: speech keeps its own on a far move, a steady carrier goes down, never up */
    VC(l.f == txc_vuf_held_top(b, hz));
    txc_vuf_t still = l;
    still.held = 0u, txc_vuf_restart(&still, 0.5f * l.f);
    VC(still.f == 0.5f * l.f);
    txc_vuf_restart(&still, l.f);
    VC(still.f == 0.5f * l.f);
    txc_vuf_moved(&l, hz + 400000u);
    VC(l.f == txc_vuf_held_top(b, hz + 400000u) && l.hz == hz + 400000u);
    const float low = l.f;
    txc_vuf_moved(&l, hz);
    VC(l.f == low);
    /* nothing learned from what the meter can't see, over the cap, outside the row, or not a number */
    txc_vul_t u = { 0 }, zero = { 0 };
    txc_vul_add(&u, b, hz, 0.0250f, 0.49f), txc_vul_add(&u, b, hz, 0.0250f, 6.0f), txc_vul_add(&u, b, hz, 0.0194f, 1.0f), txc_vul_add(&u, b, hz, 0.0379f, 1.0f);
    txc_vul_add(&u, b, hz, 0.0250f, __builtin_nanf("")), txc_vul_add(&u, b, hz, __builtin_nanf(""), 1.0f);
    VC(memcmp(&u, &zero, sizeof u) == 0);
    /* none: the bench's curve.  One, 2 dB of watts over it: some of each, never all of it */
    float drive;
    VC(!txc_vul_fit(&u, b, &drive) && drive == 1.0f);
    txc_vul_add(&u, b, hz, 0.0290f, 2.45f * 1.585f);
    VC(txc_vul_fit(&u, b, &drive) && drive > 1.05f && drive < 1.12f);
    u = zero;
    txc_vul_add(&u, b, hz, 0.0243f, 1.16f), txc_vul_add(&u, b, hz, 0.0303f, 2.93f);
    txc_vul_add(&u, b, hz, 0.0270f, 1.9f);
    VC(txc_vul_fit(&u, b, &drive) && fabsf(drive - 1.0f) < 0.05f);
    /* a reading is brought to the curve's own frequency: one amplifier read at both ends of the band is one curve */
    u = zero;
    for (unsigned k = 0; k < 6u; k++) {
        const uint32_t at = k % 2u ? 147990000u : 144010000u;
        const float f = 0.0230f + 0.0020f * (float)k;
        txc_vul_add(&u, b, at, f, txc_vuc_w(b, f) * txc_vuf_gain(b, at));
    }
    for (unsigned k = 0; k < TXC_VUL_N; k++)
        if (u.n[k] != 0u)
            CHECK(fabsf(u.w_db[k] - 10.0f * log10f(txc_vuc_w(b, b->f_start * powf(10.0f, u.f_db[k] / 20.0f)))) < 0.02f, "cell %u: %.2f dB", k, (double)u.w_db[k]);
    VC(txc_vul_fit(&u, b, &drive) && fabsf(drive - 1.0f) < 0.01f);
    /* an old reading weighs an eighth at most: 24 new ones, 1 dB up, have the cell */
    u = zero;
    for (unsigned k = 0; k < 224u; k++) txc_vul_add(&u, b, hz, 0.0243f, k < 200u ? 1.16f : 1.16f * 1.2589f);
    float cell = 0.0f;
    for (unsigned k = 0; k < TXC_VUL_N; k++) cell += u.n[k] != 0u ? u.w_db[k] : 0.0f;
    CHECK(fabsf(cell - 10.0f * log10f(1.16f * 1.2589f)) < 0.1f, "after 24 new readings: %.2f dB", (double)cell);
    /* vu-2m-mend: cells no one amplifier gives are all dropped: a miss over 0.7 dB each; under it they stay */
    static const struct { float drive, a_db, b_db; int keep; } cells[] = { { 0, 0, 0, 1 }, { 3.5f, 0, 0, 1 }, { -3.0f, 0, 0, 1 }, { 0, 0.55f, -0.55f, 1 }, { 0, 0.95f, -0.95f, 0 } };
    for (unsigned c = 0; c < sizeof cells / sizeof cells[0]; c++) {
        u = zero;
        for (unsigned k = 0; k < 8u; k++) {
            const float f = 0.0200f * powf(10.0f, 0.03f * (float)k), w = txc_vuc_w(b, f * powf(10.0f, cells[c].drive / 20.0f)) * powf(10.0f, (k % 2u ? cells[c].a_db : cells[c].b_db) / 10.0f);
            txc_vul_add(&u, b, hz, f, w);
        }
        VC(memcmp(&u, &zero, sizeof u) != 0);
        const int got = txc_vul_fit(&u, b, &drive);
        CHECK(got == cells[c].keep && (memcmp(&u, &zero, sizeof u) != 0) == cells[c].keep && (cells[c].keep ? fabsf(20.0f * log10f(drive) - cells[c].drive) < 0.6f : drive == 1.0f), "cells %u: %d, drive %.2f dB", c, got, 20.0 * log10((double)drive));
    }
    u = zero;
    /* watts by the factor's square from the start up: 5 dB of drive fits them within 0.1 dB, and that is past the end of the 4 */
    for (unsigned k = 0; k < 8u; k++) {
        const float r = powf(10.0f, 0.015f * (float)k);
        txc_vul_add(&u, b, hz, 0.0200f * r, 3.39f * r * r);
    }
    VC(memcmp(&u, &zero, sizeof u) != 0 && !txc_vul_fit(&u, b, &drive) && drive == 1.0f && memcmp(&u, &zero, sizeof u) == 0);
    for (float f = 0.0240f; f < 0.0370f; f += 0.0010f) txc_vul_add(&u, b, hz, f, 0.5f * txc_vuc_w(b, f));
    VC(txc_vul_fit(&u, b, &drive) && fabsf(drive - 1.0f) < 0.02f);                        /* an antenna that reads half, alone: the same curve */
}

int main(void)
{
    test_vuf();
    test_vue();
    test_vul();
    vu_drive_test();
    vu_least_test();
    if (seen_bad() != 0) {
        printf("txcarrier: FAIL: the loop's hold with no power read\n");
        return 1;
    }
    test_reads_fm_first_step();
    {   /* range1-hold, PR #105 review point 2: 10 m FM on a range-1 radio. The glue gives the loop the step set
         * and the step in effect (Pmr171EepromCal_StepInEffect: eepromcal_hfp_step(step, range)); the loop's P
         * (percent of the band's 0x36 level) stays under txc_fmpl_cap of the lower. The hold kept range 1 at 12,
         * 48 %; now each step has its own share, 100 % at 25. */
        static const uint8_t want[26] = { 0, 10, 10, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52,
                                          56, 60, 64, 68, 72, 76, 80, 84, 88, 92, 96, 100 };
        for (uint8_t step = 1u; step <= 25u; step++)
        {
            const uint8_t now = eepromcal_hfp_step(step, 1u);
            CHECK(now == step, "10 m FM range 1, step %u: step in effect %u", step, now);
            CHECK(txc_fmpl_cap(now) == want[step], "10 m FM range 1, step %u: share %u %%, want %u %%", step,
                  txc_fmpl_cap(now), want[step]);
            uint16_t p = TXC_FMPL_START;
            for (int i = 0; i < 200; i++)
                p = txc_fmpl_held(p, step, now, 0.01f, 1);   /* the meter's 0.01 W floor, under every target: P climbs */
            CHECK(p == want[step], "10 m FM range 1, step %u: the loop settles at %u %%, want %u %%", step, p, want[step]);
        }
    }
    {   /* tx-vu: FM from 28 MHz with a BK4819 direct value not known is its own refusal (TXR_FM_HI_UNKNOWN) */
        txc_in_t in = base(146520000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 1, "146.52 FM: 0x36 not read");
        in = base(50200000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 1, "50.2 FM: 0x36 not read");
        in.tone_dhz = 2600; in.pa36_fm_hi = 0xFFBA; in.bw43_fm_hi = 0x1234;   /* made up */
        CHECK(txc_fm_hi_unknown(&in) == 1, "a sub-tone outside the stock's table");
        in.tone_dhz = 885;
        CHECK(txc_fm_hi_unknown(&in) == 0, "88.5 Hz: known");
        in.tone_dhz = 0;
        CHECK(txc_fm_hi_unknown(&in) == 0, "both values known, no tone: not this reason");
        in = base(7240000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 0, "FM below 28 MHz: the Si5351 path");
        in = base(21400000u, TXC_FM);
        CHECK(txc_fm_hi_unknown(&in) == 0, "FM 21.4: the Si5351 path since V3.7.7");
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
    /* FM at 14.2 MHz: below 28 MHz it goes through the IF like SSB */
    {
        const want_t t[] = HF_TAIL(59200000u, 2);
        txc_in_t in = base(14200000u, TXC_FM);
        CHECK(!txc_fm_hi(&in), "FM 14.2 taken as FM from 28 MHz");
        key_if("FM 14.2", &in, 59200000u, t, sizeof t / sizeof t[0]);
        in = base(27999999u, TXC_FM);
        CHECK(!txc_fm_hi(&in), "FM 27.999999 taken as FM from 28 MHz");
        in = base(28000000u, TXC_FM);
        CHECK(txc_fm_hi(&in), "FM 28.0 not FM from 28 MHz (V3.7.7 0x0805f696)");
        in = base(18100000u, TXC_FM);   /* V3.7.2 sent this from the BK4819; V3.7.7 through the IF */
        const want_t t18[] = HF_TAIL(63100000u, 2);
        key_if("FM 18.1", &in, 63100000u, t18, sizeof t18 / sizeof t18[0]);
        in = base(29600000u, TXC_FM);
        in.fm_5k = 1;       /* 5 kHz deviation: the IF path at any frequency */
        const want_t t5[] = HF_TAIL(74600000u, 2);
        key_if("FM 29.6 5 kHz", &in, 74600000u, t5, sizeof t5 / sizeof t5[0]);
        /* fix-15-fm28 (issue #15): the edge from the model's row (fm_hi_hz), 0 the stock's 28 MHz. At the PMR-171's
         * 30 MHz, FM at 2.5 kHz on 10 m keys the IF path, the same sequence as at 5 kHz: 0x36 is the IF path's, never
         * pa36_fm_hi (the direct path's floor, 0xFF90, here as a marker) */
        in = base(28500000u, TXC_FM);
        in.fm_hi_hz = 30000000u;
        in.pa36_fm_hi = 0xFF90;
        CHECK(!txc_fm_hi(&in) && txc_bk_hz(&in) == 73500000u, "PMR-171 FM 28.5 2.5 kHz taken as direct");
        for (int32_t u = -570; u <= 570; u += 380) {   /* the user's own correction moves the chip by as much, on either way up */
            in.user_hz = u;
            CHECK(txc_bk_hz(&in) == (uint32_t)(73500000 + u), "a correction of %d Hz: %u", (int)u, (unsigned)txc_bk_hz(&in));
        }
        in.user_hz = 0;
        const want_t t285[] = HF_TAIL(73500000u, 2);
        key_if("PMR-171 FM 28.5 2.5 kHz", &in, 73500000u, t285, sizeof t285 / sizeof t285[0]);
        in = base(29600000u, TXC_FM);
        in.fm_hi_hz = 30000000u;
        in.pa36_fm_hi = 0xFF90;
        CHECK(!txc_fm_hi(&in), "PMR-171 FM 29.6 2.5 kHz taken as direct");
        key_if("PMR-171 FM 29.6 2.5 kHz", &in, 74600000u, t5, sizeof t5 / sizeof t5[0]);
        in.fm_5k = 1;
        key_if("PMR-171 FM 29.6 5 kHz", &in, 74600000u, t5, sizeof t5 / sizeof t5[0]);
        static const struct { uint32_t edge, hz; int hi; } e[] = {
            { 30000000u, 29999999u, 0 }, { 30000000u, 30000000u, 1 }, { 30000000u, 50500000u, 1 },   /* 6 m: direct */
            { 0u, 27999999u, 0 }, { 0u, 28000000u, 1 }, { 0u, 28500000u, 1 },   /* no row's edge: the stock's 28 MHz */
            { 28000000u, 28500000u, 1 },                                         /* a row whose field says 28 MHz */
        };
        for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++)
        {
            in = base(e[i].hz, TXC_FM);
            in.fm_hi_hz = e[i].edge;
            CHECK(txc_fm_hi(&in) == e[i].hi, "edge %u, FM %u: direct %d", (unsigned)e[i].edge, (unsigned)e[i].hz, txc_fm_hi(&in));
            in.fm_5k = 1;
            CHECK(!txc_fm_hi(&in), "edge %u, FM %u 5 kHz: direct", (unsigned)e[i].edge, (unsigned)e[i].hz);
        }
    }
    /* FM at 29.6 MHz: no Si5351 write, BK4819 at the dial, the FM transmit-on, exp 7 bit 15 low */
    {
        const want_t t[] = {
            BKW(0x50, 0x3B20), BKW(0x51, 0), BKW(0x38, LO(29600000u)), BKW(0x39, HI(29600000u)),
            BKW(0x36, 0xFFBA), BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0),
            BKW(0x40, 0x34D0), BKW(0x43, 0x7F20), BKW(0x43, 0x1234), WAITF, BKW(0x30, 0xC1FE),
            EXPW(7, 15, 1, 0), EXPW(7, 11, 2, 3) };
        txc_in_t in = base(29600000u, TXC_FM);
        txc_seq_t s;
        in.pa36_fm_hi = 0xFFBA;   /* made up */
        in.bw43_fm_hi = 0x1234;   /* made up */
        CHECK(txc_fm_hi(&in) && txc_bk_hz(&in) == 29600000u, "FM 29.6 not FM from 28 MHz");
        for (int32_t u = -570; u <= 570; u += 380) {   /* the user's own correction moves the chip by as much, on either way up */
            in.user_hz = u;
            CHECK(txc_bk_hz(&in) == (uint32_t)(29600000 + u), "a correction of %d Hz: %u", (int)u, (unsigned)txc_bk_hz(&in));
        }
        in.user_hz = 0;
        CHECK(txc_key(&in, &s) == TXC_MAY && s.si.n == 0, "FM 29.6 refused or Si5351 listed");
        expect("FM 29.6", &s, 0, t, sizeof t / sizeof t[0]);
        round_trip("FM 29.6", &in);
        in.tone_dhz = 885;      /* 88.5 Hz: 0x51 0x9045, 0x07 the word, in place of 0x51 0 (0x0805f790) */
        txc_seq_t st;
        const want_t tt[] = {
            BKW(0x50, 0x3B20), BKW(0x51, 0x9045), BKW(0x07, 1827), BKW(0x38, LO(29600000u)), BKW(0x39, HI(29600000u)),
            BKW(0x36, 0xFFBA), BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0),
            BKW(0x40, 0x34D0), BKW(0x43, 0x7F20), BKW(0x43, 0x1234), WAITF, BKW(0x30, 0xC1FE),
            EXPW(7, 15, 1, 0), EXPW(7, 11, 2, 3) };
        CHECK(txc_key(&in, &st) == TXC_MAY && st.si.n == 0, "FM 29.6 88.5 Hz refused");
        expect("FM 29.6 88.5 Hz", &st, 0, tt, sizeof tt / sizeof tt[0]);
        in.tone_dhz = 669;
        refused("FM 29.6 tone below the table", &in, TXC_NK_TONE);
        in.tone_dhz = 2542;
        refused("FM 29.6 tone above the table", &in, TXC_NK_TONE);
        in.tone_dhz = 0;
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
        txc_in_t in = base(14200000u, TXC_OTHER);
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
        CHECK(txc_si_offset(4, TXC_CW, 0, TXC_IQ_PLAIN) == -12000 && txc_si_offset(3, TXC_SSB, 1, TXC_IQ_PLAIN) == 0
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
        CHECK(s.op[0].kind == TXC_OP_BK && s.op[0].a == 0x30 && s.op[0].v == 0, "retune: the carrier off before anything moves");
        /* sweep-fix: the stock's transmit-on after the words (0x0805f580 into 0x0805f4ec), as at the key-up, or the chip may stay put */
        const want_t w[] = { BKW(0x38, LO(59250000u)), BKW(0x39, HI(59250000u)), BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0),
                             BKW(0x40, 0), BKW(0x43, 0x0050), { TXC_OP_WAIT_US, 0, 0, 0, 150u }, BKW(0x30, 0xC0FA) };
        off_first(&s);
        expect("retune 14.25", &s, p.n, w, 9);
        in = base(14250000u, TXC_OTHER);
        CHECK(txc_retune(&in, &s) == TXC_NK_MODE && s.n == 0 && s.si.n == 0, "a refused retune lists nothing");
        in = base(145500000u, TXC_FM);
        in.pa36_fm_hi = 0xFFB8;
        in.bw43_fm_hi = 0x0000;
        CHECK(txc_retune(&in, &s) == TXC_MAY && s.si.n == 0, "FM from 28 MHz: no Si5351 write");
        const want_t w2[] = { BKW(0x38, LO(145500000u)), BKW(0x39, HI(145500000u)), BKW(0x37, 0x1D0F), BKW(0x52, 0x028F), BKW(0x30, 0),
                              BKW(0x40, 0x34D0), BKW(0x43, 0x7F20), BKW(0x43, 0), { TXC_OP_WAIT_US, 0, 0, 0, 200u }, BKW(0x30, 0xC1FE) };
        off_first(&s);
        expect("retune FM 145.5", &s, 0, w2, 10);
    }
    {   /* txc-fm-digi: DIGI keys as SSB (the IF way), CLK2 at zero IF without offset; SAM and others refused */
        txc_in_t a = base(7074000u, TXC_SSB), d = base(7074000u, TXC_DIGI);
        txc_seq_t sa, sd;
        CHECK(txc_key(&a, &sa) == TXC_MAY && txc_key(&d, &sd) == TXC_MAY && sa.n == sd.n && sa.si.n == sd.si.n
              && memcmp(sa.op, sd.op, sizeof sa.op[0] * sa.n) == 0, "DIGI 7.074 not keyed as SSB");
        d.iq_path = TXC_IQ_NK;
        refused("DIGI, the exciter not known", &d, TXC_NK_IQ);
        d = base(29600000u, TXC_DIGI);
        CHECK(!txc_fm_hi(&d) && txc_bk_hz(&d) == 29600000u + TXC_TX_IF_DEFAULT, "DIGI 29.6 not the IF way");
        CHECK(txc_si_offset(1, TXC_DIGI, 1, TXC_IQ_PLAIN) == 0 && txc_si_offset(1, TXC_DIGI, 0, TXC_IQ_PLAIN) == 6000
              && txc_si_offset(2, TXC_DIGI, 0, TXC_IQ_MIRROR) == 6000, "DIGI's CLK2 offset");
        txc_in_t o = base(7074000u, TXC_OTHER);
        refused("SAM (other)", &o, TXC_NK_MODE);
        /* the stock's 0x36 (0x0805f2e8) on made-up levels */
        CHECK(txc_fm_pa36(7, 100, 6, 1) == 0xFF97 && txc_fm_pa36(7, 100, 2, 1) == 0xFFBF && txc_fm_pa36(7, 100, 3, 0) == 0xFF97,
              "0x36: model and region bits");
        CHECK(txc_fm_pa36(5, 50, 6, 0) == 0xFF92 && txc_fm_pa36(0, 100, 6, 1) == 0xFF90 && txc_fm_pa36(3, 0, 3, 1) == 0xFFB8
              && txc_fm_pa36(7, 120, 6, 1) == 0xFF97, "0x36: level x pct / 100, 0-7");
        CHECK(txc_fm_pa36(8, 100, 6, 1) == -1 && txc_fm_pa36(-1, 100, 6, 1) == -1, "0x36: a level outside 0-7");
        txc_in_t f = base(29600000u, TXC_FM);
        txc_seq_t sf;
        f.pa36_fm_hi = txc_fm_pa36(4, TXC_FM_PA_PCT, 6, 1);
        f.bw43_fm_hi = TXC_FM_BW43;
        int got36 = -1, got43 = -1;
        CHECK(txc_key(&f, &sf) == TXC_MAY, "FM 29.6 with the stock's words refused");
        for (unsigned i = 0; i < sf.n; i++)
        {
            if (sf.op[i].kind == TXC_OP_BK && sf.op[i].a == 0x36) { got36 = sf.op[i].v; }
            if (sf.op[i].kind == TXC_OP_BK && sf.op[i].a == 0x43) { got43 = sf.op[i].v; }   /* the last 0x43 */
        }
        CHECK(got36 == 0xFF94 && got43 == 0x3028, "FM 29.6: 0x36 %04x, 0x43 %04x", got36, got43);
        f.pa36_fm_hi = txc_fm_pa36(9, TXC_FM_PA_PCT, 6, 1);
        refused("FM 29.6, the level not held", &f, TXC_NK_FM_PA);
        /* txc-fm-digi-2: the power loop on made-up readings; plant: forward W = k x P */
        CHECK(txc_fmpl_target_w(1) == 0.8f && txc_fmpl_target_w(25) == 20.0f && txc_fmpl_target_w(0) == 0.0f
              && txc_fmpl_target_w(26) == 20.0f && txc_fmpl_target_w(30) == 20.0f && txc_fmpl_target_w(31) == 0.0f, "loop: target W from the step, 26-30 as 25 (steps-30)");
        CHECK(txc_fmpl_cap(30) == txc_fmpl_cap(25) && txc_fmpl_cap(26) == 100u && txc_fmpl_cap(31) == TXC_FMPL_FLOOR, "cap: 26-30 as 25 (steps-30)");
        CHECK(txc_fmpl_meas_w(3.4f) > 47.99f && txc_fmpl_meas_w(3.4f) < 48.01f, "loop: measured x 16 x 30 / 34");
        /* pwr-watts-up-2: with the table's watts, the loop measures meter-fit's watts; else the stock's F */
        CHECK(fabsf(txc_fmpl_meas_w(txc_fmpl_reading(0.5f, 12.0f, 1)) - 12.0f) < 1e-3f && txc_fmpl_reading(0.5f, 12.0f, 0) == 0.5f
              && txc_fmpl_reading(0.5f, NAN, 1) == 0.5f && txc_fmpl_reading(0.5f, -1.0f, 1) == 0.5f,
              "loop: the reading, fit or the stock's F");
        for (uint16_t from = TXC_FMPL_START; from <= 100u; from += 90u)   /* from below and from above */
        {
            uint16_t p = from, last = 0;
            unsigned moves = 0;
            for (unsigned i = 0; i < 300u; i++)
            {
                last = p;
                p = txc_fmpl_step(p, 10, 0.01f * p, 1);   /* target 8 W */
                moves += p != last;
            }
            const float m = txc_fmpl_meas_w(0.01f * p);
            CHECK(p == last && m > 8.0f * 0.8f && m < 8.0f * 1.2f && moves > 0, "loop: settles at the target from %u: P %u, m %.2f",
                  (unsigned)from, (unsigned)p, (double)m);
        }
        {
            uint16_t p = TXC_FMPL_START, hi = 0;
            for (unsigned i = 0; i < 1000u; i++)
            {
                p = txc_fmpl_step(p, 25, 0.001f * p, 1);    /* a weak plant: always under 20 W */
                hi = p > hi ? p : hi;
            }
            CHECK(hi == 100u && (txc_fm_pa36(5, hi, 6, 0) & 7) == 5 && txc_fmpl_step(250, 25, 0.0f, 0) == 100u,
                  "loop: never past the band's level (P %u)", (unsigned)hi);
        }
        int low = TXC_FMPL_START < 100u;
        for (int l = 0; l <= 7; l++)
        {
            low = low && (txc_fm_pa36(l, TXC_FMPL_START, 6, 0) & 7) == 0;
        }
        CHECK(low && txc_fmpl_step(TXC_FMPL_START, 1, 0.01f * TXC_FMPL_START, 1) <= TXC_FMPL_START + 1u,
              "loop: starts at the lowest level at a low step");
        CHECK(txc_fmpl_step(40, 25, 0.1f, 0) == 40 && txc_fmpl_step(40, 25, 0.0f / 0.0f, 1) == 40
              && txc_fmpl_step(40, 25, 0.005f, 1) == 40, "loop: holds on a missing, stale or near-zero reading");
        CHECK(txc_fmpl_step(40, 1, 1.0f, 1) == 38 && txc_fmpl_step(40, 1, 0.2f, 1) == 39 && txc_fmpl_step(11, 1, 1.0f, 1) == 10
              && txc_fmpl_step(9, 1, 1.0f, 1) == 9 && txc_fmpl_step(40, 0, 0.0f, 1) == 39
              && txc_fmpl_step(40, 0, -1.0f, 1) == 39, "loop: lowers over target, to the floor");
        CHECK(txc_fmpl_step(40, 10, 0.3f, 1) == 41 && txc_fmpl_step(40, 25, 0.4f, 1) == 42 && txc_fmpl_step(40, 10, 0.6f, 1) == 40
              && txc_fmpl_step(100, 25, 0.4f, 1) == 100
              && txc_fmpl_step(40, 10, 0.5f, 1) == 40, "loop: raises under target by 1 or 2, holds inside 20 %%");
        /* fm-10m: the cause, on the stock's copy. A carrier the meter can't see shows 0.01 W, measured 0.14 W:
         * over the 0.1 hold, so under target, and P climbs to the band's full level at step 1. */
        mtr_init();
        uint16_t pm, pe;
        float w;
        CHECK(mtr_tab[0] == 0.01f && txc_fmpl_meas_w(mtr_tab[0]) > 0.1f, "fm-10m: no carrier %.3f W measures over 0.1", mtr_tab[0]);
        pe = fmpl_run(0, 1, 7, 1e6f, &pm, &w);
        CHECK(pe == 100u && w == 10.0f, "fm-10m: stock loop, meter blind, step 1: P %u, %.2f W (full level)", pe, w);
        pe = fmpl_run(0, 1, 7, 100.0f, &pm, &w);
        CHECK(w > 4.0f * txc_fmpl_target_w(1), "fm-10m: stock loop, meter 100x low, step 1: P %u, %.2f W past 0.8 W", pe, w);
        pe = fmpl_run(0, 5, -1, 23.0f, &pm, &w);
        CHECK(w > 1.2f * txc_fmpl_target_w(5), "fm-10m: stock loop, meter 23x low, step 5: %.2f W past 4 W", w);
        /* the fix: txc_fmpl_next never passes the step's cap, whatever the meter reads, on every band level */
        static const float fs[6] = { 1.0f, 480.0f / 34.0f, 23.0f, 100.0f, 1e3f, 1e6f };
        unsigned bad = 0, badlow = 0, badblind = 0;   /* blind: climbs to the step's cap and no further */
        for (int lv = -1; lv <= 7; lv++)
        {
            for (unsigned st = 0; st <= TXC_FMPL_STEPS + 1u; st++)
            {
                for (unsigned k = 0; k < 6u; k++)
                {
                    pe = fmpl_run(1, (uint8_t)st, lv, fs[k], &pm, &w);
                    bad += pm > txc_fmpl_cap((uint8_t)st);
                    badlow += lv >= 0 && st <= 2u && (txc_fm_pa36(lv, pm, 6, 0) & 7) != 0;
                    badblind += k == 5u && pe != txc_fmpl_cap((uint8_t)st);
                }
            }
        }
        CHECK(bad == 0 && badlow == 0 && badblind == 0, "fm-10m: guarded loop: %u over the cap, %u steps 1-2 off level 0, %u blind not at the cap",
              bad, badlow, badblind);
        CHECK(txc_fmpl_cap(0) == TXC_FMPL_FLOOR && txc_fmpl_cap(1) == TXC_FMPL_FLOOR && txc_fmpl_cap(2) == TXC_FMPL_FLOOR
              && txc_fmpl_cap(3) == 12u && txc_fmpl_cap(13) == 52u && txc_fmpl_cap(25) == 100u && txc_fmpl_cap(31) == TXC_FMPL_FLOOR,   /* steps-30: 26-30 as 25 */
              "fm-10m: the cap, 100 x step / 25, at least the floor");
        /* must move: where the loop's measure is the real W, every step under its cap settles within 20 %%,
         * and on the very same readings as the stock's loop */
        unsigned far = 0, differ = 0;
        for (uint8_t st = 3; st <= TXC_FMPL_STEPS; st++)
        {
            uint16_t ps = TXC_FMPL_START, pg = TXC_FMPL_START;
            for (unsigned i = 0; i < 200u; i++)
            {
                const float fs1 = mtr_read(fmpl_real(ps, -1), 480.0f / 34.0f), fg = mtr_read(fmpl_real(pg, -1), 480.0f / 34.0f);
                ps = txc_fmpl_step(ps, st, fs1, 1);
                pg = txc_fmpl_next(pg, st, fg, 1);
                differ += ps != pg;
            }
            far += fabsf(fmpl_real(pg, -1) - txc_fmpl_target_w(st)) > 0.2f * txc_fmpl_target_w(st);
        }
        CHECK(far == 0 && differ == 0, "fm-10m: meter right: %u steps not within 20 %%, %u readings unlike the stock", far, differ);
        /* 16 Dec (docs/reports/power-run-16dec.md): FM step 25 on 10 m gave 19 W on the owner's meter, scale x1.
         * The model agrees when 10 m's meter reads as the loop's x 14.1 assumes: step 25 settles near 20 W */
        pe = fmpl_run(1, 25, -1, 480.0f / 34.0f, &pm, &w);
        CHECK(w >= 16.0f && w <= 24.0f, "fm-10m: step 25, 10 m, meter as today: %.2f W, within the loop's 20 %%", w);
        pe = fmpl_run(1, 25, 7, 23.0f, &pm, &w);
        CHECK(pe > 50u, "fm-10m: meter 23x low, step 25 still climbs: P %u", pe);
        CHECK(txc_fmpl_next(100, 1, 1.0f, 1) == TXC_FMPL_FLOOR && txc_fmpl_next(100, 1, 0.01f, 1) == TXC_FMPL_FLOOR
              && txc_fmpl_next(60, 25, 0.01f, 1) == 61u && txc_fmpl_next(10, 1, 0.01f, 1) == TXC_FMPL_FLOOR
              && txc_fmpl_next(40, 10, 0.3f, 1) == 40u && txc_fmpl_next(39, 10, 0.3f, 1) == 40u
              && txc_fmpl_next(30, 10, 0.3f, 1) == 31u && txc_fmpl_next(30, 10, 0.0f / 0.0f, 1) == 30u
              && txc_fmpl_next(30, 10, 0.3f, 0) == 30u && txc_fmpl_next(30, 0, 0.3f, 1) == TXC_FMPL_FLOOR,
              "fm-10m: step lowered while keyed drops to the cap; no carrier rises to the cap only; NaN or stale holds");
        /* fm-10m fix round (PR #36 review, point 1): the cap is the step in effect's, the lower of the two */
        CHECK(txc_fmpl_held(60, 25, 1, 0.01f, 1) == TXC_FMPL_FLOOR && txc_fmpl_held(60, 1, 25, 0.01f, 1) == TXC_FMPL_FLOOR
              && txc_fmpl_held(30, 25, 10, 0.01f, 1) == 31u && txc_fmpl_held(40, 25, 10, 0.01f, 1) == 40u
              && txc_fmpl_held(60, 25, 25, 0.01f, 1) == txc_fmpl_next(60, 25, 0.01f, 1)
              && txc_fmpl_held(60, 25, 0, 0.01f, 1) == TXC_FMPL_FLOOR,
              "fm-10m: held under the step in effect's cap");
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
        CHECK(txc_refused(&in) == TXC_NK_IQ, "not known: translated FM below 28 MHz refused");
        in = base(14200000u, TXC_CW);
        in.iq_path = TXC_IQ_NK;
        CHECK(txc_refused(&in) == TXC_NK_IQ, "CW: the carrier's place not known (baseband at the sidetone)");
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
        txc_in_t in = base(145000000u, TXC_FM);  /* FM from 28 MHz: no IF, no IF refusal */
        in.tx_if_hz = 0;
        CHECK(txc_refused(&in) != TXC_NK_IF, "FM from 28 MHz: the IF not needed");
        in = base(21400000u, TXC_FM);            /* V3.7.7: FM below 28 MHz needs the IF */
        in.tx_if_hz = 0;
        CHECK(txc_refused(&in) == TXC_NK_IF, "FM 21.4: the IF needed");
        CHECK(txc_if_ok(45000000u) && txc_if_ok(200000000u) && !txc_if_ok(44999999u) && !txc_if_ok(200000001u), "IF range");
    }
    /* txc-cw-tone: the CW offset, 0x080454a8(1): SHIFT modes 6-8 only, + sidetone (750 in tune), negated in CW-L */
    {
        txc_in_t in = base(14200000u, TXC_CW);
        in.cw_sidetone_hz = 600;
        for (uint8_t m = 0; m <= 5; m++)
        {
            in.cw_offset_mode = m;
            in.cw_lsb = m & 1u;
            CHECK(txc_cw_offset(&in) == 0, "CW mode %u: no offset", m);
            in.cw_lsb ^= 1u;   /* sideband-free round 5: either side, the carrier stays at the dial */
            CHECK(txc_cw_offset(&in) == 0, "CW mode %u, other side: no offset", m);
        }
        /* cw-fix: the owner's yes (17 Dec 2026): the carrier on the dial in the shift modes 6-8 too, no BK4819 offset */
        for (uint8_t m = 6; m <= 9; m++)
        {
            for (unsigned v = 0; v < 8; v++)
            {
                in.cw_offset_mode = m; in.cw_lsb = v & 1u; in.tune = (v >> 1) & 1u;
                in.iq_path = (v & 4u) ? TXC_IQ_MIRROR : TXC_IQ_PLAIN;
                CHECK(txc_cw_offset(&in) == 0, "CW mode %u (%u): no offset (%d)", m, v, (int)txc_cw_offset(&in));
            }
        }
        in.iq_path = TXC_IQ_PLAIN; in.tune = 0;
        in.cw_offset_mode = 6; in.mode = TXC_SSB;
        CHECK(txc_cw_offset(&in) == 0, "USB: no CW offset");
        /* key-ups: BK4819 at dial + IF + offset, Si5351 with no offset, the HF tail */
        const want_t t0[] = HF_TAIL(59200000u, 2), tu[] = HF_TAIL(59200000u, 2), tl[] = HF_TAIL(59200000u, 2);
        in = base(14200000u, TXC_CW);
        in.cw_sidetone_hz = 600;
        key_if("CW 14.2 mode 0", &in, 59200000u, t0, sizeof t0 / sizeof t0[0]);
        in.cw_offset_mode = 6;
        key_if("CW-U 14.2 shift", &in, 59200000u, tu, sizeof tu / sizeof tu[0]);
        in.cw_offset_mode = 7; in.cw_lsb = 1;
        key_if("CW-L 14.2 shift", &in, 59200000u, tl, sizeof tl / sizeof tl[0]);
        in = base(7030000u, TXC_CW);
        in.cw_offset_mode = 8; in.cw_lsb = 1; in.tune = 1; in.cw_sidetone_hz = 600;
        const want_t t7[] = HF_TAIL(52030000u, 2);
        key_if("CW-L 7.03 shift, tune", &in, 52030000u, t7, sizeof t7 / sizeof t7[0]);
        txc_seq_t s;
        in.cw_lsb = 0;
        CHECK(txc_retune(&in, &s) == TXC_MAY && s.op[s.si.n + 1u].a == 0x38 && s.op[s.si.n + 1u].v == LO(52030000u), "CW retune: on the dial");
    }
    /* cw-fix (docs/reports/cw-pitch.md, cw-fix.md): the carrier on the dial in every CW offset mode, 0-8 (the owner's
     * yes, 17 Dec 2026), at pitches 400, 750 and 1500 Hz, either side, tune or not, plain or mirrored exciter, each
     * translate mode: CW's baseband carrier at -translate (FM's place), CLK2's offset by txc_si_offset as FM's, and the
     * exciter model of txcarrier.h (IF = CLK2/4 + q x baseband, RF = BK4819 - IF) */
    {
        static const uint16_t pitch[3] = { 400, 750, 1500 };
        static const int32_t tr[5] = { 0, 6000, -6000, 12000, -12000 };   /* AudioDriver_GetTranslateFreq, iq modes 0-4 */
        int off = 0, n = 0;
        int keyed_wrong = 0;
        for (int32_t m = 0; m <= 4; m++)
            for (unsigned p = 0; p < 3; p++)
                for (uint8_t om = 0; om <= 8; om++)
                    for (unsigned v = 0; v < 8; v++, n++)
                    {
                        txc_in_t in = base(7030000u, TXC_CW);
                        in.cw_sidetone_hz = pitch[p]; in.cw_offset_mode = om;
                        in.cw_lsb = v & 1u; in.tune = (v >> 1) & 1u;
                        in.iq_path = (v & 4u) ? TXC_IQ_MIRROR : TXC_IQ_PLAIN;
                        in.si_offset_hz = (int32_t)txc_si_offset(m, TXC_CW, 0, in.iq_path);
                        /* fix-130-3: translation off (mode 0) never keys CW; modes 1-4 may */
                        if ((txc_refused(&in) == TXC_MAY && !txc_cw_untranslated(&in)) != (m != 0)) { keyed_wrong++; continue; }
                        if (m == 0) continue;
                        const int64_t q = in.iq_path == TXC_IQ_MIRROR ? -1 : 1;
                        const int64_t si = txc_si_offset(m, TXC_CW, 0, in.iq_path);
                        const int64_t rf = (int64_t)txc_bk_hz(&in) - ((int64_t)in.tx_if_hz + si + q * -tr[m]);
                        if (rf != (int64_t)in.dial_hz && off++ < 3)
                        {
                            printf("  iq mode %d, pitch %u, offset mode %u, lsb %u tune %u %s: carrier %lld Hz from the dial\n",
                                   (int)m, pitch[p], om, in.cw_lsb, in.tune, q < 0 ? "mirrored" : "plain",
                                   (long long)(rf - (int64_t)in.dial_hz));
                        }
                    }
        CHECK(off == 0, "CW: the carrier off the dial in %d of %d cases (offset modes 0-8)", off, n);
        CHECK(keyed_wrong == 0, "CW: translation off keyed, or on refused, in %d of %d cases", keyed_wrong, n);
        /* fix-130-3 (Aram's review r3): 200 Hz inside 40 m's lower edge, CW-L at a 1500 Hz pitch, the case where an
         * untranslated carrier a pitch below the dial left the band: translation off refuses, every on mode puts it on the dial */
        for (int32_t m = 0; m <= 4; m++)
        {
            txc_in_t in = base(7000200u, TXC_CW);
            in.cw_sidetone_hz = 1500; in.cw_lsb = 1; in.iq_path = TXC_IQ_PLAIN;
            in.si_offset_hz = (int32_t)txc_si_offset(m, TXC_CW, 0, in.iq_path);
            const int64_t rf = (int64_t)txc_bk_hz(&in) - ((int64_t)in.tx_if_hz + in.si_offset_hz + -tr[m]);
            CHECK(m == 0 ? txc_cw_untranslated(&in) : (!txc_cw_untranslated(&in) && txc_refused(&in) == TXC_MAY && rf == 7000200),
                  "CW at 7.000200 MHz, iq mode %d: %s", (int)m, m == 0 ? "refused" : "the carrier on the dial, in the band");
        }
    }
    /* fix-130-1 (Aram's review of #130, point 1): in every offset mode 0-8, either side, pitches 400, 750 and 1500 Hz,
     * tune or not, plain or mirrored exciter, each translate mode, three frequencies agree: the station heard at the
     * pitch (the receiver at the dial + txc_cw_rx_offset; UHSDR's CW-U hears the receiver + the pitch, CW-L the
     * receiver - the pitch), the carrier (the exciter model above) and the frequency shown (dial + txc_cw_shown_offset).
     * UHSDR's own rules (receiver shifted in modes 6-8 only, the pitch shown in modes 3-5) are checked as the bug. */
    {
        static const uint16_t pitch[3] = { 400, 750, 1500 };
        static const int32_t tr[5] = { 0, 6000, -6000, 12000, -12000 };
        int bad = 0, n = 0, uhsdr_rx = 0, uhsdr_shown = 0;
        int keyed_wrong = 0;
        for (int32_t m = 0; m <= 4; m++)
            for (unsigned p = 0; p < 3; p++)
                for (uint8_t om = 0; om <= 8; om++)
                    for (unsigned v = 0; v < 8; v++, n++)
                    {
                        txc_in_t in = base(7030000u, TXC_CW);
                        in.cw_sidetone_hz = pitch[p]; in.cw_offset_mode = om;
                        in.cw_lsb = v & 1u; in.tune = (v >> 1) & 1u;
                        in.iq_path = (v & 4u) ? TXC_IQ_MIRROR : TXC_IQ_PLAIN;
                        in.si_offset_hz = (int32_t)txc_si_offset(m, TXC_CW, 0, in.iq_path);
                        /* fix-130-3: translation off (mode 0) never keys CW; modes 1-4 may */
                        if ((txc_refused(&in) == TXC_MAY && !txc_cw_untranslated(&in)) != (m != 0)) { keyed_wrong++; continue; }
                        if (m == 0) continue;
                        const int64_t q = in.iq_path == TXC_IQ_MIRROR ? -1 : 1, d = in.dial_hz;
                        const int64_t heard_side = in.cw_lsb ? -(int64_t)pitch[p] : (int64_t)pitch[p];
                        const int64_t si = txc_si_offset(m, TXC_CW, 0, in.iq_path);
                        const int64_t carrier = (int64_t)txc_bk_hz(&in) - ((int64_t)in.tx_if_hz + si + q * -tr[m]);
                        const int64_t heard = d + txc_cw_rx_offset(om, in.cw_lsb, pitch[p]) + heard_side;
                        const int64_t shown = d + txc_cw_shown_offset(om, in.cw_lsb, pitch[p]);
                        if ((heard != carrier || shown != carrier) && bad++ < 3)
                        {
                            printf("  iq mode %d, pitch %u, offset mode %u, lsb %u tune %u: heard %lld, carrier %lld, shown %lld\n",
                                   (int)m, pitch[p], om, in.cw_lsb, in.tune, (long long)heard, (long long)carrier, (long long)shown);
                        }
                        /* UHSDR's GetCWDialOffset and ui_driver.c's display offset, before this fix */
                        const int64_t u_rx = om >= 6 ? -heard_side : 0, u_shown = om >= 3 && om <= 5 ? heard_side : 0;
                        uhsdr_rx += d + u_rx + heard_side != carrier;
                        uhsdr_shown += d + u_shown != carrier;
                    }
        CHECK(bad == 0, "CW: heard, carrier and shown apart in %d of %d cases (offset modes 0-8)", bad, n);
        CHECK(keyed_wrong == 0, "CW: translation off keyed, or on refused, in %d of %d cases (agreement)", keyed_wrong, n);
        n = n * 4 / 5;   /* the UHSDR counts below are over the translated modes 1-4 only */
        CHECK(uhsdr_rx == n * 6 / 9 && uhsdr_shown == n * 3 / 9,
              "CW: UHSDR's rules put the heard station off the carrier in %d (modes 0-5) and the screen in %d (modes 3-5)",
              uhsdr_rx, uhsdr_shown);
    }
    /* cw-fix: the transmitted tone's level at pitches 400, 750 and 1500 Hz, CW-U and CW-L: the CW generator's I/Q
     * (a 5 ms raised-cosine rise and fall on the sidetone DDS) through txc_cw_envelope, read at 0 Hz, the frequency
     * FreqShift moves to the translate offset for every pitch: the same level each time, the generator's own */
    {
        enum { N = 4800, B = 32 };   /* 100 ms at 48 kHz, in the TX processor's 32-sample blocks */
        static float bi[N], bq[N];
        static const uint16_t pitch[3] = { 400, 750, 1500 };
        const double a = 0.7, r = 240.0, M_PI = 3.14159265358979323846;
        double want = 0;
        for (unsigned k = 0; k < N; k++)
        {
            want += a * (k < r ? 0.5 - 0.5 * cos(M_PI * k / r) : k >= N - r ? 0.5 - 0.5 * cos(M_PI * (N - k) / r) : 1.0);
        }
        for (unsigned side = 0; side < 2; side++)
            for (unsigned p = 0; p < 3; p++)
            {
                for (unsigned k = 0; k < N; k++)
                {
                    const double e = a * (k < r ? 0.5 - 0.5 * cos(M_PI * k / r) : k >= N - r ? 0.5 - 0.5 * cos(M_PI * (N - k) / r) : 1.0);
                    const double ph = 2.0 * M_PI * pitch[p] * k / 48000.0;
                    bi[k] = (float)(e * (side ? sin(ph) : cos(ph)));   /* CW-L: TxProcessor_CW swaps I and Q */
                    bq[k] = (float)(e * (side ? cos(ph) : sin(ph)));
                }
                for (unsigned k = 0; k < N; k += B)
                {
                    txc_cw_envelope(&bi[k], &bq[k], B);
                }
                double si = 0, sq = 0;
                for (unsigned k = 0; k < N; k++)
                {
                    si += bi[k]; sq += bq[k];
                }
                const double db = 10.0 * log10((si * si + sq * sq) / (want * want) + 1e-30);
                CHECK(fabs(db) < 0.01, "CW-%c pitch %u Hz: level at the carrier %.3f dB from the generator's (within 0.01 dB)",
                      side ? 'L' : 'U', pitch[p], db);
            }
    }
    /* txc-cw-tone: the tone words, floor(t x 2.064888) in 0.1 Hz, for every tone of the stock's table */
    {
        static const uint16_t dhz[55] = { 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035,
            1072, 1109, 1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1514, 1567, 1598, 1622, 1655, 1679,
            1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2138, 2181, 2213, 2257,
            2291, 2336, 2371, 2418, 2455, 2503, 2541 };
        static const uint16_t word[55] = { 1383, 1430, 1484, 1536, 1589, 1645, 1703, 1763, 1827, 1889, 1957, 2011,
            2064, 2137, 2213, 2289, 2370, 2453, 2539, 2628, 2721, 2818, 2917, 3018, 3097, 3126, 3235, 3299, 3349,
            3417, 3466, 3537, 3588, 3661, 3714, 3789, 3844, 3921, 3981, 4059, 4119, 4202, 4263, 4350, 4414, 4503,
            4569, 4660, 4730, 4823, 4895, 4992, 5069, 5168, 5246 };
        for (unsigned i = 0; i < 55u; i++)
        {
            CHECK(txc_tone_word(dhz[i]) == word[i], "tone %u.%u Hz: word %d, want %u", dhz[i] / 10u, dhz[i] % 10u,
                  (int)txc_tone_word(dhz[i]), word[i]);
        }
        CHECK(txc_tone_word(0) == -1 && txc_tone_word(669) == -1 && txc_tone_word(2542) == -1, "outside the table");
    }
    return fails != 0;
}
/* steps-30-fix: the FM hold's bound is the steps table's bound, not a PMR-171 number */
#include "eepromcal.h"
_Static_assert(TXC_FMPL_TOP == EEPROMCAL_STEPS_TOP, "TXC_FMPL_TOP is EEPROMCAL_STEPS_TOP");
