/* SPDX-License-Identifier: GPL-3.0-or-later
 * The operator's PTT pressed at every moment of a send's own key-up (fix-363-2, review-363-2 H1), for each sender's own
 * test: the real PTT handler (HandlePttOnOff, cut out of radio_management.c) and the real pmr171_pttstop_glue.c round
 * the test's real sender, with a key-up that takes KY_KEYUP_MS and a press that lands on any millisecond of it.
 *
 * Included last, after the test's stubs, `static int fails, checks`, now_ms and the sender's glue. The test defines
 * before it KY_FT8, KY_APRS, KY_OLIVIA, KY_CWTEXT, KY_KEYER, KY_ACALL or KY_SSTV for the senders it has; the rest are
 * silent. While ky_on is set the test's RadioManagement_Request_TxOff must do what the radio's does: clear ts.ptt_req,
 * set ts.tx_stop_req. */
#include <stdbool.h>
#include "../pttpin/pttpin.c"
#include "pmr171_pttstop_glue.h"
#ifndef __disable_irq
#define __get_PRIMASK() 0u
#define __disable_irq() ((void)0)
#define __set_PRIMASK(x) ((void)(x))
#endif
#define KY_KEYUP_MS 16
#ifndef KY_MOMENT
#define KY_MOMENT(i) ((void)0)
#endif
_Bool ky_taken(void);
static bool ky_line, ky_cat, ky_took, ky_armed, ky_down;
static int ky_when, ky_n, ky_ups, ky_mode, ky_psk, ky_after;      /* ky_mode: 1 RTTY, 2 PSK, else 0; ky_after: moments in TX before the press */
static uint32_t ky_t, ky_post, ky_10, ky_skip;            /* ky_skip: more ms a pass while in RX with nothing asked, for a slow sender */
static void (*ky_tick)(void);                               /* the sender: its main loop tick and its audio block */
enum { KY_PSK_OFF, KY_PSK_ON, KY_PSK_POST };

#define KY_CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL pttkey: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- what the two files below see ---- */
#ifndef KY_FT8
#define Pmr171Ft8_Sending() 0
#define Pmr171Js8_Sending() 0
#define Pmr171Ft8_Holding() false
#endif
#ifndef KY_APRS
#define Pmr171Aprs_Sending() 0
#define Pmr171Aprs_Holding() 0
#endif
#ifndef KY_HELL
#define Pmr171Hell_Sending() 0
#define Pmr171Hell_PttStop() ((void)0)
#endif
#ifndef KY_OLIVIA
#define Pmr171Olivia_Sending() 0
#define Pmr171Olivia_PttStop() ((void)0)
#endif
#ifndef KY_CWTEXT
#define Pmr171CwText_Sending() 0
#define Pmr171CwText_PttStop() ((void)0)
#endif
#ifndef KY_KEYER
#define Pmr171Keyer_Sending() 0
#define Pmr171Keyer_Holding() 0
#define Pmr171Keyer_PttPress() ((void)0)
#endif
#ifndef KY_ACALL
#define Pmr171Acall_Sending() 0
#define Pmr171Acall_PttStop() ((void)0)
#endif
#ifndef KY_SSTV
#define Pmr171Sstv_Sending() 0
#define Pmr171Sstv_Armed() 0
#define Pmr171Ft8_TxHz(a, b) ((void)(a), (void)(b))     /* window-guard: where the sends lie */
#define Pmr171Js8_TxHz(a, b) ((void)(a), (void)(b))
#define Pmr171Olivia_TxHz(a, b) ((void)(a), (void)(b))
#ifndef KY_HELL
#define Pmr171Hell_TxHz(a, b) ((void)(a), (void)(b))
#endif
#define Pmr171Sstv_PttStop() ((void)0)
#endif
#ifndef KY_CARRIER                                         /* TUNE is ts.tune; the tuner's tune and the SWR sweep */
#define Pmr171Tuner_Busy() 0
#define Pmr171SwrSweep_Running() 0
#endif
static bool ky_tune(bool on);
#define RadioManagement_Tune(on) ky_tune(on)
#define CatDriver_CatPttActive() ky_cat
#define Pmr171Oproto_PttActive() 0
#define Pmr171PttPin_Raw(line) ky_line
#define PTTPIN_LINE_PTT 0
#define PTTPIN_LINE_DAH 1
#define PTTPIN_LINE_DIT 2
#define Pmr171PttPin_Held(line) ((line) == PTTPIN_LINE_PTT && ky_line && !ky_taken())
#define Pmr171Bt_PttActive() false
#define Pmr171PttStop_TuneKeyUp ky_tune_keyup
#define Pmr171PttStop_Program ky_program
#define Pmr171PttStop_Carrier ky_carrier
#define Pmr171PttStop_ProgramWaits ky_program_waits
#define Pmr171PttStop_ProgramOff ky_program_off
#define Pmr171PttStop_ProgramStops ky_program_stops
#define Pmr171Tuner_Asked() 0
#define Pmr171Tuner_CwHeld() false
#define Pmr171SwrSweep_CwHeld() false
#define Pmr171TxRefuse_Note(x) ((void)0)
#define CatDriver_DropPtt() ((void)(ky_cat = false))
#define RadioManagement_Request_TxOnCat() ((void)(ts.ptt_req = true, ky_tx_by = 2))
#define RadioManagement_Request_TxOnLine() ((void)(ts.ptt_req = true, line_tx = true, ky_tx_by = TXSW_BY_LINE))
#define RadioManagement_Request_TxOnPaddle() ((void)(ts.ptt_req = true, ky_tx_by = TXSW_BY_PADDLE))
#define Board_DitLinePressed() false
static int ky_tx_by;
#define Pmr171PttStop_Press ky_press
#define Pmr171PttStop_Taken ky_taken
#define Pmr171PttStop_Drops ky_drops
#define Pmr171PttStop_Note  ky_note
#define Pmr171PttStop_Tick  ky_stop_tick
#define taken ky_m_taken
#define up_ms ky_m_up_ms
#define sent_ms ky_m_sent_ms
#define sent ky_m_sent
#define off_ms ky_m_off_ms
#define tail ky_m_tail
#define held ky_m_held
#define down_ms ky_m_down_ms
#define sending ky_m_sending
#define carrier ky_m_carrier
#define link_tx ky_m_link_tx
#define PMR171_CAT 1
#define PMR171_BOARD 1
bool RadioManagement_KeyboardHolds();   /* KY_HANDLER's: a USB keyboard's TAB holds TX */
#define Pmr171WsprTx_Stop() ((void)0)   /* its own test: test_pttstop_glue.c */
#include KY_STOP
#undef Pmr171WsprTx_Stop
#undef taken
#undef up_ms
#undef sent_ms
#undef sent
#undef off_ms
#undef tail
#undef held
#undef down_ms
#undef sending
#undef carrier
#undef link_tx

/* the press lands here, or not yet; then a millisecond goes by */
static void ky_edge(void);
static void ky_at(void)
{
    if (ts.ptt_req || ts.txrx_mode == TRX_MODE_TX) ky_armed = true;
    if (ky_armed && !ky_down) {
        if (ky_n++ == ky_when) { ky_down = true; ky_t = now_ms; ky_edge(); }
        else if (ts.txrx_mode == TRX_MODE_TX) ky_after++;
    }
    now_ms++;
}
static void ky_switch(int m, bool tune)
{
    (void)tune;
    if (m == TRX_MODE_TX && ts.txrx_mode != TRX_MODE_TX) {
        for (int i = 0; i < KY_KEYUP_MS; i++) { KY_MOMENT(i); ky_at(); }      /* the codec, the strobe, the frequency: before the carrier */
        ky_ups++;
    }
    ts.txrx_mode = (uint8_t)m;
    ky_psk = m == TRX_MODE_TX ? KY_PSK_ON : KY_PSK_OFF;
}
static __attribute__((unused)) bool ky_tune(bool on) { ky_switch(on ? TRX_MODE_TX : TRX_MODE_RX, true); return on; }
static int ky_psk_get(void) { return ky_psk; }
static void ky_psk_set(int s) { ky_psk = s; ky_post = now_ms; }

#define tx_by ky_tx_by
#define TXSW_BY_LINE 1
#define TXSW_BY_PADDLE 3
#define CwGen_TxOff() ((void)0)
/* fix-368-4: what holds TX in RTTY and PSK: here a text that goes out until it is stopped. test_pttover has the real keyer and queue */
typedef enum { CWGEN_OVER_NONE, CWGEN_OVER_RUNS, CWGEN_OVER_ENDS, CWGEN_OVER_SWITCH } cwgen_over_t;
#define CwGen_Over(at) ((void)(at))
#define CwGen_TypedBusy() true
#define CwGen_TypedNext(asked) ((void)(asked), false)
#define Rtty_Modulator_Sending() false
#define TXSW_BY_OTHER 0
#define PSK_MOD_PREAMBLE KY_PSK_ON
#define PSK_MOD_OFF KY_PSK_OFF
typedef int psk_modulator_t;
#define CwGen_KeysKept() false                             /* #373's kept CW keys: test_cwkeep and test_cwstop have them */
#define CwGen_KeptMoved() false
#define CwGen_DropKept() ((void)0)
static volatile bool line_tx;                              /* as RadioManagement_Request_TxOn and TxOnLine keep it */
#define RadioManagement_SwitchTxRx ky_switch
#define RadioManagement_IsTxDisabled() false
#define Pmr171ChanUi_KeyUpWait() false
#define Pmr171Tuner_KeyWaiting() false
#define Pmr171Vox_Holding() false
#define Board_PttDahLinePressed() (ky_line && !ky_taken())
#define is_demod_rtty() (ky_mode == 1)
#define is_demod_psk() (ky_mode == 2)
#define Psk_Modulator_GetState() ky_psk_get()
#define Psk_Modulator_SetState(s) ky_psk_set(s)
#define PSK_MOD_ACTIVE KY_PSK_ON
#define PSK_MOD_POSTAMBLE KY_PSK_POST
#define PSK_MOD_INACTIVE KY_PSK_POST
#define RadioManagement_HandlePttOnOff ky_handler
#define Pmr171PttPin_Look() ((void)0)                       /* page-roll's stop for an erase: test_stopkeys, test_pttstop_glue */
#define RadioManagement_TxStale() false
#ifndef RadioManagement_Request_TxOn
#define RadioManagement_Request_TxOn() ((void)(ts.ptt_req = true))
#define KY_OWN_TXON
#endif
#pragma push_macro("USE_FREEDV")   /* no mode here is FreeDV: its last words are test_fdvtail's */
#undef USE_FREEDV
#include KY_HANDLER
#pragma pop_macro("USE_FREEDV")
#undef RadioManagement_TxStale
#ifdef KY_OWN_TXON
#undef RadioManagement_Request_TxOn
#endif

/* the wired PTT's falling edge, as pmr171_pttpin_glue.c takes it */
static void ky_edge(void)
{
    ky_line = true;
    ky_took = ky_press();
    if (!ky_took) { line_tx = true; ts.ptt_req = true; ky_tx_by = TXSW_BY_LINE; }
}
/* one pass of the main loop (ui_driver.c's order), three moments a press can land on beside those of the key-up */
static void ky_pass(void)
{
    if (ts.txrx_mode == TRX_MODE_RX && !ts.ptt_req && (!ky_down || now_ms - ky_t > 200u)) now_ms += ky_skip;
    if (ts.tx_stop_req || ts.ptt_req) ky_handler();
    ky_at();
    if (ky_tick) ky_tick();
    ky_at();
    ky_stop_tick(now_ms);
    if (now_ms - ky_10 >= 10u) { ky_10 = now_ms; ky_handler(); }
    if (ky_psk == KY_PSK_POST && now_ms - ky_post >= 1000u) { ts.ptt_req = false; ts.tx_stop_req = true; ky_psk = KY_PSK_OFF; }
    ky_at();
}
static void ky_run(uint32_t ms) { for (const uint32_t t = now_ms; now_ms - t < ms;) ky_pass(); }
static void ky_clean(void (*tick)(void))
{
    ky_line = ky_cat = ky_armed = ky_down = false;
    ky_when = -1;
    ky_tick = tick;
    ky_run(300);
}

/* start() begins a send; the press comes at the first moment after its TX request, then the next, through the key-up and
 * 30 moments into TX, held 1.5 s or let go within a pass or two */
static __attribute__((unused)) void ky_steps(const char *what, bool (*start)(void), void (*tick)(void))
{
    int late = 0, on = 0, again = 0, left = 0, missed = 0, steps = 0;
    uint32_t worst = 0;
    ky_on = 1;
    ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = ts.tx_stop_req = false;
    for (int tap = 0; tap < 2; tap++)
        for (int when = 0, past = 0; past < 30; when++, steps++) {
            ky_clean(tick);
            ky_when = when;
            ky_n = ky_after = 0;
            ky_armed = false;
            if (ts.txrx_mode != TRX_MODE_RX || ky_taken() || !start()) { KY_CHECK(0, "%s: no start at step %d", what, when); return; }
            for (const uint32_t t = now_ms; !ky_down && now_ms - t < 40000u;) ky_pass();
            if (!ky_down) { KY_CHECK(0, "%s: no key-up at step %d", what, when); return; }
            past = ky_after;
            missed += !ky_took;
            uint32_t off = 0;
            for (int n = 0; now_ms - ky_t < 100u; n++) {
                if (tap && n == 1) ky_line = false;
                ky_pass();
                if (ts.txrx_mode == TRX_MODE_TX) off = now_ms - ky_t;
            }
            if (off > worst) worst = off;
            late += ts.txrx_mode == TRX_MODE_TX;
            const int ups = ky_ups;
            ky_run(1500);
            on += ts.txrx_mode == TRX_MODE_TX;
            ky_line = false;
            ky_run(3000);
            on += ts.txrx_mode == TRX_MODE_TX;
            again += ky_ups != ups;
            left += ky_taken() || ky_m_sending();
            if (ts.txrx_mode == TRX_MODE_TX) { ts.ptt_req = false; ts.tx_stop_req = true; ky_run(50); }
        }
    ky_clean(tick);
    ts.ptt_req = ts.tx_stop_req = false;
    ky_on = 0;
    KY_CHECK(steps > 2 * KY_KEYUP_MS, "%s: %d steps", what, steps);
    KY_CHECK(!missed, "%s: the press not taken as a stop at %d of %d moments", what, missed, steps);
    KY_CHECK(!late && !on, "%s: TX still on 100 ms after the press at %d of %d moments, later at %d", what, late, steps, on);
    KY_CHECK(!again, "%s: keyed again after the stop at %d of %d moments", what, again, steps);
    KY_CHECK(!left, "%s: a send or the press left over at %d of %d moments", what, left, steps);
    printf("  %s: a press at %d moments, TX off within %u ms\n", what, steps, (unsigned)worst);
}
