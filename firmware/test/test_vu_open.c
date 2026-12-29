/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-open: transmit on 2 m and 70 cm with the one switch (PMR171_VU_OPEN) at each sum of its steps, on MADE-UP bench numbers (vu_made.inc), or on
 * the file's own once they are read (vu_waits.sh), and a made-up radio: what is refused and by which reason, then key-ups through the drive rule, the meter's row and the protection together: the
 * watts, the SWR trip, the watt protection, the 6 W stop and the TX timer.  It proves the code, never the radio.
 * An argument prints each key-up. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meters.h"
#include "txcarrier.h"
#include "txpolicy.h"
#include "txprotect.h"
#include "txrefuse.h"
#include "txswitch.h"
#include "vu_bench.h"

static int fails, say;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { S_FM, S_USB, S_LSB, S_WIDE, S_FMPC, S_USBPC, S_CW, S_AM, S_DIGI, S_N };     /* the three that open first; PC: from the computer */
static const char *const sound[S_N] = { "narrow FM", "USB", "LSB", "wide FM", "computer's FM", "computer's USB", "CW", "AM", "data" };
#define ON(bit) ((PMR171_VU_OPEN & (bit)) != 0)

/* what the steps say may key, said here a second time: nothing else, whatever the sum */
static int may(uint32_t hz, unsigned s)
{
    if (hz >= 144000000u && hz <= 148000000u) return (s == S_USB || s == S_LSB) && ON(2);
    if (hz >= 430000000u && hz <= 450000000u) return s == S_FM ? hz >= VU70_HZ_CHIP && ON(1) : (s == S_USB || s == S_LSB) && ON(4);
    return 0;
}

/* the reason a key-up there ends in, by the cores the glue asks and in its order; 0: it keys */
static unsigned no(uint32_t hz, unsigned s)
{
    const txsw_row_t *r = txsw_row(TXSW_PMR171, 2u);
    static const uint8_t pm[S_N] = { TXP_MODE_FM, TXP_MODE_USB, TXP_MODE_LSB, TXP_MODE_FM, TXP_MODE_FM, TXP_MODE_USB, TXP_MODE_CW, TXP_MODE_AM, TXP_MODE_DIGI };
    static const uint8_t cm[S_N] = { TXC_FM, TXC_SSB, TXC_SSB, TXC_FM, TXC_FM, TXC_SSB, TXC_CW, TXC_AM, TXC_DIGI };
    const uint8_t mode = pm[s];
    const int narrow = s == S_FM;
    const txc_vu_t *b = txc_vu_row(6u, 2u, hz, narrow);
    if (txsw_vu_mode_refused(r, hz, mode)) return 70u;
    if (txr_spur(hz)) return 76u;
    if (txsw_vu_unknown(r, hz)) return 57u;
    if (!txc_vu_ready(b)) return 57u;
    const txc_in_t in = { .mode = cm[s], .fm_5k = s == S_WIDE, .dsp_sound = s == S_FMPC || s == S_USBPC, .dial_hz = hz, .fm_hi_hz = 30000000u,
                          .vu_path = b->path, .tx_if_hz = 45000000u, .xtal_hz = 26000000u, .pa36_fm_hi = 0xFFB8, .bw43_fm_hi = TXC_FM_BW43 };
    const txc_refuse_t c = txc_refused(&in);
    if (c == TXC_NK_VU || c == TXC_NK_VU_MIC || c == TXC_NK_VU_NARROW) return c == TXC_NK_VU ? 70u : c == TXC_NK_VU_MIC ? 80u : 81u;
    if (!meters_vu_known(b->path == TXC_VU_IF ? meters_vu_if(METERS_PMR171, 2u, hz) : meters_vu_band(METERS_PMR171, 2u, hz))) return 59u;
    return 0u;
}

static void t_refusals(void)
{
    static const uint32_t hz[] = { 144010000u, 146520000u, 147990000u, 430010000u, 432900000u, 433000000u, 446000000u, 449990000u };
    unsigned open = 0;
    for (uint32_t h = 100000000u; h <= 530000000u; h += 5000u)
        for (unsigned s = 0; s < S_N; s++) {
            const int keys = no(h, s) == 0u;
            open += (unsigned)keys;
            if (keys != may(h, s)) { CHECK(0, "%u Hz, %s: %u", (unsigned)h, sound[s], no(h, s)); return; }
        }
    CHECK((open != 0u) == (PMR171_VU_OPEN != 0), "%u places open", open);
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++)
        for (unsigned s = 0; s < S_N; s++) {
            const int two = hz[i] < 300000000u, fm = s == S_FM || s == S_WIDE || s == S_FMPC, high = hz[i] >= VU70_HZ_CHIP;
            const unsigned is = no(hz[i], s);
            CHECK((is == 0u) == may(hz[i], s), "%u Hz, %s: %u", (unsigned)hz[i], sound[s], is);
            if (is == 0u) continue;
            /* and the words are true.  A mode the band is shut in: 70.  FM on 2 m, or on 70 cm by the IF path: 70 too, or, where narrow FM keys, what
             * stands in the way (80, 81), the sound over all of 70 cm; 57 where the band has nothing ready for it.  Sideband from the computer: 80 where the microphone's keys */
            const unsigned says = !fm ? (s == S_USBPC && ON(two ? 2 : 4) ? 80u : 70u)
                : two ? (ON(2) ? 70u : 76u)
                : s == S_FM ? (ON(4) && !high ? 70u : 57u)
                : ON(1) && high ? (s == S_WIDE ? 81u : 80u) : ON(4) ? (s == S_FMPC ? 80u : 70u) : 57u;
            CHECK(is == says, "%u Hz, %s: says %u, not %u", (unsigned)hz[i], sound[s], is, says);
        }
    /* each path has its own numbers, as the file has them */
    const txc_vu_t *chip = txc_vu_row(6u, 2u, 446000000u, 1);
    CHECK(chip->least_w == VU70_CHIP_LEAST_W && meters_vu_band(METERS_PMR171, 2u, 446000000u)->rev_counts_w == VU70_CHIP_REV_LINE, "the BK4819's own on 70 cm");
    CHECK(meters_vu_if(METERS_PMR171, 2u, 446000000u)->rev_counts_w == VU70_REV_LINE && meters_vu_if(METERS_PMR171, 2u, 146520000u)->rev_counts_w == VU2M_REV_LINE
          && meters_vu_if(METERS_PMR171, 2u, 446000000u)->settle_ms == VU70_SETTLE, "the IF path's meters");
    static const uint32_t ends[] = { 144000000u, 148000000u, 430000000u, 450000000u };
    for (unsigned i = 0; i < 4u; i++)
        CHECK(meters_vu_if(METERS_PMR171, 2u, ends[i])->settle_ms == txc_vuf_settle_ms(ends[i]) && txc_vuf_settle_ms(ends[i]) == (i < 2u ? VU2M_SETTLE : VU70_SETTLE),
              "%u Hz: the drive rule waits %u ms, the meter %u", (unsigned)ends[i], (unsigned)txc_vuf_settle_ms(ends[i]), meters_vu_if(METERS_PMR171, 2u, ends[i])->settle_ms);
    CHECK(txc_vu_row(6u, 2u, 146520000u, 0)->least_w == VU2M_LEAST_W && (!ON(4) || txc_vu_row(6u, 2u, 446000000u, 0)->least_w == VU70_LEAST_W), "the IF path's least");
    const txsw_row_t *r = txsw_row(TXSW_PMR171, 2u);
    CHECK(txsw_vu_mode_refused(r, 143990000u, TXP_MODE_USB) && txsw_vu_mode_refused(r, 451000000u, TXP_MODE_CW), "beside the bands: 70 at every step");
    CHECK(no(143990000u, S_FM) == 57u && no(429990000u, S_FM) == 57u && no(451000000u, S_FM) == 57u, "FM beside the bands: 57");
    CHECK(txsw_vu_sweep_refused(r, 144000000u, 148000000u) && txsw_vu_sweep_refused(r, 430000000u, 450000000u), "the SWR sweep: shut at every step");
    CHECK(!strcmp(txr_text(TXR_VU_MODE), ON(6) ? "TX off: mode not on this band" : "TX off: FM only on this band")
          && !strcmp(txr_text(TXR_VU_MIC), ON(6) ? "TX off: needs mic audio here" : "TX off: 70 cm needs mic audio")
          && !strcmp(txr_text(TXR_SPUR), ON(2) ? "TX off: stray signals, 10/6 m" : "TX off: stray signals, 10/6/2 m"), "70 says %s, 80 %s", txr_text(TXR_VU_MODE), txr_text(TXR_VU_MIC));
    for (int k = TXR_NONE + 1; k < TXR_COUNT; k++) CHECK(strlen(txr_text((txr_reason_t)k)) <= TXR_TEXT_MAX, "too long for its line: %s", txr_text((txr_reason_t)k));
    CHECK(txr_spur(28500000u) && txr_spur(50100000u) && !txr_spur_shut(28500000u) && txr_spur(146520000u) == !ON(2), "10 m and 6 m as before");
}

/* each lock by itself, whatever the others say: a key-up has to pass them all, so one gone would not show above */
static void t_locks(void)
{
    const txsw_row_t *r = txsw_row(TXSW_PMR171, 2u);
    CHECK(txc_vu_ready(txc_vu_row(6u, 2u, 146520000u, 0)) == ON(2) && txc_vu_ready(txc_vu_row(6u, 2u, 146520000u, 1)) == ON(2), "2 m's row");
    CHECK(txc_vu_ready(txc_vu_row(6u, 2u, 446000000u, 1)) == ON(1) && txc_vu_ready(txc_vu_row(6u, 2u, VU70_HZ_CHIP, 1)) == ON(1), "the BK4819's own row on 70 cm");
    CHECK(txc_vu_ready(txc_vu_row(6u, 2u, 430010000u, 0)) == ON(4) && txc_vu_ready(txc_vu_row(6u, 2u, 430010000u, 1)) == ON(4), "70 cm's IF rows");
    CHECK((txc_vu_row(6u, 2u, 446000000u, 0)->path == TXC_VU_IF) == ON(4), "and at 446 MHz");
    CHECK(txsw_vu_unknown(r, 146520000u) == !ON(2) && txsw_vu_unknown(r, 446000000u) == !ON(5), "the confirm switch, a bit a band");
    /* each band's values known by its own bits alone: at one shut nothing is ready to switch */
    for (uint32_t h = 144000000u; h <= 450000000u; h += h == 148000000u ? 282000000u : 1000000u)
        CHECK(((txsw_missing(r, h) & (1u << TXSW_K_DAC_VU)) == 0u) == (h < 300000000u ? ON(2) : ON(5)), "%u Hz: values missing %x", (unsigned)h, (unsigned)txsw_missing(r, h));
    CHECK(txr_spur_shut(146520000u) == !ON(2) && txr_spur_shut(144000000u) == !ON(2) && txr_spur_shut(148000000u) == !ON(2) && !txr_spur_shut(446000000u), "2 m's stray signals");
    for (uint8_t m = 0; m < TXP_MODE_COUNT; m++) {
        const int sb = m == TXP_MODE_USB || m == TXP_MODE_LSB, fm = m == TXP_MODE_FM;
        CHECK(txsw_vu_mode_refused(r, 146520000u, m) == !(fm || (sb && ON(2))) && txsw_vu_mode_refused(r, 446000000u, m) == !(fm || (sb && ON(4))), "the mode table, mode %u", m);
    }
    /* the carrier's own, on a path that is open: FM by the IF in no step, and no sound but the microphone's in sideband */
    static const uint32_t at[] = { 146520000u, 430010000u, 446000000u };
    for (unsigned i = 0; i < 3u; i++)
        for (unsigned k = 0; k < 4u; k++) {
            txc_in_t in = { .mode = TXC_FM, .fm_5k = k & 1u, .dsp_sound = (uint8_t)(k >> 1), .dial_hz = at[i], .fm_hi_hz = 30000000u, .vu_path = TXC_VU_IF, .tx_if_hz = 45000000u, .xtal_hz = 26000000u };
            const txc_refuse_t f = txc_refused(&in);
            in.mode = TXC_SSB;
            const txc_refuse_t s = txc_refused(&in);
            CHECK((f == TXC_NK_VU || f == TXC_NK_VU_MIC || f == TXC_NK_VU_NARROW) && (f == TXC_NK_VU_MIC) == ((k >> 1) && i > 0u) && (s == TXC_NK_VU_MIC) == (k >> 1), "%u Hz by the IF path, case %u: FM %d, sideband %d", (unsigned)at[i], k, (int)f, (int)s);
        }
    CHECK(!strcmp(txp_reason(TXP_REFUSED_VU_MODE), ON(6) ? "V/UHF: mode shut" : "V/UHF: FM only"), "the policy's short text: %s", txp_reason(TXP_REFUSED_VU_MODE));
}

#if PMR171_VU_OPEN >= 1
typedef struct { float most, end, swr; unsigned ms, why; } run_t;

static float count_of(const meters_vu_t *m, float w)
{
    float lo = 60.0f, hi = 2000.0f;
    for (int i = 0; i < 40; i++) { const float c = 0.5f * (lo + hi); if (meters_vu_fwd_w(m, c) < w) lo = c; else hi = c; }
    return w > 0.0f ? lo : 60.0f;
}

/* watts of the BK4819's own FM: straight in log watts between those read (rows 12, 42, 45 and 46), at level 0 and in what each level adds.
 * MADE UP: level 1 under 442 MHz as there, levels 2 and 3 under 446 as there, and every level over the unit's own */
static float along(const uint32_t *at, const float *w, unsigned n, uint32_t hz)
{
    unsigned i = 1;
    if (hz <= at[0]) return w[0];
    while (i < n - 1u && hz > at[i]) i++;
    return hz >= at[i] ? w[i] : w[i - 1u] * powf(w[i] / w[i - 1u], (float)(hz - at[i - 1u]) / (float)(at[i] - at[i - 1u]));
}
static float chip_w(uint32_t hz, unsigned level)
{
    static const uint32_t at[7] = { 430010000u, 432010000u, 433000000u, 435000000u, 440000000u, 446000000u, 449990000u }, up[3] = { 442000000u, 446000000u, 449990000u };
    static const float low[7] = { 5.45f, 5.27f, 5.12f, 4.763f, 3.50f, 2.13f, 1.45f };
    static const float add[8][3] = { { 1.0f, 1.0f, 1.0f }, { 1.58f, 1.81f, 2.014f }, { 2.68f, 2.68f, 3.462f }, { 3.24f, 3.24f, 4.503f },
                                     { 3.7f, 3.7f, 5.1f }, { 4.0f, 4.0f, 5.5f }, { 4.2f, 4.2f, 5.8f }, { 4.3f, 4.3f, 5.9f } };
    return along(at, low, 7u, hz) * along(up, add[level], 3u, hz);
}

/* the reflected detector's own counts a watt: 0 as the number in the file has it, else this many times forward's, whatever the number says */
static float rev_true;

/* one steady key-up of at most ms: a tick each 10 ms, a meter result each 50.  unit: the watts of this radio over the bench's */
static run_t key_up(uint32_t hz, unsigned s, uint8_t step, float unit, float swr, uint8_t threshold, uint8_t limit_w, uint8_t tot_s, unsigned ms)
{
    const txc_vu_t *b = txc_vu_row(6u, 2u, hz, s == S_FM);
    const int chip = b->path == TXC_VU_CHIP;
    const meters_vu_t *m = chip ? meters_vu_band(METERS_PMR171, 2u, hz) : meters_vu_if(METERS_PMR171, 2u, hz);
    const float ask = txc_vu_target_w(step), rho = (swr - 1.0f) / (swr + 1.0f);
    txc_vu_loop_t lv;
    txc_vuf_t f = { 0 };
    txc_vuf_was_t was = { 0 };
    txpr_t p;
    txpr_out_t out = { 0 };
    txpr_in_t in = { .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1200, .freq_hz = hz, .swr_threshold = threshold, .tot_s = tot_s,
                     .temp_limit_c = 70, .dt_ms = 10, .watt_w = limit_w, .vu_row = 1, .swr_fwd_w = 1.0f };
    run_t r = { 0 };
    unsigned since = 0;
    txpr_init(&p, TXPR_PMR171, 2u);
    for (unsigned t = 0; t < 10u; t++) { in.clock++; txpr_tick(&p, &in, &out); }
    CHECK(out.keyup == TXPR_OK, "%u Hz: refused by the protection, %d", (unsigned)hz, (int)out.keyup);
    txc_vu_start(&lv, 7, b->least_w);
    if (!chip) {
        const float aim = txc_vuf_aim_w(b, hz, ask, 0);
        txc_vuf_start(&f, b, hz, txc_vuf_first(b, &was, hz, 0u, aim, 0), aim, 0);
    }
    in.keyed = in.key_req = 1;
    for (r.ms = 10; r.ms <= ms; r.ms += 10u) {
        const float w = unit * (chip ? chip_w(hz, lv.level) : txc_vuc_w(b, f.f) * txc_vuf_gain(b, hz));
        if (w > r.most) r.most = w;
        r.end = w;
        in.clock++;
        in.swr_new = r.ms % 50u == 0u;
        if (in.swr_new) {
            const float cf = count_of(m, w), cr = 60.0f + w * rho * rho * (rev_true > 0.0f ? rev_true * (hz < 300000000u ? VU2M_FWD_LINE : VU70_FWD_LINE) : m->rev_counts_w);
            meters_power_t pw = { 0 };
            meters_power_vu(m, 10.0f, cf, cr, &pw);
            const float stop = meters_vu_stop_w(m, cf);
            in.swr = r.swr = pw.swr, in.fwd_w = stop, in.shown_w = meters_vu_fwd_w(m, cf), in.swr_fwd_w = in.shown_w;
            since += 50u;
            if (chip) (void)txc_vu_next(&lv, ask, in.shown_w);
            else {
                const float had = f.f;
                if (txc_vuf_next(&f, ask, in.shown_w, stop, since < txc_vuf_settle_ms(hz)) != had) since = 0;
            }
            in.vu_low = chip ? lv.low : f.low;
        }
        txpr_tick(&p, &in, &out);
        if (out.unkey) { r.why = (unsigned)out.keyup; break; }
    }
    if (say) printf("%9u %-9s step %2u unit %.2f SWR %.1f/%u limit %2u: most %.2f, end %.2f W, SWR %.2f, %u ms, %u\n",
                    (unsigned)hz, sound[s], step, (double)unit, (double)swr, threshold, limit_w, (double)r.most, (double)r.end, (double)r.swr, r.ms, r.why);
    return r;
}

static void t_keyups(void)
{
    static const uint32_t hz[] = { 144010000u, 146520000u, 147990000u, 430010000u, 432900000u, 433000000u, 435000000u, 438000000u, 440000000u, 442000000u, 443500000u, 445000000u, 446000000u, 448000000u, 449990000u };
    unsigned walked = 0;
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++)
        for (unsigned s = 0; s <= S_USB; s++) {     /* USB: a steady tone, as a tune or a whistle */
            if (no(hz[i], s) != 0u) continue;
            const txc_vu_t *b = txc_vu_row(6u, 2u, hz[i], s == S_FM);
            const int chip = b->path == TXC_VU_CHIP;
            /* a level under the least is held where the next would pass 5 W (VU70_HOLD): 2.70 W */
            const float least = chip && VU70_HOLD ? TXC_VU_TOP_W / TXC_VU_UP : b->least_w, can = chip ? 9.0f : txc_vuc_w(b, txc_vuf_top(b, hz[i])) * txc_vuf_gain(b, hz[i]);
            const float low = chip ? chip_w(hz[i], 0u) : 0.0f;      /* the BK4819's lowest level: nothing goes under it, so near the edge a strong radio is a little over 5 W, never at 6 */
            walked++;
            for (uint8_t step = 1; step <= 25u; step += 12u)
                for (float unit = 0.9f; unit < 1.15f; unit += 0.1f) {
                    run_t r = key_up(hz[i], s, step, unit, 1.1f, 2u, 20u, 60u, 8000u);
                    if (unit * can < least) {   /* the last factor read doesn't give the least there: ended for it, 79 */
                        CHECK(r.why == (unsigned)TXPR_VU_LOW && r.most < TXC_VU_CAP_W, "%u Hz, %s, x%.1f: %.2f W is all there is: ended by %u", (unsigned)hz[i], sound[s], (double)unit, (double)(unit * can), r.why);
                        continue;
                    }
                    CHECK(r.why == 0u && r.most < TXC_VU_CAP_W, "%u Hz, %s, step %u, x%.1f: ended by %u, most %.2f W", (unsigned)hz[i], sound[s], step, (double)unit, r.why, (double)r.most);
                    CHECK(r.end >= least * 0.99f && (r.end <= 5.1f || r.end <= unit * low * 1.001f) && r.swr < 1.4f, "%u Hz, %s, step %u, x%.1f: settles at %.2f W, SWR %.2f", (unsigned)hz[i], sound[s], step, (double)unit, (double)r.end, (double)r.swr);
                }
            if (can < least) continue;
            /* a bad load: the SWR trip at 2 ends it soon, at each step; without a load (SWR 10) too */
            for (uint8_t step = 1; step <= 25u; step += 12u) {
                const run_t a = key_up(hz[i], s, step, 1.0f, 3.0f, 2u, 20u, 60u, 8000u), o = key_up(hz[i], s, step, 1.0f, 10.0f, 2u, 20u, 60u, 8000u);
                CHECK(a.why == (unsigned)TXPR_VSWR_HIGH && a.ms < 3000u && o.why == (unsigned)TXPR_VSWR_HIGH && o.ms <= a.ms, "%u Hz, %s, step %u: SWR 3 ends by %u at %u ms, 10 by %u at %u", (unsigned)hz[i], sound[s], step, a.why, a.ms, o.why, o.ms);
            }
            /* and on a radio whose reflected detector reads as its forward one does, whatever the number in the file is */
            rev_true = 1.0f;
            for (uint8_t step = 1; step <= 25u; step += 12u) {
                const run_t a = key_up(hz[i], s, step, 1.0f, 3.0f, 2u, 20u, 60u, 8000u);
                CHECK(a.why == (unsigned)TXPR_VSWR_HIGH && a.ms < 5000u, "%u Hz, %s, step %u: a detector as forward's: SWR 3 ends by %u at %u ms, read as %.2f", (unsigned)hz[i], sound[s], step, a.why, a.ms, (double)a.swr);
            }
            rev_true = 0.0f;
            /* a limit under what goes out; and a radio that gives three times the watts: the protection ends both */
            const run_t l = key_up(hz[i], s, 25u, 1.0f, 1.1f, 2u, 1u, 60u, 8000u), h = key_up(hz[i], s, 25u, 3.0f, 1.1f, 2u, 20u, 60u, 8000u);
            CHECK(l.why == (unsigned)TXPR_WATT_HIGH, "%u Hz, %s: 1 W limit, ended by %u, %.2f W", (unsigned)hz[i], sound[s], l.why, (double)l.end);
            CHECK(h.why != 0u || h.end < TXC_VU_CAP_W, "%u Hz, %s: three times the watts: %.2f W goes on", (unsigned)hz[i], sound[s], (double)h.end);
            /* the TX timer, at its shortest */
            const run_t t = key_up(hz[i], s, 13u, 1.0f, 1.1f, 2u, 20u, 40u, 60000u);
            CHECK(t.why == (unsigned)TXPR_TOT && t.ms >= 39900u && t.ms <= 40100u, "%u Hz, %s: the timer: %u at %u ms", (unsigned)hz[i], sound[s], t.why, t.ms);
        }
    unsigned want = 0;
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++) want += (unsigned)(may(hz[i], S_FM) + may(hz[i], S_USB));
    CHECK(walked == want && want >= 3u, "%u kinds of key-up walked, of %u", walked, want);
}
#endif

int main(int argc, char **argv)
{
    (void)argv;
    say = argc > 1;
    t_refusals();
    t_locks();
#if PMR171_VU_OPEN >= 1
    t_keyups();
#endif
    printf("vu open, step %d: %d failed\n", (int)PMR171_VU_OPEN, fails);
    return fails != 0;
}
