/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-ptt-unplug: a CAT key-up carried by USB ends when the USB link goes (unplugged, or the
 * host suspends it), on both CAT paths, ours and the FT-817 driver's, and one carried by
 * Bluetooth ends on the module's DISCONNECT. glue_set_ptt, ft817_service, Pmr171Cat_BtGone,
 * cat_link_gone and cat_usb_service are taken from pmr171_cat_glue.c by the Makefile, as
 * written, with stubs for what they call. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_dispatch.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef enum { CAT_DISCONNECTED = 0, CAT_CONNECTED } CatInterfaceState;
static CatInterfaceState link_state = CAT_CONNECTED;
static CatInterfaceState CatDriver_GetInterfaceState(void) { return link_state; }

/* the glue's state, as in pmr171_cat_glue.c */
#define PMR171_RX_SIZE 512u
static volatile uint8_t rx_buf[PMR171_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;
static struct cat_ctx ctx;
static bool was_connected, cat_ptt_active;
static enum cat_iface cat_ptt_iface;
static volatile bool pmr_open;
static volatile uint8_t ft817_port = CAT_IF_USB;
static enum cat_iface ft817_ptt_iface;

/* the radio and the FT-817 driver */
static int tx_on, tx_off, presses;
static bool tx_disabled;
static void Pmr171Ptt_Press(void) { presses++; }
static bool RadioManagement_IsTxDisabled(void) { return tx_disabled; }
static void RadioManagement_Request_TxOnCat(void) { tx_on++; }
static void RadioManagement_Request_TxOff(void) { tx_off++; }
/* the driver's buffer, each byte with its link, as pmr171_ft817.c keeps them; its loop
 * takes whole 5-byte commands, and a PTT-on (08) keys with the link of its last byte */
/* The driver's own code, as pmr171_ft817.c builds it, cut out by the Makefile: its ring and
 * PTT flag (cat_driver.c), and the link tags and key-up note (pmr171_ft817.c). Only the
 * command loop, which needs the whole driver, is modelled (Ft817Cat_HandleProtocol below). */
#define __IO volatile
#define CAT_BUFFER_SIZE 256
static __IO uint8_t cat_buffer[CAT_BUFFER_SIZE];
static __IO int32_t cat_head, cat_tail;
typedef struct { bool cat_ptt_active; uint32_t lastbufferadd_time; } CatDriver;
static CatDriver cat_driver;
static struct { uint32_t sysclock; } ts;
static uint32_t irq_masked;
static uint32_t __get_PRIMASK(void) { return irq_masked; }
static void __disable_irq(void) { irq_masked = 1; }
static void __set_PRIMASK(uint32_t m) { irq_masked = m; }
#define CatDriver_InterfaceBufferAddData Ft817Cat_InterfaceBufferAddData
#define CatDriver_CatPttActive           Ft817Cat_CatPttActive
void Ft817Cat_TxOnCat(void);
#define RadioManagement_Request_TxOnCat  Ft817Cat_TxOnCat
#include FT817DRV
#undef RadioManagement_Request_TxOnCat
static uint8_t ft817_tag[CAT_BUFFER_SIZE];
static uint8_t ft817_key_port;
#include FT817TAG

/* the driver's command loop: whole 5-byte commands; PTT-on (08) and PTT-off (88) call
 * CatDriver_CatEnableTX as cat_driver.c's FT817_PTT_ON and FT817_PTT_OFF do */
static void Ft817Cat_HandleProtocol(void)
{
    uint8_t cmd[5];
    while (CatDriver_InterfaceBufferHasData() >= 5) {
        for (int k = 0; k < 5; k++)
            (void)cat_buffer_remove(&cmd[k]);
        if (cmd[4] == 0x08)
            CatDriver_CatEnableTX(true);
        else if (cmd[4] == 0x88)
            CatDriver_CatEnableTX(false);
    }
}

static int rx_calls, parser_inits;
void cat_parser_init(cat_parser_t *p) { (void)p; parser_inits++; }
void cat_rx(struct cat_ctx *c, enum cat_iface iface, const uint8_t *data, size_t len)
{
    (void)c; (void)iface; (void)data; (void)len;
    rx_calls++;
}
static void pmr_frame_poll(bool grew) { (void)grew; }

static void cat_link_gone(enum cat_iface i);
#include CATPTT

/* what CatDriver_CatPttActive() reads from the two CAT paths */
static bool cat_keyed(void) { return cat_ptt_active || Ft817Cat_CatPttActive(); }

static void reset(void)
{
    link_state = CAT_CONNECTED;
    cat_ptt_active = false;
    cat_driver.cat_ptt_active = false;
    cat_head = cat_tail = 0;
    ft817_port = CAT_IF_USB;
    tx_on = tx_off = presses = 0;
    cat_usb_service();                      /* connected, nothing keyed */
}

/* the FT-817 driver keys on a command whose bytes came on link i */
static void ft817_key(enum cat_iface i)
{
    static const uint8_t ptt_on[5] = { 0, 0, 0, 0, 0x08 };
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, ptt_on[k]);
    ft817_service();
}

/* a PMR-171 CAT frame keys on interface i */
static void cat_key(enum cat_iface i)
{
    ctx.active = i;
    glue_set_ptt(true);
}

int main(void)
{
    /* 1. our CAT keys on USB, the cable goes: released as a CAT unkey */
    reset();
    cat_key(CAT_IF_USB);
    CHECK(cat_keyed() && tx_on == 1);
    cat_usb_service();                      /* still connected: stays keyed */
    CHECK(cat_keyed() && tx_off == 0);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed());
    CHECK(tx_off == 1);
    cat_usb_service();                      /* still gone: once only */
    CHECK(tx_off == 1);
    /* the cable comes back: nothing keys again on its own */
    link_state = CAT_CONNECTED;
    cat_usb_service();
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1 && tx_off == 1);

    /* 2. the same through a suspend (dev_state leaves CONFIGURED: CAT_DISCONNECTED too) and a resume */
    reset();
    cat_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1);

    /* 3. the FT-817 driver keyed on USB: dropped, then TX off as its own unkey */
    reset();
    ft817_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1);      /* the driver's one key-up, none after */

    /* 4. both keyed on USB: both dropped */
    reset();
    cat_key(CAT_IF_USB);
    ft817_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off >= 1);

    /* 5. a disconnect with no CAT PTT changes nothing */
    reset();
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 0 && tx_on == 0);

    /* 6. a key-up from the serial port or Bluetooth stays when USB goes */
    reset();
    cat_key(CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    reset();
    cat_key(CAT_IF_BT);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    reset();
    ft817_key(CAT_IF_RS232);                /* the FT-817 driver keyed on the serial port */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8. another link's bytes after the key-up don't move it (review-162 finding 1) */
    reset();
    ft817_key(CAT_IF_USB);
    ft817_port = CAT_IF_RS232;              /* then a byte on the serial port */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    cat_key(CAT_IF_USB);
    ctx.active = CAT_IF_RS232;              /* then a frame on the serial port */
    ft817_port = CAT_IF_RS232;
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    ft817_key(CAT_IF_USB);
    ft817_port = CAT_IF_RS232;
    ft817_service();                        /* a later pass while keyed keeps the key-up's link */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    ft817_key(CAT_IF_RS232);
    ft817_port = CAT_IF_USB;                /* a serial key-up, then a byte on USB: it stays */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8b. a serial byte, or a whole serial command, queued between a USB PTT-on and the
     * driver's pass: the key-up keeps USB, and an unplug ends it */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0);
    (void)ft817_put(CAT_IF_RS232, 0x00);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0xE7 : 0);   /* a serial status read */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    /* and the other way: a serial PTT-on, then a USB byte before the pass, stays on an unplug */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0x08 : 0);
    (void)ft817_put(CAT_IF_USB, 0x00);
    ft817_service();
    CHECK(ft817_ptt_iface == CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8c. a USB PTT-on queued, USB gone before the driver's pass, then a serial byte makes
     * the driver's link the serial port and the pass keys from the USB bytes: the next pass
     * ends it (review-162 item 1) */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();                      /* the edge: nothing keyed yet */
    (void)ft817_put(CAT_IF_RS232, 0x00);
    CHECK(irq_masked == 0);                 /* the mask is put back */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    cat_usb_service();                      /* still gone */
    CHECK(!cat_keyed() && tx_off == 1);

    /* 8d. serial keyed; a serial PTT-off then a USB PTT-on in one pass: USB keyed it, and an
     * unplug ends it (review-162 item 2) */
    reset();
    ft817_key(CAT_IF_RS232);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0x88 : 0);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB && tx_on == 2);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 2);     /* the serial PTT-off's, then the drop's */
    /* a USB PTT-on while the serial key-up holds doesn't take it over: an unplug leaves it */
    reset();
    ft817_key(CAT_IF_RS232);
    ft817_key(CAT_IF_USB);
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 9. Bluetooth's DISCONNECT ends a Bluetooth key-up, as an unplug does a USB one */
    reset();
    cat_key(CAT_IF_BT);
    Pmr171Cat_BtGone();
    CHECK(!cat_keyed() && tx_off == 1);
    Pmr171Cat_BtGone();                     /* a second DISCONNECT changes nothing */
    CHECK(tx_off == 1 && tx_on == 1);
    /* and leaves USB and serial key-ups, on both paths, alone */
    reset();
    cat_key(CAT_IF_USB);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    cat_key(CAT_IF_RS232);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_USB);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_RS232);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_USB);                  /* a Bluetooth frame after a USB key-up: no move */
    ctx.active = CAT_IF_BT;
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);

    /* 7. a refused key-up (TX disabled) leaves nothing to drop */
    reset();
    tx_disabled = true;
    cat_key(CAT_IF_USB);
    tx_disabled = false;
    CHECK(!cat_keyed());
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(tx_off == 0);

    (void)rx_buf;
    printf("catptt glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
