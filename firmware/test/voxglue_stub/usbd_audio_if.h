/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's usbd_audio_if.h for test_vox_glue: the VOX entries.
 */
#ifndef VOXGLUE_STUB_USBD_AUDIO_IF_H
#define VOXGLUE_STUB_USBD_AUDIO_IF_H
#include <stdint.h>
uint32_t UsbdAudio_OutPackets(void);
uint8_t UsbdAudio_OutUp(void);
uint16_t UsbdAudio_OutRecent(int16_t *dst, uint16_t n);
#endif
