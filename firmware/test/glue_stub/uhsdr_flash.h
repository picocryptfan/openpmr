/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: the fork's misc/v_eprom/uhsdr_flash.h channel store and probe calls,
 * modelled by test/test_chan_glue.c. */
#include <stdint.h>
int Pmr171Flash_ChanProgram(uint32_t addr, const uint32_t* words);
int Pmr171Flash_ChanErase(uint32_t sector);
int Pmr171Flash_ChanReadable(uint32_t addr);
int Pmr171Flash_Readable(uint32_t addr, uint32_t len);
int Pmr171Flash_V1Setting(uint16_t id, uint16_t* value);
int Pmr171Flash_V1Key(uint8_t slot, uint8_t rec[48]);
