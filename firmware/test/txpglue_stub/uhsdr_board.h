/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_txp_glue: what the TX policy
 * glue reads, nothing else.
 */
#ifndef TXPGLUE_STUB_BOARD_H
#define TXPGLUE_STUB_BOARD_H
#include <stdint.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_DIGI, DEMOD_FM, DEMOD_SAM, DEMOD_MAX_MODE };
#define TX_DISABLE_ALWAYS 1
#define CONFIGSTORE_IN_USE_ERROR 0x05
#define CONFIGSTORE_IN_USE_FLASH 0xFF
struct stub_ts { uint8_t tx_disable; uint32_t cw_sidetone_freq; uint8_t configstore_in_use; };
extern struct stub_ts ts;
#endif
