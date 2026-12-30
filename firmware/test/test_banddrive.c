/* band-drive: keyed, UiDriver_DisplayBandForFreq (ui_driver.c) redraws the band but never raises the drive factor, and
 * no other RadioManagement_SetPowerLevel call that doesn't raise the level does either (radio_management.c); the cap is
 * applied before the one write, so nothing called after it (the sidetone gain, the display) sees a higher value.
 * The functions are cut out by the Makefile and run over the stubs below; the Makefile turns each write of
 * ts.tx_power_factor in them into (the write, pf_wrote()), so a write above the cap is seen even when a capped one
 * follows it (band-drive-2, review-281's mutant A). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
/* am-bench: AM's map is made after each change of the factor: counted, with the factor it was made for */
static int am_maps;
static float am_pf;
void Pmr171AmLin_Power(void);
uint8_t tun_floor_use(uint8_t floor, uint8_t set, uint8_t cap);
uint8_t RadioManagement_PowerStepUse(uint8_t set);
uint8_t RadioManagement_PowerStepDrive(uint8_t set);
static struct { bool high_vswr_detected; } swrm;
/* tuner.h: its txprotect.h clashes with the stubs */
#include "eepromcal.h"   /* steps-30-fix-5: the real step tops and step in effect */

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(a, b) ((a) > (b) - 0.0005f && (a) < (b) + 0.0005f)
#define BDRV_LEVEL_CAP 1   /* pa-derate-carry: #66 and #299 merged, case 22 runs */

typedef float float32_t;
typedef unsigned power_level_t;
#define __IO volatile
#define MAX_BANDS 4
#define BAND_GEN 20
#define BAND_MODE_80 0
#define BAND_MODE_10 1
#define ADJ_REF_PWR 0
#define ADJ_FULL_POWER 1
#define PA_LEVEL_FULL 0u
#define PA_LEVEL_MINIMAL 0
#define PMR171_POWER_STEPS 30u   /* radio_management.h (steps-30) */
#define TX_POWER_FACTOR_MAX_INTERNAL 10.0f
#define DEMOD_AM 2
#define DEMOD_USB 0
#define DEMOD_FM 4
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define PA_LEVEL_TUNE_KEEP_CURRENT 0xffu

typedef struct { uint32_t tune; uint8_t band_mode; } BandInfo;
typedef struct { int32_t mW; } lvl_t;
typedef struct { const lvl_t *levels; uint32_t count; } pa_power_levels_info_t;
static const lvl_t mchf_rf_power_levels[] = { { 500 } };
static const pa_power_levels_info_t mchf_power_levelsInfo = { mchf_rf_power_levels, 1 };
static lvl_t step_levels[PMR171_POWER_STEPS];
static const pa_power_levels_info_t steps = { step_levels, PMR171_POWER_STEPS };
static const struct { int32_t max_am_power, reference_power; } mchf_pa = { 2000, 100000 };
static const BandInfo b80 = { 3500000u, 0 }, b10 = { 28000000u, 1 }, b20 = { 14000000u, 2 }, b2m = { 144000000u, 3 },
        bgen = { 0, BAND_GEN };
static const BandInfo *const bandInfo[MAX_BANDS] = { &b80, &b10, &b20, &b2m };
static struct
{
    float32_t tx_power_factor;
    bool power_modified;
    uint8_t pwr_adj[2][4];
    uint8_t dmod_mode, power_level, txrx_mode, tune_power_level;
    int32_t power;
    const BandInfo *band_effective, *band;
} ts;
static struct { uint32_t tune_old, tune_new; } df;
static uint8_t pmr171_step_now, pmr171_cap_now;   /* pwr-watts: radio_management.c's */
static __IO bool radioManagement_SwitchTxRx_running;
static bool pmr171_tune_moves;
static float32_t pmr171_pf_cap = -1.0f;   /* radio_management.c's (recall-follow-3's cap) */
static uint32_t tx_hz;
static float32_t seen_max;   /* the highest factor anything called after the write saw */
static int band_draws;
static int pf_writes;    /* writes of the factor since the last key_up */
static void pf_wrote(void) { pf_writes++; if (ts.tx_power_factor > seen_max) seen_max = ts.tx_power_factor; }

/* the stock's HF rule as the stubs' rows: 20 m 0.40 at step 25, the strip above it to the next stock band the lower
 * neighbour's 0.30 (between bands, eepromcal's min), scaled by the step; VHF/UHF not the HF path */
/* pwr-watts: Pmr171EepromCal_TxFactor; with watts_pf set (power in watts, 0 or more) the watts figure, unless a
 * lower step is asked for (cap, 0 none), whose factor it then gives; last_cap the cap of the last call */
static float watts_pf = -1.0f;
static uint8_t last_cap;
static int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf)
{
    last_cap = cap;
    if (hz >= 30000000u)
    {
        return 0;
    }
    if (watts_pf >= 0 && cap == 0)
    {
        *pf = watts_pf;
        return 1;
    }
    *pf = (hz >= 14000000u && hz < 14350000u ? 0.40f : 0.30f) * (cap != 0 ? cap : step) / 25.0f;
    return 1;
}
static bool RadioManagement_Tuning(void) { return false; }
static int step_forms;   /* watts-power: a step set last clears the watts; a level never does */
static void Pmr171EepromCal_StepForm(void) { step_forms++; }
static int Pmr171UiKeys_PowerKey(void) { return 0; }   /* watts-screen: in steps here */
static void Pmr171UiKeys_PowerNote(void) { }
/* fix-333-10: vu-pra's V/UHF factor; 0 is off the V/UHF path, so the HF factor above decides */
static int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf) { (void)hz; (void)step; (void)pf; return 0; }
static uint8_t txpr_level_held(uint8_t level, bool steps_on) { (void)steps_on; return level; }
/* steps-30-fix-5: the glue's two (pmr171_eepromcal_glue.c) over the real eepromcal, a PMR-171 on board variant
 * bd_variant with its cal read, range 0 */
static uint8_t bd_variant = 2u;
static uint8_t Pmr171EepromCal_StepTop(int fm) { return eepromcal_step_top(EEPROMCAL_MODEL_PMR171, bd_variant, fm); }
static uint8_t Pmr171EepromCal_StepInEffect(uint8_t step, int fm)
{
    const uint8_t top = Pmr171EepromCal_StepTop(fm);
    const uint8_t s = eepromcal_step_in_effect(step, EEPROMCAL_MODEL_PMR171, 0u, bd_variant, fm);
    return s != 0u ? s : step > top ? top : step;
}
static const pa_power_levels_info_t *RadioManagement_PowerLevels(void) { return &steps; }
static bool RadioManagement_IsGenericBand(const BandInfo *b) { return b->band_mode == BAND_GEN; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return tx_hz; }
static bool RadioManagement_IsPowerFactorReduce(uint32_t hz) { return hz < 8000000u; }
static const BandInfo *RadioManagement_GetBandInfo(uint8_t m) { return bandInfo[m]; }
static float32_t RadioManagement_CalculatePowerFactorScale(int32_t p) { (void)p; return 1.0f; }
static const BandInfo *RadioManagement_GetBand(uint32_t hz)
{
    return hz >= 144000000u && hz < 148000000u ? &b2m : hz >= 14000000u && hz < 14350000u ? &b20 : &bgen;
}
static bool RadioManagement_UsesTxSidetone(void) { return true; }   /* CW: the sidetone gain is set after the write */
static void Codec_TxSidetoneSetgain(uint8_t m) { (void)m; if (ts.tx_power_factor > seen_max) seen_max = ts.tx_power_factor; }
static void UiDriver_DisplayPowerLevel(void) { if (ts.tx_power_factor > seen_max) seen_max = ts.tx_power_factor; }
static void UiDriver_DisplayBand(const BandInfo *b) { (void)b; band_draws++; }
/* band-drive-2: txprotect's hold on the lowest level for a hot PA (the last tick's power_min) */
static bool txpr_held;
static int hold_starts;          /* band-drive-3: held calls that handed txprotect the user's level */
static uint8_t hold_from;        /*   and that level */
static uint8_t hold_asked;       /*   and the level the call asked for (review on #299, point 3) */
static int txpr_stepped;          /* pwr-watts: txprotect's step.stepped, set by HoldStart or a tick's step-down */
static int Pmr171TxProtect_Stepped(void) { return txpr_stepped; }
static void Pmr171TxProtect_HoldStart(uint8_t asked) { hold_starts++; hold_from = ts.power_level; hold_asked = asked; txpr_stepped = 1; }
static uint8_t RadioManagement_PowerLevelMin(void) { return (uint8_t)(RadioManagement_PowerLevels()->count - 1u); }
static uint8_t tun_floor;        /* tuner-floor: the tuner's lowest step, 0 none */
static uint8_t Pmr171Tuner_PowerFloor(void) { return tun_floor; }
/* pa-derate: the held value is a level (the glue's level_cap: the lowest level allowed, 0 none), not a flag; a hold for
 * a hot PA is the lowest level, a step cap the cap's level (step s is level 25 - s) */
static uint8_t txpr_cap_level;   /* a step cap's level, 0 none; txpr_held wins */
static int Pmr171TxProtect_LevelHeld(void)
{
    return txpr_held ? (int)RadioManagement_PowerLevelMin() : (int)txpr_cap_level;
}
/* ui_driver.c's, by change_and_wrap_uint: past max back to min */
static void incr_wrap_uint8(volatile uint8_t *p, uint8_t min, uint8_t max) { *p = *p >= max ? min : (uint8_t)(*p + 1u); }
bool RadioManagement_SetPowerLevel(const BandInfo *band, power_level_t power_level);   /* SetPowerStep comes first */
uint8_t RadioManagement_PowerStepTop(void);   /* and before the step top */

#include RM_FN
#include UID_FN

/* a key-up at hz on step st: SwitchTxRx's own SetPowerLevel, the fresh value. band-drive-3 (Aram's review of #281):
 * as the firmware makes it, inside SwitchTxRx (running) and before ts.txrx_mode turns TX, so still RX */
static void key_up(uint32_t hz, uint8_t st)
{
    tx_hz = hz;
    ts.txrx_mode = TRX_MODE_RX;
    df.tune_new = tx_hz;                    /* SwitchTxRx sets it first */
    radioManagement_SwitchTxRx_running = true;
    pf_writes = 0;
    RadioManagement_SetPowerLevel(RadioManagement_GetBand(hz), (power_level_t)(PMR171_POWER_STEPS - st));
    CHECK(pf_writes == 1);   /* one write a call, and the hook is in place */
    ts.txrx_mode = TRX_MODE_TX;
    radioManagement_SwitchTxRx_running = false;
    pf_writes = 0;
    ts.band_effective = RadioManagement_GetBand(hz);
    seen_max = 0;
    band_draws = 0;
}

void Pmr171AmLin_Power(void) { am_maps++; am_pf = (float)ts.tx_power_factor; }
int main(void)
{
    for (unsigned i = 0; i < PMR171_POWER_STEPS; i++)
    {
        step_levels[i].mW = 1000;
    }
    ts.pwr_adj[ADJ_REF_PWR][3] = 30;   /* 2 m: 0.30 */
    ts.dmod_mode = DEMOD_USB;

    /* 1. keyed between two of the stock's bands (14.4 MHz, UHSDR's generic band), then into the nearest band
     * (20 m): the band is redrawn, the factor stays the key-up's 0.12 (the strip's 0.30 at step 10, kept by
     * ChangeFrequency's MoveFactor), never 20 m's 0.16 (0.40 at step 10) */
    key_up(14400000u, 10);
    CHECK(NEAR(ts.tx_power_factor, 0.12f));
    tx_hz = 14300000u;                 /* ChangeFrequency's MoveFactor kept 0.12 */
    UiDriver_DisplayBandForFreq(14300000u);
    CHECK(band_draws == 1 && ts.band_effective == &b20);
    CHECK(NEAR(ts.tx_power_factor, 0.12f));
    CHECK(seen_max <= 0.1205f);

    /* 2. unkeyed, the same move: the full recompute, 20 m's 0.40 at step 10 */
    key_up(14400000u, 10);
    ts.txrx_mode = TRX_MODE_RX;
    tx_hz = 14300000u;
    UiDriver_DisplayBandForFreq(14300000u);
    CHECK(band_draws == 1 && NEAR(ts.tx_power_factor, 0.16f));

    /* 3. keyed, from the band into the strip: lowering is fine */
    key_up(14300000u, 10);
    CHECK(NEAR(ts.tx_power_factor, 0.16f));
    tx_hz = 14400000u;
    UiDriver_DisplayBandForFreq(14400000u);
    CHECK(band_draws == 1 && NEAR(ts.tx_power_factor, 0.12f));

    /* 4. keyed in the strip (generic band): every keyed redraw recomputes, and none raises */
    key_up(14400000u, 10);
    ts.tx_power_factor = 0.10f;        /* lower than a key-up here (an earlier move's cap) */
    UiDriver_DisplayBandForFreq(14400000u);
    CHECK(NEAR(ts.tx_power_factor, 0.10f) && seen_max <= 0.1005f);

    /* 5. keyed, the same level again (CAT, a link, the menu, SetPowerStep, txprotect's step): no rise */
    key_up(14400000u, 10);
    tx_hz = 14300000u;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 10));
    CHECK(NEAR(ts.tx_power_factor, 0.12f) && seen_max <= 0.1205f && pf_writes == 1);

    /* 6. keyed, a lower level (a channel's lowering, the SWR trip, txprotect's step down) whose fresh value is above
     * the capped one: 20 m's row at step 9 (0.144) above the strip's at step 10 (0.12): stays 0.12, never seen higher */
    key_up(14400000u, 10);
    tx_hz = 14300000u;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 9));
    CHECK(NEAR(ts.tx_power_factor, 0.12f) && seen_max <= 0.1205f);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 9);

    /* 7. keyed, a lower level whose fresh value is lower: the fresh value */
    key_up(14300000u, 10);
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 5));
    CHECK(NEAR(ts.tx_power_factor, 0.08f));

    /* 8. keyed, a raised level: what a key-up there gets */
    key_up(14400000u, 10);
    tx_hz = 14300000u;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 12));
    CHECK(NEAR(ts.tx_power_factor, 0.192f));

    /* 9. the key-up itself (SwitchTxRx's call): fresh, above the factor before it */
    ts.tx_power_factor = 0.05f;
    key_up(14300000u, 10);
    CHECK(NEAR(ts.tx_power_factor, 0.16f));

    /* 10. VHF/UHF (UHSDR's path), keyed, the same level: no rise above the factor in use */
    key_up(145500000u, 10);
    CHECK(NEAR(ts.tx_power_factor, 0.30f));
    ts.tx_power_factor = 0.20f;
    RadioManagement_SetPowerLevel(&b2m, (power_level_t)(PMR171_POWER_STEPS - 10));
    CHECK(NEAR(ts.tx_power_factor, 0.20f) && seen_max <= 0.2005f);

    /* 11. a caller's own lower cap (recall-follow-3's MoveTaken) stands, and is back after the call; none is left
     * held after any call above */
    CHECK(pmr171_pf_cap < 0);
    key_up(14300000u, 10);
    pmr171_pf_cap = 0.11f;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 10));
    CHECK(NEAR(ts.tx_power_factor, 0.11f) && seen_max <= 0.1105f && NEAR(pmr171_pf_cap, 0.11f));
    pmr171_pf_cap = -1.0f;

    /* 12-16. band-drive-2 (review-281): while txprotect holds step 1 for a hot PA, keyed at 20 m on step 10 and put
     * on step 1 by the tick (0.016), no keyed raise gets above it, not even until the next tick: CAT's step, the
     * open protocol's STATE_SET step and its level, a channel recall's step, the power key's wrap to step 25 */
    key_up(14300000u, 10);
    ts.band = &b20;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 1));   /* the tick's step down */
    txpr_held = true;
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f));
    seen_max = 0;
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 20));   /* 12. CAT, step 20 */
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    RadioManagement_SetPowerStep(25);                                       /* 13. the open protocol's step */
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)PA_LEVEL_FULL);   /* 14. the open protocol's level */
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 25));   /* 15. a recall, step 25 */
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    ts.band_effective = &b20;
    CHECK(step_forms == 1);                                                 /* step 13's setter alone, no level */
    UiAction_ChangePowerLevel();                                            /* 16. the power key: 1 wraps to 25 */
    CHECK(step_forms == 2);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    /* 16b. watts-screen: the power key goes under the tuner's lowest step, 14 here; a step an older build kept under
     * it is in use as 14, so the next press is 13 */
    {
        const uint8_t mode = ts.txrx_mode, lvl = ts.power_level;
        const bool held = txpr_held;
        txpr_held = false; ts.txrx_mode = TRX_MODE_RX; tun_floor = 14;
        ts.power_level = PMR171_POWER_STEPS - 15;
        UiAction_ChangePowerLevel();
        CHECK(ts.power_level == PMR171_POWER_STEPS - 14);
        UiAction_ChangePowerLevel();
        CHECK(ts.power_level == PMR171_POWER_STEPS - 13);
        ts.power_level = PMR171_POWER_STEPS - 8;
        UiAction_ChangePowerLevel();
        CHECK(ts.power_level == PMR171_POWER_STEPS - 13);
        tun_floor = 0;
        ts.power_level = PMR171_POWER_STEPS - 14;
        UiAction_ChangePowerLevel();
        CHECK(ts.power_level == PMR171_POWER_STEPS - 13);
        ts.txrx_mode = mode; txpr_held = held;
        RadioManagement_SetPowerLevel(ts.band, (power_level_t)lvl);
        ts.power_level = lvl;
    }
    /* 17. no hold (keyed with the PA cool since the key-up; a hold ends only at an unkeyed tick, never while keyed):
     * a keyed raise gets what a key-up there gets */
    txpr_held = false;
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 12));
    CHECK(ts.power_level == PMR171_POWER_STEPS - 12 && NEAR(ts.tx_power_factor, 0.192f));
    /* 17b. pa-derate: a step cap of 10 (level 15) held keyed: a raise to step 20 gets step 10, a lowering to 5 stands */
    txpr_cap_level = (uint8_t)(PMR171_POWER_STEPS - 10);
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 20));
    CHECK(ts.power_level == PMR171_POWER_STEPS - 10 && hold_asked == PMR171_POWER_STEPS - 20);   /* the step asked goes to txprotect */
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 5));
    CHECK(ts.power_level == PMR171_POWER_STEPS - 5);
    txpr_cap_level = 0;

    /* 18. band-drive-3 (review-281b): unkeyed the hold never applies, flag up or not (up while a key-up would be
     * held, or still the last keyed tick's until the next tick): a level set in RX is the one asked */
    ts.txrx_mode = TRX_MODE_RX;
    txpr_held = true;
    hold_starts = 0;
    RadioManagement_SetPowerLevel(ts.band, (power_level_t)(PMR171_POWER_STEPS - 20));
    CHECK(ts.power_level == PMR171_POWER_STEPS - 20 && hold_starts == 0);
    /* 19. band-drive-3 (review-281b): a key-up while the hold is up (the PA hot at the last unkeyed tick) starts at
     * step 1 (0.016 at 20 m), in its own call, never at the user's step 20 until its first keyed tick; the user's
     * step goes to txprotect, to give back at the unkey */
    key_up(14300000u, 20);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && NEAR(ts.tx_power_factor, 0.016f));
    CHECK(hold_starts == 1 && hold_from == PMR171_POWER_STEPS - 20);
    txpr_held = false;
    /* 20. pwr-watts (power-path-review H2b): power in watts (here 0.30), the hidden step already 1, a key-up while the
     * hold is up: no HoldStart (nothing to lower), yet its own call gives step 1's 0.016 with the cap passed, never
     * the watts figure until the first keyed tick */
    ts.txrx_mode = TRX_MODE_RX;
    txpr_stepped = 0;
    txpr_held = true;
    hold_starts = 0;
    watts_pf = 0.30f;
    key_up(14300000u, 1);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && hold_starts == 0);
    CHECK(last_cap == 1 && NEAR(ts.tx_power_factor, 0.016f));
    /* 21. the same key-up with the PA cool: the watts figure */
    ts.txrx_mode = TRX_MODE_RX;
    txpr_held = false;
    key_up(14300000u, 1);
    CHECK(last_cap == 0 && NEAR(ts.tx_power_factor, 0.30f));
    watts_pf = -1.0f;

#ifdef BDRV_LEVEL_CAP
    /* 22. pwr-watts-2 (power-path-review H2 and L2), for the merge of #66 and #299: define BDRV_LEVEL_CAP there, with
     * #299's stubs (txpr_cap_level, its step cap's level; HoldStart(asked)). Power in watts (0.30 at 20 m), a level
     * cap passed to the tick (#299's derate, step c), every hidden step: the key-up's own call, the tick's set-again
     * (txpr_step_w on the first stepped tick) and a keyed raise to 25 each give the cap's factor (the stub's,
     * 0.016 * c): never the watts figure over it (H2), never the hidden step's under it (L2) */
    watts_pf = 0.30f;
    txpr_held = false;
    for (uint8_t c = 1; c < PMR171_POWER_STEPS; c++)
    {
        for (uint8_t st = 1; st <= PMR171_POWER_STEPS; st++)
        {
            const float cap_pf = 0.016f * c;
            ts.txrx_mode = TRX_MODE_RX;
            txpr_stepped = 0;
            txpr_cap_level = (uint8_t)(PMR171_POWER_STEPS - c);
            key_up(14300000u, st);
            CHECK(ts.tx_power_factor <= cap_pf + 1e-6f && NEAR(ts.tx_power_factor, cap_pf));
            txpr_stepped = 1;
            RadioManagement_SetPowerLevel(RadioManagement_GetBand(14300000u), (power_level_t)ts.power_level);
            CHECK(seen_max <= cap_pf + 1e-6f && NEAR(ts.tx_power_factor, cap_pf));
            RadioManagement_SetPowerLevel(RadioManagement_GetBand(14300000u), (power_level_t)0);
            CHECK(seen_max <= cap_pf + 1e-6f && NEAR(ts.tx_power_factor, cap_pf));
        }
    }
    txpr_cap_level = 0;
    txpr_stepped = 0;
    ts.txrx_mode = TRX_MODE_RX;
    watts_pf = -1.0f;
#endif

    /* 20. steps-30-fix-5 (Aram's review of 1dd5995b): FM at a kept step of 28 on A 2 drives at FM's top, step 25
     * (0.40 at 20 m), never step 28's 0.448; the kept step stays 28, the power marked modified. USB on A 2 keeps 28;
     * A 3 holds it at 25 in every mode */
    ts.dmod_mode = DEMOD_FM;
    key_up(14300000u, 28);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 28 && pmr171_step_now == 25 && ts.power_modified);
    CHECK(NEAR(ts.tx_power_factor, 0.40f));
    ts.dmod_mode = DEMOD_USB;
    key_up(14300000u, 28);
    CHECK(pmr171_step_now == 28 && !ts.power_modified && NEAR(ts.tx_power_factor, 0.448f));
    bd_variant = 3u;
    key_up(14300000u, 28);
    CHECK(pmr171_step_now == 25 && ts.power_modified && NEAR(ts.tx_power_factor, 0.40f));
    bd_variant = 2u;

    /* 21. #208's hot-PA hold at 30 steps: on A 2 at a kept step of 30, a key-up with the PA hot drives at the
     * hold's step 1 (0.016 at 20 m) in its own call, the user's 30 handed to txprotect; keyed at 30 with the PA
     * cool (0.48), the hold coming up puts the next call (CAT's same step 30) on step 1 at once, never above it */
    ts.txrx_mode = TRX_MODE_RX;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 30));   /* the user's step, unkeyed */
    txpr_held = true;
    hold_starts = 0;
    key_up(14300000u, 30);
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && pmr171_step_now == 1 && NEAR(ts.tx_power_factor, 0.016f));
    CHECK(hold_starts == 1 && hold_from == PMR171_POWER_STEPS - 30);
    txpr_held = false;
    key_up(14300000u, 30);
    CHECK(pmr171_step_now == 30 && NEAR(ts.tx_power_factor, 0.48f));
    txpr_held = true;
    seen_max = 0;
    RadioManagement_SetPowerLevel(&b20, (power_level_t)(PMR171_POWER_STEPS - 30));
    CHECK(ts.power_level == PMR171_POWER_STEPS - 1 && pmr171_step_now == 1);
    CHECK(NEAR(ts.tx_power_factor, 0.016f) && seen_max <= 0.0165f);
    txpr_held = false;

    (void)df; (void)mchf_pa; (void)pmr171_step_now; (void)Pmr171TxProtect_LevelHeld; (void)Pmr171TxProtect_HoldStart;
    printf("banddrive: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
