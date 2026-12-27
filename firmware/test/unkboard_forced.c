/* SPDX-License-Identifier: GPL-3.0-or-later
 * unknown-board: the board check and the relay start-up as the unknown-board test image builds them, under names of
 * their own, beside the release's in one test. */
#define PMR171_TEST_UNKNOWN_BOARD 1
#define rfp_board_rows        forced_rfp_board_rows
#define rfp_board_row_count   forced_rfp_board_row_count
#define rfp_board_identify    forced_rfp_board_identify
#define rfp_board_mismatch    forced_rfp_board_mismatch
#define rfp_board_apply       forced_rfp_board_apply
#define rfp_board_steps_model forced_rfp_board_steps_model
#define rfp_board_saved_match forced_rfp_board_saved_match
#define rfp_board_known       forced_rfp_board_known
#define rfp_board_name        forced_rfp_board_name
#define rfp_board_label       forced_rfp_board_label
#define rfp_relay_startup     forced_rfp_relay_startup
#define rfp_relay_apply       forced_rfp_relay_apply
#include "../rfpath/rfp_board.c"
#include "../rfpath/rfp_relays.c"
