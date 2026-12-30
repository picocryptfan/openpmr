/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Si5351's register plans, portable C11, integer math only
 * (docs/hardware-reference.md, "Si5351").
 *
 * The stock keeps the Si5351 as a fixed clock source in receive: PLL B at 32 x the
 * crystal, CLK0 at the crystal (26 MHz) and CLK1 at 22 MHz on, CLK2 off and powered
 * down, register 3 0xFC. In transmit it puts CLK2 on PLL A at 4 x (TX IF + offset),
 * register 3 0xFA. A plan is the list of register writes for one state; the caller
 * sends each write as one burst from reg on. Dividers are a + b/c, exact when the
 * reduced ratio's denominator fits 20 bits, else the closest such fraction. */
#ifndef SI5351_PLAN_H
#define SI5351_PLAN_H
#include <stdint.h>

#define SI5351_PLAN_MAX   8
#define SI5351_FRAC_MAX   1048575u   /* c, 20 bits */
#define SI5351_RX_REG3    0xFCu      /* CLK0, CLK1 enabled; CLK2 disabled */
#define SI5351_TX_REG3    0xFAu      /* CLK0, CLK2 enabled; CLK1 disabled */
#define SI5351_CLK0_HZ    26000000u  /* the crystal itself, through PLL B / 32 */
#define SI5351_CLK1_HZ    22000000u

typedef struct { uint8_t reg, len, val[8]; } si5351_write_t;
typedef struct { uint8_t n; si5351_write_t w[SI5351_PLAN_MAX]; } si5351_plan_t;

/* num/den as a + b/c with c <= SI5351_FRAC_MAX; returns 1 if exact, 0 if the
 * closest fraction, -1 if den is 0. */
int si5351_frac(uint64_t num, uint64_t den, uint32_t *a, uint32_t *b, uint32_t *c);

/* The receive state from the crystal (Hz). Returns 0, or -1 if a divider is out of
 * range. */
int si5351_rx_plan(uint32_t xtal_hz, si5351_plan_t *p);

/* A start's writes: registers 9 and 15 to 0 first (the OEB pin's masks, both PLLs from the crystal: the receive state
 * relies on them, and no reset of the processor brings them back), then the receive state with both PLLs reset, not
 * PLL B alone. Only for a start: the return from a key-up sends the receive state. Never written: register 183, the
 * crystal's load, which would move the frequency, and register 2, the interrupt masks, which nothing here uses: its
 * bits 2-0 are reserved, and it read 0x02 on a radio, not 0. */
int si5351_start_plan(uint32_t xtal_hz, si5351_plan_t *p);

/* The stock's writes before each receive tune (0x0804537c(0), 0x08045110): register 3, PLL B, the CLK1 divider and
 * CLK1's control byte, the receive state's own values, with no PLL reset. After the first write wait
 * SI5351_AGAIN_WAIT_US. */
#define SI5351_AGAIN_WAIT_US 100u
int si5351_rx_again_plan(uint32_t xtal_hz, si5351_plan_t *p);

/* The transmit state: CLK2 at 4 x (tx_if_hz + offset_hz) by the stock's output rule
 * (a third of that above 270 MHz, a fifth above 810 MHz; R /64 up to 500 kHz and /8
 * up to 4 MHz; fractional multisynth from PLL A at 32 x crystal up to 100 MHz,
 * integer /6 up to 150 MHz, /4 above). PLL B, CLK0 and CLK1 are not written.
 * *out_hz gets the asked output (after the third or fifth). Nothing calls it yet:
 * the TX keying job applies it. Returns 0, or -1 if out of range. */
int si5351_tx_plan(uint32_t xtal_hz, uint32_t tx_if_hz, int32_t offset_hz,
                   si5351_plan_t *p, uint32_t *out_hz);
#endif
