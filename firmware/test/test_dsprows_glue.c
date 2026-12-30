/* SPDX-License-Identifier: GPL-3.0-or-later
 * app-noise: the settings rows NB, DSP mode and Notch frequency are the DSP panel's own values, read and set by its own
 * calls: same bounds, refused while transmitting or with a PTT asked for, no DSP state in FM. The glue's own text, cut
 * out by the Makefile: pmr171_menu_glue.c (ModeGet, mode_row to ModeSet) and pmr171_uiapps_glue.c (the rows' get, their
 * TX refusal and their set). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dspctl.h"
#include "settings.h"
#include "uikeys.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL dsprows:%d %s\n", __LINE__, #c); } } while (0)

enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW, DEMOD_FM, DEMOD_DIGI };
enum { TX_AUDIO_MIC };
typedef enum { DSP_SWITCH_OFF, DSP_SWITCH_NR, DSP_SWITCH_NOTCH, DSP_SWITCH_NR_AND_NOTCH, DSP_SWITCH_NOTCH_MANUAL, DSP_SWITCH_PEAK_FILTER, DSP_SWITCH_MAX } dsp_mode_t;
#define DSP_NB_ENABLE 0x01
#define DSP_NR_ENABLE 0x04
#define MIN_PEAK_NOTCH_FREQ 200
#define PMR171_NOTCH_FREQ_MAX 5000u
#define TX_AUDIO_COMPRESSION_MAX 14
static struct {
    uint8_t txrx_mode, ptt_req, dmod_mode, digi_lsb, fm_subaudible_tone_gen_select, fm_subaudible_tone_det_select;
    int16_t tx_comp_level; int32_t tx_gain[1];
    struct { uint8_t active, mode, nb_setting; uint32_t notch_frequency; } dsp;
} ts;
static uint8_t pmr171_nr_type, pmr171_vox_en, pmr171_vox_threshold;
static uint16_t pmr171_notch_bw_hz = 80;
static int chains;
static int RadioManagement_FmDevIs5khz(void) { return 0; }
static void UiDriver_SetDemodMode(int m) { (void)m; }
static void UiDriver_RefreshEncoderDisplay(void) { }
static void AudioManagement_CalcTxCompLevel(void) { }
static void AudioDriver_SetProcessingChain(int m, bool r) { (void)m; (void)r; chains++; }
static void Pmr171UiApps_RowSet(unsigned row, int32_t v) { (void)row; (void)v; }
static int Pmr171CwBeacon_Running(void) { return 0; }
/* UHSDR's own, in short: a state CW can't run goes on to the next */
static void UiDriver_UpdateDSPmode(uint8_t m)
{
    if (ts.dmod_mode == DEMOD_CW && (m == DSP_SWITCH_NOTCH || m == DSP_SWITCH_NR_AND_NOTCH)) m = DSP_SWITCH_NOTCH_MANUAL;
    ts.dsp.mode = m;
}

int32_t Pmr171Menu_ModeGet(unsigned ctl);
void Pmr171Menu_ModeSet(unsigned ctl, int32_t v);
#include MENU_FNS

static const char *refused, *const busy = "busy";
static int32_t row_get(void *ctx, unsigned row)
{
    (void)ctx;
    switch (row) {
#include ROW_GET
    default: return -1;
    }
}
static int row_set(unsigned row, int32_t v)
{
    v = st_clamp(row, v);
    refused = NULL;
#include ROW_TX
    switch (row) {
#include ROW_SET
    default: break;
    }
    return 0;
}

int main(void)
{
    ts.dsp.notch_frequency = 800;
    ts.dsp.active = DSP_NR_ENABLE;
    /* NB: the panel's bit, the rest of the state kept; on at level 0 goes to the on level */
    CHECK(row_get(NULL, ST_R_NB_ON) == 0 && row_set(ST_R_NB_ON, 1) == 0);
    CHECK(ts.dsp.active == (DSP_NB_ENABLE | DSP_NR_ENABLE) && ts.dsp.nb_setting == DSPCTL_NB_DEFAULT);
    CHECK(row_get(NULL, ST_R_NB_ON) == 1 && Pmr171Menu_ModeGet(UK_MENU_NB_ON) == 1);
    Pmr171Menu_ModeSet(UK_MENU_NB_ON, 0);                       /* at the panel: the row follows */
    CHECK(row_get(NULL, ST_R_NB_ON) == 0 && ts.dsp.active == DSP_NR_ENABLE);
    /* the DSP state, each of them, up and down */
    for (int from = 0; from < DSP_SWITCH_MAX; from++)
        for (int to = 0; to < DSP_SWITCH_MAX; to++) {
            ts.dsp.mode = (uint8_t)from;
            CHECK(row_set(ST_R_DSP_MODE, to) == 0 && ts.dsp.mode == to && row_get(NULL, ST_R_DSP_MODE) == to);
        }
    Pmr171Menu_ModeSet(UK_MENU_DSP_MODE, DSP_SWITCH_NR);
    CHECK(row_get(NULL, ST_R_DSP_MODE) == DSP_SWITCH_NR && Pmr171Menu_ModeGet(UK_MENU_NR) == 1);
    /* the notch's frequency, in the panel's bounds, the notch worked out again once */
    chains = 0;
    CHECK(row_set(ST_R_NOTCH_F, 1000) == 0 && ts.dsp.notch_frequency == 1000 && row_get(NULL, ST_R_NOTCH_F) == 1000 && chains == 1);
    CHECK(row_set(ST_R_NOTCH_F, 9000) == 0 && ts.dsp.notch_frequency == 5000 && row_set(ST_R_NOTCH_F, 0) == 0 && ts.dsp.notch_frequency == 200);
    /* transmitting, or a PTT asked for: refused as busy, nothing changed */
    for (int k = 0; k < 2; k++) {
        ts.txrx_mode = k ? TRX_MODE_RX : TRX_MODE_TX; ts.ptt_req = (uint8_t)k;
        CHECK(row_set(ST_R_NB_ON, 1) == 1 && refused == busy && row_set(ST_R_DSP_MODE, 0) == 1 && refused == busy
              && row_set(ST_R_NOTCH_F, 1000) == 1 && refused == busy);
        CHECK(ts.dsp.active == DSP_NR_ENABLE && ts.dsp.mode == DSP_SWITCH_NR && ts.dsp.notch_frequency == 200);
    }
    ts.ptt_req = 0;
    /* FM: no DSP state, and it says so; what it holds already is no error; NB and the notch are set as ever */
    ts.dmod_mode = DEMOD_FM;
    CHECK(row_set(ST_R_DSP_MODE, 0) == 1 && refused && strstr(refused, "FM") && ts.dsp.mode == DSP_SWITCH_NR);
    CHECK(row_set(ST_R_DSP_MODE, DSP_SWITCH_NR) == 0 && row_set(ST_R_NB_ON, 1) == 0 && ts.dsp.active == (DSP_NB_ENABLE | DSP_NR_ENABLE));
    /* CW runs no automatic notch: what the radio took instead is what the row gives back */
    ts.dmod_mode = DEMOD_CW; ts.dsp.mode = DSP_SWITCH_OFF;
    CHECK(row_set(ST_R_DSP_MODE, DSP_SWITCH_NOTCH) == 0 && row_get(NULL, ST_R_DSP_MODE) == ts.dsp.mode && ts.dsp.mode != DSP_SWITCH_NOTCH);
    printf("test_dsprows_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
