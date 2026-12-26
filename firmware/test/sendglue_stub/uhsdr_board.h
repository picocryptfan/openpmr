/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's board header for test_send_glue: what the FT8 and JS8 glue read, nothing else.
 */
#ifndef SENDGLUE_STUB_BOARD_H
#define SENDGLUE_STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
struct stub_ts {
    uint8_t dmod_mode, txrx_mode, tx_disable, tx_audio_source;
    uint8_t tune, power_level;
    int16_t rit_value;
    bool ptt_req, tx_stop_req, rtc_present, cw_text_entry, dvmode;
    const struct stub_band { uint8_t band_mode; } *band;
};
enum { VFO_A = 0, VFO_B };
struct stub_vfo { struct { uint32_t dial_value; } band[1]; };   /* split: the TX dial is the other VFO's */
extern struct stub_vfo vfo[2];
bool is_splitmode(void);
bool is_vfo_b(void);
extern struct stub_ts ts;
#include TX_SOURCE_H                    /* uhsdr_board.h: TX_SOURCE_SET, TX_SOURCE_NOW */
extern volatile uint8_t pmr171_own_src;   /* own-source: RadioManagement_SwitchTxRx decides it */
struct stub_df { uint32_t tune_new; };   /* the dial, for the TX range check */
extern struct stub_df df;
uint32_t HAL_GetTick(void);
bool Board_PttDahLinePressed(void);       /* the mic's PTT, down and not one that stopped a send */
#define __DSB() do { } while (0)
/* the registers the glue touches: RTC, RCC, the cycle counter */
struct stub_reg { volatile uint32_t TR, DR, AHB2ENR, DEMCR, LAR, CTRL, CYCCNT; };
extern struct stub_reg stub_reg;
extern uint32_t SystemCoreClock;          /* the WSPR glue times its decode by it */
#define RTC (&stub_reg)
#define RCC (&stub_reg)
#define CoreDebug (&stub_reg)
extern uint32_t stub_cycles;             /* CPU cycles between two looks at the cycle counter: how long a decode step takes */
#define DWT (stub_reg.CYCCNT += stub_cycles, &stub_reg)
#define CoreDebug_DEMCR_TRCENA_Msk (1u << 24)
#define DWT_CTRL_CYCCNTENA_Msk     1u
#endif
