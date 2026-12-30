/* SPDX-License-Identifier: GPL-3.0-or-later
 * spipll: the receive LO on SPI4 (see spipll.h). Integer arithmetic throughout.
 */
#include "spipll.h"

#define MHZ 1000000u

/* PMR-171 ranges: bounds, path and ratio from the stock's range table, our form. */
static const spipll_range_t pmr171_ranges[] = {
    {    0u * MHZ,   12u * MHZ,  1, 16, 1 },
    {   12u * MHZ,   30u * MHZ,  1, 16, 1 },
    {   30u * MHZ,   64u * MHZ,  1, 16, 1 },
    {   64u * MHZ,  108u * MHZ,  2, 32, 0 },
    {  108u * MHZ,  250u * MHZ,  4, 16, 0 },
    {  250u * MHZ,  330u * MHZ,  4, 16, 0 },
    {  330u * MHZ,  960u * MHZ,  8,  4, 0 },
    {  960u * MHZ, 2400u * MHZ, 16,  2, 0 },
};

const spipll_plan_t spipll_plan_pmr171 = {
    pmr171_ranges, sizeof pmr171_ranges / sizeof pmr171_ranges[0],
    88u * MHZ, 132u * MHZ, 10000u
};

static unsigned path_code(const spipll_range_t *r)
{
    unsigned c = 2;
    if (r->path == 1)
    {
        return r->hf ? 1u : 0u;
    }
    for (unsigned p = 2; p < r->path && c < 5; p <<= 1)
    {
        c++;
    }
    return c;
}

uint32_t spipll_r1(unsigned g, unsigned code)
{
    unsigned f10 = 0, f14 = 0, f18 = 0, gain;
    uint32_t w = SPIPLL_R1_BASE;

    if (g > SPIPLL_GAIN_MAX)
    {
        g = SPIPLL_GAIN_MAX;
    }
    if (g > 42)
    {
        gain = SPIPLL_GAIN_MAX - g;
    }
    else if (g > 18)
    {
        f10 = 1; f14 = 3; gain = 78 - g;
    }
    else
    {
        f10 = 1; f14 = 3; f18 = 1; gain = 59 - g;
    }
    w |= (uint32_t)gain << 4;
    if (code == 0)
    {
        w |= (uint32_t)(f14 & 3u) << 10;
    }
    else if (code == 1)
    {
        w |= f14 ? 0xc00u : 0u;
    }
    w |= (uint32_t)f18 << 12;
    if (code > 1)
    {
        w |= (uint32_t)f10 << 13;
    }
    return w;
}

int32_t spipll_user_hz(uint32_t hz, int32_t tenths)
{
    const int64_t c = tenths > SPIPLL_USER_MAX ? SPIPLL_USER_MAX : tenths < -SPIPLL_USER_MAX ? -SPIPLL_USER_MAX : tenths;
    const int64_t v = (int64_t)hz * c;
    return (int32_t)((v + (v < 0 ? -5000000 : 5000000)) / 10000000);
}

spipll_result_t spipll_tune(const spipll_plan_t *p, uint32_t hz, unsigned g, spipll_words_t *out)
{
    return spipll_tune_by(p, hz, 0, g, out);
}

spipll_result_t spipll_tune_by(const spipll_plan_t *p, uint32_t hz, int32_t by, unsigned g, spipll_words_t *out)
{
    const spipll_range_t *r = 0;

    out->n = 0;
    for (unsigned i = 0; i < p->n; i++)
    {
        if (hz >= p->ranges[i].lo_hz && hz < p->ranges[i].hi_hz)
        {
            r = &p->ranges[i];
        }
    }
    if (r == 0)
    {
        return SPIPLL_REFUSED;
    }

    uint64_t unit = (uint64_t)p->step_hz * r->ratio;     /* VCO Hz per NUM count */
    if (unit == 0 || p->ref_hz % unit != 0)
    {
        return SPIPLL_BAD_PLAN;
    }
    uint64_t den = p->ref_hz / unit;
    uint64_t scale = (den + 4094u) / 4095u;               /* DEN must fit 12 bits */
    if (den % scale != 0)
    {
        return SPIPLL_BAD_PLAN;
    }
    den /= scale;
    unit *= scale;

    uint64_t lo = (uint64_t)((int64_t)hz + by) + (r->hf ? p->if_hz : 0u);
    uint64_t vco = lo * r->ratio;
    uint64_t n = vco / p->ref_hz;
    uint64_t rest = vco % p->ref_hz;
    uint64_t num = rest / unit;
    uint64_t frac2 = ((rest % unit) * 4096u + unit / 2u) / unit;
    if (frac2 == 4096u)
    {
        frac2 = 0;
        num++;
    }
    if (num == den)
    {
        num = 0;
        n++;
    }
    if (n > 63u)
    {
        return SPIPLL_REFUSED;
    }

    out->w[0] = ((uint32_t)r->path << 4) | (r->hf ? (1u << 9) | (1u << 11) : 0u)
                | 0x3400u | 0x20000u;
    out->w[1] = 0x280005u | (uint32_t)(den << 4);
    out->w[2] = 2u | (uint32_t)(num << 4) | (uint32_t)(n << 16);
    out->w[3] = 3u | (uint32_t)(frac2 << 4);
    out->w[4] = spipll_r1(g, path_code(r));
    out->w[5] = SPIPLL_R6_FIXED;
    out->n = SPIPLL_TUNE_WORDS;
    return SPIPLL_OK;
}
