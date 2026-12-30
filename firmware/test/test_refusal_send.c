/* SPDX-License-Identifier: GPL-3.0-or-later
 * refusal-ends-send: a refused key request ends the send that asked.  UHSDR's CW sender (cw_gen.c) asks
 * for TX again at each character of a CW text or keyer macro, from the audio interrupt, in receive too;
 * an RTTY or PSK text waits in the same buffer for the next key-up.  Before this, a refusal made outside
 * the TX protection (TX lock, the TX range, CW practice, a tuner relay, broadcast FM, a failed switch...)
 * only noted its reason, so the text keyed by itself once the condition cleared.  The refusal glue's
 * Note (every key-up refusal) and the keyed move's unkey now end it.  From the fork's own text: the
 * refusal glue as it is, cw_gen.c's buffer reader and abort, and ChangeFrequency's keyed block, cut out
 * by the Makefile, over stubs.  The main loop's key-up is a model: refused with the row's reason
 * through Pmr171TxRefuse_Note, as every refusal in radio_management.c is, or keyed.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static __attribute__((unused)) uint32_t tap; static __attribute__((unused)) bool tapped;   /* cw_gen.c's */
#include GLUE_SRC

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t HAL_GetTick(void) { return 100000u; }
void Pmr171Oproto_TxRefusedAll(uint8_t txcheck, int listeners) { (void)txcheck; (void)listeners; }

/* UHSDR's state, as much as the cut text reads */
enum { DEMOD_CW = 2 };
static struct { uint32_t tune_new, tune_old; } df;

/* cw_gen.c's sender state and code table, as far as the buffer reader goes: E a dit, T a dah */
#define CW_DIT_L    0x01u
#define CW_DAH_L    0x02u
#define CW_END_PROC 0x10u
enum { CW_HAND = 8 };
static void CwGen_HandClear(void) {}   /* the bug's presses: test_cwkeep */
static struct { uint32_t cw_state, sending_char, port_state, space_timer, space_time, dah_time; } ps;
#define CW_CHAR_CODES 2
static const uint8_t cw_char_chars[CW_CHAR_CODES] = { 'E', 'T' };
static const uint32_t cw_char_codes[CW_CHAR_CODES] = { 2u, 3u };
static uint8_t CwGen_TranslateToUperCase(uint8_t c) { return c; }
static uint32_t CwGen_ReverseCode(uint32_t code) { return code; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t m) { (void)m; }

/* UHSDR's digital TX buffer: one consumer reads it (CW, RTTY or PSK) */
typedef enum { CW = 1, RTTY = 2, BPSK = 4 } digi_buff_consumer_t;
static uint8_t dbuf[64];
static unsigned dhead, dtail;
static digi_buff_consumer_t dreader = CW;
static bool DigiModes_TxBufferRemove(uint8_t *c, digi_buff_consumer_t who)
{
    if (who != dreader || dhead == dtail) return false;
    *c = dbuf[dtail++];
    return true;
}
static __attribute__((unused)) void CwGen_TextGone(void) { }
static void DigiModes_TxBufferReset(void) { dhead = dtail = 0; }
static unsigned queued(void) { return dhead - dtail; }
static void put(const char *s) { while (*s) dbuf[dhead++] = (uint8_t)*s++; }

static int asks, keyups;
static void RadioManagement_Request_TxOn(void) { ts.ptt_req = true; asks++; }
static void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
#include "../pttpin/pttpin.h"
static __attribute__((unused)) volatile uint32_t tx_offs;   /* radio_management.c's count */

static int kept_drops;   /* what a key's over hasn't sent (test_cwkeep) */
static void CwGen_DropKept(void) { kept_drops++; }
#include CW_FRAG

/* the keyed move (RadioManagement_ChangeFrequency's keyed block) and what it calls */
static txp_result_t move_txp = TXP_OK;
static bool move_off_band;
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { (void)hz; (void)m; return move_txp; }
static bool Pmr171TxSwitch_MoveRefused(uint32_t hz) { (void)hz; return move_off_band; }
static bool Pmr171TxCarrier_MoveRefused(uint32_t hz) { (void)hz; return false; }
static bool Pmr171TxCarrier_PathMoved(uint32_t hz) { (void)hz; return false; }   /* #318: test_txmove has the FM path's cases */
static void CatDriver_DropPtt(void) {}
static void Pmr171Oproto_TxRefused(uint8_t code) { (void)code; }
static bool RadioManagement_Tune(bool t) { return t; }
static bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
static void RadioManagement_SwitchTxRx(uint8_t mode, bool tune) { (void)tune; ts.txrx_mode = mode; }
static bool is_splitmode(void) { return false; }
static bool radioManagement_SwitchTxRx_running;
static int (*pmr171_rfpath_would_switch)(uint32_t hz);
static uint32_t RadioManagement_Pmr171SignalHz(uint32_t hz, uint8_t m) { (void)m; return hz; }
static int Pmr171ChanUi_TxOff(void) { return 0; }
static int Pmr171TxCarrier_SpurRefused(uint32_t hz) { (void)hz; return 0; }   /* test_txmove */
static void Pmr171ChanUi_MoveTaken(uint32_t hz, uint8_t taken, uint8_t back) { (void)hz; (void)taken; (void)back; }
static float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t step, uint8_t cap, float f) { (void)hz; (void)step; (void)cap; return f; }
static void Pmr171AmLin_Power(void) {}         /* AM's map (test_ambench) */
static uint8_t pmr171_step_now, pmr171_cap_now;
static bool keyed_move(uint32_t dial_freq, uint8_t txrx_mode)
{
#include MOVE_FRAG
    return false;
}

/* the main loop's key-up (HandlePttOnOff and SwitchTxRx): refused with this reason, or keyed */
static uint8_t refuse;
static void main_pass(void)
{
    if (!ts.ptt_req) return;
    if (refuse != TXR_NONE)
        Pmr171TxRefuse_Note(refuse);
    else if (ts.txrx_mode == TRX_MODE_RX) {
        ts.txrx_mode = TRX_MODE_TX;
        keyups++;
    }
    ts.ptt_req = false;
}

/* the audio interrupt's CW pass, in receive too (audio_driver.c): the next character, its element out */
static void cw_pass(void)
{
    CwGen_CheckDigiBufferState();
    ps.port_state &= ~(CW_DIT_L | CW_DAH_L);
}

static void reset(digi_buff_consumer_t reader, const char *text)
{
    memset(&ts, 0, sizeof ts);
    memset(&ps, 0, sizeof ps);
    ts.dmod_mode = DEMOD_CW;
    ps.space_time = 10;
    ps.dah_time = 3;
    DigiModes_TxBufferReset();
    dreader = reader;
    put(text);
    asks = keyups = 0;
    refuse = TXR_NONE;
    move_txp = TXP_OK;
    move_off_band = false;
    df.tune_old = df.tune_new = 14060000u;
}

int main(void)
{
    /* every reason a key request can be refused with (txrefuse.h): every source on master notes one */
    for (unsigned r = TXR_NONE + 1; r < TXR_COUNT; r++) {
        /* CW text or a keyer macro: the first character asks and is refused */
        reset(CW, "TEETE");
        refuse = (uint8_t)r;
        cw_pass();
        main_pass();
        CHECK(asks == 1 && keyups == 0 && pmr171_txr_last == r, "reason %u: the first character's request not refused", r);
        refuse = TXR_NONE;     /* the condition clears: TX lock off, the range changed, the relays settled */
        for (int i = 0; i < 8; i++) { cw_pass(); main_pass(); }
        CHECK(keyups == 0, "reason %u: the refused CW text keyed by itself once the refusal cleared (%d key-ups)", r, keyups);
        CHECK(queued() == 0 && ps.sending_char == 0, "reason %u: the refused CW text still queued (%u characters)", r, queued());

        /* RTTY or PSK text (a macro, TEXT_SEND): its one request is refused */
        reset(RTTY, "CQ CQ DE");
        refuse = (uint8_t)r;
        RadioManagement_Request_TxOn();
        main_pass();
        refuse = TXR_NONE;
        for (int i = 0; i < 8; i++) main_pass();
        CHECK(keyups == 0, "reason %u: the refused data text keyed by itself", r);
        RadioManagement_Request_TxOn();   /* a later key-up from another source: the modulator sends what is queued */
        main_pass();
        CHECK(keyups == 1 && queued() == 0, "reason %u: the refused data text still queued for a later key-up (%u characters)", r, queued());
    }

    /* the keyed move's unkey (ChangeFrequency): refused by the TX check there, or off the key-up's band */
    for (int off = 0; off < 2; off++) {
        reset(CW, "TEETE");
        cw_pass();
        main_pass();
        CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX, "move %d: the CW text didn't key", off);
        if (off) move_off_band = true; else move_txp = TXP_REFUSED_TX_LOCK;
        CHECK(keyed_move(7100000u, TRX_MODE_TX) && ts.txrx_mode == TRX_MODE_RX, "move %d: the keyed move didn't unkey", off);
        move_txp = TXP_OK;
        move_off_band = false;
        for (int i = 0; i < 8; i++) { cw_pass(); main_pass(); }
        CHECK(keyups == 1, "move %d: the CW text keyed again by itself after the move's unkey (%d key-ups)", off, keyups);
        CHECK(queued() == 0, "move %d: the CW text still queued after the move's unkey (%u characters)", off, queued());
    }

    printf("refusal-send: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
