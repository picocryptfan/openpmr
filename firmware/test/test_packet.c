/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/packet: HDLC, AX.25, KISS and APRS built and parsed
 * both ways (a bad FCS refused, a stuffed flag pattern, the longest frame, a
 * KISS escape at each end); the modem's round trip (frames modulated, passed
 * through white noise, a tone offset, 6 dB of twist either way and a 1% baud
 * error, then demodulated) at 12 and 48 kHz for 1200 and 300 baud; noise,
 * silence and random AFSK giving no false frames. "--table" prints the full
 * table (500 frames a cell): make packet-table.
 */
#define _POSIX_C_SOURCE 199309L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "afsk.h"
#include "ax25.h"
#include "kiss.h"
#include "aprs.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---------- a deterministic noise source ---------- */
static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (uint32_t)(rng >> 32);
}
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    static int have; static float spare;
    if (have) { have = 0; return spare; }
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    float m = sqrtf(-2.0f * logf(s) / s);
    spare = v * m; have = 1;
    return u * m;
}

/* ---------- frames found ---------- */
struct got { int n, bad; int want; uint8_t seen[600]; int last_len; uint8_t last[HDLC_RX_MAX]; };
static void on_frame(void *ctx, const uint8_t *p, size_t n)
{
    struct got *g = ctx;
    g->n++;
    g->last_len = (int)n;
    memcpy(g->last, p, n);
    struct ax25_frame f;
    int k = -1;
    if (ax25_decode(p, n, &f) && f.info_len > 4) {
        const char *t = (const char *)f.info + f.info_len - 4;
        if (sscanf(t, "%4d", &k) != 1) k = -1;
    }
    if (k >= 0 && k < 600 && k < g->want && !g->seen[k]) g->seen[k] = 1;
    else g->bad++;
}

/* levels back to data bits through NRZI, then the deframer */
static void deframe_levels(const uint8_t *lv, size_t nb, struct hdlc_rx *h, struct got *g)
{
    unsigned prev = 0;
    for (size_t i = 0; i < nb; i++) {
        unsigned l = (lv[i >> 3] >> (i & 7u)) & 1u;
        hdlc_rx_bit(h, l == prev, on_frame, g);
        prev = l;
    }
}

static void test_hdlc_ax25(void)
{
    CHECK(ax25_crc((const uint8_t *)"123456789", 9) == 0x906E, "crc %04x", ax25_crc((const uint8_t *)"123456789", 9));
    struct ax25_frame f, g;
    const char *path = "WIDE1-1,WIDE2-2,RELAY,TRACE3-3,WIDE4-4,W5XYZ-15,A1,B2C-9";
    uint8_t info[AX25_INFO_MAX];
    for (unsigned i = 0; i < sizeof info; i++) info[i] = (uint8_t)(i * 37u);
    info[0] = 0x7E; info[1] = 0x7E; info[2] = 0xFF; info[3] = 0xFF; info[255] = 0x7E;
    CHECK(ax25_ui(&f, "APZ171", "VE1ABC-15", path, info, sizeof info), "ui");
    f.digi[0].bit7 = f.digi[1].bit7 = true;
    uint8_t buf[AX25_FRAME_MAX + 8];
    size_t n = ax25_encode(&f, buf, sizeof buf);
    CHECK(n == AX25_FRAME_MAX, "longest frame %zu", n);
    CHECK(ax25_decode(buf, n, &g) && g.ndigi == 8 && g.info_len == 256 && memcmp(g.info, info, 256) == 0 &&
          g.digi[1].bit7 && !g.digi[2].bit7 && strcmp(g.digi[5].call, "W5XYZ") == 0 && g.digi[5].ssid == 15 &&
          g.dest.bit7 && !g.src.bit7 && g.src.ssid == 15 && g.has_pid && g.pid == 0xF0, "decode");
    char ps[100];
    ax25_path_format(&g, ps, sizeof ps);
    CHECK(strcmp(ps, "WIDE1-1*,WIDE2-2*,RELAY,TRACE3-3,WIDE4-4,W5XYZ-15,A1,B2C-9") == 0, "path %s", ps);
    uint8_t again[AX25_FRAME_MAX];
    CHECK(ax25_encode(&g, again, sizeof again) == n && memcmp(again, buf, n) == 0, "encode again");
    CHECK(!ax25_ui(&f, "APZ171", "N0CALL", "A,B,C,D,E,F,G,H,I", NULL, 0), "9 digis refused");
    struct ax25_addr a;
    CHECK(!ax25_addr_parse("n0call", 6, &a) && !ax25_addr_parse("N0CALLX", 7, &a) && !ax25_addr_parse("N0C-16", 6, &a) &&
          !ax25_addr_parse("-1", 2, &a) && !ax25_addr_parse("N0C-", 4, &a), "bad calls refused");
    CHECK(ax25_addr_parse("WIDE2-1*", 8, &a) && a.bit7 && a.ssid == 1, "starred");
    CHECK(!ax25_decode(buf, 13, &g), "short refused");
    uint8_t pad[16];
    memcpy(pad, buf, 16); pad[3] = (uint8_t)('A' << 1);           /* "APZ" + "A" ok; a char after a space is not */
    pad[2] = (uint8_t)(' ' << 1);
    CHECK(!ax25_decode(pad, 16, &g), "padding refused");

    /* HDLC: longest frame with flag patterns in it, both ways */
    static uint8_t lv[HDLC_TX_BITS(AX25_FRAME_MAX, 4, 2) / 8 + 1];
    size_t nb = hdlc_tx_build(buf, n, 4, 2, lv, sizeof lv * 8);
    CHECK(nb > 0, "tx build");
    struct hdlc_rx h; struct got gt = {0};
    hdlc_rx_init(&h);
    deframe_levels(lv, nb, &h, &gt);
    CHECK(gt.n == 1 && gt.last_len == (int)n && memcmp(gt.last, buf, n) == 0, "hdlc round trip %d", gt.n);
    CHECK(hdlc_tx_build(buf, n, 4, 2, lv, 100) == 0, "too small refused");
    /* a bad FCS: one line level flipped in the middle */
    lv[nb / 16] ^= 0x10;
    hdlc_rx_init(&h); memset(&gt, 0, sizeof gt);
    deframe_levels(lv, nb, &h, &gt);
    CHECK(gt.n == 0 && h.bad_fcs + (h.frames == 0) >= 1, "bad fcs refused %d", gt.n);
    /* a frame past the longest: no callback */
    static uint8_t big[HDLC_RX_MAX + 40];
    memset(big, 0x55, sizeof big);
    static uint8_t lv2[HDLC_TX_BITS(sizeof big, 2, 2) / 8 + 1];
    nb = hdlc_tx_build(big, sizeof big, 2, 2, lv2, sizeof lv2 * 8);
    hdlc_rx_init(&h); memset(&gt, 0, sizeof gt);
    deframe_levels(lv2, nb, &h, &gt);
    CHECK(gt.n == 0, "overlong refused");
}

static void kiss_cb(void *ctx, const uint8_t *p, size_t n) { on_frame(ctx, p, n); }

static void test_kiss(void)
{
    uint8_t fr[40], enc[KISS_ENC_MAX(40)];
    for (unsigned i = 0; i < sizeof fr; i++) fr[i] = (uint8_t)('A' + i % 26u);
    fr[0] = KISS_FEND; fr[39] = KISS_FESC; fr[20] = KISS_FESC; fr[21] = KISS_FEND;
    size_t n = kiss_encode(0, KISS_DATA, fr, sizeof fr, enc, sizeof enc);
    CHECK(n == 2 + 1 + 40 + 4, "kiss len %zu", n);
    CHECK(enc[1] == 0 && enc[2] == KISS_FESC && enc[3] == KISS_TFEND && enc[n - 3] == KISS_FESC && enc[n - 2] == KISS_TFESC, "escapes");
    struct kiss_dec d; struct got g = {0};
    kiss_dec_init(&d);
    CHECK(d.set.txdelay == 50 && d.set.persist == 63 && d.set.slottime == 10, "defaults");
    kiss_dec_feed(&d, 0x55, kiss_cb, &g);              /* noise before the first FEND */
    for (size_t i = 0; i < n; i++) kiss_dec_feed(&d, enc[i], kiss_cb, &g);
    CHECK(g.n == 1 && g.last_len == 40 && memcmp(g.last, fr, 40) == 0, "kiss round trip");
    uint8_t cmd[] = { KISS_FEND, KISS_TXDELAY, 30, KISS_FEND, KISS_PERSIST, 127, KISS_FEND, KISS_SLOTTIME, 5,
                      KISS_FEND, KISS_TXTAIL, 2, KISS_FEND, KISS_DUPLEX, 1, KISS_FEND,
                      0x10, 'x', 'y', KISS_FEND, 0x00, KISS_FESC, 0x41, 'z', KISS_FEND };
    for (size_t i = 0; i < sizeof cmd; i++) kiss_dec_feed(&d, cmd[i], kiss_cb, &g);
    CHECK(d.set.txdelay == 30 && d.set.persist == 127 && d.set.slottime == 5 && d.set.txtail == 2 && d.set.duplex == 1, "settings");
    CHECK(g.n == 1 && d.dropped == 3, "the noise byte, port 1 and a bad escape dropped: %d %u", g.n, d.dropped);
    CHECK(kiss_encode(0, 0, fr, sizeof fr, enc, 20) == 0, "small out refused");
    struct kiss_settings s; kiss_defaults(&s);
    CHECK(!kiss_may_send(&s, true, 0) && kiss_may_send(&s, false, 63) && !kiss_may_send(&s, false, 64), "persistence");
    CHECK(kiss_preamble_flags(&s, 1200) == 75 && kiss_preamble_flags(&s, 300) == 19, "preamble %u", kiss_preamble_flags(&s, 1200));
}

static void test_aprs(void)
{
    struct aprs_pos p, q;
    char s[128];
    memset(&p, 0, sizeof p);
    p.lat = 44648862; p.lon = -63575320; p.table = '/'; p.code = '>'; strcpy(p.comment, "PMR-171 test");
    size_t n = aprs_pos_build(&p, s, sizeof s);
    CHECK(n > 0 && strcmp(s, "!4438.93N/06334.52W>PMR-171 test") == 0, "uncompressed %s", s);
    CHECK(aprs_pos_parse((uint8_t *)s, n, &q) && labs((long)(q.lat - p.lat)) <= 84 && labs((long)(q.lon - p.lon)) <= 84 &&
          q.code == '>' && q.table == '/' && strcmp(q.comment, p.comment) == 0 && !q.compressed, "parse uncompressed");
    p.lat = -33856000; p.lon = 151215000; p.messaging = true; p.table = '\\'; p.code = 'k';
    n = aprs_pos_build(&p, s, sizeof s);
    CHECK(aprs_pos_parse((uint8_t *)s, n, &q) && s[0] == '=' && q.messaging && labs((long)(q.lat - p.lat)) <= 84 &&
          labs((long)(q.lon - p.lon)) <= 84 && q.table == '\\', "south east %s", s);
    p.compressed = true;
    n = aprs_pos_build(&p, s, sizeof s);
    CHECK(n == 14 + strlen(p.comment) && aprs_pos_parse((uint8_t *)s, n, &q) && q.compressed &&
          labs((long)(q.lat - p.lat)) <= 3 && labs((long)(q.lon - p.lon)) <= 3 && q.code == 'k', "compressed %s", s);
    const char *ex1 = "!4903.50N/07201.75W-Test 001234", *ex2 = "=/5L!!<*e7>7P[", *ex3 = "@092345z4903.50N/07201.75W>";
    CHECK(aprs_pos_parse((const uint8_t *)ex1, strlen(ex1), &q) && q.lat == 49058333 && q.lon == -72029167 && q.code == '-' &&
          strcmp(q.comment, "Test 001234") == 0, "spec example %d %d", (int)q.lat, (int)q.lon);
    CHECK(aprs_pos_parse((const uint8_t *)ex2, strlen(ex2), &q) && labs((long)(q.lat - 49500000)) <= 10 &&
          labs((long)(q.lon + 72750000)) <= 10 && q.code == '>', "compressed example %d %d", (int)q.lat, (int)q.lon);
    CHECK(aprs_pos_parse((const uint8_t *)ex3, strlen(ex3), &q) && q.lat == 49058333 && q.messaging, "timestamped");
    CHECK(!aprs_pos_parse((const uint8_t *)"!49x3.50N/07201.75W-", 20, &q) && !aprs_pos_parse((const uint8_t *)">status", 7, &q), "bad pos");

    struct aprs_msg m, r;
    memset(&m, 0, sizeof m);
    strcpy(m.to, "VE1XYZ-7"); strcpy(m.text, "Hello from the radio"); strcpy(m.id, "42");
    n = aprs_msg_build(&m, s, sizeof s);
    CHECK(strcmp(s, ":VE1XYZ-7 :Hello from the radio{42") == 0, "msg %s", s);
    CHECK(aprs_msg_parse((uint8_t *)s, n, &r) && r.kind == APRS_MSG_TEXT && strcmp(r.to, "VE1XYZ-7") == 0 &&
          strcmp(r.text, m.text) == 0 && strcmp(r.id, "42") == 0, "msg parse");
    m.kind = APRS_MSG_ACK;
    n = aprs_msg_build(&m, s, sizeof s);
    CHECK(strcmp(s, ":VE1XYZ-7 :ack42") == 0 && aprs_msg_parse((uint8_t *)s, n, &r) && r.kind == APRS_MSG_ACK && strcmp(r.id, "42") == 0, "ack");
    m.kind = APRS_MSG_REJ;
    n = aprs_msg_build(&m, s, sizeof s);
    CHECK(aprs_msg_parse((uint8_t *)s, n, &r) && r.kind == APRS_MSG_REJ && strcmp(r.id, "42") == 0, "rej");
    const char *rp = ":N0CALL   :acknowledged{AB}C1";
    CHECK(aprs_msg_parse((const uint8_t *)rp, strlen(rp), &r) && r.kind == APRS_MSG_TEXT && strcmp(r.text, "acknowledged") == 0 &&
          strcmp(r.id, "AB") == 0, "reply-ack form %s %s", r.text, r.id);
    m.kind = APRS_MSG_TEXT; strcpy(m.text, "bad{brace");
    CHECK(aprs_msg_build(&m, s, sizeof s) == 0, "brace refused");
    uint32_t ctr = 99998; char id[6];
    aprs_msg_next_id(&ctr, id); CHECK(strcmp(id, "99999") == 0, "id %s", id);
    aprs_msg_next_id(&ctr, id); CHECK(strcmp(id, "1") == 0, "id wraps %s", id);

    static struct aprs_list l;
    aprs_list_init(&l);
    char call[12];
    for (unsigned i = 0; i < APRS_STATIONS + 1; i++) {
        snprintf(call, sizeof call, "VE1S%02u", i);
        aprs_list_heard(&l, call, &p, "WIDE1-1*", 100 + i);
    }
    CHECK(aprs_list_count(&l) == APRS_STATIONS && !aprs_list_find(&l, "VE1S00") && aprs_list_find(&l, "VE1S32"), "oldest dropped");
    aprs_list_heard(&l, "VE1S01", NULL, "", 500);
    const struct aprs_station *st = aprs_list_find(&l, "VE1S01");
    CHECK(st && st->heard == 500 && st->has_pos && st->code == 'k', "updated, position kept");

    uint8_t fb[AX25_FRAME_MAX];
    struct ax25_frame f;
    struct aprs_pos pos; struct aprs_msg msg;
    p.compressed = false;
    aprs_pos_build(&p, s, sizeof s);
    n = aprs_frame("VE1ABC-9", "WIDE1-1,WIDE2-1", s, fb, sizeof fb);
    CHECK(n > 0 && ax25_decode(fb, n, &f), "aprs frame");
    f.digi[0].bit7 = true;
    CHECK(aprs_rx(&l, &f, 900, &pos, &msg) == APRS_POSITION && (st = aprs_list_find(&l, "VE1ABC-9")) &&
          strcmp(st->path, "WIDE1-1*,WIDE2-1") == 0 && st->heard == 900, "rx position");
    n = aprs_frame("VE1ABC-9", NULL, ":VE1ABC   :ack7", fb, sizeof fb);
    CHECK(ax25_decode(fb, n, &f) && aprs_rx(&l, &f, 901, &pos, &msg) == APRS_MESSAGE && msg.kind == APRS_MSG_ACK, "rx message");

    struct aprs_beacon b;
    aprs_beacon_set(&b, 600, 1000);
    CHECK(aprs_beacon_due(&b, 1000) && !aprs_beacon_due(&b, 1599) && aprs_beacon_due(&b, 1600), "beacon");
    aprs_beacon_set(&b, 0, 0);
    CHECK(!aprs_beacon_due(&b, 5000), "beacon off");
}

/* ---------- the modem's round trip ---------- */
enum cond { C_FLAT, C_OFF_UP, C_OFF_DN, C_TWIST_HI, C_TWIST_LO, C_BAUD_UP, C_BAUD_DN, C_N };
static const char *cond_name[C_N] = { "flat", "tones +off", "tones -off", "twist +6 dB", "twist -6 dB", "baud +1%", "baud -1%" };

struct prof { const char *name; int hf; float fs; unsigned pre; float off; };

static void mk_cfg(const struct prof *p, struct afsk_cfg *c)
{
    if (p->hf) afsk_cfg_hf300(c, p->fs); else afsk_cfg_bell202(c, p->fs);
}

static float sbuf[1 << 16];
static uint8_t lvb[HDLC_TX_BITS(AX25_FRAME_MAX, 64, 4) / 8 + 1];

/* nframes through the channel: frames intact, false frames */
static void rx_feed(struct afsk_demod *d, struct hdlc_multi *h, float x)
{
    int b[AFSK_SLICERS_MAX];
    afsk_demod_feed_n(d, x, b);
    hdlc_multi_feed(h, b);
}

static void rx_init(struct afsk_demod *d, struct hdlc_multi *h, const struct afsk_cfg *c, hdlc_frame_cb cb, void *ctx)
{
    afsk_demod_init(d, c); afsk_demod_slicers(d, AFSK_SLICERS);
    hdlc_multi_init(h, AFSK_SLICERS, (uint32_t)(HDLC_MULTI_BITS * c->fs / c->baud), cb, ctx);
}

/* three deframers given one frame a few bits apart: one delivery; the frame
 * again a frame later: a second one */
static int mcount;
static void mcb(void *ctx, const uint8_t *p, size_t n) { (void)ctx; (void)p; (void)n; mcount++; }

static void test_hdlc_multi(void)
{
    uint8_t fb[AX25_FRAME_MAX];
    size_t n = aprs_frame("VE1ABC-9", "WIDE1-1", "=4438.93N/06334.52W>dup", fb, sizeof fb);
    size_t nb = hdlc_tx_build(fb, n, 4, 2, lvb, sizeof lvb * 8);
    struct hdlc_multi h;
    hdlc_multi_init(&h, 3, HDLC_MULTI_BITS, mcb, NULL);
    mcount = 0;
    for (int rep = 0; rep < 2; rep++) {
        int prev[3] = { 0, 0, 0 };
        for (size_t t = 0; t < nb + 12; t++) {
            int bits[3];
            for (int k = 0; k < 3; k++) {
                size_t lag = (size_t)k * 5u;
                bits[k] = -1;
                if (t >= lag && t - lag < nb) {
                    size_t i = t - lag;
                    int l = (lvb[i >> 3] >> (i & 7u)) & 1;
                    bits[k] = l == prev[k];
                    prev[k] = l;
                }
            }
            hdlc_multi_feed(&h, bits);
        }
        if (mcount != rep + 1) { printf("FAIL hdlc_multi: %d deliveries after copy %d\n", mcount, rep + 1); fails++; }
    }
    if (h.dups != 4) { printf("FAIL hdlc_multi: %u copies dropped, want 4\n", (unsigned)h.dups); fails++; }
    else printf("hdlc_multi: 2 frames from 6 copies, 4 dropped\n");
}

static int run_cell(const struct prof *p, enum cond c, float snr_db, int nframes, int *false_frames)
{
    struct afsk_cfg rc, tc;
    mk_cfg(p, &rc); tc = rc;
    if (c == C_OFF_UP) { tc.mark_hz += p->off; tc.space_hz += p->off; }
    if (c == C_OFF_DN) { tc.mark_hz -= p->off; tc.space_hz -= p->off; }
    if (c == C_BAUD_UP) tc.baud *= 1.01f;
    if (c == C_BAUD_DN) tc.baud *= 0.99f;
    struct afsk_demod d; struct afsk_mod m; struct hdlc_multi h;
    static struct got g;
    memset(&g, 0, sizeof g);
    g.want = nframes;
    rx_init(&d, &h, &rc, on_frame, &g); afsk_mod_init(&m, &tc, 1.0f);
    if (c == C_TWIST_HI) afsk_mod_twist(&m, 1.0f, 0.5f);   /* de-emphasised: the high tone 6 dB down */
    if (c == C_TWIST_LO) afsk_mod_twist(&m, 0.5f, 1.0f);   /* pre-emphasised */
    float sigma = snr_db > 90.0f ? 0.0f : sqrtf(0.5f / powf(10.0f, snr_db / 10.0f) * (p->fs * 0.5f) / 3000.0f);
    for (int k = 0; k < nframes; k++) {
        char info[80];
        snprintf(info, sizeof info, "=4438.93N/06334.52W>pmr171 modem round trip, frame %04d", k);
        uint8_t fb[AX25_FRAME_MAX];
        size_t n = aprs_frame("VE1ABC-9", "WIDE1-1,WIDE2-1", info, fb, sizeof fb);
        size_t nb = hdlc_tx_build(fb, n, p->pre, 2, lvb, sizeof lvb * 8);
        afsk_mod_start(&m, lvb, nb);
        size_t gap = (size_t)(p->fs * (0.05f + 0.1f * unif()));
        for (;;) {
            size_t got = 0;
            if (gap) { got = gap < sizeof sbuf / sizeof sbuf[0] ? gap : sizeof sbuf / sizeof sbuf[0]; memset(sbuf, 0, got * sizeof(float)); gap -= got; }
            else got = afsk_mod_render(&m, sbuf, sizeof sbuf / sizeof sbuf[0]);
            if (!got) break;
            for (size_t i = 0; i < got; i++) {
                rx_feed(&d, &h, sbuf[i] + sigma * gauss());
            }
        }
    }
    for (size_t i = 0; i < (size_t)(p->fs * 0.1f); i++) {      /* a last stretch of noise */
        rx_feed(&d, &h, sigma * gauss());
    }
    int ok = 0;
    for (int k = 0; k < nframes; k++) ok += g.seen[k];
    if (false_frames) *false_frames = g.bad;
    return ok;
}

/* seconds of noise (kind 0), silence (1) or random AFSK (2): FCS passes */
static int run_garbage(const struct prof *p, int kind, double seconds)
{
    struct afsk_cfg c; mk_cfg(p, &c);
    struct afsk_demod d; struct afsk_mod m; struct hdlc_multi h; struct got g = {0};
    rx_init(&d, &h, &c, on_frame, &g); afsk_mod_init(&m, &c, 1.0f);
    size_t total = (size_t)(seconds * p->fs), done = 0;
    while (done < total) {
        size_t n = sizeof sbuf / sizeof sbuf[0];
        if (n > total - done) n = total - done;
        if (kind == 2) {
            for (size_t i = 0; i < sizeof lvb; i++) lvb[i] = (uint8_t)rnd32();
            afsk_mod_start(&m, lvb, sizeof lvb * 8);
            n = afsk_mod_render(&m, sbuf, n);
        }
        for (size_t i = 0; i < n; i++) {
            float x = kind == 0 ? 0.3f * gauss() : kind == 1 ? 0.0f : sbuf[i];
            rx_feed(&d, &h, x);
        }
        done += n;
    }
    return g.n;
}

static double cycles_per_sample(const struct prof *p)
{
    struct afsk_cfg c; mk_cfg(p, &c);
    struct afsk_demod d; afsk_demod_init(&d, &c);
    for (size_t i = 0; i < sizeof sbuf / sizeof sbuf[0]; i++) sbuf[i] = 0.3f * gauss();
    volatile int sink = 0;
    struct timespec a, b;
    unsigned long long t0 = 0, t1 = 0;
    clock_gettime(CLOCK_MONOTONIC, &a);
#if defined(__x86_64__)
    t0 = __builtin_ia32_rdtsc();
#endif
    for (int r = 0; r < 40; r++)
        for (size_t i = 0; i < sizeof sbuf / sizeof sbuf[0]; i++) sink += afsk_demod_feed(&d, sbuf[i]);
#if defined(__x86_64__)
    t1 = __builtin_ia32_rdtsc();
#endif
    clock_gettime(CLOCK_MONOTONIC, &b);
    double ns = ((double)(b.tv_sec - a.tv_sec) * 1e9 + (double)(b.tv_nsec - a.tv_nsec)) / (40.0 * (double)(sizeof sbuf / sizeof sbuf[0]));
    (void)sink;
    printf("  %s: %.1f ns a sample, %.1f TSC cycles a sample\n", p->name, ns,
           (double)(t1 - t0) / (40.0 * (double)(sizeof sbuf / sizeof sbuf[0])));
    return ns;
}

static const struct prof P[] = {
    { "1200 Bd, 12 kHz", 0, 12000.0f, 24, 50.0f },
    { "1200 Bd, 48 kHz", 0, 48000.0f, 24, 50.0f },
    { "300 Bd, 12 kHz",  1, 12000.0f, 12, 20.0f },
    { "300 Bd, 48 kHz",  1, 48000.0f, 12, 20.0f },
};
static const float SNR[] = { 99.0f, 15.0f, 12.0f, 9.0f, 6.0f, 3.0f };
#define NSNR (sizeof SNR / sizeof SNR[0])

int main(int argc, char **argv)
{
    int table = argc > 1 && strcmp(argv[1], "--table") == 0;
    test_hdlc_ax25();
    test_hdlc_multi();
    test_kiss();
    test_aprs();
    printf("packet units: %d failed\n", fails);

    /* clean channel, every condition: every frame */
    for (size_t pi = 0; pi < 4; pi++)
        for (int c = 0; c < C_N; c++) {
            int bad = 0, ok = run_cell(&P[pi], (enum cond)c, 99.0f, 50, &bad);
            CHECK(ok == 50 && bad == 0, "%s %s clean: %d/50, %d false", P[pi].name, cond_name[c], ok, bad);
        }
    /* garbage: 10 minutes of noise and of random AFSK, a minute of silence */
    for (size_t pi = 0; pi < 4; pi++) {
        int fn = run_garbage(&P[pi], 0, 600.0), fs = run_garbage(&P[pi], 1, 60.0), fa = run_garbage(&P[pi], 2, 600.0);
        printf("  %s: false frames in 10 min noise %d, 1 min silence %d, 10 min random AFSK %d\n", P[pi].name, fn, fs, fa);
        CHECK(fn == 0 && fs == 0 && fa == 0, "false frames");
    }
    for (size_t pi = 0; pi < 4; pi++) cycles_per_sample(&P[pi]);

    if (table) {
        for (size_t pi = 0; pi < 4; pi++) {
            printf("\n%s, frames of 500 (SNR in 3 kHz; offset %.0f Hz)\n| condition |", P[pi].name, (double)P[pi].off);
            for (size_t s = 0; s < NSNR; s++) { if (SNR[s] > 90.0f) printf(" clean |"); else printf(" %.0f dB |", (double)SNR[s]); }
            printf("\n|---|");
            for (size_t s = 0; s < NSNR; s++) printf("---|");
            printf("\n");
            for (int c = 0; c < C_N; c++) {
                printf("| %s |", cond_name[c]);
                int falses = 0;
                for (size_t s = 0; s < NSNR; s++) { int bad = 0; printf(" %d |", run_cell(&P[pi], (enum cond)c, SNR[s], 500, &bad)); falses += bad; }
                printf("%s\n", falses ? " (false frames!)" : "");
                fflush(stdout);
            }
        }
    }
    printf("packet: %d failed\n", fails);
    return fails != 0;
}
