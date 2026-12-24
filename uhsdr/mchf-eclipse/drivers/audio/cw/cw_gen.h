/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**                                                                                 **
**                               mcHF QRP Transceiver                              **
**                             K Atanassov - M0NKA 2014                            **
**                                                                                 **
**---------------------------------------------------------------------------------**
**                                                                                 **
**  File name:                                                                     **
**  Description:                                                                   **
**  Last Modified:                                                                 **
**  Licence:		GNU GPLv3                                                      **
************************************************************************************/
#ifndef __CW_GEN_H
#define __CW_GEN_H

#include "arm_math.h"

void    CwGen_Init(void);

void    CwGen_PrepareTx(void);
void    CwGen_SetSpeed(void);

bool    CwGen_Process( float32_t *i_buffer, float32_t *q_buffer, uint32_t size );

// As showed tests calling them (CwGen_DahIRQ & CwGen_DitIRQ) is matter only for Ultimatic mode.
// After change code to work in this mode w/o them, these extra dependencies with low-level layers could be removed.
void    CwGen_DahIRQ(void);
void    CwGen_DitIRQ(void);

uint8_t CwGen_CharacterIdFunc( uint32_t );
#ifdef PMR171_BOARD
void    CwGen_TxOff(void);          // TX goes off: what a cut text left in the keyer goes
/* fix-368-4: the end of an RTTY or PSK over, by the PTT handler */
typedef enum { CWGEN_OVER_NONE, CWGEN_OVER_RUNS, CWGEN_OVER_ENDS, CWGEN_OVER_SWITCH } cwgen_over_t;
void    CwGen_PaddleTap(bool dah_line);
void    CwGen_Over(cwgen_over_t at);
bool    CwGen_TypedBusy(void);
bool    CwGen_TypedNext(bool asked);
void    CwGen_AbortSending(void);   // flush the CW text and the digital modes' TX buffer
void    CwGen_DropKeys(void);       // page-roll: nothing latched, nothing under way
bool    CwGen_SenderBusy(void);     // a character sending or queued
/* cw-key-memory: what is keyed while TX comes up goes out late, not lost */
void    CwGen_KeyAsked(void);       // a key's press asked for TX (its interrupt)
bool    CwGen_Keep( float32_t *i_buffer, float32_t *q_buffer, uint32_t size );   // each audio block with no CW going out
bool    CwGen_ProcessTx( float32_t *i_buffer, float32_t *q_buffer, float32_t *side, uint32_t size );   // each one with
bool    CwGen_KeysKept(void);       // an element waits for TX
bool    CwGen_KeptMoved(void);      // the band or the VFO changed while it waited
void    CwGen_DropKept(void);       // a trip or a refusal: none of it is sent
void    CwGen_TxEnds(void);         // the switch to receive begins
#endif

#endif
