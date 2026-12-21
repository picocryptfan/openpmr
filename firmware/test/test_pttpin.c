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
        (void)pttpin_panel_step(&p, true, 10, 100);
        CHECK(!pttpin_panel_step(&p, false, 10, 110) && !pttpin_panel_step(&p, false, 10, 120), "bounce: nothing");
        CHECK(!pttpin_panel_held(&p, 120), "bounce: not held");

        /* the scans stop while held: released after PTTPIN_PANEL_STALE_MS, and no new press after */
        pttpin_panel_init(&p);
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
        (void)pttpin_panel_step(&p, true, 10, w);
        (void)pttpin_panel_step(&p, true, 10, w + 10u);
        CHECK(pttpin_panel_step(&p, true, 10, w + 20u) && pttpin_panel_held(&p, w + 20u), "press across the wrap");
        CHECK(pttpin_panel_held(&p, w + 20u + 100u), "held across the wrap");
    }

    if (fails) { printf("test_pttpin: %d failed\n", fails); return 1; }
    printf("test_pttpin: all passed\n");
    return 0;
}
