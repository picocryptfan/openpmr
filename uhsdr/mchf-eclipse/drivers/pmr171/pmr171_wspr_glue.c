/* PMR-171: WSPR receive (firmware/wspr), id 523's mode 7 (USB, the dial 1500 Hz below the
 * band's WSPR frequency). pmr171_ft8_glue.c opens it on the mode arena, so FT8, FT4 and JS8
 * wait while it holds it, and feeds it the tap's audio with UTC from fx_clock. The decode
 * runs a slice a main-loop pass (wspr_rx_step: the tables, a pass's peaks, or a candidate),
 * so the audio interrupt and the screen keep going; each slice is timed with the DWT cycle
 * counter into pmr171_wspr_time, read over SWD by its symbol. */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#ifndef PMR171_RX_ONLY   /* the sender's, UHSDR's own first: <stdbool.h> would change their bool */
#include "radio_management.h"
#include "audio_driver.h"
#include "txrefuse.h"
#include "pmr171_txrefuse_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txpolicy_glue.h"
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz);   /* pmr171_txcarrier_glue.c: 80 where the band sends the microphone's sound alone */
#include "pmr171_meters_glue.h"
#include "pmr171_eepromcal_glue.h"
#endif
#include "arena.h"
#include "wspr.h"
#include "pmr171_wspr_glue.h"
#ifndef PMR171_RX_ONLY
#include "wspr_tx.h"
#include "sbflip.h"
#include "uikeys.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_js8_glue.h"
#include "pmr171_keys_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_crypt_clear.h"
#include "pmr171_wsprtx_glue.h"
#include "pmr171_oproto_glue.h"
#endif

#define WSPR_HITS 32u

volatile struct pmr171_wspr_time pmr171_wspr_time __attribute__((used));
static struct wspr_rx W;
static bool w_open, dec_on;
static uint32_t w_rate, w_div, w_acc_n;
static float w_acc;
static struct wspr_hit work[WSPR_HITS], shown[WSPR_HITS];
static int shown_n;
static uint32_t shown_gen, dec_t0, dec_end, slice_cyc;
static uint64_t dec_cyc;
static float heard[WSPR_MAX_CAND + WSPR_HITS];
static uint8_t heard_n;

bool Pmr171Wspr_Open(struct arena *a, uint32_t rate)
{
    if (w_open || rate < WSPR_FS || rate % WSPR_FS) return false;
    if (wspr_rx_open(&W, a) != WSPR_OK) return false;
    w_open = true;
    w_rate = rate;
    w_div = rate / WSPR_FS;
    w_acc = 0.0f;
    w_acc_n = 0;
    dec_on = false;
    shown_n = 0;
    heard_n = 0;
    pmr171_wspr_time.magic = PMR171_WSPR_MAGIC;
    pmr171_wspr_time.bytes = (uint32_t)wspr_rx_bytes();
    return true;
}

void Pmr171Wspr_Close(void)
{
    if (w_open) wspr_rx_close(&W);
    w_open = false;
    dec_on = false;
}

bool Pmr171Wspr_IsOpen(void) { return w_open; }

/* 12 kHz audio to the receiver. The window full, the decode has until half a second into the next slot, before
 * its stations start: counted from the audio's UTC, as sending over the window's end fills it late */
static void feed12(const float *x, uint32_t n, int64_t utc_ms)
{
    if (wspr_rx_feed(&W, x, n, utc_ms) != WSPR_EV_FULL) return;
    const int64_t late = utc_ms + n / (WSPR_FS / 1000u) - W.win_ms - WSPR_WIN_MS, left = WSPR_SLOT_MS - WSPR_WIN_MS + 500;
    dec_end = HAL_GetTick() + (uint32_t)(late <= 0 ? left : late < left ? left - late : 0);
}

/* to 12 kHz by averaging w_div samples (the band's 1.4-1.6 kHz is far below the fold) */
void Pmr171Wspr_Feed(const float *x, uint32_t n, int64_t utc_ms)
{
    if (!w_open) return;
    if (w_div == 1u) { feed12(x, n, utc_ms); return; }
    static float b[256];
    uint32_t m = 0, first = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (w_acc_n == 0u && m == 0u) first = i;
        w_acc += x[i];
        if (++w_acc_n < w_div) continue;
        b[m++] = w_acc / (float)w_div;
        w_acc = 0.0f;
        w_acc_n = 0;
        if (m == sizeof b / sizeof b[0] || i + 1u == n) {
            feed12(b, m, utc_ms + (int64_t)first * 1000 / (int64_t)w_rate);
            m = 0;
        }
    }
    if (m) feed12(b, m, utc_ms + (int64_t)first * 1000 / (int64_t)w_rate);
}

static uint32_t cyc_to(uint64_t c, uint32_t per_s) { return (uint32_t)(c * per_s / (SystemCoreClock ? SystemCoreClock : 1u)); }

void Pmr171Wspr_Run(bool tx)
{
    if (!w_open || tx || W.state != WSPR_RX_FULL) return;
    if (!dec_on) { dec_on = true; dec_t0 = HAL_GetTick(); dec_cyc = 0; slice_cyc = 0; }
    /* out of time: the list ends with what is read, so a slow decode never costs the next slot */
    if ((int32_t)(HAL_GetTick() - dec_end) > 0) W.spent = W.slices;
    const uint32_t c0 = DWT->CYCCNT;
    const int r = wspr_rx_step(&W, work, (int)WSPR_HITS);
    const uint32_t dc = DWT->CYCCNT - c0;
    dec_cyc += dc;
    if (dc > slice_cyc) slice_cyc = dc;
    if (r < 0) return;
    volatile struct pmr171_wspr_time *t = &pmr171_wspr_time;
    t->last_ms = cyc_to(dec_cyc, 1000u);
    if (t->last_ms > t->worst_ms) t->worst_ms = t->last_ms;
    t->wall_ms = HAL_GetTick() - dec_t0;
    if (t->wall_ms > t->wall_worst_ms) t->wall_worst_ms = t->wall_ms;
    t->slice_us = cyc_to(slice_cyc, 1000000u);
    if (t->slice_us > t->slice_worst_us) t->slice_worst_us = t->slice_us;
    t->hits = (uint32_t)r;
    t->cand = W.cand;
    t->slots++;
    memcpy(shown, work, (size_t)r * sizeof shown[0]);
    shown_n = r;
    heard_n = 0;
    for (unsigned i = 0; i < W.npk; i++) heard[heard_n++] = W.pk[i];
    for (int i = 0; i < r; i++) heard[heard_n++] = work[i].hz;   /* a weak one under a strong one, read in a later pass */
    shown_gen++;
    dec_on = false;
}

const struct wspr_hit *Pmr171Wspr_Decodes(int *n, uint32_t *gen)
{
    *gen = shown_gen;
    *n = w_open ? shown_n : 0;
    return *n ? shown : NULL;
}

unsigned Pmr171Wspr_Heard(const float **hz) { *hz = heard; return w_open ? heard_n : 0u; }

void Pmr171Wspr_Skip(void)
{
    if (w_open && W.state == WSPR_RX_REC) W.state = WSPR_RX_IDLE;   /* the next even minute starts a new one */
}

void Pmr171Wspr_StatusText(char *out, size_t cap)
{
    const uint32_t ms = pmr171_wspr_time.last_ms;
    if (dec_on) snprintf(out, cap, "decoding");
    else if (pmr171_wspr_time.slots) snprintf(out, cap, "decode %lu.%lu s", (unsigned long)(ms / 1000u), (unsigned long)(ms % 1000u / 100u));
    else snprintf(out, cap, "listening");
}

#ifndef PMR171_RX_ONLY
/* Sending WSPR beacons (firmware/wspr/wspr_tx.c): one key-up of 110.6 s, its audio from one second into an
 * even minute, through the same TX request and TX check as an FT8 send, the samples in the FT8 glue's TX audio hook.
 * Only on the WSPR page's mode, USB or LSB, with the clock set by GPS or the app, a call sign and grid,
 * and the tone inside a WSPR window (uikeys.h's dials), at the Power row's own watts, whatever power is set. Any key, PTT, turn of the dial, trip, refusal or another
 * source's TX turns it off for good; so does a restart. A receive-only image has none of it. */
int32_t Pmr171UiKeys_XitHz(void);   /* pmr171_uikeys_glue.c */
int     Pmr171UiKeys_KeyLink(void);
void    Pmr171UiKeys_Note(const char *s);

#define TONE_LO   (WSPR_CENTER_HZ - WSPR_HALF_BW + WSPRT_EDGE_HZ)
#define TONE_HI   (WSPR_CENTER_HZ + WSPR_HALF_BW - WSPRT_EDGE_HZ)
#define MEAS_MS   5000u     /* the power is read from this long into a beacon */
#define MEAS_W    0.3f      /* under this the meter's watts say nothing (meters.h) */
#define HOT_W     0.5f      /* a beacon ends at over 1.5 times its row and this much over it, */
#define HOT_MS    1000u     /* read for this long, */
#define HOT_N     10u       /* in this many new meter results at least (one about every 50 ms), */
#define HOT_LOW   2u        /* each one that isn't over taking this many off: it goes on under two over in three */
#define DUE_S     10        /* an app's beacon is told on the screen this long before it */
#define PAGE_MS   10000u    /* the page not drawn for this long: left */
#define KEY_EVENT_MS 300u   /* after a key's release: its event has come by then */

static const char T_MODE[] = "Needs USB or LSB";

static struct wspr_run RUN;
static struct wspr_syn syn;
static volatile uint8_t tx_audio, tx_done;   /* as the JS8 glue's */
static bool asked;                           /* a key-up's own limit asked for, not keyed yet */
static bool run_lsb, live, once, key_ate;    /* live: on, its end not yet told; once: a "next" was sent */
static uint32_t txr0, trip0, key_ms, air_ms;
static uint32_t dial_hz;                     /* the TX frequency the key-up was asked on */
static uint16_t user_tone, air_hz;
static const uint8_t row_dw[] = { 2, 5, 10, 20, 50 }, row_h[] = { 1, 2, 4, 8, 24 };
static uint8_t row = 2, hrow = 1;            /* 1 W, 2 h */
static uint16_t air_row;                     /* the row this beacon went at */
static bool powered;                         /* the beacon's own power is in force */
static volatile uint8_t stop_asked;          /* a program's stop, to take in the main loop */
static int8_t by_port = -1;                  /* the link whose client started it, by WSPR_CTL or the panel's keys; -1 a hand */
static bool by_page;                         /* started on the page: it ends when that is left */
static uint32_t home;                        /* the WSPR dial of the band it was started on */
static uint32_t on_ms, page_ms;              /* the schedule's start; the page last seen */
static const char *key_no;                   /* why the key-up itself wasn't asked for */
static char ended[64];
static bool told = true;
static struct { float sum; uint32_t n; } meas;
static struct { float sum; uint32_t n, seen, ms; } hot;   /* the readings far over the row, less those that are not */
static struct { float mw; uint32_t mhz; uint16_t row, swr; } was;   /* the last beacon's watts by the meter, and at what row */
static bool over;                            /* they were 25 % over that row or more */

/* the dial a key-up would use, XIT in it (the JS8 glue's tx_dial) */
static uint32_t tx_hz(void)
{
    const uint32_t d = is_splitmode() ? vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode].dial_value : df.tune_new;
    return txp_tx_hz(d, Pmr171UiKeys_XitHz());
}

/* the audio Hz (the receiver's, USB's) that land in the band's WSPR window from this dial, and that window's dial; 0: none do */
static uint32_t window(uint16_t *lo, uint16_t *hi)
{
    const int32_t dial = (int32_t)tx_hz() - (ts.dmod_mode == DEMOD_LSB ? (int32_t)SBF_SPAN_HZ : 0);
    const uint32_t at = uk_wspr_dial((uint32_t)dial);
    const int32_t d = dial - (int32_t)at;
    if (at == 0u || d > 2 * WSPR_HALF_BW || d < -2 * WSPR_HALF_BW) return 0u;
    *lo = (uint16_t)(TONE_LO - (d < 0 ? d : 0));
    *hi = (uint16_t)(TONE_HI - (d > 0 ? d : 0));
    return *lo <= *hi ? at : 0u;
}

static void watts_txt(uint32_t dw, char *t, size_t n)
{
    const unsigned w = dw > 999u ? 999u : (unsigned)dw;
    if (w % 10u) snprintf(t, n, "%u.%u", w / 10u, w % 10u);
    else snprintf(t, n, "%u", w / 10u);
}

/* the message's power: the watts this beacon goes out at (dw: the row, held by the band's most and the protections).
 * Where no reading stands behind them, the last beacon's by the radio's meter at this row and band goes first. by:
 * where it comes from, for the panel. -1: not known */
static int dbm_now(uint16_t dw, char *by, size_t n)
{
    char t[8];
    if (by) by[0] = 0;
    if (!dw) return -1;
    const uint32_t hz = tx_hz();
    if (!Pmr171EepromCal_WattsRead(hz) && was.mw > 0.0f && was.mhz == hz / 1000000u && was.row == row_dw[row]) {
        if (by) snprintf(by, n, "by the meter");
        return wspr_dbm_near(was.mw);
    }
    watts_txt(dw, t, sizeof t);
    if (by) snprintf(by, n, "%sW", t);
    return wspr_dbm_near((float)dw * 100.0f);   /* 0.1 W */
}

static bool mode_ok(void)
{
    return Pmr171Wspr_IsOpen() && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);
}

/* why a beacon can't go now, NULL when it can: the words stay until the next call */
static const char *not_now(struct wspr_bmsg *m)
{
    static char say[64];
    char call[12], grid[5], a[8], b[8];
    uint16_t lo, hi;
    if (!mode_ok()) return T_MODE;
    if (Pmr171Ft8_ClocksPart()) return "GPS and the app's time are 1 s apart";
    if (!Pmr171Ft8_ClockGood()) return "Clock not set: GPS or the app sets it";
    Pmr171Js8_Me(call, grid);
    if (!call[0] || !grid[0]) return "No call sign or grid: see FT8 station";
    if (!window(&lo, &hi) || (user_tone && (user_tone < lo || user_tone > hi))) return "Outside the WSPR windows";
    const uint32_t hz = tx_hz();
    const uint16_t dw = Pmr171EepromCal_SendGives(hz, row_dw[row]);
    memset(m, 0, sizeof *m);
    const int dbm = dbm_now(dw, NULL, 0);
    if (wspr_bmsg_set(m, call, grid, dbm < 0 ? 0 : dbm) != WSPR_OK || !m->n) return "WSPR can't send this call sign or grid";
    if (m->n != 1) return "This call sign needs two messages";   /* they'd take turns, and one alone says little */
    watts_txt(row_dw[row], a, sizeof a);
    if (!dw) {
        snprintf(say, sizeof say, "No power known for %s W on this band", a);
        return say;
    }
    if (over && was.row == row_dw[row] && was.mhz == hz / 1000000u) {
        watts_txt((uint32_t)(was.mw / 100.0f + 0.5f), b, sizeof b);
        snprintf(say, sizeof say, "It read %s W, not %s: change Power", b, a);
        return say;
    }
    const txp_result_t p = Pmr171TxPolicy_Check(hz, ts.dmod_mode);
    if (p != TXP_OK) return txr_text(p == TXP_REFUSED_TX_LOCK ? TXR_TX_LOCK : txr_from_txp(p));
    const uint8_t own_no = Pmr171TxCarrier_OwnNo(hz);   /* vu-open: 80, sideband there is the microphone's alone */
    return own_no ? txr_text((txr_reason_t)own_no) : NULL;
}

static uint16_t pick_tone(uint32_t rnd)
{
    uint16_t lo, hi;
    const float *h;
    if (user_tone) return user_tone;
    const unsigned n = Pmr171Wspr_Heard(&h);
    return window(&lo, &hi) ? wspr_free_tone(h, n, lo, hi, rnd) : 0u;
}

/* why a beacon can't be turned on now, asked again at each key-up; NULL when it can. The duty budget spent is no reason:
 * the beacon waits for a slot it has room for */
static const char *refused(void)
{
    struct wspr_bmsg m;
    const char *no = not_now(&m);
    if (RadioManagement_IsTxDisabled() && Pmr171TxPolicy_Check(tx_hz(), ts.dmod_mode) != TXP_REFUSED_TX_LOCK && !no) return txr_text(TXR_TX_DISABLED);
    if (no) return no;
    if (RadioManagement_IsTxDisabled()) return txr_text(TXR_TX_LOCK);
    if (Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_WSPR)) return "Not with Crypt on";
    const txpr_reason_t held = (txpr_reason_t)Pmr171TxProtect_KeyUpAnswer();
    return held != TXPR_OK && held != TXPR_PA_DUTY ? txr_text(txr_from_txpr(held)) : NULL;
}

void Pmr171WsprTx_Stop(void) { stop_asked = 1; }
static void take_stop(void)
{
    if (!stop_asked) return;
    stop_asked = 0;
    wspr_run_stop(&RUN, WSPRT_S_REMOTE);
}

/* it went off, or a "next" was sent: its words, once */
static void ending(void)
{
    if (!live || RUN.run != WSPRT_IDLE) return;
    live = told = false;
    ended[0] = 0;
    if (once && RUN.stop == WSPRT_S_DONE) { once = false; return; }
    once = false;
    const char *t = NULL, *w = "Beacon off";
    if (pmr171_txpr_trip_count != trip0) t = txr_text(txr_from_txpr((txpr_reason_t)pmr171_txpr_trip_last));
    else if (pmr171_txr_count != txr0) t = txr_text((txr_reason_t)pmr171_txr_last);
    if (t && !t[0]) t = NULL;
    switch (RUN.stop) {
    case WSPRT_S_REFUSED: w = t ? t : key_no ? key_no : "Beacon off: TX refused"; break;
    case WSPRT_S_ENDED:   w = t ? t : "Beacon off: TX dropped"; break;
    case WSPRT_S_PTT:     w = "Beacon off: PTT"; break;
    case WSPRT_S_OTHER:   w = "Beacon off: a key or other TX"; break;
    case WSPRT_S_DIAL:    w = "Beacon off: the dial moved"; break;
    case WSPRT_S_LATE:    w = "Beacon off: missed its slot"; break;
    case WSPRT_S_NOT:     w = key_no ? key_no : "Beacon off"; break;
    case WSPRT_S_REMOTE:  w = "Beacon off: a program stopped it"; break;
    case WSPRT_S_LINK:    w = "Beacon off: its app is gone"; break;
    case WSPRT_S_HOURS:   snprintf(ended, sizeof ended, "Beacon off: its %u h are up", (unsigned)row_h[hrow]); return;
    default: break;
    }
    snprintf(ended, sizeof ended, "%s", w);
}

/* the port whose client pressed the key that starts it, -1 the radio's own keys */
static int key_port(void) { return Pmr171UiKeys_KeyLink() ? Pmr171Oproto_KeyPort() : -1; }

static void on(void)
{
    uint16_t lo, hi;
    if (live) return;
    home = window(&lo, &hi);
    live = told = true;
    ended[0] = 0;
    key_no = NULL;
    on_ms = page_ms = HAL_GetTick();
    txr0 = pmr171_txr_count;
    trip0 = pmr171_txpr_trip_count;
}

static const char *start(int port, bool page, uint8_t every)
{
    take_stop();                             /* one that came before this start */
    ending();
    if (!wspr_every_ok(every)) return "Not a choice";
    if (every && !RUN.every) {
        const char *w = refused();
        if (w) return w;
    }
    /* the seed: the press, to the clock cycle, so two radios turned on together part ways */
    wspr_run_set(&RUN, every, DWT->CYCCNT ^ (uint32_t)Pmr171Ft8_Utc());
    if (every) { on(); by_port = (int8_t)port; by_page = page; }
    return NULL;
}
static const char *start_next(int port, bool page)
{
    take_stop();
    ending();
    if (wspr_run_keyed(&RUN)) return "Sending one now";
    const char *w = refused();
    if (w) return w;
    wspr_run_next(&RUN);
    on();
    by_port = (int8_t)port;
    by_page = page;
    return NULL;
}
const char *Pmr171WsprTx_Every(uint8_t every) { return start(key_port(), true, every); }
const char *Pmr171WsprTx_Next(void) { return start_next(key_port(), true); }
const char *Pmr171WsprTx_LinkStart(int port, uint8_t every, _Bool next)
{
    const char *w = every || !next ? start(port, false, every) : NULL;
    if (!w && next) w = start_next(port, false);
    if (w && RUN.run == WSPRT_IDLE) {        /* nothing on: the state the app gets says why */
        RUN.stop = WSPRT_S_NOT;
        snprintf(ended, sizeof ended, "%s", w);
    }
    return w;
}
void Pmr171WsprTx_LinkGone(int port)
{
    if (RUN.run != WSPRT_IDLE && by_port == port) wspr_run_stop(&RUN, WSPRT_S_LINK);
}
void Pmr171WsprTx_Page(void) { page_ms = HAL_GetTick(); }

static int place(const uint8_t *list, uint32_t v)
{
    for (int i = 0; i < 5; i++) if (list[i] == v) return i;
    return -1;
}
static uint8_t moved(uint8_t i, int d) { return (uint8_t)((int)i + d < 0 ? 0 : (int)i + d > 4 ? 4 : (int)i + d); }
void Pmr171WsprTx_HoursStep(int d) { hrow = moved(hrow, d); }
void Pmr171WsprTx_PowerStep(int d)
{
    const uint8_t r = moved(row, d);
    if (r != row) over = false;              /* another power: the reading was the old one's */
    row = r;
}
const char *Pmr171WsprTx_Rows(uint16_t dw, uint8_t hours, uint16_t tone)
{
    const int p = place(row_dw, dw), h = place(row_h, hours);
    if (p < 0 || h < 0 || (tone && (tone < TONE_LO || tone > TONE_HI))) return "Not a choice";
    Pmr171WsprTx_PowerStep(p - row);
    hrow = (uint8_t)h;
    user_tone = tone;
    return NULL;
}

void Pmr171WsprTx_ToneStep(int d)
{
    int t = user_tone ? (user_tone - TONE_LO) / 5 + 1 : 0;
    t += d;
    const int top = (TONE_HI - TONE_LO) / 5 + 1;
    user_tone = t <= 0 ? 0u : (uint16_t)(TONE_LO + 5 * ((t > top ? top : t) - 1));
}

void Pmr171WsprTx_View(struct pmr171_wsprtx_view *v)
{
    struct wspr_bmsg m;
    const uint32_t now = HAL_GetTick();
    memset(v, 0, sizeof *v);
    Pmr171Js8_Me(v->call, v->grid);
    v->every = RUN.every;
    v->next = RUN.next;
    v->run = RUN.run;
    v->by_link = RUN.run != WSPRT_IDLE && by_port >= 0;
    v->hours = row_h[hrow];
    v->row_dw = row_dw[row];
    v->dw = mode_ok() ? Pmr171EepromCal_SendGives(tx_hz(), row_dw[row]) : 0u;
    v->dbm = (int8_t)dbm_now(v->dw, v->by, sizeof v->by);
    v->last_dw = (uint16_t)(was.mw / 100.0f + 0.5f);
    v->last_swr = was.swr;
    v->tone = user_tone;
    v->air_hz = air_hz;
    v->sent = RUN.sent;
    v->no = wspr_run_keyed(&RUN) ? NULL : not_now(&m);
    v->until_s = wspr_run_until(&RUN, Pmr171Ft8_Utc());
    v->end_s = RUN.run == WSPRT_IDLE ? -1 : now - on_ms >= row_h[hrow] * 3600000u ? 0 : (int32_t)((row_h[hrow] * 3600000u - (now - on_ms) + 999u) / 1000u);
    v->stop = RUN.stop;
    v->ended = ended;
    if (RUN.run == WSPRT_SENDING) {
        const uint32_t gone = now - air_ms;
        v->left_s = gone < WSPRT_AIR_MS ? (int32_t)((WSPRT_AIR_MS - gone + 999u) / 1000u) : 0;
    }
}

_Bool Pmr171WsprTx_Keyed(void) { return wspr_run_keyed(&RUN); }
_Bool Pmr171WsprTx_Unkeys(void) { return RUN.unkey != 0u; }
_Bool Pmr171WsprTx_Sending(void) { return RUN.run != WSPRT_IDLE; }
uint8_t Pmr171WsprTx_Audio(void) { return tx_audio == 2u && tx_done ? 1u : tx_audio; }
uint32_t Pmr171WsprTx_Fill(float *out, uint32_t n)
{
    const uint32_t got = wspr_syn_fill(&syn, out, n);
    if (got < n) tx_done = 1;
    return got;
}

int Pmr171WsprTx_PanelKey(unsigned key, int is_long, int on_screen)
{
    if (key_ate && key != UK_TURN) {            /* the press ended the beacon already: its own event does nothing else */
        if (!is_long) key_ate = false;
        return key != UK_PWR;
    }
    if (!wspr_run_keyed(&RUN) || (key == UK_TURN && !on_screen)) return false;   /* off the page a turn may be a list's: the dial's ends it */
    wspr_run_stop(&RUN, WSPRT_S_OTHER);
    return key != UK_PWR;
}

_Bool Pmr171WsprTx_Ended(const char **why)
{
    ending();
    if (told) return false;
    told = true;
    *why = ended[0] ? ended : NULL;
    return true;
}

/* the forward watts while the tone goes out: the next message's figure; and far over the row for a second, the beacon's end.
 * The meter's own error is no reason: 6 % at most from 1 W up, 0.06 W under it (docs/reports/meter-fit.md) */
static void measure(uint32_t now)
{
    static char say[48];
    char a[8], b[8];
    const uint32_t gone = now - air_ms;             /* before the audio: over WSPRT_AIR_MS too */
    if (RUN.run != WSPRT_SENDING || gone > WSPRT_AIR_MS || Pmr171Meters_VuUncal()) return;
    float w = swrm.fwd_pwr;
    if (!(w >= 0.0f)) return;                       /* no reading */
    if (gone >= MEAS_MS && w < 100.0f) { meas.sum += w; meas.n++; }
    const uint32_t res = pmr171_meter_results;
    if (res == hot.seen) return;
    hot.seen = res;
    if (w <= (float)air_row * 0.15f || w < (float)air_row * 0.1f + HOT_W) {   /* air_row: 0.1 W */
        const uint32_t n = hot.n > HOT_LOW ? hot.n - HOT_LOW : 0u;
        if (n) hot.sum *= (float)n / (float)hot.n;  /* their mean stays */
        hot.n = n;
        return;
    }
    if (w > 99.0f) w = 99.0f;
    if (!hot.n++) { hot.ms = now; hot.sum = 0.0f; }
    hot.sum += w;
    if (hot.n < HOT_N || now - hot.ms < HOT_MS) return;
    meas.sum = hot.sum;                             /* the reading that stands (measured) */
    meas.n = hot.n;
    watts_txt((uint32_t)(hot.sum / (float)hot.n * 10.0f + 0.5f), b, sizeof b);
    watts_txt(air_row, a, sizeof a);
    snprintf(say, sizeof say, "Beacon off: it read %s W, not %s", b, a);
    key_no = say;
    wspr_run_stop(&RUN, WSPRT_S_NOT);
}
static void measured(void)
{
    const float w = meas.n ? meas.sum / (float)meas.n : 0.0f;
    if (w < MEAS_W) return;
    was.mw = w * 1000.0f;
    was.mhz = dial_hz / 1000000u;
    was.row = air_row;
    was.swr = (uint16_t)(Pmr171TxProtect_SwrLast() * 100.0f + 0.5f);
    over = was.mw >= (float)air_row * 125.0f;   /* 0.1 W, and a quarter more */
}

/* why a schedule that waits for its slot ends by itself, WSPRT_S_NONE when it goes on */
static uint8_t wait_ends(uint32_t now)
{
    uint16_t lo, hi;
    const uint32_t at = ts.txrx_mode == TRX_MODE_TX ? 0u : window(&lo, &hi);   /* on the air XIT and split are in the dial */
    if (at != 0u && at != home) return WSPRT_S_DIAL;   /* another band's; outside every window not_now ends it */
    if (now - on_ms >= row_h[hrow] * 3600000u) return WSPRT_S_HOURS;
    if (by_page && now - page_ms >= PAGE_MS) { key_no = "Beacon off: the WSPR page was left"; return WSPRT_S_NOT; }
    return WSPRT_S_NONE;
}

/* an app's beacon is due and its page isn't up: said once before each. PTT is no stop to name: in the wait it transmits */
static void due_note(uint32_t now, int64_t utc, bool can)
{
    static bool said;
    const int32_t s = can && by_port >= 0 ? wspr_run_until(&RUN, utc) : -1;
    if (s < 1 || s > DUE_S) { said = false; return; }
    if (said || now - page_ms < 1000u) return;
    said = true;
    char t[48];                                     /* the seconds left: an app can start one just before its slot */
    snprintf(t, sizeof t, "WSPR beacon in %d s: Send off stops it", (int)s);
    Pmr171UiKeys_Note(t);
}

void Pmr171WsprTx_Tick(uint32_t now, int64_t off)
{
    static struct wspr_bmsg m;
    static const char *no_c;                        /* waiting: asked every 100 ms */
    static bool hold;                               /* and whether a beacon now would be cut down by the duty rule */
    static uint32_t no_ms, erases;
    take_stop();
    if (RUN.run != WSPRT_IDLE && by_port >= 0 && !Pmr171Oproto_InControl(by_port)) wspr_run_stop(&RUN, WSPRT_S_LINK);
    if (RUN.run == WSPRT_WAIT) {
        const uint8_t e = wait_ends(now);
        if (e) wspr_run_stop(&RUN, e);
    } else page_ms = now;                           /* on the air it isn't asked */
    ending();
    const bool keyed = wspr_run_keyed(&RUN), run = RUN.run != WSPRT_IDLE;
    const bool wait = RadioManagement_TxWait(&erases);   /* first: it drops a request from before an erase's end */
    const uint8_t o = Pmr171Ft8_Others();
    if (!run && !tx_audio && !RUN.unkey && !RUN.off_wait) { key_ate = key_ate && (Pmr171Keys_Physical() != 0u || now - key_ms < KEY_EVENT_MS); return; }
    const char *no = NULL;
    if (keyed) no = mode_ok() && (ts.dmod_mode == DEMOD_LSB) == run_lsb ? NULL : T_MODE;   /* on the air: the dial has its own check */
    else if (run) {
        if (now - no_ms >= 100u) {
            no_ms = now;
            no_c = not_now(&m);
            hold = Pmr171TxProtect_KeyUpAnswer() == (int)TXPR_PA_DUTY
                   || Pmr171EepromCal_SendCut(tx_hz(), row_dw[row], Pmr171TxProtect_DutyAhead(tx_hz(), WSPRT_LIMIT_MS));
            due_note(now, (int64_t)now + off, !no_c && !hold);
        }
        no = no_c;
    } else no_ms = now - 100u;
    if (no) key_no = no;
    measure(now);
    const bool on_air = ts.txrx_mode == TRX_MODE_TX;   /* the dial then has XIT and split in it already */
    const struct wspr_run_in in = {
        .utc_ms = (int64_t)now + off, .tx_on = on_air, .pending = ts.ptt_req, .audio_done = tx_done,
        .ptt = Pmr171PttStop_Taken(), .other = (o & 1u) != 0u, .other_tx = (o & 2u) != 0u,
        .dial = keyed && (on_air ? df.tune_new : tx_hz()) != dial_hz, .wait = wait, .hold = hold, .no = no != NULL,
    };
    uint32_t lead = 0;
    switch (wspr_run_tick(&RUN, &in, &lead)) {
    case WSPRT_KEY:
        tx_done = 0;
        tx_audio = 1;                               /* silence, not the PC's audio, while keyed for a beacon */
        run_lsb = ts.dmod_mode == DEMOD_LSB;
        txr0 = pmr171_txr_count;
        trip0 = pmr171_txpr_trip_count;
        key_no = refused();                         /* Crypt, TX lock, the TX range and a trip's hold with it */
        no_c = not_now(&m);
        dial_hz = tx_hz();
        air_row = row_dw[row];
        air_hz = no_c || key_no ? 0u : pick_tone(DWT->CYCCNT);
        /* built here, before the key-up: 162 symbols once, nothing on the air yet */
        if (air_hz && wspr_syn_prepare(&syn, m.data[0], (float)air_hz, AUDIO_SAMPLE_RATE, 0, run_lsb) == 0
            && (powered = Pmr171EepromCal_SendStart(dial_hz, air_row) != 0u)) {   /* its own power, whatever power is set */
            Pmr171Wspr_Skip();                      /* this slot is ours: its half-heard window isn't decoded */
            asked = Pmr171TxProtect_SendLimit(WSPRT_LIMIT_MS) != 0;
            if (asked)                              /* this key-up's own limit, over the user's TX timer; 0: no key-up */
                RadioManagement_Request_TxOn();     /* the TX check again in RadioManagement_SwitchTxRx */
        }
        break;
    case WSPRT_AUDIO:
        syn.lead = AUDIO_SAMPLE_RATE / 1000u * lead;
        asked = false;                              /* keyed: the limit is this key-up's */
        air_ms = now + lead;
        meas.sum = 0.0f;
        meas.n = hot.n = 0;
        hot.seen = pmr171_meter_results;
        __DSB();
        tx_audio = 2;
        break;
    case WSPRT_UNKEY:
        tx_audio = 1;                               /* silence until TX is off */
        if (asked) (void)Pmr171TxProtect_SendLimit(0);   /* dropped before it keyed, by a key too: the ask taken back */
        asked = false;
        measured();                                 /* one stopped part-way too */
        meas.n = 0;
        if (RUN.stop == WSPRT_S_DONE) once = RUN.run == WSPRT_IDLE;
        RadioManagement_Request_TxOff();
        break;
    default:
        break;
    }
    if (wspr_run_audio_free(&RUN, &in)) tx_audio = 0;
    if (powered && !tx_audio) {                     /* off the air, whatever ended it: key-ups are at the power set again */
        powered = false;
        Pmr171EepromCal_SendEnd();
        RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), ts.power_level);
    }
    const bool down = Pmr171Keys_Physical() != 0u;
    if (keyed && RUN.run == WSPRT_IDLE && (RUN.stop == WSPRT_S_OTHER || RUN.stop == WSPRT_S_PTT) && down) key_ate = true;
    if (down) key_ms = now;
    else if (key_ate && now - key_ms >= KEY_EVENT_MS) key_ate = false;
}
#endif
