/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the voice keyer's TX glue (pmr171_keyer_glue.c): a clip keyed through the same TX
 * request and TX check as the mic, CAT TX and FT8.
 */
#ifndef PMR171_KEYER_GLUE_H
#define PMR171_KEYER_GLUE_H
#include <stdint.h>

/* The RAM clip area (no storage yet), shared by the 4 slots: 122,880 B, the whole `keyerclip`
 * region in DTCM (arm-gcc-link_h7_pmr171.ld), 30.72 s of 8 kHz 4-bit ADPCM (4000 B/s), lost at
 * power-off. A multiple of 4: Pmr171Keyer_Init clears it a word at a time. */
#ifndef PMR171_KEYER_BYTES
#define PMR171_KEYER_BYTES  122880u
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
    PMR171_KEYER_R_BUSY,        /* another source holds or asks for TX, a key or the PTT is down, MUSIC won't end, a power-off */
    PMR171_KEYER_R_NO_TX,       /* the request gone with no TX: the key-up refused it (a protection) */
    PMR171_KEYER_R_DROPPED,     /* TX dropped while keyed by a protection (the TX timer has its own stop) */
    PMR171_KEYER_R_PROTECT,     /* the protection refuses the key-up: Pmr171Keyer_RefusedTxpr has its reason */
    PMR171_KEYER_R_MOVED        /* the frequency, band or mode changed since the send: the send or loop ends */
};

void Pmr171Keyer_Init(void);    /* empty slots, idle; never keys */
/* Replaces slot's clip with n 8 kHz samples at once (the host tests). */
int  Pmr171Keyer_Fill(unsigned slot, const int16_t *pcm, uint32_t n);
int  Pmr171Keyer_Send(unsigned slot, unsigned loop);   /* keyer_send's results (keyer.h) */
void Pmr171Keyer_Stop(void);    /* the KEYER screen: its stop key, or left */
void Pmr171Keyer_LinkStop(void);        /* the app's PTT off or its stop of a send: ends a send or a loop, whoever started it */
void Pmr171Keyer_LinkGone(int port);    /* port's session or control ended: what its KEY started ends */
void Pmr171Keyer_PttPress(void);/* any PTT source (Pmr171Ptt_Press), interrupts too: the next tick stops the send */
void Pmr171Keyer_Tick(void);    /* the main loop: stop causes, the key-up's outcome, the clip's end, a loop's gap */
int  Pmr171Keyer_Sound(void);   /* a clip has the TX sound, from before its key-up to its end */
int  Pmr171Keyer_Holding(void); /* 1 from a granted key-up to its unkey: the PTT handler holds TX on */
uint8_t Pmr171Keyer_State(void);     /* enum keyer_state */
uint8_t Pmr171Keyer_Why(void);       /* enum keyer_why of the last stop */
uint8_t Pmr171Keyer_Refused(void);   /* PMR171_KEYER_R_* of the last refusal */
uint8_t Pmr171Keyer_RefusedTxp(void);/* txp_result_t when PMR171_KEYER_R_POLICY */
uint8_t Pmr171Keyer_RefusedTxpr(void);/* txpr_reason_t when PMR171_KEYER_R_PROTECT */
/* The TX processor, after the mic's fill: while a clip is keyed its samples replace the mic's
 * (silence from the key-up until TX is on and from the end until TX is off). 1: replaced. */
int  Pmr171Keyer_TxAudio(float *a, uint16_t n);

/* Recording received audio into a slot (audio-rec), from code only; RAM only, never keys. */
enum {
    PMR171_KEYER_REC_NONE = 0,
    PMR171_KEYER_REC_STOP,      /* Pmr171Keyer_RecStop */
    PMR171_KEYER_REC_FULL,      /* the clip area full: the slot's cap */
    PMR171_KEYER_REC_TX         /* TX keyed or asked for */
};
#define PMR171_KEYER_REC_MIN_S 1u      /* the least room a recording starts with, seconds */
/* Starts replacing slot's clip with the received audio: KEYER_EBUSY while keyed, asked for,
 * sending or recording; KEYER_EROOM when Pmr171Keyer_RecRoom(slot) is under PMR171_KEYER_REC_MIN_S
 * (nothing changes: the slot's old clip stays); KEYER_EBAD for a bad slot (and in the receive-only
 * image). */
int  Pmr171Keyer_RecStart(unsigned slot);
/* 8 kHz samples a recording into slot can hold: the free room plus the slot's own clip, which a
 * recording replaces (0 for a bad slot and in the receive-only image). */
uint32_t Pmr171Keyer_RecRoom(unsigned slot);
uint32_t Pmr171Keyer_RecStop(void);    /* ends a recording: the slot's samples */
int  Pmr171Keyer_Recording(void);      /* 1 while the slot is being written: no send, no fill */
uint8_t Pmr171Keyer_RecWhy(void);      /* PMR171_KEYER_REC_* of the last end */
uint32_t Pmr171Keyer_RecLost(void);    /* 8 kHz samples lost to a full ring (a stalled main loop) */
/* The RX audio's tap (audio interrupt), 48 kHz, a copy only: muted blocks are recorded as silence,
 * gain scales to int16 units (the line out's level). Does nothing unless recording. */
void Pmr171Keyer_RxAudio(const float *a, uint16_t n, int muted, float gain);
/* keyer-ui: each slot's source (keyerapp.h enum ka_src); a clip recorded from received audio is listen-only:
 * Pmr171Keyer_Send refuses it with PMR171_KEYER_ELISTEN (the owner, 19 Dec 2026) */
enum { PMR171_KEYER_SRC_NONE = 0, PMR171_KEYER_SRC_RX, PMR171_KEYER_SRC_OTHER };
#define PMR171_KEYER_ELISTEN    (-7)
#define PMR171_KEYER_SETTLE_MS  500u   /* after an unkey, the dial may show the TX frequency this long (split) */
uint8_t  Pmr171Keyer_Src(unsigned slot);
uint32_t Pmr171Keyer_Ms(unsigned slot);
void     Pmr171Keyer_LoopSet(unsigned sends, uint32_t gap_ms);   /* clamped as keyer_loop_set */
unsigned Pmr171Keyer_Sends(void);      /* key-ups granted in this send or loop */
/* PLAY: a slot to the speaker, never keyed; refused in TX, while sending or recording. Stops on TX. */
int  Pmr171Keyer_Play(unsigned slot);
void Pmr171Keyer_PlayStop(void);
int  Pmr171Keyer_Playing(void);
/* the receive path, after the recorder's tap: while PLAY runs, the clip replaces the speaker's audio (1) */
int  Pmr171Keyer_SpkAudio(float *a, uint16_t n, float gain);

#endif
