/* txrx-switch: every step the TX switch takes, both ways, with the audio clock running and stopped.
 * RadioManagement_SwitchTxRx and RadioManagement_MuteWait as they are built, cut out of radio_management.c (SWITCH),
 * over the whole of pmr171_txswitch_glue.c and its header (GLUE, GLUEH) and the real txswitch, bandfollow and txrefuse.
 * Recorded: the pins PB1 and PA9, both DACs, the expanders, the tuner's code, the waits, the PA bias, the codec and the
 * carrier's steps. The panel simulator can't see these: its step lists are empty.
 * Checked: an unkey with the clock stopped does what a healthy one does, in its order; a key-up with it stopped puts
 * no pin or DAC up, runs the unkey's steps, drops the PTT request and CAT's PTT and says why; the three refusals after Codec_PrepareTx (no clock, a
 * failed step, the band path) set the codec back to receive and ask for the volume again; one before it (TX lock) writes
 * nothing at all. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bandfollow.h"
#include "eepromcal.h"
#include "rfpath.h"
#include "txpolicy.h"
#include "txprotect.h"
#include "txrefuse.h"
#include "txswitch.h"
#include "txcarrier.h"   /* vu-drive: txc_vu_band */
#include "vu_bench.h"

#define PMR171_BOARD 1
#define PMR171_CAT 1

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* an interrupt may come here: test_vubench.c's SysTick, before and after each step */
#ifndef TXRX_IRQ
#define TXRX_IRQ() ((void)0)
#endif

/* ---- the record */
static char rec[4096];
static void step(const char *f, ...)
{
    va_list a;
    const size_t n = strlen(rec);
    va_start(a, f);
    vsnprintf(rec + n, sizeof rec - n, f, a);
    va_end(a);
    TXRX_IRQ();
}
static struct { int pb1, pa9; unsigned dac[3], tuner; uint16_t exp[16]; int guard, wdg, codec; } hw;

/* the muted blocks left, and when, at the run's first write of an unkey's steps (DAC1 to 0): the wait is over by then */
static uint32_t mute_left, mute_read;
static bool mute_seen;
static void mute_at(void);

/* ---- the processor */
typedef struct { int port; } GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed; } GPIO_InitTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
enum { GPIO_MODE_OUTPUT_PP = 1, GPIO_PULLDOWN = 2, GPIO_SPEED_FREQ_LOW = 0 };
static GPIO_TypeDef port_a = { 0 }, port_b = { 1 };
#define PMR171_FULL_TX_HF_PORT (&port_b)
#define PMR171_FULL_TX_HF_PIN  (1u << 1)
#define PMR171_FULL_TX_VU_PORT (&port_a)
#define PMR171_FULL_TX_VU_PIN  (1u << 9)
static void HAL_GPIO_Init(GPIO_TypeDef *p, GPIO_InitTypeDef *g) { (void)p; (void)g; }
static void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pin, GPIO_PinState v)
{
    TXRX_IRQ();
    CHECK((p == &port_b && pin == 1u << 1) || (p == &port_a && pin == 1u << 9), "a pin that is not PB1 or PA9");
    *(p == &port_b ? &hw.pb1 : &hw.pa9) = v == GPIO_PIN_SET;
    step("%s=%d ", p == &port_b ? "PB1" : "PA9", v == GPIO_PIN_SET);
}
typedef struct { const void *Instance; } DAC_HandleTypeDef;
static DAC_HandleTypeDef hdac = { &hw };
enum { DAC_CHANNEL_1, DAC_CHANNEL_2, DAC_ALIGN_8B_R, HAL_OK = 0 };
static int HAL_DAC_SetValue(DAC_HandleTypeDef *h, int ch, int al, uint32_t v)
{
    (void)h; (void)al;
    TXRX_IRQ();
    hw.dac[ch == DAC_CHANNEL_1 ? 1 : 2] = v;
    if (ch == DAC_CHANNEL_1 && v == 0u && !mute_seen) mute_at();
    step("DAC%d=%u ", ch == DAC_CHANNEL_1 ? 1 : 2, (unsigned)v);
    return HAL_OK;
}
#define __DSB() ((void)0)
#define __get_IPSR() 0u

/* ---- the clock: a muted block each ms while the audio interrupt runs; a ms goes by in 4 reads */
static bool stopped;
static uint32_t reads;

/* ---- the radio's state */
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK, TX_AUDIO_MIC = 1, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ, RX_AUDIO_SPKR = 0, VFO_A = 0, VFO_B = 1 };
enum { LED_STATE_OFF, LED_STATE_ON, OSC_TUNE_IMPOSSIBLE = 9 };
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo band_any;
static struct {
    uint8_t txrx_mode, dmod_mode, digital_mode, tx_audio_source, power_level;
    bool cw_text_entry, ptt_req, audio_dac_muting_flag, dvmode;
    volatile uint32_t audio_dac_muting_buffer_count;
    uint32_t txrx_switch_audio_muting_timing, audio_processor_input_mute_counter;
    uint8_t tune_power_level, power_temp, cw_keyer_mode;
    const BandInfo *band;
    struct { uint8_t value, value_old, active_value; } rx_gain[2];
#ifdef TXRX_CARRIER
    uint8_t tune, fm_subaudible_tone_gen_select, cw_offset_mode, cw_lsb;   /* the carrier glue's */
    uint32_t cw_sidetone_freq, flags1, flags2;
    int32_t iq_freq_mode;
    float tx_power_factor;
    struct { float i, q; } tx_adj_gain_var[2];
#endif
} ts = { .band = &band_any, .dmod_mode = DEMOD_USB };
static struct { uint32_t tune_new; } df;
static struct { struct { uint32_t dial_value; } band[2]; } vfo[2];
static bool radioManagement_SwitchTxRx_running;
static int32_t radioManagement_xit_on_air;
static uint8_t tx_by, keyup_by;
static void mute_at(void) { mute_seen = true; mute_left = ts.audio_dac_muting_buffer_count; mute_read = reads; }
static uint32_t HAL_GetTick(void)
{
    if (++reads > 400000u) { printf("FAIL: the switch never ended\n"); exit(1); }
    if (!stopped && reads % 4u == 0u && ts.audio_dac_muting_buffer_count > 0u) ts.audio_dac_muting_buffer_count--;
    return reads / 4u;
}

/* ---- what can fail */
static int fail_exp = -1;       /* the expander write that fails, from 0 */
static bool path_wrong, tx_lock;
static int exp_n, drops, notes;
static uint8_t noted;

/* ---- the glue's own needs */
#define expander_t       sw_exp_t      /* rfpath.h brings the real ones: the record stands in for them */
#define expander_key_set sw_exp_set
#define expander_output  sw_exp_out
typedef struct { int x; } expander_t;
static expander_t pmr171_expanders;
static int expander_key_set(expander_t *e, uint8_t n, uint16_t mask, uint16_t v)
{
    (void)e;
    if (exp_n++ == fail_exp) { step("exp%u:fail ", n); return 1; }
    hw.exp[n & 15u] = (uint16_t)((hw.exp[n & 15u] & ~mask) | v);
    step("exp%u:%04x=%04x ", n, mask, v);
    return EXP_OK;
}
static uint16_t expander_output(const expander_t *e, uint8_t n) { (void)e; return hw.exp[n & 15u]; }
static void Pmr171Expander_WaitMs(uint16_t ms) { step("wait%u ", ms); }
static int Pmr171Tuner_SourceCode(uint8_t v) { hw.tuner = v; step("tuner=%u ", v); return 1; }
static uint8_t pmr171_rfpath_model = TXSW_PMR171;
int pmr171_rfpath_exp2_rx = 0;
static int board_a = 2;   /* bias-offset: the board variant A */
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { memset(v, 0, sizeof *v); v->a = (__typeof__(v->a))board_a; v->b = 6; return 1; }
static txsw_cal_t pmr171_txcal = { .ok = 1u, .range = 1u, .hf_power = 23u, .vu_ok = 1u, .vu_power = 36u };
static uint8_t Pmr171EepromCal_BandIndex(uint32_t hz) { return eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ALL, hz); }
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *o) { (void)o; return Pmr171EepromCal_BandIndex(hz); }
static uint8_t Pmr171EepromCal_Plan(void) { return EEPROMCAL_PLAN_ALL; }
static int Pmr171EepromCal_HfFactor(uint32_t hz, uint8_t s, void *p) { (void)hz; (void)s; (void)p; return 0; }
#ifdef TXRX_FACTOR
#include TXRX_FACTOR
#else
static int vu_row = 1;   /* the V/UHF drive row: 1 this band and mode have one, -1 none, no drive */
static int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t s, float *p) { (void)hz; (void)s; if (p) *p = 0.0005f; return vu_row; }
#endif
static int Pmr171EepromCal_PwrWBad(uint32_t hz) { (void)hz; return 0; }
static int Pmr171EepromCal_PwrTableBad(uint32_t hz) { (void)hz; return 0; }
#ifndef TXRX_CARRIER   /* test_vubench.c: the real carrier glue, after the switch's */
static int vu_narrow = 1;
static int Pmr171TxCarrier_VuNarrow(uint32_t hz) { (void)hz; return vu_narrow; }    /* vu-70-side */
static unsigned Pmr171TxCarrier_Refused(uint32_t hz) { (void)hz; return 0; }
static int vu_held;      /* vu-watts-3: the txpr_reason_t of a hold under what V/UHF needs */
static int Pmr171TxCarrier_VuHeld(uint32_t hz) { (void)hz; return vu_held; }
#else
int Pmr171TxCarrier_VuNarrow(uint32_t hz);
unsigned Pmr171TxCarrier_Refused(uint32_t hz);
int Pmr171TxCarrier_VuHeld(uint32_t hz);
#endif
static void Pmr171TxProtect_Refused(txpr_reason_t r) { (void)r; }
static void CatDriver_DropPtt(void) { drops++; }
static int Board_PttDahLinePressed(void) { return 0; }
static void Pmr171Fault_WdgKeyed(int k) { hw.wdg = k; }
static void Pmr171Fault_KeyedMark(int k) { hw.guard = k; }

#ifdef TXRX_POLICY
txp_mode_t Pmr171TxPolicy_Mode(uint8_t dmod_mode);
#else
static txp_mode_t Pmr171TxPolicy_Mode(uint8_t m) { return m == DEMOD_FM ? TXP_MODE_FM : TXP_MODE_USB; }   /* only V/UHF's mode rule asks */
#endif
#ifdef TXRX_POLICY   /* vu-2m-fix: 2 m shut for its stray signals, as shipped; 10 m and 6 m are test_spur's */
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { return txr_spur_shut(hz); }
#elif defined(TXRX_CARRIER)
int Pmr171TxCarrier_SpurRefused(uint32_t hz);
#else
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { (void)hz; return 0; }   /* test_spur has it */
#endif
#include GLUEH
#include GLUE
#ifdef TXRX_CARRIER
#include TXRX_CARRIER
#endif

/* ---- the switch's own needs: the checks before it all say yes */
static bool RadioManagement_FmRefuse(void) { return false; }
static bool RadioManagement_TunerHoldsKeyUp(bool t, uint32_t hz) { (void)t; (void)hz; return false; }
static bool is_splitmode(void) { return false; }
static bool is_vfo_b(void) { return false; }
static int32_t Pmr171UiKeys_XitHz(void) { return 0; }
static uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
#ifndef TXRX_POLICY   /* test_unknown_board.c: the real policy over the real board check */
static int RadioManagement_ValidateFrequencyForTX(uint32_t hz) { (void)hz; return 0; }
#endif
static bool RadioManagement_IsTxDisabled(void) { return tx_lock; }
#ifndef TXRX_POLICY
#ifdef TXRX_CARRIER    /* test_vubench.c: and the mode rule, last, as the policy asks it */
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m) { return tx_lock ? TXP_REFUSED_TX_LOCK : (txp_result_t)Pmr171TxSwitch_VuModeRefused(hz, m); }
#else
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m) { (void)hz; (void)m; return tx_lock ? TXP_REFUSED_TX_LOCK : TXP_OK; }
#endif
#endif
static int Pmr171TxProtect_KeyUp(void) { return 0; }
static uint8_t pmr171_cw_practice;
enum { PMR171_HELD_IMAGE = 2, PMR171_HELD_BUSY = 3 };
static int Pmr171Fault_TxHeld(void) { return 0; }
static int Pmr171ChanUi_TxOff(void) { return 0; }
#ifndef TXRX_CARRIER
static int Pmr171TxCarrier_Faulted(void) { return 0; }
static int Pmr171TxCarrier_IfRefused(uint32_t hz) { (void)hz; return 0; }
static int Pmr171TxCarrier_FmHiRefused(uint32_t hz) { (void)hz; return 0; }
static int Pmr171TxCarrier_FmIqRefused(uint32_t hz) { (void)hz; return 0; }   /* fix-318-4 */
static uint8_t Pmr171TxCarrier_VuNo(uint32_t hz) { (void)hz; return 0; }
#endif
static int Pmr171EepromCal_CouplingHeld(uint32_t hz) { (void)hz; return 1; }
static int Pmr171Hop_TxRefuse(void) { return 0; }
enum { PMR171_CRYPT_NO_VOICE, PMR171_CRYPT_NO_DIGI };
static int Pmr171Crypt_ClearRefuse(int w) { (void)w; return 0; }
static void Pmr171TxRefuse_Note(uint8_t why) { notes++; noted = why; }
static bool is_demod_psk(void) { return false; }
static void Psk_Modulator_PrepareTx(void) { }
static void CwGen_TxEnds(void) { }
static void CwGen_TxOff(void) { }
static void RadioManagement_DisablePaBias(void) { step("bias0 "); }
volatile uint8_t pmr171_own_src;
static void own_seen(int prepare);
static void Codec_PrepareTx(uint8_t m) { (void)m; own_seen(1); hw.codec = -1; step("codec:prepare "); }
static void Codec_SwitchTxRxMode(uint8_t m) { if (m == TRX_MODE_TX) own_seen(0); hw.codec = m; step("codec:%s ", m == TRX_MODE_TX ? "TX" : "RX"); }
static void Board_RedLed(int s) { (void)s; }
static void Board_GreenLed(int s) { (void)s; }
static void Board_EnableTXSignalPath(bool on) { (void)on; }
static uint32_t RadioManagement_Pmr171SignalHz(uint32_t hz, uint8_t m) { (void)m; return hz; }
static uint32_t Pmr171RfPath_AppliedHz(void) { return df.tune_new; }
static uint32_t RadioManagement_Pmr171ApplyPath(uint32_t hz) { return hz; }
static void RadioManagement_Pmr171RxTune(void) { step("rxtune "); }
#ifndef TXRX_CARRIER
static void Pmr171TxCarrier_Unkey(int n) { step("carrier:rx%d ", n); }
static int Pmr171TxCarrier_Key(uint32_t hz) { (void)hz; step("carrier:tx "); return path_wrong; }
static void Pmr171TxCarrier_Abort(void (*tune)(void)) { step("carrier:abort "); tune(); }
#endif
static void RadioManagement_ChangeFrequency(bool f, uint32_t hz, uint8_t m) { (void)f; (void)hz; step("freq:%s ", m == TRX_MODE_TX ? "TX" : "RX"); }
static const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return &band_any; }
#ifndef TXRX_FACTOR
static bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t l) { (void)b; (void)l; return true; }
#endif
static void AudioManagement_SetSidetoneForDemodMode(uint8_t m, bool t) { (void)m; (void)t; }
static void Pmr171TxProtect_DriveOn(void) { step("watch "); }

/* own-source: what the switch decided when each codec call came; own_ret: the glue's answer now */
static uint8_t own_ret;
static int own_asks, own_prepare = -1, own_codec = -1;
static uint8_t Pmr171Ft8_OwnKeyUp(void) { own_asks++; return own_ret; }
static void own_seen(int prepare) { *(prepare ? &own_prepare : &own_codec) = pmr171_own_src; }
#include SWITCH

#ifndef TXRX_POLICY
static bool own_tune;
/* ---- one run */
static uint32_t took;
static void run(uint8_t to, bool stop_clock, char *log)
{
    rec[0] = 0;
    exp_n = drops = notes = 0; noted = 0;
    stopped = stop_clock;
    const uint32_t t0 = reads;
    mute_seen = false; mute_left = mute_read = 0;
    tx_by = TXSW_BY_LINE;
    RadioManagement_SwitchTxRx(to, own_tune);
    took = (reads - t0) / 4u;
    mute_read = (mute_read - t0) / 4u;
    stopped = false;
    ts.audio_dac_muting_buffer_count = 0;
    if (log) snprintf(log, sizeof rec, "%s", rec);
}
static bool tx_dead(void) { return hw.pb1 == 0 && hw.pa9 == 0 && hw.dac[1] == 0 && hw.dac[2] == 0 && !hw.guard && !hw.wdg; }
static const char *at(const char *log, const char *what) { const char *p = strstr(log, what); return p ? p : log + strlen(log); }

static void one(uint32_t hz, uint8_t mode)
{
    static char key[sizeof rec], unkey[sizeof rec], log[sizeof rec], off[sizeof rec];
    df.tune_new = hz;
    ts.dmod_mode = mode;
    ts.rx_gain[RX_AUDIO_SPKR].value = ts.rx_gain[RX_AUDIO_SPKR].value_old = 12;

    /* healthy, there and back: what every other run is compared with */
    run(TRX_MODE_TX, false, key);
    CHECK(ts.txrx_mode == TRX_MODE_TX && !notes, "%u: keyed (mode %u, reason %u)", hz, ts.txrx_mode, noted);
    CHECK((hw.pb1 || hw.pa9) && (hw.dac[1] || hw.dac[2]) && hw.guard && hw.wdg && hw.codec == TRX_MODE_TX, "%u: a pin, a DAC, the guards, the codec: %s", hz, key);
    CHECK(at(key, "bias0") < at(key, "codec:prepare") && at(key, "codec:prepare") < at(key, "=1 ") && at(key, "=1 ") < at(key, "carrier:tx")
          && at(key, "carrier:tx") < at(key, "codec:TX") && at(key, "codec:TX") < at(key, "DAC") && at(key, "DAC") < at(key, "watch"),
          "%u: the key-up's order: %s", hz, key);
    run(TRX_MODE_RX, false, unkey);
    CHECK(ts.txrx_mode == TRX_MODE_RX && tx_dead() && hw.codec == TRX_MODE_RX, "%u: unkeyed: %s", hz, unkey);
    CHECK(mute_seen && mute_left == 0u, "%u: the unkey's pins and DACs after the muted blocks (%u left)", hz, mute_left);
    CHECK(at(unkey, "carrier:rx0") < at(unkey, "freq:RX") && at(unkey, "freq:RX") < at(unkey, "carrier:rx1") && *at(unkey, "carrier:rx1"),
          "%u: the Si5351's receive frequency before the change, the BK4819 after it: %s", hz, unkey);
    CHECK(at(unkey, "bias0") < at(unkey, "carrier:rx0") && at(unkey, "carrier:rx1") < at(unkey, "DAC1=0") && at(unkey, "DAC1=0") < at(unkey, "PB1=0")
          && at(unkey, "PB1=0") < at(unkey, "PA9=0") && at(unkey, "PA9=0") < at(unkey, "codec:RX") && *at(unkey, "codec:RX"), "%u: the unkey's order: %s", hz, unkey);
    /* its pins, DACs, expanders and waits: from the first DAC to the codec */
    snprintf(off, sizeof off, "%.*s", (int)(at(unkey, "codec:RX") - at(unkey, "DAC1=0")), at(unkey, "DAC1=0"));
    CHECK(took < 10u, "%u: no wait past the muted blocks (%u ms)", hz, took);
    const uint8_t old = ts.rx_gain[RX_AUDIO_SPKR].value_old;
    CHECK(old == 12, "%u: a TX to RX change leaves the volume to the UI", hz);
    __typeof__(hw) rest = hw;

    /* keyed, the clock stops, unkeyed: the same steps in the same order, 21 ms late */
    run(TRX_MODE_TX, false, log);
    CHECK(!strcmp(log, key), "%u: a second key-up does the same: %s", hz, log);
    run(TRX_MODE_RX, true, log);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !strcmp(log, unkey), "%u: unkeyed with the clock stopped: %s\n  healthy: %s", hz, log, unkey);
    CHECK(!memcmp(&hw, &rest, sizeof hw) && !ts.audio_dac_muting_flag, "%u: the pins, DACs and expanders as after a healthy unkey", hz);
    CHECK(took >= 20u && took <= 25u, "%u: after the wait's limit (%u ms)", hz, took);
    CHECK(mute_seen && mute_read >= 20u, "%u: the pins and DACs after that limit too (%u ms)", hz, mute_read);

    /* the three refusals after Codec_PrepareTx */
    enum { NO_CLOCK, STEP, PATH };
    for (int k = NO_CLOCK; k <= PATH; k++)
    {
        static const char *const name[] = { "no audio clock", "a failed step", "the band path or the carrier" };
        if (k == STEP && !strstr(key, "exp")) continue;
        ts.ptt_req = true;
        ts.rx_gain[RX_AUDIO_SPKR].value_old = ts.rx_gain[RX_AUDIO_SPKR].value;
        fail_exp = k == STEP ? 0 : -1;
        path_wrong = k == PATH;
        own_ret = true;
        run(TRX_MODE_TX, k == NO_CLOCK, log);
        own_ret = false;
        fail_exp = -1;
        CHECK(!pmr171_own_src && own_prepare == 1, "%u, %s: an own send refused leaves the source its own", hz, name[k]);
        path_wrong = false;
        CHECK(ts.txrx_mode == TRX_MODE_RX && notes == 1 && noted == (k == NO_CLOCK ? TXR_NO_CLOCK : TXR_SWITCH_FAILED), "%u, %s: refused, mode %u, %d notes, reason %u",
              hz, name[k], ts.txrx_mode, notes, noted);
        CHECK(!ts.ptt_req && drops >= 1, "%u, %s: the PTT request %d, CAT's PTT dropped %d times", hz, name[k], ts.ptt_req, drops);
        CHECK(tx_dead() && !memcmp(hw.exp, rest.exp, sizeof hw.exp) && !ts.audio_dac_muting_flag, "%u, %s: nothing left on: %s", hz, name[k], log);
        if (k == NO_CLOCK)
            CHECK(!strstr(log, "=1 ") && !strstr(log, "carrier:tx") && took >= 20u && took <= 50u,
                  "%u, %s: refused before the first step, after %u ms: %s", hz, name[k], took, log);
        CHECK(*off && strstr(log, off), "%u, %s: the unkey's own steps: %s", hz, name[k], log);
        CHECK(hw.codec == TRX_MODE_RX, "%u, %s: the codec back to receive: %s", hz, name[k], log);
        CHECK(ts.rx_gain[RX_AUDIO_SPKR].value_old != ts.rx_gain[RX_AUDIO_SPKR].value, "%u, %s: the volume asked for again", hz, name[k]);
    }
    /* TX lock: refused before Codec_PrepareTx, so the receiver plays on: no write to the codec, the volume as it was */
    ts.rx_gain[RX_AUDIO_SPKR].value_old = ts.rx_gain[RX_AUDIO_SPKR].value;
    tx_lock = true;
    run(TRX_MODE_TX, false, log);
    tx_lock = false;
    CHECK(ts.txrx_mode == TRX_MODE_RX && notes == 1 && noted == txr_from_txp(TXP_REFUSED_TX_LOCK), "%u, TX lock: refused, %d notes, reason %u", hz, notes, noted);
    CHECK(!strstr(log, "codec:"), "%u, TX lock: the codec not touched: %s", hz, log);
    CHECK(ts.rx_gain[RX_AUDIO_SPKR].value_old == ts.rx_gain[RX_AUDIO_SPKR].value, "%u, TX lock: nor the volume", hz);
    CHECK(tx_dead() && !strstr(log, "=1 ") && !strstr(log, "carrier:tx"), "%u, TX lock: nothing on: %s", hz, log);
    /* and the next key-up is a healthy one */
    ts.rx_gain[RX_AUDIO_SPKR].value_old = 12;
    run(TRX_MODE_TX, false, log);
    CHECK(ts.txrx_mode == TRX_MODE_TX && !strcmp(log, key), "%u: keys again as before: %s", hz, log);
    run(TRX_MODE_RX, false, NULL);
}

/* bias-offset: channel 2 at the key-up and the whole unkey, by the developer row (dev: 0 off, 1 half, 2 full; a build
 * without the row runs 0 alone). made-up calibration: 80 m's value well above 17 and 10 m's */
static unsigned bias_key(uint32_t hz, unsigned dev, char *key, char *unkey)
{
#ifdef PMR171_DEV_BIAS
    pmr171_dev_bias = (uint8_t)dev;
#else
    (void)dev;
#endif
    df.tune_new = hz;
    run(TRX_MODE_TX, false, key);
    CHECK(ts.txrx_mode == TRX_MODE_TX && !notes, "%u, bias %u: keyed", hz, dev);
    const unsigned v = hw.dac[2];
#ifdef PMR171_DEV_BIAS
    pmr171_dev_bias = (uint8_t)(2u - dev);   /* a change while keyed: read at the next key-up alone */
#endif
    CHECK(hw.dac[2] == v, "%u: the row moves nothing while keyed", hz);
    run(TRX_MODE_RX, false, unkey);
    CHECK(tx_dead(), "%u, bias %u: unkeyed", hz, dev);
    return v;
}
static void bias_offset(void)
{
    static char k0[sizeof rec], u0[sizeof rec];
#ifdef PMR171_DEV_BIAS
    static char k[sizeof rec], u[sizeof rec];
#endif
    static const uint32_t hz[] = { 1900000u, 3600000u, 5350000u, 7100000u, 10120000u, 14200000u, 18100000u, 21200000u, 24900000u, 28500000u, 50100000u };
    const txsw_cal_t kept = pmr171_txcal;
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) pmr171_txcal.trim[i] = (uint8_t)(i == TXSW_BI_80M ? 150u : 70u + i);
    for (unsigned on = 0; on < 3u; on++)                    /* the board in the table, another variant, range 0 */
        for (unsigned f = 0; f < sizeof hz / sizeof hz[0]; f++)
        {
            board_a = on == 1u ? 3 : 2;
            pmr171_txcal.range = on == 2u ? 0u : 1u;
            const unsigned own = bias_key(hz[f], 0u, k0, u0);
            txsw_op_t o[TXSW_MAX_OPS];
            const uint8_t bi = Pmr171EepromCal_BandIndex(hz[f]);
            CHECK(txsw_drive_cal(txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT), hz[f], bi, &pmr171_txcal, o) == 4u && o[3].v == own,
                  "%u: the row off, the table alone: the band's own", hz[f]);
#ifdef PMR171_DEV_BIAS
            const unsigned e80 = bias_key(3600000u, 0u, k, u), top = e80 < 2u * own ? e80 : 2u * own;   /* never over twice the band's own */
            const int row = on == 0u && (bi == 6u || bi == 9u);
            const unsigned half = bias_key(hz[f], 1u, k, u);
            CHECK(half == (row ? own + (top - own) / 2u : own) && !strcmp(u, u0), "%u: half %u, own %u, 80 m %u; the unkey the same", hz[f], half, own, e80);
            const unsigned full = bias_key(hz[f], 2u, k, u);
            CHECK(full == (row ? top : own) && !strcmp(u, u0), "%u: full %u, own %u, 80 m %u; the unkey the same", hz[f], full, own, e80);
            CHECK(row ? top > own && strcmp(k, k0) : !strcmp(k, k0), "%u: the key-up's own steps", hz[f]);
            pmr171_dev_bias = 3u;   /* never a value of the row: the table alone */
            df.tune_new = hz[f];
            run(TRX_MODE_TX, false, k);
            CHECK(!strcmp(k, k0), "%u: a value the row can't have: the band's own", hz[f]);
            run(TRX_MODE_RX, false, u);
            pmr171_dev_bias = 0u;
#endif
        }
    board_a = 2;
    pmr171_txcal = kept;
}

/* digi-tx: the speaker amp (expander 0, bit 3) keyed: off in USB and in plain DIGI, which both go out translated, left on
 * with RTTY or PSK, which have a sidetone; and on again after each */
static void speaker(uint32_t hz)
{
    static const struct { uint8_t mode; bool dv, on; } t[] = {
        { DEMOD_USB, false, false }, { DEMOD_DIGI, false, false }, { DEMOD_DIGI, true, true } };
    df.tune_new = hz;
    for (unsigned k = 0; k < sizeof t / sizeof t[0]; k++) {
        hw.exp[0] |= 1u << 3;
        ts.dmod_mode = t[k].mode; ts.dvmode = t[k].dv;
        run(TRX_MODE_TX, false, NULL);
        CHECK(ts.txrx_mode == TRX_MODE_TX && ((hw.exp[0] >> 3) & 1u) == t[k].on, "mode %u, codec %d: the speaker amp keyed %u", t[k].mode, t[k].dv, (hw.exp[0] >> 3) & 1u);
        run(TRX_MODE_RX, false, NULL);
        CHECK((hw.exp[0] >> 3) & 1u, "mode %u, codec %d: the speaker amp off after the unkey", t[k].mode, t[k].dv);
    }
    ts.dmod_mode = DEMOD_USB; ts.dvmode = false;
}

/* own-source: a key-up is the radio's own send's from before the codec is set until receive is back, asked for once; what the
 * glue says later in the key-up changes nothing, and a voice key-up or TUNE stays what it is */
static void own_source(uint32_t hz)
{
    df.tune_new = hz;
    ts.dmod_mode = DEMOD_USB;
    for (int k = 0; k < 6; k++) {            /* the voice's, a send's, the picture's */
        const uint8_t own = (uint8_t)(k % 3);
        const bool tune = k > 2;
        own_ret = own; own_asks = 0; own_prepare = own_codec = -1;
        own_tune = tune;
        run(TRX_MODE_TX, false, NULL);
        own_tune = false;
        const int want = tune ? 0 : own;
        CHECK(ts.txrx_mode == TRX_MODE_TX && own_prepare == want && own_codec == want && pmr171_own_src == want && own_asks <= 1,
              "own %d, tune %d: %d at the codec's first step, %d at its last, %u keyed, asked %d times", own, tune, own_prepare, own_codec, pmr171_own_src, own_asks);
        own_ret = !own;
        own_tune = tune;
        run(TRX_MODE_TX, false, NULL);
        own_tune = false;
        CHECK(pmr171_own_src == want, "own %d, tune %d: changed in the key-up", own, tune);
        run(TRX_MODE_RX, false, NULL);
        CHECK(ts.txrx_mode == TRX_MODE_RX && !pmr171_own_src, "own %d, tune %d: still held in receive", own, tune);
    }
    own_ret = false;
}

#if (PMR171_VU_OPEN & 5) == 5 || (defined(PMR171_VU_CONFIRM) && PMR171_VU_CONFIRM)
static const int vu_on = 1;
#else
static const int vu_on = 0;
#endif

int main(void)
{
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) pmr171_txcal.trim[i] = (uint8_t)(90u + i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++) pmr171_txcal.level[i] = (uint8_t)(40u + 3u * i);
    static const uint32_t hz[] = { 1900000u, 7100000u, 14200000u, 28500000u, 50100000u, 145000000u, 435000000u };
    static const uint8_t mode[] = { DEMOD_USB, DEMOD_CW, DEMOD_FM };
    unsigned vu = 0;
    df.tune_new = hz[1];            /* the first key-up of all also sets the two pins up, low */
    run(TRX_MODE_TX, false, NULL);
    run(TRX_MODE_RX, false, NULL);
    own_source(hz[2]);
    for (unsigned f = 0; f < sizeof hz / sizeof hz[0]; f++)
    {
        const int vu_keys = hz[f] > 100000000u && !Pmr171TxSwitch_VuRefused(hz[f]);     /* vu-open: only test_txrxswitch_on's switch lets one */
        CHECK((Pmr171TxSwitch_VuLeastW(hz[f]) > 0.0f) == vu_keys, "%u Hz: least watts where nothing keys\n", (unsigned)hz[f]);     /* vu-join: none where V/UHF isn't keyed: the Power row says no watts there */
        if (Pmr171TxSwitch_VuRefused(hz[f])) { vu++; continue; }   /* its drive not confirmed in this image: never keys */
        for (unsigned m = 0; m < sizeof mode; m++) one(hz[f], mode[m]);
    }
#ifndef TXRX_CARRIER    /* not run in test_vubench.c, whose glue has its own sound and holds */
    /* vu-70-mend: the drive row is the sound's: with 70 cm's IF rows ready (test_txrxswitch_70) narrow FM's and the rest's differ */
    static const uint32_t in70[] = { 430010000u, 431999990u, 432000000u, 440000000u, 446000000u, 449990000u };
    for (unsigned k = 0; k < 12u; k++)
    {
        const uint32_t f = in70[k % 6u];
        const int low = f < VU70_HZ_CHIP;     /* vu-last-mends: narrow FM by the IF path too, or shut */
        rfp_variant_t v;
        vu_narrow = k < 6u;
        CHECK(Pmr171RfPath_GetVariant(&v), "the board's variant");
        const txc_vu_t *b = vu_rule(f);
#ifdef VU70_ON
        const uint8_t path = vu_narrow && !low ? TXC_VU_CHIP : TXC_VU_IF;
        const int may = 1;
#else
        const uint8_t path = low ? TXC_VU_IF : TXC_VU_CHIP;
        const int may = !low;
#endif
        CHECK(b != NULL && b == txc_vu_row(pmr171_rfpath_model, v.a, f, vu_narrow) && b->path == path && vu_ready(f) == may, "%u Hz, narrow FM %d: its own row\n", (unsigned)f, vu_narrow);
        /* vu-open: with the switch at 0 all are refused and this proves nothing; test_txrxswitch_on has it at 1 */
        CHECK(Pmr171TxSwitch_VuRefused(f) == (vu_on ? !may : 1), "%u Hz: refused, 57: %d\n", (unsigned)f, Pmr171TxSwitch_VuRefused(f));
    }
    vu_narrow = 1;
#endif
    /* vu-watts: the sweep's lock, through the glue */
    CHECK(Pmr171TxSwitch_VuSweepRefused(144000000u, 148000000u) == 1 && Pmr171TxSwitch_VuSweepRefused(430000000u, 450000000u) == 1
          && Pmr171TxSwitch_VuSweepRefused(50000000u, 144000000u) == 1 && Pmr171TxSwitch_VuSweepRefused(1800000u, 54000000u) == 0, "the SWR sweep on 2 m and 70 cm refused, HF not\n");
    speaker(hz[1]);
#ifdef PMR171_DEV_BIAS
    CHECK(pmr171_dev_bias == 0u, "the developer row is off at start");
#endif
    bias_offset();
#ifndef TXRX_CARRIER
    /* vu-watts-3: V/UHF held under the least it is keyed at: the key-up's refusal, by the protection's own reason */
    CHECK(Pmr171TxSwitch_KeyUpRefused(14200000u) == 0, "not held: may key");
    vu_held = (int)TXPR_PA_DUTY;
    CHECK(Pmr171TxSwitch_KeyUpRefused(14200000u) == (int)TXPR_PA_DUTY, "held: refused for it");
    vu_held = 0;
#endif
    printf("txrxswitch: %d checks, %d failed, %u of %u frequencies refused\n", checks, fails, vu, (unsigned)(sizeof hz / sizeof hz[0]));
    return fails != 0;
}
#endif
