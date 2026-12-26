/* drivewin: the drive windows a steady carrier stays out of (drivewin.h). */
#include "drivewin.h"
#include <stddef.h>
#include "eepromcal.h"

static const dwin_row_t rows[] = {
    /* 17 m. At the unit's own 80 m bias (100 percent) this window was gone at 12.0 V; a weaker one from 0.069 or under to
     * 0.081 was left, whose lower end wasn't read. So at 100 percent the guard is off in a place known not to be clean, on
     * purpose: only the bench image has a percentage, and it is there to read that place, which a held drive would hide. To
     * read, and give a row, before 17 m gets any percentage in a release */
    { EEPROMCAL_MODEL_PMR171, 2u, 1u, 18068000u, 18168000u, { 792u, 1089u, 1360u }, 100u, { 0u, 0u, 0u } },
    /* 12 m: never read with more bias, and let go by no supply until the radio's figure is compared with a meter */
    { EEPROMCAL_MODEL_PMR171, 2u, 1u, 24890000u, 24990000u, { 792u, 990u, 0u }, 0u, { 0u, 0u, 0u } },
    /* 10 m over 29.0 MHz, near full power, to the end of the 16-30 MHz filter: the worst line read was at the highest dial
     * read, 29.690 MHz (step 17, 13.8 V). Let go by no supply, never read with more bias */
    { EEPROMCAL_MODEL_PMR171, 2u, 1u, 29000001u, 29999999u, { 1056u, 1760u, 0u }, 0u, { 0u, 0u, 0u } },
};

const dwin_row_t *dwin_row(uint8_t model, uint8_t variant, uint8_t range, uint32_t hz)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model && rows[i].variant == variant && rows[i].range == range
                && hz >= rows[i].from_hz && hz <= rows[i].to_hz)
            return &rows[i];
    return NULL;
}

const dwin_row_t *dwin_nth(uint8_t model, uint8_t variant, uint8_t range, unsigned n)
{
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model && rows[i].variant == variant && rows[i].range == range && n-- == 0u)
            return &rows[i];
    return NULL;
}

dwin_level_t dwin_tones(uint16_t from_hz, uint16_t to_hz)
{
    /* the TX filters' and the sideband's ends take some off; the ALC holds the most at DWIN_L_PATH */
    const int mid = from_hz >= 600u && to_hz <= 2550u, in = from_hz >= 300u && to_hz <= 2800u;
    return (dwin_level_t){ mid ? 1.0f : in ? 0.80f : 0.475f, DWIN_L_PATH };
}

static const dwin_win_t *window(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv)
{
    return supply_10mv >= DWIN_MIN_10MV && r->bias_pct != 0u && bias_pct >= r->bias_pct ? &r->bias : &r->own;
}

int dwin_clear(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv)
{
    const dwin_win_t *w = window(r, bias_pct, supply_10mv);
    return w->hi == 0u || (supply_10mv >= DWIN_MIN_10MV && w->clear_10mv != 0u && supply_10mv > w->clear_10mv);
}

float dwin_factor(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, dwin_level_t l, float f)
{
    if (r == NULL || !(f > 0.0f && f < 1.0f) || !(l.lo > 0.0f && l.hi >= l.lo) || dwin_clear(r, bias_pct, supply_10mv))
        return f;
    const dwin_win_t *w = window(r, bias_pct, supply_10mv);
    /* a step's drive on an edge is the edge */
    if ((uint32_t)(f * l.hi * 10000.0f + 0.5f) <= w->lo || (uint32_t)(f * l.lo * 10000.0f + 0.5f) >= w->hi)
        return f;
    const float e = (float)w->lo / 10000.0f / l.hi;
    return e < f ? e : f;
}

float dwin_drive(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, float drive)
{
    return dwin_factor(r, bias_pct, supply_10mv, (dwin_level_t){ 1.0f, 1.0f }, drive);
}

static int same(float a, float b) { return !(a < b) && !(a > b); }

float dwin_note(dwin_key_t *k, int keyed, int may, float set, float got, float edge, float now)
{
    float out = got;
    if (!keyed) {
        *k = (dwin_key_t){ 0 };
        k->from = set;
    } else {
        /* a call that may not raise the factor (a recall, a move, the same power again) must not raise it later either */
        const float most = same(now, k->put) ? k->from : now;
        k->from = may || set < most ? set : most;
        if (edge < set && got > edge) {         /* inside a window the supply clears: no further in than now */
            const float in = now > edge ? now : edge;
            out = in < got ? in : got;
            k->lifted |= out > edge;
        }
    }
    k->put = out;
    return out;
}

void dwin_read(dwin_key_t *k, uint32_t v10mv)
{
    k->v[k->at] = v10mv > 0xFFFFu ? 0u : (uint16_t)v10mv;
    k->at = (uint8_t)((k->at + 1u) % DWIN_READS);
    if (k->n < DWIN_READS)
        k->n++;
}

uint16_t dwin_supply(const dwin_key_t *k)
{
    uint16_t v = k->v[0];
    if (k->n < DWIN_READS || k->fell)
        return 0u;
    for (unsigned i = 1; i < DWIN_READS; i++)
        if (k->v[i] < v)
            v = k->v[i];
    return v;
}

void dwin_judge(dwin_key_t *k, int clear)
{
    if (k->lifted && !clear)
        k->fell = 1u;
}

float dwin_after(dwin_key_t *k, const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, dwin_level_t l, float set, float now)
{
    if (r == NULL)
        return now;
    /* now too: a cap or a move can hold a factor inside the window under a power set past it */
    const float got = dwin_factor(r, bias_pct, supply_10mv, l, set), here = dwin_factor(r, bias_pct, supply_10mv, l, now);
    const float low = got < here ? got : here;
    if (low < now) {
        k->put = low;
        return low;
    }
    const float top = set < k->from ? set : k->from;
    if (k->fell || !dwin_clear(r, bias_pct, supply_10mv) || !same(now, k->put) || !(top > now))
        return now;
    const float up = now * DWIN_LIFT;
    k->lifted = 1u;
    k->put = up < top ? up : top;
    return k->put;
}
