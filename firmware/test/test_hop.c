/* test_hop: design tests 6 (pattern) and 7 (cells and TX), on a fixed 32-byte master
 * so nothing waits on PBKDF2. */
#include <stdio.h>
#include <string.h>
#include "hop.h"
#include "txp_pmr171.h"
#include "crypt.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* chi-square, 99 degrees of freedom, p = 0.001 (upper tail): 148.23 */
#define CHI2_99_P001 148.23

static const rfp_variant_t V171 = { 1u, TXPR_PMR171, 0u };   /* variant A 1, the PMR-171's model id */
static uint8_t master_a[32], master_b[32];
static hop_set_t set_2m, set_x;
static hop_t ha, hb;

static hop_err_t range(hop_set_t *s, uint32_t lo, uint32_t hi, uint16_t step_khz, const txp_settings_t *txs,
                       txp_mode_t mode, uint32_t *bad)
{
    hop_settings_t hs;
    hop_settings_default(&hs, lo);
    hs.end_hz = hi; hs.step_khz = step_khz;
    return hop_set_build(s, &hs, NULL, &V171, txs, mode, bad);
}

static void t_settings(void)
{
    hop_settings_t s;
    hop_settings_default(&s, 145000000u);
    CHECK(hop_settings_validate(&s) == HOP_OK && !s.on && s.rate == 10 && s.hold_s == 30 && s.step_khz == 25
          && s.end_hz == 145475000u && s.mem_first == 1 && s.mem_last == 10 && s.pattern == HOP_PAT_KEYED
          && s.time == HOP_TIME_AUTO, "defaults");
    s.rate = 3;  CHECK(hop_settings_validate(&s) == HOP_ERR_RATE, "rate 3");
    s.rate = 50; CHECK(hop_settings_validate(&s) == HOP_OK, "rate 50");
    s.rate = 100; CHECK(hop_settings_validate(&s) == HOP_ERR_RATE, "rate 100");
    s.rate = 10; s.hold_s = 4; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "hold 4");
    s.hold_s = 301; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "hold 301");
    s.hold_s = 30; s.step_khz = 0; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "step 0");
    s.step_khz = 1001; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "step 1001");
    s.step_khz = 1; s.end_hz = s.start_hz + 999000u; CHECK(hop_settings_validate(&s) == HOP_OK, "1000 channels");
    s.end_hz += 1000u; CHECK(hop_settings_validate(&s) == HOP_ERR_TOO_MANY, "1001 channels");
    s.end_hz = s.start_hz; CHECK(hop_settings_validate(&s) == HOP_ERR_EMPTY, "one channel");
    s.set = HOP_SET_MEMORIES; s.mem_first = 1; s.mem_last = 1000; CHECK(hop_settings_validate(&s) == HOP_OK, "memories 1-1000");
    s.mem_last = 1001; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "memory 1001");
    s.mem_first = 0; s.mem_last = 10; CHECK(hop_settings_validate(&s) == HOP_ERR_ARG, "memory 0");
    CHECK(hop_slot(HOP_EPOCH_MS - 1u, 10) == 0 && hop_slot(HOP_EPOCH_MS + 999u, 10) == 9
          && hop_slot(HOP_EPOCH_MS + 1000u, 10) == 10 && hop_slot(HOP_EPOCH_MS + 86400000ull, 50) == 4320000u
          && hop_dwell_ms(40) == 25 && hop_dwell_ms(3) == 0, "slots and dwells");
    CHECK(!strcmp(hop_err_text(HOP_ERR_FILTER_EDGE), "Crosses a filter edge"), "edge text");
}

static void t_pattern(void)   /* test 6 */
{
    static uint8_t seen[HOP_MAX_CH];
    static uint32_t first[HOP_MAX_CH], mid[HOP_MAX_CH];
    const uint32_t N = set_2m.n, slots = 1000000u;
    unsigned disagree = 0, once_bad = 0, differ = 0;
    CHECK(hop_begin(&ha, &set_2m, HOP_PAT_KEYED, master_a) == HOP_OK, "begin a");
    CHECK(hop_begin(&hb, &set_2m, HOP_PAT_KEYED, master_a) == HOP_OK, "begin a again");
    for (uint32_t s = 0; s < slots; s++) {
        const uint16_t i = hop_index(&ha, s);
        if (hop_index(&hb, s) != i) disagree++;
        if (s % N == 0) memset(seen, 0, sizeof seen);
        if (seen[i]++) once_bad++;
        if (s % N == 0) first[i]++;
        if (s % N == N / 2) mid[i]++;
    }
    CHECK(disagree == 0, "one key, %u of a million slots disagree", disagree);
    CHECK(once_bad == 0, "each channel once per cycle: %u repeats", once_bad);
    hop_end(&hb);
    CHECK(hop_begin(&hb, &set_2m, HOP_PAT_KEYED, master_b) == HOP_OK, "begin b");
    for (uint32_t s = 0; s < 100000u; s++) if (hop_index(&ha, s) != hop_index(&hb, s)) differ++;
    CHECK(differ > 95000u, "another key: %u of 100000 slots differ", differ);
    /* far slots work out of order: cycle 2^40 and back */
    const uint64_t far = (1ull << 40) * N + 7u;
    const uint16_t fa = hop_index(&ha, far);
    (void)hop_index(&ha, 3);
    CHECK(hop_index(&ha, far) == fa, "a far cycle again gives the same order");
    double c1 = 0, c2 = 0;
    const double e = (double)(slots / N) / N;
    for (uint32_t i = 0; i < N; i++) {
        c1 += (first[i] - e) * (first[i] - e) / e;
        c2 += (mid[i] - e) * (mid[i] - e) / e;
    }
    printf("chi-square, %u channels, %u cycles: position 0 %.1f, position %u %.1f (threshold %.2f)\n",
           (unsigned)N, (unsigned)(slots / N), c1, (unsigned)(N / 2), c2, CHI2_99_P001);
    CHECK(N == 100 && c1 < CHI2_99_P001 && c2 < CHI2_99_P001, "chi-square %.1f %.1f", c1, c2);
    hop_end(&hb);
    uint8_t zero[32] = { 0 };
    CHECK(!memcmp(hb.key, zero, 32) && hb.set == NULL, "hop_end wipes the key");
    CHECK(hop_begin(&hb, &set_2m, HOP_PAT_STOCK, NULL) == HOP_OK, "stock order needs no key");
    unsigned stock_bad = 0;
    for (uint32_t s = 0; s < 1000u; s++) if (hop_index(&hb, s) != s % N) stock_bad++;
    CHECK(stock_bad == 0, "stock order: memories in order");
    hop_end(&hb);
    CHECK(hop_begin(&hb, &set_2m, HOP_PAT_KEYED, NULL) == HOP_ERR_ARG, "keyed without a master");
}

static void t_cells(void)   /* test 7, first part */
{
    uint32_t bad = 0;
    txp_settings_t txs;
    txp_pmr171_default(&txs);
    CHECK(range(&set_x, 29800000u, 30200000u, 25, NULL, TXP_MODE_USB, &bad) == HOP_ERR_FILTER_EDGE && set_x.n == 0,
          "29.8-30.2 MHz refused at %u", (unsigned)bad);
    {   /* a board with no TX bound only receives: no channel is held to another board's bound */
        txp_settings_t no = txs;
        const uint32_t lo = 8000000u, hi = 8100000u;   /* outside the PMR-171's */
        CHECK(range(&set_x, lo, hi, 25, &txs, TXP_MODE_USB, &bad) == HOP_ERR_TX_RANGE && bad == lo, "8 MHz refused on a PMR-171");
        no.a = 1;
        CHECK(range(&set_x, lo, hi, 25, &no, TXP_MODE_USB, &bad) == HOP_OK && set_x.n == 5, "8 MHz hops in receive on a board with no bound");
        rfp_variant_t v0;
        hop_txp_ctx_t c = { &no, NULL, TXP_MODE_USB };
        CHECK(rfp_variant_for(2, 6, 6, &v0) == RFP_OK, "a variant");
        c.v = &v0;
        CHECK(hop_txp_check(&c, 14200000u) == TXP_REFUSED_BOARD_UNKNOWN, "no hop is sent on it");
        c.txs = &txs;
        CHECK(hop_txp_check(&c, 14200000u) == TXP_OK, "14.2 MHz is sent on a PMR-171");
    }
    CHECK(range(&set_x, 63000000u, 65000000u, 25, NULL, TXP_MODE_FM, &bad) == HOP_ERR_FILTER_EDGE,
          "63-65 MHz refused at %u", (unsigned)bad);
    /* fix-15-fm28: the PMR-171's FM path edge is 30 MHz (txswitch's fm_hi_hz), where its filter edge is too: 27-29 MHz
     * FM is one path now; the cells still carry the edge */
    CHECK(range(&set_x, 27000000u, 29000000u, 100, NULL, TXP_MODE_FM, &bad) == HOP_OK,
          "PMR-171 27-29 MHz FM, one path: not kept (bad %u)", (unsigned)bad);
    {   /* fix-318 (review-318 item 2): same_cell's above_fm term (hop.c), at a model that keeps 28 MHz (B 7) */
        static const rfp_variant_t V7 = { 1u, 7u, 0u };
        hop_settings_t h7;
        hop_settings_default(&h7, 27000000u);
        h7.end_hz = 29000000u; h7.step_khz = 100;
        CHECK(hop_set_build(&set_x, &h7, NULL, &V7, NULL, TXP_MODE_FM, &bad) == HOP_ERR_FILTER_EDGE && set_x.n == 0
              && bad >= 28000000u, "model 7, 27-29 MHz FM across its 28 MHz FM edge: not refused (bad %u)", (unsigned)bad);
        CHECK(hop_set_build(&set_x, &h7, NULL, &V7, NULL, TXP_MODE_USB, &bad) == HOP_OK,
              "model 7, 27-29 MHz USB: refused (bad %u)", (unsigned)bad);
    }
    {
        hop_cell_t c28, c30;
        CHECK(hop_cell_of(28500000u, &V171, &c28) == HOP_OK && hop_cell_of(30500000u, &V171, &c30) == HOP_OK
              && !c28.above_fm && c30.above_fm, "PMR-171 FM edge not at 30 MHz (%u, %u)", c28.above_fm, c30.above_fm);
    }
    CHECK(range(&set_x, 14000000u, 14300000u, 5, &txs, TXP_MODE_USB, &bad) == HOP_OK && set_x.n == 61, "20 m, 61 channels");
    hop_settings_t hs;
    hop_settings_default(&hs, 0);
    hs.set = HOP_SET_MEMORIES; hs.mem_first = 5; hs.mem_last = 7;
    const uint32_t mem_ok[3] = { 145500000u, 146000000u, 144800000u }, mem_x[3] = { 145500000u, 435000000u, 144800000u },
                   mem_empty[3] = { 145500000u, 0u, 144800000u };
    CHECK(hop_set_build(&set_x, &hs, mem_ok, &V171, &txs, TXP_MODE_FM, &bad) == HOP_OK && set_x.n == 3
          && set_x.hz[2] == 144800000u, "memories 5-7");
    CHECK(hop_set_build(&set_x, &hs, mem_x, &V171, &txs, TXP_MODE_FM, &bad) == HOP_ERR_FILTER_EDGE && bad == 435000000u,
          "memories across bands refused");
    CHECK(hop_set_build(&set_x, &hs, mem_empty, &V171, &txs, TXP_MODE_FM, &bad) == HOP_ERR_EMPTY, "empty memory");
    const rfp_variant_t unk = { 0u, 6u, 0u };
    CHECK(hop_set_build(&set_x, &hs, mem_ok, &unk, &txs, TXP_MODE_FM, &bad) == HOP_ERR_VARIANT, "unknown variant refused");
    /* the TX range at set time: Regional with no region refuses, TX lock doesn't */
    txp_settings_t reg = txs;
    reg.tx_range = TXP_RANGE_REGIONAL; reg.region = TXP_REGION_NONE;
    CHECK(hop_set_build(&set_x, &hs, mem_ok, &V171, &reg, TXP_MODE_FM, &bad) == HOP_ERR_TX_RANGE, "regional, no region");
    reg.tx_lock = 1; reg.tx_range = TXP_RANGE_FILTERS;
    CHECK(hop_set_build(&set_x, &hs, mem_ok, &V171, &reg, TXP_MODE_FM, &bad) == HOP_OK, "TX lock: the set still builds");
}

/* stock-chan-gps (M11): the stored channels, in order */
static uint32_t chans[1001];
static uint32_t chan_of(void *ctx, uint16_t n) { (void)ctx; return chans[n]; }
static void t_channels(void)
{
    hop_settings_t s;
    uint16_t bad = 99;
    char t[HOP_NOTE];
    hop_settings_default(&s, 0);
    s.set = HOP_SET_MEMORIES; s.pattern = HOP_PAT_STOCK;
    for (unsigned i = 1; i <= 1000; i++) chans[i] = 145000000u + (i * 7u % 1000u) * 1000u;   /* not in order of frequency */
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_OK && set_x.n == 10 && !bad, "channels 1-10");
    CHECK(hop_begin(&ha, &set_x, s.pattern, NULL) == HOP_OK, "in order: no key");
    int order = 1;
    for (uint64_t slot = 4000000u; slot < 4000030u; slot++) order &= hop_hz(&ha, slot) == chans[1u + slot % 10u];
    CHECK(order, "1 to 10, then 1 again: the first at each whole second with 10 channels at 10 a second");
    CHECK(hop_begin(&ha, &set_x, HOP_PAT_KEYED, NULL) == HOP_ERR_ARG, "keyed: never without a key");
    s.mem_last = 1000;
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_OK && set_x.n == 1000 && set_x.hz[999] == chans[1000], "all 1000");
    /* refused in words, with the channel's number */
    s.mem_first = 5; s.mem_last = 12;
    chans[7] = 0;
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_ERR_EMPTY && bad == 7, "empty: %u", bad);
    hop_note(t, HOP_ERR_EMPTY, bad); CHECK(!strcmp(t, "channel 7 is empty"), "%s", t);
    chans[7] = 145000000u; chans[9] = 435000000u;
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_ERR_FILTER_EDGE && bad == 9 && set_x.n == 0, "another band: %u", bad);
    hop_note(t, HOP_ERR_FILTER_EDGE, 1000); CHECK(!strcmp(t, "channel 1000 needs other filters"), "%s", t);
    s.mem_last = 5;
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_ERR_EMPTY && bad == 0, "one channel is no hop");
    hop_note(t, HOP_ERR_EMPTY, 0); CHECK(!strcmp(t, "Too few channels"), "%s", t);
    hop_note(t, HOP_ERR_KEY, 0); CHECK(!strcmp(t, "No hop key"), "%s", t);
    s.set = HOP_SET_RANGE;
    CHECK(hop_mem_build(&set_x, &s, chan_of, NULL, &V171, TXP_MODE_FM, &bad) == HOP_ERR_ARG, "a range is hop_set_build's");
}

static uint32_t stub_refuse_hz;
static unsigned stub_calls;
static txp_result_t stub(void *ctx, uint32_t hz)
{
    (void)ctx; stub_calls++;
    return hz == stub_refuse_hz ? TXP_REFUSED_REGION_BAND : TXP_OK;
}

static txpr_t prot;
static txpr_in_t pin;
static txpr_out_t pout;
static void ptick(float swr) { pin.clock++; pin.swr_new = 1; pin.swr = swr; txpr_tick(&prot, &pin, &pout); }

static void t_tx(void)   /* test 7, TX */
{
    const uint32_t N = set_2m.n;
    uint32_t hz;
    unsigned skips = 0, sends = 0, skip_slot = 0;
    CHECK(hop_begin(&ha, &set_2m, HOP_PAT_KEYED, master_a) == HOP_OK, "begin");
    CHECK(hop_tx_dwell(&ha, 0, stub, NULL, NULL, &hz) == HOP_TX_END, "no over: nothing sent");
    stub_refuse_hz = set_2m.hz[17];
    hop_over_start(&ha);
    for (uint32_t s = 5u * N; s < 6u * N; s++) {
        const hop_tx_t r = hop_tx_dwell(&ha, s, stub, NULL, NULL, &hz);
        if (r == HOP_TX_SKIP) { skips++; skip_slot = s; CHECK(hz == stub_refuse_hz, "the refused channel"); }
        else if (r == HOP_TX_SEND) sends++;
    }
    CHECK(skips == 1 && sends == N - 1 && ha.refused == 1 && ha.sent == N - 1 && hop_index(&ha, skip_slot) == 17,
          "one refused channel: %u skipped, %u sent", skips, sends);
    /* the real policy: Filters and Wide open send on 2 m FM, TX lock and Regional with no region don't */
    txp_settings_t txs;
    txp_pmr171_default(&txs);
    hop_txp_ctx_t c = { &txs, &V171, TXP_MODE_FM };
    CHECK(hop_tx_dwell(&ha, 1, hop_txp_check, &c, NULL, &hz) == HOP_TX_SEND, "filters: sent");
    txs.tx_range = TXP_RANGE_WIDE;
    CHECK(hop_tx_dwell(&ha, 2, hop_txp_check, &c, NULL, &hz) == HOP_TX_SEND, "wide open: sent");
    txs.tx_range = TXP_RANGE_REGIONAL; txs.region = TXP_REGION_NONE;
    CHECK(hop_tx_dwell(&ha, 3, hop_txp_check, &c, NULL, &hz) == HOP_TX_SKIP, "regional, no region: skipped");
    txs.region = TXP_REGION_ITU2;
    CHECK(hop_tx_dwell(&ha, 4, hop_txp_check, &c, NULL, &hz) == HOP_TX_SEND, "regional, ITU 2: sent");
    txs.tx_range = TXP_RANGE_FILTERS; txs.tx_lock = 1;
    CHECK(hop_tx_dwell(&ha, 5, hop_txp_check, &c, NULL, &hz) == HOP_TX_SKIP && ha.refused == 3, "TX lock: skipped");
    txs.tx_lock = 0;
    hop_txp_ctx_t none = { NULL, &V171, TXP_MODE_FM };
    CHECK(hop_tx_dwell(&ha, 6, hop_txp_check, &none, NULL, &hz) == HOP_TX_SKIP, "no settings: skipped");
    CHECK(hop_tx_dwell(&ha, 7, NULL, NULL, NULL, &hz) == HOP_TX_SKIP, "no check: skipped");
    /* an SWR trip from txprotect ends the over */
    txpr_init(&prot, TXPR_PMR171, TXPR_ANY_VARIANT);
    pin = (txpr_in_t){ .temp_known = 1, .temp_c = 30, .bat_known = 1, .bat_10mv = 1380, .freq_hz = 145000000u,
                       .swr_threshold = 3, .tot_s = 60, .temp_limit_c = 70, .dt_ms = 10, .keyed = 1, .key_req = 1 };
    unsigned n = 0;
    uint64_t s = 1000;
    hop_tx_t r = HOP_TX_SEND;
    for (int i = 0; i < 5; i++) { ptick(1.2f); r = hop_tx_dwell(&ha, s++, hop_txp_check, &c, &pout, &hz); }
    CHECK(r == HOP_TX_SEND && pout.tripped == TXPR_OK, "good SWR: sending");
    while (pout.tripped == TXPR_OK && n++ < 100u) {
        ptick(5.0f);
        r = hop_tx_dwell(&ha, s++, hop_txp_check, &c, &pout, &hz);
        if (pout.tripped == TXPR_OK) CHECK(r == HOP_TX_SEND, "before the trip: sending");
    }
    CHECK(pout.tripped == TXPR_VSWR_HIGH && r == HOP_TX_END && !ha.over, "SWR trip ends the over (%s)", txpr_text(pout.tripped));
    ptick(1.2f);
    CHECK(hop_tx_dwell(&ha, s++, hop_txp_check, &c, &pout, &hz) == HOP_TX_END, "after the trip: still ended");
    hop_end(&ha);
}

int main(void)
{
    for (unsigned i = 0; i < 32u; i++) { master_a[i] = (uint8_t)(i + 1u); master_b[i] = (uint8_t)(i + 1u); }
    master_b[31] ^= 1u;
    t_settings();
    t_channels();
    CHECK(range(&set_2m, 144000000u, 146475000u, 25, NULL, TXP_MODE_FM, NULL) == HOP_OK && set_2m.n == 100,
          "2 m, 100 channels: %u", set_2m.n);
    t_pattern();
    t_cells();
    t_tx();
    printf("test_hop: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
