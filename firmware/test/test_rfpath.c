/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/rfpath over the real expander and softi2c code, on a bus
 * decoded from the hook levels: eight PCA9555 output registers, each port updated
 * at its byte's ACK, as the chip does.
 */
#include <stdio.h>
#include <string.h>
#include "rfpath.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* ---- bus model */
static uint16_t out[8];
static int present[8];
static int m_scl = 1, m_sda = 1, pull, nbit, nbyte, cur, active;
static uint8_t sh, reg;
static long txside_moved, foreign_moved, strobe_falls, waits, wait_bad, writes_37;
/* the table row whose chip answers at a7, as the driver numbers them; -1 for none */
static int row_of(int a7) { for (int n = 0; n < (int)EXPANDER_COUNT; n++) if (expander_startup[n].addr7 == a7) return n; return -1; }
static uint8_t falls[64];
static int nfalls;
static const uint16_t allowed[8] = { 0, 0, 0, 0xFC0C, 0, 0, 0, 0x23FF };

static void check_bits(void)
{
    for (int n = 0; n < 8; n++) {
        uint16_t moved = out[n] ^ expander_startup[n].output;
        if (moved & expander_startup[n].tx_side) txside_moved++;
        if (moved & ~allowed[n] & ~expander_startup[n].tx_side) foreign_moved++;
    }
}

static void port_write(int n, int port, uint8_t v)
{
    uint16_t old = out[n];
    out[n] = port ? (uint16_t)((out[n] & 0x00FF) | v << 8) : (uint16_t)((out[n] & 0xFF00) | v);
    if (n == 3 || n == 7) writes_37++;
    if (n == 3 && (old & RFP_LPF_STROBE) && !(out[n] & RFP_LPF_STROBE) && (out[n] & RFP_LPF_ENABLE)) {
        strobe_falls++;
        if (nfalls < 64) falls[nfalls++] = (uint8_t)(out[n] >> 12);
    }
    check_bits();
}

static void got_byte(uint8_t b)
{
    if (nbyte == 0) {
        cur = row_of(b >> 1);
        active = !(b & 1) && cur >= 0 && cur < 8 && present[cur];
    } else if (nbyte == 1) {
        reg = b;
    } else if (active && (reg == 2 || reg == 3)) {
        port_write(cur, (reg - 2 + nbyte - 2) & 1, b);
    }
    nbyte++;
}

static void h_scl(void *c, int v)
{
    (void)c;
    if (!m_scl && v) {
        if (nbit < 8) sh = (uint8_t)(sh << 1 | (m_sda && !pull));
        nbit++;
    } else if (m_scl && !v) {
        if (nbit == 8) {
            if (nbyte == 0) { cur = row_of(sh >> 1); active = cur >= 0 && cur < 8 && present[cur] && !(sh & 1); }
            pull = active;
        } else if (nbit == 9) {
            pull = 0;
            got_byte(sh);
            nbit = 0;
        }
    }
    m_scl = !!v;
}

static void h_sda(void *c, int v)
{
    (void)c;
    if (m_scl && m_sda && !v) { nbit = 0; nbyte = 0; active = 0; pull = 0; } /* START */
    if (m_scl && !m_sda && v) { active = 0; pull = 0; }                     /* STOP */
    m_sda = !!v;
}

static int h_read(void *c) { (void)c; return m_sda && !pull; }
static void h_delay(void *c) { (void)c; }
static const softi2c_bus_t bus = { h_scl, h_sda, h_read, h_delay, NULL };

static void on_wait(void *c, unsigned ms)
{
    (void)c;
    waits++;
    if (ms != RFP_STROBE_MS || (out[3] & RFP_LPF_STROBE) || !(out[3] & RFP_LPF_ENABLE)) wait_bad++;
}

static expander_t ex;
static rfp_state_t st;

static void start(int missing)
{
    for (int n = 0; n < 8; n++) { present[n] = n != missing; out[n] = 0xFFFF; }
    m_scl = m_sda = 1; pull = 0;
    expander_start(&ex, &bus);
    txside_moved = foreign_moved = strobe_falls = waits = wait_bad = writes_37 = 0;
    nfalls = 0;
    rfp_init(&st, &ex, on_wait, NULL);
}

/* ---- documented tables (docs/hardware-reference.md), written out again here */
static const uint32_t lp_hi[] = { 2700, 4600, 8000, 15000, 22000, 30000, 70000, 108000 };
static const uint32_t lp_lo[] = { 2700, 4600, 8000, 15000, 22000, 30000, 108000 };
static const uint32_t bp_edge[] = { 2700, 4000, 6000, 9000, 16000, 24000, 45000, 108000,
                                    219000, 230000, 330000, 480000, 700000 };
static const uint16_t bp_hi[] = { 0x040, 0x020, 0x0B0, 0x0D0, 0x141, 0x121, 0x1B1, 0x1D1,
                                  0x342, 0x342, 0x3D2, 0x322, 0x3B2 };
static const uint16_t bp_lo[] = { 0x080, 0x010, 0x070, 0x0E0, 0x281, 0x211, 0x271, 0x2E1,
                                  0x382, 0x103, 0x3E2, 0x312, 0x372 };
static const uint8_t coils_doc[8][4] = {
    { 11, 9, 2, 0 }, { 11, 9, 3, 0 }, { 11, 9, 3, 1 }, { 11, 9, 2, 1 },
    { 10, 8, 6, 4 }, { 10, 8, 7, 4 }, { 10, 8, 7, 5 }, { 10, 8, 6, 5 } };

static unsigned lp_expect(uint32_t hz, int a)
{
    const uint32_t *t = a > 1 ? lp_hi : lp_lo;
    unsigned n = a > 1 ? 8 : 7;
    for (unsigned i = 0; i < n; i++) if (hz < t[i] * 1000u) return i;
    return RFP_LPF_LEAVE;
}

static unsigned bp_expect(uint32_t hz)
{
    for (unsigned i = 0; i < 13; i++) if (hz < bp_edge[i] * 1000u) return i;
    return 0;
}

static void check_point(uint32_t hz, int a)
{
    rfp_variant_t v = { (uint8_t)a, 1, 1 }; /* model 1, ITU region 1: no override but A's own */
    rfp_target_t t;
    CHECK(rfp_target(hz, &v, 0, &t) == RFP_OK);
    CHECK(t.lpf == lp_expect(hz, a));
    unsigned e = bp_expect(hz);
    if (a > 1 && hz >= 219000000u && hz <= 320000000u) e = 12;
    CHECK(t.bpf_entry == e);
    uint16_t p = (a > 1 ? bp_hi : bp_lo)[e] | (e > 7 ? (a > 2 ? 0x2000 : 0x0008) : 0);
    CHECK(t.exp7 == p);
    CHECK(t.exp3_write == (a > 1));
    if (t.exp3_write) CHECK(t.exp3 == (hz > (a > 1 ? 74000000u : 69999999u) ? 4 : 0));
}

static void test_tables(void)
{
    for (int a = 1; a <= 3; a++) {
        const uint32_t *t = a > 1 ? lp_hi : lp_lo;
        unsigned n = a > 1 ? 8 : 7;
        uint32_t lo = 0;
        for (unsigned i = 0; i < n; i++) {
            check_point(t[i] * 1000u - 1, a);
            check_point(t[i] * 1000u, a);
            check_point((lo + t[i]) * 500u, a);
            lo = t[i];
        }
        lo = 0;
        for (unsigned i = 0; i < 13; i++) {
            check_point(bp_edge[i] * 1000u - 1, a);
            check_point(bp_edge[i] * 1000u, a);
            check_point((lo + bp_edge[i]) * 500u, a);
            lo = bp_edge[i];
        }
        check_point(74000000u, a); check_point(74000001u, a); check_point(69999999u, a);
        check_point(70000000u, a); check_point(219000000u, a); check_point(320000000u, a);
        check_point(320000001u, a); check_point(900000000u, a);
    }
    /* overrides */
    rfp_target_t t;
    rfp_variant_t air = { 2, 0, 4 }, pmr = { 2, 6, 3 }, b4 = { 1, 4, 1 };
    CHECK(rfp_target(250000000u, &air, 0, &t) == RFP_OK && t.bpf_entry == 7 && t.exp7 == 0x1D1);
    CHECK(rfp_target(250000000u, &air, RFP_F_FLAG_E1EC, &t) == RFP_OK && t.bpf_entry == 10);
    CHECK(rfp_target(100000000u, &pmr, 0, &t) == RFP_OK && t.bpf_entry == 9 && t.exp7 == 0x34A && t.lpf == 7);
    CHECK(rfp_target(73999999u, &pmr, 0, &t) == RFP_OK && t.bpf_entry == 7);
    CHECK(rfp_target(150000000u, &pmr, RFP_F_MODE5, &t) == RFP_OK && t.bpf_entry == 8);
    CHECK(rfp_target(150000000u, &b4, RFP_F_MODE5, &t) == RFP_OK && t.bpf_entry == 9 && t.exp7 == 0x10B);
    CHECK(rfp_target(300000000u, &b4, RFP_F_MODE5, &t) == RFP_OK && t.bpf_entry == 10);
    CHECK(rfp_target(400000000u, &b4, RFP_F_FLAG_E1EC, &t) == RFP_OK && t.bpf_entry == 12);
    CHECK(rfp_target(100000000u, &b4, RFP_F_MODE5, &t) == RFP_OK && t.bpf_entry == 9);
    CHECK(rfp_target(50000000u, &pmr, RFP_F_EXP3_BIT3, &t) == RFP_OK && t.exp3 == 8);
    rfp_variant_t q = { 1, 2, 1 };
    CHECK(rfp_target(150000000u, &q, 0, &t) == RFP_OK && !t.exp3_write);
}

static void test_coils(void)
{
    for (int s = 0; s < 8; s++) {
        start(-1);
        rfp_target_t t = { (uint8_t)s, 0, 0x080, 0, 0 };
        CHECK(rfp_apply(&st, &t) == RFP_OK);
        CHECK(nfalls == 4 && memcmp(falls, coils_doc[s], 4) == 0);
        CHECK(waits == 4 && wait_bad == 0);
        CHECK((out[3] & (RFP_LPF_STROBE | RFP_LPF_ENABLE)) == (RFP_LPF_STROBE | RFP_LPF_ENABLE));
        CHECK(rfp_lpf_setting(&st) == s);
        nfalls = 0;
        CHECK(rfp_apply(&st, &t) == RFP_OK && nfalls == 0 && !st.changed); /* not pulsed again */
        rfp_target_t up = { RFP_LPF_LEAVE, 9, 0x103, 0, 0 };
        CHECK(rfp_apply(&st, &up) == RFP_OK && nfalls == 0 && rfp_lpf_setting(&st) == s);
    }
    start(3); /* expander 3 missing: the setting is unknown afterwards */
    rfp_target_t t = { 5, 0, 0x080, 0, 0 };
    CHECK(rfp_apply(&st, &t) == RFP_IO && rfp_lpf_setting(&st) == RFP_LPF_UNKNOWN);
}

static void test_unknown(void)
{
    rfp_target_t t;
    rfp_variant_t bad[] = { { 0, 6, 0 }, { 4, 6, 0 }, { 2, 8, 0 }, { 2, 6, 5 } };
    for (unsigned i = 0; i < 4; i++) CHECK(rfp_target(7000000u, &bad[i], 0, &t) == RFP_BAD_VARIANT);
    CHECK(rfp_target(7000000u, NULL, 0, &t) == RFP_BAD_VARIANT);
    uint8_t a = 9;
    CHECK(rfp_variant_a_from_inputs(0x00C0, &a) == RFP_BAD_VARIANT && a == 9);
    CHECK(rfp_variant_a_from_inputs(0x0000, &a) == RFP_OK && a == 2);
    CHECK(rfp_variant_a_from_inputs(0xFF7F, &a) == RFP_OK && a == 3);
    CHECK(rfp_variant_a_from_inputs(0x0080, &a) == RFP_OK && a == 1);
}

/* The TX relay rule: across every edge of the tables, rfp_would_change says what
 * rfp_apply then does; a low-pass edge is always a move, a repeat never is. */
static void test_would_change(void)
{
    static const uint32_t extra[] = { 70000, 74000 };
    long moves = 0;
    for (int a = 1; a <= 3; a++)
        for (int b = 0; b <= 7; b++) {
            const rfp_variant_t v = { (uint8_t)a, (uint8_t)b, 0 };   /* region and flags as the glue */
            const uint32_t *lp = a > 1 ? lp_hi : lp_lo;
            const unsigned nlp = a > 1 ? 8 : 7;
            for (unsigned i = 0; i < nlp + 13 + 2; i++) {
                const uint32_t e = (i < nlp ? lp[i] : i < nlp + 13 ? bp_edge[i - nlp] : extra[i - nlp - 13]) * 1000u;
                rfp_target_t below, at;
                start(-1);
                CHECK(rfp_target(e - 1, &v, 0, &below) == RFP_OK && rfp_target(e, &v, 0, &at) == RFP_OK);
                CHECK(rfp_would_change(&st, &below));            /* nothing pulsed yet: a move */
                CHECK(rfp_apply(&st, &below) == RFP_OK && !rfp_would_change(&st, &below));
                const int w = rfp_would_change(&st, &at);
                if (lp_expect(e - 1, a) != lp_expect(e, a) && lp_expect(e, a) != RFP_LPF_LEAVE)
                    CHECK(w);
                CHECK(rfp_apply(&st, &at) == RFP_OK && w == st.changed);
                CHECK(!rfp_would_change(&st, &at));
                moves += w;
            }
        }
    CHECK(moves > 0 && rfp_would_change(NULL, NULL));
    printf("would_change: 24 variants x every edge, %ld moves\n", moves);
}

static void test_sweep(void)
{
    long changes = 0, refused = 0;
    for (int a = 1; a <= 3; a++)
        for (int b = 0; b <= 7; b++)
            for (int r = 0; r <= 4; r++)
                for (unsigned f = 0; f < 8; f++) {
                    start(-1);
                    rfp_variant_t v = { (uint8_t)a, (uint8_t)b, (uint8_t)r };
                    for (uint32_t k = 100; k <= 1000000; k += 50) {
                        rfp_target_t t;
                        CHECK(rfp_target(k * 1000u, &v, f, &t) == RFP_OK);
                        const int w = rfp_would_change(&st, &t);
                        rfp_status_t s = rfp_apply(&st, &t);
                        if (s != RFP_OK) refused++;
                        CHECK(w == st.changed);
                        changes += st.changed;
                    }
                    for (uint32_t k = 1000000; k >= 100; k -= 50) {
                        rfp_target_t t;
                        rfp_target(k * 1000u, &v, f, &t);
                        if (rfp_apply(&st, &t) != RFP_OK) refused++;
                    }
                    CHECK(txside_moved == 0 && foreign_moved == 0 && wait_bad == 0);
                    CHECK(strobe_falls == waits && strobe_falls % 4 == 0);
                    if (txside_moved || foreign_moved) return;
                }
    CHECK(refused == 0);
    printf("sweep: 960 variants x 2 x 19999 steps, %ld changes, 0 TX-side moves\n", changes);
}

/* rx-fix: image G's band path never applied in 91 tunes. A read 2, and the saved model was the
 * 0xFF older images stored as their default; the glue gave up on it. The values UHSDR passes
 * (Hz, as pmr171_rfpath_diag's last_hz shows) must reach a target with the PMR-171's model 6. */
static void test_saved_model(void)
{
    static const struct { uint32_t hz; uint8_t lpf, bpf; } want[] = {
        { 3700000u, 1, 1 }, { 7100000u, 2, 3 }, { 14074000u, 3, 4 }, { 28500000u, 5, 6 },
        { 145000000u, RFP_LPF_LEAVE, 8 }, { 145018000u, RFP_LPF_LEAVE, 8 },
        { 435000000u, RFP_LPF_LEAVE, 11 } };
    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
        rfp_variant_t v;
        rfp_target_t t;
        memset(&t, 0xAA, sizeof t);
        CHECK(rfp_variant_for(2, 0xFF, 6, &v) == RFP_OK);
        CHECK(v.a == 2 && v.b == 6 && v.region == 0);
        CHECK(rfp_target(want[i].hz, &v, 0, &t) == RFP_OK);
        CHECK(t.lpf == want[i].lpf && t.bpf_entry == want[i].bpf);
        if (t.lpf != want[i].lpf || t.bpf_entry != want[i].bpf)
            printf("  at %lu Hz: lpf %u bpf %u\n", (unsigned long)want[i].hz, t.lpf, t.bpf_entry);
    }
    rfp_variant_t v;
    CHECK(rfp_variant_for(2, 3, 6, &v) == RFP_OK && v.b == 3);     /* a saved model wins */
    CHECK(rfp_variant_for(1, 8, 0, &v) == RFP_OK && v.b == 0);     /* any value above 7 */
    CHECK(rfp_variant_for(2, 0xFF, 0xFF, &v) == RFP_BAD_VARIANT); /* TBR-119, Q900: none known */
    CHECK(rfp_variant_for(0, 6, 6, &v) == RFP_BAD_VARIANT);
    CHECK(rfp_variant_for(4, 6, 6, &v) == RFP_BAD_VARIANT);
    CHECK(rfp_variant_for(2, 6, 6, NULL) == RFP_BADARG);
}

int main(void)
{
    test_saved_model();
    test_tables();
    test_coils();
    test_unknown();
    test_would_change();
    test_sweep();
    if (failures) { printf("test_rfpath: %d failures\n", failures); return 1; }
    printf("test_rfpath: all passed\n");
    return 0;
}
