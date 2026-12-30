/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the unit's calibration, imported once from the stock's serial EEPROM.
 *
 * Pmr171EepromCal_Import runs right after ConfigStorage_Init, before the settings
 * are loaded. While "calibration imported" (EEPROM_PMR171_CALIB_IMPORTED) is unset
 * in our flash store, it reads the chip's 0x49A bytes over the soft I2C bus
 * (Pmr171I2c_EepromRead: write-then-read only), checks the signature, writes each
 * calibration value that is in range into the flash store under UHSDR's id, and
 * then sets the setting, so our store wins from then on. A failed read, a bad
 * signature or a failed store write imports nothing more and leaves it unset.
 * Nothing here can write the EEPROM: the writers are compiled out and the bus
 * refuses writes to 0x50-0x57 (tools/check-pmr171-eeprom.sh walks this path).
 */
#ifndef PMR171_EEPROMCAL_GLUE_H
#define PMR171_EEPROMCAL_GLUE_H
#include <stdint.h>
#include "eepromcal.h"
#include "txswitch.h"
#include "pwrtab.h"
#include "wattset.h"

/* pmr171_eepromcal_result, for an SWD read */
#define PMR171_EEPROMCAL_NOT_RUN      0x00
#define PMR171_EEPROMCAL_IMPORTED     0x01
#define PMR171_EEPROMCAL_ALREADY      0x02 /* the setting was set: nothing read */
#define PMR171_EEPROMCAL_NO_STORE     0x03 /* the flash store isn't working */
#define PMR171_EEPROMCAL_STORE_FAILED 0x04 /* a flash write failed: setting left unset */
#define PMR171_EEPROMCAL_CHECK        0x10 /* + eepromcal_status_t: short, type, in use; 0x15 a value out
                                              of range on a blank-type chip (pmr171_eepromcal_bad_id) */

extern uint8_t pmr171_calib_imported;             /* EEPROM_PMR171_CALIB_IMPORTED, 0 or 1; kept
                                                     with its descriptor in ui_configuration.c */
extern volatile uint8_t pmr171_eepromcal_result;  /* one of the above */
extern volatile uint8_t pmr171_eepromcal_flagged; /* ids out of range: UHSDR's default kept */
/* pmr171_eepromcal_source, for an SWD read: where the calibration in use came from */
#define PMR171_EEPROMCAL_SRC_NONE   0x00 /* none: TX refused (TXP_REFUSED_NO_CALIB) */
#define PMR171_EEPROMCAL_SRC_EEPROM 0x01 /* read this boot from the serial EEPROM (0x54) */
#define PMR171_EEPROMCAL_SRC_STORE  0x02 /* our flash store, imported on an earlier boot */
extern volatile uint8_t pmr171_eepromcal_head[8];
extern volatile uint16_t pmr171_eepromcal_got;
extern volatile uint8_t pmr171_eepromcal_tries;
extern volatile uint8_t pmr171_eepromcal_source;
extern volatile uint16_t pmr171_eepromcal_bad_id; /* the stock id out of range (result 0x15), else 0 */
extern volatile uint8_t pmr171_eepromcal_type;    /* the type used: byte 0, or the board table's for a blank one */
/* 1 once the calibration is in our store (imported now or before): TX needs it */
int Pmr171EepromCal_Loaded(void);
/* The HF drive's inputs (firmware/txswitch txsw_cal_t), read from the serial EEPROM at every
 * start-up, read only, as the stock loads them (docs/reports/tx-cal.md); ok 0: HF key-ups are
 * refused as not known. */
extern txsw_cal_t pmr171_txcal;
extern volatile uint8_t pmr171_txcal_status;     /* eepromcal_status_t of the last load */
void Pmr171EepromCal_LoadTx(void);
/* once the stored settings are read, after LoadTx: a factory value the user changed (178, 379) becomes a correction on top */
void Pmr171EepromCal_UserCalMove(void);
/* hf-power: 1 and *pf (when not NULL) by the stock's HF power rule (eepromcal_hfp_factor) for this
 * board at hz and our level's mW (0: full); -1 on the PMR-171's HF path with the rule's inputs not
 * known (HF key-ups refused as not known); 0 not that path (another model, an unknown board,
 * VHF/UHF, no TX path): UHSDR's own factor. */
/* pwr-table: the power table's points in RAM, saved with the settings (EEPROM_PMR171_PWRTAB + row x 6 + point) */
extern uint16_t pmr171_pwrtab[PWRTAB_ROWS][PWRTAB_POINTS];
/* The point (0-5) of drive slot slot (the band index 0-16) for this board's model, or NULL: a slot with
 * no row, a model not in pwrtab's table. */
uint16_t *Pmr171EepromCal_PwrPoint(uint8_t slot, uint8_t point);
/* fix-318-3: 10 m's points from before #318, and 80 m's from under its drive limit, marked to be measured again
 * (pwrtab_remeasure_mark), each once, at the load */
extern uint16_t pmr171_pwrtab_mark;
void Pmr171EepromCal_PwrTabMark(void);
int  Pmr171EepromCal_PwrPointRemeasure(uint8_t slot, uint8_t point);   /* 1: marked, not used until saved again */
void Pmr171EepromCal_PwrPointSaved(uint8_t slot, uint8_t point);       /* Save point stored it: the mark goes */
int Pmr171EepromCal_HfFactor(uint32_t hz, uint8_t step, float *pf);   /* power-steps: our step 1-25 */
/* pwr-watts: the power setting in watts, 0.1 W; 0 steps (off: the step alone, as before) */
extern uint16_t pmr171_pwr_w;
/* watts-power: the power is watts or a step, whichever was set last. pmr171_pwr_built: 1, watts set by this build (the
 * built-in table where the user's own is empty, the step at or under them kept in ts.power_level); 0 with watts an older
 * build set. pmr171_pwr_store: both as id 989 holds them (wattset_pack). Only the calls below write the three. */
extern uint8_t pmr171_pwr_built;
/* vu-watts: 2 m and 70 cm hold a figure each beside HF's (EEPROM_PMR171_VU_W), so HF's own is there again on the way back; with none set
 * they take HF's, held to the band's top.  A step set by hand clears both.  On a channel whose power is its own, or was set while on it
 * (pmr171_vu_chan), the channel's figure or step counts alone.  Only the calls below write them */
extern uint16_t pmr171_vu_w;
extern uint8_t pmr171_vu_chan;
/* vu-watts-2: what a computer set on the channel in use goes on with in the VFO, when its next move leaves the channel: pmr171_vu_w
 * then, by hz, the TX dial it was set at.  *form: 1 when the level and pmr171_pwr_store go on too, 0 when HF's own come back */
uint16_t Pmr171EepromCal_VuOver(uint32_t hz, uint8_t *form);
uint16_t Pmr171EepromCal_VuDw(uint32_t hz);     /* the figure V/UHF runs on at hz, 0.1 W; 0: by step, not V/UHF, or not keyed there */
uint16_t Pmr171EepromCal_PwrSetDw(uint32_t hz); /* the watts set for hz's band, 0 by step: V/UHF's there, else HF's */
int Pmr171EepromCal_VuRaised(uint32_t hz);      /* 1: that figure is under the least V/UHF is keyed at, so more goes out */
extern uint16_t pmr171_pwr_store;
void Pmr171EepromCal_PwrStoreRead(void);    /* after a settings load: the two from pmr171_pwr_store */
/* The one setter for watts, 0.1 W, 0 steps (the step in use stays): NULL taken, else why not (buf may hold it) */
const char *Pmr171EepromCal_SetPwrW(uint16_t dw, char *buf, size_t n);
const char *Pmr171EepromCal_RemotePwrW(uint16_t dw);   /* watts-power-3: the same for the link and CAT; a scan ends first */
extern uint8_t pmr171_pwr_pct;              /* EEPROM_PMR171_PWR_PCT: 1, CAT 0x28's 100 % is 20 W; 0, the stock's step */
int Pmr171EepromCal_PctOn(void);            /* that, on a board with a built-in table */
/* A power kept whole: ts.power_level and the form beside it, as pmr171_pwr_store holds it. PutForm sets both; PutChan a
 * channel's: its watts byte (0 none), else its step, with own the VFO's form; ChanWatts: the byte for the power set now,
 * 0 not watts, and the step under it on either range; FormLess: 1 when that power drives strictly less at hz than now's */
void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store);
/* count-freeze: the level a save stores for a power held as level and form: beside watts set by this version, the step under
 * them by the power table, the bands' rows and Watt protection as they are now, step 1 where that can't be told */
uint8_t Pmr171EepromCal_StoreLevel(uint8_t level, uint16_t form);
void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own);
uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under);
/* watts-app, for the link. WattsHere: this board has the built-in table. LinkDw: KeyedDw's figure for hz in the mode now
 * and the most 20 W set would give there, under the hold and the watt protection, by the tables, 0.1 W (the peak in SSB and
 * AM); 0 not known. ChanByte: a channel's byte for dw and the level under it, 0 none. */
int Pmr171EepromCal_WattsHere(void);
void Pmr171EepromCal_LinkDw(uint32_t hz, uint16_t *drive, uint16_t *top);
uint8_t Pmr171EepromCal_ChanByte(uint16_t dw, uint8_t *level);
uint16_t Pmr171EepromCal_ChanDw(uint8_t byte);
int Pmr171EepromCal_FormLess(uint32_t hz, uint8_t level, uint16_t store);
/* A step is about to be set by the user, a program or a link (RadioManagement_SetPowerStep, the power key): steps from
 * now on. Never from RadioManagement_SetPowerLevel, which the protections, a tune and a band change call. */
void Pmr171EepromCal_StepForm(void);
/* tuner-floor: the watts (0.1 W) of the tuner's step floor at hz in the mode now, by the band's points; 0 none, or steps there */
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor);
/* watts-fix: the same for a step keyed as a tune's carrier, whatever the mode: a sweep's, an outside tuner's */
uint16_t Pmr171EepromCal_PwrWTune(uint32_t hz, uint8_t step);
/* watts-screen: what the power set gives at hz now, 0.1 W; *most 1: the band's most, under the figure set; 0 not known */
uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most);
extern uint8_t pmr171_pwr_by;               /* EEPROM_PMR171_PWR_BY, "Power set by": 0 watts, 1 steps. The screens and the knob only, no drive */
/* watts-screen: the TX power as the screens show it now: *dw the watts in use, *asked the figure a protection holds it
 * under, 0 none. WATTSET_SHOW_STEP: as a step (no watts known here, or a step set with "Power set by" on Steps) */
wattset_show_t Pmr171EepromCal_PwrShow(uint32_t hz, uint16_t *dw, uint16_t *asked);
/* full-power: what keeps the power on hz under what is set, now or, in receive, for the next key-up: an OPROTO_HELD_*, 0 nothing.
 * *deg_c: the PA's degrees when it is the heat, else 0. HeldWord: it in a word or two ("hot 52C"), NULL for nothing.
 * HeldStep: a step as that hold leaves it */
uint8_t Pmr171EepromCal_HeldBy(uint32_t hz, int8_t *deg_c);
const char *Pmr171EepromCal_HeldWord(char *out, size_t n);
uint8_t Pmr171EepromCal_HeldStep(uint8_t step);
/* full-power: a hold in watts, 0.1 W, as the step that gives no more on hz; 0 no watts known there */
uint8_t Pmr171EepromCal_DwStep(uint32_t hz, uint16_t dw);
/* watts-about: 1 when hz is inside a band the power table was measured on at this radio's power range (wattstab_measured),
 * 0 where the watts are worked out from another band or range, and the screens say "about". PwrRead: at the next key-up's frequency, split and XIT in it. No drive */
int Pmr171EepromCal_WattsRead(uint32_t hz);
int Pmr171EepromCal_PwrRead(void);
const char *Pmr171EepromCal_PwrText(char *out, size_t n);  /* its words on the TX band, NULL for a step */
int Pmr171EepromCal_ByWatts(uint32_t hz);   /* 1: the knob and the keys set watts at hz */
const char *Pmr171EepromCal_NoWatts(uint32_t hz);   /* why hz has no watts, NULL when it has */
/* The knob's figure |dir| stops up or down on the TX band; one that will be refused when only those are left; 0 none */
uint16_t Pmr171EepromCal_PwrNext(int dir);
uint16_t Pmr171EepromCal_StepWatts(uint32_t hz, pwrtab_kind_t kind, uint8_t step);     /* what a step gives, 0 not known */
/* A channel's power by the stops: watts its byte (0: step) on hz; the new byte, 0 as the VFO, 0xFF in steps here.
 * *under the step that goes beside it. ChanText: its words, NULL for a step. chip: its FM is the BK4819's
 * (Pmr171TxCarrier_NarrowFmByChip) */
uint8_t Pmr171EepromCal_ChanTurn(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, int delta, uint8_t *under);
const char *Pmr171EepromCal_ChanText(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, char *out, size_t n);
uint8_t Pmr171EepromCal_FreshW(uint16_t dw);    /* a new store starts at dw: the step beside it, 0 nothing set */
/* tune-outside: step's power as a tune's carrier at hz by the radio's own power table, 0.1 W, in steps too; 0 no points */
uint16_t Pmr171EepromCal_StepDw(uint32_t hz, uint8_t step);
uint16_t Pmr171EepromCal_SweepDw(uint32_t hz, uint8_t step);   /* sweep-fix: the step's CW watts for the SWR sweep, 0.1 W; 0 not known or a stray-signal range */
/* wspr-send-2: a beacon's own power, dw at most (0.1 W), whatever power is set. It stands beside the power set, which
 * nothing here changes or saves, so there is nothing to put back: SendEnd, a crash or a restart ends it.
 * SendGives: what a key-up at hz in the mode now gives, by the band's power table, else at the highest step read on a
 * watt meter that gives no more; under a hot PA's hold, that. 0: not known, and no beacon goes. No change.
 * SendStart: the same, and every key-up is at it from here to SendEnd (0: nothing started).
 * SendCut: 1 when the step cap would hold it lower. Main loop only. */
uint16_t Pmr171EepromCal_SendGives(uint32_t hz, uint16_t dw);
uint16_t Pmr171EepromCal_SendStart(uint32_t hz, uint16_t dw);
void Pmr171EepromCal_SendEnd(void);
int Pmr171EepromCal_SendCut(uint32_t hz, uint16_t dw, uint8_t cap);
/* tune-watts: the carrier for an outside tuner at dw (0.1 W), as a power set in watts gives it in CW: never over the power
 * set, Watt protection or a protection's step. It stands beside the power set too: nothing here changes or saves that.
 * OutGives: what it would give at hz, 0 where no watts table serves it; *held: what keeps it lower (tuner.h's TUN_OUT_*).
 * OutStart: TUNE's key-ups are it from here to OutEnd (0: nothing started); while keyed too, when RadioManagement_TuneMove
 * puts it on the air (tune-out-two). OutEnd: in receive. Main loop only. */
uint16_t Pmr171EepromCal_OutGives(uint32_t hz, uint16_t dw, uint8_t *held);
int Pmr171EepromCal_OutStart(uint32_t hz, uint16_t dw);
void Pmr171EepromCal_OutEnd(void);
/* pwr-watts: as Pmr171EepromCal_HfFactor, the factor for the key-up: with pmr171_pwr_w set, the band's
 * power table's drive for it (pwrtab_tx_factor), the mode from ts.dmod_mode; a band not measured, step. */
float Pmr171EepromCal_CarrierW(uint32_t hz);   /* tx-guards */
int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf);   /* cap: a lower step asked for, 0 none (review-66) */
/* review-66 note 6: 1 when the power in watts holds 0.1-0.9 W (only a restore can store it) and hz is on the
 * HF path that reads it: the key-up is refused, with a message naming the setting (fails safe: read as
 * steps, it would key at the hidden step, up to step 25). */
int Pmr171EepromCal_PwrWBad(uint32_t hz);   /* watts-power: 2, watts under 15 W for FM on 10 m (WATTSET_FM10_NOTE) */
/* review of 0c30e230 on #66, blocking 1: power in watts set, hz on the HF path and its band's power table refused
 * (pwrtab_tx_refused): its pwrtab_status_t (PWRTAB_FALLING, ...), and the key-up is refused naming the table; else 0 */
int Pmr171EepromCal_PwrTableBad(uint32_t hz);
/* fix-66-8: 1 when power in watts drives at hz (set, the HF path, the band's watts top not 0), else 0: the steps */
int Pmr171EepromCal_PwrWOn(uint32_t hz);
/* watts-power: 1 when that is by the built-in table: any figure from 0.1 W, no tuner's lowest step under it */
int Pmr171EepromCal_PwrWBuilt(uint32_t hz);
/* fix-66-8: the power in watts setting's help where watts mode isn't used on hz's band yet, else NULL */
const char *Pmr171EepromCal_PwrWNote(uint32_t hz);
/* pwr-hold-20: the power in watts setting's refusal over the hold (pwrtab_hold_refused), NULL when taken */
const char *Pmr171EepromCal_PwrWHoldRefused(uint16_t dw, char *buf, size_t n);
/* fix-66-4 (Q2): power in watts set and this band's table not measured: the step it keys at, else 0 */
uint8_t Pmr171EepromCal_PwrUnmeasuredStep(void);
/* pwr-watts: the direct-FM loop's target in watts from the last Pmr171EepromCal_TxFactor (pwrtab_loop_target_w) */
float Pmr171EepromCal_LoopTargetW(float step_w, float max_w);
/* fix-66-2: the direct-FM loop's cap step, pwrtab_loop_cap_step on the last drive worked out */
uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap);
/* pwr-watts-up-2: 1 when the loop's target is the table's watts (pwrtab_loop_fit): the loop reads meter-fit's watts */
int Pmr171EepromCal_LoopFit(void);
int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf);   /* vu-pra: 0 off the V/UHF path, -1 no row, 1 *pf */
/* power-steps-3: 1 when the power is steps 1-25: eepromcal_power_steps of the board's model, else the TX row's (a model not read too) */
int Pmr171EepromCal_PowerSteps(void);
/* power-steps: the step held to the stock's power range (eepromcal_hfp_step), the step itself when not loaded */
uint8_t Pmr171EepromCal_StepInEffect(uint8_t step, int fm);   /* steps-30-fix-3: held to the mode's top too */
/* steps-30-fix (L3): the step picker's top for the board, the stock's top in FM (eepromcal_step_top) */
uint8_t Pmr171EepromCal_StepTop(int fm);
uint8_t Pmr171EepromCal_StepStock(void);   /* steps-30-fix: the stock's top drive for the board (eepromcal_steps) */

void Pmr171EepromCal_Import(void);
/* import-boot: 1 gives id its default at a settings load; a defaults load reads the ids the import
 * wrote from the store while it holds the mark (marked), so the start that imports keeps them */
int Pmr171EepromCal_LoadDefault(uint16_t id, int load_default, int marked);
/* The stock's per-band trims and TX level (EEPROM_PMR171_FWD_TRIM, _SWR_TRIM,
 * _TX_LEVEL; descriptors in ui_configuration.c): written to the store once, by the
 * import above under the same setting, then loaded like any setting. Never
 * imported, the trims are x1 and the level unset. The level is held for the job
 * that drives TX (eepromcal_bias_dac); nothing here writes the DAC. */
extern eepromcal_bands_t pmr171_cal_bands; /* kept with its descriptors in ui_configuration.c */
/* The stock's band list for our region setting: none -> ALL, ITU 1 and 3 as
 * they are, ITU 2, Canada and US -> ITU 2. */
uint8_t Pmr171EepromCal_Plan(void);
/* The stock's band index for freq_hz on this board (unset model: the PMR-171). */
uint8_t Pmr171EepromCal_BandIndex(uint32_t freq_hz);
/* tx-vu-3: the band index the key-up's TX values come from (eepromcal_band_index_tx) */
uint8_t Pmr171EepromCal_TxBandIndex(uint32_t freq_hz, uint8_t *other);
/* tx-vu-4: the meter's forward trims at freq_hz (eepromcal_fwd_trims_tx): the drive's band, the other neighbour */
void Pmr171EepromCal_FwdTrimsTx(uint32_t freq_hz, uint16_t *drive, uint16_t *other);
/* tx-vu-4: the power factor after a move keyed to hz at our step: never above a key-up's there (eepromcal_hfp_move) */
float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t step, uint8_t cap, float keyed);
/* window-guard (drivewin.h): a supply read, keyed (10 mV): the factor to use instead of now, the one in use */
float Pmr171EepromCal_WindowRead(uint32_t hz, uint8_t step, uint8_t cap, uint32_t v10mv, float now);
uint8_t Pmr171EepromCal_WindowStep(uint8_t step);   /* the step in effect for step on the TX dial, for the screen */
int Pmr171EepromCal_WindowOn(void);     /* ten-window: 1 where the guard has a row for what the next key-up sends, XIT and split in it */
uint8_t Pmr171EepromCal_CouplingFactor(uint32_t tx_hz);   /* stock-cpl: the meter's factor at tx_hz, the chip's (50-150) or the default */
int Pmr171EepromCal_CouplingHeld(uint32_t freq_hz);   /* tx-vu-2: 1 when the chip gave the frequency's coupling factor at start-up (none from 60 MHz) */
int Pmr171EepromCal_BkCal(int32_t *c);  /* 0: the BK4819 calibration (id 546, 0.1 ppm) loaded, in range */
int Pmr171EepromCal_FmPaLevel(uint8_t band); /* txc-fm-digi: the band's FM PA level 0-7 (ids 521-523, 532-544), -1 not held */
int Pmr171EepromCal_IqTrim(void);       /* the unit's transmit I/Q trim (id 583), -127 to 128; 0 none, or not loaded */
extern volatile uint8_t pmr171_iq_trim_on; /* 1: a trim is in use, never which */
int Pmr171EepromCal_TxIf(uint32_t *hz); /* 0: the TX IF (ids 74, 73, Hz) loaded, 45-200 MHz (txif-import) */

#endif
