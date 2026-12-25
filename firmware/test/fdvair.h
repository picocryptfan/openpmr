/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_fdvair's three parts: the test with the radio's transmit side, the radio's receive side (fdvair_rx.c), and codec2's
 * own FreeDV (fdvair_c2.c), whose names are the same as our copy's */
#ifndef FDVAIR_H
#define FDVAIR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define FDVAIR_BLOCK 32

/* z: I and Q at 48 kHz, n of them, the dial hz off zero as FreqShift moves it. out: what the codec is given, 8 kHz (n / 6).
 * ssb: how loud the same signal is on SSB's demodulator of that sideband. Returns the samples in out */
long fdvair_rx(const float (*z)[2], long n, bool lsb, int32_t hz, short *out, double *ssb);
void fdvair_shift(float *i, float *q, size_t n, int32_t hz);     /* freq_shift.c's FreqShift */

/* codec2's own: its test frames as sound at 8 kHz, and the bits and wrong bits it reads in a sound. Returns the samples made */
long c2_send(int mode, short *out, long n);
void c2_read(int mode, short *in, long n, int *bits, int *wrong);
#endif
