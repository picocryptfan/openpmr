/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test for fmbench.h on the firmware's own FM modulator: TxProcessor_FM is taken out of tx_processor.c by the
 * Makefile (FM_SRC) and run with UHSDR's sine table and stand-ins for the rest. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fmbench.h"
#include "dds_table.h"

typedef float float32_t;
enum { B = 32, BLOCKS = 300 };
typedef float32_t audio_block_t[B];
typedef struct { float32_t i_buffer[B], q_buffer[B]; } iq_buffer_t;
typedef struct { double ph, step; } soft_dds_t;
static struct { struct { float subaudible_tone_gen_freq; bool tone_burst_active; soft_dds_t subaudible_tone_dds, tone_burst_dds; } fm_conf; } ads;
#define IQ_SAMPLE_RATE 48000
static uint8_t pmr171_fm_bench;
static bool dev_5k;
static bool RadioManagement_FmDevIs5khz(void) { return dev_5k; }
static uint32_t softdds_phase_shift90(uint32_t k) { return (k + 3 * DDS_TBL_SIZE / 4) % DDS_TBL_SIZE; }
static void softdds_addSingleTone(soft_dds_t *d, float32_t *b, const size_t n, float32_t scale)
{
    for (size_t k = 0; k < n; k++)
    {
        b[k] += (float32_t)(32767.0 * sin(d->ph)) * scale;
        d->ph += d->step;
    }
}
#include FM_SRC

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The largest step away from CW's carrier, -12 kHz: each sample is the one before turned by -90 degrees, as
 * FreqShift_QuarterFs turns CW's envelope. In table steps of 1/1024 turn; *amp gets the level against CW's 32767. */
static double run(uint8_t sw, double tone_hz, double audio, double *amp)
{
    static audio_block_t a[2];
    static iq_buffer_t iq;
    double worst = 0, pi = 0, pq = 0, lo = 1e9, hi = 0;
    pmr171_fm_bench = sw;
    ads.fm_conf.subaudible_tone_gen_freq = (float)tone_hz;
    ads.fm_conf.subaudible_tone_dds.step = 2.0 * 3.14159265358979 * tone_hz / 48000.0;
    const float g = fmbench_gain(sw, 0.875f);
    for (int b = 0; b < BLOCKS; b++)
    {
        for (int k = 0; k < B; k++)
        {
            a[0][k] = (float)(audio * sin(2.0 * 3.14159265358979 * 1000.0 * (b * B + k) / 48000.0));
        }
        CHECK(TxProcessor_FM(a, &iq, B, -12000), "the modulator gives a signal");
        for (int k = 0; k < B; k++)
        {
            const double i = iq.i_buffer[k] * g, q = iq.q_buffer[k] * g, m = sqrt(i * i + q * q) / 32767.0;
            if (b > 0)   /* the first block holds the pre-emphasis filter's tail from the run before */
            {
                const double off = fabs(atan2(q * pq - i * -pi, i * pq + q * -pi)) * 1024.0 / (2.0 * 3.14159265358979);
                worst = off > worst ? off : worst;
            }
            lo = m < lo ? m : lo;
            hi = m > hi ? m : hi;
            pi = i;
            pq = q;
        }
    }
    CHECK(hi - lo < 0.001, "switch %u: a constant level (%.5f to %.5f)", sw, lo, hi);
    *amp = hi;
    return worst;
}

int main(void)
{
    double amp;
    for (int five = 0; five < 2; five++)
    {
        dev_5k = five != 0;
        /* as built: FM without audio is already CW's carrier, 1.16 dB down; the sub-tone and audio turn it */
        CHECK(run(0, 0, 0, &amp) < 0.05 && fabs(amp - 0.875) < 0.001, "silent FM is CW's carrier at 0.875 (%.4f)", amp);
        CHECK(run(0, 67.0, 0, &amp) >= 0.9, "the sub-tone modulates");
        CHECK(run(0, 0, 3000, &amp) >= 0.9, "audio modulates");
        CHECK(run(FMB_STROBE, 67.0, 0, &amp) >= 0.9 && fabs(amp - 0.875) < 0.001, "the strobe bit leaves the samples");
        /* quiet: neither does, the level kept */
        CHECK(run(FMB_QUIET, 67.0, 3000, &amp) < 0.05 && fabs(amp - 0.875) < 0.001, "quiet: a plain carrier at 0.875 (%.4f)", amp);
        /* level: CW's, the modulation kept; both: CW's samples */
        CHECK(run(FMB_LEVEL, 67.0, 0, &amp) >= 0.9 && fabs(amp - 1.0) < 0.001, "level: CW's, with the tone (%.4f)", amp);
        CHECK(run(FMB_LEVEL | FMB_QUIET, 67.0, 3000, &amp) < 0.05 && fabs(amp - 1.0) < 0.001, "both: CW's samples (%.4f)", amp);
    }
    for (unsigned sw = 0; sw < 8; sw++)
    {
        CHECK(fmbench_hold((uint8_t)sw, 1, 0), "CW holds the strobe whatever the switch");
        CHECK(!fmbench_hold((uint8_t)sw, 0, 0), "USB and AM never do");
        CHECK(!!fmbench_hold((uint8_t)sw, 0, 1) == !!(sw & FMB_STROBE), "FM only with its bit (%u)", sw);
    }
    printf("fmbench: %d failed\n", fails);
    return fails != 0;
}
