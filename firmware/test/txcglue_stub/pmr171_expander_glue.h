/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub for test_txc_glue: the Si5351 write, recorded by the test. */
#ifndef TXCGLUE_STUB_EXP_H
#define TXCGLUE_STUB_EXP_H
#include <stddef.h>
#include <stdint.h>
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len);
#endif
