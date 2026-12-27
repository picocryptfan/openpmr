/* WSPR receive: 12 kHz audio mixed down from 1500 Hz and decimated 32:1 to a
 * 375 Hz complex baseband held as int16 in the mode arena (114 s, 171 000 B);
 * then the band search (averaged 512-point spectra, wsprd's layout), a coarse
 * sync per peak with a drift search, a fine sync, soft symbols read one by one and
 * three together, and Fano, tried again at other lags while it fails; each decoded
 * signal taken out and the band searched again, until the slot's work is used up.
 * The approach follows K1JT's wsprd (WSJT-X, GPLv3); the code is our own. */
#include <math.h>
#include <string.h>
#include "wspr.h"
#include "bank2.h"   /* BANK2_CODE: the decode, a slice a main-loop pass and in receive only (Pmr171Wspr_Run) */

#define PI_F    3.14159265358979f
#define NFFT    512
#define NSTEP   ((WSPR_WIN_N - NFFT) / 128 + 1)          /* 330 half-symbol steps */
#define DF      ((float)WSPR_BB_FS / NFFT)                /* 0.732 Hz */
#define NBAND   137                                       /* bins either side: 100 Hz */
#define DELAY   8.6f                                      /* the filters' delay, baseband samples */
#define MINSYNC 0.08f
#define NSPG    17                                        /* coarse bins a peak: cb-8..cb+8 */
#define DEC     16                                        /* baseband samples a block */
#define NDEC    (WSPR_WIN_N / DEC)
#define N_FLOATS (1024 + 512 + 1024 + 512 + 512 + 512 + NSPG * NSTEP + 2 * NDEC + 162 + 3 * WSPR_MAX_CAND)
#define WORK_BYTES (N_FLOATS * 4 + 164 + WSPR_FANO_WORK)
#define IQ_BYTES  ((size_t)WSPR_WIN_N * 4)

struct dec {
    const int16_t *iq;
    float *tw, *win, *fft, *avg, *sm, *tmp, *spg, *D, *fs, *cand;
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
    r->passes = WSPR_PASSES; r->slices = WSPR_SLICES;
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

static int16_t sat16(float v) { return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)((int32_t)(v + 32768.5f) - 32768); }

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
        if (d < -WSPR_BACK_MS || d > WSPR_WIN_MS) r->state = WSPR_RX_IDLE;      /* a jump: start over */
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

static void fft(float *x, uint32_t nf, const float *tw) /* in place, complex, forward; nf a power of 2, NFFT at most */
{
    for (uint32_t i = 1, j = 0; i < nf; i++) {
        uint32_t b = nf >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { float t = x[2*i]; x[2*i] = x[2*j]; x[2*j] = t; t = x[2*i+1]; x[2*i+1] = x[2*j+1]; x[2*j+1] = t; }
    }
    for (uint32_t len = 2; len <= nf; len <<= 1) {
        uint32_t step = NFFT / len;
        for (uint32_t s = 0; s < nf; s += len)
            for (uint32_t k = 0; k < len / 2; k++) {
                float c = tw[2 * k * step], si = -tw[2 * k * step + 1];
                float *a = x + 2 * (s + k), *b = x + 2 * (s + k + len / 2);
                float br = b[0] * c - b[1] * si, bi = b[0] * si + b[1] * c;
                b[0] = a[0] - br; b[1] = a[1] - bi; a[0] += br; a[1] += bi;
            }
    }
}

/* A candidate is worked on in blocks of DEC baseband samples, mixed down at a reference
 * frequency and drift (phase-continuous) and summed: a trial then takes 16 blocks a
 * symbol instead of 256 samples. A trial at another frequency or drift turns each
 * block by the difference; the tones are 16-point bins of the blocks. */
_Static_assert(8 * WSPR_SYMS <= NSPG * NSTEP, "the symbols' tones fit in the spectrogram's place");

static int dof(int lag) { return ((lag % DEC) + DEC) % DEC; }

/* radians a sample in symbol k */
static float turn(float f0, float drift, int k) { return 2.0f * PI_F / WSPR_BB_FS * (f0 + 0.5f * drift * ((float)k - 81.0f) / 81.0f); }

/* a drift that turns back, as Hz from its lowest to its highest: a parabola over the message, 0 on average */
static float curve(int k) { float u = ((float)k - 81.0f) / 81.0f; return u * u - 1.0f / 3.0f; }

BANK2_CODE static void dbuild(struct wspr_rx *r, struct dec *d, float f0, float drift, int lag)
{
    __typeof__(r->q) *q = &r->q;
    int o = dof(lag);
    float zr = 1, zi = 0, dc = 1, ds = 0;
    for (int m = 0; o + (m + 1) * DEC <= WSPR_WIN_N; m++) {
        int t = o + m * DEC, e = t - lag;
        if (m == 0 || e % WSPR_SYM_LEN == 0) {            /* each symbol of lag at its own frequency */
            float p = turn(f0, drift, e >= 0 ? e / WSPR_SYM_LEN : -((-e + WSPR_SYM_LEN - 1) / WSPR_SYM_LEN));
            dc = cosf(p); ds = -sinf(p);
        }
        const int16_t *x = d->iq + 2 * t; float sr = 0, si = 0;
        for (int n = 0; n < DEC; n++) {
            float xr = x[2 * n], xi = x[2 * n + 1], u = zr * dc - zi * ds;
            sr += xr * zr - xi * zi; si += xr * zi + xi * zr;
            zi = zr * ds + zi * dc; zr = u;
        }
        float g = 1.5f - 0.5f * (zr * zr + zi * zi); zr *= g; zi *= g;
        d->D[2 * m] = sr; d->D[2 * m + 1] = si;
    }
    q->dof = (int8_t)o; q->rf = f0; q->rdr = drift; q->rl = lag;
}

/* the sync metric at f0 (baseband Hz at the middle symbol), drift (Hz over the message),
 * bend (Hz, curve) and lag (samples from the window's start), on the blocks, built again when lag is off
 * their offset. z, when given, gets each symbol's four tones, complex, turned so that a
 * steady signal keeps its phase from one symbol to the next. */
BANK2_CODE static float dtrial(struct wspr_rx *r, struct dec *d, float f0, float drift, float bend, int lag, float *z)
{
    __typeof__(r->q) *q = &r->q;
    if (q->dof != dof(lag)) dbuild(r, d, f0, drift, lag);
    float ss = 0, pw = 0, sh = (float)(lag - q->rl) / WSPR_SYM_LEN, tr = 1, ti = 0;
    if (z) memset(z, 0, 8 * WSPR_SYMS * sizeof *z);
    for (int k = 0; k < WSPR_SYMS; k++) {
        int b = lag + k * WSPR_SYM_LEN;
        if (b < 0 || b + WSPR_SYM_LEN > WSPR_WIN_N) continue;
        float df = f0 - q->rf + 0.5f / 81.0f * (drift * ((float)k - 81.0f) - q->rdr * ((float)k + sh - 81.0f)) + bend * curve(k);
        float p = 2.0f * PI_F * df * DEC / WSPR_BB_FS, dc = cosf(p), ds = -sinf(p), zr = tr, zi = ti;
        float re[4] = { 0 }, im[4] = { 0 }, a[4];
        const float *x = d->D + 2 * ((b - q->dof) / DEC);
        for (int j = 0; j < DEC; j++) {
            float yr = x[2 * j] * zr - x[2 * j + 1] * zi, yi = x[2 * j] * zi + x[2 * j + 1] * zr, t = zr * dc - zi * ds;
            zi = zr * ds + zi * dc; zr = t;
            for (int u = 0; u < 4; u++) {                 /* tone u, u - 1.5 turns a symbol: 32 steps a turn */
                const float *w = d->tw + 32 * (((2 * u - 3) * j) & 31);
                re[u] += yr * w[0] + yi * w[1]; im[u] += yi * w[0] - yr * w[1];
            }
        }
        if (z) {
            tr = -zr; ti = -zi;                           /* half-integer tones: half a turn a symbol */
            for (int u = 0; u < 4; u++) { z[8 * k + 2 * u] = re[u]; z[8 * k + 2 * u + 1] = im[u]; }
        }
        for (int u = 0; u < 4; u++) a[u] = sqrtf(re[u] * re[u] + im[u] * im[u]);
        float c = (a[1] + a[3]) - (a[0] + a[2]);
        ss += wspr_sync[k] ? c : -c; pw += a[0] + a[1] + a[2] + a[3];
    }
    return pw > 0 ? ss / pw : 0;
}

/* add each symbol's soft value to fs (their rms 1), read with its nb / 2 neighbours either side as one
 * coherent stretch: the best of the bits' combinations with a one here less the best with a zero.
 * Returned: the sum of the better ones, highest at the right frequency and drift. */
BANK2_CODE static float soft(const float *z, int nb, float *fs, float *t)
{
    float e = 1e-9f, all = 0;
    for (int k = 0; k < WSPR_SYMS; k++) {
        int a = k - nb / 2, n = nb; float best[2] = { 0, 0 };
        if (a < 0) { n += a; a = 0; }
        if (a + n > WSPR_SYMS) n = WSPR_SYMS - a;
        for (int m = 0; m < 1 << n; m++) {
            float re = 0, im = 0;
            for (int j = 0; j < n; j++) {
                const float *w = z + 8 * (a + j) + 2 * (2 * ((m >> j) & 1) + wspr_sync[a + j]);
                re += w[0]; im += w[1];
            }
            float v = sqrtf(re * re + im * im); int bit = (m >> (k - a)) & 1;
            if (v > best[bit]) best[bit] = v;
        }
        t[k] = best[1] - best[0]; e += t[k] * t[k]; all += best[0] > best[1] ? best[0] : best[1];
    }
    e = 1.0f / sqrtf(e / WSPR_SYMS);
    for (int k = 0; k < WSPR_SYMS; k++) fs[k] += t[k] * e;
    return all;
}

static uint8_t bitrev8(uint8_t i) { uint8_t j = 0; for (int b = 0; b < 8; b++) j = (uint8_t)((j << 1) | ((i >> b) & 1)); return j; }
static int sym_in(int lag, int k) { int b = lag + k * WSPR_SYM_LEN; return b >= 0 && b + WSPR_SYM_LEN <= WSPR_WIN_N; }

/* a decoded signal, its symbols known: c gets each symbol's complex amplitude against the
 * phase-continuous signal at the candidate's frequency and drift, sent at lag (out 0; the sum of
 * their sizes returned), or that signal, at c averaged over 3 symbols, is taken out of the window */
static float known(struct wspr_rx *r, const uint8_t *sym, int lag, float *c, int out)
{
    float ph = 0, sum = 0;
    for (int k = 0; k < WSPR_SYMS; k++) {
        float st = turn(r->q.bf + r->q.bb * curve(k), r->q.bdr, k) + 2.0f * PI_F * ((float)sym[k] - 1.5f) / WSPR_SYM_LEN;
        if (sym_in(lag, k)) {
            int16_t *x = r->iq + 2 * (lag + k * WSPR_SYM_LEN);
            float zr = cosf(ph), zi = sinf(ph), dc = cosf(st), ds = sinf(st), ar = 0, ai = 0, m = 0;
            if (out) {
                for (int j = k - 1; j <= k + 1; j++) if (j >= 0 && j < WSPR_SYMS && sym_in(lag, j)) { ar += c[2 * j]; ai += c[2 * j + 1]; m += 1; }
                ar /= m; ai /= m;
            }
            for (int n = 0; n < WSPR_SYM_LEN; n++) {
                float xr = x[2 * n], xi = x[2 * n + 1];
                if (!out) { ar += xr * zr + xi * zi; ai += xi * zr - xr * zi; }
                else { x[2 * n] = sat16(xr - (ar * zr - ai * zi)); x[2 * n + 1] = sat16(xi - (ar * zi + ai * zr)); }
                float t = zr * dc - zi * ds; zi = zr * ds + zi * dc; zr = t;
            }
            if (!out) { c[2 * k] = ar / WSPR_SYM_LEN; c[2 * k + 1] = ai / WSPR_SYM_LEN; sum += sqrtf(ar * ar + ai * ai); }
        }
        ph = fmodf(ph + st * WSPR_SYM_LEN, 2.0f * PI_F);
    }
    return sum;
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
        fft(d->fft, NFFT, d->tw);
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
    if (r->pass == 0) {
        r->npk = (uint8_t)nc;
        for (int i = 0; i < nc; i++) r->pk[i] = WSPR_CENTER_HZ + (d->cand[3 * i] - 256.0f) * (WSPR_BB_FS / 512.0f);
    }
    return nc;
}

/* fine trial p of NPROBE, in the order the search goes. By the sync symbols: 9 lags +-128 by 32,
 * 9 frequencies +-0.6 Hz, 6 drifts +-0.75 Hz, 8 lags +-64 by 16, 2 lags +-8. By every symbol, three
 * at a time, which places it closer: 9 frequencies +-0.16 Hz, 5 drifts +-0.5 Hz, and 6 bends +-1.05 Hz,
 * where one was seen and in the last search; f0, dr and b0 keep what the sync said. A bend from none
 * has to be clearly better: noise fits a little better with one. */
#define NPROBE 54
#define NBPROBE 6
#define BEND_EDGE 0.99f
#define BEND_SNR (-15.0f)
static void probe(struct wspr_rx *r, struct dec *d, int p)
{
    __typeof__(r->q) *q = &r->q;
    int l = q->bl; float x = q->bf, y = q->bdr, b = q->bb, v;
    if (p == 9 || p == 34) q->f0 = x;
    if (p == 18 || p == 34) q->dr = y;
    if (p == 24 || p == 32) q->lag = l;
    if (p == 34) q->bs = -1e30f;
    if (p < 9) l = q->lag + 32 * (p - 4);
    else if (p < 18) x = q->f0 + 0.15f * (float)(p - 13);
    else if (p < 24) y = q->dr + 0.25f * (float)(p < 21 ? p - 21 : p - 20);
    else if (p < 32) l = q->lag + 16 * (p < 28 ? p - 28 : p - 27);
    else if (p < 34) l = q->lag + (p == 32 ? -8 : 8);
    else if (p < 43) x = q->f0 + 0.04f * (float)(p - 38);
    else if (p < 48) y = q->dr + 0.25f * (float)(p - 45);
    else b = q->b0 + 0.35f * (float)(p < 51 ? p - 51 : p - 50);
    v = dtrial(r, d, x, y, b, l, p < 34 ? NULL : d->spg);
    if (p >= 34) v = soft(d->spg, 3, d->fs, d->tmp);
    if (p >= 48 && q->b0 == 0) v *= BEND_EDGE;
    if (v > q->bs) { q->bs = v; q->bl = l; q->bf = x; q->bdr = y; q->bb = b; }
}

/* the tries at a candidate's message, until Fano reads one: the lag in blocks from the best; how its
 * symbols are read; and how long Fano may look, in WSPR_FANO_CYC. The first three in every search of
 * the band, the rest in the last. */
enum { ONES = 1, THREES = 2, FIRST = 4 };                 /* one by one, three together, at the sync's frequency, drift and bend */
static const int8_t tries[][3] = { { 0, ONES | THREES, 1 }, { -1, THREES, 1 }, { 2, ONES | THREES, 1 },
    { 1, THREES, 1 }, { -2, THREES, 1 }, { 0, ONES, 1 }, { -4, THREES, 1 }, { 3, THREES, 1 },
    { 0, ONES | FIRST, 10 }, { 0, ONES | THREES | FIRST, 10 }, { -2, ONES | THREES, 10 }, { 2, ONES | THREES, 10 } };
#define NTRY ((int)(sizeof tries / sizeof *tries))

/* steps 4 to 7 for candidate r->c, a slice a call; 1 when it's done. New hits counted in r->fresh. */
static int cand_step(struct wspr_rx *r, struct dec *d, struct wspr_hit *hits, int max)
{
    __typeof__(r->q) *q = &r->q;
    int c = r->c, cb = (int)d->cand[3 * c];
    if (q->ph == 0) {
        /* 4. coarse: amplitudes at bins cb-8..cb+8 every half symbol, from a 32-point spectrum
         * of the blocks each, WSPR_SLICE_COLS of them a call */
        int s0 = r->col, s1 = s0 + WSPR_SLICE_COLS < NSTEP ? s0 + WSPR_SLICE_COLS : NSTEP;
        if (s0 == 0) dbuild(r, d, (float)(cb - 256) * DF, 0, 0);
        for (int s = s0; s < s1; s++) {
            const float *x = d->D + 2 * 128 / DEC * s;
            for (int j = 0; j < 32; j++) { float w = d->win[16 * j + 8]; d->fft[2 * j] = x[2 * j] * w; d->fft[2 * j + 1] = x[2 * j + 1] * w; }
            fft(d->fft, 32, d->tw);
            for (int i = 0; i < NSPG; i++) {
                const float *y = d->fft + 2 * ((i - NSPG / 2) & 31);
                d->spg[i * NSTEP + s] = sqrtf(y[0] * y[0] + y[1] * y[1]);
            }
        }
        work(r, 1, (uint32_t)(s1 - s0));
        r->col = (uint16_t)s1;
        if (s1 == NSTEP) { q->ph = 1; q->probe = 0; q->bs = -1e30f; }
        return 0;
    }
    if (q->ph == 1) {                                     /* the best bin, step and drift, two a call; one that turns back in the last search, and for a strong signal, which hides others unless it goes out whole */
        int8_t off[WSPR_SYMS];
        int dm = r->drift_max < WSPR_DRIFT_MAX ? r->drift_max : WSPR_DRIFT_MAX;
        static const float bends[] = { 1.5f, -1.5f, 2.5f, -2.5f };
        int np = 2 * dm + (dm && (r->deep || d->cand[3 * c + 1] > BEND_SNR) ? (int)(sizeof bends / sizeof *bends) : 0);
        for (int i = 0; i < 2 && q->probe <= np; i++, q->probe++) {
            int dr = q->probe <= 2 * dm ? q->probe - dm : 0;
            float b = q->probe <= 2 * dm ? 0 : bends[q->probe - 2 * dm - 1];
            for (int k = 0; k < WSPR_SYMS; k++) off[k] = (int8_t)lrintf(((float)k - 81.0f) / 81.0f * (float)dr / (2.0f * DF) + b * curve(k) / DF);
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
                    if (sy > q->bs) { q->bs = sy; q->bb = b; q->bf = (float)(cb + fr - 256) * DF; q->bdr = (float)dr; q->bl = (k0 + 1) * 128; }
                }
        }
        if (q->probe <= np) return 0;
        if (q->bs < MINSYNC) return 1;
        q->lag = q->bl; q->b0 = q->bb; q->bs = -1e30f; q->probe = 0; q->dof = -1; q->ph = 2;
        return 0;
    }
    if (q->ph == 2) {                                     /* 5. fine: lag, frequency, drift, bend */
        int np = r->deep || q->b0 != 0 ? NPROBE : NPROBE - NBPROBE, p0 = q->probe, p1 = p0 + WSPR_SLICE_FINE < np ? p0 + WSPR_SLICE_FINE : np;
        for (int p = p0; p < p1; p++) probe(r, d, p);
        work(r, 2, (uint32_t)(p1 - p0));
        q->probe = (uint8_t)p1;
        if (p1 == np) { q->ph = 3; q->ntry = 0; }
        return 0;
    }
    const int8_t *t = tries[q->ntry];
    if (q->ph == 3) {                                     /* 6. a try: soft symbols, deinterleaved, scaled to rms 50 */
        int first = t[1] & FIRST;
        dtrial(r, d, first ? q->f0 : q->bf, first ? q->dr : q->bdr, first ? q->b0 : q->bb, q->bl + DEC * t[0], d->spg);
        memset(d->fs, 0, WSPR_SYMS * sizeof(float));
        if (t[1] & ONES) soft(d->spg, 1, d->fs, d->tmp);
        if (t[1] & THREES) soft(d->spg, 3, d->fs, d->tmp);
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
        int rc = wspr_fano_run(d->fano, &q->fano, WSPR_SLICE_FANO, (uint32_t)(r->fano_cyc ? r->fano_cyc : WSPR_FANO_CYC) * WSPR_NBITS * (uint32_t)t[2]);
        work(r, 3, q->fano.i - i0 + (rc > 0));
        if (rc < 0) { if (++q->ntry >= (r->deep ? NTRY : 3)) return 1; q->ph = 3; }
        if (rc > 0) { r->fano_ok++; q->ph = 5; q->probe = 0; }
        return 0;
    }
    uint8_t data[11];
    wspr_fano_bits(d->fano, data);
    struct wspr_msg msg;
    if (wspr_unpack_msg(data, &msg) < 0) return 1;
    /* 7. out of the window, so the next candidates and the next pass see past it. First its lag, to a
     * sample, or its symbols' edges stay behind: the match falls evenly to both sides of the right
     * one, so three lags place it, a block away at most: with little between them the fit can point anywhere.
     * f0 and dr hold the outer two, done with above. A part a call. */
    uint8_t sym[WSPR_SYMS];
    wspr_symbols(data, sym);
    int p = q->probe++;
    float m = known(r, sym, q->bl + (p == 0 ? -DEC : p == 1 ? DEC : 0), d->spg, p == 4);
    if (p == 0) q->f0 = m;
    else if (p == 1) q->dr = m;
    else if (p == 2) {
        float s = m - (q->f0 < q->dr ? q->f0 : q->dr), e = s > 0 ? 0.5f * DEC * (q->dr - q->f0) / s : 0;
        q->bl += (int32_t)lrintf(e > DEC ? DEC : e < -DEC ? -DEC : e);
    }
    if (p < 4) return 0;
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
    h.hz = WSPR_CENTER_HZ + q->bf; h.dt = ((float)q->bl - DELAY) / WSPR_BB_FS - WSPR_START_MS / 1000.0f; h.drift = q->bdr;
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
    d->sm = f; f += 512; d->tmp = f; f += 512; d->spg = f; f += NSPG * NSTEP; d->D = f; f += 2 * NDEC;
    d->fs = f; f += 162; d->cand = f; f += 3 * WSPR_MAX_CAND;
    d->soft = (uint8_t *)f; d->fano = (uint8_t *)f + 164;
}

static void tables(struct dec *d)
{
    for (int k = 0; k < NFFT; k++) {
        d->tw[2 * k] = cosf(2.0f * PI_F * (float)k / NFFT); d->tw[2 * k + 1] = sinf(2.0f * PI_F * (float)k / NFFT);
        d->win[k] = sinf(PI_F * (float)k / (NFFT - 1));
    }
}

BANK2_CODE int wspr_rx_step(struct wspr_rx *r, struct wspr_hit *hits, int max)
{
    if (!r->iq || r->state != WSPR_RX_FULL) return 0;
    struct dec D, *d = &D;
    layout(r, d);
    if (r->stage == 0) {
        tables(d);
        r->cand = 0; r->fano_ok = 0; r->nh = 0; r->pass = 0; r->stage = 1; r->col = 0; r->spent = 0;
        r->deep = r->passes <= 1;
        memset(r->most, 0, sizeof r->most);
        return -1;
    }
    int full = ++r->spent >= r->slices, done = 1;
    if (r->stage == 1) {                                  /* a pass's spectra, then its peaks */
        done = spectra(r, d);
        if (done) { r->nc = (int16_t)peaks(r, d); r->c = 0; r->fresh = 0; r->stage = 2; r->col = 0; r->q.ph = 0; done = !r->nc; }
    } else {                                              /* a part of one candidate */
        done = cand_step(r, d, hits, max);
        if (done) { r->col = 0; r->q.ph = 0; done = ++r->c >= r->nc; }
    }
    if (!done && !full) return -1;
    /* the pass is done: another while the last took something out, and one with every try */
    if (!full && (r->fresh ? r->pass + 1 < r->passes : !r->deep)) {
        if (!r->fresh || ++r->pass + 1 >= r->passes) r->deep = 1;
        r->stage = 1; r->col = 0;
        return -1;
    }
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
