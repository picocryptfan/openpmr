/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the serial port each CAT interface uses, keyed by model
 * identity and board variant A as the tune limits are (rfpath/rfp_tune.h), so the
 * TBR-119 and the Q900 get their own rows when theirs differ.
 *
 * From docs/reports/uart-trace.md: the stock sets up UART7 (PF7 TX, PF6 RX) at
 * 9600 8N1 for CAT on every model (one image, no model test at the set-up), most
 * likely the RS-232 jack.  USART3 is left out until its connector is known, and
 * Bluetooth (USART1) is a later job.
 */
#ifndef PMR171_CAT_PORTS_H
#define PMR171_CAT_PORTS_H

#include <stdint.h>
#include "cat_dispatch.h"

#define CAT_PORTS_ANY      0xFFu  /* model or variant A: a row for every one */

typedef struct {
    uint8_t  model, a;          /* 0-7 and 1-3, or CAT_PORTS_ANY              */
    uint8_t  iface;             /* enum cat_iface                             */
    uint8_t  uart;              /* the STM32 U(S)ART number, 7 for UART7      */
    char     rx_port; uint8_t rx_pin;   /* 'F', 6: PF6                         */
    char     tx_port; uint8_t tx_pin;   /* 'F', 7: PF7                         */
    uint32_t baud;              /* the stock's baud, 8N1                      */
} cat_port_t;

/* The row for (model, a, iface): an exact one first, then the model's any-A row,
 * then the row for every model.  Returns 1 and fills *out, or 0 when the iface
 * has no serial port on that board (USB, or a port not known yet). */
int cat_port_for(uint8_t model, uint8_t a, enum cat_iface iface, cat_port_t *out);

#endif /* PMR171_CAT_PORTS_H */
