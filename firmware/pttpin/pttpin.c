/* SPDX-License-Identifier: GPL-3.0-or-later
 * pttpin: see pttpin.h.
 */
#include <stddef.h>
#include "pttpin.h"

enum { PA, PB, PC, PD, PE, PF, PG };

/* PMR-171: PG10 the mic PTT (EXTI 10), PC2 the straight-key line (EXTI 2, read
 * with PG10 as "PTT held", requests TX in every key mode) and PB8 the other paddle
 * (EXTI 8, no TX request in KEY mode): docs/reports/tx-static.md.  Which paddle is
 * dit and which is dah in the stock isn't decoded (0x080378ec, 0x08037a8c); PC2
 * takes UHSDR's PTT/dah line, whose straight key it is, PB8 UHSDR's dit. */
static const pttpin_row_t rows[] = {
    { PTTPIN_PMR171, PTTPIN_ANY_VARIANT, { PG, 10 }, { PC, 2 }, { PB, 8 } },
};

const pttpin_row_t *pttpin_row(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model
                && (rows[i].variant == PTTPIN_ANY_VARIANT || rows[i].variant == variant))
            return &rows[i];
    return NULL;
}

static bool is_pin(pttpin_pin_t p, uint16_t exti_pin)
{
    return p.port != PTTPIN_NO_PORT && p.pin < 16u && exti_pin == (uint16_t)(1u << p.pin);
}

pttpin_line_t pttpin_line(const pttpin_row_t *r, uint16_t exti_pin)
{
    if (r == NULL)
        return PTTPIN_LINE_NONE;
    if (is_pin(r->ptt, exti_pin))
        return PTTPIN_LINE_PTT;
    if (is_pin(r->dah, exti_pin))
        return PTTPIN_LINE_DAH;
    if (is_pin(r->dit, exti_pin))
        return PTTPIN_LINE_DIT;
    return PTTPIN_LINE_NONE;
}

unsigned pttpin_edge(pttpin_line_t line, bool pressed, const pttpin_mode_t *m)
{
    if (!pressed || m == NULL)
        return 0u;                          /* a bounce or the rising edge */
    switch (line) {
    case PTTPIN_LINE_PTT:                   /* keys in every mode; in the CW-type modes the
                                               stock starts its keyer too: UHSDR's dah, as its
                                               PTT/dah line does */
        if (m->rx_only)
            return PTTPIN_DO_PRESS;
        return PTTPIN_DO_PRESS | PTTPIN_DO_TX | (m->cw_type ? PTTPIN_DO_DAH : 0u);
    case PTTPIN_LINE_DAH:                   /* the stock: CW-type modes only, TX in every key mode */
        if (!m->cw_type)
            return 0u;
        if (m->rx_only)
            return PTTPIN_DO_PRESS;
        return PTTPIN_DO_PRESS | PTTPIN_DO_TX | PTTPIN_DO_DAH;
    case PTTPIN_LINE_DIT:                   /* CW-type modes only, no TX request in KEY mode */
        if (!m->cw_type)
            return 0u;
        return PTTPIN_DO_PRESS | (m->straight ? 0u : PTTPIN_DO_TX) | PTTPIN_DO_DIT;
    default:
        return 0u;
    }
}

bool pttpin_release(int64_t *deadline, bool held, int64_t now)
{
    if (held) {
        *deadline = PTTPIN_IDLE;            /* a new press cancels the deadline */
        return false;
    }
    if (*deadline == PTTPIN_IDLE)
        *deadline = now + PTTPIN_RELEASE_TICKS;
    if (*deadline < now) {                  /* the counter passed it */
        *deadline = PTTPIN_IDLE;
        return true;
    }
    return false;
}
