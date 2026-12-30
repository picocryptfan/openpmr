/* See relaytry.h. */
#include <stdbool.h>
#include "relaytry.h"
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void end(relaytry_t *t, uint8_t why)
{
    t->on = 0;
    t->ending = 1;
    t->why = why;
}

int rt_ask(relaytry_t *t, const uint8_t p[RT_LEN], uint32_t now, bool idle, uint32_t bypass)
{
    const uint8_t flags = p[0];
    const uint16_t n = (uint16_t)(p[2] | p[3] << 8);
    const uint32_t in = rd32(p + 4), out = rd32(p + 8);
    if ((flags & ~(RT_F_HOLD | RT_F_DRIVE)) || p[1] || n > RT_TIMES || (in | out) >> 20)
        return RT_BAD;
    if (!(flags & RT_F_HOLD)) {
        if (t->on)
            end(t, RT_ASKED);
        return RT_OK;
    }
    const uint8_t drive = (flags & RT_F_DRIVE) != 0;
    if (drive && (n || !(in >> 4 & 0xFFu)))   /* only a coil's relay, and only held */
        return RT_BAD;
    if (!t->on) {
        if (!idle || t->ending)
            return RT_BUSY;
        memset(t, 0, sizeof *t);
        t->on = 1;
        t->born = now;
        t->bypass = bypass;
    } else if (in == t->in && out == t->out && n == t->n && drive == t->drive) {
        t->fed = now;
        return RT_OK;
    }
    t->fed = now;
    t->in = in;
    t->out = out;
    t->n = n;
    t->drive = drive;
    if (t->driven == 2)
        t->driven = 0;   /* one that is driven now is let go by rt_drive first */
    t->half = 0;
    t->done = 0;
    return RT_OK;
}

bool rt_tick(relaytry_t *t, uint32_t now, bool taken, bool quiet)
{
    if (!t->on) {
        if (t->ending == 1) {   /* ended by rt_ask, between two ticks */
            t->ending = 2;
            return true;
        }
        if (t->ending && quiet && !t->driven)
            t->ending = 0;
        return false;
    }
    if (taken)
        end(t, RT_TAKEN);
    else if (now - t->born >= RT_MOST_MS)
        end(t, RT_TIME);
    else if (now - t->fed >= RT_LEASE_MS)
        end(t, RT_LOST);
    if (!t->on) {
        t->ending = 2;
        return true;
    }
    if (t->n && quiet && t->done < t->n) {
        if (t->half)
            t->done++;
        if (t->done < t->n)
            t->half ^= 1u;
    }
    return false;
}

uint32_t rt_want(const relaytry_t *t) { return !t->on ? t->bypass : t->half ? t->out : t->in; }

int rt_drive(relaytry_t *t, uint32_t now, bool quiet)
{
    if (t->driven == 1) {
        if (t->on && t->drive && now - t->drove < RT_DRIVE_MS)
            return 0;
        t->driven = t->on && t->drive ? 2u : 0u;
        return -1;
    }
    if (!t->on || !t->drive || t->driven || !quiet)
        return 0;
    t->driven = 1;
    t->drove = now;
    return 1;
}

bool rt_blocks(const relaytry_t *t) { return t->on || t->ending || t->driven == 1; }

void rt_answer(const relaytry_t *t, uint32_t now, bool quiet, uint32_t latched, uint8_t failed, uint8_t out[RT_LEN])
{
    const uint32_t gone = now - t->born, left = t->on && gone < RT_MOST_MS ? (RT_MOST_MS - gone) / 10u : 0u;
    out[0] = t->on ? quiet && latched == rt_want(t) && (!t->n || t->done >= t->n) ? RT_IN : RT_MOVING
                   : t->ending ? RT_ENDING : RT_OFF;
    out[1] = t->why;
    out[2] = (uint8_t)t->done;
    out[3] = (uint8_t)(t->done >> 8);
    for (unsigned i = 0; i < 4u; i++)
        out[4 + i] = (uint8_t)(latched >> 8 * i);
    out[8] = (uint8_t)left;
    out[9] = (uint8_t)(left >> 8);
    out[10] = t->driven;
    out[11] = failed;
}
