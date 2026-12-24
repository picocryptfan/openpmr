/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's meters glue and the TX protection glue's scan hold
 * (pmr171_meters_glue.c and pmr171_txprotect_glue.c, both included whole, over the
 * real meters.c and txprotect.c), for review-163's points 3 and 4: the meters_key
 * call, Pmr171Meters_PwrRestart, the scan hold lifted while reads fail, and the
 * start-up temperature row with a failed read retried.
 */
#include <stdio.h>
#include <string.h>
#include MTRG_SRC
#include TXPRG_SRC

struct stub_ts ts;
struct stub_pwmt pwmt;
struct stub_swrm swrm;
ADC_HandleTypeDef hadc1 = { 1, 0 }, hadc3 = { 3, 0 };
DAC_HandleTypeDef hdac;
stub_expanders_t pmr171_expanders;
eepromcal_bands_t pmr171_cal_bands;
uint8_t pmr171_rfpath_model = METERS_PMR171;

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
bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
void RadioManagement_SwitchTxRx(uint8_t mode, bool tune) { (void)tune; ts.txrx_mode = mode; unkeys++; }
bool RadioManagement_SetPowerLevel(uint8_t band, uint8_t level) { (void)band; (void)level; return true; }
uint8_t RadioManagement_GetBand(uint32_t hz) { (void)hz; return 0; }
uint8_t RadioManagement_PowerLevelMin(void) { return 0; }
uint8_t Pmr171Tuner_PowerFloor(void) { return 0; }   /* tuner-floor: none here */
uint8_t RadioManagement_PowerStepUse(uint8_t set) { return set; }
uint8_t RadioManagement_PowerStepSet(void) { return 0; }   /* no power step set: txprotect's lowest_step off */
void Pmr171TxRefuse_Trip(uint8_t txpr_reason) { (void)txpr_reason; }   /* master's trip-push: the links, not tested here */
void Board_SetPaBiasValue(uint32_t v) { (void)v; pa_offs++; }
void Board_EnableTXSignalPath(bool on) { (void)on; }
bool Board_PttDahLinePressed(void) { return false; }
bool CatDriver_CatPttActive(void) { return false; }
bool CwGen_SenderBusy(void) { return false; }
void CwGen_AbortSending(void) {}
void CwGen_DropKept(void) {}
bool expander_set_bit(stub_expanders_t *e, uint8_t chip, uint8_t bit, uint8_t on) { (void)e; (void)chip; (void)bit; (void)on; return true; }
void Pmr171TxSwitch_PinsLow(void) {}
void Pmr171TxRefuse_Note(uint8_t reason) { (void)reason; }
int Pmr171SwrSweep_Scan(void) { return sweep_scan; }
void Pmr171SwrSweep_Reading(float fwd_w, float rev_w) { (void)fwd_w; (void)rev_w; }
int Pmr171Tuner_SwrHeld(void) { return tuner_held; }
void Pmr171Tuner_Reading(float fwd_w, float rev_w) { (void)fwd_w; (void)rev_w; }
int Pmr171Tuner_TrimApplies(int keyed) { (void)keyed; return 0; }
void Pmr171TxCarrier_Reading(float fwd_w, float fit_w) { (void)fwd_w; (void)fit_w; }
int Pmr171TxCarrier_CwSignal(void) { return 1; }   /* cw-meter: the carrier on, so no break-in time */
int Pmr171TxCarrier_TuneKeyingUp(void) { return 0; }   /* band-drive-3: no tune key-up running */
uint8_t Pmr171EepromCal_BandIndex(uint32_t freq_hz) { (void)freq_hz; return 0xff; }
void Pmr171EepromCal_FwdTrimsTx(uint32_t freq_hz, uint16_t *drive, uint16_t *other) { (void)freq_hz; *drive = *other = 100; }
int Pmr171EepromCal_PwrWOn(uint32_t hz) { (void)hz; return 0; }        /* power in steps */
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

int main(void)
{
    ts.voltmeter_calibrate = 100;
    swrm.sensor_null = 100;
    ts.power_level = 20;
    ts.tx_power_factor = 1.0f;
    good_adc1();
    t_startup_row();
    t_key();
    t_restart();
    t_coupling();
    t_scan_lift();
    printf("meters glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
