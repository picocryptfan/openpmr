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
/* iq_max: the most the I/Q factor may be on the IF path, in ten-thousandths (vubench.c says why).  iq_run: the most while a
 * run word is set (vub_more_t), 0: this band takes none.  run_any: 1 a run word at any frequency of the band, 0 on the list
 * alone (vub_listed).  chip: 1 the BK4819's own FM may go over the unit's own level (vub_level) and take VUB_CHIP_RUN. */
typedef struct { uint32_t lo_hz, hi_hz; uint8_t coupling; uint16_t counts_w; uint16_t first_ms; uint8_t ch1_rest; uint16_t iq_max, iq_run; uint8_t run_any, chip; } vub_band_t;
typedef struct { uint8_t model, variant; vub_band_t band[VUB_BANDS]; } vub_row_t;

/* vu-pra: the stock's keyed V/UHF DAC1 values on one unit, model and variant keyed (docs/reports/vuhf-stock-readings.md:
 * stock V3.7.2, NFM, 19 Dec 2026).  dac: channel 1, channel 2 as DHR8, the read DOR >> 4.  setting: the stock's power
 * setting as reported, ANY where the read was the same at every setting.  Its unit's EEPROM inputs were not read with it. */
typedef enum { TXSW_VU_SET_ANY, TXSW_VU_SET_LOW, TXSW_VU_SET_HIGH } txsw_vu_set_t;
/* fix-333: range: the stock's range (ts+0x128) the read's setting implies, TXSW_VU_RANGE_ANY where the read was the same
 * in both.  Inferred, not read (vu-pra.md): "low" range 1, "high" range 0; the confirm step reads it. */
#define TXSW_VU_RANGE_ANY 0xffu
typedef struct {
    uint8_t model, variant, band_index, setting, range;
    uint8_t dac[2];
} txsw_vu_ref_t;
/* The reference for the model, variant, band index and setting; NULL when none was read */
const txsw_vu_ref_t *txsw_vu_ref(uint8_t model, uint8_t variant, uint8_t band_index, uint8_t setting);
/* A check block (txsw_cal_check_fill) against that reference: 1 both channels equal at the reference's range, 0 not
 * (a check block at another range never matches), -1 nothing computed or no reference.  Only meaningful when the check
 * block and the reference come from the same unit. */
int txsw_vu_ref_match(const txsw_cal_check_t *k, uint8_t model, uint8_t variant, uint8_t setting);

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
 * which starts at 0, the lowest; 1-7 raises it to the band's own level, the most the stock's code writes there on that
 * unit; a number over 7 is 0.  A level over the unit's own is never lowered to it unseen: on 2 m, by the BK4819's own FM with
 * gain 0, it goes out as asked, and anywhere else it refuses the key-up with a code of its own (vub_level, TXR_VUB_LEVEL).  ch1_shift, on 2 m only: DAC channel 1 halved that many times, 0 to 6 (1 and 2 are
 * the two values the stock's own ramp passes at each key-up, v>>1 and v>>2); 7: channel 1 stays at 0.  2, a quarter, at every
 * start; only a 1 or a 0 written there gives more, and any other value counts as 2.  70 cm always has the unit's own channel 1.
 * ch2_pct, both bands: DAC channel 2 as a share of the unit's own value in percent, rounded down; 100 at every start.
 * gain, both bands and both paths: the gain bits of register 0x36 (bits 3-5), 0 the least; a value over the ones today's rule writes
 * changes nothing, 0xff, at every start, leaves them as they are.  Both only lower.  A ch2_pct over 100 or a gain that is
 * neither 0-7 nor 0xff refuses the V/UHF key-up (vub_knobs_ok): taken as "the unit's own", a mistyped byte would key at
 * full power on a row meant to be low.  One changed after that check, inside the key-up, counts as 0. */
#define VUB_PA_LEVEL_MAX 7u
typedef struct { uint8_t pa_level, ch1_shift, ch2_pct, gain; } vub_knobs_t;
#define VUB_CH1_REST  2u
#define VUB_CH1_NONE  7u
#define VUB_CH2_FULL  100u
#define VUB_GAIN_MAX  7u
#define VUB_GAIN_OWN  0xffu
#define VUB_KNOBS_OFF { 0xffu, VUB_CH1_REST, VUB_CH2_FULL, VUB_GAIN_OWN }
/* Word 52 of pmr171_txlast: the four bytes as the key-up read them, each where it was used.  VUB_UNUSED: not read in
 * that key-up (HF, or one that ended before) */
#define VUB_UNUSED    0xeeu
#define VUB_KNOBS_UNUSED { VUB_UNUSED, VUB_UNUSED, VUB_UNUSED, VUB_UNUSED }
/* 0x36's level on the BK4819's own FM: own the unit's for the band (under 0: not known, given back), run the run word's number.
 * VUB_LEVEL_NO: refuse the key-up: a level over own anywhere but on 2 m with gain 0, or a run word with a gain over VUB_CHIP_GAIN */
#define VUB_LEVEL_NO (-2)
int      vub_level(const vub_band_t *b, int own, uint8_t run, uint8_t knob, uint8_t gain);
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
typedef struct { uint8_t path, bias; uint16_t iq; uint8_t gain, run; uint16_t iq2; uint8_t osc; } vub_ifset_t;     /* gain: the byte, for the IF path's 0x36; run, iq2: vub_more_t's; osc: vub_osc_set's */
#define VUB_IFSET_REST { VUB_PATH_BK, VUB_BIAS_STOCK, 0u, VUB_GAIN_OWN, 0u, 0u, 0u }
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
#define VUB_IF_UNUSED  { VUB_UNUSED, VUB_UNUSED, 0xeeeeu, VUB_UNUSED, VUB_UNUSED, 0xeeeeu, VUB_UNUSED }

/* vu-bench-9: two words more, written and checked as the two above, both 0 at every start; by the IF path (path 1), on 2 m, and on
 * 70 cm on the list's frequency alone.
 * run, a sum of:
 *   RULE   firmware/txcarrier's drive rule sets the factor, from the radio's own watts.  iq must be 0, gain and bias at rest.
 *   LONG   the key-up may last VUB_KEY_MS, not VUB_FIRST_MS.
 *   STEPS  power steps 1 to 25; without it step 1 alone, as before.  Only with RULE.
 *   MODES  on the list alone (vub_listed): FM with the computer's sound or a packet, USB, AM, CW, RTTY and PSK31.  Only with RULE.
 *   PLAIN  the amplifier's curve isn't undone.  Only with MODES, and only USB then.
 * iq2: the factor's number from VUB_STEP_MS into the key-up, in place of iq; 0: no step.  Only with LONG and an iq, without RULE.
 * With any of them iq and iq2 are iq_run at most, the highest number read on the band.
 * vu-bench-11: on 2 m by the BK4819's own FM (path 0) two bits mean something, each by itself or both, with a gain of 0 or
 * VUB_CHIP_GAIN and iq2 0:
 *   LONG   as above.
 *   W15    Watt protection ends the key-up over 15 W, not over 6.  The detector reads up to twice too high at first, so there, as in a
 *          release, a result of its first VU2M_SETTLE ms counts only where it is over with TXPR_EARLY_HIGH taken off.
 * Anything else refuses the key-up. */
typedef struct { uint32_t run, iq2; } vub_more_t;
#define VUB_RUN_RULE  0x01u
#define VUB_RUN_LONG  0x02u
#define VUB_RUN_STEPS 0x04u
#define VUB_RUN_MODES 0x08u
#define VUB_RUN_PLAIN 0x10u
#define VUB_RUN_ALL   0x1Fu    /* the IF path's */
#define VUB_RUN_W15   0x20u
#define VUB_CHIP_RUN  (VUB_RUN_LONG | VUB_RUN_W15)
#define VUB_CHIP_GAIN 1u
#define VUB_W15_W     15u
#define VUB_MORE_OFF  { VUB_WORD(0u), VUB_WORD(0u) }
int      vub_listed(uint32_t hz);     /* 1: 144.200, 146.520 or 446.000 MHz, to the hertz */
#define VUB_STEP_MS   1000u
/* The two words over s, which vub_if_set has filled: 0 taken into s, -1 refuse the key-up (*s then has the least of each) */
int      vub_run_set(const vub_band_t *b, const vub_more_t *m, vub_ifset_t *s);
int      vub_run_at(const vub_band_t *b, uint32_t hz, uint8_t run);  /* 1: the band takes that run number at hz */
/* vu-bench-10: one word more, written and checked as path is, 0 at every start; the IF path alone, both bands, never with RULE.
 *   SIDE     the BK4819 goes a TX IF under the dial, not over it.  A bare carrier alone: nothing here turns the sidebands back or
 *            moves the 12 kHz, so a sub-tone or any sound but the microphone's is refused and the microphone's never reaches the FM.
 *   bits 1-2 how far under 3, the stock's and the most, the Si5351's CLK2 strength is: 0 to 3.
 * Anything else refuses the key-up.  ch1_shift: with RULE any but VUB_CH1_REST is refused too, its numbers being for that. */
#define VUB_OSC_SIDE  0x01u
#define VUB_OSC_CLK2(osc) ((uint8_t)((osc) >> 1 & 3u))
#define VUB_OSC_ALL   0x07u
#define VUB_OSC_OFF   VUB_WORD(0u)
/* The last of the words' checks, over s as vub_run_set left it: 0 taken into s, -1 refuse the key-up (*s then has the least of each) */
int      vub_osc_set(const vub_band_t *b, uint32_t osc, uint8_t ch1_shift, vub_ifset_t *s);
uint32_t vub_run_ms(uint32_t ms, uint8_t run);                       /* the cut, ms being vub_key_ms's */
uint8_t  vub_run_step(uint8_t run, int known, uint8_t step);         /* vub_step, or the step itself with STEPS */
typedef enum { VUB_M_OTHER, VUB_M_FM, VUB_M_USB, VUB_M_AM, VUB_M_CW, VUB_M_RTTY, VUB_M_PSK } vub_mode_t;
int      vub_mode_ok(uint8_t run, uint32_t hz, vub_mode_t mode);     /* 1: MODES opens it at hz */
/* The rule's factor under iq_run and lowered by the I/Q balance, as vub_iq; not a number: 0 */
float    vub_rule_factor(const vub_band_t *b, float f, const float i[2], const float q[2], const float phase[2]);
/* With RULE, the last thing on the samples to the DAC: no sample over VUB_LAST_AMP of iq_run's factor, one that is not a number
 * 0, and all 0 once cut.  full: the sample at factor 1, peak 1.  0.875 is FM's peak (TXC_VUF_AMP_FM): what iq_run was read at */
#define VUB_LAST_AMP (0.875f * 1.05f)
void     vub_last(const vub_band_t *b, float *i, float *q, unsigned n, float full, int cut);
/* Forward and reflected as read, one pair each 10 ms of the last V/UHF key-up; forward low 16, reflected high 16, 0: none read then */
#define VUB_REC_N  300u
#define VUB_REC_MS 10u
typedef struct { uint32_t hz, step_ms, pair[VUB_REC_N]; } vub_rec_t;     /* step_ms: when iq2 was taken, 0: it wasn't */
void     vub_rec_start(volatile vub_rec_t *r, uint32_t hz);
void     vub_rec_put(volatile vub_rec_t *r, uint32_t ms, uint16_t fwd, uint16_t rev);

/* Word 57 of pmr171_txlast: 0x36 as the BK4819 took it in the key-up, not as it was asked: level bits 0-2, gain 3-5, bias 8-15; in the
 * high half how many times it was written.  Words 52 and 53 show what was asked */
#define VUB_WROTE_NONE 0xEEEEEEEEu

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
