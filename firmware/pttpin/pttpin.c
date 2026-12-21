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

static _Bool is_pin(pttpin_pin_t p, uint16_t exti_pin)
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

unsigned pttpin_edge(pttpin_line_t line, _Bool pressed, const pttpin_mode_t *m)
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

void pttpin_panel_init(pttpin_panel_t *p)
{
    p->down = 0;
    p->raw = 0;
    p->same_ms = 0;
    p->until = 0;
}

_Bool pttpin_panel_step(pttpin_panel_t *p, _Bool raw, uint16_t dt_ms, uint32_t now)
{
    if ((uint8_t)raw != p->raw) {
        p->raw = (uint8_t)raw;
        p->same_ms = 0;              /* a change: the debounce starts again */
    } else {
        p->same_ms = (uint16_t)(p->same_ms > 0xffffu - dt_ms ? 0xffffu : p->same_ms + dt_ms);
    }
    _Bool press = 0;
    if (p->same_ms >= PTTPIN_PANEL_DEBOUNCE_MS && p->raw != p->down) {
        if (p->raw) {
            p->until = now + PTTPIN_PANEL_STALE_MS;   /* before down: the poll never sees an old one */
            p->down = 1;
            press = 1;
        } else {
            p->down = 0;
        }
    }
    if (p->down)
        p->until = now + PTTPIN_PANEL_STALE_MS;       /* this scan saw it */
    return press;
}

_Bool pttpin_panel_held(const pttpin_panel_t *p, uint32_t now)
{
    if (!p->down)
        return 0;
    const uint32_t left = p->until - now;             /* wraps: unsigned on purpose */
    return left != 0u && left <= PTTPIN_PANEL_STALE_MS;
}

_Bool pttpin_release(int64_t *deadline, _Bool held, int64_t now)
{
    if (held) {
        *deadline = PTTPIN_IDLE;            /* a new press cancels the deadline */
        return 0;
    }
    if (*deadline == PTTPIN_IDLE)
        *deadline = now + PTTPIN_RELEASE_TICKS;
    if (*deadline < now) {                  /* the counter passed it */
        *deadline = PTTPIN_IDLE;
        return 1;
    }
    return 0;
}
