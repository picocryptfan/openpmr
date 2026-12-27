/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu_bench: 2 m's numbers by the IF path, all read on the bench, in this one file (docs/reports/vu-2m-next.md).
 *
 * One block per level of the BK4819's oscillator (the gain bits of its register 0x36), as each level has its own curve and its own
 * most.  VU2M_GAIN picks the block; the drive rule (firmware/txcarrier), the meter (firmware/meters) and the word written to 0x36
 * at the key-up all follow it.  A bench row at another level adds a block and changes VU2M_GAIN, nothing else, except that a
 * word under 0xFFB8 is one more the BK4819 driver must let through (bk4819_tx_value_is_stock): it refuses it today.
 * A level nobody has read has no block, and the build stops.
 *
 * Read on one PMR-171 of variant 2, into 50 ohms, at 12.0 V.  How far another radio is from it is not known. */
#ifndef VU_BENCH_H
#define VU_BENCH_H

#ifndef VU2M_GAIN
#define VU2M_GAIN 7u
#endif

#if VU2M_GAIN == 7u
/* 0x36, as the stock has it on the IF path */
#define VU2M_PA36     0xFFB8u
/* the drive: the I/Q factor in FM, and the analyzer's watts at 146.520 (rows 24 and 25, 26 Dec 2026) */
#define VU2M_DRIVE    { 0.0125f, 0.002f }, { 0.0156f, 0.049f }, { 0.0195f, 0.318f }, { 0.0243f, 1.16f }, { 0.0303f, 2.93f }, { 0.0378f, 4.94f }
/* where a steady carrier starts; the last factor read, which no key-up passes anywhere on the band (the top at a
 * frequency is txc_vuf_top's, mostly under it) */
#define VU2M_F_START  0.0195f
#define VU2M_F_LAST   0.0378f
/* the watts at one factor at 144.010 and at 147.990, over those at 146.520 */
#define VU2M_LO_G     0.78f
#define VU2M_HI_G     1.17f
/* the least watts a key-up may settle at: worked out, waiting on reflected's counts a watt */
#define VU2M_LEAST_W  2.0f
/* the meter: the forward detector's count, resting at 60, and the analyzer's watts (0.3 to 4.9 W: row 24, 27 Dec 2026; the rest:
 * row 2, 25 Dec 2026).  Straight lines between them */
#define VU2M_FWD      { 81.0f, 0.318f }, { 134.0f, 1.161f }, { 241.0f, 2.925f }, { 348.0f, 4.944f }, { 599.0f, 10.44f }, { 618.0f, 10.79f }, { 646.0f, 11.41f }
/* and the straight line, counts a watt, fitted from 10.4 to 11.5 W alone.  Under that it reads high, so the 6 W stop keeps it */
#define VU2M_FWD_LINE 51.0f
#define VU2M_REV_LINE 0.0f     /* reflected's counts a watt: not read, so 2 m stays refused (59) */
#define VU2M_SETTLE   250u     /* ms that forward reads high after the drive goes on */
#else
#error "no bench row at this oscillator level: add its block"
#endif

#endif
