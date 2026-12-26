/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Beken BK4819 on SPI2 (select PB13), receive side only.
 *
 * What the stock does (docs/reports/bk4819.md): 24-bit writes, register first, then the
 * value's high and low byte, MSB first, one transfer with the select low. It never reads
 * the chip. Its start-up and receive-on sequences are below, in its order. It sets a
 * frequency (0x38/0x39) only when it transmits, so the receive side here sends none;
 * bk4819_freq_words gives the words for a later job.
 *
 * Transmit: any write bk4819_write_is_tx names is refused by bk4819_write and sends
 * nothing, whoever asks; bk4819_write_keyed lets the stock's keyed values through. That is register 0x30 with its TX DSP, mic ADC or PA gain bit (bits 1-3) set,
 * and register 0x36 (PA bias, enable and gain) with any value but 0.
 */
#ifndef BK4819_H
#define BK4819_H

#include <stdint.h>

#define BK4819_REG_30_TX_BITS 0x000Eu  /* bit 1 TX DSP, bit 2 mic ADC, bit 3 PA gain */
#define BK4819_FREQ_CAL_MAX   10000    /* |c| limit, 0.1 ppm units (1000 ppm) */

typedef struct {
    void (*send)(void *ctx, const uint8_t frame[3]); /* one transfer, select low around it */
    void (*wait_ms)(void *ctx, unsigned ms);
    void *ctx;
} bk4819_t;

typedef enum {
    BK4819_OK = 0,
    BK4819_REFUSED_TX,  /* the write would turn on the transmitter: nothing sent */
    BK4819_BAD_FREQ,    /* outside the chip's bands or the calibration limit */
} bk4819_status_t;

typedef struct { uint32_t lo_hz, hi_hz; } bk4819_band_t;
#define BK4819_BANDS 2
extern const bk4819_band_t bk4819_bands[BK4819_BANDS]; /* 18-660 MHz, 840-1300 MHz */

void bk4819_frame(uint8_t reg, uint16_t value, uint8_t frame[3]);
int bk4819_write_is_tx(uint8_t reg, uint16_t value);
bk4819_status_t bk4819_write(const bk4819_t *bk, uint8_t reg, uint16_t value);
/* 1 for the stock's keyed values only: 0x30 0xC0FA or 0xC1FE (0x0805f4ec), 0x36 0xFF80 with
 * 0x38-0x3F or 0x10-0x17 (0x0805f2e8: a 0-7 level with 0x38 or 0x10). The bench-only V/UHF image (PMR171_VU_BENCH):
 * 0x36 0x80-0xBF with any bias byte too, for its two knobs there, between bk4819_vub_gain(1) and (0) alone. */
int bk4819_tx_value_is_stock(uint8_t reg, uint16_t value);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
void bk4819_vub_gain(int open);
#endif
/* bk4819_write, except that a transmit write goes out when keyed is set (the caller's: keyed
 * on a path the TX switch allows) and the value is one of the stock's; else refused. */
bk4819_status_t bk4819_write_keyed(const bk4819_t *bk, uint8_t reg, uint16_t value, int keyed);

/* The stock's start-up, less its PA write (0x36, refused); ends with the receive-on. */
bk4819_status_t bk4819_startup(const bk4819_t *bk);
/* 0x37 0x1F0F, 0x30 0, 0x30 0xBFF1: the stock's receive-on, sent on each receive change. */
bk4819_status_t bk4819_rx_on(const bk4819_t *bk);

/* hz x (1 + c / 10^7) / 10, low 16 bits for 0x38, the rest for 0x39; c in 0.1 ppm. */
bk4819_status_t bk4819_freq_words(uint32_t hz, int32_t c, uint16_t *r38, uint16_t *r39);
/* Writes 0x38 then 0x39 and nothing else (the stock's routine keys the transmitter
 * after them; this one never does). Unused in receive. */
bk4819_status_t bk4819_set_freq(const bk4819_t *bk, uint32_t hz, int32_t c);

#endif
