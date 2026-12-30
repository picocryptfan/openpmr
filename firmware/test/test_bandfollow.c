/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-tests for bandfollow (bandpath-fix): after each way into a frequency the band path is
 * applied for the LO's frequency, at start-up too; hop and transmit are left alone; a failed apply
 * is tried again; the key-up is refused when the band path is not the TX frequency's. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "bandfollow.h"
#include "rfpath.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* part 3: the key-up's apply, modelled: the band path, whether the apply works, how often it ran */
static uint32_t ku_path;
static int ku_ok;
static unsigned ku_calls;
static uint32_t ku_apply(uint32_t hz)
{
    ku_calls++;
    ku_path = 0u;                          /* the glue clears it before the pulse (finding 2) */
    ku_path = bpf_applied_hz(hz, ku_ok);
    return ku_path;
}

/* a whole file, or NULL when it isn't there (the fork, uhsdr/, is gitignored) */
static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    if (b) b[n] = 0;
    fclose(f);
    return b;
}

/* the fork calls each decision: a call taken out (or the LO put back in its place) fails here */
static void fork_calls(const char *path, const char *const *needles, unsigned n)
{
    char *t = slurp(path);
    if (t == NULL)
    {
        printf("test_bandfollow: %s not there, its calls not checked\n", path);
        return;
    }
    for (unsigned i = 0; i < n; i++)
    {
        if (strstr(t, needles[i]) == NULL)
        {
            printf("FAIL %s: no \"%s\"\n", path, needles[i]);
            fails++;
        }
    }
    free(t);
}

/* A model of the main-loop pass: the LO, the band path last applied, and an apply that may fail. */
typedef struct { int rx, hop; uint32_t lo, path; int tried; uint32_t last_try; int apply_ok; unsigned applies; } radio_t;

static void pass(radio_t *r, uint32_t now)
{
    if (bpf_follow_due(r->rx, r->hop, r->lo, r->path, r->tried, now, r->last_try))
    {
        r->applies++;
        r->tried = 1;
        r->last_try = now;
        if (r->apply_ok)
        {
            r->path = r->lo;
            r->tried = 0;
        }
    }
}

/* Every way in, as the state it can leave: the LO moved, the band path still where it was. */
static const struct { const char *way; uint32_t path_before, lo_after; } ways[] = {
    { "start-up (nothing applied yet, the loaded dial)", 0u,        3491000u },
    { "start-up, the 14 Dec reading (7.003 path, 3.503 dial)", 6991000u, 3491000u },
    { "knob",                       3491000u,  3492000u },
    { "keys and the band key",      3491000u,  6991000u },
    { "keypad entry",               6991000u, 14062000u },
    { "the band list",             14062000u, 21062000u },
    { "memory recall",             21062000u, 145488000u },
    { "scan",                     145488000u, 145500000u },
    { "VFO A/B and swap",           6991000u,  3491000u },
    { "split (RX side)",            3491000u,  6991000u },
    { "RIT",                        6991000u,  6992000u },
    { "the app STATE_SET",          6991000u,  3493000u },
    { "the app KEY",                3493000u,  6991000u },
    { "CAT 0x09 and VFO commands",  6991000u, 14062000u },
    { "a mode tile's tune (FT8)",  14062000u,  7062000u },
    { "hop's end",                 28000000u,  6991000u },
    { "satellite Doppler",        145800000u, 145803000u },
    { "the PLL retune at a gain change", 0u,   3491000u },
};

int main(void)
{
    for (unsigned i = 0; i < sizeof ways / sizeof ways[0]; i++)
    {
        radio_t r = { 1, 0, ways[i].lo_after, ways[i].path_before, 0, 0, 1, 0 };
        pass(&r, 1000u);
        if (r.path != r.lo || r.applies != 1u)
        {
            printf("FAIL way in: %s\n", ways[i].way);
            fails++;
        }
        pass(&r, 1001u);
        CHECK(r.applies == 1u); /* matched: no more writes */
    }

    /* the start-up order: the loaded dial's LO first, then the band path for it, before any key-up */
    radio_t s = { 1, 0, 0u, 0u, 0, 0, 1, 0 };
    pass(&s, 0u);
    CHECK(s.applies == 0u);           /* no LO set yet: nothing to follow */
    s.lo = 3491000u;                  /* the first frequency set, from the loaded dial */
    pass(&s, 5u);
    CHECK(s.path == 3491000u && !bpf_tx_mismatch(3491000u, s.path));

    /* hop holds the LO on its cells, and transmit's path is the key-up's: both left alone */
    CHECK(!bpf_follow_due(1, 1, 3491000u, 28000000u, 0, 0u, 0u));
    CHECK(!bpf_follow_due(0, 0, 3491000u, 6991000u, 0, 0u, 0u));

    /* a failed apply is tried again after BPF_RETRY_MS, not every pass */
    radio_t f = { 1, 0, 3491000u, 6991000u, 0, 0, 0, 0 };
    pass(&f, 100u);
    pass(&f, 100u + BPF_RETRY_MS - 1u);
    CHECK(f.applies == 1u);
    f.apply_ok = 1;
    pass(&f, 100u + BPF_RETRY_MS);
    CHECK(f.applies == 2u && f.path == 3491000u);
    CHECK(bpf_follow_due(1, 0, 3491000u, 6991000u, 1, 5u, 0xFFFFFF00u)); /* the clock wrapped: 261 ms since */

    /* the key-up: refused when the band path is not the TX frequency's, or none was applied */
    CHECK(bpf_tx_mismatch(3503000u, 6991000u));
    CHECK(bpf_tx_mismatch(3503000u, 0u));
    CHECK(!bpf_tx_mismatch(3503000u, 3503000u));

    /* part 2: the signal's frequency. RIT counts in receive only; the TX dial already holds XIT */
    CHECK(bpf_signal_hz(7074000u, 1, 0, 0) == 7074000u);
    CHECK(bpf_signal_hz(7074000u, 1, -400, 0) == 7073600u && bpf_signal_hz(7074000u, 1, 1000, 0) == 7075000u);
    CHECK(bpf_signal_hz(7074000u, 0, 1000, 0) == 7074000u);
    /* part 3: keyed, CW's shift modes key on the carrier (txc_cw_offset); in receive it doesn't count */
    CHECK(bpf_signal_hz(7074000u, 0, 0, 600) == 7074600u && bpf_signal_hz(7074000u, 0, 0, -750) == 7073250u);
    CHECK(bpf_signal_hz(7074000u, 1, 0, 600) == 7074000u);

    /* part 3: the receive path's dial: the new one once the LO moved (or none set yet), else the LO's */
    CHECK(bpf_rx_path_dial(7074000u, 3503000u, 1) == 7074000u);
    CHECK(bpf_rx_path_dial(7074000u, 3503000u, 0) == 3503000u);
    CHECK(bpf_rx_path_dial(7074000u, 0u, 0) == 7074000u);

    /* part 3, finding 2: a failed apply leaves none applied; f1 OK, f2 failed, back at f1 with no good
     * apply: the key-up at f1 applies again and, failing, is refused */
    CHECK(bpf_applied_hz(7074000u, 1) == 7074000u && bpf_applied_hz(7074000u, 0) == 0u);
    ku_ok = 1; (void)ku_apply(7074000u);
    ku_ok = 0; (void)ku_apply(3503000u);
    ku_calls = 0u;
    CHECK(bpf_keyup_refused(7074000u, ku_path, 0, ku_apply) && ku_calls == 1u);

    /* part 3, finding 1: split, XIT or CW's carrier off the receive signal, the LO guard having left the
     * path at the receive frequency: the key-up applies the TX one itself, then keys */
    ku_ok = 1; ku_path = 7074000u; ku_calls = 0u;
    CHECK(!bpf_keyup_refused(7079000u, ku_path, 0, ku_apply) && ku_calls == 1u && ku_path == 7079000u);
    ku_calls = 0u;                                          /* already right: no second write */
    CHECK(!bpf_keyup_refused(7079000u, ku_path, 0, ku_apply) && ku_calls == 0u);
    ku_path = 0u;                                           /* none since start-up: applied, then keyed */
    CHECK(!bpf_keyup_refused(7079000u, ku_path, 0, ku_apply) && ku_calls == 1u);
    ku_ok = 0; ku_path = 7074000u;                          /* the apply fails: refused */
    CHECK(bpf_keyup_refused(7079000u, ku_path, 0, ku_apply) && ku_path == 0u);

    /* part 4 (bandpath-review part 2): asked again while keyed (tune on during PTT), the path is checked
     * only, never applied, so no relay switches with drive on: another filter's frequency refuses */
    ku_ok = 1; ku_path = 7074000u; ku_calls = 0u;
    CHECK(bpf_keyup_refused(29000000u, ku_path, 1, ku_apply) && ku_calls == 0u && ku_path == 7074000u);
    CHECK(bpf_keyup_refused(7079000u, ku_path, 1, ku_apply) && ku_calls == 0u);
    CHECK(bpf_keyup_refused(7074000u, 0u, 1, ku_apply) && ku_calls == 0u);  /* none applied: refused */
    CHECK(!bpf_keyup_refused(7074000u, ku_path, 1, ku_apply) && ku_calls == 0u); /* the same: keyed on */

    /* part 3: a refused key-up leaves the dial as it was: XIT never left added, split's RX VFO */
    CHECK(bpf_refused_dial(7074000u, 0, 0, 500) == 7074000u);    /* from receive, XIT 500 */
    CHECK(bpf_refused_dial(7074000u, 0, 1, 0) == 7074000u);      /* split: the RX VFO's */
    CHECK(bpf_refused_dial(7074500u, 1, 0, 500) == 7074000u);    /* asked again while keyed: XIT off */
    CHECK(bpf_refused_dial(7074000u, 1, 1, 500) == 7074000u);    /* split while keyed: the RX VFO's */

    /* part 2: every filter edge of every model's table, found by scan, each side, RX and TX: the
     * choice by the signal is the dial's own; the LO (12 kHz below) would pick the other filter */
    unsigned edges = 0, lo_wrong = 0;
    for (uint8_t a = 1; a <= 3; a++)
        for (uint8_t b = 0; b <= 7; b++)
        {
            const rfp_variant_t v = { a, b, 0 };
            rfp_target_t p, q;
            uint32_t prev = 0;
            int prev_ok = rfp_target(100000u, &v, 0, &p) == RFP_OK;
            if (rfp_target(14000000u, &v, 0, &q) != RFP_OK)
                continue; /* not a variant the tables know */
            for (uint32_t hz = 101000u; hz <= 470000000u; hz += 1000u)
            {
                const int ok = rfp_target(hz, &v, 0, &q) == RFP_OK;
                const int differ = ok != prev_ok || (ok && (q.bpf_entry != p.bpf_entry || q.lpf != p.lpf));
                if (differ && ok && prev_ok)
                {
                    uint32_t lo = hz - 1000u, hi = hz; /* the edge: the first Hz of the new filter */
                    while (hi - lo > 1u)
                    {
                        const uint32_t mid = lo + (hi - lo) / 2u;
                        rfp_target_t m;
                        (void)rfp_target(mid, &v, 0, &m);
                        if (m.bpf_entry == p.bpf_entry && m.lpf == p.lpf) lo = mid; else hi = mid;
                    }
                    for (int rx = 0; rx <= 1; rx++)
                    {
                        rfp_target_t below, at, by_lo;
                        /* part 3: the dial 600 Hz off, RIT (receive) or CW's carrier (keyed) putting the
                         * signal at the edge; the other's 5 kHz must not count */
                        const int32_t d = 600, x = 5000;
                        CHECK(rfp_target(bpf_signal_hz(hi - 1u - (uint32_t)d, rx, rx ? d : x, rx ? x : d), &v, 0, &below) == RFP_OK
                              && below.bpf_entry == p.bpf_entry && below.lpf == p.lpf);
                        CHECK(rfp_target(bpf_signal_hz(hi - (uint32_t)d, rx, rx ? d : x, rx ? x : d), &v, 0, &at) == RFP_OK
                              && at.bpf_entry == q.bpf_entry && at.lpf == q.lpf);
                        /* a dial 5 kHz above the edge: its LO is 7 kHz below it */
                        if (rfp_target(hi + 5000u - 12000u, &v, 0, &by_lo) == RFP_OK && hi - prev > 12000u
                            && (by_lo.bpf_entry != at.bpf_entry || by_lo.lpf != at.lpf))
                            lo_wrong++;
                    }
                    edges++;
                    prev = hi;
                }
                p = q;
                prev_ok = ok;
            }
        }
    CHECK(edges > 0u && lo_wrong > 0u);
    printf("test_bandfollow: %u filter edges checked each side, RX and TX\n", edges);

    {
        static const char *const rm[] = {
            "pmr171_rfpath_would_switch(RadioManagement_Pmr171SignalHz(dial_freq, txrx_mode))",
            "RadioManagement_SetHWFiltersForFrequency(RadioManagement_Pmr171SignalHz(",
            "bpf_rx_path_dial(dial_freq, df.tune_old, ts.tune_freq == ts.tune_freq_req), txrx_mode)",
            "pmr171_rx_after_lo(RadioManagement_Pmr171SignalHz(dial_freq, TRX_MODE_RX))",
            "const uint32_t sig = RadioManagement_Pmr171SignalHz(df.tune_new, ts.txrx_mode);",
            "RadioManagement_SetHWFiltersForFrequency(sig);",
            "bpf_keyup_refused(RadioManagement_Pmr171SignalHz(df.tune_new, TRX_MODE_TX),",
            "Pmr171RfPath_AppliedHz(), keyed_before, RadioManagement_Pmr171ApplyPath)",
            "    RadioManagement_SetHWFiltersForFrequency(hz);\n    return Pmr171RfPath_AppliedHz();",
            "tune_new = df.tune_new = bpf_refused_dial(rx_dial, keyed_before, is_splitmode(), radioManagement_xit_on_air);",
            /* part 4: with its dead-keys comment, so only rm:1657 has it, not the line after step 8 */
            "// dead-keys: a refused key-up: the dial stays where it was (part 3: in split too)\n            tune_new = bpf_refused_dial(rx_dial, keyed_before, is_splitmode(), radioManagement_xit_on_air);",
            "rx_dial = vfo[vfo_rx].band[ts.band->band_mode].dial_value;",
            "return bpf_signal_hz(dial_freq, txrx_mode == TRX_MODE_RX, txrx_mode == TRX_MODE_RX ? (int32_t)ts.rit_value * 20 : 0,",
            "txrx_mode == TRX_MODE_TX && ts.dmod_mode == DEMOD_CW ? Pmr171TxCarrier_CwOffset(dial_freq) : 0);",
        };
        static const char *const glue[] = {
            "pmr171_rfpath_diag.applied_hz = 0;",
            "pmr171_rfpath_diag.applied_hz = bpf_applied_hz(hz, pmr171_rfpath_diag.last_apply == (int32_t)RFP_OK);",
        };
        static const char *const hop[] = {
            "path_to(RadioManagement_Pmr171SignalHz(df.tune_new, TRX_MODE_RX), df.tune_new);",
        };
        static const char *const txc[] = { "return txc_cw_offset(&in);" };
        fork_calls("../uhsdr/mchf-eclipse/drivers/ui/radio_management.c", rm, sizeof rm / sizeof rm[0]);
        fork_calls("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_rfpath_glue.c", glue, 2u);
        fork_calls("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_hop_glue.c", hop, 1u);
        fork_calls("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.c", txc, 1u);
    }
    printf("test_bandfollow: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
