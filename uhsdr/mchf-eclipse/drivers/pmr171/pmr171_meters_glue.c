/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 board: the meters' ADC reads (pmr171_meters_glue.h).
 */
#include "uhsdr_board.h"
#include "adc.h"
#include "ui_driver.h"
#include "radio_management.h"
#ifdef PMR171_CAT
#include "pmr171_cat_glue.h"   /* before the headers that take in <stdbool.h> (the bool order check) */
#endif
#include "pmr171_rfpath_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txcarrier_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "meters.h"
#include "eepromcal.h"
#include "dac.h"   /* tx-meter: the drive at the forward peak */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#include "vubench.h"
#endif

static meters_t meters;
uint16_t pmr171_meter_scale = METERS_SCALE_DEFAULT;   /* tx-meter: setting 988 (meter-fit-2; 876 before, no longer read) */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
__attribute__((used)) VUB_RAM meters_txlast_t pmr171_txlast;    /* the bench image: where the probe reads it as it is */
void Pmr171Meters_TxLastStart(void) { meters_txlast_init(&pmr171_txlast); }   /* Pmr171VuBench_Start's */
#else
__attribute__((used)) meters_txlast_t pmr171_txlast = { .magic = METERS_TXLAST_MAGIC };   /* run.py diag */
#endif
static bool meters_ready;

static meters_t *Pmr171Meters_State(void)
{
    if (!meters_ready) {
        meters_init(&meters, pmr171_rfpath_model, METERS_ANY_VARIANT);
        meters_ready = true;
    }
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
static uint16_t volt_cal_saved(void)
{
#ifdef PMR171_CAT
    return Pmr171Cat_VoltCalSaved();
#else
    return (uint16_t)ts.voltmeter_calibrate;
#endif
}

uint32_t Pmr171Meters_Supply10mv(void)
{
    return Pmr171Meters_State()->battery_10mv;
}

int Pmr171Meters_Tick(uint32_t ms)
{
    meters_t *m = Pmr171Meters_State();
    static uint32_t reads_seen;   /* pa-record: each new good battery read to the last key-up's supply */
    const uint16_t cal = volt_cal_saved();
    const bool avg = meters_tick(m, ms, Pmr171Meters_ReadCount, cal);
    if (m->bat_reads != reads_seen) {
        reads_seen = m->bat_reads;
        meters_txlast_supply(&pmr171_txlast, meters_battery_10mv(m->b, m->bat_last, cal));
    }
    if (!avg)
        return false;
    const uint32_t shown = meters_battery_10mv(m->b, m->bat_avg, (uint16_t)ts.voltmeter_calibrate);
    bool changed = pwmt.voltage != shown;
    pwmt.voltage = shown;
    return changed;   /* the low-battery setting does not act yet */
}

int Pmr171Meters_SwrLive(void)
{
    return Pmr171Meters_State()->trip_swr_live;
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#include "rfp_board.h"
#include "pmr171_txswitch_glue.h"
#endif
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The bench image: the board's row, V/UHF's watts marked known (1) where the band has its counts a watt; 0: not known */
static void vub_row(meters_t *m)
{
    static meters_board_t r;
    const vub_band_t *b = vub_band(pmr171_board.model, pmr171_board.a, RadioManagement_GetTXDialFrequency());
    r = *meters_board(pmr171_rfpath_model, METERS_ANY_VARIANT);
    r.limit_x100[1] = b != NULL && b->counts_w != 0u ? 1u : 0u;
    m->b = &r;
}

/* the false SWR's mend (vu-drive, 910bada6e): both detectors by a straight line over their rest, reflected up to 66 counts
 * is none. The bench row's counts a watt; NULL outside its bands: the stock's curve, whose limit reads as over */
static const meters_vu_t *vub_line(uint32_t tx_hz)
{
    static meters_vu_t v;
    const vub_band_t *b = vub_band(pmr171_board.model, pmr171_board.a, tx_hz);
    const meters_vu_t *t = meters_vu_band(pmr171_board.model, pmr171_board.a, tx_hz);
    if (b == NULL || t == NULL || b->counts_w == 0u)
    {
        return NULL;
    }
    v = *t;
    v.fwd_counts_w = (float)b->counts_w;
    return &v;
}

/* and the watts Watt protection takes there, from the raw counts by the line measured on the stock (vub_watts). Not by a
 * factor on the stock's curve: the unit's own forward trim is in that, and on these bands it isn't known */
static void vub_limit_w(meters_t *m, uint32_t tx_hz)
{
    const vub_band_t *b = vub_band(pmr171_board.model, pmr171_board.a, tx_hz);
    const float w = vub_watts(b, m->pwr.fwd_count);
    if (m->trip_fwd_w < w)      /* the larger of the two, as on HF; not known (NaN) stays not known */
    {
        m->trip_fwd_w = w;
    }
}

/* and never under the stock's curve with the unit's trims and the user's Power meter scale, as before the line became the
 * meter's too: a scale of some 14 times or more reads over the line, and the cap must not act later than it did then */
static void vub_limit_curve(meters_t *m, uint16_t trim, uint16_t trim_other)
{
    meters_board_t b = *m->b;
    b.fwd_curve_a = 0.0f;       /* the counts curve is HF's */
    const uint16_t t[2] = { trim, trim_other };
    for (unsigned i = 0; i < 2u; i++)
    {
        meters_power_t p = { .swr = 1.0f };
        meters_power_scaled(&b, m->pwr.fwd_count, m->pwr.rev_count, swrm.sensor_null, 100u, t[i], m->meter_scale, &p);
        if (!(p.shown_w <= m->trip_fwd_w))      /* one that is not a number counts as over, as it did */
        {
            m->trip_fwd_w = p.shown_w;
        }
    }
}
#endif

int Pmr171Meters_VuUncal(void)
{
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    vub_row(Pmr171Meters_State());
#endif
    return meters_vu_uncal(Pmr171Meters_State()->b);
}

float Pmr171Meters_SwrGateW(void)
{
    return meters_swr_gate_w(&Pmr171Meters_State()->pwr);
}

int Pmr171Meters_UpdatePowerAndVSWR(void)
{
    meters_t *m = Pmr171Meters_State();
    meters_key(m, ts.txrx_mode == TRX_MODE_TX);   /* meter-reads: the first TX result holds TX reads only */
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    vub_row(m);
    m->vu_row = m->vu ? vub_line(tx_hz) : NULL;
#endif
    if (!meters_feed_pwr_trip(m, fwd, rev, swrm.sensor_null, coupling, trim, trim_other))
        return false;
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    vub_limit_w(m, tx_hz);
    if (m->vu_row != NULL)
    {
        vub_limit_curve(m, trim, trim_other);
    }
#endif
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
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        const uint32_t pf = ts.tx_power_factor > 0 && ts.tx_power_factor < 1000.0f ? (uint32_t)(ts.tx_power_factor * 1e6f + 0.5f) : 0u;
        if (pf > pmr171_txlast.vub_factor)
        {
            pmr171_txlast.vub_factor = pf;       /* the highest the sound's I/Q was scaled by in this key-up */
        }
#endif
    } else
        meters_txlast_idle(&pmr171_txlast, &m->pwr);   /* txlast-raw: the detectors' rest counts */
    /* the meter shows the trimmed SWR (the stock's rule, which only lowers it; its
     * gate flag ts+0x143 is not traced); the trip keeps the untrimmed one, the larger */
    /* with a tuner, the band trim applies only matched, in TX (tun_trim_applies) */
    float shown = Pmr171Tuner_TrimApplies(ts.txrx_mode == TRX_MODE_TX)
                ? eepromcal_swr_trimmed(m->pwr.swr, eepromcal_swr_trim(&pmr171_cal_bands, band), band) : m->pwr.swr;
    swrm.vswr = shown >= 1.0f ? shown : 1.0f;   /* clamped only for the bar and UHSDR's uses */
    /* the trips count results; NaN counts as over; the tune floor reads the stock's own watts, without the Power meter
     * scale (fix-133-8, Aram's review of 334d76c3): a scaled reading could lift a first result over it. One line: test_tune_glue cuts it out */
    Pmr171TxProtect_SwrResult(m->trip_swr, m->trip_fwd_w, m->trip_fwd_x1_w, m->pwr.fwd_x1_w);
    Pmr171SwrSweep_Reading(m->pwr.fwd_w, m->pwr.rev_w);
    Pmr171Tuner_Reading(m->pwr.fwd_w, m->pwr.rev_w);
    Pmr171TxCarrier_Reading(m->loop_fwd_w, m->loop_fit_w);   /* txc-fm-digi-2: the FM power loop; fm-10m: the stock's F, x1;
                                                              * pwr-watts-up-2: meter-fit's watts at x1 with power in watts */
    return true;
}

void Pmr171Meters_TxLastKey(int keyed, uint32_t ms, uint32_t hz, int temp_known, int16_t temp_c)
{
    meters_txlast_key(&pmr171_txlast, keyed != 0, ms, hz, temp_known ? temp_c : (int16_t)METERS_TXL_TEMP_NONE);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (keyed)
    {
        pmr171_txlast.vub_used = Pmr171VuBench_UsedWord();   /* after the key-up's wipe, and kept past the unkey */
        pmr171_txlast.vub_if = Pmr171VuBench_UsedIf();
    }
#endif
}

void Pmr171Meters_TxLastTrip(uint8_t reason, int watt, int swr, int heat)
{
    meters_txlast_trip(&pmr171_txlast, reason, watt != 0, swr != 0, heat != 0);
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
