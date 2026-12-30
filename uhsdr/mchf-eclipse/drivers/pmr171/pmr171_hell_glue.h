/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: Feld Hell's send (firmware/hell), TEXT_SEND target 5 and A-CALL's HELL. TX only: none of it is in the
 * receive-only image. Its receive is a decoder (pmr171_dec_glue.c). */
#ifndef PMR171_HELL_GLUE_H
#define PMR171_HELL_GLUE_H
#include <stdint.h>              /* no stdbool.h: UHSDR has its own bool */

#ifndef PMR171_RX_ONLY
struct oproto_msg;
_Bool Pmr171Hell_ModeOk(void);           /* Feld Hell picked, in USB or LSB */
int Pmr171Hell_Send(int port, uint8_t flags, const uint8_t *text, uint16_t len);   /* 0 or an OPE_ code; port -1 A-CALL's */
void Pmr171Hell_TextState(struct oproto_msg *a);
int Pmr171Hell_Poll(uint32_t now, struct oproto_msg *a);   /* the main loop; the port to push TEXT_STATE to, or -1 */
_Bool Pmr171Hell_TakeDrop(void);         /* a stop dropped a send since the last call */
void Pmr171Hell_PttPress(void);          /* the EXTI: the operator's PTT or key */
_Bool Pmr171Hell_Sending(void);          /* also in pmr171_pttstop_glue.h, with TxHz and PttStop */
_Bool Pmr171Hell_Keyed(void);            /* the send asked TX and holds it */
void Pmr171Hell_TxHz(uint16_t *from_hz, uint16_t *to_hz);
void Pmr171Hell_PttStop(void);
void Pmr171Hell_LinkGone(int port);
uint8_t Pmr171Hell_TxAudio(void);        /* the audio interrupt: 0 off, 1 silence, 2 the samples */
uint32_t Pmr171Hell_TxFill(float *out, uint32_t n);   /* the audio interrupt: 48 kHz samples, fewer at the end */
#endif
#endif
