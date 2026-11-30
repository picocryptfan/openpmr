/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/btmod on a fake UART, a fake expander and a fake TX path. */
#include <stdio.h>
#include <string.h>
#include "kissport.h"
#include "btmod.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char sent[64][48]; static int nsent;
static uint32_t bauds[16]; static int nbaud;
static struct { unsigned exp; uint16_t mask, value; } routes[16]; static int nroute;
static int check_result, ptt_on, ptt_calls, op_in, op_n, cat_in, cat_n;
static uint8_t op_got[64], cat_got[64];

static int f_send(void *u, const char *c) { (void)u; snprintf(sent[nsent++ & 63], 48, "%s", c); return 0; }
static void f_baud(void *u, uint32_t b) { (void)u; bauds[nbaud++ & 15] = b; }
static int f_route(void *u, unsigned e, uint16_t m, uint16_t v)
{ (void)u; routes[nroute & 15].exp = e; routes[nroute & 15].mask = m; routes[nroute++ & 15].value = v; return 0; }
static int f_check(void *u) { (void)u; return check_result; }
static void f_ptt(void *u, int on) { (void)u; ptt_on = on; ptt_calls++; }
/* fakes of the two decoders: our frame is 8 bytes, an A5 frame 6 */
static int f_op(void *u, uint8_t b) { (void)u; op_got[op_n++ & 63] = b; return ++op_in < 8 ? 1 : (op_in = 0); }
static int f_cat(void *u, uint8_t b) { (void)u; cat_got[cat_n++ & 63] = b; return ++cat_in < 6 ? 1 : (cat_in = 0); }
static int tx_refuse;          /* the radio refuses the key-up, or TX ends */
static int f_intx(void *u) { (void)u; return ptt_on && !tx_refuse; }
static struct kiss_port KP;
static int kiss_frames; static size_t kiss_len;
static void f_kframe(void *u, const uint8_t *f, size_t n) { (void)u; (void)f; kiss_frames++; kiss_len = n; }
static int f_kiss(void *u, uint8_t b) { (void)u; return kiss_port_take(&KP, false, b, 0, f_kframe, NULL); }
static const bt_ops_t ops = { f_send, f_baud, f_route, f_check, f_ptt, f_op, f_cat, NULL, f_intx, f_kiss };

static bt_t bt; static uint32_t now;
static void reset(uint8_t model)
{
    nsent = nbaud = nroute = ptt_on = ptt_calls = op_in = op_n = cat_in = cat_n = 0;
    check_result = 0; now = 0;
    bt_init(&bt, &ops, bt_model_for(model, 1), BT_VOL_DEFAULT, BT_MIC_DEFAULT, BT_MUSIC_DEFAULT, 0);
}
static void reply(const char *s) { bt_rx(&bt, (const uint8_t *)s, (uint32_t)strlen(s), now); bt_poll(&bt, now); }
static void wait_ms(uint32_t ms) { now += ms; bt_poll(&bt, now); }
#ifndef PMR171_RX_ONLY
static void allow(void)        /* a press asks; the owner allows on the drawn prompt */
{
    static const uint8_t p[] = { 0x04, 0x00, 0x00 };
    bt_rx(&bt, p, 3, now); bt_mic_shown(&bt, now);
    now += BT_MIC_GUARD_MS; bt_mic_answer(&bt, 1, now, 0, now);
}
#endif
static void expect(const char *const *want, int n, const char *what)
{
    CHECK(nsent == n, "%s: %d commands, want %d", what, nsent, n);
    for (int i = 0; i < n && i < nsent; i++)
        CHECK(strcmp(sent[i], want[i]) == 0, "%s %d: %s, want %s", what, i, sent[i], want[i]);
}

static void to_ready_b(void)
{
    reset(6); bt_poll(&bt, now); wait_ms(BT_REPLY_MS); reply("+BAUD=8\r\n");
    reply("+NAMA=PMR-171-BT\r\n");
    for (int i = 0; i < 5; i++) reply("OK\r\n");
}

int main(void)
{
    /* table: by model, names, the PMR-171's route */
    CHECK(bt_model_for(6, 1) && strcmp(bt_model_for(6, 1)->name, "PMR-171-BT") == 0, "PMR-171 row");
    CHECK(bt_model_for(3, 2) && strcmp(bt_model_for(3, 2)->name, "TBR-119-BT") == 0, "TBR-119 row");
    CHECK(bt_model_for(9, 1) == NULL, "no row for model 9");

    /* family A: query then write, CA mapped x 2, the UUIDs */
    reset(6);
    CHECK(nroute == 2 && routes[0].exp == 0 && routes[0].mask == 0x4100 && routes[0].value == 0x4000
          && routes[1].exp == 2 && routes[1].mask == 0x1800 && routes[1].value == 0x1800, "route out at boot");
    bt_poll(&bt, now);
    CHECK(nbaud == 1 && bauds[0] == 115200u, "115200 first");
    reply("QV1.2\r\n");
    CHECK(bt_family(&bt) == BT_FAM_A, "family A");
    reply("OTHER-NAME\r\n");              /* not the name: waits out the query */
    CHECK(nsent == 2, "a query waits for its value or the time-out");
    wait_ms(BT_REPLY_MS);
    reply("OK\r\n"); reply("PMR-171-BT\r\n"); reply("OK\r\n"); reply("OK\r\n");
    reply("FFF0\r\n"); wait_ms(BT_REPLY_MS); reply("OK\r\n"); reply("FFF2\r\n");
    {
        static const char *const w[] = { "AT+QV", "AT+TD", "AT+BDPMR-171-BT", "AT+TM", "AT+CA10", "AT+BG0",
                                         "AT+T6", "AT+T7", "AT+U1FFF1", "AT+T8" };
        expect(w, 10, "family A");
    }
    bt_set_volume(&bt, 15); wait_ms(1);
    CHECK(nsent == 11 && strcmp(sent[10], "AT+CA30") == 0, "A volume 15 is CA30: %s", sent[10]);
    bt_set_mic(&bt, 3); reply("OK\r\n"); wait_ms(1);
    CHECK(nsent == 11, "A has no mic command");

    /* family B */
    reset(6); bt_poll(&bt, now); wait_ms(BT_REPLY_MS); reply("+BAUD=8\r\n");
    CHECK(bt_family(&bt) == BT_FAM_B, "family B");
    wait_ms(BT_REPLY_MS);                 /* name query: no reply */
    for (int i = 0; i < 7; i++) reply("OK\r\n");
    {
        static const char *const w[] = { "AT+QV", "AT+BAUD", "AT+NAMA", "AT+NAMEPMR-171-BT", "AT+NAMAPMR-171-BT",
                                         "AT+CALEN1", "AT+VOLUME5", "AT+SING", "AT+MICVL5", "AT+RST" };
        expect(w, 10, "family B");
    }
    bt_set_volume(&bt, 7); wait_ms(1); reply("OK\r\n"); bt_set_mic(&bt, 3); wait_ms(1);
    CHECK(nsent == 12 && strcmp(sent[10], "AT+VOLUME7") == 0 && strcmp(sent[11], "AT+MICVL3") == 0, "B settings");

    /* B with the name already set: no writes of it */
    to_ready_b();
    CHECK(nsent == 8 && strcmp(sent[3], "AT+CALEN1") == 0, "B name kept: %s", sent[3]);

    /* recovery at 9600 */
    reset(6); bt_poll(&bt, now); wait_ms(BT_REPLY_MS); wait_ms(BT_REPLY_MS);
    CHECK(nbaud == 2 && bauds[1] == 9600u && strcmp(sent[2], "AT+BAUD8") == 0, "BAUD8 at 9600");
    reply("OK\r\n");
    CHECK(bt_family(&bt) == BT_FAM_MOVED && bauds[2] == 115200u, "moved");
    wait_ms(BT_REPLY_MS * 4);
    CHECK(nsent == 3, "no set-up after the move");

    /* not detected: three cycles, then nothing */
    reset(6); bt_poll(&bt, now);
    for (int i = 0; i < 20; i++) wait_ms(BT_REPLY_MS);
    CHECK(bt_family(&bt) == BT_FAM_NONE && nsent == 9, "not detected after 9 commands: %d", nsent);
    CHECK(bt_music(&bt, 1) == -1, "no MUSIC without a module");
    nroute = 0;
    CHECK(bt_music(&bt, 0) == 0 && nroute == 2 && routes[0].value == 0x4000 && nsent == 9,
          "close with no module: route out, nothing sent");

    /* serial entry: ours, A5 and the module interleaved */
    to_ready_b(); nsent = 0;
    {
        static const uint8_t s[] = { 0xC3, 0x5A, 0x00, 0xA5, 0x01, 0x02, 0x03, 0x04,
                                     0xA5, 0xA5, 0xC3, 0x5A, 0x05, 0x06,
                                     'C', 'O', 'N', 'N', 'E', 'C', 'T', 'E', 'D', '\r', '\n',
                                     0x00, 0x7F, 0xA5, 0xA5, 0x04, 0x00, 0x00, 0x09,
                                     0xC3, 0x5A, 0x01, 0x00, 0x02, 0x00, 0x10, 0x20 };
        bt_rx(&bt, s, sizeof s, now);
        CHECK(op_n == 16 && op_got[3] == 0xA5 && op_got[8] == 0xC3, "ours took 16 bytes: %d", op_n);
        CHECK(cat_n == 12 && cat_got[2] == 0xC3 && cat_got[8] == 0x04, "A5 took 12 bytes: %d", cat_n);
        CHECK(bt.link == 1 && ptt_calls == 0, "the module's line, no key from bytes inside a frame");
    }
    {   /* KISS: a FEND outside the other two opens a frame of its own; FENDs inside ours and A5 stay theirs */
        static const uint8_t s[] = { 0xC0, 0x00, 0x82, 0xC3, 0x5A, 0xA5, 0xC0,
                                     0xC3, 0x5A, 0xC0, 0xC0, 0x01, 0x02, 0x03, 0x04,
                                     0xA5, 0xC0, 0x01, 0x02, 0x03, 0x04,
                                     0xC0, 0x00, 0x41, 0xC0, 0xA5, 0x01, 0x02, 0x03, 0x04, 0x05 };
        kiss_port_init(&KP);
        op_n = cat_n = op_in = cat_in = 0;
        bt_rx(&bt, s, sizeof s, now);
        CHECK(kiss_frames == 2 && kiss_len == 1 && KP.heard, "KISS took two frames: %d", kiss_frames);
        CHECK(op_n == 8 && op_got[2] == 0xC0 && cat_n == 12 && cat_got[1] == 0xC0, "ours %d, A5 %d", op_n, cat_n);
    }

    /* mic PTT: the owner's accept first (link-fixes A) */
    {
        static const uint8_t press[] = { 0x04, 0x00, 0x00 }, release[] = { 0x04, 0x00, 0x01 };
#ifdef PMR171_RX_ONLY
        (void)release;
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_calls == 0 && !bt_mic_asking(&bt), "receive-only: a press neither asks nor keys");
        bt.mic_ok = BT_MIC_ALLOWED; bt_rx(&bt, press, 3, now);
        CHECK(ptt_calls == 0 && bt.keyed == 0, "receive-only: no key-up even when allowed");
#else
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_calls == 0 && bt_mic_asking(&bt), "the first press asks and keys nothing");
        CHECK(bt_mic_answer(&bt, 1, now, 0, now) == 1 && bt_mic_asking(&bt), "a key before the drawing answers nothing");
        bt_mic_shown(&bt, now);
        CHECK(bt_mic_answer(&bt, 1, now + BT_MIC_GUARD_MS - 1, 0, now + BT_MIC_GUARD_MS) == 1 && bt_mic_asking(&bt),
              "a press begun inside the guard answers nothing");
        CHECK(bt_mic_answer(&bt, 1, now + BT_MIC_GUARD_MS, 1, now + BT_MIC_GUARD_MS) == 1 && bt_mic_asking(&bt),
              "a held key answers nothing");
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_calls == 0, "presses while asked key nothing");
        wait_ms(BT_MIC_GUARD_MS);
        CHECK(bt_mic_answer(&bt, 1, now, 0, now) == 1 && !bt_mic_asking(&bt) && ptt_calls == 0, "allowing keys nothing");
        CHECK(bt_mic_answer(&bt, 0, now, 0, now) == 0, "no prompt: the key is not spent");
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_on == 1 && ptt_calls == 1, "a press after the accept keys");
        bt_rx(&bt, release, 3, now);
        CHECK(ptt_on == 0 && ptt_calls == 2, "release unkeys");
        check_result = 1;
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_calls == 2 && ptt_on == 0, "a refused check never keys");
        check_result = 0;
        bt_rx(&bt, press, 3, now); wait_ms(BT_TOT_CAP_MS - 1);
        CHECK(ptt_on == 1, "keyed inside the time-out");
        wait_ms(1);
        CHECK(ptt_on == 0, "no release within the time-out unkeys");
        /* E: a refused key-up, or TX ended, clears the mic PTT */
        tx_refuse = 1; bt_rx(&bt, press, 3, now); wait_ms(BT_TX_WAIT_MS - 1);
        CHECK(bt.keyed == 1, "waits for TX");
        wait_ms(1);
        CHECK(bt.keyed == 0 && ptt_on == 0, "a key-up not seen in TX clears the mic PTT");
        tx_refuse = 0; bt_rx(&bt, press, 3, now); wait_ms(10);
        CHECK(bt.keyed == 1 && bt.saw_tx == 1, "in TX");
        tx_refuse = 1; wait_ms(1); tx_refuse = 0;
        CHECK(bt.keyed == 0 && ptt_on == 0, "TX ended by a protection clears the mic PTT");
        /* split-fixes, send-review-2 note 8: a release inside a KISS, our or an A5 frame still unkeys;
         * a press inside one keys nothing (data can hold the same bytes) */
        {
            static const uint8_t k_open[] = { 0xC0, 0x00, 0x82 }, k_close[] = { 0xC0 };
            static const uint8_t o_open[] = { 0xC3, 0x5A }, o_close[] = { 0, 0, 0 };
            static const uint8_t c_open[] = { 0xA5, 0xA5 }, c_close[] = { 0 };
            const uint8_t *opens[] = { k_open, o_open, c_open }, *closes[] = { k_close, o_close, c_close };
            const uint32_t on[] = { 3, 2, 2 }, cn[] = { 1, 3, 1 };
            const char *names[] = { "KISS", "ours", "A5" };
            for (int i = 0; i < 3; i++) {
                bt_rx(&bt, press, 3, now); wait_ms(10);
                CHECK(bt.keyed == 1 && ptt_on == 1, "%s: keyed", names[i]);
                bt_rx(&bt, opens[i], on[i], now); wait_ms(10);
                CHECK(bt.split != 0, "%s: the frame is open", names[i]);
                bt_rx(&bt, release, 3, now);
                CHECK(bt.keyed == 0 && ptt_on == 0, "%s: a release inside the frame unkeys", names[i]);
                bt_rx(&bt, closes[i], cn[i], now); wait_ms(10);
                CHECK(bt.split == 0, "%s: the frame closed", names[i]);
            }
            const int calls = ptt_calls, kf = kiss_frames;
            bt_rx(&bt, k_open, 3, now); bt_rx(&bt, press, 3, now); bt_rx(&bt, k_close, 1, now); wait_ms(10);
            CHECK(ptt_calls == calls && bt.keyed == 0 && kiss_frames == kf + 1, "a press inside a KISS frame keys nothing");
            bt_rx(&bt, press, 3, now); wait_ms(10);
            bt_rx(&bt, k_open, 3, now); bt_rx(&bt, (const uint8_t[]){ 0x04, 0x00 }, 2, now); wait_ms(BT_MIC_IDLE_MS);
            bt_rx(&bt, (const uint8_t[]){ 0x01 }, 1, now);
            CHECK(bt.keyed == 1, "a release split by a gap is no release");
            bt_rx(&bt, release, 3, now); bt_rx(&bt, k_close, 1, now);
            CHECK(bt.keyed == 0 && bt.split == 0, "unkeyed, the frame closed");
        }
        /* B: each sign of a gone link unkeys, and the next press asks again */
        bt_rx(&bt, press, 3, now); reply("DISCONNECTED\r\n");
        CHECK(ptt_on == 0 && bt.link == 0 && bt.mic_ok == BT_MIC_ASK, "the DISCONNECT line unkeys");
        reply("CONNECTED\r\n"); allow(); bt_rx(&bt, press, 3, now);
        CHECK(ptt_on == 1, "allowed again after the reconnection");
        reply("CONNECTED\r\n");
        CHECK(ptt_on == 0 && bt.mic_ok == BT_MIC_ASK, "a new connection unkeys and resets the accept");
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_on == 0 && bt_mic_asking(&bt), "reset on reconnect: the press asks");
        reply("CONNECTED\r\n");
        CHECK(!bt_mic_asking(&bt), "a new connection takes the prompt down");
        bt_rx(&bt, press, 3, now); bt_mic_shown(&bt, now); now += BT_MIC_GUARD_MS;
        CHECK(bt_mic_answer(&bt, 0, now, 0, now) == 1 && !bt_mic_asking(&bt), "refused");
        bt_rx(&bt, press, 3, now);
        CHECK(ptt_on == 0 && !bt_mic_asking(&bt), "a press inside the refusal window asks nothing");
        wait_ms(BT_MIC_REFUSE_MS); bt_rx(&bt, press, 3, now);
        CHECK(ptt_on == 0 && bt_mic_asking(&bt), "after the window a press asks again");
        wait_ms(BT_MIC_PROMPT_MS - 1);
        CHECK(bt_mic_asking(&bt), "the prompt waits 60 s");
        wait_ms(1);
        CHECK(!bt_mic_asking(&bt) && ptt_on == 0, "an unanswered prompt refuses");
        wait_ms(BT_MIC_REFUSE_MS); allow(); bt_rx(&bt, press, 3, now); bt_link_lost(&bt);
        CHECK(ptt_on == 0 && bt.mic_ok == BT_MIC_ASK, "the glue's link drop (line errors) unkeys");
        allow(); bt_rx(&bt, press, 3, now); bt_mic_drop(&bt);
        CHECK(ptt_on == 0 && bt.mic_ok == BT_MIC_ASK, "our port's 5 s silence close unkeys");
        allow(); bt_rx(&bt, press, 2, now); wait_ms(BT_MIC_IDLE_MS); bt_rx(&bt, press + 2, 1, now);
        CHECK(ptt_on == 0, "a split frame left idle is dropped");
#endif
    }

    /* MUSIC on family B */
    to_ready_b(); nsent = 0; nroute = 0;
    CHECK(bt_music(&bt, 1) == 0 && nroute == 2 && routes[0].value == 0x0100 && routes[1].value == 0, "open: route in");
    wait_ms(1);
    CHECK(nsent == 1 && strcmp(sent[0], "AT+VOLUME15") == 0, "open: MUSIC volume");
    reply("OK\r\n"); nroute = 0;
    CHECK(bt_music(&bt, 0) == 0 && nroute == 2 && routes[0].value == 0x4000 && routes[1].value == 0x1800, "close: route out");
    wait_ms(1); reply("OK\r\n");
    CHECK(nsent == 3 && strcmp(sent[1], "AT+DISC") == 0 && strcmp(sent[2], "AT+VOLUME5") == 0, "close: stop, then volume");
    /* no route on a model not read yet */
    reset(3); nroute = 0;
    CHECK(bt_music(&bt, 1) == -1 && nroute == 0, "no route on the TBR-119 yet");

    printf("btmod: %d failed\n", fails);
    return fails != 0;
}
