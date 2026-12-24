/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for pttpin: the model table, which line an EXTI pin is, what a
 * press does per line and mode, the release hold, and the front panel's PTT key.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "pttpin.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The panel PTT seen released for the debounce time by scans 10 ms apart, ending 10 ms before t */
static void panel_up(pttpin_panel_t *p, uint32_t t)
{
    (void)pttpin_panel_step(p, false, 10, t - 30u);
    (void)pttpin_panel_step(p, false, 10, t - 20u);
    (void)pttpin_panel_step(p, false, 10, t - 10u);
}

int main(void)
{
    const pttpin_row_t *r = pttpin_row(PTTPIN_PMR171, 2);
    CHECK(r != NULL, "PMR-171 row, any variant");
    CHECK(pttpin_row(5, 0) == NULL, "no row for another model");
    CHECK(r && r->ptt.port == 6 && r->ptt.pin == 10, "PTT is PG10");
    CHECK(r && r->dah.port == 2 && r->dah.pin == 2, "PC2 the straight-key line");
    CHECK(r && r->dit.port == 1 && r->dit.pin == 8, "PB8 the other paddle");
    CHECK(pttpin_line(r, 1u << 10) == PTTPIN_LINE_PTT, "line 10");
    CHECK(pttpin_line(r, 1u << 2) == PTTPIN_LINE_DAH, "line 2");
    CHECK(pttpin_line(r, 1u << 8) == PTTPIN_LINE_DIT, "line 8");
    CHECK(pttpin_line(r, 1u << 0) == PTTPIN_LINE_NONE, "UHSDR's PE0 isn't a key line here");
    CHECK(pttpin_line(NULL, 1u << 10) == PTTPIN_LINE_NONE, "no row: nothing");

    const pttpin_mode_t ssb = { false, false, false }, cw = { true, false, false },
                        key = { true, true, false }, rxo = { false, false, true };
    CHECK(pttpin_edge(PTTPIN_LINE_PTT, true, &ssb) == (PTTPIN_DO_PRESS | PTTPIN_DO_TX), "PTT in SSB keys");
    CHECK(pttpin_edge(PTTPIN_LINE_PTT, false, &ssb) == 0u, "PTT read up: nothing");
    CHECK(pttpin_edge(PTTPIN_LINE_PTT, true, &rxo) == PTTPIN_DO_PRESS, "RX-only mode: no TX request");
    CHECK(pttpin_edge(PTTPIN_LINE_PTT, true, &cw) == (PTTPIN_DO_PRESS | PTTPIN_DO_TX | PTTPIN_DO_DAH), "PTT in CW");
    CHECK(pttpin_edge(PTTPIN_LINE_DAH, true, &ssb) == 0u, "PC2 outside CW: nothing (stock)");
    CHECK(pttpin_edge(PTTPIN_LINE_DIT, true, &ssb) == 0u, "PB8 outside CW: nothing (stock)");
    CHECK(pttpin_edge(PTTPIN_LINE_DAH, true, &key) == (PTTPIN_DO_PRESS | PTTPIN_DO_TX | PTTPIN_DO_DAH), "PC2 keys in KEY mode");
    CHECK(pttpin_edge(PTTPIN_LINE_DIT, true, &key) == (PTTPIN_DO_PRESS | PTTPIN_DO_DIT), "PB8 in KEY mode: no TX request");
    CHECK(pttpin_edge(PTTPIN_LINE_DIT, true, &cw) == (PTTPIN_DO_PRESS | PTTPIN_DO_TX | PTTPIN_DO_DIT), "PB8 in iambic");
    CHECK(pttpin_edge(PTTPIN_LINE_NONE, true, &cw) == 0u, "no line");

    /* the hold: released at tick 100, deadline 103, TX ends once the clock passes it */
    int64_t d = PTTPIN_IDLE;
    CHECK(!pttpin_release(&d, true, 99), "held");
    CHECK(!pttpin_release(&d, false, 100) && d == 100 + PTTPIN_RELEASE_TICKS, "deadline set");
    CHECK(!pttpin_release(&d, false, 103), "not past the hold yet");
    CHECK(pttpin_release(&d, false, 104) && d == PTTPIN_IDLE, "past the hold: unkey");
    d = PTTPIN_IDLE;
    (void)pttpin_release(&d, false, 200);
    CHECK(!pttpin_release(&d, true, 202) && d == PTTPIN_IDLE, "a new press cancels");
    CHECK(!pttpin_release(&d, false, 204) && !pttpin_release(&d, false, 207), "the hold starts again");
    CHECK(pttpin_release(&d, false, 208), "then ends");

    /* The front panel's PTT key (code 30): pressed keys as the mic PTT, released unkeys */
    {
        pttpin_panel_t p;
        pttpin_panel_init(&p);
        CHECK(!pttpin_panel_held(&p, 0) && !pttpin_panel_held(&p, 5000), "up at start");
        panel_up(&p, 1000);                         /* seen released first (round 2) */
        CHECK(!pttpin_panel_step(&p, true, 10, 1000), "down: the debounce starts");
        CHECK(!pttpin_panel_step(&p, true, 10, 1010) && !pttpin_panel_held(&p, 1010), "10 ms: not yet");
        CHECK(pttpin_panel_step(&p, true, 10, 1020), "20 ms: the press");
        CHECK(pttpin_panel_held(&p, 1020), "held from the press");
        /* the press asks for TX through the mic PTT's own line, so every mode and the
           RX-only refusal follow the mic's rows above: the glue calls pttpin_edge(PTTPIN_LINE_PTT) */
        CHECK(pttpin_edge(PTTPIN_LINE_PTT, true, &ssb) == (PTTPIN_DO_PRESS | PTTPIN_DO_TX), "panel PTT in SSB: the TX request");
        CHECK(pttpin_edge(PTTPIN_LINE_PTT, true, &rxo) == PTTPIN_DO_PRESS, "panel PTT, RX-only mode: no TX request");
        int64_t dl = PTTPIN_IDLE;
        uint32_t t = 1020;
        for (int i = 0; i < 300; i++) {             /* 3 s held, scanned every 10 ms */
            t += 10;
            CHECK(!pttpin_panel_step(&p, true, 10, t), "held: one press only (scan %d)", i);
            CHECK(!pttpin_release(&dl, pttpin_panel_held(&p, t), t / 10), "held: TX stays (scan %d)", i);
        }
        /* released: the debounce, then the mic's release hold, then TX ends */
        t += 10;
        CHECK(!pttpin_panel_step(&p, false, 10, t) && pttpin_panel_held(&p, t), "up: debounce");
        t += 10;
        (void)pttpin_panel_step(&p, false, 10, t);
        t += 10;
        (void)pttpin_panel_step(&p, false, 10, t);
        CHECK(!pttpin_panel_held(&p, t), "up after the debounce: released");
        int ended = 0;
        for (int i = 0; i < 6 && !ended; i++, t += 10)
            ended = pttpin_release(&dl, pttpin_panel_held(&p, t), t / 10);
        CHECK(ended, "release: TX ends within the hold");

        /* a 10 ms bounce: no press */
        pttpin_panel_init(&p);
        panel_up(&p, 100);
        (void)pttpin_panel_step(&p, true, 10, 100);
        CHECK(!pttpin_panel_step(&p, false, 10, 110) && !pttpin_panel_step(&p, false, 10, 120), "bounce: nothing");
        CHECK(!pttpin_panel_held(&p, 120), "bounce: not held");

        /* the scans stop while held: released after PTTPIN_PANEL_STALE_MS, and no new press after */
        pttpin_panel_init(&p);
        panel_up(&p, 2000);
        (void)pttpin_panel_step(&p, true, 10, 2000);
        (void)pttpin_panel_step(&p, true, 10, 2010);
        CHECK(pttpin_panel_step(&p, true, 10, 2020), "press");
        CHECK(pttpin_panel_held(&p, 2020 + PTTPIN_PANEL_STALE_MS - 1), "held just inside the stale time");
        CHECK(!pttpin_panel_held(&p, 2020 + PTTPIN_PANEL_STALE_MS), "no scan for the stale time: released");
        CHECK(!pttpin_panel_held(&p, 2020 + 100000), "long after: released");
        CHECK(!pttpin_panel_step(&p, true, 1000, 3020), "scans back, key still down: no new press");
        CHECK(pttpin_panel_held(&p, 3020), "but held again, as the mic PTT's level is");

        /* the ms clock wraps while held */
        pttpin_panel_init(&p);
        const uint32_t w = 0xffffffffu - 15u;
        panel_up(&p, w);
        (void)pttpin_panel_step(&p, true, 10, w);
        (void)pttpin_panel_step(&p, true, 10, w + 10u);
        CHECK(pttpin_panel_step(&p, true, 10, w + 20u) && pttpin_panel_held(&p, w + 20u), "press across the wrap");
        CHECK(pttpin_panel_held(&p, w + 20u + 100u), "held across the wrap");

        /* Round 2 (Aram's review of #213): released first.  Held from power-on: 10 s of scans
           give no press and no held level, so neither the TX request nor the release poll,
           the CW key or any other "PTT held" reader sees it */
        pttpin_panel_init(&p);
        t = 0;
        for (int i = 0; i < 1000; i++) {
            t += 10;
            CHECK(!pttpin_panel_step(&p, true, 10, t), "held from power-on: no press (scan %d)", i);
            CHECK(!pttpin_panel_held(&p, t), "held from power-on: not held (scan %d)", i);
        }
        /* a release shorter than the debounce (a bounce) does not count as let go */
        t += 10;
        CHECK(!pttpin_panel_step(&p, false, 10, t), "bounce up while held from power-on: nothing");
        for (int i = 0; i < 10; i++) {
            t += 10;
            CHECK(!pttpin_panel_step(&p, true, 10, t) && !pttpin_panel_held(&p, t), "down again after the bounce: nothing (scan %d)", i);
        }
        /* let go for the debounce time, then pressed: that press keys */
        t += 10; (void)pttpin_panel_step(&p, false, 10, t);
        t += 10; (void)pttpin_panel_step(&p, false, 10, t);
        t += 10; CHECK(!pttpin_panel_step(&p, false, 10, t) && !pttpin_panel_held(&p, t), "let go: nothing to release");
        t += 10; (void)pttpin_panel_step(&p, true, 10, t);
        t += 10; (void)pttpin_panel_step(&p, true, 10, t);
        t += 10; CHECK(pttpin_panel_step(&p, true, 10, t) && pttpin_panel_held(&p, t), "let go then pressed: the press");

        /* a gap in the scans while released, the key down when they come back (pressed in the
           gap, or a stuck read): not known, so nothing until let go */
        pttpin_panel_init(&p);
        panel_up(&p, 5000);
        t = 5000 + 1000;
        CHECK(!pttpin_panel_step(&p, true, 1000, t), "down after a gap: no press");
        for (int i = 0; i < 300; i++) {
            t += 10;
            CHECK(!pttpin_panel_step(&p, true, 10, t) && !pttpin_panel_held(&p, t), "down after a gap: nothing (scan %d)", i);
        }
        /* the gap at the stale time exactly counts; one just under it does not */
        pttpin_panel_init(&p);
        panel_up(&p, 9000);
        CHECK(!pttpin_panel_step(&p, true, PTTPIN_PANEL_STALE_MS, 9000 + PTTPIN_PANEL_STALE_MS), "stale-time gap: down");
        CHECK(!pttpin_panel_step(&p, true, 10, 9310) && !pttpin_panel_step(&p, true, 10, 9320), "stale-time gap: no press");
        pttpin_panel_init(&p);
        panel_up(&p, 9000);
        (void)pttpin_panel_step(&p, true, PTTPIN_PANEL_STALE_MS - 1u, 9000 + PTTPIN_PANEL_STALE_MS - 1u);
        (void)pttpin_panel_step(&p, true, 10, 9309);
        CHECK(pttpin_panel_step(&p, true, 10, 9319), "gap under the stale time: the press counts");

        /* the scans stop while held and come back with the key still down: no press on the
           recovery, and none until it is let go and pressed again */
        pttpin_panel_init(&p);
        panel_up(&p, 20000);
        (void)pttpin_panel_step(&p, true, 10, 20000);
        (void)pttpin_panel_step(&p, true, 10, 20010);
        CHECK(pttpin_panel_step(&p, true, 10, 20020), "press before the gap");
        t = 20020 + 1000;
        CHECK(!pttpin_panel_step(&p, true, 1000, t), "recovery, still down: no press");
        for (int i = 0; i < 300; i++) {
            t += 10;
            CHECK(!pttpin_panel_step(&p, true, 10, t), "recovery, still down: no press (scan %d)", i);
        }
        t += 10; (void)pttpin_panel_step(&p, false, 10, t);
        t += 10; (void)pttpin_panel_step(&p, false, 10, t);
        t += 10; CHECK(!pttpin_panel_step(&p, false, 10, t) && !pttpin_panel_held(&p, t), "let go after the recovery");
        t += 10; (void)pttpin_panel_step(&p, true, 10, t);
        t += 10; (void)pttpin_panel_step(&p, true, 10, t);
        t += 10; CHECK(pttpin_panel_step(&p, true, 10, t), "pressed again after the recovery: the press");

        /* a press from in a gap: told once, as late, and never held; not one held since power-on or since before the gap */
        for (int how = 0; how < 4; how++) {
            pttpin_panel_init(&p);
            t = 30000;
            if (how != 1) panel_up(&p, t);
            CHECK(how == 1 || p.up_ms == t - 10u, "the last scan that saw it up (%u)", (unsigned)p.up_ms);
            if (how == 2) { (void)pttpin_panel_step(&p, true, 10, t); (void)pttpin_panel_step(&p, true, 10, t + 10u); (void)pttpin_panel_step(&p, true, 10, t + 20u); }
            t += 1020;
            if (how == 3) pttpin_panel_gap(&p);
            int late = 0;
            for (int i = 0; i < 100; i++, t += 10) {
                CHECK(!pttpin_panel_step(&p, true, i || how == 3 ? 10 : 1000, t), "gap %d: no press", how);
                if (pttpin_panel_late(&p)) { late++; CHECK(i == 2, "gap %d: late after the debounce (scan %d)", how, i); if (how == 3) pttpin_panel_stops(&p, t); }
                CHECK(how == 2 || !pttpin_panel_held(&p, t), "gap %d: not held", how);
                CHECK(pttpin_panel_stopping(&p, t) == (how == 3 && late), "gap %d: stopping once told so", how);
            }
            CHECK(late == (how == 0 || how == 3), "gap %d: late %d times", how, late);
            for (int i = 0; i < 3; i++, t += 10) (void)pttpin_panel_step(&p, false, 10, t);
            CHECK(!pttpin_panel_stopping(&p, t) && !pttpin_panel_held(&p, t), "gap %d: let go", how);
            for (int i = 0; i < 2; i++, t += 10) (void)pttpin_panel_step(&p, true, 10, t);
            CHECK(pttpin_panel_step(&p, true, 10, t) && !pttpin_panel_late(&p), "gap %d: pressed again: the press", how);
            pttpin_panel_stops(&p, t);
            CHECK(!pttpin_panel_held(&p, t) && pttpin_panel_stopping(&p, t), "a press that stopped a send isn't held");
            CHECK(!pttpin_panel_step(&p, true, 1000, t + 1000u) && !pttpin_panel_held(&p, t + 1000u) && !pttpin_panel_late(&p), "nor after a gap");
        }
    }

    if (fails) { printf("test_pttpin: %d failed\n", fails); return 1; }
    printf("test_pttpin: all passed\n");
    return 0;
}
