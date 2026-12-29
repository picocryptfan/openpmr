/* SPDX-License-Identifier: GPL-3.0-or-later
 * bye-simple: the USB queue (oproto/usbq.c) with the glue's real code around it, cut out of the
 * sources by test/glue_cut.awk (review-264b N5): the interrupt's routing (Pmr171Cat_UsbReceive,
 * Pmr171Oproto_UsbReceive), the gate (opq_wants), the link side (opq_link), the CAT hand-off
 * (Pmr171Cat_UsbHandOff, cat_take, pmr_ring_put), the FT-817 buffer (Ft817Cat_AddDataOn,
 * Ft817Cat_Room, Ft817Cat_DropPort and the driver's ring) and port_closed. The real oproto link
 * decodes. What the cut-outs call besides is stubbed here. A pass is the glue's order: the drain,
 * the settle, then the FT-817 driver and the stock parser (cat_seen). */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "usbq.h"
#include "kissport.h"
#include "kiss.h"
#include "oproto.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* ---- what the cut-outs use ---- */
#define __IO volatile
#define PMR171_BOARD
static uint32_t primask;
static uint32_t __get_PRIMASK(void) { return primask; }
static void __disable_irq(void) { primask = 1; }
static void __set_PRIMASK(uint32_t v) { primask = v; }
enum cat_iface { CAT_IF_USB, CAT_IF_RS232 };
static struct { uint32_t lastbufferadd_time; bool cat_ptt_active; } cat_driver;
#define TRX_MODE_RX 0   /* txr8-lows L3: cat_tx_idle reads the radio's state */
static struct { uint32_t sysclock; uint8_t dmod_mode, txrx_mode; bool ptt_req; } ts;
#define DEMOD_CW 3
#define Ft817Cat_InterfaceBufferAddData CatDriver_InterfaceBufferAddData
#define PMR171_RX_SIZE 512u
#define PMR171_USB_PKT 64u
static int CDC_Rx_IsHeld(void) { return 0; }   /* the port's waits: test_usbrx_glue */
static volatile uint8_t  rx_buf[PMR171_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;
static volatile bool pmr_open;
static volatile uint8_t ft817_port;
int Pmr171Oproto_UsbQueued(void);
int Pmr171Oproto_UsbReceive(const uint8_t *buf, uint32_t len);
static uint32_t tick;
static uint32_t HAL_GetTick(void) { return tick; }
static struct usbq opq;
static volatile uint32_t op_rx_ms;
#define OP_PORTS 2
struct opctl { uint8_t access; uint32_t lines; };
struct op_port {
    struct oproto_link link;
    struct opctl ctl;
    bool settings_on, ft8_on;
};
static struct op_port ports[OP_PORTS], *P = &ports[0], *set_port;
static struct kiss_port kp[OP_PORTS];
static struct { bool hello; } rts;
static bool hold_on;
static void (*irq_hook)(void);              /* bye-simple-3: an interrupt during the pass's drain */
static bool port_hold(const struct op_port *p)   /* the pass's cap */
{
    if (irq_hook) { void (*f)(void) = irq_hook; irq_hook = NULL; f(); }
    (void)p;
    return hold_on;
}
static int kiss_n, closes;
static uint32_t kiss_refused;
static int Pmr171Aprs_SendKiss(int port, const uint8_t *f, uint16_t n) { (void)port; (void)f; (void)n; kiss_n++; return 0; }
static void streams_off(void) {}
static void link_keys_off(void) {}
static void Pmr171Sstv_SessionEnd(int port) { (void)port; }
static void Pmr171WsprTx_LinkGone(int port) { (void)port; }   /* its own test: wsprsend.h */
static void Pmr171Aprs_KissClosed(int port) { (void)port; }
static void Pmr171Menu_SetCancel(void) {}
static int gone_n, gone_port;               /* the update question the port asked for: what it does is test_fwupdate_glue */
static void Pmr171Update_LinkGone(int port) { gone_n++; gone_port = port; }
static int opctl_lines(struct opctl *c, struct oproto_link *l, uint32_t count) { (void)l; c->lines = count; closes++; return 0; }
/* usb_pass, link_closed and Pmr171Oproto_UsbLines (review-264d M1); the RTS rule's claim as rts.hello */
static bool op_dtr, was_connected, cat_ptt_active;
static uint32_t op_lines;
static int tx_offs, tx_ons;
static bool ptt_req;                        /* ts.ptt_req: a TX request the main loop's PTT handler would take */
static void RadioManagement_Request_TxOff(void) { tx_offs++; ptt_req = false; }
static void RadioManagement_Request_TxOffCmd(void) { RadioManagement_Request_TxOff(); }
static bool RadioManagement_Request_TxOnCat(void) { tx_ons++; ptt_req = true; return true; }
static bool CatDriver_PTTKeyPressed(void) { return false; }
static bool drv;                            /* usbq-fall: the FT-817 bytes left for ft817_service */
static void Ft817Cat_HandleProtocol(void);
static bool rtsrule_lines(void *r, bool dtr, bool rtsl, uint32_t now) { (void)r; (void)rtsl; (void)now; if (!dtr) rts.hello = false; return false; }
static bool rtsrule_idle(void *r, uint32_t rx, uint32_t now) { (void)r; return rts.hello && now - rx >= 5000u; }
static void rtsrule_close(void *r) { (void)r; rts.hello = false; }
/* usbq-fall: what cat_dtr_gone calls: our CAT's unkey, the FT-817 driver's key state */
static void glue_set_ptt(bool on) { if (!on && cat_ptt_active) { cat_ptt_active = false; RadioManagement_Request_TxOff(); } }
static bool Ft817Cat_CatPttActive(void) { return cat_driver.cat_ptt_active; }
#define Pmr171Aprs_KissAccess(s) ((void)(s), 0)
#define run(x) ((void)(x))
/* cat-tx-idle (#328): ft817_service's idle rule, run as written with the glue's own times; its refusal note counted */
static int idle_notes;
#define CAT_IDLE_NOTE() (idle_notes++)
static bool idle_in_tx;   /* txr8-lows L3: the glue's, above the cut; the radio stays in RX here */
static void CatDriver_DropPtt(void) { cat_ptt_active = false; cat_driver.cat_ptt_active = false; }
#include USBQ_GLUE

/* ---- the test's side ---- */
#define Q opq
#define K kp[0]
#define D ports[0].link.dec
#define claimed rts.hello
static int byes, hellos;
static bool cap_on;                         /* the glue's frame cap is met by the BYE: the drain stops behind it */
static uint8_t stock[2048], ft[1024], ft_ops[256];
static size_t stock_n, ft_n, ft_op_n;

/* the glue's on_msg, for HELLO and BYE */
static void on_msg(void *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)c; (void)l; (void)seq;
    if (m->type == OP_BYE) {
        byes++;
        if (cap_on) hold_on = true;
#ifndef USBQ_AS_MASTER
        usbq_bye(&opq, &opq_io);
#endif
    } else if (m->type == OP_HELLO) {
        hellos++;
        rts.hello = true;                   /* rtsrule_hello */
        usbq_hello(&opq, &opq_io);
    }
}
static void send_stub(void *c, const uint8_t *f, size_t n) { (void)c; (void)f; (void)n; }
static const struct oproto_handlers H = { send_stub, on_msg, NULL, NULL, NULL };

/* the FT-817 driver's pass (whole 5-byte commands, as CatDriver_HandleCommands) and the stock parser */
static void cat_seen(void)
{
    while (!drv && CatDriver_InterfaceBufferHasData() >= 5)
        for (int k = 0; k < 5; k++) {
            const uint8_t tag = ft817_tag[cat_tail];
            uint8_t b = 0;
            (void)cat_buffer_remove(&b);
            if (tag != CAT_IF_USB)
                continue;
            if (ft_n < sizeof ft) ft[ft_n++] = b;
            if (k == 4 && ft_op_n < sizeof ft_ops) ft_ops[ft_op_n++] = b;   /* an FT-817 command's opcode */
        }
    while (rx_tail != rx_head) {
        if (stock_n < sizeof stock) stock[stock_n++] = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1u) % PMR171_RX_SIZE;
    }
}
/* usbq-fall: the FT-817 driver's command loop, as test_catptt_glue models it: whole 5-byte
 * commands, PTT on (08) and off (88) as cat_driver.c's CatDriver_CatEnableTX */
static void Ft817Cat_HandleProtocol(void)
{
    uint8_t cmd[5];
    while (CatDriver_InterfaceBufferHasData() >= 5) {
        for (int k = 0; k < 5; k++)
            (void)cat_buffer_remove(&cmd[k]);
        if (ft_op_n < sizeof ft_ops) ft_ops[ft_op_n++] = cmd[4];
        if (cmd[4] == 0x08) {
            Ft817Cat_TxOnCat();
            cat_driver.cat_ptt_active = true;
        } else if (cmd[4] == 0x88) {
            cat_driver.cat_ptt_active = false;
            RadioManagement_Request_TxOff();
        }
    }
}
/* another link's FT-817 bytes (the serial port), taking room in the driver's buffer */
static void ft_fill(int n)
{
    for (int i = 0; i < n; i++)
        (void)Ft817Cat_AddDataOn(0x00, (uint8_t)CAT_IF_RS232, tick);
}

/* the USB interrupt's packet (Pmr171Cat_UsbReceive): 1 when the queue took it */
static int usb(const uint8_t *p, size_t n, uint32_t now)
{
    tick = now;
    const uint32_t h = opq.head, o = opq.overflows;
    Pmr171Cat_UsbReceive(p, (uint32_t)n);
    const int queued = opq.head != h || opq.overflows != o;
    if (!queued)
        cat_seen();
    return queued;
}
static void pass(uint32_t now)
{
    tick = now;
    (void)usbq_pass(&opq, &opq_io, &op_rx_ms);
    usbq_settle(&opq, &opq_io, oproto_dec_busy(&D, now) || kiss_port_busy(&K, now));
    cat_seen();
}
static void fresh(void)
{
    usbq_init(&opq);
    kiss_port_init(&kp[0]);
    oproto_link_init(&ports[0].link, 0, 0, 0, 0, &H, NULL);
    cap_on = hold_on = false;
    rts.hello = false;
    pmr_open = false;
    gone_n = byes = hellos = kiss_n = closes = tx_offs = tx_ons = 0;
    drv = ptt_req = false;
    op_lines = ports[0].ctl.lines = 0;
    op_dtr = true;
    cat_ptt_active = cat_driver.cat_ptt_active = false;
    stock_n = ft_n = ft_op_n = 0;
    cat_head = cat_tail = 0;
    rx_head = rx_tail = 0;
}

static uint8_t hello[OPROTO_FRAME_MAX], bye[OPROTO_FRAME_MAX], pk[512];
static size_t hn, bn;
static const uint8_t cat_get[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x03, 0x2E, 0x12, 0x34 };   /* a stock 0x2E read */
static const uint8_t ptt_on[] = { 0, 0, 0, 0, 0x08 }, ptt_off[] = { 0, 0, 0, 0, 0x88 };

/* a session: HELLO through the queue, claimed */
static void session(uint32_t t)
{
    fresh();
    (void)usb(hello, hn, t);
    pass(t);
}

/* review-264c M1: a packet 65.5 s or more in the ring; M2: a gap before a fresh packet behind a BYE */
static void m_264c(uint32_t t0, const char *at)
{
    static const uint8_t a[] = { 0xC0, 0x00, 0x01, 0x02 }, b[] = { 0x08, 0x08, 0x08, 0x08, 0x08, 0xC0 };
    static const uint8_t ours[] = { 0xC3, 0x5A, 0x10 };
    uint32_t t = t0;
    session(t);
    (void)usb(bye, bn, t += 1);
    (void)usb(a, sizeof a, t += 1);
    (void)usb(b, sizeof b, t + 1000u);      /* the frame's tail 1 s on */
    (void)usb(ptt_off, 5, t + 66000u);      /* the drain stalled past 65.5 s */
    pass(t + 66000u);
    CHECK(kiss_n == 1 && ft_op_n == 1 && ft_ops[0] == 0x88 && ft_n == 5,
          "new: %s M1: the tail's time doesn't go back, KISS kept it (kiss %d ft %zu)", at, kiss_n, ft_n);

    t += 70000u;
    session(t);                             /* M2: a KISS frame cut at a full ring, then a CAT command */
    (void)usb(bye, bn, t += 1);
    (void)usb(a, sizeof a, t += 1);
    Q.gap[Q.head >> 3] |= (uint8_t)(1u << (Q.head & 7u));
    (void)usb(ptt_off, 5, t += 1);
    pass(t);
    CHECK(kiss_n == 0 && ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s M2: KISS cut first, the PTT OFF to the CAT (%zu)", at, ft_op_n);

    session(t += 10);                       /* M2: one of our frames cut */
    (void)usb(bye, bn, t += 1);
    (void)usb(ours, sizeof ours, t += 1);
    Q.gap[Q.head >> 3] |= (uint8_t)(1u << (Q.head & 7u));
    (void)usb(ptt_off, 5, t += 1);
    pass(t);
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x88 && !oproto_dec_busy(&ports[0].link.dec, t),
          "new: %s M2: our frame cut first, the PTT OFF to the CAT (%zu)", at, ft_op_n);
}

static void scenarios(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    /* 1. BYE then a CAT frame in one packet, before the main loop's pass */
    session(t);
    CHECK(hellos == 1 && claimed, "%s 1: HELLO claims", at);
    memcpy(pk, bye, bn); memcpy(pk + bn, cat_get, sizeof cat_get);
    CHECK(usb(pk, bn + sizeof cat_get, t += 3) == 1, "%s 1: BYE+CAT queued (master's gate)", at);
    pass(t);
    CHECK(byes == 1, "%s 1: the BYE decoded", at);
    CHECK(stock_n == sizeof cat_get && memcmp(stock, cat_get, sizeof cat_get) == 0, "new: %s 1: the CAT frame behind the BYE reaches the CAT (%zu bytes)", at, stock_n);
    pmr_open = false;
    CHECK(usb(cat_get, sizeof cat_get, t += 3) == 0 && stock_n == 2 * sizeof cat_get, "new: %s 1: the next CAT packet routes directly", at);

    /* 2. BYE, then the CAT frame in the next packet, 3 ms later, before the pass */
    session(t += 10);
    CHECK(usb(bye, bn, t += 1) == 1, "%s 2: BYE queued", at);
    CHECK(usb(cat_get, sizeof cat_get, t += 3) == 1, "%s 2: the CAT packet queues behind it", at);
    pass(t);
    CHECK(stock_n == sizeof cat_get && !Q.open, "new: %s 2: the CAT frame acts, the queue closes (%zu)", at, stock_n);

    /* 3. BYE then FT-817 PTT ON then OFF: both, in order; the OFF while ON waits at the cap */
    session(t += 10);
    (void)usb(bye, bn, t += 1);
    (void)usb(ptt_on, 5, t += 2);
    hold_on = true;                         /* the pass's cap: nothing taken yet */
    pass(t);
    CHECK(usb(ptt_off, 5, t += 2) == 1, "%s 3: PTT OFF queues behind the held bytes", at);
    hold_on = false;
    pass(t);
    CHECK(ft_op_n == 2 && ft_ops[0] == 0x08 && ft_ops[1] == 0x88, "new: %s 3: PTT ON then OFF, in order (%zu)", at, ft_op_n);
    CHECK(usb(ptt_on, 5, t += 2) == 0 && usb(ptt_off, 5, t += 2) == 0 && ft_op_n == 4 && ft_ops[3] == 0x88,
          "new: %s 3: then direct, still in order", at);

    /* 4. KISS data holding C3 5A and a whole BYE frame, after a session's BYE: never a BYE, never FT-817 */
    session(t += 10);
    (void)usb(bye, bn, t += 1);
    uint8_t kd[OPROTO_FRAME_MAX + 8];
    memcpy(kd, bye, bn); kd[bn] = 0x08;
    uint8_t kf[KISS_ENC_MAX(sizeof kd)];
    const size_t kn = kiss_encode(0, KISS_DATA, kd, bn + 1, kf, sizeof kf);
    CHECK(kn > 10, "%s 4: KISS frame built", at);
    (void)usb(kf, 2, t += 1);               /* split: C0 00, then the data from C3 5A, then a 5-byte tail */
    (void)usb(kf + 2, kn - 7, t += 1);
    (void)usb(kf + kn - 5, 5, t += 1);
    pass(t);
    CHECK(kiss_n == 1 && byes == 1 && ft_n == 0 && stock_n == 0, "%s 4: KISS frame whole, one BYE, nothing to the CAT (kiss %d byes %d ft %zu)", at, kiss_n, byes, ft_n);
    (void)usb(kf, 2, t += 1);               /* again after the drain, the interrupt routing directly */
    (void)usb(kf + 2, kn - 7, t += 1);
    pass(t);
    (void)usb(kf + kn - 5, 5, t += 1);
    pass(t);
    CHECK(kiss_n == 2 && byes == 1 && ft_n == 0 && stock_n == 0, "%s 4: KISS data with a BYE inside ends nothing (kiss %d byes %d)", at, kiss_n, byes);

    /* 5. a BYE then a HELLO at once: claimed again, the CAT-looking packet behind is the link's (as master) */
    session(t += 10);
    memcpy(pk, bye, bn); memcpy(pk + bn, hello, hn);
    (void)usb(pk, bn + hn, t += 1);
    (void)usb(cat_get, sizeof cat_get, t += 1);
    pass(t);
    CHECK(byes == 1 && hellos == 2 && claimed && stock_n == 0, "%s 5: BYE+HELLO: a new session, the claim holds (stock %zu)", at, stock_n);
    CHECK(usb(cat_get, sizeof cat_get, t += 1) == 1, "%s 5: still claimed", at);

    /* 6. a claimed session with no BYE: every packet the link's, as master */
    session(t += 10);
    CHECK(usb(cat_get, sizeof cat_get, t += 1) == 1, "%s 6: claimed: the CAT packet is ours", at);
    pass(t);
    CHECK(stock_n == 0 && ft_n == 0, "%s 6: and never the CAT's", at);

    /* 7. the runner's case: BYE, the port closed (DTR falls) and opened, a CAT frame 3 ms later */
    session(t += 10);
    (void)usb(bye, bn, t += 1);
    claimed = false;                        /* rtsrule_lines: DTR fell */
    CHECK(usb(cat_get, sizeof cat_get, t += 3) == 1, "%s 7: the CAT packet queues (open)", at);
    pass(t);
    CHECK(stock_n == sizeof cat_get, "new: %s 7: it reaches the CAT (%zu)", at, stock_n);

    /* 8. a session BYE, the drain done, then a new HELLO: claimed again */
    session(t += 10);
    (void)usb(bye, bn, t += 1);
    pass(t);
    CHECK(!Q.open && usb(hello, hn, t += 1) == 1, "%s 8: a HELLO after the drain is ours", at);
    pass(t);
    CHECK(hellos == 2 && usb(cat_get, sizeof cat_get, t += 1) == 1, "%s 8: claimed again", at);
}

/* review-264 R1: each queued packet is judged at its own arrival, not the newest packet's. A KISS
 * frame split across two packets behind a BYE, the main loop stalled 700 ms between its parts. */
static void r1_stall(uint32_t t0, const char *at)
{
    static const uint8_t a[] = { 0xC0, 0x00, 0x01, 0x02 }, b[] = { 0x08, 0x08, 0x08, 0x08, 0x08, 0xC0 };
    uint32_t t = t0;
    session(t);
    (void)usb(bye, bn, t += 1);
    (void)usb(a, sizeof a, t += 1);
    pass(t);
    CHECK(byes == 1 && kiss_n == 0 && ft_n == 0 && Q.open, "%s R1: the BYE decoded, the frame's start to KISS", at);
    (void)usb(b, sizeof b, t += 10);        /* the frame's tail, 10 ms on */
    (void)usb(ptt_off, 5, t += 700);        /* an FT-817 command 700 ms later, before the stalled pass */
    pass(t += 1);
    CHECK(kiss_n == 1, "new: %s R1: the tail judged at its own time, KISS took the frame (%d)", at, kiss_n);
    CHECK(ft_n == 5 && ft_ops[0] == 0x88, "new: %s R1: only the FT-817 command reached the CAT (%zu bytes)", at, ft_n);
}

/* review-264b N1: behind a BYE, a CAT packet with no room waits, queued, for the driver's pass;
 * no whole command is dropped to make room, an unkey handed earlier in the same drain included.
 * A gap drops only the command it cut (R3b). N3: a mark left as the queue closes is told then.
 * N4: the stock ring takes a frame whole or waits. */
static void r3_cat(uint32_t t0, const char *at)
{
    static const uint8_t rd_a[] = { 0, 0, 0, 0, 0xE7 }, rd_b[] = { 0, 0, 0, 0, 0xF7 }, rd_c[] = { 0, 0, 0, 0, 0x03 };
    uint32_t t = t0;
    session(t);
    ft_fill(440);                           /* room for one 5-byte command, a USB packet's room (64) left free */
    (void)usb(bye, bn, t += 1);
    (void)usb(ptt_on, 5, t += 1);
    (void)usb(ptt_off, 5, t += 1);
    pass(t);
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x08 && Q.open, "new: %s N1: no room: PTT ON taken, PTT OFF waits, queued (%zu)", at, ft_op_n);
    pass(t += 1);
    CHECK(ft_op_n == 2 && ft_ops[1] == 0x88 && !Q.open, "new: %s N1: PTT OFF taken on the next pass (%zu)", at, ft_op_n);

    session(t += 10);                       /* the unkey and the full buffer in one drain call */
    ft_fill(425);                           /* room for four commands, and the 64 */
    (void)usb(bye, bn, t += 1);
    (void)usb(ptt_on, 5, t += 1);
    (void)usb(ptt_off, 5, t += 1);
    (void)usb(rd_a, 5, t += 1);
    (void)usb(rd_b, 5, t += 1);
    (void)usb(rd_c, 5, t += 1);
    pass(t);
    CHECK(ft_op_n == 4 && ft_ops[0] == 0x08 && ft_ops[1] == 0x88 && ft_ops[3] == 0xF7,
          "new: %s N1: the four that fit kept, PTT OFF with them (%zu)", at, ft_op_n);
    pass(t += 1);
    CHECK(ft_op_n == 5 && ft_ops[4] == 0x03 && !Q.open, "new: %s N1: the fifth on the next pass (%zu)", at, ft_op_n);

    session(t += 10);                       /* R3b: a command cut at a full ring */
    (void)usb(bye, bn, t += 1);
    (void)usb(ptt_on, 5, t += 1);
    (void)usb(ptt_off, 3, t += 1);          /* its last 2 bytes lost: the interrupt's mark */
    Q.gap[Q.head >> 3] |= (uint8_t)(1u << (Q.head & 7u));
    (void)usb(ptt_off, 5, t += 1);
    pass(t);
    CHECK(ft_op_n == 2 && ft_ops[0] == 0x08 && ft_ops[1] == 0x88 && ft_n == 10,
          "new: %s R3b: the cut command dropped, the whole ones kept (%zu ops, %zu bytes)", at, ft_op_n, ft_n);

    session(t += 10);                       /* N3: the cut command is the last thing queued */
    (void)usb(bye, bn, t += 1);
    (void)usb(ptt_on, 3, t += 1);
    const uint32_t m = Q.head;
    Q.gap[m >> 3] |= (uint8_t)(1u << (m & 7u));
    pass(t);
    CHECK(!Q.open && !(Q.gap[m >> 3] & (1u << (m & 7u))) && cat_head == cat_tail,
          "new: %s N3: the queue closed, its mark cleared, the cut command dropped", at);
    CHECK(usb(ptt_off, 5, t += 1) == 0 && ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s N3: the next command whole (%zu)", at, ft_op_n);

    session(t += 10);                       /* N4: the stock ring with room for 3 bytes */
    rx_head = PMR171_RX_SIZE - 4u;
    (void)usb(bye, bn, t += 1);
    (void)usb(cat_get, sizeof cat_get, t += 1);
    pass(t);
    pass(t += 1);
    CHECK(stock_n == PMR171_RX_SIZE - 4u + sizeof cat_get && memcmp(stock + stock_n - sizeof cat_get, cat_get, sizeof cat_get) == 0,
          "new: %s N4: no room in the stock ring: the frame waits and goes whole (%zu)", at, stock_n);
}

/* review-264b N2: past 64 queued packets each keeps its own arrival: an FT-817 packet 700 ms after
 * an unfinished KISS frame, behind 72 packets, is the CAT's */
static void n2_many(uint32_t t0, const char *at)
{
    static const uint8_t ks[] = { 0xC0, 0x00 }, kb[] = { 0x01 };
    uint32_t t = t0;
    session(t);
    hold_on = true;                         /* the main loop held */
    (void)usb(bye, bn, t += 1);
    (void)usb(ks, sizeof ks, t += 1);
    for (int i = 0; i < 70; i++)
        (void)usb(kb, 1, t += 1);
    CHECK(usb(ptt_off, 5, t += 700) == 1, "%s N2: 73 packets queued", at);
    hold_on = false;
    pass(t += 1);
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x88 && kiss_n == 0, "new: %s N2: the FT-817 packet 700 ms on reaches the CAT (%zu)", at, ft_op_n);
}

/* review-264 R2 in the real port_closed: a BYE at the cap, then DTR falls; the FT-817 packet queued
 * behind the BYE goes to the CAT. Since sec-fixes-1 the BYE isn't held: it ends the claim's queue at once */
static void r2_held(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    session(t);
    cap_on = true;
    memcpy(pk, bye, bn); memcpy(pk + bn, ptt_off, 5);
    (void)usb(pk, bn + 5, t += 1);
    pass(t);
    CHECK(byes == 1 && Q.byed && Q.open && ft_op_n == 0, "%s R2: the BYE at the cap taken, the rest waits", at);
    rts.hello = false;                      /* DTR fell: rtsrule_lines, then link_closed */
    port_closed(&ports[0], 0);
    CHECK(gone_n == 1 && gone_port == 0, "%s R2: port_closed tells the update question its port went", at);
    CHECK(Q.byed && closes == 1, "%s R2: port_closed leaves the claim's queue ended", at);
    cap_on = hold_on = false;               /* the next pass */
    pass(t += 3);
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x88 && !Q.open, "%s R2: the FT-817 command behind it reaches the CAT (%zu)", at, ft_op_n);
}

/* review-264d M1: a port closed without a BYE; the CAT program's PTT off sent right after it,
 * through the glue's real usb_pass, link_closed and Pmr171Oproto_UsbLines */
static void m1_closed(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    session(t);                             /* 1. DTR falls with one of our frames half decoded */
    (void)usb(hello, hn - 3, t += 1);
    pass(t);
    CHECK(Q.open && oproto_dec_busy(&D, t), "%s M1: a frame half decoded keeps the queue open", at);
    Pmr171Oproto_UsbLines(0);
    CHECK(usb(ptt_off, 5, t += 1) == 1, "%s M1: the PTT off queues behind it", at);
    usb_pass(t += 1);
    cat_seen();
    CHECK(closes == 1 && ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s M1: DTR fell: the PTT off after it reaches the CAT (%zu)", at, ft_op_n);

    session(t += 10);                       /* 2. the idle close, bytes queued behind a held drain */
    hold_on = true;
    (void)usb(hello, hn - 3, t += 1);
    usb_pass(t += 5000);
    CHECK(closes == 1 && !rts.hello && Q.open, "%s M1: no frame for 5 s: closed, bytes still queued", at);
    CHECK(usb(ptt_off, 5, t += 1) == 1, "%s M1: the PTT off queues behind them", at);
    hold_on = false;
    usb_pass(t += 1);
    cat_seen();
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s M1: the idle close: the PTT off after it reaches the CAT (%zu)", at, ft_op_n);

    session(t += 10);                       /* 3. closed and opened again between passes, a frame queued */
    hold_on = true;
    (void)usb(hello, hn, t += 1);
    Pmr171Oproto_UsbLines(0);
    Pmr171Oproto_UsbLines(1);
    (void)usb(ptt_off, 5, t += 1);
    hold_on = false;
    usb_pass(t += 1);                       /* link_closed, then the drain */
    cat_seen();
    CHECK(closes == 1 && ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s M1: link_closed between passes: the PTT off reaches the CAT (%zu)", at, ft_op_n);
    usb_pass(t += 1);
    CHECK(!Q.open && Q.tail == Q.head, "%s M1: the queue empties and the interrupt routes again", at);
}

/* usbq-fall (cat-unkey-2 note 5b): a PTT-on queued behind a BYE before DTR falls, handed to the
 * CAT by a drain after the fall, came before it. The drain notes the fall at the hand-over, before
 * the CAT parses the bytes, so the pass that parses the PTT-on withdraws its TX request in the same
 * call, before the main loop's PTT handler (RadioManagement_HandlePttOnOff) reads ts.ptt_req: the
 * radio never keys, as case 10c of test_catptt_glue (tx_on 1, tx_off 1). One queued after the fall
 * keys and stays, as a program that runs with DTR low. Through the glue's real Pmr171Oproto_UsbLines
 * and Pmr171Cat_UsbLines (the USB interrupt calls both, in that order), usb_pass, the hand-off,
 * ft817_service, Ft817Cat_TxOnCat, Ft817Cat_TakeFall, cat_fall_take and cat_dtr_gone. */
static void fall_open(uint32_t t)
{
    session(t);
    cat_fell = ft817_fell = false;
    drv = true;                             /* the FT-817 driver's loop parses the USB commands */
    Pmr171Cat_UsbLines(3);                  /* the port open: DTR and RTS up */
}
static void fall_now(void)
{
    Pmr171Oproto_UsbLines(2);               /* DTR falls */
    Pmr171Cat_UsbLines(2);
}
/* no TX request left for the PTT handler, and no CAT path holding a key-up */
static bool never_keyed(void) { return !ptt_req && !cat_driver.cat_ptt_active && !cat_ptt_active; }
/* stlink-free (review M4): a link session opened on a port in CAT use, as a second program beside Hamlib would
 * (tools/swd/usbshare.py refuses it for this). The HELLO claims the port: the CAT's PTT off after it goes to the link,
 * which drops it, and each CAT packet starts the session's 5 s again. The idle close unkeys no CAT key-up. A BYE first
 * gives the port back. */
static void cat_beside_link(uint32_t t0, const char *at)
{
    static const uint8_t txs[] = { 0, 0, 0, 0, 0xF7 };
    uint32_t t = t0;
    for (int with_bye = 0; with_bye < 2; with_bye++) {
        fresh();
        cat_fell = ft817_fell = false;
        drv = true;
        Pmr171Cat_UsbLines(3);
        CHECK(usb(ptt_on, 5, t += 10) == 0, "%s beside: the PTT on goes straight to the CAT", at);
        ft817_service();
        CHECK(cat_driver.cat_ptt_active, "%s beside: keyed", at);
        (void)usb(hello, hn, t += 100);
        usb_pass(t += 1);
        ft817_service();
        CHECK(hellos == 1 && cat_driver.cat_ptt_active, "%s beside: a HELLO leaves the CAT key-up on", at);
        if (with_bye) {
            (void)usb(bye, bn, t += 1);
            (void)usb(ptt_off, 5, t += 1);
            usb_pass(t += 1);
            ft817_service();
            CHECK(!cat_driver.cat_ptt_active && tx_offs == 1, "%s beside: a BYE first, then the PTT off acts", at);
            continue;
        }
        CHECK(usb(ptt_off, 5, t += 100) == 1, "%s beside: the PTT off queues as the link's", at);
        usb_pass(t += 1);
        ft817_service();
        CHECK(cat_driver.cat_ptt_active && tx_offs == 0 && ft_op_n == 1, "%s beside: the CAT's PTT off is lost", at);
        for (int i = 0; i < 20; i++) {
            (void)usb(i & 1 ? ptt_off : txs, 5, t += 1000);
            usb_pass(t += 1);
            ft817_service();
        }
        CHECK(cat_driver.cat_ptt_active && closes == 0 && ft_op_n == 1, "%s beside: CAT packets keep the session open, all lost", at);
        usb_pass(t += 5000);
        ft817_service();
        CHECK(cat_driver.cat_ptt_active && closes == 1 && tx_offs == 0, "%s beside: the 5 s end leaves the CAT key-up on", at);
        CHECK(usb(ptt_off, 5, t += 10) == 0, "%s beside: then the CAT has the port again", at);
        ft817_service();
        CHECK(!cat_driver.cat_ptt_active && tx_offs == 1, "%s beside: and the next PTT off acts", at);
    }
}

/* fix-328-4 (review-328-3 L2): the idle rule's grace through the queue. Hamlib's FT-817 driver reads
 * the TX status right after its PTT on: that read doesn't start the quiet time; a byte 60 s in does.
 * The rule before the grace (d5cd3fee^) armed on the read and fails the first check. */
static void idle_grace(uint32_t t0, const char *at)
{
    static const uint8_t txs[] = { 0, 0, 0, 0, 0xF7 };   /* read TX status */
    uint32_t t = t0;
    fall_open(t);
    ft817_service();                        /* nothing keyed: the rule's look forgets the case before */
    idle_notes = 0;
    (void)usb(bye, bn, t += 1);             /* the open protocol's session ends: CAT bytes after it */
    CHECK(usb(ptt_on, 5, t += 1) == 1, "%s grace: the PTT on queues behind the BYE", at);
    pass(t += 1);
    ft817_service();
    CHECK(cat_driver.cat_ptt_active && tx_offs == 0, "%s grace: keyed", at);
    (void)usb(txs, 5, t += 1);
    pass(t += 1);
    ft817_service();
    tick = t += PMR171_CAT_IDLE_MS + 1000u;
    ft817_service();
    CHECK(cat_driver.cat_ptt_active && tx_offs == 0 && idle_notes == 0,
          "new: %s grace: the TX status read right after the PTT on doesn't start the quiet time", at);
    (void)usb(txs, 5, t += 1);              /* past the first 10 s: starts it */
    pass(t += 1);
    ft817_service();
    tick = t += PMR171_CAT_IDLE_MS;
    ft817_service();
    CHECK(!cat_driver.cat_ptt_active && tx_offs == 1 && idle_notes == 1,
          "new: %s grace: a byte past the first 10 s, then quiet: ended once, told once (%d, %d)", at, tx_offs, idle_notes);
}
static void fall_5b(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    fall_open(t);                           /* 1. the FT-817 driver's PTT-on, queued before the fall */
    (void)usb(bye, bn, t += 1);
    CHECK(usb(ptt_on, 5, t += 1) == 1, "%s 5b: the PTT on queues behind the BYE", at);
    fall_now();
    usb_pass(t += 1);                       /* the hand-over */
    CHECK(ft_op_n == 0 && CatDriver_InterfaceBufferHasData() == 5, "%s 5b: handed to the FT-817 driver after the fall, not yet parsed", at);
    ft817_service();                        /* the driver's pass: it parses the PTT on, then the fall check */
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x08 && tx_ons == 1, "%s 5b: the driver's pass parsed the PTT on (%zu, %d)", at, ft_op_n, tx_ons);
    CHECK(never_keyed(), "new: %s 5b: an FT-817 PTT on queued before the fall never keys: its request withdrawn in the pass that made it", at);

    fall_open(t += 10);                     /* 2. our CAT's stock frame, queued before the fall */
    (void)usb(bye, bn, t += 1);
    CHECK(usb(cat_get, sizeof cat_get, t += 1) == 1, "%s 5b: the stock frame queues behind the BYE", at);
    fall_now();
    usb_pass(t += 1);
    cat_seen();
    CHECK(stock_n == sizeof cat_get, "%s 5b: the stock frame reaches our CAT after the fall (%zu)", at, stock_n);
    rx_out = rx_in;                         /* cat_usb_service: it takes the bytes, the frame keys (cat_rx), */
    cat_ptt_active = ptt_req = true;        /* then cat_dtr_gone, in the same call */
    cat_ptt_iface = CAT_IF_USB;
    cat_ptt_at = rx_out;
    cat_dtr_gone(false);
    CHECK(never_keyed(), "new: %s 5b: our CAT's PTT on queued before the fall never keys", at);

    fall_open(t += 10);                     /* 3. a PTT-on queued after the fall keys and stays */
    (void)usb(bye, bn, t += 1);
    fall_now();
    CHECK(usb(ptt_on, 5, t += 1) == 1, "%s 5b: the PTT on after the fall queues behind it", at);
    usb_pass(t += 1);
    ft817_service();
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x08 && ptt_req && cat_driver.cat_ptt_active, "%s 5b: a PTT on queued after the fall keys (%zu)", at, ft_op_n);
    ft817_service();
    CHECK(ptt_req && cat_driver.cat_ptt_active, "%s 5b: and stays on the driver's next pass", at);
}

/* usbq-fall: the settle path. DTR falls after the pass's last look at the queue (an interrupt
 * between usbq_pass and usbq_settle): the PTT-on queued before it is already handed, not parsed,
 * so it never keys; the settle takes the mark at the head, so it can't fire later, after bytes the
 * interrupt routes straight to the CAT once the queue is closed (a new program's PTT-on). */
static void fall_settle(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    fall_open(t);
    (void)usb(bye, bn, t += 1);
    CHECK(usb(ptt_on, 5, t += 1) == 1, "%s settle: the PTT on queues behind the BYE", at);
    tick = t += 1;
    (void)usbq_pass(&opq, &opq_io, &op_rx_ms);
    CHECK(Q.open && Q.tail == Q.head, "%s settle: the pass drained it all, the queue still open", at);
    fall_now();                             /* the interrupt, after the pass, before the settle */
    usbq_settle(&opq, &opq_io, oproto_dec_busy(&D, t) || kiss_port_busy(&K, t));
    CHECK(!Q.open, "%s settle: the queue closes", at);
    ft817_service();
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x08 && tx_ons == 1, "%s settle: the driver's pass parsed the PTT on (%zu, %d)", at, ft_op_n, tx_ons);
    CHECK(never_keyed(), "new: %s settle: a PTT on handed before the fall never keys", at);
    Pmr171Oproto_UsbLines(3);               /* a new program opens the port */
    Pmr171Cat_UsbLines(3);
    CHECK(usb(ptt_on, 5, t += 1) == 0, "%s settle: its PTT on goes straight to the CAT", at);
    ft817_service();
    CHECK(ft_op_n == 2 && ptt_req && cat_driver.cat_ptt_active, "%s settle: and keys (%zu)", at, ft_op_n);
    CHECK(usb(hello, hn, t += 1) == 1, "%s settle: its HELLO opens the queue at the old head", at);
    usb_pass(t += 1);
    ft817_service();
    CHECK(cat_driver.cat_ptt_active, "new: %s settle: no fall left at the old head: the new key-up stays", at);
}

/* bye-simple-3: a packet that comes in the instant between the pass's read of the head and the
 * idle close (an interrupt during the drain) is after the close, as one a moment later */
static uint32_t late_t;
static void late_ptt(void) { (void)usb(ptt_off, 5, late_t); }
static void idle_gap(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    session(t);
    hold_on = true;
    (void)usb(hello, hn - 3, t += 1);
    late_t = t + 5000;
    irq_hook = late_ptt;
    usb_pass(t += 5000);
    CHECK(irq_hook == NULL && closes == 1 && !rts.hello, "%s gap: the PTT off came during the pass that closed", at);
    hold_on = false;
    usb_pass(t += 1);
    cat_seen();
    CHECK(ft_op_n == 1 && ft_ops[0] == 0x88, "new: %s gap: the PTT off in the instant before the idle close reaches the CAT (%zu)", at, ft_op_n);
}

/* review-264d Low: a cut on one link drops only that link's bytes past its own last whole
 * command, counted over its bytes, not every link's */
static void drop_port(const char *at)
{
    cat_head = cat_tail = 0;
    (void)Ft817Cat_AddDataOn(0x01, (uint8_t)CAT_IF_RS232, tick);
    (void)Ft817Cat_AddDataOn(0x02, (uint8_t)CAT_IF_RS232, tick);
    for (int i = 0; i < 5; i++)
        (void)Ft817Cat_AddDataOn(ptt_off[i], (uint8_t)CAT_IF_USB, tick);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    CHECK(cat_head - cat_tail == 7 && cat_buffer[6] == 0x88, "new: %s Low: a whole USB command behind 2 serial bytes stays (%d)", at, (int)(cat_head - cat_tail));
    (void)Ft817Cat_AddDataOn(0x00, (uint8_t)CAT_IF_USB, tick);
    (void)Ft817Cat_AddDataOn(0x00, (uint8_t)CAT_IF_USB, tick);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    CHECK(cat_head - cat_tail == 7 && cat_buffer[0] == 0x01 && cat_buffer[6] == 0x88, "%s Low: its cut command's 2 bytes go, the rest stays", at);
    cat_head = cat_tail = 0;
}

/* review-264d M2: the ring full (the drain held, the host writing): a packet that can't go in at
 * all is never silent; an FT-817 PTT off in it turns TX off */
static void m2_full(uint32_t t0, const char *at)
{
    static const uint8_t one[] = { 0x11 };
    uint32_t t = t0;
    session(t);
    hold_on = true;
    while ((Q.head + 1u) % USBQ_RING != Q.tail)
        (void)usb(one, 1, t);
    CHECK(usbq_put(&opq, &opq_io, one, 1, true, t) < 0 && Q.drops == 1, "new: %s M2: a packet with no room returns -1, counted", at);
    tick = t += 1;
    Pmr171Cat_UsbReceive(cat_get, sizeof cat_get);
    CHECK(Q.drops == 2 && tx_offs == 0, "%s M2: a dropped stock frame is counted, no TX off", at);
    cat_ptt_active = cat_driver.cat_ptt_active = true;   /* keyed by FT-817 CAT */
    Pmr171Cat_UsbReceive(ptt_off, 5);
    CHECK(Q.drops == 3 && tx_offs == 1 && !cat_ptt_active && !cat_driver.cat_ptt_active,
          "new: %s M2: a PTT off dropped at a full ring turns TX off (tx_offs %d)", at, tx_offs);
    hold_on = false;
    pass(t += 1);
    CHECK(Q.tail == Q.head, "%s M2: the ring drains after", at);
}

/* sec-fixes-1: a byte taken, or dropped by a reset, doesn't stay in the ring (a KEY_SET's key) */
static int ring_left(void) { int n = 0; for (unsigned i = 0; i < USBQ_RING; i++) n += Q.buf[i] != 0; return n; }
static void wiped(void)
{
    uint8_t p[60];
    memset(p, 0x5A, sizeof p);
    for (int i = 0; i < 120; i++) {         /* over the ring's end three times */
        if (i % 40 == 0) session(1000u);
        (void)usb(p, sizeof p, 1001u);
        CHECK(ring_left() == (int)sizeof p, "wipe %d: only what waits is there (%d)", i, ring_left());
        pass(1001u);
        CHECK(ring_left() == 0, "wipe %d: taken, %d bytes left", i, ring_left());
    }
    for (int renew = 0; renew < 2; renew++) {
        session(1000u);
        hold_on = true;
        for (int i = 0; i < 20; i++) (void)usb(p, sizeof p, 1001u);
        if (renew) { usbq_new(&opq); rts.hello = false; (void)usb(ptt_off, 5, 1002u); }
        usbq_reset(&opq, &opq_io);
        CHECK(ring_left() == (renew ? 1 : 0), "reset%s: %d bytes left", renew ? ", a new configuration" : "", ring_left());
        hold_on = false;
    }
    session(1000u);                         /* behind a BYE, to the CAT */
    memcpy(pk, bye, bn); memcpy(pk + bn, cat_get, sizeof cat_get);
    (void)usb(pk, bn, 1001u); (void)usb(cat_get, sizeof cat_get, 1002u);
    pass(1003u);
    CHECK(ring_left() == 0, "behind a BYE: %d bytes left", ring_left());
}

int main(void)
{
    struct oproto_msg m = { .type = OP_HELLO };
    m.u.hello.major = 1; m.u.hello.max_payload = 256;
    hn = oproto_frame_msg(&m, 1, hello, sizeof hello);
    m = (struct oproto_msg){ .type = OP_BYE };
    bn = oproto_frame_msg(&m, 2, bye, sizeof bye);
    CHECK(hn > 0 && bn > 0, "frames built");
    scenarios(1000u, "t=1000");
    scenarios(0x7FFFFF00u, "t~2^31");       /* a long-running connection: tick values across 2^31 */
    scenarios(0xFFFFFF00u, "t~2^32");       /* and across the wrap */
    r1_stall(1000u, "t=1000");
    r1_stall(0xFFFFFFF0u, "t~2^32");
    r3_cat(1000u, "t=1000");
    r3_cat(0xFFFFFFF0u, "t~2^32");
    n2_many(1000u, "t=1000");
    n2_many(0xFFFFFFC0u, "t~2^32");
    r2_held(1000u, "t=1000");
    m_264c(1000u, "t=1000");
    m_264c(0xFFFFFFF0u, "t~2^32");
    m1_closed(1000u, "t=1000");
    m1_closed(0xFFFFFFF0u, "t~2^32");
    m2_full(1000u, "t=1000");
#ifndef USBQ_AS_MASTER
    wiped();
#endif
    fall_5b(1000u, "t=1000");
    fall_5b(0xFFFFFFF0u, "t~2^32");
    fall_settle(1000u, "t=1000");
    fall_settle(0xFFFFFFF0u, "t~2^32");
    cat_beside_link(1000u, "t=1000");
    cat_beside_link(0xFFFFFFF0u, "t~2^32");
    idle_grace(1000u, "t=1000");
    idle_grace(0xFFFFFFF0u, "t~2^32");
    idle_gap(1000u, "t=1000");
    idle_gap(0xFFFFFFF0u, "t~2^32");
    drop_port("t=1000");
    /* the ring's indices wrap too: many sessions through one queue, ending at a BYE and a CAT frame */
    fresh();
    uint32_t t = 5000;
    int reached = 0;
    for (int i = 0; i < 400; i++) {         /* 400 x (HELLO + BYE + CAT) bytes: several times round the ring */
        claimed = false;
        stock_n = 0;
        (void)usb(hello, hn, t += 1);
        memcpy(pk, bye, bn); memcpy(pk + bn, cat_get, sizeof cat_get);
        (void)usb(pk, bn + sizeof cat_get, t += 1);
        pass(t);
        reached += stock_n == sizeof cat_get && memcmp(stock, cat_get, sizeof cat_get) == 0;
        pmr_open = false;
    }
    CHECK(Q.overflows == 0 && byes == 400 && hellos == 400 && Q.tail != 0, "ring wrap: 400 sessions (byes %d)", byes);
    CHECK(reached == 400, "new: ring wrap: each CAT frame behind its BYE reached the CAT (%d)", reached);
    printf("usbq: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
