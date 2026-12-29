/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for txswitch: the PMR-171 row refuses while values are not known,
 * and a made-up fully known row gives the stock's steps in its order, by band
 * and PTT source, with the unkey's steps.  Values are made up.
 */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "txswitch.h"
#include "txpolicy.h"   /* txp_mode_t */
#include "vu_open.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int is(const txsw_op_t *o, uint8_t kind, uint8_t a, uint8_t b, uint8_t n, uint16_t v)
{
    return o->kind == kind && o->a == a && o->b == b && o->n == n && o->v == v;
}

/* gate-tidy: step 10 of every HF and VHF/UHF key-up as before the drive-steps gate was retired,
 * recorded from txsw_drive_cal at power steps 1, 5, 12 and 25 and with none: all five wrote the same
 * ops (288 compares, none differing).  cal: made-up calibration 0 or 1 (keyup_cal); vu: the PMR-171's
 * row with VHF/UHF confirmed; n 0: refused.  Ops: channel 1 v[0], v[1], v[2], then channel 2 v[3]. */
typedef struct { uint8_t cal, vu; uint32_t hz; uint8_t bi, n; uint16_t v[4]; } keyup_row_t;
static const keyup_row_t keyup_table[] = {
    { 0, 0,   1900000u,  0, 4, {  20,  40,  80,  96 } },
    { 0, 0,   3600000u,  1, 4, {  22,  44,  88,  98 } },
    { 0, 0,   7100000u,  2, 4, {  24,  48,  96, 102 } },
    { 0, 0,  10120000u,  3, 4, {  26,  52, 104, 106 } },
    { 0, 0,  14200000u,  4, 4, {  28,  56, 112,  54 } },
    { 0, 0,  18100000u,  5, 4, {  30,  60, 120,  56 } },
    { 0, 0,  21200000u,  6, 4, {  32,  64, 128,  57 } },
    { 0, 0,  24900000u,  7, 4, {  34,  68, 136,  59 } },
    { 0, 0,  28500000u,  8, 4, {  36,  72, 144,  60 } },
    { 0, 0,  50200000u,  9, 4, {  38,  76, 152,  62 } },
    { 0, 0,   1900000u, 10, 4, {  40,  80, 160,  63 } },
    { 0, 0,   3600000u, 11, 4, {  42,  84, 168,  65 } },
    { 0, 0,   7100000u, 12, 4, {  44,  88, 176,  66 } },
    { 0, 0,  10120000u, 13, 4, {  46,  92, 184,  68 } },
    { 0, 0,  14200000u, 14, 4, {  48,  96, 192,  69 } },
    { 0, 0,  18100000u, 15, 4, {  50, 100, 200,  71 } },
    { 0, 0, 145500000u, 11, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 12, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 13, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 14, 0, {   0,   0,   0,   0 } },
    { 0, 0, 145500000u, 15, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 11, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 12, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 13, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 14, 0, {   0,   0,   0,   0 } },
    { 0, 0, 435000000u, 15, 0, {   0,   0,   0,   0 } },
    { 0, 1, 145500000u, 11, 4, {  59, 118, 236, 168 } },
    { 0, 1, 145500000u, 12, 4, {  62, 125, 250, 176 } },
    { 0, 1, 145500000u, 13, 4, {  62, 125, 250, 184 } },
    { 0, 1, 145500000u, 14, 4, {  62, 125, 250, 192 } },
    { 0, 1, 145500000u, 15, 4, {  62, 125, 250, 200 } },
    { 0, 1, 435000000u, 11, 4, {  59, 118, 236, 168 } },
    { 0, 1, 435000000u, 12, 4, {  62, 125, 250, 176 } },
    { 0, 1, 435000000u, 13, 4, {  62, 125, 250, 184 } },
    { 0, 1, 435000000u, 14, 4, {  62, 125, 250, 192 } },
    { 0, 1, 435000000u, 15, 4, {  62, 125, 250, 200 } },
    { 1, 0,   1900000u,  0, 4, {  35,  70, 140, 236 } },
    { 1, 0,   3600000u,  1, 4, {  36,  72, 144, 232 } },
    { 1, 0,   7100000u,  2, 4, {  37,  74, 148, 228 } },
    { 1, 0,  10120000u,  3, 4, {  38,  76, 152, 224 } },
    { 1, 0,  14200000u,  4, 4, {  39,  78, 156, 110 } },
    { 1, 0,  18100000u,  5, 4, {  40,  80, 160, 108 } },
    { 1, 0,  21200000u,  6, 4, {  41,  82, 164, 106 } },
    { 1, 0,  24900000u,  7, 4, {  42,  84, 168, 104 } },
    { 1, 0,  28500000u,  8, 4, {  43,  86, 172, 102 } },
    { 1, 0,  50200000u,  9, 4, {  44,  88, 176, 100 } },
    { 1, 0,   1900000u, 10, 4, {  45,  90, 180,  99 } },
    { 1, 0,   3600000u, 11, 4, {  46,  92, 184,  97 } },
    { 1, 0,   7100000u, 12, 4, {  47,  94, 188,  95 } },
    { 1, 0,  10120000u, 13, 4, {  48,  96, 192,  93 } },
    { 1, 0,  14200000u, 14, 4, {  49,  98, 196,  91 } },
    { 1, 0,  18100000u, 15, 4, {  50, 100, 200,  89 } },
    { 1, 0, 145500000u, 11, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 12, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 13, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 14, 0, {   0,   0,   0,   0 } },
    { 1, 0, 145500000u, 15, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 11, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 12, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 13, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 14, 0, {   0,   0,   0,   0 } },
    { 1, 0, 435000000u, 15, 0, {   0,   0,   0,   0 } },
    { 1, 1, 145500000u, 11, 4, {  32,  64, 128, 184 } },
    { 1, 1, 145500000u, 12, 4, {  34,  68, 136, 188 } },
    { 1, 1, 145500000u, 13, 4, {  28,  56, 112, 192 } },
    { 1, 1, 145500000u, 14, 4, {  26,  52, 104, 196 } },
    { 1, 1, 145500000u, 15, 4, {  24,  48,  96, 200 } },
    { 1, 1, 435000000u, 11, 4, {  32,  64, 128, 184 } },
    { 1, 1, 435000000u, 12, 4, {  34,  68, 136, 188 } },
    { 1, 1, 435000000u, 13, 4, {  28,  56, 112, 192 } },
    { 1, 1, 435000000u, 14, 4, {  26,  52, 104, 196 } },
    { 1, 1, 435000000u, 15, 4, {  24,  48,  96, 200 } },
};
/* the image's own switch, a band each */
#define V2  ((PMR171_VU_OPEN & VU_2M_SB) ? 1u : 0u)
#define V70 ((PMR171_VU_OPEN & (VU_70_FM | VU_70_SB)) ? 1u : 0u)
static txsw_cal_t keyup_cal(unsigned k)
{
    txsw_cal_t c = { .ok = 1u, .vu_ok = 1u, .range = (uint8_t)k, .hf_power = k ? 47u : 23u, .vu_power = k ? 38u : 35u };
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++)
        c.trim[i] = (uint8_t)(k ? 120u - 2u * i : 95u + 3u * i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++)
        c.level[i] = (uint8_t)(k ? 70u + 2u * i : 40u + 4u * i);
    return c;
}

/* tx-dots: receive has one exp 2 state with or without a key-up before it. Boot's receive word at 7.165 MHz is
 * 0x1848 (bit 3 high to 174 MHz, the stock's records, docs/reports/rx-bandsel.md), 0x1850 at 435 MHz; the
 * unkey drops bits 3 and 4, then txsw_unkey_rx writes the receive band bits again. */
static uint16_t exp2_apply(uint16_t w, const txsw_op_t *ops, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        if (ops[i].kind == TXSW_OP_EXP && ops[i].a == 2u) {
            const uint16_t m = (uint16_t)(((1u << ops[i].n) - 1u) << ops[i].b);
            w = (uint16_t)((w & ~m) | (((unsigned)ops[i].v << ops[i].b) & m));
        }
    return w;
}

static void test_unkey_rx(void)
{
    txsw_op_t ops[TXSW_MAX_OPS];
    txsw_row_t r;
    memset(&r, 0, sizeof r);
    r.exp2_bits[0] = 3u;
    r.exp2_bits[1] = 4u;
    static const struct { uint16_t boot; int rx; unsigned more; } c[] = {
        { 0x1848, TXSW_EXP2(0x18u, 0x08u), 2u },    /* 7.165 MHz: bit 3 high */
        { 0x1850, TXSW_EXP2(0x18u, 0x10u), 2u },    /* 435 MHz: bit 4 high */
        { 0x184a, TXSW_EXP2(0x1eu, 0x0au), 4u },    /* the 4-bit code (variant B 3): bits 1 and 3 */
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        unsigned n = txsw_unkey(&r, 0, ops);
        CHECK(exp2_apply(c[i].boot, ops, n) == (uint16_t)(c[i].boot & ~0x18u), "tx-dots: the unkey drops bits 3 and 4");
        const unsigned m = txsw_unkey_rx(c[i].rx, ops, n);
        CHECK(m == n + c[i].more, "tx-dots: one op per receive band bit");
        CHECK(exp2_apply(c[i].boot, ops, m) == c[i].boot, "tx-dots: after the unkey, exp 2 as boot left it");
    }
    CHECK(txsw_unkey_rx(-1, ops, 5u) == 5u, "tx-dots: no receive word: nothing added");
    CHECK(6u + 12u + 4u + 1u <= TXSW_MAX_OPS, "tx-dots: the longest unkey fits");
}

int main(void)
{
    test_unkey_rx();
    txsw_op_t ops[TXSW_MAX_OPS];
    const txsw_row_t *p = txsw_row(TXSW_PMR171, 1);
    CHECK(p != NULL, "PMR-171 row");
    /* tx-vu: VHF/UHF's drive not confirmed is its own refusal (TXR_VU_UNKNOWN); HF and no path are not */
    /* vu-70fm-open: as it ships neither band's; with the switch (PMR171_VU_OPEN) the open band's is, and only that */
    CHECK(p->vu_confirm == (V2 | V70 << 1), "the row's confirm bits: %u", p->vu_confirm);
    CHECK(txsw_vu_unknown(p, 146520000u) == !V2 && txsw_vu_unknown(p, 446000000u) == !V70
          && txsw_vu_unknown(p, 144200000u) == !V2, "VHF/UHF: drive not confirmed");
    /* fix-333-2: V/UHF keys in FM only; HF, no path and no row are not this rule's */
    /* vu-join: by the table (vu_modes), band by band and mode by mode: a mode opened there changes its line here */
#ifndef TXSW_VU_2M_OPEN
#define TXSW_VU_2M_OPEN 0u     /* vu-2m-drive: test_txswitch_2m opens 2 m's other modes, in a build of its own */
#endif
#ifndef TXSW_VU_70_OPEN
#define TXSW_VU_70_OPEN 0u     /* vu-70-side: and test_txswitch_70 70 cm's */
#endif
    static const struct { uint32_t lo, hi; uint8_t open; } vu[] = { { 144000000u, 148000000u, 1u << TXP_MODE_FM | TXSW_VU_2M_OPEN },
                                                                    { 430000000u, 450000000u, 1u << TXP_MODE_FM | TXSW_VU_70_OPEN } };
    for (unsigned b = 0; b < 2u; b++)
        for (unsigned m = 0; m <= TXP_MODE_COUNT; m++) {
            const unsigned no = m == TXP_MODE_COUNT || !(vu[b].open & (1u << m)) ? 1u : 0u;
            for (uint32_t f = vu[b].lo; f <= vu[b].hi; f += 250000u)
                CHECK(txsw_vu_mode_refused(p, f, (uint8_t)m) == no, "%u Hz, mode %u: %u", f, m, no);
            CHECK(txsw_vu_mode_refused_span(p, vu[b].lo, vu[b].hi, (uint8_t)m) == no
                  && txsw_vu_mode_refused_span(p, vu[b].hi, vu[b].lo, (uint8_t)m) == no, "band %u, mode %u: over the band", b, m);
        }
    CHECK(txsw_vu_mode_refused(p, 146520000u, 255u) == 1u, "a mode number out of range is refused");
    /* vu-70-mend: the SWR sweep stays shut there, in the builds that open the bands' modes too */
    for (unsigned b = 0; b < 2u; b++)
        CHECK(txsw_vu_sweep_refused(p, vu[b].lo, vu[b].hi) && txsw_vu_sweep_refused(p, vu[b].hi, vu[b].lo) && txsw_vu_sweep_refused(p, vu[b].lo, vu[b].lo), "band %u: the sweep", b);
    CHECK(txsw_vu_sweep_refused(p, 100000000u, 200000000u) && !txsw_vu_sweep_refused(p, 1800000u, 54000000u) && !txsw_vu_sweep_refused(NULL, 144000000u, 148000000u), "the sweep: across 2 m, and HF");
    for (unsigned i = 0; i < p->n_paths; i++)
        if (p->path[i].band == TXSW_VU)
            CHECK(!txsw_vu_mode_refused(p, p->path[i].lo_hz, TXP_MODE_FM) && !txsw_vu_mode_refused(p, p->path[i].hi_hz, TXP_MODE_FM)
                  && txsw_vu_mode_refused(p, p->path[i].lo_hz, TXP_MODE_USB) && txsw_vu_mode_refused(p, p->path[i].hi_hz, TXP_MODE_USB),
                  "path %u: the table has a row for all of it", i);
    txsw_row_t other = *p;
    other.model = 5u;
    CHECK(txsw_vu_mode_refused(&other, 146520000u, TXP_MODE_FM) == 1u && txsw_vu_mode_refused(&other, 7240000u, TXP_MODE_USB) == 0u,
          "a model with no row in the table keys no mode on V/UHF");
    CHECK(txsw_vu_mode_refused(p, 7240000u, TXP_MODE_USB) == 0u && txsw_vu_mode_refused(p, 50200000u, TXP_MODE_USB) == 0u
          && txsw_vu_mode_refused(NULL, 146520000u, TXP_MODE_USB) == 0u, "HF and no row: not the V/UHF mode rule");
    /* fix-333-11: over a span (the SWR sweep's): one crossing 2 m with both ends off V/UHF is refused off FM */
    CHECK(txsw_vu_mode_refused_span(p, 100000000u, 200000000u, TXP_MODE_CW) == 1u
          && txsw_vu_mode_refused_span(p, 200000000u, 100000000u, TXP_MODE_CW) == 1u
          && txsw_vu_mode_refused_span(p, 100000000u, 500000000u, TXP_MODE_FM) == 0u
          && txsw_vu_mode_refused_span(p, 7000000u, 54000000u, TXP_MODE_CW) == 0u
          && txsw_vu_mode_refused_span(NULL, 100000000u, 200000000u, TXP_MODE_CW) == 0u, "VHF/UHF mode rule over a span");
    CHECK(txsw_vu_unknown(p, 50200000u) == 0u && txsw_vu_unknown(p, 7240000u) == 0u
          && txsw_vu_unknown(p, 600000000u) == 0u && txsw_vu_unknown(NULL, 146520000u) == 0u, "HF, no path: not this reason");
    {
        txsw_row_t v = *p;
        v.vu_confirm = 1u;
        v.known |= 1u << TXSW_K_DAC_VU;
        CHECK(txsw_vu_unknown(&v, 146520000u) == 0u, "VHF/UHF confirmed: not refused here");
        v.known &= ~(1u << TXSW_K_DAC_VU);
        CHECK(txsw_vu_unknown(&v, 146520000u) == 1u, "confirmed without the values: still refused");
    }
    CHECK(txsw_row(5, 0) == NULL, "no row for another model");
    /* vu-exp2: the stock's exp 2 writes at a key-up by branch and band, V3.7.7 0x0806e09c (stock-377-4 § 2).
     * w the bits written, h those high (exp 2 bits 1-4); index: 0x0804591c's band index, region ts+0x5b9 */
    {
        static const struct { uint8_t id, a; uint32_t hz; uint8_t index, region; int code; const char *what; } t[] = {
            /* default (id 63 not 3, not id 63 <= 2 with A <= 1): MHz <= 174 bits 3 on, 4 off (0x0806e0e0-0x0806e0f6) */
            { 6, 2,   1900000u,  0, 0xff, TXSW_EXP2(0x18, 0x08), "default 160 m" },
            { 6, 2,   7100000u,  3, 0xff, TXSW_EXP2(0x18, 0x08), "default 40 m" },
            { 6, 2,  14200000u,  5, 0xff, TXSW_EXP2(0x18, 0x08), "default 20 m" },
            { 6, 2,  28500000u,  9, 0xff, TXSW_EXP2(0x18, 0x08), "default 10 m" },
            { 6, 2,  50100000u, 10, 0xff, TXSW_EXP2(0x18, 0x08), "default 6 m" },
            { 6, 2,  70200000u, 14, 0xff, TXSW_EXP2(0x18, 0x08), "default 4 m" },
            { 6, 2, 145000000u, 12, 0xff, TXSW_EXP2(0x18, 0x08), "default 2 m" },
            { 6, 2, 174999999u, 12, 0xff, TXSW_EXP2(0x18, 0x08), "default 174 MHz" },
            /* above 174 MHz bit 3 off, 4 on (0x0806e146-0x0806e158) */
            { 6, 2, 175000000u, 12, 0xff, TXSW_EXP2(0x18, 0x10), "default 175 MHz" },
            { 6, 2, 435000000u, 13, 0xff, TXSW_EXP2(0x18, 0x10), "default 70 cm" },
            { 4, 1, 435000000u, 13, 0xff, TXSW_EXP2(0x18, 0x10), "default (id 63 4, A 1) 70 cm" },
            { 0, 2,   7100000u,  3, 0xff, TXSW_EXP2(0x18, 0x08), "default (id 63 0, A 2) 40 m" },
            { 8, 3, 145000000u, 12, 0xff, TXSW_EXP2(0x18, 0x08), "default (id 63 8, A 3) 2 m" },
            /* V3 (id 63 3): bits 1-4 by a code of whole MHz (0x0806e11e-0x0806e16c, 0x0806e18c-0x0806e1ba) */
            { 3, 2,   7100000u,  3, 0xff, TXSW_EXP2(0x1e, 0x00), "V3 40 m: code 0" },
            { 3, 1,  50100000u, 10, 0xff, TXSW_EXP2(0x1e, 0x00), "V3 6 m: code 0" },
            { 3, 2,  70999999u, 14, 0xff, TXSW_EXP2(0x1e, 0x00), "V3 70 MHz: code 0" },
            { 3, 2,  71000000u, 14, 0xff, TXSW_EXP2(0x1e, 0x14), "V3 71 MHz: bits 2, 4" },
            { 3, 2, 134999999u, 12, 0xff, TXSW_EXP2(0x1e, 0x14), "V3 134 MHz: bits 2, 4" },
            { 3, 2, 135000000u, 12, 0xff, TXSW_EXP2(0x1e, 0x0c), "V3 135 MHz: bits 2, 3" },
            { 3, 2, 145000000u, 12, 0xff, TXSW_EXP2(0x1e, 0x0c), "V3 2 m: bits 2, 3" },
            { 3, 3, 174999999u, 12, 0xff, TXSW_EXP2(0x1e, 0x0c), "V3 174 MHz: bits 2, 3" },
            { 3, 2, 175000000u, 12, 0xff, TXSW_EXP2(0x1e, 0x0a), "V3 175 MHz: bits 1, 3" },
            { 3, 2, 299999999u, 12, 0xff, TXSW_EXP2(0x1e, 0x0a), "V3 299 MHz: bits 1, 3" },
            { 3, 2, 300000000u, 13, 0xff, TXSW_EXP2(0x1e, 0x12), "V3 300 MHz: bits 1, 4" },
            { 3, 2, 435000000u, 13, 0xff, TXSW_EXP2(0x1e, 0x12), "V3 70 cm: bits 1, 4" },
            /* X (id 63 <= 2, A <= 1): bit 1 on, then 0x08050298 false bits 3 on, 4 off, true 3 off, 4 on */
            { 2, 1,   7100000u,  3, 0xff, TXSW_EXP2(0x1a, 0x0a), "X 40 m: bits 1, 3" },
            { 0, 1,  50100000u, 10, 0xff, TXSW_EXP2(0x1a, 0x0a), "X 6 m: bits 1, 3" },
            { 1, 1, 145000000u, 12, 0xff, TXSW_EXP2(0x1a, 0x0a), "X 2 m (index 12): bits 1, 3" },
            { 2, 1, 435000000u, 13, 0xff, TXSW_EXP2(0x1a, 0x12), "X 70 cm (index 13): bits 1, 4" },
            { 2, 1,  70200000u, 14,    0, TXSW_EXP2(0x1a, 0x12), "X index 14, region 0: bits 1, 4" },
            { 2, 1, 435000000u, 15,    4, TXSW_EXP2(0x1a, 0x12), "X index 15, region 4: bits 1, 4" },
            { 2, 1,  70200000u, 14,    1, TXSW_EXP2(0x1a, 0x0a), "X index 14, region 1: bits 1, 3" },
            { 2, 1, 435000000u, 16,    0, TXSW_EXP2(0x1a, 0x0a), "X index 16, region 0: bits 1, 3" },
            { 2, 1,  70200000u, 14, 0xff, -1, "X index 14, region not known: not known" },
            { 2, 1, 435000000u, 15, 0xff, -1, "X index 15, region not known: not known" },
            /* outside the stock's ranges */
            { 6, 0,  14200000u,  5, 0xff, -1, "A 0" }, { 6, 4, 14200000u, 5, 0xff, -1, "A 4" },
            { 9, 2,  14200000u,  5, 0xff, -1, "id 63 9" },
        };
        for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
            const int got = txsw_exp2_stock(t[i].id, t[i].a, t[i].hz, t[i].index, t[i].region);
            CHECK(got == t[i].code, "exp 2, %s: 0x%x, want 0x%x", t[i].what, (unsigned)got, (unsigned)t[i].code);
        }
        /* cat25-regionx: the region from ours' plan (0 ALL, 1-3 ITU_R1-3, the stock's numbers), id 63 3 and 5
         * forced to ALL (V3.7.2 0x0804a274-0x0804a29a), AIR (4) kept, above 4 not known */
        for (uint8_t p = 0; p <= 4u; p++) {
            CHECK(txsw_region_stock(0, p) == p && txsw_region_stock(2, p) == p && txsw_region_stock(6, p) == p,
                  "region from plan %u: kept", p);
            CHECK(txsw_region_stock(3, p) == 0u, "region, id 63 3, plan %u: forced to ALL", p);
            CHECK(txsw_region_stock(5, p) == 0u, "region, id 63 5, plan %u: forced to ALL", p);
        }
        CHECK(txsw_region_stock(2, 5) == TXSW_REGION_NONE && txsw_region_stock(1, 0xfe) == TXSW_REGION_NONE,
              "region from plan 5, 0xfe: not known");
        CHECK(txsw_region_stock(3, 9) == 0u && txsw_region_stock(5, 0xff) == 0u, "region, id 63 3, 5: forced, any plan");
        /* branch X at each plan and band index 12-16: bit 4 at 13, at 14-15 only for ALL (plan 0), else bit 3 */
        static const uint8_t x4[5][5] = {   /* [plan 0-4][index 12-16]: 1 bits 1, 4; 0 bits 1, 3 */
            { 0, 1, 1, 1, 0 }, { 0, 1, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 1, 1, 1, 0 } };
        for (uint8_t id = 0; id <= 2u; id++)
            for (uint8_t p = 0; p <= 4u; p++)
                for (uint8_t ix = 12; ix <= 16u; ix++) {
                    const int got = txsw_exp2_stock(id, 1, 435000000u, ix, txsw_region_stock(id, p));
                    const int want = x4[p][ix - 12u] ? TXSW_EXP2(0x1a, 0x12) : TXSW_EXP2(0x1a, 0x0a);
                    CHECK(got == want, "X id 63 %u, plan %u, index %u: 0x%x, want 0x%x", id, p, ix,
                          (unsigned)got, (unsigned)want);
                }
        /* the forced models never take branch X: V3 and default by MHz alone, whatever the plan */
        for (uint8_t p = 0; p <= 3u; p++) {
            CHECK(txsw_exp2_stock(3, 1, 435000000u, 14, txsw_region_stock(3, p)) == TXSW_EXP2(0x1e, 0x12),
                  "V3 70 cm, plan %u", p);
            CHECK(txsw_exp2_stock(5, 1, 70200000u, 14, txsw_region_stock(5, p)) == TXSW_EXP2(0x18, 0x08),
                  "default (id 63 5) 4 m, plan %u", p);
        }
        /* the key path writes them with the pin, in the stock's order; none when not known */
        unsigned n1 = txsw_key_path_x(p, 14200000u, 0, TXSW_EXP2(0x18, 0x08), ops), e = 0;
        for (unsigned i = 0; i < n1; i++) e += ops[i].kind == TXSW_OP_EXP && ops[i].a == 2;
        CHECK(e == 2 && n1 >= 2 && is(&ops[n1 - 3], TXSW_OP_EXP, 2, 3, 1, 1) && is(&ops[n1 - 2], TXSW_OP_EXP, 2, 4, 1, 0),
              "key path, default 20 m: exp 2 bit 3 on, bit 4 off (%u)", e);
        unsigned n0 = txsw_key_path_x(p, 14200000u, 0, -1, ops); e = 0;
        for (unsigned i = 0; i < n0; i++) e += ops[i].kind == TXSW_OP_EXP && ops[i].a == 2;
        CHECK(e == 0 && n0 + 2 == n1, "key path, not known: no exp 2 write (%u)", e);
        n1 = txsw_key_path_x(p, 14200000u, 0, TXSW_EXP2(0x1e, 0x00), ops);
        CHECK(n1 == n0 + 4 && is(&ops[n1 - 5], TXSW_OP_EXP, 2, 2, 1, 0) && is(&ops[n1 - 4], TXSW_OP_EXP, 2, 1, 1, 0)
              && is(&ops[n1 - 3], TXSW_OP_EXP, 2, 4, 1, 0) && is(&ops[n1 - 2], TXSW_OP_EXP, 2, 3, 1, 0),
              "key path, V3 20 m: bits 2, 1, 4, 3 off (0x0806e18c-0x0806e1ba) (%u)", n1);
        n1 = txsw_key_path_x(p, 14200000u, 0, TXSW_EXP2(0x1a, 0x0a), ops);
        CHECK(n1 == n0 + 3 && is(&ops[n1 - 4], TXSW_OP_EXP, 2, 1, 1, 1) && is(&ops[n1 - 3], TXSW_OP_EXP, 2, 3, 1, 1)
              && is(&ops[n1 - 2], TXSW_OP_EXP, 2, 4, 1, 0), "key path, X 20 m: bits 1, 3 on, 4 off (%u)", n1);
        txsw_row_t no = *p;
        no.exp2_stock = 0u;
        CHECK(txsw_key_path_x(&no, 14200000u, 0, TXSW_EXP2(0x18, 0x08), ops) == n0, "a row without the stock's exp 2: none");
    }
    /* vu-exp2: TUNE and the paddle keep the last key-up's PTT source (no ts+0x1c write, keyup-exp-3) */
    {
        uint8_t last = TXSW_SRC_FIRST;
        CHECK(txsw_source_last(&last, TXSW_BY_PADDLE, 0, 1) == (1u | TXSW_SRC_LINE | TXSW_SRC_CW)
              && txsw_source_last(&last, TXSW_BY_TUNE, 0, 0) == 1u, "before any key-up: the mic's 1");
        CHECK(txsw_source_last(&last, TXSW_BY_CAT, 0, 0) == TXSW_SRC_CAT && last == TXSW_SRC_CAT, "CAT: 2, kept");
        CHECK(txsw_source_last(&last, TXSW_BY_TUNE, 1, 0) == TXSW_SRC_CAT
              && txsw_source_last(&last, TXSW_BY_PADDLE, 1, 0) == (TXSW_SRC_CAT | TXSW_SRC_LINE) && last == TXSW_SRC_CAT,
              "after CAT: TUNE and the paddle 2 (exp 1 bits 8-10 not written), whatever dah reads");
        unsigned n = txsw_key_path(p, 7100000u, txsw_source_last(&last, TXSW_BY_TUNE, 0, 0), ops), w = 0;
        for (unsigned i = 0; i < n; i++) w += ops[i].kind == TXSW_OP_EXP && ops[i].a == 1;
        CHECK(n > 0u && w == 0u, "TUNE after CAT: no exp 1 write (%u)", w);
        CHECK(txsw_source_last(&last, TXSW_BY_LINE, 1, 0) == (1u | TXSW_SRC_LINE) && last == 1u
              && txsw_source_last(&last, TXSW_BY_TUNE, 0, 0) == 1u, "after the mic: 1");
        n = txsw_key_path(p, 7100000u, txsw_source_last(&last, TXSW_BY_TUNE, 0, 0), ops);
        CHECK(n > 0u && is(&ops[n - 1], TXSW_OP_EXP, 1, 8, 3, 7), "TUNE after the mic: exp 1 bits 8-10 7");
        CHECK(txsw_source_last(&last, TXSW_BY_VOX, 1, 0) == TXSW_SRC_CAT && last == TXSW_SRC_CAT
              && txsw_source_last(&last, TXSW_BY_PADDLE, 0, 0) == (TXSW_SRC_CAT | TXSW_SRC_LINE), "after VOX: 2");
        CHECK(txsw_source_last(&last, TXSW_BY_OTHER, 0, 0) == 0u && last == 0u
              && txsw_source_last(&last, TXSW_BY_TUNE, 1, 0) == 0u, "after a link or an app: ours' 0");
        CHECK(txsw_source_last(NULL, TXSW_BY_TUNE, 0, 0) == TXSW_SRC_FIRST, "no store: the mic's 1");
    }
    /* HF filled since 8 Dec 2026 (the computed values matched the stock's keyed read); VHF/UHF not yet */
    CHECK(txsw_missing(p, 7100000u) == 0u, "HF: every entry filled");
    CHECK(txsw_missing(p, 145500000u) & 1u << TXSW_K_DAC_VU, "VHF/UHF values not known");
    CHECK(txsw_key_path(p, 7100000u, 1, ops) != 0u, "HF: the key path runs");
    CHECK(txsw_key_path(p, 145500000u, 1, ops) == 0u && txsw_drive(p, 145500000u, ops) == 0u, "VHF/UHF: nothing switches");
    CHECK(txsw_missing(NULL, 7100000u) == (1u << TXSW_K_COUNT) - 1u, "no row: all missing");
    CHECK(txsw_key_path(NULL, 7100000u, 1, ops) == 0u && txsw_unkey(NULL, 1, ops) == 0u, "no row: nothing");

    /* the PMR-171's unkey now: the safe steps, then codes 6, 4 and the strobe high (tx-cal-2) */
    unsigned n = txsw_unkey(p, 1, ops);
    CHECK(n == 18u, "unkey steps %u", n);   /* keyup-exp-2: a pulse per code (0x0805cd1e-0x0805cd26); keyup-exp-3: bit 12 */
    CHECK(is(&ops[6], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 6) && is(&ops[8], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[9], TXSW_OP_WAIT, 0, 0, 0, 11) && is(&ops[10], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[11], TXSW_OP_EXP, 6, 12, 1, 1)
          && is(&ops[12], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[13], TXSW_OP_EXP, 6, 0, 4, 4) && is(&ops[14], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[15], TXSW_OP_WAIT, 0, 0, 0, 11) && is(&ops[16], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[17], TXSW_OP_EXP, 6, 12, 1, 1),
          "exp 6 bit 12, bits 0-3 to 6, pulse, bit 12, then the same for 4 (0x0805cc0c, 0x0805cc5c)");
    CHECK(is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 0) && is(&ops[1], TXSW_OP_DAC, 2, 0, 0, 0), "DACs 0 first");
    CHECK(is(&ops[2], TXSW_OP_PIN, 1, 1, 0, 0), "PB1 low");
    CHECK(is(&ops[3], TXSW_OP_PIN, 0, 9, 0, 0), "PA9 low");
    CHECK(is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 0) && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0), "exp 2 bits 3, 4 low");

    txsw_row_t r = *p;                      /* made up: every entry known */
    r.known = (1u << TXSW_K_COUNT) - 1u;
    r.vu_confirm = 0u;                      /* whatever the image's switch: a bit a band is looked at below */
    r.dac_bias_ch = 2; r.dac_drive_ch = 1;
    r.dac_bias[TXSW_HF] = 100; r.dac_drive[TXSW_HF] = 200;
    r.dac_bias[TXSW_VU] = 30; r.dac_drive[TXSW_VU] = 240;
    CHECK(txsw_missing(&r, 7100000u) == 0u && txsw_missing(&r, 145500000u) == 0u, "all known: may key");
    CHECK(txsw_band(&r, 7100000u) == TXSW_HF && txsw_band(&r, 145500000u) == TXSW_VU, "bands");

    /* the paths (docs/reports/tx-split.md): each range keys the stock's pin, each edge, the gaps refused */
    static const struct { uint32_t hz; int band; } at[] = {
        { 135700u, TXSW_HF }, { 7100000u, TXSW_HF }, { 50100000u, TXSW_HF }, { 73999999u, TXSW_HF },
        { 74000000u, -1 }, { 100000000u, -1 }, { 117999999u, -1 },
        { 118000000u, TXSW_VU }, { 145500000u, TXSW_VU }, { 225000000u, TXSW_VU },
        { 225000001u, -1 }, { 250000000u, -1 }, { 299999999u, -1 },
        { 300000000u, TXSW_VU }, { 435000000u, TXSW_VU }, { 520000000u, TXSW_VU },
        { 520000001u, -1 }, { 1000000000u, -1 }, { 0xffffffffu, -1 },
    };
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        const uint32_t hz = at[i].hz;
        const unsigned long f = hz;
        if (at[i].band < 0) {
            CHECK(txsw_refused(&r, hz) == TXSW_NO_PATH && txsw_band(&r, hz) == TXSW_BANDS, "%lu Hz: no path", f);
            CHECK(txsw_key_path(&r, hz, 1, ops) == 0u && txsw_drive(&r, hz, ops) == 0u, "%lu Hz: nothing switches", f);
            CHECK(txsw_refused(p, hz) == TXSW_NO_PATH, "%lu Hz: the path's reason first", f);
        } else {
            const int hf = at[i].band == TXSW_HF;
            n = txsw_key_path(&r, hz, 1, ops);   /* keyup-exp-2: not CW, the strobe pulsed first (0x0805cc52) */
            CHECK(txsw_refused(&r, hz) == TXSW_MAY_KEY && n == 10u && is(&ops[6], TXSW_OP_PIN, hf ? 1 : 0, hf ? 1 : 9, 0, 1)
                  && txsw_drive(&r, hz, ops) == 4u, "%lu Hz: %s", f, hf ? "PB1" : "PA9");
            CHECK(txsw_refused(p, hz) == (hf || (hz < 300000000u ? V2 : V70) ? TXSW_MAY_KEY : TXSW_NOT_KNOWN), "%lu Hz: the PMR-171's row: %s", f,
                  hf ? "HF may key (filled 8 Dec 2026)" : "VHF/UHF values not known, or its band open");
        }
    }

    CHECK(p->hf_vu_pin == 0u, "the PMR-171's row: no PA9 on an HF key-up (V3.7.7, 0x08095d22)");
    n = txsw_key_path(&r, 7100000u, 1u | TXSW_SRC_LINE | TXSW_SRC_CW, ops);   /* keyup-exp-2: CW, the order below */
    CHECK(n == 7u, "HF key steps %u", n);
    CHECK(is(&ops[0], TXSW_OP_EXP, 6, 12, 1, 1), "step 4: exp 6 bit 12 high first (0x0805cc0c); held: not again");
    CHECK(is(&ops[1], TXSW_OP_EXP, 6, 0, 4, 5), "step 4: HF code 5 in exp 6 bits 0-3");
    CHECK(is(&ops[2], TXSW_OP_EXP, 5, 14, 1, 0), "step 4: exp 5 bit 14 low the whole key-up in CW (0x0805cc2e)");
    CHECK(is(&ops[3], TXSW_OP_PIN, 1, 1, 0, 1), "step 5: PB1 high");
    CHECK(is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 1), "step 5: exp 2 bit 3 high on HF");
    CHECK(is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0), "step 5: exp 2 bit 4 low on HF (vu-exp2: 0x0806e0f0-0x0806e0f6)");
    CHECK(is(&ops[6], TXSW_OP_EXP, 1, 8, 3, 7), "step 6: exp 1 bits 8-10 = 7 for the mic");
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_PIN && ops[i].a == 0u && ops[i].b == 9u), "HF, the mic's line: no PA9 (V3.7.7)");
    for (unsigned i = 0; i < n; i++)
        CHECK(!(ops[i].kind == TXSW_OP_EXP && ops[i].a == 1u && ops[i].b != 8u), "exp 1 bits 2, 3, 7 left alone");
    n = txsw_key_path(&r, 7100000u, TXSW_SRC_CW, ops);
    CHECK(n == 7u && is(&ops[3], TXSW_OP_PIN, 1, 1, 0, 1) && is(&ops[4], TXSW_OP_EXP, 2, 3, 1, 1)
          && is(&ops[5], TXSW_OP_EXP, 2, 4, 1, 0) && is(&ops[6], TXSW_OP_EXP, 1, 8, 3, 1), "HF, CAT or link (no line): PB1 alone, PA9 low (%u)", n);
    {
        txsw_row_t nv = r;
        nv.hf_vu_pin = 1u;                  /* made up: a row that keeps V3.7.2's PA9 */
        CHECK(txsw_key_path(&nv, 7100000u, 1u | TXSW_SRC_LINE | TXSW_SRC_CW, ops) == 8u && is(&ops[4], TXSW_OP_PIN, 0, 9, 0, 1)
              && is(&ops[7], TXSW_OP_EXP, 1, 8, 3, 7), "a row with it: PA9 with PB1");
        CHECK(txsw_key_path(&nv, 7100000u, 1u | TXSW_SRC_CW, ops) == 7u, "a row with it, CAT or link: PB1 alone");
    }
    n = txsw_key_path(&r, 145500000u, 0, ops);
    /* keyup-exp-2: not CW, the latch pulses the strobe (0x0805cc2a low, 0x0805cbf4 wait, 0x0805cc52 high): 2 ops more */
    /* vu-exp2: exp 2 bit 3 high, bit 4 low on 2 m (0x0806e0e0-0x0806e0f6) */
    CHECK(n == 10u && is(&ops[0], TXSW_OP_EXP, 6, 12, 1, 1) && is(&ops[1], TXSW_OP_EXP, 6, 0, 4, 7) && is(&ops[2], TXSW_OP_EXP, 5, 14, 1, 0)
          && is(&ops[3], TXSW_OP_WAIT, 0, 0, 0, 11) && is(&ops[4], TXSW_OP_EXP, 5, 14, 1, 1) && is(&ops[5], TXSW_OP_EXP, 6, 12, 1, 1)
          && is(&ops[6], TXSW_OP_PIN, 0, 9, 0, 1) && is(&ops[7], TXSW_OP_EXP, 2, 3, 1, 1) && is(&ops[8], TXSW_OP_EXP, 2, 4, 1, 0)
          && is(&ops[9], TXSW_OP_EXP, 1, 8, 3, 1),
          "VHF/UHF, source 0: code 7, strobe low, PA9, exp 2 bits 3 high, 4 low (vu-exp2), exp 1 = 1");
    CHECK(txsw_key_path(&r, 145500000u, 2u | TXSW_SRC_LINE, ops) == 9u, "source 2: no exp 1 write; VHF/UHF one pin");

    n = txsw_drive(&r, 7100000u, ops);
    CHECK(n == 4u && is(&ops[0], TXSW_OP_DAC, 1, 0, 0, 50) && is(&ops[1], TXSW_OP_DAC, 1, 0, 0, 100)
          && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 200) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 100), "HF DACs, ch1 ramped first");
    n = txsw_drive(&r, 145500000u, ops);
    CHECK(n == 4u && is(&ops[2], TXSW_OP_DAC, 1, 0, 0, 240) && is(&ops[3], TXSW_OP_DAC, 2, 0, 0, 30), "VHF/UHF DACs");

    for (unsigned k = 0; k < TXSW_K_COUNT; k++) {   /* any one entry a band needs, not known: refused */
        txsw_row_t q = r;
        q.known &= ~(1u << k);
        const int hf_needs = k != TXSW_K_DAC_VU, vu_needs = k != TXSW_K_DAC_HF;
        CHECK((txsw_key_path(&q, 7100000u, 1, ops) == 0u) == hf_needs, "HF with entry %u not known", k);
        CHECK((txsw_drive(&q, 145500000u, ops) == 0u) == vu_needs, "VHF/UHF with entry %u not known", k);
    }

    n = txsw_unkey(&r, 1, ops);
    /* keyup-exp-2: each code latched with its own pulse (0x0805cd1e-0x0805cd26 through 0x0805cc00) */
    CHECK(n == 18u && is(&ops[7], TXSW_OP_EXP, 6, 0, 4, 6) && is(&ops[10], TXSW_OP_EXP, 5, 14, 1, 1)
          && is(&ops[13], TXSW_OP_EXP, 6, 0, 4, 4) && is(&ops[16], TXSW_OP_EXP, 5, 14, 1, 1),
          "keyed: codes 6 then 4, the strobe high after each");
    CHECK(txsw_unkey(&r, 0, ops) == 6u, "never keyed: no tuner codes");

    /* tx-fix finding 1: unfilled, every move unkeys (nothing is known); HF filled since 8 Dec 2026 */
    {
        txsw_row_t u = *p;
        u.known &= ~(1u << TXSW_K_DAC_HF);
        CHECK(txsw_move_refused(&u, 14200000u, 3u, 14250000u, 3u) == 1u, "unfilled: a move unkeys");
        CHECK(txsw_move_refused(p, 14200000u, 3u, 14250000u, 3u) == 0u, "HF filled: a move in the band and index stays keyed");
    }
    /* tx-fix finding 2: the tune carrier off ends TX, TX lock (may_tune 0) or not */
    CHECK(txsw_tune_step(0, 1, 0) == TXSW_TUNE_UNKEY, "CW, carrier on, TX lock on: off unkeys");
    CHECK(txsw_tune_step(0, 1, 1) == TXSW_TUNE_UNKEY && txsw_tune_step(0, 0, 1) == TXSW_TUNE_UNKEY, "off unkeys");
    CHECK(txsw_tune_step(0, 0, 0) == TXSW_TUNE_NONE, "off, not keyed, TX lock: nothing");
    CHECK(txsw_tune_step(1, 0, 0) == TXSW_TUNE_NONE && txsw_tune_step(1, 1, 0) == TXSW_TUNE_NONE, "on under TX lock: no key-up");
    CHECK(txsw_tune_step(1, 0, 1) == TXSW_TUNE_KEY, "on: key-up");

    /* tx-power: the stock's drive by power step, made-up inputs (0x08045f54 HF ch2, 0x08045590 VHF/UHF ch1) */
    {
        txsw_row_t s = r;                   /* every entry known */
        s.dac_step_ch[TXSW_HF] = 2; s.dac_step_ch[TXSW_VU] = 1;
        s.dac_bias[TXSW_HF] = 100; s.dac_bias[TXSW_VU] = 60;
        txsw_power_t w = { 1, 10, 5, 0, 100, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 25, "HF x1: 2 x 10 + 5");
        w.band_index = 3;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 50, "HF index 3 or lower doubled");
        w.band_index = 5; w.gain = 90.0f;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 22, "HF gain 0.9: 22.5 truncated");
        w.trim = 150; w.gain = 120.0f;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 44, "HF 25 x 1.5 = 37, x 1.2 = 44 (each truncated)");
        w.plus25 = 1;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 69, "HF +25");
        w.power = 50;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 213, "HF 105 x 1.5 = 157, x 1.2 = 188, +25");
        w.range = 1;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 200, "HF range 1: 200 above index 3");
        w.band_index = 2;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 250, "HF doubled, cap 250");
        w = (txsw_power_t){ 1, 10, 18, 0, 150, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 25, "HF index past 17: no table entry");
        w.band_index = 17;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == 37, "HF index 17: its entry");
        for (unsigned i = 0; i <= 17u; i++)          /* every band, every step of the 0-50 setting, x1 */
            for (unsigned pw = 0; pw <= 50u; pw++) {
                w = (txsw_power_t){ 1, (uint8_t)pw, (uint8_t)i, 0, 100, 0, 100.0f };
                unsigned e = (2u * pw + 5u) << (i <= 3u ? 1 : 0);
                CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == (int)(e > 250u ? 250u : e), "HF index %u power %u", i, pw);
                w.range = 1;
                e = (2u * pw + 5u) << (i <= 3u ? 1 : 0);
                e = i <= 3u ? (e > 250u ? 250u : e) : (e > 200u ? 200u : e);
                CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == (int)e, "HF range 1 index %u power %u", i, pw);
            }
        for (unsigned i = 11; i <= 15u; i++)
            for (unsigned pw = 0; pw <= 50u; pw++) {
                w = (txsw_power_t){ 1, (uint8_t)pw, (uint8_t)i, 0, 100, 0, 100.0f };
                const int q = (int)pw - (i == 12u ? 0 : 4);
                const int e = q < 0 ? 0 : (4 * q > 250 ? 250 : 4 * q);
                CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == e, "VHF/UHF index %u power %u", i, pw);
            }
        w = (txsw_power_t){ 1, 35, 13, 0, 110, 0, 100.0f };
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 164, "VHF/UHF 4 x (35 - 4 + 10)");
        w.band_index = 12;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 180, "VHF/UHF index 12: 4 x (35 + 10)");
        w.band_index = 13; w.trim = 227;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 250, "VHF/UHF trim +127, cap 250");
        w.trim = 228;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 0, "VHF/UHF trim 228 wraps to -128 (sxtb): 0");
        w.trim = 100; w.power = 38;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == 136, "VHF/UHF power 38 on model 6: no cut");
        s.model = 2;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, &w) >= 0, "model 2 at 38: the cut not settled");
        s.model = r.model;
        w.range = 2;
        CHECK(txsw_stock_drive(&s, TXSW_VU, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, &w) == -1, "range 2 not settled");
        w.range = 0; w.ok = 0;
        CHECK(txsw_stock_drive(&s, TXSW_HF, &w) == -1 && txsw_stock_drive(&s, TXSW_HF, NULL) == -1, "not ok, NULL");

    }

    {   /* gate-tidy: the key-up table, row by row */
        txsw_row_t vu = *p;
        vu.vu_confirm = 3u;     /* vu-open: a bit a band, and the table has rows on both */
        vu.known |= 1u << TXSW_K_DAC_VU;
        /* one band's bit alone: the other's values stay unknown, so nothing is ready to switch there */
        for (unsigned bit = 1u; bit <= 2u; bit++) {
            txsw_row_t one = vu;
            one.vu_confirm = (uint8_t)bit;
            const txsw_cal_t c = keyup_cal(0);
            txsw_op_t o[TXSW_MAX_OPS];
            CHECK((txsw_drive_cal(&one, 146000000u, 11u, &c, o) != 0u) == (bit == 1u) && (txsw_drive_cal(&one, 435000000u, 11u, &c, o) != 0u) == (bit == 2u),
                  "V/UHF confirmed on band bit %u alone", bit);
        }
        for (unsigned i = 0; i < sizeof keyup_table / sizeof keyup_table[0]; i++) {
            const keyup_row_t *t = &keyup_table[i];
            const txsw_cal_t c = keyup_cal(t->cal);
            txsw_op_t o[TXSW_MAX_OPS];
            const unsigned m = txsw_drive_cal(t->vu ? &vu : p, t->hz, t->bi, &c, o);
            if (!t->vu && txsw_band(p, t->hz) == TXSW_VU && (t->hz < 300000000u ? V2 : V70)) {     /* the image's row, its band open: as the confirmed one's */
                txsw_op_t w[TXSW_MAX_OPS];
                const unsigned mw = txsw_drive_cal(&vu, t->hz, t->bi, &c, w);
                CHECK(m == 4u && mw == m && !memcmp(o, w, m * sizeof o[0]), "key-up table row %u: %u Hz, index %u: the open band's DACs", i, (unsigned)t->hz, t->bi);
                continue;
            }
            int ok = m == t->n;
            for (unsigned j = 0; ok && j < m; j++)
                ok = is(&o[j], TXSW_OP_DAC, j < 3u ? 1u : 2u, 0, 0, t->v[j]);
            CHECK(ok, "key-up table row %u: %u Hz, index %u, cal %u, vu %u", i, (unsigned)t->hz, t->bi, t->cal, t->vu);
        }
        CHECK(sizeof keyup_table / sizeof keyup_table[0] == 72u, "the key-up table: 72 rows");
    }

    /* tx-recheck finding A: a check while keyed can't move the latched key-up frequency */
    {
        txsw_latch_t l = { 0 };
        txsw_latch_check(&l, 14200000u);
        CHECK(txsw_latch_key(&l, txsw_key_path(&r, l.check_hz, 1, ops)) == 10u && l.keyed && l.key_hz == 14200000u, "keyed at 14.2 MHz");
        txsw_latch_check(&l, 145000000u);   /* a TX check while keyed, nothing switched */
        CHECK(l.key_hz == 14200000u, "latched: %lu", (unsigned long)l.key_hz);
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 145000000u, 3u) == 1u, "the move to 145 MHz still refused");
        /* tx-review-3 finding 2: keyed at the stock's index 3 (ch2 doubled), a move to an HF
         * frequency at index 5 unkeys; inside index 3 it stays keyed */
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 21200000u, 5u) == 1u, "index 3 to 5: unkeyed");
        CHECK(txsw_move_refused(&r, l.key_hz, 3u, 14250000u, 3u) == 0u, "inside index 3: stays keyed");
        CHECK(txsw_move_refused(&r, l.key_hz, 0u, 14250000u, 3u) == 1u, "index 0 to 3: unkeyed");
        /* finding 3: the first failed step before PB1 refuses; after it, unkey fully */
        txsw_op_t k[TXSW_MAX_OPS];
        const unsigned kn = txsw_key_path(&r, 14200000u, 1, k);   /* bit 12, code, strobe low, wait, high, bit 12, PB1, exp 2 bits 3, 4, exp 1 */
        CHECK(kn == 10u && k[6].kind == TXSW_OP_PIN, "the key path: PB1 seventh");
        CHECK(txsw_key_failed(k, kn, kn) == TXSW_KEY_DONE, "none failed");
        CHECK(txsw_key_failed(k, kn, 0u) == TXSW_KEY_REFUSE && txsw_key_failed(k, kn, 1u) == TXSW_KEY_REFUSE,
              "the code or its strobe failed: refused");
        CHECK(txsw_key_failed(k, kn, 3u) == TXSW_KEY_REFUSE && txsw_key_failed(k, kn, 7u) == TXSW_KEY_UNKEY
              && txsw_key_failed(k, kn, 8u) == TXSW_KEY_UNKEY,
              "exp 2 or exp 1 failed after PB1: unkey");
        CHECK(txsw_count_add(0u, 2u) == 2u && txsw_count_add(65534u, 3u) == 65535u && txsw_count_add(7u, 0u) == 7u,
              "unkey failures counted, held at 65535");
        /* finding 5, then V3.7.7: no PA9 on HF from any source, whatever the lines read */
        CHECK(txsw_source(0, 1) == 1u && txsw_source(1, 1) == (1u | TXSW_SRC_LINE) && txsw_source(1, 0) == TXSW_SRC_LINE,
              "the source from the caller");
        CHECK(txsw_key_path(&r, 14200000u, txsw_source(0, 1), k) == 10u, "CAT, link or tune with the PTT held: PB1 alone");
        CHECK(txsw_key_path(&r, 14200000u, txsw_source(1, 1), k) == 10u && is(&k[6], TXSW_OP_PIN, 1, 1, 0, 1u)
              && is(&k[7], TXSW_OP_EXP, 2, 3, 1, 1u), "the mic's PTT: PB1, no PA9 (V3.7.7)");
        txsw_latch_unkey(&l);
        CHECK(!l.keyed, "unkeyed");
        CHECK(txsw_latch_key(&l, 0u) == 0u && !l.keyed, "nothing switched: not keyed");
    }

    {   /* tx-cal: HF step 10 from the radio's own calibration (made-up values) */
        txsw_cal_t c = { .ok = 1u, .range = 1u, .hf_power = 23u };
        for (unsigned k = 0; k < TXSW_CAL_SLOTS; k++)
            c.trim[k] = 110u;
        for (unsigned k = 0; k < TXSW_LEVEL_SLOTS; k++)
            c.level[k] = 60u;
        txsw_op_t o[TXSW_MAX_OPS];
        /* ch2 = trunc(51 x 1.1) = 56 (gain 100: x 1, no +25); ch1 = 2 x 60 */
        unsigned m = txsw_drive_cal(&r, 7100000u, 5u, &c, o);
        CHECK(m == 4u && is(&o[0], TXSW_OP_DAC, 1, 0, 0, 30) && is(&o[1], TXSW_OP_DAC, 1, 0, 0, 60)
              && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 120) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 56), "HF from the calibration (%u)", m);
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &c) == 0u, "loaded: may key");
        m = txsw_drive_cal(&r, 7100000u, 2u, &c, o);
        CHECK(m == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 112), "index 0-3 doubled");
        c.trim[7] = 90u, c.level[7] = 33u;
        m = txsw_drive_cal(&r, 7100000u, 7u, &c, o);
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 66) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 45), "the band's own entries");
        c.hf_power = 50u, c.trim[5] = 200u;
        CHECK(txsw_drive_cal(&r, 7100000u, 5u, &c, o) == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 200), "range 1: 200");
        c.range = 0u;
        CHECK(txsw_drive_cal(&r, 7100000u, 5u, &c, o) == 4u && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 210), "range 0: 210");
        txsw_cal_t bad = c;
        bad.ok = 0u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u && txsw_drive_cal(&r, 7100000u, 5u, &bad, o) == 0u, "not loaded: refused");
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, NULL) == 1u, "none: refused");
        bad = c, bad.range = 2u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u, "range 2: refused");
        bad = c, bad.level[5] = TXSW_LEVEL_MAX + 1u;
        CHECK(txsw_cal_refused(&r, 7100000u, 5u, &bad) == 1u && txsw_drive_cal(&r, 7100000u, 5u, &bad, o) == 0u, "no TX level: refused");
        CHECK(txsw_cal_refused(&r, 7100000u, TXSW_LEVEL_SLOTS, &c) == 1u, "no band slot: refused");
        CHECK(txsw_cal_refused(&r, 100000000u, 12u, NULL) == 0u, "no path: not this check");
        /* tx-cal-2: VHF/UHF from the calibration behind vu_confirm (made up: power 35, entry 110) */
        c.vu_ok = 1u, c.vu_power = 35u;
        CHECK(r.vu_confirm == 0u && txsw_cal_refused(&r, 145500000u, 12u, &c) == 1u
              && txsw_drive_cal(&r, 145500000u, 12u, &c, o) == 0u, "VHF/UHF: refused while PMR171_VU_CONFIRM is 0");
        txsw_row_t v = r;
        v.vu_confirm = 3u;     /* both bands: a bit a band */
        m = txsw_drive_cal(&v, 145500000u, 12u, &c, o);   /* ch1 4 x (35 + 10) = 180, ch2 2 x 60 */
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &c) == 0u && m == 4u && is(&o[0], TXSW_OP_DAC, 1, 0, 0, 45)
              && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 180) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 120), "VHF/UHF index 12 (%u)", m);
        m = txsw_drive_cal(&v, 435000000u, 13u, &c, o);   /* off index 12: 4 x (35 - 4 + 10) */
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 164), "VHF/UHF index 13 (%u)", m);
        bad = c, bad.vu_power = 38u, bad.trim[12] = 220u, bad.level[12] = 100u;
        m = txsw_drive_cal(&v, 145500000u, 12u, &bad, o);
        CHECK(m == 4u && is(&o[2], TXSW_OP_DAC, 1, 0, 0, 250) && is(&o[3], TXSW_OP_DAC, 2, 0, 0, 200), "VHF/UHF cap 250 (%u)", m);
        bad = c, bad.vu_ok = 0u;
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &bad) == 1u && txsw_drive_cal(&v, 145500000u, 12u, &bad, o) == 0u,
              "VHF/UHF: id 59 not loaded, refused");
        bad = c, bad.level[12] = TXSW_LEVEL_MAX + 1u;
        CHECK(txsw_cal_refused(&v, 145500000u, 12u, &bad) == 1u, "VHF/UHF: no TX level, refused");
        CHECK(txsw_drive_cal(p, 7100000u, 5u, &c, o) != 0u, "the PMR-171 row: HF keys on the computed values (PMR171_DAC_HF 1)");
        {
            txsw_row_t u = *p;
            u.known &= ~(1u << TXSW_K_DAC_HF);
            CHECK(txsw_drive_cal(&u, 7100000u, 5u, &c, o) == 0u, "HF unfilled: refused");
        }
        /* tx-cal-2: the check without TX, the loaded inputs and the values at 14.2 MHz */
        txsw_cal_check_t k;
        txsw_cal_check_fill(&k, p, &c, 14200000u, 5u, 2u, 0u);
        CHECK(k.magic == TXSW_CHECK_MAGIC && k.hz == 14200000u && k.computed == 1u && k.dac[0] == 120u && k.dac[1] == 210u
              && k.ok == 1u && k.range == 0u && k.hf_power == 50u && k.vu_ok == 1u && k.vu_power == 35u && k.band_index == 5u && k.plan == 2u
              && k.trim[5] == 200u && k.trim[7] == 90u && k.level[7] == 33u && k.level[15] == 60u,
              "check: the PMR-171 row's values, refused or not (%u %u %u)", k.computed, k.dac[0], k.dac[1]);
        CHECK(offsetof(txsw_cal_check_t, status) == 8u && offsetof(txsw_cal_check_t, band_index) == 14u
              && offsetof(txsw_cal_check_t, dac) == 16u && offsetof(txsw_cal_check_t, trim) == 18u
              && offsetof(txsw_cal_check_t, level) == 35u && offsetof(txsw_cal_check_t, plan) == 51u, "check: the layout");
        bad = c, bad.ok = 0u;
        txsw_cal_check_fill(&k, p, &bad, 14200000u, 5u, 2u, 3u);
        CHECK(k.magic == TXSW_CHECK_MAGIC && k.computed == 0u && k.dac[0] == 0u && k.dac[1] == 0u && k.status == 3u,
              "check: not loaded, no values");
    }

    /* fix-318 (review-318 item 4): the one record of the direct-FM edge, read by txcarrier and hop */
    CHECK(txsw_fm_hi_hz(TXSW_PMR171) == 30000000u && txsw_fm_hi_hz(3u) == 28000000u && txsw_fm_hi_hz(7u) == 28000000u
          && txsw_fm_hi_hz(0xFFu) == 28000000u, "txsw_fm_hi_hz: %u %u %u %u", (unsigned)txsw_fm_hi_hz(TXSW_PMR171),
          (unsigned)txsw_fm_hi_hz(3u), (unsigned)txsw_fm_hi_hz(7u), (unsigned)txsw_fm_hi_hz(0xFFu));
    /* fix-15-fm28: the PMR-171's direct-FM edge above 10 m; a model with no row keeps the stock's 28 MHz */
    CHECK(txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT) && txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT)->fm_hi_hz == 30000000u,
          "PMR-171 row: FM direct edge not 30 MHz");
    CHECK(txsw_row(3u, TXSW_ANY_VARIANT) == NULL, "model 3 has a row: its FM edge would move");
    if (fails) { printf("test_txswitch: %d failed\n", fails); return 1; }
    printf("test_txswitch: all passed\n");
    return 0;
}
