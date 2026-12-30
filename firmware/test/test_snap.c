/* stock-small M8: key 7 held tunes onto the carrier in the passband. UiSpectrum_CalculateSnap (ui_spectrum.c) and
 * snap_start (pmr171_uikeys_glue.c), cut out by the Makefile, on made-up spectra: a Hann-windowed tone at a known
 * distance from the dial, laid out in FFT_Samples as UiSpectrum_CalculateDBm lays it out. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef float float32_t;
typedef unsigned long ulong;
#define PMR171_BOARD
#define STM32H7
#define PSK_OFFSET 500
#define UFM_SECONDARY 0
enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { DigitalMode_None, DigitalMode_RTTY, DigitalMode_BPSK };
enum { TRX_MODE_RX, TRX_MODE_TX };
#define N 512
static struct { uint16_t spec_len; float32_t FFT_Samples[1024]; } sd = { N / 2, {0} };
static struct { uint8_t dmod_mode, digital_mode, digi_lsb, cw_lsb, txrx_mode; uint32_t cw_sidetone_freq, sysclock; } ts;
static struct { bool CW_signal; ulong snap_carrier_freq; } ads;
static struct { uint32_t tune_old, tune_new; } df;
static struct { bool snap; uint8_t n; uint32_t since; } sc;
static struct { bool snap_enable; } cw_decoder_config = { true };
static uint32_t moved_from, moved_to;
static void Pmr171ChanUi_FreqMoved(uint32_t a, uint32_t b) { moved_from = a; moved_to = b; }
static void UiSpectrum_CwSnapDisplay(float32_t d) { (void)d; }

#include SNAP_FN

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BIN (96000.0f / N)      /* 48 kHz sampled, N reals of I/Q: 187.5 Hz a bin at magnify 0 */
#define POS (N / 4)

/* the size of a Hann-windowed tone d bins from a bin's middle */
static double hann(double d)
{
    if (fabs(d) < 1e-9) return 1.0;
    if (fabs(fabs(d) - 1.0) < 1e-9) return 0.5;
    const double x = acos(-1.0) * d;
    return fabs(sin(x) / x / (1.0 - d * d));
}

static void tone(float off_hz, float bin)
{
    for (int c = 0; c < N; c++)      /* the dial's own bin is POS - 1 (UiSpectrum_CalculateDBm) */
        sd.FFT_Samples[c] = (float)(1000.0 * hann(c - (POS - 1) - (double)off_hz / bin));
}

/* passes until it tunes, at most max; the dial's move in Hz */
static int run(float off, float bin, float lo, float hi, int max, int *passes)
{
    int p = 0;
    tone(off, bin);
    while (p < max && sc.snap) { UiSpectrum_CalculateSnap((float)POS + roundf(lo / bin), (float)POS + roundf(hi / bin), POS, bin); p++; }
    if (passes) *passes = p;
    return (int)(df.tune_new - df.tune_old);
}

static void dial(uint32_t hz) { df.tune_old = df.tune_new = hz; }

int main(void)
{
    int p;
    /* AM: from every side, on low and high bands, right after a jump of the dial: within a tenth of a bin */
    ts.dmod_mode = DEMOD_AM;
    static const uint32_t dials[] = { 1840000, 28500000, 7100000, 145000000, 3600000 };
    for (unsigned b = 0; b < 2; b++) {
        const float bin = b ? BIN / 8 : BIN;     /* the span at 48 and at 6 kHz */
        for (unsigned i = 0; i < sizeof dials / sizeof dials[0]; i++)
            for (int off = -1900; off <= 1900; off += 137) {
                dial(dials[i]); moved_to = 0;
                CHECK(strcmp(snap_start(), "Tuning onto the carrier") == 0 && sc.snap, "armed in AM");
                const int got = run((float)off, bin, -3000, 3000, 50, &p);
                CHECK(fabsf((float)(got - off)) <= bin * 0.1f + 1.0f, "dial %u, carrier %d Hz off, tuned %d", (unsigned)dials[i], off, got);
                CHECK(p == 10 && !sc.snap, "ten passes, then done: %d", p);
                CHECK(moved_to == df.tune_new && moved_from == dials[i], "the channel's TX off hears of the move");
            }
    }
    /* what isn't asked for moves nothing */
    dial(7100000); tone(500, BIN);
    for (int i = 0; i < 40; i++) UiSpectrum_CalculateSnap(POS - 16, POS + 16, POS, BIN);
    CHECK(df.tune_new == 7100000, "no key, no move");
    /* a second press starts its count again */
    (void)snap_start(); (void)run(500, BIN, -3000, 3000, 4, &p); (void)snap_start();
    CHECK(run(500, BIN, -3000, 3000, 50, &p) > 480 && p == 10, "pressed twice: ten from the second, %d", p);
    /* CW: only while a dot or dash is heard; the carrier ends on the pitch */
    ts.dmod_mode = DEMOD_CW; ts.cw_sidetone_freq = 750; dial(14050000);
    (void)snap_start(); ads.CW_signal = false;
    CHECK(run(900, BIN / 8, 500, 1000, 30, &p) == 0 && sc.snap && p == 30, "a gap in the CW counts for nothing");
    ads.CW_signal = true;
    int got = run(900, BIN / 8, 500, 1000, 30, &p);
    CHECK(got >= 147 && got <= 153, "CW heard at 900 Hz with a 750 Hz pitch: up 150, got %d", got);
    ts.cw_lsb = 1; dial(7010000); (void)snap_start();
    got = run(-900, BIN / 8, -1000, -500, 30, &p);
    CHECK(got >= -153 && got <= -147, "CW on the lower side: down 150, got %d", got);
    ads.CW_signal = false;
    /* PSK31 both sides */
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_BPSK; dial(14070000); (void)snap_start();
    got = run(540, BIN / 8, 400, 600, 30, &p);
    CHECK(got >= 37 && got <= 43, "PSK31 at 540 Hz: up 40, got %d", got);
    ts.digi_lsb = 1; dial(3580000); (void)snap_start();
    got = run(-540, BIN / 8, -600, -400, 30, &p);
    CHECK(got >= -43 && got <= -37, "PSK31 on LSB: down 40, got %d", got);
    /* where it can't: it says so and arms nothing */
    static const uint8_t no[] = { DEMOD_USB, DEMOD_LSB, DEMOD_FM };
    for (unsigned i = 0; i < sizeof no; i++) {
        ts.dmod_mode = no[i]; sc.snap = false;
        CHECK(strcmp(snap_start(), "7 held tunes in AM, CW and PSK31") == 0 && !sc.snap, "mode %u", no[i]);
    }
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY;
    (void)snap_start(); CHECK(!sc.snap, "not in RTTY");
    ts.dmod_mode = DEMOD_AM; ts.txrx_mode = TRX_MODE_TX;
    (void)snap_start(); CHECK(!sc.snap, "not while sending");
    ts.txrx_mode = TRX_MODE_RX; cw_decoder_config.snap_enable = false;
    (void)snap_start(); CHECK(!sc.snap, "not with the row off, as the stock");
    printf("snap: %d failures\n", fails);
    return fails != 0;
}
