/* SPDX-License-Identifier: GPL-3.0-or-later
 * The stock's TX frequency set (key-up step 8) and its undo, from firmware/txcarrier,
 * sent to the Si5351, the BK4819 and the expanders (docs/reports/tx-carrier.md).
 * RadioManagement_SwitchTxRx calls these after every TX check has passed. */
#ifndef PMR171_TXCARRIER_GLUE_H
#define PMR171_TXCARRIER_GLUE_H
#include <stdint.h>

/* Non-zero while a value step 8 needs at hz in the current mode is not known (the
 * txc_refuse_t, or 0x100 with the board variant not read): the key-up is refused. */
unsigned Pmr171TxCarrier_Refused(uint32_t hz);
int      Pmr171TxCarrier_PathMoved(uint32_t hz);   /* fix-318-3: keyed, 1 when FM at hz takes the other path (direct or the IF) than the key-up's */
/* txif-import: 1 when a key-up at hz in the current mode uses the TX IF and the unit's is not loaded or
 * out of range (TXR_TX_IF_UNKNOWN); 0 otherwise. */
int      Pmr171TxCarrier_IfRefused(uint32_t hz);
/* spur-guard: 1 when hz, the frequency that would go out, is on 10 m or 6 m with the "10 m and 6 m TX" row off, or on 2 m (TXR_SPUR). */
int      Pmr171TxCarrier_SpurRefused(uint32_t hz);
extern uint8_t pmr171_spur_tx;             /* EEPROM_PMR171_SPUR_TX, that row: 1 allows it, 0 (the default) not */
int32_t  Pmr171TxCarrier_CwOffset(uint32_t hz);   /* bandpath-fix part 3: the CW carrier's offset from the dial */
int32_t  Pmr171TxCarrier_CwRxOffset(void);      /* fix-130-1: the receiver's CW offset from the dial (txc_cw_rx_offset) */
int32_t  Pmr171TxCarrier_CwShownOffset(void);   /* fix-130-1: the screen's CW offset from the dial, 0 (txc_cw_shown_offset) */
void     Pmr171TxCarrier_CwEnvelope(float *i, float *q, uint16_t n);
uint16_t Pmr171TxCarrier_LineOutReg(uint8_t txrx_mode, uint16_t lov);   /* fix-130-4: register 3, 0 in CW TX */
void     Pmr171TxCarrier_CwTx(float *i, float *q, uint16_t n, int signal_active, uint8_t dmod_mode, uint8_t digital_mode);   /* fix-130-2: TxProcessor_CW's block */   /* cw-fix: CW's envelope on 0 Hz (txc_cw_envelope) */
/* batch-12: which path makes FM at hz, a key-up now or the one going out: 1 the BK4819, about 15 W or more at any power
 * (the mic in narrow FM from the model's direct-FM edge, txsw_fm_hi_hz: 30 MHz on the PMR-171), 0 the IF path, which follows the drive. Narrow: a channel's narrow FM, any mode now */
int      Pmr171TxCarrier_FmByChip(uint32_t hz);
int      Pmr171TxCarrier_NarrowFmByChip(uint32_t hz);
int      Pmr171TxCarrier_FmIqRefused(uint32_t hz);   /* fix-318-4: 1 for FM on the IF path with the board's I/Q row not known (txc_fm_iq_unknown) */
uint8_t  Pmr171TxCarrier_VuNo(uint32_t hz);          /* vu-2m-numbers: 70 cm but FM, narrow, from the microphone: its txr_reason_t, 0 none */
int      Pmr171TxCarrier_FmHiRefused(uint32_t hz);   /* tx-vu: 1 for FM from the model's direct-FM edge (txsw_fm_hi_hz) with a BK4819 direct value not known */
/* Step 8 after the switch keyed an HF path (none otherwise): 0 done or not needed,
 * 1 refused or a write failed (the caller unkeys). */
int      Pmr171TxCarrier_Key(uint32_t hz);
int      Pmr171TxCarrier_TuneKeyUpOn(void);   /* pwr-watts: 1 while that key-up is under way (RadioManagement_Tuning) */
void     Pmr171TxCarrier_TuneKeyUp(int on);   /* tune-fm28: 1 over RadioManagement_Tune's key-up, then 0 */
int      Pmr171TxCarrier_TuneKeyingUp(void);  /* band-drive-3: 1 while that key-up runs */
/* The undo, only after a key-up: part 0 before the receive tune (the Si5351's receive
 * state), part 1 after it (the BK4819 receive-on, the exp 7 code). */
void     Pmr171TxCarrier_Unkey(int part);
/* vu-join: each main loop turn: a V/UHF unkey whose carrier-off write never went out is tried again, one round a turn, for
 * TXC_LEFT_MS.  0 nothing left, 1 being tried, 2 given up: the carrier may still be on. */
int      Pmr171TxCarrier_LeftTick(uint32_t now);
int      Pmr171TxCarrier_Faulted(void);          /* an unkey BK4819 write failed: no key-up until a restart */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
/* The bench image, each main loop turn: a V/UHF unkey whose BK4819 write never went out is tried again, one round a turn, for
 * VUB_LEFT_MS.  0 nothing left, 1 being tried, 2 given up: the carrier may still be on, and at what level is not known. */
int      Pmr171TxCarrier_LeftTick(uint32_t now);
#endif
/* keyed TX move: the frequency set again; 1 failed, and every move is refused until the unkey */
int      Pmr171TxCarrier_Move(uint32_t hz);
void     Pmr171TxCarrier_Curve(float *i, float *q, uint16_t n, float scale);   /* vu-2m-next: 2 m's drive curve undone, in the audio interrupt; nothing elsewhere */
int      Pmr171TxCarrier_CurveOn(void);
void     Pmr171TxCarrier_Reading(float fwd_w, float fit_w);   /* txc-fm-digi-2: a new forward W; keyed FM on the direct path, the power loop;
                                                                * pwr-watts-up-2: fit_w meter-fit's watts at x1, read with power in watts */
int      Pmr171TxCarrier_CwGap(void);            /* tx-guards */
/* vu-2m-drive: the I/Q factor on a V/UHF band that keys by the IF path (txc_vu_path): keyed, what its rule has it at; else where
 * a key-up at hz starts.  0: hz isn't on such a band; -1: its row waits on the bench, no drive; 1: *pf */
int      Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf);
int      Pmr171TxCarrier_VuLow(void);            /* vu-join: 1 keyed on V/UHF with no drive level that gives the band's least watts */
float    Pmr171TxCarrier_VuW(uint32_t hz, uint8_t step, int *raised);   /* vu-join: the watts a power step gives there, 0 where it isn't keyed */
float    Pmr171TxCarrier_FmLowW(void);           /* tx-guards */
int      Pmr171TxCarrier_CwSignal(void);         /* cw-meter: CW's last audio block had the carrier on (break-in time: 0) */
int      Pmr171TxCarrier_InvertSb(void);         /* keyed on a plain exciter: UHSDR's SSB sideband inverted */
int      Pmr171TxCarrier_MoveRefused(uint32_t hz); /* keyed: step 8 can't be set at hz, or a move failed */
void     Pmr171TxCarrier_Abort(void (*rx_tune)(void)); /* step 8 failed: undone, the receive tune, the switch */
extern volatile uint16_t pmr171_txc_fails;  /* writes that failed at key-up or unkey */
extern volatile uint16_t pmr171_txc_unkey_fails; /* unkey writes (BK4819, Si5351, exp 7) that never went out (the latch) */
#endif
