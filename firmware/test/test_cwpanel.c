/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/rxpanel/cwpanel: each CW control's edges, step and wrap,
 * each CAT clamp (0x2F-0x37, 0x08), the 0x2E bytes (key mode 1/2/0), and the
 * receive controls' 0x2E bytes (rxp_param_byte).
 */
#include <stdio.h>
#include <string.h>
#include "cwpanel.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { cwp_ctl_t c; int lo, hi, step, def, wrap; uint8_t cmd; } want_t;
static const want_t want[] = {
    { CWP_KEY, 0, 2, 1, 0, 1, 0x2F },       { CWP_STG, 0, 15, 1, 5, 0, 0x30 },
    { CWP_STF, 400, 2000, 10, 750, 0, 0x31 }, { CWP_DELAY, 0, 50, 1, 8, 0, 0x32 },
    { CWP_C33, 1, 2, 1, 1, 1, 0x33 },       { CWP_PRACTICE, 0, 1, 1, 0, 1, 0x34 },
    { CWP_SPEED, 5, 48, 1, 20, 0, 0x35 },   { CWP_DECODE, 0, 1, 1, 1, 1, 0x36 },
    { CWP_THRESH, 1, 50, 1, 32, 0, 0x37 },
};
/* cmd, wire byte, control, field value */
typedef struct { uint8_t cmd, d; cwp_ctl_t c; int v; } cat_t;
static const cat_t cats[] = {
    { 0x2F, 0, CWP_KEY, 0 }, { 0x2F, 1, CWP_KEY, 1 }, { 0x2F, 2, CWP_KEY, 2 },
    { 0x2F, 3, CWP_KEY, 2 }, { 0x2F, 255, CWP_KEY, 2 },
    { 0x30, 0, CWP_STG, 0 }, { 0x30, 15, CWP_STG, 15 }, { 0x30, 16, CWP_STG, 15 },
    { 0x31, 0, CWP_STF, 400 }, { 0x31, 39, CWP_STF, 400 }, { 0x31, 40, CWP_STF, 400 },
    { 0x31, 41, CWP_STF, 410 }, { 0x31, 75, CWP_STF, 750 }, { 0x31, 200, CWP_STF, 2000 },
    { 0x31, 201, CWP_STF, 2000 }, { 0x31, 255, CWP_STF, 2000 },
    { 0x32, 0, CWP_DELAY, 0 }, { 0x32, 50, CWP_DELAY, 50 }, { 0x32, 51, CWP_DELAY, 50 },
    { 0x33, 0, CWP_C33, 1 }, { 0x33, 1, CWP_C33, 2 }, { 0x33, 4, CWP_C33, 2 },
    { 0x33, 255, CWP_C33, 2 },
    { 0x34, 0, CWP_PRACTICE, 0 }, { 0x34, 1, CWP_PRACTICE, 1 }, { 0x34, 2, CWP_PRACTICE, 1 },
    { 0x35, 0, CWP_SPEED, 5 }, { 0x35, 4, CWP_SPEED, 5 }, { 0x35, 5, CWP_SPEED, 5 },
    { 0x35, 48, CWP_SPEED, 48 }, { 0x35, 49, CWP_SPEED, 48 },
    { 0x08, 3, CWP_SPEED, 5 }, { 0x08, 20, CWP_SPEED, 20 }, { 0x08, 99, CWP_SPEED, 48 },
    { 0x36, 0, CWP_DECODE, 0 }, { 0x36, 1, CWP_DECODE, 1 }, { 0x36, 2, CWP_DECODE, 1 },
    { 0x37, 0, CWP_THRESH, 1 }, { 0x37, 1, CWP_THRESH, 1 }, { 0x37, 50, CWP_THRESH, 50 },
    { 0x37, 51, CWP_THRESH, 50 },
};

int main(void)
{
    const cwp_row_t *r = cwp_row(6, 0);
    CHECK(r == &cwp_rows[0] && r->stand_in == 1, "PMR-171 row");
    for (unsigned m = 0; m < 9; m++)
        CHECK(cwp_row((uint8_t)m, 1) == &cwp_rows[0], "model %u on the PMR-171 row", m);
    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
        const want_t *w = &want[i];
        const rxp_ctl_def_t *d = &r->ctl[w->c];
        CHECK(d->lo == w->lo && d->hi == w->hi && d->step == w->step && d->def == w->def
              && d->wrap == w->wrap && d->cat_cmd == w->cmd, "table %d", w->c);
        CHECK(cwp_clamp(r, w->c, w->lo - 1) == w->lo && cwp_clamp(r, w->c, w->hi + 1) == w->hi,
              "clamp %d", w->c);
        CHECK(cwp_step(r, w->c, w->hi, 1) == (w->wrap ? w->lo : w->hi), "top %d", w->c);
        CHECK(cwp_step(r, w->c, w->lo, -1) == (w->wrap ? w->hi : w->lo), "bottom %d", w->c);
        CHECK(cwp_step(r, w->c, w->lo, 1) == w->lo + w->step, "up %d", w->c);
        CHECK(cwp_step(r, w->c, w->hi, -1) == w->hi - w->step, "down %d", w->c);
        /* every value in range: set by CAT and read back by 0x2E (key mode aside) */
        for (int v = w->lo; v <= w->hi; v += w->step) {
            if (w->c == CWP_KEY) continue;
            cwp_ctl_t c; int32_t f;
            uint8_t b = cwp_to_cat(r, w->c, v);
            CHECK(cwp_from_cat(r, w->cmd, b, &c, &f) == 1 && c == w->c && f == v,
                  "round trip %d %d", w->c, v);
        }
    }
    for (unsigned i = 0; i < sizeof cats / sizeof cats[0]; i++) {
        const cat_t *t = &cats[i];
        cwp_ctl_t c = CWP_COUNT; int32_t f = -1;
        CHECK(cwp_from_cat(r, t->cmd, t->d, &c, &f) == 1 && c == t->c && f == t->v,
              "CAT %02X %u gave %d %d", t->cmd, t->d, c, (int)f);
    }
    static const uint8_t none[] = { 0x00, 0x13, 0x2C, 0x2E, 0x38, 0x55 };
    for (unsigned i = 0; i < sizeof none; i++) {
        cwp_ctl_t c; int32_t f;
        CHECK(cwp_from_cat(r, none[i], 1, &c, &f) == 0, "not a CW level %02X", none[i]);
    }
    /* 0x2E bytes: key mode as the stock reports it, the scales, out of range clipped */
    CHECK(cwp_to_cat(r, CWP_KEY, CWP_KEY_AUTO_L) == 1 && cwp_to_cat(r, CWP_KEY, CWP_KEY_AUTO_R) == 2
          && cwp_to_cat(r, CWP_KEY, CWP_KEY_KEY) == 0, "key mode 1/2/0");
    CHECK(cwp_to_cat(r, CWP_STF, 750) == 75 && cwp_to_cat(r, CWP_STF, 2000) == 200
          && cwp_to_cat(r, CWP_STF, 10000) == 200 && cwp_to_cat(r, CWP_STF, 0) == 40, "STF / 10");
    CHECK(cwp_to_cat(r, CWP_C33, 1) == 0 && cwp_to_cat(r, CWP_C33, 2) == 1, "0x33 value - 1");
    CHECK(cwp_to_cat(r, CWP_SPEED, 60) == 48 && cwp_to_cat(r, CWP_THRESH, 32) == 32, "speed, threshold");
    char b[8];
    cwp_show(r, CWP_KEY, 0, b, sizeof b); CHECK(!strcmp(b, "AUTO-L"), "%s", b);
    cwp_show(r, CWP_KEY, 1, b, sizeof b); CHECK(!strcmp(b, "AUTO-R"), "%s", b);
    cwp_show(r, CWP_KEY, 2, b, sizeof b); CHECK(!strcmp(b, "KEY"), "%s", b);
    cwp_show(r, CWP_DECODE, 1, b, sizeof b); CHECK(!strcmp(b, "ON"), "%s", b);
    cwp_show(r, CWP_PRACTICE, 0, b, sizeof b); CHECK(!strcmp(b, "OFF"), "%s", b);
    cwp_show(r, CWP_STF, 750, b, sizeof b); CHECK(!strcmp(b, "750"), "%s", b);
    /* the receive controls' 0x2E bytes (bw-cat-trace § 4) */
    const rxp_row_t *x = rxp_row(6, 0);
    CHECK(rxp_param_byte(x, RXP_SVOL, 0, 16) == 16 && rxp_param_byte(x, RXP_HVOL, 0, 73) == 23
          && rxp_param_byte(x, RXP_BAS, 0, -20) == 0 && rxp_param_byte(x, RXP_TRB, 0, 20) == 40
          && rxp_param_byte(x, RXP_RFG, 0, 40) == 40 && rxp_param_byte(x, RXP_IFG, 0, 20) == 40
          && rxp_param_byte(x, RXP_SQL, 0, 12) == 12 && rxp_param_byte(x, RXP_AMP, 0, 1) == 1
          && rxp_param_byte(x, RXP_NR, 0, 160) == 160 && rxp_param_byte(x, RXP_NB, 0, 15) == 15,
          "receive bytes");
    CHECK(rxp_param_byte(x, RXP_AGC, 0, 0) == 1 && rxp_param_byte(x, RXP_AGC, 0, 4) == 5
          && rxp_param_byte(x, RXP_AGC, 0, 5) == 0, "AGC + 1, OFF 0");
    CHECK(rxp_param_byte(x, RXP_PEAK, 0, 750) == 15 && rxp_param_byte(x, RXP_PEAK, 0, 5000) == 100,
          "peak / 50");
    CHECK(rxp_param_byte(x, RXP_RFG, 1, 100) == 48, "B clips RFG");
    if (fails) { printf("cwpanel: %d CHECK(s) failed\n", fails); return 1; }
    printf("cwpanel: all tests passed\n");
    return 0;
}
