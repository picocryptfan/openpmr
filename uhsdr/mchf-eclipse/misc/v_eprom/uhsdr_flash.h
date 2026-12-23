/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/**
  ******************************************************************************
  * @file    EEPROM_Emulation/inc/eeprom.h
  * @author  MCD Application Team
   * @version V1.0.0
  * @date    10-October-2011
  * @brief   This file contains all the functions prototypes for the EEPROM
  *          emulation firmware library.
  ******************************************************************************
  * @attention
  *
  * THE PRESENT FIRMWARE WHICH IS FOR GUIDANCE ONLY AIMS AT PROVIDING CUSTOMERS
  * WITH CODING INFORMATION REGARDING THEIR PRODUCTS IN ORDER FOR THEM TO SAVE
  * TIME. AS A RESULT, STMICROELECTRONICS SHALL NOT BE HELD LIABLE FOR ANY
  * DIRECT, INDIRECT OR CONSEQUENTIAL DAMAGES WITH RESPECT TO ANY CLAIMS ARISING
  * FROM THE CONTENT OF SUCH FIRMWARE AND/OR THE USE MADE BY CUSTOMERS OF THE
  * CODING INFORMATION CONTAINED HEREIN IN CONNECTION WITH THEIR PRODUCTS.
  *
  * <h2><center>&copy; COPYRIGHT 2011 STMicroelectronics</center></h2>
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __UHSDR_FLASH_H
#define __UHSDR_FLASH_H

/* Exported constants --------------------------------------------------------*/
#if defined(STM32F4) || defined(STM32F7)
    /* Define the size of the sectors to be used */
    #define PAGE_SIZE               ((uint32_t)0x4000)  /* Page size = 16KByte */


    /* EEPROM start address in Flash */
    #define EEPROM_START_ADDRESS  ((uint32_t)0x08008000) /* EEPROM emulation start address:
                                                            from sector2 : after 32KByte of used
                                                            Flash memory */
    #define PAGE0_ID               FLASH_SECTOR_2
    #define PAGE1_ID               FLASH_SECTOR_3
#elif defined(STM32H7) && defined(PMR171_BOARD)
    /* PMR-171: sector 0 is the stock bootloader, 1-9 this firmware, 10-13 free,
     * 14-15 the unit's own config and calibration. The store uses sectors 10 and 11
     * (12-13 stay spare). Sector ids here count across both banks (0-15);
     * Flash_Erase maps them to bank and sector. */
    #define PAGE_SIZE               ((uint32_t)0x20000)  /* Page size = 128KByte */
    #define EEPROM_START_ADDRESS    ((uint32_t)0x08140000) /* sector 10 = bank 2 sector 2 */
    #define PAGE0_ID                10
    #define PAGE1_ID                11
    /* the only flash the firmware may ever erase or program: sectors 10-13,
     * pmr171_flash_guard.h */
    /* the stock bootloader is sector 0 only */
    #define BOOTLOADER_SCAN_END     ((uint32_t)0x08020000)
#elif defined(STM32H7)
    /* Define the size of the sectors to be used */
    #define PAGE_SIZE               (uint32_t)0x20000  /* Page size = 128KByte */
    /* EEPROM start address in Flash */
    #define EEPROM_START_ADDRESS  ((uint32_t)0x08020000) /* EEPROM emulation start address:
                                                            from sector1 : after 128KByte of used
                                                            Flash memory */
    #define PAGE0_ID               FLASH_SECTOR_1
    #define PAGE1_ID               FLASH_SECTOR_2
#endif

#if defined(PMR171_BOARD) && !defined(STM32H7)
    #error "PMR171_BOARD needs an STM32H7 build"
#endif

/* bootloader version strings are searched for below this address */
#ifndef BOOTLOADER_SCAN_END
    #define BOOTLOADER_SCAN_END     EEPROM_START_ADDRESS
#endif


uint16_t Flash_Init();
uint16_t Flash_ReadVariable(uint16_t addr, uint16_t* value);
uint16_t Flash_WriteVariable(uint16_t addr, uint16_t value);
uint16_t Flash_UpdateVariable(uint16_t addr, uint16_t value);
#if defined(PMR171_BOARD)
/* the channel store's writers, sectors 12-13 only: 0 ok, -1 refused or failed */
int Pmr171Flash_ChanProgram(uint32_t addr, const uint32_t* words);   /* one 32-byte flash word */
int Pmr171Flash_ChanErase(uint32_t sector);
uint32_t Pmr171Flash_FreeSlots(void);   /* pf2-fix: free variable slots in the settings page; 0 no valid page */
void Pmr171Flash_CountBegin(void);       /* store-autosave: Flash_UpdateVariable counts what differs, writes nothing */
uint32_t Pmr171Flash_CountEnd(void);     /* ends the count; returns the values that would have been written */
/* store-autosave: one autosave. With fewer than `near` free slots, count() runs once in count mode,
 * and the save is skipped when what it would write plus PMR171_AUTOSAVE_MARGIN doesn't fit; else
 * save() runs (0 ok). The values index the autosave's counters. */
#define PMR171_AUTOSAVE_MARGIN 16u   /* slots: a value that moves between the count and the save */
typedef enum { PMR171_AUTOSAVE_OK = 0, PMR171_AUTOSAVE_FAILED = 1, PMR171_AUTOSAVE_SKIPPED = 2 } pmr171_autosave_t;
pmr171_autosave_t Pmr171Flash_AutoSave(uint32_t near, uint16_t (*count)(void), uint16_t (*save)(void));
int Pmr171Flash_SaveTurns(uint16_t (*count)(void));   /* page-roll: 1: the save count() counts won't fit: it erases */
int Pmr171Flash_StartFull(void);   /* page-roll: at a start: 1: the page has too few free slots left for the day */
int Pmr171Flash_StartTurn(void);   /* and turns it over: 1 done */
int Pmr171Flash_StartLeft(void);   /* before the store's init: 1: a turn-over was cut short, the init finishes it (an erase) */
int Pmr171Flash_StartKept(void);   /* after a failed init or turn-over: 1: a page with the settings still reads */
uint32_t Pmr171Flash_Erases(void);   /* erases since the start, sectors 10-13: each held the main loop */
int Pmr171Flash_ChanReadable(uint32_t addr);   /* 1: the flash word reads without a bus fault or double ECC error */
int Pmr171Flash_Readable(uint32_t addr, uint32_t len);   /* 1: every flash word in sectors 10-14 reads; read only */
/* Key slots 0-3, a 48-byte record each (firmware/keyslot): Get 1 present, 0 empty,
 * -1 bad slot or no store; Put (rec NULL or rec[0] 0: clear) 0 or -1. */
int Pmr171Flash_KeyGet(uint8_t slot, uint8_t rec[48]);
int Pmr171Flash_KeyPut(uint8_t slot, const uint8_t rec[48]);
uint32_t Pmr171Flash_EccCount(void);           /* bank-2 ECC flags found and cleared */
/* diag-link, DIAG section 2, read only: [0]-[3] pmr171_store_state; [4] page 0's state, page 1's << 8 (0 erased,
 * 1 other, 2 receiving, 3 received, 4 valid), the page in use << 16 (0xFF none); [5] variable slots used in it,
 * all it has << 16; [6] the ECC count. */
#define PMR171_STORE_DIAG_WORDS 7u
void Pmr171Flash_StoreDiag(uint32_t w[PMR171_STORE_DIAG_WORDS]);
/* diag-link: one flash word of any sector, 0-15, under the store's guard: 1 read, 0 not (read only) */
int Pmr171Flash_HashRead(uint32_t addr, uint32_t out[8]);
/* programs and erases of a sector issued since the start; 0 for any but 10-13, the only ones written */
uint32_t Pmr171Flash_Writes(uint32_t sector);
#endif

#endif /* __UHSDR_FLASH_H */

/******************* (C) COPYRIGHT 2011 STMicroelectronics *****END OF FILE****/
