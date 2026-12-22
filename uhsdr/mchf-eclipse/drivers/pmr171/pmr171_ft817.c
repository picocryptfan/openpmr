/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: UHSDR's FT-817 CAT driver (drivers/cat/cat_driver.c),
 * built unchanged beside the PMR-171 CAT glue (-DPMR171_CAT).  Both define the
 * cat_driver.h exports; here, and only in this file, the FT-817 driver's
 * clashing ones take the Ft817Cat_ prefix, so no upstream file is renamed or
 * changed.  The glue (pmr171_cat_glue.c) owns the CatDriver_* names, sends it
 * every USB packet that is not PMR-171 CAT, and runs its protocol loop.
 */
#define CatDriver_GetInterfaceState      Ft817Cat_GetInterfaceState
#define CatDriver_InterfaceBufferAddData Ft817Cat_InterfaceBufferAddData
#define CatDriver_HandleProtocol         Ft817Cat_HandleProtocol
#define CatDriver_CloneOutStart          Ft817Cat_CloneOutStart
#define CatDriver_CloneInStart           Ft817Cat_CloneInStart
#define CatDriver_CWKeyPressed           Ft817Cat_CWKeyPressed
#define CatDriver_CatPttActive           Ft817Cat_CatPttActive
/* Replies go to the link the FT-817 bytes came from (pmr171_cat_glue.h): the
 * real CDC and USB declarations first, then the names the driver uses. */
#include "usb_device.h"
#include "usbd_cdc_if.h"
#include "pmr171_cat_glue.h"
#define CDC_Transmit_FS                  Pmr171Cat_Ft817Send
#define hUsbDeviceFS                     pmr171_ft817_link
#ifdef PMR171_BOARD
/* the virtual RTS PTT reads RTS as the RTS rule keys it (pmr171_oproto_glue.h) */
#include "pmr171_oproto_glue.h"
#define cdcvcp_ctrllines                 (*Pmr171Oproto_RtsLines())
#endif
/* cat-ptt-unplug: the driver's key-up goes through this name, so the link of the command
 * that made it is noted (Ft817Cat_TxOnCat below). */
void Ft817Cat_TxOnCat(void);
#define RadioManagement_Request_TxOnCat  Ft817Cat_TxOnCat
#ifdef PMR171_BOARD
/* cat-ee-guard: the driver's "EEPROM write" (0xBC) above 0x7FFF writes config id
 * (addr & 0x7FFF) to the store, which holds the imported calibration (TX power per band,
 * SWR coupling, PA bias, id 435). Its one store write goes through this name, which writes
 * only ids on an allow-list, and the list is empty: addresses above 0x7FFF are UHSDR's own
 * addition, not the FT-817's (its image ends at 0x1925 here), and the PMR-171's settings
 * are set from its own menu. A refused write gives the driver's bad-address answer (one
 * 0x00 byte). Reads and the FT-817 image below 0x1925 are unchanged (test_catee_glue). */
uint16_t Ft817Cat_ConfigWrite(uint16_t id, uint16_t value);
#define ConfigStorage_WriteVariable Ft817Cat_ConfigWrite
#endif
#include "../cat/cat_driver.c"
#undef RadioManagement_Request_TxOnCat
void RadioManagement_Request_TxOnCat(void);
#ifdef PMR171_BOARD
#undef ConfigStorage_WriteVariable
uint16_t Ft817Cat_ConfigWrite(uint16_t id, uint16_t value)
{
    (void)id;
    (void)value;
    return HAL_ERROR;
}
#endif

/* cat-ptt-unplug: each byte in cat_buffer keeps the link it came on, and a key-up takes the
 * link of the last byte the driver took, the end of the command that keyed. A byte from
 * another link queued after that command doesn't move it, however late the driver's pass. */
static uint8_t ft817_tag[CAT_BUFFER_SIZE];
static uint8_t ft817_key_port;
int Ft817Cat_AddDataOn(uint8_t c, uint8_t port)
{
    /* the USB interrupt and the main loop (serial) both add: the tag and the byte go in as one,
     * and neither writer's cat_head is lost to the other */
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    ft817_tag[cat_head] = port;
    const int r = Ft817Cat_InterfaceBufferAddData(c);
    __set_PRIMASK(primask);
    return r;
}
void Ft817Cat_TxOnCat(void)
{
    /* the link of the command that keyed: a PTT-on while keyed doesn't move it, and a PTT-off
     * then a PTT-on in one pass of the driver's loop takes the PTT-on's (review-162) */
    if (!cat_driver.cat_ptt_active)
        ft817_key_port = ft817_tag[(cat_tail + CAT_BUFFER_SIZE - 1) % CAT_BUFFER_SIZE];
    RadioManagement_Request_TxOnCat();
}
uint8_t Ft817Cat_KeyPort(void)
{
    return ft817_key_port;
}
#ifdef PMR171_BOARD
/* clone mode takes raw bytes: the USB split leaves them all to this driver */
bool Ft817Cat_Cloning(void)
{
    return ft817.state == CAT_CLONEOUT || ft817.state == CAT_CLONEIN;
}
/* CatDriver_DropPtt (pmr171_cat_glue.h): this driver's PTT flag. */
void Ft817Cat_DropPtt(void)
{
    cat_driver.cat_ptt_active = false;
}
#endif
