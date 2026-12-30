/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-join: transmit's I/Q balance and the drive factor.  The firmware's own text: the balance worked out for a
 * frequency (audio_management.c), and the last stage before the DAC, which puts the factor and the balance on the
 * samples (tx_processor.c, audio_driver.c).
 * - Above the last point that is set the balance is that point's; between the points UHSDR's line, as before.
 * - The factor is set once, at the key-up.  A tune put off until after it brings the new band's balance in later: a
 *   tone's I and Q stay at or under the factor with either band's balance, on HF as on 2 m and 70 cm, and the ratio of
 *   I to Q, which the balance is for, is UHSDR's.
 * - Receive is UHSDR's everywhere. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "build/audio_bits.h"   /* IqSample_t and the DAC's word, out of the fork's audio_driver.h */
typedef float float32_t;
typedef struct { float32_t i, q; } iq_float_t;
#include IQB_TYPES
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW };
enum { FREQ_IQ_CONV_MODE_OFF, FREQ_IQ_CONV_ON };
enum { IQ_TRANS_OFF = 0, IQ_TRANS_ON };
#define TX_POWER_FACTOR_MAX_INTERNAL 0.55
#define BLOCK 32
typedef struct { float32_t i_buffer[BLOCK], q_buffer[BLOCK]; } iq_buffer_t;
static struct { float32_t iq_phase_balance_rx, iq_phase_balance_tx[2]; } ads;
static struct {
    volatile iq_float_t rx_adj_gain_var, tx_adj_gain_var[2];
    float32_t tx_power_factor;
    uint8_t dmod_mode, digital_mode, iq_freq_mode, txrx_mode;
} ts = { .iq_freq_mode = FREQ_IQ_CONV_ON, .txrx_mode = TRX_MODE_TX };
static bool zero_if;
static bool RadioManagement_IsTxAtZeroIF(uint8_t m, uint8_t d) { (void)m; (void)d; return zero_if; }
static void arm_scale_f32(const float32_t *a, float32_t s, float32_t *d, uint32_t n) { for (uint32_t i = 0; i < n; i++) d[i] = a[i] * s; }
static void arm_add_f32(const float32_t *a, const float32_t *b, float32_t *d, uint32_t n) { for (uint32_t i = 0; i < n; i++) d[i] = a[i] + b[i]; }
static int trim;   /* stock-gaps: the unit's own, id 583 */
int Pmr171EepromCal_IqTrim(void);
int Pmr171EepromCal_IqTrim(void) { return trim; }
#include IQB_BAL
#include IQB_PHASE
#include IQB_FINAL

static int fails, checks;
#define CHECK(x, ...) do { checks++; if (!(x)) { fails++; if (fails < 20) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static void rows(int gain_lo, int gain_10, int gain_up, int phase_lo, int phase_10, int phase_up)
{
    for (int i = 0; i < IQ_FREQ_NUM; i++) {
        const int g = i == IQ_10M_UP ? gain_up : i == IQ_10M ? gain_10 : gain_lo;
        const int p = i == IQ_10M_UP ? phase_up : i == IQ_10M ? phase_10 : phase_lo;
        for (int t = 0; t < 2; t++) iq_adjust[i].adj.tx[t] = (iq_adjust_balance_t){ .phase = p, .gain = g };
        iq_adjust[i].adj.rx = (iq_adjust_balance_t){ .phase = p, .gain = g };
    }
}

/* the largest I or Q the DAC gets for a tone at full level, over the factor's own: 1 is exactly the factor */
static float over(bool swap)
{
    const float full = 20000.0f;
    float most = 0;
    iq_buffer_t b;
    IqSample_t out[BLOCK];
    for (int k = 0; k < 40; k++) {
        for (int i = 0; i < BLOCK; i++) {
            const float w = 6.2831853f * (float)(k * BLOCK + i) / (float)(40 * BLOCK);
            b.i_buffer[i] = cosf(w); b.q_buffer[i] = sinf(w);
        }
        TxProcessor_IqFinalProcessing(full, swap, &b, out, BLOCK);
        for (int i = 0; i < BLOCK; i++) {
            const float l = fabsf((float)I2S_correctHalfWord(out[i].l)), r = fabsf((float)I2S_correctHalfWord(out[i].r));   /* the halves back */
            most = l > most ? l : most; most = r > most ? r : most;
        }
    }
    return most / (full * (float)IQ_BIT_SCALE_UP * ts.tx_power_factor);
}

static float ratio(int t) { return ts.tx_adj_gain_var[t].i / ts.tx_adj_gain_var[t].q; }

int main(void)
{
    static const uint32_t up[] = { 29650000u, 29700000u, 50100000u, 54000000u, 144000000u, 146000000u, 148000000u, 430000000u, 446000000u, 450000000u };
    /* no row set (the default): both sides 1, no phase, everywhere */
    for (unsigned i = 0; i < sizeof up / sizeof up[0]; i++) {
        AudioManagement_CalcIqPhaseGainAdjust((float)up[i]);
        for (int t = 0; t < 2; t++)
            CHECK(ts.tx_adj_gain_var[t].i == 1.0f && ts.tx_adj_gain_var[t].q == 1.0f && ads.iq_phase_balance_tx[t] == 0.0f, "no row: %u Hz", up[i]);
    }
    /* stock-gaps: no row set, the unit's trim: 1 + v and 1 - v on the translated path alone, on every band, as the stock's. The
     * two sides' mean stays 1, or a trim costs power (30 Dec 2026: a third of the watts asked for went out) */
    static const int tr[] = { -127, -40, -1, 1, 40, 127 };
    for (unsigned k = 0; k < sizeof tr / sizeof tr[0]; k++) {
        const float v = (float)tr[k] * 5.0f / 2731.0f;
        trim = tr[k];
        for (unsigned i = 0; i < sizeof up / sizeof up[0]; i++) {
            AudioManagement_CalcIqPhaseGainAdjust((float)up[i]);
            CHECK(fabsf(ratio(IQ_TRANS_ON) - (1 + v) / (1 - v)) < 1e-4f, "trim %d: ratio %f", tr[k], (double)ratio(IQ_TRANS_ON));
            CHECK(fabsf(ts.tx_adj_gain_var[IQ_TRANS_ON].i + ts.tx_adj_gain_var[IQ_TRANS_ON].q - 2.0f) < 1e-5f, "trim %d: the drive moved", tr[k]);
            CHECK(ts.tx_adj_gain_var[IQ_TRANS_OFF].i == 1.0f && ts.tx_adj_gain_var[IQ_TRANS_OFF].q == 1.0f, "trim %d: the untranslated path moved", tr[k]);
        }
        ts.tx_power_factor = 0.55f;
        for (int m = 0; m < 4; m++) {
            zero_if = m & 1; ts.dmod_mode = zero_if ? DEMOD_CW : DEMOD_USB;
            const float o = over(m & 2);
            CHECK(fabsf(o - (zero_if ? 1.0f : 1.0f + fabsf(v))) < 1e-3f, "trim %d: %.4f of the factor", tr[k], (double)o);
        }
    }
    zero_if = false; ts.dmod_mode = DEMOD_USB;
    /* a phase row of the user's beside a trim: both, and nothing over the factor */
    rows(IQ_BALANCE_OFF, IQ_BALANCE_OFF, IQ_BALANCE_OFF, 30, 30, 30);
    trim = 127;
    AudioManagement_CalcIqPhaseGainAdjust(14200000.0f);
    ts.tx_power_factor = 0.55f;
    CHECK(fabsf(ratio(IQ_TRANS_ON) - (2731.0f + 635.0f) / (2731.0f - 635.0f)) < 1e-4f && over(false) <= 1.0001f && over(true) <= 1.0001f, "a phase row and a trim: %.4f", (double)over(false));
    trim = 100;   /* and from here on: a row set by the user stands alone */
    /* all set, 10 m's two points 36 apart: the last one's from 29.65 MHz up, both translations */
    rows(10, 20, 56, -5, 8, 30);
    for (unsigned i = 0; i < sizeof up / sizeof up[0]; i++) {
        AudioManagement_CalcIqPhaseGainAdjust((float)up[i]);
        for (int t = 0; t < 2; t++) {
            const float a = 56.0f / 2731.0f;
            CHECK(fabsf(ratio(t) - (1 + a) / (1 - a)) < 1e-5f && fabsf(ads.iq_phase_balance_tx[t] - 30.0f / 2000.0f) < 1e-6f,
                  "%u Hz: ratio %f, phase %f, not the last point's", up[i], ratio(t), ads.iq_phase_balance_tx[t]);
        }
    }
    /* between two points UHSDR's line: 28.875 MHz is halfway */
    AudioManagement_CalcIqPhaseGainAdjust(28875000.0f);
    CHECK(fabsf(ratio(0) - (1 + 38.0f / 2731.0f) / (1 - 38.0f / 2731.0f)) < 1e-5f && fabsf(ads.iq_phase_balance_tx[0] - 19.0f / 2000.0f) < 1e-6f, "10 m between the points");
    /* receive: UHSDR's line on to any frequency, as before */
    AudioManagement_CalcIqPhaseGainAdjust(50100000.0f);
    {
        const float a = -(20.0f + 36.0f * (50.1f - 28.1f) / 1.55f) / 2731.0f, p = (8.0f + 22.0f * (50.1f - 28.1f) / 1.55f) / 2000.0f;
        CHECK(fabsf(ts.rx_adj_gain_var.i - (1 + a)) < 1e-4f && fabsf(ts.rx_adj_gain_var.q - (1 - a)) < 1e-4f && fabsf(ads.iq_phase_balance_rx - p) < 1e-4f,
              "receive on 6 m changed: %f %f %f", ts.rx_adj_gain_var.i, ts.rx_adj_gain_var.q, ads.iq_phase_balance_rx);
    }
    /* one point set, 15 m: its value everywhere; the last set point is held, not the table's last */
    rows(IQ_BALANCE_OFF, IQ_BALANCE_OFF, IQ_BALANCE_OFF, IQ_BALANCE_OFF, IQ_BALANCE_OFF, IQ_BALANCE_OFF);
    iq_adjust[IQ_20M].adj.tx[0].gain = -20; iq_adjust[IQ_15M].adj.tx[0].gain = 40;
    AudioManagement_CalcIqPhaseGainAdjust(146000000.0f);
    CHECK(fabsf(ratio(0) - (1 + 40.0f / 2731.0f) / (1 - 40.0f / 2731.0f)) < 1e-5f, "20 m and 15 m set: 15 m's on 2 m, %f", ratio(0));

    /* a tune put off: the factor of the new band, the balance of the old one, then the new one's */
    static const uint32_t band[] = { 1900000u, 3600000u, 7100000u, 14200000u, 21200000u, 28200000u, 29600000u, 50100000u, 146000000u, 446000000u };
    static const int set[][6] = { { 10, 20, 56, -5, 8, 30 }, { 127, -127, 127, 127, -127, 127 }, { -127, 127, -127, -127, 127, -127 },
                                  { IQ_BALANCE_OFF, 0, 36, IQ_BALANCE_OFF, 0, 36 }, { IQ_BALANCE_OFF, -127, 127, IQ_BALANCE_OFF, 127, -127 } };
    static const float factor[] = { 0.0005f * 100.0f, 0.2f, 0.55f };
    float most = 0;
    for (unsigned s = 0; s < sizeof set / sizeof set[0]; s++) {
        rows(set[s][0], set[s][1], set[s][2], set[s][3], set[s][4], set[s][5]);
        for (unsigned from = 0; from < sizeof band / sizeof band[0]; from++)
            for (unsigned to = 0; to < sizeof band / sizeof band[0]; to++)
                for (unsigned f = 0; f < sizeof factor / sizeof factor[0]; f++)
                    for (int m = 0; m < 4; m++) {
                        zero_if = m & 1; ts.dmod_mode = zero_if ? DEMOD_CW : DEMOD_USB;
                        AudioManagement_CalcIqPhaseGainAdjust((float)band[from]);
                        ts.tx_power_factor = factor[f];                      /* the key-up's */
                        const float a = over(m & 2);
                        AudioManagement_CalcIqPhaseGainAdjust((float)band[to]);   /* the tune, late: the factor as it was */
                        const float b = over(m & 2);
                        most = a > most ? a : most; most = b > most ? b : most;
                        CHECK(a <= 1.0001f && b <= 1.0001f, "rows %u, %u to %u Hz, factor %.3f: %.4f then %.4f of the factor", s, band[from], band[to], (double)factor[f], (double)a, (double)b);
                        CHECK(b > 0.8f || band[to] < 28100000u, "rows %u, %u Hz: %.4f, the drive is gone", s, band[to], (double)b);
                    }
    }
    printf("iqbal: %d checks, %d failed; the most a tone reached is %.4f of the factor\n", checks, fails, (double)most);
    return fails != 0;
}
