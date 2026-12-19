/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the voice keyer's TX glue (pmr171_keyer_glue.c): a clip keyed through the same TX
 * request and TX check as the mic, CAT TX and FT8.
 */
#ifndef PMR171_KEYER_GLUE_H
#define PMR171_KEYER_GLUE_H
#include <stdint.h>

/* The RAM clip area (no storage yet): 16,000 B, 4 s of 8 kHz 4-bit ADPCM, lost at power-off. */
#ifndef PMR171_KEYER_BYTES
#define PMR171_KEYER_BYTES  16000u
#endif
#define PMR171_KEYER_KEY_MS 1000u   /* TX not on this long after the request: refused (as APRS) */
/* 8 kHz silent samples read after a clip before its unkey (20 ms): the interpolator's 0.6 ms delay
 * and the audio blocks in flight go out first */
#define PMR171_KEYER_TAIL   160u
#define PMR171_KEYER_GAIN   1.0f    /* a clip sample's TX level: int16 units, as the mic at gain 1 */

/* Why the last send or loop was refused (PMR171_KEYER_R_POLICY: Pmr171Keyer_RefusedTxp has the policy's reason) */
enum {
    PMR171_KEYER_R_NONE = 0,
    PMR171_KEYER_R_MODE,        /* not SSB, AM or FM */
    PMR171_KEYER_R_POLICY,      /* the TX check: TX lock, the TX range, the region, the bound, receive only */
    PMR171_KEYER_R_DISABLED,    /* UHSDR's TX disable */
    PMR171_KEYER_R_BUSY,        /* another source holds or asks for TX, a key or the PTT is down, MUSIC won't end */
    PMR171_KEYER_R_NO_TX,       /* the request gone with no TX: the key-up refused it (a protection) */
    PMR171_KEYER_R_DROPPED,     /* TX dropped while keyed by a protection (the TX timer has its own stop) */
    PMR171_KEYER_R_PROTECT      /* the protection refuses the key-up: Pmr171Keyer_RefusedTxpr has its reason */
};

void Pmr171Keyer_Init(void);    /* empty slots, idle; never keys */
/* A stand-in for recording until audio-rec: replaces slot's clip with n 8 kHz samples. */
int  Pmr171Keyer_Fill(unsigned slot, const int16_t *pcm, uint32_t n);
int  Pmr171Keyer_Send(unsigned slot, unsigned loop);   /* keyer_send's results (keyer.h) */
void Pmr171Keyer_Stop(void);    /* a stop from the app: as a panel key */
void Pmr171Keyer_PttPress(void);/* any PTT source (Pmr171Ptt_Press), interrupts too: the next tick stops the send */
void Pmr171Keyer_Tick(void);    /* the main loop: stop causes, the key-up's outcome, the clip's end, a loop's gap */
int  Pmr171Keyer_Holding(void); /* 1 from a granted key-up to its unkey: the PTT handler holds TX on */
uint8_t Pmr171Keyer_State(void);     /* enum keyer_state */
uint8_t Pmr171Keyer_Why(void);       /* enum keyer_why of the last stop */
uint8_t Pmr171Keyer_Refused(void);   /* PMR171_KEYER_R_* of the last refusal */
uint8_t Pmr171Keyer_RefusedTxp(void);/* txp_result_t when PMR171_KEYER_R_POLICY */
uint8_t Pmr171Keyer_RefusedTxpr(void);/* txpr_reason_t when PMR171_KEYER_R_PROTECT */
/* The TX processor, after the mic's fill: while a clip is keyed its samples replace the mic's
 * (silence from the key-up until TX is on and from the end until TX is off). 1: replaced. */
int  Pmr171Keyer_TxAudio(float *a, uint16_t n);

#endif
