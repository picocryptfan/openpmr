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
/* RTTY and PSK: is TX the PTT line's, to end when it's let go? Asked at every TX request, before it is made: a line's
 * request then sets it; another's leaves it while the line's TX is on or asked for, and else clears what is left of it */
_Bool pttpin_line_tx(_Bool line, _Bool tx, _Bool asked);

/* The front panel's PTT key: key code 30, the matrix pair PD13 driven, PH6 read
 * (docs/reports/keys-fix.md, item 2).  The stock's code 30 raises the same TX request as
 * the mic PTT; ours keys while held and unkeys on release, as the mic PTT does.  It is
 * read by the main loop's key scan, not a pin of its own, so its level is held only while
 * scans keep seeing it: if the scans stop for PTTPIN_PANEL_STALE_MS it reads released and
 * TX ends by the release path; a key still down when the scans come back gives no new press.
 * Released first (keys-fix round 2, Aram's review of #213): a press counts only once scans
 * have seen the key released for the debounce time since pttpin_panel_init and since the
 * last gap of PTTPIN_PANEL_STALE_MS or more between scans (the times its state is not known).
 * A key held or stuck at power-on gives neither a press nor a held level until it is let go
 * and pressed again, as the mic PTT, keyed by its falling edge alone, gives no edge for a
 * press held from power-on. */
#define PTTPIN_PANEL_DEBOUNCE_MS 20u    /* as keys_default_timing's */
#define PTTPIN_PANEL_STALE_MS    300u
typedef struct {
    uint16_t same_ms;            /* how long raw has read the same */
    uint8_t raw;                 /* the last scan's raw level */
    uint8_t seen_up;             /* seen released since init or the last gap: a press counts */
    volatile uint8_t down;       /* the debounced level, read by the release poll (SysTick) */
    volatile uint32_t until;     /* down counts as held until this ms clock */
    uint8_t blind;               /* up before the last gap and not seen up since: a press now is from in it */
    uint8_t late;                /* such a press is due (pttpin_panel_late) */
    volatile uint8_t stop;       /* down, by a press that stopped a send: never a held level (pttpin_panel_stops) */
    uint32_t up_ms;              /* the last scan that saw it up for the debounce time: a press since began after it */
} pttpin_panel_t;
void pttpin_panel_init(pttpin_panel_t *p);
/* the main loop stood still (a flash erase): what is down after it isn't known to be a press to talk */
void pttpin_panel_gap(pttpin_panel_t *p);
/* One key scan: raw the key's bit, dt_ms since the last scan, now the ms clock.  True once
 * on the debounced press: the caller does pttpin_edge(PTTPIN_LINE_PTT, ...)'s actions. */
_Bool pttpin_panel_step(pttpin_panel_t *p, _Bool raw, uint16_t dt_ms, uint32_t now);
/* Down and seen by a scan in the last PTTPIN_PANEL_STALE_MS: ORed into the PTT line's held. */
_Bool pttpin_panel_held(const pttpin_panel_t *p, uint32_t now);
/* After a step: true once when the key went down in a gap between scans, debounced. It may stop a send and never keys. */
_Bool pttpin_panel_late(pttpin_panel_t *p);
/* This press, or late one, stopped a send: until it is let go it isn't held, and pttpin_panel_stopping is true of it. */
void pttpin_panel_stops(pttpin_panel_t *p, uint32_t now);
_Bool pttpin_panel_stopping(const pttpin_panel_t *p, uint32_t now);

#endif
