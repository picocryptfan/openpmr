/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-tests for firmware/txpolicy: every refusal, the order, the defaults.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "txpolicy.h"
#include "txprotect.h"
#include "rfp_board.h"
#include "rfpath.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static txp_settings_t locked_to(uint8_t region)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(txp_set_region(&s, region) == TXP_OK);
    CHECK(txp_set_region_lock(&s, true) == TXP_OK);
    return s;
}

static void t_defaults(void)
{
    txp_settings_t s;
    memset(&s, 0xA5, sizeof s);
    txp_settings_default(&s);
    CHECK(s.tx_lock == false);
    CHECK(s.tx_range == TXP_RANGE_FILTERS);
    CHECK(s.region == TXP_REGION_NONE);
    /* Defaults: anywhere inside the bound is allowed, in every mode. */
    for (int m = 0; m < TXP_MODE_COUNT; m++) {
        CHECK(txp_check(&s, 14200000u, (txp_mode_t)m) == TXP_OK);
        CHECK(txp_check(&s, 5000000u, (txp_mode_t)m) == TXP_OK);   /* between bands */
        CHECK(txp_check(&s, 435000000u, (txp_mode_t)m) == TXP_OK);
    }
    CHECK(txp_check(NULL, 14200000u, TXP_MODE_USB) == TXP_OK);     /* NULL = defaults */
    CHECK(txp_check(NULL, 100000000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
}

static void t_hw_bound(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    const uint32_t out[] = { 0u, 1000000u, 1799999u, 54000001u, 70200000u, 100000000u,
                             117999999u, 174000001u, 223000000u, 480000000u, 500000000u,
                             329999999u, 1296000000u, UINT32_MAX,
                             /* gaps between the tx-bound rows */
                             2300000u, 5250000u, 5800000u, 8000000u, 15600000u,
                             30000000u, 31000000u, 40000000u, 320000000u };
    for (size_t i = 0; i < sizeof out / sizeof out[0]; i++)
        for (int m = 0; m < TXP_MODE_COUNT; m++)
            CHECK(txp_check(&s, out[i], (txp_mode_t)m) == TXP_REFUSED_HW_BOUND);
    /* Edges with the mode's width. */
    CHECK(txp_check(&s, 1800000u, TXP_MODE_USB) == TXP_OK);
    CHECK(txp_check(&s, 1800000u, TXP_MODE_LSB) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 1803000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 53997000u, TXP_MODE_USB) == TXP_OK);
    CHECK(txp_check(&s, 53997001u, TXP_MODE_USB) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 54000000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 118007999u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);   /* 118-174 */
    CHECK(txp_check(&s, 118008000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 173992000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 173992001u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 330008000u, TXP_MODE_FM) == TXP_OK);                 /* 330-480 */
    CHECK(txp_check(&s, 330007999u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 479994999u, TXP_MODE_AM) == TXP_OK);
    CHECK(txp_check(&s, 479995000u, TXP_MODE_AM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 410000000u, TXP_MODE_FM) == TXP_OK);                 /* 400-420 added */
    CHECK(txp_check(&s, 465000000u, TXP_MODE_FM) == TXP_OK);                 /* 450-480 added */
    CHECK(txp_check(&s, 300000200u, TXP_MODE_CW) == TXP_REFUSED_HW_BOUND);  /* row now 330 */
    CHECK(txp_check(&s, 300000199u, TXP_MODE_CW) == TXP_REFUSED_HW_BOUND);
    /* Each edge tx-bound added: inside, on, outside; USB (0, +3 kHz) at an
     * upper edge, LSB (-3 kHz, 0) at a lower one. */
    const struct { uint32_t hz; bool upper; } edge[] = {
        { 2000000u, true },   { 2700000u, false },  { 5200000u, true },
        { 5330500u, false },  { 5406500u, true },   { 6000000u, false },
        { 7300000u, true },   { 9000000u, false },  { 15300000u, true },
        { 16000000u, false }, { 29999999u, true },  { 45000000u, false },
        { 118000000u, false }, { 174000000u, true }, { 330000000u, false },
        { 479999999u, true },
    };
    for (size_t i = 0; i < sizeof edge / sizeof edge[0]; i++) {
        uint32_t e = edge[i].hz;
        int before = fails;
        if (edge[i].upper) {
            CHECK(txp_check(&s, e - 4000u, TXP_MODE_USB) == TXP_OK);
            CHECK(txp_check(&s, e - 3000u, TXP_MODE_USB) == TXP_OK);
            CHECK(txp_check(&s, e - 2999u, TXP_MODE_USB) == TXP_REFUSED_HW_BOUND);
        } else {
            CHECK(txp_check(&s, e + 4000u, TXP_MODE_LSB) == TXP_OK);
            CHECK(txp_check(&s, e + 3000u, TXP_MODE_LSB) == TXP_OK);
            CHECK(txp_check(&s, e + 2999u, TXP_MODE_LSB) == TXP_REFUSED_HW_BOUND);
        }
        if (fails != before) printf("  at edge %u Hz\n", (unsigned)e);
    }
    /* Every Canadian amateur band but 1.25 m sits inside one row; 1.25 m
     * (entry 219-230 MHz, no label tied) is outside. */
    const uint32_t ca[][2] = {
        { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 5330500u, 5406500u },
        { 7000000u, 7300000u }, { 10100000u, 10150000u }, { 14000000u, 14350000u },
        { 18068000u, 18168000u }, { 21000000u, 21450000u }, { 24890000u, 24990000u },
        { 28000000u, 29700000u }, { 50000000u, 54000000u }, { 144000000u, 148000000u },
        { 430000000u, 450000000u },
    };
    for (size_t i = 0; i < sizeof ca / sizeof ca[0]; i++)
        CHECK(txp_span_in(txp_hw_bound, txp_hw_bound_count, ca[i][0], ca[i][1]));
    CHECK(!txp_span_in(txp_hw_bound, txp_hw_bound_count, 220000000u, 225000000u));
    /* A span may not leave its row (16-30 MHz ends below 30). */
    CHECK(txp_check(&s, 29998000u, TXP_MODE_USB) == TXP_REFUSED_HW_BOUND);
    /* The bound wins over every setting. */
    s.tx_lock = true;
    CHECK(txp_check(&s, 100000000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    s = locked_to(TXP_REGION_US);
    CHECK(txp_check(&s, 223000000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);  /* US band, no filter */
}

static void t_tx_lock(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(txp_set_tx_lock(&s, true) == TXP_OK && s.tx_lock);
    for (int m = 0; m < TXP_MODE_COUNT; m++)
        CHECK(txp_check(&s, 7100000u, (txp_mode_t)m) == TXP_REFUSED_TX_LOCK);
    /* TX lock comes before region lock. */
    s = locked_to(TXP_REGION_ITU1);
    s.tx_lock = true;
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_REFUSED_TX_LOCK);
    CHECK(txp_set_tx_lock(&s, false) == TXP_OK && !s.tx_lock);
    CHECK(txp_check(&s, 7150000u, TXP_MODE_LSB) == TXP_OK);
}

static void t_region_setters(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    /* Region lock with no region: refused, settings unchanged. */
    CHECK(txp_set_region_lock(&s, true) == TXP_REFUSED_NO_REGION);
    CHECK(s.tx_range == TXP_RANGE_FILTERS);
    CHECK(txp_set_region_lock(&s, false) == TXP_OK);
    /* Out-of-range region refused. */
    CHECK(txp_set_region(&s, TXP_REGION_COUNT) == TXP_REFUSED_BAD_REGION);
    CHECK(txp_set_region(&s, 0xFF) == TXP_REFUSED_BAD_REGION);
    CHECK(s.region == TXP_REGION_NONE);
    CHECK(txp_set_region(&s, TXP_REGION_CANADA) == TXP_OK && s.region == TXP_REGION_CANADA);
    CHECK(txp_set_region_lock(&s, true) == TXP_OK && s.tx_range == TXP_RANGE_REGIONAL);
    /* Clearing the region while locked: refused. */
    CHECK(txp_set_region(&s, TXP_REGION_NONE) == TXP_REFUSED_NO_REGION);
    CHECK(s.region == TXP_REGION_CANADA);
    /* Changing to another region while locked is fine. */
    CHECK(txp_set_region(&s, TXP_REGION_US) == TXP_OK && s.region == TXP_REGION_US);
    CHECK(txp_set_region_lock(&s, false) == TXP_OK);
    CHECK(txp_set_region(&s, TXP_REGION_NONE) == TXP_OK);
    /* NULL settings refused. */
    CHECK(txp_set_region(NULL, TXP_REGION_US) != TXP_OK);
    CHECK(txp_set_region_lock(NULL, false) != TXP_OK);
    CHECK(txp_set_tx_lock(NULL, false) != TXP_OK);
}

static void t_region_lock(void)
{
    txp_settings_t s = locked_to(TXP_REGION_ITU1);
    CHECK(txp_check(&s, 7150000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 5000000u, TXP_MODE_CW) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 1805000u, TXP_MODE_CW) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 53000000u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 145500000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 147000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 14348000u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND); /* span past 14.35 */
    CHECK(txp_check(&s, 5360000u, TXP_MODE_USB) == TXP_OK);

    s = locked_to(TXP_REGION_ITU2);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 3900000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 445000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);

    s = locked_to(TXP_REGION_ITU3);
    CHECK(txp_check(&s, 3950000u, TXP_MODE_LSB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 3850000u, TXP_MODE_LSB) == TXP_OK);

    s = locked_to(TXP_REGION_CANADA);
    CHECK(txp_check(&s, 445000000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 425000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 5330500u, TXP_MODE_USB) == TXP_OK);                  /* 60 m ch 1's carrier */
    CHECK(txp_check(&s, 5330600u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND); /* the span past the row */
    CHECK(txp_check(&s, 5332000u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, 5360000u, TXP_MODE_CW) == TXP_OK);

    s = locked_to(TXP_REGION_US);
    CHECK(txp_check(&s, 425000000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 5405000u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, 5366000u, TXP_MODE_CW) == TXP_OK);

    /* A stored lock with no region (or a bad one) refuses: it never opens up. */
    txp_settings_default(&s);
    s.tx_range = TXP_RANGE_REGIONAL;
    CHECK(txp_check(&s, 14200000u, TXP_MODE_USB) == TXP_REFUSED_NO_REGION);
    s.region = TXP_REGION_COUNT;
    CHECK(txp_check(&s, 14200000u, TXP_MODE_USB) == TXP_REFUSED_NO_REGION);
    s.region = 0xFF;
    CHECK(txp_check(&s, 14200000u, TXP_MODE_USB) == TXP_REFUSED_NO_REGION);
    /* Region selected but lock off: no restriction beyond the bound. */
    txp_settings_default(&s);
    CHECK(txp_set_region(&s, TXP_REGION_ITU1) == TXP_OK);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_OK);
}

static void t_bad_mode(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(txp_check(&s, 14200000u, TXP_MODE_COUNT) == TXP_REFUSED_BAD_MODE);
    CHECK(txp_check(&s, 14200000u, (txp_mode_t)200) == TXP_REFUSED_BAD_MODE);
}

static void t_tables(void)
{
    CHECK(txp_hw_bound_count == 9);
    for (size_t i = 0; i < txp_hw_bound_count; i++) {
        CHECK(txp_hw_bound[i].lo_hz < txp_hw_bound[i].hi_hz);
        CHECK(txp_hw_bound[i].hi_hz < 480000000u);                  /* entry 480-700: no label */
        if (i) CHECK(txp_hw_bound[i].lo_hz > txp_hw_bound[i - 1].hi_hz);
    }
    CHECK(txp_plans[TXP_REGION_NONE].count == 0);
    for (int r = 1; r < TXP_REGION_COUNT; r++) {
        const txp_plan_t *p = &txp_plans[r];
        CHECK(p->count > 0 && p->name && p->ranges);
        for (size_t i = 0; i < p->count; i++) {
            CHECK(p->ranges[i].lo_hz < p->ranges[i].hi_hz);
            if (i) CHECK(p->ranges[i].lo_hz > p->ranges[i - 1].hi_hz);
        }
    }
    CHECK(strcmp(txp_region_name(TXP_REGION_NONE), "None") == 0);
    CHECK(strcmp(txp_region_name(TXP_REGION_CANADA), "Canada") == 0);
    CHECK(strcmp(txp_region_name(TXP_REGION_COUNT), "Unknown") == 0);
    for (int a = 0; a < TXP_RESULT_COUNT; a++) {
        CHECK(txp_reason((txp_result_t)a) != NULL);
        CHECK(strlen(txp_reason((txp_result_t)a)) <= 16);
        for (int b = 0; b < a; b++)
            CHECK(strcmp(txp_reason((txp_result_t)a), txp_reason((txp_result_t)b)) != 0);
    }
    CHECK(strcmp(txp_reason(TXP_RESULT_COUNT), "Refused") == 0);
    CHECK(strcmp(txp_reason(TXP_REFUSED_VU_MODE), "V/UHF: FM only") == 0);
    CHECK(strcmp(txp_reason(TXP_REFUSED_SPUR), "Stray signals") == 0);
}

static void t_dmr(void)
{
    /* The module's TX path isn't traced: every frequency refused, in every
     * TX range, whatever else the settings say (tx-bound-2, item 4). */
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(txp_dmr_bound_count == 0);
    const uint32_t f[] = { 0u, 7000u, 14200000u, 50000000u, 144008000u, 145000000u,
                           146520000u, 223000000u, 350000000u, 435000000u, 449992000u,
                           460000000u, 900000000u, 1296000000u, UINT32_MAX };
    for (int r = 0; r < TXP_RANGE_COUNT; r++) {
        s.tx_range = (uint8_t)r;
        s.region = TXP_REGION_CANADA;
        for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
            CHECK(txp_check_dmr(&s, f[i]) == TXP_REFUSED_DMR_PATH);
    }
    CHECK(txp_check_dmr(NULL, 145000000u) == TXP_REFUSED_DMR_PATH);
    s.tx_lock = true;
    CHECK(txp_check_dmr(&s, 145000000u) == TXP_REFUSED_DMR_PATH);
    CHECK(txp_check(&s, 145000000u, TXP_MODE_FM) == TXP_REFUSED_TX_LOCK); /* the bound alone allows it */
}

static void t_tx_range(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(s.tx_range == TXP_RANGE_FILTERS);
    CHECK(txp_set_tx_range(&s, TXP_RANGE_REGIONAL) == TXP_REFUSED_NO_REGION);
    CHECK(txp_set_tx_range(&s, TXP_RANGE_COUNT) == TXP_REFUSED_BAD_RANGE && s.tx_range == TXP_RANGE_FILTERS);
    CHECK(txp_set_tx_range(&s, TXP_RANGE_WIDE) == TXP_OK && s.tx_range == TXP_RANGE_WIDE);
    CHECK(txp_set_region(&s, TXP_REGION_NONE) == TXP_OK);          /* only Regional needs one */
    CHECK(strcmp(txp_range_name(TXP_RANGE_FILTERS), "Filters") == 0);
    CHECK(strcmp(txp_range_name(TXP_RANGE_REGIONAL), "Regional") == 0);
    CHECK(strcmp(txp_range_name(TXP_RANGE_WIDE), "Wide open") == 0);
    CHECK(strcmp(txp_range_name(TXP_RANGE_COUNT), "Unknown") == 0);
    /* Each refusal names its choice. */
    CHECK(strcmp(txp_reason(TXP_REFUSED_HW_BOUND), "Outside Filters") == 0);
    CHECK(strcmp(txp_reason(TXP_REFUSED_REGION_BAND), "Outside Regional") == 0);
    CHECK(strcmp(txp_reason(TXP_REFUSED_WIDE), "Out of Wide open") == 0);
    /* Wide open, CW (200 Hz each side) at its edges, and past the bound. */
    s.tx_range = TXP_RANGE_WIDE;
    CHECK(txp_check(&s, TXP_WIDE_LO + 200u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, TXP_WIDE_LO + 199u, TXP_MODE_CW) == TXP_REFUSED_WIDE);
    CHECK(txp_check(&s, TXP_WIDE_HI - 200u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, TXP_WIDE_HI - 199u, TXP_MODE_CW) == TXP_REFUSED_WIDE);
    CHECK(txp_check(&s, 100000000u, TXP_MODE_FM) == TXP_OK);      /* outside the bound */
    CHECK(txp_check(&s, 223000000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 600000000u, TXP_MODE_FM) == TXP_REFUSED_WIDE);
    CHECK(txp_check(&s, 0u, TXP_MODE_LSB) == TXP_REFUSED_WIDE);
    CHECK(txp_check(&s, UINT32_MAX, TXP_MODE_USB) == TXP_REFUSED_WIDE);
    CHECK(txp_set_region(&s, TXP_REGION_ITU1) == TXP_OK);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_OK);       /* no region rule */
    s.tx_lock = true;
    CHECK(txp_check(&s, 100000000u, TXP_MODE_FM) == TXP_REFUSED_TX_LOCK);
    s.tx_lock = false;
    /* Filters at the same points. */
    CHECK(txp_set_tx_range(&s, TXP_RANGE_FILTERS) == TXP_OK);
    CHECK(txp_check(&s, 100000000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_OK);
    /* Regional: inside the bound, outside the region. */
    CHECK(txp_set_tx_range(&s, TXP_RANGE_REGIONAL) == TXP_OK);
    CHECK(txp_check(&s, 7250000u, TXP_MODE_LSB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 118500000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 100000000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_set_region(&s, TXP_REGION_NONE) == TXP_REFUSED_NO_REGION);
    /* The old region lock maps onto the choices; a bad stored value refuses. */
    CHECK(txp_set_region_lock(&s, false) == TXP_OK && s.tx_range == TXP_RANGE_FILTERS);
    CHECK(txp_set_region_lock(&s, true) == TXP_OK && s.tx_range == TXP_RANGE_REGIONAL);
    s.tx_range = 7;
    CHECK(txp_check(&s, 14200000u, TXP_MODE_USB) == TXP_REFUSED_BAD_RANGE);
}

/* a TX setting changed: what the glue's tick compares before it asks the check again while keyed */
static void t_settings_same(void)
{
    txp_settings_t a, b;
    txp_settings_default(&a); b = a;
    CHECK(txp_settings_same(&a, &b));
    b.tx_lock = !a.tx_lock;
    CHECK(!txp_settings_same(&a, &b));
    b = a; b.tx_range = (uint8_t)(a.tx_range == TXP_RANGE_FILTERS ? TXP_RANGE_REGIONAL : TXP_RANGE_FILTERS);
    CHECK(!txp_settings_same(&a, &b));
    b = a; b.region = (uint8_t)(a.region + 1u);
    CHECK(!txp_settings_same(&a, &b));
}

/* An unknown board: every key-up refused with its own reason, in all three TX range
 * choices, TX lock off, whatever the frequency, mode and filter selection; a known
 * board gives what txp_check_tx gives. */
/* the stock's saved model names another radio (Q900): the identity is unknown and
 * every key-up is refused, as on any unknown board */
static void t_board_saved_other(void)
{
    rfp_board_inputs_t in = { RFP_OK, 2, 0, 0 };
    rfp_board_t b;
    txp_settings_t s;
    txp_sel_t sel = { 1, TXP_LPF_NONE };
    uint8_t pa = 0x5A;
    txp_settings_default(&s);
    CHECK(txp_set_tx_lock(&s, 0) == TXP_OK);
    CHECK(rfp_board_identify(&in, &b) == 0 && !rfp_board_known(&b));
    CHECK(txp_check_tx_board(rfp_board_known(&b), &s, 14200000u, TXP_MODE_USB, &sel, &pa) == TXP_REFUSED_BOARD_UNKNOWN && pa == 0x5A);
    in.saved_model = 6;
    CHECK(rfp_board_identify(&in, &b) == 1 && rfp_board_known(&b));
}

static void t_board_unknown(void)
{
    static const uint32_t f[] = { 0u, 100000u, 1900000u, 7100000u, 14200000u, 28500000u, 50100000u,
                                  145000000u, 435000000u, 1000000000u, 0xFFFFFFFFu };
    txp_settings_t s;
    CHECK(TXP_REFUSED_BOARD_UNKNOWN == TXP_REFUSED_RX_ONLY + 1 && TXP_REFUSED_NO_CALIB == TXP_REFUSED_BOARD_UNKNOWN + 1);
    CHECK(TXP_REFUSED_STORE == TXP_REFUSED_NO_CALIB + 1 && TXP_RESULT_COUNT == TXP_REFUSED_STORE + 1);
    CHECK(txp_reason(TXP_REFUSED_STORE) && strcmp(txp_reason(TXP_REFUSED_STORE), "TX off: store") == 0);   /* store-v2-fix-3 1 */
    CHECK(txp_reason(TXP_REFUSED_NO_CALIB) && strcmp(txp_reason(TXP_REFUSED_NO_CALIB), "No calibration") == 0);
    /* no calibration: refused ahead of every frequency rule, the board check first; pa untouched */
    txp_sel_t sel = { 1, TXP_LPF_NONE };
    uint8_t pa = 0x5A;
    txp_settings_default(&s);
    CHECK(txp_set_tx_lock(&s, 0) == TXP_OK);
    CHECK(txp_check_tx_cal(1, 0, &s, 14200000u, TXP_MODE_USB, &sel, &pa) == TXP_REFUSED_NO_CALIB && pa == 0x5A);
    CHECK(txp_check_tx_cal(0, 0, &s, 14200000u, TXP_MODE_USB, &sel, &pa) == TXP_REFUSED_BOARD_UNKNOWN);
    CHECK(txp_check_tx_cal(1, 1, &s, 14200000u, TXP_MODE_USB, &sel, &pa) == txp_check_tx_board(1, &s, 14200000u, TXP_MODE_USB, &sel, &pa));
    CHECK(txp_reason(TXP_REFUSED_BOARD_UNKNOWN) && strcmp(txp_reason(TXP_REFUSED_BOARD_UNKNOWN), "Unknown board") == 0);
    for (unsigned r = 0; r < TXP_RANGE_COUNT; r++)
        for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
            for (unsigned m = 0; m < TXP_MODE_COUNT; m++)
                for (unsigned e = 0; e <= TXP_BPF_ENTRIES; e++) {
                    txp_sel_t sel = { (uint8_t)e, TXP_LPF_NONE };
                    uint8_t pa = 0x5A, pa2 = 0x5A;
                    txp_settings_default(&s);
                    if (r == TXP_RANGE_REGIONAL) CHECK(txp_set_region(&s, TXP_REGION_COUNT - 1) == TXP_OK);
                    CHECK(txp_set_tx_range(&s, (uint8_t)r) == TXP_OK);
                    CHECK(txp_set_tx_lock(&s, 0) == TXP_OK && !s.tx_lock);
                    CHECK(txp_check_tx_board(0, &s, f[i], (txp_mode_t)m, &sel, &pa) == TXP_REFUSED_BOARD_UNKNOWN);
                    CHECK(txp_check_tx_board(0, &s, f[i], (txp_mode_t)m, NULL, NULL) == TXP_REFUSED_BOARD_UNKNOWN);
                    CHECK(pa == 0x5A);
                    pa = 0x5A;
                    CHECK(txp_check_tx_board(1, &s, f[i], (txp_mode_t)m, &sel, &pa)
                          == txp_check_tx(&s, f[i], (txp_mode_t)m, &sel, &pa2) && pa == pa2);
                }
}

/* Regional allows the region's CB, marine ship, MURS, FRS/GMRS and PMR446 rows
 * (txp_services) besides its ham bands; Filters and Wide open don't change. */
static void t_services(void)
{
    /* each service: a channel, then just outside (FM, 8 kHz either side) */
    const uint8_t regs[] = { TXP_REGION_ITU2, TXP_REGION_CANADA, TXP_REGION_US };
    for (unsigned i = 0; i < sizeof regs; i++) {
        const uint8_t r = regs[i];
        txp_settings_t s = locked_to(r);
        CHECK(txp_check(&s, 26965000u, TXP_MODE_AM) == TXP_OK);             /* CB 1 */
        CHECK(txp_check(&s, 27405000u, TXP_MODE_FM) == TXP_OK);             /* CB 40 */
        CHECK(txp_check(&s, 26964999u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 27405001u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 27500000u, TXP_MODE_AM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 156800000u, TXP_MODE_FM) == TXP_OK);            /* marine 16 */
        const uint32_t sea = r == TXP_REGION_US ? 156050000u : 156025000u;  /* marine 01A in the US, else 60 */
        CHECK(txp_check(&s, sea, TXP_MODE_FM) == TXP_OK);
        CHECK(txp_check(&s, 157425000u, TXP_MODE_FM) == TXP_OK);            /* marine 88 */
        CHECK(txp_check(&s, sea - 1u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 157425001u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 162400000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND); /* WX 2 */
        CHECK(txp_check(&s, 162025000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND); /* AIS 2 */
        CHECK(txp_check(&s, 462562500u, TXP_MODE_FM) == TXP_OK);            /* FRS 1 */
        CHECK(txp_check(&s, 467712500u, TXP_MODE_FM) == TXP_OK);            /* FRS 14 */
        CHECK(txp_check(&s, 462549999u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 462725001u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        const uint32_t g_lo = r == TXP_REGION_CANADA ? 467562500u : 467550000u, /* channels 8-14 in Canada */
                       g_hi = r == TXP_REGION_CANADA ? 467712500u : 467725000u;
        CHECK(txp_check(&s, g_lo, TXP_MODE_FM) == TXP_OK && txp_check(&s, g_hi, TXP_MODE_FM) == TXP_OK);
        CHECK(txp_check(&s, g_lo - 1u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, g_hi + 1u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 477000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND); /* UHF CB: ITU 3 */
        CHECK(txp_check(&s, 465000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 446006250u, TXP_MODE_FM)                        /* PMR446: ITU 1; */
              == (r == TXP_REGION_ITU2 ? TXP_REFUSED_REGION_BAND : TXP_OK)); /* 70 cm in CA, US */
        /* MURS: ITU 2 and US; the channel sets give Canada none */
        const txp_result_t murs = r == TXP_REGION_CANADA ? TXP_REFUSED_REGION_BAND : TXP_OK;
        CHECK(txp_check(&s, 151820000u, TXP_MODE_FM) == murs);              /* MURS 1 */
        CHECK(txp_check(&s, 154600000u, TXP_MODE_FM) == murs);              /* MURS 5 */
        CHECK(txp_check(&s, 151819999u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 151940001u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 153000000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 154600001u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
        /* the key-up check: the hardware bound and the filter path still first */
        uint8_t pa = 0;
        const txp_sel_t good = { 8, TXP_LPF_NONE }, bad = { 7, TXP_LPF_NONE };
        CHECK(txp_check_tx(&s, 156800000u, TXP_MODE_FM, &good, &pa) == TXP_OK && pa == TXP_PA_VU);
        CHECK(txp_check_tx(&s, 156800000u, TXP_MODE_FM, &bad, &pa) != TXP_OK && pa == TXP_PA_NONE);
        s.tx_lock = true;                                                   /* TX lock holds */
        CHECK(txp_check(&s, 156800000u, TXP_MODE_FM) == TXP_REFUSED_TX_LOCK);
    }
    /* PMR446 in ITU 1, its 16 channels; CB and marine too; no FRS or MURS */
    txp_settings_t s = locked_to(TXP_REGION_ITU1);
    CHECK(txp_check(&s, 446006250u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 446193750u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 446006249u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 446193751u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 26965000u, TXP_MODE_FM) == TXP_OK && txp_check(&s, 156800000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 462562500u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 151820000u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    s = locked_to(TXP_REGION_ITU3);
    CHECK(txp_check(&s, 26965000u, TXP_MODE_AM) == TXP_OK && txp_check(&s, 156800000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 446006250u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 476425000u, TXP_MODE_FM) == TXP_OK && txp_check(&s, 477412500u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 476424999u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);   /* UHF CB, just outside */
    CHECK(txp_check(&s, 477412501u, TXP_MODE_FM) == TXP_REFUSED_REGION_BAND);
    /* none: nothing extra; Regional with no region still refuses */
    CHECK(txp_services[TXP_REGION_NONE].count == 0 && txp_services[TXP_REGION_NONE].ranges == NULL);
    s.region = TXP_REGION_NONE;
    CHECK(txp_check(&s, 26965000u, TXP_MODE_AM) == TXP_REFUSED_NO_REGION);
    /* the rows: ordered, inside the hardware bound */
    for (int r = 1; r < TXP_REGION_COUNT; r++)
        for (size_t i = 0; i < txp_services[r].count; i++) {
            const txp_range_t *g = &txp_services[r].ranges[i];
            CHECK(g->lo_hz < g->hi_hz && txp_span_in(txp_hw_bound, txp_hw_bound_count, g->lo_hz, g->hi_hz));
            if (i) CHECK(g->lo_hz > txp_services[r].ranges[i - 1].hi_hz);
        }
    /* Filters and Wide open: unchanged, the same answers with or without a region */
    for (int r = 0; r < TXP_REGION_COUNT; r++)
        for (uint8_t c = TXP_RANGE_FILTERS; c <= TXP_RANGE_WIDE; c += TXP_RANGE_WIDE) {
            txp_settings_t f;
            txp_settings_default(&f);
            f.region = (uint8_t)r; f.tx_range = c;
            CHECK(txp_check(&f, 26965000u, TXP_MODE_AM) == TXP_OK);
            CHECK(txp_check(&f, 27500000u, TXP_MODE_AM) == TXP_OK);
            CHECK(txp_check(&f, 162400000u, TXP_MODE_FM) == TXP_OK);
            CHECK(txp_check(&f, 465000000u, TXP_MODE_FM) == TXP_OK);
            CHECK(txp_check(&f, 100000000u, TXP_MODE_FM) == (c == TXP_RANGE_WIDE ? TXP_OK : TXP_REFUSED_HW_BOUND));
            CHECK(txp_check(&f, 500000000u, TXP_MODE_FM) == (c == TXP_RANGE_WIDE ? TXP_OK : TXP_REFUSED_HW_BOUND));
        }
}

/* dead-keys: XIT moves the TX frequency: the TX range check sees the shifted one */
static void test_xit(void)
{
    txp_settings_t s = locked_to(TXP_REGION_US);
    CHECK(txp_tx_hz(14349000u, 1200) == 14350200u && txp_tx_hz(14349000u, -1200) == 14347800u);
    CHECK(txp_tx_hz(14349000u, 0) == 14349000u && txp_tx_hz(500u, -1200) == 0u);
    CHECK(txp_check(&s, 14349000u, TXP_MODE_CW) == TXP_OK);                       /* the dial alone: inside */
    CHECK(txp_check(&s, txp_tx_hz(14349000u, 1200), TXP_MODE_CW) != TXP_OK);     /* XIT past 14.350: refused */
    CHECK(txp_check(&s, txp_tx_hz(14349000u, -1200), TXP_MODE_CW) == TXP_OK);    /* XIT down: inside */
    CHECK(txp_check(&s, 14000600u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, txp_tx_hz(14000600u, -1200), TXP_MODE_CW) != TXP_OK);    /* below 14.000: refused */
}

/* txrange-check (1.0 item 27): each region's ham band edges, pinned, under each TX range.
 * Regional and Filters allow the band's lowest and highest dial for every mode (the mode's span
 * inside the band) when the band sits inside the hardware bound; one hertz past either edge,
 * Regional refuses and Filters answers as the bound does.  Wide open allows every edge. */
#define KH(x) ((uint32_t)(x) * 1000u)
#define MH(x) ((uint32_t)(x) * 1000000u)
#define PIN_HF6 { KH(10100), KH(10150) }, { KH(14000), KH(14350) }, { KH(18068), KH(18168) }, \
                { KH(21000), KH(21450) }, { KH(24890), KH(24990) }, { KH(28000), KH(29700) }
#define PIN_60ITU { 5351500u, 5366500u }
#define PIN_60CH { 5330500u, 5333500u }, { 5346500u, 5349500u }, PIN_60ITU, \
                 { 5371500u, 5374500u }, { 5403500u, 5406500u }
typedef struct { uint32_t lo, hi; } pin_t;
static const pin_t pin_itu1[] = { { KH(1810), KH(2000) }, { KH(3500), KH(3800) }, PIN_60ITU, { KH(7000), KH(7200) },
    PIN_HF6, { MH(50), MH(52) }, { MH(70), KH(70500) }, { MH(144), MH(146) }, { MH(430), MH(440) } };
static const pin_t pin_itu2[] = { { KH(1800), KH(2000) }, { KH(3500), KH(4000) }, PIN_60ITU, { KH(7000), KH(7300) },
    PIN_HF6, { MH(50), MH(54) }, { MH(144), MH(148) }, { MH(220), MH(225) }, { MH(430), MH(440) } };
static const pin_t pin_itu3[] = { { KH(1800), KH(2000) }, { KH(3500), KH(3900) }, PIN_60ITU, { KH(7000), KH(7200) },
    PIN_HF6, { MH(50), MH(54) }, { MH(144), MH(148) }, { MH(430), MH(440) } };
static const pin_t pin_canada[] = { { KH(1800), KH(2000) }, { KH(3500), KH(4000) }, PIN_60CH, { KH(7000), KH(7300) },
    PIN_HF6, { MH(50), MH(54) }, { MH(144), MH(148) }, { MH(219), MH(220) }, { MH(222), MH(225) }, { MH(430), MH(450) } };
static const pin_t pin_us[] = { { KH(1800), KH(2000) }, { KH(3500), KH(4000) }, PIN_60CH, { KH(7000), KH(7300) },
    PIN_HF6, { MH(50), MH(54) }, { MH(144), MH(148) }, { MH(219), MH(220) }, { MH(222), MH(225) }, { MH(420), MH(450) } };
#define PINS(a) { a, sizeof a / sizeof a[0] }
static const struct { const pin_t *p; size_t n; } pins[TXP_REGION_COUNT] = {
    [TXP_REGION_ITU1] = PINS(pin_itu1), [TXP_REGION_ITU2] = PINS(pin_itu2), [TXP_REGION_ITU3] = PINS(pin_itu3),
    [TXP_REGION_CANADA] = PINS(pin_canada), [TXP_REGION_US] = PINS(pin_us),
};

/* The regions whose plan leaves AM out of 60 m */
static bool no_am_60(uint8_t r) { return r == TXP_REGION_CANADA || r == TXP_REGION_US; }

static txp_settings_t range_set(uint8_t range, uint8_t region)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(txp_set_region(&s, region) == TXP_OK);
    CHECK(txp_set_tx_range(&s, range) == TXP_OK && s.tx_range == range);
    return s;
}

static void t_band_edges(void)
{
    unsigned outside_bound = 0, edges = 0;
    for (uint8_t r = TXP_REGION_ITU1; r < TXP_REGION_COUNT; r++) {
        const txp_plan_t *pl = &txp_plans[r];
        CHECK(pins[r].p && pl->count == pins[r].n);
        if (!pins[r].p || pl->count != pins[r].n) continue;
        const txp_settings_t reg = range_set(TXP_RANGE_REGIONAL, r), fil = range_set(TXP_RANGE_FILTERS, r),
                             wide = range_set(TXP_RANGE_WIDE, r);
        for (size_t i = 0; i < pl->count; i++) {
            const uint32_t lo = pins[r].p[i].lo, hi = pins[r].p[i].hi;
            CHECK(pl->ranges[i].lo_hz == lo && pl->ranges[i].hi_hz == hi);
            const bool in_bound = txp_span_in(txp_hw_bound, txp_hw_bound_count, lo, hi);
            if (!in_bound) {   /* the filters don't cover it: refused in Regional and Filters alike */
                outside_bound++;
                /* band-4m: 4 m too while its row is held (TXP_4M_TX 0) */
                CHECK(strncmp(pl->ranges[i].name, "1.25 m", 6) == 0 || (!TXP_4M_TX && r == TXP_REGION_ITU1 && lo == MH(70)));
            }
            const txp_result_t want = in_bound ? TXP_OK : TXP_REFUSED_HW_BOUND;
            for (int m = 0; m < TXP_MODE_COUNT; m++) {
                const txp_span_t w = txp_mode_span[m];
                if (hi - lo < w.below_hz + w.above_hz) continue;   /* a 60 m channel narrower than the mode */
                const uint32_t e_lo = lo + w.below_hz, e_hi = hi - w.above_hz;
                const uint32_t in_f[3] = { e_lo, e_lo + (e_hi - e_lo) / 2u, e_hi };
                const bool left_out = m == TXP_MODE_AM && no_am_60(r) && lo >= 5330500u && hi <= 5406500u;
                for (int k = 0; k < 3; k++) {
                    edges++;
                    CHECK(txp_check(&reg, in_f[k], (txp_mode_t)m) == (left_out ? TXP_REFUSED_REGION_BAND : want));
                    CHECK(txp_check(&fil, in_f[k], (txp_mode_t)m) == want);
                    CHECK(txp_check(&wide, in_f[k], (txp_mode_t)m) == TXP_OK);
                }
                const uint32_t out_f[2] = { e_lo - 1u, e_hi + 1u };
                for (int k = 0; k < 2; k++) {
                    const txp_result_t rr = txp_check(&reg, out_f[k], (txp_mode_t)m);
                    CHECK(rr == TXP_REFUSED_REGION_BAND || rr == TXP_REFUSED_HW_BOUND);
                    const bool b = txp_span_in(txp_hw_bound, txp_hw_bound_count,
                                               out_f[k] - w.below_hz, out_f[k] + w.above_hz);
                    CHECK(txp_check(&fil, out_f[k], (txp_mode_t)m) == (b ? TXP_OK : TXP_REFUSED_HW_BOUND));
                }
            }
        }
    }
    CHECK(outside_bound == 5 + !TXP_4M_TX);   /* 1.25 m in ITU 2, its two rows in Canada and in the US, and ITU 1's 4 m while its TX is held */
    CHECK(edges > 0);
}

/* region-plans: Region 3's 40 m, the US and Canadian 60 m and Canada's 1.25 m, each inside, at its
 * edges and a hertz past them. */
static void t_region_plan_rows(void)
{
    txp_settings_t s = locked_to(TXP_REGION_ITU3);
    CHECK(txp_check(&s, 7100000u, TXP_MODE_LSB) == TXP_OK);
    CHECK(txp_check(&s, 7003000u, TXP_MODE_LSB) == TXP_OK && txp_check(&s, 7002999u, TXP_MODE_LSB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 7200000u, TXP_MODE_LSB) == TXP_OK && txp_check(&s, 7200001u, TXP_MODE_LSB) == TXP_REFUSED_REGION_BAND);
    CHECK(txp_check(&s, 7197000u, TXP_MODE_USB) == TXP_OK && txp_check(&s, 7197001u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND);

    const uint8_t na[] = { TXP_REGION_CANADA, TXP_REGION_US };
    for (unsigned i = 0; i < sizeof na; i++) {
        s = locked_to(na[i]);
        CHECK(txp_check(&s, 5351500u, TXP_MODE_USB) == TXP_OK && txp_check(&s, 5351499u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 5363500u, TXP_MODE_USB) == TXP_OK && txp_check(&s, 5363501u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 5357000u, TXP_MODE_DIGI) == TXP_OK);     /* FT8's dial on 60 m */
        CHECK(txp_check(&s, 5354500u, TXP_MODE_DIGI) == TXP_OK && txp_check(&s, 5354499u, TXP_MODE_DIGI) == TXP_REFUSED_REGION_BAND);
        CHECK(txp_check(&s, 5363500u, TXP_MODE_DIGI) == TXP_OK && txp_check(&s, 5363501u, TXP_MODE_DIGI) == TXP_REFUSED_REGION_BAND);
        /* the four channels: USB on the carrier and nowhere else, CW up to 200 Hz inside each edge, data nowhere
         * (3 kHz either side in txp_mode_span).  Channel 1 starts and channel 5 ends where the bound's row does. */
        const uint32_t ch[] = { 5330500u, 5346500u, 5371500u, 5403500u };
        for (unsigned k = 0; k < 4; k++) {
            const txp_result_t below = k == 0 ? TXP_REFUSED_HW_BOUND : TXP_REFUSED_REGION_BAND,
                               above = k == 3 ? TXP_REFUSED_HW_BOUND : TXP_REFUSED_REGION_BAND;
            CHECK(txp_check(&s, ch[k], TXP_MODE_USB) == TXP_OK);
            CHECK(txp_check(&s, ch[k] - 1u, TXP_MODE_USB) == below && txp_check(&s, ch[k] + 1u, TXP_MODE_USB) == above);
            CHECK(txp_check(&s, ch[k] + 200u, TXP_MODE_CW) == TXP_OK && txp_check(&s, ch[k] + 199u, TXP_MODE_CW) == below);
            CHECK(txp_check(&s, ch[k] + 1500u, TXP_MODE_CW) == TXP_OK);
            CHECK(txp_check(&s, ch[k] + 2800u, TXP_MODE_CW) == TXP_OK && txp_check(&s, ch[k] + 2801u, TXP_MODE_CW) == above);
            for (uint32_t f = ch[k]; f <= ch[k] + 3000u; f += 100u)
                CHECK(txp_check(&s, f, TXP_MODE_DIGI) != TXP_OK);
        }
    }

    /* 1.25 m is outside the bound, so the plan's rows are asked themselves */
    const txp_plan_t *ca = &txp_plans[TXP_REGION_CANADA];
    CHECK(txp_span_in(ca->ranges, ca->count, 219000000u, 220000000u) && txp_span_in(ca->ranges, ca->count, 222000000u, 225000000u));
    CHECK(!txp_span_in(ca->ranges, ca->count, 218999999u, 219000100u) && !txp_span_in(ca->ranges, ca->count, 219999900u, 220000001u));
    CHECK(!txp_span_in(ca->ranges, ca->count, 221000000u, 221000000u));
    CHECK(!txp_span_in(ca->ranges, ca->count, 221999999u, 222000100u) && !txp_span_in(ca->ranges, ca->count, 224999900u, 225000001u));
}

/* 60 m by mode, every 100 Hz of the band and the channels: AM and FM nowhere with a plan that
 * allows 2.8 kHz, and both as before in Filters and Wide open.  LSB on a channel: with the dial
 * 3 kHz above the channel's USB carrier the whole signal is the channel's row, so it is allowed
 * there and a hertz either side it is not. */
static void t_sixty_modes(void)
{
    static const uint32_t ch[] = { 5330500u, 5346500u, 5371500u, 5403500u };
    for (uint8_t r = TXP_REGION_ITU1; r < TXP_REGION_COUNT; r++) {
        const txp_settings_t s = range_set(TXP_RANGE_REGIONAL, r), fil = range_set(TXP_RANGE_FILTERS, r),
                             wide = range_set(TXP_RANGE_WIDE, r);
        unsigned am = 0, usb = 0;
        for (uint32_t f = 5325000u; f <= 5410000u; f += 100u) {
            am += txp_check(&s, f, TXP_MODE_AM) == TXP_OK;
            usb += txp_check(&s, f, TXP_MODE_USB) == TXP_OK;
            CHECK(txp_check(&s, f, TXP_MODE_FM) != TXP_OK);
        }
        CHECK(am == (no_am_60(r) ? 0u : 51u));          /* 5356.5-5361.5 kHz: 5 kHz either side */
        CHECK(usb == (r == TXP_REGION_CANADA || r == TXP_REGION_US ? 125u : 121u));   /* the band, and four channels */
        CHECK(txp_check(&s, 5359000u, TXP_MODE_AM) == (no_am_60(r) ? TXP_REFUSED_REGION_BAND : TXP_OK));
        CHECK(txp_check(&fil, 5359000u, TXP_MODE_AM) == TXP_OK && txp_check(&wide, 5359000u, TXP_MODE_AM) == TXP_OK);
        /* the bands beside it keep AM */
        CHECK(txp_check(&s, 3700000u, TXP_MODE_AM) == TXP_OK && txp_check(&s, 7150000u, TXP_MODE_AM) == TXP_OK);
        if (r != TXP_REGION_CANADA && r != TXP_REGION_US) continue;
        for (unsigned k = 0; k < 4; k++) {
            const uint32_t f = ch[k] + 3000u;
            CHECK(txp_check(&s, f, TXP_MODE_LSB) == TXP_OK);
            CHECK(txp_check(&s, f - 1u, TXP_MODE_LSB) == (k == 0 ? TXP_REFUSED_HW_BOUND : TXP_REFUSED_REGION_BAND));
            CHECK(txp_check(&s, f + 1u, TXP_MODE_LSB) == (k == 3 ? TXP_REFUSED_HW_BOUND : TXP_REFUSED_REGION_BAND));
            const txp_plan_t *p = &txp_plans[r];
            unsigned rows = 0;
            for (size_t i = 0; i < p->count; i++)
                rows += p->ranges[i].lo_hz == f - txp_mode_span[TXP_MODE_LSB].below_hz
                        && p->ranges[i].hi_hz == f + txp_mode_span[TXP_MODE_LSB].above_hz;
            CHECK(rows == 1);
        }
    }
}

/* The default range is the filters' bound, pinned here: no region, and no change to a region's plan, moves it. */
static void t_filters_pinned(void)
{
    static const pin_t bound[] = { { KH(1800), KH(2000) }, { KH(2700), KH(5200) }, { 5330500u, 5406500u }, { KH(6000), KH(7300) },
        { KH(9000), KH(15300) }, { KH(16000), 29999999u }, { MH(45), MH(54) }, { MH(118), MH(174) }, { MH(330), 479999999u } };
    static const uint32_t f[] = { 5330499u, 5330500u, 5330600u, 5333500u, 5346500u, 5349500u, 5351499u, 5351500u, 5357000u, 5360000u,
        5366500u, 5371500u, 5403500u, 5403501u, 5406500u, 7000000u, 7197001u, 7200000u, 7200001u, 7250000u, 7300000u, 7300001u,
        219500000u, 221000000u, 223000000u };
    const size_t n = sizeof bound / sizeof bound[0];
    txp_settings_t d;
    txp_settings_default(&d);
    CHECK(d.tx_range == TXP_RANGE_FILTERS && txp_hw_bound_count == n);
    for (size_t i = 0; i < n && i < txp_hw_bound_count; i++)
        CHECK(txp_hw_bound[i].lo_hz == bound[i].lo && txp_hw_bound[i].hi_hz == bound[i].hi);
    for (uint8_t r = 0; r < TXP_REGION_COUNT; r++) {
        const txp_settings_t s = range_set(TXP_RANGE_FILTERS, r);
        for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
            for (int m = 0; m < TXP_MODE_COUNT; m++) {
                const uint32_t lo = f[i] - txp_mode_span[m].below_hz, hi = f[i] + txp_mode_span[m].above_hz;
                bool in = false;
                for (size_t b = 0; b < n; b++) in = in || (lo >= bound[b].lo && hi <= bound[b].hi);
                CHECK(txp_check(&s, f[i], (txp_mode_t)m) == (in ? TXP_OK : TXP_REFUSED_HW_BOUND));
            }
    }
}

/* The SWR trip, temperature, voltage and watt protections take no TX range: at a frequency
 * each choice lets key, each still refuses or trips.  TX lock, an unknown board and a missing
 * calibration refuse in all three too. */
static txpr_t pr;
static txpr_in_t pr_in;
static txpr_out_t pr_out;
static void pr_fresh(uint32_t hz)
{
    txpr_init(&pr, TXPR_PMR171, TXPR_ANY_VARIANT);
    pr_in = (txpr_in_t){ .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380, .freq_hz = hz,
                         .swr_threshold = 3, .tot_s = 60, .temp_limit_c = 70, .dt_ms = 10,
                         .watt_w = TXPR_WATT_HF_DEFAULT, .swr_fwd_w = 1.0f };
}
static txpr_reason_t pr_tick(void) { pr_in.clock++; txpr_tick(&pr, &pr_in, &pr_out); return pr_out.keyup; }
/* keyed, up to n SWR results of swr at fwd W: the trip seen, TXPR_OK when none */
static txpr_reason_t pr_keyed(float swr, float fwd, unsigned n)
{
    pr_in.keyed = 1; pr_in.key_req = 1;
    for (unsigned i = 0; i < n; i++) {
        pr_in.swr_new = 1; pr_in.swr = swr; pr_in.fwd_w = pr_in.shown_w = fwd;
        pr_tick();
        if (pr_out.tripped != TXPR_OK) return pr_out.tripped;
    }
    return TXPR_OK;
}

static void t_protect_all_ranges(void)
{
    static const struct { uint32_t hz; txp_mode_t m; } at[] = { { 14200000u, TXP_MODE_USB }, { 145000000u, TXP_MODE_FM } };
    for (uint8_t c = 0; c < TXP_RANGE_COUNT; c++)
        for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
            const txp_settings_t s = range_set(c, TXP_REGION_US);
            CHECK(txp_check(&s, at[i].hz, at[i].m) == TXP_OK);
            txp_settings_t l = s;
            CHECK(txp_set_tx_lock(&l, true) == TXP_OK && txp_check(&l, at[i].hz, at[i].m) == TXP_REFUSED_TX_LOCK);
            CHECK(txp_check_tx_cal(0, 1, &s, at[i].hz, at[i].m, NULL, NULL) == TXP_REFUSED_BOARD_UNKNOWN);
            CHECK(txp_check_tx_cal(1, 0, &s, at[i].hz, at[i].m, NULL, NULL) == TXP_REFUSED_NO_CALIB);
            pr_fresh(at[i].hz); CHECK(pr_tick() == TXPR_OK);
            pr_in.temp_c = 70; CHECK(pr_tick() == TXPR_HIGH_TEMP);
            pr_fresh(at[i].hz); pr_in.bat_10mv = 550; CHECK(pr_tick() == TXPR_LOW_VOLTAGE);
            pr_fresh(at[i].hz); pr_in.bat_10mv = 1801; CHECK(pr_tick() == TXPR_HIGH_VOLTAGE);
            pr_fresh(at[i].hz); CHECK(pr_tick() == TXPR_OK && pr_keyed(3.5f, 1.0f, 100) == TXPR_VSWR_HIGH);
            CHECK(pr_out.unkey && pr_out.pa_off);
            pr_fresh(at[i].hz); CHECK(pr_tick() == TXPR_OK && pr_keyed(1.0f, 30.0f, 100) == TXPR_WATT_HIGH);
            CHECK(pr_out.unkey && pr_out.pa_off);
        }
}

int main(void)
{
    test_xit();
    t_settings_same(); t_board_unknown(); t_board_saved_other();
    t_defaults(); t_hw_bound(); t_tx_lock(); t_region_setters();
    t_region_lock(); t_bad_mode(); t_tables(); t_dmr(); t_tx_range(); t_services();
    t_band_edges(); t_region_plan_rows(); t_sixty_modes(); t_filters_pinned(); t_protect_all_ranges();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all firmware/txpolicy self-tests passed\n");
    return 0;
}
