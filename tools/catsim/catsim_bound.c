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

const txp_range_t txp_dmr_bound[] = {
    { 144000000u, 148000000u, "2 m" },
    { 420000000u, 450000000u, "70 cm" },
};
const size_t txp_dmr_bound_count = sizeof txp_dmr_bound / sizeof txp_dmr_bound[0];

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
