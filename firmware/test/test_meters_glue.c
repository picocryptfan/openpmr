/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's meters glue and the TX protection glue's scan hold
 * (pmr171_meters_glue.c and pmr171_txprotect_glue.c, both included whole, over the
 * real meters.c and txprotect.c), for review-163's points 3 and 4: the meters_key
 * call, Pmr171Meters_PwrRestart, the scan hold lifted while reads fail, and the
 * start-up temperature row with a failed read retried.
 */
#include <stdio.h>
#include <string.h>
#define PMR171_CAT 1   /* the meters glue alone: Pmr171Cat_VoltCalSaved */
#include MTRG_SRC
txsw_cal_t pmr171_txcal;          /* full-power: the power range the shown watts' curve goes by */
#undef PMR171_CAT
#include TXPRG_SRC

struct stub_ts ts;
struct stub_pwmt pwmt;
struct stub_swrm swrm;
ADC_HandleTypeDef hadc1 = { 1, 0 }, hadc3 = { 3, 0 };
DAC_HandleTypeDef hdac;
stub_expanders_t pmr171_expanders;
eepromcal_bands_t pmr171_cal_bands;
uint8_t pmr171_rfpath_model = METERS_PMR171;
static rfp_variant_t board = { .a = 2 };
static int board_known = 1;
int Pmr171RfPath_GetVariant(rfp_variant_t *v) { *v = board; return board_known; }

static int fails;
#define CHECK(x, ...) do { if (!(x)) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* The ADCs: one count per (ADC, input); a read fails while its counter says so */
static uint16_t cnt[2][11];
static unsigned fail_ntc;          /* the next NTC reads to fail */
static bool fail_ntc_all, fail_pwr;
static unsigned ntc_reads;
static unsigned ix(const ADC_HandleTypeDef *h) { return h == &hadc1 ? 0u : 1u; }
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) { h->channel = c->Channel; return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout_ms)
{
    (void)timeout_ms;
    const meters_board_t *b = meters_board(METERS_PMR171, METERS_ANY_VARIANT);
    if (h == &hadc1 && h->channel == b->in.temp_ch) {
        ntc_reads++;
        if (fail_ntc_all) return HAL_ERROR;
        if (fail_ntc) { fail_ntc--; return HAL_ERROR; }
    }
    if (h == &hadc3 && fail_pwr) return HAL_ERROR;
    return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) { return cnt[ix(h)][h->channel]; }
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return 0; }
static uint32_t now_ms;
uint32_t HAL_GetTick(void) { return now_ms; }

/* The rest of the radio, as far as these two glue files reach */
static unsigned unkeys, pa_offs;
static int sweep_scan, tuner_held;
static uint32_t dial_hz = 14200000u;
uint32_t RadioManagement_GetTXDialFrequency(void) { return dial_hz; }
bool RadioManagement_Tune(bool on) { return on; }
static uint8_t set_level;          /* the last level the glue asked for while keyed */
bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
void RadioManagement_SwitchTxRx(uint8_t mode, bool tune) { (void)tune; ts.txrx_mode = mode; unkeys++; }
bool RadioManagement_SetPowerLevel(uint8_t band, uint8_t level) { (void)band; ts.power_level = level; if (ts.txrx_mode == TRX_MODE_TX) set_level = level; return true; }
uint8_t RadioManagement_GetBand(uint32_t hz) { (void)hz; return 0; }
uint8_t RadioManagement_PowerLevelMin(void) { return 0; }
uint8_t Pmr171Tuner_PowerFloor(void) { return 0; }   /* tuner-floor: none here */
uint8_t RadioManagement_PowerStepUse(uint8_t set) { return set; }
static uint8_t step_set;
uint8_t RadioManagement_PowerStepSet(void) { return step_set; }   /* 0: no power step set: txprotect's lowest_step off */
void Pmr171TxRefuse_Trip(uint8_t txpr_reason) { (void)txpr_reason; }   /* master's trip-push: the links, not tested here */
void Board_SetPaBiasValue(uint32_t v) { (void)v; pa_offs++; }
void Board_EnableTXSignalPath(bool on) { (void)on; }
static bool ptt_key, cat_key;   /* tx-timer-long: a key that is not a send's */
bool Board_PttDahLinePressed(void) { return ptt_key; }
bool CatDriver_CatPttActive(void) { return cat_key; }
bool CwGen_SenderBusy(void) { return false; }
void CwGen_AbortSending(void) {}
void CwGen_DropKept(void) {}
bool expander_set_bit(stub_expanders_t *e, uint8_t chip, uint8_t bit, uint8_t on) { (void)e; (void)chip; (void)bit; (void)on; return true; }
void Pmr171TxSwitch_PinsLow(void) {}
void Pmr171TxRefuse_Note(uint8_t reason) { (void)reason; }
int Pmr171SwrSweep_Scan(void) { return sweep_scan; }
int Pmr171SwrSweep_Raised(void) { return sweep_scan > 1; }   /* 2: keyed over the lowest step */
static float sweep_rd[2], tuner_rd[2];      /* swr-rest: the last watts each was given */
static float sweep_most;
static bool sweep_seen;
void Pmr171SwrSweep_Reading(float fwd_w, float rev_w, float most_w, _Bool seen) { sweep_rd[0] = fwd_w; sweep_rd[1] = rev_w; sweep_most = most_w; sweep_seen = seen; }
int Pmr171Tuner_SwrHeld(void) { return tuner_held; }
static int out_carrier;
int Pmr171Tuner_OutCarrier(void) { return out_carrier; }
void Pmr171Tuner_Reading(float fwd_w, float rev_w) { tuner_rd[0] = fwd_w; tuner_rd[1] = rev_w; }
int Pmr171Tuner_TrimApplies(int keyed) { (void)keyed; return 0; }
static unsigned drive_n;            /* the drive rule's results, and the most watts one gave it */
static float drive_most;
void Pmr171TxCarrier_Reading(float fwd_w, float fit_w) { (void)fit_w; drive_n++; if (!(fwd_w <= drive_most)) drive_most = fwd_w; }
static uint16_t trim_v = 100;       /* the band's forward trim, per cent */
static int cw_gap;                  /* tx-guards: CW's carrier off since the last read */
static float table_w = -1.0f, fm_low_w;   /* the built-in table's watts at the drive now, and 10 m FM's least */
static int just_moved;
int Pmr171TxCarrier_JustMoved(void) { return just_moved; }
int Pmr171TxCarrier_CwGap(void) { const int g = cw_gap; cw_gap = 0; return g; }
float Pmr171TxCarrier_FmLowW(void) { return fm_low_w; }
static int left;   /* vu-join: V/UHF carrier off never heard */
static int vu_low;
int Pmr171TxCarrier_VuLow(void) { return vu_low; }
static int vu_if;    /* vu-70-side: 70 cm by the IF path */
int Pmr171TxCarrier_VuIf(uint32_t hz) { (void)hz; return vu_if; }
int Pmr171TxCarrier_LeftTick(uint32_t now) { (void)now; return left; }
float Pmr171EepromCal_CarrierW(uint32_t hz) { (void)hz; return table_w; }
static uint8_t dw_step;         /* the step 4 W is on this band, 0 none known */
static uint16_t dw_asked;
uint8_t Pmr171EepromCal_DwStep(uint32_t hz, uint16_t dw) { (void)hz; dw_asked = dw; return dw_step; }
static uint32_t win_reads, win_v;      /* window-guard: each keyed supply read, never one in receive */
void RadioManagement_WindowDrive(uint32_t v10mv) { win_reads++; win_v = v10mv; }
int Pmr171TxCarrier_CwSignal(void) { return 1; }   /* cw-meter: the carrier on, so no break-in time */
static int by_chip;
int Pmr171TxCarrier_FmByChip(uint32_t hz) { (void)hz; return by_chip; }   /* join-6: FM the BK4819 makes */
int Pmr171TxCarrier_TuneKeyingUp(void) { return 0; }   /* band-drive-3: no tune key-up running */
uint8_t Pmr171EepromCal_BandIndex(uint32_t freq_hz) { (void)freq_hz; return 0xff; }
void Pmr171EepromCal_FwdTrimsTx(uint32_t freq_hz, uint16_t *drive, uint16_t *other) { (void)freq_hz; *drive = *other = trim_v; }
static int in_watts;
int Pmr171EepromCal_PwrWOn(uint32_t hz) { (void)hz; return in_watts; } /* 0: power in steps */
int Pmr171EepromCal_PwrWBad(uint32_t hz) { (void)hz; return 0; }       /* no hidden 0.1-0.9 W */
int Pmr171EepromCal_PwrTableBad(uint32_t hz) { (void)hz; return 0; }   /* no power table refused */
/* fix-406: the default at 14.2 MHz, where the other tests sit; another factor at each other frequency */
uint8_t Pmr171EepromCal_CouplingFactor(uint32_t tx_hz)
{
    return tx_hz == 14200000u ? SWR_COUPLING_DEFAULT : tx_hz == 7100000u ? 85u : tx_hz == 24940000u ? 115u : 150u;
}
uint16_t eepromcal_swr_trim(const eepromcal_bands_t *b, uint8_t band_index) { (void)b; (void)band_index; return 0; }
float eepromcal_swr_trimmed(float swr, uint16_t trim, uint8_t band_index) { (void)trim; (void)band_index; return swr; }

static const meters_board_t *bd(void) { return meters_board(METERS_PMR171, METERS_ANY_VARIANT); }
static void set_pwr(uint16_t f, uint16_t r) { cnt[1][bd()->in.fwd_ch] = f; cnt[1][bd()->in.rev_ch] = r; }
/* The forward watts the meters give for 5 reads of each (fwd, rev) listed, fed as the glue feeds them */
static float ref_fwd(const uint16_t (*fr)[2], unsigned n)
{
    meters_t r;
    meters_init(&r, METERS_PMR171, METERS_ANY_VARIANT);
    r.meter_scale = pmr171_meter_scale;
    for (unsigned i = 0; i < n; i++)
        (void)meters_feed_pwr_trip(&r, fr[i][0], fr[i][1], swrm.sensor_null, SWR_COUPLING_DEFAULT, 100, 100);
    return r.pwr.shown_w;   /* meter-sync: master's glue (meter-fit) puts the shown watts in swrm.fwd_pwr */
}
/* n updates; the index (1-based) of the first that gave a result, 0 none */
static unsigned updates(unsigned n)
{
    unsigned first = 0;
    for (unsigned i = 1; i <= n; i++)
        if (Pmr171Meters_UpdatePowerAndVSWR() && !first)
            first = i;
    return first;
}

/* NTC and battery counts in range: about 30 degC and 13 V */
static void good_adc1(void)
{
    int16_t c;
    for (uint16_t k = 1; k < 4095u; k++)
        if (meters_temp_c(bd(), k, &c) && c >= 28 && c <= 32) { cnt[0][bd()->in.temp_ch] = k; break; }
    for (uint16_t k = 1; k < 4095u; k++)
        if (meters_battery_10mv(bd(), k, 100) >= 1300u) { cnt[0][bd()->in.battery_ch] = k; break; }
}

/* point 4: the start-up row (Pmr171Meters_StartupTempRow) */
static void t_startup_row(void)
{
    static const struct { unsigned fail; bool all; const char *want; unsigned reads; } c[] = {
        { 0, false, "ok", 4 },          /* 4 good pairs, as before */
        { 1, false, "ok", 5 },          /* one failed: read again (on #163, "not read" and the fan on) */
        { 3, false, "ok", 7 },          /* 3 failed: the last retry */
        { 4, false, "failed", 4 },      /* a 4th failure: failed (METERS_ADC1_FAIL_RUN), not ok: the fan runs */
        { 0, true, "failed", 4 },       /* a sensor that keeps failing: not ok, the fan runs */
    };
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        fail_ntc = c[k].fail; fail_ntc_all = c[k].all; ntc_reads = 0;
        const char *row = Pmr171Meters_StartupTempRow();
        CHECK(strcmp(row, c[k].want) == 0, "start-up row, %u failed%s: %s, want %s", c[k].fail, c[k].all ? " (all)" : "", row, c[k].want);
        CHECK(ntc_reads == c[k].reads, "start-up row, %u failed: %u NTC reads, want %u", c[k].fail, ntc_reads, c[k].reads);
    }
    fail_ntc = 0; fail_ntc_all = false;
}

/* point 3: the meters_key call; the first TX result holds TX reads only */
static void t_key(void)
{
    static const uint16_t tx5[5][2] = { { 2000, 200 }, { 2000, 200 }, { 2000, 200 }, { 2000, 200 }, { 2000, 200 } };
    static const uint16_t mix[5][2] = { { 300, 30 }, { 300, 30 }, { 300, 30 }, { 2000, 200 }, { 2000, 200 } };
    CHECK(ref_fwd(tx5, 5) != ref_fwd(mix, 5), "the reads differ in watts");
    ts.txrx_mode = TRX_MODE_RX;
    set_pwr(300, 30);
    (void)updates(5 + 3);           /* a result, then 3 receive reads in the window */
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(2000, 200);
    const unsigned first = updates(5);
    CHECK(first == 5, "first TX result at TX read %u, want 5 (receive reads kept)", first);
    CHECK(swrm.fwd_pwr == ref_fwd(tx5, 5), "first TX result %.3f W, want %.3f W (TX reads only)", swrm.fwd_pwr, ref_fwd(tx5, 5));
}

/* 6a of review-tx-mends: a WSPR beacon far over its power ends by new results (pmr171_wspr_glue.c, measure): each one counts, a failed read doesn't */
static void t_results(void)
{
    ts.txrx_mode = TRX_MODE_TX;
    for (unsigned k = 0; k < 2u; k++) {
        fail_pwr = k != 0u;
        const uint32_t was = pmr171_meter_results;
        unsigned got = 0;
        for (unsigned i = 0; i < 50u; i++) got += Pmr171Meters_UpdatePowerAndVSWR() != 0;
        CHECK(got == (k ? 0u : 10u) && pmr171_meter_results - was == got, "50 reads%s: %u results, %u counted", k ? " that fail" : "", got, (unsigned)(pmr171_meter_results - was));
    }
    fail_pwr = false;
    Pmr171Meters_PwrRestart();
    ts.txrx_mode = TRX_MODE_RX;
}

/* point 3: Pmr171Meters_PwrRestart; a sweep point's result holds its own reads only */
static void t_restart(void)
{
    static const uint16_t pt[5][2] = { { 1000, 500 }, { 1000, 500 }, { 1000, 500 }, { 1000, 500 }, { 1000, 500 } };
    set_pwr(2000, 200);
    (void)updates(3);               /* the point before: 3 reads in the window */
    Pmr171Meters_PwrRestart();
    set_pwr(1000, 500);
    const unsigned first = updates(5);
    CHECK(first == 5, "after the restart, the result at read %u, want 5", first);
    CHECK(swrm.fwd_pwr == ref_fwd(pt, 5), "after the restart %.3f W, want %.3f W (this point's reads only)", swrm.fwd_pwr, ref_fwd(pt, 5));
    ts.txrx_mode = TRX_MODE_RX;
}

/* point 3: the scan hold (.swr_scan in Pmr171TxProtect_Tick) lifted while the reads fail: keyed in a sweep or a tune,
 * failing forward and reflected reads trip NO SWR READING; ticks to the unkey, 1000 for none */
static void tick(void)
{
    now_ms += 10u;
    ts.sysclock++;
    (void)Pmr171Meters_Tick(now_ms);
    (void)Pmr171Meters_UpdatePowerAndVSWR();
}
static unsigned scan_run(int sweep, int tune)
{
    sweep_scan = tuner_held = 0;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; fail_pwr = false;
    set_pwr(300, 30);
    for (unsigned i = 0; i < 50u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }   /* clear any text shown */
    sweep_scan = sweep; tuner_held = tune;
    const int r = Pmr171TxProtect_KeyUp();
    CHECK(r == TXPR_OK, "key-up refused: %s", txpr_text((txpr_reason_t)r));
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = true;
    Pmr171TxProtect_DriveOn();
    const unsigned u0 = unkeys;
    for (unsigned i = 0; i < 100u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    CHECK(unkeys == u0, "sweep %d tune %d: 1 s of good reads keyed: unkeyed", sweep, tune);
    fail_pwr = true;
    unsigned n = 0;
    while (unkeys == u0 && n < 1000u) { tick(); (void)Pmr171TxProtect_Tick(now_ms); n++; }
    tick();
    const char *t = Pmr171TxProtect_Tick(now_ms);
    if (n < 1000u)
        CHECK(t && strcmp(t, txpr_text(TXPR_NO_SWR)) == 0, "sweep %d tune %d: unkeyed with \"%s\", want NO SWR", sweep, tune, t ? t : "");
    fail_pwr = false;
    return n;
}
static void t_scan_lift(void)
{
    good_adc1();
    ts.vswr_protection_threshold = 3;
    for (unsigned i = 0; i < 300u; i++) tick();   /* 10 ms ticks, a read each 80 ms: 32 battery and NTC reads, both known */
    CHECK(scan_run(2, 0) < 1000u, "the sweep over the lowest step, the power reads failing: unkeyed");
    int16_t c = 0;
    CHECK(Pmr171Meters_PaTempC(&c) && pwmt.voltage >= 1300u, "temperature %d and battery %u known", c, (unsigned)pwmt.voltage);
    const unsigned most = TXPR_SWR_STALL_MS / 10u + METERS_PWR_FAIL_RUN + 1u;
    static const int st[][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
    for (unsigned k = 0; k < 3u; k++) {
        const unsigned n = scan_run(st[k][0], st[k][1]);
        CHECK(n <= most, "sweep %d tune %d: failing reads unkeyed after %u ticks, want %u at most",
              st[k][0], st[k][1], n, most);
    }
}

/* tune-outside-2: SWR 9 for 2 s, the trip set at 3: how many unkeys, by whether the TX is a TUNE carrier and whether the
 * tuner says it is the outside tuner's */
static unsigned swr9_run(int tune, int carrier)
{
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false; out_carrier = 0;
    sweep_scan = tuner_held = 0;   /* t_scan_lift's */
    set_pwr(300, 30);
    for (unsigned i = 0; i < 100u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    CHECK(Pmr171TxProtect_KeyUp() == TXPR_OK, "tune %d carrier %d: key-up refused", tune, carrier);
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = !tune; ts.tune = tune != 0; out_carrier = carrier;
    Pmr171TxProtect_DriveOn();
    const unsigned u0 = unkeys;
    float s = 0.0f;
    for (uint16_t rev = 100; rev < 300u && !(s >= 8.5f && s <= 9.5f); rev++) {   /* the reflected count that reads about 9 */
        set_pwr(300, rev);
        for (unsigned i = 0; i < 1u; i++) tick();
        s = Pmr171Meters_State()->trip_swr;
    }
    CHECK(s >= 8.5f && s <= 9.5f, "SWR about 9 read: %.1f", (double)s);
    for (unsigned i = 0; i < 200u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    const unsigned n = unkeys - u0;
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false; out_carrier = 0;
    return n;
}
static void t_out_trip(void)
{
    ts.vswr_protection_threshold = 3;
    CHECK(swr9_run(0, 0) != 0u, "a normal TX: SWR 9 trips");
    CHECK(swr9_run(1, 1) == 0u, "the outside tuner's carrier: SWR 9 for 2 s doesn't trip");
    CHECK(swr9_run(0, 0) != 0u, "a normal TX after it: SWR 9 trips");
    CHECK(swr9_run(1, 0) != 0u, "another TUNE carrier: SWR 9 trips");
    CHECK(swr9_run(0, 1) != 0u, "another TX up while the tuner still says its carrier: SWR 9 trips");
}

/* fix-406: reflected takes the coupling factor of the TX dial, forward none of it */
static void t_coupling(void)
{
    static const struct { uint32_t hz; uint8_t f; } c[] = { { 14200000u, SWR_COUPLING_DEFAULT }, { 7100000u, 85u }, { 24940000u, 115u } };
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(2000, 1000);
    for (unsigned k = 0; k < sizeof c / sizeof c[0]; k++) {
        meters_t r;
        meters_init(&r, METERS_PMR171, METERS_ANY_VARIANT);
        r.meter_scale = pmr171_meter_scale;
        for (unsigned i = 0; i < 5u; i++)
            (void)meters_feed_pwr_trip(&r, 2000, 1000, swrm.sensor_null, c[k].f, 100, 100);
        dial_hz = c[k].hz;
        Pmr171Meters_PwrRestart();
        CHECK(updates(5) == 5, "%u Hz: no result", (unsigned)dial_hz);
        CHECK(swrm.rev_pwr == r.pwr.rev_w && swrm.fwd_pwr == r.pwr.shown_w, "%u Hz: %.4f W reflected, want %.4f W (factor %u)",
              (unsigned)dial_hz, swrm.rev_pwr, r.pwr.rev_w, c[k].f);
    }
    dial_hz = 14200000u;
    Pmr171Meters_PwrRestart();
    ts.txrx_mode = TRX_MODE_RX;
}

/* cat-cal-fields: a voltmeter calibration set over CAT (0x63) moves the voltage shown, never the supply the TX
 * protection checks: 5.40 V is refused and 13.8 V allowed whatever the program set */
static uint16_t volt_saved = 100;
uint16_t Pmr171Cat_VoltCalSaved(void) { return volt_saved; }
static int supply_run(uint16_t volts_10mv, uint32_t live, uint32_t *shown)
{
    good_adc1();
    for (uint16_t k = 1; k < 4095u; k++)
        if (meters_battery_10mv(bd(), k, 100) >= volts_10mv) { cnt[0][bd()->in.battery_ch] = k; break; }
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    ts.voltmeter_calibrate = (uint16_t)live;
    pmr171_txlast.rx_sum = pmr171_txlast.rx_n = 0;
    for (unsigned i = 0; i < 700u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    *shown = pwmt.voltage;
    return Pmr171TxProtect_KeyUpAnswer();
}
/* window-guard: each supply read while keyed goes on to RadioManagement_WindowDrive as it was read, one every 80 ms; none in
 * receive. From there to the drive: test_pwrfloor_glue.c, over the radio's own RadioManagement_WindowDrive */
static void t_window_reads(void)
{
    static const uint16_t volts[] = { 1200u, 1320u, 1360u, 1380u };
    uint32_t shown;
    for (unsigned k = 0; k < sizeof volts / sizeof volts[0]; k++) {
        win_reads = win_v = 0;
        (void)supply_run(volts[k], 100u, &shown);
        CHECK(win_reads == 0u, "%u supply reads for the window guard in receive", (unsigned)win_reads);
        const uint32_t t0 = now_ms;
        ts.txrx_mode = TRX_MODE_TX;
        while (now_ms - t0 < 1600u) tick();
        CHECK(win_reads >= 18u && win_reads <= 21u, "%u supply reads for the window guard in 1.6 s of TX", (unsigned)win_reads);
        CHECK(win_v >= volts[k] && win_v < volts[k] + 6u, "%u.%02u V read as %u", volts[k] / 100u, volts[k] % 100u, (unsigned)win_v);
        ts.txrx_mode = TRX_MODE_RX;
        tick();
    }
}
static void t_volt_cal(void)
{
    static const uint32_t live[] = { 100u, 0u, 200u };
    ts.vswr_protection_threshold = 3;
    for (unsigned k = 0; k < 3u; k++) {
        uint32_t v = 0;
        CHECK(supply_run(540, live[k], &v) == TXPR_LOW_VOLTAGE, "5.40 V, calibration %u over CAT: allowed", (unsigned)live[k]);
        CHECK(Pmr171Meters_Supply10mv() / 10u == 54u, "supply %u", (unsigned)Pmr171Meters_Supply10mv());
        CHECK(k == 0 ? v / 10u == 54u : k == 1 ? v / 10u == 48u : v / 10u == 59u, "calibration %u: %u shown", (unsigned)live[k], (unsigned)v);
        CHECK(supply_run(1380, live[k], &v) == TXPR_OK, "13.8 V, calibration %u over CAT: refused", (unsigned)live[k]);
        /* the last key-up's supply (run.py diag) too: the receive reads' mean is by the saved calibration */
        const uint32_t n = pmr171_txlast.rx_n, mean = n ? pmr171_txlast.rx_sum / n : 0u;
        CHECK(n > 0u && mean / 10u == 138u, "calibration %u over CAT: the last key-up's supply %u from %u reads", (unsigned)live[k], (unsigned)mean, (unsigned)n);
    }
    volt_saved = 0;   /* the saved one still counts: 5.8 V at the saved 0 reads 5.2 V */
    uint32_t v = 0;
    CHECK(supply_run(580, 200u, &v) == TXPR_LOW_VOLTAGE, "5.8 V at a saved calibration of 0: allowed");
    volt_saved = 100;
    CHECK(supply_run(1380, 100, &v) == TXPR_OK, "13.8 V: refused");
    /* the user's own correction, at both ends and far past them: shown and protected by alike, and each supply cut-off still
     * comes within 4 % of its voltage, no sooner */
    const txpr_board_t *b = txpr_board(TXPR_PMR171, TXPR_ANY_VARIANT);
    static const int32_t user[] = { -METERS_USER_CAL_MAX, METERS_USER_CAL_MAX, -5000, 5000 };
    for (unsigned k = 0; k < 4u; k++) {
        pmr171_user_volt = user[k];
        CHECK(supply_run(1380, 100, &v) == TXPR_OK, "13.8 V, correction %d: refused", (int)user[k]);
        CHECK(user[k] > 0 ? v > 1415u && v < 1430u : v > 1330u && v < 1345u, "13.8 V, correction %d: %u shown", (int)user[k], (unsigned)v);
        CHECK(Pmr171Meters_Supply10mv() + 2u >= v && Pmr171Meters_Supply10mv() <= v + 2u, "correction %d: %u shown, %u protected by", (int)user[k], (unsigned)v, (unsigned)Pmr171Meters_Supply10mv());
        CHECK(supply_run((uint16_t)(b->bat_low_on_10mv * 96u / 100u), 100, &v) == TXPR_LOW_VOLTAGE, "4 %% under the low limit, correction %d: allowed", (int)user[k]);
        CHECK(supply_run(1380, 100, &v) == TXPR_OK, "13.8 V again, correction %d: refused", (int)user[k]);
        CHECK(supply_run((uint16_t)(b->bat_low_on_10mv * 104u / 100u), 100, &v) == TXPR_OK, "4 %% over the low limit, correction %d: refused", (int)user[k]);
        CHECK(supply_run((uint16_t)(b->bat_high_on_10mv[0] * 104u / 100u), 100, &v) == TXPR_HIGH_VOLTAGE, "4 %% over the high limit, correction %d: allowed", (int)user[k]);
        CHECK(supply_run(1380, 100, &v) == TXPR_OK, "13.8 V after it, correction %d: refused", (int)user[k]);
        CHECK(supply_run((uint16_t)(b->bat_high_on_10mv[0] * 96u / 100u), 100, &v) == TXPR_OK, "4 %% under the high limit, correction %d: refused", (int)user[k]);
    }
    pmr171_user_volt = 0;
}

/* watts-power: the volts a key-up's drive is worked out with: read in receive only, the highest of the last 10 s of it */
static uint16_t bat_count(uint32_t v10)
{
    uint16_t k = 1;
    while (k < 4095u && meters_battery_10mv(bd(), k, 100) < v10) k++;
    return k;
}
static float volts_run(int tx, uint32_t v10, unsigned s)
{
    ts.txrx_mode = tx ? TRX_MODE_TX : TRX_MODE_RX;
    cnt[0][bd()->in.battery_ch] = bat_count(v10);
    for (unsigned i = 0; i < s * 100u; i++) { now_ms += 10u; (void)Pmr171Meters_Tick(now_ms); }
    ts.txrx_mode = TRX_MODE_RX;
    return Pmr171Meters_RxVolts();
}
#define VNEAR(a, b) ((a) > (b) - 0.05f && (a) < (b) + 0.05f)
static void t_rx_volts(void)
{
    ts.voltmeter_calibrate = 100;
    volt_saved = 100;
    float v = volts_run(0, 1320, 20);
    CHECK(VNEAR(v, 13.2f), "20 s of receive at 13.2 V: %.2f", (double)v);
    v = volts_run(1, 1150, 60);
    CHECK(VNEAR(v, 13.2f), "a minute keyed at 11.5 V: %.2f", (double)v);
    v = volts_run(0, 1190, 6);
    CHECK(VNEAR(v, 13.2f), "6 s after it, still low: %.2f", (double)v);
    v = volts_run(0, 1240, 20);
    CHECK(VNEAR(v, 12.4f), "20 s later: %.2f", (double)v);
    v = volts_run(0, 850, 20);
    CHECK(v == 0.0f, "under 9 V: %.2f", (double)v);
    good_adc1();
}

/* tx-guards: a carrier that must read forward power and reads none. One key-up: the counts, for ms at most; every gap_ms
 * a gap in CW's carrier, every good_ms one full result with power in it. Returns the ms to the unkey, 0 none */
typedef struct { int mode, tune, out; float w, fm; uint16_t f, r; unsigned ms, gap_ms, good_ms, gap_at; int src, dv; } np_t;
static const char *np_text;
static unsigned np_run(np_t c)
{
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false;
    sweep_scan = tuner_held = out_carrier = cw_gap = 0;
    set_pwr(62, 61);                     /* both detectors at rest */
    for (unsigned i = 0; i < 100u; i++) { tick(); (void)Pmr171TxProtect_Tick(now_ms); }
    ts.dmod_mode = c.mode; table_w = c.w; fm_low_w = c.fm;
    ts.tx_audio_source = (uint8_t)c.src; ts.dvmode = c.dv != 0;
    CHECK(Pmr171TxProtect_KeyUp() == TXPR_OK, "no power: key-up refused");
    ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = !c.tune; ts.tune = c.tune != 0; out_carrier = c.out;
    Pmr171TxProtect_DriveOn();
    const unsigned u0 = unkeys;
    unsigned at = 0;
    for (unsigned t = 10u; t <= c.ms && at == 0u; t += 10u) {
        const int good = c.good_ms && t % c.good_ms < 100u;    /* 100 ms holds one whole result of 50 */
        set_pwr(good ? 300u : c.f, good ? 30u : c.r);
        if (c.gap_ms && t % c.gap_ms == c.gap_at) cw_gap = 1;
        tick(); (void)Pmr171TxProtect_Tick(now_ms);
        if (unkeys != u0) at = t;
    }
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = false; out_carrier = 0;
    tick();
    const char *t = Pmr171TxProtect_Tick(now_ms);
    np_text = t ? t : "";
    table_w = -1.0f; fm_low_w = 0.0f; ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_MIC; ts.dvmode = false;
    return at;
}
static unsigned np_ours(np_t c)     /* the ms to this trip, 0 when none or another one's */
{
    const unsigned at = np_run(c);
    return !strcmp(np_text, txpr_text(TXPR_NO_POWER)) ? at : 0u;
}
/* 164 recorded key-ups with power out, two radios: the counts, and the built-in table's watts at each one's drive as CW,
 * TUNE and FM (test/data/carrier-164.txt). None is stopped in any of the three; the same watts with a detector at rest are */
static void t_recorded(void)
{
    static const struct { int mode, tune; } k[3] = { { DEMOD_CW, 0 }, { DEMOD_CW, 1 }, { DEMOD_FM, 0 } };
    FILE *f = fopen("test/data/carrier-164.txt", "r");
    CHECK(f != NULL, "test/data/carrier-164.txt: not found (run from firmware/)");
    if (!f)
        return;
    char line[160];
    unsigned n = 0, stops = 0, watched = 0, missed = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned fw, rv;
        float w[3];
        if (line[0] == '#' || sscanf(line, "%u %u %f %f %f", &fw, &rv, &w[0], &w[1], &w[2]) != 5)
            continue;
        n++;
        for (unsigned i = 0; i < 3u; i++) {
            const np_t c = { .mode = k[i].mode, .tune = k[i].tune, .w = w[i], .f = (uint16_t)fw, .r = (uint16_t)rv, .ms = 1000 };
            stops += np_ours(c) != 0u;
            np_t none = c;
            none.f = 62; none.r = 61;
            const unsigned at = np_ours(none);
            watched += w[i] >= CARRIER_WATCH_W;
            missed += (at != 0u) != (w[i] >= CARRIER_WATCH_W);
        }
    }
    fclose(f);
    printf("no power: %u recorded key-ups in three modes, %u watched, %u stopped\n", n, watched, stops);
    CHECK(n == 164u, "%u recorded key-ups read, want 164", n);
    CHECK(stops == 0u, "%u of the recorded key-ups stopped", stops);
    CHECK(watched > 300u && missed == 0u, "%u watched, %u not stopped, or stopped under the line, with no power", watched, missed);
}
/* vu-join: the V/UHF drive rule's word reaches the protection: unkeyed, with its words; without it the same key-up runs on */
static void t_vu_low(void)
{
    for (vu_low = 0; vu_low < 2; vu_low++) {
        const unsigned at = np_run((np_t){ .mode = DEMOD_FM, .w = 5, .f = 300, .r = 30, .ms = 1000 });
        CHECK(vu_low ? at > 0u && at <= 50u && pmr171_txpr_trip_last == TXPR_VU_LOW && !strcmp(np_text, txpr_text(TXPR_VU_LOW)) : at == 0u,
              "low %d: unkeyed at %u ms, trip %u, \"%s\"", vu_low, at, pmr171_txpr_trip_last, np_text);
    }
    vu_low = 0;
}

static void t_no_power(void)
{
    ts.vswr_protection_threshold = 3;
    const float w = 3.01f, lo = 2.99f;      /* CARRIER_WATCH_W is 3 W */
    static const struct { int mode, tune; const char *n; } on[] = { { DEMOD_CW, 0, "CW" }, { DEMOD_FM, 0, "FM" },
        { DEMOD_CW, 1, "TUNE in CW" }, { DEMOD_USB, 1, "TUNE in USB" }, { DEMOD_FM, 1, "TUNE in FM" } };
    for (unsigned i = 0; i < sizeof on / sizeof on[0]; i++) {
        const unsigned at = np_run((np_t){ .mode = on[i].mode, .tune = on[i].tune, .w = w, .f = 62, .r = 61, .ms = 2000 });
        CHECK(at >= 500u && at <= 620u, "%s, no power read: unkeyed at %u ms", on[i].n, at);
        CHECK(!strcmp(np_text, txpr_text(TXPR_NO_POWER)) && strstr(np_text, "NO POWER MEASURED"), "%s: \"%s\"", on[i].n, np_text);
        CHECK(pmr171_txpr_trip_last == TXPR_NO_POWER, "%s: the trip's reason %u", on[i].n, pmr171_txpr_trip_last);
        CHECK(!np_run((np_t){ .mode = on[i].mode, .tune = on[i].tune, .w = lo, .f = 62, .r = 61, .ms = 3000 }), "%s, drive under the margin: tripped", on[i].n);
        CHECK(!np_run((np_t){ .mode = on[i].mode, .tune = on[i].tune, .w = -1, .f = 62, .r = 61, .ms = 3000 }), "%s, no table: tripped", on[i].n);
        CHECK(!np_run((np_t){ .mode = on[i].mode, .tune = on[i].tune, .w = 20, .f = 300, .r = 30, .ms = 3000 }), "%s, power read: tripped", on[i].n);
    }
    static const int off[] = { DEMOD_USB, DEMOD_LSB, DEMOD_AM, DEMOD_DIGI };
    for (unsigned i = 0; i < sizeof off / sizeof off[0]; i++)
        CHECK(!np_run((np_t){ .mode = off[i], .w = 20, .f = 62, .r = 61, .ms = 5000 }), "mode %d, silence: tripped", off[i]);
    CHECK(!np_run((np_t){ .mode = DEMOD_CW, .tune = 1, .out = 1, .w = 20, .f = 62, .r = 61, .ms = 3000 }), "the outside tuner's carrier: tripped");
    just_moved = 1;     /* sweep-fix: reads just after a keyed move's drive is back don't count for this guard, and only for it */
    CHECK(!np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 62, .r = 61, .ms = 3000 }), "the dial moving all the time: tripped");
    CHECK(np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 40, .r = 300, .ms = 3000 }) != 0u, "the dial moving, all reflected: not tripped");
    just_moved = 0;
    for (unsigned g = 0; g < 50u; g += 10u)     /* at each of a result's five reads */
        CHECK(!np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 62, .r = 61, .ms = 3000, .gap_ms = 400, .gap_at = g }), "CW keyed, a gap each 0.4 s, %u ms into a result: tripped", g);
    CHECK(!np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 62, .r = 61, .ms = 5000, .good_ms = 450 }), "a reading each 0.45 s: tripped");
    for (unsigned i = 0; i < 3u; i++)           /* each key-up starts the time again */
        CHECK(!np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 62, .r = 61, .ms = 450 }), "a 0.45 s key-up, %u before it: tripped", i);
    /* the line is the raw count, at any trim: 99 is no power, 100 is */
    static const uint16_t trims[] = { 100, 40 };
    for (unsigned i = 0; i < 2u; i++) {
        trim_v = trims[i];
        CHECK(np_ours((np_t){ .mode = DEMOD_CW, .w = 20, .f = 99, .r = 61, .ms = 2000 }) >= 500u, "trim %u, count 99: not stopped", trims[i]);
        for (unsigned f = 100; f <= 240u; f += 10u)
            CHECK(!np_ours((np_t){ .mode = DEMOD_CW, .w = 20, .f = (uint16_t)f, .r = 61, .ms = 2000 }), "trim %u, count %u: stopped", trims[i], f);
    }
    trim_v = 100;
    /* FM with the computer's own I and Q sends what the program sends; TUNE there is still a carrier */
    CHECK(!np_run((np_t){ .mode = DEMOD_FM, .w = 20, .f = 62, .r = 61, .ms = 3000, .src = TX_AUDIO_DIGIQ }), "FM, USB I/Q, silence: tripped");
    CHECK(np_ours((np_t){ .mode = DEMOD_FM, .w = 20, .f = 62, .r = 61, .ms = 3000, .src = TX_AUDIO_DIG }), "FM, USB sound, no power: not stopped");
    CHECK(np_ours((np_t){ .mode = DEMOD_FM, .tune = 1, .w = 20, .f = 62, .r = 61, .ms = 3000, .src = TX_AUDIO_DIGIQ }), "TUNE in FM, USB I/Q, no power: not stopped");
    CHECK(!np_run((np_t){ .mode = DEMOD_DIGI, .tune = 1, .dv = 1, .w = 20, .f = 62, .r = 61, .ms = 3000 }), "TUNE with FreeDV on: tripped");
    CHECK(np_ours((np_t){ .mode = DEMOD_DIGI, .tune = 1, .w = 20, .f = 62, .r = 61, .ms = 3000 }), "TUNE in DIGI, no codec, no power: not stopped");
    /* reflected high and forward at rest is the SWR's: with forward under 0.05 W its own trip, never this one's words */
    const unsigned at = np_run((np_t){ .mode = DEMOD_CW, .w = 20, .f = 40, .r = 300, .ms = 3000 });
    CHECK(at != 0u && !strcmp(np_text, txpr_text(TXPR_VSWR_HIGH)), "reflected only: at %u, \"%s\"", at, np_text);
    /* forward resting between 0.05 and 0.08 W keeps the last SWR, so the SWR trip sees nothing: in CW and FM this one acts,
     * in a tune, where a match far off is usual, reflected power excuses the reading */
    CHECK(np_ours((np_t){ .mode = DEMOD_CW, .w = 20, .f = 70, .r = 300, .ms = 3000 }), "CW, forward at rest, reflected seen: not stopped");
    CHECK(np_ours((np_t){ .mode = DEMOD_FM, .w = 20, .f = 70, .r = 300, .ms = 3000 }), "FM, forward at rest, reflected seen: not stopped");
    CHECK(!np_ours((np_t){ .mode = DEMOD_CW, .tune = 1, .w = 20, .f = 70, .r = 300, .ms = 3000 }), "a tune, reflected seen: this trip");
    /* 10 m FM: its least watts count, not the drive's, but only where the board has a table */
    CHECK(np_run((np_t){ .mode = DEMOD_FM, .w = 0, .fm = 14.5f, .f = 62, .r = 61, .ms = 2000 }), "10 m FM at step 1, no power read: not unkeyed");
    CHECK(!np_run((np_t){ .mode = DEMOD_FM, .w = 0.2f, .f = 62, .r = 61, .ms = 2000 }), "10 m FM, the chip's loop not running, a low step: tripped");
    CHECK(!np_run((np_t){ .mode = DEMOD_FM, .w = -1, .fm = 14.5f, .f = 62, .r = 61, .ms = 2000 }), "10 m FM, no table: tripped");
    const uint32_t hz = dial_hz;
    dial_hz = 145000000u;
    CHECK(!np_run((np_t){ .mode = DEMOD_FM, .w = 20, .f = 62, .r = 61, .ms = 2000 }) || strcmp(np_text, txpr_text(TXPR_NO_POWER)), "V/UHF: this trip");
    dial_hz = hz;
    /* the supply under 11 V: the watts aren't the table's */
    const uint32_t v = Pmr171Meters_State()->battery_10mv;
    CHECK(!carrier_due(&(meters_t){ .b = bd() }, hz), "no table: due");
    table_w = 20;
    CHECK(carrier_due(&(meters_t){ .b = bd() }, hz) && !carrier_due(&(meters_t){ .b = bd(), .vu = true }, hz), "due at 20 W, never on V/UHF");
    Pmr171Meters_State()->battery_10mv = 1090u;
    CHECK(!carrier_due(&(meters_t){ .b = bd() }, hz), "supply 10.9 V: due");
    Pmr171Meters_State()->battery_10mv = v;
    table_w = -1.0f;
}

/* review-tx-timer M1: the radio's side of a send's own limit (Pmr171TxProtect_SendLimit, _OtherKey and the tick's two
 * lines): ms keyed until the timer's unkey, with the TX timer at 40 s */
static void sl_key(int which, bool on)      /* the keys that are not a send's: TUNE, CAT PTT, the mic's or panel's PTT */
{
    if (which == 0) ts.tune = on;
    if (which == 1) cat_key = on;
    if (which == 2) ptt_key = on;
}
static void sl_ticks(unsigned n) { while (n--) { tick(); (void)Pmr171TxProtect_Tick(now_ms); } }
static void sl_rx(void)
{
    for (int k = 0; k < 3; k++) sl_key(k, false);
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    sweep_scan = tuner_held = 0;
    set_pwr(1000, 100);                                 /* a reading under the watt limit, a low SWR */
    txpr_init(&prot, PROT_MODEL, TXPR_ANY_VARIANT);     /* no duty from the case before */
    sl_ticks(50);
}
static unsigned sl_keyed(int which, unsigned at)      /* keys, and presses key which (-1 none) from tick at on */
{
    ts.txrx_mode = TRX_MODE_TX;
    Pmr171TxProtect_DriveOn();
    const unsigned u0 = unkeys;
    unsigned n = 0;
    while (unkeys == u0 && n < 13000u) { if (n == at && which >= 0) sl_key(which, true); sl_ticks(1); n++; }
    CHECK(pmr171_txpr_trip_last == (uint8_t)TXPR_TOT, "ended by %u, not the TX timer", pmr171_txpr_trip_last);
    const unsigned ms = n * 10u;
    sl_rx();
    return ms;
}
#define NEAR(ms, s) ((ms) + 50u >= (s) * 1000u && (ms) <= (s) * 1000u + 50u)
static void t_send_limit(void)
{
    static const char *const nm[3] = { "TUNE", "CAT PTT", "PTT" };
    const uint8_t tot = pmr171_tot_timer;
    pmr171_tot_timer = TXPR_TOT_MIN;
    sl_rx();
    unsigned ms;
    CHECK(Pmr171TxProtect_SendLimit(115000u) == 1, "receiving, no key: the ask refused");
    ms = sl_keyed(-1, 0);
    CHECK(NEAR(ms, 115u), "a send with its own limit: ended at %u ms, not 115 s", ms);
    ms = sl_keyed(-1, 0);
    CHECK(NEAR(ms, 40u), "the key-up after it: ended at %u ms, not the user's 40 s", ms);
    for (int k = 0; k < 3; k++) {
        sl_key(k, true);
        CHECK(Pmr171TxProtect_SendLimit(115000u) == 0, "%s held: the ask taken", nm[k]);
        sl_rx();
        CHECK(Pmr171TxProtect_SendLimit(115000u) == 1, "%s let go: the ask refused", nm[k]);
        sl_key(k, true); sl_ticks(1); sl_key(k, false);                 /* pressed before the send keyed */
        ms = sl_keyed(-1, 0);
        CHECK(NEAR(ms, 40u), "%s before the key-up: ended at %u ms, not 40 s", nm[k], ms);
        CHECK(Pmr171TxProtect_SendLimit(115000u) == 1, "%s: the ask refused", nm[k]);
        ms = sl_keyed(k, 6000);                                         /* pressed at 60 s, past the user's 40 s */
        CHECK(NEAR(ms, 60u), "%s at 60 s of the send: ended at %u ms, not at once", nm[k], ms);
    }
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171TxProtect_SendLimit(115000u) == 0, "in TX: the ask taken");
    sl_rx();
    pmr171_tot_timer = tot;
}

/* review-tx-timer L2: at 150 s keyed the duty budget caps the power, and a note says so, once every 900 ms */
static unsigned long_run(uint8_t level, uint8_t set, int watts, const char *want)
{
    sl_rx();
    ts.power_level = level; step_set = set; in_watts = watts; step = (txpr_step_t){ 0 };
    ts.txrx_mode = TRX_MODE_TX;
    Pmr171TxProtect_DriveOn();
    unsigned first = 0, other = 0, notes = 0;
    for (unsigned n = 1; n <= 16000u; n++) {
        tick();
        const char *const t = Pmr171TxProtect_Tick(now_ms);
        if (!t) continue;
        if (!want || strcmp(t, want)) { other++; continue; }
        if (!first) first = n;
        notes++;
    }
    CHECK(ts.txrx_mode == TRX_MODE_TX && !other, "level %u: 160 s keyed, %u other texts", level, other);
    CHECK(!first || notes == (16000u - first) / 90u + 1u, "level %u: %u notes from tick %u on", level, notes, first);
    ts.txrx_mode = TRX_MODE_RX;
    tick();
    CHECK(Pmr171TxProtect_Tick(now_ms) == NULL, "unkeyed: no note");
    return first;
}
static void t_long_note(void)
{
    const uint8_t tot = pmr171_tot_timer, lvl = ts.power_level;
    pmr171_tot_timer = TXPR_TOT_10MIN;
    unsigned n = long_run(TXPR_POWER_STEPS - 20u, 20, 0, TXPR_LONG_TX_TEXT);
    CHECK(n >= 14990u && n <= 15010u && set_level == TXPR_POWER_STEPS - 10u, "step 20: the note at tick %u, level %u", n, set_level);
    {   /* vu-watts-3: what the level is held for, for a key-up V/UHF refuses under it */
        const uint8_t cap = level_cap;
        CHECK(cap != 0u && Pmr171TxProtect_HeldFor() == (int)TXPR_PA_DUTY, "held for the long send: %u, %d", cap, Pmr171TxProtect_HeldFor());
        prot.hot_idle = 1;
        CHECK(Pmr171TxProtect_HeldFor() == (int)TXPR_HIGH_TEMP, "hot as well: the heat");
        prot.hot_idle = 0, prot.duty_cap = 0;
        CHECK(Pmr171TxProtect_HeldFor() == (int)TXPR_HIGH_TEMP, "the heat's own steps");
        prot.duty_cap = 1, level_cap = 0;
        CHECK(Pmr171TxProtect_HeldFor() == (int)TXPR_OK, "not held");
        level_cap = cap;
    }
    CHECK(long_run(TXPR_POWER_STEPS - 11u, 11, 0, TXPR_LONG_TX_TEXT) == n, "step 11: the note with the cap");
    CHECK(long_run(TXPR_POWER_STEPS - 10u, 10, 0, NULL) == 0, "step 10: nothing is lowered, no note");
    CHECK(long_run(TXPR_POWER_STEPS - 5u, 5, 1, TXPR_LONG_TX_TEXT) == n, "in watts: the note, whatever the step kept beside them");
    dw_step = 7;
    CHECK(long_run(TXPR_POWER_STEPS - 20u, 20, 0, TXPR_LONG_TX_W_TEXT) == n && set_level == TXPR_POWER_STEPS - 7u && dw_asked == 40u, "a band whose watts are known: 4 W, step 7 there, level %u", set_level);
    CHECK(Pmr171TxProtect_DutyAhead(7100000u, 1000u) == 7u, "the step ahead is the band's too");
    dw_step = 0;
    by_chip = 1;
    CHECK(long_run(TXPR_POWER_STEPS - 20u, 20, 0, TXPR_LONG_TX_CHIP_TEXT) == n, "FM by the BK4819: no step named");
    by_chip = 0;
    sl_rx();
    ts.power_level = lvl; step_set = 0; in_watts = 0; step = (txpr_step_t){ 0 };
    pmr171_tot_timer = tot;
}

/* vu-drive: through the glue, 2 m at 10 W with reflected at its rest: the key-up's record has no false SWR and the limit
 * reads the watts; another variant, another model or a board not known gets no row, and its limit reads as over */
static void t_vu_rows(void)
{
    const uint32_t was = dial_hz;
    const uint8_t mode = ts.txrx_mode;
    const uint16_t scale = pmr171_meter_scale;
    meters_t *m = Pmr171Meters_State();
    for (unsigned c = 0; c < 4; c++) {
        dial_hz = 146520000u;
        board.a = c == 1 ? 3 : 2;
        pmr171_rfpath_model = c == 2 ? 3u : METERS_PMR171;
        board_known = c != 3;
        pmr171_meter_scale = 200;
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        CHECK(!Pmr171Meters_VuRested(dial_hz), "case %u: rested too soon", c);
        (void)updates((METERS_VU_REST_TAIL + METERS_VU_REST_RUN + 1u) * METERS_PWR_SAMPLES);
        CHECK(Pmr171Meters_VuRested(dial_hz) == (c == 0) && !Pmr171Meters_VuRested(446000000u) && !Pmr171Meters_VuRested(14200000u), "case %u: the rest", c);
        ts.txrx_mode = TRX_MODE_TX;
        meters_txlast_key(&pmr171_txlast, true, 1000, dial_hz, 25);
        /* the rise, then 10.4 W; a result can hold reads of both */
        for (uint16_t f = 60; f <= 200; f += 3) {
            set_pwr(f, 62);
            (void)updates(METERS_PWR_SAMPLES);
        }
        set_pwr(599, 62);
        (void)updates(2 * METERS_PWR_SAMPLES);
        CHECK(m->vu && (m->vu_row != NULL) == (c == 0) && Pmr171Meters_VuRowOn() == (c == 0), "case %u: the row", c);
        if (c == 0) {
            CHECK(pmr171_txlast.swr_x100 == 100u, "the key-up's record reads SWR %u.%02u", (unsigned)pmr171_txlast.swr_x100 / 100u, (unsigned)pmr171_txlast.swr_x100 % 100u);
            CHECK(m->trip_fwd_w > 10.2f && m->trip_fwd_w < 10.8f && swrm.fwd_pwr == m->pwr.fwd_w && swrm.fwd_pwr > 10.42f && swrm.fwd_pwr < 10.46f && swrm.vswr == 1.0f, "watts %f, limit %f", (double)swrm.fwd_pwr, (double)m->trip_fwd_w);
        } else
            CHECK(m->trip_fwd_w != m->trip_fwd_w && pmr171_txlast.swr_x100 > 200u, "case %u: %f W, SWR %u", c, (double)m->trip_fwd_w, (unsigned)pmr171_txlast.swr_x100);
        CHECK(!Pmr171Meters_VuKnown(146520000u) && !Pmr171Meters_VuKnown(446000000u) && !Pmr171Meters_VuKnown(222000000u), "case %u: a key-up allowed with reflected not measured", c);
        meters_txlast_key(&pmr171_txlast, false, 3000, dial_hz, 25);
    }
    board.a = 2, board_known = 1, pmr171_rfpath_model = METERS_PMR171, dial_hz = was, ts.txrx_mode = mode, pmr171_meter_scale = scale;
    set_pwr(60, 60);
    (void)updates(2 * METERS_PWR_SAMPLES);
    meters_init(m, METERS_PMR171, METERS_ANY_VARIANT);
}

/* vu-join: 146.520 MHz as the bench read it: about 15 W from the first result, 10.4 W once settled.  The first
 * 250 ms are marked as settling, and give no SWR to show or keep; on 70 cm nothing waits */
#define VU_REST_READS ((METERS_VU_REST_TAIL + METERS_VU_REST_RUN + 1u) * METERS_PWR_SAMPLES)     /* vu-70fm-rest: receive, until the rest is read */
static void t_vu_settle(void)
{
    const uint32_t was = dial_hz;
    const uint8_t mode = ts.txrx_mode;
    board.a = 2, board_known = 1, pmr171_rfpath_model = METERS_PMR171;
    for (unsigned c = 0; c < 3; c++) {      /* vu-70-mend: and 70 cm by the IF path, which waits as 2 m does */
        dial_hz = c ? 446000000u : 146520000u;
        vu_if = c == 2;
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        (void)updates(VU_REST_READS);
        ts.txrx_mode = TRX_MODE_TX;
        Pmr171TxProtect_DriveOn();
        const uint32_t t0 = now_ms;
        meters_txlast_key(&pmr171_txlast, true, t0, dial_hz, 25);
        set_pwr(850, 260);
        unsigned early = 0, late = 0, wrong = 0;
        while (now_ms - t0 < 600u) {
            now_ms += 2u;
            if (!Pmr171Meters_UpdatePowerAndVSWR()) continue;
            if (watt_early) early++; else late++;
            wrong += watt_early != (c != 1 && now_ms - t0 < 250u + 2u * METERS_PWR_SAMPLES);
            wrong += watt_early && (Pmr171Meters_SwrLive() || pmr171_txlast.swr_x100 != 0u || swrm.vswr != 1.0f);
            if (!watt_early) wrong += !Pmr171Meters_SwrLive() || pmr171_txlast.swr_x100 < 200u;
        }
        CHECK(late > 0u && wrong <= 1u && (c == 1 ? early == 0u : early > 0u), "%u Hz: %u early, %u late, %u wrong", (unsigned)dial_hz, early, late, wrong);
        meters_txlast_key(&pmr171_txlast, false, now_ms, dial_hz, 25);
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        (void)updates(2 * METERS_PWR_SAMPLES);
    }
    /* vu-70-mend: the row is the path's, wherever on 70 cm; both ways of a turn, so neither row stays from the last key-up */
    static const uint32_t in70[] = { 430010000u, 440000000u, 446000000u, 449990000u };
    for (unsigned c = 0; c < 12u; c++) {
        dial_hz = in70[c % 4u], vu_if = c / 4u == 1u;
        ts.txrx_mode = TRX_MODE_TX;
        (void)updates(2 * METERS_PWR_SAMPLES);
        const meters_vu_t *want = vu_if ? meters_vu_if(METERS_PMR171, 2u, dial_hz) : meters_vu_band(METERS_PMR171, 2u, dial_hz);
        CHECK(want != NULL && Pmr171Meters_State()->vu_row == want && meters_vu_if(METERS_PMR171, 2u, dial_hz) != meters_vu_band(METERS_PMR171, 2u, dial_hz), "%u Hz, the IF path %d: its own row", (unsigned)dial_hz, vu_if);
        ts.txrx_mode = TRX_MODE_RX;
        (void)updates(2 * METERS_PWR_SAMPLES);
    }
    vu_if = 0;
    /* the drive rule waits the same: on 2 m the high reads never reach it, the first settled result does; elsewhere every one */
    static const uint32_t at[] = { 144000000u, 146520000u, 148000000u, 430000000u, 446000000u, 28500000u, 50100000u };
    for (unsigned c = 0; c < sizeof at / sizeof at[0]; c++) {
        const bool waits = c < 3u;
        dial_hz = at[c];
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        (void)updates(VU_REST_READS);
        ts.txrx_mode = TRX_MODE_TX;
        Pmr171TxProtect_DriveOn();
        const uint32_t t0 = now_ms;
        unsigned results = 0, n_early = 0, first = 0;
        drive_n = 0, drive_most = 0;
        set_pwr(850, 62);
        while (now_ms - t0 < 600u) {
            now_ms += 2u;
            if (now_ms - t0 == 250u) set_pwr(590, 62);
            if (!Pmr171Meters_UpdatePowerAndVSWR()) continue;
            results++;
            if (now_ms - t0 < 250u) n_early++;
            if (drive_n && !first) first = now_ms - t0;
        }
        if (waits)
            CHECK(n_early > 0u && drive_n < results && drive_most < 11.0f && first >= 250u && first < 250u + 4u * METERS_PWR_SAMPLES,
                  "%u Hz: %u of %u results to the drive rule, the first at %u ms, the most %.1f W", (unsigned)dial_hz, drive_n, results, first, (double)drive_most);
        else
            CHECK(drive_n == results && first < 200u, "%u Hz: %u of %u results to the drive rule, the first at %u ms", (unsigned)dial_hz, drive_n, results, first);
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        (void)updates(2 * METERS_PWR_SAMPLES);
    }
    /* vu-last-mends: a 2 m key-up shorter than one result, then HF: that key-up's early reads aren't the HF one's.  In receive a few reads, or none */
    for (unsigned rx = 0; rx < 3u; rx++) {
        ts.txrx_mode = TRX_MODE_RX;
        set_pwr(60, 62);
        (void)updates(2 * METERS_PWR_SAMPLES);
        dial_hz = 146520000u, ts.txrx_mode = TRX_MODE_TX;
        Pmr171TxProtect_DriveOn();
        CHECK(updates(METERS_PWR_SAMPLES / 2) == 0u, "no result yet");
        ts.txrx_mode = TRX_MODE_RX;
        if (rx == 2u) {     /* and receive's own first result */
            unsigned r = 0;
            while (r++ < 4u * METERS_PWR_SAMPLES && !Pmr171Meters_UpdatePowerAndVSWR()) { }
            CHECK(r < 4u * METERS_PWR_SAMPLES && !watt_early, "receive's result early");
            continue;
        }
        if (rx) CHECK(updates(3) == 0u, "nor in receive");
        now_ms += 30u;
        dial_hz = 14200000u, ts.txrx_mode = TRX_MODE_TX;
        Pmr171TxProtect_DriveOn();
        set_pwr(400, 62), drive_n = 0, watt_early = 1;
        unsigned n = 0;
        while (n++ < 4u * METERS_PWR_SAMPLES && !Pmr171Meters_UpdatePowerAndVSWR()) now_ms += 2u;
        CHECK(n < 4u * METERS_PWR_SAMPLES && !watt_early && !Pmr171Meters_State()->vu_early && drive_n == 1u, "case %u: HF's first result counts: early %d, %u to the drive rule", rx, (int)watt_early, drive_n);
    }
    ts.txrx_mode = TRX_MODE_RX;
    set_pwr(60, 62);
    (void)updates(2 * METERS_PWR_SAMPLES);
    left = 2;           /* an unkey the BK4819 never heard, given up: said, and said again */
    unsigned said = 0;
    for (unsigned i = 0; i < 300u; i++) {
        now_ms += 10u;
        const char *t = Pmr171TxProtect_Tick(now_ms);
        said += t != NULL && strstr(t, "CARRIER MAY STILL BE ON") != NULL;
    }
    CHECK(said >= 3u, "the carrier left on: said %u times in 3 s", said);
    left = 0;
    dial_hz = was, ts.txrx_mode = mode;
}

/* swr-rest: a good load at 2000 counts forward, keyed after a second of rest: the screen, the links, the trip, the tuner and the
 * sweep all have one number; as the switch stands in this build, the rest is in it or not */
static void t_swr_rest(void)
{
    const uint32_t was = dial_hz;
    const uint8_t mode = ts.txrx_mode;
    dial_hz = 14200000u;
    for (int vu = 0; vu < 2; vu++) {
        ts.txrx_mode = TRX_MODE_RX;
        dial_hz = 14200000u;
        set_pwr(62, 62);
        (void)updates(25u * METERS_PWR_SAMPLES);
        dial_hz = vu ? 145000000u : 14200000u;
        ts.txrx_mode = TRX_MODE_TX;
        set_pwr(2000, vu ? 70 : 62);
        (void)updates(3u * METERS_PWR_SAMPLES);
        const meters_t *m = Pmr171Meters_State();
        CHECK(m->have_pwr && swrm.vswr == m->pwr.swr && m->trip_swr >= m->pwr.swr && swrm.rev_pwr == m->pwr.rev_w, "one number");
        CHECK(tuner_rd[0] == m->pwr.fwd_w && tuner_rd[1] == m->pwr.rev_w && sweep_rd[0] == m->pwr.fwd_w && sweep_rd[1] == m->pwr.rev_w, "the tuner's and the sweep's watts are the SWR's");
        {   /* sweep-low: and the larger of the two in real watts, forward as the Watt protection takes it */
            const float rv = meters_real_w(m->b, swrm.sensor_null, m->pwr.rev_count), fr = meters_real_w(m->b, swrm.sensor_null, m->pwr.fwd_count), rr = rv > fr ? rv : fr;
            CHECK(sweep_most == (rr > m->trip_fwd_w ? rr : m->trip_fwd_w) && sweep_seen == !meters_fwd_none(m->b, m->pwr.fwd_count), "the sweep's real watts");
        }
        if (!vu)
            CHECK(PMR171_SWR_REST ? swrm.vswr == 1.0f && m->trip_swr == 1.0f : swrm.vswr > 1.2f && m->trip_swr == swrm.vswr, "a good load shows %.2f, the trip has %.2f", swrm.vswr, m->trip_swr);
    }
    {   /* sweep-low: a band trim of 0 hides forward from the stock's watts and the Watt protection: the sweep has it from the counts */
        const uint16_t t0 = trim_v;
        ts.txrx_mode = TRX_MODE_TX, dial_hz = 14200000u, trim_v = 0;
        set_pwr(1500, 62);
        (void)updates(3u * METERS_PWR_SAMPLES);
        CHECK(sweep_seen && sweep_most > 10.0f, "trim 0: %.1f W", (double)sweep_most);
        trim_v = t0;
    }
    /* sweep-low: more back than forward, as an open can read: the sweep's watts are the reflected's */
    ts.txrx_mode = TRX_MODE_RX, dial_hz = 14200000u;
    set_pwr(62, 62);
    (void)updates(3u * METERS_PWR_SAMPLES);
    ts.txrx_mode = TRX_MODE_TX;
    set_pwr(300, 1200);
    (void)updates(3u * METERS_PWR_SAMPLES);
    CHECK(sweep_seen && sweep_most > 7.0f && sweep_most == meters_real_w(Pmr171Meters_State()->b, swrm.sensor_null, 1200.0f), "reflected over forward: %.1f W", (double)sweep_most);
    ts.txrx_mode = TRX_MODE_RX;
    set_pwr(0, 0);
    dial_hz = was, ts.txrx_mode = mode;
}

/* stock-gaps: Low voltage cutoff counts in receive only, never while switching off or with an update's question up, and by
 * the checks' supply, not the shown one CAT 0x63 can move */
static void t_lowv(void)
{
    const uint32_t v = Pmr171Meters_State()->battery_10mv;
    const uint8_t rx = ts.txrx_mode;
    const uint32_t shown = pwmt.voltage;
    ts.low_power_config = 0x80 | 70;
    ts.txrx_mode = TRX_MODE_RX;
    pwmt.voltage = 999u;
    Pmr171Meters_State()->battery_10mv = 1200u;
    CHECK(Pmr171Meters_LowVoltLeft(1000u, 0, 0u) == -1, "the shown supply low, the real one good: not counting");
    Pmr171Meters_State()->battery_10mv = 999u;
    CHECK(Pmr171Meters_LowVoltLeft(1000u, 0, 0u) == 60 && Pmr171Meters_LowVoltLeft(31000u, 0, 0u) == 30, "counting in receive");
    CHECK(Pmr171Meters_LowVoltLeft(31000u, 1, 0u) == -1 && Pmr171Meters_LowVoltLeft(32000u, 0, 0u) == 30, "an update's question holds it");
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171Meters_LowVoltLeft(90000u, 0, 0u) == -1 && Pmr171Meters_LowVoltLeft(99000u, 0, 0u) == -1, "never while transmitting");
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171Meters_LowVoltLeft(100000u, 0, 0u) == 30 && Pmr171Meters_LowVoltLeft(130000u, 0, 0u) == 0, "60 s of receive in all: off");
    CHECK(Pmr171Meters_LowVoltLeft(130000u, 0, 129000u) == 9, "a key at 129 s: 10 s from there");
    ts.powering_down = 1;
    CHECK(Pmr171Meters_LowVoltLeft(160001u, 0, 0u) == -1, "asked once");
    ts.powering_down = 0;
    /* a level over the supply, written over a link while it runs */
    Pmr171Meters_State()->battery_10mv = 1380u;
    CHECK(Pmr171Meters_LowVoltLeft(170000u, 0, 0u) == -1, "a good supply");
    ts.low_power_config = 0x80 | 126;
    CHECK(Pmr171Meters_LowVoltLeft(171000u, 0, 0u) == -1 && Pmr171Meters_LowVoltLeft(300000u, 0, 0u) == -1, "15.6 V written at 13.8 V: the radio stays on");
    ts.low_power_config = 0;
    ts.txrx_mode = rx;
    pwmt.voltage = shown;
    Pmr171Meters_State()->battery_10mv = v;
}

int main(void)
{
    CHECK(TUN_OUT_MIN_W == METERS_SWR_FWD_MIN_W, "the outside tuner's carrier reads its SWR from the meter's own floor up");
    ts.voltmeter_calibrate = 100;
    swrm.sensor_null = 100;
    ts.power_level = 20;
    ts.tx_power_factor = 1.0f;
    good_adc1();
    t_lowv();
    t_startup_row();
    t_key();
    t_restart();
    t_results();
    t_coupling();
    t_volt_cal();
    volt_saved = 100;
    t_window_reads();
    t_scan_lift();
    t_out_trip();
    t_no_power();
    t_vu_low();
    t_recorded();
    t_rx_volts();
    t_send_limit();
    t_long_note();
    t_vu_rows();
    t_vu_settle();
    t_swr_rest();
    printf("meters glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
