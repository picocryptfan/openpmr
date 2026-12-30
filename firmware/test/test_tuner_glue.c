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
#include <complex.h>
#undef I            /* the glue's own names first; _Complex_I below */
void Pmr171WsprTx_Stop(void);
int wspr_stops;
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return 0; }
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
#include GLUE_SRC

static int checks, failed;
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

/* ---- the radio, as the glue sees it ---- */
struct stub_ts ts;
volatile uint8_t pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
struct stub_df df;
/* the tune's CW carrier (#27): the mode set and given back, the filter path kept */
#ifndef TUNEOFF   /* test_tuneoff.c takes this file with the PTT stop, the sweep and the PTT handler as they are */
void RadioManagement_SetDemodMode(uint8_t m) { if (ts.txrx_mode != TRX_MODE_TX) ts.dmod_mode = m; }   /* #311: refused keyed */
static int unkey_late;   /* keyed-mode: the tune's off leaves TX, as when the switch can't run at once (once per count) */
static unsigned switches;
static int no_switch;   /* review-333-3 L2: no TX/RX switch possible (an interrupt, the switch running) */
bool RadioManagement_SwitchTxRx_Possible(void) { return !no_switch; }
void RadioManagement_SwitchTxRx(uint8_t m, bool t) { (void)t; ts.txrx_mode = m; switches++; }
#endif
void UiDriver_UpdateDisplayAfterParamChange(void) {}
void AudioDriver_SetProcessingChain(uint8_t m, bool r) { (void)m; (void)r; }
uint16_t AudioFilter_GetFilterModeFromDemodMode(uint8_t m) { (void)m; return 0; }
bool AudioFilter_IsApplicableFilterPath(const uint16_t q, const uint16_t fm, const uint8_t p) { (void)q; (void)fm; (void)p; return true; }
struct rfp_board pmr171_board = { TUN_PMR171, 2 };   /* the known PMR-171 row (rfp_board.c) */
txsw_cal_t pmr171_txcal = { .ok = 1, .range = 0 };   /* fix-364: the power range the readings came from */
uint8_t pmr171_watt_w = 50;
uint8_t pmr171_tot_timer;
#include "meters.h"
static int raw_known, raw_rest = 1, restarts;   /* tune-wire: the raw-count curve is measured; its rest counts are in */
static float raw_f = 60.0f, raw_r = 60.0f, rx_volts = 13.0f;
int Pmr171Meters_RawKnown(void) { return raw_known; }
int Pmr171Meters_RawRest(float *f, float *r) { *f = *r = 60.0f; return raw_rest; }
void Pmr171Meters_RawNow(float fr, float rr, meters_raw_t *r) { meters_raw_swr(METERS_PMR171, 2, raw_f, raw_r, fr, rr, r); }
float Pmr171Meters_RxVolts(void) { return rx_volts; }
static uint32_t tx_10mv;     /* the supply read while keyed */
uint32_t Pmr171Meters_Supply10mv(void) { return tx_10mv; }
void Pmr171Meters_PwrRestart(void) { restarts++; }
static int split;
static uint32_t rx_dial, tx_dial;           /* the RX VFO's and the TX VFO's dial */
static int32_t xit, cw_off;                 /* R/X's XIT; the CW carrier's offset from the dial (0 outside CW) */
static uint32_t chk_hz, chk_all, refuse_hz; /* the last TX check's frequency; every check's (1: they differ); the one TX Lock refuses */
static unsigned chk_n, keyups;
static uint32_t refuse_over;          /* and every frequency past it (test_tuneoff) */
static bool refuse_every;             /* TX Lock on: every check refused (test_tuneoff) */
static unsigned refuse_n, refusals;   /* refusal-ends-tune: key-ups to refuse, as the TX switch does; refused so far */
static uint32_t keyed_hz;

uint32_t Pmr171UiKeys_KeyUpHz(void) { return RadioManagement_GetTXDialFrequency() + (uint32_t)(ts.txrx_mode == TRX_MODE_TX ? 0 : xit); }
uint32_t RadioManagement_GetTXDialFrequency(void)   /* as radio_management.c: in RX, split's TX VFO; else the dial */
{
    return ts.txrx_mode != TRX_MODE_TX && split ? tx_dial : df.tune_new;
}
#ifndef TUNEOFF
static uint32_t now_ms, drive_at;
static unsigned kup;                     /* the time a key-up holds the main loop before its drive, ms (review of 28 Dec 2026: 160 at least) */
static uint8_t tune_step_back = 0xFFu;   /* fix-333-4: a tune keyed outside the tuner glue: the user's step its off puts back */
bool RadioManagement_Tune(bool on)                  /* SwitchTxRx: keyed on the TX VFO's dial (split) plus XIT */
{
    if (on && raw_known) { ts.power_temp = ts.power_level; ts.power_level = ts.tune_power_level; }   /* tune-wire: as SwitchTxRx */
    if (!on && raw_known && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT) ts.power_level = ts.power_temp;
    if (on && refuse_n) { refuse_n--; refusals++; return false; }   /* refused: RX as it was */
    if (!on && unkey_late) { unkey_late--; return ts.txrx_mode == TRX_MODE_TX; }   /* off asked, TX still on: ts.tune stays,
                                                                     * as the real one returns (review-333-3 L3) */
    if (!on && ts.txrx_mode == TRX_MODE_TX) switches++;             /* the real off unkeys by the TX switch */
    if (!on && tune_step_back != 0xFFu) { ts.power_level = tune_step_back; tune_step_back = 0xFFu; }   /* its power_temp back */
    if (on && raw_known) { now_ms += kup; drive_at = now_ms; }
    ts.txrx_mode = on ? TRX_MODE_TX : TRX_MODE_RX;
    df.tune_new = on ? (split ? tx_dial : rx_dial) + (uint32_t)xit : rx_dial;
    if (on) { keyups++; keyed_hz = df.tune_new; }
    return on;
}
#endif
static uint8_t level_min;                                  /* 24 in steps */
uint8_t RadioManagement_PowerLevelMin(void) { return level_min; }
static uint8_t step_kept;                                  /* tuner-floor: the kept step */
uint8_t RadioManagement_PowerStepSet(void) { return step_kept; }   /* UHSDR levels: a tune at the lowest level, as before */
static uint8_t step_now;                                   /* tuner-floor: the step in effect, 0 not in steps */
uint8_t RadioManagement_PowerStepDrive(uint8_t set) { (void)set; return step_now; }
uint16_t pmr171_pwr_w;                                     /* power in watts, 0 steps */
static int watts_on;                                       /* the band runs on watts */
int Pmr171EepromCal_PwrWOn(uint32_t f) { (void)f; return watts_on; }
static uint16_t keyed_dw, trip_dw;                         /* watts-screen: what a key-up gives, and the SWR trip's floor */
uint16_t Pmr171EepromCal_KeyedDw(uint32_t f, uint8_t *most) { (void)f; *most = 0; return keyed_dw; }
uint16_t Pmr171Meters_TripFloorDw(uint32_t f) { (void)f; return trip_dw; }
int Pmr171EepromCal_PwrWBuilt(uint32_t f) { (void)f; return 0; }   /* watts-power: by the user's own table here */
static uint16_t watts_floor;
static uint8_t watts_max;                                  /* a table for test_tuneoff and the sweep's cap: a step's watts (0.1 W), 0 over this step; 0 no table */
static uint16_t step_dw(uint8_t st) { return st > watts_max ? 0u : st < 7u ? 10u : (uint16_t)((st * st * 22u + 99u) / 100u); }   /* from 1 W; step 14 4.4 W */
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t f, uint8_t fl) { (void)f; return !fl ? 0u : watts_max ? step_dw(fl) : watts_floor; }
uint16_t Pmr171EepromCal_PwrWTune(uint32_t f, uint8_t st) { return Pmr171EepromCal_PwrWFloor(f, st); }
#ifndef TUNEOFF
static int dah;   /* tune-outside-3: PTT's and the dah paddle's line */
bool Board_PttDahLinePressed(void) { return dah != 0; }
#endif
static int mic_stop;   /* the PTT press that stopped a send (pmr171_pttstop_glue.c), whose line reads as up */
#ifndef TUNEOFF
_Bool Pmr171PttStop_Taken(void) { return mic_stop != 0; }
void Pmr171PttStop_NewCarrier(void) { }
_Bool Pmr171PttStop_ProgramStops(void) { return 0; }   /* a program's PTT off over a tune: test_tuneoff.c */
#endif
static int dit;   /* Aram's review of #233, point 1: the dit paddle's line */
bool Board_DitLinePressed(void) { return dit != 0; }
static int cat_ptt;   /* Aram's review of #233, point 4: CAT's PTT, a hold that can appear mid key-up */
#ifndef TUNEOFF
bool CatDriver_CatPttActive(void) { return cat_ptt != 0; }
void CatDriver_DropPtt(void) { cat_ptt = 0; }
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
    return refuse_every || hz == refuse_hz || (refuse_over && hz > refuse_over) ? TXP_REFUSED_TX_LOCK : TXP_OK;
}
static int latched;   /* txprotect's latch: test_tuneoff */
static int hold;   /* ctl-tune: what the key-up's protection answers (an SWR trip's hold) */
int Pmr171TxProtect_KeyUp(void) { return hold ? hold : latched; }
static int tx_off, keyed_any, late_n, late_port, late_why, pushes;   /* ctl-tune: TX disabled; keyed on any route; the late refusals */
static int held_level;                   /* a hot PA's or the duty cap's, 0 none */
int Pmr171TxProtect_LevelHeld(void) { return held_level; }
#ifndef TUNEOFF
bool RadioManagement_IsTxDisabled(void) { return tx_off != 0; }
#endif
int Pmr171TxRefuse_Keyed(void) { return keyed_any; }
void Pmr171Oproto_TuneRefused(int port, int why) { if (port >= 0) { late_n++; late_port = port; late_why = why; } }
int Pmr171Oproto_PushTuner(void) { pushes++; return 1; }
#ifndef TUNEOFF
int Pmr171Oproto_PttActive(void) { return 0; }
#endif
static sws_t sweep_st;
static int sweeping;   /* an SWR sweep runs */
#ifndef TUNEOFF
const sws_t *Pmr171SwrSweep_State(void) { return sweeping ? &sweep_st : NULL; }
_Bool sws_running(const sws_t *s) { return s == &sweep_st; }   /* swrsweep.c isn't linked here */
void Pmr171SwrSweep_PowerOff(void) { }
#endif
void Pmr171MainView_TunerIcon(void) { }
int Pmr171Codec_BusFree(void) { return 1; }
static int chan_txoff, scanning, applying;   /* ctl-tune */
int Pmr171ChanUi_TxOff(void) { return chan_txoff; }   /* chan-txoff (#251): no channel with its TX off here */
void Pmr171TxRefuse_Note(uint8_t reason) { (void)reason; }
void Pmr171Expander_WaitMs(unsigned ms) { (void)ms; }
int Pmr171TxSwitch_VuPath(uint32_t hz) { (void)hz; return 0; }   /* relay-rest-hf (#255): every frequency here is HF */
/* recall-keyed (#260): no scan, nothing waiting to apply here (TxOff and Note are stubbed above) */
int Pmr171ChanUi_Scanning(void) { return scanning; }
int Pmr171ChanUi_KeyUpWait(void) { return applying; }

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
_Bool Pmr171Hell_Keyed(void) { return 0; }
int Pmr171Keyer_Holding(void) { return 0; }
/* sweep-fix-3: where the pulses put the relays (bit: relay), pulses while in TX, and writes to fail */
static uint32_t coils;
static unsigned pulses_keyed, pulse_fail;
expander_status_t expander_relay_pulse(expander_t *ex, const exp_relay_wiring_t *w, unsigned g, uint8_t code,
                                       void (*wait_ms)(unsigned ms))
{
    (void)ex; (void)w; (void)wait_ms;
    pulses_keyed += ts.txrx_mode == TRX_MODE_TX;
    if (pulse_fail) { pulse_fail--; return EXP_IO; }
    for (unsigned n = 0; n < rly.map->n; n++)
        for (unsigned on = 0; on < 2u; on++)
            if (tun_rly_group(rly.map, n) == g && tun_rly_code(rly.map, n, on) == code)
                coils = (coils & ~(1u << n)) | on << n;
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
#ifdef TUNEOFF
static uint32_t now_ms;
#endif
SWRMeter swrm = { 5.0f, 1.2f };           /* tune-outside-2: the watts the radio's meter shows */
#ifndef TUNEOFF
uint32_t HAL_GetTick(void) { return now_ms; }
#endif
#ifdef TUNEOFF
static uint32_t drive_at;
#endif
                                           /* tune-outside: the drive's start; the TX pins and the bias put low; the table; the key */
static unsigned pins_low, bias_low;
static uint16_t out_table[31];
static int tune_down;
uint32_t Pmr171TxProtect_DriveMs(void) { return drive_at; }
void Pmr171TxSwitch_PinsLow(void) { pins_low++; }
void Board_SetPaBiasValue(uint16_t v) { bias_low += v == 0u; }
uint16_t Pmr171EepromCal_StepDw(uint32_t f, uint8_t st) { (void)f; return st < 31u ? out_table[st] : 0u; }
static uint16_t sweep_table[31];           /* sweep-fix: the watts table's figures for the SWR sweep, 0 none */
uint16_t Pmr171EepromCal_SweepDw(uint32_t f, uint8_t st) { (void)f; return st < 31u ? sweep_table[st] : 0u; }
int Pmr171Keys_TuneHeld(void) { return tune_down; }
/* tune-watts: a watts table that serves the band: what the carrier gives there, 0 none (test_pwrcap_glue has the real one) */
static uint16_t w_gives, w_start_hz, w_dw;
static uint8_t w_held, w_no;
static unsigned w_starts, w_ends, w_end_tx, w_back;
uint16_t Pmr171EepromCal_OutGives(uint32_t f, uint16_t dw, uint8_t *held) { (void)f; *held = w_held; return w_gives < dw ? w_gives : dw; }
int Pmr171EepromCal_OutStart(uint32_t f, uint16_t dw) { if (w_no || !w_gives) return 0; w_start_hz = (uint16_t)(f / 10000u); w_dw = dw; w_starts++; return 1; }
static uint16_t w_air; static unsigned w_moves, w_wrong;    /* tune-out-two: the watts on the air; moves with the levels not the user's */
static const double w20[31] = { 0, .001, .001, .001, .002, .007, .014, .03, .06, .14, .36, .79, 1.44, 2.6, 3.9, 6.6, 8.6, 10, 12, 13, 14, 14, 14, 15, 15, 16, 16, 16, 16, 16, 16 };
uint16_t Pmr171EepromCal_StepWatts(uint32_t f, pwrtab_kind_t k, uint8_t st) { (void)f; (void)k; return w_gives && st < 31u ? (uint16_t)(w20[st] * 10 + 0.5) : 0u; }
void Pmr171EepromCal_OutEnd(void) { w_air = 0; w_ends++; w_end_tx += ts.txrx_mode == TRX_MODE_TX; }
void Pmr171TxProtect_RestoreNow(void) { w_back++; }
#ifndef TUNEOFF
static unsigned w_sets; static uint8_t w_level, s_held;     /* s_held: a level a protection holds, 0 none */
const BandInfo *RadioManagement_GetBand(uint32_t f) { (void)f; return NULL; }
bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t lvl) { (void)b; w_sets++; w_level = lvl; if (raw_known) ts.power_level = lvl > s_held ? lvl : s_held; return true; }
void RadioManagement_TuneMove(const BandInfo *b, uint8_t lvl)
{
    (void)b; w_moves++; w_air = w_dw;
    w_wrong += ts.txrx_mode != TRX_MODE_TX || ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT || (!s_held && lvl != ts.power_temp);
    ts.power_level = lvl > s_held ? lvl : s_held;
}
#endif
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
static void run_level(void)   /* run, the radio's level following the tune's as RadioManagement_Tune sets it (in steps) */
{
    unsigned i = 0;
    do {
        if (ts.txrx_mode == TRX_MODE_TX && ts.tune) {
            ts.power_level = ts.tune_power_level;
            feed(rly.latched == rly.want && tn.state == TUN_TUNING && tn.sk_byp ? 3.0f : 1.2f);
        }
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

/* ---- ctl-tune (#241): a link's Tune and Stop ---- */
#define ERR(c, d) ((c) << 8 | (d))
static int idle(void) { return !start_req && !pend_start && !tuning && !recall_req && !ts.tune && ts.txrx_mode == TRX_MODE_RX; }
static void ticks(unsigned n) { while (n--) tick(); }
static void t_link(void)
{
    uint8_t s;
    /* a start: the answer says tuning at once, the tune runs to its end as the key's does */
    reset(0);
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && keyups == 0u, "a link's start is taken");
    CHECK(end_res_now(NULL, &s) == TUN_RES_NONE && s == TUN_TUNING, "its answer says tuning, before the tick takes it up");
    pushes = 0; tick();
    CHECK(pushes == 1, "and it is pushed");
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && tune_src == 0, "its own start again: no press, the tune runs on");
    /* Aram's review of #414: another's tune is never answered as this link's */
    CHECK(Pmr171Tuner_LinkStart(1) == ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SENDING) && tune_src == 0, "another port's start: busy, the tune stays the first port's");
    run();
    CHECK(keyups > 0u && end_res_now(NULL, &s) == TUN_RES_MATCHED && s == TUN_MATCHED, "it ends matched");
    CHECK(tune_src == PMR171_TUNE_RADIO, "after its end no tune is a link's");
    /* a stored match: switched in, nothing keyed */
    const unsigned k0 = keyups;
    pmr171_tuner_on = 0; ticks(3);
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && !start_req, "a stored match: taken with no tune");
    ticks(5);
    CHECK(pmr171_tuner_on && end_res_now(NULL, &s) != 99u && s == TUN_MATCHED && keyups == k0, "the match is in, nothing keyed");

    /* TX lock and TX disabled: refused whole, a stored match included, before anything is set up */
    pmr171_tuner_on = 0; ticks(3);
    refuse_hz = rx_dial;
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, txr_wire(TXR_TX_LOCK)), "TX lock: the refusal says so");
    refuse_hz = 0; tx_off = 1;
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, txr_wire(TXR_TX_DISABLED)), "TX disabled: refused");
    CHECK(idle() && !pmr171_tuner_on, "with either, no match asked for and the tuner stays off");
    inited = 0;
    CHECK(Pmr171Tuner_LinkStart(0) != 0 && !inited, "nor is the tuner set up");
    tx_off = 0; inited = 1;
    ticks(5);
    CHECK(keyups == k0 && !pmr171_tuner_on, "and nothing happens later");

    /* every other refusal, at once, in its own words, nothing started */
    reset(0);
    const struct { int *v; int set, want; const char *what; } no[] = {
        { &keyed_any, 1, ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SENDING), "a key-up on any route" },
        { &sweeping, 1, ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SWEEP), "the SWR sweep" },
        { &scanning, 1, ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SCAN), "a scan" },
        { &applying, 1, ERR(OPE_BUSY, OPROTO_TUNE_BUSY_APPLY), "a change not applied yet" },
        { &chan_txoff, 1, ERR(OPE_TX_REFUSED, txr_wire(TXR_CHAN_TX_OFF)), "the channel's TX row off" },
        { &hold, TXPR_VSWR_HIGH, ERR(OPE_TX_REFUSED, txr_wire(TXR_VSWR_HIGH)), "an SWR trip's hold" },
    };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) {
        *no[i].v = no[i].set;
        CHECK(Pmr171Tuner_LinkStart(0) == no[i].want, no[i].what);
        CHECK(idle(), "refused: nothing started");
        *no[i].v = 0;
    }
    step_kept = 5;
    const uint8_t watt_w = pmr171_watt_w;   /* 40 m's tune step gives 4.0 W: 3 refuses it, 4 lets it start */
    pmr171_watt_w = 3;
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, OPROTO_TUNE_NO_WATTS) && idle(), "the tune's step over Watt protection");
    pmr171_watt_w = 4;
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && start_req && Pmr171Tuner_Stop(0) == 1, "5 W: taken");
    pmr171_watt_w = watt_w; step_kept = 0;
    ticks(5);
    spur_row = 0;   /* spur-guard: 10 m and 6 m not allowed: its own reason, not TX lock's */
    df.tune_new = rx_dial = 28400000u; ticks(2);
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, txr_wire(TXR_SPUR)) && idle(), "10 m not allowed: a link's Tune is refused as such");
    spur_row = 1;
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && Pmr171Tuner_Stop(0) == 1, "allowed: taken");
    ticks(5);
    df.tune_new = rx_dial = 145000000u; ticks(2);
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, OPROTO_TUNE_NO_RANGE) && idle(), "outside the tuner's range");
    reset(0);
    rly.failed = TUN_RLY_FALLBACK;
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, OPROTO_TUNE_NO_RELAYS) && idle(), "the relays failed");
    rly.failed = TUN_RLY_OK;
    ticks(200);
    CHECK(keyups == 0u, "no refused start keys later");

    /* refused between the answer and the tick: the port hears it, with the reason */
    CHECK(Pmr171Tuner_LinkStart(1) == 0, "taken");
    scanning = 1; late_n = 0; tick();
    CHECK(late_n == 1 && late_port == 1 && late_why == ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SCAN), "a scan started since: port 1 is told");
    scanning = 0; ticks(200);
    CHECK(keyups == 0u && idle(), "and it doesn't start when the scan ends");
    (void)Pmr171Tuner_Key(1);
    scanning = 1; late_n = 0; tick(); scanning = 0;
    CHECK(late_n == 0, "the radio's own key refused: no link is told");

    /* review-app-next-1, finding 1: another TX before the start's tick drops it, and the links hear that it ended, the
     * second time too, when nothing else in TUNER_STATE changed */
    reset(0);
    for (unsigned k = 0; k < 2u; k++) {
        CHECK(Pmr171Tuner_LinkStart(0) == 0 && start_req, "taken");
        ts.txrx_mode = TRX_MODE_TX;
        pushes = 0; late_n = 0; tick();
        CHECK(!start_req && end_res_now(NULL, &s) == TUN_RES_PTT && s != TUN_TUNING, "a TX before the app's start's tick: dropped, ended as PTT");
        CHECK(pushes == 1 && late_n == 0, "and that end is pushed");
        ticks(300);
        ts.txrx_mode = TRX_MODE_RX;
        ticks(500);
        CHECK(keyups == 0u && idle() && tune_src == PMR171_TUNE_RADIO, "that TX over: the app's tune doesn't key by itself");
    }

    /* Stop: before the tick, while the relays settle, and keyed */
    reset(0);
    CHECK(Pmr171Tuner_LinkStart(0) == 0 && Pmr171Tuner_Stop(1) == 0 && start_req, "port 1 lost control: port 0's start stays");
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 1 && end_res_now(NULL, &s) == TUN_RES_STOP && s != TUN_TUNING, "a stop before the tick: ended, stopped");
    ticks(200);
    CHECK(keyups == 0u && idle(), "and nothing keys");
    CHECK(Pmr171Tuner_LinkStart(0) == 0, "taken");
    tick();
    CHECK(pend_start && Pmr171Tuner_Stop(0) == 1, "its relays settling: port 0's control gone stops it");
    ticks(200);
    CHECK(keyups == 0u && idle() && end_res_now(NULL, NULL) == TUN_RES_STOP, "stopped, never keyed");
    CHECK(Pmr171Tuner_LinkStart(0) == 0, "taken");
    for (unsigned i = 0; i < 2000u && !ts.tune; i++) tick();
    CHECK(ts.tune && Pmr171Tuner_Stop(1) == 0 && Pmr171Tuner_Stop(0) == 1, "keyed: stopped by its own port only");
    ticks(2);
    CHECK(!ts.tune && ts.txrx_mode == TRX_MODE_RX && end_res_now(NULL, NULL) == TUN_RES_STOP, "off the air in two ticks");
    const uint8_t on = pmr171_tuner_on;
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 0 && pmr171_tuner_on == on && !stop_req, "nothing running: a stop is no press");
    /* a tune from the radio's own key is no link's, but any link's Stop ends it */
    reset(0);
    (void)Pmr171Tuner_Key(1);
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SENDING), "a link's start over it, before its tick: busy");
    run_to_start();
    CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_BUSY, OPROTO_TUNE_BUSY_SENDING) && tune_src == PMR171_TUNE_RADIO, "and while it runs: it stays the radio's");
    CHECK(Pmr171Tuner_Stop(0) == 0 && Pmr171Tuner_Stop(1) == 0 && !stop_req, "the radio's own tune: a link's loss leaves it");
    CHECK(Pmr171Tuner_Stop(PMR171_TUNE_ANY) == 1, "an app's Stop ends it");
    ticks(3);
    CHECK(idle(), "ended");
    reset(0);
}

#ifndef TUNEOFF
/* ---- tune-outside: a held TUNE as the carrier for an outside tuner ---- */
#define OCHECK(c, ...) do { char m_[160]; snprintf(m_, sizeof m_, __VA_ARGS__); CHECK(c, m_); } while (0)
static const char *said;
static void o_pass(float swr)   /* one 10 ms tick, a reading before it (0 none); each ms SysTick's */
{
    for (int i = 0; i < 10; i++) { now_ms++; Pmr171Tuner_OutTick1ms(); }
    if (swr > 0.0f && ts.txrx_mode == TRX_MODE_TX) feed(swr);
    const char *t = Pmr171Tuner_Tick(now_ms);
    if (t) said = t;
}
static int o_up(void) { return ts.txrx_mode == TRX_MODE_TX && ts.tune; }
static void o_idle(void)
{
    reset(0);
    pmr171_tuner_on = 0; pmr171_tune_hold = 1; pmr171_watt_w = 20; step_kept = 25; pmr171_low_power = 1; watts_on = 0; watts_max = 0;
    ts.vswr_protection_threshold = 3; spur_row = 1; refuse_every = 0; refuse_n = 0;
    memset(out_table, 0, sizeof out_table);
    out_table[10] = 25; out_table[12] = 42; out_table[13] = 55; out_table[14] = 70; out_table[20] = 150;
    tune_down = 0; said = NULL; out_miss = 0; swrm.fwd_pwr = 4.8f; scanning = applying = mic_stop = 0; pmr171_txcal.range = 0; pmr171_board.a = 2;
    for (int i = 0; i < 300; i++) o_pass(0.0f);
    keyups = 0; pins_low = bias_low = 0; said = NULL;
}
static void o_hold(void) { tune_down = 1; drive_at = now_ms; said = Pmr171Tuner_Key(PMR171_TUNE_KEY_HELD); }
static unsigned keyed_ms(float swr)   /* until it ends, 10 s at most */
{
    for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    unsigned ms = 0;
    while (o_up() && ms < 10000u) { o_pass(swr); ms += 10u; }
    return ms;
}
static void o_keyed(void)   /* keyed, 200 ms in */
{
    o_hold();
    for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    for (int i = 0; i < 20; i++) o_pass(2.0f);
    OCHECK(o_up() && keyups == 1u, "keyed");
}
static unsigned o_try(float swr, unsigned rest_ms)   /* one hold to its end, let go, rest_ms after it; the key-ups so far */
{
    o_hold(); (void)keyed_ms(swr); tune_down = 0;
    for (unsigned i = 0; i < rest_ms / 10u; i++) o_pass(0.0f);
    return keyups;
}
static void o_dial(uint32_t hz) { rx_dial = tx_dial = hz; df.tune_new = hz; for (int i = 0; i < 30; i++) o_pass(0.0f); }   /* and the band taken up */
static uint8_t o_no_table(uint32_t hz)   /* no points in the unit's table: the step it keyed at on hz's band, 0 none sent */
{
    o_idle(); memset(out_table, 0, sizeof out_table); o_dial(hz);
    return o_try(1.4f, 0u) ? out_step_n : 0u;
}
/* tune-outside-2: what ends it, or keeps it from starting: each its own line in the glue */
static void t_outside_ends(void)
{
    static const struct { int *flag; const char *what; } held[] = { { &cat_ptt, "CAT's PTT" }, { &dit, "the dit paddle" }, { &dah, "PTT's and the dah paddle's line" }, { &mic_stop, "a PTT that stopped a send" } };
    for (unsigned k = 0; k < 4u; k++) {
        o_idle(); o_keyed(); *held[k].flag = 1; o_pass(2.0f);
        OCHECK(!o_up() && !Pmr171Tuner_Busy(), "%s while keyed: off in the next tick", held[k].what);
        *held[k].flag = 0;
        o_idle(); *held[k].flag = 1; o_hold(); (void)keyed_ms(1.4f);
        OCHECK(keyups == 0u && end_res == TUN_RES_PTT, "%s before the key-up: none sent", held[k].what);
        *held[k].flag = 0;
    }
    o_idle(); o_keyed(); ts.ptt_req = true; o_pass(2.0f);
    OCHECK(!o_up() && !ts.ptt_req, "PTT while keyed: off in the next tick, and that press keys nothing");
    o_idle(); o_hold(); ts.ptt_req = true; (void)keyed_ms(1.4f); OCHECK(keyups == 0u, "PTT before the key-up: none sent"); ts.ptt_req = false;
    o_idle(); o_keyed(); df.tune_new += 1000u; o_pass(2.0f);
    OCHECK(!o_up(), "the dial moved while keyed: off in the next tick");
    o_idle(); o_keyed(); pmr171_tuner_on = 1; o_pass(2.0f);
    OCHECK(!o_up(), "the radio's tuner switched on while keyed: off in the next tick");
    o_idle(); scanning = 1; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strcmp(said, "Tune: stop the scan first") == 0, "a scan: none sent: %s", said ? said : "none");
    OCHECK(Pmr171Tuner_LinkStart(0) == TUNE_BUSY(OPROTO_TUNE_BUSY_SCAN), "a scan: a link's start refused");
    o_idle(); applying = 1; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strcmp(said, "Tune: busy, try again") == 0, "a change going in: none sent: %s", said ? said : "none");
    o_idle(); o_keyed(); ts.tune = RadioManagement_Tune(false); o_pass(0.0f);   /* as txprotect's trip */
    OCHECK(!Pmr171Tuner_Busy() && end_res == TUN_RES_PROTECT && !Pmr171Tuner_OutCarrier(), "a trip's unkey: seen in the next tick");
}
/* tune-outside-2, finding 1: a step measured for it, or nothing; tune-seven: the one nearest 7 W */
static void t_outside_bands(void)
{
    static const struct { uint32_t hz; uint8_t step; } on[] = { { 1850000u, 8 }, { 7100000u, 14 }, { 14200000u, 12 }, { 18100000u, 11 } };   /* none from 5.5 to 8 W on 20 and 17 m */
    static const struct { uint32_t hz; const char *band; } off[] = { { 3700000u, "80 m" }, { 5355000u, "60 m" }, { 10120000u, "30 m" },
        { 21200000u, "15 m" }, { 24900000u, "12 m" }, { 28400000u, "10 m" }, { 50100000u, "6 m" }, { 9000000u, "here" } };
    for (unsigned k = 0; k < 4u; k++) {
        const uint8_t st = o_no_table(on[k].hz);
        OCHECK(st == on[k].step && keyups == 1u, "%u Hz, no table: step %u, want %u", (unsigned)on[k].hz, st, on[k].step);
    }
    for (unsigned k = 0; k < 8u; k++) {
        char want[64];
        snprintf(want, sizeof want, k == 7u ? "No 7 W step known %s:\nset the power and key CW" : "No 7 W step known on %s:\nset the power and key CW", off[k].band);
        const uint8_t st = o_no_table(off[k].hz);
        OCHECK(st == 0u && keyups == 0u && said && strcmp(said, want) == 0, "%s, no table: none sent: step %u, %s", off[k].band, st, said ? said : "none");
        for (int i = 0; i < 10; i++) o_pass(0.0f);
        OCHECK(Pmr171Tuner_LinkStart(0) == TUNE_NO(OPROTO_TUNE_NO_STEP) && keyups == 0u, "%s, no table: a link's start refused", off[k].band);
    }
    o_idle(); o_dial(3700000u); OCHECK(o_try(1.4f, 0u) == 1u && out_step_n == 14u, "80 m with a table of its own: its step");
    o_idle(); memset(out_table, 0, sizeof out_table); pmr171_txcal.range = 1; OCHECK(o_try(1.4f, 0u) == 0u, "40 m, another power range: its step isn't known, none sent");
    o_idle(); memset(out_table, 0, sizeof out_table); pmr171_board.a = 1;   /* no tick: its relays aren't in the stub */
    { const int f = out_fit(tx_hz()); pmr171_board.a = 2; OCHECK(f == OUT_UNKNOWN && out_fit(tx_hz()) == OUT_FITS, "40 m, another board variant: its step isn't known"); }
    o_idle(); memset(out_table, 0, sizeof out_table); step_kept = 0; OCHECK(o_try(1.4f, 0u) == 0u, "power not in steps: none sent");
    o_idle();
}
/* tune-outside-2, findings 3 and 4: the watts read; 3 tries without a match, then 30 s, whoever asks */
static void t_outside_tries(void)
{
    o_idle(); swrm.fwd_pwr = 2.9f; (void)o_try(1.4f, 0u);
    OCHECK(said && strcmp(said, "Tune 3 W: SWR 1.4") == 0, "the watts read, not the table's 7.0: %s", said ? said : "none");
    o_idle(); swrm.fwd_pwr = 0.6f; last_swr = 150; (void)o_try(0.0f, 0u);
    OCHECK(last_swr == 0u, "no SWR read: the link is told none, not the last one's: %u", last_swr);
    o_idle(); (void)o_try(6.0f, 2100u); (void)o_try(6.0f, 2100u);
    OCHECK(keyups == 2u && strcmp(said, "SWR 6.0: no match, hold TUNE again") == 0, "two tries: %s", said);
    (void)o_try(6.0f, 0u);
    OCHECK(keyups == 3u && strcmp(said, "SWR 6.0: no match\n3 tries: wait 30 s") == 0, "the third: %s", said);
    for (int i = 0; i < 210; i++) o_pass(0.0f);
    o_hold();
    OCHECK(said && strcmp(said, "Tune: 3 tries, no match: wait 28 s") == 0, "held again: %s", said ? said : "none");
    (void)keyed_ms(6.0f); tune_down = 0;
    OCHECK(keyups == 3u && Pmr171Tuner_LinkStart(0) == TUNE_BUSY(OPROTO_TUNE_BUSY_REST), "none sent, a link's start refused too");
    o_dial(14200000u); for (int i = 0; i < 50; i++) o_pass(0.0f);
    OCHECK(Pmr171Tuner_LinkStart(1) == TUNE_BUSY(OPROTO_TUNE_BUSY_REST), "nor on another band or from another port");
    while (now_ms - out_end_ms < 29900u) o_pass(0.0f);
    OCHECK(Pmr171Tuner_LinkStart(0) == TUNE_BUSY(OPROTO_TUNE_BUSY_REST), "29.9 s: not yet");
    for (int i = 0; i < 12; i++) o_pass(0.0f);
    OCHECK(o_try(6.0f, 2100u) == 4u && o_try(6.0f, 2100u) == 5u, "30 s after: two more, 2 s apart");
    OCHECK(o_try(1.4f, 2100u) == 6u && o_try(6.0f, 2100u) == 7u && o_try(6.0f, 2100u) == 8u && o_try(6.0f, 2100u) == 9u && o_try(6.0f, 2100u) == 9u,
           "a match clears the count: three more, then the wait: %u", keyups);
    /* a link's tries count with the key's, and so does one that is let go or trips */
    o_idle(); (void)Pmr171Tuner_LinkStart(0); (void)keyed_ms(6.0f); for (int i = 0; i < 210; i++) o_pass(0.0f);
    o_hold(); for (int i = 0; i < 30; i++) { drive_at = o_up() ? drive_at : now_ms + 10u; o_pass(6.0f); }
    tune_down = 0; for (int i = 0; i < 210; i++) o_pass(0.0f);
    o_hold(); for (int i = 0; i < 30; i++) { drive_at = o_up() ? drive_at : now_ms + 10u; o_pass(14.0f); }
    ts.tune = RadioManagement_Tune(false); tune_down = 0; for (int i = 0; i < 210; i++) o_pass(0.0f);
    OCHECK(keyups == 3u && o_try(6.0f, 0u) == 3u, "a link's, one let go and one tripped: the fourth waits");
    /* a refused key-up is no try */
    o_idle(); for (int i = 0; i < 4; i++) { refuse_n = 1; (void)o_try(6.0f, 2100u); }
    refuse_n = 0; OCHECK(keyups == 0u && o_try(1.4f, 0u) == 1u, "refused key-ups don't count");
    o_idle();
}
/* tune-outside-3: one hold whose readings are swr at fwd W for the first 2 s, then swr2 at fwd2 W */
static const char *o_two(float swr, float fwd, float swr2, float fwd2)
{
    o_hold();
    for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    for (unsigned ms = 0; o_up() && ms < 10000u; ms += 10u) {
        const float s = ms < 2000u ? swr : swr2, w = ms < 2000u ? fwd : fwd2, r = (s - 1.0f) / (s + 1.0f);
        Pmr171Tuner_Reading(w, w * r * r);
        o_pass(0.0f);
    }
    tune_down = 0;
    const char *const end = said;
    for (int i = 0; i < 210; i++) o_pass(0.0f);
    return end ? end : "none";
}
/* tune-seven: about 7 W: the choice in any table, Watt protection under it, and the line that says a carrier is weak */
static unsigned seven_bad(const uint16_t *t, uint8_t watt, _Bool order)
{
    const uint8_t st = tun_out_step(t, 25, watt);
    unsigned fits = 0, least = 0xFFFFu;
    for (uint8_t s = 1; s <= 25u; s++) {
        const _Bool may = t[s] && t[s] <= watt * 10u && t[s] <= 80u;
        const unsigned off = t[s] > 70u ? t[s] - 70u : 70u - t[s];
        fits += may && t[s] >= 55u;
        if (may && off < least) least = off;
    }
    if (st == 0u) return order && least != 0xFFFFu;
    const unsigned got = t[st] > 70u ? t[st] - 70u : 70u - t[st];
    return t[st] == 0u || t[st] > 80u || t[st] > watt * 10u || (order && (got != least || (fits && t[st] < 55u)));
}
/* tune-wire: both tuners by stages: a made-up radio (the owner's 20 m watts, x 0.72) and antenna */
static double s_most;          /* watts */
static double w_gain = 1;      /* of the watts asked for, what goes out */
static unsigned s_avg, s_keyed, s_first;
static int s_restarts;
static unsigned s_floor;           /* keyed passes where the watts table's floor isn't the stage's step on the air */
static double complex s_load;      /* an antenna behind the radio's own relays; 0: the g given */
static double s_gamma(void)
{
    uint8_t sd, lm, cm;
    double complex z = s_load;
    if (tun_decode(tn.lay, tn.relays, &sd, &lm, &cm)) {
        double l = 0, c = 0;
        for (unsigned i = 0; i < 8u; i++) { l += i < tn.lay->n_l && (lm >> i & 1u) ? tn.lay->l_nh[i] : 0; c += i < tn.lay->n_c && (cm >> i & 1u) ? tn.lay->c_pf[i] : 0; }
        const double om = 2 * 3.14159265358979 * 14200000.0;
        const double complex jl = _Complex_I * om * l * 1e-9, yc = _Complex_I * om * c * 1e-12;
        z = sd == 0 ? 1.0 / (1.0 / z + yc) + jl : 1.0 / (1.0 / (z + jl) + yc);
    }
    const double g = cabs((z - 50.0) / (z + 50.0));
    return g < 0.9999 ? g : 0.9999;
}
static unsigned s_top; static _Bool s_stuck;      /* the highest step keyed; a meter that stands at 0.3 W */
static unsigned s_st, s_mixed;     /* the step before; steps changed with the meter's average going on */
static void s_pass(double g)
{
    now_ms += 10;
    const _Bool k = ts.txrx_mode == TRX_MODE_TX;
    const _Bool dws = w_air != 0u && ts.tune_power_level == PA_LEVEL_TUNE_KEEP_CURRENT;
    const unsigned now = !k ? 0u : dws ? 100u + w_air : 30u - ts.power_level;
    s_mixed += s_st && now && now != s_st && restarts == s_restarts;
    s_st = now;
    if (!k || restarts != s_restarts) s_avg = 0;
    if (creal(s_load) > 0) g = s_gamma();
    s_restarts = restarts;
    if (k) {
        const unsigned st = 30u - ts.power_level;
        const double w = dws ? w_air / 10.0 * w_gain : w20[st <= 30u ? st : 30u], n = (sqrt(w) - 0.343) / 0.002125, m = (sqrt(w) * g - 0.343) / 0.002125;
        if (!s_keyed) s_first = st;
        s_keyed += 10;
        if (w > s_most) s_most = w;
        raw_f = (float)(60.0 + (n > 0 ? n : 0)); raw_r = (float)(60.0 + (m > 0 ? m : 0));
        if (!dws && st <= 30u && st > s_top) s_top = st;
        if (s_stuck) { raw_f = 156.0f; raw_r = 100.0f; }
        if (++s_avg >= 5u) { s_avg = 0; Pmr171Tuner_Reading(0.3f, 0.1f); }
    }
    const char *const t = Pmr171Tuner_Tick(now_ms);
    if (t) said = t;
    s_floor += sg_on && ts.tune && !s_held && Pmr171Tuner_TuneFloor(14200000u) != 30u - ts.power_level;
}
static void s_idle(void)
{
    o_idle(); raw_known = 1; raw_rest = 1; rx_volts = 13.0f; sg_init = 0; pmr171_out_needs = 3; o_dial(14200000u);
    memset(out_table, 0, sizeof out_table);      /* no watts by step in the store */
    s_most = 0; s_keyed = s_first = 0; said = NULL; keyups = 0;
}
static void s_wait(unsigned ms) { tune_down = 0; for (unsigned i = 0; i < ms / 10u; i++) s_pass(0); }
/* review of 28 Dec 2026: key-ups that take their real time, both tuners; a held level's own words */
static void t_stages_keyup(void)
{
    static const unsigned ks[] = { 0, 160, 250 };
    for (unsigned k = 0; k < 3u; k++) {
        kup = ks[k];
        s_idle(); o_hold();
        for (unsigned i = 0; i < 1200u; i++) s_pass(s_keyed > 2500u ? 0.1 : 0.8);
        OCHECK(said && Pmr171Tuner_EndWords(said) && !Pmr171Tuner_EndWords("Tune: busy, try again"), "key-up of %u ms: its end words known", kup);
        OCHECK(keyups == 1u && s_keyed > 2500u && said && !strncmp(said, "Tuned: ", 7), "key-up of %u ms, outside: %u ms, said %s", kup, s_keyed, said ? said : "nothing");
        s_wait(31000); s_idle(); pmr171_tuner_on = 1;
        for (unsigned i = 0; i < 100u; i++) s_pass(0);
        (void)Pmr171Tuner_LinkStart(0);
        for (unsigned i = 0; i < 1500u; i++) s_pass(0.2);
        OCHECK(tn.result == TUN_RES_BYPASS_OK && keyups == 1u, "key-up of %u ms, own tuner, a good antenna: result %d", kup, tn.result);
        s_wait(31000); s_idle(); pmr171_tuner_on = 1; s_load = 12.5;     /* SWR 4: it has to search */
        for (unsigned i = 0; i < 100u; i++) s_pass(0);
        (void)Pmr171Tuner_LinkStart(0);
        for (unsigned i = 0; i < 100u || (i < 6000u && (tuning || pend_start)); i++) s_pass(0);
        OCHECK(said && !strncmp(said, "Matched: SWR ", 13) && Pmr171Tuner_EndWords(said), "key-up of %u ms, own tuner: said %s", kup, said ? said : "nothing");
        OCHECK(tn.result == TUN_RES_MATCHED && keyups > 3u && s_most > 2.2 && s_most <= 5.0 && s_gamma() <= 0.52 && ts.txrx_mode != TRX_MODE_TX,
               "key-up of %u ms, own tuner, SWR 4: result %d, %u key-ups, %.1f W, reflected %.2f", kup, tn.result, keyups, s_most, s_gamma());
        s_load = 0; s_wait(31000);
    }
    kup = 160;
    s_idle(); o_hold();
    for (unsigned i = 0; i < 100u; i++) s_pass(0.8);
    s_held = 24; ts.power_level = 24;            /* a protection holds step 6 */
    for (unsigned i = 0; i < 40u; i++) s_pass(0.8);
    OCHECK(!o_up() && said && strstr(said, "PA cooling"), "a held level: said %s", said ? said : "nothing");
    s_held = 0; s_wait(31000);
    s_idle(); pmr171_tuner_on = 1; s_load = 12.5;
    for (unsigned i = 0; i < 100u; i++) s_pass(0);
    (void)Pmr171Tuner_LinkStart(0);
    for (unsigned i = 0; i < 200u || (i < 400u && ts.txrx_mode != TRX_MODE_TX); i++) s_pass(0);
    const _Bool up = tuning && ts.txrx_mode == TRX_MODE_TX;
    s_held = 28; held_level = 28; ts.power_level = 28;     /* step 2 */
    for (unsigned i = 0; i < 40u; i++) s_pass(0);
    OCHECK(said && Pmr171Tuner_EndWords(said), "own tuner: its end words known");
    OCHECK(up && !tuning && said && strstr(said, "PA cooling"), "a held level, own tuner: said %s", said ? said : "nothing");
    s_held = 0; held_level = 0; s_load = 0; kup = 0; s_wait(31000);
    OCHECK(s_floor == 0u, "the watts table's floor isn't the stage's step in %u passes", s_floor);
}
/* tune-out-two: the same with a watts table: a step, then 2.5, 5 and 7 W as asked for, while keyed */
static void t_stages_watts(void)
{
    enum { MY = 17 };                               /* the user's own level */
    s_mixed = 0;
    static const struct { uint8_t needs, by; uint16_t gives; double gain, most; const char *up; } c[] = {
        { 3, TUN_OUT_FULL, 70, 1.0, 6.5, "Outside tuner: 1 W, then up to 6.5 W" }, { 3, TUN_OUT_FULL, 70, 0.35, 2.3, NULL },
        { 2, TUN_OUT_FULL, 50, 1.0, 5.0, "Outside tuner: 1 W, then up to 5.0 W" }, { 1, TUN_OUT_FULL, 25, 1.0, 2.5, NULL },
        { 3, TUN_OUT_BY_POWER, 30, 1.0, 3.0, "Outside tuner: 1 W, then up to 3.0 W" }, { 3, TUN_OUT_BY_HEAT, 18, 1.0, 1.8, NULL },
        { 0, TUN_OUT_FULL, 10, 1.0, 0.8, "Outside tuner: about 1 W" }, { 3, TUN_OUT_FULL, 33, 1.0, 6.5, NULL } };   /* the last: at a drive window's edge */
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        s_idle(); ts.power_level = MY; pmr171_out_needs = c[k].needs; w_gives = c[k].gives; w_held = c[k].by; w_gain = c[k].gain;
        const uint8_t user = ts.tune_power_level;
        w_moves = w_wrong = w_ends = w_end_tx = 0;
        o_hold();
        OCHECK(!c[k].up || (said && !strcmp(said, c[k].up)), "watts %u: said %s", k, said ? said : "nothing");
        for (unsigned i = 0; i < 1200u; i++) s_pass(0.4);
        OCHECK(keyups == 1u && s_most <= c[k].most + 0.01 && s_most >= c[k].most * 0.95 && said && !strncmp(said, k == 6u ? "Tuned: 0.8 W, SWR under" : "No better: ", k == 6u ? 23u : 11u),
               "watts %u: %u ms, %.2f W at most for %.1f: %s", k, s_keyed, s_most, c[k].most, said ? said : "nothing");
        OCHECK(w_wrong == 0u && w_end_tx == 0u && w_ends == (w_moves != 0u) && ts.power_level == MY && ts.tune_power_level == user && (w_moves != 0u) == (k != 6u),
               "watts %u: %u moves, %u wrong, ended %u times, %u keyed; level %u", k, w_moves, w_wrong, w_ends, w_end_tx, ts.power_level);
        s_wait(31000);
    }
    /* the tuner of 30 Dec 2026: SWR 2.35, starts at 5 W */
    s_idle(); ts.power_level = MY; w_gives = 70; w_held = TUN_OUT_FULL; w_gain = 1;
    unsigned worked = 0, moves = 0, stops = 0;
    static const double g[] = { 0.7, 0.4, 0.85, 0.3, 0.6, 0.2 };
    o_hold();
    for (unsigned i = 0; i < 1200u; i++) {
        const _Bool on = ts.txrx_mode == TRX_MODE_TX && w_air >= 50u, busy = worked > 0u && worked < 1500u;
        stops += busy && !on;
        if (on && worked == 200u) moves = w_moves;
        worked += on ? 10u : 0u;
        s_pass(worked >= 1500u ? 0.13 : busy ? g[worked / 80u % 6u] : 0.403);
        if (worked == 1500u && moves != w_moves) stops++;
    }
    OCHECK(keyups == 1u && worked > 1500u && stops == 0u && s_most >= 5.0 && said && !strncmp(said, "Tuned: ", 7), "the tuner at 5 W: worked %u ms, %u stops, %.1f W, %s", worked, stops, s_most, said ? said : "nothing");
    s_wait(31000);
    /* a meter that stands still: no step over 2.5 W by the table, and it ends */
    s_idle(); ts.power_level = MY; w_gives = 70; s_stuck = 1; s_top = 0; o_hold(); for (unsigned i = 0; i < 1200u; i++) s_pass(0.4);
    OCHECK(keyups == 1u && !o_up() && s_top >= 10u && s_top <= 12u, "a meter that stands still: step %u, %.1f W, %s", s_top, s_most, said ? said : "nothing");
    s_stuck = 0; s_wait(31000);
    /* let go at 2.0 or under is a match, over it a try: three, then the rest */
    s_idle(); w_gives = 70;
    for (unsigned k = 0; k < 4u; k++) { o_hold(); for (unsigned i = 0; i < 200u; i++) s_pass(k < 1u ? 0.3 : 0.42); tune_down = 0; for (unsigned i = 0; i < 5u; i++) s_pass(k < 1u ? 0.3 : 0.42); s_wait(2100); }
    o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 4u && said && strstr(said, "3 tries"), "let go: %u key-ups, said %s", keyups, said ? said : "nothing");
    s_wait(31000);
    /* the supply rises in the middle: less at once, over 15 V the end; one that sags changes nothing */
    for (unsigned k = 0; k < 3u; k++) {
        s_idle(); ts.power_level = MY; w_gives = 70; tx_10mv = 1260; o_hold();
        for (unsigned i = 0; i < 600u && w_air < 65u; i++) s_pass(0.8);
        OCHECK(w_air == 65u && o_up(), "supply %u: %u", k, w_air);
        tx_10mv = k == 0u ? 1470u : k == 1u ? 1510u : 1200u;
        for (unsigned i = 0; i < 30u; i++) s_pass(0.8);
        OCHECK(k == 0u ? o_up() && w_air >= 40u && w_air <= 53u : k == 1u ? !o_up() && said && strstr(said, "supply") : o_up() && w_air == 65u, "the supply at %u: %u asked, %s", (unsigned)tx_10mv, w_air, said ? said : "nothing");
        tx_10mv = 0; tune_down = 0; for (unsigned i = 0; i < 5u; i++) s_pass(0.8);
        s_wait(31000);
    }
    /* a protection takes the level, or the carrier, while it is in watts */
    for (unsigned k = 0; k < 2u; k++) {
        s_idle(); ts.power_level = MY; w_gives = 70; w_moves = w_ends = 0; o_hold();
        for (unsigned i = 0; i < 400u && w_air < 50u; i++) s_pass(0.8);
        OCHECK(w_air >= 50u && o_up(), "in watts: %u", w_air);
        if (k == 0) { s_held = 19; held_level = 19; }      /* step 11, 0.8 W */
        else { ts.txrx_mode = TRX_MODE_RX; ts.tune = 0; }
        for (unsigned i = 0; i < 40u; i++) s_pass(0.8);
        OCHECK(!o_up() && w_ends == 1u && ts.tune_power_level != PMR171_POWER_STEPS - 5u && (k ? ts.power_level == MY : said && strstr(said, "PA cooling") != NULL), "watts, protection %u: said %s, level %u", k, said ? said : "nothing", ts.power_level);
        s_held = 0; held_level = 0; s_wait(31000);
    }
    /* the table that fails while keyed: nothing goes up, and it ends */
    s_idle(); w_gives = 70; w_no = 1; o_hold(); for (unsigned i = 0; i < 1200u; i++) s_pass(0.4);
    OCHECK(keyups == 1u && !o_up() && s_most <= 2.2 && w_moves <= 2u, "the table fails: %.1f W, %s", s_most, said ? said : "nothing");
    w_no = 0; w_gives = 0; w_held = 0; w_gain = 1; s_wait(31000);
    OCHECK(s_mixed == 0u, "watts: %u results of two powers", s_mixed);
}
static void t_stages(void)
{
    s_idle();
    const uint8_t user = ts.tune_power_level;
    o_hold();
    unsigned worked = 0;
    int two = 0;
    for (unsigned i = 0; i < 1200u; i++) { s_pass(worked > 1000u ? 0.1 : 0.8); worked += ts.txrx_mode == TRX_MODE_TX && 30u - ts.power_level >= 13u ? 10u : 0u; two |= Pmr171Tuner_OutCarrier() == 2; }
    OCHECK(keyups == 1u && s_first == 5u && two && s_keyed > 1000u && s_keyed < 6000u && s_most > 2.5 && s_most <= 7.0 && said && !strncmp(said, "Tuned: ", 7),
           "stages: %u key-ups from step %u, %u ms, %.1f W at most: %s", keyups, s_first, s_keyed, s_most, said ? said : "nothing");
    OCHECK(ts.txrx_mode != TRX_MODE_TX && ts.tune_power_level == user && !sg_on, "stages: the user's level back");
    s_idle();                                       /* never a match: in steps to the highest that fits; three, then the rest */
    for (unsigned k = 0; k < 3u; k++) { o_hold(); for (unsigned i = 0; i < 1200u; i++) s_pass(0.8); s_wait(2100); }
    OCHECK(keyups == 3u && s_most > 3.5 && s_most <= 7.0, "stages: %u tries with no match, %.1f W at most", keyups, s_most);
    o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 3u && said && strstr(said, "3 tries"), "stages: the fourth waits: %s", said ? said : "nothing");
    s_wait(31000); o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 4u, "stages: after the rest it goes on, %u", keyups);
    s_idle();                                       /* let go before a reading: a try all the same */
    for (unsigned k = 0; k < 3u; k++) { o_hold(); for (unsigned i = 0; i < 4u; i++) s_pass(0.8); s_wait(2100); }
    o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 3u, "stages: tries with no reading count: %u key-ups", keyups);
    s_idle(); raw_rest = 0; o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 0u, "stages: no rest counts, nothing sent: %u", keyups);
    s_idle(); rx_volts = 17.0f; o_hold(); for (unsigned i = 0; i < 50u; i++) s_pass(0.8);
    OCHECK(keyups == 0u && said && strstr(said, "supply"), "stages: supply over 16.8 V: %u, %s", keyups, said ? said : "nothing");
    s_idle(); pmr171_watt_w = 2; o_hold(); for (unsigned i = 0; i < 1200u; i++) s_pass(i > 200u ? 0.1 : 0.8);
    OCHECK(keyups == 1u && s_most <= 2.0, "stages: under Watt protection, %.1f W", s_most);
    s_idle(); o_hold(); for (unsigned i = 0; i < 20u; i++) s_pass(0.8);     /* the main loop stops here */
    pins_low = 0; now_ms = out_cut_ms + 9990u; Pmr171Tuner_OutTick1ms();
    const int before = pins_low;
    now_ms += 10u; Pmr171Tuner_OutTick1ms();
    OCHECK(before == 0 && pins_low > 0, "stages: SysTick puts the pins low at 10 s, not before");
    s_wait(100);
    s_idle(); pmr171_tuner_on = 1;                  /* the radio's own: a good antenna is read at about 1 W, then once at the finish (own-tuner-2) */
    for (unsigned i = 0; i < 100u; i++) s_pass(0);
    OCHECK(Pmr171Tuner_LinkStart(0) == 0, "stages: the radio's own tune starts");
    for (unsigned i = 0; i < 1500u; i++) s_pass(0.2);
    OCHECK(keyups == 1u && tn.reads == 2u && s_first == 5u && s_most > 2.2 && s_most <= 5.0 && tn.result == TUN_RES_BYPASS_OK && !sg_on && ts.txrx_mode != TRX_MODE_TX,
           "stages, own tuner: %u key-ups from step %u, %.1f W, result %d", keyups, s_first, s_most, tn.result);
    OCHECK(s_mixed == 0u, "stages: %u results of two steps", s_mixed);
    s_wait(100); t_stages_keyup();
    t_stages_watts();
    raw_known = 0; pmr171_tuner_on = 0; rx_volts = 13.0f;
    o_idle();
}
static const char *seven_said(uint32_t hz) { o_idle(); memset(out_table, 0, sizeof out_table); o_dial(hz); o_hold(); return said ? said : "none"; }
static void t_outside_seven(void)
{
    uint32_t r = 171u;
    unsigned bad = 0, wild = 0, n = 0;
    for (unsigned k = 0; k < 20000u; k++) {
        uint16_t t[31] = { 0 };
        unsigned w = 0;
        const _Bool order = k & 1u;
        for (unsigned s = 1; s <= 25u; s++) {
            r = r * 1664525u + 1013904223u;
            w = order ? w + (r >> 16) % 30u : (r >> 16) % 200u;
            t[s] = (r >> 28) < 3u ? 0u : (uint16_t)w;      /* some not measured */
        }
        const uint8_t watt = (uint8_t)(1u + (r >> 8) % 20u);
        if (order) bad += seven_bad(t, watt, 1); else wild += seven_bad(t, watt, 0);
        n++;
    }
    OCHECK(n == 20000u && bad == 0u, "a table in order, gaps too: the step nearest 7 W, none under 5.5 with one from 5.5 to 8: %u wrong", bad);
    OCHECK(wild == 0u, "one out of order: never over 8 W or Watt protection: %u wrong", wild);
    const uint16_t past[31] = { [10] = 40, [11] = 90, [12] = 75 }, two[31] = { [10] = 54, [11] = 85 };
    OCHECK(tun_out_step(past, 30, 20) == 10u, "no step above one that gives 9 W, whatever its own figure");
    OCHECK(tun_out_step(two, 30, 20) == 10u, "5.4 and 8.5 W: the one under");
    /* no table: Watt protection under the 7 W step: the 4 to 5 W one, as before; under that too: refused */
    static const struct { uint32_t hz; uint8_t watt, step; } lim[] = { { 7100000u, 7, 14 }, { 7100000u, 6, 12 }, { 7100000u, 4, 12 },
        { 7100000u, 3, 0 }, { 1850000u, 7, 8 }, { 1850000u, 6, 7 }, { 1850000u, 5, 0 }, { 14200000u, 5, 12 }, { 14200000u, 4, 0 } };
    for (unsigned k = 0; k < sizeof lim / sizeof lim[0]; k++) {
        o_idle(); memset(out_table, 0, sizeof out_table); o_dial(lim[k].hz); pmr171_watt_w = lim[k].watt;
        const unsigned up = o_try(1.4f, 0u);
        OCHECK(up == (lim[k].step != 0u) && (!up || out_step_n == lim[k].step), "%u Hz, Watt protection %u W: step %u, want %u", (unsigned)lim[k].hz, lim[k].watt, up ? out_step_n : 0u, lim[k].step);
        OCHECK(up || (said && strstr(said, "Watt protection")), "and why: %s", said ? said : "none");
    }
    OCHECK(strcmp(seven_said(7100000u), "Tune carrier: let go to stop") == 0, "40 m: %s", said);
    OCHECK(strcmp(seven_said(14200000u), "Tune at about 5 W: let go to stop") == 0, "20 m, none from 5.5 to 8 W: %s", said);
    OCHECK(strcmp(seven_said(3700000u), "Tune carrier: let go to stop") == 0, "80 m, refused in the next tick with its own line: %s", said);
    o_idle(); memset(out_table, 0, sizeof out_table); o_dial(7100000u); step_kept = 10; o_hold();
    OCHECK(said && strcmp(said, "Tune at step 10: let go to stop") == 0, "40 m, less power set: %s", said ? said : "none");
    o_idle(); step_kept = 13; o_hold(); OCHECK(said && strcmp(said, "Tune carrier: let go to stop") == 0, "5.5 W: %s", said ? said : "none");
    o_idle(); out_table[13] = 54; step_kept = 13; o_hold(); OCHECK(said && strcmp(said, "Tune at 5W: set 7W or more") == 0, "5.4 W: %s", said ? said : "none");
    o_idle(); out_table[2] = 4; step_kept = 2; o_hold(); OCHECK(said && strcmp(said, "Tune at 0.4W: set 7W or more") == 0, "0.4 W: %s", said ? said : "none");
    o_idle();
}
/* b11-fix (Aram, #421) */
static void t_outside_421(void)
{
    /* no step over 8 W, whatever the unit's own table offers and Watt protection lets by */
    static const uint16_t to8[31] = { [9] = 40, [10] = 80 }, over8[31] = { [9] = 10, [10] = 81 };
    OCHECK(tun_out_step(to8, 30, 20) == 10u && tun_out_step(over8, 30, 20) == 9u, "8.0 W may be the nearest, 8.1 W never");
    o_idle(); memset(out_table, 0, sizeof out_table); out_table[1] = 81; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strncmp(said, "No 7 W step known", 17) == 0, "a table that starts at 8.1 W: none sent: %s", said ? said : "none");
    o_idle(); memset(out_table, 0, sizeof out_table); out_table[1] = 79; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 1u, "one that starts at 7.9 W: sent");
    o_idle(); memset(out_table, 0, sizeof out_table); out_table[1] = 79; pmr171_watt_w = 5; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strstr(said, "Watt protection"), "7.9 W over a Watt protection of 5 W: says so: %s", said ? said : "none");
    o_idle(); memset(out_table, 0, sizeof out_table); out_table[9] = 90; out_table[13] = 50; step_kept = 9; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strncmp(said, "No 7 W step known", 17) == 0, "a table out of order, 9 W at the step set: none sent: %s", said ? said : "none");
    /* a link's long press of TUNE is its port's: that port's loss of control ends it, another's doesn't */
    o_idle(); (void)Pmr171Tuner_KeyFrom(1);
    for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    OCHECK(o_up() && tune_src == 1, "a link's key: keyed, port 1's");
    OCHECK(Pmr171Tuner_Stop(0) == 0, "port 0 has none"); o_pass(2.0f); OCHECK(o_up(), "and port 1's goes on");
    (void)Pmr171Tuner_Stop(1); o_pass(2.0f); OCHECK(!o_up(), "port 1 without control: off in the next tick");
    o_idle(); o_keyed(); OCHECK(tune_src == PMR171_TUNE_RADIO && Pmr171Tuner_Stop(1) == 0 && o_up(), "the radio's own key after it: no port's");
    o_idle(); pmr171_tune_hold = 0; (void)Pmr171Tuner_KeyFrom(1); OCHECK(start_req && tune_src == 1, "the radio's own tuner: a link's key is its port's too");
    (void)Pmr171Tuner_Stop(1); OCHECK(!start_req, "and goes with it");
    /* a CAT long TUNE takes the "Hold TUNE" row */
    o_idle(); OCHECK(Pmr171Tuner_CatKey(1) == NULL && out_st == OUT_ASKED && !start_req, "CAT's long TUNE: the outside tuner's carrier");
    OCHECK(keyed_ms(1.4f) == 3000u && keyups == 1u, "3 s, once");
    const char *const w = Pmr171Tuner_CatKey(1);
    OCHECK(w && strcmp(w, "Tune: wait 2 s, hold again") == 0 && out_st == OUT_IDLE, "again at once: refused, and the screen says why: %s", w ? w : "none");
    o_idle(); pmr171_tune_hold = 0; OCHECK(Pmr171Tuner_CatKey(1) == NULL && out_st == OUT_IDLE && start_req, "Radio's tuner: its own tune"); (void)Pmr171Tuner_Stop(PMR171_TUNE_ANY);
    /* taps let go before an SWR is read are tries */
    o_idle();
    for (int k = 0; k < 4; k++) {
        o_hold();
        for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
        tune_down = 0; for (int i = 0; i < 210; i++) o_pass(0.0f);
    }
    OCHECK(keyups == 3u && out_miss == TUN_OUT_TRIES, "four taps: the fourth waits: %u key-ups, %u tries", keyups, out_miss);
    o_idle();
}
static void t_outside_read(void)
{
    const char *s;
    /* A: the meter's own floor */
    static const float w[] = { 0.27f, 0.24f, 0.20f, 0.081f };
    for (unsigned k = 0; k < 4u; k++) {
        o_idle(); out_miss = 2; s = o_two(1.1f, w[k], 1.1f, w[k]);
        OCHECK(strcmp(s, "Tune 5 W: SWR 1.1") == 0 && out_miss == 0u && last_swr == 110u, "%.3f W forward, SWR 1.1: a match: %s", (double)w[k], s);
    }
    o_idle(); s = o_two(6.0f, 0.2f, 6.0f, 0.2f);
    OCHECK(strcmp(s, "SWR 6.0: no match, hold TUNE again") == 0 && out_miss == 1u, "0.2 W forward, SWR 6: a miss: %s", s);
    o_idle(); s = o_two(1.1f, 0.079f, 1.1f, 0.079f);
    OCHECK(strcmp(s, "Tune 5 W: SWR not read") == 0 && last_swr == 0u, "under 0.08 W: not read: %s", s);
    CHECK(tun_out_swr_x100(NAN, 0.0f) == 0u && tun_out_swr_x100(1.0f, NAN) == 0u && tun_out_swr_x100(1.0f, INFINITY) == 0u && tun_out_swr_x100(0.1f, 0.2f) == TUN_SWR_INF
          && tun_swr_x100(0.24f, 0.0f) == TUN_SWR_INF && tun_swr_x100(0.25f, 0.0f) == 100u, "a failed reading: not read; the radio's own tune keeps its 0.25 W");
    /* B: the last reading judges it, whatever came before */
    o_idle(); out_miss = 1; s = o_two(6.0f, 0.3f, 1.2f, 0.24f);
    OCHECK(strcmp(s, "Tune 5 W: SWR 1.2") == 0 && out_miss == 0u, "6.0, then 1.2 at less power: a match: %s", s);
    o_idle(); s = o_two(1.2f, 0.3f, 9.0f, 0.24f);
    OCHECK(strcmp(s, "SWR 9.0: no match, hold TUNE again") == 0 && out_miss == 1u, "1.2, then 9.0 at less power: a miss: %s", s);
    o_idle(); out_miss = 1; s = o_two(1.2f, 0.3f, 1.2f, 0.05f);
    OCHECK(strcmp(s, "Tune 5 W: SWR not read") == 0 && last_swr == 0u && out_miss == 1u, "1.2, then too little to read: not read, the count as it was: %s, %u", s, out_miss);
    /* not read: neither a match nor a try */
    o_idle(); for (int i = 0; i < 4; i++) s = o_two(1.1f, 0.05f, 1.1f, 0.05f);
    OCHECK(keyups == 4u && out_miss == 0u && strcmp(s, "Tune 5 W: SWR not read") == 0, "four not read: no 30 s wait: %u key-ups, %s", keyups, s);
    o_idle(); (void)o_try(6.0f, 2100u); (void)o_try(6.0f, 2100u); (void)o_two(1.1f, 0.05f, 1.1f, 0.05f);
    OCHECK(keyups == 3u && o_try(6.0f, 2100u) == 4u && o_try(6.0f, 2100u) == 4u, "two misses, one not read, a miss: the third miss, then the wait: %u key-ups, %u", keyups, out_miss);
    /* a reading after the carrier's end: SysTick's cut before the main loop's pass, and a trip's unkey */
    o_idle(); o_keyed(); o_pass(1.3f);
    while (now_ms - drive_at < 3000u) { now_ms++; Pmr171Tuner_OutTick1ms(); }
    swrm.fwd_pwr = 0.0f; Pmr171Tuner_Reading(0.01f, 0.001f); o_pass(0.0f); tune_down = 0;
    OCHECK(!o_up() && said && strcmp(said, "Tune 5 W: SWR 1.3") == 0 && last_swr == 130u, "a reading after the 3 s cut: the carrier's last one stands: %s", said ? said : "none");
    o_idle(); o_keyed(); o_pass(1.3f); Pmr171Tuner_Reading(1.0f, 0.8f); ts.tune = RadioManagement_Tune(false); (void)Pmr171Tuner_Tick(now_ms);
    OCHECK(out_miss == 1u && last_swr > 1000u, "the reading that tripped it counts: %u", last_swr);
    o_idle(); o_keyed(); o_pass(6.0f); ts.tune = RadioManagement_Tune(false); Pmr171Tuner_Reading(0.01f, 0.001f); (void)Pmr171Tuner_Tick(now_ms);
    OCHECK(out_miss == 1u && last_swr == 600u, "receive's reading after a trip doesn't: %u", last_swr);
    /* the match limit: the tuner's accept setting, or the trip when that is lower */
    const uint8_t was = pmr171_tuner_accept;
    pmr171_tuner_accept = 15; o_idle(); (void)o_try(1.8f, 0u);
    OCHECK(strcmp(said, "SWR 1.8: no match, hold TUNE again") == 0 && out_miss == 1u, "accept 1.5: SWR 1.8 is no match: %s", said);
    pmr171_tuner_accept = 20; o_idle(); (void)o_try(1.8f, 0u);
    OCHECK(strcmp(said, "Tune 5 W: SWR 1.8") == 0 && out_miss == 0u, "accept 2.0: it is: %s", said);
    pmr171_tuner_accept = was; o_idle();
}
/* tune-watts: the carrier in watts: its own figure is on from before the key-up until after the unkey, whatever ended it; TUNE's
 * power row, the level and the mode are the user's again */
static void t_outside_watts(void)
{
    static const char *const ends[] = { "done", "let go", "a trip", "PTT", "a link's stop", "refused", "power off", "over the band", "SysTick's cut", "the tuner on", "a stuck unkey" };
    for (unsigned e = 0; e < sizeof ends / sizeof ends[0]; e++) {
        o_idle(); w_gives = 70; w_held = TUN_OUT_FULL; w_starts = w_ends = w_end_tx = w_back = w_sets = 0;
        ts.tune_power_level = 11; ts.power_level = 5; ts.dmod_mode = DEMOD_USB;
        if (e == 5u) refuse_n = 1;
        if (e == 4u) (void)Pmr171Tuner_LinkStart(0); else o_hold();
        for (int i = 0; i < 50 && !o_up() && e != 5u; i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
        if (e != 5u) {
            OCHECK(o_up() && w_starts == 1u && w_ends == 0u && w_dw == 70u && w_start_hz == 710u, "%s: keyed at its 7.0 W, %u starts", ends[e], w_starts);
            OCHECK(ts.tune_power_level == PA_LEVEL_TUNE_KEEP_CURRENT && ts.power_level == 5u && out_step_n == 0u && ts.dmod_mode == DEMOD_CW, "%s: no step of its own: level %u", ends[e], ts.tune_power_level);
            for (int i = 0; i < 20; i++) o_pass(2.0f);
        }
        switch (e) {
        case 1: tune_down = 0; break;
        case 2: ts.tune = RadioManagement_Tune(false); break;
        case 3: ts.ptt_req = true; break;
        case 4: (void)Pmr171Tuner_Stop(0); break;
        case 6: Pmr171Tuner_PowerOff(); OCHECK(w_ends == 1u && ts.tune_power_level == 11u && ts.dmod_mode == DEMOD_USB, "power off: back before the save"); break;
        case 7: df.tune_new += 5000u; break;
        case 8: while (now_ms - drive_at < 3000u) { now_ms++; Pmr171Tuner_OutTick1ms(); } break;
        case 9: pmr171_tuner_on = 1; break;
        case 10: out_st = OUT_IDLE; o_pass(0.0f); OCHECK(o_up() && w_ends == 0u, "still in TX: its watts stay on"); ts.tune = RadioManagement_Tune(false); ts.tune_power_level = 11; break;
        default: break;
        }
        if (e == 0u) { const unsigned ms = keyed_ms(1.4f); OCHECK(ms == 2800u && said && strcmp(said, "Tune 5 W: SWR 1.4") == 0, "3 s, the meter's watts: %u ms, %s", ms, said ? said : "none"); }
        for (int i = 0; i < 5; i++) o_pass(0.0f);
        OCHECK(!o_up() && w_ends == 1u && w_end_tx == 0u && !out_watts, "%s: its watts off once, in receive: %u, %u in TX", ends[e], w_ends, w_end_tx);
        OCHECK(ts.tune_power_level == 11u && ts.power_level == 5u && w_back == 1u && w_sets == 1u && w_level == 5u, "%s: the power row %u and the level %u", ends[e], ts.tune_power_level, w_level);
        OCHECK(e == 10u || ts.dmod_mode == DEMOD_USB, "%s: the mode back", ends[e]);
        ts.ptt_req = false; pmr171_tuner_on = 0; refuse_n = 0;
    }
    /* 10 m: only with its own TX row on */
    o_idle(); w_gives = 70; spur_row = 0; o_dial(28500000u); (void)o_try(1.4f, 0u); OCHECK(keyups == 0u, "10 m and 6 m TX off: none sent");
    o_idle(); o_dial(28500000u); (void)o_try(1.4f, 0u); OCHECK(keyups == 1u, "and on: sent");
    /* 3 tries, then 30 s, in watts too */
    o_idle(); for (int k = 0; k < 4; k++) (void)o_try(6.0f, 2100u);
    OCHECK(keyups == 3u, "3 tries, then a wait: %u", keyups);
    /* its watts go first, with a table of the user's too; a start that fails keys nothing */
    o_idle(); pmr171_txcal.range = 1; memset(out_table, 0, sizeof out_table); (void)o_try(1.4f, 0u); OCHECK(keyups == 1u && out_fit(tx_hz()) == OUT_FITS, "range 1: sent");
    o_idle(); pmr171_watt_w = 2; w_gives = 20; w_held = TUN_OUT_BY_WATT; o_hold(); OCHECK(said && strcmp(said, "Tune at 2W: see Watt protection") == 0, "held by Watt protection: %s", said ? said : "none"); (void)keyed_ms(1.4f); OCHECK(keyups == 1u, "and sent");
    o_idle(); w_gives = 70; w_no = 1; ts.dmod_mode = DEMOD_USB; o_hold(); (void)keyed_ms(1.4f); w_no = 0;
    OCHECK(keyups == 0u && !Pmr171Tuner_Busy() && ts.dmod_mode == DEMOD_USB && said && strcmp(said, "Tune: busy, try again") == 0, "a start that fails: %s", said ? said : "none");
    static const struct { uint16_t dw; uint8_t held; const char *t; } line[] = {
        { 70, TUN_OUT_FULL, "Tune carrier: let go to stop" }, { 55, TUN_OUT_BY_POWER, "Tune carrier: let go to stop" }, { 54, TUN_OUT_BY_POWER, "Tune at 5W: set 7W or more" },
        { 50, TUN_OUT_BY_POWER, "Tune at 5W: set 7W or more" }, { 4, TUN_OUT_BY_POWER, "Tune at 0.4W: set 7W or more" }, { 31, TUN_OUT_BY_HEAT, "Tune at 3W: PA cooling" },
        { 50, TUN_OUT_FULL, "Tune at about 5 W: let go to stop" } };
    for (unsigned k = 0; k < sizeof line / sizeof line[0]; k++) {
        o_idle(); w_gives = line[k].dw; w_held = line[k].held; o_hold();
        OCHECK(said && strcmp(said, line[k].t) == 0, "%u dW: %s", line[k].dw, said ? said : "none");
    }
    w_gives = 0; w_held = 0; o_idle();
    /* the whole step's: the same words when the power set is what holds it */
    step_kept = 12; o_hold(); OCHECK(said && strcmp(said, "Tune at 4W: set 7W or more") == 0, "step 12 set: %s", said ? said : "none");
    o_idle(); held_level = PMR171_POWER_STEPS - 12; o_hold(); OCHECK(said && strcmp(said, "Tune at 4W: PA cooling") == 0, "held at step 12: %s", said ? said : "none"); held_level = 0;
    o_idle();
}
static void t_outside(void)
{
    const uint16_t gap[31] = { [10] = 20, [12] = 60 }, over[31] = { [10] = 20, [11] = 60 };
    OCHECK(tun_out_step(gap, 30, 20) == 12u && tun_out_step(over, 30, 20) == 11u, "6 W and not 2, over a step not measured too");
    o_idle(); o_hold();
    OCHECK(strcmp(said, "Tune carrier: let go to stop") == 0 && !o_up() && Pmr171Tuner_Busy(), "held: taken, keyed by the tick");
    for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    OCHECK(o_up() && ts.dmod_mode == DEMOD_CW && out_step_n == 14 && ts.tune_power_level == PMR171_POWER_STEPS - 14 && Pmr171Tuner_OutCarrier(), "CW at step 14, 7.0 W: level %u", ts.tune_power_level);
    unsigned ms = 0;
    while (o_up() && ms < 10000u) { o_pass(ms < 1000u ? 6.0f : 1.4f); ms += 10u; }
    OCHECK(ms == 3000u && keyups == 1u, "3 s, once: %u ms, %u key-ups", ms, keyups);
    OCHECK(said && strcmp(said, "Tune 5 W: SWR 1.4") == 0, "the end's line: %s", said ? said : "none");
    OCHECK(!Pmr171Tuner_OutCarrier() && ts.dmod_mode != DEMOD_CW, "the user's mode back");
    for (int i = 0; i < 1000; i++) { o_pass(0.0f); (void)Pmr171Tuner_Key(PMR171_TUNE_KEY_HELD); }
    OCHECK(keyups == 1u, "TUNE still held: no other, %u key-ups", keyups);
    tune_down = 0; o_pass(0.0f); o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 2u, "let go and held again: another");
    tune_down = 0; for (int i = 0; i < 190; i++) o_pass(0.0f);
    o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 2u, "under 2 s after one: none");
    tune_down = 0; for (int i = 0; i < 12; i++) o_pass(0.0f);
    o_hold(); (void)keyed_ms(6.0f);
    OCHECK(keyups == 3u && strcmp(said, "SWR 6.0: no match, hold TUNE again") == 0, "2 s after: another, no match: %s", said);
    /* let go */
    o_idle(); o_hold(); for (int i = 0; i < 20; i++) { drive_at = o_up() ? drive_at : now_ms + 10u; o_pass(2.0f); }
    OCHECK(o_up(), "keyed"); tune_down = 0; o_pass(2.0f);
    OCHECK(!o_up(), "TUNE let go: off in the same tick");
    o_idle(); o_hold(); tune_down = 0; for (int i = 0; i < 50; i++) o_pass(0.0f);
    OCHECK(keyups == 0u, "let go before the key-up: none");
    /* the main loop held up: SysTick's cut at 3 s */
    o_idle(); o_hold(); for (int i = 0; i < 50 && !o_up(); i++) { drive_at = now_ms + 10u; o_pass(0.0f); }
    while (now_ms - drive_at < 2999u) { now_ms++; Pmr171Tuner_OutTick1ms(); }
    OCHECK(pins_low == 0u, "SysTick: nothing before 3 s");
    now_ms++; Pmr171Tuner_OutTick1ms();
    OCHECK(pins_low == 1u && bias_low == 1u && o_up(), "SysTick: the pins and the bias low at 3 s, no main loop pass");
    o_pass(0.0f); const unsigned n = pins_low; o_pass(0.0f); o_pass(0.0f);
    OCHECK(!o_up() && pins_low <= n + 10u && !out_cut, "the main loop unkeys, the watch ends");
    /* the step: the user's power, Watt protection, no table */
    o_idle(); step_kept = 10; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 1u && out_step_n == 10u, "the user's step 10 is the cap: %u", out_step_n);
    o_idle(); pmr171_watt_w = 5; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 1u && out_step_n == 12u, "Watt protection 5 W: step 12, not 14: %u", out_step_n);
    o_idle(); pmr171_watt_w = 2; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && said && strstr(said, "Watt protection"), "2 W: no step fits, none sent: %s", said ? said : "none");
    o_idle(); memset(out_table, 0, sizeof out_table); o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 1u && out_step_n == 14u, "no table, 40 m: step 14, %u", out_step_n);
    /* what refuses or ends it */
    o_idle(); refuse_every = 1; o_hold(); (void)keyed_ms(1.4f); refuse_every = 0;
    OCHECK(keyups == 0u, "TX lock or the TX range: none");
    o_idle(); refuse_n = 1; o_hold(); (void)keyed_ms(1.4f);
    OCHECK(keyups == 0u && !Pmr171Tuner_Busy() && ts.dmod_mode != DEMOD_CW, "a refused key-up: no second try, the mode back");
    o_idle(); o_hold(); for (int i = 0; i < 20; i++) o_pass(2.0f);
    ts.tune = RadioManagement_Tune(false); o_pass(0.0f);   /* as txprotect's trip */
    for (int i = 0; i < 400; i++) o_pass(0.0f);
    OCHECK(keyups == 1u && !Pmr171Tuner_Busy(), "a trip ends it, nothing keys again");
    o_idle(); o_hold(); for (int i = 0; i < 20; i++) o_pass(2.0f);
    OCHECK(o_up(), "keyed"); (void)Pmr171Tuner_Key(0); o_pass(2.0f);
    OCHECK(!o_up() && !pmr171_tuner_on, "a short press stops it, the tuner stays off");
    /* the row, the tuner on, CAT: as before */
    o_idle(); pmr171_tune_hold = 0; o_hold(); OCHECK(out_st == OUT_IDLE && start_req, "Radio's tuner: the tuner's own tune");
    o_idle(); pmr171_tuner_on = 1; o_hold(); OCHECK(out_st == OUT_IDLE && start_req, "the radio's tuner on: its own tune");
    o_idle(); (void)Pmr171Tuner_Key(1); OCHECK(out_st == OUT_IDLE && start_req, "CAT's long tune: the radio's tuner");
    /* the link: a start, its stop, its own port */
    o_idle(); OCHECK(Pmr171Tuner_LinkStart(0) == 0 && out_st == OUT_ASKED, "a link's start");
    drive_at = now_ms; const unsigned lm = keyed_ms(1.4f);
    OCHECK(keyups == 1u && lm <= 3000u && lm > 2900u, "a link's carrier: 3 s too, %u ms", lm);
    OCHECK(Pmr171Tuner_LinkStart(0) == TUNE_BUSY(OPROTO_TUNE_BUSY_GAP), "and 2 s before another");
    o_idle(); (void)Pmr171Tuner_LinkStart(0); drive_at = now_ms; for (int i = 0; i < 20; i++) o_pass(2.0f);
    OCHECK(o_up() && Pmr171Tuner_Stop(1) == 0 && Pmr171Tuner_Stop(0) == 1, "stopped by its own port"); o_pass(2.0f);
    OCHECK(!o_up(), "a link's stop: off in the next tick");
    o_idle(); refuse_every = 1; OCHECK(Pmr171Tuner_LinkStart(0) != 0 && out_st == OUT_IDLE, "TX lock: a link's start refused"); refuse_every = 0;
    o_idle(); pmr171_tune_hold = 0; pmr171_watt_w = 50; step_kept = 0; pmr171_low_power = 0; reset(0);
}
#endif

int main(void)
{
#ifndef TUNEOFF
    t_outside();
    t_outside_bands();
    t_outside_ends();
    t_outside_421();
    t_outside_seven();
    t_stages();
    t_outside_watts();
    t_outside_tries(); t_outside_read();
    o_idle(); pmr171_tune_hold = 0; pmr171_watt_w = 50; step_kept = 0; pmr171_low_power = 0; swrm.fwd_pwr = 5.0f; reset(0);
#endif
    t_link();
    CHECK(rfp_board_known(&pmr171_board) && Pmr171Tuner_Present(), "a PMR-171 with its tuner");
    const uint8_t b40 = tun_band(7100000u), b20 = tun_band(14200000u);
    CHECK(b40 != TUN_NO_BAND && b20 != TUN_NO_BAND && b40 != b20, "40 m and 20 m are tuner bands");
    uint8_t band, state;

    /* tuner-floor: the TX band's tune step with Low power off (the default), none with it on. The note goes by the step
     * the mode drives at, either way; in watts by the figure, with Low power on only (off, it is raised) */
    reset(0);
    const uint8_t fl = tun_floor_step(tn.lay, 2, 0, 0xFFu, RadioManagement_GetTXDialFrequency());
    CHECK(pmr171_low_power == 0 && fl > 1 && Pmr171Tuner_PowerFloor() == fl, "Low power off: the band's floor");
    pmr171_low_power = 1;
    CHECK(Pmr171Tuner_PowerFloor() == 0, "Low power on: no floor");
    /* fix-364: Watt protection wins (40 m's step 14 gave 4.3 W); only the board variant and power range measured */
    pmr171_low_power = 0;
    for (unsigned w = 1; w <= 50; w++) {
        pmr171_watt_w = (uint8_t)w; step_now = (uint8_t)(fl - 1u);
        CHECK(Pmr171Tuner_PowerFloor() == (w * 10u >= tn.lay->floor_dw[tun_band(RadioManagement_GetTXDialFrequency())] ? fl : 0), "the limit wins");
    }
    const uint8_t va = pmr171_board.a;
    for (unsigned a = 0; a < 5; a++) for (unsigned r = 0; r < 3; r++) for (int ok = 0; ok < 2; ok++) {
        pmr171_board.a = (uint8_t)a; pmr171_txcal.range = (uint8_t)r; pmr171_txcal.ok = ok;
        CHECK((Pmr171Tuner_PowerFloor() != 0) == (a == 2 && r == 0 && ok),
              "the floor on variant 2, range 0, read, only");
    }
    pmr171_board.a = va; pmr171_txcal.range = 0; pmr171_txcal.ok = 1;
    /* watts-screen: the line at each side of its two limits, on a measured band, one not measured, and in AM, whose
     * carrier the meters see a quarter of the figure in */
    trip_dw = 13;
    const uint16_t read40 = tn.lay->floor_dw[b40];
    for (int am = 0; am < 2; am++) {
        const uint16_t k = am ? 4 : 1;
        const uint8_t was = ts.dmod_mode;
        ts.dmod_mode = am ? DEMOD_AM : DEMOD_USB;
        for (keyed_dw = 0; keyed_dw <= 200; keyed_dw++) {
            char exp[40] = "";
            const char *n = Pmr171Tuner_PowerNote();
            if (keyed_dw && keyed_dw < 13 * k) snprintf(exp, sizeof exp, "Under %u.%u W: no SWR trip or auto tune", 13u * k / 10u, 13u * k % 10u);
            else if (keyed_dw && keyed_dw < read40 * k) snprintf(exp, sizeof exp, "Under %u.%u W: no auto tune", (unsigned)read40 * k / 10u, (unsigned)read40 * k % 10u);
            CHECK(read40 > 13 && (exp[0] ? n != NULL && !strcmp(n, exp) : n == NULL), "the power's line at each side of its limits");
        }
        ts.dmod_mode = was;
    }
    keyed_dw = 0; trip_dw = 0; step_now = fl;
    CHECK(tun_read_dw(tn.lay, 7100000u) == read40 && tun_read_dw(tn.lay, 24940000u) >= read40 && tun_read_dw(NULL, 7100000u) == 0,
          "12 m, not measured: the highest measured");
    /* sweep-fix: the SWR sweep's highest step: its own, the tune step, whatever step is set and Low power on or off (the
     * brief: "nobody has to set anything first"); the lowest only with nothing known there, or not in steps */
    for (unsigned rg = 0; rg < 2; rg++) for (unsigned low = 0; low < 2; low++) for (unsigned own = 0; own <= 25; own++) for (unsigned w = 1; w <= 50; w++) {
        pmr171_txcal.range = (uint8_t)rg; pmr171_low_power = (uint8_t)low;
        step_kept = (uint8_t)own; pmr171_watt_w = (uint8_t)w;
        /* tune-range: by the range's own row */
        const uint8_t t40 = tun_tune_step(tn.lay, 2, (uint8_t)rg, 7100000u), t15 = tun_tune_step(tn.lay, 2, (uint8_t)rg, 21200000u);
        const int over = w * 10u < tn.lay->tune[rg].dw[b40] || out_table[t40] > w * 10u;
        CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == (own == 0 || over ? 1 : t40), "40 m: the sweep's highest step");
        CHECK(t15 == 1 && Pmr171Tuner_SweepStep(21000000u, 21450000u) == 1, "15 m, no tune step: the lowest only");
    }
    pmr171_txcal.range = 0; pmr171_low_power = 1; pmr171_watt_w = 50; step_kept = 25;
    /* two ends on two bands: the lower tune step, whichever end; the Watt protection at either */
    const uint8_t t80 = tun_tune_step(tn.lay, 2, 0, 3600000u), t20 = tun_tune_step(tn.lay, 2, 0, 14200000u), t17 = tun_tune_step(tn.lay, 2, 0, 18100000u);
    CHECK(t80 == 8 && t17 == 11 && t20 == 12, "80, 17 and 20 m's steps");
    CHECK(Pmr171Tuner_SweepWatts(14200000u, 12) == 5 && Pmr171Tuner_SweepWatts(14200000u, 14) == 0 && Pmr171Tuner_SweepStep(3600000u, 7100000u) == t80 && Pmr171Tuner_SweepStep(14200000u, 18100000u) == t17, "the lower of the two ends'");
    /* by the watts table where no tune step is measured: the highest at 5.0 W or less, a gap (a stray-signal range) passed over */
    for (unsigned k = 0; k < 31u; k++) sweep_table[k] = k < 8u ? 0u : (uint16_t)((k - 7u) * 12u);     /* 11: 4.8 W, 12: 6.0 W */
    CHECK(Pmr171Tuner_SweepStep(21000000u, 21450000u) == 11 && Pmr171Tuner_SweepWatts(21000000u, 11) == 5, "15 m: the table's step for 5 W");
    step_kept = 1;
    CHECK(Pmr171Tuner_SweepStep(21000000u, 21450000u) == 11, "15 m, step 1 set: the same");
    step_kept = 25;
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12, "40 m: the tune step, not the table's");
    sweep_table[11] = 0u;
    CHECK(Pmr171Tuner_SweepStep(21000000u, 21450000u) == 10, "15 m: under a stray-signal range");
    /* sweep-low: past the table's step by the meters: to 25, never into a stray-signal range or past what the table knows, nowhere
     * from step 1, and never over a held level */
    CHECK(Pmr171Tuner_SweepMost(21000000u, 21450000u, 10) == 10 && Pmr171Tuner_SweepMost(21000000u, 21450000u, 11) == 25, "to 25, not through a stray-signal range");
    sweep_table[21] = 0u;
    CHECK(Pmr171Tuner_SweepMost(21000000u, 21450000u, 12) == 20 && Pmr171Tuner_SweepMost(21000000u, 21450000u, 1) == 1, "to 20 under one at 21; 1 stays 1");
    held_level = 15;
    CHECK(Pmr171Tuner_SweepMost(21000000u, 21450000u, 12) == 15, "held at step 15");
    held_level = 0; sweep_table[21] = 14u * 12u;
    for (unsigned k = 0; k < 8u; k++) sweep_table[k] = 1u;
    CHECK(Pmr171Tuner_SweepMost(21000000u, 21450000u, 1) == 1, "no step of about 5 W known: the lowest, whatever the table gives above it");
    for (unsigned k = 0; k < 8u; k++) sweep_table[k] = 0u;
    pmr171_watt_w = 3;   /* 40 m's 4.0 W is over: the table's highest at 3.0 W or less */
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 9 && Pmr171Tuner_SweepStep(21000000u, 21450000u) == 9, "the Watt protection at 3 W");
    pmr171_watt_w = 50; out_table[12] = 501u;       /* the user's own table gives more at that step than the protection allows */
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 10, "the user's table over the protection");
    out_table[12] = 0u; memset(sweep_table, 0, sizeof sweep_table);
    pmr171_watt_w = 4;   /* 40 m's 4.0 W just fits, 20 m's 4.9 is over */
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12 && Pmr171Tuner_SweepStep(7100000u, 14200000u) == 1, "over the Watt protection at the upper end: the lowest");
    pmr171_watt_w = 3;
    CHECK(Pmr171Tuner_SweepStep(7100000u, 10120000u) == 1, "at the lower end: the lowest");
    pmr171_watt_w = 50;
    /* a level the PA temperature or the duty cap holds: level 25 is step 5, 29 the lowest (30 - step), 0 none */
    for (pmr171_low_power = 0; pmr171_low_power < 2; pmr171_low_power++) {
        held_level = 25; step_kept = 25;
        CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 5, "held at step 5");
        step_kept = 3;
        CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 5, "held at step 5, own 3");
        held_level = 29; step_kept = 25;
        CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 1, "held at the lowest");
        held_level = 0;
    }
    /* power in watts: the sweep's own step, whatever is set */
    watts_on = 1; watts_max = 25;
    for (unsigned own = 1; own <= 25; own += 12) for (unsigned dw = 10; dw <= 200; dw++) {
        step_kept = (uint8_t)own; pmr171_pwr_w = (uint16_t)dw; pmr171_low_power = 1;
        const uint8_t st = Pmr171Tuner_SweepStep(7000000u, 7200000u);
        CHECK(st == 12, "watts, Low power on: the sweep's own step all the same");
        pmr171_low_power = 0;
        CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12, "watts, Low power off: the tune step, under the floor's 14");
    }
    pmr171_low_power = 1; pmr171_pwr_w = 5; step_kept = 25;
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12, "0.5 W set: the same");
    watts_max = 8; pmr171_pwr_w = 200;
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12, "steps past 8 refused as a setting: the same");
    watts_max = 0; watts_floor = 0; step_kept = 6;
    CHECK(Pmr171Tuner_SweepStep(7000000u, 7200000u) == 12, "a band with no points: the same");
    watts_on = 0; pmr171_pwr_w = 0; pmr171_low_power = 0; step_kept = 0;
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
    step_kept = fl; raised_said = 0;
    CHECK(raised_note() == NULL, "at the floor: nothing to say");
    step_kept = 5; pmr171_low_power = 1;
    CHECK(raised_note() == NULL, "Low power on: not raised");
    pmr171_low_power = 0; raised_said = 0; watts_on = 1; pmr171_pwr_w = 10; watts_floor = 42;
    rn = raised_note();
    CHECK(rn != NULL && !strcmp(rn, "Power 4.2 W: tuner's lowest") && raised_note() == NULL, "watts: the floor's watts, said once");
    watts_on = 0; pmr171_pwr_w = 0; step_now = 0; step_kept = 0; raised_said = 0;

    /* fix-364c (review-364-2, medium 1): the tuner's own tune never keys its step over the user's Watt protection. 40 m's
     * tune step gives 4.0 W on range 0 and 4.2 on range 1: a limit of 3 or 4 refuses it with what it needs, one more lets it
     * key; Low power doesn't matter */
    for (unsigned lp = 0; lp < 2u; lp++) for (unsigned rg = 0; rg < 2u; rg++) {
        reset(0);
        const char *const needs = rg ? "Tune needs 5 W: see Watt protection" : "Tune needs 4 W: see Watt protection";
        pmr171_tuner_on = 1; step_kept = 5; pmr171_watt_w = (uint8_t)(3u + rg); pmr171_low_power = (uint8_t)lp; pmr171_txcal.range = (uint8_t)rg;
        tick();
        const char *k = Pmr171Tuner_Key(1);
        CHECK(k && !strcmp(k, needs), "TUNE over the limit: refused at the press, with why");
        k = Pmr171Tuner_CatKey(1);   /* fix-364d (review-364-3, low 2): asked for by CAT, the same note */
        CHECK(k && !strcmp(k, needs), "CAT's tune over the limit: the key's note");
        for (unsigned i = 0; i < 300u; i++) tick();
        CHECK(keyups == 0u && !Pmr171Tuner_Busy(), "TUNE over the limit: no key-up");
        pmr171_watt_w = (uint8_t)(4u + rg);
        k = Pmr171Tuner_Key(1);
        CHECK(k && !strcmp(k, "Tuning at tune step: TUNE stops"), "TUNE at the limit: starts");
        for (unsigned i = 0; i < 300u && keyups == 0u; i++) tick();
        CHECK(keyups == 1u, "TUNE at the limit: keyed");
        run();
        CHECK(Pmr171Tuner_CatKey(0) == NULL && pmr171_tuner_on == 0, "CAT's short press: the tuner off, no note");
        reset(0);
        pmr171_tuner_on = 1; pmr171_watt_w = (uint8_t)(4u + rg);
        tick();
        CHECK(Pmr171Tuner_CatKey(1) == NULL, "CAT's tune at the limit: no note");
        for (unsigned i = 0; i < 300u && keyups == 0u; i++) tick();
        CHECK(keyups == 1u, "CAT's tune at the limit: keyed");
        run();
    }
    /* join-5 (M2): the power held under the tune's step (step 10 after a long over): no tune starts and no relay moves, by
     * the key, CAT, a link or by itself, and the auto tune still comes once the hold is gone; a hold at the step or over it
     * stops nothing. 40 m: step 12 on range 0, 13 on range 1 */
    for (unsigned rg = 0; rg < 2u; rg++) {
        const int at = (int)PMR171_POWER_STEPS - (rg ? 13 : 12);
        static const char cool[] = "Tune: wait, PA cooling";
        reset(0);
        pmr171_tuner_on = 1; step_kept = 25; pmr171_txcal.range = (uint8_t)rg; pmr171_low_power = 0;
        for (unsigned i = 0; i < 50u; i++) tick();   /* the stored state switched in */
        for (int h = at + 1; h <= (int)PMR171_POWER_STEPS - 1; h++) {
            held_level = h;
            const uint32_t want = rly.want, known = rly.known;
            const char *k = Pmr171Tuner_Key(1);
            CHECK(k && !strcmp(k, cool), "TUNE under a hold: refused at the press, with why");
            k = Pmr171Tuner_CatKey(1);
            CHECK(k && !strcmp(k, cool), "CAT's tune under a hold: the key's note");
            CHECK(Pmr171Tuner_LinkStart(0) == ERR(OPE_TX_REFUSED, OPROTO_TUNE_NO_COOL) && !start_req, "a link's: its own reason");
            for (unsigned i = 0; i < 50u; i++) tick();
            CHECK(keyups == 0u && !Pmr171Tuner_Busy() && rly.want == want && rly.known == known, "a hold: no key-up, no relay moved");
        }
        for (int h = 0; h <= at; h += at) {
            reset(0);
            pmr171_tuner_on = 1; held_level = h;
            tick();
            const char *k = Pmr171Tuner_Key(1);
            CHECK(k && !strcmp(k, "Tuning at tune step: TUNE stops"), "a hold at the tune's step, or none: starts");
            for (unsigned i = 0; i < 300u && keyups == 0u; i++) tick();
            CHECK(keyups == 1u, "keyed");
            run();
        }
        auto_reset(TXSW_BY_LINE);
        raised_said = ~0u;
        held_level = (int)PMR171_POWER_STEPS - 10;
        for (unsigned send = 0; send < 3u; send++) {
            auto_tx(3.0f, 6u);
            CHECK(auto_pend != 0, "auto under a hold: each send asks again");
            ts.txrx_mode = TRX_MODE_RX;
            unsigned said = 0;
            for (unsigned i = 0; i < 300u; i++) {
                now_ms += 10u;
                const char *k = Pmr171Tuner_Tick(now_ms);
                said += k && !strcmp(k, cool);
            }
            CHECK(said == (send == 0u) && keyups == 0u && !Pmr171Tuner_Busy(), "auto under a hold: said once, never keyed");
        }
        held_level = 0;
        auto_tx(3.0f, 6u);
        CHECK(auto_pend && auto_unkey(), "the hold gone: the next send's auto tune starts, with no dial move");
        /* join-7 (M2a): a hold that comes during the tune ends it and doesn't use up the automatic tune: the sends under the
         * hold ask and wait, and the first after it tunes. when: 0 before the key-up, 1 as it keys, 2 well into it, 3 a tune
         * by the key after this part's automatic one. Another power with no hold still uses it up */
        for (unsigned when = 0; when < 5u; when++) {
            const uint8_t hold = (uint8_t)(PMR171_POWER_STEPS - 10);
            auto_reset(TXSW_BY_LINE);
            raised_said = ~0u;
            keyups = 0;
            auto_tx(3.0f, 6u);
            CHECK(auto_pend && auto_unkey(), "the automatic tune starts");
            if (when == 3u) {
                run_level();
                CHECK(end_res == TUN_RES_MATCHED && tn.auto_band != TUN_NO_BAND, "tuned: this part used up");
                (void)Pmr171Tuner_Key(1);
                keyups = 0;
            }
            if (when == 0u) held_level = hold;
            for (unsigned i = 0; i < 2000u && !(ts.tune && ts.txrx_mode == TRX_MODE_TX); i++) tick();
            CHECK(keyups == 1u && tuning, "keyed");
            ts.power_level = when == 0u ? hold : ts.tune_power_level;   /* RadioManagement_Tune's: held already, the lower one */
            if (when >= 2u) for (unsigned i = 0; i < 12u; i++) { if (ts.tune) feed(3.0f); tick(); if (ts.tune) ts.power_level = ts.tune_power_level; }
            CHECK(when == 0u || (tuning && end_res == TUN_RES_NONE), "still tuning");
            for (unsigned i = 0; i < 2000u && !ts.tune; i++) tick();    /* a gap between its key-ups */
            if (when != 4u) held_level = hold;
            ts.power_level = hold;                                      /* the protection steps the carrier down */
            tick();
            CHECK(!tuning && !ts.tune && ts.txrx_mode == TRX_MODE_RX && end_res == TUN_RES_POWER, "the hold ends the tune, unkeyed");
            for (unsigned i = 0; i < 50u; i++) tick();
            const unsigned ups = keyups;
            if (when == 4u) {
                auto_tx(3.0f, 6u);
                CHECK(!auto_pend, "no hold: that part's tune is used up, as before");
                ts.txrx_mode = TRX_MODE_RX;
                continue;
            }
            for (unsigned send = 0; send < 3u; send++) {
                auto_tx(3.0f, 6u);
                CHECK(auto_pend != 0, "under the hold: each send asks again");
                CHECK(!auto_unkey() && keyups == ups, "and none tunes");
            }
            held_level = 0;
            auto_tx(3.0f, 6u);
            CHECK(auto_pend && auto_unkey(), "the hold gone: the next send's tune starts");
            run_level();
            CHECK(end_res == TUN_RES_MATCHED && keyups > ups, "and matches");
            auto_tx(3.0f, 6u);
            CHECK(!auto_pend, "once: used up again");
            ts.txrx_mode = TRX_MODE_RX;
        }
        held_level = 0;
    }
    reset(0); pmr171_txcal.range = 0; step_kept = 0; raised_said = 0;
    /* tune-range: TUNE held, keyed at the step of the radio's own power range, the lowest where none was measured (or the
     * range not read); there a reading under the meter's floor ends the tune after one key-up, bypassed, with its text;
     * tune-range-3: at a measured step after TUN_LOW_DWELLS, on both ranges */
    static const struct { uint8_t range, ok; uint32_t hz; uint8_t step; } rs[] = {
        { 0, 1, 14200000u, 12 }, { 0, 1, 18100000u, 11 }, { 0, 1, 7100000u, 12 }, { 0, 1, 1850000u, 7 }, { 0, 1, 3700000u, 8 }, { 0, 1, 21200000u, 1 }, { 1, 1, 14200000u, 1 }, { 1, 1, 18100000u, 10 },
        { 1, 1, 7100000u, 13 }, { 1, 1, 1850000u, 10 }, { 1, 1, 10120000u, 10 }, { 1, 1, 3700000u, 1 }, { 0, 0, 14200000u, 1 }, { 1, 0, 7100000u, 1 } };
    level_min = PMR171_POWER_STEPS - 1u;
    for (unsigned i = 0; i < sizeof rs / sizeof rs[0]; i++) {
        reset(0);
        rx_dial = tx_dial = df.tune_new = rs[i].hz;
        pmr171_low_power = 0; pmr171_watt_w = 50; step_kept = 25;
        pmr171_txcal.range = rs[i].range; pmr171_txcal.ok = rs[i].ok;
        tick();
        const char *k = Pmr171Tuner_Key(1);
        CHECK(k && !strcmp(k, rs[i].step > 1u ? "Tuning at tune step: TUNE stops" : "Tuning, lowest power: TUNE stops"), "TUNE says the power");
        unsigned n = 0, over = 0;
        for (; n < 6000u && (n < 2u || Pmr171Tuner_Busy()); n++) {
            ts.power_level = ts.tune_power_level;
            if (ts.txrx_mode == TRX_MODE_TX) { over += ts.tune_power_level != PMR171_POWER_STEPS - rs[i].step; Pmr171Tuner_Reading(0.01f, 0.001f); }
            tick();
        }
        char what[80];
        snprintf(what, sizeof what, "range %u read %u, %u Hz, step %u: %u key-ups, end %d", rs[i].range, rs[i].ok, (unsigned)rs[i].hz, rs[i].step, keyups, end_res);
        CHECK(n < 6000u && keyups == (rs[i].step > 1u ? TUN_LOW_DWELLS : 1u) && !over && end_res == TUN_RES_LOW_POWER && tn.state == TUN_BYPASSED
              && !strcmp(Pmr171Tuner_StatusText(), "Bypassed: low power"), what);
    }
    level_min = 0; step_kept = 5; pmr171_txcal.ok = 1; reset(0);
    pmr171_low_power = 0; pmr171_txcal.range = 0;
    /* the limit lowered after the start (a link's set): no key-up over it */
    reset(0);
    pmr171_tuner_on = 1; pmr171_watt_w = 20;
    tick();
    (void)Pmr171Tuner_Key(1);
    tick();
    CHECK(Pmr171Tuner_Busy() && keyups == 0u, "started under a limit of 20 W, not keyed yet");
    pmr171_watt_w = 3;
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
            said += t && !strcmp(t, "Tune needs 4 W: see Watt protection");
        }
        CHECK(said == (send == 0u) && keyups == 0u && !Pmr171Tuner_Busy(), "auto over the limit: said once, never keyed");
    }
    pmr171_watt_w = 4;   /* raised: the next send at SWR 3 tunes, with no dial move */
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
        /* Aram's review of #414: a link's Stop while the operator still sends: the auto tune due at the unkey goes; a port
         * that lost control (each pass, tune_owner_check) leaves it */
        for (int any = 0; any < 2; any++) {
            auto_reset(TXSW_BY_LINE);
            auto_tx(3.0f, 6u);
            CHECK(auto_pend, "the PTT line at SWR 3: auto_pend set");
            CHECK(Pmr171Tuner_Stop(any ? PMR171_TUNE_ANY : 0) == any && !stop_req, any ? "a link stops it" : "a port is lost: nothing of its own");
            auto_tx(3.0f, 6u);
            CHECK(auto_unkey() == !any && (!any || keyups == 0u), any ? "after a Stop: no auto tune at the unkey" : "a port lost: the auto tune runs");
        }
    }
    /* point 6: the strip's T shows auto tune armed (Pmr171Tuner_AutoArmed): the tuner on and Auto tune at SWR not off */
    auto_reset(TXSW_BY_LINE);
    CHECK(Pmr171Tuner_AutoArmed(), "the tuner on, auto at SWR 2.0: armed");
    pmr171_tuner_auto = PMR171_TUNER_AUTO_OFF;
    CHECK(!Pmr171Tuner_AutoArmed(), "Auto tune at SWR off: not armed");
    pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;
    pmr171_tuner_on = 0;
    CHECK(!Pmr171Tuner_AutoArmed(), "the tuner off: not armed");

#ifndef TUNEOFF
    /* fix-333-7: a tune running, another key-up asked (a PTT): the tune ends before anything keys */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    ts.ptt_req = true;   /* before the tune's own key-up */
    run();
    CHECK(keyups == 0u && end_res == TUN_RES_PTT && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX,
          "PTT asked before the tune's key-up: the tune ended, nothing keyed, the PTT dropped");
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    run_to_start();
    for (unsigned i = 0; i < 2000u && keyups == 0u; i++) tick();
    CHECK(keyups == 1u && ts.txrx_mode == TRX_MODE_TX, "the tune keyed");
    ts.ptt_req = true;   /* while the tune's carrier is on */
    run();
    CHECK(keyups == 1u && end_res == TUN_RES_PTT && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX,
          "PTT asked while the tune keyed: the tune ended and unkeyed, the PTT keyed nothing after it");
    printf("tuner glue: %d checks, %d failed\n", checks, failed);
    /* keyed-mode: a power-off with the tune's CW carrier keyed and its unkey not run yet ends unkeyed by the
     * TX switch, the user's mode back for the save (a keyed mode change is refused, #311) */
    reset(0);
    const uint8_t user_mode = ts.dmod_mode;
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    for (unsigned i = 0; i < 2000u && keyups == 0u; i++)
        tick();
    CHECK(user_mode != DEMOD_CW && ts.txrx_mode == TRX_MODE_TX && ts.dmod_mode == DEMOD_CW, "power-off keyed: the tune's CW carrier keyed");
    unkey_late = 1;
    switches = 0;
    Pmr171Tuner_PowerOff();
    unkey_late = 0;
    CHECK(ts.txrx_mode == TRX_MODE_RX && switches == 1u && !ts.ptt_req, "power-off keyed: unkeyed by the TX switch");
    CHECK(ts.dmod_mode == user_mode, "power-off keyed: the user's mode in the save, not the tune's CW");
    /* fix-333-4 (review-333-3 L1): a power-off keyed by a tune outside the tuner glue (the TUNE key's, the SWR
     * sweep's: the glue's tuning 0) with CAT's PTT held: the tune's own off unkeys and puts the user's power step
     * back for the save, and CAT's PTT is dropped */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    const uint8_t mode_now = ts.dmod_mode;
    ts.power_level = 1u;           /* the tune's step, set by its RadioManagement_Tune(true) */
    tune_step_back = 4u;           /* the user's */
    ts.tune = 1;
    ts.txrx_mode = TRX_MODE_TX;
    cat_ptt = 1;
    switches = 0;
    Pmr171Tuner_PowerOff();
    CHECK(ts.txrx_mode == TRX_MODE_RX && ts.tune == 0 && switches == 1u, "power-off in another tune: unkeyed by the tune's own off");
    CHECK(ts.power_level == 4u, "power-off in another tune: the user's power step in the save");
    CHECK(cat_ptt == 0 && !ts.ptt_req, "power-off keyed: CAT's PTT dropped");
    CHECK(ts.dmod_mode == mode_now, "power-off in another tune: the user's mode in the save");
    tune_step_back = 0xFFu;
    cat_ptt = 0;
    /* review-333-3 L2: keyed in the tune's CW with no TX/RX switch possible: nothing unkeys and the mode isn't
     * written while keyed (the hold stays); the save then writes nothing (UiConfiguration_SaveEepromValues refuses
     * in TX), so the stored mode stays the user's */
    reset(0);
    pmr171_tuner_on = 1;
    tick();
    (void)Pmr171Tuner_Key(1);
    for (unsigned i = 0; i < 2000u && keyups == 0u; i++)
        tick();
    CHECK(ts.txrx_mode == TRX_MODE_TX && ts.dmod_mode == DEMOD_CW, "no switch: the tune's CW carrier keyed");
    unkey_late = 1;
    no_switch = 1;
    cat_ptt = 1;
    switches = 0;
    Pmr171Tuner_PowerOff();
    no_switch = 0;
    unkey_late = 0;
    CHECK(ts.txrx_mode == TRX_MODE_TX && switches == 0u && ts.dmod_mode == DEMOD_CW && Pmr171Tuner_CwHeld(),
          "no switch: still keyed in CW, no mode written, the hold kept");
    CHECK(cat_ptt == 0 && !ts.ptt_req, "no switch: the PTT requests dropped all the same");
    cat_ptt = 0;
#endif
    printf("tuner glue keyed-mode: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
