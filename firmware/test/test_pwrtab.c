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
            CHECK(pwrtab_set_step(m, &store[id], (uint8_t)(1u + (slot + p) % 25u)) == 0);
        }
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++)
        for (uint8_t p = 0; p < PWRTAB_POINTS; p++) {
            const uint16_t id = pwrtab_store_id(m, slot, p);
            if (id)
                CHECK(pwrtab_unpack(store[id], &s, &w) && s == 1u + (slot + p) % 25u && w == slot * 100u + p);
        }
    CHECK(store[879] == 0xFFFFu && store[964] == 0xFFFFu);   /* nothing outside the table's ids */
    uint16_t v = pwrtab_pack(7, 123);
    CHECK(pwrtab_set_step(m, &v, 26) == -1 && v == pwrtab_pack(7, 123));
    CHECK(pwrtab_set_dw(&v, 2048) == -1 && v == pwrtab_pack(7, 123));
    CHECK(pwrtab_set_step(m, &v, 0) == 0 && !pwrtab_unpack(v, &s, &w) && pwrtab_set_step(m, &v, 7) == 0 && v == pwrtab_pack(7, 123));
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
    CHECK(pwrtab_table_dw(PWRTAB_K_AM, 200.0f) == 50.0f && pwrtab_table_dw(PWRTAB_K_SSB, 200.0f) == 200.0f);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_SSB, 200, 0, &d) == PWRTAB_OK && near(d.step, sqrtf(250.0f))
          && near(d.peak_dw, 200.0f) && d.carrier_dw == 0.0f);
    CHECK(pwrtab_drive(P6, 2, &t, 3, 0, pts, PWRTAB_K_AM, 200, 0, &d) == PWRTAB_OK && near(d.step, sqrtf(62.5f))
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
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 6u && c.top == 2u);
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++) {
        if (!eepromcal_hfp_row_ids[slot])
            continue;
        /* Q1: past the top, the top and its watts */
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 250, 0, &d) == PWRTAB_MAX && near(d.step, 15.0f)
              && d.top_step == 15u && d.top_dw == 180u && near(d.peak_dw, 180.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 180, 0, &d) == PWRTAB_OK && near(d.step, 15.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_AM, 250, 0, &d) == PWRTAB_MAX && near(d.peak_dw, 180.0f)
              && near(d.carrier_dw, 45.0f) && near(d.step, 7.5f));
    }
    /* one step under 7.2 % alone doesn't end it */
    const uint8_t s2[] = { 5, 10, 15, 20, 25 };
    const uint16_t w2[] = { 20, 80, 180, 190, 300 };
    set(pts, s2, w2, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 4u);
    const uint16_t w3[] = { 20, 80, 180, 320, 330 };    /* the last point alone low: no second */
    set(pts, s2, w3, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 4u);
    const uint16_t w4[] = { 20, 80, 180, 192, 205 };    /* 6.7 % then 6.8 %: steps 20 and 25 end it */
    set(pts, s2, w4, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 2u);
    const uint16_t w5[] = { 20, 80, 180, 194, 209 };    /* 7.8 % then 7.7 %: rising enough */
    set(pts, s2, w5, 5);
    pwrtab_check(m, pts, &c);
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
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, (pwrtab_kind_t)3, 100, 7, &d) == PWRTAB_BADARG);
        CHECK(pwrtab_drive(0, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        pts[5] = pwrtab_pack(26, 600);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        /* Q2: not measured (blank, or only points under 2 W): the user's step, marked */
        memset(pts, 0xFF, sizeof pts);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_UNMEASURED && !d.measured
              && near(d.step, 7.0f) && near(d.factor, 0.70f * 0.55f * 7.0f / 25.0f) && d.top_step == 0u);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 25.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 1, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 25.0f));   /* range-1-hold: was held at 12 */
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
    pwrtab_check(m, pts, &c);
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
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 4u && c.top == 2u);
    /* flat before the top is still refused */
    const uint16_t w3[] = { 80, 180, 180, 300 };
    set(pts, s2, w3, 4);
    pwrtab_check(m, pts, &c);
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
    pwrtab_check(m, pts, &c);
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
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.n == 6u && c.top == 3u && c.dw[c.top] == 320u);
    const uint16_t w4[] = { 20, 80, 180, 320, 310 };            /* a dip past the top */
    set(pts, s2, w4, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_OK && c.top == 3u);
    const uint16_t w5[] = { 20, 80, 70, 320, 320 };             /* a dip before the top */
    set(pts, s2, w5, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_FALLING);
    const uint16_t w6[] = { 20, 80, 80, 320, 320 };             /* flat before the top */
    set(pts, s2, w6, 5);
    pwrtab_check(m, pts, &c);
    CHECK(c.st == PWRTAB_FALLING);
}

int main(void)
{
    test_ids();
    test_pack_and_store();
    test_interpolation();
    test_top();
    test_refused();
    test_flat_past_top();
    test_saturating();
    printf("pwrtab: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
