/* Host tests for cwprac: CW practice, the stock's TRAINING (docs/briefs/dead-settings.md, item 2). */
#include <stdio.h>
#include "cwprac.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The marks' lengths in ms, the paddles given by f(t), from t = 0 to end. */
typedef void (*pad_fn)(uint32_t t, bool *dit, bool *dah);
static unsigned marks(enum cwprac_mode m, pad_fn f, uint32_t end, unsigned *out, unsigned max)
{
    struct cwprac k;
    cwprac_init(&k, m, 20);   /* 60 ms a dit */
    unsigned n = 0, len = 0;
    for (uint32_t t = 0; t <= end; t++) {
        bool dit, dah;
        f(t, &dit, &dah);
        if (cwprac_step(&k, dit, dah, t)) {
            len++;
        } else if (len) {
            if (n < max) out[n] = len;
            n++;
            len = 0;
        }
    }
    return n;
}
static void hold_dit(uint32_t t, bool *dit, bool *dah) { (void)t; *dit = true; *dah = false; }
static void hold_dah(uint32_t t, bool *dit, bool *dah) { (void)t; *dit = false; *dah = true; }
static void squeeze(uint32_t t, bool *dit, bool *dah) { (void)t; *dit = true; *dah = true; }
static void tap_both(uint32_t t, bool *dit, bool *dah) { *dit = t < 20; *dah = t >= 10 && t < 20; }
static void dit_then_dah(uint32_t t, bool *dit, bool *dah) { *dit = t < 400; *dah = t >= 30; }
static void tap_dah(uint32_t t, bool *dit, bool *dah) { *dit = t < 20; *dah = t >= 30 && t < 40; }
static void long_dah(uint32_t t, bool *dit, bool *dah) { *dit = false; *dah = t >= 10 && t < 510; }
static void dah_in_dit(uint32_t t, bool *dit, bool *dah) { *dit = t < 20 || (t >= 300 && t < 310); *dah = t >= 30 && t < 280; }   /* 250 ms from 120 on; the dit tapped before 370 */

int main(void)
{
    unsigned m[8], n;

    /* Practice on: no TX request from any paddle, whatever the mode, the line or the rest. */
    for (unsigned i = 0; i < 32; i++)
        for (unsigned line = 0; line < 2; line++)
            CHECK((cwprac_paddle(true, (enum cwprac_line)line, i & 1, i & 2, i & 4, i & 8) & CWPRAC_REQ_TX) == 0,
                  "practice: line %u case %u asked for TX", line, i);
    /* Practice off: UHSDR's handler as it was. */
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DAH, true, true, false, false) == (CWPRAC_REQ_TX | CWPRAC_KEYER), "dah in CW");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DAH, true, false, false, false) == CWPRAC_REQ_TX, "PTT in SSB");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DAH, true, true, false, true) == 0, "receive-only mode keyed");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DIT, true, true, false, false) == (CWPRAC_REQ_TX | CWPRAC_KEYER), "dit in CW");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DIT, true, true, true, false) == CWPRAC_KEYER, "dit, straight key");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DIT, true, false, false, false) == 0, "dit in SSB");
    CHECK(cwprac_paddle(false, CWPRAC_LINE_DIT, false, true, false, false) == 0, "dit released");

    /* Dits and dahs at 20 wpm: 60 and 180 ms, a dit's space between. */
    n = marks(CWPRAC_IAMBIC_B, hold_dit, 599, m, 8);
    CHECK(n == 5 && m[0] == 60 && m[4] == 60, "dits: %u marks, first %u", n, m[0]);
    n = marks(CWPRAC_IAMBIC_B, hold_dah, 959, m, 8);
    CHECK(n == 4 && m[0] == 180 && m[3] == 180, "dahs: %u marks, first %u", n, m[0]);
    /* A squeeze alternates, dit first. */
    n = marks(CWPRAC_IAMBIC_A, squeeze, 959, m, 8);
    CHECK(n >= 4 && m[0] == 60 && m[1] == 180 && m[2] == 60 && m[3] == 180, "squeeze: %u %u %u %u", m[0], m[1], m[2], m[3]);
    /* A squeeze let go in the dit: mode B adds the dah, mode A doesn't. */
    n = marks(CWPRAC_IAMBIC_B, tap_both, 999, m, 8);
    CHECK(n == 2 && m[0] == 60 && m[1] == 180, "mode B: %u marks", n);
    n = marks(CWPRAC_IAMBIC_A, tap_both, 999, m, 8);
    CHECK(n == 1 && m[0] == 60, "mode A: %u marks", n);
    /* A dah tapped in the dit, no squeeze: remembered in both modes. */
    n = marks(CWPRAC_IAMBIC_A, tap_dah, 999, m, 8);
    CHECK(n == 2 && m[1] == 180, "mode A memory: %u marks", n);
    /* Ultimate: the paddle pressed last repeats while both are held. */
    n = marks(CWPRAC_ULTIMATE, dit_then_dah, 599, m, 8);
    CHECK(n >= 2 && m[0] == 60 && m[1] == 180 && (n < 3 || m[2] == 180), "ultimate: %u marks", n);
    /* The bug: dits by the keyer, a dah as long as it's held, whole after the dit it was pressed in. */
    n = marks(CWPRAC_BUG, hold_dit, 599, m, 8);
    CHECK(n == 5 && m[0] == 60 && m[4] == 60, "bug, dits: %u marks, first %u", n, m[0]);
    n = marks(CWPRAC_BUG, long_dah, 999, m, 8);
    CHECK(n == 1 && m[0] >= 499 && m[0] <= 501, "bug, a dah of 500: %u marks, %u", n, m[0]);
    n = marks(CWPRAC_BUG, dah_in_dit, 999, m, 8);
    CHECK(n == 3 && m[0] == 60 && m[1] >= 249 && m[1] <= 251 && m[2] == 60, "bug, a dah in a dit: %u marks, %u %u %u", n, m[0], m[1], m[2]);
    /* The straight key follows the dah line. */
    struct cwprac k;
    cwprac_init(&k, CWPRAC_STRAIGHT, 20);
    CHECK(!cwprac_step(&k, true, false, 0) && cwprac_step(&k, false, true, 1) && !cwprac_step(&k, false, false, 2), "straight key");
    /* Speed held to 5-60 wpm. */
    cwprac_init(&k, CWPRAC_IAMBIC_B, 0);
    CHECK(k.dit_ms == 240, "0 wpm: %u ms", k.dit_ms);
    cwprac_init(&k, CWPRAC_IAMBIC_B, 255);
    CHECK(k.dit_ms == 20, "255 wpm: %u ms", k.dit_ms);

    printf("cwprac: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
