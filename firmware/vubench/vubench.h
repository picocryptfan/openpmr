/* SPDX-License-Identifier: GPL-3.0-or-later
 * vubench: the rules of the bench-only image that may key 2 m and 70 cm (docs/reports/vu-bench.md).  Off
 * (PMR171_VU_BENCH 0, the default) nothing here is compiled in and every V/UHF key-up is refused as before.  On, only
 * FM in the row's two ham bands, on the model and variant of the row, with the unit's own DAC values equal to the
 * stock's keyed ones; a short key-up, then a pause.  Never merged as it is, never in a release.
 * No hardware here: the glue is in drivers/pmr171/pmr171_txswitch_glue.c.
 */
#ifndef VUBENCH_H
#define VUBENCH_H
#include <stdint.h>
#include "txswitch.h"

#ifndef PMR171_VU_BENCH
#define PMR171_VU_BENCH 0
#endif
/* Both come from one place, tools/build-uhsdr.sh's firmware-pmr171-vubench: the switch added to another build stops it */
#if PMR171_VU_BENCH && !defined(PMR171_VU_BENCH_IMAGE)
#error "PMR171_VU_BENCH is for tools/build-uhsdr.sh firmware-pmr171-vubench only"
#endif
#if defined(PMR171_VU_BENCH_IMAGE) && !PMR171_VU_BENCH
#error "firmware-pmr171-vubench without PMR171_VU_BENCH=1"
#endif
#if PMR171_VU_BENCH && (defined(PMR171_RX_ONLY) || defined(PMR171_TEST_UNKNOWN_BOARD) || defined(PMR171_PROTECT_FORCED) \
                        || defined(PMR171_CRASH_AT) || defined(PMR171_DEV_PEEK))
#error "PMR171_VU_BENCH with another test image's setting"
#endif

/* What the probe reads or writes while the core runs: in DTCM, by the linker script's .vubram, which the core never
 * caches.  In the AXI SRAM (cached, write-back) a byte the probe wrote could stay unseen, or be undone when the core
 * wrote its line back, and a read could give old bytes.  Not loaded: Pmr171VuBench_Start sets it, from main. */
#define VUB_RAM      __attribute__((section("vub_ram")))

#define VUB_BANDS    2u        /* 0: 2 m, 1: 70 cm */
#define VUB_EDGE_HZ  10000u    /* the carrier stays this far inside the band: a 16 kHz wide FM signal stays in it */
#define VUB_KEY_MS   3000u     /* the longest key-up */
#define VUB_FIRST_MS 1000u     /* 2 m while its watts are not known: the stock gave 11.3 W there at every setting */
#define VUB_REST_MS  30000u    /* from the unkey (and from the start) to the next key-up */

/* The meter on V/UHF, 0: not known.  coupling: the SWR coupling factor, 100 is x1.  counts_w: the forward detector's
 * counts a watt over its rest, a straight line. */
#define VUB_REST_COUNT 60.0f   /* the detector's rest: 56-64 on the stock */
/* iq_max: the most the I/Q factor may be on the IF path, in ten-thousandths (vubench.c says why). */
typedef struct { uint32_t lo_hz, hi_hz; uint8_t coupling; uint16_t counts_w; uint16_t first_ms; uint8_t ch1_rest; uint16_t iq_max; } vub_band_t;
typedef struct { uint8_t model, variant; vub_band_t band[VUB_BANDS]; } vub_row_t;

/* The row's band at hz, VUB_EDGE_HZ inside its ends; NULL: another model, variant or frequency.  Variant: the stock's
 * A (1-3).  Both radios with readings are 2 (tools/watts/keyups-20dec.txt); "variant 1" in the 22 Dec check of #333
 * was only the number given to tables that take any. */
const vub_band_t *vub_band(uint8_t model, uint8_t variant, uint32_t hz);
/* 1: k (txsw_cal_check_fill at hz) holds the stock's keyed DAC values for its range */
int vub_dac_ok(uint8_t model, uint8_t variant, const txsw_cal_check_t *k);
/* 1: may open at hz (the band, and the DAC values at that very hz) */
int vub_open(uint8_t model, uint8_t variant, uint32_t hz, const txsw_cal_check_t *k);
/* 1: the coupling and the counts a watt are both in, so the steps and 2 m's full key-up open; 0 also outside the bands */
int vub_known(uint8_t model, uint8_t variant, uint32_t hz);
/* The forward watts at an average raw count: Watt protection's on these bands; not a number: not known */
float vub_watts(const vub_band_t *b, float fwd_count);
/* The power step to drive at: step 1 whatever is asked while not known */
uint8_t vub_step(int known, uint8_t step);
/* The cut, ms from the key-up: 0 outside the bands (cut at once) */
uint32_t vub_key_ms(uint8_t model, uint8_t variant, uint32_t hz);

/* For one row of the bench at a time, set over SWD in receive, taken at the key-up.  pa_level: register 0x36's level,
 * which starts at 0, the lowest; 1-7 raises it, never over the band's own level, the most the stock's code writes
 * there on that unit; anything else is 0.  ch1_shift, on 2 m only: DAC channel 1 halved once or twice, the two values the
 * stock's own ramp passes at each key-up (v>>1, v>>2).  2, the lowest, at every start; only a 1 or a 0 written there gives
 * more, and any other value counts as 2.  70 cm always has the unit's own channel 1.
 * ch2_pct, both bands: DAC channel 2 as a share of the unit's own value in percent, rounded down; 100 at every start.
 * gain, both bands and both paths: the gain bits of register 0x36 (bits 3-5), 0 the least; a value over the ones today's rule writes
 * changes nothing, 0xff, at every start, leaves them as they are.  Both only lower.  A ch2_pct over 100 or a gain that is
 * neither 0-7 nor 0xff refuses the V/UHF key-up (vub_knobs_ok): taken as "the unit's own", a mistyped byte would key at
 * full power on a row meant to be low.  One changed after that check, inside the key-up, counts as 0. */
#define VUB_PA_LEVEL_MAX 7u
typedef struct { uint8_t pa_level, ch1_shift, ch2_pct, gain; } vub_knobs_t;
#define VUB_CH1_REST  2u
#define VUB_CH2_FULL  100u
#define VUB_GAIN_MAX  7u
#define VUB_GAIN_OWN  0xffu
#define VUB_KNOBS_OFF { 0xffu, VUB_CH1_REST, VUB_CH2_FULL, VUB_GAIN_OWN }
/* Word 52 of pmr171_txlast: the four bytes as the key-up read them, each where it was used.  VUB_UNUSED: not read in
 * that key-up (HF, or one that ended before) */
#define VUB_UNUSED    0xeeu
#define VUB_KNOBS_UNUSED { VUB_UNUSED, VUB_UNUSED, VUB_UNUSED, VUB_UNUSED }
int      vub_pa_level(int own, uint8_t knob);
uint16_t vub_ch1(const vub_band_t *b, uint16_t own, uint8_t shift);   /* b NULL: 0 */
int      vub_knobs_ok(uint8_t ch2_pct, uint8_t gain);   /* 0: refuse the key-up */
uint16_t vub_ch2(uint16_t own, uint8_t pct);            /* never over own */
int32_t  vub_pa36(int32_t own, uint8_t gain);           /* 0x36's word with its gain bits at the lesser of own's and gain; under 0: own */

/* vu-superhet: two words more, set over SWD in receive with 32-bit writes, taken at the key-up; both bands.  Each holds a
 * number in its low half and that number with every bit turned over in its high half, so a word half written, or written
 * for something else, refuses the key-up (vub_if_set).
 * path, its number's low byte: 0, at every start, the BK4819's own FM; 1 the IF path, by the mixer, as the stock keys every
 * mode but narrow FM.  Its high byte: 0x36's own high byte, the bias; 0xff, at every start, is what the stock writes, so any
 * other is lower.  iq: the I/Q factor on the IF path in ten-thousandths, 0 at every start, iq_max at most.
 * On the IF path the BK4819 is the mixer's oscillator and the stock's 0x36 there is 0xFFB8, its gain bits at their most, 7:
 * gain 0-7 lowers that level, 0xff leaves it.  pa_level does nothing there, so it must be at rest; on the BK4819's own FM iq
 * must be 0.  Anything else is refused. */
typedef struct { uint32_t path, iq; } vub_if_t;
#define VUB_WORD(n)    ((uint32_t)(uint16_t)(n) | (uint32_t)(uint16_t)~(uint32_t)(n) << 16)
#define VUB_PATH_BK    0u
#define VUB_PATH_IF    1u
#define VUB_BIAS_STOCK 0xffu
#define VUB_IQ_ONE     10000u    /* the factor 1.0 */
#define VUB_IF_OFF     { VUB_WORD(VUB_BIAS_STOCK << 8 | VUB_PATH_BK), VUB_WORD(0u) }
typedef struct { uint8_t path, bias; uint16_t iq; uint8_t gain; } vub_ifset_t;     /* gain: the byte, for the IF path's 0x36 */
/* The words on band b with the bytes pa_level and gain: 1 the IF path, 0 the BK4819's own FM, -1 refuse the key-up (*s then
 * has the least of each) */
int     vub_if_set(const vub_band_t *b, const vub_if_t *w, uint8_t pa_level, uint8_t gain, vub_ifset_t *s);
int32_t vub_bias(int32_t pa36, uint8_t bias);    /* 0x36's word with that high byte */
/* 0x36's word at step 8, own the one the TX rules gave: s's bias byte and, on the IF path, its gain bits.  Never over own */
int32_t vub_step36(int32_t own, const vub_ifset_t *s);
/* The factor for iq: never over iq_max's, and lowered by what the I/Q balance adds after it, i and q the balance's two gains
 * and phase the share of one mixed into the other: UHSDR draws that balance on from its last points, near 30 MHz, so at
 * 146 MHz it can be many times 1.  A balance that is not a number: 0 */
float   vub_iq(const vub_band_t *b, uint16_t iq, const float i[2], const float q[2], const float phase[2]);
/* Word 53 of pmr171_txlast: path, bias << 8, iq << 16 as the key-up used them (VUB_UNUSED: not used in it) */
#define VUB_IF_UNUSED  { VUB_UNUSED, VUB_UNUSED, 0xeeeeu, VUB_UNUSED }

/* An unkey the BK4819 did not hear: how long the main loop tries again, then what the screen says until a restart */
#define VUB_LEFT_MS 2000u
#define VUB_LEFT_TEXT "CARRIER MAY STILL BE ON\nTAKE THE SUPPLY OFF"   /* UK_ALERT_MAX, 47, is the longest */

/* The cut and the pause, once a millisecond from SysTick.  Starts resting, so a restart is no way round the pause. */
typedef struct { volatile uint32_t on_ms, rest_ms; volatile uint8_t cut; } vub_timer_t;
#define VUB_TIMER_INIT { 0u, VUB_REST_MS, 0u }
/* keyed: on a V/UHF path; held: something still asks for TX (the pause then starts over).  1: TX off now, every ms
 * until keyed is 0 */
int vub_tick(vub_timer_t *t, int keyed, int held, uint32_t limit_ms);
#endif
