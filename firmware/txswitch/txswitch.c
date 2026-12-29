/* SPDX-License-Identifier: GPL-3.0-or-later
 * txswitch: see txswitch.h.
 */
#include <stddef.h>
#include "txswitch.h"
#include "txpolicy.h"   /* txp_mode_t */
#include "vu_open.h"

enum { PA, PB };
#define K(x) (1u << (x))

/* PMR-171 (docs/reports/tx-static.md).  Known: the pins (PB1 HF, PA9 VHF/UHF), the
 * tuner source codes (5/7, back 6 then 4), exp 1 bits 8-10 (1 for source 0, 7 for
 * the mic, none for source 2; table 0x080e9f70 entry 3), exp 2 bits 3 and 4.
 * Not known: the entries below, each one line (docs/reports/tx-drive.md, "The fill").
 * Filling one: put the read values in and its first field to 1; nothing else changes.
 * A host test build sets them with -D (test_txswitch_fill). */
#ifndef PMR171_DAC_ROLES
#define PMR171_DAC_ROLES    1, 1u, 2u   /* known, bias channel, drive channel: HF's (ch1 the TX level, ch2 the
                                           power-scaled); per band in dac_step_ch (tx-power), VHF/UHF the other way */
#endif
#ifndef PMR171_DAC_HF
#define PMR171_DAC_HF       1, 0u, 0u   /* known: the HF values are computed from the radio's own calibration
                                           (txsw_drive_cal), these two not used.  1 since 8 Dec 2026: on the test
                                           radio our check at 7.1 MHz (band index 3, pmr171_txcal_check40) gave
                                           the same two values as the stock's keyed HF read on that index */
#endif
#ifndef PMR171_DAC_VU
#define PMR171_DAC_VU       0, 0u, 0u   /* known, bias, drive: the same, keyed on 2 m FM.  The one place to
                                           confirm VHF/UHF, after its keyed read; the roles above must then
                                           be VHF/UHF's (drive ch1), or the build stops */
#endif
#ifndef PMR171_TUNER_SOURCE
#define PMR171_TUNER_SOURCE 1           /* known: exp 6 bits 0-3 and exp 5 bit 14 as the stock's keyed HF reads against
                                           receive (8 Dec 2026); written as expander bits, not by the relay driver */
#endif
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#define PMR171_VU_CONFIRM   3           /* the bench image, both bands: the glue refuses what vubench.h does not open */
#endif
#ifndef PMR171_VU_CONFIRM
#define PMR171_VU_CONFIRM   (((PMR171_VU_OPEN & VU_2M_SB) ? 1 : 0) | ((PMR171_VU_OPEN & (VU_70_FM | VU_70_SB)) ? 2 : 0))   /* vu-open: a bit a band, 1 2 m, 2 70 cm: 0 refuses it (57) */
#endif
#ifndef PMR171_SKIP_FLAG
#define PMR171_SKIP_FLAG    1           /* known: 0x24033d80 reads 0 keyed (we never skip): the stock's keyed HF reads, 8 Dec 2026 */
#endif
/* No power step reaches step 10 (docs/reports/drive-gate.md): HF writes the radio's own ts+0x23 rule
   (txsw_hf_cal), VHF/UHF ts+0x27 (vu_cal), refused while PMR171_VU_CONFIRM is 0 */
#define F0(...) F0_(__VA_ARGS__, 0)
#define F0_(a, ...) a
#define F1(...) F1_(__VA_ARGS__, 0, 0)
#define F1_(a, b, ...) b
#define F2(...) F2_(__VA_ARGS__, 0, 0, 0)
#define F2_(a, b, c, ...) c
#define KN(k, e) ((F0(e) ? 1u : 0u) << (k))
_Static_assert(!F0(PMR171_DAC_ROLES) || (F1(PMR171_DAC_ROLES) + F2(PMR171_DAC_ROLES) == 3u
               && F1(PMR171_DAC_ROLES) != F2(PMR171_DAC_ROLES)), "DAC roles: channels 1 and 2");
_Static_assert(!F0(PMR171_DAC_VU) || F2(PMR171_DAC_ROLES) == 1u, "VHF/UHF filled: its drive is channel 1 (dac_step_ch)");
_Static_assert(F1(PMR171_DAC_HF) <= 250u && F2(PMR171_DAC_HF) <= 250u && F1(PMR171_DAC_VU) <= 250u
               && F2(PMR171_DAC_VU) <= 250u, "DAC values at most 250, the stock's cap (tx-review-3 finding 6)");
static const txsw_row_t rows[] = {
    /* hf_vu_pin 0: V3.7.7 (and V3.7.6) no longer raise PA9 at the mic's PTT press (0x08095d22-0x08095d2a; V3.7.2
     * did, 0x0809529c); PA9 goes high only in the band switch's V/UHF branch (0x0806e290): stock-377 § PA9 */
    { .model = TXSW_PMR171, .variant = TXSW_ANY_VARIANT,
      .key = { { PB, 1 }, { PA, 9 } }, .hf_vu_pin = 0u, .tuner_tx = { 5, 7 }, .tuner_rx = { 6, 4 },
      .exp1_src = { 1, 7, TXSW_NONE }, .exp1_first = 8, .exp2_bits = { 3, 4 },
      .src_exp = 6, .src_first = 0, .strobe_exp = 5, .strobe_bit = 14, .strobe_wait_ms = 11u, .src_on = 1u << 12, .exp2_stock = 1u,
      .vu_confirm = PMR171_VU_CONFIRM,
      .spk_tx_off = 1u, .spk_exp = 0, .spk_bit = 3,   /* spkamp-tx: exp 0 bit 3, the speaker amp (expander.c row 0) */
      /* The TX path (docs/reports/tx-split.md, tx-drive.md item 3).  The stock's 0x0806d1a0 keys
       * PA9 when 0x0804ee70 finds the band index (0x0804591c: start <= f <= start + size, first
       * match) 12-13 with the ITU 1-3 lists, 11-15 with ALL and AIR, else PB1; it refuses TX in
       * no band of the list (docs/stock-firmware.md).  The five lists' start-up values (flash,
       * the entries behind 0x08131a20) agree on these, both ends in:
       * - PB1 to 73.999999 MHz: ALL's and AIR's band 10 ends there, their band 11 (PA9) starts
       *   at 74 MHz, ITU 2's band 14 (PB1) is 70-74 MHz with 74 in: 74 MHz itself is refused.
       * - PA9 118-225 MHz: ITU band 12 is 118-225 with both in; ALL's band 12 is 118-229.999999;
       *   AIR's 118-133.999999 and 225-329.999999 (134-225 MHz in no AIR band: no TX there).
       * - PA9 300-520 MHz: ITU band 13 is 300-520 with both in; ALL and AIR are PA9 from 225 or
       *   230 MHz to 520 MHz, 520 in (band 13 400-520).
       * 74-118 and 225-300 MHz are in no ITU band and PA9 in ALL and AIR, whose pick (ts+0x5bd)
       * isn't decoded; above 520 MHz is in no list: all refused (TXSW_NO_PATH). */
      .n_paths = 3,
      .path = { { 0u, 73999999u, TXSW_HF }, { 118000000u, 225000000u, TXSW_VU },
                { 300000000u, 520000000u, TXSW_VU } },
      .dac_bias_ch = F1(PMR171_DAC_ROLES), .dac_drive_ch = F2(PMR171_DAC_ROLES),
      .dac_step_ch = { 2u, 1u },
      /* fix-15-fm28 (issue #15, fm28-analysis): the direct FM path's lowest 0x36 (0xFF90) gave about 14.5 W at
       * 28.5 MHz at every step (Aram, 20 Dec 2026); the IF path follows the step on 10 m in USB and on FM below
       * 28 MHz. FM at 2.5 kHz takes the IF path to 30 MHz: all of 10 m. 6 m stays direct (not measured on the IF path). */
      .fm_hi_hz = 30000000u,
      .dac_bias = { F1(PMR171_DAC_HF), F1(PMR171_DAC_VU) },
      .dac_drive = { F2(PMR171_DAC_HF), F2(PMR171_DAC_VU) },
      .known = KN(TXSW_K_DAC_ROLES, PMR171_DAC_ROLES) | KN(TXSW_K_DAC_HF, PMR171_DAC_HF)
             | KN(TXSW_K_DAC_VU, PMR171_DAC_VU) | (PMR171_VU_CONFIRM ? K(TXSW_K_DAC_VU) : 0u) | K(TXSW_K_PATHS)
             | KN(TXSW_K_TUNER_SOURCE, PMR171_TUNER_SOURCE) | KN(TXSW_K_SKIP_FLAG, PMR171_SKIP_FLAG) },
};

const txsw_row_t *txsw_row(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model
                && (rows[i].variant == TXSW_ANY_VARIANT || rows[i].variant == variant))
            return &rows[i];
    return NULL;
}

uint32_t txsw_fm_hi_hz(uint8_t model)
{
    const txsw_row_t *r = txsw_row(model, TXSW_ANY_VARIANT);
    return r != NULL && r->fm_hi_hz != 0u ? r->fm_hi_hz : TXSW_FM_HI_DEFAULT;
}

txsw_band_t txsw_band(const txsw_row_t *r, uint32_t hz)
{
    if (r != NULL && (r->known & K(TXSW_K_PATHS)))
        for (unsigned i = 0; i < r->n_paths && i < TXSW_MAX_PATHS; i++)
            if (hz >= r->path[i].lo_hz && hz <= r->path[i].hi_hz && r->path[i].band < TXSW_BANDS)
                return (txsw_band_t)r->path[i].band;
    return TXSW_BANDS;
}

txsw_refuse_t txsw_refused(const txsw_row_t *r, uint32_t hz)
{
    if (r != NULL && (r->known & K(TXSW_K_PATHS)) && txsw_band(r, hz) == TXSW_BANDS)
        return TXSW_NO_PATH;
    return txsw_missing(r, hz) != 0u ? TXSW_NOT_KNOWN : TXSW_MAY_KEY;
}

#define VU_CONFIRM_70_HZ 300000000u     /* the V/UHF path from here up is 70 cm's (n_paths above) */
unsigned txsw_vu_unknown(const txsw_row_t *r, uint32_t hz)
{
    return (r != NULL && txsw_band(r, hz) == TXSW_VU && (!(r->vu_confirm & (hz < VU_CONFIRM_70_HZ ? 1u : 2u)) || !(r->known & K(TXSW_K_DAC_VU)))) ? 1u : 0u;
}

/* vu-join: the modes each V/UHF band keys in, the one place that says so.  To open a mode on a band, add its M() to the
 * band's row, with its case in test_txswitch; its drive has its own row (eepromcal_vup_factor), and the words that say
 * "FM only" change with it (txrefuse.c, txpolicy.c, web/oproto.js). */
#define M(m) (1u << (m))
/* vu-2m-drive, vu-70-side: the IF path carries every mode on both bands (txcarrier.c vu_bands), by TXC_VU_2M_READY and TXC_VU_70_IF_READY.
 * vu-open: LSB and USB go in by the band's own step (vu_open.h).  CW, AM and data in none: nobody has read the stock's stray signals in
 * them, and the owner's bar goes by band and mode.  FM is in the table, and shut by txcarrier.c wherever it would go by the IF path */
#define VU_MODES(bit) ((PMR171_VU_OPEN & (bit)) ? M(TXP_MODE_LSB) | M(TXP_MODE_USB) : 0u)
#ifndef TXSW_VU_2M_OPEN
#define TXSW_VU_2M_OPEN VU_MODES(VU_2M_SB)
#endif
#ifndef TXSW_VU_70_OPEN
#define TXSW_VU_70_OPEN VU_MODES(VU_70_SB)
#endif
static const struct { uint8_t model, variant; uint32_t lo_hz, hi_hz; uint16_t modes; } vu_modes[] = {
    { TXSW_PMR171, TXSW_ANY_VARIANT, 118000000u, 225000000u, M(TXP_MODE_FM) },   /* 2 m's path */
    { TXSW_PMR171, TXSW_ANY_VARIANT, 144000000u, 148000000u, TXSW_VU_2M_OPEN },  /* 2 m itself, off FM */
    { TXSW_PMR171, TXSW_ANY_VARIANT, 300000000u, 520000000u, M(TXP_MODE_FM) },   /* 70 cm's path */
    { TXSW_PMR171, TXSW_ANY_VARIANT, 430000000u, 450000000u, TXSW_VU_70_OPEN },  /* 70 cm itself, off FM */
};

/* 1 when one row of r's board has all of lo-hi with mode open */
static unsigned vu_mode_open(const txsw_row_t *r, uint32_t lo, uint32_t hi, uint8_t mode)
{
    if (mode >= TXP_MODE_COUNT)
        return 0u;
    for (unsigned i = 0; i < sizeof vu_modes / sizeof vu_modes[0]; i++)
        if (vu_modes[i].model == r->model && (vu_modes[i].variant == TXSW_ANY_VARIANT || vu_modes[i].variant == r->variant)
                && lo >= vu_modes[i].lo_hz && hi <= vu_modes[i].hi_hz && (vu_modes[i].modes & M(mode)))
            return 1u;
    return 0u;
}

unsigned txsw_vu_mode_refused(const txsw_row_t *r, uint32_t hz, uint8_t mode)
{
    return (r != NULL && txsw_band(r, hz) == TXSW_VU && !vu_mode_open(r, hz, hz, mode)) ? 1u : 0u;
}

unsigned txsw_vu_mode_refused_span(const txsw_row_t *r, uint32_t lo, uint32_t hi, uint8_t mode)
{
    if (lo > hi) { const uint32_t t = lo; lo = hi; hi = t; }
    if (r == NULL || !(r->known & K(TXSW_K_PATHS)))
        return 0u;
    for (unsigned i = 0; i < r->n_paths && i < TXSW_MAX_PATHS; i++) {
        const txsw_path_t *p = &r->path[i];
        if (p->band == TXSW_VU && p->lo_hz <= hi && p->hi_hz >= lo
                && !vu_mode_open(r, lo > p->lo_hz ? lo : p->lo_hz, hi < p->hi_hz ? hi : p->hi_hz, mode))
            return 1u;
    }
    return 0u;
}

/* vu-70-mend: the sweep keys CW, so TXSW_VU_2M_OPEN or TXSW_VU_70_OPEN with CW in it would open it too, and its carriers would climb to
 * the band's least watts with the SWR trip at 10.  It stays shut, by this alone, until reflected has been read on the band */
#ifndef TXSW_VU_SWEEP_OPEN
#define TXSW_VU_SWEEP_OPEN 0u
#endif
unsigned txsw_vu_sweep_refused(const txsw_row_t *r, uint32_t lo, uint32_t hi)
{
    /* no mode has this number, so any V/UHF in the span says 1 */
    return TXSW_VU_SWEEP_OPEN ? 0u : txsw_vu_mode_refused_span(r, lo, hi, TXP_MODE_COUNT);
}

uint32_t txsw_missing(const txsw_row_t *r, uint32_t hz)
{
    if (r == NULL)
        return K(TXSW_K_COUNT) - 1u;
    uint32_t need = K(TXSW_K_DAC_ROLES) | K(TXSW_K_PATHS) | K(TXSW_K_TUNER_SOURCE) | K(TXSW_K_SKIP_FLAG);
    const txsw_band_t b = txsw_band(r, hz);
    if (b != TXSW_VU)
        need |= K(TXSW_K_DAC_HF);
    if (b != TXSW_HF)
        need |= K(TXSW_K_DAC_VU);           /* no path known here: both bands' values */
    /* vu-open: a confirmed band's values are known on that band alone, not on the other */
    const uint8_t of = b != TXSW_VU ? 3u : hz < VU_CONFIRM_70_HZ ? 1u : 2u;
    const uint32_t other = r->vu_confirm != 0u && (r->vu_confirm & of) != of ? need & K(TXSW_K_DAC_VU) : 0u;
    return (need & ~r->known) | other;
}

static unsigned put(txsw_op_t *ops, unsigned n, uint8_t kind, uint8_t a, uint8_t b, uint8_t c, uint16_t v)
{
    if (n < TXSW_MAX_OPS)
        ops[n] = (txsw_op_t){ kind, a, b, c, v };
    return n + 1u;
}

int txsw_exp2_stock(uint8_t model, uint8_t a, uint32_t hz, uint8_t index, uint8_t region)
{
    if (a < 1u || a > 3u || model > 8u)
        return -1;                          /* the stock's ranges: id 63 0-8, A 1-3 */
    const uint32_t mhz = hz / 1000000u;     /* 0x0806e0b4-0x0806e0ba: f * 0x431bde83 >> 50 */
    if (model <= 2u && a <= 1u) {           /* branch X: 0x0806e0a4-0x0806e0b0 to 0x0806e1c4 */
        int x;                              /* 0x08050298: index 13, or 13-15 with ts+0x5b9 0 or 4 */
        if (index == 13u)
            x = 1;
        else if ((uint8_t)(index - 13u) > 2u)
            x = 0;
        else if (region == TXSW_REGION_NONE)
            return -1;                      /* index 14 or 15: by the region, not known */
        else
            x = region == 0u || region == 4u;
        return x ? TXSW_EXP2(0x1au, 0x12u)  /* bit 1 (0x0806e1d6), bit 3 = r4 = 0, bit 4 (0x0806e1fe-0x0806e210) */
                 : TXSW_EXP2(0x1au, 0x0au); /* bit 1 (0x0806e1d6), bit 3, bit 4 low (0x0806e1e2-0x0806e1f4) */
    }
    if (model == 3u) {                      /* branch V3: 0x0806e0dc to 0x0806e11e, a code by whole MHz */
        unsigned hi = 0u;                   /* below 71: code 0 (0x0806e142) */
        if (mhz >= 71u && mhz <= 134u)
            hi = (1u << 2) | (1u << 4);     /* code 10 (0x0806e15e) */
        else if (mhz >= 135u && mhz <= 174u)
            hi = (1u << 2) | (1u << 3);     /* code 9 (0x0806e162) */
        else if (mhz >= 175u && mhz <= 299u)
            hi = (1u << 1) | (1u << 3);     /* code 5 (0x0806e166) */
        else if (mhz >= 300u)
            hi = (1u << 1) | (1u << 4);     /* code 6 (0x0806e16a) */
        return TXSW_EXP2(0x1eu, hi);        /* code bits 3-0 to exp 2 bits 2, 1, 4, 3 (0x0806e18c-0x0806e1ba) */
    }
    return mhz <= 174u ? TXSW_EXP2(0x18u, 1u << 3)   /* default: bit 3 high, 4 low (0x0806e0e0-0x0806e0f6) */
                       : TXSW_EXP2(0x18u, 1u << 4);  /* bit 3 low, 4 high (0x0806e146-0x0806e158) */
}

uint8_t txsw_region_stock(uint8_t model, uint8_t plan)
{
    if (model == 3u || model == 5u)
        return 0u;                          /* the stock's start-up: ALL for id 63 3 and 5 */
    if (plan > 4u)
        return TXSW_REGION_NONE;            /* outside the stock's 0-4 */
    return plan;                            /* ours' plan numbers are the stock's region values */
}

/* keyup-exp-3: the latch's exp 6 bit 12 high (0x0805cc0c before the code, 0x0805cc5c after the strobe high) */
static unsigned on_bit(const txsw_row_t *r, txsw_op_t *ops, unsigned n)
{
    if (r->src_on == 0u)
        return n;
    uint8_t bit = 0;
    while (!(r->src_on & (1u << bit)))
        bit++;
    return put(ops, n, TXSW_OP_EXP, r->src_exp, bit, 1, 1u);
}

unsigned txsw_key_path(const txsw_row_t *r, uint32_t hz, uint8_t source, txsw_op_t *ops)
{
    return txsw_key_path_x(r, hz, source, txsw_exp2_stock(6u, 2u, hz, 0xffu, TXSW_REGION_NONE), ops);  /* default */
}

unsigned txsw_key_path_x(const txsw_row_t *r, uint32_t hz, uint8_t source, int exp2, txsw_op_t *ops)
{
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
        return 0u;                          /* refused: nothing switches */
    const txsw_band_t b = txsw_band(r, hz);
    unsigned n = 0;
    n = on_bit(r, ops, n);                                                        /* exp 6 bit 12 high (0x0805cc0c), */
    n = put(ops, n, TXSW_OP_EXP, r->src_exp, r->src_first, 4, r->tuner_tx[b]);  /* step 4: the code, */
    n = put(ops, n, TXSW_OP_EXP, r->strobe_exp, r->strobe_bit, 1, 0u);          /* its strobe low, */
    if (b != TXSW_HF || !(source & TXSW_SRC_CW)) {                               /* HF in CW: held low (0x0805cc2e) */
        n = put(ops, n, TXSW_OP_WAIT, 0, 0, 0, r->strobe_wait_ms);               /* 0x0805cbf4 */
        n = put(ops, n, TXSW_OP_EXP, r->strobe_exp, r->strobe_bit, 1, 1u);      /* the strobe high (0x0805cc52) */
        n = on_bit(r, ops, n);                                                    /* bit 12 high again (0x0805cc5c) */
    }
    n = put(ops, n, TXSW_OP_PIN, r->key[b].port, r->key[b].pin, 0, 1u);          /* step 5 */
    if (b == TXSW_HF && r->hf_vu_pin && (source & TXSW_SRC_LINE))  /* PA9 with PB1 on a mic or paddle key-up, for
                                               a row that sets it (V3.7.2's press handler did, 0x0809529c; V3.7.7
                                               no longer does, 0x08095d22: the PMR-171's row is 0), here only once
                                               every check passed */
        n = put(ops, n, TXSW_OP_PIN, r->key[TXSW_VU].port, r->key[TXSW_VU].pin, 0, 1u);
    if (r->exp2_stock && exp2 >= 0) {     /* with the pin, every band: 0x0806e09c's writes in its order, V3 bits 2, 1,
                                             4, 3 (0x0806e18c-0x0806e1ba), X 1, 3, 4 (0x0806e1d6-0x0806e210), else 3, 4 */
        static const uint8_t v3[4] = { 2, 1, 4, 3 }, other[3] = { 1, 3, 4 };
        const unsigned w = TXSW_EXP2_WRITE(exp2), hi = TXSW_EXP2_HIGH(exp2);
        const uint8_t *o = (w & (1u << 2)) ? v3 : other;
        const unsigned k = (w & (1u << 2)) ? 4u : 3u;
        for (unsigned i = 0; i < k; i++)
            if (w & (1u << o[i]))
                n = put(ops, n, TXSW_OP_EXP, 2, o[i], 1, (uint16_t)((hi >> o[i]) & 1u));
    }
    const uint8_t s = (uint8_t)(source & 3u);
    if (s < 3u && r->exp1_src[s] != TXSW_NONE)                                   /* step 6 */
        n = put(ops, n, TXSW_OP_EXP, 1, r->exp1_first, 3, r->exp1_src[s]);
    return n;
}

unsigned txsw_drive(const txsw_row_t *r, uint32_t hz, txsw_op_t *ops)
{
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
        return 0u;
    const txsw_band_t b = txsw_band(r, hz);
    unsigned n = 0;                         /* step 10: ch1 first, as the stock writes them */
    const uint8_t v1 = r->dac_bias_ch == 1u ? r->dac_bias[b] : r->dac_drive[b];
    const uint8_t v2 = r->dac_bias_ch == 1u ? r->dac_drive[b] : r->dac_bias[b];
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v1 >> 2));      /* 0x0806cf28: v>>2, v>>1, v */
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v1 >> 1));
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, v1);
    n = put(ops, n, TXSW_OP_DAC, 2, 0, 0, v2);                       /* 0x0806cf58 */
    return n;
}

/* The stock's float-to-unsigned conversion (vcvt.u32.f32): toward zero, negative and NaN 0, saturating */
static uint32_t f2u(float x)
{
    if (!(x > 0.0f))
        return 0u;
    return x >= 4294967296.0f ? 0xffffffffu : (uint32_t)x;
}

int txsw_stock_drive(const txsw_row_t *r, txsw_band_t b, const txsw_power_t *p)
{
    if (r == NULL || p == NULL || !p->ok || p->range > 1u || b >= TXSW_BANDS)
        return -1;
    uint32_t v;
    if (b == TXSW_HF) {                     /* 0x08045f88-0x08046056, channel 2 */
        v = 2u * p->power + 5u;
        float t = 0.0f;                     /* 0x08046068: no table entry past index 17 */
        if (p->band_index <= 17u)
            t = ((float)p->trim - 100.0f) / 100.0f;
        v = f2u((float)v * (t + 1.0f));
        const float g = (p->gain - 100.0f) / 100.0f;   /* 0x24017014 + 0x30 */
        v = f2u((float)v * (g + 1.0f));
        if (p->plus25)
            v += 25u;                       /* 0x08046016 */
        if (p->band_index <= 3u)
            v <<= 1;                        /* 0x08045f7a */
        else if (v > 200u && p->range == 1u)
            v = 200u;                       /* 0x08046050 */
    } else {                                /* 0x080455a2-0x08045668, channel 1 */
        if (r->model <= 2u && p->power == 38u)
            return -1;                      /* the cut by up to 20% (0x080455e6-0x080456ac): not loaded */
        const int32_t t = (int8_t)(uint8_t)(p->trim - 100u);           /* sxtb */
        const int32_t s = (int32_t)p->power - (p->band_index == 12u ? 0 : 4) + t;
        v = s < 0 ? 0u : (uint32_t)s * 4u;
    }
    return v > 250u ? 250 : (int)v;
}

void txsw_latch_check(txsw_latch_t *l, uint32_t hz)
{
    l->check_hz = hz;
}

unsigned txsw_latch_key(txsw_latch_t *l, unsigned n_ops)
{
    if (n_ops != 0u) {                      /* steps 4-6 ran for the frequency just checked */
        l->keyed = 1u;
        l->key_hz = l->check_hz;
    }
    return n_ops;
}

void txsw_latch_unkey(txsw_latch_t *l)
{
    l->keyed = 0u;
}

unsigned txsw_unkey(const txsw_row_t *r, int keyed, txsw_op_t *ops)
{
    if (r == NULL)
        return 0u;
    unsigned n = 0;
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, 0u);                                   /* DACs 0 again */
    n = put(ops, n, TXSW_OP_DAC, 2, 0, 0, 0u);
    n = put(ops, n, TXSW_OP_PIN, r->key[TXSW_HF].port, r->key[TXSW_HF].pin, 0, 0u); /* PB1 low */
    n = put(ops, n, TXSW_OP_PIN, r->key[TXSW_VU].port, r->key[TXSW_VU].pin, 0, 0u); /* 0x0806d174: PA9 low */
    n = put(ops, n, TXSW_OP_EXP, 2, r->exp2_bits[0], 1, 0u);                     /* exp 2 bits 3 and 4 low */
    n = put(ops, n, TXSW_OP_EXP, 2, r->exp2_bits[1], 1, 0u);
    if (keyed && (r->known & K(TXSW_K_TUNER_SOURCE)))                            /* codes 6 then 4 (0x0805cd1e), */
        for (unsigned i = 0; i < 2u; i++) {                                      /* each latched as 0x0805cc00 */
            n = on_bit(r, ops, n);
            n = put(ops, n, TXSW_OP_EXP, r->src_exp, r->src_first, 4, r->tuner_rx[i]);
            n = put(ops, n, TXSW_OP_EXP, r->strobe_exp, r->strobe_bit, 1, 0u);
            n = put(ops, n, TXSW_OP_WAIT, 0, 0, 0, r->strobe_wait_ms);
            n = put(ops, n, TXSW_OP_EXP, r->strobe_exp, r->strobe_bit, 1, 1u);
            n = on_bit(r, ops, n);
        }
    return n;
}

_Static_assert(TXSW_MAX_OPS >= 19u, "the unkey's 18 steps and the speaker amp's");

int txsw_spk_keeps(uint8_t mode)
{
    return mode == TXSW_MODE_CW || mode == TXSW_MODE_DIGI;   /* ts+0xb3 2 or 6: no clear (0x08051ad2-0x08051ae4) */
}

unsigned txsw_spk_key(const txsw_row_t *r, uint8_t mode, int amp_on, txsw_spk_t *s, txsw_op_t *ops, unsigned n)
{
    if (r == NULL || !r->spk_tx_off || n == 0u || n >= TXSW_MAX_OPS || txsw_spk_keeps(mode))
        return n;                           /* refused, no room, a row without it, CW or DIGI: the amp as it is */
    for (unsigned i = n; i > 0u; i--)
        ops[i] = ops[i - 1u];
    (void)put(ops, 0u, TXSW_OP_EXP, r->spk_exp, r->spk_bit, 1, 0u);   /* bit 3 low (0x08051b50-0x08051b5a) */
    if (!s->muted)
        s->restore = amp_on ? 1u : 0u;      /* a second key-up keeps the first's level */
    s->muted = 1u;                          /* the stock's byte 0x24033dda */
    return n + 1u;
}

unsigned txsw_spk_unkey(const txsw_row_t *r, txsw_spk_t *s, txsw_op_t *ops, unsigned n)
{
    if (r != NULL && s->muted && s->restore)
        n = put(ops, n, TXSW_OP_EXP, r->spk_exp, r->spk_bit, 1, 1u);  /* bit 3 high (0x080518bc-0x080518c2) */
    s->muted = 0u;                          /* restore: the next key-up sets it */
    return n;
}

int txsw_spk_may_on(txsw_spk_t *s)
{
    if (!s->muted)
        return 1;
    s->restore = 1u;                        /* keyed: the unkey turns it on */
    return 0;
}

unsigned txsw_move_refused(const txsw_row_t *r, uint32_t key_hz, uint8_t key_index, uint32_t hz, uint8_t index)
{
    if (txsw_refused(r, hz) != TXSW_MAY_KEY)
        return 1u;                          /* no path, or a value not known: unkey */
    if (index != key_index)
        return 1u;                          /* the DAC values were for the key-up's index: unkey, checked again */
    return txsw_band(r, hz) != txsw_band(r, key_hz) ? 1u : 0u;  /* the PA switch would change */
}

uint8_t txsw_source(int from_line, int dah)
{
    return txsw_source_ex(from_line, dah, 0, 0);
}

uint8_t txsw_source_ex(int from_line, int dah, int cat, int cw)
{
    const unsigned s = cat ? TXSW_SRC_CAT : (dah ? 1u : 0u);   /* 0x08094ecc: 2 before CAT TX on; the mic press 1 */
    return (uint8_t)(s | (from_line ? TXSW_SRC_LINE : 0u) | (cw ? TXSW_SRC_CW : 0u));
}

uint8_t txsw_source_by(txsw_by_t by, int dah, int cw)
{
    int cat = 0;
    switch (by) {
    case TXSW_BY_CAT: cat = 1; break;      /* 0x08094ecc: 2 before CAT TX on */
    case TXSW_BY_VOX: cat = 1; break;      /* 0x0806bf82: VOX's key-up sets 2 */
    default: break;
    }
    return txsw_source_ex(by == TXSW_BY_LINE, dah, cat, cw);
}

uint8_t txsw_source_last(uint8_t *last, txsw_by_t by, int dah, int cw)
{
    if (by == TXSW_BY_PADDLE || by == TXSW_BY_TUNE) {   /* no ts+0x1c write: the last key-up's (keyup-exp-3) */
        const unsigned s = (last != NULL && (*last & 3u) < 3u) ? (*last & 3u) : TXSW_SRC_FIRST;
        return (uint8_t)(s | (by == TXSW_BY_PADDLE ? TXSW_SRC_LINE : 0u) | (cw ? TXSW_SRC_CW : 0u));
    }
    const uint8_t s = txsw_source_by(by, dah, cw);
    if (last != NULL)
        *last = (uint8_t)(s & 3u);
    return s;
}

txsw_key_fail_t txsw_key_failed(const txsw_op_t *ops, unsigned n, unsigned failed)
{
    if (failed >= n)
        return TXSW_KEY_DONE;
    for (unsigned i = 0; i < failed && i < TXSW_MAX_OPS; i++)
        if (ops[i].kind == TXSW_OP_PIN && ops[i].v != 0u)
            return TXSW_KEY_UNKEY;          /* a TX pin went high before it */
    return TXSW_KEY_REFUSE;
}

uint16_t txsw_count_add(uint16_t count, unsigned fails)
{
    const unsigned c = (unsigned)count + fails;
    return (uint16_t)(c > 0xffffu || c < fails ? 0xffffu : c);
}

txsw_tune_t txsw_tune_step(int on, int tx_on, int may_tune)
{
    if (on)
        return may_tune ? TXSW_TUNE_KEY : TXSW_TUNE_NONE;
    return (tx_on || may_tune) ? TXSW_TUNE_UNKEY : TXSW_TUNE_NONE;
}
/* HF step 10 from c: v[0] channel 1, v[1] channel 2.  -1 when it can't. */
int txsw_hf_cal(const txsw_row_t *r, uint8_t bi, const txsw_cal_t *c, uint8_t v[2])
{
    if (r == NULL || c == NULL || !c->ok || c->range > 1u || bi >= TXSW_LEVEL_SLOTS || c->level[bi] > TXSW_LEVEL_MAX)
        return -1;
    const txsw_power_t p = { .ok = 1u, .power = c->hf_power, .band_index = bi, .range = c->range,
                             .trim = c->trim[bi], .plus25 = 0u, .gain = TXSW_GAIN_KEYUP };
    const int step = txsw_stock_drive(r, TXSW_HF, &p);   /* 0x08045f54 */
    if (step < 0)
        return -1;
    const unsigned lvl = 2u * c->level[bi];               /* 0x080456ae: 0x2405d2d0 never set */
    const uint8_t fixed = (uint8_t)(lvl > 250u ? 250u : lvl);
    v[0] = r->dac_step_ch[TXSW_HF] == 1u ? (uint8_t)step : fixed;
    v[1] = r->dac_step_ch[TXSW_HF] == 1u ? fixed : (uint8_t)step;
    return 0;
}
/* VHF/UHF step 10 from c (tx-cal-2; static only, hardware-reference.md TX/RX sequence step 10):
 * ch1 0x08045590 with power ts+0x27, ch2 2 x TX level, 200 above 200 with range 1, cap 250. */
static int vu_cal(const txsw_row_t *r, uint8_t bi, const txsw_cal_t *c, uint8_t v[2])
{
    if (r == NULL || c == NULL || !c->ok || !c->vu_ok || c->range > 1u || bi >= TXSW_LEVEL_SLOTS
            || c->level[bi] > TXSW_LEVEL_MAX)
        return -1;
    const txsw_power_t p = { .ok = 1u, .power = c->vu_power, .band_index = bi, .range = c->range,
                             .trim = c->trim[bi], .plus25 = 0u, .gain = TXSW_GAIN_KEYUP };
    const int step = txsw_stock_drive(r, TXSW_VU, &p);
    if (step < 0)
        return -1;
    unsigned lvl = 2u * c->level[bi];
    if (lvl > 200u && c->range == 1u)
        lvl = 200u;
    const uint8_t fixed = (uint8_t)(lvl > 250u ? 250u : lvl);
    v[0] = r->dac_step_ch[TXSW_VU] == 1u ? (uint8_t)step : fixed;
    v[1] = r->dac_step_ch[TXSW_VU] == 1u ? fixed : (uint8_t)step;
    return 0;
}
unsigned txsw_cal_refused(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c)
{
    uint8_t v[2];
    const txsw_band_t b = txsw_band(r, hz);
    if (b == TXSW_HF)
        return txsw_hf_cal(r, band_index, c, v) < 0 ? 1u : 0u;
    if (b == TXSW_VU)
        return (!r->vu_confirm || vu_cal(r, band_index, c, v) < 0) ? 1u : 0u;
    return 0u;
}
/* step 10's two values at hz: v[0] channel 1, v[1] channel 2; -1 refused */
static int drive_vals(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c, uint8_t v[2])
{
    const txsw_band_t b = txsw_band(r, hz);
    if (b >= TXSW_BANDS || txsw_refused(r, hz) != TXSW_MAY_KEY || txsw_cal_refused(r, hz, band_index, c))
        return -1;
    return b == TXSW_HF ? txsw_hf_cal(r, band_index, c, v) : vu_cal(r, band_index, c, v);
}
static unsigned drive_put(const uint8_t v[2], txsw_op_t *ops)
{
    unsigned n = 0;
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v[0] >> 2));    /* 0x0806cf28: v>>2, v>>1, v */
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, (uint16_t)(v[0] >> 1));
    n = put(ops, n, TXSW_OP_DAC, 1, 0, 0, v[0]);
    n = put(ops, n, TXSW_OP_DAC, 2, 0, 0, v[1]);                     /* 0x0806cf58 */
    return n;
}
unsigned txsw_drive_cal(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c,
                        txsw_op_t *ops)
{
    uint8_t v[2];
    return drive_vals(r, hz, band_index, c, v) < 0 ? 0u : drive_put(v, ops);
}

/* bias-offset: the percent of the way to the unit's own 80 m value, one line a band. 0, the stock's bias, until the
 * owner says so; read on one PMR-171 of variant 2, range 1, so no other has a row. A host test build sets them with -D. */
#ifndef PMR171_BIAS_PCT_17M
#define PMR171_BIAS_PCT_17M 0u
#endif
#ifndef PMR171_BIAS_PCT_10M
#define PMR171_BIAS_PCT_10M 0u
#endif
static const txsw_bias_t bias_rows[] = {
    { TXSW_PMR171, 2u, 1u, 6u, PMR171_BIAS_PCT_17M },   /* 17 m */
    { TXSW_PMR171, 2u, 1u, 9u, PMR171_BIAS_PCT_10M },   /* 10 m */
};
_Static_assert(PMR171_BIAS_PCT_17M <= 100u && PMR171_BIAS_PCT_10M <= 100u, "bias-offset: at most the 80 m value");

uint8_t txsw_bias_pct(uint8_t model, uint8_t variant, uint8_t range, uint8_t band_index, uint8_t pick)
{
    for (unsigned i = 0; i < sizeof bias_rows / sizeof bias_rows[0]; i++) {
        const txsw_bias_t *b = &bias_rows[i];
        if (b->model != model || b->variant != variant || b->range != range || b->band_index != band_index)
            continue;
        const uint8_t pct = pick != 0u ? pick : b->pct;
        return pct > 100u ? 100u : pct;
    }
    return 0u;
}

uint8_t txsw_bias_lift(uint8_t own, uint8_t top, uint8_t pct)
{
    if (top <= own)
        return own;
    return (uint8_t)(own + (unsigned)(top - own) * (pct > 100u ? 100u : pct) / 100u);
}

unsigned txsw_drive_bias(const txsw_row_t *r, uint32_t hz, uint8_t band_index, const txsw_cal_t *c, uint8_t variant,
                         uint8_t pick, txsw_op_t *ops)
{
    uint8_t v[2], w[2];
    if (drive_vals(r, hz, band_index, c, v) < 0)
        return 0u;
    const uint8_t pct = txsw_band(r, hz) == TXSW_HF ? txsw_bias_pct(r->model, variant, c->range, band_index, pick) : 0u;
    if (pct != 0u && txsw_hf_cal(r, TXSW_BI_80M, c, w) == 0) {   /* 80 m's own not known: the band's own */
        const unsigned ch = r->dac_step_ch[TXSW_HF] == 1u ? 0u : 1u;
        const unsigned cap = c->range == 1u && band_index > 3u ? 200u : 250u;   /* txsw_stock_drive's for the index */
        const unsigned twice = 2u * v[ch];    /* one wrong 80 m trim can't take another band past the stock's own doubling */
        unsigned top = w[ch] < cap ? w[ch] : cap;
        if (top > twice)
            top = twice;
        v[ch] = txsw_bias_lift(v[ch], (uint8_t)top, pct);
    }
    return drive_put(v, ops);
}
void txsw_cal_check_fill(txsw_cal_check_t *o, const txsw_row_t *r, const txsw_cal_t *c,
                         uint32_t hz, uint8_t band_index, uint8_t plan, uint8_t status)
{
    txsw_cal_check_t k = { 0 };
    k.hz = hz;
    k.status = status;
    k.band_index = band_index;
    k.plan = plan;
    if (c != NULL) {
        k.ok = c->ok; k.range = c->range; k.hf_power = c->hf_power; k.vu_ok = c->vu_ok; k.vu_power = c->vu_power;
        for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++)
            k.trim[i] = c->trim[i];
        for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++)
            k.level[i] = c->level[i];
    }
    uint8_t v[2] = { 0, 0 };
    const txsw_band_t b = txsw_band(r, hz);
    const int got = b == TXSW_HF ? txsw_hf_cal(r, band_index, c, v) : b == TXSW_VU ? vu_cal(r, band_index, c, v) : -1;
    if (got == 0) {
        k.computed = 1u;
        k.dac[0] = v[0];
        k.dac[1] = v[1];
    }
    k.magic = TXSW_CHECK_MAGIC;
    *o = k;
}

unsigned txsw_unkey_rx(int rx_exp2, txsw_op_t *ops, unsigned n)
{
    if (rx_exp2 < 0)
        return n;
    const unsigned w = TXSW_EXP2_WRITE(rx_exp2), hi = TXSW_EXP2_HIGH(rx_exp2);
    for (unsigned b = 1u; b <= 4u; b++)       /* bits 1-4, low to high */
        if (w >> b & 1u)
            n = put(ops, n, TXSW_OP_EXP, 2, (uint8_t)b, 1, (uint16_t)(hi >> b & 1u));
    return n;
}
