/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: receive tuning limits (rfp_tune.h).
 */
#include "rfp_tune.h"

#define KHZ(k) ((uint32_t)(k) * 1000u)
#define MHZ(m) ((uint32_t)(m) * 1000000u)

/* Stock dial clamp 100 kHz-2 GHz (docs/reports/tune-limits.md); the PLL plan runs
 * to 2400 MHz and the receive filter tables to 0 Hz, so both cover it. */
const rfp_tune_row_t rfp_tune_rows[] = {
    { 0, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* Q900 */
    { 1, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* HS2 */
    { 2, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* QR20 */
    { 3, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* TBR-119 */
    { 4, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* PMR-119 */
    { 5, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* SJR-188 */
    { 6, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* PMR-171 */
    { 7, RFP_TUNE_ANY_A, KHZ(100), MHZ(2000) }, /* MX-1000 */
};
const unsigned rfp_tune_row_count = sizeof rfp_tune_rows / sizeof rfp_tune_rows[0];

int rfp_tune_limits(uint8_t model, uint8_t a, rfp_tune_limits_t *out)
{
    const rfp_tune_row_t *any = 0;
    rfp_tune_limits_t all = { 0, UINT32_MAX };

    for (unsigned i = 0; i < rfp_tune_row_count; i++) {
        const rfp_tune_row_t *r = &rfp_tune_rows[i];
        if (r->lo_hz > all.lo_hz) all.lo_hz = r->lo_hz;
        if (r->hi_hz < all.hi_hz) all.hi_hz = r->hi_hz;
        if (r->model != model || a > 3u)
            continue;
        if (r->a == a) { out->lo_hz = r->lo_hz; out->hi_hz = r->hi_hz; return 1; }
        if (r->a == RFP_TUNE_ANY_A && !any) any = r;
    }
    if (any) { out->lo_hz = any->lo_hz; out->hi_hz = any->hi_hz; return 1; }
    *out = all;
    return 0;
}

uint32_t rfp_tune_clamp(const rfp_tune_limits_t *l, uint32_t hz)
{
    if (hz < l->lo_hz) return l->lo_hz;
    if (hz > l->hi_hz) return l->hi_hz;
    return hz;
}

uint32_t rfp_tune_step(const rfp_tune_limits_t *l, uint32_t hz, int up, uint32_t amount)
{
    hz = rfp_tune_clamp(l, hz);
    if (up)
        return (l->hi_hz - hz < amount) ? l->hi_hz : hz + amount;
    return (hz - l->lo_hz < amount) ? l->lo_hz : hz - amount;
}

uint32_t rfp_tune_steps(const rfp_tune_limits_t *l, uint32_t hz, int32_t n, uint32_t step)
{
    const uint64_t a = (uint64_t)(n < 0 ? -(int64_t)n : (int64_t)n) * step;
    return rfp_tune_step(l, hz, n > 0, a > UINT32_MAX ? UINT32_MAX : (uint32_t)a);
}
