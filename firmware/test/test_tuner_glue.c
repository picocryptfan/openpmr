/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of the fork's tuner glue (pmr171_tuner_glue.c), built with its relay writes
 * on (PMR171_TUNER_RELAYS) against stubs (test/tunerglue_stub). tune-split: in split, a
 * tune's TX check, its key-up, its band, the match it saves and the match recalled all
 * follow the TX VFO's frequency, the source the TX checks use at a key-up
 * (RadioManagement_GetTXDialFrequency); without split, the dial as before.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include GLUE_SRC

static int checks, failed;
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

/* ---- the radio, as the glue sees it ---- */
struct stub_ts ts;
struct stub_df df;
struct rfp_board pmr171_board = { TUN_PMR171, 2 };   /* the known PMR-171 row (rfp_board.c) */
uint8_t pmr171_tot_timer;
static int split;
static uint32_t rx_hz, tx_hz;               /* the RX VFO's and the TX VFO's dial */
static uint32_t chk_hz, chk_all, refuse_hz; /* the last TX check's frequency; every check's (1: they differ); the one TX Lock refuses */
static unsigned chk_n, keyups;
static uint32_t keyed_hz;

uint32_t RadioManagement_GetTXDialFrequency(void)   /* as radio_management.c */
{
    return ts.txrx_mode != TRX_MODE_TX && split ? tx_hz : df.tune_new;
}
bool RadioManagement_Tune(bool on)                  /* SwitchTxRx: the TX VFO's dial while keyed in split */
{
    ts.txrx_mode = on ? TRX_MODE_TX : TRX_MODE_RX;
    df.tune_new = on && split ? tx_hz : rx_hz;
    if (on) { keyups++; keyed_hz = df.tune_new; }
    return on;
}
uint8_t RadioManagement_PowerLevelMin(void) { return 0; }
bool Board_PttDahLinePressed(void) { return false; }
bool CatDriver_CatPttActive(void) { return false; }
txp_result_t Pmr171TxPolicy_CheckTx(uint32_t hz, uint8_t mode, uint8_t *pa)
{
    (void)mode; (void)pa;
    chk_all = chk_n == 0u || chk_all == hz ? hz : 1u;
    chk_hz = hz;
    chk_n++;
    return hz == refuse_hz ? TXP_REFUSED_TX_LOCK : TXP_OK;
}
int Pmr171TxProtect_KeyUp(void) { return TXPR_OK; }
const sws_t *Pmr171SwrSweep_State(void) { return NULL; }
void Pmr171MainView_TunerIcon(void) { }
int Pmr171Codec_BusFree(void) { return 1; }

/* the config store: the match record */
#define CFG_N 700u
static uint16_t cfg[CFG_N];
static uint8_t cfg_set[CFG_N];
uint16_t ConfigStorage_ReadVariable(uint16_t a, uint16_t *v)
{
    if (a >= CFG_N || !cfg_set[a]) return 1;
    *v = cfg[a];
    return 0;
}
uint16_t ConfigStorage_WriteVariable(uint16_t a, uint16_t v)
{
    if (a >= CFG_N) return 1;
    cfg[a] = v; cfg_set[a] = 1;
    return 0;
}
static void put_rec(uint8_t b, uint16_t swr)
{
    const uint16_t v[4] = { 1u, 0x0101u, swr, 0u };
    for (unsigned i = 0; i < 4; i++)
        (void)ConfigStorage_WriteVariable((uint16_t)(EEPROM_PMR171_TUNER_MATCH + 4u * b + i), v[i]);
}
static int rec_is(uint8_t b, uint16_t w0, uint16_t w1, uint16_t swr)
{
    const uint16_t a = (uint16_t)(EEPROM_PMR171_TUNER_MATCH + 4u * b);
    return cfg_set[a] && cfg[a] == w0 && cfg[a + 1] == w1 && cfg[a + 2] == swr;
}

/* the expanders: a bus that answers */
static void nodelay(void *c) { (void)c; }
static const softi2c_bus_t bus = { .delay = nodelay };
expander_t pmr171_expanders = { .bus = &bus, .started = 1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH };
const expander_init_t expander_startup[EXPANDER_COUNT];
static uint16_t exp_out[EXPANDER_COUNT];
expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    (void)ex;
    exp_out[n] = (uint16_t)((exp_out[n] & ~mask) | (value & mask));
    return EXP_OK;
}
uint16_t expander_output(const expander_t *ex, unsigned n) { (void)ex; return exp_out[n]; }
softi2c_status_t softi2c_write(const softi2c_bus_t *b, uint8_t addr7, const uint8_t *data, size_t len)
{
    (void)b; (void)addr7; (void)data; (void)len;
    return SOFTI2C_OK;
}

/* ---- helpers ---- */
static uint32_t now_ms;
static void tick(void) { now_ms += 10u; (void)Pmr171Tuner_Tick(now_ms); }
static void feed(float swr) { const float r = (swr - 1.0f) / (swr + 1.0f); Pmr171Tuner_Reading(1.0f, r * r); }
static void run(void)   /* a tune to its end: SWR 3 in bypass, 1.2 on any other relays; then the unkey's ticks */
{
    unsigned i = 0;
    do {
        if (ts.txrx_mode == TRX_MODE_TX && ts.tune)
            feed(rly.latched == rly.want && tn.state == TUN_TUNING && tn.sk_byp ? 3.0f : 1.2f);
        tick();
    } while ((Pmr171Tuner_Busy() || i < 2u) && ++i < 20000u);
    CHECK(i < 20000u, "the tune ended");
    for (unsigned k = 0; k < 5u; k++) tick();
}
static uint8_t end_res_now(uint8_t *band, uint8_t *state)
{
    uint8_t s = 0, b = 0, e = 0;
    uint16_t w, r;
    CHECK(Pmr171Tuner_State(&s, &b, &w, &r, &e), "a state");
    if (band) *band = b;
    if (state) *state = s;
    return e;
}
static void reset(int sp)
{
    memset(cfg_set, 0, sizeof cfg_set);
    split = sp;
    rx_hz = 7100000u;   /* 40 m */
    tx_hz = sp ? 14200000u : rx_hz;   /* 20 m in split */
    ts = (struct stub_ts){ .txrx_mode = TRX_MODE_RX };
    df.tune_new = rx_hz;
    chk_n = keyups = 0; chk_hz = chk_all = keyed_hz = refuse_hz = 0;
    pmr171_tuner_auto = PMR171_TUNER_AUTO_OFF;
    pmr171_tuner_on = 0;
    Pmr171Tuner_LoadMatches();
    for (unsigned k = 0; k < 5u; k++) tick();
}

int main(void)
{
    CHECK(rfp_board_known(&pmr171_board) && Pmr171Tuner_Present(), "a PMR-171 with its tuner");
    const uint8_t b40 = tun_band(7100000u), b20 = tun_band(14200000u);
    CHECK(b40 != TUN_NO_BAND && b20 != TUN_NO_BAND && b40 != b20, "40 m and 20 m are tuner bands");
    uint8_t band, state;

    /* split, TUNE: the TX check sees the TX VFO; refused there (TX Lock), no tune and no key-up */
    reset(1);
    refuse_hz = tx_hz;
    pmr171_tuner_on = 1;
    (void)Pmr171Tuner_Key(1);
    run();
    CHECK(chk_n >= 1u && chk_all == tx_hz, "split TUNE: the TX check on the TX VFO");
    CHECK(end_res_now(NULL, NULL) == TUN_RES_POLICY && keyups == 0u, "split TUNE: refused on the TX VFO, no key-up");

    /* split, TUNE, allowed: keyed on the TX VFO, the tune's band 20 m; saved to 20 m's record, 40 m's kept */
    reset(1);
    put_rec(b40, 130u);
    Pmr171Tuner_LoadMatches();
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run();
    const uint8_t r2 = end_res_now(&band, NULL);
    printf("split tune: result %u, %u readings\n", (unsigned)r2, (unsigned)tn.reads);
    CHECK(chk_n >= 1u && chk_all == tx_hz, "split tune: the TX check on the TX VFO");
    CHECK(keyups >= 1u && keyed_hz == tx_hz, "split tune: keyed on the TX VFO");
    CHECK(band == b20 && tn.band == b20, "split tune: the tune's band is the TX VFO's");
    CHECK(r2 == TUN_RES_MATCHED, "split tune: a match found");
    CHECK(tn.match[b20].stored && rec_is(b20, (uint16_t)(1u | tn.match[b20].side << 8),
                                         (uint16_t)(tn.match[b20].l_mask | tn.match[b20].c_mask << 8), tn.match[b20].swr_x100),
          "split tune: the match saved to the TX VFO's band");
    CHECK(tn.match[b40].stored && rec_is(b40, 1u, 0x0101u, 130u), "split tune: the RX VFO's band's match kept");

    /* split, the match recalled in RX: the TX VFO's band's (long TUNE, and the tuner switched on) */
    reset(1);
    put_rec(b20, 125u);
    Pmr171Tuner_LoadMatches();
    tick();
    CHECK(strcmp(Pmr171Tuner_Key(1), tun_key_text(TUN_KEY_RECALL)) == 0, "split long TUNE: the TX VFO's band's match");
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b20 && keyups == 0u, "split long TUNE: 20 m's match switched in, no carrier");
    reset(1);
    put_rec(b20, 125u);
    Pmr171Tuner_LoadMatches();
    tick();
    (void)Pmr171Tuner_Key(0);
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b20, "split, tuner on: 20 m's match recalled");

    /* split, auto: the trigger counts in TX on the TX VFO; the tune after the unkey checks the TX VFO */
    reset(1);
    refuse_hz = tx_hz;
    pmr171_tuner_on = 1;
    pmr171_tuner_auto = 20u;   /* above SWR 2 */
    tick();
    ts.txrx_mode = TRX_MODE_TX;
    df.tune_new = tx_hz;
    for (unsigned k = 0; k < 8u; k++) { feed(3.0f); tick(); }
    ts.txrx_mode = TRX_MODE_RX;
    df.tune_new = rx_hz;
    run();
    CHECK(chk_n >= 1u && chk_all == tx_hz, "split auto tune: the TX check on the TX VFO");
    CHECK(end_res_now(NULL, NULL) == TUN_RES_POLICY && keyups == 0u, "split auto tune: refused on the TX VFO, no key-up");

    /* no split: as before, the dial */
    reset(0);
    refuse_hz = rx_hz;
    pmr171_tuner_on = 1;
    (void)Pmr171Tuner_Key(1);
    run();
    CHECK(chk_n >= 1u && chk_all == rx_hz && end_res_now(NULL, NULL) == TUN_RES_POLICY && keyups == 0u,
          "no split TUNE: the dial checked and refused");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run();
    (void)end_res_now(&band, NULL);
    CHECK(chk_n >= 1u && chk_all == rx_hz && keyed_hz == rx_hz && band == b40 && tn.match[b40].stored, "no split tune: on the dial, 40 m");
    reset(0);
    put_rec(b40, 125u);
    Pmr171Tuner_LoadMatches();
    tick();
    (void)Pmr171Tuner_Key(0);
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b40, "no split, tuner on: 40 m's match recalled");

    printf("tuner glue: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
