/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-ptt-unplug: a CAT key-up carried by USB ends when the USB link goes (unplugged, or the
 * host suspends it), on both CAT paths, ours and the FT-817 driver's, and one carried by
 * Bluetooth ends on the module's DISCONNECT. cat-unkey: a USB key-up ends when DTR falls after
 * the bytes that asked for it (the program closed the port), not when DTR is low all along. glue_set_ptt, ft817_service, Pmr171Cat_BtGone,
 * cat_link_gone, cat_usb_service, pmr_ring_put, Pmr171Cat_UsbLines, cat_fall_take and cat_dtr_gone are taken from pmr171_cat_glue.c by the Makefile, as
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
static volatile uint32_t rx_in_v;
/* Aram's note 3 on #216: a USB packet can land at any read of rx_in; armed, the next read
 * runs it there, or, with the interrupt masked, when the mask lifts (__set_PRIMASK) */
static volatile uint32_t *rx_in_at(void);
#define rx_in (*rx_in_at())
static uint32_t rx_out;
static volatile uint32_t cat_fall_at;
static volatile bool cat_fell;
static volatile bool usb_dtr;
static uint32_t cat_ptt_at;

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
static struct { uint32_t sysclock; uint8_t dmod_mode; } ts;
#define DEMOD_CW 2
static uint32_t irq_masked;
static uint32_t __get_PRIMASK(void) { return irq_masked; }
static void __disable_irq(void) { irq_masked = 1; }
static int race_armed, race_pend, in_isr;
static void usb_bytes(const char *s, int n);
static void race_fire(void)
{
    race_armed = race_pend = 0;
    in_isr = 1;
    usb_bytes("\x01\x02\x03", 3);       /* a packet of a program on the new connection */
    in_isr = 0;
}
static void __set_PRIMASK(uint32_t m) { irq_masked = m; if (!m && race_pend) race_fire(); }
static volatile uint32_t *rx_in_at(void)
{
    if (race_armed && !in_isr) {
        if (irq_masked)
            race_pend = 1;
        else
            race_fire();
    }
    return &rx_in_v;
}
#define CatDriver_InterfaceBufferAddData Ft817Cat_InterfaceBufferAddData
#define CatDriver_CatPttActive           Ft817Cat_CatPttActive
void Ft817Cat_TxOnCat(void);
#define RadioManagement_Request_TxOnCat  Ft817Cat_TxOnCat
#include FT817DRV
#undef RadioManagement_Request_TxOnCat
static uint8_t ft817_tag[CAT_BUFFER_SIZE];
static uint8_t ft817_key_port;
static volatile uint32_t ft817_put_n;
static volatile uint32_t ft817_fall_n;
static volatile bool ft817_fell;
static uint32_t ft817_key_at;
static bool ft817_key_rts;
static bool rts_keyed;                      /* the RTS rule's answer, as the driver reads it */
static bool CatDriver_PTTKeyPressed(void) { return rts_keyed; }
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
static void glue_set_ptt(bool tx);
void cat_parser_init(cat_parser_t *p) { (void)p; parser_inits++; }
/* firmware/cat's parser, modelled: a byte EE is a whole PTT-on frame */
void cat_rx(struct cat_ctx *c, enum cat_iface iface, const uint8_t *data, size_t len)
{
    rx_calls++;
    for (size_t k = 0; k < len; k++)
        if (data[k] == 0xEE) {
            c->active = iface;
            glue_set_ptt(true);
        }
}
static void pmr_frame_poll(bool grew) { (void)grew; }

static void cat_link_gone(enum cat_iface i);
static void cat_dtr_gone(bool ft817);
#include CATPTT

/* bytes of a USB packet for our CAT's ring, as Pmr171Cat_UsbReceive puts them */
static void usb_bytes(const char *s, int n)
{
    for (int k = 0; k < n; k++)
        (void)pmr_ring_put((uint8_t)s[k]);
}

/* an FT-817 PTT-on queued from link i, the driver's pass not yet run */
static void ft817_queue(enum cat_iface i)
{
    static const uint8_t ptt_on[5] = { 0, 0, 0, 0, 0x08 };
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, ptt_on[k]);
}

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
    cat_fell = ft817_fell = false;
    usb_dtr = false;
    rts_keyed = false;
    ts.dmod_mode = 0;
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

    /* 10. cat-unkey: the program closes the port (DTR falls) while our CAT holds its USB key-up */
    reset();
    Pmr171Cat_UsbLines(3);                  /* opened: DTR and RTS up */
    usb_bytes("\x01\xEE\x02", 3);
    cat_usb_service();
    CHECK(cat_ptt_active && tx_on == 1);
    Pmr171Cat_UsbLines(2);                  /* DTR falls */
    CHECK(cat_ptt_active);                  /* the main loop's pass ends it, not the interrupt */
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_off == 1);
    cat_usb_service();
    CHECK(tx_off == 1);                     /* once */
    /* 10b. the same for the FT-817 driver's USB key-up */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_key(CAT_IF_USB);
    CHECK(Ft817Cat_CatPttActive() && tx_on == 1);
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    cat_usb_service();
    CHECK(tx_off == 1);
    /* 10c. the key-up's bytes came before the fall, the driver's pass after: ended in that pass */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_on == 1 && tx_off == 1);
    /* 10d. ours: a PTT-on, the fall, then more bytes, all in one pass: the chunk ends at the
     * fall, so the PTT-on is known to be before it */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\xEE", 2);
    Pmr171Cat_UsbLines(0);
    usb_bytes("\x03\x04", 2);
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_on == 1 && tx_off == 1);

    /* 10e. keyed, the program closes (fall), the next opens and asks for PTT again before the
     * pass: its request is after the fall, so both paths stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    Pmr171Cat_UsbLines(0);
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_queue(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    cat_usb_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 11. DTR held low the whole time (no edge): both paths key and stay keyed */
    reset();
    Pmr171Cat_UsbLines(0);
    Pmr171Cat_UsbLines(2);
    usb_bytes("\xEE", 1);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_on == 2 && tx_off == 0);
    /* 11b. opened, DTR lowered (as a program set to hold it low does), then the PTT-ons, all
     * before one pass: the fall came first, so both stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(2);
    usb_bytes("\x01\xEE", 2);
    ft817_queue(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_on == 2 && tx_off == 0);
    /* 11c. ours: a byte, the fall, then the PTT-on, in one pass: keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01", 1);
    Pmr171Cat_UsbLines(0);
    usb_bytes("\xEE\x04", 2);
    cat_usb_service();
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    /* 11d. a program closes (fall), the next opens and keys: its key-up stays */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 12. USB's fall leaves key-ups from other links: serial (FT-817) and Bluetooth (ours) */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_key(CAT_IF_RS232);
    cat_key(CAT_IF_BT);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_BtGone();                     /* Bluetooth as before: its own DISCONNECT */
    CHECK(!cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 1);

    /* 13. the virtual RTS PTT's key-up is left to the RTS rule (it unkeys on DTR falling) */
    reset();
    Pmr171Cat_UsbLines(3);
    for (int k = 0; k < 5; k++)             /* a USB command the driver takes: its last byte is USB's */
        (void)ft817_put(CAT_IF_USB, 0);
    ft817_service();
    rts_keyed = true;
    CatDriver_CatEnableTX(true);            /* as the driver's RTS loop keys */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && Ft817Cat_KeyRts() && ft817_ptt_iface == CAT_IF_USB);
    Pmr171Cat_UsbLines(2);
    ft817_service();
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 14. CW: DTR is the CW key while CAT holds PTT, so its falls end nothing */
    reset();
    ts.dmod_mode = DEMOD_CW;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    Pmr171Cat_UsbLines(2);                  /* key up, key down: one element */
    Pmr171Cat_UsbLines(3);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 15. the unplug still ends a key-up after a fall the CW rule kept */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed());
    ts.dmod_mode = 0;

    /* 16. Aram's note 2 on #216: DTR is forgotten with the link. Unplugged with DTR up, the next
     * host's program sends a PTT-on, then its first line state, DTR low: no fall, both stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    link_state = CAT_CONNECTED;
    cat_usb_service();
    usb_bytes("\xEE", 1);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 17. note 3: a packet lands while the main loop empties the ring at the unplug; its bytes
     * and the count stay together, so a later fall still ends a key-up made before it */
    reset();
    link_state = CAT_DISCONNECTED;
    race_armed = 1;
    cat_usb_service();
    CHECK(!race_armed && !race_pend);       /* the packet landed */
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(rx_out == rx_in);
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    cat_usb_service();
    CHECK(cat_ptt_active);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_off == 1);

    /* 18. note 4: the counts run past 2^31 with no fall yet: key-ups stay (both paths) */
    reset();
    rx_in = rx_out = 0x7FFFFFFEu;
    ft817_put_n = 0x7FFFFFFEu;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\x02\xEE", 3);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(rx_in == 0x80000001u && ft817_put_n == 0x80000003u);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_UsbLines(2);                  /* and a fall past 2^31 still ends them */
    cat_usb_service();
    ft817_service();
    CHECK(!cat_keyed() && tx_off == 2);
    /* 18b. the same across 2^32 */
    reset();
    rx_in = rx_out = 0xFFFFFFFEu;
    ft817_put_n = 0xFFFFFFFEu;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\x02\xEE", 3);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    ft817_service();
    CHECK(!cat_keyed() && tx_off == 2);
    /* 18c. a fall, then more than 2^31 bytes (jumped here) before a key-up: the old fall ends nothing */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    ft817_service();
    rx_in = rx_out = rx_out + 0x80000005u;
    ft817_put_n += 0x80000005u;
    usb_bytes("\xEE", 1);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 19. note 5: a USB PTT-on queued, DTR falls, then a cut USB command the drop takes back
     * (Pmr171Cat_UsbLost): the key-up's count stays before the fall, so the pass ends it */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    (void)ft817_put(CAT_IF_USB, 0x01);
    (void)ft817_put(CAT_IF_USB, 0x02);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    CHECK(CatDriver_InterfaceBufferHasData() == 5);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    /* 19b. the bytes before a drop keep their counts for a later fall too */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    (void)ft817_put(CAT_IF_USB, 0x01);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive());
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    Pmr171Cat_UsbLines(1);                  /* a new program keys after the fall: it stays */
    ft817_queue(CAT_IF_USB);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 1);

    (void)rx_buf;
    printf("catptt glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
