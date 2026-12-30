/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's tx-carrier glue (pmr171_txcarrier_glue.c, included with its
 * hardware calls recorded; tx-carrier-2, the fixes of tx-review-4's findings 1, 2, 5, 6;
 * tx-carrier-3, tx-review-5's findings 1, 3, 4).
 */
#include <math.h>
#include <stdio.h>
static inline void Pmr171PttStop_TuneKeyUp(_Bool on) { (void)on; }   /* test_pttover has it */
#include <string.h>
#include "vu_bench.h"
#include "rfpath.h"
#include GLUE_SRC

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

stub_ts_t ts;
volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
enum { EV_SI = 1, EV_BK, EV_EXP, EV_TUNE, EV_SW };
static struct { int ev; unsigned a, v; } evs[256];
static unsigned nev, delays;
static uint32_t busy_ms;        /* SPI2 busy this long: every unkey BK4819 write fails */
static unsigned bk_lost;        /* vu-last-mends: those writes, each up to 6 ms on the radio */
static unsigned si_fail, exp_fail;   /* tries of each that fail */
static int zero_if;
static int cal_ok = 1;
static int32_t cal;
int Pmr171EepromCal_BkCal(int32_t *c) { if (!cal_ok) return -1; *c = cal; return 0; }
/* txc-fm-digi-3: the band index is 20 + the dial in MHz / 100; the level of each band is in fm_lvl[], -1 not held */
static uint8_t plan_v = EEPROMCAL_PLAN_ALL, pwr_step = 5;      /* the V/UHF tests pick a region: 70 cm asks for one */
static int fm_lvl[256];
uint8_t Pmr171EepromCal_Plan(void) { return plan_v; }
uint8_t Pmr171EepromCal_BandIndex(uint32_t hz) { return (uint8_t)(20u + hz / 100000000u); }
uint8_t Pmr171EepromCal_TxBandIndex(uint32_t hz, uint8_t *other) { (void)other; return Pmr171EepromCal_BandIndex(hz); }   /* band-4m */
int Pmr171EepromCal_FmPaLevel(uint8_t band) { return fm_lvl[band]; }
uint8_t RadioManagement_PowerStepSet(void) { return pwr_step; }
uint8_t RadioManagement_PowerStepUse(uint8_t set) { return set; }   /* tuner-floor: no floor here */
static uint8_t pwr_now;   /* fm-10m: the step in effect, 0 none (then the step set, as radio_management.c) */
uint8_t RadioManagement_PowerStep(void) { return pwr_now ? pwr_now : pwr_step; }
static float w_target = -1.0f;   /* fix-66-2: power in watts' loop target, -1 steps (then step_w) */
static uint8_t w_cap;            /* and the cap step pwrtab worked out, 0 steps (then step_cap) */
static uint16_t vu_dw_set, vu_dw_70;       /* vu-watts: V/UHF's figure, 0 steps, 70 cm's own where not 0; and what the protections hold */
static uint8_t cap_step, held_level;
uint16_t Pmr171EepromCal_VuDw(uint32_t hz) { return hz >= 300000000u && vu_dw_70 != 0u ? vu_dw_70 : hz >= 118000000u ? vu_dw_set : 0u; }
uint8_t RadioManagement_PowerCap(void) { return cap_step; }
#define PA_LEVEL_TUNE_KEEP_CURRENT 30   /* steps-30-fix (L4): radio_management.h's, past the 30 steps */
static bool tune_own;            /* vu-watts-3: a TUNE on a step of its own, which is a cap in RadioManagement_SetPowerLevel too */
bool RadioManagement_Tuning(void) { return tune_own; }
int Pmr171TxProtect_LevelHeld(void) { return held_level; }
static uint8_t watt_lim;         /* vu-watts-3: the Watt protection, 0: none asked */
uint8_t Pmr171TxProtect_WattLimit(uint32_t hz) { (void)hz; return watt_lim; }
int Pmr171TxProtect_HeldFor(void) { return held_level ? 77 : 0; }
float Pmr171EepromCal_LoopTargetW(float step_w, float max_w) { (void)max_w; return w_target >= 0.0f ? w_target : step_w; }
uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap) { return w_cap ? w_cap : step_cap; }
int Pmr171EepromCal_LoopFit(void) { return w_target >= 0.0f; }   /* pwr-watts-up-2: the table's watts, the fit's reading */
static int if_ok = 1;
static uint32_t if_hz = 58500000u;  /* made up: the imported TX IF */
int Pmr171EepromCal_TxIf(uint32_t *hz) { if (!if_ok) return -1; *hz = if_hz; return 0; }

static void ev(int e, unsigned a, unsigned v)
{
    if (nev < 256u) { evs[nev].ev = e; evs[nev].a = a; evs[nev].v = v; nev++; }
}
static uint8_t var_a = 1, var_b = 0;
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { memset(v, 0, sizeof *v); v->a = var_a; v->b = var_b; return 1; }
bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t g) { (void)d; (void)g; return zero_if; }   /* cw-fix: CW translated on the PMR-171 */
static uint32_t wait_ms; static unsigned wait_ev; static float wait_f;   /* vu-watts: the last wait, the writes before it and the factor then */
#ifdef DELAY_SRC
#define TICK_STEP 37u               /* clocks a look at the counter takes */
static uint32_t tick_val, tick_ran; /* SysTick's counter, going down from 399999, and the clocks gone by */
typedef struct { uint32_t LOAD, VAL; } tick_t;
static tick_t *tick_look(void)
{
    static tick_t r = { 399999u, 0u };
    r.VAL = tick_val;
    tick_ran += TICK_STEP;
    tick_val = tick_val >= TICK_STEP ? tick_val - TICK_STEP : tick_val + 400000u - TICK_STEP;
    return &r;
}
#define SysTick tick_look()
void pll_delay_us(uint32_t us);
#include DELAY_SRC
#undef SysTick
#endif
static float waits_f; static uint32_t waits_ms, waits_us;    /* sweep-fix: the most drive at any wait, and the waits together */
void Pmr171Pll_DelayUs(uint32_t us) { waits_us += us; if (ts.tx_power_factor > waits_f) waits_f = ts.tx_power_factor; }
void HAL_Delay(uint32_t ms) { delays++, waits_ms += ms; if (ts.tx_power_factor > waits_f) waits_f = ts.tx_power_factor; wait_ms = ms, wait_ev = nev, wait_f = ts.tx_power_factor; busy_ms = busy_ms > ms ? busy_ms - ms : 0; }
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len) { (void)val; if (si_fail) { si_fail--; return 1; } ev(EV_SI, reg, (unsigned)len); return 0; }
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t v, int keyed)
{
    if (busy_ms != 0u) { bk_lost++; return 1; }  /* the BK4819 glue drops a write while SPI2 isn't free */
    (void)keyed;
    ev(EV_BK, reg, v);
    return 0;
}
static int sw_no_hf;   /* fix-15-fm28: the switch keyed no HF path (a refusal or trip upstream) */
uint8_t Pmr171TxSwitch_Model(void) { return var_b; }   /* fix-318: the model the switch glue keys its row by */
static int pins_low, pins_low_at;     /* vu-join: PB1 and PA9 put low by the unkey, and the delays before it */
void Pmr171TxSwitch_PinsLow(void) { if (!pins_low++) pins_low_at = (int)delays; }
static float least_w;       /* vu-join: the band's least watts */
float Pmr171TxSwitch_VuLeastW(uint32_t hz) { return hz >= 118000000u ? least_w : 0.0f; }
static int rested = 1;      /* vu-70fm-rest: the meter's own rest read on the band */
int Pmr171Meters_VuRested(uint32_t hz) { (void)hz; return rested; }
static int sw_vu;   /* vu-drive: the switch keyed V/UHF (its confirm switch on) */
int Pmr171TxSwitch_VuKeyed(uint32_t hz) { return sw_vu && hz >= 118000000u; }
int Pmr171TxSwitch_VuPath(uint32_t hz) { return hz >= 118000000u; }
int Pmr171TxSwitch_HfKeyed(uint32_t hz) { return !sw_no_hf && hz < 74000000u; }   /* the PMR-171 row's HF path */
int Pmr171TxSwitch_Other(const txsw_op_t *o) { if (exp_fail) { exp_fail--; return 1; } ev(EV_EXP, o->a, o->v); return 0; }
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

/* fix-130-2 (Aram's review of #130): TxProcessor_CW's PMR-171 block, now Pmr171TxCarrier_CwTx: off zero IF the
 * CW envelope on 0 Hz, shifted to the translate frequency; at zero IF, with no signal or no translation, untouched */
static int32_t tr_hz = 6000;
static int32_t shift_hz; static unsigned nshift;
int32_t AudioDriver_GetTranslateFreq(void) { return tr_hz; }
void FreqShift(float *i, float *q, size_t n, int32_t s) { (void)i; (void)q; (void)n; shift_hz = s; nshift++; }
static void t_cw_tx(void)
{
    float i[4] = { 0.3f, -0.3f, 0.0f, 0.6f }, q[4] = { 0.4f, 0.4f, -0.5f, 0.8f };
    zero_if = 0; nshift = 0;
    Pmr171TxCarrier_CwTx(i, q, 4, 1, 0, 0);
    CHECK(nshift == 1u && shift_hz == 6000, "CW TX: shifted to the translate frequency (%u, %ld)", nshift, (long)shift_hz);
    CHECK(i[0] > 0.499f && i[0] < 0.501f && i[1] > 0.499f && i[2] > 0.499f && i[3] > 0.999f && q[0] == 0.0f && q[3] == 0.0f,
          "CW TX: the envelope on 0 Hz (%f %f)", (double)i[0], (double)q[0]);
    float j[2] = { 0.3f, 0.1f }, r[2] = { 0.4f, 0.2f };
    Pmr171TxCarrier_CwTx(j, r, 2, 0, 0, 0);                       /* no signal */
    zero_if = 1; Pmr171TxCarrier_CwTx(j, r, 2, 1, 0, 0); zero_if = 0;   /* zero IF */
    tr_hz = 0; Pmr171TxCarrier_CwTx(j, r, 2, 1, 0, 0); tr_hz = 6000;    /* no translation */
    CHECK(nshift == 1u && j[0] == 0.3f && r[1] == 0.2f, "CW TX: untouched without signal, at zero IF or 0 Hz translate (%u)", nshift);
    /* tx-guards: a block without the carrier is kept until it is asked for, whatever came after it */
    CHECK(Pmr171TxCarrier_CwGap() == 1 && Pmr171TxCarrier_CwGap() == 0, "a gap, then the carrier: told once");
    Pmr171TxCarrier_CwTx(j, r, 2, 0, 0, 0);
    CHECK(Pmr171TxCarrier_CwGap() == 1 && Pmr171TxCarrier_CwGap() == 1, "the carrier off now: told each time");
    Pmr171TxCarrier_CwTx(j, r, 2, 1, 0, 0);
    CHECK(Pmr171TxCarrier_CwGap() == 0, "the carrier on, no block without it since the last ask");
}

/* fix-130-4 (the owner's Q29): the handset's line out (register 3) is 0 while CW is keyed, back at the unkey, and
 * the TX samples are the same either side of it; UHSDR's rule holds for the other modes */
static void t_lineout(void)
{
    const uint16_t lov = 0x55;   /* made up: a line-out step */
    ts.flags1 = 0;
    ts.dmod_mode = DEMOD_CW;
    for (int32_t m = 0; m <= 4; m++)
    {
        ts.iq_freq_mode = m;
        if (Pmr171TxCarrier_LineOutReg(TRX_MODE_TX, lov) != 0) { printf("FAIL lineout: CW TX at iq mode %d not muted\n", (int)m); fails++; }
        if (Pmr171TxCarrier_LineOutReg(TRX_MODE_RX, lov) != lov) { printf("FAIL lineout: CW RX at iq mode %d not restored\n", (int)m); fails++; }
    }
    ts.iq_freq_mode = 4;
    float i0[4] = { 1, 0.5f, -0.25f, 0 }, q0[4] = { 0, 0.5f, 0.25f, -1 }, i1[4], q1[4];
    for (int k = 0; k < 4; k++) { i1[k] = i0[k]; q1[k] = q0[k]; }
    Pmr171TxCarrier_CwTx(i0, q0, 4, 1, DEMOD_CW, 0);
    (void)Pmr171TxCarrier_LineOutReg(TRX_MODE_TX, lov);
    Pmr171TxCarrier_CwTx(i1, q1, 4, 1, DEMOD_CW, 0);
    (void)Pmr171TxCarrier_LineOutReg(TRX_MODE_RX, lov);
    for (int k = 0; k < 4; k++)
        if (i0[k] != i1[k] || q0[k] != q1[k]) { printf("FAIL lineout: TX sample %d changed\n", k); fails++; }
    ts.dmod_mode = DEMOD_USB;
    ts.iq_freq_mode = 0;
    if (Pmr171TxCarrier_LineOutReg(TRX_MODE_TX, lov) != lov) { printf("FAIL lineout: USB TX untranslated muted\n"); fails++; }
    ts.flags1 = FLAGS1_MUTE_LINEOUT_TX;
    if (Pmr171TxCarrier_LineOutReg(TRX_MODE_TX, lov) != 0) { printf("FAIL lineout: USB TX with the mute setting not muted\n"); fails++; }
    ts.flags1 = 0; ts.iq_freq_mode = 4;
    if (Pmr171TxCarrier_LineOutReg(TRX_MODE_TX, lov) != 0) { printf("FAIL lineout: USB TX translated not muted\n"); fails++; }
    if (Pmr171TxCarrier_LineOutReg(TRX_MODE_RX, lov) != lov) { printf("FAIL lineout: USB RX not restored\n"); fails++; }
}

/* tune-fm28 (#133 review): UHSDR's RadioManagement_Tune, cut out of radio_management.c, over this glue. Every tune
 * keys through it: the "." hold (pmr171_uikeys_glue.c), the SWR sweep (pmr171_swrsweep_glue.c), the tuner
 * (pmr171_tuner_glue.c) and UHSDR's own (ui_driver.c), each as ts.tune = RadioManagement_Tune(true). The TX switch's
 * stub runs the key-up checks radio_management.c runs in it: FM from 28 MHz's refusal, then the key-up. */
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define DEMOD_SAM 6
#include "txprotect.h"
_Static_assert(PA_LEVEL_TUNE_KEEP_CURRENT == TXPR_TUNE_AS_TX, "steps-30-fix (L4): the stub's tune level is the firmware's");
typedef struct BandInfo BandInfo;
static struct { uint32_t tune_new; } df = { 28400000u };
static int tx_disabled, sw_tune_seen = -1;
static bool RadioManagement_FmRefuse(void) { return false; }
static int chan_wait;   /* recall-keyed-8: Pmr171ChanUi_KeyUpWait, a scan or a channel request not yet applied */
static int Pmr171ChanUi_KeyUpWait(void) { return chan_wait; }
static bool RadioManagement_IsTxDisabled(void) { return tx_disabled != 0; }
static const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return NULL; }
static bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t lvl) { (void)b; ts.power_level = lvl; return true; }
static void RadioManagement_SwitchTxRx(uint8_t mode, bool tune_mode)
{
    (void)tune_mode;
    if (mode == TRX_MODE_TX)
    {
        txc_in_t in;
        (void)txc_fill(&in, df.tune_new);
        sw_tune_seen = in.tune;                 /* what the key-up check sees */
        if (Pmr171TxCarrier_FmHiRefused(df.tune_new) || Pmr171TxCarrier_Key(df.tune_new) != 0)
        {
            Pmr171TxCarrier_Abort(rx_tune);     /* refused: nothing keyed */
            return;
        }
        ts.txrx_mode = TRX_MODE_TX;
    }
    else
    {
        unkey();
        ts.txrx_mode = TRX_MODE_RX;
    }
}
#ifndef PMR171_BOARD
#define PMR171_BOARD
#define TUNEFM28_BOARD
#endif
#include RMTUNE
#ifdef TUNEFM28_BOARD
#undef PMR171_BOARD
#endif

static int aprs_sound, keyer_sound;
int Pmr171Aprs_Sound(void) { return aprs_sound; }
int Pmr171Keyer_Sound(void) { return keyer_sound; }
/* batch-12: FmByChip says which path a key-up takes, as the key-up itself then does: the watts are shown and refused by
 * it. The stock's power loop runs for the BK4819's own FM alone, so txc_fmpl_on is the path the key-up took */
/* stock-gaps: expander 7 bits 11-12 in receive, as the key-up's and the unkey's code; none while keyed */
static void t_rxcode(void)
{
    const uint8_t m0 = ts.dmod_mode, a0 = var_a;
    static const struct { uint8_t mode, a; uint32_t hz; uint16_t v; } c[] = {
        { DEMOD_USB, 2, 14200000u, 1u }, { DEMOD_USB, 1, 14200000u, 2u }, { DEMOD_FM, 2, 14200000u, 1u },
        { DEMOD_FM, 2, 29600000u, 3u }, { DEMOD_USB, 2, 29600000u, 1u } };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++)
    {
        ts.dmod_mode = c[i].mode;
        var_a = c[i].a;
        nev = 0;
        Pmr171TxCarrier_RxCode(c[i].hz);
        CHECK(nev == 1u && evs[0].ev == EV_EXP && evs[0].a == 7 && evs[0].v == c[i].v, "case %u: %u writes, code %u", i, (unsigned)nev, evs[0].v);
    }
    txc_keyed = 1;
    nev = 0;
    Pmr171TxCarrier_RxCode(14200000u);
    CHECK(nev == 0u, "keyed: no write");
    txc_keyed = 0;
    ts.dmod_mode = m0;
    var_a = a0;
}

static void t_path(void)
{
    static const uint8_t modes[] = { DEMOD_FM, DEMOD_AM };
    static const uint32_t at[] = { 21200000u, 27999000u, 28000000u, 29000000u, 50200000u };
    static const uint8_t from[] = { TX_AUDIO_MIC, TX_AUDIO_LINEIN_L, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
    const __typeof__(ts) was = ts;
    const uint32_t flags = ts.flags2;
    unsigned chip = 0, dsp = 0;
    const uint8_t was_b = var_b;
    ts.iq_freq_mode = 0;
    /* fix-15-fm28: the PMR-171 (6), whose edge is 30 MHz: all of 10 m by the IF path, the mic's narrow FM too; and a model
     * with no edge of its own (3): the stock's 28 MHz */
    for (unsigned md = 0; md < 2u; md++)
    for (unsigned m = 0; m < 2u; m++)
        for (unsigned h = 0; h < 5u; h++)
            for (unsigned k = 0; k < 4u * 2u * 2u * 2u; k++)
            {
                var_b = md ? 6u : 3u;
                ts.dmod_mode = modes[m];
                ts.tx_audio_source = from[k & 3u];
                aprs_sound = (k >> 2) & 1u;
                keyer_sound = (k >> 3) & 1u;
                ts.flags2 = (k >> 4) & 1u ? flags | FLAGS2_FM_MODE_DEVIATION_5KHZ : flags & ~(uint32_t)FLAGS2_FM_MODE_DEVIATION_5KHZ;
                const int mic = (k & 15u) == 0u, narrow = (k >> 4) == 0u, hi = at[h] >= (md ? 30000000u : 28000000u);
                const int want = modes[m] == DEMOD_FM && narrow && mic && hi;
                CHECK(Pmr171TxCarrier_FmByChip(at[h]) == want, "mode %u, %u Hz, case %u: by the %s", m, (unsigned)at[h], k, want ? "chip" : "IF path");
                CHECK(Pmr171TxCarrier_NarrowFmByChip(at[h]) == (mic && hi), "a channel in narrow FM at %u Hz, case %u", (unsigned)at[h], k);
                nev = 0;
                if (!Pmr171TxSwitch_HfKeyed(at[h]))
                    continue;           /* 6 m is no HF path in this test */
                CHECK(Pmr171TxCarrier_Refused(at[h]) == 0u && Pmr171TxCarrier_Key(at[h]) == 0, "mode %u, %u Hz, case %u: keys (%u)", m, (unsigned)at[h], k, Pmr171TxCarrier_Refused(at[h]));
                CHECK(txc_fmpl_on == want, "mode %u, %u Hz, case %u: keyed by the %s", m, (unsigned)at[h], k, want ? "chip" : "IF path");
                *(want ? &chip : &dsp) += 1u;
                /* the source changed, a packet begun or ended while keyed: the path stays, and so does what is told */
                ts.tx_audio_source = mic ? TX_AUDIO_DIG : TX_AUDIO_MIC;
                aprs_sound = keyer_sound = 0;
                CHECK(Pmr171TxCarrier_FmByChip(at[h]) == want, "%u Hz, case %u: the path told is the one going out", (unsigned)at[h], k);
                unkey();
            }
    CHECK(chip >= 2u && dsp > 120u, "keyed: %u by the chip, %u by the IF path", chip, dsp);
    ts.dmod_mode = DEMOD_FM;
    ts.tx_audio_source = TX_AUDIO_MIC;
    ts.flags2 = flags & ~(uint32_t)FLAGS2_FM_MODE_DEVIATION_5KHZ;
    ts.tune = 1;
    var_b = 3;
    CHECK(Pmr171TxCarrier_FmByChip(28500000u) == 1, "a tune in narrow FM: the chip's, refused as before");
    var_b = 6;
    CHECK(Pmr171TxCarrier_FmByChip(28500000u) == 0 && Pmr171TxCarrier_FmByChip(50200000u) == 1, "a tune in narrow FM on the PMR-171: the IF path on 10 m, the chip's on 6 m");
    var_b = was_b;
    ts = was;
    aprs_sound = keyer_sound = 0;
}

/* vu-2m-drive: 2 m by the IF path.  This file is built twice: as it ships, 2 m's row waiting on the bench, and as
 * test_vu2m with it ready (VU2M_ON) */
static uint32_t tick_ms = 50000u;
static unsigned am_maps;                /* vu-2m-fix: AM's map made again after a write of the factor */
static float am_pf;
void Pmr171AmLin_Power(void) { am_maps++; am_pf = ts.tx_power_factor; }
uint32_t HAL_GetTick(void) { return tick_ms; }
#ifdef VU2M_ON
#define FIRST_AT(hz) txc_vuf_first(vu_row(hz), vuf_was(vu_row(hz)), (hz), HAL_GetTick(), txc_vuf_aim_w(vu_row(hz), (hz), vu_target_w(), 0), 0)
#define VUF_START(a) txc_vuf_out(txc_vuf_first(vu_row(146520000u), &(txc_vuf_was_t){ 0 }, 146520000u, 0u, txc_vuf_aim_w(vu_row(146520000u), 146520000u, (a), held), held), amp)
#endif
#ifdef VU2M_ON
/* vu-2m-next: the curve is undone in a mode with no steady carrier and in no other, by the unit's own once FM has shown it; nothing passes
 * the sound's peak, 1.037, whatever a mode sends (RTTY and PSK have no limiter but the last one, at 1.6) */
static float curve_at(float e)
{
    float i[2] = { 0.6f * e * 28000.0f, 0.0f }, q[2] = { -0.8f * e * 28000.0f, 0.0f };
    Pmr171TxCarrier_Curve(i, q, 2u, 1.0f / 28000.0f);
    CHECK(i[1] == 0.0f && q[1] == 0.0f && fabsf(i[0] * 0.8f + q[0] * 0.6f) < 1.0f, "the angle, silence");
    return sqrtf(i[0] * i[0] + q[0] * q[0]) / 28000.0f;
}
static void t_vu2m_curve(void)
{
    const txc_vu_t *b = vu_row(146520000u);
    const uint8_t mode = ts.dmod_mode;
    float quiet[2];
    memset(&txc_vul, 0, sizeof txc_vul);
    for (unsigned k = 0; k < 2u; k++) {
        /* k 1: after two FM key-ups on a radio that needs 2 dB less drive */
        for (unsigned ku = 0; ku < 2u * k; ku++) {
            ts.dmod_mode = DEMOD_FM;
            CHECK(Pmr171TxCarrier_Key(146520000u) == 0 && !Pmr171TxCarrier_CurveOn() && fabsf(curve_at(1.6f) - 1.6f) < 1e-5f, "FM: as it is");
            for (unsigned i = 0; i < 160u; i++) { tick_ms += 50u; const float w = txc_vuc_w(b, ts.tx_power_factor * 1.2589f); Pmr171TxCarrier_Reading(w, w); }
            Pmr171TxCarrier_Abort(rx_tune);
        }
        float drive;
        CHECK(txc_vul_fit(&txc_vul, b, &drive) == (int)k && fabsf(drive - (k ? 1.2589f : 1.0f)) < 0.02f, "learned: %f", (double)drive);
        ts.dmod_mode = DEMOD_USB, txc_vuf_was.f = 0.0f;
        CHECK(Pmr171TxCarrier_Key(146520000u) == 0 && Pmr171TxCarrier_CurveOn(), "USB keyed");
        const float f0 = txc_vuf.f;
        CHECK(f0 <= txc_vuf_held_top(b, 146520000u) && f0 > 0.95f * txc_vuf_held_top(b, 146520000u), "under the top with nothing remembered: %f", (double)txc_vuf.f);
        CHECK(fabsf(curve_at(1.037f) - 1.037f) < 1e-4f && fabsf(curve_at(1.6f) - 1.037f) < 1e-4f && curve_at(0.0f) == 0.0f, "the peak: %f", (double)curve_at(1.6f));
        for (float a = 0.1f; a <= 1.0f; a += 0.1f) {        /* the watts follow the sound's square on that radio */
            const float gone = k ? 1.2589f : 1.0f, w = txc_vuc_w(b, txc_vuf.f * gone * curve_at(1.037f * a) / 1.037f), top = txc_vuc_w(b, txc_vuf.f * gone);
            CHECK(fabsf(sqrtf(w / top) - a) < 0.02f, "case %u: %.1f of the peak comes out as %.3f", k, (double)a, (double)sqrtf(w / top));
        }
        quiet[k] = curve_at(0.2f);
        /* a cut makes the table again, for the lower factor: a quiet sound needs more of it.  In the idle one: the interrupt may be in the live one */
        const uint8_t live = txc_vue_live;
        const txc_vue_t used = txc_vue[live];
        tick_ms += 1000u;
        Pmr171TxCarrier_Reading(5.0f, 5.0f), Pmr171TxCarrier_Reading(5.0f, 5.0f);
        CHECK(txc_vuf.f < 0.95f * f0 && curve_at(0.2f) > quiet[k] * 1.02f && fabsf(curve_at(1.6f) - 1.037f) < 1e-4f, "after a cut");
        CHECK(txc_vue_live != live && memcmp(&txc_vue[live], &used, sizeof used) == 0, "the live table was written over");
        Pmr171TxCarrier_Reading(1.0f, 6.0f);        /* the stop's own watts end it, whatever the shown ones say */
        CHECK(ts.tx_power_factor == 0.0f && txc_vuf.capped && curve_at(1.6f) < 1.04f, "stopped by the stop's watts");
        Pmr171TxCarrier_Abort(rx_tune);
        txc_vuf_was.f = 0.0f;
    }
    CHECK(quiet[1] < quiet[0] * 0.95f, "less for the radio that needs less: %f, %f", (double)quiet[0], (double)quiet[1]);
    /* HF right after a 2 m over in SSB, the same mode: nothing of 2 m's curve */
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0 && Pmr171TxCarrier_CurveOn(), "USB on 2 m");
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && txc_keyed && !txc_vuf_on && !Pmr171TxCarrier_CurveOn() && fabsf(curve_at(1.6f) - 1.6f) < 1e-5f && fabsf(curve_at(0.2f) - 0.2f) < 1e-5f, "then on 20 m");
    Pmr171TxCarrier_Abort(rx_tune);
    /* a move that brings the factor down makes the table for the new one */
    memset(&txc_vul, 0, sizeof txc_vul), txc_vuf_was.f = 0.0f;
    CHECK(Pmr171TxCarrier_Key(144010000u) == 0, "USB at 144.01");
    const float f1 = txc_vuf.f;
    txc_vue_t t;
    CHECK(Pmr171TxCarrier_Move(147990000u) == 0 && txc_vuf.f < f1 && txc_vue_set(&t, b, 1.0f, txc_vuf.f, txc_vuf_amp) && memcmp(&t, &txc_vue[txc_vue_live], sizeof t) == 0, "moved: the old factor's table, %f to %f", (double)f1, (double)txc_vuf.f);
    Pmr171TxCarrier_Abort(rx_tune);
    /* what a steady carrier teaches: not within the settle time, nor by the first result after it, which can hold reads from before the step;
     * and at 147.99 the band's strong end is taken off */
    ts.dmod_mode = DEMOD_FM, txc_vuf_was.f = 0.0f;
    CHECK(Pmr171TxCarrier_Key(147990000u) == 0, "FM at 147.99");
    unsigned steps = 0, after = 9u;
    for (unsigned i = 0; i < 120u; i++) {
        const txc_vul_t had = txc_vul;
        const float f = txc_vuf.f, w = txc_vuc_w(b, f) * txc_vuf_gain(b, 147990000u);
        tick_ms += 50u;
        const uint32_t since = tick_ms - txc_vuf_ms;
        after = since < txc_vuf_settle_ms(txc_key_hz) ? 0u : after + 1u;
        Pmr171TxCarrier_Reading(after < 2u ? 1.4f * w : w, after < 2u ? 1.4f * w : w);
        const int same = memcmp(&had, &txc_vul, sizeof had) == 0;
        CHECK(after >= 2u || same, "learned %u ms after a step, result %u", (unsigned)since, after);
        CHECK(after != 2u || w < TXC_VU_SEEN_W || !same, "nothing learned from a settled result at %f", (double)f);
        steps += txc_vuf.f != f;
    }
    CHECK(steps > 3u && !txc_vuf.capped, "%u steps", steps);
    unsigned cells = 0;
    for (unsigned k = 0; k < TXC_VUL_N; k++)
        if (txc_vul.n[k] != 0u) {
            const float is = txc_vul.w_db[k], want = 10.0f * log10f(txc_vuc_w(b, b->f_start * powf(10.0f, txc_vul.f_db[k] / 20.0f)));
            cells++;
            CHECK(fabsf(is - want) < 0.05f, "cell %u, read at 147.99: %.2f dB for %.2f", k, (double)is, (double)want);
        }
    CHECK(cells >= 3u, "%u cells", cells);
    Pmr171TxCarrier_Abort(rx_tune);
    memset(&txc_vul, 0, sizeof txc_vul), txc_vuf_was.f = 0.0f;
    /* two key-ups, then two into an antenna that reads half: the last starts by dropping the mix, and its own readings are the curve SSB takes */
    for (unsigned ku = 0; ku < 4u; ku++) {
        CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "FM, another antenna");
        for (unsigned i = 0; i < 160u; i++) { tick_ms += 50u; const float w = (ku < 2u ? 1.0f : 0.5f) * txc_vuc_w(b, txc_vuf.f); Pmr171TxCarrier_Reading(w, w); }
        Pmr171TxCarrier_Abort(rx_tune);
    }
    ts.dmod_mode = DEMOD_USB;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "USB on it");
    float drive = 9.0f;
    CHECK(txc_vul_fit(&txc_vul, b, &drive) == 1 && fabsf(drive - 1.0f) < 0.03f, "the new antenna's cells: drive %f", (double)drive);
    Pmr171TxCarrier_Abort(rx_tune);
    memset(&txc_vul, 0, sizeof txc_vul), txc_vuf_was.f = 0.0f;
    ts.dmod_mode = mode;
}

#endif
static void t_vu2m(void)
{
    const uint8_t step = pwr_step;
    float pf = -1.0f;
    for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
    var_a = 2, var_b = 6, sw_vu = 1, zero_if = 0, least_w = 2.0f, w_target = -1.0f, pwr_now = 0, pwr_step = 13;
    ts.iq_freq_mode = 2, ts.tune = 0, ts.tx_audio_source = TX_AUDIO_MIC, ts.flags2 = 0, ts.fm_subaudible_tone_gen_select = 0;
    static const uint8_t mode[6] = { DEMOD_FM, DEMOD_CW, DEMOD_USB, DEMOD_LSB, DEMOD_AM, DEMOD_DIGI };
#ifndef VU2M_ON
    for (unsigned m = 0; m < 6u; m++) {         /* as it ships: nothing keys on 2 m, whatever the switch glue says */
        ts.dmod_mode = mode[m], ts.tx_power_factor = 0.5f, nev = 0;
        CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == -1 && pf == -1.0f, "mode %u: a factor with the row not ready", m);
        CHECK(Pmr171TxCarrier_Key(146520000u) == 1 && nev == 0u && !txc_keyed && ts.tx_power_factor == 0.5f, "mode %u: keyed with the row not ready", m);
    }
#else
    for (unsigned m = 0; m < 6u; m++)
        for (unsigned wide = 0; wide < 4u; wide++) {
            const int held = m != 0u || wide == 3u;     /* the computer's own I and Q in FM: the program's level, as the rest */
            const float amp = held ? TXC_VUF_AMP_REST : TXC_VUF_AMP_FM, want = VUF_START(3.0f);
            /* every mode, and FM wide or from the computer, by the IF path: the BK4819 at dial + IF with its sound muted, CLK2 with
             * our translation, the sideband turned as on HF, the factor set before the first write */
            ts.dmod_mode = mode[m], ts.flags2 = wide == 1u ? FLAGS2_FM_MODE_DEVIATION_5KHZ : 0u, ts.tx_audio_source = wide == 3u ? TX_AUDIO_DIGIQ : wide == 2u ? TX_AUDIO_DIG : TX_AUDIO_MIC;
            ts.fm_subaudible_tone_gen_select = 9;
            ts.tx_power_factor = 0.5f, nev = 0, txc_vuf_was.f = 0.0f;
            CHECK(!Pmr171TxCarrier_FmByChip(146520000u) && Pmr171TxCarrier_Refused(146520000u) == 0u, "mode %u: refused %x", m, Pmr171TxCarrier_Refused(146520000u));
            CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - want) < 1e-6f, "mode %u: starts at %f, %f", m, (double)pf, (double)want);
            CHECK(Pmr171TxCarrier_Key(146520000u) == 0 && txc_vuf_on && !txc_vu_on && !txc_fmpl_on && fabsf(ts.tx_power_factor - want) < 1e-6f, "mode %u: key-up, factor %f", m, (double)ts.tx_power_factor);
            CHECK(bk_hz() == 146520000u + if_hz, "mode %u: the BK4819 at %u", m, (unsigned)bk_hz());
            si5351_plan_t p; uint32_t out;
            CHECK(si5351_tx_plan(SI5351_CLK0_HZ, if_hz, -6000, &p, &out) == 0 && plan_eq(&p, &txc_seq.si) && count(EV_SI) == p.n, "mode %u: CLK2's plan", m);
            CHECK(find(EV_BK, 0x50, 0xBB20u, 0) >= 0 && find(EV_BK, 0x36, 0xFFB8u, 0) >= 0 && find(EV_BK, 0x30, 0xC0FAu, 0) >= 0, "mode %u: the IF path's words", m);
            for (unsigned i = 0; i < nev; i++)      /* the sub-tone is in our FM's sound, never the BK4819's too */
                CHECK(evs[i].ev != EV_BK || (evs[i].a != 0x51 && evs[i].a != 0x07 && evs[i].a != 0x43) || (evs[i].a == 0x43 && evs[i].v == 0x0050u), "mode %u: 0x%02x %x", m, evs[i].a, evs[i].v);
            CHECK(Pmr171TxCarrier_InvertSb() == 1 && Pmr171TxCarrier_CwOffset(146520000u) == 0, "mode %u: the sideband as HF's, CW on the dial", m);
            CHECK(txc_vuf.held == held && txc_vuf_amp == amp, "mode %u, source %u: held %u", m, wide, txc_vuf.held);
            /* the unkey: the carrier first, then receive; a move within the band keeps the factor, one to 70 cm is refused */
            CHECK(Pmr171TxCarrier_MoveRefused(446000000u) == 1 && Pmr171TxCarrier_Move(146530000u) == 0 && bk_hz() == 146530000u + if_hz && fabsf(ts.tx_power_factor - want) < 1e-6f, "mode %u: a move", m);
            nev = 0;
            unkey();
            CHECK(evs[0].ev == EV_BK && evs[0].a == 0x30 && evs[0].v == 0u && find(EV_BK, 0x30, 0xBFF1u, 0) > 0 && !txc_keyed, "mode %u: the carrier down first", m);
        }
    ts.flags2 = 0, ts.tx_audio_source = TX_AUDIO_MIC, ts.fm_subaudible_tone_gen_select = 0;
    /* FM by the meter, on the bench's curve, a result each 50 ms */
#define VU2M_W() txc_vuc_w(vu_row(146520000u), ts.tx_power_factor * txc_vuf_amp / TXC_VUF_AMP_FM)
#define VU2M_READ(w) do { tick_ms += 50u; Pmr171TxCarrier_Reading((w), 0.0f); } while (0)
#define VU2M_RUN(n) for (unsigned i = 0; i < (n); i++) VU2M_READ(VU2M_W())
    static const struct { uint8_t set, now; float watts, lo, hi; } c[5] = {
        { 1, 0, -1.0f, 1.8f, 2.2f }, { 25, 0, -1.0f, 3.5f, 3.7f }, { 25, 13, -1.0f, 2.7f, 3.1f }, { 25, 0, 2.5f, 2.2f, 2.6f }, { 30, 0, 20.0f, 3.5f, 3.7f } };
    int raised;
    for (unsigned k = 0; k < 5u; k++) {
        ts.dmod_mode = DEMOD_FM, pwr_step = c[k].set, pwr_now = c[k].now, w_target = c[k].watts, txc_vuf_was.f = 0.0f;
        CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "FM keyed");
        float f0 = ts.tx_power_factor;
        uint32_t step_ms = tick_ms;
        for (unsigned i = 0; i < 160u; i++) {       /* never up within 250 ms of the key-up or the last step */
            VU2M_READ(VU2M_W());
            CHECK(ts.tx_power_factor <= f0 || tick_ms - step_ms >= txc_vuf_settle_ms(txc_key_hz), "case %u: up %u ms after a step", k, (unsigned)(tick_ms - step_ms));
            step_ms = ts.tx_power_factor != f0 ? tick_ms : step_ms, f0 = ts.tx_power_factor;
        }
        const float w = VU2M_W();
        CHECK(w >= c[k].lo && w <= c[k].hi && !Pmr171TxCarrier_VuLow() && Pmr171TxCarrier_FmLowW() == 0.0f, "case %u: %.2f W", k, (double)w);
        CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && pf == ts.tx_power_factor, "case %u: a power set while keyed keeps the rule's factor", k);
        Pmr171TxCarrier_Abort(rx_tune);
        CHECK(txc_vuf_was.w > 0.0f && !txc_vuf_was.bad && (k == 3u || Pmr171TxCarrier_VuW(146520000u, c[k].now ? c[k].now : c[k].set, &raised) == txc_vuf_was.w), "case %u: the panel's watts, what went out", k);
    }
    /* the next key-up from it: FM a quarter under, SSB with its peaks at FM's carrier; the curve off the band's part, or too old */
    pwr_step = 25, pwr_now = 0, w_target = -1.0f;
    const txc_vuf_was_t kept = txc_vuf_was;
    const float a5 = txc_vuf_aim_w(vu_row(146520000u), 146520000u, 5.0f, 1);
    int held = 0;
    float amp = TXC_VUF_AMP_FM;
    CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - kept.f / 1.25f) < 1e-6f, "FM again: %f", (double)pf);
    ts.dmod_mode = DEMOD_USB, held = 1, amp = TXC_VUF_AMP_REST;
    const float htop = txc_vuf_held_top(vu_row(146520000u), 146520000u);
    CHECK(kept.f / 1.1f > htop && Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - txc_vuf_out(htop, amp)) < 1e-6f, "then USB, under its own top: %f", (double)pf);
    txc_vuf_was.f = 0.0280f;
    CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - 0.0280f * 0.875f / 1.037f / 1.1f) < 1e-6f, "after FM that needed less: %f", (double)pf);
    txc_vuf_was = kept;
    CHECK(Pmr171TxCarrier_VuFactor(147520000u, &pf) == 1 && fabsf(pf - txc_vuf_out(txc_vuf_held_top(vu_row(147520000u), 147520000u), amp)) < 1e-6f, "1 MHz off: %f", (double)pf);
    tick_ms += 600001u;
    CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - VUF_START(5.0f)) < 1e-6f, "ten minutes on: %f", (double)pf);
    tick_ms -= 600001u;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "USB keyed");
    const float first = ts.tx_power_factor;
    for (unsigned i = 0; i < 40u; i++) VU2M_READ(0.4f);     /* speech: a low average never raises it */
    CHECK(ts.tx_power_factor == first && !Pmr171TxCarrier_VuLow(), "USB: %f after %f", (double)ts.tx_power_factor, (double)first);
    pwr_now = 13;
    VU2M_READ(0.4f);
    CHECK(fabsf(ts.tx_power_factor - first * txc_vuc_f(vu_row(146520000u), 3.0f) / txc_vuc_f(vu_row(146520000u), a5)) < 1e-6f, "USB, the step held down: %f", (double)ts.tx_power_factor);
    pwr_now = 0;
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.f == kept.f && txc_vuf_was.w == kept.w && txc_vuf_was.ms == kept.ms, "a step held down in it: the last steady carrier's kept");
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "USB again");
    tick_ms += 1000u;
    Pmr171TxCarrier_Reading(5.8f, 0.0f);
    const float less = first * txc_vuc_f(vu_row(146520000u), a5) / txc_vuc_f(vu_row(146520000u), 5.8f);
    CHECK(fabsf(ts.tx_power_factor - less) < 1e-6f, "USB, peaks over the aim: down at once, %f", (double)ts.tx_power_factor);
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(fabsf(txc_vuf_was.f * TXC_VUF_AMP_FM - less * TXC_VUF_AMP_REST) < 1e-6f && txc_vuf_was.w == a5 && txc_vuf_was.ms == kept.ms, "and the lower one is kept, no younger");
    /* the same with only an entry too old to use: the lower one is new, and the next key-up starts from it, not from the curve */
    tick_ms += 600001u;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "USB, by the curve");
    tick_ms += 1000u;
    Pmr171TxCarrier_Reading(5.8f, 0.0f);
    const float now_f = ts.tx_power_factor;
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.ms == tick_ms && Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1 && fabsf(pf - now_f / 1.1f) < 1e-6f, "the next one from it: %f after %f", (double)pf, (double)now_f);
    /* a move while keyed: no step up for 250 ms there either */
    ts.dmod_mode = DEMOD_FM, txc_vuf_was.f = 0.0f, w_target = 2.5f;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "FM keyed");
    VU2M_RUN(160u);
    CHECK(Pmr171TxCarrier_Move(146600000u) == 0, "moved");
    const float at_move = ts.tx_power_factor;
    for (unsigned i = 0; i < 4u; i++) VU2M_READ(1.5f);
    CHECK(ts.tx_power_factor == at_move, "a step up within 250 ms of a move");
    for (unsigned i = 0; i < 4u; i++) VU2M_READ(1.5f);
    CHECK(ts.tx_power_factor > at_move, "and none after it");
    Pmr171TxCarrier_Abort(rx_tune);
    ts.dmod_mode = DEMOD_USB, w_target = -1.0f;
    /* TUNE is a steady carrier in any mode, its louder sound taken off the factor, so it stays under the row's top */
    ts.tune = 1, txc_vuf_was.f = 0.0f;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0 && !txc_vuf.held && txc_vuf_amp == TXC_VUF_AMP_REST, "TUNE climbs");
    VU2M_RUN(160u);
    CHECK(ts.tx_power_factor * 1.037f / 0.875f < txc_vuf_top(vu_row(146520000u), 146520000u) && VU2M_W() > 3.4f && VU2M_W() < TXC_VUF_AIM_W * TXC_VU_DOWN, "TUNE: %f, %.2f W", (double)ts.tx_power_factor, (double)VU2M_W());
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.w > 0.0f, "and is remembered");
    ts.tune = 0;
    /* 6 W: no drive for the rest of it, low, and the next starts low; a dead meter the same, long before the row's top */
    for (unsigned k = 0; k < 2u; k++) {
        ts.dmod_mode = DEMOD_FM, txc_vuf_was.f = 0.0f;
        CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "keyed");
        VU2M_READ(k ? 0.01f : 6.0f);                /* within 250 ms of the key-up too */
        CHECK(k || ts.tx_power_factor == 0.0f, "6 W: %f", (double)ts.tx_power_factor);
        float top = 0;
        for (unsigned i = 0; i < 80u; i++) { VU2M_READ(0.01f); top = ts.tx_power_factor > top ? ts.tx_power_factor : top; }
        CHECK(top < 0.028f && ts.tx_power_factor == 0.0f && Pmr171TxCarrier_VuLow(), "case %u: top %f, now %f", k, (double)top, (double)ts.tx_power_factor);
        Pmr171TxCarrier_Abort(rx_tune);
        CHECK(txc_vuf_was.bad && !Pmr171TxCarrier_VuLow() && Pmr171TxCarrier_VuFactor(144100000u, &pf) == 1 && pf == vu_row(146520000u)->f_start, "case %u: over, the next from the row's start, %f", k, (double)pf);
        ts.dmod_mode = DEMOD_USB;
        CHECK(Pmr171TxCarrier_VuFactor(147900000u, &pf) == 1 && pf < vu_row(146520000u)->f_start, "case %u: SSB too, %f", k, (double)pf);
    }
    txc_vuf_was.f = 0.0f;
    /* vu-2m-fix: FM with the computer's own I and Q at the strong end: a quiet part doesn't raise the drive, so full scale after it
     * (a peak of 1.0) stays under 3 W; its TUNE is a steady carrier */
    ts.dmod_mode = DEMOD_FM, ts.tx_audio_source = TX_AUDIO_DIGIQ, pwr_step = 25, pwr_now = 0, w_target = -1.0f;
    CHECK(Pmr171TxCarrier_Key(147990000u) == 0, "I and Q keyed");
    VU2M_RUN(4u);
    for (unsigned i = 0; i < 160u; i++) VU2M_READ(0.02f);
    const float iq_w = 1.17f * txc_vuc_w(vu_row(147990000u), ts.tx_power_factor / TXC_VUF_AMP_FM);
    CHECK(iq_w > 1.6f && iq_w < 3.0f && !Pmr171TxCarrier_VuLow(), "I and Q at full scale after a quiet part: %.2f W", (double)iq_w);
    Pmr171TxCarrier_Abort(rx_tune);
    ts.tune = 1;
    CHECK(Pmr171TxCarrier_Key(147990000u) == 0 && !txc_vuf.held && txc_vuf_amp == TXC_VUF_AMP_REST, "its TUNE climbs");
    Pmr171TxCarrier_Abort(rx_tune);
    ts.tune = 0, ts.tx_audio_source = TX_AUDIO_MIC, txc_vuf_was.f = 0.0f;
    t_vu2m_curve();
    /* vu-2m-fix: the factor kept is the one that gave the watts kept, whatever the power was turned to before the unkey */
    w_target = 2.0f;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "FM at 2 W");
    VU2M_RUN(160u);
    const float set_f = txc_vuf.f, set_w = txc_vu_now.w;
    w_target = 3.6f;
    for (unsigned i = 0; i < 80u && txc_vuf.f < 1.1f * set_f; i++) VU2M_READ(VU2M_W());
    CHECK(set_w >= 2.0f && txc_vuf.f >= 1.1f * set_f, "turned up: %f after %f at %.2f W", (double)txc_vuf.f, (double)set_f, (double)set_w);
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.f == set_f && txc_vuf_was.w == set_w, "kept %f with %.2f W", (double)txc_vuf_was.f, (double)txc_vuf_was.w);
    ts.dmod_mode = DEMOD_USB, w_target = 1.0f;
    /* vu-watts-2: 1 W is raised to the band's 2 W in speech too: under that by the start's own margin, and over 1 W */
    CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 1, "USB at 1 W after it: %f", (double)pf);
    const float usb_w = txc_vuc_w(vu_row(146520000u), pf * TXC_VUF_AMP_REST / TXC_VUF_AMP_FM);
    CHECK(usb_w < 2.0f && usb_w > 1.0f && fabsf(pf / txc_vuf_out(set_f * txc_vuc_f(vu_row(146520000u), 2.0f) / txc_vuc_f(vu_row(146520000u), set_w) / TXC_VU_DOWN, TXC_VUF_AMP_REST) - 1.0f) < 1e-3f, "USB at 1 W after it: %f, %.2f W", (double)pf, (double)usb_w);
    /* vu-2m-fix: a power lowered in AM: AM's map made again, after the write */
    ts.dmod_mode = DEMOD_AM, w_target = -1.0f, txc_vuf_was.f = 0.0f;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "AM keyed");
    const float am_f = ts.tx_power_factor;
    am_maps = 0, pwr_now = 5;
    VU2M_READ(0.4f);
    CHECK(ts.tx_power_factor < am_f && am_maps == 1u && am_pf == ts.tx_power_factor, "AM's map: %u, for %f of %f", am_maps, (double)am_pf, (double)ts.tx_power_factor);
    Pmr171TxCarrier_Abort(rx_tune);
    /* vu-2m-fix, the review's guards no test held.  A reading after the unkey sets nothing */
    pwr_now = 0;
#define VU2M_FM(w) do { ts.dmod_mode = DEMOD_FM, w_target = (w), txc_vuf_was = (txc_vuf_was_t){ 0 }; CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "FM keyed"); } while (0)
    VU2M_FM(3.0f);
    VU2M_RUN(160u);
    CHECK(txc_vu_now.w > 0.0f, "settled");
    Pmr171TxCarrier_Abort(rx_tune);
    ts.tx_power_factor = 0.125f;
    VU2M_READ(1.0f);
    CHECK(ts.tx_power_factor == 0.125f, "a reading after the unkey: %f", (double)ts.tx_power_factor);
    /* a move forgets what the settled key-up read: its watts aren't kept for the new frequency */
    VU2M_FM(3.0f);
    VU2M_RUN(160u);
    CHECK(txc_vu_now.w > 0.0f && Pmr171TxCarrier_Move(146600000u) == 0, "settled and moved");
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.f == 0.0f, "kept over a move: %f, %.2f W", (double)txc_vuf_was.f, (double)txc_vuf_was.w);
    /* and the factor that was too much there: with 0.8 of the watts it climbs past it */
    VU2M_FM(3.0f);
    VU2M_RUN(160u);
    const float too_much = txc_vuf.f;
    tick_ms += 1000u;
    VU2M_READ(4.0f);
    CHECK(txc_vuf.hi == too_much && Pmr171TxCarrier_Move(146600000u) == 0, "over the aim, then moved: %f of %f", (double)txc_vuf.hi, (double)too_much);
    for (unsigned i = 0; i < 160u; i++) VU2M_READ(0.8f * VU2M_W());
    CHECK(txc_vuf.f > 1.04f * too_much && !Pmr171TxCarrier_VuLow(), "a weaker frequency: %f, not past %f", (double)txc_vuf.f, (double)too_much);
    Pmr171TxCarrier_Abort(rx_tune);
    /* nothing kept while it still steps: right after a step, and at the first result of the two */
    for (unsigned k = 0; k < 2u; k++) {
        VU2M_FM(-1.0f);
        for (unsigned i = 0; i < 160u && !(VU2M_W() > 2.2f && (k ? txc_vuf.n == 1u : txc_vuf.wait == 1u && txc_vuf.n == 0u)); i++) VU2M_READ(VU2M_W());
        if (!k) VU2M_READ(VU2M_W());
        CHECK(VU2M_W() > 2.2f && VU2M_W() < 3.3f && (k ? txc_vuf.n == 1u : txc_vuf.wait == 1u), "case %u: still stepping, %.2f W", k, (double)VU2M_W());
        Pmr171TxCarrier_Abort(rx_tune);
        CHECK(txc_vuf_was.f == 0.0f, "case %u: kept while stepping: %f, %.2f W", k, (double)txc_vuf_was.f, (double)txc_vuf_was.w);
    }
    /* vu-2m-next: keyed at the top at the weak end and moved to the strong one: the factor is at the top there before the next reading */
    txc_vuf_was.f = 0.0f, pwr_step = 25;
    CHECK(Pmr171TxCarrier_Key(144010000u) == 0, "keyed at the weak end");
    for (unsigned i = 0; i < 200u; i++) VU2M_READ(0.55f * txc_vuc_w(vu_row(144010000u), ts.tx_power_factor));
    CHECK(txc_vuf.f == 0.0378f, "the last factor read: %f", (double)txc_vuf.f);
    /* vu-70-mend: far from where it was read, so lower than that top: a key-up's start there.  A near move goes to the top alone */
    CHECK(Pmr171TxCarrier_Move(147990000u) == 0 && txc_vuf.f == FIRST_AT(147990000u) && txc_vuf.f < txc_vuf_top(vu_row(146520000u), 147990000u) && ts.tx_power_factor == txc_vuf_out(txc_vuf.f, txc_vuf_amp), "moved: %f", (double)ts.tx_power_factor);
    for (unsigned i = 0; i < 200u; i++) VU2M_READ(0.55f * txc_vuf_gain(vu_row(147990000u), 147990000u) * txc_vuc_w(vu_row(147990000u), ts.tx_power_factor));
    CHECK(txc_vuf.f == txc_vuf_top(vu_row(146520000u), 147990000u) && !Pmr171TxCarrier_VuLow(), "and climbs to the top there: %f", (double)txc_vuf.f);
    Pmr171TxCarrier_Abort(rx_tune);
    txc_vuf_was.f = 0.0f;
    CHECK(Pmr171TxCarrier_Key(147500000u) == 0, "keyed at 147.5");
    for (unsigned i = 0; i < 200u; i++) VU2M_READ(0.55f * txc_vuc_w(vu_row(147500000u), ts.tx_power_factor));
    const float at_top = txc_vuf.f;
    CHECK(at_top == txc_vuf_top(vu_row(146520000u), 147500000u) && Pmr171TxCarrier_Move(147990000u) == 0 && txc_vuf.f == txc_vuf_top(vu_row(146520000u), 147990000u) && txc_vuf.f < at_top, "near: the top there, %f after %f", (double)txc_vuf.f, (double)at_top);
    Pmr171TxCarrier_Abort(rx_tune);
    txc_vuf_was.f = 0.0f;
    /* nor under the least watts, at the row's top */
    VU2M_FM(-1.0f);
    for (unsigned i = 0; i < 200u && txc_vuf.stuck < 5u; i++) VU2M_READ(0.45f * VU2M_W());
    CHECK(txc_vuf.stuck == 5u && txc_vuf.f == txc_vuf_top(vu_row(146520000u), 146520000u), "at the top under 2 W: %f, %u", (double)txc_vuf.f, txc_vuf.stuck);
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.f == 0.0f, "kept under the least: %f, %.2f W", (double)txc_vuf_was.f, (double)txc_vuf_was.w);
    /* the mark of a key-up that ended at 6 W outlives a speech one that was cut */
    VU2M_FM(-1.0f);
    VU2M_READ(6.0f);
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.bad == 1u, "6 W marked");
    ts.dmod_mode = DEMOD_USB;
    CHECK(Pmr171TxCarrier_Key(146520000u) == 0, "USB after it");
    tick_ms += 1000u;
    VU2M_READ(5.8f);
    CHECK(txc_vuf.cut, "cut");
    Pmr171TxCarrier_Abort(rx_tune);
    CHECK(txc_vuf_was.bad == 1u && Pmr171TxCarrier_VuFactor(147900000u, &pf) == 1 && pf < vu_row(146520000u)->f_start, "the mark lost: %u, %f", txc_vuf_was.bad, (double)pf);
    txc_vuf_was.f = 0.0f, pwr_step = 13, w_target = -1.0f;
    /* another variant has no row: nothing keys, no factor */
    var_a = 1, nev = 0;
    CHECK(Pmr171TxCarrier_VuFactor(146520000u, &pf) == 0 && Pmr171TxCarrier_Key(146520000u) == 1 && nev == 0u, "variant 1");
    var_a = 2;
#endif
    /* 70 cm: the BK4819's own FM alone, on both builds; HF has no such factor */
    for (unsigned m = 0; m < 8u; m++) {
        ts.dmod_mode = m < 6u ? mode[m] : DEMOD_FM, nev = 0;
        ts.flags2 = m == 6u ? FLAGS2_FM_MODE_DEVIATION_5KHZ : 0u, ts.tx_audio_source = m == 7u ? TX_AUDIO_DIG : TX_AUDIO_MIC;
        const unsigned r = Pmr171TxCarrier_Refused(446000000u);
        CHECK(r == (m == 0u ? 0u : m == 6u ? (unsigned)TXC_NK_VU_NARROW : m == 7u ? (unsigned)TXC_NK_VU_MIC : (unsigned)TXC_NK_VU), "70 cm, case %u: %x", m, r);
        CHECK(Pmr171TxCarrier_VuNo(446000000u) == (m == 0u ? 0u : m == 6u ? TXR_VU_NARROW : m == 7u ? TXR_VU_MIC : TXR_VU_MODE)
              && Pmr171TxCarrier_VuNo(146520000u) == 0u && Pmr171TxCarrier_VuNo(14200000u) == 0u, "70 cm, case %u: %u by name", m, Pmr171TxCarrier_VuNo(446000000u));
        CHECK(Pmr171TxCarrier_Key(446000000u) == (m != 0u) && (m == 0u) == (nev != 0u) && !txc_vuf_on, "70 cm, case %u: %u writes", m, nev);
        CHECK(Pmr171TxCarrier_VuFactor(446000000u, &pf) == 0 && Pmr171TxCarrier_VuFactor(14200000u, &pf) == 0, "no factor off 2 m");
        Pmr171TxCarrier_Abort(rx_tune);
    }
    /* vu-2m-fix: FM keyed on HF and moved to 2 m or 70 cm: 67, and the move refused; within HF, or in another mode, no 67 */
    ts.flags2 = 0;
    for (unsigned m = 0; m < 3u; m++) {
        ts.dmod_mode = m == 2u ? DEMOD_USB : DEMOD_FM, ts.tx_audio_source = m == 1u ? TX_AUDIO_DIG : TX_AUDIO_MIC;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && txc_keyed, "case %u: keyed on HF", m);
        CHECK(Pmr171TxCarrier_PathMoved(146520000u) == (m < 2u) && Pmr171TxCarrier_PathMoved(446000000u) == (m < 2u)
              && !Pmr171TxCarrier_PathMoved(14300000u) && !Pmr171TxCarrier_MoveRefused(14300000u), "case %u: 67 from HF: %d", m, Pmr171TxCarrier_PathMoved(146520000u));
        /* vu-last-mends: in every mode, onto 2 m and both ends of 70 cm; the 67 for FM alone, as above */
        CHECK(Pmr171TxCarrier_MoveRefused(146520000u) && Pmr171TxCarrier_MoveRefused(430010000u) && Pmr171TxCarrier_MoveRefused(446000000u) && !Pmr171TxCarrier_MoveRefused(14250000u), "case %u: onto V/UHF", m);
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(m ? 146520000u : 430010000u) == 1 && nev == 0u && Pmr171TxCarrier_MoveRefused(14250000u), "case %u: moved to V/UHF: %u writes", m, nev);
        Pmr171TxCarrier_Abort(rx_tune);
    }
    ts.flags2 = 0, ts.tx_audio_source = TX_AUDIO_MIC, ts.dmod_mode = DEMOD_USB;
    var_a = 1, var_b = 0, sw_vu = 0, least_w = 0.0f, pwr_step = step, pwr_now = 0;
}

/* vu-70-side: 70 cm's sounds.  Shut (this file as it ships, and test_vu2m): the BK4819's own narrow FM from the microphone, and each
 * other cause its own refusal, 70, 80, 81.  Ready (test_vu70g, test_vu70g2 with 2 m too): narrow FM the same, the rest by the IF path */
static void t_vu70(void)
{
    plan_v = EEPROMCAL_PLAN_ITU2;
    static const uint8_t mode[6] = { DEMOD_FM, DEMOD_CW, DEMOD_USB, DEMOD_LSB, DEMOD_AM, DEMOD_DIGI };
    static const uint32_t at[7] = { 430010000u, 431999990u, VU70_HZ_CHIP, 432010000u, 440000000u, 446000000u, 449990000u };
    const uint8_t step = pwr_step;
    for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
    var_a = 2, var_b = 6, sw_vu = 1, zero_if = 0, least_w = 3.0f, w_target = -1.0f, pwr_now = 0, pwr_step = 25;
    ts.iq_freq_mode = 2, ts.tune = 0, ts.fm_subaudible_tone_gen_select = 0;
    memset(&txc_vuf_was, 0, sizeof txc_vuf_was), memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70), memset(&txc_vul_70, 0, sizeof txc_vul_70);
    for (unsigned a = 0; a < 7u; a++)
        for (unsigned m = 0; m < 6u; m++)
            for (unsigned w = 0; w < 6u; w++) {     /* w: the width, and the sound: the microphone, USB, the computer's I and Q */
                const uint32_t hz = at[a];
                /* vu-last-mends: under VU70_HZ_CHIP narrow FM goes with the rest: by the IF path, or shut, 57 for every sound */
                const int low = hz < VU70_HZ_CHIP, mic = m == 0u && w == 0u, narrow = mic && !low;
                float pf = -1.0f;
                ts.dmod_mode = mode[m], ts.flags2 = w & 1u ? FLAGS2_FM_MODE_DEVIATION_5KHZ : 0u, ts.tx_audio_source = w / 2u == 2u ? TX_AUDIO_DIGIQ : w / 2u ? TX_AUDIO_DIG : TX_AUDIO_MIC;
                ts.tx_power_factor = 0.5f, nev = 0;
                CHECK(Pmr171TxCarrier_FmByChip(hz) == narrow && Pmr171TxCarrier_VuNarrow(hz) == mic, "%u Hz, mode %u, %u: narrow", (unsigned)hz, m, w);
#ifndef VU70_ON
                CHECK(Pmr171TxCarrier_VuNo(hz) == (narrow || low ? TXR_NONE : m != 0u ? TXR_VU_MODE : w >= 2u ? TXR_VU_MIC : TXR_VU_NARROW), "%u Hz, mode %u, %u: refused %u", (unsigned)hz, m, w, Pmr171TxCarrier_VuNo(hz));
                CHECK(Pmr171TxCarrier_VuIf(hz) == low && Pmr171TxCarrier_VuFactor(hz, &pf) == (low ? -1 : 0) && pf == -1.0f && (!low || !txc_vu_ready(vu_row(hz))), "%u Hz, mode %u, %u: the IF path", (unsigned)hz, m, w);
                CHECK(Pmr171TxCarrier_Key(hz) == !narrow && (narrow || (nev == 0u && !txc_keyed && ts.tx_power_factor == 0.5f)), "%u Hz, mode %u, %u: keyed", (unsigned)hz, m, w);
#else
                const int held = m != 0u || w >= 4u;
                CHECK(Pmr171TxCarrier_VuNo(hz) == TXR_NONE && Pmr171TxCarrier_VuIf(hz) == !narrow && Pmr171TxCarrier_VuFactor(hz, &pf) == !narrow, "%u Hz, mode %u, %u: the path", (unsigned)hz, m, w);
                CHECK(Pmr171TxCarrier_Key(hz) == 0 && txc_keyed && txc_vuf_on == !narrow && txc_vu_on == narrow && Pmr171TxCarrier_CurveOn() == (!narrow && held), "%u Hz, mode %u, %u: keyed", (unsigned)hz, m, w);
                if (!narrow) {
                    CHECK(bk_hz() == hz + if_hz && find(EV_BK, 0x36, 0xFFB8u, 0) >= 0 && find(EV_BK, 0x30, 0xC0FAu, 0) >= 0 && find(EV_BK, 0x30, 0xC1FEu, 0) < 0, "%u Hz, mode %u, %u: the IF path's words", (unsigned)hz, m, w);
                    CHECK(pf > 0.0f && fabsf(ts.tx_power_factor - pf) < 1e-6f && txc_vuf.held == held && txc_vuf.f <= txc_vuf_top(vu_row(hz), hz), "%u Hz, mode %u, %u: starts at %f", (unsigned)hz, m, w, (double)pf);
                }
#endif
                if (narrow)
                    CHECK(bk_hz() == hz && find(EV_BK, 0x36, 0xFF90u, 0) >= 0 && find(EV_BK, 0x30, 0xC1FEu, 0) >= 0 && find(EV_BK, 0x30, 0xC0FAu, 0) < 0 && txc_vu_on && ts.tx_power_factor == 0.5f, "%u Hz: narrow FM by the BK4819", (unsigned)hz);
                nev = 0;
                if (txc_keyed) {
                    unkey();
                    CHECK(evs[0].ev == EV_BK && evs[0].a == 0x30 && evs[0].v == 0u && !txc_keyed, "%u Hz, mode %u, %u: the carrier down first", (unsigned)hz, m, w);
                }
            }
    ts.tx_audio_source = TX_AUDIO_DIG, ts.dmod_mode = DEMOD_USB, ts.flags2 = 0;
    CHECK(Pmr171TxCarrier_NarrowFmByChip(446000000u) == 0, "a channel's narrow FM from USB sound");
    ts.tx_audio_source = TX_AUDIO_MIC;
    CHECK(Pmr171TxCarrier_NarrowFmByChip(446000000u) == 1, "a channel's narrow FM from the microphone, in USB now");
#ifdef VU70_ON
    /* the width turned while keyed: the path, and the unkey's order, stay the key-up's, both ways */
    static struct { int ev; unsigned a, v; } was[256];
    for (unsigned k = 0; k < 2u; k++) {
        unsigned n = 0;
        for (unsigned turned = 0; turned < 2u; turned++) {
            ts.dmod_mode = DEMOD_FM, ts.flags2 = k ? FLAGS2_FM_MODE_DEVIATION_5KHZ : 0u;
            CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "keyed");
            if (turned) ts.flags2 ^= FLAGS2_FM_MODE_DEVIATION_5KHZ;
            CHECK(Pmr171TxCarrier_VuNarrow(446000000u) == !k && Pmr171TxCarrier_VuIf(446000000u) == (int)k && !Pmr171TxCarrier_MoveRefused(446010000u), "width %u turned %u", k, turned);
            nev = 0;
            unkey();
            if (!turned) { n = nev; for (unsigned i = 0; i < n; i++) was[i].ev = evs[i].ev, was[i].a = evs[i].a, was[i].v = evs[i].v; }
            CHECK(nev == n, "the unkey's length");
            for (unsigned i = 0; i < n && i < nev; i++) CHECK(evs[i].ev == was[i].ev && evs[i].a == was[i].a && evs[i].v == was[i].v, "width %u: the unkey's step %u", k, i);
        }
    }
    CHECK(Pmr171TxCarrier_VuNarrow(446000000u) == 1, "and after it the setting's again");
    /* a keyed move over a stretch's edge: that row's curve and top, the factor down before the carrier moves; to 2 m or HF never */
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ;
    for (unsigned m = 0; m < 6u; m++) {
        ts.dmod_mode = mode[m];
        CHECK(Pmr171TxCarrier_Key(446100000u) == 0, "mode %u: keyed", m);
        txc_vuf.f = 0.2f;
        CHECK(Pmr171TxCarrier_MoveRefused(146520000u) && Pmr171TxCarrier_MoveRefused(14200000u) && Pmr171TxCarrier_PathMoved(14200000u) == (m == 0u) && Pmr171TxCarrier_PathMoved(146520000u) == (m == 0u), "mode %u: to 2 m, 67 for FM alone", m);
        CHECK(Pmr171TxCarrier_Move(445900000u) == 0 && txc_vuf.b == vu_row(445900000u) && txc_vuf.f <= txc_vuf_top(txc_vuf.b, 445900000u) && fabsf(ts.tx_power_factor - txc_vuf_out(txc_vuf.f, txc_vuf_amp)) < 1e-6f, "mode %u: to 445.9, %f", m, (double)txc_vuf.f);
        const float f = txc_vuf.f;
        const uint8_t live = txc_vue_live;
        CHECK(Pmr171TxCarrier_Move(446100000u) == 0 && txc_vuf.b == vu_row(446100000u) && txc_vuf.f == f && (m == 0u || txc_vue_live != live), "mode %u: and back, the factor kept, that curve's table", m);
        CHECK(Pmr171TxCarrier_Move(146520000u) == 1 && Pmr171TxCarrier_MoveRefused(446100000u), "mode %u: 2 m refused, then all of them", m);
        Pmr171TxCarrier_Abort(rx_tune);
    }
    /* vu-70-mend: over 500 kHz from where the factor was last read a steady carrier goes down to a key-up's start there; speech keeps its own */
#define FIRST_70(hz) txc_vuf_first(vu_row(hz), vuf_was(vu_row(hz)), (hz), HAL_GetTick(), txc_vuf_aim_w(vu_row(hz), (hz), vu_target_w(), 0), 0)
    for (unsigned k = 0; k < 3u; k++) {     /* at once; in two moves with nothing settled between; in two with it */
        ts.dmod_mode = DEMOD_FM;
        memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
        CHECK(Pmr171TxCarrier_Key(441000000u) == 0, "441");
        for (unsigned i = 0; i < 160u; i++) { const float w = 0.8f * txc_vuc_w(vu_row(441000000u), txc_vuf.f); tick_ms += 50u; Pmr171TxCarrier_Reading(w, w); }
        const float had = txc_vuf.f;
        const uint32_t to = k ? 440200000u : 430010000u;
        CHECK(had > 1.2f * FIRST_70(to), "settled: %f", (double)had);
        if (k) {
            CHECK(Pmr171TxCarrier_Move(440600000u) == 0 && txc_vuf.f == had, "near: kept");
            const float w = 0.8f * txc_vuc_w(vu_row(441000000u), had);
            for (unsigned i = 0; i < (k == 1u ? (txc_vuf_settle_ms(to) - 1u) / 50u : txc_vuf_settle_ms(to) / 50u + 1u); i++) { tick_ms += 50u; Pmr171TxCarrier_Reading(w, w); }
            CHECK(txc_vuf.f == had, "nothing to change");
        }
        nev = 0, wait_ms = 0;
        CHECK(Pmr171TxCarrier_Move(to) == 0 && txc_vuf.f == (k == 2u ? had : FIRST_70(to)) && ts.tx_power_factor == txc_vuf_out(txc_vuf.f, txc_vuf_amp), "case %u: %f after %f", k, (double)txc_vuf.f, (double)had);
        /* vu-watts: the factor down, two sound blocks (2 of 1500 a second), then the first write of the new frequency. sweep-fix: every
         * keyed move, near or far, is at no drive at all by then; the lowered factor is checked above */
        CHECK(wait_ms * 1500u >= 2000u && wait_ev == 0u && wait_f == 0.0f && nev > 2u && bk_hz() == to + if_hz, "case %u: %u ms after %u writes, at %f", k, (unsigned)wait_ms, wait_ev, (double)wait_f);
        CHECK(txc_read_hz == (k == 2u ? 440600000u : to), "case %u: the place read: %u", k, (unsigned)txc_read_hz);
        const float now = txc_vuf.f;
        CHECK(Pmr171TxCarrier_Move(to + 400000u) == 0 && txc_vuf.f == now, "case %u: near where it started over", k);
        Pmr171TxCarrier_Abort(rx_tune);
    }
    /* vu-watts: far over a stretch's edge: the start is the new place's own row's, never the old one's */
    static const uint32_t edge[4][2] = { { 446600000u, 445400000u }, { 445400000u, 446600000u }, { 449400000u, 449990000u }, { 449990000u, 449400000u } };
    for (unsigned k = 0; k < 4u; k++) {
        const uint32_t from = edge[k][0], to = edge[k][1];
        memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
        CHECK(Pmr171TxCarrier_Key(from) == 0 && vu_row(from) != vu_row(to), "%u", (unsigned)from);
        txc_vuf.f = 0.2f, ts.tx_power_factor = txc_vuf_out(0.2f, txc_vuf_amp), txc_read_hz = from - (to > from ? 600000u : 0u) + (to > from ? 0u : 600000u);
        const float old = txc_vuf_first(vu_row(from), &txc_vuf_was_70, to, HAL_GetTick(), txc_vuf_aim_w(vu_row(from), to, vu_target_w(), 0), 0);
        CHECK(fabsf(old / FIRST_70(to) - 1.0f) > 0.05f, "the two rows start apart: %f, %f", (double)old, (double)FIRST_70(to));
        CHECK(Pmr171TxCarrier_Move(to) == 0 && txc_vuf.f == FIRST_70(to) && txc_vuf.b == vu_row(to), "%u to %u: %f", (unsigned)from, (unsigned)to, (double)txc_vuf.f);
        Pmr171TxCarrier_Abort(rx_tune);
    }
    /* the place is the key-up's own, not the last one's */
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
    txc_read_hz = 430010000u;
    CHECK(Pmr171TxCarrier_Key(441000000u) == 0 && txc_read_hz == 441000000u, "441 again: %u", (unsigned)txc_read_hz);
    Pmr171TxCarrier_Abort(rx_tune);
    ts.dmod_mode = DEMOD_USB;
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
    CHECK(Pmr171TxCarrier_Key(441000000u) == 0, "441, USB");
    const float held_f = txc_vuf.f;
    CHECK(Pmr171TxCarrier_Move(430010000u) == 0 && txc_vuf.f == held_f && held_f <= txc_vuf_held_top(vu_row(430010000u), 430010000u), "speech: its own, safe there");
    Pmr171TxCarrier_Abort(rx_tune);
    memset(&txc_vul_70, 0, sizeof txc_vul_70);
    /* the 6 W stop, the wait after a step, too little power, and what it leaves the next one: 70 cm's own memory, 2 m's untouched */
    const txc_vuf_was_t two = txc_vuf_was;
    ts.dmod_mode = DEMOD_FM;
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
    CHECK(Pmr171TxCarrier_Key(430010000u) == 0, "430.010");
    float last = ts.tx_power_factor; uint32_t at_ms = tick_ms;
    for (unsigned i = 0; i < 160u; i++) {
        const float w = txc_vuc_w(vu_row(430010000u), txc_vuf.f);
        tick_ms += 50u; Pmr171TxCarrier_Reading(w, w);
        CHECK(ts.tx_power_factor <= last || tick_ms - at_ms >= txc_vuf_settle_ms(txc_key_hz), "up %u ms after a step", (unsigned)(tick_ms - at_ms));
        if (ts.tx_power_factor != last) last = ts.tx_power_factor, at_ms = tick_ms;
    }
    const float w = txc_vuc_w(vu_row(430010000u), txc_vuf.f);
    CHECK(w > 3.1f && w < 3.86f && !Pmr171TxCarrier_VuLow(), "settles at %.2f W", (double)w);
    unkey();
    CHECK(fabsf(txc_vuf_was_70.w - w) < 1e-3f && !txc_vuf_was_70.bad && memcmp(&two, &txc_vuf_was, sizeof two) == 0 && txc_vul_70.b == vu_row(430010000u), "kept, for 70 cm");
    CHECK(Pmr171TxCarrier_Key(430010000u) == 0, "again");
    tick_ms += 50u; Pmr171TxCarrier_Reading(3.0f, 6.0f);
    CHECK(ts.tx_power_factor == 0.0f && txc_vuf.capped, "6 W by the stop's: no drive");
    unkey();
    CHECK(txc_vuf_was_70.bad && memcmp(&two, &txc_vuf_was, sizeof two) == 0, "the next starts low, on 70 cm alone");
    float pf = 0.0f;
    CHECK(Pmr171TxCarrier_VuFactor(446000000u, &pf) == 1 && fabsf(pf - vu_row(446000000u)->f_start) < 1e-6f, "on another stretch by its own start: %f", (double)pf);
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70), memset(&txc_vul_70, 0, sizeof txc_vul_70);
    CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "446");
    unsigned n = 0;
    for (; n < 400u && !Pmr171TxCarrier_VuLow(); n++) { tick_ms += 50u; Pmr171TxCarrier_Reading(1.5f, 1.5f); }
    CHECK(Pmr171TxCarrier_VuLow() && ts.tx_power_factor == 0.0f, "1.5 W at the top: 79, after %u results", n);
    unkey();
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
#endif
    /* vu-70-mend: the BK4819's own FM: back to level 0 before the carrier moves far, and up again.  The watts by level, the second worked out (x1.81) */
    static const float w446[2] = { 2.13f, 3.86f }, w432[2] = { 4.85f, 8.78f };
    const unsigned l0 = (unsigned)txc_fm_pa36(0, 100, 6, 0) & 0xFFFFu, l1 = (unsigned)txc_fm_pa36(1, 100, 6, 0) & 0xFFFFu;
#define CHIP_UP(hz) do { CHECK(Pmr171TxCarrier_Key(hz) == 0 && txc_vu_on, "keyed"); \
        for (unsigned i = 0; i < 20u; i++) { tick_ms += 50u; Pmr171TxCarrier_Reading(w446[txc_vu.level], w446[txc_vu.level]); } \
        CHECK(txc_vu.level == 1u && txc_fmpl_36 == (int32_t)l1, "level %u", txc_vu.level); nev = 0; } while (0)
    ts.dmod_mode = DEMOD_FM, ts.flags2 = 0, ts.tx_audio_source = TX_AUDIO_MIC, pwr_step = 1;
    CHIP_UP(446000000u);
    CHECK(Pmr171TxCarrier_Move(446500000u) == 0 && txc_vu.level == 1u && find(EV_BK, 0x36, 0xFFFFFu, 0) < 0, "near: the level kept");
    CHECK(Pmr171TxCarrier_Move(446900000u) == 0 && txc_vu.level == 0u && find(EV_BK, 0x36, l0, 0) >= 0, "nothing read there: far from 446.000");
    Pmr171TxCarrier_Abort(rx_tune);
    CHIP_UP(446000000u);
    CHECK(Pmr171TxCarrier_Move(432010000u) == 0 && txc_vu.level == 0u && txc_fmpl_36 == (int32_t)l0, "to 432.010: level %u", txc_vu.level);
    const int down = find(EV_BK, 0x36, l0, 0);
    CHECK(down == 0 && find(EV_BK, 0x38, 0xFFFFFu, 0) > down, "level 0 before the carrier moves: %d", down);
    for (unsigned i = 0; i < 40u; i++) { tick_ms += 50u; CHECK(w432[txc_vu.level] < 6.0f, "%f W", (double)w432[txc_vu.level]); Pmr171TxCarrier_Reading(w432[txc_vu.level], w432[txc_vu.level]); }
    CHECK(Pmr171TxCarrier_Move(446000000u) == 0 && txc_vu.level == 0u, "back");
    for (unsigned i = 0; i < 20u; i++) { tick_ms += 50u; Pmr171TxCarrier_Reading(w446[txc_vu.level], w446[txc_vu.level]); }
    CHECK(txc_vu.level == 1u && !Pmr171TxCarrier_VuLow(), "and up again: level %u", txc_vu.level);
    nev = 0, busy_ms = 1u;                  /* level 0 not written: the carrier stays, and the caller unkeys */
    CHECK(!Pmr171TxCarrier_MoveRefused(432010000u) && Pmr171TxCarrier_Move(432010000u) == 1 && nev == 0u && txc_key_hz == 446000000u && Pmr171TxCarrier_MoveRefused(446010000u), "the write lost: %u writes", (unsigned)nev);
    busy_ms = 0;
    Pmr171TxCarrier_Abort(rx_tune);
    /* vu-watts: the rule at level 0 and that step down never written: 0x36 still has level 1, so a far move writes level 0 first */
    CHIP_UP(446000000u);
    busy_ms = 1u;
    Pmr171TxCarrier_Reading(6.5f, 6.5f);
    busy_ms = 0;
    CHECK(txc_vu.level == 0u && txc_vu.capped && txc_fmpl_36 == (int32_t)l1 && nev == 0u, "the step down lost: level %u", txc_vu.level);
    CHECK(Pmr171TxCarrier_Move(432010000u) == 0 && find(EV_BK, 0x36, l0, 0) == 0 && find(EV_BK, 0x38, 0xFFFFFu, 0) > 0 && txc_fmpl_36 == (int32_t)l0, "written before the carrier moves");
    Pmr171TxCarrier_Abort(rx_tune);
    /* vu-last-mends: under VU70_HZ_CHIP narrow FM is another path's, or nobody's: a keyed move there or back ends it, 67, nothing written */
    CHIP_UP(446000000u);
    CHECK(Pmr171TxCarrier_PathMoved(430010000u) && Pmr171TxCarrier_PathMoved(VU70_HZ_CHIP - 10u) && !Pmr171TxCarrier_PathMoved(VU70_HZ_CHIP) && Pmr171TxCarrier_MoveRefused(430010000u), "67 under the edge");
    CHECK(Pmr171TxCarrier_Move(430010000u) == 1 && nev == 0u && Pmr171TxCarrier_MoveRefused(446010000u), "refused: %u writes", (unsigned)nev);
    Pmr171TxCarrier_Abort(rx_tune);
#ifdef VU70_ON
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
    CHECK(Pmr171TxCarrier_Key(431500000u) == 0 && txc_vuf_on && !txc_vuf.held && txc_vuf.b == vu_row(431500000u) && Pmr171TxCarrier_PathMoved(446000000u) && !Pmr171TxCarrier_PathMoved(430010000u), "narrow FM by the IF path");
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ;      /* turned wide while keyed: the key-up's width stays, so 67 over the edge still */
    CHECK(Pmr171TxCarrier_VuNarrow(431500000u) == 1 && Pmr171TxCarrier_PathMoved(433000000u), "the width held");
    ts.flags2 = 0;
    for (unsigned i = 0; i < 160u; i++) { const float w = txc_vuc_w(vu_row(431500000u), txc_vuf.f); CHECK(w < 5.0f, "%f W", (double)w); tick_ms += 50u; Pmr171TxCarrier_Reading(w, w); }
    CHECK(!Pmr171TxCarrier_VuLow() && txc_vuc_w(vu_row(431500000u), txc_vuf.f) > 2.99f, "and settles: low %d, %f W at %f", Pmr171TxCarrier_VuLow(), (double)txc_vuc_w(vu_row(431500000u), txc_vuf.f), (double)txc_vuf.f);
    Pmr171TxCarrier_Abort(rx_tune);
    memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70), memset(&txc_vul_70, 0, sizeof txc_vul_70);
#endif
    /* and HF's far move never writes 0x36: FM by the BK4819 on 10 and 6 m, and SSB */
    static const struct { uint32_t key, to; uint8_t mode; } hf[3] = { { 28100000u, 29600000u, DEMOD_FM }, { 50100000u, 53000000u, DEMOD_FM }, { 50100000u, 53000000u, DEMOD_USB } };
    for (unsigned k = 0; k < 3u; k++) {
        ts.dmod_mode = hf[k].mode;
        CHECK(Pmr171TxCarrier_Key(hf[k].key) == 0 && !txc_vu_on, "HF %u: keyed", k);
        nev = 0, wait_ms = 0, txc_fmpl_36 = (int32_t)l1;    /* 0x36 at more than level 0 */
        CHECK(Pmr171TxCarrier_Move(hf[k].to) == 0 && find(EV_BK, 0x36, 0xFFFFFu, 0) < 0 && find(EV_BK, 0x38, 0xFFFFFu, 0) >= 0, "HF %u: 0x36 written", k);
        Pmr171TxCarrier_Abort(rx_tune);
    }
    ts.flags2 = 0, ts.tx_audio_source = TX_AUDIO_MIC, ts.dmod_mode = DEMOD_USB;
    var_a = 1, var_b = 0, sw_vu = 0, least_w = 0.0f, pwr_step = step, pwr_now = 0;
}

/* vu-watts: 2 m and 70 cm in watts: the stops, what a figure gives, and what the drive rules aim at for one */
static void t_vuwatts(void)
{
    plan_v = EEPROMCAL_PLAN_ITU2;
    const uint8_t mode = ts.dmod_mode, step = pwr_step, a = var_a, b = var_b;
    var_a = 2, var_b = 6, ts.dmod_mode = DEMOD_FM, ts.flags2 = 0, ts.tx_audio_source = TX_AUDIO_MIC;
    least_w = 0.0f;
    CHECK(Pmr171TxCarrier_VuBand(446000000u) == -1 && Pmr171TxCarrier_VuStop(446000000u, -1, 0, 1) == 0u && Pmr171TxCarrier_VuFit(446000000u, 1, 50) == 0u, "not keyed there: no watts");
    least_w = 3.0f;
    CHECK(Pmr171TxCarrier_VuBand(446000000u) == TXC_VU_70 && Pmr171TxCarrier_VuBand(146520000u) == TXC_VU_2M && Pmr171TxCarrier_VuBand(14200000u) == -1, "the bands");
    /* 70 cm by the BK4819's own FM: one power everywhere: the first level at 3 W or more where they were read, else the top */
    static const struct { uint32_t hz; uint16_t dw; } chip[8] = { { 446000000u, 39u }, { 446400000u, 39u }, { 432010000u, 50u }, { 435000000u, 48u }, { 438000000u, 50u }, { 440000000u, 35u }, { 442000000u, 50u }, { 449990000u, 50u } };
    for (unsigned k = 0; k < 8u; k++) {
        const uint32_t hz = chip[k].hz;
        CHECK(Pmr171TxCarrier_VuStop(hz, 1, 0, 1) == chip[k].dw && Pmr171TxCarrier_VuStop(hz, 1, chip[k].dw, 1) == 0u && Pmr171TxCarrier_VuStop(hz, 1, chip[k].dw, -1) == 0u
              && Pmr171TxCarrier_VuStop(hz, -1, 0xFFFFu, -1) == chip[k].dw, "chip %u: %u", k, Pmr171TxCarrier_VuStop(hz, 1, 0, 1));
        CHECK(Pmr171TxCarrier_VuFit(hz, 1, 200u) == chip[k].dw && Pmr171TxCarrier_VuFit(hz, 1, 10u) == chip[k].dw && Pmr171TxCarrier_VuFit(hz, 1, chip[k].dw) == chip[k].dw, "chip %u: what it gives", k);
    }
    /* each band's top, under the 6 W limit; none without a row */
    for (unsigned k = 0; k < 2u; k++) {
        const float top = txc_vu_top_w(txc_vu_row(6, 2, k ? 446000000u : 146520000u, 1));
        CHECK(top == 5.0f && top <= TXC_VU_TOP_W && top < TXC_VU_CAP_W, "band %u: the top %f", k, (double)top);
    }
    CHECK(txc_vu_top_w(NULL) == 0.0f, "no row");
#ifdef VU2M_ON
    /* 2 m by the I/Q factor: 2 W to what the rule aims at, by 0.5 W */
    static const uint16_t up[5] = { 20u, 25u, 30u, 35u, 0u };
    uint16_t dw = 0;
    for (unsigned k = 0; k < 5u; k++) { dw = Pmr171TxCarrier_VuStop(146520000u, -1, dw, 1); CHECK(dw == up[k], "stop %u: %u", k, dw); }
    for (unsigned k = 3u; k-- > 0u;) CHECK(Pmr171TxCarrier_VuStop(146520000u, -1, up[k + 1u], -1) == up[k], "down to %u", up[k]);
    CHECK(Pmr171TxCarrier_VuStop(146520000u, -1, 20u, -1) == 0u && Pmr171TxCarrier_VuStop(146520000u, -1, 200u, -1) == 35u && Pmr171TxCarrier_VuStop(146520000u, -1, 27u, 1) == 30u && Pmr171TxCarrier_VuStop(146520000u, -1, 27u, -1) == 25u, "the ends, and between stops");
    CHECK(Pmr171TxCarrier_VuFit(146520000u, -1, 200u) == 35u && Pmr171TxCarrier_VuFit(146520000u, -1, 10u) == 20u && Pmr171TxCarrier_VuFit(146520000u, -1, 27u) == 27u, "what a figure gives");
    /* never more than asked: the start under it, no step at more than a tenth over it by the meter, at three supplies and both ends */
    static const uint32_t at[3] = { 144010000u, 146520000u, 147990000u };
    static const float volts[3] = { 0.85f, 1.0f, 1.23f };
    sw_vu = 1, least_w = 2.0f, pwr_step = 25;           /* the step beside HF's watts says nothing here */
    for (unsigned k = 0; k < 4u; k++)
        for (unsigned h = 0; h < 9u; h++) {
            const uint32_t hz = at[h % 3u];
            const float ask = (float)up[k] / 10.0f;
            vu_dw_set = up[k], txc_vuf_was.f = 0.0f, memset(&txc_vul, 0, sizeof txc_vul);
            CHECK(Pmr171TxCarrier_Key(hz) == 0, "keyed at %.1f W", (double)ask);
            CHECK(txc_vuf.aim_w <= ask + 1e-4f, "aims at %f of %f", (double)txc_vuf.aim_w, (double)ask);
            float w = 0.0f;
            for (unsigned i = 0; i < 200u; i++) {
                w = volts[h / 3u] * txc_vuf_gain(vu_row(hz), hz) * txc_vuc_w(vu_row(hz), txc_vuf.f);
                tick_ms += 50u;
                Pmr171TxCarrier_Reading(w, w);
            }
            CHECK(w <= ask * TXC_VU_DOWN + 1e-3f && w > 0.7f * ask, "%.1f W asked at %u: %.2f", (double)ask, (unsigned)hz, (double)w);
            Pmr171TxCarrier_Abort(rx_tune);
        }
    txc_vuf_was.f = 0.0f, memset(&txc_vul, 0, sizeof txc_vul);
    sw_vu = 0, least_w = 3.0f;
#endif
    /* the figure, not the step; at most the top; a protection's hold wins over it, whatever HF's step is */
    vu_dw_set = 35u, pwr_step = 1;
    CHECK(vu_target_at(446000000u) == 3.5f && vu_target_at(14200000u) == txc_vu_target_w(1), "the figure on V/UHF alone: %f", (double)vu_target_at(446000000u));
    vu_dw_set = 200u;
    CHECK(vu_target_at(446000000u) == 5.0f, "20 W asked: the band's top");
    cap_step = 5u;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(5), "a cap");
    cap_step = 0, held_level = PMR171_POWER_STEPS - 7u;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(7), "the heat's hold");
    held_level = 0, vu_dw_set = 0, pwr_step = 14;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(14), "in steps: as before");
    /* vu-watts-2: a set under the least is the least before any mode's rule, watts or a step; a protection's limit still goes under it */
    pwr_step = 9;
    CHECK(txc_vu_target_w(9) < 3.0f && vu_target_at(446000000u) == 3.0f, "a step under the least");
    vu_dw_set = 10u;
    CHECK(vu_target_at(446000000u) == 3.0f && vu_target_at(146520000u) == vu_row(146520000u)->least_w, "1 W asked: the least");
    cap_step = 2u;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(2), "a cap under the least");
    cap_step = 25u, vu_dw_set = 35u;
    CHECK(vu_target_at(446000000u) == 3.5f, "a cap over the figure never raises it");
    cap_step = 0, vu_dw_set = 0;
    /* vu-watts-3: in steps a protection's level comes in the place of the step set, and is never raised to the least; a tune's own step is */
    ts.dmod_mode = DEMOD_USB, pwr_step = 1, held_level = PMR171_POWER_STEPS - 1u;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(1), "the heat's hold in steps: %f", (double)vu_target_at(446000000u));
    held_level = 0, pwr_step = 10, cap_step = 10u;
    CHECK(vu_target_at(446000000u) == txc_vu_target_w(10), "a step-down in steps: %f", (double)vu_target_at(446000000u));
    cap_step = 0;
    CHECK(vu_target_at(446000000u) == 3.0f, "the same step, the user's: the least");
    tune_own = true, pwr_step = 1, cap_step = 1u;
    CHECK(vu_target_at(446000000u) == 3.0f && Pmr171TxCarrier_VuUnder(446000000u) == 0, "a TUNE on step 1: the step is the user.s, so the least");
    tune_own = false, cap_step = 0;
    ts.dmod_mode = DEMOD_FM;
    /* the user's limit under what goes out there: never gone over, and the refusal says both figures */
    static const struct { uint32_t hz; uint8_t lim; const char *says; } lims[] = {
        { 438000000u, 1u, "TX off: watt limit 1W, needs 3W" }, { 438000000u, 2u, "TX off: watt limit 2W, needs 3W" }, { 438000000u, 3u, NULL },    /* not read there: the band's least */
        { 435000000u, 4u, "TX off: watt limit 4W, needs 5W" }, { 435000000u, 5u, NULL }, { 440000000u, 3u, "TX off: watt limit 3W, needs 4W" }, { 440000000u, 4u, NULL },
        { 442000000u, 2u, "TX off: watt limit 2W, needs 3W" }, { 442000000u, 3u, NULL }, { 449990000u, 2u, "TX off: watt limit 2W, needs 3W" },
        { 446000000u, 3u, "TX off: watt limit 3W, needs 4W" }, { 446000000u, 4u, NULL },      /* the BK4819's lowest level there */
        { 430010000u, 2u, "TX off: watt limit 2W, needs 3W" }, { 430010000u, 3u, NULL },     /* by the IF path: its least, not the BK4819's 5.45 W */
        { 14200000u, 1u, NULL }, { 438000000u, 0u, NULL } };
    for (unsigned k = 0; k < sizeof lims / sizeof lims[0]; k++)
        for (unsigned by = 0; by < 2u; by++) {
            watt_lim = lims[k].lim, vu_dw_set = by ? 0u : watt_lim ? watt_lim * 10u : 35u;
            const uint8_t no = Pmr171TxCarrier_VuNo(lims[k].hz);
            CHECK(no == (lims[k].says ? TXR_VU_WATT : TXR_NONE) && (!lims[k].says || strcmp(txr_text(TXR_VU_WATT), lims[k].says) == 0), "limit %u at %u: %u, %s", watt_lim, (unsigned)lims[k].hz, no, txr_text(TXR_VU_WATT));
            /* vu-70fm-rest: the limit is the user's, so it is said first; then a region, then the rest, on V/UHF alone */
            if (lims[k].says == NULL) {
                const int vu = lims[k].hz > 300000000u, by_if = lims[k].hz < VU70_HZ_CHIP;
                rested = 0;
                CHECK(Pmr171TxCarrier_VuNo(lims[k].hz) == (vu ? TXR_VU_REST : TXR_NONE), "no rest read at %u: %u", (unsigned)lims[k].hz, Pmr171TxCarrier_VuNo(lims[k].hz));
                plan_v = EEPROMCAL_PLAN_ALL;
                CHECK(Pmr171TxCarrier_VuNo(lims[k].hz) == (!vu ? TXR_NONE : by_if ? TXR_VU_REST : TXR_NO_REGION), "nor a region picked at %u: %u", (unsigned)lims[k].hz, Pmr171TxCarrier_VuNo(lims[k].hz));
                const float open = least_w;
                least_w = 0.0f;
                CHECK(Pmr171TxCarrier_VuNo(lims[k].hz) == TXR_NONE, "a shut band asks for neither at %u", (unsigned)lims[k].hz);
                least_w = open, rested = 1, plan_v = EEPROMCAL_PLAN_ITU2;
            }
            CHECK(Pmr171TxCarrier_VuUnder(lims[k].hz) == (lims[k].says != NULL) && Pmr171TxCarrier_VuHeld(lims[k].hz) == 0, "and to the words");
            if (watt_lim != 0u && !by && lims[k].hz > 300000000u)
                CHECK(vu_target_at(lims[k].hz) <= (float)watt_lim, "%u W: aims at %f", watt_lim, (double)vu_target_at(lims[k].hz));
        }
    watt_lim = 0;
    /* a hold under it: the key-up waits, by the protection's own reason; at it or over, it goes on */
    for (unsigned by = 0; by < 2u; by++) {
        vu_dw_set = by ? 0u : 35u;
        held_level = PMR171_POWER_STEPS - 12u;
        CHECK(txc_vu_target_w(12) < 3.0f && Pmr171TxCarrier_VuHeld(438000000u) == 77 && Pmr171TxCarrier_VuNo(438000000u) == 0u && Pmr171TxCarrier_VuHeld(14200000u) == 0, "held to step 12");
        held_level = PMR171_POWER_STEPS - 13u;
        CHECK(txc_vu_target_w(13) == 3.0f && Pmr171TxCarrier_VuHeld(438000000u) == 0 && Pmr171TxCarrier_VuHeld(440000000u) == 77 && Pmr171TxCarrier_VuHeld(446000000u) == 77, "held to step 13: 3 W");
    }
    held_level = 0;
    /* keyed: the hold or a lower limit comes: a steady carrier ends, never raised */
    for (unsigned k = 0; k < 3u; k++) {
        sw_vu = 1, least_w = 3.0f, vu_dw_set = k == 2u ? 0u : 35u, pwr_step = 20;
        CHECK(Pmr171TxCarrier_Key(440000000u) == 0 && txc_vu_on, "keyed");
        for (unsigned i = 0; i < 4u; i++) { tick_ms += 50u; Pmr171TxCarrier_Reading(3.3f, 3.3f); }
        CHECK(!Pmr171TxCarrier_VuLow(), "goes on");
        if (k == 1u) watt_lim = 2u; else held_level = PMR171_POWER_STEPS - 10u;
        tick_ms += 50u, Pmr171TxCarrier_Reading(3.3f, 3.3f);
        CHECK(Pmr171TxCarrier_VuLow() && txc_vu.level == 0u, "case %u: ends", k);
        Pmr171TxCarrier_Abort(rx_tune);
        held_level = 0, watt_lim = 0, sw_vu = 0;
    }
    vu_dw_set = 0, memset(&txc_vu_was, 0, sizeof txc_vu_was);
    /* what the words say of a figure */
    const uint16_t dw0[3] = { 10u, 40u, 50u };
    for (unsigned k = 0; k < 3u; k++) {
        const uint16_t aim = dw0[k] < 30u ? 30u : dw0[k];
        memset(&txc_vu_was, 0, sizeof txc_vu_was);
        pmr171_vu_gives_t g = Pmr171TxCarrier_VuGives(438000000u, -1, dw0[k]);
        CHECK(g.low == 30u && g.dw == 50u && g.aim == aim && !g.raised, "%u: not read there: 3 to 5 W", dw0[k]);
        /* a key-up there: its reading, for the same aim, near there, in the same sound */
        sw_vu = 1, least_w = 3.0f, vu_dw_set = dw0[k];
        CHECK(Pmr171TxCarrier_Key(438000000u) == 0 && txc_vu_on, "keyed");
        for (unsigned i = 0; i < 5u; i++) { tick_ms += 50u; Pmr171TxCarrier_Reading(4.3f, 4.3f); }
        Pmr171TxCarrier_Abort(rx_tune);
        g = Pmr171TxCarrier_VuGives(438000000u, -1, dw0[k]);
        CHECK(g.low == 0u && g.dw == 43u && g.aim == aim && g.raised == (dw0[k] < 30u), "%u: read: %u, from %u", dw0[k], g.dw, g.low);
        CHECK(Pmr171TxCarrier_VuGives(438000000u, -1, 35u).low == 30u && Pmr171TxCarrier_VuGives(439000000u, -1, dw0[k]).low == 30u && Pmr171TxCarrier_VuGives(438000000u, 1, dw0[k]).low == 30u, "another figure, another place, a channel's row");
        txc_vu_was.f = 0.1f;
        CHECK(Pmr171TxCarrier_VuGives(438000000u, -1, dw0[k]).low == 30u, "read by the other path");
        sw_vu = 0, vu_dw_set = 0;
    }
    memset(&txc_vu_was, 0, sizeof txc_vu_was);
    {
        const pmr171_vu_gives_t g = Pmr171TxCarrier_VuGives(446000000u, -1, 20u), h = Pmr171TxCarrier_VuGives(446000000u, 1, 50u), e = Pmr171TxCarrier_VuGives(432010000u, -1, 50u), z = Pmr171TxCarrier_VuGives(14200000u, -1, 50u);
        CHECK(g.dw == 39u && g.low == 0u && g.raised && g.aim == 39u && h.dw == 39u && !h.raised && e.dw == 50u && e.low == 30u && z.dw == 0u && z.low == 0u, "read near there: one power");
        const uint16_t top = Pmr171TxCarrier_VuFit(430010000u, -1, 0xFFFFu);     /* the IF path's there, narrow FM too; none while its row is shut */
        CHECK(txc_vu_ready(vu_row(430010000u)) ? top >= 30u && top <= 35u && top == Pmr171TxCarrier_VuFit(430010000u, 0, 0xFFFFu) : top == 0u, "430.010: %u", top);
    }
    /* a channel's own width, not the sound now: narrow FM's row and the rest's */
    if (txc_vu_row(6, 2, 440000000u, 0) != txc_vu_row(6, 2, 440000000u, 1)) {
        CHECK(ts.dmod_mode == DEMOD_FM && Pmr171TxCarrier_VuStop(440000000u, 1, 0, 1) == 35u && Pmr171TxCarrier_VuStop(440000000u, 0, 0, 1) == 30u, "narrow and wide: %u, %u", Pmr171TxCarrier_VuStop(440000000u, 1, 0, 1), Pmr171TxCarrier_VuStop(440000000u, 0, 0, 1));
        ts.dmod_mode = DEMOD_USB;
        CHECK(Pmr171TxCarrier_VuStop(440000000u, 1, 0, 1) == 35u && Pmr171TxCarrier_VuStop(440000000u, -1, 0, 1) == 30u, "a narrow channel looked at from SSB");
        ts.dmod_mode = DEMOD_FM;
    }
#if TXC_VU_2M_READY && TXC_VU_70_IF_READY     /* test_vu70g2 */
    /* a key-up aims by its own band's figure, not the last keyed one's, both ways, FM and speech */
    static const uint8_t modes[2] = { DEMOD_FM, DEMOD_USB };
    sw_vu = 1, least_w = 2.0f, vu_dw_set = 25u, vu_dw_70 = 35u, ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ;
    for (unsigned k = 0; k < 2u; k++) {
        ts.dmod_mode = modes[k];
        for (unsigned i = 0; i < 4u; i++) {
            const uint32_t hz = i % 2u ? 446000000u : 146520000u;
            float before = 0.0f;                /* what the radio's own power sum is given before the key-up, the other band keyed last */
            CHECK(txc_key_hz != hz && Pmr171TxCarrier_VuFactor(hz, &before) == 1, "the factor asked at %u", (unsigned)hz);
            CHECK(Pmr171TxCarrier_Key(hz) == 0 && txc_vuf_on, "keyed at %u", (unsigned)hz);
            CHECK(before == ts.tx_power_factor, "%u in mode %u: %f before the key-up, %f in it", (unsigned)hz, k, (double)before, (double)ts.tx_power_factor);
            const float want = txc_vuf_aim_w(vu_row(hz), hz, i % 2u ? 3.5f : 2.5f, (int)k);
            CHECK(txc_vuf.aim_w == want && fabsf(txc_vuf_aim_w(vu_row(hz), hz, i % 2u ? 2.5f : 3.5f, (int)k) - want) > 0.1f, "%u in mode %u aims at %f, not %f", (unsigned)hz, k, (double)txc_vuf.aim_w, (double)want);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        /* and 1 W set: the least in both */
        vu_dw_set = vu_dw_70 = 10u;
        for (unsigned i = 0; i < 2u; i++) {
            const uint32_t hz = i ? 446000000u : 146520000u;
            CHECK(Pmr171TxCarrier_Key(hz) == 0 && txc_vuf.aim_w == txc_vuf_aim_w(vu_row(hz), hz, vu_row(hz)->least_w, 0), "1 W in mode %u at %u: %f", k, (unsigned)hz, (double)txc_vuf.aim_w);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        vu_dw_set = 25u, vu_dw_70 = 35u;
    }
    sw_vu = 0, vu_dw_set = vu_dw_70 = 0, ts.flags2 = 0, memset(&txc_vuf_was, 0, sizeof txc_vuf_was), memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
    memset(&txc_vu_was, 0, sizeof txc_vu_was);
#endif
#if TXC_VU_2M_READY && TXC_VU_70_IF_READY     /* vu-watts-3, test_vu70g2 */
    /* 449.990 MHz: the drive's top is under the least: speech says what goes out; a steady carrier asks for the least still */
    sw_vu = 1, least_w = 3.0f, ts.dmod_mode = DEMOD_USB, vu_dw_set = 30u;
    {
        const float most = txc_vuf_aim_w(vu_row(449990000u), 449990000u, 5.0f, 1);
        const uint16_t says = (uint16_t)(most * 10.0f + 0.5f);
        const pmr171_vu_gives_t g = Pmr171TxCarrier_VuGives(449990000u, -1, 30u), u = Pmr171TxCarrier_VuGives(449990000u, -1, 20u);
        int raised;
        CHECK(most < 2.95f && most > 2.0f && g.dw == says && g.aim == says && g.low == 0u && !g.raised && u.dw == says && u.raised, "speech at 449.990: %u of %f", g.dw, (double)most);
        CHECK(Pmr171TxCarrier_VuFit(449990000u, -1, 0xFFFFu) == says && Pmr171TxCarrier_VuGives(449990000u, 2, 30u).dw == says && Pmr171TxCarrier_VuGives(449990000u, 0, 30u).dw == 30u
              && Pmr171TxCarrier_VuGives(446000000u, -1, 30u).dw == 30u && Pmr171TxCarrier_VuGives(146520000u, -1, 20u).dw == 20u, "a channel in speech, one in wide FM; elsewhere as set");
        CHECK(Pmr171TxCarrier_VuW(449990000u, 25, &raised) == (float)says / 10.0f && !raised && Pmr171TxCarrier_VuW(449990000u, 5, &raised) == (float)says / 10.0f && raised, "by step");
        CHECK(txc_vu_target_w(12) > most && txc_vu_target_w(12) < 3.0f && Pmr171TxCarrier_VuW(449990000u, 12, &raised) == (float)says / 10.0f && !raised, "step 12 asks for more than goes out: not MIN");
        CHECK(Pmr171TxCarrier_Key(449990000u) == 0 && txc_vuf.aim_w == most, "and it is what the key-up aims at: %f", (double)txc_vuf.aim_w);
        Pmr171TxCarrier_Abort(rx_tune);
        ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ, ts.dmod_mode = DEMOD_FM;
        CHECK(Pmr171TxCarrier_VuGives(449990000u, -1, 30u).dw == 30u, "wide FM");
    }
    /* a hold in the key-up: wide FM ends, speech goes down with it; a limit set lower the same */
    for (unsigned k = 0; k < 4u; k++) {
        vu_dw_set = 35u, ts.dmod_mode = k & 1u ? DEMOD_USB : DEMOD_FM;
        CHECK(Pmr171TxCarrier_Key(440000000u) == 0 && txc_vuf_on && !Pmr171TxCarrier_VuLow() && ts.tx_power_factor > 0.0f, "keyed");
        const float f0 = ts.tx_power_factor;
        tick_ms += 200u, Pmr171TxCarrier_Reading(1.0f, 1.0f);
        if (k < 2u) held_level = PMR171_POWER_STEPS - 10u; else watt_lim = 2u;
        tick_ms += 200u, Pmr171TxCarrier_Reading(1.0f, 1.0f);
        if (k & 1u) CHECK(!Pmr171TxCarrier_VuLow() && txc_vuf.aim_w == (k < 2u ? txc_vu_target_w(10) : 2.0f) && ts.tx_power_factor > 0.0f && ts.tx_power_factor < f0, "case %u: speech under it, %f W", k, (double)txc_vuf.aim_w);
        else CHECK(Pmr171TxCarrier_VuLow() && ts.tx_power_factor == 0.0f, "case %u: wide FM ends", k);
        Pmr171TxCarrier_Abort(rx_tune);
        held_level = 0, watt_lim = 0;
    }
    sw_vu = 0, vu_dw_set = 0, ts.flags2 = 0, memset(&txc_vuf_was, 0, sizeof txc_vuf_was), memset(&txc_vuf_was_70, 0, sizeof txc_vuf_was_70);
#endif
    var_a = a, var_b = b, least_w = 0.0f, pwr_step = step, ts.dmod_mode = mode;
}

int main(void)
{
    t_vu70();
    t_vuwatts();
#ifdef VU70_ON
    printf("vu 70 glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
#endif
    t_vu2m();
#ifdef VU2M_ON
    printf("vu 2 m: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
#endif
    t_path();
    t_rxcode();
    t_cw_tx();
    t_lineout();
    /* tx-review-5 finding 1: the exciter's mirror not known on any board (the model table): SSB
     * refused at every translation, AM and FM refused when translated, AM at zero translation keys
     * with CLK2 = 4 x IF and the BK4819 at dial + IF; the TX DSP's sideband is left as UHSDR's */
    for (int32_t m = 0; m <= 4; m++)
    {
        ts.dmod_mode = DEMOD_USB;
        ts.iq_freq_mode = m;
        nev = 0;
        CHECK(Pmr171TxCarrier_Refused(14200000u) == (unsigned)TXC_NK_IQ && Pmr171TxCarrier_Key(14200000u) == 1
              && nev == 0, "USB, iq mode %d: refused, nothing written", (int)m);
        ts.dmod_mode = DEMOD_AM;
        CHECK((Pmr171TxCarrier_Refused(14200000u) == 0u) == (m == 0), "AM, iq mode %d: %s", (int)m, m ? "refused" : "may key");
    }
    {
        txc_in_t in;
        si5351_plan_t p;
        uint32_t out = 0;
        ts.dmod_mode = DEMOD_AM;
        ts.iq_freq_mode = 0;
        nev = 0;
        CHECK(txc_fill(&in, 14200000u) && in.iq_path == TXC_IQ_NK && in.si_offset_hz == 0, "AM: not known, no offset");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && !Pmr171TxCarrier_InvertSb(), "AM at zero translation: keys, sideband as UHSDR's");
        CHECK(in.tx_if_hz == if_hz, "the imported TX IF filled");   /* txif-import */
        CHECK(si5351_tx_plan(SI5351_CLK0_HZ, if_hz, 0, &p, &out) == 0 && plan_eq(&p, &txc_seq.si)
              && bk_hz() == 14200000u + if_hz && bk_hz() - out / 4u == 14200000u, "AM: the carrier on the dial, at the imported IF");
        unkey();
    }
    {
        txc_in_t in;
        ts.iq_freq_mode = 4;
        zero_if = 1;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == 0, "zero IF: no offset");
        zero_if = 0;
        ts.dmod_mode = DEMOD_CW;
        CHECK(txc_fill(&in, 14200000u) && in.si_offset_hz == (in.iq_path == TXC_IQ_MIRROR ? 12000 : -12000),
              "cw-fix: CW: CLK2's offset as FM's (%ld)", (long)in.si_offset_hz);
        {   /* fix-130-3: on the PMR-171 (A 2, model 6, plain) CW keys translated and is refused with translation off */
            const uint8_t sa = var_a, sb = var_b;
            var_a = 2; var_b = 6;
            ts.iq_freq_mode = 0;
            CHECK(Pmr171TxCarrier_Refused(14200000u) == (unsigned)TXC_NK_IQ, "fix-130-3: CW with translation off refused");
            ts.iq_freq_mode = 4;
            CHECK(Pmr171TxCarrier_Refused(14200000u) == 0u, "fix-130-3: CW translated may key (%u)", Pmr171TxCarrier_Refused(14200000u));
            var_a = sa; var_b = sb;
        }
        ts.dmod_mode = DEMOD_AM;
        ts.iq_freq_mode = 0;
    }
    /* finding 5: a keyed move rewrites the Si5351 TX state and 0x38/0x39; none unkeyed or unmoved */
    {
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key 14.2");
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14200000u) == 0 && nev == 0, "no move: nothing written");
        CHECK(Pmr171TxCarrier_Move(14250000u) == 0, "move to 14.25");
        const int i38 = find(EV_BK, 0x38, 0xFFFFFu, 0);
        CHECK(count(EV_SI) == txc_seq.si.n && txc_seq.si.n > 0 && evs[1].ev == EV_SI && i38 > 0
              && find(EV_SI, 0xFFFFu, 0xFFFFFu, (unsigned)i38) < 0, "move: the Si5351 first, then 0x38/0x39");
        /* sweep-fix: the carrier off first, the words, then the stock's transmit-on, its last write the carrier on */
        CHECK(find(EV_BK, 0x30, 0, 0) == 0 && find(EV_BK, 0x30, 0, (unsigned)i38) > i38 && find(EV_BK, 0x30, 0xC0FA, 0) == (int)nev - 1, "move: 0x30 off, the words, off and on again");
        CHECK(bk_hz() == 14250000u - 12000u + if_hz + 12000u, "move: BK4819 at %lu, the imported IF", (unsigned long)bk_hz());
        CHECK(count(EV_BK) == 9u && find(EV_BK, 0x36, 0xFFFFFu, 0) < 0 && count(EV_EXP) == 0u, "move: %u writes, or an expander", count(EV_BK));
        {   /* the drive at 0 through every wait of the move, the same drive back after it */
            ts.tx_power_factor = 0.3f, waits_f = 0.0f, waits_ms = 0, waits_us = 0, delays = 0;
            CHECK(Pmr171TxCarrier_Move(14255000u) == 0 && waits_f == 0.0f && ts.tx_power_factor == 0.3f, "drive %f in the gap, %f after", (double)waits_f, (double)ts.tx_power_factor);
            CHECK(waits_ms == 2u && waits_us == 150u, "off the air for %u ms and %u us", (unsigned)waits_ms, (unsigned)waits_us);
            CHECK(Pmr171TxCarrier_JustMoved() == 1, "just moved");
            busy_ms = 3u, waits_f = 0.0f;       /* a busy SPI2 is waited out, still at no drive */
            CHECK(Pmr171TxCarrier_Move(14250000u) == 0 && waits_f == 0.0f && ts.tx_power_factor == 0.3f && bk_hz() == 14250000u + if_hz, "a busy bus: drive %f", (double)waits_f);
        }
        CHECK(!Pmr171TxCarrier_MoveRefused(14260000u), "an AM move may go on");
        ts.dmod_mode = DEMOD_CW;
        nev = 0;
        CHECK(Pmr171TxCarrier_MoveRefused(14260000u) && Pmr171TxCarrier_Move(14260000u) != 0 && nev == 0,
              "a move step 8 refuses writes nothing and unkeys");
        ts.dmod_mode = DEMOD_AM;
        unkey();
        nev = 0;
        CHECK(Pmr171TxCarrier_Move(14300000u) == 0 && nev == 0 && !Pmr171TxCarrier_MoveRefused(14300000u), "unkeyed: no move");
    }
#ifdef DELAY_SRC
    {   /* sweep-fix-2: the wait is microseconds at the radio's 400 MHz with the 1 ms tick, from anywhere in the tick */
        for (uint32_t at = 0; at < 400000u; at += 7919u) {
            tick_val = at, tick_ran = 0;
            pll_delay_us(150u);
            CHECK(tick_ran >= 60000u && tick_ran < 60000u + 4u * TICK_STEP, "150 us from %u: %u clocks", (unsigned)at, (unsigned)tick_ran);
        }
    }
#endif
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
    /* tx-review-5 finding 3: a keyed move whose write fails refuses every move from then, so the
     * caller's off-band path (RadioManagement_ChangeFrequency, called again) unkeys at once */
    {
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        si_fail = 1000000u;     /* the move's Si5351 TX state doesn't go out */
        CHECK(Pmr171TxCarrier_Move(14250000u) != 0 && nev == 1u && find(EV_BK, 0x30, 0, 0) == 0 && ts.tx_power_factor == 0.0f, "failed move: 1, the carrier off, no drive");
        si_fail = 0;
        CHECK(Pmr171TxCarrier_MoveRefused(14250000u) && Pmr171TxCarrier_MoveRefused(14200000u), "failed move: every move refused");
        unkey();
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && !Pmr171TxCarrier_MoveRefused(14250000u), "a new key-up clears it");
        nev = 0;
        busy_ms = 1000000u;     /* 0x38/0x39 dropped */
        CHECK(Pmr171TxCarrier_Move(14300000u) != 0 && count(EV_BK) == 0u && Pmr171TxCarrier_MoveRefused(14300000u),
              "dropped 0x38: refused, the caller unkeys");
        CHECK(ts.tx_power_factor == 0.0f, "and no drive until the next key-up: %f", (double)ts.tx_power_factor);
        busy_ms = 0;
        unkey();
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0 && Pmr171TxCarrier_Move(14350000u) == 0
              && !Pmr171TxCarrier_MoveRefused(14360000u), "a move that goes out: no refusal");
        unkey();
    }
    /* tx-review-5 finding 4: the unkey's Si5351 receive state and exp 7 code retried and latched */
    {
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        nev = 0;
        si_fail = 5u;
        exp_fail = 5u;
        unkey();
        CHECK(!Pmr171TxCarrier_Faulted() && find(EV_SI, 0xFFFFu, 0xFFFFFu, 0) >= 0 && find(EV_EXP, 0xFFFFu, 0xFFFFFu, 0) >= 0,
              "a few failed tries: retried, written, no latch");
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "key");
        si_fail = 1000000u;
        delays = 0;
        Pmr171TxCarrier_Unkey(0);
        si_fail = 0;
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails >= 1u && Pmr171TxCarrier_Refused(14200000u) == 0x200u,
              "Si5351 receive state never out: latched, %u counted", (unsigned)pmr171_txc_unkey_fails);
        Pmr171TxCarrier_Unkey(1);
        txc_fault = 0;
        pmr171_txc_unkey_fails = 0;
        txc_keyed = 1;          /* as after a key-up */
        exp_fail = 1000000u;
        Pmr171TxCarrier_Unkey(1);
        exp_fail = 0;
        CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails == 1u, "exp 7 code never out: latched");
    }
    {   /* txif-import: the TX IF not loaded, or out of range: a key-up that uses it refused, nothing written */
        static const struct { int ok; uint32_t hz; } c[] = { { 0, 58500000u }, { 1, 44999999u }, { 1, 200000001u } };
        ts.iq_freq_mode = 0;
        busy_ms = 0;
        for (unsigned i = 0; i < 3; i++)
        {
            txc_fault = 0;
            if_ok = c[i].ok;
            if_hz = c[i].hz;
            ts.dmod_mode = DEMOD_AM;
            nev = 0;
            CHECK(Pmr171TxCarrier_IfRefused(14200000u) && Pmr171TxCarrier_Refused(14200000u) == (unsigned)TXC_NK_IF
                  && Pmr171TxCarrier_Key(14200000u) == 1 && nev == 0, "AM, TX IF case %u: refused, nothing written (%d %u %u)", i, Pmr171TxCarrier_IfRefused(14200000u), Pmr171TxCarrier_Refused(14200000u), nev);
            ts.dmod_mode = DEMOD_FM;
            CHECK(!Pmr171TxCarrier_IfRefused(145000000u), "FM from 17 MHz, TX IF case %u: no IF needed", i);
        }
        if_ok = 1;
        if_hz = 58500000u;
        ts.dmod_mode = DEMOD_AM;
        CHECK(!Pmr171TxCarrier_IfRefused(14200000u), "AM, the TX IF loaded: not refused for it (%u)", Pmr171TxCarrier_Refused(14200000u));
    }
    {   /* txif-import: the PMR-171 (model 6) on A 2 plain: FM translated -12 kHz keys with CLK2 at
         * 4 x (IF - 12 kHz), as the sweep passed; another model, or the PMR-171 on another A, still refused */
        static const struct { uint8_t a, b; unsigned want; } r[] = {
            { 2, 6, 0u }, { 2, 5, (unsigned)TXC_NK_IQ }, { 2, 7, (unsigned)TXC_NK_IQ }, { 1, 6, (unsigned)TXC_NK_IQ }, { 3, 6, (unsigned)TXC_NK_IQ } };
        txc_in_t in;
        txc_fault = 0;
        busy_ms = 0;
        ts.dmod_mode = DEMOD_FM;
        ts.iq_freq_mode = 4;    /* FREQ_IQ_CONV_M12KHZ */
        for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++)
        {
            var_a = r[i].a;
            var_b = r[i].b;
            CHECK(Pmr171TxCarrier_Refused(7240000u) == r[i].want, "FM 7.24, A %u model %u: %u", r[i].a, r[i].b, Pmr171TxCarrier_Refused(7240000u));
        }
        var_a = 2;
        var_b = 6;
        CHECK(txc_fill(&in, 7240000u) && in.iq_path == TXC_IQ_PLAIN && in.si_offset_hz == -12000, "PMR-171 A 2: plain, CLK2's offset -12 kHz");
        ts.dmod_mode = DEMOD_USB;
        CHECK(Pmr171TxCarrier_Refused(7240000u) == 0u, "PMR-171 A 2: SSB passes step 8 (its sideband waits on the receiver check)");
        var_a = 1;
        var_b = 0;
        ts.iq_freq_mode = 0;
    }
    {   /* txc-cw-tone: the stock's CW offset inputs and the tone in 0.1 Hz from ours's table */
        txc_in_t in;
        ts.dmod_mode = DEMOD_CW;
        ts.cw_offset_mode = 7; ts.cw_lsb = 1; ts.tune = 1; ts.cw_sidetone_freq = 650;
        (void)txc_fill(&in, 7030000u);
        CHECK(in.mode == TXC_CW && in.cw_offset_mode == 7 && in.cw_lsb == 0 && in.tune == 1 && in.cw_sidetone_hz == 650,
              "CW inputs: %u %u %u %u", in.cw_offset_mode, in.cw_lsb, in.tune, (unsigned)in.cw_sidetone_hz);
        {   /* cw-r-cat: CW has no side: ts.cw_lsb never moves the carrier, offset modes 0-5 and SHIFT 6-8 */
            int m, t;
            for (m = 0; m <= 8; m++) for (t = 0; t <= 1; t++) {
                int32_t a, b;
                ts.cw_offset_mode = m; ts.tune = t; ts.cw_lsb = 0; (void)txc_fill(&in, 7030000u); a = txc_cw_offset(&in);
                ts.cw_lsb = 1; (void)txc_fill(&in, 7030000u); b = txc_cw_offset(&in);
                CHECK(a == b, "CW carrier moved with cw_lsb: offset mode %d tune %d: %ld Hz, %ld Hz", m, t, (long)a, (long)b);
            }
        }
        /* fix-130-1: the receiver a pitch below the dial in CW-U and above it in CW-L, the screen on the dial, every mode */
        for (uint8_t om = 0; om <= 8; om++)
            for (uint8_t side = 0; side < 2; side++)
            {
                ts.cw_offset_mode = om; ts.cw_lsb = side; ts.tune = 0;
                CHECK(Pmr171TxCarrier_CwRxOffset() == (side ? 650 : -650) && Pmr171TxCarrier_CwShownOffset() == 0,
                      "CW mode %u side %u: receive %ld, shown %ld", om, side,
                      (long)Pmr171TxCarrier_CwRxOffset(), (long)Pmr171TxCarrier_CwShownOffset());
            }
        ts.cw_offset_mode = 0; ts.cw_lsb = 0; ts.tune = 0;
        ts.dmod_mode = DEMOD_FM;
        ts.fm_subaudible_tone_gen_select = 3;
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 719, "tone 3: 71.9 Hz (%u)", in.tone_dhz);
        ts.fm_subaudible_tone_gen_select = 4;       /* past the table */
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 0xFFFFu, "tone past the table: refused (%u)", in.tone_dhz);
        ts.fm_subaudible_tone_gen_select = 0;
        (void)txc_fill(&in, 145000000u);
        CHECK(in.tone_dhz == 0, "tone off (%u)", in.tone_dhz);
    }
    {   /* packet-bench-2: in narrow FM from 28 MHz only the mic's sound goes by the BK4819's own FM; a packet, a voice clip,
         * USB sound and line in by the IF path, and a key-up keeps its path to its unkey whatever the source does */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
        var_a = 2; var_b = 3; if_ok = 1; txc_fault = 0; ts.iq_freq_mode = 4;   /* fix-15-fm28: a model with the stock's edge */
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        for (int src = TX_AUDIO_MIC; src <= TX_AUDIO_DIGIQ; src++)
            for (int own = 0; own < 4; own++)
            {
                const int chip = src == TX_AUDIO_MIC && own == 0;
                ts.tx_audio_source = (uint8_t)src; aprs_sound = own == 1; keyer_sound = own == 2; pmr171_own_src = own == 3;
                (void)txc_fill(&in, 28500000u);
                CHECK(txc_fm_hi(&in) == chip, "narrow FM 28.5, source %d, send %d: the chip's own FM %d", src, own, txc_fm_hi(&in));
                CHECK(txc_bk_hz(&in) == (chip ? 28500000u : 28500000u + in.tx_if_hz), "source %d, send %d: the BK4819 at %lu", src, own, (unsigned long)txc_bk_hz(&in));
                (void)txc_fill(&in, 14200000u);
                CHECK(!txc_fm_hi(&in), "FM 14.2, source %d, send %d: the IF path", src, own);
                ts.tune = 1;
                (void)txc_fill(&in, 28500000u);
                CHECK(txc_fm_hi(&in), "TUNE in narrow FM, source %d, send %d: as before", src, own);
                pmr171_own_src = 0;
                ts.tune = 0;
                var_b = 6;              /* the PMR-171: every source by the IF path on 10 m */
                (void)txc_fill(&in, 28500000u);
                CHECK(!txc_fm_hi(&in) && txc_bk_hz(&in) == 28500000u + in.tx_if_hz, "PMR-171, narrow FM 28.5, source %d, send %d: the BK4819 at %lu", src, own, (unsigned long)txc_bk_hz(&in));
                var_b = 3;
            }
        aprs_sound = keyer_sound = 0;
        for (int d = 0; d < 2; d++)
        {
            var_a = 1; ts.iq_freq_mode = 0;     /* as t_path: model 3 keys both paths so */
            txc_keyed = 0;
            ts.tx_audio_source = d ? TX_AUDIO_DIG : TX_AUDIO_MIC;
            CHECK(Pmr171TxCarrier_Key(28500000u) == 0 && txc_keyed, "28.5 FM keys (%d)", d);
            ts.tx_audio_source = d ? TX_AUDIO_MIC : TX_AUDIO_DIG;
            (void)txc_fill(&in, 28500000u);
            CHECK(txc_fm_hi(&in) == !d, "keyed, the source changed: the key-up's path stays (%d)", d);
            Pmr171TxCarrier_Unkey(0);
            Pmr171TxCarrier_Unkey(1);
            (void)txc_fill(&in, 28500000u);
            CHECK(txc_fm_hi(&in) == d, "unkeyed: the source of now (%d)", d);
        }
        ts.tx_audio_source = TX_AUDIO_MIC;
    }
    {   /* txc-fm-digi-3: FM from 28 MHz takes the band's level from Pmr171EepromCal_FmPaLevel(BandIndex(dial)) */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;   /* every other band: 3, so a wrong band index shows */
        fm_lvl[24] = 6;                                      /* 446 MHz -> band 24 (vu-2m-drive: 2 m has no 0x36 level now) */
        fm_lvl[20] = -1;                                     /* 70 MHz class (band 20): not held */
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        var_a = 2;
        var_b = 6;
        plan_v = EEPROMCAL_PLAN_ITU2;
        (void)txc_fill(&in, 446000000u);
        CHECK(txc_fill_lvl == 6 && in.pa36_fm_hi == txc_fm_pa36(6, TXC_FMPL_START, 6, 1), "FM 446 MHz: the band's level 6 (%d, %d)", txc_fill_lvl, (int)in.pa36_fm_hi);
        fm_lvl[24] = 2;
        (void)txc_fill(&in, 446000000u);
        CHECK(txc_fill_lvl == 2 && in.pa36_fm_hi == txc_fm_pa36(2, TXC_FMPL_START, 6, 1), "FM 446 MHz, the level changed to 2: followed (%d)", txc_fill_lvl);
        fm_lvl[24] = -1;
        (void)txc_fill(&in, 446000000u);
        CHECK(txc_fill_lvl == -1 && in.pa36_fm_hi == -1, "FM 446 MHz, level not held: -1, refused (%d)", (int)in.pa36_fm_hi);
        fm_lvl[24] = 6;
        plan_v = EEPROMCAL_PLAN_ITU1;
        var_b = 3;
        (void)txc_fill(&in, 446000000u);
        CHECK(txc_fill_itu == 1 && txc_fill_b == 3 && in.pa36_fm_hi == txc_fm_pa36(6, TXC_FMPL_START, 3, 1), "ITU 1, model 3: the region flag set");
        plan_v = EEPROMCAL_PLAN_ALL;
        (void)txc_fill(&in, 446000000u);
        CHECK(txc_fill_itu == 0, "plan ALL: not ITU");
        var_a = 1;
        var_b = 0;
    }
    {   /* fix-15-fm28 (issue #15): the model row's edge. On the PMR-171 (A 2, B 6) FM at 2.5 kHz at 28.5 and 29.6 MHz
         * keys the IF path at every step: no direct 0x36 (0xFF90-0xFF97), no power loop, so the step in effect (with
         * every lower-power hold) sets the drive as on every other band. 6 m and model 3 (no row) stay direct. */
        txc_in_t in;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
        ts.dmod_mode = DEMOD_FM;
        ts.tune = 0;
        var_a = 2;
        var_b = 6;
        static const uint32_t hz10[2] = { 28500000u, 29600000u };
        for (unsigned h = 0; h < 2u; h++)
        {
            (void)txc_fill(&in, hz10[h]);
            CHECK(in.fm_hi_hz == 30000000u && !txc_fm_hi(&in) && in.pa36_fm_hi == -1,
                  "PMR-171 FM %u: edge %u, direct %d, 0x36 %d", (unsigned)hz10[h], (unsigned)in.fm_hi_hz, txc_fm_hi(&in), (int)in.pa36_fm_hi);
            static const struct { uint8_t set, now; } c[4] = { { 1, 0 }, { 5, 0 }, { 25, 0 }, { 25, 1 } };
            for (unsigned k = 0; k < 4u; k++)
            {
                pwr_step = c[k].set;
                pwr_now = c[k].now;
                nev = 0;
                const unsigned ref = Pmr171TxCarrier_Refused(hz10[h]);
                const int key = Pmr171TxCarrier_Key(hz10[h]);
                for (unsigned i = 0; i < 50u; i++) Pmr171TxCarrier_Reading(0.01f, 0.01f);
                int d36 = -1;
                for (unsigned v = 0xFF90u; v <= 0xFF97u && d36 < 0; v++) d36 = find(EV_BK, 0x36, v, 0);
                CHECK(ref == 0u && key == 0 && nev > 0 && !txc_fmpl_on && d36 < 0,
                      "PMR-171 FM %u, step %u/%u: refused %u, key %d, %d events, loop %u, direct 0x36 at %d",
                      (unsigned)hz10[h], c[k].set, c[k].now, ref, key, nev, txc_fmpl_on, d36);
                Pmr171TxCarrier_Abort(rx_tune);
            }
        }
        {   /* fix-318 (review-318 item 1): keyed FM 2.5 kHz, a move across the direct-FM edge (30 MHz on the
             * PMR-171) needs the other path, which the retune doesn't set: refused, nothing written */
            static const struct { uint32_t key, to; } mv[2] = { { 29900000u, 30100000u }, { 50000000u, 29000000u } };
            pwr_step = 5;
            pwr_now = 0;
            for (unsigned m = 0; m < 2u; m++)
            {
                CHECK(Pmr171TxCarrier_Key(mv[m].key) == 0, "FM %u: not keyed", (unsigned)mv[m].key);
                nev = 0;
                const int refused = Pmr171TxCarrier_MoveRefused(mv[m].to);
                const int moved = Pmr171TxCarrier_Move(mv[m].to);
                CHECK(refused && moved != 0 && nev == 0, "keyed FM %u to %u, across the FM edge: refused %d, move %d, %d events",
                      (unsigned)mv[m].key, (unsigned)mv[m].to, refused, moved, nev);
                Pmr171TxCarrier_Abort(rx_tune);
            }
            CHECK(Pmr171TxCarrier_Key(29900000u) == 0 && !Pmr171TxCarrier_MoveRefused(29950000u)
                  && Pmr171TxCarrier_Move(29950000u) == 0, "keyed FM 29.9 to 29.95, one path: refused");
            Pmr171TxCarrier_Abort(rx_tune);
            CHECK(Pmr171TxCarrier_Key(50000000u) == 0 && !Pmr171TxCarrier_MoveRefused(50100000u)
                  && Pmr171TxCarrier_Move(50100000u) == 0, "keyed FM 50.0 to 50.1, one path: refused");
            Pmr171TxCarrier_Abort(rx_tune);
            /* fix-318-4 (review-318 low 7): the edge itself, 30.000000 MHz, is the direct path's first hertz */
            (void)txc_fill(&in, 29999999u);
            const int below = txc_fm_hi(&in);
            (void)txc_fill(&in, 30000000u);
            CHECK(!below && txc_fm_hi(&in), "FM 29.999999 / 30.000000 MHz: direct %d / %d", below, txc_fm_hi(&in));
            CHECK(Pmr171TxCarrier_Key(29990000u) == 0 && Pmr171TxCarrier_PathMoved(30000000u) && Pmr171TxCarrier_MoveRefused(30000000u)
                  && !Pmr171TxCarrier_PathMoved(29999999u), "keyed FM 29.99: 30.000000 MHz not the other path");
            Pmr171TxCarrier_Abort(rx_tune);
            CHECK(Pmr171TxCarrier_Key(30000000u) == 0 && Pmr171TxCarrier_PathMoved(29999999u) && !Pmr171TxCarrier_PathMoved(30000000u)
                  && !Pmr171TxCarrier_PathMoved(30010000u), "keyed FM 30.000000: 29.999999 MHz not the other path");
            Pmr171TxCarrier_Abort(rx_tune);
            /* fix-318-4 (review-318 low 3): 10 m FM on board A 1 or A 3, whose I/Q row isn't known: its own refusal
             * (68), not a failed switch; A 2 keys it, and 6 m (the direct path) needs no I/Q row. With UHSDR's -12 kHz
             * translation (CLK2 offset by it); untranslated, FM's carrier place needs no I/Q row */
            ts.iq_freq_mode = 4;    /* FREQ_IQ_CONV_M12KHZ */
            for (unsigned a = 1; a <= 3u; a++)
            {
                var_a = (uint8_t)a;
                const int iq = Pmr171TxCarrier_FmIqRefused(28500000u);
                CHECK(iq == (a != 2u) && !Pmr171TxCarrier_FmIqRefused(50100000u) && (a == 2u || Pmr171TxCarrier_Refused(28500000u) != 0u),
                      "board A %u, FM 28.5 MHz: I/Q refusal %d, refused 0x%x", a, iq, Pmr171TxCarrier_Refused(28500000u));
            }
            ts.iq_freq_mode = 0;
            var_a = 1;
            CHECK(!Pmr171TxCarrier_FmIqRefused(28500000u), "board A 1, FM 28.5 MHz untranslated: I/Q refused");
            var_a = 2;
        }
        sw_no_hf = 1;   /* a TX range refusal, a trip, TX lock: the switch keyed nothing, so no carrier on 10 m FM */
        nev = 0;
        CHECK(Pmr171TxCarrier_Key(28500000u) == 0 && nev == 0, "PMR-171 FM 28.5, switch refused: %d events", nev);
        sw_no_hf = 0;
        (void)txc_fill(&in, 50500000u);
        CHECK(txc_fm_hi(&in) && in.pa36_fm_hi >= 0, "PMR-171 FM 50.5: not direct (6 m keeps its path)");
        var_b = 3;
        (void)txc_fill(&in, 28500000u);
        CHECK(in.fm_hi_hz == TXC_FM_HI_HZ && txc_fm_hi(&in), "model 3 FM 28.5: not direct (edge %u)", (unsigned)in.fm_hi_hz);
        pwr_step = 5;
        pwr_now = 0;
        var_a = 1;
        var_b = 0;
    }
    {   /* fm-10m (PR #36 review, points 1 and 2): the glue's reading path runs the guarded loop, capped by the
         * step in effect. A meter that can't see the carrier (0.01 W) climbs P to the cap and no further. */
        static const struct { uint8_t set, now; } c[3] = { { 1, 0 }, { 10, 0 }, { 25, 1 } };
        for (unsigned k = 0; k < 3u; k++)
        {
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
            ts.dmod_mode = DEMOD_FM;
            ts.tune = 0;
            var_a = 2;
            var_b = 6;
            pwr_step = c[k].set;
            pwr_now = c[k].now;
            nev = 0;
            const int key = Pmr171TxCarrier_Key(50500000u);   /* fix-15-fm28: 6 m, the PMR-171's direct FM path */
            const uint8_t eff = c[k].now ? c[k].now : c[k].set;
            unsigned over = 0;
            for (unsigned i = 0; i < 200u; i++)     /* tx-guards: no power read, no climb */
                Pmr171TxCarrier_Reading(i % 2u ? 0.079f : 0.01f, 0.01f);
            CHECK(txc_fmpl_p == TXC_FMPL_START && find(EV_BK, 0x36, txc_fm_pa36(7, 20, 6, 0) & 0xFFFFu, 0) < 0,
                  "FM 28.5 MHz, step set %u: P %u after 200 results with no power read", c[k].set, txc_fmpl_p);
            CHECK(Pmr171TxCarrier_FmLowW() == TXC_FMPL_LOW_W, "10 m FM's least watts while it is keyed");
            for (unsigned i = 0; i < 200u; i++)     /* a real reading, at the floor: it climbs, to the cap */
            {
                Pmr171TxCarrier_Reading(0.08f, 0.08f);
                over += txc_fmpl_p > txc_fmpl_cap(eff);
            }
            const int w36 = find(EV_BK, 0x36, txc_fm_pa36(7, txc_fmpl_cap(eff), 6, 0) & 0xFFFFu, 0);
            CHECK(key == 0 && txc_fmpl_on && over == 0 && txc_fmpl_p == txc_fmpl_cap(eff) && (eff > 2u ? w36 >= 0 : 1),
                  "FM 50.5 MHz, step set %u in effect %u, meter blind: key %d, P %u (cap %u), %u over, 0x36 %d",
                  c[k].set, c[k].now, key, txc_fmpl_p, txc_fmpl_cap(eff), over, w36);
            Pmr171TxCarrier_Abort(rx_tune);
            CHECK(Pmr171TxCarrier_FmLowW() == 0.0f, "10 m FM unkeyed: no least watts");
            /* the 14.5 W is the chip's FM only, while its loop runs: any other 10 m path gives the step's own power */
            ts.dmod_mode = DEMOD_USB;
            CHECK(Pmr171TxCarrier_Key(28500000u) == 0 && !txc_fmpl_on && Pmr171TxCarrier_FmLowW() == 0.0f, "28.5 MHz by the IF path: the step's own power");
            Pmr171TxCarrier_Abort(rx_tune);
        }
        /* fix-66-2 (review-protect finding 1): power in watts set, the step set 1 or 25: a meter that can't see
         * the carrier climbs P to the cap of the step worked out for the watts, never to the band's full level.
         * fix-318: on model 3 (no row: its edge stays 28 MHz, so FM at 28.5 MHz is the direct path); the
         * PMR-171's row keys 28.5 MHz FM on the IF path, checked after this loop */
        static const struct { float w; uint8_t cap, set; } wc[3] = { { 2.0f, 3, 1 }, { 2.0f, 3, 25 }, { 20.0f, 10, 25 } };
        for (unsigned k = 0; k < 3u; k++)
        {
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
            ts.dmod_mode = DEMOD_FM;
            ts.tune = 0;
            var_a = 2;
            var_b = 3;
            pwr_step = wc[k].set;
            pwr_now = 0;
            w_target = wc[k].w;
            w_cap = wc[k].cap;
            nev = 0;
            const int key = Pmr171TxCarrier_Key(28500000u);
            unsigned over = 0;
            for (unsigned i = 0; i < 200u; i++)
            {
                Pmr171TxCarrier_Reading(0.08f, NAN);   /* pwr-watts-up-2: no curve, the stock's F at the floor: P climbs */
                over += txc_fmpl_p > txc_fmpl_cap(wc[k].cap);
            }
            CHECK(key == 0 && txc_fmpl_on && over == 0 && txc_fmpl_p == txc_fmpl_cap(wc[k].cap),
                  "model 3 FM 28.5 MHz, %.0f W set (cap step %u, step set %u), meter blind: key %d, P %u (cap %u), %u over",
                  (double)wc[k].w, wc[k].cap, wc[k].set, key, txc_fmpl_p, txc_fmpl_cap(wc[k].cap), over);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        {   /* fix-318: the PMR-171 row (edge 30 MHz), the same 28.5 MHz FM with watts set: the IF path, the loop
             * off, no direct 0x36 (0xFF90-0xFF97) */
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
            ts.dmod_mode = DEMOD_FM;
            ts.tune = 0;
            var_a = 2;
            var_b = 6;
            pwr_step = 25;
            pwr_now = 0;
            w_target = 2.0f;
            w_cap = 3;
            nev = 0;
            const int key = Pmr171TxCarrier_Key(28500000u);
            for (unsigned i = 0; i < 50u; i++) Pmr171TxCarrier_Reading(0.01f, NAN);
            int d36 = -1;
            for (unsigned v = 0xFF90u; v <= 0xFF97u && d36 < 0; v++) d36 = find(EV_BK, 0x36, v, 0);
            CHECK(key == 0 && nev > 0 && !txc_fmpl_on && d36 < 0,
                  "PMR-171 FM 28.5 MHz, 2 W set: key %d, %d events, loop %u, direct 0x36 at %d", key, nev, txc_fmpl_on, d36);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        /* pwr-watts-up-2: with power in watts the loop reads meter-fit's watts at x1, not the stock's F. A made-up
         * drive: the fit reads 12 W where the stock's F reads 0.5 (7.06 W by its x 14.12). 12 W set: the fit's
         * reading holds P, the stock's would climb it; steps (20 W at step 25): the fit is not read, P climbs.
         * The fit's no-carrier floor (0.01 W, as the strip shows) is under the loop's 0.1 W: P holds, never climbs */
        {
            static const struct { float w, fit; } fc[4] = { { 12.0f, 12.0f }, { 12.0f, NAN }, { -1.0f, 20.0f }, { 12.0f, 0.01f } };
            uint16_t p0[4], p1[4];
            int key = 0;
            for (unsigned k = 0; k < 4u; k++)
            {
                for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
                ts.dmod_mode = DEMOD_FM;
                ts.tune = 0;
                var_a = 2;
                var_b = 3;   /* fix-318: model 3, 28.5 MHz FM direct */
                pwr_step = 25;
                pwr_now = 0;
                w_target = fc[k].w;
                w_cap = fc[k].w >= 0.0f ? 25 : 0;
                nev = 0;
                key |= Pmr171TxCarrier_Key(28500000u);
                p0[k] = txc_fmpl_p;
                for (unsigned i = 0; i < 20u; i++)
                    Pmr171TxCarrier_Reading(0.5f, fc[k].fit);
                p1[k] = txc_fmpl_p;
                Pmr171TxCarrier_Abort(rx_tune);
            }
            CHECK(key == 0 && p1[0] == p0[0] && p1[1] > p0[1] && p1[2] > p0[2] && p1[3] == p0[3],
                  "model 3 FM 28.5 MHz loop: 12 W set, fit 12 W: P %u to %u (want held); no fit: %u to %u, steps: %u to %u (want up); "
                  "fit floor: %u to %u (want held)", p0[0], p1[0], p0[1], p1[1], p0[2], p1[2], p0[3], p1[3]);
        }
        w_target = -1.0f;
        w_cap = 0;
        pwr_step = 5;
        pwr_now = 0;
        var_a = 1;
        var_b = 0;
    }
    {   /* tune-fm28 (#133 review): a tune in FM at 28.4 MHz is refused as a tune (the stock's rule, txc_fill), not
         * keyed as plain FM at the BK4819's level; in USB it still tunes; ts.tune and the glue's tune state are off
         * after every exit: the refusal, a TX lock, the unkey (a trip's unkey is the same call, txprotect) */
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 7;
        var_a = 2;
        var_b = 6;
        pwr_step = 5;
        pwr_now = 0;
        ts.tune = 0;
        ts.txrx_mode = TRX_MODE_RX;
        ts.power_level = 9;
        ts.tune_power_level = 1;
        df.tune_new = 50400000u;   /* fix-15-fm28: 6 m, where FM stays direct */
        ts.dmod_mode = DEMOD_FM;
        const int ptt = Pmr171TxCarrier_Key(df.tune_new);
        CHECK(ptt == 0, "FM 50.4 MHz, a key-up that isn't a tune: keyed as before (%d)", ptt);
        Pmr171TxCarrier_Abort(rx_tune);
        chan_wait = 1;   /* recall-keyed-8: a tune while a channel request waits: refused before the switch */
        sw_tune_seen = -1;
        ts.dmod_mode = DEMOD_USB;
        ts.tune = RadioManagement_Tune(true);
        CHECK(!ts.tune && sw_tune_seen == -1 && ts.txrx_mode == TRX_MODE_RX,
              "a tune with a channel request waiting: refused (tune %d, seen %d)", ts.tune, sw_tune_seen);
        chan_wait = 0;
        static const struct { uint8_t mode; int lock; const char *name; uint32_t hz; } c[4] = {
            { DEMOD_FM, 0, "FM 50.4", 50400000u }, { DEMOD_FM, 0, "FM 28.4 (IF path)", 28400000u },
            { DEMOD_USB, 0, "USB 28.4", 28400000u }, { DEMOD_USB, 1, "USB 28.4, TX lock", 28400000u } };
        for (unsigned k = 0; k < 4u; k++)
        {
            df.tune_new = c[k].hz;
            txc_in_t in;
            ts.dmod_mode = c[k].mode;
            tx_disabled = c[k].lock;
            sw_tune_seen = -1;
            ts.tune = RadioManagement_Tune(true);
            (void)txc_fill(&in, df.tune_new);
            if (c[k].lock)
            {
                CHECK(sw_tune_seen == -1 && !ts.tune && ts.txrx_mode == TRX_MODE_RX && !in.tune && ts.power_level == 9,
                      "%s MHz tune: not keyed, tune off (seen %d, tune %d, glue %u, level %u)", c[k].name, sw_tune_seen, ts.tune, in.tune, ts.power_level);
                continue;
            }
            CHECK(sw_tune_seen == 1, "%s MHz tune: the key-up check knows it's a tune (%d)", c[k].name, sw_tune_seen);
            if (c[k].mode == DEMOD_FM && c[k].hz >= 30000000u)
            {
                CHECK(!ts.tune && ts.txrx_mode == TRX_MODE_RX && !in.tune && ts.power_level == 9,
                      "FM 50.4 MHz tune: refused, tune off, the user's level back (tune %d, mode %u, glue %u, level %u)", ts.tune, ts.txrx_mode, in.tune, ts.power_level);
            }
            else
            {
                CHECK(ts.tune && ts.txrx_mode == TRX_MODE_TX && ts.power_level == 1,
                      "%s MHz tune: keyed at the tune level (tune %d, mode %u, level %u)", c[k].name, ts.tune, ts.txrx_mode, ts.power_level);
            }
            if (ts.tune)
            {
                ts.tune = RadioManagement_Tune(false);
            }
            (void)txc_fill(&in, df.tune_new);
            CHECK(!ts.tune && ts.txrx_mode == TRX_MODE_RX && !in.tune && ts.power_level == 9,
                  "%s MHz tune ended: tune off (tune %d, mode %u, glue %u, level %u)", c[k].name, ts.tune, ts.txrx_mode, in.tune, ts.power_level);
        }
        tx_disabled = 0;
        ts.dmod_mode = DEMOD_USB;
        var_a = 1;
        var_b = 0;
    }
    {   /* vu-drive: 446 MHz through the glue, its watts by level as the bench read them.  Off, or not the BK4819's own
         * FM: nothing written.  On: 0x36 starts at level 0, never over the unit's own level or the 6 W cap */
        static const float w[8] = { 2.18f, 3.95f, 5.71f, 6.86f, 6.86f, 6.86f, 6.86f, 6.86f };
        const uint8_t step = pwr_step;
        for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
        ts.dmod_mode = DEMOD_FM, ts.tune = 0, var_a = 2, var_b = 6, w_target = -1.0f, pwr_now = 0;
        nev = 0;
        CHECK(Pmr171TxCarrier_Key(446000000u) == 0 && nev == 0 && !txc_keyed, "V/UHF not keyed by the switch: %u writes", (unsigned)nev);
        sw_vu = 1;
        ts.dmod_mode = DEMOD_USB, nev = 0;
        CHECK(Pmr171TxCarrier_Key(446000000u) != 0 && nev == 0 && !txc_keyed, "USB on 446 MHz: %u writes", (unsigned)nev);
        ts.dmod_mode = DEMOD_FM;
        for (unsigned k = 0; k < 6u; k++) {
            static const struct { uint8_t set, now; float watts; int own; uint8_t end; } c[6] = {
                { 1, 0, -1.0f, 3, 0 }, { 25, 0, -1.0f, 3, 1 }, { 25, 1, -1.0f, 3, 0 }, { 25, 0, 2.0f, 3, 0 }, { 25, 0, -1.0f, 0, 0 }, { 1, 0, 9.0f, 3, 1 } };
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = c[k].own;
            pwr_step = c[k].set, pwr_now = c[k].now, w_target = c[k].watts;
            nev = 0;
            const int key = Pmr171TxCarrier_Key(446000000u);
            CHECK(key == 0 && txc_vu_on && find(EV_BK, 0x36, (unsigned)txc_fm_pa36(0, 100, 6, 0) & 0xFFFFu, 0) >= 0, "case %u: key %d, not from level 0", k, key);
            CHECK(Pmr171TxCarrier_FmLowW() == 0.0f, "10 m FM's least watts on 446 MHz");
            for (unsigned i = 0; i < 60u; i++)
                Pmr171TxCarrier_Reading(w[txc_vu.level], w[txc_vu.level]);
            CHECK(txc_vu.level == c[k].end && txc_fmpl_36 == txc_fm_pa36(c[k].end, 100, 6, 0), "case %u: level %u, 0x36 %x", k, txc_vu.level, (unsigned)txc_fmpl_36);
            for (int l = c[k].end + 1; l < 8; l++)
                CHECK(find(EV_BK, 0x36, (unsigned)txc_fm_pa36(l, 100, 6, 0) & 0xFFFFu, 0) < 0, "case %u: level %d written", k, l);
            Pmr171TxCarrier_Reading(6.0f, 6.0f);
            CHECK(txc_vu.level == 0 && txc_fmpl_36 == txc_fm_pa36(0, 100, 6, 0), "case %u: level %u at the cap", k, txc_vu.level);
            Pmr171TxCarrier_Abort(rx_tune);
        }
        {   /* vu-join: the band's least watts, 3: step 1 goes up a level for them and holds there, and the panel says what went out;
             * a unit whose own level gives less, or no power read, says low; the next key-up starts afresh */
            int raised;
            least_w = 3.0f, pwr_step = 1, pwr_now = 0, w_target = -1.0f;
            txc_vu_was.w = 0.0f;
            CHECK(Pmr171TxCarrier_VuW(446000000u, 1, &raised) == 3.0f && raised && Pmr171TxCarrier_VuW(446000000u, 25, &raised) == 5.0f && !raised, "before a key-up: what the rule aims at");
            CHECK(Pmr171TxCarrier_VuW(14200000u, 1, &raised) == 0.0f && !raised && Pmr171TxCarrier_VuW(446000000u, 0, &raised) == 0.0f, "HF, or no step: none");
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
            CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "keyed");
            for (unsigned i = 0; i < 60u; i++) Pmr171TxCarrier_Reading(w[txc_vu.level], w[txc_vu.level]);
            CHECK(txc_vu.level == 1u && !Pmr171TxCarrier_VuLow() && Pmr171TxCarrier_VuW(446000000u, 1, &raised) == 3.0f, "step 1: level %u", txc_vu.level);
            Pmr171TxCarrier_Abort(rx_tune);
            CHECK(Pmr171TxCarrier_VuW(446000000u, 1, &raised) == 3.95f && raised && Pmr171TxCarrier_VuW(446400000u, 13, &raised) == 3.95f && !raised, "after it: what went out, at every step with the same aim");
            CHECK(Pmr171TxCarrier_VuW(446000000u, 25, &raised) == 5.0f && Pmr171TxCarrier_VuW(446600000u, 1, &raised) == 3.0f, "another aim, or 600 kHz off: not that reading");
            for (unsigned k = 0; k < 2u; k++) {
                for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = k ? 3 : 0;
                CHECK(Pmr171TxCarrier_Key(446000000u) == 0 && !Pmr171TxCarrier_VuLow(), "keyed again: not low yet");
                for (unsigned i = 0; i < TXC_VU_STUCK; i++) Pmr171TxCarrier_Reading(k ? 0.01f : w[txc_vu.level], 0.0f);
                CHECK(Pmr171TxCarrier_VuLow(), "case %u: low", k);
                Pmr171TxCarrier_Abort(rx_tune);
                CHECK(!Pmr171TxCarrier_VuLow() && Pmr171TxCarrier_VuW(446000000u, 1, &raised) == 3.95f, "unkeyed: over, and the last good reading stays");
            }
            for (unsigned i = 0; i < 256u; i++) fm_lvl[i] = 3;
            CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "keyed");
            for (unsigned i = 0; i < 6u; i++) Pmr171TxCarrier_Reading(w[txc_vu.level], 0.0f);
            CHECK(txc_vu.floor == 1u && Pmr171TxCarrier_Move(446010000u) == 0 && txc_vu.floor == 0u, "moved: the levels asked again");
            Pmr171TxCarrier_Abort(rx_tune);
            least_w = 0.0f;
        }
        /* vu-join: at the unkey the carrier goes down before anything else; one the BK4819 never heard is tried again for 2 s,
         * a round a turn, then given up and said; key-ups stay refused.  HF's unkey starts as before */
        CHECK(Pmr171TxCarrier_Key(446000000u) == 0 && Pmr171TxCarrier_LeftTick(5u) == 0, "keyed: nothing to try");
        nev = 0, pins_low = 0;
        Pmr171TxCarrier_Unkey(0);
        CHECK(pins_low == 0, "heard: the pins wait for the switch's own order");
        CHECK(nev > 1u && evs[0].ev == EV_BK && evs[0].a == 0x30 && evs[0].v == 0u && find(EV_TUNE, 0, 0, 0) < 0, "V/UHF: the carrier down first");
        Pmr171TxCarrier_Unkey(1);
        CHECK(find(EV_BK, 0x30, 0xBFF1u, 0) > 0 && !Pmr171TxCarrier_Faulted() && Pmr171TxCarrier_LeftTick(10u) == 0, "V/UHF: then receive, nothing left");
        for (unsigned given = 0; given < 2u; given++) {
            const uint16_t fails0 = pmr171_txc_unkey_fails;
            CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "keyed again");
            busy_ms = 1000000u, pins_low = 0;
            const int d0 = (int)delays;
            bk_lost = 0, nev = 0, si_fail = given ? 20u : 0u, exp_fail = given ? TXC_UNKEY_TRIES - 1u : 0u;
            unkey();
            /* vu-last-mends: the carrier-off all its tries, then one for each write left: 0.4 s of the stall guard's 1.0 s, were each to run to
             * its 6 ms; the Si5351 is on another bus and nobody writes it again: its own tries */
            CHECK(bk_lost == TXC_UNKEY_TRIES + 4u && bk_lost * 6u + (delays - (unsigned)d0) < 500u, "%u writes lost, %u waits", bk_lost, delays - (unsigned)d0);
            CHECK(si_fail == 0u && count(EV_SI) > 1u, "the Si5351's receive state: %u", count(EV_SI));
            CHECK(exp_fail == 0u && count(EV_EXP) >= 1u, "the exp 7 code, another bus too: %u", count(EV_EXP));
            CHECK(pins_low == 1 && pins_low_at == d0, "not heard: PA9 low %d times, after %d waits", pins_low, pins_low_at - d0);
            CHECK(Pmr171TxCarrier_Faulted() && pmr171_txc_unkey_fails > fails0, "never heard: latched");
            for (unsigned t = 0; t < (given ? 2000u : 1500u); t += 10u)
                CHECK(Pmr171TxCarrier_LeftTick(7000u + t) == 1, "%u ms: still trying", t);
            if (given) {
                CHECK(Pmr171TxCarrier_LeftTick(9000u) == 2, "2 s: given up");
                busy_ms = 0, nev = 0;
                CHECK(Pmr171TxCarrier_LeftTick(9010u) == 2 && nev == 0, "given up: said on, nothing written");
            } else {
                busy_ms = 0, nev = 0;
                CHECK(Pmr171TxCarrier_LeftTick(8500u) == 0 && evs[0].ev == EV_BK && evs[0].a == 0x30 && evs[0].v == 0u && find(EV_BK, 0x30, 0xBFF1u, 0) > 0,
                      "heard: the carrier off, then receive");
                CHECK(find(EV_TUNE, 0, 0, 0) < 0 && count(EV_SI) == 0u && count(EV_EXP) == 0u && Pmr171TxCarrier_LeftTick(8510u) == 0, "the BK4819 alone, once");
            }
            CHECK(Pmr171TxCarrier_Refused(446000000u) == 0x200u, "no key-up until a restart");
            txc_fault = 0, txc_left = 0, busy_ms = 0;      /* the restart */
        }
        /* the carrier-off heard, the bus busy after it: the receive writes keep their tries */
        CHECK(Pmr171TxCarrier_Key(446000000u) == 0, "keyed");
        Pmr171TxCarrier_Unkey(0);
        busy_ms = 20u, nev = 0;
        Pmr171TxCarrier_Unkey(1);
        CHECK(find(EV_BK, 0x37, 0x1F0F, 0) >= 0 && find(EV_BK, 0x30, 0xBFF1u, 0) > 0 && !Pmr171TxCarrier_Faulted() && txc_left == 0u, "busy after the carrier-off: waited out");
        ts.dmod_mode = DEMOD_USB, sw_vu = 0;
        CHECK(Pmr171TxCarrier_Key(14200000u) == 0, "HF keyed");
        busy_ms = 1000000u, pins_low = 0;
        unkey();
        CHECK(pins_low == 0, "HF: the pins as before");
        busy_ms = 0;
        CHECK(Pmr171TxCarrier_Faulted() && Pmr171TxCarrier_LeftTick(1u) == 0, "HF: latched as before, no tries after");
        txc_fault = 0;
        ts.dmod_mode = DEMOD_FM;
        sw_vu = 0, w_target = -1.0f, pwr_now = 0, pwr_step = step;
        nev = 0;        /* the next HF key-up is the HF loop's again */
        CHECK(Pmr171TxCarrier_Key(50500000u) == 0 && !txc_vu_on && Pmr171TxCarrier_FmLowW() == TXC_FMPL_LOW_W, "HF after V/UHF");
        Pmr171TxCarrier_Abort(rx_tune);
        ts.dmod_mode = DEMOD_USB, var_a = 1, var_b = 0;
    }
    printf("txc glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
