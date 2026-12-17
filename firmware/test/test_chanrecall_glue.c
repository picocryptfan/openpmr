/* SPDX-License-Identifier: GPL-3.0-or-later
 * chan-recall-mode: a recalled channel comes up in exactly its saved mode and side, whatever the
 * dial and mode were before and whatever the LSB/USB auto-select is. Runs the real recall(),
 * save_vfo(), restore_vfo(), set_cat_mode(), set_mode(), set_mode_dig(), keyed(), fm_refused(), scan_mem(),
 * scan_prio(), scan_own_save(), scan_tick(), act() and tx_release()
 * (pmr171_chanui_glue.c; scan_step() is stubbed) and the real
 * RadioManagement_IsApplicableDemodMode() and RadioManagement_SSB_AutoSideBand() (radio_management.c),
 * cut out by the Makefile; the rest is stubbed. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_proto.h"
#include "channel_manager.h"
#include "chanui.h"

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
#define DigitalMode_None 0
#define DigitalMode_RTTY 1
#define DigitalMode_BPSK 2
#define TRX_MODE_TX 1
#define PMR171_POWER_STEPS 25
typedef int power_level_t;
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo b60 = { BAND_MODE_60 }, b20 = { BAND_MODE_20 }, b10 = { BAND_MODE_10 };
static struct { uint8_t dmod_mode, cw_lsb, digi_lsb, digital_mode, lsb_usb_auto_select, iq_freq_mode;
                uint32_t demod_mode_disable, flags1, flags2; const BandInfo *band; int power_level;
                uint8_t ptt_req, txrx_mode, fm_sql_threshold, fm_subaudible_tone_gen_select, fm_subaudible_tone_det_select;
                uint16_t filter_path; uint8_t menu_mode; } ts;
static struct { uint32_t tune_new; } df;
static struct { uint32_t rx, other; uint8_t dmod, cw_lsb, digi_lsb, digital, split, gen, det, power; uint16_t filter; } saved;
static struct { uint8_t dmod, cw_lsb, digi_lsb, digital; } sc_own;
static struct { uint8_t on, cat, mode; uint32_t hz; } sc_ret;
static enum chanui_act tx_held = CUI_A_NONE;
static uint8_t cw_shift;                       /* UHSDR's CW shift that keeps the signal: moves the dial */
static uint8_t cui_dirty;
static const char *cui_note;
static struct chanui cui;
static struct scan cui_scan;
static struct scan_out step_out;               /* what the stubbed scan_step() gives scan_tick() */
static uint8_t sc_key, sc_mem, pmr171_scan_slevel;
static uint16_t sc_last = SCAN_NO_MEM, pmr171_scan_prio;
static struct { struct { bool squelched; } fm_conf; } ads;
static struct { uint32_t s_count; } sm;
static uint32_t mode_hz;                       /* the dial when the mode was set: the order */
static uint32_t split_tx;
static chan_record_t rec[8];

static const BandInfo *RadioManagement_GetBand(uint32_t f) { return f >= 5300000u && f < 5410000u ? &b60 : &b20; }
static void RadioManagement_SetDemodMode(uint8_t d) { ts.dmod_mode = d; mode_hz = df.tune_new; if (cw_shift && d == DEMOD_CW) df.tune_new += 700u; }
static void RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t p) { (void)b; ts.power_level = p; }
static void UiDriver_UpdateDisplayAfterParamChange(void) {}
static void set_filter_path(uint16_t p) { (void)p; }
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
bool chanui_scan_mem(void *ctx, uint16_t idx, struct scan_target *t)
{ (void)ctx; if (idx >= 8) return false; t->hz = rec[idx].rx_hz; t->mode = rec[idx].rx_mode; return true; }
bool chanui_prio(uint16_t prio, struct scan_target *t) { return chanui_scan_mem(NULL, prio, t); }
bool chanui_scan_signal(bool fm, bool squelched, bool sql_off, uint32_t s_count, uint8_t level)
{ (void)fm; (void)squelched; (void)sql_off; (void)s_count; (void)level; return false; }
void chanui_scan_hz(struct chanui *u, uint32_t hz) { (void)u; (void)hz; }
void chanui_scan_state(struct chanui *u, bool scanning, uint8_t stop, uint16_t mem) { u->scanning = scanning; (void)stop; (void)mem; }
struct scan_out scan_step(struct scan *s, const struct scan_in *in) { (void)s; (void)in; return step_out; }
static uint32_t HAL_GetTick(void) { return 0; }
static void scan_begin(bool mem) { (void)mem; }
typedef struct { uint32_t dial_value; } VfoReg;
static VfoReg ovfo;
static VfoReg *other_vfo(void) { return &ovfo; }
static bool is_splitmode(void) { return false; }
static void read_vfo(struct chanui_vfo *v) { (void)v; }
void chanui_set_vfo(struct chanui *u, const struct chanui_vfo *v) { (void)u; (void)v; }

/* Pmr171ChanUi_Tick()'s other parts. chanui_key() does what chanui.c's does for the keys used here:
 * A/B in channel mode leaves for the VFO, BAND held opens the list, BAND held in the list closes it. */
static uint8_t cui_ready = 1, list_up, pmr171_scan_range;
static uint16_t pmr171_scan_from = 1, pmr171_scan_to = 1000;
static volatile uint8_t cat_mode_req = 0xFFu;
#define QN 8u
static volatile uint8_t q_key[QN], q_head, q_tail;
static volatile int32_t q_turn;
void chanui_init(struct chanui *u, uint16_t count) { memset(u, 0, sizeof *u); u->count = count; }
void chanui_set_scan(struct chanui *u, uint8_t range, uint16_t from, uint16_t to) { (void)u; (void)range; (void)from; (void)to; }
void chanui_power_steps(bool on) { (void)on; }
bool chanui_in_list(const struct chanui *u) { return u->list != 0; }
enum chanui_act chanui_cat_mode(struct chanui *u, uint8_t want) { (void)u; (void)want; return CUI_A_NONE; }
enum chanui_act chanui_turn(struct chanui *u, int delta) { (void)u; (void)delta; return CUI_A_NONE; }
enum chanui_act chanui_key(struct chanui *u, uint8_t key)
{
    if (u->list && key == CUI_K_AF_LONG) {
        u->list = 0;
        if (u->list_from != CUI_CHAN) { u->state = CUI_VFO; return CUI_A_DRAW; }
        u->state = CUI_CHAN; return CUI_A_RECALL;
    }
    if (u->state == CUI_CHAN && key == CUI_K_AB) { u->state = CUI_VFO; return CUI_A_LEAVE; }
    if ((u->state == CUI_VFO || u->state == CUI_CHAN) && key == CUI_K_AF_LONG) {
        u->list = 1; u->list_from = u->state; u->state = CUI_LIST; return CUI_A_DRAW;
    }
    return CUI_A_NONE;
}
static void list_hide(void) { list_up = 0; }
static void draw(void) {}
static void key(uint8_t k) { q_key[q_head % QN] = k; q_head++; }

#include RM_FNS
#include CHUI_FNS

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

    saved.rx = 14200000u; saved.other = 14200000u; saved.dmod = DEMOD_USB; saved.digi_lsb = 0;
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);                  /* leaving the channels: the VFO as saved */
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 14200000u);
    saved.rx = 14074000u; saved.dmod = DEMOD_DIGI; saved.digi_lsb = 1;   /* DI-L at 14 MHz, the user's */
    dial(145500000u, DEMOD_FM, 0, 0, &b10);
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);

    /* Aram, #98 round 2 */
    dial(145500000u, DEMOD_FM, 0, 0, &b20);                 /* the order: the mode set with the new dial */
    recall(0); CHECK(mode_hz == 7100000u);
    ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;                /* 1. FM channel, translation off: refused whole */
    dial(7100000u, DEMOD_LSB, 0, 0, &b20); cui_note = NULL;
    recall(3); CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB && cui_note != NULL);
    struct scan_target t;
    CHECK(!scan_mem(NULL, 3, &t) && scan_mem(NULL, 0, &t));   /* and skipped by both scans */
    pmr171_scan_prio = 3; CHECK(!scan_prio(&t));
    pmr171_scan_prio = 1; CHECK(scan_prio(&t) && t.hz == 14200000u);
    ts.iq_freq_mode = 1;
    dial(7100000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_RTTY;   /* 2. RTTY on: its side kept */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);
    dial(7100000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_None;   /* plain DIGI: USB */
    recall(5); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);
    sc_mem = 0;                                             /* 3. a 40 m LSB band scan, an FM priority channel */
    dial(7100000u, DEMOD_LSB, 0, 0, &b20);
    scan_own_save();
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 145500000u, .mode = CAT_M_NFM, .mem = SCAN_NO_MEM, .on_prio = 1 };
    scan_tick(); CHECK(df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM);
    step_out.hz = 7105000u; step_out.mode = CAT_M_LSB; step_out.on_prio = 0;     /* back to the band: its mode */
    scan_tick(); CHECK(df.tune_new == 7105000u && ts.dmod_mode == DEMOD_LSB);
    dial(7100000u, DEMOD_SAM, 0, 0, &b20); scan_own_save(); /* a SAM band scan steps on in SAM */
    step_out.hz = 7110000u; step_out.mode = CAT_M_AM;
    scan_tick(); CHECK(ts.dmod_mode == DEMOD_SAM);

    /* chan-recall-2: Aram's #98 follow-ups */
    ts.flags2 = FLAGS2_FM_MODE_ENABLE; ts.digital_mode = DigitalMode_None;
    dial(7100000u, DEMOD_LSB, 0, 0, &b20); ts.txrx_mode = TRX_MODE_TX;   /* 1. UP, DOWN or the knob while keyed */
    cui.cur = 1; act(CUI_A_RECALL);
    CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB && tx_held == CUI_A_RECALL);
    cui.cur = 3; act(CUI_A_RECALL);                         /* turned on to an FM channel: still nothing on the air */
    CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB);
    saved.rx = 14200000u; saved.dmod = DEMOD_USB; saved.digital = DigitalMode_None;
    act(CUI_A_LEAVE); CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB && tx_held == CUI_A_LEAVE);
    act(CUI_A_RECALL);
    ts.txrx_mode = 0; ts.ptt_req = 1;                      /* PTT asked, TX not on yet: still held */
    tx_release(); CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB && tx_held == CUI_A_RECALL);
    ts.ptt_req = 0;                                         /* back in RX: the channel the knob is on */
    tx_release(); CHECK(df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM && tx_held == CUI_A_NONE);
    cui.cur = 1; act(CUI_A_RECALL); CHECK(df.tune_new == 14200000u && ts.dmod_mode == DEMOD_USB);   /* in RX: at once */

    sc_mem = 0;                                             /* 2. an RTTY band scan through an FM priority channel */
    dial(7080000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_RTTY; scan_own_save();
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 145500000u, .mode = CAT_M_NFM, .mem = SCAN_NO_MEM, .on_prio = 1 };
    scan_tick(); CHECK(df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM);
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 7085000u, .mode = CAT_M_DIGI, .mem = SCAN_NO_MEM };
    scan_tick(); CHECK(df.tune_new == 7085000u && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);
    dial(7100000u, DEMOD_SAM, 0, 0, &b20); ts.digital_mode = DigitalMode_None; scan_own_save();   /* SAM the same way */
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 145500000u, .mode = CAT_M_NFM, .mem = SCAN_NO_MEM, .on_prio = 1 };
    scan_tick(); CHECK(ts.dmod_mode == DEMOD_FM);
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 7105000u, .mode = CAT_M_AM, .mem = SCAN_NO_MEM };
    scan_tick(); CHECK(ts.dmod_mode == DEMOD_SAM);

    dial(14080000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_RTTY;   /* 3. save_vfo() keeps RTTY */
    save_vfo(); CHECK(saved.digital == DigitalMode_RTTY);
    dial(145500000u, DEMOD_FM, 0, 0, &b20); ts.digital_mode = DigitalMode_None;
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1 && df.tune_new == 14080000u);
    dial(14080000u, DEMOD_DIGI, 0, 1, &b20); ts.digital_mode = DigitalMode_BPSK;   /* from PSK: RTTY, not PSK kept */
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY);

    cw_shift = 1;                                           /* 4. the CW shift doesn't move the dial */
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    recall(4); CHECK(ts.dmod_mode == DEMOD_CW && df.tune_new == 7030000u);
    saved.rx = 7025000u; saved.dmod = DEMOD_CW; saved.cw_lsb = 0; saved.digital = DigitalMode_None;
    dial(14200000u, DEMOD_USB, 0, 0, &b20);
    restore_vfo(); CHECK(ts.dmod_mode == DEMOD_CW && df.tune_new == 7025000u);
    dial(7020000u, DEMOD_CW, 0, 0, &b20); scan_own_save();  /* a CW band scan back from an FM priority channel */
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 145500000u, .mode = CAT_M_NFM, .mem = SCAN_NO_MEM, .on_prio = 1 };
    scan_tick();
    step_out = (struct scan_out){ .active = true, .retune = true, .hz = 7021000u, .mode = CAT_M_CWR, .mem = SCAN_NO_MEM };
    scan_tick(); CHECK(ts.dmod_mode == DEMOD_CW && df.tune_new == 7021000u);
    cw_shift = 0;

    /* Aram, #108: in channel mode, A/B while keyed, then BAND held. The VFO saved before the channel
     * stays the VFO (the channel must not replace it), and the list closing for TX keeps the waiting
     * restore: back in RX the radio is on the VFO again. Through Pmr171ChanUi_Tick(). */
    ts.ptt_req = 0; ts.txrx_mode = 0; tx_held = CUI_A_NONE; cui.scanning = 0;
    dial(14200000u, DEMOD_USB, 0, 0, &b20); save_vfo();
    ch(0, 7100000u, 7100000u, CAT_M_LSB); cui.state = CUI_CHAN; cui.cur = 0; recall(0);
    CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB);
    ts.txrx_mode = TRX_MODE_TX;
    key(CUI_K_AB); Pmr171ChanUi_Tick();             /* A/B in TX: the restore waits */
    CHECK(df.tune_new == 7100000u && tx_held == CUI_A_LEAVE);
    key(CUI_K_AF_LONG); Pmr171ChanUi_Tick();        /* BAND held: the list opens over the VFO state */
    CHECK(saved.rx == 14200000u && saved.dmod == DEMOD_USB);
    Pmr171ChanUi_Tick();                             /* TX closes the list */
    CHECK(!cui.list && tx_held == CUI_A_LEAVE && df.tune_new == 7100000u);
    ts.txrx_mode = 0; Pmr171ChanUi_Tick();           /* RX: the VFO back */
    CHECK(df.tune_new == 14200000u && ts.dmod_mode == DEMOD_USB && tx_held == CUI_A_NONE);

    /* Aram, #108: PTT during a scan's visit to the priority channel. The return to the old
     * channel waits for RX: nothing changes the frequency or mode on the air. */
    ch(1, 7150000u, 7150000u, CAT_M_LSB);
    dial(145500000u, DEMOD_FM, 0, 0, &b20);          /* on the priority channel */
    sc_mem = 1; cui.scanning = 1; cui.state = CUI_CHAN;
    ts.ptt_req = 1;
    step_out = (struct scan_out){ .active = false, .retune = true, .hz = 7150000u, .mode = CAT_M_LSB, .mem = 1, .stop = SCAN_STOP_PTT };
    Pmr171ChanUi_Tick();
    CHECK(!cui.scanning && df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM);
    ts.txrx_mode = TRX_MODE_TX; Pmr171ChanUi_Tick();
    CHECK(df.tune_new == 145500000u && ts.dmod_mode == DEMOD_FM);
    ts.ptt_req = 0; ts.txrx_mode = 0; Pmr171ChanUi_Tick();   /* RX: back to the old channel */
    CHECK(df.tune_new == 7150000u && ts.dmod_mode == DEMOD_LSB);
    sc_mem = 0;

    printf("chanrecall glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
