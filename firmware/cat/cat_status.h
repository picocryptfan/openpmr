/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — 0x0B status / 0x2E parameter payload codecs.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Reconstructs the reply builders 0x080637E0 (0x0B) and 0x0805B0A4 (0x2E).
 * Field order, biases and inversions are from docs/13, verified against the
 * QRadioBLE parsers (docs/12) and Hamlib's guohetec_decode_status (docs/17).
 *
 * Encoders are what the RADIO sends; decoders are for host tools / tests.  The
 * radio fills a `cat_status_t` / `cat_params_t` from its own state and calls the
 * encoder; the byte layout is then guaranteed to match the stock firmware.
 */
#ifndef PMR171_CAT_STATUS_H
#define PMR171_CAT_STATUS_H

#include <stdint.h>
#include <stdbool.h>

/* ---- 0x0B status (27 data bytes, LEN 0x1B) ------------------------------- */
typedef struct {
    bool     tx;                 /* d0                                        */
    uint8_t  mode_a, mode_b;     /* d1, d2  (enum cat_mode)                   */
    uint32_t freq_a, freq_b;     /* d3..6, d7..10  (big-endian on the wire)   */
    bool     vfo_b;              /* d11: the VFO, 0 A, 1 B (stock; Hamlib and
                                  * PanCAT read it so: settings-trace-3 § 5)   */
    uint8_t  nr_nb;              /* d12: 0 off / 1 NR / 2 NB                  */
    int8_t   rit, xit;           /* d13, d14: -60..+60 (wire carries value+60)*/
    uint8_t  filter_bw;          /* d15                                       */
    uint8_t  span;               /* d16: 0..5                                 */
    uint16_t voltage_mv;         /* d17: wire = mV / 100, truncated (stock)   */
    uint8_t  utc_h, utc_m, utc_s;/* d18..20                                   */
    bool     bt, gps, lora, ecompass, sidetone, high_power;   /* d21 bitfield */
    bool     tuner_on;           /* d21 bit6, ours: the tuner setting on (what a short
                                  * TUNE press toggles). The stock's builder (0x08052fb8)
                                  * sets only bits 0-5, so a stock radio reads 0 here. */
    bool     meter_is_po;        /* d22 bit7                                  */
    uint8_t  s_or_po;            /* d22 low7 (S 0..15 table idx, or PO idx)   */
    uint8_t  saa_type;           /* d23 bits6..7 (0 SWR / 1 AUD / 2 ALC)      */
    uint8_t  saa;                /* d23 low6                                  */
} cat_status_t;

/* cat-fill: the live values the stock's 0x0B builder (V3.7.6 0x08052fb8) reads for d13-d23, in
 * ours' units; cat_status_live puts them in the stock's:
 *   d14 XIT steps (ts+6, + 60 on the wire, as RIT's ts+4), d15 the filter path's low byte (ts+0x10e,
 *   UHSDR's ts.filter_path), d16 the span byte the stock's 0x22 stores as 5 - code (+0xbfd), d17
 *   UHSDR's pwmt.voltage (10 mV) / 10, d18-20 the RTC's h, m, s (HAL_RTC_GetTime, binary), d22 the
 *   upper meter's value (RX: the S-meter count before it is drawn, 0x0804c27e; TX: the power the
 *   meter is drawn with, 0x0804f1ba) with bit 7 in TX, d23 the lower meter's last TX value
 *   (0x0804f226, written in TX only) with the TX meter's kind (ts.tx_meter_mode, +0xbb) in bits 6-7. */
typedef struct {
    bool     tx;
    bool     nr, nb;         /* d12: 1 NR on, else 2 NB on, else 0 (0x0805308a)  */
    int16_t  xit;            /* steps of 20 Hz                                  */
    uint16_t filter_path;
    uint8_t  span_code;      /* 0x22's code for the span shown (ours: magnify)  */
    uint32_t volt_10mv;
    uint8_t  h, m, s;
    uint8_t  top, btm;       /* the meters' values as drawn                     */
    uint8_t  meter_kind;     /* 0 SWR, 1 AUD, 2 ALC                             */
} cat_live_t;
void cat_status_live(cat_status_t *s, const cat_live_t *l);

uint8_t cat_status_encode(const cat_status_t *s, uint8_t out[27]);
bool    cat_status_decode(const uint8_t *d, uint8_t n, cat_status_t *s);

/* ---- 0x2E parameters (30 data bytes, LEN 0x21) ------------------------- */
/* Menu-domain values.  The encoder applies the stock biases/inversions:
 *   hvol +0x32, bass/treble/if_gain +0x14, cmp/agc +1, peak *10,
 *   ref = 0x15 - v, speed = 0x1F - v.  Decoder reverses them. */
typedef struct {
    uint8_t spk_vol, hp_vol, mic, compression, bass, treble, rf_gain, if_gain;
    uint8_t squelch, agc, preamp, nr, nb, peak, span, ref_level, spec_speed;
    uint8_t tx_ctcss, rx_ctcss, l_voice, l_time, key_mode, tx_rx, training;
    uint8_t stf, stg, key_speed, decode, threshold, data_format;
} cat_params_t;

uint8_t cat_params_encode(const cat_params_t *p, uint8_t out[30]);
bool    cat_params_decode(const uint8_t *d, uint8_t n, cat_params_t *p);

#endif /* PMR171_CAT_STATUS_H */
