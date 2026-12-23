/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fw_mark: which radio models an image is for, in the image itself: the vector table's word 7 (offset 0x1C). The chip
 * has no exception 7 and never reads it, the stock bootloader looks at word 0 only, and UPDATE_BEGIN's first 32 bytes
 * hold it. The word is "OPM" above a set of models, bit n the model id n (0-7, HELLO_ACK's: 6 is the PMR-171), so one
 * image can serve several. Any other word is no mark: the stock's (0) and our older releases'. Numbers only, with no
 * suffix: the start-up assembly includes this. */
#ifndef FW_MARK_H
#define FW_MARK_H
#define FW_MARK_OFFSET 28
#define FW_MARK_MAGIC  0x4D504F00
#define FW_MARK_PMR171 0x40
#endif
