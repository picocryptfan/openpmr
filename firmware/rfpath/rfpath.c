/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: receive band and filter switching (see rfpath.h).
 * Tables from docs/hardware-reference.md, in our own form.
 */
#include "rfpath.h"
#include <stddef.h>

#define KHZ(x) ((uint32_t)(x) * 1000u)

typedef struct { uint32_t below; uint8_t setting; } lpf_row_t;

/* Low-pass: the first row whose edge is above the frequency. */
static const lpf_row_t lpf_a_hi[] = {      /* A 2-3 */
    { KHZ(2700), 0 }, { KHZ(4600), 1 }, { KHZ(8000), 2 }, { KHZ(15000), 3 },
    { KHZ(22000), 4 }, { KHZ(30000), 5 }, { KHZ(70000), 6 }, { KHZ(108000), 7 } };
static const lpf_row_t lpf_a_lo[] = {      /* A 1 */
    { KHZ(2700), 0 }, { KHZ(4600), 1 }, { KHZ(8000), 2 }, { KHZ(15000), 3 },
    { KHZ(22000), 4 }, { KHZ(30000), 5 }, { KHZ(108000), 6 } };

/* Band-pass/path bank: edges shared, one pattern set per A. */
#define BPF_N 13
static const uint32_t bpf_below[BPF_N] = {
    KHZ(2700), KHZ(4000), KHZ(6000), KHZ(9000), KHZ(16000), KHZ(24000), KHZ(45000), KHZ(108000),
    KHZ(219000), KHZ(230000), KHZ(330000), KHZ(480000), KHZ(700000) };
static const uint16_t bpf_a_hi[BPF_N] = {
    0x040, 0x020, 0x0B0, 0x0D0, 0x141, 0x121, 0x1B1, 0x1D1, 0x342, 0x342, 0x3D2, 0x322, 0x3B2 };
static const uint16_t bpf_a_lo[BPF_N] = {
    0x080, 0x010, 0x070, 0x0E0, 0x281, 0x211, 0x271, 0x2E1, 0x382, 0x103, 0x3E2, 0x312, 0x372 };

/* Coils: a bank pair, then one coil of each of two pairs. */
static const uint8_t lpf_pairs[8][2] = {
    { 2, 0 }, { 3, 0 }, { 3, 1 }, { 2, 1 }, { 6, 4 }, { 7, 4 }, { 7, 5 }, { 6, 5 } };

rfp_status_t rfp_variant_a_from_inputs(uint16_t row0_inputs, uint8_t *a)
{
    static const uint8_t map[3] = { 2, 3, 1 };
    unsigned k = (row0_inputs >> 6) & 3u;
    if (a == NULL)
        return RFP_BADARG;
    if (k > 2)
        return RFP_BAD_VARIANT;
    *a = map[k];
    return RFP_OK;
}

rfp_status_t rfp_variant_a_read(expander_t *ex, uint8_t *a)
{
    uint16_t in = 0;
    if (a == NULL)
        return RFP_BADARG;
    if (expander_read_inputs(ex, RFP_EXP_VARIANT, &in) != EXP_OK)
        return RFP_IO;
    return rfp_variant_a_from_inputs(in, a);
}

int rfp_variant_known(const rfp_variant_t *v)
{
    return v != NULL && v->a >= 1 && v->a <= 3 && v->b <= 7 && v->region <= 4;
}

rfp_status_t rfp_variant_for(uint8_t a, uint8_t saved_model, uint8_t board_model, rfp_variant_t *v)
{
    if (v == NULL)
        return RFP_BADARG;
    v->a = a;
    v->b = saved_model <= 7 ? saved_model : board_model;
    v->region = 0;
    return rfp_variant_known(v) ? RFP_OK : RFP_BAD_VARIANT;
}

static uint8_t lpf_for(uint32_t hz, uint8_t a)
{
    const lpf_row_t *t = a > 1 ? lpf_a_hi : lpf_a_lo;
    size_t n = a > 1 ? sizeof lpf_a_hi / sizeof lpf_a_hi[0] : sizeof lpf_a_lo / sizeof lpf_a_lo[0];
    for (size_t i = 0; i < n; i++)
        if (t[i].below > hz)
            return t[i].setting;
    return RFP_LPF_LEAVE;
}

static uint8_t bpf_for(uint32_t hz, const rfp_variant_t *v, unsigned flags)
{
    int alt = (flags & (RFP_F_FLAG_E1EC | RFP_F_MODE5)) != 0;
    int b36 = v->b >= 3 && v->b <= 6;
    int wide = v->region == 4 || v->region == 0 || (v->b >= 3 && v->b <= 5);

    if (v->b == 0 && v->region == 4 && !(flags & RFP_F_FLAG_E1EC)
        && hz >= KHZ(225000) && hz <= KHZ(275000))
        return 7;
    if (b36 && hz >= KHZ(74000) && hz < KHZ(108000))
        return 9;
    if (wide && alt && hz >= KHZ(108000))
        return hz <= KHZ(230000) ? 9 : hz > KHZ(330000) ? 12 : 10;
    for (uint8_t i = 0; i < BPF_N; i++) {
        if (bpf_below[i] > hz) {
            if (v->a > 1 && hz >= KHZ(219000) && hz <= KHZ(320000))
                return 12;
            return i;
        }
    }
    return 0; /* above 700 MHz: entry 0, as the stock */
}

rfp_status_t rfp_target(uint32_t hz, const rfp_variant_t *v, unsigned flags, rfp_target_t *t)
{
    if (t == NULL)
        return RFP_BADARG;
    if (!rfp_variant_known(v))
        return RFP_BAD_VARIANT;
    t->lpf = lpf_for(hz, v->a);
    t->bpf_entry = bpf_for(hz, v, flags);
    t->exp7 = (v->a > 1 ? bpf_a_hi : bpf_a_lo)[t->bpf_entry];
    if (t->bpf_entry > 7)
        t->exp7 |= v->a > 2 ? 0x2000u : 0x0008u;
    t->exp3_write = !(v->b <= 2 && v->a <= 1);
    t->exp3 = 0;
    if (t->exp3_write) {
        if (hz > (v->a > 1 ? KHZ(74000) : KHZ(70000) - 1u))
            t->exp3 |= 1u << 2;
        if (flags & RFP_F_EXP3_BIT3)
            t->exp3 |= 1u << 3;
    }
    return RFP_OK;
}

unsigned rfp_lpf_coils(uint8_t setting, uint8_t coils[RFP_COILS])
{
    if (setting > 7 || coils == NULL)
        return 0;
    coils[0] = setting <= 3 ? 11 : 10;
    coils[1] = setting <= 3 ? 9 : 8;
    coils[2] = lpf_pairs[setting][0];
    coils[3] = lpf_pairs[setting][1];
    return RFP_COILS;
}

void rfp_init(rfp_state_t *s, expander_t *ex, void (*wait_ms)(void *ctx, unsigned ms), void *ctx)
{
    s->ex = ex;
    s->wait_ms = wait_ms;
    s->ctx = ctx;
    s->lpf = RFP_LPF_UNKNOWN;
    s->bpf = 0xFF;
    s->exp3 = 0xFF;
    s->changed = 0;
}

static rfp_status_t put(rfp_state_t *s, unsigned n, uint16_t mask, uint16_t value)
{
    expander_status_t r = expander_set(s->ex, n, mask, value);
    return r == EXP_OK ? RFP_OK : r == EXP_REFUSED_TX ? RFP_REFUSED : RFP_IO;
}

/* One coil: its number with the strobe high (driver enabled), strobe low, wait, high. */
static rfp_status_t pulse(rfp_state_t *s, uint8_t coil)
{
    rfp_status_t r = put(s, RFP_EXP_LPF, RFP_LPF_CODE | RFP_LPF_STROBE | RFP_LPF_ENABLE,
                         (uint16_t)((unsigned)coil << 12 | RFP_LPF_STROBE | RFP_LPF_ENABLE));
    if (r == RFP_OK)
        r = put(s, RFP_EXP_LPF, RFP_LPF_STROBE, 0);
    if (r != RFP_OK)
        return r;
    s->wait_ms(s->ctx, RFP_STROBE_MS);
    return put(s, RFP_EXP_LPF, RFP_LPF_STROBE, RFP_LPF_STROBE);
}

rfp_status_t rfp_apply(rfp_state_t *s, const rfp_target_t *t)
{
    rfp_status_t r = RFP_OK;
    if (s == NULL || t == NULL || s->ex == NULL || s->wait_ms == NULL)
        return RFP_BADARG;
    s->changed = 0;
    if (t->lpf != RFP_LPF_LEAVE && t->lpf != s->lpf) {
        uint8_t coils[RFP_COILS];
        if (rfp_lpf_coils(t->lpf, coils) != RFP_COILS)
            return RFP_BADARG;
        s->lpf = RFP_LPF_UNKNOWN;
        s->changed = 1;
        for (unsigned i = 0; i < RFP_COILS && r == RFP_OK; i++)
            r = pulse(s, coils[i]);
        if (r != RFP_OK) {
            put(s, RFP_EXP_LPF, RFP_LPF_STROBE, RFP_LPF_STROBE); /* never leave a coil driven */
            return r;
        }
        s->lpf = t->lpf;
    }
    if (t->bpf_entry != s->bpf) {
        s->bpf = 0xFF;
        s->changed = 1;
        r = put(s, RFP_EXP_BPF, RFP_BPF_MASK, t->exp7);
        if (r != RFP_OK)
            return r;
        s->bpf = t->bpf_entry;
    }
    if (t->exp3_write && (uint8_t)(t->exp3 >> 2) != s->exp3) {
        s->exp3 = 0xFF;
        s->changed = 1;
        r = put(s, RFP_EXP_LPF, RFP_EXP3_PATH, t->exp3);
        if (r != RFP_OK)
            return r;
        s->exp3 = (uint8_t)(t->exp3 >> 2);
    }
    return RFP_OK;
}

uint8_t rfp_lpf_setting(const rfp_state_t *s)
{
    return s == NULL ? RFP_LPF_UNKNOWN : s->lpf;
}

int rfp_would_change(const rfp_state_t *s, const rfp_target_t *t)
{
    if (s == NULL || t == NULL)
        return 1;
    return (t->lpf != RFP_LPF_LEAVE && t->lpf != s->lpf)
        || t->bpf_entry != s->bpf
        || (t->exp3_write && (uint8_t)(t->exp3 >> 2) != s->exp3);
}
