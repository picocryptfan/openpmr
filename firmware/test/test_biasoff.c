/* bias-offset: the pre-PA bias rule (txsw_drive_bias), every number here made up.
 *
 * Built twice: as the firmware has the table (every row 0 percent), and with -DPMR171_BIAS_PCT_17M and _10M set, as a
 * table with something in it would be. Compared with txsw_drive_cal, the steps before the rule:
 * - every board model and variant, both ranges, every band index, with the developer row off, half and full: outside the
 *   table the same words; inside it only the HF step channel moves, never above 80 m's own or twice the band's, and never below
 *   the band's;
 * - one 80 m trim wrong, still inside what the loader takes: never past twice the band's own;
 * - a calibration missing, refused or without 80 m's part: as before;
 * - the band indexes of 80, 17 and 10 m on every band list. */
#include <stdio.h>
#include <string.h>
#include "txswitch.h"
#include "eepromcal.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

#ifdef PMR171_BIAS_PCT_17M
#define PCT17 PMR171_BIAS_PCT_17M
#define PCT10 PMR171_BIAS_PCT_10M
#else
#define PCT17 0u
#define PCT10 0u
#endif

static uint32_t seed = 1u;
static uint32_t rnd(uint32_t lo, uint32_t hi)   /* lo to hi */
{
    seed = seed * 1664525u + 1013904223u;
    return lo + (seed >> 8) % (hi - lo + 1u);
}

/* a frequency on each HF band index; the index is given, as the glue gives it */
static const uint32_t hz_of[11] = { 1900000u, 3600000u, 5350000u, 7100000u, 10120000u, 14200000u, 18100000u, 21200000u,
                                    24900000u, 28500000u, 50100000u };

static int same(const txsw_op_t *a, unsigned na, const txsw_op_t *b, unsigned nb, unsigned but)   /* but: a step left out */
{
    if (na != nb) return 0;
    for (unsigned i = 0; i < na; i++)
        if (i != but && (a[i].kind != b[i].kind || a[i].a != b[i].a || a[i].b != b[i].b || a[i].n != b[i].n || a[i].v != b[i].v))
            return 0;
    return 1;
}

static void fill(txsw_cal_t *c, uint8_t range)
{
    memset(c, 0, sizeof *c);
    c->ok = 1u;
    c->range = range;
    c->hf_power = (uint8_t)rnd(1u, 90u);
    c->vu_ok = 1u;
    c->vu_power = (uint8_t)rnd(33u, 37u);
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) c->trim[i] = (uint8_t)rnd(0u, 220u);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++) c->level[i] = (uint8_t)rnd(0u, 100u);
}

static void sweep(void)
{
    static const uint8_t picks[] = { 0u, 50u, 100u, 255u };
    const txsw_row_t *p = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
    unsigned moved = 0, held = 0, in = 0, twice = 0;
    CHECK(p != NULL && p->dac_step_ch[TXSW_HF] == 2u, "the PMR-171's row, the HF step on channel 2");
    if (p == NULL) return;
    for (unsigned t = 0; t < 60u; t++)
        for (unsigned model = 0; model < 8u; model++)
            for (unsigned a = 0; a < 6u; a++)
                for (unsigned range = 0; range < 2u; range++) {
                    txsw_row_t r = *p;   /* another model's row, if it had one: the same steps, its own id */
                    r.model = (uint8_t)model;
                    const uint8_t variant = a == 5u ? 0xffu : (uint8_t)a;
                    txsw_cal_t c;
                    fill(&c, (uint8_t)range);
                    for (uint8_t bi = 0; bi < TXSW_LEVEL_SLOTS; bi++) {
                        const uint32_t hz = hz_of[bi < 11u ? bi : 10u];
                        txsw_op_t was[TXSW_MAX_OPS], now[TXSW_MAX_OPS], top[TXSW_MAX_OPS];
                        const unsigned n = txsw_drive_cal(&r, hz, bi, &c, was);
                        CHECK(n == 4u && was[3].kind == TXSW_OP_DAC && was[3].a == 2u, "keys, channel 2 last");
                        CHECK(txsw_drive_cal(&r, 3600000u, 1u, &c, top) == 4u, "80 m keys");
                        for (unsigned k = 0; k < sizeof picks; k++) {
                            const int row = model == TXSW_PMR171 && variant == 2u && range == 1u && (bi == 6u || bi == 9u);
                            const unsigned m = txsw_drive_bias(&r, hz, bi, &c, variant, picks[k], now);
                            const unsigned pct = !row ? 0u : picks[k] == 0u ? (bi == 6u ? PCT17 : PCT10) : picks[k] > 100u ? 100u : picks[k];
                            CHECK(txsw_bias_pct((uint8_t)model, variant, (uint8_t)range, bi, picks[k]) == pct, "model %u variant %u range %u index %u pick %u: %u percent", model, variant, range, bi, picks[k], pct);
                            CHECK(same(was, n, now, m, row ? 3u : 99u), "model %u variant %u range %u index %u pick %u: the same words", model, variant, range, bi, picks[k]);
                            if (!row || m != 4u) continue;
                            in++;
                            const unsigned own = was[3].v, e80 = top[3].v, v = now[3].v, cap = e80 < 200u ? e80 : 200u, to = cap < 2u * own ? cap : 2u * own;
                            CHECK(now[3].kind == TXSW_OP_DAC && now[3].a == 2u, "channel 2 still");
                            CHECK(v >= own && (v <= e80 || v == own) && v <= 200u, "index %u pick %u: %u between %u and %u", bi, picks[k], v, own, e80);
                            CHECK(v == (to > own ? own + (to - own) * pct / 100u : own), "index %u pick %u: %u from %u to %u", bi, picks[k], v, own, e80);
                            CHECK(v <= 2u * own, "index %u pick %u: %u over twice %u", bi, picks[k], v, own);
                            if (pct == 100u && to > own) CHECK(v == to, "all of the way is 80 m's own, or twice the band's");
                            if (pct == 100u && cap > 2u * own) twice++;
                            if (v > own) moved++;
                            else held++;
                        }
                    }
                }
    CHECK(in >= 480u && moved > 40u && held > 40u, "both ways round seen: %u lifted, %u left as they were", moved, held);
    CHECK(twice > 20u, "80 m's over twice the band's own seen: %u", twice);
}

/* a made-up unit whose trims are all 100, so 80 m's is twice the others', then its 80 m trim alone wrong */
static void wrong_trim(void)
{
    const txsw_row_t *p = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
    if (p == NULL) return;
    for (unsigned b = 0; b < 2u; b++) {
        const uint8_t bi = b ? 9u : 6u;
        txsw_op_t own[TXSW_MAX_OPS], e80[TXSW_MAX_OPS], half[TXSW_MAX_OPS], full[TXSW_MAX_OPS];
        txsw_cal_t c;
        fill(&c, 1u);
        c.hf_power = 20u;
        memset(c.trim, 100, sizeof c.trim);
        memset(c.level, 100, sizeof c.level);
        CHECK(txsw_drive_cal(p, hz_of[bi], bi, &c, own) == 4u && txsw_drive_cal(p, 3600000u, TXSW_BI_80M, &c, e80) == 4u, "keys");
        CHECK(e80[3].v == 2u * own[3].v, "80 m's %u, twice %u", e80[3].v, own[3].v);
        CHECK(txsw_drive_bias(p, hz_of[bi], bi, &c, 2u, 100u, full) == 4u && full[3].v == e80[3].v, "the right trim: full is 80 m's own");
        for (unsigned t = 103u; t <= 220u; t++) {   /* 101 and 102 round down to the same value */
            c.trim[TXSW_BI_80M] = (uint8_t)t;
            CHECK(txsw_drive_cal(p, 3600000u, TXSW_BI_80M, &c, e80) == 4u && e80[3].v > 2u * own[3].v && e80[3].v <= 200u, "80 m trim %u: %u, inside the stock's cap", t, e80[3].v);
            CHECK(txsw_drive_bias(p, hz_of[bi], bi, &c, 2u, 100u, full) == 4u && full[3].v == 2u * own[3].v, "80 m trim %u: full %u, the band's own %u", t, full[3].v, own[3].v);
            CHECK(txsw_drive_bias(p, hz_of[bi], bi, &c, 2u, 50u, half) == 4u && half[3].v == own[3].v + own[3].v / 2u, "80 m trim %u: half %u, the band's own %u", t, half[3].v, own[3].v);
        }
        CHECK(e80[3].v > 4u * own[3].v, "the worst trim: 80 m's over 4 times the band's own, %u and %u", e80[3].v, own[3].v);
    }
}

static void bad_cal(void)
{
    const txsw_row_t *p = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
    static const uint8_t picks[] = { 0u, 50u, 100u };
    if (p == NULL) return;
    for (unsigned k = 0; k < sizeof picks; k++)
        for (unsigned b = 0; b < 2u; b++) {
            const uint8_t bi = b ? 9u : 6u;
            const uint32_t hz = hz_of[bi];
            txsw_op_t o[TXSW_MAX_OPS], was[TXSW_MAX_OPS];
            txsw_cal_t c, d;
            fill(&c, 1u);
            c.hf_power = 20u;
            c.trim[1] = 200u; c.trim[bi] = 50u;   /* 80 m's well above the band's */
            d = c;
            CHECK(txsw_drive_cal(p, hz, bi, &c, was) == 4u, "keys");
            if (picks[k]) CHECK(txsw_drive_bias(p, hz, bi, &c, 2u, picks[k], o) == 4u && o[3].v > was[3].v, "lifted");
            CHECK(txsw_drive_bias(p, hz, bi, NULL, 2u, picks[k], o) == 0u, "no calibration: refused, as before");
            c.ok = 0u;
            CHECK(txsw_drive_bias(p, hz, bi, &c, 2u, picks[k], o) == 0u, "not loaded: refused");
            c = d; c.range = 2u;
            CHECK(txsw_drive_bias(p, hz, bi, &c, 2u, picks[k], o) == 0u, "range 2: refused");
            c = d; c.level[bi] = 101u;
            CHECK(txsw_drive_bias(p, hz, bi, &c, 2u, picks[k], o) == 0u, "the band's TX level unset: refused");
            c = d; c.level[TXSW_BI_80M] = 101u;
            CHECK(same(was, 4u, o, txsw_drive_bias(p, hz, bi, &c, 2u, picks[k], o), 99u), "80 m's part missing: the band's own");
            c = d;
            CHECK(same(was, 4u, o, txsw_drive_bias(p, hz, bi, &c, TXSW_ANY_VARIANT, picks[k], o), 99u), "the variant not known: the band's own");
            CHECK(txsw_drive_bias(NULL, hz, bi, &c, 2u, picks[k], o) == 0u, "no TX row: refused");
            /* VHF/UHF, as if confirmed: never lifted, whatever index it is given */
            txsw_row_t v = *p;
            v.vu_confirm = 1u;
            v.known |= 1u << TXSW_K_DAC_VU;
            const unsigned n = txsw_drive_cal(&v, 145500000u, bi, &c, was);
            CHECK(n != 0u && same(was, n, o, txsw_drive_bias(&v, 145500000u, bi, &c, 2u, picks[k], o), 99u), "VHF: the same words");
        }
}

static void lift(void)
{
    for (unsigned own = 0; own < 256u; own++)
        for (unsigned top = 0; top < 256u; top++)
            for (unsigned pct = 0; pct < 256u; pct += 5u) {
                const unsigned v = txsw_bias_lift((uint8_t)own, (uint8_t)top, (uint8_t)pct);
                if (!(v >= own && (v <= top || v == own))) { CHECK(0, "%u to %u at %u: %u", own, top, pct, v); return; }
            }
    CHECK(txsw_bias_lift(60u, 120u, 0u) == 60u && txsw_bias_lift(60u, 120u, 50u) == 90u && txsw_bias_lift(60u, 120u, 100u) == 120u, "none, half, all");
    CHECK(txsw_bias_lift(60u, 120u, 255u) == 120u && txsw_bias_lift(120u, 60u, 100u) == 120u, "never past the top, never down to it");
}

int main(void)
{
    for (uint8_t plan = 0; plan < EEPROMCAL_PLAN_COUNT; plan++)
        CHECK(eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, 3600000u) == TXSW_BI_80M
              && eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, 18100000u) == 6u
              && eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, 28500000u) == 9u, "band list %u: 80, 17 and 10 m", plan);
    sweep();
    wrong_trim();
    bad_cal();
    lift();
    printf("biasoff: 17 m %u, 10 m %u percent: %d checks, %d failed\n", (unsigned)PCT17, (unsigned)PCT10, checks, fails);
    return fails != 0;
}
