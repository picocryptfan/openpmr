/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: pmr171_oproto_glue.h includes it; the send glue needs nothing from it. */
#ifndef SENDGLUE_STUB_CDC_H
#define SENDGLUE_STUB_CDC_H
#include <stdint.h>
typedef struct { uint8_t dtr, rts; } CdcVcp_CtrlLines_t;
#endif
