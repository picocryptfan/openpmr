/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "menuwalk.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* top: group 1, group 2, item 5; group 1: item 7, separator, info 2; group 2: text, group 1 again, group 2 itself */
static const struct mw_desc g0[] = { {0, MW_GROUP, 1, 0}, {0, MW_GROUP, 2, 0}, {0, MW_ITEM, 5, 0}, {0, MW_STOP, 0, 0} };
static const struct mw_desc g1[] = { {1, MW_ITEM, 7, 0}, {1, MW_SEP, 0, 0}, {1, MW_INFO, 2, 0}, {1, MW_STOP, 0, 0} };
static const struct mw_desc g2[] = { {2, MW_TEXT, 0, 0}, {2, MW_GROUP, 1, 0}, {2, MW_GROUP, 2, 0}, {2, MW_STOP, 0, 0} };
static const struct mw_desc *const gs[] = { g0, g1, g2 };

static bool get(void *ctx, uint16_t g, uint16_t i, struct mw_desc *d)
{
    (void)ctx;
    if (g > 2 || gs[g][i].kind == MW_STOP) return false;
    *d = gs[g][i];
    return true;
}

int main(void)
{
    static const uint16_t want_id[] = { 0xC001, 7, 0x8002, 0xC002, 0xA004, 0xC001, 7, 0x8002, 0xC002, 5 };
    static const uint16_t want_par[] = { 0, 0xC001, 0xC001, 0, 0xC002, 0xC002, 0xC001, 0xC001, 0xC002, 0 };
    struct mw_iter it;
    struct mw_entry e;
    unsigned n = 0;
    mw_begin(&it, get, NULL);
    while (mw_next(&it, &e) && n < 20) {
        CHECK(n < 10 && e.id == want_id[n] && e.parent == want_par[n] && e.pos == n);
        n++;
    }
    CHECK(n == 10);                              /* the separator left out, the self-loop listed once */
    CHECK(mw_find(get, NULL, 5, &e) && e.pos == 9 && e.d.kind == MW_ITEM);
    CHECK(mw_find(get, NULL, 0x8002, &e) && e.pos == 2);
    CHECK(!mw_find(get, NULL, 6, &e));

    CHECK(mw_kind(MW_GROUP, false, 0, 0, "", false) == MW_K_GROUP);
    CHECK(mw_kind(MW_INFO, true, 0, 9, "3", false) == MW_K_INFO);
    CHECK(mw_kind(MW_TEXT, false, 0, 0, "x", false) == MW_K_INFO);
    CHECK(mw_kind(MW_ITEM, true, 0, 1, " ON", false) == MW_K_ONOFF);
    CHECK(mw_kind(MW_ITEM, true, 0, 15, "  5", false) == MW_K_NUMBER);
    CHECK(mw_kind(MW_ITEM, true, -9, 9, "-3", false) == MW_K_NUMBER);
    CHECK(mw_kind(MW_ITEM, true, 0, 5, "Canada", false) == MW_K_LIST);
    CHECK(mw_kind(MW_ITEM, false, 0, 0, "1.25 W", false) == MW_K_LIST);
    CHECK(mw_kind(MW_ITEM, true, 0, 1, "Do it", true) == MW_K_ACTION);

    CHECK(mw_can_change(MW_K_NUMBER, 0x01, false) == 0);
    CHECK(mw_can_change(MW_K_NUMBER, 0x00, false) == MW_ERR_BAD);   /* not shown now */
    CHECK(mw_can_change(MW_K_INFO, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_ACTION, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_GROUP, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_LIST, 0x03, true) == MW_ERR_BUSY);
    CHECK(mw_can_change(MW_K_LIST, 0x03, false) == 0);
    CHECK(mw_can_change(MW_K_LIST, 0x01, true) == 0);

    CHECK(mw_check_value(true, 5, 0, 15) == 0 && mw_check_value(true, 16, 0, 15) == MW_ERR_BAD);
    CHECK(mw_check_value(true, -1, 0, 15) == MW_ERR_BAD && mw_check_value(false, 0, 0, 0) == MW_ERR_BAD);

    CHECK(mw_toward(0, 0, 3, 0, 0) == 1);
    CHECK(mw_toward(5, 5, 3, 0, 0) == -1);
    CHECK(mw_toward(2, 3, 3, 1, 1) == 0);       /* there */
    CHECK(mw_toward(2, 2, 3, 1, 1) == 0);       /* stuck at an end */
    CHECK(mw_toward(2, 4, 3, 1, 1) == 0);       /* past it: a step of 2 */
    CHECK(mw_toward(0, 1, 9, 1, MW_SET_MAX) == 0);
    /* a stepping loop as the glue runs it: step 2 from 0 toward 7 stops at 8 */
    int32_t v = 0, b = 0; int first = 0; unsigned k = 0;
    for (int d; (d = mw_toward(b, v, 7, first, k)) != 0; k++) { if (!first) first = d; b = v; v += 2 * d; }
    CHECK(v == 8 && k == 4);

    CHECK(mw_hash("5", 5) != mw_hash("6", 6) && mw_hash("ON", 1) != mw_hash("ON", 0) && mw_hash("", 0) != 0);
    printf("test_menuwalk: %s\n", fails ? "FAIL" : "ok");
    return fails ? 1 : 0;
}
