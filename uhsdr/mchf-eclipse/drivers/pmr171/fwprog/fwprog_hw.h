/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The serial update's writer program (docs/serial-update.md §1): runs from ITCM and DTCM, polls,
   owns the flash, the two links and the screen until it resets the radio. */
#ifndef FWPROG_HW_H
#define FWPROG_HW_H
#include <stddef.h>
#include <stdint.h>
#include "stm32h7xx.h"
#include "fw_handoff.h"

uint32_t fp_now_ms(void);
void fp_kick(void);              /* the IWDG */
void fp_service(void);           /* kick, drain the module's UART, poll USB's control and OUT: never the dispatch */
void fp_delay_ms(uint32_t ms);   /* serving all the while */
void fp_set_core_hz(uint32_t hz);

void fpu_init(const fw_handoff_t *h);   /* the app's USB device back, after a 200 ms disconnect */
void fpu_core(void);                    /* boot-rescue: the core and its PHY from reset, before fpu_init */
void fpu_poll(void);
size_t fpu_read(uint8_t *dst, size_t cap);
int fpu_send(const uint8_t *p, size_t n);   /* 0, or -1 dropped (not configured, or the host not reading) */
int fpu_idle(void);                     /* the last IN transfer has left */
uint32_t fpu_resets(void);              /* bus resets so far: a new one is a lost link */

void fpl_init(void);
void fpl_line(int row, const char *s, uint16_t fg);   /* rows 0-6 of 32 px, 26 characters */
void fpl_bar(uint32_t num, uint32_t den);
void fpl_panel(const uint8_t *table, uint32_t len);   /* boot-rescue: the panel's start-up table, before fpl_init */

/* boot-rescue (fwprog_rescue.c): the radio from reset, TX off, up to the panel's start and USB's core */
void fpr_start(const fw_handoff_t *h);
void fpr_update_pins(const fw_handoff_t *h);   /* the first step of an update: the lines the block names, held */
extern uint16_t fpr_ex_pins[8];  /* the expanders' pins as read back once at the start, for the probe (L6) */
extern uint8_t fpr_ex_read;      /* bit n: expander n's were read */
int fpr_tx_off(void);            /* all eight expanders took their start-up levels and expander 2's TX bits read low */
void fpr_light(void);            /* the backlight on */
void fpr_update_adc(void);       /* an update: ADC1 as fpr_start leaves it, for fpr_supply_mv */
uint16_t fpr_supply_mv(void);    /* 0: no reading */
int fpr_off_asked(void);         /* polled: 1 once the power key was held 3 s */
void fpr_off(void) __attribute__((noreturn));

#endif
