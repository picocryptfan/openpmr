/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for usb_ident: every model and variant gets a row, the PMR-171 row
 * holds the stock's ids and strings, the Q900 and TBR-119 rows are marked
 * unknown, and an unknown or unset model gets the PMR-171 row.
 */
#include <stdio.h>
#include <string.h>
#include "usb_ident.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int is_pmr171_values(const usb_ident_row_t *r)
{
    return r->vid == 0x5680u && r->pid == 0x5740u
        && strcmp(r->manufacturer, "GHDZ Community") == 0
        && strcmp(r->product, "USB  PMR-171") == 0
        && strcmp(r->interface, "PMR-171 Audio Com") == 0;
}

int main(void)
{
    /* every model 0-7, every variant (any, 1-3): a row, PMR-171 values for now */
    for (unsigned m = 0; m < 8; m++)
        for (unsigned a = 0; a <= 3; a++) {
            const usb_ident_row_t *r = usb_ident((uint8_t)m, (uint8_t)a);
            CHECK(r != NULL, "model %u a %u: no row", m, a);
            if (!r)
                continue;
            CHECK(is_pmr171_values(r), "model %u a %u: not the PMR-171 values", m, a);
            if (m == 6 || m == 0 || m == 3)
                CHECK(r->model == m, "model %u a %u: got model %u's row", m, a, r->model);
            else
                CHECK(r->model == USB_IDENT_PMR171, "model %u a %u: not the PMR-171 row", m, a);
        }

    const usb_ident_row_t *p = usb_ident(USB_IDENT_PMR171, USB_IDENT_ANY_A);
    CHECK(p->known == 1, "PMR-171 row not marked known");
    CHECK(usb_ident(0, 0)->known == 0, "Q900 row should be marked unknown");
    CHECK(usb_ident(3, 0)->known == 0, "TBR-119 row should be marked unknown");

    /* unset (0xFF), out of range, bad variant: the PMR-171 row */
    CHECK(usb_ident(0xFFu, 0) == p, "unset model: not the PMR-171 row");
    CHECK(usb_ident(8, 1) == p, "model 8: not the PMR-171 row");
    CHECK(usb_ident(0, 4) == p, "variant 4: not the PMR-171 row");

    /* every row: strings fit a USB string descriptor (UHSDR's USBD_MAX_STR_DESC_SIZ 512) */
    for (unsigned i = 0; i < usb_ident_row_count; i++) {
        const usb_ident_row_t *r = &usb_ident_rows[i];
        CHECK(r->model < 8 && r->a <= 3, "row %u: bad keys", i);
        CHECK(strlen(r->manufacturer) * 2 + 2 <= 255 && strlen(r->product) * 2 + 2 <= 255
              && strlen(r->interface) * 2 + 2 <= 255, "row %u: string too long", i);
    }

    if (fails) { printf("test_usbid: %d failures\n", fails); return 1; }
    printf("test_usbid: ok\n");
    return 0;
}
