#ifndef FX_RING_H
#define FX_RING_H
/*
 * The audio feed for the slot engine on the radio. A one-writer, one-reader ring:
 * the audio interrupt pushes a copy of each block (no other work there), the main
 * loop pops samples for fx_feed with the local time of the first one popped. A block
 * that doesn't fit is dropped whole and counted: the push never waits.
 * fx_level brings the popped audio to a steady level for the spectrogram's dB scale.
 */
#include <stdbool.h>
#include <stdint.h>

#define FX_RING_N 8192u                 /* a power of two: 680 ms at 12 kHz, 340 ms at 24 kHz */
struct fx_ring {
    float buf[FX_RING_N];
    volatile uint32_t head, tail;       /* samples pushed and popped; head - tail wait */
    volatile uint32_t t_end_ms;         /* local time at the end of the last block pushed */
    volatile uint32_t overruns;         /* blocks dropped for want of room */
    uint32_t rate;
};
/* the reader's side, with the writer stopped */
void fx_ring_init(struct fx_ring *r, uint32_t rate);
/* the writer (the audio interrupt): n samples ending at local time t_end_ms; false, and
 * counted, when they don't all fit */
bool fx_ring_push(struct fx_ring *r, const float *x, uint32_t n, uint32_t t_end_ms);
/* the reader (the main loop): up to max samples, and the local time of the first. A push
 * between its reads of the count and the time makes that time one block late at most. */
uint32_t fx_ring_pop(struct fx_ring *r, float *out, uint32_t max, int64_t *t_first_ms);

#define FX_LEVEL_RMS 0.05f              /* the level fx_feed is given */
struct fx_level { float ms; };          /* the mean square, over about 2 s */
void fx_level_apply(struct fx_level *l, float *x, uint32_t n, uint32_t rate);

#endif
