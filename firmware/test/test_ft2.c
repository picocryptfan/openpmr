/* SPDX-License-Identifier: GPL-3.0-or-later
 * FT2 (firmware/ft2) on the host: the frame against POTACAT's encoder
 * (third_party/ft2), each way decoded by the other side's decoder, the message
 * set, time and frequency offsets, the 48 kHz feed, and decodes at SNR steps
 * in AWGN. --table prints the SNR table for ours and POTACAT's decoder. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "arena.h"
#include "ft2.h"
#include "ft8/encode.h"
#include "ft8/message.h"
#include "ft8/constants.h"

/* POTACAT lib/ft2 (third_party/ft2) */
int ft2_exec_encode(char *message, float frequency, float *signal);
void ft2_exec_decode(float *signal, int num_samples, char *results);

#define M_PI_D 3.14159265358979323846
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SLOT_N  (FT2_PERIOD_MS * 12)          /* 45 600 samples at 12 kHz */
#define REF_N   30240                         /* POTACAT's FT2_TX_SAMPLES */
static float slot_buf[SLOT_N * 4];
static float ref_buf[REF_N];
static uint8_t mem[160 * 1024];
static struct arena A;
static char their_out[4096];

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static double urand(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return ((rng >> 11) + 0.5) / 9007199254740992.0; }
static float gauss(void) { return (float)(sqrt(-2.0 * log(urand())) * cos(2.0 * M_PI_D * urand())); }

/* noise of sigma 0.05 over 0..rate/2, and amplitude for snr dB in 2500 Hz */
#define SIGMA 0.05f
static float amp_for(float snr, uint32_t rate) { return sqrtf(2.0f * powf(10.0f, snr / 10.0f) * SIGMA * SIGMA * 2500.0f / (rate / 2.0f)); }

/* the slot: noise (when snr < 99), our FT2 send of text at hz starting t0 s in */
static int make_slot(const char *text, float hz, float t0, float snr, uint32_t rate)
{
    const uint32_t n = SLOT_N * (rate / 12000u);
    struct fx_tx t;
    if (ft2_tx_prepare(&t, text, hz, rate, (uint32_t)(t0 * 1000.0f + 0.5f))) return -1;
    const float a = snr < 99.0f ? amp_for(snr, rate) : 0.5f;
    for (uint32_t i = 0; i < n; i++) slot_buf[i] = snr < 99.0f ? SIGMA * gauss() : 0.0f;
    float tmp[512];
    uint32_t pos = 0, got;
    while ((got = fx_tx_fill(&t, tmp, 512)) > 0)
        for (uint32_t i = 0; i < got && pos < n; i++) slot_buf[pos++] += a * tmp[i];
    return 0;
}

/* feeds slot 100 and the start of 101 in 10 ms pieces, decodes; the count */
static int run_slot(struct ft2 *e, uint32_t rate)
{
    const uint32_t n = SLOT_N * (rate / 12000u), step = rate / 100u;
    static int64_t next = 100;                /* a new slot each run: a slot is decoded once */
    const int64_t t0 = next++ * FT2_PERIOD_MS;
    for (uint32_t i = 0; i < n; i += step) ft2_feed(e, slot_buf + i, step, t0 + i * 1000LL / rate);
    if (!(ft2_poll(e, t0 + FT2_PERIOD_MS, NULL) & FX_EV_DECODE)) return -1;
    return ft2_decode(e);
}

/* slot_buf fed as a new slot, as run_slot, without its decode: true once it waits for one */
static bool feed_slot(struct ft2 *e, uint32_t rate)
{
    const uint32_t n = SLOT_N * (rate / 12000u), step = rate / 100u;
    static int64_t next = 5000;
    const int64_t t0 = next++ * FT2_PERIOD_MS;
    for (uint32_t i = 0; i < n; i += step) ft2_feed(e, slot_buf + i, step, t0 + i * 1000LL / rate);
    return (ft2_poll(e, t0 + FT2_PERIOD_MS, NULL) & FX_EV_DECODE) != 0;
}

static struct ft2 *open12(uint32_t rate)
{
    struct ft2_cfg c;
    enum arena_rc rc;
    ft2_cfg_default(&c, rate);
    struct ft2 *e = ft2_open(&A, &c, &rc);
    CHECK(e != NULL);
    return e;
}

static const struct fx_decode *find(struct ft2 *e, const char *text)
{
    int n;
    const struct fx_decode *l = ft2_list(e, &n);
    for (int i = 0; i < n; i++) if (strcmp(l[i].text, text) == 0) return &l[i];
    return NULL;
}

/* the strongest of the four tones in the middle half of each symbol */
static void tones_of(const float *x, float f0, uint8_t *out)
{
    for (int k = 0; k < FT4_NN; k++) {
        float best = -1.0f;
        for (int t = 0; t < 4; t++) {
            float re = 0, im = 0, w = 2.0f * (float)M_PI_D * (f0 + t * 12000.0f / FT2_NSPS) / 12000.0f;
            for (int j = FT2_NSPS / 4; j < 3 * FT2_NSPS / 4; j++) {
                re += x[k * FT2_NSPS + j] * cosf(w * j); im += x[k * FT2_NSPS + j] * sinf(w * j);
            }
            if (re * re + im * im > best) { best = re * re + im * im; out[k] = (uint8_t)t; }
        }
    }
}

/* FT2's frame is FT4's tones at 288 samples a symbol: POTACAT's waveform and ours */
static void test_frame(void)
{
    ftx_message_t m;
    ftx_message_init(&m);
    CHECK(ftx_message_encode(&m, NULL, "CQ K1ABC FN42") == FTX_MESSAGE_RC_OK);
    uint8_t want[FT4_NN], theirs[FT4_NN], ours[FT4_NN];
    ft4_encode(m.payload, want);
    char msg[] = "CQ K1ABC FN42";
    CHECK(ft2_exec_encode(msg, 1000.0f, ref_buf) == 0);
    tones_of(ref_buf, 1000.0f, theirs);
    CHECK(make_slot("CQ K1ABC FN42", 1000.0f, 0.0f, 100.0f, 12000) == 0);
    tones_of(slot_buf, 1000.0f, ours);
    int dt = 0, do_ = 0;
    for (int k = 0; k < FT4_NN; k++) { dt += theirs[k] != want[k]; do_ += ours[k] != want[k]; }
    printf("frame: %d of %d tones differ from FT4's in POTACAT's waveform, %d in ours\n", dt, FT4_NN, do_);
    CHECK(dt == 0);
    CHECK(do_ == 0);
}

/* each side's signal through the other side's decoder */
static void test_cross(void)
{
    struct ft2 *e = open12(12000);
    char msg[] = "K1ABC W9XYZ R-07";
    CHECK(ft2_exec_encode(msg, 1500.0f, ref_buf) == 0);
    for (int i = 0; i < REF_N; i++) slot_buf[6000 + i] = 0.5f * ref_buf[i] + SIGMA * gauss();
    for (int i = 0; i < 6000; i++) slot_buf[i] = SIGMA * gauss();
    for (int i = 6000 + REF_N; i < (int)SLOT_N; i++) slot_buf[i] = SIGMA * gauss();
    CHECK(run_slot(e, 12000) >= 1);
    CHECK(find(e, "K1ABC W9XYZ R-07") != NULL);
    ft2_close(e);
    CHECK(make_slot("W9XYZ K1ABC RR73", 1200.0f, 0.3f, 0.0f, 12000) == 0);
    ft2_exec_decode(slot_buf, SLOT_N, their_out);
    CHECK(strstr(their_out, ",W9XYZ K1ABC RR73\n") != NULL);
    printf("cross: POTACAT's decoder gave: %.*s", 60, their_out);
}

static const char *msgs[] = {
    "CQ K1ABC FN42", "CQ K1ABC/R FN42", "K1ABC W9XYZ EN37", "W9XYZ K1ABC -12", "K1ABC W9XYZ R-07",
    "W9XYZ K1ABC RRR", "K1ABC W9XYZ RR73", "W9XYZ K1ABC 73", "W9XYZ K1ABC R+05",
};
/* not in the set: free text ("TNX BOB 73 GL" lists as "<...> <...> 73") and
 * "CQ 123 K1ABC FN42" (lists as "CQ 123 +00") and "CQ PJ4/K1ABC" (lists as
 * "CQ <...> "): ft8_lib 2.0's message code,
 * the same for FT8 and FT4 (docs/reports/ft2-core.md) */

/* the message set, each at its own frequency and start, -6 dB */
static void test_messages(void)
{
    struct ft2 *e = open12(12000);
    for (unsigned i = 0; i < sizeof msgs / sizeof msgs[0]; i++) {
        const float hz = 400.0f + 250.0f * i, t0 = 0.1f * i;
        CHECK(make_slot(msgs[i], hz, t0, -6.0f, 12000) == 0);
        CHECK(run_slot(e, 12000) >= 1);
        const struct fx_decode *d = find(e, msgs[i]);
        CHECK(d != NULL);
        if (!d) { int n; const struct fx_decode *l = ft2_list(e, &n); printf("  not decoded: %s (listed %d: '%s')\n", msgs[i], n, n ? l[0].text : ""); continue; }
        CHECK(fabsf(d->hz - hz) <= 11.0f);
        CHECK(abs(d->dt_cs - (int)lrintf(t0 * 100.0f)) <= 3);
    }
    const struct fx_decode *d = NULL;
    CHECK(make_slot("CQ K1ABC FN42", 1000.0f, 0.2f, -6.0f, 12000) == 0 && run_slot(e, 12000) >= 1);
    CHECK((d = find(e, "CQ K1ABC FN42")) != NULL && d->kind == FX_K_CQ && strcmp(d->call_de, "K1ABC") == 0 && strcmp(d->grid, "FN42") == 0);
    CHECK(ft2_tx_prepare(ft2_txbuf(e), "THIS IS NOT A MESSAGE AT ALL", 1000.0f, 12000, 0) == -1);
    printf("messages: %u, arena %zu bytes\n", (unsigned)(sizeof msgs / sizeof msgs[0]), ft2_arena_used(e));
    ft2_close(e);
}

/* the 48 kHz feed, and a frame late in the slot (1.2 s in) */
static void test_rate_and_late(void)
{
    struct ft2 *e;
    struct ft2_cfg c;
    enum arena_rc rc;
    ft2_cfg_default(&c, 48000);
    CHECK((e = ft2_open(&A, &c, &rc)) != NULL);
    CHECK(make_slot("CQ K1ABC FN42", 2100.0f, 0.5f, -6.0f, 48000) == 0);
    CHECK(run_slot(e, 48000) >= 1 && find(e, "CQ K1ABC FN42") != NULL);
    ft2_close(e);
    e = open12(12000);
    CHECK(make_slot("W9XYZ K1ABC 73", 800.0f, 1.2f, -6.0f, 12000) == 0);
    CHECK(run_slot(e, 12000) >= 1 && find(e, "W9XYZ K1ABC 73") != NULL);
    ft2_close(e);
}

/* decodes out of trials at each SNR: ours always, POTACAT's with theirs set */
static void snr_step(struct ft2 *e, float snr, int trials, bool theirs, int *ok, int *ok_ref, float *snr_mean)
{
    *ok = *ok_ref = 0;
    float sum = 0.0f;
    for (int i = 0; i < trials; i++) {
        const float hz = 300.0f + 2300.0f * (float)urand(), t0 = 0.05f + 1.0f * (float)urand();
        const char *text = msgs[i % 8];
        make_slot(text, hz, t0, snr, 12000);
        if (theirs) {
            char want[64];
            snprintf(want, sizeof want, ",%s\n", text);
            ft2_exec_decode(slot_buf, SLOT_N, their_out);
            *ok_ref += strstr(their_out, want) != NULL;
        }
        run_slot(e, 12000);
        const struct fx_decode *d = find(e, text);
        if (d) { (*ok)++; sum += d->snr; }
    }
    *snr_mean = *ok ? sum / *ok : NAN;
}

static void test_snr(bool table)
{
    struct ft2 *e = open12(12000);
    int ok, ok_ref;
    float est;
    if (table) {
        printf("SNR (dB, 2500 Hz) | ours | POTACAT's | our SNR estimate (mean)\n");
        for (float s = -20.0f; s <= -4.0f; s += 2.0f) {
            snr_step(e, s, 10, true, &ok, &ok_ref, &est);
            printf("%5.0f | %2d/10 | %2d/10 | %5.1f\n", s, ok, ok_ref, est);
        }
    }
    snr_step(e, -8.0f, 10, false, &ok, &ok_ref, &est);
    printf("snr -8 dB: %d/10, estimate %.1f\n", ok, est);
    CHECK(ok == 10);
    CHECK(fabsf(est + 8.0f) <= 3.0f);
    snr_step(e, -24.0f, 10, false, &ok, &ok_ref, &est);
    CHECK(ok == 0);
    ft2_close(e);
}

/* the radio's slices (ft2-radio): the same list as the whole decode; the search FT2_SEARCH_ROWS rows a call */
static void test_sliced(void)
{
    struct ft2 *e = open12(12000);
    CHECK(make_slot("CQ K1ABC FN42", 1000.0f, 0.2f, -6.0f, 12000) == 0);
    CHECK(feed_slot(e, 12000));
    const int whole = ft2_decode(e);
    int nw;
    const struct fx_decode *lw = ft2_list(e, &nw);
    static struct fx_decode keep[FX_MAX_DECODES];
    memcpy(keep, lw, sizeof keep[0] * (size_t)nw);
    CHECK(whole >= 1 && find(e, "CQ K1ABC FN42") != NULL);
    int r, calls = 0;
    CHECK(feed_slot(e, 12000));
    while ((r = ft2_decode_step(e, 1 << 30)) == FX_DECODE_MORE) calls++;
    printf("test_sliced: %d search slices\n", calls);
    CHECK(calls >= 60 && calls <= 80);       /* 2 x 2 subs x 74 time offsets (3.8 s of 24 ms blocks), 4 a call */
    CHECK(r == whole);
    const int search = calls;
    calls = 0;
    CHECK(feed_slot(e, 12000));
    while ((r = ft2_decode_step(e, 1)) == FX_DECODE_MORE) calls++;
    CHECK(r == whole);
    CHECK(calls > search + 1);               /* the candidates one a call after the search */
    int n1;
    const struct fx_decode *l1 = ft2_list(e, &n1);
    CHECK(n1 == nw);
    for (int i = 0; i < n1 && i < nw; i++)
        CHECK(strcmp(l1[i].text, keep[i].text) == 0 && l1[i].hz == keep[i].hz && l1[i].dt_cs == keep[i].dt_cs);
    CHECK(ft2_decode_step(e, 1) == -1);      /* nothing waits */
    ft2_close(e);
}

/* the cycle clock: POTACAT's 3.8 s cycles from the epoch, from the time of day and the date */
static void test_clock(void)
{
    CHECK(ft2_days_from_civil(1970, 1, 1) == 0);
    CHECK(ft2_days_from_civil(2000, 1, 1) == 10957);
    CHECK(ft2_days_from_civil(2000, 3, 1) == 11017);
    CHECK(ft2_days_from_civil(2026, 12, 15) == 20802);
    CHECK(ft2_day_phase_ms(0, FT2_PERIOD_MS) == 0 && ft2_day_phase_ms(1, FT2_PERIOD_MS) == 3200u);
    CHECK(ft2_day_phase_ms(19, FT2_PERIOD_MS) == 0);   /* 19 days: a whole number of cycles */
    for (int64_t d = 20802; d < 20802 + 3; d++)
        for (int64_t t = 0; t < 86400000; t += 7777777) {
            const int64_t epoch = d * 86400000LL + t;
            CHECK(ft2_ms_into(FT2_PERIOD_MS, t + ft2_day_phase_ms(d, FT2_PERIOD_MS)) == (int32_t)(epoch % 3800));
        }
    /* the date for each clock across UTC midnight (ft2_days_near): the RTC latched its date d with a time of day
     * that runs on past midnight, or latched again after it; the link's or GPS's time of day is 2.5 s ahead or behind
     * and wrapped (or not) on its own. Each must give the epoch's true phase, d's or d+1's as its clock says. */
    const int64_t D = 86400000, d0 = 20805;
    for (int64_t true_ms = D - 9000; true_ms < D + 9000; true_ms += 500)        /* from d0's midnight */
        for (int skew = -2500; skew <= 2500; skew += 2500)                     /* 0: the RTC itself */
            for (int latch = 0; latch < 2; latch++)                          /* RTC date from before or after */
                for (int wrap = 0; wrap < 2; wrap++) {                       /* the source wrapped at its midnight */
                    const int64_t rd = latch && true_ms >= D ? d0 + 1 : d0, rtod = d0 * D + true_ms - rd * D;
                    int64_t stod = true_ms + skew;
                    if (wrap && stod >= D) stod -= D;
                    const int64_t days = ft2_days_near(rd, rtod, stod), want = (d0 * D + true_ms + skew) % 3800;
                    CHECK(ft2_ms_into(FT2_PERIOD_MS, stod + ft2_day_phase_ms(days, FT2_PERIOD_MS)) == (int32_t)want);
                }
    /* even and odd at each midnight, 2025 to 2034: each side's slot has the epoch slot's parity (no flip in a run) */
    int flips = 0;
    for (int64_t d = 20089; d < 20089 + 3653; d++)
        for (int side = 0; side < 2; side++) {
            const int64_t day = d + side, tod = side ? 0 : D - 1, epoch = day * D + tod;
            if (((tod + ft2_date_phase_ms(day)) / 3800 - epoch / 3800) & 1) flips++;
            if (ft2_ms_into(FT2_PERIOD_MS, tod + ft2_date_phase_ms(day)) != (int32_t)(epoch % 3800)) flips++;
        }
    CHECK(flips == 0);
    CHECK(ft2_days_near(d0, 1000, -500) == d0 && ft2_days_near(d0, D + 1000, 500) == d0 + 1
          && ft2_days_near(d0 + 1, 1000, D - 1000) == d0);   /* the same day, the source past midnight, the RTC past it */
    CHECK(fx_period_ms(FX_FT2) == 3800u && fx_slot_of(FX_FT2, 7600) == 2 && fx_ms_into(FX_FT2, 7700) == 100);
    CHECK(fx_period_ms(FX_FT4) == 7500u && fx_period_ms(FX_FT8) == 15000u);
}

/* the decode-time counter run.py diag reads */
static void test_time(void)
{
    struct ft2_time t;
    ft2_time_reset(&t);
    CHECK(t.magic == FT2_TIME_MAGIC && t.decodes == 0);
    CHECK(sizeof t >= 4u * FT2_TIME_WORDS && offsetof(struct ft2_time, last_n) == 4u * (FT2_TIME_WORDS - 1u));
    ft2_time_slice(&t, 100, 900, -1);
    CHECK(t.running == 0 && t.slice_worst == 0);
    ft2_time_slice(&t, 500, 1000, FX_DECODE_MORE);
    ft2_time_slice(&t, 700, 1010, FX_DECODE_MORE);
    ft2_time_slice(&t, 300, 1040, 3);
    CHECK(t.decodes == 1 && t.last_cyc == 1500u && t.last_ms == 40u && t.last_n == 3u && t.slice_worst == 700u);
    ft2_time_slice(&t, 200, 5000, 0);
    CHECK(t.decodes == 2 && t.last_cyc == 200u && t.worst_cyc == 1500u && t.last_ms == 0u && t.worst_ms == 40u);
}

/* a TX in the day's last slot, then midnight: the slots start again near 0 and receive goes on (not deaf) */
static void test_cut_midnight(void)
{
    struct ft2 *e = open12(12000);
    CHECK(e != NULL);
    if (!e) return;
    CHECK(make_slot("CQ K1ABC FN42", 1000.0f, 0.5f, -6.0f, 12000) == 0);
    const int64_t end = 22735LL * FT2_PERIOD_MS, t0 = 2LL * FT2_PERIOD_MS;
    for (uint32_t i = 0; i < SLOT_N / 3; i += 120) ft2_feed(e, slot_buf + i, 120, end + i / 12);
    ft2_cut(e, end + 1300);
    for (uint32_t i = 0; i < SLOT_N; i += 120) ft2_feed(e, slot_buf + i, 120, t0 + i / 12);
    CHECK((ft2_poll(e, t0 + FT2_PERIOD_MS, NULL) & FX_EV_DECODE) && ft2_decode(e) >= 1 && find(e, "CQ K1ABC FN42") != NULL);
    ft2_close(e);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const bool table = argc > 1 && strcmp(argv[1], "--table") == 0;
    CHECK(arena_init(&A, mem, sizeof mem) == ARENA_OK);
    test_frame();
    test_cross();
    test_messages();
    test_rate_and_late();
    test_sliced();
    test_clock();
    test_time();
    test_cut_midnight();
    test_snr(table);
    printf("test_ft2: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
