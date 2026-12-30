/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-mode-keyed: no mode change while keyed, from the FT-817 CAT's mode set (07) or any other
 * route into RadioManagement_SetDemodMode. Stock CAT, the link, Bluetooth, the Mode key and the
 * menu refuse a mode change while keyed; the FT-817 driver did not, so a program could move a
 * keyed USB carrier to AM (no AM power cap), FM (wider than the TX range check was asked with)
 * or CW (translation on, the LO moved). The FT817_MODE_SET case of cat_driver.c and
 * RadioManagement_SetDemodMode of radio_management.c are cut out by the Makefile, as written,
 * with stubs for what they call. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define PMR171_BOARD 1
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
enum { FREQ_IQ_CONV_MODE_OFF = 0, FREQ_IQ_CONV_MODE_DEFAULT = 3 };
enum { FT817_SET_FREQ = 0x01, FT817_SPLIT_ON = 0x02, FT817_MODE_SET = 0x07, FT817_PTT_ON = 0x08, FT817_TOGGLE_VFO = 0x81, FT817_SPLIT_OFF = 0x82 };
enum { TX_AUDIO_DIGIQ = 3 };
typedef unsigned long po_ulong;
#define ulong po_ulong
#define FLAGS1_CAT_IN_SANDBOX 0x01u
#define TX_DISABLE_RXMODE     0x02u

typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo band40 = { 3 };
static struct {
    uint8_t dmod_mode, txrx_mode, digital_mode, iq_freq_mode, cat_band_index, xlat, tx_audio_source;
    bool cw_lsb, cw_offset_shift_keep_signal;
    uint32_t flags1, tx_disable, cw_sidetone_freq;
    const BandInfo *band;
    struct { int inhibit; } dsp;
} ts;
static struct { int af_disabled; } ads;
static struct { uint32_t tune_new; } df;
static struct { int first_time; } nr_params;
static void Pmr171TxCarrier_RxCode(uint32_t hz) { (void)hz; }   /* stock-gaps */
static struct { uint8_t req[4]; } ft817;
static uint8_t resp[5];
static int bc;

/* what the two cut-outs call */
static bool fmdev5k = true;
static int set_mode_calls, display_calls, codec_calls, chain_calls;
static int stops;   /* scan-remote-stop: a running scan ended first; its priority look goes back to CW's side here */
static uint8_t stop_mode = 0xFF;
#define PMR171_REMOTE_MODE 0u
static int Pmr171ChanUi_RemoteSet(uint32_t hz) { stops += hz == PMR171_REMOTE_MODE; if (stop_mode != 0xFF) ts.dmod_mode = stop_mode; return 0; }
static uint32_t RadioManagement_FmDevIs5khz(void) { return fmdev5k; }
static void RadioManagement_FmDevSet5khz(bool on) { fmdev5k = on; }
static void UiDriver_UpdateDisplayAfterParamChange(void) { display_calls++; }
static void RadioManagement_ChangeCodec(uint8_t m, int on) { (void)m; (void)on; codec_calls++; }
static void AudioNr_Prepare(void) { }
static bool RadioManagement_UsesBothSidebands(uint8_t m) { return m == DEMOD_AM || m == DEMOD_SAM || m == DEMOD_FM; }
static bool RadioManagement_LSBActive(uint8_t m) { return m == DEMOD_LSB; }
static void AudioDriver_SetProcessingChain(uint8_t m, bool b) { (void)m; (void)b; chain_calls++; }
static void AudioManagement_SetSidetoneForDemodMode(uint8_t m, bool b) { (void)m; (void)b; }

/* fix-368-4: TX, or TUNE, a tune or the sweep between two of its key-ups */
static bool carrier;
static int vfo_calls, split_calls;
static bool Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX || carrier; }
static uint32_t AudioDriver_GetTranslateFreq(void) { return 0; }
static int wills;   /* scan-remote-stop: a split the program sets ends a scan; a refused one does not */
#define PMR171_RK_SPLIT 0x01u
static void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v) { (void)v; wills += what == PMR171_RK_SPLIT; }
static void UiAction_ToggleVfoAB(void) { vfo_calls++; }
static void Pmr171ModeKey_ProgSide(void) { }   /* sb-pick: test_modeset_glue runs the real ones */
static bool is_vfo_b(void) { return false; }
static void Pmr171Cat_CwTold(int link, int b, uint8_t code) { (void)link; (void)b; (void)code; }   /* cat-b9: test_modeset_glue, test_cwside */
static void Pmr171ModeKey_Prog(int on) { (void)on; }
static void UiDriver_SetSplitMode(bool on) { (void)on; split_calls++; }

/* the FT-817 driver's case, with SetDemodMode counted (the real one is tested on its own below) */
static void ft817_set_mode(uint8_t m) { set_mode_calls++; ts.dmod_mode = m; }
/* fix-374: the frequency set: the scan ended for the dial asked for, the move, the dial, then the move applied */
static uint32_t freq_asked, freq_from, freq_to, freq_applied;
static void Pmr171ChanUi_FreqMoved(uint32_t from, uint32_t to) { freq_from = from; freq_to = to; }
static void Pmr171ChanUi_RemoteApply(void) { freq_applied = df.tune_new; }
static int freq_set(uint32_t hz) { freq_asked = hz; df.tune_new = 14100000u; return 0; }   /* the VFO's own back */
static void ft817_freq(void)
{
#define Pmr171ChanUi_RemoteSet freq_set
#define PMR171_CAT 1
    switch (FT817_SET_FREQ)
    {
#include FT817FREQ
    default:
        break;
    }
#undef PMR171_CAT
#undef Pmr171ChanUi_RemoteSet
}
static void ft817_cmd(uint8_t cmd, uint8_t mode)
{
    ft817.req[0] = mode;
    resp[0] = 0x55;
    bc = 0;
#define RadioManagement_SetDemodMode ft817_set_mode
    switch (cmd)
    {
#define PMR171_CAT 1
#include FT817MODE
#undef PMR171_CAT
    default:
        break;
    }
#undef RadioManagement_SetDemodMode
}

#include RMMODE

static void reset(uint8_t mode, uint8_t txrx)
{
    ts.dmod_mode = mode;
    ts.txrx_mode = txrx;
    ts.cw_lsb = false;
    ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
    ts.cw_offset_shift_keep_signal = true;
    ts.cw_sidetone_freq = 700;
    ts.band = &band40;
    ts.cat_band_index = 255;
    ts.tx_disable = 0;
    ts.flags1 = 0;
    df.tune_new = 7074000;
    fmdev5k = true;
    set_mode_calls = display_calls = codec_calls = chain_calls = 0;
}

int main(void)
{
    /* H1: keyed in USB, FT-817 07 with AM (04), FM (08), CW (02), CW-R (03), FM-N (88), DIG (0a):
     * NACK, and the mode, CW side and FM deviation stay */
    static const uint8_t keyed_modes[] = { 0x04, 0x08, 0x02, 0x03, 0x88, 0x0a, 0x0c, 0x00 };
    for (unsigned i = 0; i < sizeof keyed_modes; i++) {
        reset(DEMOD_USB, TRX_MODE_TX);
        ft817_cmd(FT817_MODE_SET, keyed_modes[i]);
        CHECK(bc == 1);
        CHECK(resp[0] == 0xFF);
        CHECK(ts.dmod_mode == DEMOD_USB);
        CHECK(set_mode_calls == 0);
        CHECK(ts.cw_lsb == false);
        CHECK(fmdev5k == true);
        CHECK(display_calls == 0);
    }
    /* keyed, asking for the mode in use: still NACK, nothing done */
    reset(DEMOD_USB, TRX_MODE_TX);
    ft817_cmd(FT817_MODE_SET, 0x01);
    CHECK(resp[0] == 0xFF && set_mode_calls == 0);

    /* fix-368-4: the dial, the VFO, split and the mode under TX and under a carrier: NACK, nothing moves; then they work */
    static const uint8_t moves[] = { FT817_SET_FREQ, FT817_TOGGLE_VFO, FT817_SPLIT_ON, FT817_SPLIT_OFF, FT817_MODE_SET };
    for (int how = 0; how < 3; how++) for (unsigned i = 0; i < sizeof moves; i++) {
        reset(DEMOD_USB, how == 0 ? TRX_MODE_TX : TRX_MODE_RX);
        carrier = how == 1; vfo_calls = split_calls = wills = 0;
        ft817.req[1] = 0x20; ft817.req[2] = ft817.req[3] = 0;
        ft817_cmd(moves[i], 0x00);
        const int moved = (df.tune_new != 7074000u) + vfo_calls + split_calls + set_mode_calls;
        CHECK(bc == 1 && resp[0] == (how < 2 ? 0xFF : 0x00) && moved == (how < 2 ? 0 : 1));
        CHECK(wills == (how == 2 && (moves[i] == FT817_SPLIT_ON || moves[i] == FT817_SPLIT_OFF)));   /* refused: a scan goes on */
        carrier = false;
    }

    /* not keyed: the mode set works as before */
    reset(DEMOD_USB, TRX_MODE_RX);
    ft817_cmd(FT817_MODE_SET, 0x04);
    CHECK(bc == 1 && resp[0] == 0x00);
    CHECK(ts.dmod_mode == DEMOD_AM && set_mode_calls == 1 && display_calls == 1);
    reset(DEMOD_USB, TRX_MODE_RX);
    ts.cw_lsb = true;   /* review-345-adds: the command clears it, not reset() */
    ft817_cmd(FT817_MODE_SET, 0x03);
    /* CW has no side on the PMR-171 (2550ff9c): CW-R is taken as CW */
    CHECK(resp[0] == 0x00 && ts.dmod_mode == DEMOD_CW && ts.cw_lsb == false);
    reset(DEMOD_USB, TRX_MODE_RX);
    ft817_cmd(FT817_MODE_SET, 0x88);
    CHECK(resp[0] == 0x00 && ts.dmod_mode == DEMOD_FM && fmdev5k == false);
    reset(DEMOD_USB, TRX_MODE_RX);
    ft817_cmd(FT817_MODE_SET, 0x01);   /* the mode in use: ACK, nothing to do */
    CHECK(resp[0] == 0x00 && set_mode_calls == 0);
    reset(DEMOD_USB, TRX_MODE_RX);
    ft817_cmd(FT817_MODE_SET, 0x05);   /* no such mode: NACK, as before */
    CHECK(resp[0] == 0xFF && set_mode_calls == 0);

    reset(DEMOD_USB, TRX_MODE_RX);
    ft817.req[0] = 0x14; ft817.req[1] = 0x65; ft817.req[2] = 0x20; ft817.req[3] = 0x00;   /* 146.520 MHz */
    ft817_freq();
    CHECK(freq_asked == 146520000u && freq_from == 14100000u && freq_to == 146520000u && freq_applied == 146520000u);
    CHECK(df.tune_new == 146520000u && resp[0] == 0 && bc == 1);

    /* scan-remote-stop: a mode set ends a scan before it compares modes; keyed it doesn't */
    reset(DEMOD_AM, TRX_MODE_RX);
    stops = 0; stop_mode = DEMOD_USB;
    ft817_cmd(FT817_MODE_SET, 0x04);
    CHECK(stops == 1 && resp[0] == 0x00 && ts.dmod_mode == DEMOD_AM && set_mode_calls == 1);
    reset(DEMOD_AM, TRX_MODE_RX);
    ft817_cmd(FT817_MODE_SET, 0x05);                        /* fix-374: no such mode: the scan goes on */
    CHECK(stops == 1 && resp[0] == 0xFF && ts.dmod_mode == DEMOD_AM && set_mode_calls == 0);
    stop_mode = 0xFF;
    reset(DEMOD_USB, TRX_MODE_TX);
    ft817_cmd(FT817_MODE_SET, 0x04);
    CHECK(stops == 1);

    /* the guard in RadioManagement_SetDemodMode itself: keyed, no route changes the mode, turns
     * translation on, moves the dial or touches the audio chain */
    static const uint8_t to[] = { DEMOD_AM, DEMOD_FM, DEMOD_CW, DEMOD_LSB, DEMOD_DIGI, DEMOD_SAM };
    for (unsigned i = 0; i < sizeof to; i++) {
        reset(DEMOD_USB, TRX_MODE_TX);
        RadioManagement_SetDemodMode(to[i]);
        CHECK(ts.dmod_mode == DEMOD_USB);
        CHECK(ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF);
        CHECK(df.tune_new == 7074000);
        CHECK(ts.tx_disable == 0);
        CHECK(chain_calls == 0 && codec_calls == 0);
        CHECK(ts.dsp.inhibit == 0 && ads.af_disabled == 0);
    }
    /* V/UHF (fix-333-2's case): keyed in FM on 2 m, no mode set takes it off FM, the one mode the
     * key-up allows there, nor moves the dial or touches the audio chain */
    static const uint8_t vu_to[] = { DEMOD_USB, DEMOD_LSB, DEMOD_AM, DEMOD_CW, DEMOD_DIGI };
    for (unsigned i = 0; i < sizeof vu_to; i++) {
        reset(DEMOD_FM, TRX_MODE_TX);
        df.tune_new = 145500000;
        RadioManagement_SetDemodMode(vu_to[i]);
        CHECK(ts.dmod_mode == DEMOD_FM && ts.txrx_mode == TRX_MODE_TX);
        CHECK(df.tune_new == 145500000);
        CHECK(ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF);
        CHECK(chain_calls == 0 && codec_calls == 0);
        CHECK(ts.dsp.inhibit == 0 && ads.af_disabled == 0);
    }
    /* and FT-817 CAT asking for USB (01) there: NACK, still FM */
    reset(DEMOD_FM, TRX_MODE_TX);
    df.tune_new = 145500000;
    ft817_cmd(FT817_MODE_SET, 0x01);
    CHECK(resp[0] == 0xFF && set_mode_calls == 0 && ts.dmod_mode == DEMOD_FM && fmdev5k == true);
    /* not keyed: it changes the mode as before (CW: translation on, the dial moved by the pitch) */
    reset(DEMOD_USB, TRX_MODE_RX);
    RadioManagement_SetDemodMode(DEMOD_CW);
    CHECK(ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_DEFAULT);
    CHECK(df.tune_new == 7074700 && chain_calls == 1);
    CHECK(ts.dsp.inhibit == 0 && ads.af_disabled == 0);
    reset(DEMOD_USB, TRX_MODE_RX);
    RadioManagement_SetDemodMode(DEMOD_AM);
    CHECK(ts.dmod_mode == DEMOD_AM);
    /* am-fm-translation (review-339-3, medium 3): AM and FM are sent only with the I/Q shift (tx_processor.c), so
     * picking either turns translation on when it is off, as CW does; a shift the user set stays; the other modes
     * leave it off */
    static const uint8_t all[] = { DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
    for (unsigned i = 0; i < sizeof all; i++) {
        const bool need = all[i] == DEMOD_CW || all[i] == DEMOD_AM || all[i] == DEMOD_FM;
        reset(DEMOD_USB, TRX_MODE_RX);
        RadioManagement_SetDemodMode(all[i]);
        CHECK(ts.dmod_mode == all[i]);
        CHECK(ts.iq_freq_mode == (need ? FREQ_IQ_CONV_MODE_DEFAULT : FREQ_IQ_CONV_MODE_OFF));
        reset(DEMOD_USB, TRX_MODE_RX); ts.iq_freq_mode = 1;
        RadioManagement_SetDemodMode(all[i]);
        CHECK(ts.dmod_mode == all[i] && ts.iq_freq_mode == 1);
    }

    printf("ft817mode: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
