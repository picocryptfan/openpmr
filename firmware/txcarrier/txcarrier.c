/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the stock's TX frequency set and its undo (txcarrier.h). */
#include <stddef.h>
#include "txcarrier.h"
#include <math.h>
#include "bk4819.h"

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

int txc_fm_hi(const txc_in_t *in)
{
    return in->vu_path != TXC_VU_IF && in->mode == TXC_FM && !in->fm_5k && !in->dsp_sound && in->dial_hz >= (in->fm_hi_hz ? in->fm_hi_hz : TXC_FM_HI_HZ);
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

/* vu-2m-drive: 2 m's row by the I/Q factor: ready, start, top, steepest.  WAITING ON THE BENCH: with 0 in ready 2 m is
 * refused (57).  Its figures go in on this one line (docs/reports/vu-2m-drive.md says which reading gives which) */
#ifndef TXC_VU_2M_IF
#define TXC_VU_2M_IF 0u, 0.0f, 0.0f, 0.0f
#endif
/* 2 m by the BK4819's own FM gave nothing or 8.9 W and up, at any level: no power control, so it keys by the IF path.
 * 70 cm's image by the IF path is 22-24 dB down, the stock's too, so it keeps the BK4819's own FM. */
static const txc_vu_t vu_bands[] = {            /* the least watts: 1.8 and 3.0 W worked out, with reflected's counts a watt as forward's */
    { 6u, 2u, 144000000u, 148000000u, 2.0f, TXC_VU_IF, TXC_VU_2M_IF },     /* 6: the PMR-171 (TXSW_PMR171) */
    { 6u, 2u, 430000000u, 450000000u, 3.0f, TXC_VU_CHIP, 1u, 0.0f, 0.0f, 0.0f },
};

const txc_vu_t *txc_vu_band(uint8_t model, uint8_t variant, uint32_t hz)
{
    for (size_t i = 0; i < sizeof vu_bands / sizeof vu_bands[0]; i++)
        if (vu_bands[i].model == model && vu_bands[i].variant == variant && hz >= vu_bands[i].lo_hz && hz <= vu_bands[i].hi_hz)
            return &vu_bands[i];
    return NULL;
}

int txc_vu_ready(const txc_vu_t *b)
{
    if (b == NULL || b->ready == 0u)
        return 0;
    return b->path == TXC_VU_CHIP || (b->path == TXC_VU_IF && b->f_start > 0.0f && b->f_top > b->f_start && b->f_top <= TXC_VUF_MOST
                                      && b->steep >= 1.0f && b->steep <= TXC_VUF_STEEP_MOST);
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
    const _Bool more = under && seen && !l->capped && l->level < l->own;
    l->stuck = !under || more ? 0u : l->stuck < TXC_VU_STUCK ? (uint8_t)(l->stuck + 1u) : l->stuck;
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

float txc_vuf_aim_w(float target_w, float least_w, int held)
{
    return txc_vu_aim_w(target_w, held ? 0.0f : least_w);
}

float txc_vuf_first(const txc_vu_t *b, const txc_vuf_was_t *was, uint32_t hz, uint32_t now_ms, float aim_w, float amp, int held)
{
    float f = b->f_start;
    const uint32_t off = hz > was->hz ? hz - was->hz : was->hz - hz;
    if (was->amp > 0.0f && was->w > 0.0f && amp > 0.0f && off <= TXC_VUF_NEAR_HZ && now_ms - was->ms <= TXC_VUF_KEEP_MS) {
        /* a lower aim: the factor by the watts' own ratio, which lowers the watts by that much even where the PA is full */
        const float g = was->amp * (aim_w < was->w ? aim_w / was->w : 1.0f) / (amp * (held ? TXC_VU_DOWN : TXC_VUF_STEP));
        if (g > f)
            f = g;
    }
    return f < b->f_top ? f : b->f_top;
}

void txc_vuf_moved(txc_vuf_t *l)
{
    l->lo = l->hi = 0.0f;
    l->n = l->stuck = l->force = 0u;
}

void txc_vuf_start(txc_vuf_t *l, const txc_vu_t *b, float f, float aim_w, int held)
{
    *l = (txc_vuf_t){ .f = f < b->f_top ? f : b->f_top, .top = b->f_top, .steep = b->steep, .least_w = b->least_w,
                      .aim_w = aim_w, .held = held != 0 };
}

/* The next factor up from f, or f: none.  Two results under the aim have been read there */
static float vuf_up(txc_vuf_t *l, float fwd_w, int seen)
{
    float r = TXC_VUF_STEP;
    if (seen) {
        const float most = powf(l->aim_w / fwd_w, 0.5f / l->steep);
        r = most > r ? r : most > 1.005f ? most : 1.005f;
    }
    float f = l->f * r;
    if (l->hi > 0.0f) {
        if (l->hi <= l->f * TXC_VUF_GAP) {
            l->force = !(fwd_w >= l->least_w);
            f = l->force ? l->hi : l->f;
        } else if (f > sqrtf(l->f * l->hi))
            f = sqrtf(l->f * l->hi);
    }
    return f < l->top ? f : l->top;
}

float txc_vuf_next(txc_vuf_t *l, float target_w, float fwd_w)
{
    const float aim = txc_vuf_aim_w(target_w, l->least_w, l->held);
    if (aim < l->aim_w || aim > l->aim_w) {
        if (l->held && aim < l->aim_w) {
            l->f *= aim / l->aim_w;             /* a step held down, or a lower power: at once; never back up in this key-up */
            l->wait = 2u;
        }
        l->aim_w = aim;
        txc_vuf_moved(l);
    }
    const _Bool num = fwd_w >= 0.0f, seen = fwd_w >= TXC_VU_SEEN_W, over = fwd_w > aim * TXC_VU_DOWN;
    if (fwd_w >= TXC_VU_CAP_W) {
        l->capped = 1u;
        l->f = 0.0f;
    }
    const _Bool end = l->capped || (!l->held && (!num || (l->f >= l->top && !(fwd_w >= l->least_w))));
    l->stuck = !end ? 0u : l->stuck < TXC_VU_STUCK ? (uint8_t)(l->stuck + 1u) : l->stuck;
    if (l->stuck >= TXC_VU_STUCK)
        l->low = 1u;
    if (l->capped || !num) {
        l->n = 0u;
    } else if (over) {
        l->n = 0u;
        if (l->wait == 2u) {
            l->wait = 0u;
        } else if (l->held) {
            l->f *= aim / fwd_w;
            l->wait = 2u;
            l->cut = 1u;
        } else if (!l->force) {
            l->hi = l->f;
            l->f = l->lo > 0.0f && l->lo < l->f ? l->lo : l->f * sqrtf(aim / fwd_w);
            l->wait = 2u;
        }
    } else if (l->held || l->wait != 0u) {
        l->n = l->wait != 0u;                   /* the first of the two for a step up */
        l->wait = 0u;
    } else {
        l->force = 0u;
        l->lo = l->f;
        if (l->hi <= l->f)
            l->hi = 0.0f;
        if (fwd_w >= l->least_w && fwd_w * TXC_VU_DOWN >= aim) {
            l->n = 0u;
        } else if (++l->n >= TXC_VU_SETTLE) {
            l->n = 0u;
            const float f = vuf_up(l, fwd_w, seen);
            if (f > l->f) {
                l->f = f;
                l->wait = 1u;
            } else if (!seen) {                 /* the row's top, and nothing read: a meter that doesn't see it, or no carrier */
                l->f = 0.0f;
                l->capped = l->low = 1u;
            }
        }
    }
    return l->f;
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

uint32_t txc_bk_hz(const txc_in_t *in)
{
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
    if (in->vu_path == TXC_VU_CHIP && !txc_fm_hi(in))
    {
        return TXC_NK_VU;      /* vu-2m-drive: 70 cm: the BK4819's own FM, from the microphone, and nothing else */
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
    return bk4819_freq_words(txc_bk_hz(in), in->bk_cal, &lo, &hi) == BK4819_OK ? TXC_MAY : TXC_BAD;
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
    bk(s, 0x36, fm_hi ? (uint16_t)in->pa36_fm_hi : 0xFFB8u);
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
        for (uint8_t i = 0; i < s->si.n; i++)
        {
            op(s, TXC_OP_SI, i, 0, 0, 0);
        }
    }
    bk(s, 0x38, lo);
    bk(s, 0x39, hi);
    return TXC_MAY;
}
