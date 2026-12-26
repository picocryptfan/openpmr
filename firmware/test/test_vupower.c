/* dial-fix-2: the VHF/UHF power factor (RadioManagement_SetBandPowerFactor, radio_management.c, cut out by
 * the Makefile) goes by the TX frequency's band, not the band passed: a power change while keyed passes
 * ts.band (dial-fix item 1, radio_management.c's pwr_adj by band->band_mode). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef float float32_t;
#define MAX_BANDS 4
#define BAND_GEN 20
#define BAND_MODE_80 0
#define BAND_MODE_10 1
#define ADJ_REF_PWR 0
#define ADJ_FULL_POWER 1
#define PA_LEVEL_MINIMAL 0
#define TX_POWER_FACTOR_MAX_INTERNAL 10.0f
typedef struct { uint32_t tune; uint8_t band_mode; } BandInfo;
typedef struct { int32_t mW; } lvl_t;
typedef struct { const lvl_t *levels; uint32_t count; } pa_power_levels_info_t;
static const lvl_t mchf_rf_power_levels[] = { { 500 } };
static const pa_power_levels_info_t mchf_power_levelsInfo = { mchf_rf_power_levels, 1 }, steps = { mchf_rf_power_levels, 1 };
static const BandInfo b20 = { 14000000u, 2 }, b2m = { 144000000u, 3 }, bgen = { 0, BAND_GEN };
static const BandInfo *const bandInfo[MAX_BANDS] = { &b20, &b2m, NULL, NULL };
static struct { float32_t tx_power_factor; bool power_modified; uint8_t pwr_adj[2][4]; } ts;
static struct { uint32_t tune_old, tune_new; } df;
static bool radioManagement_SwitchTxRx_running;
static uint8_t pmr171_step_now, pmr171_cap_now;
static uint32_t tx_hz;

static int hf_ret;                     /* 0 not the HF path; 1 the HF path, its factor hf_pf */
static float hf_pf_set;
static uint32_t hf_hz;                 /* the frequency its drive was asked at */
static int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf) { hf_hz = hz; (void)step; (void)cap; *pf = hf_pf_set; return hf_ret; }
static float32_t pmr171_pf_cap = -1.0f;   /* recall-follow-3: radio_management.c's */
static int vu_ret; static float vu_f;   /* vu-pra: 0 off the V/UHF row, as on another model */
static int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf) { (void)hz; (void)step; if (pf) *pf = vu_f; return vu_ret; }
static const pa_power_levels_info_t *RadioManagement_PowerLevels(void) { return &steps; }   /* the PMR-171's steps */
static bool RadioManagement_IsGenericBand(const BandInfo *b) { return b->band_mode == BAND_GEN; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return tx_hz; }
static bool RadioManagement_IsPowerFactorReduce(uint32_t hz) { return hz < 8000000u; }
static const BandInfo *RadioManagement_GetBandInfo(uint8_t m) { return bandInfo[m]; }
static float32_t RadioManagement_CalculatePowerFactorScale(int32_t p) { (void)p; return 1.0f; }
static const BandInfo *RadioManagement_GetBand(uint32_t hz)
{
    return hz >= 144000000u && hz < 148000000u ? &b2m : hz >= 14000000u && hz < 14350000u ? &b20 : &bgen;
}

#include VUPOWER

int main(void)
{
    ts.pwr_adj[ADJ_REF_PWR][2] = 60;    /* 20 m */
    ts.pwr_adj[ADJ_REF_PWR][3] = 30;    /* 2 m */

    tx_hz = 145500000u;                 /* keyed on 2 m with ts.band 20 m (split, a frequency set in TX) */
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor > 0.29f && ts.tx_power_factor < 0.31f);   /* 2 m's, not 20 m's 0.60 */

    tx_hz = 50000000u;                  /* between the set's bands with ts.band 20 m: the lower neighbour */
    ts.tx_power_factor = 0;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor > 0.29f && ts.tx_power_factor < 0.31f);

    tx_hz = 14200000u;                  /* the band passed is the TX frequency's: unchanged */
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor > 0.59f && ts.tx_power_factor < 0.61f);

    /* recall-follow-3 (review-277b): a cap held: the factor written once, at most the cap; power_modified as before */
    tx_hz = 145500000u;
    ts.power_modified = false;
    pmr171_pf_cap = 0.1f;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor == 0.1f && !ts.power_modified);
    pmr171_pf_cap = 0.5f;                /* above the fresh value: no effect */
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor > 0.29f && ts.tx_power_factor < 0.31f);
    hf_ret = 1; hf_pf_set = 0.4f;        /* the HF path */
    pmr171_pf_cap = 0.25f;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor == 0.25f);
    pmr171_pf_cap = -1.0f;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(ts.tx_power_factor == 0.4f);
    /* ten-window: split with XIT: in the key-up's own call the TX VFO's dial (28.9995) has no XIT yet, and what goes out
     * (29.0007) is on the other side of a drive window's edge: the drive is asked at what goes out. Else at the TX dial */
    tx_hz = 28999500u; df.tune_new = 29000700u;
    radioManagement_SwitchTxRx_running = true;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(hf_hz == 29000700u);
    radioManagement_SwitchTxRx_running = false;
    RadioManagement_SetBandPowerFactor(&b20, 500);
    CHECK(hf_hz == 28999500u);
    hf_ret = 0;

    (void)df; (void)RadioManagement_GetBand;   /* used by the cut function; kept for its mutant */
    /* vu-pra: on the V/UHF row the stock's keyed factor; no row: no drive */
    vu_ret = 1; vu_f = 0.02f; ts.tx_power_factor = 0.3f;
    RadioManagement_SetBandPowerFactor(&b2m, 500);
    CHECK(ts.tx_power_factor > 0.0199f && ts.tx_power_factor < 0.0201f);
    vu_ret = -1; ts.power_modified = false;
    RadioManagement_SetBandPowerFactor(&b2m, 500);
    CHECK(ts.tx_power_factor == 0 && ts.power_modified);
    vu_ret = 1; vu_f = 0.02f; pmr171_pf_cap = 0.01f; ts.power_modified = false;   /* fix-333-11 (L1): HF's keyed cap holds */
    RadioManagement_SetBandPowerFactor(&b2m, 500);
    CHECK(ts.tx_power_factor == 0.01f && !ts.power_modified);
    pmr171_pf_cap = -1.0f;
    vu_ret = 0;
    printf("vupower: %s\n", fails ? "FAILED" : "ok");   /* fix-333: after every check */
    return fails != 0;
}
