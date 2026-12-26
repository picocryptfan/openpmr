/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: the one TX switch entry the FT8 glue asks (fix-333-9); the fork's header needs the HAL's GPIO. */
#ifndef SENDGLUE_STUB_TXSWITCH_H
#define SENDGLUE_STUB_TXSWITCH_H
#include <stdint.h>
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod);
#endif
