/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the power key's off decision (power/power_key.c). */
#include <stdio.h>
#include "power_key.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* Feed `ms` of one key level in 10 ms samples; return the time of the first off, or -1. */
static long feed(power_key_t *k, int pressed, unsigned ms, unsigned step)
{
    long at = -1;
    for (unsigned t = step; t <= ms; t += step)
        if (power_key_step(k, pressed, step) && at < 0)
            at = (long)t;
    return at;
}

int main(void)
{
    power_key_t k;

    /* held at power-on for 10 s: never */
    power_key_init(&k);
    CHECK(feed(&k, 1, 10000, 10) < 0);
    /* then a 20 ms bounce of release, held again 5 s: still never */
    CHECK(feed(&k, 0, 20, 10) < 0);
    CHECK(feed(&k, 1, 5000, 10) < 0);
    /* a real release, then a 3 s hold: off at 3000 ms, once */
    CHECK(feed(&k, 0, 100, 10) < 0);
    CHECK(feed(&k, 1, 2990, 10) < 0);
    CHECK(power_key_step(&k, 1, 10) == 1);
    CHECK(feed(&k, 1, 5000, 10) < 0);
    /* released and held again: a new hold counts again */
    CHECK(feed(&k, 0, 100, 10) < 0);
    CHECK(feed(&k, 1, 3000, 10) == 3000);

    /* short presses never power off, however many */
    power_key_init(&k);
    CHECK(feed(&k, 0, 100, 10) < 0);
    for (int i = 0; i < 20; i++) {
        CHECK(feed(&k, 1, 500, 10) < 0);
        CHECK(feed(&k, 0, 100, 10) < 0);
    }
    /* a 2.9 s press is still short */
    CHECK(feed(&k, 1, 2900, 10) < 0);
    CHECK(feed(&k, 0, 100, 10) < 0);

    /* a stalled loop: one sample 10 s late counts 250 ms, not 3 s */
    power_key_init(&k);
    CHECK(feed(&k, 0, 100, 10) < 0);
    CHECK(power_key_step(&k, 1, 10000) == 0);
    CHECK(feed(&k, 1, 2740, 10) < 0);
    CHECK(power_key_step(&k, 1, 10) == 1);

    /* never released since start (no samples of release at all): never */
    power_key_init(&k);
    CHECK(feed(&k, 1, 60000, 100) < 0);

    printf("test_power: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
