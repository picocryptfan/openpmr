/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's tx-carrier glue (pmr171_txcarrier_glue.c, included with its
 * hardware calls recorded; tx-carrier-2, the fixes of tx-review-4's findings 1, 2, 5, 6).
 */
#include <stdio.h>
#include <string.h>
#include "rfpath.h"
#include GLUE_SRC

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

stub_ts_t ts;
enum { EV_SI = 1, EV_BK, EV_EXP, EV_TUNE, EV_SW };
static struct { int ev; unsigned a, v; } evs[256];
static unsigned nev, delays;
static uint32_t busy_ms;        /* SPI2 busy this long: every unkey BK4819 write fails */
static int zero_if;
static int cal_ok = 1;
static int32_t cal;
int Pmr171EepromCal_BkCal(int32_t *c) { if (!cal_ok) return -1; *c = cal; return 0; }

static void ev(int e, unsigned a, unsigned v)
{
    if (nev < 256u) { evs[nev].ev = e; evs[nev].a = a; evs[nev].v = v; nev++; }
}
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { memset(v, 0, sizeof *v); v->a = 1; return 1; }
bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t g) { (void)g; return d == DEMOD_CW || zero_if; }
void HAL_Delay(uint32_t ms) { delays++; busy_ms = busy_ms > ms ? busy_ms - ms : 0; }
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len) { (void)val; ev(EV_SI, reg, (unsigned)len); return 0; }
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t v, int keyed)
{
    if (busy_ms != 0u) return 1;  /* the BK4819 glue drops a write while SPI2 isn't free */
    (void)keyed;
    ev(EV_BK, reg, v);
    return 0;
}
int Pmr171TxSwitch_HfKeyed(uint32_t hz) { return hz < 30000000u; }
int Pmr171TxSwitch_Other(const txsw_op_t *o) { ev(EV_EXP, o->a, o->v); return 0; }
unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops) { (void)ops; return 3u; }
unsigned Pmr171TxSwitch_Run(const txsw_op_t *ops, unsigned n, int stop) { (void)ops; ev(EV_SW, n, (unsigned)stop); return n; }
static void rx_tune(void) { ev(EV_TUNE, 0, 0); }

static int find(int e, unsigned a, unsigned v, unsigned from)
{
    for (unsigned i = from; i < nev; i++)
        if (evs[i].ev == e && (a == 0xFFFFu || evs[i].a == a) && (v == 0xFFFFFu || evs[i].v == v)) return (int)i;
    return -1;
}
static unsigned count(int e) { unsigned n = 0; for (unsigned i = 0; i < nev; i++) n += evs[i].ev == e; return n; }
static uint32_t bk_hz(void)     /* the last 0x38/0x39 pair in tens of Hz, as Hz */
{
    uint32_t lo = 0, hi = 0;
    for (unsigned i = 0; i < nev; i++)
    {
        if (evs[i].ev == EV_BK && evs[i].a == 0x38) lo = evs[i].v;
        if (evs[i].ev == EV_BK && evs[i].a == 0x39) hi = evs[i].v;
    }
    return (lo | hi << 16) * 10u;
}
static int plan_eq(const si5351_plan_t *a, const si5351_plan_t *b)
{
    if (a->n != b->n) return 0;
    for (unsigned i = 0; i < a->n; i++)
        if (a->w[i].reg != b->w[i].reg || a->w[i].len != b->w[i].len || memcmp(a->w[i].val, b->w[i].val, a->w[i].len) != 0) return 0;
    return 1;
}
static void unkey(void) { Pmr171TxCarrier_Unkey(0); Pmr171TxCarrier_Unkey(1); }

int main(void)
{
    static const int32_t tr[5] = { 0, 6000, -6000, 12000, -12000 };   /* UHSDR's GetTranslateFreq */
    /* finding 1: CLK2 = 4 x (TX IF + our translation); the RF at 14.2 MHz is the dial */
    for (int32_t m = 0; m <= 4; m++)
    {
        txc_in_t in;
        si5351_plan_t p;
        uint32_t out = 0;
        ts.dmod_mode = DEMOD_USB;
        ts.iq_freq_mode = m;
        nev = 0;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == tr[m], "iq mode %d: offset %ld", (int)m, (long)in.si_offset_hz);
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "iq mode %d: key", (int)m);
        CHECK(si5351_tx_plan(SI5351_CLK0_HZ, TXC_TX_IF_DEFAULT, tr[m], &p, &out) == 0
              && plan_eq(&p, &txc_seq.si) && count(EV_SI) == p.n,
              "iq mode %d: CLK2's writes not 4 x (IF + offset)", (int)m);
        const int64_t rf = (int64_t)bk_hz() - (int64_t)out / 4 + tr[m];
        CHECK(rf == 14200000, "iq mode %d: RF %lld, not the dial", (int)m, (long long)rf);
        unkey();
    }
    {
        txc_in_t in;
        ts.iq_freq_mode = 4;
        zero_if = 1;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == 0, "zero IF: no offset");
        zero_if = 0;
        ts.dmod_mode = DEMOD_CW;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == 0, "CW: no offset");
        ts.dmod_mode = DEMOD_LSB;
    }
    /* finding 5: a keyed move rewrites the Si5351 TX state and 0x38/0x39; none unkeyed or unmoved */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key 14.2");
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14200000u) == 0 && nev == 0, "no move: nothing written");
        CHECK(Pmr171TxCarrier_Move(14250000u) == 0, "move to 14.25");
        const int i38 = find(EV_BK, 0x38, 0xFFFFFu, 0);
        CHECK(count(EV_SI) == txc_seq.si.n && txc_seq.si.n > 0 && evs[0].ev == EV_SI && i38 > 0
              && find(EV_SI, 0xFFFFu, 0xFFFFFu, (unsigned)i38) < 0, "move: the Si5351 first, then 0x38/0x39");
        CHECK(bk_hz() == 14250000u - 12000u + 45000000u + 12000u, "move: BK4819 at %lu", (unsigned long)bk_hz());
        CHECK(count(EV_BK) == 2u && count(EV_EXP) == 0u, "move: only 0x38/0x39");
        CHECK(!Pmr171TxCarrier_MoveRefused(14260000u), "an SSB move may go on");
        ts.dmod_mode = DEMOD_CW;
        nev = 0;
        CHECK(Pmr171TxCarrier_MoveRefused(14260000u) && Pmr171TxCarrier_Move(14260000u) != 0 && nev == 0,
              "a move step 8 refuses writes nothing and unkeys");
        ts.dmod_mode = DEMOD_LSB;
        unkey();
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14300000u) == 0 && nev == 0 && !Pmr171TxCarrier_MoveRefused(14300000u), "unkeyed: no move");
    }
    /* finding 4: the BK4819 calibration c from id 546 at key-up; not loaded refuses */
    {
        txc_in_t in;
        cal = 1000;     /* made up: +100 ppm */
        CHECK(txc_fill(&in, 14200000u) && in.bk_cal == 1000, "c from the store: %ld", (long)in.bk_cal);
        CHECK(Pmr171TxCarrier_Refused(14200000u) == 0u, "c loaded: may key");
        cal_ok = 0;
        CHECK(!txc_fill(&in, 14200000u) && Pmr171TxCarrier_Refused(14200000u) != 0u, "c not loaded: refused");
        cal_ok = 1;
        cal = 0;
    }
    /* finding 6: step 8's failure path in the stock's unkey order */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        Pmr171TxCarrier_Abort(rx_tune);
        const int si = find(EV_SI, 0xFFFFu, 0xFFFFFu, 0), tn = find(EV_TUNE, 0, 0, 0);
        const int on = find(EV_BK, 0x30, 0xBFF1, 0), sw = find(EV_SW, 3, 0, 0);
        CHECK(si == 0 && tn > si && on > tn && sw > on && sw == (int)nev - 1,
              "abort order: Si5351 %d, tune %d, BK4819 receive-on %d, switch %d", si, tn, on, sw);
        nev = 0;
        Pmr171TxCarrier_Abort(rx_tune);   /* refused: nothing of step 8 was written */
        CHECK(nev == 2u && evs[0].ev == EV_TUNE && evs[1].ev == EV_SW, "abort unkeyed: the tune and the switch only");
    }
    /* finding 2: a busy SPI2 at unkey still writes the receive values; one that never frees latches */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        delays = 0;
        busy_ms = 20u;
        unkey();
        CHECK(find(EV_BK, 0x37, 0x1F0F, 0) >= 0 && find(EV_BK, 0x30, 0, 0) >= 0 && find(EV_BK, 0x30, 0xBFF1, 0) >= 0,
              "busy SPI2: the receive values written");
        CHECK(delays >= 20u && !Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 0u
              && Pmr171TxCarrier_Refused(14200000u) == 0u, "busy SPI2: waited, no fault");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        delays = 0;
        busy_ms = 1000000u;
        unkey();
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 3u, "never free: latched, %u counted", (unsigned)pmr171_txc_unkey_fails);
        CHECK(delays == 3u * (TXC_UNKEY_TRIES - 1u), "bounded: %u waits", delays);
        busy_ms = 0;
        CHECK(Pmr171TxCarrier_Refused(14200000u) != 0u && Pmr171TxCarrier_Refused(7100000u) != 0u
              && Pmr171TxCarrier_Faulted(), "every key-up refused until a restart");
    }
    printf("txc glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
