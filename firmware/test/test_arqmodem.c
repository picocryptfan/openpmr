/* SPDX-License-Identifier: GPL-3.0-or-later
 * Two arq stations through codec2's data modems (firmware/datac), not frames
 * as bytes: each frame of an over sent with datac in the over's mode, the
 * audio through white noise at a set SNR in 3 kHz (seeded), heard with
 * datac's receive in the over's mode, the radio's TX/RX turnaround counted in.
 * A 1 KB message at 0 dB, at 12 dB, and at 0 dB rising to 15 dB. Slow: by name only (make arqmodem). */
#include "arq.h"
#include "datac.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

#define FS       8000u
#define TURN_MS  100u    /* TX to RX, RX to TX: an estimate until job 5 measures it */
#define LEAD     1600u   /* noise before an over's audio */
#define TAIL     4000u   /* and after it, so the last frame clears */
#define MAXQ     64
#define TWO_PI   6.283185307179586

struct ev { uint32_t at, start, end; int to; enum arq_mode m; uint16_t len; int8_t snr; uint8_t b[ARQ_FRAME_MAX]; };
static struct ev q[MAXQ];
static int nq;
static uint32_t tx_from[2][2], tx_to[2][2];     /* each station's last two keyed spans */
static struct arq st[2];
static uint8_t buf[2][4096], map[2][ARQ_MAP_BYTES(4096)], tmap[2][ARQ_MAP_BYTES(4096)], msg[1024];
static struct datac *dtx[DATAC_MODES], *drx[2][DATAC_MODES];
static int16_t *audio;
static size_t audio_cap;
static uint32_t rng;

struct res { uint32_t air_ms[2], overs_by_mode[ARQ_MODES], heard, crc_bad, collisions; double snr_sum; };
static int snr_from, snr_to;     /* the SNR in 3 kHz before and after snr_at ms into the run */
static uint32_t snr_at;
static struct res r;

static uint32_t xr(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static double gauss(void)
{
    double u1 = (xr() + 1.0) / 4294967297.0, u2 = xr() / 4294967296.0;
    return sqrt(-2.0 * log(u1)) * cos(TWO_PI * u2);
}

static int keyed(int s, uint32_t a, uint32_t b)
{
    for (int i = 0; i < 2; i++)
        if ((int32_t)(b - tx_from[s][i]) > 0 && (int32_t)(tx_to[s][i] - a) > 0) return 1;
    return 0;
}

/* The over's audio, noise added, heard by station `to` in every mode. */
static void air_over(int s, uint32_t t, const struct arq_over *o, int snr_db, uint32_t *air_ms)
{
    size_t n = LEAD;
    struct datac *d = dtx[o->mode];
    size_t pb = datac_payload_bytes(d);
    for (unsigned k = 0; k < o->n; k++) {        /* datac: one frame a burst, so a burst each */
        uint8_t pay[ARQ_FRAME_MAX];
        CHECK(o->len[k] <= pb && pb <= sizeof pay);
        memset(pay, 0, sizeof pay);
        memcpy(pay, o->frame[k], o->len[k]);
        long w = datac_send(d, pay, pb, audio + n, audio_cap - n - TAIL);
        CHECK(w > 0);
        if (w > 0) n += (size_t)w;
    }
    size_t sig = n - LEAD;
    *air_ms = (uint32_t)(sig * 1000u / FS);
    double p = 0;
    for (size_t i = LEAD; i < n; i++) p += (double)audio[i] * audio[i];
    p /= sig ? (double)sig : 1.0;
    double sigma = sqrt(p / pow(10.0, snr_db / 10.0) * 4.0 / 3.0);   /* noise in 4 kHz for the SNR in 3 kHz */
    for (size_t i = 0; i < LEAD; i++) audio[i] = 0;
    for (size_t i = n; i < n + TAIL; i++) audio[i] = 0;
    n += TAIL;
    for (size_t i = 0; i < n; i++) {
        double v = audio[i] + sigma * gauss();
        audio[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    uint32_t t0 = t + TURN_MS;                   /* the audio starts after the key-up */
    for (int m = o->mode; m == (int)o->mode; m++) {   /* the over's mode: datac has no mode finder (Next) */
        struct datac *x = drx[!s][m];
        size_t pos = 0, max = datac_rx_max(x);
        while (pos + max <= n) {
            size_t k = datac_rx_want(x);
            struct datac_frame f;
            int got = datac_receive(x, audio + pos, k, &f);
            pos += k;
            if (got <= 0) continue;
            if (!f.crc_ok) { r.crc_bad++; continue; }
            if (nq >= MAXQ) { CHECK(nq < MAXQ); continue; }
            struct ev *e = &q[nq++];
            e->start = t0;
            e->at = e->end = t0 + (uint32_t)(((double)pos - LEAD) * 1000.0 / FS);
            e->to = !s; e->m = (enum arq_mode)m; e->len = (uint16_t)f.len;
            double h = 2.0 * f.snr_db;
            e->snr = (int8_t)(h > 127 ? 127 : h < -128 ? -128 : lrint(h));
            memcpy(e->b, f.payload, f.len);
        }
    }
}

static uint32_t run(uint32_t *t, uint32_t cap, uint32_t evs[2])
{
    struct arq_over o;
    uint32_t next, t0 = *t;
    for (; *t - t0 < cap; *t += 50) {
        for (int i = 0; i < nq; i++)
            if ((int32_t)(*t - q[i].at) >= 0) {
                struct ev e = q[i];
                q[i--] = q[--nq];
                if (keyed(e.to, e.start, e.end)) continue;    /* half duplex */
                r.heard++;
                r.snr_sum += e.snr / 2.0;
                arq_rx(&st[e.to], *t, e.m, e.b, e.len, e.snr);
            }
        for (int s = 0; s < 2; s++) {
            if ((int32_t)(*t - tx_to[s][1]) < 0) continue;              /* keyed, or turning round */
            if (arq_poll(&st[s], *t, &o, &next)) {
                uint32_t air;
                r.overs_by_mode[o.mode]++;
                air_over(s, *t, &o, *t - t0 >= snr_at ? snr_to : snr_from, &air);
                r.air_ms[s] += air;
                tx_from[s][0] = tx_from[s][1]; tx_to[s][0] = tx_to[s][1];
                tx_from[s][1] = *t; tx_to[s][1] = *t + 2 * TURN_MS + air;
                if (keyed(!s, *t, tx_to[s][1])) {                       /* a collision: both overs lost */
                    r.collisions++;
                    for (int i = 0; i < nq; i++) if (q[i].start >= *t || q[i].to == s) q[i--] = q[--nq];
                }
            }
            evs[s] |= arq_events(&st[s]);
        }
        if (st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE && !nq && !st[0].reply && !st[1].reply) break;
    }
    return *t - t0;
}

static void init(uint32_t seed)
{
    struct arq_cfg c;
    for (int s = 0; s < 2; s++) {
        arq_cfg_default(&c, s ? "VE1BBB" : "VE1AAA");
        c.rx_buf = buf[s]; c.rx_cap = sizeof buf[s]; c.rx_map = map[s];
        c.tx_map = tmap[s]; c.tx_cap = sizeof buf[s]; c.seed = seed * 7 + (uint32_t)s;
        strcpy(c.grid, s ? "FN74" : "FN84");
        arq_init(&st[s], &c);
    }
    nq = 0;
    memset(tx_from, 0, sizeof tx_from);
    memset(tx_to, 0, sizeof tx_to);
    memset(&r, 0, sizeof r);
    rng = seed * 2654435761u | 1u;
}

static void at_snr(int from, int to, uint32_t at_ms, uint32_t seed, unsigned want_top_step)
{
    uint32_t t = 100000, evs[2] = { 0, 0 };
    clock_t c0 = clock();
    init(seed);
    snr_from = from; snr_to = to; snr_at = at_ms;
    CHECK(arq_queue(&st[0], ARQ_CHAT, 7, NULL, msg, sizeof msg) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t took = run(&t, 20u * 60000u, evs);
    double pc = (double)(clock() - c0) / CLOCKS_PER_SEC;
    int whole = (evs[0] & ARQ_EV_SENT) && (evs[1] & ARQ_EV_RECEIVED) && !memcmp(buf[1], msg, sizeof msg);
    unsigned top = r.overs_by_mode[ARQ_M_DATAC1] || r.overs_by_mode[ARQ_M_DATAC0] ? 2 : r.overs_by_mode[ARQ_M_DATAC3] ? 1 : 0;
    CHECK(whole);
    CHECK(top == want_top_step);
    CHECK(pc < 60.0);
    if (from != to) CHECK(st[0].s.step_ups + st[1].s.step_ups >= 2);
    printf("test_arqmodem: %+d to %+d dB at %u s: %s, heard at %.1f dB, step reached %u, ups %u (overs DATAC4 %u, DATAC3 %u, DATAC1 %u, DATAC13 %u, DATAC0 %u), "
           "frames %u+%u, retries %u, air %.1f+%.1f s, session %.1f min, frames heard %u, CRC bad %u, collisions %u, PC %.1f s\n",
           from, to, (unsigned)(at_ms / 1000u), whole ? "whole" : "NOT whole", r.heard ? r.snr_sum / r.heard : 0.0, top,
           st[0].s.step_ups + st[1].s.step_ups, r.overs_by_mode[ARQ_M_DATAC4], r.overs_by_mode[ARQ_M_DATAC3],
           r.overs_by_mode[ARQ_M_DATAC1], r.overs_by_mode[ARQ_M_DATAC13], r.overs_by_mode[ARQ_M_DATAC0],
           st[0].s.tx_frames, st[1].s.tx_frames, st[0].s.retries + st[1].s.retries, r.air_ms[0] / 1e3, r.air_ms[1] / 1e3,
           took / 60e3, r.heard, r.crc_bad, r.collisions, pc);
}

int main(void)
{
    clock_t c0 = clock();
    for (unsigned i = 0; i < sizeof msg; i++) msg[i] = (uint8_t)(i * 37 + 11);
    CHECK(ARQ_M_DATAC0 == (int)DATAC0 && ARQ_M_DATAC1 == (int)DATAC1 && ARQ_M_DATAC3 == (int)DATAC3 &&
          ARQ_M_DATAC4 == (int)DATAC4 && ARQ_M_DATAC13 == (int)DATAC13);
    size_t most = 0;
    for (int m = 0; m < DATAC_MODES; m++) {
        dtx[m] = datac_open((enum datac_mode)m);
        drx[0][m] = datac_open((enum datac_mode)m);
        drx[1][m] = datac_open((enum datac_mode)m);
        if (!dtx[m] || !drx[0][m] || !drx[1][m]) { printf("test_arqmodem: datac_open failed\n"); return 1; }
        CHECK(datac_payload_bytes(dtx[m]) >= arq_mode_info((enum arq_mode)m)->payload);
        if (datac_burst_samples(dtx[m]) > most) most = datac_burst_samples(dtx[m]);
        printf("test_arqmodem: %s burst %u ms, arq_air_ms %u ms\n", datac_name((enum datac_mode)m),
               (unsigned)(datac_burst_samples(dtx[m]) * 1000u / FS), (unsigned)arq_air_ms((enum arq_mode)m, 1));
    }
    audio_cap = LEAD + ARQ_BURST_MAX * most + TAIL;
    audio = malloc(audio_cap * sizeof *audio);
    if (!audio) return 1;
    at_snr(0, 0, 0, 1, 0);         /* DATAC4 gets through; DATAC3 needs 3 dB */
    at_snr(12, 12, 0, 2, 2);       /* DATAC1 from the OPEN_ACK on */
    at_snr(0, 15, 20000, 3, 2);    /* starts at DATAC4, the steps climb */
    for (int m = 0; m < DATAC_MODES; m++) { datac_close(dtx[m]); datac_close(drx[0][m]); datac_close(drx[1][m]); }
    free(audio);
    printf("test_arqmodem: %d of %d checks failed, PC %.1f s\n", fails, checks, (double)(clock() - c0) / CLOCKS_PER_SEC);
    return fails != 0;
}
