/* SPDX-License-Identifier: GPL-3.0-or-later
 * bt-cat-ask: CAT from Bluetooth asks on the radio before it changes, keys, tunes or switches off anything.
 * The bytes go the way they go on the radio: firmware/btmod's split, the glue's hand-over to firmware/cat and
 * its allow (cut from pmr171_bt_glue.c, its poll included, and pmr171_cat_glue.c), then the real dispatcher.
 * KISS and our own link go through pmr171_oproto_glue.c's own port code, its Bluetooth pass and the real
 * kissport.c and oproto.c. Every operation the
 * dispatcher can call is a counter here, so a command that gets a new handler fails until its kind says so. */
#include <stdio.h>
#include <string.h>
#include "btmod.h"
#include "cat_dispatch.h"
#include "kissport.h"
#include "oproto.h"
#include "rtsrule.h"
#include "txprotect.h"   /* txpr_tot_s: the TX timer in the poll */

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the radio: what a frame changed (hits), and the last of each kind ---- */
static int hits, offs, keyed, tuning, region = 2, replies;
static uint32_t freq_a;
static uint8_t reply_cmd;
static void o_freq(uint32_t a, uint32_t b) { (void)b; freq_a = a; hits++; }
static void o_mode(uint8_t a, uint8_t b) { (void)a; (void)b; hits++; }
static void o_ptt(bool tx) { keyed = tx; hits++; }
static void o_flag(bool on) { (void)on; hits++; }
static void o_u8(uint8_t v) { (void)v; hits++; }
static void o_bcast(uint8_t w) { hits += w != CAT_BC_CLOSE; }   /* an unkey closes the broadcast radio: part of the stop */
static void o_text(const uint8_t *t, uint8_t n) { (void)t; (void)n; hits++; }
static void o_level(uint8_t c, int32_t v) { if (c == CAT_ATU && tuning) tuning = 0; (void)v; hits++; }
static int o_chan_read(uint16_t i, uint8_t *o) { (void)i; memset(o, 0, 24); return 0; }
static int o_chan_write(uint16_t i, const uint8_t *r) { (void)i; (void)r; hits++; return 0; }
static uint8_t o_status(uint8_t *o) { memset(o, 0, 27); return 24; }
static uint8_t o_params(uint8_t *o) { memset(o, 0, 30); return 30; }
static uint8_t o_meter(uint8_t *o) { o[0] = o[1] = 0; return 2; }
static bool o_spectrum(uint8_t *o) { memset(o, 0, CAT_SPEC_POINTS); return true; }
static int o_summary(uint16_t i, uint8_t *o) { (void)i; memset(o, 0, 26); return 0; }
static void o_sleep(int on) { offs += on; hits++; }
static bool o_in_tx(void) { return keyed != 0; }
static uint32_t o_tick(void) { return 7; }
static int32_t o_cal_get(uint8_t id) { (void)id; return 0; }
static void o_cal_set(uint8_t id, int32_t v) { (void)id; (void)v; hits++; }
static void o_void(void) { hits++; }
static int o_vfo_busy(uint8_t d) { (void)d; return 0; }
static void o_clock(const uint8_t t[6]) { (void)t; hits++; }
static int o_region(int set) { if (set >= 0) { region = set; hits++; } return region; }
static int Pmr171Tuner_Busy(void) { return tuning; }

/* ---- the Bluetooth glue's own text ---- */
static bt_t bt;
static uint8_t started = 1;
static void cat_from(enum cat_iface port) { (void)port; }   /* its own test: test_gpsout.c */
static uint32_t now = 100000, bt_in;
static struct cat_ctx ctx;
static int gone, kiss_closed, closed, mic_on;
static int silent_n, silent_port;           /* cat-unkey-3: the glue's own unkey is test_usbq's */
__attribute__((unused)) static void Pmr171Cat_PortSilent(int port) { silent_n++; silent_port = port; if (keyed) o_ptt(false); }
__attribute__((unused)) static void glue_ptt_cmd(bool tx) { o_ptt(tx); }
static void Pmr171Cat_BtGone(void) { gone++; if (keyed) o_ptt(false); }
static void Pmr171Aprs_KissClosed(int port) { kiss_closed += port == 1; }
void Pmr171Oproto_BtClosed(void);
void Pmr171Oproto_BtKissDrop(void);
int Pmr171Oproto_BtFeed(uint8_t b);
static int Pmr171Oproto_BtHold(void) { return 0; }
static uint32_t HAL_GetTick(void) { return now; }
int Pmr171Cat_BtFeed(uint8_t b);
int Pmr171Oproto_BtKiss(uint8_t b);
int Pmr171Bt_Allowed(void);
int Pmr171Bt_KissHeld(void);
void Pmr171Bt_Poll(void);
/* the APRS glue's two entries, as test_aprs_glue pins them: held, or taken */
static uint8_t pmr171_kiss_tnc = 1;
static int kiss_sent, kiss_set, kiss_len;      /* kiss_len: the last frame's, taken or not */
static struct kiss_settings kiss_got;
static int Pmr171Aprs_SendKiss(int port, const uint8_t *f, uint16_t n)
{
    (void)f;
    kiss_len = n;
    if (Pmr171Bt_KissHeld()) return -1;
    kiss_sent += port == 1;
    return 0;
}
static int Pmr171Aprs_KissAccess(const struct kiss_settings *s)
{
    if (!pmr171_kiss_tnc) return 0;
    if (Pmr171Bt_KissHeld()) return 1;
    kiss_got = *s;
    kiss_set++;
    return 0;
}
struct op_port { char client[8]; struct oproto_link link; struct { uint32_t lines; } ctl; };
static struct op_port ports[2], *P = &ports[0];
static uint32_t bt_drops, bt_rx_ms;
static void port_closed(struct op_port *p, uint32_t count);
static void Pmr171Bt_MicDrop(void) { bt_mic_drop(&bt); }
/* the question's drawing */
enum { Black, White, Yellow, P171_FONT_13 };
static const struct { struct { uint16_t x, y, w; } full; } layout;
static const struct { __typeof__(&layout) Slayout; } sd = { &layout };
static char shown[128];
static void Pmr171Font_PrintCentered(uint16_t x, uint16_t y, uint16_t w, const char *s, uint16_t c, uint16_t b, int f)
{
    (void)x; (void)y; (void)w; (void)c; (void)b; (void)f;
    snprintf(shown + strlen(shown), sizeof shown - strlen(shown), "%s|", s);
}
static struct kiss_port kp[2];
static const int inited = 1;
static uint32_t kiss_refused;
#define BT_RX_SIZE 512u
static volatile uint8_t rx_buf[BT_RX_SIZE];
static volatile uint32_t rx_head, rx_tail, line_errors, line_broken, err_ms;
static uint32_t errors_seen, broken_seen;
/* USART1 as its interrupt handler reads it */
#define BT_TX_SIZE 1024u
#define BT_ERR_PAIR_MS 20u
enum { USART_ISR_PE = 1, USART_ISR_FE = 2, USART_ISR_NE = 4, USART_ISR_ORE = 8, USART_ISR_RXNE = 32, USART_ISR_TXE = 128,
       USART_CR1_TXEIE = 128, BT_ERR_ICR = 15 };
static struct { uint32_t ISR, ICR, RDR, TDR, CR1; } usart1;
#define USART1 (&usart1)
static volatile uint8_t tx_buf[BT_TX_SIZE];
static volatile uint32_t tx_head, tx_tail;
static uint8_t vol_now = 5, mic_now = 5, music_vol_now = 15, link_was;
static uint8_t pmr171_bt_vol = 5, pmr171_bt_mic = 5, pmr171_bt_music_vol = 15;
static const uint8_t pmr171_rfpath_model = 6;
static uint8_t pmr171_tot_timer;
static const bt_ops_t bops;
#define ops bops                  /* the glue's names that this file has for the radio's own */
#define keyed mic_on
#include BTCAT_CUT
#undef ops
#undef keyed
/* the end of our session on Bluetooth, as the glue's own: a new HELLO is needed, the KISS port closes */
static void port_closed(struct op_port *p, uint32_t count)
{
    closed += p == &ports[1];
    kiss_port_close(&kp[p - ports]);
    p->ctl.lines = count;
    oproto_link_close(&p->link);
}
/* one pass of the main loop, in CatDriver_HandleProtocol's order: the module's bytes, then our protocol's poll */
static void pass(void) { Pmr171Bt_Poll(); bt_pass(now); }

static const struct cat_radio_ops ops = {
    .set_freq = o_freq, .set_mode = o_mode, .set_ptt = o_ptt, .select_vfo = o_flag, .set_split = o_flag, .set_band = o_u8,
    .set_level = o_level, .chan_read = o_chan_read, .chan_write = o_chan_write, .fill_status = o_status,
    .fill_params = o_params, .fill_meter = o_meter, .spectrum_read = o_spectrum, .chan_summary = o_summary,
    .sleep = o_sleep, .in_tx = o_in_tx, .tick = o_tick, .now_ms = HAL_GetTick, .cal_get = o_cal_get, .cal_set = o_cal_set,
    .vfo_copy = o_void, .vfo_ab_busy = o_vfo_busy, .set_clock = o_clock, .region = o_region, .hop_set = o_u8,
    .spec_type = o_u8, .chan_mode = o_u8, .cw_text = o_text, .broadcast = o_bcast,
#include BTCAT_OPS          /* the CAT glue's own .bt_allowed and .tune_busy lines */
};

static int f_send(void *u, const char *c) { (void)u; (void)c; return 0; }
static void f_baud(void *u, uint32_t b) { (void)u; (void)b; }
static int f_route(void *u, unsigned e, uint16_t m, uint16_t v) { (void)u; (void)e; (void)m; (void)v; return 0; }
static int f_check(void *u) { (void)u; return 0; }
static void f_ptt(void *u, int on) { (void)u; mic_on = on; }
static int op_left;                /* our protocol's frame: 200 bytes from its C3 */
static int op_real;                /* or the real decoder and session */
static int f_op(void *u, uint8_t b)
{
    if (op_real) return feed_oproto(u, b);
    if (op_left) op_left--;
    else if (b == 0xC3u) op_left = 200;
    return op_left > 0;
}
static int f_intx(void *u) { (void)u; return mic_on; }
static const bt_ops_t bops = { f_send, f_baud, f_route, f_check, f_ptt, f_op, feed_cat, NULL, f_intx, feed_kiss };

static void on_send(enum cat_iface i, const uint8_t *f, size_t n) { (void)i; (void)n; replies++; reply_cmd = f[5]; }

static void fresh(void)
{
    bt_init(&bt, &bops, bt_model_for(6, 1), 5, 5, 15, 0);
    cat_ctx_init(&ctx, &ops, on_send);
    kiss_port_init(&kp[1]);
    keyed = tuning = mic_on = op_left = 0;
    now += 1000;
    pass();
}
static void put(const uint8_t *b, size_t n)        /* as the interrupt puts them */
{
    for (size_t i = 0; i < n; i++) {
        rx_buf[rx_head] = b[i];
        rx_head = (rx_head + 1u) % BT_RX_SIZE;
    }
}
static void run(void) { do pass(); while (rx_tail != rx_head); }
/* a byte through the radio's own interrupt handler, with the errors the UART flagged on it */
static void isr(uint8_t c, uint32_t err)
{
    usart1.ISR = USART_ISR_RXNE | err;
    usart1.RDR = c;
    USART1_IRQHandler();
}
static void bytes(const uint8_t *b, size_t n) { put(b, n); run(); }   /* then the main loop's passes */
static void line(const char *s) { bytes((const uint8_t *)s, strlen(s)); }
/* one frame: how many replies came; hits counts what it changed */
static int frame(uint8_t cmd, const uint8_t *d, size_t n)
{
    uint8_t f[CAT_MAX_FRAME];
    const int r = replies;
    hits = 0;
    bytes(f, cat_frame_build(f, cmd, d, n));
    return replies - r;
}
static int answer(int yes)
{
    bt_mic_shown(&bt, now);
    now += BT_MIC_GUARD_MS;
    return bt_mic_answer(&bt, yes, now, 0, now);
}

static const uint8_t F[8] = { 0, 0xD6, 0xC0, 0x90, 0, 0x6B, 0xF9, 0x28 };
static const uint8_t ZERO[1] = { 0 }, ONE[1] = { 1 }, TWO[1] = { 2 };

static void t_ask(void)
{
    fresh();
    freq_a = 0; offs = 0;
    CHECK(frame(CAT_PTT, ZERO, 1) == 0 && hits == 0 && !keyed, "a key-up frame with no allow: nothing keyed, no reply");
    CHECK(bt_mic_asking(&bt), "and the radio asks");
    CHECK(frame(CAT_CONNECT, NULL, 0) == 0 && hits == 0 && !keyed, "0x00 keys too: nothing");
    CHECK(frame(CAT_SET_FREQ, F, 8) == 0 && hits == 0 && freq_a == 0, "a frequency frame: nothing set");
    CHECK(frame(CAT_POWER, ZERO, 1) == 0 && offs == 0, "a sleep frame: the radio stays awake");
    CHECK(frame(CAT_STATUS, NULL, 0) == 1 && reply_cmd == CAT_STATUS, "status is still answered");
    CHECK(frame(CAT_IDENTIFY, NULL, 0) == 1 && reply_cmd == CAT_IDENTIFY, "and the identity");
    CHECK(frame(CAT_CHAN_READ, F, 2) == 1 && reply_cmd == CAT_CHAN_READ, "and a channel read");

    CHECK(answer(1) == 1 && hits == 0 && !keyed, "the allow runs nothing that waited");
    CHECK(frame(CAT_SET_FREQ, F, 8) == 1 && freq_a == 14074000u, "allowed: the frequency is set");
    CHECK(frame(CAT_PTT, ZERO, 1) == 1 && keyed, "allowed: the radio keys");
    CHECK(frame(CAT_PTT, ONE, 1) == 1 && !keyed, "and unkeys");
    CHECK(frame(CAT_POWER, ZERO, 1) == 1 && offs == 1, "allowed: the radio sleeps");
    static const uint8_t press[] = { 4, 0, 0 }, rel[] = { 4, 0, 1 };
    bytes(press, 3);
    CHECK(mic_on && !bt_mic_asking(&bt), "one question: the mic keys on the allow a CAT frame asked for");
    bytes(rel, 3);

    /* the end of the connection */
    line("DISCONNECTED\r\n");
    freq_a = 0;
    CHECK(!bt_mic_asking(&bt) && frame(CAT_SET_FREQ, F, 8) == 0 && freq_a == 0 && bt_mic_asking(&bt),
          "after DISCONNECT the frequency frame asks again");
    fresh();
    frame(CAT_PTT, ZERO, 1); answer(1); gone = kiss_closed = 0;
    pass();
    frame(CAT_PTT, ZERO, 1);
    CHECK(keyed && gone == 0, "keyed on an allow");
    line("CONNECTED\r\n");                 /* the next device, with no DISCONNECT from the last */
    CHECK(!keyed && gone == 1 && kiss_closed == 1, "a new connection ends the key-up the last one's allow let on");
    CHECK(frame(CAT_PTT, ZERO, 1) == 0 && !keyed, "and its own key-up asks");
    CHECK(frame(CAT_POWER, ZERO, 1) == 0 && hits == 0, "as its sleep does");

    /* the mic's allow serves CAT, and our port's silence close ends it */
    fresh();
    bytes(press, 3);
    CHECK(!mic_on && bt_mic_asking(&bt), "the mic asks as before");
    answer(1);
    CHECK(frame(CAT_SET_FREQ, F, 8) == 1 && hits == 1, "the mic's allow lets CAT set the frequency");
    bt_mic_drop(&bt); pass();
    CHECK(frame(CAT_SET_FREQ, F, 8) == 0 && hits == 0, "dropped: held again");
}

static void t_refuse(void)
{
    fresh();
    frame(CAT_SET_FREQ, F, 8);
    CHECK(answer(0) == 1 && !bt_mic_asking(&bt), "refused");
    now += BT_MIC_REFUSE_MS - 1;
    CHECK(frame(CAT_SET_FREQ, F, 8) == 0 && hits == 0 && !bt_mic_asking(&bt), "no question for 10 s after a refusal");
    now += 1;
    CHECK(frame(CAT_SET_FREQ, F, 8) == 0 && hits == 0 && bt_mic_asking(&bt), "then it asks again");
    now += BT_MIC_PROMPT_MS;
    bt_poll(&bt, now);
    CHECK(!bt_mic_asking(&bt) && frame(CAT_SET_FREQ, F, 8) == 0 && hits == 0, "unanswered for 60 s is a refusal");
    fresh();
    frame(CAT_STATUS, NULL, 0); frame(CAT_REGION, ZERO, 1); frame(0x77, NULL, 0); frame(CAT_PTT, ONE, 1);
    CHECK(!bt_mic_asking(&bt), "reads, echoes and TX off ask nothing");
}

/* a KISS program's data frame, through the glue's own hand-over: held and asked for, then taken */
static void t_kiss(void)
{
    static const uint8_t data[] = { 0xC0, 0x00, 0x11, 0x22, 0xC0 };
    fresh();
    kiss_sent = 0;
    bytes(data, sizeof data);
    CHECK(kiss_sent == 0 && kiss_refused == 1 && bt_mic_asking(&bt), "a KISS frame with no allow: not taken, and the radio asks");
    answer(1);
    bytes(data, sizeof data);
    CHECK(kiss_sent == 1, "allowed: taken");
    CHECK(!Pmr171Bt_KissHeld(), "outside Bluetooth's bytes nothing is held");
    kiss_closed = 0;
    bt_mic_drop(&bt); pass();
    CHECK(kiss_closed == 1, "the end of the allow ends its send");
    CHECK(!Pmr171Bt_KissHeld() && !bt_mic_asking(&bt), "and USB's KISS neither waits nor asks");
}

/* the one question's words say what a yes gives: the mic, CAT and KISS alike */
static void t_words(void)
{
    shown[0] = 0;
    panel_draw(3, true, &ports[1]);
    CHECK(!strcmp(shown, "Allow this Bluetooth device|to control and transmit?|RIGHT: allow   LEFT: refuse|"), "the question reads: %s", shown);
}

/* its settings (TX delay, slot time): what came before the allow applies after it, sent again or not */
static void t_kiss_settings(void)
{
    static const uint8_t set[] = { 0xC0, 0x01, 35, 0xC0, 0xC0, 0x03, 7, 0xC0 }, data[] = { 0xC0, 0x00, 0x11, 0x22, 0xC0 };
    for (int again = 0; again < 2; again++) {
        fresh();
        kiss_set = kiss_sent = 0;
        bytes(set, sizeof set);
        CHECK(kiss_set == 0 && bt_mic_asking(&bt), "KISS settings with no allow: not set, and the radio asks");
        answer(1);
        CHECK(kiss_set == 0, "the allow itself runs nothing");
        if (again) bytes(set, sizeof set);
        else bytes(data, 1);               /* the next frame's first byte: before anything of it is sent */
        CHECK(kiss_set == 1 && kiss_got.txdelay == 35 && kiss_got.slottime == 7, "allowed, %s: set once (%d), TX delay %d",
              again ? "the same settings sent again" : "a data frame begins", kiss_set, kiss_got.txdelay);
        bytes(data, sizeof data);
        CHECK(kiss_set == 1 && kiss_sent == 1, "and not again (%d)", kiss_set);
    }
    fresh();
    kiss_set = 0;
    bytes(set, sizeof set);
    answer(0);
    bytes(set, sizeof set);
    CHECK(kiss_set == 0 && !bt_mic_asking(&bt), "refused: not set, and no question again");
}

/* A device never allowed, or gone, leaves no KISS setting behind: not to apply by itself, nor beside the next one's first */
static void t_kiss_left(void)
{
    static const uint8_t four[] = { 0xC0, 1, 50, 0xC0, 0xC0, 2, 0, 0xC0, 0xC0, 3, 50, 0xC0, 0xC0, 4, 10, 0xC0 };
    static const uint8_t slot[] = { 0xC0, 3, 20, 0xC0 }, data[] = { 0xC0, 0x00, 0x11, 0x22, 0xC0 };
    static const char *const way[] = { "refused and gone", "gone, its question up", "refused, still there", "unanswered for 60 s, still there",
        "sent again after the refusal", "sent with KISS TNC off, and gone", "a session's 5 s silence" };
    for (unsigned w = 0; w < sizeof way / sizeof way[0]; w++)
        for (int next = 0; next < 3; next++) {
            fresh();
            line("+BLE_CONNECTED\r\n");
            kiss_set = kiss_sent = 0;
            pmr171_kiss_tnc = w != 5;
            bytes(four, sizeof four);
            pmr171_kiss_tnc = 1;
            CHECK(kiss_set == 0 && bt_mic_asking(&bt) == (w != 5), "%s: held", way[w]);
            if (w == 0 || w == 2 || w == 4) answer(0);
            if (w == 3) now += BT_MIC_PROMPT_MS;
            pass();
            if (w == 4) bytes(four, sizeof four);
            if (w == 0 || w == 1 || w == 5) line("+BLE_DISCONNECTED\r\n+BLE_CONNECTED\r\n");
            if (w == 6) { ports[1].link.hello = 1; bt_rx_ms = now; now += RTSRULE_IDLE_MS; pass(); }
            now += BT_MIC_REFUSE_MS;
            frame(CAT_SET_FREQ, F, 8); answer(1);
            pass();
            CHECK(bt.mic_ok == BT_MIC_ALLOWED, "%s: the next one allowed", way[w]);
            if (next == 0) {
                bytes(data, sizeof data);
                CHECK(kiss_set == 0 && kiss_sent == 1, "%s, then a data frame: %d settings applied, %d sent", way[w], kiss_set, kiss_sent);
            } else if (next == 1) {
                bytes(slot, sizeof slot);
                CHECK(kiss_set == 1 && kiss_got.slottime == 20 && kiss_got.txdelay == 50 && kiss_got.persist == 63 && kiss_got.txtail == 0,
                      "%s, then a slot time alone: persistence %d, tail %d", way[w], kiss_got.persist, kiss_got.txtail);
            } else {
                bytes(four, sizeof four);
                CHECK(kiss_set >= 1 && kiss_got.persist == 0 && kiss_got.slottime == 50 && kiss_got.txtail == 10, "%s, then the same four: applied %d times", way[w], kiss_set);
            }
        }
    /* an allowed device's settings were taken: they stay as they are, on Bluetooth and on USB, when it goes */
    fresh();
    line("+BLE_CONNECTED\r\n");
    frame(CAT_SET_FREQ, F, 8); answer(1);
    bytes(four, sizeof four);
    const struct kiss_settings was = kp[1].dec.set;
    CHECK(kiss_got.persist == 0 && was.txtail == 10, "allowed: taken");
    line("+BLE_DISCONNECTED\r\n");
    CHECK(!memcmp(&was, &kp[1].dec.set, sizeof was) && !kp[1].set_new, "gone: what was taken stays");
    kiss_port_init(&kp[0]);
    for (size_t i = 0; i < sizeof four; i++) (void)kiss_port_take(&kp[0], false, four[i], now, kiss_rx, &ports[0]);
    line("+BLE_CONNECTED\r\n+BLE_DISCONNECTED\r\n");
    port_closed(&ports[0], 0);
    CHECK(kp[0].set_new && kp[0].dec.set.persist == 0, "USB's, set and closed at once: still there to take");
    kiss_set = 0;
    kiss_access(&kp[0]);
    CHECK(kiss_set == 1 && kiss_got.persist == 0 && kiss_got.txdelay == 50, "and taken");
}

/* The module's four lines (Bluetooth LE's, classic's) as read on the radio (24 Dec 2026), after whatever a device that is gone left open: each
 * one ends the allow and what came over Bluetooth keyed, by CAT, the mic, KISS or our own link */
static void t_lines(void)
{
    static const uint8_t a5l[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x60, 0x09 }, a5s[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x0C, 0x09 };
    static const uint8_t c3[] = { 0xC3, 0x5A }, k[] = { 0xC0, 0x00, 0x11, 0x22 }, mic[] = { 0x04, 0x00 }, txt[] = { 'x' };
    static const uint8_t part[] = { '+', 'B', 'L', 'E', '_', 'D', 'I', 'S', '+', 'S', 'P', 'P', '_', 'C', 'O', 'N' };
    static uint8_t text70[70];
    static const uint8_t press[] = { 4, 0, 0 };
    memset(text70, 'x', sizeof text70);
    const struct { const char *what; const uint8_t *p; size_t n; } o[] = {
        { "nothing", a5l, 0 }, { "a CAT frame of 96", a5l, sizeof a5l }, { "a CAT frame of 12", a5s, sizeof a5s },
        { "our link's frame", c3, sizeof c3 }, { "a KISS frame", k, sizeof k }, { "half a mic frame", mic, sizeof mic },
        { "one text byte", txt, 1 }, { "70 text bytes", text70, sizeof text70 }, { "parts of two lines", part, sizeof part } };
    static const char *const l[] = { "+BLE_DISCONNECTED\r\n", "+BLE_CONNECTED\r\n", "+SPP_DISCONNECTED\r\n", "+SPP_CONNECTED\r\n" };
    for (unsigned i = 0; i < sizeof o / sizeof o[0]; i++)
        for (int j = 0; j < 4; j++)
            for (int m = 0; m < 2; m++) {
                fresh();
                line(l[j | 1]);            /* the same kind's connection */
                frame(CAT_SET_FREQ, F, 8); answer(1);
                if (m) bytes(press, 3); else frame(CAT_PTT, ZERO, 1);
                CHECK((m ? mic_on : keyed) && bt.link, "keyed on the allow");
                bytes(o[i].p, o[i].n);
                kiss_closed = closed = 0;
                now += 20;
                line(l[j]);
                CHECK(bt.mic_ok != BT_MIC_ALLOWED && !keyed && !mic_on && bt.link == (j & 1),
                      "%s, then %.*s: allowed %d, CAT key-up %d, mic's %d, link %d", o[i].what, (int)strlen(l[j]) - 2, l[j],
                      bt.mic_ok == BT_MIC_ALLOWED, keyed, mic_on, bt.link);
                CHECK(kiss_closed == 1 && closed == 1, "%s, line %d: the KISS send (%d) and our link's session (%d) end, once", o[i].what, j, kiss_closed, closed);
                now += 600;
                pass();
                CHECK(frame(CAT_PTT, ZERO, 1) == 0 && !keyed && (o[i].p == c3 || bt_mic_asking(&bt)), "%s, line %d: the next device's key-up asks", o[i].what, j);
            }
    /* one kind's line while the other is connected: the safe side, the allow ends */
    for (int j = 0; j < 4; j++) {
        fresh();
        line(l[(j | 1) ^ 2]);
        frame(CAT_PTT, ZERO, 1); answer(1); frame(CAT_PTT, ZERO, 1);
        CHECK(keyed, "keyed on the other kind's connection");
        kiss_closed = closed = 0;
        bytes(k, sizeof k); line(l[j]);
        CHECK(!keyed && bt.mic_ok != BT_MIC_ALLOWED, "line %d from the other kind ends the allow and the key-up", j);
        CHECK(closed == 1 && kiss_closed == 1, "line %d from the other kind closes our session (%d) and the KISS send (%d)", j, closed, kiss_closed);
        line(l[(j | 1) ^ 2]); line(l[j | 1]);              /* both there, no link flag to see the second one leave by */
        line(l[j & 2]); closed = 0; line(l[(j & 2) ^ 2]);
        CHECK(closed == 1, "both were there: the second DISCONNECTED (after line %d) closes our session (%d)", j & 2, closed);
    }
    /* a pause anywhere inside the line, alone or behind an open frame: 20 ms ends a text line, 500 ms a frame */
    static const uint32_t gap[] = { 5, 19, 20, 25, 499, 500, 600 };
    for (unsigned i = 0; i < sizeof o / sizeof o[0]; i++)
        for (int j = 0; j < 4; j++)
            for (size_t at = 1; at < strlen(l[j]) - 2; at++)
                for (unsigned g = 0; g < sizeof gap / sizeof gap[0]; g++) {
                    fresh();
                    line(l[j | 1]);
                    frame(CAT_PTT, ZERO, 1); answer(1); frame(CAT_PTT, ZERO, 1);
                    bytes(o[i].p, o[i].n);
                    kiss_closed = closed = 0;
                    bytes((const uint8_t *)l[j], at);
                    now += gap[g]; pass();
                    line(l[j] + at);
                    CHECK(bt.mic_ok != BT_MIC_ALLOWED && !keyed && closed >= 1 && kiss_closed == 1,
                          "%s, then line %d with %u ms after %u bytes: allowed %d, keyed %d, closed %d", o[i].what, j, (unsigned)gap[g], (unsigned)at,
                          bt.mic_ok == BT_MIC_ALLOWED, keyed, closed);
                    now += 25; pass();
                    CHECK(bt.link == (j & 1), "%s, then line %d with %u ms after %u bytes: the link flag %d", o[i].what, j, (unsigned)gap[g], (unsigned)at, bt.link);
                }
    /* a hands-free (audio) connection prints nothing: nothing changes */
    fresh();
    line("+SPP_CONNECTED\r\n");
    frame(CAT_SET_FREQ, F, 8); answer(1);
    now += 3600000; pass();
    CHECK(bt.mic_ok == BT_MIC_ALLOWED && bt.link, "no line: the allow and the link stay");
    /* both lines in one pass of the main loop */
    fresh();
    line("+BLE_CONNECTED\r\n");
    frame(CAT_PTT, ZERO, 1); answer(1); frame(CAT_PTT, ZERO, 1);
    CHECK(keyed, "keyed again");
    closed = 0;
    line("+BLE_DISCONNECTED\r\n+BLE_CONNECTED\r\n");
    CHECK(!keyed && closed == 2 && bt.link && bt.mic_ok == BT_MIC_ASK, "gone and back at once: the key-up and our link's session end (%d closes, one a line)", closed);
    /* the bytes stay whose they are: the module's split gives a KISS frame with the words in it every byte */
    static const char in[] = "\xC0" "\0" "to +BLE_CONNECTED and on" "\xC0";
    fresh();
    bt.mic_ok = BT_MIC_ALLOWED;
    kiss_len = 0;
    kiss_feeding = 1;
    bt_rx(&bt, (const uint8_t *)in, sizeof in - 1, now);
    kiss_feeding = 0;
    CHECK(kiss_len == 24 && bt.split == 0, "the KISS frame whole (%d of 24)", kiss_len);
    /* in the radio the words end the allow, so that frame is not sent and the close drops its rest; the next one is taken */
    fresh();
    bt.mic_ok = BT_MIC_ALLOWED;
    kiss_sent = 0;
    bytes((const uint8_t *)in, sizeof in - 1);
    CHECK(kiss_sent == 0 && bt.mic_ok != BT_MIC_ALLOWED, "a frame with the words in it ends the allow and is not sent");
    bt.mic_ok = BT_MIC_ALLOWED;
    bytes((const uint8_t *)"\xC0" "\0" "next" "\xC0", 7);
    CHECK(kiss_sent == 1 && kiss_len == 4, "and the next frame is taken whole (%d, %d of 4)", kiss_sent, kiss_len);
    fresh();
    line("+BLE_CONNECTED\r\nOK\r\n");
    CHECK(frame(CAT_STATUS, NULL, 0) == 1, "a read after the line is answered");
    static const char *const no[] = { "+BLE_CONNECTE\r\n", "+BLE CONNECTED\r\n", "+SPP_CONNECTE\r\n", "+SPP_BLE_CONNECTED\r\n" };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) {     /* inside a frame only the exact words count */
        fresh();
        bt.mic_ok = BT_MIC_ALLOWED;
        bytes(k, sizeof k); line(no[i]);
        CHECK(bt.mic_ok == BT_MIC_ALLOWED, "%s inside a frame ends nothing", no[i]);
    }
}

/* What a program sends right behind the module's line, read with it in one pass, waits for the close: it is the
 * new connection's, so the last session gets none of it, and a HELLO there opens a session that stays */
static int acks, pongs, to_old;
static struct oproto_dec client;                   /* the program's side: what the radio sent it */
static void l_got(void *u, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    (void)u; (void)p; (void)n;
    acks += type == OP_HELLO_ACK && seq == 9;
    pongs += type == OP_PONG && seq == 9;
}
static void l_send(void *u, const uint8_t *f, size_t n) { for (size_t i = 0; i < n; i++) oproto_dec_feed(&client, f[i], now, l_got, u); }
static void l_msg(void *u, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)u; (void)l; (void)m;
    to_old += seq == 9 && closed == 0;             /* 9: the new program's frames */
}
static void l_drop(void *u, struct oproto_link *l, uint8_t why) { (void)u; (void)l; (void)why; }
static const struct oproto_handlers LH = { l_send, l_msg, l_drop, NULL, NULL };
static size_t ours(uint8_t *f, uint8_t type, uint8_t seq)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_HELLO) { m.u.hello.major = OPROTO_MAJOR; m.u.hello.minor = OPROTO_MINOR; m.u.hello.max_payload = 512; }
    return oproto_frame_msg(&m, seq, f, OPROTO_FRAME_MAX);
}
static void t_behind(void)
{
    static const char *const l[] = { "+BLE_CONNECTED\r\n", "+SPP_CONNECTED\r\n", "+BLE_DISCONNECTED\r\n+BLE_CONNECTED\r\n",
        "+SPP_DISCONNECTED\r\n+SPP_CONNECTED\r\n", "+BLE_CONNECTED", "DISCONNECTED\r\nCONNECTED\r\n" };
    static uint8_t f[OPROTO_FRAME_MAX];
    op_real = 1;
    for (unsigned i = 0; i < sizeof l / sizeof l[0]; i++)
        for (int how = 0; how < 3; how++)          /* the radio's first connect; a session open; that one and in control of its keys */
            for (int pad = 0; pad < 64; pad++) {   /* and every place in a pass's 64 bytes */
                fresh();
                oproto_link_init(&ports[1].link, OPL_BT, 6, 0, 0, &LH, NULL);
                if (how == 0) {                    /* as at the start: nothing polled, nothing counted */
                    if (i == 5) continue;          /* another module's words: no first DISCONNECTED */
                    started = 0;
                    bt_drops = ports[1].ctl.lines = 0;
                    link_was = 0;
                } else {
                    line("+BLE_CONNECTED\r\n");
                    bytes(f, ours(f, OP_HELLO, 1));
                    CHECK(ports[1].link.hello, "the last program's session");
                    if (how == 2) ports[1].link.access = OPA_CONTROL;
                }
                closed = acks = pongs = to_old = 0;
                oproto_dec_init(&client);
                for (int k = 0; k < pad; k++) put((const uint8_t *)"\n", 1);
                put((const uint8_t *)l[i], strlen(l[i]));
                put(f, ours(f, OP_HELLO, 9));
                put(f, ours(f, OP_PING, 9));
                run(); pass();
                CHECK(to_old == 0 && closed >= 1, "line %u, how %d, %d before it: %d frames of the new program reached the last session (%d closes)", i, how, pad, to_old, closed);
                CHECK(acks == 1 && pongs == 1 && ports[1].link.hello && ports[1].link.access == OPA_LISTEN,
                      "line %u, how %d, %d before it: HELLO answered %d, the next frame %d, the session open %d", i, how, pad, acks, pongs, ports[1].link.hello);
            }
    op_real = 0;
    /* a stock CAT read and a KISS frame right behind the line */
    static const uint8_t data[] = { 0xC0, 0x00, 0x11, 0x22, 0xC0 };
    fresh();
    const int r = replies;
    uint8_t c[CAT_MAX_FRAME];
    put((const uint8_t *)l[0], strlen(l[0]));
    put(c, cat_frame_build(c, CAT_STATUS, NULL, 0));
    put(data, sizeof data);
    run();
    CHECK(replies == r + 1 && bt_mic_asking(&bt) && kp[1].heard, "behind the line: a CAT read is answered, a KISS frame asks and is heard");
}

/* TX off and the press that stops a tune are never held */
static void t_stop(void)
{
    fresh();
    keyed = 1;                             /* keyed from anywhere */
    CHECK(frame(CAT_PTT, ONE, 1) == 1 && !keyed, "TX off with no allow unkeys");
    frame(CAT_SET_FREQ, F, 8);
    keyed = 1;
    CHECK(bt_mic_asking(&bt) && frame(CAT_PTT, ONE, 1) == 1 && !keyed, "and while the question is up");
    answer(0);
    keyed = 1;
    CHECK(frame(CAT_PTT, ONE, 1) == 1 && !keyed, "and after a refusal");
    for (int i = 0; i < 3; i++) {
        const uint8_t d[1] = { (uint8_t)i };
        tuning = 1;
        CHECK(frame(CAT_ATU, d, 1) == 1 && !tuning && hits == 1, "TUNE %d stops a tune with no allow", i);
        CHECK(frame(CAT_ATU, d, 1) == 0 && hits == 0, "TUNE %d with none running is held", i);
    }
}

/* USB and the serial port: no allow, no question, everything runs */
static void t_other_ports(void)
{
    static const enum cat_iface p[] = { CAT_IF_USB, CAT_IF_RS232 };
    for (unsigned i = 0; i < 2; i++) {
        fresh();
        uint8_t f[CAT_MAX_FRAME];
        hits = 0; offs = 0; freq_a = 0;
        cat_rx(&ctx, p[i], f, cat_frame_build(f, CAT_SET_FREQ, F, 8));
        cat_rx(&ctx, p[i], f, cat_frame_build(f, CAT_PTT, ZERO, 1));
        CHECK(freq_a == 14074000u && keyed, "port %d sets and keys with no allow", (int)p[i]);
        cat_rx(&ctx, p[i], f, cat_frame_build(f, CAT_PTT, ONE, 1));
        cat_rx(&ctx, p[i], f, cat_frame_build(f, CAT_ATU, TWO, 1));
        cat_rx(&ctx, p[i], f, cat_frame_build(f, CAT_POWER, ZERO, 1));
        CHECK(!keyed && offs == 1 && hits == 5 && !bt_mic_asking(&bt), "port %d: all of it runs, nothing asks", (int)p[i]);
    }
}

/* the handler a wire command reaches, as the stock's remap (cat_dispatch.c): -1 none */
static int handler(int cmd, int d0)
{
    switch (cmd) {
    case 1: return d0 == 1 ? 2 : -1;
    case 2: return d0 <= 2 ? 3 + d0 : -1;
    case 5: return d0 == 1 ? 6 : -1;
    case 7: return d0 <= 1 ? d0 : -1;
    case 8: return 7;
    default: return cmd;
    }
}

static void t_kinds(void)
{
    for (int h = 0; h <= CAT_CMD_MAX; h++)
        CHECK(cat_kind_of((uint8_t)h) != CAT_K_NONE, "handler 0x%02X has no kind: say in cat_dispatch.c what it does", h);
    /* every operation is a counter above: a new one with none here can't be seen to change anything */
    void (*const *slot)(void) = (void (*const *)(void))(const void *)&ops;
    int null = 0;
    for (size_t i = 0; i < sizeof ops / sizeof *slot; i++) null += slot[i] == NULL;
    CHECK(null == 0, "%d empty operations: give this test a counter for the new one", null);

    static int did[256];                   /* the handler changed something, allowed */
    uint8_t d[40] = { 0 };
    for (int i = 1; i < 40; i++) d[i] = 1;
    for (int cmd = 0; cmd < 256; cmd++)
        for (int d0 = 0; d0 < 256; d0++) {
            const int h = handler(cmd, d0);
            const enum cat_kind k = h < 0 ? CAT_K_ECHO : cat_kind_of((uint8_t)h);
            d[0] = (uint8_t)d0;
            fresh();                       /* no allow */
            const uint8_t id = ctx.model_id;
            const int free_run = k == CAT_K_UNKEY;
            frame((uint8_t)cmd, d, sizeof d);
            const int changed = hits || ctx.model_id != id;
            if (changed && !free_run) { CHECK(0, "0x%02X d0 %d ran with no allow (kind %d)", cmd, d0, (int)k); break; }
            const int asks = bt_mic_asking(&bt);
            const int says = k == CAT_K_SET || k == CAT_K_TUNE || k == CAT_K_NONE || (k == CAT_K_GETSET && d0);
            if (asks != says) { CHECK(0, "0x%02X d0 %d: asks %d, kind %d", cmd, d0, asks, (int)k); break; }
            fresh();
            bt.mic_ok = BT_MIC_ALLOWED;
            frame((uint8_t)cmd, d, sizeof d);
            const int does = hits || ctx.model_id != id;
            if (does && h >= 0) did[h] = 1;
            if (does && !says && !free_run) { CHECK(0, "0x%02X d0 %d changes the radio, but its kind %d says it doesn't", cmd, d0, (int)k); break; }
        }
    for (int h = 0; h <= CAT_CMD_MAX; h++) {
        const enum cat_kind k = cat_kind_of((uint8_t)h);
        if (h != 8 && k != CAT_K_READ && k != CAT_K_ECHO)   /* 8: no command reaches it (0x08 runs handler 7) */
            CHECK(did[h], "handler 0x%02X is said to change something and never did", h);
    }
}

/* aram-407-fw: errors on the module's serial line. One alone ends nothing but the mic's key-up; the module's link line
 * with one byte wrong or lost is still read; two together, or a full ring, end the allow and what it let on the air */
static void keyed_up(const char *l, int m)
{
    static const uint8_t press[] = { 4, 0, 0 };
    fresh();
    line(l);
    frame(CAT_SET_FREQ, F, 8); answer(1);
    if (m == 1) bytes(press, 3);
    else if (m == 0) frame(CAT_PTT, ZERO, 1);
    CHECK(bt.mic_ok == BT_MIC_ALLOWED && keyed == (m == 0) && mic_on == (m == 1), "allowed, keyed by %d", m);
    now += 1000;
    pass();
    kiss_closed = closed = 0;
}
#define ENDED (bt.mic_ok != BT_MIC_ALLOWED && !keyed && !mic_on && closed == 1 && kiss_closed == 1)
static void t_errors(void)
{
    static const char *const l[] = { "+BLE_DISCONNECTED", "+BLE_CONNECTED", "+SPP_DISCONNECTED", "+SPP_CONNECTED" };
    static const uint8_t a5l[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x60, 0x09 }, k[] = { 0xC0, 0x00, 0x11, 0x22 };
    static const uint32_t flag[] = { USART_ISR_FE, USART_ISR_NE };
    for (int j = 0; j < 4; j++)
        for (size_t at = 0; at < strlen(l[j]); at++)
            for (int how = 0; how < 3; how++)              /* a wrong byte, a wrong 0xFF, the byte lost with the next one flagged */
                for (int o = 0; o < 3; o++)                /* behind nothing, a CAT frame's head, a KISS frame's */
                    for (int m = 0; m < 3; m++) {          /* keyed by CAT, not keyed; every byte in a pass of its own */
                        keyed_up(l[j | 1], m == 1 ? 2 : 0);
                        if (o) bytes(o == 1 ? a5l : k, o == 1 ? sizeof a5l : sizeof k);
                        char s[24];
                        const int n = snprintf(s, sizeof s, "%s\r\n", l[j]);
                        for (int i = 0; i < n; i++) {
                            if (how == 2 && i == (int)at) continue;
                            const int bad = i == (int)at + (how == 2);
                            isr((uint8_t)(bad && how == 0 ? s[i] ^ 0x10 : bad && how == 1 ? 0xFF : s[i]), bad ? flag[at & 1] : 0);
                            if (m == 2) pass();
                        }
                        run();
                        /* closed twice when the wrong byte also ends a text line that says DISCONNECT */
                        CHECK(bt.mic_ok != BT_MIC_ALLOWED && !keyed && closed >= 1 && kiss_closed == 1 && bt.link == (j & 1), "%s with byte %u %s (behind %d, keyed %d): allowed %d, CAT key-up %d, closed %d, KISS %d, link %d",
                              l[j], (unsigned)at, how == 2 ? "lost" : "wrong", o, m, bt.mic_ok == BT_MIC_ALLOWED, keyed, closed, kiss_closed, bt.link);
                    }
    /* a good link with a noise byte now and then: nothing ends, keyed or not, and no question comes back */
    for (int m = 0; m < 3; m += 2) {
        keyed_up(l[1], m);
        for (int i = 0; i < 2000; i++) {
            isr(i & 1 ? 0xFF : 'x', flag[i >> 1 & 1]);
            now += BT_ERR_PAIR_MS; pass();
            if (i % 50 == 0) { now += 600; pass(); CHECK(frame(CAT_STATUS, NULL, 0) == 1, "status still answered"); }
        }
        CHECK(bt.mic_ok == BT_MIC_ALLOWED && keyed == (m == 0) && bt.link && !closed && !kiss_closed,
              "2000 single errors, keyed by %d: allowed %d, keyed %d, closed %d", m, bt.mic_ok == BT_MIC_ALLOWED, keyed, closed);
        now += 600; pass();
        CHECK(frame(CAT_SET_FREQ, F, 8) == 1, "and the program still sets the radio");
    }
    /* the mic's own key-up ends at one: its release has no check sum, and may be the byte that was hit */
    keyed_up(l[1], 1);
    isr(0xFF, USART_ISR_FE); run();
    CHECK(!mic_on, "one error ends the mic's key-up");
    /* two together: a line no one can read */
    for (int m = 0; m < 3; m++)
        for (uint32_t gap = 0; gap <= BT_ERR_PAIR_MS; gap++) {
            keyed_up(l[1], m == 1 ? 2 : m);
            isr(0xFF, USART_ISR_FE);
            if (gap & 1) pass();
            now += gap;
            isr(0xFF, USART_ISR_NE); run();
            if (gap < BT_ERR_PAIR_MS) CHECK(ENDED, "two errors %u ms apart, keyed by %d: allowed %d, keyed %d, closed %d", (unsigned)gap, m, bt.mic_ok == BT_MIC_ALLOWED, keyed, closed);
            else CHECK(bt.mic_ok == BT_MIC_ALLOWED && !closed, "two errors %u ms apart are two single ones", (unsigned)gap);
        }
    /* a full ring: what was lost isn't known, so it may have been the line; one byte short of full loses nothing */
    for (int m = 0; m < 3; m += 2)
        for (unsigned n = BT_RX_SIZE - 1u; n <= BT_RX_SIZE + 40u; n += 1u + (n >= BT_RX_SIZE) * 39u) {
            keyed_up(l[1], m);
            for (unsigned i = 0; i < n; i++) isr('x', 0);
            run();
            if (n < BT_RX_SIZE) CHECK(bt.mic_ok == BT_MIC_ALLOWED && keyed == (m == 0) && !closed, "%u bytes fit: nothing ends", n);
            else CHECK(ENDED, "%u bytes in a ring for %u, keyed by %d: allowed %d, keyed %d, closed %d", n, BT_RX_SIZE - 1u, m, bt.mic_ok == BT_MIC_ALLOWED, keyed, closed);
        }
}

/* FT-817 bytes have no way in from Bluetooth: btmod drops them, so there is nothing to hold */
static void t_ft817(void)
{
    static const uint8_t on[5] = { 0, 0, 0, 0, 0x08 }, f[5] = { 0x01, 0x40, 0x74, 0x00, 0x01 };
    fresh();
    bt.mic_ok = BT_MIC_ALLOWED;
    hits = 0;
    const uint32_t n = bt_in;
    bytes(on, 5); bytes(f, 5);
    CHECK(hits == 0 && bt_in == n && !mic_on, "FT-817 commands on Bluetooth reach nothing, allowed or not");
}

/* tx-timer-long: how long the mic's PTT stays keyed with the TX timer at v: a longer one never passes btmod's 3 min */
static uint32_t mic_held(uint8_t v)
{
    static const uint8_t press[] = { 4, 0, 0 };
    fresh();
    pmr171_tot_timer = v;
    started = 0;
    pass();                             /* the glue's own start, which reads the timer */
    line("+SPP_CONNECTED");
    frame(CAT_SET_FREQ, F, 8); answer(1);
    bytes(press, 3);
    CHECK(mic_on, "TX timer %u: the mic didn't key", v);
    const uint32_t t0 = now;
    while (mic_on && now - t0 < 700000u) { now += 100; pass(); }
    pmr171_tot_timer = 0;
    fresh();
    return now - 1000u - t0;            /* fresh() lets a second go by */
}
static void t_mic_timer(void)
{
    static const struct { uint8_t v; uint32_t s; } c[] = { { 40, 40 }, { TXPR_TOT_MAX, 60 }, { TXPR_TOT_2MIN, 120 }, { TXPR_TOT_3MIN, 180 },
                                                           { TXPR_TOT_5MIN, 180 }, { TXPR_TOT_10MIN, 180 }, { TXPR_TOT_OFF, 180 } };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const uint32_t ms = mic_held(c[i].v);
        CHECK(ms >= c[i].s * 1000u && ms <= c[i].s * 1000u + 200u, "TX timer %u: the mic keyed %u ms, not %u s", c[i].v, (unsigned)ms, (unsigned)c[i].s);
    }
}

/* cat-unkey-3: 5 s with no frame of ours on Bluetooth end the session there and a CAT key-up that came on it */
static void t_silent(void)
{
    fresh();
    line("+BLE_CONNECTED\r\n");
    frame(CAT_PTT, ZERO, 1); answer(1); frame(CAT_PTT, ZERO, 1);
    CHECK(keyed, "keyed over Bluetooth");
    ports[1].link.hello = 1;
    bt_rx_ms = now;
    silent_n = 0; silent_port = -1;
    now += 4999u; pass();
    CHECK(keyed && silent_n == 0, "4.999 s: on");
    now += 1u; pass();
    CHECK(!keyed && silent_n == 1 && silent_port == 1, "5 s of silence end the CAT key-up of the same link (%d, %d)", silent_n, silent_port);
    ports[1].link.hello = 0;
}
/* cat-unkey-3: a PTT off behind a stock frame cut short acts as it comes, not lost in the frame */
static void t_cut(void)
{
    static const uint8_t off[1] = { 1 };
    uint8_t f[CAT_MAX_FRAME], s[CAT_MAX_FRAME];
    const size_t n = cat_frame_build(f, CAT_SET_FREQ, F, 8), sn = cat_frame_build(s, CAT_PTT, off, 1);
    for (size_t cut = 1; cut < n; cut++) {
        fresh();
        line("+BLE_CONNECTED\r\n");
        frame(CAT_PTT, ZERO, 1); answer(1); frame(CAT_PTT, ZERO, 1);
        CHECK(keyed, "cut %zu: keyed", cut);
        bytes(f, cut);
        bytes(s, sn);
        CHECK(!keyed, "a PTT off behind a frame cut at %zu", cut);
        now += 1000u; pass();
        line("+BLE_DISCONNECTED\r\n");
    }
}

int main(void)
{
    t_silent(); t_cut();
    t_mic_timer();
    t_ask(); t_words(); t_refuse(); t_kiss(); t_kiss_settings(); t_kiss_left(); t_lines(); t_behind(); t_stop(); t_other_ports(); t_kinds(); t_ft817(); t_errors();
    printf("btcat: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
