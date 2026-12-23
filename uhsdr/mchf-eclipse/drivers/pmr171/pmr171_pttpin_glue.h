/* SPDX-License-Identifier: GPL-3.0-or-later
 * The wired PTT and key lines (firmware/pttpin): set up from the model table,
 * read, and their EXTI edges routed to the PTT path. */
#ifndef PMR171_PTTPIN_GLUE_H
#define PMR171_PTTPIN_GLUE_H
#include <stdint.h>
#include "pttpin.h"

void Pmr171PttPin_Init(void);                 /* once the model is loaded; again on a model change */
/* page-roll: the lines held now count as up until let go: Drop after a stop, Look each pass */
void Pmr171PttPin_Drop(void);
void Pmr171PttPin_Look(void);
_Bool Pmr171PttPin_Held(pttpin_line_t line);   /* false for a line this model doesn't have, or before Init */
_Bool Pmr171PttPin_Raw(pttpin_line_t line);    /* the pin itself, a press that stopped a send too */
void Pmr171PttPin_Exti(uint16_t gpio_pin);    /* from HAL_GPIO_EXTI_Callback */
void Pmr171PttPin_Panel(_Bool down, uint16_t dt_ms);   /* each key scan: the panel's PTT key (code 30) */
void Pmr171PttPin_Irq(unsigned first, unsigned last);   /* an EXTI IRQ handler's lines */

#endif
