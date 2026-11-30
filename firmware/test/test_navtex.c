/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/navtex: the code table; a clean message framed and
 * parsed; one copy of every character lost (DX of even ones, RX of odd ones)
 * and the text still whole; a message with no NNNN closed by the time-out;
 * a minute of noise giving no message; white noise down to the point of
 * failure. "--table" prints characters right against SNR (make decoders-table).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "navtex.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 32); }
static float unif(void) { return (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static float gauss(void)
{
    float u, v, s;
    do { u = 2.0f * unif() - 1.0f; v = 2.0f * unif() - 1.0f; s = u * u + v * v; } while (s >= 1.0f || s == 0.0f);
    return u * sqrtf(-2.0f * logf(s) / s);
}

#define FS 12000.0f
#define MAXS (12000 * 60)
static float buf[MAXS];
static uint8_t slots[8192];

/* the message as transmitted: phasing, the text with DX and RX copies, phasing */
static size_t gen(const char *text, int pre, int post, int lose, float sigma)
{
    static uint8_t w[2048];
    int n = 0; bool figs = false;
    for (const char *p = text; *p; p++) n += navtex_text_words(*p, &figs, w + n);
    int nch = pre + n + post, ns = 0;
    for (int s = 0; s < 2 * nch + 5; s++) {
        int dx = !(s & 1), k = dx ? s / 2 : (s - 5) / 2;
        uint8_t v;
        if (k < pre || k >= pre + n) v = navtex_code[dx ? NTX_RQ : NTX_ALPHA];   /* M.476 3.2.1.2 */
        else {
            v = w[k - pre];
            if (lose && ((k & 1) == !dx)) v ^= 1;           /* even: DX lost, odd: RX lost */
        }
        slots[ns++] = v;
    }
    size_t m = 0, lead = 3000 + rnd32() % 120;
    while (m < lead) buf[m++] = 0.0f;
    float ph = 0.0f, spb = FS / 100.0f, t = 0.0f;
    for (int s = 0; s < ns; s++)
        for (int b = 6; b >= 0; b--) {
            float f = (slots[s] >> b & 1) ? 1085.0f : 915.0f;   /* B high (M.476 Table 1) */
            for (t += spb; t >= 1.0f && m < MAXS - 9000; t -= 1.0f) {
                buf[m++] = sinf(ph);
                ph += 6.2831853f * f / FS;
                if (ph > 6.2831853f) ph -= 6.2831853f;
            }
        }
    for (int i = 0; i < 6000; i++) buf[m++] = 0.0f;
    if (sigma > 0.0f) for (size_t i = 0; i < m; i++) buf[i] += sigma * gauss();
    return m;
}

struct got { char all[4096], text[4096]; int na, nt, starts, ends, inmsg; struct navtex_msg first, last; };
static void cb(void *u, enum navtex_ev ev, char c, const struct navtex_msg *m)
{
    struct got *g = u;
    if (ev == NAVTEX_CHAR) {
        if (g->na < 4095) g->all[g->na++] = c;
        if (g->inmsg && g->nt < 4095) g->text[g->nt++] = c;
    } else if (ev == NAVTEX_MSG_START) { if (!g->starts++) g->first = *m; g->inmsg = 1; }
    else { g->ends++; g->last = *m; g->inmsg = 0; if (m->complete && g->nt >= 4) g->nt -= 4; }
    g->all[g->na] = 0; g->text[g->nt] = 0;
}

static void run(struct got *g, size_t m)
{
    struct navtex_cfg c; struct navtex_rx r;
    navtex_cfg_default(&c, FS);
    memset(g, 0, sizeof *g);
    if (!navtex_init(&r, &c, cb, g)) { fails++; printf("FAIL init\n"); return; }
    navtex_feed(&r, buf, m);
}

static const char body[] = "\r\nNAVAREA IV 123/26 GALE WARNING. WIND W 35 KT, SEA 4.5 M (PMR-171 TEST)\r\n";

/* characters right, of the body, at an SNR in 3 kHz (signal power 0.5) */
static float cell(float snr, int n, int *complete)
{
    float sigma = sqrtf(0.5f / powf(10.0f, snr / 10.0f) * (FS * 0.5f) / 3000.0f);
    int right = 0, total = 0;
    *complete = 0;
    static char msg[512];
    snprintf(msg, sizeof msg, "ZCZC FA01%sNNNN\r\n", body);
    for (int i = 0; i < n; i++) {
        struct got g;
        run(&g, gen(msg, 30, 10, 0, sigma));
        size_t bl = strlen(body);
        int best = 0;                   /* the whole output, at its best alignment */
        for (int off = 0; off + 4 < g.na; off++) {
            int r = 0;
            for (size_t k = 0; k < bl && off + (int)k < g.na; k++) r += g.all[off + k] == body[k];
            if (r > best) best = r;
        }
        right += best;
        total += (int)bl;
        *complete += g.ends && g.last.complete && g.nt == (int)bl;
    }
    return (float)right / (float)total;
}

int main(int argc, char **argv)
{
    int table = argc > 1 && strcmp(argv[1], "--table") == 0;
    for (int i = 0; i < NTX_NSYM; i++) {
        CHECK(__builtin_popcount(navtex_code[i]) == 4, "word %d weight", i);
        for (int j = 0; j < i; j++) CHECK(navtex_code[i] != navtex_code[j], "words %d %d same", i, j);
    }
    /* M.476 Tables 1 and 2 by hand, in symbol order: the first element sent first */
    static const char *by[NTX_NSYM] = {
        "BBBYYYB", "YBYYBBB", "BYBBBYY", "BBYYBYB", "YBBYBYB", "BBYBBYY", "BYBYBBY", "BYYBYBB", "BYBBYYB",
        "BBBYBYY", "YBBBBYY", "BYBYYBB", "BYYBBBY", "BYYBBYB", "BYYYBBB", "BYBBYBY", "YBBBYBY", "BYBYBYB",
        "BBYBYYB", "YYBYBBB", "YBBBYYB", "YYBBBBY", "BBBYYBY", "YBYBBBY", "BBYBYBY", "BBYYYBB",
        "YYYBBBB", "YYBBYBB", "YBYBBYB", "YBBYBBY", "YYBBBYB", "YBYBYBB", "BBBBYYY", "BBYYBBY", "YBBYYBB",
    };
    for (int i = 0; i < NTX_NSYM; i++) {
        uint8_t w = 0;
        for (int b = 0; b < 7; b++) w = (uint8_t)(w << 1 | (by[i][b] == 'B'));
        CHECK(navtex_code[i] == w, "symbol %d against M.476", i);
    }
    {
        bool f = false; uint8_t o[2];
        CHECK(navtex_text_words('3', &f, o) == 2 && o[0] == navtex_code[NTX_FIGS] && o[1] == navtex_code[4], "figures 3");
        f = false;
        CHECK(navtex_text_words('$', &f, o) == 0 && navtex_text_words('#', &f, o) == 0, "D and H have no figure");
    }
    char msg[512];
    snprintf(msg, sizeof msg, "ZCZC FA01%sNNNN\r\n", body);
    struct got g;
    run(&g, gen(msg, 30, 10, 0, 0.0f));
    CHECK(g.starts == 1 && g.first.station == 'F' && g.first.subject == 'A' && g.first.number == 1, "header %d %c%c%d", g.starts, g.first.station, g.first.subject, g.first.number);
    CHECK(g.ends == 1 && g.last.complete && g.last.errors == 0 && strcmp(g.text, body) == 0, "clean: %d %d [%s]", g.ends, g.last.errors, g.text);
    CHECK(g.last.chars == strlen(body), "chars %u", g.last.chars);

    run(&g, gen(msg, 30, 10, 1, 0.0f));
    CHECK(g.ends == 1 && g.last.complete && strcmp(g.text, body) == 0, "one copy lost: [%s]", g.text);

    snprintf(msg, sizeof msg, "ZCZC MB99%s", body);
    run(&g, gen(msg, 30, 0, 0, 0.0f));
    size_t m = gen(msg, 30, 180, 0, 0.0f);          /* phasing on for 25 s, no NNNN */
    run(&g, m);
    CHECK(g.starts == 1 && g.first.station == 'M' && g.first.number == 99, "header 2");
    CHECK(g.ends == 1 && !g.last.complete && g.last.chars == strlen(body), "time-out: %d %d %u", g.ends, g.last.complete, g.last.chars);

    for (size_t i = 0; i < MAXS; i++) buf[i] = 0.3f * gauss();
    run(&g, MAXS);
    CHECK(g.starts == 0, "a minute of noise gave %d messages", g.starts);

    static const float snr[] = { 6, 0, -3, -6, -9, -12, -15 };
    int n = table ? 40 : 3;
    printf("navtex: characters right against SNR in 3 kHz, %d messages of %zu characters a cell\n", n, strlen(body));
    for (size_t i = 0; i < sizeof snr / sizeof snr[0]; i++) {
        int comp;
        float r = cell(snr[i], n, &comp);
        printf("  %+5.0f dB  %5.1f %%  whole %d/%d\n", snr[i], 100.0f * r, comp, n);
        if (snr[i] == 0) CHECK(r > 0.99f, "0 dB: %.3f", r);
        if (snr[i] == -15) CHECK(r < 0.9f, "-15 dB still %.3f: the point of failure is lower", r);
    }
    printf("navtex: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
