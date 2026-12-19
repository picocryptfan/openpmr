/* cpu-idle: the load windows, the shares, the nested audio and the cycle counter's wrap (cpuload.h) */
#include <stdio.h>
#include "cpuload.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define HZ 400000000u   /* PLL1 M8 N400 P2 from the 16 MHz HSE (docs/hardware-reference.md, Clocks) */

static cpuload_t s;
static cpuload_win_t w;
static cpuload_acc_t acc;

/* One main-loop pass at cyc/ms, as the glue runs it. */
static int pass(uint32_t cyc, uint32_t ms)
{
    cpuload_pass(&s, &w, cyc, ms);
    if (!cpuload_due(&w, cyc, ms, HZ))
        return 0;
    cpuload_acc_t a = acc;
    cpuload_close(&s, &w, &a, cyc, ms, HZ);
    return 1;
}

static void audio(uint32_t d) { cpuload_add(&acc.audio_cyc, &acc.audio_n, &acc.audio_max, d); }
static void pendsv(uint32_t d) { cpuload_add(&acc.pendsv_cyc, &acc.pendsv_n, &acc.pendsv_max, d); }

int main(void)
{
    /* shares */
    CHECK(cpuload_share(0u, HZ) == 0u);
    CHECK(cpuload_share(HZ / 4u, HZ) == 2500u);
    CHECK(cpuload_share(HZ, HZ) == CPULOAD_FULL);
    CHECK(cpuload_share(HZ + 5u, HZ) == CPULOAD_FULL);     /* capped */
    CHECK(cpuload_share(5u, 0u) == 0u);                    /* no window */
    CHECK(cpuload_share(0xFFFFFFFFu, 0xFFFFFFFFu) == CPULOAD_FULL);   /* no 32-bit overflow */

    /* PendSV less the audio nested in it, across the counter's wrap */
    CHECK(cpuload_less_nested(100u, 1100u, 0u, 300u) == 700u);
    CHECK(cpuload_less_nested(0xFFFFFF00u, 0x00000300u, 0xFFFFFFF0u, 0x00000010u) == 0x400u - 0x20u);
    CHECK(cpuload_less_nested(0u, 100u, 0u, 200u) == 0u);  /* never below 0 */

    /* the handler totals: count, sum and longest; the sum wraps freely */
    cpuload_acc_t t = {0};
    t.audio_cyc = 0xFFFFFFF0u;
    cpuload_add(&t.audio_cyc, &t.audio_n, &t.audio_max, 0x20u);
    cpuload_add(&t.audio_cyc, &t.audio_n, &t.audio_max, 0x10u);
    CHECK(t.audio_cyc == 0x20u && t.audio_n == 2u && t.audio_max == 0x20u);

    /* the first pass starts the first window: magic on, no figures yet */
    uint32_t c = 0xF0000000u, ms = 1000u;                  /* the counter wraps 0.67 s in */
    CHECK(pass(c, ms) == 1);
    CHECK(s.magic == CPULOAD_MAGIC && s.hz == HZ && s.windows == 0u && s.passes == 0u);

    /* one second: 500 audio blocks of 40000 cycles (5 %), 500 PendSV of 8000 (1 %),
     * 10000 main-loop passes, the counter wrapping in the middle */
    uint32_t closed = 0;
    for (unsigned i = 1; i <= 10000u; i++)
    {
        if (i % 20u == 0u) { audio(40000u); pendsv(8000u); }
        if (i == 5000u) { audio(0u); }                     /* an empty call: counted, no cycles */
        closed += pass(c + i * (HZ / 10000u), ms + i / 10u);
    }
    CHECK(closed == 1u && s.windows == 1u);
    CHECK(s.win_cyc == HZ);
    CHECK(s.audio_n == 501u && s.pendsv_n == 500u);        /* every 20th of 10000 passes, and the empty one */
    CHECK(s.audio_cyc == 500u * 40000u && s.pendsv_cyc == 500u * 8000u);
    CHECK(s.audio_share == 500u && s.pendsv_share == 100u && s.free_share == 9400u);   /* 5 %, 1 %, 94 % */
    CHECK(s.passes == 10000u);
    CHECK(s.pass_max == HZ / 10000u);
    CHECK(s.audio_peak == 500u && s.pendsv_peak == 100u && s.both_peak == 600u);
    CHECK(s.audio_max == 40000u && s.pendsv_max == 8000u);

    /* a busier second: the shares follow, the peaks rise; one long pass is kept */
    c += HZ; ms += 1000u;
    for (unsigned i = 0; i < 3000u; i++) { audio(80000u); pendsv(1000u); }
    CHECK(pass(c + HZ / 2u, ms + 500u) == 0);              /* a 0.5 s pass: no close yet */
    CHECK(s.pass_max == HZ / 2u);
    CHECK(pass(c + HZ, ms + 1000u) == 1);
    CHECK(s.windows == 2u && s.passes == 2u);
    CHECK(s.audio_share == 6000u && s.pendsv_share == 75u && s.free_share == 3925u);
    CHECK(s.audio_peak == 6000u && s.both_peak == 6075u && s.audio_max == 80000u);

    /* a quieter second: the last window drops, the peaks since boot stay */
    c += HZ; ms += 1000u;
    audio(40000u);                                         /* 0.01 % */
    CHECK(pass(c + HZ, ms + 1000u) == 1);
    CHECK(s.audio_share == 1u && s.pendsv_share == 0u && s.free_share == 9999u);
    CHECK(s.audio_peak == 6000u && s.both_peak == 6075u && s.windows == 3u);

    /* a pass longer than the counter can time (8 s by the tick): no window figure, the pass
     * marked over, the next window counted from there */
    c += HZ; ms += 1000u;
    const uint32_t before = s.windows;
    CHECK(pass(c + 7u, ms + 9000u) == 1);
    CHECK(s.dropped == 1u && s.windows == before && s.pass_max == CPULOAD_OVER);
    CHECK(s.audio_share == 1u);                            /* the last good window still shown */
    ms += 9000u; c += 7u;
    CHECK(pass(c + HZ, ms + 1000u) == 1 && s.windows == before + 1u && s.win_cyc == HZ);

    /* a pass started late in a window: the window closes on the first pass past 1 s */
    c += HZ; ms += 1000u;
    CHECK(pass(c + HZ - 1u, ms + 999u) == 0);
    CHECK(pass(c + HZ + 12345u, ms + 1000u) == 1 && s.win_cyc == HZ + 12345u);

    printf("test_cpuload: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
