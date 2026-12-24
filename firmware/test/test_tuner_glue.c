/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of the fork's tuner glue (pmr171_tuner_glue.c), built with its relay writes
 * on (PMR171_TUNER_RELAYS) against stubs (test/tunerglue_stub). A tune's TX check, its
 * key-up, its band, the match it saves and the match recalled follow the frequency the
 * radio transmits on (the glue's tx_hz(): split's TX VFO, XIT in receive, the CW carrier's
 * offset), at the TUNE key, the tick and the recall; without split, XIT or CW, the dial.
 * tune-split-2 (review of #174, finding 1): a split change, a VFO swap or a dial move
 * between the tune's start and its key-up stops the tune (#175 review: the match is stored at
 * the frequency the tune started on). fix-133-13 (master): the core ends the tune on any move
 * of that frequency in the gaps, however small, so no move within a match's reach goes on.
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
/* the tune's CW carrier (#27): the mode set and given back, the filter path kept */
#ifndef TUNEOFF   /* test_tuneoff.c takes this file with the PTT stop, the sweep and the PTT handler as they are */
void RadioManagement_SetDemodMode(uint8_t m) { ts.dmod_mode = m; }
#endif
void UiDriver_UpdateDisplayAfterParamChange(void) {}
void AudioDriver_SetProcessingChain(uint8_t m, bool r) { (void)m; (void)r; }
uint16_t AudioFilter_GetFilterModeFromDemodMode(uint8_t m) { (void)m; return 0; }
bool AudioFilter_IsApplicableFilterPath(const uint16_t q, const uint16_t fm, const uint8_t p) { (void)q; (void)fm; (void)p; return true; }
struct rfp_board pmr171_board = { TUN_PMR171, 2 };   /* the known PMR-171 row (rfp_board.c) */
txsw_cal_t pmr171_txcal = { .ok = 1, .range = 0 };   /* fix-364: the power range the readings came from */
uint8_t pmr171_watt_w = 50;
uint8_t pmr171_tot_timer;
static int split;
static uint32_t rx_dial, tx_dial;           /* the RX VFO's and the TX VFO's dial */
static int32_t xit, cw_off;                 /* R/X's XIT; the CW carrier's offset from the dial (0 outside CW) */
static uint32_t chk_hz, chk_all, refuse_hz; /* the last TX check's frequency; every check's (1: they differ); the one TX Lock refuses */
static unsigned chk_n, keyups;
static unsigned refuse_n, refusals;   /* refusal-ends-tune: key-ups to refuse, as the TX switch does; refused so far */
static uint32_t keyed_hz;

uint32_t RadioManagement_GetTXDialFrequency(void)   /* as radio_management.c: in RX, split's TX VFO; else the dial */
{
    return ts.txrx_mode != TRX_MODE_TX && split ? tx_dial : df.tune_new;
}
#ifndef TUNEOFF
bool RadioManagement_Tune(bool on)                  /* SwitchTxRx: keyed on the TX VFO's dial (split) plus XIT */
{
    if (on && refuse_n) { refuse_n--; refusals++; return false; }   /* refused: RX as it was */
    ts.txrx_mode = on ? TRX_MODE_TX : TRX_MODE_RX;
    df.tune_new = on ? (split ? tx_dial : rx_dial) + (uint32_t)xit : rx_dial;
    if (on) { keyups++; keyed_hz = df.tune_new; }
    return on;
}
#endif
uint8_t RadioManagement_PowerLevelMin(void) { return 0; }
static uint8_t step_kept;                                  /* tuner-floor: the kept step */
uint8_t RadioManagement_PowerStepSet(void) { return step_kept; }   /* UHSDR levels: a tune at the lowest level, as before */
static uint8_t step_now;                                   /* tuner-floor: the step in effect, 0 not in steps */
uint8_t RadioManagement_PowerStepDrive(uint8_t set) { (void)set; return step_now; }
uint16_t pmr171_pwr_w;                                     /* power in watts, 0 steps */
static int watts_on;                                       /* the band runs on watts */
int Pmr171EepromCal_PwrWOn(uint32_t f) { (void)f; return watts_on; }
static uint16_t watts_floor;
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t f, uint8_t fl) { (void)f; return fl ? watts_floor : 0u; }
#ifndef TUNEOFF
bool Board_PttDahLinePressed(void) { return false; }
#endif
static int mic_stop;   /* the PTT press that stopped a send (pmr171_pttstop_glue.c), whose line reads as up */
#ifndef TUNEOFF
_Bool Pmr171PttStop_Taken(void) { return mic_stop != 0; }
_Bool Pmr171PttStop_ProgramStops(void) { return 0; }   /* a program's PTT off over a tune: test_tuneoff.c */
#endif
static int dit;   /* Aram's review of #233, point 1: the dit paddle's line */
bool Board_DitLinePressed(void) { return dit != 0; }
static int cat_ptt;   /* Aram's review of #233, point 4: CAT's PTT, a hold that can appear mid key-up */
#ifndef TUNEOFF
bool CatDriver_CatPttActive(void) { return cat_ptt != 0; }
#endif
static uint8_t keyup_by = TXSW_BY_LINE;   /* point 2: the tag radio_management.c latched at the key-up */
uint8_t RadioManagement_KeyUpBy(void) { return keyup_by; }
int32_t Pmr171UiKeys_XitHz(void) { return xit; }
int32_t Pmr171TxCarrier_CwOffset(uint32_t hz) { (void)hz; return cw_off; }
int Pmr171TxCarrier_FmHiRefused(uint32_t hz) { (void)hz; return 0; }   /* tune-fm28 (master): no FM from 28 MHz here */
void Pmr171TxCarrier_TuneKeyUp(int on) { (void)on; }
static int spur_row = 1;   /* spur-guard: the "10 m and 6 m TX" row */
int Pmr171TxCarrier_SpurRefused(uint32_t hz) { return !spur_row && txr_spur(hz); }
txp_result_t Pmr171TxPolicy_CheckTx(uint32_t hz, uint8_t mode, uint8_t *pa)
{
    (void)mode; (void)pa;
    chk_all = chk_n == 0u || chk_all == hz ? hz : 1u;
    chk_hz = hz;
    chk_n++;
    return hz == refuse_hz ? TXP_REFUSED_TX_LOCK : TXP_OK;
}
int Pmr171TxProtect_KeyUp(void) { return TXPR_OK; }
#ifndef TUNEOFF
const sws_t *Pmr171SwrSweep_State(void) { return NULL; }
void Pmr171SwrSweep_PowerOff(void) { }
#endif
void Pmr171MainView_TunerIcon(void) { }
int Pmr171Codec_BusFree(void) { return 1; }
int Pmr171ChanUi_TxOff(void) { return 0; }   /* chan-txoff (#251): no channel with its TX off here */
void Pmr171TxRefuse_Note(uint8_t reason) { (void)reason; }
void Pmr171Expander_WaitMs(unsigned ms) { (void)ms; }
int Pmr171TxSwitch_VuPath(uint32_t hz) { (void)hz; return 0; }   /* relay-rest-hf (#255): every frequency here is HF */
/* recall-keyed (#260): no scan, nothing waiting to apply here (TxOff and Note are stubbed above) */
int Pmr171ChanUi_Scanning(void) { return 0; }
int Pmr171ChanUi_KeyUpWait(void) { return 0; }

/* the config store: the tuner memory */
#define CFG_N 1000u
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
static uint16_t cfg_at(uint16_t a) { return cfg_set[a] ? cfg[a] : 0u; }
static void put_rec(uint8_t b, uint16_t swr)   /* a band match in the record's old form, carried over by the load */
{
    const uint16_t v[4] = { 1u, 0x0101u, swr, 0u };
    for (unsigned i = 0; i < 4; i++)
        (void)ConfigStorage_WriteVariable((uint16_t)(EEPROM_PMR171_TUNER_MATCH + 4u * b + i), v[i]);
    cfg_set[EEPROM_PMR171_TUNER_MEM] = 0;
    Pmr171Tuner_LoadMatches();
}
static int rec_has(uint8_t b)   /* the record holds a valid match for band b */
{
    for (unsigned k = 0; k < TUN_MEM_N; k++) {
        tun_match_t m;
        if (tun_mem_decode(cfg_at(mem_id(2u * k)), cfg_at(mem_id(2u * k + 1u)), cfg_at(mem_id(2u * TUN_MEM_N + k)), k, &m) &&
            m.stored && m.band == b)
            return 1;
    }
    return 0;
}
static int mem_has(uint8_t b)
{
    for (unsigned k = 0; k < TUN_MEM_N; k++)
        if (tn.mem[k].stored && tn.mem[k].band == b)
            return 1;
    return 0;
}

/* the expanders: a bus that answers */
static void nodelay(void *c) { (void)c; }
static const softi2c_bus_t bus = { .delay = nodelay };
/* relays_set: as after a start-up sequence that ran (fix-26-7), so a tune's relays are known */
expander_t pmr171_expanders = { .bus = &bus, .started = 1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH, .relays_set = 1u };
/* fix-26-5's wiring row, as a stand-in: three groups, so latch() has a row; the pulse below ignores it */
static const exp_relay_wiring_t wiring_row = { EXP_PMR171, 0u, 3u, { { 0 } }, NULL, 0u, 0u, 0u };
const exp_relay_wiring_t *expander_relay_wiring(uint8_t model, uint8_t variant)
{
    (void)variant;
    return model == EXP_PMR171 ? &wiring_row : NULL;
}
int expander_relays_set(const expander_t *ex) { return ex->relays_set; }
const expander_init_t expander_startup[EXPANDER_COUNT];
static uint16_t exp_out[EXPANDER_COUNT];
expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    (void)ex;
    exp_out[n] = (uint16_t)((exp_out[n] & ~mask) | (value & mask));
    return EXP_OK;
}
uint16_t expander_output(const expander_t *ex, unsigned n) { (void)ex; return exp_out[n]; }
/* relay-rest-hf and tune-arms-auto (this branch): the relays' rest, the probe read, the V/UHF path and the senders
 * auto_source_held asks, so the glue links; the tests here key HF only, with no sender running */
/* (the relays' rest, the probe read and the V/UHF path: #287's stubs, above and below) */
int Pmr171Aprs_Holding(void) { return 0; }
int Pmr171CwBeacon_Running(void) { return 0; }
int Pmr171CwText_Busy(void) { return 0; }
_Bool Pmr171Olivia_Keyed(void) { return 0; }
int Pmr171Keyer_Holding(void) { return 0; }
expander_status_t expander_relay_pulse(expander_t *ex, const exp_relay_wiring_t *w, unsigned g, uint8_t code,
                                       void (*wait_ms)(unsigned ms))
{
    (void)ex; (void)w; (void)g; (void)code; (void)wait_ms;
    return EXP_OK;
}
/* relay-rest and relay-gate-2 (#255): the rest write, the rows' restart and the probe's reads, on a bus that answers */
expander_status_t expander_relay_rest(expander_t *ex) { ex->rest_due = 0u; return EXP_OK; }
expander_status_t expander_relay_restart(expander_t *ex) { (void)ex; return EXP_OK; }
/* relay-follow and relay-follow-2: rows 5 and 6 as expander.c reads them, on a bus that answers.  Both rows are
 * started above, so expander_relay_rows is 1 (latch() writes, no restart); expander_relay_check reads them back
 * matching (EXP_OK, check_bad cleared), so rly_probe passes; expander_relay_mismatch is expander.c's test of
 * check_bad, 0 here, and a case that wants the PINS refusal sets check_bad past EXP_CHECK_REWRITES */
int expander_relay_rows(const expander_t *ex)
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    return (ex->started & both) == both;
}
expander_status_t expander_relay_check(expander_t *ex) { ex->check_bad = 0u; return EXP_OK; }
int expander_relay_mismatch(const expander_t *ex) { return ex->check_bad > EXP_CHECK_REWRITES; }
expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins)
{
    (void)ex; (void)n;
    *pins = 0u;
    return EXP_OK;
}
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
static void run_to_start(void)   /* ticks until the tune has started (tun_start), before its key-up */
{
    for (unsigned i = 0; i < 2000u && !tuning; i++)
        tick();
    CHECK(tuning && keyups == 0u, "the tune started, not keyed yet");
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
    rx_dial = 7100000u;   /* 40 m */
    tx_dial = sp ? 14200000u : rx_dial;   /* 20 m in split */
    xit = cw_off = 0;
    ts = (struct stub_ts){ .txrx_mode = TRX_MODE_RX };
    df.tune_new = rx_dial;
    chk_n = keyups = 0; chk_hz = chk_all = keyed_hz = refuse_hz = 0;
    refuse_n = refusals = 0;
    dit = cat_ptt = 0;
    keyup_by = TXSW_BY_LINE;
    pmr171_tuner_auto = PMR171_TUNER_AUTO_OFF;
    pmr171_tuner_on = 0;
    /* the glue's own state from the scenario before */
    tuning = start_req = stop_req = pend_start = auto_pend = recall_req = rec_dirty = 0;
    last_on = 0xFF; last_band = TUN_NO_BAND; end_res = TUN_RES_NONE;
    Pmr171Tuner_LoadMatches();
    for (unsigned k = 0; k < 5u; k++) tick();
}
/* Aram's review of #233, point 4: auto tune through the tick, with auto on (reset() turns it off): the tuner on,
 * Auto tune at SWR 2.0 (the default), the key-up tagged by */
static void auto_reset(uint8_t by)
{
    reset(0);
    pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
    pmr171_tuner_on = 1;
    keyup_by = by;
    tn.auto_band = TUN_NO_BAND;   /* the trigger's last part forgotten: it starts once per part */
    for (unsigned k = 0; k < 5u; k++) tick();   /* the receive ticks take the setting (cfg_now) */
}
static void auto_tx(float swr, unsigned reads)   /* a normal key-up (not the tune's): reads readings at swr */
{
    ts.txrx_mode = TRX_MODE_TX;
    ts.tune = 0;
    for (unsigned i = 0; i < reads; i++) { feed(swr); tick(); }
}
static int auto_unkey(void)   /* the unkey, then up to 200 receive ticks: 1 when an auto tune started */
{
    ts.txrx_mode = TRX_MODE_RX;
    for (unsigned k = 0; k < 200u && !pend_start && !tuning; k++) tick();
    return pend_start || tuning;
}
static uint32_t want_hz(void) { return (split ? tx_dial : rx_dial) + (uint32_t)xit + (uint32_t)cw_off; }

/* A tune refused by TX Lock on the frequency the radio transmits on: checked there, no key-up */
static void refused(const char *what)
{
    refuse_hz = want_hz();
    pmr171_tuner_on = 1;
    (void)Pmr171Tuner_Key(1);
    run();
    printf("%s: checked %lu, want %lu\n", what, (unsigned long)chk_all, (unsigned long)refuse_hz);
    CHECK(chk_n >= 1u && chk_all == refuse_hz, what);
    CHECK(end_res_now(NULL, NULL) == TUN_RES_POLICY && keyups == 0u, what);
}

int main(void)
{
    CHECK(rfp_board_known(&pmr171_board) && Pmr171Tuner_Present(), "a PMR-171 with its tuner");
    const uint8_t b40 = tun_band(7100000u), b20 = tun_band(14200000u);
    CHECK(b40 != TUN_NO_BAND && b20 != TUN_NO_BAND && b40 != b20, "40 m and 20 m are tuner bands");
    uint8_t band, state;

    /* tuner-floor: the TX band's tune step with Low power off (the default), none with it on. The note goes by the step
     * the mode drives at, either way; in watts by the figure, with Low power on only (off, it is raised) */
    reset(0);
    const uint8_t fl = tun_tune_step(tn.lay, RadioManagement_GetTXDialFrequency());
    CHECK(pmr171_low_power == 0 && fl > 1 && Pmr171Tuner_PowerFloor() == fl, "Low power off: the floor is the band's tune step");
    pmr171_low_power = 1;
    CHECK(Pmr171Tuner_PowerFloor() == 0, "Low power on: no floor");
    /* fix-364: Watt protection wins (40 m's step 14 gave 4.3 W); only the board variant and power range measured */
    pmr171_low_power = 0;
    for (unsigned w = 1; w <= 50; w++) {
        pmr171_watt_w = (uint8_t)w; step_now = (uint8_t)(fl - 1u);
        CHECK(Pmr171Tuner_PowerFloor() == (w * 10u >= tn.lay->tune_dw[tun_band(RadioManagement_GetTXDialFrequency())] ? fl : 0), "the limit wins");
        CHECK(Pmr171Tuner_LowPowerNote() != NULL, "any limit: a step under the tuner's lowest, the note");
    }
    const uint8_t va = pmr171_board.a;
    for (unsigned a = 0; a < 5; a++) for (unsigned r = 0; r < 3; r++) for (int ok = 0; ok < 2; ok++) {
        pmr171_board.a = (uint8_t)a; pmr171_txcal.range = (uint8_t)r; pmr171_txcal.ok = ok;
        CHECK((Pmr171Tuner_PowerFloor() != 0) == (a == 2 && r == 0 && ok) && (Pmr171Tuner_LowPowerNote() != NULL) == (a == 2 && r == 0 && ok),
              "the floor on variant 2, range 0, read, only");
    }
    pmr171_board.a = va; pmr171_txcal.range = 0; pmr171_txcal.ok = 1;
    for (pmr171_low_power = 0; pmr171_low_power < 2; pmr171_low_power++) {
        step_now = (uint8_t)(fl - 1u);
        CHECK(Pmr171Tuner_LowPowerNote() != NULL, "a step under the floor: the note");
        watts_on = 1; watts_floor = 40; pmr171_pwr_w = 39;
        CHECK((Pmr171Tuner_LowPowerNote() != NULL) == (pmr171_low_power == 1), "3.9 W under 4.0 W: the note with Low power on");
        pmr171_pwr_w = 40;
        CHECK(Pmr171Tuner_LowPowerNote() == NULL, "4.0 W: none, whatever the step");
        watts_on = 0;
        CHECK(Pmr171Tuner_LowPowerNote() != NULL, "watts set, the band on steps: the note");
        pmr171_pwr_w = 0; step_now = fl;
        CHECK(Pmr171Tuner_LowPowerNote() == NULL, "at the floor: none");
    }
    /* a kept step the floor raises: said once for each */
    pmr171_low_power = 0; step_kept = 5; raised_said = 0;
    const char *rn = raised_note();
    char want[40];
    snprintf(want, sizeof want, "Power step %u: tuner's lowest", (unsigned)fl);
    CHECK(rn != NULL && !strcmp(rn, want) && raised_note() == NULL, "raised: the floor's step, said once");
    step_kept = 6; step_now = 2;
    CHECK(raised_note() == NULL, "AM's step 2: nothing is raised");
    step_now = fl;
    CHECK(raised_note() == NULL, "another kept step on the same band: said already");
    raised_said = ~(1u << tun_band(RadioManagement_GetTXDialFrequency()));
    CHECK(raised_note() != NULL && raised_note() == NULL, "said on every other band: said here once");
    raised_said = 0;
    Pmr171Tuner_RaisedSaid();
    CHECK(raised_said == 1u << tun_band(RadioManagement_GetTXDialFrequency()) && raised_note() == NULL, "said by the panel: not said again");
    step_kept = fl; raised_said = 0;
    CHECK(raised_note() == NULL, "at the floor: nothing to say");
    step_kept = 5; pmr171_low_power = 1;
    CHECK(raised_note() == NULL, "Low power on: not raised");
    pmr171_low_power = 0; raised_said = 0; watts_on = 1; pmr171_pwr_w = 10; watts_floor = 42;
    rn = raised_note();
    CHECK(rn != NULL && !strcmp(rn, "Power 4.2 W: tuner's lowest") && raised_note() == NULL, "watts: the floor's watts, said once");
    watts_on = 0; pmr171_pwr_w = 0; step_now = 0; step_kept = 0; raised_said = 0;

    /* fix-364c (review-364-2, medium 1): the tuner's own tune never keys its step over the user's Watt protection. 40 m's
     * tune step gave 4.3 W: a limit of 4 refuses it with what it needs, 5 lets it key; Low power and the range don't matter */
    for (unsigned lp = 0; lp < 2u; lp++) for (unsigned rg = 0; rg < 2u; rg++) {
        reset(0);
        pmr171_tuner_on = 1; step_kept = 5; pmr171_watt_w = 4; pmr171_low_power = (uint8_t)lp; pmr171_txcal.range = (uint8_t)rg;
        tick();
        const char *k = Pmr171Tuner_Key(1);
        CHECK(k && !strcmp(k, "Tune needs 5 W: see Watt protection"), "TUNE over the limit: refused at the press, with why");
        k = Pmr171Tuner_CatKey(1);   /* fix-364d (review-364-3, low 2): asked for by CAT, the same note */
        CHECK(k && !strcmp(k, "Tune needs 5 W: see Watt protection"), "CAT's tune over the limit: the key's note");
        for (unsigned i = 0; i < 300u; i++) tick();
        CHECK(keyups == 0u && !Pmr171Tuner_Busy(), "TUNE over the limit: no key-up");
        pmr171_watt_w = 5;
        k = Pmr171Tuner_Key(1);
        CHECK(k && !strcmp(k, "Tuning at tune step: TUNE stops"), "TUNE at the limit: starts");
        for (unsigned i = 0; i < 300u && keyups == 0u; i++) tick();
        CHECK(keyups == 1u, "TUNE at the limit: keyed");
        run();
        CHECK(Pmr171Tuner_CatKey(0) == NULL && pmr171_tuner_on == 0, "CAT's short press: the tuner off, no note");
        reset(0);
        pmr171_tuner_on = 1; pmr171_watt_w = 5;
        tick();
        CHECK(Pmr171Tuner_CatKey(1) == NULL, "CAT's tune at the limit: no note");
        for (unsigned i = 0; i < 300u && keyups == 0u; i++) tick();
        CHECK(keyups == 1u, "CAT's tune at the limit: keyed");
        run();
    }
    pmr171_low_power = 0; pmr171_txcal.range = 0;
    /* the limit lowered after the start (a link's set): no key-up over it */
    reset(0);
    pmr171_tuner_on = 1; pmr171_watt_w = 20;
    tick();
    (void)Pmr171Tuner_Key(1);
    tick();
    CHECK(Pmr171Tuner_Busy() && keyups == 0u, "started under a limit of 20 W, not keyed yet");
    pmr171_watt_w = 4;
    for (unsigned i = 0; i < 300u; i++) tick();
    CHECK(keyups == 0u && !Pmr171Tuner_Busy(), "the limit lowered before the key-up: the tune stops, no key-up");
    /* the auto tune: the send goes on, the note comes once after it, and later sends don't ask again */
    auto_reset(TXSW_BY_LINE);
    step_kept = 5; raised_said = ~0u;
    for (unsigned send = 0; send < 4u; send++) {
        auto_tx(3.0f, 6u);
        CHECK(ts.txrx_mode == TRX_MODE_TX && !ts.tune && (send == 0u) == (auto_pend != 0), "auto over the limit: the send goes on, asked for once");
        ts.txrx_mode = TRX_MODE_RX;
        unsigned said = 0;
        for (unsigned i = 0; i < 300u; i++) {
            now_ms += 10u;
            const char *t = Pmr171Tuner_Tick(now_ms);
            said += t && !strcmp(t, "Tune needs 5 W: see Watt protection");
        }
        CHECK(said == (send == 0u) && keyups == 0u && !Pmr171Tuner_Busy(), "auto over the limit: said once, never keyed");
    }
    pmr171_watt_w = 5;   /* raised: the next send at SWR 3 tunes, with no dial move */
    auto_tx(3.0f, 6u);
    CHECK(auto_pend && auto_unkey(), "the limit raised: the next send's auto tune starts");
    pmr171_watt_w = 50; step_kept = 0; raised_said = 0;

    /* the tick's TX check (tun_start): on the TX VFO in split, with XIT in receive, with the CW offset */
    reset(1);
    refused("split TUNE: the TX check on the TX VFO");
    reset(0);
    xit = 2000;
    refused("XIT TUNE: the TX check on the dial plus XIT");
    reset(0);
    cw_off = 700;
    refused("CW TUNE: the TX check on the dial plus the CW offset");
    reset(1);
    xit = -1500;
    cw_off = 700;
    refused("split, XIT and CW TUNE: the TX check on the TX VFO plus both");

    /* split, TUNE, allowed: keyed on the TX VFO, the tune's band 20 m; saved to 20 m, 40 m's match kept */
    reset(1);
    put_rec(b40, 130u);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run();
    const uint8_t r2 = end_res_now(&band, NULL);
    printf("split tune: result %u, %u readings\n", (unsigned)r2, (unsigned)tn.reads);
    CHECK(chk_n >= 1u && chk_all == tx_dial, "split tune: the TX check on the TX VFO");
    CHECK(keyups >= 1u && keyed_hz == tx_dial, "split tune: keyed on the TX VFO");
    CHECK(band == b20 && tn.band == b20, "split tune: the tune's band is the TX VFO's");
    CHECK(r2 == TUN_RES_MATCHED, "split tune: a match found");
    CHECK(mem_has(b20) && rec_has(b20), "split tune: the match saved to the TX VFO's band");
    CHECK(mem_has(b40) && rec_has(b40), "split tune: the RX VFO's band's match kept");

    /* split, XIT and CW, allowed: every check on the same frequency in RX and keyed, keyed on the TX VFO plus XIT */
    reset(1);
    xit = 2000;
    cw_off = 700;
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run();
    (void)end_res_now(&band, NULL);
    CHECK(chk_n >= 1u && chk_all == want_hz(), "split, XIT and CW tune: one TX check frequency, the carrier's");
    CHECK(keyups >= 1u && keyed_hz == tx_dial + 2000u && band == b20 && mem_has(b20) && !mem_has(b40),
          "split, XIT and CW tune: keyed on the TX VFO plus XIT, saved to 20 m");

    /* the TUNE key: split, the match recalled is the TX VFO's band's (long TUNE, and the tuner switched on) */
    reset(1);
    put_rec(b20, 125u);
    tick();
    CHECK(strcmp(Pmr171Tuner_Key(1), tun_key_text(TUN_KEY_RECALL)) == 0, "split long TUNE: the TX VFO's band's match");
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b20 && keyups == 0u, "split long TUNE: 20 m's match switched in, no carrier");
    reset(1);
    put_rec(b20, 125u);
    tick();
    (void)Pmr171Tuner_Key(0);
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b20, "split, tuner on: 20 m's match recalled");
    /* the recall follows a split change in RX: split off, 40 m (nothing stored): bypassed */
    split = 0;
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_BYPASSED, "split off: 40 m has no match, bypassed");

    /* split, auto: the trigger counts in TX on the TX VFO; the tune after the unkey checks the TX VFO */
    reset(1);
    refuse_hz = tx_dial;
    pmr171_tuner_on = 1;
    pmr171_tuner_auto = 20u;   /* above SWR 2 */
    tick();
    ts.txrx_mode = TRX_MODE_TX;
    df.tune_new = tx_dial;
    for (unsigned k = 0; k < 8u; k++) { feed(3.0f); tick(); }
    ts.txrx_mode = TRX_MODE_RX;
    df.tune_new = rx_dial;
    run();
    CHECK(chk_n >= 1u && chk_all == tx_dial, "split auto tune: the TX check on the TX VFO");
    CHECK(end_res_now(NULL, NULL) == TUN_RES_POLICY && keyups == 0u, "split auto tune: refused on the TX VFO, no key-up");

    /* finding 1: a change between the tune's start and its key-up stops it, no carrier, nothing saved */
    reset(1);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    split = 0;   /* split off (CAT or the menu) while the relays get ready */
    run();
    CHECK(keyups == 0u && end_res == TUN_RES_STOP, "split off before the key-up: the tune stopped, no carrier");
    CHECK(!mem_has(b20) && !mem_has(b40) && !rec_has(b20), "split off before the key-up: no match saved");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    rx_dial = df.tune_new = 14200000u;   /* the dial moved to 20 m */
    run();
    CHECK(keyups == 0u && end_res == TUN_RES_STOP && !mem_has(b40) && !mem_has(b20),
          "dial to another band before the key-up: the tune stopped, nothing saved");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    rx_dial = df.tune_new = 7150000u;   /* 50 kHz on the same band: outside the reach (35.5 kHz at 7.1 MHz) */
    CHECK(7150000u - tn.hz > tun_reach_hz(&tn, tn.hz), "50 kHz is outside the reach");
    run();
    CHECK(keyups == 0u && end_res == TUN_RES_STOP && !mem_has(b40) && !rec_has(b40),
          "dial 50 kHz on the same band before the key-up: the tune stopped, nothing saved");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    rx_dial = df.tune_new = 7110000u;   /* 10 kHz: within the reach, and still a move */
    CHECK(7110000u - tn.hz <= tun_reach_hz(&tn, tn.hz), "10 kHz is within the reach");
    run();
    /* fix-133-13 (master's tuner.c, the glue's .hz): any move in the gaps ends the tune, within reach too */
    CHECK(keyups == 0u && end_res == TUN_RES_STOP && !mem_has(b40) && !rec_has(b40),
          "dial 10 kHz before the key-up: the tune stopped, nothing saved (fix-133-13)");

    /* no split, XIT or CW: as before, the dial */
    reset(0);
    refused("no split TUNE: the dial checked and refused");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run();
    (void)end_res_now(&band, NULL);
    CHECK(chk_n >= 1u && chk_all == rx_dial && keyed_hz == rx_dial && band == b40 && mem_has(b40) && rec_has(b40),
          "no split tune: on the dial, 40 m");
    reset(0);
    put_rec(b40, 125u);
    tick();
    (void)Pmr171Tuner_Key(0);
    tick();
    (void)end_res_now(&band, &state);
    CHECK(state == TUN_MATCHED && band == b40, "no split, tuner on: 40 m's match recalled");

    /* refusal-ends-tune (tx-integration-review-2, M1): a key-up refused for any reason (the TX policy, FM open,
     * hop, crypt, busy: the TX switch's answer) ends the tune.  It is never asked again, so it can't key once
     * the refusal's condition clears (here: at the next ask); the user presses TUNE again. */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    refuse_n = 1;
    (void)Pmr171Tuner_Key(1);
    run();
    printf("refused key-up: %u asked, %u keyed, end %u\n", refusals, keyups, (unsigned)end_res_now(NULL, NULL));
    CHECK(refusals == 1u && keyups == 0u && end_res_now(NULL, NULL) == TUN_RES_UNKEYED,
          "a refused key-up ends the tune: asked once, never keyed");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    refuse_n = 1000u;
    (void)Pmr171Tuner_Key(1);
    run();
    CHECK(refusals == 1u && keyups == 0u && end_res_now(NULL, NULL) == TUN_RES_UNKEYED,
          "a key-up refused on and on: asked once");

    /* ptt-stops-send: a tune for a send's key-up; the PTT that stops the send (its line then reads as up) ends the tune */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    CHECK(Pmr171Tuner_Busy(), "a tune runs");
    mic_stop = 1;
    for (unsigned i = 0; i < 50u; i++) tick();
    CHECK(!Pmr171Tuner_Busy() && !ts.tune && !ts.ptt_req && end_res_now(NULL, NULL) == TUN_RES_PTT, "the stopping press ends it, no request left");
    mic_stop = 0;
    /* Aram's review of #233 (140222183), point 1: TX up for another source (the dit paddle's CW, an FT8, APRS
     * or keyer hold, USB VOX: none of them in .ptt) when the tune would key.  The tune ends as for PTT and never
     * keys: that TX is left as it is, not made the tune's carrier. */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    /* the engine asks to key (tuner.c's P_KEY, 2) while the glue waits for the relays to settle */
    for (unsigned i = 0; i < 2000u && tn.phase != 2u && keyups == 0u; i++) tick();
    CHECK(tn.phase == 2u && !rly_quiet() && keyups == 0u, "the tune waits on the relays to key");
    ts.txrx_mode = TRX_MODE_TX;   /* keyed by another source: ts.tune stays 0 */
    for (unsigned i = 0; i < 200u; i++) tick();
    CHECK(keyups == 0u && !ts.tune && ts.txrx_mode == TRX_MODE_TX && !Pmr171Tuner_Busy()
          && end_res_now(NULL, NULL) == TUN_RES_PTT, "another source's TX in a tune: ended as PTT, not taken over");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    tick();
    CHECK(pend_start && !tuning && keyups == 0u, "the tune's start pending (relays to bypass first)");
    ts.txrx_mode = TRX_MODE_TX;   /* keyed by another source before the tune started (pend_start) */
    for (unsigned i = 0; i < 200u; i++) tick();
    CHECK(keyups == 0u && !ts.tune && ts.txrx_mode == TRX_MODE_TX && !Pmr171Tuner_Busy(),
          "another source's TX before the tune's start: ended, not taken over");
    ts.txrx_mode = TRX_MODE_RX;
    for (unsigned i = 0; i < 200u; i++) tick();
    CHECK(keyups == 0u && !Pmr171Tuner_Busy(), "that TX over: the ended tune doesn't come back");
    /* review-app-next-1, finding 1: a start waits for its tick; a TX that comes up before that tick (a PTT, or
     * UHSDR's own TUNE carrier) drops it, and the tune never keys by itself after that TX's unkey */
    for (unsigned k = 0; k < 2u; k++) {
        reset(0);
        pmr171_tuner_on = 1;
        tick();
        (void)Pmr171Tuner_Key(1);
        CHECK(start_req && !pend_start, "the TUNE key's start waits for its tick");
        ts.txrx_mode = TRX_MODE_TX;
        ts.tune = k != 0u;
        now_ms += 10u;
        const char *const said = Pmr171Tuner_Tick(now_ms);
        CHECK(said && !strcmp(said, tun_result_text(TUN_RES_PTT)), "a TX before the start's tick: the PTT's message");
        CHECK(!start_req && !Pmr171Tuner_Busy() && end_res_now(NULL, NULL) == TUN_RES_PTT, "a TX before the start's tick: the start dropped, ended as PTT");
        for (unsigned i = 0; i < 300u; i++) tick();
        CHECK(ts.txrx_mode == TRX_MODE_TX && ts.tune == (k != 0u), "that TX goes on as it was");
        ts.txrx_mode = TRX_MODE_RX;
        ts.tune = 0;
        for (unsigned i = 0; i < 500u; i++) tick();
        CHECK(keyups == 0u && !Pmr171Tuner_Busy(), "that TX over: the tune doesn't key by itself");
    }
    /* auto tune's start has no such wait (its own tick starts it), and a TX that comes up while its relays are being
     * set drops it the same way */
    auto_reset(TXSW_BY_LINE);
    auto_tx(3.0f, 6u);
    CHECK(auto_unkey() && pend_start && !start_req && keyups == 0u, "auto tune's start pending after the unkey");
    keyup_by = TXSW_BY_CAT;
    auto_tx(3.0f, 300u);
    CHECK(!Pmr171Tuner_Busy() && !ts.tune && ts.txrx_mode == TRX_MODE_TX, "a TX before auto tune's key-up: its start dropped");
    ts.txrx_mode = TRX_MODE_RX;
    for (unsigned i = 0; i < 500u; i++) tick();
    CHECK(keyups == 0u && !Pmr171Tuner_Busy() && !auto_pend, "that TX over: auto tune doesn't key by itself");
    /* the dit paddle pressed in a tune's gap, before its CW is up: PTT */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    dit = 1;
    tick();
    tick();
    dit = 0;
    CHECK(keyups == 0u && !Pmr171Tuner_Busy() && end_res_now(NULL, NULL) == TUN_RES_PTT, "the dit paddle: PTT");

    /* Aram's review of #233, points 2 and 4: only the operator's own lines (the mic's PTT line, the paddle) arm an
     * auto tune; any other key-up's tag, a future Request_TxOn caller's included (OTHER), never does */
    {
        char m[96];
        const uint8_t op[2] = { TXSW_BY_LINE, TXSW_BY_PADDLE };
        const char *const opn[2] = { "the PTT line", "the paddle" };
        for (unsigned k = 0; k < 2u; k++) {
            auto_reset(op[k]);
            auto_tx(3.0f, 6u);
            snprintf(m, sizeof m, "%s at SWR 3: auto_pend set", opn[k]);
            CHECK(auto_pend, m);
            snprintf(m, sizeof m, "%s at SWR 3: an auto tune after the unkey", opn[k]);
            CHECK(auto_unkey(), m);
        }
        const uint8_t held[4] = { TXSW_BY_OTHER, TXSW_BY_CAT, TXSW_BY_VOX, TXSW_BY_TUNE };
        const char *const hn[4] = { "another caller (OTHER)", "CAT", "VOX", "TUNE" };
        for (unsigned k = 0; k < 4u; k++) {
            auto_reset(held[k]);
            auto_tx(3.0f, 6u);
            snprintf(m, sizeof m, "%s at SWR 3: auto_pend not set", hn[k]);
            CHECK(!auto_pend, m);
            snprintf(m, sizeof m, "%s at SWR 3: no auto tune after the unkey", hn[k]);
            CHECK(!auto_unkey() && keyups == 0u, m);
        }
        /* a hold that appears mid key-up (CAT's PTT) drops auto_pend, and the rest of that key-up stays held */
        auto_reset(TXSW_BY_LINE);
        auto_tx(3.0f, 6u);
        CHECK(auto_pend, "the PTT line at SWR 3: auto_pend set");
        cat_ptt = 1;
        tick();
        CHECK(!auto_pend, "CAT's PTT mid key-up: auto_pend dropped");
        cat_ptt = 0;
        auto_tx(3.0f, 6u);
        CHECK(!auto_pend, "CAT's PTT gone: the rest of that key-up still held");
        CHECK(!auto_unkey() && keyups == 0u, "a hold mid key-up: no auto tune after the unkey");
        /* the next operator key-up arms again; the dropped trigger used this part (once per part, tun_auto_want),
         * so the next key-up starts with the part forgotten, as after a dial move */
        tn.auto_band = TUN_NO_BAND;
        auto_tx(3.0f, 6u);
        CHECK(auto_pend && auto_unkey(), "the next key-up from the PTT line: an auto tune");
    }
    /* point 6: the strip's T shows auto tune armed (Pmr171Tuner_AutoArmed): the tuner on and Auto tune at SWR not off */
    auto_reset(TXSW_BY_LINE);
    CHECK(Pmr171Tuner_AutoArmed(), "the tuner on, auto at SWR 2.0: armed");
    pmr171_tuner_auto = PMR171_TUNER_AUTO_OFF;
    CHECK(!Pmr171Tuner_AutoArmed(), "Auto tune at SWR off: not armed");
    pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
    pmr171_tuner_on = 0;
    CHECK(!Pmr171Tuner_AutoArmed(), "the tuner off: not armed");

    printf("tuner glue: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
