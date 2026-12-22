/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/rxpanel: each control's edges, step and wrap, each CAT
 * offset and clamp, B clipping RFG, and an unknown model getting the PMR-171 row.
 */
#include <stdio.h>
#include <string.h>
#include "rxpanel.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { rxp_ctl_t c; int lo, hi, step, def, wrap; } want_t;
static const want_t want[] = {
    { RXP_RFG, 0, 100, 2, 40, 0 },    { RXP_IFG, -20, 60, 5, 20, 0 },
    { RXP_AGC, 0, 5, 1, 2, 1 },       { RXP_SQL, 0, 20, 1, 12, 0 },
    { RXP_AMP, 0, 1, 1, 0, 1 },       { RXP_NR, 1, 200, 5, 160, 0 },
    { RXP_NB, 0, 15, 1, 0, 0 },       { RXP_PEAK, 200, 5000, 250, 750, 0 },
    { RXP_SVOL, 0, 30, 1, 16, 0 },    { RXP_HVOL, 50, 80, 2, 73, 0 },
    { RXP_BAS, -20, 20, 2, 2, 0 },    { RXP_TRB, -20, 20, 2, 0, 0 },
};

/* cmd, wire byte, control, field value (with A) */
typedef struct { uint8_t cmd, d; rxp_ctl_t c; int v; } cat_t;
static const cat_t cat[] = {
    { 0x0D, 0, RXP_SVOL, 0 },   { 0x0D, 30, RXP_SVOL, 30 },  { 0x0D, 99, RXP_SVOL, 30 },
    { 0x0E, 0, RXP_HVOL, 50 },  { 0x0E, 23, RXP_HVOL, 73 },  { 0x0E, 31, RXP_HVOL, 80 },
    { 0x11, 0, RXP_BAS, -20 },  { 0x11, 22, RXP_BAS, 2 },    { 0x11, 41, RXP_BAS, 20 },
    { 0x12, 20, RXP_TRB, 0 },   { 0x12, 255, RXP_TRB, 20 },
    { 0x13, 0, RXP_RFG, 0 },    { 0x13, 100, RXP_RFG, 100 }, { 0x13, 101, RXP_RFG, 100 },
    { 0x14, 0, RXP_IFG, -20 },  { 0x14, 40, RXP_IFG, 20 },   { 0x14, 81, RXP_IFG, 60 },
    { 0x15, 20, RXP_SQL, 20 },  { 0x15, 21, RXP_SQL, 20 },
    { 0x16, 0, RXP_AGC, 0 },    { 0x16, 1, RXP_AGC, 0 },     { 0x16, 6, RXP_AGC, 5 }, { 0x16, 7, RXP_AGC, 5 },
    { 0x17, 0, RXP_AMP, 0 },    { 0x17, 1, RXP_AMP, 1 },     { 0x17, 9, RXP_AMP, 1 },
    { 0x1E, 0, RXP_NR, 1 },     { 0x1E, 200, RXP_NR, 200 },  { 0x1E, 201, RXP_NR, 200 },
    { 0x1F, 15, RXP_NB, 15 },   { 0x1F, 16, RXP_NB, 15 },
    { 0x20, 0, RXP_PEAK, 200 }, { 0x20, 3, RXP_PEAK, 750 },  { 0x20, 21, RXP_PEAK, 5000 },
};

int main(void)
{
    const rxp_row_t *r = rxp_row(0, 1);
    char b[8];

    CHECK(r == &rxp_rows[0] && r->stand_in, "the PMR-171 row, marked as standing in");
    for (unsigned m = 0; m < 8; m++)
        CHECK(rxp_row((uint8_t)m, 2) == r, "model %u", m);
    CHECK(rxp_row(200, 9) == r && rxp_row(RXP_ANY, RXP_ANY) == r, "unknown model");

    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        const want_t *w = &want[i];
        rxp_ctl_def_t d = rxp_def(r, w->c, RXP_AB_A);
        CHECK(d.lo == w->lo && d.hi == w->hi && d.step == w->step && d.def == w->def && d.wrap == w->wrap,
              "ctl %d table", (int)w->c);
        CHECK(rxp_clamp(r, w->c, 0, w->lo - 1) == w->lo && rxp_clamp(r, w->c, 0, w->hi + 1) == w->hi,
              "ctl %d edges", (int)w->c);
        CHECK(rxp_step(r, w->c, 0, w->lo, 1) == w->lo + w->step, "ctl %d step up", (int)w->c);
        CHECK(rxp_step(r, w->c, 0, w->hi, -1) == w->hi - w->step, "ctl %d step down", (int)w->c);
        CHECK(rxp_step(r, w->c, 0, w->hi, 1) == (w->wrap ? w->lo : w->hi), "ctl %d top", (int)w->c);
        CHECK(rxp_step(r, w->c, 0, w->lo, -1) == (w->wrap ? w->hi : w->lo), "ctl %d bottom", (int)w->c);
        CHECK(rxp_step(r, w->c, 0, w->def, 0) == w->def, "ctl %d no step", (int)w->c);
    }

    for (size_t i = 0; i < sizeof cat / sizeof cat[0]; i++) {
        rxp_ctl_t c = RXP_COUNT; int32_t v = -999;
        CHECK(rxp_from_cat(r, cat[i].cmd, cat[i].d, RXP_AB_A, &c, &v) == 1 && c == cat[i].c && v == cat[i].v,
              "cat %02x d %u: ctl %d v %ld", cat[i].cmd, cat[i].d, (int)c, (long)v);
    }
    static const uint8_t none[] = { 0x00, 0x0F, 0x10, 0x18, 0x19, 0x1A, 0x23, 0x24, 0x29, 0x2A };
    for (size_t i = 0; i < sizeof none; i++) {
        rxp_ctl_t c; int32_t v;
        CHECK(rxp_from_cat(r, none[i], 5, 0, &c, &v) == 0, "cat %02x is no panel level", none[i]);
    }

    /* B: RFG 0-48 step 1; CAT 0x13 clipped to 48; the other controls unchanged */
    rxp_ctl_def_t d = rxp_def(r, RXP_RFG, RXP_AB_B);
    CHECK(d.lo == 0 && d.hi == 48 && d.step == 1 && d.def == 40, "B range");
    CHECK(rxp_clamp(r, RXP_RFG, RXP_AB_B, 100) == 48, "B clips");
    CHECK(rxp_step(r, RXP_RFG, RXP_AB_B, 40, 1) == 41 && rxp_step(r, RXP_RFG, RXP_AB_B, 48, 1) == 48, "B step");
    CHECK(rxp_step(r, RXP_RFG, RXP_AB_B, 90, -1) == 47, "B from an A value");
    CHECK(rxp_step(r, RXP_RFG, RXP_AB_A, 40, 1) == 42, "A step");
    { rxp_ctl_t c; int32_t v;
      CHECK(rxp_from_cat(r, 0x13, 100, RXP_AB_B, &c, &v) && v == 48, "B CAT");
      CHECK(rxp_from_cat(r, 0x13, 30, RXP_AB_B, &c, &v) && v == 30, "B CAT inside"); }
    CHECK(rxp_def(r, RXP_IFG, RXP_AB_B).hi == 60, "B leaves IFG");

    rxp_show(r, RXP_IFG, -20, b, sizeof b); CHECK(!strcmp(b, "0"), "IFG -20 shows %s", b);
    rxp_show(r, RXP_IFG, 60, b, sizeof b);  CHECK(!strcmp(b, "80"), "IFG 60 shows %s", b);
    rxp_show(r, RXP_AGC, 0, b, sizeof b);   CHECK(!strcmp(b, "I"), "AGC 0 shows %s", b);
    rxp_show(r, RXP_AGC, 4, b, sizeof b);   CHECK(!strcmp(b, "V"), "AGC 4 shows %s", b);
    rxp_show(r, RXP_AGC, 5, b, sizeof b);   CHECK(!strcmp(b, "OFF"), "AGC 5 shows %s", b);
    rxp_show(r, RXP_AMP, 1, b, sizeof b);   CHECK(!strcmp(b, "B"), "AMP 1 shows %s", b);
    rxp_show(r, RXP_AMP, 0, b, sizeof b);   CHECK(!strcmp(b, "A"), "AMP 0 shows %s", b);
    rxp_show(r, RXP_HVOL, 73, b, sizeof b); CHECK(!strcmp(b, "73"), "HVOL shows %s", b);

    /* fix-78: a volume set stops at the user's limit, not the panel's 30 */
    CHECK(rxp_svol_limit(30, 20) == 20 && rxp_svol_limit(rxp_clamp(r, RXP_SVOL, RXP_AB_A, 99), 12) == 12, "volume over the limit");
    CHECK(rxp_svol_limit(7, 20) == 7 && rxp_svol_limit(30, 30) == 30, "volume under the limit kept");
    CHECK(rxp_svol_limit(-3, 20) == 0 && rxp_svol_limit(5, -1) == 0, "volume floor");

    printf("rxpanel: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
