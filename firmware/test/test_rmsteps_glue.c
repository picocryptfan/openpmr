/* steps-30-fix-4 (#214 review point 4 and its test gaps): radio_management.c's power step functions, taken from
 * the source by the Makefile, run on the real txprotect and eepromcal rules: the top clamp of the link's and the
 * PA panel's setter, FM's hold on the drive path, and "H" at the board's top for its variant and mode. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "txprotect.h"
#include "eepromcal.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define PMR171_BOARD 1
#define PMR171_POWER_STEPS 30u
enum { DEMOD_USB = 1, DEMOD_AM = 3, DEMOD_FM = 5 };
typedef enum { PA_LEVEL_FULL = 0, PA_LEVEL_HIGH, PA_LEVEL_MEDIUM, PA_LEVEL_LOW, PA_LEVEL_MINIMAL,
               PA_LEVEL_TUNE_KEEP_CURRENT = 30 } power_level_t;
typedef struct { power_level_t id; int32_t mW; } power_level_desc_t;
typedef struct { const power_level_desc_t *levels; uint32_t count; } pa_power_levels_info_t;
typedef struct { int band_mode; } BandInfo;
typedef float float32_t;
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
static struct { uint8_t dmod_mode, power_level, txrx_mode, tune_power_level; int32_t power; bool power_modified; const BandInfo *band;
                float32_t tx_power_factor; } ts;
/* band-drive (#208's chain): the hot-PA hold and the keyed factor cap, never in force here (unkeyed, PA cool) */
static bool radioManagement_SwitchTxRx_running;
static float32_t pmr171_pf_cap = -1;
static int Pmr171TxProtect_LevelHeld(void) { return 0; }   /* pa-derate (#299): the held level, 0 none */
static void Pmr171TxProtect_HoldStart(uint8_t asked) { (void)asked; }
static const struct { int32_t max_am_power, reference_power; } mchf_pa = { 2000, 5000 };

static const power_level_desc_t mchf_levels[] = { { PA_LEVEL_FULL, 0 }, { PA_LEVEL_HIGH, 5000 }, { PA_LEVEL_MEDIUM, 2000 },
                                                  { PA_LEVEL_LOW, 1000 }, { PA_LEVEL_MINIMAL, 500 } };
static const pa_power_levels_info_t mchf_power_levelsInfo = { mchf_levels, 5 };
static power_level_desc_t step_levels[PMR171_POWER_STEPS];
static const pa_power_levels_info_t pmr171_step_levelsInfo = { step_levels, PMR171_POWER_STEPS };
static uint8_t pmr171_step_now;
/* pwr-watts (#66): SetPowerLevel's lower step asked for (the cap); no tune, no protection step, no AM hold here */
static uint8_t pmr171_cap_now;
static bool RadioManagement_Tuning(void) { return false; }
static bool Pmr171TxProtect_Stepped(void) { return false; }
static uint8_t Pmr171EepromCal_AmHoldStep(uint8_t am) { (void)am; return 0; }

/* the board: model, variant and power range, as the eepromcal glue reads them */
static int steps_on = 1;
static uint8_t model = EEPROMCAL_MODEL_PMR171, variant = 2, range = 0;
static const pa_power_levels_info_t *RadioManagement_PowerLevels(void) { return steps_on ? &pmr171_step_levelsInfo : &mchf_power_levelsInfo; }
static uint8_t Pmr171EepromCal_StepTop(int fm) { return eepromcal_step_top(model, variant, fm); }
static uint8_t Pmr171EepromCal_StepInEffect(uint8_t st, int fm) { return eepromcal_step_in_effect(st, model, range, variant, fm); }
static bool RadioManagement_SetBandPowerFactor(const BandInfo *b, int32_t p) { (void)b; (void)p; return false; }
static bool RadioManagement_UsesTxSidetone(void) { return false; }
static void Codec_TxSidetoneSetgain(uint8_t m) { (void)m; }

uint8_t RadioManagement_PowerStepSet(void);
bool RadioManagement_SetPowerStep(uint8_t step);
uint8_t RadioManagement_PowerStepTopIn(int fm);
uint8_t RadioManagement_PowerStepTop(void);
uint8_t RadioManagement_PowerStepShown(void);
uint8_t RadioManagement_PowerStep(void);
bool RadioManagement_PowerIsHigh(void);
bool RadioManagement_SetPowerLevel(const BandInfo *band, power_level_t power_level);

#include RMSTEPS

static void board(uint8_t a, uint8_t mode) { variant = a; ts.dmod_mode = mode; }

int main(void)
{
    static const BandInfo b40 = { 0 };
    ts.band = &b40;
    /* the setter's top clamp, run for real (test_setstate_glue stubs it) */
    board(2, DEMOD_USB);
    CHECK(RadioManagement_SetPowerStep(30) && RadioManagement_PowerStepSet() == 30 && pmr171_step_now == 30);
    CHECK(RadioManagement_SetPowerStep(40) && RadioManagement_PowerStepSet() == 30);
    CHECK(RadioManagement_SetPowerStep(0) && RadioManagement_PowerStepSet() == 1);
    board(1, DEMOD_USB);   /* a 25-top board: 26-30 hold at 25 */
    CHECK(RadioManagement_SetPowerStep(28) && RadioManagement_PowerStepSet() == 25 && pmr171_step_now == 25);
    board(2, DEMOD_FM);    /* FM's top is the stock's 25 on A 2 */
    CHECK(RadioManagement_SetPowerStep(28) && RadioManagement_PowerStepSet() == 25);

    /* FM's hold on the drive path: a step 28 kept from USB drives at 25 in FM, marked modified, shown as 25 */
    board(2, DEMOD_USB);
    CHECK(RadioManagement_SetPowerStep(28) && pmr171_step_now == 28 && !ts.power_modified);
    board(2, DEMOD_FM);
    RadioManagement_SetPowerLevel(&b40, (power_level_t)(PMR171_POWER_STEPS - 28u));   /* a channel's or a kept 28 */
    CHECK(RadioManagement_PowerStepSet() == 28 && pmr171_step_now == 25 && ts.power_modified);
    CHECK(RadioManagement_PowerStepShown() == 25 && RadioManagement_PowerStep() == 25);
    board(2, DEMOD_AM);    /* AM keeps UHSDR's limit as its step, 2 */
    RadioManagement_SetPowerLevel(&b40, (power_level_t)(PMR171_POWER_STEPS - 20u));
    CHECK(pmr171_step_now == 2 && ts.power_modified);

    /* "H": the board's top for its variant and mode (#214 review point 4) */
    board(2, DEMOD_USB);
    CHECK(RadioManagement_SetPowerStep(30) && RadioManagement_PowerIsHigh());
    CHECK(RadioManagement_SetPowerStep(25) && !RadioManagement_PowerIsHigh());
    board(2, DEMOD_FM);
    CHECK(RadioManagement_PowerIsHigh());                 /* 25 is FM's top */
    board(1, DEMOD_USB);
    CHECK(RadioManagement_PowerIsHigh());                 /* a 25-top board shows H at 25 */
    CHECK(RadioManagement_SetPowerStep(24) && !RadioManagement_PowerIsHigh());
    model = 0;                                            /* an own-risk radio saved as model 0: 25 */
    board(2, DEMOD_USB);
    CHECK(RadioManagement_SetPowerStep(30) && RadioManagement_PowerStepSet() == 25 && RadioManagement_PowerIsHigh());
    model = EEPROMCAL_MODEL_PMR171;
    steps_on = 0;                                         /* UHSDR's levels: PA_LEVEL_FULL as before */
    ts.power_level = PA_LEVEL_FULL;
    CHECK(RadioManagement_PowerStepTop() == 0 && RadioManagement_PowerIsHigh());
    ts.power_level = PA_LEVEL_HIGH;
    CHECK(!RadioManagement_PowerIsHigh());

    printf("rmsteps glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
