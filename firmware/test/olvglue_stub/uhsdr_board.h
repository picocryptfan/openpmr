/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_olivia_glue: what the Olivia glue reads, nothing else. */
#ifndef OLVGLUE_STUB_BOARD_H
#define OLVGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define AUDIO_SAMPLE_RATE (48000)
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
struct stub_ts { uint8_t dmod_mode, txrx_mode, tx_audio_source; bool ptt_req, tx_stop_req, tune, cw_text_entry; };
struct stub_df { uint32_t tune_new; };
extern struct stub_ts ts;
extern struct stub_df df;
uint32_t HAL_GetTick(void);
bool Board_PttDahLinePressed(void);
bool Board_DitLinePressed(void);
struct stub_dwt { uint32_t CYCCNT; };
extern struct stub_dwt stub_dwt;
#define DWT (&stub_dwt)
extern uint32_t stub_primask;
#define __get_PRIMASK() (stub_primask)
#define __disable_irq() (stub_primask = 1u)
#define __set_PRIMASK(x) (stub_primask = (x))
#endif
