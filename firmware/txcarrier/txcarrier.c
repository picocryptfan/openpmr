/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's TX frequency set and its undo (txcarrier.h). */
#include <stddef.h>
#include "txcarrier.h"
#include <math.h>
#include "bk4819.h"
#include "vu_bench.h"

static void op(txc_seq_t *s, uint8_t kind, uint8_t a, uint8_t b, uint8_t n, uint16_t v)
{
    if (s->n < TXC_MAX_OPS)
    {
        s->op[s->n].kind = kind;
        s->op[s->n].a = a;
        s->op[s->n].b = b;
        s->op[s->n].n = n;
        s->op[s->n].v = v;
        s->n++;
    }
}

static void bk(txc_seq_t *s, uint8_t reg, uint16_t v)
{
    op(s, TXC_OP_BK, reg, 0, 0, v);
}

int txc_vu_narrow(const txc_in_t *in)
{
    return in->mode == TXC_FM && !in->fm_5k && !in->dsp_sound;
}

int txc_fm_hi(const txc_in_t *in)
{
    return in->vu_path != TXC_VU_IF && txc_vu_narrow(in) && in->dial_hz >= (in->fm_hi_hz ? in->fm_hi_hz : TXC_FM_HI_HZ);
}

static uint8_t fmpl_step_held(uint8_t step)   /* steps-30: 26-30 as 25 */
{
    return step > TXC_FMPL_STEPS && step <= TXC_FMPL_TOP ? (uint8_t)TXC_FMPL_STEPS : step;
}

float txc_fmpl_target_w(uint8_t step)
{
    step = fmpl_step_held(step);
    return step >= 1u && step <= TXC_FMPL_STEPS ? (float)step * 20.0f / (float)TXC_FMPL_STEPS : 0.0f;
}

float txc_fmpl_meas_w(float fwd_w)
{
    return fwd_w * 16.0f * 30.0f / 34.0f;      /* 0x080488a0 x 16, 0x080488b6 x 30, / 34.0f (0x08048bb0) */
}

uint16_t txc_fmpl_step(uint16_t p, uint8_t step, float fwd_w, int fresh)
{
    return txc_fmpl_step_w(p, txc_fmpl_target_w(step), fwd_w, fresh);
}

uint16_t txc_fmpl_step_w(uint16_t p, float t, float fwd_w, int fresh)
{
    if (p > 100u)
    {
        p = 100u;                              /* 0x0804d6d2(P, 0, 100) */
    }
    if (!fresh || fwd_w != fwd_w)
    {
        return p;                              /* ours: missing or stale, hold */
    }
    if (t != t)
    {
        t = 0.0f;                              /* pwr-watts: no target, lowered as over */
    }
    const float m = txc_fmpl_meas_w(fwd_w);
    const int over = t <= 0.0f || m >= t;      /* no target: lowered as over (ours) */
    if (t > 0.0f)
    {
        const float rel = (m > t ? m - t : t - m) / t;
        if (m <= 0.1f || rel <= 0.1f)
        {
            return p;                          /* 0x08048764-0x08048788 */
        }
        if (rel <= 0.2f)
        {
            return p;                          /* 0x08048a7c, 0x08048b24: the step's own test */
        }
    }
    const uint16_t d = m > 5.0f ? 2u : 1u;    /* 0x08048a52, 0x08048b02 */
    if (!over)
    {
        return p > 99u ? 100u : (uint16_t)(p + d);   /* 0x08048a46, 0x08048a86, 0x08048acc; then the clamp */
    }
    if (p <= TXC_FMPL_FLOOR)
    {
        return p;                              /* ours: never raised here (the stock's sets 10) */
    }
    return p > TXC_FMPL_FLOOR + d ? (uint16_t)(p - d) : (uint16_t)TXC_FMPL_FLOOR;   /* 0x08048b34, 0x08048b40 */
}

uint16_t txc_fmpl_cap(uint8_t step)
{
    step = fmpl_step_held(step);
    if (step < 1u || step > TXC_FMPL_STEPS)
    {
        return TXC_FMPL_FLOOR;
    }
    const uint16_t c = (uint16_t)(100u * step / TXC_FMPL_STEPS);
    return c > TXC_FMPL_FLOOR ? c : (uint16_t)TXC_FMPL_FLOOR;
}

uint16_t txc_fmpl_held(uint16_t p, uint8_t step_set, uint8_t step_now, float fwd_w, int fresh)
{
    const uint16_t q = txc_fmpl_step(p, step_set, fwd_w, fresh);
    const uint16_t cap = txc_fmpl_cap(step_now < step_set ? step_now : step_set);
    return q > cap ? cap : q;
}

uint16_t txc_fmpl_held_w(uint16_t p, float target_w, uint8_t cap_step, float fwd_w, int fresh)
{
    const uint16_t q = txc_fmpl_step_w(p, target_w, fwd_w, fresh);
    const uint16_t cap = txc_fmpl_cap(cap_step);
    return q > cap ? cap : q;
}

float txc_fmpl_reading(float fwd_w, float fit_w, int fit)
{
    if (!fit || !(fit_w >= 0.0f))
    {
        return fwd_w;
    }
    return fit_w / txc_fmpl_meas_w(1.0f);
}

uint16_t txc_fmpl_seen(uint16_t was, uint16_t next, float fwd_w)
{
    return next > was && !(fwd_w >= TXC_FMPL_SEEN_W) ? was : next;
}

uint16_t txc_fmpl_next(uint16_t p, uint8_t step, float fwd_w, int fresh)
{
    return txc_fmpl_held(p, step, step, fwd_w, fresh);
}

/* vu-2m-drive: 2 m's drive curve by the IF path, in FM at 146.520 (vu_bench.h) */
static const txc_vuc_t vu_2m_curve[] = { VU2M_DRIVE };
/* The row's ready, start, last factor, ends and curve.  The top gives 4.2 W by the curve (3.9 W at the weak end, where the last
 * factor read is the bound), 1.6 dB under the 6 W cap, and nothing aims over 3.5 W (TXC_VUF_AIM_W).
 * TXC_VU_2M_READY stays 0, so 2 m is refused (57), until the bench has read what a step does to the forward reading, sound
 * from the computer, and reflected's counts a watt (docs/reports/vu-2m-drive.md) */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#define TXC_VU_2M_READY 1u     /* the bench-only image (firmware/vubench): its glue refuses what vubench.h does not open */
#define TXC_VU_70_IF_READY 1u
#define TXC_VU_70_CHIP_READY 1u
#endif
#ifndef TXC_VU_2M_READY
#define TXC_VU_2M_READY ((PMR171_VU_OPEN & VU_2M_SB) ? 1u : 0u)
#endif
#define TXC_VU_2M_IF TXC_VU_2M_READY, VU2M_F_START, VU2M_F_LAST, VU2M_LO_G, VU2M_HI_G, vu_2m_curve, sizeof vu_2m_curve / sizeof vu_2m_curve[0]
/* 2 m by the BK4819's own FM gave nothing or 8.9 W and up by its gain steps, all read at one level, the unit's own there, 0.  Nobody has read
 * levels 1 to 7 there (row 11a's seven key-ups were one: the bench image held them to 0), so whether they set the power isn't known.  Until
 * they are read 2 m keys by the IF path.
 * 70 cm's image by the IF path is 22-24 dB down, the stock's too, so narrow FM there keeps the BK4819's own.
 * vu-70-side: the rest of 70 cm by the IF path, its three curves each up to the next one's frequency (vu_bench.h).  TXC_VU_70_IF_READY
 * stays 0 until the bench has read its stray lines against the stock's and reflected's counts a watt: with it 0 these rows are as if
 * they weren't here (docs/reports/vu-70-side.md).  Room for 2 m's narrow FM by the chip: a TXC_VU_NARROW row of its own.
 * vu-last-mends: under VU70_HZ_CHIP the BK4819's lowest level is over the band's top, so narrow FM goes by the IF path there too, by a
 * row of its own; with TXC_VU_70_IF_READY 0 no sound has a ready row there, and that end of the band is refused (57) */
#ifndef TXC_VU_70_IF_READY
#define TXC_VU_70_IF_READY ((PMR171_VU_OPEN & VU_70_SB) ? 1u : 0u)
#endif
/* vu-open: and the BK4819's own row there, by its own step: with it 0 narrow FM is refused too (57), whatever the confirm switch says */
#ifndef TXC_VU_70_CHIP_READY
#define TXC_VU_70_CHIP_READY ((PMR171_VU_OPEN & VU_70_FM) ? 1u : 0u)
#endif
/* vu-open: an open step with a number nobody has read, one that can't be right, or a stray signal over the stock's stops the build, here */
#define VU_READ(bit, name, was, row, as_is) _Static_assert(!(PMR171_VU_OPEN & (bit)) || (as_is) || (name) != (was), #name " still waits on the bench: " row);
VU_WAITS(VU_READ)
#undef VU_READ
#define VU_PAIR(bit, rev, fwd, least) \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || ((rev) >= 0.7f * (fwd) && (rev) <= 1.35f * (fwd)), #rev " is out of reason beside " #fwd); \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || (least) * (rev) >= 9.0f * 7.0f, #least " is too low to show SWR 2"); \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || (least) < 4.0f, #least ": no room under the 6 W stop");
VU_PAIRS(VU_PAIR)
#undef VU_PAIR
_Static_assert(VU70_HZ_CHIP > VU70_HZ_A && VU70_HZ_CHIP < VU70_HZ_B, "VU70_HZ_CHIP is out of reason: 430 to 446 MHz");
_Static_assert(!(PMR171_VU_OPEN & VU_70_FM) || VU70_EDGE_W * 1.23f < TXC_VU_CAP_W, "VU70_EDGE_W is too high: VU70_HZ_CHIP has to go up");
_Static_assert(!(PMR171_VU_OPEN & VU_70_FM) || VU70_EDGE_HZ == VU70_HZ_CHIP, "VU70_EDGE_W was read at another frequency than VU70_HZ_CHIP: read it again");
_Static_assert(VU2M_SETTLE >= 100u && VU2M_SETTLE <= 1000u, "VU2M_SETTLE is out of reason: 100 to 1000 ms");
_Static_assert(VU70_SETTLE >= 100u && VU70_SETTLE <= 1000u, "VU70_SETTLE is out of reason: 100 to 1000 ms");
uint32_t txc_vuf_settle_ms(uint32_t hz) { return hz >= VU70_HZ_A ? VU70_SETTLE : VU2M_SETTLE; }
#define VU_STRAY(bit, ours, watts, stock, row) \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || ((ours) > VU_NOT_READ && (stock) > VU_NOT_READ), #ours " beside " #stock " is not read: " row); \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || (ours) <= (stock), #ours " is over " #stock ": " row); \
    _Static_assert(!(PMR171_VU_OPEN & (bit)) || (ours) >= (stock) - 20.0f, #ours " is over 20 dB under " #stock ", the 40 dB left out or dBc? " row); \
    _Static_assert(!(PMR171_VU_OPEN & (bit) & VU_70_FM) || (watts) >= VU70_CHIP_LEAST_W, #ours " was read under the least watts of narrow FM: " row);
VU_STRAYS(VU_STRAY)
#undef VU_STRAY
#define VU_AIM_2M(bit, ours, watts, stock, row) + ((bit) == VU_2M_SB && (watts) >= TXC_VUF_AIM_W)
#define VU_AIM_70(bit, ours, watts, stock, row) + ((bit) == VU_70_SB && (watts) >= TXC_VUF_AIM_W)
_Static_assert(0 VU_STRAYS(VU_AIM_2M) > 0, "2 m in sideband has no stray signal at the watts it aims at");
_Static_assert(0 VU_STRAYS(VU_AIM_70) > 0, "70 cm in sideband has no stray signal at the watts it aims at");
#undef VU_AIM_2M
#undef VU_AIM_70
static const txc_vuc_t vu_70_a[] = { VU70_DRIVE_A }, vu_70_b[] = { VU70_DRIVE_B }, vu_70_c[] = { VU70_DRIVE_C };
#define VU70_IF(what, lo, hi, start, last, c) { 6u, 2u, TXC_VU_70, what, lo, hi, VU70_LEAST_W, TXC_VU_IF, TXC_VU_70_IF_READY, start, last, 1.0f, 1.0f, c, sizeof c / sizeof c[0] }
static const txc_vu_t vu_bands[] = {            /* the least watts: 1.8 and 3.0 W worked out, with reflected's counts a watt as forward's */
    { 6u, 2u, TXC_VU_2M, TXC_VU_ALL, 144000000u, 148000000u, VU2M_LEAST_W, TXC_VU_IF, TXC_VU_2M_IF },     /* 6: the PMR-171 (TXSW_PMR171) */
    { 6u, 2u, TXC_VU_70, TXC_VU_NARROW, VU70_HZ_CHIP, VU70_HZ_END, VU70_CHIP_LEAST_W, TXC_VU_CHIP, TXC_VU_70_CHIP_READY, 0.0f, 0.0f, 0.0f, 0.0f, NULL, 0u },
    VU70_IF(TXC_VU_NARROW, VU70_HZ_A, VU70_HZ_CHIP - 1u, VU70_START_A, VU70_LAST_A, vu_70_a),
    VU70_IF(TXC_VU_REST, VU70_HZ_A, VU70_HZ_B - 1u, VU70_START_A, VU70_LAST_A, vu_70_a),
    VU70_IF(TXC_VU_REST, VU70_HZ_B, VU70_HZ_C - 1u, VU70_START_B, VU70_LAST_B, vu_70_b),
    VU70_IF(TXC_VU_REST, VU70_HZ_C, VU70_HZ_END, VU70_START_C, VU70_LAST_C, vu_70_c),
};

const txc_vu_t *txc_vu_row(uint8_t model, uint8_t variant, uint32_t hz, int narrow)
{
    const txc_vu_t *first = NULL;
    for (size_t i = 0; i < sizeof vu_bands / sizeof vu_bands[0]; i++) {
        const txc_vu_t *b = &vu_bands[i];
        if (b->model != model || b->variant != variant || hz < b->lo_hz || hz > b->hi_hz)
            continue;
        if ((b->what & (narrow ? TXC_VU_NARROW : TXC_VU_REST)) != 0u && b->ready != 0u)
            return b;
        if (first == NULL)
            first = b;
    }
    return first;
}

const txc_vu_t *txc_vu_band(uint8_t model, uint8_t variant, uint32_t hz)
{
    return txc_vu_row(model, variant, hz, 1);
}

static float db(float x) { return 10.0f * log10f(x); }

/* the curve's dB of watts a dB of factor in the stretch that ends at row i, 1 to n - 1; past the end 1, as the factor's square */
static float vuc_seg(const txc_vu_t *b, unsigned i)
{
    return i < b->n ? db(b->curve[i].w / b->curve[i - 1u].w) / (2.0f * db(b->curve[i].f / b->curve[i - 1u].f)) : 1.0f;
}

/* the stretch f, or w, lies in; at a row the one under it, the steeper */
static unsigned vuc_at_f(const txc_vu_t *b, float f)
{
    unsigned i = 1u;
    while (i < b->n && f > b->curve[i].f)
        i++;
    return i;
}

static unsigned vuc_at_w(const txc_vu_t *b, float w)
{
    unsigned i = 1u;
    while (i < b->n && w > b->curve[i].w)
        i++;
    return i;
}

float txc_vuc_w(const txc_vu_t *b, float f)
{
    if (!(f > 0.0f))
        return 0.0f;
    const unsigned i = vuc_at_f(b, f);
    return b->curve[i - 1u].w * powf(f / b->curve[i - 1u].f, 2.0f * vuc_seg(b, i));
}

float txc_vuc_f(const txc_vu_t *b, float w)
{
    if (!(w > 0.0f))
        return 0.0f;
    const unsigned i = vuc_at_w(b, w);
    return b->curve[i - 1u].f * powf(w / b->curve[i - 1u].w, 0.5f / vuc_seg(b, i));
}

float txc_vuf_gain(const txc_vu_t *b, uint32_t hz)
{
    const float x = hz <= b->lo_hz ? 0.0f : hz >= b->hi_hz ? 1.0f : (float)(hz - b->lo_hz) / (float)(b->hi_hz - b->lo_hz);
    return b->lo_g * powf(b->hi_g / b->lo_g, x);
}

float txc_vuf_top(const txc_vu_t *b, uint32_t hz)
{
    const float f = txc_vuc_f(b, TXC_VUF_TOP_W / txc_vuf_gain(b, hz));
    return f < b->f_top ? f : b->f_top;
}

float txc_vuf_held_top(const txc_vu_t *b, uint32_t hz)
{
    const float w = 0.98f * TXC_VU_CAP_W / txc_vuf_gain(b, hz), top = txc_vuf_top(b, hz);
    const float more = txc_vuc_f(b, w / TXC_VUF_STRONG), less = txc_vuc_f(b, w) / sqrtf(TXC_VUF_STRONG);    /* more watts; less drive needed */
    const float f = more < less ? more : less;
    return f < top ? f : top;
}

float txc_vuf_blind(const txc_vu_t *b)
{
    const float f = txc_vuc_f(b, TXC_VU_SEEN_W / b->lo_g) * TXC_VUF_WEAK;
    return f < b->f_top ? f : b->f_top;
}

float txc_vuf_out(float f, float amp)
{
    return amp > 0.0f ? f * (TXC_VUF_AMP_FM / amp) : 0.0f;
}

static int vuf_row_ok(const txc_vu_t *b)
{
    if (b->curve == NULL || b->n < 2u || !(b->curve[0].f > 0.0f) || !(b->curve[0].w > 0.0f) || !(b->lo_g > 0.1f) || !(b->lo_g <= 1.0f)
        || !(b->hi_g >= 1.0f) || !(b->hi_g <= 2.0f))
        return 0;
    for (unsigned i = 1; i < b->n; i++)
        if (!(b->curve[i].f > b->curve[i - 1u].f) || !(b->curve[i].w > b->curve[i - 1u].w))
            return 0;
    return b->f_start >= b->curve[0].f && b->f_top > b->f_start && b->f_top <= b->curve[b->n - 1u].f && b->f_top <= TXC_VUF_MOST
           && txc_vuc_w(b, b->f_start) * b->hi_g < TXC_VU_SEEN_W && txc_vuf_top(b, b->hi_hz) > b->f_start;
}

int txc_vu_ready(const txc_vu_t *b)
{
    if (b == NULL || b->ready == 0u)
        return 0;
    return b->path == TXC_VU_CHIP || (b->path == TXC_VU_IF && vuf_row_ok(b));
}

uint8_t txc_vu_path(uint8_t model, uint8_t variant, uint32_t hz)
{
    const txc_vu_t *b = txc_vu_band(model, variant, hz);
    return b != NULL ? b->path : (uint8_t)TXC_VU_NONE;
}

float txc_vu_target_w(uint8_t step)
{
    step = fmpl_step_held(step);
    if (step < 1u || step > TXC_FMPL_STEPS)
        return 0.0f;
    return TXC_VU_LOW_W + (TXC_VU_TOP_W - TXC_VU_LOW_W) * (float)(step - 1u) / (float)(TXC_FMPL_STEPS - 1u);
}

/* vu-watts: each band's own top: 5 W on both until the 6 W limit goes up (question 196: 2 m 15 W, 70 cm 8 W, once the reflected side is
 * proven, set again from the readings at 12.0 to 15.0 V).  Over TXC_VU_TOP_W it does nothing: that, TXC_VUF_AIM_W, TXC_VUF_TOP_W and
 * TXC_VU_CAP_W go up with it */
static const struct { uint8_t model, variant, band; float w; } vu_tops[] = {
    { 6u, 2u, TXC_VU_2M, 5.0f },
    { 6u, 2u, TXC_VU_70, 5.0f },
};
/* The watts the BK4819's own narrow FM gave at each of its levels, read near one frequency; 0: not read yet */
static const struct { uint8_t model, variant, band; uint32_t hz; float w; } vu_chip_w[] = {
    { 6u, 2u, TXC_VU_70, 430010000u, 5.45f },   /* level 0; vu-bench row 12, 26 Dec 2026.  Over the top: no narrow FM by it there (VU70_HZ_CHIP) */
    { 6u, 2u, TXC_VU_70, 446000000u, 2.13f },   /* level 0, the same row */
    { 6u, 2u, TXC_VU_70, 446000000u, 3.86f },   /* level 1; docs/reports/vu-drive.md, as the next two */
    { 6u, 2u, TXC_VU_70, 446000000u, 5.7f },    /* level 2 */
    { 6u, 2u, TXC_VU_70, 446000000u, 6.9f },    /* level 3 */
    { 6u, 2u, TXC_VU_70, 449990000u, 1.45f },   /* level 0; row 12.  The levels over it aren't read */
    { 6u, 2u, TXC_VU_2M, 146520000u, 0.0f },    /* WAITS on vu-bench-10's row 30 (question 195: 9 to 11 W, or a way under it) */
};

/* reading i is b's, near hz, and of a level that holds the least */
static int vu_chip_near(size_t i, const txc_vu_t *b, uint32_t hz)
{
    return vu_chip_w[i].model == b->model && vu_chip_w[i].variant == b->variant && vu_chip_w[i].band == b->band
        && !txc_vu_far(vu_chip_w[i].hz, hz) && vu_chip_w[i].w >= b->least_w;
}

int txc_vu_known(const txc_vu_t *b, uint32_t hz)
{
    if (b == NULL || b->path != TXC_VU_CHIP)
        return b != NULL;
    for (size_t i = 0; i < sizeof vu_chip_w / sizeof vu_chip_w[0]; i++)
        if (vu_chip_near(i, b, hz))
            return 1;
    return 0;
}

float txc_vu_need_w(const txc_vu_t *b, uint32_t hz)
{
    float low = 0.0f;
    if (b == NULL)
        return 0.0f;
    for (size_t i = 0; b->path == TXC_VU_CHIP && i < sizeof vu_chip_w / sizeof vu_chip_w[0]; i++)
        if (vu_chip_near(i, b, hz) && (!(low > 0.0f) || vu_chip_w[i].w < low))
            low = vu_chip_w[i].w;
    return low > b->least_w ? low : b->least_w;
}

float txc_vu_top_w(const txc_vu_t *b)
{
    for (size_t i = 0; b != NULL && i < sizeof vu_tops / sizeof vu_tops[0]; i++)
        if (vu_tops[i].model == b->model && vu_tops[i].variant == b->variant && vu_tops[i].band == b->band)
            return vu_tops[i].w < TXC_VU_TOP_W ? vu_tops[i].w : TXC_VU_TOP_W;
    return 0.0f;
}

static uint16_t vu_dw(float w) { return (uint16_t)(w * 10.0f + 0.5f); }

/* the BK4819's: the lowest level at or over the least first, under the top or not, as a key-up settles there; then those up to the top.
 * The one next to dw on dir's side, 0 none */
static uint16_t vu_chip_stop(const txc_vu_t *b, uint32_t hz, uint16_t dw, int dir)
{
    const uint16_t top = vu_dw(txc_vu_top_w(b));
    uint16_t low = 0u, got = 0u;
    for (unsigned pass = 0; pass < 2u; pass++)
        for (size_t i = 0; i < sizeof vu_chip_w / sizeof vu_chip_w[0]; i++) {
            if (!vu_chip_near(i, b, hz))
                continue;
            const uint16_t s = vu_dw(vu_chip_w[i].w) < top ? vu_dw(vu_chip_w[i].w) : top;
            if (pass == 0u)
                low = low == 0u || s < low ? s : low;
            else if ((vu_dw(vu_chip_w[i].w) <= top || s == low) && (dir > 0 ? s > dw && (got == 0u || s < got) : s < dw && s > got))
                got = s;
        }
    return low != 0u ? got : (dir > 0 ? top > dw : top < dw) ? top : 0u;
}

uint16_t txc_vu_stop(const txc_vu_t *b, uint32_t hz, uint16_t dw, int dir)
{
    const float top = txc_vu_top_w(b);
    if (!(top > 0.0f) || dir == 0)
        return 0u;
    if (b->path == TXC_VU_CHIP)
        return vu_chip_stop(b, hz, dw, dir);
    if (!txc_vu_ready(b))
        return 0u;
    const uint16_t least = vu_dw(b->least_w), aim = (uint16_t)(txc_vuf_aim_w(b, hz, top, 0) * 10.0f + 0.01f), most = aim > least ? aim : least;
    const uint16_t by = dw > 100u || (dw == 100u && dir > 0) ? 10u : 5u;
    if (dir > 0)
        return dw >= most ? 0u : dw < least ? least : dw / by * by + by < most ? (uint16_t)(dw / by * by + by) : most;
    return dw <= least ? 0u : dw > most ? most : (dw - 1u) / by * by > least ? (uint16_t)((dw - 1u) / by * by) : least;
}

uint16_t txc_vu_fit(const txc_vu_t *b, uint32_t hz, uint16_t dw)
{
    const uint16_t least = txc_vu_stop(b, hz, 0u, 1), most = txc_vu_stop(b, hz, 0xFFFFu, -1);
    if (dw <= least || dw >= most)
        return dw <= least ? least : most;
    return b->path == TXC_VU_CHIP ? txc_vu_stop(b, hz, (uint16_t)(dw + 1u), -1) : dw;
}

float txc_vu_aim_w(float target_w, float least_w)
{
    if (!(target_w <= TXC_VU_TOP_W))                /* not a number too */
        target_w = TXC_VU_TOP_W;
    return target_w < least_w ? least_w : target_w;
}

void txc_vu_moved(txc_vu_loop_t *l)
{
    l->floor = l->stuck = l->n = 0u;
}

int txc_vu_far(uint32_t read_hz, uint32_t to_hz)
{
    return (to_hz > read_hz ? to_hz - read_hz : read_hz - to_hz) > TXC_VUF_NEAR_HZ;
}

void txc_vu_restart(txc_vu_loop_t *l)
{
    txc_vu_moved(l);
    l->level = 0u;
    if (!l->capped)
        l->top = l->own;        /* what was too much there says nothing here */
}

void txc_vu_start(txc_vu_loop_t *l, int own, float least_w)
{
    const uint8_t o = own >= 0 && own <= 7 ? (uint8_t)own : 0u;
    *l = (txc_vu_loop_t){ .level = 0u, .top = o, .own = o, .least_w = least_w };
}

uint8_t txc_vu_next(txc_vu_loop_t *l, float target_w, float fwd_w)
{
    target_w = txc_vu_aim_w(target_w, l->least_w);
    if (target_w > l->target_w && !l->capped)       /* the user asked for more: the way up is open again */
        l->top = l->own;
    l->target_w = target_w;
    const _Bool under = !(fwd_w >= l->least_w), seen = fwd_w >= TXC_VU_SEEN_W;     /* not a number: under, and not seen */
    /* vu-open: the next level would pass the band's top: stay, and it isn't too little */
    const _Bool held = VU70_HOLD != 0u && under && seen && !l->capped && l->level < l->own && fwd_w * TXC_VU_UP > TXC_VU_TOP_W;
    const _Bool more = under && seen && !l->capped && l->level < l->own && !held;
    l->stuck = !under || more || held ? 0u : l->stuck < TXC_VU_STUCK ? (uint8_t)(l->stuck + 1u) : l->stuck;
    if (l->stuck >= TXC_VU_STUCK)
        l->low = 1u;
    if (fwd_w >= TXC_VU_CAP_W) {
        l->capped = 1u;
        l->level = l->top = l->n = 0u;
    } else if (!seen) {
        l->n = 0u;
    } else if (more) {              /* under the least: the next level, whatever the step asks for; TXC_VU_UP keeps it under the cap */
        if (++l->n >= TXC_VU_SETTLE) {
            l->n = 0u;
            l->floor = ++l->level;
            if (l->top < l->level)
                l->top = l->level;
        }
    } else if (fwd_w > target_w * TXC_VU_DOWN) {
        l->n = 0u;
        if (l->level > l->floor)
            l->top = --l->level;                    /* no way back up to what was too much */
    } else if (l->level < l->top && fwd_w * TXC_VU_UP <= target_w) {
        if (++l->n >= TXC_VU_SETTLE) {
            l->n = 0u;
            l->level++;
        }
    } else
        l->n = 0u;
    return l->level;
}

float txc_vuf_aim_w(const txc_vu_t *b, uint32_t hz, float target_w, int held)
{
    const float a = txc_vu_aim_w(target_w, held ? 0.0f : b->least_w), t = txc_vuc_w(b, txc_vuf_top(b, hz)) * txc_vuf_gain(b, hz);
    float most = t < TXC_VUF_AIM_W ? t : TXC_VUF_AIM_W;
    if (!held && most < b->least_w)
        most = b->least_w;      /* vu-70-side: 449.990's top gave 2.6 W: a steady carrier still asks for the least, and ends (79) where the top doesn't give it */
    return a < most ? a : most;
}

/* what the factor is multiplied by to go from watts down to aim, by the curve; 1 at most */
static float vuf_down(const txc_vu_t *b, float aim_w, float from_w)
{
    return aim_w < from_w ? txc_vuc_f(b, aim_w) / txc_vuc_f(b, from_w) : 1.0f;
}

/* the most factor at hz for a key-up with a steady carrier, or held without one */
static float vuf_top(const txc_vu_t *b, uint32_t hz, int held)
{
    return held ? txc_vuf_held_top(b, hz) : txc_vuf_top(b, hz);
}

int txc_vuf_taught(const txc_vuf_was_t *was, uint32_t hz, uint32_t now_ms)
{
    const uint32_t off = hz > was->hz ? hz - was->hz : was->hz - hz;
    return was->f > 0.0f && was->w > 0.0f && (was->bad || off <= TXC_VUF_NEAR_HZ) && now_ms - was->ms <= TXC_VUF_KEEP_MS;
}

/* vu-70-side: a key-up cut on another stretch of the band left that row's start, or less: as much under this one's.  Else 1 */
static float vuf_start_by(const txc_vu_t *b, const txc_vuf_was_t *was)
{
    const txc_vu_t *o = was->bad ? txc_vu_row(b->model, b->variant, was->hz, 0) : NULL;
    return o != NULL && o->path == TXC_VU_IF && o->band == b->band && (o->lo_hz != b->lo_hz) ? b->f_start / o->f_start : 1.0f;
}

float txc_vuf_first(const txc_vu_t *b, const txc_vuf_was_t *was, uint32_t hz, uint32_t now_ms, float aim_w, int held)
{
    float f;
    if (txc_vuf_taught(was, hz, now_ms)) {
        f = was->f * vuf_start_by(b, was) * vuf_down(b, aim_w, was->w) / (held ? TXC_VU_DOWN : TXC_VUF_BACK);
    } else if (held) {
        /* the curve's factor for the aim at the band's strong end, less the margin; where the aim allows it, one that gives
         * TXC_VU_SEEN_W at the weak end too */
        f = txc_vuc_f(b, aim_w / b->hi_g) / TXC_VU_DOWN;
        const float least = txc_vuc_f(b, TXC_VU_SEEN_W / b->lo_g);
        if (f < least && aim_w >= TXC_VU_SEEN_W * b->hi_g / b->lo_g)
            f = least;
    } else {
        f = txc_vuc_f(b, 0.5f * aim_w / b->hi_g);     /* 3 dB under, and the meter does the rest */
    }
    if (!held && !(f > b->f_start))
        f = b->f_start;
    const float top = vuf_top(b, hz, held);
    return f < top ? f : top;
}

void txc_vuf_moved(txc_vuf_t *l, uint32_t hz)
{
    if (l->b != NULL) {
        l->hz = hz;
        l->top = vuf_top(l->b, hz, l->held);
        l->f = l->f < l->top ? l->f : l->top;
    }
    l->lo = l->hi = 0.0f;
    l->n = l->stuck = l->force = 0u;
}

void txc_vuf_restart(txc_vuf_t *l, float first)
{
    if (!l->held && first < l->f)
        l->f = first;
}

void txc_vuf_start(txc_vuf_t *l, const txc_vu_t *b, uint32_t hz, float f, float aim_w, int held)
{
    *l = (txc_vuf_t){ .b = b, .hz = hz, .aim_w = aim_w, .held = held != 0 };
    l->top = vuf_top(b, hz, held);
    l->f = f < l->top ? f : l->top;
}

/* The next factor up from f, or f: none.  Two results under the aim have been read there */
static float vuf_up(txc_vuf_t *l, float fwd_w, int seen)
{
    const txc_vu_t *b = l->b;
    float slope = vuc_seg(b, vuc_at_f(b, l->f)), d = TXC_VUF_STEP_DB;
    if (seen) {
        const float s = vuc_seg(b, vuc_at_w(b, fwd_w)), left = db(l->aim_w / fwd_w);
        slope = s > slope ? s : slope;
        d = left < d ? left : d;
    }
    d /= slope;
    if (seen) {     /* a radio as steep here as this one is where the meter starts to read stays a tenth under the cap */
        const float most = db(0.9f * TXC_VU_CAP_W / fwd_w) / vuc_seg(b, vuc_at_w(b, 0.5f * TXC_VU_SEEN_W));
        d = most < d ? most : d;
    }
    const float r = powf(10.0f, d / 20.0f);
    float f = l->f * (r > 1.005f ? r : 1.005f);
    if (l->hi > 0.0f) {
        if (l->hi <= l->f * TXC_VUF_GAP) {
            l->force = !(fwd_w >= b->least_w);
            f = l->force ? l->hi : l->f;
        } else if (f > sqrtf(l->f * l->hi))
            f = sqrtf(l->f * l->hi);
    }
    const float top = seen || l->top < txc_vuf_blind(b) ? l->top : txc_vuf_blind(b);
    return f < top ? f : top;
}

float txc_vuf_next(txc_vuf_t *l, float target_w, float fwd_w, float stop_w, int early)
{
    const txc_vu_t *b = l->b;
    const float aim = txc_vuf_aim_w(b, l->hz, target_w, l->held);
    if (aim < l->aim_w || aim > l->aim_w) {
        if (l->held && aim < l->aim_w) {
            l->f *= vuf_down(b, aim, l->aim_w); /* a step held down, or a lower power: at once; never back up in this key-up */
            l->wait = 2u;
        }
        l->aim_w = aim;
        txc_vuf_moved(l, l->hz);
    }
    const float is_w = early ? fwd_w / TXC_VUF_HIGH : fwd_w;
    const _Bool num = fwd_w >= 0.0f, seen = fwd_w >= TXC_VU_SEEN_W, over = is_w > aim * TXC_VU_DOWN;
    if (fwd_w >= TXC_VU_CAP_W || stop_w >= TXC_VU_CAP_W) {
        l->capped = 1u;
        l->f = 0.0f;
    }
    const _Bool blind = !l->held && !seen && l->f >= txc_vuf_blind(b);
    const _Bool end = l->capped || (!l->held && (!num || blind || (l->f >= l->top && !(fwd_w >= b->least_w))));
    if (!end)
        l->stuck = 0u;
    else if (l->stuck < TXC_VU_STUCK && (l->capped || !early))
        l->stuck++;
    if (l->stuck >= TXC_VU_STUCK) {
        l->low = l->capped = 1u;                /* no drive while the key-up ends */
        l->f = 0.0f;
    }
    if (l->capped || !num) {
        l->n = 0u;
    } else if (over) {
        l->n = 0u;
        if (l->wait == 2u) {
            l->wait = early ? 1u : 0u;
        } else if (l->held) {
            l->f *= vuf_down(b, aim, is_w);
            l->wait = 2u;
            l->cut = 1u;
        } else if (!l->force) {
            l->hi = l->f;
            l->f = l->lo > 0.0f && l->lo < l->f ? l->lo : l->f * vuf_down(b, aim, is_w);
            l->wait = 2u;
        }
    } else if (early) {
        l->n = 0u;
        l->wait = 1u;
    } else if (l->held || l->wait != 0u) {
        l->n = l->wait != 0u;                   /* the first of the two for a step up */
        l->wait = 0u;
    } else {
        l->force = 0u;
        l->lo = l->f;
        if (l->hi <= l->f)
            l->hi = 0.0f;
        if (fwd_w >= b->least_w && fwd_w * TXC_VU_DOWN >= aim) {
            l->n = 0u;
        } else if (++l->n >= TXC_VU_SETTLE) {
            l->n = 0u;
            const float f = vuf_up(l, fwd_w, seen);
            if (f > l->f) {
                l->f = f;
                l->wait = 1u;
            }
        }
    }
    return l->f;
}

void txc_vul_add(txc_vul_t *u, const txc_vu_t *b, uint32_t hz, float f, float w)
{
    if (!(f >= b->f_start) || !(f <= b->f_top) || !(w >= TXC_VU_SEEN_W) || !(w < TXC_VU_CAP_W))
        return;
    const float fd = 2.0f * db(f / b->f_start), wd = db(w / txc_vuf_gain(b, hz));
    const unsigned k = (unsigned)(fd / TXC_VUL_DB);
    if (k >= TXC_VUL_N)
        return;
    if (u->b == NULL || u->b->curve != b->curve)    /* vu-open: by the curve: under 432 MHz narrow FM has a row of its own on the rest's */
        *u = (txc_vul_t){ .b = b };             /* vu-70-side: another curve's cells say nothing of this one */
    const float part = 1.0f / (float)(u->n[k] + 1u);
    u->f_db[k] += (fd - u->f_db[k]) * part;
    u->w_db[k] += (wd - u->w_db[k]) * part;
    if (u->n[k] < 7u)                           /* then an eighth each: an amplifier that has warmed up is followed */
        u->n[k]++;
}

int txc_vul_fit(txc_vul_t *u, const txc_vu_t *b, float *drive)
{
    unsigned n = 0;
    float best = 0.0f, at = 0.0f, off = 0.0f;
    for (unsigned k = 0; k < TXC_VUL_N; k++)
        n += u->n[k] != 0u;
    *drive = 1.0f;
    if (n == 0u || u->b == NULL || u->b->curve != b->curve)
        return 0;
    for (float d = -TXC_VUL_MOST; d <= TXC_VUL_MOST; d += 0.125f) {
        float sum = 0.0f, sq = 0.0f;
        for (unsigned k = 0; k < TXC_VUL_N; k++)
            if (u->n[k] != 0u) {
                const float e = u->w_db[k] - db(txc_vuc_w(b, b->f_start * powf(10.0f, (u->f_db[k] + d) / 20.0f)));
                sum += e;
                sq += e * e;
            }
        const float a = sum / ((float)n + TXC_VUL_PULL * TXC_VUL_PULL);
        const float miss = sq - a * sum + TXC_VUL_PULL * TXC_VUL_PULL * d * d;
        if (d <= -TXC_VUL_MOST || miss < best) {
            best = miss;
            at = d;
            off = (sq - sum * sum / (float)n) / (float)n;
        }
    }
    if (!(off <= TXC_VUL_MISS * TXC_VUL_MISS) || !(fabsf(at) < TXC_VUL_MOST)) {
        *u = (txc_vul_t){ 0 };
        return 0;
    }
    *drive = powf(10.0f, at / 20.0f);
    return 1;
}

int txc_vue_set(txc_vue_t *t, const txc_vu_t *b, float drive, float f_peak, float peak)
{
    t->peak = 0.0f;
    if (b == NULL || b->path != TXC_VU_IF || !vuf_row_ok(b) || !(f_peak > 0.0f) || !(peak > 0.0f) || !(drive > 0.1f) || !(drive < 10.0f))
        return 0;
    const float f = (f_peak < b->f_top ? f_peak : b->f_top) * drive, w = txc_vuc_w(b, f);     /* as the bench's amplifier would see it */
    t->x[0] = 0.0f;
    for (unsigned k = 1; k <= TXC_VUE_N; k++) {
        const float a = (float)k / (float)TXC_VUE_N, x = txc_vuc_f(b, a * a * w) / f;
        t->x[k] = x < 1.0f ? x : 1.0f;
    }
    t->peak = peak;
    return 1;
}

void txc_vue_apply(const txc_vue_t *t, float *i, float *q, unsigned n, float scale)
{
    if (!(t->peak > 0.0f))
        return;
    for (unsigned s = 0; s < n; s++) {
        const float e = sqrtf(i[s] * i[s] + q[s] * q[s]) * scale, a = e / t->peak * (float)TXC_VUE_N;
        float g;
        if (!(e > 0.0f)) {
            g = 0.0f;                           /* nothing, or not a number: no drive */
        } else if (a >= (float)TXC_VUE_N) {
            g = t->peak / e;
        } else {
            const unsigned k = (unsigned)a;
            g = (t->x[k] + (t->x[k + 1u] - t->x[k]) * (a - (float)k)) * t->peak / e;
        }
        i[s] = g > 0.0f ? i[s] * g : 0.0f;
        q[s] = g > 0.0f ? q[s] * g : 0.0f;
    }
}

int32_t txc_fm_pa36(int level, uint16_t pct, uint8_t model_b, int region_itu)
{
    if (level < 0 || level > 7)
    {
        return -1;
    }
    uint32_t v = ((uint32_t)level * pct / 100u) & 0xFFu;   /* smull by 0x51EB851F, ubfx #5, #8 */
    if (v > 7u)
    {
        v = 7u;                    /* 0x0804d6d2(v, 0, 7) */
    }
    return (int32_t)(0xFF80u | v | (model_b <= 3u && region_itu ? 0x38u : 0x10u));
}

int32_t txc_cw_offset(const txc_in_t *in)
{
    /* cw-fix: 0 in every CW offset mode. The stock (0x080454a8) shifted the BK4819 by the sidetone in the shift
     * modes 6-8; with CW's baseband at the translate frequency (txc_cw_envelope) the BK4819 alone places the
     * carrier, and the owner's yes (17 Dec 2026) puts it on the dial in every mode: "CW is a carrier". */
    (void)in;
    return 0;
}

void txc_cw_envelope(float *i, float *q, unsigned n)
{
    for (unsigned k = 0; k < n; k++)
    {
        i[k] = sqrtf(i[k] * i[k] + q[k] * q[k]);   /* the DDS's I and Q: sin and cos, one amplitude */
        q[k] = 0.0f;
    }
}

int32_t txc_cw_rx_offset(uint8_t cw_offset_mode, int lsb, uint32_t pitch_hz)
{
    (void)cw_offset_mode;   /* fix-130-1: every mode as UHSDR's SHIFT modes 6-8 */
    return lsb ? (int32_t)pitch_hz : -(int32_t)pitch_hz;
}

int32_t txc_cw_shown_offset(uint8_t cw_offset_mode, int lsb, uint32_t pitch_hz)
{
    (void)cw_offset_mode; (void)lsb; (void)pitch_hz;
    return 0;               /* fix-130-1: the dial, where the carrier goes out, in every mode */
}

int32_t txc_tone_word(uint16_t tone_dhz)
{
    if (tone_dhz < TXC_TONE_MIN_DHZ || tone_dhz > TXC_TONE_MAX_DHZ)
    {
        return -1;
    }
    /* 0x0805f7c0-0x0805f7d4: x 20.64888, truncated; 0x0805f4b6: the low 13 bits to 0x07 */
    return (int32_t)(((uint64_t)tone_dhz * 2064888u / 1000000u) & 0x1FFFu);
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The bench image: where the BK4819 may be when it goes under the dial, in either ham band */
static int under_ok(const txc_in_t *in, uint32_t bk_hz)
{
    return in->vu_path == TXC_VU_IF && !txc_fm_hi(in)
        && ((bk_hz >= 94000000u && bk_hz <= 98000000u) || (bk_hz >= 380000000u && bk_hz <= 400000000u));
}
/* CLK2's strength, bits 0-1 of its control register, before its one write of the key-up */
static void clk2_less(const txc_in_t *in, si5351_plan_t *p)
{
    for (uint8_t i = 0; in->clk2_less != 0u && i < p->n; i++)
    {
        if (p->w[i].reg == 18u)
        {
            const uint8_t was = p->w[i].val[0] & 3u, less = in->clk2_less;
            p->w[i].val[0] = (uint8_t)((p->w[i].val[0] & 0xFCu) | (less < was ? (unsigned)(was - less) : 0u));
        }
    }
}
#endif

uint32_t txc_bk_hz(const txc_in_t *in)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (in->lo_under)
    {
        return in->dial_hz > in->tx_if_hz ? in->dial_hz - in->tx_if_hz : 0u;
    }
#endif
    return txc_fm_hi(in) ? in->dial_hz : (uint32_t)((int64_t)in->dial_hz + in->tx_if_hz + txc_cw_offset(in));
}

uint8_t txc_exp7_code(const txc_in_t *in)
{
    uint8_t c = txc_fm_hi(in) ? 3u : 1u;   /* 0x0804733a-0x08047352 */
    if (in->code_swap && (c == 1u || c == 2u))
    {
        c ^= 3u;
    }
    return c;
}

/* bit 11 takes the code's high bit, bit 12 its low bit (0x080473ac-0x080473c2) */
static void exp7_code(const txc_in_t *in, txc_seq_t *s)
{
    const uint8_t c = txc_exp7_code(in);
    op(s, TXC_OP_EXP, 7, 11, 2, (uint16_t)(((c >> 1) & 1u) | ((c & 1u) << 1)));
}

int txc_if_ok(uint32_t tx_if_hz)
{
    return tx_if_hz >= TXC_TX_IF_MIN && tx_if_hz <= TXC_TX_IF_MAX;
}

int txc_fm_hi_unknown(const txc_in_t *in)
{
    const txc_refuse_t r = txc_refused(in);
    return txc_fm_hi(in) && (r == TXC_NK_TONE || r == TXC_NK_FM_PA || r == TXC_NK_FM_BW);
}

int txc_fm_iq_unknown(const txc_in_t *in)
{
    return in->mode == TXC_FM && !txc_fm_hi(in) && txc_refused(in) == TXC_NK_IQ;
}

/* fix-130-3: CW with no CLK2 offset (translation off) goes out untranslated, its carrier a pitch off the dial:
 * the glue refuses that key-up (Pmr171TxCarrier_Refused). Kept out of txc_refused, whose plan tests key CW at 0. */
int txc_cw_untranslated(const txc_in_t *in)
{
    return in->mode == TXC_CW && !txc_fm_hi(in) && in->si_offset_hz == 0;
}

int txc_lineout_muted(int tx, int mute_setting, int translated, int cw)
{
    return tx && (mute_setting || translated || cw);
}

txc_refuse_t txc_refused(const txc_in_t *in)
{
    uint16_t lo, hi;
    if (in->mode != TXC_SSB && in->mode != TXC_AM && in->mode != TXC_FM && in->mode != TXC_CW && in->mode != TXC_DIGI)
    {
        return TXC_NK_MODE;
    }
    /* vu-open: FM by the IF path on 2 m and 70 cm, in no step; told as what stands in the way where narrow FM keys, else as the mode (70) */
    if (!PMR171_VU_FM_IF && in->vu_path == TXC_VU_IF && in->mode == TXC_FM)
    {
        return !TXC_VU_70_CHIP_READY || in->dial_hz < VU70_HZ_CHIP ? TXC_NK_VU : in->dsp_sound ? TXC_NK_VU_MIC : TXC_NK_VU_NARROW;
    }
    /* and sideband there from any sound but the microphone's (80) */
    if (!PMR171_VU_SB_SOUND && in->vu_path == TXC_VU_IF && in->mode == TXC_SSB && in->dsp_sound)
    {
        return TXC_NK_VU_MIC;
    }
    if (in->vu_path == TXC_VU_CHIP && !txc_fm_hi(in))
    {
        /* vu-2m-drive: 70 cm: the BK4819's own FM, from the microphone, and nothing else; each cause its own refusal */
        return in->mode != TXC_FM ? TXC_NK_VU : in->dsp_sound ? TXC_NK_VU_MIC : in->fm_5k ? TXC_NK_VU_NARROW : TXC_NK_VU;
    }
    if (!txc_fm_hi(in) && !txc_if_ok(in->tx_if_hz))
    {
        return TXC_NK_IF;      /* txif-import: the unit's TX IF, never the 45 MHz default */
    }
    if (!txc_fm_hi(in) && in->iq_path != TXC_IQ_PLAIN && in->iq_path != TXC_IQ_MIRROR
            && (in->mode == TXC_SSB || in->mode == TXC_DIGI || in->mode == TXC_CW || in->si_offset_hz != 0))
    {
        return TXC_NK_IQ;      /* tx-review-5 finding 1: the sideband or the carrier's place not known */
    }
    if (txc_fm_hi(in))
    {
        if (in->tone_dhz != 0u && txc_tone_word(in->tone_dhz) < 0)
        {
            return TXC_NK_TONE;
        }
        if (in->pa36_fm_hi < 0 || in->pa36_fm_hi > 0xFFFF || !bk4819_tx_value_is_stock(0x36, (uint16_t)in->pa36_fm_hi))
        {
            return TXC_NK_FM_PA;
        }
        if (in->bw43_fm_hi < 0 || in->bw43_fm_hi > 0xFFFF)
        {
            return TXC_NK_FM_BW;
        }
    }
    else
    {
        si5351_plan_t p;
        uint32_t out;
        if (si5351_tx_plan(in->xtal_hz, in->tx_if_hz, in->si_offset_hz, &p, &out) != 0)
        {
            return TXC_BAD;
        }
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (in->lo_under && !under_ok(in, txc_bk_hz(in)))
    {
        return TXC_BAD;
    }
#endif
    return bk4819_freq_words(txc_bk_hz(in), in->bk_cal, &lo, &hi) == BK4819_OK ? TXC_MAY : TXC_BAD;
}

/* The oscillator's level by the IF path: the band's own bench word (vu_bench.h), HF's the stock's */
static uint16_t if_pa36(const txc_in_t *in)
{
    return in->vu_path != TXC_VU_IF ? (uint16_t)0xFFB8u : in->dial_hz >= VU70_HZ_A ? (uint16_t)VU70_PA36 : (uint16_t)VU2M_PA36;
}

txc_refuse_t txc_key(const txc_in_t *in, txc_seq_t *s)
{
    uint16_t lo = 0, hi = 0;
    uint32_t out;
    const int fm_hi = txc_fm_hi(in);
    const txc_refuse_t r = txc_refused(in);
    s->n = 0;
    s->si.n = 0;
    if (r != TXC_MAY)
    {
        return r;
    }
    (void)bk4819_freq_words(txc_bk_hz(in), in->bk_cal, &lo, &hi);
    if (!fm_hi)
    {
        (void)si5351_tx_plan(in->xtal_hz, in->tx_if_hz, in->si_offset_hz, &s->si, &out);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        clk2_less(in, &s->si);
#endif
        for (uint8_t i = 0; i < s->si.n; i++)
        {
            op(s, TXC_OP_SI, i, 0, 0, 0);
        }
        bk(s, 0x50, 0xBB20);
    }
    else
    {
        bk(s, 0x50, 0x3B20);
        if (in->tone_dhz != 0u)        /* 0x0805f790: ts+0x22c's tone, 0x0805f4a8 */
        {
            bk(s, 0x51, TXC_TONE_51);
            bk(s, 0x07, (uint16_t)txc_tone_word(in->tone_dhz));
        }
        else
        {
            bk(s, 0x51, 0x0000);       /* sub-tone off, 0x0805f4c2 */
        }
    }
    bk(s, 0x38, lo);
    bk(s, 0x39, hi);
    bk(s, 0x36, fm_hi ? (uint16_t)in->pa36_fm_hi : if_pa36(in));
    bk(s, 0x37, 0x1D0F);
    bk(s, 0x52, 0x028F);
    bk(s, 0x30, 0x0000);
    if (fm_hi)
    {
        bk(s, 0x40, 0x34D0);
        bk(s, 0x43, 0x7F20);
        bk(s, 0x43, (uint16_t)in->bw43_fm_hi);
    }
    else
    {
        bk(s, 0x40, 0x0000);
        bk(s, 0x43, 0x0050);
    }
    op(s, TXC_OP_WAIT, 0, 0, 0, fm_hi ? TXC_WAIT_FM_HI_MS : TXC_WAIT_MS);
    bk(s, 0x30, fm_hi ? 0xC1FEu : 0xC0FAu);
    if (!fm_hi)
    {
        op(s, TXC_OP_EXP, 0, 2, 1, 1);
        op(s, TXC_OP_EXP, 7, 15, 1, 1);
    }
    else
    {
        op(s, TXC_OP_EXP, 7, 15, 1, 0);
    }
    exp7_code(in, s);
    return TXC_MAY;
}

int txc_unkey(const txc_in_t *in, txc_seq_t *s)
{
    s->n = 0;
    if (si5351_rx_plan(in->xtal_hz, &s->si) != 0)
    {
        s->si.n = 0;
        return -1;
    }
    for (uint8_t i = 0; i < s->si.n; i++)
    {
        op(s, TXC_OP_SI, i, 0, 0, 0);
    }
    op(s, TXC_OP_TUNE, 0, 0, 0, 0);
    bk(s, 0x37, 0x1F0F);
    bk(s, 0x30, 0x0000);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (in->lo_under)
    {
        /* receive writes no frequency, so the BK4819 keeps the key-up's: with its carrier off, the words every other key-up
         * at this dial by the IF path leaves there.  Not by txc_bk_hz: a late try's path is the word's of now */
        uint16_t lo, hi;
        if (bk4819_freq_words(in->dial_hz + in->tx_if_hz, in->bk_cal, &lo, &hi) == BK4819_OK)
        {
            bk(s, 0x38, lo);
            bk(s, 0x39, hi);
        }
    }
#endif
    bk(s, 0x30, 0xBFF1);
    exp7_code(in, s);
    return 0;
}

int32_t txc_si_offset(int32_t iq_mode, uint8_t mode, int zero_if, uint8_t iq_path)
{
    static const int32_t hz[5] = { 0, 6000, -6000, 12000, -12000 };  /* FREQ_IQ_CONV_* 0-4 */
    (void)mode;   /* cw-fix: CW goes out translated, as FM (RadioManagement_IsTxAtZeroIF): CLK2 follows it */
    if (zero_if || iq_mode < 1 || iq_mode > 4)
    {
        return 0;
    }
    return iq_path == TXC_IQ_MIRROR ? -hz[iq_mode] : hz[iq_mode];
}

uint8_t txc_iq_path(uint8_t a, uint8_t b)
{
    /* Rows by variant A 1-3, model B 0-7. The teardown photos (the 74LCX74, the mixer beside the BK4819)
     * don't say which quadrature phase leads. PMR-171 (model 6) on A 2, plain: the coordinator's IF sweep
     * on 9 Dec 2026 (7.240 MHz FM, CAT key-up, the forward detector, docs/reports/txif-import.md): with
     * UHSDR's -12 kHz translation and CLK2 at 4 x (IF - 12 kHz) the signal passed only at the unit's own IF,
     * not 24 kHz either side, where a mirrored path would put it. The SSB sideband after the BK4819's
     * mixing is not shown by it (hardware-unknowns row 9). Every other row is not known. */
    static const uint8_t tab[3][8] = {
        { TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK },
        { TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_PLAIN, TXC_IQ_NK },
        { TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK, TXC_IQ_NK },
    };
    return (a >= 1u && a <= 3u && b <= 7u) ? tab[a - 1u][b] : (uint8_t)TXC_IQ_NK;
}

int txc_invert_sb(uint8_t iq_path)
{
    return iq_path == TXC_IQ_PLAIN;
}

txc_refuse_t txc_retune(const txc_in_t *in, txc_seq_t *s)
{
    uint16_t lo = 0, hi = 0;
    uint32_t out;
    const txc_refuse_t r = txc_refused(in);
    s->n = 0;
    s->si.n = 0;
    if (r != TXC_MAY)
    {
        return r;
    }
    (void)bk4819_freq_words(txc_bk_hz(in), in->bk_cal, &lo, &hi);
    if (!txc_fm_hi(in))
    {
        (void)si5351_tx_plan(in->xtal_hz, in->tx_if_hz, in->si_offset_hz, &s->si, &out);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        clk2_less(in, &s->si);
#endif
        for (uint8_t i = 0; i < s->si.n; i++)
        {
            op(s, TXC_OP_SI, i, 0, 0, 0);
        }
    }
    bk(s, 0x38, lo);
    bk(s, 0x39, hi);
    return TXC_MAY;
}
