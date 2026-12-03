/* parity-fix: the note's hold and the audio stall check (uitime.h) */
#include <stdio.h>
#include "uitime.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    uitime_note_t n = {0};
    CHECK(!uitime_note_due(&n, 0u));                 /* none shown */
    uitime_note_show(&n, 1000u, 1000u);
    CHECK(!uitime_note_due(&n, 1010u) && !uitime_note_due(&n, 1999u));
    CHECK(uitime_note_due(&n, 2000u));               /* cleared at 1 s */
    CHECK(!uitime_note_due(&n, 2010u));              /* once only */
    uitime_note_show(&n, 3000u, 1000u);
    uitime_note_show(&n, 3500u, 1000u);              /* a second note restarts the hold */
    CHECK(!uitime_note_due(&n, 4000u) && uitime_note_due(&n, 4500u));
    uitime_note_show(&n, 0xFFFFFE00u, 1000u);        /* across the tick's wrap */
    CHECK(!uitime_note_due(&n, 0xFFFFFFF0u) && !uitime_note_due(&n, 0x100u) && uitime_note_due(&n, 0x1E8u));

    uitime_stall_t s = {0};
    uint32_t t = 0, c = 7, hits = 0;
    for (t = 0; t <= 1000u; t += 10u) { hits += uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS); }
    CHECK(hits == 0u);                               /* never moved: not started, not a stall */
    for (t = 1000u; t < 2000u; t += 10u) { c += (t % 10u) == 0u; CHECK(!uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS)); }
    /* moving every 10 ms: never; now it stops at t = 2000 (last move 1990) */
    hits = 0;
    uint32_t first = 0;
    for (t = 2000u; t <= 2080u; t += 10u) { hits += uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS); }
    CHECK(hits == 0u);                               /* 90 ms still: not yet */
    for (t = 2090u; t <= 2200u && first == 0u; t += 10u) { if (uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS)) { first = t; } }
    CHECK(first == 2090u);                           /* 100 ms after its last move */
    hits = 0;
    for (t = 2100u; t <= 3090u; t += 10u) { hits += uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS); }
    CHECK(hits == 2u);                               /* then every 500 ms: 2590 and 3090 */
    c++;                                             /* moves again: re-armed, quiet */
    hits = 0;
    for (t = 3100u; t <= 3180u; t += 10u) { hits += uitime_stall(&s, t, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS); }
    CHECK(hits == 0u);
    CHECK(uitime_stall(&s, 3200u, c, UITIME_STALL_MS, UITIME_STALL_RETRY_MS));   /* still 100 ms after 3100 */

    printf("uitime: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
