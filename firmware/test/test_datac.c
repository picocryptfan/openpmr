/* SPDX-License-Identifier: GPL-3.0-or-later
 * datac against codec2's own tools: each mode's burst bit for bit against
 * freedv_data_raw_tx on the same payload, its own loopback received clean
 * (and by freedv_data_raw_rx), a burst cut short refused, the API's refusals,
 * and every byte given back on close. C2_BIN: the tools; TMP_DIR: scratch. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "datac.h"
#include "datac_heap.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static void payload_for(int m, uint8_t *p, size_t n)
{
    uint32_t x = 0x9e3779b9u * (uint32_t)(m + 1);
    for (size_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; p[i] = (uint8_t)(x >> 24); }
}

static int16_t *read_s16(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long b = ftell(f);
    fseek(f, 0, SEEK_SET);
    int16_t *s = malloc((size_t)b + 2);
    *n = s ? fread(s, 2, (size_t)b / 2, f) : 0;
    fclose(f);
    return s;
}

static int write_file(const char *path, const void *p, size_t bytes)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(p, 1, bytes, f);
    fclose(f);
    return w == bytes ? 0 : -1;
}

/* the receiver over s[0..n) then pad zeros: frames with a good and a bad CRC,
 * and whether every good one carried want */
static void rx_run(struct datac *d, const int16_t *s, size_t n, size_t pad, const uint8_t *want,
                   int *good, int *bad, int *match, float *snr)
{
    size_t max = datac_rx_max(d), pos = 0;
    int16_t *blk = malloc(max * sizeof *blk);
    *good = *bad = 0;
    *match = 1;
    while (blk && pos < n + pad) {
        size_t k = datac_rx_want(d);
        for (size_t i = 0; i < k; i++) blk[i] = pos + i < n ? s[pos + i] : 0;
        pos += k;
        struct datac_frame f;
        int r = datac_receive(d, blk, k, &f);
        if (r < 0) { *match = 0; break; }
        if (r == 0) continue;
        if (!f.crc_ok) { (*bad)++; CHECK(f.payload == NULL && f.len == 0, "a bad frame carries bytes"); continue; }
        (*good)++;
        *snr = f.snr_db;
        if (f.len != datac_payload_bytes(d) || memcmp(f.payload, want, f.len)) *match = 0;
    }
    free(blk);
}

static void one_mode(enum datac_mode m)
{
    const char *nm = datac_name(m);
    size_t base = datac_heap.cur;
    datac_heap_mark();
    struct datac *d = datac_open(m);
    CHECK(d != NULL, "%s: open", nm);
    if (!d) return;
    size_t open_peak = datac_heap.peak - base;
    size_t pb = datac_payload_bytes(d), bs = datac_burst_samples(d);
    uint8_t *pay = malloc(pb);
    int16_t *burst = malloc(bs * sizeof *burst);
    payload_for((int)m, pay, pb);

    /* send, bit for bit against freedv_data_raw_tx */
    long ns = datac_send(d, pay, pb, burst, bs);
    CHECK(ns == (long)bs, "%s: send wrote %ld of %zu", nm, ns, bs);
    char in[512], out[512], cmd[1600];
    snprintf(in, sizeof in, "%s/%s.bin", TMP_DIR, nm);
    snprintf(out, sizeof out, "%s/%s.tx.s16", TMP_DIR, nm);
    CHECK(write_file(in, pay, pb) == 0, "%s: write payload", nm);
    snprintf(cmd, sizeof cmd, "%s/freedv_data_raw_tx %s %s %s 2>/dev/null", C2_BIN, nm, in, out);
    CHECK(system(cmd) == 0, "%s: freedv_data_raw_tx", nm);
    size_t nt = 0;
    int16_t *ref = read_s16(out, &nt);
    size_t lead = nt > bs ? (nt - bs) / 2 : 0;
    int same = ref && nt == bs + 2 * lead && !memcmp(ref + lead, burst, bs * sizeof *burst);
    for (size_t i = 0; same && i < lead; i++) same = ref[i] == 0 && ref[lead + bs + i] == 0;
    CHECK(same, "%s: burst differs from freedv_data_raw_tx (%zu samples vs %zu)", nm, bs, nt);
    free(ref);

    /* own loopback, silence each side; and freedv_data_raw_rx on the same samples */
    size_t sil = 8000, tot = 2 * sil + bs; /* the tool needs silence after a burst to finish it */
    int16_t *air = calloc(tot, sizeof *air);
    memcpy(air + sil, burst, bs * sizeof *burst);
    struct datac *r = datac_open(m);
    int good = 0, bad = 0, match = 0;
    float snr = -99;
    rx_run(r, air, tot, 4 * datac_rx_max(r), pay, &good, &bad, &match, &snr);
    CHECK(good == 1 && bad == 0 && match, "%s: loopback good %d bad %d match %d", nm, good, bad, match);
    CHECK(snr > 5.0f, "%s: loopback SNR %.1f dB", nm, (double)snr);
    snprintf(out, sizeof out, "%s/%s.air.s16", TMP_DIR, nm);
    CHECK(write_file(out, air, tot * sizeof *air) == 0, "%s: write samples", nm);
    snprintf(cmd, sizeof cmd, "%s/freedv_data_raw_rx %s %s %s.rx 2>/dev/null", C2_BIN, nm, out, out);
    CHECK(system(cmd) == 0, "%s: freedv_data_raw_rx", nm);
    snprintf(in, sizeof in, "%s/%s.air.s16.rx", TMP_DIR, nm);
    FILE *fr = fopen(in, "rb");
    uint8_t got[600] = { 0 };
    size_t gn = fr ? fread(got, 1, sizeof got, fr) : 0;
    if (fr) fclose(fr);
    CHECK(gn >= pb && !memcmp(got, pay, pb), "%s: freedv_data_raw_rx gave %zu bytes", nm, gn);
    datac_close(r);

    /* a burst cut short, its first quarter kept: no frame delivered (cut at the
     * middle, DATAC13's rate-1/3 code still decodes it, CRC good) */
    r = datac_open(m);
    memset(air + sil + bs / 4, 0, (bs - bs / 4) * sizeof *air);
    rx_run(r, air, tot, 4 * datac_rx_max(r), pay, &good, &bad, &match, &snr);
    CHECK(good == 0, "%s: a burst cut short gave %d frames", nm, good);
    datac_close(r);

    /* refusals */
    CHECK(datac_send(d, pay, pb - 1, burst, bs) == -1, "%s: short payload taken", nm);
    CHECK(datac_send(d, pay, pb, burst, bs - 1) == -1, "%s: short buffer taken", nm);
    struct datac_frame f;
    size_t w = datac_rx_want(d);
    CHECK(datac_receive(d, burst, w + 1, &f) == -1, "%s: wrong block taken", nm);

    datac_close(d);
    free(air);
    free(burst);
    free(pay);
    CHECK(datac_heap.cur == base, "%s: %zu bytes held after close", nm, datac_heap.cur - base);
    printf("%-8s payload %3zu B, burst %5zu samples (%.2f s), heap at open %7zu B\n", nm, pb, bs,
           (double)bs / 8000.0, open_peak);
}

int main(void)
{
    char cmd[600];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", TMP_DIR);
    if (system(cmd) != 0) return 1;
    CHECK(datac_open(DATAC_MODES) == NULL, "an unknown mode opened");
    for (int m = 0; m < DATAC_MODES; m++) one_mode((enum datac_mode)m);
    printf("test_datac: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
