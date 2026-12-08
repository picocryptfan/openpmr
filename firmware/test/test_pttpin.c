/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for pttpin: the model table, which line an EXTI pin is, what a
 * press does per line and mode, and the release hold.
 */
#include <stdbool.h>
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

    if (fails) { printf("test_pttpin: %d failed\n", fails); return 1; }
    printf("test_pttpin: all passed\n");
    return 0;
}
