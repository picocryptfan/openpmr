/* SPDX-License-Identifier: GPL-3.0-or-later
 * The layout check's negative test (tools/build-uhsdr.sh firmware-pmr171-negtest): two
 * functions besides Flash_Erase use the HAL's flash erase, one by a direct call and one
 * with its code inlined (the HAL's state pFlash), and check 4 must name both. Never run. */
typedef struct { volatile unsigned Lock, ErrorCode; } flash_state_t;
flash_state_t pFlash;
__attribute__((noinline)) int HAL_FLASHEx_Erase(void *op, unsigned *err) { (void)op; pFlash.Lock = 1; *err = 0; return 0; }
int Rogue_Direct(void) { unsigned e; return HAL_FLASHEx_Erase(0, &e); }
int Rogue_Inline(void) { pFlash.ErrorCode = 0; pFlash.Lock = 1; return 0; }
int Flash_Erase(void) { unsigned e; return HAL_FLASHEx_Erase(0, &e); }
