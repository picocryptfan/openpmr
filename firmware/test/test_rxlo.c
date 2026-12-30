/* SPDX-License-Identifier: GPL-3.0-or-later
 * The receive LO after a dial move made while transmitting: RadioManagement_ChangeFrequency and Dial2TuneFrequency as
 * they are built, cut out of radio_management.c (FRAG), with the main loop's own retune. A keyed move sets
 * ts.tune_freq and the TX carrier, never the receive LO; the unkey found the frequency "not changed" and left the receive LO on the
 * old one until the dial moved again. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "../pttpin/pttpin.h"
#define PMR171_BOARD 1
#define PMR171_CAT 1
#define __IO volatile

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW };
typedef enum { OSC_OK, OSC_TUNE_LIMITED, OSC_TUNE_IMPOSSIBLE, OSC_COMM_ERROR, OSC_ERROR_VERIFY } Oscillator_ResultCodes_t;
enum { TX_DISABLE_OUTOFRANGE = 2, TXP_OK = 0, TXR_CHAN_TX_OFF, TXR_SPUR, TXR_FM_PATH_MOVE, TXP_REFUSED_VU_MODE = 70, TXP_REFUSED_SPUR = 76 };
typedef int txp_result_t;
static struct {
    uint8_t dmod_mode, digital_mode, txrx_mode;
    bool ptt_req, tune, tx_stop_req;
    float tx_power_factor;
    uint32_t tune_freq, tune_freq_req, sysclock, last_tuning;
    int audio_dac_muting_buffer_count, audio_processor_input_mute_counter, last_lo_result, tx_disable, rit_value, dial_moved;
} ts;
static struct { uint32_t tune_new, tune_old; float temp_factor; bool temp_factor_changed; } df;

/* the receive LO and the TX carrier as they were last set, and how often the LO was */
static uint32_t lo_hz, car_hz;
static int lo_n;
static int osc_rc = OSC_OK;
static Oscillator_ResultCodes_t prep(uint32_t hz, float t) { (void)hz; (void)t; return OSC_OK; }
static bool large(void) { return false; }
static Oscillator_ResultCodes_t change(void) { return (Oscillator_ResultCodes_t)osc_rc; }
static const struct { Oscillator_ResultCodes_t (*prepareNextFrequency)(uint32_t, float); bool (*isNextStepLarge)(void); Oscillator_ResultCodes_t (*changeToNextFrequency)(void); }
    osc_if = { prep, large, change }, *const osc = &osc_if;
/* stock-gaps: the clock chip's writes, always before the LO's; expander 7's code */
static int clk_n, clk_late, code_n;
static volatile uint8_t pmr171_fm_open;
static void Pmr171Osc_RxAgain(void) { clk_n++; clk_late = lo_n; }
static void Pmr171TxCarrier_RxCode(uint32_t hz) { (void)hz; code_n++; }
static void rx_lo(uint32_t hz) { lo_hz = hz; lo_n++; }
static void (*pmr171_pll_tune)(uint32_t hz) = rx_lo;
static void after_lo(uint32_t hz) { (void)hz; }
static void (*pmr171_rx_after_lo)(uint32_t hz) = after_lo;
static bool radioManagement_SwitchTxRx_running;
static int Pmr171TxCarrier_Move(uint32_t hz) { car_hz = hz; return 0; }
static uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
static bool Pmr171TxSwitch_MoveRefused(uint32_t hz) { (void)hz; return false; }
static bool Pmr171TxCarrier_MoveRefused(uint32_t hz) { (void)hz; return false; }
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { (void)hz; return 0; }
static int Pmr171TxCarrier_PathMoved(uint32_t hz) { (void)hz; return 0; }   /* fix-318-3 */
static int Pmr171ChanUi_TxOff(void) { return 0; }
static void Pmr171ChanUi_MoveTaken(uint32_t hz, uint8_t t, uint8_t b) { (void)hz; (void)t; (void)b; }
static void Pmr171TxRefuse_Note(uint8_t r) { (void)r; }
static void Pmr171Oproto_TxRefused(uint8_t r) { (void)r; }
static void CatDriver_DropPtt(void) { }
static void CwGen_AbortSending(void) { }
static void CwGen_DropKept(void) { }
static bool RadioManagement_Tune(bool t) { return t; }
static bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
static void RadioManagement_SwitchTxRx(uint8_t m, bool t) { (void)m; (void)t; CHECK(0, "a move in the band must not unkey"); }
static bool is_splitmode(void) { return false; }
static bool same_path(uint32_t hz) { (void)hz; return false; }
static bool (*pmr171_rfpath_would_switch)(uint32_t) = same_path;
static uint32_t RadioManagement_Pmr171SignalHz(uint32_t hz, uint8_t m) { (void)m; return hz; }
static uint8_t pmr171_step_now, pmr171_cap_now;
static float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t s, uint8_t cap, float k) { (void)hz; (void)s; (void)cap; return k; }
static void Pmr171AmLin_Power(void) {}         /* AM's map (test_ambench) */
static volatile uint32_t tx_offs;             /* a refused retune's stop (test_pttend) */
static void RadioManagement_Request_TxOff(void) { tx_offs++; ts.tx_stop_req = true; }
static int Pmr171Hop_DialTune(void) { return 0; }
static void RadioManagement_SetCouplingForFrequency(uint32_t hz) { (void)hz; }
static void RadioManagement_SetHWFiltersForFrequency(uint32_t hz) { (void)hz; }
static uint32_t bpf_rx_path_dial(uint32_t dial, uint32_t old, bool done) { return done ? dial : old; }
static void AudioManagement_CalcIqPhaseGainAdjust(uint32_t hz) { (void)hz; }
static int32_t RadioManagement_GetCWDialOffset(void) { return -700; }
#define XLAT 12000
static int32_t AudioDriver_GetTranslateFreq(void) { return XLAT; }
static bool RadioManagement_IsTxAtZeroIF(uint8_t mode, uint8_t digi) { (void)digi; return mode == DEMOD_CW; }
int32_t Pmr171UiKeys_XitHz(void);

#include FRAG

/* ui_driver.c's pass: a moved dial, or a tune still owed */
static void loop(int passes)
{
    while (passes--) {
        ts.sysclock++;
        if (df.tune_new != df.tune_old || df.temp_factor_changed || ts.tune_freq != ts.tune_freq_req)
            (void)RadioManagement_ChangeFrequency(false, df.tune_new, ts.txrx_mode);
    }
}
static void turn(uint8_t to)       /* RadioManagement_SwitchTxRx's own call */
{
    radioManagement_SwitchTxRx_running = true;
    (void)RadioManagement_ChangeFrequency(false, df.tune_new, to);
    if (to == TRX_MODE_TX) car_hz = df.tune_new;
    ts.txrx_mode = to;
    radioManagement_SwitchTxRx_running = false;
}
static uint32_t hears(void)
{
    return lo_hz - XLAT - (uint32_t)(ts.rit_value * 20) + (ts.dmod_mode == DEMOD_CW ? 700u : 0u);
}

int main(void)
{
    /* how long after the move the unkey comes, in 10 ms: 0 and 3 are inside the 50 ms no tune may follow another */
    static const int gap[] = { 0, 3, 6, 200 }, rit[] = { 0, 5 };
    for (int mode = DEMOD_USB; mode <= DEMOD_CW; mode++) for (int r = 0; r < 2; r++) for (int g = 0; g < 4; g++) {
        ts.dmod_mode = (uint8_t)mode; ts.rit_value = rit[r]; ts.txrx_mode = TRX_MODE_RX;
        ts.sysclock += 1000; ts.last_tuning = ts.sysclock - 100;
        df.tune_new = 14200000u;
        loop(20);
        CHECK(hears() == 14200000u, "receive first: hears %u", (unsigned)hears());
        turn(TRX_MODE_TX);
        loop(20);
        const uint32_t was = lo_hz;
        const int n = lo_n;
        df.tune_new += 1000u;                  /* RIGHT, UP or a typed frequency, keyed */
        loop(1);
        CHECK(car_hz == 14201000u && lo_hz == was && lo_n == n, "keyed: the carrier moves, the receive LO doesn't");
        ts.sysclock += (uint32_t)gap[g];
        turn(TRX_MODE_RX);
        loop(20);
        CHECK(hears() == df.tune_new, "mode %d RIT %d, unkeyed %d ms after the move: the dial says %u, the radio hears %u",
              mode, rit[r] * 20, gap[g] * 10, (unsigned)df.tune_new, (unsigned)hears());
        CHECK(lo_n == n + 1, "the LO is set once, not %d times", lo_n - n);
    }
    /* no move while keyed: the unkey sends the whole receive set again, as the stock's (stock-gaps; until then it sent nothing) */
    ts.dmod_mode = DEMOD_USB; ts.rit_value = 0; ts.sysclock += 1000;
    df.tune_new = 7100000u;
    loop(20);
    const int n = lo_n, c = clk_n, x = code_n;
    turn(TRX_MODE_TX); loop(20);
    CHECK(lo_n == n && clk_n == c && code_n == x, "keyed: nothing of the receive set goes out");
    turn(TRX_MODE_RX); loop(20);
    CHECK(lo_n == n + 1 && hears() == df.tune_new, "a plain over: the receive LO is sent once more, %d times", lo_n - n);
    CHECK(clk_n == c, "the unkey's own clock chip writes (txc_unkey) aren't repeated");
    /* a receive tune: the clock chip once, before the LO; none while broadcast FM is open */
    df.tune_new = 7101000u; loop(20);
    CHECK(lo_n == n + 2 && clk_n == c + 1 && clk_late == n + 1 && code_n > x, "a tune: the clock chip once, then the LO");
    pmr171_fm_open = 1;
    df.tune_new = 7102000u; loop(20);
    CHECK(lo_n == n + 3 && clk_n == c + 1, "broadcast FM open: the clock chip's address is left alone");
    printf("test_rxlo: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
