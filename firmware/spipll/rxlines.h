/* SPDX-License-Identifier: GPL-3.0-or-later */
/* rxlines: the receive chip's three lines (SPI4: select, clock, data) and the levels they rest at, by model and board,
 * as the TX table (firmware/txswitch). They float from a processor reset until something drives them. A board with no
 * row has none held: its lines stay as the reset leaves them, until the receive chip's own set-up. The PMR-171's:
 * docs/pin-map.md, PB10, PE2 and PE6, the same on every board variant. Portable, no hardware. */
#ifndef RXLINES_H
#define RXLINES_H
#include <stddef.h>
#include <stdint.h>

#define RXL_LINES        3u
#define RXL_ANY_VARIANT  0u
#define RXL_PMR171       6u      /* the stock's model id, as TXSW_PMR171 */
enum { RXL_SEL = 0, RXL_SCK, RXL_MOSI };    /* the select first: with it high the chip ignores the other two */

typedef struct { uint8_t port, pin, high; } rxl_line_t;                                 /* port 0 = A */
typedef struct { uint8_t model, variant; rxl_line_t line[RXL_LINES]; } rxl_row_t;       /* variant 0: any */

/* NULL: no row */
static inline const rxl_row_t *rxl_row(uint8_t model, uint8_t variant)
{
    static const rxl_row_t rows[] = {
        { RXL_PMR171, RXL_ANY_VARIANT, { { 1, 10, 1 }, { 4, 2, 0 }, { 4, 6, 0 } } },
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (rows[i].model == model && (rows[i].variant == RXL_ANY_VARIANT || rows[i].variant == variant)) return &rows[i];
    return NULL;
}
#endif
