/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_vox_glue: what the VOX glue and
 * the USB packet code (usbd_audio_if.c) read, nothing else.
 */
#ifndef VOXGLUE_STUB_BOARD_H
#define VOXGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
enum { RX_IQ_CODEC = 0, RX_IQ_DIG, RX_IQ_DIGIQ };
enum { RX_AUDIO_SPKR = 0, RX_AUDIO_DIG };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
#define USE_FREEDV 1
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { DigitalMode_None = 0, DigitalMode_FreeDV, DigitalMode_RTTY, DigitalMode_BPSK };
uint32_t HAL_GetTick(void);
#define PMR171_BOARD 1
struct BandInfo;
struct stub_ts {
    uint8_t tx_audio_source, txrx_mode, tx_disable, rx_iq_source, tx_gain[TX_AUDIO_DIGIQ + 1];
    struct { uint8_t value; } rx_gain[RX_AUDIO_DIG + 1];
    uint8_t dmod_mode, digital_mode;
    bool tune, ptt_req, dvmode, cw_text_entry;
    const struct BandInfo *band;
};
extern struct stub_ts ts;
#endif
