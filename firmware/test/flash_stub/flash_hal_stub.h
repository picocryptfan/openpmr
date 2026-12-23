/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the STM32H7 HAL pieces the fork's misc/v_eprom/uhsdr_flash.c
 * uses, for test/test_flash_store.c. The flash itself is modelled there. */
#ifndef FLASH_HAL_STUB_H
#define FLASH_HAL_STUB_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define __IO volatile
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;

#define FLASH_BANK1_BASE            0x08000000UL
#define FLASH_BANK2_BASE            0x08100000UL
#define FLASH_SECTOR_SIZE           0x20000UL
#define FLASH_BANK_1                1u
#define FLASH_BANK_2                2u
#define FLASH_TYPEERASE_SECTORS     0u
#define FLASH_TYPEPROGRAM_FLASHWORD 1u
#define VOLTAGE_RANGE_3             3u
#define FLASH_OPTCR_SWAP_BANK       0x80000000u

typedef struct { uint32_t TypeErase, Banks, Sector, NbSectors, VoltageRange; } FLASH_EraseInitTypeDef;
/* bank 2's status and clear registers: the ECC flags and their clear bits share positions */
#define FLASH_SR_SNECCERR           0x02000000u
#define FLASH_SR_DBECCERR           0x04000000u
#define FLASH_CCR_CLR_SNECCERR      0x02000000u
#define FLASH_CCR_CLR_DBECCERR      0x04000000u
#define FLASH_CR_LOCK               0x00000001u
/* the rest of SR2 (RM0433 FLASH_SR2), the clear bits again at the same places */
#define FLASH_SR_BSY                0x00000001u
#define FLASH_SR_WBNE               0x00000002u
#define FLASH_SR_QW                 0x00000004u
#define FLASH_CR_SER                0x00000004u   /* parity-fix-2's SER/SNB clear (RM0433 FLASH_CR2) */
#define FLASH_CR_SNB                0x00000700u
#define FLASH_SR_EOP                0x00010000u
#define FLASH_CCR_CLR_EOP           0x00010000u
#define FLASH_SR_WRPERR             0x00020000u
#define FLASH_SR_PGSERR             0x00040000u
#define FLASH_SR_STRBERR            0x00080000u
#define FLASH_SR_INCERR             0x00200000u
#define FLASH_SR_OPERR              0x00400000u
#define FLASH_SR_RDPERR             0x00800000u
#define FLASH_SR_RDSERR             0x01000000u
#define FLASH_SR_CRCRDERR           0x10000000u
#define HAL_FLASH_ERROR_PGS_BANK2   0x00002000u
typedef struct { uint32_t ErrorCode; } FLASH_ProcessTypeDef;
/* each read of SR2 by the store's wait: time passes, a running erase or program ends */
uint32_t stub_sr2_read(void);
uint32_t stub_tick(void);                      /* review-362 M3: ms, moved by each poll of a stuck bank */
#define PMR171_FLASH_TICK() stub_tick()
#define PMR171_FLASH_SR2() stub_sr2_read()
#define FLASH_CR_PG                 0x00000002u   /* store-16: PG2, FLASH_CR2 bit 1 (RM0433; the fork's stm32h743xx.h) */
uint32_t stub_cr2_read(void);
#define PMR171_FLASH_CR2() stub_cr2_read()
typedef struct { volatile uint32_t OPTCR, SR2, CCR2, CR1, CR2; } stub_flash_regs_t;
extern stub_flash_regs_t stub_flash_regs;
#define FLASH (&stub_flash_regs)

/* the Cortex-M7 core pieces of the channel store's probe (CMSIS core_cm7.h) */
#define SCB_CFSR_BUSFAULTSR_Msk     0x0000FF00u
#define SCB_CCR_BFHFNMIGN_Msk       0x00000100u
typedef struct { volatile uint32_t CFSR, CCR; } stub_scb_t;
extern stub_scb_t stub_scb;
#define SCB (&stub_scb)
/* the test models the registers' side effects at each barrier (stub_sync) */
extern int stub_faultmask;
void stub_sync(void);
/* the D-cache (CMSIS core_cm7.h): the test models the lines the guarded loads leave (store-15) */
#define __DCACHE_PRESENT 1U
void SCB_InvalidateDCache_by_Addr(uint32_t* addr, int32_t dsize);
void stub_dcache_loads(uint32_t addr, uint32_t nfw);
#define PMR171_DCACHE_LOADS(addr, nfw) stub_dcache_loads((addr), (nfw))
#define __DSB()               stub_sync()
#define __ISB()               stub_sync()
#define __disable_fault_irq() (stub_faultmask = 1, stub_sync())
#define __enable_fault_irq()  (stub_sync(), stub_faultmask = 0)

HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef* e, uint32_t* sectorError);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t typeProgram, uint32_t flashAddress, uint64_t dataAddress);
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Unlock_Bank2(void);

#include CONFIG_STORAGE_SRC                /* the fork's misc/config_storage.h: NB_OF_VAR */
#endif
