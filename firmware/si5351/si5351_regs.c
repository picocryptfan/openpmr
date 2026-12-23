/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Si5351 registers our start leaves out (si5351_regs.h). */
#include "si5351_regs.h"

/* The stock writes none of these at its start but 183, to 0x80: 8 pF where the power-on value is
 * 10 pF. Ours has always run on what the chip holds, so the power-on value keeps today's
 * frequency; the stock's would move it (docs/hardware-reference.md, Si5351).
 * Read only, never written: 0 and 1 (status), 19-21, 25 and 66-92 (outputs this part hasn't got),
 * 26-33 and 58-65 (PLL A and MS2: written at each key-up), 150-164 (spread and VCXO parameters:
 * no reset value printed), and every register AN619 doesn't name. */
const si5351_rest_t si5351_rest[SI5351_REST_N] = {
    {   2, 0xF8, 0x00, SI5351_SRC_POWER_ON },   /* interrupt masks */
    {   9, 0xFF, 0x00, SI5351_SRC_POWER_ON },   /* the OEB pin's masks */
    {  15, 0xCC, 0x00, SI5351_SRC_POWER_ON },   /* both PLLs from the crystal, CLKIN / 1 */
    {  22, 0x40, 0x00, SI5351_SRC_POWER_ON },   /* FBA_INT: PLL A's feedback fractional */
    {  23, 0x40, 0x00, SI5351_SRC_POWER_ON },   /* FBB_INT: PLL B's */
    {  24, 0x3F, 0x00, SI5351_SRC_POWER_ON },   /* CLK0-CLK2 low when disabled */
    { 149, 0x80, 0x00, SI5351_SRC_AN619 },      /* SSC_EN 0: no spread spectrum (PLL A only) */
    { 165, 0xFF, 0x00, SI5351_SRC_POWER_ON },   /* CLK0's phase; bit 7: only write 0 */
    { 166, 0xFF, 0x00, SI5351_SRC_POWER_ON },   /* CLK1's */
    { 167, 0xFF, 0x00, SI5351_SRC_POWER_ON },   /* CLK2's */
    { 183, 0xC0, 0xC0, SI5351_SRC_POWER_ON },   /* the crystal's load, 10 pF */
    { 187, 0xD0, 0xD0, SI5351_SRC_AN619 },      /* the three fanouts: "set this bit to 1b" */
};

uint8_t si5351_readback_mask(uint8_t reg)
{
    switch (reg) {
    case 3:   return 0x07;           /* the three outputs this part has */
    case 28:
    case 36:  return 0x03;           /* the rest reserved */
    case 44:
    case 52:
    case 60:  return 0x7F;
    case 177: return 0x00;           /* self-clearing */
    default:  return 0xFF;
    }
}

static void count(si5351_result_t *r, uint8_t reg, unsigned tries, int ok)
{
    r->writes++;
    if (tries > 1) {
        const unsigned n = r->retries + tries - 1;
        r->retries = (uint8_t)(n > 255 ? 255 : n);
    }
    if (!ok) {
        if (r->fails++ == 0) r->first_bad = reg;
    }
}

static int rest_once(const si5351_io_t *io, const si5351_rest_t *w)
{
    uint8_t v, b;
    if (io->rd(io->ctx, w->reg, &v) != 0) return 0;
    v = (uint8_t)((v & ~w->mask) | w->val);
    if (io->wr(io->ctx, w->reg, &v, 1) != 0 || io->rd(io->ctx, w->reg, &b) != 0) return 0;
    return ((b ^ w->val) & w->mask) == 0;
}

static int plan_once(const si5351_io_t *io, const si5351_write_t *w)
{
    if (io->wr(io->ctx, w->reg, w->val, w->len) != 0) return 0;
    for (uint8_t i = 0; i < w->len; i++) {
        const uint8_t reg = (uint8_t)(w->reg + i), m = si5351_readback_mask(reg);
        uint8_t b;
        if (m == 0) continue;
        if (io->rd(io->ctx, reg, &b) != 0 || ((b ^ w->val[i]) & m) != 0) return 0;
    }
    return 1;
}

int si5351_start(const si5351_io_t *io, const si5351_plan_t *plan, int all, si5351_result_t *r)
{
    *r = (si5351_result_t){ 0, 0, 0, 0 };
    for (unsigned k = 0; k < SI5351_REST_N + plan->n; k++) {
        const si5351_rest_t *w = k < SI5351_REST_N ? &si5351_rest[k] : NULL;
        const si5351_write_t *p = w ? NULL : &plan->w[k - SI5351_REST_N];
        unsigned t = 0;
        int ok = 0;
        if (w && !all && w->src != SI5351_SRC_POWER_ON) continue;
        while (!ok && t < SI5351_TRIES) {
            if (t++) io->wait_ms(io->ctx, 1);
            ok = w ? rest_once(io, w) : plan_once(io, p);
        }
        count(r, w ? w->reg : p->reg, t, ok);
    }
    return r->fails;
}
