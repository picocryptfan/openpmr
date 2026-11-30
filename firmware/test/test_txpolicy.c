/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-tests for firmware/txpolicy: every refusal, the order, the defaults.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "txpolicy.h"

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
    CHECK(s.region_lock == false);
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
                             143999999u, 148000001u, 223000000u, 400000001u, 410000000u,
                             450000001u, 1296000000u, UINT32_MAX,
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
    CHECK(txp_check(&s, 144004000u, TXP_MODE_FM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 144008000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 449995000u, TXP_MODE_AM) == TXP_OK);
    CHECK(txp_check(&s, 449995001u, TXP_MODE_AM) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 300000200u, TXP_MODE_CW) == TXP_REFUSED_HW_BOUND);  /* row now 330 */
    CHECK(txp_check(&s, 300000199u, TXP_MODE_CW) == TXP_REFUSED_HW_BOUND);
    /* Each edge tx-bound added: inside, on, outside; USB (0, +3 kHz) at an
     * upper edge, LSB (-3 kHz, 0) at a lower one. */
    const struct { uint32_t hz; bool upper; } edge[] = {
        { 2000000u, true },   { 2700000u, false },  { 5200000u, true },
        { 5330500u, false },  { 5406500u, true },   { 6000000u, false },
        { 7300000u, true },   { 9000000u, false },  { 15300000u, true },
        { 16000000u, false }, { 29999999u, true },  { 45000000u, false },
        { 330000000u, false },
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
    /* A span may not straddle two rows (400-420 MHz is outside). */
    CHECK(txp_check(&s, 399999000u, TXP_MODE_USB) == TXP_REFUSED_HW_BOUND);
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
    CHECK(s.region_lock == false);
    CHECK(txp_set_region_lock(&s, false) == TXP_OK);
    /* Out-of-range region refused. */
    CHECK(txp_set_region(&s, TXP_REGION_COUNT) == TXP_REFUSED_BAD_REGION);
    CHECK(txp_set_region(&s, 0xFF) == TXP_REFUSED_BAD_REGION);
    CHECK(s.region == TXP_REGION_NONE);
    CHECK(txp_set_region(&s, TXP_REGION_CANADA) == TXP_OK && s.region == TXP_REGION_CANADA);
    CHECK(txp_set_region_lock(&s, true) == TXP_OK && s.region_lock);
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
    CHECK(txp_check(&s, 5330500u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND); /* 60 m ch 1 is 5330.6- */
    CHECK(txp_check(&s, 5330600u, TXP_MODE_USB) == TXP_REFUSED_REGION_BAND); /* 3 kHz span too wide */
    CHECK(txp_check(&s, 5332000u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, 5360000u, TXP_MODE_CW) == TXP_REFUSED_REGION_BAND);

    s = locked_to(TXP_REGION_US);
    CHECK(txp_check(&s, 425000000u, TXP_MODE_FM) == TXP_OK);
    CHECK(txp_check(&s, 5405000u, TXP_MODE_CW) == TXP_OK);
    CHECK(txp_check(&s, 5366000u, TXP_MODE_CW) == TXP_REFUSED_REGION_BAND);

    /* A stored lock with no region (or a bad one) refuses: it never opens up. */
    txp_settings_default(&s);
    s.region_lock = true;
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
    CHECK(txp_hw_bound_count == 10);
    for (size_t i = 0; i < txp_hw_bound_count; i++) {
        CHECK(txp_hw_bound[i].lo_hz < txp_hw_bound[i].hi_hz);
        CHECK(txp_hw_bound[i].hi_hz <= 450000000u);                 /* bandpass table ends at 700 */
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
}

static void t_dmr(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    for (size_t i = 0; i < txp_dmr_bound_count; i++)          /* each row inside the bound */
        CHECK(txp_span_in(txp_hw_bound, txp_hw_bound_count,
                          txp_dmr_bound[i].lo_hz, txp_dmr_bound[i].hi_hz));
    CHECK(txp_check_dmr(&s, 145000000u) == TXP_OK);
    CHECK(txp_check_dmr(&s, 435000000u) == TXP_OK);
    CHECK(txp_check_dmr(&s, 144008000u) == TXP_OK);             /* edges, FM span */
    CHECK(txp_check_dmr(&s, 144007999u) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check_dmr(&s, 147992000u) == TXP_OK);
    CHECK(txp_check_dmr(&s, 147992001u) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check_dmr(&s, 420008000u) == TXP_OK);
    CHECK(txp_check_dmr(&s, 420007999u) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check_dmr(&s, 449992000u) == TXP_OK);
    CHECK(txp_check_dmr(&s, 449992001u) == TXP_REFUSED_HW_BOUND);
    /* Inside the bound but not a DMR row, and where the module's chip could go. */
    const uint32_t out[] = { 0u, 7000u, 14200000u, 50000000u, 350000000u, 223000000u,
                             460000000u, 900000000u, 1296000000u, UINT32_MAX };
    for (size_t i = 0; i < sizeof out / sizeof out[0]; i++)
        CHECK(txp_check_dmr(&s, out[i]) == TXP_REFUSED_HW_BOUND);
    CHECK(txp_check(&s, 350000000u, TXP_MODE_FM) == TXP_OK);   /* the bound alone allows it */
    s.tx_lock = true;                                           /* settings still apply */
    CHECK(txp_check_dmr(&s, 145000000u) != TXP_OK);
    CHECK(txp_check_dmr(NULL, 145000000u) == TXP_OK);      /* NULL = defaults */
    s = locked_to(TXP_REGION_CANADA);
    CHECK(txp_check_dmr(&s, 146520000u) == TXP_OK);
}

int main(void)
{
    t_defaults(); t_hw_bound(); t_tx_lock(); t_region_setters();
    t_region_lock(); t_bad_mode(); t_tables(); t_dmr();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all firmware/txpolicy self-tests passed\n");
    return 0;
}
