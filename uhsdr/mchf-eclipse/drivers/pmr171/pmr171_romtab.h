/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: constant tables that repeat themselves, held once in the flash and built in ITCM at start (flash-room).
 * Their plain tables stay in their own sources, which the image builds under other names (pmr171_romtab_names.h)
 * that nothing reads, so the linker drops them. firmware/test/test_romtab.c makes pmr171_romtab_data.h from them and
 * compares every word. A new table: a line here, one in the names file, and the data made again. */
#ifndef PMR171_ROMTAB_H
#define PMR171_ROMTAB_H

#include <stdint.h>

#define ROMTAB_TAPS     89     /* filters.h IQ_RX_NUM_TAPS (the test's build compares) */
#define ROMTAB_TAPS_HI 199     /* filters.h IQ_RX_NUM_TAPS_HI */

/* the same read backwards: the first half is kept, the middle one too */
#define ROMTAB_MIRROR(X) \
    X(i_rx_4k5_coeffs, ROMTAB_TAPS) \
    X(i_rx_5k_coeffs, ROMTAB_TAPS) \
    X(i_rx_6k_coeffs, ROMTAB_TAPS) \
    X(i_rx_7k5_coeffs, ROMTAB_TAPS) \
    X(i_rx_10k_coeffs, ROMTAB_TAPS) \
    X(iq_rx_am_2k3_coeffs, ROMTAB_TAPS) X(iq_rx_am_3k6_coeffs, ROMTAB_TAPS) \
    X(iq_rx_am_4k5_coeffs, ROMTAB_TAPS) X(iq_rx_am_5k_coeffs, ROMTAB_TAPS) \
    X(iq_rx_am_6k_coeffs, ROMTAB_TAPS) X(iq_rx_am_7k5_coeffs, ROMTAB_TAPS) \
    X(iq_rx_am_10k_coeffs, ROMTAB_TAPS) X(SQRT_von_Hann_256, 256)
/* the same with the other sign backwards: the Q filters */
#define ROMTAB_ODD(X) \
    X(q_rx_4k5_coeffs, ROMTAB_TAPS) X(q_rx_5k_coeffs, ROMTAB_TAPS) X(q_rx_6k_coeffs, ROMTAB_TAPS) \
    X(q_rx_7k5_coeffs, ROMTAB_TAPS) X(q_rx_10k_coeffs, ROMTAB_TAPS)
/* mirrored too, with the halves in flash sectors 8-9, as their plain tables were: read once, at start */
#define ROMTAB_MIRROR_B2(X) X(von_Hann_512, 512) X(von_Hann_1024, 1024)

/* the Q filter is the I filter read backwards; the I filter stays in the flash */
#define ROMTAB_REVERSED(X) X(q_rx_new_coeffs, ROMTAB_TAPS_HI)

/* a sine once around, 512 steps, from its quarter; the library rounds sinTable_f32 its own way */
#define ROMTAB_SINE(X) \
    X(twiddleCoef_512, 1024) X(twiddleCoef_256, 512) X(twiddleCoef_128, 256) X(twiddleCoef_rfft_512, 512) \
    X(sinTable_f32, 513)

#define ROMTAB_ALL(X) ROMTAB_MIRROR(X) ROMTAB_ODD(X) ROMTAB_MIRROR_B2(X) ROMTAB_REVERSED(X) ROMTAB_SINE(X)

/* Clears the tables' memory and builds them: main, just after the start is counted and the rescue has not opened.
 * Nothing may read a table sooner (tools/check-romtab.py, in the layout check). */
void Pmr171RomTab_Start(void);

#endif
