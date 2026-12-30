/* wattstab: the built-in power table (wattstab.h). */
#include "wattstab.h"
#include <float.h>
#include <math.h>
#include <stddef.h>

#if defined(PMR171_BOARD) && defined(__arm__)
#define WATTSTAB_BANK2 __attribute__((section(".bank2_ro.wattstab")))
#else
#define WATTSTAB_BANK2
#endif

typedef struct {
    uint8_t pos[WATTSTAB_POINTS];       /* at each figure of wattstab_set_cw; 0 over the band's top */
    uint8_t top_pos;
    uint16_t top_cw;                    /* the band's top, 0.01 W */
    uint8_t read;                       /* 1: read on this range and supply; 0: worked out from other readings */
} wattstab_band_t;

#include "wattstab_data.h"

/* The rows by model, board variant and power range: at 12.0 V and at 13.8 V (the same one twice: one supply). */
#define V_REAL 9.0f             /* a supply figure under this isn't a real one: not known */
#define V_LOW  12.0f
#define V_HIGH 13.8f
static const struct { uint8_t model, variant, range, row[2]; } boards[] = {
    { EEPROMCAL_MODEL_PMR171, 2u, 1u, { 0u, 1u } },
    { EEPROMCAL_MODEL_PMR171, 2u, 0u, { 2u, 2u } },
};

/* The bands the readings are from, by board, whatever the region: 60 m from the first channel's dial to the last one's
 * upper edge, as txpolicy's, with both readings (5.3320 and 5.3585 MHz) in it. */
typedef struct { uint32_t lo, hi; } hz_span_t;
static const hz_span_t pmr171_v2_bands[] = {
    { 1800000u, 2000000u }, { 3500000u, 4000000u }, { 5330500u, 5406500u }, { 7000000u, 7300000u },
    { 10100000u, 10150000u }, { 14000000u, 14350000u }, { 18068000u, 18168000u }, { 21000000u, 21450000u },
    { 24890000u, 24990000u }, { 28000000u, 29700000u },
};
static const struct { uint8_t model, variant, n; const hz_span_t *span; } measured[] = {
    { EEPROMCAL_MODEL_PMR171, 2u, sizeof pmr171_v2_bands / sizeof pmr171_v2_bands[0], pmr171_v2_bands },
};

_Static_assert(sizeof pmr171_v2_bands / sizeof pmr171_v2_bands[0] == WATTSTAB_BANDS, "a span for each of the table's bands, in its order");

/* join-5: a row's points under its top, or 0 for one that isn't a power table (blank flash, a cut write): positions of
 * 0.1 to 25.0 that never fall, and a top between the figures it lies between (so none is left out before it). Nothing is
 * worked out from such a row: a blank one would ask for full drive at any figure */
static unsigned row_points(const wattstab_band_t *b)
{
    unsigned n = 0, last = 1u;
    for (; n < WATTSTAB_POINTS && b->pos[n]; last = b->pos[n++])
        if (b->pos[n] < last)
            return 0;
    return n != 0u && b->top_pos >= last && b->top_pos <= WATTSTAB_POS_MAX * WATTSTAB_UNIT
           && b->top_cw >= wattstab_set_cw[n - 1u] && (n == WATTSTAB_POINTS || b->top_cw <= wattstab_set_cw[n]) ? n : 0u;
}

/* 1 when the band was read on the range, at either supply */
static int row_read(uint8_t model, uint8_t variant, uint8_t range, unsigned band)
{
    for (unsigned i = 0; i < sizeof boards / sizeof boards[0]; i++)
        if (boards[i].model == model && boards[i].variant == variant && boards[i].range == range)
        {
            const wattstab_band_t *a = &wattstab_rows[boards[i].row[0]][band], *b = &wattstab_rows[boards[i].row[1]][band];
            return row_points(a) && row_points(b) && (a->read || b->read);
        }
    return 0;
}

int wattstab_band_at(uint8_t model, uint8_t variant, uint32_t hz)
{
    for (unsigned i = 0; i < sizeof measured / sizeof measured[0]; i++)
        for (unsigned k = 0; measured[i].model == model && measured[i].variant == variant && k < measured[i].n; k++)
            if (hz >= measured[i].span[k].lo && hz <= measured[i].span[k].hi)
                return (int)k;
    return -1;
}

int wattstab_measured(uint8_t model, uint8_t variant, uint8_t range, uint32_t hz)
{
    const int k = wattstab_band_at(model, variant, hz);
    return k >= 0 && row_read(model, variant, range, (unsigned)k);
}

/* Each kind's level at one drive against CW's (docs/reports/tx-power-b.md): SSB's and AM's at their peaks, AM's the
 * drive itself since firmware/amlin makes its envelope. */
static const float level[PWRTAB_KINDS] = {
    [PWRTAB_K_STEADY] = 0.875f, [PWRTAB_K_SSB] = 1.037f, [PWRTAB_K_AM] = 1.0f, [PWRTAB_K_CW] = 1.0f,
    [PWRTAB_K_DIGI] = 1.037f, [PWRTAB_K_TUNE] = 1.037f, [PWRTAB_K_FM] = 0.875f, [PWRTAB_K_FM_TUNE] = 1.037f,
};

float wattstab_level(pwrtab_kind_t kind) { return (unsigned)kind < PWRTAB_KINDS ? level[kind] : 1.0f; }

/* The band's two rows in logs, position and watts, and how far the volts are from the first to the second. */
typedef struct {
    unsigned n[2];
    float p[2][WATTSTAB_POINTS + 1u], w[2][WATTSTAB_POINTS + 1u], t;
    float over_p[2], over_w[2];         /* the most read over the row's end; the end itself where nothing was */
} curve_t;

static int load(wattstab_key_t key, float volts, curve_t *c)
{
    size_t i = 0;
    while (i < sizeof boards / sizeof boards[0]
           && (boards[i].model != key.model || boards[i].variant != key.variant || boards[i].range != key.range))
        i++;
    if (i == sizeof boards / sizeof boards[0] || key.band >= WATTSTAB_BANDS)
        return 0;
    const uint8_t *const rows = boards[i].row;
    for (unsigned r = 0; r < 2u; r++) {
        const wattstab_band_t *b = &wattstab_rows[rows[r]][key.band];
        const unsigned end = row_points(b);
        unsigned n = 0;
        if (end == 0u)
            return 0;               /* no table here: the step kept beside the watts is used */
        for (; n < end; n++) {
            c->p[r][n] = logf((float)b->pos[n] / (float)WATTSTAB_UNIT);
            c->w[r][n] = logf((float)wattstab_set_cw[n] / 100.0f);
        }
        c->p[r][n] = logf((float)b->top_pos / (float)WATTSTAB_UNIT);
        c->w[r][n] = logf((float)b->top_cw / 100.0f);
        c->n[r] = n + 1u;
        c->over_p[r] = c->p[r][n];
        c->over_w[r] = c->w[r][n];
        for (i = 0; i < sizeof wattstab_over / sizeof wattstab_over[0]; i++)
            if (wattstab_over[i].row == rows[r] && wattstab_over[i].band == key.band && wattstab_over[i].pos > b->top_pos
                    && wattstab_over[i].cw > b->top_cw) {
                c->over_p[r] = logf((float)wattstab_over[i].pos / (float)WATTSTAB_UNIT);
                c->over_w[r] = logf((float)wattstab_over[i].cw / 100.0f);
            }
    }
    c->t = !(volts >= V_REAL) || volts > V_HIGH ? 1.0f : volts < V_LOW ? 0.0f : (volts - V_LOW) / (V_HIGH - V_LOW);
    return 1;
}

/* One row's watts at position p, held at both ends: over the top, up to the most read there. */
static float row_at(const curve_t *c, unsigned r, float p)
{
    const float *x = c->p[r], *y = c->w[r];
    unsigned i = 1u;
    if (p <= x[0])
        return y[0];
    const unsigned top = c->n[r] - 1u;
    if (p >= c->over_p[r])
        return c->over_w[r];
    if (p >= x[top])
        return y[top] + (p - x[top]) / (c->over_p[r] - x[top]) * (c->over_w[r] - y[top]);
    while (p > x[i])
        i++;
    return y[i - 1u] + (p - x[i - 1u]) / (x[i] - x[i - 1u]) * (y[i] - y[i - 1u]);
}

/* The band's watts at position p for the volts: between the two rows, so it rises where they do. */
static float curve_at(const curve_t *c, float p)
{
    float a = row_at(c, 0, p);
    return a + c->t * (row_at(c, 1, p) - a);
}

/* The position for w, at or under the top: straight between the two nearest points of either row, where curve_at is. */
static float curve_pos(const curve_t *c, float w)
{
    float lo = c->p[0][0] < c->p[1][0] ? c->p[0][0] : c->p[1][0], hi = c->p[0][c->n[0] - 1u];
    for (unsigned r = 0; r < 2u; r++)
        for (unsigned i = 0; i < c->n[r]; i++) {
            float p = c->p[r][i], y = curve_at(c, p);
            if (y <= w && p > lo)
                lo = p;
            if (y >= w && p < hi)
                hi = p;
        }
    float a = curve_at(c, lo), b = curve_at(c, hi);
    return hi <= lo || b <= a ? lo : lo + (w - a) / (b - a) * (hi - lo);
}

wattstab_drive_t wattstab_drive(wattstab_key_t key, pwrtab_kind_t kind, float volts, float watts)
{
    wattstab_drive_t d = { WATTSTAB_BADARG, 0.0f, 0.0f };
    curve_t c;
    if ((unsigned)kind >= PWRTAB_KINDS || !(watts >= WATTSTAB_MIN_W && watts <= FLT_MAX))
        return d;
    if (!load(key, volts, &c)) {
        d.st = WATTSTAB_NONE;
        return d;
    }
    float w = logf(watts), end = c.p[0][c.n[0] - 1u], held = logf(WATTSTAB_POS_MAX * level[kind]);
    if (held < end)
        end = held;             /* FM at position 25 is under CW's */
    float top = curve_at(&c, end);
    d.st = w > top ? WATTSTAB_MAX : WATTSTAB_OK;
    d.watts = w > top ? expf(top) : watts;
    d.pos = expf(w >= top ? end : curve_pos(&c, w)) / level[kind];
    if (d.pos > WATTSTAB_POS_MAX)
        d.pos = WATTSTAB_POS_MAX;
    return d;
}

float wattstab_watts(wattstab_key_t key, pwrtab_kind_t kind, float volts, float pos)
{
    curve_t c;
    if ((unsigned)kind >= PWRTAB_KINDS || pos != pos || !load(key, volts, &c))
        return -1.0f;
    if (pos <= 0.0f)
        return 0.0f;
    float p = logf((pos < WATTSTAB_POS_MAX ? pos : WATTSTAB_POS_MAX) * level[kind]);
    if (p < curve_pos(&c, logf(WATTSTAB_MIN_W)) - 1e-5f)
        return 0.0f;
    return expf(curve_at(&c, p));
}
