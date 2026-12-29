/* Host tests for firmware/wattset: power in one of two forms (docs/reports/watts-power.md). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "wattset.h"
#include "rxvolts.h"

static int failures;
#define CHECKF(c, ...) do { if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c); \
                                         printf(__VA_ARGS__); printf("\n"); } } } while (0)
#define CHECK(c) CHECKF(c, "%s", "")
#define P6 EEPROMCAL_MODEL_PMR171

static const float supplies[] = { 0.0f, 11.0f, 12.0f, 12.9f, 13.8f, 15.0f };
static eepromcal_hfp_t cal;
static uint16_t empty[PWRTAB_ROWS][PWRTAB_POINTS], filled[PWRTAB_ROWS][PWRTAB_POINTS];

static void fill(void)
{
    cal.row_ok = cal.b_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        cal.row[i] = (uint16_t)(50u + i);
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++)
            cal.b[i][k] = (uint8_t)(10u + 4u * k + i);
    }
    const pwrtab_model_t *m = pwrtab_model(P6, 2u);
    static const uint8_t st[PWRTAB_POINTS] = { 8, 11, 14, 17, 20, 25 };
    static const uint16_t dw[PWRTAB_POINTS] = { 12, 30, 60, 100, 150, 210 };
    for (unsigned k = 0; k < PWRTAB_POINTS; k++)
        filled[pwrtab_row(m, 3u)][k] = pwrtab_pack(st[k], dw[k]);   /* 40 m only */
}

static wattset_in_t in(unsigned range, unsigned slot, unsigned kind)
{
    return (wattset_in_t){ .model = P6, .variant = 2u, .range = (uint8_t)range, .slot = (uint8_t)slot,
                           .other = EEPROMCAL_NO_BAND, .kind = (pwrtab_kind_t)kind, .t = &cal, .tab = empty,
                           .volts = 13.8f, .step = 9u };
}

/* A saved step and an older build's watts: batch 11's own call, to the bit, everywhere. */
static void test_as_before(void)
{
    static const uint16_t sets[] = { 0, 10, 55, 200, 500 };
    for (unsigned va = 0; va < 4u; va++)
        for (unsigned rg = 0; rg < 3u; rg++)
            for (unsigned sl = 0; sl < EEPROMCAL_HFP_SLOTS; sl++)
                for (unsigned k = 0; k < PWRTAB_KINDS; k++)
                    for (unsigned c = 0; c < 4u * 31u * 5u; c++) {
                        wattset_in_t i = in(rg, sl, k);
                        i.variant = (uint8_t)va;
                        i.tab = c & 1u ? filled : empty;
                        i.other = c & 2u ? (uint8_t)((sl + 1u) % EEPROMCAL_HFP_SLOTS) : EEPROMCAL_NO_BAND;
                        i.step = (uint8_t)(c / 4u % 31u);
                        i.set_dw = sets[c / 124u];
                        i.cap = c % 3u ? 0u : (uint8_t)(c % 26u);
                        i.built = i.set_dw == 0u;
                        float a = -1.0f, b = -2.0f;
                        pwrtab_drive_t d, e;
                        const int r = wattset_tx_factor(&i, &a, &d);
                        const int q = pwrtab_tx_factor_held(P6, i.variant, &cal, i.range, i.tab, i.slot, i.other, i.kind,
                                                            i.set_dw, i.step, i.cap, PWRTAB_CURRENT_READ, &b, &e);
                        CHECKF(r == q && !memcmp(&a, &b, sizeof a) && d.step == e.step && d.st == e.st,
                               "variant %u range %u slot %u kind %u step %u", va, rg, sl, k, i.step);
                    }
}

static void test_watts(void)
{
    static uint8_t under[2][201];
    for (unsigned rg = 0; rg < 2u; rg++)
        for (unsigned dw = 1; dw <= 200u; dw++)
            under[rg][dw] = wattset_step_under(P6, 2u, (uint8_t)rg, &cal, empty, (uint16_t)dw);
    for (unsigned rg = 0; rg < 2u; rg++)
        for (unsigned sl = 0; sl < WATTSTAB_BANDS; sl++)
            for (unsigned k = 0; k < PWRTAB_KINDS; k++)
                for (unsigned v = 0; v < sizeof supplies / sizeof supplies[0]; v++) {
                    float last = 0.0f;
                    for (unsigned dw = 1; dw <= 200u; dw++) {
                        wattset_in_t i = in(rg, sl, k);
                        i.volts = supplies[v];
                        i.built = 1u;
                        i.set_dw = (uint16_t)dw;
                        float f, g;
                        pwrtab_drive_t d;
                        const int ok = wattset_tx_factor(&i, &f, &d);
                        CHECKF(ok && f >= last && f <= EEPROMCAL_HFP_CAP, "slot %u %u dw", sl, dw);
                        last = f;
                        const wattstab_drive_t w = wattstab_drive((wattstab_key_t){ P6, 2u, (uint8_t)rg, (uint8_t)sl },
                                                                  i.kind, i.volts, (float)dw / 10.0f);
                        CHECKF(d.step == w.pos && (d.st == PWRTAB_MAX) == (w.st == WATTSTAB_MAX), "slot %u %u dw", sl, dw);
                        CHECKF(d.top_dw > 0u && fabsf(d.peak_dw - 10.0f * w.watts) < 0.01f, "slot %u %u dw", sl, dw);
                        /* the step beside it, as an older build keys it: never more, in this mode at these volts */
                        wattset_in_t o = i;
                        o.set_dw = 0u;
                        o.step = under[rg][dw];
                        CHECKF(o.step >= 1u && o.step <= 25u, "%u", o.step);
                        CHECKF(wattset_tx_factor(&o, &g, NULL) && g <= f, "range %u slot %u kind %u %u dw step %u", rg, sl, k, dw, o.step);
                        /* the limits stay on top */
                        i.cap = 4u;
                        o.step = 4u;
                        CHECK(wattset_tx_factor(&i, &f, &d) && wattset_tx_factor(&o, &g, NULL) && f <= g && d.lower);
                        i.cap = 0u;
                        i.limit_dw = 40u;
                        CHECK(wattset_tx_factor(&i, &f, &d) && d.peak_dw <= 40.01f);
                    }
                    wattset_in_t a = in(rg, sl, PWRTAB_K_AM);
                    a.built = 1u;
                    a.volts = supplies[v];
                    a.set_dw = 50u;
                    pwrtab_drive_t d;
                    float f;
                    CHECK(wattset_tx_factor(&a, &f, &d) && fabsf(d.carrier_dw - 12.5f) < 0.01f);    /* AM: a quarter */
                    a.set_dw = 500u;            /* over the hold: the hold's */
                    float h;
                    CHECK(wattset_tx_factor(&a, &f, &d) && d.held && (a.set_dw = 200u, wattset_tx_factor(&a, &h, &d)) && f == h);
                }
}

static void test_other_tables(void)
{
    wattset_in_t i = in(1u, 3u, PWRTAB_K_CW), o;
    float f, g;
    pwrtab_drive_t d;
    i.built = 1u;
    i.set_dw = 50u;
    CHECK(wattset_on_table(&i));
    i.tab = filled;                             /* the user's own table keeps its rule */
    CHECK(!wattset_on_table(&i) && wattset_tx_factor(&i, &f, &d) && d.measured);
    CHECK(pwrtab_tx_factor_held(P6, 2u, &cal, 1u, filled, 3u, EEPROMCAL_NO_BAND, PWRTAB_K_CW, 50u, 9u, 0u, 0, &g, NULL) && f == g);
    for (unsigned rg = 0; rg < 2u; rg++)        /* and the step beside is under it in every mode */
        for (unsigned dw = 10; dw <= 200u; dw++)
            for (unsigned k = 0; k < PWRTAB_KINDS; k++) {
                o = in(rg, 3u, k);
                o.tab = filled;
                o.built = 1u;
                o.set_dw = (uint16_t)dw;
                CHECK(wattset_tx_factor(&o, &f, NULL));
                o.set_dw = 0u;
                o.step = wattset_step_under(P6, 2u, (uint8_t)rg, &cal, filled, (uint16_t)dw);
                CHECKF(wattset_tx_factor(&o, &g, NULL) && (g <= f || o.step == 1u), "range %u kind %u %u dw step %u", rg, k, dw, o.step);
            }
    i = in(1u, 10u, PWRTAB_K_CW);               /* no table: the step */
    i.built = 1u;
    i.set_dw = 200u;
    o = i;
    o.set_dw = 0u;
    CHECK(!wattset_on_table(&i) && wattset_tx_factor(&i, &f, &d) == wattset_tx_factor(&o, &g, NULL) && f == g && !d.measured);
    i = in(1u, 0u, PWRTAB_K_CW);
    i.variant = 1u;
    i.built = 1u;
    i.set_dw = 200u;
    CHECK(!wattset_on_table(&i) && wattset_step_under(P6, 1u, 1u, NULL, NULL, 50u) == 0u);
    for (unsigned a = 0; a < 9u; a++) {         /* between bands: never above the neighbour's */
        i = in(0u, a, PWRTAB_K_FM);
        i.built = 1u;
        i.set_dw = 50u;
        o = i;
        o.slot = (uint8_t)(a + 1u);
        float n;
        CHECK(wattset_tx_factor(&i, &f, NULL) && wattset_tx_factor(&o, &g, NULL));
        i.other = o.slot;
        CHECK(wattset_tx_factor(&i, &n, NULL) && n == (g < f ? g : f));
    }
}

static void test_store_and_channel(void)
{
    uint8_t b;
    for (unsigned v = 0; v <= 0xFFFFu; v++) {
        const uint16_t dw = wattset_unpack((uint16_t)v, &b);
        CHECK(dw == 0u || wattset_pack(dw, b) == v);
        CHECK(v >= 0x8000u ? dw <= 200u && (dw == 0u || b) : !b && dw == (v <= 500u ? v : 0u));
        CHECK(!b || v > 500u);                  /* what batch 11 reads as 0: the step */
    }
    unsigned n = 0;
    for (unsigned v = 0; v < 256u; v++)
        if (wattset_chan_dw((uint8_t)v)) {
            n++;
            CHECK(v > 30u && wattset_chan_byte(wattset_chan_dw((uint8_t)v)) == v);
        }
    CHECK(n == WATTSET_CHAN_N && wattset_chan_byte(0u) == 0u);
    for (unsigned dw = 1; dw <= 500u; dw++)
        CHECK(wattset_chan_dw(wattset_chan_byte((uint16_t)dw)) <= dw && wattset_chan_dw(wattset_chan_byte((uint16_t)dw)) >= 1u);
    for (unsigned dw = 1; dw <= 200u; dw++) {   /* a channel's step is under the figure on both ranges */
        const uint8_t s = wattset_step_under(P6, 2u, 0xFFu, NULL, NULL, (uint16_t)dw);
        CHECK(s >= 1u && s <= wattset_step_under(P6, 2u, 0u, &cal, empty, (uint16_t)dw)
              && s <= wattset_step_under(P6, 2u, 1u, &cal, empty, (uint16_t)dw));
    }
    CHECK(wattset_percent_dw(100u) == 200u && wattset_percent_dw(255u) == 200u && wattset_percent_dw(25u) == 50u && wattset_percent_dw(0u) == 1u);
    for (unsigned p = 1; p <= 100u; p++)
        CHECK(wattset_dw_percent(wattset_percent_dw((uint8_t)p)) == p);
    CHECK(wattset_fm10_refused(1, 28000000u, 149u) && !wattset_fm10_refused(1, 28000000u, 150u) && !wattset_fm10_refused(1, 28000000u, 0u)
          && !wattset_fm10_refused(0, 28000000u, 10u) && !wattset_fm10_refused(1, 27999999u, 10u) && !wattset_fm10_refused(1, 30000000u, 10u));
}

/* The knob, from every step and every figure: down never more drive, up never less, and never past the limits. */
static void test_knob(void)
{
    for (unsigned rg = 0; rg < 2u; rg++)
        for (unsigned sl = 0; sl < WATTSTAB_BANDS; sl++)
            for (unsigned k = 0; k < PWRTAB_KINDS; k++)
                for (unsigned s = 1; s <= 25u + 200u; s++)
                    for (int dir = -1; dir <= 1; dir += 2) {
                        wattset_in_t i = in(rg, sl, k);
                        i.step = (uint8_t)(s <= 25u ? s : 3u);
                        i.set_dw = (uint16_t)(s <= 25u ? 0u : s - 25u);
                        i.built = 1u;
                        i.limit_dw = s & 1u ? 0u : 120u;
                        float f, g;
                        CHECK(wattset_tx_factor(&i, &f, NULL));
                        const uint16_t n = wattset_next(&i, dir);
                        if (n == 0u)
                            continue;
                        i.set_dw = n;
                        CHECKF(wattset_tx_factor(&i, &g, NULL) && (dir < 0 ? g <= f : g >= f) && (dir < 0 || !i.limit_dw || n <= 120u),
                               "range %u slot %u kind %u from %u way %d to %u dw", rg, sl, k, s, dir, n);
                    }
    wattset_in_t i = in(1u, 5u, PWRTAB_K_CW);
    i.step = 1u;
    CHECK(wattset_next(&i, -1) == 0u);          /* 0.1 W would be more than step 1 */
    i.built = 1u;
    i.set_dw = 50u;
    CHECK(wattset_next(&i, 1) == 60u && wattset_next(&i, -1) == 40u);
    i.set_dw = 200u;
    CHECK(wattset_next(&i, 1) == 0u);
}

/* rxvolts: the supply for the drive, only ever read high */
static float run(rxvolts_t *r, uint32_t *ms, unsigned tenths, int rx, uint32_t v)
{
    for (unsigned k = 1; k <= tenths; k++, *ms += 100u)     /* an average each 2.5 s, as the meters make them */
        rxvolts_tick(r, *ms, rx, k % 25u ? 0u : v);
    return rxvolts_get(r);
}
static void test_rxvolts(void)
{
    static rxvolts_t r;
    uint32_t ms = 0xFFFFF000u;                              /* over the clock's wrap */
    CHECK(rxvolts_get(&r) == 0.0f && run(&r, &ms, 25, 1, 899) == 0.0f);     /* none yet, none believed */
    CHECK(run(&r, &ms, 25, 1, 1380) == 13.8f);
    CHECK(run(&r, &ms, 25, 1, 1290) == 13.8f);                              /* the highest, not the last */
    CHECK(run(&r, &ms, 600, 0, 1150) == 13.8f);                             /* a minute keyed: neither read nor aged */
    CHECK(run(&r, &ms, 25, 1, 1190) == 13.8f);                              /* still low after the unkey */
    CHECK(run(&r, &ms, 150, 1, 1290) == 12.9f);                             /* 15 s of receive later: the supply now */
    static rxvolts_t q;
    ms = 0;
    (void)run(&q, &ms, 20, 1, 0);
    (void)run(&q, &ms, 3, 0, 0);
    rxvolts_tick(&q, ms, 1, 1150);                          /* an average part keyed is dropped, the next is not */
    CHECK(rxvolts_get(&q) == 0.0f);
    rxvolts_tick(&q, ms + 80u, 1, 1210);
    rxvolts_tick(&q, ms + 90u, 1, 1190);                    /* two in one second: the higher */
    CHECK(rxvolts_get(&q) == 12.1f);
    rxvolts_tick(&q, ms + 60000u, 1, 0);                    /* a minute with no tick: nothing left */
    CHECK(rxvolts_get(&q) == 0.0f);
}

/* a step's figure: never under what the step gives, none over the limits */
static void test_step_dw(void)
{
    for (unsigned range = 0; range < 2u; range++)
        for (unsigned slot = 0; slot < WATTSTAB_BANDS; slot++) {
            wattset_in_t w = in(range, slot, PWRTAB_K_CW);
            w.set_dw = 50; w.built = 1u; w.volts = 12.5f;
            for (uint8_t s = 1; s <= 25u; s++) {
                const float g = wattstab_watts((wattstab_key_t){ w.model, w.variant, (uint8_t)range, (uint8_t)slot }, PWRTAB_K_CW, 12.5f, s);
                const uint16_t dw = wattset_step_dw(&w, s);
                const float tp = wattstab_drive((wattstab_key_t){ w.model, w.variant, (uint8_t)range, (uint8_t)slot }, PWRTAB_K_CW, 12.5f, 1000.0f).pos;
                CHECK(g > 20.0f || s > tp ? dw == 0u : dw >= 1u && dw / 10.0f >= g - 0.001f && dw / 10.0f < g + 0.1001f);
                w.limit_dw = 40;
                CHECK(wattset_step_dw(&w, s) == (dw > 40u ? 0u : dw));
                w.limit_dw = 0;
            }
            CHECK(wattset_step_dw(&w, 0) == 0u && wattset_step_dw(&w, 26) == 0u);
            w.range = 0xFFu;                                /* the calibration not read */
            CHECK(wattset_step_dw(&w, 10) == 0u && !wattset_on_table(&w));
        }
}

/* A made-up short row: 60 m ends at step 14.5, as it did before its own readings (review-watts-fix 1). The step kept
 * beside a figure that band can't give is under the row's end too, not only under the figure's step elsewhere */
wattstab_drive_t __real_wattstab_drive(wattstab_key_t key, pwrtab_kind_t kind, float v, float watts);
wattstab_drive_t __wrap_wattstab_drive(wattstab_key_t key, pwrtab_kind_t kind, float v, float watts);
static int short_row;
wattstab_drive_t __wrap_wattstab_drive(wattstab_key_t key, pwrtab_kind_t kind, float v, float watts)
{
    wattstab_drive_t d = __real_wattstab_drive(key, kind, v, watts);
    if (short_row && key.band == 2u && d.pos > 14.5f) {
        d.st = WATTSTAB_MAX;
        d.pos = 14.5f;
        d.watts = wattstab_watts(key, kind, v, 14.5f);
    }
    return d;
}
static void test_short_row(void)
{
    for (uint8_t rg = 1; rg < 2u; rg++) {        /* range 0: its real rows hold the step at 14 already */
        CHECK(wattset_step_under(P6, 2u, rg, &cal, empty, 200u) > 14u);     /* the real rows: more at 20 W */
        short_row = 1;
        for (unsigned dw = 1; dw <= 200u; dw++)
            CHECKF(wattset_step_under(P6, 2u, rg, &cal, empty, (uint16_t)dw) <= 14u, "range %u %u dw", rg, dw);
        short_row = 0;
    }
}

/* watts-screen: a power's words, the plain stops, the stray figures */
static void words(void)
{
    char t[20];
#define TXT(k, dw, a, w) CHECK(strcmp(wattset_text(WATTSET_SHOW_ ## k, dw, a, t, sizeof t), w) == 0)
    TXT(SET, 50, 0, "5W"); TXT(SET, 5, 0, "0.5W"); TXT(SET, 200, 0, "20W"); TXT(SET, 55, 0, "5.5W"); TXT(SET, 50, 100, "5W (10)");
    TXT(MOST, 148, 0, "15W MAX"); TXT(MOST, 17, 0, "1.7W MAX"); TXT(ABOUT, 33, 0, "~3W"); TXT(ABOUT, 4, 0, "~0.4W"); TXT(ABOUT, 20, 0, "~2W");
    TXT(SET_NEAR, 50, 0, "about 5W"); TXT(SET_NEAR, 55, 0, "about 5.5W"); TXT(SET_NEAR, 50, 100, "about 5W (10)"); TXT(MOST_NEAR, 148, 0, "about 15W MAX");
    CHECK(wattset_shown(WATTSET_SHOW_SET_NEAR, 55) == 55u && wattset_shown(WATTSET_SHOW_MOST_NEAR, 148) == 150u);
    {   /* vu-watts-2: a range */
        char r[20];
        CHECK(strcmp(wattset_text(WATTSET_SHOW_RANGE, 50, 30, r, sizeof r), "3 to 5W") == 0 && strcmp(wattset_text(WATTSET_SHOW_RANGE, 50, 25, r, sizeof r), "2.5 to 5W") == 0);
        CHECK((unsigned)WATTSET_SHOW_RANGE == 7u && wattset_show_at(WATTSET_SHOW_RANGE, 0) == WATTSET_SHOW_RANGE);     /* 3 bits */
    }
    for (int k = WATTSET_SHOW_STEP; k <= WATTSET_SHOW_NOTX; k++) {
        const wattset_show_t n = wattset_show_at((wattset_show_t)k, 0);
        CHECK(wattset_show_at((wattset_show_t)k, 1) == (wattset_show_t)k && (unsigned)n < 8u);
        CHECK(n == (k == WATTSET_SHOW_SET ? WATTSET_SHOW_SET_NEAR : k == WATTSET_SHOW_MOST ? WATTSET_SHOW_MOST_NEAR : (wattset_show_t)k));
    }
    CHECK(wattset_stop(0, 1) == 1u && wattset_stop(200, 1) == 0u && wattset_stop(1, -1) == 0u && wattset_stop(201, -1) == 200u && wattset_stop(70, 1) == 80u && wattset_stop(70, -1) == 60u);
    for (uint16_t d = 0; (d = wattset_stop(d, 1)) != 0u;) CHECK(wattset_chan_dw(wattset_chan_byte(d)) == d);   /* a channel holds each */
    CHECK(wattset_stray(18100000u, 5) && wattset_stray(18100000u, 30) && !wattset_stray(18100000u, 3) && !wattset_stray(18100000u, 40) && !wattset_stray(14200000u, 10));
}

int main(void)
{
    words();
    test_rxvolts();
    fill();
    test_short_row();
    test_as_before();
    test_watts();
    test_other_tables();
    test_store_and_channel();
    test_knob();
    test_step_dw();
    printf("wattset: %d failures\n", failures);
    return failures != 0;
}
