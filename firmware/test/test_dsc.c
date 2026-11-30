/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/dsc: every value's word and every one-bit error in
 * it; each call type (distress, all ships, individual, group, area) through
 * the modem on MF/HF (12 kHz) and VHF (48 kHz); one copy of every character
 * lost; a bad ECC refused; a minute of noise giving no call; white noise down
 * to the point of failure. "--table" prints calls right against SNR.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rng = 0x2545F4914F6CDD1Dull;
static uint32_t rnd32(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 32); }
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    return u * sqrtf(-2.0f * logf(s) / s);
}

#define MAXS (48000 * 60)
static float buf[MAXS];

static int put(uint8_t *c, const char *dig, int n)
{
    for (int i = 0; i < n; i++) c[i] = (uint8_t)((dig[2 * i] - '0') * 10 + dig[2 * i + 1] - '0');
    return n;
}

/* the call's characters, ECC and the closing end-of-sequence included; *ecc_at gets its place */
static int build(const struct dsc_call *k, uint8_t *c, int *ecc_at)
{
    int n = 0;
    c[n++] = k->fmt; c[n++] = k->fmt;
    if (k->fmt == DSC_DISTRESS) {
        n += put(c + n, k->from, 5); c[n++] = k->nature;
        n += put(c + n, k->pos, 5); n += put(c + n, k->utc, 2); c[n++] = k->subseq;
    } else {
        if (k->fmt != DSC_ALL_SHIPS) n += put(c + n, k->to, 5);
        c[n++] = k->category; n += put(c + n, k->from, 5); c[n++] = k->tc1; c[n++] = k->tc2;
    }
    for (int i = 0; i < k->ninfo; i++) c[n++] = k->info[i];
    c[n++] = k->eos;
    uint8_t e = c[0];
    for (int i = 2; i < n; i++) e ^= c[i];
    *ecc_at = n;
    c[n++] = e; c[n++] = k->eos; c[n++] = k->eos;
    return n;
}

/* lose: 1 = DX of even and RX of odd characters broken; badecc: the ECC changed */
static size_t gen(const struct dsc_call *k, bool vhf, int lose, int badecc, float snr)
{
    uint8_t c[64]; int ea, n = build(k, c, &ea);
    c[ea] ^= (uint8_t)badecc;
    float fs = vhf ? 48000.0f : 12000.0f, spb = fs / (vhf ? 1200.0f : 100.0f);
    float fy = vhf ? 1300.0f : 1615.0f, fb = vhf ? 2100.0f : 1785.0f;   /* Y = 1 the lower, B = 0 (M.493 1.4) */
    static uint8_t bits[4096]; int nb = 0;
    for (int i = 0; i < (vhf ? 20 : 200); i++) bits[nb++] = !(i & 1);   /* the dot pattern */
    for (int s = 0; s < 17 + 2 * n; s++) {
        int v;
        if (!(s & 1)) { int kk = (s - 12) / 2; v = s <= 10 ? 125 : kk < n ? c[kk] : 127; }
        else if (s <= 15) v = 111 - (s - 1) / 2;
        else v = c[(s - 17) / 2];
        uint16_t w = dsc_word((uint8_t)v);
        int kk = (s & 1) ? (s - 17) / 2 : (s - 12) / 2;
        if (lose == 1 && s >= 12 && (kk & 1) == (s & 1)) w ^= 0x200;
        if (lose == 2 && s == 17) w ^= 0x200;                         /* format specifier: only its first DX, */
        if (lose == 2 && (s == 14 || s == 19)) w = dsc_word(0);       /* the second one read as 00 */
        if (lose == 3 && ((s & 1) ? s >= 3 && s <= 15 : s >= 6 && s <= 10)) w ^= 0x200;   /* phasing: DX DX RX DX only */
        for (int b = 9; b >= 0; b--) bits[nb++] = w >> b & 1;
    }
    size_t m = 0, lead = (size_t)(0.3f * fs) + rnd32() % 97;
    while (m < lead) buf[m++] = 0.0f;
    float ph = 0.0f, t = 0.0f;
    for (int i = 0; i < nb; i++)
        for (t += spb; t >= 1.0f; t -= 1.0f) {
            buf[m++] = sinf(ph);
            ph += 6.2831853f * (bits[i] ? fy : fb) / fs;
            if (ph > 6.2831853f) ph -= 6.2831853f;
        }
    for (int i = 0; i < (int)(0.3f * fs); i++) buf[m++] = 0.0f;
    if (snr < 90.0f) {
        float sigma = sqrtf(0.5f / powf(10.0f, snr / 10.0f) * (fs * 0.5f) / 3000.0f);
        for (size_t i = 0; i < m; i++) buf[i] += sigma * gauss();
    }
    return m;
}

struct got { int n; struct dsc_call c; };
static void cb(void *u, const struct dsc_call *c) { struct got *g = u; if (!g->n++) g->c = *c; }

static struct dsc_rx rx;
static struct got run(bool vhf, size_t m)
{
    struct dsc_cfg cfg; struct got g = { 0 };
    if (vhf) dsc_cfg_vhf(&cfg, 48000.0f); else dsc_cfg_hf(&cfg, 12000.0f);
    if (!dsc_init(&rx, &cfg, cb, &g)) { fails++; printf("FAIL init\n"); return g; }
    dsc_feed(&rx, buf, m);
    return g;
}

static bool same(const struct dsc_call *a, const struct dsc_call *b)
{
    return a->fmt == b->fmt && a->category == b->category && a->tc1 == b->tc1 && a->tc2 == b->tc2
        && a->eos == b->eos && a->nature == b->nature && a->subseq == b->subseq
        && strcmp(a->to, b->to) == 0 && strcmp(a->from, b->from) == 0 && strcmp(a->pos, b->pos) == 0
        && strcmp(a->utc, b->utc) == 0 && a->ninfo == b->ninfo && memcmp(a->info, b->info, a->ninfo) == 0;
}

static struct dsc_call calls[5];
static void make_calls(void)
{
    struct dsc_call *k = calls;
    memset(calls, 0, sizeof calls);
    k->fmt = DSC_DISTRESS; k->category = DSC_CAT_DISTRESS; strcpy(k->from, "3160123450"); k->nature = 100;
    strcpy(k->pos, "1443906335"); strcpy(k->utc, "1215"); k->subseq = 109; k->eos = DSC_EOS; k++;
    k->fmt = DSC_ALL_SHIPS; k->category = DSC_CAT_SAFETY; strcpy(k->from, "0031600010"); k->tc1 = 100; k->tc2 = 126;
    k->info[0] = 90; k->info[1] = 0; k->info[2] = 16; k->ninfo = 3; k->eos = DSC_EOS; k++;
    k->fmt = DSC_INDIVIDUAL; k->category = DSC_CAT_ROUTINE; strcpy(k->to, "3161112220"); strcpy(k->from, "3169998880");
    k->tc1 = 100; k->tc2 = 126; k->info[0] = 90; k->info[1] = 0; k->info[2] = 72; k->ninfo = 3; k->eos = DSC_EOS_RQ; k++;
    k->fmt = DSC_GROUP; k->category = DSC_CAT_URGENCY; strcpy(k->to, "0316555000"); strcpy(k->from, "3169998880");
    k->tc1 = 109; k->tc2 = 126; k->info[0] = 0; k->info[1] = 41; k->info[2] = 25; k->ninfo = 3; k->eos = DSC_EOS; k++;
    k->fmt = DSC_AREA; k->category = DSC_CAT_SAFETY; strcpy(k->to, "1440630510"); strcpy(k->from, "0031600010");
    k->tc1 = 109; k->tc2 = 126; k->ninfo = 0; k->eos = DSC_EOS;
}

int main(int argc, char **argv)
{
    int table = argc > 1 && strcmp(argv[1], "--table") == 0;
    int bad = 0;
    for (int v = 0; v < 128; v++) {
        uint16_t w = dsc_word((uint8_t)v);
        bad += dsc_value(w) != v;
        for (int b = 0; b < 10; b++) bad += dsc_value(w ^ (uint16_t)(1u << b)) != -1;
    }
    CHECK(bad == 0, "%d words wrong or one-bit errors missed", bad);
    /* M.493 Table A1-1, by hand: Y = 1, the first element sent in bit 9 */
    static const struct { int v; const char *by; } tab[] = {
        { 6, "BYYBBBBYBY" }, { 16, "BBBBYBBYYB" }, { 28, "BBYYYBBYBB" }, { 59, "YYBYYYBBYB" },
        { 71, "YYYBBBYBYY" }, { 102, "BYYBBYYBYY" }, { 114, "BYBBYYYBYY" }, { 116, "BBYBYYYBYY" },
        { 123, "YYBYYYYBBY" }, { 125, "YBYYYYYBBY" },
    };
    for (size_t i = 0; i < sizeof tab / sizeof tab[0]; i++) {
        uint16_t w = 0;
        for (int b = 0; b < 10; b++) w = (uint16_t)(w << 1 | (tab[i].by[b] == 'Y'));
        CHECK(dsc_word((uint8_t)tab[i].v) == w && dsc_value(w) == tab[i].v, "symbol %d against Table A1-1", tab[i].v);
    }
    make_calls();
    static const char *name[5] = { "distress", "all ships", "individual", "group", "area" };
    for (int vhf = 0; vhf < 2; vhf++)
        for (int i = 0; i < 5; i++) {
            calls[i].vhf = vhf;
            struct got g = run(vhf, gen(&calls[i], vhf, 0, 0, 99.0f));
            CHECK(g.n == 1 && same(&g.c, &calls[i]), "%s %s: %d calls, refused %u lost %u", vhf ? "VHF" : "HF", name[i], g.n, rx.refused, rx.lost);
        }
    char line[160];
    calls[0].vhf = false;
    dsc_call_text(&calls[0], line, sizeof line);
    CHECK(strcmp(line, "DSC DISTRESS from 316012345 nature 100 at 4439N 06335W 1215 UTC, then 109") == 0, "text [%s]", line);
    dsc_call_text(&calls[2], line, sizeof line);
    CHECK(strcmp(line, "DSC VHF INDIVIDUAL routine from 316999888 to 316111222 tc 100 126 info 900072 eos 117") == 0, "text [%s]", line);
    for (int i = 0; i < 5; i++) calls[i].vhf = false;
    struct got g = run(false, gen(&calls[2], false, 1, 0, 99.0f));
    CHECK(g.n == 1 && same(&g.c, &calls[2]), "one copy lost: %d", g.n);
    g = run(false, gen(&calls[2], false, 0, 1, 99.0f));
    CHECK(g.n == 0 && rx.refused == 1, "bad ECC: %d calls, %u refused", g.n, rx.refused);
    g = run(false, gen(&calls[0], false, 0, DSC_DISTRESS, 99.0f));     /* ECC over both format specifiers */
    CHECK(g.n == 0 && rx.refused == 1, "ECC with the format twice: %d calls", g.n);
    g = run(false, gen(&calls[0], false, 0, DSC_EOS, 99.0f));          /* ECC without the EOS */
    CHECK(g.n == 0 && rx.refused == 1, "ECC without the EOS: %d calls", g.n);
    g = run(false, gen(&calls[0], false, 2, 0, 99.0f));
    CHECK(g.n == 0, "distress with its format specifier seen once: %d calls", g.n);
    g = run(false, gen(&calls[2], false, 2, 0, 99.0f));
    CHECK(g.n == 1 && same(&g.c, &calls[2]), "individual with its format specifier seen once: %d", g.n);
    for (int vhf = 0; vhf < 2; vhf++) {
        g = run(vhf, gen(&calls[0], vhf, 3, 0, 99.0f));
        CHECK(g.n == 1 && same(&g.c, &calls[0]), "%s phasing from two DX and one RX: %d", vhf ? "VHF" : "HF", g.n);
    }
    static const char *quad[4] = { "4439N 06335E", "4439N 06335W", "4439S 06335E", "4439S 06335W" };
    for (int q = 0; q < 4; q++) {
        struct dsc_call k = calls[0];
        k.pos[0] = (char)('0' + q);
        g = run(q & 1, gen(&k, q & 1, 0, 0, 99.0f));
        dsc_call_text(&g.c, line, sizeof line);
        CHECK(g.n == 1 && same(&g.c, &k) && strstr(line, quad[q]), "quadrant %d: %d [%s]", q, g.n, line);
    }
    {
        struct dsc_call k = calls[0];
        strcpy(k.pos, "9999999999"); strcpy(k.utc, "8888");
        dsc_call_text(&k, line, sizeof line);
        CHECK(strcmp(line, "DSC DISTRESS from 316012345 nature 100 position unknown time unknown, then 109") == 0, "unknown [%s]", line);
    }
    for (size_t i = 0; i < 12000 * 60; i++) buf[i] = 0.3f * gauss();
    g = run(false, 12000 * 60);
    CHECK(g.n == 0, "a minute of noise gave %d calls", g.n);

    static const float snr[] = { 6, 0, -3, -6, -9, -12 };
    int n = table ? 100 : 5;
    for (int vhf = 0; vhf < 2; vhf++) {
        printf("dsc %s: calls right against SNR in 3 kHz (audio), %d calls a cell, the five types in turn\n", vhf ? "VHF 1200 baud" : "MF/HF 100 baud", n);
        for (size_t s = 0; s < sizeof snr / sizeof snr[0]; s++) {
            int right = 0;
            for (int i = 0; i < n; i++) {
                struct dsc_call *k = &calls[i % 5];
                k->vhf = vhf;
                g = run(vhf, gen(k, vhf, 0, 0, snr[s] + (vhf ? 12.0f : 0.0f)));
                right += g.n == 1 && same(&g.c, k);
            }
            printf("  %+5.0f dB  %3d/%d\n", snr[s] + (vhf ? 12.0f : 0.0f), right, n);
            if (!vhf && snr[s] == 0) CHECK(right == n, "HF 0 dB: %d/%d", right, n);
        }
    }
    printf("dsc: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
