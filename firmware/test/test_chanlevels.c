/* SPDX-License-Identifier: GPL-3.0-or-later
 * stock-chan-gps (M16): the levels saved with a channel. The real chanui and channel_manager over a store in RAM, and
 * the glue's lv_get, chanui_levels_now, lv_set, lv_apply and Pmr171ChanUi_OwnLevel, cut out by the Makefile. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "channel_manager.h"
#include "chanui.h"
#include "rxpanel.h"
#include "pmr171_chanui_glue.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* UHSDR's fields and calls the glue uses */
#define RX_AUDIO_SPKR 0
#define TX_AUDIO_MIC 0
#define TX_AUDIO_DIG 2
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define MIC_GAIN_MIN 2
#define MIC_GAIN_MAX 99
#define TX_AUDIO_COMPRESSION_MIN (-1)
#define TX_AUDIO_COMPRESSION_MAX 13
static struct { struct { uint8_t value, max; } rx_gain[2]; uint8_t tx_gain[4], fm_sql_threshold, tx_audio_source, txrx_mode; int16_t tx_comp_level;
                struct { int32_t bass_gain, treble_gain; } dsp; } ts;
static struct { uint8_t mode; int thresh; } agc_wdsp_conf;
static uint8_t pmr171_rfg, pmr171_ab, pmr171_hvol;
uint8_t pmr171_chan_levels = PMR171_CHAN_LEVELS_DEFAULT;
static int n_set, n_mic, n_comp;
static void Codec_SwitchMicTxRxMode(uint8_t m) { (void)m; n_mic++; }
static void AudioManagement_CalcTxCompLevel(void) { n_comp++; }
static void Pmr171Cat_RxSet(int c, int32_t v)   /* pmr171_cat_glue.c: held to the panel's range, B narrows the RF gain */
{
    v = rxp_clamp(rxp_row(0, RXP_ANY), (rxp_ctl_t)c, pmr171_ab, v);
    n_set++;
    switch (c) {
    case RXP_RFG: pmr171_rfg = (uint8_t)v; break;
    case RXP_AMP: pmr171_ab = (uint8_t)v; pmr171_rfg = (uint8_t)rxp_clamp(rxp_row(0, RXP_ANY), RXP_RFG, pmr171_ab, pmr171_rfg); break;
    case RXP_IFG: agc_wdsp_conf.thresh = v; break;
    case RXP_AGC: agc_wdsp_conf.mode = (uint8_t)v; break;
    case RXP_SQL: ts.fm_sql_threshold = (uint8_t)v; break;
    case RXP_BAS: ts.dsp.bass_gain = v; break;
    case RXP_TRB: ts.dsp.treble_gain = v; break;
    case RXP_SVOL: ts.rx_gain[RX_AUDIO_SPKR].value = (uint8_t)rxp_svol_limit(v, ts.rx_gain[RX_AUDIO_SPKR].max); break;
    case RXP_HVOL: pmr171_hvol = (uint8_t)v; break;
    default: CHECK(!"a control that is no level"); break;
    }
}
static struct chanui_lv_own lv_own;
static uint8_t lv_was, cui_ready = 1;
static struct { uint8_t set; } want;
static struct { uint16_t on; bool scanning; } cui = { CHANUI_ON_NONE, false };
static int32_t vol_last = 12;                         /* uikeys.c's: the last volume above 0 */
static int32_t Pmr171UiKeys_UnmuteVol(void) { return vol_last; }
static void Pmr171UiKeys_SetUnmuteVol(int32_t vol) { vol_last = vol; }
int Pmr171ChanUi_OwnLevel(const volatile void *p, int32_t *v);
#include LV_FNS

static chan_record_t rom[6];
static void ld(uint16_t i, chan_record_t *r) { if (i < 6u) *r = rom[i]; else memset(r, 0, sizeof *r); }
static int st(uint16_t i, const chan_record_t *r) { if (i >= 6u) return -1; rom[i] = *r; return 0; }
static const struct chan_backend be = { ld, st, NULL, NULL, NULL, NULL };

static void radio(uint8_t rfg, int th, uint8_t sql, uint8_t agc, uint8_t ab, uint8_t vol, uint8_t hvol, uint8_t mic, int comp, int bass, int treble)
{
    pmr171_rfg = rfg; agc_wdsp_conf.thresh = th; ts.fm_sql_threshold = sql; agc_wdsp_conf.mode = agc; pmr171_ab = ab;
    ts.rx_gain[RX_AUDIO_SPKR].value = vol; pmr171_hvol = hvol; ts.tx_gain[TX_AUDIO_MIC] = mic; ts.tx_comp_level = (int16_t)comp;
    ts.dsp.bass_gain = bass; ts.dsp.treble_gain = treble;
}
static bool is(uint8_t rfg, int th, uint8_t sql, uint8_t agc, uint8_t ab, uint8_t vol, uint8_t hvol, uint8_t mic, int comp, int bass, int treble)
{
    return pmr171_rfg == rfg && agc_wdsp_conf.thresh == th && ts.fm_sql_threshold == sql && agc_wdsp_conf.mode == agc && pmr171_ab == ab
           && ts.rx_gain[RX_AUDIO_SPKR].value == vol && pmr171_hvol == hvol && ts.tx_gain[TX_AUDIO_MIC] == mic && ts.tx_comp_level == comp
           && ts.dsp.bass_gain == bass && ts.dsp.treble_gain == treble;
}
#define VFO  70, 30, 4, 2, 0, 12, 73, 40, -1, 2, 0        /* the radio's own */
#define ONE  40, 0, 9, 4, 1, 20, 60, 55, 6, -10, 12       /* channel 1's: preamp B */
#define TWO  100, -20, 0, 5, 0, 5, 80, 99, 13, 20, -20    /* channel 2's: the ends of the ranges */

static void save(uint16_t idx)
{
    const struct chanui_vfo v = { .rx_hz = 145500000, .tx_hz = 145500000, .mode = 5 };
    static const char name[CHAN_NAME_LEN] = "TEST";
    CHECK(chanui_store_vfo(idx, &v, name) == 0);
}

int main(void)
{
    int32_t v;
    ts.rx_gain[RX_AUDIO_SPKR].max = 30;
    chan_init(&be);
    /* a save keeps them always, where and as the stock keeps them */
    CHECK(pmr171_chan_levels == 0);                  /* off until the user turns it on */
    radio(ONE); save(1);
    radio(TWO); save(2);
    radio(VFO);
    static const uint8_t one[CHAN_LEVELS] = { 40, 20, 9, 4, 1, 20, 60, 55, 7, 10, 32 };
    CHECK((rom[1].flags & CHAN_FLAG_LEVELS) && !memcmp((const uint8_t *)&rom[1] + 0x64, one, sizeof one));
    /* channel 3: an import, or a save by an earlier build: bytes there, no mark. Channel 4 a write by CAT 0x40 */
    rom[3].rx_hz = rom[3].tx_hz = 146000000;
    memset(rom[3].levels, 0, sizeof rom[3].levels);
    rom[4] = rom[1]; rom[4].rx_hz = rom[4].tx_hz = 0;   /* emptied by an older build: the mark left behind */
    static const uint8_t wire[32] = { 0, 4, 5, 5, 0x08, 0xAF, 0x05, 0x20, 0x08, 0xAF, 0x05, 0x20 };
    CHECK(chan_write_wire(4, wire) == 0 && rom[4].rx_hz && !(rom[4].flags & CHAN_FLAG_LEVELS));
    /* one in use: a write at its frequency (a name, a tone) keeps its levels, one at another is another channel */
    static const uint8_t same[32] = { 0, 1, 5, 5, 0x08, 0xAC, 0x27, 0x60, 0x08, 0xAC, 0x27, 0x60, 3, 0, 'N', 'E', 'W' };
    CHECK(chan_write_wire(1, same) == 0 && rom[1].rx_hz == 145500000u && !memcmp(rom[1].name, "NEW", 3) && (rom[1].flags & CHAN_FLAG_LEVELS));
    const chan_record_t keep = rom[1];
    CHECK(chan_write_wire(1, wire) == 0 && rom[1].rx_hz != 145500000u && !(rom[1].flags & CHAN_FLAG_LEVELS));
    rom[1] = keep; chan_init(&be);

    /* off, the default: a recall leaves them all alone */
    n_set = 0;
    lv_apply(1); CHECK(is(VFO) && !lv_own.in && n_set == 0);
    lv_apply(CHANUI_ON_NONE); CHECK(is(VFO) && n_set == 0);

    pmr171_chan_levels = 1;
    lv_apply(CHANUI_ON_NONE); CHECK(is(VFO));
    lv_apply(1); CHECK(is(ONE) && n_mic == 1 && n_comp == 1);
    /* a settings save now: the radio's own, by each setting's address */
    CHECK(Pmr171ChanUi_OwnLevel(&ts.rx_gain[RX_AUDIO_SPKR].value, &v) && v == 12);
    CHECK(Pmr171ChanUi_OwnLevel(&agc_wdsp_conf.thresh, &v) && v == 30);
    CHECK(Pmr171ChanUi_OwnLevel(&ts.tx_comp_level, &v) && v == -1);
    CHECK(Pmr171ChanUi_OwnLevel(&pmr171_rfg, &v) && v == 70);
    CHECK(Pmr171ChanUi_OwnLevel(&pmr171_ab, &v) && v == 0);
    CHECK(Pmr171ChanUi_OwnLevel(&ts.fm_sql_threshold, &v) && v == 4);
    CHECK(Pmr171ChanUi_OwnLevel(&agc_wdsp_conf.mode, &v) && v == 2);
    CHECK(Pmr171ChanUi_OwnLevel(&pmr171_hvol, &v) && v == 73);
    CHECK(Pmr171ChanUi_OwnLevel(&ts.tx_gain[TX_AUDIO_MIC], &v) && v == 40);
    CHECK(Pmr171ChanUi_OwnLevel(&ts.dsp.bass_gain, &v) && v == 2);
    CHECK(Pmr171ChanUi_OwnLevel(&ts.dsp.treble_gain, &v) && v == 0);
    CHECK(!Pmr171ChanUi_OwnLevel(&ts.rx_gain[RX_AUDIO_SPKR].max, &v));   /* another setting: its own */
    /* channel to channel: the radio's own stay the VFO's, whatever the channel or a hand on it set */
    ts.rx_gain[RX_AUDIO_SPKR].value = 25;
    lv_apply(2); CHECK(is(TWO));
    lv_apply(CHANUI_ON_NONE); CHECK(is(VFO) && !lv_own.in);
    CHECK(!Pmr171ChanUi_OwnLevel(&pmr171_rfg, &v));
    /* a channel with none saved: the radio's own, and a change there stays */
    lv_apply(1);
    lv_apply(3); CHECK(is(VFO));
    ts.rx_gain[RX_AUDIO_SPKR].value = 15;
    lv_apply(4); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 15);
    lv_apply(1); CHECK(is(ONE));
    lv_apply(CHANUI_ON_NONE); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 15);
    ts.rx_gain[RX_AUDIO_SPKR].value = 12;
    /* a built-in channel has none; the setting off on a channel puts the radio's own back */
    lv_apply(1); lv_apply(0x8001u); CHECK(is(VFO));
    lv_apply(1); pmr171_chan_levels = 0; lv_apply(1); CHECK(is(VFO) && !lv_own.in);
    pmr171_chan_levels = 1;
    /* bytes out of range (a backup from elsewhere): held to each level's range, the volume to the user's limit */
    memset(rom[1].levels, 0xFF, sizeof rom[1].levels);
    chan_init(&be);
    lv_apply(1);
    CHECK(pmr171_rfg <= 48 && pmr171_ab == 1 && ts.rx_gain[RX_AUDIO_SPKR].value <= 30 && ts.tx_gain[TX_AUDIO_MIC] == MIC_GAIN_MAX);
    CHECK(ts.tx_comp_level == TX_AUDIO_COMPRESSION_MAX && agc_wdsp_conf.mode <= 5 && agc_wdsp_conf.thresh <= 120 && ts.dsp.bass_gain <= 20);
    lv_apply(CHANUI_ON_NONE); CHECK(is(VFO));
    /* mute is volume 0. Saved while muted: the volume from before it. A channel or the way back leaves mute on, and the
     * unmute then gives the volume of where the radio is */
    rom[1] = keep; chan_init(&be);
    radio(VFO); ts.rx_gain[RX_AUDIO_SPKR].value = 0; vol_last = 12;
    save(5); CHECK(rom[5].levels[CUI_LV_VOL] == 12 && ts.rx_gain[RX_AUDIO_SPKR].value == 0);
    lv_apply(1); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 0 && vol_last == 20 && pmr171_rfg == 40 && ts.fm_sql_threshold == 9);
    lv_apply(2); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 0 && vol_last == 5);
    lv_apply(CHANUI_ON_NONE); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 0 && vol_last == 12 && pmr171_rfg == 70);
    lv_apply(1); ts.rx_gain[RX_AUDIO_SPKR].value = (uint8_t)vol_last;   /* unmuted on the channel */
    lv_apply(CHANUI_ON_NONE); CHECK(is(VFO));                           /* muted when it came there: its volume, not 0 */
    /* a write to the channel in use, no recall: a volume turned since stays; not for another channel, one that lost its
     * levels by it, or with none in effect */
    CHECK(!lv_stay(1, 1));
    lv_apply(1);
    CHECK(lv_stay(1, 1) && !lv_stay(1, CHANUI_ON_NONE) && !lv_stay(2, 1) && !lv_stay(3, 3));
    pmr171_chan_levels = 0; CHECK(!lv_stay(1, 1)); pmr171_chan_levels = 1;
    CHECK(chan_write_wire(1, wire) == 0 && !lv_stay(1, 1));
    lv_apply(1); CHECK(is(VFO) && !lv_own.in);
    rom[1] = keep; chan_init(&be);
    /* the setting's row: off at once, in a scan too, so what an app writes next is the radio's own; on again, the channel's */
    lv_was = 1; cui.on = 1; lv_apply(1); CHECK(is(ONE));
    pmr171_chan_levels = 0; Pmr171ChanUi_LevelsSet(); CHECK(is(VFO) && !lv_own.in);
    ts.rx_gain[RX_AUDIO_SPKR].value = 7;
    pmr171_chan_levels = 1; Pmr171ChanUi_LevelsSet(); CHECK(is(ONE));
    cui.scanning = true; pmr171_chan_levels = 0; Pmr171ChanUi_LevelsSet(); CHECK(ts.rx_gain[RX_AUDIO_SPKR].value == 7 && !lv_own.in);
    pmr171_chan_levels = 1; Pmr171ChanUi_LevelsSet(); CHECK(!lv_own.in);       /* on waits for the scan's end */
    cui.scanning = false; ts.txrx_mode = TRX_MODE_TX; Pmr171ChanUi_LevelsSet(); CHECK(!lv_own.in);     /* and for receive */
    ts.txrx_mode = TRX_MODE_RX; Pmr171ChanUi_LevelsSet(); CHECK(is(ONE));
    lv_apply(CHANUI_ON_NONE); cui.on = CHANUI_ON_NONE; ts.rx_gain[RX_AUDIO_SPKR].value = 12; CHECK(is(VFO));
    /* the same level twice: nothing is set, so no gap in the audio */
    radio(TWO); n_set = n_mic = n_comp = 0;
    lv_apply(2); CHECK(is(TWO) && n_set == 0 && n_mic == 0 && n_comp == 0);

    printf("chanlevels: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
