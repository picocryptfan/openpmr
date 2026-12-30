/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's A-CALL glue (pmr171_acall_glue.c, copied to build/) with the settings table and the
 * link's item walk (apps-join): a slot's text set over the link (SET_TEXT: the item id, mw_row_text, the glue's
 * row set) is what the run sends; the slots' on and text rows sit past row 255 and are reached by their ids. */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "settings.h"
#include "menuwalk.h"
#include "uiapps.h"
#include AGL_SRC

static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
struct stub_ts ts;
struct stub_df df;
uint32_t stub_primask;
void stub_set_primask(uint32_t x) { stub_primask = x; }
uint32_t stub_get_primask(void) { return stub_primask; }
static uint32_t now_ms;
uint32_t HAL_GetTick(void) { return now_ms; }
bool Board_PttDahLinePressed(void) { return false; }
bool Board_DitLinePressed(void) { return false; }
uint32_t Pmr171Ptt_Presses(void) { return 0; }
static int acl_key = -1, in_ctl[2] = { 1, 1 };   /* link-stops: the port whose KEY a screen has now, -1 a hand; the ports in control */
int Pmr171UiKeys_KeyLink(void) { return acl_key >= 0; }
int Pmr171Oproto_KeyPort(void) { return acl_key >= 0 ? acl_key : 1; }   /* the last KEY's port stands after it */
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && in_ctl[port]; }
uint32_t Pmr171Keys_Physical(void) { return 0; }
uint8_t pmr171_decoder;
static bool hell_ok;   /* Hell can be sent as the radio is set */
_Bool Pmr171Hell_ModeOk(void) { return hell_ok; }
static txp_result_t policy = TXP_OK;
static uint32_t policy_hz;   /* the frequency the last check saw (dead-keys: dial plus XIT) */
static int32_t xit_hz;
static uint8_t own_no;   /* vu-open: Pmr171TxCarrier_OwnNo's answer: 80 where a send's sideband isn't let out */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { (void)hz; return own_no; }
txp_result_t Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)m; policy_hz = f; return policy; }
static uint32_t tx_vfo;   /* fix-333-13: split's TX VFO, 0 when off */
uint32_t Pmr171UiKeys_KeyUpHz(void) { return (tx_vfo ? tx_vfo : df.tune_new) + (uint32_t)xit_hz; }
void Pmr171Ft8_StationText(char *out, size_t cap) { snprintf(out, cap, "%s", "VE1XYZ FN84"); }
int Pmr171Gps_Grid(char *out, int chars) { (void)out; (void)chars; return 0; }
int Pmr171Gps_UtcMs(uint32_t *ms) { *ms = 0; return 0; }
volatile uint32_t pmr171_txr_count;
volatile uint8_t pmr171_txr_last;
volatile uint32_t pmr171_txpr_trip_count;
volatile uint8_t pmr171_txpr_trip_last;
static char sent[300];
static int text_st;   /* the text sender in the key-up test: 1 a text to send, 2 TX asked */
static unsigned sends, sent_target, clears;
static int holds, on_air;   /* the sender has our text; its TX has come */
int Pmr171CwText_Send(int port, uint8_t target, uint8_t flags, const uint8_t *text, uint16_t len)
{
    (void)port;
    if (flags == OPROTO_TS_NOW) { memcpy(sent, text, len); sent[len] = 0; sent_target = target; sends++; text_st = 1; holds = 1; on_air = 0; }
    if (flags == OPROTO_TS_CLEAR) { clears++; holds = 0; }          /* the glue's unkey: the sender's queue emptied */
    return 0;
}
void Pmr171CwText_Cancel(void) {}
/* as the real one: from the send until its TX has come and gone, or it was cleared */
int Pmr171CwText_Busy(void)
{
    if (ts.txrx_mode == TRX_MODE_TX) on_air = 1;
    else if (on_air && !ts.ptt_req) on_air = holds = 0;
    return holds;
}
static int drop;   /* the sender's tick saw TX go down under a send */
int Pmr171CwText_TakeDrop(void) { const int d = drop; drop = 0; return d; }

/* acall-trip: a protection trip while keyed, as pmr171_txprotect_glue.c's tick takes it: the trip counted, TX down
 * under the sender (its own tick then notes the drop); only the watt trip notes a refusal (Pmr171TxRefuse_Note) too */
static void trip(txpr_reason_t r)
{
    pmr171_txpr_trip_last = (uint8_t)r;
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;
    drop = 1;
    if (r == TXPR_WATT_HIGH) { pmr171_txr_last = TXR_WATT_HIGH; pmr171_txr_count++; }
}

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* the link's SET_TEXT as pmr171_menu_glue.c runs it, then the uiapps glue's text_set for an A-CALL row */
static int link_text(uint16_t id, const char *t)
{
    struct mw_entry e;
    if (!mw_all_find(ST_M_PMR171, id, &e) || e.row < 0) return MW_ERR_BAD;
    const int r = mw_row_text((unsigned)e.row, false, (unsigned)strlen(t));
    return r ? r : Pmr171Acall_RowSetText((unsigned)e.row, t);
}

int main(void)
{
    struct mw_entry e;
    CHECK(ST_ROWS > 256u && ST_R_ACL_ON1 > 0u && ST_R_ACL_TEXT8 > 255u);
    for (unsigned n = 0; n < 8; n++) {                 /* each slot's rows: found by id, in group 12 (0xD00C) */
        CHECK(mw_all_find(ST_M_PMR171, (uint16_t)(0x4000u + 678u + n), &e) && e.row == (int)(ST_R_ACL_ON1 + 2u * n) && e.parent == 0xD00C);
        CHECK(Pmr171Acall_RowOn((unsigned)e.row) == (int)n && Pmr171Acall_RowSetText((unsigned)e.row, "X") == -1);
        CHECK(mw_all_find(ST_M_PMR171, (uint16_t)(0x4000u + 686u + 16u * n), &e) && e.row == (int)(ST_R_ACL_TEXT1 + 2u * n) && e.parent == 0xD00C);
        CHECK(Pmr171Acall_RowOn((unsigned)e.row) == -1 && st_table[e.row].kind == ST_TEXT && st_table[e.row].hi == 32);
        CHECK(Pmr171Acall_Get(3u + n) == (n < 4u));   /* slots 1-4 on at first */
    }
    CHECK(Pmr171Acall_RowSetText(ST_R_FT8_STATION, "X") == -1 && Pmr171Acall_RowSetText(ST_R_ACL_DELAY, "X") == -1);

    ts.dmod_mode = DEMOD_CW;
    df.tune_new = 7030000u;
    /* slot 3: a text with a field, set over the link, then key 3 */
    CHECK(link_text(0x4000u + 686u + 32u, "CQ DE {CALL} {CALL} K") == 0);
    char buf[40];
    CHECK(Pmr171Acall_RowText(ST_R_ACL_TEXT3, buf, sizeof buf) == 1 && !strcmp(buf, "CQ DE {CALL} {CALL} K"));
    xit_hz = 1500;                                    /* dead-keys: the policy sees dial plus XIT */
    tx_vfo = 7100000u;                                /* fix-333-13 (review-333-5 L2): split: the TX VFO, not the RX dial */
    Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
    CHECK(policy_hz == 7101500u);
    xit_hz = 0; tx_vfo = 0;
    CHECK(sends == 1 && sent_target == 1u && !strcmp(sent, "CQ DE VE1XYZ VE1XYZ K"));
    Pmr171Acall_Ui(UA_ACL_KEY, 0);                     /* any key ends the run */
    CHECK(!Pmr171Acall_Running());

    /* slot 8, past row 255 by the most: 32 characters, off at first; on over its row, then sent as set */
    const char *full = "0123456789ABCDEFGHIJKLMNOPQRSTUV";
    CHECK(link_text(0x4000u + 686u + 112u, full) == 0);
    Pmr171Acall_Ui(UA_ACL_SEND + 7, 0);
    CHECK(sends == 1);                                  /* off: nothing sent */
    Pmr171Acall_Ui(UA_ACL_KEY, 0);
    CHECK(mw_all_find(ST_M_PMR171, 0x4000u + 685u, &e) && e.row == (int)ST_R_ACL_ON8);
    int32_t v = 1;
    CHECK(mw_row_value((unsigned)e.row, true, &v) == 0 && v == 1);   /* not a TX row: its send has every TX check */
    Pmr171Acall_Set(3u + (unsigned)Pmr171Acall_RowOn((unsigned)e.row), v);
    Pmr171Acall_Ui(UA_ACL_SEND + 7, 0);
    CHECK(sends == 2 && !strcmp(sent, full));
    Pmr171Acall_Ui(UA_ACL_KEY, 0);

    /* refused: 33 characters (the link), a character the store can't hold (the glue); the text kept */
    CHECK(link_text(0x4000u + 686u + 112u, "0123456789ABCDEFGHIJKLMNOPQRSTUVW") == MW_ERR_BAD);
    CHECK(link_text(0x4000u + 686u + 112u, "caf\xc3\xa9") == 1);
    CHECK(Pmr171Acall_RowText(ST_R_ACL_TEXT8, buf, sizeof buf) == 1 && !strcmp(buf, full));
    /* the TX policy's refusal still stops the send */
    policy = TXP_REFUSED_HW_BOUND;
    Pmr171Acall_Ui(UA_ACL_SEND + 7, 0);
    CHECK(sends == 2 && !Pmr171Acall_Running());

    {   /* acall-2: a slot's text typed on the keypad (t9, multi-tap), set on the slot's row; cancel; too long refused */
        char b[48];
        const int K = UA_ACL_T9;
        CHECK(Pmr171Acall_Ui(UA_ACL_EDIT, UA_ACL_R_DELAY) == 0);          /* not a slot: no entry */
        CHECK(Pmr171Acall_SetText(4, "OLD") == 0);
        CHECK(Pmr171Acall_Ui(UA_ACL_EDIT, UA_ACL_R_ON1 + 4) == 1);
        Pmr171Acall_Line(7, b, sizeof b);
        CHECK(!strcmp(b, "5> OLD_"));
        for (int i = 0; i < 3; i++) CHECK(Pmr171Acall_Ui(K + UA_T9_DEL, 0) == 1);
        const int keys[] = { 2, 2, 2, 7, 7, 0, 3 };
        for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) { now_ms += 100; CHECK(Pmr171Acall_Ui(K + keys[i], 0) == 1); }
        Pmr171Acall_Line(11, b, sizeof b);
        CHECK(!strncmp(b, "ABC ", 4));
        now_ms += 1500;
        (void)Pmr171Acall_Poll(1);                                         /* multi-tap's letter closes at its timeout */
        CHECK(Pmr171Acall_Ui(UA_ACL_SAVE, 0) == 0);
        Pmr171Acall_Text(4, b, sizeof b);
        CHECK(!strcmp(b, "CQ D"));
        b[0] = 0;
        Pmr171Acall_RowText(ST_R_ACL_TEXT5, b, sizeof b);
        CHECK(!strcmp(b, "CQ D"));                                         /* the slot's row: what SET_TEXT and the web read */
        CHECK(Pmr171Acall_Ui(UA_ACL_EDIT, UA_ACL_R_ON1 + 4) == 1);
        CHECK(Pmr171Acall_Ui(K + 5, 0) == 1 && Pmr171Acall_Ui(UA_ACL_CANCEL, 0) == 0);
        Pmr171Acall_Text(4, b, sizeof b);
        CHECK(!strcmp(b, "CQ D"));                                         /* a hold leaves it as it was */
        CHECK(Pmr171Acall_SetText(4, "ABCDEFGHIJABCDEFGHIJABCDEFGHIJAB") == 0);
        CHECK(Pmr171Acall_Ui(UA_ACL_EDIT, UA_ACL_R_ON1 + 4) == 1);
        Pmr171Acall_Line(11, b, sizeof b);
        CHECK(strstr(b, " 0 left.") != NULL);                              /* apps-fix-2: full at what a slot saves */
        CHECK(Pmr171Acall_Ui(K + 2, 0) == 1);                              /* a 33rd: the key is refused, the entry stays */
        Pmr171Acall_Line(11, b, sizeof b);
        CHECK(!strcmp(b, "32 characters at most"));
        now_ms += 1500;
        (void)Pmr171Acall_Poll(1);
        CHECK(Pmr171Acall_Ui(UA_ACL_SAVE, 0) == 0);                        /* what was typed is what the slot takes */
        Pmr171Acall_Text(4, b, sizeof b);
        CHECK(!strcmp(b, "ABCDEFGHIJABCDEFGHIJABCDEFGHIJAB"));
        (void)Pmr171Acall_Poll(0);                                         /* leaving the screen closes it */
        Pmr171Acall_Line(7, b, sizeof b);
        CHECK(strncmp(b, "5> ", 3) != 0);
    }
    {   /* acall-trip: every trip that can fire while keyed ends the run, TX ends, and the run says which */
        static const txpr_reason_t trips[] = { TXPR_TOT, TXPR_VSWR_HIGH, TXPR_HIGH_TEMP, TXPR_NO_TEMP, TXPR_NO_CLOCK,
                                               TXPR_NO_SWR, TXPR_WATT_HIGH };
        policy = TXP_OK;
        ts.dmod_mode = DEMOD_CW;
        for (unsigned i = 0; i < sizeof trips / sizeof trips[0]; i++) {
            const txpr_reason_t r = trips[i];
            const int f0 = fails;
            const unsigned s0 = sends, c0 = clears;
            ts.txrx_mode = TRX_MODE_RX;
            Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);                         /* slot 3, on at first */
            CHECK(sends == s0 + 1 && Pmr171Acall_Running());
            ts.txrx_mode = TRX_MODE_TX;                                 /* keyed, sending */
            now_ms += 1000;
            (void)Pmr171Acall_Poll(1);
            CHECK(Pmr171Acall_Running());
            trip(r);
            now_ms += 10;
            (void)Pmr171Acall_Poll(1);
            CHECK(!Pmr171Acall_Running());
            CHECK(clears == c0 + 1);                                    /* TX ends: the sender's queue emptied */
            CHECK(run.end == (r == TXPR_TOT ? ACL_E_TXTIMER : ACL_E_TRIP));
            CHECK(note != NULL && !strcmp(note, txr_text(txr_from_txpr(r))));
            if (fails != f0) printf("  trip %d (%s): ended as %d, \"%s\"\n", (int)r, txr_text(txr_from_txpr(r)), run.end, note ? note : "");
        }
        ts.txrx_mode = TRX_MODE_RX;
    }
    {   /* review-154: a refused key-up with no trip (TX lock, the latch refusing a re-key, the TX timer) ends the run by
         * its own reason; a refusal and a trip in the same poll take the trip's reason */
        static const struct { txr_reason_t refused; int trip; txpr_reason_t r; } rows[] = {
            { TXR_TX_LOCK, 0, TXPR_OK }, { TXR_VSWR_HIGH, 0, TXPR_OK }, { TXR_TOT, 0, TXPR_OK },
            { TXR_TX_LOCK, 1, TXPR_VSWR_HIGH }, { TXR_TOT, 1, TXPR_HIGH_TEMP }, { TXR_TX_LOCK, 1, TXPR_TOT },
        };
        policy = TXP_OK;
        ts.dmod_mode = DEMOD_CW;
        for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) {
            const int f0 = fails;
            const unsigned s0 = sends, c0 = clears;
            ts.txrx_mode = TRX_MODE_RX;
            Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
            CHECK(sends == s0 + 1 && Pmr171Acall_Running());
            ts.txrx_mode = TRX_MODE_TX;                                 /* keyed, sending: the refusal is a re-key's */
            now_ms += 1000;
            (void)Pmr171Acall_Poll(1);
            CHECK(Pmr171Acall_Running());
            pmr171_txr_last = (uint8_t)rows[i].refused;                 /* the refusal, as Pmr171TxRefuse_Note keeps it */
            pmr171_txr_count++;
            if (rows[i].trip) trip(rows[i].r);
            const txr_reason_t why = rows[i].trip ? txr_from_txpr(rows[i].r) : rows[i].refused;
            now_ms += 10;
            (void)Pmr171Acall_Poll(1);
            CHECK(!Pmr171Acall_Running());
            CHECK(clears == c0 + 1);
            CHECK(run.end == (why == TXR_TOT ? ACL_E_TXTIMER : ACL_E_TRIP));
            CHECK(note != NULL && !strcmp(note, txr_text(why)));
            if (fails != f0) printf("  refusal row %u (%s): ended as %d, \"%s\"\n", i, txr_text(why), run.end, note ? note : "");
        }
        ts.txrx_mode = TRX_MODE_RX;
    }
    {   /* vu-open: Hell where sideband is the microphone's alone (80): the run ends with those words and no text is handed on, the policy's words
         * first; CW, RTTY and PSK31 don't ask */
        const uint8_t was = ts.dmod_mode;
        for (int m = 0; m < ACL_MODES; m++)
            for (int lock = 0; lock < 2; lock++) {
                const unsigned s0 = sends;
                const bool stops = lock || m == ACL_HELL;
                Pmr171Acall_Set(0, m); Pmr171Acall_Set(1, 3); Pmr171Acall_Set(2, 5);
                hell_ok = m == ACL_HELL;
                ts.dmod_mode = m == ACL_HELL ? DEMOD_USB : m == ACL_CW ? DEMOD_CW : DEMOD_DIGI;
                ts.txrx_mode = TRX_MODE_RX;
                own_no = (uint8_t)TXR_VU_MIC; policy = lock ? TXP_REFUSED_TX_LOCK : TXP_OK;
                Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
                CHECK(sends == s0 + (stops ? 0u : 1u) && Pmr171Acall_Running() == !stops);
                CHECK(!stops || (note != NULL && !strcmp(note, txr_text(lock ? TXR_TX_LOCK : TXR_VU_MIC))));
                own_no = 0; policy = TXP_OK;
                if (!stops) Pmr171Acall_Ui(UA_ACL_KEY, 0);
            }
        ts.dmod_mode = was; hell_ok = false;
        Pmr171Acall_Set(0, 0);
    }
    /* ptt-stops-send: the PTT ends the calls while one is on the air and in the wait between two; none follows */
    CHECK(link_text(0x4000u + 686u + 32u, "CQ DE {CALL} K") == 0);
    Pmr171Acall_Set(1, 3); Pmr171Acall_Set(2, 5);
    for (int st = 0; st < 2; st++) {
        const unsigned s0 = sends;
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; drop = 0;
        CHECK(!Pmr171Acall_Sending());
        Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
        CHECK(sends == s0 + 1 && Pmr171Acall_Sending());
        for (int i = 0; i < 10; i++) { now_ms += 100; ts.txrx_mode = TRX_MODE_TX; (void)Pmr171Acall_Poll(1); }
        if (st == 1) { ts.txrx_mode = TRX_MODE_RX; for (int i = 0; i < 10; i++) { now_ms += 100; (void)Pmr171Acall_Poll(1); } }
        CHECK(Pmr171Acall_Sending() && sends == s0 + 1);
        Pmr171Acall_PttStop();
        ts.txrx_mode = TRX_MODE_RX; drop = st == 0;      /* the text sender let TX go in the same press */
        (void)Pmr171Acall_Poll(1);
        CHECK(!Pmr171Acall_Sending() && run.end == ACL_E_PTT);
        for (int i = 0; i < 300; i++) { now_ms += 100; (void)Pmr171Acall_Poll(1); }
        CHECK(sends == s0 + 1);
    }
    /* aram-407-fw: between two calls nothing of the run's goes out. What the sender has then is an app's: the run ends
     * and that send goes on, whatever ends the run; a run ended during its own call still unkeys it */
    for (int m = 0; m < 3; m++)                             /* CW, RTTY, PSK31 */
        for (int why = 0; why < 6; why++)
            for (int mid = 0; mid < 2; mid++) {
                const unsigned s0 = sends, c0 = clears;
                Pmr171Acall_Set(0, m); Pmr171Acall_Set(1, 3); Pmr171Acall_Set(2, 5);
                ts.dmod_mode = m == 0 ? DEMOD_CW : DEMOD_DIGI;
                df.tune_new = 7030000u;
                ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; drop = 0;
                Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
                CHECK(sends == s0 + 1 && Pmr171Acall_Sending());
                for (int i = 0; i < 10; i++) { now_ms += 100; ts.txrx_mode = TRX_MODE_TX; (void)Pmr171Acall_Poll(1); (void)Pmr171CwText_Busy(); }   /* the sender sees its TX */
                if (!mid) {
                    ts.txrx_mode = TRX_MODE_RX;
                    for (int i = 0; i < 10; i++) { now_ms += 100; (void)Pmr171Acall_Poll(1); }
                    CHECK(run.phase == ACL_P_WAIT && !holds);
                    holds = 1; on_air = 0;                  /* the app's text is queued, and asks for TX */
                }
                if (why == 0) Pmr171Acall_Ui(UA_ACL_KEY, 0);                                    /* a key on the screen */
                else if (why == 1) (void)Pmr171Acall_Poll(0);                                   /* the screen left */
                else if (why == 2) { ts.ptt_req = true; if (mid) Pmr171Acall_PttStop(); (void)Pmr171Acall_Poll(1); }   /* its TX seen */
                else if (why == 3) { df.tune_new = 14030000u; (void)Pmr171Acall_Poll(1); }      /* the band */
                else if (why == 4) { drop = 1; (void)Pmr171Acall_Poll(1); }                     /* an app's Stop, then its send */
                else { pmr171_txr_last = TXR_TX_LOCK; pmr171_txr_count++; (void)Pmr171Acall_Poll(1); }
                CHECK(!Pmr171Acall_Sending());
                CHECK(clears == c0 + (mid ? 1u : 0u) && holds == !mid);
                if (clears != c0 + (mid ? 1u : 0u)) printf("  mode %d, end %d, %s\n", m, why, mid ? "in a call" : "between calls");
                holds = on_air = 0;
                ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; drop = 0;
            }
    Pmr171Acall_Set(0, 0);
    ts.dmod_mode = DEMOD_CW;
    df.tune_new = 7030000u;
    /* link-stops: calls a KEY over port 1 started end with that link, on the air and between two; a hand's go on to their COUNT */
    for (int hand = 0; hand < 2; hand++) for (int e = 0; e < 4; e++) for (int mid = 0; mid < 2; mid++) {
        const unsigned s0 = sends, c0 = clears;
        char line[64];
        Pmr171Acall_Set(1, 3); Pmr171Acall_Set(2, 5);
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; drop = 0; holds = on_air = 0;
        in_ctl[0] = in_ctl[1] = 1;
        acl_key = hand ? -1 : 1;
        Pmr171Acall_Ui(UA_ACL_SEND + 2, 0);
        acl_key = -1;
        CHECK(sends == s0 + 1 && Pmr171Acall_Sending());
        for (int i = 0; i < 10; i++) { now_ms += 100; ts.txrx_mode = TRX_MODE_TX; (void)Pmr171Acall_Poll(1); (void)Pmr171CwText_Busy(); }
        if (!mid) { ts.txrx_mode = TRX_MODE_RX; for (int i = 0; i < 10; i++) { now_ms += 100; (void)Pmr171Acall_Poll(1); } CHECK(run.phase == ACL_P_WAIT); }
        if (e == 0) Pmr171Acall_LinkGone(1);         /* its session ended, a new one in control at once */
        else if (e == 1) in_ctl[1] = 0;              /* its control lost */
        else if (e == 2) Pmr171Acall_LinkGone(0);
        else in_ctl[0] = 0;
        (void)Pmr171Acall_Poll(1);
        const bool ends = !hand && e < 2;
        CHECK(Pmr171Acall_Sending() == !ends && clears == c0 + (ends && mid ? 1u : 0u));
        if (ends) {
            Pmr171Acall_Line(11, line, sizeof line);
            CHECK(run.end == ACL_E_LINK && strcmp(line, "Stopped: its app is gone") == 0);
        }
        ts.txrx_mode = TRX_MODE_RX;
        for (int i = 0; i < 400; i++) { now_ms += 100; holds = 0; (void)Pmr171Acall_Poll(1); }
        CHECK(sends == s0 + (ends ? 1u : 3u) && !Pmr171Acall_Sending());
    }
    in_ctl[0] = 1; in_ctl[1] = 0;
    {   /* its link went before its KEY acted: nothing starts */
        const unsigned s0 = sends;
        char line[64];
        acl_key = 1; Pmr171Acall_Ui(UA_ACL_SEND + 2, 0); acl_key = -1;
        Pmr171Acall_Line(11, line, sizeof line);
        CHECK(sends == s0 && !Pmr171Acall_Sending() && strcmp(line, "Stopped: its app is gone") == 0);
    }
    in_ctl[1] = 1;
    holds = on_air = 0; drop = 0;
    test_key_ups();
    printf("test_acall_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}

/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
/* A-CALL's calls go out through the text sender, whose own key-up test_cwtext_glue steps */
static void acl_off(void) { ts.ptt_req = false; ts.tx_stop_req = true; }
#define KY_CWTEXT
#define KY_ACALL
static bool text_sending(void) { return text_st != 0; }
static void text_stop(void) { if (text_st == 2) acl_off(); text_st = 0; }
#include "pmr171_pttstop_glue.h"
#define Pmr171CwText_Sending text_sending
#define Pmr171CwText_PttStop text_stop
void Pmr171CwText_CatStop(void) { }        /* cat-cwtext: test_pttstop_glue */
#define RadioManagement_Request_TxOff() ((void)(ts.ptt_req = false, ts.tx_stop_req = true))
#include "pttkey.h"
static void acl_pass(void)
{
    if (text_st == 1 && ts.txrx_mode == TRX_MODE_RX) { ts.ptt_req = true; text_st = 2; }
    (void)Pmr171Acall_Poll(1);
}
static bool st_acl(void) { text_st = 0; drop = 0; Pmr171Acall_Ui(UA_ACL_SEND + 2, 0); return Pmr171Acall_Sending() && text_st == 1; }
static void test_key_ups(void) { text_st = 0; ky_steps("A-CALL", st_acl, acl_pass); }
