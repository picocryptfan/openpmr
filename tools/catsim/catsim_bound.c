/* SPDX-License-Identifier: GPL-3.0-or-later
 * catsim: a stub TX bound for the host harness, in place of
 * firmware/txpolicy/txpolicy_plans.c, so the harness's checks don't move
 * when the real tables do.  The check itself (txpolicy.c) is the real one.
 */
#include "txpolicy.h"

const txp_range_t txp_hw_bound[] = {
    {   1800000u,  29700000u, "HF" },
    {  50000000u,  54000000u, "6 m" },
    { 144000000u, 148000000u, "2 m" },
    { 420000000u, 450000000u, "70 cm" },
};
const size_t txp_hw_bound_count = sizeof txp_hw_bound / sizeof txp_hw_bound[0];

/* Per row above, as txp_hw_path in txpolicy_plans.c: the HF row spans the
 * band-pass entries 0-6 and the low-pass settings 0-6. */
#define E(e) (1u << (e))
const txp_path_t txp_hw_path[] = {
    { E(0) | E(1) | E(2) | E(3) | E(4) | E(5) | E(6),
      E(0) | E(1) | E(2) | E(3) | E(4) | E(5) | E(6), TXP_PA_HF },
    { E(7),  E(6), TXP_PA_HF },
    { E(8),  0,    TXP_PA_VU },
    { E(11), 0,    TXP_PA_VU },
};

/* DMR refused everywhere until its path is traced, as in txpolicy_plans.c. */
const txp_range_t *const txp_dmr_bound = NULL;
const size_t txp_dmr_bound_count = 0;

const txp_plan_t txp_plans[TXP_REGION_COUNT] = {
    [TXP_REGION_NONE]   = { "None",   NULL, 0 },
    [TXP_REGION_ITU1]   = { "ITU 1",  NULL, 0 },
    [TXP_REGION_ITU2]   = { "ITU 2",  NULL, 0 },
    [TXP_REGION_ITU3]   = { "ITU 3",  NULL, 0 },
    [TXP_REGION_CANADA] = { "Canada", NULL, 0 },
    [TXP_REGION_US]     = { "US",     NULL, 0 },
};

const txp_span_t txp_mode_span[TXP_MODE_COUNT] = {
    [TXP_MODE_CW]   = {  250,  250 },
    [TXP_MODE_LSB]  = { 3000,    0 },
    [TXP_MODE_USB]  = {    0, 3000 },
    [TXP_MODE_AM]   = { 4500, 4500 },
    [TXP_MODE_FM]   = { 8000, 8000 },
    [TXP_MODE_DIGI] = { 3000, 3000 },
};

/* No region services (CB, marine, MURS, FRS) in the harness, so its checks
 * don't move with txpolicy_plans.c's service rows. */
const txp_plan_t txp_services[TXP_REGION_COUNT] = {
    [TXP_REGION_NONE] = { "None", NULL, 0 },
};
