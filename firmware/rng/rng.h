/* rng: the H743's true random number generator (RM0433, RNG) behind a port,
 * so the host tests stub it, and the 64-bit session of each sealed key-up
 * or message (docs/hop-crypt-design.md §2 "Nonces"). A seed or clock error
 * flag, a generator that never gets ready, or a session equal to one of
 * the last RNG_RECENT (8) is a fault: no session, and sealed TX is refused with rng_text's
 * words. Portable C11, no allocation, no globals. */
#ifndef RNG_H
#define RNG_H

#include <stdint.h>

enum rng_status { RNG_OK = 0, RNG_SEED = 1, RNG_CLOCK = 2, RNG_TIMEOUT = 3, RNG_STUCK = 4 };

/* One 32-bit word: RNG_OK and *out, or a fault. */
struct rng_port {
    int (*read32)(void *ctx, uint32_t *out);
    void *ctx;
};

/* The H743's registers (RNG_CR, RNG_SR, RNG_DR), at RNG_H7_BASE on the chip. */
struct rng_h7_regs { volatile uint32_t cr, sr, dr; };
#define RNG_H7_BASE      0x48021800u
#define RNG_H7_CR_RNGEN  (1u << 2)
#define RNG_H7_SR_DRDY   (1u << 0)
#define RNG_H7_SR_CECS   (1u << 1)
#define RNG_H7_SR_SECS   (1u << 2)
#define RNG_H7_POLLS     10000u   /* a word takes about 40 RNG clocks; this is far past that */
/* read32 over the registers (ctx: struct rng_h7_regs *); the RNG clock and
 * RNGEN are the caller's to set up. */
int rng_h7_read32(void *ctx, uint32_t *out);

/* The sessions of one key: last is the previous session (0 before any). */
#define RNG_RECENT 8u
/* ... recent the last RNG_RECENT sessions (a source cycling through a few repeats too). */
struct rng_sessions { uint64_t last; uint32_t faults; uint64_t recent[RNG_RECENT]; uint8_t pos; };
/* A new session for a key-up or a message: RNG_OK and *session, or a fault
 * (counted, *session 0): sealed TX is then refused. */
int rng_session_new(const struct rng_port *p, struct rng_sessions *s, uint64_t *session);
/* The 96-bit nonce: the session, then the counter, both big-endian. */
void rng_nonce(uint8_t nonce[12], uint64_t session, uint32_t counter);
/* What the radio shows for a status: NULL for RNG_OK. */
const char *rng_text(int status);

#endif
