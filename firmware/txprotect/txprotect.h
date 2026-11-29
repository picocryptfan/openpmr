/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection at the SWR, PA temperature, battery and
 * TX timer limits (docs/reports/protect-trace.md, docs/reports/tx-protect.md).
 *
 * Fed once a tick with the readings from firmware/meters and the keying state.
 * It answers whether a key-up is allowed (the reason when not) and, while keyed,
 * the trip actions: PA off and unkey on an SWR trip, unkey at the TX timer's
 * limit, power to the lowest level once the PA runs hot.  A trip is latched until
 * PTT is released.  Any input that reads as unknown or out of range refuses
 * key-up with its own reason.  Every limit is in a table keyed by model id and
 * board variant; the temperature and battery limits are bounds, not settings.
 *
 * Portable C11, no hardware dependencies, host-tested (test/test_txprotect.c).
 * _Bool, not bool, and no <stdbool.h>: UHSDR has its own `typedef int bool`.
 */
#ifndef PMR171_TXPROTECT_H
#define PMR171_TXPROTECT_H

#include <stdint.h>

#define TXPR_ANY_VARIANT  0u
#define TXPR_PMR171       6u     /* the stock's model identity of the PMR-171 (rfp_tune.c) */
#define TXPR_SWR_OFF      1u     /* VSWR-THRESHOLD 1: off (the stock's and UHSDR's coding) */
#define TXPR_SWR_MAX      10u
#define TXPR_TOT_MIN      40u    /* TOT-TIMER, seconds */
#define TXPR_TOT_MAX      60u
#define TXPR_TOT_OFF      61u    /* the stock's coding for off */

typedef enum {
    TXPR_OK = 0,
    TXPR_VSWR_HIGH,      /* SWR trip, held until PTT is released            */
    TXPR_TOT,            /* TX timer ran out, held until PTT is released    */
    TXPR_HIGH_TEMP,      /* PA too hot                                      */
    TXPR_LOW_VOLTAGE,    /* battery under the low limit                     */
    TXPR_HIGH_VOLTAGE,   /* battery over the band's high limit              */
    TXPR_NO_MODEL,       /* no table row for the model id and variant       */
    TXPR_NO_BAND,        /* TX frequency unknown                            */
    TXPR_NO_TEMP,        /* PA temperature unknown or out of range          */
    TXPR_NO_VOLTAGE,     /* battery reading unknown or out of range         */
    TXPR_BAD_SETTING,    /* VSWR-THRESHOLD or TOT-TIMER out of range        */
    TXPR_REASON_COUNT
} txpr_reason_t;

typedef struct {
    uint8_t  model, variant;     /* variant 0: any */
    uint8_t  known;              /* 1: traced in that model's stock image */
    int16_t  temp_min_c, temp_max_c;   /* outside: unknown */
    int16_t  temp_on_c;          /* at or above: hot */
    int16_t  temp_off_c;         /* at or below: no longer hot */
    uint16_t bat_min_10mv, bat_max_10mv;  /* outside: unknown */
    uint16_t bat_low_on_10mv;    /* at or below: low */
    uint16_t bat_low_off_10mv;   /* at or above: no longer low */
    uint32_t vu_from_hz;         /* at or above: the VHF/UHF high limit */
    uint16_t bat_high_on_10mv[2];   /* [0] HF, [1] VHF/UHF: at or above: high */
    uint16_t bat_high_off_10mv[2];  /* at or below: no longer high */
    uint8_t  swr_trip_count;     /* results in a row over the threshold */
} txpr_board_t;

const txpr_board_t *txpr_board(uint8_t model, uint8_t variant);

typedef struct {
    _Bool    keyed;          /* transmitting now */
    _Bool    ptt_held;       /* PTT (or the CAT's PTT) still asserted */
    _Bool    swr_new;        /* a new SWR result this tick */
    float    swr;            /* that result */
    _Bool    swr_scan;       /* the VSWR scan is running: no SWR trip */
    _Bool    temp_known;
    int16_t  temp_c;
    _Bool    bat_known;
    uint32_t bat_10mv;
    uint32_t freq_hz;        /* the TX frequency; 0: unknown */
    uint8_t  swr_threshold;  /* VSWR-THRESHOLD: 1 off, 2-10 */
    uint8_t  tot_s;          /* TOT-TIMER: 40-60 s, 61 off */
    uint16_t dt_ms;          /* time since the last tick */
} txpr_in_t;

typedef struct {
    txpr_reason_t keyup;     /* TXPR_OK: a key-up is allowed now */
    _Bool unkey;             /* keyed: unkey now */
    _Bool pa_off;            /* keyed: PA bias 0 and the TX enables off now */
    _Bool power_min;         /* keyed: power at the lowest level for this TX */
    txpr_reason_t tripped;   /* set on the tick a trip happens, else TXPR_OK */
} txpr_out_t;

typedef struct {
    const txpr_board_t *b;
    txpr_reason_t latch;     /* VSWR_HIGH or TOT until PTT is released */
    _Bool    hot, low, high; /* the bounds' states, with their hysteresis */
    _Bool    was_keyed, hot_keyed;
    uint8_t  swr_count;
    uint32_t tx_ms;
    txpr_reason_t keyup;
} txpr_t;

void          txpr_init(txpr_t *p, uint8_t model, uint8_t variant);
void          txpr_tick(txpr_t *p, const txpr_in_t *in, txpr_out_t *out);
txpr_reason_t txpr_keyup(const txpr_t *p);   /* the last tick's answer */
const char   *txpr_text(txpr_reason_t r);    /* the status text, as the stock names it */

#endif
