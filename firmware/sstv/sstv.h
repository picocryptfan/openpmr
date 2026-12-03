/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: SSTV (slow-scan television) send and receive, written
 * from the modes' published timings: Martin M1, Scottie S1, Robot 36 and PD120.
 *
 * Every picture opens with the VIS header: 1900 Hz 300 ms, 1200 Hz 10 ms,
 * 1900 Hz 300 ms, a 1200 Hz 30 ms start bit, the 7-bit mode code LSB first and
 * an even parity bit, 30 ms each (1100 Hz for a 1, 1300 Hz for a 0), and a
 * 1200 Hz 30 ms stop bit: 910 ms. Then the lines: 1200 Hz syncs, 1500 Hz
 * porches, and pixels as tones from 1500 Hz (0, black) to 2300 Hz (255).
 * Martin and Scottie send each line as green, blue, red; Robot 36 and PD120
 * send luminance and colour difference (BT.601 studio range).
 *
 * Pictures move a row at a time as RGB565, the screen's format, so a picture
 * never sits in RAM. Send renders audio at the decoder's rate (12 kHz) with a
 * continuous phase, for the TX path; no key-up here.
 * Float32 per sample, double for the time line; portable C11, no allocation.
 */
#ifndef SSTV_H
#define SSTV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef SSTV_MAXW
#define SSTV_MAXW 640           /* 320 drops PD120 and halves the buffers */
#endif

enum { SSTV_M1, SSTV_S1, SSTV_R36, SSTV_PD120, SSTV_NMODES, SSTV_NONE = 0xFF };

#define SSTV_TONE 0xFF          /* a segment that is a fixed tone, not pixels */
/* channels: R, G, B for Martin and Scottie; Y0, Y1, U, V for Robot and PD */
enum { SSTV_R = 0, SSTV_G = 1, SSTV_B = 2, SSTV_Y0 = 0, SSTV_Y1 = 1, SSTV_U = 2, SSTV_V = 3 };

struct sstv_seg { float ms; uint16_t hz; uint8_t chan; uint16_t npx; /* 0: the mode's width */ };
struct sstv_mode {
    const char *name;
    uint8_t vis;                /* the 7-bit code */
    uint8_t yuv;                /* 0 RGB lines, 1 Robot (Y with V, then Y with U), 2 PD (Y0 V U Y1) */
    uint16_t width, rows, periods;
    uint8_t nseg, sync;         /* segments a period; which one is the sync */
    float lead_ms;              /* a 1200 Hz sync before the first period (Scottie) */
    const struct sstv_seg *seg[2];  /* even and odd periods */
};

const struct sstv_mode *sstv_mode_get(uint8_t mode);       /* NULL for an unknown or too wide mode */
uint8_t sstv_mode_by_vis(uint8_t code);                    /* SSTV_NONE when unknown */
uint8_t sstv_vis_byte(uint8_t mode);                       /* code with the parity as bit 7 */
double  sstv_period_ms(const struct sstv_mode *m);
double  sstv_total_ms(uint8_t mode);                       /* VIS, lead and every period */
void sstv_rgb_to_yuv(uint8_t r, uint8_t g, uint8_t b, uint8_t *y, uint8_t *u, uint8_t *v);
void sstv_yuv_to_rgb(float y, float u, float v, uint8_t *r, uint8_t *g, uint8_t *b);
uint16_t sstv_565(uint8_t r, uint8_t g, uint8_t b);
void sstv_888(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b);

/* the caller writes picture row `row` (width pixels, RGB565) */
typedef void (*sstv_src_cb)(void *user, uint16_t row, uint16_t *rgb565, uint16_t width);

struct sstv_tx {
    const struct sstv_mode *m;
    sstv_src_cb src;
    void *user;
    float fs, amp, ph, hz;
    double rate, t_end;
    uint32_t n;
    uint16_t vi, p, seg, px;
    uint8_t stage;
    bool done;
    uint8_t chan[4][SSTV_MAXW];
    uint16_t row[SSTV_MAXW];
};
/* rate: 1.0, or a deliberately wrong clock for tests (1.001 is 0.1 % fast) */
bool sstv_tx_init(struct sstv_tx *s, uint8_t mode, float fs, float amplitude, double rate, sstv_src_cb src, void *user);
/* the next tone and its nominal length; false at the end of the picture */
bool sstv_tx_tone(struct sstv_tx *s, float *hz, float *ms);
/* fills up to max samples; returns how many, 0 once the picture is sent */
size_t sstv_tx_render(struct sstv_tx *s, float *out, size_t max);

#endif
