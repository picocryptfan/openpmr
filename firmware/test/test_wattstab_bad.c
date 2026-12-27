/* join-5 (review-batch-12b, L1): a power table that isn't one. The table is in flash sectors 8-11, which a cut write leaves
 * blank, and it sets the drive: a spoiled row gives no position at all, and a figure in watts then runs on the step kept
 * beside it, never on full drive. RW: wattstab.c over a copy of the table this test may write. */
#include <stdio.h>
#include <string.h>
#include "wattset.h"
#include RW

static int failures;
static unsigned checks;
#define CHECKF(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c); \
                                         printf(__VA_ARGS__); printf("\n"); } } } while (0)
#define KEPT 9u     /* the step beside the watts */

static eepromcal_hfp_t cal;
static uint16_t empty[PWRTAB_ROWS][PWRTAB_POINTS];
static const float volts[] = { 12.0f, 13.0f, 13.8f };

static wattset_in_t in(unsigned range, unsigned band, float v, uint16_t dw)
{
    return (wattset_in_t){ .model = EEPROMCAL_MODEL_PMR171, .variant = 2u, .range = (uint8_t)range, .slot = (uint8_t)band,
                           .other = EEPROMCAL_NO_BAND, .kind = PWRTAB_K_CW, .t = &cal, .tab = empty, .volts = v,
                           .step = KEPT, .set_dw = dw, .built = dw != 0u };
}

/* the band as a key-up reads it: ok, on the table; else no position, no watts, not "measured", and the kept step's drive */
static void band(unsigned range, unsigned b, int ok, const char *what)
{
    static const uint32_t hz[WATTSTAB_BANDS] = { 1900000u, 3700000u, 5360000u, 7100000u, 10120000u, 14200000u, 18100000u,
                                                 21200000u, 24900000u, 28500000u };
    const wattstab_key_t k = { EEPROMCAL_MODEL_PMR171, 2u, (uint8_t)range, (uint8_t)b };
    for (unsigned v = 0; v < sizeof volts / sizeof volts[0]; v++)
        for (unsigned dw = 1; dw <= 200u; dw = dw * 2u + 1u) {
            const wattstab_drive_t d = wattstab_drive(k, PWRTAB_K_CW, volts[v], (float)dw / 10.0f);
            wattset_in_t i = in(range, b, volts[v], (uint16_t)dw), s = in(range, b, volts[v], 0u);
            float f = -1.0f, g = -2.0f;
            CHECKF((d.st == WATTSTAB_NONE && d.pos == 0.0f) == !ok, "%s: range %u band %u %u dW: position %.2f", what, range, b, dw, (double)d.pos);
            CHECKF((wattstab_watts(k, PWRTAB_K_CW, volts[v], 10.0f) < 0.0f) == !ok, "%s: range %u band %u: watts", what, range, b);
            CHECKF(wattset_on_step(&i) == !ok, "%s: range %u band %u: on the step", what, range, b);
            if (ok)
                continue;
            i.set_dw = 0u;      /* as tx_factor does on such a band */
            CHECKF(wattset_tx_factor(&i, &f, NULL) && wattset_tx_factor(&s, &g, NULL) && f == g, "%s: %f, the step's %f", what, (double)f, (double)g);
        }
    if (!ok)
        CHECKF(!wattstab_measured(k.model, k.variant, k.range, hz[b]), "%s: range %u band %u told as measured", what, range, b);
}

int main(void)
{
    static wattstab_band_t was[3][WATTSTAB_BANDS];
    cal.row_ok = cal.b_ok = 1u;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        cal.row[i] = (uint16_t)(50u + i);
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++)
            cal.b[i][k] = (uint8_t)(10u + 4u * k + i);
    }
    memcpy(was, wattstab_rows, sizeof was);
    for (unsigned r = 0; r < 2u; r++)
        for (unsigned b = 0; b < WATTSTAB_BANDS; b++)
            band(r, b, 1, "as built");
    static const char *const what[] = { "blank", "all 0", "cut after the third point", "a position falls", "a position over 25.0",
                                        "a point left out", "the top under the last point", "the top's position over 25.0",
                                        "the top's watts under the last figure's", "the top's watts blank" };
    for (unsigned row = 0; row < 3u; row++)
        for (unsigned b = 0; b < WATTSTAB_BANDS; b++)
            for (unsigned w = 0; w < sizeof what / sizeof what[0]; w++) {
                wattstab_band_t *p = &wattstab_rows[row][b];
                unsigned n = 0;
                while (n < WATTSTAB_POINTS && p->pos[n])
                    n++;
                const uint8_t kept = p->pos[4];
                switch (w) {
                case 0: memset(p, 0xFF, sizeof *p); break;
                case 1: memset(p, 0, sizeof *p); break;
                case 2: memset(&p->pos[3], 0xFF, sizeof *p - 3u); break;
                case 3: p->pos[4] = p->pos[5]; p->pos[5] = kept; break;
                case 4: p->pos[n - 1u] = 251u; break;
                case 5: p->pos[4] = 0; break;
                case 6: p->top_pos = (uint8_t)(p->pos[n - 1u] - 1u); break;
                case 7: p->top_pos = 251u; break;
                case 8: p->top_cw = (uint16_t)(wattstab_set_cw[n - 1u] - 1u); break;
                default: if (n == WATTSTAB_POINTS) continue; p->top_cw = 0xFFFFu; break;    /* over 20 W there's no next figure */
                }
                /* rows 0 and 1 are range 1's at two supplies, one spoiled is both; row 2 is range 0's */
                band(row == 2u ? 0u : 1u, b, 0, what[w]);
                band(row == 2u ? 1u : 0u, b, 1, what[w]);
                band(row == 2u ? 0u : 1u, (b + 1u) % WATTSTAB_BANDS, 1, what[w]);
                *p = was[row][b];
            }
    printf("wattstab_bad: %s (%u checks, %d failures)\n", failures ? "FAIL" : "all pass", checks, failures);
    return failures != 0;
}
