/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_aprs_glue: what the APRS glue reads, nothing else.
 */
#ifndef APRSGLUE_STUB_BOARD_H
#define APRSGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
#define AUDIO_SAMPLE_RATE (48000)
typedef struct { int32_t l, r; } AudioSample_t;
struct stub_ts {
    uint8_t dmod_mode, txrx_mode, tx_disable;
    bool tune, ptt_req, tx_stop_req, cw_text_entry;
};
extern struct stub_ts ts;
uint32_t HAL_GetTick(void);
#define __DSB() do { } while (0)
#endif
