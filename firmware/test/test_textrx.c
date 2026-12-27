/* CW, RTTY and PSK31 receive (decrx/textrx.h) on generated signals: SNR steps, the settings each way, the text */
#define _POSIX_C_SOURCE 199309L
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include "textrx.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FS 12000.0
#define FAR_MOST 0.1
#define FADE_PSK 0.72
#define FADE_RTTY 0.63
#define PSK_TAIL 28                     /* of the bits gen_psk sends after the text */
#define NMAX 3000000u
static float sig[NMAX];
static char got[4096]; static size_t ngot;
static void cb(void *u, char c) { (void)u; if (ngot + 1 < sizeof got) { got[ngot++] = c; got[ngot] = 0; } }

static uint32_t rs = 1;
static double urand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return ((double)rs + 1.0) / 4294967297.0; }
static double gauss(void) { return sqrt(-2.0 * log(urand())) * cos(6.283185307 * urand()); }
/* the signal's amplitude 1 (power 0.5); the noise to give snr dB in 2500 Hz */
static void add_noise(size_t n, double snr)
{
    const double sd = sqrt(1.2 / pow(10.0, snr / 10.0));
    for (size_t i = 0; i < n; i++) sig[i] += (float)(sd * gauss());
}

/* how much of the sent text came out: the longest common subsequence over the sent length */
static double score(const char *sent)
{
    static short L[256][1024];
    const size_t a = strlen(sent), b = ngot < 1023 ? ngot : 1023;
    for (size_t i = 0; i <= a; i++) for (size_t j = 0; j <= b; j++)
        L[i][j] = (short)(i == 0 || j == 0 ? 0 : sent[i - 1] == got[j - 1] ? L[i - 1][j - 1] + 1 : (L[i - 1][j] > L[i][j - 1] ? L[i - 1][j] : L[i][j - 1]));
    return (double)L[a][b] / (double)a;
}

static double ns_per_sample;
enum { D_CW, D_RTTY, D_PSK };
static union { struct cwrx cw; struct rttyrx rt; struct pskrx psk; } dec;
static void run(int kind, size_t n)
{
    ngot = 0; got[0] = 0;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (size_t i = 0; i < n; i += 32) {
        const size_t m = n - i < 32 ? n - i : 32;
        if (kind == D_CW) cwrx_feed(&dec.cw, sig + i, m);
        else if (kind == D_RTTY) rttyrx_feed(&dec.rt, sig + i, m);
        else pskrx_feed(&dec.psk, sig + i, m);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ns_per_sample = ((double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec)) / (double)n;
}

/* ---- CW ---- */
static const char *const CWA[26] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--",
    "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.." };
static const char *const CWD[10] = { "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
static size_t cw_tone(size_t n, double secs, bool on, double f, double *ph)
{
    const size_t k = (size_t)(secs * FS), r = 48;   /* 4 ms edges */
    for (size_t i = 0; i < k && n < NMAX; i++, n++) {
        double a = on ? 1.0 : 0.0;
        if (on && i < r) a = 0.5 - 0.5 * cos(3.14159265 * (double)i / (double)r);
        if (on && k - i <= r) a = 0.5 - 0.5 * cos(3.14159265 * (double)(k - i) / (double)r);
        sig[n] = (float)(a * sin(*ph)); *ph += 6.283185307 * f / FS;
    }
    return n;
}
static double cw_uneven;                /* each mark and gap longer or shorter by up to twice this share */
static double cw_len(double secs) { return cw_uneven > 0 ? secs * (1 + cw_uneven * fmax(-2, fmin(2, gauss()))) : secs; }
static bool cw_slows;                   /* gen_cw: from wpm to wpm2 a little a character, not at half the text */
/* text at wpm; from wpm2 on, after half the text */
static size_t gen_cw(const char *t, double wpm, double wpm2, double f)
{
    double ph = 0; size_t n = cw_tone(0, 0.5, false, f, &ph);
    const size_t len = strlen(t);
    for (size_t i = 0; i < len; i++) {
        const double dit = 1.2 / (cw_slows ? wpm + (wpm2 - wpm) * (double)i / (double)len : i < len / 2 ? wpm : wpm2);
        if (t[i] == ' ') { n = cw_tone(n, cw_len(4 * dit), false, f, &ph); continue; }
        const char *p = t[i] >= 'A' && t[i] <= 'Z' ? CWA[t[i] - 'A'] : CWD[t[i] - '0'];
        for (; *p; p++) { n = cw_tone(n, cw_len(*p == '.' ? dit : 3 * dit), true, f, &ph); n = cw_tone(n, cw_len(dit), false, f, &ph); }
        n = cw_tone(n, 2 * dit, false, f, &ph);
    }
    return cw_tone(n, 1.0, false, f, &ph);
}

/* ---- RTTY ---- */
static const char TL[] = "\1E\1A SIU\1DRJNFCKTZLWHYPQOBG\1MXV\1", TF[] = "\1" "3\1- \1" "87\1$4',!:(5\")2#6019?&\1./;\1";
static double rtty_stop = 1.5;          /* stop bits */
static bool rtty_ours;                  /* the bits as our own modulator makes them (rtty.c's Rtty_BaudotAdd, cut out of it) */
enum { RTTY_STOP_1, RTTY_STOP_1_5, RTTY_STOP_2 };
static struct { int stopbits; } send_cfg;
static struct { __typeof__(send_cfg) *config_p; } rttyDecoderData = { &send_cfg };
static struct { uint8_t char_bit_idx; uint16_t char_bits; } rtty_tx;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#include RTTY_SEND_BITS
#pragma GCC diagnostic pop
static size_t fsk_bits(size_t n, unsigned code, double baud, double fm, double fsp, double *ph, double *acc)
{
    if (rtty_ours) {
        rtty_tx.char_bits = 0; rtty_tx.char_bit_idx = 0; Rtty_BaudotAdd((uint8_t)code);
        for (unsigned b = 0; b < rtty_tx.char_bit_idx; b++) {
            *acc += FS / baud;
            for (; (double)n < *acc && n < NMAX; n++) { sig[n] = (float)sin(*ph); *ph += 6.283185307 * (rtty_tx.char_bits >> b & 1 ? fm : fsp) / FS; }
        }
        return n;
    }
    unsigned bits[8] = { 0, code & 1, code >> 1 & 1, code >> 2 & 1, code >> 3 & 1, code >> 4 & 1, 1, 1 };
    for (unsigned b = 0; b < 8; b++) {
        const double len = b == 7 ? rtty_stop - 1.0 : 1.0;
        *acc += len * FS / baud;
        for (; (double)n < *acc && n < NMAX; n++) { sig[n] = (float)sin(*ph); *ph += 6.283185307 * (bits[b] ? fm : fsp) / FS; }
    }
    return n;
}
static size_t gen_rtty(const char *t, double baud, double shift, bool rev, bool shifts)
{
    const double fm = rev ? 915 + shift : 915, fsp = rev ? 915 : 915 + shift;
    double ph = 0, acc = 0; size_t n = 0;
    for (; n < 6000; n++) { sig[n] = (float)sin(ph); ph += 6.283185307 * fm / FS; }   /* idle mark */
    acc = (double)n;
    bool figs = false;
    n = fsk_bits(n, 0x1F, baud, fm, fsp, &ph, &acc);
    for (const char *p = t; *p; p++) {
        const char *l = strchr(TL, *p), *f = strchr(TF, *p);
        if (*p == ' ') { n = fsk_bits(n, 4, baud, fm, fsp, &ph, &acc); if (shifts) figs = false; continue; }   /* a sender that knows unshift on space */
        if (l && figs && shifts) { n = fsk_bits(n, 0x1F, baud, fm, fsp, &ph, &acc); figs = false; }
        if (!l && f && !figs) { n = fsk_bits(n, 0x1B, baud, fm, fsp, &ph, &acc); figs = true; }
        n = fsk_bits(n, (unsigned)((l && !figs) || !f ? l - TL : f - TF), baud, fm, fsp, &ph, &acc);
    }
    for (int i = 0; i < 3; i++) n = fsk_bits(n, 0x1F, baud, fm, fsp, &ph, &acc);
    return n;
}

/* ---- PSK31 ---- */
static double psk_baud = 31.25; static int psk_idle = 48;
static size_t gen_psk(const char *t, double f, double t0)
{
    static uint8_t bits[8192]; size_t nb = 0;
    for (int i = 0; i < psk_idle; i++) bits[nb++] = 0;
    for (const char *p = t; *p; p++) {
        uint16_t c = pskrx_varicode[(unsigned char)*p]; int top = 15;
        while (!(c >> top & 1)) top--;
        for (int b = top; b >= 0; b--) bits[nb++] = c >> b & 1;
        bits[nb++] = 0; bits[nb++] = 0;
    }
    for (int i = 0; i < 48; i++) bits[nb++] = 1;
    size_t n = (size_t)(t0 * FS); memset(sig, 0, n * sizeof sig[0]);
    const double T = FS / psk_baud; double a = 1, ph = 0;
    for (size_t k = 0; k < nb; k++) {
        const double prev = a; if (!bits[k]) a = -a;
        for (size_t i = 0; i < (size_t)T; i++, n++) {
            const double amp = prev == a ? a : prev * cos(3.14159265 * (double)i / T);
            sig[n] = (float)(amp * cos(ph)); ph += 6.283185307 * f / FS;
        }
    }
    return n;
}

/* the letters wrong, left out or too many, for one sent */
static double wrong(const char *sent)
{
    static unsigned short D[2][4096]; const size_t a = strlen(sent);
    for (size_t j = 0; j <= ngot; j++) D[0][j] = (unsigned short)j;
    for (size_t i = 1; i <= a; i++) {
        D[i & 1][0] = (unsigned short)i;
        for (size_t j = 1; j <= ngot; j++) {
            const unsigned x = D[~i & 1][j - 1] + (sent[i - 1] != got[j - 1] ? 1u : 0u), y = D[~i & 1][j] + 1u, z = D[i & 1][j - 1] + 1u, m = x < y ? x : y;
            D[i & 1][j] = (unsigned short)(m < z ? m : z);
        }
    }
    return (double)D[a & 1][ngot] / (double)a;
}
/* every length of stop bit senders use, and our own send at its three settings, both speeds, after an idle mark and at
 * once out of noise (from the second word on: the squelch is still opening in the first). Two stop bits make a character
 * exactly eight bits long, and a wrong start then fits for longer: "W1AW" was read "WC1AW", by @IU1WXY's finding */
static void rtty_stops(void)
{
    static const char *const T[4] = { "CQ TEST DE W1AW 599 001 K", "TU 599 14 TU", "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG", "RYRYRY DE VE1XYZ TOM TOM OTTAWA 73" };
    static const double sb[8] = { 1, 1.42, 1.5, 1.75, 2, 1, 1.5, 2 }, lv[5] = { 60, 10, 5, 0, -5 }, most[5] = { 0.012, 0.015, 0.015, 0.03, 0.06 };
    for (int s = 0; s < 8; s++) {
        double e[5] = { 0 }, late = 0; rtty_ours = s >= 5; rtty_stop = sb[s]; send_cfg.stopbits = s - 5;
        for (int l = 0; l < 5; l++) for (int k = 0; k < 16; k++) {
            const char *t = T[k & 3]; const double baud = k & 4 ? 50 : 45.45; rs = 1200u + 31u * (uint32_t)k;
            size_t n = gen_rtty(t, baud, 170, false, true);
            if (k & 8) { memmove(sig + 18000, sig + 6000, (n - 6000) * sizeof sig[0]); memset(sig, 0, 18000 * sizeof sig[0]); n += 12000; }
            const size_t end = n; memset(sig + n, 0, 18000 * sizeof sig[0]); n += 18000; add_noise(n, lv[l]);
            const struct rttyrx_cfg c = { (float)baud, 170, 915, false, true };
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
            if (k & 8) { t = strchr(t, ' ') + 1; const char *q = strchr(got, ' '); if (q) { ngot -= (size_t)(q + 1 - got); memmove(got, q + 1, ngot + 1); } }
            const double w = wrong(t); e[l] += w / 16; if (getenv("TEXTRX_V") && w > 0) printf("  %.2f stop bits, %g baud, %+.0f dB: <%s>\n", sb[s], baud, lv[l], got);
            if (l == 0) {                   /* how long after its end the last letter is out: three shifts follow it */
                rttyrx_init(&dec.rt, &c, cb, NULL); ngot = 0; size_t at = 0;
                for (size_t i = 0; i < n; i += 32) { const size_t was = ngot; rttyrx_feed(&dec.rt, sig + i, 32); if (ngot > was) at = i; }
                late = fmax(late, ((double)at - ((double)end - 3 * (6 + (s >= 5 ? s == 5 ? 1 : 2 : sb[s])) * FS / baud)) / FS);
            }
        }
        printf("RTTY, %s%.2f stop bits: wrong %.3f clean, %.3f at +10, %.3f at +5, %.3f at 0, %.3f at -5 dB; the last letter out after %.2f s at the most\n", s >= 5 ? "our own send set to " : "", sb[s], e[0], e[1], e[2], e[3], e[4], late);
        for (int l = 0; l < 5; l++) CHECK(e[l] <= most[l], "RTTY, %.2f stop bits%s, %+.0f dB: %.3f wrong", sb[s], s >= 5 ? ", our own" : "", lv[l], e[l]);
        CHECK(late < 0.45, "RTTY, %.2f stop bits: the last letter %.2f s late", sb[s], late);
    }
    rtty_ours = false; rtty_stop = 1.5;
}

/* an over, then 6 s of noise: how many characters come after its last three, the mean of 8 runs. how: 0 it stops at once, 1 an
 * idle mark or a steady carrier of 1 s first, 2 the last second falls by 40 dB. *whole: the share of runs with those three printed */
static double after(int kind, const char *t, double snr, int how, double *whole)
{
    const size_t l = strlen(t); double sum = 0; *whole = 0;
    for (uint32_t k = 0; k < 8; k++) {
        static float tone[12000]; rs = 900u + 37u * k;
        size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) : gen_psk(t, 1000, 0.3);
        if (kind == D_RTTY) {               /* as far as the last character's stop bit: the generator adds three shifts */
            n -= (size_t)(22.6 * FS / 45.45); size_t z = n; while (sig[z - 1] < 0 || sig[z] < 0 || sig[z - 1] > sig[z]) z--;
            const double p0 = asin(fmin(1, sig[z])); for (size_t i = 0; i < 12000; i++) tone[i] = (float)sin(p0 + 6.283185307 * 915 / FS * (double)(i + 1));
            n = z + 1;
        } else for (size_t i = 0; i < 12000; i++) tone[i] = (float)sin(6.283185307 * 1000 / FS * (double)(n + i));
        if (how == 1) { memcpy(sig + n, tone, sizeof tone); n += 12000; }
        if (how == 2) for (size_t i = 0; i < 12000; i++) sig[n - 12000 + i] *= (float)pow(10, -2.0 * (double)i / 12000);
        memset(sig + n, 0, 72000 * sizeof sig[0]); n += 72000; add_noise(n, snr);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        run(kind, n);
        const char *q = NULL, *z = got; while ((z = strstr(z, t + l - 3))) q = z++;
        *whole += q ? 0.125 : 0; sum += (double)(q ? strlen(q + 3) : ngot > l ? ngot - l : 0) / 8;
    }
    return sum;
}
/* overs through a deep fading: the size goes from 1 to .06 and back 0.3 to 0.7 times a second. The share right, the mean of the runs; snr against the unfaded */
static double fading(int kind, const char *t, double snr, int runs)
{
    double sum = 0;
    for (int k = 0; k < runs; k++) {
        rs = 500u + 41u * (uint32_t)k;
        size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) : gen_psk(t, 1000, 0.3);
        const double f0 = 0.3 + 0.4 * urand(), p = 6.28 * urand(), f1 = 0.1 + 0.3 * urand();
        for (size_t i = 0; i < n; i++) sig[i] *= (float)((0.55 + 0.45 * sin(6.2832 * f0 * (double)i / FS + p)) * (0.8 + 0.2 * sin(6.2832 * f1 * (double)i / FS)));
        memset(sig + n, 0, 48000 * sizeof sig[0]); n += 48000; add_noise(n, snr);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        run(kind, n); sum += score(t) / runs;
    }
    return sum;
}
static void ends(int kind, const char *name, const char *lng, const char *shrt, double weak, double most)
{
    const double lv[4] = { 30, 10, 0, weak };
    for (int t = 0; t < 2; t++) for (int how = 0; how < 3; how++) for (int s = 0; s < 4; s++) {
        double w; const double x = after(kind, t ? shrt : lng, lv[s], how, &w);
        printf("%s, %s over, %s, %+.0f dB: %.1f characters after it, its last three printed %.2f\n", name, t ? "short" : "long", how == 0 ? "stops" : how == 1 ? "idles" : "fades", lv[s], x, w);
        CHECK(x <= (how == 2 && most < 1.0 ? 1.0 : most), "%s: %.1f characters after an over", name, x);   /* faded: some may be the last of the text, read wrong */
        if (how != 2) CHECK(w >= (s == 3 ? 0.6 : 0.99), "%s: the end of the over lost, %.2f", name, w);
    }
}

/* the words of t, all different, that came out a second time, or after one sent later */
static int again(const char *t)
{
    char w[32][16]; int n = 0, k = 0, newest = -1, bad = 0; bool seen[32] = { false }; static char g[4096]; strcpy(g, got);
    for (const char *p = t; *p; p++) if (*p == ' ') { w[n++][k] = 0; k = 0; } else w[n][k++] = *p;
    w[n++][k] = 0;
    for (char *p = strtok(g, " "); p; p = strtok(NULL, " ")) for (int i = 0; i < n; i++) if (!strcmp(p, w[i])) { bad += seen[i] || i < newest; seen[i] = true; if (i > newest) newest = i; }
    return bad;
}
/* a text through dips of db for secs, 2.5 to 4.5 s apart: letters lost a run; *most the characters that waited, at the most; with
 * flushes, one 1.5 s after each dip begins: *kept those that waited before one, and still did after it */
static double dips(int kind, const char *t, double snr, double db, double secs, int runs, bool flush, unsigned *most, unsigned *kept)
{
    double lost = 0; *most = 0; kept[0] = kept[1] = 0;
    for (int k = 0; k < runs; k++) {
        static size_t at[64]; unsigned na = 0; rs = 700u + 29u * (uint32_t)k;
        size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) : gen_psk(t, 1000, 0.3);
        for (size_t p = (size_t)((4 + 2 * urand()) * FS); p + (size_t)(secs * FS) < n && na < 64; p += (size_t)((secs + 2.5 + 2 * urand()) * FS)) { at[na++] = p; for (size_t i = 0; i < (size_t)(secs * FS); i++) sig[p + i] *= (float)pow(10, -db / 20); }
        memset(sig + n, 0, 48000 * sizeof sig[0]); n += 48000; add_noise(n, snr);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        ngot = 0; got[0] = 0; unsigned a = 0;
        for (size_t i = 0; i + 48 <= n; i += 48) {
            if (kind == D_RTTY) rttyrx_feed(&dec.rt, sig + i, 48); else pskrx_feed(&dec.psk, sig + i, 48);
            const unsigned wn = kind == D_RTTY ? dec.rt.wn : dec.psk.wn; if (wn > *most) *most = wn;
            if (flush && a < na && i >= at[a] + 18000) { a++; kept[0] += wn; if (kind == D_RTTY) rttyrx_flush(&dec.rt); else pskrx_flush(&dec.psk); kept[1] += kind == D_RTTY ? dec.rt.wn : dec.psk.wn; }
        }
        lost += (1 - score(t)) * (double)strlen(t) / runs;
    }
    return lost;
}
/* two overs with noise between and 6 s of it before, the second at snr2: letters of the first and the second not read, and characters that are nobody's, a run */
static void two(int kind, double f, double snr, double snr2, double gap, int runs, double r[3])
{
    static const char *const A[2] = { "THE RIG RUNS TEN WATTS HERE", "the rig runs ten watts here" }, *const B[2] = { "NAME IS SAM WEATHER COLD", "name is sam weather cold" };
    static float one[NMAX / 4]; const char *a = A[kind == D_PSK], *b = B[kind == D_PSK]; r[0] = r[1] = r[2] = 0;
    for (int k = 0; k < runs; k++) {
        rs = 2000u + 53u * (uint32_t)k;
        size_t n = 72000 + (size_t)(12000 * urand()), m = kind == D_RTTY ? gen_rtty(a, 45.45, 170, false, true) : gen_psk(a, f, 0);
        memcpy(one, sig, m * sizeof sig[0]); const size_t p = n + m + (size_t)((gap + 0.03 * urand()) * FS), q = kind == D_RTTY ? gen_rtty(b, 45.45, 170, false, true) : gen_psk(b, f, 0);
        memmove(sig + p, sig, q * sizeof sig[0]); memset(sig, 0, p * sizeof sig[0]); memcpy(sig + n, one, m * sizeof sig[0]);
        for (size_t i = p; i < p + q; i++) sig[i] *= (float)pow(10, (snr2 - snr) / 20);
        n = p + q; memset(sig + n, 0, 36000 * sizeof sig[0]); n += 36000; add_noise(n, snr);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else { pskrx_init(&dec.psk, 1000, cb, NULL); pskrx_set_baud(&dec.psk, (float)psk_baud); }
        run(kind, n); char both[64]; snprintf(both, sizeof both, "%s %s", a, b); CHECK(again(both) == 0, "a word twice or out of order: <%s>", got);
        const double x = (1 - score(a)) * (double)strlen(a), y = (1 - score(b)) * (double)strlen(b);
        r[0] += x / runs; r[1] += y / runs; r[2] += ((double)ngot - (double)strlen(a) - (double)strlen(b) + x + y) / runs;
    }
}
/* PSK31: two stations in one signal. b is NULL for a carrier of 20 s; the second is by times as strong. Noise 5 s before, 3 s after; heard at 1000 Hz */
static void pair(const char *a, double fa, const char *b, double fb, double by, double gap, double snr)
{
    static float one[NMAX / 4]; const size_t p = (size_t)((5 + urand()) * FS), m = gen_psk(a, fa, 0); memset(one, 0, sizeof one); memcpy(one + p, sig, m * sizeof sig[0]);
    const size_t q = p + (gap < 0 ? 0 : m) + (size_t)(fabs(gap) * FS); size_t k = 240000;     /* gap under 0: that long after the first one's start */
    if (b) k = gen_psk(b, fb, 0); else for (size_t i = 0; i < k; i++) sig[i] = (float)cos(6.283185307 * fb / FS * (double)i);
    for (size_t i = 0; i < k; i++) one[q + i] += (float)by * sig[i];
    const size_t n = (q + k > p + m ? q + k : p + m) + 36000; memcpy(sig, one, n * sizeof sig[0]); add_noise(n, snr);
    pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n);
}
/* PSK31: a station at fa sends a, and when a2 is given a2 gap s after it, beside another at fb, by times as strong: b over and over from
 * the middle of a on, or a steady carrier all along when b is NULL. The first starts after 6 to 8 s of noise */
static void beside(const char *a, const char *a2, double gap, double fa, const char *b, double fb, double by, double snr)
{
    static float all[NMAX / 4]; memset(all, 0, sizeof all);
    const size_t p = (size_t)((6 + 2 * urand()) * FS), m = gen_psk(a, fa, 0); memcpy(all + p, sig, m * sizeof sig[0]); size_t end = p + m;
    if (a2) { const size_t q = end + (size_t)(gap * FS), k = gen_psk(a2, fa, 0); memcpy(all + q, sig, k * sizeof sig[0]); end = q + k; }
    const size_t n = end + 36000, from = b ? p + m / 2 : 0;
    if (b) (void)gen_psk(b, fb, 0); else for (size_t i = 0; i < n; i++) sig[i] = (float)cos(6.283185307 * fb / FS * (double)i);
    for (size_t i = from; i < n; i++) all[i] += (float)by * sig[i - from];
    memcpy(sig, all, n * sizeof sig[0]); add_noise(n, snr); pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n);
}
/* band sound that is no station: what each decoder prints of 120 s of it. 0 a steady carrier on each tone, 1 on one, 2 FT8-like
 * signals (8 tones, 6.25 Hz and 0.16 s each, 12.6 s of every 15), 3 crashes, 4 one slow keyed carrier, 5 the two tones taking turns
 * with no bit's timing, 6 FT8-like signals and crashes */
static const char *const BAND[7] = { "two carriers", "one carrier", "FT8-like signals", "crashes", "a keyed carrier", "two tones in turns", "FT8-like signals and crashes" };
static unsigned band(int kind, int what, uint32_t seed)
{
    const size_t n = 120 * 12000; memset(sig, 0, n * sizeof sig[0]); rs = 3000u + 77u * seed;
    const double f0 = kind == D_RTTY ? 915 : 1000, f1 = kind == D_RTTY ? 1085 : 1031;
    if (what <= 1) for (size_t i = 0; i < n; i++) sig[i] = (float)(sin(6.283185307 * f0 / FS * (double)i) + (what ? 0 : 0.9 * sin(6.283185307 * f1 / FS * (double)i)));
    if (what == 2 || what == 6) for (int k = 0; k < 12; k++) {
        const double f = 850 + 270 * urand(), by = pow(10, -urand()); double ph = 0;
        for (int slot = 0; slot < 8; slot++) for (int y = 0; y < 79; y++) {
            const double w = 6.283185307 * (f + 6.25 * floor(8 * urand())) / FS; const size_t p = (size_t)((slot * 15 + 0.5 + 0.16 * y) * FS);
            for (size_t i = 0; i < 1920; i++) { sig[p + i] += (float)(by * sin(ph)); ph += w; }
        }
    }
    if (what == 3 || what == 6) for (int k = 0; k < 600; k++) {
        const size_t p = (size_t)(urand() * (double)(n - 3000)); const double by = 30 * urand(), len = 60 + 600 * urand();
        for (size_t i = 0; i < 3000; i++) sig[p + i] += (float)(by * exp(-(double)i / len) * gauss());
    }
    if (what == 4 || what == 5) { double ph = 0; bool on = false; size_t next = 0;
        for (size_t i = 0; i < n; i++) { if (i >= next) { on = !on; next = i + (size_t)((0.02 + 0.25 * urand()) * FS); } sig[i] = what == 4 && !on ? 0.0f : (float)sin(ph); ph += 6.283185307 * (what == 5 && on ? f1 : f0) / FS; } }
    add_noise(n, 10);
    const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
    if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else if (kind == D_PSK) pskrx_init(&dec.psk, 1000, cb, NULL); else cwrx_init(&dec.cw, 1000, 25, cb, NULL);
    run(kind, n); return (unsigned)ngot;
}
static void bands(void)
{
    for (int w = 0; w < 7; w++) {
        unsigned r = 0, p = 0; for (uint32_t k = 0; k < 4; k++) { r += band(D_RTTY, w, k); p += band(D_PSK, w, k); }
        printf("8 minutes of %s: RTTY prints %u characters, PSK31 %u\n", BAND[w], r, p);
        CHECK(r <= (w == 5 ? 472u : 8u), "RTTY printed %u characters of %s", r, BAND[w]);   /* two tones in turns are nearly RTTY: fldigi's 59 a minute; 1087 without the check */
    }
}
/* the first characters of a call are all printed: those lost at its start, and how long after its first character is over the first is out; a mean of 16 */
static double begin(double baud, double shift, double snr, double *late)
{
    static const char T[] = "CQ TEST DE W1AW W1AW K"; double lost = 0; *late = 0;
    for (uint32_t k = 0; k < 16; k++) {
        rs = 4000u + 91u * k; size_t n = gen_rtty(T, baud, shift, false, true); const size_t lead = 48000 + (size_t)(6000 * urand());
        memmove(sig + lead, sig, n * sizeof sig[0]); memset(sig, 0, lead * sizeof sig[0]); n += lead; memset(sig + n, 0, 24000 * sizeof sig[0]); n += 24000; add_noise(n, snr);
        const struct rttyrx_cfg c = { (float)baud, (float)shift, 915, false, true };
        rttyrx_init(&dec.rt, &c, cb, NULL); ngot = 0; got[0] = 0; size_t at = n;
        for (size_t i = 0; i + 32 <= n; i += 32) { rttyrx_feed(&dec.rt, sig + i, 32); if (ngot && at == n) at = i; }
        const char *q = NULL; unsigned miss = 0;
        for (; miss < 8 && !(q = strstr(got, (char[4]){ T[miss], T[miss + 1], T[miss + 2], 0 })); miss++) ;
        lost += miss / 16.0; *late += ((double)at - (double)lead - 6000 - 15 * FS / baud) / FS / 16;
    }
    return lost;
}
static void begins(void)
{
    static const char *const O[4] = { "K", "TU", "73", "R 599" };           /* an over of one letter or two, and nothing after it, is printed too */
    for (int s = 0; s < 2; s++) for (int o = 0; o < 4; o++) { int ok = 0; for (uint32_t k = 0; k < 20; k++) {
        rs = 9000u + 77u * k; size_t n = gen_rtty(O[o], 45.45, 170, false, true) - (size_t)(22.6 * FS / 45.45); const size_t le = 60000 + (size_t)(9000 * urand());
        memmove(sig + le, sig, n * sizeof sig[0]); memset(sig, 0, le * sizeof sig[0]); n += le; memset(sig + n, 0, 48000 * sizeof sig[0]); n += 48000; add_noise(n, s ? 0 : 15);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true }; rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n); ok += strstr(got, O[o]) != NULL; }
        CHECK(ok >= 19, "RTTY: \"%s\" alone printed %d times of 20", O[o], ok); }
    for (int b = 0; b < 2; b++) for (int s = 0; s < 4; s++) {
        static const double lv[4] = { 20, 0, -5, -8 }, most[4] = { 0, 0, 0.3, 2.3 }; double late; const double x = begin(b ? 50 : 45.45, b ? 450 : 170, lv[s], &late);
        printf("RTTY %s, %+.0f dB: %.2f characters lost at the start of a call, the first out after %.2f s\n", b ? "50/450" : "45/170", lv[s], x, late);
        CHECK(x <= most[s], "RTTY: %.2f characters lost at the start at %+.0f dB", x, lv[s]);
    }
}
int main(void)
{
    if (getenv("TEXTRX_STOPS")) { rtty_stops(); return fails != 0; }
    if (getenv("TEXTRX_BAND")) { bands(); begins(); return fails != 0; }
    bands(); begins();
    static const char CQ[] = "CQ CQ DE VE1XYZ VE1XYZ K";
    static const char PAR[] = "PARIS PARIS 73";
    printf("SNR dB in 2500 Hz:   +10    +5     0    -5   -10   -15\n");
    /* CW: 20 WPM at 700 Hz, the decoder told 700 and 25 WPM to start */
    const double steps[6] = { 10, 5, 0, -5, -10, -15 };
    double r[6];
    for (int s = 0; s < 6; s++) {
        rs = 7u + (uint32_t)s; size_t n = gen_cw(CQ, 20, 20, 700); add_noise(n, steps[s]);
        cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n); r[s] = score(CQ);
        if (getenv("TEXTRX_V")) printf("  %+.0f dB: \"%s\"\n", steps[s], got);
    }
    printf("CW 20 WPM          %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f  (%.0f ns a sample)\n", r[0], r[1], r[2], r[3], r[4], r[5], ns_per_sample);
    CHECK(r[0] > 0.99 && r[1] > 0.99 && r[2] > 0.95, "CW at +10, +5, 0 dB");
    /* speed tracking: 5 and 50 WPM from a 20 WPM start, and 15 to 35 within the text */
    const double sp[3][2] = { { 5, 5 }, { 50, 50 }, { 15, 35 } };
    for (int k = 0; k < 3; k++) {
        rs = 99; size_t n = gen_cw(PAR, sp[k][0], sp[k][1], 700); add_noise(n, 5);
        cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, n);
        printf("CW %2.0f to %2.0f WPM: \"%s\", %u WPM at the end\n", sp[k][0], sp[k][1], got, cwrx_wpm(&dec.cw));
        CHECK(score(PAR) > 0.85, "CW speed %g-%g", sp[k][0], sp[k][1]);
        CHECK(fabs(cwrx_wpm(&dec.cw) - sp[k][1]) <= 0.2 * sp[k][1], "CW speed read %u", cwrx_wpm(&dec.cw));
    }
    /* QRN: crashes 30 times the signal, 3 ms long, 8 a second, at +5 dB */
    {
        rs = 5; size_t n = gen_cw(CQ, 20, 20, 700); add_noise(n, 5);
        for (size_t i = 6000; i + 36 < n; i += 1500) { const double a = 30.0 * (urand() < 0.5 ? -1 : 1); for (size_t j = 0; j < 36; j++) sig[i + j] += (float)(a * (0.5 + gauss() * 0.5)); }
        cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, n);
        printf("CW in QRN: \"%s\"\n", got);
        CHECK(score(CQ) > 0.9, "CW in QRN %.2f", score(CQ));
    }
    /* a strong station: every character right, after a quiet start and again after 3 s of silence (the blanker's level has
     * fallen to the noise by then); on the pitch and 80 Hz off it */
    {
        static const double hot[7] = { 12, 15, 18, 20, 25, 30, 40 };
        for (int s = 0; s < 7; s++) for (int wpm = 12; wpm <= 36; wpm += 12) {
            rs = 60u + (uint32_t)s; size_t n = gen_cw(PAR, wpm, wpm, 700);
            const size_t q = n + 36000; memset(sig + n, 0, 36000 * sizeof sig[0]); memcpy(sig + q, sig, n * sizeof sig[0]); n += q;
            add_noise(n, hot[s]); cwrx_init(&dec.cw, s & 1 ? 780 : 700, 20, cb, NULL); run(D_CW, n);
            const char *a = strstr(got, "PARIS 73"), *b = a ? strstr(a + 1, "PARIS PARIS 73") : NULL;
            if (wpm == 24 || !a || !b) printf("CW at +%.0f dB, %d WPM: \"%s\"\n", hot[s], wpm, got);
            CHECK(a && b, "CW strong, +%.0f dB, %d WPM", hot[s], wpm);
        }
    }
    /* silence first (a muted receiver: samples of exactly 0, or next to it), then a signal: read, not blanked for good */
    for (int k = 0; k < 2; k++) {
        rs = 68; size_t n = gen_cw(PAR, 20, 20, 700);
        memmove(sig + 24000, sig, n * sizeof sig[0]); memset(sig, 0, 24000 * sizeof sig[0]); n += 24000; add_noise(n, 10);
        for (size_t i = 0; i < 6000; i++) sig[i] = k ? 1e-6f * (float)(i & 1) : 0.0f;
        cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, n);
        printf("CW after silence: \"%s\"\n", got);
        CHECK(score(PAR) > 0.95, "CW after %s", k ? "near silence" : "silence");
    }
    /* long crashes: 40 ms of noise 30 times the signal, twice a second, at +5 dB: none of it read as a mark */
    {
        double sum = 0; size_t extra = 0;
        for (uint32_t k = 0; k < 5; k++) {
            rs = 70u + k; size_t n = gen_cw(CQ, 20, 20, 700); add_noise(n, 5);
            for (size_t i = 6000 + 1000 * k; i + 480 < n; i += 6000) for (size_t j = 0; j < 480; j++) sig[i + j] += (float)(30.0 * gauss());
            cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, n); sum += score(CQ) / 5; extra += ngot;
        }
        printf("CW in 40 ms crashes, mean of 5: %.2f, %zu characters for %zu\n", sum, extra, 5 * (sizeof CQ - 1));
        CHECK(sum > 0.6, "CW in long crashes %.2f", sum);
    }
    /* noise alone: next to nothing printed */
    {
        rs = 11; memset(sig, 0, 240000 * sizeof sig[0]); add_noise(240000, 0);
        cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, 240000);
        printf("CW, 20 s of noise: %zu characters\n", ngot);
        CHECK(ngot <= 10, "CW noise %zu", ngot);
    }
    /* a sender who slows down keeps the long figures; stations at two speeds in turn; one after a minute of noise; one 40 Hz off the
     * pitch: the letters lost, the mean of 8 runs */
    {
        static const char F[] = "599 1030 W1AW 0900 JQ1YYY 100W 5010 KP 19 0 1030 0900 TU 73", T1[] = "CQ DE VE1ABC RIG HERE 100W K", T2[] = "R R UR 599 599 NAME SAM HW K";
        static const struct { const char *what; double w1, w2, off, snr, first; int overs; double most; } S[8] = {
            { "figures, slowing from 22 to 15 WPM", 22, 15, 0, 10, 2, 0, 0.5 }, { "figures, slowing from 20 to 14 WPM", 20, 14, 0, 10, 2, 0, 0.5 },
            { "30 and 15 WPM in turn", 30, 15, 0, 10, 1, 4, 3 }, { "35 and 12 WPM in turn", 35, 12, 0, 10, 1, 4, 7 }, { "12 and 35 WPM in turn", 12, 35, 0, 10, 1, 4, 1.5 },
            { "13 WPM after a minute of noise", 13, 13, 0, 10, 60, 1, 2.5 },
            { "12 WPM, 40 Hz off, +5 dB", 12, 12, 40, 5, 1, 2, 3 }, { "20 WPM, 40 Hz off, +5 dB", 20, 20, 40, 5, 1, 2, 3 } };
        static float all[NMAX / 2]; static char sent[256];
        for (int c = 0; c < 8; c++) {
            double lost = 0;
            for (uint32_t k = 0; k < 8; k++) {
                rs = 8100u + 97u * k + 13u * (uint32_t)c; const double f = 700 + (k & 1 ? -1 : 1) * S[c].off; size_t n = (size_t)(S[c].first * FS); memset(all, 0, sizeof all); sent[0] = 0;
                for (int o = 0; o < (S[c].overs ? S[c].overs : 1); o++) {
                    const char *t = !S[c].overs ? F : (o ^ (S[c].overs == 1)) & 1 ? T2 : T1; const double w = o & 1 ? S[c].w2 : S[c].w1;
                    cw_slows = !S[c].overs; const size_t m = gen_cw(t, w, S[c].overs ? w : S[c].w2, f); cw_slows = false;
                    memcpy(all + n, sig, m * sizeof sig[0]); n += m + 6000u; strcat(sent, t); strcat(sent, " ");
                }
                n += 18000u; memcpy(sig, all, n * sizeof sig[0]); add_noise(n, S[c].snr);
                cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n); sent[strlen(sent) - 1u] = '\0'; lost += (1 - score(sent)) * (double)strlen(sent) / 8;
                if (getenv("TEXTRX_V")) printf("  \"%s\"\n", got);
            }
            printf("CW %s: %.2f letters lost\n", S[c].what, lost);
            CHECK(lost <= S[c].most, "CW %s: %.2f letters lost", S[c].what, lost);
        }
    }
    /* overs that begin with a long letter, each after a pause: the wait for a new station's speed must not outlast what is kept. A
     * first over goes from w1 to w2, then six at w2; the first words not read whole, the mean of 8 runs */
    {
        static const char *const O[6] = { "0900 UTC TEST", "JO2AA DE SAM", "9Y4D UR 5NN", "1908 KC NOW", "YJ0CA TU 73", "QQ5X AGN PSE" };
        static const double V[6][2] = { { 41, 41 }, { 44, 44 }, { 47, 47 }, { 26, 22.5 }, { 24, 20.5 }, { 20, 14.5 } };
        for (int c = 0; c < 6; c++) {
            double lost = 0;
            for (uint32_t k = 0; k < 8; k++) {
                rs = 8900u + 89u * k + 7u * (uint32_t)c; cwrx_init(&dec.cw, 700, 25, cb, NULL);
                cw_slows = true; size_t n = gen_cw("CQ CQ DE VE1ABC NAME HR IS ANN ES RIG RUNS 5W K", V[c][0], V[c][1], 700); cw_slows = false; add_noise(n, 10); run(D_CW, n);
                for (unsigned o = 0; o < 6; o++) {
                    const char *t = O[(o + k) % 6u]; char w[8]; sscanf(t, "%7s", w); n = gen_cw(t, V[c][1], V[c][1], 700);
                    const size_t more = (size_t)(urand() * FS); memset(sig + n, 0, more * sizeof sig[0]); n += more; add_noise(n, 10); run(D_CW, n);
                    lost += strstr(got, w) ? 0 : 1.0 / 8; if (getenv("TEXTRX_V")) printf("  \"%s\" <%s>\n", t, got);
                }
            }
            printf("CW a long letter first, %g WPM after %g: %.2f of 6 first words lost\n", V[c][1], V[c][0], lost);
            CHECK(lost <= 0.5, "CW a long letter first, %g WPM after %g: %.2f lost", V[c][1], V[c][0], lost);
        }
    }
    /* two stations at two speeds in turn, our own transmission between: what waits is printed before it and what was heard is
     * forgotten, and .3 to .5 s are heard on each side of it. The letters lost, the mean of 8 runs of 8 overs */
    {
        static const char *const O[4] = { "9Y4D 1030 TU", "JO2AA 100W 73", "0900 OH2BH K", "1908 QRP WX 0C" };
        static const double V[3][2] = { { 27, 15 }, { 24, 14 }, { 31, 17 } }; static char sent[256], heard[1024];
        for (int c = 0; c < 3; c++) {
            double lost = 0;
            for (uint32_t k = 0; k < 8; k++) {
                rs = 9700u + 83u * k + 11u * (uint32_t)c; cwrx_init(&dec.cw, 700, 25, cb, NULL); sent[0] = heard[0] = 0;
                for (unsigned o = 0; o < 8; o++) {
                    const char *t = O[(o + k) % 4u]; size_t n = gen_cw(t, V[c][o & 1u], V[c][o & 1u], 700), from = (size_t)(urand() * 0.2 * FS);
                    if (!o) from = 0;       /* gen_cw: .5 s before it, 1 s after */
                    n -= 12000 - (size_t)((0.3 + 0.2 * urand()) * FS); add_noise(n, 10);
                    memmove(sig, sig + from, (n - from) * sizeof sig[0]); run(D_CW, n - from);
                    cwrx_flush(&dec.cw); cwrx_drop(&dec.cw); strcat(sent, o ? " " : ""); strcat(sent, t); if (ngot > 100) got[100] = 0; strcat(heard, got); strcat(heard, " ");
                }
                strcpy(got, heard); ngot = strlen(got); lost += (1 - score(sent)) * (double)strlen(sent) / 8;
                if (getenv("TEXTRX_V")) printf("  \"%s\"\n", got);
            }
            printf("CW %g and %g WPM in turn, our transmission between: %.2f letters lost of %zu\n", V[c][0], V[c][1], lost, strlen(sent));
            CHECK(lost <= 1, "CW %g and %g WPM, our transmission between: %.2f lost", V[c][0], V[c][1], lost);
        }
    }
    /* weak signals, deep fading, uneven and slow sending, a station beside it: the best path against the threshold it replaced, whose
     * figures are in the comment of each. 4 runs of 70 characters */
    {
        static const char T[] = "THE RIG HERE RUNS TEN WATTS INTO A LONG WIRE NAME IS SAM UR 599 599 QTH HALIFAX K";
        static const struct { const char *what; double wpm, snr, jit, beside; bool fade; double least; } C[7] = {
            { "at -4 dB", 20, -4, 0, 0, false, 0.93 }, { "at -3 dB, 12 WPM", 12, -3, 0, 0, false, 0.98 }, { "at -2 dB, 35 WPM", 35, -2, 0, 0, false, 0.96 },
            { "fading, +6 dB", 20, 6, 0, 0, true, 0.70 }, { "fading, 0 dB", 20, 0, 0, 0, true, 0.57 },
            { "20 % uneven, +10 dB", 20, 10, 0.2, 0, false, 0.96 }, { "a station 150 Hz away 6 dB stronger, +10 dB", 20, 10, 0, 2, false, 0.98 } };
        static float one[NMAX / 4];
        for (int c = 0; c < 7; c++) {
            double sum = 0;
            for (uint32_t k = 0; k < 4; k++) {
                rs = 6000u + 71u * k; cw_uneven = C[c].jit; size_t n = gen_cw(T, C[c].wpm, C[c].wpm, 700); cw_uneven = 0;
                if (C[c].fade) { const double f0 = 0.3 + 0.4 * urand(), p = 6.28 * urand(); for (size_t i = 0; i < n; i++) sig[i] *= (float)(0.55 + 0.45 * sin(6.2832 * f0 * (double)i / FS + p)); }
                if (C[c].beside > 0) { memcpy(one, sig, n * sizeof sig[0]); const size_t m = gen_cw("BEAM UP AT TEN METERS HR WX COLD ES WINDY TODAY OM HW CPY BK TO U NOW", 23, 23, k & 1 ? 850 : 550); for (size_t i = m; i < n; i++) sig[i] = 0; for (size_t i = 0; i < n; i++) sig[i] = one[i] + (float)C[c].beside * sig[i]; }
                memset(sig + n, 0, 12000 * sizeof sig[0]); n += 12000; add_noise(n, C[c].snr);
                cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n); sum += score(T) / 4;
            }
            printf("CW %s: %.3f\n", C[c].what, sum);
            CHECK(sum >= C[c].least, "CW %s: %.3f", C[c].what, sum);
        }
    }
    /* before a transmission: the last letter comes out at once, once, and nothing after a pause */
    {
        rs = 78; const size_t n = gen_cw(PAR, 20, 20, 700); add_noise(n, 10); cwrx_init(&dec.cw, 700, 20, cb, NULL);
        run(D_CW, n - 12000 + 3600); const size_t was = ngot; cwrx_flush(&dec.cw); const double s = score(PAR); const size_t now = ngot; cwrx_flush(&dec.cw);
        printf("CW 0.3 s after the last letter: %zu characters, %zu with the flush\n", was, now);
        CHECK(s > 0.99 && now > was && ngot == now, "CW flush: \"%s\"", got);
        cwrx_init(&dec.cw, 700, 20, cb, NULL); run(D_CW, n - 12000 + 3600); const size_t had = ngot; cwrx_drop(&dec.cw); cwrx_flush(&dec.cw);
        CHECK(ngot == had, "CW drop: %zu more", ngot - had);
    }
    /* the pitch each way: right, and 300 Hz off (nothing) */
    {
        rs = 3; size_t n = gen_cw(CQ, 20, 20, 600); add_noise(n, 5);
        cwrx_init(&dec.cw, 600, 20, cb, NULL); run(D_CW, n); CHECK(score(CQ) > 0.99, "CW pitch 600");
        cwrx_init(&dec.cw, 900, 20, cb, NULL); run(D_CW, n); CHECK(score(CQ) < 0.3, "CW pitch 900 heard 600: \"%s\"", got);
        CHECK(strcmp(cwrx_lookup("...-.-"), "<SK>") == 0 && cwrx_lookup("........") == NULL, "CW table");
    }

    /* RTTY */
    rtty_stops();
    static const char RT[] = "CQ TEST DE W1AW 599 001 K";
    const double baud[2] = { 45.45, 50 }, shift[2] = { 170, 450 };
    for (int b = 0; b < 2; b++) for (int h = 0; h < 2; h++) {
        for (int s = 0; s < 6; s++) {
            rs = 17u + (uint32_t)s; size_t n = gen_rtty(RT, baud[b], shift[h], false, true); add_noise(n, steps[s]);
            struct rttyrx_cfg c = { (float)baud[b], (float)shift[h], 915, false, true };
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n); r[s] = score(RT);
        }
        printf("RTTY %5.2f/%3.0f     %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f  (%.0f ns a sample)\n", baud[b], shift[h], r[0], r[1], r[2], r[3], r[4], r[5], ns_per_sample);
        CHECK(r[0] > 0.99 && r[1] > 0.95, "RTTY %g/%g at +10, +5", baud[b], shift[h]);
    }
    {
        struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        rs = 21; size_t n = gen_rtty(RT, 45.45, 170, false, true); add_noise(n, 10);
        rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
        printf("RTTY: \"%s\"\n", got);
        CHECK(strstr(got, "W1AW 599 001 K") != NULL, "RTTY figures and letters");
        /* reversed on the air: read right only with reverse set */
        n = gen_rtty(RT, 45.45, 170, true, true); add_noise(n, 10);
        rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n); CHECK(score(RT) < 0.5, "RTTY reversed, normal: \"%s\"", got);
        c.reverse = true; rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n); CHECK(score(RT) > 0.99, "RTTY reversed, reverse: \"%s\"", got);
        /* unshift on space: a sender that sends no LTRS after a space of figures */
        static const char FG[] = "12 34 ";
        n = gen_rtty(FG, 45.45, 170, false, false); add_noise(n, 10);
        c.reverse = false; c.usos = false; rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
        CHECK(strstr(got, "12 34") != NULL, "RTTY usos off: \"%s\"", got);
        c.usos = true; rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
        CHECK(strstr(got, "12 ER") != NULL, "RTTY usos on: \"%s\"", got);
        /* a selective fade: mark 15 dB under space */
        rs = 23; n = gen_rtty(RT, 45.45, 170, false, true);
        { struct rttyrx x; struct rttyrx_cfg cm = { 45.45f, 170, 915, false, true }; (void)x; (void)cm; }
        {   /* the mark tone's share: filter by making the generator's mark weaker, sample by sample from the bit pattern */
            static float tmp[NMAX]; memcpy(tmp, sig, n * sizeof sig[0]);
            /* the mark is the lower tone: a one-pole pair at 915 and 1085 Hz can't split it cheaply, so rebuild instead */
            double ph = 0, acc = 0; size_t m = 0; (void)tmp;
            for (; m < 6000; m++) { sig[m] = (float)(0.178 * sin(ph)); ph += 6.283185307 * 915 / FS; }
            acc = (double)m;
            const char *p = RT; bool figs = false;
            unsigned codes[64]; size_t nc = 0; codes[nc++] = 0x1F;
            for (; *p; p++) {
                const char *l = strchr(TL, *p), *f = strchr(TF, *p);
                if (*p == ' ') { codes[nc++] = 4; figs = false; continue; }
                if (l && figs) { codes[nc++] = 0x1F; figs = false; }
                if (!l && f && !figs) { codes[nc++] = 0x1B; figs = true; }
                codes[nc++] = (unsigned)(l && !figs ? l - TL : f - TF);
            }
            codes[nc++] = 0x1F; codes[nc++] = 0x1F;
            for (size_t k = 0; k < nc; k++) {
                unsigned bits[8] = { 0, codes[k] & 1, codes[k] >> 1 & 1, codes[k] >> 2 & 1, codes[k] >> 3 & 1, codes[k] >> 4 & 1, 1, 1 };
                for (unsigned b = 0; b < 8; b++) {
                    acc += (b == 7 ? 0.5 : 1.0) * FS / 45.45;
                    for (; (double)m < acc; m++) { sig[m] = (float)((bits[b] ? 0.178 : 1.0) * sin(ph)); ph += 6.283185307 * (bits[b] ? 915 : 1085) / FS; }
                }
            }
            n = m;
        }
        add_noise(n, 3);
        c.usos = true; rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
        printf("RTTY, mark 15 dB down: \"%s\"\n", got);
        CHECK(score(RT) > 0.9, "RTTY selective fade %.2f", score(RT));
        rs = 29; memset(sig, 0, 240000 * sizeof sig[0]); add_noise(240000, 0);
        rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, 240000);
        printf("RTTY, 20 s of noise: %zu characters\n", ngot);
        CHECK(ngot <= 10, "RTTY noise %zu", ngot);
        /* weak: the bits summed whole, and one bad start bit not losing the characters after it (0.73 and 0.24 before) */
        double w[2] = { 0, 0 };
        for (uint32_t k = 0; k < 16; k++) {
            rs = 300u + k; size_t n = gen_rtty(RT, 45.45, 170, false, true); memset(sig + n, 0, 12000 * sizeof sig[0]); n += 12000; add_noise(n, k & 1 ? -9 : -7);
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n); w[k & 1] += score(RT) / 8;
        }
        printf("RTTY at -7 and -9 dB, means of 8: %.2f %.2f\n", w[0], w[1]);
        CHECK(w[0] > 0.85 && w[1] > 0.7, "RTTY weak %.2f %.2f", w[0], w[1]);
    }

    ends(D_RTTY, "RTTY", "CQ TEST DE VE1XYZ PSE K", "VEXYZ", -4, 0.5);

    /* PSK31 */
    static const char PS[] = "cq cq de ve1xyz pse k";
    for (int s = 0; s < 6; s++) {
        rs = 31u + (uint32_t)s; size_t n = gen_psk(PS, 1000, 0.3); add_noise(n, steps[s] - 5);
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); r[s] = score(PS);
    }
    ends(D_PSK, "PSK31", "cq test de ve1xyz pse k", "ve1xy", -4, 1.0);
    printf("PSK31 (5 dB lower)  %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f  (%.0f ns a sample)\n", r[0], r[1], r[2], r[3], r[4], r[5], ns_per_sample);
    CHECK(r[0] > 0.99 && r[1] > 0.99 && r[2] > 0.95, "PSK31 at +5, 0, -5 dB");
    /* AFC: 30 Hz off either way; the symbol timing: a start at each of the 8 phases of the 250 Hz grid */
    const double off[10] = { 30, -30, 0, 0, 0, 0, 0, 0, 0, 0 }, st[10] = { 0.3, 0.3, 0.3, 0.304, 0.308, 0.312, 0.316, 0.320, 0.324, 0.328 };
    for (int k = 0; k < 10; k++) {
        rs = 41; size_t n = gen_psk(PS, 1000 + off[k], st[k]); add_noise(n, 0);
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n);
        printf("PSK31 %+3.0f Hz, start %.4f s: \"%s\" AFC %.1f Hz\n", off[k], st[k], got, pskrx_freq(&dec.psk));
        CHECK(score(PS) > 0.95, "PSK31 off %g start %g", off[k], st[k]);
        CHECK(fabs(pskrx_freq(&dec.psk) - 1000 - off[k]) < 3, "PSK31 AFC");
    }
    {
        rs = 43; memset(sig, 0, 240000 * sizeof sig[0]); add_noise(240000, 0);
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, 240000);
        printf("PSK31, 20 s of noise: %zu characters\n", ngot);
        CHECK(ngot <= 10, "PSK31 noise %zu", ngot);
        /* weak, on the frequency and 45 Hz off it: the AFC finds the signal and does not follow the noise */
        static const char PL[] = "the radio here is running fine today with ten watts into a long wire up thirty feet";
        double w[2] = { 0, 0 };
        for (uint32_t k = 0; k < 8; k++) {
            rs = 400u + k; size_t n = gen_psk(PL, k & 1 ? 1045 : 1000, 0.3); memset(sig + n, 0, 24000 * sizeof sig[0]); n += 24000; add_noise(n, -11);
            pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); w[k & 1] += score(PL) / 4;
        }
        printf("PSK31 at -11 dB, on frequency and 45 Hz off, means of 4: %.2f %.2f\n", w[0], w[1]);
        CHECK(w[0] > 0.75 && w[1] > 0.7, "PSK31 weak %.2f %.2f", w[0], w[1]);
        /* 2 s of silence first (samples of exactly 0): the levels must not stay at nothing */
        rs = 77; size_t n = gen_psk(PL, 1000, 2.3); add_noise(n, 5); memset(sig, 0, 24000 * sizeof sig[0]);
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); CHECK(score(PL) > 0.95, "PSK31 after silence: \"%s\"", got);
        static const char RL[] = "CQ CQ DE VE1XYZ VE1XYZ K";
        n = gen_rtty(RL, 45.45, 170, false, true); memmove(sig + 24000, sig, n * sizeof sig[0]); n += 24000; add_noise(n, 5); memset(sig, 0, 24000 * sizeof sig[0]);
        struct rttyrx_cfg rc = { 45.45f, 170, 915, false, true };
        rttyrx_init(&dec.rt, &rc, cb, NULL); run(D_RTTY, n); CHECK(score(RL) > 0.95, "RTTY after silence: \"%s\"", got);
        int prefix = 0;
        for (unsigned i = 0; i < 128; i++) {
            const uint16_t c = pskrx_varicode[i];
            if (pskrx_varichar(c) != (char)i || !(c & 1) || (c & (c >> 1)) == 0 ? 0 : 0) prefix++;
            for (uint16_t v = c; v > 1; v >>= 1) if (!(v & 1) && !(v & 2)) prefix++;   /* no "00" inside a code */
            if (pskrx_varichar(c) != (char)i) prefix++;
        }
        CHECK(prefix == 0 && pskrx_varicode[' '] == 1 && pskrx_varicode['e'] == 3, "varicode");
    }
    /* ---- part 2 ---- */
    /* PSK63 and PSK125 at the same SNR steps, 3 and 6 dB above PSK31's (twice and four times the bandwidth), and 30 Hz off */
    static const char PS2[] = "cq cq de ve1xyz pse k";   /* PSK31's text */
    /* PSK31's mean at the third step over the same 5 runs, for the knee */
    double m31 = 0.0;
    for (int k = 0; k < 5; k++) {
        rs = 53u + 100u * (uint32_t)k; size_t n = gen_psk(PS2, 1000, 0.3); add_noise(n, steps[2] - 5);
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); m31 += score(PS2) / 5;
    }
    printf("PSK31 at -5 dB, mean of 5: %.2f\n", m31);
    for (int b = 0; b < 2; b++) {
        psk_baud = b ? 125.0 : 62.5;
        for (int s = 0; s < 6; s++) {
            /* the third step is on the knee: its share is the mean of 5 runs (20 runs each gave PSK31, 63 and 125 the same means, 0.35, 0.34, 0.35, 5 dB lower) */
            r[s] = 0.0;
            for (int k = 0; k < (s == 2 ? 5 : 1); k++) {
                rs = 51u + (uint32_t)s + 100u * (uint32_t)k; size_t n = gen_psk(PS2, 1000, 0.3); add_noise(n, steps[s] - 5 + 3 * (b + 1));
                pskrx_init(&dec.psk, 1000, cb, NULL); pskrx_set_baud(&dec.psk, (float)psk_baud); run(D_PSK, n); r[s] += score(PS2) / (s == 2 ? 5 : 1);
            }
        }
        printf("PSK%-3s (%+d dB) %5.2f %5.2f %5.2f %5.2f %5.2f %5.2f  (%.0f ns a sample)\n", b ? "125" : "63", 3 * (b + 1) - 5,
               r[0], r[1], r[2], r[3], r[4], r[5], ns_per_sample);
        CHECK(r[0] > 0.99 && r[1] > 0.99 && r[2] > 0.8 && r[2] > m31 - 0.1, "PSK%s at the first three steps, the third against PSK31's %.2f", b ? "125" : "63", m31);
        rs = 61; size_t n = gen_psk(PS2, 1030, 0.3); add_noise(n, 3 * (b + 1));   /* PSK31's 0 dB, the bandwidth taken into account */
        pskrx_init(&dec.psk, 1000, cb, NULL); pskrx_set_baud(&dec.psk, (float)psk_baud); run(D_PSK, n);
        CHECK(score(PS2) > 0.95 && fabs(pskrx_freq(&dec.psk) - 1030) < 3 * psk_baud / 31.25,   /* PSK31's 3 Hz, scaled */ "PSK%s 30 Hz off: \"%s\" AFC %.1f", b ? "125" : "63", got, pskrx_freq(&dec.psk));
        /* read at PSK31's rate, nothing right */
        pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n);
        CHECK(score(PS2) < 0.3, "PSK%s read as PSK31: \"%s\"", b ? "125" : "63", got);
    }
    psk_baud = 31.25;
    /* PSK TX's table: all 256 against UHSDR's (the fork's psk.c), parsed from its source */
    {
        FILE *f = fopen(OLD_PSK, "r");
        if (!f) printf("varicode against UHSDR's: skipped, %s isn't there\n", OLD_PSK);
        else {
            char line[256]; int seen = 0, bad = 0;
            while (fgets(line, sizeof line, f)) {
                const char *p = strstr(line, "0b"), *q = strstr(line, "/*");
                if (!p || !q || q < p) continue;
                unsigned v = 0; for (p += 2; *p == '0' || *p == '1'; p++) v = v << 1 | (unsigned)(*p - '0');
                const long i = strtol(q + 2, NULL, 10);
                if (i < 0 || i > 255) continue;
                seen++;
                if (pskrx_varicode[i] != v) { bad++; printf("  varicode %ld: ours 0x%x, UHSDR's 0x%x\n", i, pskrx_varicode[i], v); }
            }
            fclose(f);
            for (unsigned i = 128; i < 256; i++) if (pskrx_varichar(pskrx_varicode[i]) != (char)i) bad++;
            printf("varicode against UHSDR's: %d codes, %d differ\n", seen, bad);
            CHECK(seen == 256 && bad == 0, "varicode: all 256 as UHSDR's");
        }
    }
    /* the first letters of an over after 32 idle bits, the noise between two overs, a weak answer after a strong station */
    for (int b = 0; b < 4; b++) {
        static const double bd[4] = { 31.25, 62.5, 125, 0 }; static const char *const nm[4] = { "PSK31", "PSK63", "PSK125", "RTTY" };
        const int kind = b == 3 ? D_RTTY : D_PSK; const double up = b < 3 ? 3 * b : 0; double r[3]; psk_baud = b < 3 ? bd[b] : 31.25; psk_idle = 32;
        for (int k = 0; k < (b == 3 ? 1 : 3); k++) {
            two(kind, 1000 + 7.5 * k, 10 + up, 10 + up, 2.5, 20, r);
            printf("%s, %g Hz off, two overs 2.5 s apart: lost %.2f and %.2f, nobody's %.2f\n", nm[b], 7.5 * k, r[0], r[1], r[2]);
            CHECK(r[0] <= 0.1 && r[1] <= 0.1, "%s: letters lost, %.2f and %.2f", nm[b], r[0], r[1]); CHECK(r[2] <= 1.5, "%s: %.2f characters of noise", nm[b], r[2]);
        }
        two(kind, 1000, 10 + up, 10 + up, 1, 20, r); printf("%s, 1 s apart: lost %.2f and %.2f, nobody's %.2f\n", nm[b], r[0], r[1], r[2]);
        CHECK(r[2] <= 1.5, "%s, 1 s apart: %.2f characters of noise", nm[b], r[2]);
        for (int g = 0; g < 3; g++) {
            two(kind, 1000, 20 + up, up, 1 + g, 20, r); printf("%s, 20 dB weaker %d s later: lost %.2f and %.2f, nobody's %.2f\n", nm[b], 1 + g, r[0], r[1], r[2]);
            CHECK(r[0] <= 0.2 && r[1] <= 0.5, "%s, the weak answer: lost %.2f and %.2f", nm[b], r[0], r[1]);
            CHECK(r[2] <= 1.5, "%s, the weak answer: %.2f characters that are nobody's", nm[b], r[2]);
        }
    }
    /* many overs of 8 words: none comes twice, or after a later one */
    for (int b = 0; b < 5; b++) {
        static const double bd[5] = { 31.25, 31.25, 31.25, 62.5, 125 }, of[5] = { 0, 2, 4, 4, 4 }; static const char T[] = "tley cota opth ulau rnoe ypoi sfnc wnrw"; int bad = 0, apart = 0; double lost = 0;
        psk_baud = bd[b]; psk_idle = 32;
        for (uint32_t k = 0; k < 60; k++) {
            rs = 3000u + 61u * k; const size_t p = (size_t)((5 + urand()) * FS), m = gen_psk(T, 1000 + of[b], 0), n = p + m + 36000;
            memmove(sig + p, sig, m * sizeof sig[0]); memset(sig, 0, p * sizeof sig[0]); memset(sig + p + m, 0, 36000 * sizeof sig[0]); add_noise(n, 10 + 3 * (b > 2) * (b - 2));
            pskrx_init(&dec.psk, 1000, cb, NULL); pskrx_set_baud(&dec.psk, (float)psk_baud);
            const size_t c = p + (size_t)(100 / psk_baud * FS); ngot = 0; got[0] = 0; pskrx_feed(&dec.psk, sig, c); apart += !dec.psk.held;   /* a second of text at PSK31 */
            pskrx_feed(&dec.psk, sig + c, n - c); bad += again(T); lost += (1 - score(T)) * (double)strlen(T) / 60;
        }
        printf("PSK at %g baud, %g Hz off, 60 overs: %d words twice or out of order, %.2f letters lost an over; the search has not agreed yet in %d\n", bd[b], of[b], bad, lost, apart);
        CHECK(apart <= 6, "the search does not agree with the decoder's timing in %d of 60", apart);
        CHECK(bad == 0 && lost <= 0.1, "%d words twice or out of order, %.2f letters lost", bad, lost);
    }
    psk_baud = 31.25; psk_idle = 48;
    /* a stronger station beside the one being read, or a carrier: the first is read to its end */
    psk_baud = 31.25; psk_idle = 32;
    static const char NA[] = "tley cota opth ulau rnoe ypoi sfnc wnrw", NB[] = "BXGZ KQJV DMXQ ZKGB JVDQ XMBK GQZJ VKDX QBMJ";
    for (int c = 0; c < 5; c++) {
        static const double away[5] = { 40, 60, 80, 100, 50 }; double lost = 0;
        for (uint32_t k = 0; k < 16; k++) { rs = 5000u + 71u * k; const double f = 1000 + 10 * urand() - 5; pair(NA, f, c < 4 ? NB : NULL, f + (k & 1 ? away[c] : -away[c]), 3.1623, -3 - 2 * urand(), 10); lost += (1 - score(NA)) * (double)strlen(NA) / 16; }
        printf("PSK31, a %s 10 dB stronger %g Hz away: %.2f of the first one's 39 letters lost\n", c < 4 ? "station" : "carrier", away[c], lost);
        CHECK(lost <= 3, "a stronger neighbour %g Hz away: %.2f letters lost", away[c], lost);
    }
    /* a weaker one beside the station on the dial, a station picked up in its pause or a carrier that was there first, is left for it */
    for (int c = 0; c < 2; c++) {
        static const char SECOND[] = "dqme bxke hwgz jvak", LONG[] = "BXGZ KQJV DMXQ ZKGB JVDQ XMBK GQZJ VKDX QBMJ ZXKV BJGQ DKXM VZQB KJDG XQMV ZBKJ GDXQ MVKB JZQX DGBK VMJQ"; double lost = 0; int none = 0;
        for (uint32_t k = 0; k < 24; k++) {
            rs = 5500u + 71u * k; const double f = 1000 + 6 * urand() - 3, far = c ? 40 : 45; beside(NA, c ? NULL : SECOND, 4, f, c ? NULL : LONG, f + (k & 1 ? far : -far), 0.31623, 10);
            /* in the letters of both overs, for the second alone can be made up of the first one's */
            char both[64]; snprintf(both, sizeof both, "%s %s", NA, SECOND); const double x = c ? (1 - score(NA)) * (double)strlen(NA) : (1 - score(both)) * (double)strlen(both); lost += x / 24; none += x > (c ? 30 : 12);
        }
        printf("PSK31, %s 10 dB weaker %d Hz away: %.2f letters lost, an over gone in %d runs of 24\n", c ? "a carrier" : "a station picked up in a pause of 4 s,", c ? 40 : 45, lost, none);
        CHECK(lost <= (c ? 4 : 8) && none <= (c ? 0 : 6), "a weaker one beside it: %.2f letters lost, an over gone in %d of 24", lost, none);
    }
    /* outside the 50 Hz, where the 250 samples a second fold it back: not read */
    for (int c = 0; c < 4; c++) {
        static const double away[4] = { 200, 220, 280, 300 }; double heard = 0;
        for (uint32_t k = 0; k < 8; k++) { rs = 5100u + 71u * k; pair(NA, 1000 + (k & 1 ? away[c] : -away[c]), "", 1000, 0, 0, 20); heard += score(NA) * (double)strlen(NA) / 8; }
        printf("PSK31 at +20 dB, %g Hz off: %.2f of its 39 letters printed\n", away[c], heard);
        CHECK(heard <= (c == 3 ? 8 : 4), "a station %g Hz off: %.2f letters printed", away[c], heard);
    }
    /* two short overs up to 20 Hz apart, the second within 1.5 s */
    {
        double lost = 0;
        for (uint32_t k = 0; k < 200; k++) { rs = 5200u + 71u * k; const double f = 1000 + 20 * urand() - 10; const char *const a = k & 1 ? "tley cota" : "opth", *const b = k & 2 ? "ulau rnoe" : "ypoi sfnc wnrw"; char both[32]; snprintf(both, sizeof both, "%s %s", a, b); pair(a, f, b, f + 40 * urand() - 20, 1, 0.1 + 1.4 * urand(), 10); lost += (1 - score(both)) * (double)strlen(both) / 200; }
        printf("PSK31, two short overs near each other: %.2f letters lost\n", lost);
        CHECK(lost <= 2.05, "two short overs near each other: %.2f letters lost", lost);
    }
    /* a short over whose last second falls by 40 dB keeps its last letter */
    {
        double read = 0; psk_idle = 32;
        for (uint32_t k = 0; k < 40; k++) {
            rs = 7300u + 71u * k; const size_t p = 24000 + (size_t)(1000 * urand()), m = gen_psk("ve1xy", 1000, 0) - 48u * 384u, n = p + m + 60000;
            for (size_t i = 0; i < (size_t)FS; i++) sig[m - (size_t)FS + i] *= (float)pow(10.0, -2.0 * (double)i / FS);
            memmove(sig + p, sig, m * sizeof sig[0]); memset(sig, 0, p * sizeof sig[0]); memset(sig + p + m, 0, 60000 * sizeof sig[0]); add_noise(n, 30);
            pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); read += score("ve1xy") / 40;
        }
        printf("PSK31, a short over that fades at its end, +30 dB: %.3f read\n", read);
        CHECK(read >= 0.95, "PSK31, a short over that fades: %.3f read", read);
    }
    /* and one that falls 40 dB in its last second with no carrier after it, so that its last letter is the weakest: 8 of 60 whole
     * before its size was followed down from the first letters on */
    {
        static const char *const T[6] = { "k", "tu 73", "de w1aw", "pse k", "qsl?", "ve3xyz" }; int whole = 0;
        for (uint32_t k = 0; k < 60; k++) {
            rs = 154750u + 7919u * k; for (int j = 0; j < 9; j++) urand();
            size_t n = gen_psk(T[k % 6u], 992 + 16 * urand(), 1.5 + urand()) - 48u * 384u;
            for (size_t j = 0; j < 12000; j++) sig[n - 12000 + j] *= (float)pow(10, -2.0 * (double)j / 12000);
            memset(sig + n, 0, 36000 * sizeof sig[0]); n += 36000; add_noise(n, 20);
            pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n); whole += strstr(got, T[k % 6u]) != NULL;
        }
        printf("PSK31, a short over whose last letter fades, +20 dB: %d of 60 whole\n", whole);
        CHECK(whole >= 22, "PSK31, a short over whose last letter fades: %d of 60", whole);
    }
    /* a station heard for a moment that has ended is marked as read to its end, though the search seldom agreed with it */
    {
        int back = 0, ended = 0; psk_idle = 24;
        for (uint32_t k = 0; k < 60; k++) {
            rs = 5400u + 71u * k; const size_t p = 72000 + (size_t)(12000 * urand()), m = gen_psk("opth", 1000, 0) - 46u * 384u, n = p + m + 36000; memmove(sig + p, sig, m * sizeof sig[0]); memset(sig, 0, p * sizeof sig[0]); memset(sig + p + m, 0, 36000 * sizeof sig[0]); add_noise(n, 10);
            pskrx_init(&dec.psk, 1000, cb, NULL); bool was = false;
            for (size_t i = 0; i < n; i += 8) { pskrx_feed(&dec.psk, sig + i, 8); if (was && !dec.psk.live) { ended++; back += (int32_t)(dec.psk.rd - dec.psk.old) > (int32_t)(PSKRX_SPS * 73u); } was = dec.psk.live && dec.psk.over; }
        }
        psk_idle = 32; printf("PSK31, a moment of a station: could be read again from before its end %d times in %d\n", back, ended);
        CHECK(ended >= 50 && back <= 8, "a short over could be read again %d times in %d", back, ended);
    }
    /* dips: what waits is printed in its place, there is room for all of it, and a flush leaves none of it */
    for (int kind = D_RTTY; kind <= D_PSK; kind++) for (int f = 0; f < 2; f++) {
        static const char RL[] = "THE TEN TEAS SEEN AT TEA TIME ARE TEN SEATS TO EASE THE TEAM INTO THE TENT AT SEA", PL[] = "the ten teas seen at tea time are ten seats to ease the team into the tent at sea"; unsigned most, kept[2];
        const double l = dips(kind, kind == D_RTTY ? RL : PL, kind == D_RTTY ? f ? 10 : 2 : -7, kind == D_RTTY && f ? 20 : 6, 1.6, 40, f, &most, kept);
        printf("%s, dips%s: %.2f letters lost, %u waited at the most, %u at a flush, %u after it\n", kind == D_RTTY ? "RTTY" : "PSK31", f ? ", flushes" : "", l, most, kept[0], kept[1]);
        CHECK(most < (kind == D_RTTY ? RTTYRX_WAIT : PSKRX_WAIT), "no room for all that wait: %u", most); CHECK(!f || (kept[0] > 0 && kept[1] == 0), "%u of %u still wait after a flush", kept[1], kept[0]);
    }
    {   /* a clear letter does not come out before those that wait: 3.20 lost, 3.43 when it does */
        unsigned most, kept[2]; const double l = dips(D_RTTY, "ANTENNA IS UP TWENTY METRES AND WE HAVE SNOW HERE THIS MORNING MY RIG RUNS FORTY WATTS", 10, 18, 1, 40, false, &most, kept);
        printf("RTTY, dips of 18 dB: %.2f letters lost\n", l); CHECK(l < 3.3, "%.2f letters lost in the dips", l);
    }
    /* a flush in the middle of a text: nothing comes a second time. A steady square wave as large as any sample taken: 5 s later it reads */
    for (int kind = D_RTTY; kind <= D_PSK; kind++) {
        static const char RL[] = "CQ TEST DE VE1XYZ PSE K", PL[] = "cq test de ve1xyz pse k"; const char *t = kind == D_RTTY ? RL : PL; size_t twice = 0;
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        for (uint32_t k = 0; k < 8; k++) {
            rs = 950u + k; size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) : gen_psk(t, 1000, 0.3); n = n * 3 / 5 + 400 * k; memset(sig + n, 0, 72000 * sizeof sig[0]); add_noise(n + 72000, 10);
            if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
            run(kind, n); if (kind == D_RTTY) rttyrx_flush(&dec.rt); else pskrx_flush(&dec.psk);
            memmove(sig, sig + n, 72000 * sizeof sig[0]); run(kind, 72000); twice += ngot;
        }
        printf("%s: %zu characters after 8 flushes\n", kind == D_RTTY ? "RTTY" : "PSK31", twice); CHECK(twice <= 10, "%zu characters after the flush", twice);
        size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) : gen_psk(t, 1000, 0.3); memmove(sig + 72000, sig, n * sizeof sig[0]); memset(sig, 0, 72000 * sizeof sig[0]); n += 72000; memset(sig + n, 0, 12000 * sizeof sig[0]); n += 12000; add_noise(n, 5);
        for (size_t i = 0; i < 12000; i++) sig[i] = (i / 6) & 1 ? 9.9e6f : -9.9e6f;
        for (size_t i = 0; i < 6000; i++) sig[i] = (i / 6) & 1 ? 9.9e5f : -9.9e5f;
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        run(kind, n); CHECK(score(t) > (kind == D_RTTY ? 0.6 : 0.9), "after a square wave: \"%s\"", got);
    }
    /* what is read in a fade waits, and is printed when the signal comes back */
    {
        static const char PL[] = "the radio here is running fine today with ten watts into a long wire up about thirty feet and the band seems open to the west name is sam weather cold with rain";
        static const char RL[] = "THE RADIO HERE IS RUNNING FINE TODAY WITH TEN WATTS INTO A LONG WIRE UP ABOUT THIRTY FEET AND THE BAND SEEMS OPEN TO THE WEST NAME IS SAM WEATHER COLD WITH RAIN";
        const double p = fading(D_PSK, PL, -2, 12), q = fading(D_RTTY, RL, 0, 12);
        printf("deep fading: PSK31 at -2 dB %.3f, RTTY at 0 dB %.3f\n", p, q);
        CHECK(p > FADE_PSK, "PSK31 in deep fading %.3f", p);
        CHECK(q > FADE_RTTY, "RTTY in deep fading %.3f", q);
    }
    /* a sample that is no sound, or a second far over any level, never stops a decoder for good: 5 s later it reads */
    for (int kind = D_RTTY; kind <= D_PSK; kind++) for (int bad = 0; bad < 5; bad++) {
        static const char RL[] = "CQ TEST DE VE1XYZ PSE K", PL[] = "cq test de ve1xyz pse k";
        rs = 91; size_t n = kind == D_RTTY ? gen_rtty(RL, 45.45, 170, false, true) : gen_psk(PL, 1000, 0.3);
        memmove(sig + 72000, sig, n * sizeof sig[0]); memset(sig, 0, 72000 * sizeof sig[0]); n += 72000;
        memset(sig + n, 0, 12000 * sizeof sig[0]); n += 12000; add_noise(n, 5);
        if (bad == 4) for (size_t i = 0; i < 12000; i++) sig[i] *= 1e10f;
        else sig[6000] = bad == 0 ? NAN : bad == 1 ? INFINITY : bad == 2 ? 1e19f : -3e38f;
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        run(kind, n); const double w = score(kind == D_RTTY ? RL : PL);
        CHECK(w > (bad == 4 ? 0.85 : 0.95), "%s after bad sample %d: %.2f \"%s\"", kind == D_RTTY ? "RTTY" : "PSK31", bad, w, got);
    }
    /* a transmission starts as the text ends: what still waits is printed then, and once only */
    for (int kind = D_RTTY; kind <= D_PSK; kind++) {
        static const char RL[] = "CQ TEST DE VE1XYZ PSE K", PL[] = "cq test de ve1xyz pse k";
        const char *t = kind == D_RTTY ? RL : PL; rs = 95;
        size_t n = kind == D_RTTY ? gen_rtty(t, 45.45, 170, false, true) - (size_t)(21 * FS / 45.45) : gen_psk(t, 1000, 0.3) - (size_t)(PSK_TAIL * FS / 31.25); add_noise(n, 10);
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        if (kind == D_RTTY) rttyrx_init(&dec.rt, &c, cb, NULL); else pskrx_init(&dec.psk, 1000, cb, NULL);
        run(kind, n); const size_t before = ngot;
        for (int k = 0; k < 2; k++) { if (kind == D_RTTY) rttyrx_flush(&dec.rt); else pskrx_flush(&dec.psk); }
        printf("before TX: %zu characters waited, \"%s\"\n", ngot - before, got);
        CHECK(ngot > before && strstr(got, t + strlen(t) - 5) && strlen(strstr(got, t + strlen(t) - 5)) == 5, "%s before TX: \"%s\"", kind == D_RTTY ? "RTTY" : "PSK31", got);
    }
    /* noise that opens RTTY's squelch for a moment: a character is printed only when it is open still */
    {
        const struct rttyrx_cfg c = { 45.45f, 170, 915, false, true };
        static const uint32_t seed[3] = { 107, 112, 133 };        /* noise that does so in its first second */
        for (int k = 0; k < 3; k++) {
            rs = seed[k]; memset(sig, 0, 60000 * sizeof sig[0]); add_noise(60000, 0);
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, 60000);
            CHECK(ngot == 0, "RTTY, noise that opens the squelch: %zu", ngot);
        }
    }
    /* a PSK31 station being read is kept when one as strong comes up 45 Hz away */
    {
        static const char P1[] = "the radio here is running fine today with ten watts into a long wire", P2[] = "weather cold rain wind north and the antenna is a dipole up thirty feet";
        static float one[400000]; rs = 97;
        const size_t n = gen_psk(P1, 1000, 0.3); memcpy(one, sig, n * sizeof one[0]);
        const size_t m = gen_psk(P2, 1045, 0.3), h = n / 3;
        memmove(sig + h, sig, (n - h < m ? n - h : m) * sizeof sig[0]); memset(sig, 0, h * sizeof sig[0]);
        for (size_t i = 0; i < n; i++) sig[i] = 1.2f * sig[i] + one[i];
        add_noise(n, 10); pskrx_init(&dec.psk, 1000, cb, NULL); run(D_PSK, n);
        printf("PSK31, a second station 45 Hz up: %.2f, held at %.1f Hz\n", score(P1), pskrx_freq(&dec.psk));
        CHECK(score(P1) > 0.95 && fabs(pskrx_freq(&dec.psk) - 1000) < 3, "PSK31 left its station: \"%s\" %.1f Hz", got, pskrx_freq(&dec.psk));
        /* 2 Hz off is the slow loop's alone (the search leaves it): it settles, with no swing past the signal */
        double far = 0, last = 0; const size_t k = gen_psk(P1, 1002, 0.3); add_noise(k, 20);
        pskrx_init(&dec.psk, 1000, cb, NULL);
        for (size_t i = 0; i + 6000 < k; i += 6000) { pskrx_feed(&dec.psk, sig + i, 6000); const double e = pskrx_freq(&dec.psk) - 1002; if (e > far) far = e; last = e; }
        printf("PSK31 2 Hz off: at most %.2f Hz past it, %.2f at the end\n", far, last);
        CHECK(far < FAR_MOST && fabs(last) < 0.3, "PSK31 slow loop: %.2f past, %.2f at the end", far, last);
    }
    /* CW: the old decoder's settings */
    {
        /* block: a signal 200 Hz off the pitch, read at block 8 (wide, as the old Goertzel's 1500 Hz), not at 128 */
        double rb[2];
        for (int k = 0; k < 2; k++) {
            rs = 71; size_t n = gen_cw(PAR, 20, 20, 900); add_noise(n, 10);
            cwrx_init(&dec.cw, 700, 25, cb, NULL); cwrx_settings(&dec.cw, k ? 128 : 8, true, CWRX_SPIKE_OFF); run(D_CW, n); rb[k] = score(PAR);
        }
        printf("CW 200 Hz off: block 8 %.2f, block 128 %.2f\n", rb[0], rb[1]);
        CHECK(rb[0] > 0.9 && rb[1] < 0.5, "CW block");
        /* noise cancel: 6 ms drop-outs every 40 ms, lost with it on, splitting the marks with it off */
        double rn[2];
        for (int k = 0; k < 2; k++) {
            rs = 72; size_t n = gen_cw(PAR, 20, 20, 700);
            for (size_t i = 0; i < n; i++) if (i % 480u < 72u) sig[i] = 0.0f;
            add_noise(n, 10);
            cwrx_init(&dec.cw, 700, 25, cb, NULL); cwrx_settings(&dec.cw, 8, k == 0, CWRX_SPIKE_OFF); run(D_CW, n); rn[k] = score(PAR);
        }
        printf("CW drop-outs: noise cut on %.2f, off %.2f\n", rn[0], rn[1]);
        CHECK(rn[0] > 0.9 && rn[1] < 0.5, "CW noise cut");
        /* spike: marks and gaps up to 8 blocks lost: at block 88 (59 ms) a 25 WPM dit (48 ms) goes, at block 32 (21 ms) it stays */
        double rp[3];
        for (int k = 0; k < 3; k++) {
            rs = 73; size_t n = gen_cw(PAR, 25, 25, 700); add_noise(n, 10);
            cwrx_init(&dec.cw, 700, 25, cb, NULL); cwrx_settings(&dec.cw, k == 2 ? 32 : 88, true, k ? CWRX_SPIKE_SPIKE : CWRX_SPIKE_OFF);
            run(D_CW, n); rp[k] = score(PAR);
        }
        printf("CW spike cut: off %.2f, block 88 %.2f, block 32 %.2f\n", rp[0], rp[1], rp[2]);
        CHECK(rp[0] > 0.9 && rp[1] < 0.5 && rp[2] > 0.9, "CW spike");
        /* short: at 12 WPM, a 20 ms pulse in each gap of 120 ms or more, lost only with short cancel (under a third of a 100 ms dit) */
        double rs2[2];
        for (int k = 0; k < 2; k++) {
            rs = 74; size_t n = gen_cw(PAR, 12, 12, 700), z = 0;
            for (size_t i = 0; i < n; i++) {
                if (sig[i] == 0.0f) { z++; continue; }
                if (z >= 1440u) for (size_t j = 0; j < 240u; j++) sig[i - z / 2 + j] = (float)sin(6.283185307 * 700.0 * (double)j / FS);
                z = 0;
            }
            add_noise(n, 10);
            cwrx_init(&dec.cw, 700, 12, cb, NULL); cwrx_settings(&dec.cw, 88, true, k ? CWRX_SPIKE_SHORT : CWRX_SPIKE_OFF); run(D_CW, n); rs2[k] = score(PAR);
            if (getenv("TEXTRX_V")) printf("  short %d: \"%s\"\n", k, got);
        }
        printf("CW pulses in the gaps: short cut off %.2f, on %.2f\n", rs2[0], rs2[1]);
        CHECK(rs2[1] > 0.9 && rs2[1] > rs2[0], "CW short");
        /* the LED and the carrier snap read the key state: down in a tone, up after it */
        double ph = 0; rs = 75; size_t n = cw_tone(0, 1.0, false, 700, &ph); n = cw_tone(n, 0.5, true, 700, &ph);
        const size_t n1 = n; n = cw_tone(n, 0.5, false, 700, &ph); add_noise(n, 10);
        cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n1 - 1200); const bool down = dec.cw.mark;
        cwrx_feed(&dec.cw, sig + n1 - 1200, n - n1 + 1200);
        CHECK(down && !dec.cw.mark, "CW key state for the LED and snap");
        /* key: speed: all dahs at 10 WPM from a 25 WPM start: no dit beside a dah, so only the slow update finds the speed */
        static const char DAH[] = "MOM TOM MOO TOT OTTO MOTT MOM TOM";
        rs = 76; n = gen_cw(DAH, 10, 10, 700); add_noise(n, 10);
        cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n);
        printf("CW all dahs, 10 WPM: %.2f, %u WPM\n", score(DAH), cwrx_wpm(&dec.cw));
        CHECK(score(DAH) > 0.8 && cwrx_wpm(&dec.cw) >= 8 && cwrx_wpm(&dec.cw) <= 12, "CW speed from dahs alone: \"%s\"", got);
        /* key: qrn: the floor follows the noise down: loud while it starts, 20 dB quieter after 0.3 s, then the signal at +5 dB */
        rs = 77; n = gen_cw(PAR, 20, 20, 700);
        memmove(sig + 24000, sig, n * sizeof sig[0]); memset(sig, 0, 24000 * sizeof sig[0]); n += 24000;
        add_noise(n, 5);
        for (size_t i = 0; i < 3600; i++) sig[i] += (float)(10.0 * sqrt(1.2 / pow(10.0, 0.5)) * gauss());
        cwrx_init(&dec.cw, 700, 25, cb, NULL); run(D_CW, n);
        printf("CW after loud noise: %.2f\n", score(PAR));
        CHECK(score(PAR) > 0.95, "CW floor follows the noise down: \"%s\"", got);
    }
    /* RTTY: the polarity follows the sideband; a station sending reversed is read wrong in both */
    {
        static const char RS[] = "CQ CQ DE VE1XYZ VE1XYZ K";
        for (int lsb = 0; lsb < 2; lsb++) for (int inv = 0; inv < 2; inv++) {
            /* mark the higher RF tone: the higher audio tone in USB */
            const bool audio_mark_high = (lsb == 0) != (inv == 1);
            rs = 81u + (uint32_t)(2 * lsb + inv); size_t n = gen_rtty(RS, 45.45, 170, audio_mark_high, true); add_noise(n, 10);
            struct rttyrx_cfg c = { 45.45f, 170, 915, rttyrx_sideband_reverse(lsb), true };
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
            printf("RTTY %s, %s: %.2f\n", lsb ? "LSB" : "USB", inv ? "sent reversed" : "sent right", score(RS));
            CHECK(inv ? score(RS) < 0.5 : score(RS) > 0.99, "RTTY %s %d", lsb ? "LSB" : "USB", inv);
        }
        /* the send (round 4): mark goes out as the higher RF tone on both sides (USB dial + audio, LSB dial - audio),
         * so the higher audio tone on USB, the lower on LSB; this radio's receive on the same side reads it */
        for (int lsb = 0; lsb < 2; lsb++) {
            CHECK(rttytx_high(true, lsb) == !lsb && rttytx_high(false, lsb) == (lsb != 0), "RTTY send %s: mark the higher RF tone", lsb ? "LSB" : "USB");
            rs = 91u + (uint32_t)lsb; size_t n = gen_rtty(RS, 45.45, 170, rttytx_high(true, lsb), true); add_noise(n, 10);
            struct rttyrx_cfg c = { 45.45f, 170, 915, rttyrx_sideband_reverse(lsb), true };
            rttyrx_init(&dec.rt, &c, cb, NULL); run(D_RTTY, n);
            printf("RTTY sent and read on %s: %.2f\n", lsb ? "LSB" : "USB", score(RS));
            CHECK(score(RS) > 0.99, "RTTY sent and read on %s", lsb ? "LSB" : "USB");
        }
    }
    printf("%s: %d failed\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
