/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the BK4819 write, recorded by the test (a busy SPI2 fails it). */
#ifndef TXCGLUE_STUB_BK_H
#define TXCGLUE_STUB_BK_H
#include <stdint.h>
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t value, int keyed);
#endif
