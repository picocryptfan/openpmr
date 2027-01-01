/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX protection glue (see pmr171_txprotect_glue.h).
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "pmr171_eepromcal_glue.h"   /* review-66 note 6: Pmr171EepromCal_PwrWBad */
#include "ui_driver.h"
#include "cat_driver.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_expander_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_txswitch_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "txprotect.h"
#include "vu_bench.h"       /* vu-steps: the bands' stops */
#include "txrefuse.h"
#include "pmr171_txrefuse_glue.h"
#include "cw_gen.h"
#ifdef PMR171_PROTECT_FORCED
#ifndef PMR171_RX_ONLY
#error "PMR171_PROTECT_FORCED is for the receive-only test image firmware-pmr171-protect only"
#endif
#include "txpforce.h"
/* tx-plan 3 F: the forced readings (firmware/txprotect/txpforce.h); the case now and what each case showed, for an SWD read */
txpf_t pmr171_protect_forced;
static _Bool forced_ready;
static uint8_t Pmr171TxProtect_ForcedModel(void)
{
    if (!forced_ready)
    {
        txpf_init(&pmr171_protect_forced);
        forced_ready = 1;
    }
    return txpf_model(&pmr171_protect_forced, pmr171_rfpath_model, PMR171_RFPATH_MODEL_UNSET);
}
#define PROT_MODEL Pmr171TxProtect_ForcedModel()
#else
#define PROT_MODEL pmr171_rfpath_model
#endif
#ifdef PMR171_CAT
#include "pmr171_cat_glue.h"
#endif

uint8_t pmr171_tot_timer = PMR171_TOT_DEFAULT;
uint8_t pmr171_watt_w = TXPR_WATT_HF_DEFAULT;
uint8_t pmr171_vu_lim[2];              /* vu-steps: settings 644 and 645, 2 m's and 70 cm's own watt limits; 0: not set */
uint8_t pmr171_pa_temp_limit = TXPR_TEMP_DEFAULT;   /* pa-temp-limit: setting 878 */
uint8_t pmr171_pa_throttle = TXPR_THROTTLE_DEFAULT;   /* full-power: setting 637 */
volatile uint32_t pmr171_txpr_trip_count;
volatile uint8_t  pmr171_txpr_trip_last;

/* issue #153 item 4: the TRP1 trip diagnostics block (pmr171_txprotect_glue.h), read over SWD by
 * run.py diag.  'used' keeps it when nothing in the firmware reads it. */
#define PMR171_TRP1_MAGIC 0x31505254u   /* 'T','R','P','1' little-endian */
volatile pmr171_trp1diag_t pmr171_trp1diag __attribute__((used)) = { .magic = PMR171_TRP1_MAGIC };

static void Pmr171TxProtect_Trp1Record(txpr_reason_t r, uint32_t hz, uint32_t ms)
{
    if ((unsigned)r < (unsigned)TXPR_REASON_COUNT && pmr171_trp1diag.count[r] != 0xffffu)
        pmr171_trp1diag.count[r]++;             /* saturating: a stuck trip can't wrap the count */
    pmr171_trp1diag.last_tick   = ms;
    pmr171_trp1diag.last_hz     = hz;
    pmr171_trp1diag.last_keyup  = Pmr171Meters_Keyups();
    pmr171_trp1diag.last_reason = (uint8_t)r;
}

static float  fwd_last;                /* the last result's forward power, W */
static float  shown_last;              /* fix-133-6: its shown forward power (the tuner's), W: the tune floor's */
static float  fwd_x1_last;             /* and in the stock's own watts, for the SWR time's floor */
static char   watt_text[TXPR_WATT_TEXT_MAX];

static txpr_t prot;
static uint8_t prot_model = 0xff;      /* the model prot was set up for */
static _Bool  prot_ready;
static _Bool  swr_new;
static float  swr_last = 1.0f;
static _Bool  watt_early;                      /* vu-join: Pmr171TxProtect_WattEarly's, of the last result */
static _Bool  carr_due, carr_none, carr_rev;   /* tx-guards: Pmr171TxProtect_Carrier's, of the last result */
static uint32_t last_ms;               /* HAL_GetTick() at the last tick */
static uint32_t drive_ms;              /* HAL_GetTick() when the key-up's drive went on */
static _Bool  drive_set;               /* drive_ms not yet taken by a keyed tick */
static _Bool  req_seen;                /* a refused key-up since the last tick */
static txpr_reason_t pending;          /* to show at the next tick */
static _Bool  shown;                   /* one text per PTT press */
static _Bool  pass_shown;              /* vu-uncal: the watt pass's warning is up in this TX */
static uint32_t pass_ms;               /*   and when it was last drawn */
static _Bool  hot_shown;               /* screens-fix: the heat guard's note is up in this TX */
static uint32_t hot_ms;                /*   and when it was last drawn */
static _Bool  long_shown;              /* tx-timer-long: the duty budget's note is up in this TX */
static uint32_t long_ms;               /*   and when it was last drawn */
static txpr_step_t step;               /* the step-down while hot, held */
static txpr_send_t send_ask;           /* tx-timer-long: a send's own limit, waiting for its key-up */
static uint8_t level_cap;             /* the lowest level allowed at the last tick, 0 none: band-drive-2 power_min, band-drive-3 hold_next, pa-derate step_max */

static txpr_t *Pmr171TxProtect_State(void)
{
    if (!prot_ready || prot_model != PROT_MODEL)
    {
        txpr_init(&prot, PROT_MODEL, TXPR_ANY_VARIANT);
        prot_model = PROT_MODEL;
        prot_ready = 1;
    }
    return &prot;
}

int Pmr171TxProtect_KeyUp(void)
{
    txpr_t *p = Pmr171TxProtect_State();
    txpr_reason_t r = ts.txrx_mode == TRX_MODE_TX ? p->latch : txpr_keyup(p);
    if (r != TXPR_OK)
    {
        req_seen = 1;                  // a key request: it keeps a trip's latch
        if (!shown)
        {
            pending = r;
        }
    }
    return (int)r;
}

/* The latched trip's reason: the voice keyer tells the TX timer from a trip */
int Pmr171TxProtect_Latch(void) { return (int)Pmr171TxProtect_State()->latch; }
int Pmr171TxProtect_KeyUpAnswer(void) { return (int)txpr_keyup(Pmr171TxProtect_State()); }
/* unkey-order: the step-down's level not given back yet (txpr_step does it at the first unkeyed tick) */
int Pmr171TxProtect_RestorePending(void) { return step.stepped; }

int Pmr171TxProtect_LevelHeld(void) { return level_cap; }
/* vu-watts-3: what LevelHeld's level is for: the long-sending budget alone, or the PA's heat; TXPR_OK without one */
int Pmr171TxProtect_HeldFor(void)
{
    const txpr_t *p = Pmr171TxProtect_State();
    if (level_cap == 0u)
        return (int)TXPR_OK;
    return (int)(txpr_held_long(p) ? TXPR_PA_DUTY : TXPR_HIGH_TEMP);
}
uint8_t Pmr171TxProtect_DutyAhead(uint32_t hz, uint32_t ms)
{
    const txpr_t *p = Pmr171TxProtect_State();
    const uint8_t s = txpr_duty_ahead(p, ms), w = s != 0u ? Pmr171EepromCal_DwStep(hz, p->b->duty_cap_dw) : 0u;
    return w != 0u ? w : s;             /* the step of the budget's watts on hz; its own step where they aren't known */
}

/* fix-374-2: the unkeyed tick's own restore, now: before a set by the computer in the 10 ms after an unkey, so the set
 * comes on top of it. In the main loop, as the tick; keyed, or with a tune's key-up under way, nothing */
void Pmr171TxProtect_RestoreNow(void)
{
    if (!step.stepped || ts.txrx_mode == TRX_MODE_TX || ts.tune || Pmr171TxCarrier_TuneKeyingUp())
        return;
    const uint32_t freq = RadioManagement_GetTXDialFrequency();
    const uint8_t lvl = txpr_step_w(&step, false, false, ts.power_level, ts.power_level, level_cap, Pmr171EepromCal_PwrWOn(freq) != 0);
    if (lvl != TXPR_LEVEL_KEEP)
        (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(freq), lvl);
}

/* fix-374-3: a power level set while keyed: 1 when it is still there after the unkey. Not in a tune with a power of its
 * own (its end puts the level from before it back), nor, while the level is held for a hot PA, more power than the level
 * given back at the unkey; in a tune HoldStart takes none, so only one under the held level counts there */
int Pmr171TxProtect_LevelTakes(uint8_t level)
{
    if (ts.tune && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT)
        return 0;
    if (!step.stepped && (level_cap == 0u || level >= level_cap))
        return 1;
    if (ts.tune && level <= level_cap)
        return 0;
    return level >= (step.stepped ? step.saved : ts.power_level);   /* a higher level is less power */
}

/* band-drive-3: a keyed call held before a tick took the step (a key-up while the PA is hot): the user's level, by the
 * tick's own rule (before tune when tune set its own; the tune's key-up runs before ts.tune is set), given back at
 * the unkey as the step-down's is */
void Pmr171TxProtect_HoldStart(uint8_t asked)
{
    const _Bool tune = ts.tune || Pmr171TxCarrier_TuneKeyingUp();
    if (!step.stepped)
    {
        step.saved = (tune && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT) ? ts.power_temp : ts.power_level;
        step.stepped = 1;
    }
    if (!tune)
    {
        txpr_step_lower(&step, asked);   // review on #299, point 3: a lower power asked while held is given back at the unkey
    }
}

/* Another check's refusal (txswitch), shown and latched as the protection's own */
int Pmr171TxProtect_Stepped(void)
{
    return step.stepped ? 1 : 0;
}

void Pmr171TxProtect_Refused(int reason)
{
    req_seen = 1;
    if (!shown)
    {
        pending = (txpr_reason_t)reason;
    }
}

/* tx-guards: before SwrResult, the same result: a carrier that must read forward power, none read, and power seen reflected */
void Pmr171TxProtect_Carrier(int due, int fwd_none, int rev_seen)
{
    carr_due = due != 0;
    carr_none = fwd_none != 0;
    carr_rev = rev_seen != 0;
}

void Pmr171TxProtect_WattEarly(int early)
{
    watt_early = early != 0;
}

void Pmr171TxProtect_SwrResult(float swr, float fwd_w, float fwd_x1_w, float shown_w)
{
    swr_last = swr;
    fwd_last = fwd_w;
    fwd_x1_last = fwd_x1_w;
    shown_last = shown_w;
    swr_new = 1;
}

float Pmr171TxProtect_SwrLast(void)
{
    return swr_last;
}

uint8_t Pmr171TxProtect_Band(uint32_t hz)
{
    const txpr_t *p = Pmr171TxProtect_State();
    return p->b ? (hz >= p->b->vu_from_hz ? 1u : 0u) : 0xffu;
}

/* vu-steps: the user's own watt limit at hz: HF's Watt protection, and one each on 2 m and 70 cm.  One not set yet is the band's stop, or the Watt
 * protection where that was set under its default: it spoke there before these two */
uint8_t Pmr171TxProtect_UserW(uint32_t hz)
{
    const txpr_t *p = Pmr171TxProtect_State();
    if (p->b == NULL || hz < p->b->vu_from_hz)
        return pmr171_watt_w;
    const int s = hz >= 300000000u;
    const uint8_t most = s ? VU70_ON_STOP_W : VU2M_ON_STOP_W, set = pmr171_vu_lim[s];
    return set >= TXPR_WATT_MIN && set <= most ? set : pmr171_watt_w < TXPR_WATT_HF_DEFAULT && pmr171_watt_w < most ? pmr171_watt_w : most;
}

uint8_t Pmr171TxProtect_WattLimit(uint32_t hz)
{
    const txpr_t *p = Pmr171TxProtect_State();
    return p->b ? txpr_watt_limit_full(p->b, Pmr171TxProtect_UserW(hz), hz, Pmr171TxCarrier_VuStopW(hz)) : 0u;   // watt-protect: always on, the V/UHF cap under it
}

int Pmr171TxProtect_FullOver(float fwd_w, uint8_t stop_w, int early) { return txpr_full_over(fwd_w, stop_w, Pmr171TxProtect_UserW(RadioManagement_GetTXDialFrequency()), early != 0) ? 1 : 0; }
int Pmr171TxProtect_FullMay(float w, int keyed)
{
    int16_t c = 0;
    const int known = Pmr171Meters_PaTempC(&c) != 0;
    return txpr_full_may(Pmr171TxProtect_State()->b, Pmr171TxProtect_UserW(RadioManagement_GetTXDialFrequency()), w, known, c, keyed != 0) ? 1 : 0;
}

static void Pmr171TxProtect_PaOff(void)
{
    Board_SetPaBiasValue(0);              // RadioManagement_DisablePaBias (static there); UHSDR drives one DAC channel
#ifndef PMR171_RX_ONLY
    Pmr171TxSwitch_PinsLow();             // PB1 and PA9 low, as the stock's trip (0x0806d1a0(0)): before any I2C, as txsw_unkey
#endif
    Board_EnableTXSignalPath(false);      // UHSDR's TX enable
    (void)expander_set_bit(&pmr171_expanders, 2, 3, 0);   // a guard firing mid-transfer may fail these; the pins are already low
    (void)expander_set_bit(&pmr171_expanders, 2, 4, 0);
}

void Pmr171TxProtect_FaultOff(void)
{
    Pmr171TxProtect_PaOff();
}

static void Pmr171TxProtect_Unkey(void)
{
    ts.ptt_req = false;
#ifdef PMR171_CAT
    // fix-328-4: a CAT key-up ends with the trip, as at a refusal: its flags would hold the trip's
    // latch (key_req) and let the CAT idle rule (cat_tx_idle) end a later key-up of another path
    CatDriver_DropPtt();
#endif
    if (ts.tune)
    {
        ts.tune = RadioManagement_Tune(false);
    }
    else if (RadioManagement_SwitchTxRx_Possible())
    {
        RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
    }
    // else: tried again at the next tick; the PA path is already off on an SWR trip
}

/* tx-timer-long: a key that is not a send's */
static _Bool Pmr171TxProtect_OtherKey(void)
{
    return ts.tune || CatDriver_CatPttActive() || Board_PttDahLinePressed();
}

int Pmr171TxProtect_SendLimit(uint32_t ms)
{
    return txpr_send_ask(&send_ask, ms, HAL_GetTick(), ts.txrx_mode == TRX_MODE_TX || Pmr171TxProtect_OtherKey()) ? 1 : 0;
}

void Pmr171TxProtect_DriveOn(void)
{
    drive_ms = HAL_GetTick();
    drive_set = 1;
}

uint32_t Pmr171TxProtect_DriveMs(void)
{
    return drive_ms;
}

const char *Pmr171TxProtect_Tick(uint32_t ms)
{
    txpr_t *p = Pmr171TxProtect_State();
    // tune-fix: the time now, next to the audio clock's read below, not the 10 ms block's start: a key-up
    // earlier in the block (the tuner's or the sweep's) read as a clock stall
    ms = HAL_GetTick();
    const uint32_t dt = ms - last_ms;   // SysTick, not the audio clock; a stall counts in full
    const _Bool keyed = ts.txrx_mode == TRX_MODE_TX;
    uint32_t pre = 0;                   // of dt, the time before the drive went on: not keyed
    uint32_t pre_next = 0;              // a drive-on after ms: the time from ms to it, in the next tick's dt
    if (keyed && drive_set)
    {
        pre = txpr_pre_drive_ms(last_ms, ms, drive_ms);  // a drive-on after ms (the key-up later in this pass): all of dt
        pre_next = txpr_post_drive_ms(ms, drive_ms);     // VOX, the key-up in the 10 ms block: the rest, left out next tick
        drive_set = 0;
    }
    last_ms = ms;

    int16_t temp_c = 0;
    const uint32_t freq = RadioManagement_GetTXDialFrequency();
    txpr_in_t in = {
        .keyed = keyed,
        .key_req = req_seen || ts.ptt_req || ts.tune || CatDriver_CatPttActive()
                   || Board_PttDahLinePressed() || CwGen_SenderBusy(),
        .swr_new = swr_new,
        .watt_early = watt_early || Pmr171TxCarrier_VuCame() != 0,
        .vu_chip = Pmr171TxCarrier_VuChip() != 0,   // vu-try
        .vu_full_w = Pmr171TxCarrier_VuStopW(freq), // vu-full; gps-find: and On's own under 435 MHz
        .vu_low = Pmr171TxCarrier_VuLow() != 0,
        .vu_over_w = Pmr171TxCarrier_VuOverW(),   // vu-17
        .swr = swr_last,
        // only while the sweep is keyed, a live one only at the lowest power step (sweep-fix-2); meter-reads: not while reads fail
        .swr_scan = Pmr171SwrSweep_Scan() != 0 && !Pmr171SwrSweep_Raised() && !Pmr171Meters_PwrFailing(),
        // a tune runs: the trip only over the board's tune limit (fix-133-tune); a live sweep over the lowest step too (sweep-power-2)
        .swr_tune = Pmr171Tuner_SwrHeld() != 0 || Pmr171SwrSweep_Raised() != 0,
        // tune-outside: the carrier for an outside tuner: the trip over 10 for its first 3 s only
        .tune_out = ts.tune != 0 && Pmr171Tuner_OutCarrier() != 0,
        .tune_low = Pmr171Tuner_OutCarrier() == 2,   // tune-wire
        // fix-133-4: a key-up not the tune's (the tuner's keyed is TX and ts.tune) gets the normal limits; meter-reads:
        // failing power reads lift the tune's watchdog hold through tune_other, and keep the tune's counts
        .tune_other = (keyed && !ts.tune) || Pmr171Meters_PwrFailing(),
        .temp_known = Pmr171Meters_PaTempC(&temp_c) != 0,
        .temp_c = temp_c,
        .bat_known = 1,                 // 0 until read: out of range, refused
        .bat_10mv = Pmr171Meters_Supply10mv(),
        .freq_hz = freq,
        // review-n9-a L1, before a key gives plain TUNE again: with power in watts, or the tuner's floor, the drive isn't
        // step 1's though the kept step is 1, and plain TUNE's hold must not apply
        .lowest_step = txpr_lowest_step(ts.power_level, RadioManagement_PowerStepSet() != 0u),   // fix-134-1: step 1 of the steps only (tune's too)
        .vu_uncal = Pmr171Meters_VuUncal() != 0,   // fix-134-1: the pass only while the V/UHF factor is not known
        .tune = ts.tune != 0,           // fix-134-2: plain TUNE: no pass
        .swr_threshold = ts.vswr_protection_threshold,
        .tot_s = pmr171_tot_timer,
        .clock = ts.sysclock,           // must move while keyed
        .dt_ms = dt,
        .pre_key_ms = pre,              // the first keyed tick: txpr counts only the keyed part for the SWR watchdog
        .pre_next_ms = pre_next,        //   and of the second's, leaves out the time before the drive-on
        .fwd_w = fwd_last,
        .shown_w = shown_last,          // fix-133-6: the tune floor's, the tuner's watts
        .vu_row = Pmr171Meters_VuRowOn() != 0,     // vu-2m-mend: a watt limit under the V/UHF cap goes by them
        .swr_fwd_w = fwd_x1_last,
        .carrier_due = carr_due,     // tx-guards
        .fwd_none = carr_none,
        .rev_seen = carr_rev,
        .watt_w = Pmr171TxProtect_UserW(freq),
        .temp_limit_c = pmr171_pa_temp_limit,
        .throttle_c = pmr171_pa_throttle,
    };
    in.send_other = Pmr171TxProtect_OtherKey();                                // tx-timer-long: a send's own limit
    in.send_ms = txpr_send_in(&send_ask, ms, keyed, in.send_other);
#ifdef PMR171_PROTECT_FORCED
    txpf_apply(&pmr171_protect_forced, &in);   // the case's reading replaces the real one
#endif
    swr_new = 0;
    req_seen = 0;

    txpr_out_t out;
    txpr_tick(p, &in, &out);
    const uint8_t cap_was = level_cap;
    {
        // pa-derate: the hold's watts as a step of the band in use, the row's own step where its watts aren't known, V/UHF
        // too; then as a level (step s is level 30 - s); step 1, or not in steps: the lowest level
        const uint8_t lmin = RadioManagement_PowerLevelMin();
        const uint8_t by_dw = out.dw_max == TXPR_DW_ANY ? 0u : Pmr171EepromCal_DwStep(freq, out.dw_max);
        const uint8_t step_max = by_dw != 0u ? by_dw : out.step_max;
        level_cap = (out.power_min || out.hold_next) ? lmin
                  : step_max >= TXPR_POWER_STEPS ? 0u
                  : (step_max <= 1u || RadioManagement_PowerStepSet() == 0u) ? lmin
                  : (uint8_t)(TXPR_POWER_STEPS - step_max);
    }
                                                  // band-drive-2: before the step below, which may call RadioManagement_SetPowerLevel;
                                                  // band-drive-3: unkeyed too, so the next key-up's own call is held (only keyed calls are)
    Pmr171Meters_TxLastKey(in.keyed, ms, freq, in.temp_known, in.temp_c);   // tx-meter: the last key-up's record

    if (out.pa_off)
    {
        Pmr171TxProtect_PaOff();
    }
    if (out.abort_send)                 // a trip, a latch, or unkeyed any refusal of a key request (pa-derate: the duty stop too)
    {
        CwGen_AbortSending();           // the CW text and the digital modes' TX buffer: no re-key
        CwGen_DropKept();               // cw-key-memory: nor what a key's over hasn't sent yet
    }
    {
        // the user's level: before tune when tune set its own (RadioManagement_Tune)
        const uint8_t user = (ts.tune && ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT) ? ts.power_temp : ts.power_level;
        /* fix-66-2: with power in watts, set again on the step-down's first tick and release, even at step 1 */
        /* watts-fix: in watts, or raised to the tuner's floor, the drive can be over the level kept: every cap that comes down sets it again */
        const bool raised = Pmr171EepromCal_PwrWOn(freq) != 0 || Pmr171Tuner_PowerFloor() > RadioManagement_PowerStepSet();
        const uint8_t lvl = txpr_step_floor(txpr_step_w(&step, in.keyed && level_cap != 0u, in.keyed, ts.power_level, user, level_cap,   /* step 1, or pa-derate's cap */
                                        raised),
                                            raised, in.keyed, ts.power_level, level_cap, cap_was);   /* fix-66-8: steps on a band with top 0 */
        if (lvl != TXPR_LEVEL_KEEP)
        {
            (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(freq), lvl);
        }
    }
    if (out.unkey)
    {
        Pmr171TxProtect_Unkey();
    }
    if (out.tripped != TXPR_OK)
    {
        Pmr171Meters_TxLastTrip((uint8_t)out.tripped, out.tripped == TXPR_WATT_HIGH, out.tripped == TXPR_VSWR_HIGH,
                               out.tripped == TXPR_HIGH_TEMP || out.tripped == TXPR_NO_TEMP);
        pending = out.tripped;
        shown = 0;
        pmr171_txpr_trip_last = (uint8_t)out.tripped;
        pmr171_txpr_trip_count++;             // acall-trip: A-CALL's run ends on every trip, not only the watt one
        Pmr171TxProtect_Trp1Record(out.tripped, freq, ms);   // issue #153 item 4: the SWD trip diag
        Pmr171TxRefuse_Trip((uint8_t)out.tripped);   // trip-push: the links get PTT_STATE off, reason 1, 32 + the trip's reason
    }
    if (!in.keyed && !in.key_req && pending == TXPR_OK)
    {
        shown = 0;
    }

    if (pending != TXPR_OK && !in.keyed)
    {
        const char *txt = txpr_text(pending);
        int tb;
        int wb;
        if (pending == TXPR_BAD_SETTING && (wb = Pmr171EepromCal_PwrWBad(RadioManagement_GetTXDialFrequency())) != 0)
        {
            txt = wb == 2 ? "NO TX: 10 m FM: 15 W ONLY\nSET 15-20 W OR STEPS"   // watts-power: wattset.h's WATTSET_FM10_NOTE
                          : "NO TX: POWER IN WATTS UNDER 1 W\nSET 1-50 W OR STEPS";   // review-66 note 6: names the setting
        }
        else if (pending == TXPR_BAD_SETTING && (tb = Pmr171EepromCal_PwrTableBad(RadioManagement_GetTXDialFrequency())) != 0)
        {
            txt = tb == PWRTAB_FALLING ? "NO TX: POWER TABLE NOT RISING\nFIX THE BAND'S POINTS OR STEPS"
                                       : "NO TX: POWER TABLE REFUSED\nCHECK THE BAND'S POINTS OR STEPS";   // #66 blocking 1
        }
        if (pending == TXPR_WATT_HIGH && p->latch == TXPR_WATT_HIGH)
        {
            txpr_watt_text(p, watt_text, sizeof watt_text);   // two lines: the reading, the limit, what to do
            txt = watt_text;
        }
#ifdef PMR171_PROTECT_FORCED
        txpf_shown(&pmr171_protect_forced, pending);   // recorded for the case; the next press runs the next case
#endif
        pending = TXPR_OK;
        shown = 1;
        return txt;
    }
#ifndef PMR171_RX_ONLY
    // vu-join: a V/UHF unkey the BK4819 never heard: tried again here, after the unkey's own tries
    static uint32_t left_ms;
    static uint8_t left_shown;
    if (Pmr171TxCarrier_LeftTick(ms) == 2 && (!left_shown || ms - left_ms >= 900u))
    {
        left_shown = 1;                 // to the restart: given again, so a key press or a refused key-up's text can't take it away
        left_ms = ms;
        return "CARRIER MAY STILL BE ON\nTAKE THE SUPPLY OFF";
    }
#endif
    // vu-uncal: while an unknown V/UHF reading passes the watt protection, the warning stays up: given
    // again each 900 ms, drawn once and held to the key-up's end (firmware/uikeys/alertline.h)
    // screens-fix: while the PA heat guard holds the lowest step, the note says so and why, given again and held
    // as the watt pass's; one note at a time, this one first
    if (!out.power_min)
    {
        hot_shown = 0;
    }
    else if (!hot_shown || ms - hot_ms >= 900u)
    {
        hot_shown = 1;
        hot_ms = ms;
        return TXPR_HOT_MIN_TEXT;
    }
    else
    {
        return NULL;
    }
    if (!out.watt_pass)
    {
        pass_shown = 0;
    }
    else if (!pass_shown || ms - pass_ms >= 900u)
    {
        pass_shown = 1;
        pass_ms = ms;
        return TXPR_WATT_PASS_TEXT;
    }
    // tx-timer-long: while the duty budget holds less than the power set (a higher level is less power). In watts the
    // step that gives them isn't kept, so the note is given there whatever they are: it names a limit, not a drop
    if (!out.long_tx || !((step.stepped ? step.saved : ts.power_level) < level_cap || Pmr171EepromCal_PwrWOn(freq) != 0))
    {
        long_shown = 0;
    }
    else if (!long_shown || ms - long_ms >= 900u)
    {
        long_shown = 1;
        long_ms = ms;
        return Pmr171TxCarrier_FmByChip(freq) ? TXPR_LONG_TX_CHIP_TEXT
             : RadioManagement_PowerStepSet() == 0u ? TXPR_LONG_TX_MIN_TEXT
             : Pmr171EepromCal_DwStep(freq, out.dw_max) != 0u ? TXPR_LONG_TX_W_TEXT : TXPR_LONG_TX_TEXT;
    }
    return NULL;
}
