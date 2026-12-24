/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's usbd_audio_if.h for test_vox_glue: the VOX entries, and
 * the USB library's names the real usbd_audio_if.c uses.
 */
#ifndef VOXGLUE_STUB_USBD_AUDIO_IF_H
#define VOXGLUE_STUB_USBD_AUDIO_IF_H
#include <stdint.h>
uint32_t UsbdAudio_OutPackets(void);
uint8_t UsbdAudio_OutUp(void);
uint32_t UsbdAudio_OutInits(void);
void UsbdAudio_OutPeaks(uint32_t upto, int16_t *peak, uint32_t n);

typedef struct { uint8_t dev_state; } USBD_HandleTypeDef;
enum { USBD_STATE_DEFAULT = 1, USBD_STATE_CONFIGURED = 3 };
enum { USBD_OK = 0, USBD_FAIL = 2 };
enum { AUDIO_CMD_START = 1, AUDIO_CMD_PLAY, AUDIO_CMD_STOP, AUDIO_CMD_PAUSE };
#define AUDIO_OUT_PACKET 192u   /* 1 ms of 48 kHz stereo, 16 bit */
typedef struct {
    int8_t (*Init)(uint32_t freq, uint32_t vol, uint32_t options);
    int8_t (*DeInit)(uint32_t options);
    int8_t (*AudioCmd)(uint8_t *pbuf, uint32_t size, uint8_t cmd);
    int8_t (*VolumeCtl)(uint8_t vol);
    int8_t (*MuteCtl)(uint8_t cmd);
    int8_t (*PeriodicTC)(uint8_t cmd);
    int8_t (*GetState)(void);
    int8_t (*InVolumeCtl)(uint8_t vol);
} USBD_AUDIO_ItfTypeDef;
#endif
