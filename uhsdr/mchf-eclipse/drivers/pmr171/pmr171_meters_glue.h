/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 board: the meters' ADC reads (firmware/meters), set up as the stock's:
 * ADC1 inputs 3 (PA6, battery) and 9 (PB0, PA temperature NTC), ADC3 inputs 1
 * (forward) and 2 (PF9, reflected), one software-started conversion per read.
 * Read only: no threshold acts here (low battery, temperature and SWR limits are
 * the TX protection job's).
 * Returns are int (0 or 1): UHSDR's bool is an int, not C99's.
 */
#ifndef PMR171_METERS_GLUE_H
#define PMR171_METERS_GLUE_H

#include <stdint.h>

/* One read of ADC 1 or 3, input ch, as the stock: rank 1, 1.5 cycles, poll 10 ms. */
uint16_t Pmr171Meters_Read(uint8_t adc, uint8_t ch);
/* The battery and NTC reads on the meters' cadence (meters_tick: every 80 ms), called each
 * main-loop tick with HAL_GetTick() before the TX protection's: pwmt.voltage in 10 mV; true when it changed. */
int Pmr171Meters_Tick(uint32_t ms);
/* Each main-loop tick: the low voltage cutoff's seconds left (meters_lowv_left), by the saved voltmeter calibration, so
 * no CAT program can bring it on; busy: an update's question or notice is up, or one is being received; touched_ms: the
 * last key or knob turn. */
int Pmr171Meters_LowVoltLeft(uint32_t ms, int busy, uint32_t touched_ms);
/* The same reading for the checks (TX protection, firmware update): by the saved voltmeter calibration, while
 * pwmt.voltage, the one shown, follows CAT 0x63's too. In 10 mV, 0 before the first reading. */
uint32_t Pmr171Meters_Supply10mv(void);
/* watts-power: the supply a key-up's drive is worked out with, in volts: the highest average read wholly in receive over
 * the last 10 s of receiving; 0 none (the 13.8 V row) */
int  Pmr171Meters_RawKnown(void);   /* tune-wire: 1 when this board's raw-count curve is measured */
int  Pmr171Meters_RawRest(float *fwd, float *rev);   /* the detectors' counts in receive, the last result; 0 none yet */
/* Pmr171Meters_RawNow, the last result less those, is declared where it is used: meters.h's bool isn't the UI files' */
float Pmr171Meters_RxVolts(void);
/* watts-screen: the watts, 0.1 W rounded up, under which the SWR trip's time doesn't run at hz: txprotect's own forward
 * floor through the meter's curve and the band's trim; 0 not known (V/UHF, no curve) */
uint16_t Pmr171Meters_TripFloorDw(uint32_t hz);
/* RadioManagement_UpdatePowerAndVSWR on this board: the swrm readings. */
int Pmr171Meters_UpdatePowerAndVSWR(void);
/* meter-reads: forward or reflected reads failing in a row (meters_pwr_failing) */
int Pmr171Meters_PwrFailing(void);
/* meter-reads: restart the forward and reflected average (the SWR sweep's points) */
void Pmr171Meters_PwrRestart(void);
/* vu-uncal: the last result's SWR came from a forward over the meter's floor (meters_t.trip_swr_live) */
int Pmr171Meters_SwrLive(void);
/* fix-134-1: the V/UHF watt factor is not known (meters_vu_uncal) */
extern volatile uint32_t pmr171_meter_results;   /* forward and reflected results so far, one about every 50 ms */
int Pmr171Meters_VuRested(uint32_t hz);   /* vu-70fm-rest: 1 when this radio's own rest is read on hz's V/UHF band */
int Pmr171Meters_VuKnown(uint32_t hz);   /* vu-drive: 1 when both detectors' watts are measured at hz, above 60 MHz, on this board */
int Pmr171Meters_VuUncal(void);
int Pmr171Meters_VuRowOn(void);    /* vu-2m-mend: the power results are a V/UHF row's own watts */
/* meter-fit-4 (review of #198, 4): the forward watts the SWR display's gate compares (the stock's, meters_swr_gate_w) */
float Pmr171Meters_SwrGateW(void);
/* tx-meter: the power meter's scale (setting 876, % of the stock's watts) */
extern uint16_t pmr171_meter_scale;
extern uint16_t pmr171_vu_scale[2];     /* vu-steps: EEPROM_PMR171_VU_SCALE, 2 m and 70 cm, 50 to 200 % */
/* tx-meter: the last key-up's record (pmr171_txlast, meters_txlast_t), read by run.py diag */
void Pmr171Meters_TxLastKey(int keyed, uint32_t ms, uint32_t hz, int temp_known, int16_t temp_c);
struct ua_vul;   /* uiapps.h */
const struct ua_vul *Pmr171Meters_VuLast(void);   /* vu-try: the last key-up on 2 m or 70 cm since the start, NULL none */
void Pmr171Meters_TxLastTrip(uint8_t reason, int watt, int swr, int heat);
/* issue #153 item 4: key-ups seen since start (pmr171_txlast.keyups), so the TRP1 trip diag can
 * record which key-up the last trip fell on */
uint32_t Pmr171Meters_Keyups(void);
/* The PA temperature in degC; false: unknown (no reading yet, or out of range).
 * The fan rule takes this. */
int Pmr171Meters_PaTempC(int16_t *deg_c);
/* the fan rule's PA temperature: the early reading until the first average */
int Pmr171Meters_FanTempC(int16_t *deg_c);
/* true when the PA temperature was converted and failed (not just not yet) */
int Pmr171Meters_PaTempFailed(void);
/* The start-up row: the NTC read 4 times, as for the fan's first value, into a state of
 * its own; "ok", or "failed" (open or shorted NTC: TX stays refused). A failed read is
 * read again, up to 3 times; a 4th failure ends it "failed" (meter-glue-tests). */
const char *Pmr171Meters_StartupTempRow(void);

#endif
