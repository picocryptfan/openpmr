/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-ptt-refused: a CAT key-up that is refused, whatever the reason, leaves no PTT held: a mic over keyed after it ends
 * when the PTT is let go, or on a stop, and the program is refused again each time it asks and reads TX as off.
 *
 * The code under test is the fork's own text, cut out by the Makefile: glue_set_ptt, CatDriver_CatPttActive and
 * CatDriver_DropPtt (pmr171_cat_glue.c), the FT-817 driver's key-up, its PTT and TX-state replies and the RTS PTT
 * (cat_driver.c), the requests and RadioManagement_HandlePttOnOff (radio_management.c).
 *
 * RadioManagement_SwitchTxRx is a stand-in. Its refusal does only what the TX range's, the protection's, CW practice's
 * and a channel's TX off do there: the reason is noted and TX stays off. It drops no flag and clears no request, so
 * a check here fails when the handler doesn't do it. PR_NEXT: the handler has the PTT stop and the typed overs. */
#define PMR171_BOARD 1
#define PMR171_CAT 1
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pttpin.h"
#include "txrefuse.h"

typedef bool uhsdr_bool;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW = 2 };
enum { TXSW_BY_OTHER, TXSW_BY_LINE, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_PADDLE };
enum { PSK_MOD_OFF, PSK_MOD_ACTIVE, PSK_MOD_POSTAMBLE, PSK_MOD_INACTIVE, PSK_MOD_PREAMBLE };
enum cat_iface { IF_USB, IF_SERIAL };
enum { FT817_PTT_ON = 0x08, FT817_PTT_OFF = 0x88, FT817_READ_TX_STATE = 0xbd, FT817_PTT_STATE = 0xf7 };

static struct { volatile uint8_t txrx_mode; uint8_t dmod_mode, cw_keyer_mode; volatile bool ptt_req, tx_stop_req; bool cw_text_entry, tune; } ts;
static struct { uint32_t tune_new; } df = { 14250000u };
static struct { float fwd_pwr, vswr_dampened; } swrm = { 5.0f, 1.2f };
static struct { enum cat_iface active; } ctx;
static struct { bool cat_ptt_active; } cat_driver;
static bool cat_ptt_active;
static enum cat_iface cat_ptt_iface;
static uint32_t cat_ptt_at, rx_out;
static volatile uint8_t tx_by;

static int fails, checks;
static const char *row = "";
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL pttrefuse:%d [%s] %s\n", __LINE__, row, #c); } } while (0)

/* the radio */
static uint32_t now_ms;
static bool mic, rts, tx_lock, fm_open, cw_held, scan_wait, tuner_wait, waiting;
static uint8_t deny;                    /* the reason the TX check refuses with; 0: it allows */
static int refused_n, keyups, sends_stopped;
static uint8_t noted;
static void (*in_switch)(void);         /* what the main loop's CAT service does inside the switch (Pmr171Cat's mid-pass poll) */
static uint32_t HAL_GetTick(void) { return now_ms; }
static uint32_t __get_IPSR(void) { return 0; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t m) { (void)m; }
static void __disable_irq(void) {}
static void Pmr171TxRefuse_Note(uint8_t r) { noted = r; refused_n++; }
static bool Board_PttDahLinePressed(void) { return mic; }
static bool RadioManagement_IsTxDisabled(void) { return tx_lock; }
static bool RadioManagement_FmRefuse(void)
{
    if (!fm_open)
        return false;
    fm_open = false;                    /* closed by the key-up it refuses */
    Pmr171TxRefuse_Note(TXR_FM_OPEN);
    return true;
}
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return tx_lock ? TXP_REFUSED_TX_LOCK : TXP_OK; }
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return df.tune_new; }   /* fix-333-14: the key-up's frequency, no split here */
static void Pmr171Ptt_Press(void) { sends_stopped++; }
static bool CatDriver_PTTKeyPressed(void) { return rts; }
static const struct { bool dtr; } cdcvcp_ctrllines = { true };   /* the port stays open: a closed one is test_fdvtail's */
static uint8_t limit_4bits(float v) { return v > 15.0f ? 15 : (uint8_t)v; }
static bool is_splitmode(void) { return false; }
static bool is_demod_psk(void) { return false; }
static bool is_demod_rtty(void) { return false; }
static int Psk_Modulator_GetState(void) { return PSK_MOD_OFF; }
static void Psk_Modulator_SetState(int s) { (void)s; }
#define Pmr171Oproto_PttActive() false
#define Pmr171Bt_PttActive() false
#define Pmr171Tuner_CwHeld() cw_held
#define Pmr171SwrSweep_CwHeld() false
#define Pmr171ChanUi_KeyUpWait() scan_wait
#define Pmr171Tuner_KeyWaiting() waiting
#define Pmr171Vox_Holding() false
#define Pmr171Ft8_Holding() false
#define Pmr171Aprs_Holding() false
#define Pmr171Keyer_Holding() 0
/* the handler's further neighbours where it has the PTT stop and the typed overs: none of them at work here */
#ifdef PR_NEXT
typedef int psk_modulator_t;
enum { CWGEN_OVER_NONE, CWGEN_OVER_RUNS, CWGEN_OVER_ENDS, CWGEN_OVER_SWITCH };
enum { CW_KEYER_MODE_STRAIGHT = 2 };
static bool program_waits;              /* a program's PTT over a carrier waits for its end: PTT stop asks for it then */
static volatile bool line_tx;
#define Pmr171PttPin_Look() ((void)0)
#define Pmr171PttStop_ProgramWaits() program_waits
#define Pmr171PttStop_Drops() false
#define Pmr171PttStop_Carrier() false
#define Pmr171PttStop_ProgramOff() ((void)0)   /* no carrier here: test_tuneoff */
#define RadioManagement_TxStale() false
#define Pmr171Bt_MicKeyed() false
#define Pmr171Vox_TxOffCmd() ((void)0)
#define Pmr171Ptt_LinkPress() Pmr171Ptt_Press()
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
#endif

#include PR_RMH
uhsdr_bool CatDriver_CatPttActive(void);
void CatDriver_DropPtt(void);
static void RadioManagement_SwitchTxRx(uint8_t m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_RX) {
        ts.txrx_mode = TRX_MODE_RX;
        return;
    }
    waiting = tuner_wait;
    if (waiting)
        return;                         /* RadioManagement_TunerHoldsKeyUp: not yet, no reason noted */
    if (in_switch)
        in_switch();
    if (deny) {
        Pmr171TxRefuse_Note(deny);
        return;
    }
    keyups++;
    ts.txrx_mode = TRX_MODE_TX;
}
#include PR_RM
#define CatDriver_CatPttActive Ft817Cat_CatPttActive
#define CAT_PTT_RELEASED() RadioManagement_Released(1u)
#include PR_DRV
#undef CatDriver_CatPttActive
#include PR_GLUE

/* the main loop (ui_driver.c): CAT first, the handler at once when something is asked, and every 10 ms */
static void run(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i++) {
        now_ms++;
        rts_poll();
        if (ts.tx_stop_req == true || ts.ptt_req == true)
            RadioManagement_HandlePttOnOff();
        if (now_ms % 10u == 0)
            RadioManagement_HandlePttOnOff();
    }
}
static bool tx(void) { return ts.txrx_mode == TRX_MODE_TX; }

/* a program on each way in */
enum { BY_CAT, BY_FT817, BY_RTS, WAYS };
static const char *const way_name[WAYS] = { "PMR-171 CAT", "FT-817 CAT", "RTS" };
static uint8_t ask(int way, bool on)
{
    uint8_t resp[8] = { 0 };
    if (way == BY_CAT)
        glue_set_ptt(on);
    else if (way == BY_FT817)
        ft817_cmd(on ? FT817_PTT_ON : FT817_PTT_OFF, resp);
    else
        rts = on;
    return resp[0];
}
static bool reads_off(void)              /* the FT-817 replies Hamlib and others read */
{
    uint8_t a[8] = { 9 }, b[8] = { 9 };
    ft817_cmd(FT817_PTT_STATE, a);
    ft817_cmd(FT817_READ_TX_STATE, b);
    return a[0] == 0xFF && b[0] == 0;
}
static void reset(void)
{
    mic = rts = tx_lock = fm_open = cw_held = scan_wait = tuner_wait = waiting = false;
    deny = 0;
    in_switch = NULL;
#ifdef PR_NEXT
    program_waits = false;
#endif
    ts.txrx_mode = TRX_MODE_RX;
    ts.tune = ts.ptt_req = ts.tx_stop_req = false;
    ts.dmod_mode = DEMOD_USB;
    cat_ptt_active = cat_driver.cat_ptt_active = false;
    run(50);
    refused_n = keyups = 0;
    noted = 0;
}
/* the next over from the mic: on while the PTT is down, off within 60 ms of its letting go */
static void mic_over(void)
{
    const int k = keyups;
    mic = true;
    RadioManagement_Request_TxOnLine(); /* the PTT's own interrupt */
    run(500);
    CHECK(tx() && keyups == k + 1);
    mic = false;
    run(60);
    CHECK(!tx());
    run(500);
    CHECK(!tx() && keyups == k + 1);
}
/* and one ended by a stop while the PTT is still down */
static void mic_stop(void)
{
    mic = true;
    RadioManagement_Request_TxOnLine();
    run(300);
    CHECK(tx());
    RadioManagement_Request_TxOff();
    run(20);
    CHECK(!tx());
    mic = false;
    run(100);
}

static int asks_in_switch;
static void ask_in_switch(void) { asks_in_switch++; glue_set_ptt(true); }

int main(void)
{
    for (int way = 0; way < WAYS; way++) {
        row = way_name[way];

        /* refused for every reason there is; then the dial is back in range and the mic talks */
        for (int why = 1; why < TXR_COUNT; why++) {
            reset();
            deny = (uint8_t)why;
            (void)ask(way, true);
            run(30);
            CHECK(!tx() && refused_n == 1 && noted == why);
            CHECK(!CatDriver_CatPttActive() && !ts.ptt_req && reads_off());
            /* it asks again, letting go first or not: refused again each time, and never "already on" */
            for (int n = 2; n < 5; n++) {
                if (way == BY_RTS || (n & 1)) {
                    (void)ask(way, false);
                    run(30);
                }
                CHECK(ask(way, true) == 0x00);
                run(30);
                CHECK(refused_n == n && !tx() && !CatDriver_CatPttActive() && reads_off());
            }
            deny = 0;
            mic_over();
            mic_stop();
        }

        /* the same program, still holding its line or its PTT, keys once it asks and is allowed, and lets go */
        reset();
        deny = 12;
        (void)ask(way, true);
        run(30);
        deny = 0;
        run(500);
        CHECK(!tx());                       /* nothing keys by itself when the reason goes */
        (void)ask(way, false);
        run(30);
        (void)ask(way, true);
        run(2000);
        CHECK(tx() && CatDriver_CatPttActive() && !reads_off() && keyups == 1);
        (void)ask(way, false);
        run(20);
        CHECK(!tx() && !CatDriver_CatPttActive());
        mic_over();

        /* a refused program's own let-go, RTS falling included, during the mic's over: RTS leaves the over alone */
        if (way == BY_RTS) {
            reset();
            deny = 12;
            (void)ask(way, true);
            run(30);
            deny = 0;
            mic = true;
            RadioManagement_Request_TxOnLine();
            run(100);
            (void)ask(way, false);
            run(100);
            CHECK(tx());
            mic = false;
            run(60);
            CHECK(!tx());
        }

        /* the tuner's relays, and a scan's stop, hold a key-up: it still counts as held, keys, and ends */
        for (int s = 0; s < 2; s++) {
            reset();
            if (s) scan_wait = true; else tuner_wait = true;
            (void)ask(way, true);
            run(300);
            CHECK(!tx() && ts.ptt_req && CatDriver_CatPttActive());
            scan_wait = tuner_wait = false;
            run(300);
            CHECK(tx() && CatDriver_CatPttActive());
            (void)ask(way, false);
            run(20);
            CHECK(!tx() && !CatDriver_CatPttActive());
        }

        /* the wait ends without a key-up: something else's TX off took the request */
        reset();
        tuner_wait = true;
        (void)ask(way, true);
        run(50);
        RadioManagement_Request_TxOff();
        run(50);
        tuner_wait = waiting = false;
        CHECK(!tx() && !CatDriver_CatPttActive());
        mic_over();

        /* refused before the switch is asked: broadcast FM open, TX lock put on in between, a tune's CW mode still set */
        reset();
        fm_open = true;
        (void)ask(way, true);
        run(20);
        CHECK(!tx() && noted == TXR_FM_OPEN && !CatDriver_CatPttActive() && reads_off());
        mic_over();
        reset();
        tuner_wait = true;
        (void)ask(way, true);
        run(5);
        tx_lock = true;
        run(20);
        CHECK(!tx() && noted == TXR_TX_LOCK && !CatDriver_CatPttActive() && reads_off());
        tuner_wait = waiting = tx_lock = false;
        mic_over();
        reset();
        cw_held = true;
        (void)ask(way, true);
        run(20);
        CHECK(!tx() && !CatDriver_CatPttActive() && reads_off());
        cw_held = false;
        mic_over();

        /* TX ended by something else (a trip, a move out of range) while the program still holds its PTT */
        reset();
        (void)ask(way, true);
        run(100);
        CHECK(tx());
        RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
        run(20);
        CHECK(!tx() && !CatDriver_CatPttActive());
        mic_over();
#ifdef PR_NEXT
        /* a program's PTT over a tune: it waits for the tune's end, still held, and is asked for then */
        reset();
        cw_held = program_waits = true;
        (void)ask(way, true);
        run(100);
        CHECK(!tx() && CatDriver_CatPttActive());
        cw_held = program_waits = false;
        RadioManagement_Request_TxOnCat();
        run(100);
        CHECK(tx() && CatDriver_CatPttActive());
        (void)ask(way, false);
        run(20);
        CHECK(!tx());
#endif
    }

    /* asked again from inside the switch that refuses: that request goes with it, and so does the flag */
    row = "asked inside the switch";
    reset();
    deny = 12;
    in_switch = ask_in_switch;
    (void)ask(BY_CAT, true);
    run(30);
    in_switch = NULL;
    CHECK(asks_in_switch == 1 && !tx() && !ts.ptt_req && !CatDriver_CatPttActive());
    deny = 0;
    mic_over();

    printf("test_pttrefuse: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
