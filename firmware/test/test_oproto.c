/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for oproto: every message type framed, decoded and framed again to
 * the same bytes; the decoder on a truncated frame, a bad CRC, a length past the
 * maximum and garbage around good frames; the link's gates (hello first,
 * listen-only, unknown type), stock A5 A5 bytes left alone, the PTT keep-alive
 * at its time and not before, the reducer at both ends of its range, the
 * Bluetooth budget, and the shared vectors (firmware/oproto/vectors.json).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oproto.h"
#include "oprxaudio.h"

#ifndef VECTORS
#define VECTORS "oproto/vectors.json"
#endif

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* frames a decoder found */
struct got { int n; uint8_t type[64], seq[64]; uint16_t len[64]; uint8_t pay[64][OPROTO_PAYLOAD_MAX]; };
static void on_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    struct got *g = ctx;
    if (g->n >= 64) return;
    g->type[g->n] = type; g->seq[g->n] = seq; g->len[g->n] = len;
    memcpy(g->pay[g->n], p, len);
    g->n++;
}
static struct got G, S;

static void feed(struct oproto_dec *d, const uint8_t *p, size_t n, uint32_t t, struct got *g)
{
    for (size_t i = 0; i < n; i++) oproto_dec_feed(d, p[i], t, on_frame, g);
}

/* the app behind a test link: what it sent, what reached it */
struct app { uint8_t sent[8192]; size_t sn; int msgs; uint8_t last_type, last_seq; int drops; uint8_t drop_reason; };
static struct app A;
static void app_send(void *ctx, const uint8_t *f, size_t n)
{
    struct app *a = ctx;
    if (a->sn + n <= sizeof a->sent) { memcpy(a->sent + a->sn, f, n); a->sn += n; }
}
static void app_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)l;
    struct app *a = ctx;
    a->msgs++; a->last_type = m->type; a->last_seq = seq;
}
static void app_drop(void *ctx, struct oproto_link *l, uint8_t reason)
{
    (void)l;
    struct app *a = ctx;
    a->drops++; a->drop_reason = reason;
}
static const struct oproto_handlers H = { app_send, app_msg, app_drop, NULL, NULL };
static int store_chs2;                   /* store-v3-fix-3: the radio's store state for HELLO_ACK bit 30 */
static uint32_t app_caps(void *ctx, uint32_t caps) { (void)ctx; return store_chs2 ? caps | OPROTO_CAP_CHS2 : caps & ~OPROTO_CAP_CHS2; }
static const struct oproto_handlers HC = { app_send, app_msg, app_drop, NULL, app_caps };

/* what the link sent, as frames */
static void sent_frames(void)
{
    struct oproto_dec d;
    oproto_dec_init(&d);
    memset(&S, 0, sizeof S);
    feed(&d, A.sent, A.sn, 0, &S);
    A.sn = 0;
}

static size_t frame(uint8_t type, uint8_t seq, const struct oproto_msg *src, uint8_t *out)
{
    struct oproto_msg m = *src;
    m.type = type;
    return oproto_frame_msg(&m, seq, out, OPROTO_FRAME_MAX);
}

static void client(struct oproto_link *l, const struct oproto_msg *m, uint8_t seq, uint32_t t)
{
    uint8_t f[OPROTO_FRAME_MAX];
    size_t n = oproto_frame_msg(m, seq, f, sizeof f);
    CHECK(n > 0, "client frame of type 0x%02x", m->type);
    oproto_link_rx(l, f, n, t);
}

/* framed, decoded, framed again: the same bytes */
static void roundtrip(const struct oproto_msg *m, uint8_t seq)
{
    uint8_t f[OPROTO_FRAME_MAX], f2[OPROTO_FRAME_MAX];
    struct oproto_dec d;
    struct oproto_msg back;
    size_t n = oproto_frame_msg(m, seq, f, sizeof f);
    CHECK(n >= 8, "type 0x%02x: no frame", m->type);
    oproto_dec_init(&d);
    memset(&G, 0, sizeof G);
    feed(&d, f, n, 0, &G);
    CHECK(G.n == 1 && G.type[0] == m->type && G.seq[0] == seq, "type 0x%02x: decoder found %d", m->type, G.n);
    if (G.n != 1) return;
    CHECK(oproto_msg_decode(G.type[0], G.pay[0], G.len[0], &back) == OPE_OK, "type 0x%02x: payload", m->type);
    CHECK(oproto_frame_msg(&back, seq, f2, sizeof f2) == n && memcmp(f, f2, n) == 0, "type 0x%02x: not the same", m->type);
    CHECK(oproto_type_from(m->type) != 0, "type 0x%02x: no side", m->type);
}

static void t_messages(void)
{
    static const uint8_t name[] = "web app", pts[512] = { 1, 2, 3, 250 }, txt[] = "CQ TEST", adif[] = "<CALL:4>VE1X<EOR>";
    static const uint8_t pcm[960] = { 0x34, 0x12 };
    struct oproto_msg m;
#define M(T) memset(&m, 0, sizeof m); m.type = (T)
    M(OP_HELLO); m.u.hello.major = 1; m.u.hello.max_payload = 1024; m.u.hello.name_len = 7; m.u.hello.name = name; roundtrip(&m, 1);
    M(OP_HELLO_ACK); m.u.hello_ack.major = 1; m.u.hello_ack.max_payload = 1024; m.u.hello_ack.model = 6; m.u.hello_ack.caps = 0x1FF; roundtrip(&m, 1);
    {   /* 1.3: HELLO_ACK's release name after the 1.2 fields, absent from older radios */
        static const uint8_t rel[] = "1.0-beta1";
        uint8_t rb[64]; struct oproto_msg rd;
        memset(&m, 0, sizeof m); m.type = OP_HELLO_ACK; m.u.hello_ack.major = 1; m.u.hello_ack.name_len = 9; m.u.hello_ack.name = rel;
        int rn = oproto_msg_encode(&m, rb, sizeof rb);
        CHECK(rn == 21 && rb[11] == 9 && oproto_msg_decode(OP_HELLO_ACK, rb, (size_t)rn, &rd) == 0 && rd.u.hello_ack.name_len == 9
              && rd.u.hello_ack.name && !memcmp(rd.u.hello_ack.name, rel, 9), "HELLO_ACK release name");
        CHECK(oproto_msg_decode(OP_HELLO_ACK, rb, 11, &rd) == 0 && !rd.u.hello_ack.name && !rd.u.hello_ack.name_len, "HELLO_ACK of a 1.2 radio: no name");
        CHECK(oproto_msg_decode(OP_HELLO_ACK, rb, 15, &rd) != 0, "HELLO_ACK release name cut short");
        m.u.hello_ack.name_len = 33; CHECK(oproto_msg_encode(&m, rb, sizeof rb) < 0, "HELLO_ACK release name too long");
        m.u.hello_ack.name = NULL; m.u.hello_ack.name_len = 0; CHECK(oproto_msg_encode(&m, rb, sizeof rb) == 11, "HELLO_ACK with no name: the 1.2 layout");
    }
    M(OP_BYE); roundtrip(&m, 2);
    M(OP_PING); m.u.ping.token = 0xDEADBEEFu; roundtrip(&m, 3);
    M(OP_PONG); m.u.ping.token = 7; roundtrip(&m, 3);
    M(OP_ERROR); m.u.error.code = 1; m.u.error.about_type = 0x7F; m.u.error.about_seq = 9; roundtrip(&m, 9);
    M(OP_CONTROL); m.u.control.want = 1; roundtrip(&m, 4);
    M(OP_ACCESS); m.u.access.access = 2; m.u.access.reason = 1; roundtrip(&m, 0);
    M(OP_STATE_GET); roundtrip(&m, 5);
    M(OP_STATE); m.u.state.power_step = 30; m.u.state.rit_hz = 100; m.u.state.step_top = 30; m.u.state.step_fm_top = 25;
    {   /* steps-30-fix-4 (#214 review point 7): the glue's STATE room is the longest STATE */
        uint8_t f[OPROTO_FRAME_MAX];
        const size_t n = oproto_frame_msg(&m, 9, f, sizeof f);
        CHECK(n == OPROTO_HEADER + 2u + OPROTO_STATE_MAX, "STATE frame %u bytes", (unsigned)n);
        roundtrip(&m, 9);
    }
    M(OP_STATE); m.u.state.rx_hz = 14074000u; m.u.state.tx_hz = 14074000u; m.u.state.mode = 7; m.u.state.filter_hz = 3000; m.u.state.power_dw = 50; roundtrip(&m, 5);
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_MODE | OPROTO_SET_POWER; m.u.state_set.v.rx_hz = 7074000u; m.u.state_set.v.mode = 6; m.u.state_set.v.power_dw = 100; roundtrip(&m, 6);
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_ALL; m.u.state_set.v.tx_hz = 1; m.u.state_set.v.filter_hz = 2400; roundtrip(&m, 6);
    /* power-steps (1.6): STATE's step at the end, only when nonzero; STATE_SET bit 5 */
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_STEP; m.u.state_set.v.power_step = 7; roundtrip(&m, 6);
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_BY; m.u.state_set.v.rx_hz = 7; m.u.state_set.by = OPROTO_BY_DIAL; roundtrip(&m, 6);
    M(OP_STATE); m.u.state.power_dw = 50; m.u.state.power_step = 15; roundtrip(&m, 6);
    {
        uint8_t g[64]; struct oproto_msg a, b;
        memset(&a, 0, sizeof a); a.type = OP_STATE; a.u.state.power_dw = 50;
        const int n0 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        a.u.state.power_step = 15;
        const int n1 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        CHECK(n0 > 0 && n1 == n0 + 1, "STATE: the step adds one byte, none when 0");
        memset(&b, 0, sizeof b);
        CHECK(oproto_msg_decode(OP_STATE, g + 6, (size_t)(n1 - 8), &b) == OPE_OK && b.u.state.power_step == 15 && b.u.state.power_dw == 50,
              "STATE: the step read back");
        a.u.state.power_step = 0; a.u.state.rit_hz = -340; a.u.state.xit_hz = 1200;   /* vfo-keep */
        const int n2 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        CHECK(n2 == n0 + 5, "STATE: RIT and XIT add the step byte and four");
        memset(&b, 0, sizeof b);
        CHECK(oproto_msg_decode(OP_STATE, g + 6, (size_t)(n2 - 8), &b) == OPE_OK && b.u.state.rit_hz == -340 && b.u.state.xit_hz == 1200
              && b.u.state.power_step == 0, "STATE: RIT and XIT read back");
        a.u.state.rit_hz = 0; a.u.state.xit_hz = 0;
        CHECK((int)oproto_frame_msg(&a, 0, g, sizeof g) == n0, "STATE: none when both are 0");
        a.u.state.power_step = 28; a.u.state.step_top = 30; a.u.state.step_fm_top = 25;   /* steps-30-fix */
        const int n3 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        CHECK(n3 == n0 + 7, "STATE: the step tops add the step, RIT, XIT and two");
        memset(&b, 0, sizeof b);
        CHECK(oproto_msg_decode(OP_STATE, g + 6, (size_t)(n3 - 8), &b) == OPE_OK && b.u.state.power_step == 28
              && b.u.state.step_top == 30 && b.u.state.step_fm_top == 25 && b.u.state.rit_hz == 0, "STATE: the step tops read back");
        a.u.state.drive_dw = 30; a.u.state.top_dw = 145;   /* watts-app: the watts in use and the band's most */
        const int n5 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        CHECK(n5 == n3 + 4, "STATE: the two watts add four");
        memset(&b, 0, sizeof b);
        CHECK(oproto_msg_decode(OP_STATE, g + 6, (size_t)(n5 - 8), &b) == OPE_OK && b.u.state.drive_dw == 30
              && b.u.state.top_dw == 145 && b.u.state.step_fm_top == 25, "STATE: the two watts read back");
        CHECK(b.u.state.trip_dw == 0 && b.u.state.tune_dw == 0, "STATE: no limits from a radio that knows none");
        a.u.state.trip_dw = 0; a.u.state.tune_dw = 24;     /* the auto tune's alone, then both, with no watts known */
        CHECK((int)oproto_frame_msg(&a, 0, g, sizeof g) == n5 + 4, "STATE: one limit adds four");
        a.u.state.drive_dw = 0; a.u.state.top_dw = 0; a.u.state.trip_dw = 13;
        const int n6 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        memset(&b, 0, sizeof b);
        CHECK(n6 == n5 + 4 && oproto_msg_decode(OP_STATE, g + 6, (size_t)(n6 - 8), &b) == OPE_OK && b.u.state.drive_dw == 0
              && b.u.state.top_dw == 0 && b.u.state.trip_dw == 13 && b.u.state.tune_dw == 24, "STATE: the two limits read back");
        a.u.state.flags = 9u | OPROTO_STATE_ABOUT;         /* watts-join: "about", beside the other flags, no longer */
        CHECK((int)oproto_frame_msg(&a, 0, g, sizeof g) == n6 && oproto_msg_decode(OP_STATE, g + 6, (size_t)(n6 - 8), &b) == OPE_OK
              && b.u.state.flags == 0x49u, "STATE: the about flag read back");
        a.u.state.held = OPROTO_HELD_HEAT; a.u.state.held_c = 52;      /* full-power: why the power is held, last, with no limits known too */
        for (int k = 0; k < 2; k++) {
            const int m = (int)oproto_frame_msg(&a, 0, g, sizeof g);
            struct oproto_msg q;
            memset(&q, 0, sizeof q);
            CHECK(m > 8 && oproto_msg_decode(OP_STATE, g + 6, (size_t)(m - 8), &q) == OPE_OK && q.u.state.held == OPROTO_HELD_HEAT && q.u.state.held_c == 52
                  && q.u.state.trip_dw == a.u.state.trip_dw && q.u.state.tune_dw == a.u.state.tune_dw, "STATE: held, and the PA's degrees");
            a.u.state.trip_dw = 0; a.u.state.tune_dw = 0;
        }
        a.u.state.held = 0; a.u.state.held_c = 0;
        a.u.state.tune_dw = 24;
        a.u.state.step_top = 0; a.u.state.step_fm_top = 0;
        CHECK((int)oproto_frame_msg(&a, 0, g, sizeof g) == n1, "STATE: no watts without the tops before them");
        a.u.state.trip_dw = 0; a.u.state.tune_dw = 0;
        const int n4 = (int)oproto_frame_msg(&a, 0, g, sizeof g);
        memset(&b, 0, sizeof b);
        CHECK(n4 == n1 && oproto_msg_decode(OP_STATE, g + 6, (size_t)(n4 - 8), &b) == OPE_OK && b.u.state.step_top == 0,
              "STATE: none from an older radio");
        a.u.state.power_step = 0;
    }
    M(OP_TX_STATE); m.u.tx_state.band = 1; m.u.tx_state.pins = 0x82; m.u.tx_state.dac1 = 4095; m.u.tx_state.dac2 = 200;
    m.u.tx_state.factor_x1000 = 1234; m.u.tx_state.fwd_dw = 243; m.u.tx_state.rev_dw = 7; m.u.tx_state.swr_x100 = 141;
    m.u.tx_state.pa_temp_x10 = -50; m.u.tx_state.supply_mv = 13800; m.u.tx_state.tx_hz = 145500000u; m.u.tx_state.mode = 5;
    m.u.tx_state.watt_limit = 6; roundtrip(&m, 0);   /* power-limit */
    /* tx-review-3 finding 7: TX_STATE's watts, NaN and negatives 0 */
    CHECK(oproto_x10(24.37f) == 243u && oproto_x10(-1.0f) == 0u && oproto_x10(0.0f / 0.0f) == 0u
          && oproto_x10(1e9f) == 65535u && oproto_x10(6553.4f) == 65534u, "TX_STATE's watts clamped");
    {   /* the wire: 24 bytes after the header, little-endian, in the documented order */
        uint8_t f[64]; int n = oproto_msg_encode(&m, f, sizeof f);
        CHECK(n == 24 && f[0] == 1 && f[1] == 0x82 && f[2] == 0xFF && f[3] == 0x0F && f[18] == 0x60 && f[23] == 6,
              "TX_STATE: 24 bytes in order (%d)", n);
    }
    M(OP_METERS); m.u.meters.signal_dbm_x10 = -1234; m.u.meters.swr_x100 = 150; m.u.meters.battery_mv = 12100; m.u.meters.pa_temp_x10 = -50; roundtrip(&m, 0);
    M(OP_SUBSCRIBE); m.u.sub.stream = OPS_SPECTRUM; m.u.sub.rate = 10; m.u.sub.points = 512; roundtrip(&m, 7);
    M(OP_SUBSCRIBED); m.u.sub.stream = OPS_SPECTRUM; m.u.sub.rate = 10; m.u.sub.points = 256; roundtrip(&m, 7);
    M(OP_PTT); m.u.ptt.on = 1; roundtrip(&m, 8);
    M(OP_PTT_STATE); m.u.ptt_state.reason = 1; m.u.ptt_state.txcheck = 4; roundtrip(&m, 8);
    M(OP_SPECTRUM); m.u.spectrum.frame = 65535; m.u.spectrum.centre_hz = 145500000u; m.u.spectrum.span_hz = 48000; m.u.spectrum.floor_dbm_x10 = -1400; m.u.spectrum.step_x10 = 5; m.u.spectrum.count = 512; m.u.spectrum.points = pts; roundtrip(&m, 0);
    M(OP_TEXT); m.u.text.source = 4; m.u.text.flags = 1; m.u.text.len = 7; m.u.text.text = txt; roundtrip(&m, 0);
    M(OP_TEXT_SEND); m.u.text.source = 1; m.u.text.len = 7; m.u.text.text = txt; roundtrip(&m, 10);
    M(OP_MEM_GET); m.u.mem_get.index = 199; roundtrip(&m, 11);
    M(OP_MEM); m.u.mem.index = 199; m.u.mem.flags = 1; m.u.mem.rx_hz = 146520000u; m.u.mem.mode = 5; m.u.mem.tone_dhz = 1000; m.u.mem.name_len = 7; m.u.mem.name = name; roundtrip(&m, 11);
    M(OP_MEM_SET); m.u.mem.index = 3; m.u.mem.mode = 5; roundtrip(&m, 12);
    M(OP_LOG_GET); m.u.log_get.first = 10; m.u.log_get.count = 5; roundtrip(&m, 13);
    M(OP_LOG_REC); m.u.log_rec.number = 10; m.u.log_rec.len = 17; m.u.log_rec.adif = adif; roundtrip(&m, 13);
    M(OP_LOG_END); m.u.log_end.next = 15; roundtrip(&m, 13);
    M(OP_LOG_ADD); m.u.log_rec.len = 17; m.u.log_rec.adif = adif; roundtrip(&m, 14);
    M(OP_AUDIO); m.u.audio.counter = 9; m.u.audio.format = 1; m.u.audio.len = 960; m.u.audio.samples = pcm; roundtrip(&m, 0);
    /* past the maximum or out of range: no frame */
    uint8_t f[OPROTO_FRAME_MAX];
    M(OP_SPECTRUM); m.u.spectrum.count = 513; m.u.spectrum.points = pcm; CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == 0, "513 points framed");
    M(OP_HELLO); m.u.hello.name_len = 33; m.u.hello.name = pcm; CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == 0, "33-byte name framed");
    M(OP_AUDIO); m.u.audio.format = 1; m.u.audio.len = 1022; m.u.audio.samples = pcm; CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == 0, "1025-byte payload framed");
    M(OP_STATE_SET); m.u.state_set.mask = 0x80; CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == 0, "unknown mask bit framed");
    /* short payloads and bad values */
    struct oproto_msg b;
    CHECK(oproto_msg_decode(OP_STATE, f, 13, &b) == OPE_BAD_LENGTH, "STATE of 13 bytes");
    uint8_t set[] = { OPROTO_SET_RX | OPROTO_SET_MODE, 1, 2, 3, 4 };
    CHECK(oproto_msg_decode(OP_STATE_SET, set, sizeof set, &b) == OPE_BAD_LENGTH, "STATE_SET without its mode");
    uint8_t ptt2 = 2;
    CHECK(oproto_msg_decode(OP_PTT, &ptt2, 1, &b) == OPE_BAD_VALUE, "PTT 2");
    uint8_t hello_small[] = { 1, 0, 63, 0, 0 };
    CHECK(oproto_msg_decode(OP_HELLO, hello_small, sizeof hello_small, &b) == OPE_BAD_VALUE, "HELLO max 63");
    uint8_t ext[] = { 1, 9, 9 };   /* a later minor's extra bytes are ignored */
    CHECK(oproto_msg_decode(OP_PTT, ext, sizeof ext, &b) == OPE_OK && b.u.ptt.on == 1, "PTT with extra bytes");
    CHECK(oproto_msg_decode(0x7F, ext, 1, &b) == OPE_UNKNOWN_TYPE, "type 0x7F");
#undef M
}

static void t_decoder(void)
{
    uint8_t a[OPROTO_FRAME_MAX], b[OPROTO_FRAME_MAX], junk[64];
    struct oproto_msg m = { .type = OP_PING };
    struct oproto_dec d;
    m.u.ping.token = 0x01020304u;
    size_t na = frame(OP_PING, 1, &m, a), nb = frame(OP_PING, 2, &m, b);
    static const uint8_t check[] = "123456789";
    CHECK(oproto_crc16(check, 9) == 0x29B1, "CRC check value %04x", oproto_crc16(check, 9));
    CHECK(na == 12 && a[0] == 0xC3 && a[1] == 0x5A && a[2] == 4 && a[3] == 0, "PING frame layout");

    /* truncated: nothing until the idle time drops it, then the next frame */
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    feed(&d, a, na - 1, 100, &G);
    CHECK(G.n == 0 && oproto_dec_busy(&d, 100 + OPROTO_IDLE_MS - 1) && !oproto_dec_busy(&d, 100 + OPROTO_IDLE_MS), "truncated: busy until idle");
    CHECK(oproto_dec_busy(&d, 99), "truncated: busy with a now read before the last byte's stamp");
    feed(&d, b, nb, 100 + OPROTO_IDLE_MS, &G);
    CHECK(G.n == 1 && G.seq[0] == 2 && d.idle_drops == 1, "after the idle drop: %d frames", G.n);

    /* truncated inside a stream: the bad CRC, then the frame behind it */
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    feed(&d, a, na - 3, 0, &G);
    feed(&d, b, nb, 0, &G);
    CHECK(G.n == 1 && G.seq[0] == 2 && d.bad_crc == 1, "cut frame then good: %d frames, %u bad CRC", G.n, (unsigned)d.bad_crc);

    /* bad CRC */
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    a[na - 1] ^= 0x01;
    feed(&d, a, na, 0, &G);
    a[na - 1] ^= 0x01;
    feed(&d, b, nb, 0, &G);
    CHECK(G.n == 1 && G.seq[0] == 2 && d.bad_crc == 1, "bad CRC: %d frames", G.n);

    /* a length past the maximum is refused at once */
    uint8_t big[] = { 0xC3, 0x5A, 0x01, 0x04 };    /* 1025 */
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    feed(&d, big, sizeof big, 0, &G);
    CHECK(d.bad_len == 1 && d.n == 0, "length 1025: refused at once");
    feed(&d, b, nb, 0, &G);
    CHECK(G.n == 1, "after length 1025: %d frames", G.n);

    /* garbage, a false start holding two good frames, garbage */
    for (size_t i = 0; i < sizeof junk; i++) junk[i] = (uint8_t)(i * 37u + 0xC3u);
    uint8_t lie[] = { 0xC3, 0x5A, 0x10, 0x00 };     /* claims 16 bytes */
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    feed(&d, junk, sizeof junk, 0, &G);
    feed(&d, lie, sizeof lie, 0, &G);
    feed(&d, a, na, 0, &G);
    feed(&d, b, nb, 0, &G);
    feed(&d, junk, sizeof junk, 0, &G);
    feed(&d, a, na, 0, &G);
    CHECK(G.n == 3 && G.seq[0] == 1 && G.seq[1] == 2 && G.seq[2] == 1, "frames inside garbage: %d", G.n);

    /* two frames in one burst, and the shortest frame */
    struct oproto_msg e = { .type = OP_BYE };
    uint8_t c[16];
    size_t nc = frame(OP_BYE, 3, &e, c);
    oproto_dec_init(&d); memset(&G, 0, sizeof G);
    feed(&d, c, nc, 0, &G); feed(&d, a, na, 0, &G);
    CHECK(nc == 8 && G.n == 2 && G.len[0] == 0, "BYE and PING back to back");
}

/* store-v3-fix-3 (store-v3-review note 5): HELLO_ACK's caps come from the handler at each HELLO, so
 * bit 30 follows the store (a migration a later save completes) without a restart */
static void t_hello_caps(void)
{
    struct oproto_link l;
    struct oproto_msg m;
    static const uint8_t nm[] = "test";
    memset(&A, 0, sizeof A);
    oproto_link_init(&l, OPL_USB, 6, 0, 0x1FFu | OPROTO_CAP_CHS2, &HC, &A);
    for (int i = 0; i < 3; i++) {
        store_chs2 = i == 1;
        memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 512; m.u.hello.name_len = 4; m.u.hello.name = nm;
        client(&l, &m, (uint8_t)(1 + i), 0);
        sent_frames();
        CHECK(S.n == 1 && S.type[0] == OP_HELLO_ACK && S.pay[0][6] == 0xFF && S.pay[0][7] == 0x01
              && (S.pay[0][9] & 0x40) == (store_chs2 ? 0x40 : 0), "HELLO_ACK bit 30 follows the store at each HELLO");
    }
    oproto_link_init(&l, OPL_USB, 6, 0, 0x1FFu | OPROTO_CAP_CHS2, &H, &A);   /* no handler: the link's caps */
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 512; m.u.hello.name_len = 4; m.u.hello.name = nm;
    client(&l, &m, 9, 0);
    sent_frames();
    CHECK(S.n == 1 && (S.pay[0][9] & 0x40) == 0x40, "HELLO_ACK: the link's caps with no handler");
    /* layout-11-2: bit 31 (window 1-11) as the link has it, both ways, past the handler too */
    CHECK(OPROTO_CAP_UPD11 == 0x80000000u, "bit 31");
    for (int i = 0; i < 4; i++) {
        oproto_link_init(&l, OPL_USB, 6, 0, 0x1FFu | (i & 1 ? OPROTO_CAP_UPD11 : 0u), i & 2 ? &HC : &H, &A);
        memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 512; m.u.hello.name_len = 4; m.u.hello.name = nm;
        client(&l, &m, (uint8_t)(10 + i), 0);
        sent_frames();
        CHECK(S.n == 1 && (S.pay[0][9] & 0x80) == (i & 1 ? 0x80 : 0), "HELLO_ACK bit 31 as the link has it (%d)", i);
    }
    store_chs2 = 0;
}

static void t_link(void)
{
    struct oproto_link l;
    struct oproto_msg m;
    uint8_t f[OPROTO_FRAME_MAX];
    memset(&A, 0, sizeof A);
    oproto_link_init(&l, OPL_USB, 6, 0, 0x1FFu, &H, &A);

    /* stock A5 A5 packets are not ours, and the decoder takes nothing from them */
    static const uint8_t stock[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x03, 0x0B, 0x8E, 0x6C };
    CHECK(!oproto_link_wants(&l, stock, sizeof stock, 0), "A5 A5 claimed");
    oproto_link_rx(&l, stock, sizeof stock, 0);
    CHECK(A.sn == 0 && A.msgs == 0 && l.dec.n == 0 && l.dec.frames == 0, "A5 A5 made traffic");
    static const uint8_t ours[] = { 0xC3, 0x5A }, half[] = { 0xC3 }, ft817[] = { 0x00, 0x14, 0x07, 0x40, 0x01 };
    CHECK(oproto_link_wants(&l, ours, 2, 0) && oproto_link_wants(&l, half, 1, 0) && !oproto_link_wants(&l, ft817, 5, 0), "wants by sync");

    /* before HELLO: only HELLO, PING, BYE */
    memset(&m, 0, sizeof m); m.type = OP_STATE_GET;
    client(&l, &m, 5, 0);
    sent_frames();
    CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_HELLO_FIRST && S.pay[0][2] == 5 && A.msgs == 0, "hello first");

    /* another major: HELLO_ACK with ours, then ERROR version */
    uint8_t h2[] = { 2, 0 };
    struct oproto_msg raw = { .type = OP_AUDIO };
    (void)raw;
    size_t n = 0;
    f[n++] = 0xC3; f[n++] = 0x5A; f[n++] = 2; f[n++] = 0; f[n++] = OP_HELLO; f[n++] = 1; f[n++] = h2[0]; f[n++] = h2[1];
    uint16_t c = oproto_crc16(f + 2, 6); f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
    oproto_link_rx(&l, f, n, 0);
    sent_frames();
    CHECK(S.n == 2 && S.type[0] == OP_HELLO_ACK && S.pay[0][0] == 1 && S.type[1] == OP_ERROR && S.pay[1][0] == OPE_VERSION && !l.hello, "major 2");

    /* HELLO: the ack carries model, caps and listen-only */
    static const uint8_t nm[] = "test";
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 512; m.u.hello.name_len = 4; m.u.hello.name = nm;
    l.release = "1.0-beta1";        /* 1.3: the ack ends in the link's release name */
    client(&l, &m, 1, 0);
    sent_frames();
    CHECK(S.n == 1 && S.type[0] == OP_HELLO_ACK && S.seq[0] == 1 && S.pay[0][4] == 6 && S.pay[0][6] == 0xFF && S.pay[0][10] == OPA_LISTEN, "HELLO_ACK");
    CHECK(S.pay[0][11] == 9 && !memcmp(&S.pay[0][12], "1.0-beta1", 9), "HELLO_ACK release name from the link");
    CHECK(l.hello && l.client_max == 512 && A.msgs == 1 && A.last_type == OP_HELLO, "after HELLO");

    /* unknown type, and a radio message sent to the radio */
    n = 0;
    f[n++] = 0xC3; f[n++] = 0x5A; f[n++] = 0; f[n++] = 0; f[n++] = 0x7F; f[n++] = 42;
    c = oproto_crc16(f + 2, 4); f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
    oproto_link_rx(&l, f, n, 0);
    memset(&m, 0, sizeof m); m.type = OP_STATE;
    client(&l, &m, 43, 0);
    sent_frames();
    CHECK(S.n == 2 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_UNKNOWN_TYPE && S.pay[0][1] == 0x7F && S.pay[0][2] == 42 && S.seq[0] == 42, "unknown type");
    CHECK(S.pay[1][0] == OPE_WRONG_SIDE, "radio message to the radio");
    /* the serial update's types reach the glue: UPDATE_GET reads only; FLASH_READ needs control and a span in 1-11 */
    {
        const int before = A.msgs;
        memset(&m, 0, sizeof m); m.type = OP_UPDATE_GET;
        client(&l, &m, 44, 0);
        sent_frames();
        CHECK(S.n == 0 && A.msgs == before + 1 && A.last_type == OP_UPDATE_GET, "UPDATE_GET: to the glue, no error");
        memset(&m, 0, sizeof m); m.type = OP_FLASH_READ; m.u.flash_read.len = 64;
        client(&l, &m, 45, 0);
        sent_frames();
        CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_LISTEN_ONLY && S.pay[0][1] == OP_FLASH_READ && A.msgs == before + 1,
              "FLASH_READ: listen only without control");
        n = 0;   /* past the end of sector 9: ERROR 3, whatever the access */
        f[n++] = 0xC3; f[n++] = 0x5A; f[n++] = 6; f[n++] = 0; f[n++] = OP_FLASH_READ; f[n++] = 46;
        const uint32_t off = OPROTO_UPD_END - 32u;
        f[n++] = (uint8_t)off; f[n++] = (uint8_t)(off >> 8); f[n++] = (uint8_t)(off >> 16); f[n++] = (uint8_t)(off >> 24);
        f[n++] = 64; f[n++] = 0;
        c = oproto_crc16(f + 2, 10); f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
        oproto_link_rx(&l, f, n, 0);
        sent_frames();
        CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_BAD_VALUE && S.pay[0][1] == OP_FLASH_READ && S.seq[0] == 46,
              "FLASH_READ: past sector 11, ERROR 3");
        /* DIAG_GET reads only; RESTART needs control */
        memset(&m, 0, sizeof m); m.type = OP_DIAG_GET; m.u.diag.section = 3; m.u.diag.arg = 15;
        client(&l, &m, 47, 0);
        sent_frames();
        CHECK(S.n == 0 && A.msgs == before + 2 && A.last_type == OP_DIAG_GET, "DIAG_GET: to the glue, no control");
        memset(&m, 0, sizeof m); m.type = OP_RESTART;
        client(&l, &m, 48, 0);
        sent_frames();
        CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_LISTEN_ONLY && S.pay[0][1] == OP_RESTART && A.msgs == before + 2,
              "RESTART: listen only without control");
    }
    /* every radio-to-link type sent to the radio gets 8, not 1, FT8_TX among them */
    static const uint8_t radio_side[] = { OP_HELLO_ACK, OP_STATE, OP_SPECTRUM, OP_SETTING, OP_FT8_LIST, OP_FT8_STATE,
                                          OP_DECODE, OP_FT8_TX, OP_GPS };
    /* PACKET goes both ways since aprs-tx: from a client it asks the radio to send the frame, in control */
    memset(&m, 0, sizeof m); m.type = OP_PACKET; m.u.packet.flags = OPROTO_PACKET_OWN;
    CHECK(oproto_type_from(OP_PACKET) == 3u && oproto_needs_control(&m), "PACKET both ways, control to send");
    for (size_t k = 0; k < sizeof radio_side; k++) {
        n = 0;
        f[n++] = 0xC3; f[n++] = 0x5A; f[n++] = 0; f[n++] = 0; f[n++] = radio_side[k]; f[n++] = 50;
        c = oproto_crc16(f + 2, 4); f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
        oproto_link_rx(&l, f, n, 0);
        sent_frames();
        CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_WRONG_SIDE && S.pay[0][1] == radio_side[k],
              "type 0x%02x to the radio", radio_side[k]);
    }

    /* PING is answered by the codec */
    memset(&m, 0, sizeof m); m.type = OP_PING; m.u.ping.token = 77;
    client(&l, &m, 9, 0);
    sent_frames();
    CHECK(S.n == 1 && S.type[0] == OP_PONG && S.pay[0][0] == 77 && S.seq[0] == 9, "PONG");
    CHECK(S.len[0] == 4 || l.client_minor >= 2, "PONG to an older client: the token only");
    {   /* 1.2: a 1.2 client's PONG carries the link's drop counts */
        const uint8_t was = l.client_minor;
        l.client_minor = 2; l.too_big = 5; l.dec.bad_crc += 3;
        const uint32_t crc = l.dec.bad_crc, len = l.dec.bad_len, idle = l.dec.idle_drops;
        memset(&m, 0, sizeof m); m.type = OP_PING; m.u.ping.token = 78;
        client(&l, &m, 10, 0);
        sent_frames();
        struct oproto_msg back;
        CHECK(S.n == 1 && S.type[0] == OP_PONG && S.len[0] == 20, "PONG with counts: %u bytes", (unsigned)S.len[0]);
        CHECK(oproto_msg_decode(OP_PONG, S.pay[0], S.len[0], &back) == OPE_OK && back.u.ping.counts && back.u.ping.token == 78
              && back.u.ping.too_big == 5 && back.u.ping.bad_crc == crc && back.u.ping.bad_len == len && back.u.ping.idle_drops == idle,
              "PONG counts read back");
        CHECK(oproto_msg_decode(OP_PONG, S.pay[0], 12, &back) == OPE_BAD_LENGTH, "PONG with half its counts");
        l.client_minor = was; l.too_big = 0; l.dec.bad_crc -= 3;
    }

    /* listen-only: PTT on and STATE_SET are refused, STATE_GET passes */
    int msgs = A.msgs;
    memset(&m, 0, sizeof m); m.type = OP_PTT; m.u.ptt.on = 1;
    client(&l, &m, 20, 0);
    memset(&m, 0, sizeof m); m.type = OP_STATE_SET; m.u.state_set.mask = OPROTO_SET_RX;
    client(&l, &m, 21, 0);
    memset(&m, 0, sizeof m); m.type = OP_STATE_GET;
    client(&l, &m, 22, 0);
    sent_frames();
    CHECK(S.n == 2 && S.type[0] == OP_PTT_STATE && S.pay[0][0] == 0 && S.pay[0][1] == OPP_LISTEN_ONLY, "PTT while listen-only");
    CHECK(S.type[1] == OP_ERROR && S.pay[1][0] == OPE_LISTEN_ONLY && S.pay[1][2] == 21, "STATE_SET while listen-only");
    CHECK(A.msgs == msgs + 1 && A.last_type == OP_STATE_GET && A.last_seq == 22 && !l.ka.keyed, "only STATE_GET reached the app");

    /* listen-only: FT8_SEND's Stop and TEXT_SEND's clear with no text reach the app; the other actions get 4 */
    msgs = A.msgs;
    static const uint8_t cq_txt[] = "CQ VE1ZZZ FN74";
    for (uint8_t act = 0; act <= OPROTO_FT8_TEXT; act++) {
        memset(&m, 0, sizeof m); m.type = OP_FT8_SEND; m.u.ft8_send.action = act; m.u.ft8_send.hz = 1500;
        if (act != OPROTO_FT8_STOP) { m.u.ft8_send.text = cq_txt; m.u.ft8_send.len = 14; }
        client(&l, &m, (uint8_t)(30 + act), 0);
    }
    CHECK(A.msgs == msgs + 1 && A.last_type == OP_FT8_SEND && A.last_seq == 30, "a listen-only link's FT8 Stop reached the app");
    sent_frames();
    CHECK(S.n == 3, "three FT8_SEND refusals, got %d", S.n);
    for (int i = 0; i < S.n && i < 3; i++)
        CHECK(S.type[i] == OP_ERROR && S.pay[i][0] == OPE_LISTEN_ONLY && S.pay[i][1] == OP_FT8_SEND && S.pay[i][2] == 31 + i,
              "FT8_SEND action %d while listen-only: 4", i + 1);
    memset(&m, 0, sizeof m); m.type = OP_TEXT_SEND; m.u.text.source = 1; m.u.text.flags = OPROTO_TS_CLEAR;
    client(&l, &m, 40, 0);
    CHECK(A.msgs == msgs + 2 && A.last_type == OP_TEXT_SEND && A.last_seq == 40, "a listen-only link's text cancel reached the app");
    m.u.text.text = cq_txt; m.u.text.len = 2;
    client(&l, &m, 41, 0);
    m.u.text.flags = 0; m.u.text.len = 0;
    client(&l, &m, 42, 0);
    sent_frames();
    CHECK(S.n == 2 && S.pay[0][0] == OPE_LISTEN_ONLY && S.pay[0][2] == 41 && S.pay[1][0] == OPE_LISTEN_ONLY && S.pay[1][2] == 42,
          "TEXT_SEND with text, or without the clear, while listen-only: 4");
    m.u.text.flags = OPROTO_TS_CLEAR | OPROTO_TS_NOW;
    client(&l, &m, 43, 0);
    m.u.text.flags = OPROTO_TS_CLEAR | 0x04u;
    client(&l, &m, 44, 0);
    sent_frames();
    CHECK(S.n == 2 && S.pay[0][0] == OPE_LISTEN_ONLY && S.pay[0][2] == 43 && S.pay[1][0] == OPE_LISTEN_ONLY && S.pay[1][2] == 44,
          "TEXT_SEND clear plus send-now, or an unknown flag bit, while listen-only: 4");
    CHECK(A.msgs == msgs + 2, "nothing else reached the app");
    m.u.text.flags = OPROTO_TS_CLEAR;
    CHECK(!oproto_needs_control(&m), "the plain clear needs no control");
    m.u.text.source = 0; CHECK(oproto_needs_control(&m), "clear to target 0 needs control");
    m.u.text.source = 6; CHECK(oproto_needs_control(&m), "clear to target 6 needs control");
    m.u.text.source = 5; CHECK(!oproto_needs_control(&m), "the plain clear to Feld Hell (5) needs no control");
    m.u.text.source = 4; CHECK(!oproto_needs_control(&m), "the plain clear to Olivia (4) needs no control");
    m.u.text.source = 1; m.u.text.flags = OPROTO_TS_CLEAR | OPROTO_TS_NOW; CHECK(oproto_needs_control(&m), "clear plus send-now needs control");
    m.u.text.flags = OPROTO_TS_CLEAR | 0x80u; CHECK(oproto_needs_control(&m), "clear plus an unknown bit needs control");

    /* control; PTT on at 1000; the keep-alive */
    oproto_link_set_access(&l, OPA_CONTROL, 1);
    sent_frames();
    CHECK(S.n == 1 && S.type[0] == OP_ACCESS && S.pay[0][0] == OPA_CONTROL, "ACCESS");
    memset(&m, 0, sizeof m); m.type = OP_PTT; m.u.ptt.on = 1;
    client(&l, &m, 30, 1000);
    CHECK(A.last_type == OP_PTT && A.last_seq == 30, "PTT on reached the app");
    oproto_link_ptt_result(&l, 30, true, OPP_OK, 0, 1000);
    sent_frames();
    CHECK(S.n == 1 && S.type[0] == OP_PTT_STATE && S.pay[0][0] == 1 && S.seq[0] == 30, "PTT_STATE on");
    msgs = A.msgs;
    oproto_link_tick(&l, 1000 + OPROTO_PTT_TIMEOUT_MS - 1);
    CHECK(l.ka.keyed && A.drops == 0, "dropped before its time");
    client(&l, &m, 31, 1800);                            /* the repeat */
    CHECK(A.msgs == msgs && A.sn == 0, "a repeat made traffic");
    oproto_link_tick(&l, 2000);
    oproto_link_tick(&l, 1800 + OPROTO_PTT_TIMEOUT_MS - 1);
    CHECK(l.ka.keyed && A.drops == 0, "dropped though repeated");
    oproto_link_tick(&l, 1800 + OPROTO_PTT_TIMEOUT_MS);
    sent_frames();
    CHECK(!l.ka.keyed && A.drops == 1 && A.drop_reason == OPP_LAPSED, "not dropped at its time");
    CHECK(S.n == 1 && S.type[0] == OP_PTT_STATE && S.pay[0][0] == 0 && S.pay[0][1] == OPP_LAPSED, "PTT_STATE lapsed");
    oproto_link_tick(&l, 5000);
    CHECK(A.drops == 1, "dropped twice");

    /* other messages don't keep PTT up */
    client(&l, &m, 32, 6000);
    oproto_link_ptt_result(&l, 32, true, OPP_OK, 0, 6000);
    memset(&m, 0, sizeof m); m.type = OP_STATE_GET;
    client(&l, &m, 33, 6900);
    oproto_link_tick(&l, 7000);
    CHECK(A.drops == 2 && A.drop_reason == OPP_LAPSED, "STATE_GET kept PTT up");

    /* the operator takes control back while keyed; BYE and close while keyed */
    memset(&m, 0, sizeof m); m.type = OP_PTT; m.u.ptt.on = 1;
    client(&l, &m, 34, 8000);
    oproto_link_ptt_result(&l, 34, true, OPP_OK, 0, 8000);
    A.sn = 0;
    oproto_link_set_access(&l, OPA_LISTEN, 6);
    sent_frames();
    CHECK(A.drops == 3 && A.drop_reason == OPP_OPERATOR && S.n == 2 && S.type[0] == OP_PTT_STATE && S.type[1] == OP_ACCESS, "operator took control back");
    oproto_link_set_access(&l, OPA_CONTROL, 1);
    client(&l, &m, 35, 9000);
    oproto_link_ptt_result(&l, 35, true, OPP_OK, 0, 9000);
    memset(&m, 0, sizeof m); m.type = OP_BYE;
    client(&l, &m, 36, 9100);
    CHECK(A.drops == 4 && A.drop_reason == OPP_LINK_CLOSED && l.access == OPA_LISTEN && !l.hello && A.last_type == OP_BYE, "BYE while keyed");
    l.hello = 1; oproto_link_set_access(&l, OPA_CONTROL, 1);
    memset(&m, 0, sizeof m); m.type = OP_PTT; m.u.ptt.on = 1;
    client(&l, &m, 37, 9200);
    oproto_link_ptt_result(&l, 37, true, OPP_OK, 0, 9200);
    oproto_link_close(&l);
    CHECK(A.drops == 5 && A.drop_reason == OPP_LINK_CLOSED && !l.ka.keyed && !l.hello, "close while keyed");

    /* the keep-alive alone, across the counter's wrap */
    struct oproto_ka k;
    oproto_ka_set(&k, true, 0xFFFFFF00u);
    CHECK(!oproto_ka_expired(&k, 0xFFFFFF00u + OPROTO_PTT_TIMEOUT_MS - 1) && oproto_ka_expired(&k, 0xFFFFFF00u + OPROTO_PTT_TIMEOUT_MS), "keep-alive across the wrap");
    /* link-clock-2: a now read before the last repeat's stamp, on both sides of the wrap; a full lapse still ends it */
    static const uint32_t last[] = { 5000u, 0u, 1u, 0x80000000u, 0xFFFFFFFFu };
    for (size_t i = 0; i < sizeof last / sizeof *last; i++) {
        oproto_ka_set(&k, true, last[i]);
        CHECK(!oproto_ka_expired(&k, last[i]) && !oproto_ka_expired(&k, last[i] - 1u) && !oproto_ka_expired(&k, last[i] - 3u),
              "a repeat newer than now isn't lapsed (%lx)", (unsigned long)last[i]);
        CHECK(!oproto_ka_expired(&k, last[i] + OPROTO_PTT_TIMEOUT_MS - 1u) && oproto_ka_expired(&k, last[i] + OPROTO_PTT_TIMEOUT_MS),
              "lapsed at the limit, not before (%lx)", (unsigned long)last[i]);
        CHECK(oproto_ka_expired(&k, last[i] + 0x7FFFFFFFu) && oproto_ka_expired(&k, last[i] + 0x80000000u)
              && oproto_ka_expired(&k, last[i] - OPROTO_PTT_TIMEOUT_MS), "any time further off is lapsed (%lx)", (unsigned long)last[i]);
    }
    CHECK(!oproto_elapsed(10, 10, 5) && !oproto_elapsed(14, 10, 5) && oproto_elapsed(15, 10, 5) && !oproto_elapsed(6, 10, 5) && oproto_elapsed(5, 10, 5),
          "elapsed: the limit's edges, both ways");
    oproto_ka_set(&k, false, 0);
    CHECK(!oproto_ka_expired(&k, 100000), "unkeyed expired");
}

/* a record bigger than the client's max payload is dropped and counted; the next one goes */
static void t_too_big(void)
{
    struct oproto_link l;
    struct oproto_msg m;
    memset(&A, 0, sizeof A);
    oproto_link_init(&l, OPL_USB, 6, 0, 0x1FFu, &H, &A);
    static const uint8_t nm[] = "tiny";
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 64; m.u.hello.name_len = 4; m.u.hello.name = nm;
    client(&l, &m, 1, 0);
    sent_frames();
    CHECK(l.hello && l.client_max == 64 && l.too_big == 0, "64-byte client");

    /* the decoders' queue as the glue serves it: a 200-byte frame, then a 20-byte one */
    static uint8_t big[200], small[20];
    for (int i = 0; i < 200; i++) big[i] = (uint8_t)(0x40 + i % 26);
    for (int i = 0; i < 20; i++) small[i] = (uint8_t)(0x60 + i);
    struct oproto_msg q[2];
    memset(q, 0, sizeof q);
    q[0].type = q[1].type = OP_PACKET;
    q[0].u.packet.len = sizeof big; q[0].u.packet.frame = big;
    q[1].u.packet.len = sizeof small; q[1].u.packet.frame = small;
    int head = 0, served = 0;
    for (int pass = 0; pass < 4 && head < 2; pass++) {   /* one record a pass; popped when sent or too big */
        int r = oproto_link_offer(&l, &q[head], -1);
        if (r != OPL_NOT_SENT) head++;
        served++;
    }
    sent_frames();
    CHECK(head == 2 && served == 2, "queue moved on: head %d after %d passes", head, served);
    CHECK(l.too_big == 1, "drop count %u", (unsigned)l.too_big);
    CHECK(S.n == 1 && S.type[0] == OP_PACKET && S.len[0] == 2u + sizeof small && memcmp(S.pay[0] + 2, small, sizeof small) == 0,
          "the short one: %d frames", S.n);

    /* send says not sent for the big one, and counts it again */
    CHECK(!oproto_link_send(&l, &q[0], -1) && l.too_big == 2, "send of the big one");
    sent_frames();
    CHECK(S.n == 0, "nothing on the wire");
    /* a message the encoder refuses is not a too-big one */
    struct oproto_msg bad;
    memset(&bad, 0, sizeof bad); bad.type = OP_HELLO; bad.u.hello.name_len = OPROTO_NAME_MAX + 1; bad.u.hello.name = big;
    CHECK(oproto_link_offer(&l, &bad, -1) == OPL_NOT_SENT && l.too_big == 2, "refused: not sent, not counted");
    /* a client that takes 1024 gets the big one */
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 1024; m.u.hello.name_len = 4; m.u.hello.name = nm;
    client(&l, &m, 2, 0);
    sent_frames();
    CHECK(oproto_link_offer(&l, &q[0], -1) == OPL_SENT, "1024-byte client");
    sent_frames();
    CHECK(S.n == 1 && S.len[0] == 2u + sizeof big, "big frame sent whole");
}

static void t_reduce(void)
{
    uint8_t in[512], out[512];
    for (int i = 0; i < 512; i++) in[i] = (uint8_t)(i & 0x3F);
    in[300] = 200;
    CHECK(oproto_reduce(in, 512, out, 512) == 512 && memcmp(in, out, 512) == 0, "512 to 512 not the same");
    CHECK(oproto_reduce(in, 512, out, 32) == 32, "512 to 32");
    for (int i = 0; i < 32; i++) {
        uint8_t want = i == 300 / 16 ? 200 : (uint8_t)(((i * 16 + 15) & 0x3F));
        CHECK(out[i] == want, "32 points: [%d] %u, want %u", i, out[i], want);
    }
    CHECK(oproto_reduce(in, 512, out, 100) == 100 && out[300 * 100 / 512] == 200, "the peak at 100 points");
    int peaks = 0;
    for (int i = 0; i < 100; i++) peaks += out[i] == 200;
    CHECK(peaks == 1, "the peak in %d points", peaks);
    CHECK(oproto_reduce(in, 512, out, 31) == 0 && oproto_reduce(in, 512, out, 513) == 0, "out of range");

    uint8_t r; uint16_t p;
    r = 25; p = 512; oproto_stream_clamp(OPL_BT, OPS_SPECTRUM, &r, &p); CHECK(r == 14 && p == 512, "BT 512: %u", r);
    r = 25; p = 256; oproto_stream_clamp(OPL_BT, OPS_SPECTRUM, &r, &p); CHECK(r == 25 && p == 256, "BT 256: %u", r);
    r = 30; p = 512; oproto_stream_clamp(OPL_USB, OPS_SPECTRUM, &r, &p); CHECK(r == 30 && p == 512, "USB 512 at 30");
    r = 50; p = 10; oproto_stream_clamp(OPL_LAN, OPS_SPECTRUM, &r, &p); CHECK(r == 30 && p == 32, "LAN clamp");
    r = 10; p = 600; oproto_stream_clamp(OPL_USB, OPS_METERS, &r, &p); CHECK(r == 10 && p == 0, "meters");
}

/* JS8 (cap bit 17): a table row both ways and its limits, who sends what, what needs control */
static void t_js8(void)
{
    uint8_t b[200];
    const struct oproto_js8_row x = { OPROTO_JS8_NO_CMD, 1, -12, 1500, 90, 6, 4, "VE1ABC", "FN74" };
    struct oproto_js8_row y;
    const size_t n = oproto_js8_row_put(b, sizeof b, &x);
    CHECK(n == 21 && oproto_js8_row_get(b, n, &y) == 21 && y.snr == -12 && y.hz == 1500 && y.age_s == 90 && y.flags == 1 &&
          y.ncall == 6 && !memcmp(y.call, "VE1ABC", 6) && y.ntext == 4 && !memcmp(y.text, "FN74", 4), "js8 row both ways");
    CHECK(oproto_js8_row_get(b, n - 1, &y) == -1 && oproto_js8_row_put(b, n - 1, &x) == 0, "js8 row short");
    struct oproto_js8_row z = x;
    z.ncall = 12;
    CHECK(oproto_js8_row_put(b, sizeof b, &z) == 0, "js8 row call too long");
    CHECK(oproto_type_from(OP_JS8_LIST) == 2 && oproto_type_from(OP_JS8_MSG) == 2 && oproto_type_from(OP_JS8_TABLE) == 3 &&
          oproto_type_from(OP_JS8_CTL) == 3, "js8 directions");
    struct oproto_msg m = { .type = OP_JS8_CTL };
    struct oproto_msg t = { .type = OP_JS8_TABLE };
    t.u.js8_table.ask = true;
    CHECK(oproto_needs_control(&m) && !oproto_needs_control(&t), "js8 control");
    m.u.js8_ctl.mode = 4; m.u.js8_ctl.offset_ms = -5000;
    const int k = oproto_msg_encode(&m, b, sizeof b);
    struct oproto_msg d;
    CHECK(k == 3 && oproto_msg_decode(OP_JS8_CTL, b, (size_t)k, &d) == OPE_OK && d.u.js8_ctl.mode == 4 && d.u.js8_ctl.offset_ms == -5000,
          "js8 ctl both ways");
    t.u.js8_table.table = 2;
    CHECK(oproto_msg_encode(&t, b, sizeof b) == 1 && oproto_msg_decode(OP_JS8_TABLE, b, 1, &d) == OPE_OK && d.u.js8_table.ask &&
          d.u.js8_table.table == 2, "js8 table ask");
}

/* JS8 sending: directions, control, both ways, bad input */
static void t_js8_tx(void)
{
    uint8_t b[256];
    static const char txt[] = "@ALLCALL HELLO FROM THE RADIO";
    struct oproto_msg s = { .type = OP_JS8_SEND }, x = { .type = OP_JS8_TX }, d;
    CHECK(oproto_type_from(OP_JS8_SEND) == 1 && oproto_type_from(OP_JS8_TX) == 2, "js8 send directions");
    CHECK(!oproto_needs_control(&s), "js8 send stop: no control");
    s.u.js8_send.action = OPROTO_JS8_MSG; s.u.js8_send.value = 1500;
    s.u.js8_send.text = (const uint8_t *)txt; s.u.js8_send.len = (uint16_t)strlen(txt);
    CHECK(oproto_needs_control(&s), "js8 send: control");
    int k = oproto_msg_encode(&s, b, sizeof b);
    CHECK(k == 3 + (int)strlen(txt) && oproto_msg_decode(OP_JS8_SEND, b, (size_t)k, &d) == OPE_OK && d.u.js8_send.action == 1 &&
          d.u.js8_send.value == 1500 && d.u.js8_send.len == strlen(txt) && !memcmp(d.u.js8_send.text, txt, strlen(txt)), "js8 send both ways");
    b[0] = 5;
    CHECK(oproto_msg_decode(OP_JS8_SEND, b, (size_t)k, &d) == OPE_BAD_VALUE, "js8 send action 5");
    b[0] = OPROTO_JS8_AUTO; b[1] = 0x80; b[2] = 0;
    CHECK(oproto_msg_decode(OP_JS8_SEND, b, 3, &d) == OPE_BAD_VALUE, "js8 auto bits 0x80");
    b[1] = 0x7F;
    CHECK(oproto_msg_decode(OP_JS8_SEND, b, 3, &d) == OPE_OK && d.u.js8_send.value == 0x7F && d.u.js8_send.len == 0, "js8 auto bits 0x7F");
    CHECK(oproto_msg_decode(OP_JS8_SEND, b, 2, &d) == OPE_BAD_LENGTH, "js8 send short");
    memset(b + 3, 'A', 160); b[0] = 1;
    CHECK(oproto_msg_decode(OP_JS8_SEND, b, 163, &d) == OPE_BAD_VALUE, "js8 send text 160");
    s.u.js8_send.len = 160;
    CHECK(oproto_msg_encode(&s, b, sizeof b) < 0, "js8 send text 160 not encoded");
    x.u.js8_tx.run = 3; x.u.js8_tx.frame = 2; x.u.js8_tx.frames = 3; x.u.js8_tx.stop = 0; x.u.js8_tx.flags = OPROTO_JS8_TX_AUTO;
    x.u.js8_tx.hz = 1234; x.u.js8_tx.wd_s = 360; x.u.js8_tx.text = (const uint8_t *)txt; x.u.js8_tx.len = (uint16_t)strlen(txt);
    k = oproto_msg_encode(&x, b, sizeof b);
    CHECK(k == 9 + (int)strlen(txt) && oproto_msg_decode(OP_JS8_TX, b, (size_t)k, &d) == OPE_OK && d.u.js8_tx.run == 3 &&
          d.u.js8_tx.frame == 2 && d.u.js8_tx.frames == 3 && d.u.js8_tx.flags == 1 && d.u.js8_tx.hz == 1234 && d.u.js8_tx.wd_s == 360 &&
          d.u.js8_tx.len == strlen(txt) && !memcmp(d.u.js8_tx.text, txt, strlen(txt)), "js8 tx both ways");
    CHECK(!oproto_needs_control(&x), "js8 tx: the radio's");
    CHECK(oproto_msg_decode(OP_JS8_TX, b, 8, &d) == OPE_BAD_LENGTH, "js8 tx short");
    memset(b + 9, 'A', 160);
    CHECK(oproto_msg_decode(OP_JS8_TX, b, 169, &d) == OPE_BAD_VALUE, "js8 tx text 160");
}

/* DIAG_GET, DIAG and RESTART (0xD0-0xD2, second capability word bit 0): lengths, values, directions, control */
static void t_diag(void)
{
    struct oproto_msg m, d;
    static uint8_t b[OPROTO_PAYLOAD_MAX], data[OPROTO_DIAG_MAX + 4];
    CHECK(OP_DIAG_GET == 0xD0 && OP_DIAG == 0xD1 && OP_RESTART == 0xD2 && OPROTO_CAP2_DIAG == 1u, "diag: ids and bit");
    CHECK(oproto_type_from(OP_DIAG_GET) == 1 && oproto_type_from(OP_DIAG) == 2 && oproto_type_from(OP_RESTART) == 3, "diag: directions");
    for (unsigned s = 0; s < 6; s++)
        for (unsigned a = 0; a < 18; a++) {
            const bool ok = s < 3 ? a == 0 : s == 3 && a < 16;
            memset(&m, 0, sizeof m); m.type = OP_DIAG_GET; m.u.diag.section = (uint8_t)s; m.u.diag.arg = (uint8_t)a;
            CHECK(!oproto_needs_control(&m) && oproto_msg_encode(&m, b, sizeof b) == (ok ? 2 : -1), "DIAG_GET %u %u: no control, encode", s, a);
            b[0] = (uint8_t)s; b[1] = (uint8_t)a;
            CHECK(oproto_msg_decode(OP_DIAG_GET, b, 2, &d) == (ok ? OPE_OK : OPE_BAD_VALUE), "DIAG_GET %u %u: decode", s, a);
        }
    CHECK(oproto_msg_decode(OP_DIAG_GET, b, 1, &d) == OPE_BAD_LENGTH && oproto_msg_decode(OP_DIAG_GET, b, 3, &d) == OPE_BAD_LENGTH, "DIAG_GET: 2 bytes");
    for (unsigned i = 0; i < sizeof data; i++) data[i] = (uint8_t)(i * 3u);
    memset(&m, 0, sizeof m); m.type = OP_DIAG; m.u.diag.section = 0; m.u.diag.len = 132; m.u.diag.data = data;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 134 && oproto_msg_decode(OP_DIAG, b, 134, &d) == OPE_OK && d.u.diag.len == 132 && !memcmp(d.u.diag.data, data, 132), "DIAG: words");
    m.u.diag.len = 131; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "DIAG: whole words");
    m.u.diag.len = 0; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "DIAG: not empty");
    m.u.diag.len = OPROTO_DIAG_MAX; CHECK(oproto_msg_encode(&m, b, sizeof b) == (int)OPROTO_DIAG_MAX + 2, "DIAG: the longest");
    m.u.diag.len = OPROTO_DIAG_MAX + 4u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "DIAG: over the longest");
    m.u.diag.section = 3; m.u.diag.arg = 14; m.u.diag.len = 32; CHECK(oproto_msg_encode(&m, b, sizeof b) == 34, "DIAG: a sector's hash");
    m.u.diag.len = 36; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "DIAG: section 3 is 32 bytes, never more of the sector");
    memset(&m, 0, sizeof m); m.type = OP_RESTART;
    for (unsigned h = 0; h < 4; h++) {
        m.u.restart.how = (uint8_t)h; b[0] = (uint8_t)h;
        CHECK(oproto_needs_control(&m) && oproto_msg_encode(&m, b + 1, 8) == (h < 3 ? 1 : -1), "RESTART %u: control", h);
        CHECK(oproto_msg_decode(OP_RESTART, b, 1, &d) == (h < 3 ? OPE_OK : OPE_BAD_VALUE), "RESTART %u: decode", h);
    }
    CHECK(oproto_msg_decode(OP_RESTART, b, 0, &d) == OPE_BAD_LENGTH && oproto_msg_decode(OP_RESTART, b, 2, &d) == OPE_BAD_LENGTH, "RESTART: 1 byte");
    /* PEEK (0xD3, 0xD4) is in a development image alone: here, as in a release, no such type (test_devpeek has it) */
    memset(&m, 0, sizeof m); m.u.peek.data = data; m.u.peek.len = 12;
    for (unsigned t = OP_PEEK; t <= OP_PEEK_DATA; t++) {
        m.type = (uint8_t)t;
        CHECK(oproto_type_from((uint8_t)t) == 0 && oproto_msg_encode(&m, b, sizeof b) == -1, "0x%02X: not in this build", t);
        CHECK(oproto_msg_decode((uint8_t)t, data, 12, &d) == OPE_UNKNOWN_TYPE, "0x%02X: ERROR 1", t);
    }
    /* HELLO_ACK's second capability word, after the release name; absent from an older radio */
    static const uint8_t rel[] = "dev";
    memset(&m, 0, sizeof m); m.type = OP_HELLO_ACK; m.u.hello_ack.major = 1; m.u.hello_ack.name = rel; m.u.hello_ack.name_len = 3;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 15 && oproto_msg_decode(OP_HELLO_ACK, b, 15, &d) == OPE_OK && d.u.hello_ack.caps2 == 0, "HELLO_ACK: no second word");
    m.u.hello_ack.caps2 = 0x80000001u;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 19 && oproto_msg_decode(OP_HELLO_ACK, b, 19, &d) == OPE_OK && d.u.hello_ack.caps2 == 0x80000001u
          && d.u.hello_ack.name_len == 3, "HELLO_ACK: the second word");
    CHECK(oproto_msg_decode(OP_HELLO_ACK, b, 17, &d) == OPE_OK && d.u.hello_ack.caps2 == 0, "HELLO_ACK: a cut second word is none");
}

/* fall-hd: the checksum four bits at a time against the one it replaced, on every length and on odd addresses */
static uint16_t crc_by_bit(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFu;
    while (n--) {
        crc ^= (uint16_t)(*p++ << 8);
        for (int i = 0; i < 8; i++)
            crc = (uint16_t)((crc & 0x8000u) ? (((unsigned)crc << 1) ^ 0x1021u) : ((unsigned)crc << 1));
    }
    return crc;
}
static void t_crc(void)
{
    static _Alignas(8) uint8_t b[1108];
    uint32_t x = 171;
    for (size_t i = 0; i < sizeof b; i++) { x = x * 1103515245u + 12345u; b[i] = (uint8_t)(x >> 16); }
    int off = 0;
    for (size_t n = 0; n <= 1100; n++)
        for (size_t at = 0; at < 8; at++)
            off += oproto_crc16(b + at, n) != crc_by_bit(b + at, n);
    CHECK(off == 0, "the checksum differs from the old one %d times", off);
    CHECK(oproto_crc16((const uint8_t *)"123456789", 9) == 0x29B1, "CCITT-FALSE");
}

/* firmware/oproto/vectors.json: one vector a line, read by the Python tests too */
static void t_vectors(void)
{
    static char buf[1 << 17];
    FILE *fp = fopen(VECTORS, "r");
    CHECK(fp != NULL, "no %s", VECTORS);
    if (!fp) return;
    size_t len = fread(buf, 1, sizeof buf - 1, fp);
    fclose(fp);
    buf[len] = 0;
    int ok = 0, bad = 0;
    for (char *line = strtok(buf, "\n"); line; line = strtok(NULL, "\n")) {
        char *fr = strstr(line, "\"frame\": \""), *ty = strstr(line, "\"type\": "), *sq = strstr(line, "\"seq\": ");
        if (!fr) continue;
        fr += 10;
        static uint8_t f[OPROTO_FRAME_MAX + 64], f2[OPROTO_FRAME_MAX];
        size_t n = 0;
        while (fr[0] && fr[0] != '"' && n < sizeof f) { char h[3] = { fr[0], fr[1], 0 }; f[n++] = (uint8_t)strtoul(h, NULL, 16); fr += 2; }
        struct oproto_dec d;
        oproto_dec_init(&d); memset(&G, 0, sizeof G);
        feed(&d, f, n, 0, &G);
        if (strstr(line, "\"expect\": \"ok\"")) {
            ok++;
            long t = ty ? strtol(ty + 8, NULL, 10) : -1, s = sq ? strtol(sq + 7, NULL, 10) : -1;
            CHECK(G.n == 1 && G.type[0] == t && G.seq[0] == s, "vector %d: %d frames", ok, G.n);
            if (G.n != 1) continue;
            struct oproto_msg m;
            CHECK(oproto_msg_decode(G.type[0], G.pay[0], G.len[0], &m) == OPE_OK, "vector %d: payload", ok);
            CHECK(oproto_frame_msg(&m, G.seq[0], f2, sizeof f2) == n && memcmp(f, f2, n) == 0, "vector %d: framed again differs", ok);
        } else if (strstr(line, "\"expect\": \"bad_length\"") || strstr(line, "\"expect\": \"bad_value\"")) {
            bad++;
            int want = strstr(line, "bad_length") ? OPE_BAD_LENGTH : OPE_BAD_VALUE;
            struct oproto_msg m;
            CHECK(G.n == 1 && oproto_msg_decode(G.type[0], G.pay[0], G.len[0], &m) == want, "bad payload vector %d", bad);
        } else {
            bad++;
            CHECK(G.n == 0, "bad vector %d decoded", bad);
        }
    }
    CHECK(ok >= 28 && bad >= 3, "vectors: %d good, %d bad", ok, bad);
    printf("oproto vectors: %d good, %d bad\n", ok, bad);
}

/* FT8_LIST, FT8_CTL, FT8_CLOCK and FT8_STATE (1.2) */
static void t_ft8(void)
{
    uint8_t lines[256], buf[512];
    const struct oproto_ft8_line a = { -12, 1, -35, 1234, 14, "CQ VE1ABC FN74" }, b = { 5, 7, 120, 2875, 16, "W9XYZ K1ABC RR73" };
    const size_t k = oproto_ft8_line_put(lines, sizeof lines, &a);
    const size_t k2 = oproto_ft8_line_put(lines + k, sizeof lines - k, &b);
    CHECK(k == 21 && k2 == 23, "ft8 line sizes %zu %zu", k, k2);
    CHECK(oproto_ft8_line_put(lines, 20, &a) == 0, "ft8 line without room");
    struct oproto_msg m = { .type = OP_FT8_LIST }, d;
    m.u.ft8_list.slot = 5759; m.u.ft8_list.mode = OPROTO_FT8_FT8; m.u.ft8_list.flags = OPROTO_FT8_LAST; m.u.ft8_list.n = 2;
    m.u.ft8_list.len = (uint16_t)(k + k2); m.u.ft8_list.lines = lines;
    int n = oproto_msg_encode(&m, buf, sizeof buf);
    CHECK(n == 5 + (int)(k + k2), "ft8 list encode %d", n);
    CHECK(oproto_msg_decode(OP_FT8_LIST, buf, (size_t)n, &d) == OPE_OK && d.u.ft8_list.slot == 5759 && d.u.ft8_list.n == 2
          && d.u.ft8_list.flags == OPROTO_FT8_LAST && d.u.ft8_list.mode == OPROTO_FT8_FT8 && d.u.ft8_list.len == k + k2, "ft8 list decode");
    struct oproto_ft8_line g;
    int r = oproto_ft8_line_get(d.u.ft8_list.lines, d.u.ft8_list.len, &g);
    CHECK(r == (int)k && g.snr == -12 && g.dt_cs == -35 && g.hz == 1234 && g.kind == 1 && g.len == 14 && !memcmp(g.text, "CQ VE1ABC FN74", 14), "ft8 line 1");
    r = oproto_ft8_line_get(d.u.ft8_list.lines + k, d.u.ft8_list.len - k, &g);
    CHECK(r == (int)k2 && g.snr == 5 && g.dt_cs == 120 && g.hz == 2875 && g.kind == 7 && !memcmp(g.text, "W9XYZ K1ABC RR73", 16), "ft8 line 2");
    buf[4] = 3; CHECK(oproto_msg_decode(OP_FT8_LIST, buf, (size_t)n, &d) == OPE_BAD_LENGTH, "ft8 count over the lines");
    buf[4] = 1; CHECK(oproto_msg_decode(OP_FT8_LIST, buf, (size_t)n, &d) == OPE_BAD_LENGTH, "ft8 count under the lines");
    buf[4] = 2; CHECK(oproto_msg_decode(OP_FT8_LIST, buf, (size_t)n - 1, &d) == OPE_BAD_LENGTH, "ft8 cut line");
    buf[2] = 0; CHECK(oproto_msg_decode(OP_FT8_LIST, buf, (size_t)n, &d) == OPE_BAD_VALUE, "ft8 list mode off");
    m.u.ft8_list.n = 0; m.u.ft8_list.len = 0; m.u.ft8_list.lines = NULL; m.u.ft8_list.mode = OPROTO_FT8_FT4;
    n = oproto_msg_encode(&m, buf, sizeof buf);
    CHECK(n == 5 && oproto_msg_decode(OP_FT8_LIST, buf, 5, &d) == OPE_OK && d.u.ft8_list.n == 0 && d.u.ft8_list.mode == 2, "ft8 empty slot");
    m = (struct oproto_msg){ .type = OP_FT8_CTL }; m.u.ft8.mode = OPROTO_FT8_FT4;
    n = oproto_msg_encode(&m, buf, sizeof buf);
    CHECK(n == 1 && oproto_msg_decode(OP_FT8_CTL, buf, 1, &d) == OPE_OK && d.u.ft8.mode == 2 && oproto_needs_control(&d), "ft8 ctl");
    buf[0] = 3; CHECK(oproto_msg_decode(OP_FT8_CTL, buf, 1, &d) == OPE_BAD_VALUE, "ft8 ctl mode 3");
    CHECK(oproto_msg_decode(OP_FT8_CTL, buf, 0, &d) == OPE_BAD_LENGTH, "ft8 ctl empty");
    m = (struct oproto_msg){ .type = OP_FT8_CLOCK }; m.u.ft8.utc_ms = OPROTO_FT8_DAY_MS - 1u;
    n = oproto_msg_encode(&m, buf, sizeof buf);
    CHECK(n == 4 && oproto_msg_decode(OP_FT8_CLOCK, buf, 4, &d) == OPE_OK && d.u.ft8.utc_ms == OPROTO_FT8_DAY_MS - 1u && oproto_needs_control(&d), "ft8 clock");
    buf[3] = 0xFF; CHECK(oproto_msg_decode(OP_FT8_CLOCK, buf, 4, &d) == OPE_BAD_VALUE, "ft8 clock past a day");
    m = (struct oproto_msg){ .type = OP_FT8_STATE }; m.u.ft8.mode = 1; m.u.ft8.clock = OPROTO_FT8_CLOCK_LINK; m.u.ft8.utc_ms = 45000; m.u.ft8.slice_cycles = 9600000u;
    n = oproto_msg_encode(&m, buf, sizeof buf);
    CHECK(n == 10 && oproto_msg_decode(OP_FT8_STATE, buf, 10, &d) == OPE_OK && d.u.ft8.clock == 2 && d.u.ft8.utc_ms == 45000 && d.u.ft8.slice_cycles == 9600000u && !oproto_needs_control(&d), "ft8 state");
    CHECK(oproto_msg_decode(OP_FT8_STATE, buf, 6, &d) == OPE_OK && d.u.ft8.utc_ms == 45000 && d.u.ft8.slice_cycles == 0, "ft8 state without the slice count");
    CHECK(oproto_msg_decode(OP_FT8_STATE, buf, 8, &d) == OPE_BAD_LENGTH, "ft8 state with half a slice count");
    CHECK(oproto_type_from(OP_FT8_LIST) == 2 && oproto_type_from(OP_FT8_STATE) == 2 && oproto_type_from(OP_FT8_CTL) == 1
          && oproto_type_from(OP_FT8_CLOCK) == 1, "ft8 sides");
}

static void t_tuner_ctl(void)
{
    uint8_t b[8];
    int k;
    struct oproto_msg m = { .type = OP_TUNER_CTL }, d;
    CHECK(OP_TUNER_CTL == 0xD7 && OPROTO_CAP2_TUNE == 8u && oproto_type_from(OP_TUNER_CTL) == 1, "tuner ctl: 0xD7, bit 3 of the second word, client to radio");
    m.u.tuner_ctl.action = 1;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_TUNER_CTL_LEN && b[0] == 1, "tuner ctl layout");
    CHECK(oproto_msg_decode(OP_TUNER_CTL, b, 1, &d) == OPE_OK && d.u.tuner_ctl.action == 1 && oproto_needs_control(&d), "tune start: control");
    b[0] = 0; CHECK(oproto_msg_decode(OP_TUNER_CTL, b, 1, &d) == OPE_OK && d.u.tuner_ctl.action == 0 && !oproto_needs_control(&d), "tune stop: no control");
    b[0] = 2; CHECK(oproto_msg_decode(OP_TUNER_CTL, b, 1, &d) == OPE_BAD_VALUE, "tuner ctl action 2");
    b[0] = 1; CHECK(oproto_msg_decode(OP_TUNER_CTL, b, 0, &d) == OPE_BAD_LENGTH, "tuner ctl short");
    CHECK(oproto_msg_decode(OP_TUNER_CTL, b, 2, &d) == OPE_OK, "tuner ctl: a later field is ignored");
    CHECK(oproto_msg_encode(&m, b, 0) < 0, "tuner ctl: no room");
}

static void t_tuner_state(void)
{
    uint8_t b[32];
    int k;
    struct oproto_msg m = { .type = OP_TUNER_STATE }, d;
    m.u.tuner_state.state = 1; m.u.tuner_state.band = 11; m.u.tuner_state.swr_x100 = 0x0102; m.u.tuner_state.readings = 1000;
    m.u.tuner_state.end = 1;
    CHECK(oproto_type_from(OP_TUNER_STATE) == 2, "tuner state: radio to client");
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_TUNER_STATE_LEN && b[0] == 1 && b[1] == 11 && b[2] == 0x02 && b[3] == 0x01 && b[4] == 0xE8 && b[5] == 0x03
          && b[6] == 1, "tuner state bytes");
    CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k, &d) == OPE_OK && d.u.tuner_state.state == 1 && d.u.tuner_state.band == 11
          && d.u.tuner_state.swr_x100 == 0x0102 && d.u.tuner_state.readings == 1000 && d.u.tuner_state.end == 1, "tuner state round trip");
    CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "tuner state short");
    CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k + 1u, &d) == OPE_OK, "tuner state: a later field is ignored");
    b[0] = 3; CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner state 3");
    b[0] = 2; b[1] = 12; CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner band 12");
    b[1] = 0xFF; CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k, &d) == OPE_OK && d.u.tuner_state.band == 0xFF, "tuner no band");
    b[6] = 21; CHECK(oproto_msg_decode(OP_TUNER_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner end 21");
    for (uint8_t e = 18; e <= 20; e++) {   /* fix-133-3 (review-133-2, M1): 18; fix-133-11: 19, too little power; fix-133-13: 20, FM from 28 MHz, the top: sent and read back */
        struct oproto_msg mt = m; uint8_t bt[OPROTO_TUNER_STATE_LEN];
        mt.u.tuner_state.end = e;
        const int kt = oproto_msg_encode(&mt, bt, sizeof bt);
        CHECK(kt == (int)OPROTO_TUNER_STATE_LEN && bt[6] == e
              && oproto_msg_decode(OP_TUNER_STATE, bt, (size_t)kt, &d) == OPE_OK && d.u.tuner_state.end == e, "tuner end %u", e);
    }
    CHECK(oproto_msg_encode(&m, b, OPROTO_TUNER_STATE_LEN - 1u) < 0, "tuner state: no room");
    CHECK(OPROTO_CAP_TUNER == (1u << 23), "tuner cap bit 23");
}

/* tuner-link-mem: TUNER_MEM and TUNER_MEM_CLEAR */
static void t_tuner_mem(void)
{
    static uint8_t b[OPROTO_PAYLOAD_MAX];
    static struct oproto_msg m, d;
    int k;
    m.type = OP_TUNER_MEM; m.u.tuner_mem.ask = true;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 0 && oproto_msg_decode(OP_TUNER_MEM, b, 0, &d) == OPE_OK && d.u.tuner_mem.ask,
          "tuner mem: an ask is empty");
    memset(&m, 0, sizeof m); m.type = OP_TUNER_MEM; m.u.tuner_mem.n = OPROTO_TUNER_MEM_SLOTS;
    m.u.tuner_mem.slot[3] = (struct oproto_tuner_slot){ OPROTO_TUNER_MEM_STORED, 5, 1, 0x05, 0x06, 14100000u, 130u };
    m.u.tuner_mem.slot[20] = (struct oproto_tuner_slot){ OPROTO_TUNER_MEM_STORED | OPROTO_TUNER_MEM_CARRIED, 1, 0, 3, 4, 0, 120u };
    k = oproto_msg_encode(&m, b, sizeof b);
    const uint8_t *s = b + 1 + 3 * OPROTO_TUNER_MEM_ROW;
    CHECK(k == 1 + 24 * 11 && b[0] == 24 && s[0] == 1 && s[1] == 5 && s[2] == 1 && s[3] == 0x05 && s[4] == 0x06
          && s[5] == 0x20 && s[6] == 0x26 && s[7] == 0xD7 && s[8] == 0x00 && s[9] == 130 && s[10] == 0 && b[1] == 0, "tuner mem: the bytes");
    CHECK(oproto_msg_decode(OP_TUNER_MEM, b, (size_t)k, &d) == OPE_OK && !d.u.tuner_mem.ask && d.u.tuner_mem.n == 24
          && d.u.tuner_mem.slot[3].hz == 14100000u && d.u.tuner_mem.slot[3].swr_x100 == 130u && d.u.tuner_mem.slot[3].c_mask == 0x06
          && d.u.tuner_mem.slot[20].flags == 3 && d.u.tuner_mem.slot[20].hz == 0 && d.u.tuner_mem.slot[0].flags == 0, "tuner mem round trip");
    CHECK(oproto_msg_decode(OP_TUNER_MEM, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "tuner mem short");
    CHECK(oproto_msg_encode(&m, b, 100) < 0, "tuner mem: no room");
    k = oproto_msg_encode(&m, b, sizeof b);
    b[1 + 3 * OPROTO_TUNER_MEM_ROW] = 4; CHECK(oproto_msg_decode(OP_TUNER_MEM, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner mem flags 4");
    b[1 + 3 * OPROTO_TUNER_MEM_ROW] = 1; b[2 + 3 * OPROTO_TUNER_MEM_ROW] = 12;
    CHECK(oproto_msg_decode(OP_TUNER_MEM, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner mem band 12");
    b[0] = 25; CHECK(oproto_msg_decode(OP_TUNER_MEM, b, (size_t)k, &d) == OPE_BAD_VALUE, "tuner mem 25 slots");
    memset(&m, 0, sizeof m); m.type = OP_TUNER_MEM_CLEAR; m.u.tuner_mem_clear.slot = OPROTO_TUNER_MEM_ALL;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 && b[0] == 0xFF && oproto_msg_decode(OP_TUNER_MEM_CLEAR, b, 1, &d) == OPE_OK && d.u.tuner_mem_clear.slot == 0xFF,
          "tuner mem clear all");
    b[0] = 23; CHECK(oproto_msg_decode(OP_TUNER_MEM_CLEAR, b, 1, &d) == OPE_OK && d.u.tuner_mem_clear.slot == 23, "tuner mem clear 23");
    b[0] = 24; CHECK(oproto_msg_decode(OP_TUNER_MEM_CLEAR, b, 1, &d) == OPE_BAD_VALUE, "tuner mem clear 24");
    CHECK(oproto_msg_decode(OP_TUNER_MEM_CLEAR, b, 2, &d) == OPE_BAD_LENGTH, "tuner mem clear long");
    CHECK(oproto_type_from(OP_TUNER_MEM) == 3 && oproto_type_from(OP_TUNER_MEM_CLEAR) == 1 && oproto_needs_control(&m),
          "tuner mem: sides, a clear needs control");
    m.type = OP_TUNER_MEM; m.u.tuner_mem.ask = true; CHECK(!oproto_needs_control(&m), "tuner mem: a list needs none");
}

static void t_sat(void)
{
    static uint8_t b[OPROTO_PAYLOAD_MAX];
    static struct oproto_msg m, d;
    char l1[OPROTO_SAT_LINE], l2[OPROTO_SAT_LINE];
    int k;
    memset(l1, '1', sizeof l1); memset(l2, '2', sizeof l2);
    CHECK(OPROTO_CAP_SAT == (1u << 25), "sat cap bit 25");
    CHECK(oproto_type_from(OP_SAT_SET) == 1 && oproto_type_from(OP_SAT_CLEAR) == 1 && oproto_type_from(OP_SAT_CTL) == 1
          && oproto_type_from(OP_SAT_STATE) == 2 && oproto_type_from(OP_SAT_LIST) == 3, "sat directions");
    /* SAT_SET */
    memset(&m, 0, sizeof m); m.type = OP_SAT_SET;
    m.u.sat_set.slot = 3; m.u.sat_set.name_len = 3; m.u.sat_set.name = (const uint8_t *)"ISS";
    m.u.sat_set.l1 = (const uint8_t *)l1; m.u.sat_set.l2 = (const uint8_t *)l2;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 2 + 3 + 138 && b[0] == 3 && b[1] == 3 && b[2] == 'I' && b[5] == '1' && b[73] == '1' && b[74] == '2' && b[142] == '2', "sat set layout");
    CHECK(oproto_msg_decode(OP_SAT_SET, b, (size_t)k, &d) == OPE_OK && d.u.sat_set.slot == 3 && d.u.sat_set.name_len == 3
          && memcmp(d.u.sat_set.name, "ISS", 3) == 0 && d.u.sat_set.l1 == b + 5 && d.u.sat_set.l2 == b + 74, "sat set decode");
    CHECK(oproto_msg_decode(OP_SAT_SET, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "sat set short");
    CHECK(oproto_msg_decode(OP_SAT_SET, b, (size_t)k + 1u, &d) == OPE_BAD_LENGTH, "sat set long");
    b[0] = 16; CHECK(oproto_msg_decode(OP_SAT_SET, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat set slot 16");
    CHECK(oproto_needs_control(&m), "sat set needs control");
    m.u.sat_set.name_len = 0; CHECK(oproto_msg_encode(&m, b, sizeof b) < 0, "sat set: no name");
    m.u.sat_set.name_len = 25; CHECK(oproto_msg_encode(&m, b, sizeof b) < 0, "sat set: name 25");
    b[0] = 0; b[1] = 0; CHECK(oproto_msg_decode(OP_SAT_SET, b, 2u + 138u, &d) == OPE_BAD_VALUE, "sat set: empty name");
    /* SAT_CLEAR */
    memset(&m, 0, sizeof m); m.type = OP_SAT_CLEAR; m.u.sat_clear.slot = OPROTO_SAT_ALL;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 && b[0] == 0xFF && oproto_msg_decode(OP_SAT_CLEAR, b, 1, &d) == OPE_OK && d.u.sat_clear.slot == 0xFF, "sat clear all");
    b[0] = 16; CHECK(oproto_msg_decode(OP_SAT_CLEAR, b, 1, &d) == OPE_BAD_VALUE, "sat clear slot 16");
    CHECK(oproto_msg_decode(OP_SAT_CLEAR, b, 2, &d) == OPE_BAD_LENGTH, "sat clear long");
    CHECK(oproto_needs_control(&m), "sat clear needs control");
    /* SAT_LIST */
    memset(&m, 0, sizeof m); m.type = OP_SAT_LIST; m.u.sat_list.ask = true;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 0 && oproto_msg_decode(OP_SAT_LIST, b, 0, &d) == OPE_OK && d.u.sat_list.ask, "sat list ask");
    CHECK(!oproto_needs_control(&m), "sat list: listen-only too");
    m.u.sat_list.ask = false; m.u.sat_list.n = 2;
    m.u.sat_list.slot[0].present = 1; m.u.sat_list.slot[0].cat = 25544; m.u.sat_list.slot[0].epoch_s = 1796256000u;
    m.u.sat_list.slot[0].name_len = 3; m.u.sat_list.slot[0].name = (const uint8_t *)"ISS";
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 + 13 + 10 && b[0] == 2 && b[1] == 1 && b[2] == 0xC8 && b[3] == 0x63 && b[10] == 3 && b[11] == 'I' && b[14] == 0 && b[23] == 0, "sat list layout");
    CHECK(oproto_msg_decode(OP_SAT_LIST, b, (size_t)k, &d) == OPE_OK && !d.u.sat_list.ask && d.u.sat_list.n == 2
          && d.u.sat_list.slot[0].cat == 25544 && d.u.sat_list.slot[0].epoch_s == 1796256000u && d.u.sat_list.slot[0].name_len == 3
          && d.u.sat_list.slot[1].present == 0, "sat list decode");
    CHECK(oproto_msg_decode(OP_SAT_LIST, b, (size_t)k + 1u, &d) == OPE_BAD_LENGTH, "sat list long");
    CHECK(oproto_msg_decode(OP_SAT_LIST, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "sat list short");
    b[10] = 25; CHECK(oproto_msg_decode(OP_SAT_LIST, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat list name 25");
    b[0] = 17; CHECK(oproto_msg_decode(OP_SAT_LIST, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat list 17 slots");
    m.u.sat_list.n = 16; for (int i = 0; i < 16; i++) { m.u.sat_list.slot[i].present = 1; m.u.sat_list.slot[i].name_len = 24; m.u.sat_list.slot[i].name = (const uint8_t *)l1; }
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 + 16 * 34 && oproto_msg_decode(OP_SAT_LIST, b, (size_t)k, &d) == OPE_OK && d.u.sat_list.n == 16, "sat list: 16 full slots fit one frame");
    /* SAT_CTL */
    memset(&m, 0, sizeof m); m.type = OP_SAT_CTL; m.u.sat_ctl.action = 1; m.u.sat_ctl.slot = 2;
    m.u.sat_ctl.down_hz = 437800000u; m.u.sat_ctl.up_hz = 145990000u; m.u.sat_ctl.pos = 1;
    m.u.sat_ctl.lat_e7 = 446500000; m.u.sat_ctl.lon_e7 = -635700000; m.u.sat_ctl.alt_dm = -50;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_SAT_CTL_LEN && b[0] == 1 && b[1] == 2 && b[2] == 0x40 && b[5] == 0x1A && b[10] == 1, "sat ctl layout");
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_OK && d.u.sat_ctl.down_hz == 437800000u && d.u.sat_ctl.up_hz == 145990000u
          && d.u.sat_ctl.lat_e7 == 446500000 && d.u.sat_ctl.lon_e7 == -635700000 && d.u.sat_ctl.alt_dm == -50, "sat ctl decode");
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "sat ctl short");
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k + 1u, &d) == OPE_OK, "sat ctl: a later field is ignored");
    CHECK(oproto_needs_control(&m), "sat track needs control");
    b[0] = 2; CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat ctl action 2");
    b[0] = 1; b[1] = 16; CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat track slot 16");
    b[0] = 0; CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_OK && !oproto_needs_control(&d), "sat stop: any slot, no control");
    m.u.sat_ctl.lat_e7 = 900000001; k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat ctl lat past 90");
    m.u.sat_ctl.pos = 0; k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_OK, "sat ctl: no position, its fields not read");
    m.u.sat_ctl.down_hz = 0; k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(oproto_msg_decode(OP_SAT_CTL, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat track with no downlink");
    /* SAT_STATE */
    memset(&m, 0, sizeof m); m.type = OP_SAT_STATE; m.u.sat_state.state = OPROTO_SAT_TRACK; m.u.sat_state.slot = 2;
    m.u.sat_state.time_src = OPROTO_SAT_SRC_APP; m.u.sat_state.pos_src = OPROTO_SAT_SRC_GPS; m.u.sat_state.az_x10 = 3599;
    m.u.sat_state.el_x10 = -12; m.u.sat_state.rate_mms = -6500000; m.u.sat_state.rx_hz = 9493; m.u.sat_state.tx_hz = -3166;
    m.u.sat_state.down_hz = 437800000u; m.u.sat_state.up_hz = 145990000u;
    m.u.sat_state.rise_s = 1796256000u; m.u.sat_state.peak_s = 1796256300u; m.u.sat_state.set_s = 1796256600u; m.u.sat_state.peak_el = 41;
    CHECK(oproto_msg_encode(&m, b, OPROTO_SAT_STATE_LEN - 1u) < 0, "sat state: no room");
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_SAT_STATE_LEN && b[0] == 1 && b[2] == 2 && b[3] == 1 && b[4] == 0x0F && b[5] == 0x0E && b[6] == 0xF4 && b[40] == 41, "sat state layout");
    CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k, &d) == OPE_OK && d.u.sat_state.el_x10 == -12 && d.u.sat_state.rate_mms == -6500000
          && d.u.sat_state.rx_hz == 9493 && d.u.sat_state.tx_hz == -3166 && d.u.sat_state.set_s == 1796256600u && d.u.sat_state.az_x10 == 3599, "sat state decode");
    CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "sat state short");
    CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k + 1u, &d) == OPE_OK, "sat state: a later field is ignored");
    b[0] = 8; CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat state 8");
    b[0] = 1; b[4] = 0x10; CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat az 3600");
    b[4] = 0; b[40] = 91; CHECK(oproto_msg_decode(OP_SAT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "sat peak el 91");
}

static void t_scan_ctl(void)   /* ctl-scan (cap bit 22) */
{
    uint8_t b[16];
    struct oproto_msg m, d;
    memset(&m, 0, sizeof m);
    CHECK(OP_SCAN_CTL == 0xD8 && OP_SCAN_STATE == 0xD9 && OPROTO_CAP_SCAN == (1u << 22), "scan: 0xD8, 0xD9, bit 22");
    CHECK(oproto_type_from(OP_SCAN_CTL) == 1 && oproto_type_from(OP_SCAN_STATE) == 2, "scan: client to radio, radio to client");
    m.type = OP_SCAN_CTL; m.u.scan_ctl.action = OPROTO_SCAN_START; m.u.scan_ctl.kind = OPROTO_SCAN_BAND; m.u.scan_ctl.dir = 1;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_SCAN_CTL_LEN && b[0] == 1 && b[1] == 1 && b[2] == 1, "scan ctl layout");
    CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_OK && d.u.scan_ctl.kind == 1 && d.u.scan_ctl.dir == 1 && oproto_needs_control(&d), "scan start: control");
    b[0] = 2; CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_OK && oproto_needs_control(&d), "scan skip: control");
    b[0] = 0; CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_OK && !oproto_needs_control(&d), "scan stop: no control");
    b[0] = 3; CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_BAD_VALUE, "scan ctl: action 3");
    b[0] = 1; b[1] = 3; CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_BAD_VALUE, "scan ctl: kind 3");
    b[1] = 0; b[2] = 2; CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 3, &d) == OPE_BAD_VALUE, "scan ctl: dir 2");
    CHECK(oproto_msg_decode(OP_SCAN_CTL, b, 2, &d) == OPE_BAD_LENGTH, "scan ctl: short");
    memset(&m, 0, sizeof m);
    m.type = OP_SCAN_STATE; m.u.scan_state.state = 2; m.u.scan_state.kind = 1; m.u.scan_state.flags = 1;
    m.u.scan_state.mem = 12; m.u.scan_state.hz = 145500000u;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_SCAN_STATE_LEN && b[0] == 2 && b[1] == 1 && b[2] == 0 && b[3] == 1 && b[4] == 12 && b[5] == 0
          && b[6] == 0x60 && b[7] == 0x27 && b[8] == 0xAC && b[9] == 0x08, "scan state layout");
    CHECK(oproto_msg_decode(OP_SCAN_STATE, b, (uint16_t)k, &d) == OPE_OK && d.u.scan_state.hz == 145500000u && d.u.scan_state.mem == 12
          && !oproto_needs_control(&d), "scan state round trip");
    b[2] = 5; CHECK(oproto_msg_decode(OP_SCAN_STATE, b, (uint16_t)k, &d) == OPE_BAD_VALUE, "scan state: stop 5");
    b[2] = 0; b[3] = 2; CHECK(oproto_msg_decode(OP_SCAN_STATE, b, (uint16_t)k, &d) == OPE_BAD_VALUE, "scan state: flag bit 1");
    CHECK(oproto_msg_encode(&m, b, OPROTO_SCAN_STATE_LEN - 1u) < 0, "scan state: no room");
}

static void t_wspr(void)   /* wspr-send-3 (second word, bit 6) */
{
    uint8_t b[128];
    struct oproto_msg m = { .type = OP_WSPR_CTL }, d;
    CHECK(OP_WSPR_CTL == 0xDA && OP_WSPR_STATE == 0xDB && OPROTO_CAP2_WSPR == 64u, "wspr: 0xDA, 0xDB, bit 6");
    CHECK(oproto_type_from(OP_WSPR_CTL) == 1 && oproto_type_from(OP_WSPR_STATE) == 2, "wspr: client to radio, radio to client");
    for (int a = 0; a < 4; a++) for (int e = 0; e < 256; e++) {   /* only the page's own figures, and any with a stop */
        const uint8_t p[7] = { (uint8_t)a, (uint8_t)e, 2, 10, 0, 0, 0 }, h[7] = { (uint8_t)a, 2, (uint8_t)e, 10, 0, 0, 0 },
                      w[7] = { (uint8_t)a, 2, 2, (uint8_t)e, 0, 0, 0 };
        const bool on = a == 1 || a == 2;
        const bool pe = a == 0 || (on && (a == 2 || e == 2 || e == 3 || e == 5 || e == 10)), he = a == 0 || (on && (e == 1 || e == 2 || e == 4 || e == 8 || e == 24)),
                   we = a == 0 || (on && (e == 2 || e == 5 || e == 10 || e == 20 || e == 50));
        CHECK(oproto_msg_decode(OP_WSPR_CTL, p, 7, &d) == (pe ? OPE_OK : OPE_BAD_VALUE), "wspr ctl %d: every %d", a, e);
        if (pe) CHECK(oproto_needs_control(&d) == (a != 0), "wspr ctl %d: control for a start alone", a);
        CHECK(oproto_msg_decode(OP_WSPR_CTL, h, 7, &d) == (he ? OPE_OK : OPE_BAD_VALUE), "wspr ctl %d: hours %d", a, e);
        CHECK(oproto_msg_decode(OP_WSPR_CTL, w, 7, &d) == (we ? OPE_OK : OPE_BAD_VALUE), "wspr ctl %d: %d x 0.1 W", a, e);
    }
    const uint8_t big[7] = { 1, 2, 2, 2, 1, 0, 0 };
    CHECK(oproto_msg_decode(OP_WSPR_CTL, big, 7, &d) == OPE_BAD_VALUE, "wspr ctl: 25.8 W isn't 0.2");
    m.u.wspr_ctl.action = OPROTO_WSPR_START; m.u.wspr_ctl.every = 10; m.u.wspr_ctl.hours = 24; m.u.wspr_ctl.dw = 50; m.u.wspr_ctl.tone = 1590;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_WSPR_CTL_LEN && b[3] == 50 && b[5] == 0x36 && b[6] == 0x06 && oproto_msg_decode(OP_WSPR_CTL, b, 7, &d) == OPE_OK, "wspr ctl layout");
    b[5] = 0x37; CHECK(oproto_msg_decode(OP_WSPR_CTL, b, 7, &d) == OPE_BAD_VALUE, "wspr ctl: 1591 Hz");
    CHECK(oproto_msg_decode(OP_WSPR_CTL, b, 6, &d) == OPE_BAD_LENGTH, "wspr ctl: short");
    memset(&m, 0, sizeof m); m.type = OP_WSPR_STATE;
    m.u.wspr_state.run = 1; m.u.wspr_state.stop = 12; m.u.wspr_state.end_s = 86400u; m.u.wspr_state.next_s = 1200;
    m.u.wspr_state.text = (const uint8_t *)"why"; m.u.wspr_state.len = 3;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_WSPR_STATE_LEN + 3 && b[4] == 12 && b[19] == 0xB0 && b[20] == 4 && b[22] == 0x51 && b[23] == 1 && b[25] == 'w', "wspr state layout");
    CHECK(oproto_msg_decode(OP_WSPR_STATE, b, (uint16_t)k, &d) == OPE_OK && d.u.wspr_state.len == 3 && d.u.wspr_state.end_s == 86400u && !oproto_needs_control(&d), "wspr state round trip");
    CHECK(oproto_msg_decode(OP_WSPR_STATE, b, OPROTO_WSPR_STATE_LEN - 1u, &d) == OPE_BAD_LENGTH, "wspr state: short");
    m.u.wspr_state.len = OPROTO_WSPR_TEXT_MAX + 1u; CHECK(oproto_msg_encode(&m, b, sizeof b) < 0, "wspr state: text too long");
    b[0] = 4; CHECK(oproto_msg_decode(OP_WSPR_STATE, b, (uint16_t)k, &d) == OPE_BAD_VALUE, "wspr state: run 4");
}

static void t_noise_state(void)
{
    uint8_t b[32];
    struct oproto_msg m = { .type = OP_NOISE_STATE }, d;
    m.u.noise_state.flags = OPROTO_NOISE_NB | OPROTO_NOISE_NOTCH; m.u.noise_state.nr_type = 1;
    m.u.noise_state.nb_pulses = 0x01020304u; m.u.noise_state.notch_hz = 800; m.u.noise_state.notch_bw_hz = 80;
    CHECK(oproto_type_from(OP_NOISE_STATE) == 2, "noise state: radio to client");
    const int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_NOISE_STATE_LEN && b[0] == 0x0A && b[1] == 1 && b[2] == 0x04 && b[5] == 0x01
          && b[6] == 0x20 && b[7] == 0x03 && b[8] == 80 && b[9] == 0, "noise state bytes");
    CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k, &d) == OPE_OK && d.u.noise_state.flags == 0x0A && d.u.noise_state.nr_type == 1
          && d.u.noise_state.nb_pulses == 0x01020304u && d.u.noise_state.notch_hz == 800 && d.u.noise_state.notch_bw_hz == 80, "noise state round trip");
    CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "noise state short");
    CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k + 1u, &d) == OPE_OK, "noise state: a later field is ignored");
    b[0] = 0x20; CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "noise flag bit 5");
    b[0] = 0x1F; b[1] = 2; CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "noise NR type 2");
    b[1] = 0; CHECK(oproto_msg_decode(OP_NOISE_STATE, b, (size_t)k, &d) == OPE_OK && d.u.noise_state.flags == 0x1F, "noise all flags");
    CHECK(oproto_msg_encode(&m, b, OPROTO_NOISE_STATE_LEN - 1u) < 0, "noise state: no room");
    CHECK(OPROTO_CAP_NOISE == (1u << 24), "noise cap bit 24");
}

static void t_crypt_state(void)
{
    uint8_t b[32];
    struct oproto_msg m = { .type = OP_CRYPT_STATE }, d;
    m.u.crypt_state.on = 1; m.u.crypt_state.slot = 3; m.u.crypt_state.id = 0x3F2A; m.u.crypt_state.last = 2;
    m.u.crypt_state.last_id = 0x1234; m.u.crypt_state.last_own = 12;
    m.u.crypt_state.bad_tags = 0x01020304u; m.u.crypt_state.replays = 0xA1B2C3D4u;
    CHECK(oproto_type_from(OP_CRYPT_STATE) == 2, "crypt state: radio to client");
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_CRYPT_STATE_LEN && b[0] == 1 && b[1] == 3 && b[2] == 0x2A && b[3] == 0x3F && b[4] == 2
          && b[5] == 0x34 && b[6] == 0x12 && b[7] == 12 && b[8] == 0x04 && b[11] == 0x01 && b[12] == 0xD4 && b[15] == 0xA1,
          "crypt state encode");
    CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k, &d) == OPE_OK && d.u.crypt_state.on == 1 && d.u.crypt_state.slot == 3
          && d.u.crypt_state.id == 0x3F2A && d.u.crypt_state.last == 2 && d.u.crypt_state.last_id == 0x1234
          && d.u.crypt_state.last_own == 12 && d.u.crypt_state.bad_tags == 0x01020304u
          && d.u.crypt_state.replays == 0xA1B2C3D4u, "crypt state round trip");
    CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "crypt state short");
    b[k] = 0;
    CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k + 1u, &d) == OPE_OK, "crypt state: a later field is ignored");
    b[0] = 2; CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "crypt state on 2");
    b[0] = 1; b[1] = 4; CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "crypt state slot 4");
    b[1] = 3; b[4] = 7; CHECK(oproto_msg_decode(OP_CRYPT_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "crypt state last 7");
    CHECK(oproto_msg_encode(&m, b, OPROTO_CRYPT_STATE_LEN - 1u) < 0, "crypt state: no room");
}

static void t_hop_state(void)
{
    uint8_t b[64];
    struct oproto_msg m = { .type = OP_HOP_STATE }, d;
    m.u.hop_state.on = 1; m.u.hop_state.rate = 10; m.u.hop_state.n = 1000; m.u.hop_state.time = OPROTO_HOP_TIME_BURST;
    m.u.hop_state.synced = 1; m.u.hop_state.slot = 0x0102030405060708ull; m.u.hop_state.refused = 0xA1B2C3D4u;
    CHECK(oproto_type_from(OP_HOP_STATE) == 2, "hop state: radio to client");
    const int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_HOP_STATE_LEN && b[0] == 1 && b[1] == 10 && b[2] == 0xE8 && b[3] == 0x03 && b[4] == 3 && b[5] == 1
          && b[6] == 0x08 && b[13] == 0x01 && b[14] == 0xD4 && b[17] == 0xA1, "hop state bytes");
    CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k, &d) == OPE_OK && d.u.hop_state.on == 1 && d.u.hop_state.rate == 10
          && d.u.hop_state.n == 1000 && d.u.hop_state.time == 3 && d.u.hop_state.synced == 1
          && d.u.hop_state.slot == 0x0102030405060708ull && d.u.hop_state.refused == 0xA1B2C3D4u, "hop state round trip");
    CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "hop state short");
    b[18] = 0x55;
    CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k + 1u, &d) == OPE_OK, "hop state: a later field is ignored");
    b[0] = 2; CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "hop state on 2");
    b[0] = 1; b[4] = 4; CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k, &d) == OPE_OK && d.u.hop_state.time == OPROTO_HOP_TIME_OWN, "hop state time 4, own clock");
    b[4] = 5; CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "hop state time 5");
    b[4] = 3; b[2] = 0xE9; CHECK(oproto_msg_decode(OP_HOP_STATE, b, (size_t)k, &d) == OPE_BAD_VALUE, "hop state 1001 channels");
    CHECK(oproto_msg_encode(&m, b, OPROTO_HOP_STATE_LEN - 1u) < 0, "hop state: no room");
    CHECK(OPROTO_CAP_HOP == (1u << 20), "hop cap bit 20");
}

/* TIME_SET (0xA6): client to radio, control, u64 UTC ms and u16 round trip */
static void t_time_set(void)
{
    uint8_t b[16]; int k;
    struct oproto_msg m = { .type = OP_TIME_SET }, d;
    m.u.time_set.utc_ms = 1796256000123ull; m.u.time_set.rtt_ms = 80;
    CHECK(oproto_type_from(OP_TIME_SET) == 1 && oproto_needs_control(&m), "time set: client to radio, needs control");
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_TIME_SET_LEN && memcmp(b, "\x7B\x68\x33\x39\xA2\x01\x00\x00\x50\x00", 10) == 0, "time set bytes");
    CHECK(oproto_msg_decode(OP_TIME_SET, b, (size_t)k, &d) == OPE_OK && d.u.time_set.utc_ms == 1796256000123ull && d.u.time_set.rtt_ms == 80, "time set round trip");
    CHECK(oproto_msg_decode(OP_TIME_SET, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "time set short");
    CHECK(oproto_msg_encode(&m, b, OPROTO_TIME_SET_LEN - 1u) < 0, "time set: no room");
}

/* KEY_LIST, KEY_SET, KEY_CLEAR: both ways, refusals, and KEY_SET only over USB or Bluetooth */
static void t_keys(void)
{
    static const uint8_t master[32] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                        17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 };
    uint8_t b[256];
    struct oproto_msg m, d;
    int k;
    CHECK(oproto_type_from(OP_KEY_LIST) == 3 && oproto_type_from(OP_KEY_SET) == 1 && oproto_type_from(OP_KEY_CLEAR) == 1, "key directions");
    memset(&m, 0, sizeof m); m.type = OP_KEY_LIST; m.u.key_list.ask = true;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 0 && oproto_msg_decode(OP_KEY_LIST, b, 0, &d) == OPE_OK && d.u.key_list.ask, "key list ask");
    memset(&m, 0, sizeof m); m.type = OP_KEY_LIST; m.u.key_list.n = 4;
    m.u.key_list.slot[0].present = 1; m.u.key_list.slot[0].id = 0x3F2A; m.u.key_list.slot[0].net_len = 7;
    m.u.key_list.slot[0].net = (const uint8_t *)"TESTNET";
    m.u.key_list.slot[2].present = 1; m.u.key_list.slot[2].id = 0xD789;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 + 4 * 4 + 7 && oproto_msg_decode(OP_KEY_LIST, b, (size_t)k, &d) == OPE_OK && !d.u.key_list.ask && d.u.key_list.n == 4 &&
          d.u.key_list.slot[0].id == 0x3F2A && d.u.key_list.slot[0].net_len == 7 && !memcmp(d.u.key_list.slot[0].net, "TESTNET", 7) &&
          d.u.key_list.slot[1].present == 0 && d.u.key_list.slot[2].id == 0xD789, "key list both ways");
    CHECK(oproto_msg_decode(OP_KEY_LIST, b, (size_t)k - 1, &d) == OPE_BAD_LENGTH, "key list cut short");
    b[0] = 5; CHECK(oproto_msg_decode(OP_KEY_LIST, b, (size_t)k, &d) == OPE_BAD_VALUE, "key list of 5");
    m.u.key_list.slot[3].net_len = 13; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "key list net of 13 not encoded");
    memset(&m, 0, sizeof m); m.type = OP_KEY_SET; m.u.key_set.slot = 3; m.u.key_set.net_len = 4;
    m.u.key_set.net = (const uint8_t *)"TEST"; m.u.key_set.master = master;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 38 && oproto_msg_decode(OP_KEY_SET, b, (size_t)k, &d) == OPE_OK && d.u.key_set.slot == 3 && d.u.key_set.net_len == 4 &&
          !memcmp(d.u.key_set.net, "TEST", 4) && !memcmp(d.u.key_set.master, master, 32), "key set both ways");
    CHECK(oproto_msg_decode(OP_KEY_SET, b, 37, &d) == OPE_BAD_LENGTH && oproto_msg_decode(OP_KEY_SET, b, 39, &d) == OPE_BAD_LENGTH, "key set length");
    b[0] = 4; CHECK(oproto_msg_decode(OP_KEY_SET, b, 38, &d) == OPE_BAD_VALUE, "key set slot 4");
    m.u.key_set.slot = 4; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "key set slot 4 not encoded");
    memset(&m, 0, sizeof m); m.type = OP_KEY_CLEAR; m.u.key_clear.slot = OPROTO_KEY_ALL;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1 && oproto_msg_decode(OP_KEY_CLEAR, b, 1, &d) == OPE_OK && d.u.key_clear.slot == 0xFF, "key clear all");
    b[0] = 4; CHECK(oproto_msg_decode(OP_KEY_CLEAR, b, 1, &d) == OPE_BAD_VALUE && oproto_msg_decode(OP_KEY_CLEAR, b, 0, &d) == OPE_BAD_LENGTH, "key clear refusals");
    /* the links */
    memset(&m, 0, sizeof m); m.type = OP_KEY_SET; m.u.key_set.slot = 0; m.u.key_set.net_len = 4;
    m.u.key_set.net = (const uint8_t *)"TEST"; m.u.key_set.master = master;
    m.type = OP_KEY_CLEAR; CHECK(oproto_needs_control(&m), "key clear needs control");
    m.type = OP_KEY_SET; CHECK(oproto_needs_control(&m), "key set needs control");
    const uint8_t kinds[] = { OPL_USB, OPL_BT, OPL_LAN };
    for (unsigned i = 0; i < 3; i++) {
        struct oproto_link l;
        memset(&A, 0, sizeof A);
        oproto_link_init(&l, kinds[i], 6, 0, 0x1FFu | OPROTO_CAP_CRYPT, &H, &A);
        l.hello = 1; l.access = OPA_LISTEN;
        client(&l, &m, 9, 10);
        CHECK(A.msgs == 0 && A.sn > 6 && A.sent[4] == OP_ERROR && A.sent[6] == OPE_LISTEN_ONLY, "key set listen-only on link %u", i);
        A.sn = 0; l.access = OPA_CONTROL;
        client(&l, &m, 10, 20);
        if (kinds[i] == OPL_LAN)
            CHECK(A.msgs == 0 && A.sn > 6 && A.sent[4] == OP_ERROR && A.sent[6] == OPE_LINK_REFUSED, "key set refused on LAN");
        else
            CHECK(A.msgs == 1 && A.last_type == OP_KEY_SET, "key set taken on link %u", i);
        uint8_t z = 0;
        for (unsigned j = 0; j < 32; j++) z |= l.dec.buf[OPROTO_HEADER + 6 + j];
        CHECK(z == 0, "master wiped from the frame buffer on link %u", i);
    }
}

/* sec-fixes-1: however a KEY_SET ends, no four bytes of its key in a row stay in the link */
static bool key_left(const struct oproto_link *l, const uint8_t key[32])
{
    const uint8_t *p = (const uint8_t *)l;
    for (size_t i = 0; i + 4 <= sizeof *l; i++)
        for (size_t j = 0; j + 4 <= 32; j++)
            if (!memcmp(p + i, key + j, 4)) return true;
    return false;
}
static size_t raw_frame(uint8_t type, uint8_t seq, const uint8_t *p, size_t len, uint8_t *f)
{
    const uint8_t head[OPROTO_HEADER] = { OPROTO_SYNC0, OPROTO_SYNC1, (uint8_t)len, (uint8_t)(len >> 8), type, seq };
    memcpy(f, head, sizeof head);
    memcpy(f + OPROTO_HEADER, p, len);
    const uint16_t c = oproto_crc16(f + 2, len + 4u);
    f[OPROTO_HEADER + len] = (uint8_t)c; f[OPROTO_HEADER + len + 1u] = (uint8_t)(c >> 8);
    return len + OPROTO_HEADER + 2u;
}
static void t_key_wipe(void)
{
    static const char *const how[] = { "taken", "listen-only", "on a LAN link", "before HELLO", "a bad net name", "slot 5", "a byte too long",
        "a byte too short", "a wrong CRC", "cut off, then an old gap", "cut off, then the link closed", "inside a damaged frame", "behind a damaged frame's start" };
    uint8_t key[32], f[OPROTO_FRAME_MAX], in[OPROTO_FRAME_MAX], ping[32];
    for (int i = 0; i < 32; i++) key[i] = (uint8_t)(0x41 + 3 * i);
    struct oproto_msg m = { .type = OP_KEY_SET }, g = { .type = OP_PING };
    m.u.key_set.slot = 1; m.u.key_set.net_len = 4; m.u.key_set.net = (const uint8_t *)"TEST"; m.u.key_set.master = key;
    const size_t pn = oproto_frame_msg(&g, 77, ping, sizeof ping);
    for (int h = 0; h < (int)(sizeof how / sizeof how[0]); h++)
        for (int behind = 0; behind < 2; behind++) {        /* the next frame's bytes in the same feed, or none */
            struct oproto_link l;
            memset(&A, 0, sizeof A);
            oproto_link_init(&l, h == 2 ? OPL_LAN : OPL_USB, 6, 0, 0x1FFu | OPROTO_CAP_CRYPT, &H, &A);
            l.hello = h != 3; l.access = h == 1 ? OPA_LISTEN : OPA_CONTROL;
            size_t n = oproto_frame_msg(&m, 5, in, sizeof in);
            uint8_t *const p = in + OPROTO_HEADER;
            size_t len = n - OPROTO_HEADER - 2u;
            if (h == 4) p[3] = 0x07;
            if (h == 5) p[0] = 4;
            if (h == 6) p[len++] = 0x41;
            if (h == 7) len--;
            if (h >= 4 && h <= 7) {
                n = raw_frame(OP_KEY_SET, 5, p, len, f);
                CHECK(n > 0, "%s: a frame", how[h]);
            } else
                memcpy(f, in, n);
            if (h == 8) f[n - 1] ^= 0x55;
            if (h == 11 || h == 12) {           /* the length runs over it: it comes out of the resync, or stays cut */
                memmove(f + OPROTO_HEADER, f, n);
                const uint8_t head[OPROTO_HEADER] = { OPROTO_SYNC0, OPROTO_SYNC1, (uint8_t)n, 0, OP_PING, 1 };
                memcpy(f, head, sizeof head);
                n += OPROTO_HEADER;
                if (h == 11) { f[n++] = 0; f[n++] = 0; }
            }
            if (h == 9 || h == 10) n -= 6;
            oproto_link_rx(&l, f, n, 1000);
            if (behind && h != 9 && h != 10) oproto_link_rx(&l, ping, pn, 1000);
            if (h == 9) oproto_link_rx(&l, ping, behind ? pn : 1, 1000 + OPROTO_IDLE_MS);
            if (h == 10) oproto_link_close(&l);
            if (h == 12 && !behind) oproto_link_rx(&l, ping, 2, 1000);  /* the last two bytes it waits for */
            CHECK(A.msgs == (h == 0 || h == 11 || h == 12), "KEY_SET %s: %d handled", how[h], A.msgs);
            CHECK(!key_left(&l, key), "KEY_SET %s%s: no key left in the link", how[h], behind ? ", a frame behind it" : "");
        }
}

/* SSTV (cap bit 26): a row's part, the send's arm and stop, the send's state */
/* WeFax: a line's parts packed 4 bits a pixel (the last part odd), the state, the refusals */
static void t_update(void)
{
    struct oproto_msg m, d;
    static uint8_t b[OPROTO_PAYLOAD_MAX], data[OPROTO_UPD_CHUNK_MAX];
    CHECK(OP_UPDATE_BEGIN == 0xB8 && OP_UPDATE_GET == 0xBF && OPROTO_CAP_UPDATE == (1u << 28) && OPROTO_MINOR == 6u, "update: 0xB8-0xBF, bit 28, 1.5 (now 1.6, power-steps)");
    CHECK(oproto_type_from(OP_UPDATE_BEGIN) == 1 && oproto_type_from(OP_UPDATE_CHUNK) == 1 && oproto_type_from(OP_UPDATE_END) == 1
          && oproto_type_from(OP_FLASH_READ) == 1 && oproto_type_from(OP_UPDATE_GET) == 1 && oproto_type_from(OP_UPDATE_STATE) == 2
          && oproto_type_from(OP_UPDATE_ACK) == 2 && oproto_type_from(OP_FLASH_DATA) == 2, "update: directions");
    const uint8_t ctl[] = { OP_UPDATE_BEGIN, OP_UPDATE_CHUNK, OP_UPDATE_END, OP_FLASH_READ };
    for (unsigned i = 0; i < sizeof ctl; i++) { memset(&m, 0, sizeof m); m.type = ctl[i]; CHECK(oproto_needs_control(&m), "update: 0x%02X needs control", ctl[i]); }
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_GET; m.u.upd_get.has_size = true; m.u.upd_get.size = 4096;
    CHECK(!oproto_needs_control(&m) && oproto_msg_encode(&m, b, sizeof b) == 4, "UPDATE_GET: no control, a size");
    m.u.upd_get.size = 0; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_GET: size 0 refused");
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN; m.u.upd_begin.size = 4096; m.u.upd_begin.chunk = 992;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == (int)OPROTO_UPD_BEGIN_LEN, "UPDATE_BEGIN: 72 bytes");
    m.u.upd_begin.chunk = 48; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: chunk 48 refused");
    m.u.upd_begin.chunk = 1024; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: chunk 1024 refused");
    m.u.upd_begin.chunk = 32; m.u.upd_begin.size = OPROTO_UPD_END + 1u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: past sector 11");
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.offset = OPROTO_UPD_END - 992u; m.u.upd_chunk.len = 992; m.u.upd_chunk.data = data;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1000 && oproto_msg_decode(OP_UPDATE_CHUNK, b, (size_t)k, &d) == OPE_OK && d.u.upd_chunk.len == 992, "UPDATE_CHUNK: 992 bytes at the end of sector 11");
    m.u.upd_chunk.offset = OPROTO_UPD_STOCK_END - 992u; CHECK(oproto_msg_encode(&m, b, sizeof b) > 0, "UPDATE_CHUNK: 992 bytes at the end of sector 11");
    m.u.upd_chunk.offset += 32u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_CHUNK: past sector 11");
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN; m.u.upd_begin.size = OPROTO_UPD_STOCK_END; m.u.upd_begin.chunk = 992;
    m.u.upd_begin.flags = OPROTO_UPD_FLAG_STOCK; k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 73 && oproto_msg_decode(OP_UPDATE_BEGIN, b, (size_t)k, &d) == OPE_OK && d.u.upd_begin.flags == OPROTO_UPD_FLAG_STOCK
          && d.u.upd_begin.size == OPROTO_UPD_STOCK_END, "UPDATE_BEGIN: the stock flag, 73 bytes, to the end of sector 11");
    m.u.upd_begin.size = OPROTO_UPD_STOCK_END + 1u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: stock, past sector 11");
    m.u.upd_begin.size = 4096; m.u.upd_begin.flags = 2; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: an unknown flag");
    m.u.upd_begin.flags = 0; k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 72 && oproto_msg_decode(OP_UPDATE_BEGIN, b, (size_t)k, &d) == OPE_OK && d.u.upd_begin.flags == 0, "UPDATE_BEGIN: no flag, 72 bytes");
    memset(&m, 0, sizeof m); m.type = OP_FLASH_READ; m.u.flash_read.len = (uint16_t)OPROTO_UPD_READ_MAX;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 6, "FLASH_READ: 1020 bytes");
    m.u.flash_read.len++; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "FLASH_READ: 1021 refused");
    m.u.flash_read.len = 1; m.u.flash_read.offset = OPROTO_UPD_END; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "FLASH_READ: sector 12 refused");
}

static void t_wefax(void)
{
    struct oproto_msg m, d;
    uint8_t b[400], px[OPROTO_WEFAX_PART / 2u];
    for (unsigned i = 0; i < sizeof px; i++) px[i] = (uint8_t)(i * 13u);
    CHECK(oproto_type_from(OP_WEFAX_LINE) == 2 && oproto_type_from(OP_WEFAX_STATE) == 2 && OPROTO_CAP_WEFAX == (1u << 27)
          && OP_WEFAX_LINE == 0xB4 && OP_WEFAX_STATE == 0xB5, "wefax directions, cap bit 27");
    memset(&m, 0, sizeof m); m.type = OP_WEFAX_LINE; m.u.wefax_line.pic = 3; m.u.wefax_line.line = 1200;
    m.u.wefax_line.width = 1809; m.u.wefax_line.x0 = 640; m.u.wefax_line.n = 640; m.u.wefax_line.px = px;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 327, "wefax line: 7 + 320 bytes, %d", k);
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_OK && d.u.wefax_line.pic == 3 && d.u.wefax_line.line == 1200
          && d.u.wefax_line.width == 1809 && d.u.wefax_line.x0 == 640 && d.u.wefax_line.n == 640
          && memcmp(d.u.wefax_line.px, px, 320) == 0, "wefax line back");
    m.u.wefax_line.x0 = 1280; m.u.wefax_line.n = 529;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 7 + 265 && oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_OK && d.u.wefax_line.n == 529,
          "wefax line: the last part, 529 pixels in 265 bytes");
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k - 1u, &d) == OPE_OK && d.u.wefax_line.n == 528, "wefax line: a short last part is its bytes");
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k + 1u, &d) == OPE_BAD_LENGTH, "wefax line: a byte past the width");
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, 7u, &d) == OPE_BAD_LENGTH, "wefax line: no pixels");
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, 6u, &d) == OPE_BAD_LENGTH, "wefax line: short head");
    b[5] = 0x01; b[6] = 0x05;
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_BAD_VALUE, "wefax line: x0 odd");
    b[5] = 0x12; b[6] = 0x07;
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_BAD_VALUE, "wefax line: x0 at the width");
    b[5] = 0; b[6] = 0; b[3] = 0x12; b[4] = 0x07;
    CHECK(oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_BAD_VALUE, "wefax line: width 1810");
    m.u.wefax_line.width = 905; m.u.wefax_line.x0 = 0; m.u.wefax_line.n = 640;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 327 && oproto_msg_decode(OP_WEFAX_LINE, b, (size_t)k, &d) == OPE_OK && d.u.wefax_line.n == 640, "wefax line: IOC 288's first part");
    memset(&m, 0, sizeof m); m.type = OP_WEFAX_STATE; m.u.wefax_state.state = OPROTO_WEFAX_RECEIVING; m.u.wefax_state.lpm = 120;
    m.u.wefax_state.ioc = 576; m.u.wefax_state.offset_dhz = -623; m.u.wefax_state.lines = 1350;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 9 && oproto_msg_decode(OP_WEFAX_STATE, b, (size_t)k, &d) == OPE_OK && d.u.wefax_state.state == 2 && d.u.wefax_state.lpm == 120
          && d.u.wefax_state.ioc == 576 && d.u.wefax_state.offset_dhz == -623 && d.u.wefax_state.lines == 1350, "wefax state back");
    CHECK(oproto_msg_decode(OP_WEFAX_STATE, b, 8u, &d) == OPE_BAD_LENGTH, "wefax state: short");
    b[0] = 4;
    CHECK(oproto_msg_decode(OP_WEFAX_STATE, b, 9u, &d) == OPE_BAD_VALUE, "wefax state: state 4 unknown");
}
static void t_sstv(void)
{
    struct oproto_msg m, d;
    uint8_t b[400], px[OPROTO_SSTV_PART * 2u];
    for (unsigned i = 0; i < sizeof px; i++) px[i] = (uint8_t)(i * 7u);
    CHECK(oproto_type_from(OP_SSTV_ROW) == 2 && oproto_type_from(OP_SSTV_TX) == 2 && oproto_type_from(OP_SSTV_SEND) == 1
          && oproto_type_from(OP_SSTV_PUT) == 1 && OPROTO_CAP_SSTV == (1u << 26), "sstv directions, cap bit 26");
    memset(&m, 0, sizeof m); m.type = OP_SSTV_ROW; m.u.sstv_row.pic = 7; m.u.sstv_row.mode = 3; m.u.sstv_row.row = 495;
    m.u.sstv_row.x0 = 480; m.u.sstv_row.n = 160; m.u.sstv_row.px = px;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 326, "sstv row: 6 + 320 bytes, %d", k);
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, (size_t)k, &d) == OPE_OK && d.u.sstv_row.pic == 7 && d.u.sstv_row.mode == 3
          && d.u.sstv_row.row == 495 && d.u.sstv_row.x0 == 480 && d.u.sstv_row.n == 160 && memcmp(d.u.sstv_row.px, px, 320) == 0, "sstv row back");
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, (size_t)k - 1u, &d) == OPE_BAD_LENGTH, "sstv row: an odd byte");
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, 6u, &d) == OPE_BAD_LENGTH, "sstv row: no pixels");
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, 5u, &d) == OPE_BAD_LENGTH, "sstv row: short head");
    b[4] = 0xE1; b[5] = 0x01;
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, (size_t)k, &d) == OPE_BAD_VALUE, "sstv row: x0 481 + 160 past 640");
    b[4] = 0; b[5] = 0; b[1] = 4;
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, (size_t)k, &d) == OPE_BAD_VALUE, "sstv row: mode 4 unknown");
    b[1] = 0; b[2] = 0xF0; b[3] = 0x01;
    CHECK(oproto_msg_decode(OP_SSTV_ROW, b, (size_t)k, &d) == OPE_BAD_VALUE, "sstv row: row 496 past the tallest");
    m.type = OP_SSTV_PUT; m.u.sstv_row.pic = 0;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 326 && oproto_msg_decode(OP_SSTV_PUT, b, (size_t)k, &d) == OPE_OK && d.u.sstv_row.row == 495 && oproto_needs_control(&m), "sstv put, control");
    memset(&m, 0, sizeof m); m.type = OP_SSTV_SEND; m.u.sstv_send.action = 1; m.u.sstv_send.mode = 2;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 2 && oproto_msg_decode(OP_SSTV_SEND, b, 2u, &d) == OPE_OK && d.u.sstv_send.mode == 2 && oproto_needs_control(&m), "sstv arm, control");
    CHECK(oproto_msg_decode(OP_SSTV_SEND, b, 1u, &d) == OPE_BAD_LENGTH, "sstv send short");
    b[0] = 2; CHECK(oproto_msg_decode(OP_SSTV_SEND, b, 2u, &d) == OPE_BAD_VALUE, "sstv send: action 2");
    b[0] = 1; b[1] = 4; CHECK(oproto_msg_decode(OP_SSTV_SEND, b, 2u, &d) == OPE_BAD_VALUE, "sstv arm: mode 4");
    b[0] = 0; CHECK(oproto_msg_decode(OP_SSTV_SEND, b, 2u, &d) == OPE_OK, "sstv stop: any mode");
    m.u.sstv_send.action = 0; CHECK(!oproto_needs_control(&m), "a stop needs no control");
    memset(&m, 0, sizeof m); m.type = OP_SSTV_TX; m.u.sstv_tx.state = OPROTO_SSTV_SENDING; m.u.sstv_tx.mode = 1;
    m.u.sstv_tx.want = 300; m.u.sstv_tx.row = 297; m.u.sstv_tx.late = 2;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 8 && oproto_msg_decode(OP_SSTV_TX, b, 8u, &d) == OPE_OK && d.u.sstv_tx.want == 300 && d.u.sstv_tx.row == 297
          && d.u.sstv_tx.late == 2 && d.u.sstv_tx.state == 2, "sstv tx back");
    b[0] = 5; CHECK(oproto_msg_decode(OP_SSTV_TX, b, 8u, &d) == OPE_BAD_VALUE, "sstv tx: state 5");
    /* the send's ends: done at the last row, stopped (by a stop, an unkey or Crypt), with the late count */
    for (uint8_t st = OPROTO_SSTV_DONE; st <= OPROTO_SSTV_STOPPED; st++) {
        memset(&m, 0, sizeof m); m.type = OP_SSTV_TX; m.u.sstv_tx.state = st; m.u.sstv_tx.mode = 3;
        m.u.sstv_tx.want = 496; m.u.sstv_tx.row = 496; m.u.sstv_tx.late = 65535;
        k = oproto_msg_encode(&m, b, sizeof b);
        CHECK(k == 8 && oproto_msg_decode(OP_SSTV_TX, b, 8u, &d) == OPE_OK && d.u.sstv_tx.state == st && d.u.sstv_tx.mode == 3
              && d.u.sstv_tx.want == 496 && d.u.sstv_tx.late == 65535, "sstv tx state %u back", st);
    }
    /* a put's last pixel of the widest row, and a stop's SSTV_SEND from any link */
    memset(&m, 0, sizeof m); m.type = OP_SSTV_PUT; m.u.sstv_row.mode = 3; m.u.sstv_row.row = 0; m.u.sstv_row.x0 = 639;
    m.u.sstv_row.n = 1; m.u.sstv_row.px = px;
    k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 8 && oproto_msg_decode(OP_SSTV_PUT, b, 8u, &d) == OPE_OK && d.u.sstv_row.x0 == 639 && d.u.sstv_row.n == 1
          && d.u.sstv_row.px[0] == px[0] && d.u.sstv_row.px[1] == px[1], "sstv put: pixel 639");
    b[4] = 0x80; b[5] = 0x02;
    CHECK(oproto_msg_decode(OP_SSTV_PUT, b, 8u, &d) == OPE_BAD_VALUE, "sstv put: x0 640");
}

/* settings-link: SET_DESC, SET_DESC_R at a client's longest payload of 64, SET_TEXT */
static void test_settab(void)
{
    uint8_t b[OPROTO_PAYLOAD_MAX];
    struct oproto_msg m, d;
    memset(&m, 0, sizeof m);
    m.type = OP_SET_DESC; m.u.set_desc.item = 0x41EA; m.u.set_desc.from = 3;
    int n = oproto_msg_encode(&m, b, sizeof b);
    CHECK(n == 4 && b[0] == 0xEA && b[1] == 0x41 && b[2] == 3 && b[3] == 0, "SET_DESC: u16 id, u16 from");
    CHECK(oproto_msg_decode(OP_SET_DESC, b, 4, &d) == OPE_OK && d.u.set_desc.item == 0x41EA && d.u.set_desc.from == 3, "SET_DESC back");
    CHECK(oproto_msg_decode(OP_SET_DESC, b, 3, &d) == OPE_BAD_LENGTH, "SET_DESC short");
    static const uint8_t names[] = { 7, 'F', 'i', 'l', 't', 'e', 'r', 's', 8, 'R', 'e', 'g', 'i', 'o', 'n', 'a', 'l' };
    static const char help[] = "Filters by default: TX wherever the filters and PA cover them.";
    memset(&m, 0, sizeof m);
    m.type = OP_SET_DESC_R; m.u.set_desc_r.item = 0x41EA; m.u.set_desc_r.count = 3; m.u.set_desc_r.step = 1;
    m.u.set_desc_r.unit = (const uint8_t *)" s"; m.u.set_desc_r.unit_len = 2;
    m.u.set_desc_r.help = (const uint8_t *)help; m.u.set_desc_r.help_len = 64 - 10 - 2 - 2 - 17;
    m.u.set_desc_r.names = names; m.u.set_desc_r.names_len = sizeof names;
    n = oproto_msg_encode(&m, b, 64);
    CHECK(n == 64, "SET_DESC_R from 0 fills a 64-byte payload exactly: %d", n);
    CHECK(oproto_msg_encode(&m, b, 63) < 0, "and a byte more does not fit 63");
    memset(&d, 0, sizeof d);
    CHECK(n == 64 && oproto_msg_decode(OP_SET_DESC_R, b, 64, &d) == OPE_OK && d.u.set_desc_r.count == 3 && d.u.set_desc_r.step == 1
          && d.u.set_desc_r.unit_len == 2 && memcmp(d.u.set_desc_r.unit, " s", 2) == 0 && d.u.set_desc_r.help_len == 33
          && memcmp(d.u.set_desc_r.help, help, 33) == 0 && d.u.set_desc_r.names_len == sizeof names
          && memcmp(d.u.set_desc_r.names, names, sizeof names) == 0, "SET_DESC_R from 0 back");
    CHECK(oproto_msg_decode(OP_SET_DESC_R, b, 63, &d) == OPE_BAD_LENGTH, "SET_DESC_R with its last name cut short");
    m.u.set_desc_r.from = 2; m.u.set_desc_r.names = names + 8; m.u.set_desc_r.names_len = 9;
    n = oproto_msg_encode(&m, b, 64);
    CHECK(n == 19, "SET_DESC_R from 2: no unit or help, %d", n);
    memset(&d, 0, sizeof d);
    CHECK(oproto_msg_decode(OP_SET_DESC_R, b, (size_t)n, &d) == OPE_OK && d.u.set_desc_r.from == 2 && d.u.set_desc_r.unit_len == 0
          && d.u.set_desc_r.names_len == 9, "SET_DESC_R from 2 back");
    m.u.set_desc_r.from = 3;
    n = oproto_msg_encode(&m, b, 64);
    CHECK(oproto_msg_decode(OP_SET_DESC_R, b, (size_t)n, &d) == OPE_BAD_VALUE, "names past the choice count");
    m.u.set_desc_r.from = 0; m.u.set_desc_r.unit_len = OPROTO_UNIT_MAX + 1;
    CHECK(oproto_msg_encode(&m, b, sizeof b) < 0, "a unit past 8 bytes is not sent");
    char t[34];
    memset(t, 'a', sizeof t);
    memset(&m, 0, sizeof m);
    m.type = OP_SET_TEXT; m.u.set_text.item = 0x4123; m.u.set_text.text = (const uint8_t *)t; m.u.set_text.text_len = 32;
    n = oproto_msg_encode(&m, b, sizeof b);
    CHECK(n == 35 && oproto_msg_decode(OP_SET_TEXT, b, 35, &d) == OPE_OK && d.u.set_text.item == 0x4123 && d.u.set_text.text_len == 32,
          "SET_TEXT of 32");
    CHECK(oproto_needs_control(&m), "SET_TEXT needs control");
    m.u.set_text.text_len = 33;
    CHECK(oproto_msg_encode(&m, b, sizeof b) < 0, "SET_TEXT of 33 is not sent");
    b[2] = 33;
    memset(b + 3, 'a', 33);
    CHECK(oproto_msg_decode(OP_SET_TEXT, b, 36, &d) == OPE_BAD_VALUE, "SET_TEXT of 33 refused");
    m.type = OP_SET_DESC;
    CHECK(!oproto_needs_control(&m), "SET_DESC needs no control");
    memset(&m, 0, sizeof m);
    m.type = OP_MENU_ITEM; m.u.menu_item.item = 0x4001; m.u.menu_item.parent = 0xD001; m.u.menu_item.kind = OPMK_TEXT;
    m.u.menu_item.flags = OPROTO_MF_ON | OPROTO_MF_HIDDEN;
    n = oproto_msg_encode(&m, b, sizeof b);
    CHECK(oproto_msg_decode(OP_MENU_ITEM, b, (size_t)n, &d) == OPE_OK && d.u.menu_item.kind == 6 && d.u.menu_item.flags == 9, "MENU_ITEM kind 6");
    b[4] = 7;
    CHECK(oproto_msg_decode(OP_MENU_ITEM, b, (size_t)n, &d) == OPE_BAD_VALUE, "MENU_ITEM kind 7 refused");
}

/* link-fix: a reply of many frames through a small ring, sent as the ring has room */
struct pg_ring { uint8_t b[200]; size_t n, max; int over; };
static struct pg_ring PR;
static void pg_send(void *ctx, const uint8_t *f, size_t n)
{
    struct pg_ring *r = ctx;
    if (r->n + n > sizeof r->b) { r->over++; return; }   /* what the CDC ring would lose */
    memcpy(r->b + r->n, f, n); r->n += n;
    if (r->n > r->max) r->max = r->n;
}
static size_t pg_room(void *ctx) { const struct pg_ring *r = ctx; return sizeof r->b - r->n; }
static void pg_nomsg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m) { (void)ctx; (void)l; (void)seq; (void)m; }
static void pg_nodrop(void *ctx, struct oproto_link *l, uint8_t reason) { (void)ctx; (void)l; (void)reason; }
static const struct oproto_handlers PH = { pg_send, pg_nomsg, pg_nodrop, pg_room, NULL };
static bool pg_skip;                     /* every 7th index from 3 has no frame (an empty channel) */
static bool pg_item(void *ctx, uint16_t i, struct oproto_msg *m)
{
    (void)ctx;
    if (pg_skip && i % 7u == 3u) return false;
    m->type = OP_MENU_END; m->u.menu_end.next = i;   /* any small frame that carries i */
    return true;
}
static void pg_last(void *ctx, uint16_t end, struct oproto_msg *m) { (void)ctx; m->type = OP_CHAN_END; m->u.chan_end.next = end; }
struct pg_seen { int items, ends, after_end, bad; uint16_t want, end_next; };
static void pg_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    struct pg_seen *s = ctx;
    struct oproto_msg m;
    if (seq != 9 || oproto_msg_decode(type, p, len, &m) != OPE_OK) { s->bad++; return; }
    if (s->ends) s->after_end++;
    if (type == OP_CHAN_END) { s->ends++; s->end_next = m.u.chan_end.next; return; }
    while (pg_skip && s->want % 7u == 3u) s->want++;
    if (type != OP_MENU_END || m.u.menu_end.next != s->want) s->bad++;
    s->want++; s->items++;
}
static void pg_drain(struct oproto_dec *d, struct pg_seen *s, size_t k)
{
    if (k > PR.n) k = PR.n;
    for (size_t i = 0; i < k; i++) oproto_dec_feed(d, PR.b[i], 0, pg_frame, s);
    memmove(PR.b, PR.b + k, PR.n - k); PR.n -= k;
}

static void t_pager(void)
{
    struct oproto_link l;
    struct oproto_pager pg = { pg_item, pg_last, NULL, 0, 0, 0, 0 };
    struct oproto_dec d;
    struct pg_seen s;
    memset(&PR, 0, sizeof PR); memset(&s, 0, sizeof s);
    oproto_dec_init(&d);
    oproto_link_init(&l, OPL_USB, 1, 0, 0, &PH, &PR);
    l.hello = 1;
    pg_skip = false;
    CHECK(oproto_pager_start(&pg, 0, 1000, 9) && !oproto_pager_start(&pg, 0, 5, 10) && pg.end == 1000, "pager: one at a time");
    int pumps = 0;
    while (oproto_pager_pump(&pg, &l, 24) && pumps < 100000) { pumps++; pg_drain(&d, &s, 37); }
    pg_drain(&d, &s, PR.n);
    CHECK(s.items == 1000 && s.ends == 1 && s.after_end == 0 && s.bad == 0 && s.end_next == 1000,
          "pager: 1000 in order, CHAN_END last (%d %d %d %d)", s.items, s.ends, s.after_end, s.bad);
    CHECK(PR.over == 0 && PR.max <= sizeof PR.b - 24 && pumps > 100 && !pg.active, "pager: never past the room (%d %zu %d)", PR.over, PR.max, pumps);
    CHECK(!oproto_pager_pump(&pg, &l, 0) && PR.n == 0, "pager: done, nothing more sent");
    /* empty indexes skipped, a range larger than one pump's skips */
    memset(&s, 0, sizeof s); pg_skip = true;
    CHECK(oproto_pager_start(&pg, 0, 1000, 9), "pager: again once done");
    for (pumps = 0; oproto_pager_pump(&pg, &l, 0) && pumps < 100000; pumps++) pg_drain(&d, &s, 50);
    pg_drain(&d, &s, PR.n);
    CHECK(s.items == 857 && s.ends == 1 && s.after_end == 0 && s.bad == 0 && s.end_next == 1000 && PR.over == 0, "pager: skips (%d %d)", s.items, s.bad);
    /* the link closes mid-reply: the reply ends, nothing more is sent, and a new one may start */
    memset(&s, 0, sizeof s); pg_skip = false;
    CHECK(oproto_pager_start(&pg, 0, 1000, 9), "pager: start");
    for (int i = 0; i < 20; i++) { (void)oproto_pager_pump(&pg, &l, 0); pg_drain(&d, &s, 37); }
    oproto_link_close(&l);
    const size_t was = PR.n;
    CHECK(!oproto_pager_pump(&pg, &l, 0) && !pg.active && PR.n == was, "pager: ends at a closed link");
    pg_drain(&d, &s, PR.n);
    CHECK(s.items > 0 && s.items < 1000 && s.ends == 0 && s.bad == 0, "pager: no CHAN_END after a close (%d %d)", s.items, s.ends);
    CHECK(oproto_pager_start(&pg, 0, 1, 9) && !oproto_pager_pump(&pg, &l, 0) && !pg.active, "pager: a new start at a closed link ends");
    /* a full ring: oproto_link_send says the frame wasn't sent */
    l.hello = 1;
    struct oproto_msg m = { .type = OP_CHAN_END };
    PR.n = sizeof PR.b - 3;
    CHECK(!oproto_link_send(&l, &m, 1) && PR.n == sizeof PR.b - 3 && PR.over == 0, "link: no room, not sent");
    PR.n = 0;
    CHECK(oproto_link_send(&l, &m, 1) && PR.n > 0, "link: room, sent");
}

/* link-keys: KEY_DONE waits for its key: a turn for its steps, a press for its end, a hold for its long */
static void t_keydone(void)
{
    struct oproto_keydone d = { 0 };
    struct oproto_msg m;
    uint8_t seq = 0;
    CHECK(!oproto_keydone_due(&d, 0, true, true, false) && !oproto_keydone_take(&d, &m, &seq), "none held");
    oproto_keydone_hold(&d, OPKEY_ENCODER, OPKA_TURN, 42, 100);
    CHECK(!oproto_keydone_due(&d, 53, true, false, false), "turn: steps not yet taken");
    CHECK(!oproto_keydone_due(&d, -1, true, false, false), "turn: a step down not yet taken");
    CHECK(!oproto_keydone_due(&d, 0, true, false, true), "turn: taken, but its UK_TURN still queued (review-fixes-2)");
    CHECK(oproto_keydone_due(&d, 0, false, false, false), "turn: due once taken");
    CHECK(oproto_keydone_take(&d, &m, &seq) && m.type == OP_KEY_DONE && m.u.key.key == OPKEY_ENCODER
          && m.u.key.action == OPKA_TURN && seq == 42, "turn: KEY_DONE with the KEY's seq");
    CHECK(!d.held && !oproto_keydone_due(&d, 0, true, true, false), "taken once");
    oproto_keydone_hold(&d, OPKEY_MODE, OPKA_PRESS, 7, 100);
    CHECK(!oproto_keydone_due(&d, 0, false, false, false), "press: not while down or before the scan's release");
    CHECK(!oproto_keydone_due(&d, 0, true, false, true), "press: up, but its event still queued (review-fixes-2)");
    CHECK(!oproto_keydone_due(&d, 0, false, true, false), "press: a long seen is no answer for a press");
    CHECK(oproto_keydone_due(&d, 0, true, false, false), "press: due when up and handled");
    oproto_keydone_hold(&d, OPKEY_MODE, OPKA_HOLD, 8, 100);
    CHECK(!oproto_keydone_due(&d, 0, false, false, false), "hold: not before the scan's long");
    CHECK(!oproto_keydone_due(&d, 0, false, true, true), "hold: long seen, still queued");
    CHECK(oproto_keydone_due(&d, 0, false, true, false), "hold: due at the scan's long");
    CHECK(oproto_keydone_due(&d, 0, true, false, false), "hold: due when let go");
    oproto_keydone_hold(&d, OPKEY_MODE, OPKA_RELEASE, 9, 100);
    CHECK(!oproto_keydone_due(&d, 0, false, false, false) && oproto_keydone_due(&d, 0, true, false, false), "release: when up");
}

/* fix-358-2: RESTART only over a link with somebody near the radio, the USB cable or Bluetooth (oproto_link_near),
 * whatever another link's access; ERROR 15 detail 1. The
 * last check is for #269's RELAY (0xCE), unknown here: with it in, a RESTART inside one must still not reach the glue */
static void t_restart_link(void)
{
    CHECK(oproto_link_near(OPL_USB) && oproto_link_near(OPL_BT), "near the radio: the cable and Bluetooth");
    for (unsigned k = 0; k < 256; k++)
        CHECK(oproto_link_near((uint8_t)k) == (k == OPL_USB || k == OPL_BT), "near the radio: link kind %u", k);
    static const uint8_t kinds[] = { OPL_USB, OPL_BT, OPL_LAN };
    for (unsigned k = 0; k < 3; k++) {
        struct oproto_link l;
        struct oproto_msg m;
        memset(&A, 0, sizeof A);
        oproto_link_init(&l, kinds[k], 6, 0, 0x1FFu, &H, &A);
        memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.max_payload = 512;
        client(&l, &m, 1, 0);
        sent_frames();
        l.access = OPA_CONTROL;
        const int before = A.msgs;
        memset(&m, 0, sizeof m); m.type = OP_RESTART;
        client(&l, &m, 2, 0);
        sent_frames();
        if (kinds[k] != OPL_LAN) {
            CHECK(S.n == 0 && A.msgs == before + 1 && A.last_type == OP_RESTART, "RESTART over link kind %u reaches the glue", kinds[k]);
            uint8_t f[OPROTO_FRAME_MAX];
            size_t n = 0;
            A.last_type = 0;
            f[n++] = 0xC3; f[n++] = 0x5A; f[n++] = 11; f[n++] = 0; f[n++] = 0xCE; f[n++] = 3;
            f[n++] = 0; for (int i = 0; i < 8; i++) f[n++] = 1;   /* slot, id */
            f[n++] = OP_RESTART; f[n++] = 0;
            const uint16_t c = oproto_crc16(f + 2, n - 2); f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
            oproto_link_rx(&l, f, n, 0);
            sent_frames();
            CHECK(S.n == 1 && S.type[0] == OP_ERROR && A.last_type != OP_RESTART, "RESTART inside RELAY: an ERROR, never the glue");
        } else
            CHECK(S.n == 1 && S.type[0] == OP_ERROR && S.pay[0][0] == OPE_LINK_REFUSED && S.pay[0][1] == OP_RESTART && S.pay[0][3] == OPROTO_WHY_NOT_NEAR
                  && A.msgs == before, "RESTART over link kind %u: ERROR 15 detail 1", kinds[k]);
    }
}

/* app-rx-audio: AUDIO format 2 on stream 5 (oprxaudio.h) */
struct ra_ring { uint8_t b[2048]; size_t n; };   /* the CDC ring's size */
static struct ra_ring RA;
static void ra_send(void *ctx, const uint8_t *f, size_t n)
{
    struct ra_ring *r = ctx;
    if (r->n + n <= sizeof r->b) { memcpy(r->b + r->n, f, n); r->n += n; }
}
static size_t ra_room(void *ctx) { const struct ra_ring *r = ctx; return sizeof r->b - r->n; }
static const struct oproto_handlers RAH = { ra_send, pg_nomsg, pg_nodrop, ra_room, NULL };
struct ra_seen { int frames, bad; uint16_t first, last; int16_t s0, s1; };
static void ra_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    struct ra_seen *s = ctx;
    struct oproto_msg m;
    (void)seq;
    if (type != OP_AUDIO || oproto_msg_decode(type, p, len, &m) != OPE_OK || m.u.audio.format != 2
        || m.u.audio.len != OPRXA_FRAME_BYTES) { s->bad++; return; }
    if (!s->frames) s->first = m.u.audio.counter;
    s->last = m.u.audio.counter;
    s->s0 = (int16_t)(m.u.audio.samples[0] | m.u.audio.samples[1] << 8);
    s->s1 = (int16_t)(m.u.audio.samples[2] | m.u.audio.samples[3] << 8);
    s->frames++;
}
static void ra_read(struct ra_seen *s)
{
    struct oproto_dec d;
    oproto_dec_init(&d);
    for (size_t i = 0; i < RA.n; i++) oproto_dec_feed(&d, RA.b[i], 0, ra_frame, s);
    RA.n = 0;
}
static void t_rxaudio(void)
{
    static struct oprxa a;
    struct oproto_link l;
    struct ra_seen s;
    float blk[32];                           /* one audio interrupt's block: 32 at 48 kHz */
    memset(&a, 0, sizeof a); memset(&RA, 0, sizeof RA); memset(&s, 0, sizeof s);
    oproto_link_init(&l, OPL_USB, 1, 0, 0, &RAH, &RA);
    l.hello = 1;
    CHECK(OPRXA_WIRE == 491u, "AUDIO frame: 491 bytes on the wire (%u)", (unsigned)OPRXA_WIRE);
    /* off: the tap does nothing */
    for (int i = 0; i < 32; i++) blk[i] = 1000.0f;
    for (int k = 0; k < 100; k++) oprxa_tap(&a, blk, 32);
    CHECK(a.head == 0 && a.counter == 0 && a.fill == 0, "tap off: nothing kept");
    /* on: four 48 kHz samples average into one; 30 blocks are one 20 ms frame */
    oprxa_set(&a, true);
    for (int i = 0; i < 32; i++) blk[i] = (i & 3) == 3 ? 4000.0f : 0.0f;   /* average 1000 */
    for (int k = 0; k < 29; k++) oprxa_tap(&a, blk, 32);
    CHECK(a.head == 0 && a.fill == 232, "29 blocks: 232 samples, no frame yet (%u)", a.fill);
    oprxa_tap(&a, blk, 32);
    CHECK(a.head == 1 && a.fill == 0 && a.counter == 1, "30 blocks: one whole frame");
    CHECK(oprxa_pump(&a, &l, ra_room(&RA), 256, 4) == 1, "pump: the frame sent");
    ra_read(&s);
    CHECK(s.frames == 1 && s.bad == 0 && s.first == 0 && s.s0 == 1000 && s.s1 == 1000, "frame: format 2, counter 0, average 1000 (%d %d %d)", s.frames, s.bad, s.s0);
    /* clipping to 16 bits, both ways, little-endian */
    for (int i = 0; i < 32; i++) blk[i] = (i & 4) ? -40000.0f : 40000.0f;
    for (int k = 0; k < 30; k++) oprxa_tap(&a, blk, 32);
    memset(&s, 0, sizeof s);
    oprxa_pump(&a, &l, ra_room(&RA), 256, 4); ra_read(&s);
    CHECK(s.frames == 1 && s.first == 1 && s.s0 == 32767 && s.s1 == -32768, "clip: 32767 and -32768 (%d %d)", s.s0, s.s1);
    /* the link busy: the frames wait for the next poll, none dropped */
    for (int k = 0; k < 90; k++) oprxa_tap(&a, blk, 32);
    CHECK((uint8_t)(a.head - a.tail) == 3, "three frames waiting");
    CHECK(oprxa_pump(&a, &l, OPRXA_WIRE + 255u, 256, 4) == 0 && a.busy == 0 && (uint8_t)(a.head - a.tail) == 3 && RA.n == 0,
          "busy: room short of a frame and the reserve, all three wait (%u)", (unsigned)(uint8_t)(a.head - a.tail));
    for (int k = 0; k < 30; k++) oprxa_tap(&a, blk, 32);
    memset(&s, 0, sizeof s);
    oprxa_pump(&a, &l, OPRXA_WIRE + 256u, 256, 4); ra_read(&s);
    CHECK(s.frames == 1 && s.first == 2, "after the wait: counter 2, no gap (%u)", s.first);
    /* room for one frame and the reserve: the oldest goes, the newer ones wait */
    memset(&s, 0, sizeof s);
    CHECK(oprxa_pump(&a, &l, OPRXA_WIRE + 256u + 100u, 256, 4) == 1 && (uint8_t)(a.head - a.tail) == 2, "room for one: one sent, two wait");
    ra_read(&s);
    CHECK(s.frames == 1 && s.first == 3 && a.busy == 0, "the oldest frame went first (%u)", s.first);
    memset(&s, 0, sizeof s);
    CHECK(oprxa_pump(&a, &l, ra_room(&RA), 256, 8) == 2, "room again: both go");
    ra_read(&s);
    CHECK(s.frames == 2 && s.first == 4 && s.last == 5, "counters 4 and 5, no gap");
    /* a main-loop pass of 100 ms: the port's 2048 bytes take 3 of the 5 frames, the next poll the rest */
    for (int k = 0; k < 30 * 5; k++) oprxa_tap(&a, blk, 32);
    memset(&s, 0, sizeof s);
    CHECK(oprxa_pump(&a, &l, ra_room(&RA), 256, 8) == 3, "a long pass: 3 frames fit");
    ra_read(&s);
    CHECK(oprxa_pump(&a, &l, ra_room(&RA), 256, 8) == 2, "the next poll: the other 2");
    ra_read(&s);
    CHECK(s.frames == 5 && s.first == 6 && s.last == 10 && a.busy == 0 && a.full == 0, "a long pass loses nothing (%d frames, %u to %u)", s.frames, s.first, s.last);
    /* the main loop late: the ring holds 7 frames, the rest are lost and counted */
    for (int k = 0; k < 30 * 10; k++) oprxa_tap(&a, blk, 32);
    CHECK((uint8_t)(a.head - a.tail) == OPRXA_SLOTS - 1u && a.full == 3, "ring full: 7 kept, 3 lost (%u %u)", (unsigned)(uint8_t)(a.head - a.tail), (unsigned)a.full);
    memset(&s, 0, sizeof s);
    for (int k = 0; k < 4; k++) { oprxa_pump(&a, &l, ra_room(&RA), 256, 8); ra_read(&s); }
    CHECK(s.frames == 7 && s.bad == 0 && s.first == 11 && s.last == 17, "pump: the 7 kept, 11 to 17 (%d: %u %u)", s.frames, s.first, s.last);
    /* a client that stops reading: the 7 oldest wait, the tap drops the rest, and a gap tells it when it reads again */
    a.full = 0;
    for (int k = 0; k < 30 * 50; k++) { oprxa_tap(&a, blk, 32); (void)oprxa_pump(&a, &l, 256, 256, 8); }
    CHECK((uint8_t)(a.head - a.tail) == 7 && a.full == 43 && a.busy == 0, "a second unread: 7 kept, 43 lost (%u)", (unsigned)a.full);
    memset(&s, 0, sizeof s);
    for (int k = 0; k < 4; k++) { oprxa_pump(&a, &l, ra_room(&RA), 256, 8); ra_read(&s); }
    CHECK(s.frames == 7 && s.first == 21 && s.last == 27, "it reads again: the 7 from before first (%u to %u)", s.first, s.last);
    for (int k = 0; k < 30; k++) oprxa_tap(&a, blk, 32);
    memset(&s, 0, sizeof s);
    oprxa_pump(&a, &l, ra_room(&RA), 256, 8); ra_read(&s);
    CHECK(s.frames == 1 && s.first == 71, "then the newest, after a gap of 43 (%u)", s.first);
    /* a frame over the client's max payload can never go: dropped and counted, not kept in the way */
    l.client_max = 64;
    for (int k = 0; k < 60; k++) oprxa_tap(&a, blk, 32);
    CHECK(oprxa_pump(&a, &l, ra_room(&RA), 256, 8) == 0 && a.busy == 2 && a.head == a.tail && RA.n == 0, "too big for the client: dropped (%u)", (unsigned)a.busy);
    l.client_max = OPROTO_PAYLOAD_MAX;
    /* off again: a BYE or a closed port */
    oprxa_set(&a, false);
    for (int k = 0; k < 60; k++) oprxa_tap(&a, blk, 32);
    CHECK(a.head == a.tail && oprxa_pump(&a, &l, ra_room(&RA), 256, 4) == 0, "off: nothing made, nothing sent");
    /* the cap bit and SUBSCRIBED's rate by link */
    CHECK(oprxa_caps(OPL_USB) == (1u << 8) && oprxa_caps(OPL_LAN) == (1u << 8) && oprxa_caps(OPL_BT) == 0, "cap bit 8: USB and LAN, not Bluetooth");
    CHECK(oprxa_sub_rate(OPL_USB, 1) == 50 && oprxa_sub_rate(OPL_USB, 0) == 0 && oprxa_sub_rate(OPL_BT, 30) == 0, "SUBSCRIBED: 50 frames a second on USB, 0 on Bluetooth");
    /* the codec: format 2 framed and read back; an unknown format refused */
    struct oproto_msg m, b;
    uint8_t f[OPROTO_FRAME_MAX], pay[8] = { 1, 0, 3, 1, 2 };
    memset(&m, 0, sizeof m);
    m.type = OP_AUDIO; m.u.audio.counter = 0xFFFF; m.u.audio.format = 2; m.u.audio.len = OPRXA_FRAME_BYTES; m.u.audio.samples = a.buf[0];
    CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == OPRXA_WIRE, "format 2 framed: 491 bytes");
    CHECK(oproto_msg_decode(OP_AUDIO, pay, 5, &b) == OPE_BAD_VALUE, "format 3 refused");
    pay[2] = 2;
    CHECK(oproto_msg_decode(OP_AUDIO, pay, 5, &b) == OPE_OK && b.u.audio.counter == 1 && b.u.audio.len == 2, "format 2 read");
}

/* rxaudio-followups: a client too small for a frame is refused with a reason; a flash backup pauses the stream */
static void t_rxaudio_hold(void)
{
    static struct oprxa a;
    float blk[32];
    uint8_t r = 9;
    for (int i = 0; i < 32; i++) blk[i] = 1000.0f;
    memset(&a, 0, sizeof a);
    /* the client's max payload against AUDIO's 483 bytes */
    CHECK(oprxa_subscribe(&a, OPL_USB, OPROTO_CLIENT_MIN, 1, &r) == OPE_TOO_BIG && r == 0, "max payload 64: refused, ERROR 17, not a silent rate (%u)", r);
    CHECK(oprxa_subscribe(&a, OPL_USB, OPRXA_PAYLOAD - 1u, 1, &r) == OPE_TOO_BIG && r == 0, "max payload 482: refused");
    CHECK(oprxa_subscribe(&a, OPL_USB, OPRXA_PAYLOAD, 1, &r) == OPE_OK && r == OPRXA_RATE, "max payload 483: rate 50 (%u)", r);
    CHECK(oprxa_subscribe(&a, OPL_USB, OPROTO_CLIENT_MIN, 0, &r) == OPE_OK && r == 0, "a stop is never refused");
    CHECK(oprxa_subscribe(&a, OPL_BT, 1024, 1, &r) == OPE_OK && r == 0, "Bluetooth: rate 0 as before");
    /* a backup read while sending: paused at once, the waiting frames dropped, the client told */
    oprxa_set(&a, true);
    for (int k = 0; k < 60; k++) oprxa_tap(&a, blk, 32);
    CHECK((uint8_t)(a.head - a.tail) == 2, "two frames waiting");
    CHECK(oprxa_hold(&a, 100) && !a.on && a.head == a.tail, "first read: paused, the ring emptied, told");
    for (int k = 0; k < 60; k++) oprxa_tap(&a, blk, 32);
    CHECK(a.head == a.tail, "held: the tap makes nothing");
    CHECK(!oprxa_hold(&a, 600), "the next read: still held, told once");
    CHECK(!oprxa_hold_poll(&a, 599) && a.held && !a.on, "a poll whose time is 1 ms older than the last read's: still held, no wrap");
    CHECK(oprxa_subscribe(&a, OPL_USB, 1024, 1, &r) == OPE_BUSY && r == 0, "a SUBSCRIBE during the backup: ERROR 7, busy");
    oprxa_set(&a, true);
    CHECK(!a.on, "a SUBSCRIBE that got through waits for the hold's end");
    CHECK(!oprxa_hold_poll(&a, 1599), "999 ms after the last read: still held");
    CHECK(oprxa_hold_poll(&a, 1600) && a.on && a.head == a.tail, "1000 ms after: sending again, told");
    CHECK(!oprxa_hold_poll(&a, 5000), "told once");
    const uint16_t c = a.counter;
    for (int k = 0; k < 30; k++) oprxa_tap(&a, blk, 32);
    CHECK((uint8_t)(a.head - a.tail) == 1 && a.num[a.tail % OPRXA_SLOTS] == c, "frames again, the counter goes on (%u)", c);
    /* not subscribed: a backup holds a later SUBSCRIBE off, and nobody is told */
    oprxa_set(&a, false);
    CHECK(!oprxa_hold(&a, 6000), "not sending: nothing to tell");
    CHECK(oprxa_subscribe(&a, OPL_USB, 1024, 1, &r) == OPE_BUSY, "SUBSCRIBE during it: busy");
    CHECK(!oprxa_hold_poll(&a, 7000) && !a.on && !a.held, "the hold ends; not subscribed, nothing sent, nobody told");
    CHECK(oprxa_subscribe(&a, OPL_USB, 1024, 1, &r) == OPE_OK && r == OPRXA_RATE, "after it: rate 50");
}

/* ctl-vfo: VFO_CTL, u8 action and s16 value, control, checked as the radio checks it */
/* cat-unkey-3: a HELLO the port can't take: ERROR 7 with the reason, and the link as it was; heard_ms: whole frames */
static uint8_t why_now, why_out[OPROTO_FRAME_MAX];
static int why_msgs;
static uint8_t why_fn(void *c) { (void)c; return why_now; }
static void why_send(void *c, const uint8_t *f, size_t n) { (void)c; memcpy(why_out, f, n); }
static void why_msg(void *c, struct oproto_link *l, uint8_t s, const struct oproto_msg *m) { (void)c; (void)l; (void)s; (void)m; why_msgs++; }
static void t_hello_why(void)
{
    static const struct oproto_handlers WH = { why_send, why_msg, NULL, NULL, NULL };
    struct oproto_link l;
    struct oproto_msg m = { .type = OP_HELLO };
    uint8_t f[OPROTO_FRAME_MAX];
    m.u.hello.major = OPROTO_MAJOR; m.u.hello.max_payload = 256;
    const size_t n = oproto_frame_msg(&m, 9, f, sizeof f);
    oproto_link_init(&l, OPL_USB, 6, 0, 0, &WH, NULL);
    l.hello_why = why_fn;
    why_now = OPE_WHY_CAT_KEYED;
    oproto_link_rx(&l, f, n, 100);
    CHECK(why_out[4] == OP_ERROR && why_out[6] == OPE_BUSY && why_out[7] == OP_HELLO && why_out[8] == 9 && why_out[9] == OPE_WHY_CAT_KEYED, "HELLO refused: ERROR 7 1");
    CHECK(!l.hello && why_msgs == 0 && l.heard_ms == 100, "and no session");
    why_now = 0;
    oproto_link_rx(&l, f, n, 200);
    CHECK(why_out[4] == OP_HELLO_ACK && l.hello && why_msgs == 1 && l.heard_ms == 200, "then taken");
    why_now = OPE_WHY_CAT_KEYED;
    l.access = OPA_CONTROL;
    oproto_link_rx(&l, f, n, 300);
    CHECK(l.hello && l.access == OPA_CONTROL && why_msgs == 1, "a refused HELLO in a session leaves it as it was");
    oproto_link_rx(&l, f, n - 1, 400);
    CHECK(l.heard_ms == 300, "a frame not whole isn't heard");
}

static void t_vfo_ctl(void)
{
    struct oproto_msg m, d;
    uint8_t b[16];
    CHECK(OP_VFO_CTL == 0xA3 && OPROTO_CAP_VFO == (1u << 21) && oproto_type_from(OP_VFO_CTL) == 1, "vfo ctl: 0xA3, bit 21, client to radio");
    memset(&m, 0, sizeof m); m.type = OP_VFO_CTL; m.u.vfo_ctl.action = OPROTO_VFO_RIT; m.u.vfo_ctl.value = -340;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == (int)OPROTO_VFO_CTL_LEN && b[0] == 5 && b[1] == 0xAC && b[2] == 0xFE, "vfo ctl layout");
    CHECK(oproto_msg_decode(OP_VFO_CTL, b, (size_t)k, &d) == OPE_OK && d.u.vfo_ctl.action == OPROTO_VFO_RIT && d.u.vfo_ctl.value == -340, "vfo ctl decode");
    CHECK(oproto_needs_control(&d), "vfo ctl needs control");
    CHECK(oproto_msg_decode(OP_VFO_CTL, b, 2u, &d) == OPE_BAD_LENGTH, "vfo ctl short");
    b[0] = 7; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_BAD_VALUE, "vfo ctl action 7");
    b[0] = OPROTO_VFO_SPLIT; b[1] = 2; b[2] = 0; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_BAD_VALUE, "vfo split 2");
    b[1] = 1; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_OK && d.u.vfo_ctl.value == 1, "vfo split on");
    b[0] = OPROTO_VFO_XIT; b[1] = 0xC4; b[2] = 0x04; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_BAD_VALUE, "vfo xit 1220");
    b[1] = 0x50; b[2] = 0xFB; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_OK && d.u.vfo_ctl.value == -1200, "vfo xit -1200");
    b[0] = OPROTO_VFO_COPY; b[1] = 0xFF; b[2] = 0x7F; CHECK(oproto_msg_decode(OP_VFO_CTL, b, 3u, &d) == OPE_OK, "vfo copy: its value not read");
}

int main(void)
{
    t_crc();
    t_keydone();
    t_restart_link();
    t_pager();
    t_rxaudio();
    t_rxaudio_hold();
    test_settab();
    t_sstv();
    t_wefax();
    t_update();
    t_vfo_ctl();
    t_keys();
    t_messages();
    t_ft8();
    t_decoder();
    t_link();
    t_hello_caps();
    t_too_big();
    t_reduce();
    t_js8();
    t_js8_tx();
    t_hop_state();
    t_crypt_state();
    t_key_wipe();
    t_time_set();
    t_tuner_state();
    t_tuner_mem();
    t_tuner_ctl();
    t_noise_state();
    t_scan_ctl();
    t_wspr();
    t_sat();
    t_diag();
    t_hello_why();
    t_vectors();
    printf("oproto: %d failed\n", fails);
    return fails != 0;
}
