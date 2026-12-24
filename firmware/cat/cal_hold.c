/* cat-cal-ram: calibration set over CAT held in RAM only (cal_hold.h). */
#include "cal_hold.h"

static void hold_remove(cal_hold *h, uint8_t i)
{
    h->e[i] = h->e[h->n - 1u];
    h->n--;
}

bool cal_hold_set(cal_hold *h, volatile uint8_t *cell, uint8_t v)
{
    if (!h || !cell || h->viewing)
        return false;
    uint8_t i = 0;
    while (i < h->n && h->e[i].cell != cell)
        i++;
    if (i < h->n && *cell != h->e[i].host) {
        hold_remove(h, i);   /* changed by another path since: its value is the saved one now */
        i = h->n;
    }
    if (i == h->n) {
        if (h->n >= CAL_HOLD_MAX)
            return false;
        h->e[i].cell = cell;
        h->e[i].saved = *cell;
        h->n++;
    }
    h->e[i].host = v;
    *cell = v;
    return true;
}

void cal_hold_view(cal_hold *h, bool saving)
{
    if (!h || saving == h->viewing)
        return;
    for (uint8_t i = h->n; i-- > 0; ) {
        cal_hold_ent *e = &h->e[i];
        if (saving && *e->cell != e->host)
            hold_remove(h, i);
        else
            *e->cell = saving ? e->saved : e->host;
    }
    h->viewing = saving;
}

void cal_hold_drop(cal_hold *h, volatile uint8_t *cell)
{
    if (!h || h->viewing)
        return;
    for (uint8_t i = 0; i < h->n; i++)
        if (h->e[i].cell == cell) {
            hold_remove(h, i);
            return;
        }
}
