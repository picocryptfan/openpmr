/* Host test of rng (test 3's first two parts, docs/hop-crypt-design.md):
 * a new session each key-up and message, a fault refuses sealed TX; the H7
 * read over a fake register block. */
#include <stdio.h>
#include <string.h>
#include "rng.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

struct stub { uint32_t x; int fault_at, calls; int fault; };
static int stub_read(void *c, uint32_t *out)
{
    struct stub *s = c;
    if (++s->calls == s->fault_at) return s->fault;
    s->x = s->x * 1664525u + 1013904223u;   /* a test sequence, not a generator */
    *out = s->x;
    return RNG_OK;
}
static int stuck_read(void *c, uint32_t *out) { (void)c; *out = 0x12345678u; return RNG_OK; }

int main(void)
{
    struct stub st = { 7, 0, 0, 0 };
    const struct rng_port p = { stub_read, &st };
    struct rng_sessions s = { 0, 0 };
    uint64_t prev = 0, v;
    int distinct = 1;
    for (int i = 0; i < 100; i++) {   /* 100 key-ups and messages */
        CHECK(rng_session_new(&p, &s, &v) == RNG_OK && v != 0, "session %d", i);
        if (i > 0 && v == prev) distinct = 0;
        prev = v;
    }
    CHECK(distinct && s.faults == 0, "a new session each time");
    const int faults[] = { RNG_SEED, RNG_CLOCK, RNG_TIMEOUT };
    for (int i = 0; i < 3; i++) {
        st.calls = 0; st.fault_at = 2; st.fault = faults[i];
        CHECK(rng_session_new(&p, &s, &v) == faults[i] && v == 0 && rng_text(faults[i]) != NULL, "fault %d refuses", faults[i]);
    }
    CHECK(s.faults == 3, "faults counted");
    st.fault_at = 0;
    CHECK(rng_session_new(&p, &s, &v) == RNG_OK, "back after a fault");
    const struct rng_port q = { stuck_read, NULL };
    struct rng_sessions s2 = { 0, 0 };
    CHECK(rng_session_new(&q, &s2, &v) == RNG_OK, "first from a stuck source");
    CHECK(rng_session_new(&q, &s2, &v) == RNG_STUCK && v == 0 && strstr(rng_text(RNG_STUCK), "refused"), "a repeat refuses");
    CHECK(rng_text(RNG_OK) == NULL, "no text when fine");
    uint8_t n[12];
    rng_nonce(n, 0x0102030405060708ull, 0x0A0B0C0Du);
    CHECK(n[0] == 1 && n[7] == 8 && n[8] == 0x0A && n[11] == 0x0D, "nonce layout");
    /* the H7 read over fake registers */
    struct rng_h7_regs r = { RNG_H7_CR_RNGEN, RNG_H7_SR_DRDY, 0xCAFEF00Du };
    uint32_t w = 0;
    CHECK(rng_h7_read32(&r, &w) == RNG_OK && w == 0xCAFEF00Du, "h7 ready");
    r.sr = RNG_H7_SR_DRDY | RNG_H7_SR_SECS; CHECK(rng_h7_read32(&r, &w) == RNG_SEED, "h7 seed error");
    r.sr = RNG_H7_SR_DRDY | RNG_H7_SR_CECS; CHECK(rng_h7_read32(&r, &w) == RNG_CLOCK, "h7 clock error");
    r.sr = 0; CHECK(rng_h7_read32(&r, &w) == RNG_TIMEOUT, "h7 never ready");
    printf("test_rng: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
