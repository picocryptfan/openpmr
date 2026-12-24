#include <stdlib.h>
/* decrx: the ring, the half-band stages, the records, and Feld Hell end to end at 24 kHz */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "decrx.h"
#include "pktrx.h"
#include "oproto.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct decrx_ring R;
static struct decrx D;
static char scr[512];
static size_t nscr;
static void text(void *u, char c) { (void)u; if (nscr < sizeof scr - 1) scr[nscr++] = c; }

static void test_ring(void)
{
    static float x[3000], y[8192];
    for (int i = 0; i < 3000; i++) x[i] = (float)i;
    decrx_ring_init(&R);
    CHECK(decrx_ring_push(&R, x, 3000) && decrx_ring_push(&R, x, 3000), "two blocks fit");
    CHECK(!decrx_ring_push(&R, x, 3000) && R.overruns == 1, "the third is dropped whole: %u", (unsigned)R.overruns);
    CHECK(decrx_ring_pop(&R, y, 4000) == 4000 && y[2999] == 2999.0f && y[3000] == 0.0f && y[3999] == 999.0f, "pop in order");
    CHECK(decrx_ring_push(&R, x, 3000), "room again after a pop, across the wrap");
    CHECK(decrx_ring_pop(&R, y, 8192) == 5000 && y[1999] == 2999.0f && y[2000] == 0.0f && y[4999] == 2999.0f, "the rest");
    CHECK(decrx_ring_pop(&R, y, 10) == 0, "empty");
}

static float tone_out(float hz, float fs, int stages)
{
    static float x[4800], a[2400], b[1200];
    struct decrx_half h[2] = { 0 };
    for (int i = 0; i < 4800; i++) x[i] = hz > 0.0f ? sinf(6.2831853f * hz * (float)i / fs) : 1.0f;
    size_t n = decrx_half_run(&h[0], x, 4800, a);
    const float *y = a;
    if (stages == 2) { n = decrx_half_run(&h[1], a, n, b); y = b; }
    double ms = 0.0, mean = 0.0;   /* the amplitude from the RMS over the second half: whole cycles of each tone here */
    for (size_t i = n / 2; i < n; i++) { ms += (double)y[i] * y[i]; mean += y[i]; }
    return hz > 0.0f ? (float)sqrt(2.0 * ms / (double)(n - n / 2)) : (float)(mean / (double)(n - n / 2));
}

static void test_half(void)
{
    float g = tone_out(0.0f, 24000.0f, 1);
    CHECK(fabsf(g - 1.0f) < 1e-3f, "DC gain %f", g);
    g = tone_out(1000.0f, 24000.0f, 1);
    CHECK(fabsf(g - 1.0f) < 0.01f, "1 kHz at 24 kHz passes: %f", g);
    g = tone_out(2000.0f, 48000.0f, 2);
    CHECK(fabsf(g - 1.0f) < 0.01f, "2 kHz at 48 kHz passes two stages: %f", g);
    g = tone_out(10500.0f, 24000.0f, 1);
    CHECK(g < 0.01f, "10.5 kHz (folds to 1.5 kHz) under -40 dB: %f", g);
    CHECK(decrx_rate_ok(DECRX_NAVTEX, 12000) == 1 && decrx_rate_ok(DECRX_HELL, 24000) == 2 && decrx_rate_ok(DECRX_DSC_HF, 48000) == 3
          && decrx_rate_ok(DECRX_DSC_VHF, 48000) == 1 && !decrx_rate_ok(DECRX_DSC_VHF, 12000) && !decrx_rate_ok(DECRX_NAVTEX, 16000)
          && !decrx_rate_ok(DECRX_OFF, 12000) && !decrx_rate_ok(DECRX_MODE_MAX + 1u, 12000), "rates");
}

static void test_records(void)
{
    CHECK(decrx_open(&D, DECRX_NAVTEX, 12000, text, NULL), "open NavTex");
    nscr = 0;
    struct navtex_msg m = { .station = 'K', .subject = 'A', .number = 42 };
    decrx_navtex_ev(&D, NAVTEX_MSG_START, 0, &m);
    for (const char *s = "GALE*\n"; *s; s++) decrx_navtex_ev(&D, NAVTEX_CHAR, *s, NULL);
    for (int i = 0; i < 70; i++) decrx_navtex_ev(&D, NAVTEX_CHAR, 'x', NULL);
    m.complete = true; m.chars = 76; m.errors = 1;
    decrx_navtex_ev(&D, NAVTEX_MSG_END, 0, &m);
    const struct decrx_rec *r;
    static const uint8_t lens[5] = { 3, 6, DECRX_TEXT_MAX, 6, 5 };
    for (int i = 0; i < 5; i++) {
        r = decrx_peek(&D);
        CHECK(r && r->len == lens[i] && r->decoder == DECRX_DEC_NAVTEX, "NavTex record %d: %u", i, r ? r->len : 0u);
        if (r) CHECK(oproto_decode_check(r->decoder, r->kind, r->b, r->len) == OPE_OK, "record %d checks", i);
        if (i == 0 && r) CHECK(r->kind == DECRX_K_MSG_START && r->b[0] == 'K' && r->b[2] == 42, "start");
        if (i == 1 && r) CHECK(r->kind == DECRX_K_TEXT && !memcmp(r->b, "GALE*\n", 6), "text");
        if (i == 4 && r) CHECK(r->kind == DECRX_K_MSG_END && r->b[0] == 1 && r->b[1] == 76 && r->b[3] == 1, "end");
        decrx_pop(&D);
    }
    CHECK(!decrx_peek(&D) && nscr == 76 && !memcmp(scr, "GALE*\n", 6), "screen: %u", (unsigned)nscr);
    for (int i = 0; i < 12; i++) decrx_navtex_ev(&D, NAVTEX_MSG_END, 0, &m);
    CHECK(D.qlost == 4, "a full queue drops and counts: %u", (unsigned)D.qlost);
    while (decrx_peek(&D)) decrx_pop(&D);

    CHECK(decrx_open(&D, DECRX_DSC_HF, 24000, text, NULL), "open DSC HF");
    nscr = 0;
    struct dsc_call c = { .fmt = DSC_DISTRESS, .category = DSC_CAT_DISTRESS, .eos = DSC_EOS, .nature = 100, .subseq = 109,
                          .from = "2320001230", .pos = "0512345678", .utc = "1234", .info = { 1, 2 }, .ninfo = 2 };
    decrx_dsc_call(&D, &c);
    r = decrx_peek(&D);
    CHECK(r && r->kind == DECRX_K_DSC_CALL && r->len == 1u + r->b[0] + DECRX_DSC_FIELDS + 2u
          && oproto_decode_check(r->decoder, r->kind, r->b, r->len) == OPE_OK, "DSC call record");
    if (r) CHECK(!memcmp(r->b + 1 + r->b[0] + 18, "2320001230", 10) && r->b[1 + r->b[0]] == DSC_DISTRESS, "DSC fields");
    CHECK(r && nscr == r->b[0] + 2u && scr[0] == '\n', "DSC line on the screen");
}

static void test_hell_e2e(void)
{
    static float a[24000 * 3];
    struct hell_tx tx;
    hell_tx_init(&tx, 24000.0f, 1000.0f, 1.0f, 1.0f);
    hell_tx_start(&tx, "HI HI");
    const size_t n = hell_tx_render(&tx, a, sizeof a / sizeof a[0]);
    CHECK(decrx_open(&D, DECRX_HELL, 24000, NULL, NULL), "open Hell at 24 kHz");
    decrx_ring_init(&R);
    float blk[256];
    uint32_t got, cols = 0, next = 0, recs = 0, lit = 0;
    for (size_t i = 0; i < n; i += 192) {
        const uint32_t k = (uint32_t)(n - i < 192 ? n - i : 192);
        decrx_ring_push(&R, a + i, k);
        while ((got = decrx_ring_pop(&R, blk, 256)) > 0) decrx_feed(&D, blk, got);
    }
    decrx_flush(&D);
    const struct decrx_rec *r;
    while ((r = decrx_peek(&D)) != NULL) {
        const uint32_t first = r->b[0] | (uint32_t)r->b[1] << 8 | (uint32_t)r->b[2] << 16 | (uint32_t)r->b[3] << 24;
        CHECK(oproto_decode_check(r->decoder, r->kind, r->b, r->len) == OPE_OK && (recs == 0 || first == next), "Hell record %u", recs);
        const uint32_t k = (r->len - 4u) / HELL_ROWS;
        for (uint32_t i = 4; i < r->len; i++) lit += r->b[i] > 128;
        next = first + k; cols += k; recs++;
        decrx_pop(&D);
    }
    CHECK(cols >= 5u * 7u && lit > 40u, "HI HI's columns: %u columns, %u lit, %u records", cols, lit, recs);
    printf("hell: %u columns, %u lit pixels, %u records\n", cols, lit, recs);
}

/* APRS: AFSK 1200 rendered at 48 kHz, de-emphasised as FM audio is, through the ring and the two half-band
 * stages the FM tap's glue uses; the frame comes back as a PACKET record and one screen line */
static char aprs_scr[256];
static size_t aprs_n;
static void aprs_text(void *u, char c) { (void)u; if (aprs_n + 1u < sizeof aprs_scr) aprs_scr[aprs_n++] = c; }
static void t_aprs(void)
{
    static struct decrx d;
    static struct decrx_ring ring;
    static struct ax25_frame f;
    static struct afsk_mod m;
    static uint8_t lv[(HDLC_TX_BITS(AX25_FRAME_MAX, 40, 4) + 7u) / 8u];
    static float blk[480], out[256];
    CHECK(decrx_rate_ok(DECRX_APRS, 48000) == 3 && decrx_rate_ok(DECRX_APRS, 12000) == 1 && !decrx_rate_ok(DECRX_APRS, 44100), "aprs rates");
    CHECK(decrx_open(&d, DECRX_APRS, 48000, aprs_text, NULL), "aprs open");
    const char *info = "!4903.50N/07201.75W-Test 001234";
    CHECK(ax25_ui(&f, "APZ171", "N0CALL-9", "WIDE1-1,WIDE2-1", (const uint8_t *)info, strlen(info)), "aprs ui");
    uint8_t fb[AX25_FRAME_MAX];
    const size_t n = ax25_encode(&f, fb, sizeof fb);
    const size_t nb = hdlc_tx_build(fb, n, 40, 4, lv, sizeof lv * 8u);
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, 48000.0f);
    afsk_mod_init(&m, &c, 0.5f);
    afsk_mod_twist(&m, 1.0f, 0.5f);
    decrx_ring_init(&ring);
    aprs_n = 0;
    for (int pass = 0; pass < 2; pass++) {
        afsk_mod_start(&m, lv, nb);
        size_t k;
        int quiet = 0;
        while ((k = afsk_mod_render(&m, blk, 480)) > 0 || quiet++ < 20) {
            if (!k) { memset(blk, 0, sizeof blk); k = 480; }
            CHECK(decrx_ring_push(&ring, blk, (uint32_t)k), "aprs ring room");
            uint32_t got;
            while ((got = decrx_ring_pop(&ring, out, 256u)) > 0) decrx_feed(&d, out, got);
        }
    }
    int frames = 0;
    for (const struct decrx_rec *r; (r = decrx_peek(&d)) != NULL; decrx_pop(&d)) {
        CHECK(r->decoder == DECRX_DEC_PACKET && r->kind == 0 && r->len == 2u + n && r->b[0] == 0 && r->b[1] == 0 && memcmp(r->b + 2, fb, n) == 0, "aprs record");
        struct oproto_msg mm = { .type = OP_PACKET }, back;
        mm.u.packet.len = (uint16_t)(r->len - 2u); mm.u.packet.frame = r->b + 2;
        uint8_t p[OPROTO_PAYLOAD_MAX];
        const int pl = oproto_msg_encode(&mm, p, sizeof p);
        CHECK(pl == (int)r->len && oproto_msg_decode(OP_PACKET, p, (size_t)pl, &back) == OPE_OK && back.u.packet.len == n, "aprs PACKET both ways");
        frames++;
    }
    CHECK(frames == 2, "aprs: %d frames of 2", frames);
    const char *want = "N0CALL-9>APZ171,WIDE1-1,WIDE2-1:!4903.50N/07201.75W-Test 001234\n";
    CHECK(aprs_n == 2u * strlen(want) && memcmp(aprs_scr, want, strlen(want)) == 0 && memcmp(aprs_scr + strlen(want), want, strlen(want)) == 0, "aprs screen: %.*s", (int)aprs_n, aprs_scr);
    /* cut to fit; unprintable bytes as dots */
    uint8_t longinfo[100];
    memset(longinfo, 'x', sizeof longinfo); longinfo[30] = 0x01;
    CHECK(ax25_ui(&f, "APZ171", "N0CALL", NULL, longinfo, sizeof longinfo), "aprs long ui");
    char line[DECRX_APRS_LINE + 1u];
    CHECK(decrx_aprs_line(&f, line, sizeof line) == DECRX_APRS_LINE && strlen(line) == DECRX_APRS_LINE && strncmp(line, "N0CALL>APZ171:xx", 16) == 0 && line[14 + 30] == '.', "aprs line cut: %s", line);
    /* PACKET's checks: port, flags, length */
    CHECK(oproto_packet_check(0, 0, OPROTO_PACKET_MIN) == OPE_OK && oproto_packet_check(0, 1, OPROTO_PACKET_MAX) == OPE_OK, "packet ok");
    CHECK(oproto_packet_check(1, 0, 20) == OPE_BAD_VALUE && oproto_packet_check(0, 2, 20) == OPE_BAD_VALUE, "packet port, flags");
    CHECK(oproto_packet_check(0, 0, 14) == OPE_BAD_LENGTH && oproto_packet_check(0, 0, 329) == OPE_BAD_LENGTH, "packet length");
}

/* SSTV through decrx: Robot 36 sent at 48 kHz, two half-band stages to 12 kHz, every row back */
static uint16_t sst_pic(uint16_t row, uint16_t x) { return sstv_565((uint8_t)(x * 255u / 319u), (uint8_t)(row * 255u / 239u), 128u); }
static void sst_src(void *user, uint16_t row, uint16_t *px, uint16_t w) { (void)user; for (uint16_t x = 0; x < w; x++) px[x] = sst_pic(row, x); }
static unsigned sst_rows;
static double sst_err;
static uint8_t sst_mode = 0xEE;
static void sst_row(void *user, uint8_t mode, uint16_t row, const uint16_t *px, uint16_t w)
{
    (void)user; sst_mode = mode; sst_rows++;
    for (uint16_t x = 0; x < w; x++) {
        uint8_t r, g, b, r2, g2, b2;
        sstv_888(px[x], &r, &g, &b); sstv_888(sst_pic(row, x), &r2, &g2, &b2);
        sst_err += abs(r - r2) + abs(g - g2) + abs(b - b2);
    }
}
static unsigned wfx_rows;
static void wfx_row(void *user, uint16_t row, const uint8_t *grey, uint16_t w) { (void)user; (void)row; (void)grey; (void)w; wfx_rows++; }
/* WeFax through decrx: its RAM from the caller, the rate brought to 12 kHz, the menu's lpm and widths; silence draws nothing */
static void test_wefax_open(void)
{
    static struct wefax_rx rx; static struct decrx d; static float z[4800];
    CHECK(!decrx_open(&d, DECRX_WEFAX, 48000u, NULL, NULL), "WeFax needs its RAM from the caller");
    CHECK(!decrx_open_wefax(&d, 48000u, NULL, 120u, 1809u, wfx_row, NULL), "and refuses none");
    CHECK(!decrx_open_wefax(&d, 44100u, &rx, 120u, 1809u, wfx_row, NULL), "a rate it can't bring to 12 kHz");
    CHECK(!decrx_open_wefax(&d, 48000u, &rx, 100u, 1809u, wfx_row, NULL), "an lpm no fax sends");
    static const uint16_t lpm[] = { 60u, 90u, 120u, 240u };
    for (unsigned i = 0; i < 4u; i++)
        CHECK(decrx_open_wefax(&d, 48000u, &rx, lpm[i], i & 1u ? 905u : 1809u, wfx_row, NULL) && d.stages == 2u && d.fs == DECRX_FS_SSB
              && d.wefax == &rx && rx.lpm == lpm[i], "open at 48 kHz, two stages, each lpm, IOC 576 and 288 widths");
    CHECK(decrx_open_wefax(&d, 24000u, &rx, 120u, 1809u, wfx_row, NULL) && d.stages == 1u, "24 kHz, one stage");
    wfx_rows = 0;
    for (unsigned i = 0; i < 20u; i++) decrx_feed(&d, z, 4800u);   /* 4 s of silence at 24 kHz */
    CHECK(wfx_rows == 0u && rx.state == WEFAX_IDLE && rx.n == 48000u, "silence: no lines, idle, every sample at 12 kHz");
}
static void test_sstv_e2e(void)
{
    static struct sstv_tx tx; static struct sstv_rx rx; static struct decrx d;
    static float buf[4096];
    size_t n;
    CHECK(!decrx_open(&d, DECRX_SSTV, 48000u, NULL, NULL), "SSTV needs its RAM from the caller");
    CHECK(!decrx_open_sstv(&d, 48000u, NULL, sst_row, NULL), "and refuses none");
    CHECK(!decrx_open_sstv(&d, 44100u, &rx, sst_row, NULL), "a rate it can't bring to 12 kHz");
    CHECK(decrx_open_sstv(&d, 48000u, &rx, sst_row, NULL) && d.stages == 2u && d.fs == DECRX_FS_SSB, "open at 48 kHz, two stages");
    CHECK(sstv_tx_init(&tx, SSTV_R36, 48000.0f, 0.5f, 1.0, sst_src, NULL), "tx");
    decrx_feed(&d, buf, 4096);
    while ((n = sstv_tx_render(&tx, buf, 4096)) > 0) decrx_feed(&d, buf, n);
    memset(buf, 0, sizeof buf);
    for (int i = 0; i < 30; i++) decrx_feed(&d, buf, 4096);   /* 2.5 s of silence: the last rows out */
    const struct sstv_mode *m = sstv_mode_get(SSTV_R36);
    CHECK(sst_mode == SSTV_R36 && sst_rows == m->rows, "Robot 36: %u rows of %u", sst_rows, (unsigned)m->rows);
    const double mean = sst_rows ? sst_err / (3.0 * sst_rows * m->width) : 999.0;
    CHECK(mean < 8.0, "mean error %.2f (0..255)", mean);
    printf("sstv via decrx: %u rows, mean error %.2f\n", sst_rows, mean);
}

/* a frame from pk_rx: marked when IL2P took it at the lower FEC level, not otherwise */
static void t_aprs_low(void)
{
    static struct decrx d;
    static struct ax25_frame f;
    uint8_t fb[AX25_FRAME_MAX];
    CHECK(decrx_open(&d, DECRX_APRS, 48000, aprs_text, NULL), "low open");
    CHECK(ax25_ui(&f, "APZ171", "N0CALL-9", NULL, (const uint8_t *)"hi", 2), "low ui");
    const size_t n = ax25_encode(&f, fb, sizeof fb);
    for (unsigned k = 0; k < 3; k++) {
        aprs_n = 0;
        if (k == 2) decrx_packet_frame(&d, fb, n);   /* HDLC, as decrx_feed hands it */
        else decrx_packet_rx(&d, fb, n, k ? 0u : PK_RX_LOW_FEC);
        aprs_scr[aprs_n] = 0;
        const struct decrx_rec *r = decrx_peek(&d);
        CHECK(r && r->decoder == DECRX_DEC_PACKET && r->len == 2u + n && r->b[0] == 0 &&
              r->b[1] == (k ? 0u : DECRX_PKT_LOW_FEC), "low record %u", k);
        const char *want = k ? "N0CALL-9>APZ171:hi\n" : "[low FEC] N0CALL-9>APZ171:hi\n";
        CHECK(strcmp(aprs_scr, want) == 0, "low line %u: %s", k, aprs_scr);
        if (r) decrx_pop(&d);
    }
}

int main(void)
{
    t_aprs();
    t_aprs_low();
    test_ring();
    test_half();
    test_records();
    test_hell_e2e();
    test_wefax_open();
    test_sstv_e2e();
    printf("test_decrx: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
