/* test_wspr: the encoder against a published vector, refused inputs, pack and
 * unpack, Fano on clean symbols, the arena, slot timing and the beacon's
 * schedule, and synthesized slots decoded in noise. --table: the decode table. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "wspr.h"
#include "fx_clock.h"

static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* WSJT-X's wsprcode output for "K1ABC FN42 37" */
static const char *k1abc =
 "3 3 0 0 2 0 0 0 1 0 2 0 1 3 1 2 2 2 1 0 0 3 2 3 1 3 3 2 2 0 2 0 0 0 3 2 0 1 2 3 2 2 0 0 2 2 3 2 1 1 0 2 3 3 2 1 0 2 2 1 "
 "3 2 1 2 2 2 0 3 3 0 3 0 3 0 1 2 1 0 2 1 2 0 3 2 1 3 2 0 0 3 3 2 3 0 3 2 2 0 3 0 2 0 2 0 1 0 2 3 0 2 1 1 1 2 3 3 0 2 3 1 "
 "2 1 2 2 2 1 3 3 2 0 0 0 0 1 0 3 2 0 1 3 2 2 2 2 2 0 2 3 3 2 3 2 3 3 2 0 0 3 1 2 2 2";

static uint8_t mem[256 * 1024 + 2 * ARENA_GUARD_SIZE];
static struct arena A;
static struct wspr_rx R;

static uint32_t rs = 0x12345678u;
static double urand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return ((double)rs + 1.0) / 4294967297.0; }
static double gauss(void) { return sqrt(-2.0 * log(urand())) * cos(6.283185307179586 * urand()); }

struct sig { const char *call, *grid; int dbm; double hz, dt, snr, ph; uint8_t sym[WSPR_SYMS]; };

/* one slot of audio from t0 (an even minute) plus start_ms, fed in 100 ms blocks */
static int run_slot(struct sig *s, int ns, int64_t t0, int start_ms, double sigma, struct wspr_hit *h, int maxh, double *secs)
{
    static float blk[1200];
    for (int i = 0; i < ns; i++) { s[i].ph = 0; if (wspr_encode(s[i].call, s[i].grid, s[i].dbm, s[i].sym)) return -1; }
    long n0 = (long)start_ms * 12, nend = (long)(WSPR_WIN_MS + 2000) * 12;
    for (long n = n0; n < nend; n += 1200) {
        for (int j = 0; j < 1200; j++) {
            double t = (double)(n + j) / WSPR_FS, x = sigma * gauss();
            for (int i = 0; i < ns; i++) {
                double ts = t - 1.0 - s[i].dt;
                if (ts < 0 || ts >= WSPR_SYMS * 8192.0 / 12000.0) continue;
                int k = (int)(ts * 12000.0 / 8192.0);
                double f = s[i].hz + (s[i].sym[k] - 1.5) * 12000.0 / 8192.0;
                double a = sqrt(2.0 * sigma * sigma * 2500.0 / 6000.0 * pow(10.0, s[i].snr / 10.0));
                s[i].ph += 6.283185307179586 * f / WSPR_FS;
                x += a * cos(s[i].ph);
            }
            blk[j] = (float)x;
        }
        if (wspr_rx_feed(&R, blk, 1200, t0 + n / 12) == WSPR_EV_FULL) {
            clock_t c = clock();
            int nh = wspr_rx_decode(&R, h, maxh);
            if (secs) *secs = (double)(clock() - c) / CLOCKS_PER_SEC;
            return nh;
        }
    }
    return -2;
}

static int found(const struct sig *s, const struct wspr_hit *h, int nh, const struct wspr_hit **m)
{
    for (int i = 0; i < nh; i++)
        if (!strcmp(h[i].call, s->call) && !strcmp(h[i].grid, s->grid) && h[i].dbm == s->dbm && fabs(h[i].hz - s->hz) < 2.0) { if (m) *m = &h[i]; return 1; }
    return 0;
}

static const char *calls[] = { "K1ABC", "VE1XYZ", "G4ABC", "JA1AB", "W9XX", "VK2DEF", "PY2ZZ", "N0Q" };
static const char *grids[] = { "FN42", "FN74", "IO91", "PM95", "EN52", "QF56", "GG66", "DM79" };
static const int dbms[] = { 37, 30, 23, 10, 0, 60, 43, 7 };

static void table(void)
{
    printf("snr_dB decoded/total snr_err dt_err_s false s_per_slot\n");
    int64_t t0 = 1800000000LL / 120 * 120 * 1000;
    double half = 99;
    double prev_snr = 0, prev_share = 0;
    for (int snr = -34; snr <= -20; snr += 2) {
        int dec = 0, tot = 0, falses = 0; double serr = 0, derr = 0, tsum = 0;
        for (int sl = 0; sl < 5; sl++) {
            struct sig s[4]; struct wspr_hit h[16]; double secs = 0;
            for (int i = 0; i < 4; i++) {
                int c = (sl * 4 + i) % 8;
                s[i] = (struct sig){ calls[c], grids[c], dbms[c], 1415.0 + 45.0 * i + 20.0 * urand(), -0.5 + 2.0 * urand(), snr, 0, {0} };
            }
            int nh = run_slot(s, 4, t0, 0, 0.05, h, 16, &secs);
            tsum += secs;
            for (int i = 0; i < 4; i++) { const struct wspr_hit *m; tot++; if (found(&s[i], h, nh, &m)) { dec++; serr += m->snr - snr; derr += fabs(m->dt - s[i].dt); } }
            for (int i = 0; i < nh; i++) { int ok = 0; for (int j = 0; j < 4; j++) if (!strcmp(h[i].call, s[j].call)) ok = 1; falses += !ok; }
        }
        double share = (double)dec / tot;
        printf("%d %d/%d %+.1f %.2f %d %.2f\n", snr, dec, tot, dec ? serr / dec : 0, dec ? derr / dec : 0, falses, tsum / 5);
        if (half > 90 && share >= 0.5 && snr > -34) half = prev_snr + (0.5 - prev_share) / (share - prev_share) * 2.0;
        prev_snr = snr; prev_share = share;
    }
    printf("50%% decoded at about %.1f dB\n", half);
}

int main(int argc, char **argv)
{
    uint8_t sym[WSPR_SYMS], data[11], back[11];
    /* the published vector */
    int nref = 0; uint8_t ref[200]; const char *p = k1abc;
    while (*p) { if (*p >= '0' && *p <= '3') ref[nref++] = (uint8_t)(*p - '0'); p++; }
    CHECK(nref == WSPR_SYMS, "reference has %d symbols", nref);
    CHECK(wspr_encode("K1ABC", "FN42", 37, sym) == WSPR_OK, "encode K1ABC");
    int diff = 0, syncd = 0;
    for (int i = 0; i < WSPR_SYMS; i++) { diff += sym[i] != ref[i]; syncd += (ref[i] & 1) != wspr_sync[i]; }
    CHECK(syncd == 0, "sync vector differs from the reference in %d", syncd);
    CHECK(diff == 0, "K1ABC FN42 37: %d symbols differ", diff);
    CHECK(wspr_encode("k1abc", "fn42", 37, sym) == WSPR_OK && !memcmp(sym, ref, WSPR_SYMS), "lower case");
    float hz[4]; wspr_tones(1500.0f, hz);
    CHECK(fabsf(hz[0] - 1497.8027f) < 0.001f && fabsf(hz[3] - 1502.1973f) < 0.001f && fabsf(hz[2] - hz[1] - 1.46484375f) < 1e-4f, "tones %f %f", hz[0], hz[3]);
    /* refused */
    const char *bad_calls[] = { "", "K1ABCDE", "K/1AB", "KAB", "K1A2", "1ABC", "K1A-B", "VE1ABCD", "KA" };
    for (unsigned i = 0; i < sizeof bad_calls / sizeof *bad_calls; i++) CHECK(wspr_encode(bad_calls[i], "FN42", 37, sym) == WSPR_BAD_CALL, "call '%s' taken", bad_calls[i]);
    const char *bad_grids[] = { "SS00", "FN4", "FN4A", "1N42", "FN421", "" };
    for (unsigned i = 0; i < sizeof bad_grids / sizeof *bad_grids; i++) CHECK(wspr_encode("K1ABC", bad_grids[i], 37, sym) == WSPR_BAD_GRID, "grid '%s' taken", bad_grids[i]);
    const int bad_p[] = { -3, 1, 5, 61, 63, 70, 38 };
    for (unsigned i = 0; i < sizeof bad_p / sizeof *bad_p; i++) CHECK(wspr_encode("K1ABC", "FN42", bad_p[i], sym) == WSPR_BAD_POWER, "power %d taken", bad_p[i]);
    /* pack, unpack, Fano on clean symbols */
    for (int c = 0; c < 8; c++) {
        char call[7], grid[5]; int dbm = -1;
        CHECK(wspr_pack(calls[c], grids[c], dbms[c], data) == WSPR_OK, "pack %s", calls[c]);
        CHECK(wspr_unpack(data, call, grid, &dbm) == 0 && !strcmp(call, calls[c]) && !strcmp(grid, grids[c]) && dbm == dbms[c], "unpack %s: %s %s %d", calls[c], call, grid, dbm);
        wspr_symbols(data, sym);
        uint8_t soft[WSPR_SYMS], work[WSPR_FANO_WORK]; int q = 0;
        for (int i = 0; i < 256 && q < WSPR_SYMS; i++) { uint8_t j = 0; for (int b = 0; b < 8; b++) j = (uint8_t)((j << 1) | ((i >> b) & 1)); if (j < WSPR_SYMS) soft[q++] = (sym[j] >> 1) ? 200 : 56; }
        uint32_t cyc = 0;
        CHECK(wspr_fano(soft, back, work, WSPR_FANO_CYC * WSPR_NBITS, &cyc) == 0 && !memcmp(back, data, 7), "fano clean %s (%u cycles)", calls[c], cyc);
    }
    /* the arena */
    CHECK(wspr_rx_bytes() <= 256 * 1024, "needs %zu B", wspr_rx_bytes());
    CHECK(arena_init(&A, mem, sizeof mem) == ARENA_OK, "arena init");
    CHECK(wspr_rx_open(&R, &A) == WSPR_OK, "open");
    CHECK(arena_claim(&A, ARENA_FT8) == ARENA_BUSY, "FT8 claim while WSPR holds it");
    CHECK(A.high_by[ARENA_WSPR] <= wspr_rx_bytes(), "high-water %zu over %zu", A.high_by[ARENA_WSPR], wspr_rx_bytes());
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(); wspr_rx_close(&R); return fail != 0; }
    /* slots and the beacon */
    int64_t m = 1800000000LL / 120 * 120 * 1000;          /* an even minute */
    CHECK(wspr_next_start(m) == m + 1000 && wspr_next_start(m + 1000) == m + 1000 && wspr_next_start(m + 1001) == m + 121000 && wspr_next_start(m - 1) == m + 1000, "next start");
    CHECK(wspr_slot_index(m + 119999) == wspr_slot_index(m) && wspr_slot_index(m + 120000) == wspr_slot_index(m) + 1, "slot index");
    struct fx_clock fc; memset(&fc, 0, sizeof fc);
    struct fx_clock_in in = { 0, 1, 0, 0, m - 5000000, 0 }; int64_t off = 0;
    uint8_t src = fx_clock_pick(&fc, &in, 5000000 - 500, &off);
    CHECK(src == FX_CLOCK_GPS && wspr_utc(5000000 - 500, off) == m - 500, "utc from GPS: src %u", src);
    struct wspr_beacon b = { 0, 0, 7 };
    CHECK(wspr_beacon_set(&b, 31, 0) == WSPR_BAD_SETTING && wspr_beacon_set(&b, 0, 101) == WSPR_BAD_SETTING, "settings refused");
    int any = 0; for (uint32_t i = 0; i < 1000; i++) any += wspr_beacon_due(&b, i);
    CHECK(any == 0, "off by default: %d", any);
    CHECK(wspr_beacon_set(&b, 5, 0) == WSPR_OK, "every 5");
    any = 0; for (uint32_t i = 0; i < 1000; i++) any += wspr_beacon_due(&b, i);
    CHECK(any == 200 && wspr_beacon_due(&b, 10) && !wspr_beacon_due(&b, 11), "every 5: %d", any);
    CHECK(wspr_beacon_set(&b, 0, 20) == WSPR_OK, "share 20");
    any = 0; for (uint32_t i = 0; i < 10000; i++) any += wspr_beacon_due(&b, i);
    CHECK(any > 1800 && any < 2200, "share 20%%: %d of 10000", any);
    CHECK(wspr_beacon_set(&b, 1, 0) == WSPR_OK, "every 1");
    struct wspr_slot sl; memset(&sl, 0, sizeof sl);
    int ev[8], k = 0;
    int64_t ts[] = { m - 300, m - 100, m + 10, m + 900, m + 1010, m + 60000, m + 120400, m + 121500 };
    for (int i = 0; i < 8; i++) ev[k++] = wspr_slot_poll(&sl, &b, ts[i]);
    CHECK(ev[0] == 0 && ev[1] == 0 && ev[2] == WSPR_SLOT_RX && ev[3] == 0 && ev[4] == WSPR_SLOT_TX && ev[5] == 0 && ev[6] == WSPR_SLOT_RX && ev[7] == WSPR_SLOT_TX,
          "slot events %d %d %d %d %d %d %d %d", ev[0], ev[1], ev[2], ev[3], ev[4], ev[5], ev[6], ev[7]);
    CHECK(wspr_slot_poll(&sl, &b, m + 121500 + 3 * WSPR_SLOT_MS) == 0, "a jump is followed, not fired");
    CHECK(wspr_beacon_set(&b, 0, 0) == WSPR_OK && wspr_slot_poll(&sl, &b, m + 5 * WSPR_SLOT_MS + 1200) == WSPR_SLOT_RX, "beacon off: no TX");
    /* decoding */
    struct wspr_hit h[16]; double secs = 0; const struct wspr_hit *mh = NULL;
    struct sig one = { "K1ABC", "FN42", 37, 1490.0, 0.0, -22.0, 0, {0} };
    int nh = run_slot(&one, 1, m, 0, 0.05, h, 16, &secs);
    CHECK(nh == 1 && found(&one, h, nh, &mh), "one at -22 dB: %d hits", nh);
    if (mh) CHECK(fabs(mh->hz - 1490.0) < 0.5 && fabs(mh->dt) < 0.3 && abs(mh->snr + 22) <= 3, "one: %.2f Hz dt %.2f snr %d", mh->hz, mh->dt, mh->snr);
    printf("one signal: %.3f s decode, %u candidates, %u Fano\n", secs, R.cand, R.fano_ok);
    struct sig four[4] = {
        { "VE1XYZ", "FN74", 30, 1420.0, -0.8, -20.0, 0, {0} }, { "G4ABC", "IO91", 23, 1455.5, 0.4, -20.0, 0, {0} },
        { "JA1AB", "PM95", 10, 1515.2, 1.6, -20.0, 0, {0} }, { "W9XX", "EN52", 0, 1582.0, 0.0, -20.0, 0, {0} } };
    nh = run_slot(four, 4, m + WSPR_SLOT_MS, 0, 0.05, h, 16, &secs);
    int got = 0; for (int i = 0; i < 4; i++) got += found(&four[i], h, nh, NULL);
    CHECK(got == 4 && nh == 4, "four at -20 dB: %d of 4, %d hits", got, nh);
    for (int i = 0; i < nh; i++) printf("  %s %s %d  %.1f Hz dt %+.2f snr %d\n", h[i].call, h[i].grid, h[i].dbm, h[i].hz, h[i].dt, h[i].snr);
    printf("four signals: %.3f s decode, %u candidates\n", secs, R.cand);
    nh = run_slot(NULL, 0, m + 2 * WSPR_SLOT_MS, 0, 0.05, h, 16, &secs);
    CHECK(nh == 0, "noise only: %d hits", nh);
    printf("noise only: %.3f s decode, %u candidates, %u Fano\n", secs, R.cand, R.fano_ok);
    one.snr = -18.0;
    nh = run_slot(&one, 1, m + 3 * WSPR_SLOT_MS, 1200, 0.05, h, 16, &secs);
    CHECK(nh == 1 && R.win_ms == m + 3 * WSPR_SLOT_MS, "audio 1.2 s late still decoded: %d", nh);
    nh = run_slot(&one, 1, m + 4 * WSPR_SLOT_MS, 2000, 0.05, h, 16, &secs);
    static float zero[1200];
    CHECK(nh == -2 && R.state == WSPR_RX_IDLE, "audio 2 s late waits for the next slot: %d", nh);
    CHECK(wspr_rx_feed(&R, zero, 1200, m + 5 * WSPR_SLOT_MS - 50) == 0 && R.state == WSPR_RX_REC && R.win_ms == m + 5 * WSPR_SLOT_MS, "then starts on it");
    wspr_rx_close(&R);
    CHECK(arena_claim(&A, ARENA_FT8) == ARENA_OK && arena_release(&A, ARENA_FT8) == ARENA_OK, "released");
    static uint8_t small[200000];
    CHECK(arena_init(&A, small, sizeof small) == ARENA_OK && wspr_rx_open(&R, &A) == WSPR_NO_ROOM && arena_claim(&A, ARENA_FT8) == ARENA_OK, "too small refused and released");
    printf("test_wspr: %d passed, %d failed; arena %zu B\n", pass, fail, wspr_rx_bytes());
    return fail != 0;
}
