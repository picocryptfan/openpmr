/* tx-vu-3: TX between ham bands. At the default TX range, every frequency inside the hardware
 * bound below 60 MHz, at 5 kHz steps, in USB and AM, gets from each per-band lookup on the key
 * path exactly what a ham-band frequency (14.2 MHz) of the same mode gets: the TX policy, the
 * coupling band (59), the TX switch's path, the drive's values (45), the HF power factor, the
 * carrier. In each region's band list. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "txpolicy.h"
#include "eepromcal.h"
#include "txswitch.h"
#include "txcarrier.h"

static int fails, checks, shown;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (shown++ < 12) { \
    printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

typedef struct { int pol, cpl, path, cal, pf, car; } look_t;

static txc_in_t car_in(uint32_t hz, uint8_t mode)
{
    txc_in_t in;
    memset(&in, 0, sizeof in);
    in.dial_hz = hz; in.mode = mode; in.xtal_hz = 26000000u; in.tx_if_hz = TXC_TX_IF_DEFAULT;
    in.pa36_fm_hi = -1; in.bw43_fm_hi = -1; in.iq_path = TXC_IQ_PLAIN;
    return in;
}

static look_t look(const txp_settings_t *s, const txsw_row_t *r, const txsw_cal_t *c,
                   const eepromcal_hfp_t *h, uint8_t plan, uint8_t variant, uint32_t hz, int am)
{
    look_t o;
    uint8_t other;
    float f = 0;
    const uint8_t bi = eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, hz, &other);
    o.pol = txp_check(s, hz, am ? TXP_MODE_AM : TXP_MODE_USB);
    o.cpl = eepromcal_cpl_band(hz) < EEPROMCAL_CPL_BANDS;
    o.path = txsw_refused(r, hz);
    o.cal = (int)txsw_cal_refused(r, hz, bi, c);
    o.pf = eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, variant, h, bi, c->range,
                                eepromcal_hfp_step(25u, c->range), &f);
    const txc_in_t in = car_in(hz, am ? TXC_AM : TXC_SSB);
    o.car = txc_refused(&in);
    return o;
}

int main(void)
{
    txp_settings_t s;
    txp_settings_default(&s);
    CHECK(s.tx_range == TXP_RANGE_FILTERS, "the default TX range is filters");
    const txsw_row_t *r = txsw_row(EEPROMCAL_MODEL_PMR171, TXSW_ANY_VARIANT);
    CHECK(r != NULL, "the PMR-171's TX switch row");
    if (!r)
        return 1;
    txsw_cal_t c;                       /* a unit whose every band is calibrated */
    memset(&c, 0, sizeof c);
    c.ok = 1u; c.range = 0u; c.hf_power = 40u;
    memset(c.trim, 100, sizeof c.trim);
    memset(c.level, 60, sizeof c.level);
    eepromcal_hfp_t h;
    memset(&h, 0, sizeof h);
    h.row_ok = 1u; h.b_ok = 1u;
    for (unsigned k = 0; k < EEPROMCAL_HFP_SLOTS; k++) {
        h.row[k] = 100u;
        memset(h.b[k], 80, sizeof h.b[k]);
    }
    unsigned swept = 0, edges = 0;
    for (uint8_t plan = 0; plan < EEPROMCAL_PLAN_COUNT; plan++)
        for (uint8_t variant = 1; variant <= 3; variant++)
            for (int am = 0; am <= 1; am++) {
                const look_t ref = look(&s, r, &c, &h, plan, variant, 14200000u, am);
                CHECK(ref.pol == TXP_OK && ref.cpl && ref.cal == 0 && ref.pf == 1,
                      "14.2 MHz keys (plan %u, A %u, am %d)", plan, variant, am);
                for (size_t b = 0; b < txp_hw_bound_count; b++) {
                    if (txp_hw_bound[b].hi_hz >= 60000000u)
                        continue;
                    for (uint32_t hz = txp_hw_bound[b].lo_hz; hz <= txp_hw_bound[b].hi_hz; hz += 5000u) {
                        look_t o = look(&s, r, &c, &h, plan, variant, hz, am);
                        swept++;
                        /* at the bound's own edges the signal leaves the bound: refused for that alone */
                        if (o.pol == TXP_REFUSED_HW_BOUND && (hz - txp_hw_bound[b].lo_hz < 10000u
                                                              || txp_hw_bound[b].hi_hz - hz < 10000u)) {
                            edges++;
                            o.pol = ref.pol;
                        }
                        CHECK(memcmp(&o, &ref, sizeof o) == 0,
                              "%lu Hz plan %u A %u am %d: pol %d/%d cpl %d path %d/%d cal %d pf %d car %d/%d",
                              (unsigned long)hz, plan, variant, am, o.pol, ref.pol, o.cpl, o.path, ref.path,
                              o.cal, o.pf, o.car, ref.car);
                    }
                }
            }
    /* cap-80m: through the glue's lookup (band_index_tx, then the factor at step 25), 80 m in every plan
     * is the capped slot and 40 m is not */
    for (uint8_t plan = 0; plan < EEPROMCAL_PLAN_COUNT; plan++)
        for (uint8_t variant = 1; variant <= 3; variant++) {
            uint8_t o80, o40;
            float f80 = -1, f40 = -1;
            const uint8_t b80 = eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, 3600000u, &o80);
            const uint8_t b40 = eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, plan, 7100000u, &o40);
            const uint8_t st = eepromcal_hfp_step(25u, c.range);
            CHECK(b80 == EEPROMCAL_BI_80M && b40 != EEPROMCAL_BI_80M, "80 m slot (plan %u): %u, 40 m %u", plan, b80, b40);
            CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, variant, &h, b80, c.range, st, &f80)
                  && eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, variant, &h, b40, c.range, st, &f40)
                  && f80 - f40 * EEPROMCAL_CAP_80M < 1e-5f && f40 * EEPROMCAL_CAP_80M - f80 < 1e-5f
                  && f40 == (variant <= 2u ? 0.55f : 0.80f * 0.55f),
                  "80 m capped, 40 m not (plan %u, A %u): %f %f", plan, variant, (double)f80, (double)f40);
        }
    /* the neighbour: nearest by its edge, the other side's index too */
    uint8_t other;
    CHECK(eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, 0, EEPROMCAL_PLAN_ITU2, 12000000u, &other) == 4 && other == 5,
          "12 MHz in ITU 2: 30 m, 20 m the other");
    CHECK(eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, 0, EEPROMCAL_PLAN_ITU2, 46000000u, &other) == 10 && other == 9,
          "46 MHz in ITU 2: 6 m, 10 m the other");
    CHECK(eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, 0, EEPROMCAL_PLAN_ITU2, 14200000u, &other) == 5
          && other == EEPROMCAL_NO_BAND, "in a band: that band");
    CHECK(eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, 0, EEPROMCAL_PLAN_ITU2, 100000000u, &other) == EEPROMCAL_NO_BAND,
          "from 60 MHz: no neighbour");
    printf("txsweep: %u frequencies (%u at a bound edge), %d checks, %d failures\n", swept, edges, checks, fails);
    return fails != 0;
}
