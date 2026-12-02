/* WSPR receive: 12 kHz audio mixed down from 1500 Hz and decimated 32:1 to a
 * 375 Hz complex baseband held as int16 in the mode arena (114 s, 171 000 B);
 * then the band search (averaged 512-point spectra, wsprd's layout), a coarse
 * sync per peak with a drift search, a fine sync on the exact symbols, soft
 * symbols and Fano; each decoded signal taken out and the band searched again.
 * The approach follows K1JT's wsprd (WSJT-X, GPLv3); the code is our own. */
#include <math.h>
#include <string.h>
#include "wspr.h"

#define PI_F    3.14159265358979f
#define NFFT    512
#define NSTEP   ((WSPR_WIN_N - NFFT) / 128 + 1)          /* 330 half-symbol steps */
#define DF      ((float)WSPR_BB_FS / NFFT)                /* 0.732 Hz */
#define NBAND   137                                       /* bins either side: 100 Hz */
#define DELAY   8.6f                                      /* the filters' delay, baseband samples */
#define MINSYNC 0.08f
#define NSPG    17                                        /* coarse bins a peak: cb-8..cb+8 */
#define N_FLOATS (1024 + 512 + 1024 + 512 + 512 + 512 + NSPG * NSTEP + 2048 + 162 + 3 * WSPR_MAX_CAND)
#define WORK_BYTES (N_FLOATS * 4 + 164 + WSPR_FANO_WORK)
#define IQ_BYTES  ((size_t)WSPR_WIN_N * 4)

struct dec {
    const int16_t *iq;
    float *tw, *win, *fft, *avg, *sm, *tmp, *spg, *W, *fs, *cand;
    uint8_t *soft; void *fano;
};

size_t wspr_rx_bytes(void) { return IQ_BYTES + WORK_BYTES; }

static void lowpass(float *c, int n, float fc_over_fs)
{
    float s = 0;
    for (int t = 0; t < n; t++) {
        float x = (float)t - (float)(n - 1) / 2.0f, a = 2.0f * PI_F * (float)t / (float)(n - 1);
        float h = x == 0.0f ? 2.0f * fc_over_fs : sinf(2.0f * PI_F * fc_over_fs * x) / (PI_F * x);
        c[t] = h * (0.42f - 0.5f * cosf(a) + 0.08f * cosf(2.0f * a));
        s += c[t];
    }
    for (int t = 0; t < n; t++) c[t] /= s;
}

enum wspr_rc wspr_rx_open(struct wspr_rx *r, struct arena *a)
{
    memset(r, 0, sizeof *r);
    if (arena_claim(a, ARENA_WSPR) != ARENA_OK) return WSPR_BUSY;
    r->a = a;
    r->iq = arena_take(a, ARENA_WSPR, IQ_BYTES, 8);
    r->work = r->iq ? arena_take(a, ARENA_WSPR, WORK_BYTES, 8) : NULL;
    if (!r->work) { arena_release(a, ARENA_WSPR); r->a = NULL; return WSPR_NO_ROOM; }
    lowpass(r->c1, 48, 650.0f / 12000.0f);
    lowpass(r->c2, 64, 187.5f / 1500.0f);
    r->gain = 32768.0f;
    r->passes = 2;
    r->cand_max = WSPR_MAX_CAND; r->drift_max = WSPR_DRIFT_MAX; r->fano_cyc = WSPR_FANO_CYC;
    return WSPR_OK;
}

void wspr_rx_close(struct wspr_rx *r)
{
    if (r->a) arena_release(r->a, ARENA_WSPR);
    r->a = NULL; r->iq = NULL; r->work = NULL;
}

static const float mc[8] = { 1, 0.70710678f, 0, -0.70710678f, -1, -0.70710678f, 0, 0.70710678f };
static const float ms[8] = { 0, -0.70710678f, -1, -0.70710678f, 0, 0.70710678f, 1, 0.70710678f };

static int16_t sat16(float v) { return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)lrintf(v); }

static void push(struct wspr_rx *r, float x)
{
    uint32_t ph = r->ph++, k = ph & 7, j1 = ph % 48;
    r->h1[0][j1] = x * mc[k]; r->h1[1][j1] = x * ms[k];
    if (k != 7) return;
    float yi = 0, yq = 0;
    for (uint32_t t = 0, j = j1; t < 48; t++, j = j ? j - 1 : 47) { yi += r->c1[t] * r->h1[0][j]; yq += r->c1[t] * r->h1[1][j]; }
    uint32_t n2 = ph >> 3, j2 = n2 % 64;
    r->h2[0][j2] = yi; r->h2[1][j2] = yq;
    if ((n2 & 3) != 3 || r->n >= WSPR_WIN_N) return;
    float zi = 0, zq = 0;
    for (uint32_t t = 0, j = j2; t < 64; t++, j = j ? j - 1 : 63) { zi += r->c2[t] * r->h2[0][j]; zq += r->c2[t] * r->h2[1][j]; }
    r->iq[2 * r->n] = sat16(zi * r->gain); r->iq[2 * r->n + 1] = sat16(zq * r->gain);
    r->n++;
}

static int64_t floor_slot(int64_t ms) { int64_t q = ms / WSPR_SLOT_MS; if (ms % WSPR_SLOT_MS < 0) q--; return q * WSPR_SLOT_MS; }

static void start(struct wspr_rx *r, int64_t w)
{
    memset(r->h1, 0, sizeof r->h1); memset(r->h2, 0, sizeof r->h2);
    r->ph = 0; r->n = 0; r->win_ms = w; r->state = WSPR_RX_REC;
}

int wspr_rx_feed(struct wspr_rx *r, const float *x, uint32_t n, int64_t utc_ms)
{
    if (!r->iq || r->state == WSPR_RX_FULL) return WSPR_EV_NONE;
    uint32_t i = 0;
    if (r->state == WSPR_RX_REC) {
        int64_t d = utc_ms - (r->win_ms + r->ph / 12);
        if (d < -WSPR_JUMP_MS || d > WSPR_WIN_MS) r->state = WSPR_RX_IDLE;      /* a jump: start over */
        else if (d > WSPR_JUMP_MS) for (int64_t z = d * 12; z > 0 && r->n < WSPR_WIN_N; z--) push(r, 0.0f);
    }
    if (r->state == WSPR_RX_IDLE) {
        int64_t w = floor_slot(utc_ms), late = utc_ms - w;
        if (late <= WSPR_LATE_MS) { start(r, w); for (int64_t z = late * 12; z > 0; z--) push(r, 0.0f); }
        else {
            w += WSPR_SLOT_MS;
            int64_t off = (w - utc_ms) * 12;
            if (off >= (int64_t)n) return WSPR_EV_NONE;
            start(r, w); i = (uint32_t)off;
        }
    }
    for (; i < n && r->n < WSPR_WIN_N; i++) push(r, x[i]);
    if (r->n >= WSPR_WIN_N) { r->state = WSPR_RX_FULL; return WSPR_EV_FULL; }
    return WSPR_EV_NONE;
}

static void fft512(float *x, const float *tw)           /* in place, complex, forward */
{
    for (uint32_t i = 1, j = 0; i < NFFT; i++) {
        uint32_t b = NFFT >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { float t = x[2*i]; x[2*i] = x[2*j]; x[2*j] = t; t = x[2*i+1]; x[2*i+1] = x[2*j+1]; x[2*j+1] = t; }
    }
    for (uint32_t len = 2; len <= NFFT; len <<= 1) {
        uint32_t step = NFFT / len;
        for (uint32_t s = 0; s < NFFT; s += len)
            for (uint32_t k = 0; k < len / 2; k++) {
                float c = tw[2 * k * step], si = -tw[2 * k * step + 1];
                float *a = x + 2 * (s + k), *b = x + 2 * (s + k + len / 2);
                float br = b[0] * c - b[1] * si, bi = b[0] * si + b[1] * c;
                b[0] = a[0] - br; b[1] = a[1] - bi; a[0] += br; a[1] += bi;
            }
    }
}

/* the sync metric at f0 (baseband Hz at the middle symbol), drift (Hz over the
 * message) and lag (samples from the window's start); fs, when given, gets each
 * symbol's soft value in channel order */
static float fine(struct dec *d, float f0, float drift, int lag, float *fs)
{
    float ss = 0, pw = 0;
    for (int k = 0; k < WSPR_SYMS; k++) {
        int b = lag + k * WSPR_SYM_LEN;
        if (fs) fs[k] = 0;
        if (b < 0 || b + WSPR_SYM_LEN > WSPR_WIN_N) continue;
        float p = 2.0f * PI_F * (f0 + 0.5f * drift * ((float)k - 81.0f) / 81.0f) / WSPR_BB_FS;
        float dc = cosf(p), ds = -sinf(p), zr = 1, zi = 0, re[4] = { 0 }, im[4] = { 0 }, a[4];
        const int16_t *x = d->iq + 2 * b;
        for (int n = 0; n < WSPR_SYM_LEN; n++) {
            float xr = x[2 * n], xi = x[2 * n + 1];
            float yr = xr * zr - xi * zi, yi = xr * zi + xi * zr, t = zr * dc - zi * ds;
            zi = zr * ds + zi * dc; zr = t;
            for (int u = 0; u < 4; u++) {
                const float *w = d->W + 2 * (u * WSPR_SYM_LEN + n);
                re[u] += yr * w[0] - yi * w[1]; im[u] += yr * w[1] + yi * w[0];
            }
        }
        for (int u = 0; u < 4; u++) a[u] = sqrtf(re[u] * re[u] + im[u] * im[u]);
        float c = (a[1] + a[3]) - (a[0] + a[2]);
        ss += wspr_sync[k] ? c : -c; pw += a[0] + a[1] + a[2] + a[3];
        if (fs) fs[k] = wspr_sync[k] ? a[3] - a[1] : a[2] - a[0];
    }
    return pw > 0 ? ss / pw : 0;
}

/* The fine search works on blocks of DEC baseband samples, mixed down at a reference
 * frequency and drift (phase-continuous) and summed: a trial then takes 16 blocks a
 * symbol instead of 256 samples. A trial at another frequency or drift turns each
 * block by the difference; the tones are 16-point bins of the blocks. The blocks sit
 * in the coarse spectrogram's place (free once the drift search is done) and their
 * tone table in d->tmp (free once a pass's peaks are found). */
#define DEC  16
#define NDEC (WSPR_WIN_N / DEC)
_Static_assert(2 * NDEC <= NSPG * NSTEP, "the fine search's blocks fit in the spectrogram's place");

static int dof(int lag) { return ((lag % DEC) + DEC) % DEC; }

static void dbuild(struct wspr_rx *r, struct dec *d, float f0, float drift, int lag)
{
    __typeof__(r->q) *q = &r->q;
    int o = dof(lag);
    float *D = d->spg, *Wd = d->tmp, zr = 1, zi = 0, dc = 1, ds = 0;
    for (int u = 0; u < 4; u++)
        for (int j = 0; j < DEC; j++) {
            /* a block's sum passes tone u at g of a sample's gain: 0.986 outer, 0.998 inner, undone here */
            float v = PI_F * ((float)u - 1.5f) / WSPR_SYM_LEN, g = DEC * sinf(v) / sinf(DEC * v);
            float p = 2.0f * PI_F * ((float)u - 1.5f) * (float)j / DEC;
            Wd[2 * (u * DEC + j)] = g * cosf(p); Wd[2 * (u * DEC + j) + 1] = -g * sinf(p);
        }
    for (int m = 0; o + (m + 1) * DEC <= WSPR_WIN_N; m++) {
        int t = o + m * DEC, e = t - lag;
        if (m == 0 || e % WSPR_SYM_LEN == 0) {            /* each symbol of lag at its own frequency, as fine() */
            int k = e >= 0 ? e / WSPR_SYM_LEN : -((-e + WSPR_SYM_LEN - 1) / WSPR_SYM_LEN);
            float p = 2.0f * PI_F * (f0 + 0.5f * drift * ((float)k - 81.0f) / 81.0f) / WSPR_BB_FS;
            dc = cosf(p); ds = -sinf(p);
        }
        const int16_t *x = d->iq + 2 * t; float sr = 0, si = 0;
        for (int n = 0; n < DEC; n++) {
            float xr = x[2 * n], xi = x[2 * n + 1], u = zr * dc - zi * ds;
            sr += xr * zr - xi * zi; si += xr * zi + xi * zr;
            zi = zr * ds + zi * dc; zr = u;
        }
        float g = 1.5f - 0.5f * (zr * zr + zi * zi); zr *= g; zi *= g;
        D[2 * m] = sr; D[2 * m + 1] = si;
    }
    q->dof = (int8_t)o; q->rf = f0; q->rdr = drift; q->rl = lag;
}

/* fine()'s metric on the blocks, built again when lag is off their offset */
static float dtrial(struct wspr_rx *r, struct dec *d, float f0, float drift, int lag)
{
    __typeof__(r->q) *q = &r->q;
    if (q->dof != dof(lag)) dbuild(r, d, f0, drift, lag);
    const float *D = d->spg, *Wd = d->tmp;
    float ss = 0, pw = 0, sh = (float)(lag - q->rl) / WSPR_SYM_LEN;
    for (int k = 0; k < WSPR_SYMS; k++) {
        int b = lag + k * WSPR_SYM_LEN;
        if (b < 0 || b + WSPR_SYM_LEN > WSPR_WIN_N) continue;
        float df = f0 - q->rf + 0.5f / 81.0f * (drift * ((float)k - 81.0f) - q->rdr * ((float)k + sh - 81.0f));
        float p = 2.0f * PI_F * df * DEC / WSPR_BB_FS, dc = cosf(p), ds = -sinf(p), zr = 1, zi = 0;
        float re[4] = { 0 }, im[4] = { 0 }, a[4];
        const float *x = D + 2 * ((b - q->dof) / DEC);
        for (int j = 0; j < DEC; j++) {
            float yr = x[2 * j] * zr - x[2 * j + 1] * zi, yi = x[2 * j] * zi + x[2 * j + 1] * zr, t = zr * dc - zi * ds;
            zi = zr * ds + zi * dc; zr = t;
            for (int u = 0; u < 4; u++) {
                const float *w = Wd + 2 * (u * DEC + j);
                re[u] += yr * w[0] - yi * w[1]; im[u] += yr * w[1] + yi * w[0];
            }
        }
        for (int u = 0; u < 4; u++) a[u] = sqrtf(re[u] * re[u] + im[u] * im[u]);
        float c = (a[1] + a[3]) - (a[0] + a[2]);
        ss += wspr_sync[k] ? c : -c; pw += a[0] + a[1] + a[2] + a[3];
    }
    return pw > 0 ? ss / pw : 0;
}

/* fine()'s metric at the 9 lags lag-8..lag+8 by 2 (v), each symbol's tone sums taken at the
 * first lag, then slid 2 samples at a time: 2 out at the start, 2 in at the end. A tone's
 * kernel 256 samples on is the mixer's turn over a symbol times -1 (half-integer tones). */
static void lagscan(struct dec *d, float f0, float drift, int lag, float *v)
{
    float ss[9] = { 0 }, pw[9] = { 0 };
    for (int k = 0; k < WSPR_SYMS; k++) {
        int b0 = lag - 8 + k * WSPR_SYM_LEN, slide = b0 >= 0 && b0 + WSPR_SYM_LEN + 16 <= WSPR_WIN_N;
        float p = 2.0f * PI_F * (f0 + 0.5f * drift * ((float)k - 81.0f) / 81.0f) / WSPR_BB_FS;
        float dc = cosf(p), ds = -sinf(p), re[4], im[4], zm[16][2], ym[16][2], er = 1, ei = 0;
        for (int j = 0; j < 9; j++) {
            int b = b0 + 2 * j;
            if (b < 0 || b + WSPR_SYM_LEN > WSPR_WIN_N) continue;
            if (j == 0 || !slide) {
                const int16_t *x = d->iq + 2 * b; float zr = 1, zi = 0;
                for (int u = 0; u < 4; u++) re[u] = im[u] = 0;
                for (int n = 0; n < WSPR_SYM_LEN; n++) {
                    float xr = x[2 * n], xi = x[2 * n + 1];
                    float yr = xr * zr - xi * zi, yi = xr * zi + xi * zr;
                    if (n < 16) { zm[n][0] = zr; zm[n][1] = zi; ym[n][0] = yr; ym[n][1] = yi; }
                    float t = zr * dc - zi * ds; zi = zr * ds + zi * dc; zr = t;
                    for (int u = 0; u < 4; u++) {
                        const float *w = d->W + 2 * (u * WSPR_SYM_LEN + n);
                        re[u] += yr * w[0] - yi * w[1]; im[u] += yr * w[1] + yi * w[0];
                    }
                }
                er = -zr; ei = -zi;
            } else {
                for (int m = 2 * j - 2; m < 2 * j; m++) {
                    const int16_t *x = d->iq + 2 * (b0 + WSPR_SYM_LEN + m);
                    float xr = x[0], xi = x[1];
                    float cr = xr * zm[m][0] - xi * zm[m][1], ci = xr * zm[m][1] + xi * zm[m][0];
                    float tr = cr * er - ci * ei - ym[m][0], ti = cr * ei + ci * er - ym[m][1];
                    for (int u = 0; u < 4; u++) {
                        const float *w = d->W + 2 * (u * WSPR_SYM_LEN + m);
                        re[u] += tr * w[0] - ti * w[1]; im[u] += tr * w[1] + ti * w[0];
                    }
                }
            }
            float a[4];
            for (int u = 0; u < 4; u++) a[u] = sqrtf(re[u] * re[u] + im[u] * im[u]);
            float c = (a[1] + a[3]) - (a[0] + a[2]);
            ss[j] += wspr_sync[k] ? c : -c; pw[j] += a[0] + a[1] + a[2] + a[3];
        }
    }
    for (int j = 0; j < 9; j++) v[j] = pw[j] > 0 ? ss[j] / pw[j] : 0;
}

static uint8_t bitrev8(uint8_t i) { uint8_t j = 0; for (int b = 0; b < 8; b++) j = (uint8_t)((j << 1) | ((i >> b) & 1)); return j; }
static int sym_in(int lag, int k) { int b = lag + k * WSPR_SYM_LEN; return b >= 0 && b + WSPR_SYM_LEN <= WSPR_WIN_N; }

/* take a decoded signal out of the window: its phase-continuous tones, at each
 * symbol's complex amplitude averaged over 7 symbols */
static void subtract(struct dec *d, int16_t *iq, const uint8_t *sym, float f0, float drift, int lag)
{
    float *c = d->spg;                                    /* free between candidates */
    for (int pass = 0; pass < 2; pass++) {
        double ph = 0;
        for (int k = 0; k < WSPR_SYMS; k++) {
            double f = f0 + 0.5 * drift * (k - 81) / 81.0 + (sym[k] - 1.5) * WSPR_BB_FS / (double)WSPR_SYM_LEN;
            double st = 6.283185307179586 * f / WSPR_BB_FS;
            if (sym_in(lag, k)) {
                int16_t *x = iq + 2 * (lag + k * WSPR_SYM_LEN);
                float zr = cosf((float)ph), zi = sinf((float)ph), dc = cosf((float)st), ds = sinf((float)st);
                float ar = 0, ai = 0, sr = 0, si = 0;
                if (pass) {
                    int m = 0;
                    for (int j = k - 3; j <= k + 3; j++) if (j >= 0 && j < WSPR_SYMS && sym_in(lag, j)) { ar += c[2 * j]; ai += c[2 * j + 1]; m++; }
                    ar /= (float)m; ai /= (float)m;
                }
                for (int n = 0; n < WSPR_SYM_LEN; n++) {
                    float xr = x[2 * n], xi = x[2 * n + 1];
                    if (!pass) { sr += xr * zr + xi * zi; si += xi * zr - xr * zi; }
                    else { x[2 * n] = sat16(xr - (ar * zr - ai * zi)); x[2 * n + 1] = sat16(xi - (ar * zi + ai * zr)); }
                    float t = zr * dc - zi * ds; zi = zr * ds + zi * dc; zr = t;
                }
                if (!pass) { c[2 * k] = sr / WSPR_SYM_LEN; c[2 * k + 1] = si / WSPR_SYM_LEN; }
            }
            ph = fmod(ph + st * WSPR_SYM_LEN, 6.283185307179586);
        }
    }
}

static void work(struct wspr_rx *r, int k, uint32_t n) { if (n > r->most[k]) r->most[k] = n; }

/* step 1 of a pass, WSPR_SLICE_FFT spectra a call: the averaged spectrum, DC at bin 256; 1 when done */
static int spectra(struct wspr_rx *r, struct dec *d)
{
    int s0 = r->col, s1 = s0 + WSPR_SLICE_FFT < NSTEP ? s0 + WSPR_SLICE_FFT : NSTEP;
    if (s0 == 0) memset(d->avg, 0, NFFT * sizeof(float));
    for (int s = s0; s < s1; s++) {
        const int16_t *x = r->iq + 2 * 128 * s;
        for (int j = 0; j < NFFT; j++) { d->fft[2 * j] = x[2 * j] * d->win[j]; d->fft[2 * j + 1] = x[2 * j + 1] * d->win[j]; }
        fft512(d->fft, d->tw);
        for (int b = 0; b < NFFT; b++) d->avg[(b + 256) & 511] += d->fft[2 * b] * d->fft[2 * b] + d->fft[2 * b + 1] * d->fft[2 * b + 1];
    }
    work(r, 0, (uint32_t)(s1 - s0));
    r->col = (uint16_t)s1;
    return s1 == NSTEP;
}

/* steps 2 and 3 of a pass: the candidates, strongest first, in d->cand */
static int peaks(struct wspr_rx *r, struct dec *d)
{
    /* 2. smoothed over 7 bins; the noise floor at the 30th percentile of the band */
    int lo = 256 - NBAND - 3, hi = 256 + NBAND + 3, nb = 0;
    int cap = r->cand_max && r->cand_max < WSPR_MAX_CAND ? r->cand_max : WSPR_MAX_CAND;
    for (int b = lo; b <= hi; b++) {
        float s = 0; for (int j = -3; j <= 3; j++) s += d->avg[b + j];
        d->sm[b] = s; d->tmp[nb++] = s;
    }
    for (int i = 1; i < nb; i++) { float v = d->tmp[i]; int j = i - 1; while (j >= 0 && d->tmp[j] > v) { d->tmp[j + 1] = d->tmp[j]; j--; } d->tmp[j + 1] = v; }
    float nfl = d->tmp[nb * 3 / 10];
    if (nfl <= 0) nfl = 1e-9f;
    /* 3. peaks, strongest first */
    int nc = 0;
    for (int b = 256 - NBAND; b <= 256 + NBAND; b++) {
        float v = d->sm[b];
        if (!(v > d->sm[b - 1] && v >= d->sm[b + 1])) continue;
        float q = v / nfl - 1.0f;
        if (q <= 0) continue;
        float snr = 10.0f * log10f(q) - 26.3f;
        if (snr < -33.0f) continue;
        if (nc == cap && d->cand[3 * (nc - 1) + 2] >= v) continue;
        int at = nc < cap ? nc++ : cap - 1;
        while (at > 0 && d->cand[3 * (at - 1) + 2] < v) { memcpy(d->cand + 3 * at, d->cand + 3 * (at - 1), 3 * sizeof(float)); at--; }
        d->cand[3 * at] = (float)b; d->cand[3 * at + 1] = snr; d->cand[3 * at + 2] = v;
    }
    r->cand += (uint32_t)nc;
    return nc;
}

/* fine trial p of NPROBE, in the order the search goes: 17 lags +-128 by 16, 9 frequencies
 * +-0.6 Hz, 6 drifts +-0.75 Hz, 9 lags +-8 by 2, 7 frequencies +-0.12 Hz */
#define NPROBE 48
static void probe(struct wspr_rx *r, struct dec *d, int p)
{
    __typeof__(r->q) *q = &r->q;
    float v, x; int l;
    if (p < 17) { l = q->lag - 128 + 16 * p; v = dtrial(r, d, q->f0, q->dr, l); if (v > q->bs) { q->bs = v; q->bl = l; } return; }
    if (p < 26) {
        if (p == 17) q->bf = q->f0;
        x = q->f0 + 0.15f * (float)(p - 21); v = dtrial(r, d, x, q->dr, q->bl); if (v > q->bs) { q->bs = v; q->bf = x; }
        return;
    }
    if (p < 32) {
        int i = p - 29; if (i >= 0) i++;
        if (p == 26) q->bdr = q->dr;
        x = q->dr + 0.25f * (float)i; v = dtrial(r, d, q->bf, x, q->bl); if (v > q->bs) { q->bs = v; q->bdr = x; }
        if (p == 31) { q->dr = q->bdr; q->lag = q->bl; }
        return;
    }
    if (p < 41) {                                         /* on the samples: the 9 lags at once, at trial 32 */
        if (p == 32) {
            float v9[9]; lagscan(d, q->bf, q->dr, q->lag, v9); q->bs = -1e30f;
            for (int j = 0; j < 9; j++) if (v9[j] > q->bs) { q->bs = v9[j]; q->bl = q->lag - 8 + 2 * j; }
        }
        if (p == 40) q->f0 = q->bf;
        return;
    }
    if (p == 41) q->bs = -1e30f;                          /* back on the blocks: trial 44 is the point so far */
    x = q->f0 + 0.04f * (float)(p - 44); v = dtrial(r, d, x, q->dr, q->bl); if (v > q->bs) { q->bs = v; q->bf = x; }
}

/* steps 4 to 7 for candidate r->c, a slice a call; 1 when it's done. New hits counted in r->fresh. */
static int cand_step(struct wspr_rx *r, struct dec *d, struct wspr_hit *hits, int max)
{
    __typeof__(r->q) *q = &r->q;
    int c = r->c, cb = (int)d->cand[3 * c];
    if (q->ph == 0) {
        int s0 = r->col, s1 = s0 + WSPR_SLICE_COLS < NSTEP ? s0 + WSPR_SLICE_COLS : NSTEP;
        /* 4. coarse: amplitudes at bins cb-8..cb+8 every half symbol, from a 512-point
         * spectrum each, WSPR_SLICE_COLS of them a call */
        for (int s = s0; s < s1; s++) {
            const int16_t *x = r->iq + 2 * 128 * s;
            for (int j = 0; j < NFFT; j++) { d->fft[2 * j] = x[2 * j] * d->win[j]; d->fft[2 * j + 1] = x[2 * j + 1] * d->win[j]; }
            fft512(d->fft, d->tw);
            for (int i = 0; i < NSPG; i++) {
                uint32_t kb = (uint32_t)(cb - NSPG / 2 + i - 256) & 511;
                d->spg[i * NSTEP + s] = sqrtf(d->fft[2 * kb] * d->fft[2 * kb] + d->fft[2 * kb + 1] * d->fft[2 * kb + 1]);
            }
        }
        work(r, 1, (uint32_t)(s1 - s0));
        r->col = (uint16_t)s1;
        if (s1 == NSTEP) q->ph = 1;
        return 0;
    }
    if (q->ph == 1) {                                     /* the best bin, step and drift */
        float best = -1e30f; int bi = 0, bk = 0, bd = 0; int8_t off[WSPR_SYMS];
        int dm = r->drift_max < WSPR_DRIFT_MAX ? r->drift_max : WSPR_DRIFT_MAX;
        for (int dr = -dm; dr <= dm; dr++) {
            for (int k = 0; k < WSPR_SYMS; k++) off[k] = (int8_t)lrintf(((float)k - 81.0f) / 81.0f * (float)dr / (2.0f * DF));
            for (int fr = -2; fr <= 2; fr++)
                for (int k0 = -10; k0 < 22; k0++) {
                    float ss = 0, pw = 0;
                    for (int k = 0; k < WSPR_SYMS; k++) {
                        int st = k0 + 2 * k; if (st < 0 || st >= NSTEP) continue;
                        const float *p = d->spg + st; int o = NSPG / 2 - 3 + fr + off[k];
                        float p0 = p[o * NSTEP], p1 = p[(o + 2) * NSTEP], p2 = p[(o + 4) * NSTEP], p3 = p[(o + 6) * NSTEP];
                        float v = (p1 + p3) - (p0 + p2);
                        ss += wspr_sync[k] ? v : -v; pw += p0 + p1 + p2 + p3;
                    }
                    float sy = pw > 0 ? ss / pw : 0;
                    if (sy > best) { best = sy; bi = fr; bk = k0; bd = dr; }
                }
        }
        if (best < MINSYNC) return 1;
        q->f0 = (float)(cb + bi - 256) * DF; q->dr = (float)bd; q->lag = (bk + 1) * 128; q->bl = q->lag;
        q->bs = -1e30f; q->probe = 0; q->dof = -1; q->ph = 2;
        return 0;
    }
    if (q->ph == 2) {                                     /* 5. fine: lag, frequency, drift, then lag and frequency closer */
        int p0 = q->probe, p1 = p0 + WSPR_SLICE_FINE < NPROBE ? p0 + WSPR_SLICE_FINE : NPROBE;
        for (int p = p0; p < p1; p++) probe(r, d, p);
        work(r, 2, (uint32_t)(p1 - p0));
        q->probe = (uint8_t)p1;
        if (p1 == NPROBE) q->ph = 3;
        return 0;
    }
    if (q->ph == 3) {                                     /* 6. soft symbols, deinterleaved, scaled to rms 50 */
        fine(d, q->bf, q->dr, q->bl, d->fs);
        float e = 0; for (int k = 0; k < WSPR_SYMS; k++) e += d->fs[k] * d->fs[k];
        float g = e > 0 ? 50.0f / sqrtf(e / WSPR_SYMS) : 0;
        for (int i = 0, p = 0; i < 256 && p < WSPR_SYMS; i++) {
            uint8_t j = bitrev8((uint8_t)i);
            if (j >= WSPR_SYMS) continue;
            float v = d->fs[j] * g; v = v > 127 ? 127 : v < -127 ? -127 : v;
            d->soft[p++] = (uint8_t)(128 + (int)lrintf(v));
        }
        wspr_fano_start(d->soft, d->fano, &q->fano);
        q->ph = 4;
        return 0;
    }
    if (q->ph == 4) {                                     /* and Fano, WSPR_SLICE_FANO cycles a call */
        uint32_t i0 = q->fano.i;
        int rc = wspr_fano_run(d->fano, &q->fano, WSPR_SLICE_FANO, (uint32_t)(r->fano_cyc ? r->fano_cyc : WSPR_FANO_CYC) * WSPR_NBITS);
        work(r, 3, q->fano.i - i0 + (rc > 0));
        if (rc < 0) return 1;
        if (rc > 0) q->ph = 5;
        return 0;
    }
    uint8_t data[11];
    wspr_fano_bits(d->fano, data);
    r->fano_ok++;
    struct wspr_msg msg;
    if (wspr_unpack_msg(data, &msg) < 0) return 1;
    /* 7. out of the window, so the next candidates and the next pass see past it */
    uint8_t sym[WSPR_SYMS];
    wspr_symbols(data, sym);
    subtract(d, r->iq, sym, q->bf, q->dr, q->bl);
    struct wspr_hit h; memset(&h, 0, sizeof h);
    if (msg.type == 3) {
        const char *nm = wspr_calls_find(&r->calls, msg.hash);
        size_t L = nm ? strlen(nm) : 3;
        h.call[0] = '<'; memcpy(h.call + 1, nm ? nm : "...", L); h.call[L + 1] = '>'; h.call[L + 2] = 0;
    } else {
        memcpy(h.call, msg.call, sizeof msg.call);
        wspr_calls_add(&r->calls, msg.call);
    }
    memcpy(h.grid, msg.grid, sizeof h.grid);
    int dup = 0;
    for (int i = 0; i < r->nh; i++) if (!strcmp(hits[i].call, h.call) && !strcmp(hits[i].grid, h.grid) && hits[i].dbm == msg.dbm) dup = 1;
    if (dup || r->nh >= max) return 1;
    h.dbm = msg.dbm; h.type = msg.type; h.snr = (int8_t)lrintf(d->cand[3 * c + 1]);
    h.hz = WSPR_CENTER_HZ + q->bf; h.dt = ((float)q->bl - DELAY) / WSPR_BB_FS - WSPR_START_MS / 1000.0f; h.drift = q->dr;
    int at = r->nh++;
    while (at > 0 && hits[at - 1].hz > h.hz) { hits[at] = hits[at - 1]; at--; }
    hits[at] = h;
    r->fresh++;
    return 1;
}

static void layout(struct wspr_rx *r, struct dec *d)
{
    float *f = r->work;
    d->iq = r->iq;
    d->tw = f; f += 1024; d->win = f; f += 512; d->fft = f; f += 1024; d->avg = f; f += 512;
    d->sm = f; f += 512; d->tmp = f; f += 512; d->spg = f; f += NSPG * NSTEP; d->W = f; f += 2048;
    d->fs = f; f += 162; d->cand = f; f += 3 * WSPR_MAX_CAND;
    d->soft = (uint8_t *)f; d->fano = (uint8_t *)f + 164;
}

static void tables(struct dec *d)
{
    for (int k = 0; k < NFFT; k++) {
        d->tw[2 * k] = cosf(2.0f * PI_F * (float)k / NFFT); d->tw[2 * k + 1] = sinf(2.0f * PI_F * (float)k / NFFT);
        d->win[k] = sinf(PI_F * (float)k / (NFFT - 1));
    }
    for (int t = 0; t < 4; t++)                           /* the four tones, relative to the signal's frequency */
        for (int n = 0; n < WSPR_SYM_LEN; n++) {
            float p = 2.0f * PI_F * ((float)t - 1.5f) / WSPR_SYM_LEN * (float)n;
            d->W[2 * (t * WSPR_SYM_LEN + n)] = cosf(p); d->W[2 * (t * WSPR_SYM_LEN + n) + 1] = -sinf(p);
        }
}

int wspr_rx_step(struct wspr_rx *r, struct wspr_hit *hits, int max)
{
    if (!r->iq || r->state != WSPR_RX_FULL) return 0;
    struct dec D, *d = &D;
    layout(r, d);
    if (r->stage == 0) {
        tables(d);
        r->cand = 0; r->fano_ok = 0; r->nh = 0; r->pass = 0; r->stage = 1; r->col = 0;
        memset(r->most, 0, sizeof r->most);
        return -1;
    }
    if (r->stage == 1) {                                  /* a pass's spectra, then its peaks */
        if (!spectra(r, d)) return -1;
        r->nc = (int16_t)peaks(r, d); r->c = 0; r->fresh = 0; r->stage = 2; r->col = 0; r->q.ph = 0;
        if (r->nc) return -1;
    } else {                                              /* a part of one candidate */
        if (!cand_step(r, d, hits, max)) return -1;
        r->col = 0; r->q.ph = 0;
        if (++r->c < r->nc) return -1;
    }
    /* the pass is done: another while the last took something out */
    if (r->fresh && ++r->pass < (r->passes ? r->passes : 1)) { r->stage = 1; r->col = 0; return -1; }
    r->stage = 0;
    r->state = WSPR_RX_IDLE;
    return r->nh;
}

int wspr_rx_decode(struct wspr_rx *r, struct wspr_hit *hits, int max)
{
    int n;
    while ((n = wspr_rx_step(r, hits, max)) < 0) {}
    return n;
}

/* slots and the beacon */
int64_t wspr_utc(int64_t local_ms, int64_t offset_ms) { return local_ms + offset_ms; }
uint32_t wspr_slot_index(int64_t utc_ms) { return (uint32_t)(floor_slot(utc_ms) / WSPR_SLOT_MS); }
int64_t wspr_next_start(int64_t utc_ms)
{
    int64_t s = floor_slot(utc_ms) + WSPR_START_MS;
    return s >= utc_ms ? s : s + WSPR_SLOT_MS;
}

enum wspr_rc wspr_beacon_set(struct wspr_beacon *b, uint8_t every, uint8_t share)
{
    if (every > WSPR_EVERY_MAX || share > 100) return WSPR_BAD_SETTING;
    b->every = every; b->share = share;
    return WSPR_OK;
}

int wspr_beacon_due(const struct wspr_beacon *b, uint32_t slot)
{
    if (b->every) return slot % b->every == 0;
    if (!b->share) return 0;
    uint32_t h = (slot ^ b->seed) * 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA77u; h ^= h >> 13; h *= 0xC2B2AE3Du; h ^= h >> 16;
    return h % 100u < b->share;
}

int wspr_slot_poll(struct wspr_slot *s, const struct wspr_beacon *b, int64_t utc)
{
    int64_t last = s->last_ms;
    s->last_ms = utc;
    if (!s->started || utc < last - WSPR_JUMP_MS || utc - last > WSPR_SLOT_MS) { s->started = 1; return WSPR_SLOT_NONE; }
    int ev = 0;
    int64_t e = floor_slot(utc), t = e + WSPR_START_MS;
    if (e > last && e <= utc) ev |= WSPR_SLOT_RX;
    if (t > last && t <= utc && utc - t <= 1000 && wspr_beacon_due(b, wspr_slot_index(t))) ev |= WSPR_SLOT_TX;
    return ev;
}
