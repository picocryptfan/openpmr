/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's uhsdr_board.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_UHSDR_BOARD_H
#define TUNG_STUB_UHSDR_BOARD_H
#include <stdint.h>
#include <stdbool.h>
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
enum { DEMOD_USB = 0, DEMOD_LSB = 1, DEMOD_CW = 2, DEMOD_AM = 3, DEMOD_SAM = 4, DEMOD_FM = 5, DEMOD_DIGI = 6 };   /* as uhsdr_board.h */
#define TUNG_STUB_FILTER_MODES 8   /* the stub's filter modes (AudioFilter_GetFilterModeFromDemodMode gives 0) */
struct stub_ts { uint8_t txrx_mode, tune, tune_power_level, power_level, power_temp, vswr_protection_threshold, ptt_req, dmod_mode,
                 tx_audio_source;
                 bool cw_lsb, digi_lsb; uint8_t digital_mode; uint16_t filter_path;   /* the tune's CW carrier: the user's mode kept */
                 uint16_t filter_path_mem[TUNG_STUB_FILTER_MODES][5];
                 bool tx_stop_req, cw_text_entry; uint8_t cw_keyer_mode; uint32_t cw_sidetone_freq; };   /* test_tuneoff */
/* tune-arms-auto's auto_source_held: test values */
#define TX_AUDIO_MIC   0
#define TX_AUDIO_DIG   3
#define TX_AUDIO_DIGIQ 4
extern struct stub_ts ts;
extern volatile uint8_t pmr171_own_src;   /* own-source: RadioManagement_SwitchTxRx decides it */
bool Board_PttDahLinePressed(void);
bool Board_DitLinePressed(void);
/* the TX switch's pins (pmr171_txswitch_glue.h's inline Pmr171TxSwitch_Pin, pmr171_full_pins.h's
 * PB1 and PA9), which the board header brings in through the HAL: declared only, never written here */
typedef struct { volatile uint32_t ODR; } GPIO_TypeDef;
uint32_t HAL_GetTick(void);
typedef struct { float fwd_pwr, vswr_dampened; } SWRMeter;   /* radio_management.h's, what the glue reads */
extern SWRMeter swrm;
void Board_SetPaBiasValue(uint16_t v);
static inline uint32_t __get_PRIMASK(void) { return 0; }
static inline void __set_PRIMASK(uint32_t x) { (void)x; }
static inline void __disable_irq(void) { }
extern GPIO_TypeDef stub_gpio[2];
#define GPIOA (&stub_gpio[0])
#define GPIOB (&stub_gpio[1])
#define GPIO_PIN_1 ((uint16_t)(1u << 1))
#define GPIO_PIN_9 ((uint16_t)(1u << 9))
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
#endif
