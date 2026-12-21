/* SPDX-License-Identifier: GPL-3.0-or-later
 * pttpin: the wired PTT and key lines as the stock reads them
 * (docs/reports/tx-static.md, "Findings so far").  The pins sit in a table keyed
 * by model id and board variant; a falling edge's actions and the polled
 * release with its hold are decided here, with no hardware, so the host tests
 * cover them.  The glue (drivers/pmr171/pmr171_pttpin_glue.c) sets the pins up
 * and does the actions.
 */
#ifndef PTTPIN_H
#define PTTPIN_H
#include <stdint.h>

#define PTTPIN_ANY_VARIANT   0u
#define PTTPIN_PMR171        6u     /* the stock's model identity of the PMR-171 (as TXPR_PMR171) */
#define PTTPIN_NO_PORT       0xffu  /* a line this model doesn't have */
/* The stock unkeys once its counter passes the release time + 3 ticks; its tick
 * length is not known.  We take the count, 3, in our own loop's ticks:
 * RadioManagement_HandlePttOnOff's clock, HAL_GetTick() / 10, so 10 ms each. */
#define PTTPIN_RELEASE_TICKS 3
#define PTTPIN_IDLE          (-1)   /* no release deadline running */

typedef struct { uint8_t port, pin; } pttpin_pin_t;   /* port 0 = A, 1 = B ... */

typedef enum {
    PTTPIN_LINE_NONE = 0,
    PTTPIN_LINE_PTT,     /* the mic PTT: keys in every mode */
    PTTPIN_LINE_DAH,     /* UHSDR's PTT/dah line: the straight key; CW-type modes only */
    PTTPIN_LINE_DIT      /* UHSDR's dit line; CW-type modes only */
} pttpin_line_t;

typedef struct {
    uint8_t      model, variant;   /* variant 0: any */
    pttpin_pin_t ptt, dah, dit;
} pttpin_row_t;

/* What a falling edge does, in this order */
#define PTTPIN_DO_PRESS 1u   /* Pmr171Ptt_Press: an automatic send stops */
#define PTTPIN_DO_TX    2u   /* RadioManagement_Request_TxOn: the TX checks run there */
#define PTTPIN_DO_DAH   4u   /* CwGen_DahIRQ */
#define PTTPIN_DO_DIT   8u   /* CwGen_DitIRQ */

typedef struct {
    _Bool cw_type;    /* CW, RTTY, PSK or CW text entry: the stock's "CW-type" modes */
    _Bool straight;   /* keyer mode straight (the stock's KEY) */
    _Bool rx_only;    /* UHSDR's TX_DISABLE_RXMODE */
} pttpin_mode_t;

const pttpin_row_t *pttpin_row(uint8_t model, uint8_t variant);   /* NULL: no row */
pttpin_line_t pttpin_line(const pttpin_row_t *r, uint16_t exti_pin);  /* the EXTI callback's pin mask */
unsigned pttpin_edge(pttpin_line_t line, _Bool pressed, const pttpin_mode_t *m);
/* The release, polled while keyed: held is the stock's "PTT held" (PTT or the
 * straight-key line low).  True when TX ends; a new press cancels the deadline. */
_Bool pttpin_release(int64_t *deadline, _Bool held, int64_t now);

/* The front panel's PTT key: key code 30, the matrix pair PD13 driven, PH6 read
 * (docs/reports/keys-fix.md, item 2).  The stock's code 30 raises the same TX request as
 * the mic PTT; ours keys while held and unkeys on release, as the mic PTT does.  It is
 * read by the main loop's key scan, not a pin of its own, so its level is held only while
 * scans keep seeing it: if the scans stop for PTTPIN_PANEL_STALE_MS it reads released and
 * TX ends by the release path; a key still down when the scans come back gives no new press. */
#define PTTPIN_PANEL_DEBOUNCE_MS 20u    /* as keys_default_timing's */
#define PTTPIN_PANEL_STALE_MS    300u
typedef struct {
    uint16_t same_ms;            /* how long raw has read the same */
    uint8_t raw;                 /* the last scan's raw level */
    volatile uint8_t down;       /* the debounced level, read by the release poll (SysTick) */
    volatile uint32_t until;     /* down counts as held until this ms clock */
} pttpin_panel_t;
void pttpin_panel_init(pttpin_panel_t *p);
/* One key scan: raw the key's bit, dt_ms since the last scan, now the ms clock.  True once
 * on the debounced press: the caller does pttpin_edge(PTTPIN_LINE_PTT, ...)'s actions. */
_Bool pttpin_panel_step(pttpin_panel_t *p, _Bool raw, uint16_t dt_ms, uint32_t now);
/* Down and seen by a scan in the last PTTPIN_PANEL_STALE_MS: ORed into the PTT line's held. */
_Bool pttpin_panel_held(const pttpin_panel_t *p, uint32_t now);

#endif
