/* SPDX-License-Identifier: GPL-3.0-or-later
 * The wired PTT and key lines: PG10 (mic PTT), PC2 and PB8 (paddles) on the
 * PMR-171, from firmware/pttpin's table keyed by model id and variant.  Inputs
 * with pull-up, EXTI on the falling edge, as the stock sets them up
 * (docs/pin-map.md).  A press goes to the same path as UHSDR's PTT/dah line:
 * Pmr171Ptt_Press, then RadioManagement_Request_TxOn, whose TX checks run in
 * RadioManagement_SwitchTxRx before anything switches.  Unlike the stock, which
 * sets PA9 in this interrupt before its checks, nothing switches here.
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cw_gen.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_full_pins.h"
#include "pmr171_pttpin_glue.h"
#include "pmr171_pttstop_glue.h"
#include "uitime.h"

static const pttpin_row_t *row;     /* NULL: no row, nothing set up, nothing read */

static GPIO_TypeDef *port_of(uint8_t p)
{
    static GPIO_TypeDef *const ports[] = { GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH, GPIOI };
    return p < sizeof ports / sizeof ports[0] ? ports[p] : NULL;
}

#define LINE_IRQ_PRIO 14u           /* the three lines' interrupts: UHSDR's paddle priority */

static uint8_t up;                  /* bit per pttpin_line_t: set up */

static inline __attribute__((always_inline)) void in_irq(GPIO_TypeDef *port, uint32_t pin, IRQn_Type irq)
{
    GPIO_InitTypeDef g = { 0 };
    g.Pin = pin;
    g.Mode = GPIO_MODE_IT_FALLING;
    g.Pull = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &g);                 /* also points the EXTI line at this port */
    HAL_NVIC_SetPriority(irq, LINE_IRQ_PRIO, 0);
    HAL_NVIC_EnableIRQ(irq);
}

/* The table picks the pins; each one this glue can set up is a constant here and an
 * allow-list entry in pmr171_full_pins.h, for tools/check-pmr171-pins.py.  Any other
 * pin isn't set up and reads as up. */
static inline __attribute__((always_inline)) unsigned setup(pttpin_pin_t p)
{
    if (p.port == 6u && p.pin == 10u)
        in_irq(PMR171_FULL_PTT_PORT, PMR171_FULL_PTT_PIN, EXTI15_10_IRQn);
    else if (p.port == 2u && p.pin == 2u)
        in_irq(PMR171_FULL_KEY_DAH_PORT, PMR171_FULL_KEY_DAH_PIN, EXTI2_IRQn);
    else if (p.port == 1u && p.pin == 8u)
        in_irq(PMR171_FULL_KEY_DIT_PORT, PMR171_FULL_KEY_DIT_PIN, EXTI9_5_IRQn);
    else
        return 0u;
    return 1u;
}

__attribute__((noinline)) void Pmr171PttPin_Init(void)   /* the pin check looks for the set-ups here */
{
    const pttpin_row_t *r = pttpin_row(pmr171_rfpath_model, PTTPIN_ANY_VARIANT);
    if (r == NULL || r == row)
        return;                              /* no row: the lines stay as they are, read as up */
    up = (uint8_t)((setup(r->ptt) << PTTPIN_LINE_PTT) | (setup(r->dah) << PTTPIN_LINE_DAH)
                   | (setup(r->dit) << PTTPIN_LINE_DIT));
    row = r;
}

/* the front panel's PTT key (code 30), from the key scan; zeroed at start-up as
 * pttpin_panel_init leaves it: not yet seen released, so a key held at power-on keys nothing */
static pttpin_panel_t panel;

/* page-roll: lines held when the main loop's stop for an erase ended: up until they have been up (uitime_line_stale) */
static uitime_line_t was[PTTPIN_LINE_DIT + 1];
static volatile uint8_t stale;
static _Bool pin_held(pttpin_line_t line);

void Pmr171PttPin_Drop(void)      /* interrupts off */
{
    for (unsigned l = PTTPIN_LINE_PTT; l <= PTTPIN_LINE_DIT; l++) {
        was[l] = (uitime_line_t){ .stale = pin_held((pttpin_line_t)l) };
        stale = (uint8_t)((stale & ~(1u << l)) | (unsigned)was[l].stale << l);
    }
    pttpin_panel_gap(&panel);                /* the panel's PTT key too: let go and pressed again. One pressed in the erase stops a send */
}

void Pmr171PttPin_Look(void)      /* the main loop, each pass; nothing else writes them after the drop */
{
    for (unsigned l = PTTPIN_LINE_PTT; stale != 0u && l <= PTTPIN_LINE_DIT; l++)
        if (!uitime_line_stale(&was[l], pin_held((pttpin_line_t)l), HAL_GetTick()))
            stale = (uint8_t)(stale & ~(1u << l));
}

static _Bool line_stale(pttpin_line_t line) { return line <= PTTPIN_LINE_DIT && (stale & (1u << line)) != 0u; }

static _Bool pin_held(pttpin_line_t line)
{
    if (row == NULL || line > PTTPIN_LINE_DIT || !(up & (1u << line)))
        return false;                        /* an unset pin reads 0, which would be "held" */
    const pttpin_pin_t p = line == PTTPIN_LINE_PTT ? row->ptt
                         : line == PTTPIN_LINE_DAH ? row->dah
                         : line == PTTPIN_LINE_DIT ? row->dit
                         : (pttpin_pin_t){ PTTPIN_NO_PORT, 0 };
    GPIO_TypeDef *port = port_of(p.port);
    return port != NULL && p.pin < 16u && (port->IDR & (1u << p.pin)) == 0u;   /* active low */
}

/* the panel's PTT key is the mic PTT's: "PTT held" for the release poll and every reader */
static _Bool panel_held(pttpin_line_t line)
{
    return line == PTTPIN_LINE_PTT && row != NULL && pttpin_panel_held(&panel, HAL_GetTick());
}

_Bool Pmr171PttPin_Raw(pttpin_line_t line)
{
    return pin_held(line) || panel_held(line) || (line == PTTPIN_LINE_PTT && row != NULL && pttpin_panel_stopping(&panel, HAL_GetTick()));
}

/* a PTT press that stopped a send, the mic's or the panel key's, reads as up until it's let go: nothing keys on it.
 * The same for a line held since a flash erase's stop */
_Bool Pmr171PttPin_Held(pttpin_line_t line)
{
    return ((pin_held(line) && !line_stale(line)) || panel_held(line)) && !(line == PTTPIN_LINE_PTT && Pmr171PttStop_Taken());
}

/* A press's actions, the same for the mic's edge and the panel key's press: the TX request
 * goes to RadioManagement_Request_TxOn*, whose switch runs the TX checks (TX lock, TX range,
 * every protection) before anything keys. old: held since a flash erase's stop: it still stops a send, and keys nothing. */
static void press(pttpin_line_t line, _Bool held, _Bool old)
{
    const pttpin_mode_t m = {
        .cw_type = ts.dmod_mode == DEMOD_CW || is_demod_rtty() || is_demod_psk() || ts.cw_text_entry,
        .straight = ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT,
        .rx_only = RadioManagement_IsTxDisabledBy(TX_DISABLE_RXMODE),
    };
    const unsigned act = pttpin_edge(line, held, &m);
    if (line == PTTPIN_LINE_PTT && (act & PTTPIN_DO_PRESS) && Pmr171PttStop_Press())
        return;                              /* it stopped a send: no TX request, no CW element */
    if (old)
        return;
    if (act & PTTPIN_DO_PRESS)
        Pmr171Ptt_Press();                   /* stops any automatic send first */
    if (line != PTTPIN_LINE_PTT && held && Pmr171PttStop_PadWakes())
        return;                              /* it woke the radio (CAT 0x0C): no TX request, no element kept for the next over */
    if (act & PTTPIN_DO_TX)
        (line == PTTPIN_LINE_PTT ? RadioManagement_Request_TxOnLine      /* vu-exp2: the paddle keeps */
                                 : RadioManagement_Request_TxOnPaddle)(); /* the last source; the TX checks run at the switch, before anything keys */
#ifndef PMR171_RX_ONLY
    if (line != PTTPIN_LINE_PTT && (act & PTTPIN_DO_TX))
        CwGen_PaddleTap(line == PTTPIN_LINE_DAH);   /* RTTY and PSK: a tap shorter than the key-up is sent too */
#endif
    if (act & PTTPIN_DO_DAH)
        CwGen_DahIRQ();
    if (act & PTTPIN_DO_DIT)
        CwGen_DitIRQ();
    if (act & PTTPIN_DO_TX)
        CwGen_KeyAsked();                    /* cw-key-memory: CW keeps what is keyed till TX is up */
}

void Pmr171PttPin_Exti(uint16_t gpio_pin)
{
    const pttpin_line_t line = pttpin_line(row, gpio_pin);
    press(line, pin_held(line), line_stale(line));
}

void Pmr171PttPin_Panel(_Bool down, uint16_t dt_ms)
{
    if (row == NULL)
        return;                          /* before Init: the mic's lines aren't set up either */
    const _Bool talk = pttpin_panel_step(&panel, down, dt_ms, HAL_GetTick());
    const _Bool late = pttpin_panel_late(&panel);   /* from in a gap between scans: it stops a send, and never keys */
    if (!talk && !late)
        return;
    /* The mic PTT's press, through the same TX request. The mic's and the paddles' interrupts run press() too, so
     * they wait until this one is done, and then run: an edge isn't lost, and a cancel or a TX request never starts
     * inside another. By priority, not all interrupts off: the audio goes on while closing FM writes the expander. */
    const uint32_t basepri = __get_BASEPRI();
    __set_BASEPRI(LINE_IRQ_PRIO << (8u - __NVIC_PRIO_BITS));
    if (line_stale(PTTPIN_LINE_PTT))
        Pmr171PttStop_OtherKey();            /* the mic's line is held since an erase: this press isn't its bounce */
    /* First as a stop, dated by the last scan that saw the key up: the finger came down since, at a time no one saw.
     * Such a press never reads as held, so no slow pass can turn it into a key-up. */
    if (Pmr171PttStop_PressSince(panel.up_ms))
        pttpin_panel_stops(&panel, HAL_GetTick());
    else if (talk)
        press(PTTPIN_LINE_PTT, true, false);
    __set_BASEPRI(basepri);
}

void Pmr171PttPin_Irq(unsigned first, unsigned last)
{
    for (unsigned n = first; n <= last && n < 16u; n++)
        HAL_GPIO_EXTI_IRQHandler((uint16_t)(1u << n));   /* acts only on a pending line */
}
