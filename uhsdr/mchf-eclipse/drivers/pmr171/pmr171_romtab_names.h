/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the plain tables' names while their own sources are built (pmr171_romtab.h says why). The Makefile puts
 * this in front of arm_common_tables.c, iq_rx_filter.c and iq_rx_filter_am.c, and of no file that reads a table. */
#ifndef PMR171_ROMTAB_NAMES_H
#define PMR171_ROMTAB_NAMES_H

#define i_rx_4k5_coeffs         i_rx_4k5_coeffs_plain
#define q_rx_4k5_coeffs         q_rx_4k5_coeffs_plain
#define i_rx_5k_coeffs          i_rx_5k_coeffs_plain
#define q_rx_5k_coeffs          q_rx_5k_coeffs_plain
#define i_rx_6k_coeffs          i_rx_6k_coeffs_plain
#define q_rx_6k_coeffs          q_rx_6k_coeffs_plain
#define i_rx_7k5_coeffs         i_rx_7k5_coeffs_plain
#define q_rx_7k5_coeffs         q_rx_7k5_coeffs_plain
#define i_rx_10k_coeffs         i_rx_10k_coeffs_plain
#define q_rx_10k_coeffs         q_rx_10k_coeffs_plain
#define iq_rx_am_2k3_coeffs     iq_rx_am_2k3_coeffs_plain
#define iq_rx_am_3k6_coeffs     iq_rx_am_3k6_coeffs_plain
#define iq_rx_am_4k5_coeffs     iq_rx_am_4k5_coeffs_plain
#define iq_rx_am_5k_coeffs      iq_rx_am_5k_coeffs_plain
#define iq_rx_am_6k_coeffs      iq_rx_am_6k_coeffs_plain
#define iq_rx_am_7k5_coeffs     iq_rx_am_7k5_coeffs_plain
#define iq_rx_am_10k_coeffs     iq_rx_am_10k_coeffs_plain
#define q_rx_new_coeffs         q_rx_new_coeffs_plain
#define twiddleCoef_512         twiddleCoef_512_plain
#define twiddleCoef_256         twiddleCoef_256_plain
#define twiddleCoef_128         twiddleCoef_128_plain
#define twiddleCoef_rfft_512    twiddleCoef_rfft_512_plain
#define sinTable_f32            sinTable_f32_plain

#endif
