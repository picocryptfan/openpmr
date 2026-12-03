/* fmdisc: the one FM discriminator SSTV and WeFax share. It gives the same bits as each receiver's own
 * loop did before (both kept here as the reference), and a tone reads as its frequency. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fmdisc.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define T FMDISC_TAPS
#define N 300000
static float x[N], co[T];

/* SSTV's loop before fmdisc: mixed with the oscillator, renormalised exactly each 1024 samples */
static void ref_sstv(float mix, float fs, float *out)
{
    static float hi[2 * T], hq[2 * T];
    memset(hi, 0, sizeof hi); memset(hq, 0, sizeof hq);
    float osc[2] = { 1.0f, 0.0f }, rot[2] = { cosf(6.28318531f * mix / fs), -sinf(6.28318531f * mix / fs) }, pi = 0, pq = 0;
    unsigned hp = 0, renorm = 0;
    for (int j = 0; j < N; j++) {
        const float xi = x[j] * osc[0], xq = x[j] * osc[1];
        const float o0 = osc[0] * rot[0] - osc[1] * rot[1];
        osc[1] = osc[0] * rot[1] + osc[1] * rot[0];
        osc[0] = o0;
        if (++renorm == 1024) { const float g = 1.0f / sqrtf(osc[0] * osc[0] + osc[1] * osc[1]); osc[0] *= g; osc[1] *= g; renorm = 0; }
        hi[hp] = hi[hp + T] = xi; hq[hp] = hq[hp + T] = xq;
        if (++hp == T) hp = 0;
        float yi = 0.0f, yq = 0.0f;
        for (int t = 0; t < T; t++) { yi += co[t] * hi[hp + t]; yq += co[t] * hq[hp + t]; }
        const float pr = yi * pi + yq * pq, pm = yq * pi - yi * pq;
        pi = yi; pq = yq;
        out[j] = atan2f(pm, pr);
    }
}

/* WeFax's loop before fmdisc: the conjugate mix, a first-order renormalisation each sample */
static void ref_wefax(float mix, float fs, float *out)
{
    static float hi[2 * T], hq[2 * T];
    memset(hi, 0, sizeof hi); memset(hq, 0, sizeof hq);
    float rc = 1.0f, rs = 0.0f, dc = cosf(2.0f * 3.14159265f * mix / fs), ds = sinf(2.0f * 3.14159265f * mix / fs), pi = 1.0f, pq = 0;
    int hp = 0;
    for (int i = 0; i < N; i++) {
        float xi = x[i] * rc, xq = -x[i] * rs;
        float c = rc * dc - rs * ds, s = rs * dc + rc * ds;
        float k = 1.5f - 0.5f * (c * c + s * s);
        rc = c * k; rs = s * k;
        hi[hp] = hi[hp + T] = xi; hq[hp] = hq[hp + T] = xq;
        if (++hp == T) hp = 0;
        float yi = 0.0f, yq = 0.0f;
        for (int t = 0; t < T; t++) { yi += co[t] * hi[hp + t]; yq += co[t] * hq[hp + t]; }
        float pr = yi * pi + yq * pq, pm = yq * pi - yi * pq;
        pi = yi; pq = yq;
        out[i] = atan2f(pm, pr);
    }
}

static float ref[N], got[N];

static void run(struct fmdisc *d, float mix, float fs, uint16_t every, float pi0)
{
    fmdisc_init(d, mix, fs, every);
    memcpy(d->co, co, sizeof co);
    d->pi = pi0;
    float pr, pm;
    for (int j = 0; j < N; j++) got[j] = fmdisc_step(d, x[j], &pr, &pm);
}

int main(void)
{
    static struct fmdisc d;
    const float fs = 12000.0f;
    float sum = 0.0f;
    for (int i = 0; i < T; i++) {   /* SSTV's 700 Hz low-pass */
        const float t = (float)(i - T / 2), wc = 2.0f * 700.0f / fs;
        co[i] = (i == T / 2 ? wc : sinf(3.14159265f * wc * t) / (3.14159265f * t)) * (0.54f + 0.46f * cosf(3.14159265f * t / (float)(T / 2)));
        sum += co[i];
    }
    for (int i = 0; i < T; i++) co[i] /= sum;
    unsigned r = 1; double ph = 0;
    for (int i = 0; i < N; i++) {   /* a swept tone in noise */
        ph += 2.0 * 3.14159265358979 * (1500.0 + 800.0 * sin(i * 0.0007)) / fs;
        r = r * 1664525u + 1013904223u;
        x[i] = (float)(0.5 * sin(ph)) + (float)((int)(r >> 8) - (1 << 23)) * 1e-8f;
    }
    ref_sstv(1700.0f, fs, ref); run(&d, 1700.0f, fs, 1024u, 0.0f);
    CHECK(memcmp(ref, got, sizeof ref) == 0);
    ref_wefax(1900.0f, fs, ref); run(&d, 1900.0f, fs, 1u, 1.0f);
    CHECK(memcmp(ref, got, sizeof ref) == 0);
    /* a 2000 Hz tone mixed at 1700: +300 Hz over the last 1200 samples (the image leaves a ripple a
     * sample), either renormalisation */
    for (int e = 0; e < 2; e++) {
        fmdisc_init(&d, 1700.0f, fs, e ? 1024u : 1u);
        memcpy(d.co, co, sizeof co);
        float pr, pm, f = 0.0f, mag = 0.0f;
        double avg = 0.0;
        for (int i = 0; i < 20000; i++) {
            f = fmdisc_step(&d, (float)sin(fmod(2.0 * 3.14159265358979 * 2000.0 * i / fs, 2.0 * 3.14159265358979)), &pr, &pm) * fs / 6.28318531f;
            mag = hypotf(d.osc[0], d.osc[1]);
            if (i >= 18800) avg += f / 1200.0;
        }
        if (fabs(avg - 300.0) >= 0.1) printf("tone: %f Hz, every %d\n", avg, e ? 1024 : 1);
        CHECK(fabs(avg - 300.0) < 0.1);
        CHECK(fabsf(mag - 1.0f) < 1e-4f);
    }
    printf("fmdisc: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
