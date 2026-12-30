/* tuner-floor: the watts of the tuner's lowest step at a frequency, Pmr171EepromCal_PwrWFloor, and whether power in
 * watts runs there, Pmr171EepromCal_PwrWOn: cut out of the fork's pmr171_eepromcal_glue.c (WFLOOR_FNS) over the real
 * pwrtab, eepromcal, txprotect and txswitch. The points are made up: P (0.1 W) = 0.8 x step^2.
 * sweep-power-3: then the watts a key-up, a tune and an SWR sweep drive at, set under the tuner's lowest: the same
 * file's Pmr171EepromCal_TxFactor, radio_management.c's RadioManagement_SetPowerLevel (RMSTEPS) and the tuner glue's
 * floor, tune level and sweep step (TUNFNS), the points fitted to the owner's meter at the tuner's own steps.
 * watts-power: then the power as watts or a step, whichever was set last, through the same three files: built_in(). */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "txpolicy.h"
#include "wattstab.h"
#include "eepromcal.h"
#include "pwrtab.h"
#include "rfp_board.h"
#include "tuner.h"
#include "txprotect.h"
#include "txswitch.h"
#include "wattset.h"
#include "drivewin.h"
uint8_t chanui_power_from_step(uint8_t s);                          /* below, as chanui.c (watts-app) */
static uint8_t Pmr171EepromCal_StepInEffect(uint8_t st, int fm);
#include "cat_dispatch.h"
/* am-bench: AM's map is made after each change of the factor: counted, with the factor it was made for */
static int am_maps;
static float am_pf;
void Pmr171AmLin_Power(void);

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };   /* the names only: the glue compares them */
#define PMR171_BOARD 1
#define PMR171_POWER_STEPS 30u
typedef enum { PA_LEVEL_FULL = 0, PA_LEVEL_TUNE_KEEP_CURRENT = 30 } power_level_t;
typedef struct { power_level_t id; int32_t mW; } power_level_desc_t;
typedef struct { const power_level_desc_t *levels; uint32_t count; } pa_power_levels_info_t;
typedef struct { int band_mode; } BandInfo;
static const BandInfo band_any;
typedef float float32_t;
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
enum { TX_AUDIO_MIC, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ, TX_AUDIO_NUM };
enum { DigitalMode_None, DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK };
static struct { uint8_t digital_mode, alc_tx_postfilt_gain_var, tx_audio_source, tune, power_temp, dmod_mode, power_level, txrx_mode, tune_power_level; int32_t power; bool power_modified;
                const BandInfo *band;
                float32_t tx_power_factor; } ts;
static rfp_board_t pmr171_board;
static uint8_t sg_on, sg_step;     /* tune-wire: a tune by stages, and its step */
static _Bool sg_known(uint32_t hz) { (void)hz; return 0; }
static uint8_t pmr171_rfpath_model;
static uint16_t pmr171_pwr_w, pmr171_pwr_store;
static uint8_t pmr171_pwr_built;
static float volts;                         /* the supply read in receive (pmr171_meters_glue.c) */
static float Pmr171Meters_RxVolts(void) { return volts; }
static uint8_t steps_model(void) { return EEPROMCAL_MODEL_PMR171; }   /* tx-guards: HfFactor asks it */
static uint8_t pmr171_watt_w;
static uint16_t pmr171_pwrtab[32][PWRTAB_POINTS];
static uint16_t pmr171_pwrtab_mark;     /* fix-318-3 */
#define EEPROM_PMR171_PWRTAB 880u   /* ui_configuration.h */
static bool tuning;
static bool RadioManagement_Tuning(void) { return tuning; }

#define HZ_40 7165000u
#define HZ_20 14200000u
#define HZ_2M 145000000u
#define SLOT_40 3u
#define SLOT_20 5u
static int six20;   /* 6 m as it will be once measured: a slot with a table (20 m's), which 4 m shares and must not read */
static uint8_t six_slot(uint8_t slot, uint32_t hz) { return six20 && slot == SLOT_20 && hz >= 60000000u ? PWRTAB_SLOT_4M : pwrtab_watts_slot(slot, hz); }
#define pwrtab_watts_slot six_slot
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *other)
{
    if (six20 && hz >= 50000000u && hz < 80000000u) { if (other) *other = EEPROMCAL_NO_BAND; return SLOT_20; }
    return eepromcal_band_index_tx(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ITU2, hz, other);
}
static struct { int ok; uint8_t range; } pmr171_txcal = { 1, 0 };
static eepromcal_hfp_t pmr171_hfp;
static pwrtab_drive_t pmr171_pwr_last;
static uint16_t pmr171_pwr_last_set;
static uint16_t pwr_set_at(uint32_t hz);
int Pmr171EepromCal_PwrWOn(uint32_t hz);
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor);
uint16_t Pmr171EepromCal_PwrWTune(uint32_t hz, uint8_t step);
int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf);
uint8_t Pmr171Tuner_PowerFloor(void);
uint8_t Pmr171Tuner_TuneFloor(uint32_t hz);
static int own_tune = 1;   /* the tuner's own tune; 0 a sweep or the outside tuner's carrier (Pmr171Tuner_Tuning) */
static int sweeping;       /* sweep-fix: the SWR sweep's own carrier */
int Pmr171SwrSweep_Running(void);
int Pmr171SwrSweep_Running(void) { return sweeping; }
int Pmr171Tuner_Tuning(void);
int Pmr171Tuner_Tuning(void) { return own_tune; }
uint8_t RadioManagement_PowerStepSet(void);
static uint8_t pmr171_low_power;
int Pmr171EepromCal_PwrWBad(uint32_t hz);
const char *Pmr171EepromCal_PwrWNote(uint32_t hz);
uint8_t Pmr171EepromCal_PwrUnmeasuredStep(void);
int Pmr171EepromCal_PwrWBuilt(uint32_t hz);
int Pmr171EepromCal_PwrTableBad(uint32_t hz);
const char *Pmr171EepromCal_PwrWHoldRefused(uint16_t dw, char *buf, size_t n);
const char *Pmr171EepromCal_SetPwrW(uint16_t dw, char *buf, size_t n);
void Pmr171EepromCal_StepForm(void);
void Pmr171EepromCal_PwrStoreRead(void);
bool RadioManagement_SetPowerLevel(const BandInfo *band, power_level_t power_level);
uint8_t RadioManagement_PowerStep(void);
static struct { uint32_t tune_new; } df;
static uint32_t dial = HZ_40;
static uint32_t RadioManagement_GetTXDialFrequency(void) { return dial; }
static int32_t xit;                                     /* watts-about: R/X's XIT, 0 off (pmr171_uikeys_glue.c) */
static int32_t Pmr171UiKeys_XitHz(void) { return xit; }
int Pmr171EepromCal_WattsRead(uint32_t hz);
uint16_t Pmr171Tuner_ReadStep(uint32_t hz, uint8_t *step);
uint16_t Pmr171EepromCal_SendGives(uint32_t hz, uint16_t dw);
uint16_t Pmr171EepromCal_SendStart(uint32_t hz, uint16_t dw);
void Pmr171EepromCal_SendEnd(void);
uint16_t Pmr171EepromCal_OutGives(uint32_t hz, uint16_t dw, uint8_t *held_by);
int Pmr171EepromCal_OutStart(uint32_t hz, uint16_t dw);
void Pmr171EepromCal_OutEnd(void);
int Pmr171EepromCal_SendCut(uint32_t hz, uint16_t dw, uint8_t cap);
int Pmr171EepromCal_PwrRead(void);
static const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return &band_any; }
static int restores;
#ifdef PROT_FNS   /* test_pwrcap_glue.c: the TX protection's own hold, not stand-ins */
void Pmr171TxProtect_RestoreNow(void);
int Pmr171TxProtect_LevelTakes(uint8_t level);
#else
static void Pmr171TxProtect_RestoreNow(void) { restores++; }
#endif
static int takes = 1, will_n;
static uint8_t will_v;
#ifndef PROT_FNS
static int Pmr171TxProtect_LevelTakes(uint8_t level) { (void)level; return takes; }
#endif
#define PMR171_RK_POWER 0x04u
static void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v) { CHECK(what == PMR171_RK_POWER); will_n++; will_v = v; }
static uint8_t pmr171_pwr_pct;
uint8_t RadioManagement_PowerStepDrive(uint8_t set);
const char *Pmr171EepromCal_RemotePwrW(uint16_t dw);
void Pmr171UiKeys_PowerNote(void) { }
static uint8_t cap_now;                                 /* watts-screen: radio_management's, a protection's step while keyed */
uint8_t RadioManagement_PowerCap(void) { return cap_now; }
/* full-power: what holds the power, and the PA's degrees */
#include "oproto.h"
static int held_for = (int)TXPR_HIGH_TEMP;
static int16_t pa_c = 52;
static int Pmr171TxProtect_HeldFor(void) { return held_for; }
static bool Pmr171Meters_PaTempC(int16_t *c) { *c = pa_c; return pa_c != 0; }
uint8_t Pmr171EepromCal_HeldBy(uint32_t hz, int8_t *deg_c);
const char *Pmr171EepromCal_HeldWord(char *out, size_t n);
uint8_t Pmr171EepromCal_HeldStep(uint8_t step);
uint8_t pmr171_pwr_by;
wattset_show_t Pmr171EepromCal_PwrShow(uint32_t hz, uint16_t *dw, uint16_t *asked);
const char *Pmr171EepromCal_PwrText(char *out, size_t n);
int Pmr171EepromCal_ByWatts(uint32_t hz);
const char *Pmr171EepromCal_NoWatts(uint32_t hz);
uint16_t Pmr171EepromCal_PwrNext(int dir);
uint16_t Pmr171EepromCal_StepWatts(uint32_t hz, pwrtab_kind_t kind, uint8_t step);
uint8_t Pmr171EepromCal_ChanTurn(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, int delta, uint8_t *under);
const char *Pmr171EepromCal_ChanText(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, char *out, size_t n);
uint8_t Pmr171EepromCal_FreshW(uint16_t dw);
uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most);
uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under);
int Pmr171EepromCal_PctOn(void);
void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store);
void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own);
uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under);
int Pmr171EepromCal_FormLess(uint32_t hz, uint8_t level, uint16_t store);
/* narrow FM from the mic by the BK4819 (test_txc_glue has the real one): by_if as with a packet, a clip, USB, line in, wide FM */
static int by_if;
#include "vuwatts_stub.h"
static int Pmr171TxCarrier_FmByChip(uint32_t hz) { return ts.dmod_mode == DEMOD_FM && !by_if && hz >= 28000000u; }
static dwin_key_t win;                                  /* window-guard */
static uint8_t tones;                                   /* 1 FT8 and the like, 2 Olivia or SSTV, at 1500 Hz */
static uint8_t Pmr171PttStop_SteadyTones(uint16_t *a, uint16_t *b) { *a = 1500; *b = 1600; return tones; }
static float32_t pmr171_pf_cap;
static bool pmr171_tune_moves;                          /* tune-out-two */
void RadioManagement_TuneMove(const BandInfo* band, power_level_t power_level);
void RadioManagement_WindowDrive(uint32_t v10mv);
static uint8_t bias_pct;
static uint8_t Pmr171TxSwitch_BiasPct(uint32_t hz) { (void)hz; return bias_pct; }
uint8_t Pmr171EepromCal_WindowStep(uint8_t step);
float Pmr171EepromCal_WindowRead(uint32_t hz, uint8_t step, uint8_t cap, uint32_t v10mv, float now);
static int Pmr171TxProtect_LevelHeld(void);
static bool watts_refused;   /* the built-in table refuses any watts, never a step */
static int factor_or_not(const wattset_in_t *in, float *f, pwrtab_drive_t *d) { return watts_refused && in->set_dw != 0u ? 0 : wattset_tx_factor(in, f, d); }
#define wattset_tx_factor factor_or_not
#include WFLOOR_FNS
#undef wattset_tx_factor

/* radio_management.c's side: in steps, the hold and the step-down as the TX protection says */
static bool radioManagement_SwitchTxRx_running;
static struct { bool high_vswr_detected; } swrm;
#ifdef PROT_FNS
static txpr_step_t step;
static uint8_t level_cap;
#define held level_cap
static int stepped;   /* the harness's own tests only */
static int Pmr171TxCarrier_TuneKeyingUp(void) { return tuning; }
#include PROT_FNS
#else
static int held, stepped;
#endif
static float32_t pmr171_pf_cap = -1;                    /* RadioManagement_SetPowerLevel's */
#ifndef PROT_FNS
static int Pmr171TxProtect_LevelHeld(void) { return held; }
static bool Pmr171TxProtect_Stepped(void) { return stepped != 0; }
static void Pmr171TxProtect_HoldStart(uint8_t asked) { (void)asked; }
#endif
static const struct { int32_t max_am_power, reference_power; } mchf_pa = { 2000, 5000 };
static const pa_power_levels_info_t mchf_power_levelsInfo;
static power_level_desc_t step_levels[PMR171_POWER_STEPS];
static const pa_power_levels_info_t pmr171_step_levelsInfo = { step_levels, PMR171_POWER_STEPS };
static const pa_power_levels_info_t *RadioManagement_PowerLevels(void) { return &pmr171_step_levelsInfo; }
static uint8_t RadioManagement_PowerLevelMin(void) { return PMR171_POWER_STEPS - 1u; }
static uint8_t pmr171_step_now, pmr171_cap_now;
static uint8_t Pmr171EepromCal_StepTop(int fm) { return eepromcal_step_top(EEPROMCAL_MODEL_PMR171, pmr171_board.a, fm); }
uint8_t chanui_power_from_step(uint8_t s) { return s >= 25 ? 5 : s >= 6 ? 4 : s >= 2 ? 3 : 1; }   /* chanui.c's */
int Pmr171EepromCal_WattsHere(void);
uint8_t Pmr171EepromCal_ChanByte(uint16_t dw, uint8_t *level);
void Pmr171EepromCal_LinkDw(uint32_t hz, uint16_t *drive, uint16_t *top);
static uint8_t Pmr171EepromCal_StepInEffect(uint8_t st, int fm) { return eepromcal_step_in_effect(st, EEPROMCAL_MODEL_PMR171, pmr171_txcal.range, pmr171_board.a, fm); }
static bool refuse_ok;   /* the drive may be refused: none */
static bool RadioManagement_SetBandPowerFactor(const BandInfo *b, int32_t p)   /* its PMR-171 HF line */
{
    float pf = 0;
    (void)b; (void)p;
    const int r = Pmr171EepromCal_TxFactor(dial, pmr171_step_now, pmr171_cap_now, &pf);
    CHECK(r == 1 || refuse_ok);
#ifdef PROT_FNS
    if (pmr171_pf_cap >= 0 && pf > pmr171_pf_cap) pf = pmr171_pf_cap;   /* as RadioManagement_SetBandPowerFactor: no keyed rise */
#endif
    ts.tx_power_factor = r > 0 ? pf : 0;
    return true;
}
static bool RadioManagement_UsesTxSidetone(void) { return false; }
static void Codec_TxSidetoneSetgain(uint8_t m) { (void)m; }
uint8_t RadioManagement_PowerStepSet(void);
uint8_t RadioManagement_PowerStepUse(uint8_t set);
uint8_t RadioManagement_PowerStepDrive(uint8_t set);
uint8_t RadioManagement_PowerStep(void) { return RadioManagement_PowerStepUse(RadioManagement_PowerStepSet()); }
uint8_t RadioManagement_PowerStepTopIn(int fm);
uint8_t RadioManagement_PowerStepTop(void);
bool RadioManagement_SetPowerStep(uint8_t step);
bool RadioManagement_SetPowerLevel(const BandInfo *band, power_level_t power_level);
#include RMSTEPS

/* the tuner glue's side */
static struct { const tun_layout_t *lay; } tn;
static bool setup(void) { return tn.lay != NULL; }
static char over_text[40];
uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most);
uint8_t Pmr171Tuner_SweepStep(uint32_t lo, uint32_t hi);
uint8_t Pmr171Tuner_SweepMost(uint32_t lo, uint32_t hi, uint8_t top);
#include TUNFNS

#define SET_STEP 20u   /* the user's step, not used in watts on a measured band */
/* The factor in the last SetPowerLevel as a step (the drive goes with the step), and the watts the points give there:
 * the kind's drive ratio taken out (pwrtab.c: its watts are the table's at factor / ratio), as the points are FM's. */
static float drive_w(float *step)
{
    float f25 = 0;
    uint8_t other;
    const uint8_t slot = Pmr171EepromCal_TxBandIndex(dial, &other);
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, slot, 0, 25, &f25) == 1 && f25 > 0);
    *step = 25.0f * ts.tx_power_factor / f25;
    const float s = *step * 10000.0f / (float)m->drive_x10000[tx_kind()];
    const uint8_t b = tun_band(dial);
    return tn.lay->floor_dw[b] / 10.0f * s * s / (float)(tn.lay->floor_step[b] * tn.lay->floor_step[b]);
}
static float key_w(float *step)   /* a normal key-up */
{
    ts.txrx_mode = TRX_MODE_TX;
    RadioManagement_SetPowerLevel(&band_any, (power_level_t)(PMR171_POWER_STEPS - SET_STEP));
    const float w = drive_w(step);
    ts.txrx_mode = TRX_MODE_RX;
    ts.power_level = PMR171_POWER_STEPS - SET_STEP;
    return w;
}
static float tune_w(uint8_t level, float *step)   /* RadioManagement_Tune at level, or as the TX power */
{
    ts.tune_power_level = level;
    tuning = true;
    ts.txrx_mode = TRX_MODE_TX;
    RadioManagement_SetPowerLevel(&band_any, (power_level_t)(level == PA_LEVEL_TUNE_KEEP_CURRENT ? ts.power_level : level));
    const float w = drive_w(step);
    tuning = false;
    ts.txrx_mode = TRX_MODE_RX;
    ts.power_level = PMR171_POWER_STEPS - SET_STEP;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    return w;
}
#define NEAR(a, b) ((a) > (b) * 0.97f && (a) < (b) * 1.05f)   /* the figure is 0.1 W rounded up, the points whole 0.1 W */

static void under_floor(void)
{
    static const uint32_t hz[] = { 1900000u, 3700000u, 7165000u, 14200000u, 18100000u };
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    tn.lay = tun_layout(EEPROMCAL_MODEL_PMR171, 2);
    CHECK(tn.lay != NULL);
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_hfp.row_ok = pmr171_hfp.b_ok = 1u;
    pmr171_watt_w = 20;
    ts.dmod_mode = DEMOD_USB;
    ts.power_level = PMR171_POWER_STEPS - SET_STEP;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++) {
        uint8_t other;
        dial = hz[i];
        const uint8_t b = tun_band(dial), slot = Pmr171EepromCal_TxBandIndex(dial, &other), fl = tn.lay->floor_step[b],
                      ts0 = tun_tune_step(tn.lay, 2, 0, dial);   /* tune-range-2: the tune's own step, CW's */
        /* the table's watts at each. join-5 (M1): the tune's step is CW's and keyed in CW, whose drive is the whole step's:
         * over the table's figure at the step (FM's points) by the kind's ratio */
        const float kt = (float)m->drive_x10000[PWRTAB_K_TUNE] / 10000.0f,
                    fw = tn.lay->floor_dw[b] / 10.0f, tfw = fw * ts0 * ts0 / (float)(fl * fl) / (kt * kt);
        CHECK(fl > 1u && ts0 > 1u && pwrtab_row(m, slot) >= 0);
        pmr171_hfp.row[slot] = 100u;
        for (unsigned k = 0; k < PWRTAB_POINTS; k++)
            pmr171_pwrtab[pwrtab_row(m, slot)][k] =
                k < 5u ? pwrtab_pack(s[k], (uint16_t)(fw * 10.0f * s[k] * s[k] / (float)(fl * fl) + 0.5f)) : 0xFFFFu;
        {   /* review-wspr-send-2 L6: a beacon of 1 W with the user's own points isn't raised to the tuner's lowest */
            float bs;
            pmr171_low_power = 0;
            pmr171_pwr_w = 10;
            const uint16_t g = Pmr171EepromCal_SendStart(dial, 10);
            const float bw = key_w(&bs);
            CHECK(fw > 1.2f && g != 0u && g <= 10u && bw > 0.8f && bw < 1.1f);
            Pmr171EepromCal_SendEnd();
        }
        for (unsigned low = 0; low < 2u; low++) {
            float ks, ts_, ss, w;
            pmr171_low_power = (uint8_t)low;
            pmr171_pwr_w = 10;                                     /* 1 W, under the tuner's lowest on every band */
            const uint8_t cap = Pmr171Tuner_SweepStep(dial, dial);
            const float kw = key_w(&ks), tw = tune_w(level_for(dial), &ts_);
            own_tune = 0, sweeping = 1;
            const float sw = tune_w((uint8_t)(PMR171_POWER_STEPS - cap), &ss);
            own_tune = 1, sweeping = 0;
            /* sweep-fix: the tune's own step and its power at 1 W set, Low power on or off */
            CHECK(cap == ts0 && NEAR(sw, tfw) && ss > (float)cap - 0.01f && ss < (float)cap + 0.01f);
            printf("%8u Hz, set 1.0 W, Low power %s: key-up %.1f W, tune %.1f W, sweep to step %u %.1f W (drive as step %.1f, %.1f, %.1f)\n",
                   (unsigned)dial, low ? "on " : "off", (double)kw, (double)tw, cap, (double)sw, (double)ks, (double)ts_, (double)ss);
            if (low) {
                CHECK(kw < 1.1f);
                CHECK(NEAR(tw, tfw));                              /* watts-screen: the tuner's tune keeps its own power */
                CHECK(tune_w(PA_LEVEL_TUNE_KEEP_CURRENT, &w) < 1.1f);  /* TUNE as the TX power: the watts set */
            } else {
                CHECK(NEAR(kw, fw));                               /* a normal key-up is raised to the tuner's lowest */
                CHECK(ts_ < (float)ts0 + 0.01f && NEAR(tw, tfw));  /* the tuner's tune at CW's own step */
                CHECK(NEAR(tune_w(PA_LEVEL_TUNE_KEEP_CURRENT, &w), fw));   /* TUNE as the TX power */
            }
            /* join-5 (M1): the tune's drive is its step's own, whatever is set, on both power ranges */
            for (unsigned rg = 0; rg < 2u; rg++) {
                static const uint16_t sets[] = { 1, 10, 25, 42, 80, 200 };
                pmr171_txcal.range = (uint8_t)rg;
                if (tun_tune_step(tn.lay, 2, (uint8_t)rg, dial) > 1u) {
                    pmr171_pwr_w = 0;
                    (void)tune_w(level_for(dial), &w);
                    const float f = ts.tx_power_factor;
                    for (unsigned n = 0; n < sizeof sets / sizeof sets[0]; n++) {
                        pmr171_pwr_w = sets[n];
                        (void)tune_w(level_for(dial), &w);
                        if (ts.tx_power_factor != f) printf("%u Hz range %u, %u dW set: tune drive %.4f, the step's %.4f\n", (unsigned)dial, rg, sets[n], (double)ts.tx_power_factor, (double)f);
                        CHECK(ts.tx_power_factor == f);
                    }
                }
            }
            pmr171_txcal.range = 0;
            pmr171_pwr_w = 10;
            /* a tune's own step under the lowest is never raised past that step */
            CHECK(tune_w(PMR171_POWER_STEPS - 1u, &w) < 1.1f && w < 1.01f);
            /* nor a protection's: a hold at step 2, and the step-down after it, in a key-up and in a tune */
            held = (int)PMR171_POWER_STEPS - 2;
            stepped = 1;
            CHECK(key_w(&w) < 1.1f && w < 2.01f);
            CHECK(tune_w(level_for(dial), &w) < 1.1f && w < 2.01f);
            held = 0;
            CHECK(key_w(&w) < 1.1f);                               /* a protection's lower step keeps the set watts */
            CHECK(tune_w(PA_LEVEL_TUNE_KEEP_CURRENT, &w) < 1.1f);  /* in a TUNE as the TX power too */
            stepped = 0;
            CHECK(pmr171_pwr_w == 10u);                            /* the set figure is kept */
            /* over the lowest nothing is raised: 8 W runs at 8 W, and the tune at its own step whatever is set */
            pmr171_pwr_w = 80;
            CHECK(NEAR(key_w(&w), 8.0f));
            const float t8 = tune_w(level_for(dial), &w);
            CHECK(NEAR(t8, tfw) && w < (float)ts0 + 0.01f);
            /* the watt protection by this table, in CW, wins over the step: one watt under what the step gives */
            const uint8_t under = (uint8_t)(tfw > 2.0f ? tfw - 0.7f : 1.0f);
            /* join-6: and at half the table's own watts there, where the step is refused as a setting (floor_dw 0) */
            const uint8_t low = (uint8_t)(tfw * kt * kt > 2.0f ? tfw * kt * kt / 2.0f : 1.0f);
            for (unsigned n = 0; n < 4u; n++) {
                const uint8_t lim = n < 2u ? under : low;
                pmr171_watt_w = lim;
                pmr171_pwr_w = (n & 1u) ? 200 : 10;
                /* as low as 1 W the points' whole 0.1 W show: 1.016 W on 160 m (NEAR's bound) */
                CHECK(tune_w(level_for(dial), &w) < (float)lim * (n < 2u ? 1.01f : 1.05f) && w < (float)ts0 + 0.01f);
            }
            pmr171_watt_w = 20;
            pmr171_pwr_w = 80;
        }
    }
    /* a Watt protection under the tuner's lowest: no floor, the set 1 W stands everywhere, and no tune starts there */
    float w;
    dial = 7165000u;
    pmr171_low_power = 0;
    pmr171_pwr_w = 10;
    pmr171_watt_w = 3;   /* 40 m's tune step gives 4.0 W, the floor's 4.3 in FM */
    CHECK(Pmr171Tuner_PowerFloor() == 0u && tune_over(dial) != NULL);
    {   /* sweep-fix: the sweep takes the highest step at 3 W or less by the tables */
        const uint8_t st = Pmr171Tuner_SweepStep(dial, dial);
        CHECK(st > 4u && st < 12u && Pmr171EepromCal_SweepDw(dial, st) <= 30u && Pmr171EepromCal_SweepDw(dial, (uint8_t)(st + 1u)) > 30u);
        /* on power range 1, 29.0 to 30 MHz: the steps inside the stray-signal range are passed over, 28 MHz has none */
        const uint8_t was = pmr171_txcal.range, w_was = pmr171_watt_w;
        pmr171_txcal.range = 1u, pmr171_watt_w = 20u;
        CHECK(Pmr171EepromCal_SweepDw(29500000u, 12) == 0u && Pmr171EepromCal_SweepDw(29500000u, 10) != 0u && Pmr171EepromCal_SweepDw(28200000u, 12) != 0u);
        CHECK(Pmr171Tuner_SweepStep(28000000u, 29700000u) == 10u);
        /* sweep-low: past it by the meters, still under the range, at whichever end it is; at 28 MHz alone to the stock's step */
        const uint8_t mt = Pmr171Tuner_SweepMost(28000000u, 29500000u, 10);
        CHECK(mt < 12u && Pmr171Tuner_SweepMost(29500000u, 28000000u, 10) == mt && Pmr171EepromCal_SweepDw(29500000u, (uint8_t)(mt + 1u)) == 0u
              && Pmr171Tuner_SweepMost(28000000u, 28200000u, 10) == 25u);
        pmr171_txcal.range = was, pmr171_watt_w = w_was;
    }
    CHECK(key_w(&w) < 1.1f && tune_w(level_for(dial), &w) < 1.1f);
    /* another power range than the one the steps were read on: no floor for a key-up; the tuner's own tune keeps its
     * step's watts there too, as it does in steps (watts-screen: it followed the 1 W, too low to read) */
    pmr171_watt_w = 20;
    pmr171_txcal.range = 1;
    CHECK(Pmr171Tuner_PowerFloor() == 0u && key_w(&w) < 1.1f);
    {
        const float t1 = tune_w(level_for(dial), &w);
        pmr171_pwr_w = 0;
        const float ts1 = tune_w(level_for(dial), &w);   /* the same tune with a step set */
        CHECK(t1 > 1.1f && t1 <= ts1 * 1.001f && w <= (float)tun_tune_step(tn.lay, 2, 1, dial) + 0.01f);
        pmr171_pwr_w = 10;
    }
    pmr171_txcal.range = 0;
}

/* join-7 (M1a): a user's table whose watts at the tune's step go over the watt protection: the tune runs on the protection's
 * figure by that table, never over it and not on the power set, in watts and in steps, on both ranges, with a neighbour's
 * band beside it or not; under the protection it stays the step's */
static void tune_limit(void)
{
    static const uint32_t at[] = { 1900000u, 3700000u, 7165000u, 14200000u, 18100000u };
    static const uint8_t sh[2][5] = { { 5, 10, 15, 20, 25 }, { 3, 6, 9, 12, 15 } };   /* the second: a stronger radio, read to step 15 */
    static const uint16_t sets[] = { 0, 1, 10, 25, 42, 80, 200 };
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    const float k = (float)m->drive_x10000[PWRTAB_K_TUNE] / 10000.0f;
    const uint16_t was_w = pmr171_pwr_w;
    const uint8_t was_watt = pmr171_watt_w, was_low = pmr171_low_power;
    unsigned over = 0, refused = 0, under = 0;
    float worst = 0;
    pmr171_low_power = 0;
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        uint8_t other;
        dial = at[i];
        const uint8_t slot = Pmr171EepromCal_TxBandIndex(dial, &other);
        uint16_t *const row = pmr171_pwrtab[pwrtab_row(m, slot)];
        pmr171_hfp.row[slot] = 100u;
        for (unsigned rg = 0; rg < 2u; rg++) {
            pmr171_txcal.range = (uint8_t)rg;
            const uint8_t st = tun_tune_step(tn.lay, 2, (uint8_t)rg, dial);
            if (st <= 1u) continue;
            for (unsigned t = 0; t < 16u; t++) {     /* the table's own watts at its last point: 6 to 20 W */
                const uint8_t *const s = sh[t / 8u];
                const unsigned top = 60u + 20u * (t % 8u);
                const float sq = (float)(s[4] * s[4]);
                for (unsigned p = 0; p < PWRTAB_POINTS; p++)
                    row[p] = p < 5u ? pwrtab_pack(s[p], (uint16_t)((float)top * s[p] * s[p] / sq + 0.5f)) : 0xFFFFu;
                const float a = (float)top / 10.0f / sq, cw = a * st * st / (k * k);   /* W a step squared; the step's carrier in CW */
                for (uint8_t lim = 1; lim <= 20u; lim++) {
                    pmr171_watt_w = lim;
                    if (Pmr171Tuner_TuneFloor(dial) != st) continue;   /* the tuner's own figure refuses the tune */
                    /* the step's, the protection's, or the table's last point where the protection is over that */
                    const float least = cw < (float)lim * 0.97f ? cw : (float)lim * 10.0f < (float)top ? (float)lim : (float)top / 10.0f;
                    float first = 0, sw;
                    for (unsigned n = 0; n < sizeof sets / sizeof sets[0]; n++) {
                        float w;
                        pmr171_pwr_w = sets[n];
                        (void)tune_w(level_for(dial), &w);
                        const float is = a * w * w / (k * k);   /* the drive's watts by this table */
                        if (is / lim > worst) worst = is / lim;
                        if (!(is <= (float)lim * 1.03f && is >= least * 0.95f && w <= (float)st + 0.01f))
                            printf("%u Hz range %u top %u, %u W protection, %u dW set: %.2f W at %.2f, step %u\n", (unsigned)dial, rg, top, lim, sets[n], (double)is, (double)w, st);
                        CHECK(is <= (float)lim * 1.03f && w <= (float)st + 0.01f);   /* the points are whole 0.1 W */
                        CHECK(is >= least * 0.95f);
                        if (n == 0u) first = ts.tx_power_factor;
                        CHECK(ts.tx_power_factor == first);      /* whatever is set, steps too */
                    }
                    own_tune = 0; pmr171_low_power = 1; pmr171_pwr_w = 10;     /* a sweep's or an outside tuner's carrier on that step isn't raised */
                    (void)tune_w(PA_LEVEL_TUNE_KEEP_CURRENT, &sw);
                    const float one = ts.tx_power_factor;
                    (void)tune_w(level_for(dial), &sw);
                    /* window-guard: on 17 m that carrier is held at the window's edge where the figure set is inside, and the
                     * tuner's own on its step isn't */
                    const float now = ts.tx_power_factor;
                    const bool edge = rg == 1u && dial >= 18068000u && dial <= 18168000u && one > 0.0752f && one < 0.07523f
                                      && now * 1.053f > 0.0792f && now * 1.037f < 0.1089f;
                    CHECK(Pmr171EepromCal_PwrWTune(dial, st) != 0u || now == one || edge);   /* the step refused: the figure set */
                    own_tune = 1; pmr171_low_power = 0;
                    if (cw > (float)lim * 1.03f) over++, refused += Pmr171EepromCal_PwrWTune(dial, st) == 0u;
                    else under++;
                }
            }
        }
        for (unsigned p = 0; p < PWRTAB_POINTS; p++) row[p] = 0xFFFFu;
    }
    printf("tune under the watt protection: %u over by the table (%u refused as a setting), %u under it, at most %.3f of it\n", over, refused, under, (double)worst);
    CHECK(over > 50u && refused > 50u && under > 50u);
    pmr171_txcal.range = 0;
    pmr171_pwr_w = was_w; pmr171_watt_w = was_watt; pmr171_low_power = was_low;
}

/* fix-318-3: 10 m's points marked "measure again" (from before #318, FM on the direct path) are read by nothing: the drive
 * and the watts told are those of an empty row, a point measured since is read, and no other band changes */
static void remeasure(void)
{
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint32_t at[3] = { 28500000u, 14200000u, 3650000u };
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    const uint16_t was_w = pmr171_pwr_w;
    pmr171_watt_w = 20;
    for (unsigned i = 0; i < 3u; i++) {
        uint8_t other;
        float w, f[4];
        uint16_t dw[4];
        dial = at[i];
        const uint8_t slot = Pmr171EepromCal_TxBandIndex(dial, &other);
        uint16_t *const row = pmr171_pwrtab[pwrtab_row(m, slot)];
        CHECK((slot == PWRTAB_REMEASURE_SLOT) == (i == 0u) && (slot == PWRTAB_REMEASURE_80M) == (i == 2u));
        pmr171_hfp.row[slot] = 100u;
        pmr171_pwr_w = 80;
        for (unsigned c = 0; c < 4u; c++) {     /* full; full and marked; the last point measured since; empty */
            for (unsigned k = 0; k < PWRTAB_POINTS; k++) row[k] = c < 3u && k < 5u ? pwrtab_pack(s[k], (uint16_t)(6u * s[k])) : 0xFFFFu;
            pmr171_pwrtab_mark = (uint16_t)(PWRTAB_REMEASURE_DONE | PWRTAB_REMEASURE_DONE_80M | (c == 1u ? 0x1Fu : c == 2u ? 0x0Fu : 0u) << (i == 2u ? 6 : 0));
            (void)key_w(&w);
            f[c] = ts.tx_power_factor;
            dw[c] = Pmr171EepromCal_StepDw(dial, 25);
        }
        CHECK(dw[0] != 0u && dw[3] == 0u && f[0] != f[3]);
        CHECK(i != 1u ? dw[1] == 0u && f[1] == f[3] && dw[2] == dw[0] : dw[1] == dw[0] && f[1] == f[0] && f[2] == f[0]);
        for (unsigned k = 0; k < PWRTAB_POINTS; k++) row[k] = 0xFFFFu;
    }
    pmr171_pwrtab_mark = 0;
    pmr171_pwr_w = was_w;
}

/* ---- watts-power: watts or a step, whichever was set last ---- */
static const uint32_t bands[] = { 1900000u, 3700000u, 5360000u, 7165000u, 10120000u, 14200000u, 18100000u, 21200000u, 24900000u, 28500000u };
static const uint32_t others[] = { 6000000u, 12000000u, 16000000u, 27185000u, 50100000u };   /* between bands, and 6 m */
#define NB (sizeof bands / sizeof bands[0])
#define NO (sizeof others / sizeof others[0])
static char note[64];
static uint16_t blank[32][PWRTAB_POINTS];
static const char *set_w(uint16_t dw) { return Pmr171EepromCal_SetPwrW(dw, note, sizeof note); }
static bool can_w(uint16_t dw) { return !wattset_fm10_refused(Pmr171TxCarrier_FmByChip(dial), dial, dw); }

/* the key-up's own call, made before ts.txrx_mode turns TX */
static float key_up(void)
{
    radioManagement_SwitchTxRx_running = true;
    RadioManagement_SetPowerLevel(&band_any, (power_level_t)ts.power_level);
    radioManagement_SwitchTxRx_running = false;
    return ts.tx_power_factor;
}
/* RadioManagement_Tune's: the level swapped before the key-up, and back after it */
static float tune_up(uint8_t step, uint16_t *set)
{
    const uint8_t was = ts.power_level;
    ts.tune_power_level = ts.power_level = (uint8_t)(PMR171_POWER_STEPS - step);
    own_tune = 0;
    tuning = true;
    const float f = key_up();
    *set = pmr171_pwr_last_set;
    tuning = false;
    own_tune = 1;
    ts.power_level = was;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    return f;
}
/* batch 11's drive for the step and the cap the last SetPowerLevel worked out, with no watts set */
static float batch11_plain(void)
{
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(dial, &other);
    float f = -1;
    pwrtab_drive_t d;
    CHECK(pwrtab_tx_factor_held(EEPROMCAL_MODEL_PMR171, pmr171_board.a, &pmr171_hfp, pmr171_txcal.range,
                                (const uint16_t (*)[PWRTAB_POINTS])blank, bi, other, tx_kind(), 0u, pmr171_step_now, pmr171_cap_now,
                                PWRTAB_CURRENT_READ, &f, &d) == 1);
    return f;
}
/* window-guard: and on range 1's 17 and 12 m a steady carrier's stays out of the half-frequency window, by the rule
 * window_guard() below and test_drivewin.c check; everywhere else the older build's own, to the bit */
static float batch11(void) { return win_guard(dial, batch11_plain(), 0u); }

/* watts-screen: what KeyedDw says is what is keyed: the step's figure, set in watts, drives as the step does, and every
 * figure set is told as itself or, where the band can't give it, as a lower one that drives no more. Leaves watts set */
static void shown_is_keyed(void)
{
    static const uint16_t set[] = { 1, 5, 13, 50, 150, 200 };
    uint8_t most;
    volts = 12.3f;
    const float f = key_up();
    const uint16_t k = Pmr171EepromCal_KeyedDw(dial, &most);
    CHECK(k != 0u && most == 0u);
    if (Pmr171TxCarrier_FmByChip(dial)) CHECK(k == 150u);      /* batch-12: 10 m FM by the BK4819: no step's figure drives it */
    else if (k > 1u && k <= 200u && can_w((uint16_t)(k - 1u)))
        CHECK(set_w((uint16_t)(k - 1u)) == NULL && key_up() <= f);
    if (!Pmr171TxCarrier_FmByChip(dial) && k < 200u && can_w((uint16_t)(k + 1u))) {
        CHECK(set_w((uint16_t)(k + 1u)) == NULL && key_up() > 0);
        (void)Pmr171EepromCal_KeyedDw(dial, &most);
        CHECK(most || ts.tx_power_factor >= f);
    }
    for (unsigned n = 0; n < sizeof set / sizeof set[0]; n++) {
        if (!can_w(set[n])) continue;
        CHECK(set_w(set[n]) == NULL);
        const float s = key_up();
        const uint16_t d = Pmr171EepromCal_KeyedDw(dial, &most);
        CHECK(s > 0 && (most ? d != 0u && d < set[n] : d == set[n]));
        if (most && can_w(d))
            CHECK(set_w(d) == NULL && key_up() <= s && ts.tx_power_factor > s * 0.9f);
    }
}

static void steps_as_before(void)
{
    static const uint16_t before[] = { 0, 5, 200 };   /* the watts set before the step */
    for (unsigned i = 0; i < NB + NO; i++)
        for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
            for (uint8_t step = 1; step <= 30u; step++) {
                dial = i < NB ? bands[i] : others[i - NB];
                ts.dmod_mode = mode;
                pmr171_low_power = step & 1u;
                volts = step % 3u ? 12.2f : 0.0f;
                if (can_w(before[step % 3u]))
                    CHECK(set_w(before[step % 3u]) == NULL);
                CHECK(RadioManagement_SetPowerStep(step) && pmr171_pwr_w == 0u && pmr171_pwr_built == 0u && pmr171_pwr_store == 0u && pmr171_low_power == 1u);
                pmr171_low_power = step & 1u;              /* 0: as an older build stored it: its drive, to the bit */
                const float f = key_up();
                CHECK(f == batch11() && f > 0.0f && pmr171_pwr_last_set == 0u && pmr171_cap_now == 0u);
                held = 25; stepped = 1;                    /* a hot PA's hold at step 5 */
                const float h = key_up();
                CHECK(h == batch11() && pmr171_cap_now == 5u && h <= f);
                held = stepped = 0;
                ts.power_level = (uint8_t)(PMR171_POWER_STEPS - step);
                if (i < NB) shown_is_keyed();
            }
}

static void watts_by_table(void)
{
    static const uint16_t dws[] = { 1, 5, 10, 50, 100, 150, 200 };
    /* watts-app: a step gives its own power on the link, not the band's most; and WattsHere follows the calibration */
    unsigned told = 0;
    for (unsigned i = 0; i < NB; i++) {
        uint16_t w5 = 0, w20 = 0, most = 0;
        dial = bands[i];
        ts.dmod_mode = DEMOD_USB;
        volts = 13.0f;
        pmr171_low_power = 1;
        CHECK(RadioManagement_SetPowerStep(20));
        Pmr171EepromCal_LinkDw(dial, &w20, &most);
        CHECK(RadioManagement_SetPowerStep(5));
        Pmr171EepromCal_LinkDw(dial, &w5, &most);
        told += most != 0;
        CHECK(most == 0 ? w5 == 0 && w20 == 0 : w5 > 0 && w5 < w20 && w5 < most);
    }
    CHECK(told >= 8);
    const uint8_t range = pmr171_txcal.range;
    CHECK(Pmr171EepromCal_WattsHere());
    pmr171_txcal.range = 2;
    CHECK(!Pmr171EepromCal_WattsHere());
    uint16_t none = 9, no_top = 9;
    Pmr171EepromCal_LinkDw(bands[0], &none, &no_top);
    CHECK(none == 0 && no_top == 0);        /* no built-in table here: neither is told */
    pmr171_txcal.ok = 0;
    CHECK(Pmr171EepromCal_WattsHere());
    pmr171_txcal.ok = 1;
    CHECK(!Pmr171EepromCal_WattsHere());
    pmr171_txcal.range = range;
    CHECK(Pmr171EepromCal_WattsHere());
    for (unsigned i = 0; i < NB; i++)
        for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
            for (unsigned k = 0; k < sizeof dws / sizeof dws[0]; k++)
                for (unsigned v = 0; v < 3u; v++) {
                    uint8_t other;
                    uint16_t dummy;
                    dial = bands[i];
                    ts.dmod_mode = mode;
                    pmr171_low_power = v == 0u;     /* off or on: the figure set is what keys (question 152) */
                    volts = v == 0u ? 12.0f : v == 1u ? 13.0f : 0.0f;
                    CHECK(RadioManagement_SetPowerStep(25));
                    if (!can_w(dws[k]))
                        continue;
                    CHECK(set_w(dws[k]) == NULL && pmr171_pwr_w == dws[k] && pmr171_pwr_built == 1u);
                    const uint8_t bi = Pmr171EepromCal_TxBandIndex(dial, &other), under = RadioManagement_PowerStepSet();
                    CHECK(under == wattset_step_under(EEPROMCAL_MODEL_PMR171, 2, pmr171_txcal.range, &pmr171_hfp,
                                                      (const uint16_t (*)[PWRTAB_POINTS])pmr171_pwrtab, dws[k]));
                    const float f = key_up();
                    const wattstab_drive_t w = wattstab_drive((wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2, pmr171_txcal.range, bi },
                                                              tx_kind(), volts, dws[k] / 10.0f);
                    float want = -1;
                    CHECK(pwrtab_factor_at(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, bi, pmr171_txcal.range, w.pos, &want) && f == want);
                    CHECK(pmr171_pwr_last_set == dws[k] && pmr171_pwr_last.measured);
                    /* watts-app: what the link tells: what the watts set give, and the most 20 W set would */
                    const float top = wattstab_drive((wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2, pmr171_txcal.range, bi },
                                                     tx_kind(), volts, 20.0f).watts;
                    uint16_t use = 9, most = 9;
                    uint8_t at = 9;
                    Pmr171EepromCal_LinkDw(dial, &use, &most);
                    CHECK(use == Pmr171EepromCal_KeyedDw(dial, &at) && (at ? use < dws[k] : use == dws[k]));   /* the figure the radio's screen has, */
                    CHECK((float)use < w.watts * 10.0f + 1.0f && (float)use > w.watts * 10.0f - 1.0f);                                        /* and what the drive gives */
                    CHECK(most == (uint16_t)(top * 10.0f + 0.5f) && use <= most);
                    Pmr171EepromCal_LinkDw(145500000, &use, &most);
                    CHECK(use == 0 && most == 0);          /* V/UHF: not known */
                    uint8_t lv = 9;
                    const uint8_t cb = Pmr171EepromCal_ChanByte(dws[k], &lv);
                    CHECK(Pmr171EepromCal_WattsHere() && wattset_chan_dw(cb) == dws[k] && lv >= 1 && lv <= 4
                          && Pmr171EepromCal_ChanByte(201, &lv) == 0 && lv == 0 && Pmr171EepromCal_ChanByte(0, &lv) == 0);
                    CHECK(!Pmr171EepromCal_PwrWBad(dial) && !Pmr171EepromCal_PwrTableBad(dial) && Pmr171EepromCal_PwrWOn(dial));
                    /* a sweep and the carrier for an outside tuner go by a step never over the watts */
                    /* watts-fix: as the carrier they key, a tune's in CW, not as the mode in use drives */
                    const uint8_t st = keyup_step(dial, 25);
                    const float tp = wattstab_drive((wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2, pmr171_txcal.range, bi },
                                                    PWRTAB_K_TUNE, volts, dws[k] / 10.0f).pos;
                    ts.dmod_mode = DEMOD_CW;
                    CHECK(st >= 1u && pwrtab_factor_at(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, bi, pmr171_txcal.range, tp, &want)
                          && tune_up(st, &dummy) <= want * 1.0001f);
                    ts.dmod_mode = mode;
                    if (dws[k] >= 10u)
                        CHECK(st + 1.001f >= tp);          /* and not far under them */
                    /* a protection's lower step wins, with the watts still set */
                    held = 28; stepped = 1;
                    CHECK(key_up() <= f && pmr171_cap_now == 2u && pmr171_pwr_last.lower);
                    held = stepped = 0;
                    ts.power_level = (uint8_t)(PMR171_POWER_STEPS - under);
                    /* the store: read back the same; an older build reads 0 there, and its step never drives more */
                    const uint16_t store = pmr171_pwr_store;
                    CHECK(store > 500u && store <= 0x80C8u);
                    pmr171_pwr_w = 0u; pmr171_pwr_built = 0u;
                    const uint8_t low = pmr171_low_power, fl = Pmr171Tuner_PowerFloor();
                    pmr171_low_power = 1;
                    CHECK(key_up() <= f);                  /* Low power off, it raises that step to the tuner's lowest, as any */
                    pmr171_low_power = low;
                    CHECK(key_up() <= f || (fl > under && pmr171_step_now == fl));
                    Pmr171EepromCal_PwrStoreRead();
                    CHECK(pmr171_pwr_w == dws[k] && pmr171_pwr_built == 1u && key_up() == f);
                }
    pmr171_pwr_store = 80;                  /* an older build's 8 W: as before, by step on a band with no table of its own */
    Pmr171EepromCal_PwrStoreRead();
    CHECK(pmr171_pwr_w == 80u && pmr171_pwr_built == 0u && key_up() == batch11());
    pmr171_pwr_store = 0x7000;              /* no build's */
    Pmr171EepromCal_PwrStoreRead();
    CHECK(pmr171_pwr_w == 0u && pmr171_pwr_built == 0u);
}

/* a tune, the tuner, a sweep and the outside tuner's carrier, all on a step of their own: the same bits with watts set */
static void tunes_in_positions(void)
{
    for (unsigned i = 0; i < NB + NO; i++)
        for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
            for (uint8_t step = 1; step <= 25u; step++) {
                uint16_t s1, s2;
                dial = i < NB ? bands[i] : others[i - NB];
                ts.dmod_mode = mode;
                pmr171_low_power = step & 1u;
                volts = 12.3f;
                CHECK(RadioManagement_SetPowerStep(17));
                const float f = tune_up(step, &s1);
                const uint16_t dw = step % 2u ? 150 : 200;
                CHECK(set_w(dw) == NULL);
                const float g = tune_up(step, &s2);
                CHECK(f == g && s1 == 0u && s2 == 0u && g == ts.tx_power_factor);
                CHECK(pmr171_pwr_w == dw && pmr171_pwr_built == 1u);
            }
}

static void floors_and_refusals(void)
{
    uint8_t other;
    uint16_t dummy;
    /* Low power off: a step under the tuner's lowest is raised to it, as before; watts are not, nor is a sweep by them */
    pmr171_low_power = 0;
    volts = 0;
    ts.dmod_mode = DEMOD_CW;
    dial = HZ_20;
    CHECK(set_w(0) == NULL);
    pmr171_low_power = 0;
    const uint8_t fl = Pmr171Tuner_PowerFloor(), bi = Pmr171EepromCal_TxBandIndex(dial, &other);
    CHECK(fl > 1u && RadioManagement_SetPowerStep(3));
    pmr171_low_power = 0;                   /* as an older build stored it, not set since: its power as it was */
    float want = 0;
    CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, bi, pmr171_txcal.range, fl, &want) == 1);
    CHECK(key_up() == want);
    CHECK(set_w(10) == NULL && key_up() < want * 0.9f && Pmr171Tuner_PowerFloor() == 0u && keyup_step(dial, 25) < fl);
    CHECK(Pmr171EepromCal_PwrWFloor(dial, fl) > 10u);
    CHECK(set_w(1) == NULL && pmr171_pwr_w == 1u && key_up() > 0 && ts.tx_power_factor < want * 0.8f);
    const uint16_t fdw = Pmr171EepromCal_PwrWFloor(dial, fl);
    CHECK(set_w(fdw) == NULL);
    /* watts-screen: a power set here ends the floor, watts or a step, down to step 1 */
    pmr171_low_power = 0;
    CHECK(RadioManagement_SetPowerStep(3) && pmr171_low_power == 1u && Pmr171Tuner_PowerFloor() == 0u);
    CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, bi, pmr171_txcal.range, 3, &want) == 1 && key_up() == want);
    pmr171_low_power = 1;
    CHECK(set_w(10) == NULL);
    /* CB has neither table: the step beside the watts, never a refusal for watts under 1 W */
    dial = 27185000u;
    CHECK(set_w(5) == NULL && key_up() == batch11() && pmr171_pwr_last_set == 0u);
    CHECK(!Pmr171EepromCal_PwrWOn(dial) && Pmr171EepromCal_PwrWBad(dial) == 0 && Pmr171EepromCal_PwrTableBad(dial) == 0);
    dial = HZ_20;
    CHECK(set_w(10) == NULL);
    /* over the watt protection, or the hold: refused, nothing changed; a floor there is none */
    pmr171_watt_w = 5;
    const uint8_t lvl = ts.power_level;
    CHECK(set_w(51) != NULL && set_w(201) != NULL && pmr171_pwr_w == 10u && ts.power_level == lvl);
    CHECK(set_w(50) == NULL && Pmr171EepromCal_PwrWFloor(dial, 25) == 0u);
    pmr171_watt_w = 50;                     /* the 20 W hold */
    CHECK(set_w(201) != NULL && set_w(200) == NULL);
    pmr171_watt_w = 20;
    const float f200 = key_up();
    pmr171_watt_w = 5;                      /* the protection lowered after: the drive follows it */
    CHECK(key_up() < f200);
    pmr171_watt_w = 20;
    /* a tune under way on a step of its own: its end would put the old step back */
    tuning = true;
    ts.tune_power_level = 20;
    restores = 0;
    CHECK(set_w(10) != NULL && pmr171_pwr_w == 200u && restores == 0);
    CHECK(RadioManagement_SetPowerStep(3) && pmr171_pwr_w == 200u && pmr171_pwr_built == 1u);
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    CHECK(set_w(10) == NULL && pmr171_pwr_w == 10u && restores == 1);
    CHECK(pmr171_pwr_last_set == 10u);      /* TUNE as the TX power keys the watts */
    tuning = false;
    /* 0: steps again, at the step beside the watts */
    const uint8_t under = RadioManagement_PowerStepSet();
    CHECK(set_w(0) == NULL && pmr171_pwr_w == 0u && pmr171_pwr_built == 0u && RadioManagement_PowerStepSet() == under);

    /* FM on 10 m: under 15 W refused as a setting, and at the key-up when it was set elsewhere; a step, a tune: no */
    dial = 28500000u;
    ts.dmod_mode = DEMOD_FM;
    CHECK(set_w(149) != NULL && pmr171_pwr_w == 0u && set_w(150) == NULL && Pmr171EepromCal_PwrWBad(dial) == 0);
    dial = HZ_20;
    CHECK(set_w(149) == NULL && Pmr171EepromCal_PwrWBad(dial) == 0);
    dial = 28500000u;
    CHECK(Pmr171EepromCal_PwrWBad(dial) == 2);
    tuning = true; ts.tune_power_level = 20;
    CHECK(Pmr171EepromCal_PwrWBad(dial) == 0);
    tuning = false; ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    ts.dmod_mode = DEMOD_USB;
    CHECK(Pmr171EepromCal_PwrWBad(dial) == 0);
    ts.dmod_mode = DEMOD_FM;
    CHECK(RadioManagement_SetPowerStep(5) && Pmr171EepromCal_PwrWBad(dial) == 0);

    /* a band whose own table is filled keeps its rule: under 1 W refused, a table that falls refused */
    dial = HZ_40;
    ts.dmod_mode = DEMOD_CW;
    const int r = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), SLOT_40);
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    for (unsigned k = 0; k < 5u; k++) pmr171_pwrtab[r][k] = pwrtab_pack(s[k], (uint16_t)(20u * (k + 1u) * (k + 1u)));
    refuse_ok = true;
    CHECK(set_w(5) == NULL && ts.tx_power_factor == 0 && Pmr171EepromCal_PwrWBad(dial) == 1 && Pmr171EepromCal_PwrWBad(HZ_20) == 0);
    CHECK(set_w(80) == NULL && Pmr171EepromCal_PwrWBad(dial) == 0 && key_up() > 0 && Pmr171EepromCal_PwrTableBad(dial) == 0);
    const float own = tune_up(20, &dummy);
    CHECK(dummy == 80u && own <= key_up() && own > 0);                /* there a tune stays at the lower of the two, as before */
    pmr171_pwrtab[r][3] = pwrtab_pack(20, 10);
    CHECK(Pmr171EepromCal_PwrTableBad(dial) != 0 && Pmr171EepromCal_PwrTableBad(HZ_20) == 0);
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);

    /* the calibration not read: no table answers, the step is under the watts on both ranges, no key-up, and the
     * reason isn't the watts'; a power range the table hasn't: as an older build, 1 W at least, and by step */
    dial = HZ_20;
    const uint8_t range = pmr171_txcal.range;
    pmr171_txcal.ok = 0; pmr171_txcal.range = 0;
    float f = 1;
    CHECK(Pmr171EepromCal_TxFactor(dial, 5, 0, &f) == -1 && Pmr171EepromCal_PwrWFloor(dial, 10) == 0u);
    pmr171_pwr_store = 0x8005;
    Pmr171EepromCal_PwrStoreRead();
    CHECK(pmr171_pwr_w == 5u && Pmr171EepromCal_PwrWBad(dial) == 0);
    pmr171_txcal.ok = 1; pmr171_txcal.range = 2;
    CHECK(set_w(9) != NULL && set_w(50) == NULL && pmr171_pwr_built == 0u && pmr171_pwr_store == 50u);
    pmr171_txcal.range = range;
    pmr171_board.a = 1;                     /* a board variant with no readings */
    CHECK(set_w(9) != NULL && set_w(50) == NULL && pmr171_pwr_built == 0u);
    pmr171_board.a = 2;
    refuse_ok = false;
}

static void built_in(void)
{
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    memset(blank, 0xFF, sizeof blank);
    for (unsigned k = 0; k < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; k++)
        pmr171_hfp.row[k] = 100u;
    pmr171_watt_w = 20;
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    for (unsigned rg = 0; rg < 2u; rg++) {
        pmr171_txcal.range = (uint8_t)rg;
        int was = failures;
        steps_as_before();
        printf("range %u: steps %d", rg, failures - was); was = failures;
        watts_by_table();
        printf(", watts %d", failures - was); was = failures;
        tunes_in_positions();
        printf(", tunes %d", failures - was); was = failures;
        if (rg == 0u) floors_and_refusals();   /* the tuner's floor is known for range 0 */
        printf(", floors and refusals %d failed\n", failures - was);
    }
    pmr171_txcal.range = 0;
}

static uint16_t at(uint8_t mode, uint8_t watt, uint8_t floor)
{
    ts.dmod_mode = mode;
    pmr171_watt_w = watt;
    return Pmr171EepromCal_PwrWFloor(HZ_40, floor);
}

/* CAT 0x28's own case (pmr171_cat_glue.c) */
static uint8_t pmr171_pwr_range;
static int percent_to_level(int32_t p) { return (int)p; }
static void cat_power(int l) { (void)l; CHECK(!"UHSDR's levels"); }
#define Pmr171ChanUi_RemoteWill(what, v) ((void)(what), will_n++, will_v = (v))
static void cat_28(int32_t v)
{
    switch (CAT_POWER_LEVEL) {
#include CAT28
    default: break;
    }
}
static void percent(void)
{
    static const uint8_t at_v[] = { 0, 1, 4, 5, 50, 99, 100, 101, 200, 255 };
    dial = HZ_20; ts.dmod_mode = DEMOD_USB;
    for (pmr171_pwr_range = 0; pmr171_pwr_range < 2u; pmr171_pwr_range++)
        for (unsigned i = 0; i < sizeof at_v; i++) {
            const uint8_t v = at_v[i];
            CHECK(set_w(30) == NULL);
            pmr171_pwr_pct = 0; will_n = 0; cat_28(v);            /* off: the stock's step, batch 11's drive */
            CHECK(will_n == 1 && pmr171_pwr_store == 0u && RadioManagement_PowerStepSet() == cat_power_step(pmr171_pwr_range, v));
            CHECK(key_up() == batch11());
            pmr171_pwr_pct = 1; cat_28(v);
            const uint16_t dw = v == 0u ? 1u : v > 100u ? 200u : (uint16_t)(2u * v);
            CHECK(will_n == 2 && will_v == ts.power_level && pmr171_pwr_store == (WATTSET_BUILT | dw));
        }
    pmr171_watt_w = 5; CHECK(set_w(30) == NULL); cat_28(100); CHECK(pmr171_pwr_w == 30u); pmr171_watt_w = 20;   /* refused: it stays */
    pmr171_board.a = 9; will_n = 0; CHECK(!Pmr171EepromCal_PctOn()); pmr171_board.a = 2;
    pmr171_pwr_pct = 0; pmr171_pwr_range = 0;
}

/* watts-power-3: a channel's power, the VFO's own back, the computer's watts. to: batch 11's own code reads these
 * (test_pwr_b11.c): the store, the level, a channel's two bytes, and this build's drive for them */
/* kind 0: a power this build stored, an older one may not drive more; 1: a step, the same to the bit in batch 11; 2: a
 * power an older build stored, or its settings file's watts set here: this build may not drive more. 3: as 0, with no
 * channel: what the watts rest on changed after they were set (count-freeze). held: the cap's step */
static void to_old(FILE *to, int kind, uint8_t b, uint8_t e2, unsigned filled, uint16_t store, uint8_t cap, float f)
{
    if (to) fprintf(to, "%d %u %u %u %u %u %u %u %u %u %u %.9g\n", kind, pmr171_txcal.range, (unsigned)dial, ts.dmod_mode, store, ts.power_level,
                    b, e2, filled, pmr171_low_power, cap, (double)f);
}
/* 0 empty, 1 to 3 points that read ever higher, 4 the first with the bands' own rows changed: test_pwr_b11.c's table() too */
static void old_table(unsigned filled)
{
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint16_t ws[3][5] = { { 10, 45, 100, 160, 230 }, { 20, 80, 150, 200, 240 }, { 30, 100, 180, 220, 260 } };
    const uint16_t *w = ws[filled == 2u || filled == 3u ? filled - 1u : 0u];
    for (unsigned i = 0; i < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; i++) pmr171_hfp.row[i] = filled == 4u ? (i & 1u ? 70u : 130u) : 100u;
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    for (uint8_t b = 0; filled && b < EEPROMCAL_HFP_SLOTS; b++) {
        const int r = pwrtab_row(m, b);
        for (unsigned i = 0; r >= 0 && i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack(s[i], w[i]);
    }
}
static void steps_and_old_stores(FILE *to)
{
    static const uint16_t dw[] = { 10, 25, 50, 100, 200 };
    for (uint8_t range = 0; range < 2u; range++) for (unsigned i = 0; i < NB + NO; i++) for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
        for (uint8_t st = 1; st <= 30u; st++) {
            pmr171_txcal.range = range; dial = i < NB ? bands[i] : others[i - NB]; ts.dmod_mode = mode; volts = 0;
            for (uint8_t low = 0; low < 2u; low++) {
                CHECK(RadioManagement_SetPowerStep(st));
                pmr171_low_power = low;
                to_old(to, 1, st, 1, false, 0u, 0u, key_up());
                held = 25; stepped = 1; const float h = key_up(); held = stepped = 0;
                ts.power_level = (uint8_t)(PMR171_POWER_STEPS - st);
                to_old(to, 1, st, 1, false, 0u, 5u, h);
                for (unsigned t = 0; t < 2u; t++) {
                    const uint16_t d = dw[(st + i + low) % 5u];
                    old_table(t != 0u);
                    pmr171_pwr_store = d; Pmr171EepromCal_PwrStoreRead();      /* an update: the older build's store as it is */
                    ts.power_level = (uint8_t)(PMR171_POWER_STEPS - st);
                    to_old(to, 2, st, 1, t != 0u, d, 0u, key_up());
                    if (t != 0u && dial < 30000000u && can_w(d)) {             /* its settings file: the watts set, on the same table */
                        CHECK(set_w(d) == NULL);
                        const float g = key_up();
                        pmr171_low_power = low; ts.power_level = (uint8_t)(PMR171_POWER_STEPS - st);
                        to_old(to, 2, st, 1, true, d, 0u, g);
                    }
                    old_table(false); pmr171_pwr_store = 0; Pmr171EepromCal_PwrStoreRead(); pmr171_low_power = low;
                }
            }
        }
    pmr171_low_power = 1;
}
/* count-freeze: watts set, then what they rest on changed: the points saved, the 10 m ones marked to be measured again, the bands' rows, Watt
 * protection. The step a save keeps drives no more there than the watts do here now */
static void rests_on(FILE *to)
{
    static const uint16_t dws[] = { 10, 20, 30, 50, 70, 100, 150, 200 };
    unsigned lower = 0;
    for (uint8_t range = 0; range < 2u; range++) for (unsigned i = 0; i < NB; i++) for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
        for (unsigned k = 0; k < sizeof dws / sizeof dws[0]; k++) for (unsigned t = 1; t <= 6u; t++) {
            pmr171_txcal.range = range; dial = bands[i]; ts.dmod_mode = mode; volts = k & 1u ? 12.2f : 0.0f; pmr171_low_power = 1;
            old_table(0); pmr171_pwrtab_mark = 0; pmr171_watt_w = 20;
            if (!can_w(dws[k])) continue;
            CHECK(set_w(dws[k]) == NULL);
            const uint16_t store = pmr171_pwr_store;
            const uint8_t was = ts.power_level;
            CHECK(Pmr171EepromCal_StoreLevel(was, store) == was);           /* nothing changed: the step set beside them */
            const unsigned tab = t <= 4u ? t : t == 5u ? 1u : 0u;
            old_table(tab);
            if (t == 5u) pmr171_pwrtab_mark = (uint16_t)(PWRTAB_REMEASURE_DONE | 0x3Fu);
            if (t == 6u) pmr171_watt_w = 3;
            const uint8_t lv = Pmr171EepromCal_StoreLevel(was, store);
            CHECK(pmr171_pwr_store == store && ts.power_level == was);
            lower += lv > was;
            const float f = key_up();
            ts.power_level = lv;
            to_old(to, 3, 0, 1, tab, store, 0u, f);
            ts.power_level = was;
            const uint8_t mark = pmr171_pwrtab_mark;
            Pmr171EepromCal_PwrPointSaved(0, 0);                            /* the radio's own from then on, as after a restart */
            CHECK(ts.power_level == lv && pmr171_pwr_store == store && pmr171_pwrtab_mark == (t == 5u ? (0x8000u | mark) : 0u));
            if (t <= 5u) {                                                  /* the calibration not read: the points' drive isn't known */
                pmr171_txcal.ok = 0; CHECK(Pmr171EepromCal_StoreLevel(was, store) == PMR171_POWER_STEPS - 1u); pmr171_txcal.ok = 1;
                pmr171_hfp.b_ok = 0; CHECK(Pmr171EepromCal_StoreLevel(was, store) == PMR171_POWER_STEPS - 1u); pmr171_hfp.b_ok = 1;
            }
            pmr171_board.a = 9; CHECK(Pmr171EepromCal_StoreLevel(was, store) == PMR171_POWER_STEPS - 1u); pmr171_board.a = 2;   /* no table here */
            CHECK(Pmr171EepromCal_StoreLevel(3, 0) == 3 && Pmr171EepromCal_StoreLevel(3, 80) == 3);   /* a step, and an older version's watts: as they are */
        }
    CHECK(lower > 1000u);
    old_table(0); pmr171_pwrtab_mark = 0; pmr171_watt_w = 20; pmr171_txcal.range = 0;
}
/* count-freeze: TUNE at the watts in CW and FM on 17 and 12 m, whose drive windows hold it lower here: the older version's TUNE is the whole
 * drive of the step a save keeps, no more than this one's at any figure, by any table and at either supply */
static void tune_under(void)
{
    static const uint32_t hz[] = { 17900000u, 18100000u, 18200000u, 24800000u, 24900000u, 25200000u };
    pmr171_txcal.range = 1; pmr171_low_power = 1; pmr171_watt_w = 20;
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++) for (unsigned fm = 0; fm < 2u; fm++) for (unsigned tab = 0; tab < 5u; tab++)
        for (uint16_t dw = 10; dw <= 200u; dw++) {
            float fs = 0;
            dial = hz[i]; ts.dmod_mode = fm ? DEMOD_FM : DEMOD_CW; volts = dw & 1u ? 12.0f : 13.8f;
            old_table(tab);
            if (!can_w(dw)) continue;
            CHECK(set_w(dw) == NULL);
            const uint8_t lv = Pmr171EepromCal_StoreLevel(ts.power_level, pmr171_pwr_store);
            tuning = true;
            const float ft = key_up();
            tuning = false;
            CHECK(Pmr171EepromCal_HfFactor(dial, (uint8_t)(PMR171_POWER_STEPS - lv), &fs) > 0 && fs <= ft);
        }
    old_table(0); pmr171_txcal.range = 0;
}
static void forms(FILE *to)
{
    static const uint8_t lvl_step[6] = { 0, 1, 1, 2, 6, 25 };    /* chanui_power_step's */
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_watt_w = 20; pmr171_txcal.ok = 1; pmr171_low_power = 1;
    held = stepped = 0; refuse_ok = false; ts.txrx_mode = TRX_MODE_RX; takes = 1;
    ts.band = &band_any;
    for (uint8_t range = 0; range < 2u; range++)
        for (unsigned i = 0; i < NB + NO; i++)
            for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
                for (unsigned k = 0; k < WATTSET_CHAN_N; k++) {
                    const uint8_t b = (uint8_t)(WATTSET_CHAN_BIT | k), st = (uint8_t)(k % 30u + 1u);
                    const uint16_t dw = wattset_chan_dw(b);
                    uint8_t u = 0;
                    pmr171_txcal.range = range; dial = i < NB ? bands[i] : others[i - NB]; ts.dmod_mode = mode;
                    volts = k & 1u ? 12.2f : 0.0f;
                    if (!can_w(50)) CHECK(set_w(150) == NULL); else CHECK(set_w(50) == NULL);
                    const uint16_t own = pmr171_pwr_store;
                    const uint8_t lvl = ts.power_level;
                    const float fown = key_up();
                    Pmr171EepromCal_PutChan(b, 3, own);
                    const float f = key_up();
                    CHECK(pmr171_pwr_store == (WATTSET_BUILT | dw) && Pmr171EepromCal_ChanWatts(&u) == b && u >= 1u);
                    CHECK(u <= PMR171_POWER_STEPS - ts.power_level);      /* under them on both ranges */
                    pmr171_txcal.range ^= 1u; Pmr171EepromCal_PutChan(b, 3, own);
                    CHECK(u <= PMR171_POWER_STEPS - ts.power_level);
                    pmr171_txcal.range ^= 1u; Pmr171EepromCal_PutChan(b, 3, own);
                    {
                        uint8_t e2 = 1;
                        for (uint8_t p = 1; p <= 5u; p++) if (lvl_step[p] <= u && lvl_step[p] > lvl_step[e2]) e2 = p;
                        to_old(to, 0, b, e2, false, pmr171_pwr_store, 0u, f);
                    }
                    if (can_w(dw)) CHECK(set_w(dw) == NULL && key_up() == f);
                    Pmr171EepromCal_PutChan(0, st, own);                  /* a step's: as the step set there */
                    const float fs = key_up();
                    CHECK(pmr171_pwr_store == 0u && RadioManagement_PowerStepSet() == st && fs == batch11());
                    Pmr171EepromCal_PutChan(0, st, 80u);                  /* an older build's watts go on over it */
                    CHECK(pmr171_pwr_store == 80u && pmr171_pwr_w == 80u && RadioManagement_PowerStepSet() == st);
                    Pmr171EepromCal_PutForm(lvl, own);
                    CHECK(pmr171_pwr_store == own && ts.power_level == lvl && key_up() == fown);
                }
    steps_and_old_stores(to);
    rests_on(to);
    tune_under();
    dial = HZ_20; ts.dmod_mode = DEMOD_USB; pmr171_txcal.range = 0; volts = 0;
    CHECK(set_w(20) == NULL);
    const uint16_t w2 = pmr171_pwr_store;
    const uint8_t l2 = ts.power_level;
    CHECK(set_w(100) == NULL);                                            /* a keyed move: the lower drive, watts or a step */
    CHECK(Pmr171EepromCal_FormLess(dial, l2, w2) == 1 && pmr171_pwr_w == 100u && pmr171_pwr_built == 1u);
    CHECK(Pmr171EepromCal_FormLess(dial, ts.power_level, pmr171_pwr_store) == 0);
    CHECK(Pmr171EepromCal_FormLess(dial, 0, 0) == 0 && Pmr171EepromCal_FormLess(dial, PMR171_POWER_STEPS - 1u, 0) == 1);
    CHECK(Pmr171EepromCal_FormLess(dial, ts.power_level, 0) == 1);        /* the step beside them, alone: under them */
    CHECK(RadioManagement_SetPowerStep(25) && Pmr171EepromCal_FormLess(dial, l2, w2) == 1);
    CHECK(Pmr171EepromCal_FormLess(dial, 4, 0) == 0 && Pmr171EepromCal_FormLess(dial, 6, 0) == 1);   /* both steps: the level */
    will_n = 0; pmr171_watt_w = 5;                                        /* the computer's: refused, no scan ends */
    CHECK(Pmr171EepromCal_RemotePwrW(60) != NULL && will_n == 0 && pmr171_pwr_w == 0u);
    CHECK(Pmr171EepromCal_RemotePwrW(50) == NULL && will_n == 1 && will_v == ts.power_level && pmr171_pwr_store == (WATTSET_BUILT | 50u));
    pmr171_watt_w = 20;
    ts.txrx_mode = TRX_MODE_TX; takes = 0;                                /* a hot PA's hold: its end would undo it */
    CHECK(set_w(20) != NULL && pmr171_pwr_w == 50u && Pmr171EepromCal_RemotePwrW(20) != NULL && will_n == 1);
    takes = 1; CHECK(set_w(20) == NULL && pmr171_pwr_w == 20u);
    ts.txrx_mode = TRX_MODE_RX; takes = 0; CHECK(set_w(30) == NULL); takes = 1;
    CHECK(!Pmr171EepromCal_PctOn()); pmr171_pwr_pct = 1; CHECK(Pmr171EepromCal_PctOn());
    pmr171_board.a = 9; CHECK(!Pmr171EepromCal_PctOn());                  /* no built-in table: the stock's step */
    pmr171_board.a = 2; pmr171_pwr_pct = 0;
}

/* ---- watts-screen: what the screens show, the knob's stops, a channel's editor ---- */
static int same(const char *a, const char *b) { return a != NULL && b != NULL && strcmp(a, b) == 0; }

/* batch-12: FM on 10 m has two paths, and only the one that carries the key-up says what power it makes */
static void fm_paths(void)
{
    char t[20];
    uint16_t dw, asked, drive, top, keep[PWRTAB_POINTS];
    uint8_t under;
    pmr171_pwr_by = 0; cap_now = 0; pmr171_watt_w = 20; pmr171_low_power = 1; volts = 0; tuning = 0; dial = 28500000u;
    for (uint8_t range = 0; range < 2u; range++)
    {
        pmr171_txcal.range = range; by_if = 0; ts.dmod_mode = DEMOD_CW;
        CHECK(set_w(50) == NULL);
        const float cw5 = key_up();
        /* 5 W set, then FM: the voice's key-up is refused and every screen says so; a packet's goes out by the table, FM's
         * carrier at 0.875 of the factor where CW's is at 1, so both have the same drive */
        ts.dmod_mode = DEMOD_FM;
        CHECK(Pmr171EepromCal_PwrWBad(dial) == 2 && Pmr171EepromCal_PwrShow(dial, &dw, &asked) == WATTSET_SHOW_STEP && dw == 0u);
        CHECK(Pmr171EepromCal_PwrText(t, sizeof t) == NULL);
        by_if = 1;
        CHECK(Pmr171EepromCal_PwrWBad(dial) == 0 && same(Pmr171EepromCal_PwrText(t, sizeof t), range ? "5W" : "about 5W"));
        CHECK(tx_kind() == PWRTAB_K_FM && 0.875f * key_up() - cw5 < 0.001f * cw5 && cw5 - 0.875f * key_up() < 0.001f * cw5);
        CHECK(set_w(20) == NULL && 0.875f * key_up() < 0.9f * cw5);     /* set there too, and the drive follows */
        /* the knob's stops by the path, and a channel's by its own */
        CHECK(set_w(150) == NULL && Pmr171EepromCal_PwrNext(-1) == 120u && Pmr171EepromCal_PwrNext(-9) < 120u);
        CHECK(wattset_chan_dw(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_FM, 0, wattset_chan_byte(150), 0, -1, &under)) == 120u);
        CHECK(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_FM, 1, wattset_chan_byte(150), 0, -1, &under) == 0u);
        CHECK(set_w(20) == NULL);
        /* back at the mic with 2 W: refused, never 15 W for the packet's 2 */
        by_if = 0;
        CHECK(Pmr171EepromCal_PwrWBad(dial) == 2 && same(set_w(20), WATTSET_FM10_NOTE) && set_w(150) == NULL && Pmr171EepromCal_PwrWBad(dial) == 0);
        /* steps: what each path gives, on the screen, in the link's STATE and in a channel */
        CHECK(RadioManagement_SetPowerStep(1));
        CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "~15W"));
        Pmr171EepromCal_LinkDw(dial, &drive, &top);
        CHECK(drive == 150u && top >= 150u);
        CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, 1, 0, 1, t, sizeof t), "~15W"));
        CHECK(set_w(150) == NULL);
        CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, 1, wattset_chan_byte(50), 0, t, sizeof t), "5W, no TX"));
        CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, 0, wattset_chan_byte(50), 0, t, sizeof t), range ? "5W" : "about 5W"));
        by_if = 1;
        CHECK(RadioManagement_SetPowerStep(1));
        const uint16_t one = Pmr171EepromCal_StepWatts(dial, PWRTAB_K_FM, 1);
        Pmr171EepromCal_LinkDw(dial, &drive, &top);
        CHECK(one != 0u && one < 20u && drive == one && Pmr171EepromCal_PwrShow(dial, &dw, &asked) == WATTSET_SHOW_ABOUT && dw == one);
        /* a band whose most is under 15 W by the table (the user's own points, 12 W): the BK4819's is never told under 15 */
        static const uint16_t uw[PWRTAB_POINTS] = { 10, 30, 60, 90, 120 };
        const int r = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), Pmr171EepromCal_TxBandIndex(dial, NULL));
        CHECK(r >= 0);
        memcpy(keep, pmr171_pwrtab[r], sizeof keep);
        for (unsigned i = 0; i < PWRTAB_POINTS; i++) pmr171_pwrtab[r][i] = pwrtab_pack((uint8_t)(5u + 5u * i), uw[i]);
        for (by_if = 0; by_if < 2; by_if++)
        {
            uint8_t most;
            CHECK(set_w(200) == NULL);
            Pmr171EepromCal_LinkDw(dial, &drive, &top);
            CHECK(by_if ? top < 150u : top == 150u);
            dw = Pmr171EepromCal_KeyedDw(dial, &most);
            CHECK(most == 1u && (by_if ? dw < 150u : dw == 150u));
            CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, !by_if, wattset_chan_byte(200), 0, t, sizeof t), by_if ? "12W MAX" : "about 15W MAX"));
        }
        memcpy(pmr171_pwrtab[r], keep, sizeof keep);
    }
    by_if = 0; pmr171_txcal.range = 0; ts.dmod_mode = DEMOD_CW;
}

/* batch-12: 4 m keys by 6 m's drive row and takes nothing from its table, whoever asks: 6 m given 20 m's here */
static void four_metres(void)
{
    const uint32_t six = 50100000u, four = 70200000u;
    const int r = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), SLOT_20);
    static const uint16_t uw[PWRTAB_POINTS] = { 20, 80, 180, 320, 500 };
    uint16_t keep[PWRTAB_POINTS], set;
    pwrtab_drive_t d;
    float f = 0, step = 0;
    six20 = 1; ts.dmod_mode = DEMOD_CW; volts = 0;
    CHECK(Pmr171EepromCal_NoWatts(six) == NULL && same(Pmr171EepromCal_NoWatts(four), "not measured"));     /* wset_in */
    CHECK(Pmr171EepromCal_PwrWNote(six) == NULL && Pmr171EepromCal_PwrWNote(four) != NULL);
    memcpy(keep, pmr171_pwrtab[r], sizeof keep);
    for (unsigned i = 0; i < PWRTAB_POINTS; i++) pmr171_pwrtab[r][i] = pwrtab_pack((uint8_t)(5u + 5u * i), uw[i]);   /* the user's own points */
    CHECK(Pmr171EepromCal_StepDw(six, 10) != 0u && Pmr171EepromCal_StepDw(four, 10) == 0u);
    CHECK(floor_dw(EEPROMCAL_MODEL_PMR171, SLOT_20, PWRTAB_K_CW, 10, six) != 0u && floor_dw(EEPROMCAL_MODEL_PMR171, SLOT_20, PWRTAB_K_CW, 10, four) == 0u);
    dial = 14200000u; CHECK(set_w(50) == NULL);
    pmr171_pwr_built = 0;       /* watts an older build set: they run on the user's points alone */
    CHECK(pwr_set_at(six) == 50u && pwr_set_at(four) == 0u);
    CHECK(tx_factor(six, 10, 0, &f, &d, &set) == 1 && set == 50u);
    CHECK(tx_factor(four, 10, 0, &f, &d, &set) == 1 && set == 0u);
    pmr171_pwr_w = 0u; CHECK(tx_factor(four, 10, 0, &step, &d, &set) == 1 && f == step); pmr171_pwr_w = 50u;
    dial = six; CHECK(Pmr171EepromCal_PwrUnmeasuredStep() == 0u);
    dial = four; CHECK(Pmr171EepromCal_PwrUnmeasuredStep() != 0u);
    memcpy(pmr171_pwrtab[r], keep, sizeof keep);
    pmr171_pwr_built = 1; six20 = 0; dial = 14200000u;
}

static void screens(void)
{
    static const uint8_t modes[] = { DEMOD_USB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI, DEMOD_FM };   /* the last FM by the IF path */
    static const pwrtab_kind_t kinds[] = { PWRTAB_K_SSB, PWRTAB_K_CW, PWRTAB_K_AM, PWRTAB_K_FM, PWRTAB_K_DIGI, PWRTAB_K_FM };
    char t[20], c[20], b[48];
    uint16_t dw, asked;
    uint8_t most, under;
    pmr171_pwr_by = 0; cap_now = 0; pmr171_watt_w = 20; pmr171_low_power = 1; volts = 0;
    for (uint8_t range = 0; range < 2u; range++)
        for (unsigned i = 0; i < sizeof bands / sizeof bands[0]; i++)
            for (unsigned m = 0; m < 6u; m++)
            {
                by_if = m == 5u;
                pmr171_txcal.range = range; dial = bands[i]; ts.dmod_mode = modes[m];
                /* watts-join: range 0 was read on 160, 80, 40, 20 and 17 m; the others say "about" */
                const uint32_t mhz = dial / 1000000u;
                const int fm10 = modes[m] == DEMOD_FM && dial >= 28000000u && !by_if;    /* by the BK4819: "about", 15 W at any step */
                const int rd = !fm10 && (range == 1u || mhz < 5u || mhz == 7u || mhz == 14u || mhz == 18u);
                CHECK(Pmr171EepromCal_ByWatts(dial) && Pmr171EepromCal_NoWatts(dial) == NULL);
                /* a step: "~", what KeyedDw says of it; by steps, no watts for a step */
                CHECK(RadioManagement_SetPowerStep(10) && Pmr171EepromCal_PwrShow(dial, &dw, &asked) == WATTSET_SHOW_ABOUT
                      && dw == Pmr171EepromCal_KeyedDw(dial, &most) && dw == (fm10 ? 150u : Pmr171EepromCal_StepWatts(dial, kinds[m], 10)) && asked == 0u);
                CHECK(Pmr171EepromCal_PwrText(t, sizeof t) != NULL && t[0] == '~');
                CHECK(same(Pmr171EepromCal_ChanText(dial, kinds[m], Pmr171TxCarrier_FmByChip(dial), 0, 10, c, sizeof c), t));   /* a channel at that step reads the same */
                pmr171_pwr_by = 1;
                CHECK(Pmr171EepromCal_PwrText(t, sizeof t) == NULL && !Pmr171EepromCal_ByWatts(dial)
                      && Pmr171EepromCal_ChanTurn(dial, kinds[m], Pmr171TxCarrier_FmByChip(dial), 0, 10, 1, &under) == 0xFFu);
                pmr171_pwr_by = 0;
                /* the knob: down from the step is less drive, up is more; then every stop to each end */
                for (int dir = -1; dir <= 1; dir += 2)
                {
                    CHECK(RadioManagement_SetPowerStep(10));
                    float was = key_up();
                    unsigned n = 0;
                    uint16_t to;
                    while ((to = Pmr171EepromCal_PwrNext(dir)) != 0u && n++ < 20u)
                    {
                        CHECK(!wattset_stray(dial, to));
                        if (fm10 && to < WATTSET_FM10_MIN_DW) { CHECK(dir < 0 && set_w(to) != NULL); break; }
                        CHECK(set_w(to) == NULL && pmr171_pwr_w == to);
                        const float f = key_up();
                        CHECK(dir < 0 ? f <= was : f >= was);
                        if (n == 1u) CHECK(dir < 0 ? f < was : f > was);
                        was = f;
                        const wattset_show_t k = Pmr171EepromCal_PwrShow(dial, &dw, &asked);
                        const uint16_t kd = Pmr171EepromCal_KeyedDw(dial, &most);
                        CHECK(dw == kd && asked == 0u && k == (rd ? most ? WATTSET_SHOW_MOST : WATTSET_SHOW_SET : most ? WATTSET_SHOW_MOST_NEAR : WATTSET_SHOW_SET_NEAR) && (most ? dw < to : dw == to));
                        const uint8_t byte = Pmr171EepromCal_ChanWatts(&under);
                        CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), Pmr171EepromCal_ChanText(dial, kinds[m], Pmr171TxCarrier_FmByChip(dial), byte, 0, c, sizeof c)));
                    }
                    CHECK(dir > 0 ? n == 0u || to == 0u : to == 0u || fm10);
                    CHECK(n < 20u);
                }
                /* a jump of many is the last stop, and the POWER key's top */
                CHECK(set_w(150) == NULL && Pmr171EepromCal_PwrNext(99) == 200u);
                /* held by a protection: the lower figure, with the one asked for beside it */
                cap_now = 3;
                const uint16_t held = Pmr171EepromCal_StepWatts(dial, kinds[m], 3);
                (void)Pmr171EepromCal_KeyedDw(dial, &most);
                if (fm10) {     /* a protection can't hold the BK4819 under its 15 W either */
                    CHECK(set_w(200) == NULL);
                    const uint16_t kd = Pmr171EepromCal_KeyedDw(dial, &most);
                    CHECK(kd >= 150u && held < 150u);
                    (void)Pmr171EepromCal_PwrShow(dial, &dw, &asked);
                    CHECK(dw == 150u && asked == (kd > 150u ? kd : 0u));
                    int8_t deg;
                    uint16_t drive, top;
                    CHECK(Pmr171EepromCal_HeldBy(dial, &deg) == OPROTO_HELD_NO && deg == 0);     /* nothing is lowered: no word */
                    Pmr171EepromCal_LinkDw(dial, &drive, &top);
                    CHECK(drive == kd);
                }
                else CHECK(held != 0u && Pmr171EepromCal_PwrShow(dial, &dw, &asked) == (rd ? WATTSET_SHOW_SET : WATTSET_SHOW_SET_NEAR) && dw == held
                      && asked == Pmr171EepromCal_KeyedDw(dial, &most) && Pmr171EepromCal_PwrText(t, sizeof t) != NULL && strchr(t, '(') != NULL);
                cap_now = 0;
                /* a channel's editor: every stop once and "as VFO", both ways; the step beside it never drives more */
                for (int dir = -1; dir <= 1; dir += 2)
                {
                    uint8_t w = 0; unsigned n = 0; uint16_t last = dir > 0 ? 0u : 999u;
                    do {
                        w = Pmr171EepromCal_ChanTurn(dial, kinds[m], Pmr171TxCarrier_FmByChip(dial), w, 0, dir, &under);
                        if (w == 0u) break;
                        const uint16_t d = wattset_chan_dw(w);
                        CHECK(d != 0u && (dir > 0 ? d > last : d < last) && !wattset_stray(dial, d) && !(fm10 && d < 150u));
                        last = d;
                        CHECK(under != 0u && Pmr171EepromCal_StepWatts(dial, kinds[m], under) <= d + 1u);
                    } while (++n < 20u);
                    CHECK(n == (fm10 ? 2u : dial == 18100000u ? 11u : 17u));
                }
                const uint8_t one = Pmr171EepromCal_ChanTurn(dial, kinds[m], Pmr171TxCarrier_FmByChip(dial), 0, 10, -1, &under);   /* from a step, down is less */
                CHECK(fm10 ? one == 0u : wattset_chan_dw(one) < Pmr171EepromCal_StepWatts(dial, kinds[m], 10));
            }
    pmr171_txcal.range = 0; ts.dmod_mode = DEMOD_CW; by_if = 0;
    fm_paths();
    four_metres();
    /* the Watt protection caps the knob and the editor */
    dial = HZ_20; pmr171_watt_w = 5;
    CHECK(set_w(40) == NULL && Pmr171EepromCal_PwrNext(1) == 50u && Pmr171EepromCal_PwrNext(9) == 50u);
    CHECK(wattset_chan_dw(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_CW, Pmr171TxCarrier_FmByChip(dial), 0, 0, -1, &under)) == 50u);
    pmr171_watt_w = 20;
    /* no watts there: why, and in steps */
    dial = 145500000u; CHECK(same(Pmr171EepromCal_NoWatts(dial), "not measured") && !Pmr171EepromCal_ByWatts(dial) && Pmr171EepromCal_PwrNext(1) == 0u);
    CHECK(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_FM, Pmr171TxCarrier_FmByChip(dial), 0, 5, 1, &under) == 0xFFu && Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, Pmr171TxCarrier_FmByChip(dial), 0, 5, c, sizeof c) == NULL);
    dial = HZ_20; pmr171_board.a = 9; CHECK(same(Pmr171EepromCal_NoWatts(dial), "not measured"));
    pmr171_board.a = 2; pmr171_txcal.ok = 0; CHECK(same(Pmr171EepromCal_NoWatts(dial), "calibration not read")); pmr171_txcal.ok = 1;
    /* a band on the user's own table: stops from 1 W, down still less */
    dial = 7165000u;
    const int r = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), SLOT_40);
    uint16_t keep[PWRTAB_POINTS];
    memcpy(keep, pmr171_pwrtab[r], sizeof keep);
    static const uint16_t uw[5] = { 20, 80, 180, 320, 500 };
    for (unsigned i = 0; i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack((uint8_t)(5u + 5u * i), uw[i]);
    CHECK(set_w(20) == NULL && Pmr171EepromCal_PwrNext(-1) == 15u && Pmr171EepromCal_PwrNext(-9) == 10u && Pmr171EepromCal_PwrNext(1) == 30u);
    CHECK(set_w(30) == NULL && same(Pmr171EepromCal_PwrText(t, sizeof t), "3W"));
    memcpy(pmr171_pwrtab[r], keep, sizeof keep);
    /* watts-join: the same on 30 m, whose built-in row wasn't read on range 0: the user's own readings are no guess, but
     * outside the band they are the nearest band's, as anywhere */
    uint8_t beside;
    dial = 10120000u;
    CHECK(set_w(50) == NULL && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    const int r30 = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), Pmr171EepromCal_TxBandIndex(dial, &beside));
    CHECK(r30 >= 0 && r30 != r);
    memcpy(keep, pmr171_pwrtab[r30], sizeof keep);
    for (unsigned i = 0; i < 5u; i++) pmr171_pwrtab[r30][i] = pwrtab_pack((uint8_t)(5u + 5u * i), uw[i]);
    CHECK(Pmr171EepromCal_WattsRead(dial) == 1 && same(Pmr171EepromCal_PwrText(t, sizeof t), "5W"));
    CHECK(Pmr171EepromCal_WattsRead(10150001u) == 0);
    pmr171_txcal.ok = 0; CHECK(Pmr171EepromCal_WattsRead(dial) == 0); pmr171_txcal.ok = 1;
    memcpy(pmr171_pwrtab[r30], keep, sizeof keep);
    CHECK(Pmr171EepromCal_WattsRead(dial) == 0);
    /* a new store: 5 W, with the step under it */
    CHECK(RadioManagement_SetPowerStep(5));
    pmr171_low_power = 0;
    under = Pmr171EepromCal_FreshW(50);
    CHECK(under != 0u && pmr171_pwr_store == (WATTSET_BUILT | 50u) && pmr171_pwr_w == 50u && pmr171_pwr_built && pmr171_low_power == 1u);
    CHECK(RadioManagement_SetPowerStep(5));
    pmr171_board.a = 9; CHECK(Pmr171EepromCal_FreshW(50) == 0u && pmr171_pwr_store == 0u); pmr171_board.a = 2;
    CHECK(Pmr171EepromCal_SetPwrW(50, b, sizeof b) == NULL);
}

/* watts-about: radio_management.c's own TX dial, split and all */
enum { VFO_A, VFO_B };
static bool split_on, on_b;
static struct { struct { uint32_t dial_value; } band[1]; } vfo[2];
static bool is_splitmode(void) { return split_on; }
static bool is_vfo_b(void) { return on_b; }
#include TXDIAL

/* "5W" inside a measured band, "about 5W" outside: the words alone, never the drive or the figure kept */
static void measured_bands(void)
{
    static const struct { uint32_t lo, hi; } e[] = {
        { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 5330500u, 5406500u }, { 7000000u, 7300000u }, { 10100000u, 10150000u },
        { 14000000u, 14350000u }, { 18068000u, 18168000u }, { 21000000u, 21450000u }, { 24890000u, 24990000u }, { 28000000u, 29700000u } };
    char t[20], c[20];
    uint16_t dw, asked;
    uint8_t most, under;
    pmr171_pwr_by = 0; cap_now = 0; pmr171_watt_w = 20; volts = 0; xit = 0; ts.dmod_mode = DEMOD_USB; ts.txrx_mode = TRX_MODE_RX;
    pmr171_board.a = 2;
    for (uint8_t range = 0; range < 2u; range++)
        for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++)
            for (unsigned k = 0; k < 4u; k++)
            {
                /* watts-join: range 0 was read on 160, 80, 40, 20 and 17 m */
                const int in = (k == 1u || k == 2u) && (range == 1u || i == 0u || i == 1u || i == 3u || i == 5u || i == 6u);
                pmr171_txcal.range = range;
                dial = k == 0u ? e[i].lo - 1u : k == 1u ? e[i].lo : k == 2u ? e[i].hi : e[i].hi + 1u;
                CHECK(set_w(50) == NULL && Pmr171EepromCal_WattsRead(dial) == in && Pmr171EepromCal_PwrRead() == in);
                if (Pmr171EepromCal_NoWatts(dial) != NULL) { CHECK(k == 0u && i == 9u); continue; }   /* 27.9 MHz: a slot with no table */
                CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), in ? "5W" : "about 5W"));
                const uint8_t byte = Pmr171EepromCal_ChanWatts(&under);
                CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_SSB, Pmr171TxCarrier_FmByChip(dial), byte, 0, c, sizeof c), t));
                CHECK(pmr171_pwr_w == 50u && Pmr171EepromCal_KeyedDw(dial, &most) == 50u && !most);   /* CAT's figure */
                cap_now = 3;                                       /* held by a protection */
                CHECK(Pmr171EepromCal_PwrShow(dial, &dw, &asked) == (in ? WATTSET_SHOW_SET : WATTSET_SHOW_SET_NEAR) && asked == 50u);
                cap_now = 0;
                CHECK(RadioManagement_SetPowerStep(10) && Pmr171EepromCal_PwrText(t, sizeof t) != NULL && t[0] == '~');   /* a step says about already */
                /* the VFO in steps: a channel's own watts read the same as with watts set */
                CHECK(Pmr171EepromCal_WattsRead(dial) == in);
                CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_SSB, Pmr171TxCarrier_FmByChip(dial), byte, 0, c, sizeof c), in ? "5W" : "about 5W"));
            }
    /* the drive: a just-outside dial on the band's own row drives as just inside it, the words apart */
    pmr171_txcal.range = 1;
    dial = 14350000u; CHECK(set_w(50) == NULL); const float in20 = key_up();
    dial = 14350001u; const float out20 = key_up();
    CHECK(in20 > 0.0f && out20 > 0.0f && out20 <= in20);
    /* the band's most */
    dial = 14350001u; CHECK(set_w(200) == NULL && Pmr171EepromCal_PwrShow(dial, &dw, &asked) == WATTSET_SHOW_MOST_NEAR);
    CHECK(Pmr171EepromCal_PwrText(t, sizeof t) != NULL && !strncmp(t, "about ", 6) && strstr(t, "W MAX") != NULL);
    CHECK(set_w(50) == NULL);
    /* XIT over an edge, each way; keyed, the dial has it already */
    dial = 14349000u; xit = 1000; CHECK(Pmr171EepromCal_PwrRead() == 1);
    xit = 1010; CHECK(Pmr171EepromCal_PwrRead() == 0 && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    dial = 14350010u; ts.txrx_mode = TRX_MODE_TX; CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    xit = -1010; dial = 14350000u; CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "5W"));
    dial = 14000000u; CHECK(Pmr171EepromCal_PwrRead() == 1); ts.txrx_mode = TRX_MODE_RX; CHECK(Pmr171EepromCal_PwrRead() == 0);
    dial = 14351000u; CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "5W"));
    xit = 0; CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    /* split: the other VFO's dial, on either side */
    split_on = true; df.tune_new = vfo[VFO_A].band[0].dial_value = 14200000u; vfo[VFO_B].band[0].dial_value = 14351000u;
    dial = split_dial(); CHECK(dial == 14351000u && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    on_b = true; df.tune_new = 14351000u; dial = split_dial(); CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "5W"));
    split_on = false; dial = split_dial(); CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 5W"));
    on_b = false;
    /* another board's variant has no measured band */
    dial = HZ_20; pmr171_board.a = 9; CHECK(Pmr171EepromCal_WattsRead(dial) == 0); pmr171_board.a = 2;
    CHECK(Pmr171EepromCal_WattsRead(dial) == 1);
}

/* watts-screen's four rules that no test held */
static void four_rules(void)
{
    char t[20], b[48];
    uint8_t most, under;
    pmr171_txcal.range = 0; ts.dmod_mode = DEMOD_CW; cap_now = 0; pmr171_watt_w = 20;
    /* the figure set, then Watt protection turned down: what the screens show is what a key-up is asked for */
    dial = HZ_20; CHECK(set_w(100) == NULL && Pmr171EepromCal_KeyedDw(dial, &most) == 100u);
    pmr171_watt_w = 5; CHECK(Pmr171EepromCal_KeyedDw(dial, &most) == 50u && !most && same(Pmr171EepromCal_PwrText(t, sizeof t), "5W"));
    const float at5 = key_up();
    pmr171_watt_w = 20; CHECK(set_w(50) == NULL && at5 == key_up());
    /* the computer's own I and Q in FM: a carrier at the step's whole drive, where the modulator's is 0.875 of 1.037 */
    ts.dmod_mode = DEMOD_FM; CHECK(set_w(50) == NULL);
    const float fm = key_up();
    for (uint8_t a = 0; a < TX_AUDIO_NUM; a++) {
        ts.tx_audio_source = a;
        const float want = a == TX_AUDIO_DIGIQ ? fm * 0.875f / 1.037f : fm, got = key_up();
        CHECK(fm > 0.0f && got - want < 0.015f * fm && want - got < 0.015f * fm);
    }
    ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_DIGIQ; CHECK(tx_kind() == PWRTAB_K_SSB);
    ts.tx_audio_source = TX_AUDIO_MIC; ts.dmod_mode = DEMOD_CW;
    /* 4 m keys by 6 m's drive row, and takes none of its watts: a dial apart from its slot runs on steps, wherever the slot
     * has a table (20 m's here, as 6 m's has none yet), the user's own points included */
    static const struct { uint8_t slot; uint32_t hz; uint8_t apart; } four[] = { { 10, 50313000u, 0 }, { 10, 70000000u, 1 }, { 10, 70500000u, 1 }, { 14, 70200000u, 0 }, { 5, 14200000u, 0 } };
    for (unsigned i = 0; i < sizeof four / sizeof *four; i++) CHECK(wset_in(EEPROMCAL_MODEL_PMR171, four[i].slot, EEPROMCAL_NO_BAND, PWRTAB_K_CW, four[i].hz).apart == four[i].apart);
    wattset_in_t on20 = wset_in(EEPROMCAL_MODEL_PMR171, Pmr171EepromCal_TxBandIndex(HZ_20, NULL), EEPROMCAL_NO_BAND, PWRTAB_K_CW, HZ_20);
    CHECK(wattset_on_table(&on20) && !wattset_on_step(&on20));
    on20.apart = 1; CHECK(!wattset_on_table(&on20) && wattset_on_step(&on20));
    /* only refused stops left: the knob gets the first, so the reason can be shown */
    dial = 28500000u; ts.dmod_mode = DEMOD_FM; CHECK(set_w(150) == NULL && Pmr171EepromCal_PwrNext(-1) == 120u && Pmr171EepromCal_PwrNext(-9) == 120u);
    CHECK(same(Pmr171EepromCal_SetPwrW(120, b, sizeof b), WATTSET_FM10_NOTE) && pmr171_pwr_w == 150u);
    ts.dmod_mode = DEMOD_CW;
    /* the user's own table: nothing under 1 W, on the knob from watts or a low step, and in a channel's editor */
    dial = 7165000u;
    const int r = pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), SLOT_40);
    uint16_t keep[PWRTAB_POINTS];
    memcpy(keep, pmr171_pwrtab[r], sizeof keep);
    static const uint16_t uw[5] = { 20, 80, 180, 320, 500 };
    for (unsigned i = 0; i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack((uint8_t)(5u + 5u * i), uw[i]);
    CHECK(set_w(10) == NULL && Pmr171EepromCal_PwrNext(-1) == 0u);
    wattset_in_t own = wset_in(EEPROMCAL_MODEL_PMR171, SLOT_40, EEPROMCAL_NO_BAND, PWRTAB_K_CW, dial);
    CHECK(!wattset_on_step(&own));
    own.apart = 1; CHECK(wattset_on_step(&own));       /* nor the user's own points, on a dial apart from the slot */
    CHECK(RadioManagement_SetPowerStep(1) && Pmr171EepromCal_PwrNext(1) >= 10u && Pmr171EepromCal_PwrNext(-1) == 0u);
    CHECK(RadioManagement_SetPowerStep(8) && Pmr171EepromCal_PwrNext(-9) == 10u);
    CHECK(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_CW, Pmr171TxCarrier_FmByChip(dial), wattset_chan_byte(10), 0, -1, &under) == 0u);
    CHECK(wattset_chan_dw(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_CW, Pmr171TxCarrier_FmByChip(dial), 0, 0, 1, &under)) == 10u);
    memcpy(pmr171_pwrtab[r], keep, sizeof keep);
    CHECK(set_w(10) == NULL && Pmr171EepromCal_PwrNext(-1) == 7u);     /* the built-in table goes on down */
    CHECK(wattset_chan_dw(Pmr171EepromCal_ChanTurn(dial, PWRTAB_K_CW, Pmr171TxCarrier_FmByChip(dial), wattset_chan_byte(10), 0, -1, &under)) == 7u);
}

void Pmr171AmLin_Power(void) { am_maps++; am_pf = (float)ts.tx_power_factor; }
/* tx-guards: the table's watts at the drive in effect, -1 where they aren't known */
static void carrier_w(void)
{
    static uint16_t keep[32][PWRTAB_POINTS];
    const uint8_t ok = pmr171_txcal.ok, range = pmr171_txcal.range;
    const float v = volts, pf0 = ts.tx_power_factor;
    const int mode = ts.dmod_mode;
    memcpy(keep, pmr171_pwrtab, sizeof keep);
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    pmr171_txcal.ok = 1; pmr171_txcal.range = 1; volts = 12.0f; ts.dmod_mode = DEMOD_CW;
    static const uint32_t hz[10] = { 1850000u, 3650000u, 5357000u, 7100000u, 10120000u, 14200000u, 18120000u, 21200000u, 24940000u, 28500000u };
    float low = 99.0f;
    for (unsigned b = 0; b < 10u; b++) {
        float f25 = 0;
        if (Pmr171EepromCal_HfFactor(hz[b], 25u, &f25) <= 0 || !(f25 > 0)) continue;
        ts.tx_power_factor = f25 * 10.0f / 25.0f;
        const float w = Pmr171EepromCal_CarrierW(hz[b]);
        ts.tx_power_factor *= 0.5f;             /* held down by a protection: the drive in effect counts */
        CHECK(w > 0.0f && Pmr171EepromCal_CarrierW(hz[b]) < w * 0.5f);
        if (w < low) low = w;
    }
    printf("carrier: position 10 gives at least %.2f W, range 1 at 12.0 V\n", (double)low);
    float f25 = 0;
    CHECK(low < 99.0f && Pmr171EepromCal_HfFactor(hz[3], 25u, &f25) > 0);
    ts.tx_power_factor = f25;
    CHECK(Pmr171EepromCal_CarrierW(hz[3]) > 5.0f);
    volts = 11.4f; CHECK(Pmr171EepromCal_CarrierW(hz[3]) < 0.0f);       /* a low supply */
    volts = 0.0f;  CHECK(Pmr171EepromCal_CarrierW(hz[3]) < 0.0f);       /* or one not read */
    volts = 12.0f;
    pmr171_txcal.range = 2; CHECK(Pmr171EepromCal_CarrierW(hz[3]) < 0.0f);   /* a range with no table */
    pmr171_txcal.range = 1;
    pmr171_txcal.ok = 0; CHECK(Pmr171EepromCal_CarrierW(hz[3]) < 0.0f);      /* the calibration not loaded */
    pmr171_txcal.ok = 1;
    CHECK(Pmr171EepromCal_CarrierW(145000000u) < 0.0f && Pmr171EepromCal_CarrierW(52000000u) < 0.0f && Pmr171EepromCal_CarrierW(70200000u) < 0.0f);   /* no table: 2 m, 6 m, 4 m */
    pmr171_pwrtab[pwrtab_row(pwrtab_model(EEPROMCAL_MODEL_PMR171, 2), SLOT_40)][0] = pwrtab_pack(5, 20);
    CHECK(Pmr171EepromCal_CarrierW(hz[3]) < 0.0f && Pmr171EepromCal_CarrierW(hz[1]) > 0.0f);   /* the user's own, on its band */
    memcpy(pmr171_pwrtab, keep, sizeof keep);
    pmr171_txcal.ok = ok; pmr171_txcal.range = range; volts = v; ts.tx_power_factor = pf0; ts.dmod_mode = mode;
}

/* ---- window-guard: 17 and 12 m, steady carriers out of the half-frequency windows (wattset/drivewin.h) ---- */
#define HZ_17 18100000u
#define HZ_12 24940000u
#define HZ_10 29600000u                                 /* ten-window: 10 m's row is from over 29.0 MHz */
static int same_f(float a, float b) { return memcmp(&a, &b, sizeof a) == 0; }
/* the factor a step has with no guard, in the mode now */
static float plain(uint32_t hz, uint8_t st)
{
    pwrtab_drive_t d;
    uint16_t set;
    float f = -1;
    return tx_factor(hz, st, 0, &f, &d, &set) == 1 ? f : -1;
}
static float key_f(uint32_t hz, uint8_t st)          /* a key-up's own call, from receive */
{
    float f = -1;
    ts.txrx_mode = TRX_MODE_RX;
    return Pmr171EepromCal_TxFactor(hz, st, 0, &f) == 1 ? f : -1;     /* -1: refused, as before */
}
/* own-gain: the radio's own sends, every step and watt, on both ranges, every band and three supplies: one drive whatever gain
 * the TX compressor's setting leaves, and never more than before at 2 to 10, by the level the guard gave them then */
static dwin_level_t tones_before(int swings, float gain)       /* dwin_tones before own-gain, for 1500 to 1600 Hz */
{
    const float lo = 0.48f * gain, hi = (swings ? 0.62f : 0.57f) * gain;
    return (dwin_level_t){ lo < 1.0f ? lo : 1.0f, hi < 1.037f ? hi : 1.037f };
}
static void own_gain(const uint32_t *hz, unsigned n)
{
    static const uint8_t gains[] = { 4, 6, 7, 8, 10, 12, 15, 17, 20, 1, 2, 25 };       /* 2 to 10, then OFF, 1, and 11, 12 */
    static const float supply[] = { 12.0f, 13.2f, 13.8f };
    const float v0 = volts;
    const uint8_t mode0 = ts.dmod_mode;
    unsigned seen = 0, held_n = 0;
    for (unsigned rg = 0; rg < 2u; rg++) for (unsigned i = 0; i < n; i++) for (unsigned v = 0; v < 3u; v++)
        for (unsigned w = 0; w < 230u; w++) for (unsigned sw = 1; sw < 3u; sw++) {     /* steps 1 to 30, then 0.1 to 20 W */
            const uint8_t st = w < 30u ? (uint8_t)(w + 1u) : 9u;
            pmr171_txcal.range = (uint8_t)rg;
            volts = supply[v];
            tones = (uint8_t)sw;
            ts.dmod_mode = w & 1u ? DEMOD_LSB : DEMOD_USB;
            pmr171_pwr_w = w < 30u ? 0u : (uint16_t)(w - 29u);
            pmr171_pwr_built = pmr171_pwr_w != 0u;
            ts.alc_tx_postfilt_gain_var = gains[0];
            const float f = plain(hz[i], st), g = key_f(hz[i], st);
            if (!(f > 0.0f)) continue;
            const dwin_row_t *r = dwin_row(EEPROMCAL_MODEL_PMR171, 2, (uint8_t)rg, hz[i]);
            for (unsigned c = 0; c < sizeof gains; c++) {
                ts.alc_tx_postfilt_gain_var = gains[c];
                CHECK(same_f(key_f(hz[i], st), g));
                const dwin_level_t l = tones_before(sw == 2u, (float)gains[c] / 2.0f + 0.5f);
                if (c < 9u) CHECK(g <= dwin_factor(r, 0, 0, l, f));
            }
            seen++;
            held_n += g < f;
        }
    printf("own-gain: %u key-ups compared, %u held at an edge\n", seen, held_n);
    CHECK(seen > 20000u && held_n > 100u);
    pmr171_pwr_w = 0; pmr171_pwr_built = 0; tones = 0; volts = v0;
    ts.alc_tx_postfilt_gain_var = 4;
    ts.dmod_mode = mode0;
    pmr171_txcal.range = 1;
}
/* a key-up and a power call through the radio's own RadioManagement_SetPowerLevel, and a supply read through its own
 * RadioManagement_WindowDrive, which Pmr171Meters_Tick calls with each keyed read (test_meters_glue.c): the drive after each */
static float rm_call(uint8_t st) { RadioManagement_SetPowerLevel(&band_any, (power_level_t)(PMR171_POWER_STEPS - st)); return ts.tx_power_factor; }
static float rm_key(uint8_t st)
{
    ts.txrx_mode = TRX_MODE_RX;
    radioManagement_SwitchTxRx_running = true;
    const float f = rm_call(st);
    radioManagement_SwitchTxRx_running = false;
    ts.txrx_mode = TRX_MODE_TX;
    return f;
}
static float rm_read(uint32_t v, unsigned n) { while (n--) RadioManagement_WindowDrive(v); return ts.tx_power_factor; }
static void window_keyed(void)
{
    dial = HZ_17;
    ts.dmod_mode = DEMOD_CW;
    const float s9 = plain(HZ_17, 9), s10 = plain(HZ_17, 10), s12 = plain(HZ_17, 12);
    const float lo = rm_key(9);
    CHECK(lo > 0.0791f && lo < 0.0793f && same_f(rm_read(1400, 3), lo));
    const float up = rm_read(1400, 1);
    CHECK(up > lo && up <= lo * 1.0201f);
    CHECK(same_f(rm_call(9), up));                  /* the same power again in the lift: no jump, and the lift goes on */
    CHECK(same_f(rm_read(1400, 9), s9) && same_f(rm_call(9), s9));
    CHECK(same_f(rm_read(1250, 1), lo));            /* review-window-guard, 3: after that call a low read still lowers */
    CHECK(same_f(rm_read(1400, 20), lo) && same_f(rm_call(9), lo) && same_f(rm_read(1400, 20), lo));
    CHECK(same_f(rm_call(10), lo) && same_f(rm_call(12), s12) && same_f(rm_call(9), lo) && same_f(rm_read(1400, 20), lo));

    CHECK(same_f(rm_key(9), lo));                   /* the next key-up may lift again; more power by hand goes by the lift too */
    CHECK(same_f(rm_read(1400, 12), s9) && same_f(rm_call(10), s9));
    CHECK(rm_read(1400, 1) <= s9 * 1.0201f && same_f(rm_read(1400, 14), s10));
    CHECK(same_f(rm_read(1360, 1), lo));
    CHECK(same_f(rm_key(12), s12) && same_f(rm_read(1400, 9), s12) && same_f(rm_read(1200, 9), s12));
    ts.txrx_mode = TRX_MODE_RX;

    /* a WSPR beacon: the edge from its key-up to its unkey, whatever the supply, and one figure for the page, the message and
     * the air: 0.4 W on 17 m, 0.3 W on 12 m for 0.5, 1 and 2 W (0.5: where it is inside) */
    static const uint32_t two[] = { HZ_17, HZ_12 };
    static const uint16_t rows[] = { 2, 5, 10, 20, 50 };
    ts.dmod_mode = DEMOD_USB;
    for (unsigned i = 0; i < 2u; i++)
        for (unsigned r = 0; r < 5u; r++)
            for (unsigned comp = 0; comp < 2u; comp++) {
                dial = two[i];
                ts.alc_tx_postfilt_gain_var = comp ? 1 : 4;
                const uint16_t page = Pmr171EepromCal_SendGives(dial, rows[r]);
                CHECK(Pmr171EepromCal_SendStart(dial, rows[r]) == page);
                const float f = rm_key(9);
                CHECK(Pmr171EepromCal_SendGives(dial, rows[r]) == page);
                CHECK(f * 1.037f <= 0.0793f || f * 1.0f >= (i ? 0.0989f : 0.1088f));    /* the compressor OFF too */
                CHECK(same_f(rm_read(1400, 30), f) && same_f(rm_call(9), f) && same_f(rm_read(1400, 30), f));
                CHECK(Pmr171EepromCal_SendGives(dial, rows[r]) == page);
                CHECK(page == (r == 0u ? 2u : r == 4u ? 50u : i ? 3u : 4u));
                char s[24];
                const char *t = Pmr171EepromCal_PwrText(s, sizeof s);
                if (!comp && r == 2u) printf("beacon at 1 W on %u: gives %u, factor %.4f, the screen %s\n", (unsigned)(dial / 1000000u), page, (double)f, t ? t : "(step)");
                ts.txrx_mode = TRX_MODE_RX;
                Pmr171EepromCal_SendEnd();
            }
    ts.alc_tx_postfilt_gain_var = 4;
    /* the manual's figures: a beacon at 12.0 and 13.8 V in receive, and plain TUNE in USB by step, at the bench radio's own drives */
    const float v0 = volts;
    for (unsigned i = 0; i < 2u; i++)
        for (unsigned v = 0; v < 2u; v++) {
            dial = two[i];
            volts = v ? 13.8f : 12.0f;
            printf("%u m, %.1f V, beacon rows give, 0.1 W:", i ? 12u : 17u, (double)volts);
            for (unsigned r = 0; r < 5u; r++) printf(" %u", Pmr171EepromCal_SendGives(dial, rows[r]));
            printf("; TUNE at steps 7 to 14, W:");
            tuning = true;
            for (uint8_t st = 7; st <= 14u; st++) {
                float f25 = 0;
                uint8_t other;
                const wattstab_key_t key = { EEPROMCAL_MODEL_PMR171, 2, 1, Pmr171EepromCal_TxBandIndex(dial, &other) };
                (void)Pmr171EepromCal_HfFactor(dial, 25, &f25);
                printf(" %.2f", (double)wattstab_watts(key, PWRTAB_K_CW, volts, 25.0f * key_f(dial, st) * 1.040f / f25));
            }
            printf("\n");
            tuning = false;
        }
    volts = v0;
    /* a cap still over the edge cuts nothing off a beacon, one under it does */
    CHECK(!Pmr171EepromCal_SendCut(HZ_17, 10, 9) && Pmr171EepromCal_SendCut(HZ_17, 10, 3));
    ts.dmod_mode = DEMOD_CW;
}
static void move_factor(void);
static void ten_window(void);
static void window_guard(void)
{
    static const uint32_t all[] = { 1850000u, 3700000u, 5360000u, 7100000u, 10120000u, 14200000u, 17900000u, HZ_17, 18200000u,
                                    21200000u, 24800000u, HZ_12, 25200000u, 27185000u, 28500000u, 29600000u };
    static const uint8_t modes[] = { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    for (unsigned k = 0; k < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; k++)
        pmr171_hfp.row[k] = 45u;                    /* the bench radio's drive on 17 and 12 m: 0.0099 a step */
    memset(pmr171_hfp.b, 45, sizeof pmr171_hfp.b);
    pmr171_hfp.row[9] = 40u;                        /* and on 10 m: 0.0088 */
    memset(pmr171_hfp.b[9], 40, sizeof pmr171_hfp.b[9]);
    pmr171_hfp.row_ok = pmr171_hfp.b_ok = 1u;
    unsigned drives[4] = { 0 };
    pmr171_pwr_w = 0; pmr171_pwr_built = 0; pmr171_watt_w = 0; pmr171_pwr_by = 0;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    ts.tx_audio_source = TX_AUDIO_MIC;
    ts.digital_mode = DigitalMode_None;
    ts.alc_tx_postfilt_gain_var = 4;                /* the TX compressor at 2, the default */
    tuning = false; tones = 0; bias_pct = 0; volts = 12.0f; cap_now = 0; by_if = 1; six20 = 0; xit = 0;

    /* every band, mode and step on both ranges and four variants: only range 1's 17 and 12 m, and 10 m at 29.6, on variant 2 ever change */
    for (unsigned a = 0; a < 4u; a++)
        for (unsigned rg = 0; rg < 2u; rg++)
            for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
                for (unsigned m = 0; m < sizeof modes; m++)
                    for (uint8_t st = 1; st <= 25u; st++) {
                        pmr171_board.a = (uint8_t)a;
                        pmr171_txcal.range = (uint8_t)rg;
                        ts.dmod_mode = modes[m];
                        const float f = plain(all[i], st), g = key_f(all[i], st);
                        const bool row = a == 2u && rg == 1u && (all[i] == HZ_17 || all[i] == HZ_12 || all[i] == HZ_10);
                        CHECK(g <= f && (row || same_f(f, g)));
                        drives[a] += f > 0;
                        if (modes[m] == DEMOD_USB || modes[m] == DEMOD_LSB || modes[m] == DEMOD_AM) CHECK(same_f(f, g));
                    }
    printf("window guard: drives compared on variants 0 to 3: %u %u %u %u\n", drives[0], drives[1], drives[2], drives[3]);
    CHECK(drives[2] == 2u * 16u * 6u * 25u);
    pmr171_board.a = 2;
    pmr171_txcal.range = 1;

    own_gain(all, sizeof all / sizeof all[0]);

    /* CW: 17 m's steps 9 and 10 at step 8's drive, 12 m's 9, 10 m's 13 to 19 at 12's; FM and DIGI by their own level */
    static const struct { uint8_t mode; uint32_t hz; uint8_t lo, hi; } t[] = {
        { DEMOD_CW, HZ_17, 9, 10 }, { DEMOD_CW, HZ_12, 9, 9 }, { DEMOD_FM, HZ_17, 10, 12 }, { DEMOD_FM, HZ_12, 10, 11 },
        { DEMOD_DIGI, HZ_17, 8, 10 }, { DEMOD_DIGI, HZ_12, 8, 9 },
        { DEMOD_CW, HZ_10, 13, 19 }, { DEMOD_FM, HZ_10, 14, 22 }, { DEMOD_DIGI, HZ_10, 12, 19 } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        for (uint8_t st = 1; st <= 25u; st++) {
            ts.dmod_mode = t[i].mode;
            const float f = plain(t[i].hz, st), g = key_f(t[i].hz, st), k = wattstab_level(tx_kind());
            const bool in = st >= t[i].lo && st <= t[i].hi;
            const float e = t[i].hz == HZ_10 ? 0.1056f : 0.0792f;
            CHECK(in ? g < f && g * k > e - 0.0001f && g * k < e + 0.0001f : same_f(f, g));
            dial = t[i].hz;
            const uint8_t shown = Pmr171EepromCal_WindowStep(st);
            CHECK(in ? shown < st && plain(t[i].hz, shown) <= g + 1e-6f && plain(t[i].hz, (uint8_t)(shown + 1u)) > g : shown == st);
        }
    ts.dmod_mode = DEMOD_CW; dial = HZ_17;
    CHECK(Pmr171EepromCal_WindowStep(9) == 8u && Pmr171EepromCal_WindowStep(10) == 8u && Pmr171EepromCal_WindowStep(11) == 11u);

    /* which digital sends: RTTY and plain DIGI, FT8 and the like in USB; not FreeDV, not PSK, not voice */
    ts.dmod_mode = DEMOD_DIGI;
    ts.digital_mode = DigitalMode_RTTY; CHECK(key_f(HZ_17, 9) < plain(HZ_17, 9));
    ts.digital_mode = DigitalMode_Gone1; CHECK(same_f(key_f(HZ_17, 9), plain(HZ_17, 9)));
    ts.digital_mode = DigitalMode_BPSK; CHECK(same_f(key_f(HZ_17, 9), plain(HZ_17, 9)));
    ts.dmod_mode = DEMOD_USB;
    CHECK(same_f(key_f(HZ_17, 9), plain(HZ_17, 9)));
    /* each by the drive it really has: FT8 steps 8 to 10, with the compressor OFF too (own-gain); RTTY 8 and 9. What is on the air is at or under the lower edge, or past the upper */
    for (uint8_t st = 1; st <= 25u; st++) {
        ts.dmod_mode = DEMOD_USB;
        tones = 1;
        ts.alc_tx_postfilt_gain_var = 4;
        float f = plain(HZ_17, st), g = key_f(HZ_17, st);
        CHECK(same_f(f, g) == !(st >= 8u && st <= 10u) && (g * 1.037f <= 0.0793f || g >= 0.1088f));
        ts.alc_tx_postfilt_gain_var = 1;
        g = key_f(HZ_17, st);
        CHECK(same_f(f, g) == !(st >= 8u && st <= 10u) && (g * 1.037f <= 0.0793f || g >= 0.1088f));
        ts.alc_tx_postfilt_gain_var = 4;
        tones = 0;
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY;
        f = plain(HZ_17, st); g = key_f(HZ_17, st);
        CHECK(same_f(f, g) == !(st == 8u || st == 9u) && (g * 1.109f <= 0.0793f || g * 1.109f >= 0.1088f));
        ts.digital_mode = DigitalMode_BPSK;
    }
    ts.dmod_mode = DEMOD_USB;
    tones = 2; CHECK(key_f(HZ_17, 9) < plain(HZ_17, 9));
    tones = 1; CHECK(key_f(HZ_17, 9) < plain(HZ_17, 9));
    ts.dmod_mode = DEMOD_AM; CHECK(same_f(key_f(HZ_17, 9), plain(HZ_17, 9)));
    tones = 0;

    /* a tune or a sweep on a step of its own keeps it, as the tuner's step 10 on 17 m; TUNE at the power set doesn't */
    ts.dmod_mode = DEMOD_CW; tuning = true;
    ts.tune_power_level = PMR171_POWER_STEPS - 10u; CHECK(same_f(key_f(HZ_17, 10), plain(HZ_17, 10)));
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT; CHECK(key_f(HZ_17, 10) < plain(HZ_17, 10));

    /* window-guard-3: TUNE by the level of the mode it goes out in (test_digsend reads them): never inside a window on the air,
     * and what is outside is left alone */
    static const struct { uint8_t mode, digital; float lo, hi; } tn[] = {
        { DEMOD_USB, DigitalMode_None, 1.037f, 1.053f }, { DEMOD_LSB, DigitalMode_None, 1.037f, 1.053f }, { DEMOD_CW, DigitalMode_None, 1.0f, 1.0f },
        { DEMOD_FM, DigitalMode_None, 0.875f, 0.875f }, { DEMOD_DIGI, DigitalMode_RTTY, 1.109f, 1.110f } };
    for (unsigned k = 0; k < sizeof tn / sizeof tn[0]; k++)
        for (unsigned i = 0; i < 2u; i++)
            for (unsigned w = 0; w < 46u; w++) {        /* steps 1 to 25, then watts, 0.5 to 10 W by 0.5 */
                const uint32_t hz = i ? HZ_12 : HZ_17;
                const float from = 0.0792f, to = i ? 0.0990f : 0.1089f;
                const uint8_t st = w < 25u ? (uint8_t)(w + 1u) : 9u;
                pmr171_pwr_w = w < 25u ? 0u : (uint16_t)(5u * (w - 25u));
                pmr171_pwr_built = pmr171_pwr_w != 0u;
                ts.dmod_mode = tn[k].mode; ts.digital_mode = tn[k].digital;
                const float f = plain(hz, st), g = key_f(hz, st);
                const bool in = f * tn[k].hi > from + 0.00005f && f * tn[k].lo < to - 0.00005f;
                CHECK(f > 0.0f && (in ? g < f && g * tn[k].hi > 0.0791f && g * tn[k].hi < 0.0793f : same_f(f, g)));
            }
    pmr171_pwr_w = 0; pmr171_pwr_built = 0;
    ts.dmod_mode = DEMOD_CW; ts.digital_mode = DigitalMode_None;
    tuning = false;

    /* keyed: the supply. Four reads over 13.6 V bring back what was taken, by the lift; one at 13.6 V takes it again to the unkey */
    const float set = plain(HZ_17, 9), lo = key_f(HZ_17, 9);
    float at = lo;
    ts.txrx_mode = TRX_MODE_TX;
    ts.tx_power_factor = lo;
    for (unsigned i = 0; i < 3u; i++) CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1380u, lo), lo));
    for (unsigned i = 0; i < 6u; i++) { const float was = at; at = Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1380u, at); CHECK(at > was && at <= was * 1.0201f); }
    CHECK(same_f(at, set));
    CHECK(Pmr171EepromCal_WindowStep(9) == 9u);     /* and the screen says so */
    CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1360u, set), lo));
    for (unsigned i = 0; i < 9u; i++) CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1400u, lo), lo));
    CHECK(Pmr171EepromCal_WindowStep(9) == 8u);
    CHECK(same_f(key_f(HZ_17, 9), lo) && win_supply() == 0u);      /* the next key-up: the edge from its first drive */
    /* a protection's lower step while keyed: the supply never lifts over it */
    ts.txrx_mode = TRX_MODE_TX;
    for (unsigned i = 0; i < 9u; i++) CHECK(Pmr171EepromCal_WindowRead(HZ_17, 9, 3, 1400u, lo) <= plain(HZ_17, 3) + 1e-6f);
    /* outside a window nothing is read back or moved */
    const float f12 = key_f(HZ_17, 12);
    ts.txrx_mode = TRX_MODE_TX;
    for (unsigned i = 0; i < 9u; i++) CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 12, 0, 1400u, f12), f12));
    ts.txrx_mode = TRX_MODE_RX;

    /* the bias option at full drops 17 m's window, once the supply is read at 12.0 V or over, never under */
    bias_pct = 100;
    CHECK(same_f(key_f(HZ_17, 9), lo));
    ts.txrx_mode = TRX_MODE_TX;
    for (unsigned i = 0; i < 9u; i++) CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1190u, lo), lo));
    for (unsigned i = 0; i < 3u; i++) CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1230u, lo), lo));
    at = lo;
    for (unsigned i = 0; i < 6u; i++) at = Pmr171EepromCal_WindowRead(HZ_17, 9, 0, 1230u, at);
    CHECK(same_f(at, set));
    ts.txrx_mode = TRX_MODE_RX;
    bias_pct = 0;

    window_keyed();
    move_factor();
    ten_window();
    /* watts: 1 W on either band gives the edge's, 0.4 or 0.3 W, and says "0.4W (1)"; 5 W, SSB and range 0 are as before */
    static const uint32_t two[] = { HZ_17, HZ_12 };
    uint16_t dw, asked;
    char s[24];
    pmr171_pwr_built = 1;
    for (unsigned i = 0; i < 2u; i++) {
        dial = two[i];
        ts.dmod_mode = DEMOD_CW;
        pmr171_pwr_w = 10;
        CHECK(Pmr171EepromCal_PwrShow(two[i], &dw, &asked) == WATTSET_SHOW_SET && dw == (i == 0u ? 4u : 3u) && asked == 10u);   /* 0.35 and 0.30 W by the table */
        CHECK(!strcmp(Pmr171EepromCal_PwrText(s, sizeof s), i == 0u ? "0.4W (1)" : "0.3W (1)"));
        const float g = key_f(two[i], 1);
        CHECK(g > 0.0791f && g < 0.0793f);
        ts.dmod_mode = DEMOD_USB;
        CHECK(!strcmp(Pmr171EepromCal_PwrText(s, sizeof s), "1W") && same_f(key_f(two[i], 1), plain(two[i], 1)));
        ts.dmod_mode = DEMOD_CW;
        pmr171_pwr_w = 50;
        CHECK(!strcmp(Pmr171EepromCal_PwrText(s, sizeof s), "5W") && same_f(key_f(two[i], 1), plain(two[i], 1)));
        pmr171_pwr_w = 2;                           /* under the window: the figure set, never raised */
        CHECK(!strcmp(Pmr171EepromCal_PwrText(s, sizeof s), "0.2W") && same_f(key_f(two[i], 1), plain(two[i], 1)));
        pmr171_txcal.range = 0;
        pmr171_pwr_w = 10;
        CHECK(Pmr171EepromCal_PwrShow(two[i], &dw, &asked) != WATTSET_SHOW_STEP && dw == 10u && asked == 0u && same_f(key_f(two[i], 1), plain(two[i], 1)));
        pmr171_txcal.range = 1;
    }
    pmr171_pwr_w = 0; pmr171_pwr_built = 0;
}
/* window-guard-3: the dial moved while keyed (Pmr171EepromCal_MoveFactor): the factor in use, or what a key-up there would get
 * when that is less; never up, a cap held, a window's edge where the kept factor is inside, and 0 where the drive isn't known */
static void move_factor(void)
{
    static const uint32_t hz[] = { 3700000u, 7100000u, 14200000u, HZ_17, 21200000u, HZ_12, 28500000u, HZ_10 };
    const uint8_t range = pmr171_txcal.range, mode = ts.dmod_mode, rx = ts.txrx_mode;
    const float was = ts.tx_power_factor;
    ts.dmod_mode = DEMOD_CW;
    unsigned kept = 0, lower = 0, edge = 0;
    for (unsigned rg = 0; rg < 2u; rg++) for (unsigned from = 0; from < 8u; from++) for (unsigned to = 0; to < 8u; to++) for (uint8_t st = 1; st <= 25u; st++) {
        pmr171_txcal.range = (uint8_t)rg;
        const float k = key_f(hz[from], st), there = plain(hz[to], st), capped = st > 3u ? plain(hz[to], 3) : there;
        ts.txrx_mode = TRX_MODE_TX;
        ts.tx_power_factor = k;
        const float f = Pmr171EepromCal_MoveFactor(hz[to], st, 0, k), least = there < k ? there : k;
        const bool in = rg == 1u && ((hz[to] == HZ_17 && least > 0.07925f && least < 0.10885f) || (hz[to] == HZ_12 && least > 0.07925f && least < 0.09895f)
                                   || (hz[to] == HZ_10 && least > 0.10565f && least < 0.17595f));
        const float e = hz[to] == HZ_10 ? 0.1056f : 0.0792f;
        CHECK(k > 0.0f && there > 0.0f && f <= k && (in ? f > e - 0.0001f && f < e + 0.0001f
                                                : f <= least && least - f < 1e-6f));    /* 10 m's step 9 is 17 m's edge, but for the last bit */
        kept += same_f(f, k); lower += f < k; edge += in;
        const float c = Pmr171EepromCal_MoveFactor(hz[to], st, 3, k);
        CHECK(c <= f && c <= capped + 1e-6f);
        ts.txrx_mode = TRX_MODE_RX;
    }
    printf("keyed moves: %u keep the factor, %u lower it, %u of them to a window's edge\n", kept, lower, edge);
    CHECK(kept > 500u && lower > 100u && edge > 10u);
    /* no calibration read: no drive, not the one in use */
    pmr171_txcal.ok = 0; CHECK(same_f(Pmr171EepromCal_MoveFactor(HZ_17, 9, 0, 0.09f), 0.0f)); pmr171_txcal.ok = 1;
    pmr171_txcal.range = range; ts.dmod_mode = mode; ts.txrx_mode = rx; ts.tx_power_factor = was;
}

/* ten-window: 10 m over 29.0 MHz, a row that starts inside the band: the dial, XIT, a keyed move, the words, FM's two paths, the
 * outside tuner's carrier and what a save keeps for an older version */
static void ten_window(void)
{
    const float lo = 0.1056f, v0 = volts;
    const uint8_t mode = ts.dmod_mode;
    char s[24];
    uint16_t dw, asked;
    uint8_t held_by;
    ts.dmod_mode = DEMOD_CW; ts.txrx_mode = TRX_MODE_RX; xit = 0;
    /* the edges to the Hz, at every step over 12 and under 20 */
    for (uint8_t st = 13; st <= 19u; st++) {
        CHECK(same_f(key_f(28000000u, st), plain(28000000u, st)) && same_f(key_f(29000000u, st), plain(29000000u, st)));
        CHECK(same_f(key_f(29000001u, st), lo) && same_f(key_f(29150000u, st), lo) && same_f(key_f(29700000u, st), lo));
        CHECK(same_f(key_f(29999999u, st), lo) && same_f(key_f(30000000u, st), plain(30000000u, st)));
    }
    /* by the radio's own power calls: held from the key-up, and no supply gives it back */
    dial = HZ_10;
    CHECK(same_f(rm_key(17), lo) && same_f(rm_read(1380, 30), lo) && same_f(rm_read(1500, 30), lo) && same_f(rm_call(17), lo));
    CHECK(same_f(rm_call(20), plain(HZ_10, 20)) && same_f(rm_call(16), lo) && same_f(rm_call(12), plain(HZ_10, 12)));
    /* the dial moved in, keyed: the edge; out again: it stays there; the read after a move that wasn't told finds it too */
    ts.txrx_mode = TRX_MODE_RX; dial = 28500000u;
    float f = rm_key(17); CHECK(same_f(f, plain(28500000u, 17)));
    f = Pmr171EepromCal_MoveFactor(29000000u, 17, 0, f); CHECK(same_f(f, plain(28500000u, 17)));
    CHECK(same_f(Pmr171EepromCal_WindowRead(HZ_10, 17, 0, 1380u, f), lo));
    f = Pmr171EepromCal_MoveFactor(29000001u, 17, 0, f); CHECK(same_f(f, lo));
    f = Pmr171EepromCal_MoveFactor(28500000u, 17, 0, f); CHECK(same_f(f, lo));
    ts.txrx_mode = TRX_MODE_RX;
    /* the words and the redraw's flag: XIT counted in receive, in the dial already while keyed */
    volts = 12.0f; pmr171_pwr_w = 100; pmr171_pwr_built = 1;
    static const struct { uint32_t dial; int32_t xit; bool tx, on; } w[] = {
        { 28500000u, 0, false, false }, { 29000000u, 0, false, false }, { 29000001u, 0, false, true }, { 28999500u, 600, false, true },
        { 28999500u, 500, false, false }, { 29000300u, -600, false, false }, { 28999500u, 600, true, false }, { 29000300u, -600, true, true } };
    for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++) {
        dial = w[i].dial; xit = w[i].xit; ts.txrx_mode = w[i].tx ? TRX_MODE_TX : TRX_MODE_RX;
        CHECK(Pmr171EepromCal_WindowOn() == w[i].on);
        CHECK(Pmr171EepromCal_PwrShow(dial, &dw, &asked) == WATTSET_SHOW_SET && (w[i].on ? dw < 60u && dw > 30u && asked == 100u : dw == 100u && asked == 0u));
        CHECK((Pmr171EepromCal_WindowStep(16) == 12u) == w[i].on);
    }
    ts.txrx_mode = TRX_MODE_RX; xit = 0; dial = HZ_10;
    static const uint8_t modes[] = { DEMOD_USB, DEMOD_AM };
    for (unsigned i = 0; i < 2u; i++) { ts.dmod_mode = modes[i]; CHECK(!Pmr171EepromCal_WindowOn() && !strcmp(Pmr171EepromCal_PwrText(s, sizeof s), "10W")); }
    /* FM by the IF path is held and says so; by the BK4819, on a model that has it, neither its drive nor its 15 W is touched */
    ts.dmod_mode = DEMOD_FM;
    CHECK(Pmr171EepromCal_WindowOn() && Pmr171EepromCal_KeyedDw(HZ_10, &held_by) < 60u);
    by_if = 0; pmr171_pwr_w = 150;
    CHECK(!Pmr171EepromCal_WindowOn() && Pmr171EepromCal_KeyedDw(HZ_10, &held_by) >= 150u && same_f(key_f(HZ_10, 17), plain(HZ_10, 17)));
    pmr171_pwr_w = 0; CHECK(same_f(key_f(HZ_10, 17), plain(HZ_10, 17)));
    by_if = 1; ts.dmod_mode = DEMOD_CW;
    /* the manual's figures */
    static const uint16_t set[] = { 40, 50, 60, 80, 100, 120, 150, 200 };
    for (unsigned v = 0; v < 2u; v++) {
        volts = v ? 13.8f : 12.0f;
        pmr171_pwr_built = 1;
        printf("10 m, 29.6 MHz, %.1f V, CW, set and said:", (double)volts);
        for (unsigned i = 0; i < sizeof set / sizeof set[0]; i++) {
            pmr171_pwr_w = set[i];
            printf(" %u:%s", set[i] / 10u, Pmr171EepromCal_PwrText(s, sizeof s));
        }
        pmr171_pwr_w = 200;
        pmr171_watt_w = 20;
        const uint16_t out = Pmr171EepromCal_OutGives(HZ_10, TUN_OUT_DW, &held_by);
        CHECK(out > 30u && out < TUN_OUT_DW);
        printf("; the outside tuner's carrier %u of %u, held by %u; saved for an older version, step:", out, TUN_OUT_DW, held_by);
        for (unsigned i = 0; i < sizeof set / sizeof set[0]; i++)
            printf(" %u", PMR171_POWER_STEPS - Pmr171EepromCal_StoreLevel(0, (uint16_t)(WATTSET_BUILT | set[i])));
        printf("\n");
        /* 10 W keeps a step near its own for the other bands, not 10 m's edge */
        CHECK(PMR171_POWER_STEPS - Pmr171EepromCal_StoreLevel(0, (uint16_t)(WATTSET_BUILT | 100u)) == 11u);
        pmr171_watt_w = 0;
    }
    pmr171_pwr_w = 0; pmr171_pwr_built = 0; volts = v0; ts.dmod_mode = mode;
}

/* wspr-send-2: a beacon's own power: its row's watts whatever power is set, watts or a step, and the power set after it */
static float beacon_f(void) { (void)RadioManagement_SetPowerLevel(&band_any, ts.power_level); return ts.tx_power_factor; }
static void beacon_power(void)
{
    static const uint32_t hz[] = { 1836600, 3568600, 7038600, 10138700, 14095600, 18104600, 21094600, 24924600, 28124600 };
    static const uint16_t rows[] = { 2, 5, 10, 20, 50 }, sets[] = { 0, 1, 10, 50, 200 };
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    for (unsigned k = 0; k < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; k++)
        pmr171_hfp.row[k] = 100u;
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_watt_w = 20;
    ts.dmod_mode = DEMOD_USB;
    ts.txrx_mode = TRX_MODE_RX;
    tuning = false; held = 0; stepped = 0;
    unsigned full = 0;
    for (unsigned rg = 0; rg < 2u; rg++) for (unsigned b = 0; b < 9u; b++) for (unsigned r = 0; r < 5u; r++) {
        pmr171_txcal.range = (uint8_t)rg;
        dial = hz[b];
        float first = 0;
        for (unsigned s = 0; s < 5u; s++) {
            if (sets[s]) CHECK(set_w(sets[s]) == NULL); else CHECK(RadioManagement_SetPowerStep(20));
            const float f0 = beacon_f(), f25 = (Pmr171EepromCal_HfFactor(dial, 25, &first), first);
            const uint16_t w0 = pmr171_pwr_w, st0 = pmr171_pwr_store;
            const uint8_t l0 = ts.power_level;
            const uint16_t g = Pmr171EepromCal_SendStart(dial, rows[r]);
            const float f = beacon_f();
            uint8_t other;
            const wattstab_key_t key = { EEPROMCAL_MODEL_PMR171, 2, (uint8_t)rg, Pmr171EepromCal_TxBandIndex(dial, &other) };
            const float w = wattstab_watts(key, PWRTAB_K_SSB, volts, 25.0f * f / f25);
            CHECK(g != 0u && g <= rows[r]);
            CHECK(f > 0.0f && w <= (float)rows[r] * 0.102f);                       /* never more than the row */
            CHECK(g < rows[r] || w >= (float)rows[r] * 0.095f || rows[r] == 2u);   /* and that much where the band can */
            full += g == rows[r];
            CHECK(pmr171_pwr_w == w0 && pmr171_pwr_store == st0 && ts.power_level == l0);   /* the power set isn't touched */
            Pmr171EepromCal_SendEnd();
            CHECK(beacon_f() == f0);
        }
    }
    CHECK(full >= 400u);
    /* window-guard-3: every row on both ranges and at three supplies, with the TX compressor OFF, 0 to 12, custom or our own on (the
     * gains those leave in alc_tx_postfilt_gain_var): one drive, one figure on the page, and the watts at the level the beacon
     * has on the air (test_digsend: 0.98 of 1.037 or more with each of those) are the row's, or the band's most, or the edge's */
    static const uint8_t gains[] = { 4, 1, 2, 6, 7, 8, 10, 12, 15, 17, 20, 25 };
    static const float supply[] = { 12.0f, 13.2f, 13.8f };
    const float v0 = volts;
    unsigned at_row = 0, all_rows = 0;
    CHECK(same_f(wattstab_level(PWRTAB_K_SSB), DWIN_L_PATH));
    CHECK(same_f(wattstab_level(PWRTAB_K_DIGI), DWIN_L_PATH));     /* digi-tx: what test_digitx measures plain DIGI by */
    for (unsigned rg = 0; rg < 2u; rg++) for (unsigned b = 0; b < 9u; b++) for (unsigned v = 0; v < 3u; v++) for (unsigned r = 0; r < 5u; r++) {
        float f2 = 0, f25 = 0;
        uint16_t g2 = 0;
        pmr171_txcal.range = (uint8_t)rg;
        dial = hz[b];
        volts = supply[v];
        for (unsigned c = 0; c < sizeof gains; c++) {
            ts.alc_tx_postfilt_gain_var = gains[c];
            const uint16_t g = Pmr171EepromCal_SendStart(dial, rows[r]);
            const float f = beacon_f();
            const dwin_level_t l = win_level();
            if (!c) { f2 = f; g2 = g; }
            CHECK(g != 0u && g == g2 && same_f(f, f2) && l.lo >= 0.99f && same_f(l.hi, DWIN_L_PATH));
            Pmr171EepromCal_SendEnd();
        }
        uint8_t other;
        const wattstab_key_t key = { EEPROMCAL_MODEL_PMR171, 2, (uint8_t)rg, Pmr171EepromCal_TxBandIndex(dial, &other) };
        CHECK(Pmr171EepromCal_HfFactor(dial, 25, &f25) == 1);
        const float hi = wattstab_watts(key, PWRTAB_K_CW, volts, 25.0f * f2 * 1.037f / f25), lo = wattstab_watts(key, PWRTAB_K_CW, volts, 25.0f * f2 * 1.037f * 0.98f / f25);
        const float say = (float)g2 / 10.0f;            /* the message's figure is this one's nearest dBm */
        if (g2 != 2u) CHECK(hi < say * 1.16f + 0.01f && lo > say * 0.80f - 0.01f);
        else CHECK(hi < 0.26f);
        if (r == 4u && v == 2u) printf("beacon, 5 W row, %.1f MHz, range %u, 13.8 V: gives %u, on the air %.2f to %.2f W with any compressor\n", (double)dial / 1e6, rg, g2, (double)lo, (double)hi);
        at_row += g2 == rows[r];
        all_rows++;
    }
    printf("beacon: %u of %u rows give their own figure\n", at_row, all_rows);
    ts.alc_tx_postfilt_gain_var = 4;
    volts = v0;
    pmr171_txcal.range = 0;
    dial = HZ_40;
    CHECK(Pmr171EepromCal_SendCut(HZ_40, 50, 10) && !Pmr171EepromCal_SendCut(HZ_40, 2, 10) && !Pmr171EepromCal_SendCut(HZ_40, 50, 0));
    held = PMR171_POWER_STEPS - 5u;
    CHECK(Pmr171EepromCal_SendGives(HZ_40, 50) < 50u);       /* a hot PA's hold: what it gives */
    held = 0;
    pmr171_watt_w = 1; CHECK(Pmr171EepromCal_SendGives(HZ_40, 50) == 10u); pmr171_watt_w = 20;   /* the watt protection */
    CHECK(Pmr171EepromCal_SendStart(HZ_2M, 50) == 0u);        /* nothing known there: nothing in force */
    /* review-wspr-send-2 L1: the dial moved after the start to where no watts are known: no drive, never the power set */
    for (unsigned s = 0; s < 2u; s++) {
        static const uint32_t to[] = { 27185000, 50293000, HZ_2M };
        if (s) CHECK(set_w(200) == NULL); else CHECK(RadioManagement_SetPowerStep(25));
        for (unsigned k = 0; k < 3u; k++) {
            dial = 14095600; CHECK(Pmr171EepromCal_SendStart(dial, 10) == 10u && beacon_f() > 0.0f);
            dial = to[k]; ts.tx_power_factor = 0.5f; refuse_ok = 1; CHECK(beacon_f() == 0.0f); refuse_ok = 0;
            float pf = 0; CHECK(Pmr171EepromCal_TxFactor(dial, 25, 0, &pf) == -1);   /* 0 would leave V/UHF to UHSDR's own drive */
            Pmr171EepromCal_SendEnd();
            dial = 14095600;
            CHECK(beacon_f() > 0.0f);
        }
    }
    /* its table refused once it is on: no drive either, where a key-up at the watts set falls back to the step beside them */
    for (unsigned s = 0; s < 2u; s++) {
        if (s) CHECK(set_w(200) == NULL); else CHECK(RadioManagement_SetPowerStep(25));
        CHECK(Pmr171EepromCal_SendStart(dial, 10) == 10u && beacon_f() > 0.0f);
        watts_refused = refuse_ok = true;
        float pf = 0;
        CHECK(beacon_f() == 0.0f && Pmr171EepromCal_TxFactor(dial, 25, 0, &pf) == -1);
        Pmr171EepromCal_SendEnd();
        CHECK(beacon_f() > 0.0f);
        watts_refused = refuse_ok = false;
    }
    dial = HZ_40;
    pmr171_board.a = 1; CHECK(Pmr171EepromCal_SendGives(HZ_40, 50) == 0u); pmr171_board.a = 2;    /* nor on another board */
    pmr171_txcal.ok = 0; CHECK(Pmr171EepromCal_SendGives(HZ_40, 50) == 0u); pmr171_txcal.ok = 1;
}

/* vu-watts: 2 m and 70 cm hold a figure each; HF's own, and the step beside it, stay */
static void t_vu_watts(void)
{
    const uint32_t two = 146520000u, seventy = 446000000u, hf = 14200000u, was = dial;
    char t[40];
    uint8_t under, most;
    const bool ok = refuse_ok;
    refuse_ok = true;                   /* V/UHF's factor is the tx-carrier glue's, not this one's */
    pmr171_pwr_by = 0, pmr171_watt_w = 20u, ts.dmod_mode = DEMOD_FM, pmr171_vu_w = 0, pmr171_vu_chan = 0;
    dial = hf;
    CHECK(set_w(150) == NULL && pmr171_pwr_w == 150u);
    const uint8_t level = ts.power_level;
    const uint16_t store = pmr171_pwr_store;
    /* as it ships: not keyed there, no watts */
    CHECK(Pmr171EepromCal_VuDw(two) == 0u && !Pmr171EepromCal_PwrWOn(two) && Pmr171EepromCal_NoWatts(two) != NULL && Pmr171EepromCal_PwrSetDw(two) == 150u);
    vu_keys = 1;
    /* none set there: HF's, held to what the band gives */
    dial = two;
    CHECK(Pmr171EepromCal_ByWatts(two) && Pmr171EepromCal_PwrWOn(two) && Pmr171EepromCal_VuDw(two) == 150u);
    CHECK(Pmr171EepromCal_KeyedDw(two, &most) == 35u && most == 1u && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 4W MAX"));
    /* the knob down, and set: that band's alone */
    CHECK(Pmr171EepromCal_PwrNext(-1) == 30u && Pmr171EepromCal_PwrNext(1) == 0u && Pmr171EepromCal_PwrNext(-9) == 20u);
    CHECK(set_w(25) == NULL && Pmr171EepromCal_VuDw(two) == 25u && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 2.5W") && Pmr171EepromCal_PwrSetDw(two) == 25u);
    CHECK(pmr171_pwr_store == store && pmr171_pwr_w == 150u && ts.power_level == level && Pmr171EepromCal_PwrSetDw(hf) == 150u && pmr171_vu_w == 25u);
    CHECK(Pmr171EepromCal_PwrNext(1) == 30u && Pmr171EepromCal_PwrNext(-1) == 20u);
    dial = seventy;
    CHECK(Pmr171EepromCal_VuDw(seventy) == 150u && Pmr171EepromCal_PwrNext(1) == 0u && Pmr171EepromCal_PwrNext(-1) == 0u);
    CHECK(set_w(200) == NULL && pmr171_vu_w == (25u | 50u << 8) && Pmr171EepromCal_KeyedDw(seventy, &most) == 39u && most == 1u);     /* the band's top at most */
    CHECK(set_w(39) == NULL && same(Pmr171EepromCal_PwrText(t, sizeof t), "about 3.9W") && !Pmr171EepromCal_VuRaised(seventy));
    CHECK(set_w(20) == NULL && Pmr171EepromCal_VuRaised(seventy) && Pmr171EepromCal_KeyedDw(seventy, &most) == 39u && most == 0u);     /* under the least: more goes out, and it says so */
    /* what is refused on HF is refused here, and changes nothing */
    const uint16_t both = pmr171_vu_w;
    pmr171_watt_w = 3u;
    CHECK(set_w(35) != NULL && pmr171_vu_w == both && Pmr171EepromCal_VuDw(two) == 25u);
    pmr171_watt_w = 2u;
    CHECK(Pmr171EepromCal_VuDw(two) == 20u);        /* the watt protection turned down since */
    pmr171_watt_w = 20u;
    /* the link: the band's figure and its most */
    uint16_t drive, top;
    dial = two;
    Pmr171EepromCal_LinkDw(two, &drive, &top);
    CHECK(drive == 25u && top == 35u && !Pmr171EepromCal_WattsRead(two));
    /* a channel's own power counts alone, watts or a step, and the band's is there again after it */
    chan_on = 1;
    Pmr171EepromCal_PutChan(wattset_chan_byte(30), 0, store);
    CHECK(pmr171_vu_chan && Pmr171EepromCal_VuDw(two) == 30u && Pmr171EepromCal_ChanWatts(&under) == wattset_chan_byte(30));
    CHECK(set_w(20) == NULL && Pmr171EepromCal_VuDw(two) == 20u && pmr171_vu_w == both);        /* turned on the channel: the channel's */
    Pmr171EepromCal_PutChan(0, 10, store);
    CHECK(Pmr171EepromCal_VuDw(two) == 0u && Pmr171EepromCal_KeyedDw(two, &most) == 25u && Pmr171EepromCal_FormLess(two, level, store) == 0);
    Pmr171EepromCal_PutForm(level, store);
    chan_on = 0;
    CHECK(!pmr171_vu_chan && Pmr171EepromCal_VuDw(two) == 25u && pmr171_pwr_w == 150u);
    CHECK(Pmr171EepromCal_ChanWatts(&under) == wattset_chan_byte(25));      /* the VFO saved to a channel */
    /* a channel's editor: round the band's stops by "the VFO's", never stuck on a figure the byte can't hold */
    uint8_t b = 0;
    static const uint16_t go[5] = { 20u, 25u, 30u, 35u, 0u };
    for (unsigned k = 0; k < 5u; k++) { b = Pmr171EepromCal_ChanTurn(two, PWRTAB_K_FM, 0, b, 0, 1, &under); CHECK(wattset_chan_dw(b) == go[k] && (b == 0u || under != 0u)); }
    b = Pmr171EepromCal_ChanTurn(seventy, PWRTAB_K_FM, 1, 0, 0, 1, &under);
    CHECK(wattset_chan_dw(b) == 35u && Pmr171EepromCal_ChanTurn(seventy, PWRTAB_K_FM, 1, b, 0, 1, &under) == 0u);
    CHECK(same(Pmr171EepromCal_ChanText(two, PWRTAB_K_FM, 0, wattset_chan_byte(100), 0, t, sizeof t), "about 4W MAX"));
    /* a tune on a step of its own runs on it; a step set by hand is for every band */
    CHECK(Pmr171EepromCal_VuDw(two) == 25u);
    Pmr171EepromCal_StepForm();
    CHECK(pmr171_vu_w == 0u && pmr171_pwr_w == 0u && Pmr171EepromCal_VuDw(two) == 0u && !Pmr171EepromCal_PwrWOn(two));
    CHECK(set_w(30) == NULL && Pmr171EepromCal_VuDw(two) == 30u && pmr171_pwr_w == 0u && Pmr171EepromCal_PwrSetDw(hf) == 0u);     /* watts there, HF on its step */
    vu_keys = 0, pmr171_vu_w = 0, dial = was, refuse_ok = ok;
}

/* vu-watts-2: on a channel with no power of its own, the knob, a step and a computer act as they do on HF: the VFO's own HF, 2 m and
 * 70 cm figures all come back after it, whatever band the channel is on.  Off a channel each is the VFO's, as before */
static void t_vu_chan(void)
{
    static const uint32_t at[3] = { 146520000u, 446000000u, 14200000u };
    const uint32_t two = at[0], seventy = at[1], was = dial;
    const uint16_t both = 25u | 39u << 8;
    const bool ok = refuse_ok;
    uint8_t form, most;
    char t[40];
    refuse_ok = true, takes = 1, pmr171_pwr_by = 0, pmr171_watt_w = 20u, ts.dmod_mode = DEMOD_FM, pmr171_vu_w = 0, pmr171_vu_chan = 0, vu_keys = 1;
    dial = at[2];
    CHECK(set_w(150) == NULL);
    const uint8_t level = ts.power_level;
    const uint16_t store = pmr171_pwr_store;
    pmr171_vu_w = both;
    for (unsigned k = 0; k < 3u; k++)
        for (unsigned how = 0; how < 4u; how++) {
            dial = at[k], chan_on = 1;
            Pmr171EepromCal_PutForm(level, store);          /* the channel's power "as VFO" */
            CHECK(!pmr171_vu_chan && Pmr171EepromCal_PwrSetDw(dial) == (k == 0u ? 25u : k == 1u ? 39u : 150u));
            will_n = 0;
            if (how == 0u) CHECK(set_w(35) == NULL);
            if (how == 1u) Pmr171EepromCal_StepForm();
            if (how == 2u) CHECK(Pmr171EepromCal_RemotePwrW(35) == NULL && will_n == 1u && will_v == ts.power_level && will_v != level);    /* the link's and CAT's percent: the step beside it goes on the channel */
            if (how == 3u) CHECK(set_w(0) == NULL);
            const uint16_t now = how == 0u || how == 2u ? 35u : 0u;
            CHECK(pmr171_vu_w == both && pmr171_vu_chan == 1u && Pmr171EepromCal_PwrSetDw(dial) == now && Pmr171EepromCal_VuDw(two) == now && pmr171_pwr_w == now);
            /* left by a computer's own move: what it set goes on in the VFO, on V/UHF as that band's alone; a step on every band */
            const uint16_t over = Pmr171EepromCal_VuOver(dial, &form);
            CHECK(over == (now == 0u ? 0u : k == 0u ? (35u | 39u << 8) : k == 1u ? (25u | 35u << 8) : both) && form == (now == 0u || k == 2u));
            Pmr171EepromCal_PutForm(level, store);
            chan_on = 0;
            CHECK(!pmr171_vu_chan && Pmr171EepromCal_VuDw(two) == 25u && Pmr171EepromCal_VuDw(seventy) == 39u && pmr171_pwr_w == 150u && ts.power_level == level);
            CHECK(Pmr171EepromCal_VuOver(dial, &form) == both && form == 1u);    /* nothing set on it */
        }
    /* a figure over the band's top on the channel: held to it when it goes on */
    dial = seventy, chan_on = 1;
    CHECK(set_w(200) == NULL && Pmr171EepromCal_VuOver(seventy, &form) == (25u | 50u << 8) && !form);
    Pmr171EepromCal_PutForm(level, store);
    chan_on = 0;
    /* a keyed move off the channel: the VFO's own figure against the channel's, never the channel's against itself */
    dial = two;
    Pmr171EepromCal_PutChan(wattset_chan_byte(35), 0, store);
    CHECK(Pmr171EepromCal_FormLess(two, level, store) == 1);
    Pmr171EepromCal_PutChan(wattset_chan_byte(20), 0, store);
    CHECK(Pmr171EepromCal_FormLess(two, level, store) == 0 && pmr171_vu_chan);
    Pmr171EepromCal_PutForm(level, store);
    /* off a channel: the computer's figure is the band's, HF's step not sent; in a scan from the VFO the same (no channel applied) */
    will_n = 0;
    CHECK(Pmr171EepromCal_RemotePwrW(30) == NULL && will_n == 1u && will_v == level && ts.power_level == level && pmr171_vu_w == (30u | 39u << 8) && !pmr171_vu_chan);
    /* 0 W, "steps", clears every band's */
    CHECK(set_w(0) == NULL && pmr171_vu_w == 0u && pmr171_pwr_w == 0u && !pmr171_vu_chan);
    /* what counts as a figure: a store over 20 W doesn't, nor an older build's HF watts; a tune on its own step and a beacon run on theirs */
    dial = at[2];
    CHECK(set_w(150) == NULL);
    dial = two, pmr171_vu_w = 201u;
    CHECK(Pmr171EepromCal_VuDw(two) == 150u && (pmr171_vu_w = 200u, Pmr171EepromCal_VuDw(two) == 200u));
    pmr171_vu_w = 0;
    Pmr171EepromCal_PutForm(level, 80u);
    CHECK(pmr171_pwr_w == 80u && !pmr171_pwr_built && Pmr171EepromCal_VuDw(two) == 0u);
    pmr171_vu_w = 25u, tuning = true;
    const uint8_t tl = ts.tune_power_level;
    ts.tune_power_level = 20u;
    CHECK(Pmr171EepromCal_VuDw(two) == 0u && (ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT, Pmr171EepromCal_VuDw(two) == 25u));
    ts.tune_power_level = tl, tuning = false, snd.own = 1;
    CHECK(Pmr171EepromCal_VuDw(two) == 0u && (snd.own = 0, Pmr171EepromCal_VuDw(two) == 25u));
    /* no level read near there: the range, until a key-up has read one; the link's one figure is what the rule aims at */
    uint16_t drive, top;
    dial = 435000000u, pmr171_vu_w = 50u << 8;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "3 to 5W") && !Pmr171EepromCal_VuRaised(dial));
    pmr171_vu_w = 10u << 8;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "3 to 5W") && !Pmr171EepromCal_VuRaised(dial));
    Pmr171EepromCal_LinkDw(dial, &drive, &top);
    CHECK(drive == 30u && top == 50u);
    vu_read = 32u;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 3.2W") && Pmr171EepromCal_VuRaised(dial));
    pmr171_vu_w = 40u << 8, vu_read = 46u;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 4.6W") && !Pmr171EepromCal_VuRaised(dial));
    Pmr171EepromCal_LinkDw(dial, &drive, &top);
    CHECK(drive == 40u && Pmr171EepromCal_KeyedDw(dial, &most) == 50u);
    CHECK(same(Pmr171EepromCal_ChanText(dial, PWRTAB_K_FM, 1, wattset_chan_byte(50), 0, t, sizeof t), "3 to 5W"));
    vu_read = 0;
    /* power range over 1: no step to keep beside watts, so the band runs on steps, and says so */
    const uint8_t rg = pmr171_txcal.range;
    pmr171_txcal.range = 2;
    CHECK(!Pmr171EepromCal_ByWatts(dial) && Pmr171EepromCal_VuDw(dial) == 0u && Pmr171EepromCal_PwrNext(1) == 0u && Pmr171EepromCal_NoWatts(dial) != NULL);
    pmr171_txcal.range = rg;
    CHECK(Pmr171EepromCal_ByWatts(dial) && Pmr171EepromCal_VuDw(dial) == 40u);
    /* vu-watts-3: the Watt protection under what goes out there: the figure and "no TX", never the least; a hold says nothing here */
    vu_read = 32u, pmr171_vu_w = 10u << 8, vu_is_under = 1;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "1W, no TX") && !Pmr171EepromCal_VuRaised(dial));
    vu_is_under = 2;
    CHECK(same(Pmr171EepromCal_PwrText(t, sizeof t), "about 3.2W") && Pmr171EepromCal_VuRaised(dial));
    vu_is_under = 0, vu_read = 0;
    static const struct { uint8_t kind, chip; int as; } ch[] = { { PWRTAB_K_FM, 1, 1 }, { PWRTAB_K_FM, 0, 0 }, { PWRTAB_K_SSB, 0, 2 }, { PWRTAB_K_AM, 0, 2 }, { PWRTAB_K_CW, 0, 2 }, { PWRTAB_K_DIGI, 0, 2 } };
    for (unsigned k = 0; k < sizeof ch / sizeof ch[0]; k++)
        CHECK(Pmr171EepromCal_ChanText(dial, (pwrtab_kind_t)ch[k].kind, ch[k].chip, wattset_chan_byte(30), 0, t, sizeof t) != NULL && vu_asked == ch[k].as);
    vu_keys = 0, pmr171_vu_w = 0, pmr171_vu_chan = 0, dial = was, refuse_ok = ok;
}

#ifndef PROT_FNS
/* full-power: nothing holds the power under what is set without a word: in receive too, for the next key-up */
static void t_held(void)
{
    char t[24], w[16];
    int8_t c;
    uint16_t dw, asked, drive, top;
    const uint32_t was_dial = dial, hz = HZ_20;
    const uint8_t was_by = pmr171_pwr_by, was_watt = pmr171_watt_w, was_step = RadioManagement_PowerStepSet();
    const float was_v = volts;
    dial = hz; pmr171_pwr_by = 0; pmr171_watt_w = 50; pmr171_board.a = 2; volts = 13.8f; cap_now = 0; held = 0; tuning = 0;
    CHECK(set_w(200) == NULL);
    CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_NO && c == 0 && Pmr171EepromCal_HeldWord(w, sizeof w) == NULL && Pmr171EepromCal_HeldStep(25) == 25u);
    (void)Pmr171EepromCal_PwrShow(hz, &dw, &asked);
    const uint16_t full = dw;
    static const uint8_t steps[3] = { 20, 15, 10 };
    for (unsigned i = 0; i < 3u; i++)
    {   /* the heat's three steps, in receive and keyed: the held watts first, the set beside them, and why */
        const uint16_t s = Pmr171EepromCal_StepWatts(hz, tx_kind(), steps[i]);
        held = PMR171_POWER_STEPS - steps[i];
        for (int keyed = 0; keyed < 2; keyed++)
        {
            cap_now = keyed ? steps[i] : 0u;
            const uint8_t by = Pmr171EepromCal_HeldBy(hz, &c);
            CHECK(s != 0u && (s < full ? by == OPROTO_HELD_HEAT && c == 52 : by == OPROTO_HELD_NO && c == 0));
            (void)Pmr171EepromCal_PwrShow(hz, &dw, &asked);
            CHECK(dw == (s < full ? s : full) && (s < full ? asked >= full : asked == 0u));
            CHECK(Pmr171EepromCal_PwrText(t, sizeof t) != NULL && (strchr(t, '(') != NULL) == (s < full));
            Pmr171EepromCal_LinkDw(hz, &drive, &top);
            CHECK(drive == dw && top >= full);
            CHECK(s >= full || same(Pmr171EepromCal_HeldWord(w, sizeof w), "hot 52C"));
            CHECK(Pmr171EepromCal_HeldStep(25) == steps[i] && Pmr171EepromCal_HeldStep(5) == 5u);
        }
        cap_now = 0;
    }
    pa_c = 0; CHECK(same(Pmr171EepromCal_HeldWord(w, sizeof w), "hot")); pa_c = 52;     /* the reading lost while held */
    held_for = (int)TXPR_PA_DUTY;
    CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_LONG && c == 0 && same(Pmr171EepromCal_HeldWord(w, sizeof w), "long TX"));
    held_for = (int)TXPR_HIGH_TEMP;
    CHECK(set_w(10) == NULL && Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_NO);      /* 1 W set: step 10 holds nothing back */
    /* by steps: the step against the one set */
    pmr171_pwr_by = 1; CHECK(RadioManagement_SetPowerStep(25) && Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_HEAT);
    CHECK(RadioManagement_SetPowerStep(10) && Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_NO);
    pmr171_pwr_by = 0; held = 0;
    /* a tune's own power is not held */
    held = PMR171_POWER_STEPS - 10; CHECK(set_w(200) == NULL); tuning = 1;
    CHECK(Pmr171EepromCal_HeldBy(hz, &c) == (ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT ? OPROTO_HELD_NO : OPROTO_HELD_HEAT));
    tuning = 0; held = 0;
    /* the Watt protection under the figure */
    CHECK(set_w(150) == NULL); pmr171_watt_w = 10;
    CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_WATT && same(Pmr171EepromCal_HeldWord(w, sizeof w), "watt limit"));
    pmr171_watt_w = 15; CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_NO);
    pmr171_watt_w = 50;
    /* the supply: the band's most at 11.5 V is less than at 13.8 V; at 13.8 V "MAX" alone says it */
    {
        const uint8_t was_range = pmr171_txcal.range;
        pmr171_txcal.range = 1;
        CHECK(set_w(200) == NULL); volts = 11.5f;
        CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_SUPPLY && same(Pmr171EepromCal_HeldWord(w, sizeof w), "low volts"));
        volts = 13.8f; CHECK(Pmr171EepromCal_HeldBy(hz, &c) == OPROTO_HELD_NO);
        pmr171_txcal.range = was_range;
    }
    {   /* a steady carrier that waits at the edge of a stray-signal range on 17 m: wherever the figure in brackets is there, the reason is too */
        const uint8_t was_mode = ts.dmod_mode;
        unsigned waits = 0, free_ = 0;
        ts.dmod_mode = DEMOD_CW; dial = 18100000u;
        for (uint16_t d = 1; d <= 200u; d++)
        {
            if (set_w(d) != NULL) continue;
            const wattset_show_t k = Pmr171EepromCal_PwrShow(dial, &dw, &asked);
            const uint8_t by = Pmr171EepromCal_HeldBy(dial, &c);
            if (k == WATTSET_SHOW_MOST || k == WATTSET_SHOW_MOST_NEAR) continue;
            CHECK((asked != 0u) == (by == OPROTO_HELD_STRAY));
            if (asked != 0u) { waits++; CHECK(same(Pmr171EepromCal_HeldWord(w, sizeof w), "stray signal")); } else free_++;
        }
        CHECK(waits > 0u && free_ > 0u);
        ts.dmod_mode = was_mode;
    }
    pmr171_watt_w = was_watt; pmr171_pwr_by = was_by; volts = was_v; dial = was_dial; (void)RadioManagement_SetPowerStep(was_step);
}
#endif

int main(int argc, char **argv)
{
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    const int r = pwrtab_row(m, SLOT_40);
    CHECK(m != NULL && r >= 0 && m->store_first == EEPROM_PMR171_PWRTAB);
    if (failures) return 1;
    ts.band = &band_any;                    /* watts-screen: before every test: without it SetPowerStep sets nothing */
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint16_t w[5] = { 20, 80, 180, 320, 500 };
    for (unsigned i = 0; i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack(s[i], w[i]);
    memset(&pmr171_board, 0, sizeof pmr171_board);
    pmr171_board.model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;

    pmr171_pwr_w = 0;                        /* in steps: no watts, no floor in watts */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_40) && at(DEMOD_CW, 20, 14) == 0u);
    pmr171_pwr_w = 39;                       /* 3.9 W */
    CHECK(Pmr171EepromCal_PwrWOn(HZ_40));
    CHECK(at(DEMOD_CW, 20, 14) == 157u);     /* 0.8 x 14 x 14 = 156.8, up */
    CHECK(at(DEMOD_FM, 20, 10) == 80u);
    CHECK(at(DEMOD_USB, 20, 4) == 13u && at(DEMOD_LSB, 20, 4) == 13u);
    CHECK(at(DEMOD_AM, 20, 5) == 20u);       /* AM: its peak, as every mode */
    tuning = true;
    ts.dmod_mode = DEMOD_AM; CHECK(tx_kind() == PWRTAB_K_TUNE);    /* a tune in AM is a plain carrier at TUNE's level */
    CHECK(at(DEMOD_FM, 20, 10) == 80u && at(DEMOD_USB, 20, 10) == 80u);
    tuning = false;
    CHECK(at(DEMOD_CW, 20, 0) == 0u);        /* no floor: Low power on, or a band not measured */

    CHECK(at(DEMOD_CW, 16, 14) == 157u);     /* not where the watt protection refuses that figure as a setting */
    CHECK(at(DEMOD_CW, 15, 14) == 0u);
    CHECK(at(DEMOD_CW, 50, 15) == 180u);     /* nor where the 20 W hold does */
    CHECK(at(DEMOD_CW, 50, 16) == 0u);

    CHECK(Pmr171EepromCal_PwrWFloor(HZ_20, 14) == 0u);                                        /* no points there */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_2M) && Pmr171EepromCal_PwrWFloor(HZ_2M, 14) == 0u);      /* V/UHF: steps */
    pmr171_board.model = pmr171_rfpath_model = 0;                                             /* another model */
    CHECK(!Pmr171EepromCal_PwrWOn(HZ_40) && at(DEMOD_CW, 20, 14) == 0u);
    under_floor();
    tune_limit();
    remeasure();
    built_in();
    FILE *to = argc > 1 ? fopen(argv[1], "w") : NULL;
    CHECK(argc < 2 || to != NULL);
    forms(to);
    CHECK(!to || fclose(to) == 0);
    percent();
    screens();
    measured_bands();
    four_rules();
    carrier_w();
    window_guard();
#ifndef PROT_FNS
    t_held();
#endif
    beacon_power();
    t_vu_watts();
    t_vu_chan();
    printf("pwrfloor glue: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
