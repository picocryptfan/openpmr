/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_txc_glue: the settings the tx-carrier glue
 * reads, the modes it maps, and HAL_Delay, recorded for the test. */
#ifndef TXCGLUE_STUB_BOARD_H
#define TXCGLUE_STUB_BOARD_H
#include <stdint.h>
typedef struct {
    uint8_t  dmod_mode, digital_mode, fm_subaudible_tone_gen_select;
    uint8_t  cw_offset_mode, cw_lsb, tune, tx_audio_source;
    uint8_t  txrx_mode, power_level, power_temp, tune_power_level;   /* tune-fm28: RadioManagement_Tune's */
    uint32_t cw_sidetone_freq;
    uint32_t flags1, flags2;
    int32_t  iq_freq_mode;
    float    tx_power_factor;   /* vu-2m-drive */
    uint8_t  ptt_req, tx_stop_req, cw_text_entry, cw_keyer_mode;     /* spur-guard: test_spur's requests */
    const struct stub_band { uint8_t band_mode; } *band;
} stub_ts_t;
extern stub_ts_t ts;
extern volatile uint8_t pmr171_own_src;   /* own-source: RadioManagement_SwitchTxRx decides it */
#define TX_AUDIO_MIC 0           /* as audio_driver.h's */
#define TX_AUDIO_LINEIN_L 1
#define TX_AUDIO_LINEIN_R 2
#define TX_AUDIO_DIG 3
#define TX_AUDIO_DIGIQ 4
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define FLAGS1_MUTE_LINEOUT_TX 0x04u
#define DEMOD_USB 0
#define DEMOD_LSB 1
#define DEMOD_CW  2
#define DEMOD_AM  3
#define DEMOD_FM  5
#define DEMOD_DIGI 6
#define FLAGS2_FM_MODE_DEVIATION_5KHZ 0x02u
void HAL_Delay(uint32_t ms);
uint32_t HAL_GetTick(void);
#define __DMB() ((void)0)
#define IQ_INTERRUPT_FREQ 1500  /* as uhsdr_board_config.h: sound blocks a second */
#endif
