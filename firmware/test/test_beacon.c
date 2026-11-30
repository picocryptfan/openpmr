/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the APRS beacon (packet/beacon.c): the interval, the first delay, no fix,
 * the busy hold-off and skip, and the frame's bytes against a vector worked out by hand
 * from the AX.25 2.2 and APRS 1.01 specifications.
 */
#include <stdio.h>
#include <string.h>
#include "ax25.h"
#include "beacon.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void t_interval(void)
{
    struct bcn b;
    bcn_set(&b, 10, 1000);
    const uint32_t first = b.next_ms;
    CHECK(first >= 1000 + BCN_FIRST_MIN_MS && first <= 1000 + BCN_FIRST_MAX_MS, "first in 5-30 s (%u)", first - 1000);
    CHECK(bcn_tick(&b, first - 1, true, false) == BCN_IDLE, "not before the first");
    CHECK(bcn_tick(&b, first, true, false) == BCN_SEND, "the first");
    CHECK(bcn_tick(&b, first + 1, true, false) == BCN_IDLE, "once");
    CHECK(bcn_tick(&b, first + 599999, true, false) == BCN_IDLE, "not before 10 min");
    CHECK(bcn_tick(&b, first + 600000, true, false) == BCN_SEND, "10 min later");
    CHECK(bcn_tick(&b, first + 600000 + 3 * 600000 + 5, true, false) == BCN_SEND, "late by turns: sent once");
    CHECK(b.next_ms == first + 600000 + 3 * 600000 + 5 + 600000, "late: the next from now");
    bcn_set(&b, 0, 1000);
    CHECK(bcn_tick(&b, 1000, true, false) == BCN_IDLE && bcn_tick(&b, 4000000000u, true, false) == BCN_IDLE, "off");
    bcn_set(&b, 61, 1000);
    CHECK(bcn_tick(&b, 100000, true, false) == BCN_IDLE, "61 min refused: off");
    bcn_set(&b, 1, 0xFFFFF000u);                     /* across the clock's wrap */
    const uint32_t w = b.next_ms;
    CHECK(bcn_tick(&b, w - 1, true, false) == BCN_IDLE && bcn_tick(&b, w, true, false) == BCN_SEND, "wrap");
    CHECK(bcn_tick(&b, w + 60000, true, false) == BCN_SEND, "wrap: 1 min later");
}

static void t_first_delay(void)
{
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    struct bcn b;
    for (uint32_t now = 0; now < 200000; now += 37) {
        bcn_set(&b, 1, now);
        const uint32_t d = b.next_ms - now;
        if (d < lo) lo = d;
        if (d > hi) hi = d;
    }
    CHECK(lo >= BCN_FIRST_MIN_MS && hi <= BCN_FIRST_MAX_MS, "first delay 5-30 s (%u-%u)", lo, hi);
    CHECK(hi - lo > 20000, "first delay spread (%u-%u)", lo, hi);
}

static void t_nofix(void)
{
    struct bcn b;
    bcn_set(&b, 2, 0);
    const uint32_t f = b.next_ms;
    CHECK(bcn_tick(&b, f, false, false) == BCN_SKIP_NOFIX, "no fix: skipped");
    CHECK(bcn_tick(&b, f + 1000, true, false) == BCN_IDLE, "no fix: not sent when the fix comes back mid-turn");
    CHECK(bcn_tick(&b, f + 120000, true, false) == BCN_SEND, "the next turn with a fix");
    CHECK(bcn_tick(&b, f + 240000, false, true) == BCN_SKIP_NOFIX, "no fix and busy: skipped, no hold");
}

static void t_busy(void)
{
    struct bcn b;
    bcn_set(&b, 5, 0);
    const uint32_t f = b.next_ms;
    CHECK(bcn_tick(&b, f, true, true) == BCN_WAIT, "busy: held");
    CHECK(bcn_tick(&b, f + 9999, true, true) == BCN_WAIT, "busy: held under 10 s");
    CHECK(bcn_tick(&b, f + 10000, true, true) == BCN_SKIP_BUSY, "busy 10 s: skipped");
    CHECK(bcn_tick(&b, f + 10001, true, false) == BCN_IDLE, "skipped: not sent when it clears");
    CHECK(b.next_ms == f + 300000, "skipped: the next turn on time");
    CHECK(bcn_tick(&b, f + 300000, true, true) == BCN_WAIT, "busy again: held");
    CHECK(bcn_tick(&b, f + 304000, true, false) == BCN_SEND, "clear within 10 s: sent");
    CHECK(b.next_ms == f + 600000, "held turn: the next on the interval");
    CHECK(bcn_tick(&b, f + 600000, true, true) == BCN_WAIT && bcn_tick(&b, f + 600000 + 9000, true, true) == BCN_WAIT,
          "a new hold starts from its own turn");
}

static void t_frame(void)
{
    /* N0CALL-9 > APZ171 via WIDE1-1,WIDE2-1, car, 45.5 N 73.25 W: "!4530.00N/07315.00W>" */
    static const uint8_t want[] = {
        0x82, 0xA0, 0xB4, 0x62, 0x6E, 0x62, 0xE0,     /* APZ171, C bit set (command) */
        0x9C, 0x60, 0x86, 0x82, 0x98, 0x98, 0x72,     /* N0CALL-9 */
        0xAE, 0x92, 0x88, 0x8A, 0x62, 0x40, 0x62,     /* WIDE1-1 */
        0xAE, 0x92, 0x88, 0x8A, 0x64, 0x40, 0x63,     /* WIDE2-1, the last address */
        0x03, 0xF0,                                   /* UI, no layer 3 */
        '!', '4', '5', '3', '0', '.', '0', '0', 'N', '/', '0', '7', '3', '1', '5', '.', '0', '0', 'W', '>',
    };
    uint8_t f[AX25_FRAME_MAX];
    size_t n = bcn_frame("N0CALL", 9, 2, 0, 455000000, -732500000, f, sizeof f);
    CHECK(n == sizeof want && memcmp(f, want, n) == 0, "the frame against the vector (%zu bytes)", n);
    if (n == sizeof want && memcmp(f, want, n) != 0)
        for (size_t i = 0; i < n; i++) if (f[i] != want[i]) { printf("  byte %zu: %02X, want %02X\n", i, f[i], want[i]); break; }
    struct ax25_frame d;
    CHECK(n && ax25_decode(f, n, &d) && d.ndigi == 2 && d.src.ssid == 9 && strcmp(d.dest.call, "APZ171") == 0, "decodes back");
    n = bcn_frame("N0CALL", 0, 0, 1, -338000000, 1512000000, f, sizeof f);
    CHECK(n == 16 + 20 && f[13] == 0x61 && memcmp(f + 16, "!3348.00S/15112.00E-", 20) == 0,
          "SSID 0, no path, house, south and east (%zu)", n);
    CHECK(bcn_frame("n0call", 9, 1, 0, 0, 0, f, sizeof f) == 0, "lower case refused");
    CHECK(bcn_frame("N0CALLX", 9, 1, 0, 0, 0, f, sizeof f) == 0, "7 characters refused");
    CHECK(bcn_frame("VE1/P", 9, 1, 0, 0, 0, f, sizeof f) == 0, "a slash refused");
    CHECK(bcn_frame("", 9, 1, 0, 0, 0, f, sizeof f) == 0, "no call refused");
    CHECK(bcn_frame("N0CALL", 16, 1, 0, 0, 0, f, sizeof f) == 0, "SSID 16 refused");
    CHECK(bcn_frame("N0CALL", 9, 3, 0, 0, 0, f, sizeof f) == 0, "path 3 refused");
    CHECK(bcn_frame("N0CALL", 9, 1, 6, 0, 0, f, sizeof f) == 0, "symbol 6 refused");
    CHECK(bcn_frame("N0CALL", 9, 1, 0, 0, 0, f, 20) == 0, "no room refused");
    CHECK(bcn_path(0) && bcn_path(0)[0] == 0 && bcn_path(3) == NULL && bcn_symbol_name(5) && !bcn_symbol_name(6), "lists");
}

int main(void)
{
    t_interval();
    t_first_delay();
    t_nofix();
    t_busy();
    t_frame();
    printf("test_beacon: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
