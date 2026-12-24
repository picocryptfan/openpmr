/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_cwtext_glue: what the typed CW glue reads, nothing else. */
#ifndef CWGLUE_STUB_BOARD_H
#define CWGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "arm_math.h"
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
struct stub_ts {
    const struct BandInfo_s *band;   /* #373 */ uint8_t dmod_mode, txrx_mode, cw_keyer_speed, digital_mode; uint32_t cw_sidetone_freq; uint8_t cw_keyer_mode, cw_keyer_weight, cw_rx_delay, cw_paddle_reverse, keyer_x; uint32_t samp_rate; bool buffered_tx, cw_offset_shift_keep_signal, dmod_cw; bool ptt_req, tx_stop_req, tune, cw_text_entry; };
struct stub_df { uint32_t tune_new; };
extern struct stub_ts ts;
extern struct stub_df df;
uint32_t HAL_GetTick(void);
bool Board_PttDahLinePressed(void);
bool is_demod_rtty(void);
bool is_demod_psk(void);
bool CwGen_SenderBusy(void);
bool Board_DitLinePressed(void);
extern uint32_t stub_primask;        /* 1: interrupts off; the test may hold an interrupt for the next turn-on */
void stub_set_primask(uint32_t x);
uint32_t stub_get_primask(void);    /* the test may land a press just before a section */
#define __get_PRIMASK() stub_get_primask()
#define __disable_irq() (stub_primask = 1u)
#define __set_PRIMASK(x) stub_set_primask(x)
#endif
