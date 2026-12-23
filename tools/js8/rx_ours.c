/* SPDX-License-Identifier: GPL-3.0-or-later
 * Our JS8 decoder over a recording, fed as the radio feeds it (firmware/js8 and the FT8 glue's level stage, its
 * search rows, candidates and LDPC passes a slice), for tools/js8/rx_truth.py; and the synthetic recordings both
 * decoders are measured on. Built against any version of js8_modem.c.
 *   rx_ours FILE.wav T0_MS SUB REVERSE PASS_MS [CANDS ITERS MIN_SCORE]
 * PASS_MS: a decode slice every PASS_MS of audio, as the radio's main loop (0: each slot decoded at once).
 * A line a decode as rx_ref's; the slot counters on stderr.
 *   rx_ours gen FILE.wav SUB SNR SLOTS SIGNALS SEED DOPPLER_HZ
 * SIGNALS frames a slot at SNR dB in 2500 Hz of white noise, each fading (Rayleigh) with DOPPLER_HZ or steady at 0;
 * the frames sent on stdout, as decodes. The first slot starts at sample 0, UTC 0. */
#include "arena.h"
#include "fx_ring.h"
#include "js8.h"
#include "js8_tables.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char names[] = "NFTSU";
static uint8_t mem[256 * 1024] __attribute__((aligned(8)));
static uint64_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }
static double uni(void) { return rnd() / 4294967296.0; }
static double gauss(void) { return sqrt(-2.0 * log((rnd() + 1.0) / 4294967297.0)) * cos(6.283185307 * uni()); }

static int gen(char **v)
{
    const int sub = (int)(strchr(names, v[3][0]) - names), slots = atoi(v[5]), nsig = atoi(v[6]);
    const double snr = atof(v[4]), fd = atof(v[8]);
    rs = 0x9E3779B97F4A7C15ull ^ ((uint64_t)atoi(v[7]) * 0x2545F4914F6CDD1Dull);
    const struct js8_sub_info *si = js8_sub((enum js8_sub)sub);
    const uint32_t P = si->period_ms * 12u, N = P * (uint32_t)slots;
    float *x = calloc(N, sizeof *x);
    if (!x) return 1;
    const double noise = 1000.0, amp = noise * sqrt(2.0 * pow(10.0, snr / 10.0) * 2500.0 / 6000.0);
    for (uint32_t i = 0; i < N; i++) x[i] = (float)(noise * gauss());
    for (int s = 0; s < slots; s++)
        for (int k = 0; k < nsig; k++) {
            char t[13];
            uint8_t tones[JS8_NN];
            for (int i = 0; i < 12; i++) t[i] = js8_a64[rnd() % 64];
            t[12] = 0;
            const uint8_t i3 = (uint8_t)(rnd() & 7);
            js8_encode((enum js8_sub)sub, t, i3, tones);
            const double w = 2300.0 / nsig, tone = 12000.0 / si->nsps;
            const double hz = 400.0 + w * k + uni() * (w > 9 * tone ? w - 9 * tone : 1.0), dt = -0.3 + 0.8 * uni();
            double fm[8], fp[8], ph = 6.283185307 * uni();
            for (int m = 0; m < 8; m++) { fm[m] = 0.5 * fd * gauss(); fp[m] = 6.283185307 * uni(); }
            const int64_t at = (int64_t)s * P + (int64_t)((si->start_ms / 1000.0 + dt) * 12000.0);
            double hr = 1.0, hi = 0.0;               /* the fading, a step every 5 ms */
            for (uint32_t i = 0; i < JS8_NN * (uint32_t)si->nsps; i++) {
                ph += 6.283185307 * (hz + tone * tones[i / si->nsps]) / 12000.0;
                if (at + i < 0 || at + i >= N) continue;
                double re = 1.0, im = 0.0;
                if (fd > 0.0 && i % 60u) { re = hr; im = hi; }
                else if (fd > 0.0) {
                    re = im = 0.0;
                    for (int m = 0; m < 8; m++) { const double a = 6.283185307 * fm[m] * i / 12000.0 + fp[m]; re += cos(a); im += sin(a); }
                    re /= sqrt(8.0); im /= sqrt(8.0);
                    hr = re; hi = im;
                }
                x[at + i] += (float)(amp * (re * cos(ph) - im * sin(ph)));
            }
            printf("%c\t%d\t%.0f\t%.0f\t%.1f\t%d\t%s\n", names[sub], s, snr, dt * 1000.0, hz, i3, t);
        }
    FILE *f = fopen(v[2], "wb");
    if (!f) return 1;
    static const uint8_t head[44] = "RIFF";      /* both readers skip it */
    fwrite(head, 1, 44, f);
    for (uint32_t i = 0; i < N; i++) { const int16_t y = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, x[i]))); fwrite(&y, 2, 1, f); }
    free(x);
    return fclose(f) != 0;
}

int main(int c, char **v)
{
    if (c == 9 && !strcmp(v[1], "gen")) return gen(v);
    if (c < 6) return 2;
    FILE *f = fopen(v[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    const long n = (ftell(f) - 44) / 2;
    int16_t *pcm = malloc((size_t)n * 2);
    if (n <= 0 || !pcm) return 1;
    fseek(f, 44, SEEK_SET);
    if (fread(pcm, 2, (size_t)n, f) != (size_t)n) return 1;
    fclose(f);
    if (atoi(v[4])) for (long i = 0; i < n / 2; i++) { const int16_t t = pcm[i]; pcm[i] = pcm[n - 1 - i]; pcm[n - 1 - i] = t; }
    const int64_t t0 = atoll(v[2]);
    const int sub = (int)(strchr(names, v[3][0]) - names);
    const double pass = atof(v[5]);
    struct js8_cfg k;
    js8_cfg_default(&k, (enum js8_sub)sub);
    if (pass > 0.0) k.ldpc_slice = 8;            /* pmr171_js8_glue.c: JS8_LDPC, JS8_ROWS 4, JS8_CAND 1 */
    if (c > 6 && atoi(v[6])) k.max_candidates = (uint16_t)atoi(v[6]);
    if (c > 7 && atoi(v[7])) k.ldpc_iters = (uint8_t)atoi(v[7]);
    if (c > 8 && atoi(v[8])) k.min_score = (int16_t)atoi(v[8]);
    struct arena a;
    arena_init(&a, mem, sizeof mem);
    enum arena_rc rc;
    struct js8 *e = js8_open(&a, &k, &rc);
    if (!e) { fprintf(stderr, "open: %d\n", rc); return 1; }
    struct fx_level lv = { 0 };
    float b[240];
    bool busy = false;
    double credit = 0.0;
    for (long i = 0; i + 240 <= n; i += 240) {
        for (int j = 0; j < 240; j++) b[j] = pcm[i + j] / 32768.0f;
        fx_level_apply(&lv, b, 240, 12000);
        js8_feed(e, b, 240, t0 + i / 12);
        if (js8_poll(e, t0 + i / 12, NULL) & JS8_EV_DECODE) busy = true;
        credit = busy ? credit + 20.0 : 0.0;
        while (busy && (pass <= 0.0 || credit >= pass)) {
            credit -= pass;
            const int r = pass > 0.0 ? js8_decode_step(e, 4, 1) : js8_decode(e);
            if (r == JS8_DECODE_MORE) continue;
            busy = false;
            int m;
            const struct js8_rx *l = js8_list(e, &m);
            for (int q = 0; r >= 0 && q < m; q++)
                printf("%c\t%lld\t%d\t%d\t%d\t%d\t%s\n", names[sub], (long long)l[q].slot, l[q].snr, l[q].dt_cs * 10, l[q].hz, l[q].i3, l[q].text);
        }
    }
    struct js8_stats st;
    js8_stats(e, &st);
    fprintf(stderr, "slots %u decoded %u late %u dropped %u candidates %u arena %zu\n", st.slots, st.decoded_slots, st.late_slots, st.dropped_slots, st.candidates, st.arena_used);
    free(pcm);
    return 0;
}
