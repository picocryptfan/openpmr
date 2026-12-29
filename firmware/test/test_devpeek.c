/* PEEK (firmware/devpeek; docs/protocol.md, 0xD3 and 0xD4), built with PMR171_DEV_PEEK as a development image is: which
 * spans are refused, what is read in one piece, the message's lengths and the link it is taken from. test_oproto is built
 * without the flag and checks that 0xD3 is then an unknown type. */
#include "devpeek.h"
#include "oproto.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- refused places as the linker might put them: apart, side by side, one byte, at a span's edge, in DTCM ---- */
#define AT(a) (const volatile void *)(uintptr_t)(a)
static const dpk_no_t no_a[] = { { AT(0x24001000u), 0x100u }, { AT(0x24001100u), 4u }, { AT(0x24002001u), 1u }, DPK_NO_END };
static const dpk_no_t no_b[] = { { AT(0x24000000u), 8u }, { AT(0x2005FFF0u - 0x40000u), 16u }, { AT(0x3000FFFEu), 5u }, DPK_NO_END };
static const dpk_no_t *const no[] = { no_a, no_b, 0 };
static const dpk_rules_t R = { 0x24060000u, no };

static void t_spans(void)
{
    for (const dpk_no_t *const *t = no; *t; t++)
        for (const dpk_no_t *p = *t; p->n; p++) {
            const uint32_t a = (uint32_t)(uintptr_t)p->at, last = a + p->n - 1u;
            CHECK(dpk_check(&R, a, 1) == DPK_SECRET, "0x%08x: a refused place's first byte", a);
            CHECK(dpk_check(&R, last, 1) == DPK_SECRET, "0x%08x: its last byte", last);
            CHECK(dpk_check(&R, a, p->n) == DPK_SECRET, "0x%08x: all of it", a);
            CHECK(dpk_check(&R, a - 3u, 4) == DPK_SECRET, "0x%08x: a span ending on its first byte", a);
            CHECK(dpk_check(&R, last, 64) == DPK_SECRET, "0x%08x: a span starting on its last byte", last);
            CHECK(dpk_check(&R, a - 64u, p->n + 128u) == DPK_SECRET, "0x%08x: a span over it", a);
        }
    CHECK(dpk_check(&R, 0x24000FF0u, 16) == DPK_OK && dpk_check(&R, 0x24001104u, 16) == DPK_OK, "up to a refused place, and from its end");
    CHECK(dpk_check(&R, 0x24002000u, 1) == DPK_OK && dpk_check(&R, 0x24002002u, 1) == DPK_OK, "the bytes beside a one-byte place");

    static const uint32_t ram[][2] = { { 0x20000000u, 0x20020000u }, { 0x24000000u, 0x24060000u }, { 0x30000000u, 0x30048000u }, { 0x38000000u, 0x38010000u } };
    static const dpk_no_t *const none[] = { 0 };
    const dpk_rules_t F = { 0x24060000u, none };
    for (unsigned i = 0; i < 4; i++) {
        const uint32_t lo = ram[i][0], hi = ram[i][1];
        CHECK(dpk_check(&F, lo, 1) == DPK_OK && dpk_check(&F, hi - 1u, 1) == DPK_OK && dpk_check(&F, hi - 1016u, 1016) == DPK_OK, "RAM %u: its ends", i);
        CHECK(dpk_check(&F, lo - 1u, 1) == DPK_NOT_LISTED && dpk_check(&F, hi, 1) == DPK_NOT_LISTED, "RAM %u: outside", i);
        CHECK(dpk_check(&F, lo - 1u, 2) == DPK_NOT_LISTED && dpk_check(&F, hi - 1u, 2) == DPK_NOT_LISTED && dpk_check(&F, hi - 4u, 8) == DPK_NOT_LISTED, "RAM %u: across an edge", i);
        CHECK(dpk_check(&F, lo + 1u, 3) == DPK_OK && dpk_check(&F, lo + 2u, 7) == DPK_OK, "RAM %u: odd addresses and lengths", i);
        CHECK(dpk_check(&F, lo, 0) == DPK_EMPTY, "RAM %u: length 0", i);
    }
    CHECK(dpk_check(&F, 0x24060000u, 4) == DPK_NOT_LISTED && dpk_check(&F, 0x2407FFF0u, 4) == DPK_NOT_LISTED, "the heap and the stack, after the variables");
    const dpk_rules_t over = { 0xFFFFFFFFu, none };
    CHECK(dpk_check(&over, 0x24080000u, 4) == DPK_NOT_LISTED, "never past the AXI RAM's own end");
    CHECK(dpk_check(&F, 0xFFFFFFFFu, 1) == DPK_NOT_LISTED && dpk_check(&F, 0xFFFFFFF0u, 0xFFFFu) == DPK_NOT_LISTED, "a span past 2^32");
    CHECK(dpk_check(&R, 0xFFFFFFFCu, 0xFFFFu) == DPK_NOT_LISTED, "a span past 2^32, the refused places looked at");
    static const uint32_t never[] = { 0u, 0x08000000u, 0x08020000u, 0x081C0000u, 0x081FFFFCu, 0x1FF1E800u, 0x60000000u, 0x90000000u, 0xC0000000u, 0xD0000000u,
        0x40015820u, 0x40015840u, 0x40015C20u, 0x40015C40u, 0x40003820u, 0x40003830u,        /* SAI1, SAI2 xDR; SPI2 TXDR, RXDR */
        0x40022040u, 0x40000034u, 0xE000E010u, 0x50080000u, 0x50081000u, 0x52002004u, 0x52002018u, 0x52002020u, 0x5C001004u, 0xE000ECFCu, 0xE000ED04u, 0x48021800u };   /* ADC, timer CCR, SysTick, USB and its FIFO, flash keys, RNG */
    for (unsigned i = 0; i < sizeof never / sizeof never[0]; i++) CHECK(dpk_check(&F, never[i], 4) == DPK_NOT_LISTED, "0x%08x is never read", never[i]);
}

static void t_regs(void)
{
    static const dpk_no_t *const none[] = { 0 };
    const dpk_rules_t F = { 0x24080000u, none };
    unsigned n = 0;
    for (const dpk_span_t *s = dpk_regs; s->hi; s++, n++) {
        CHECK(s->lo < s->hi && !((s->lo | s->hi) & 3u) && s->lo >= 0x40000000u && (s->hi <= 0x58024500u || s->lo == 0x5C001000u || s->lo == 0xE000ED00u), "register span %u", n);
        CHECK(dpk_check(&F, s->lo, s->hi - s->lo) == DPK_OK, "0x%08x: the whole span", s->lo);
        CHECK(dpk_check(&F, s->lo, s->hi - s->lo + 4u) == DPK_NOT_LISTED && dpk_check(&F, s->lo - 4u, 8) == DPK_NOT_LISTED, "0x%08x: past its edges", s->lo);
        CHECK(dpk_check(&F, s->lo + 1u, 1) == DPK_WORDS && dpk_check(&F, s->lo, 2) == DPK_WORDS && dpk_check(&F, s->lo + 2u, 2) == DPK_WORDS, "0x%08x: whole words only", s->lo);
    }
    CHECK(n == 23u, "23 register spans, %u", n);
}

/* ---- the answer, from a memory whose byte at a is (a * 7 + (a >> 8)) ---- */
static uint32_t rd_at[400], rd_bad;
static unsigned rd_n[400], rds;
static uint8_t byte_at(uint32_t a) { return (uint8_t)(a * 7u + (a >> 8)); }
static int rd(uint32_t at, uint32_t *out, unsigned words)
{
    if (rds < 400) { rd_at[rds] = at; rd_n[rds] = words; }
    rds++;
    CHECK(!(at & 3u) && words >= 1u && words <= DPK_PIECE, "a read of %u words at 0x%08x", words, at);
    if (rd_bad >= at && rd_bad < at + words * 4u) return 0;
    for (unsigned i = 0; i < words * 4u; i++) ((uint8_t *)out)[i] = byte_at(at + i);
    return 1;
}
static uint16_t ask(uint8_t *q, unsigned i, uint32_t at, uint16_t n)
{
    q += i * 6u;
    for (unsigned k = 0; k < 4; k++) q[k] = (uint8_t)(at >> (8u * k));
    q[4] = (uint8_t)n; q[5] = (uint8_t)(n >> 8);
    return (uint16_t)((i + 1u) * 6u);
}

static void t_answer(void)
{
    static uint8_t q[192], out[1100];
    uint16_t n = 0, len;
    for (uint32_t off = 0; off < 5; off++)
        for (uint16_t k = 1; k < 80; k++) {
            const uint32_t at = 0x24003000u + off;
            len = ask(q, 0, at, k); memset(out, 0xEE, sizeof out); rds = 0;
            CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == 0 && n == 6u + k && !memcmp(out, q, 6), "%u bytes at +%u", k, off);
            unsigned bad = 0;
            for (uint32_t i = 0; i < k; i++) bad += out[6u + i] != byte_at(at + i);
            CHECK(!bad && out[6u + k] == 0xEE, "%u bytes at +%u: %u wrong", k, off, bad);
            CHECK(rd_at[0] == (at & ~3u) && (rds > 1) == ((at & 3u) + k > 32u), "%u bytes at +%u: %u reads", k, off, rds);
        }
    /* 32 bytes from a word on, an 8-byte value anywhere aligned: one read, so one moment */
    len = ask(q, 0, 0x2400300Cu, 32); rds = 0;
    CHECK(!dpk_answer(&R, rd, q, len, out, 1024, &n) && rds == 1 && rd_n[0] == 8, "a span's first 32 bytes are one read");
    /* the longest: the payload less the span's own six bytes */
    len = ask(q, 0, 0x24003000u, 1018); rds = 0;
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == 0 && n == 1024 && rds == 32, "1018 bytes fill the payload, in %u reads", rds);
    len = ask(q, 0, 0x24003000u, 1019); rds = 0;
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_TOO_LONG, 0) && !rds, "1019 bytes: too long, nothing read");
    len = ask(q, 0, 0x24003000u, 0xFFFF);
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_TOO_LONG, 0), "65535 bytes: too long");
    len = ask(q, 0, 0x24003000u, 60);
    CHECK(dpk_answer(&R, rd, q, len, out, 64, &n) == DPK_WHY(DPK_TOO_LONG, 0), "over a client's own smaller payload");
    /* several spans: in order, all or nothing, the refused one named */
    ask(q, 0, 0x24003000u, 4); ask(q, 1, 0x30000000u, 8); len = ask(q, 2, 0x58024400u, 4); rds = 0;
    CHECK(!dpk_answer(&R, rd, q, len, out, 1024, &n) && n == 34 && !memcmp(out + 10, q + 6, 6) && out[16] == byte_at(0x30000000u) && !memcmp(out + 24, q + 12, 6), "three spans");
    ask(q, 1, 0x24001010u, 8); rds = 0;
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_SECRET, 1) && !rds, "the second span is a key's: nothing read");
    for (unsigned i = 0; i < 32; i++) len = ask(q, i, 0x24003000u + i * 4u, 4);
    CHECK(!dpk_answer(&R, rd, q, len, out, 1024, &n) && n == 320, "32 spans");
    ask(q, 31, 0x08000000u, 4);
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_NOT_LISTED, 31) && DPK_WHY(DPK_NOT_LISTED, 31) == 0xF9, "the last of 32");
    ask(q, 0, 0x24003000u, 512); len = ask(q, 1, 0x24003000u, 512);
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_TOO_LONG, 1), "two spans together too long");
    rd_bad = 0x24003040u; ask(q, 0, 0x24003000u, 4); len = ask(q, 1, 0x24003000u, 80);
    CHECK(dpk_answer(&R, rd, q, len, out, 1024, &n) == DPK_WHY(DPK_UNREADABLE, 1), "a word that doesn't read");
    rd_bad = 0;
}

/* ---- the message and the link ---- */
static uint8_t tx[OPROTO_FRAME_MAX]; static size_t txn; static unsigned got;
static void on_send(void *c, const uint8_t *f, size_t n) { (void)c; memcpy(tx, f, n); txn = n; }
static void on_msg(void *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m) { (void)c; (void)l; (void)seq; got += m->type == OP_PEEK && m->u.peek.len == 12; }
static void on_drop(void *c, struct oproto_link *l, uint8_t r) { (void)c; (void)l; (void)r; }
static void feed(struct oproto_link *l, const struct oproto_msg *m, uint8_t seq)
{
    static struct oproto_link c; static const struct oproto_handlers h = { on_send, on_msg, on_drop, NULL, .caps = NULL };
    static uint8_t f[OPROTO_FRAME_MAX];
    oproto_link_init(&c, OPL_USB, 0, 0, 0, &h, NULL);
    c.client_max = OPROTO_PAYLOAD_MAX;
    oproto_link_send(&c, m, seq);
    const size_t n = txn; memcpy(f, tx, n); txn = 0;
    oproto_link_rx(l, f, n, 1);
}

static void t_msg(void)
{
    static uint8_t b[OPROTO_PAYLOAD_MAX + 8], q[OPROTO_PAYLOAD_MAX + 8];
    struct oproto_msg m, d;
    CHECK(OP_PEEK == 0xD3 && OP_PEEK_DATA == 0xD4 && OPROTO_CAP2_PEEK == 2u, "ids and bit (codes.md)");
    CHECK(oproto_type_from(OP_PEEK) == 1 && oproto_type_from(OP_PEEK_DATA) == 2, "directions");
    memset(&m, 0, sizeof m); m.type = OP_PEEK; m.u.peek.data = q;
    CHECK(!oproto_needs_control(&m), "PEEK needs no control");
    for (unsigned n = 0; n <= 200; n++) {
        const int ok = n && n % 6u == 0 && n <= 192;
        m.u.peek.len = (uint16_t)n;
        CHECK(oproto_msg_encode(&m, b, sizeof b) == (ok ? (int)n : -1), "PEEK of %u bytes: encode", n);
        CHECK(oproto_msg_decode(OP_PEEK, q, n, &d) == (ok ? OPE_OK : OPE_BAD_LENGTH), "PEEK of %u bytes: decode", n);
    }
    m.type = OP_PEEK_DATA;
    m.u.peek.len = 1024; CHECK(oproto_msg_encode(&m, b, sizeof b) == 1024, "PEEK_DATA: a full payload");
    m.u.peek.len = 1025; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "PEEK_DATA: over it");
    m.u.peek.len = 6; CHECK(oproto_msg_encode(&m, b, sizeof b) == -1, "PEEK_DATA: a span with no data");

    static struct oproto_link l; static const struct oproto_handlers h = { on_send, on_msg, on_drop, NULL, .caps = NULL };
    static const uint8_t kinds[] = { OPL_USB, OPL_BT, OPL_LAN };
    for (unsigned k = 0; k < 3; k++) {
        oproto_link_init(&l, kinds[k], 6, 0, 0, &h, NULL);
        memset(&m, 0, sizeof m); m.type = OP_PEEK; m.u.peek.data = q; m.u.peek.len = 12;
        got = 0; feed(&l, &m, 9);
        CHECK(!got && tx[4] == OP_ERROR && tx[6] == OPE_HELLO_FIRST, "link %u: PEEK before HELLO", kinds[k]);
        struct oproto_msg hi = { .type = OP_HELLO };
        hi.u.hello.major = 1; hi.u.hello.minor = 6; hi.u.hello.max_payload = 1024; hi.u.hello.name = (const uint8_t *)"t"; hi.u.hello.name_len = 1;
        feed(&l, &hi, 8);
        got = 0; feed(&l, &m, 9);
        if (kinds[k] == OPL_USB) CHECK(got == 1 && txn == 0, "USB: PEEK reaches the radio's side, no control asked");
        else CHECK(!got && tx[4] == OP_ERROR && tx[6] == OPE_LINK_REFUSED && tx[7] == OP_PEEK && tx[9] == OPROTO_WHY_NOT_USB, "link %u: PEEK refused", kinds[k]);
    }
}

int main(void)
{
    t_spans(); t_regs(); t_answer(); t_msg();
    printf("devpeek: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
