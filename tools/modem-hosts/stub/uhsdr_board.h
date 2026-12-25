/* SPDX-License-Identifier: GPL-3.0-or-later
 * What rtty.c, psk.c, softdds.c and the FreeDV filter ask of the rest of the radio, for tools/modem-hosts/send.c. build.sh
 * makes every other header they include empty. */
#ifndef MODEM_HOSTS_BOARD_H
#define MODEM_HOSTS_BOARD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
typedef float float32_t;
typedef struct { uint16_t numTaps; float32_t *pState; const float32_t *pCoeffs; } arm_fir_instance_f32;
typedef struct { uint8_t M; uint16_t numTaps; const float32_t *pCoeffs; float32_t *pState; } arm_fir_decimate_instance_f32;
typedef struct { uint8_t L; uint16_t phaseLength; const float32_t *pCoeffs; float32_t *pState; } arm_fir_interpolate_instance_f32;
typedef struct { uint16_t numStages; float32_t *pState, *pkCoeffs, *pvCoeffs; } arm_iir_lattice_instance_f32;
typedef struct { uint32_t numStages; float32_t *pState; const float32_t *pCoeffs; } arm_biquad_casd_df1_inst_f32;
struct send_ts { bool digi_lsb, tx_stop_req; };
extern struct send_ts ts;
enum { CW, RTTY, BPSK };
enum { KBDRX_RTTY = 2, KBDRX_PSK };
uint8_t DigiModes_TxBufferHasDataFor(int mode);
bool DigiModes_TxBufferHasData(void);
bool DigiModes_TxBufferRemove(uint8_t *c, int mode);
void RadioManagement_Request_TxOff(void);
__attribute__((unused)) static void UiDriver_TextMsgPutChar(char c) { (void)c; }
__attribute__((unused)) static void Pmr171KbdRx_Char(int d, char c) { (void)d; (void)c; }
#endif
