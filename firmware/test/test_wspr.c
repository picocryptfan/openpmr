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
static int g_pre;              /* the caller set sym (types 2 and 3) */
static double g_drift[4];      /* Hz over the message, per signal */
static double g_bend[4];       /* Hz its drift goes and comes back, per signal: turning at the middle */
static int g_back, g_back_ms;  /* the clock goes back this many ms at 50 s, for as long as this */
static double g_fade[4];       /* 0 to 1: how deep it fades, over and over, in 9 s */

/* one slot of audio from t0 (an even minute) plus start_ms, fed in 100 ms blocks */
static int g_step, g_steps;    /* decode by wspr_rx_step: the calls it took */
static double g_slice, g_total;  /* its longest call and the whole, s */
static double g_kind[8];        /* the longest call by kind: tables, spectra, then a candidate's coarse, drift, fine, soft, Fano, hit */
/* WSPR_HITS set: every hit printed, to compare two builds' decodes */
static int show(const struct wspr_hit *h, int nh)
{
    if (getenv("WSPR_HITS")) for (int i = 0; i < nh; i++) printf("  hit %s %s %d %.2f Hz dt %+.2f snr %d drift %+.2f\n", h[i].call, h[i].grid, h[i].dbm, h[i].hz, h[i].dt, h[i].snr, h[i].drift);
    return nh;
}

static int run_slot(struct sig *s, int ns, int64_t t0, int start_ms, double sigma, struct wspr_hit *h, int maxh, double *secs)
{
    static float blk[1200];
    for (int i = 0; i < ns; i++) { s[i].ph = 0; if (!g_pre && wspr_encode(s[i].call, s[i].grid, s[i].dbm, s[i].sym)) return -1; }
    long n0 = (long)start_ms * 12, nend = (long)(WSPR_WIN_MS + 2000) * 12;
    for (long n = n0; n < nend; n += 1200) {
        for (int j = 0; j < 1200; j++) {
            double t = (double)(n + j) / WSPR_FS, x = sigma * gauss();
            for (int i = 0; i < ns; i++) {
                double ts = t - 1.0 - s[i].dt;
                if (ts < 0 || ts >= WSPR_SYMS * 8192.0 / 12000.0) continue;
                int k = (int)(ts * 12000.0 / 8192.0);
                double u = ts / (WSPR_SYMS * 8192.0 / 12000.0) - 0.5, f = s[i].hz + g_drift[i] * u + g_bend[i] * (2.0 * fabs(u) - 0.5) + (s[i].sym[k] - 1.5) * 12000.0 / 8192.0;
                double a = sqrt(2.0 * sigma * sigma * 2500.0 / 6000.0 * pow(10.0, s[i].snr / 10.0));
                a *= 1.0 + g_fade[i] * sin(0.7 * ts);
                s[i].ph += 6.283185307179586 * f / WSPR_FS;
                x += a * cos(s[i].ph);
            }
            blk[j] = (float)x;
        }
        if (wspr_rx_feed(&R, blk, 1200, t0 + n / 12 - (n >= 600000 && n < 600000 + 12L * g_back_ms ? g_back : 0)) == WSPR_EV_FULL) {
            clock_t c = clock();
            if (g_step) {
                int nh; g_steps = 0; g_slice = 0;
                memset(g_kind, 0, sizeof g_kind);
                do { int k = R.stage < 2 ? R.stage : 2 + R.q.ph; clock_t a = clock(); nh = wspr_rx_step(&R, h, maxh); double e = (double)(clock() - a) / CLOCKS_PER_SEC; if (e > g_slice) g_slice = e; if (k < 8 && e > g_kind[k]) g_kind[k] = e; g_steps++; } while (nh < 0);
                g_total = (double)(clock() - c) / CLOCKS_PER_SEC;
                return show(h, nh);
            }
            int nh = wspr_rx_decode(&R, h, maxh);
            if (secs) *secs = (double)(clock() - c) / CLOCKS_PER_SEC;
            return show(h, nh);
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

static void table(int passes, int drift)
{
    R.passes = (uint8_t)passes;
    printf("%d pass%s, drift %s\n", passes, passes > 1 ? "es" : "", drift ? "random -4 to +4 Hz" : "none");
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
                g_drift[i] = drift ? -4.0 + 8.0 * urand() : 0.0;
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
    for (int i = 0; i < 4; i++) g_drift[i] = 0;
    R.passes = 2;
}

/* --speed: what each speed setting costs in hits and takes in time, the same 16 slots of
 * 4 signals drifting -4 to +4 Hz (8 at -28 dB, 8 at -26) a setting */
static void speed(void)
{
    static const char *nm[] = { "defaults", "passes 1", "candidates 8", "drift 0", "Fano 300 a bit" };
    int64_t t0 = 1800000000LL / 120 * 120 * 1000;
    for (int v = 0; v < 5; v++) {
        R.passes = v == 1 ? 1 : 2; R.cand_max = v == 2 ? 8 : WSPR_MAX_CAND;
        R.drift_max = v == 3 ? 0 : WSPR_DRIFT_MAX; R.fano_cyc = v == 4 ? 300 : WSPR_FANO_CYC;
        rs = 0x5eedu; int dec = 0, tot = 0; double tsum = 0, tmax = 0;
        for (int sl = 0; sl < 16; sl++) {
            struct sig s[4]; struct wspr_hit h[16]; double secs = 0;
            for (int i = 0; i < 4; i++) {
                int c = (sl * 4 + i) % 8;
                s[i] = (struct sig){ calls[c], grids[c], dbms[c], 1415.0 + 45.0 * i + 20.0 * urand(), -0.5 + 2.0 * urand(), sl < 8 ? -28 : -26, 0, {0} };
                g_drift[i] = -4.0 + 8.0 * urand();
            }
            int nh = run_slot(s, 4, t0, 0, 0.05, h, 16, &secs);
            tsum += secs; if (secs > tmax) tmax = secs;
            for (int i = 0; i < 4; i++) { tot++; dec += found(&s[i], h, nh, NULL); }
        }
        printf("speed %-15s %d/%d decoded, %.0f ms a slot, %.0f at most\n", nm[v], dec, tot, tsum / 16 * 1e3, tmax * 1e3);
    }
    for (int i = 0; i < 4; i++) g_drift[i] = 0;
    R.passes = 2; R.cand_max = WSPR_MAX_CAND; R.drift_max = WSPR_DRIFT_MAX; R.fano_cyc = WSPR_FANO_CYC;
}

/* n slots of ns signals at snr, 45 Hz apart or, near set, 90 Hz apart with one near dB stronger 4 Hz above each:
 * how many of the weak ones are read, and of the strong ones; other lines counted in *wrong */
static int many(int n, int ns, double snr, double near, int *strong, int *wrong)
{
    static int64_t t = (int64_t)WSPR_SLOT_MS * 20000;
    int got = 0; *strong = 0;
    for (int sl = 0; sl < n; sl++, t += 2 * WSPR_SLOT_MS) {
        struct sig s[4]; struct wspr_hit h[16]; int right = 0;
        for (int i = 0; i < ns; i++) {
            const int c = (sl * ns + i) % 8, up = near > 0 && i % 2;
            s[i] = (struct sig){ calls[c], grids[c], dbms[c], 1415.0 + 45.0 * i + 20.0 * urand(), -0.5 + 1.5 * urand(), snr, 0, {0} };
            if (up) { s[i].hz = s[i - 1].hz + 4.0; s[i].snr = snr + near; s[i].dt = s[i - 1].dt - 0.1 + 0.2 * urand(); }
        }
        const int nh = run_slot(s, ns, t, 0, 0.05, h, 16, NULL);
        for (int i = 0; i < ns; i++) if (found(&s[i], h, nh, NULL)) { right++; if (near > 0 && i % 2) ++*strong; else got++; }
        *wrong += nh - right;
    }
    return got;
}

/* weak signals, a weak one beside a strong one, what isn't WSPR, and the cap on a slot's work */
/* four at -29 dB, one of which reads 0.18 s off when the time tries may go past 16 samples from where the search has it
 * (the only one of 110 such slots over 0.12 s: review-wspr-2) */
static void near_time(void)
{
    struct sig s[4]; struct wspr_hit h[16]; const struct wspr_hit *m;
    double worst = 0;
    int n = 0;
    rs = 0x1000u + 7919u * 62u;
    for (int i = 0; i < 4; i++) s[i] = (struct sig){ calls[i], grids[i], dbms[i], 1430.0 + 40.0 * i + 10.0 * urand(), -0.5 + urand(), -29.0, 0, {0} };
    const int nh = run_slot(s, 4, (int64_t)WSPR_SLOT_MS * 30124, 0, 1.0, h, 16, NULL);
    for (int i = 0; i < 4; i++) if (found(&s[i], h, nh, &m)) { n++; if (fabs(m->dt - s[i].dt) > worst) worst = fabs(m->dt - s[i].dt); }
    printf("test_wspr: at -29 dB %d of 4, the times within %.3f s\n", n, worst);
    CHECK(n == 4 && worst <= 0.12, "times: %d of 4, %.3f s off at most", n, worst);
}

/* the clock put back in mid-window: up to half a second the window goes on, for good or for a second only; more, it is given up */
static void clock_back(void)
{
    static const struct { int back, ms, read; } T[] = { { 30, 999000, 1 }, { 30, 1000, 1 }, { 500, 999000, 1 }, { 600, 999000, 0 }, { 3000, 999000, 0 } };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        struct sig s = { "K1ABC", "FN42", 37, 1500.0, 0.2, -20.0, 0, {0} };
        struct wspr_hit h[16];
        g_back = T[i].back; g_back_ms = T[i].ms;
        const int nh = run_slot(&s, 1, (int64_t)WSPR_SLOT_MS * (31000 + 2 * i), 0, 0.05, h, 16, NULL);
        CHECK(T[i].read ? nh == 1 && found(&s, h, nh, NULL) && fabs(h[0].dt - 0.2) < 0.1 : nh == -2, "the clock %d ms back for %d ms: %d", T[i].back, T[i].ms, nh);
    }
    g_back = g_back_ms = 0;
}

static void weak(void)
{
    int st, wrong = 0;
    rs = 0x77aau;
    int n = many(6, 4, -30.0, 0, &st, &wrong);
    printf("test_wspr: at -30 dB %d of 24 read\n", n);
    CHECK(n >= 20, "weak: at -30 dB %d of 24", n);
    /* four slots at -31 dB: 3 of 16 with three tries a candidate, 4 with every short one, 8 with the long ones too */
    static const uint8_t hard[4] = { 1, 9, 28, 39 };
    n = 0;
    for (int i = 0; i < 4; i++) { rs = 0x1000u + 7919u * (unsigned)hard[i]; n += many(1, 4, -31.0, 0, &st, &wrong); }
    printf("test_wspr: at -31 dB, slots that need the long tries: %d of 16 read\n", n);
    CHECK(n >= 7, "weak: at -31 dB %d of 16", n);
    for (int i = 0; i < 4; i++) g_bend[i] = i % 2 ? 2.0 : -1.5;   /* a drift that turns back */
    n = many(4, 4, -27.0, 0, &st, &wrong);
    for (int i = 0; i < 4; i++) g_bend[i] = 0;
    printf("test_wspr: a drift that turns back, 1.5 and 2 Hz, %d of 16\n", n);
    CHECK(n >= 15, "a drift that turns back: %d of 16", n);
    g_bend[1] = 1.5; g_bend[3] = -1.5;                /* a strong one like that goes out whole too */
    n = many(4, 4, -25.0, 12.0, &st, &wrong);
    g_bend[1] = g_bend[3] = 0;
    printf("test_wspr: 4 Hz under a strong one whose drift turns back %d of 8, the strong ones %d of 8\n", n, st);
    CHECK(n >= 6 && st == 8, "beside a strong one whose drift turns back: %d of 8, the strong ones %d", n, st);
    g_fade[1] = g_fade[3] = 0.5;                      /* the strong ones, which must go out whole all the same */
    n = many(6, 4, -26.0, 25.0, &st, &wrong);
    g_fade[1] = g_fade[3] = 0;
    printf("test_wspr: 4 Hz under one 25 dB stronger %d of 12, the strong ones %d of 12\n", n, st);
    CHECK(n >= 8 && st == 12, "beside a strong one: %d of 12, the strong ones %d", n, st);
    CHECK(wrong == 0, "weak: %d lines nobody sent", wrong);
    /* a carrier, two that key four tones with no sync in them, and one that keys two */
    struct sig j[4]; struct wspr_hit h[16];
    int most = 0, lines = 0;
    g_pre = 1;
    for (int sl = 0; sl < 4; sl++) {
        for (int i = 0; i < 4; i++) {
            j[i] = (struct sig){ "", "", 0, 1412.0 + 45.0 * i + 20.0 * urand(), 0.0, -12.0 + 5.0 * i, 0, {0} };
            for (int k = 0; k < WSPR_SYMS; k++) j[i].sym[k] = (uint8_t)(i == 0 ? 1 : i == 3 ? 3.0 * (urand() > 0.5) : 4.0 * urand() * 0.9999);
        }
        g_step = 1;
        lines += run_slot(j, 4, (int64_t)WSPR_SLOT_MS * (21000 + 2 * sl), 0, 0.05, h, 16, NULL);
        g_step = 0;
        if (g_steps > most) most = g_steps;
    }
    g_pre = 0;
    printf("test_wspr: signals that aren't WSPR: %d calls at most\n", most);
    CHECK(lines == 0, "not WSPR: %d lines", lines);
    CHECK(most <= WSPR_SLICES + 1, "a slot's work: %d calls, over %d", most, WSPR_SLICES);
    /* the cap: a slot cut short ends at it, the strongest signal read, and the next slot is whole again */
    static struct sig s4[4] = { { "K1ABC", "FN42", 37, 1450, 0.2, -12, 0, {0} }, { "VE1XYZ", "FN74", 30, 1490, -0.3, -24, 0, {0} },
                                { "G4ABC", "IO91", 23, 1530, 0.8, -25, 0, {0} }, { "JA1AB", "PM95", 10, 1570, 1.1, -26, 0, {0} } };
    g_step = 1; R.slices = 70;
    n = run_slot(s4, 4, (int64_t)WSPR_SLOT_MS * 22000, 0, 0.05, h, 16, NULL);
    CHECK(g_steps <= 71 && n >= 1 && n < 4 && found(&s4[0], h, n, NULL), "cut short at 70 calls: %d calls, %d lines", g_steps, n);
    R.slices = WSPR_SLICES;
    n = run_slot(s4, 4, (int64_t)WSPR_SLOT_MS * 22002, 0, 0.05, h, 16, NULL);
    CHECK(n == 4, "the slot after it: %d of 4", n);
    g_step = 0;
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
    if (argc > 1 && !strcmp(argv[1], "--table")) { table(1, 0); table(2, 0); table(2, 1); wspr_rx_close(&R); return fail != 0; }
    if (argc > 1 && !strcmp(argv[1], "--speed")) { speed(); wspr_rx_close(&R); return fail != 0; }
    /* slots and the beacon */
    int64_t m = 1800000000LL / 120 * 120 * 1000;          /* an even minute */
    CHECK(wspr_next_start(m) == m + 1000 && wspr_next_start(m + 1000) == m + 1000 && wspr_next_start(m + 1001) == m + 121000 && wspr_next_start(m - 1) == m + 1000, "next start");
    CHECK(wspr_slot_index(m + 119999) == wspr_slot_index(m) && wspr_slot_index(m + 120000) == wspr_slot_index(m) + 1, "slot index");
    struct fx_clock fc; memset(&fc, 0, sizeof fc);
    struct fx_clock_in in = { 0, 1, 0, 0, m - 5000000, 0, 0 }; int64_t off = 0;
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
    /* types 2 and 3: the call hash (lookup3's published vectors), hand-made vectors, refusals */
    CHECK(wspr_lookup3("", 0, 0) == 0xdeadbeefu && wspr_lookup3("", 0, 0xdeadbeefu) == 0xbd5b7ddeu, "lookup3, empty");
    CHECK(wspr_lookup3("Four score and seven years ago", 30, 0) == 0x17770551u && wspr_lookup3("Four score and seven years ago", 30, 1) == 0xcd628161u, "lookup3, Four score");
    CHECK(wspr_hash("k1abc") == wspr_hash("K1ABC") && wspr_hash("K1ABC") < 32768 && wspr_hash("K1ABC") != wspr_hash("K1ABD"), "call hash");
    uint8_t d1[11], d2[11], d3[11]; struct wspr_msg mm; char c7[7], g5[5]; int db;
#define N28(d) (((uint32_t)(d)[0] << 20) | ((uint32_t)(d)[1] << 12) | ((uint32_t)(d)[2] << 4) | (uint32_t)((d)[3] >> 4))
#define M22(d) (((uint32_t)((d)[3] & 15) << 18) | ((uint32_t)(d)[4] << 10) | ((uint32_t)(d)[5] << 2) | (uint32_t)((d)[6] >> 6))
    /* PJ4: P*37^2 + J*37 + 4 = 34932, over 32768: 2164 and the extra bit; 128 * 2164 + 37 + 1 + 1 + 64 */
    CHECK(wspr_pack("K1ABC", "FN42", 37, d1) == WSPR_OK && wspr_pack2("PJ4/K1ABC", 37, d2) == WSPR_OK && N28(d2) == N28(d1) && M22(d2) == 277095u, "type 2 PJ4/K1ABC 37: m %u", M22(d2));
    CHECK(wspr_unpack_msg(d2, &mm) == 2 && !strcmp(mm.call, "PJ4/K1ABC") && mm.dbm == 37 && !mm.grid[0] && mm.hash == wspr_hash("PJ4/K1ABC"), "type 2 back: %s %d", mm.call, mm.dbm);
    CHECK(wspr_pack2("k1abc/p", 30, d2) == WSPR_OK && M22(d2) == (60025u - 32768u) * 128 + 30 + 1 + 1 + 64 && wspr_unpack_msg(d2, &mm) == 2 && !strcmp(mm.call, "K1ABC/P"), "suffix /P: %s", mm.call);
    /* FN42AX as the call N42AXF: ((N*36 + 4)*10 + 2)*27^3 + A*27^2 + X*27 + F = 163802552 */
    CHECK(wspr_pack3("K1ABC", "FN42AX", 37, d3) == WSPR_OK && N28(d3) == 163802552u && M22(d3) == (uint32_t)wspr_hash("K1ABC") * 128 + 26, "type 3 <K1ABC> FN42AX 37: n %u", N28(d3));
    CHECK(wspr_unpack_msg(d3, &mm) == 3 && !strcmp(mm.grid, "FN42AX") && mm.dbm == 37 && mm.hash == wspr_hash("K1ABC") && !mm.call[0], "type 3 back: %s %d", mm.grid, mm.dbm);
    CHECK(wspr_unpack(d2, c7, g5, &db) == -1 && wspr_unpack(d3, c7, g5, &db) == -1 && wspr_unpack(d1, c7, g5, &db) == 0, "type 1 unpack takes type 1 only");
    CHECK(wspr_pack3("PJ4/K1ABC", "fn42", 0, d3) == WSPR_OK && wspr_unpack_msg(d3, &mm) == 3 && !strcmp(mm.grid, "FN42") && mm.dbm == 0 && mm.hash == wspr_hash("PJ4/K1ABC"), "type 3, 4-character grid: %s", mm.grid);
    static const char *cc[] = { "PJ4/K1ABC", "K1ABC/P", "K1ABC/7", "K1ABC/12", "VE1XYZ/99", "W/K1ABC", "VE/G4ABC", "3DA/JA1AB", "NYN/K1ABC", "ZZZ/W9XX" };
    static const char *g6[] = { "FN42AX", "FN74RR", "IO91WM", "PM95AA", "EN52XX", "QF56LL", "GG66BC", "DM79MN" };
    int okc = 0;
    for (int i = 0; i < 10; i++) {
        int r2 = wspr_pack2(cc[i], dbms[i % 8], d2) == WSPR_OK && wspr_unpack_msg(d2, &mm) == 2 && !strcmp(mm.call, cc[i]) && mm.dbm == dbms[i % 8];
        int r3 = wspr_pack3(cc[i], g6[i % 8], dbms[(i + 3) % 8], d3) == WSPR_OK && wspr_unpack_msg(d3, &mm) == 3 && !strcmp(mm.grid, g6[i % 8]) && mm.hash == wspr_hash(cc[i]) && mm.dbm == dbms[(i + 3) % 8];
        okc += r2 && r3;
        if (!(r2 && r3)) printf("  round trip %s: type 2 %d, type 3 %d (%s)\n", cc[i], r2, r3, mm.call);
    }
    CHECK(okc == 10, "types 2 and 3 there and back: %d of 10", okc);
    static const char *bad2[] = { "K1ABC", "K1ABC/", "/K1ABC", "ABCD/K1ABC", "K1ABC/PP", "K1ABC/05", "PJ4/K1ABC/P", "PJ4/K1ABC!", "PJ4/KABC", "P-4/K1ABC", "", NULL };
    int nb2 = 0; for (int i = 0; i < 12; i++) nb2 += wspr_pack2(bad2[i], 37, d2) == WSPR_BAD_CALL;
    CHECK(nb2 == 12 && wspr_pack2("PJ4/K1ABC", 38, d2) == WSPR_BAD_POWER, "type 2 refuses %d of 12 calls", nb2);
    CHECK(wspr_pack3("K1ABC", "FN42A", 37, d3) == WSPR_BAD_GRID && wspr_pack3("K1ABC", "FN42AY", 37, d3) == WSPR_BAD_GRID && wspr_pack3("K1ABC", "SN42AX", 37, d3) == WSPR_BAD_GRID
          && wspr_pack3("K1ABC", NULL, 37, d3) == WSPR_BAD_GRID && wspr_pack3("K1ABC/PP", "FN42", 37, d3) == WSPR_BAD_CALL && wspr_pack3("K1ABC", "FN42AX", 61, d3) == WSPR_BAD_POWER, "type 3 refusals");
    /* the hash table: 40 calls into 32 entries, the last 32 named */
    struct wspr_calls ct; memset(&ct, 0, sizeof ct); char nm[12]; int okt = 0;
    for (int i = 0; i < 40; i++) { snprintf(nm, sizeof nm, "K%dA%c%c", i % 10, 'A' + i / 10, 'A' + i % 26); wspr_calls_add(&ct, nm); }
    wspr_calls_add(&ct, "K9ADN");                          /* already there: no entry used */
    for (int i = 0; i < 40; i++) {
        snprintf(nm, sizeof nm, "K%dA%c%c", i % 10, 'A' + i / 10, 'A' + i % 26);
        const char *f = wspr_calls_find(&ct, wspr_hash(nm));
        okt += i >= 8 ? (f && !strcmp(f, nm)) : !f;
    }
    CHECK(okt == 40, "hash table keeps the last %d: %d of 40 right, %zu B", WSPR_CALLS_N, okt, sizeof ct);
    /* the beacon's messages */
    struct wspr_bmsg bm; memset(&bm, 0, sizeof bm);
    CHECK(wspr_bmsg_next(&bm) == NULL && wspr_bmsg_set(&bm, "PJ4/K1ABC", "FN42AX", 37) == WSPR_OK && bm.n == 2, "compound beacon set");
    const uint8_t *x1 = wspr_bmsg_next(&bm), *x2 = wspr_bmsg_next(&bm), *x3 = wspr_bmsg_next(&bm);
    CHECK(wspr_unpack_msg(x1, &mm) == 2 && wspr_unpack_msg(x2, &mm) == 3 && !strcmp(mm.grid, "FN42AX") && x3 == x1, "compound call: type 2 then 3, alternating");
    CHECK(wspr_bmsg_set(&bm, "K1ABC", "FN42AX", 37) == WSPR_OK && bm.n == 2 && wspr_unpack_msg(wspr_bmsg_next(&bm), &mm) == 1 && !strcmp(mm.grid, "FN42")
          && wspr_unpack_msg(wspr_bmsg_next(&bm), &mm) == 3 && !strcmp(mm.grid, "FN42AX"), "6-character grid: type 1 then 3");
    CHECK(wspr_bmsg_set(&bm, "K1ABC", "FN42", 37) == WSPR_OK && bm.n == 1 && wspr_unpack_msg(wspr_bmsg_next(&bm), &mm) == 1 && wspr_unpack_msg(wspr_bmsg_next(&bm), &mm) == 1, "plain: type 1 each time");
    CHECK(wspr_bmsg_set(&bm, "K1ABC", "FN4", 37) == WSPR_BAD_GRID && wspr_bmsg_set(&bm, "K1ABC/PP", "FN42", 37) == WSPR_BAD_CALL && wspr_bmsg_set(&bm, "K1ABC", "FN42", 38) == WSPR_BAD_POWER && bm.n == 1,
          "beacon refusals keep the last");
    /* over the air: type 2, then type 3 named from it; one never heard is <...> */
    g_pre = 1;
    struct sig t2 = { "PJ4/K1ABC", "", 37, 1470.0, 0.3, -22.0, 0, {0} };
    wspr_pack2("PJ4/K1ABC", 37, d2); wspr_symbols(d2, t2.sym);
    nh = run_slot(&t2, 1, m + 6 * WSPR_SLOT_MS, 0, 0.05, h, 16, &secs); mh = NULL;
    CHECK(nh == 1 && found(&t2, h, nh, &mh) && mh->type == 2, "type 2 over the air: %d hits, %s", nh, nh > 0 ? h[0].call : "");
    struct sig t3[2] = { { "<PJ4/K1ABC>", "FN42AX", 37, 1450.0, 0.0, -22.0, 0, {0} }, { "<...>", "IO91WM", 23, 1540.0, 0.5, -22.0, 0, {0} } };
    wspr_pack3("PJ4/K1ABC", "FN42AX", 37, d3); wspr_symbols(d3, t3[0].sym);
    wspr_pack3("G9ZZZ", "IO91WM", 23, d3); wspr_symbols(d3, t3[1].sym);
    nh = run_slot(t3, 2, m + 7 * WSPR_SLOT_MS, 0, 0.05, h, 16, &secs);
    CHECK(nh == 2 && found(&t3[0], h, nh, NULL) && found(&t3[1], h, nh, NULL), "type 3 named from the hash, unknown <...>: %d hits, %s %s", nh, nh > 0 ? h[0].call : "", nh > 1 ? h[1].call : "");
    g_pre = 0;
    /* drift: four signals -4 to +4 Hz over the message */
    struct sig dr4[4] = { { "VE1XYZ", "FN74", 30, 1420.0, 0.2, -22.0, 0, {0} }, { "G4ABC", "IO91", 23, 1465.0, 0.4, -22.0, 0, {0} },
        { "JA1AB", "PM95", 10, 1515.0, 1.0, -22.0, 0, {0} }, { "W9XX", "EN52", 0, 1570.0, -0.3, -22.0, 0, {0} } };
    const double dv[4] = { -4.0, -1.5, 2.5, 4.0 };
    for (int i = 0; i < 4; i++) g_drift[i] = dv[i];
    nh = run_slot(dr4, 4, m + 8 * WSPR_SLOT_MS, 0, 0.05, h, 16, &secs);
    got = 0; int dok = 0;
    for (int i = 0; i < 4; i++) if (found(&dr4[i], h, nh, &mh)) { got++; dok += fabs(mh->drift - dv[i]) <= 0.75; printf("  drift %+.1f Hz: found %+.2f\n", dv[i], mh->drift); }
    CHECK(got == 4 && dok == 4 && nh == 4, "drifting -4 to +4 Hz at -22 dB: %d of 4, %d drifts within 0.75 Hz", got, dok);
    printf("four drifting: %.3f s decode\n", secs);
    for (int i = 0; i < 4; i++) g_drift[i] = 0;
    /* the second pass: a weaker signal 4 Hz from a strong one */
    struct sig pr[2] = { { "K1ABC", "FN42", 37, 1500.0, 0.0, -14.0, 0, {0} }, { "VK2DEF", "QF56", 60, 1504.0, 0.6, -24.0, 0, {0} } };
    int got2[2] = { 0, 0 };
    for (int p = 1; p <= 2; p++) {
        R.passes = (uint8_t)p; rs = 0x2468aceu;
        nh = run_slot(pr, 2, m + (8 + p) * WSPR_SLOT_MS, 0, 0.05, h, 16, &secs);
        got2[p - 1] = found(&pr[0], h, nh, NULL) + found(&pr[1], h, nh, NULL);
        printf("  close pair, %d pass%s: %d of 2, %.3f s\n", p, p > 1 ? "es" : "", got2[p - 1], secs);
    }
    CHECK(got2[1] == 2, "second pass: both of a close pair (one pass: %d of 2)", got2[0]);
    {   /* the sliced decode: the same hits as one call, no slice past the WSPR_SLICE_ counts */
        static struct sig ss[4] = { { "K1ABC", "FN42", 37, 1450, 0.2, -22, 0, {0} }, { "VE1XYZ", "FN74", 30, 1490, -0.3, -24, 0, {0} },
                                    { "G4ABC", "IO91", 23, 1530, 0.8, -20, 0, {0} }, { "JA1AB", "PM95", 10, 1570, 1.1, -26, 0, {0} } };
        struct wspr_hit h1[16], h2[16];
        const int64_t t0 = (int64_t)WSPR_SLOT_MS * 9000;
        R.passes = WSPR_PASSES; rs = 0x1357u; g_step = 0;
        int n1 = run_slot(ss, 4, t0, 0, 1.0, h1, 16, NULL);
        rs = 0x1357u; g_step = 1;
        int n2 = run_slot(ss, 4, t0 + 2 * WSPR_SLOT_MS, 0, 1.0, h2, 16, NULL);
        g_step = 0;
        int same = n1 == n2 && n1 == 4;
        for (int i = 0; same && i < n1; i++) same = !strcmp(h1[i].call, h2[i].call) && h1[i].hz == h2[i].hz && h1[i].snr == h2[i].snr && h1[i].dt == h2[i].dt;
        CHECK(same, "sliced decode: %d and %d hits alike %d", n1, n2, same);
        CHECK(g_steps >= (int)R.cand + 2, "sliced decode: %d calls for %u candidates", g_steps, R.cand);
        CHECK(R.most[0] && R.most[0] <= WSPR_SLICE_FFT, "sliced decode: at most %u spectra a slice (%u)", WSPR_SLICE_FFT, R.most[0]);
        CHECK(R.most[1] && R.most[1] <= WSPR_SLICE_COLS, "sliced decode: at most %u coarse columns a slice (%u)", WSPR_SLICE_COLS, R.most[1]);
        CHECK(R.most[2] && R.most[2] <= WSPR_SLICE_FINE, "sliced decode: at most %u fine trials a slice (%u)", WSPR_SLICE_FINE, R.most[2]);
        CHECK(R.most[3] && R.most[3] <= WSPR_SLICE_FANO, "sliced decode: at most %u Fano cycles a slice (%u)", WSPR_SLICE_FANO, R.most[3]);
        printf("test_wspr: sliced decode %d calls, the longest %.1f ms of %.1f ms; by kind", g_steps, g_slice * 1e3, g_total * 1e3);
        for (int k = 0; k < 8; k++) printf(" %.2f", g_kind[k] * 1e3);
        printf(" ms\n");
    }
    {   /* the speed settings take effect (passes: the close pair above) */
        static struct sig s4[4] = { { "K1ABC", "FN42", 37, 1450, 0.2, -22, 0, {0} }, { "VE1XYZ", "FN74", 30, 1490, -0.3, -24, 0, {0} },
                                    { "G4ABC", "IO91", 23, 1530, 0.8, -20, 0, {0} }, { "JA1AB", "PM95", 10, 1570, 1.1, -26, 0, {0} } };
        struct wspr_hit hh[16]; const struct wspr_hit *mm = NULL;
        const int64_t t1 = (int64_t)WSPR_SLOT_MS * 9100;
        CHECK(R.cand_max == WSPR_MAX_CAND && R.drift_max == WSPR_DRIFT_MAX && R.fano_cyc == WSPR_FANO_CYC && R.passes == WSPR_PASSES && R.slices == WSPR_SLICES, "speed: defaults");
        R.passes = 1; R.cand_max = 1; rs = 0x1357u;
        int n = run_slot(s4, 4, t1, 0, 1.0, hh, 16, NULL);
        CHECK(R.cand == 1 && n == 1, "speed: 1 candidate a pass: %u tried, %d hits", R.cand, n);
        for (int i = 0; i < 4; i++) s4[i].snr -= 4;           /* weak enough that Fano has to look back */
        R.cand_max = WSPR_MAX_CAND; rs = 0x1357u;
        n = run_slot(s4, 4, t1 + 2 * WSPR_SLOT_MS, 0, 1.0, hh, 16, NULL);
        uint32_t ok = R.fano_ok, tried = R.cand, cyc = R.most[3];
        R.fano_cyc = 1; rs = 0x1357u;
        n = run_slot(s4, 4, t1 + 4 * WSPR_SLOT_MS, 0, 1.0, hh, 16, NULL);
        /* the work itself, as how many are read hangs on the noise: the long tries take ten times the setting, one cycle to see it's up */
        CHECK(ok == 4 && R.cand == tried && cyc > 10 * WSPR_NBITS + 1 && R.most[3] <= 10 * WSPR_NBITS + 1, "speed: 1 Fano cycle a bit: %u cycles a call at most, %u at %u; %u and %u read", R.most[3], cyc, WSPR_FANO_CYC, R.fano_ok, ok);
        R.fano_cyc = WSPR_FANO_CYC; R.passes = WSPR_PASSES;
        struct sig dsig = { "W9XX", "EN52", 0, 1520.0, 0.3, -22.0, 0, {0} };
        g_drift[0] = 4.0;
        n = run_slot(&dsig, 1, t1 + 6 * WSPR_SLOT_MS, 0, 0.05, hh, 16, NULL);
        int f4 = found(&dsig, hh, n, &mm) && fabsf(mm->drift - 4.0f) < 0.01f;
        R.drift_max = 0;
        n = run_slot(&dsig, 1, t1 + 8 * WSPR_SLOT_MS, 0, 0.05, hh, 16, NULL);
        int f0 = found(&dsig, hh, n, &mm);
        CHECK(f4 && (!f0 || fabsf(mm->drift) <= 0.75f), "speed: drift 0 Hz finds no 4 Hz drift (default %d; at 0: found %d, %+.2f Hz)", f4, f0, f0 ? mm->drift : 0.0f);
        R.drift_max = WSPR_DRIFT_MAX; g_drift[0] = 0;
    }
    weak();
    near_time();
    clock_back();
    wspr_rx_close(&R);
    CHECK(arena_claim(&A, ARENA_FT8) == ARENA_OK && arena_release(&A, ARENA_FT8) == ARENA_OK, "released");
    static uint8_t small[200000];
    CHECK(arena_init(&A, small, sizeof small) == ARENA_OK && wspr_rx_open(&R, &A) == WSPR_NO_ROOM && arena_claim(&A, ARENA_FT8) == ARENA_OK, "too small refused and released");
    printf("test_wspr: %d passed, %d failed; arena %zu B\n", pass, fail, wspr_rx_bytes());
    return fail != 0;
}
