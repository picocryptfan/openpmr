/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's uhsdr_board.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_UHSDR_BOARD_H
#define TUNG_STUB_UHSDR_BOARD_H
#include <stdint.h>
#include <stdbool.h>
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
struct stub_ts { uint8_t txrx_mode, tune, tune_power_level, power_level, vswr_protection_threshold, ptt_req, dmod_mode; };
extern struct stub_ts ts;
bool Board_PttDahLinePressed(void);
#endif
