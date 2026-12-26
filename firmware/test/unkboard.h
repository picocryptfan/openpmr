/* SPDX-License-Identifier: GPL-3.0-or-later
 * unknown-board: what test_unknown_board.c (the TX switch) and unkboard_policy.c (the TX policy glue and the board
 * check) share. */
#ifndef UNKBOARD_H
#define UNKBOARD_H
#include <stddef.h>
#include <stdint.h>
#include "expander.h"
#include "rfp_board.h"
#include "txpolicy.h"

/* firmware/rfpath/rfp_board.c and rfp_relays.c built with -DPMR171_TEST_UNKNOWN_BOARD (unkboard_forced.c) */
int forced_rfp_board_identify(const rfp_board_inputs_t *in, rfp_board_t *out);
int forced_rfp_board_mismatch(const rfp_board_inputs_t *in);
int forced_rfp_board_apply(const rfp_board_inputs_t *in, uint8_t answer, rfp_board_t *out);
expander_status_t forced_rfp_relay_startup(expander_t *ex, rfp_board_inputs_t *in, rfp_board_t *b, void (*wait_ms)(unsigned ms));
int forced_rfp_relay_apply(expander_t *ex, const rfp_board_inputs_t *in, uint8_t answer, rfp_board_t *b);
int Pmr171UnknownBoard_TestImage(void);

extern int unk_fails, unk_checks;
/* Start-up's board steps, as Pmr171Expander_Init and Pmr171Expander_ApplyAnswer take them; the board known or not. */
int unk_start(int forced, const rfp_board_inputs_t *in, uint8_t answer);
void unk_range(int range);                     /* 0 regional, 1 filters, 2 wide open; TX lock off */
void unk_receive(void);                        /* the receive filters: the same on an unknown board */
txp_result_t Pmr171TxPolicy_KeyUp(uint32_t dial_freq, uint8_t dmod_mode);
txp_result_t Pmr171TxPolicy_Check(uint32_t dial_freq, uint8_t dmod_mode);
int Pmr171TxPolicy_FreqOk(uint32_t dial_freq, uint8_t dmod_mode);
int unk_mode(int usb0_cw1_fm2_digi3_lsb4_am5_sam6);          /* the policy glue's own number for the mode */
#endif
