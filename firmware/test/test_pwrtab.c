/* Host tests for firmware/pwrtab: the per-unit power table. All watts here are made up. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pwrtab.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

#define P6 EEPROMCAL_MODEL_PMR171
static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

/* Made-up points with P (0.1 W) = 0.8 x step^2: the drive amplitude follows the step. */
static void square_law(uint16_t pts[PWRTAB_POINTS])
{
    pts[0] = pwrtab_pack(5, 20);  pts[1] = pwrtab_pack(10, 80);  pts[2] = pwrtab_pack(15, 180);
    pts[3] = pwrtab_pack(20, 320); pts[4] = pwrtab_pack(25, 500); pts[5] = 0xFFFFu;
}
static void set(uint16_t pts[PWRTAB_POINTS], const uint8_t *s, const uint16_t *w, unsigned n)
{
    for (unsigned i = 0; i < PWRTAB_POINTS; i++)
        pts[i] = i < n ? pwrtab_pack(s[i], w[i]) : 0xFFFFu;
}

static void test_ids(void)
{
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    CHECK(m && pwrtab_model(P6, 3) == m && pwrtab_model(0, 2) == NULL && pwrtab_model(5, 0) == NULL);
    CHECK(pwrtab_rows(m) == 14u && pwrtab_store_end(m) == 964u);
    CHECK(pwrtab_store_id(m, 0, 0) == 880u && pwrtab_store_id(m, 0, 5) == 885u && pwrtab_store_id(m, 1, 0) == 886u);
    CHECK(pwrtab_store_id(m, 11, 0) == 946u && pwrtab_store_id(m, 14, 0) == 952u && pwrtab_store_id(m, 15, 5) == 963u);
    CHECK(pwrtab_store_id(m, 12, 0) == 0u && pwrtab_store_id(m, 13, 0) == 0u && pwrtab_store_id(m, 16, 0) == 0u);
    CHECK(pwrtab_store_id(m, 17, 0) == 0u && pwrtab_store_id(m, 0, 6) == 0u && pwrtab_store_id(NULL, 0, 0) == 0u);
    static uint8_t seen[1024];
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++)
        for (uint8_t p = 0; p < PWRTAB_POINTS; p++) {
            const uint16_t id = pwrtab_store_id(m, slot, p);
            CHECK((id != 0u) == (eepromcal_hfp_row_ids[slot] != 0u));
            if (id) {
                CHECK(id >= 880u && id < 964u && !seen[id]);
                seen[id] = 1;
            }
        }
}

static void test_pack_and_store(void)
{
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint8_t s;
    uint16_t w;
    CHECK(pwrtab_pack(25, 2047) == 0xCFFFu && pwrtab_pack(1, 0) == 0x0800u);
    CHECK(pwrtab_pack(0, 100) == 0u && pwrtab_pack(32, 100) == 0u && pwrtab_pack(5, 2048) == 0u);
    CHECK(!pwrtab_unpack(0u, &s, &w) && !pwrtab_unpack(0xFFFFu, &s, &w) && !pwrtab_unpack(0x07FFu, &s, &w));
    for (uint8_t st = 1; st <= 25; st++)
        CHECK(pwrtab_unpack(pwrtab_pack(st, (uint16_t)(st * 81u)), &s, &w) && s == st && w == st * 81u);
    /* the store round trip on every slot: the link's two fields into a blank store and back */
    static uint16_t store[1024];
    memset(store, 0xFF, sizeof store);
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++)
        for (uint8_t p = 0; p < PWRTAB_POINTS; p++) {
            const uint16_t id = pwrtab_store_id(m, slot, p);
            if (!id)
                continue;
            CHECK(pwrtab_set_dw(&store[id], (uint16_t)(slot * 100u + p)) == 0);
            CHECK(pwrtab_set_step(m, 0u, &store[id], (uint8_t)(1u + (slot + p) % 25u)) == 0);
        }
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++)
        for (uint8_t p = 0; p < PWRTAB_POINTS; p++) {
            const uint16_t id = pwrtab_store_id(m, slot, p);
            if (id)
                CHECK(pwrtab_unpack(store[id], &s, &w) && s == 1u + (slot + p) % 25u && w == slot * 100u + p);
        }
    CHECK(store[879] == 0xFFFFu && store[964] == 0xFFFFu);   /* nothing outside the table's ids */
    uint16_t v = pwrtab_pack(7, 123);
    CHECK(pwrtab_set_step(m, 0u, &v, 26) == -1 && v == pwrtab_pack(7, 123));
    CHECK(pwrtab_set_dw(&v, 2048) == -1 && v == pwrtab_pack(7, 123));
    CHECK(pwrtab_set_step(m, 0u, &v, 0) == 0 && !pwrtab_unpack(v, &s, &w) && pwrtab_set_step(m, 0u, &v, 7) == 0 && v == pwrtab_pack(7, 123));
}

static void test_interpolation(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u;
    t.b_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        t.row[i] = (uint16_t)(50u + i);
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++)
            t.b[i][k] = (uint8_t)(10u + 4u * k + i);
    }
    uint16_t pts[PWRTAB_POINTS];
    square_law(pts);
    pwrtab_drive_t d;
    for (uint8_t slot = 0; slot <= EEPROMCAL_HFP_SLOTS; slot++) {
        const pwrtab_status_t st = pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 125, 0, &d);
        if (slot >= EEPROMCAL_HFP_SLOTS || !eepromcal_hfp_row_ids[slot]) {
            CHECK(st == PWRTAB_BADARG && d.step == 0.0f && d.factor == 0.0f);
            continue;
        }
        /* 12.5 W between 8 W at step 10 and 18 W at step 15, on the root of P: step 12.5 */
        CHECK(st == PWRTAB_OK && d.measured && near(d.step, 12.5f) && d.top_step == 25u && d.top_dw == 500u);
        CHECK(near(d.factor, (float)t.row[slot] / 100.0f * 0.55f * 12.5f / 25.0f));
        CHECK(near(d.peak_dw, 125.0f) && near(d.carrier_dw, 125.0f));
        /* variant 3: the factor between the whole steps' B (12: S 9, 13: S 10) */
        CHECK(pwrtab_drive(P6, 3, &t, slot, 0, pts, PWRTAB_K_STEADY, 125, 0, &d) == PWRTAB_OK && near(d.step, 12.5f));
        CHECK(near(d.factor, ((float)t.b[slot][8] + (float)t.b[slot][9]) / 2.0f / 100.0f * 0.55f));
        /* on a point: its step; 2 W, the anchor's point, is used */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 320, 0, &d) == PWRTAB_OK && near(d.step, 20.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 20, 0, &d) == PWRTAB_OK && near(d.step, 5.0f));
        /* below the lowest point: the root of P from it */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 10, 0, &d) == PWRTAB_OK && near(d.step, 5.0f * sqrtf(0.5f)));
    }
    /* points in any order in the store; one under 2 W left out of the drive */
    const uint8_t s1[] = { 25, 10, 2, 20, 5, 15 };
    const uint16_t w1[] = { 500, 80, 15, 320, 20, 180 };
    set(pts, s1, w1, 6);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_STEADY, 125, 0, &d) == PWRTAB_OK && near(d.step, 12.5f));
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_STEADY, 10, 0, &d) == PWRTAB_OK && near(d.step, 5.0f * sqrtf(0.5f)));
    /* the floor: step 1 at the least */
    const uint8_t s2[] = { 3 };
    const uint16_t w2[] = { 300 };
    set(pts, s2, w2, 1);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_STEADY, 10, 0, &d) == PWRTAB_OK && near(d.step, 1.0f));
    /* Q3: SSB at the peak, no carrier; AM's carrier a quarter */
    square_law(pts);
    CHECK(pwrtab_carrier_dw(PWRTAB_K_AM, 200.0f) == 50.0f && pwrtab_carrier_dw(PWRTAB_K_SSB, 200.0f) == 0.0f && pwrtab_carrier_dw(PWRTAB_K_FM, 200.0f) == 200.0f);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_SSB, 200, 0, &d) == PWRTAB_OK && near(d.step, sqrtf(250.0f))
          && near(d.peak_dw, 200.0f) && d.carrier_dw == 0.0f);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_AM, 200, 0, &d) == PWRTAB_OK && near(d.step, sqrtf(250.0f))
          && near(d.peak_dw, 200.0f) && near(d.carrier_dw, 50.0f));
    /* no factor (TX values not known): refused */
    t.row_ok = 0u;
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_STEADY, 125, 0, &d) == PWRTAB_NOFACTOR && d.step == 0.0f && d.factor == 0.0f);
}

static void test_top(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        t.row[i] = 70u;
    uint16_t pts[PWRTAB_POINTS];
    pwrtab_drive_t d;
    pwrtab_slot_t c;
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    /* 18 W to 19 W to 20 W: two in a row under 7.2 %, so the top is step 15's 18 W */
    const uint8_t s1[] = { 5, 10, 15, 20, 22, 25 };
    const uint16_t w1[] = { 20, 80, 180, 190, 200, 210 };
    set(pts, s1, w1, 6);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 6u && c.top == 2u);
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        if (!eepromcal_hfp_row_ids[slot])
            continue;
        /* Q1: past the top, the top and its watts */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 250, 0, &d) == PWRTAB_MAX && near(d.step, 15.0f)
              && d.top_step == 15u && d.top_dw == 180u && near(d.peak_dw, 180.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 180, 0, &d) == PWRTAB_OK && near(d.step, 15.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_AM, 250, 0, &d) == PWRTAB_MAX && near(d.peak_dw, 180.0f)
              && near(d.carrier_dw, 45.0f) && near(d.step, 15.0f));
    }
    /* one step under 7.2 % alone doesn't end it */
    const uint8_t s2[] = { 5, 10, 15, 20, 25 };
    const uint16_t w2[] = { 20, 80, 180, 190, 300 };
    set(pts, s2, w2, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 4u);
    const uint16_t w3[] = { 20, 80, 180, 320, 330 };    /* the last point alone low: no second */
    set(pts, s2, w3, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 4u);
    const uint16_t w4[] = { 20, 80, 180, 192, 205 };    /* 6.7 % then 6.8 %: steps 20 and 25 end it */
    set(pts, s2, w4, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 2u);
    const uint16_t w5[] = { 20, 80, 180, 194, 209 };    /* 7.8 % then 7.7 %: rising enough */
    set(pts, s2, w5, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 4u);
}

static void test_refused(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        t.row[i] = 70u;
    uint16_t pts[PWRTAB_POINTS];
    pwrtab_drive_t d;
    const uint8_t s1[] = { 5, 10, 15 };
    const uint16_t fall[] = { 80, 70, 90 }, flat[] = { 20, 20, 80 };   /* a dip, a flat run before the top */
    const uint8_t dup[] = { 5, 10, 10 };
    const uint16_t wdup[] = { 20, 80, 90 };
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        if (!eepromcal_hfp_row_ids[slot])
            continue;
        set(pts, s1, fall, 3);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 50, 7, &d) == PWRTAB_FALLING && d.step == 0.0f && d.factor == 0.0f);
        set(pts, s1, flat, 3);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 50, 7, &d) == PWRTAB_FALLING);
        set(pts, dup, wdup, 3);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 50, 7, &d) == PWRTAB_FALLING);
        /* out of range: the set figure, the kind, a stored step past 25, the model */
        square_law(pts);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 9, 7, &d) == PWRTAB_BADARG && d.step == 0.0f);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 501, 7, &d) == PWRTAB_BADARG);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 10, 7, &d) == PWRTAB_OK
              && pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 500, 7, &d) == PWRTAB_OK);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_KINDS, 100, 7, &d) == PWRTAB_BADARG);
        CHECK(pwrtab_drive(0, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        pts[5] = pwrtab_pack(26, 600);   /* pwr-watts-top30: past A 0's top of 25 */
        CHECK(pwrtab_drive(P6, 0, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        pts[5] = pwrtab_pack(31, 600);   /* and past A 2's top of 30 */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        /* Q2: not measured (blank, or only points under 2 W): the user's step, marked */
        memset(pts, 0xFF, sizeof pts);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_UNMEASURED && !d.measured
              && near(d.step, 7.0f) && near(d.factor, 0.70f * 0.55f * 7.0f / 25.0f) && d.top_step == 0u);
        /* steps-30 (#214): A 2's top is 30 on ranges 0 and 1, a stored step past it held there */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 30.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 1, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 30.0f));   /* range-1-hold: was held at 12 */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 31, &d) == PWRTAB_UNMEASURED && near(d.step, 30.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 1, pts, PWRTAB_K_STEADY, 100, 31, &d) == PWRTAB_UNMEASURED && near(d.step, 30.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 1, pts, PWRTAB_K_STEADY, 100, 13, &d) == PWRTAB_UNMEASURED && near(d.step, 13.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 0, &d) == PWRTAB_UNMEASURED && near(d.step, 1.0f));
        pts[0] = pwrtab_pack(1, 5);
        pts[1] = pwrtab_pack(3, 19);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_UNMEASURED && near(d.step, 7.0f));
    }
}

/* fix round: a PA at its limit reads flat past the top (steps 24 and 25 both 32 W): the 0.3 dB
 * rule puts the top at step 20's 30 W, and the table is used, not refused */
static void test_flat_past_top(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        t.row[i] = 70u;
    uint16_t pts[PWRTAB_POINTS];
    pwrtab_drive_t d;
    pwrtab_slot_t c;
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    const uint8_t s1[] = { 10, 15, 20, 22, 24, 25 };
    const uint16_t w1[] = { 80, 180, 300, 310, 320, 320 };
    set(pts, s1, w1, 6);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 6u && c.top == 2u && c.step[c.top] == 20u && c.dw[c.top] == 300u);
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        if (!eepromcal_hfp_row_ids[slot])
            continue;
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 500, 7, &d) == PWRTAB_MAX
              && d.top_step == 20u && d.top_dw == 300u && near(d.step, 20.0f));
    }
    /* second round: flat at the top ends the table at its first highest point */
    const uint8_t s2[] = { 10, 15, 20, 25 };
    const uint16_t w2[] = { 80, 180, 300, 300 };
    set(pts, s2, w2, 4);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 4u && c.top == 2u);
    /* flat before the top is still refused */
    const uint16_t w3[] = { 80, 180, 180, 300 };
    set(pts, s2, w3, 4);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_FALLING);
}

/* second round: a PA that saturates reads the same at its last two or three steps, with the step
 * under them more than 0.3 dB lower. The top is the first point of the highest reading; the points
 * after it are not checked and not used. A dip or a flat run before the top is still refused. */
static void test_saturating(void)
{
    eepromcal_hfp_t t;
    memset(&t, 0, sizeof t);
    t.row_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        t.row[i] = 70u;
    uint16_t pts[PWRTAB_POINTS];
    pwrtab_drive_t d;
    pwrtab_slot_t c;
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    const uint8_t s2[] = { 5, 10, 15, 20, 25 };
    const uint16_t w2[] = { 20, 80, 180, 320, 320 };            /* the last two equal */
    set(pts, s2, w2, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 5u && c.top == 3u && c.step[c.top] == 20u && c.dw[c.top] == 320u);
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        if (!eepromcal_hfp_row_ids[slot])
            continue;
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 500, 7, &d) == PWRTAB_MAX
              && d.top_step == 20u && d.top_dw == 320u && near(d.step, 20.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 180, 7, &d) == PWRTAB_OK && near(d.step, 15.0f));
    }
    const uint8_t s3[] = { 5, 10, 15, 20, 22, 25 };
    const uint16_t w3[] = { 20, 80, 180, 320, 320, 320 };       /* the last three equal */
    set(pts, s3, w3, 6);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 6u && c.top == 3u && c.dw[c.top] == 320u);
    const uint16_t w4[] = { 20, 80, 180, 320, 310 };            /* a dip past the top */
    set(pts, s2, w4, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 3u);
    const uint16_t w5[] = { 20, 80, 70, 320, 320 };             /* a dip before the top */
    set(pts, s2, w5, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_FALLING);
    const uint16_t w6[] = { 20, 80, 80, 320, 320 };             /* flat before the top */
    set(pts, s2, w6, 5);
    pwrtab_check(m, 0u, pts, &c);
    CHECK(c.st == PWRTAB_FALLING);
}

/* pwr-watts: the drive for the power setting in watts (pwrtab_tx_factor) and the 28 MHz loop's target */
static void hfp_fill(eepromcal_hfp_t *t)
{
    memset(t, 0, sizeof *t);
    t->row_ok = 1u;
    t->b_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        t->row[i] = (uint16_t)(50u + i);
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++)
            t->b[i][k] = (uint8_t)(10u + 4u * k + i);
    }
}

static void test_watts(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    const uint16_t sets[] = { 10, 25, 125, 320, 500 };
    unsigned slots = 0;
    for (uint8_t variant = 2; variant <= 3; variant++)
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        float step_f = 0, f = -1;
        const int step_ok = eepromcal_hfp_factor(P6, variant, &t, slot, 0, eepromcal_hfp_step(25, 0), &step_f);
        if (pwrtab_row(m, slot) < 0) {
            /* a slot with no row: the step as before, whatever the setting */
            CHECK(pwrtab_tx_factor(P6, variant, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &f, NULL)
                  == step_ok && (!step_ok || f == step_f));
            continue;
        }
        slots++;
        float top_f = 0;
        CHECK(eepromcal_hfp_factor(P6, variant, &t, slot, 0, 25, &top_f));
        for (unsigned i = 0; i < sizeof sets / sizeof sets[0]; i++) {
            pwrtab_drive_t d, o;
            CHECK(pwrtab_tx_factor(P6, variant, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, sets[i], 25, &f, &o) == 1);
            /* the table's drive, not the user's step 25 */
            CHECK(pwrtab_drive(P6, variant, &t, slot, 0, tab[pwrtab_row(m, slot)], PWRTAB_K_STEADY, sets[i], 25, &d) == PWRTAB_OK);
            CHECK(f == d.factor && o.factor == f && o.measured == 1u && near(o.carrier_dw, (float)sets[i]));
            CHECK(f <= top_f && (sets[i] == 500 ? f == top_f : f < step_f));
        }
        /* 12.5 W on a square-law table: step 12.5, the user's step (hidden with watts set) changing nothing
         * while no lower level is asked for; a lower level asked for wins (test_lower, review-66 finding 1) */
        float f2 = 0;
        CHECK(pwrtab_tx_factor(P6, variant, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 125, 3, &f2, NULL) == 1);
        CHECK(pwrtab_tx_factor(P6, variant, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 125, 25, &f, NULL) == 1 && f == f2);
        /* PWR-W off (0): the step as before, table or not */
        for (uint8_t us = 1; us <= 25; us += 6) {
            float sf = 0;
            const int ok = eepromcal_hfp_factor(P6, variant, &t, slot, 0, eepromcal_hfp_step(us, 0), &sf);
            CHECK(pwrtab_tx_factor(P6, variant, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 0, us, &f, NULL) == ok && f == sf);
        }
    }
    CHECK(slots == 2u * pwrtab_rows(m));

    /* never past the slot's top: steps 22 and 25 each under 0.3 dB over the one below, the top is step 20 (32 W) */
    const uint8_t s1[] = { 5, 10, 15, 20, 22, 25 };
    const uint16_t w1[] = { 20, 80, 180, 320, 330, 335 };
    set(tab[3], s1, w1, 6);
    const uint8_t slot3 = 3;
    CHECK(pwrtab_row(m, slot3) == 3);
    float f20 = 0, f25 = 0, f = 0;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot3, 0, 20, &f20) && eepromcal_hfp_factor(P6, 2, &t, slot3, 0, 25, &f25) && f20 < f25);
    pwrtab_drive_t o;
    for (uint16_t w = 320; w <= 500; w += 30) {
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot3, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, w, 25, &f, &o) == 1);
        CHECK(near(f, f20) && o.top_step == 20u && o.top_dw == 320u && (w == 320 ? o.st == PWRTAB_OK : o.st == PWRTAB_MAX));
    }
    square_law(tab[3]);

    /* full-power: the 80 m slot's factor at the table's top is the rule's own, and never past it */
    const int r80 = pwrtab_row(m, EEPROMCAL_BI_80M);
    CHECK(r80 >= 0);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, EEPROMCAL_BI_80M, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 500, 25, &f, NULL) == 1);
    const float raw = (float)t.row[EEPROMCAL_BI_80M] / 100.0f * EEPROMCAL_HFP_CAP;
    CHECK(near(f, raw));
    for (uint16_t w = 10; w <= 500; w += 10) {
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, EEPROMCAL_BI_80M, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, w, 25, &f, NULL) == 1);
        CHECK(f <= raw + 1e-6f);
    }

    /* a band not measured (Q2): the user's step, as today, at any setting */
    memset(tab[5], 0xFF, sizeof tab[5]);
    for (uint8_t us = 1; us <= 25; us += 4) {
        float sf = 0;
        CHECK(eepromcal_hfp_factor(P6, 2, &t, 5, 0, eepromcal_hfp_step(us, 0), &sf));
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 5, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, us, &f, &o) == 1);
        CHECK(f == sf && o.st == PWRTAB_UNMEASURED && o.measured == 0u);
    }
    square_law(tab[5]);

    /* between bands: never above the neighbour's drive for the same setting */
    for (unsigned i = 0; i < PWRTAB_POINTS; i++)
        tab[7][i] = tab[6][i] ? pwrtab_pack((uint8_t)(tab[6][i] >> PWRTAB_STEP_SHIFT), (uint16_t)((tab[6][i] & PWRTAB_DW_MASK) * 2u)) : 0u;
    float fa = 0, fb = 0;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 6, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &fa, NULL) == 1);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 7, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &fb, NULL) == 1 && fb < fa);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 6, 7, PWRTAB_K_STEADY, 200, 25, &f, NULL) == 1 && f == fb);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 7, 6, PWRTAB_K_STEADY, 200, 25, &f, NULL) == 1 && f == fb);
    square_law(tab[7]);

    /* refused: a falling table, a setting out of range, no factor */
    const uint16_t w2[] = { 20, 80, 70, 320, 320 };
    set(tab[4], s1, w2, 5);
    f = 1;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &f, NULL) == 0 && f == 0.0f);
    square_law(tab[4]);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 5, 25, &f, NULL) == 0 && f == 0.0f);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 501, 25, &f, NULL) == 0);
    eepromcal_hfp_t none;
    memset(&none, 0, sizeof none);
    CHECK(pwrtab_tx_factor(P6, 2, &none, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &f, NULL) == 0);
    CHECK(pwrtab_tx_factor(P6, 2, &none, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 0, 25, &f, NULL) == 0);

    /* Q3: SSB and AM read the table at the set peak, each at its own level at one factor: the same drive (batch-12) */
    pwrtab_drive_t ds, da;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_SSB, 320, 25, &fa, &ds) == 1 && near(ds.step, 20.0f));
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 320, 25, &fb, &da) == 1 && near(da.step, 20.0f)
          && fabsf(fb * 1.0f - fa * 1.037f) < 1e-4f && da.carrier_dw == 80.0f);

    /* the 28 MHz FM loop's target: the set watts, the slot's top past it, never above the stock's 20 W */
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 125, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 125, 20.0f, 20.0f), 12.5f));
    CHECK(near(pwrtab_loop_target_w(&o, 0, 16.0f, 20.0f), 16.0f));       /* PWR-W off: the step's */
    {   /* pwr-watts-up-2: the loop reads meter-fit's watts exactly when its target is the table's */
        pwrtab_drive_t r = o;
        r.st = PWRTAB_FALLING;
        CHECK(pwrtab_loop_fit(&o, 125) == 1 && pwrtab_loop_fit(&o, 0) == 0 && pwrtab_loop_fit(NULL, 125) == 0
              && pwrtab_loop_fit(&r, 125) == 0);
    }
    {   /* fix-66-2 (review-protect finding 1): the loop's cap step: the drive's step rounded up, under the top */
        const uint8_t c = pwrtab_loop_cap_step(&o, 125, 25);
        CHECK(o.step > 1.0f && o.step < (float)o.top_step && (float)c >= o.step && (float)c < o.step + 1.0f && c <= o.top_step);
        CHECK(pwrtab_loop_cap_step(&o, 0, 7) == 7);                      /* PWR-W off: the steps' cap */
        pwrtab_drive_t lo = o;
        lo.lower = 1u;
        CHECK(pwrtab_loop_cap_step(&lo, 125, 2) == 2 && pwrtab_loop_cap_step(&lo, 125, 25) == c);   /* a lower level asked for */
        lo.measured = 0u;
        CHECK(pwrtab_loop_cap_step(&lo, 125, 4) == 4 && pwrtab_loop_cap_step(NULL, 125, 4) == 4);   /* not measured: the steps' */
    }
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 500, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 500, 4.0f, 20.0f), 20.0f));
    CHECK(pwrtab_loop_cap_step(&o, 500, 4) == o.top_step && o.top_step == 25u);   /* fix-66-2: 50 W, the top's cap */
    set(tab[4], s1, w1, 6);                                              /* top 32 W: 50 W set gives 32 W, held to 20 */
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 150, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 150, 4.0f, 20.0f), 15.0f));
    memset(tab[4], 0, sizeof tab[4]);                                    /* not measured: the step's */
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 150, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 150, 4.0f, 20.0f), 4.0f));
    CHECK(near(pwrtab_loop_target_w(NULL, 150, 4.0f, 20.0f), 4.0f));
    CHECK(pwrtab_loop_fit(&o, 150) == 0);                                /* pwr-watts-up-2: not measured, the stock's F */
}

/* #53 review point 2, review of 0c30e230 on #66 blocking 2: a point is stored only by its save, as the rows
 * show it; the keys set each half many times (each press sets the value) and the store never moves until then. */
static void test_edit(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint8_t slot = 0;
    while (pwrtab_row(m, slot) < 0)
        slot++;
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    uint16_t *pt = &tab[pwrtab_row(m, slot)][2];
    const uint16_t was = *pt;
    float f0 = 0, f = 0;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 100, 25, &f0, NULL) == 1);
    pwrtab_edit_t e;
    pwrtab_edit_open(&e, *pt);
    /* each half set more than once, in either order: the store and the drive as they were */
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 2) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 4) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 20) == 0 && *pt == was && e.step == 20u);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 40) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 400) == 0 && *pt == was && e.dw == 400u);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 100, 25, &f, NULL) == 1 && f == f0);
    /* out of range: refused, nothing held changes */
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, PWRTAB_DW_MAX + 1u) == -1 && *pt == was && e.dw == 400u);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 26) == -1 && *pt == was && e.step == 20u);
    CHECK(pwrtab_edit_set(NULL, 0u, &e, PWRTAB_EDIT_STEP, 3) == -1 && pwrtab_edit_save(m, 0u, &e, NULL) == -1 && *pt == was);
    /* the save: one write of what is shown, the edit opened again from it */
    CHECK(pwrtab_edit_save(m, 0u, &e, pt) == 1 && *pt == pwrtab_pack(20, 400) && e.have == 0u && e.step == 20u && e.dw == 400u);
    /* his example: step 25, then 2, 3, 0 typed into the watts: 23.0 W shown, 23.0 W stored (0.2 W before) */
    *pt = 0xFFFFu;
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 2) == 0 && pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 25) == 0);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 2) == 0 && *pt == 0xFFFFu);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 23) == 0 && *pt == 0xFFFFu);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 230) == 0 && *pt == 0xFFFFu && e.step == 25u && e.dw == 230u);
    CHECK(pwrtab_edit_save(m, 0u, &e, pt) == 1 && *pt == pwrtab_pack(25, 230));
    /* going up from a 2.0 W point a press at a time: 3.0 W after the first press is never stored */
    for (unsigned i = 0; i < PWRTAB_POINTS; i++)
        tab[pwrtab_row(m, slot)][i] = 0xFFFFu;      /* the band's one point */
    *pt = pwrtab_pack(10, 20);
    f0 = 0;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 30, 25, &f0, NULL) == 1);
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 30) == 0 && *pt == pwrtab_pack(10, 20));
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 30, 25, &f, NULL) == 1 && f == f0);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 40) == 0 && pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 50) == 0
          && *pt == pwrtab_pack(10, 20));
    CHECK(pwrtab_edit_save(m, 0u, &e, pt) == 1 && *pt == pwrtab_pack(10, 50));
    /* a step with no watts: nothing stored */
    *pt = 0xFFFFu;
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 7) == 0 && pwrtab_edit_save(m, 0u, &e, pt) == -1 && *pt == 0xFFFFu);
    /* step 0 empties the point, at its save only */
    *pt = pwrtab_pack(10, 50);
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 0) == 0 && *pt == pwrtab_pack(10, 50));
    CHECK(pwrtab_edit_save(m, 0u, &e, pt) == 1 && *pt == 0u && !pwrtab_unpack(*pt, NULL, NULL));
    /* a blank store opens as an empty edit */
    pwrtab_edit_open(&e, 0xFFFFu);
    CHECK(e.step == 0u && e.dw == 0u && e.have == 0u);
}

/* Not a fix (the key-up recomputes, radio_management.c's switch to TX): the drive at key-up after a mode,
 * a band and a frequency change, each from the state at that key-up, as RadioManagement_SetPowerLevel's
 * call to Pmr171EepromCal_TxFactor gives it. A drive left from the state before would differ. */
/* #66 round 7 (Aram's review of 8008eb39, point 1): Save point refused while TX is on or asked for, the edit kept;
 * the same call after unkey stores it. */
static void test_point_save(void)
{
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    pwrtab_edit_t e;
    uint16_t store = pwrtab_pack(10, 80);
    pwrtab_edit_open(&e, store);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 15) == 0 && pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_DW, 18) == 0);
    CHECK(pwrtab_point_save(m, 0u, &e, 1, 1, &store) == PWRTAB_SAVE_BUSY && store == pwrtab_pack(10, 80));   /* keyed */
    CHECK(e.step == 15u && e.dw == 18u);                                                     /* the edit kept */
    CHECK(pwrtab_point_save(m, 0u, &e, 1, 1, NULL) == PWRTAB_SAVE_BUSY);                         /* busy first */
    CHECK(pwrtab_point_save(m, 0u, &e, 1, 0, NULL) == PWRTAB_SAVE_NONE);
    CHECK(pwrtab_point_save(m, 0u, &e, 0, 0, &store) == PWRTAB_SAVE_SAME && store == pwrtab_pack(10, 80));
    CHECK(pwrtab_point_save(m, 0u, &e, 1, 0, &store) == PWRTAB_SAVE_DONE && store == pwrtab_pack(15, 18));
    pwrtab_edit_open(&e, 0);
    CHECK(pwrtab_edit_set(m, 0u, &e, PWRTAB_EDIT_STEP, 12) == 0);
    CHECK(pwrtab_point_save(m, 0u, &e, 1, 0, &store) == PWRTAB_SAVE_WATTS && store == pwrtab_pack(15, 18));
}

static void test_keyup_after_change(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint8_t a = 0, b;
    while (pwrtab_row(m, a) < 0)
        a++;
    b = (uint8_t)(a + 1u);
    while (pwrtab_row(m, b) < 0)
        b++;
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    for (unsigned p = 0; p < PWRTAB_POINTS; p++) {   /* band b makes half the watts at each step */
        uint8_t s; uint16_t w;
        if (pwrtab_unpack(tab[pwrtab_row(m, b)][p], &s, &w))
            tab[pwrtab_row(m, b)][p] = pwrtab_pack(s, (uint16_t)(w / 2u));
    }
    struct { uint8_t slot, other; pwrtab_kind_t kind; } ch[] = {
        { a, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY },   /* FM on band a */
        { a, EEPROMCAL_NO_BAND, PWRTAB_K_AM },       /* mode: AM */
        { a, EEPROMCAL_NO_BAND, PWRTAB_K_SSB },      /* mode: USB (the peak, as steady) */
        { b, EEPROMCAL_NO_BAND, PWRTAB_K_SSB },      /* band: b */
        { b, a, PWRTAB_K_SSB },                      /* frequency: between b and a */
        { a, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY },   /* back to FM on a */
    };
    float prev = -1, first = -1;
    for (unsigned i = 0; i < sizeof ch / sizeof ch[0]; i++) {
        float f = 0;
        pwrtab_drive_t d, o;
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, ch[i].slot, ch[i].other, ch[i].kind, 100, 25, &f, NULL) == 1);
        CHECK(pwrtab_drive(P6, 2, &t, ch[i].slot, 0, tab[pwrtab_row(m, ch[i].slot)], ch[i].kind, 100, 25, &d) == PWRTAB_OK);
        if (ch[i].other == EEPROMCAL_NO_BAND)
            CHECK(f == d.factor);
        else {
            CHECK(pwrtab_drive(P6, 2, &t, ch[i].other, 0, tab[pwrtab_row(m, ch[i].other)], ch[i].kind, 100, 25, &o) == PWRTAB_OK);
            CHECK(f == (d.factor < o.factor ? d.factor : o.factor));
        }
        if (i == 0)
            first = f;
        else if (i == 2)                            /* SSB reads the table at the set figure, as steady, and */
            CHECK(near(f, first * 8438.0f / 10000.0f));   /* takes 0.875 / 1.037 of its drive (review-66 finding 3) */
        else if (i == 5)
            CHECK(f == first && f != prev);         /* back to FM on a: a's FM drive again */
        else if (i > 0)
            CHECK(f != prev);                       /* the change moves the drive: a stale one would show */
        printf("keyup %u: slot %u other %u kind %d factor %.4f\n", i, ch[i].slot, ch[i].other, (int)ch[i].kind, (double)f);
        prev = f;
    }
}

/* review-66 finding 1 and 2: a lower level asked for (pwrtab_tx_factor_cap's cap_step) wins over the setting:
 * each path the glue gives it for, and the 28 MHz loop's target. The glue that picks cap_step
 * (radio_management.c) isn't built on the host. */
static void test_lower(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    uint8_t slot = 2;
    while (pwrtab_row(m, slot) < 0)
        slot++;
    struct { const char *what; pwrtab_kind_t kind; uint8_t cap; } c[] = {
        { "PA temperature step-down while keyed (FM)", PWRTAB_K_STEADY, 1 },
        { "PA temperature step-down while keyed (SSB)", PWRTAB_K_SSB, 1 },
        { "SWR sweep carrier at the lowest step", PWRTAB_K_TUNE, 1 },
        { "tuner carrier at the lowest step", PWRTAB_K_TUNE, 1 },
        { "the user's own tune power, step 5", PWRTAB_K_TUNE, 5 },
        { "AM's hold at step 2", PWRTAB_K_AM, 2 },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        float f = -1, fc = 0, fset = 0;
        pwrtab_drive_t o;
        CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(c[i].cap, 0), &fc));
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, c[i].kind, 500, 25, &fset, NULL) == 1);
        CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, c[i].kind, 500, 25, c[i].cap, &f, &o) == 1);
        CHECK(fc < fset && f == fc && o.lower == 1u && o.capped == 1u);
        /* the setting already lower: it stays */
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, c[i].kind, 10, 25, &fset, NULL) == 1);
        CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, c[i].kind, 10, 25, c[i].cap, &f, &o) == 1);
        CHECK(f == (fset < fc ? fset : fc) && o.lower == 1u);
        /* steps (PWR-W off): the step in effect, never above the cap */
        CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, c[i].kind, 0, c[i].cap, c[i].cap, &f, NULL) == 1 && f == fc);
        printf("lower: %s: factor %.4f, at 1 W set %.4f\n", c[i].what, (double)fc, (double)fset);
    }
    /* between bands: the lower of both slots' asked steps */
    uint8_t b = (uint8_t)(slot + 1u);
    while (pwrtab_row(m, b) < 0)
        b++;
    float f = 0, f1 = 0, f2 = 0;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, 1, &f1) && eepromcal_hfp_factor(P6, 2, &t, b, 0, 1, &f2));
    CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, b, PWRTAB_K_STEADY, 500, 25, 1, &f, NULL) == 1 && f == (f1 < f2 ? f1 : f2));
    /* the asked step's factor not known: refused, never the setting's */
    eepromcal_hfp_t none;
    memset(&none, 0, sizeof none);
    f = 1;
    CHECK(pwrtab_tx_factor_cap(P6, 2, &none, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 500, 25, 1, &f, NULL) == 0 && f == 0.0f);
    /* the 28 MHz loop: 20 W set, step 1 asked for: the step's target */
    pwrtab_drive_t o;
    CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, 1, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 200, 0.8f, 20.0f), 0.8f));
    CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 50, 25, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 50, 20.0f, 20.0f), 5.0f));   /* the setting lower: its target */
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 200, 0.8f, 20.0f), 20.0f));  /* none asked: the setting's */
}

/* review-66 finding 3: the drive ratio per kind; notes 5 and 7 */
static void test_kinds_and_notes(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    uint8_t slot = 2;
    while (pwrtab_row(m, slot) < 0)
        slot++;
    const uint16_t *pts = tab[pwrtab_row(m, slot)];
    pwrtab_drive_t fm, k;
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 200, 25, &fm) == PWRTAB_OK);
    const pwrtab_kind_t ratio[] = { PWRTAB_K_SSB, PWRTAB_K_DIGI, PWRTAB_K_TUNE };
    for (unsigned i = 0; i < 3; i++) {
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, ratio[i], 200, 25, &k) == PWRTAB_OK);
        CHECK(near(k.step, fm.step) && near(k.factor, fm.factor * 8438.0f / 10000.0f));
    }
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_CW, 200, 25, &k) == PWRTAB_OK);
    CHECK(near(k.step, fm.step) && near(k.factor, fm.factor * 8750.0f / 10000.0f));   /* #66: CW 0.875 until measured */
    CHECK(near(k.carrier_dw, 200.0f));
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_KINDS, 200, 25, &k) == PWRTAB_BADARG);
    /* not measured: the user's step, no ratio (the step as before) */
    uint16_t blank[PWRTAB_POINTS] = { 0 };
    float sf = 0;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(7, 0), &sf));
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, blank, PWRTAB_K_SSB, 200, 7, &k) == PWRTAB_UNMEASURED && k.factor == sf);

    /* note 5: table B (variant A 3) with a made-up row above its top under step 25: never past the top's factor */
    for (unsigned i = 0; i + 1u < EEPROMCAL_HFP_STEPS; i++)
        t.b[slot][i] = 200u;
    float ftop = 0, f12 = 0;
    CHECK(eepromcal_hfp_factor(P6, 3, &t, slot, 0, 25, &ftop) && eepromcal_hfp_factor(P6, 3, &t, slot, 0, 12, &f12));
    CHECK(f12 > ftop);                              /* the row does rise past the top here */
    CHECK(pwrtab_drive(P6, 3, &t, slot, 0, pts, PWRTAB_K_STEADY, 125, 25, &k) == PWRTAB_OK);
    CHECK(k.step > 12.0f && k.step < 13.0f && k.factor <= ftop);
    printf("note 5: step %.2f factor %.4f, top step's %.4f\n", (double)k.step, (double)k.factor, (double)ftop);
    hfp_fill(&t);

    /* note 7: a neighbour whose table is refused (falling): compared with its step's factor */
    uint8_t b = (uint8_t)(slot + 1u);
    while (pwrtab_row(m, b) < 0)
        b++;
    const uint8_t s1[] = { 1, 5, 10, 15, 20 };
    const uint16_t w2[] = { 20, 80, 70, 320, 320 };
    set(tab[pwrtab_row(m, b)], s1, w2, 5);
    float fa = 0, f = 0, fs = 0;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 3, &fa, NULL) == 1);
    CHECK(eepromcal_hfp_factor(P6, 2, &t, b, 0, eepromcal_hfp_step(3, 0), &fs) && fs < fa);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, b, PWRTAB_K_STEADY, 200, 3, &f, NULL) == 1 && f == fs);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, b, PWRTAB_K_STEADY, 200, 25, &f, NULL) == 1 && f == fa);
}

/* pwr-hold-20: the 20 W hold until a supply current reading exists (the owner's Q9, Q11). */
static void test_hold(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    char b[PWRTAB_HOLD_NOTE];
    CHECK(m && m->hold_dw == 200u && m->hold_until_current == 1u && PWRTAB_CURRENT_READ == 0);
    CHECK(pwrtab_hold_dw(m, 0) == 200u && pwrtab_hold_dw(m, 1) == 0u && pwrtab_hold_dw(NULL, 0) == 0u);
    /* the setting: 20 W taken, 20.5 W refused with the hold named; steps never; lifted once current is read */
    CHECK(pwrtab_hold_refused(m, 0, 200, b, sizeof b) == NULL && pwrtab_hold_refused(m, 0, 0, b, sizeof b) == NULL);
    CHECK(pwrtab_hold_refused(m, 0, 205, b, sizeof b) == b && strcmp(b, "20 W MAX UNTIL SUPPLY CURRENT IS READ") == 0);
    CHECK(pwrtab_hold_refused(m, 1, 500, b, sizeof b) == NULL);
    pwrtab_model_t m2 = *m;             /* the note follows the figure: 30 W (a 7.5 A fuse), 20.5 W */
    m2.hold_dw = 300u;
    CHECK(pwrtab_hold_refused(&m2, 0, 305, b, sizeof b) == b && strcmp(b, "30 W MAX UNTIL SUPPLY CURRENT IS READ") == 0);
    CHECK(pwrtab_hold_refused(&m2, 0, 300, b, sizeof b) == NULL);
    m2.hold_dw = 205u;
    CHECK(pwrtab_hold_refused(&m2, 0, 210, b, sizeof b) == b && strcmp(b, "20.5 W MAX UNTIL SUPPLY CURRENT IS READ") == 0);
    /* the drive: never past the table's 20 W point, every slot with a row, both variants, every kind */
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    const uint16_t sets[] = { 100, 200, 205, 320, 500 };
    unsigned n = 0;
    for (uint8_t variant = 2; variant <= 3; variant++)
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        const int r = pwrtab_row(m, slot);
        if (r < 0)
            continue;
        pwrtab_drive_t p20;
        CHECK(pwrtab_drive(P6, variant, &t, slot, 0, tab[r], PWRTAB_K_STEADY, 200, 25, &p20) == PWRTAB_OK);
        for (unsigned k = 0; k < PWRTAB_KINDS; k++)
        for (unsigned i = 0; i < sizeof sets / sizeof sets[0]; i++) {
            float f = -1;
            pwrtab_drive_t d;
            CHECK(pwrtab_tx_factor_held(P6, variant, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])tab, slot, EEPROMCAL_NO_BAND,
                                        (pwrtab_kind_t)k, sets[i], 25, 0, PWRTAB_CURRENT_READ, &f, &d) == 1);
            CHECK(f <= p20.factor + 1e-6f && d.hold_dw == 200u && d.held == (sets[i] > 200u) && near(d.hold_step, p20.step));
            if (k == PWRTAB_K_STEADY && sets[i] >= 200u)
                CHECK(near(f, p20.factor) && near(d.carrier_dw, 200.0f));
            if (k == PWRTAB_K_STEADY && sets[i] >= 200u)   /* the 28 MHz loop: target 20 W, cap step under the point */
                CHECK(near(pwrtab_loop_target_w(&d, sets[i], 20.0f, 20.0f), 20.0f)
                      && pwrtab_loop_cap_step(&d, sets[i], 25) == (uint8_t)p20.step);
            n++;
        }
        /* the same setting, read once a current reading exists: the hold no longer applies (the drive reaches 32 W) */
        float fl = 0, fh = 0;
        CHECK(pwrtab_tx_factor_held(P6, variant, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])tab, slot, EEPROMCAL_NO_BAND,
                                    PWRTAB_K_STEADY, 320, 25, 0, 1, &fl, NULL) == 1
              && pwrtab_tx_factor_held(P6, variant, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])tab, slot, EEPROMCAL_NO_BAND,
                                       PWRTAB_K_STEADY, 320, 25, 0, 0, &fh, NULL) == 1 && fl > fh);
    }
    CHECK(n > 0u);
    /* loop cap below the hold: the drive's step rounded up, as before (100 dw: step 11.2, cap 12) */
    {
        pwrtab_drive_t d;
        float f;
        uint8_t slot = 0;
        while (pwrtab_row(m, slot) < 0)
            slot++;
        CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])tab, slot, EEPROMCAL_NO_BAND,
                                    PWRTAB_K_STEADY, 100, 25, 0, 0, &f, &d) == 1 && pwrtab_loop_cap_step(&d, 100, 25) == 12u);
        /* steps (0) and a band not measured: the user's step, as before; the hold has no watts there */
        float fs = 0, fu = 0, f25 = 0;
        uint16_t empty[PWRTAB_ROWS][PWRTAB_POINTS];
        memset(empty, 0xFF, sizeof empty);
        CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(25, 0), &f25));
        CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])tab, slot, EEPROMCAL_NO_BAND,
                                    PWRTAB_K_STEADY, 0, 25, 0, 0, &fs, &d) == 1 && near(fs, f25) && d.hold_dw == 0u);
        CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, (const uint16_t (*)[PWRTAB_POINTS])empty, slot, EEPROMCAL_NO_BAND,
                                    PWRTAB_K_STEADY, 500, 25, 0, 0, &fu, &d) == 1 && near(fu, f25) && d.hold_step == 0.0f
              && pwrtab_loop_cap_step(&d, 500, 25) == 25u);
    }
}

/* am-level: AM on every slot, power ranges 0 and 1, each of steps 1 to 30 and a cap at each of 0, 1, 6, 14 and 25. In steps its
 * factor is SSB's own; in watts (measured points) no more than the step cap's, and its peak (the factor itself) never over
 * SSB's (1.037) at the same figure and cap, but at the lowest step, where both are 1 W or less */
static void test_am_limits(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    const uint16_t (*tb)[PWRTAB_POINTS] = (const uint16_t (*)[PWRTAB_POINTS])tab;
    static const uint8_t caps[] = { 0, 1, 6, 14, 25 };
    unsigned n = 0, w = 0;
    for (uint8_t range = 0; range <= 1u; range++)
        for (uint8_t slot = 0; slot < 64u; slot++) {
            if (pwrtab_row(m, slot) < 0)
                continue;
            for (unsigned c = 0; c < sizeof caps; c++) {
                float last = 0.0f;
                for (uint8_t s = 1; s <= 30u; s++, n++) {
                    float a = -1, u = -2, k = 0;
                    const int ra = pwrtab_tx_factor_held(P6, 2, &t, range, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 0, s, caps[c], PWRTAB_CURRENT_READ, &a, NULL);
                    const int ru = pwrtab_tx_factor_held(P6, 2, &t, range, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_SSB, 0, s, caps[c], PWRTAB_CURRENT_READ, &u, NULL);
                    CHECK(ra == 1 && ru == 1 && a == u && a >= last && a > 0.0f);
                    last = a;
                    if (caps[c]) CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, range, eepromcal_hfp_step_v(caps[c], P6, range, 2), &k) && a <= k);
                    for (unsigned dw = 10; s == 25u && dw <= 200u; dw += 10u, w++) {
                        pwrtab_drive_t d;
                        CHECK(pwrtab_tx_factor_held(P6, 2, &t, range, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, (uint16_t)dw, s, caps[c], PWRTAB_CURRENT_READ, &a, &d) == 1);
                        CHECK(pwrtab_tx_factor_held(P6, 2, &t, range, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_SSB, (uint16_t)dw, s, caps[c], PWRTAB_CURRENT_READ, &u, NULL) == 1);
                        CHECK(d.step <= 1.0f || a <= u * 1.037f);
                        if (caps[c]) CHECK(a <= k);
                    }
                }
            }
        }
    CHECK(n >= 2u * 10u * 5u * 30u && w >= 2u * 10u * 5u * 20u);
}

/* pwr-hold-20: AM in watts: the figure is the peak, the carrier a quarter of it (batch-12). am-level: in steps AM runs on the step set */
static void test_am_watts(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    uint8_t slot = 0;
    while (pwrtab_row(m, slot) < 0)
        slot++;
    const uint16_t (*tb)[PWRTAB_POINTS] = (const uint16_t (*)[PWRTAB_POINTS])tab;
    pwrtab_drive_t p20, d;
    float f = 0, f2 = 0, f1 = 0;
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, tab[pwrtab_row(m, slot)], PWRTAB_K_STEADY, 200, 25, &p20) == PWRTAB_OK);
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(2, 0), &f2));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(1, 0), &f1));
    /* watts, 20 W set: the table's 20 W, read in FM at 0.875 of the factor where AM peaks at 1; more than step 2 gave */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 200, 2,
                                0, PWRTAB_CURRENT_READ, &f, &d) == 1);
    CHECK(near(f, p20.factor * 0.875f) && near(d.step, p20.step) && near(d.carrier_dw, 50.0f) && near(d.peak_dw, 200.0f)
          && !d.capped && f > f2);
    /* over the hold (a stored 32 W): the same 20 W peak */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 320, 2,
                                0, PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, p20.factor * 0.875f) && d.held);
    /* a lower level asked for still wins: the temperature step-down or a tune at step 1 */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 200, 2, 1,
                                PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, f1) && d.capped);
    /* am-level: steps: the user's step 25, no hold at step 2 */
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(25, 0), &f1));
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 0, 25,
                                0, PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, f1) && f > f2);
    test_am_limits();
}

/* Review of 0c30e230 on #66, blocking 1: watts set and the band's table refused: the key-up is refused, on
 * every band and in every mode (the 28 MHz FM loop would fall back to the step's watts). His 10 m example. */
static void test_tx_refused(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    const uint8_t s[] = { 5, 10, 15, 20 };
    const uint16_t bad[] = { 20, 80, 18, 180 };     /* 5/2.0, 10/8.0, 15/1.8 (mistyped), 20/18.0 W */
    const uint16_t good[] = { 20, 80, 130, 180 };
    unsigned rows = 0;
    for (uint8_t slot = 0; slot < 64u; slot++) {
        if (pwrtab_row(m, slot) < 0)
            continue;
        rows++;
        for (unsigned k = 0; k < (unsigned)PWRTAB_KINDS; k++) {
            const pwrtab_kind_t kind = (pwrtab_kind_t)k;
            for (unsigned r = 0; r < PWRTAB_ROWS; r++)
                set(tab[r], s, bad, 4);
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 50, 25, 0) == PWRTAB_FALLING);    /* 5 W */
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 500, 25, 0) == PWRTAB_FALLING);   /* over the hold */
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 50, 25, 1) == PWRTAB_FALLING);    /* no hold */
            float f = 1.0f;
            CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, kind, 50, 25, 0, 0, &f, NULL) == 0);
            {   /* #66 round 7 (Aram, 10 m FM at 5 W): the table refused while keyed lowers the loop, never the step's 20 W
                 * and cap 25 */
                pwrtab_drive_t d;
                CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, kind, 50, 25, 0, 0, &f, &d) == 0
                      && d.st == PWRTAB_FALLING);
                CHECK(pwrtab_loop_target_w(&d, 50, 20.0f, 20.0f) == 0.0f && pwrtab_loop_cap_step(&d, 50, 25) == 1u);
                CHECK(pwrtab_loop_target_w(&d, 0, 20.0f, 20.0f) == 20.0f && pwrtab_loop_cap_step(&d, 0, 25) == 25u);   /* steps */
            }
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 0, 25, 0) == PWRTAB_OK);          /* steps */
            for (unsigned r = 0; r < PWRTAB_ROWS; r++)
                set(tab[r], s, good, 4);
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 50, 25, 0) == PWRTAB_OK);
            memset(tab, 0xFF, sizeof tab);                                                         /* not measured: Q2 */
            CHECK(pwrtab_tx_refused(P6, 2, &t, 0, tab, slot, kind, 50, 25, 0) == PWRTAB_OK);
        }
    }
    CHECK(rows == pwrtab_rows(m) && rows > 0u);
    CHECK(pwrtab_tx_refused(P6, 2, &t, 0, NULL, 0, PWRTAB_K_STEADY, 50, 25, 0) != PWRTAB_OK || pwrtab_row(m, 0) < 0);
}

/* Review of 0c30e230 on #66: with the setting off (0), the drive is the step's, as before power in watts, in every
 * mode and whatever the table holds (a falling one included). */
static void test_off_unchanged(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    const uint8_t s[] = { 5, 10, 15, 20 };
    const uint16_t bad[] = { 20, 80, 18, 180 };
    for (unsigned r = 0; r < PWRTAB_ROWS; r++) {
        if (r % 2u)
            set(tab[r], s, bad, 4);
        else
            square_law(tab[r]);
    }
    unsigned n = 0;
    for (uint8_t slot = 0; slot < 64u; slot++) {
        if (pwrtab_row(m, slot) < 0)
            continue;
        for (unsigned k = 0; k < (unsigned)PWRTAB_KINDS; k++)
            for (uint8_t step = 1; step <= 25u; step++) {
                float f = -1.0f, g = -2.0f;
                pwrtab_drive_t d;
                CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(step, 0), &g));
                CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, (pwrtab_kind_t)k, 0, step, 0, 0, &f, &d) == 1);
                CHECK(f == g && !d.measured && !d.held);
                CHECK(pwrtab_loop_target_w(&d, 0, 7.0f, 20.0f) == 7.0f && pwrtab_loop_cap_step(&d, 0, step) == step);
                n++;
            }
    }
    CHECK(n > 0u);
}

/* fix-66-8: the watts top per band (the owner, 17 Dec 2026): 20 W on every HF band, watts off (0, the steps) on
 * 6 m, 2 m and 70 cm until measured; keyed by model and variant, nothing for a model with no rows. */
static void test_watts_top(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    for (unsigned r = 0; r < PWRTAB_ROWS; r++)
        square_law(tab[r]);
    static const uint8_t hf[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 15, 16 };
    for (uint8_t variant = 2; variant <= 3; variant++) {
        /* HF: 20 W, the figure at most the top, the setting's help as it is */
        for (unsigned i = 0; i < sizeof hf; i++) {
            CHECK(pwrtab_watts_top_dw(P6, variant, hf[i]) == 200u);
            CHECK(pwrtab_watts_set(P6, variant, hf[i], 150u) == 150u && pwrtab_watts_set(P6, variant, hf[i], 300u) == 200u);
            CHECK(pwrtab_watts_set(P6, variant, hf[i], 0u) == 0u && pwrtab_watts_note(P6, variant, hf[i]) == NULL);
        }
        /* 6 m (10, on the HF drive path): watts off, the drive as at steps, the help says why */
        CHECK(pwrtab_watts_top_dw(P6, variant, 10u) == 0u && pwrtab_watts_set(P6, variant, 10u, 200u) == 0u);
        CHECK(pwrtab_watts_note(P6, variant, 10u) != NULL);
        float fw = -1, fs = -2;
        const int rw = pwrtab_tx_factor_held(P6, variant, &t, 0, tab, 10u, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY,
                                             pwrtab_watts_set(P6, variant, 10u, 200u), 12u, 0u, PWRTAB_CURRENT_READ, &fw, NULL);
        CHECK(rw == pwrtab_tx_factor_held(P6, variant, &t, 0, tab, 10u, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY,
                                          0u, 12u, 0u, PWRTAB_CURRENT_READ, &fs, NULL) && fw == fs);
        /* 2 m (12) and 70 cm (13): watts off, the help says why */
        CHECK(pwrtab_watts_top_dw(P6, variant, 12u) == 0u && pwrtab_watts_set(P6, variant, 12u, 200u) == 0u);
        CHECK(pwrtab_watts_top_dw(P6, variant, 13u) == 0u && pwrtab_watts_set(P6, variant, 13u, 200u) == 0u);
        CHECK(pwrtab_watts_note(P6, variant, 12u) != NULL && pwrtab_watts_note(P6, variant, 13u) != NULL);
        CHECK(strlen(pwrtab_watts_note(P6, variant, 12u)) <= 84u);   /* about the length of the row's own help */
        /* fix-66-9 (Aram, 17 Dec): with watts set, "STEP n, NOT MEASURED" on every band that runs on steps */
        static const uint8_t on_steps[] = { 10u, 12u, 13u, 14u };
        for (unsigned i = 0; i < sizeof on_steps; i++) {
            CHECK(pwrtab_unmeasured_step(P6, variant, on_steps[i], 200u, 25u, 0) == 25u);
            CHECK(pwrtab_unmeasured_step(P6, variant, on_steps[i], 20u, 3u, 1) == 3u);
            CHECK(pwrtab_unmeasured_step(P6, variant, on_steps[i], 0u, 25u, 0) == 0u);
        }
        for (unsigned i = 0; i < sizeof hf; i++) {
            CHECK(pwrtab_unmeasured_step(P6, variant, hf[i], 200u, 7u, 0) == 0u);
            CHECK(pwrtab_unmeasured_step(P6, variant, hf[i], 200u, 7u, 1) == 7u);
            CHECK(pwrtab_unmeasured_step(P6, variant, hf[i], 0u, 7u, 1) == 0u);
        }
    }
    /* a model with no rows (TBR-119, Q900 not traced): watts off on every band */
    for (uint8_t b = 0; b < 17u; b++)
        CHECK(pwrtab_watts_top_dw(0u, 2u, b) == 0u && pwrtab_watts_set(0u, 2u, b, 200u) == 0u);
}

/* pwr-watts-2 (power-path-review L1): the steps path (PWR-W off), a band not measured with PWR-W on, and a lower
 * step asked for read the step in effect through the drive's function (Pmr171EepromCal_HfFactor's): on master
 * eepromcal_hfp_step, the range's top of 25; with #214 (steps-30) eepromcal_hfp_step_v, the board's top (30 on
 * A 2). Built against #214's eepromcal it fails on #66's pwrtab before this change (steps 26-30 on A 2 at step 25). */
static uint8_t drive_step(uint8_t step, uint8_t model, uint8_t range, uint8_t variant)
{
#ifdef EEPROMCAL_STEPS_TOP
    return eepromcal_hfp_step_v(step, model, range, variant);
#else
    (void)model;
    (void)variant;
    return eepromcal_hfp_step(step, range);
#endif
}

static void test_step_top(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    memset(tab, 0, sizeof tab);         /* no band measured */
    unsigned n = 0;
    for (uint8_t v = 0; v < 8u; v++) {
        const pwrtab_model_t *m = pwrtab_model(P6, v);
        if (!m)
            continue;
        for (uint8_t range = 0; range < 2u; range++)
            for (uint8_t slot = 0; slot < 64u; slot++) {
                if (pwrtab_row(m, slot) < 0)
                    continue;
                for (uint8_t step = 1; step <= 30u; step++) {
                    float g = -1.0f, f = -2.0f, h = -2.0f, c = -2.0f;
                    pwrtab_drive_t d;
                    if (!eepromcal_hfp_factor(P6, v, &t, slot, range, drive_step(step, P6, range, v), &g))
                        continue;
                    CHECK(pwrtab_tx_factor_cap(P6, v, &t, range, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY,
                                               0, step, 0, &f, &d) == 1 && f == g);
                    CHECK(pwrtab_tx_factor_cap(P6, v, &t, range, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY,
                                               200, step, 0, &h, &d) == 1 && fabsf(h - g) < 1e-6f);
                    CHECK(pwrtab_tx_factor_cap(P6, v, &t, range, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY,
                                               0, 30, step, &c, &d) == 1 && fabsf(c - g) < 1e-6f);
                    n++;
                }
            }
    }
    CHECK(n > 0u);
}

/* fix-318-3 (review of #318, item 1): 10 m's points stored before #318 came from the direct FM path (about
 * 14.5 W at any step). They are marked once at the store's load, kept, and no drive reads them until each is
 * saved again; points measured after the marking stay as they are. All watts made up. */
static void test_remeasure(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    uint8_t o;
    CHECK(eepromcal_band_index_tx(P6, EEPROMCAL_ANY_VARIANT, 0, 28500000u, &o) == PWRTAB_REMEASURE_SLOT);
    CHECK(eepromcal_band_index_tx(P6, EEPROMCAL_ANY_VARIANT, 0, 29600000u, &o) == PWRTAB_REMEASURE_SLOT);
    static uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS], use[PWRTAB_ROWS][PWRTAB_POINTS];
    memset(tab, 0xFF, sizeof tab);
    const int r9 = pwrtab_row(m, PWRTAB_REMEASURE_SLOT), r8 = pwrtab_row(m, 8);
    CHECK(r9 >= 0 && r8 >= 0 && r8 != r9);
    if (r9 < 0 || r8 < 0)
        return;
    const uint8_t s[] = { 1, 5, 10, 25 };
    const uint16_t w[] = { 140, 145, 150, 155 };   /* a direct-path table: nearly flat */
    set(tab[r9], s, w, 4);
    tab[r9][5] = 0u;                                /* point 6 empty */
    square_law(tab[r8]);
    uint16_t mark = 0u;                             /* absent from an earlier build's store: 0 */
    const uint16_t done = PWRTAB_REMEASURE_DONE | PWRTAB_REMEASURE_DONE_80M;
    CHECK(pwrtab_remeasure_mark(m, tab, &mark) == 1 && mark == (done | 0x0Fu));
    CHECK(pwrtab_remeasure_mark(m, tab, &mark) == 0 && mark == (done | 0x0Fu));   /* one shot */
    for (uint8_t i = 0; i < PWRTAB_POINTS; i++)
        CHECK(pwrtab_remeasure(mark, PWRTAB_REMEASURE_SLOT, i) == (i < 4u) && !pwrtab_remeasure(mark, 8, i));
    CHECK(tab[r9][0] == pwrtab_pack(1, 140) && tab[r9][3] == pwrtab_pack(25, 155));   /* kept, not erased */
    pwrtab_in_use(m, tab, mark, use);
    for (unsigned i = 0; i < PWRTAB_POINTS; i++)
        CHECK(use[r9][i] == (i < 4u ? 0xFFFFu : tab[r9][i]));
    CHECK(memcmp(use[r8], tab[r8], sizeof use[r8]) == 0);
    /* watts mode on 10 m: the old table would be read as measured; marked, the user's step, not measured */
    pwrtab_drive_t d;
    float f = 0, sf = 0;
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, 9, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 5, 0, 0, &f, &d) && d.measured);
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, use, 9, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 5, 0, 0, &f, &d));
    CHECK(!d.measured && d.st == PWRTAB_UNMEASURED && d.hold_step == 0.0f);
    CHECK(eepromcal_hfp_factor(P6, 2, &t, 9, 0, eepromcal_hfp_step(5, 0), &sf) && near(f, sf));
    CHECK(pwrtab_tx_refused(P6, 2, &t, 0, use, 9, PWRTAB_K_STEADY, 200, 5, 0) == PWRTAB_OK);
    /* 15 m is read as before */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, use, 8, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 200, 5, 0, 0, &f, &d) && d.measured);
    /* a point saved again is used; the rest stay marked */
    tab[r9][0] = pwrtab_pack(1, 20);
    pwrtab_remeasure_clear(&mark, PWRTAB_REMEASURE_SLOT, 0);
    CHECK(mark == (done | 0x0Eu) && !pwrtab_remeasure(mark, PWRTAB_REMEASURE_SLOT, 0));
    pwrtab_in_use(m, tab, mark, use);
    CHECK(use[r9][0] == pwrtab_pack(1, 20) && use[r9][1] == 0xFFFFu);
    /* a fresh store, or points measured after the marking: nothing marked */
    uint16_t fresh = 0u;
    static uint16_t none[PWRTAB_ROWS][PWRTAB_POINTS];
    CHECK(pwrtab_remeasure_mark(m, none, &fresh) == 1 && fresh == done);
    CHECK(pwrtab_remeasure_mark(m, tab, &fresh) == 0 && fresh == done);
    for (uint8_t i = 0; i < PWRTAB_POINTS; i++)
        CHECK(!pwrtab_remeasure(fresh, PWRTAB_REMEASURE_SLOT, i));
    /* 80 m's points, measured under its drive limit: marked too, on a radio that has 10 m's mark already, whatever is left
     * of it, and that is left alone */
    const int r1 = pwrtab_row(m, PWRTAB_REMEASURE_80M);
    CHECK(r1 >= 0 && eepromcal_band_index_tx(P6, EEPROMCAL_ANY_VARIANT, 0, 3650000u, &o) == PWRTAB_REMEASURE_80M);
    if (r1 < 0)
        return;
    square_law(tab[r1]);
    unsigned n = 0;
    for (uint8_t i = 0; i < PWRTAB_POINTS; i++) n += pwrtab_unpack(tab[r1][i], NULL, NULL) != 0;
    CHECK(n >= 4u);
    static const uint16_t before[] = { 0u, PWRTAB_REMEASURE_DONE, PWRTAB_REMEASURE_DONE | 0x05u };
    for (unsigned c = 0; c < 3u; c++) {
        uint16_t k = before[c];
        CHECK(pwrtab_remeasure_mark(m, tab, &k) == 1 && (k & done) == done && (k & 0x3Fu) == (c == 0u ? 0x0Fu : before[c] & 0x3Fu));
        CHECK(pwrtab_remeasure_mark(m, tab, &k) == 0);
        pwrtab_in_use(m, tab, k, use);
        for (uint8_t i = 0; i < PWRTAB_POINTS; i++) {
            CHECK(pwrtab_remeasure(k, PWRTAB_REMEASURE_80M, i) == pwrtab_unpack(tab[r1][i], NULL, NULL));
            CHECK(!pwrtab_unpack(use[r1][i], NULL, NULL) && pwrtab_remeasure(k, PWRTAB_REMEASURE_SLOT, i) == (int)(k >> i & 1u));
        }
        CHECK(memcmp(use[r8], tab[r8], sizeof use[r8]) == 0);
        const uint16_t ten = k & 0x3Fu;
        pwrtab_remeasure_clear(&k, PWRTAB_REMEASURE_80M, 1);   /* one saved again: used, the others and 10 m's as they were */
        pwrtab_in_use(m, tab, k, use);
        CHECK(use[r1][1] == tab[r1][1] && use[r1][0] == 0xFFFFu && use[r1][2] == 0xFFFFu && (k & 0x3Fu) == ten && (k & done) == done);
    }
}

/* pwr-watts-top30 (the owner's yes to question 92, 22 Dec 2026): one top for both modes. On A 2 a table measured
 * to step 30 is accepted and the drive reaches it; FM, and FM's tune key-up with tune power on keep-current,
 * stop at FM's top (eepromcal_step_top(model, variant, 1), the one source StepInEffect uses); A 0, 1 and 3 keep 25. */
static void test_top30(void)
{
    eepromcal_hfp_t t;
    hfp_fill(&t);
    const pwrtab_model_t *m = pwrtab_model(P6, 2);
    const uint8_t s30[] = { 5, 10, 15, 20, 25, 30 };
    const uint16_t w30[] = { 30, 90, 160, 250, 350, 450 };
    uint16_t pts[PWRTAB_POINTS];
    set(pts, s30, w30, 6);
    const uint8_t slot = 3;
    float f25 = 0, f30 = 0, f = 0;
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, 25, &f25) && eepromcal_hfp_factor(P6, 2, &t, slot, 0, 30, &f30)
          && f25 < f30);
    CHECK(eepromcal_step_top(P6, 2, 0) == 30u && eepromcal_step_top(P6, 2, 1) == 25u);
    /* the table's top per variant: 30 on A 2, 25 on A 0, 1 and 3; no model, none */
    CHECK(pwrtab_steps(m, 2) == 30u && pwrtab_steps(m, 0) == 25u && pwrtab_steps(m, 1) == 25u && pwrtab_steps(m, 3) == 25u
          && pwrtab_steps(NULL, 2) == 0u);
    CHECK(pwrtab_kind_top(P6, 2, PWRTAB_K_SSB) == 30u && pwrtab_kind_top(P6, 2, PWRTAB_K_FM) == 25u
          && pwrtab_kind_top(P6, 2, PWRTAB_K_FM_TUNE) == 25u && pwrtab_kind_top(P6, 2, PWRTAB_K_TUNE) == 30u
          && pwrtab_kind_top(P6, 0, PWRTAB_K_SSB) == 25u && pwrtab_kind_top(P6, 1, PWRTAB_K_FM) == 25u);
    pwrtab_slot_t c;
    pwrtab_check(m, 2, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.step[c.top] == 30u && c.dw[c.top] == 450u);
    for (uint8_t v = 0; v < 4u; v++) {
        if (v == 2u)
            continue;
        pwrtab_check(m, v, pts, &c);
        CHECK(c.st == PWRTAB_BADARG);
    }
    /* the point editor: 30 on A 2, 26 refused on the others, 31 everywhere */
    uint16_t pv = pwrtab_pack(7, 123);
    CHECK(pwrtab_set_step(m, 2, &pv, 30) == 0 && pv == pwrtab_pack(30, 123) && pwrtab_set_step(m, 2, &pv, 31) == -1);
    CHECK(pwrtab_set_step(m, 0, &pv, 26) == -1 && pwrtab_set_step(m, 1, &pv, 26) == -1 && pwrtab_set_step(m, 3, &pv, 26) == -1
          && pv == pwrtab_pack(30, 123));
    pwrtab_edit_t e;
    uint16_t st = 0xFFFFu;
    pwrtab_edit_open(&e, 0xFFFFu);
    CHECK(pwrtab_edit_set(m, 2, &e, PWRTAB_EDIT_STEP, 30) == 0 && pwrtab_edit_set(m, 2, &e, PWRTAB_EDIT_DW, 450) == 0
          && pwrtab_edit_save(m, 2, &e, &st) == 1 && st == pwrtab_pack(30, 450));
    CHECK(pwrtab_edit_set(m, 2, &e, PWRTAB_EDIT_STEP, 31) == -1 && pwrtab_edit_set(m, 0, &e, PWRTAB_EDIT_STEP, 26) == -1);
    e.step = 26u;
    st = 0xFFFFu;
    CHECK(pwrtab_edit_save(m, 0, &e, &st) == -1 && st == 0xFFFFu
          && pwrtab_point_save(m, 1, &e, 1, 0, &st) == PWRTAB_SAVE_WATTS && st == 0xFFFFu);
    CHECK(pwrtab_point_save(m, 2, &e, 1, 0, &st) == PWRTAB_SAVE_DONE && st == pwrtab_pack(26, 450));
    /* USB on A 2 drives to the measured step 30 */
    pwrtab_drive_t d;
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_SSB, 450, 7, &d) == PWRTAB_OK && near(d.step, 30.0f)
          && d.top_step == 30u && d.top_dw == 450u && near(d.factor, f30 * 8438.0f / 10000.0f) && d.mode_top == 30u);
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 450, 7, &d) == PWRTAB_OK && near(d.factor, f30));
    /* FM in watts mode: no more than step 25's power, the table's top held there */
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_FM, 450, 7, &d) == PWRTAB_MAX && near(d.step, 25.0f)
          && d.top_step == 25u && d.top_dw == 350u && near(d.factor, f25) && near(d.carrier_dw, 350.0f) && d.mode_top == 25u);
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_FM, 350, 7, &d) == PWRTAB_OK && near(d.step, 25.0f)
          && near(d.factor, f25));
    pwrtab_drive_t ds;                  /* under FM's top the drive is the table's, as before */
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_FM, 300, 7, &d) == PWRTAB_OK
          && pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 300, 7, &ds) == PWRTAB_OK
          && near(d.step, ds.step) && near(d.factor, ds.factor) && d.step < 25.0f);
    /* a table with no point at 25: FM's top read between 20 and 30 as the drive reads it, by the root */
    const uint8_t sb[] = { 10, 20, 30 };
    const uint16_t wb[] = { 90, 250, 450 };
    uint16_t pb[PWRTAB_POINTS];
    set(pb, sb, wb, 3);
    const float rb = sqrtf(250.0f) + 0.5f * (sqrtf(450.0f) - sqrtf(250.0f));
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pb, PWRTAB_K_FM, 450, 7, &d) == PWRTAB_MAX && near(d.step, 25.0f)
          && d.top_step == 25u && d.top_dw == (uint16_t)(rb * rb + 0.5f) && near(d.factor, f25));
    /* not measured, and steps (set 0): FM's user step 30 runs at 25 */
    uint16_t blank[PWRTAB_POINTS];
    memset(blank, 0xFF, sizeof blank);
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, blank, PWRTAB_K_FM, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 25.0f)
          && near(d.factor, f25));
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, blank, PWRTAB_K_SSB, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 30.0f));
    uint16_t tab[PWRTAB_ROWS][PWRTAB_POINTS];
    memset(tab, 0xFF, sizeof tab);
    CHECK(pwrtab_tx_factor_cap(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_FM, 0, 30, 0, &f, &d) == 1 && near(f, f25)
          && d.mode_top == 25u);
    /* the key-up path (supply current read, so the 20 W hold is off): USB to 30, FM and FM's tune at 25. The tune
     * key-up with tune power on keep-current passes no cap (0), so its kind carries FM's top. */
    const int r = pwrtab_row(m, slot);
    CHECK(r >= 0);
    if (r >= 0)
        memcpy(tab[r], pts, sizeof pts);
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_SSB, 450, 7, 0, 1, &f, &d) == 1
          && near(d.step, 30.0f) && near(f, f30 * 8438.0f / 10000.0f));
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_FM, 450, 30, 0, 1, &f, &d) == 1
          && near(d.step, 25.0f) && near(f, f25));
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_FM_TUNE, 450, 30, 0, 1, &f, &d) == 1
          && near(d.step, 25.0f) && d.top_step == 25u && near(f, f25 * 8438.0f / 10000.0f));
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_TUNE, 450, 30, 0, 1, &f, &d) == 1
          && near(d.step, 30.0f));
    /* the 28 MHz FM loop: its cap step and target at FM's top, with and without a lower level asked for */
    const uint8_t s10 = eepromcal_band_index(P6, 2, 0, 28400000u);
    const int r10 = pwrtab_row(m, s10);
    float g25 = 0;
    CHECK(s10 != EEPROMCAL_NO_BAND && r10 >= 0 && eepromcal_hfp_factor(P6, 2, &t, s10, 0, 25, &g25));
    if (r10 >= 0) {
        memcpy(tab[r10], pts, sizeof pts);
        CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, s10, EEPROMCAL_NO_BAND, PWRTAB_K_FM, 450, 30, 0, 1, &f, &d) == 1
              && near(f, g25) && pwrtab_loop_cap_step(&d, 450, 30) == 25u && pwrtab_loop_fit(&d, 450)
              && near(pwrtab_loop_target_w(&d, 450, 30.0f, 50.0f), 35.0f));
        CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tab, s10, EEPROMCAL_NO_BAND, PWRTAB_K_FM, 450, 30, 30, 1, &f, &d) == 1
              && d.lower && pwrtab_loop_cap_step(&d, 450, 30) == 25u);
        d.top_step = 30u;               /* a drive handed over unheld: the cap still stops at the mode's top */
        d.step = 29.5f;
        CHECK(pwrtab_loop_cap_step(&d, 450, 30) == 25u);
    }
    /* stored tables measured to 25 stay valid on A 2 */
    square_law(pts);
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_FM, 500, 7, &d) == PWRTAB_OK && d.top_step == 25u
          && pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_SSB, 500, 7, &d) == PWRTAB_OK && d.top_step == 25u);
}

/* tuner-floor: the watts of the tuner's lowest step, by the slot's points: the drive at that figure reaches the step */
static void test_floor_dw(void)
{
    /* 4 m is no part of 6 m's slot for watts: its own top, 0 until measured, and no row for the user's points */
    CHECK(pwrtab_watts_slot(10, 50000000u) == 10u && pwrtab_watts_slot(10, 54000000u) == 10u && pwrtab_watts_slot(10, 59999999u) == 10u);
    CHECK(pwrtab_watts_slot(10, 60000000u) == PWRTAB_SLOT_4M && pwrtab_watts_slot(10, 70250000u) == PWRTAB_SLOT_4M);
    for (uint8_t s = 0; s < 17u; s++) CHECK(s == 10u || pwrtab_watts_slot(s, 70250000u) == s);
    CHECK(pwrtab_watts_top_dw(EEPROMCAL_MODEL_PMR171, 2, PWRTAB_SLOT_4M) == 0u && pwrtab_watts_set(EEPROMCAL_MODEL_PMR171, 2, PWRTAB_SLOT_4M, 50) == 0u);
    CHECK(pwrtab_watts_note(EEPROMCAL_MODEL_PMR171, 2, PWRTAB_SLOT_4M) != NULL && pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), PWRTAB_SLOT_4M) < 0);
    const uint16_t pts[PWRTAB_POINTS] = { pwrtab_pack(5, 20), pwrtab_pack(10, 80), pwrtab_pack(15, 180),
                                          pwrtab_pack(20, 320), pwrtab_pack(25, 500), 0xFFFFu };
    const uint16_t none[PWRTAB_POINTS] = { 0 };
    const uint8_t M = EEPROMCAL_MODEL_PMR171;
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_STEADY, 14) == 157u);   /* 0.8 x 14 x 14 = 156.8 */
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_FM, 10) == 80u);        /* on a point */
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_SSB, 4) == 13u);        /* under the lowest point: 12.8 */
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_AM, 10) == 80u);        /* AM: its peak, on the point */
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_STEADY, 1) == 10u);     /* never under the setting's 1 W */
    CHECK(pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_STEADY, 0) == 0u && pwrtab_floor_dw(M, 2, 3, pts, PWRTAB_K_STEADY, 26) == 0u);
    CHECK(pwrtab_floor_dw(M, 2, 3, none, PWRTAB_K_STEADY, 14) == 0u && pwrtab_floor_dw(0, 2, 3, pts, PWRTAB_K_STEADY, 14) == 0u);
}

int main(void)
{
    test_floor_dw();
    test_ids();
    test_pack_and_store();
    test_interpolation();
    test_top();
    test_refused();
    test_flat_past_top();
    test_saturating();
    test_watts();
    test_edit();
    test_point_save();
    test_keyup_after_change();
    test_lower();
    test_kinds_and_notes();
    test_hold();
    test_am_watts();
    test_tx_refused();
    test_off_unchanged();
    test_watts_top();
    test_step_top();
    test_remeasure();
    test_top30();
    printf("pwrtab: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
