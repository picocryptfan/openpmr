/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the USB keyboard on the USB-A port, with the stock's keys (firmware/keys/usbkbd.h). */
#ifndef PMR171_USBKBD_GLUE_H
#define PMR171_USBKBD_GLUE_H
#include <stdint.h>
#include "usbkbd.h"

const char *Pmr171UsbKbd_Poll(void);        /* the main loop, every 10 ms: the keyboard's report; a note to show, or NULL */
uint32_t Pmr171UsbKbd_Held(void);           /* the arrows held, for the key scan, as the panel's own */
int Pmr171UsbKbd_Take(ukb_act_t *a);        /* the next front key or A-CALL, for the key scan; 0 none */
#endif
