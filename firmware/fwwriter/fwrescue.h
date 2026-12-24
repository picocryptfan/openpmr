/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwrescue: the update writer opened by the start-up code after SC_LIMIT starts that didn't finish
 * (startcount.h): its screen's words, the supply's scale and when the power key may switch off.
 * Portable; the registers are the fork's (drivers/pmr171/fwprog/fwprog_rescue.c). */
#ifndef FWRESCUE_H
#define FWRESCUE_H
#include <stdint.h>

#define FWR_ROWS 7u
#define FWR_COLS 26u           /* the writer's screen: 26 characters a row (fpl_line) */

/* Row 0-6 of the rescue screen. fault_pc: where the last fault was, 0 when no fault was recorded. tx_off: every
 * expander took its receive levels and expander 2's TX bits read back low; else the last row says it isn't confirmed. */
const char *fwr_row(unsigned row, uint32_t fault_pc, int tx_off, char buf[FWR_COLS + 1u]);
/* How long the rescue still waits, in seconds, before it starts the radio by itself: quiet_ms since an image
 * was last offered (UPDATE_BEGIN) or since it opened, 5 minutes in the first rescue, 5 more in each one after it, an hour at most; 0: now. */
#define FWR_WAIT_MS 300000u
uint32_t fwr_left_s(uint8_t openings, uint32_t quiet_ms);
/* Row 4: "NORMAL START IN 4:59" */
const char *fwr_count(uint32_t left_s, char buf[FWR_COLS + 1u]);
/* The supply in mV from a 12-bit count on PA6: 2.5 V reference, 21:1 divider (firmware/meters, VOLTMETER
 * at its default). 0 for no reading, which refuses an update as a low battery does. */
uint16_t fwr_supply_mv(uint32_t count);
/* The power key switches off only while no update has begun: enum fw_state. */
int fwr_may_switch_off(uint8_t state);

#endif
