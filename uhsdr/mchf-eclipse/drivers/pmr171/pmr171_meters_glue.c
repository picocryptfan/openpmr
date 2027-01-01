/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 board: the meters' ADC reads (pmr171_meters_glue.h).
 */
#include <math.h>
#include "uhsdr_board.h"
#include "adc.h"
#include "ui_driver.h"
#include "radio_management.h"
#ifdef PMR171_CAT
#include "pmr171_cat_glue.h"   /* before the headers that take in <stdbool.h> (the bool order check) */
#endif
#include "pmr171_rfpath_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_usercal.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "meters.h"
#include "uiapps.h"   /* vu-try: ua_vul_t */
#include "rfpath.h"   /* vu-drive: rfp_variant_t */
#include "eepromcal.h"
#include "rxvolts.h"
#include "dac.h"   /* tx-meter: the drive at the forward peak */

static meters_t meters;
uint16_t pmr171_meter_scale = METERS_SCALE_DEFAULT;   /* tx-meter: setting 988 (meter-fit-2; 876 before, no longer read) */
uint16_t pmr171_vu_scale[2] = { 100u, 100u };   /* vu-steps: settings 646 and 647, 2 m's and 70 cm's own meter scale, percent */
static float vul_most;      /* vu-full: forward's highest count in the key-up, once settled */
__attribute__((used)) meters_txlast_t pmr171_txlast = { .magic = METERS_TXLAST_MAGIC };   /* run.py diag */
static bool meters_ready;

static meters_t *Pmr171Meters_State(void)
{
    if (!meters_ready) {
        meters_init(&meters, pmr171_rfpath_model, METERS_ANY_VARIANT);
        meters_ready = true;
    }
    if (pmr171_txcal.ok)
        meters_set_range(&meters, pmr171_txcal.range);   /* full-power: the shown watts' curve */
    return &meters;
}

static const uint32_t adc_channel[] = {
    ADC_CHANNEL_0, ADC_CHANNEL_1, ADC_CHANNEL_2, ADC_CHANNEL_3, ADC_CHANNEL_4, ADC_CHANNEL_5,
    ADC_CHANNEL_6, ADC_CHANNEL_7, ADC_CHANNEL_8, ADC_CHANNEL_9, ADC_CHANNEL_10,
};

/* meter-reads: METERS_READ_FAILED on a failed conversion, which the meters drop (a 0 was averaged in as a count) */
static uint16_t Pmr171Meters_ReadCount(uint8_t adc, uint8_t ch)
{
    ADC_HandleTypeDef *h = adc == 1 ? &hadc1 : adc == 3 ? &hadc3 : NULL;
    if (h == NULL || ch >= sizeof adc_channel / sizeof adc_channel[0])
        return METERS_READ_FAILED;
    ADC_ChannelConfTypeDef c = {
        .Channel = adc_channel[ch],
        .Rank = ADC_REGULAR_RANK_1,
        .SamplingTime = ADC_SAMPLETIME_1CYCLE_5,
        .SingleDiff = ADC_SINGLE_ENDED,
        .OffsetNumber = ADC_OFFSET_NONE,
        .Offset = 0,
    };
    if (HAL_ADC_ConfigChannel(h, &c) != HAL_OK || HAL_ADC_Start(h) != HAL_OK
        || HAL_ADC_PollForConversion(h, 10) != HAL_OK)
        return METERS_READ_FAILED;
    const uint32_t v = HAL_ADC_GetValue(h);
    return v < METERS_READ_FAILED ? (uint16_t)v : (uint16_t)(METERS_READ_FAILED - 1u);   /* a count is never the flag */
}

uint16_t Pmr171Meters_Read(uint8_t adc, uint8_t ch)
{
    const uint16_t v = Pmr171Meters_ReadCount(adc, ch);
    return v == METERS_READ_FAILED ? 0u : v;   /* 0 on a failed conversion, as before (the keys' reads) */
}

/* cat-cal-fields: the supply the TX protection checks takes the saved calibration, never one a program set over CAT */
int32_t pmr171_user_volt;
_Static_assert(PMR171_USER_VOLT_MAX == METERS_USER_CAL_MAX, "the correction's range");
static uint16_t volt_cal_saved(void)
{
#ifdef PMR171_CAT
    return meters_user_cal(Pmr171Cat_VoltCalSaved(), pmr171_user_volt);
#else
    return meters_user_cal((uint16_t)ts.voltmeter_calibrate, pmr171_user_volt);
#endif
}

uint32_t Pmr171Meters_Supply10mv(void)
{
    return Pmr171Meters_State()->battery_10mv;
}

static rxvolts_t rx_volts;   /* watts-power */

float Pmr171Meters_RxVolts(void)
{
    return rxvolts_get(&rx_volts);
}

/* watts-screen: txprotect times an SWR over the limit only from its swr_time_fwd_mw up, in the stock's own watts */
uint16_t Pmr171Meters_TripFloorDw(uint32_t hz)
{
    const txpr_board_t *tpb = txpr_board(pmr171_rfpath_model, TXPR_ANY_VARIANT);
    if (!tpb || hz >= tpb->vu_from_hz)
        return 0u;
    uint16_t trim, other;
    Pmr171EepromCal_FwdTrimsTx(hz, &trim, &other);
    const float w = meters_x1_shown_w(Pmr171Meters_State()->b, swrm.sensor_null, trim, (float)tpb->swr_time_fwd_mw / 1000.0f);
    return w > 0.0f && w < 100.0f ? (uint16_t)(w * 10.0f + 0.999f) : 0u;
}

int Pmr171Meters_Tick(uint32_t ms)
{
    meters_t *m = Pmr171Meters_State();
    static uint32_t reads_seen;   /* pa-record: each new good battery read to the last key-up's supply */
    const uint16_t cal = volt_cal_saved();
    const bool avg = meters_tick(m, ms, Pmr171Meters_ReadCount, cal);
    if (m->bat_reads != reads_seen) {
        reads_seen = m->bat_reads;
        const uint32_t v = meters_battery_10mv(m->b, m->bat_last, cal);
        meters_txlast_supply(&pmr171_txlast, v);
        if (ts.txrx_mode == TRX_MODE_TX)
            RadioManagement_WindowDrive(v);   /* window-guard */
    }
    rxvolts_tick(&rx_volts, ms, ts.txrx_mode == TRX_MODE_RX, avg ? m->battery_10mv : 0u);
    if (!avg)
        return false;
    const uint32_t shown = meters_battery_10mv(m->b, m->bat_avg, meters_user_cal((uint16_t)ts.voltmeter_calibrate, pmr171_user_volt));
    bool changed = pwmt.voltage != shown;
    pwmt.voltage = shown;
    return changed;
}

int Pmr171Meters_LowVoltLeft(uint32_t ms, int busy, uint32_t touched_ms)
{
    static meters_lowv_t lowv;   /* never while powering_down: asked once */
    return meters_lowv_left(&lowv, ms, Pmr171Meters_Supply10mv(), ts.low_power_config,
                            ts.txrx_mode == TRX_MODE_RX && !ts.powering_down && !busy, touched_ms);
}

int Pmr171Meters_SwrLive(void)
{
    return Pmr171Meters_State()->trip_swr_live;
}

int Pmr171Meters_VuUncal(void)
{
    return meters_vu_uncal(Pmr171Meters_State()->b);
}

int Pmr171Meters_VuRowOn(void)
{
    const meters_t *m = Pmr171Meters_State();
    return m->vu && m->vu_row != NULL;
}

int Pmr171RfPath_GetVariant(rfp_variant_t *v);   /* defined in the rfpath glue */
/* vu-drive: the board's own row above 60 MHz; NULL while the board is not known */
static const meters_vu_t *vu_row(uint32_t hz)
{
    rfp_variant_t v;
    if (!Pmr171RfPath_GetVariant(&v))
    {
        return NULL;
    }
    /* vu-70-side: 70 cm's row goes by the path of the sound a key-up now has, or the one going out */
    return Pmr171TxCarrier_VuIf(hz) ? meters_vu_if(pmr171_rfpath_model, v.a, hz) : meters_vu_band(pmr171_rfpath_model, v.a, hz);
}

/* tune-wire: a tune's power from the raw counts (meters_raw_swr) */
static float raw_rest_f = -1.0f, raw_rest_r = -1.0f;    /* the last result in receive; under 0: none yet */
int Pmr171Meters_RawKnown(void)
{
    rfp_variant_t v;
    return Pmr171RfPath_GetVariant(&v) && meters_raw_known(pmr171_rfpath_model, v.a);
}
int Pmr171Meters_RawRest(float *fwd, float *rev)
{
    *fwd = raw_rest_f;
    *rev = raw_rest_r;
    return raw_rest_f >= 0.0f && raw_rest_r >= 0.0f;
}
void Pmr171Meters_RawNow(float fwd_rest, float rev_rest, meters_raw_t *r);
void Pmr171Meters_RawNow(float fwd_rest, float rev_rest, meters_raw_t *r)
{
    const meters_power_t *p = &Pmr171Meters_State()->pwr;
    rfp_variant_t v;
    *r = (meters_raw_t){ .kind = METERS_RAW_NOT_READ };
    if (Pmr171RfPath_GetVariant(&v))
        meters_raw_swr(pmr171_rfpath_model, v.a, p->fwd_count, p->rev_count, fwd_rest, rev_rest, r);
}

int Pmr171Meters_VuKnown(uint32_t hz)
{
    return meters_vu_known(vu_row(hz));
}

int Pmr171Meters_VuRested(uint32_t hz)
{
    return meters_vu_rested(Pmr171Meters_State(), vu_row(hz));
}

float Pmr171Meters_SwrGateW(void)
{
    return meters_swr_gate_w(&Pmr171Meters_State()->pwr);
}

/* tx-guards: 1 when the key-up now is a steady carrier whose drive must read forward power clearly: CW with the key down,
 * FM, TUNE, the tuner's and the sweep's carriers. Never SSB, AM or the digital modes, whose power comes and goes, FM with
 * the computer's own I and Q (it sends what the program sends, silence too), nor the carrier for an outside tuner; nor
 * V/UHF (another meter), a radio, band or supply the built-in power table doesn't cover, a band with the user's own
 * table, or a drive (the one in effect, held down or not) that gives under CARRIER_WATCH_W by that table.
 * TUNE with a digital codec on (FreeDV, RTTY, PSK: ts.dvmode) sends the codec's signal, not a carrier: FreeDV's starts
 * with 0.3 s or more of silence. In the main loop, at each read. */
#define CARRIER_WATCH_W     3.0f    /* under this by the table there is no guard: at low drive radios differ too much */
#define CARRIER_SUPPLY_MIN  1100u   /* 10 mV, the running average: under it the watts are not the table's */
static uint8_t cw_read_gap;      /* vu-modes: what this read's one question said: a gap in the keying since the last */
static int carrier_steady(void)
{
#ifdef PMR171_RX_ONLY
    return 0;
#else
    const int gap = Pmr171TxCarrier_CwGap();     /* asked every read, so one from before the key-up never counts */
    cw_read_gap = gap != 0;
    if (ts.txrx_mode != TRX_MODE_TX || ts.dvmode || Pmr171TxCarrier_JustMoved())
        return 0;
    if (ts.tune)
        return !Pmr171Tuner_OutCarrier();
    return ts.dmod_mode == DEMOD_CW ? !gap : ts.dmod_mode == DEMOD_FM && ts.tx_audio_source != TX_AUDIO_DIGIQ;
#endif
}

static int carrier_due(const meters_t *m, uint32_t tx_hz)
{
    if (m->vu || Pmr171Meters_Supply10mv() < CARRIER_SUPPLY_MIN)
        return 0;
    const float table = Pmr171EepromCal_CarrierW(tx_hz), fm = Pmr171TxCarrier_FmLowW();
    return table >= 0.0f && (fm > 0.0f ? fm : table) >= CARRIER_WATCH_W;
}

volatile uint32_t pmr171_meter_results;
int Pmr171Meters_UpdatePowerAndVSWR(void)
{
    static uint8_t broken;      /* tx-guards: a read of this result had no steady carrier */
    broken |= !carrier_steady();
    meters_t *m = Pmr171Meters_State();
    /* vu-last-mends: a result is early by its own key-up's reads alone: one cut off by the unkey, or by the next key-up, leaves nothing */
    static uint8_t early;
    static uint32_t early_ms;
    const bool was = m->keyed;
    meters_key(m, ts.txrx_mode == TRX_MODE_TX);   /* meter-reads: the first TX result holds TX reads only */
    if (m->keyed != was || early_ms != Pmr171TxProtect_DriveMs()) {
        early_ms = Pmr171TxProtect_DriveMs();
        early = 0;
    }
    uint16_t fwd = Pmr171Meters_ReadCount(m->b->in.fwd_adc, m->b->in.fwd_ch);
    uint16_t rev = Pmr171Meters_ReadCount(m->b->in.rev_adc, m->b->in.rev_ch);
    /* the shown SWR's trim for the stock's band index (x1 when never imported or in no band, the cautious side) */
    const uint32_t tx_hz = RadioManagement_GetTXDialFrequency();
    uint8_t band = Pmr171EepromCal_BandIndex(tx_hz);
    /* tx-vu-2: the coupling table ends at 60 MHz; above it no band's factor is left over from the last
     * band tuned: x1 (a key-up there is refused, 59). tx-vu-3: the band from the TX dial, as refusal 59
     * checks it, not ts.coupling_band (the LO's). stock-cpl: the chip's factor for the stock's band */
    const uint8_t coupling = Pmr171EepromCal_CouplingFactor(tx_hz);
    /* tx-vu-4: the forward trim of the band the drive comes from (shown), and between bands the other
     * neighbour's too: the SWR trip takes the larger SWR, the watt limit the larger forward watts */
    uint16_t trim, trim_other;
    Pmr171EepromCal_FwdTrimsTx(tx_hz, &trim, &trim_other);
    m->meter_scale = pmr171_meter_scale;   /* tx-meter: forward and reflected x the unit's scale */
    /* the watt limit's factor; fix-67-1 (review of #67): a model with no txprotect row (NULL, as
     * Pmr171TxProtect_Band() guards) reads as V/UHF, whose factor is not known: the limit reads NaN, as over */
    const txpr_board_t *tpb = txpr_board(pmr171_rfpath_model, TXPR_ANY_VARIANT);
    m->vu = !tpb || tx_hz >= tpb->vu_from_hz;
    m->vu_row = m->vu ? vu_row(tx_hz) : NULL;   /* vu-drive: NULL keeps the stock's path, whose limit reads as over */
    m->vu_scale = pmr171_vu_scale[tx_hz >= 300000000u];     /* vu-steps */
    /* vu-join: 2 m's forward detector reads about half as much again at first (settle_ms): no SWR to show or keep, no
     * reading for the drive rule, which would drop to its lowest level and stay there, and the watt limit takes that off it */
    early |= ts.txrx_mode == TRX_MODE_TX && m->vu_row != NULL && HAL_GetTick() - Pmr171TxProtect_DriveMs() < m->vu_row->settle_ms;
    m->vu_early = early != 0;
    /* vu-modes: CW on V/UHF is judged with the key down alone, however many dots a result takes; a failed read goes on to be counted */
    static meters_cw_t cw_reads;
    const bool cw = m->keyed && m->vu_row != NULL && ts.dmod_mode == DEMOD_CW && !ts.tune && !ts.dvmode;
    m->vu_young = cw && Pmr171TxCarrier_CwYoung();
    if (!cw)
        cw_reads = (meters_cw_t){ 0 };
    else if (fwd != METERS_READ_FAILED && rev != METERS_READ_FAILED) {
        const int take = meters_cw_read(&cw_reads, m->vu_row, fwd, cw_read_gap != 0, Pmr171TxCarrier_CwSignal() != 0);
        if (take == METERS_CW_NOTHING) {    /* early and under every limit: it adds nothing, clears nothing, and the watchdog sees it */
            Pmr171TxProtect_Carrier(0, 0, 0);
            Pmr171TxProtect_WattEarly(1);
            Pmr171TxProtect_SwrResult(1.0f, 0.0f, 0.0f, 0.0f);
        }
        if (take != METERS_CW_TAKE)
            return false;
    }
    if (!meters_feed_pwr_trip(m, fwd, rev, swrm.sensor_null, coupling, trim, trim_other))
        return false;
    Pmr171TxProtect_WattEarly(early);
    const uint8_t settling = early;
    early = 0;
    const int steady = !broken;
    broken = 0;
    pmr171_meter_results++;
    swrm.fwd_pwr = m->pwr.shown_w;   /* meter-fit: the counts curve; the SWR sweep and the tuner keep fwd_w, beside rev_w */
    swrm.rev_pwr = m->pwr.rev_w;
    swrm.fwd_dbm = m->pwr.fwd_dbm;
    swrm.rev_dbm = m->pwr.rev_dbm;
    if (ts.txrx_mode == TRX_MODE_TX) {   /* tx-meter: the key-up's peaks and the drive at the forward peak */
        const meters_drive_t d = {
            .step = (uint8_t)(ts.power_level < PMR171_POWER_STEPS ? RadioManagement_PowerStepUse((uint8_t)(PMR171_POWER_STEPS - ts.power_level)) : 0u),
            .dac1 = (uint16_t)HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1),
            .dac2 = (uint16_t)HAL_DAC_GetValue(&hdac, DAC_CHANNEL_2),
            .factor_x1000 = (uint16_t)(ts.tx_power_factor > 65.0f ? 65535u : ts.tx_power_factor * 1000.0f + 0.5f),
            .fwd_trim = trim, .meter_scale = m->meter_scale,
            .carrier_off = ts.dmod_mode == DEMOD_CW && !Pmr171TxCarrier_CwSignal(),   /* cw-meter: break-in time */
        };
        meters_txlast_reading(&pmr171_txlast, &m->pwr, &d);
        if (!d.carrier_off && m->pwr.fwd_count > vul_most && HAL_GetTick() - Pmr171TxProtect_DriveMs() >= TXPR_VU_HOT_MS)
        {
            vul_most = m->pwr.fwd_count;    /* vu-full: the most, once forward has settled */
        }
    } else {
        meters_txlast_idle(&pmr171_txlast, &m->pwr);   /* txlast-raw: the detectors' rest counts */
        raw_rest_f = m->pwr.fwd_count;                  /* tune-wire */
        raw_rest_r = m->pwr.rev_count;
    }
    /* the meter shows the trimmed SWR (the stock's rule, which only lowers it; its
     * gate flag ts+0x143 is not traced); the trip keeps the untrimmed one, the larger */
    /* with a tuner, the band trim applies only matched, in TX (tun_trim_applies) */
    float shown = Pmr171Tuner_TrimApplies(ts.txrx_mode == TRX_MODE_TX)
                ? eepromcal_swr_trimmed(m->pwr.swr, eepromcal_swr_trim(&pmr171_cal_bands, band), band) : m->pwr.swr;
    swrm.vswr = shown >= 1.0f ? shown : 1.0f;   /* clamped only for the bar and UHSDR's uses */
    /* the trips count results; NaN counts as over; the tune floor reads the stock's own watts, without the Power meter
     * scale (fix-133-8, Aram's review of 334d76c3): a scaled reading could lift a first result over it. One line: test_tune_glue cuts it out */
    Pmr171TxProtect_Carrier(steady && carrier_due(m, tx_hz), meters_fwd_none(m->b, m->pwr.fwd_count),
                            (ts.tune || m->pwr.swr_fault) && meters_rev_seen(m->b, swrm.sensor_null, m->pwr.rev_count));   /* tx-guards */
    /* a dot of CW above 60 MHz reads high: meters_vu_young_x */
    Pmr171TxProtect_SwrResult(m->trip_swr, m->trip_fwd_w, m->trip_fwd_x1_w, m->pwr.fwd_x1_w * meters_vu_young_x(m));
    /* sweep-low: forward by its counts too: a band trim near 0 hides it from trip_fwd_w. NaN stays */
    const float rev_real = meters_real_w(m->b, swrm.sensor_null, m->pwr.rev_count), fwd_real = meters_real_w(m->b, swrm.sensor_null, m->pwr.fwd_count);
    const float real = rev_real > fwd_real ? rev_real : fwd_real;
    Pmr171SwrSweep_Reading(m->pwr.fwd_w, m->pwr.rev_w, real > m->trip_fwd_w ? real : m->trip_fwd_w,
                           !meters_fwd_none(m->b, m->pwr.fwd_count));
    Pmr171Tuner_Reading(m->pwr.fwd_w, m->pwr.rev_w);
    if (!settling)      /* vu-join: the drive stays as keyed, at its lowest level, until the detector has settled */
        Pmr171TxCarrier_Reading(m->loop_fwd_w, m->loop_fit_w);   /* txc-fm-digi-2: the FM power loop; fm-10m: the stock's F, x1;
                                                                  * pwr-watts-up-2: meter-fit's watts at x1 with power in watts */
    return true;
}

/* vu-try: the last key-up on 2 m or 70 cm, kept while HF is used: what a tester photographs (About).  The watts and SWR are the settled
 * counts' (the key-up's last 8 results), not the peaks: 2 m reads high at first */
static const meters_vu_t *vul_row;     /* the key-up's meter row, NULL on HF */
static ua_vul_t vul;
static uint8_t vul_pkt;     /* vu-aprs: the key-up is a packet's, by the FM chip's tones */
static uint8_t vul_step, vul_steps, vul_to;    /* vu-steps: the key-up's power step, of how many, and the one it ended at */
static const char *vul_mode;    /* vu-19: the key-up's mode as it was keyed */
static const char *vul_mode_now(void)
{
    if (ts.tune)
    {
        return "TUNE";
    }
    switch (ts.dmod_mode)
    {
    case DEMOD_LSB:  return "LSB";
    case DEMOD_USB:  return "USB";
    case DEMOD_CW:   return "CW";
    case DEMOD_AM:   return "AM";
    case DEMOD_FM:   return "FM";
    case DEMOD_DIGI: return "DIGI";
    default:         return NULL;
    }
}
static uint32_t vul_end;    /* gps-find: the tick it ended */
static uint8_t vul_cool;    /* 1: the PA's heat after it is still to come */
static void vul_take(void)
{
    const meters_txlast_t *r = &pmr171_txlast;
    const int read = (r->info >> 8 & 0xFFu) != 0u;
    meters_power_t p = { .fwd_w = NAN, .swr = NAN };
    vul = (ua_vul_t){ .hz = r->tx_hz, .ms = r->keyed_ms, .fwd = (uint16_t)r->steady, .rev = (uint16_t)(r->steady >> 16), .supply = (uint16_t)(r->supply >> 16),
                      .supply_lo = (uint16_t)r->supply_lo, .temp_c = (int16_t)(uint16_t)(r->temp_kp >> 16), .why = (uint8_t)(r->flags >> 8), .packet = vul_pkt,
                      .step = vul_step, .steps = vul_steps, .to = vul_to, .most = NAN, .temp_was = (int16_t)(uint16_t)r->temp_kp, .temp_after = UA_VUL_NO_TEMP, .mode = vul_mode };
    if (read)
    {
        meters_power_vu(vul_row, 10.0f, (float)vul.fwd, (float)vul.rev, &p);
        meters_vu_scaled(&p, pmr171_vu_scale[r->tx_hz >= 300000000u]);
    }
    vul.w = p.fwd_w;
    vul.swr = p.swr;
    if (read && vul_most > 0.0f)
    {
        meters_power_vu(vul_row, 10.0f, vul_most, 0.0f, &p);
        meters_vu_scaled(&p, pmr171_vu_scale[r->tx_hz >= 300000000u]);
        vul.most = p.fwd_w;
    }
}
const ua_vul_t *Pmr171Meters_VuLast(void) { return vul.hz != 0u ? &vul : NULL; }

void Pmr171Meters_TxLastKey(int keyed, uint32_t ms, uint32_t hz, int temp_known, int16_t temp_c)
{
    const int was = (pmr171_txlast.flags & METERS_TXL_KEYED) != 0u;
    if (keyed && !was)
    {
        vul_row = vu_row(hz);
        vul_pkt = 0u;
        vul_most = 0.0f;
        vul_step = vul_steps = vul_to = 0u;
        vul_mode = vul_mode_now();
    }
    if (keyed && vul_row != NULL)
    {
        const uint16_t fm = Pmr171TxCarrier_VuFullDw(hz), dw = fm != 0u ? fm : Pmr171EepromCal_VuDw(hz);
        vul_to = dw != 0u ? Pmr171TxCarrier_VuStep(hz, -1, dw, &vul_steps) : 0u;
        vul_step = vul_step != 0u ? vul_step : vul_to;
    }
    if (keyed && Pmr171TxCarrier_Tones())
    {
        vul_pkt = 1u;
    }
    meters_txlast_key(&pmr171_txlast, keyed != 0, ms, hz, temp_known ? temp_c : (int16_t)METERS_TXL_TEMP_NONE);
    if (keyed)
    {
        vul_cool = 0u;
    }
    if (!keyed && was && vul_row != NULL)
    {
        vul_take();
        vul_end = ms;
        vul_cool = 1u;
    }
    if (vul_cool != 0u && ms - vul_end >= UA_VUL_AFTER_MS)
    {
        vul_cool = 0u;
        vul.temp_after = temp_known ? temp_c : (int16_t)UA_VUL_NO_TEMP;
    }
}

void Pmr171Meters_TxLastTrip(uint8_t reason, int watt, int swr, int heat)
{
    meters_txlast_trip(&pmr171_txlast, reason, watt != 0, swr != 0, heat != 0);
}

uint32_t Pmr171Meters_Keyups(void)   /* issue #153 item 4: for the TRP1 trip diag */
{
    return pmr171_txlast.keyups;
}

int Pmr171Meters_PaTempC(int16_t *deg_c)
{
    return meters_pa_temp_c(Pmr171Meters_State(), deg_c);
}

int Pmr171Meters_FanTempC(int16_t *deg_c)
{
    return meters_fan_temp_c(Pmr171Meters_State(), deg_c);
}

const char *Pmr171Meters_StartupTempRow(void)
{
    meters_t s;   /* a state of its own: the running meters and the fan rule's timing stay as they are */
    meters_init(&s, pmr171_rfpath_model, METERS_ANY_VARIANT);
    /* meter-glue-tests (review-163 4): a failed pair is read again, so one failure no longer shows "not read" and
     * starts the fan. Up to 3 retries: the 4th failure ends it "failed" (METERS_ADC1_FAIL_RUN, as the running
     * meters), so the loop stops at 4 good pairs or 4 failed, at most 7 pairs (14 reads, each polled 10 ms at most) */
    for (unsigned i = 0; i < METERS_TEMP_FIRST + METERS_ADC1_FAIL_RUN - 1u && !s.temp_tried; i++) {
        uint16_t bat = Pmr171Meters_ReadCount(s.b->in.battery_adc, s.b->in.battery_ch);   /* meter-reads: a failed */
        uint16_t ntc = Pmr171Meters_ReadCount(s.b->in.temp_adc, s.b->in.temp_ch);         /* read dropped, not 0 */
        meters_feed_adc1(&s, bat, ntc, (uint16_t)ts.voltmeter_calibrate);
    }
    return meters_temp_row(&s);
}

void Pmr171Meters_PwrRestart(void)
{
    meters_pwr_restart(Pmr171Meters_State());
}

int Pmr171Meters_PwrFailing(void)
{
    return meters_pwr_failing(Pmr171Meters_State());
}

int Pmr171Meters_PaTempFailed(void)
{
    return meters_temp_failed(Pmr171Meters_State());
}
