/* SPDX-License-Identifier: GPL-3.0-or-later
 * chan-recall-mode: a recalled channel comes up in exactly its saved mode and side, whatever the
 * dial and mode were before and whatever the LSB/USB auto-select is. Runs the real recall_body(),
 * own_mode(), set_cat_mode(), set_mode(), set_mode_sides() and scan_retune() (pmr171_chanui_glue.c, after
 * #260 and #277; Pmr171ModeKey_DigiStart is stubbed as plain DIGI's pick) and the real
 * RadioManagement_IsApplicableDemodMode(), RadioManagement_ModeNeedsTranslation() and
 * RadioManagement_SSB_AutoSideBand() (radio_management.c), cut out by the Makefile; the rest is stubbed. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_proto.h"
#include "channel_manager.h"
#include "chanui.h"
#include "worldchan.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_DIGI, DEMOD_FM, DEMOD_SAM };
enum { BAND_MODE_80, BAND_MODE_60, BAND_MODE_40, BAND_MODE_20, BAND_MODE_10, BAND_MODE_2 };
#define AUTO_LSB_USB_OFF 0
#define AUTO_LSB_USB_ON 1
#define AUTO_LSB_USB_60M 2
#define USB_FREQ_THRESHOLD (10000000)
#define DEMOD_AM_DISABLE 0x01
#define DEMOD_CW_DISABLE 0x02
#define DEMOD_DIGI_DISABLE 0x04
#define FLAGS1_SAM_ENABLE 0x20
#define FLAGS2_FM_MODE_ENABLE 0x01
#define FREQ_IQ_CONV_MODE_OFF 0
#define FREQ_IQ_CONV_MODE_DEFAULT 4
#define DigitalMode_None 0
#define DigitalMode_RTTY 1
#define FILTER_MODE_MAX 4
#define FILTER_PATH_MEM_MAX 5
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define PMR171_POWER_STEPS 25
typedef int power_level_t;
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo b60 = { BAND_MODE_60 }, b20 = { BAND_MODE_20 }, b10 = { BAND_MODE_10 };
static struct { uint8_t dmod_mode, cw_lsb, digi_lsb, digital_mode, lsb_usb_auto_select, iq_freq_mode;
                uint32_t demod_mode_disable, flags1, flags2; const BandInfo *band; int power_level;
                uint8_t ptt_req, txrx_mode, fm_sql_threshold;
                uint32_t tune_freq, tune_freq_req; int32_t rit_value;
                uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX]; } ts;
static struct { uint32_t tune_new, tune_old; } df;
static struct { uint32_t rx, other; uint8_t dmod, cw_lsb, split, gen, det, power, digital, digi_lsb, band, ov, vb, iq; uint16_t filter, pwr; uint16_t fmem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX]; } vfo_own;
static uint8_t digi_pick;                     /* the stubbed DigiStart's plain DIGI pick (sb-digi) */
static struct chanui cui;
static uint8_t sc_mem;
static struct { uint8_t dmod, cw_lsb, digi_lsb, digital; } sc_own;   /* the glue's (#108) */
static uint32_t mode_hz;                       /* the dial when the mode was set: the order */
static uint32_t split_tx;
static chan_record_t rec[8];

static const BandInfo *RadioManagement_GetBand(uint32_t f) { return f >= 5300000u && f < 5410000u ? &b60 : &b20; }
static uint8_t cw_shift;                       /* "CW Shift Keeps Signal": the mode set moves the dial */
bool RadioManagement_ModeNeedsTranslation(uint8_t mode);   /* the real one, cut out by the Makefile */
static void RadioManagement_SetDemodMode(uint8_t d)
{   /* the translation as the real setter's (test_ft817mode runs that one) */
    if (RadioManagement_ModeNeedsTranslation(d) && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF) ts.iq_freq_mode = FREQ_IQ_CONV_MODE_DEFAULT;
    ts.dmod_mode = d; mode_hz = df.tune_new; if (cw_shift && d == DEMOD_CW) df.tune_new += 700u;
}
static uint16_t form;   /* watts-power: the power's form goes with its level */
static void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store) { ts.power_level = level; form = store; }
static void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own) { (void)watts; (void)own; ts.power_level = 30 - step; form = 0; }
uint8_t chanui_ext_watts(uint16_t idx) { (void)idx; return 0; }
static void set_filter_path(uint16_t p) { (void)p; }
static void chan_filter(uint16_t idx) { (void)idx; }   /* side-lows: test_chanui_keyed runs the real one */
static void set_split(uint32_t rx, uint32_t tx) { split_tx = tx && tx != rx ? tx : 0; }
static void set_tones(uint32_t gen, uint32_t det) { (void)gen; (void)det; }
bool chanui_in_use(uint16_t idx) { return idx < 8; }
uint16_t chanui_filter(uint16_t idx) { (void)idx; return 0; }
uint8_t chanui_ext_step(uint16_t idx) { (void)idx; return 0; }
uint8_t chanui_ext_power(uint16_t idx) { (void)idx; return 0; }
static int Pmr171EepromCal_PowerSteps(void) { return 0; }
static uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
static uint32_t Pmr171BandPull_Recall(uint32_t hz) { return hz; }
const chan_record_t *chan_get(uint16_t idx) { return &rec[idx]; }
const chan_record_t *wc_get(uint16_t idx) { return &rec[idx]; }   /* world-read: test_worldchan runs the real one */
void chanui_scan_on(struct chanui *u, uint16_t mem) { (void)u; (void)mem; }
static void Pmr171ModeKey_NotPick(uint16_t ch) { (void)ch; }
__attribute__((unused)) static void Pmr171ModeKey_OwnSave(void) { }
__attribute__((unused)) static void Pmr171ModeKey_OwnBack(void) { }
static void Pmr171ModeKey_DigiStart(void) { if (ts.digital_mode == DigitalMode_None) ts.digi_lsb = digi_pick; }

static int32_t RadioManagement_GetCWDialOffset(void) { return 700; }
static int32_t AudioDriver_GetTranslateFreq(void) { return ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF ? 0 : -12000; }
static bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t m) { (void)d; (void)m; return false; }
uint32_t RadioManagement_Dial2TuneFrequency(const uint32_t dial_freq, uint8_t txrx_mode);   /* the real one, cut out too */
/* the main loop's STATE_UPDATE_FREQUENCY (ui_driver.c) and what RadioManagement_ChangeFrequency tunes */
static void main_loop(void)
{
    if (df.tune_old != df.tune_new || ts.tune_freq != ts.tune_freq_req) {
        ts.tune_freq = ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(df.tune_new, TRX_MODE_RX);
        df.tune_old = df.tune_new;
    }
}

#include RM_FNS
#include CHUI_FNS

/* apply_named's W_FULL */
static void recall(uint16_t i) { recall_body(i); }
/* apply_named's W_RESTORE: the VFO's own mode back, then its frequency */
static void restore_vfo(void) { own_mode(); df.tune_new = vfo_own.rx; }
static void retune(uint32_t hz, uint8_t m) { scan_retune(SCAN_NO_MEM, m, hz); }   /* a band step */

static void ch(uint16_t i, uint32_t rx, uint32_t tx, uint8_t m) { rec[i].rx_hz = rx; rec[i].tx_hz = tx; rec[i].rx_mode = m; }
static void dial(uint32_t hz, uint8_t m, uint8_t cw_lsb, uint8_t digi_lsb, const BandInfo *b)
{ df.tune_new = hz; ts.dmod_mode = m; ts.cw_lsb = cw_lsb; ts.digi_lsb = digi_lsb; ts.band = b; split_tx = 0; }

int main(void)
{
    ts.lsb_usb_auto_select = AUTO_LSB_USB_60M;              /* the default */
    ts.iq_freq_mode = 1; ts.flags2 = FLAGS2_FM_MODE_ENABLE;
    ch(0, 7100000u, 7100000u, CAT_M_LSB);
    ch(1, 14200000u, 14200000u, CAT_M_USB);
    ch(2, 3600000u, 3600000u, CAT_M_USB);                   /* USB below 10 MHz: the user's choice */
    ch(3, 145500000u, 145500000u, CAT_M_NFM);
    ch(4, 7030000u, 7030000u, CAT_M_CWL);
    ch(5, 14074000u, 14074000u, CAT_M_DIGI);
    ch(6, 14200000u, 14250000u, CAT_M_USB);                 /* split */
    ch(7, 28400000u, 28400000u, CAT_M_AM);

    dial(145500000u, DEMOD_FM, 0, 0, &b20);                 /* Aram: from 145 MHz FM, 7.1 LSB came up FM */
    recall(0); CHECK(ts.dmod_mode == DEMOD_LSB && df.tune_new == 7100000u);
    dial(14200000u, DEMOD_USB, 0, 0, &b20);                 /* from 14.2 USB it came up USB */
    recall(0); CHECK(ts.dmod_mode == DEMOD_LSB);
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);                  /* from 7.1 LSB, 14.2 USB came up LSB */
    recall(1); CHECK(ts.dmod_mode == DEMOD_USB);
    ts.lsb_usb_auto_select = AUTO_LSB_USB_ON;               /* USB below 10 MHz, any auto-select */
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);
    recall(2); CHECK(ts.dmod_mode == DEMOD_USB);
    ts.lsb_usb_auto_select = AUTO_LSB_USB_60M;
    ts.flags2 = 0;                                          /* FM, with FM off for the mode key */
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    recall(3); CHECK(ts.dmod_mode == DEMOD_FM && df.tune_new == 145500000u);
    ts.flags2 = FLAGS2_FM_MODE_ENABLE;
    ts.demod_mode_disable = DEMOD_CW_DISABLE | DEMOD_AM_DISABLE | DEMOD_DIGI_DISABLE;   /* mode skips */
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    recall(4); CHECK(ts.dmod_mode == DEMOD_CW && ts.cw_lsb == 0);   /* CW has no sideband (#72): a CW-L record recalls as CW */
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    recall(7); CHECK(ts.dmod_mode == DEMOD_AM);
    dial(7100000u, DEMOD_LSB, 0, 1, &b20);                  /* DIGI: the record holds no side: USB */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);
    ts.demod_mode_disable = 0;
    dial(7100000u, DEMOD_LSB, 0, 1, &b20);                  /* DIGI enabled: not LSB from the old dial */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);                  /* split */
    recall(6); CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 14200000u && split_tx == 14250000u);

    vfo_own.rx = 14200000u; vfo_own.other = 14200000u; vfo_own.dmod = DEMOD_USB; vfo_own.digi_lsb = 0; vfo_own.iq = 1;
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);                  /* leaving the channels: the VFO as saved */
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 14200000u);
    vfo_own.rx = 14074000u; vfo_own.dmod = DEMOD_DIGI; vfo_own.digi_lsb = 1;   /* DI-L at 14 MHz, the user's */
    dial(145500000u, DEMOD_FM, 0, 0, &b10);
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);

    /* Aram, #98 round 2 */
    dial(145500000u, DEMOD_FM, 0, 0, &b20);                 /* the order: the mode set with the new dial */
    recall(0); CHECK(mode_hz == 7100000u);
    /* 1. am-fm-translation (review-339-3, medium 3; the owner's Q117 and Q119, 22 Dec 2026): an FM or AM channel with
     * translation off comes up whole, in its own mode, with translation turned on (#98 refused the FM one); a scan's
     * look at one the same; back on the VFO, translation is the VFO's own again, off */
    static const uint16_t af[2] = { 3, 7 };
    static const uint8_t af_mode[2] = { DEMOD_FM, DEMOD_AM };
    for (unsigned k = 0; k < 2u; k++) {
        ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
        vfo_own.rx = 7100000u; vfo_own.dmod = DEMOD_LSB; vfo_own.digi_lsb = 0; vfo_own.iq = FREQ_IQ_CONV_MODE_OFF;
        dial(7100000u, DEMOD_LSB, 0, 0, &b20);
        recall(af[k]);
        CHECK(df.tune_new == rec[af[k]].rx_hz && ts.dmod_mode == af_mode[k] && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_DEFAULT);
        restore_vfo();
        CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF);
        scan_own_save(); sc_mem = 1;
        scan_retune(af[k], rec[af[k]].rx_mode, rec[af[k]].rx_hz);
        CHECK(ts.dmod_mode == af_mode[k] && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_DEFAULT);
    }
    /* scan-same-freq (review-339-4 low 1): the look at a channel on the frequency already tuned, translation off before:
     * the oscillator follows, for FM, AM and CW; and back on the band scan's own mode it stays right */
    static const uint16_t same[3] = { 3, 7, 4 };
    for (unsigned k = 0; k < 3u; k++) {
        const uint32_t hz = rec[same[k]].rx_hz;
        ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
        dial(hz, DEMOD_USB, 0, 0, &b20); df.tune_old = 0; main_loop();
        CHECK(ts.tune_freq == hz);
        scan_own_save(); sc_mem = 1;
        scan_retune(same[k], rec[same[k]].rx_mode, hz); main_loop();
        CHECK(df.tune_new == hz && ts.tune_freq == hz - 12000u + (same[k] == 4 ? 700u : 0u));
        scan_retune(1, rec[1].rx_mode, rec[1].rx_hz); main_loop();
        CHECK(ts.dmod_mode == DEMOD_USB && ts.tune_freq == 14200000u - 12000u);
    }
    ts.iq_freq_mode = 1; vfo_own.iq = 1;

    /* review-339-3, high 1 and low 4: at every LSB/USB auto-select (off, on, and the default 2), an LSB channel from
     * 14.2 MHz USB, a USB channel from 7.1 MHz LSB, a VFO in LSB on 14.2 MHz and in USB on 7.1 MHz restored from an FM
     * channel, and a VFO in SAM restored with SAM on Mode off */
    for (uint8_t a = AUTO_LSB_USB_OFF; a <= AUTO_LSB_USB_60M; a++) {
        ts.lsb_usb_auto_select = a; ts.flags1 = 0;
        dial(14200000u, DEMOD_USB, 0, 0, &b20);
        recall(0); CHECK(ts.dmod_mode == DEMOD_LSB && df.tune_new == 7100000u);
        dial(7100000u, DEMOD_LSB, 0, 0, &b20);
        recall(1); CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 14200000u);
        static const struct { uint32_t hz; uint8_t m; } own[] = { { 14200000u, DEMOD_LSB }, { 7100000u, DEMOD_LSB },
                                                                { 7100000u, DEMOD_USB }, { 9500000u, DEMOD_SAM } };
        for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++) {
            vfo_own.rx = own[i].hz; vfo_own.dmod = own[i].m;
            dial(own[i].hz, own[i].m, 0, 0, &b20);
            recall(3); CHECK(ts.dmod_mode == DEMOD_FM);
            restore_vfo(); CHECK(ts.dmod_mode == own[i].m && df.tune_new == own[i].hz);
        }
    }
    ts.lsb_usb_auto_select = AUTO_LSB_USB_60M;
    dial(7100000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_RTTY;   /* 2. RTTY on: its side kept */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);
    dial(7100000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_None;   /* plain DIGI on: its own pick kept (sb-digi) */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    dial(7100000u, DEMOD_LSB, 0, 0, &b20); digi_pick = 1;   /* into plain DIGI: plain DIGI's pick, DI-L */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    digi_pick = 0;
    sc_mem = 0;                                             /* 3. a 40 m LSB band scan, an FM priority channel */
    dial(7100000u, DEMOD_LSB, 0, 0, &b20); scan_own_save();
    scan_retune(3, CAT_M_NFM, 145500000u); CHECK(df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM);
    retune(7105000u, CAT_M_LSB); CHECK(df.tune_new == 7105000u && ts.dmod_mode == DEMOD_LSB);
    dial(7100000u, DEMOD_SAM, 0, 0, &b20); scan_own_save();   /* a SAM band scan steps on in SAM */
    retune(7110000u, CAT_M_AM); CHECK(ts.dmod_mode == DEMOD_SAM);

    /* #108 carried: a band scan's own side and codec back after its priority channel; the dial after a CW shift */
    dial(14080000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_RTTY; scan_own_save();
    scan_retune(3, CAT_M_NFM, 145500000u); CHECK(ts.dmod_mode == DEMOD_FM);
    ts.digital_mode = DigitalMode_None;                     /* as the FM channel left it */
    retune(14085000u, CAT_M_DIGI); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);
    cw_shift = 1;
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    recall(4); CHECK(ts.dmod_mode == DEMOD_CW && df.tune_new == 7030000u);
    dial(14200000u, DEMOD_CW, 0, 0, &b20); scan_own_save(); dial(145500000u, DEMOD_FM, 0, 0, &b20);
    retune(14010000u, CAT_M_CWR); CHECK(ts.dmod_mode == DEMOD_CW && df.tune_new == 14010000u);
    cw_shift = 0;

    printf("chanrecall glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
