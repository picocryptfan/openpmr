/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_ambench: AM as a bench would read it (issue #421; docs/reports/am-bench.md). The fork's own TX filter, ALC, AM
 * modulator, key-up reset and glue (cut out by the Makefile) and the real map, then each band's measured drive-to-watts
 * curve out of tools/watts/readings.txt as the PA. First the curve is shown to give the bench's figures for AM as it was.
 *   test_ambench [-v] readings.txt */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "amlin.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"

/* --- the fork's names, as its headers give them --- */
typedef float float32_t;
#define PMR171_BOARD
#define PMR171_CAT
#define IQ_BLOCK_SIZE 32
#define AUDIO_BLOCK_SIZE 32
#define IQ_TX_BLOCK_SIZE 32
#define IIR_RXAUDIO_BLOCK_SIZE 32
#define IIR_TX_STATE_ARRAY_SIZE 64
#define __MCHF_SPECIALMEM
#define FS 48000.0
#define B 32
typedef float32_t audio_block_t[AUDIO_BLOCK_SIZE];
typedef struct { float32_t i_buffer[IQ_BLOCK_SIZE], q_buffer[IQ_BLOCK_SIZE]; } iq_buffer_t;
typedef struct { const float32_t *i, *q; const int num_taps; } IQ_FilterDescriptor;
typedef struct { uint16_t numTaps; float32_t *pState; const float32_t *pCoeffs; } arm_fir_instance_f32;
typedef struct { uint16_t numStages; float32_t *pState; float32_t *pkCoeffs, *pvCoeffs; } arm_iir_lattice_instance_f32;
enum { DEMOD_USB, DEMOD_LSB, DEMOD_AM = 3 };
enum { TRX_MODE_RX, TRX_MODE_TX };
static struct {
    uint8_t tune, dmod_mode, txrx_mode;
    int16_t tx_comp_level;
    uint32_t alc_tx_postfilt_gain_var, alc_decay_var, alc_tx_postfilt_gain, alc_decay;
    float32_t tx_power_factor;
} ts;
static struct { float32_t alc_val, alc_decay; uint8_t tx_filter_adjusting; } ads;
static struct { iq_buffer_t iq_buf; float32_t agc_valbuf[IQ_BLOCK_SIZE]; audio_block_t a_buffer[2]; } adb;
static uint8_t pmr171_tx_comp;
#define PMR171_EQ_PEAKS 3
static int pmr171_eq_tx[PMR171_EQ_PEAKS];
static int eq_clears;
static void Pmr171Afx_TxRest(void) { eq_clears++; }
static void UsbdAudio_TxRest(void) {}
static void TxProcessor_LimiterClear(void) {}
static float32_t fm_hpf_prev_a, fm_hpf_prev_b;
static void FreqShift(float32_t *i, float32_t *q, int n, int hz) { (void)i; (void)q; (void)n; (void)hz; }   /* only turns I and Q */
#define pow10f(x) powf(10.0f, (x))
static void arm_scale_f32(const float32_t *a, float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * k; }
static void arm_fill_f32(float32_t k, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = k; }
static void arm_copy_f32(const float32_t *a, float32_t *b, uint32_t n) { memmove(b, a, n * sizeof *a); }
static void arm_mult_f32(const float32_t *a, const float32_t *c, float32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = a[i] * c[i]; }
static void arm_fir_f32(arm_fir_instance_f32 *f, const float32_t *a, float32_t *b, uint32_t n)   /* the state is all in pState, as CMSIS has it */
{
    const unsigned t = f->numTaps;
    float32_t x[B];
    memcpy(x, a, n * sizeof *a);
    memcpy(f->pState + t - 1, x, n * sizeof *x);
    for (uint32_t k = 0; k < n; k++) {
        float32_t s = 0;
        for (unsigned j = 0; j < t; j++) s += f->pState[k + j] * f->pCoeffs[j];
        b[k] = s;
    }
    memmove(f->pState, f->pState + n, (t - 1) * sizeof *x);
}
static arm_fir_instance_f32 Fir_Tx_Hilbert_I, Fir_Tx_Hilbert_Q;
static float32_t iir_tx_state[IIR_TX_STATE_ARRAY_SIZE];

void Pmr171AmLin_Start(void);
void Pmr171AmLin_Block(float *a, unsigned n);
void Pmr171AmLin_Power(void);
#include TXPK_LEVELS       /* audio_driver.h */
static float32_t audio_delay_buffer[AUDIO_DELAY_BUFSIZE];
#include TXPK_TAPS         /* iq_tx_filter.c */
#include TXPK_UHSDRLEVEL
#include TXPK_COMP
#include AMB_IIR           /* iir_2k7_tx_bpf.c: the voice filter */
#include AMB_STATE         /* audio_filter.c: the Hilbert filter's state and its clear */
#include AMB_CODE          /* tx_processor.c: the ALC, the AM modulator, TxProcessor_PrepareRun */
static void lattice(const arm_iir_lattice_instance_f32 *f, float *st, float *b, int n)
{
    const int m1 = f->numStages;
    for (int s = 0; s < n; s++) {
        float x = b[s], acc = 0, ng[17];
        for (int m = m1; m >= 1; m--) {
            const float k = f->pkCoeffs[m1 - m];
            x -= k * st[m - 1];
            ng[m] = k * x + st[m - 1];
            acc += ng[m] * f->pvCoeffs[m1 - m];
        }
        acc += x * f->pvCoeffs[m1];
        st[0] = x;
        for (int m = 1; m < m1; m++) st[m] = ng[m];
        b[s] = acc;
    }
}

/* --- the glue, its neighbours made up --- */
#define rfp_board_known(b) board_known
#define __DMB() (void)0
static int board_known = 1;
static struct { uint8_t model, a; } pmr171_board = { EEPROMCAL_MODEL_PMR171, 2u };
static struct { uint8_t ok, range; } pmr171_txcal = { 1u, 1u };
static uint8_t band_now = 5;
static uint32_t dial_now = 14200000u;
/* 6 m as it will be once measured: a slot with a table (20 m's), which 4 m shares and must not read */
static uint8_t six_slot(uint8_t slot, uint32_t hz) { return slot == 5u && hz >= 60000000u ? PWRTAB_SLOT_4M : pwrtab_watts_slot(slot, hz); }
#define pwrtab_watts_slot six_slot
static float volts_now = 12.0f, factor25 = 0.303f;
static float Pmr171Meters_RxVolts(void) { static float v; if (ts.txrx_mode == TRX_MODE_RX) v = volts_now; return v; }   /* rxvolts.h */
static int vu_curve;     /* vu-2m-next: on 2 m, whose curve is undone later: the volts go through as they are */
static int Pmr171TxCarrier_CurveOn(void) { return vu_curve; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return dial_now; }
static int Pmr171EepromCal_HfFactor(uint32_t hz, uint8_t step, float *f) { (void)hz; *f = factor25 * (float)step / 25.0f; return factor25 > 0 ? 1 : -1; }
static uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *o) { (void)hz; (void)o; return band_now; }
static int builds;
static int counted_build(amlin_map_t *m, wattstab_key_t k, float v, float p) { builds++; return amlin_map_build(m, k, v, p); }
#define amlin_map_build counted_build
#define FM_LPF_STAGES 3
static struct { float32_t *pState; } fm_lpf = { (float32_t [4 * FM_LPF_STAGES]) { 0 } };
#include AMB_GLUE
#include AMB_MOD

static int fails, checks, verbose;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* --- the PA: a band's readings, step to watts, straight in logs between them and on under the last --- */
struct pa { int n; double p[32], w[32]; };
static struct pa pas[4][10];           /* sets A to D */
static const int metres[10] = { 160, 80, 60, 40, 30, 20, 17, 15, 12, 10 };
static void readings(const char *path)
{
    char ln[512];
    double steps[4][32];
    int ns[4] = { 0 };
    FILE *f = fopen(path, "r");
    if (!f) { printf("no %s\n", path); exit(2); }
    while (fgets(ln, sizeof ln, f)) {
        char *t = strtok(ln, " \n");
        if (!t || *t == '#' || !strcmp(t, "drive")) continue;
        const int st = !strcmp(t, "steps");
        if (st) t = strtok(NULL, " \n");
        const int s = t[0] - 'A';
        if (s < 0 || s > 3 || t[1]) continue;
        if (st) { ns[s] = 0; while ((t = strtok(NULL, " \n"))) steps[s][ns[s]++] = atof(t); continue; }
        const int m = atoi(strtok(NULL, " \n"));
        int b = 0;
        while (b < 10 && metres[b] != m) b++;
        if (b == 10 || (s == 0 && m == 60)) continue;      /* set A's 60 m is in the 80 m slot */
        struct pa *p = &pas[s][b];
        for (int i = 0; (t = strtok(NULL, " \n")); i++)
            if (*t != '-' && atof(t) > 0) { p->p[p->n] = steps[s][i]; p->w[p->n++] = atof(t); }
    }
    fclose(f);
    for (int s = 0; s < 4; s++)
        for (int b = 0; b < 10; b++) {
            struct pa *p = &pas[s][b], q = { 0 };
            for (int i = 0; i < p->n; i++)
                for (int j = i + 1; j < p->n; j++)
                    if (p->p[j] > p->p[i]) { const double x = p->p[i], y = p->w[i]; p->p[i] = p->p[j]; p->w[i] = p->w[j]; p->p[j] = x; p->w[j] = y; }
            for (int i = 0; i < p->n; i++)                  /* from the top down, only what falls: the rest is the meter's floor */
                if (!q.n || p->w[i] < q.w[q.n - 1]) { q.p[q.n] = p->p[i]; q.w[q.n++] = p->w[i]; }
            *p = q;
        }
    for (int b = 0; b < 10; b++) {
        struct pa *p = &pas[1][b], *a = &pas[0][b];         /* 13.8 V: read from step 13 up; under it as at 12.0 V */
        for (int i = 0; p->n && i < a->n; i++) if (a->p[i] <= 10) { p->p[p->n] = a->p[i]; p->w[p->n++] = a->w[i]; }
        for (int i = 0; i < pas[2][b].n; i++) pas[2][b].p[i] *= .875;   /* read on FM */
        for (int r = 0; b == 1 && r < 2; r++)                /* read under the drive limit 80 m had */
            for (int i = 0; i < pas[r][b].n; i++) pas[r][b].p[i] *= .7262;
    }
}
static double pa_watts(const struct pa *p, double pos)
{
    if (pos <= 0) return 0;
    if (pos >= p->p[0]) return p->w[0];
    int i = 1;
    while (i < p->n - 1 && pos < p->p[i]) i++;
    return exp(log(p->w[i]) + log(pos / p->p[i]) * log(p->w[i - 1] / p->w[i]) / log(p->p[i - 1] / p->p[i]));
}

/* --- an over through the real code --- */
#define N 24000
static float env[N], tone[N];          /* the drive, 1 the step's */
static void filters(void)
{
    Fir_Tx_Hilbert_I = (arm_fir_instance_f32){ (uint16_t)iq_tx_wide.num_taps, Fir_Tx_Hilbert_State_I, iq_tx_wide.i };
    Fir_Tx_Hilbert_Q = (arm_fir_instance_f32){ (uint16_t)iq_tx_wide.num_taps, Fir_Tx_Hilbert_State_Q, iq_tx_wide.q };
}
static void over(const float *in, int n, double level)
{
    TxProcessor_PrepareRun();          /* all that a key-up resets */
    for (int b = 0; b + B <= n; b += B) {
        float *a = adb.a_buffer[0];
        for (int k = 0; k < B; k++) a[k] = in ? roundf((float)(in[b + k] * level) * 32767.0f) : 0;
        lattice(&IIR_TX_SOPRANO, iir_tx_state, a, B);
        TxProcessor_VoiceCompressor(a, B, AM_ALC_GAIN_CORRECTION);
        TxProcessor_AM(a, &adb.iq_buf, B, 12000);
        for (int k = 0; k < B; k++) env[b + k] = (float)(hypot(adb.iq_buf.i_buffer[k], adb.iq_buf.q_buffer[k]) * AM_GAIN_COMP / 32768.0);
    }
}

struct meas { double c, pep, mean, mod, d2, d3, cut, low; int far; };
static struct meas measure(const float *e, const struct pa *p, double pos, double off)   /* 0.1 s of a 1 kHz tone */
{
    static double v[4800];
    struct meas m = { 0 };
    for (int k = 0; k < 4800; k++) {
        const double w = pa_watts(p, pos * off * e[k]);
        v[k] = sqrt(w);
        m.mean += w / 4800;
        if (w > m.pep) m.pep = w;
    }
    m.low = 9;
    for (int k = 0; k < 4800; k++) { m.cut += v[k] < 0.1 * sqrt(m.pep) ? 1 / 48.0 : 0; if (v[k] < m.low * sqrt(m.pep)) m.low = v[k] / sqrt(m.pep); }
    double a[24];
    for (int h = 0; h < 24; h++) {
        double c = 0, s = 0;
        for (int k = 0; k < 4800; k++) { c += v[k] * cos(2 * M_PI * h * k / 48); s += v[k] * sin(2 * M_PI * h * k / 48); }
        a[h] = hypot(c, s) / 4800;
    }
    m.c = a[0] * a[0];
    m.mod = 2 * a[1] / a[0];
    m.d2 = 20 * log10(a[2] / a[0] + 1e-9);
    m.d3 = -200;
    for (int h = 3; h < 24; h++) {
        const double d = 20 * log10(a[h] / a[0] + 1e-9);
        if (d > m.d3) m.d3 = d;
        if (d > -30) m.far = h;
    }
    return m;
}
static double db(double a, double b) { return 10 * log10(a / b); }

/* AM as it was at 57f44ec8d: the carrier at 0.499 of the step's drive, the audio straight on it. @aramder's readings of 25 Dec 2026 */
static void test_model(void)
{
    static const struct { double depth, pos, pep, mean, mod, d2, d3, cut; } r[] = {
        { 0.956, 20, 14.4, 5.78, 1.32, -22.9, -16.7, 41 }, { 0.455, 20, 11.5, 4.13, 1.14, 0, 0, 29 },
        { 0.956, 15, 0, 3.33, 0, 0, 0, 0 }, { 0.455, 15, 0, 1.06, 0, 0, 0, 0 },
        { 0.956, 25, 0, 7.13, 0, 0, 0, 0 }, { 0.455, 25, 0, 6.88, 0, 0, 0, 0 } };
    const struct pa *p = &pas[0][5];
    CHECK(pa_watts(p, 10 * .499) < .005 && fabs(db(pa_watts(p, 15 * .499), .171)) < .3 && fabs(db(pa_watts(p, 20 * .499), 2.05)) < .5,
          "the bench's carriers: %.4f %.3f %.2f W", pa_watts(p, 10 * .499), pa_watts(p, 15 * .499), pa_watts(p, 20 * .499));
    for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++) {
        for (int k = 0; k < 4800; k++) env[k] = (float)(.499 * (1 + r[i].depth * sin(2 * M_PI * k / 48)));
        const struct meas m = measure(env, p, r[i].pos, 1);
        if (verbose) printf("as it was, %.3f at step %.0f: PEP %.1f, mean %.2f W, %.0f %%, %.1f, %.1f dBc, cut %.0f %%\n", r[i].depth, r[i].pos, m.pep, m.mean, 100 * m.mod, m.d2, m.d3, m.cut);
        CHECK(fabs(db(m.mean, r[i].mean)) < .4, "mean %.2f W, the bench %.2f", m.mean, r[i].mean);
        if (r[i].pep > 0) CHECK(fabs(db(m.pep, r[i].pep)) < .5 && fabs(m.mod - r[i].mod) < .06 && fabs(m.cut - r[i].cut) < 3, "PEP %.1f W, %.0f %%, cut %.0f %%", m.pep, 100 * m.mod, m.cut);
        if (r[i].d2 < 0) CHECK(fabs(m.d2 - r[i].d2) < 3 && fabs(m.d3 - r[i].d3) < 1.5, "at 2 and 3 kHz %.1f, %.1f dBc", m.d2, m.d3);
    }
}

static void set_drive(int band, double volts, double pos)   /* the glue's own way: the factor, the supply before the key-up */
{
    band_now = (uint8_t)band;
    volts_now = (float)volts;
    ts.dmod_mode = DEMOD_AM;
    ts.txrx_mode = TRX_MODE_RX;
    ts.tx_power_factor = (float)(factor25 * pos / 25);
    Pmr171AmLin_Power();
}
/* the worst of a set: the carrier's two ends, the full tone's depth, its lines past 3 kHz, its lowest volts and its peak over the step's */
static struct { double c0, c1, mod, d3, low, pep; } worst;
static void fresh(void) { worst.c0 = 99; worst.c1 = -99; worst.mod = worst.pep = 0; worst.d3 = -200; worst.low = 9; }
static void say(const char *what) { printf("ambench: %s: carrier %+.2f to %+.2f dB of a quarter, a full tone to %.0f %%, %.0f dBc past 3 kHz, never under %.1f %% of the peak's volts, peak %+.2f dB of the step\n", what, worst.c0, worst.c1, 100 * worst.mod, worst.d3, 100 * worst.low, worst.pep); }
static int judge(const char *what, const struct pa *p, int band, double pos, double off, int hold)
{
    const double top = pa_watts(p, pos);
    over(NULL, 4800, 0);
    const double c = pa_watts(p, pos * off * env[4700]);
    over(tone, 19200, .7079);                             /* the bench's full tone, -3 dBFS */
    const struct meas m = measure(env + 14400, p, pos, off);
    over(tone, 19200, .1778);                             /* and its moderate one, -15 */
    const struct meas q = measure(env + 14400, p, pos, off);
    if (verbose)
        printf("%-10s %3d m pos %4.1f: %6.3f W, carrier %6.3f (%+.2f dB of a quarter), tone %3.0f %%, PEP %6.3f, %5.1f dBc at 2 kHz, %5.1f past, cut %2.0f %%; -15 dBFS %3.0f %%\n",
               what, metres[band], pos, top, c, db(c, top / 4), 100 * m.mod, m.pep, m.d2, m.d3, m.cut, 100 * q.mod);
    const double dc = db(c, top / 4), dp = db(m.pep, top);
    if (dc < worst.c0) worst.c0 = dc;
    if (dc > worst.c1) worst.c1 = dc;
    if (m.mod > worst.mod) worst.mod = m.mod;
    if (m.d3 > worst.d3) worst.d3 = m.d3;
    if (m.low < worst.low) worst.low = m.low;
    if (worst.pep == 0 || dp > worst.pep) worst.pep = dp;
    if (!hold) return 0;
    CHECK(fabs(db(c, top / 4)) <= 1, "%s %d m step %.0f: carrier %.3f W of %.3f", what, metres[band], pos, c, top);
    CHECK(m.mod <= .95 && m.mod > .75 && q.mod < .55, "%s %d m step %.0f: %.0f %%, moderate %.0f %%", what, metres[band], pos, 100 * m.mod, 100 * q.mod);
    /* a true 90 % tone is under a tenth of its peak for 17 % of the cycle, and 5 % of it at its lowest */
    CHECK(m.low > .02 && m.cut < 20 && m.d3 <= -30, "%s %d m step %.0f: lowest %.3f of the peak's volts, under a tenth %.0f %%, %.1f dBc past 3 kHz", what, metres[band], pos, m.low, m.cut, m.d3);
    CHECK(m.pep <= top * 1.0001, "%s %d m step %.0f: PEP %.3f W over %.3f", what, metres[band], pos, m.pep, top);
    return 0;
}

static void test_keyup(void)
{
    set_drive(5, 12.0, 20);
    over(NULL, 4800, 0);
    const double c = env[4700];
    for (int after = 0; after < 2; after++) {
        over(tone, 24000 - 24000 % 1 - (after ? 0 : 320), .7079);                  /* an over that ends in a tone, at two places in it */
        const int was = eq_clears;
        over(NULL, 960, 0);
        double top = 0;
        int back = 0;
        for (int k = 0; k < 960; k++) { if (env[k] > top) top = env[k]; back += k && env[k] < env[k - 1] - 1e-4; }
        CHECK(top <= c * 1.001 && back == 0 && eq_clears == was + 1, "a key-up after a tone: most %.3f of the step's drive, the carrier %.3f, %d falls", top, c, back);
        CHECK(pa_watts(&pas[0][5], 20 * env[40]) < .05, "the carrier rises over 5 ms: %.2f W after 0.8 ms", pa_watts(&pas[0][5], 20 * env[40]));
        CHECK(fabs(env[400] - c) < .002, "and is there after 8 ms: %.3f", env[400]);
    }
    over(tone, 4800, 1);
    double top = 0;
    for (int k = 0; k < 4800; k++) if (env[k] > top) top = env[k];
    CHECK(top <= 1.00001, "a tone from the first sample: %.4f of the step's drive", top);
}

/* the limiter: whatever comes in, the envelope stays inside the depth, by gain */
static void test_limit(void)
{
    static amlin_map_t line;
    amlin_t s;
    uint32_t r = 1;
    for (unsigned i = 0; i <= AMLIN_N; i++) line.f[i] = (float)i / (float)AMLIN_N;
    for (int c = 0; c < 4; c++) {
        double hi = 0, lo = 9;
        amlin_start(&s);
        for (int b = 0; b < 2000; b++) {
            float x[B];
            for (int k = 0; k < B; k++) {
                r = r * 1664525u + 1013904223u;
                const double t = (b * B + k) / FS, u = (int32_t)r / 2147483648.0;
                x[k] = (float)(c == 0 ? 3 * u : c == 1 ? (b / 7 % 5 == 0 ? 40 * u : .01 * u) : c == 2 ? 1.6 * sin(2 * M_PI * 300 * t) : sin(2 * M_PI * 150 * t) > 0 ? 2 : -2);
            }
            amlin_run(&s, &line, x, x, B);
            if (b > 10) for (int k = 0; k < B; k++) { const double e = x[k] * 1.9; if (e > hi) hi = e; if (e < lo) lo = e; }
        }
        CHECK(hi <= 1.9001 && lo >= .0999 && hi > 1.75 && lo < .25, "sound %d: the envelope %.4f to %.4f of the carrier", c, lo, hi);
    }
    amlin_start(&s);
    float x[B];
    for (int b = 0; b < 40; b++) { for (int k = 0; k < B; k++) x[k] = b == 20 ? NAN : b == 25 ? INFINITY : 0; amlin_run(&s, &line, x, x, B);
        for (int k = 0; k < B; k++) if (!(x[k] >= 0 && x[k] <= 1)) { CHECK(0, "not a number in, %f out", (double)x[k]); b = 99; break; } }
    for (int b = 0; b < 400; b++) { memset(x, 0, sizeof x); amlin_run(&s, &line, x, x, B); }
    CHECK(fabs(x[0] * 1.9 - 1) < 1e-4, "and the carrier after it: %.3f", x[0] * 1.9);
}

static void test_glue(void)
{
    amlin_map_t m, plain;
    amlin_map_plain(&plain);
    set_drive(5, 12.0, 20);
    const int n = builds;
    set_drive(5, 12.0, 20);
    CHECK(builds == n, "the same drive makes no map again");
    set_drive(3, 12.0, 20); set_drive(3, 13.8, 20); set_drive(3, 13.8, 10);
    CHECK(builds == n + 3, "the band, the supply and the drive each make one: %d", builds - n);
    amlin_map_build(&m, (wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2u, 1u, 3u }, 13.8f, 10);
    double off = 0;
    for (unsigned i = 0; i <= AMLIN_N; i++) off = fmax(off, fabs(m.f[i] - am_map[am_live].f[i]));
    CHECK(off < .002, "the map is the table's for that band, supply and step: %.4f off", off);
    volts_now = 11.0f;
    ts.txrx_mode = TRX_MODE_TX;
    const int k = builds;
    Pmr171AmLin_Power();
    CHECK(builds == k, "keyed, the supply the PA pulls down is not looked at");
    ts.tx_power_factor *= .5f;
    Pmr171AmLin_Power();
    CHECK(builds == k + 1 && am_map[am_live].f[AMLIN_N] <= 1, "keyed, a lower drive makes one");
    for (int c = 0; c < 4; c++) {                         /* no table: the plain map */
        board_known = c != 0; pmr171_txcal.ok = c != 1; pmr171_board.a = c == 2 ? 1u : 2u;
        set_drive(c == 3 ? 12 : 5, 12.0 + c, 20);
        CHECK(memcmp(&am_map[am_live], &plain, sizeof plain) == 0, "no table, case %d: the plain map", c);
    }
    board_known = 1; pmr171_txcal.ok = 1u; pmr171_board.a = 2u;
    factor25 = 0; set_drive(5, 12.0, 20); factor25 = .303f;
    CHECK(memcmp(&am_map[am_live], &plain, sizeof plain) == 0, "no factor: the plain map");
    dial_now = 50400000u; set_drive(5, 12.0, 15);
    CHECK(memcmp(&am_map[am_live], &plain, sizeof plain) != 0, "6 m's slot with a table: its map");
    dial_now = 70250000u; set_drive(5, 12.0, 15);
    CHECK(memcmp(&am_map[am_live], &plain, sizeof plain) == 0, "4 m by that slot: the plain map");
    dial_now = 14200000u;
    set_drive(5, 12.0, 15);
    vu_curve = 1; Pmr171AmLin_Power();                    /* vu-2m-next: the same drive on 2 m: the volts as they are, the curve undone later */
    double line = 0;
    for (unsigned i = 0; i <= AMLIN_N; i++) line = fmax(line, fabs(am_map[am_live].f[i] - (double)i / AMLIN_N));
    CHECK(line < 1e-6, "2 m: a straight map: %.4f off", line);
    vu_curve = 0; Pmr171AmLin_Power();
    line = 0;
    for (unsigned i = 0; i <= AMLIN_N; i++) line = fmax(line, fabs(am_map[am_live].f[i] - (double)i / AMLIN_N));
    CHECK(line > .01, "and HF's own again after it");
    const int d = builds;
    ts.dmod_mode = DEMOD_USB; ts.tx_power_factor = .1f;
    Pmr171AmLin_Power();
    CHECK(builds == d, "no map in another mode");
    for (int b = 0; b < 10; b++)                          /* every map rises, up to the step's drive and never over it */
        for (int st = 1; st <= 30; st++) {
            amlin_map_build(&m, (wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2u, (uint8_t)(st & 1), (uint8_t)b }, 12.9f, (float)st);
            int bad = !(m.f[0] > 0) || fabs(m.f[AMLIN_N] - (st > 25 ? 25.0 / st : 1)) > 1e-5;
            for (unsigned i = 1; i <= AMLIN_N; i++) bad += !(m.f[i] >= m.f[i - 1]);
            CHECK(!bad, "%d m step %d: the map from %.3f to %.3f", metres[b], st, m.f[0], m.f[AMLIN_N]);
        }
}

/* batch-12: AM asked for in watts, as wattset asks the table: the figure is the peak, the carrier about a quarter */
static void test_watts(void)
{
    static const double ask[] = { 1, 5, 10, 20 };
    for (int v = 0; v < 2; v++)
        for (int b = 0; b < 10; b++)
            for (int i = 0; i < 4; i++) {
                const struct pa *p = &pas[v ? 1 : b == 2 ? 3 : 0][b];
                if (!p->n) continue;
                const float volts = v ? 13.8f : 12.0f;
                const wattstab_drive_t w = wattstab_drive((wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2u, 1u, (uint8_t)b }, PWRTAB_K_AM, volts, (float)ask[i]);
                set_drive(b, volts, w.pos);
                over(NULL, 4800, 0);
                const double c = pa_watts(p, w.pos * env[4700]);
                over(tone, 19200, .7079);
                const struct meas m = measure(env + 14400, p, w.pos, 1);
                if (verbose || b == 5)
                    printf("ambench: %d m, %.1f V, %.0f W asked: peak %.2f W, carrier %.2f W, a full tone %.0f %%%s\n", metres[b], (double)volts, ask[i],
                           m.pep, c, 100 * m.mod, w.st == WATTSTAB_MAX ? " (the band's most)" : "");
                /* 13.8 V was read from step 13 up: under it the readings are 12.0 V's, so 1 W comes out lower */
                CHECK(m.pep <= w.watts * 1.06 && m.pep >= w.watts * (v ? .8 : .87), "%d m %.1f V %.0f W: peak %.2f W of %.2f", metres[b], (double)volts, ask[i], m.pep, (double)w.watts);
                CHECK(fabs(db(c, w.watts / 4)) <= 1, "%d m %.1f V %.0f W: carrier %.2f W of a peak of %.2f", metres[b], (double)volts, ask[i], c, (double)w.watts);
            }
    /* the drive changed while keyed: until the new map is made (time not measured) and out of the limiter, 2 ms more, the old one
     * goes with the new factor: its peak is still the new drive's, no more */
    set_drive(5, 12.0, 25);
    for (int i = 0; i < 4; i++) {
        const float pos = wattstab_drive((wattstab_key_t){ EEPROMCAL_MODEL_PMR171, 2u, 1u, 5u }, PWRTAB_K_AM, 12.0f, (float)ask[i]).pos;
        double top = 0;
        over(tone, 19200, 1);                              /* the map is step 25's still */
        for (int k = 0; k < 19200; k++) top = fmax(top, env[k]);
        const struct meas m = measure(env + 14400, &pas[0][5], pos, 1);
        printf("ambench: 20 m, step 25's map at %.0f W's drive: peak %.2f W, carrier %.2f W\n", ask[i], m.pep, m.c);
        CHECK(top <= 1.00001 && m.pep <= pa_watts(&pas[0][5], pos) * 1.0001, "an old map: %.4f of the drive", top);
    }
}

/* the carrier's 5 ms rise holds the drive too, on the plain map as well (it gives 0.34 of the drive for no volts) */
static void test_rise(void)
{
    static amlin_t a;
    static float in[AMLIN_BLOCK], out[AMLIN_BLOCK];
    amlin_map_t m;
    amlin_map_plain(&m);
    amlin_start(&a);
    unsigned n = 0;
    float last = 0.0f, first = 1.0f;
    while (n < 2u * AMLIN_RAMP) {
        amlin_run(&a, &m, in, out, AMLIN_BLOCK);
        for (unsigned i = 0; i < AMLIN_BLOCK; i++, n++) {
            const float r = n + 1u < AMLIN_RAMP ? (float)(n + 1u) / (float)AMLIN_RAMP : 1.0f;
            if (n == 0) first = out[i];
            CHECK(out[i] >= last - 1e-6f && out[i] <= r * r * (3.0f - 2.0f * r) + 1e-6f, "the rise at sample %u: %.3f", n, (double)out[i]);
            last = out[i];
        }
    }
    CHECK(first < 0.001f && fabsf(last - 0.499f) < 0.001f, "the plain map's rise: %.3f to %.3f", (double)first, (double)last);
}

/* where there is no table (another board, and 6 m, 2 m and 70 cm on the one that has it), at every step: with no audio
 * the drive is never over half the step's, from the key-up on, and with the loudest never over the step's */
static void test_no_table(void)
{
    static const struct { uint8_t variant, band; } at[] = { { 1u, 5 }, { 1u, 0 }, { 2u, 10 }, { 2u, 11 }, { 2u, 12 } };
    amlin_map_t plain;
    amlin_map_plain(&plain);
    for (unsigned c = 0; c < sizeof at / sizeof at[0]; c++) {
        pmr171_board.a = at[c].variant;
        for (int s = 1; s <= 30; s++) {
            double idle = 0, top = 0, low = 1;
            set_drive(at[c].band, 12.0, s);
            CHECK(memcmp(&am_map[am_live], &plain, sizeof plain) == 0, "variant %d, band %d, step %d: the plain map", at[c].variant, at[c].band, s);
            if (s % 5) continue;
            over(NULL, 4800, 0);
            for (int k = 0; k < 4800; k++) idle = fmax(idle, env[k]);
            CHECK(idle <= .5 && idle > .49, "variant %d, band %d, step %d: with no audio %.4f of the step's drive", at[c].variant, at[c].band, s, idle);
            over(tone, 19200, 1);
            for (int k = 0; k < 19200; k++) { top = fmax(top, env[k]); if (k > 9600) low = fmin(low, env[k]); }
            CHECK(top <= 1 && top > .6 && low < .4, "variant %d, band %d, step %d: with the loudest %.3f to %.3f of the step's drive", at[c].variant, at[c].band, s, low, top);
        }
    }
    /* on the PA with readings: from step 20 up the tone is not cut off, and doesn't spread */
    pmr171_board.a = 1u;
    for (int b = 0; b < 10; b++)
        for (int s = 20; b != 2 && s <= 25; s += 5) {
            set_drive(b, 12.0, s);
            over(tone, 19200, .7079);
            const struct meas m = measure(env + 14400, &pas[0][b], s, 1);
            CHECK(m.cut == 0 && m.d3 < -35 && m.mod < .9, "no table, %d m step %d: cut %.0f %%, %.1f dBc past 3 kHz, %.0f %%", metres[b], s, m.cut, m.d3, 100 * m.mod);
        }
    pmr171_board.a = 2u;
}

int main(int argc, char **argv)
{
    static const int st[] = { 10, 13, 16, 20, 25 };
    verbose = argc > 2 && !strcmp(argv[1], "-v");
    if (argc < 2) return 2;
    readings(argv[argc - 1]);
    for (int k = 0; k < N; k++) tone[k] = (float)sin(2 * M_PI * k / 48);
    ts.tx_comp_level = 2; ts.alc_tx_postfilt_gain = 1; ts.alc_decay = 10;    /* the compressor's default */
    AudioManagement_CalcTxCompLevel();
    filters();
    test_model();
    test_rise();
    fresh();
    for (int b = 0; b < 10; b++)
        for (int s = 0; s < 5; s++) {
            set_drive(b, 12.0, st[s]);
            judge("12.0 V", &pas[b == 2 ? 3 : 0][b], b, st[s], 1, 1);
        }
    say("12.0 V, steps 10 to 25");
    fresh();
    for (int b = 0; b < 10; b++) for (int s = 1; s < 5; s++) if (pas[1][b].n) { set_drive(b, 13.8, st[s]); judge("13.8 V", &pas[1][b], b, st[s], 1, 0); }
    say("13.8 V, steps 13 to 25");
    fresh();
    pmr171_txcal.range = 0u;
    for (int b = 0; b < 10; b++) for (int s = 1; s < 4; s++) if (pas[2][b].n) { set_drive(b, 13.0, st[s]); judge("range 0", &pas[2][b], b, st[s], 1, 0); }
    pmr171_txcal.range = 1u;
    say("range 0, steps 13 to 20");
    {                                                      /* how it stands on a radio that isn't the table's */
        for (int b = 0; b < 10; b += 5)
            for (int o = -1; o <= 1; o += 2) { fresh(); set_drive(b, 12.0, 20); judge(o < 0 ? "drive -5 %" : "drive +5 %", &pas[0][b], b, 20, 1 + .05 * o, 0); say(b ? o < 0 ? "20 m, a PA 5 % less sensitive" : "20 m, 5 % more" : o < 0 ? "160 m, a PA 5 % less sensitive" : "160 m, 5 % more"); }
        fresh();
        pmr171_board.a = 1u;                               /* no table: the plain map, on the same bands */
        for (int b = 0; b < 10; b++) for (int s = 0; s < 5; s += 3) if (b != 2) { set_drive(b, 12.0, st[s]); judge("plain", &pas[0][b], b, st[s], 1, 0); }
        say("no table, steps 10 and 20");
        pmr171_board.a = 2u;
    }
    test_watts();
    test_keyup();
    test_limit();
    test_glue();
    test_no_table();
    printf("ambench: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
