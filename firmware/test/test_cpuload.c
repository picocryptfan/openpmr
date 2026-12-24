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

/* audio-late: late and missed blocks from the gap between block entries (cpuload_block) */
#define PER (HZ / 1500u)   /* 266666 (the glue rounds to 266667): 32 samples at 48 kHz */
static void blocks(void)
{
    cpuload_acc_t b = {0};
    uint32_t t = 1000u;

    /* not armed: nothing timed */
    cpuload_block(&b, t);
    cpuload_block(&b, t + 10u * PER);
    CHECK(b.blk_late == 0u && b.blk_missed == 0u && b.blk_gap_max == 0u && b.blk_seen == 0u);

    /* armed: 1.5 periods; the first block after it is skipped, however far from the last stamp */
    cpuload_block_arm(&b, PER);
    CHECK(b.blk_period == PER && b.blk_late_at == PER + PER / 2u);
    t += 50u * PER;
    cpuload_block(&b, t);
    CHECK(b.blk_seen == 1u && b.blk_late == 0u && b.blk_missed == 0u && b.blk_gap_max == 0u);

    /* steady blocks with a little jitter: none late */
    for (unsigned i = 0; i < 3000u; i++)
    {
        t += PER + (i & 1u ? 900u : -900u);
        cpuload_block(&b, t);
    }
    CHECK(b.blk_late == 0u && b.blk_missed == 0u && b.blk_gap_max == PER + 900u);

    /* 1.5 periods exactly is not late; one cycle more is, and implies one missed (rounds to 2) */
    t += PER + PER / 2u;
    cpuload_block(&b, t);
    CHECK(b.blk_late == 0u);
    t += PER + PER / 2u + 1u;
    cpuload_block(&b, t);
    CHECK(b.blk_late == 1u && b.blk_missed == 1u && b.blk_gap_max == PER + PER / 2u + 1u);

    /* a gap of N periods: N - 1 missed, for N = 2..6, with entry jitter either way */
    for (uint32_t n = 2u; n <= 6u; n++)
    {
        const uint32_t late0 = b.blk_late, miss0 = b.blk_missed;
        t += n * PER - 3000u;
        cpuload_block(&b, t);
        CHECK(b.blk_late == late0 + 1u && b.blk_missed == miss0 + (n - 1u));
        t += PER;
        cpuload_block(&b, t);
        CHECK(b.blk_late == late0 + 1u && b.blk_missed == miss0 + (n - 1u));
    }
    CHECK(b.blk_gap_max == 6u * PER - 3000u);
    /* rounding: 2.49 periods counts 1, 2.5 counts 2 */
    uint32_t m0 = b.blk_missed;
    t += 2u * PER + PER * 49u / 100u;
    cpuload_block(&b, t);
    CHECK(b.blk_missed == m0 + 1u);
    t += 2u * PER + (PER - PER / 2u);
    cpuload_block(&b, t);
    CHECK(b.blk_missed == m0 + 3u);

    /* both halves in one interrupt call: a flag every PER, the last block on time at 1*PER,
     * the flag at 2*PER held off until the next one at 3*PER is set too (to 3.3*PER); then
     * HAL_DMA_IRQHandler runs the handler twice back to back (one handler run, 40000 cycles,
     * apart), and the next flag comes at 4*PER. The pair counts once: late 1, missed
     * round(2.3) - 1 = 1. */
    const uint32_t late0 = b.blk_late;
    m0 = b.blk_missed;
    const uint32_t base = t;                     /* the block on time at 1*PER */
    cpuload_block(&b, base + 23u * PER / 10u);   /* gap 2.3 periods: late */
    cpuload_block(&b, base + 23u * PER / 10u + 40000u);   /* gap 40000 cycles: not late */
    cpuload_block(&b, base + 3u * PER);          /* the flag at 4*PER, gap under 0.7 periods: not late */
    cpuload_block(&b, base + 4u * PER);
    CHECK(b.blk_late == late0 + 1u && b.blk_missed == m0 + 1u);
    /* held off past a third flag (gap 3.2 periods): the same two calls, two missed */
    t = base + 4u * PER;
    cpuload_block(&b, t + 32u * PER / 10u);
    cpuload_block(&b, t + 32u * PER / 10u + 40000u);
    cpuload_block(&b, t + 4u * PER);
    CHECK(b.blk_late == late0 + 2u && b.blk_missed == m0 + 3u);
    t += 4u * PER;

    /* the counter's wrap: blocks either side of 2^32 are one period apart */
    const uint32_t late1 = b.blk_late, miss1 = b.blk_missed;
    t = 0xFFFFFFFFu - PER / 3u - PER;
    cpuload_block(&b, t);                        /* a gap from far back: late, its counts kept aside */
    const uint32_t late2 = b.blk_late, miss2 = b.blk_missed;
    CHECK(late2 == late1 + 1u && miss2 > miss1);
    for (unsigned i = 0; i < 4u; i++)
    {
        t += PER;                                /* wraps on the second */
        cpuload_block(&b, t);
    }
    CHECK(b.blk_late == late2 && b.blk_missed == miss2);
    t += 3u * PER;                               /* a 3-period gap after the wrap */
    cpuload_block(&b, t);
    CHECK(b.blk_late == late2 + 1u && b.blk_missed == miss2 + 2u);

    /* saturation: the counts stop at 2^32 - 1, a huge gap included */
    b.blk_late = 0xFFFFFFFFu;
    b.blk_missed = 0xFFFFFFF0u;
    t += 0xF0000000u;                            /* about 15000 periods */
    cpuload_block(&b, t);
    CHECK(b.blk_late == 0xFFFFFFFFu && b.blk_missed == 0xFFFFFFFFu && b.blk_gap_max == 0xF0000000u);
    t += 3u * PER;
    cpuload_block(&b, t);
    CHECK(b.blk_late == 0xFFFFFFFFu && b.blk_missed == 0xFFFFFFFFu);

    /* arming again skips the next block again */
    b.blk_late = b.blk_missed = 0u;
    cpuload_block_arm(&b, PER);
    cpuload_block(&b, t + 9u * PER);
    CHECK(b.blk_late == 0u && b.blk_missed == 0u);
    cpuload_block(&b, t + 10u * PER);
    CHECK(b.blk_late == 0u && b.blk_missed == 0u);

    /* the published block: words 19-22 from the totals, the first window included */
    cpuload_t s2 = {0};
    cpuload_win_t w2 = {0};
    b.blk_late = 7u; b.blk_missed = 9u; b.blk_gap_max = 3u * PER;
    cpuload_close(&s2, &w2, &b, 5u, 5u, HZ);
    CHECK(s2.blk_period == PER && s2.blk_late == 7u && s2.blk_missed == 9u && s2.blk_gap_max == 3u * PER);
    b.blk_late = 8u;
    cpuload_close(&s2, &w2, &b, 5u + HZ, 1005u, HZ);
    CHECK(s2.windows == 1u && s2.blk_late == 8u);
    CHECK(sizeof(cpuload_t) == 23u * 4u);
}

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

    blocks();

    printf("test_cpuload: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
