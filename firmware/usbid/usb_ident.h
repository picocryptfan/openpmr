/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the USB-C device's ids and strings, keyed by model
 * identity and board variant A (the same keys as rfp_tune.h), so the PC sees
 * the stock's device and the stock PC software finds its port unchanged.
 * PMR-171 values from docs/reports/usb-trace.md.  The Q900 and TBR-119 strings
 * are unknown (the traced image holds only the PMR-171 ones): their rows carry
 * the PMR-171 values with known = 0 until a trace of their firmware.
 */
#ifndef USB_IDENT_H
#define USB_IDENT_H
#include <stdint.h>

#define USB_IDENT_ANY_A   0u    /* a row for every variant A of its model */
#define USB_IDENT_PMR171  6u    /* model identity of the PMR-171 (rfp_tune.c) */

typedef struct {
    uint8_t     model;         /* 0-7 */
    uint8_t     a;             /* 1-3, or USB_IDENT_ANY_A */
    uint8_t     known;         /* 1: traced in that model's stock image; 0: PMR-171 values */
    uint16_t    vid, pid;
    const char *manufacturer, *product, *interface;
} usb_ident_row_t;

extern const usb_ident_row_t usb_ident_rows[];
extern const unsigned        usb_ident_row_count;

/* The row for (model, a): an exact one first, then the model's any-A row, then
 * the PMR-171 row (model unset, out of range or without a row).  Never NULL. */
const usb_ident_row_t *usb_ident(uint8_t model, uint8_t a);

#endif /* USB_IDENT_H */
