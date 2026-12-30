/* SPDX-License-Identifier: GPL-3.0-or-later
 * How an over ends: whoever holds the PTT, a release, a stop, a lost link and a refusal each end TX at once, once, and key
 * nothing again (test_fdvtail's rows that were not FreeDV's).
 *
 * The code under test is the fork's own text, cut out by the Makefile: the requests and RadioManagement_HandlePttOnOff
 * (radio_management.c), CAT's PTT and its lost link (pmr171_cat_glue.c), the FT-817 driver's and RTS's (cat_driver.c), the
 * link's (pmr171_oproto_glue.c) over the real opctl.c, the Bluetooth mic's (pmr171_bt_glue.c) over the real btmod.c, a
 * keyed retune and the TX recheck (radio_management.c), the keyboard's stop (pmr171_usbkbd_glue.c), CAT's power off
 * (pmr171_cat_glue.c, ui_driver.c); the TX timer is txprotect.c's (pttover_guard.c). A pass a ms, the PTT handler every 10
 * as in the main loop. */
#define PMR171_BOARD 1
#define PMR171_CAT 1
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void Pmr171WsprTx_Stop(void);
int wspr_stops;
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return 0; }
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
void Pmr171Keyer_LinkStop(void);
static int keyer_stops, run_ends[2];
void Pmr171Keyer_LinkStop(void) { keyer_stops++; }   /* link-stops: its own test: test_keyer_glue.c */
static void runs_gone(int port) { run_ends[port]++; }     /* its own test: test_send_glue.c */
void Pmr171WsprTx_LinkGone(int port);
void Pmr171WsprTx_LinkGone(int port) { (void)port; }   /* its own test: wsprsend.h */
#include "pttpin.h"
#include "txrefuse.h"
#include "opctl.h"
#include "cat_dispatch.h"
#include "btmod.h"

int guard_refuses(int lock, int cw);
void guard_timer_start(void);
int guard_timer(int keyed, int asked);

typedef bool uhsdr_bool;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW = 2, DEMOD_DIGI = 6 };
enum { DigitalMode_None, DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK };
typedef int psk_modulator_t;
enum { TX_AUDIO_MIC, TX_AUDIO_DIGIQ = 4 };
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE };
enum { PSK_MOD_OFF, PSK_MOD_ACTIVE, PSK_MOD_POSTAMBLE, PSK_MOD_INACTIVE, PSK_MOD_PREAMBLE };
enum { CWGEN_OVER_NONE, CWGEN_OVER_RUNS, CWGEN_OVER_ENDS, CWGEN_OVER_SWITCH };
enum { CW_KEYER_MODE_STRAIGHT = 2 };
enum { FT817_PTT_ON = 0x08, FT817_PTT_OFF = 0x88, FT817_READ_TX_STATE = 0xbd, FT817_PTT_STATE = 0xf7 };

static struct {
    volatile uint8_t txrx_mode; uint8_t dmod_mode, digital_mode, cw_keyer_mode, tx_audio_source;
    volatile bool ptt_req, tx_stop_req; bool cw_text_entry, tune, dvmode, powering_down; float tx_power_factor;
} ts;
static struct { uint32_t tune_new, tune_old; } df = { 14236000u, 14236000u };
static struct { bool dtr; } cdcvcp_ctrllines = { true };
static bt_t bt;
static struct { float fwd_pwr, vswr_dampened; } swrm = { 5.0f, 1.2f };
static struct { enum cat_iface active; } ctx;
static struct { bool cat_ptt_active; } cat_driver;
static struct { int tx_filter_adjusting; } ads;
static bool cat_ptt_active;
static enum cat_iface cat_ptt_iface, ft817_ptt_iface;
static uint32_t cat_ptt_at, rx_out;
static volatile uint8_t tx_by;
static volatile bool line_tx;

static int fails, checks;
static char row[120];
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL pttend:%d [%s] %s: ", __LINE__, row, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the radio round the handler ------------------------------------------- */
static uint32_t now_ms = 1000;
static bool mic, rts, tx_lock, off_range, stop_press, guarded;   /* guarded: a protection refuses a key-up */
static uint32_t HAL_GetTick(void) { return now_ms; }
static uint32_t __get_IPSR(void) { return 0; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t m) { (void)m; }
static void __disable_irq(void) {}
static void Pmr171TxRefuse_Note(uint8_t r) { (void)r; }
static bool Board_PttDahLinePressed(void) { return mic && !stop_press; }
static bool RadioManagement_IsTxDisabled(void) { return tx_lock; }
static bool RadioManagement_FmRefuse(void) { return false; }
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }   /* a pre-check's TX frequency (TX VFO, XIT) */
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return tx_lock ? TXP_REFUSED_TX_LOCK : off_range ? TXP_REFUSED_HW_BOUND : TXP_OK; }
static bool CatDriver_PTTKeyPressed(void) { return rts; }
static uint8_t limit_4bits(float v) { return v > 15.0f ? 15 : (uint8_t)v; }
static bool is_splitmode(void) { return false; }
static bool is_demod_psk(void) { return false; }
static bool is_demod_rtty(void) { return false; }
static int Psk_Modulator_GetState(void) { return PSK_MOD_OFF; }
static void Psk_Modulator_SetState(int s) { (void)s; }
static bool app_ptt(void);
static void Pmr171Oproto_CatStop(int port);
#define Pmr171Oproto_PttActive() app_ptt()
#define Pmr171Bt_PttActive() (bt.keyed != 0)
#define Pmr171Tuner_CwHeld() false
#define Pmr171SwrSweep_CwHeld() false
#define Pmr171ChanUi_KeyUpWait() false
#define Pmr171Tuner_KeyWaiting() false
#define Pmr171Vox_Holding() false
#define Pmr171Ft8_Holding() false
#define Pmr171Aprs_Holding() false
#define Pmr171Keyer_Holding() 0
#define Pmr171PttPin_Look() ((void)0)
#define Pmr171PttStop_ProgramWaits() false
#define Pmr171PttStop_Drops() stop_press
#define Pmr171PttStop_Carrier() false
#define Pmr171PttStop_OnAir() (ts.txrx_mode == TRX_MODE_TX)
static int Pmr171CwText_Cat(void) { return 0; }   /* cat-cwtext: CAT's CW text: test_catptt_glue */
static enum cat_iface cat_text_iface;
#define Pmr171PttStop_ProgramOff() ((void)0)
#define RadioManagement_TxStale() false
#define Pmr171Bt_MicKeyed() false
#define Pmr171Vox_TxOffCmd() ((void)0)
#define Pmr171Ptt_LinkPress() ((void)0)
#define Pmr171Cat_PttLate(iface, ms, fell, on) false
#define Ft817Cat_PttLate(...) false
#define CwGen_TypedBusy() false
#define Rtty_Modulator_Sending() false
#define CwGen_Over(x) ((void)(x))
#define CwGen_AbortSending() ((void)0)
#define CwGen_TxOff() ((void)0)
#define CwGen_TypedNext(x) ((void)(x), false)
#define CwGen_KeysKept() false
#define CwGen_KeptMoved() false
#define CwGen_DropKept() ((void)0)

/* ---- the switch ------------------------------------------------------------- */
static uint32_t off_ms, on_ms;
static int keyups, unkeys;
#include FT_RMH
uhsdr_bool CatDriver_CatPttActive(void);
void CatDriver_DropPtt(void);
static void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_RX) {
        if (ts.txrx_mode == TRX_MODE_TX) { unkeys++; off_ms = now_ms; }
        ts.txrx_mode = TRX_MODE_RX;
        return;
    }
    if (tx_lock || off_range) return;
    keyups++;
    on_ms = now_ms;
    ts.txrx_mode = TRX_MODE_TX;
}
#include FT_RM
/* a retune while keyed, and the TX recheck: this pass can't switch (the main loop holds it), so they ask */
static bool sw_ref, chan_off_now, spur_now;
static bool radioManagement_SwitchTxRx_running;
static bool (*pmr171_rfpath_would_switch)(uint32_t);
static uint8_t pmr171_step_now, pmr171_cap_now;
#define Pmr171TxSwitch_MoveRefused(hz) sw_ref
#define Pmr171TxCarrier_MoveRefused(hz) false
#define Pmr171ChanUi_TxOff() chan_off_now
#define Pmr171TxCarrier_SpurRefused(hz) spur_now
#define Pmr171TxCarrier_PathMoved(hz) 0   /* fix-318-3 */
#define Pmr171ChanUi_MoveTaken(hz, taken, back) ((void)0)
#define Pmr171Oproto_TxRefused(r) ((void)(r))
#define RadioManagement_Tune(on) false
#define RadioManagement_SwitchTxRx_Possible() false
#define RadioManagement_Pmr171SignalHz(hz, m) (hz)
#define Pmr171EepromCal_MoveFactor(hz, s, cap, k) ((void)(s), (void)(cap), (k))
#define Pmr171AmLin_Power() ((void)0)      /* AM's map (test_ambench) */
static bool retune(uint32_t dial_freq)
{
    const uint8_t txrx_mode = ts.txrx_mode;
    if (txrx_mode != TRX_MODE_TX) return false;
#include FT_MOVE
    return false;
}
#include FT_CHECK
/* CAT's power off, and where the main loop takes it */
static int offs_n;
static uint32_t offs_ms;
#define Pmr171Power_Poll() false
static void UiDriver_PowerDownCleanup(bool save) { (void)save; offs_n++; offs_ms = now_ms; CHECK(ts.txrx_mode == TRX_MODE_RX, "powered off in TX"); }
#include FT_POWER
#define CatDriver_CatPttActive Ft817Cat_CatPttActive
void Pmr171Cat_Ft817Released(void);
#define CAT_PTT_RELEASED() Pmr171Cat_Ft817Released()
#include FT_DRV
#undef CatDriver_CatPttActive
#include FT_CAT

/* the app's link */
#define OP_PORTS 2
struct op_port { struct opctl ctl; struct oproto_link link; };
static struct op_port ports[OP_PORTS], *P = &ports[0];
static bool app_ptt(void) { return ports[0].ctl.ptt || ports[1].ctl.ptt; }
static bool lapse;
void oproto_link_ptt_result(struct oproto_link *l, int seq, bool on, uint8_t reason, uint8_t check, uint32_t now) { (void)l; (void)seq; (void)on; (void)reason; (void)check; (void)now; }
bool oproto_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq) { (void)l; (void)m; (void)seq; return 1; }
void oproto_link_set_access(struct oproto_link *l, uint8_t access, uint8_t reason) {}
void oproto_link_close(struct oproto_link *l) { (void)l; }
void oproto_link_tick(struct oproto_link *l, uint32_t now) { (void)l; (void)now; }
bool oproto_needs_control(const struct oproto_msg *m) { (void)m; return false; }
struct vfo { uint32_t dial_value; };
static struct vfo other = { 14236000u };
static struct vfo *other_vfo(void) { return &other; }
static uint32_t keyup_hz(uint32_t hz) { return hz; }
static uint8_t tx_policy(void *c, uint32_t hz) { (void)c; (void)hz; return off_range ? (uint8_t)TXP_REFUSED_HW_BOUND : 0; }
static uint8_t tx_protect(void *c) { (void)c; return guarded; }
static bool notice;
static uint32_t notice_ms;
static struct op_port *notice_port;
#include FT_APP
static void app_send(int port, uint8_t type, bool on)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_PTT) m.u.ptt.on = on;
    P = &ports[port];
    const int s0 = wspr_stops, k0 = keyer_stops;
    vox_stop(&m);
    CHECK(on || type == OP_BYE || wspr_stops > s0, "the app's stop, message %02X, ends a beacon too", type);
    CHECK(on || type == OP_BYE || keyer_stops == k0 + 1, "the app's stop, message %02X, ends a KEYER clip too", type);   /* PTT on: test_linkburst_glue.c */
    ctl_msg(&P->link, 1, &m, now_ms);
}
/* the Bluetooth mic: the module's own frames into btmod.c, whose key-up and unkey the glue takes */
#define Pmr171PttStop_Press() false
#define Pmr171PttStop_PadWakes() false
#define Pmr171Ptt_Press() ((void)0)
#include FT_BT
static int bt_send(void *u, const char *cmd) { (void)u; (void)cmd; return 0; }
static void bt_baud(void *u, uint32_t b) { (void)u; (void)b; }
static int bt_route(void *u, unsigned e, uint16_t m, uint16_t v) { (void)u; (void)e; (void)m; (void)v; return 0; }
static int bt_check(void *u) { (void)u; return tx_lock || off_range; }
static int bt_byte(void *u, uint8_t b) { (void)u; (void)b; return 0; }
static const bt_ops_t bt_ops = { .send = bt_send, .set_baud = bt_baud, .route = bt_route, .tx_check = bt_check, .ptt = ptt,
    .feed_oproto = bt_byte, .feed_cat = bt_byte, .in_tx = in_tx };
static void bt_frame(bool on) { const uint8_t f[3] = { 4, 0, on ? 0 : 1 }; bt_rx(&bt, f, 3, now_ms); }

/* the USB keyboard's ESC, with no send going on */
#define Pmr171PttStop_Sending() false
#define RadioManagement_KeyboardHolds() false
#define ended_by_kbd() ((void)0)
#define over_end() ((void)0)
#define stop_send() false
#include FT_KBD
#undef over_end

static void app_poll(void)
{
    for (int i = 0; i < OP_PORTS; i++) {
        struct opctl_radio r;
        P = &ports[i];
        radio(&r);
        run(opctl_poll(&P->ctl, &P->link, &r, now_ms));
    }
}

/* ---- a ms of the radio ------------------------------------------------------- */
static void ms(int n)
{
    for (; n > 0; n--) {
        now_ms++;
        rts_poll();
        app_poll();
        bt_poll(&bt, now_ms);
        if (ts.tx_stop_req || ts.ptt_req) RadioManagement_HandlePttOnOff();
        if (now_ms % 10u == 0u) {
            RadioManagement_HandlePttOnOff();
            if (guard_timer(ts.txrx_mode == TRX_MODE_TX, mic) == 1) { CatDriver_DropPtt(); RadioManagement_SwitchTxRx(TRX_MODE_RX, false); }   /* Pmr171TxProtect_Unkey */
        }
        power_pass();
    }
}

enum { MIC, CAT, CAT_BT, FT817, RTS, APP, APP_BT, BT_MIC, WAYS };
static const char *const way_name[] = { "mic", "CAT", "CAT on Bluetooth", "FT-817 CAT", "RTS", "app", "app on Bluetooth", "Bluetooth mic" };
static void key(int way, bool on)
{
    uint8_t resp[8];
    switch (way) {
    case MIC: mic = on; if (on) RadioManagement_Request_TxOnLine(); break;
    case CAT: case CAT_BT: ctx.active = way == CAT ? CAT_IF_USB : CAT_IF_BT; glue_ptt_cmd(on); break;
    case FT817: ft817_ptt_iface = CAT_IF_USB; ft817_cmd(on ? FT817_PTT_ON : FT817_PTT_OFF, resp); break;
    case RTS: ft817_ptt_iface = CAT_IF_USB; rts = on; break;
    case BT_MIC: bt_frame(on); break;
    default: app_send(way == APP ? 0 : 1, OP_PTT, on); break;
    }
}
static uint8_t mode = DEMOD_DIGI;
static void rest(void)              /* everything let go, 1 s in receive */
{
    tx_lock = off_range = stop_press = mic = rts = lapse = guarded = false;
    cdcvcp_ctrllines.dtr = true;
    sw_ref = chan_off_now = spur_now = false;
    ts.dmod_mode = mode; ts.digital_mode = DigitalMode_None; ts.tx_audio_source = TX_AUDIO_MIC; ts.tune = false;
    if (ts.txrx_mode == TRX_MODE_TX) RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
    CatDriver_DropPtt();
    for (int i = 0; i < OP_PORTS; i++) { memset(&ports[i], 0, sizeof ports[i]); ports[i].ctl.access = OPA_CONTROL; }
    bt_init(&bt, &bt_ops, bt_model_for(1, 1), BT_VOL_DEFAULT, BT_MIC_DEFAULT, BT_MUSIC_DEFAULT, 0);
    bt.mic_ok = BT_MIC_ALLOWED;
    guard_timer_start();
    ms(1000);
    keyups = unkeys = offs_n = 0;
}
static bool verbose;
static uint32_t let_go;             /* the release, as the handler takes it */
static void talk(int way, int len)  /* keyed by way for len ms, then let go; let_go: 40 ms later for the mic's contact */
{
    rest();
    key(way, true);
    ms(len);
    CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 1, "not keyed: %d key-ups", keyups);
    key(way, false);
    let_go = now_ms + (way == MIC ? 40u : 0u);
}
#define LIMIT 11u                    /* ms from the release to receive: the next pass of the handler */
#define NAME(...) snprintf(row, sizeof row, __VA_ARGS__)

static void plain(int way, int len)
{
    NAME("mode %u, %d ms by %s", mode, len, way_name[way]);
    talk(way, len);
    ms(way == MIC ? 51 : 11);
    if (verbose) printf("%s: off %d ms after\n", row, (int)(off_ms - let_go));
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1 && (int)(off_ms - let_go) <= (int)LIMIT, "TX %d ms after the release, %d unkeys", (int)(off_ms - let_go), unkeys);
    CHECK(!RadioManagement_LettingGo() && !ts.tx_stop_req, "the release still waits");
    ms(700);
    CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_RX, "keyed again by itself");
}

/* cat-unkey-3: pmr171_oproto_glue.c's */
static void Pmr171Oproto_CatStop(int port) { P = &ports[port]; run(opctl_stopped(&P->ctl, &P->link, now_ms)); }
/* keyed, and an end that is no release: off within 10 ms */
#define END(way, what, act) do { \
    NAME("mode %u, %s, keyed by %s", mode, what, way_name[way]); \
    rest(); key(way, true); ms(700); CHECK(ts.txrx_mode == TRX_MODE_TX, "not keyed"); \
    { const uint32_t t0 = now_ms; act; ms(11); CHECK(ts.txrx_mode == TRX_MODE_RX && off_ms - t0 <= 10u, "TX goes on"); if (verbose) printf("%s: off %d ms after\n", row, (int)(off_ms - t0)); } } while (0)

static void ends(void)
{
    END(MIC, "a stop", RadioManagement_Request_TxOff());
    END(MIC, "a PTT press that stops", stop_press = true);
    END(CAT, "no command in 10 s, or the port closed", glue_set_ptt(false));
    END(CAT, "USB gone", cat_link_gone(CAT_IF_USB));
    END(CAT_BT, "Bluetooth gone", cat_link_gone(CAT_IF_BT));
    END(FT817, "USB gone", cat_link_gone(CAT_IF_USB));
    END(APP, "the link lapsed", (P = &ports[0], run(opctl_drop(&P->ctl, OPP_LAPSED))));
    END(APP, "control given back", app_send(0, OP_BYE, false));
    END(APP_BT, "a CAT PTT off on its Bluetooth", key(CAT_BT, false));
    /* asked, not switched: the retune's own refusal, and the recheck's with the lock taken back before the handler looks */
    END(MIC, "a retune off the TX switch band", (sw_ref = true, retune(14300000u)));
    END(CAT, "a retune off the TX switch band", (sw_ref = true, retune(14300000u)));
    END(FT817, "a retune onto a channel with TX off", (chan_off_now = true, retune(14300000u)));
    END(RTS, "a retune into a spur", (spur_now = true, retune(28000000u)));
    END(MIC, "a retune TX lock refuses, the lock gone again", (tx_lock = true, retune(14300000u), tx_lock = false));
    END(MIC, "TX lock on and off in one pass", (tx_lock = true, RadioManagement_Pmr171TxRecheck(), tx_lock = false));
    END(APP, "ESC, let go", (key(APP, false), stop_any()));
    const int e0 = run_ends[0], e1 = run_ends[1];
    END(APP, "the take-back key", key_in(OPCTL_KEY_REFUSE, now_ms, false, now_ms));
    CHECK(run_ends[0] > e0 && run_ends[1] > e1, "the take-back key ends both ports' runs, both in control here (%d, %d)", run_ends[0] - e0, run_ends[1] - e1);
    END(CAT, "a trip", (key(CAT, false), RadioManagement_SwitchTxRx(TRX_MODE_RX, false)));
    /* the Bluetooth mic's ends that are no release */
    END(BT_MIC, "its time-out", (bt.tot_ms = now_ms - bt.t_key));
    END(BT_MIC, "the module's link lost", bt_link_lost(&bt));
    END(BT_MIC, "the module's line broken", bt_line_broken(&bt));
    END(BT_MIC, "a trip", RadioManagement_SwitchTxRx(TRX_MODE_RX, false));
    NAME("Bluetooth mic, a trip: what it asks"); rest(); key(BT_MIC, true); ms(700); RadioManagement_SwitchTxRx(TRX_MODE_RX, false); bt_poll(&bt, now_ms);
    CHECK(ts.tx_stop_req && tx_offs == 1u && !bt.keyed && bt.need_rel, "a trip read as the mic let go");
    /* a stop in the same pass as the release, before the handler has taken it */
    END(APP, "the app's Stop, both messages in one pass", (key(APP, false), key(APP, false), app_send(0, OP_FT8_SEND, false)));
    END(APP_BT, "the app's Stop, both messages in one pass", (key(APP_BT, false), key(APP_BT, false), app_send(1, OP_TEXT_SEND, false)));
    END(CAT, "let go, and ESC in the same pass", (key(CAT, false), stop_any()));
    END(CAT_BT, "let go, and Bluetooth gone in the same pass", (key(CAT_BT, false), cat_link_gone(CAT_IF_BT)));
    END(APP_BT, "let go, and Bluetooth gone in the same pass", (key(APP_BT, false), cat_link_gone(CAT_IF_BT)));
    END(CAT, "let go, and USB gone in the same pass", (key(CAT, false), cat_link_gone(CAT_IF_USB)));
    END(RTS, "the port closed", (cdcvcp_ctrllines.dtr = false, rts = false));
    NAME("CAT on Bluetooth let go, no USB cable, one pass"); rest(); key(CAT_BT, true); ms(700); key(CAT_BT, false); cat_link_gone(CAT_IF_USB);
    CHECK(ts.tx_stop_req && tx_offs == 0u && RadioManagement_LettingGo(), "another link's loss made a stop of the release"); ms(11);
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1, "TX goes on");
    NAME("CAT on USB let go, and USB gone, one pass"); rest(); key(CAT, true); ms(700); key(CAT, false); cat_link_gone(CAT_IF_USB);
    CHECK(ts.tx_stop_req && tx_offs > 0u && !RadioManagement_LettingGo(), "its own link's loss read as a release"); ms(11);
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1, "TX goes on");
    NAME("CAT let go, and ESC, one pass"); rest(); key(CAT, true); ms(700); key(CAT, false); CHECK(RadioManagement_LettingGo(), "no release"); stop_any();
    CHECK(tx_offs > 0u && !RadioManagement_LettingGo(), "ESC read as a release"); ms(11); CHECK(ts.txrx_mode == TRX_MODE_RX, "TX goes on");
    NAME("ESC while the PTT is held"); rest(); key(MIC, true); ms(700); stop_any(); ms(100); CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0, "ESC ended an over");
    /* CAT's flag gone with no TX off asked: the mic's line is up, but it never keyed: no release */
    NAME("CAT's PTT dropped, no stop asked"); rest(); key(CAT, true); ms(700); CatDriver_DropPtt(); ms(50);
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1, "TX goes on");
    END(CAT, "a release, and a stop right after it", (key(CAT, false), RadioManagement_Request_TxOff()));
    END(CAT, "a stop, and a release right after it", (RadioManagement_Request_TxOff(), key(CAT, false)));
    END(CAT, "a mode change, and a release", (ts.dmod_mode = DEMOD_USB, key(CAT, false)));
    END(CAT, "a release with USB I/Q", (ts.tx_audio_source = TX_AUDIO_DIGIQ, key(CAT, false)));

    /* a stop asked for in receive isn't left to spoil the next release */
    NAME("a stop in receive"); rest(); RadioManagement_Request_TxOff(); RadioManagement_Request_TxOff(); ms(20);
    CHECK(tx_offs == 0 && !ts.tx_stop_req, "a stop still waits in receive");
    key(CAT, true); ms(700); key(CAT, false); CHECK(RadioManagement_LettingGo(), "the release read as a stop"); ms(11);
    CHECK(ts.txrx_mode == TRX_MODE_RX && keyups == 1 && unkeys == 1, "%d key-ups, %d unkeys", keyups, unkeys);
    /* a release sent twice */
    key(CAT, false); ms(12); CHECK(unkeys == 1 && tx_offs == 0, "a second PTT off is left behind");
    key(CAT, true); ms(300); CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 2, "the next over ended");
    NAME("the app's PTT off sent twice"); talk(APP, 700); key(APP, false); ms(12); CHECK(unkeys == 1 && ts.txrx_mode == TRX_MODE_RX, "%d unkeys", unkeys);
}

/* refused-held: the TX check says no while keyed, in a pass that can't switch: TX ends at the next one whoever holds the PTT,
 * in every mode, and the PTT still held keys nothing until it is let go and pressed again */
enum { R_BAND, R_CHAN, R_SPUR, R_POLICY, R_RECHECK, R_N };
static const char *const why_name[R_N] = { "off the TX switch band", "onto a channel with TX off", "into a spur", "past the TX range, in range again", "TX lock on and off" };
static void refuse(int why)
{
    if (why == R_BAND) sw_ref = true;
    if (why == R_CHAN) chan_off_now = true;
    if (why == R_SPUR) spur_now = true;
    if (why == R_POLICY) off_range = true;
    if (why == R_RECHECK) { tx_lock = true; RadioManagement_Pmr171TxRecheck(); } else (void)retune(28000000u);
    tx_lock = off_range = sw_ref = chan_off_now = spur_now = false;   /* so only the refusal itself can end TX, or stop a key-up */
}
static void refused_held(void)
{
    static const uint8_t modes[] = { DEMOD_DIGI, DEMOD_USB, DEMOD_CW };
    mode = DEMOD_DIGI;
    for (unsigned m = 0; m < sizeof modes; m++)
        for (int way = 0; way < WAYS; way++)
            for (int why = 0; why < R_N; why++) {
                NAME("mode %u, %s, %s held", modes[m], why_name[why], way_name[way]);
                rest(); ts.dmod_mode = modes[m];
                key(way, true); ms(300);
                CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 1, "not keyed");
                refuse(why);
                CHECK(ts.txrx_mode == TRX_MODE_TX && ts.tx_stop_req, "this pass can't switch");
                ms(2);
                CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1, "TX goes on, on the old frequency");
                for (int i = 0; i < 40; i++) {
                    if (way == APP || way == APP_BT || way == BT_MIC) key(way, true);   /* held, they say so again */
                    ms(50);
                }
                CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req, "the held PTT keyed again: %d key-ups", keyups);
                key(way, false); ms(50);
                key(way, true); ms(50);
                CHECK(keyups == 2 && ts.txrx_mode == TRX_MODE_TX, "let go and pressed again: %d key-ups", keyups);
                key(way, false);
                if (way == MIC && modes[m] == DEMOD_CW) RadioManagement_Request_TxOff();   /* the keyer's, at its break time */
                ms(200);
                CHECK(ts.txrx_mode == TRX_MODE_RX, "the next over goes on");
            }
    NAME("one pass takes the refusal"); rest(); key(APP, true); ms(300); refuse(R_BAND); RadioManagement_HandlePttOnOff();
    CHECK(ts.txrx_mode == TRX_MODE_RX && !ts.tx_stop_req && tx_offs == 0, "a stop still waits in receive");
    /* asked for again before the handler has run: the refusal still ends TX first, and the key-up goes through its checks */
    NAME("a program's PTT on right after the refusal"); rest(); key(CAT, true); ms(300); refuse(R_BAND); key(CAT, true); ms(1);
    CHECK(unkeys == 1, "the refusal cancelled"); ms(30); CHECK(keyups == 2, "%d key-ups", keyups);
    NAME("the same, refused"); rest(); key(CAT, true); ms(300); refuse(R_BAND); key(CAT, true); tx_lock = true; ms(30);
    CHECK(unkeys == 1 && keyups == 1 && ts.txrx_mode == TRX_MODE_RX, "%d unkeys, %d key-ups", unkeys, keyups);
    /* another's TX off, while the app's PTT holds TX: it goes on, as before */
    NAME("another's TX off, the app's PTT held"); rest(); key(APP, true); ms(300); RadioManagement_Request_TxOff(); ms(100);
    CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0, "the app's TX ended");
    /* a refusal, and TX gone some other way before the handler runs: nothing is left of it for the next over */
    NAME("a refusal, then a trip"); rest(); key(CAT, true); ms(300); refuse(R_BAND); RadioManagement_SwitchTxRx(TRX_MODE_RX, false); ms(30);
    CHECK(tx_offs == 0 && !ts.tx_stop_req, "left behind"); key(CAT, true); ms(300); CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 1, "the next over ended");
}

/* the main loop's power-off (Low voltage cutoff asks for it; CAT 0x0C did until stock-gaps, by these two lines) */
static void ask_off(void)
{
    if (ts.txrx_mode == TRX_MODE_RX || RadioManagement_LettingGo())
        UiDriver_PowerOffRequest();
}

static void power(void)             /* a power-off asked for after a PTT off: once, in receive */
{
    static const int at[] = { 0, 1, 12, 60 };
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        NAME("mode %u, CAT's power off %d ms after its PTT off", mode, at[i]);
        talk(CAT, 700);
        ms(at[i]);
        CHECK(at[i] || ts.txrx_mode == TRX_MODE_TX, "TX already off");
        const uint32_t asked = now_ms;
        ask_off();
        ms(200);
        CHECK(offs_n == 1 && unkeys == 1 && offs_ms - asked <= LIMIT, "%d power-offs, %u ms after it was asked", offs_n, offs_ms - asked);
    }
    NAME("CAT's power off in receive"); rest(); ask_off(); ms(2); CHECK(offs_n == 1, "%d power-offs", offs_n);
    NAME("CAT's power off while keyed"); rest(); key(CAT, true); ms(700); ask_off(); ms(50); key(CAT, false); ms(700);
    CHECK(offs_n == 0 && ts.txrx_mode == TRX_MODE_RX, "%d power-offs", offs_n);
    NAME("CAT's power off, then a key-up"); rest(); key(CAT, true); ask_off(); RadioManagement_HandlePttOnOff(); ms(700); key(CAT, false); ms(700);
    CHECK(offs_n == 0, "asked in receive, done after a later over");
}

static void again(int first, int way)
{
    NAME("mode %u, %s right after %s let go", mode, way_name[way], way_name[first]);
    talk(first, 700);
    if (way == first && way != MIC && way != APP && way != APP_BT) {   /* in the same pass, before the handler looks: the over goes on, as one */
        key(way, true);
        ms(500);
        CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0 && keyups == 1, "one pass: %d unkeys, %d key-ups", unkeys, keyups);
        talk(first, 700);
    }
    ms(first == MIC ? 51 : 12);
    const uint32_t t0 = now_ms;
    key(way, true);
    ms(1000);
    CHECK(unkeys == 1 && keyups == 2 && on_ms - t0 <= 20u, "%d unkeys, %d key-ups, the second after %u ms", unkeys, keyups, on_ms - t0);
    CHECK(ts.txrx_mode == TRX_MODE_TX, "the new over ended by itself");
    key(way, false);
    ms(60);
    if (verbose) printf("%s: on %d, off %d\n", row, (int)(on_ms - t0), (int)(off_ms - t0));
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 2, "TX goes on");
}

/* app-hand: the app's PTT on in the pass that has another holder's release: the over goes on, the app's, and ends with the
 * app's own release, link or stop, in either order; nobody holding it, it ends within the handler's next pass */
#define OFF(what) do { ms(11); CHECK(ts.txrx_mode == TRX_MODE_RX && !app_ptt(), "%s: TX goes on", what); ms(700); \
    CHECK(ts.txrx_mode == TRX_MODE_RX && keyups == 1 && unkeys == 1, "%s: %d key-ups, %d unkeys", what, keyups, unkeys); } while (0)
static void one_pass(int first, int way)
{
    const int port = way == APP ? 0 : 1;
    NAME("mode %u, %s in the pass %s is let go", mode, way_name[way], way_name[first]);
    talk(first, 700); key(way, true);
    ms(1);
    CHECK(app_ptt(), "the app's PTT was refused");
    ms(500);
    CHECK(ts.txrx_mode == TRX_MODE_TX && app_ptt() && unkeys == 0 && keyups == 1, "%d unkeys, %d key-ups", unkeys, keyups);
    key(way, false); OFF("the app's release");
    talk(first, 700); key(way, true); key(way, false); OFF("its release in the same pass");
    talk(first, 700); key(way, true); app_send(port, OP_BYE, false); OFF("its link gone in the same pass");
    talk(first, 700); key(way, true); ms(300); app_send(port, OP_BYE, false); OFF("its link gone later");
    talk(first, 700); app_send(port, OP_BYE, false); key(way, true); OFF("its link gone before the press");
    talk(first, 700); key(way, true); key_in(OPCTL_KEY_REFUSE, now_ms, false, now_ms); OFF("the take-back key in the same pass");
    talk(first, 700); key(way, true); P = &ports[port]; run(opctl_drop(&P->ctl, OPP_LAPSED)); OFF("its link lapsed in the same pass");
    talk(first, 700); key(way, true); ms(300); tx_lock = true; RadioManagement_Pmr171TxRecheck(); ms(1); tx_lock = false;
    CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1, "a refusal: TX goes on"); key(way, false); OFF("a refusal, then the release");
    talk(first, 700); RadioManagement_TailStop(); key(way, true); OFF("a stop before the press");
    talk(first, 700); tx_lock = true; key(way, true); OFF("TX lock");
    /* TX is up, so no switch asks the TX check again: the press's own is the only one */
    talk(first, 700); off_range = true; key(way, true); CHECK(!app_ptt(), "taken past the TX range"); OFF("the TX range");
    talk(first, 700); guarded = true; key(way, true); CHECK(!app_ptt(), "taken past a protection"); OFF("a protection");
    talk(first, 700); key(way, true); ms(300); refuse(R_BAND); ms(2); CHECK(!app_ptt(), "its key-up outlives a refused move"); OFF("a move it can't make");
    talk(first, 700); key(way, true); refuse(R_BAND); OFF("a refused move in the same pass");
    talk(first, 700); key(way, true); RadioManagement_SwitchTxRx(TRX_MODE_RX, false); ts.ptt_req = false;
    P = &ports[port]; run(opctl_refused(&P->ctl, &P->link, 64, now_ms)); OFF("a trip in the same pass");   /* Unkey, and its note to the links */
    talk(first, 30000); key(way, true); ms(9900); CHECK(ts.txrx_mode == TRX_MODE_TX, "off before the TX timer");
    ms(120); CHECK(ts.txrx_mode == TRX_MODE_RX && !app_ptt(), "the TX timer started again"); key(way, true); OFF("the TX timer, still pressed");
    if (first == way) return;
    rest(); key(first, true); ms(700); key(way, true); key(first, false); OFF("the press first, the release after it");
}

/* the release of one holder is no way in beside another: somebody still holds TX, or has asked since */
static void beside(int first, int way)
{
    const int port = way == APP ? 0 : 1, other = way == APP ? APP_BT : APP;
#define ALONE(what) CHECK(!ports[port].ctl.ptt, "%s: taken beside it", what)
    NAME("mode %u, %s let go, %s pressed beside another", mode, way_name[first], way_name[way]);
    talk(first, 700); key(first, true); key(way, true); ALONE("the same one on again");
    ms(300); CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0, "the new over ended"); key(first, false); OFF("the same one on again");
    talk(first, 700); key(MIC, true); key(way, true); ALONE("the mic pressed since");
    ms(300); CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0, "the mic's over ended"); key(MIC, false); ms(50); OFF("the mic pressed since");
    rest(); key(MIC, true); ms(700); key(first, true); ms(100); key(first, false); key(way, true); ALONE("the mic held all along"); key(MIC, false); OFF("the mic held all along");
    rest(); key(other, true); ms(700); key(first, true); ms(100); key(first, false); ms(50);
    if (first == CAT_BT && other == APP_BT) {
        /* cat-unkey-3: "the other link's app" is here the app on the CAT's own link, Bluetooth, and a stop always works: the
         * CAT's PTT off there ends the app's over too, as on USB. So nobody holds TX, and the press on USB is an over of its own */
        CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 1 && !ports[1].ctl.ptt, "the app's over on the same link went on after the CAT's stop");
        key(way, true); ms(300);
        CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 2 && ports[port].ctl.ptt, "a press after that stop doesn't key");
        key(way, false); ms(50);
        CHECK(ts.txrx_mode == TRX_MODE_RX && unkeys == 2 && !app_ptt(), "and its release doesn't end it");
    } else {
        key(way, true); ALONE("the other link's app");
        ms(300); CHECK(ts.txrx_mode == TRX_MODE_TX && unkeys == 0, "the other app's over ended"); key(other, false); OFF("the other link's app");
    }
    talk(first, 700); RadioManagement_Request_TxOnPaddle(); key(way, true); ALONE("a tap of the paddle since"); ms(50); OFF("a tap of the paddle since");
    rest(); key(other, true); ms(700); app_send(1 - port, OP_BYE, false); key(way, true); ALONE("the other app's link gone, a stop"); OFF("the other app's link gone, a stop");
}

/* two holders at once, let go in either order, a pass apart or in the same one: with both gone nothing holds TX */
static void pairs(int a, int b)
{
    static const int gap[] = { 0, 1, 100 };
    for (unsigned g = 0; g < sizeof gap / sizeof gap[0]; g++)
        for (int swap = 0; swap < 2; swap++) {
            NAME("mode %u, %s and %s, %s let go first by %d ms", mode, way_name[a], way_name[b], way_name[swap ? b : a], gap[g]);
            rest(); key(a, true); ms(300); key(b, true); ms(300);
            CHECK(ts.txrx_mode == TRX_MODE_TX && keyups == 1 && unkeys == 0, "%d key-ups, %d unkeys", keyups, unkeys);
            key(swap ? b : a, false); ms(gap[g]); key(swap ? a : b, false);
            ms(60); CHECK(ts.txrx_mode == TRX_MODE_RX, "TX goes on with nobody holding it");
            CHECK(!app_ptt() && !bt.keyed && !CatDriver_CatPttActive(), "a holder left behind");
            ms(700); CHECK(ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req && keyups == 1, "keyed again by itself: %d key-ups", keyups);
        }
}

static void timer(void)             /* the TX timer, 40 s */
{
    NAME("mode %u, the TX timer", mode);
    rest();
    key(CAT, true);
    ms(39950);
    CHECK(ts.txrx_mode == TRX_MODE_TX, "off before its time");
    ms(65);
    CHECK(ts.txrx_mode == TRX_MODE_RX && off_ms - on_ms <= 40010u, "%u ms of TX", off_ms - on_ms);
    ms(1000);
    CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_RX, "keyed again");
}

int main(int argc, char **argv)     /* -v: when each over ended */
{
    static const uint8_t modes[] = { DEMOD_DIGI, DEMOD_USB };
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    for (unsigned m = 0; m < sizeof modes; m++) {
        mode = modes[m];
        for (int way = 0; way < WAYS; way++) for (int len = 60; len < 900; len += 83) plain(way, len);
        ends();
        power();
        for (int first = 0; first < WAYS; first++) for (int way = 0; way < WAYS; way++) again(first, way);
        timer();
        static const int let[] = { CAT, CAT_BT, FT817, APP, APP_BT, BT_MIC };   /* a release that is a message, taken where it is read */
        for (unsigned i = 0; i < sizeof let / sizeof let[0]; i++) for (int way = APP; way <= APP_BT; way++) one_pass(let[i], way);
        for (int first = CAT; first <= FT817; first++) for (int way = APP; way <= APP_BT; way++) beside(first, way);
        for (int a = 0; a < WAYS; a++) for (int b = 0; b < WAYS; b++) if (a != b) pairs(a, b);
    }
    refused_held();
    printf("pttend: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
