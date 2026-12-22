/* SPDX-License-Identifier: GPL-3.0-or-later
 * recall-keyed (#260, review-251b R7): the channel glue's Tick, its key queue and a scan's stop path
 * (pmr171_chanui_glue.c, cut out by the Makefile) with the real chanui and channel store; UHSDR's setters
 * are counted stubs. Keyed (TX, or a key-up asked): a channel key or knob step changes no mode, frequency,
 * filter, tone, TX VFO, power or channel, and the refusal shows at RX; BAND held saves nothing; the list
 * close waits for RX and then acts once; CAT 0x42 waits for RX and acts once; a scan stop's retune that comes in
 * TX is applied once at RX, and one that comes with the key-up asked lands at once; a move in TX wins over it; a
 * real scan's priority look (scan.c, scan_step renamed scan_step_real) goes back to the scan's channel on a key-up
 * the PTT handler holds (review-260). Each case runs in a child process, from the glue's start-up state. */
#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "channel_manager.h"
#include "chanui.h"
#include "scan.h"
#include "keys.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("    line %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define STUB static __attribute__((unused))

/* UHSDR's side, as much as the cut-out functions read */
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
#define PMR171_POWER_STEPS 25u
typedef uint8_t power_level_t;
#define FILTER_MODE_MAX 4
#define FILTER_PATH_MEM_MAX 5
#define MAX_BANDS 4
typedef struct { uint32_t tune, size; uint8_t band_mode; } BandInfo;
static BandInfo band0 = { .band_mode = 1 };   /* the VFO's band: slot 1 */
static struct { uint8_t txrx_mode, ptt_req, dmod_mode, menu_mode, power_level, fm_sql_threshold, digital_mode, cat_band_index;
                bool cw_lsb, tune, cw_text_entry, tx_stop_req, digi_lsb;
                uint32_t fm_subaudible_tone_gen_select, fm_subaudible_tone_det_select; uint16_t filter_path; uint32_t vfo_mem_mode; int32_t iq_freq_mode;
                uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX];
                float tx_power_factor; const BandInfo *band; } ts = { .band = &band0, .cat_band_index = 255 };
static struct { uint32_t tune_new, tune_old, tuning_step; } df;
static struct { struct { bool squelched; } fm_conf; } ads;
static struct { uint32_t s_count; } sm;
struct vfo_s { uint32_t dial_value; uint8_t decod_mode, digital_mode; };
typedef struct vfo_s VfoReg;
enum { VFO_A, VFO_B };
typedef uint8_t vfo_name_t;
static struct { VfoReg band[MAX_BANDS]; } vfo[2];   /* UHSDR's band memory, VFO A in use */
#define vfo_other (vfo[VFO_B].band[1])         /* the TX VFO in split: the other VFO's slot on the VFO's band */
static uint8_t pmr171_scan_range, pmr171_scan_slevel;
static uint16_t pmr171_scan_from, pmr171_scan_to;

/* what the glue asked of UHSDR */
static unsigned n_mode, n_filter, n_tones, n_split, n_power, n_read, n_draw, n_step;
static const char *shown;                      /* the note the last draw showed */
static uint32_t now_ms;
static struct scan_out next_out;               /* what scan_step gives next */
static struct scan_in last_in;
static bool split_on;                          /* set_split's last: split on */

STUB uint32_t HAL_GetTick(void) { return now_ms; }
STUB uint8_t mode_to_cat(uint8_t d) { return d; }
#define VFO_MEM_MODE_SPLIT 0x80
#define VFO_MEM_MODE_VFO_B 0x40
static uint16_t last_pick;                     /* the mode set's path: the mode's last used, as the chain takes it */
/* rm:2045: a CW mode set turns the I/Q conversion on (2 here) */
STUB void set_mode(uint8_t d, uint8_t cw_lsb) { if (d != ts.dmod_mode) { last_pick = ts.filter_path_mem[d % FILTER_MODE_MAX][0]; }
                                               if (d == DEMOD_CW && !ts.iq_freq_mode) { ts.iq_freq_mode = 2; } ts.dmod_mode = d; ts.cw_lsb = cw_lsb; n_mode++; }
STUB void set_cat_mode(uint8_t m) { if (m == DEMOD_CW && !ts.iq_freq_mode) { ts.iq_freq_mode = 2; } if (m == DEMOD_DIGI && ts.dmod_mode != DEMOD_DIGI) ts.digital_mode = 0; ts.dmod_mode = m; n_mode++; }   /* glue:89-92 */
STUB bool fm_refused(uint8_t m) { (void)m; return false; }   /* #98: FM without the I/Q shift; test_chanrecall_glue runs the real one */
STUB void set_mode_dig(uint8_t d, uint8_t cw_lsb, uint8_t digi_lsb, uint8_t dig)   /* #108: a band scan's own mode */
{ (void)digi_lsb; if (d == DEMOD_DIGI) ts.digital_mode = dig; ts.dmod_mode = d; ts.cw_lsb = cw_lsb; n_mode++; }
STUB void set_tones(uint32_t gen, uint32_t det) { ts.fm_subaudible_tone_gen_select = gen; ts.fm_subaudible_tone_det_select = det; n_tones++; }
STUB bool is_vfo_b(void) { return (ts.vfo_mem_mode & VFO_MEM_MODE_VFO_B) != 0; }
STUB uint16_t AudioFilter_GetFilterModeFromDemodMode(uint8_t d) { return d % FILTER_MODE_MAX; }   /* as set_filter_path's */
STUB struct vfo_s *other_vfo(void) { return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode]; }
/* review-260h 4: as glue:110-115, the other VFO written only with split on */
STUB void set_split(uint32_t rx, uint32_t tx) { const bool w = tx && tx != rx; if (w) other_vfo()->dial_value = tx; split_on = w; n_split++; }
/* as the glue's: a channel's path also becomes the mode's last used (filter mode: the demod mode here) */
STUB void set_filter_path(uint16_t p) { if (p) ts.filter_path_mem[ts.dmod_mode % FILTER_MODE_MAX][0] = p; ts.filter_path = p; n_filter++; }
STUB bool is_splitmode(void) { return split_on; }
STUB uint32_t Pmr171Tune_Clamp(uint32_t hz) { return hz; }
STUB uint32_t Pmr171BandPull_Recall(uint32_t hz) { return hz; }
STUB uint8_t Pmr171EepromCal_PowerSteps(void) { return 0; }
STUB uint8_t Pmr171EepromCal_StepTop(int fm) { (void)fm; return 25; }   /* steps-30: the programmer's tops, chanui's default */
/* recall-follow-2: SetPowerLevel works the drive factor out from scratch, without the keyed-move cap (radio_management.c,
 * RadioManagement_SetBandPowerFactor): pf_fresh stands for that value */
static float pf_fresh = 0.5f;
/* recall-follow-3 (review-277b): radio_management.c's cap, honoured as RadioManagement_SetBandPowerFactor honours it
 * (test_vupower); pf_seen is the factor the audio interrupt could read inside the call, pf_cap_seen the cap then */
static float pmr171_pf_cap = -1.0f;
static float pf_seen = -1.0f, pf_cap_seen = -1.0f;
STUB void RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t p)
{
    (void)b; ts.power_level = p; n_power++;
    ts.tx_power_factor = (pmr171_pf_cap >= 0 && pf_fresh > pmr171_pf_cap) ? pmr171_pf_cap : pf_fresh;
    pf_seen = ts.tx_power_factor; pf_cap_seen = pmr171_pf_cap;
}
STUB uint8_t RadioManagement_PowerStepSet(void) { n_read++; return 0; }   /* read_vfo: a save from the radio */
STUB void UiDriver_UpdateDisplayAfterParamChange(void) {}
STUB void Pmr171UiKeys_UncoverClear(int x, int w) { (void)x; (void)w; }
static bool real_scan;                         /* scan.c's own step */
struct scan_out scan_step_real(struct scan *s, const struct scan_in *in);
struct scan_out scan_step(struct scan *s, const struct scan_in *in)
{
    last_in = *in; n_step++;
    if (real_scan) return scan_step_real(s, in);
    (void)s; return next_out;
}

#define PMR171_CHANUI_ALL 0xFFFFu                  /* pmr171_chanui_glue.h */
/* the glue header's, as pmr171_chanui_glue.h has it (recall-keyed-12) */
struct pmr171_own { uint32_t rx, other, gen, det; uint8_t dmod, split, power, digital, band, ov, vb, iq; const uint16_t *fmem; };
int Pmr171ChanUi_SwapAB(void);
static unsigned n_swap;
/* ui_driver.c's UiAction_ToggleVfoAB with RadioManagement_ToggleVfoAB (rm:2828-2850): the VFO left takes df.tune_old */
STUB void UiAction_ToggleVfoAB(void)
{
    if (ts.txrx_mode == TRX_MODE_TX) return;
#if CKG_SWAP_HOOK
    if (Pmr171ChanUi_SwapAB()) return;
#endif
    const uint8_t a = is_vfo_b() ? VFO_B : VFO_A, n = a == VFO_A ? VFO_B : VFO_A, b = ts.band->band_mode;
    vfo[a].band[b].dial_value = df.tune_old; vfo[a].band[b].decod_mode = ts.dmod_mode; vfo[a].band[b].digital_mode = ts.digital_mode;
    ts.vfo_mem_mode ^= VFO_MEM_MODE_VFO_B;
    df.tune_new = vfo[n].band[b].dial_value; ts.dmod_mode = vfo[n].band[b].decod_mode; n_swap++;
}
int Pmr171ChanUi_CopyAB(void);
static unsigned n_copy;
/* ui_driver.c's UiAction_CopyVfoABQuiet: the VFO in use's frequency, mode and digital mode into the other VFO's slot */
STUB void UiAction_CopyVfoABQuiet(void)
{
#if CKG_COPY_HOOK
    if (Pmr171ChanUi_CopyAB()) return;
#endif
    const uint8_t o = is_vfo_b() ? VFO_A : VFO_B, b = ts.band->band_mode;
    vfo[o].band[b].dial_value = df.tune_new; vfo[o].band[b].decod_mode = ts.dmod_mode; vfo[o].band[b].digital_mode = ts.digital_mode; n_copy++;
}
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }   /* fix-333-14: the key-up's frequency, no split here */
#include CKG_DECL
static bool scan_fail;                         /* scan_begin finds nothing to scan */
STUB bool scan_begin(bool mem) { (void)mem; return !scan_fail; }
STUB void draw(void) { n_draw++; shown = cui_note; cui_note = NULL; }
/* unkey-order: the protection's step-down, as pmr171_txprotect_glue.c keeps it: its level given back at the
 * first unkeyed protection tick (prot_tick), which runs on its own 10 ms gate, before or after the Tick */
static int prot_pending;
static uint8_t prot_saved;
STUB int Pmr171TxProtect_RestorePending(void) { return prot_pending; }
#include CKG_FN
#ifndef CKG_MOVE_TAKEN
STUB void Pmr171ChanUi_MoveTaken(uint32_t hz, uint8_t taken, uint8_t back) { (void)hz; (void)taken; (void)back; }   /* 8d745dd6's glue has none */
#endif
STUB bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
typedef struct { uint16_t id; void *val_ptr; } ConfigEntryDescriptor;
enum { EEPROM_TX_POWER_LEVEL = 1, EEPROM_DIGI_MODE_CONF, EEPROM_FM_SUBAUDIBLE_TONE_GEN, EEPROM_FM_SUBAUDIBLE_TONE_DET,
       EEPROM_VFO_MEM_MODE, EEPROM_FREQ_CONV_MODE };
static uint32_t wr_val;                        /* the value WriteOwn stored (review-260i 5: its own cut) */
STUB uint16_t UiConfiguration_WriteConfigEntryData(const ConfigEntryDescriptor *d)
{ wr_val = d->id <= EEPROM_DIGI_MODE_CONF ? *(const uint8_t *)d->val_ptr : *(const uint32_t *)d->val_ptr; return 0; }
#include CKG_SAVEC
#include CKG_WOWN   /* ui_configuration.c's save choice (review-260h 5) */

/* recall-keyed-7: radio_management.c's PTT request (cut out by the Makefile, as test_pttwait's) over the real
 * KeyUpWait, with the settings recorded at the TX switch */
enum { TXSW_BY_OTHER, TXSW_BY_LINE };
enum { TXP_OK, TXP_REFUSED_TX_LOCK };
enum { TXR_TX_LOCK = 1, TXR_TX_DISABLED };
static uint8_t tx_by = TXSW_BY_OTHER;
STUB bool RadioManagement_IsTxDisabled(void) { return false; }
STUB bool Board_PttDahLinePressed(void) { return true; }
STUB int Pmr171Tuner_KeyWaiting(void) { return 0; }
STUB int Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return TXP_OK; }
STUB void Pmr171TxRefuse_Note(int r) { (void)r; }
static struct { int n; uint32_t hz, tx_vfo, tone; uint8_t mode, power; bool split, txoff; } keyed_on;
STUB void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_TX) {
        keyed_on.n++; keyed_on.hz = df.tune_new; keyed_on.tx_vfo = vfo_other.dial_value;
        keyed_on.tone = ts.fm_subaudible_tone_gen_select; keyed_on.mode = ts.dmod_mode; keyed_on.power = ts.power_level;
        keyed_on.split = split_on; keyed_on.txoff = chanui_tx_off(&cui);
    }
    ts.txrx_mode = m;
}
static void ptt_pass(void)
{
#define PMR171_BOARD 1
#include CKG_REQ
#undef PMR171_BOARD
}

/* the channel store: 5 FM simplex, 9 a repeater pair in another mode */
static chan_record_t ROM[CHAN_COUNT];
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static int st(uint16_t i, const chan_record_t *r) { ROM[i] = *r; return 0; }
static uint8_t bandof(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static uint8_t EXT[CHAN_COUNT][CHAN_EXT_SIZE];   /* the channels' extension: a stored power */
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { memcpy(e, EXT[i], CHAN_EXT_SIZE); return EXT[i][0] != 0; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { (void)i; (void)e; return 0; }
static const struct chan_backend BE = { ld, st, bandof, ldx, stx, NULL };
static void put(uint16_t i, uint32_t rx, uint32_t tx, uint8_t mode, uint32_t tone, uint16_t filt)
{
    memset(&ROM[i], 0, sizeof ROM[i]);
    ROM[i].rx_hz = rx; ROM[i].tx_hz = tx; ROM[i].rx_mode = ROM[i].tx_mode = mode;
    ROM[i].tx_ctcss = ROM[i].rx_ctcss = tone; ROM[i].filter_path = filt;
    strncpy(ROM[i].name, "TEST", CHAN_NAME_LEN);
}

static void rx(void)    { ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 0; }
static void tx(void)    { ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = 0; }
static void asked(void) { ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 1; }   /* PTT asked, the switch not run */
static void tick(void)  { now_ms += 10; Pmr171ChanUi_Tick(); }
static void key(uint8_t kind, uint8_t code) { Pmr171ChanUi_KeyEvent(kind, code); }

struct snap { unsigned mode, filter, tones, split, power, read; uint32_t hz, tx_vfo; uint8_t state, list; uint16_t cur, on; };
static struct snap snap(void)
{
    const struct snap s = { n_mode, n_filter, n_tones, n_split, n_power, n_read, df.tune_new, vfo_other.dial_value,
                            cui.state, cui.list, cui.cur, cui.on };
    return s;
}
static bool same(struct snap a, struct snap b)
{
    return a.mode == b.mode && a.filter == b.filter && a.tones == b.tones && a.split == b.split && a.power == b.power &&
           a.read == b.read && a.hz == b.hz && a.tx_vfo == b.tx_vfo && a.state == b.state && a.list == b.list &&
           a.cur == b.cur && a.on == b.on;
}

/* the radio's settings and the channel applied as in a, the screen aside */
static bool radio_same(struct snap a)
{
    return n_mode == a.mode && n_filter == a.filter && n_tones == a.tones && n_split == a.split && n_power == a.power &&
           df.tune_new == a.hz && vfo_other.dial_value == a.tx_vfo && cui.on == a.on;
}

/* the radio on 7.074 MHz USB in the VFO, the glue started; chan: then channel mode on 5 by CAT 0x42 at RX */
static void setup(bool chan)
{
    memset(ROM, 0, sizeof ROM);
    memset(EXT, 0, sizeof EXT);
    put(5, 146520000u, 146520000u, 5, 12, 40);
    put(9, 147000000u, 147600000u, 2, 20, 41);
    chan_init(&BE);
    df.tune_new = 7074000u; ts.dmod_mode = DEMOD_USB; ts.power_level = 2;
    rx();
    tick();
    if (!chan) return;
    Pmr171ChanUi_CatMode(1);
    tick();
    CHECK(cui.state == CUI_CHAN && cui.cur == 5 && df.tune_new == 146520000u);
}

static void c_keys(void)   /* channel keys and the knob keyed: dropped, the note at RX */
{
    setup(true);
    const struct snap a = snap();
    static const uint8_t codes[] = { KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT, KEY_MENU, KEY_AB };
    asked();                                                        /* the key-up's order: asked, TX, RX */
    key(KEYS_EV_SHORT, KEY_UP); Pmr171ChanUi_Turn(-1); tick(); CHECK(same(a, snap()));
    tx();
    for (unsigned i = 0; i < sizeof codes; i++) { key(KEYS_EV_SHORT, codes[i]); tick(); CHECK(same(a, snap())); }
    Pmr171ChanUi_Turn(1); tick(); CHECK(same(a, snap()));
    shown = NULL;
    rx();
    tick();
    CHECK(same(a, snap()));                                         /* refused, not held */
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
    tick(); CHECK(same(a, snap()));
    key(KEYS_EV_SHORT, KEY_UP); tick();                             /* at RX the keys work */
    CHECK(cui.cur == 9 && df.tune_new == 147000000u && vfo_other.dial_value == 147600000u);
}

static void c_band_held(void)   /* BAND held keyed in the VFO: no save, no list */
{
    setup(false);
    const struct snap a = snap();
    tx();
    key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(same(a, snap()));
    tick(); CHECK(same(a, snap()));
    asked();
    key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(same(a, snap()));
    rx();
    tick(); CHECK(same(a, snap()) && cui.state == CUI_VFO && !chanui_in_list(&cui));
    key(KEYS_EV_LONG, KEY_BAND); tick();                            /* at RX it saves and opens the list */
    CHECK(n_read == a.read + 1 && chanui_in_list(&cui));
}

static void c_list_close(void)   /* the list up at key-up: closed, its recall once at RX */
{
    setup(true);
    key(KEYS_EV_LONG, KEY_BAND); tick();
    CHECK(chanui_in_list(&cui));
    const struct snap a = snap();
    tx();
    tick();
    CHECK(!chanui_in_list(&cui));
    CHECK(n_mode == a.mode && n_split == a.split && n_tones == a.tones && n_filter == a.filter && df.tune_new == a.hz);
    asked();
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* recall-keyed-9: held for the close's recall */
    tick();                                                         /* design section 3: applied, the switch held */
    CHECK(n_split == a.split + 1 && n_mode == a.mode + 1 && cui.state == CUI_CHAN && df.tune_new == 146520000u);
    CHECK(!Pmr171ChanUi_KeyUpWait());
    const struct snap b = snap();
    rx(); tick(); tick(); CHECK(same(b, snap()));
}

static void c_cat_asked(void)   /* recall-keyed-9: CAT 0x42 with a key-up asked: applied at the Tick, the switch held */
{
    setup(false);
    asked();
    Pmr171ChanUi_CatMode(1);
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* recall-keyed-9: the key-up held for it */
    tick(); CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);   /* design section 3: applied, switch held */
}
static void c_cat(void)   /* CAT 0x42 in TX: waits, acts once at RX; with the menu up refused */
{
    setup(false);
    const struct snap a2 = snap();
    tx();
    /* recall-keyed-9: the 0x42 is taken at the Tick as a request (design section 5); the screen may show channel
     * mode at once (cui.state is the screen, design section 1), the radio's settings wait for RX */
    Pmr171ChanUi_CatMode(1); tick(); CHECK(radio_same(a2) && Pmr171ChanUi_KeyUpWait());
    tick(); CHECK(radio_same(a2) && Pmr171ChanUi_KeyUpWait());
    rx();
    tick();                                                         /* in TX it waits; at RX it acts, once */
    CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);
    const struct snap b = snap();
    tick(); tick(); CHECK(same(b, snap()));
    ts.menu_mode = 1;
    Pmr171ChanUi_CatMode(0); tick(); CHECK(same(b, snap()));
    ts.menu_mode = 0;
    tick(); CHECK(same(b, snap()) && cui.state == CUI_CHAN);      /* refused, not held */
}

static void c_scan_stop(void)   /* a PTT stop's retune to the scan's channel in TX: held, applied once at RX */
{
    setup(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(cui.scanning);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
    const struct snap a = snap();
    const unsigned steps = n_step;
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(n_step == steps + 1 && last_in.ptt && !cui.scanning);
    CHECK(n_mode == a.mode && df.tune_new == a.hz && cui.on == a.on && n_split == a.split);
    tick();
    asked();
    CHECK(Pmr171ChanUi_KeyUpWait());
    tick();                                                         /* design row 10, section 3: 9 in full, switch held */
    CHECK(n_mode == a.mode + 1 && ts.dmod_mode == 2 && df.tune_new == 147000000u && cui.on == 9);
    CHECK(n_split == a.split + 1 && n_tones > a.tones && !Pmr171ChanUi_KeyUpWait());
    const struct snap b = snap();
    rx(); tick(); tick(); CHECK(same(b, snap()));
}

static void scan_on(void)   /* a channel scan on 5, as scan_begin leaves it, steps faked */
{
    setup(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
}
static void c_scan_asked(void)   /* the scan's return arrives with the key-up asked: it lands at once, before the switch */
{
    scan_on();
    const struct snap a = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(last_in.ptt && !cui.scanning);
    CHECK(n_mode == a.mode + 1 && ts.dmod_mode == 2 && df.tune_new == 147000000u && cui.on == 9 && ts.ptt_req);
    const struct snap b = snap();
    tx(); tick(); CHECK(same(b, snap()));
    rx(); tick(); tick(); CHECK(same(b, snap()));                  /* not again at RX */
}
static void c_scan_moved(void)   /* a move made in TX wins over the scan's held return */
{
    scan_on();
    const struct snap a = snap();
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning && df.tune_new == a.hz);
    df.tune_new = 7100000u;                                         /* the dial, CAT or an app, in TX */
    Pmr171ChanUi_FreqMoved(146520000u, 7100000u);
    tick();
    rx(); tick(); tick();
    CHECK(df.tune_new == 7100000u && n_mode == a.mode && cui.state == CUI_VFO);
}
static void c_scan_ptt_full(void)   /* review-260b 2: a PTT stop of a memory scan at RX recalls the channel in full */
{
    scan_on();
    CHECK(Pmr171ChanUi_KeyUpWait());                                /* a key-up waits for the stop */
    const struct snap a = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };   /* outside a look: no retune */
    tick();
    CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req);
    CHECK(cui.on == 9 && df.tune_new == 147000000u && ts.dmod_mode == 2 && n_mode == a.mode + 1);
    CHECK(n_tones == a.tones + 1 && ts.fm_subaudible_tone_gen_select == 20 && n_split == a.split + 1
          && vfo_other.dial_value == 147600000u);                 /* tones and split: channel 9's */
    rx();                                                           /* a look's return: recalled once, not retuned too */
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = 5, .hz = 146520000u };
    tick();
    const struct snap b = snap();
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 147000000u, .mode = 2, .mem = 9, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(cui.on == 9 && n_mode == b.mode + 1 && n_tones == b.tones + 1 && n_split == b.split + 1);
    setup(false);                                                   /* recall-keyed-7: a band scan holds every key-up */
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(Pmr171ChanUi_KeyUpWait());
    chanui_scan_state(&cui, false, SCAN_STOP_NONE, SCAN_NO_MEM);
}
static void c_scan_vfo_txoff(void)   /* review-260c 1: a memory scan from the VFO, a PTT stop: 9's TX row and power */
{
    for (int off = 1; off >= 0; off--) {                            /* 9 with its TX off, then on */
        setup(false);
        if (off) ROM[9].flags |= CHAN_FLAG_TX_OFF;
        EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 4u;  /* stored power 4 of 5 */
        sc_mem = 1;
        chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
        next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 147000000u, .mode = 2 };
        tick();
        /* row 9: a scan step leaves `on` as it was (none; the second pass starts on 9, applied by the first's stop) */
        CHECK(cui.state == CUI_VFO && cui.on == (off ? CHANUI_ON_NONE : 9) && cui.scan_on == 9 && chanui_tx_off(&cui) == off);
        CHECK(Pmr171ChanUi_KeyUpWait());
        asked();
        next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };
        tick();
        CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req && cui.state == CUI_VFO);
        CHECK(cui.on == 9 && df.tune_new == 147000000u && ts.dmod_mode == 2 && vfo_other.dial_value == 147600000u);
        CHECK(chanui_tx_off(&cui) == off);                         /* the handler refuses on it (rm:1569), or keys */
        CHECK(ts.power_level == CHANUI_POWERS - 4u);                /* at 9's stored power */
    }
}
static void c_look_gone(void)   /* review-260c 2: a look return to a channel emptied in the look: the scan's own */
{
    scan_on();                                                      /* channel mode on 5 */
    ROM[9].flags |= CHAN_FLAG_TX_OFF;
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 1u;
    const uint8_t pw = ts.power_level;
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 147000000u, .mode = 2 };
    tick();                                                         /* the look on the priority channel 9 */
    CHECK(df.tune_new == 147000000u && ts.dmod_mode == 2 && chanui_tx_off(&cui));
    ROM[5].rx_hz = 0;                                               /* 5 cleared during the look */
    asked();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 146520000u, .mode = 5, .mem = 5, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning && ts.ptt_req);
    CHECK(df.tune_new == 146520000u && ts.dmod_mode == 5);          /* not the priority channel's */
    CHECK(!chanui_tx_off(&cui) && ts.power_level == pw);           /* nor its TX row or power */
}
static void c_cat_sweep(void)   /* review-260c 3: a CAT 0x42 held in TX, the SWR sweep's own step: still acts at RX */
{
    setup(false);
    tx(); ts.tune = true;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7100000u;
    Pmr171ChanUi_FreqMoved(7074000u, 7100000u);                     /* swrsweep_glue's step */
    tick();
    ts.tune = false; rx(); tick();
    /* review-260c 3 given up by the design (section 6, "last writer wins"): the sweep's step drops the 0x42 */
    CHECK(cui.state == CUI_VFO && df.tune_new == 7100000u);
}
static void c_cat_moved(void)   /* review-260b 3: a CAT 0x42 held in TX from the VFO, then a move in TX: dropped */
{
    setup(false);
    tx();
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7100000u;                                         /* CAT, the dial or an app, in TX */
    Pmr171ChanUi_FreqMoved(7074000u, 7100000u);
    tick();
    rx(); tick(); tick();
    CHECK(cui.state == CUI_VFO && df.tune_new == 7100000u);
    asked();                                                        /* the same with the key-up only asked */
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_new = 7120000u;
    Pmr171ChanUi_FreqMoved(7100000u, 7120000u);
    rx(); tick(); tick();
    CHECK(cui.state == CUI_VFO && df.tune_new == 7120000u);
    Pmr171ChanUi_CatMode(1); tick();                                /* at RX it still acts */
    CHECK(cui.state == CUI_CHAN && df.tune_new == 146520000u);
}
static void c_scan_moved_vfo(void)   /* review-260b 4: a band scan's held return, then a move in TX: the move wins */
{
    setup(false);
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .mem = SCAN_NO_MEM, .hz = 7080000u };
    tick();
    tx();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 7074000u, .mode = DEMOD_USB, .mem = SCAN_NO_MEM, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(!cui.scanning);
    df.tune_new = 7100000u;
    Pmr171ChanUi_FreqMoved(7080000u, 7100000u);
    rx(); tick(); tick();
    CHECK(df.tune_new == 7100000u && cui.state == CUI_VFO);
}
static bool only5(void *ctx, uint16_t i, struct scan_target *t)
{
    (void)ctx;
    if (i != 5) return false;
    t->hz = 146520000u; t->mode = 5;
    return true;
}
static void c_prio_look(void)   /* scan.c's own step: a key-up asked in the priority look goes back to 5, TX row on */
{
    setup(true);
    ROM[9].flags |= CHAN_FLAG_TX_OFF;                               /* the priority channel has its TX off */
    real_scan = true;
    ts.fm_sql_threshold = 5; ads.fm_conf.squelched = true;          /* nothing heard */
    struct scan_cfg c;
    scan_defaults(&c);
    CHECK(scan_start_memory(&cui_scan, &c, only5, NULL, CHAN_COUNT, 5, now_ms) == 0);
    const struct scan_target pt = { 147000000u, 2 };
    scan_set_priority(&cui_scan, &pt);
    scan_set_priority_mem(&cui_scan, 9);
    sc_mem = 1; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) { CHECK(Pmr171ChanUi_KeyUpWait()); tick(); }
    CHECK(cui_scan.on_prio && Pmr171ChanUi_KeyUpWait());
    CHECK(df.tune_new == 147000000u && cui.on == 5 && cui.scan_on == 9 && chanui_tx_off(&cui));   /* row 9: the look's row */
    asked();                                                        /* the PTT handler holds it (test_pttwait) */
    tick();
    CHECK(!cui.scanning && !Pmr171ChanUi_KeyUpWait() && ts.ptt_req);  /* the hold ends: the handler keys */
    CHECK(df.tune_new == 146520000u && ts.dmod_mode == 5 && cui.on == 5 && !chanui_tx_off(&cui));
    const struct snap b = snap();
    tx(); tick(); rx(); tick(); tick();
    CHECK(same(b, snap()));
}
static void c_keys_asked(void)   /* a key in the asked window only: its note waits for RX, drawn once */
{
    setup(true);
    const struct snap a = snap();
    shown = NULL;
    asked();
    key(KEYS_EV_SHORT, KEY_UP); tick(); CHECK(same(a, snap()));
    CHECK(shown == NULL);                                           /* not before the TX screen */
    tx(); tick(); CHECK(shown == NULL);
    const unsigned d = n_draw;
    rx(); tick();
    CHECK(same(a, snap()));
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
    CHECK(n_draw == d + 1u);
    shown = NULL; tick(); CHECK(shown == NULL && n_draw == d + 1u);   /* once */
    asked(); key(KEYS_EV_SHORT, KEY_UP); tick();                    /* a key-up asked and refused: back to RX */
    CHECK(shown == NULL);
    rx(); tick();
    CHECK(same(a, snap()));
    CHECK(shown && !strcmp(shown, "Channel keys do nothing in TX"));
}

/* recall-keyed-7: the main loop's order: the PTT handler, the Tick, the handler again */
static void key_up(void) { keyed_on.n = 0; asked(); ptt_pass(); tick(); ptt_pass(); }
/* recall-keyed-7: scan.c's own steps through the PTT handler; 5 and 9 while stored */
static bool rom_mem(void *ctx, uint16_t i, struct scan_target *t)
{
    (void)ctx;
    if ((i != 5 && i != 9) || !ROM[i].rx_hz) return false;
    t->hz = ROM[i].rx_hz; t->mode = ROM[i].rx_mode;
    return true;
}
static void quiet(void) { ts.fm_sql_threshold = 5; ads.fm_conf.squelched = true; sm.s_count = 0; pmr171_scan_slevel = 9; }
static void row9(void)   /* 9: TX off, stored power 4 of 5 */
{
    ROM[9].flags |= CHAN_FLAG_TX_OFF;
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 4u;
}
static void band_to_prio(void)   /* a band scan on 40 m USB from the VFO, priority 9, up to its look */
{
    setup(false);
    row9();
    act(CUI_A_SCAN_BAND);
    real_scan = true;
    quiet();
    struct scan_cfg c;
    scan_defaults(&c);
    CHECK(scan_start_band(&cui_scan, &c, 7000000u, 7300000u, 1000u, DEMOD_USB, 7074000u, now_ms) == 0);
    const struct scan_target pt = { 147000000u, 2 };
    scan_set_priority(&cui_scan, &pt);
    scan_set_priority_mem(&cui_scan, 9);
    sc_mem = 0; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !cui_scan.on_prio; i++) tick();
    CHECK(cui_scan.on_prio && df.tune_new == 147000000u && Pmr171ChanUi_KeyUpWait());
}
static bool on9(void)   /* the key-up went out on 9 in full */
{
    return keyed_on.n == 1 && keyed_on.hz == 147000000u && keyed_on.mode == 2 && keyed_on.tone == 20 && keyed_on.split
           && keyed_on.tx_vfo == 147600000u && keyed_on.txoff && keyed_on.power == CHANUI_POWERS - 4u && cui.on == 9;
}
static void k_band_prio(void)   /* review-260d 1: a band scan held on its priority channel: 9 recalled in full */
{
    band_to_prio();
    ads.fm_conf.squelched = false; sm.s_count = 40;                 /* 9 heard */
    for (int i = 0; i < 1000 && cui_scan.phase != SCAN_HOLD; i++) tick();
    CHECK(cui_scan.phase == SCAN_HOLD && cui_scan.on_prio);
    key_up();
    CHECK(!cui.scanning);
    CHECK(on9());
}
static void k_band_look(void)   /* a key-up in a band scan's look: the band's frequency, the VFO's settings */
{
    band_to_prio();
    const uint32_t back = cui_scan.ret.hz;
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == back && keyed_on.mode == DEMOD_USB);
    CHECK(keyed_on.tone == 0 && !keyed_on.split && !keyed_on.txoff && keyed_on.power == 2 && cui.on == CHANUI_ON_NONE);
}
static uint8_t mem_resume = 0xFFu;   /* recall-keyed-12: mem_to's resume, else scan_defaults' */
static void mem_to(bool chan, uint16_t from, uint16_t to)   /* a memory scan of 5 and 9 from from, up to to */
{
    act(CUI_A_SCAN_MEM);
    CHECK(cui.state == (chan ? CUI_CHAN : CUI_VFO));
    real_scan = true;
    quiet();
    struct scan_cfg c;
    scan_defaults(&c);
    if (mem_resume != 0xFFu) c.resume = mem_resume;
    CHECK(scan_start_memory(&cui_scan, &c, rom_mem, NULL, CHAN_COUNT, from, now_ms) == 0);
    sc_mem = 1; sc_last = SCAN_NO_MEM;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    for (int i = 0; i < 1000 && !(cui_scan.idx == to && df.tune_new == ROM[to].rx_hz); i++) tick();
    CHECK(cui_scan.idx == to && df.tune_new == ROM[to].rx_hz && Pmr171ChanUi_KeyUpWait());
}
static void k_mem_vfo(void)   /* a memory scan from the VFO stopped on 9: 9 in full */
{
    setup(false);
    row9();
    mem_to(false, 5, 9);
    key_up();
    CHECK(!cui.scanning && on9() && cui.state == CUI_VFO);
}
static void k_mem_chan(void)   /* a memory scan from channel mode stopped on 9: 9 in full */
{
    setup(true);
    row9();
    mem_to(true, 5, 9);
    key_up();
    CHECK(!cui.scanning && on9() && cui.state == CUI_CHAN);
}
static void k_mem_gone(void)   /* review-260d 2: from repeater 9, a stop on 5 emptied in the scan: the VFO's settings */
{
    setup(true);                                                    /* the VFO saved: USB, power 2, no tone */
    row9();
    key(KEYS_EV_SHORT, KEY_UP); tick();                             /* 5 to 9 at RX */
    CHECK(split_on && ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == CHANUI_POWERS - 4u);
    mem_to(true, 9, 5);
    ROM[5].rx_hz = 0;                                               /* 5 cleared during the scan (USB, the link) */
    key_up();
    CHECK(!cui.scanning && keyed_on.n == 1 && keyed_on.hz == 146520000u && keyed_on.mode == 5);
    CHECK(!keyed_on.split && keyed_on.tone == 0 && keyed_on.power == 2);   /* not 9's split, tone or power */
    CHECK(!keyed_on.txoff && cui.on == CHANUI_ON_NONE);
}

/* recall-keyed-8: the design's table (docs/reports/recall-keyed-design.md section 5). Made-up values: the VFO on
 * 145.500 MHz FM, no tone, split off, power level 1 (not 3: 9's stored 2 is level 3); 5: 146.520 RX, 147.120 TX,
 * tone 12, power 0 ("as VFO"), TX row off; 9: 146.940 simplex, mode 2, tone 20, power 2, TX row on */
#define VFO_HZ  145500000u
#define VFO_PWR 1u
#define MOVE_HZ 146600000u
static void setup2(bool chan)
{
    memset(ROM, 0, sizeof ROM);
    memset(EXT, 0, sizeof EXT);
    put(5, 146520000u, 147120000u, DEMOD_FM, 12, 0);
    ROM[5].flags |= CHAN_FLAG_TX_OFF;
    put(9, 146940000u, 146940000u, 2, 20, 0);
    EXT[9][0] = CHANUI_EXT_VERSION; EXT[9][CHANUI_EXT_POWER] = 2u;
    chan_init(&BE);
    df.tune_new = VFO_HZ; ts.dmod_mode = DEMOD_FM; ts.power_level = VFO_PWR;
    ts.fm_subaudible_tone_gen_select = ts.fm_subaudible_tone_det_select = 0;
    split_on = false; vfo_other.dial_value = 0;
    rx();
    tick();
    if (!chan) return;
    Pmr171ChanUi_CatMode(1);
    tick();
    CHECK(cui.state == CUI_CHAN && cui.cur == 5 && df.tune_new == 146520000u);
}
enum { E5, E9, EV, EH, E5W, E5T, E9U };   /* 5, 9, the VFO's own, HERE (a frequency, split off, the VFO's tone and power), 5 rewritten */
static bool went(int e, uint32_t here_hz)
{
    static const char *const nm[] = { "5", "9", "VFO", "here", "5 rewritten", "5 TX on", "9 in USB" };
    const struct { uint32_t hz, txhz, tone; uint8_t mode, power; bool split, txoff; } x[] = {
        { 146520000u, 147120000u, 12, DEMOD_FM, VFO_PWR, true, true },
        { 146940000u, 0, 20, 2, CHANUI_POWERS - 2u, false, false },
        { VFO_HZ, 0, 0, DEMOD_FM, VFO_PWR, false, false },
        { here_hz, 0, 0, 0xFF, VFO_PWR, false, false },
        { 146550000u, 147150000u, 12, DEMOD_FM, VFO_PWR, true, true },
        { 146520000u, 147120000u, 12, DEMOD_FM, VFO_PWR, true, false },
        { 146940000u, 0, 20, DEMOD_USB, CHANUI_POWERS - 2u, false, false } };
    const bool ok = keyed_on.n == 1 && keyed_on.hz == x[e].hz && keyed_on.tone == x[e].tone && keyed_on.power == x[e].power
                    && keyed_on.split == x[e].split && keyed_on.txoff == x[e].txoff && chanui_tx_off(&cui) == x[e].txoff
                    && (!x[e].split || keyed_on.tx_vfo == x[e].txhz) && (x[e].mode == 0xFF || keyed_on.mode == x[e].mode);
    if (!ok)
        printf("    keyed %d: %u/%u tone %u mode %u power %u split %d txoff %d; expected %s\n", keyed_on.n,
               (unsigned)keyed_on.hz, (unsigned)keyed_on.tx_vfo, (unsigned)keyed_on.tone, keyed_on.mode, keyed_on.power,
               keyed_on.split, keyed_on.txoff, nm[e]);
    return ok;
}
static void to9(void)     { key(KEYS_EV_SHORT, KEY_UP); tick(); CHECK(cui.on == 9 && df.tune_new == 146940000u); }
static void g_up(void)    { key(KEYS_EV_SHORT, KEY_UP); }
static void g_ab(void)    { key(KEYS_EV_SHORT, KEY_AB); }
static void g_cat1(void)  { Pmr171ChanUi_CatMode(1); }
static void g_cat0(void)  { Pmr171ChanUi_CatMode(0); }
static void g_move(void)  { const uint32_t f = df.tune_new; df.tune_new = MOVE_HZ; Pmr171ChanUi_FreqMoved(f, MOVE_HZ); }
static void g_taken(void) { g_move(); Pmr171ChanUi_MoveTaken(MOVE_HZ, true, false); }   /* recall-follow-2: ChangeFrequency takes it */
#ifndef CKG_OLD
static void g_write5(void) { chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0); Pmr171ChanUi_ChanTouched(5); }
static void g_del5(void)   { chan_record_t r = *chan_get(5); r.rx_hz = r.tx_hz = 0; CHECK(chan_write_record(5, &r) == 0); Pmr171ChanUi_ChanTouched(5); }
#endif
static void p_list5(void)  { key(KEYS_EV_LONG, KEY_BAND); tick(); CHECK(chanui_in_list(&cui));   /* 5 edited in the list */
                            chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0); }
static void g_listclose(void) { key(KEYS_EV_LONG, KEY_BAND); }      /* BAND held again: the list closed, 5 recalled */
static void g_edit5(void) { CHECK(chanui_edit(5, CUI_I_TX, -1) == 0); act(CUI_A_RECALL); }   /* the menu's edit, its recall */
static void g_clear5(void) { chan_record_t r = *chan_get(5); r.rx_hz = r.tx_hz = 0; r.flags &= ~(CHAN_FLAG_SKIP | CHAN_FLAG_TX_OFF);
                             CHECK(chan_write_record(5, &r) == 0); cui.cur = 9; act(CUI_A_RECALL); }   /* as chanui's Clear steps on */
static void g_mode(void)  { ts.dmod_mode = DEMOD_USB; CHECK(!Pmr171ChanUi_KeyUpWait()); }   /* row 7: not a transition */
static void g_scan(void)  { act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
                            CHECK(Pmr171ChanUi_KeyUpWait());
                            next_out = (struct scan_out){ .active = false, .retune = true, .hz = VFO_HZ, .mode = DEMOD_FM,
                                                          .mem = SCAN_NO_MEM, .stop = SCAN_STOP_PTT }; }
#ifndef CKG_OLD
static void g_region(void) { chan_record_t r = *chan_get(5); r.rx_hz = 146550000u; r.tx_hz = 147150000u; CHECK(chan_write_record(5, &r) == 0);
                             Pmr171ChanUi_ChanTouched(PMR171_CHANUI_ALL); }   /* a region's set: every channel */
#endif
struct krow { const char *name; bool chan; void (*pre)(void); void (*go)(void); int e[3]; };
static const struct krow KROWS[] = {
    { "1 step 5 to 9",                 true,  NULL, g_up,   { E9, E5, E5 } },   /* keys are dropped keyed */
    { "1 step 9 to 5: power 0, the VFO's", true, to9, g_up, { E5, E9, E9 } },
    { "2 CAT 0x42 1 from the VFO",     false, NULL, g_cat1, { E5, E5, E5 } },
    { "3 CAT 0x42 0 from 9",           true,  to9,  g_cat0, { EV, EV, EV } },
    { "3 A/B from 5",                  true,  NULL, g_ab,   { EV, E5, E5 } },
    { "6 move off 5 (review-260e 1)",  true,  NULL, g_move, { EH, EH, EH } },
    { "6 move off 9",                  true,  to9,  g_move, { EH, EH, EH } },
    { "4 list closed on 5, 5 edited in it", true, p_list5, g_listclose, { E5W, E5, E5W } },
    { "5 menu edit: 5's TX row on",     true,  NULL, g_edit5,  { E5T, E5T, E5T } },
    { "5 Clear of 5: on to 9",          true,  NULL, g_clear5, { E9, E9, E9 } },
    { "7 mode change on 9, no move",    true,  to9,  g_mode,   { E9U, E9U, E9U } },
    { "8 scan from the VFO, stopped where it began", false, NULL, g_scan, { EV, EV, EV } },
#ifndef CKG_OLD
    { "12 USB write of 5 in use",      true,  NULL, g_write5, { E5W, E5W, E5W } },
    { "12 USB delete of 5 in use",     true,  NULL, g_del5, { E9, E9, E9 } },
    { "12 region set, 5 in use",       true,  NULL, g_region, { E5W, E5W, E5W } },
    { "12 region set in the VFO state", false, NULL, g_region, { EV, EV, EV } },
#endif
};
static const struct krow *KR;
static int KT;   /* 0 done at RX, then a key-up; 1 done with the key-up asked; 2 done in TX, unkey, a key-up */
static void t_krow(void)
{
    setup2(KR->chan);
    if (KR->pre) KR->pre();
    if (KT == 0) { KR->go(); tick(); key_up(); }
    else if (KT == 1) { keyed_on.n = 0; asked(); KR->go(); ptt_pass(); tick(); ptt_pass(); }
    else { tx(); KR->go(); tick(); rx(); key_up(); }
    CHECK(went(KR->e[KT], MOVE_HZ));
}
static void k_scan_start_named(void)   /* review-260e 2: a scan started with 9 applied in the VFO state keeps the VFO's own */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    act(CUI_A_SCAN_BAND);                                           /* scan_begin is cut out: the glue's own start step */
    g_move(); tick(); key_up();
    CHECK(went(EH, MOVE_HZ));
}
static void k_vfo_stop_saves(void)   /* review-260e 3: after a VFO-mode stop on 9, BAND held and CAT 0x42 1 save nothing of 9's */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    key(KEYS_EV_LONG, KEY_BAND); tick();                            /* the list */
    key(KEYS_EV_SHORT, KEY_LEFT); tick();                           /* closed */
    g_cat1(); tick(); g_cat0(); tick();                             /* channel mode and back: the VFO's own */
    key_up();
    CHECK(went(EV, 0));
}
static void k_look_chan(void)   /* rows 9 and 11 in channel mode on 5: a look on 9 moves the frequency and mode only */
{
    setup2(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    CHECK(df.tune_new == 146940000u && ts.dmod_mode == 2 && cui.on == 5 && cui.scan_on == 9 && Pmr171ChanUi_KeyUpWait());
    CHECK(ts.fm_subaudible_tone_gen_select == 12 && split_on && chanui_tx_off(&cui));   /* 5's still: `on` unchanged */
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 5, .hz = 146520000u, .mode = DEMOD_FM };
    tick();                                                         /* row 11: the return */
    CHECK(df.tune_new == 146520000u && cui.on == 5 && Pmr171ChanUi_KeyUpWait());
    next_out = (struct scan_out){ .active = false, .mem = 5, .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(E5, 0));
}
static void k_look_vfo(void)   /* rows 9 and 11 from the VFO: a look on 9 and the band's return keep the VFO's tone and power */
{
    setup2(false);
    sc_mem = 0;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    CHECK(df.tune_new == 146940000u && cui.on == CHANUI_ON_NONE && !chanui_tx_off(&cui) && Pmr171ChanUi_KeyUpWait());
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == VFO_PWR && !split_on);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = SCAN_NO_MEM, .hz = MOVE_HZ, .mode = DEMOD_FM };
    tick();
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = MOVE_HZ, .mode = DEMOD_FM, .mem = SCAN_NO_MEM,
                                  .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(EH, MOVE_HZ));
}
static void k_scan_cat_move(void)   /* review-260e 4 (the owner's call, as built): a CAT move in a scan is the scan's; a PTT
                                       stop on 9 keys 9 in full, never the move's frequency with 9's settings */
{
    setup2(true);
    sc_mem = 1;
    chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    next_out = (struct scan_out){ .active = true, .retune = true, .mem = 9, .hz = 146940000u, .mode = 2 };
    tick();
    g_move();
    CHECK(cui.scanning && Pmr171ChanUi_KeyUpWait());
    next_out = (struct scan_out){ .active = false, .mem = 9, .stop = SCAN_STOP_PTT };
    key_up();
    CHECK(!cui.scanning && went(E9, 0));
}
#ifndef CKG_OLD
static void k_del_vfo(void)   /* row 12: 9 applied in the VFO state (a VFO-mode stop), deleted over USB: HERE, not 9's */
{
    setup2(false);
    mem_to(false, 5, 9);
    key_up();
    CHECK(went(E9, 0) && cui.state == CUI_VFO);
    rx(); real_scan = false;
    chan_record_t r = *chan_get(9); r.rx_hz = r.tx_hz = 0;
    CHECK(chan_write_record(9, &r) == 0);
    Pmr171ChanUi_ChanTouched(9);
    CHECK(Pmr171ChanUi_KeyUpWait());
    key_up();
    CHECK(went(EH, 146940000u) && cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO);
}
#endif
#ifndef CKG_OLD
static void k_poweroff(void)   /* row 14: powering off on 9: the saves see the VFO's own, no channel named */
{
    setup2(true);
    to9();
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_FM && ts.fm_subaudible_tone_gen_select == 0);
    CHECK(ts.power_level == VFO_PWR && !split_on && cui.on == CHANUI_ON_NONE && !chanui_tx_off(&cui));
}
static void k_poweroff_keyed(void)   /* recall-follow 1: powering off keyed on 9 applies nothing; the save is the VFO's */
{
    setup2(true);
    to9();
    tx();
    const struct snap a = snap();
    Pmr171ChanUi_PowerOff();
    CHECK(same(a, snap()) && ts.txrx_mode == TRX_MODE_TX && cui.on == 9 && df.tune_new == 146940000u);
    struct pmr171_own o;
    CHECK(Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ && o.power == VFO_PWR && o.gen == 0 && !o.split);
}
static void k_move_keyed(void)   /* recall-follow 2: a keyed move off 9: the VFO's tones at once, power never raised */
{
    setup2(true);
    to9();
    CHECK(ts.power_level == 3u && ts.fm_subaudible_tone_gen_select == 20);
    tx();
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == 3u);   /* VFO_PWR 1 is a raise: at RX */
    rx(); tick();
    CHECK(ts.power_level == VFO_PWR && cui.on == CHANUI_ON_NONE);
}
static void k_move_keyed_lower(void)   /* recall-follow 2: the VFO at level 4, less than 9's 3: lowered at once */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    CHECK(ts.power_level == 3u);
    tx();
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && ts.power_level == 4u);   /* a lowering: at once */
    rx(); tick();
    CHECK(ts.power_level == 4u && cui.on == CHANUI_ON_NONE);
}
static void k_move_keyed_equal(void)   /* recall-follow-2 (review-277 rank 2): 9 with no power of its own: no power call */
{
    setup2(true);
    EXT[9][0] = 0;
    to9();
    CHECK(ts.power_level == VFO_PWR);
    tx();
    ts.tx_power_factor = 0.2f;   /* the key-up's, capped by the keyed moves (MoveFactor) */
    const unsigned p = n_power;
    g_taken();
    CHECK(ts.fm_subaudible_tone_gen_select == 0 && n_power == p && ts.tx_power_factor == 0.2f);
}
static void k_move_keyed_factor(void)   /* recall-follow-2 (review-277 rank 2): a lowering never raises the factor; a second move calls nothing */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    g_taken();
    CHECK(ts.power_level == 4u && ts.tx_power_factor <= 0.2f);
    const unsigned p = n_power;
    const float f = ts.tx_power_factor;
    const uint32_t a = df.tune_new;
    df.tune_new = MOVE_HZ + 25000u;
    Pmr171ChanUi_FreqMoved(a, df.tune_new);
    Pmr171ChanUi_MoveTaken(df.tune_new, true, false);
    CHECK(n_power == p && ts.tx_power_factor == f && ts.power_level == 4u);
}
static void k_move_keyed_refused(void)   /* recall-follow-2 (review-277 rank 3): a move the relay rule refuses applies nothing */
{
    setup2(true);
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    const struct snap a = snap();
    const uint8_t st = cui.state;
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ, false, true);   /* the relay rule: the dial back */
    CHECK(!want.set && cui.state == st);          /* recall-follow-3: no HERE request left, channel mode as it was */
    df.tune_new = 146940000u;                     /* the dial back (df.tune_old) */
    Pmr171ChanUi_MoveTaken(146940000u, true, false);     /* the main loop's next pass, on 9's frequency */
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && ts.tx_power_factor == 0.2f);
    CHECK(n_tones == a.tones && n_power == a.power);
    rx(); tick();                                 /* recall-follow-3: the radio stays on 9 at RX */
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && cui.on == 9 && df.tune_new == 146940000u);
}
static void k_move_keyed_offband(void)   /* recall-follow-4 (#277): refused off the band, the dial moves on in RX: no restore */
{
    setup2(true);
    to9();
    tx();
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ, false, false);
    CHECK(want.set);                              /* the move's HERE request stands */
    rx(); tick();                                 /* unkeyed; ChangeFrequency left df.tune_new at the move */
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ);
    CHECK(ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);   /* the VFO's own, not 9's */
}
static void k_move_keyed_twice(void)   /* recall-follow-4 (#277): two keyed moves, then a refusal: the state before both */
{
    setup2(true);
    to9();
    tx();
    const uint8_t st = cui.state;
    g_move();
    df.tune_new = MOVE_HZ + 25000u;
    Pmr171ChanUi_FreqMoved(MOVE_HZ, MOVE_HZ + 25000u);
    Pmr171ChanUi_MoveTaken(MOVE_HZ + 25000u, false, true);
    CHECK(!want.set && cui.state == st && cui.on == 9);
}
static void k_move_keyed_cap(void)   /* recall-follow-3 (review-277b): a lowering's factor never shows above its value before */
{
    setup2(false);
    ts.power_level = 4u;
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    pf_fresh = 0.9f;                       /* the lower step's own row above the key-up's capped value */
    pf_seen = pf_cap_seen = -1.0f;
    const unsigned p = n_power;
    g_taken();
    CHECK(n_power == p + 1u && ts.power_level == 4u);
    CHECK(pf_cap_seen == 0.2f && pf_seen == 0.2f && ts.tx_power_factor == 0.2f && pmr171_pf_cap < 0);
    pf_fresh = 0.5f;
}
static void k_move_keyed_other_dial(void)   /* recall-follow-3 (review-277b): ChangeFrequency's dial not the move's: nothing applied */
{
    setup2(true);
    to9();
    tx();
    ts.tx_power_factor = 0.2f;
    const struct snap a = snap();
    g_move();
    Pmr171ChanUi_MoveTaken(MOVE_HZ + 12500u, true, false);
    CHECK(ts.fm_subaudible_tone_gen_select == 20 && ts.power_level == 3u && ts.tx_power_factor == 0.2f);
    CHECK(n_tones == a.tones && n_power == a.power);
}
static void k_move_keyed_rekey(void)   /* recall-follow-2 goal 2: a key-up before the RX apply waits for it; split until RX */
{
    setup2(false);
    ROM[5].flags &= ~CHAN_FLAG_TX_OFF;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on);
    tx();
    g_taken();
    CHECK(split_on && ts.fm_subaudible_tone_gen_select == 0);   /* split waits for RX */
    keyed_on.n = 0;
    asked(); ptt_pass();
    CHECK(keyed_on.n == 0 && Pmr171ChanUi_KeyUpWait() && split_on);   /* held: no TX on 5's split */
    tick(); ptt_pass();
    CHECK(keyed_on.n == 1 && !keyed_on.split && keyed_on.hz == MOVE_HZ && keyed_on.power == VFO_PWR && keyed_on.tone == 0);
}
static void k_poweroff_vfo(void)   /* row 14: powering off in the VFO state changes nothing */
{
    setup2(false);
    const uint32_t n = n_tones + n_power + n_split;
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && n_tones + n_power + n_split == n);
}
static void k_scan_fail(void)   /* review-260f 1: a memory scan from the VFO that finds nothing keeps no snapshot */
{
    setup2(false);
    scan_fail = true;
    act(CUI_A_SCAN_MEM);                                            /* the stub's start: nothing to scan */
    CHECK(!cui.scanning);
    ts.power_level = 3u; df.tune_new = MOVE_HZ; Pmr171ChanUi_FreqMoved(VFO_HZ, MOVE_HZ);   /* the VFO changed after */
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5);
    key_up();
    CHECK(keyed_on.n == 1 && keyed_on.power == 3u);                /* 5 stores no power: the VFO's own now */
    rx(); Pmr171ChanUi_CatMode(0); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && ts.power_level == 3u);
}
static void k_autosave(void)   /* review-260g 2 (replaces review-260f 2's skip): the autosave runs on a channel, menu
                                * settings as they are; ui_configuration.c's save stores the VFO's own in its place */
{
    CHECK(CKG_AUTOSAVE_NAMED == 0 && CKG_SAVE_OWN == 1);           /* no skip in ui_driver.c; the save asks SaveOwn */
#ifdef CKG_SAVE
    struct pmr171_own o;
    setup2(false);
    CHECK(!Pmr171ChanUi_SaveOwn(&o));                               /* the VFO: its live values */
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && df.tune_new == 146520000u && split_on && ts.fm_subaudible_tone_gen_select == 12);
    memset(&o, 0xA5, sizeof o);
    CHECK(Pmr171ChanUi_SaveOwn(&o));
    CHECK(o.rx == VFO_HZ && o.dmod == DEMOD_FM && o.power == VFO_PWR && o.gen == 0 && o.det == 0 && !o.split && o.other == 0);
    to9();
    CHECK(ts.power_level != VFO_PWR && Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ && o.power == VFO_PWR && o.gen == 0);
    g_move(); CHECK(Pmr171ChanUi_SaveOwn(&o) && o.rx == VFO_HZ);    /* HERE waiting: 9's settings still in effect */
    tick(); CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && !Pmr171ChanUi_SaveOwn(&o));
#endif
}
static void k_poweroff_scan(void)   /* review-260g 1: power-off in a memory scan from the VFO, on 9: the VFO's own back */
{
    setup2(false);
    mem_to(false, 5, 9);
    CHECK(df.tune_new == 146940000u && ts.dmod_mode != DEMOD_FM && cui.on == CHANUI_ON_NONE);
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_FM && ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);
#ifdef CKG_SAVE
    struct pmr171_own o;
    CHECK(!Pmr171ChanUi_SaveOwn(&o));                               /* the save then stores the live values */
#endif
}
static void k_save_hold(void)   /* review-260g 1: a carrier-resume memory scan from the VFO held 11 s on 9: the autosave
                                 * stores the VFO's own frequency and mode, not 9's */
{
    CHECK(CKG_SAVE_OWN == 1);
#ifdef CKG_SAVE
    struct pmr171_own o;
    setup2(false);
    mem_resume = SCAN_RESUME_CARRIER;
    mem_to(false, 5, 9);
    ads.fm_conf.squelched = false; sm.s_count = 40;                 /* 9 heard: the scan holds there */
    for (int i = 0; i < 1100; i++) tick();
    CHECK(cui.scanning && cui_scan.idx == 9 && df.tune_new == 146940000u && cui.on == CHANUI_ON_NONE);
    CHECK(Pmr171ChanUi_SaveOwn(&o));
    CHECK(o.rx == VFO_HZ && o.dmod == DEMOD_FM && o.power == VFO_PWR && o.gen == 0 && !o.split);
#endif
}
static int fake_write_wire(uint16_t i, const uint8_t rec[32])   /* the wire's decode is channel_manager's own: 5 rewritten */
{
    (void)rec; chan_record_t r = *chan_get(i); r.rx_hz = 146550000u; r.tx_hz = 147150000u; return chan_write_record(i, &r);
}
#define chan_write_wire fake_write_wire
#include CKG_CAT
#undef chan_write_wire
static void k_cat_write(void)   /* review-260f 3: the stock CAT 0x40 write of the channel applied: applied again */
{
    setup2(true);
    uint8_t rec[32] = { 0 };
    CHECK(glue_chan_write(5, rec) == 0);
    key_up();
    CHECK(went(E5W, 0));
}
static void k_poweroff_moved(void)   /* review-260f 4: a band key or move on 9 not yet taken at power-off: its frequency
                                       * stays (the band key set ts.band to its band), not the VFO's from the old band */
{
    setup2(true);
    to9();
    g_move();
    Pmr171ChanUi_PowerOff();
    CHECK(df.tune_new == MOVE_HZ && cui.on == CHANUI_ON_NONE && !want.set && ts.power_level == VFO_PWR);
}
#endif

#ifndef CKG_OLD
#define VFO_B_OWN 7150000u   /* VFO B's own on the VFO's band, split off */
static void k_split_slot(void)   /* review-260h 1, 4, 5: split off in the VFO, 5 with split: VFO B's slot and the save */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on && vfo_other.dial_value == 147120000u);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);                                            /* the save on 5: the VFO's own */
    CHECK(save_own_in && hz == VFO_HZ && dm == DEMOD_FM && save_own.other == VFO_B_OWN && !save_own.split);
    CHECK(save_slot(VFO_B, 1)->dial_value == VFO_B_OWN && save_slot(VFO_B, 1) != &vfo_other);
    CHECK(save_slot(VFO_A, 1) == &vfo[VFO_A].band[1] && save_slot(VFO_B, 2) == &vfo[VFO_B].band[2]);
    Pmr171ChanUi_PowerOff();
    CHECK(cui.on == CHANUI_ON_NONE && !split_on && vfo_other.dial_value == VFO_B_OWN && df.tune_new == VFO_HZ);
    hz = df.tune_new; dm = ts.dmod_mode;
    save_pick(&hz, &dm);                                            /* the save after: live values, RAM's slots */
    CHECK(!save_own_in && hz == VFO_HZ && save_slot(VFO_B, 1) == &vfo_other);
}
static void k_split_here(void)   /* review-260h 1: a move on 5 (HERE) also gives VFO B's slot back */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN;
    Pmr171ChanUi_CatMode(1); tick();
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && !split_on && vfo_other.dial_value == VFO_B_OWN);
}
static void k_band_slot(void)   /* review-260h 2: a band key's old slot on a channel: the VFO's own */
{
    CHECK(CKG_BANDSLOT == 2);                                       /* ui_driver.c's band key and the keypad's jump */
    setup2(false);
    ts.digital_mode = 3;
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode, dg = ts.digital_mode;
    Pmr171ChanUi_BandSlot(&hz, &dm, &dg);                           /* the VFO: live */
    CHECK(hz == VFO_HZ && dm == DEMOD_FM && dg == 3);
    Pmr171ChanUi_CatMode(1); tick();
    to9();
    hz = df.tune_new; dm = ts.dmod_mode; dg = 0;
    Pmr171ChanUi_BandSlot(&hz, &dm, &dg);
    CHECK(hz == VFO_HZ && dm == DEMOD_FM && dg == 3);
}
static void k_digi_filter(void)   /* review-260h 3: a DIGI channel with its own path: digital mode and paths back */
{
    setup2(false);
    ts.digital_mode = 3; ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31; ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32;
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    CHECK(chanui_filter(7) == 42);
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    CHECK(cui.on == 7 && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == 0 && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 42);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);
    CHECK(save_own.digital == 3 && save_fmem(DEMOD_DIGI % FILTER_MODE_MAX, 0) == 31 && dm == DEMOD_FM);
    ConfigEntryDescriptor dd = { EEPROM_DIGI_MODE_CONF, &ts.digital_mode };   /* review-260i 5: WriteOwn's digital mode */
    wr_val = 9; UiConfiguration_WriteOwn(&dd);
    CHECK(wr_val == 3 && CKG_CLEAR_AFTER == 1);                     /* and the save's clear after the filter paths */
    save_own_in = false;
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_FM && ts.digital_mode == 3);
    CHECK(ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 31 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 32);
}
static void k_swap(void)   /* review-260i 1: an A/B swap on 5 (CAT 0x1B, the FT-817 select or toggle): RESTORE, then the swap */
{
    CHECK(CKG_SWAP_HOOK == 1);                                      /* ui_driver.c's UiAction_ToggleVfoAB asks the glue */
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_USB;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_old = df.tune_new;                                      /* the main loop tuned to 5 */
    CHECK(cui.on == 5 && split_on);
    UiAction_ToggleVfoAB();                                         /* recall-keyed-17 (review-260k R2): at once at RX */
    CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && is_vfo_b() && n_swap == 1 && !split_on && !Pmr171ChanUi_KeyUpWait());
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && is_vfo_b() && n_swap == 1);
    CHECK(vfo[VFO_A].band[1].dial_value == VFO_HZ && vfo[VFO_A].band[1].decod_mode == DEMOD_FM);   /* VFO A's own */
    CHECK(df.tune_new == VFO_B_OWN && ts.dmod_mode == DEMOD_USB && ts.power_level == VFO_PWR && ts.fm_subaudible_tone_gen_select == 0);
}
static void k_swap_wait(void)   /* review-260i 1: in the VFO at once; refused while a request waits */
{
    setup2(false);
    df.tune_old = df.tune_new;
    UiAction_ToggleVfoAB();
    CHECK(is_vfo_b() && n_swap == 1);
    UiAction_ToggleVfoAB();
    CHECK(!is_vfo_b() && n_swap == 2 && df.tune_new == VFO_HZ);
    Pmr171ChanUi_CatMode(1);                                        /* not yet applied */
    UiAction_ToggleVfoAB();
    CHECK(!is_vfo_b() && n_swap == 2);
    tick();
    CHECK(cui.on == 5 && !is_vfo_b());
}
static void k_scan_power(void)   /* review-260i 2: power and tones set over CAT in a scan from the VFO; a stop on 5 ("as VFO") */
{
    setup2(false);
    act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(own_kept);
    ts.power_level = 3; ts.fm_subaudible_tone_gen_select = 7; ts.fm_subaudible_tone_det_select = 8;
    set_split(df.tune_new, 147000000u);                             /* review-260j R3a: split and the other slot too */
    next_out = (struct scan_out){ .active = false, .retune = true, .hz = 146520000u, .mode = DEMOD_FM, .mem = 5, .stop = SCAN_STOP_PTT };
    tick();
    CHECK(cui.on == 5 && ts.power_level == 3);                      /* 5's power 0: the VFO's, as set in the scan */
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == VFO_HZ && ts.power_level == 3);
    CHECK(ts.fm_subaudible_tone_gen_select == 7 && ts.fm_subaudible_tone_det_select == 8);
    CHECK(split_on && vfo_other.dial_value == 147000000u);
    set_split(df.tune_new, df.tune_new);
}
static void k_here_chain(void)   /* review-260i 3: DIGI channel 7, FM channel 8, a move: the VFO's digital mode and DIGI path */
{
    setup2(false);
    ts.digital_mode = 3; ts.digi_lsb = true;
    ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31; ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32;
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    put(8, 145000000u, 145000000u, DEMOD_FM, 0, 44);
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    ts.digi_lsb = false;                                            /* DigiStart's pick on 7 */
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    CHECK(cui.on == 8 && ts.digital_mode == 0 && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 42);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && df.tune_new == MOVE_HZ && ts.dmod_mode == DEMOD_FM);
    CHECK(ts.digital_mode == 3 && ts.digi_lsb && ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] == 31);
    CHECK(ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 44);   /* the mode in effect keeps 8's path */
}
static void k_cw_iq(void)   /* review-260i 4: a CW channel over USB with I/Q conversion off: off again, and in the save */
{
    setup2(false);
    ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = 0;
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B;                           /* review-260j R3a: on VFO B, the stores preset */
    vfo_own.vb = 0; vfo_own.iq = 5; save_own.vb = 0; save_own.iq = 5;
    put(6, 7030000u, 7030000u, DEMOD_CW, 0, 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();
    CHECK(cui.on == 6 && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
    uint32_t hz = df.tune_new; uint8_t dm = ts.dmod_mode;
    save_pick(&hz, &dm);
    ConfigEntryDescriptor d = { EEPROM_FREQ_CONV_MODE, &ts.iq_freq_mode };
    wr_val = 9; UiConfiguration_WriteOwn(&d);
    CHECK(save_own_in && save_own.iq == 0 && save_own.vb == 1 && wr_val == 0);
    ts.vfo_mem_mode = 0;                                            /* WriteOwn: the VFO in use is the snapshot's (B) */
    ConfigEntryDescriptor v = { EEPROM_VFO_MEM_MODE, &ts.vfo_mem_mode };
    wr_val = 9; UiConfiguration_WriteOwn(&v);
    CHECK(wr_val == VFO_MEM_MODE_VFO_B);
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B; save_own_in = false;
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 0);
    ts.vfo_mem_mode = 0;
}
static void k_copy(void)   /* review-260j R2a: A=B on 5 (CAT's copy, the A=B key): RESTORE, then the VFO's own copied */
{
    CHECK(CKG_COPY_HOOK == 1);                                      /* ui_driver.c's UiAction_CopyVfoABQuiet asks the glue */
    setup2(false); ts.vfo_mem_mode = 0; ts.dmod_mode = DEMOD_USB;
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_LSB;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && split_on && ts.dmod_mode == DEMOD_FM);
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();                                      /* recall-keyed-17 (review-260k R2): RESTORE and copy at once */
    CHECK(n_copy == c + 1u && !Pmr171ChanUi_KeyUpWait() && vfo_other.dial_value == VFO_HZ);
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && cui.state == CUI_VFO && !is_vfo_b() && n_copy == c + 1u && !split_on);
    CHECK(vfo_other.dial_value == VFO_HZ && vfo_other.decod_mode == DEMOD_USB);   /* the VFO's own, not 5's */
    CHECK(df.tune_new == VFO_HZ && ts.dmod_mode == DEMOD_USB && ts.power_level == VFO_PWR);
}
static void k_ab_notes(void)   /* review-260j R3b, R3a: A=B and a swap refused or dropped say so; want_put drops the swap */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    Pmr171ChanUi_CatMode(1);                                        /* not yet applied: a request waits */
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();
    CHECK(n_copy == c && cui_note && !strcmp(cui_note, "A=B: not done, try again"));
    tick();
    CHECK(cui.on == 5 && n_copy == c);
    const unsigned s = n_swap;
    ts.txrx_mode = TRX_MODE_TX;                                     /* recall-keyed-17: only a request asked keyed waits */
    CHECK(Pmr171ChanUi_SwapAB() == 1 && swap_pend == AB_SWAP);
    CHECK(Pmr171ChanUi_SwapAB() == 1 && cui_note && !strcmp(cui_note, "A/B: not done, try again"));   /* a second: refused */
    ts.txrx_mode = TRX_MODE_RX;
    g_move();                                                       /* a move before the Tick: HERE; the swap dropped */
    CHECK(cui_note && !strcmp(cui_note, "A/B: dropped"));
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && n_swap == s && !is_vfo_b() && df.tune_new == MOVE_HZ);
    Pmr171ChanUi_CatMode(1); tick();                                /* review-260k R3b: want_put's drop of an A=B */
    CHECK(cui.on != CHANUI_ON_NONE);
    const unsigned c2 = n_copy;
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171ChanUi_CopyAB() == 1 && swap_pend == AB_COPY);
    ts.txrx_mode = TRX_MODE_RX;
    g_move();
    CHECK(cui_note && !strcmp(cui_note, "A=B: dropped") && swap_pend == 0);
    tick();
    CHECK(n_copy == c2 && cui.on == CHANUI_ON_NONE);
}
static void k_here_iq(void)   /* review-260j R2b: CW 6, then USB 8, over a USB VFO with I/Q off; a move: off again */
{
    setup2(false); ts.vfo_mem_mode = 0;
    ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = 0;
    put(6, 7030000u, 7030000u, DEMOD_CW, 0, 0);
    put(8, 14200000u, 14200000u, DEMOD_USB, 0, 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();
    CHECK(cui.on == 6 && ts.iq_freq_mode == 2);
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    CHECK(cui.on == 8 && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 2);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_USB && ts.iq_freq_mode == 0);
    want_put(W_FULL, 6, 0, W_NO_MODE); tick();                      /* review-260k R3a: a move off CW 6 keeps CW's I/Q */
    CHECK(cui.on == 6 && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
    g_move(); tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.dmod_mode == DEMOD_CW && ts.iq_freq_mode == 2);
}
static void k_swap_scan(void)   /* review-260j R3a: a swap refused in a scan from the VFO, and with own_kept alone */
{
    setup2(false); ts.vfo_mem_mode = 0;
    act(CUI_A_SCAN_MEM); sc_mem = 1; chanui_scan_state(&cui, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(own_kept && cui.scanning);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b());
    chanui_scan_state(&cui, false, SCAN_STOP_NONE, SCAN_NO_MEM);   /* own_kept alone (not reached on the radio this way) */
    CHECK(own_kept && !cui.scanning);
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b());
    own_kept = 0; cui_note = NULL;
}
static void k_swap_pend(void)   /* recall-keyed-16: a swap asked while one waits, with no request and no scan: refused */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    swap_pend = AB_SWAP;                                            /* set here: the glue's own path keeps want.set with it */
    CHECK(!Pmr171ChanUi_KeyUpWait() && !own_kept && cui.on == CHANUI_ON_NONE);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();
    CHECK(n_swap == s && !is_vfo_b() && swap_pend == AB_SWAP && cui_note && !strcmp(cui_note, "A/B: not done, try again"));
    tick();                                                         /* the waiting swap, once */
    CHECK(n_swap == s + 1u && is_vfo_b() && swap_pend == 0);
}
static void k_sel_inuse(void)   /* review-260l R3b: CAT 0x1B's select of the VFO in use is never refused (cat glue's check) */
{
    setup2(false); ts.vfo_mem_mode = 0; cui_note = NULL;
    swap_pend = AB_SWAP;                                            /* a swap waits: a swap or A=B is refused */
    CHECK(Pmr171ChanUi_AbBusy());
    CHECK(glue_vfo_ab_busy(0) == 0);                                /* A, in use: never refused */
    CHECK(glue_vfo_ab_busy(1) == 1 && glue_vfo_ab_busy(2) == 1);    /* B and the swap: refused */
    ts.vfo_mem_mode = VFO_MEM_MODE_VFO_B;
    CHECK(glue_vfo_ab_busy(1) == 0);                                /* B, in use */
    CHECK(glue_vfo_ab_busy(0) == 1 && glue_vfo_ab_busy(2) == 1);
    swap_pend = 0; ts.vfo_mem_mode = 0;
}
static void k_swap_move(void)   /* review-260k R2: an app's VFO B and a frequency inside one 10 ms step: the move on B */
{
    setup2(false);
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_USB;
    Pmr171ChanUi_CatMode(1); tick();
    df.tune_old = df.tune_new;
    CHECK(cui.on == 5);
    const unsigned s = n_swap;
    UiAction_ToggleVfoAB();                                         /* 0x1B 1, no Tick before the next frame */
    g_move();                                                       /* the frequency frame */
    tick();
    CHECK(is_vfo_b() && n_swap == s + 1u && df.tune_new == MOVE_HZ && cui.on == CHANUI_ON_NONE);
    CHECK(vfo[VFO_A].band[1].dial_value == VFO_HZ && !(cui_note && strstr(cui_note, "dropped")));
}
static void k_copy_move(void)   /* review-260k R2: A=B and a frequency inside one step: the VFO's own copied, the move on A */
{
    setup2(false); ts.vfo_mem_mode = 0; ts.dmod_mode = DEMOD_USB;
    vfo_other.dial_value = VFO_B_OWN; vfo_other.decod_mode = DEMOD_LSB;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5);
    const unsigned c = n_copy;
    UiAction_CopyVfoABQuiet();
    g_move();
    tick();
    CHECK(n_copy == c + 1u && vfo_other.dial_value == VFO_HZ && vfo_other.decod_mode == DEMOD_USB && df.tune_new == MOVE_HZ && !is_vfo_b());
}
static void k_own_loops(void)   /* review-260i 5: own_mode's two path loops, each on its own */
{
    setup2(false);
    ts.filter_path = 33;                                            /* the VFO's path, not the mode's last used */
    ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] = 32; ts.filter_path_mem[DEMOD_DIGI % FILTER_MODE_MAX][0] = 31;
    put(8, 145000000u, 145000000u, DEMOD_FM, 0, 44);
    put(7, 14074000u, 14074000u, DEMOD_DIGI, 0, 42);
    want_put(W_FULL, 8, 0, W_NO_MODE); tick();
    want_put(W_FULL, 7, 0, W_NO_MODE); tick();
    CHECK(cui.on == 7 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 44);
    want_put(W_RESTORE, CHANUI_ON_NONE, 0, W_NO_MODE); tick();
    CHECK(last_pick == 32);                                         /* the first loop: the mode set takes the VFO's path */
    CHECK(ts.dmod_mode == DEMOD_FM && ts.filter_path == 33 && ts.filter_path_mem[DEMOD_FM % FILTER_MODE_MAX][0] == 32);   /* the second */
}
static void k_sweep_scan(void)   /* review-260h 6: the sweep refuses to start while a scan runs */
{
    CHECK(CKG_SWEEP_SCAN == 1);
}
#endif

static int total;
static void run(const char *name, void (*fn)(void))
{
    fflush(stdout);
    const pid_t p = fork();
    if (p == 0) { fails = 0; fn(); fflush(stdout); _exit(fails > 250 ? 250 : fails); }
    int status = 0;
    waitpid(p, &status, 0);
    const int f = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    printf("  %s: %s (%d)\n", name, f ? "FAIL" : "ok", f);
    total += f;
}

static void prot_tick(void)   /* txpr_step at the first unkeyed tick */
{
    if (ts.txrx_mode != TRX_MODE_TX && prot_pending) { prot_pending = 0; RadioManagement_SetPowerLevel(ts.band, prot_saved); }
}

static void c_unkey_order(void)   /* unkey-order: a channel recalled keyed, the PA's step-down: the channel's step wins */
{
    for (int prot_first = 0; prot_first <= 1; prot_first++) {
        setup(false);                                               /* the VFO at level 2 */
        EXT[5][0] = CHANUI_EXT_VERSION; EXT[5][CHANUI_EXT_POWER] = 2u;  /* 5 stored at power 2 of 5: level 3 */
        tx();
        prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 4;   /* hot: stepped to the lowest */
        Pmr171ChanUi_CatMode(1); tick(); CHECK(ts.power_level == 4 && cui.on == CHANUI_ON_NONE);
        rx();
        if (prot_first) prot_tick();
        tick();                                                     /* the channel's tick, maybe before the restore */
        prot_tick();
        tick();
        CHECK(cui.on == 5 && df.tune_new == 146520000u);
        CHECK(ts.power_level == CHANUI_POWERS - 2u);                /* the channel's step, not the level from before */
        Pmr171ChanUi_CatMode(0); tick();
        CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 2);     /* the VFO's own, not the step-down's */
    }
    setup(false);                                                   /* A/B on a channel just after the unkey */
    EXT[5][0] = CHANUI_EXT_VERSION; EXT[5][CHANUI_EXT_POWER] = 2u;
    Pmr171ChanUi_CatMode(1); tick();
    CHECK(cui.on == 5 && ts.power_level == CHANUI_POWERS - 2u);
    tx();
    prot_pending = 1; prot_saved = ts.power_level; ts.power_level = 4;
    rx();
    CHECK(Pmr171ChanUi_SwapAB() == 1);
    prot_tick();
    tick();
    CHECK(cui.on == CHANUI_ON_NONE && ts.power_level == 2);         /* the VFO's own after the RESTORE */
}

int main(void)
{
    run("unkey order: the channel's step after the restore", c_unkey_order);
    run("keys and knob keyed", c_keys);
    run("key in the asked window", c_keys_asked);
    run("BAND held keyed", c_band_held);
    run("list close at key-up", c_list_close);
    run("CAT 0x42 keyed", c_cat);
    run("CAT 0x42 with the key-up asked", c_cat_asked);
    run("scan PTT stop in TX", c_scan_stop);
    run("scan return with the key-up asked", c_scan_asked);
    run("move in TX over the scan return", c_scan_moved);
    run("priority look, real scan step", c_prio_look);
    run("memory scan PTT stop: full recall", c_scan_ptt_full);
    run("CAT 0x42 keyed, then a move", c_cat_moved);
    run("band scan return, then a move in TX", c_scan_moved_vfo);
    run("memory scan from the VFO, PTT stop: TX row, power", c_scan_vfo_txoff);
    run("look return, the scan's channel emptied", c_look_gone);
    run("CAT 0x42 keyed, the sweep's step", c_cat_sweep);
    run("handler: band scan held on its priority channel", k_band_prio);
    run("handler: band scan's look", k_band_look);
    run("handler: memory scan from the VFO", k_mem_vfo);
    run("handler: memory scan from channel mode", k_mem_chan);
    run("handler: memory scan, a channel emptied", k_mem_gone);
    static const char *const tn[] = { "at RX", "key-up asked", "in TX" };
    static char names[sizeof KROWS / sizeof KROWS[0]][3][80];
    for (unsigned i = 0; i < sizeof KROWS / sizeof KROWS[0]; i++)
        for (int t = 0; t < 3; t++) {
            KR = &KROWS[i]; KT = t;
            snprintf(names[i][t], sizeof names[i][t], "table: %s, %s", KROWS[i].name, tn[t]);
            run(names[i][t], t_krow);
        }
    run("review-260e 2: a scan started on 9 in the VFO state", k_scan_start_named);
    run("review-260e 3: BAND held and 0x42 after a VFO-mode stop", k_vfo_stop_saves);
    run("rows 9, 11: a look and return in channel mode", k_look_chan);
    run("rows 9, 11: a look and the band's return from the VFO", k_look_vfo);
    run("review-260e 4: a CAT move in a scan, a PTT stop on 9", k_scan_cat_move);
#ifndef CKG_OLD
    run("row 12: 9 deleted in the VFO state", k_del_vfo);
#endif
#ifndef CKG_OLD
    run("power-off on 9", k_poweroff);
    run("power-off in the VFO state", k_poweroff_vfo);
    run("recall-follow 1: power-off keyed on 9", k_poweroff_keyed);
    run("recall-follow 2: a keyed move off 9", k_move_keyed);
    run("recall-follow 2: a keyed move off 9, the VFO lower", k_move_keyed_lower);
    run("recall-follow-2: a keyed move off 9, equal level", k_move_keyed_equal);
    run("recall-follow-2: a keyed move's factor, a second move", k_move_keyed_factor);
    run("recall-follow-2: a keyed move the relay rule refuses", k_move_keyed_refused);
    run("recall-follow-3: a keyed lowering's factor held at its cap", k_move_keyed_cap);
    run("recall-follow-4: a keyed move refused off the band moves on at RX", k_move_keyed_offband);
    run("recall-follow-4: two keyed moves, then a refusal", k_move_keyed_twice);
    run("recall-follow-3: a keyed move ChangeFrequency took at another dial", k_move_keyed_other_dial);
    run("recall-follow-2: a re-key before the RX apply", k_move_keyed_rekey);
    run("review-260f 1: a memory scan from the VFO finds nothing", k_scan_fail);
    run("review-260g 2: the autosave on a channel, the VFO's own", k_autosave);
    run("review-260g 1: power-off in a memory scan from the VFO", k_poweroff_scan);
    run("review-260g 1: the autosave in a carrier-resume hold", k_save_hold);
    run("review-260f 3: CAT 0x40 write of the channel applied", k_cat_write);
    run("review-260f 4: power-off with a move on 9 waiting", k_poweroff_moved);
    run("review-260h 1, 4, 5: VFO B's slot and the save's choice", k_split_slot);
    run("review-260h 1: a move on a split channel", k_split_here);
    run("review-260h 2: a band key's old slot on a channel", k_band_slot);
    run("review-260h 3: DIGI channel, digital mode and filter paths", k_digi_filter);
    run("review-260h 6: no sweep start in a scan", k_sweep_scan);
    run("review-260i 1: an A/B swap on a split channel", k_swap);
    run("review-260i 1: an A/B swap in the VFO, and with a request waiting", k_swap_wait);
    run("review-260i 2: power and tones set in a scan from the VFO", k_scan_power);
    run("review-260i 3: HERE after a chain of channels", k_here_chain);
    run("review-260i 4: a CW channel and the I/Q conversion", k_cw_iq);
    run("review-260i 5: own_mode's two path loops", k_own_loops);
    run("review-260j R2a: A=B on a split channel", k_copy);
    run("review-260j R3b: a refused or dropped swap or A=B says so", k_ab_notes);
    run("review-260j R2b: HERE puts the I/Q conversion back", k_here_iq);
    run("review-260j R3a: a swap refused in a scan and with own_kept", k_swap_scan);
    run("recall-keyed-16: a swap refused while one waits", k_swap_pend);
    run("0x1B select of the VFO in use", k_sel_inuse);
    run("review-260k R2: a swap, then a frequency before the Tick", k_swap_move);
    run("review-260k R2: A=B, then a frequency before the Tick", k_copy_move);
#endif
    printf("test_chanui_keyed: %d failed\n", total);
    return total != 0;
}
