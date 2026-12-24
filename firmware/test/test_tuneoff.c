/* SPDX-License-Identifier: GPL-3.0-or-later
 * tune-cat-stop (Aram, #407): a PTT off from a program ends the radio's own carrier: a tune asked for, waiting for its
 * relays, keyed or between two key-ups, an auto tune, the SWR sweep and TUNE, by every path a program has: the stock CAT
 * command, the FT-817 command, RTS, a USB packet the full ring dropped, the open protocol. Nothing keys after it, and the
 * user's mode and tune level are back.
 *
 * The real files whole: pmr171_tuner_glue.c (with test_tuner_glue.c's stubs), pmr171_swrsweep_glue.c, pmr171_pttstop_glue.c,
 * tuner.c and swrsweep.c. Cut out of the fork's text by the Makefile: radio_management.c's requests and PTT handler,
 * cat_driver.c's PTT commands and RTS key, pmr171_cat_glue.c's PTT, pmr171_oproto_glue.c's PTT off. */
#define TUNEOFF
#define main tuner_glue_main
#include "test_tuner_glue.c"
#undef main
#include <stdint.h>
#include "pttpin.h"
#include "oproto.h"
#include "opctl.h"
#include "pmr171_meters_glue.h"

/* ---- the rest of the radio */
#define PMR171_BOARD 1
#define PMR171_CAT 1
enum { PSK_MOD_OFF, PSK_MOD_ACTIVE, PSK_MOD_POSTAMBLE, PSK_MOD_INACTIVE, PSK_MOD_PREAMBLE };
enum { FT817_PTT_ON = 0x08, FT817_PTT_OFF = 0x88, FT817_READ_TX_STATE = 0xbd, FT817_PTT_STATE = 0xf7 };
enum cat_iface { IF_USB, IF_SERIAL };
typedef bool uhsdr_bool;
typedef int psk_modulator_t;
enum { CWGEN_OVER_NONE, CWGEN_OVER_RUNS, CWGEN_OVER_ENDS, CWGEN_OVER_SWITCH };
enum { CW_KEYER_MODE_STRAIGHT = 2 };
static struct { float fwd_pwr, vswr_dampened; } swrm = { 5.0f, 1.2f };
static struct { enum cat_iface active; } ctx;
static struct { bool cat_ptt_active; } cat_driver;
static bool cat_ptt_active, rts, tx_lock, link_ptt;
static enum cat_iface cat_ptt_iface;
static uint32_t cat_ptt_at, rx_out;
static volatile uint8_t tx_by;
static volatile bool line_tx;
uint32_t HAL_GetTick(void) { return now_ms; }
void Pmr171Ptt_Press(void) { }
#define Pmr171Ptt_LinkPress() (Pmr171PttStop_Program(), Pmr171Ptt_Press())   /* pmr171_cwtext_glue.c's, with no text */
#define __get_IPSR() 0u
static uint8_t limit_4bits(float v) { return v > 15.0f ? 15 : (uint8_t)v; }
static bool is_splitmode(void) { return false; }
static bool is_demod_psk(void) { return false; }
static bool is_demod_rtty(void) { return false; }
static bool CatDriver_PTTKeyPressed(void) { return rts; }
static bool mic;
bool Board_PttDahLinePressed(void) { return mic; }
static bool RadioManagement_IsTxDisabled(void) { return tx_lock; }
#define Psk_Modulator_GetState() PSK_MOD_OFF
#define Psk_Modulator_SetState(s) ((void)(s))
#define Pmr171TxPolicy_Check(hz, m) ((void)(hz), (void)(m), TXP_OK)
#define RadioManagement_FmRefuse() false
#define Pmr171Vox_Holding() false
#define Pmr171Vox_TxOffCmd() ((void)0)
#define Pmr171Ft8_Holding() false
#define Pmr171PttPin_Look() ((void)0)
#define RadioManagement_TxStale() false
#define Pmr171Cat_PttLate(iface, ms, fell, on) false
#define Ft817Cat_PttLate(...) false
#define CwGen_TypedBusy() false
#define Rtty_Modulator_Sending() false
#define CwGen_Over(x) ((void)(x))
#define CwGen_TxOff() ((void)0)
#define CwGen_TypedNext(x) ((void)(x), false)
#define CwGen_KeysKept() false
#define CwGen_KeptMoved() false
#define CwGen_DropKept() ((void)0)
int Pmr171Oproto_PttActive(void);
int Pmr171Oproto_PttActive(void) { return link_ptt; }
int Pmr171Bt_PttActive(void);
int Pmr171Bt_PttActive(void) { return 0; }
uhsdr_bool CatDriver_CatPttActive(void);
void CatDriver_DropPtt(void);
/* pmr171_pttstop_glue.c's senders: none here */
_Bool Pmr171Ft8_Sending(void) { return 0; }
_Bool Pmr171Js8_Sending(void) { return 0; }
_Bool Pmr171Aprs_Sending(void) { return 0; }
_Bool Pmr171Olivia_Sending(void) { return 0; }
_Bool Pmr171CwText_Sending(void) { return 0; }
_Bool Pmr171Keyer_Sending(void) { return 0; }
_Bool Pmr171Acall_Sending(void) { return 0; }
_Bool Pmr171Sstv_Sending(void) { return 0; }
void Pmr171Olivia_PttStop(void) { }
void Pmr171CwText_PttStop(void) { }
void Pmr171Keyer_PttPress(void) { }
void Pmr171Acall_PttStop(void) { }
void Pmr171Sstv_PttStop(void) { }
_Bool Pmr171PttPin_Raw(pttpin_line_t line) { (void)line; return 0; }
_Bool Pmr171PttPin_Held(pttpin_line_t line) { (void)line; return 0; }
/* the sweep's neighbours */
void Pmr171Meters_PwrRestart(void) { }
void Pmr171ChanUi_FreqMoved(uint32_t from, uint32_t to) { (void)from; (void)to; }
int Pmr171RfPath_Selection(uint32_t hz, uint8_t *bpf, uint8_t *lpf) { (void)hz; *bpf = 1; *lpf = 1; return 1; }

/* ---- the TX switch: a key-up and what it keyed */
static unsigned ups;
static void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_TX && ts.txrx_mode != TRX_MODE_TX) ups++;
    ts.txrx_mode = m;
}
bool RadioManagement_Tune(bool on)
{
    if (on) {
        ts.power_level = ts.tune_power_level;
        Pmr171PttStop_TuneKeyUp(1);
        RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
        Pmr171PttStop_TuneKeyUp(0);
        keyups++;
    } else
        RadioManagement_SwitchTxRx(TRX_MODE_RX, true);
    return on;
}
#include TO_RMH
#include TO_RM
#define CatDriver_CatPttActive Ft817Cat_CatPttActive
#include TO_DRV
#undef CatDriver_CatPttActive
#include TO_CAT

static bool usb_off;                    /* an 88 lands in the USB interrupt as the carrier's CW is set, just before its key-up */
void RadioManagement_SetDemodMode(uint8_t m)
{
    static const uint8_t lost[5] = { 0, 0, 0, 0, FT817_PTT_OFF };
    ts.dmod_mode = m;
    if (usb_off && m == DEMOD_CW) { usb_off = false; usb_dropped(lost, 5); }
}

/* ---- the main loop's pass, in ui_driver.c's order: 10 ms */
static float load_swr = 3.0f;
static void pass(void)
{
    now_ms += 10u;
    if (ts.tx_stop_req || ts.ptt_req) RadioManagement_HandlePttOnOff();
    Pmr171PttStop_Tick(now_ms);
    RadioManagement_HandlePttOnOff();
    df.tune_old = df.tune_new;
    if (ts.txrx_mode == TRX_MODE_TX) {
        const float r = (load_swr - 1.0f) / (load_swr + 1.0f);
        Pmr171SwrSweep_Reading(1.0f, r * r);
        Pmr171Tuner_Reading(1.0f, r * r);
    }
    Pmr171SwrSweep_Tick(now_ms);
    (void)Pmr171Tuner_Tick(now_ms);
}

/* ---- the program's paths */
enum { BY_CAT, BY_FT817, BY_RTS, BY_LOST, BY_APP, BY_APP_ON, BY_CAT_ON, BY_FT817_ON, PATHS };
static const char *const path_name[PATHS] = { "stock CAT", "FT-817 88", "RTS", "a dropped packet's 88", "the app", "the app, on then off",
                                              "stock CAT, on then off", "FT-817, on then off" };
static void app(uint8_t on)
{
    const struct oproto_msg m = { .type = OP_PTT, .u.ptt.on = on };
    if (on) { link_ptt = true; run_app(OPCTL_TX_ON); return; }
    vox_stop(&m);
    if (link_ptt) { link_ptt = false; run_app(OPCTL_TX_OFF); }   /* opctl.c: nothing to let go of, nothing asked */
}
static void before(int p)       /* RTS up since before the carrier, its key-up refused then: it holds nothing */
{
    if (p != BY_RTS) return;
    tx_lock = true; rts = true; rts_poll(); tx_lock = false;
}
static void off(int p)
{
    static const uint8_t lost[5] = { 0, 0, 0, 0, FT817_PTT_OFF };
    uint8_t resp[32];
    switch (p) {
    case BY_CAT_ON:   glue_set_ptt(true); glue_set_ptt(false); break;
    case BY_CAT:      glue_set_ptt(false); break;
    case BY_FT817_ON: ft817_cmd(FT817_PTT_ON, resp); ft817_cmd(FT817_PTT_OFF, resp); break;
    case BY_FT817:    ft817_cmd(FT817_PTT_OFF, resp); break;
    case BY_RTS:      rts = false; rts_poll(); break;
    case BY_LOST:     usb_dropped(lost, 5); break;
    case BY_APP_ON:   app(1); app(0); break;
    default:          app(0); break;
    }
}

/* ---- the carriers, each at a moment */
enum { ASKED, RELAYS, STARTED, KEYED, BETWEEN, AUTO_DUE, AUTO_WAITS, AUTO_KEYED, SWEEP, SWEEP_KEYED, TUNE, WHENS };
static const char *const when_name[WHENS] = { "a tune asked for", "a tune, its relays moving", "a tune, before its first key-up", "a tune, keyed",
    "a tune, between two key-ups", "an auto tune due at the unkey", "an auto tune, its relays moving", "an auto tune, keyed",
    "the sweep, before its key-up", "the sweep, keyed", "TUNE" };
static bool carrier_now(void) { return Pmr171Tuner_Busy() || start_req || auto_pend || Pmr171SwrSweep_Running() || ts.tune; }
static void clean(void)
{
    Pmr171SwrSweep_PowerOff();
    Pmr171Tuner_PowerOff();
    mic = link_ptt = rts = false; rts_poll();
    CatDriver_DropPtt();
    ts.ptt_req = ts.tx_stop_req = false; ts.tune = 0; ts.txrx_mode = TRX_MODE_RX;
    for (int i = 0; i < 20; i++) pass();
    reset(0);
    ts.tune_power_level = 7; ts.dmod_mode = DEMOD_USB; ts.cw_sidetone_freq = 750;
    df.tune_old = df.tune_new;
    load_swr = 3.0f;
    for (int i = 0; i < 20; i++) pass();
    keyups = ups = 0;
}
#define UNTIL(c, n) do { unsigned k_ = 0; while (!(c) && k_++ < (n)) pass(); CHECK(c, #c); } while (0)
static void start(int w)
{
    if (w >= AUTO_DUE && w <= AUTO_KEYED) {     /* the operator's own key-up into a bad SWR */
        pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
        pmr171_tuner_on = 1;
        tn.auto_band = TUN_NO_BAND;
        for (int i = 0; i < 5; i++) pass();
        mic = true; ts.txrx_mode = TRX_MODE_TX;
        UNTIL(auto_pend, 20u);
        if (w == AUTO_DUE) return;
        mic = false;
    } else if (w <= BETWEEN) {
        (void)Pmr171Tuner_Key(1);
        CHECK(start_req, "TUNE held: a tune asked for");
        if (w == ASKED) return;
    } else if (w <= SWEEP_KEYED) {
        {   /* spur-guard: a sweep of 10 m or 6 m starts nothing and says why; one across the edge stops at it */
            spur_row = 0;
            const char *a = Pmr171SwrSweep_Start(28000000u, 29700000u, false), *b = Pmr171SwrSweep_Start(50000000u, 54000000u, false);
            CHECK(a && b && !strcmp(a, "TX off: stray signals, 10/6 m") && !strcmp(b, a) && !Pmr171SwrSweep_Running(),
                  "a sweep of 10 m or 6 m starts nothing and says why");
            spur_row = 1;
        }
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        CHECK(Pmr171SwrSweep_Running(), "the sweep runs");
        if (w == SWEEP_KEYED) UNTIL(ts.tune && sws_running(Pmr171SwrSweep_State()) && Pmr171SwrSweep_State()->idx > 2, 200u);
        return;
    } else { ts.tune = RadioManagement_Tune(true); pass(); return; }
    UNTIL(pend_start || tuning, 300u);
    if (w == RELAYS || w == AUTO_WAITS) return;
    UNTIL(tuning, 3000u);
    if (w == STARTED) return;
    UNTIL(ts.tune, 3000u);
    if (w == BETWEEN) UNTIL(tuning && !ts.tune, 3000u);
}

static void stops(void)
{
    for (int w = 0; w < WHENS; w++) for (int p = 0; p < PATHS; p++) {
        char t[160];
        const bool taps = p == BY_APP_ON || p == BY_CAT_ON || p == BY_FT817_ON;
        if (taps && w == AUTO_DUE) continue;    /* the mic is on the air there: a program's PTT on is refused or takes it over */
        clean();
        before(p);
        start(w);
        const unsigned n = ups;
        CHECK(carrier_now(), "a carrier, or one due");
        off(p);
        pass(); pass(); pass();
        if (mic) {                              /* the operator's own over: RTS's and the app's PTT off with no key-up of their own leave it on */
            CHECK((ts.txrx_mode == TRX_MODE_TX) == (p == BY_RTS || p == BY_APP), "the operator's over: as before this change");
            mic = false;
            for (int i = 0; i < 6; i++) pass();
        }
        snprintf(t, sizeof t, "%s, PTT off by %s: ended within 3 passes", when_name[w], path_name[p]);
        CHECK(!carrier_now() && ts.txrx_mode == TRX_MODE_RX, t);
        for (int i = 0; i < 300; i++) pass();
        snprintf(t, sizeof t, "%s, PTT off by %s: nothing keyed in the 3 s after", when_name[w], path_name[p]);
        CHECK(ups == n && !carrier_now() && ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req && !CatDriver_CatPttActive(), t);
        snprintf(t, sizeof t, "%s, PTT off by %s: the user's mode, dial and tune level", when_name[w], path_name[p]);
        CHECK(ts.dmod_mode == DEMOD_USB && ts.tune_power_level == 7 && df.tune_new == rx_dial, t);
        if (w > ASKED && w <= AUTO_KEYED && w != AUTO_DUE && w != RELAYS && w != AUTO_WAITS)
            CHECK(end_res_now(NULL, NULL) == TUN_RES_STOP || taps, "a tune that ran: ended as TUNE ends it");
        /* and the next one starts and keys */
        (void)Pmr171Tuner_Key(1);
        UNTIL(ts.tune, 3000u);
    }
}

/* a program that writes PTT off all the time, with nothing on: no effect, then or later */
static void routine(void)
{
    for (int p = 0; p <= BY_APP; p++) {
        clean();
        before(p);
        for (int i = 0; i < 50; i++) { if (p != BY_RTS || i == 0) off(p); pass(); }
        CHECK(ups == 0 && !carrier_now(), "PTT off with no carrier: nothing");
        off(p);
        (void)Pmr171Tuner_Key(1);               /* TUNE right after it, in the same pass */
        UNTIL(ts.tune, 3000u);
        CHECK(tuning, "a tune after it runs");
    }
    /* PTT off, then on, over a tune: the program is on the air once the tune has ended */
    clean(); start(KEYED);
    glue_set_ptt(false); glue_set_ptt(true);
    for (int i = 0; i < 20; i++) pass();
    CHECK(!carrier_now() && ts.txrx_mode == TRX_MODE_TX && CatDriver_CatPttActive(), "off then on over a tune: the program's own TX");
    for (int i = 0; i < 100; i++) pass();
    CHECK(ts.txrx_mode == TRX_MODE_TX, "and it stays");
    glue_set_ptt(false); pass(); pass();
    CHECK(ts.txrx_mode == TRX_MODE_RX, "until its PTT off");
}

/* a PTT off that lands in the tick itself, just before the key-up */
static void mid_tick(void)
{
    for (int w = STARTED; w <= SWEEP; w += SWEEP - STARTED) {
        clean(); start(w);
        usb_off = true;
        for (int i = 0; i < 300 && usb_off; i++) pass();
        CHECK(!usb_off, "the carrier's CW set");
        for (int i = 0; i < 300; i++) pass();
        CHECK(ups == 0 && !carrier_now(), "PTT off just before the key-up: no key-up at all");
    }
}

int main(void)
{
    stops();
    routine();
    mid_tick();
    printf("PTT off over a carrier: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
