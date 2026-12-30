/* SPDX-License-Identifier: GPL-3.0-or-later
 * spur-guard: no TX from 28.0 to 29.7 MHz, nor from 50.0 to 54.0 MHz, in any mode, with the "10 m and 6 m TX"
 * row off. The fork's own text, cut out by the Makefile: every Request_TxOn* (the PTT lines, the paddle, CAT with RTS
 * and DTR, VOX, a keyboard, and the one the links, Bluetooth and the apps' sends use), the main loop's request, the
 * tune, and SwitchTxRx from split and XIT to the refusal's note, over the whole tx-carrier glue. The Makefile
 * checks that nothing else in the fork switches to TX, and that the store's row starts off.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "rfpath.h"
#include GLUE_SRC
volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
static uint8_t own_send;   /* one of the radio's own digital sends has asked for TX */
static uint8_t Pmr171Ft8_OwnKeyUp(void) { return own_send; }
#include "txpolicy.h"
#include "txprotect.h"
#define PMR171_BOARD 1
#define PMR171_CAT 1

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the glue's world, as test_txc_glue's */
stub_ts_t ts;
int Pmr171EepromCal_BkCal(int32_t *c) { *c = 0; return 0; }
static uint8_t plan_v = EEPROMCAL_PLAN_ITU2;      /* vu-70fm-rest: 70 cm asks for a region first */
uint8_t Pmr171EepromCal_Plan(void) { return plan_v; }
uint8_t Pmr171EepromCal_BandIndex(uint32_t hz) { (void)hz; return 5; }
uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *other) { (void)hz; (void)other; return 5; }
int Pmr171EepromCal_FmPaLevel(uint8_t band) { (void)band; return 3; }
uint8_t RadioManagement_PowerStepSet(void) { return 5; }
uint8_t RadioManagement_PowerStepUse(uint8_t set) { return set; }
uint8_t RadioManagement_PowerStep(void) { return 5; }
float Pmr171EepromCal_LoopTargetW(float step_w, float max_w) { (void)max_w; return step_w; }
uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap) { return step_cap; }
int Pmr171EepromCal_LoopFit(void) { return 0; }
int Pmr171EepromCal_TxIf(uint32_t *hz) { *hz = 58500000u; return 0; }   /* made up */
static int var_ok = 1;
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { memset(v, 0, sizeof *v); v->a = 2; v->b = 6; return var_ok; }
bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t g) { (void)d; (void)g; return false; }
void HAL_Delay(uint32_t ms) { (void)ms; }
void Pmr171Pll_DelayUs(uint32_t us) { (void)us; }
uint32_t HAL_GetTick(void) { return 0u; }   /* vu-2m-drive */
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len) { (void)reg; (void)val; (void)len; return 0; }
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t v, int keyed) { (void)reg; (void)v; (void)keyed; return 0; }
uint8_t Pmr171TxSwitch_Model(void) { return 6; }   /* fix-318: the PMR-171 */
#ifndef VU_WAYS   /* test_vu_ways.c has the real ones */
int Pmr171TxSwitch_VuKeyed(uint32_t hz) { (void)hz; return 0; }
int Pmr171TxSwitch_VuPath(uint32_t hz) { (void)hz; return 0; }
#endif
uint16_t Pmr171EepromCal_VuDw(uint32_t hz) { (void)hz; return 0u; }     /* vu-watts: V/UHF only */
uint8_t RadioManagement_PowerCap(void) { return 0u; }
int Pmr171TxProtect_LevelHeld(void) { return 0; }
uint8_t Pmr171TxProtect_WattLimit(uint32_t hz) { (void)hz; return 0; }     /* vu-watts-3: no V/UHF key-up here */
int Pmr171TxProtect_HeldFor(void) { return 0; }
bool RadioManagement_Tuning(void) { return false; }
#ifndef VU_WAYS
float Pmr171TxSwitch_VuLeastW(uint32_t hz) { (void)hz; return 0.0f; }   /* vu-join: V/UHF only, as the next */
#endif
void Pmr171TxSwitch_PinsLow(void) { }
void Pmr171AmLin_Power(void) { }
int Pmr171TxSwitch_HfKeyed(uint32_t hz) { return hz < 60000000u; }
int Pmr171TxSwitch_Other(const txsw_op_t *o) { (void)o; return 0; }
unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops) { (void)ops; return 0; }
unsigned Pmr171TxSwitch_Run(const txsw_op_t *ops, unsigned n, int stop) { (void)ops; (void)stop; return n; }
int32_t AudioDriver_GetTranslateFreq(void) { return -12000; }
void FreqShift(float *i, float *q, size_t n, int32_t s) { (void)i; (void)q; (void)n; (void)s; }

/* the switch's world: every other check says yes */
enum { VFO_A, VFO_B };
typedef struct { uint8_t band_mode; } BandInfo;
static struct { struct { uint32_t dial_value; } band[1]; } vfo[2];
static struct { uint32_t tune_new; } df;
static bool split, on_b, tx_disabled;
static int32_t xit, radioManagement_xit_on_air;
static int notes, drops, keyups;
static uint8_t noted;
static uint32_t keyed_hz;
static bool is_splitmode(void) { return split; }
static bool is_vfo_b(void) { return on_b; }
static int32_t Pmr171UiKeys_XitHz(void) { return xit; }
static uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
#define OSC_TUNE_IMPOSSIBLE 0
static int RadioManagement_ValidateFrequencyForTX(uint32_t hz) { (void)hz; return 1; }
static bool RadioManagement_IsTxDisabled(void) { return tx_disabled; }
#ifndef VU_WAYS
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
#else
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m);
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m);
#endif
static int Pmr171TxProtect_KeyUp(void) { return TXPR_OK; }
#ifndef VU_WAYS
static int Pmr171TxSwitch_VuRefused(uint32_t hz) { (void)hz; return 0; }
#else
static int Pmr171TxSwitch_VuRefused(uint32_t hz);
#endif
/* #333's checks in the same text: none of them refuses or holds here */
#ifndef VU_WAYS
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { (void)hz; (void)dmod; return 0; }
#else
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod);
#endif
static bool RadioManagement_TunerHoldsKeyUp(bool tune_mode, uint32_t hz) { (void)tune_mode; (void)hz; return false; }
static bool radioManagement_SwitchTxRx_running;
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }
#ifndef VU_WAYS
static int Pmr171EepromCal_CouplingHeld(uint32_t hz) { (void)hz; return 1; }
#else
static int Pmr171EepromCal_CouplingHeld(uint32_t hz);
#endif
static int Pmr171TxSwitch_KeyUpRefused(uint32_t hz) { (void)hz; return 0; }
static int Pmr171Hop_TxRefuse(void) { return 0; }
static int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; return 0; }
#define PMR171_CRYPT_NO_DIGI "Crypt: no digi"
enum { PMR171_HELD_IMAGE = 2, PMR171_HELD_BUSY = 3 };
static int Pmr171Fault_TxHeld(void) { return 0; }
static int Pmr171ChanUi_TxOff(void) { return 0; }
static int Pmr171ChanUi_KeyUpWait(void) { return 0; }
static const int pmr171_cw_practice = 0;
static void CatDriver_DropPtt(void) { drops++; }
static void Pmr171TxRefuse_Note(uint8_t r) { notes++; noted = r; }

/* RadioManagement_SwitchTxRx, from split's VFO to the note; a switch the checks allow keys */
static void RadioManagement_SwitchTxRx(uint8_t txrx_mode, bool tune_mode)
{
    uint32_t tune_new, rx_dial = df.tune_new;
    bool tx_ok = false, tx_pa_disabled = false;
    (void)tune_mode;
#include HEAD
    }   /* the cut ends inside the key-up's block */
    (void)rx_dial; (void)tx_pa_disabled;
    if (tx_ok) { keyups++; keyed_hz = tune_new; }
    ts.txrx_mode = tx_ok ? txrx_mode : TRX_MODE_RX;
}

/* the tune */
static bool RadioManagement_FmRefuse(void) { return false; }
static void Pmr171PttStop_TuneKeyUp(bool on) { (void)on; }
static const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return NULL; }
static bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t lvl) { (void)b; ts.power_level = lvl; return true; }
#define DEMOD_SAM 6
#include RMTUNE

/* the requests and the main loop's pass */
static volatile uint32_t tx_offs;   /* radio_management.c's count */
static bool tx_refused, kbd_tx;
static volatile bool line_tx;
static volatile uint8_t tx_by;
#define CW_KEYER_MODE_STRAIGHT 5
static bool RadioManagement_TxStale(void) { return false; }
static uint32_t __get_IPSR(void) { return 0; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t v) { (void)v; }
static void __disable_irq(void) { }
static bool pttpin_line_tx(bool line, bool tx, bool req) { (void)tx; (void)req; return line; }
static int Pmr171Tuner_KeyWaiting(void) { return 0; }
static bool Board_PttDahLinePressed(void) { return true; }
static bool CwGen_KeysKept(void) { return false; }
static bool CwGen_KeptMoved(void) { return false; }
static void CwGen_DropKept(void) { }
void RadioManagement_Request_TxOn(void);
#include REQS
static void pass(void)
{
#include REQ
    if (ts.txrx_mode == TRX_MODE_RX && refused) CatDriver_DropPtt();
}
static void by_line(void) { RadioManagement_Request_TxOnLine(); }
static void by_paddle(void) { RadioManagement_Request_TxOnPaddle(); }
static void by_cat(void) { (void)RadioManagement_Request_TxOnCat(); }
static void by_vox(void) { RadioManagement_Request_TxOnVox(); }
static void by_kbd(void) { RadioManagement_Request_TxOnKeyboard(); }
static void by_other(void) { RadioManagement_Request_TxOn(); }

static void set(uint8_t mode, bool wide)
{
    static const struct stub_band b0;
    memset(&ts, 0, sizeof ts);
    ts.band = &b0;
    ts.dmod_mode = mode;
    ts.flags2 = wide ? FLAGS2_FM_MODE_DEVIATION_5KHZ : 0u;
    ts.iq_freq_mode = 4;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    split = on_b = false; xit = radioManagement_xit_on_air = 0;
    notes = drops = keyups = 0; noted = 0; keyed_hz = 0;
}
/* one key-up at hz: 1 keyed, 0 refused as TXR_SPUR, -1 anything else */
static int key_by(void (*ask)(void), uint32_t hz)
{
    df.tune_new = hz;
    ask();
    pass();
    const bool tx = ts.txrx_mode == TRX_MODE_TX;
    const int r = tx && keyups == 1 && notes == 0 ? 1
                : !tx && keyups == 0 && notes == 1 && noted == TXR_SPUR && drops > 0 && !ts.ptt_req ? 0 : -1;
    ts.txrx_mode = TRX_MODE_RX;
    notes = drops = keyups = 0;
    return r;
}

#ifndef VU_WAYS
int Pmr171Aprs_Sound(void) { return 0; }
int Pmr171Keyer_Sound(void) { return 0; }
int main(void)
{
    static const struct { uint32_t hz; int in; } edge[] = {
        { 27999000u, 0 }, { 27999999u, 0 }, { 28000000u, 1 }, { 29700000u, 1 }, { 29700001u, 0 }, { 29701000u, 0 },
        { 49999000u, 0 }, { 50000000u, 1 }, { 54000000u, 1 }, { 54001000u, 0 }, { 24950000u, 0 }, { 14200000u, 0 },
        { 144000000u, 2 }, { 146520000u, 2 }, { 148000000u, 2 } };      /* 2: 2 m, refused with the row on too */
    static const struct { uint8_t mode; bool wide; const char *nm; } md[] = {
        { DEMOD_USB, 0, "USB" }, { DEMOD_LSB, 0, "LSB" }, { DEMOD_CW, 0, "CW" }, { DEMOD_AM, 0, "AM" },
        { DEMOD_DIGI, 0, "DIGI" }, { DEMOD_FM, 1, "FM 5 kHz" }, { DEMOD_FM, 0, "FM 2.5 kHz" } };
    CHECK(pmr171_spur_tx == 0, "the row is off by default");
    for (unsigned m = 0; m < sizeof md / sizeof md[0]; m++)
        for (unsigned i = 0; i < sizeof edge / sizeof edge[0]; i++)
            for (int on = 0; on < 2; on++) {
                set(md[m].mode, md[m].wide);
                pmr171_spur_tx = (uint8_t)on;
                const int want = edge[i].in == 2 ? 0 : on || !edge[i].in;
                const int got = key_by(by_line, edge[i].hz);
                CHECK(got == want, "%s at %lu Hz, row %s: %d, want %d", md[m].nm, (unsigned long)edge[i].hz, on ? "on" : "off", got, want);
            }
    pmr171_spur_tx = 0;

    /* the board variant not read yet: refused all the same */
    set(DEMOD_USB, 0); var_ok = 0;
    CHECK(Pmr171TxCarrier_SpurRefused(50100000u) && !Pmr171TxCarrier_SpurRefused(14200000u), "variant not read");
    var_ok = 1;

    /* split: the TX VFO's frequency, either way round, on either VFO */
    for (int b = 0; b < 2; b++) {
        set(DEMOD_USB, 0);
        split = true; on_b = b != 0;
        vfo[b ? VFO_A : VFO_B].band[0].dial_value = 28400000u;
        CHECK(key_by(by_line, 14200000u) == 0, "split, VFO %c: RX 14.2, TX 28.4: refused", b ? 'B' : 'A');
        vfo[b ? VFO_A : VFO_B].band[0].dial_value = 14200000u;
        CHECK(key_by(by_line, 28400000u) == 1 && keyed_hz == 14200000u, "split, VFO %c: RX 28.4, TX 14.2: keys", b ? 'B' : 'A');
    }
    /* XIT: into the bands and out of them */
    static const struct { uint32_t hz; int32_t x; int want; } xt[] = {
        { 27999000u, 1000, 0 }, { 27999000u, 999, 1 }, { 28000000u, -1, 1 }, { 28000000u, 0, 0 },
        { 29700000u, 1, 1 }, { 29701000u, -1000, 0 }, { 49999500u, 500, 0 }, { 50000000u, -10, 1 }, { 54000000u, 10, 1 } };
    for (unsigned i = 0; i < sizeof xt / sizeof xt[0]; i++) {
        set(DEMOD_USB, 0);
        xit = xt[i].x;
        CHECK(key_by(by_line, xt[i].hz) == xt[i].want, "%lu Hz, XIT %ld", (unsigned long)xt[i].hz, (long)xt[i].x);
    }

    /* every way of asking for TX, refused on 10 m and 6 m and keyed on 20 m */
    static const struct { void (*ask)(void); const char *nm; } src[] = {
        { by_line, "PTT line" }, { by_paddle, "paddle" }, { by_cat, "CAT" }, { by_vox, "VOX" }, { by_kbd, "keyboard" },
        { by_other, "a link, Bluetooth or an app's send" } };
    for (unsigned s = 0; s < sizeof src / sizeof src[0]; s++) {
        set(DEMOD_CW, 0); const int ten = key_by(src[s].ask, 28400000u);
        set(DEMOD_CW, 0); const int six = key_by(src[s].ask, 50100000u);
        set(DEMOD_CW, 0); const int twenty = key_by(src[s].ask, 14060000u);
        CHECK(ten == 0 && six == 0 && twenty == 1, "%s: 10 m %d, 6 m %d, 20 m %d", src[s].nm, ten, six, twenty);
    }
    /* a carrier: TUNE, the tuner's and the sweep's key-up */
    static const uint32_t tn[] = { 28400000u, 50100000u };
    for (unsigned i = 0; i < 2; i++) {
        set(DEMOD_CW, 0); df.tune_new = tn[i];
        CHECK(!RadioManagement_Tune(true) && ts.txrx_mode == TRX_MODE_RX && notes == 1 && noted == TXR_SPUR && !keyups, "tune at %lu", (unsigned long)tn[i]);
        pmr171_spur_tx = 1; notes = 0;
        CHECK(RadioManagement_Tune(true) && keyups == 1 && !notes, "tune at %lu, the row on", (unsigned long)tn[i]);
        pmr171_spur_tx = 0;
    }
    set(DEMOD_CW, 0); df.tune_new = 14200000u;
    CHECK(RadioManagement_Tune(true) && keyups == 1, "tune on 20 m");
    printf("test_spur: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
#endif
