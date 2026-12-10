/* SPDX-License-Identifier: GPL-3.0-or-later
 * cwprac: see cwprac.h. */
#include "cwprac.h"

enum { PH_IDLE = 0, PH_MARK, PH_SPACE };
enum { EL_DIT = 1, EL_DAH = 2 };

unsigned cwprac_paddle(bool practice, enum cwprac_line line, bool pressed, bool cw_like, bool straight, bool rx_mode_off)
{
    if (practice || !pressed)
        return 0;   /* practice: the receive keyer alone sounds it, nothing keys */
    if (line == CWPRAC_LINE_DAH)
        return rx_mode_off ? 0 : (CWPRAC_REQ_TX | (cw_like ? CWPRAC_KEYER : 0u));
    if (!cw_like)
        return 0;
    return CWPRAC_KEYER | (straight ? 0u : CWPRAC_REQ_TX);
}

void cwprac_init(struct cwprac *k, enum cwprac_mode mode, unsigned wpm)
{
    if (wpm < 5)
        wpm = 5;
    if (wpm > 60)
        wpm = 60;
    *k = (struct cwprac){ .mode = (uint8_t)mode, .dit_ms = (uint16_t)(1200u / wpm) };
}

static void start(struct cwprac *k, uint8_t el, uint32_t now)
{
    k->phase = PH_MARK;
    k->el = k->last = el;
    k->squeezed = false;
    k->t_end = now + (el == EL_DAH ? 3u : 1u) * k->dit_ms;
}

static bool due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

bool cwprac_step(struct cwprac *k, bool dit, bool dah, uint32_t now_ms)
{
    if (k->mode == CWPRAC_STRAIGHT) {
        k->phase = dah ? PH_MARK : PH_IDLE;
        return dah;
    }
    if (dit && !k->dit_was)
        k->newest = EL_DIT;
    if (dah && !k->dah_was)
        k->newest = EL_DAH;
    k->dit_was = dit;
    k->dah_was = dah;
    if (k->phase != PH_IDLE) {   /* the other paddle is remembered through an element and its space */
        if (dit && k->el == EL_DAH)
            k->dit_mem = true;
        if (dah && k->el == EL_DIT)
            k->dah_mem = true;
        if (dit && dah)
            k->squeezed = true;
    }
    if (k->phase == PH_MARK && due(now_ms, k->t_end)) {
        k->phase = PH_SPACE;
        k->t_end = now_ms + k->dit_ms;
    }
    if (k->phase == PH_SPACE && due(now_ms, k->t_end)) {
        uint8_t next = 0;
        if (k->mode == CWPRAC_IAMBIC_A && k->squeezed && !dit && !dah)
            k->dit_mem = k->dah_mem = false;   /* mode A: a squeeze let go sends no extra element */
        if (k->mode == CWPRAC_ULTIMATE && dit && dah)
            next = k->newest;
        else if (k->last == EL_DIT && (k->dah_mem || dah))
            next = EL_DAH;
        else if (k->last == EL_DAH && (k->dit_mem || dit))
            next = EL_DIT;
        else if (dit)
            next = EL_DIT;
        else if (dah)
            next = EL_DAH;
        k->dit_mem = k->dah_mem = false;
        if (next)
            start(k, next, now_ms);
        else
            k->phase = PH_IDLE;
    }
    if (k->phase == PH_IDLE && (dit || dah))
        start(k, dit ? EL_DIT : EL_DAH, now_ms);
    return k->phase == PH_MARK;
}
