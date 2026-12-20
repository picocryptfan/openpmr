/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: fm-level (issue #15), the test-only image firmware-pmr171-fmlevel
 * (-DPMR171_FM_LEVEL_HOLD; tools/build-uhsdr.sh). In FM from 28 MHz (10 m and 6 m) it holds 0x36's low 3 bits
 * at one level, chosen by the power step: steps 1-8 are levels 0-7, any other step level 0. The step is the
 * lower of the step set and the step in effect (as txc_fmpl_held). The power loop doesn't move 0x36 there.
 * A band whose level isn't held still refuses the key-up (-1 stays -1). Every protection holds.
 * The normal image never defines PMR171_FM_LEVEL_HOLD: there txc_fmhold_pa36 returns the loop's value. */
#ifndef PMR171_TXC_FMHOLD_H
#define PMR171_TXC_FMHOLD_H
#include <stdint.h>
#include "txcarrier.h"

#if defined(PMR171_FM_LEVEL_HOLD) && defined(PMR171_RX_ONLY)
#error "PMR171_FM_LEVEL_HOLD keys TX: it has no use in a receive-only image"
#endif
#ifdef PMR171_FM_LEVEL_HOLD
#define TXC_FMHOLD_ON 1
#else
#define TXC_FMHOLD_ON 0
#endif
#define TXC_FMHOLD_LEVELS 8u      /* 0x36's low 3 bits: levels 0-7, at steps 1-8 */

static inline int txc_fmhold_level(uint8_t step)
{
    return step >= 1u && step <= TXC_FMHOLD_LEVELS ? (int)step - 1 : 0;
}

/* loop: the normal image's 0x36 (txc_fm_pa36 of the band's level and P), -1 when the band's level isn't held */
static inline int32_t txc_fmhold_pa36(int32_t loop, uint8_t step, uint8_t model_b, int region_itu)
{
#if TXC_FMHOLD_ON
    return loop < 0 ? loop : txc_fm_pa36(txc_fmhold_level(step), 100u, model_b, region_itu);
#else
    (void)step;
    (void)model_b;
    (void)region_itu;
    return loop;
#endif
}
#endif
