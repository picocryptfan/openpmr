/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_fdv700: what pmr171_fdv700.c reads, nothing else. */
#ifndef FDV700_STUB_BOARD_H
#define FDV700_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#define USE_FREEDV
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { DigitalMode_None = 0, DigitalMode_FreeDV, DigitalMode_RTTY, DigitalMode_BPSK };
struct stub_ts { uint8_t dmod_mode, digital_mode, txrx_mode; bool ptt_req, tx_stop_req, tune; };
extern struct stub_ts ts;
struct stub_dwt { uint32_t CYCCNT; };
extern struct stub_dwt stub_dwt;
#define DWT (&stub_dwt)
#endif
