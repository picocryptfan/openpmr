/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the serial port table (cat_ports.h). */
#include "cat_ports.h"

static const cat_port_t rows[] = {
    /* every model: the stock's UART7 set-up is the same in its one image */
    { CAT_PORTS_ANY, CAT_PORTS_ANY, CAT_IF_RS232, 7, 'F', 6, 'F', 7, 9600u },
};

int cat_port_for(uint8_t model, uint8_t a, enum cat_iface iface, cat_port_t *out)
{
    static const uint8_t want_a[3] = { 0, CAT_PORTS_ANY, CAT_PORTS_ANY };
    const uint8_t want_m[3] = { model, model, CAT_PORTS_ANY };
    for (int pass = 0; pass < 3; pass++) {
        const uint8_t wa = pass == 0 ? a : want_a[pass];
        for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) {
            const cat_port_t *r = &rows[i];
            if (r->iface == (uint8_t)iface && r->model == want_m[pass] && r->a == wa) {
                *out = *r;
                return 1;
            }
        }
    }
    return 0;
}
