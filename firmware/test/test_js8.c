/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 on the host: the code's own checks, each submode's modem in white
 * noise, every frame kind, messages over frames, the free-text codes, the
 * alphabet, the station tables and the settings that send. --table prints
 * the decode table. */
#define _POSIX_C_SOURCE 200809L   /* open_memstream */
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

/* Stations near each other in frequency, frames straight to the joiner. Every message that comes out under a name holds
 * only that station's own words, in order, and one not marked lost holds them all: each run of text between "..." is in
 * what it sent. hz and dt are as far off as the engine's were on made-up signals (js8-slow.md): 1 Hz (Turbo 2.2) and 30 ms */
static const char *const near_call[3] = { "K1ABC", "K2DEF", "W3GHI" };
static const char *const near_text[3] = { "ALPHA BRAVO CHARLIE DELTA ECHO FOXTROT GOLF HOTEL", "9081 7263 5544 1827 3645 9900 1122 3344 5566", "ZYX WVU TSR QPO NML KJI HGF EDC BAZ YXW" };
struct near_row { double sep, drift, dt, err; int n, start, loss; };   /* Hz between stations, Hz a slot of the outer two towards each other, ms between their starts, Hz of error, stations, slots between their starts, frames lost in 100 */
struct near_got { int whole, lost, wrong, silent, none, named; };
static bool words_of(const char *t, const char *own)
{
    char seg[JS8_TEXT_LEN];
    while (*t) {
        const char *e = strstr(t, "...");
        const size_t n = e ? (size_t)(e - t) : strlen(t);
        memcpy(seg, t, n); seg[n] = 0;
        const char *at = strstr(own, seg);
        if (!at) return false;
        own = at + n;
        t = e ? e + 3 : t + n;
    }
    return true;
}
static void near_msg(const struct js8_msg *m, struct near_got *g, int had[3])
{
    if (!m->from[0]) return;                         /* no name: nothing said about anyone */
    for (int k = 0; k < 3; k++) {
        if (strcmp(m->from, near_call[k])) continue;
        had[k]++;
        g->named++;
        const bool own = words_of(m->text, near_text[k]), all = !strcmp(m->text, near_text[k]);
        if (!own) g->wrong++;
        if (!all && !m->lost) g->silent++;
        if (all && !m->lost) g->whole++;
        if (own && m->lost) g->lost++;
    }
}
static struct near_got near_run(const struct near_row *r, int turns)
{
    struct near_got g = { 0 };
    static struct js8_frame fr[3][16];
    static int len[3];                               /* the messages are built and unpacked once: the word list is slow */
    for (int k = 0; k < 3 && !len[2]; k++) {
        char t[JS8_TEXT_LEN];
        snprintf(t, sizeof t, "VE1ABC %s", near_text[k]);
        struct js8_air a[16];
        len[k] = js8_build(JS8_NORMAL, near_call[k], "FN20", t, a, 16);
        for (int i = 0; i < len[k]; i++) CHECK(js8_frame_unpack(&a[i], &fr[k][i]) == 0, "frame %d unpacks", i);
    }
    for (int q = 0; q < turns; q++) {
        struct js8_join j; js8_join_init(&j);
        j.sub = r->err > 2.0 ? JS8_TURBO : JS8_NORMAL;
        int n[3] = { 0 }, had[3] = { 0 }, last = 0;
        bool first[3] = { false };
        double off[3];
        const double base = 1000.0 + (rnd() % 100) / 100.0;
        for (int k = 0; k < r->n; k++) {
            n[k] = len[k];
            off[k] = base + r->sep * k;
            if (k * r->start + n[k] > last) last = k * r->start + n[k];
        }
        struct js8_msg m;
        for (int s = 0; s < last + 6; s++) {
            int order[3] = { 0, 1, 2 };
            for (int k = 2; k > 0; k--) { const int w = (int)(rnd() % (uint32_t)(k + 1)), t = order[k]; order[k] = order[w]; order[w] = t; }
            for (int o = 0; o < 3; o++) {
                const int k = order[o], i = s - k * r->start;
                if (k >= r->n || i < 0 || i >= n[k] || (int)(rnd() % 100) < r->loss) continue;
                const double e = r->err * ((rnd() % 2001) / 1000.0 - 1.0), d = 30.0 * ((rnd() % 2001) / 1000.0 - 1.0);
                const struct js8_rx rx = { .hz = (uint16_t)lround(off[k] + (k == 0 ? r->drift : k == r->n - 1 ? -r->drift : 0.0) * i + e), .dt_cs = (int16_t)lround((r->dt * k + d) / 10.0), .slot = 500 + s, .snr = -5 };
                if (i == 0) first[k] = true;
                if (js8_join_add(&j, &fr[k][i], &rx, &m)) near_msg(&m, &g, had);
            }
            while (js8_join_late(&j, 500 + s, &m)) { CHECK(m.lost && m.from[0], "one given up on is marked lost, and named"); near_msg(&m, &g, had); }
        }
        for (int k = 0; k < r->n; k++) g.none += first[k] && !had[k];
    }
    return g;
}
static void test_near_stations(void)
{
    enum { TURNS = 300 };
    int wrong = 0, silent = 0, none = 0;
    printf("js8 near stations, %d turns a row: Hz apart, whole / lost marked of each row's messages\n", TURNS);
    /* every frame read: Normal's errors and Turbo's, in step or two slots apart, with the same clock or another */
    for (int n = 2; n <= 3; n++)
        for (int start = 0; start <= 2; start += 2)
            for (int c = 0; c < 4; c++) {
                printf("  %d stations, %d slots apart, %s errors, clocks %s:", n, start, c & 1 ? "Turbo's" : "Normal's", c & 2 ? "0.3 s apart" : "alike");
                for (int sep = 0; sep <= 15; sep++) {
                    const struct near_row r = { sep, 0.0, c & 2 ? 300.0 : 0.0, c & 1 ? 2.2 : 1.0, n, start, 0 };
                    const struct near_got g = near_run(&r, TURNS);
                    printf(" %d:%d/%d", sep, g.whole, g.lost);
                    wrong += g.wrong; silent += g.silent; none += g.none;
                    if (g.wrong || g.silent || g.none) printf("(%d wrong, %d not marked, %d gone)", g.wrong, g.silent, g.none);
                    if (sep >= (c & 1 ? 14 : 9) || c & 2) CHECK(g.whole == n * TURNS, "%d Hz apart: %d of %d whole", sep, g.whole, n * TURNS);
                }
                printf("\n");
            }
    CHECK(!wrong && !silent && !none, "near stations: %d under another's name, %d not marked lost, %d gone", wrong, silent, none);
    /* drifting towards each other and past, a slot starts as the other's message ends */
    wrong = silent = none = 0;
    for (int n = 2; n <= 3; n++)
        for (int d = 1; d <= 3; d++)
            for (int sep = 3; sep <= 15; sep += 3) {
                const struct near_row r = { sep, d, 0.0, 1.0, n, 0, 0 };
                const struct near_got g = near_run(&r, TURNS);
                if (d < 3) { wrong += g.wrong; silent += g.silent; none += g.none; }   /* 2 Hz a slot is what the joiner allows a radio */
                if (g.wrong || g.silent || g.none) printf("  %d stations %d Hz apart, each drifting %d Hz a slot: %d wrong, %d not marked, %d gone\n", n, sep, d, g.wrong, g.silent, g.none);
            }
    CHECK(!wrong && !silent && !none, "drifting past each other: %d under another's name, %d not marked lost, %d gone", wrong, silent, none);
    struct js8_air fa[16];
    const int whole = js8_build(JS8_NORMAL, near_call[0], "FN20", "VE1ABC ALPHA BRAVO CHARLIE DELTA ECHO FOXTROT GOLF HOTEL", fa, 16);
    for (int sep = 0; sep <= 15; sep++) {
        const struct near_row r = { sep, 0.0, 0.0, 1.0, 2, whole, 0 };
        const struct near_got g = near_run(&r, TURNS);
        CHECK(g.whole == 2 * TURNS, "one starts as the other ends, %d Hz apart: %d of %d whole", sep, g.whole, 2 * TURNS);
    }
    /* a fifth of the frames lost: apart in frequency or by their clocks nothing is mixed; closer, how often is said */
    for (int c = 0; c < 2; c++) {
        printf("  2 stations, a fifth of the frames lost, clocks %s, wrong / not marked of the named:", c ? "0.3 s apart" : "alike");
        for (int sep = 0; sep <= 15; sep++) {
            const struct near_row r = { sep, 0.0, c ? 300.0 : 0.0, 1.0, 2, 0, 20 };
            const struct near_got g = near_run(&r, TURNS);
            printf(" %d:%d/%d/%d", sep, g.wrong, g.silent, g.named);
            if (sep >= 8 || c) CHECK(!g.wrong && !g.silent && !g.none, "%d Hz apart, frames lost: %d under another's name, %d not marked, %d gone", sep, g.wrong, g.silent, g.none);
        }
        printf("\n");
    }
}

/* The joiner's places. Frames straight to the joiner, as a slot's list hands them over */
static struct { char call[JS8_CALL_LEN], text[JS8_TEXT_LEN]; struct js8_frame f[16]; int n, slot; double hz; } cr[33];
static void cr_set(int k, const char *call, const char *text, int slot, double hz)
{
    struct js8_air a[16];
    snprintf(cr[k].call, sizeof cr[k].call, "%s", call);
    snprintf(cr[k].text, sizeof cr[k].text, "%s", text);
    cr[k].slot = slot; cr[k].hz = hz;
    cr[k].n = js8_build(JS8_NORMAL, call, "FN20", text, a, 16);
    for (int i = 0; i < cr[k].n; i++) CHECK(js8_frame_unpack(&a[i], &cr[k].f[i]) == 0, "frame %d unpacks", i);
}
struct cr_got { int whole, lost, wrong, silent, gone, near; };
/* n stations, every frame read (up to err Hz off): what came of their messages; near: stations with another within 12 Hz */
static struct cr_got cr_run(int n, const char *me, double err)
{
    struct cr_got g = { 0 };
    struct js8_join j; js8_join_init(&j);
    snprintf(j.me, sizeof j.me, "%s", me);
    int had[33] = { 0 }, last = 0;
    for (int k = 0; k < n; k++) {
        if (cr[k].slot + cr[k].n > last) last = cr[k].slot + cr[k].n;
        bool near = false;
        for (int q = 0; q < n; q++) near |= q != k && fabs(cr[q].hz - cr[k].hz) < 12.0;
        g.near += near;
    }
    for (int s = 0; s < last + 6; s++) {
        struct js8_msg m;
        for (int o = 0; o <= n; o++) {
            const int k = s & 1 ? o : n - 1 - o, i = o < n ? s - cr[k].slot : 0;       /* the best first: the order changes */
            const struct js8_rx rx = { .hz = o < n ? (uint16_t)lround(cr[k].hz + err * ((rnd() % 2001) / 1000.0 - 1.0)) : 0, .slot = 700 + s, .snr = -5 };
            if (o < n && (i < 0 || i >= cr[k].n)) continue;
            for (int r; (r = o < n ? js8_join_add(&j, &cr[k].f[i], &rx, &m) : js8_join_late(&j, 700 + s, &m)) > 0;) {
                for (int q = 0; q < n; q++) {
                    if (strcmp(m.from, cr[q].call)) continue;
                    const char *const msg = strstr(cr[q].text, " MSG "), *const own = msg ? msg + 5 : cr[q].text;
                    char sent[JS8_TEXT_LEN + 4], sum[4];
                    js8_check(own, true, sum);
                    snprintf(sent, sizeof sent, "%s%s%s", own, msg ? " " : "", msg ? sum : "");   /* one with a part missing keeps its check characters */
                    had[q]++;
                    if (!words_of(m.text, sent)) g.wrong++;
                    if (m.lost) g.lost++; else if (strcmp(m.text, own)) g.silent++; else g.whole++;
                }
                if (o < n && r == 1) break;
            }
        }
    }
    for (int k = 0; k < n; k++) g.gone += !had[k];
    return g;
}
static void test_join_places(void)
{
    static const char *const W[8] = { "MEET AT THE CLUB AT NINE TONIGHT 7134 6051", "STAY AWAY FROM THE ROAD TODAY", "WATER IS LOW AT THE NORTH CAMP", "BRING THE TRUCK 1945 28",
        "SNOW ON THE HILL ROAD AND RAIN AT THE LAKE", "SOLAR POWER IS READY", "ANTENNA IS DOWN 5150 CALL AT NOON", "THE BRIDGE IS CLOSED" };
    char call[JS8_CALL_LEN], text[JS8_TEXT_LEN];
    struct cr_got g;
    /* the review's rows: 8 at once 200 Hz apart, then a heartbeat in their second slot, then a ninth 3 Hz from one */
    for (int k = 0; k < 8; k++) {
        snprintf(call, sizeof call, "K%dA%cC", k, 'A' + k);
        cr_set(k, call, "VE1ABC MSG MEET AT THE CLUB AT NINE TONIGHT 7134 6051", 0, 600.0 + 200.0 * k);
    }
    g = cr_run(8, "VE1ABC", 0.0);
    CHECK(g.whole == 8, "8 at once: %d whole", g.whole);
    cr_set(8, "K9HBT", "HEARTBEAT FN20", 1, 2500.0);
    g = cr_run(9, "VE1ABC", 0.0);
    CHECK(g.whole == 9 && !g.gone, "8 at once and a heartbeat: %d whole, %d gone without a word", g.whole, g.gone);
    cr_set(8, "K9ABC", "VE1ABC MSG STAY AWAY FROM THE ROAD TODAY", 2, 2003.0);
    g = cr_run(9, "VE1ABC", 0.0);
    CHECK(g.whole >= 7 && !g.wrong && !g.silent && !g.gone, "a ninth 3 Hz from one: %d whole, %d another's words, %d not marked, %d gone", g.whole, g.wrong, g.silent, g.gone);
    /* 25 stations at once, at random offsets from 250 to 2700 Hz, each starting in one of three slots */
    int sent = 0, whole = 0, near = 0, wrong = 0, gone = 0;
    for (int k = 0; k < 25; k++) {
        snprintf(call, sizeof call, "K%d%cAB", k % 10, 'A' + k);
        snprintf(text, sizeof text, "VE1ABC MSG %s", W[k % 8]);
        cr_set(k, call, text, 0, 0.0);
    }
    for (int q = 0; q < 100; q++) {
        for (int k = 0; k < 25; k++) { cr[k].slot = (int)(rnd() % 3); cr[k].hz = 250.0 + (rnd() % 24500) / 10.0; }
        g = cr_run(25, "VE1ABC", 1.0);
        sent += 25; whole += g.whole; near += g.near; wrong += g.wrong + g.silent; gone += g.gone;
    }
    printf("js8 25 stations at once, every frame read: %d of %d messages whole, %d stations with another within 12 Hz, %d wrong or not marked, %d gone\n", whole, sent, near, wrong, gone);
    CHECK(!wrong && !gone && whole >= sent - near, "25 at once: %d of %d whole (%d near another), %d wrong or not marked, %d gone", whole, sent, near, wrong, gone);

    /* all places taken: 30 messages, the first and oldest to us, and a 31st begins. The oldest to someone else makes room, told as lost */
    struct js8_join j;
    struct js8_msg m;
    for (int all = 0; all < 2; all++) {
        js8_join_init(&j);
        snprintf(j.me, sizeof j.me, "VE1ABC");
        for (int k = 0; k < 31; k++) {
            snprintf(call, sizeof call, "K%d%cAB", k % 10, 'A' + k % 26);
            if (k > 25) call[3] = 'C';
            snprintf(text, sizeof text, "%s MSG %s", k == 0 || all ? "VE1ABC" : "W1XYZ", W[k % 8]);
            cr_set(k, call, text, 0, 300.0 + 70.0 * k);
        }
        int r = 0;
        for (int k = 0; k < 30; k++) {
            const struct js8_rx a = { .hz = (uint16_t)cr[k].hz, .slot = 700 + (k > 1), .snr = -5 }, b = { .hz = (uint16_t)cr[k].hz, .slot = 701 + (k > 1), .snr = -5 };
            r += js8_join_add(&j, &cr[k].f[0], &a, &m);
            if (k == 2) r += js8_join_add(&j, &cr[k].f[1], &b, &m);
        }
        CHECK(r == 0, "30 under way: nothing told yet (%d)", r);
        /* a message of one frame needs no place */
        struct js8_air hb;
        struct js8_frame f;
        CHECK(!js8_pack_heartbeat("K9HBT", "FN20", false, 0, JS8_I3_FIRST | JS8_I3_LAST, &hb) && !js8_frame_unpack(&hb, &f), "a heartbeat");
        const struct js8_rx one = { .hz = 2650, .slot = 702, .snr = -5 };
        CHECK(js8_join_add(&j, &f, &one, &m) == 1 && !strcmp(m.from, "K9HBT") && m.heartbeat && !m.lost, "a heartbeat with all places taken: told at once");
        /* nor does a frame without a name take one from a message that has one */
        const struct js8_rx no = { .hz = 2700, .slot = 702, .snr = -5 };
        CHECK(js8_join_add(&j, &cr[3].f[1], &no, &m) == 0, "a frame without a name");
        const struct js8_rx new = { .hz = (uint16_t)cr[30].hz, .slot = 702, .snr = -5 };
        r = js8_join_add(&j, &cr[30].f[0], &new, &m);
        const int out = all ? 0 : 1;
        CHECK(r == 2 && !strcmp(m.from, cr[out].call) && m.lost && m.ago == 2, "the 31st, %s to us: %d, '%s' pushed out, lost %d, %d slots ago", all ? "all" : "the oldest", r, r ? m.from : "", r ? m.lost : 0, r ? m.ago : 0);
        CHECK(js8_join_add(&j, &cr[30].f[0], &new, &m) == 0, "then it has its place");
        whole = 0;
        for (int i = 1; i < 16; i++)
            for (int k = 0; k < 31; k++) {
                const struct js8_rx x = { .hz = (uint16_t)cr[k].hz, .slot = 700 + i + (k > 1) + (k == 30), .snr = -5 };
                if (k == out || i >= cr[k].n || (k == 2 && i == 1)) continue;
                if (js8_join_add(&j, &cr[k].f[i], &x, &m) != 1) continue;
                whole += !strcmp(m.from, cr[k].call) && !strcmp(m.text, strstr(cr[k].text, " MSG ") + 5) && !m.lost;
            }
        CHECK(whole == 30, "the other 30 go on: %d whole", whole);
    }

    /* a station whose last frame was missed begins another message at the same place: the frames after go to the new one */
    js8_join_init(&j);
    cr_set(0, "K1ABC", "VE1ABC MSG MEET AT THE CLUB AT NINE TONIGHT 7134 6051", 0, 1000.0);
    cr_set(1, "K1ABC", "VE1ABC MSG STAY AWAY FROM THE ROAD TODAY", 0, 1000.0);
    int told = 0;
    for (int s = 0; s < cr[0].n - 1; s++) told += js8_join_add(&j, &cr[0].f[s], &(struct js8_rx){ .hz = 1000, .slot = 700 + s }, &m);
    for (int s = 0; s < cr[1].n; s++) told += js8_join_add(&j, &cr[1].f[s], &(struct js8_rx){ .hz = 1000, .slot = 700 + cr[0].n + s }, &m);
    CHECK(told == 1 && !m.lost && !strcmp(m.text, "STAY AWAY FROM THE ROAD TODAY"), "the message begun after one without its end: %d told, '%s' lost %d", told, told ? m.text : "", told ? m.lost : 0);
}

/* one joiner for frames of every speed: messages at one place, their slots with the same numbers, each whole and with its
 * own speed; one given up on by its own speed's slots alone; and with all places taken the one silent for longest goes by
 * the clock, not by its slot's number */
static void test_join_speeds(void)
{
    static const uint16_t per[JS8_NSUB] = JS8_PERIODS_MS;
    for (int s = 0; s < JS8_NSUB; s++) CHECK(per[s] == js8_sub((enum js8_sub)s)->period_ms, "%s: a period of %u", js8_sub((enum js8_sub)s)->name, per[s]);
    static struct js8_join j;
    struct js8_msg m;
    js8_join_init(&j);
    struct js8_air fr[4][16];
    int n[4], most = 0, whole = 0;
    static const char *const call[4] = { "K1ABC", "K2DEF", "W3GHI", "VE1JKL" };
    for (int s = 0; s < 4; s++) { n[s] = js8_build((enum js8_sub)s, call[s], "", "W9XYZ MSG THE ANTENNA IS UP AT LAST", fr[s], 16); if (n[s] > most) most = n[s]; }
    for (int i = 0; i < most; i++)
        for (int s = 0; s < 4; s++) {
            if (i >= n[s]) continue;
            struct js8_frame f;
            CHECK(n[s] > 1 && js8_frame_unpack(&fr[s][i], &f) == 0, "%s: frame %d of %d", call[s], i, n[s]);
            j.sub = (uint8_t)s;
            if (js8_join_add(&j, &f, &(struct js8_rx){ .sub = (uint8_t)s, .hz = 1000, .slot = 50 + i }, &m) != 1) continue;
            whole++;
            CHECK(i == n[s] - 1 && m.sub == s && !m.lost && !strcmp(m.from, call[s]) && strstr(m.text, "ANTENNA IS UP AT LAST"), "speed %d: '%s' from '%s', speed %u, lost %d", s, m.text, m.from, m.sub, m.lost);
        }
    CHECK(whole == 4, "%d messages of 4", whole);
    struct js8_frame f;
    js8_frame_unpack(&fr[0][0], &f);
    j.sub = JS8_NORMAL;
    js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1000, .slot = 100 }, &m);
    j.sub = JS8_TURBO;
    CHECK(!js8_join_late(&j, 250, &m), "a Normal message given up on by Turbo's slots");
    j.sub = JS8_NORMAL;
    CHECK(!js8_join_late(&j, 103, &m) && js8_join_late(&j, 104, &m) == 1 && m.sub == JS8_NORMAL && m.lost, "a Normal message given up on after 4 of its own");
    /* 30 places: one Slow at 30 * 100 s, then Turbo ones later by the clock with higher numbers, and one Normal more */
    js8_join_init(&j);
    j.sub = JS8_TURBO;
    for (int i = 0; i < JS8_JOINS - 1; i++) { js8_frame_unpack(&fr[2][0], &f); js8_join_add(&j, &f, &(struct js8_rx){ .hz = (uint16_t)(300 + 60 * i), .slot = 499 }, &m); }
    j.sub = JS8_SLOW;
    js8_frame_unpack(&fr[3][0], &f);
    js8_join_add(&j, &f, &(struct js8_rx){ .hz = 2500, .slot = 100 }, &m);        /* it ended at 3030 s, the Turbo ones at 3000 */
    j.sub = JS8_NORMAL;
    js8_frame_unpack(&fr[0][0], &f);
    CHECK(js8_join_add(&j, &f, &(struct js8_rx){ .hz = 2600, .slot = 202 }, &m) == 2 && m.sub == JS8_TURBO && m.ago == 6, "pushed out: speed %u, %u slots ago", m.sub, m.ago);
}

/* A busy band, minutes long: n[s] stations of speed s, each sending one message after another with 0 to idle slots between,
 * every slot read at the time it ends (the chosen Normal's first, then Slow's), its strongest JS8_MAX_DECODES frames at most,
 * miss in a hundred of them not. The same frames go to one joiner for all speeds and to one of each speed's own */
struct band_got { int sent, whole, alone, pushed; };
static int band_run(const int n[4], int idle, int miss, int mins, struct band_got g[4])
{
    static const uint16_t per[JS8_NSUB] = JS8_PERIODS_MS;
    static const uint8_t turn[4] = { JS8_NORMAL, JS8_SLOW, JS8_FAST, JS8_TURBO };
    static const char *const W[4] = { "MEET AT THE CLUB AT NINE TONIGHT 7134 6051", "STAY AWAY FROM THE ROAD TODAY", "WATER IS LOW AT THE NORTH CAMP 22", "SNOW ON THE HILL ROAD AND RAIN AT THE LAKE" };
    static struct { char call[JS8_CALL_LEN]; struct js8_frame f[16]; const char *text; int sub, n, hz; int64_t at; } b[80];
    static struct js8_join j[5];
    int nb = 0, most = 0;
    memset(g, 0, 4 * sizeof *g);
    for (int i = 0; i < 5; i++) { js8_join_init(&j[i]); j[i].sub = (uint8_t)(i & 3); }
    for (int s = 0; s < 4; s++)
        for (int k = 0; k < n[s]; k++, nb++) {
            char line[JS8_TEXT_LEN];
            struct js8_air a[16];
            snprintf(b[nb].call, sizeof b[nb].call, "K%d%c%c", nb % 10, 'A' + nb / 10, 'A' + nb % 7);
            b[nb].text = W[nb % 4];
            snprintf(line, sizeof line, "W9XYZ MSG %s", W[nb % 4]);
            b[nb].sub = s;
            b[nb].hz = 250 + 2700 * k / n[s];
            b[nb].n = js8_build((enum js8_sub)s, b[nb].call, "", line, a, 16);
            CHECK(b[nb].n > 2, "%s: %d frames", b[nb].call, b[nb].n);
            for (int i = 0; i < b[nb].n; i++) CHECK(!js8_frame_unpack(&a[i], &b[nb].f[i]), "frame %d unpacks", i);
            b[nb].at = 1 + rnd() % (unsigned)(b[nb].n + idle);
        }
    for (int64_t t = 1; t <= mins * 60; t++)
        for (int o = 0; o < 4; o++) {
            const int s = turn[o];
            if (t * 1000 % per[s]) continue;
            const int64_t slot = t * 1000 / per[s] - 1;
            struct js8_msg m;
            int heard = 0, used = 0;
            j[4].sub = (uint8_t)s;
            for (int k = 0; k < nb; k++) {
                const int64_t i = slot - b[k].at;
                if (b[k].sub != s || i < 0) continue;
                if (i == b[k].n - 1) { g[s].sent++; b[k].at = slot + 1 + rnd() % (unsigned)(idle + 1); }
                if ((int)(rnd() % 100) < miss || heard++ >= JS8_MAX_DECODES) continue;
                const struct js8_rx rx = { .sub = (uint8_t)s, .hz = (uint16_t)b[k].hz, .slot = slot, .snr = -5 };
                for (int q = 0; q < 2; q++) {
                    struct js8_join *const at = &j[q ? s : 4];
                    int r;
                    while ((r = js8_join_add(at, &b[k].f[i], &rx, &m)) == 2) if (!q) g[m.sub].pushed++;
                    if (r == 1 && !m.lost) { *(q ? &g[s].alone : &g[s].whole) += 1; CHECK(!strcmp(m.from, b[k].call) && !strcmp(m.text, b[k].text), "'%s' of %s", m.text, m.from); }
                }
            }
            while (js8_join_late(&j[4], slot, &m)) ;
            while (js8_join_late(&j[s], slot, &m)) ;
            for (int i = 0; i < JS8_JOINS; i++) used += j[4].b[i].used;
            if (used > most) most = used;
        }
    return most;
}
static void band_say(const char *what, const int n[4], int idle, int miss, const struct band_got g[4], int most)
{
    printf("js8 band %s: %d Normal, %d Fast, %d Turbo, %d Slow, up to %d slots between, %d %% missed, %d places at most:", what, n[0], n[1], n[2], n[3], idle, miss, most);
    for (int s = 0; s < 4; s++) printf(" %s %d sent %d whole (%d alone) %d pushed out;", js8_sub((enum js8_sub)s)->name, g[s].sent, g[s].whole, g[s].alone, g[s].pushed);
    printf("\n");
}
/* No speed pushes another out of the places for messages under way: each keeps JS8_JOIN_SHARE, whatever another sends */
static void band_table(void)
{
    struct band_got g[4];
    for (int idle = 0; idle <= 8; idle += 4)
        for (int miss = 0; miss <= 10; miss += 10)
            for (int k = 16; k <= 40; k += 4) {
                const int n[4] = { k, 3, 3, 3 }, most = band_run(n, idle, miss, 60, g);
                band_say("table", n, idle, miss, g, most);
            }
}
static void test_join_band(void)
{
    static const struct { int n[4], idle, miss; } R[] = {
        { { 40, 3, 3, 3 }, 0, 0 }, { { 40, 3, 3, 3 }, 0, 10 }, { { 40, 3, 3, 3 }, 4, 10 },     /* a full Normal band */
        { { 3, 34, 3, 3 }, 0, 10 }, { { 3, 3, 34, 3 }, 0, 10 }, { { 3, 3, 3, 40 }, 0, 10 },     /* and each of the others full */
    };
    struct band_got g[4];
    for (unsigned r = 0; r < sizeof R / sizeof *R; r++) {
        const int most = band_run(R[r].n, R[r].idle, R[r].miss, 60, g);
        band_say("test", R[r].n, R[r].idle, R[r].miss, g, most);
        for (int s = 0; s < 4; s++) {
            if (R[r].n[s] > 3) { CHECK(g[s].whole * 10 >= g[s].alone * 6, "row %u: the full speed %d still joins: %d of %d", r, s, g[s].whole, g[s].alone); continue; }
            CHECK(g[s].alone > 0 && g[s].whole == g[s].alone && !g[s].pushed, "row %u: speed %d: %d whole, %d alone, %d pushed out", r, s, g[s].whole, g[s].alone, g[s].pushed);
        }
    }
    /* the share is a floor, not a wall: one speed alone has every place */
    const int one[4] = { JS8_JOINS, 0, 0, 0 };
    const int most = band_run(one, 0, 0, 30, g);
    CHECK(most > JS8_JOINS - 3 * JS8_JOIN_SHARE && g[0].sent > 100 && g[0].whole == g[0].sent && !g[0].pushed, "%d Normal alone: %d places, %d whole of %d", JS8_JOINS, most, g[0].whole, g[0].sent);

    /* full of messages with names, 27 Normal ones and one of each other speed, the oldest: text without a name, which a false
     * decode gives as well, takes no place of theirs, begun or not; a named one takes the oldest Normal's */
    static struct js8_join j;
    struct js8_msg m;
    struct js8_air a[16];
    struct js8_frame f, text;
    js8_join_init(&j);
    CHECK(js8_build(JS8_NORMAL, "K1ABC", "", "W9XYZ MSG THE ANTENNA IS UP AT LAST", a, 16) > 2 && !js8_frame_unpack(&a[0], &f) && !js8_frame_unpack(&a[1], &text), "the frames");
    int told = 0;
    for (int i = 0; i < JS8_JOINS; i++) {
        static const uint16_t slot[4] = { 40, 50, 80, 10 };     /* at 600 s the Normal ones begin; the others ended before */
        j.sub = (uint8_t)(i < 3 ? 1 + i : 0);
        told += js8_join_add(&j, &f, &(struct js8_rx){ .sub = j.sub, .hz = (uint16_t)(300 + 80 * i), .slot = slot[j.sub] + (i > 3) }, &m);
    }
    CHECK(!told, "%d told", told);
    for (int first = 0; first < 2; first++) {
        text.i3 = (uint8_t)(first ? text.i3 | JS8_I3_FIRST : text.i3 & ~JS8_I3_FIRST);
        CHECK(js8_join_add(&j, &text, &(struct js8_rx){ .hz = 2900, .slot = 42 }, &m) == 0, "text without a name, first %d, pushed '%s' out", first, m.from);
    }
    CHECK(js8_join_add(&j, &f, &(struct js8_rx){ .hz = 2900, .slot = 42 }, &m) == 2 && m.sub == JS8_NORMAL && m.hz == 540, "pushed out: speed %u at %u Hz", m.sub, m.hz);
    /* of a speed with no more than its share none goes, though all that may go are to us */
    js8_join_init(&j);
    snprintf(j.me, sizeof j.me, "W9XYZ");
    for (int i = 0; i < JS8_JOINS; i++) {
        struct js8_frame other = f;
        const bool slow = i < JS8_JOIN_SHARE;
        if (slow) snprintf(other.to, sizeof other.to, "W1AAA");
        j.sub = slow ? JS8_SLOW : JS8_NORMAL;
        js8_join_add(&j, &other, &(struct js8_rx){ .sub = j.sub, .hz = (uint16_t)(300 + 80 * i), .slot = slow ? 10 : 40 }, &m);
    }
    CHECK(js8_join_add(&j, &f, &(struct js8_rx){ .hz = 2900, .slot = 42 }, &m) == 2 && m.sub == JS8_NORMAL, "pushed out: speed %u", m.sub);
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

/* ACK says the message is here: never for one known to have a part missing */
static void test_ack_whole(void)
{
    struct js8_station st;
    char reply[80];
    js8_station_init(&st, "KN4CRD", "EM73");
    st.set.autoreply = JS8_A_ACK;
    struct js8_msg m = { .from = "K1ABC", .to = "KN4CRD", .cmd = js8_cmd_find(" MSG"), .num = JS8_NO_NUM, .text = "MEET AT ...NINE", .lost = true };
    CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 0 && st.ninbox == 1 && st.inbox[0].lost, "a message with a frame lost: kept, no ACK");
    m.cmd = js8_cmd_find(" MSG TO:");
    CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 0, "nor for MSG TO:");
    m.cmd = js8_cmd_find(" MSG"); m.lost = false;
    CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 1 && !strcmp(reply, "K1ABC ACK"), "a whole one: ACK");
    /* longer than the radio keeps: every frame read, and its end is still not here */
    struct js8_air fr[16], more[16];
    struct js8_join j; js8_join_init(&j);
    const int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", "KN4CRD MSG MEET AT THE CLUB AT NINE TONIGHT AND BRING THE RADIO", fr, 16);
    const int n2 = js8_build(JS8_NORMAL, "K1ABC", "FN20", " MEET AT THE CLUB AT NINE TONIGHT AND BRING THE RADIO AND THE ANTENNA AND THE POWER SUPPLY AND THE BATTERY AND THE WATER AND THE FOOD AND THE TRUCK", more, 16);
    int done = 0;
    for (int i = 0; i < n + n2; i++) {
        struct js8_air a = i < n ? fr[i] : more[i - n];
        a.i3 = i == 0 ? JS8_I3_FIRST : i == n + n2 - 1 ? JS8_I3_LAST : 0;
        struct js8_frame f;
        CHECK(js8_frame_unpack(&a, &f) == 0, "frame %d unpacks", i);
        done += js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 + i }, &m);
    }
    CHECK(n > 0 && n2 > 0 && done == 1 && m.cut && !m.lost && strlen(m.text) == JS8_TEXT_LEN - 1, "a long message: %d done, cut %d, %zu characters", done, m.cut, strlen(m.text));
    CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == 0, "a message longer than the inbox holds: no ACK");
    /* it ends on a mark, and one of exactly as many characters as are kept is whole */
    for (int len = JS8_TEXT_LEN - 2; len <= JS8_TEXT_LEN + 1; len++) {
        const bool cut = len > JS8_TEXT_LEN - 1;
        struct js8_frame f = { .kind = JS8_K_DIRECTED, .i3 = JS8_I3_FIRST, .from = "K1ABC", .to = "KN4CRD", .cmd = js8_cmd_find(" INFO"), .num = JS8_NO_NUM };
        js8_join_init(&j);
        int at = 0, done2 = js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 }, &m);
        for (int i = 1; at < len; i++) {
            const int w = len - at > 40 ? 40 : len - at;
            f = (struct js8_frame){ .kind = JS8_K_DATA_JSC, .i3 = at + w == len ? JS8_I3_LAST : 0, .cmd = -99, .num = JS8_NO_NUM };
            for (int c = 0; c < w; c++) f.text[c] = (char)('A' + (at + c) % 26);
            at += w;
            done2 += js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 + i }, &m);
        }
        CHECK(done2 == 1 && m.cut == cut && !m.lost && (int)strlen(m.text) == (cut ? JS8_TEXT_LEN - 1 : len), "%d characters: cut %d, %zu kept", len, m.cut, strlen(m.text));
        CHECK((strstr(m.text, "...") == m.text + JS8_TEXT_LEN - 4) == cut && m.text[JS8_TEXT_LEN - 5] == (char)('A' + (JS8_TEXT_LEN - 5) % 26), "%d characters: '%s'", len, m.text);
    }
}

/* nor any other reply to one that is damaged or has a frame missing: "SNR?" with words after it, "QUERY MSGS" */
static void test_reply_whole(void)
{
    static const struct { const char *cmd, *text; bool lost; int replies; } R[] = {
        { " SNR?", "HOW DO YOU HEAR ME", false, 1 }, { " SNR?", "HOW DO ...ME", true, 0 },
        { "?", "HOW DO ...ME", true, 0 }, { " GRID?", "AND ...", true, 0 }, { " INFO?", "AND ...", true, 0 },
        { " STATUS?", "AND ...", true, 0 }, { " HEARING?", "AND ...", true, 0 },
        { " QUERY MSGS", "", false, 1 }, { " QUERY MSGS", "FOR ME 5KD", true, 0 },
    };
    for (size_t i = 0; i < sizeof R / sizeof *R; i++) {
        struct js8_station st;
        char reply[80];
        js8_station_init(&st, "KN4CRD", "EM73");
        st.set.autoreply = 0x7F;
        snprintf(st.set.info, sizeof st.set.info, "QRP"); snprintf(st.set.status, sizeof st.set.status, "HERE");
        struct js8_msg m = { .from = "K1ABC", .to = "KN4CRD", .cmd = js8_cmd_find(R[i].cmd), .num = JS8_NO_NUM, .snr = -5, .lost = R[i].lost };
        snprintf(m.text, sizeof m.text, "%s", R[i].text);
        CHECK(m.cmd >= 0, "a command '%s'", R[i].cmd);
        CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == R[i].replies, "'%s %s', damaged %d: %d replies wanted", R[i].cmd, R[i].text, R[i].lost, R[i].replies);
        CHECK(st.nact == 1, "it is still heard");
    }
}

/* a full inbox and messages with a part missing: they take each other's places, never a whole one's */
static void inbox_put(struct js8_station *st, const char *from, const char *text, bool lost, int64_t t)
{
    char reply[80];
    struct js8_msg m = { .cmd = js8_cmd_find(" MSG"), .num = JS8_NO_NUM, .lost = lost };
    snprintf(m.from, sizeof m.from, "%s", from);
    snprintf(m.to, sizeof m.to, "KN4CRD");
    snprintf(m.text, sizeof m.text, "%s", text);
    js8_station_heard(st, &m, t, reply, sizeof reply);
}
static int inbox_at(const struct js8_station *st, const char *text) { for (int i = 0; i < st->ninbox; i++) if (!strcmp(st->inbox[i].text, text)) return i; return -1; }
static void test_inbox_lost(void)
{
    struct js8_station st;
    char t[24];
    js8_station_init(&st, "KN4CRD", "EM73");
    for (int i = 0; i < JS8_INBOX_N; i++) { snprintf(t, sizeof t, "WHOLE %d", i); inbox_put(&st, "W1AW", t, false, i); }
    for (int i = 0; i < 16; i++) inbox_put(&st, "K1ABC", "...", true, 100 + i);
    int whole = 0;
    for (int i = 0; i < JS8_INBOX_N; i++) { snprintf(t, sizeof t, "WHOLE %d", i); whole += inbox_at(&st, t) == i; }
    CHECK(whole == JS8_INBOX_N && st.inbox_dropped == 16, "16 endless ones on 16 whole ones: %d whole left, %u dropped", whole, st.inbox_dropped);
    /* 13 whole, and three endless ones: K2's, K1's, K2's */
    js8_station_init(&st, "KN4CRD", "EM73");
    inbox_put(&st, "W1AW", "WHOLE 0", false, 0);
    inbox_put(&st, "K2DEF", "A...", true, 1);
    inbox_put(&st, "K1ABC", "B...", true, 2);
    inbox_put(&st, "K2DEF", "C...", true, 3);
    for (int i = 1; i < 13; i++) { snprintf(t, sizeof t, "WHOLE %d", i); inbox_put(&st, "W1AW", t, false, 3 + i); }
    CHECK(st.ninbox == JS8_INBOX_N, "full: %d", st.ninbox);
    inbox_put(&st, "K1ABC", "D...", true, 50);
    CHECK(inbox_at(&st, "B...") < 0 && inbox_at(&st, "A...") == 1 && inbox_at(&st, "C...") == 2 && inbox_at(&st, "D...") == JS8_INBOX_N - 1, "the same station's goes first");
    inbox_put(&st, "W3GHI", "E...", true, 51);
    CHECK(inbox_at(&st, "A...") < 0 && inbox_at(&st, "C...") == 1 && inbox_at(&st, "E...") == JS8_INBOX_N - 1 && st.inbox_dropped == 2, "then the oldest endless one");
    whole = 0;
    for (int i = 0; i < 13; i++) { snprintf(t, sizeof t, "WHOLE %d", i); whole += inbox_at(&st, t) >= 0; }
    CHECK(whole == 13 && st.ninbox == JS8_INBOX_N, "13 whole ones: %d left of them, %d in all", whole, st.ninbox);
    /* a station with two there: its older one goes, not its newer nor the oldest one of all, another's */
    inbox_put(&st, "W3GHI", "F...", true, 52);          /* E... goes: W3GHI's own */
    CHECK(inbox_at(&st, "E...") < 0 && inbox_at(&st, "F...") >= 0, "W3GHI's own goes");
    inbox_put(&st, "W3GHI", "G...", true, 53);
    js8_station_init(&st, "KN4CRD", "EM73");
    inbox_put(&st, "K2DEF", "A...", true, 0);
    inbox_put(&st, "K1ABC", "B...", true, 1);
    inbox_put(&st, "K1ABC", "C...", true, 2);
    for (int i = 0; i < 13; i++) { snprintf(t, sizeof t, "WHOLE %d", i); inbox_put(&st, "W1AW", t, false, 3 + i); }
    inbox_put(&st, "K1ABC", "D...", true, 50);
    CHECK(inbox_at(&st, "B...") < 0 && inbox_at(&st, "A...") == 0 && inbox_at(&st, "C...") == 1 && inbox_at(&st, "D...") == JS8_INBOX_N - 1, "of a station's two the older goes");
    /* a whole one takes the oldest's place, as before */
    inbox_put(&st, "K1ABC", "WHOLE 13", false, 52);
    CHECK(inbox_at(&st, "A...") < 0 && inbox_at(&st, "WHOLE 0") == 1 && inbox_at(&st, "WHOLE 13") == JS8_INBOX_N - 1, "a whole one takes the oldest's place");
}

/* a message given up on is told late: it doesn't set back when its station was last heard, nor its SNR and offset */
static void test_heard_late(void)
{
    struct js8_station st;
    char reply[80];
    js8_station_init(&st, "KN4CRD", "EM73");
    struct js8_msg m = { .from = "K1ABC", .to = "W1AW", .cmd = -99, .num = JS8_NO_NUM, .snr = -3, .hz = 900 };
    js8_station_heard(&st, &m, 7200000 + 60000, reply, sizeof reply);
    m.snr = -20; m.hz = 910; m.lost = true;
    js8_station_heard(&st, &m, 7200000, reply, sizeof reply);
    CHECK(st.nact == 1 && st.act[0].last_ms == 7260000 && st.act[0].snr == -3 && st.act[0].hz == 900, "a late one: last heard %lld, %d dB, %u Hz", (long long)st.act[0].last_ms, st.act[0].snr, st.act[0].hz);
    /* the clock set back by hours: heard now is heard now */
    js8_station_heard(&st, &m, 1000, reply, sizeof reply);
    CHECK(st.act[0].last_ms == 1000, "the clock set back: %lld", (long long)st.act[0].last_ms);
}

/* MSG, MSG TO:, QUERY, QUERY CALL, QUERY MSGS and CMD end on JS8Call's three check characters. test/data/js8_checked.txt:
 * texts, the frames JS8Call's own code makes of them and what it reads back (tools/js8/msg_ref.py) */
static void test_checked(bool show)
{
    FILE *c = fopen("test/data/js8_checked.txt", "r");
    char ln[600];
    int n_lines = 0, same = 0, read = 0;
    CHECK(c != NULL, "no js8_checked.txt");
    while (c && fgets(ln, sizeof ln, c)) {
        char *p = ln, *fl[6];
        for (int i = 0; i < 6; i++) { fl[i] = p; p += strcspn(p, "|\n"); if (*p) *p++ = 0; }
        const enum js8_sub sub = fl[0][0] == '4' ? JS8_SLOW : (enum js8_sub)atoi(fl[0]);
        char text[JS8_TEXT_LEN], want[600] = "", got[JS8_TEXT_LEN] = "", out[2 * JS8_TEXT_LEN];
        CHECK(js8_from_utf8((const uint8_t *)fl[2], strlen(fl[2]), text, sizeof text) >= 0, "%s", fl[2]);
        struct js8_air a[16], fr[16];
        const int n = js8_build(sub, fl[1], "FN20", text, a, 16);
        size_t L = 0;
        for (int i = 0; i < n; i++) L += (size_t)snprintf(want + L, sizeof want - L, "%s%s:%d", i ? " " : "", a[i].text, a[i].i3);
        n_lines++;
        if (show) { printf("%s|%s|%s|%s\n", fl[0], fl[1], fl[2], want); continue; }
        same += !strcmp(want, fl[3]);
        if (strcmp(want, fl[3])) printf("  '%s': ours %s, JS8Call %s\n", fl[2], want, fl[3]);
        /* JS8Call's own frames, by our joiner */
        int k = 0, done = 0;
        struct js8_join j; js8_join_init(&j);
        struct js8_msg m = { .text = "" };
        for (char *w = strtok(fl[3], " "); w && k < 16; w = strtok(NULL, " "), k++) {
            struct js8_frame f;
            snprintf(fr[k].text, sizeof fr[k].text, "%.12s", w); fr[k].i3 = (uint8_t)atoi(w + 13);
            CHECK(js8_frame_unpack(&fr[k], &f) == 0, "'%s' frame %d", fl[2], k);
            done += js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 + k }, &m);
        }
        snprintf(got, sizeof got, "%s", done == 1 ? m.text : "");
        js8_to_utf8(got, out, sizeof out);
        const char *cmd = js8_cmd_name(m.cmd);
        const bool ok = done == 1 && !m.lost && !strcmp(out, fl[5]) && !strcmp(cmd ? cmd : "", fl[4]) && !strcmp(m.from, fl[1]);
        read += ok;
        if (!ok) printf("  JS8Call's '%s': read as '%s' '%s', lost %d, for '%s' '%s'\n", fl[2], cmd ? cmd : "", out, m.lost, fl[4], fl[5]);
    }
    if (c) fclose(c);
    if (show) return;
    CHECK(n_lines == 25 && same == n_lines, "sent: %d of %d texts frame for frame as JS8Call", same, n_lines);
    CHECK(read == n_lines, "read: %d of JS8Call's %d as it reads them", read, n_lines);

    /* right, wrong, none, a letter past ASCII as JS8Call on Windows sums it, a word not on the list, and a command that has none */
    static const struct { const char *what, *cmd, *text, *shown; bool lost, blank; } R[] = {
        { "right", " MSG", "7134 6051 6-K", "7134 6051", false, false },
        { "a wrong character in the text", " MSG", "7134 6052 5KD", "7134 6052 5KD", true, false },
        { "a wrong one of the three", " MSG", "7134 6051 6-L", "7134 6051 6-L", true, false },
        { "none", " MSG", "7134 6051", "7134 6051", true, false },
        { "shorter than three", " CMD", "ON", "ON", true, false },
        { "a word that isn't on the radio's list", " MSG", "MEET AT ? 5KD", "MEET AT ? 5KD", false, true },
        { "UTF-8, as JS8Call on Linux and macOS", " MSG", "CAF\xC9 @U", "CAF\xC9", false, false },
        { "one byte a letter, as JS8Call on Windows", " MSG", "CAF\xC9 @L", "CAF\xC9", false, false },
        { "INFO has none", " INFO", "7134 6051", "7134 6051", false, false },
        { "nor has free text", " ", "7134 6051 6-K", "7134 6051 6-K", false, false },
    };
    for (size_t i = 0; i < sizeof R / sizeof *R; i++) {
        struct js8_join j; js8_join_init(&j);
        struct js8_msg m;
        struct js8_frame f = { .kind = JS8_K_DIRECTED, .i3 = JS8_I3_FIRST, .from = "K1ABC", .to = "KN4CRD", .cmd = js8_cmd_find(R[i].cmd), .num = JS8_NO_NUM };
        struct js8_frame d = { .kind = JS8_K_DATA_JSC, .i3 = JS8_I3_LAST, .blank = R[i].blank, .cmd = -99, .num = JS8_NO_NUM };
        snprintf(d.text, sizeof d.text, "%s", R[i].text);
        char *at = strchr(d.text, '@');
        if (at) { const bool u = at[1] == 'U'; at[-1] = 0; js8_check(d.text, u, at); at[-1] = ' '; }
        CHECK(js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 }, &m) == 0 && js8_join_add(&j, &d, &(struct js8_rx){ .hz = 1500, .slot = 101 }, &m) == 1, "%s: joined", R[i].what);
        CHECK(m.lost == R[i].lost && !strcmp(m.text, R[i].shown), "%s: '%s', damaged %d", R[i].what, m.text, m.lost);
        struct js8_station st;
        char reply[80];
        js8_station_init(&st, "KN4CRD", "EM73");
        st.set.autoreply = JS8_A_ACK;
        CHECK(js8_station_heard(&st, &m, 1000, reply, sizeof reply) == (m.cmd == js8_cmd_find(" MSG") && !m.lost), "%s: ACK only when it isn't damaged", R[i].what);
    }
    /* a "?" in a frame before the last one: it can't be checked, so it isn't damaged either */
    {
        struct js8_join j; js8_join_init(&j);
        struct js8_msg m;
        const struct js8_frame f = { .kind = JS8_K_DIRECTED, .i3 = JS8_I3_FIRST, .from = "K1ABC", .to = "KN4CRD", .cmd = js8_cmd_find(" MSG"), .num = JS8_NO_NUM },
            d = { .kind = JS8_K_DATA_JSC, .text = "MEET AT ? ", .blank = true, .cmd = -99, .num = JS8_NO_NUM }, e = { .kind = JS8_K_DATA_JSC, .i3 = JS8_I3_LAST, .text = "AT NINE 5KD", .cmd = -99, .num = JS8_NO_NUM };
        int done = js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 }, &m);
        done += js8_join_add(&j, &d, &(struct js8_rx){ .hz = 1500, .slot = 101 }, &m);
        done += js8_join_add(&j, &e, &(struct js8_rx){ .hz = 1500, .slot = 102 }, &m);
        CHECK(done == 1 && m.blank && !m.lost && !strcmp(m.text, "MEET AT ? AT NINE 5KD"), "a word not on the list in the middle: '%s', damaged %d", m.text, m.lost);
    }
    /* the longest text the radio takes still gets its three */
    struct js8_air a[24];
    char t[JS8_TEXT_LEN + 1] = "KN4CRD MSG ";
    while (strlen(t) + 5 < JS8_TEXT_LEN) strcat(t, "THE ");
    const int n = js8_build(JS8_NORMAL, "K1ABC", "FN20", t, a, 24);
    struct js8_join j; js8_join_init(&j);
    struct js8_msg m = { .text = "" };
    int done = 0;
    for (int i = 0; i < n; i++) { struct js8_frame f; js8_frame_unpack(&a[i], &f); done += js8_join_add(&j, &f, &(struct js8_rx){ .hz = 1500, .slot = 100 + i }, &m); }
    CHECK(n > 0 && done == 1 && !m.lost && !strncmp(m.text, "THE THE", 7) && strlen(m.text) >= strlen(t) - 12, "%zu characters: %d frames, '%s' damaged %d", strlen(t), n, m.text, m.lost);
}

/* Two stations 3 Hz apart send us a MSG each, from the joiner to the automatic ACK, with their frames as the engine gives
 * them: within 1 Hz and 30 ms of the truth, the weaker one's (and now and then the stronger one's) not read. Whatever is
 * joined of them, an ACK goes only for a text that one of them sent, whole. Its name can be the other's: when all that
 * was read of one is its first frame and all but the first of the other, no check covers the name, in JS8Call neither */
static void test_ack_near(void)
{
    const uint64_t keep = rs;
    static const char *const W[4] = { "MEET AT THE CLUB AT NINE TONIGHT", "STAY AWAY FROM THE ROAD TODAY", "BRING THE TRUCK 1945 28", "SOLAR POWER IS READY AT THE LAKE" };
    int acks = 0, wrong = 0, other = 0, kept = 0, mixed = 0, late = 0;
    rs = 0x1234567890ABCDEFull;
    for (int q = 0; q < 4000; q++) {
        struct js8_join j; js8_join_init(&j);
        struct js8_station st;
        char text[2][JS8_TEXT_LEN], reply[80];
        js8_station_init(&st, "VE1ABC", "FN84");
        st.set.autoreply = JS8_A_ACK;
        for (int k = 0; k < 2; k++) {
            snprintf(text[k], sizeof text[k], "VE1ABC MSG %s", W[rnd() % 4]);
            cr_set(k, k ? "K2DEF" : "K1ABC", text[k], k ? (int)(rnd() % 6) : 0, 1000.0 + 3.0 * k);
        }
        for (int s = 0; s < 20; s++) {
            struct js8_msg m;
            for (int o = 0; o < 3; o++) {
                const int k = s & 1 ? o : 1 - o, i = o < 2 ? s - cr[k].slot : 0;
                int r;
                if (o < 2) {
                    if (i < 0 || i >= cr[k].n || rnd() % 100 < (k ? 40u : 10u)) continue;
                    const struct js8_rx x = { .hz = (uint16_t)(cr[k].hz + (double)(rnd() % 3) - 1.0), .dt_cs = (int16_t)((int)(rnd() % 7) - 3), .slot = 700 + s, .snr = -5 };
                    r = js8_join_add(&j, &cr[k].f[i], &x, &m);
                } else r = js8_join_late(&j, 700 + s, &m);
                if (r != 1) continue;
                const int by = !strcmp(m.from, "K2DEF");
                const bool own = m.from[0] && !strcmp(m.text, strstr(text[by], " MSG ") + 5);
                const int a = js8_station_heard(&st, &m, 1000, reply, sizeof reply);
                acks += a; late += a && o == 2;
                const bool his = !strcmp(m.text, strstr(text[!by], " MSG ") + 5);
                other += a && !own && his;
                wrong += a && ((!own && !his) || strncmp(reply, by ? "K2DEF ACK" : "K1ABC ACK", 10));
                kept += m.lost;
                mixed += !m.cut && !strstr(m.text, "...") && !own;
            }
        }
    }
    printf("js8 two stations 3 Hz apart, 4000 times: %d ACKs, %d of them for a text nobody sent, %d for the other's; %d marked, %d of those with no gap and still not what was sent\n", acks, wrong, other, kept, mixed);
    CHECK(acks > 1000 && !wrong && !late && other * 200 < acks, "3 Hz apart: %d ACKs, %d for a text nobody sent, %d for the other's, %d for one given up on", acks, wrong, other, late);
    CHECK(kept > 1000 && mixed > 20, "3 Hz apart: %d marked, %d joined of both without a gap", kept, mixed);
    rs = keep;
}

/* The frames of made-up crowds and what this joiner makes of them, for the app's joiner: web/test/fixtures/js8-joins.json,
 * { frames: [[text, bits]], crowds: [{ sub, slots: [[slot, [frame, Hz, dt]...]...], msgs }] }. 24 crowds of 3 to 5 stations with
 * messages of several frames, then 276 of 2 to 7 closer together with short ones, 10 or 40 frames in 100 lost. Its bytes, to free */
static char *joins_json(size_t *size)
{
    static const char *const W[4] = { "MEET AT THE CLUB AT NINE", "STAY AWAY FROM THE ROAD TODAY", "BRING THE TRUCK 1945 28", "SOLAR POWER IS READY" };
    static const char *const S[4] = { "MEET AT NINE 1945", "THE ROAD IS CLOSED 7134", "RAIN", "READY AT THE CLUB 6051" };
    static const char *const how[4] = { "VE1ABC MSG", "VE1ABC INFO", "@ALLCALL MSG", "VE1ABC" };
    static struct js8_air seen[1000];
    int nseen = 0;
    char *body, *all;
    size_t nbody;
    const uint64_t keep = rs;
    FILE *o = open_memstream(&body, &nbody);
    rs = 0x9E3779B97F4A7C15ull;
    for (int q = 0; q < 300; q++) {
        const bool small = q >= 24;
        const enum js8_sub sub = (enum js8_sub)(q % 4);
        const int per = 86400000 / (int)js8_sub(sub)->period_ms, slots = small ? 11 : 20, base = q % 5 ? 700 : per - 3, n = small ? 2 + (int)(rnd() % 6) : 3 + q % 3;
        struct js8_join j; js8_join_init(&j); j.sub = (uint8_t)sub;
        static struct { struct js8_air a[16]; int n, slot, hz, dt, drift; } s[7];
        for (int k = 0; k < n; k++) {
            char call[JS8_CALL_LEN], text[JS8_TEXT_LEN];
            snprintf(call, sizeof call, "K%dA%cC", k, 'A' + (small ? 0 : q));
            const unsigned w = rnd() % 4, x = rnd() % 4;
            snprintf(text, sizeof text, "%s %s", how[w], small ? S[x] : W[x]);
            s[k].n = js8_build(sub, call, "FN20", text, s[k].a, 16);
            s[k].slot = (int)(rnd() % 3);
            s[k].hz = k && rnd() % 3 ? s[k - 1].hz + (small ? 0 : 3) + (int)(rnd() % (small ? 6 : 8)) : 400 + (int)(rnd() % 2200);
            s[k].dt = rnd() % 4 ? 0 : 20; s[k].drift = (int)(rnd() % 3) - 1;
        }
        char *msgs; size_t L;
        FILE *mo = open_memstream(&msgs, &L);
        bool any = false;
        struct js8_msg m;
        fprintf(o, "%s\n{\"sub\":%d,\"slots\":[", q ? "," : "", sub);
        for (int i = 0; i < slots; i++) {
            fprintf(o, "%s[%d", i ? "," : "", (base + i) % per);
            for (int c = 0; c < 2 * n; c++) {
                const int k = i & 1 ? c % n : n - 1 - c % n, f = i - s[k].slot;
                if (c < n && f >= 0 && f < s[k].n && rnd() % 100 >= (small ? q % 8 < 4 ? 10u : 40u : q & 1 ? 15u : 0u)) {
                    const struct js8_rx x = { .hz = (uint16_t)(s[k].hz + s[k].drift * f), .dt_cs = (int16_t)(s[k].dt + (int)(rnd() % 5) - 2), .slot = base + i, .snr = -5 };
                    const struct js8_air *const a = &s[k].a[f];
                    struct js8_frame fr;
                    if (js8_frame_unpack(a, &fr)) continue;
                    int z = 0;
                    while (z < nseen && (strcmp(seen[z].text, a->text) || seen[z].i3 != a->i3)) z++;
                    if (z == nseen && nseen < 1000) seen[nseen++] = *a;
                    fprintf(o, ",[%d,%d,%d]", z, x.hz, x.dt_cs);
                    if (js8_join_add(&j, &fr, &x, &m) != 1) continue;
                } else if (c < n || !js8_join_late(&j, base + i, &m)) continue;
                fprintf(mo, "%s[%d,%d,%d,%d,\"%s\",\"%s\",%d]", any ? "," : "", i, (int)(m.slot % per), m.hz, m.lost, m.from, m.text, m.cmd < 0 ? 255 : m.cmd);
                any = true;
            }
            fprintf(o, "]");
        }
        fclose(mo);
        fprintf(o, "],\"msgs\":[%s]}", msgs);
        free(msgs);
    }
    fclose(o);
    o = open_memstream(&all, size);
    fprintf(o, "{\"frames\":[");
    for (int z = 0; z < nseen; z++) fprintf(o, "%s%s[\"%s\",%d]", z ? "," : "", z % 8 ? "" : "\n", seen[z].text, seen[z].i3);
    fprintf(o, "],\n\"crowds\":[%s\n]}\n", body);
    fclose(o);
    free(body);
    rs = keep;
    return all;
}
/* that file is what this joiner makes of them today: the app's test of it (js8-joins.test.js) is then a test of both */
static void test_joins_fixture(void)
{
    size_t n, k = 0;
    char *const now = joins_json(&n);
    FILE *f = fopen("../web/test/fixtures/js8-joins.json", "r");
    CHECK(f != NULL, "no js8-joins.json");
    for (int c; f && (c = fgetc(f)) != EOF && k < n && c == (uint8_t)now[k]; k++) { }
    CHECK(f && k == n && feof(f), "web/test/fixtures/js8-joins.json isn't what the joiner makes of its crowds from byte %zu on: test_js8 --joins writes it", k);
    if (f) fclose(f);
    free(now);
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
 * decode runs past the slot's end, sliced). Ending while there is room for the next slot's rows (3.8 s of Slow, three
 * quarters of the others' slots), they wait aside and it decodes whole; past the late rule after that it is lost and
 * counted. Each slot decoded must give what it gives alone. Before the fix every second slot was dropped (decode-check-2: 20 of 40 slots on the air). */
static void test_back_to_back(void)
{
    for (int s = JS8_NORMAL; s <= JS8_SLOW; s++) {
        const struct js8_sub_info *si = js8_sub((enum js8_sub)s);
        const uint32_t N = si->period_ms * 12u, P = si->period_ms;
        const uint32_t lag[4] = { P / 20, P / 11, P / 8, s == JS8_SLOW ? P * 3 / 20 : P * 4 / 5 };   /* ms into the next slot the decode ends */
        for (int k = 0; k < 4; k++) {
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
            if (k < 3)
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

/* Frames halfway between the places that the search tries (half a symbol by half a tone), the worst
 * place: found as well as JS8Call finds them (tools/js8/rx_truth.py). And frames among steady carriers, which score as
 * Costas arrays do but are none: they must not fill the candidate list. */
static int between_grid(enum js8_sub s, float snr, int slots, int carriers)
{
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u;
    const float tone = 12000.0f / si->nsps, binw = tone / 2.0f;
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
        { JS8_SLOW, -20.0f, 5, 0, 20 }, { JS8_SLOW, -22.0f, 5, 0, 15 }, { JS8_NORMAL, -14.0f, 5, 40, 17 },
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        const int got = between_grid(c[i].s, c[i].snr, c[i].slots, c[i].carriers);
        printf("js8 between the grid %s %.0f dB, %d carriers: %d of %d\n", js8_sub(c[i].s)->name, (double)c[i].snr, c[i].carriers, got, 4 * c[i].slots);
        CHECK(got >= c[i].least, "between the grid %s: %d", js8_sub(c[i].s)->name, got);
    }
    rs = keep;
}

/* two frames in one slot, the weak one db_apart tones above the strong one (0 Hz apart is tone 0 on tone 0): slots in
 * which the weak one is read. A strong frame has to come out of the slot before one under it can be read, and one far
 * away in frequency must not cost a weak one anything (the slot is kept in 8 bits) */
static int two_frames(enum js8_sub s, float strong, float weak, float tones_up, int slots, int *first, int *bad)
{
    static uint8_t mem2[256 * 1024] __attribute__((aligned(8)));
    const struct js8_sub_info *si = js8_sub(s);
    const uint32_t N = si->period_ms * 12u;
    int got = 0;
    *first = *bad = 0;
    for (int k = 0; k < slots; k++) {
        char t[2][13];
        for (uint32_t i = 0; i < N; i++) slot_buf[i] = gauss();
        for (int q = 0; q < 2; q++) {
            const float amp = sqrtf(2.0f * powf(10.0f, (q ? weak : strong) / 10.0f) * 2500.0f / 6000.0f);
            struct js8_tx x;
            rtext(t[q]);
            js8_tx_prepare(&x, s, t[q], 0, 700.0f + (float)(rnd() % 50) + (q ? tones_up * 12000.0f / si->nsps : 0.0f), 12000, si->start_ms + rnd() % 200);
            static float b[4096];
            uint32_t o = 0, n;
            while ((n = js8_tx_fill(&x, b, 4096)) > 0) { for (uint32_t i = 0; i < n && o + i < N; i++) slot_buf[o + i] += amp * b[i]; o += n; }
        }
        struct arena a;
        struct js8_cfg c;
        arena_init(&a, mem2, sizeof mem2);
        js8_cfg_default(&c, s);
        struct js8 *e = js8_open(&a, &c, NULL);
        for (uint32_t i = 0; i < N; i += 1200) js8_feed(e, slot_buf + i, N - i < 1200 ? N - i : 1200, 10 * (int64_t)si->period_ms + i / 12);
        int n = 0;
        js8_decode(e);
        const struct js8_rx *l = js8_list(e, &n);
        for (int i = 0; i < n; i++) { if (!strcmp(l[i].text, t[1])) got++; else if (!strcmp(l[i].text, t[0])) ++*first; else ++*bad; }
        js8_close(e);
    }
    return got;
}

static void test_two_frames(void)
{
    const uint64_t keep = rs;
    static const struct { enum js8_sub s; float strong, weak, up; int slots, least; } c[] = {
        { JS8_NORMAL, 0.0f, -13.0f, 3.0f, 8, 7 }, { JS8_FAST, 0.0f, -11.0f, 3.0f, 8, 7 }, { JS8_TURBO, 0.0f, -8.0f, 3.0f, 8, 7 },
        { JS8_SLOW, -5.0f, -16.0f, 3.0f, 5, 4 },
        { JS8_NORMAL, 20.0f, -16.0f, 80.0f, 5, 5 }, { JS8_SLOW, 20.0f, -19.0f, 80.0f, 5, 5 },
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        int first, bad;
        const int got = two_frames(c[i].s, c[i].strong, c[i].weak, c[i].up, c[i].slots, &first, &bad);
        printf("js8 two frames %s, %.0f dB and %.0f dB %.0f tones up: the weak one read in %d of %d slots, the strong one in %d, wrong %d\n",
               js8_sub(c[i].s)->name, (double)c[i].strong, (double)c[i].weak, (double)c[i].up, got, c[i].slots, first, bad);
        CHECK(got >= c[i].least && first == c[i].slots && bad == 0, "two frames %s %.0f tones up: %d, %d, wrong %d", js8_sub(c[i].s)->name, (double)c[i].up, got, first, bad);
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
    if (argc > 1 && !strcmp(argv[1], "--station")) { test_station(); test_ack_whole(); test_reply_whole(); test_inbox_lost(); test_heard_late(); test_reply_to(); test_reply_limit(); test_reply_base(); printf("js8 station: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--hb")) { test_heartbeat(); printf("js8 heartbeat: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--join")) { test_messages(); test_join_places(); test_join_speeds(); test_join_band(); test_checked(false); test_ack_near(); test_joins_fixture(); printf("js8 join: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--band")) { band_table(); return 0; }   /* what a busy band loses, by its stations */
    if (argc > 1 && !strcmp(argv[1], "--checked")) { test_checked(true); return 0; }   /* our frames, for msg_ref read */
    if (argc > 1 && !strcmp(argv[1], "--joins")) { size_t n; char *const j = joins_json(&n); fwrite(j, 1, n, stdout); free(j); return 0; }
    if (argc > 1 && !strcmp(argv[1], "--first")) { test_first_word(); printf("js8 first word: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--between")) { test_between_grid(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--near")) { test_near_stations(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--two")) { test_two_frames(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--loop")) { test_radio_loop(); printf("js8: %d checks, %d failed\n", checks, fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(); for (int s = 0; s < JS8_NSUB; s++) printf("arena %s: %zu B\n", js8_sub(s)->name, high[s]); return 0; }
    test_code();
    test_modem();
    test_sliced();
    test_between_grid();
    test_two_frames();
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
    test_near_stations();
    test_join_places();
    test_join_speeds();
    test_join_band();
    test_over_air();
    test_checked(false);
    test_ack_near();
    test_joins_fixture();
    test_station();
    test_ack_whole();
    test_reply_whole();
    test_inbox_lost();
    test_heard_late();
    test_reply_to();
    test_reply_limit(); test_reply_base();
    for (int s = 0; s < JS8_NSUB; s++) {
        printf("js8 arena %s: %zu B of %zu\n", js8_sub(s)->name, high[s], sizeof mem - 2u * ARENA_GUARD_SIZE);
        CHECK(high[s] == js8_arena_want((enum js8_sub)s), "arena %s: %zu B taken, %zu by the build's check", js8_sub(s)->name, high[s], js8_arena_want((enum js8_sub)s));
    }
    printf("js8: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
