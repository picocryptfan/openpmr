/* Host tests for firmware/wattstab: the built-in power table, against the readings it is made from
 * (tools/watts/readings.txt) and the 78 key-ups of 20 Dec 2026 it isn't (tools/watts/keyups-20dec.txt). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wattstab.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define CHECKF(c, ...) do { if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c); \
                                         printf(__VA_ARGS__); printf("\n"); } } } while (0)

#define P6 EEPROMCAL_MODEL_PMR171
static const int metres[WATTSTAB_BANDS] = { 160, 80, 60, 40, 30, 20, 17, 15, 12, 10 };
static const pwrtab_kind_t kinds[] = { PWRTAB_K_STEADY, PWRTAB_K_SSB, PWRTAB_K_AM, PWRTAB_K_CW, PWRTAB_K_DIGI,
                                       PWRTAB_K_TUNE, PWRTAB_K_FM, PWRTAB_K_FM_TUNE };
static const float supplies[] = { 0.0f, 11.0f, 12.0f, 12.6f, 13.3f, 13.8f, 14.5f };
#define N(a) (sizeof (a) / sizeof (a)[0])

static wattstab_key_t key(unsigned range, unsigned band)
{
    return (wattstab_key_t){ P6, 2u, (uint8_t)range, (uint8_t)band };
}
static float db(float a, float b) { return 10.0f * log10f(a / b); }

static unsigned band_of(int m)
{
    unsigned b = 0;
    while (b < WATTSTAB_BANDS && metres[b] != m)
        b++;
    return b;
}

#define WAS_80M 0.7262f   /* the drive limit 80 m had when sets A and B, and 60 m at 5.3320 MHz, were read (tools/watts/gen_table.py) */
/* Every band, range, supply and mode. */
#define EACH for (unsigned r = 0; r < 2u; r++) for (unsigned b = 0; b < WATTSTAB_BANDS; b++) \
             for (unsigned v = 0; v < N(supplies); v++) for (unsigned k = 0; k < N(kinds); k++)
#define AT "range %u band %u supply %.1f kind %u at %.1f", r, b, (double)supplies[v], k, (double)w

static void test_keyups(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[128], mode[8];
    unsigned rows = 0, used = 0;
    CHECK(f != NULL);
    while (f && fgets(line, sizeof line, f)) {
        float mhz, step, w;
        if (line[0] == '#' || sscanf(line, "%f %7s %f %f", &mhz, mode, &step, &w) != 4)
            continue;
        static const float top[WATTSTAB_BANDS] = { 2, 4, 6, 8, 11, 15, 19, 22, 25, 30 };
        unsigned b = 0;
        while (mhz > top[b])
            b++;
        rows++;
        if (w < 1.0f)
            continue;
        used++;
        int fm = !strcmp(mode, "FM");
        float got = wattstab_watts(key(1, b), fm ? PWRTAB_K_FM : PWRTAB_K_SSB, 12.0f, step);
        CHECKF(fabsf(db(w, got)) <= 1.0f, "%.3f MHz %s step %.0f: %.2f W, the table %.2f", (double)mhz, mode,
               (double)step, (double)w, (double)got);
    }
    CHECK(rows == 78u && used == 73u);
    if (f)
        fclose(f);
}

/* The readings themselves. Range 1 from 0.2 W up, within 0.6 dB: at 12.0 V and at 13.8 V. The watts read, asked for,
 * never take more than the step they were read at. 60 m: set A's were read in the 80 m slot and hold there; set D's in
 * the 60 m slot. Range 0 from 1 W up (whole
 * watts over 10): the table never gives a drive less than was read there, and on 160 and 80 m, its own, it is within 0.8 dB.
 * Range 0 under 1 W: what was read is never more than the table says, but for half the reading's one digit. */
static void test_readings(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    float steps[32];
    unsigned ns = 0, used = 0, own = 0, small = 0, strict = 0;
    CHECK(f != NULL);
    while (f && fgets(line, sizeof line, f)) {
        int head = !strncmp(line, "steps ", 6);
        char *s = strtok(head ? line + 6 : line, " \n");
        if (!s || s[0] < 'A' || s[0] > 'E')
            continue;
        unsigned b = head ? 0 : band_of(atoi(strtok(NULL, " \n")));
        if (!head && s[0] == 'A' && b == 2u)
            b = 1u;             /* the slot it was read in */
        const float was = b == 1u ? WAS_80M : 1.0f;     /* full-power: sets A and B, under 80 m's old drive limit */
        unsigned i = 0;
        for (char *t; i < N(steps) && (t = strtok(NULL, " \n")); i++) {
            float w = strtof(t, NULL);
            if (head) {
                steps[i] = w;
            } else if (s[0] == 'C' && w > 0.0f) {
                float got = wattstab_watts(key(0, b), PWRTAB_K_FM, 12.0f, steps[i]);
                if (w < 1.0f) {
                    small++;
                    CHECKF(got >= w - 0.05f, "C %d m step %.0f: %.2f W, the table %.2f", metres[b], (double)steps[i],
                           (double)w, (double)got);
                    continue;
                }
                own++;
                CHECKF(db(got, w) >= -0.8f && (b > 1u || db(got, w) <= 0.8f), "C %d m step %.0f: %.2f W, the table %.2f",
                       metres[b], (double)steps[i], (double)w, (double)got);
            } else if (s[0] != 'C' && w >= 0.2f) {
                float volts = s[0] == 'B' || s[0] == 'E' ? 13.8f : 12.0f;
                float got = wattstab_watts(key(1, b), PWRTAB_K_CW, volts, steps[i] * was);
                used++;
                CHECKF(fabsf(db(w, got)) <= 0.6f, "%c %d m step %.0f: %.2f W, the table %.2f", s[0], metres[b],
                       (double)steps[i], (double)w, (double)got);
            }
            if (!head && s[0] != 'C' && w >= 0.1f) {
                float p = wattstab_drive(key(1, b), PWRTAB_K_CW, s[0] == 'B' || s[0] == 'E' ? 13.8f : 12.0f, w).pos;
                strict++;
                CHECKF(p <= steps[i] * was + 2e-3f, "%c %d m %.3f W: position %.3f, read at %.0f", s[0], metres[b], (double)w,
                       (double)p, (double)steps[i]);
            }
        }
        ns += head;
    }
    CHECKF(ns == 7u && used == 125u && own == 85u && small == 12u && strict == 130u, "%u %u %u %u %u", ns, used, own, small, strict);
    if (f)
        fclose(f);
}

/* A figure asked for, and what the readings under 1 W say its position gives: never more. */
static void test_small(void)
{
    static const struct { unsigned range, m; float w, step0, w0, step1, w1; } at[] = {
        { 0, 160, 0.5f, 3 * 0.875f, 0.4f, 5 * 0.875f, 1.3f },
        { 0, 80, 0.1f, 2 * 0.875f, 0.0f, 3 * 0.875f, 0.1f },
        { 0, 80, 0.2f, 3 * 0.875f, 0.1f, 5 * 0.875f, 0.5f },
        { 0, 40, 0.1f, 6 * 0.875f, 0.0f, 7 * 0.875f, 0.1f },
        { 0, 40, 0.2f, 7 * 0.875f, 0.1f, 8 * 0.875f, 0.3f },
        { 1, 10, 0.1f, 6, 0.041f, 7, 0.17f },
        { 1, 17, 0.1f, 6, 0.018f, 7, 0.11f },
        { 1, 20, 0.1f, 7, 0.084f, 8, 0.349f },
        { 1, 60, 0.1f, 5 * WAS_80M, 0.064f, 7 * WAS_80M, 0.207f },
    };
    for (unsigned i = 0; i < N(at); i++) {
        float p = wattstab_drive(key(at[i].range, band_of(at[i].m)), PWRTAB_K_CW, 12.0f, at[i].w).pos;
        /* the position for the figure on the straight line between the two readings */
        float most = at[i].w0 > 0.0f ? at[i].step0 * powf(at[i].step1 / at[i].step0, logf(at[i].w / at[i].w0) / logf(at[i].w1 / at[i].w0))
                                     : at[i].step1;
        CHECKF(p <= most + 1e-3f && p > at[i].step0 * 0.99f, "range %u %d m %.1f W: position %.2f, the readings' %.2f",
               at[i].range, at[i].m, (double)at[i].w, (double)p, (double)most);
    }
}

static void test_rising(void)
{
    EACH {
        float last = 0.0f, got = 0.0f;
        for (int i = 1; i <= 300; i++) {
            float w = (float)i / 10.0f;
            wattstab_drive_t d = wattstab_drive(key(r, b), kinds[k], supplies[v], w);
            CHECKF(d.pos <= 25.0f && d.pos > 0.0f, AT);
            CHECKF(d.st == WATTSTAB_OK ? d.pos > last && d.watts == w : d.st == WATTSTAB_MAX && d.pos >= last && d.watts < w, AT);
            last = d.pos;
        }
        for (int i = 1; i <= 300; i++) {
            float w = (float)i / 10.0f, y = wattstab_watts(key(r, b), kinds[k], supplies[v], w);
            CHECKF(y >= got, AT);
            got = y;
        }
    }
}

static void test_there_and_back(void)
{
    EACH
        for (float w = 0.1f; w < 30.0f; w *= 1.013f) {
            wattstab_drive_t d = wattstab_drive(key(r, b), kinds[k], supplies[v], w);
            float y = wattstab_watts(key(r, b), kinds[k], supplies[v], d.pos);
            CHECKF(y > 0.0f && fabsf(db(y, d.watts)) < 0.1f, AT);
        }
}

/* One figure is one peak in every mode: the mode's level times its position is the same drive. */
static void test_modes(void)
{
    for (unsigned r = 0; r < 2u; r++)
        for (unsigned b = 0; b < WATTSTAB_BANDS; b++)
            for (float w = 0.1f; w <= 10.0f; w += 0.3f) {
                float cw = wattstab_drive(key(r, b), PWRTAB_K_CW, 12.0f, w).pos;
                float ssb = wattstab_drive(key(r, b), PWRTAB_K_SSB, 12.0f, w).pos;
                float am = wattstab_drive(key(r, b), PWRTAB_K_AM, 12.0f, w).pos;
                float fm = wattstab_drive(key(r, b), PWRTAB_K_FM, 12.0f, w).pos;
                CHECKF(fabsf(am - ssb * 1.037f) < 1e-3f, "AM's peak, range %u band %u %.1f W", r, b, (double)w);
                CHECKF(fabsf(cw - ssb * 1.037f) < 1e-3f, "SSB, range %u band %u %.1f W", r, b, (double)w);
                CHECKF(fabsf(cw - fm * 0.875f) < 1e-3f, "FM, range %u band %u %.1f W", r, b, (double)w);
                CHECK(wattstab_drive(key(r, b), PWRTAB_K_DIGI, 12.0f, w).pos == ssb);
                CHECK(wattstab_drive(key(r, b), PWRTAB_K_TUNE, 12.0f, w).pos == ssb);
                CHECK(wattstab_drive(key(r, b), PWRTAB_K_FM_TUNE, 12.0f, w).pos == ssb);
                CHECK(wattstab_drive(key(r, b), PWRTAB_K_STEADY, 12.0f, w).pos == fm);
            }
}

static void none(unsigned model, unsigned variant, unsigned range, unsigned band)
{
    wattstab_key_t q = { (uint8_t)model, (uint8_t)variant, (uint8_t)range, (uint8_t)band };
    wattstab_drive_t d = wattstab_drive(q, PWRTAB_K_CW, 12.0f, 5.0f);
    CHECKF(d.st == WATTSTAB_NONE && d.pos == 0.0f && d.watts == 0.0f && wattstab_watts(q, PWRTAB_K_CW, 12.0f, 10.0f) == -1.0f,
           "model %u variant %u range %u band %u", model, variant, range, band);
}
static void test_none(void)
{
    for (unsigned x = 0; x < 256u; x++) {
        if (x != P6)
            none(x, 2u, 1u, 3u);
        if (x != 2u)
            none(P6, x, 1u, 3u), none(P6, x, 0u, 3u);
        if (x > 1u)
            none(P6, 2u, x, 3u);
        if (x >= WATTSTAB_BANDS)
            none(P6, 2u, 1u, x), none(P6, 2u, 0u, x);
    }
    static const float bad[] = { 0.0f, 0.05f, -5.0f, NAN, INFINITY, -INFINITY };
    for (unsigned i = 0; i < N(bad); i++) {
        wattstab_drive_t d = wattstab_drive(key(1, 3), PWRTAB_K_CW, 12.0f, bad[i]);
        CHECK(d.st == WATTSTAB_BADARG && d.pos == 0.0f && d.watts == 0.0f);
    }
    CHECK(wattstab_drive(key(1, 3), PWRTAB_KINDS, 12.0f, 5.0f).st == WATTSTAB_BADARG);
    CHECK(wattstab_watts(key(1, 3), PWRTAB_KINDS, 12.0f, 5.0f) == -1.0f && wattstab_watts(key(1, 3), PWRTAB_K_CW, 12.0f, NAN) == -1.0f);
    CHECK(wattstab_watts(key(1, 3), PWRTAB_K_CW, 12.0f, 0.0f) == 0.0f && wattstab_watts(key(1, 3), PWRTAB_K_CW, 12.0f, 6.0f) == 0.0f);
}

/* The band's top follows the supply, and what isn't known takes the 13.8 V row. */
static void test_supply(void)
{
    static const float t120[] = { 11.32f, 14.37f, 17.57f, 18.58f, 16.71f, 15.01f, 17.68f, 17.04f, 18.63f, 15.82f };
    static const float t138[] = { 13.37f, 17.07f, 20.87f, 21.74f, 20.72f, 18.21f, 21.05f, 21.31f, 22.36f, 18.81f };
    for (unsigned b = 0; b < WATTSTAB_BANDS; b++) {
        wattstab_drive_t lo = wattstab_drive(key(1, b), PWRTAB_K_CW, 12.0f, 30.0f);
        wattstab_drive_t mid = wattstab_drive(key(1, b), PWRTAB_K_CW, 12.9f, 30.0f);
        wattstab_drive_t hi = wattstab_drive(key(1, b), PWRTAB_K_CW, 13.8f, 30.0f);
        CHECK(lo.st == WATTSTAB_MAX && mid.st == WATTSTAB_MAX && hi.st == WATTSTAB_MAX);
        /* full-power: 80 m was read under a drive limit, so its readings, and its most, end at that drive */
        const float end = b == 1u ? 18.1f : 25.0f;
        CHECKF(lo.pos == end && hi.pos == end, "%d m: the most at %.1f and %.1f", metres[b], (double)lo.pos, (double)hi.pos);
        CHECKF(fabsf(lo.watts - t120[b]) < 0.01f && fabsf(hi.watts - t138[b]) < 0.01f, "%d m: %.2f %.2f", metres[b],
               (double)lo.watts, (double)hi.watts);
        CHECK(fabsf(mid.watts - sqrtf(t120[b] * t138[b])) < 0.01f);
        /* 10 W asked at 13.8 V: less drive than at 12.0 V, and in FM the most is under CW's */
        CHECK(wattstab_drive(key(1, b), PWRTAB_K_CW, 13.8f, 10.0f).pos < wattstab_drive(key(1, b), PWRTAB_K_CW, 12.0f, 10.0f).pos);
        const float fm = wattstab_drive(key(1, b), PWRTAB_K_FM, 12.0f, 30.0f).watts;
        CHECK(b == 1u ? fm == lo.watts : fm < lo.watts);     /* FM's step 25 has more drive than 80 m's last reading */
        for (unsigned r = 0; r < 2u; r++) {
            float at138 = wattstab_drive(key(r, b), PWRTAB_K_CW, 13.8f, 10.0f).pos;
            CHECK(wattstab_drive(key(r, b), PWRTAB_K_CW, 0.0f, 10.0f).pos == at138);
            CHECK(wattstab_drive(key(r, b), PWRTAB_K_CW, NAN, 10.0f).pos == at138);
            CHECK(wattstab_drive(key(r, b), PWRTAB_K_CW, 15.0f, 10.0f).pos == at138);
            CHECK(wattstab_drive(key(r, b), PWRTAB_K_CW, 8.99f, 10.0f).pos == at138);     /* too low to be real: not known */
            CHECK(wattstab_drive(key(r, b), PWRTAB_K_CW, 0.01f, 10.0f).pos == at138);
        }
        CHECK(wattstab_drive(key(1, b), PWRTAB_K_CW, 9.0f, 10.0f).pos == wattstab_drive(key(1, b), PWRTAB_K_CW, 12.0f, 10.0f).pos);
        /* range 0 never asks for more drive than range 1 at 12.0 V */
        for (float w = 0.1f; w <= 11.0f; w += 0.1f) {
            CHECKF(wattstab_drive(key(0, b), PWRTAB_K_CW, 12.0f, w).pos <= wattstab_drive(key(1, b), PWRTAB_K_CW, 12.0f, w).pos + 1e-3f,
                   "range 0 %d m %.1f W", metres[b], (double)w);
        }
    }
}

/* The drive that comes out for a figure: the position, in every slot. */
static float drive_out(unsigned r, unsigned b, float volts, float w)
{
    wattstab_drive_t d = wattstab_drive(key(r, b), PWRTAB_K_CW, volts, w);
    return d.st != WATTSTAB_OK ? INFINITY : d.pos;
}

/* The step for w by a set of readings, straight between two. */
static float step_by(const float (*r)[2], unsigned n, float w)
{
    unsigned i = 1;
    while (i < n - 1u && w > r[i][1])
        i++;
    return r[i - 1u][0] * powf(r[i][0] / r[i - 1u][0], logf(w / r[i - 1u][1]) / logf(r[i][1] / r[i - 1u][1]));
}
/* Range 0's 80 m over its row's end (23 W): never less shown than the wattmeter read in FM at steps 19 to 25, one run's 25 W
 * and the other's 27 W; no power in watts takes any drive from it, and no other band goes on over its end */
static void over_the_end(void)
{
    static const float r[] = { 23, 23, 24, 24, 25, 25, 27 };
    for (int v = 0; v < 2; v++) {
        const float volts = v ? 13.8f : 12.0f;
        float was = 0;
        for (unsigned i = 0; i < N(r); i++) {
            const float w = wattstab_watts(key(0, 1), PWRTAB_K_FM, volts, (float)(19u + i));
            CHECKF(w >= r[i] - 0.05f && w <= 27.01f && w >= was, "80 m range 0, FM step %u: %.2f W shown, %.0f read", 19u + i, (double)w, (double)r[i]);
            was = w;
        }
        CHECKF(wattstab_watts(key(0, 1), PWRTAB_K_CW, volts, 25.0f) == was, "80 m range 0, CW step 25: %.2f W", (double)wattstab_watts(key(0, 1), PWRTAB_K_CW, volts, 25.0f));
        const wattstab_drive_t most = wattstab_drive(key(0, 1), PWRTAB_K_CW, volts, 1000.0f), w20 = wattstab_drive(key(0, 1), PWRTAB_K_CW, volts, 20.0f);
        CHECKF(most.st == WATTSTAB_MAX && fabsf(most.watts - 23.0f) < 0.01f && fabsf(most.pos - 16.6f) < 0.01f && fabsf(w20.pos - 14.8f) < 0.01f,
               "80 m range 0: the most %.2f W at %.2f, 20 W at %.2f", (double)most.watts, (double)most.pos, (double)w20.pos);
        for (uint8_t range = 0; range < 2u; range++) for (uint8_t b = 0; b < WATTSTAB_BANDS; b++) {
            const wattstab_drive_t m = wattstab_drive(key(range, b), PWRTAB_K_CW, volts, 1000.0f);
            CHECK((wattstab_watts(key(range, b), PWRTAB_K_CW, volts, 25.0f) > m.watts + 0.01f) == (range == 0u && b == 1u));
        }
    }
}

/* By those at 5.3320 MHz (set A, 12.0 V, in the 80 m slot). */
static float step5332(float w)
{
    static const float r[][2] = { { 5, 0.064f }, { 7, 0.207f }, { 8, 0.395f }, { 9, 0.633f }, { 10, 0.950f }, { 11, 1.519f },
                                  { 13, 3.18f }, { 16, 6.18f }, { 20, 11.52f }, { 25, 14.53f } };
    return step_by(r, N(r), w);
}
/* By those at 5.3585 MHz (set D, 12.0 V, in the 60 m slot); under the first, 5.3320 MHz's shape, moved onto it. */
static float step5358(float w)
{
    static const float r[][2] = { { 5, 0.303f }, { 7, 1.123f }, { 8, 2.071f }, { 9, 3.431f }, { 10, 4.77f }, { 13, 10.33f },
                                  { 16, 13.61f }, { 20, 15.97f }, { 25, 17.57f } };
    return w < r[0][1] ? step5332(w) * r[0][0] / step5332(r[0][1]) : step_by(r, N(r), w);
}

/* 60 m. Range 1: the 60 m slot gives more watts at one drive than the 80 m slot. At 12.0 V a figure takes the drive that
 * 5.3585 MHz's readings give: never over it by more than 1.2 %, nor under it by more than 5 %. At 13.8 V, not measured
 * there: no more drive than at 12.0 V, and at one drive 80 m's gain in watts. In the 80 m slot a figure keeps to 5.3320
 * MHz's own readings. Range 0, not measured: its 80 m's drive, or 40 m's if that is lower. At the table's own figures
 * neither more nor less than that (2.5 %, the rounding to 0.1 step); between them, where the row is straight, never over
 * it by more than 5 % (0.42 dB). */
static void test_60m(void)
{
    static const float set[] = { 0.1f, 0.2f, 0.5f, 1, 2, 3, 5, 8, 10, 12, 15, 17, 20 };
    unsigned used = 0;
    for (float w = 0.1f; w < 17.5f; w += 0.1f) {
        float d60 = drive_out(1, 2, 12.0f, w), read = step5358(w);
        CHECKF(d60 <= read * 1.012f && d60 >= read * 0.95f, "60 m %.1f W: drive %.2f, by the readings %.2f", (double)w,
               (double)d60, (double)read);
        CHECKF(drive_out(1, 2, 13.8f, w) <= d60, "60 m at 13.8 V, %.1f W: drive %.2f", (double)w, (double)drive_out(1, 2, 13.8f, w));
        CHECKF(w >= 14.3f || drive_out(1, 1, 12.0f, w) <= step5332(w) * WAS_80M * 1.012f,
               "60 m in the 80 m slot, %.1f W: drive %.2f", (double)w, (double)drive_out(1, 1, 12.0f, w));
    }
    for (float p = 5.0f; p <= 25.0f; p += 0.1f) {
        float up60 = db(wattstab_watts(key(1, 2), PWRTAB_K_CW, 13.8f, p), wattstab_watts(key(1, 2), PWRTAB_K_CW, 12.0f, p));
        float up80 = db(wattstab_watts(key(1, 1), PWRTAB_K_CW, 13.8f, p), wattstab_watts(key(1, 1), PWRTAB_K_CW, 12.0f, p));
        /* 80 m's positions are kept to 0.1 too, and stand WAS_80M nearer to 0 since full-power: that rounding weighs as much more */
        CHECKF(fabsf(up60 - up80) <= 0.2f / WAS_80M, "60 m at 13.8 V, position %.1f: %.2f dB up, 80 m %.2f", (double)p, (double)up60, (double)up80);
    }
    for (unsigned i = 0; i < N(set) + 200u; i++) {
        float w = i < N(set) ? set[i] : (float)(i - N(set) + 1u) / 10.0f;
        float d80 = drive_out(0, 1, 12.0f, w), d40 = drive_out(0, 3, 12.0f, w), d60 = drive_out(0, 2, 12.0f, w);
        float low = d80 < d40 ? d80 : d40;
        used += i < N(set) && low < INFINITY;
        CHECKF(d60 <= drive_out(1, 2, 12.0f, w), "60 m %.1f W: range 0's drive %.2f over range 1's", (double)w, (double)d60);
        CHECKF(d60 <= low * (i < N(set) ? 1.025f : 1.05f) && (i >= N(set) || d60 >= low * 0.975f),
               "60 m range 0 %.1f W: drive %.2f, 80 m %.2f, 40 m %.2f", (double)w, (double)d60, (double)d80, (double)d40);
    }
    CHECK(used == N(set));      /* every figure 80 or 40 m can give */
}

/* watts-about: inside a measured band or not, both edges in; only the board that was measured. watts-join: and only on the
 * power range the band was read on: range 0 was read on 160, 80, 40, 20 and 17 m */
static void test_measured(void)
{
    static const struct { uint32_t lo, hi; int r0; } e[] = {
        { 1800000u, 2000000u, 1 }, { 3500000u, 4000000u, 1 }, { 5330500u, 5406500u, 0 }, { 7000000u, 7300000u, 1 }, { 10100000u, 10150000u, 0 },
        { 14000000u, 14350000u, 1 }, { 18068000u, 18168000u, 1 }, { 21000000u, 21450000u, 0 }, { 24890000u, 24990000u, 0 }, { 28000000u, 29700000u, 0 } };
    const uint8_t m = EEPROMCAL_MODEL_PMR171;
    CHECK(sizeof e / sizeof e[0] == WATTSTAB_BANDS);
    for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++) {
        for (uint8_t r = 0; r < 2u; r++) {
            const int want = r == 1u || e[i].r0;
            CHECK(!wattstab_measured(m, 2, r, e[i].lo - 1u) && wattstab_measured(m, 2, r, e[i].lo) == want);
            CHECK(wattstab_measured(m, 2, r, e[i].hi) == want && !wattstab_measured(m, 2, r, e[i].hi + 1u));
            CHECK(!wattstab_measured(m, 1, r, e[i].lo) && !wattstab_measured((uint8_t)(m + 1u), 2, r, e[i].lo));
        }
        CHECK(wattstab_band_at(m, 2, e[i].lo) == (int)i && wattstab_band_at(m, 2, e[i].hi) == (int)i && wattstab_band_at(m, 2, e[i].hi + 1u) == -1
              && wattstab_band_at(m, 1, e[i].lo) == -1);
        CHECK(!wattstab_measured(m, 2, 2u, e[i].lo) && !wattstab_measured(m, 2, 0xFFu, e[i].lo));     /* no such range; a calibration not read */
    }
    CHECK(wattstab_measured(m, 2, 1, 5332000u) && wattstab_measured(m, 2, 1, 5358500u));   /* the 60 m readings, range 1's */
    CHECK(!wattstab_measured(m, 2, 0, 5332000u) && !wattstab_measured(m, 2, 0, 5358500u));
    CHECK(!wattstab_measured(m, 2, 1, 0u) && !wattstab_measured(m, 2, 1, 145000000u));
}

int main(int argc, char **argv)
{
    test_keyups(argc > 1 ? argv[1] : "../tools/watts/keyups-20dec.txt");
    test_readings(argc > 2 ? argv[2] : "../tools/watts/readings.txt");
    test_small();
    test_rising();
    test_there_and_back();
    test_modes();
    test_none();
    test_supply();
    test_60m();
    test_measured();
    over_the_end();
    printf("wattstab: %s (%d failures)\n", failures ? "FAIL" : "all pass", failures);
    return failures != 0;
}
