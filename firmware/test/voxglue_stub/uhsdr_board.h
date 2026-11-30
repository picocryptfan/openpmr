/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_vox_glue: what the VOX glue
 * reads, nothing else.
 */
#ifndef VOXGLUE_STUB_BOARD_H
#define VOXGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
struct BandInfo;
struct stub_ts {
    uint8_t tx_audio_source, txrx_mode, tx_disable;
    bool tune, ptt_req;
    const struct BandInfo *band;
};
extern struct stub_ts ts;
#endif
