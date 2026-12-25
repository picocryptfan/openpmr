/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The serial update's handoff (docs/serial-update.md §1): the app's update glue calls
   Pmr171Update_Handoff() after the confirm; it stops the app and starts the writer
   (drivers/pmr171/fwprog), carried in sectors 8-9 as pmr171_fwprog_blob. Nothing returns. */
#include "uhsdr_board.h"
#include "usbd_def.h"
#include "usbd_desc.h"
#include "usbd_composite.h"
#include "fw_handoff.h"
#include "serupd.h"
#include "pmr171_fault.h"
#include "pmr171_rfpath_glue.h"
#include "txswitch.h"
#include "fwrescue_pins.h"
#include "pmr171_rxlines_glue.h"
#include <stddef.h>
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;
extern const uint8_t pmr171_fwprog_blob[], pmr171_fwprog_blob_end[];

static fw_handoff_t blk;

static uint32_t crc32(const void *p, size_t n)   /* IEEE, as fw_crc32(0, ...) */
{
    const uint8_t *b = p;
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *b++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static void add(uint8_t type, uint8_t index, const uint8_t *p, uint16_t len)
{
    if (!p || !len || blk.n_desc >= FW_HANDOFF_DESC_MAX || blk.desc_used + len > FW_HANDOFF_DESC_BYTES) return;
    blk.desc[blk.n_desc] = (fw_handoff_desc_t){ type, index, blk.desc_used, len };
    memcpy(blk.desc_bytes + blk.desc_used, p, len);
    blk.desc_used += len;
    blk.n_desc++;
}

int Pmr171Update_HasWriter(void)
{
    const uint32_t n = (uint32_t)(pmr171_fwprog_blob_end - pmr171_fwprog_blob);
    return fw_writer_there((const uint32_t *)pmr171_fwprog_blob, n);   /* Pmr171Update_Handoff's own test; join-6: not its length alone */
}

/* The block's rest, then the writer. blk holds everything up to n_desc. rescue: the app has started nothing, so
   USB's descriptors come from their tables and there is no DMA or USB core to stop (their clocks are off). */
static void go(int rescue)
{
    USBD_HandleTypeDef *u = &hUsbDeviceFS;
    const USBD_DescriptorsTypeDef *ds = rescue ? &FS_Desc : u->pDesc;
    const USBD_ClassTypeDef *cl = rescue ? &USBD_COMP : u->pClass;
    uint16_t len = 0;
    uint32_t n = (uint32_t)(pmr171_fwprog_blob_end - pmr171_fwprog_blob), sp, pc;
    volatile uint32_t *itcm = (volatile uint32_t *)0x00000000u;

    /* the block, with the app's USB descriptors as the app answers them, while USB still runs */
    blk.magic = FW_HANDOFF_MAGIC;
    blk.version = FW_HANDOFF_VERSION;
    blk.size = sizeof blk;
    blk.core_hz = SystemCoreClock;
    blk.n_lo_lines = (uint8_t)fwr_lo_lines(rxl_row(Pmr171Fault_Board(PMR171_RFPATH_MODEL_DEFAULT), RXL_ANY_VARIANT), &blk);
    if (ds) {
        add(1, 0, ds->GetDeviceDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_LANGID_STR, ds->GetLangIDStrDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_MFC_STR, ds->GetManufacturerStrDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_PRODUCT_STR, ds->GetProductStrDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_SERIAL_STR, ds->GetSerialStrDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_CONFIG_STR, ds->GetConfigurationStrDescriptor(USBD_SPEED_FULL, &len), len);
        add(3, USBD_IDX_INTERFACE_STR, ds->GetInterfaceStrDescriptor(USBD_SPEED_FULL, &len), len);
    }
    if (cl && cl->GetFSConfigDescriptor)
        add(2, 0, cl->GetFSConfigDescriptor(&len), len);
    blk.crc = crc32(&blk, offsetof(fw_handoff_t, crc));
    if (!Pmr171Update_HasWriter()) return;         /* no writer in this image */

    /* interrupts off, every line disabled and its pending bit cleared, SysTick off */
    __disable_irq();
    for (unsigned i = 0; i < 8; i++) { NVIC->ICER[i] = 0xFFFFFFFFu; NVIC->ICPR[i] = 0xFFFFFFFFu; }
    SysTick->CTRL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
    Pmr171RxLines_Hold();                          /* no word goes out from here: the lines at rest, and the writer holds them */
    if (!rescue) {
    /* DMA stopped: audio, display, ADC */
    for (unsigned i = 0; i < 8; i++) {
        ((DMA_Stream_TypeDef *)((uint32_t)DMA1_Stream0 + 0x18u * i))->CR &= ~DMA_SxCR_EN;
        ((DMA_Stream_TypeDef *)((uint32_t)DMA2_Stream0 + 0x18u * i))->CR &= ~DMA_SxCR_EN;
        ((BDMA_Channel_TypeDef *)((uint32_t)BDMA_Channel0 + 0x14u * i))->CCR &= ~BDMA_CCR_EN;
    }
    for (unsigned i = 0; i < 16; i++) ((MDMA_Channel_TypeDef *)((uint32_t)MDMA_Channel0 + 0x40u * i))->CCR &= ~MDMA_CCR_EN;
    /* the app's USB device stopped and the pull-up dropped (registers only: HAL_Delay needs SysTick) */
    USB_OTG_FS->GAHBCFG &= ~USB_OTG_GAHBCFG_GINT;
    ((USB_OTG_DeviceTypeDef *)(USB2_OTG_FS_PERIPH_BASE + USB_OTG_DEVICE_BASE))->DCTL |= USB_OTG_DCTL_SDIS;
    }
    /* D-cache cleaned and off (the I-cache too: the writer runs from ITCM) */
    SCB_CleanDCache();
    SCB_DisableDCache();
    SCB_DisableICache();
    /* the copy (ITCM's 0 hidden from the compiler's null checks), the block, the jump */
    __asm__ volatile ("" : "+r"(itcm));
    for (uint32_t i = 0; i < (n + 3u) / 4u; i++) itcm[i] = ((const uint32_t *)pmr171_fwprog_blob)[i];
    memcpy((void *)FW_HANDOFF_ADDR, &blk, sizeof blk);
    __DSB();
    __ISB();
    SCB->VTOR = 0;
    __DSB();
    sp = itcm[0];
    pc = itcm[1];
    __asm__ volatile ("msr msp, %0\n\tbx %1" : : "r"(sp), "r"(pc) : "memory");
    for (;;) {}
}

void Pmr171Update_Handoff(const fw_handoff_t *h)
{
    memset(&blk, 0, sizeof blk);
    memcpy(&blk, h, offsetof(fw_handoff_t, n_desc));
    Pmr171Fault_StartsClear();                     /* an update is no failed start */
    go(0);
}

void Pmr171Rescue_Open(void)
{
    uint32_t w[PMR171_FAULT_WORDS];
    const uint8_t model = Pmr171Fault_Board(PMR171_RFPATH_MODEL_DEFAULT);   /* never seen since power-on: this build's board */
    Pmr171Fault_Words(w);
    memset(&blk, 0, sizeof blk);
    blk.n_rx_pins = (uint8_t)fwr_rx_pins(txsw_row(model, TXSW_ANY_VARIANT), &blk);
    for (unsigned i = 0; i < FW_HANDOFF_HB; i++) blk.hb[i] = ((const volatile uint32_t *)FW_HANDOFF_ADDR)[i];
    blk.link = FW_LINK_USB;
    blk.model = model;                             /* a file for another model is refused, as in the app */
    blk.openings = (uint8_t)Pmr171Fault_Openings();
    blk.floor_mv = (uint16_t)SU_FLOOR_MV;          /* the supply: the writer reads it itself */
    blk.rescue = 1;
    blk.fault_pc = w[1] == 0xFA17FA17u ? w[2] : 0u;
    go(1);
}
