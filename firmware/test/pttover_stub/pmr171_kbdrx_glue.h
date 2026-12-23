/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_pttover: psk.c and rtty.c, no receive. */
#define KBDRX_RTTY 0
#define KBDRX_PSK 1
static inline void Pmr171KbdRx_Char(int d, char c) { (void)d; (void)c; }
