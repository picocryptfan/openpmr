/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the RDA5807-class broadcast FM receiver on the expander
 * bus, portable C11 (docs/reports/radio-trace.md, docs/reports/broadcast-fm.md).
 *
 * Random access at 7-bit 0x11 only: a write is [register, MSB, LSB], one register
 * a call; a read writes [register] and reads its two bytes after a repeated start.
 * Band 0 (87-108 MHz), 100 kHz spacing; we use 87.5-108 MHz of it. Frequencies are
 * in 10 kHz units (9380 is 93.8 MHz). Nothing here waits: fmchip_tick, called from
 * the main loop with a millisecond clock, steps the start-up and polls STC.
 *
 * Start values (02h, 04h, 05h) are the datasheet's reset values with our fields
 * set: 02h DHIZ, DMUTE, ENABLE; 04h soft mute on, 75 us de-emphasis; 05h seek
 * threshold 8, LNA port 2, the volume. The chip id (00h) must read 0x58 in its
 * high byte, or nothing is written.
 */
#ifndef FMCHIP_H
#define FMCHIP_H
#include <stddef.h>
#include <stdint.h>

#define FMCHIP_ADDR7      0x11u
#define FMCHIP_ID_HIGH    0x58u
#define FMCHIP_F_BASE     8700u  /* band 0's channel 0, 87.0 MHz */
#define FMCHIP_F_MIN      8750u  /* 87.5 MHz */
#define FMCHIP_F_MAX      10800u /* 108.0 MHz */
#define FMCHIP_F_STEP     10u    /* 100 kHz */
#define FMCHIP_F_DEFAULT  9380u  /* 93.8 MHz, the stock's */
#define FMCHIP_VOL_MAX    15u
#define FMCHIP_VOL_DEFAULT 6u
#define FMCHIP_RESET_MS   50u    /* soft reset to enable */
#define FMCHIP_WARMUP_MS  100u   /* enable to the first tune */
#define FMCHIP_POLL_MS    10u    /* STC poll while tuning or seeking */
#define FMCHIP_TUNE_MS    500u   /* a tune that never sets STC ends here */
#define FMCHIP_SEEK_MS    6000u  /* a seek that never sets STC fails here */
#define FMCHIP_STATUS_MS  500u   /* RSSI and stereo, once ready */
#define FMCHIP_MAX_IO     20u    /* bus failures in a row before the chip is given up */

/* Registers and bits (RDA5807M datasheet). */
#define FMCHIP_R_ID       0x00u
#define FMCHIP_R_CTRL     0x02u
#define FMCHIP_R_CHAN     0x03u
#define FMCHIP_R_R4       0x04u
#define FMCHIP_R_R5       0x05u
#define FMCHIP_R_STATUS   0x0Au
#define FMCHIP_R_RSSI     0x0Bu
#define FMCHIP_DHIZ       0x8000u
#define FMCHIP_DMUTE      0x4000u
#define FMCHIP_SEEKUP     0x0200u
#define FMCHIP_SEEK       0x0100u
#define FMCHIP_SKMODE     0x0080u /* 1 stops at the band ends; ours is 0: wrap */
#define FMCHIP_SOFT_RESET 0x0002u
#define FMCHIP_ENABLE     0x0001u
#define FMCHIP_TUNE       0x0010u
#define FMCHIP_CHAN_SHIFT 6u
#define FMCHIP_STC        0x4000u
#define FMCHIP_SF         0x2000u
#define FMCHIP_ST         0x0400u
#define FMCHIP_READCHAN   0x03FFu
#define FMCHIP_CTRL_ON    (FMCHIP_DHIZ | FMCHIP_DMUTE | FMCHIP_ENABLE) /* 0xC001 */
#define FMCHIP_R4_START   0x0200u /* soft mute on, de-emphasis 75 us, AFC on */
#define FMCHIP_R5_START   0x8880u /* INT_MODE, SEEKTH 8, LNA port 2; volume in bits 0-3 */

/* 0 when every byte was acknowledged. */
typedef int (*fmchip_write_fn)(void *ctx, uint8_t addr7, const uint8_t *data, size_t len);
typedef int (*fmchip_read_fn)(void *ctx, uint8_t addr7, const uint8_t *wr, size_t wlen,
                              uint8_t *rd, size_t rlen);
typedef struct {
    fmchip_write_fn write;
    fmchip_read_fn read;
    void *ctx;
} fmchip_bus_t;

typedef enum {
    FMCHIP_OFF = 0, FMCHIP_RESET, FMCHIP_WARMUP, FMCHIP_TUNING, FMCHIP_SEEKING,
    FMCHIP_READY, FMCHIP_FAULT,
    FMCHIP_STOPPING /* 02h = 0 not written yet: each tick retries, off once written */
} fmchip_state_t;

typedef enum {
    FMCHIP_EV_NONE = 0,
    FMCHIP_EV_TUNED,       /* a tune ended on STC */
    FMCHIP_EV_SEEK_FOUND,  /* a seek stopped on a station: freq is it */
    FMCHIP_EV_SEEK_FAILED, /* SF, a timeout or a stop below 87.5 MHz: back on the old frequency */
    FMCHIP_EV_TIMEOUT      /* a tune with no STC in FMCHIP_TUNE_MS */
} fmchip_event_t;

typedef enum {
    FMCHIP_OK = 0, FMCHIP_IO, FMCHIP_UNKNOWN_ID, FMCHIP_NOT_READY, FMCHIP_BADARG
} fmchip_status_t;

typedef struct {
    fmchip_bus_t bus;
    uint8_t state, event, volume, stereo, rssi, seek_failed_pending, io_fails;
    uint16_t chip_id, freq, seek_from;
    uint16_t reg[4];       /* shadow of 02h-05h */
    uint32_t due, t0;      /* next step or poll; start of a tune or seek */
} fmchip_t;

uint16_t fmchip_clamp(uint16_t f);  /* into 87.5-108 MHz, on the 100 kHz grid */
/* The next channel up or down, the band ends wrapping. */
uint16_t fmchip_step(uint16_t f, int up);

void fmchip_init(fmchip_t *fm, const fmchip_bus_t *bus);
/* Reads the id, then soft reset; the rest follows from fmchip_tick. Nothing is
 * written on an unknown id or a failed read. */
fmchip_status_t fmchip_start(fmchip_t *fm, uint32_t now, uint16_t freq, uint8_t volume);
void fmchip_tick(fmchip_t *fm, uint32_t now);
fmchip_status_t fmchip_tune(fmchip_t *fm, uint32_t now, uint16_t freq);
fmchip_status_t fmchip_seek(fmchip_t *fm, uint32_t now, int up);
fmchip_status_t fmchip_volume(fmchip_t *fm, uint8_t volume);
/* 02h = 0, power down; a failed write is retried on the next ticks (the 20-failure
 * rule gives up), and the state is off only once it is written. */
fmchip_status_t fmchip_stop(fmchip_t *fm);
fmchip_event_t fmchip_take_event(fmchip_t *fm);
int fmchip_on(const fmchip_t *fm); /* 1 from start until stop or a fault */

/* The audio switch, by model id (the receive filter model, enum cat_model) and
 * board variant A (1-3): expander and bit for each of the three lines, set on
 * open as listed, restored on close in reverse. Expander 5's low nibble is left
 * at its receive value: the stock writes the receiver's codes there for RADIO too. */
typedef struct { uint8_t exp, bit, open_level; } fmchip_line_t;
typedef struct {
    uint8_t model, variant_a;
    fmchip_line_t rx_audio, source, fm_audio; /* in the order they are set on open */
} fmchip_audio_t;
#define FMCHIP_AUDIO_ROWS 3u
extern const fmchip_audio_t fmchip_audio[FMCHIP_AUDIO_ROWS];
/* NULL for a model or variant the table doesn't know: FM stays closed. */
const fmchip_audio_t *fmchip_audio_for(uint8_t model, uint8_t variant_a);

/* FM's lines on the expanders. Open saves each line's level, takes the hold and sets
 * the open levels: 0 done, -1 a write failed (close it). Close puts them back in
 * reverse and releases the hold: 1 once done, 0 to try again on a later pass. */
#include "expander.h"
typedef struct { const fmchip_audio_t *row; uint8_t before[3], held; } fmchip_route_t;
int fmchip_route_open(fmchip_route_t *r, expander_t *ex, const fmchip_audio_t *row);
int fmchip_route_close(fmchip_route_t *r, expander_t *ex);

/* One audio route at a time: FM and Bluetooth MUSIC both switch exp 0 bit 14.
 * Opening one closes the other first, and the open waits (pending; the poll opens
 * it) until that close has put its lines back, so the second saves the receiver's
 * levels. A close that couldn't finish is retried by the poll. */
enum { FMCHIP_SRC_NONE = 0, FMCHIP_SRC_FM, FMCHIP_SRC_MUSIC, FMCHIP_SRCS };
enum { FMCHIP_SHARE_OPEN = 0, FMCHIP_SHARE_PENDING = 1, FMCHIP_SHARE_FAILED = -1 };
typedef struct {
    int (*is_open)(void *u, unsigned src);
    int (*close)(void *u, unsigned src); /* 1 once its lines are back */
    int (*open)(void *u, unsigned src);  /* 0 opened */
    void *u;
} fmchip_share_ops_t;
/* The poll's retries of a close are capped: after FMCHIP_CLOSE_TRIES failed closes in a
 * row the source is stuck and the poll stops trying (a dead bus would otherwise be written
 * on every pass for ever, with nothing shown). A stuck source stays owed: its lines are not
 * back, so TX stays refused and nothing else opens; the screen says so. The user's own
 * close or open tries again, with a fresh count. */
#define FMCHIP_CLOSE_TRIES 20u /* as FMCHIP_MAX_IO: the bus failures in a row the chip gets */
typedef struct {
    const fmchip_share_ops_t *ops;
    uint8_t want, owed, stuck;   /* stuck: a bit per source, given up */
    uint8_t tries[FMCHIP_SRCS];  /* failed closes in a row */
} fmchip_share_t;
int fmchip_share_open(fmchip_share_t *s, unsigned src);
void fmchip_share_close(fmchip_share_t *s, unsigned src); /* also drops its pending open */
void fmchip_share_poll(fmchip_share_t *s);
int fmchip_share_stuck(const fmchip_share_t *s, unsigned src); /* 1: its close was given up */
#endif
