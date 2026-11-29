/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: USB ids and strings (usb_ident.h).
 */
#include "usb_ident.h"

#define GHDZ_VID 0x5680u
#define GHDZ_PID 0x5740u
#define GHDZ_MFR "GHDZ Community"
#define PMR171_PRODUCT   "USB  PMR-171"       /* two spaces, as the stock */
#define PMR171_INTERFACE "PMR-171 Audio Com"

/* The PMR-171 row is first: usb_ident() falls back to it. */
const usb_ident_row_t usb_ident_rows[] = {
    { USB_IDENT_PMR171, USB_IDENT_ANY_A, 1, GHDZ_VID, GHDZ_PID, GHDZ_MFR, PMR171_PRODUCT, PMR171_INTERFACE },
    /* unknown: Q900 ids and strings not traced, PMR-171 values for now */
    { 0, USB_IDENT_ANY_A, 0, GHDZ_VID, GHDZ_PID, GHDZ_MFR, PMR171_PRODUCT, PMR171_INTERFACE },
    /* unknown: TBR-119 ids and strings not traced, PMR-171 values for now */
    { 3, USB_IDENT_ANY_A, 0, GHDZ_VID, GHDZ_PID, GHDZ_MFR, PMR171_PRODUCT, PMR171_INTERFACE },
};

const unsigned usb_ident_row_count = sizeof usb_ident_rows / sizeof usb_ident_rows[0];

const usb_ident_row_t *usb_ident(uint8_t model, uint8_t a)
{
    const usb_ident_row_t *any = 0;
    for (unsigned i = 0; i < usb_ident_row_count && a <= 3u; i++) {
        const usb_ident_row_t *r = &usb_ident_rows[i];
        if (r->model != model)
            continue;
        if (r->a == a)
            return r;
        if (r->a == USB_IDENT_ANY_A && !any)
            any = r;
    }
    return any ? any : &usb_ident_rows[0];
}
