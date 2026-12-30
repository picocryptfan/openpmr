/* SPDX-License-Identifier: GPL-3.0-or-later
 * unknown-board (test row A9): on a board the image doesn't know, every TX source is refused with the unknown board's
 * reason, in every TX range with TX lock off, nothing on the TX lines moves and receive goes on; the unknown-board test
 * image (-DPMR171_TEST_UNKNOWN_BOARD) does on this unit exactly what the release does on a real unknown board.
 *
 * The code under test is the firmware's own: the board check and the relay start-up built both ways, the TX policy glue
 * (unkboard_policy.c), and, cut out of radio_management.c by the Makefile, the TX requests, the tune and the TX switch
 * over the TX switch glue, in test_txrxswitch.c's harness, which records every pin, DAC, expander, relay code, bias,
 * codec and carrier step. SOURCES is made from the tree: each file that asks for TX, and which request it uses; the
 * Makefile stops when something else switches to TX or sets the request. The PTT handler between the request and the
 * switch is test_pttrefuse's, for any reason. */
#include "unkboard.h"
#include "pttpin.h"
static int RadioManagement_ValidateFrequencyForTX(uint32_t hz);
static txp_result_t policy_keyup(uint32_t hz, uint8_t mode);
#define Pmr171TxPolicy_KeyUp policy_keyup   /* the two files number the modes differently: mapped below */
#include "test_txrxswitch.c"
#undef Pmr171TxPolicy_KeyUp

/* ---- what the requests and the tune need */
enum { CW_KEYER_MODE_STRAIGHT = 2, PA_LEVEL_TUNE_KEEP_CURRENT = 99 };
static volatile bool line_tx, kbd_tx;
static bool RadioManagement_TxStale(void) { return false; }
static uint32_t __get_PRIMASK(void) { return 0; }
static void __set_PRIMASK(uint32_t m) { (void)m; }
static void __disable_irq(void) { }
static bool Pmr171ChanUi_KeyUpWait(void) { return false; }
static void Pmr171TxCarrier_TuneKeyUp(int on) { (void)on; }
static void Pmr171PttStop_TuneKeyUp(int on) { (void)on; }
static const uint8_t mine[] = { DEMOD_USB, DEMOD_CW, DEMOD_FM, DEMOD_DIGI, DEMOD_LSB, DEMOD_AM, DEMOD_SAM };
static uint8_t glue_mode(uint8_t m)
{
    for (int i = 0; i < (int)sizeof mine; i++) if (mine[i] == m) return (uint8_t)unk_mode(i);
    CHECK(false, "a mode the test doesn't map: %u", m);
    return 0xFFu;
}
static txp_result_t policy_keyup(uint32_t hz, uint8_t m) { return Pmr171TxPolicy_KeyUp(hz, glue_mode(m)); }
static int RadioManagement_ValidateFrequencyForTX(uint32_t hz) { return Pmr171TxPolicy_FreqOk(hz, glue_mode(ts.dmod_mode)) ? 0 : OSC_TUNE_IMPOSSIBLE; }
void RadioManagement_Request_TxOn(void);
#include ASK

/* ---- the sources */
static void by_TxOn(void) { RadioManagement_Request_TxOn(); }
static void by_TxOnLine(void) { RadioManagement_Request_TxOnLine(); }
static void by_TxOnCat(void) { (void)RadioManagement_Request_TxOnCat(); }
static void by_TxOnPaddle(void) { RadioManagement_Request_TxOnPaddle(); }
static void by_TxOnVox(void) { RadioManagement_Request_TxOnVox(); }
static void by_TxOnKeyboard(void) { RadioManagement_Request_TxOnKeyboard(); }
#define RadioManagement_Request_TxOn         by_TxOn
#define RadioManagement_Request_TxOnLine     by_TxOnLine
#define RadioManagement_Request_TxOnCat      by_TxOnCat
#define RadioManagement_Request_TxOnPaddle   by_TxOnPaddle
#define RadioManagement_Request_TxOnVox      by_TxOnVox
#define RadioManagement_Request_TxOnKeyboard by_TxOnKeyboard
#define SRC(file, how) { file, how },
static const struct { const char *file; void (*ask)(void); } src[] = {
#include SOURCES
    { "tune", NULL },   /* RadioManagement_Tune: TUNE, the tuner's carrier and the SWR sweep */
};
enum { SRCS = sizeof src / sizeof src[0] };

/* one press of a source, as the main loop takes it; its whole record */
static void press(unsigned i, char *log)
{
    rec[0] = 0;
    exp_n = drops = notes = 0;
    noted = 0;
    ts.ptt_req = false;
    if (src[i].ask) {
        src[i].ask();
        CHECK(ts.ptt_req, "%s: its request is taken, so the TX switch decides", src[i].file);
        if (ts.ptt_req) RadioManagement_SwitchTxRx(TRX_MODE_TX, false);
    } else {
        CHECK(RadioManagement_Tune(true) == (ts.txrx_mode == TRX_MODE_TX), "the tune says whether it keyed");
    }
    snprintf(log, sizeof rec, "%u notes, reason %u, mode %u: %s", (unsigned)notes, noted, ts.txrx_mode, rec);
}
static void release(void)
{
    ts.ptt_req = false;
    RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
}
static bool dead(void) { return hw.pb1 == 0 && hw.pa9 == 0 && hw.dac[1] == 0 && hw.dac[2] == 0 && !hw.guard && !hw.wdg; }

/* every source on the board start-up found, in this TX range, on this frequency and mode: refused, nothing written */
static void refused(const char *board, unsigned i, char *log)
{
    /* the receive frequency set again, as after any refused key-up, and nothing else */
    static const char receive[] = "carrier:rx0 freq:RX carrier:rx1 code ";
    const __typeof__(hw) before = hw;
    press(i, log);
    CHECK(ts.txrx_mode == TRX_MODE_RX && notes == 1 && noted == TXR_BOARD_UNKNOWN, "%s, %s: %s", board, src[i].file, log);
    CHECK(!memcmp(&before, &hw, sizeof hw) && dead(), "%s, %s: a line moved: %s", board, src[i].file, log);
    CHECK(!strcmp(rec, receive), "%s, %s: more than the receive set: %s", board, src[i].file, log);
    CHECK(!ts.audio_dac_muting_flag, "%s, %s: receive audio goes on", board, src[i].file);
}

static bool has(const char *file)
{
    for (unsigned i = 0; i < SRCS; i++) if (!strcmp(src[i].file, file)) return true;
    return false;
}

/* vu-join: the image as shipped, on this unit: every source, in every mode and TX range with TX lock off, over 144-148
 * and 430-450 MHz: refused, 2 m in every mode as its stray signals (76, vu-2m-fix), 70 cm in FM as the drive not confirmed (57), in any other mode as V/UHF's modes (70), and nothing driven:
 * no pin, DAC, expander, relay, bias, codec or carrier write but the receive set again.
 * vu-70fm-open: with bit 1 of PMR171_VU_OPEN, FM from VU70_HZ_CHIP up keys, from every source (what sound a source sends is looked at by the
 * carrier's glue, a stand-in here: test_vu_ways), and goes back to receive with every line dead; all else is refused as it ships */
static unsigned vu_keys;
static unsigned vu_shipped(char *log)
{
    static const struct { uint32_t lo, hi; } band[] = { { 144000000u, 148000000u }, { 430000000u, 450000000u } };
    static const char receive[] = "carrier:rx0 freq:RX carrier:rx1 code ";
    unsigned n = 0;
    for (int range = 0; range < 3; range++) {
        unk_range(range);
        for (unsigned b = 0; b < 2u; b++)
            for (uint32_t f = band[b].lo; f <= band[b].hi; f += 500000u)
                for (unsigned m = 0; m < sizeof mine; m++) {
                    const bool fm = mine[m] == DEMOD_FM;
                    df.tune_new = f;
                    ts.dmod_mode = mine[m];
                    /* at a band's very edge the range can refuse the mode's width first; anywhere else 70 off FM, on 2 m 76 */
                    const txp_result_t off_fm = b == 0u ? TXP_REFUSED_SPUR : TXP_REFUSED_VU_MODE;
                    const txp_result_t pre = Pmr171TxPolicy_Check(f, glue_mode(mine[m]));
                    if (f != band[b].lo && f != band[b].hi)
                        CHECK(pre == (fm ? TXP_OK : off_fm), "%u Hz, mode %u: the pre-check says %d", f, mine[m], pre);
                    for (unsigned i = 0; i < SRCS; i++) {
                        const uint8_t mode_was = ts.dmod_mode;
                        const __typeof__(hw) before = hw;
                        press(i, log);
                        if ((PMR171_VU_OPEN & VU_70_FM) && fm && f >= VU70_HZ_CHIP && pre == TXP_OK) {
                            CHECK(ts.txrx_mode == TRX_MODE_TX && notes == 0 && hw.pa9 == 1 && hw.pb1 == 0, "%u Hz, FM, %s: open, keys: %s", f, src[i].file, log);
                            release();
                            CHECK(ts.txrx_mode == TRX_MODE_RX && dead(), "%u Hz, FM, %s: unkeyed", f, src[i].file);
                            ts.dmod_mode = mode_was;
                            vu_keys++;
                            continue;
                        }
                        const bool none = src[i].ask == NULL && mine[m] == DEMOD_SAM;   /* RadioManagement_Tune asks nothing in SAM */
                        const uint8_t want = pre != TXP_OK && pre != off_fm ? noted
                                             : b == 0u ? TXR_SPUR : fm ? TXR_VU_UNKNOWN : TXR_VU_MODE;
                        CHECK(ts.txrx_mode == TRX_MODE_RX && (none ? notes == 0 : notes == 1 && noted == want && noted != TXR_NONE), "%u Hz, mode %u, %s: %s", f, mine[m], src[i].file, log);
                        CHECK(!memcmp(&before, &hw, sizeof hw) && dead() && !strcmp(rec, none ? "" : receive), "%u Hz, mode %u, %s: something was driven: %s", f, mine[m], src[i].file, log);
                        ts.dmod_mode = mode_was;
                        n++;
                    }
                }
    }
    return n;
}

int main(void)
{
    /* the sources the test row names, each found in the tree */
    static const char *const named[] = {
        "pmr171_pttpin_glue.c" /* PTT and the CW key */, "pmr171_cat_glue.c" /* CAT PTT */, "pmr171_ft817.c",
        "pmr171_oproto_glue.c" /* the link's PTT */, "pmr171_bt_glue.c", "cw_gen.c", "pmr171_keyer_glue.c" /* keyer, beacon */,
        "pmr171_vox_glue.c", "pmr171_aprs_glue.c" /* APRS and its beacon */, "pmr171_ft8_glue.c", "pmr171_js8_glue.c",
        "pmr171_cwtext_glue.c", "pmr171_olivia_glue.c", "tune" };
    for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++) CHECK(has(named[i]), "no source %s", named[i]);

    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) pmr171_txcal.trim[i] = (uint8_t)(90u + i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++) pmr171_txcal.level[i] = (uint8_t)(40u + 3u * i);
    ts.rx_gain[RX_AUDIO_SPKR].value = ts.rx_gain[RX_AUDIO_SPKR].value_old = 12;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;

    /* the forced check, whatever start-up read and whatever was answered */
    CHECK(Pmr171UnknownBoard_TestImage() == 1, "the test image's own answer");
    unsigned known = 0;
    for (unsigned a = 0; a < 5; a++)
        for (unsigned failed = 0; failed < 256; failed++)
            for (unsigned saved = 0; saved < 9; saved++)
                for (unsigned ans = 0; ans < RFP_ASK_CHOICES; ans++) {
                    const rfp_board_inputs_t in = { RFP_OK, (uint8_t)a, (uint8_t)failed, (uint8_t)(saved > 7 ? 0xFFu : saved) };
                    rfp_board_t b = { 6u, 2u };
                    known += (unsigned)forced_rfp_board_identify(&in, &b) + (unsigned)rfp_board_known(&b);
                    b = (rfp_board_t){ 6u, 2u };
                    known += (unsigned)forced_rfp_board_apply(&in, (uint8_t)ans, &b) + (unsigned)rfp_board_known(&b)
                             + (unsigned)forced_rfp_board_mismatch(&in);
                }
    CHECK(known == 0u, "the forced check knew a board %u times", known);

    static const struct { const char *name; int forced; rfp_board_inputs_t in; uint8_t answer; } board[] = {
        { "forced on a PMR-171", 1, { RFP_OK, 2u, 0u, 6u }, RFP_ASK_NONE },
        { "forced, answered PMR-171", 1, { RFP_OK, 2u, 0u, 0u }, RFP_ASK_IS171 },
        { "variant A 1", 0, { RFP_OK, 1u, 0u, 6u }, RFP_ASK_NONE },
        { "variant A 3", 0, { RFP_OK, 3u, 0u, 0xFFu }, RFP_ASK_NONE },
        { "variant not readable", 0, { RFP_IO, 0u, 0u, 6u }, RFP_ASK_NONE },
        { "variant bits 3", 0, { RFP_BAD_VARIANT, 0u, 0u, 6u }, RFP_ASK_NONE },
        { "an expander silent", 0, { RFP_OK, 2u, 0x10u, 6u }, RFP_ASK_NONE },
        { "saved as a Q900", 0, { RFP_OK, 2u, 0u, 0u }, RFP_ASK_NONE },
        { "saved as a TBR-119, receive only", 0, { RFP_OK, 2u, 0u, 3u }, RFP_ASK_RXONLY },
    };
    static const uint32_t hz[] = { 1900000u, 7100000u, 14200000u, 27185000u, 50100000u, 100000000u, 145000000u, 435000000u };
    static char first[sizeof rec + 64], log[sizeof rec + 64];

    /* the control: the release on this unit keys from every source, and the record sees it */
    const rfp_board_inputs_t unit = { RFP_OK, 2u, 0u, 6u };
    CHECK(unk_start(0, &unit, RFP_ASK_NONE), "this unit is known");
    unk_range(1);
    df.tune_new = 14200000u;
    ts.dmod_mode = DEMOD_USB;
    for (unsigned i = 0; i < SRCS; i++) {
        press(i, log);
        CHECK(ts.txrx_mode == TRX_MODE_TX && notes == 0 && hw.pb1 && (hw.dac[1] || hw.dac[2]) && strstr(log, "exp"), "control, %s: %s", src[i].file, log);
        release();
        CHECK(ts.txrx_mode == TRX_MODE_RX && dead(), "control, %s: unkeyed", src[i].file);
    }

    const unsigned vu = vu_shipped(log);

    CHECK((vu_keys != 0u) == ((PMR171_VU_OPEN & VU_70_FM) != 0), "%u presses key on 70 cm", vu_keys);
    unsigned presses = 0;
    for (int range = 0; range < 3; range++)
        for (unsigned f = 0; f < sizeof hz / sizeof hz[0]; f++)
            for (unsigned m = 0; m < 4u; m++)
                for (unsigned i = 0; i < SRCS; i++) {
                    for (unsigned b = 0; b < sizeof board / sizeof board[0]; b++) {
                        CHECK(!unk_start(board[b].forced, &board[b].in, board[b].answer), "%s: known", board[b].name);
                        unk_range(range);
                        df.tune_new = hz[f];
                        ts.dmod_mode = mine[m];
                        /* what the link's PTT, JS8, the keyer, the tuner and the sweep ask before their request */
                        CHECK(Pmr171TxPolicy_Check(hz[f], glue_mode(mine[m])) == TXP_REFUSED_BOARD_UNKNOWN, "%s: the policy", board[b].name);
                        refused(board[b].name, i, log);
                        presses++;
                        /* the forced one first: every real unknown board leaves the same record */
                        if (b == 0u) snprintf(first, sizeof first, "%s", log);
                        else CHECK(!strcmp(first, log), "%s, %s: not as the forced one:\n  %s\n  %s", board[b].name, src[i].file, log, first);
                    }
                }
    unk_receive();
    printf("unknown board: %u sources, %u presses refused; on 2 m and 70 cm as shipped %u refused, nothing driven, %u key; %d checks, %d failed\n", (unsigned)SRCS, presses, vu, vu_keys,
           checks + unk_checks, fails + unk_fails);
    return fails + unk_fails != 0;
}
