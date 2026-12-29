/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PTT handler and the PTT's stop together (pttkey.h), where no sender's own test has them: a picture (SSTV's real
 * step) on a held PTT whose contact opens for a moment, the same in plain voice, a stop asked in the key-up by anyone,
 * TUNE, and what the screen says. Each sender's own key-up is stepped in its own test. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include "sstv_send.h"
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW = 2 };
static struct { uint8_t dmod_mode, txrx_mode; bool ptt_req, tx_stop_req, tune, cw_text_entry; } ts;
static uint32_t now_ms = 5000;
static uint32_t HAL_GetTick(void) { return now_ms; }
static int fails, checks, ky_on;
static int stop_at = -1, stop_again;          /* another's stop this far into the next key-up, then a request */
#define KY_MOMENT(i) do { if ((i) == stop_at) { ts.ptt_req = false; ts.tx_stop_req = true; if (stop_again) ts.ptt_req = true; } } while (0)
static uint8_t t_state;                       /* pmr171_dec_glue.c's lines */
static bool t_keyed, t_gone;
static bool Pmr171Sstv_Sending(void) { return t_state == OPROTO_SSTV_SENDING; }
_Bool Pmr171Sstv_Armed(void) { return t_state == OPROTO_SSTV_ARMED || t_state == OPROTO_SSTV_SENDING; }
static void Pmr171Sstv_PttStop(void) { if (t_state == OPROTO_SSTV_SENDING) { t_gone = true; ts.ptt_req = false; ts.tx_stop_req = true; } }
#define KY_SSTV
static uint32_t presses;                      /* Pmr171Ptt_Presses */
static void Pmr171CwText_PttStop(void) { presses++; }
static void Pmr171CwText_CatStop(void) { }   /* cat-cwtext: test_pttstop_glue */
static bool Pmr171CwText_Sending(void) { return false; }
#define KY_CWTEXT
static bool c_tuner, c_sweep;
#define Pmr171Tuner_Busy() c_tuner
#define Pmr171SwrSweep_Running() c_sweep
#define KY_CARRIER
#define RadioManagement_Request_TxOff() ((void)(ts.ptt_req = false, ts.tx_stop_req = true))
#include "pttkey.h"
static uint32_t c_seen;
/* each carrier's own stop: pmr171_uikeys_glue.c's tx_watch, pmr171_tuner_glue.c's and pmr171_swrsweep_glue.c's ticks */
static void carrier_pass(void)
{
    const bool own = c_tuner || c_sweep;
    if (own ? ts.ptt_req || ky_taken() || Board_PttDahLinePressed() : ts.tune && presses != c_seen) {
        if (ts.tune) ts.tune = ky_tune(false);
        c_tuner = c_sweep = false;
        ts.ptt_req = false;
    }
}
static void c_edge(void) { ky_edge(); if (!ky_took) presses++; }
/* the contact at t ms after the press or the letting go: open and closed by turns for b ms, then as it stays */
static bool contact(uint32_t t, uint32_t b, bool down) { return t >= b ? down : (t % 2u == 0u) == down; }
static void c_ms(uint32_t t, uint32_t b, bool down)
{
    now_ms++;
    const bool c = contact(t, b, down);
    if (c && !ky_line) c_edge();
    ky_line = c;
}
static void c_pass(uint32_t pass, uint32_t *t, uint32_t b, bool down)
{
    if (ts.tx_stop_req || ts.ptt_req) ky_handler();
    carrier_pass();
    ky_stop_tick(now_ms);
    ky_handler();
    for (uint32_t i = 0; i < pass; i++) c_ms((*t)++, b, down);
}
static void carriers(void)
{
    static const uint32_t passes[] = { 1, 5, 10, 40 };
    static const char *const what[] = { "TUNE", "the tuner's tune", "the SWR sweep" };
    for (int k = 0; k < 3; k++) for (unsigned p = 0; p < 4; p++) {
        int keyed = 0, on = 0, stuck = 0, n = 0;
        for (uint32_t b = 0; b <= 20; b++) for (uint32_t hold = 0; hold < 3; hold++) for (int gap = 0; gap < (k ? 2 : 1); gap++, n++) {
            ky_clean(0);
            ts.ptt_req = ts.tx_stop_req = false;
            c_tuner = k == 1; c_sweep = k == 2;
            c_seen = presses;
            ts.tune = !gap; ts.txrx_mode = gap ? TRX_MODE_RX : TRX_MODE_TX;     /* gap: between two of its key-ups */
            uint32_t t = 0;
            c_pass(passes[p], &t, 0, false); c_pass(passes[p], &t, 0, false);
            const int ups = ky_ups;
            for (t = 0; t < (const uint32_t[]){ 30, 200, 2000 }[hold];) c_pass(passes[p], &t, b, true);
            for (t = 0; t < 1000;) {
                c_pass(passes[p], &t, b, false);
                if (t > 2 * passes[p]) on += ts.tune || ts.txrx_mode == TRX_MODE_TX || c_tuner || c_sweep;
            }
            keyed += ky_ups != ups;
            stuck += ky_taken();
            c_edge(); for (t = 1; t < 200;) c_pass(passes[p], &t, 0, true);
            stuck += ts.txrx_mode != TRX_MODE_TX;
            for (t = 0; t < 200;) c_pass(passes[p], &t, 0, false);
        }
        KY_CHECK(!keyed && !on && !stuck, "%s, passes of %u ms: of %d stops the press keyed at %d, a carrier left at %d, the next press lost at %d", what[k], (unsigned)passes[p], n, keyed, on, stuck);
    }
}
/* RTTY and PSK: letting go of the PTT ends TX, whatever the keyer does (it isn't here at all) */
static void digi(void)
{
    static const uint32_t hold[] = { 3, 60, 5000 };
    for (int mode = 1; mode < 3; mode++) for (int idle = 0; idle < 2; idle++) for (int h = 0; h < 3; h++) {
        ky_clean(0);
        ky_mode = mode;
        if (idle) { ts.ptt_req = true; ky_tx_by = 0; ky_run(300); }            /* a button's text is out: TX idles */
        ky_edge(); ky_run(hold[h]);
        KY_CHECK(!ky_took && ts.txrx_mode == TRX_MODE_TX, "mode %d: the press keys", mode);
        ky_line = false;
        ky_run(mode == 2 ? 900 : 100);
        KY_CHECK((ts.txrx_mode == TRX_MODE_TX) == (mode == 2), "mode %d, idle %d, held %u ms: TX %d after letting go", mode, idle, (unsigned)hold[h], ts.txrx_mode);
        ky_run(400);
        KY_CHECK(ts.txrx_mode == TRX_MODE_RX, "mode %d, idle %d, held %u ms: TX still on (PSK's end is 1 s)", mode, idle, (unsigned)hold[h]);
        /* the next TX is a text's: the PTT, up, doesn't end it */
        line_tx = pttpin_line_tx(line_tx, ts.txrx_mode == TRX_MODE_TX, ts.ptt_req);
        ts.ptt_req = true; ky_tx_by = 0; ky_run(2000);
        KY_CHECK(ts.txrx_mode == TRX_MODE_TX, "mode %d: a text's own TX goes on", mode);
        /* PTT over CAT's TX, let go: CAT's goes on */
        ky_cat = true; ky_edge(); ky_run(200); ky_line = false; ky_run(500);
        KY_CHECK(ts.txrx_mode == TRX_MODE_TX, "mode %d: CAT's TX goes on", mode);
        ky_cat = false; ts.ptt_req = false; ts.tx_stop_req = true; ky_psk = KY_PSK_OFF; ky_run(50);
        ts.txrx_mode = TRX_MODE_RX; ts.tx_stop_req = false; line_tx = false;
    }
    ky_mode = 0;
}
static void sstv_pass(void)
{
    const bool on = ts.txrx_mode == TRX_MODE_TX;
    if (on && (t_state == OPROTO_SSTV_ARMED || t_state == OPROTO_SSTV_SENDING)) t_keyed = true;
    t_state = sstv_send_step(t_state, t_keyed, false, on, t_gone, 1000);
    if (!on) t_keyed = false;
}
static void fresh(uint8_t state)
{
    ky_clean(sstv_pass);
    ts.tune = false;
    ts.txrx_mode = TRX_MODE_RX;
    t_state = state;
    t_keyed = t_gone = false;
}
int main(void)
{
    ky_on = 1;
    carriers();
    digi();
    /* every mode: a key-up nobody stops goes on, and one stop at any ms of it ends TX, once, with no second key-up */
    static const char *const mname[] = { "voice", "RTTY", "PSK", "CW" };
    for (int m = 0; m < 4; m++) for (int at = -1; at < KY_KEYUP_MS; at++) {
        fresh(OPROTO_SSTV_IDLE);
        ky_mode = m == 3 ? 0 : m;
        ts.dmod_mode = m == 3 ? DEMOD_CW : DEMOD_USB;
        ky_edge();
        stop_at = at; stop_again = 0;
        const int ups = ky_ups;
        ky_run(1500);
        KY_CHECK(ky_ups == ups + 1 && (ts.txrx_mode == TRX_MODE_TX) == (at < 0), "%s, a stop %d ms into the key-up: TX %d, %d key-ups", mname[m], at, ts.txrx_mode, ky_ups - ups);
        stop_at = -1;
        ky_line = false;
        ts.ptt_req = false; ts.tx_stop_req = true; ky_run(1500);
        KY_CHECK(ts.txrx_mode == TRX_MODE_RX, "%s: RX after it", mname[m]);
    }
    ky_mode = 0; ts.dmod_mode = DEMOD_USB;
    /* one flicker of 2 ms, at every ms, in a picture on a held PTT, with slow passes */
    for (uint32_t pass = 40; pass <= 80; pass += 40) for (uint32_t at = 0; at < pass; at++) {
        fresh(OPROTO_SSTV_ARMED);
        ky_edge();
        for (uint32_t t = 0; t < 1200; t++) {
            if (t % pass == 0) { ky_handler(); sstv_pass(); ky_stop_tick(now_ms); }
            now_ms++;
            if (t == 800 + at) ky_line = false;
            if (t == 802 + at) ky_edge();
        }
        KY_CHECK(ts.txrx_mode == TRX_MODE_TX && t_state == OPROTO_SSTV_SENDING, "a flicker at %u ms, passes of %u: the picture ended", (unsigned)at, (unsigned)pass);
        ky_line = false; ky_run(200);
    }
    /* a held PTT opens for ms, twice in a row, at once and after 30 s: under 20 ms it's still held, in a picture and in voice */
    static const uint32_t after[] = { 60, 1000, 30000 };
    for (int pic = 0; pic < 2; pic++) for (unsigned a = 0; a < 3; a++) for (unsigned open = 1; open < 20; open++) {
        fresh(pic ? OPROTO_SSTV_ARMED : OPROTO_SSTV_IDLE);
        ky_edge();
        KY_CHECK(!ky_took, "nothing sent: the PTT keys");
        ky_run(after[a]);
        const int ups = ky_ups;
        for (int twice = 0; twice < 2; twice++) {
            ky_line = false;
            ky_run(open);
            ky_edge();
            KY_CHECK(!ky_took && !ky_taken(), "open %u ms: a stop", open);
            ky_run(40);
        }
        ky_run(500);
        KY_CHECK(ts.txrx_mode == TRX_MODE_TX && ky_ups == ups && (!pic || t_state == OPROTO_SSTV_SENDING), "open %u ms after %u: TX %d, picture %u", open, after[a], ts.txrx_mode, t_state);
        ky_line = false;
        ky_run(100);
        KY_CHECK(ts.txrx_mode == TRX_MODE_RX && !ky_taken(), "let go: RX");
    }
    /* the main loop stuck for 200 ms meanwhile (a flash write): still held */
    fresh(OPROTO_SSTV_ARMED);
    ky_edge();
    ky_run(5000);
    now_ms += 100; ky_line = false; now_ms++; ky_edge(); now_ms += 100;
    ky_run(300);
    KY_CHECK(ts.txrx_mode == TRX_MODE_TX && t_state == OPROTO_SSTV_SENDING, "a slow pass: the picture goes on");
    /* let go and pressed again: the picture ended with its TX, the press is a new one */
    fresh(OPROTO_SSTV_ARMED);
    ky_edge(); ky_run(2000); ky_line = false; ky_run(400); ky_edge(); ky_run(100);
    KY_CHECK(!ky_took && ts.txrx_mode == TRX_MODE_TX && t_state == OPROTO_SSTV_STOPPED, "let go for 400 ms: pressed again, it keys");
    /* a picture on CAT's PTT: the press ends the picture, and TX is CAT's */
    fresh(OPROTO_SSTV_ARMED);
    ky_cat = true; ts.ptt_req = true; ky_run(1000);
    KY_CHECK(t_state == OPROTO_SSTV_SENDING, "CAT's PTT sends it");
    ky_edge(); ky_run(300);
    KY_CHECK(ky_took && t_state == OPROTO_SSTV_STOPPED && ts.txrx_mode == TRX_MODE_TX, "the press ends the picture, CAT holds TX");
    KY_CHECK(ky_note() != NULL, "said while the press is held");
    ky_cat = false; ky_run(100);
    KY_CHECK(ts.txrx_mode == TRX_MODE_RX, "RX once CAT lets go, the press still held");
    ky_run(3000);
    KY_CHECK(ky_note() != NULL && !strcmp(ky_note(), "stopped: let go, then press to talk"), "said as long as it's held");
    ky_line = false; ky_run(100);
    KY_CHECK(ky_note() == NULL, "let go: not said");
    ky_edge(); ky_run(100);
    KY_CHECK(!ky_took && ky_note() == NULL && ts.txrx_mode == TRX_MODE_TX, "pressed again: it talks, and nothing is said");
    /* TUNE after a stop, the PTT let go: the press is over with the send */
    fresh(OPROTO_SSTV_ARMED);
    ky_cat = true; ts.ptt_req = true; ky_run(500); ky_edge(); ky_run(50); ky_cat = false; ky_run(50);
    ts.tune = true; ts.txrx_mode = TRX_MODE_TX; ky_line = false; ky_run(200);
    KY_CHECK(!ky_taken(), "TUNE's carrier doesn't hold the press");
    /* a stop asked by anyone inside a key-up, by the request's end: held until TX is off; a request after it wins */
    for (int at = 0; at < KY_KEYUP_MS; at++) for (int again = 0; again < 2; again++) {
        fresh(OPROTO_SSTV_IDLE);
        ky_mode = 1;                             /* RTTY: nothing but a stop ends TX */
        stop_at = at; stop_again = again;
        line_tx = pttpin_line_tx(line_tx, false, false);   /* as RadioManagement_Request_TxOn */
        ts.ptt_req = true;
        ky_run(200);
        KY_CHECK((ts.txrx_mode == TRX_MODE_TX) == (again == 1), "a stop %d ms into the key-up%s: %s", at, again ? ", then a request" : "", ts.txrx_mode == TRX_MODE_TX ? "TX" : "RX");
        stop_at = -1;
        ts.ptt_req = false; ts.tx_stop_req = true; ky_run(50);
        ky_mode = 0;
    }
    /* one asked before the request is cancelled by it, as before */
    fresh(OPROTO_SSTV_IDLE);
    ky_mode = 1; ts.tx_stop_req = true; ts.ptt_req = true; ky_run(200);
    KY_CHECK(ts.txrx_mode == TRX_MODE_TX, "a stop before the request: cancelled");
    printf("test_pttkey: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
