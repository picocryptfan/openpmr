/* wattset: the power held in one of two forms, watts or a saved step, whichever was set last
 * (docs/reports/watts-power.md). The rules only: the drive for either form, the step kept beside a figure in watts
 * for older builds, what the store and a channel hold, the percent, and the next stop up or down.
 *
 * A saved step, and watts an older build saved, take pwrtab_tx_factor_held as they always did, to the bit. Watts set
 * by this build (built) take the built-in table (wattstab) on a band where the user's own table is empty; a filled
 * user table keeps its rule. A band with neither runs on the step kept beside the figure.
 *
 * Watts are 0.1 W (dw), the peak in SSB and AM, the carrier in every other mode. Main loop only (wattstab.h).
 * Portable C11, no hardware. */
#ifndef WATTSET_H
#define WATTSET_H

#include <stdint.h>
#include "pwrtab.h"
#include "wattstab.h"

#define WATTSET_MAX_DW 200u         /* 20 W: the most the table and a channel hold */

/* The store (EEPROM_PMR171_PWR_W): 0 a step, 10-500 watts an older build set, bit 15 and 1-200 watts set by this one.
 * An older build finds bit 15 out of its range and reads 0: the step kept beside it, never the figure. */
#define WATTSET_BUILT     0x8000u
#define WATTSET_STORE_MAX (WATTSET_BUILT | WATTSET_MAX_DW)
uint16_t wattset_pack(uint16_t dw, int built);
uint16_t wattset_unpack(uint16_t v, uint8_t *built);    /* dw; 0, a step, for anything else */

/* A channel's step byte with its top bit set holds one of 46 figures: 0.1-2.0 W by 0.1, to 10 W by 0.5, to 20 W by 1. */
#define WATTSET_CHAN_BIT  0x80u
#define WATTSET_CHAN_N    46u
uint8_t wattset_chan_byte(uint16_t dw);     /* the figure at or under dw; 0 under 0.1 W */
uint16_t wattset_chan_dw(uint8_t byte);     /* 0: a step, or a byte no build of ours wrote */

/* What a key-up on a band is worked out from. */
typedef struct {
    uint8_t model, variant, range;
    uint8_t slot, other;            /* the drive's band index, and the neighbour's between bands (EEPROMCAL_NO_BAND none) */
    uint8_t apart;                  /* 1: the dial only borrows the slot's drive (pwrtab_watts_slot): no watts by its tables */
    pwrtab_kind_t kind;
    const eepromcal_hfp_t *t;
    const uint16_t (*tab)[PWRTAB_POINTS];   /* the user's own table */
    float volts;                    /* the supply just before the key-up, 0 not known */
    uint16_t set_dw;                /* 0: the step */
    uint8_t built;                  /* set_dw was set by this build */
    uint8_t step;                   /* the saved step, or the one beside set_dw */
    uint8_t cap;                    /* a lower step asked for by a protection, 0 none */
    uint16_t limit_dw;              /* the watt protection, 0 none: built-in watts never ask for more */
} wattset_in_t;

/* 1 when the band runs on the built-in table. */
int wattset_on_table(const wattset_in_t *in);
/* 1 when watts set by this build have neither table on the band: it runs on the step kept beside them. */
int wattset_on_step(const wattset_in_t *in);
/* The drive factor: 1 and *f, or 0 refused and *f 0. d: as pwrtab_tx_factor_held's; st PWRTAB_MAX: the band can't give
 * the figure, top_dw is what it gives. */
int wattset_tx_factor(const wattset_in_t *in, float *f, pwrtab_drive_t *d);

/* What position pos gives on the built-in table, 0.1 W rounded up, 0.1 W at least: a step whose figure isn't over dw
 * never drives more than dw. 0: no built-in table here, a position over the band's top, or over the hold or the watt protection. */
uint16_t wattset_step_dw(const wattset_in_t *in, uint8_t pos);

/* What position pos gives there, for the screens: to the nearest 0.1 W, 0.1 W at least, no limit asked; 0: no built-in table. */
uint16_t wattset_pos_dw(const wattset_in_t *in, uint8_t pos);

/* The step kept beside dw: on every band, in every mode, by the built-in table at either supply and by a filled user
 * table, its drive is at or under the figure's. At least 1. range past 1: under it on both ranges (a channel's, which
 * may be read on another radio). t and tab may be NULL: the built-in table alone. 0: no built-in table here. */
uint8_t wattset_step_under(uint8_t model, uint8_t variant, uint8_t range, const eepromcal_hfp_t *t,
                           const uint16_t (*tab)[PWRTAB_POINTS], uint16_t dw);

/* A program's 0-100 % as watts with "100 % means 20 W" on: 0.2 W each, 0.1 W at least. */
uint16_t wattset_percent_dw(uint8_t percent);
uint8_t wattset_dw_percent(uint16_t dw);

/* STATE_SET's power (docs/protocol.md): each field sent or not, against what the last STATE told. Both sent: the one
 * that changed, watts when both did, neither when none did, so a STATE sent back whole never turns one form into the
 * other. One sent alone is set. Watts of 0 mean "by step": alone they set nothing. */
typedef enum { WATTSET_LINK_NONE, WATTSET_LINK_STEP, WATTSET_LINK_WATTS } wattset_link_t;
wattset_link_t wattset_link_pick(int step_sent, uint8_t step, int dw_sent, uint16_t dw, uint8_t told_step, uint16_t told_dw);

/* The knob's next stop on in's band, up (dir > 0) or down, from watts or from a saved step: the figure, or 0 for no
 * stop that way. Down is never more drive, up never less, and up stops at the hold and the watt protection. */
uint16_t wattset_next(const wattset_in_t *in, int dir);

/* The same stops without a drive to ask (a channel's editor): the one past dw, 0 none. */
uint16_t wattset_stop(uint16_t dw, int dir);
/* 1 for a figure the stops pass over: 0.5 to 3 W on 17 m, where a stray line at half the frequency was seen (#411). */
int wattset_stray(uint32_t hz, uint16_t dw);

/* A power's words on every screen of the radio: "5W" set, "15W MAX" the band's most, "~3W" what a step gives, and
 * "5W (10)" with a figure asked and held lower, "5W, no TX" one refused on this band and mode. Most and about are
 * rounded: whole watts from 2 W, else 0.1 W. watts-about: set and most outside the measured bands are "about 5W" and
 * "about 15W MAX"; the kinds fit 3 bits (uikeys' pwr_shown). */
typedef enum { WATTSET_SHOW_STEP, WATTSET_SHOW_SET, WATTSET_SHOW_MOST, WATTSET_SHOW_ABOUT, WATTSET_SHOW_NOTX,
               WATTSET_SHOW_SET_NEAR, WATTSET_SHOW_MOST_NEAR,
               WATTSET_SHOW_RANGE } wattset_show_t;     /* vu-watts-2: "3 to 5W": from asked to dw can go out */
/* The kind to show for kind: as it is where measured (wattstab_measured) is 1, else its "about" one. */
wattset_show_t wattset_show_at(wattset_show_t kind, int measured);
uint16_t wattset_shown(wattset_show_t kind, uint16_t dw);
const char *wattset_text(wattset_show_t kind, uint16_t dw, uint16_t asked, char *out, unsigned n);

/* 10 m FM by the BK4819 itself can't be driven under about 14.5 W: 1 when dw, set in watts, is refused at hz. */
/* For a radio whose narrow FM from the mic goes by the BK4819 itself on 10 m: a model row with no direct-FM edge of its own
 * (txsw_fm_hi_hz: the stock's 28 MHz). On the PMR-171 that path starts at 30 MHz since #318, so nothing here applies */
#define WATTSET_FM10_MIN_DW 150u
#define WATTSET_FM10_NOTE   "10 m FM: 15 W only"
int wattset_fm10_refused(int fm, uint32_t hz, uint16_t dw);

#endif
