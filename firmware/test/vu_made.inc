/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu_made: MADE-UP bench numbers, for the tests of an open V/UHF alone (-include).  Nobody has read any of them; never in the firmware.
 * Only the open steps' own are made up, so a number a step uses but doesn't list is still unread in its test.  No two paths have the same.
 * -D<name>=<value> goes before the one here: test_vu_waits */
#ifdef __arm__
#error "made-up bench numbers: for the host tests alone"
#endif
#if PMR171_VU_OPEN & 1
#ifndef VU70_CHIP_REV_LINE
#define VU70_CHIP_REV_LINE 27.0f
#endif
#ifndef VU70_CHIP_LEAST_W
#define VU70_CHIP_LEAST_W 2.9f
#endif
#ifndef VU70_HZ_CHIP
#define VU70_HZ_CHIP 433000000u
#endif
#ifndef VU70_HOLD
#define VU70_HOLD 1u
#endif
#ifndef VU70_EDGE_W
#define VU70_EDGE_W 4.6f
#endif
#ifndef VU70_EDGE_HZ
#define VU70_EDGE_HZ 433000000u
#endif
#ifndef VU70_FM_EDGE_DBM
#define VU70_FM_EDGE_DBM (-13.0f)
#endif
#ifndef VU70_FM_LOW_DBM
#define VU70_FM_LOW_DBM (-12.0f)
#endif
#ifndef VU70_FM_449_DBM
#define VU70_FM_449_DBM (-14.0f)
#endif
#endif
#if PMR171_VU_OPEN & 2
#ifndef VU2M_REV_LINE
#define VU2M_REV_LINE 47.0f
#endif
#ifndef VU2M_LEAST_W
#define VU2M_LEAST_W 2.1f
#endif
#ifndef VU2M_TONES_READ
#define VU2M_TONES_READ 1u
#endif
#ifndef VU2M_SB_WEAK_DBM
#define VU2M_SB_WEAK_DBM 3.0f
#endif
#ifndef VU2M_SB_LO_1W_DBM
#define VU2M_SB_LO_1W_DBM 4.0f
#endif
#ifndef VU2M_SB_LO_3W_DBM
#define VU2M_SB_LO_3W_DBM 2.0f
#endif
#ifndef VU2M_SB_HI_1W_DBM
#define VU2M_SB_HI_1W_DBM 4.1f
#endif
#ifndef VU2M_SB_HI_3W_DBM
#define VU2M_SB_HI_3W_DBM 2.1f
#endif
#endif
#if PMR171_VU_OPEN & 4
#ifndef VU70_REV_LINE
#define VU70_REV_LINE 33.0f
#endif
#ifndef VU70_LEAST_W
#define VU70_LEAST_W 2.6f
#endif
#ifndef VU70_LOW_READ
#define VU70_LOW_READ 1u
#endif
#ifndef VU70_MID_READ
#define VU70_MID_READ 1u
#endif
#ifndef VU70_SUPPLY_READ
#define VU70_SUPPLY_READ 1u
#endif
#ifndef VU70_SETTLE
#define VU70_SETTLE 200u
#endif
#ifndef VU70_TONES_READ
#define VU70_TONES_READ 1u
#endif
#ifndef VU70_SB_STOCK_DBM
#define VU70_SB_STOCK_DBM 13.0f
#endif
#endif
