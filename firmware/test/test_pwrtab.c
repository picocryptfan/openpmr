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
        CHECK(near(d.factor, (float)t.row[slot] / 100.0f * 0.55f * 12.5f / 25.0f * eepromcal_drive_cap(P6, 2, slot)));   /* cap-80m's scale (merged) */
        CHECK(near(d.peak_dw, 125.0f) && near(d.carrier_dw, 125.0f));
        /* variant 3: the factor between the whole steps' B (12: S 9, 13: S 10) */
        CHECK(pwrtab_drive(P6, 3, &t, slot, 0, pts, PWRTAB_K_STEADY, 125, 0, &d) == PWRTAB_OK && near(d.step, 12.5f));
        CHECK(near(d.factor, ((float)t.b[slot][8] + (float)t.b[slot][9]) / 2.0f / 100.0f * 0.55f * eepromcal_drive_cap(P6, 3, slot)));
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
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_KINDS, 100, 7, &d) == PWRTAB_BADARG);
        CHECK(pwrtab_drive(0, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        pts[5] = pwrtab_pack(26, 600);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_BADARG);
        /* Q2: not measured (blank, or only points under 2 W): the user's step, marked */
        memset(pts, 0xFF, sizeof pts);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 7, &d) == PWRTAB_UNMEASURED && !d.measured
              && near(d.step, 7.0f) && near(d.factor, 0.70f * 0.55f * 7.0f / 25.0f * eepromcal_drive_cap(P6, 2, slot)) && d.top_step == 0u);
        CHECK(pwrtab_drive(P6, 2, &t, slot, 0, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 25.0f));
        CHECK(pwrtab_drive(P6, 2, &t, slot, 1, pts, PWRTAB_K_STEADY, 100, 30, &d) == PWRTAB_UNMEASURED && near(d.step, 12.0f));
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

    /* never past cap-80m: the 80 m slot's factor at the table's top is the capped one, below the uncapped rule */
    const int r80 = pwrtab_row(m, EEPROMCAL_BI_80M);
    CHECK(r80 >= 0);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, EEPROMCAL_BI_80M, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 500, 25, &f, NULL) == 1);
    const float raw = (float)t.row[EEPROMCAL_BI_80M] / 100.0f * EEPROMCAL_HFP_CAP;
    CHECK(near(f, raw * eepromcal_drive_cap(P6, 2, EEPROMCAL_BI_80M)) && f < raw);
    for (uint16_t w = 10; w <= 500; w += 10) {
        CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, EEPROMCAL_BI_80M, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, w, 25, &f, NULL) == 1);
        CHECK(f <= raw * eepromcal_drive_cap(P6, 2, EEPROMCAL_BI_80M) + 1e-6f);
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

    /* Q3: SSB reads the table at the set peak, AM at a quarter (the carrier) */
    pwrtab_drive_t ds, da;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_SSB, 320, 25, &fa, &ds) == 1 && near(ds.step, 20.0f));
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 320, 25, &fb, &da) == 1 && near(da.step, 10.0f) && fb < fa);

    /* the 28 MHz FM loop's target: the set watts, the slot's top past it, never above the stock's 20 W */
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, 4, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 125, 25, &f, &o) == 1);
    CHECK(near(pwrtab_loop_target_w(&o, 125, 20.0f, 20.0f), 12.5f));
    CHECK(near(pwrtab_loop_target_w(&o, 0, 16.0f, 20.0f), 16.0f));       /* PWR-W off: the step's */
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
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 2) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 4) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 20) == 0 && *pt == was && e.step == 20u);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 40) == 0 && *pt == was);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 400) == 0 && *pt == was && e.dw == 400u);
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 100, 25, &f, NULL) == 1 && f == f0);
    /* out of range: refused, nothing held changes */
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, PWRTAB_DW_MAX + 1u) == -1 && *pt == was && e.dw == 400u);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 26) == -1 && *pt == was && e.step == 20u);
    CHECK(pwrtab_edit_set(NULL, &e, PWRTAB_EDIT_STEP, 3) == -1 && pwrtab_edit_save(m, &e, NULL) == -1 && *pt == was);
    /* the save: one write of what is shown, the edit opened again from it */
    CHECK(pwrtab_edit_save(m, &e, pt) == 1 && *pt == pwrtab_pack(20, 400) && e.have == 0u && e.step == 20u && e.dw == 400u);
    /* his example: step 25, then 2, 3, 0 typed into the watts: 23.0 W shown, 23.0 W stored (0.2 W before) */
    *pt = 0xFFFFu;
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 2) == 0 && pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 25) == 0);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 2) == 0 && *pt == 0xFFFFu);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 23) == 0 && *pt == 0xFFFFu);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 230) == 0 && *pt == 0xFFFFu && e.step == 25u && e.dw == 230u);
    CHECK(pwrtab_edit_save(m, &e, pt) == 1 && *pt == pwrtab_pack(25, 230));
    /* going up from a 2.0 W point a press at a time: 3.0 W after the first press is never stored */
    for (unsigned i = 0; i < PWRTAB_POINTS; i++)
        tab[pwrtab_row(m, slot)][i] = 0xFFFFu;      /* the band's one point */
    *pt = pwrtab_pack(10, 20);
    f0 = 0;
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 30, 25, &f0, NULL) == 1);
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 30) == 0 && *pt == pwrtab_pack(10, 20));
    CHECK(pwrtab_tx_factor(P6, 2, &t, 0, tab, slot, EEPROMCAL_NO_BAND, PWRTAB_K_STEADY, 30, 25, &f, NULL) == 1 && f == f0);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 40) == 0 && pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 50) == 0
          && *pt == pwrtab_pack(10, 20));
    CHECK(pwrtab_edit_save(m, &e, pt) == 1 && *pt == pwrtab_pack(10, 50));
    /* a step with no watts: nothing stored */
    *pt = 0xFFFFu;
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 7) == 0 && pwrtab_edit_save(m, &e, pt) == -1 && *pt == 0xFFFFu);
    /* step 0 empties the point, at its save only */
    *pt = pwrtab_pack(10, 50);
    pwrtab_edit_open(&e, *pt);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 0) == 0 && *pt == pwrtab_pack(10, 50));
    CHECK(pwrtab_edit_save(m, &e, pt) == 1 && *pt == 0u && !pwrtab_unpack(*pt, NULL, NULL));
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
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 15) == 0 && pwrtab_edit_set(m, &e, PWRTAB_EDIT_DW, 18) == 0);
    CHECK(pwrtab_point_save(m, &e, 1, 1, &store) == PWRTAB_SAVE_BUSY && store == pwrtab_pack(10, 80));   /* keyed */
    CHECK(e.step == 15u && e.dw == 18u);                                                     /* the edit kept */
    CHECK(pwrtab_point_save(m, &e, 1, 1, NULL) == PWRTAB_SAVE_BUSY);                         /* busy first */
    CHECK(pwrtab_point_save(m, &e, 1, 0, NULL) == PWRTAB_SAVE_NONE);
    CHECK(pwrtab_point_save(m, &e, 0, 0, &store) == PWRTAB_SAVE_SAME && store == pwrtab_pack(10, 80));
    CHECK(pwrtab_point_save(m, &e, 1, 0, &store) == PWRTAB_SAVE_DONE && store == pwrtab_pack(15, 18));
    pwrtab_edit_open(&e, 0);
    CHECK(pwrtab_edit_set(m, &e, PWRTAB_EDIT_STEP, 12) == 0);
    CHECK(pwrtab_point_save(m, &e, 1, 0, &store) == PWRTAB_SAVE_WATTS && store == pwrtab_pack(15, 18));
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

/* pwr-hold-20: AM in watts: the carrier a quarter of the set peak, AM's step-2 hold lifted; steps keep it. */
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
    CHECK(pwrtab_am_hold_step(0, 2) == 2u && pwrtab_am_hold_step(200, 2) == 0u && pwrtab_am_hold_step(10, 2) == 0u);
    pwrtab_drive_t p5, d;
    float f = 0, f2 = 0, f1 = 0;
    CHECK(pwrtab_drive(P6, 2, &t, slot, 0, tab[pwrtab_row(m, slot)], PWRTAB_K_STEADY, 50, 25, &p5) == PWRTAB_OK);
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(2, 0), &f2));
    CHECK(eepromcal_hfp_factor(P6, 2, &t, slot, 0, eepromcal_hfp_step(1, 0), &f1));
    /* watts, 20 W set: the table's 5 W carrier drive, peak 20 W; more than step 2 gave */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 200, 2,
                                pwrtab_am_hold_step(200, 2), PWRTAB_CURRENT_READ, &f, &d) == 1);
    CHECK(near(f, p5.factor) && near(d.step, p5.step) && near(d.carrier_dw, 50.0f) && near(d.peak_dw, 200.0f)
          && !d.capped && f > f2);
    /* over the hold (a stored 32 W): the same 5 W carrier */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 320, 2,
                                pwrtab_am_hold_step(320, 2), PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, p5.factor) && d.held);
    /* a lower level asked for still wins: the temperature step-down or a tune at step 1 */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 200, 2, 1,
                                PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, f1) && d.capped);
    /* steps, unchanged: the user's step 25 held at AM's step 2 */
    CHECK(pwrtab_tx_factor_held(P6, 2, &t, 0, tb, slot, EEPROMCAL_NO_BAND, PWRTAB_K_AM, 0, 25,
                                pwrtab_am_hold_step(0, 2), PWRTAB_CURRENT_READ, &f, &d) == 1 && near(f, f2));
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
    }
    /* a model with no rows (TBR-119, Q900 not traced): watts off on every band */
    for (uint8_t b = 0; b < 17u; b++)
        CHECK(pwrtab_watts_top_dw(0u, 2u, b) == 0u && pwrtab_watts_set(0u, 2u, b, 200u) == 0u);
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
    printf("pwrtab: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
