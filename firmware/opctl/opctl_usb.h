/* SPDX-License-Identifier: GPL-3.0-or-later
 * usb-control: the "USB control" setting's values and its default, apart from opctl.h so UHSDR's store
 * table (ui_configuration.c) can take the default without <stdbool.h> (the bool order check). */
#ifndef OPCTL_USB_H
#define OPCTL_USB_H
/* The "USB control" setting (Links): Ask, the prompt on the radio as on every port; Allow, a CONTROL
 * on USB is granted at once.  Bluetooth and every other port keep the prompt whatever it says. */
enum opctl_usb { OPCTL_USB_ASK = 0, OPCTL_USB_ALLOW = 1 };
#define OPCTL_USB_DEFAULT  OPCTL_USB_ALLOW /* the setting's default: Allow (the owner, 10 Dec 2026); OPCTL_USB_ASK for the prompt */
#endif
