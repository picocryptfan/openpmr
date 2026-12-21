/* bye-handoff (#258 review 2): the USB interrupt's loop over a packet (Pmr171Oproto_UsbReceive), the split
 * at a BYE (Pmr171Cat_UsbReceive) and the FT-817 bytes' hold behind a queued BYE (ft817_usb_put,
 * ft817_usb_release), cut from the glues with awk (Makefile), on the real oproto and KISS port code. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_dispatch.h"
#include "kissport.h"
#include "oproto.h"

#define PMR171_BOARD 1
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint32_t now_ms;
static uint32_t HAL_GetTick(void) { return now_ms; }
static uint32_t irq_masked;
static uint32_t __get_PRIMASK(void) { return irq_masked; }
static void __disable_irq(void) { irq_masked = 1; }
static void __set_PRIMASK(uint32_t m) { irq_masked = m; }

/* pmr171_oproto_glue.c's state the interrupt reads and writes */
#define OP_RING 2048u
static volatile uint8_t  op_buf[OP_RING];
static volatile uint8_t  op_gap[OP_RING / 8u];
static volatile uint32_t op_overflows, op_head, op_tail, op_rx_ms;
static volatile bool     op_open;
static struct oproto_usb op_usb;
static struct { struct oproto_link link; } ports[1];
static struct kiss_port  kp[1];
static struct { bool hello; } rts;
static bool inited = true;
#include OPG_FNS

/* pmr171_cat_glue.c's */
#define PMR171_RX_SIZE 512u
static volatile uint8_t  rx_buf[PMR171_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;
static volatile uint32_t rx_in;                 /* cat-unkey's count of bytes put in rx_buf */
static volatile bool     pmr_open;
static volatile uint8_t  ft817_port = CAT_IF_RS232;
static uint8_t ft817_got[64];
static int ft817_n;
static int Ft817Cat_AddDataOn(uint8_t c, uint8_t port)
{
    if (port == CAT_IF_USB && ft817_n < (int)sizeof ft817_got) ft817_got[ft817_n++] = c;
    return 1;
}
static bool cloning;
static bool Ft817Cat_Cloning(void) { return cloning; }
#ifndef OLD_GLUE
#define FT817_HELD_SIZE 64u
static volatile uint8_t  ft817_held[FT817_HELD_SIZE];
static volatile uint32_t ft817_held_head, ft817_held_tail;
#endif
#include CATG_FNS
#ifdef OLD_GLUE
static void ft817_usb_release(void) { }   /* 260c3c58 had no hold: for the before run only */
#endif

static void reset(void)
{
    op_head = op_tail = 0;
    op_open = false;
    oproto_usb_init(&op_usb);
    oproto_dec_init(&ports[0].link.dec);
    kiss_port_init(&kp[0]);
    rts.hello = false;
    rx_head = rx_tail = 0;
    pmr_open = false;
    ft817_n = 0;
    now_ms += 1000u;
}

static uint32_t queued(void) { return (op_head + OP_RING - op_tail) % OP_RING; }

/* the main loop takes the queued bytes, as Pmr171Oproto_Poll counts them */
static void drain(void)
{
    while (op_tail != op_head) {
        op_tail = (op_tail + 1u) % OP_RING;
        op_usb.out++;
    }
    op_open = false;
}

int main(void)
{
    uint8_t ping[16], bye[16], pk[64];
    const struct oproto_msg pm = { .type = OP_PING }, bm = { .type = OP_BYE };
    const size_t pn = oproto_frame_msg(&pm, 1, ping, sizeof ping), bn = oproto_frame_msg(&bm, 2, bye, sizeof bye);
    static const uint8_t ptt_on[] = { 0, 0, 0, 0, 0x08 }, ptt_off[] = { 0, 0, 0, 0, 0x88 };
    static const uint8_t data[] = { 0x01, 0x02, 0x03, 0x04, 0x08 };
    CHECK(pn > 0 && bn == 8);

    /* N1, through the interrupt's loop: under a HELLO's claim, a KISS frame starts while a link frame is
     * queued, with a CRC-valid BYE in its data and a 5-byte rest ending 08 (FT-817 PTT on): all 15 bytes
     * go to the ring, none to the FT-817 driver, and the claim holds */
    reset();
    rts.hello = true;
    Pmr171Cat_UsbReceive(ping, (uint32_t)pn);
    CHECK(queued() == pn && op_open);
    pk[0] = 0xC0; pk[1] = 0x00;
    memcpy(pk + 2, bye, bn);
    memcpy(pk + 2 + bn, data, sizeof data);
    Pmr171Cat_UsbReceive(pk, (uint32_t)(2 + bn + sizeof data));
    CHECK(queued() == pn + 2 + bn + sizeof data);
    CHECK(ft817_n == 0);
    CHECK(!op_usb.bye);

    /* the split: a BYE and an FT-817 PTT on in one packet.  The BYE is the link's; the PTT on is the
     * CAT's, but waits for the BYE ahead of it (N2), and a later command queues behind it */
    reset();
    rts.hello = true;
    memcpy(pk, bye, bn);
    memcpy(pk + bn, ptt_on, sizeof ptt_on);
    Pmr171Cat_UsbReceive(pk, (uint32_t)(bn + sizeof ptt_on));
    CHECK(queued() == bn && op_usb.bye);
    CHECK(ft817_n == 0);
    ft817_usb_release();
    CHECK(ft817_n == 0);                    /* the BYE is still queued */
    Pmr171Cat_UsbReceive(ptt_off, sizeof ptt_off);
    CHECK(ft817_n == 0 && queued() == bn);
    drain();
    ft817_usb_release();
    CHECK(ft817_n == 10);
    CHECK(ft817_got[4] == 0x08 && ft817_got[9] == 0x88 && ft817_port == CAT_IF_USB);
    Pmr171Cat_UsbReceive(ptt_off, sizeof ptt_off);   /* nothing held or queued: straight to the driver */
    CHECK(ft817_n == 15 && queued() == 0);

    /* a stock frame after the split still goes to rx_buf (the hold there is cat_usb_service's) */
    reset();
    rts.hello = true;
    memcpy(pk, bye, bn);
    pk[bn] = 0xA5; pk[bn + 1] = 0xA5;
    Pmr171Cat_UsbReceive(pk, (uint32_t)(bn + 2));
    CHECK(queued() == bn && pmr_open && rx_head == 2 && ft817_n == 0);

    /* FT-817 clone mode: the open protocol is skipped, as before */
    reset();
    cloning = true;
    Pmr171Cat_UsbReceive(ptt_on, sizeof ptt_on);
    CHECK(queued() == 0 && ft817_n == 5);
    cloning = false;

    printf("test_byeusb_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
