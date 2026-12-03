/* SPDX-License-Identifier: GPL-3.0-or-later
 * Two arq stations through codec2's data modems (firmware/datac), not frames
 * as bytes: each frame of an over sent with datac in the over's mode, the
 * audio through white noise at a set SNR in 3 kHz (seeded), heard 50 ms at a
 * time with datac's mode finder (all five modes, none known in advance), the
 * radio's TX/RX turnaround counted in. Each station's busy detector
 * (datac/busy.c) hears the same audio, noise between overs included, with the
 * finder's sync as its preamble input, and alone feeds the ARQ's busy hook.
 * A 1 KB message at 0 dB and at 12 dB, 4 KB at 0 dB rising to 15 dB, 2 KB at 15 dB falling to 0 dB. Slow: by name only (make arqmodem). */
#include "arq.h"
#include "busy.h"
#include "datac.h"

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

#define FS       8000u
#define TURN_MS  100u    /* TX to RX, RX to TX: an estimate until job 5 measures it */
#define LEAD     400u    /* the finder runs this long before an over (samples) */
#define TAIL     1600u   /* and after it */
#define TICK     50u     /* ms heard a step */
#define TICK_N   (TICK * FS / 1000u)
#define RING     (1u << 20)   /* samples of each station's incoming signal */
#define PREROLL  65000u  /* ms of noise before the call: the busy floors settle */
#define TWO_PI   6.283185307179586

static float ring[2][RING];      /* the signal heard by each station, by sample */
static uint64_t act_from[2], act_to[2];   /* samples with a signal, LEAD and TAIL around it */
static uint32_t t_base;          /* sample 0's time */
static double p_ref;             /* every over's signal power */
static struct datac_finder *fd[2];
static struct busy bd[2];
static uint32_t tx_from[2][2], tx_to[2][2];     /* each station's last two keyed spans */
static struct arq st[2];
static uint8_t buf[2][4096], map[2][ARQ_MAP_BYTES(4096)], tmap[2][ARQ_MAP_BYTES(4096)], msg[4096];
static struct datac *dtx[DATAC_MODES];
static int16_t *audio;
static size_t audio_cap;
static uint32_t rng;

struct res { uint32_t air_ms[2], overs_by_mode[ARQ_MODES], heard, crc_bad, collisions, busy_ticks[2], down_ms; double snr_sum; };
static int snr_from, snr_to;     /* the SNR in 3 kHz before and after snr_at ms into the run */
static uint32_t snr_at;
static struct res r;
static uint32_t t_run;           /* the call's time, for the trace */
static int trace;                /* ARQMODEM_TRACE: each over and frame heard */

static uint32_t xr(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static double gauss(void)
{
    double u1 = (xr() + 1.0) / 4294967297.0, u2 = xr() / 4294967296.0;
    return sqrt(-2.0 * log(u1)) * cos(TWO_PI * u2);
}

/* ARQMODEM_MPP: each over through the multipath-poor channel of test_datac's
 * mpp() (two paths of equal mean power 2 ms apart, each faded by a complex
 * Gaussian process with a Gaussian Doppler spectrum 1 Hz wide at two sigma,
 * mean gain 1), a fresh fade each over, from its own generator so the noise
 * stays as on AWGN. out gets the faded copy of the real signal in. */
#define MPP_SINES 48
#define HILB 63
static int mpp_on;
static uint32_t mpp_seed = 777u;
static uint32_t mz;
static uint32_t mx(void) { mz ^= mz << 13; mz ^= mz >> 17; mz ^= mz << 5; return mz; }
static void mpp(const int16_t *in, double *out, size_t n)
{
    double h[2 * HILB + 1];
    for (int k = -HILB; k <= HILB; k++)   /* Hilbert FIR, Hamming window */
        h[k + HILB] = (k & 1) ? 2.0 / ((TWO_PI / 2) * k) * (0.54 + 0.46 * cos((TWO_PI / 2) * k / (HILB + 1))) : 0.0;
    double complex rot[2][MPP_SINES], st_[2][MPP_SINES];
    mz = mpp_seed = mpp_seed * 2654435761u + 12345u;
    if (!mz) mz = 1;
    for (int p = 0; p < 2; p++)
        for (int k = 0; k < MPP_SINES; k++) {
            double u1 = (mx() + 1.0) / 4294967297.0, u2 = mx() / 4294967296.0;
            double f = 0.5 * sqrt(-2.0 * log(u1)) * cos(TWO_PI * u2);   /* Hz: sigma half the 1 Hz spread */
            rot[p][k] = cexp(I * TWO_PI * f / FS);
            st_[p][k] = cexp(I * TWO_PI * (mx() / 4294967296.0)) / sqrt(2.0 * MPP_SINES);
        }
    const size_t dly = 16;   /* 2 ms at 8 kHz */
    double complex *a = malloc(n * sizeof *a);
    if (!a) { memset(out, 0, n * sizeof *out); return; }
    for (size_t i = 0; i < n; i++) {
        double q = 0;
        for (int k = -HILB; k <= HILB; k++) {
            long j = (long)i - k;
            if (j >= 0 && j < (long)n && (k & 1)) q += h[k + HILB] * in[j];
        }
        a[i] = in[i] + I * q;
    }
    for (size_t i = 0; i < n; i++) {
        double complex g[2] = { 0, 0 };
        for (int p = 0; p < 2; p++)
            for (int k = 0; k < MPP_SINES; k++) { g[p] += st_[p][k]; st_[p][k] *= rot[p][k]; }
        out[i] = creal(g[0] * a[i] + (i >= dly ? g[1] * a[i - dly] : 0));
    }
    free(a);
}

static int keyed(int s, uint32_t a, uint32_t b)
{
    for (int i = 0; i < 2; i++)
        if ((int32_t)(b - tx_from[s][i]) > 0 && (int32_t)(tx_to[s][i] - a) > 0) return 1;
    return 0;
}

static uint64_t smp(uint32_t t) { return (uint64_t)(t - t_base) * FS / 1000u; }
static double sigma_at(int snr_db) { return sqrt(p_ref / pow(10.0, snr_db / 10.0) * 4.0 / 3.0); }   /* in 4 kHz for the SNR in 3 kHz */

/* The over's signal, at p_ref, into the ring of the station that hears it,
 * starting after the key-up. */
static void air_over(int s, uint32_t t, const struct arq_over *o, uint32_t *air_ms)
{
    size_t n = 0;
    struct datac *d = dtx[o->mode];
    size_t pb = datac_payload_bytes(d);
    for (unsigned k = 0; k < o->n;) {           /* up to DATAC_BURST_MAX frames on one preamble */
        uint8_t pay[DATAC_BURST_MAX * ARQ_FRAME_MAX];
        unsigned c = 0;
        CHECK(pb <= ARQ_FRAME_MAX);
        memset(pay, 0, sizeof pay);
        for (; c < DATAC_BURST_MAX && k < o->n; c++, k++) {
            CHECK(o->len[k] <= pb);
            memcpy(pay + c * pb, o->frame[k], o->len[k]);
        }
        long w = datac_send_burst(d, pay, c, audio + n, audio_cap - n);
        CHECK(w > 0);
        if (w > 0) n += (size_t)w;
    }
    *air_ms = (uint32_t)(n * 1000u / FS);
    double p = 0;
    for (size_t i = 0; i < n; i++) p += (double)audio[i] * audio[i];
    double g = n && p > 0 ? sqrt(p_ref / (p / (double)n)) : 0;
    int to = !s;
    uint64_t at = smp(t + TURN_MS);
    CHECK(n < RING / 2);
    double *fa = mpp_on ? malloc(n * sizeof *fa) : NULL;
    if (fa) mpp(audio, fa, n);
    for (size_t i = 0; i < n; i++) ring[to][(at + i) & (RING - 1u)] += (float)((fa ? fa[i] : audio[i]) * g);
    free(fa);
    if (act_to[to] < at - LEAD) act_from[to] = at - LEAD;
    if (act_to[to] < at + n + TAIL) act_to[to] = at + n + TAIL;
}

/* Station s hears [T - TICK, T): noise and the ring's signal, through the
 * finder while a signal is near, and always through the busy detector. */
static void hear(int s, uint32_t T, int snr_db)
{
    int16_t x[TICK_N];
    uint64_t i0 = smp(T - TICK);
    double sigma = sigma_at(snr_db);
    for (unsigned i = 0; i < TICK_N; i++) {
        float *v = &ring[s][(i0 + i) & (RING - 1u)];
        double y = *v + sigma * gauss();
        *v = 0;
        x[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
    if (keyed(s, T - TICK, T)) return;           /* half duplex: deaf while keyed */
    bool pre = false;
    if (i0 + TICK_N > act_from[s] && i0 < act_to[s]) {
        struct datac_frame f;
        enum datac_mode m;
        CHECK(datac_find_feed(fd[s], x, TICK_N) >= 0);
        while (datac_find_next(fd[s], &f, &m)) {
            if (trace) {
                struct arq_frame af;
                int bad = !f.crc_ok || arq_decode(&af, f.payload, f.len);
                fprintf(stderr, "%8.2f heard by %d: mode %d, %s type %d, st %d %d, synced %d, SNR %.1f, step %u want %u\n", (T - t_run) / 1e3, s, (int)m,
                        f.crc_ok ? "CRC ok" : "CRC BAD", bad ? -1 : (int)af.type, st[0].st, st[1].st, datac_find_synced(fd[s]), f.snr_db, st[0].step, st[1].rx_want_step);
            }
            if (!f.crc_ok) { r.crc_bad++; continue; }
            double h = 2.0 * f.snr_db;
            r.heard++;
            r.snr_sum += f.snr_db;
            arq_rx(&st[s], T, (enum arq_mode)m, f.payload, f.len, (int8_t)(h > 127 ? 127 : h < -128 ? -128 : lrint(h)));
        }
        pre = datac_find_synced(fd[s]);
    }
    int b = busy_feed(&bd[s], x, TICK_N, pre);
    r.busy_ticks[s] += (unsigned)b;
    arq_busy(&st[s], T, b);
}

static uint32_t run(uint32_t *t, uint32_t cap, uint32_t evs[2])
{
    struct arq_over o;
    uint32_t next, t0 = *t;
    for (; *t - t0 < cap; *t += TICK) {
        int snr = *t - t0 >= snr_at ? snr_to : snr_from;
        for (int s = 0; s < 2; s++) hear(s, *t, snr);
        if (getenv("ARQMODEM_TRACE") && (*t - t0) % 5000u == 0)
            fprintf(stderr, "t %u s: st %d %d, busy %d %d, held %d %d, waits %u %u, act %d %d, PC %.1f\n", (*t - t0) / 1000u,
                    st[0].st, st[1].st, busy_now(&bd[0]), busy_now(&bd[1]), st[0].held, st[1].held, st[0].s.busy_waits,
                    st[1].s.busy_waits, smp(*t) < act_to[0], smp(*t) < act_to[1], (double)clock() / CLOCKS_PER_SEC);
        for (int s = 0; s < 2; s++) {
            if ((int32_t)(*t - tx_to[s][1]) < 0) continue;              /* keyed, or turning round */
            if (arq_poll(&st[s], *t, &o, &next)) {
                uint32_t air;
                r.overs_by_mode[o.mode]++;
                if (!r.down_ms && snr_from > snr_to && *t - t0 >= snr_at && (o.mode == ARQ_M_DATAC4 || o.mode == ARQ_M_DATAC3))
                    r.down_ms = *t - t0 - snr_at;   /* the first over at a lower step after the fall */
                air_over(s, *t, &o, &air);
                datac_find_reset(fd[s]);                                 /* deaf from here: a burst it was in can't finish */
                r.air_ms[s] += air;
                tx_from[s][0] = tx_from[s][1]; tx_to[s][0] = tx_to[s][1];
                tx_from[s][1] = *t; tx_to[s][1] = *t + 2 * TURN_MS + air;
                int col = keyed(!s, *t, tx_to[s][1]);
                if (col) r.collisions++;          /* both deaf: the overs are lost */
                if (trace) {
                    struct arq_frame af;
                    int bad = arq_decode(&af, o.frame[0], o.len[0]);
                    fprintf(stderr, "%8.2f keyed by %d: mode %d, %u frames, type %d, %u ms%s; busy %d, other keyed %u-%u\n", (*t - t_run) / 1e3, s,
                            (int)o.mode, o.n, bad ? -1 : (int)af.type, air, col ? ", COLLISION" : "", busy_now(&bd[s]),
                            tx_from[!s][1] - t_run, tx_to[!s][1] - t_run);
                }
            }
            evs[s] |= arq_events(&st[s]);
        }
        if (st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE && smp(*t) >= act_to[0] && smp(*t) >= act_to[1] &&
            !st[0].reply && !st[1].reply) break;
    }
    return *t - t0;
}

static const enum datac_mode all[DATAC_MODES] = { DATAC13, DATAC4, DATAC3, DATAC1, DATAC0 };

static void init(uint32_t seed, uint32_t t)
{
    struct arq_cfg c;
    struct busy_cfg bc;
    busy_cfg_default(&bc);
    for (int s = 0; s < 2; s++) {
        arq_cfg_default(&c, s ? "VE1BBB" : "VE1AAA");
        c.rx_buf = buf[s]; c.rx_cap = sizeof buf[s]; c.rx_map = map[s];
        c.tx_map = tmap[s]; c.tx_cap = sizeof buf[s]; c.seed = seed * 7 + (uint32_t)s;
        strcpy(c.grid, s ? "FN74" : "FN84");
        arq_init(&st[s], &c);
        CHECK(busy_init(&bd[s], &bc) == 0);
        datac_find_close(fd[s]);
        fd[s] = datac_find_open(all, DATAC_MODES);
        CHECK(fd[s] != NULL);
        act_from[s] = act_to[s] = 0;
    }
    memset(ring, 0, sizeof ring);
    t_base = t - PREROLL;
    memset(tx_from, 0, sizeof tx_from);
    memset(tx_to, 0, sizeof tx_to);
    memset(&r, 0, sizeof r);
    rng = seed * 2654435761u | 1u;
    for (uint32_t T = t_base + TICK; T <= t; T += TICK)   /* noise alone: the busy floors settle */
        for (int s = 0; s < 2; s++) hear(s, T, snr_from);
    memset(r.busy_ticks, 0, sizeof r.busy_ticks);
}

/* the fall's first lower over comes within an over at step 2 (20 s), the ACK's
 * wait and the sender's timeout, about 30 s in all */
#define DOWN_MS 30000u
static void at_snr(int from, int to, uint32_t at_ms, uint32_t seed, unsigned want_top_step, size_t len)
{
    uint32_t t = 100000, evs[2] = { 0, 0 };
    clock_t c0 = clock();
    snr_from = from; snr_to = to; snr_at = at_ms;
    init(seed, t);
    t_run = t;
    CHECK(arq_queue(&st[0], ARQ_CHAT, 7, NULL, msg, len) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t took = run(&t, 20u * 60000u, evs);
    double pc = (double)(clock() - c0) / CLOCKS_PER_SEC;
    int whole = (evs[0] & ARQ_EV_SENT) && (evs[1] & ARQ_EV_RECEIVED) && !memcmp(buf[1], msg, len);
    unsigned top = r.overs_by_mode[ARQ_M_DATAC1] || r.overs_by_mode[ARQ_M_DATAC0] ? 2 : r.overs_by_mode[ARQ_M_DATAC3] ? 1 : 0;
    CHECK(whole);
    CHECK(top == want_top_step);
    CHECK(pc < 60.0);
    if (from < to) CHECK(st[0].s.step_ups + st[1].s.step_ups >= 2);
    if (from > to) CHECK(r.down_ms > 0 && r.down_ms <= DOWN_MS && st[0].s.step_downs + st[1].s.step_downs >= 1);
    printf("test_arqmodem: %+d to %+d dB at %u s, %zu B: %s, heard at %.1f dB, step reached %u, ups %u (overs DATAC4 %u, DATAC3 %u, DATAC1 %u, DATAC13 %u, DATAC0 %u), "
           "downs %u (first lower over %.1f s after the fall), frames %u+%u, retries %u, air %.1f+%.1f s, session %.1f min, frames heard %u, CRC bad %u, collisions %u, busy %.1f+%.1f s, busy waits %u, PC %.1f s\n",
           from, to, (unsigned)(at_ms / 1000u), len, whole ? "whole" : "NOT whole", r.heard ? r.snr_sum / r.heard : 0.0, top,
           st[0].s.step_ups + st[1].s.step_ups, r.overs_by_mode[ARQ_M_DATAC4], r.overs_by_mode[ARQ_M_DATAC3],
           r.overs_by_mode[ARQ_M_DATAC1], r.overs_by_mode[ARQ_M_DATAC13], r.overs_by_mode[ARQ_M_DATAC0],
           st[0].s.step_downs + st[1].s.step_downs, r.down_ms / 1e3, st[0].s.tx_frames, st[1].s.tx_frames, st[0].s.retries + st[1].s.retries, r.air_ms[0] / 1e3, r.air_ms[1] / 1e3,
           took / 60e3, r.heard, r.crc_bad, r.collisions, r.busy_ticks[0] * TICK / 1e3, r.busy_ticks[1] * TICK / 1e3,
           st[0].s.busy_waits + st[1].s.busy_waits, pc);
}

int main(void)
{
    clock_t c0 = clock();
    const char *only = getenv("ARQMODEM_CASE");   /* 1 to 4: that case alone */
    trace = getenv("ARQMODEM_TRACE") != NULL;
    mpp_on = getenv("ARQMODEM_MPP") != NULL;
    if (mpp_on) printf("test_arqmodem: every over on MPP\n");
    for (unsigned i = 0; i < sizeof msg; i++) msg[i] = (uint8_t)(i * 37 + 11);
    CHECK(ARQ_M_DATAC0 == (int)DATAC0 && ARQ_M_DATAC1 == (int)DATAC1 && ARQ_M_DATAC3 == (int)DATAC3 &&
          ARQ_M_DATAC4 == (int)DATAC4 && ARQ_M_DATAC13 == (int)DATAC13);
    size_t most = 0;
    for (int m = 0; m < DATAC_MODES; m++) {
        dtx[m] = datac_open((enum datac_mode)m);
        if (!dtx[m]) { printf("test_arqmodem: datac_open failed\n"); return 1; }
        CHECK(datac_payload_bytes(dtx[m]) >= arq_mode_info((enum arq_mode)m)->payload);
        if (datac_burst_samples(dtx[m]) > most) most = datac_burst_samples(dtx[m]);
        printf("test_arqmodem: %s burst %u ms, arq_air_ms %u ms\n", datac_name((enum datac_mode)m),
               (unsigned)(datac_burst_samples(dtx[m]) * 1000u / FS), (unsigned)arq_air_ms((enum arq_mode)m, 1));
    }
    audio_cap = ARQ_BURST_MAX * most;
    audio = malloc(audio_cap * sizeof *audio);
    if (!audio) return 1;
    {   /* every over's signal power: a DATAC4 burst's */
        uint8_t pay[ARQ_FRAME_MAX] = { 0 };
        long w = datac_send(dtx[DATAC4], pay, datac_payload_bytes(dtx[DATAC4]), audio, audio_cap);
        for (long i = 0; i < w; i++) p_ref += (double)audio[i] * audio[i];
        p_ref /= w > 0 ? (double)w : 1.0;
    }
    if (!only || *only == '1') at_snr(0, 0, 0, 1, 0, 1024);          /* DATAC4 gets through; DATAC3 needs 3 dB */
    if (!only || *only == '2') at_snr(12, 12, 0, 2, 2, 1024);        /* DATAC1 from the OPEN_ACK on */
    if (!only || *only == '3') at_snr(0, 15, 20000, 3, 2, 4096);     /* starts at DATAC4, the steps climb to DATAC1 */
    if (!only || *only == '4') at_snr(15, 0, 20000, 4, 2, 2048);     /* starts at DATAC1, steps down at once */
    for (int m = 0; m < DATAC_MODES; m++) { datac_close(dtx[m]); }
    datac_find_close(fd[0]);
    datac_find_close(fd[1]);
    free(audio);
    printf("test_arqmodem: %d of %d checks failed, PC %.1f s\n", fails, checks, (double)(clock() - c0) / CLOCKS_PER_SEC);
    return fails != 0;
}
