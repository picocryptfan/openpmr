/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's decoder text glue (pmr171_kbdrx_glue.c): the interrupt's ring, its drops
 * and count, and the main loop's batches (100 ms, 32 characters, a source change, end of line). */
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include KBDG_SRC

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put(uint8_t src, const char *s)
{
    for (; *s; s++) Pmr171KbdRx_Char(src, *s);
}

/* a poll that must give src, flags and text, then marks it sent */
static void want(uint32_t now, uint8_t src, uint8_t flags, const char *text, int line)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    const int r = Pmr171KbdRx_Poll(now, &m);
    const size_t n = strlen(text);
    const int ok = r == 1 && m.type == OP_TEXT && m.u.text.source == src && m.u.text.flags == flags
                   && m.u.text.len == n && memcmp(m.u.text.text, text, n) == 0;
    if (!ok) {
        printf("FAIL line %d: r %d src %u flags %u len %u '%.*s', want '%s'\n", line, r, m.u.text.source,
               m.u.text.flags, m.u.text.len, r == 1 ? (int)m.u.text.len : 0,
               r == 1 ? (const char *)m.u.text.text : "", text);
        fails++;
    }
    if (r == 1) Pmr171KbdRx_Sent();
}
#define WANT(now, src, flags, text) want(now, src, flags, text, __LINE__)

static int none(uint32_t now)
{
    struct oproto_msg m;
    return Pmr171KbdRx_Poll(now, &m) == 0;
}

int main(void)
{
    /* a few characters wait for 100 ms, then go in one message */
    put(KBDRX_CW, "CQ");
    CHECK(none(1000));
    CHECK(none(1099));
    put(KBDRX_CW, " D");
    WANT(1100, KBDRX_CW, 0, "CQ D");
    CHECK(none(1100));

    /* end of line goes at once with flag 0; CR LF is one end */
    put(KBDRX_RTTY, "RYRY\r\nDE");
    WANT(2000, KBDRX_RTTY, 1, "RYRY");
    CHECK(none(2000));
    WANT(2100, KBDRX_RTTY, 0, "DE");
    /* a line end after a batch went by time: an empty TEXT with the flag */
    put(KBDRX_RTTY, "\r");
    WANT(2100, KBDRX_RTTY, 1, "");
    put(KBDRX_RTTY, "\n");
    CHECK(none(2300));

    /* a source change ends a batch */
    put(KBDRX_CW, "X");
    put(KBDRX_PSK, "Y");
    WANT(3000, KBDRX_CW, 0, "X");
    CHECK(none(3000));
    WANT(3100, KBDRX_PSK, 0, "Y");

    /* 32 characters at most a message */
    put(KBDRX_PSK, "0123456789012345678901234567890123456789");
    WANT(4000, KBDRX_PSK, 0, "01234567890123456789012345678901");
    CHECK(none(4000));                       /* the rest waits its 100 ms */
    WANT(4100, KBDRX_PSK, 0, "23456789");

    /* the message stays until it is sent */
    put(KBDRX_CW, "K");
    {
        struct oproto_msg m;
        CHECK(Pmr171KbdRx_Poll(5000, &m) == 0);
        CHECK(Pmr171KbdRx_Poll(5100, &m) == 1);
        CHECK(Pmr171KbdRx_Poll(5200, &m) == 1 && m.u.text.len == 1);
        Pmr171KbdRx_Sent();
        CHECK(none(5300));
    }

    /* control characters go, a byte past ASCII is '?' */
    Pmr171KbdRx_Char(KBDRX_PSK, 'a');
    Pmr171KbdRx_Char(KBDRX_PSK, '\0');
    Pmr171KbdRx_Char(KBDRX_PSK, 7);
    Pmr171KbdRx_Char(KBDRX_PSK, (char)0xE9);
    CHECK(none(6000));
    WANT(6100, KBDRX_PSK, 0, "a?");

    /* a full ring drops and counts: 70 characters with no poll keep the first 64 */
    CHECK(Pmr171KbdRx_Dropped() == 0);
    for (int i = 0; i < 70; i++) Pmr171KbdRx_Char(KBDRX_CW, (char)('A' + i % 26));
    CHECK(Pmr171KbdRx_Dropped() == 6);
    WANT(7000, KBDRX_CW, 0, "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF");
    WANT(7000, KBDRX_CW, 0, "GHIJKLMNOPQRSTUVWXYZABCDEFGHIJKL");
    CHECK(none(7000));                       /* the ring is empty and nothing is waiting */
    Pmr171KbdRx_Char(KBDRX_CW, 'Z');
    CHECK(Pmr171KbdRx_Dropped() == 6);
    CHECK(none(7000));
    WANT(7100, KBDRX_CW, 0, "Z");

    printf("kbdrx glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
