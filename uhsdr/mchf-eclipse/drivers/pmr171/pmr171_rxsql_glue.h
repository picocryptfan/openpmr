/* SPDX-License-Identifier: GPL-3.0-or-later
 * The speaker's squelch outside FM (firmware/rxsql) on the receive audio interrupt. A decoder, the app and the computer
 * hear all the time: only what goes to the codec is quieted. */
#ifndef PMR171_RXSQL_GLUE_H
#define PMR171_RXSQL_GLUE_H
#include <stdint.h>   /* no <stdbool.h>: UHSDR's bool is another type in the files that read this */
#define PMR171_RXSQL_MAX 20
extern uint8_t pmr171_rxsql;   /* EEPROM_PMR171_RXSQL: 0 off (the default), 1-20 */
void Pmr171RxSql_Feed(const float *i, const float *q, uint32_t n, uint32_t fs);   /* the filter's output, ahead of the AGC */
uint8_t Pmr171RxSql_Cut(const float *l, const float *r, float *cut_l, float *cut_r, uint32_t n);   /* 0: nothing to take off */
volatile uint8_t *Pmr171RxSql_Now(void);   /* the squelch of the mode the radio is in: FM's (ts.fm_sql_threshold) or this one. The panels, CAT 0x15 and 0x2E */
uint8_t Pmr171RxSql_Shut(void);   /* receiving, and the mode's squelch, or FM's tone squelch, keeps the speaker quiet: the main view's "SQL" */
#endif
