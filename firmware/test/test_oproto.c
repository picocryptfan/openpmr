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
static const struct oproto_handlers H = { app_send, app_msg, app_drop, NULL };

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
    M(OP_STATE); m.u.state.rx_hz = 14074000u; m.u.state.tx_hz = 14074000u; m.u.state.mode = 7; m.u.state.filter_hz = 3000; m.u.state.power_dw = 50; roundtrip(&m, 5);
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_MODE | OPROTO_SET_POWER; m.u.state_set.v.rx_hz = 7074000u; m.u.state_set.v.mode = 6; m.u.state_set.v.power_dw = 100; roundtrip(&m, 6);
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_ALL; m.u.state_set.v.tx_hz = 1; m.u.state_set.v.filter_hz = 2400; roundtrip(&m, 6);
    /* power-steps (1.6): STATE's step at the end, only when nonzero; STATE_SET bit 5 */
    M(OP_STATE_SET); m.u.state_set.mask = OPROTO_SET_STEP; m.u.state_set.v.power_step = 7; roundtrip(&m, 6);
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
    M(OP_STATE_SET); m.u.state_set.mask = 0x40; CHECK(oproto_frame_msg(&m, 0, f, sizeof f) == 0, "unknown mask bit framed");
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
    /* the serial update's types reach the glue: UPDATE_GET reads only; FLASH_READ needs control and a span in 1-9 */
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
              "FLASH_READ: past sector 9, ERROR 3");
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
    m.u.text.source = 5; CHECK(oproto_needs_control(&m), "clear to target 5 needs control");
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
    m.u.upd_begin.chunk = 32; m.u.upd_begin.size = OPROTO_UPD_END + 1u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_BEGIN: past sector 9");
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.offset = OPROTO_UPD_END - 992u; m.u.upd_chunk.len = 992; m.u.upd_chunk.data = data;
    int k = oproto_msg_encode(&m, b, sizeof b);
    CHECK(k == 1000 && oproto_msg_decode(OP_UPDATE_CHUNK, b, (size_t)k, &d) == OPE_OK && d.u.upd_chunk.len == 992, "UPDATE_CHUNK: 992 bytes at the end of sector 9");
    m.u.upd_chunk.offset += 32u; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "UPDATE_CHUNK: past sector 9");
    memset(&m, 0, sizeof m); m.type = OP_FLASH_READ; m.u.flash_read.len = (uint16_t)OPROTO_UPD_READ_MAX;
    CHECK(oproto_msg_encode(&m, b, sizeof b) == 6, "FLASH_READ: 1020 bytes");
    m.u.flash_read.len++; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "FLASH_READ: 1021 refused");
    m.u.flash_read.len = 1; m.u.flash_read.offset = OPROTO_UPD_END; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "FLASH_READ: sector 10 refused");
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
static const struct oproto_handlers PH = { pg_send, pg_nomsg, pg_nodrop, pg_room };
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

/* bye-handoff: a session ends at its BYE's last byte, as the USB interrupt sees it. claimed true
 * stands for a HELLO's claim (rts.hello), which on master held every packet until DTR fell. */
static size_t raw(uint8_t type, uint8_t seq, const uint8_t *pl, uint16_t n, uint8_t *f)
{
    f[0] = OPROTO_SYNC0; f[1] = OPROTO_SYNC1; f[2] = (uint8_t)n; f[3] = (uint8_t)(n >> 8); f[4] = type; f[5] = seq;
    if (n) memcpy(f + 6, pl, n);
    const uint16_t c = oproto_crc16(f + 2, (size_t)n + 4u);
    f[6 + n] = (uint8_t)c; f[7 + n] = (uint8_t)(c >> 8);
    return (size_t)n + 8u;
}

static void test_usb_bye(void)
{
    static const uint8_t cat[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x03, 0x2E, 0x12, 0x34 };   /* a stock CAT 0x2E read */
    static const uint8_t name[] = "app";
    uint8_t bye[16], hello[64], pk[128];
    struct oproto_msg bm = { .type = OP_BYE };
    const size_t bn = oproto_frame_msg(&bm, 9, bye, sizeof bye);
    CHECK(bn == 8, "usb: BYE is %zu bytes", bn);
    const size_t hn = raw(OP_HELLO, 1, name, 3, hello);
    struct oproto_usb u;

    oproto_usb_init(&u);                    /* HELLO, then every packet ours by the claim */
    CHECK(oproto_usb_take(&u, hello, hn, false, false, 0) == hn, "usb: HELLO taken");
    CHECK(oproto_usb_take(&u, cat, sizeof cat, true, false, 1) == sizeof cat, "usb: claimed packet taken");

    oproto_usb_init(&u);                    /* BYE and a CAT frame in one packet */
    memcpy(pk, bye, bn); memcpy(pk + bn, cat, sizeof cat);
    size_t k = oproto_usb_take(&u, pk, bn + sizeof cat, true, false, 10);
    CHECK(k == bn && u.bye && u.byes == 1, "usb: BYE+CAT: took %zu, bye %d", k, u.bye);
    CHECK(oproto_usb_take(&u, pk + k, sizeof cat, true, false, 10) == 0, "usb: BYE+CAT: the CAT frame is the CAT's");

    oproto_usb_init(&u);                    /* BYE, then the CAT frame 3 ms later in its own packet */
    CHECK(oproto_usb_take(&u, bye, bn, true, false, 20) == bn && u.bye, "usb: BYE taken");
    CHECK(oproto_usb_take(&u, cat, sizeof cat, true, false, 23) == 0, "usb: CAT packet after BYE is the CAT's");
    CHECK(oproto_usb_take(&u, cat, sizeof cat, true, true, 24) == sizeof cat, "usb: KISS's packet still ours");

    oproto_usb_init(&u);                    /* BYE then HELLO, next packet and same packet */
    (void)oproto_usb_take(&u, bye, bn, true, false, 30);
    CHECK(oproto_usb_take(&u, hello, hn, true, false, 31) == hn, "usb: HELLO after BYE taken");
    u.bye = false;                          /* the glue, once that HELLO is decoded */
    CHECK(oproto_usb_take(&u, cat, sizeof cat, true, false, 32) == sizeof cat, "usb: claim holds after the new HELLO");
    oproto_usb_init(&u);
    memcpy(pk, bye, bn); memcpy(pk + bn, hello, hn);
    k = oproto_usb_take(&u, pk, bn + hn, true, false, 40);
    CHECK(k == bn, "usb: BYE+HELLO: took %zu", k);
    CHECK(oproto_usb_take(&u, pk + k, hn, true, false, 40) == hn, "usb: BYE+HELLO: HELLO taken");

    oproto_usb_init(&u);                    /* a BYE split over two packets ends at its last byte */
    memcpy(pk, bye, bn); memcpy(pk + bn, cat, sizeof cat);
    CHECK(oproto_usb_take(&u, pk, 5, true, false, 50) == 5 && !u.bye, "usb: split BYE: first part");
    k = oproto_usb_take(&u, pk + 5, bn - 5 + sizeof cat, true, false, 51);
    CHECK(k == bn - 5 && u.bye, "usb: split BYE: took %zu", k);

    oproto_usb_init(&u);                    /* a frame split over packets, no claim: its rest is ours */
    k = oproto_usb_take(&u, hello, 4, false, false, 60);
    CHECK(k == 4 && oproto_usb_take(&u, hello + 4, hn - 4, false, false, 61) == hn - 4, "usb: split frame taken");
    CHECK(oproto_usb_take(&u, cat, sizeof cat, false, false, 62) == 0, "usb: no claim: CAT's");
    CHECK(oproto_usb_take(&u, hello, 3, false, false, 63) == 3, "usb: partial frame");
    CHECK(oproto_usb_take(&u, cat, sizeof cat, false, false, 63 + OPROTO_IDLE_MS) == 0, "usb: idle partial dropped");

    oproto_usb_init(&u);                    /* a BYE with a bad CRC ends nothing */
    memcpy(pk, bye, bn); pk[7] ^= 0xFF; memcpy(pk + bn, cat, sizeof cat);
    CHECK(oproto_usb_take(&u, pk, bn + sizeof cat, true, false, 70) == bn + sizeof cat && !u.bye, "usb: bad BYE");
}

/* #258 review: the USB interrupt's rule (oproto_usb_route) and the glue's BYE rule, point by point.
 * rt() queues what the rule takes, as the glue does. */
static size_t rt(struct oproto_usb *u, const uint8_t *p, size_t n, bool open, bool hello, bool busy, bool kiss, uint32_t t)
{
    const uint32_t byes = u->byes;
    const size_t k = oproto_usb_route(u, p, n, open, hello, busy, kiss, t);
    u->in += (uint32_t)k;
    if (u->byes != byes) u->bye_at = u->in;
    return k;
}

static void test_usb_route(void)
{
    static const uint8_t cat[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x03, 0x2E, 0x12, 0x34 };
    static const uint8_t ptt_on[] = { 0, 0, 0, 0, 0x08 }, ptt_off[] = { 0, 0, 0, 0, 0x88 };
    static const uint8_t k2[] = { 0xC0, 0x00, 0xC3, 0x5A, 0x10, 0x00, 0x01, 0x02, 0xC0 };
    static const uint8_t junk[] = { 0xC3, 0x5A, 0x08, 0x00, 0x03, 0x07 };
    static const uint8_t name[] = "app";
    uint8_t bye[16], hello[64], pk[128], kd[64];
    struct oproto_msg bm = { .type = OP_BYE };
    const size_t bn = oproto_frame_msg(&bm, 9, bye, sizeof bye);
    const size_t hn = raw(OP_HELLO, 1, name, 3, hello);
    struct oproto_usb u;
    size_t k;

    oproto_usb_init(&u);                    /* the fix: a CAT frame after a BYE is the CAT's */
    CHECK(rt(&u, hello, hn, false, false, false, false, 0) == hn, "route: HELLO");
    CHECK(rt(&u, cat, sizeof cat, true, true, false, false, 1) == sizeof cat, "route: claimed CAT packet taken, as master");
    memcpy(pk, bye, bn); memcpy(pk + bn, cat, sizeof cat);
    k = rt(&u, pk, bn + sizeof cat, true, true, false, false, 2);
    CHECK(k == bn && u.bye, "route: BYE+CAT: took %zu", k);
    CHECK(rt(&u, pk + k, sizeof cat, true, true, false, false, 2) == 0, "route: BYE+CAT: the CAT's");
    CHECK(rt(&u, ptt_off, 5, true, true, false, false, 3) == 0, "route: FT-817 PTT off after a BYE: the CAT's");

    for (int i = 0; i < 20; i++) kd[i] = (uint8_t)(0x40 + i);
    kd[0] = 0xC0; kd[1] = 0x00;
    oproto_usb_init(&u);                    /* 1: KISS over two packets after a BYE, the second before the first drains */
    (void)rt(&u, bye, bn, false, true, false, false, 10);
    CHECK(rt(&u, kd, 20, false, true, false, true, 11) == 20, "1: KISS first packet");
    CHECK(rt(&u, ptt_on, 5, true, true, false, false, 12) == 5, "1: KISS second packet stays ours, not an FT-817 PTT on");
    oproto_usb_init(&u);                    /* 1: KISS starting while the BYE is still queued */
    (void)rt(&u, bye, bn, false, true, false, false, 20);
    CHECK(rt(&u, kd, 20, true, true, false, false, 21) == 20, "1: KISS behind a queued BYE: first packet");
    CHECK(rt(&u, ptt_on, 5, true, true, false, false, 22) == 5, "1: KISS behind a queued BYE: second packet");

    oproto_usb_init(&u);                    /* 2: KISS data holding C3 5A 10 00, then an FT-817 packet */
    CHECK(rt(&u, k2, sizeof k2, false, false, false, true, 30) == sizeof k2, "2: KISS packet");
    CHECK(rt(&u, ptt_off, 5, false, false, false, false, 31) == 0, "2: FT-817 PTT off after it is the CAT's");
    oproto_usb_init(&u);
    CHECK(oproto_usb_take(&u, k2, sizeof k2, false, true, 32) == sizeof k2, "2: take: KISS packet");
    CHECK(oproto_usb_take(&u, ptt_off, 5, false, false, 33) == 0, "2: take: the tracker doesn't follow KISS");

    oproto_usb_init(&u);                    /* 3: KISS data holding a valid BYE */
    kd[0] = 0xC0; kd[1] = 0x00; memcpy(kd + 2, bye, bn); kd[2 + bn] = 0xC0;
    k = rt(&u, kd, bn + 3, false, false, false, true, 40);
    CHECK(k == bn + 3 && !u.bye, "3: a BYE inside KISS data ends nothing: took %zu", k);

    oproto_usb_init(&u);                    /* 4: after a BYE, a link frame's tail more than 500 ms late */
    (void)rt(&u, bye, bn, false, true, false, false, 50);
    CHECK(rt(&u, hello, hn - 5, true, true, false, false, 51) == hn - 5, "4: frame start");
    CHECK(rt(&u, hello + hn - 5, 5, false, true, false, false, 51 + OPROTO_IDLE_MS) == 5, "4: its 5-byte tail isn't FT-817's");

    oproto_usb_init(&u);                    /* 5: the CAT waits while the BYE is queued */
    memcpy(pk, bye, bn); memcpy(pk + bn, cat, sizeof cat);
    k = rt(&u, pk, bn + sizeof cat, false, true, false, false, 60);
    CHECK(k == bn && oproto_usb_cat_wait(&u), "5: the CAT waits for the queued BYE");
    u.out += (uint32_t)bn; oproto_usb_byed(&u);
    CHECK(!oproto_usb_cat_wait(&u), "5: the BYE drained: the CAT goes");

    oproto_usb_init(&u);                    /* N1 (#258 review 2): HELLO queued, then a KISS frame claimed */
    CHECK(rt(&u, hello, hn, false, false, false, false, 80) == hn, "N1: HELLO");
    pk[0] = 0xC0; pk[1] = 0x00; memcpy(pk + 2, bye, bn);
    memcpy(pk + 2 + bn, (const uint8_t[]){ 0x01, 0x02, 0x03, 0x04, 0x08, 0xC0 }, 6);   /* the KISS frame closes */
    k = rt(&u, pk, 2 + bn + 6, true, true, false, false, 81);
    CHECK(k == 2 + bn + 6 && !u.bye, "N1: a BYE in a claimed KISS packet's data ends nothing: took %zu", k);
    CHECK(rt(&u, ptt_on, sizeof ptt_on, true, true, false, false, 82) == sizeof ptt_on, "N1: the claim holds");
    CHECK(rt(&u, pk + 2, bn, true, true, false, false, 83) == bn && u.bye, "N1: a claimed BYE frame after the closed KISS frame still ends it");

    oproto_usb_init(&u);                    /* item 2 (#258 job 4): a BYE while a KISS frame is still open is KISS data */
    CHECK(rt(&u, hello, hn, false, false, false, false, 84) == hn, "item 2: HELLO");
    pk[0] = 0xC0; pk[1] = 0x00; memcpy(pk + 2, (const uint8_t[]){ 0x01, 0x02 }, 2);
    CHECK(rt(&u, pk, 4, true, true, false, false, 85) == 4 && !u.bye, "item 2: an open KISS frame queued");
    CHECK(rt(&u, bye, bn, true, true, false, false, 86) == bn && !u.bye, "item 2: a BYE inside the open KISS frame ends nothing");

    oproto_usb_init(&u);                    /* N4: after a BYE, an FT-817 EEPROM read at 0xC0xx is the CAT's */
    (void)rt(&u, bye, bn, false, true, false, false, 90);
    u.out += (uint32_t)bn; oproto_usb_byed(&u);
    CHECK(rt(&u, (const uint8_t[]){ 0xC0, 0x55, 0x00, 0x00, 0xBB }, 5, false, true, false, false, 91) == 0,
          "N4: EEPROM read at 0xC055 goes to the CAT");
    CHECK(rt(&u, (const uint8_t[]){ 0xC0, 0x00, 0x01, 0x02, 0xC0 }, 5, false, true, false, false, 92) == 5,
          "N4: a 5-byte KISS frame still doesn't");

    {                                       /* bye-handoff-4, 2: a packet inside an open KISS frame is KISS's, not followed */
        uint8_t kf[24], kb[24];
        kf[0] = 0xC0; kf[1] = 0x00;
        for (int i = 2; i < 20; i++) kf[i] = (uint8_t)(0x40 + i);
        memcpy(kb, bye, bn); kb[bn] = 0x41; kb[bn + 1] = 0xC0;   /* a C3 5A packet with a BYE, then the frame's FEND */
        oproto_usb_init(&u);
        CHECK(rt(&u, kf, 20, false, false, false, true, 100) == 20, "K: a KISS frame opens");
        k = rt(&u, kb, bn + 2, true, false, false, false, 101);
        CHECK(k == bn + 2 && !u.bye, "K: a C3 5A packet inside it isn't followed, its BYE ends nothing: took %zu", k);
        CHECK(rt(&u, bye, bn, true, false, false, false, 102) == bn && u.bye, "K: the frame closed: a BYE is followed again");
        oproto_usb_init(&u);
        CHECK(rt(&u, hello, hn, false, false, false, false, 110) == hn, "K: HELLO");
        CHECK(rt(&u, kf, 20, true, true, false, false, 111) == 20, "K: a claimed KISS frame opens");
        k = rt(&u, kb, bn + 2, true, true, false, false, 112);
        CHECK(k == bn + 2 && !u.bye, "K: claimed: a C3 5A packet inside it isn't followed: took %zu", k);
        oproto_usb_init(&u);
        memcpy(kb, hello, hn); kb[hn] = 0xC0; kb[hn + 1] = 0x00; kb[hn + 2] = 0x41;
        CHECK(rt(&u, kb, hn + 3, false, false, false, false, 120) == hn + 3, "K: a HELLO, then a KISS frame's start, in one packet");
        k = rt(&u, bye, bn, true, true, false, false, 121);
        CHECK(k == bn && !u.bye, "K: a BYE inside that KISS frame ends nothing: took %zu", k);
    }

    oproto_usb_init(&u);                    /* the glue's rule: BYE then HELLO */
    memcpy(pk, bye, bn); memcpy(pk + bn, hello, hn);
    k = rt(&u, pk, bn + hn, false, true, false, false, 70);
    CHECK(k == bn && rt(&u, pk + k, hn, true, true, false, false, 70) == hn, "BYE then HELLO: both the link's");
    u.out += (uint32_t)bn; oproto_usb_byed(&u); u.out += (uint32_t)hn; oproto_usb_hello(&u);
    CHECK(!u.bye && rt(&u, cat, sizeof cat, true, true, false, false, 71) == sizeof cat, "BYE then HELLO: the new claim holds");
    oproto_usb_init(&u);                    /* a HELLO decoded before a queued BYE doesn't reopen the claim */
    (void)rt(&u, hello, hn, false, false, false, false, 80);
    (void)rt(&u, bye, bn, true, true, false, false, 81);
    u.out += (uint32_t)hn; oproto_usb_hello(&u);
    CHECK(u.bye, "HELLO before a queued BYE: still ended");

    oproto_usb_init(&u);                    /* 7: a frame failing its CRC hides a BYE the decoder finds by rescanning */
    memcpy(pk, junk, 6); memcpy(pk + 6, bye, bn); pk[6 + bn] = 0x11; pk[7 + bn] = 0x22;
    CHECK(rt(&u, pk, bn + 8, false, true, false, false, 90) == bn + 8 && !u.bye, "7: the tracker misses the BYE");
    CHECK(rt(&u, cat, sizeof cat, true, true, false, false, 91) == sizeof cat, "7: claimed until the main loop decodes it");
    u.out = u.in; oproto_usb_byed(&u);
    CHECK(rt(&u, ptt_off, 5, false, true, false, false, 92) == 0, "7: the BYE the main loop decoded ends the session");
    oproto_usb_init(&u);                    /* 7: after a bad frame, no CAT exception until drained with the decoder idle */
    (void)rt(&u, bye, bn, false, true, false, false, 100);
    memcpy(pk, junk, 6); memset(pk + 6, 0, 10);
    (void)rt(&u, pk, 16, true, true, false, false, 101);
    CHECK(rt(&u, ptt_off, 5, true, true, false, false, 102) == 5, "7: lost: as master");
    CHECK(rt(&u, ptt_off, 5, false, true, true, false, 103) == 5, "7: decoder in a frame: as master");
    CHECK(rt(&u, ptt_off, 5, false, true, false, false, 104) == 0, "7: drained, decoder idle: the CAT's again");

    oproto_usb_init(&u);                    /* 10: BYE + A5 ending a packet: the lone A5 is the CAT's */
    memcpy(pk, bye, bn); pk[bn] = 0xA5;
    k = rt(&u, pk, bn + 1, false, true, false, false, 110);
    CHECK(k == bn && rt(&u, pk + k, 1, true, true, false, false, 110) == 0, "10: lone A5 after a BYE");

    oproto_usb_init(&u);                    /* no BYE: as master */
    (void)rt(&u, hello, hn, false, false, false, false, 120);
    CHECK(rt(&u, ptt_on, 5, false, true, false, false, 121) == 5, "no BYE: the claim holds");
    CHECK(rt(&u, ptt_on, 5, false, false, false, false, 122) == 0, "no claim, nothing open: the CAT's");
}

int main(void)
{
    t_keydone();
    t_pager();
    test_settab();
    test_usb_bye();
    test_usb_route();
    t_sstv();
    t_wefax();
    t_update();
    t_keys();
    t_messages();
    t_ft8();
    t_decoder();
    t_link();
    t_too_big();
    t_reduce();
    t_js8();
    t_js8_tx();
    t_hop_state();
    t_crypt_state();
    t_time_set();
    t_tuner_state();
    t_tuner_mem();
    t_noise_state();
    t_sat();
    t_vectors();
    printf("oproto: %d failed\n", fails);
    return fails != 0;
}
