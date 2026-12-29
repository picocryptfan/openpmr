/* wattset: power set in watts or as a saved step (wattset.h). */
#include "wattset.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

uint16_t wattset_pack(uint16_t dw, int built)
{
    return !built ? dw : dw == 0u || dw > WATTSET_MAX_DW ? 0u : (uint16_t)(WATTSET_BUILT | dw);
}

uint16_t wattset_unpack(uint16_t v, uint8_t *built)
{
    const uint16_t dw = v & (uint16_t)~WATTSET_BUILT;
    const int b = (v & WATTSET_BUILT) != 0u;
    const int ok = b ? dw >= 1u && dw <= WATTSET_MAX_DW : dw <= 500u;
    *built = (uint8_t)(b && ok);
    return ok ? dw : 0u;
}

static uint16_t chan_dw(unsigned i)
{
    return (uint16_t)(i < 20u ? i + 1u : i < 36u ? 25u + 5u * (i - 20u) : 110u + 10u * (i - 36u));
}

uint8_t wattset_chan_byte(uint16_t dw)
{
    unsigned i = WATTSET_CHAN_N;
    while (i > 0u && chan_dw(i - 1u) > dw)
        i--;
    return i ? (uint8_t)(WATTSET_CHAN_BIT | (i - 1u)) : 0u;
}

uint16_t wattset_chan_dw(uint8_t byte)
{
    const unsigned i = byte & 0x7Fu;
    return (byte & WATTSET_CHAN_BIT) && i < WATTSET_CHAN_N ? chan_dw(i) : 0u;
}

wattset_link_t wattset_link_pick(int step_sent, uint8_t step, int dw_sent, uint16_t dw, uint8_t told_step, uint16_t told_dw)
{
    if (!step_sent)
        return dw_sent && dw != 0u ? WATTSET_LINK_WATTS : WATTSET_LINK_NONE;
    if (!dw_sent)
        return WATTSET_LINK_STEP;
    if (dw != told_dw)
        return dw != 0u ? WATTSET_LINK_WATTS : WATTSET_LINK_STEP;
    return step != told_step ? WATTSET_LINK_STEP : WATTSET_LINK_NONE;
}

static wattstab_key_t key_of(const wattset_in_t *in, uint8_t slot)
{
    return (wattstab_key_t){ in->model, in->variant, in->range, slot };
}

/* Watts set by this build, and the user's table on slot empty or none there. */
static int no_own(const wattset_in_t *in, uint8_t slot)
{
    if (!in->built || in->set_dw == 0u || !in->t || !in->tab)
        return 0;
    const pwrtab_model_t *m = pwrtab_model(in->model, in->variant);
    const int r = pwrtab_row(m, slot);
    if (in->apart || r < 0 || (unsigned)r >= PWRTAB_ROWS || pwrtab_watts_top_dw(in->model, in->variant, slot) == 0u)
        return 1;
    pwrtab_slot_t c;
    pwrtab_check(m, in->variant, in->tab[r], &c);
    return c.st == PWRTAB_UNMEASURED;
}

static int built_has(const wattset_in_t *in, uint8_t slot)
{
    return !in->apart && pwrtab_row(pwrtab_model(in->model, in->variant), slot) >= 0
           && pwrtab_watts_top_dw(in->model, in->variant, slot) != 0u
           && wattstab_watts(key_of(in, slot), PWRTAB_K_CW, in->volts, 1.0f) >= 0.0f;
}

/* The user's table on slot is empty, and the built-in one has the band. */
static int on_table(const wattset_in_t *in, uint8_t slot)
{
    return no_own(in, slot) && built_has(in, slot);
}

int wattset_on_step(const wattset_in_t *in)
{
    return no_own(in, in->slot) && !built_has(in, in->slot);
}

int wattset_on_table(const wattset_in_t *in)
{
    return on_table(in, in->slot);
}

/* The most built-in watts may ask for: the hold and the watt protection. */
static uint16_t most_dw(const wattset_in_t *in)
{
    const uint16_t h = pwrtab_hold_dw(pwrtab_model(in->model, in->variant), PWRTAB_CURRENT_READ);
    uint16_t m = h != 0u && h < WATTSET_MAX_DW ? h : WATTSET_MAX_DW;
    return in->limit_dw != 0u && in->limit_dw < m ? in->limit_dw : m;
}

uint16_t wattset_pos_dw(const wattset_in_t *in, uint8_t pos)
{
    if (pos == 0u || !wattset_on_table(in))
        return 0u;
    const float p = (float)pos > WATTSTAB_POS_MAX ? WATTSTAB_POS_MAX : (float)pos;
    const float w = wattstab_watts(key_of(in, in->slot), in->kind, in->volts, p) * 10.0f + 0.5f;
    return w < 1.0f ? 1u : (uint16_t)w;
}

uint16_t wattset_step_dw(const wattset_in_t *in, uint8_t pos)
{
    if (pos == 0u || (float)pos > WATTSTAB_POS_MAX || !wattset_on_table(in))
        return 0u;
    if ((float)pos > wattstab_drive(key_of(in, in->slot), in->kind, in->volts, 1000.0f).pos)
        return 0u;      /* over the band's top: more drive than any figure's */
    const float w = ceilf(wattstab_watts(key_of(in, in->slot), in->kind, in->volts, (float)pos) * 10.0f - 0.001f);
    return w > (float)most_dw(in) ? 0u : w < 1.0f ? 1u : (uint16_t)w;
}

/* The built-in table's position on slot for the figure set, never raised: 0.1 W is 0.1 W (question 152). */
static wattstab_drive_t position(const wattset_in_t *in, uint8_t slot, uint16_t most)
{
    const uint16_t dw = in->set_dw > most ? most : in->set_dw;
    return wattstab_drive(key_of(in, slot), in->kind, in->volts, (float)dw / 10.0f);
}

static int refused(pwrtab_drive_t *d, float *f)
{
    d->st = PWRTAB_NOFACTOR;
    d->peak_dw = d->carrier_dw = d->factor = d->step = 0.0f;
    *f = 0.0f;
    return 0;
}

int wattset_tx_factor(const wattset_in_t *in, float *f, pwrtab_drive_t *d)
{
    pwrtab_drive_t scratch;
    if (!d)
        d = &scratch;
    if (!f)
        return 0;
    if (!wattset_on_table(in))
        return pwrtab_tx_factor_held(in->model, in->variant, in->t, in->range, in->tab, in->slot, in->other, in->kind,
                                     in->set_dw, in->step, in->cap, PWRTAB_CURRENT_READ, f, d);
    memset(d, 0, sizeof *d);
    const uint16_t most = most_dw(in);
    const wattstab_drive_t w = position(in, in->slot, most);
    const wattstab_drive_t top = wattstab_drive(key_of(in, in->slot), in->kind, in->volts, 1000.0f);
    const uint8_t mt = pwrtab_kind_top(in->model, in->variant, in->kind);
    const float pos = w.pos > (float)mt ? (float)mt : w.pos;
    float a, b;
    if (!(pos > 0.0f) || !pwrtab_factor_at(in->model, in->variant, in->t, in->slot, in->range, pos, &a))
        return refused(d, f);
    d->factor = a;
    if (in->other != EEPROMCAL_NO_BAND && in->other != in->slot) {  /* between bands: never above the neighbour */
        wattset_in_t o = *in;
        o.slot = in->other;
        o.other = EEPROMCAL_NO_BAND;
        o.cap = 0u;
        if (!wattset_tx_factor(&o, &b, NULL)) {
            o.set_dw = 0u;                      /* its table is refused: its step's, as pwrtab_tx_factor_cap */
            if (!wattset_tx_factor(&o, &b, NULL))
                return refused(d, f);
        }
        if (b < a)
            a = b;
    }
    if (in->cap != 0u) {                        /* a protection's lower step wins */
        wattset_in_t c = *in;
        c.set_dw = 0u;
        c.step = in->cap;
        c.cap = 0u;
        if (!wattset_tx_factor(&c, &b, NULL))
            return refused(d, f);
        d->lower = 1u;
        if (b < a) {
            a = b;
            d->capped = 1u;
        }
    }
    d->st = w.st == WATTSTAB_MAX ? PWRTAB_MAX : PWRTAB_OK;
    d->measured = 1u;
    d->step = pos;
    d->top_step = (uint8_t)ceilf(top.pos);
    d->top_dw = (uint16_t)(top.watts * 10.0f + 0.5f);
    d->peak_dw = w.watts * 10.0f;
    d->carrier_dw = pwrtab_carrier_dw(in->kind, d->peak_dw);
    d->hold_dw = pwrtab_hold_dw(pwrtab_model(in->model, in->variant), PWRTAB_CURRENT_READ);
    d->held = in->set_dw > most;
    d->hold_step = wattstab_drive(key_of(in, in->slot), in->kind, in->volts, (float)most / 10.0f).pos;
    d->mode_top = mt;
    *f = a;
    return 1;
}

uint8_t wattset_step_under(uint8_t model, uint8_t variant, uint8_t range, const eepromcal_hfp_t *t,
                           const uint16_t (*tab)[PWRTAB_POINTS], uint16_t dw)
{
    static const float supply[2] = { 12.0f, 13.8f };
    float p = WATTSTAB_POS_MAX;
    const float watts = (float)(dw < 1u ? 1u : dw) / 10.0f;
    for (uint8_t rg = range > 1u ? 0u : range; rg <= (range > 1u ? 1u : range); rg++)
        for (uint8_t b = 0; b < WATTSTAB_BANDS; b++)
            for (unsigned v = 0; v < 2u; v++) { /* SSB: the kind with the most watts at one drive */
                const wattstab_drive_t w = wattstab_drive((wattstab_key_t){ model, variant, rg, b }, PWRTAB_K_SSB,
                                                          supply[v], watts);
                if (w.st == WATTSTAB_NONE)
                    return 0u;
                if (w.pos < p)      /* a band whose row ends under it, too: its end keys less than p (review-watts-fix 1) */
                    p = w.pos;
            }
    uint8_t s = p < 1.0f ? 1u : (uint8_t)p;
    const pwrtab_model_t *m = pwrtab_model(model, variant);
    if (!t || !tab || !m || range > 1u)
        return s;
    const uint16_t user = dw < m->set_min_dw ? m->set_min_dw : dw;
    for (uint8_t slot = 0; slot < EEPROMCAL_HFP_SLOTS; slot++)
        for (unsigned k = 0; k < PWRTAB_KINDS; k++) {
            pwrtab_drive_t d;
            float f, fs;
            if (pwrtab_row(m, slot) < 0 || pwrtab_watts_top_dw(model, variant, slot) == 0u
                    || !pwrtab_tx_factor_held(model, variant, t, range, tab, slot, EEPROMCAL_NO_BAND, (pwrtab_kind_t)k,
                                              user, s, 0u, PWRTAB_CURRENT_READ, &f, &d) || !d.measured)
                continue;
            while (s > 1u && eepromcal_hfp_factor(model, variant, t, slot, range, s, &fs) && fs > f)
                s--;
        }
    return s;
}

uint16_t wattset_percent_dw(uint8_t percent)
{
    return percent == 0u ? 1u : percent >= 100u ? WATTSET_MAX_DW : (uint16_t)(percent * 2u);
}

uint8_t wattset_dw_percent(uint16_t dw)
{
    return dw >= WATTSET_MAX_DW ? 100u : (uint8_t)(dw / 2u);
}

static const uint8_t stops[] = { 1, 2, 3, 5, 7, 10, 15, 20, 30, 40, 50, 60, 80, 100, 120, 150, 200 };

uint16_t wattset_stop(uint16_t dw, int dir)
{
    for (unsigned k = 0; k < sizeof stops; k++) {
        const uint16_t s = stops[dir > 0 ? k : sizeof stops - 1u - k];
        if (dir > 0 ? s > dw : s < dw)
            return s;
    }
    return 0u;
}

int wattset_stray(uint32_t hz, uint16_t dw)
{
    return hz >= 18068000u && hz <= 18168000u && dw >= 5u && dw <= 30u;
}

wattset_show_t wattset_show_at(wattset_show_t kind, int measured)
{
    return measured ? kind : kind == WATTSET_SHOW_SET ? WATTSET_SHOW_SET_NEAR : kind == WATTSET_SHOW_MOST ? WATTSET_SHOW_MOST_NEAR : kind;
}

uint16_t wattset_shown(wattset_show_t kind, uint16_t dw)
{
    return kind == WATTSET_SHOW_SET || kind == WATTSET_SHOW_SET_NEAR || kind == WATTSET_SHOW_NOTX || dw < 20u ? dw : (uint16_t)((dw + 5u) / 10u * 10u);
}

static const char *watts_txt(uint16_t dw, char *t, unsigned n)
{
    if (dw % 10u) snprintf(t, n, "%u.%u", dw / 10u, dw % 10u);
    else snprintf(t, n, "%u", dw / 10u);
    return t;
}

const char *wattset_text(wattset_show_t kind, uint16_t dw, uint16_t asked, char *out, unsigned n)
{
    char a[8], b[8];
    const char *about = kind == WATTSET_SHOW_ABOUT ? "~" : kind == WATTSET_SHOW_SET_NEAR || kind == WATTSET_SHOW_MOST_NEAR ? "about " : "";
    const char *after = kind == WATTSET_SHOW_MOST || kind == WATTSET_SHOW_MOST_NEAR ? " MAX" : kind == WATTSET_SHOW_NOTX ? ", no TX" : "";
    watts_txt(wattset_shown(kind, dw), a, sizeof a);
    if (kind == WATTSET_SHOW_RANGE) snprintf(out, n, "%s to %sW", watts_txt(asked, b, sizeof b), a);
    else if (asked != 0u) snprintf(out, n, "%s%sW (%s)", about, a, watts_txt(asked, b, sizeof b));
    else snprintf(out, n, "%s%sW%s", about, a, after);
    return out;
}

uint16_t wattset_next(const wattset_in_t *in, int dir)
{
    wattset_in_t n = *in;
    float now, f;
    n.cap = 0u;
    if (dir == 0 || !wattset_tx_factor(&n, &now, NULL))
        return 0u;
    const uint16_t most = most_dw(in);
    for (unsigned k = 0; k < sizeof stops; k++) {
        const uint16_t dw = stops[dir > 0 ? k : sizeof stops - 1u - k];
        if (in->set_dw != 0u ? (dir > 0 ? dw <= in->set_dw : dw >= in->set_dw) : 0)
            continue;
        n.set_dw = dw;
        n.built = 1u;
        /* watts-screen: a band on the user's own table has stops too, from the 1 W its drive takes */
        if (dw > most || wattset_on_step(&n) || (!wattset_on_table(&n) && dw < 10u) || !wattset_tx_factor(&n, &f, NULL))
            continue;
        /* from a step: a real change of drive; from watts a held or topped figure may move without one */
        if (dir > 0 ? (in->set_dw ? f >= now : f > now) : (in->set_dw ? f <= now : f < now))
            return dw;
    }
    return 0u;
}

int wattset_fm10_refused(int fm, uint32_t hz, uint16_t dw)
{
    return fm && hz >= 28000000u && hz < 30000000u && dw != 0u && dw < WATTSET_FM10_MIN_DW;
}
