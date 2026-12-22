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
#include "../cat/cat_driver.c"
#undef RadioManagement_Request_TxOnCat
void RadioManagement_Request_TxOnCat(void);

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
/* bye-simple (review-264 R3a): free bytes in cat_buffer */
uint32_t Ft817Cat_Room(void)
{
    return CAT_BUFFER_SIZE - 1u - CatDriver_InterfaceBufferHasData();
}
/* bye-simple (review-264b N1): one link's cut command goes: its bytes past its own last whole
 * 5-byte command, counted over that link's bytes alone (review-264d Low: 2 bytes of another link
 * ahead no longer cut a whole command). Whole commands and the other links' bytes stay, in order.
 * The main loop, as the driver that takes them. */
void Ft817Cat_DropPort(uint8_t port)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const int32_t used = (cat_head - cat_tail + CAT_BUFFER_SIZE) % CAT_BUFFER_SIZE;
    int32_t mine = 0;
    for (int32_t k = 0; k < used; k++)
        mine += ft817_tag[(cat_tail + k) % CAT_BUFFER_SIZE] == port;
    const int32_t keep = mine - mine % 5;
    int32_t w = cat_tail, seen = 0;
    for (int32_t k = 0; k < used; k++) {
        const int32_t r = (cat_tail + k) % CAT_BUFFER_SIZE;
        if (ft817_tag[r] == port && seen++ >= keep)
            continue;
        cat_buffer[w] = cat_buffer[r];
        ft817_tag[w] = ft817_tag[r];
        w = (w + 1) % CAT_BUFFER_SIZE;
    }
    cat_head = w;
    __set_PRIMASK(primask);
}
#endif
