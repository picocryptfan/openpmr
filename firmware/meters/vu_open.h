/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu_open: the one switch for transmit on 2 m and 70 cm, and what each step of it still waits on (docs/reports/vu-open.md).
 *
 * PMR171_VU_OPEN is a sum, a bit a step; no bit waits on another.  0: neither band keys (as it ships).
 * 1: 70 cm, narrow FM from the microphone, by the BK4819's own FM, from VU70_HZ_CHIP up.
 * 2: 2 m, LSB and USB from the microphone, by the IF path.
 * 4: 70 cm, the same.
 * In no step, each with a lock of its own below: FM by the IF path, and sideband from another sound than the microphone's.  CW, AM and
 * data are in no step either (txswitch.c, VU_MODES).  Nor are the higher limits (the 6 W stop is one number for both bands today) and
 * the SWR sweep (TXSW_VU_SWEEP_OPEN). */
#ifndef VU_OPEN_H
#define VU_OPEN_H

#define VU_70_FM 1
#define VU_2M_SB 2
#define VU_70_SB 4
#ifndef PMR171_VU_OPEN
#define PMR171_VU_OPEN 0
#endif
_Static_assert(PMR171_VU_OPEN >= 0 && PMR171_VU_OPEN <= 7, "PMR171_VU_OPEN: 0 to 7");

/* FM by the IF path: with the 5 kHz deviation, from the computer, APRS and packets, all FM on 2 m, and 430 MHz to VU70_HZ_CHIP.  Its
 * stray signals are 6 to 8 dB over the stock's in FM on 2 m, at 2 to 3.5 W, and 17 dB or more on 70 cm (rows 26 and 27, and the stock's of 28 Dec 2026) */
#ifndef PMR171_VU_FM_IF
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#define PMR171_VU_FM_IF 1     /* the bench-only image reads it (firmware/vubench) */
#else
#define PMR171_VU_FM_IF 0
#endif
#endif
/* Sideband from the computer, a program or the radio's own tones: data by another name, which nobody has read there */
#ifndef PMR171_VU_SB_SOUND
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#define PMR171_VU_SB_SOUND 1  /* and this: two tones from the computer */
#else
#define PMR171_VU_SB_SOUND 0
#endif
#endif

/* Every number a step waits on: the bit, its name (vu_bench.h), what it holds while nobody has read it, the bench row that gives it, and
 * 1 once the bench has confirmed it as it stands.  With that bit the build stops while one still holds the old number and has no 1.
 * test_vu_waits has the names and bits a second time and tries each; docs/reports/vu-open.md names each. */
#define VU_WAITS(X) \
    X(VU_70_FM, VU70_CHIP_REV_LINE, 0.0f, "row 13", 0) \
    X(VU_70_FM, VU70_CHIP_LEAST_W, 3.0f, "row 13, worked out", 0) \
    X(VU_70_FM, VU70_HZ_CHIP, 432000000u, "row 42", 0) \
    X(VU_70_FM, VU70_HOLD, 0u, "row 42", 0) \
    X(VU_70_FM, VU70_EDGE_W, 0.0f, "row 42, level 0 at VU70_HZ_CHIP", 0) \
    X(VU_70_FM, VU70_EDGE_HZ, 0u, "row 42, the frequency of VU70_EDGE_W", 0) \
    X(VU_2M_SB, VU2M_REV_LINE, 0.0f, "row 14", 0) \
    X(VU_2M_SB, VU2M_LEAST_W, 2.0f, "row 14, worked out", 0) \
    X(VU_2M_SB, VU2M_TONES_READ, 0u, "row 43", 0) \
    X(VU_70_SB, VU70_REV_LINE, 0.0f, "row 39", 0) \
    X(VU_70_SB, VU70_LEAST_W, 3.0f, "row 39, worked out", 0) \
    X(VU_70_SB, VU70_LOW_READ, 0u, "row 36", 0) \
    X(VU_70_SB, VU70_MID_READ, 0u, "row 37", 0) \
    X(VU_70_SB, VU70_SUPPLY_READ, 0u, "row 40", 0) \
    X(VU_70_SB, VU70_SETTLE, 250u, "row 41", 0) \
    X(VU_70_SB, VU70_TONES_READ, 0u, "row G", 0)

/* The reflected and the forward detector's counts a watt, and the least watts, of each step's path (vu_bench.h).  The build stops when
 * reflected isn't 0.7 to 1.35 times forward's (two detectors alike give 1.3 at most: 66 counts a watt at 0.3 W on 2 m, over the line's 51), or
 * SWR 2 at the least watts gives under 7 counts (a ninth comes back, and the meter reads 6 as none), or the least is 4 W or more, which the
 * 6 W stop leaves no room for */
#define VU_PAIRS(X) \
    X(VU_70_FM, VU70_CHIP_REV_LINE, VU70_FWD_LINE, VU70_CHIP_LEAST_W) \
    X(VU_2M_SB, VU2M_REV_LINE, VU2M_FWD_LINE, VU2M_LEAST_W) \
    X(VU_70_SB, VU70_REV_LINE, VU70_FWD_LINE, VU70_LEAST_W)

/* What each step rests on: our strongest stray signal and the stock's strongest on the same band in the same mode, dBm at the port of one
 * radio on one bench (vu_bench.h), with the row and about the watts it was read at, or will be.  The owner's bar (28 Dec 2026): ours no
 * stronger.  Each figure is the analyzer's with its 40 dB attenuator added back, and the sweep's file is named beside it in vu_bench.h, so a
 * reviewer can open it.  With that bit the build stops where one is stronger, where either isn't read, or where ours is more than 20 dB
 * under the stock's: that is the 40 dB forgotten, or dBc for dBm, before it is a clean radio.  A wrong sign can still pass: the review opens
 * the sweeps.  The watts count too: 2 m and 70 cm in sideband each need a row at the most a key-up aims at (TXC_VUF_AIM_W) or over, and no
 * row of narrow FM is under its least */
#define VU_STRAYS(X) \
    X(VU_70_FM, VU70_FM_EDGE_DBM, VU70_EDGE_W, VU70_FM_STOCK_DBM, "row 42, at VU70_HZ_CHIP itself") \
    X(VU_70_FM, VU70_FM_LOW_DBM, 4.85f, VU70_FM_STOCK_DBM, "row 42, above it, up to 440 MHz") \
    X(VU_70_FM, VU70_FM_446_DBM, 3.95f, VU70_FM_STOCK_DBM, "row 3, 446.000") \
    X(VU_70_FM, VU70_FM_449_DBM, VU70_CHIP_LEAST_W, VU70_FM_STOCK_DBM, "row 42, 449.990") \
    X(VU_2M_SB, VU2M_SB_WEAK_DBM, 0.32f, VU2M_SB_STOCK_DBM, "the three key-ups asked after row 42, 146.520") \
    X(VU_2M_SB, VU2M_SB_1W_DBM, 1.18f, VU2M_SB_STOCK_DBM, "row 27, 146.520") \
    X(VU_2M_SB, VU2M_SB_3W_DBM, 2.99f, VU2M_SB_STOCK_DBM, "28 Dec 2026, 146.520") \
    X(VU_2M_SB, VU2M_SB_5W_DBM, 5.03f, VU2M_SB_STOCK_DBM, "28 Dec 2026, 146.520") \
    X(VU_2M_SB, VU2M_SB_LO_1W_DBM, 1.2f, VU2M_SB_STOCK_DBM, "row 44, 144.010") \
    X(VU_2M_SB, VU2M_SB_LO_3W_DBM, 3.0f, VU2M_SB_STOCK_DBM, "row 44, 144.010") \
    X(VU_2M_SB, VU2M_SB_HI_1W_DBM, 1.2f, VU2M_SB_STOCK_DBM, "row 44, 147.990") \
    X(VU_2M_SB, VU2M_SB_HI_3W_DBM, 3.0f, VU2M_SB_STOCK_DBM, "row 44, 147.990") \
    X(VU_70_SB, VU70_SB_430_DBM, 2.57f, VU70_SB_STOCK_DBM, "row 26, 430.010") \
    X(VU_70_SB, VU70_SB_430_4W_DBM, 4.11f, VU70_SB_STOCK_DBM, "row 26, 430.010") \
    X(VU_70_SB, VU70_SB_446_DBM, 2.72f, VU70_SB_STOCK_DBM, "row 26, 446.000") \
    X(VU_70_SB, VU70_SB_446_4W_DBM, 4.16f, VU70_SB_STOCK_DBM, "row 26, 446.000") \
    X(VU_70_SB, VU70_SB_449_DBM, 2.64f, VU70_SB_STOCK_DBM, "row 26, 449.990")

#endif
