/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 on the host: the code's own checks, each submode's modem in white
 * noise, every frame kind, messages over frames, the free-text codes, the
 * alphabet, the station tables and the settings that send. --table prints
 * the decode table. */
#include "fx_ring.h"
#include "js8.h"
#include "js8_msg.h"
#include "js8_station.h"
#include "js8_tables.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }
static float gauss(void) { double u = (rnd() + 1.0) / 4294967297.0, v = rnd() / 4294967296.0; return (float)(sqrt(-2.0 * log(u)) * cos(6.283185307 * v)); }
static void rtext(char t[13]) { for (int i = 0; i < 12; i++) t[i] = js8_a64[rnd() % 64]; t[12] = 0; }

static uint8_t mem[256 * 1024] __attribute__((aligned(8)));
static float slot_buf[30 * 12000];
static size_t high[JS8_NSUB];
/* sliced decode: rows and candidates a slice (0: whole), the longest slices seen, ms */
static uint32_t sl_rows;
static uint8_t sl_ldpc;    /* LDPC passes a slice in the sliced run (js8_cfg ldpc_slice) */
static int sl_cand, sl_n;
static double sl_search_ms, sl_cand_ms, sl_total_ms;
static uint32_t sl_cands;   /* the candidates of the last run_slot */
static double now_ms(void) { struct timespec ts; timespec_get(&ts, TIME_UTC); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; }

/* one slot of nsig frames at snr dB in white noise, into slot_buf; their texts in tx */
static void make_slot(enum js8_sub s, int nsig, float snr, char tx[][13])
{
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u;
    for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
    float amp = sqrtf(2.0f * powf(10.0f, snr / 10.0f) * 2500.0f / 6000.0f);
    for (int k = 0; k < nsig; k++) {
        rtext(tx[k]);
        struct js8_tx t;
        int dt = (int)(rnd() % 300) - 100;   /* -0.1 to +0.2 s */
        float hz = 300.0f + 600.0f * k + (float)(rnd() % 50);
        js8_tx_prepare(&t, s, tx[k], (uint8_t)(rnd() & 7), hz, 12000, (uint32_t)(si->start_ms + dt));
        static float b[4096];
        uint32_t o = 0, n;
        while ((n = js8_tx_fill(&t, b, 4096)) > 0) { for (uint32_t i = 0; i < n && o + i < N; i++) slot_buf[o + i] += amp * b[i]; o += n; }
    }
}

/* one slot of nsig frames at snr dB in white noise; the count decoded right, *bad the rest */
static int run_slot(enum js8_sub s, int nsig, float snr, int *bad, int8_t *snr_err_sum, int *nsnr)
{
    const struct js8_sub_info *si = js8_sub(s);
    uint32_t N = si->period_ms * 12u;
    char tx[6][13];
    make_slot(s, nsig, snr, tx);
    struct arena a;
    arena_init(&a, mem, sizeof mem);
    struct js8_cfg c;
    js8_cfg_default(&c, s);
    if (sl_rows) c.ldpc_slice = sl_ldpc;
    enum arena_rc rc;
    struct js8 *e = js8_open(&a, &c, &rc);
    if (!e) { printf("open failed %d\n", rc); return -1; }
    int64_t t0 = 10 * (int64_t)si->period_ms;    /* slot 10 */
    int ev = 0;
    for (uint32_t i = 0; i < N; i += 1200) { js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t0 + i / 12); ev |= js8_poll(e, t0 + i / 12, NULL); }
    ev |= js8_poll(e, t0 + N / 12, NULL);
    int got = 0;
    *bad = 0;
    if (ev & JS8_EV_DECODE) {
        int n;
        if (sl_rows) {
            int r;
            bool searching = true;    /* until the slice that sorts the candidates */
            do {
                struct js8_stats s0;
                js8_stats(e, &s0);
                const double t = now_ms();
                r = js8_decode_step(e, sl_rows, sl_cand);
                const double d = now_ms() - t;
                sl_n++;
                sl_total_ms += d;
                if (searching) { if (d > sl_search_ms) sl_search_ms = d; } else if (d > sl_cand_ms) sl_cand_ms = d;
                struct js8_stats s1;
                js8_stats(e, &s1);
                if (s1.candidates != s0.candidates) searching = false;
            } while (r == JS8_DECODE_MORE);
            n = r;
            CHECK(js8_decode_step(e, sl_rows, sl_cand) == -1, "nothing waits after the last slice");
        } else n = js8_decode(e);
        const struct js8_rx *l = js8_list(e, &n);
        for (int i = 0; i < n; i++) {
            int hit = 0;
            for (int k = 0; k < nsig; k++) if (!strcmp(l[i].text, tx[k])) hit = 1;
            if (hit) { got++; if (snr_err_sum) { *snr_err_sum += (int8_t)(l[i].snr - (int)snr); (*nsnr)++; } } else (*bad)++;
            CHECK(l[i].slot == 10, "slot %lld", (long long)l[i].slot);
        }
    }
    struct js8_stats st;
    js8_stats(e, &st);
    if (st.arena_used > high[s]) high[s] = st.arena_used;
    sl_cands = st.candidates;
    js8_close(e);
    return got;
}

static void test_code(void)
{
    char t[13];
    uint8_t cw[174], tones[JS8_NN];
    int ok = 1;
    for (int i = 0; i < 200; i++) { rtext(t); js8_codeword(t, (uint8_t)(i & 7), cw); if (js8_ldpc_check(cw)) ok = 0; }
    CHECK(ok, "generator rows don't satisfy the parity checks");
    js8_codeword("HELLOWORLD00", 0, cw);
    cw[100] ^= 1;
    CHECK(js8_ldpc_check(cw) == 3, "a flipped bit fails its 3 checks: %d", js8_ldpc_check(cw));
    CHECK(js8_encode(JS8_NORMAL, "HELLO WORLD!", 0, tones) == -1, "a character outside the air alphabet");
    js8_encode(JS8_NORMAL, "HELLOWORLD00", 0, tones);
    CHECK(tones[0] == 4 && tones[36] == 4 && tones[72] == 4, "Normal: the original Costas array three times");
    js8_encode(JS8_FAST, "HELLOWORLD00", 0, tones);
    CHECK(tones[0] == 0 && tones[36] == 1 && tones[72] == 2, "Fast: the modified arrays");
    CHECK(js8_slot_of(JS8_NORMAL, 14999) == 0 && js8_slot_of(JS8_NORMAL, 15000) == 1 && js8_slot_of(JS8_TURBO, -1) == -1, "slots");
}

static void test_modem(void)
{
    for (int s = 0; s < JS8_NSUB; s++) {
        int bad, got = run_slot((enum js8_sub)s, 4, -10.0f, &bad, NULL, NULL);
        CHECK(got == 4 && bad == 0, "%s at -10 dB: %d of 4, %d false", js8_sub(s)->name, got, bad);
    }
    /* a slot whose audio starts late isn't decoded */
    struct arena a; struct js8_cfg c; enum arena_rc rc;
    arena_init(&a, mem, sizeof mem);
    js8_cfg_default(&c, JS8_NORMAL);
    struct js8 *e = js8_open(&a, &c, &rc);
    static float z[1200];
    int ev = 0;
    for (int64_t t = 2000; t < 15000; t += 100) { js8_feed(e, z, 1200, t); ev |= js8_poll(e, t, NULL); }
    js8_feed(e, z, 1200, 15000);
    ev |= js8_poll(e, 15000, NULL);
    CHECK(!(ev & JS8_EV_DECODE), "a slot started 2 s late was decoded");
    struct js8_stats st; js8_stats(e, &st);
    CHECK(st.late_slots == 1, "late %u", st.late_slots);
    CHECK(js8_open(&a, &c, &rc) == NULL && rc == ARENA_BUSY, "a second open while the arena is held");
    js8_close(e);
}

static void air_rt(const struct js8_air *a, struct js8_frame *f, const char *what)
{
    uint8_t tones[JS8_NN];
    CHECK(js8_encode(JS8_NORMAL, a->text, a->i3, tones) == 0, "%s: air text encodes", what);
    CHECK(js8_frame_unpack(a, f) == 0, "%s: unpacks", what);
}

static void test_frames(void)
{
    char out[16]; bool p = false;
    const char *calls[] = { "K1ABC", "KN4CRD", "W1A", "VE1XYZ", "3DA0XY", "@ALLCALL", "<....>" };
    for (unsigned i = 0; i < sizeof calls / sizeof *calls; i++) {
        uint32_t v = js8_call_pack(calls[i], &p);
        js8_call_unpack(v, false, out);
        CHECK(v && !strcmp(out, calls[i]), "call %s -> %s", calls[i], out);
    }
    p = false;
    uint32_t v = js8_call_pack("K1ABC/P", &p);
    js8_call_unpack(v, p, out);
    CHECK(p && !strcmp(out, "K1ABC/P"), "portable %s", out);
    CHECK(js8_call_compound("KN4CRD/QRP") && js8_call_compound("VE1/K1ABC") && !js8_call_compound("K1ABC"), "compound calls");
    const char *grids[] = { "FN20", "EM73", "JO65", "AA00", "RR99", "FN85" };
    for (unsigned i = 0; i < 6; i++) { js8_grid_unpack(js8_grid_pack(grids[i]), out); CHECK(!strcmp(out, grids[i]), "grid %s -> %s", grids[i], out); }
    const char *an50[] = { "KN4CRD/P", "VE1/KN4CRD", "K1ABC" };
    for (unsigned i = 0; i < 3; i++) { js8_an50_unpack(js8_an50_pack(an50[i]), out); CHECK(!strcmp(out, an50[i]), "an50 %s -> %s", an50[i], out); }

    struct js8_air a; struct js8_frame f;
    js8_pack_heartbeat("K1ABC", "FN20", false, 0, 3, &a); air_rt(&a, &f, "heartbeat");
    CHECK(f.kind == JS8_K_HEARTBEAT && !strcmp(f.call, "K1ABC") && !strcmp(f.grid, "FN20") && !f.cq && f.i3 == 3, "heartbeat %s %s", f.call, f.grid);
    js8_pack_heartbeat("K1ABC", "FN20", true, 1, 3, &a); air_rt(&a, &f, "cq");
    CHECK(f.cq && f.hb == 1 && !strcmp(js8_cqs[f.hb], "CQ DX"), "CQ DX");
    js8_pack_compound("KN4CRD/P", "EM73", -99, 0, 1, &a); air_rt(&a, &f, "compound");
    CHECK(f.kind == JS8_K_COMPOUND && !strcmp(f.call, "KN4CRD/P") && !strcmp(f.grid, "EM73"), "compound %s %s", f.call, f.grid);
    js8_pack_compound("KN4CRD/P", NULL, js8_cmd_find(" SNR"), -12, 0, &a); air_rt(&a, &f, "compound directed");
    CHECK(f.kind == JS8_K_COMPOUND_DIRECTED && f.cmd == js8_cmd_find(" SNR") && f.num == -12, "compound directed %d %d", f.cmd, f.num);
    js8_pack_directed("K1ABC", "KN4CRD/P", js8_cmd_find(" SNR"), 7, 0, &a); air_rt(&a, &f, "directed");
    CHECK(f.kind == JS8_K_DIRECTED && !strcmp(f.from, "K1ABC") && !strcmp(f.to, "KN4CRD/P") && f.num == 7 && !strcmp(js8_cmd_name(f.cmd), " SNR"), "directed %s %s %d", f.from, f.to, f.num);
    js8_pack_directed("K1ABC", "@ALLCALL", js8_cmd_find(" GRID?"), JS8_NO_NUM, 0, &a); air_rt(&a, &f, "directed group");
    CHECK(!strcmp(f.to, "@ALLCALL") && !strcmp(js8_cmd_name(f.cmd), " GRID?") && f.num == JS8_NO_NUM, "group %s", f.to);
    int c = js8_pack_data(JS8_NORMAL, "HELLO WORLD", 0, &a); air_rt(&a, &f, "data");
    CHECK(c == 11 && (f.kind == JS8_K_DATA || f.kind == JS8_K_DATA_JSC) && !strcmp(f.text, "HELLO WORLD"), "data %d %s", c, f.text);
    c = js8_pack_data(JS8_NORMAL, "QZXJ", 0, &a); air_rt(&a, &f, "huffman data");
    CHECK(c == 4 && !strcmp(f.text, "QZXJ"), "huffman %d %s kind %d", c, f.text, f.kind);
    c = js8_pack_data(JS8_NORMAL, "WIL CALL YOU LATER, BUSY NOW", 0, &a); air_rt(&a, &f, "a comma later on");
    CHECK(c == 13 && f.kind == JS8_K_DATA_JSC && !strcmp(f.text, "WIL CALL YOU "), "a character Huffman lacks: JS8Call's word code, %d '%s' kind %d", c, f.text, f.kind);
    c = js8_pack_data(JS8_TURBO, "HOW ARE YOU", 0, &a); air_rt(&a, &f, "fast data");
    CHECK(f.kind == JS8_K_FAST_DATA && (a.i3 & JS8_I3_DATA) && !strncmp(f.text, "HOW ARE YOU", (size_t)c), "fast %d %s", c, f.text);
}

static void test_codes(void)
{
    const char *s = "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG  73 DE K1ABC";
    uint8_t bits[2048]; char out[256]; int ch;
    int n = js8_jsc_encode(s, bits, 2048, &ch);
    CHECK(n > 0 && ch == (int)strlen(s), "jsc took %d of %zu", ch, strlen(s));
    js8_jsc_decode(bits, n, out, sizeof out);
    CHECK(!strcmp(out, s), "jsc round trip '%s'", out);
    printf("js8 jsc: %zu characters in %d bits\n", strlen(s), n);
    n = js8_huff_encode(s, bits, 2048, &ch);
    js8_huff_decode(bits, n, out, sizeof out);
    CHECK(ch == (int)strlen(s) && !strcmp(out, s), "huffman round trip '%s'", out);
    printf("js8 huffman: %zu characters in %d bits\n", strlen(s), n);
    CHECK(js8_text_check(JS8_NORMAL, "Hello, world? 73") == 0, "plain text passes");
    CHECK(js8_text_check(JS8_NORMAL, "AB\001C") == 3, "a control character is caught at 3");
    CHECK(js8_text_check(JS8_TURBO, "OK\x7f") == 3, "DEL is caught");
}

static void join_all(const struct js8_air *fr, int n, int lose, struct js8_msg *m, int *done)
{
    struct js8_join j; js8_join_init(&j);
    *done = 0;
    for (int i = 0; i < n; i++) {
        if (i == lose) continue;
        struct js8_frame f; struct js8_rx rx = { .hz = 1500, .snr = -5, .slot = 100 + i };
        CHECK(js8_frame_unpack(&fr[i], &f) == 0, "frame %d unpacks", i);
        *done += js8_join_add(&j, &f, &rx, m);
    }
}

static void test_messages(void)
{
    struct js8_air fr[16]; struct js8_msg m; int done;
    const char *body = "HELLO THIS IS A LONG MESSAGE OVER SEVERAL FRAMES 73";
    char txt[200];
    snprintf(txt, sizeof txt, "KN4CRD %s", body);
    int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", txt, fr, 16);
    CHECK(n >= 4 && (fr[0].i3 & JS8_I3_FIRST) && (fr[n - 1].i3 & JS8_I3_LAST), "built %d frames", n);
    join_all(fr, n, -1, &m, &done);
    CHECK(done == 1 && !strcmp(m.from, "K1ABC") && !strcmp(m.to, "KN4CRD") && !strcmp(m.text, body) && !m.lost, "joined '%s' %s>%s", m.text, m.from, m.to);
    join_all(fr, n, 2, &m, &done);
    CHECK(done == 1 && m.lost && strstr(m.text, "...") && strncmp(m.text, body, 5) == 0, "one lost: '%s'", m.text);
    n = js8_build(JS8_FAST, "K1ABC", "FN20", txt, fr, 16);
    join_all(fr, n, -1, &m, &done);
    CHECK(done == 1 && !strcmp(m.text, body), "fast joined '%s'", m.text);
    n = js8_build(JS8_NORMAL, "KN4CRD/P", "EM73", "K1ABC SNR?", fr, 16);
    join_all(fr, n, -1, &m, &done);
    CHECK(n == 1 && done && !strcmp(m.from, "KN4CRD/P"), "portable from: the /P bit, one frame: %d %s", n, m.from);
    n = js8_build(JS8_NORMAL, "VE1/KN4CRD", "EM73", "K1ABC SNR?", fr, 16);
    join_all(fr, n, -1, &m, &done);
    CHECK(n == 2 && done && !strcmp(m.from, "VE1/KN4CRD") && !strcmp(m.to, "K1ABC") && !strcmp(js8_cmd_name(m.cmd), " SNR?"), "compound from: %d %s>%s", n, m.from, m.to);
    n = js8_build(JS8_NORMAL, "K1ABC", "FN20", "VE1/KN4CRD SNR -7", fr, 16);
    join_all(fr, n, -1, &m, &done);
    CHECK(n == 2 && done && !strcmp(m.to, "VE1/KN4CRD") && m.num == -7, "compound to: %d %s %d", n, m.to, m.num);
    /* each directed command packs and comes back by name */
    int bad = 0;
    for (int i = 0; i < js8_ncmds; i++) {
        if (js8_cmds[i].value < 0) continue;
        char t[40]; snprintf(t, sizeof t, "KN4CRD%s", js8_cmds[i].key);
        int k = js8_build(JS8_NORMAL, "K1ABC", "FN20", t, fr, 16);
        join_all(fr, k, -1, &m, &done);
        if (k < 1 || !done || m.cmd != js8_cmds[i].value) { bad++; printf("cmd '%s': %d frames cmd %d\n", js8_cmds[i].key, k, m.cmd); }
    }
    CHECK(bad == 0, "%d commands failed", bad);
}

static void test_over_air(void)
{
    /* a message over the modem, frame by frame, 12 dB under the noise */
    struct js8_air fr[16]; struct js8_msg m; struct js8_join j; js8_join_init(&j);
    const char *txt = "KN4CRD GOOD MORNING FROM THE RADIO";
    int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", txt, fr, 16), done = 0;
    for (int i = 0; i < n; i++) {
        uint32_t N = 15000 * 12;
        for (uint32_t k = 0; k < N; k++) slot_buf[k] = gauss();
        struct js8_tx t;
        js8_tx_prepare(&t, JS8_NORMAL, fr[i].text, fr[i].i3, 1210.0f, 12000, 500);
        static float b[4096]; uint32_t o = 0, q;
        float amp = sqrtf(2.0f * powf(10.0f, -1.2f) * 2500.0f / 6000.0f);
        while ((q = js8_tx_fill(&t, b, 4096)) > 0) { for (uint32_t x = 0; x < q; x++) slot_buf[o + x] += amp * b[x]; o += q; }
        struct arena a; struct js8_cfg c; enum arena_rc rc;
        arena_init(&a, mem, sizeof mem); js8_cfg_default(&c, JS8_NORMAL);
        struct js8 *e = js8_open(&a, &c, &rc);
        int64_t t0 = (int64_t)(200 + i) * 15000;
        for (uint32_t k = 0; k < N; k += 1200) js8_feed(e, slot_buf + k, 1200, t0 + k / 12);
        js8_poll(e, t0 + 15000, NULL);
        int cnt = js8_decode(e);
        const struct js8_rx *l = js8_list(e, &cnt);
        for (int k = 0; k < cnt; k++) {
            struct js8_frame f; struct js8_air ra; memcpy(ra.text, l[k].text, 13); ra.i3 = l[k].i3;
            if (!js8_frame_unpack(&ra, &f)) done += js8_join_add(&j, &f, &l[k], &m);
        }
        js8_close(e);
    }
    CHECK(done == 1 && !strcmp(m.text, "GOOD MORNING FROM THE RADIO") && !strcmp(m.from, "K1ABC"), "over the air: %d '%s'", done, done ? m.text : "");
}

static void test_station(void)
{
    struct js8_station st; struct js8_air a; char reply[80];
    js8_station_init(&st, "KN4CRD", "EM73");
    CHECK(!st.set.heartbeat && !st.set.autoreply, "sending settings start off");
    CHECK(js8_station_hb_due(&st, 0, &a) == 0 && js8_station_hb_due(&st, 3600000, &a) == 0, "no heartbeat while it's off");
    struct js8_msg m = { .from = "K1ABC", .to = "KN4CRD", .grid = "FN20", .cmd = js8_cmd_find(" SNR?"), .num = JS8_NO_NUM, .snr = -12, .hz = 900 };
    int r = js8_station_heard(&st, &m, 1000, reply, sizeof reply);
    CHECK(r == 0 && st.ninbox == 0 && st.nact == 1 && !strcmp(st.act[0].grid, "FN20"), "SNR? heard, no reply while off");
    st.set.autoreply = JS8_A_GRID;
    CHECK(js8_station_heard(&st, &m, 2000, reply, sizeof reply) == 0, "SNR off while GRID on");
    st.set.autoreply |= JS8_A_SNR;
    r = js8_station_heard(&st, &m, 3000, reply, sizeof reply);
    CHECK(r == 1 && !strcmp(reply, "K1ABC SNR -12"), "SNR reply '%s'", reply);
    struct js8_air fr[8]; int n = js8_build(JS8_NORMAL, st.mycall, st.mygrid, reply, fr, 8);
    CHECK(n == 1, "the reply is one frame: %d", n);
    st.set.heartbeat = true;
    CHECK(js8_station_hb_due(&st, 5000, &a) == 1 && js8_station_hb_due(&st, 6000, &a) == 0 && js8_station_hb_due(&st, 5000 + 1800000, &a) == 1, "heartbeat every 30 min once on");
    /* the tables full */
    js8_station_init(&st, "KN4CRD", "EM73");
    for (int i = 0; i < 60; i++) {
        struct js8_msg h = { .heartbeat = true, .cmd = -99, .num = JS8_NO_NUM };
        snprintf(h.text, sizeof h.text, "MESSAGE %d", i);
        snprintf(h.from, sizeof h.from, "K%dAB%c", i % 10, 'A' + i / 10);
        snprintf(h.to, sizeof h.to, "%s", i < 20 ? "KN4CRD" : "");
        js8_station_heard(&st, &h, 10000 + i, reply, sizeof reply);
    }
    CHECK(st.nact == JS8_ACT_N && st.nhb == JS8_HB_N && st.ninbox == JS8_INBOX_N && st.inbox_dropped == 4, "full: %d %d %d %u", st.nact, st.nhb, st.ninbox, st.inbox_dropped);
    int stale = 0;
    for (int i = 0; i < st.nact; i++) if (st.act[i].last_ms < 10020) stale++;
    CHECK(stale == 0, "the stalest went first: %d left", stale);
    CHECK(!strcmp(st.inbox[0].from, "K4ABA") && !strcmp(st.inbox[0].text, "MESSAGE 4") && !strcmp(st.inbox[JS8_INBOX_N - 1].from, "K9ABB")
          && !strcmp(st.inbox[JS8_INBOX_N - 1].text, "MESSAGE 19"), "the oldest messages went, the newest is last (%s, %s)", st.inbox[0].from, st.inbox[JS8_INBOX_N - 1].from);
    /* a question the radio answers itself, or a heartbeat's report, takes no place, so it drops nothing */
    static const char *const none[] = { " SNR?", "?", " GRID?", " INFO?", " STATUS?", " HEARING?", " HEARTBEAT SNR" };
    for (unsigned i = 0; i < sizeof none / sizeof *none; i++) {
        struct js8_msg c = { .from = "W1AW", .to = "KN4CRD", .cmd = js8_cmd_find(none[i]), .num = JS8_NO_NUM };
        js8_station_heard(&st, &c, 20000, reply, sizeof reply);
    }
    CHECK(st.inbox_dropped == 4 && !strcmp(st.inbox[0].text, "MESSAGE 4"), "questions with no text: nothing dropped (%u)", st.inbox_dropped);
    /* a short answer is for the operator, with no text too: each is kept */
    static const char *const kept[] = { " YES", " NO", " 73", " RR", " QSL", " QSL?", " FB", " AGN?", " ACK", " SNR" };
    struct js8_station ans;
    js8_station_init(&ans, "KN4CRD", "EM73");
    for (unsigned i = 0; i < sizeof kept / sizeof *kept; i++) {
        struct js8_msg c = { .from = "W1AW", .to = "KN4CRD", .cmd = js8_cmd_find(kept[i]), .num = i == 9 ? -7 : JS8_NO_NUM };
        CHECK(js8_cmd_name(c.cmd) != NULL, "a command: %s", kept[i]);
        js8_station_heard(&ans, &c, 20000, reply, sizeof reply);
        CHECK(ans.ninbox == (int)i + 1 && ans.inbox[i].cmd == c.cmd, "%s with no text is kept", kept[i]);
    }
    struct js8_msg t = { .from = "W1AW", .to = "KN4CRD", .cmd = js8_cmd_find(" MSG"), .num = JS8_NO_NUM, .text = "HELLO" };
    js8_station_heard(&st, &t, 20000, reply, sizeof reply);
    CHECK(st.ninbox == JS8_INBOX_N && st.inbox_dropped == 5 && !strcmp(st.inbox[0].text, "MESSAGE 5") && !strcmp(st.inbox[JS8_INBOX_N - 1].text, "HELLO")
          && st.inbox[JS8_INBOX_N - 1].cmd == t.cmd, "MSG with text: kept, the oldest gone");
}

/* sec-fixes-1: whom the automatic replies answer, and whom HEARING names */
static void test_reply_to(void)
{
    static const char *const no[] = { "@ALLCALL", "@HB", "@K1ABC", "KN4CRD", "KN4CRD/P", "VP9/KN4CRD", "HELLO", "SEND HELP", "K", "", "12345", "<....>", "K1 ABC" };
    static const char *const yes[] = { "K1ABC", "K1ABC/P", "VP9/K1ABC", "DL0XYZ" };
    static const char *const ask[] = { " SNR?", "?", " GRID?", " INFO?", " STATUS?", " HEARING?", " MSG", " QUERY MSGS" };
    struct js8_station st; char reply[80];
    js8_station_init(&st, "KN4CRD", "EM73");
    st.set.autoreply = 0x7F;
    strcpy(st.set.info, "INFO TEXT"); strcpy(st.set.status, "STATUS TEXT");
    for (unsigned c = 0; c < sizeof ask / sizeof ask[0]; c++) {
        struct js8_msg m = { .to = "KN4CRD", .cmd = js8_cmd_find(ask[c]), .num = JS8_NO_NUM, .snr = 5 };
        CHECK(m.cmd != -99, "%s is a command", ask[c]);
        for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) {
            snprintf(m.from, sizeof m.from, "%s", no[i]);
            CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 0, "no reply to '%s' asking%s", no[i], ask[c]);
        }
        for (unsigned i = 0; i < sizeof yes / sizeof yes[0]; i++) {
            snprintf(m.from, sizeof m.from, "%s", yes[i]);
            CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 1 && !strncmp(reply, yes[i], strlen(yes[i])), "a reply to %s asking%s", yes[i], ask[c]);
        }
    }
    /* the names in a HEARING reply: heard first, the callsigns after them */
    js8_station_init(&st, "KN4CRD", "EM73");
    st.set.autoreply = JS8_A_HEARING;
    struct js8_msg h = { .heartbeat = true, .cmd = -99, .num = JS8_NO_NUM };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) { snprintf(h.from, sizeof h.from, "%s", no[i]); js8_station_heard(&st, &h, 1000, reply, sizeof reply); }
    struct js8_msg q = { .from = "W1AW", .to = "KN4CRD", .cmd = js8_cmd_find(" HEARING?"), .num = JS8_NO_NUM };
    CHECK(js8_station_heard(&st, &q, 2000, reply, sizeof reply) == 1 && !strcmp(reply, "W1AW HEARING"), "nothing but words heard: none named ('%s')", reply);
    for (unsigned i = 0; i < sizeof yes / sizeof yes[0]; i++) { snprintf(h.from, sizeof h.from, "%s", yes[i]); js8_station_heard(&st, &h, 1000, reply, sizeof reply); }
    CHECK(js8_station_heard(&st, &q, 2000, reply, sizeof reply) == 1 && !strcmp(reply, "W1AW HEARING K1ABC K1ABC/P VP9/K1ABC"), "the first three callsigns named ('%s')", reply);
}

/* one automatic reply per station in 5 minutes; a full table refuses, and never forgets one early */
static void test_reply_limit(void)
{
    static const uint32_t start[] = { 0, 1, 1000000u, 0xFFFFFFFFu - 100000u };   /* the last: the tick wraps on the way */
    for (unsigned s = 0; s < sizeof start / sizeof start[0]; s++) {
        struct js8_replied r;
        memset(&r, 0, sizeof r);
        const uint32_t t = start[s];
        CHECK(js8_reply_ok(&r, "K1ABC", t) && js8_reply_ok(&r, "K1ABC", t + 1), "asked only: nothing counted");
        js8_reply_sent(&r, "K1ABC", t);
        CHECK(!js8_reply_ok(&r, "K1ABC", t) && !js8_reply_ok(&r, "K1ABC", t + 299999u) && js8_reply_ok(&r, "W1AW", t), "K1ABC waits, W1AW doesn't");
        CHECK(js8_reply_ok(&r, "K1ABC", t + 300000u), "5 minutes on: answered again");
        memset(&r, 0, sizeof r);
        char c[JS8_CALL_LEN];
        for (int i = 0; i < JS8_REPLIED_N; i++) {
            snprintf(c, sizeof c, "K%dA%c", i % 10, 'A' + i);
            CHECK(js8_reply_ok(&r, c, t + (uint32_t)i * 1000u), "%d in the table: room", i);
            js8_reply_sent(&r, c, t + (uint32_t)i * 1000u);
        }
        const uint32_t full = t + JS8_REPLIED_N * 1000u;
        CHECK(!js8_reply_ok(&r, "W1AW", full) && !js8_reply_ok(&r, "W1AW", t + 299999u), "full: a new station refused");
        js8_reply_sent(&r, "W1AW", full);
        for (int i = 0; i < JS8_REPLIED_N; i++) { snprintf(c, sizeof c, "K%dA%c", i % 10, 'A' + i); CHECK(!js8_reply_ok(&r, c, full), "full: %s still remembered", c); }
        CHECK(js8_reply_ok(&r, "W1AW", t + 300000u), "the first one's 5 minutes over: room again");
    }
}

/* aram-407-fw: one station however it signs: the limit goes by the base call */
static void test_reply_base(void)
{
    static const char *const same[][5] = { { "K1ABC", "K1ABC/P", "VE3/K1ABC", "K1ABC/7", "VE3/K1ABC/QRP" }, { "W1A", "W1A/P", "VE3/W1A", "W1A/VE3", "W1A/MM" },
                                           { "2E0AAA", "2E0AAA/M", "F/2E0AAA", "2E0AAA/P", "EA8/2E0AAA" } };
    static const char *const other[] = { "K1ABD", "K1ABD/P", "VE3/K1ABD", "K1AB", "VE3", "W1AW", "<....>", "<K1ABC/P>", "/P", "", "K1ABC.", "ABC/P" };
    struct js8_replied r;
    for (unsigned g = 0; g < 3; g++)
        for (unsigned a = 0; a < 5; a++) {
            memset(&r, 0, sizeof r);
            js8_reply_sent(&r, same[g][a], 1000);
            for (unsigned b = 0; b < 5; b++)
                CHECK(!js8_reply_ok(&r, same[g][b], 2000) && js8_reply_ok(&r, same[(g + 1) % 3][b], 2000), "%s answered: %s waits", same[g][a], same[g][b]);
            for (unsigned b = 0; b < sizeof other / sizeof other[0]; b++)
                CHECK(js8_reply_ok(&r, other[b], 2000), "%s answered: %s is another station", same[g][a], other[b]);
        }
    /* no base call to be read: the whole string, so each is itself */
    memset(&r, 0, sizeof r);
    js8_reply_sent(&r, "<....>", 1000);
    js8_reply_sent(&r, "ABC/P", 1000);
    CHECK(!js8_reply_ok(&r, "<....>", 2000) && !js8_reply_ok(&r, "ABC/P", 2000) && js8_reply_ok(&r, "ABD/P", 2000) && js8_reply_ok(&r, "ABC", 2000), "no base call: the string as it is");
}

static void table(void)
{
    printf("| SNR dB |");
    for (int s = 0; s < JS8_NSUB; s++) printf(" %s |", js8_sub(s)->name);
    printf("\n|---|---|---|---|---|---|\n");
    int falses = 0;
    for (int snr = -28; snr <= -8; snr += 2) {
        printf("| %d |", snr);
        for (int s = 0; s < JS8_NSUB; s++) {
            int got = 0, bad, ns = 0; int8_t es = 0;
            int errsum = 0;
            for (int k = 0; k < 10; k++) { es = 0; ns = 0; got += run_slot((enum js8_sub)s, 4, (float)snr, &bad, &es, &ns); falses += bad; errsum += es; }
            printf(" %d/40 |", got);
            (void)errsum;
        }
        printf("\n");
        fflush(stdout);
    }
    printf("false decodes: %d\n", falses);
}

/* the sliced decode gives what the whole one gives; the longest slices, timed on the host */
static void test_sliced(void)
{
    for (int s = JS8_NORMAL; s <= JS8_SLOW; s++) {
        int bad1, bad2;
        const __typeof__(rs) seed = rs;
        const int whole = run_slot((enum js8_sub)s, 4, -10.0f, &bad1, NULL, NULL);
        rs = seed;
        for (int p = 0; p <= 1; p++) {             /* a candidate's LDPC in one slice, then 8 passes a slice (the radio's) */
            rs = seed;
            sl_rows = 4; sl_cand = 1; sl_ldpc = p ? 8 : 0; sl_n = 0; sl_search_ms = sl_cand_ms = 0;
            const int sliced = run_slot((enum js8_sub)s, 4, -10.0f, &bad2, NULL, NULL);
            sl_rows = 0;
            CHECK(whole == sliced && bad1 == bad2 && whole >= 3, "%s sliced (%u passes) %d/%d, whole %d/%d", js8_sub(s)->name, sl_ldpc, sliced, bad2, whole, bad1);
            printf("js8 sliced %s, %u LDPC passes a slice: %d decodes in %d slices; longest host slice: search (4 rows) %.2f ms, a candidate %.2f ms\n",
                   js8_sub(s)->name, sl_ldpc, sliced, sl_n, sl_search_ms, sl_cand_ms);
        }
    }
}

/* where the decode's time goes (test_js8 --timing): the radio's slicing (4 search rows, 1 candidate, 8 LDPC passes a
 * slice) on a slot of noise and on slots with frames, slices and host time; on the radio one slice runs a main-loop pass */
static void timing(void)
{
    for (int s = JS8_NORMAL; s <= JS8_SLOW; s++)
        for (int k = 0; k < 4; k++) {
            const int nsig = k == 0 ? 0 : k == 1 ? 1 : 4;
            const float snr = k == 3 ? -20.0f : -10.0f;
            int bad;
            sl_rows = 4; sl_cand = 1; sl_ldpc = 8; sl_n = 0; sl_search_ms = sl_cand_ms = sl_total_ms = 0;
            const int got = run_slot((enum js8_sub)s, nsig, snr, &bad, NULL, NULL);
            sl_rows = 0;
            printf("js8 timing %s, %d frames at %.0f dB: %d decoded, %u candidates, %d slices, host %.2f ms (longest search %.2f, candidate %.2f)\n",
                   js8_sub(s)->name, nsig, snr, got, sl_cands, sl_n, sl_total_ms, sl_search_ms, sl_cand_ms);
        }
}

/* the frames of tx found in slot_buf decoded alone, as slot `slot`, on an engine and arena of its own */
static int alone(enum js8_sub s, int64_t slot, char tx[][13], int *nsl)
{
    static uint8_t mem2[256 * 1024] __attribute__((aligned(8)));
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u;
    struct arena a;
    arena_init(&a, mem2, sizeof mem2);
    struct js8_cfg c;
    js8_cfg_default(&c, s);
    c.ldpc_slice = 8;   /* the radio's slicing (test_sliced: what the whole decode gives) */
    struct js8 *e = js8_open(&a, &c, NULL);
    if (!e) return -1;
    int ev = 0, got = 0;
    for (uint32_t i = 0; i < N; i += 1200) {
        const int64_t t = slot * (int64_t)si->period_ms + i / 12;
        js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
        ev |= js8_poll(e, t, NULL);
    }
    if (ev & JS8_EV_DECODE) {
        int n, r, k = 0;
        while ((r = js8_decode_step(e, 4, 1)) == JS8_DECODE_MORE) k++;
        if (nsl) *nsl = k + 1;   /* its slices, as the radio runs them */
        const struct js8_rx *l = js8_list(e, &n);
        for (int j = 0; j < n; j++) for (int m = 0; m < 4; m++) if (!strcmp(l[j].text, tx[m])) got++;
    }
    js8_close(e);
    return got;
}

/* Slots 10-13 back to back, 4 frames each, every decode ending a set time into the next slot (on the radio the
 * decode runs past the slot's end, sliced). Ending before period/12, the next slot's rows wait aside and it decodes
 * whole; before period/10 (the late rule), with its first rows zeroed, before the frames start; later, it is lost and
 * counted. Each slot decoded must give what it gives alone. Before the fix every second slot was dropped (decode-check-2: 20 of 40 slots on the air). */
static void test_back_to_back(void)
{
    for (int s = JS8_NORMAL; s <= JS8_SLOW; s++) {
        const struct js8_sub_info *si = js8_sub((enum js8_sub)s);
        const uint32_t N = si->period_ms * 12u, P = si->period_ms;
        const uint32_t lag[3] = { P / 20, P / 11, P / 8 };   /* ms into the next slot the decode ends */
        for (int k = 0; k < 3; k++) {
            struct arena a;
            arena_init(&a, mem, sizeof mem);
            struct js8_cfg c;
            js8_cfg_default(&c, (enum js8_sub)s);
            enum arena_rc rc;
            struct js8 *e = js8_open(&a, &c, &rc);
            CHECK(e != NULL, "back to back %s: open %d", si->name, rc);
            if (!e) return;
            static char tx[4][6][13];
            int got[4] = { 0 }, solo[4] = { 0 }, bad = 0, wrong_slot = 0;
            bool wait = false;
            int64_t due = 0;
            for (int sl = 0; sl < 5; sl++) {                 /* slots 10-13 with frames, 14 noise for 13's decode */
                if (sl < 4) { make_slot((enum js8_sub)s, 4, -10.0f, tx[sl]); solo[sl] = alone((enum js8_sub)s, 10 + sl, tx[sl], NULL); } else for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
                for (uint32_t i = 0; i < N; i += 1200) {
                    const int64_t t = (10 + sl) * (int64_t)P + i / 12;
                    if (wait && t >= due) {
                        wait = false;
                        int n = js8_decode(e);
                        const struct js8_rx *l = js8_list(e, &n);
                        for (int j = 0; j < n; j++) {
                            const int64_t q = l[j].slot - 10;
                            int hit = 0;
                            if (q < 0 || q > 3) { wrong_slot++; continue; }
                            for (int m = 0; m < 4; m++) if (!strcmp(l[j].text, tx[q][m])) hit = 1;
                            if (hit) got[q]++; else bad++;
                        }
                    }
                    js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
                    if (js8_poll(e, t, NULL) & JS8_EV_DECODE) { wait = true; due = (js8_slot_of((enum js8_sub)s, t) + 1) * (int64_t)P + lag[k]; }
                }
            }
            struct js8_stats st;
            js8_stats(e, &st);
            if (st.arena_used > high[s]) high[s] = st.arena_used;
            if (k < 2)
                CHECK(got[0] == solo[0] && got[1] == solo[1] && got[2] == solo[2] && got[3] == solo[3] && st.dropped_slots == 0 && st.late_slots == 0,
                      "back to back %s, decode %u ms into the next slot: decodes %d/%d/%d/%d (alone %d/%d/%d/%d), dropped %u, late %u",
                      si->name, lag[k], got[0], got[1], got[2], got[3], solo[0], solo[1], solo[2], solo[3], st.dropped_slots, st.late_slots);
            else
                CHECK(got[0] == solo[0] && got[1] == 0 && got[2] == solo[2] && got[3] == 0 && st.dropped_slots == 2,
                      "back to back %s, decode %u ms in (past the late rule): decodes %d/%d/%d/%d, dropped %u",
                      si->name, lag[k], got[0], got[1], got[2], got[3], st.dropped_slots);
            CHECK(solo[0] + solo[1] + solo[2] + solo[3] >= 12, "back to back %s: %d/%d/%d/%d frames alone", si->name, solo[0], solo[1], solo[2], solo[3]);
            CHECK(bad == 0 && wrong_slot == 0, "back to back %s: %d wrong, %d in a wrong slot", si->name, bad, wrong_slot);
            printf("js8 back to back %s, decode %u ms into the next slot: decodes %d/%d/%d/%d (alone %d/%d/%d/%d), dropped %u\n",
                   si->name, lag[k], got[0], got[1], got[2], got[3], solo[0], solo[1], solo[2], solo[3], st.dropped_slots);
            js8_close(e);
        }
    }
}

/* The radio's drops (js8-slots-2): a slot with frames whose decode, one slice a main-loop pass, ended 1.6-1.8 s into
 * the next slot (0.83-1.00 s by its list's arrival; the late rule's 1.5 s sat between +0.78 and +0.83 there), and the
 * next slot was dropped. Slots 10-13 with 4 frames each, each decode sliced as on the radio (4 rows, 1 candidate,
 * 8 LDPC passes) at a fixed number of slices a 100 ms block, set so that its whole decode would end lag into the next
 * slot (Normal 1.6, 1.7, 1.8 s; the same share of the period in the others). Every slot is kept (dropped 0) and gives
 * what it gives alone. Before js8-slots-3: dropped 2 each (test_js8 --slow). */
static void test_slow_decode(void)
{
    for (int s = JS8_NORMAL; s <= JS8_SLOW; s++) {
        const struct js8_sub_info *si = js8_sub((enum js8_sub)s);
        const uint32_t N = si->period_ms * 12u, P = si->period_ms;
        const uint32_t lag[3] = { P * 107u / 1000u, P * 113u / 1000u, P * 120u / 1000u };
        for (int k = 0; k < 3; k++) {
            struct arena a;
            arena_init(&a, mem, sizeof mem);
            struct js8_cfg c;
            js8_cfg_default(&c, (enum js8_sub)s);
            c.ldpc_slice = 8;
            struct js8 *e = js8_open(&a, &c, NULL);
            CHECK(e != NULL, "slow decode %s: open", si->name);
            if (!e) return;
            static char tx[4][6][13];
            int got[4] = { 0 }, solo[4] = { 0 }, nsl[4] = { 0 }, bad = 0, wrong_slot = 0, rate = 0;
            bool on = false;
            for (int sl = 0; sl < 5; sl++) {                 /* slots 10-13 with frames, 14 noise for 13's decode */
                if (sl < 4) { make_slot((enum js8_sub)s, 4, -10.0f, tx[sl]); solo[sl] = alone((enum js8_sub)s, 10 + sl, tx[sl], &nsl[sl]); }
                else for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
                for (uint32_t i = 0; i < N; i += 1200) {
                    const int64_t t = (10 + sl) * (int64_t)P + i / 12;
                    for (int j = 0; on && j < rate; j++) {
                        const int r = js8_decode_step(e, 4, 1);
                        if (r == JS8_DECODE_MORE) continue;
                        on = false;
                        int n;
                        const struct js8_rx *l = js8_list(e, &n);
                        for (int x = 0; x < n; x++) {
                            const int64_t q = l[x].slot - 10;
                            int hit = 0;
                            if (q < 0 || q > 3) { wrong_slot++; continue; }
                            for (int m = 0; m < 4; m++) if (!strcmp(l[x].text, tx[q][m])) hit = 1;
                            if (hit) got[q]++; else bad++;
                        }
                    }
                    js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
                    if (js8_poll(e, t, NULL) & JS8_EV_DECODE) {
                        const int64_t q = js8_slot_of((enum js8_sub)s, t) - 10;
                        on = true;
                        rate = q >= 0 && q < 4 ? (int)((nsl[q] * 100u + lag[k] - 1u) / lag[k]) : 1000000;
                    }
                }
            }
            struct js8_stats st;
            js8_stats(e, &st);
            CHECK(got[0] == solo[0] && got[1] == solo[1] && got[2] == solo[2] && got[3] == solo[3] && st.dropped_slots == 0,
                  "slow decode %s, %u ms into the next slot: decodes %d/%d/%d/%d (alone %d/%d/%d/%d), dropped %u",
                  si->name, lag[k], got[0], got[1], got[2], got[3], solo[0], solo[1], solo[2], solo[3], st.dropped_slots);
            CHECK(bad == 0 && wrong_slot == 0, "slow decode %s: %d wrong, %d in a wrong slot", si->name, bad, wrong_slot);
            printf("js8 slow decode %s, %u ms into the next slot (slices %d/%d/%d/%d): decodes %d/%d/%d/%d (alone %d/%d/%d/%d), dropped %u\n",
                   si->name, lag[k], nsl[0], nsl[1], nsl[2], nsl[3], got[0], got[1], got[2], got[3], solo[0], solo[1], solo[2], solo[3], st.dropped_slots);
            js8_close(e);
        }
    }
}

/* Frames halfway between the spectrogram's rows and bins (half a symbol by half a tone; Slow a whole tone), the worst
 * place: found as well as JS8Call finds them (tools/js8/rx_truth.py). And frames among steady carriers, which score as
 * Costas arrays do but are none: they must not fill the candidate list. */
static int between_grid(enum js8_sub s, float snr, int slots, int carriers)
{
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u;
    const float tone = 12000.0f / si->nsps, binw = tone / si->fos;
    const float amp = sqrtf(2.0f * powf(10.0f, snr / 10.0f) * 2500.0f / 6000.0f);
    int got = 0;
    for (int k = 0; k < slots; k++) {
        char t[4][13];
        for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
        for (int c = 0; c < carriers; c++) {
            const float w = 6.28318531f * (500.0f + 600.0f * (float)(c % 4) + 450.0f * (float)(c / 4) / (float)(carriers / 4)) / 12000.0f;   /* between the frames */
            float ph = 0.0f;
            for (uint32_t i = 0; i < N; i++) { slot_buf[i] += sinf(ph); ph += w; if (ph > 6.28318531f) ph -= 6.28318531f; }
        }
        for (int q = 0; q < 4; q++) {
            rtext(t[q]);
            struct js8_tx x;
            /* a row starts every nsps / 2 samples; tone 0 a quarter of a symbol after one, half a bin above a bin */
            const uint32_t at = (si->start_ms * 12u / (si->nsps / 2u)) * (si->nsps / 2u) + si->nsps / 4u;
            const float hz = (floorf((400.0f + 600.0f * (float)q) / binw) + 0.5f) * binw;
            js8_tx_prepare(&x, s, t[q], 0, hz, 12000, 0);
            static float b[4096];
            uint32_t o = at, n;
            while ((n = js8_tx_fill(&x, b, 4096)) > 0) { for (uint32_t i = 0; i < n && o + i < N; i++) slot_buf[o + i] += amp * b[i]; o += n; }
        }
        struct arena a;
        arena_init(&a, mem, sizeof mem);
        struct js8_cfg c;
        js8_cfg_default(&c, s);
        enum arena_rc rc;
        struct js8 *e = js8_open(&a, &c, &rc);
        const int64_t t0 = 10 * (int64_t)si->period_ms;
        for (uint32_t i = 0; i < N; i += 1200) js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t0 + i / 12);
        int n = 0;
        js8_decode(e);
        const struct js8_rx *l = js8_list(e, &n);
        for (int i = 0; i < n; i++) for (int q = 0; q < 4; q++) got += !strcmp(l[i].text, t[q]);
        js8_close(e);
    }
    return got;
}

static void test_between_grid(void)
{
    const uint64_t keep = rs;       /* the tests after this one keep their noise */
    static const struct { enum js8_sub s; float snr; int slots, carriers, least; } c[] = {
        { JS8_NORMAL, -18.0f, 10, 0, 34 }, { JS8_FAST, -16.0f, 10, 0, 34 }, { JS8_TURBO, -13.0f, 10, 0, 34 },
        { JS8_SLOW, -20.0f, 5, 0, 17 }, { JS8_NORMAL, -14.0f, 5, 40, 17 },
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        const int got = between_grid(c[i].s, c[i].snr, c[i].slots, c[i].carriers);
        printf("js8 between the grid %s %.0f dB, %d carriers: %d of %d\n", js8_sub(c[i].s)->name, (double)c[i].snr, c[i].carriers, got, 4 * c[i].slots);
        CHECK(got >= c[i].least, "between the grid %s: %d", js8_sub(c[i].s)->name, got);
    }
    rs = keep;
}

/* The radio's main loop around the engine and its ring (fx_ring.c), as pmr171_ft8_glue.c runs them: the audio interrupt
 * pushes blocks of 8 samples stamped with the 1 ms tick, a pass takes 2 to 6 ms and 10 ms more with a decode slice.
 * n slots with one frame each at -10 dB; then what went wrong in them. Times are ms from the first slot's start. */
struct loop_ev {
    int    step_ms;                 /* the UTC offset's step at step_at (a day: midnight) */
    double step_at, tx_at, tx_ms;   /* TX: nothing pushed, js8_cut every pass */
    double stall_at, stall_ms;      /* one pass that takes this long: the ring fills up and drops the rest */
};
struct loop_out { int heard, wrong; uint8_t in[32]; struct js8_stats st; };

static void radio_loop(enum js8_sub s, int n, const struct loop_ev *ev, struct loop_out *o)
{
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u, P = si->period_ms;
    const int64_t first = 86400000 / P - 4;            /* slot 4 is the new day's first */
    static struct fx_ring R;
    struct fx_level L = { 0 };
    static char tx[32][13];
    struct arena a;
    struct js8_cfg c;
    memset(o, 0, sizeof *o);
    fx_ring_init(&R, 12000);
    arena_init(&a, mem, sizeof mem);
    js8_cfg_default(&c, s);
    c.ldpc_slice = 8;
    struct js8 *e = js8_open(&a, &c, NULL);
    CHECK(e != NULL, "loop %s: open", si->name);
    if (!e) return;
    const uint32_t tick0 = 5000;
    int64_t off = first * (int64_t)P - tick0;
    double t = 0.0;
    uint64_t blk = 0;
    int cur = -1;
    bool busy = false, stepped = false, stalled = false;
    while (t < (double)n * P + P / 2.0) {
        const bool keyed = ev->tx_ms > 0.0 && t >= ev->tx_at && t < ev->tx_at + ev->tx_ms;
        for (; (double)(blk + 1) * 8 / 12.0 <= t; blk++) {
            const uint64_t at = blk * 8;
            const int k = (int)(at / N);
            if (k != cur) { cur = k; if (k < n) make_slot(s, 1, -10.0f, &tx[k]); else for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss(); }
            if (!keyed) fx_ring_push(&R, slot_buf + at % N, 8, tick0 + (uint32_t)(0.4 + (double)(blk + 1) * 8 / 12.0));
        }
        const int64_t now = tick0 + (int64_t)(0.4 + t);
        if (ev->step_ms && !stepped && t >= ev->step_at) { stepped = true; off += ev->step_ms; }
        static float b[256];
        uint32_t g;
        int64_t tb;
        while ((g = fx_ring_pop(&R, b, 256, &tb)) > 0) { fx_level_apply(&L, b, g, 12000); js8_feed(e, b, g, tb); }
        js8_set_offset(e, off);
        if (keyed) js8_cut(e, now);
        else if (js8_poll(e, now, NULL) & JS8_EV_DECODE) busy = true;
        double d = 2.0 + 4.0 * rnd() / 4294967296.0;
        if (busy && !keyed) {
            d += 10.0;
            const int r = js8_decode_step(e, 4, 1);
            if (r != JS8_DECODE_MORE) {
                busy = false;
                int m;
                const struct js8_rx *l = js8_list(e, &m);
                for (int i = 0; r >= 0 && i < m; i++) {
                    int hit = 0;
                    for (int k = 0; k < n; k++) if (!strcmp(l[i].text, tx[k])) { hit = 1; if (!o->in[k]) o->heard++; o->in[k] = 1; }
                    o->wrong += !hit;
                }
            }
        }
        if (ev->stall_ms > 0.0 && !stalled && t >= ev->stall_at) { stalled = true; d = ev->stall_ms; }
        t += d;
    }
    js8_stats(e, &o->st);
    js8_close(e);
}

/* Every slot is decoded with the radio's own timing: a slot that starts a millisecond into its first block still fills
 * (before: 4 Fast and Turbo slots in 10 lost, and counted nowhere). A clock step, midnight on the RTC and a few lost
 * blocks lose none; what is lost (TX, a long stall, a new clock) is counted. */
static void test_radio_loop(void)
{
    const uint64_t keep = rs;       /* the tests after this one keep their noise */
    static const struct { enum js8_sub s; int n; struct loop_ev ev; uint32_t lost; const char *what; } c[] = {
        { JS8_NORMAL, 12, { 0 }, 0, "steady" },
        { JS8_FAST, 20, { 0 }, 0, "steady" },
        { JS8_TURBO, 30, { 0 }, 0, "steady" },
        { JS8_SLOW, 6, { 0 }, 0, "steady" },
        { JS8_NORMAL, 4, { .step_ms = 50, .step_at = 22000 }, 0, "the clock 50 ms on" },
        { JS8_NORMAL, 4, { .step_ms = 300, .step_at = 22000 }, 0, "the clock 300 ms on" },
        { JS8_NORMAL, 4, { .step_ms = -300, .step_at = 22000 }, 0, "the clock 300 ms back" },
        { JS8_FAST, 5, { .step_ms = 300, .step_at = 14000 }, 0, "the clock 300 ms on" },
        { JS8_NORMAL, 9, { .step_ms = -86400000, .step_at = 97000 }, 0, "midnight, the offset 37 s late" },
        { JS8_SLOW, 7, { .step_ms = -86400000, .step_at = 160000 }, 0, "midnight, the offset 40 s late" },
        { JS8_NORMAL, 4, { .stall_at = 22000, .stall_ms = 900 }, 0, "a pass of 0.9 s" },
        { JS8_NORMAL, 4, { .stall_at = 22000, .stall_ms = 5000 }, 1, "a pass of 5 s" },
        { JS8_NORMAL, 6, { .tx_at = 20000, .tx_ms = 25500 }, 3, "TX from slot 1 into slot 3" },
        { JS8_NORMAL, 5, { .step_ms = 7000, .step_at = 22000 }, 1, "a new clock, 7 s on" },
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        struct loop_out o;
        radio_loop(c[i].s, c[i].n, &c[i].ev, &o);
        const int least = c[i].ev.step_ms == 7000 ? 1 : c[i].n - (int)c[i].lost;   /* the frames keep the old clock's time */
        printf("js8 radio loop %s, %s: %d of %d heard, slots %u, decoded %u, lost %u (late %u, dropped %u, cut %u, short %u, missed %u), hurried %u\n",
               js8_sub(c[i].s)->name, c[i].what, o.heard, c[i].n, o.st.slots, o.st.decoded_slots, o.st.lost_slots, o.st.late_slots,
               o.st.dropped_slots, o.st.cut_slots, o.st.short_slots, o.st.missed_slots, o.st.hurried_slots);
        CHECK(o.wrong == 0, "radio loop %s, %s: %d wrong", js8_sub(c[i].s)->name, c[i].what, o.wrong);
        CHECK(o.heard >= least, "radio loop %s, %s: %d of %d heard", js8_sub(c[i].s)->name, c[i].what, o.heard, c[i].n);
        CHECK(o.st.lost_slots == c[i].lost, "radio loop %s, %s: %u lost, not %u", js8_sub(c[i].s)->name, c[i].what, o.st.lost_slots, c[i].lost);
        CHECK(o.st.lost_slots == o.st.late_slots + o.st.dropped_slots + o.st.cut_slots + o.st.short_slots + o.st.missed_slots,
              "radio loop %s, %s: a lost slot without its cause", js8_sub(c[i].s)->name, c[i].what);
    }
    rs = keep;
}

/* 100 ms of TX mid-slot: with js8_cut the slot is dropped at once and counted; without, its rows are silent there and it
 * decodes (before fix-370 it was lost, uncounted); the next slot decodes either way */
static void test_cut(void)
{
    const struct js8_sub_info *si = js8_sub(JS8_NORMAL);
    const uint32_t N = si->period_ms * 12u, P = si->period_ms;
    for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
    for (int cut = 0; cut <= 1; cut++) {
        struct arena a;
        arena_init(&a, mem, sizeof mem);
        struct js8_cfg c;
        js8_cfg_default(&c, JS8_NORMAL);
        enum arena_rc rc;
        struct js8 *e = js8_open(&a, &c, &rc);
        CHECK(e != NULL, "cut: open");
        if (!e) return;
        const int64_t t0 = 10 * (int64_t)P;
        int ev = 0;
        bool hole = false;
        for (int sl = 0; sl < 2; sl++)               /* slot 10: TX for 100 ms a third in; slot 11 whole */
            for (uint32_t i = 0; i < N; i += 1200) {
                const int64_t t = t0 + sl * (int64_t)P + i / 12;
                if (sl == 0 && i >= N / 3 && i < N / 3 + 1200) { if (cut) js8_cut(e, t); continue; }   /* the glue feeds nothing in TX */
                js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
                const int v = js8_poll(e, t, NULL);
                if (sl == 0 && (v & JS8_EV_DECODE)) hole = js8_decode(e) >= 0; else ev |= v;
            }
        ev |= js8_poll(e, t0 + 2 * (int64_t)P, NULL);
        struct js8_stats st;
        js8_stats(e, &st);
        CHECK(hole == !cut, "cut %d: slot 10 %s", cut, hole ? "decoded" : "not decoded");
        CHECK((ev & JS8_EV_DECODE) && st.cut_slots == (uint32_t)cut && st.dropped_slots == 0,
              "cut %d: ev %d, cut %u, dropped %u", cut, ev, st.cut_slots, st.dropped_slots);
        if (cut) {                                   /* a cut ahead of the samples: slot 12 starts dropped, slot 13 fills */
            CHECK(js8_decode(e) >= 0, "cut: slot 11 decodes");
            js8_cut(e, t0 + 2 * (int64_t)P + 100);
            int ev13 = 0;
            for (int sl = 2; sl < 4; sl++)
                for (uint32_t i = 0; i < N; i += 1200) {
                    const int64_t t = t0 + sl * (int64_t)P + i / 12;
                    js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
                    ev = js8_poll(e, t, NULL);
                    if (sl == 2) CHECK(!(ev & JS8_EV_DECODE), "cut: slot 12 not decoded"); else ev13 |= ev;
                }
            js8_stats(e, &st);
            CHECK(((ev13 | js8_poll(e, t0 + 4 * (int64_t)P, NULL)) & JS8_EV_DECODE) && st.cut_slots == 2, "cut ahead: cut %u", st.cut_slots);
        }
        js8_close(e);
    }
}

/* a TX in the day's last slot, then midnight: the UTC offset drops by a day, the slots start again at 0, and they
 * decode (before the fix every slot up to the cut one was dropped, for most of a day) */
static void test_cut_midnight(void)
{
    const struct js8_sub_info *si = js8_sub(JS8_NORMAL);
    const uint32_t N = si->period_ms * 12u, P = si->period_ms;
    const int64_t day = 86400000, t0 = day - P;
    for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
    struct arena a;
    arena_init(&a, mem, sizeof mem);
    struct js8_cfg c;
    js8_cfg_default(&c, JS8_NORMAL);
    enum arena_rc rc;
    struct js8 *e = js8_open(&a, &c, &rc);
    CHECK(e != NULL, "midnight: open");
    if (!e) return;
    int ev[2] = { 0, 0 };
    for (int sl = 0; sl < 2; sl++) {                 /* the last slot with a TX in it, then slot 0 of the new day */
        if (sl == 1) js8_set_offset(e, -day);        /* the RTC's time of day wrapped; the local count goes on */
        for (uint32_t i = 0; i < N; i += 1200) {
            const int64_t t = t0 + sl * (int64_t)P + i / 12;
            if (sl == 0 && i >= N / 3 && i < N / 3 + 1200) { js8_cut(e, t); continue; }
            js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, t);
            ev[sl] |= js8_poll(e, t, NULL);
        }
    }
    ev[1] |= js8_poll(e, t0 + 2 * (int64_t)P, NULL);
    struct js8_stats st;
    js8_stats(e, &st);
    CHECK(!(ev[0] & JS8_EV_DECODE) && (ev[1] & JS8_EV_DECODE) && st.cut_slots == 1,
          "midnight: ev %d then %d, cut %u", ev[0], ev[1], st.cut_slots);
    js8_close(e);
}

/* the first word of a line is a directed frame's "to" only when JS8Call would make it one: packDirectedMessage in
 * varicode.cpp takes it only when Varicode::isValidCallsign() does (a base call, a compound call or a group) and a
 * command follows. The corpus pin is what test/js8_directed.py prints, JS8Call's own patterns run in Python. */
static const int js8_corpus_directed[] = { 14, 150, 151, 152, 241, 242 };

static void test_first_word(void)
{
    static const struct { const char *text, *to, *rest; } dir[] = {
        { "VE1ABC HELLO THERE", "VE1ABC", "HELLO THERE" },
        { "VE1/KN4CRD HELLO", "VE1/KN4CRD", "HELLO" },          /* compound, prefix form */
        { "KN4CRD/MM HELLO", "KN4CRD/MM", "HELLO" },            /* compound, suffix form */
        { "KN4CRD/P HELLO", "KN4CRD/P", "HELLO" },              /* portable */
        { "@ALLCALL HELLO", "@ALLCALL", "HELLO" },
        { "@HAMS HELLO", "@HAMS", "HELLO" },                    /* a group JS8Call has no number for */
        { "MP3 FILES", "MP3", "FILES" },                        /* a word JS8Call reads as a call: it sends it so too */
        { "AND/OR THIS", "AND/OR", "THIS" },                    /* the same: a slash makes it a compound call */
    };
    static const char *text[] = {
        "GOOD MORNING DAVE",
        "K9 UNIT HERE",              /* looks like a call, but two characters: JS8Call's base pattern rejects it */
        "599 HERE",
        "G4XYZ, YOUR SIGNAL",        /* a call with no command after it */
        "@VERYLONGGROUP HELLO",      /* longer than any call or group */
        "@@AB HELLO",
    };
    struct js8_air fr[16]; struct js8_msg m; int done;
    for (size_t i = 0; i < sizeof dir / sizeof dir[0]; i++) {
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", dir[i].text, fr, 16);
        if (n > 0) join_all(fr, n, -1, &m, &done);
        CHECK(n > 0 && done == 1 && !strcmp(m.to, dir[i].to) && !strcmp(m.text, dir[i].rest), "'%s': directed to '%s' text '%s'", dir[i].text, n > 0 ? m.to : "", n > 0 ? m.text : "");
    }
    for (size_t i = 0; i < sizeof text / sizeof text[0]; i++) {
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", text[i], fr, 16);
        struct js8_frame f;
        bool data = n > 0 && !js8_frame_unpack(&fr[0], &f) && f.kind != JS8_K_DIRECTED;
        if (n > 0) join_all(fr, n, -1, &m, &done);
        CHECK(data && done == 1 && !m.to[0] && !strcmp(m.text, text[i]), "'%s': free text, got to '%s' text '%s'", text[i], n > 0 ? m.to : "", n > 0 ? m.text : "");
    }
    /* JS8Call's AUTO_REMOVE_MYCALL: my call and a space or colon come off the front of every line, then the spaces */
    static const char *const mine[][2] = { { "K1ABC HERE", "HERE" }, { "K1ABC:  GOOD MORNING", "GOOD MORNING" }, { "K1ABC VE1ABC SNR?", "VE1ABC SNR?" } };
    for (size_t i = 0; i < sizeof mine / sizeof mine[0]; i++) {
        struct js8_air g[16];
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", mine[i][0], fr, 16), w = js8_build(JS8_NORMAL, "K1ABC", "FN20", mine[i][1], g, 16);
        bool same = n > 0 && n == w;
        for (int k = 0; same && k < n; k++) same = !strcmp(fr[k].text, g[k].text) && fr[k].i3 == g[k].i3;
        CHECK(same, "'%s' goes as '%s' (%d frames, %d)", mine[i][0], mine[i][1], n, w);
    }
    {   /* only my call: a longer word that starts with it stays */
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", "K1ABCD, HERE", fr, 16);
        if (n > 0) join_all(fr, n, -1, &m, &done);
        CHECK(n > 0 && done == 1 && !strcmp(m.text, "K1ABCD, HERE"), "'K1ABCD, HERE' kept: '%s'", n > 0 ? m.text : "");
    }
    FILE *c = fopen("test/data/js8_corpus.txt", "r");
    CHECK(c != NULL, "no corpus (run from the firmware folder)");
    if (!c) return;
    char line[400];
    int ln = 0, ndir = 0, wrong = 0;
    while (fgets(line, sizeof line, c)) {
        line[strcspn(line, "\r\n")] = 0;
        ln++;
        bool want = false;
        for (size_t k = 0; k < sizeof js8_corpus_directed / sizeof js8_corpus_directed[0]; k++) want |= js8_corpus_directed[k] == ln;
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", line, fr, 16);
        struct js8_frame f;
        /* directed: a directed frame first, or JS8Call's compound pair (my compound frame, then a compound directed) */
        bool got = n > 0 && !js8_frame_unpack(&fr[0], &f) && (f.kind == JS8_K_DIRECTED ||
                   (f.kind == JS8_K_COMPOUND && n > 1 && !js8_frame_unpack(&fr[1], &f) && f.kind == JS8_K_COMPOUND_DIRECTED));
        ndir += got;
        if (n <= 0 || got != want) { if (wrong++ < 5) printf("corpus line %d: %s, JS8Call %s\n", ln, n <= 0 ? "not built" : got ? "directed" : "free text", want ? "directed" : "free text"); }
    }
    fclose(c);
    CHECK(ln == 332 && wrong == 0, "corpus: %d lines, %d directed (JS8Call 6), %d built otherwise than JS8Call would", ln, ndir, wrong);
}

/* heartbeats: test/js8_hb_ref.sh built JS8Call's own Varicode::buildMessageFrames and DecodedText on the host
 * and wrote what they give for each line ("text<TAB>frame/bits...<TAB>|<TAB>message() of each frame") */
struct ref { char text[400]; int n; struct js8_air a[16]; char shown[16][80]; };
static bool ref_read(FILE *c, struct ref *r)
{
    char line[1200], *fld[40];
    if (!fgets(line, sizeof line, c)) return false;
    line[strcspn(line, "\r\n")] = 0;
    int nf = 0;
    for (char *p = line; nf < 40; ) { fld[nf++] = p; char *t = strchr(p, '\t'); if (!t) break; *t = 0; p = t + 1; }
    int k = 1;   /* the text may hold a tab: it runs to the first frame */
    while (k < nf && !(strlen(fld[k]) >= 14 && fld[k][12] == '/')) k++;
    r->text[0] = 0;
    for (int i = 0; i < k; i++) snprintf(r->text + strlen(r->text), sizeof r->text - strlen(r->text), "%s%s", i ? "\t" : "", fld[i]);
    r->n = 0;
    for (; k < nf && strcmp(fld[k], "|") && r->n < 16; k++, r->n++) {
        memcpy(r->a[r->n].text, fld[k], 12); r->a[r->n].text[12] = 0; r->a[r->n].i3 = (uint8_t)atoi(fld[k] + 13);
    }
    for (int i = 0; i < r->n; i++) {
        snprintf(r->shown[i], sizeof r->shown[i], "%s", k + 1 + i < nf ? fld[k + 1 + i] : "");
        size_t L = strlen(r->shown[i]);
        while (L && r->shown[i][L - 1] == ' ') r->shown[i][--L] = 0;   /* JS8Call ends a heartbeat with spaces */
    }
    return true;
}
static bool is_hb(const struct js8_air *a) { struct js8_frame f; return !js8_frame_unpack(a, &f) && f.kind == JS8_K_HEARTBEAT; }
static bool same_frames(const struct js8_air *a, int n, const struct ref *r)
{
    if (n != r->n) return false;
    for (int i = 0; i < n; i++) if (strcmp(a[i].text, r->a[i].text) || a[i].i3 != r->a[i].i3) return false;
    return true;
}

static void test_heartbeat(void)
{
    struct js8_air fr[16];
    struct ref r;
    FILE *c = fopen("test/data/js8_hb_ref.txt", "r");
    CHECK(c != NULL, "no heartbeat table (run from the firmware folder)");
    if (!c) return;
    int nl = 0, nhb = 0, nshown = 0;
    while (ref_read(c, &r)) {
        nl++;
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", r.text, fr, 16);
        if (r.n > 0 && is_hb(&r.a[0])) {
            nhb++;
            CHECK(same_frames(fr, n, &r), "'%s': %d frames, first %s/%d; JS8Call %d, first %s/%d", r.text, n, n > 0 ? fr[0].text : "", n > 0 ? fr[0].i3 : 0, r.n, r.a[0].text, r.a[0].i3);
        } else
            CHECK(n > 0 && !is_hb(&fr[0]), "'%s': JS8Call sends no heartbeat, we do (%d frames)", r.text, n);
        for (int i = 0; i < r.n; i++) {   /* receive: each of JS8Call's heartbeat frames shown as JS8Call shows it */
            struct js8_frame f;
            if (js8_frame_unpack(&r.a[i], &f) || f.kind != JS8_K_HEARTBEAT) continue;
            char got[80];
            js8_frame_line(&f, got, sizeof got);
            nshown++;
            CHECK(!strcmp(got, r.shown[i]), "'%s' frame %d shown '%s', JS8Call '%s'", r.text, i, got, r.shown[i]);
        }
    }
    fclose(c);
    CHECK(nl == 49 && nhb == 42 && nshown == 44, "table: %d lines, %d heartbeats, %d shown", nl, nhb, nshown);
    /* the corpus: a line goes out as a heartbeat when JS8Call's does, the same frame */
    c = fopen("test/data/js8_corpus_ref.txt", "r");
    CHECK(c != NULL, "no corpus table");
    if (!c) return;
    int ln = 0, ours = 0, theirs = 0, wrong = 0, equal = 0, ndiff = 0;
    while (ref_read(c, &r)) {
        ln++;
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", r.text, fr, 16);
        bool w = r.n > 0 && is_hb(&r.a[0]), g = n > 0 && is_hb(&fr[0]);
        theirs += w; ours += g;
        equal += same_frames(fr, n, &r);
        if (w != g || (w && (strcmp(fr[0].text, r.a[0].text) || fr[0].i3 != r.a[0].i3))) { if (wrong++ < 5) printf("corpus line %d: %s, JS8Call %s\n", ln, g ? "heartbeat" : "no heartbeat", w ? "heartbeat" : "no heartbeat"); }
        else if (!same_frames(fr, n, &r) && wrong + ndiff++ < 25) {   /* every frame JS8Call's, data included */
            printf("corpus line %d '%s': ours", ln, r.text);
            for (int i = 0; i < n; i++) printf(" %s/%d", fr[i].text, fr[i].i3);
            printf("; JS8Call");
            for (int i = 0; i < r.n; i++) printf(" %s/%d", r.a[i].text, r.a[i].i3);
            printf("\n");
        }
    }
    fclose(c);
    printf("js8 heartbeat corpus: %d lines, %d heartbeats (JS8Call %d), %d lines frame for frame as JS8Call\n", ln, ours, theirs, equal);
    CHECK(ln == 332 && theirs == 7 && wrong == 0, "corpus: %d lines, %d heartbeats, JS8Call %d, %d otherwise", ln, ours, theirs, wrong);
    CHECK(equal == 332, "corpus: %d of %d lines frame for frame as JS8Call", equal, ln);
    /* joined, a heartbeat keeps its CQ or HB number and reads as JS8Call shows it: to @ALLCALL or @HB, then the text */
    static const struct { const char *text, *to, *shown; bool cq; uint8_t num; } hbj[] = {
        { "CQ DX FN84", "@ALLCALL", "CQ DX FN84", true, 1 }, { "CQ CONTEST", "@ALLCALL", "CQ CONTEST", true, 3 },
        { "CQ CQ CQ EM73", "@ALLCALL", "CQ CQ CQ EM73", true, 0 }, { "HB EM73", "@HB", "HEARTBEAT EM73", false, 0 },
        { "CQ FD DE W3ABC", "@ALLCALL", "CQ FD DE W3ABC", true, 5 },
    };
    for (size_t i = 0; i < sizeof hbj / sizeof hbj[0]; i++) {
        struct js8_msg m; int done = 0;
        int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", hbj[i].text, fr, 16);
        if (n > 0) join_all(fr, n, -1, &m, &done);
        CHECK(n > 0 && done == 1 && m.heartbeat && m.cq == hbj[i].cq && m.hb == hbj[i].num && !strcmp(m.from, "K1ABC") && !strcmp(m.to, hbj[i].to) && !strcmp(m.text, hbj[i].shown),
              "'%s' joined: cq %d number %d to '%s' text '%s'", hbj[i].text, n > 0 ? m.cq : 0, n > 0 ? m.hb : 0, n > 0 ? m.to : "", n > 0 ? m.text : "");
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--timing")) { timing(); return 0; }
    if (argc > 1 && !strcmp(argv[1], "--slow")) { test_slow_decode(); printf("js8 slow decode: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--b2b")) { test_back_to_back(); printf("js8 back to back: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--station")) { test_station(); test_reply_to(); test_reply_limit(); test_reply_base(); printf("js8 station: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--hb")) { test_heartbeat(); printf("js8 heartbeat: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--first")) { test_first_word(); printf("js8 first word: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--between")) { test_between_grid(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--loop")) { test_radio_loop(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(); for (int s = 0; s < JS8_NSUB; s++) printf("arena %s: %zu B\n", js8_sub(s)->name, high[s]); return 0; }
    test_code();
    test_modem();
    test_sliced();
    test_between_grid();
    test_back_to_back();
    test_slow_decode();
    test_radio_loop();
    test_cut();
    test_cut_midnight();
    test_frames();
    test_codes();
    test_messages();
    test_first_word();
    test_heartbeat();
    test_over_air();
    test_station();
    test_reply_to();
    test_reply_limit(); test_reply_base();
    for (int s = 0; s < JS8_NSUB; s++) {
        printf("js8 arena %s: %zu B of %zu\n", js8_sub(s)->name, high[s], sizeof mem - 2u * ARENA_GUARD_SIZE);
        CHECK(high[s] == js8_arena_want((enum js8_sub)s), "arena %s: %zu B taken, %zu by the build's check", js8_sub(s)->name, high[s], js8_arena_want((enum js8_sub)s));
    }
    printf("js8: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
