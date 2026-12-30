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
    {   /* tune-wire: a tune's end words: 4 s, or a key, the dial or a key-up; no other note */
        for (int why = 0; why < 7; why++) for (int words = 0; words < 2; words++) for (unsigned w = 0; w < 2u; w++) {
            const uint32_t t0 = w ? 0xFFFFFC00u : 5000u, hold = words ? 4000u : 1000u;
            uint32_t off = 0;
            if (words) uitime_note_words(&n, t0, why == 6); else uitime_note_show(&n, t0, 1000u);
            for (uint32_t t = 10u; t <= 5000u && !off; t += 10u) {
                const _Bool key = (why == 1 && t == 500u) || (why == 2 && t == 200u), tx = (why == 3 && t >= 500u) || (why == 6 && t < 100u);
                const uint32_t dial = why == 4 && t >= 500u ? 7100100u : why == 5 && t < 300u ? 7100750u : 7100000u;
                uitime_note_pass(&n, t0 + t, key, tx, !(why == 5 && t < 300u), dial);   /* 5: the tune's CW shift, then the user's dial */
                if (uitime_note_due(&n, t0 + t)) off = t;
            }
            CHECK(off == (words && (why == 1 || why == 3 || why == 4) ? 500u : hold));   /* 2: a key too early to be for it */
        }
    }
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

    /* settings saved on change (parity-fix-2) */
    /* fix-349-3: a save asked for: at once when it may run, held while keyed, changed or not, until one goes through */
    {
        uitime_save_t a = {0};
        uitime_save_ask(&a);                                        /* before the first look: a change made at start-up */
        CHECK(!uitime_save_due(&a, 500u, 7u, 0) && a.asked);        /* not in RX: held */
        CHECK(uitime_save_due(&a, 1000u, 7u, 1));
        uitime_save_done(&a, 1000u, 0);                             /* failed: again after the retry time, not each look */
        CHECK(!uitime_save_due(&a, 1500u, 7u, 1) && a.asked);
        CHECK(!uitime_save_due(&a, 1000u + UITIME_SAVE_RETRY_MS - 1u, 7u, 1));
        CHECK(uitime_save_due(&a, 1000u + UITIME_SAVE_RETRY_MS, 7u, 1));
        uitime_save_done(&a, 1000u + UITIME_SAVE_RETRY_MS, 1);
        CHECK(!a.asked && !uitime_save_due(&a, 200000u, 7u, 1));    /* done: the 10 s rule again */
        CHECK(!uitime_save_due(&a, 200500u, 8u, 1) && !uitime_save_due(&a, 201000u, 8u, 1));
        uitime_save_ask(&a);
        CHECK(uitime_save_due(&a, 201500u, 8u, 1));
        uitime_save_t b = {0};
        uitime_save_ask(&b);
        CHECK(uitime_save_due(&b, 500u, 7u, 1));                    /* asked, the first look in RX */
        /* review-next-image L3: asked for and skipped or failed, then the knob turned: no try at each look */
        uitime_save_done(&b, 500u, 0);
        unsigned tries = 0;
        for (uint32_t t = 1000u; t < 500u + UITIME_SAVE_RETRY_MS; t += 500u) tries += uitime_save_due(&b, t, t, 1);
        CHECK(tries == 0);
        CHECK(uitime_save_due(&b, 500u + UITIME_SAVE_RETRY_MS, 9u, 1));
        uitime_save_done(&b, 500u + UITIME_SAVE_RETRY_MS, 1);
        CHECK(!b.asked && b.saved == 9u);
    }
    uitime_save_t sv = {0};
    const uint32_t h0 = uitime_hash(2166136261u, "abc", 3u), h1 = uitime_hash(2166136261u, "abd", 3u);
    CHECK(h0 != h1);
    CHECK(!uitime_save_due(&sv, 500u, h0, 1));                  /* primes: the start-up state is stored */
    CHECK(!uitime_save_due(&sv, 60000u, h0, 1));                /* nothing changed: no save, ever */
    CHECK(!uitime_save_due(&sv, 70000u, h1, 1));                /* changed at 70 s */
    CHECK(!uitime_save_due(&sv, 79990u, h1, 1));                /* not quiet yet */
    CHECK(!uitime_save_due(&sv, 75000u, h0, 1) && !uitime_save_due(&sv, 76000u, h1, 1));   /* changed again at 76 s */
    CHECK(!uitime_save_due(&sv, 85990u, h1, 1));                /* 10 s from the last change, not the first */
    CHECK(!uitime_save_due(&sv, 86000u, h1, 0));                /* TX up: held */
    CHECK(uitime_save_due(&sv, 90000u, h1, 1));                 /* back in RX: saved */
    uitime_save_done(&sv, 90000u, 1);
    CHECK(!uitime_save_due(&sv, 200000u, h1, 1));               /* saved: no repeat */
    CHECK(!uitime_save_due(&sv, 200010u, h0, 1));               /* changed back to the start-up value */
    CHECK(uitime_save_due(&sv, 210010u, h0, 1));                /* differs from what was saved: due */
    uitime_save_done(&sv, 210010u, 0);                          /* the save failed */
    CHECK(!uitime_save_due(&sv, 260000u, h0, 1));               /* retry waits 60 s */
    CHECK(uitime_save_due(&sv, 270010u, h0, 1));
    uitime_save_done(&sv, 270010u, 1);
    CHECK(!uitime_save_due(&sv, 280000u, h1, 1) && !uitime_save_due(&sv, 280010u, h0, 1));   /* changed and back before quiet */
    CHECK(!uitime_save_due(&sv, 300000u, h0, 1));               /* same as saved: no save */
    CHECK(!uitime_save_due(&sv, 0xFFFFF000u, h1, 1));           /* wrap: changed just before it */
    CHECK(uitime_save_due(&sv, 0xFFFFF000u + UITIME_SAVE_QUIET_MS, h1, 1));

    /* knob speed (parity-fix-2): 2 counts a detent, one count a poll at hand speeds */
    CHECK(uitime_enc_speed(1000u / 10u, 1) == 50);      /* 5 detents/s: x1 */
    CHECK(uitime_enc_speed(1000u / 14u, 1) <= 80);      /* 7 detents/s: still x1 */
    CHECK(uitime_enc_speed(1000u / 18u, 1) > 80);       /* 9 detents/s: x10 */
    CHECK(uitime_enc_speed(1000u / 34u, 1) > 160);      /* 17 detents/s: x40 */
    CHECK(uitime_enc_speed(10u, 2) == 500 && uitime_enc_speed(10u, -2) == -500);   /* a spin: capped */
    CHECK(uitime_enc_speed(0u, 1) == 500);              /* no divide by zero */
    CHECK(uitime_enc_speed(1000u / 18u, -1) < -80);     /* the other way */

    /* vfo-keep: the dial across a save and reload. The save puts the live dial, band and mode in the
     * active band's memory (UiConfiguration_SaveEepromValues); the load passes the dial through
     * uitime_dial_load. 20 m's memory holds a general-coverage dial after a move out of the band. */
    {
        struct { uint32_t hz; uint8_t band, mode; } live = { 15000000u, 5u, 1u }, store, back;
        store = live;                                                     /* the save */
        back = store;
        back.hz = uitime_dial_load(store.hz, 0, 1, 14000000u + 40000u);   /* the reload: out of 20 m, tunable */
        CHECK(back.hz == live.hz && back.band == live.band && back.mode == live.mode);
        CHECK(uitime_dial_load(14074000u, 1, 1, 14040000u) == 14074000u);   /* in the band */
        CHECK(uitime_dial_load(14074000u, 1, 0, 14040000u) == 14074000u);   /* in the band, the range unknown */
        CHECK(uitime_dial_load(0xFFFFFFFFu, 0, 0, 14040000u) == 14040000u); /* a cleared memory: the default */
    }

    /* dial-fix: a stored dial loads back unchanged, with the store's version read as older than 2.11.0
     * (radio-check-8 row 3: 7.123 MHz came back as 1 780 750 Hz) */
    {
        const uint32_t x = 7123000u;
        CHECK(uitime_dial_load(uitime_dial_stored(x, 1, UITIME_TIMES4_STORE), 1, 1, 7003000u) == x);
        CHECK(uitime_dial_stored(14003000u, 1, UITIME_TIMES4_STORE) == 14003000u);
        CHECK(uitime_dial_stored(4u * x, 1, 1) == x);       /* UHSDR's own old store */
        CHECK(uitime_dial_stored(x, 0, 1) == x);            /* UHSDR's store from 2.11.0 on */
    }

    printf("uitime: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
