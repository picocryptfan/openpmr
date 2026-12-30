/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_hop_glue: Pmr171Hop_FrameRx, cut out of the fork's pmr171_hop_glue.c by the Makefile, with the real
 * hopsync and crypt: a sync burst's tag is checked with interrupts on, and the clock the retune interrupt reads
 * changes only while they are off. The HMAC is watched on its way through (spy_hmac). */
#include <stdio.h>
#include <string.h>
#include "crypt.h"
#include "hopsync.h"
#include "hoprun.h"

static hs_clock_t clk, seen;                  /* the live clock; as it was when interrupts were last on */
static int masked, hmacs, hmacs_masked, torn, offs;
static void look(void) { if (memcmp(&clk, &seen, sizeof clk)) torn++; }

static void spy_hmac(uint8_t mac[64], const uint8_t *key, size_t klen, const uint8_t *msg, size_t len)
{
    hmacs++;
    if (masked) hmacs_masked++;
    else look();                              /* an interrupt here still reads the old clock, whole */
    crypt_hmac_sha512(mac, key, klen, msg, len);
}
#define crypt_hmac_sha512 spy_hmac
#include "../hop/hopsync.c"
#undef crypt_hmac_sha512

static void __disable_irq(void) { look(); masked = 1; offs++; }
static void __enable_irq(void) { seen = clk; masked = 0; }

static hoprun_t run;
static uint8_t rkey[32];
static uint16_t rdv, kid = 0x1234;
static volatile uint8_t running;
static uint8_t have_key = 1;
static uint64_t tick;
static uint64_t Pmr171Crypt_TickUs(void) { return tick; }
/* Pmr171Hop_Changed (stock-chan-gps, M11), over made-up channels, key slot and board */
#include "keyslot.h"
#include "txp_pmr171.h"
enum { TRX_MODE_RX, TRX_MODE_TX };
#define PMR171_HOP_IRQn 0
static struct { uint8_t txrx_mode, dmod_mode; } ts;
static struct { uint32_t tune_new; } df = { 145500000u };
static uint8_t pmr171_hop_on, pmr171_hop_set, pmr171_hop_rate = 10, pmr171_hop_pattern, pmr171_hop_time, pend_rx;
static uint32_t pmr171_hop_start, pmr171_hop_end;
static uint16_t pmr171_hop_step = 25, pmr171_hop_mem_first = 1, pmr171_hop_mem_last = 3, pmr171_hop_hold = 30;
static uint8_t pmr171_crypt_slot = 1;
static hop_set_t set;
static hop_t hop;
static int32_t lo_off;
static const char *note;
static char note_buf[HOP_NOTE];
static int key_there;
static txp_settings_t tx_set;
static uint32_t chan_rx[4] = { 145500000u, 145000000u, 145700000u, 0u };
typedef struct { uint32_t rx_hz; } rec_t;
static rec_t one_rec;
static bool chanui_in_use(uint16_t i) { return i < 4u && chan_rx[i] != 0u; }
static const rec_t *chan_get(uint16_t i) { one_rec.rx_hz = chan_rx[i]; return &one_rec; }
/* the receive path's calls, in order: F the band filters, P the receive LO, A expander 4 and the receive chip, C expander 7's code */
static volatile uint8_t retuned, pmr171_hop_mute;
static struct { char what; uint32_t hz; } path[16];
static unsigned n_path;
static void path_add(char what, uint32_t hz) { if (n_path < 16u) { path[n_path].what = what; path[n_path].hz = hz; } n_path++; }
static bool path_is(unsigned i, char what, uint32_t hz) { return i < n_path && path[i].what == what && path[i].hz == hz; }
static void after_lo(uint32_t hz) { path_add('A', hz); }
static void (*pmr171_rx_after_lo)(uint32_t hz) = after_lo;
static void RadioManagement_SetHWFiltersForTune(uint32_t hz) { path_add('F', hz); }
static void Pmr171TxCarrier_RxCode(uint32_t hz) { path_add('C', hz); }
static void Pmr171Pll_Tune(uint32_t hz) { path_add('P', hz); }
static uint32_t RadioManagement_Pmr171SignalHz(uint32_t hz, uint8_t m) { (void)m; return hz + 40u; }   /* RIT */
static void wipe(void *p, size_t n) { memset(p, 0, n); }
static hs_clock_t *Pmr171Crypt_Clock(void) { return &clk; }
static int Pmr171RfPath_GetVariant(rfp_variant_t *v) { *v = (rfp_variant_t){ 1u, TXPR_PMR171, 0u }; return 1; }
static void Pmr171TxPolicy_GetSettings(txp_settings_t *s) { *s = tx_set; }
static txp_mode_t Pmr171TxPolicy_Mode(uint8_t m) { (void)m; return TXP_MODE_FM; }
static const struct keyslot_io *Pmr171Crypt_Io(void) { return NULL; }
#define keyslot_load glue_key
static int glue_key(const struct keyslot_io *io, uint8_t slot, uint8_t m[32], struct keyslot_info *ki)
{ (void)io; (void)slot; if (!key_there) return KEYSLOT_BAD; memset(m, 7, 32); memset(ki, 0, sizeof *ki); ki->id = 0x1234; return KEYSLOT_OK; }
static uint32_t RadioManagement_Dial2TuneFrequency(uint32_t hz, int m) { (void)m; return hz + 12000u; }
static void HAL_NVIC_SetPriority(int n, int a, int b) { (void)n; (void)a; (void)b; }
static void HAL_NVIC_EnableIRQ(int n) { (void)n; }
#include HOPFNS

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

#define T0 5000000000ull
static uint8_t fr[HS_FRAME_MAX];
static size_t fn;

static void start(uint64_t slot)
{
    static const uint8_t master[32] = { 7, 1, 2, 3 };
    memset(&clk, 0, sizeof clk);
    hs_init(&clk, HOP_TIME_AUTO, HOP_DEF_RATE, HOP_DEF_HOLD_S);
    seen = clk;
    CHECK(hs_rendezvous(master, 50, rkey, &rdv) == 0);
    run.clk = &clk; run.ch = rdv; running = 1; tick = T0;
    fn = hs_burst_build(rkey, kid, slot, HOP_DEF_RATE, HS_SRC_GPS, "VE1ABC", fr, sizeof fr);
    CHECK(fn > 20u);
    masked = hmacs = hmacs_masked = torn = offs = 0;
}

/* hopping through the stored channels: in order with no key, keyed with one, or refused with why */
static void t_changed(void)
{
    tx_set.model = TXPR_PMR171; tx_set.a = 1; tx_set.tx_range = TXP_RANGE_REGIONAL; tx_set.region = TXP_REGION_NONE;   /* nothing may transmit: it only receives */
    hs_init(&clk, HOP_TIME_AUTO, HOP_DEF_RATE, HOP_DEF_HOLD_S);
    seen = clk; masked = 0;
    pmr171_hop_set = HOP_SET_MEMORIES; pmr171_hop_pattern = HOP_PAT_STOCK;
    pmr171_hop_on = 1; Pmr171Hop_Changed();
    CHECK(running && pmr171_hop_on && !note && set.n == 3 && set.hz[1] == 145000000u && rdv == 0 && kid == 0 && !have_key);
    CHECK(hop_index(&hop, 30) == 0 && hop_index(&hop, 31) == 1 && hop_index(&hop, 32) == 2 && lo_off == 12000);
    /* no key: a burst is never taken, whatever tag it has */
    static const uint8_t zero[32];
    run.clk = &clk; run.ch = rdv; tick = T0; fn = hs_burst_build(zero, 0, 4000000u, HOP_DEF_RATE, HS_SRC_GPS, "VE1ABC", fr, sizeof fr);
    hmacs = 0; const hs_clock_t was = clk;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn); CHECK(hmacs == 0 && !memcmp(&was, &clk, sizeof clk));
    pmr171_hop_pattern = HOP_PAT_KEYED; Pmr171Hop_Changed();
    CHECK(!running && !pmr171_hop_on && note && !strcmp(note, "No hop key"));
    key_there = 1; pmr171_hop_on = 1; Pmr171Hop_Changed();
    CHECK(running && have_key && kid == 0x1234 && !note);
    pmr171_hop_mem_last = 4; Pmr171Hop_Changed();
    CHECK(!running && !pmr171_hop_on && note && !strcmp(note, "channel 4 is empty"));
    chan_rx[3] = 7100000u; pmr171_hop_on = 1; Pmr171Hop_Changed();
    CHECK(!running && note && !strcmp(note, "channel 4 needs other filters"));
    pmr171_hop_mem_last = 3; pmr171_hop_on = 1; ts.txrx_mode = TRX_MODE_TX; Pmr171Hop_Changed();
    CHECK(!running && pmr171_hop_on && pend_rx);                    /* in transmit it waits */
    ts.txrx_mode = TRX_MODE_RX; pmr171_hop_on = 0; Pmr171Hop_Changed();
    CHECK(!running && !note);
    running = 0; have_key = 1; kid = 0x1234;
}

/* the dial on 40 m, the channels on 2 m: the receive path goes to the channels' band when Hop starts, once, and back to
 * the dial's when it ends, whether a hop was heard or not */
static void t_path(void)
{
    df.tune_new = 7100000u; key_there = 0; note = NULL;
    pmr171_hop_set = HOP_SET_MEMORIES; pmr171_hop_pattern = HOP_PAT_STOCK; pmr171_hop_mem_first = 1; pmr171_hop_mem_last = 3;
    pmr171_hop_on = 1; n_path = 0; Pmr171Hop_Changed();
    CHECK(running && !note && n_path == 3 && path_is(0, 'F', 145500000u) && path_is(1, 'A', 145500000u) && path_is(2, 'C', 145500000u));
    pmr171_hop_on = 0; n_path = 0; Pmr171Hop_Changed();
    CHECK(!running && n_path == 4 && path_is(0, 'P', 7112000u) && path_is(1, 'F', 7100040u) && path_is(2, 'A', 7100040u) && path_is(3, 'C', 7100000u));
    n_path = 0; Pmr171Hop_Changed(); CHECK(n_path == 0);           /* off already: nothing moves */
    /* a range with its own start, the same */
    pmr171_hop_set = HOP_SET_RANGE; pmr171_hop_start = 446000000u; pmr171_hop_end = 446100000u;
    pmr171_hop_on = 1; Pmr171Hop_Changed();
    CHECK(running && n_path == 3 && path_is(0, 'F', 446000000u) && path_is(1, 'A', 446000000u));
    /* refused, or asked for in transmit: the path stays the dial's */
    pmr171_hop_on = 0; Pmr171Hop_Changed();
    pmr171_hop_set = HOP_SET_MEMORIES; pmr171_hop_mem_last = 5; pmr171_hop_on = 1; n_path = 0; Pmr171Hop_Changed();
    CHECK(!running && note && n_path == 0);
    pmr171_hop_mem_last = 3; pmr171_hop_on = 1; ts.txrx_mode = TRX_MODE_TX; Pmr171Hop_Changed();
    CHECK(!running && n_path == 0);
    ts.txrx_mode = TRX_MODE_RX; pmr171_hop_on = 0; Pmr171Hop_Changed();
    running = 0; have_key = 1; kid = 0x1234;
}

int main(void)
{
    t_changed();
    t_path();
    /* a good burst: taken as hs_burst_rx takes it */
    start(4000000u);
    hs_clock_t want = clk;
    CHECK(hs_burst_rx(&want, rkey, kid, fr, fn, T0) == 1 && want.have_ref);
    hmacs = hmacs_masked = torn = 0;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    CHECK(hmacs == 1 && hmacs_masked == 0);   /* the tag: interrupts on */
    look();
    CHECK(torn == 0 && !masked && offs == 1); /* the clock: only while off, and on again after */
    CHECK(clk.have_ref && clk.ref_off == want.ref_off && clk.ref_tick == want.ref_tick && clk.burst_slot == want.burst_slot
          && clk.burst_until == want.burst_until && clk.off[HS_SRC_BURST] == want.off[HS_SRC_BURST] && clk.burst_bad == 0u);

    /* the same one again: old, nothing moves */
    want = clk;
    tick += 1000000u;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    look();
    CHECK(hmacs == 2 && hmacs_masked == 0 && torn == 0 && !masked && clk.ref_tick == want.ref_tick && clk.set_tick == want.set_tick);

    /* a wrong tag under the net's key id: counted, nothing else, interrupts on for its HMAC */
    start(4000000u);
    fr[fn - 1u] ^= 1u;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    look();
    CHECK(hmacs == 1 && hmacs_masked == 0 && torn == 0 && !masked);
    CHECK(clk.burst_bad == 1u && !clk.have_ref && !clk.have[HS_SRC_BURST]);

    /* not hopping, or on another channel: not looked at */
    start(4000000u);
    running = 0;
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    running = 1; run.ch = (uint16_t)(rdv + 1u);
    Pmr171Hop_FrameRx(fr, (uint16_t)fn);
    CHECK(hmacs == 0 && offs == 0 && !clk.have_ref);

    printf("test_hop_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
