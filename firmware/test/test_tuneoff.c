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
void Pmr171Keyer_LinkStop(void);
static int keyer_stops;
void Pmr171Keyer_LinkStop(void) { keyer_stops++; }   /* link-stops: its own test: test_keyer_glue.c */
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
bool is_splitmode(void) { return split != 0; }
bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
int Pmr171TxSwitch_VuSweepRefused(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; return 0; }
int Pmr171TxSwitch_VuModeSpanRefused(uint32_t lo, uint32_t hi, uint8_t m) { (void)lo; (void)hi; (void)m; return 0; }
static bool is_demod_psk(void) { return false; }
static bool is_demod_rtty(void) { return false; }
static bool CatDriver_PTTKeyPressed(void) { return rts; }
static const struct { bool dtr; } cdcvcp_ctrllines = { true };   /* the port stays open: a closed one is test_pttend's */
static bool mic;
bool Board_PttDahLinePressed(void) { return mic; }
bool RadioManagement_IsTxDisabled(void) { return tx_lock; }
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
#define CwGen_AbortSending() ((void)0)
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
static bool ft8_run;   /* an FT8 run in hand, between its slots */
_Bool Pmr171Ft8_Sending(void) { return ft8_run; }
_Bool Pmr171Js8_Sending(void) { return 0; }
_Bool Pmr171Aprs_Sending(void) { return 0; }
_Bool Pmr171Olivia_Sending(void) { return 0; }
_Bool Pmr171CwText_Sending(void) { return 0; }
_Bool Pmr171Keyer_Sending(void) { return 0; }
_Bool Pmr171Acall_Sending(void) { return 0; }
_Bool Pmr171Sstv_Sending(void) { return 0; }
_Bool Pmr171Sstv_Armed(void) { return 0; }
/* window-guard: where the sends lie */
void Pmr171Ft8_TxHz(uint16_t *a, uint16_t *b) { *a = *b = 1500; }
void Pmr171Js8_TxHz(uint16_t *a, uint16_t *b) { *a = *b = 1500; }
void Pmr171Olivia_TxHz(uint16_t *a, uint16_t *b) { *a = *b = 1500; }
void Pmr171Olivia_PttStop(void) { }
_Bool Pmr171Hell_Sending(void) { return 0; }
void Pmr171Hell_TxHz(uint16_t *a, uint16_t *b) { *a = *b = 1000; }
void Pmr171Hell_PttStop(void) { }
void Pmr171CwText_PttStop(void) { }
void Pmr171Keyer_PttPress(void) { }
void Pmr171CwText_CatStop(void) { }          /* cat-cwtext: test_pttstop_glue */
void Pmr171Acall_PttStop(void) { }
void Pmr171Sstv_PttStop(void) { }
_Bool Pmr171PttPin_Raw(pttpin_line_t line) { (void)line; return 0; }
_Bool Pmr171PttPin_Held(pttpin_line_t line) { (void)line; return 0; }
/* the sweep's neighbours */
void Pmr171ChanUi_FreqMoved(uint32_t from, uint32_t to) { (void)from; (void)to; }
static BandInfo band_now;
const BandInfo *RadioManagement_GetBand(uint32_t f) { band_now.hz = f; return &band_now; }
static unsigned sets, sets_rx;
bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t lvl)    /* keyed: at once */
{
    CHECK(b->hz == df.tune_new, "the band it is keyed on");
    sets++; sets_rx += ts.txrx_mode != TRX_MODE_TX;
    ts.power_level = lvl;
    return true;
}
int Pmr171RfPath_Selection(uint32_t hz, uint8_t *bpf, uint8_t *lpf) { (void)hz; *bpf = 1; *lpf = 1; return 1; }

/* ---- the TX switch: a key-up and what it keyed */
static unsigned ups;
static uint8_t user_level;
void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_TX && ts.txrx_mode != TRX_MODE_TX) ups++;
    ts.txrx_mode = m;
}
volatile uint32_t pmr171_txr_count;
volatile uint8_t pmr171_txr_last;
static bool gate_on, up_quiet;  /* sweep-fix-3: a carrier's key-up asks the tuner's gate, as the fork's does */
static uint8_t keyup_why;       /* the key-up refused for this, noted as Pmr171TxRefuse_Note keeps it */
bool RadioManagement_Tune(bool on)
{
    if (on && keyup_why) {
        pmr171_txr_last = keyup_why;
        pmr171_txr_count++;
        return false;
    }
    if (on && gate_on && Pmr171Tuner_KeyGate() != PMR171_TUNER_GO) return false;
    if (on) {
        up_quiet = rly_quiet();
        user_level = ts.power_level;
        ts.power_level = ts.tune_power_level;
        Pmr171PttStop_TuneKeyUp(1);
        RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
        Pmr171PttStop_TuneKeyUp(0);
        keyups++;
    } else {
        RadioManagement_SwitchTxRx(TRX_MODE_RX, true);
        ts.power_level = user_level;
    }
    return on;
}
#include TO_RMH
#include TO_RM
#define CatDriver_CatPttActive Ft817Cat_CatPttActive
#define CAT_PTT_RELEASED() RadioManagement_Released(1u)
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
static float load_swr = 3.0f, watts = 1.0f, a_step = 1.0f;   /* forward power at the lowest step, and times this a step up */
static uint8_t top_level;            /* the most power keyed: the lowest level */
static const char *tuner_said;        /* the tuner's last note */
static bool began;                   /* a tune began: its relays go to bypass first */
static unsigned over_n;              /* results in a row over 10:1 over the sweep's lowest step (test_tune_glue has the real rule) */
static void pass(void)
{
    now_ms += 10u;
    if (ts.tx_stop_req || ts.ptt_req) RadioManagement_HandlePttOnOff();
    Pmr171PttStop_Tick(now_ms);
    RadioManagement_HandlePttOnOff();
    df.tune_old = df.tune_new;
    if (ts.txrx_mode == TRX_MODE_TX) {
        const float r = (load_swr - 1.0f) / (load_swr + 1.0f);
        const float f = watts * powf(a_step, (float)level_min - (float)ts.power_level);
        if (ts.power_level < top_level) top_level = ts.power_level;
        Pmr171SwrSweep_Reading(f, f * r * r, 14.0f * f, f > 0.013f);   /* as the stock's watts and the bench's go */
        Pmr171Tuner_Reading(f, f * r * r);
    }
    Pmr171SwrSweep_Tick(now_ms);
    const char *const say = Pmr171Tuner_Tick(now_ms);
    if (say) tuner_said = say;
    began |= pend_start || tuning;
    latched = TXPR_OK;                                  /* RX for a tick: released */
    over_n = Pmr171SwrSweep_Raised() && load_swr > 10.0f ? over_n + 1u : 0u;
    if (over_n >= 25u) { latched = TXPR_VSWR_HIGH; ts.tune = RadioManagement_Tune(false); over_n = 0; }
}

/* ---- the program's paths */
enum { BY_CAT, BY_FT817, BY_RTS, BY_LOST, BY_APP, BY_APP_ON, BY_CAT_ON, BY_FT817_ON, PATHS };
static const char *const path_name[PATHS] = { "stock CAT", "FT-817 88", "RTS", "a dropped packet's 88", "the app", "the app, on then off",
                                              "stock CAT, on then off", "FT-817, on then off" };
static void app(uint8_t on)
{
    const struct oproto_msg m = { .type = OP_PTT, .u.ptt.on = on };
    if (on) { link_ptt = true; run_app(OPCTL_TX_ON); return; }
    const int k0 = keyer_stops;
    vox_stop(&m);
    CHECK(keyer_stops == k0 + 1, "the app's PTT off ends a KEYER clip, with no key-up of its own held");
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
            CHECK(a && b && !strcmp(a, "TX off: stray signals, 10/6/2 m") && !strcmp(b, a) && !Pmr171SwrSweep_Running(),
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
        const uint16_t relays = rly.want;
        tuner_said = NULL; began = false;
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
        if (w == ASKED && !taps)
            CHECK(end_res_now(NULL, NULL) == TUN_RES_STOP && tuner_said && !strcmp(tuner_said, tun_result_text(TUN_RES_STOP)), "a tune asked for: its end reason, and said");
        if (w == AUTO_DUE)
            CHECK(!began && rly.want == relays, "an auto tune due: none begins, no relay moves");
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

/* sweep-power (Aram, #407): 10 mW at the lowest step reads no SWR: up a step at a time, never over the tune step or the
 * step a key-up would use now, the user's levels back at the end; what the screen says */
static void sweep_power(void)
{
    const uint8_t t40 = tun_tune_step(tn.lay, 2, 0, 7100000u);
    const struct { uint8_t own, watt; float up; int held; uint8_t top; bool reads; const char *said; bool low; uint16_t dw; } c[] = {
        { 25, 50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 0, 0 },   /* 0.01 W times 1.4 a step: 0.25 W at step 11 */
        { 25, 50, 1.1f, 0,  t40, false, "About 4 W: MENU stops", 0, 0 },
        { 5,  50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 0, 0 },   /* a fresh radio's step 5: Low power off, the tuner's lowest */
        { 6,  50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 1, 0 },    /* sweep-fix: Low power on, a low step set: its own all the same */
        { 1,  50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 1, 0 },
        { 25, 3,  1.4f, 0,  1,   false, "Sweeping, lowest power: MENU stops", 0, 0 },    /* Watt protection under the tune's 4.0 W */
        { 25, 50, 1.4f, 25, 5,   false, "About step 5: MENU stops", 0, 0 },    /* a hot PA held at step 5 */
        { 0,  50, 1.4f, 0,  1,   false, "Sweeping, lowest power: MENU stops", 0, 0 },    /* not in steps */
        { 25, 50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 1, 11 },   /* sweep-fix: 1.1 W set, Low power on: its own all the same */
        { 3,  50, 1.4f, 0,  11,  true,  "About 4 W: MENU stops", 1, 100 }, /* 10 W set, the kept step lower */
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        clean();
        level_min = 29; step_kept = c[i].own; pmr171_watt_w = c[i].watt; held_level = c[i].held;
        pmr171_low_power = c[i].low; pmr171_pwr_w = c[i].dw; watts_on = c[i].dw != 0u; watts_max = c[i].dw ? 25 : 0;
        ts.tune_power_level = 7; ts.power_level = (uint8_t)(c[i].own ? PMR171_POWER_STEPS - c[i].own : 2);
        const uint8_t user = ts.power_level;
        watts = 0.01f; a_step = c[i].up; load_swr = 1.5f; top_level = 29; sets = sets_rx = 0;
        const char *said = Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        char t[96];
        snprintf(t, sizeof t, "sweep %u: \"%s\"", i, said);
        CHECK(!strcmp(said, c[i].said) && strlen(said) <= 37u, t);
        unsigned n = 0;
        while (Pmr171SwrSweep_Running() && n++ < 3000u) pass();
        const sws_t *w = Pmr171SwrSweep_State();
        snprintf(t, sizeof t, "sweep %u: keyed at step %u at most, %u passes, best %u, stop %d", i, PMR171_POWER_STEPS - top_level, n, w->best_swr, (int)w->stop);
        CHECK(w->stop == SWS_STOP_DONE && PMR171_POWER_STEPS - top_level == c[i].top && (w->best_swr == 150u) == c[i].reads && sws_none_read(w) == !c[i].reads, t);
        CHECK(Pmr171SwrSweep_Step() == (c[i].own ? c[i].top : 0) && sets == c[i].top - 1u && sets_rx == 0, "one step at a time, keyed");
        CHECK(ts.tune_power_level == 7 && ts.power_level == user && ts.txrx_mode == TRX_MODE_RX && ups == 1, "one key-up; the user's levels back");
        if (i == 0) {                            /* the next one starts at the lowest again; PTT off in the steps ends it */
            ups = 0; top_level = 29;
            (void)Pmr171SwrSweep_Start(7000000u, 7200000u, true);
            CHECK(Pmr171SwrSweep_Step() == 1, "the next sweep: from the lowest");
            UNTIL(Pmr171SwrSweep_Step() == 6, 300u);
            off(BY_CAT); pass(); pass();
            CHECK(!Pmr171SwrSweep_Running() && ts.txrx_mode == TRX_MODE_RX && ts.power_level == user && ts.tune_power_level == 7, "PTT off on the way up: ended, levels back");
        }
    }
    /* sweep-low: a table step that gives too little, and the meters' climb past it, one key-up, the user's levels back; a live sweep
     * and a low Watt protection keep to less */
    for (unsigned i = 0; i < 4u; i++) {
        clean();
        for (unsigned k = 0; k < 31u; k++) sweep_table[k] = (uint16_t)(k * 4u);     /* the tables know every step */
        level_min = 29; step_kept = 25; pmr171_watt_w = i == 2u ? 4 : 50; held_level = i == 3u ? 14 : 0;
        pmr171_low_power = 1; pmr171_pwr_w = 0; watts_on = 0; watts_max = 0;
        ts.tune_power_level = 7; ts.power_level = 5;
        watts = 0.0016f; a_step = 1.4f; load_swr = 1.5f; top_level = 29; sets = sets_rx = 0;      /* 0.065 at step 12, 0.25 at 16 */
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, i == 1u);
        unsigned n = 0;
        while (Pmr171SwrSweep_Running() && n++ < 3000u) pass();
        const sws_t *w = Pmr171SwrSweep_State();
        static const unsigned top[4] = { 17u, 12u, 15u, 16u };
        char t[96];
        snprintf(t, sizeof t, "low sweep %u: step %u at most, best %u, stop %d", i, PMR171_POWER_STEPS - top_level, w->best_swr, (int)w->stop);
        CHECK(PMR171_POWER_STEPS - top_level == top[i] && (i == 1u ? w->stop == SWS_STOP_NO_READ : w->stop == SWS_STOP_DONE) && (i != 0u || w->best_swr == 150u), t);
        CHECK(ts.tune_power_level == 7 && ts.power_level == 5 && ts.txrx_mode == TRX_MODE_RX && ups == 1u, "one key-up; the user's levels back");
    }
    memset(sweep_table, 0, sizeof sweep_table);
    pmr171_watt_w = 50; held_level = 0;
    /* the watts by band, on the radio they were measured on only; live too */
    static const struct { uint32_t lo, hi; uint8_t range; const char *said; } b[] = {
        { 1800000u, 2000000u, 0, "Up to 5 W, SWR trip 10: MENU stops" },   { 3500000u, 3800000u, 0, "Up to 5 W, SWR trip 10: MENU stops" },
        { 7000000u, 7200000u, 0, "Up to 4 W, SWR trip 10: MENU stops" },   { 14000000u, 14350000u, 0, "Up to 5 W, SWR trip 10: MENU stops" },
        { 18068000u, 18168000u, 0, "Up to 5 W, SWR trip 10: MENU stops" }, { 10100000u, 10150000u, 0, "Live sweep, lowest power: MENU stops" },
        /* tune-range: power range 1 has its own steps, none on 20 m */
        { 14000000u, 14350000u, 1, "Live sweep, lowest power: MENU stops" }, { 7000000u, 7200000u, 1, "To step 13, SWR trip 10: MENU stops" },
    };
    for (unsigned i = 0; i < sizeof b / sizeof b[0]; i++) {
        clean();
        level_min = 29; step_kept = 25; ts.power_level = 0; pmr171_txcal.range = b[i].range;
        pmr171_low_power = 0; pmr171_pwr_w = 0; watts_on = 0; watts_max = 0; pmr171_watt_w = 50; held_level = 0;
        const char *said = Pmr171SwrSweep_Start(b[i].lo, b[i].hi, true);
        CHECK(!strcmp(said, b[i].said) && strlen(said) <= 37u, said);
    }
    pmr171_txcal.range = 0;
    level_min = 0; step_kept = 0; pmr171_watt_w = 50; held_level = 0; watts = a_step = 1.0f;
    pmr171_low_power = 0; pmr171_pwr_w = 0; watts_on = 0; watts_max = 0;
}

/* sweep-power-2 (review P2-1): over the lowest step SWR over 10 ends a live sweep, its points kept; at it, never. sweep-fix-2: nor one
 * of one pass, which reads the whole band and has the trip back once it ends */
static void sweep_swr(void)
{
    for (int k = 0; k < 6; k++) {
        const int up = k % 3, live = k < 3;   /* up 2: at step 2, the first over the lowest */
        clean();
        level_min = 29; step_kept = 25; ts.power_level = 0; ts.tune_power_level = 7;
        watts = up == 2 ? 0.2f : up ? 0.01f : 1.0f; a_step = 1.4f; load_swr = 1.5f; top_level = 29;
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, live);
        const sws_t *w = Pmr171SwrSweep_State();
        UNTIL(w->idx == 12, 3000u);
        CHECK(!!Pmr171SwrSweep_Raised() == (up && live) && Pmr171SwrSweep_Scan(), "over the lowest step and live, or not");
        CHECK(up != 2 || Pmr171SwrSweep_Step() == 2, "at step 2");
        (void)Pmr171SwrSweep_TakeChanged();
        load_swr = 99.0f;
        unsigned n = 0;
        while (Pmr171SwrSweep_Running() && (n++ < 3000u) && !(live && !up && w->sweeps > 1u)) pass();
        if (live && !up) (void)Pmr171SwrSweep_Start(7000000u, 7200000u, true);   /* never ends by itself: MENU */
        while (Pmr171SwrSweep_Running() && n++ < 3010u) pass();
        char t[96], s[40];
        snprintf(t, sizeof t, "SWR 99 from point 12, step %u: stop %d after %u passes", PMR171_POWER_STEPS - top_level, (int)w->stop, n);
        CHECK(w->stop == (!live ? SWS_STOP_DONE : up ? SWS_STOP_SWR : SWS_STOP_KEY) && (w->best_swr == 150u || (live && !up)), t);
        if (!live) CHECK(w->swr[11] == 150u && w->swr[13] >= SWS_OVER10 && w->swr[24] >= SWS_OVER10 && !strcmp(Pmr171SwrSweep_EndText(), "Sweep done"), "the whole band read, over 10 from point 12 on");
        CHECK(!Pmr171SwrSweep_Scan(), "the trip is back");
        if (up && live) {
            CHECK(n <= 27u && Pmr171SwrSweep_TakeChanged(), "within 26 results, the screen told");
            CHECK(w->swr[11] == 150u && w->swr[24] == SWS_UNREAD, "the points before it kept");
            sws_swr_end(w, s, sizeof s);
            CHECK(!strncmp(s, "SWR over 10 at 7.1", 18) && !strcmp(s + 20, ": sweep ended"), s);
        }
        for (int i = 0; i < 100; i++) pass();
        CHECK(ts.txrx_mode == TRX_MODE_RX && ups == 1 && ts.power_level == 0 && ts.tune_power_level == 7 && df.tune_new == rx_dial
              && ts.dmod_mode == DEMOD_USB && !Pmr171SwrSweep_Raised(), "RX, the user's levels, dial and mode back, nothing keyed after");
    }
    level_min = 0; step_kept = 0; watts = a_step = 1.0f; load_swr = 3.0f;
}

/* sweep-power-4: once a sweep has ended the bottom line says why, never the start's "MENU stops": a refusal by its reason,
 * at the first point, at a later one or at the key-up; a refusal from before the sweep isn't taken for its own */
static void sweep_ends(void)
{
    enum { LOCKED, LOCKED_LATER, KEYUP, HOT, DROPPED, MIC, MENU, WHOLE, NOTHING };
    static const struct { int how; sws_stop_t stop; const char *said; } c[] = {
        { LOCKED,       SWS_STOP_POLICY,  "TX lock is on" },
        { LOCKED_LATER, SWS_STOP_POLICY,  "TX lock is on" },
        { KEYUP,        SWS_STOP_UNKEYED, "TX off: no TX while hopping" },
        { HOT,          SWS_STOP_PROTECT, "TX off: PA too hot" },
        { DROPPED,      SWS_STOP_UNKEYED, "TX dropped: sweep ended" },
        { MIC,          SWS_STOP_PTT,     "Stopped by PTT: sweep ended" },
        { MENU,         SWS_STOP_KEY,     "Sweep stopped" },
        { NOTHING, SWS_STOP_NO_READ, "No meter reading: sweep ended" },   /* sweep-power-6: live, 0 W */
        { WHOLE,        SWS_STOP_DONE,    "Sweep done" },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const int how = c[i].how;
        clean();
        level_min = 29; step_kept = 25; ts.power_level = 0; watts = 1.0f; a_step = 1.4f; load_swr = 1.5f;
        pmr171_txr_last = TXR_CRYPT; pmr171_txr_count++;            /* an older refusal */
        refuse_every = how == LOCKED;
        keyup_why = how == KEYUP ? TXR_HOP : TXR_NONE;
        const char *said = Pmr171SwrSweep_Start(7000000u, 7200000u, how != WHOLE);
        CHECK(!strcmp(said, how != WHOLE ? "Up to 4 W, SWR trip 10: MENU stops" : "About 4 W: MENU stops") && !Pmr171SwrSweep_EndText(), said);
        const sws_t *w = Pmr171SwrSweep_State();
        if (how == NOTHING) watts = 0.0f;
        if (how != LOCKED && how != KEYUP) UNTIL(w->idx == 5, 300u);
        CHECK(!Pmr171SwrSweep_EndText() == !!sws_running(w), "no end while it runs");
        if (how == LOCKED_LATER) refuse_every = true;
        if (how == HOT) latched = TXPR_HIGH_TEMP;
        if (how == DROPPED) {
            CHECK(Pmr171SwrSweep_Scan(), "keyed: no SWR trip at the lowest step");
            ts.tune = RadioManagement_Tune(false);
            CHECK(!Pmr171SwrSweep_Scan(), "the trip is back with the carrier gone, before the sweep's next tick");
        }
        if (how == MIC) mic = true;
        if (how == MENU) (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        unsigned n = 0;
        while (Pmr171SwrSweep_Running() && n++ < 3000u) pass();
        refuse_every = mic = false; keyup_why = TXR_NONE;
        const char *const end = Pmr171SwrSweep_EndText();
        char t[120];
        snprintf(t, sizeof t, "sweep end %u: stop %d, \"%s\"", i, (int)w->stop, end ? end : "(none)");
        CHECK(w->stop == c[i].stop && end && !strcmp(end, c[i].said) && strlen(end) <= 37u, t);
        for (int k = 0; k < 20; k++) pass();
    }
    level_min = 0; step_kept = 0; watts = a_step = 1.0f; load_swr = 3.0f;
}

/* Aram's review of #414: 10 m and 6 m with their row allowed. Neither has a tune step measured yet, so the sweep stays at the
 * lowest there; given one (here 8), it steps up as on any band. The row going off
 * during it is what its end says, not "TX lock is on". A range past the last allowed frequency: the top step is that of
 * the part it runs over, not of the end cut away */
static void sweep_10_6(void)
{
    static const struct { uint32_t lo, hi; } b[] = { { 28000000u, 29700000u }, { 50000000u, 54000000u } };
    for (unsigned i = 0; i < 2u; i++)
        for (int k = 0; k < 4; k++) {
            const int off_row = k & 1, given = k >> 1;
            clean();
            static tun_layout_t lay;
            const tun_layout_t *const real = tn.lay;
            lay = *real;
            if (given) lay.tune[0].step[tun_band(b[i].lo)] = 8;
            tn.lay = &lay;
            level_min = 29; step_kept = 25; ts.power_level = 0; load_swr = 1.5f; top_level = 29;
            watts = 0.01f; a_step = 1.8f;
            const uint8_t top = Pmr171Tuner_SweepStep(b[i].lo, b[i].hi);
            const char *said = Pmr171SwrSweep_Start(b[i].lo, b[i].hi, false);
            CHECK(top == (given ? 8u : 1u) && Pmr171SwrSweep_Running()
                  && !strcmp(said, given ? "About step 8: MENU stops" : "Sweeping, lowest power: MENU stops"), said);
            const sws_t *w = Pmr171SwrSweep_State();
            UNTIL(w->idx == 5, 3000u);
            if (off_row) spur_row = 0;
            unsigned n = 0;
            while (Pmr171SwrSweep_Running() && n++ < 3000u) pass();
            const char *const end = Pmr171SwrSweep_EndText();
            char t[120];
            snprintf(t, sizeof t, "%s, row %s: stop %d, \"%s\", step %u of %u", i ? "6 m" : "10 m", off_row ? "off in it" : "on",
                     (int)w->stop, end ? end : "(none)", PMR171_POWER_STEPS - top_level, top);
            CHECK(w->stop == (off_row ? SWS_STOP_POLICY : SWS_STOP_DONE) && end
                  && !strcmp(end, off_row ? "TX off: stray signals, 10/6/2 m" : "Sweep done"), t);
            CHECK((given ? PMR171_POWER_STEPS - top_level > 1u && PMR171_POWER_STEPS - top_level <= top : top_level == 29u) && ups == 1u && (off_row || (w->best_swr == 150u) == !!given), t);
            spur_row = 1;
            tn.lay = real;
        }
    clean();
    level_min = 29; step_kept = 25; ts.power_level = 0;
    CHECK(Pmr171Tuner_SweepStep(7000000u, 10150000u) == 1u, "30 m has no tune step: the whole range would hold step 1");
    refuse_over = 7200000u;
    const char *said = Pmr171SwrSweep_Start(7000000u, 10150000u, false);
    CHECK(!strcmp(said, "About 4 W: MENU stops"), said);
    refuse_over = 0;
    level_min = 0; step_kept = 0; watts = a_step = 1.0f; load_swr = 3.0f;
}

/* the power-off in the middle of a sweep, a step or more up: the user's levels, dial and mode are what's saved */
static void sweep_power_off(void)
{
    clean();
    level_min = 29; step_kept = 25; ts.power_level = 0; watts = 0.01f; a_step = 1.4f; load_swr = 1.5f;
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    UNTIL(Pmr171SwrSweep_Step() == 6, 300u);
    CHECK(ts.tune && ts.tune_power_level == PMR171_POWER_STEPS - 6u, "keyed at step 6");
    Pmr171SwrSweep_PowerOff();
    CHECK(!Pmr171SwrSweep_Running() && !ts.tune && ts.txrx_mode == TRX_MODE_RX && ts.tune_power_level == 7 && ts.power_level == 0
          && df.tune_new == rx_dial && ts.dmod_mode == DEMOD_USB, "power-off: unkeyed, Tune power, power, dial and mode the user's");
    level_min = 0; step_kept = 0; watts = a_step = 1.0f; load_swr = 3.0f;
}

/* sweep-power-2 (review P2-6): no sweep starts over a tune, at any moment of it: the tune goes on, and the Tune power
 * setting is the user's after it */
static void sweep_over_tune(void)
{
    for (int w = ASKED; w <= AUTO_KEYED; w++) {
        char t[120];
        clean(); start(w);
        const char *said = Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        snprintf(t, sizeof t, "a sweep over %s: \"%s\"", when_name[w], said);
        CHECK(!Pmr171SwrSweep_Running() && !strcmp(said, "A tune is running: TUNE stops it"), t);
        mic = false;
        unsigned n = 0;
        UNTIL(ts.tune, 3000u);
        while (carrier_now() && n++ < 60000u) pass();
        for (int i = 0; i < 20; i++) pass();
        snprintf(t, sizeof t, "%s went on to its end (%u passes), Tune power %u after it", when_name[w], n, (unsigned)ts.tune_power_level);
        CHECK(!carrier_now() && end_res_now(NULL, NULL) != TUN_RES_STOP && ts.tune_power_level == 7 && ts.dmod_mode == DEMOD_USB, t);
    }
    clean();
    CHECK(strcmp(Pmr171SwrSweep_Start(7000000u, 7200000u, false), "A tune is running: TUNE stops it") && Pmr171SwrSweep_Running(), "none runs: the sweep starts");
}

/* sweep-power-2 (review P1-1): TUNE, or a sweep, asked for in the very pass that ended the carrier before it isn't lost;
 * a PTT off after that ends the new one */
static void pressed_again(void)
{
    static const int from[4] = { KEYED, BETWEEN, SWEEP_KEYED, TUNE };
    for (int f = 0; f < 4; f++) for (int how = 0; how < 3; how++) for (int again = 0; again < 2; again++) {
        static const char *const name[3] = { "TUNE", "a sweep", "a link's Tune" };
        char t[140];
        clean(); start(from[f]);
        off(BY_APP);
        unsigned n = 0;
        while (carrier_now() && n++ < 5u) pass();
        CHECK(!carrier_now(), "ended");
        ups = 0;
        if (how == 1) (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        else if (how == 2) CHECK(Pmr171Tuner_LinkStart(0) == 0, "a link's Tune is taken");
        else (void)Pmr171Tuner_Key(1);
        CHECK(carrier_now(), "asked for");
        if (again) off(BY_APP);
        for (int i = 0; i < 400 && !ups; i++) pass();
        snprintf(t, sizeof t, "%s in the pass that ended %s%s: %u key-ups", name[how], when_name[from[f]], again ? ", then PTT off" : "", ups);
        CHECK((ups != 0) == !again, t);
    }
    /* TUNE, a PTT off, TUNE, all before the tuner's tick: the stop still stands */
    clean(); start(ASKED);
    off(BY_APP); (void)Pmr171Tuner_Key(1);
    for (int i = 0; i < 300; i++) pass();
    CHECK(ups == 0 && !carrier_now(), "TUNE while a stop is at work: nothing keyed");
    /* the press before that pass is a second stop, no start */
    clean(); start(KEYED); ups = 0;
    off(BY_APP); (void)Pmr171Tuner_Key(1);
    for (int i = 0; i < 300; i++) pass();
    CHECK(ups == 0 && !carrier_now(), "TUNE before the tune has ended: a stop");
}

/* sweep-fix-3: the built-in tuner's relays are at the bypass while a sweep is keyed, never moved in TX, and back where they
 * were after every end; the match, its slot, the memory and the setting are as before. coils: where the pulses put them */
static uint32_t match_pat;
static void match_in(void)
{
    clean();
    level_min = 29; step_kept = 25; ts.power_level = 0; ts.tune_power_level = 7; watts = 1.0f; a_step = 1.4f; load_swr = 1.5f;
    (void)Pmr171Tuner_ClearMemory(-1);
    (void)tun_mem_store(&tn, 7100000u, 1, 0x15, 0x2A, 120u);
    pmr171_tuner_on = 1; recall_req = 1;
    for (int i = 0; i < 80; i++) pass();
    match_pat = tn.relays;
    CHECK(tn.state == TUN_MATCHED && Pmr171Tuner_Icon() == TUN_ICON_MATCHED && coils == match_pat && match_pat != tn.lay->bypass
          && __builtin_popcount(match_pat ^ tn.lay->bypass) >= 6, "a match in line, some relays from the bypass");
    pulses_keyed = 0; gate_on = true; keyups = ups = 0;
}
static void as_before(const char *what, bool matched)
{
    char t[120];
    uint8_t st = 0, b, e; uint16_t w, r;
    for (int i = 0; i < 80; i++) pass();
    (void)Pmr171Tuner_State(&st, &b, &w, &r, &e);
    snprintf(t, sizeof t, "%s: relays %05x, want %05x, state %u, icon %d, %u pulses in TX", what, (unsigned)coils,
             (unsigned)(matched ? match_pat : tn.lay->bypass), tn.state, Pmr171Tuner_Icon(), pulses_keyed);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171SwrSweep_Running() && pulses_keyed == 0u && rly_quiet() && swp == SWP_IN, t);
    CHECK(coils == (matched ? match_pat : tn.lay->bypass) && (tn.state == TUN_MATCHED) == matched && st == tn.state
          && (Pmr171Tuner_Icon() == TUN_ICON_MATCHED) == matched && !!Pmr171Tuner_TrimApplies(1) == matched, t);
}
static void sweep_tuner(void)
{
    enum { DONE, MENU, MIC, HOT, SUPPLY, DROPPED, LOCKED, LONG, LIVE_SWR, OFF, OFF_EARLY, MENU_EARLY, MIC_EARLY, LOCKED_EARLY, REFUSED, N };
    static const char *const name[N] = { "done", "MENU", "PTT", "a hot PA", "low supply", "TX dropped", "TX lock", "6 s", "the live sweep's trip",
        "power-off", "power-off, relays moving", "MENU, relays moving", "PTT, relays moving", "TX lock from the start", "a refused key-up" };
    static const sws_stop_t stop[N] = { SWS_STOP_DONE, SWS_STOP_KEY, SWS_STOP_PTT, SWS_STOP_PROTECT, SWS_STOP_PROTECT, SWS_STOP_UNKEYED,
        SWS_STOP_POLICY, SWS_STOP_LONG, SWS_STOP_SWR, SWS_STOP_KEY, SWS_STOP_KEY, SWS_STOP_KEY, SWS_STOP_PTT, SWS_STOP_POLICY, SWS_STOP_UNKEYED };
    const sws_t *const w = Pmr171SwrSweep_State();
    for (int how = 0; how < N; how++) {
        const bool early = how >= OFF_EARLY;
        match_in();
        if (how == LIVE_SWR) watts = 0.2f;
        refuse_every = how == LOCKED_EARLY;
        keyup_why = how == REFUSED ? TXR_HOP : TXR_NONE;
        const int8_t slot = tn.slot;
        static tun_match_t mem[TUN_MEM_N];
        memcpy(mem, tn.mem, sizeof mem);
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, how == LIVE_SWR);
        if (early && how < LOCKED_EARLY) {
            for (int i = 0; i < 6; i++) pass();
            CHECK(Pmr171SwrSweep_Running() && ups == 0 && coils != match_pat && coils != tn.lay->bypass, "half way out: unkeyed");
            CHECK(Pmr171Tuner_Icon() == TUN_ICON_ON && !strcmp(Pmr171Tuner_StatusText(), "Out for the SWR sweep"), "shown as not matched");
            CHECK(Pmr171Tuner_KeyGate() == PMR171_TUNER_WAIT, "another key-up waits for the relays");
        } else if (!early) {
            UNTIL(ts.tune, 200u);
            CHECK(coils == tn.lay->bypass && up_quiet && ups == 1, "keyed: the tuner out of line, its relays settled");
            uint8_t st = 0, b, e; uint16_t x, r;
            CHECK(Pmr171Tuner_State(&st, &b, &x, &r, &e) && st == TUN_BYPASSED && !Pmr171Tuner_TrimApplies(1)
                  && Pmr171Tuner_Icon() == TUN_ICON_KEYED, "keyed: told as bypassed, the meter without the match's trim");
            UNTIL(w->idx == 5, 600u);
            if (how == LONG) ((sws_t *)w)->cfg.pass_ms = 1u;
        }
        if (how == MENU || how == MENU_EARLY) (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        if (how == MIC || how == MIC_EARLY) mic = true;
        if (how == HOT) latched = TXPR_HIGH_TEMP;
        if (how == SUPPLY) latched = TXPR_LOW_VOLTAGE;
        if (how == LOCKED) refuse_every = true;
        if (how == DROPPED) ts.tune = RadioManagement_Tune(false);
        if (how == LIVE_SWR) load_swr = 99.0f;
        if (how == OFF || how == OFF_EARLY) {
            Pmr171Tuner_PowerOff();
            CHECK(ts.txrx_mode == TRX_MODE_RX && pmr171_tuner_on == 1 && !memcmp(mem, tn.mem, sizeof mem), "power-off: unkeyed, the tuner's setting and matches as they were");
            CHECK(Pmr171Tuner_KeyGate() == PMR171_TUNER_WAIT, "the sweep over, its relays still out: a key-up waits for the match");
        }
        unsigned n = 0;
        while (Pmr171SwrSweep_Running() && n++ < 3000u) {
            CHECK(!ts.tune || coils == tn.lay->bypass, "at the bypass for as long as it is keyed");
            pass();
        }
        refuse_every = false; keyup_why = TXR_NONE;
        CHECK(w->stop == stop[how], sws_stop_text(w->stop));
        for (int i = 0; i < 5; i++) pass();
        mic = false;
        as_before(name[how], true);
        CHECK(tn.slot == slot && pmr171_tuner_on == 1 && !memcmp(mem, tn.mem, sizeof mem) && ups == (early ? 0u : 1u), "the match, its slot and the memory as before");
    }
    /* the sweep's wait stands from its start, before the tuner's tick has run; no relay moves under a TX that came up half way */
    match_in(); (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    CHECK(coils == match_pat && rly_quiet() && Pmr171Tuner_SweepWait(), "the match still in line: the key-up waits");
    for (int i = 0; i < 6; i++) pass();
    mic = true; ts.txrx_mode = TRX_MODE_TX;
    { const uint32_t was = coils;
      for (int i = 0; i < 30; i++) pass();
      CHECK(coils == was && was != match_pat && was != tn.lay->bypass && pulses_keyed == 0u && w->stop == SWS_STOP_PTT, "a TX half way out: no relay moves in it"); }
    mic = false; ts.txrx_mode = TRX_MODE_RX;
    as_before("a TX half way out", true);
    /* the tuner off or with no match: nothing moves, nothing waits */
    match_in(); (void)Pmr171Tuner_Key(0); for (int i = 0; i < 80; i++) pass();
    { const uint32_t p = rly.pulses;
      (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
      for (int i = 0; i < 3; i++) pass();
      CHECK(ts.tune, "the tuner off: keyed at once");
      UNTIL(!Pmr171SwrSweep_Running(), 3000u);
      as_before("the tuner off", false);
      CHECK(rly.pulses == p, "the tuner off: no relay moves"); }
    /* started again at once, the relays still on their way back: the match is still what goes back */
    match_in(); (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    UNTIL(ts.tune, 200u);
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    UNTIL(!Pmr171SwrSweep_Running(), 5u);
    for (int i = 0; i < 6; i++) pass();
    CHECK(coils != match_pat && coils != tn.lay->bypass, "half way back");
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    UNTIL(ts.tune, 200u);
    CHECK(coils == tn.lay->bypass, "the second sweep: out of line again");
    UNTIL(!Pmr171SwrSweep_Running(), 3000u);
    as_before("two sweeps in a row", true);
    /* turned off, or its match cleared, during the sweep: that is what holds after it */
    for (int k = 0; k < 2; k++) {
        match_in(); (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        if (!k) UNTIL(w->idx == 5, 600u);
        if (k) CHECK(Pmr171Tuner_ClearMemory(-1), "cleared before the key-up"); else (void)Pmr171Tuner_Key(0);
        UNTIL(!Pmr171SwrSweep_Running(), 3000u);
        as_before(k ? "its match cleared in the sweep" : "turned off in the sweep", false);
    }
    /* and with a second sweep started in the very pass the first one ended */
    for (int k = 0; k < 2; k++) {
        match_in(); (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        for (int i = 0; i < 6; i++) pass();
        if (k) CHECK(Pmr171Tuner_ClearMemory(-1), "cleared"); else (void)Pmr171Tuner_Key(0);
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        UNTIL(!Pmr171SwrSweep_Running(), 5u);
        (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        CHECK(Pmr171SwrSweep_Running(), "the second one runs");
        UNTIL(!Pmr171SwrSweep_Running(), 3000u);
        as_before(k ? "its match cleared, two sweeps" : "turned off, two sweeps", false);
    }
    /* auto tune: a transmission through the bypass of a sweep it ended starts no tune; the next one, the match in, does */
    match_in();
    pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
    for (int i = 0; i < 5; i++) pass();
    (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
    UNTIL(!Pmr171Tuner_SweepWait() && swp == SWP_OUT, 200u);
    load_swr = 5.0f; tn.auto_band = TUN_NO_BAND; mic = true; ts.txrx_mode = TRX_MODE_TX;
    for (int i = 0; i < 40; i++) pass();
    CHECK(!Pmr171SwrSweep_Running() && w->stop == SWS_STOP_PTT && swp == SWP_OUT && !auto_pend && !Pmr171Tuner_Busy(), "no auto tune from a sweep's bypass");
    mic = false; ts.txrx_mode = TRX_MODE_RX;
    as_before("another transmission", true);
    tn.auto_band = TUN_NO_BAND; mic = true; ts.txrx_mode = TRX_MODE_TX;
    UNTIL(auto_pend, 40u);
    ts.txrx_mode = TRX_MODE_RX; mic = false; auto_pend = 0;
    /* a relay that won't move: on the way back, the tuner is told as out, and stays so over a band change; on the way out, no sweep
     * through what is left of the match */
    for (int k = 0; k < 3; k++) {
        match_in(); (void)Pmr171SwrSweep_Start(7000000u, 7200000u, false);
        if (k < 2) { UNTIL(ts.tune, 200u); UNTIL(!Pmr171SwrSweep_Running(), 3000u); }
        else pass();
        pulse_fail = k ? 1000u : TUN_RLY_TRIES;
        int n = 0;
        for (; n < 300 && (k == 2 ? Pmr171SwrSweep_Running() : 1); n++) pass();
        CHECK(k < 2 || n < 100, "relays given up: refused by the key-up check at once, not after the longest wait");
        for (int i = 0; i < 60; i++) pass();
        char t[96];
        snprintf(t, sizeof t, "a failed relay, %d: icon %d, %s", k, Pmr171Tuner_Icon(), Pmr171Tuner_StatusText());
        CHECK(!Pmr171SwrSweep_Running() && Pmr171Tuner_Icon() == TUN_ICON_ON && tn.state == TUN_BYPASSED && swp == SWP_IN && !Pmr171Tuner_TrimApplies(1), t);
        CHECK(!strcmp(Pmr171Tuner_StatusText(), k ? "Relay fault: off" : "Relay fault: bypass") && ups == (k < 2 ? 1u : 0u) && pulses_keyed == 0u, t);
        CHECK(k || coils == tn.lay->bypass, "at the bypass");
        df.tune_new = 14200000u; for (int i = 0; i < 5; i++) pass();
        df.tune_new = 7100000u; for (int i = 0; i < 5; i++) pass();
        CHECK(tn.state == TUN_BYPASSED && Pmr171Tuner_Icon() == TUN_ICON_ON, "back on the band: still not told as matched");
        pulse_fail = 0; rly.failed = TUN_RLY_OK; rly.tries = 0; rly_failed_said = TUN_RLY_OK; rly_forget();
    }
    gate_on = false;
    clean();
    level_min = 0; step_kept = 0; watts = a_step = 1.0f; load_swr = 3.0f;
}

static int sw_key = -1;                  /* link-stops: the port whose KEY a screen has now, -1 a hand */
int Pmr171UiKeys_KeyLink(void) { return sw_key >= 0; }
int Pmr171Oproto_KeyPort(void) { return sw_key >= 0 ? sw_key : 0; }   /* the last KEY's port stands after it */
#include "sweeplink.h"   /* sweep-app: message SWEEP */
int main(void)
{
    stops();
    pressed_again();
    sweep_power();
    sweep_swr();
    sweep_ends();
    sweep_10_6();
    sweep_over_tune();
    sweep_power_off();
    sweep_tuner();
    sweep_link();
    routine();
    mid_tick();
    printf("PTT off over a carrier: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
