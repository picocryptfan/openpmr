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
#include <stdlib.h>
#include <stdbool.h>
#include "usbq.h"
#include "kissport.h"
#include "kiss.h"
#include "oproto.h"
#include "cat_proto.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* ---- what the cut-outs use ---- */
#define __IO volatile
#define PMR171_BOARD
static uint32_t primask;
static uint32_t __get_PRIMASK(void) { return primask; }
static void __disable_irq(void) { primask = 1; }
static void __set_PRIMASK(uint32_t v) { primask = v; }
/* cat-unkey-3: what the CAT's and the link's sides call of each other */
void Pmr171Oproto_CatStop(int port);
uint32_t Pmr171Cat_LinkAt(const uint8_t *p, uint32_t n);
int Pmr171Cat_KeyedOn(int bt, int rts_held);
void Pmr171Cat_UsbStop(void);
void Pmr171Cat_PortSilent(int bt);
#define PMR171_FT817_ROOM 511u
enum cat_iface { CAT_IF_USB, CAT_IF_RS232, CAT_IF_BT };
static void RadioManagement_TailLinkGone(uint8_t by) { (void)by; }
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
static void cat_from(enum cat_iface port) { (void)port; }   /* its own test: test_gpsout.c */
int Pmr171Oproto_UsbQueued(void);
int Pmr171Oproto_UsbReceive(const uint8_t *buf, uint32_t len);
static uint32_t tick;
static uint32_t HAL_GetTick(void) { return tick; }
static struct usbq opq;
static volatile uint32_t op_rx_ms;
#define OP_PORTS 2
struct opctl { uint8_t access; uint32_t lines; bool ptt; };
struct op_port {
    struct oproto_link link;
    struct opctl ctl;
    bool settings_on, ft8_on;
    struct oproto_pager chan_pg;
};
static struct op_port ports[OP_PORTS], *P = &ports[0], *set_port;
static struct kiss_port kp[OP_PORTS];
static struct { bool hello; } rts;
static bool rts_old;                        /* rtsrule_holds: RTS keyed a while before the HELLO (its own test: test_rtsrule) */
static bool rtsrule_holds(void *r, uint32_t at) { (void)r; (void)at; return rts_old; }
static const bool inited = true;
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
static int Pmr171CwText_Cat(void) { return 0; }   /* cat-cwtext: CAT's CW text: test_catptt_glue */
static void Pmr171WsprTx_LinkGone(int port) { (void)port; }   /* its own test: wsprsend.h */
static int ended;                       /* link-stops: the port was told its runs end; their own test: test_send_glue.c */
static void runs_gone(int port) { ended += port == 0; }
static void Pmr171Aprs_KissClosed(int port) { (void)port; }
static void Pmr171Menu_SetCancel(void) {}
static int gone_n, gone_port;               /* the update question the port asked for: what it does is test_fwupdate_glue */
static void Pmr171Update_LinkGone(int port) { gone_n++; gone_port = port; }
static int opctl_lines(struct opctl *c, struct oproto_link *l, uint32_t count) { (void)l; c->lines = count; c->ptt = false; closes++; return 0; }
static int opctl_stopped(struct opctl *c, struct oproto_link *l, uint32_t now) { (void)l; (void)now; c->ptt = false; return 0; }   /* its own test: test_opctl */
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
    } else if (m->type == OP_PTT)
        ports[0].ctl.ptt = m->u.ptt.on;     /* cat-unkey-3 */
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
static const uint8_t txs_poll[] = { 0, 0, 0, 0, 0xF7 };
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
    ended = 0;
    port_closed(&ports[0], 0);
    CHECK(ended == 1, "%s R2: port_closed ends what the port's client started", at);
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
    /* cat-unkey-5: behind a frame of ours, a PTT on whose first byte came before goes, and the serial port's cut command
     * stays: the next opcode is counted from what is left, so a PTT on made with that one goes too */
    static const uint8_t mix[] = { 0x08, 0x00, 0x08 };
    for (int i = 0; i < 3; i++)
        (void)Ft817Cat_AddDataOn(0x01, (uint8_t)CAT_IF_RS232, tick);
    (void)Ft817Cat_AddDataOn(0x00, (uint8_t)CAT_IF_USB, tick);
    CHECK(Pmr171Cat_UsbHandOff(mix, sizeof mix, tick, 1) == 1 && cat_head - cat_tail == 3, "new: %s: no PTT on is made with the serial port's cut command (%d left)", at, (int)(cat_head - cat_tail));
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

/* ---- cat-unkey-3: a CAT program and a link program on one port ---- */
static uint8_t stk_on[16], stk_off[16], stk_poll[16], ping[OPROTO_FRAME_MAX];
static size_t stk_n, stk_pn, pn;
static uint8_t said[64];                    /* the link's answers: type, and an ERROR's code, type and detail */
static size_t said_n;
static void hear(void *c, const uint8_t *f, size_t n)
{
    (void)c;
    struct oproto_msg m;
    if (said_n + 4 <= sizeof said && n >= 8 && oproto_msg_decode(f[4], f + 6, (uint16_t)(n - 8), &m) == OPE_OK) {
        said[said_n++] = f[4];
        said[said_n++] = f[4] == OP_ERROR ? m.u.error.code : 0;
        said[said_n++] = f[4] == OP_ERROR ? m.u.error.about_type : 0;
        said[said_n++] = f[4] == OP_ERROR ? m.u.error.detail : 0;
    }
}
static bool refused(size_t i) { return said_n >= 4 * i + 4 && said[4 * i] == OP_ERROR && said[4 * i + 1] == OPE_BUSY && said[4 * i + 2] == OP_HELLO && said[4 * i + 3] == OPE_WHY_CAT_KEYED; }
static const struct oproto_handlers HB = { hear, on_msg, NULL, NULL, NULL };
/* the stock CAT's parser and dispatcher: the PTT frame, by its sync; pmr_frame_poll once it is between frames */
static uint8_t sp[16];
static size_t sp_n;
static uint32_t sp_ms;
static void stock_pass(void)
{
    const bool grew = rx_tail != rx_head;
    if (grew) sp_ms = tick;
    else if (sp_n && tick - sp_ms >= 500u) sp_n = 0;
    while (rx_tail != rx_head) {
        const uint8_t b = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1u) % PMR171_RX_SIZE;
        rx_out++;
        if (sp_n < 4 && b != 0xA5) { sp_n = 0; continue; }
        if (sp_n == 4 && b == 0xA5) continue;
        if (sp_n < sizeof sp) sp[sp_n] = b;
        if (++sp_n >= 5 && sp_n == 5u + sp[4]) {
            if (sp[4] == 4 && sp[5] == 7 && sp[6] == 0) { cat_ptt_active = RadioManagement_Request_TxOnCat(); cat_ptt_iface = CAT_IF_USB; cat_ptt_at = rx_out; }
            else if (sp[4] == 4 && sp[5] == 7) { cat_ptt_active = false; RadioManagement_Request_TxOff(); }
            sp_n = 0;
        }
    }
    if (sp_n == 0) pmr_open = false;
}
static void loop1(uint32_t now) { tick = now; stock_pass(); usb_pass(now); ft817_service(); }
static void beside_open(uint32_t t)
{
    fresh();
    tick = t;
    cat_fell = ft817_fell = false;
    ft817_key_rts = rts_old = false;
    ft817_ptt_iface = CAT_IF_USB;
    ports[0].ctl = (struct opctl){ 0 };
    oproto_link_init(&ports[0].link, 0, 0, 0, 0, &HB, &ports[0]);
    ports[0].link.hello_why = link_hello_why;
    drv = true;
    said_n = sp_n = 0;
    Pmr171Cat_UsbLines(3);
}
static void host(const uint8_t *p, size_t n, uint32_t now) { tick = now; for (size_t i = 0; i < n; i += 64) Pmr171Cat_UsbReceive(p + i, (uint32_t)(n - i > 64 ? 64 : n - i)); }
static bool cat_keyed(void) { return cat_driver.cat_ptt_active || cat_ptt_active; }
static bool keyed_any(void) { return cat_keyed() || ports[0].ctl.ptt; }
/* the units of a sequence: + and - the CAT's PTT on and off, p its poll, H HELLO, P PING, B BYE, k the link keys here */
static size_t unit(char c, bool stock_cat, uint8_t *o)
{
    static const uint8_t txs[5] = { 0, 0, 0, 0, 0xF7 };
    const uint8_t *s = c == 'H' ? hello : c == 'P' ? ping : c == 'B' ? bye
        : stock_cat ? (c == '+' ? stk_on : c == '-' ? stk_off : stk_poll) : (c == '+' ? ptt_on : c == '-' ? ptt_off : txs);
    const size_t n = c == 'H' ? hn : c == 'P' ? pn : c == 'B' ? bn : stock_cat ? (c == 'p' ? stk_pn : stk_n) : 5;
    memcpy(o, s, n);
    return n;
}
/* every order, in every way it can come: joined in one packet; cut anywhere in two, a pass between or none; and each
 * unit a packet of its own, a pass between or none, by the bits of a mask. None leaves the radio keyed after the stop. */
static void orders(uint32_t t0, const char *at)
{
    static const char *const seq[] = { "+H-", "+-H", "H+-", "+HP-", "+pHp-", "+H-H", "+P-", "+B-", "+HH-", "+PH-", "H-", "+H-P", "P+H-", "BH+-", "+HB-", "+-HP", "H+p-p" };
    uint32_t t = t0;
    int runs = 0, left = 0, unheard = 0, taken = 0;
    for (int stock_cat = 0; stock_cat < 2; stock_cat++)
        for (size_t s = 0; s < sizeof seq / sizeof *seq; s++) {
            uint8_t all[256];
            size_t end[8], n = 0, u = 0;
            for (const char *c = seq[s]; *c; c++) { n += unit(*c, stock_cat, all + n); end[u++] = n; }
            const bool keyed_first = seq[s][0] == '+' && seq[s][1] == 'H';
            for (size_t cut = 0; cut < n; cut++)
                for (int between = 0; between < 2; between++) {
                    beside_open(t += 1000);
                    host(all, cut ? cut : n, t);
                    if (between) loop1(t += 2);
                    if (cut) host(all + cut, n - cut, t += 1);
                    for (int i = 0; i < 4; i++) loop1(t += 2);
                    runs++;
                    if (keyed_any() && left++ < 5) printf("  %s cat %d cut %zu of %zu pass %d\n", seq[s], stock_cat, cut, n, between);
                }
            for (unsigned mask = 0; mask < 1u << u; mask++) {
                beside_open(t += 1000);
                bool was = false;
                for (size_t i = 0; i < u; i++) {
                    host(all + (i ? end[i - 1] : 0), end[i] - (i ? end[i - 1] : 0), t += 1);
                    if (mask >> i & 1u) loop1(t += 1);
                    if (i == 1) was = keyed_any();
                }
                for (int i = 0; i < 3; i++) loop1(t += 1);   /* a stock frame handed over is read at the next look, three a pass */
                runs++;
                if (keyed_any() && left++ < 5) printf("  %s cat %d mask %x\n", seq[s], stock_cat, mask);
                /* "+HH-", the second HELLO and the stop in one pass: a stop acts before what waits ahead of it, so that HELLO finds
                 * the key-up ended, and is taken */
                const bool ended = seq[s][2] == 'H' && !(mask >> 2 & 1u);
                if (keyed_first && (mask & 3u) == 3u) { taken += !was; unheard += !refused(0) || (hellos != 0 && seq[s][3] != 'H' && !ended); }
            }
        }
    CHECK(runs > 2500 && left == 0, "%s beside: no order leaves the radio keyed after the stop (%d of %d did)", at, left, runs);
    CHECK(taken == 0 && unheard == 0, "%s beside: a HELLO over a CAT key-up is refused and ends nothing (%d, %d)", at, taken, unheard);
}
static void beside(uint32_t t0, const char *at)
{
    uint32_t t = t0;
    for (int stock_cat = 0; stock_cat < 2; stock_cat++) {
        uint8_t on[16], off[16], poll[16];
        const size_t cn = unit('+', stock_cat, on), dn = unit('-', stock_cat, off), qn = unit('p', stock_cat, poll);
        /* 1. keyed by the CAT: a HELLO is refused, the port not claimed, the key-up on; its polls and PTT off act */
        beside_open(t += 1000);
        host(on, cn, t);
        loop1(t += 1);
        CHECK(cat_keyed(), "%s beside %d: keyed", at, stock_cat);
        for (int i = 0; i < 3; i++) {
            host(hello, hn, t += 100);
            loop1(t += 1);
            CHECK(refused((size_t)i) && hellos == 0 && !rts.hello && !ports[0].link.hello && cat_keyed() && tx_offs == 0, "%s beside %d: HELLO %d refused, the key-up on", at, stock_cat, i);
        }
        host(poll, qn, t += 1);
        CHECK(!opq.open, "%s beside %d: the CAT's packets go straight to it", at, stock_cat);
        for (int i = 0; i < 12; i++) loop1(t += 1000);
        CHECK(cat_keyed() && closes == 0, "%s beside %d: no session's 5 s ends the key-up", at, stock_cat);
        host(off, dn, t += 1);
        loop1(t += 1);
        CHECK(!keyed_any() && tx_offs == 1, "%s beside %d: PTT off to unkeyed in one pass", at, stock_cat);
        host(hello, hn, t += 1);
        loop1(t += 1);
        CHECK(hellos == 1 && rts.hello && said[4 * 3] == OP_HELLO_ACK, "%s beside %d: after the over the HELLO is taken", at, stock_cat);
        /* 2. the link keys in that session: the CAT's PTT off unkeys in the pass it came in; its polls do nothing */
        ports[0].ctl.ptt = true;
        tx_offs = 0;
        host(poll, qn, t += 1);
        loop1(t += 1);
        CHECK(ports[0].ctl.ptt && tx_offs == 0, "%s beside %d: a poll in a session stops nothing", at, stock_cat);
        host(off, dn, t += 1);
        loop1(t += 1);
        CHECK(!ports[0].ctl.ptt && tx_offs == 1, "%s beside %d: a CAT PTT off in a session unkeys the link", at, stock_cat);
        cat_ptt_active = cat_driver.cat_ptt_active = true;   /* whatever keyed over that port */
        ft817_key_port = CAT_IF_USB;
        cat_ptt_iface = CAT_IF_USB;
        host(off, dn, t += 1);
        loop1(t += 1);
        CHECK(!cat_keyed(), "%s beside %d: and a CAT key-up", at, stock_cat);
        /* 3. the CAT's packets don't keep the session: it ends 5 s after the last frame, and unkeys what the port keyed */
        host(ping, pn, t += 1);
        loop1(t);
        const uint32_t last = t;
        cat_ptt_active = !(cat_driver.cat_ptt_active = !stock_cat);
        cat_ptt_iface = ft817_ptt_iface = CAT_IF_USB;
        closes = tx_offs = 0;
        while (t - last < 4900u) { host(poll, qn, t += 100); loop1(t); }
        CHECK(closes == 0 && cat_keyed(), "%s beside %d: still open under 5 s", at, stock_cat);
        ended = 0;
        host(poll, qn, t = last + 4999u);
        loop1(t);
        CHECK(closes == 0, "%s beside %d: open at 4.999 s", at, stock_cat);
        loop1(t = last + 5000u);
        CHECK(closes == 1 && !rts.hello && !keyed_any() && tx_offs == 1, "%s beside %d: closed at 5 s though the CAT sent on, and unkeyed (%d, %d)", at, stock_cat, closes, tx_offs);
        CHECK(ended == 1, "%s beside %d: 5 s of silence ends what the port's client started (%d)", at, stock_cat, ended);
        host(on, cn, t += 1);
        loop1(t += 1);
        CHECK(cat_keyed(), "%s beside %d: the port is the CAT's again", at, stock_cat);
        /* 4. a claim left by a BYE ends 5 s on: that isn't the CAT's silence, its key-up stays */
        beside_open(t += 1000);
        host(hello, hn, t);
        loop1(t += 1);
        host(bye, bn, t += 1);
        loop1(t += 1);
        host(on, cn, t += 1);
        for (int i = 0; i < 7; i++) loop1(t += 1000);
        CHECK(closes == 1 && cat_keyed() && tx_offs == 0, "%s beside %d: a BYE's old claim ending leaves the CAT's over on", at, stock_cat);
    }
    /* a PING keeps the session, a whole KISS frame too; half of one doesn't */
    static const uint8_t kf[] = { 0xC0, 0x00, 'a', 'b', 0xC0 };
    for (int k = 0; k < 3; k++) {
        beside_open(t += 1000);
        host(hello, hn, t);
        loop1(t);
        for (int i = 0; i < 3; i++) { t += 3000; if (k == 0) host(ping, pn, t); else host(kf, k == 1 ? sizeof kf : 3, t); loop1(t); }
        CHECK((closes == 0) == (k < 2), "%s beside: what keeps a session open (%d: %d)", at, k, closes);
    }
    /* frames still queued at the pass's cap aren't silence */
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t);
    hold_on = true;
    for (int i = 0; i < 4; i++) { host(ping, pn, t += 2000); loop1(t); }
    CHECK(closes == 0, "%s beside: a held drain isn't silence", at);
    hold_on = false;
    loop1(t += 1);
    CHECK(closes == 0 && rts.hello, "%s beside: nor after it", at);
    /* RTS keys: another program's over is left on, the HELLO's own opening isn't */
    for (int old = 0; old < 2; old++) {
        beside_open(t += 1000);
        cat_driver.cat_ptt_active = ft817_key_rts = true;
        rts_old = old;
        host(hello, hn, t);
        loop1(t += 1);
        CHECK(refused(0) == (old == 1) && hellos == !old, "%s beside: RTS keyed, old %d", at, old);
    }
    ft817_key_rts = rts_old = false;
    /* the serial port's or Bluetooth's key-up isn't USB's */
    beside_open(t += 1000);
    cat_driver.cat_ptt_active = true;
    ft817_key_port = CAT_IF_RS232;
    ft817_ptt_iface = CAT_IF_RS232;
    host(hello, hn, t);
    loop1(t += 1);
    CHECK(hellos == 1 && cat_keyed(), "%s beside: a key-up from the serial port doesn't refuse USB's HELLO", at);
    loop1(t += 5001u);
    CHECK(closes == 1 && cat_keyed(), "%s beside: nor does USB's silence end it", at);
    CHECK(Pmr171Cat_KeyedOn(1, 0) == 0, "%s beside: not Bluetooth's", at);
    cat_ptt_active = true;
    cat_ptt_iface = CAT_IF_BT;
    CHECK(Pmr171Cat_KeyedOn(1, 0) && !Pmr171Cat_KeyedOn(0, 0), "%s beside: Bluetooth's", at);
    CHECK(link_hello_why(&ports[1]) == OPE_WHY_CAT_KEYED && link_hello_why(&ports[0]) == 0, "%s beside: the HELLO's own port", at);
    Pmr171Cat_PortSilent(0);
    CHECK(cat_ptt_active, "%s beside: USB's silence leaves Bluetooth's", at);
    Pmr171Cat_PortSilent(1);
    CHECK(!cat_ptt_active, "%s beside: Bluetooth's own ends it", at);
    /* all queued before one pass: a HELLO behind a stock PTT on waits until the CAT has read it, and is refused */
    beside_open(t += 1000);
    host(ping, pn, t);
    host(stk_on, stk_n, t += 1);
    host(hello, hn, t += 1);
    for (int i = 0; i < 3; i++) loop1(t += 1);
    CHECK(said_n == 8 && said[0] == OP_PONG && refused(1) && cat_keyed(), "%s beside: a HELLO queued behind a stock PTT on is refused (%zu)", at, said_n / 4);
    beside_open(t += 1000);                 /* and a KISS frame there is still KISS's */
    host(ping, pn, t);
    host(stk_poll, stk_pn, t += 1);
    host(kf, sizeof kf, t += 1);
    for (int i = 0; i < 3; i++) loop1(t += 1);
    CHECK(kiss_n == 1 && rx_out != 0 && !pmr_open, "%s beside: a KISS frame queued behind a stock frame is read as one (%d)", at, kiss_n);
    /* a claim whose session another major's HELLO ended: a refused HELLO gives the port back */
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t += 1);
    ports[0].link.hello = 0;
    cat_driver.cat_ptt_active = true;
    ft817_key_port = CAT_IF_USB;
    host(hello, hn, t += 1);
    loop1(t += 1);
    const size_t took = ft_op_n;
    host((const uint8_t[]){ 0, 0, 0, 0, 0xF7 }, 5, t += 1);
    loop1(t += 1);
    CHECK(refused(1) && ft_op_n == took + 1 && cat_keyed(), "%s beside: a refused HELLO leaves the port to the CAT (%zu)", at, ft_op_n);
    /* a stop's bytes inside one of our frames or KISS's stop nothing; a joined frame can't key as FT-817 bytes */
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t);
    ports[0].ctl.ptt = true;
    struct oproto_msg m = { .type = OP_PING };
    m.u.ping.token = 0x88000000u;           /* 00 00 00 88 behind the length's 00 */
    uint8_t f[OPROTO_FRAME_MAX];
    host(f, oproto_frame_msg(&m, 0, f, sizeof f), t += 1);
    static const uint8_t ks[] = { 0xC0, 0x00, 0, 0, 0, 0, 0x88, 1, 0xC0 };
    host(ks, sizeof ks, t += 1);
    loop1(t += 1);
    CHECK(ports[0].ctl.ptt && kiss_n == 1, "%s beside: a stop's bytes inside a frame stop nothing", at);
    static const uint8_t odd[] = { 1, 2, 3, 4, 0x88 };
    host(odd, 5, t += 1);
    loop1(t += 1);
    CHECK(!ports[0].ctl.ptt, "%s beside: an FT-817 PTT off with other parameters", at);
    m.u.ping.token = 0x08000000u;           /* the frame's tenth byte 08: as FT-817 bytes, a PTT on */
    beside_open(t += 1000);
    uint8_t j[OPROTO_FRAME_MAX + 5];
    memcpy(j, ptt_off, 5);
    const size_t jn = oproto_frame_msg(&m, 1, j + 5, OPROTO_FRAME_MAX);
    CHECK(j[5 + 9] == 0x08, "%s beside: the frame's tenth byte is a PTT on's opcode", at);
    host(j, 5 + jn, t);
    loop1(t += 1);
    CHECK(tx_ons == 0 && ft_op_n == 1 && said[0] == OP_PONG, "%s beside: a frame joined behind a PTT off keys nothing, and is heard (%d, %zu)", at, tx_ons, ft_op_n);
}

/* the glue's own set-up of its ports (Pmr171Oproto_Poll's first pass): with the refusal wired in, on both */
static void set_up(void)
{
#define OP_CAPS 0u
#define OP_RXA_CAPS(k) 0u
#define Pmr171Tuner_Present() false
#define Pmr171_FirmwareName() "test"
#define caps2_now(kind) 0u
#define opctl_init(c) (*(c) = (struct opctl){ 0 })
#define opctl_share(c, get, n) ((void)(c))
#define rtsrule_init(r) ((void)(r))
#define handlers HB
#define chan_item NULL
#define chan_last NULL
    static const uint8_t pmr171_rfpath_model = 6;
    for (int bt = 0; bt < 2; bt++) {
        beside_open(1000u);
        memset(&ports[bt].link, 0, sizeof ports[bt].link);
        bool inited = false;
#include USBQ_INIT
        CHECK(inited, "set-up: run");
        cat_ptt_active = true;
        cat_ptt_iface = bt ? CAT_IF_BT : CAT_IF_USB;
        if (bt) oproto_link_rx(&ports[1].link, hello, hn, 1001u);
        else { host(hello, hn, 1001u); loop1(1002u); }
        CHECK(refused(0) && hellos == 0 && !ports[bt].link.hello && cat_ptt_active, "set-up: a HELLO over a CAT key-up on port %d is refused as the glue sets it up", bt);
    }
}

/* data never keys: random bytes behind each kind of frame in one packet, with and without a session */
static uint32_t rnd_s = 1;
static uint32_t rnd(void) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s; }
static size_t junk(uint8_t *p, size_t n)    /* one byte in four a PTT on's opcode or a zero, so that a key-up is there to take */
{
    for (size_t i = 0; i < n; i++) { const uint32_t r = rnd(); p[i] = (r & 0x700u) == 0 ? 0x08 : (r & 0x700u) == 0x100u ? 0x00 : (uint8_t)r; }
    return n;
}
static size_t kiss_junk(uint8_t *p)
{
    uint8_t d[20];
    const size_t n = junk(d, 1u + rnd() % sizeof d);
    return kiss_encode(0, KISS_DATA, d, n, p, 64);
}
enum { K_KISS, K_KISS_SPLIT, K_PING, K_BYE, K_STOCK, K_FT_KISS, K_STOCK_KISS, K_FT_LINK, KINDS };
static void data_behind(uint32_t each)
{
    static const char *const kind[KINDS] = { "a KISS frame", "a KISS frame begun a packet before", "a frame of ours", "a BYE", "a stock frame",
                                             "a KISS frame behind an FT-817 poll", "a KISS frame behind a stock frame", "a frame of ours behind an FT-817 poll" };
    static const uint8_t txs[5] = { 0, 0, 0, 0, 0xF7 };
    uint32_t all = 0, t = 1000;
    for (int k = 0; k < KINDS; k++)
        for (int open = 0; open < 2; open++) {
            if (open && k == K_BYE) continue;       /* its session is opened for each, below */
            uint32_t ons = 0, seen = 0, frames = 0;
            for (uint32_t i = 0; i < each; i++) {
                if (i % 256 == 0) {
                    beside_open(t += 10000);
                    if (open) { host(hello, hn, t); loop1(t); CHECK(rts.hello, "a session for %s", kind[k]); }
                    said_n = 0;
                }
                uint8_t p[160];
                size_t n = 0;
                t += open ? 600 : 1000;             /* a frame left open has gone idle, and the driver drops a cut command after 300 ms */
                cat_head = cat_tail = 0;
                if (open) { host(ping, pn, t); loop1(t); said_n = 0; }
                if (k == K_FT_KISS || k == K_FT_LINK) { memcpy(p, txs, 5); n = 5; }
                if (k == K_STOCK || k == K_STOCK_KISS) { memcpy(p, stk_poll, stk_pn); n = stk_pn; }
                if (k == K_BYE) { host(hello, hn, t); loop1(t); memcpy(p, bye, bn); n = bn; }
                if (k == K_PING || k == K_FT_LINK) { memcpy(p + n, ping, pn); n += pn; }
                if (k == K_KISS || k == K_KISS_SPLIT || k == K_FT_KISS || k == K_STOCK_KISS) n += kiss_junk(p + n);
                const size_t f = n;
                n += junk(p + n, n < 63 ? 1u + rnd() % (64u - (uint32_t)n) : 1);
                if (n > 64) n = 64;
                const int ons0 = tx_ons, k0 = kiss_n;
                size_t cut = k == K_KISS_SPLIT && f <= 64 ? 1u + rnd() % (uint32_t)(f - 1) : 0;
                if (cut == 5) cut = 4;              /* C0, three bytes and BB or BC alone in a packet are the FT-817's, as on master */
                if (cut) { host(p, cut, t); if (rnd() & 1u) loop1(t); }
                host(p + cut, n - cut, t += 1);
                for (int j = 0; j < 3; j++) loop1(t += 1);
                ons += (uint32_t)(tx_ons - ons0);
                frames += kiss_n != k0 || k == K_PING || k == K_BYE || k == K_STOCK || k == K_FT_LINK;
                for (size_t j = f + 4; j < n; j += 5) if (p[j] == 0x08) { seen++; break; }
                if (keyed_any()) { cat_ptt_active = cat_driver.cat_ptt_active = false; ports[0].ctl.ptt = false; }
                all++;
            }
            CHECK(ons == 0, "data behind %s, session %d: %u of %u packets keyed", kind[k], open, ons, each);
            CHECK(seen > each / 4 && frames > each / 2, "data behind %s, session %d: %u with a key-up in them, %u frames whole", kind[k], open, seen, frames);
        }
    printf("usbq: random data behind a frame, %u packets\n", all);
    CHECK(all >= 1000000u, "a million packets (%u)", all);
}
/* and what is there still reaches the CAT: its polls and stops behind a frame of ours, in one packet or cut */
static void behind_ours(void)
{
    static const uint8_t mix[] = { 0, 0, 0, 0, 0xF7, 0, 0, 0, 0, 0x08, 0, 0, 0, 0, 0x03 }, rd[] = { 0, 0, 0, 0, 0xF7, 0xC0, 0x00, 0x12, 0x34, 0xBB };
    uint8_t p[80];
    uint32_t t = 1000;
    beside_open(t);
    memcpy(p, ping, pn); memcpy(p + pn, mix, sizeof mix);
    host(p, pn + sizeof mix, t);
    loop1(t += 1);
    CHECK(tx_ons == 0 && ft_op_n == 2 && ft_ops[0] == 0xF7 && ft_ops[1] == 0x03, "behind a frame of ours: the polls act, the PTT on between them doesn't (%d, %zu)", tx_ons, ft_op_n);
    host(ptt_on, 5, t += 1);
    loop1(t += 1);
    CHECK(tx_ons == 1 && cat_keyed(), "and a PTT on in a packet of its own keys");
    memcpy(p + pn, ptt_off, 5);
    host(p, pn + 5, t += 1);
    loop1(t += 1);
    CHECK(!cat_keyed(), "a PTT off behind a frame of ours stops");
    /* a PTT on cut around our frame: gone whole, so the stop behind it is read from its start */
    beside_open(t += 1000);
    host(ptt_on, 3, t);
    memcpy(p + pn, ptt_on + 3, 2);
    host(p, pn + 2, t += 1);
    loop1(t += 1);
    CHECK(tx_ons == 0 && cat_head == cat_tail, "a PTT on cut around a frame of ours leaves nothing (%d)", (int)(cat_head - cat_tail));
    host(txs_poll, 5, t += 1);
    loop1(t += 1);
    CHECK(ft_op_n == 1 && ft_ops[0] == 0xF7, "and the next command is read from its start");
    /* the FT-817's EEPROM read at C0xx behind a poll isn't a KISS frame */
    beside_open(t += 1000);
    host(rd, sizeof rd, t);
    loop1(t += 1);
    CHECK(ft_op_n == 2 && ft_ops[1] == 0xBB && kiss_n == 0, "an EEPROM read at C0xx behind a poll (%zu)", ft_op_n);
    /* a stop behind a KISS frame, in its packet: acts, as nothing else there does */
    for (int s = 0; s < 2; s++) {
        beside_open(t += 1000);
        cat_driver.cat_ptt_active = true;
        ft817_key_port = CAT_IF_USB;
        const size_t kn = kiss_encode(0, KISS_DATA, mix, 3, p, sizeof p);
        host(p, kn + unit('-', s, p + kn), t);
        loop1(t += 1);
        CHECK(!cat_keyed() && ft_op_n == 0, "a stop behind a KISS frame (%d)", s);
    }
}

/* a stop acts in the pass after it came, whatever waits before it: more frames than a pass takes, a SET_VALUE
 * under way, the drain held; and what those frames key ends too, until the drain has passed the stop */
static void look_ahead(void)
{
    uint8_t p[80], on[OPROTO_FRAME_MAX];
    struct oproto_msg m = { .type = OP_PTT };
    m.u.ptt.on = true;
    const size_t on_n = oproto_frame_msg(&m, 1, on, sizeof on);
    uint32_t t = 1000;
    for (int s = 0; s < 2; s++) {
        const size_t dn = unit('-', s, p);
        beside_open(t += 1000);
        host(hello, hn, t);
        loop1(t);
        ports[0].link.access = OPA_CONTROL;
        host(on, on_n, t += 1);
        loop1(t += 1);
        CHECK(ports[0].ctl.ptt, "ahead %d: the link keys", s);
        for (int i = 0; i < 40; i++) host(ping, pn, t);
        host(on, on_n, t);
        host(p, dn, t);
        hold_on = true;
        said_n = 0;
        tx_offs = 0;
        loop1(t += 1);
        CHECK(said_n == 0 && !ports[0].ctl.ptt && tx_offs == 1, "ahead %d: a stop behind 41 frames not yet taken acts in the next pass (%d)", s, tx_offs);
        for (int i = 0; i < 3; i++) loop1(t += 1);
        CHECK(tx_offs == 1, "ahead %d: once, with nothing keyed (%d)", s, tx_offs);
        cat_driver.cat_ptt_active = true;       /* a CAT key-up from before the stop, read late */
        ft817_key_port = CAT_IF_USB;
        loop1(t += 1);
        CHECK(!cat_keyed() && tx_offs == 2, "ahead %d: a key-up while the stop waits ends too", s);
        hold_on = false;
        loop1(t += 1);
        CHECK(said_n / 4 >= 16 && !ports[0].ctl.ptt, "ahead %d: the PTT on queued before the stop doesn't outlast it", s);
        host(on, on_n, t += 1);
        for (int i = 0; i < 3; i++) loop1(t += 1);
        CHECK(ports[0].ctl.ptt, "ahead %d: a PTT on after the stop keys", s);
        /* one behind the stop in the same packet stays, held or not; the pass's cap may fall between the two */
        for (int held = 0; held < 2; held++) {
            memcpy(p + dn, on, on_n);
            hold_on = held;
            host(p, dn + on_n, t += 1);
            loop1(t += 1);
            hold_on = false;
            loop1(t += 1);
            CHECK(ports[0].ctl.ptt, "ahead %d: a PTT on behind the stop in its packet keys (held %d)", s, held);
        }
    }
    /* a stop dropped with its queue (the port closed, a new configuration) doesn't act on what comes after */
    host(on, on_n, t += 1);
    hold_on = true;
    host(ptt_off, 5, t);
    loop1(t += 1);
    hold_on = false;
    usbq_reset(&opq, &opq_io);
    ports[0].ctl.ptt = true;
    loop1(t += 1);
    CHECK(ports[0].ctl.ptt, "ahead: a stop dropped with the queue is forgotten");
}

/* cat-b9: frames that share a FEND between them, or not, and a CAT poll behind them in one write; then a stop. The look
 * for a stop takes the FENDs in pairs or shared, so whatever the count the stop is seen, and the link's over ends */
static void fends(uint32_t t)
{
    uint8_t p[200];
    static const uint8_t poll[5] = { 0, 0, 0, 0, 0xF7 }, inner[7] = { 'x', 0, 0, 0, 0, 0x88, 'y' };
#define KEYED_IN_SESSION() do { beside_open(t += 1000); host(hello, hn, t); loop1(t); ports[0].link.access = OPA_CONTROL; ports[0].ctl.ptt = true; } while (0)
    for (int s = 0; s < 2; s++)
        for (int frames = 1; frames <= 5; frames++)
            for (int shared = 0; shared < 2; shared++)
                for (int way = 0; way < 4; way++) {     /* bit 0 a poll behind them, bit 1 the stop in the same write */
                    size_t n = 0;
                    for (int f = 0; f < frames; f++) {
                        if (f == 0 || !shared) p[n++] = 0xC0;
                        p[n++] = 0;
                        for (int i = 0; i < 4; i++) p[n++] = (uint8_t)('a' + i);
                        p[n++] = 0xC0;
                    }
                    if (way & 1) { memcpy(p + n, poll, 5); n += 5; }
                    KEYED_IN_SESSION();
                    if (way & 2) n += unit('-', s, p + n);
                    host(p, n, t += 1);
                    loop1(t);
                    if (!(way & 2)) {
                        CHECK(ports[0].ctl.ptt, "fends: %d frames and a poll are no stop (%d, %d)", frames, shared, way);
                        n = unit('-', s, p);
                        host(p, n, t += 1);
                        loop1(t);
                    }
                    CHECK(!ports[0].ctl.ptt, "fends: a stop behind %d frames %s FENDs, way %d (%d)", frames, shared ? "sharing" : "with their own", way, s);
                }
    /* call signs with many a D, 88 in a frame, are no stop: in a frame that shares the FEND before it; in one with its own
     * behind a poll that the last write had joined to a frame; and in the packet behind a full one that ends on the FEND */
    for (int way = 0; way < 3; way++) {
        size_t n = 0;
        KEYED_IN_SESSION();
        p[n++] = 0xC0; p[n++] = 0; while (n < (way == 2 ? 63u : 3u)) p[n++] = 'a';
        p[n++] = 0xC0;
        if (way == 1) {
            memcpy(p + n, poll, 5);
            host(p, n + 5, t += 1);
            p[0] = 0xC0;
            n = 1;
        } else if (way == 2) {
            host(p, n, t += 1);
            loop1(t);
            n = 0;
        }
        p[n++] = 0; memset(p + n, 0x88, 12); n += 12; p[n++] = 0xC0;
        host(p, n, t += 1);
        loop1(t);
        CHECK(ports[0].ctl.ptt, "fends: a call sign's D is no stop (%d)", way);
        host(ptt_off, 5, t += 1);
        loop1(t);
        CHECK(!ports[0].ctl.ptt, "fends: and the stop behind it acts (%d)", way);
    }
    /* a stop whose first four bytes aren't zeros, behind a frame: in its write, behind a poll there, with one more frame
     * behind it, cut in two, in the write behind; 6: its write fills the packet, so the next command shows it */
    for (int way = 0; way < 7; way++) {
        static const uint8_t odd[5] = { 0x14, 0x07, 0x40, 0x01, 0x88 };
        size_t n = 0;
        KEYED_IN_SESSION();
        p[n++] = 0xC0; p[n++] = 0; while (n < (way == 6 ? 58u : 3u)) p[n++] = 'a';
        p[n++] = 0xC0;
        if (way == 1 || way == 4 || way == 5) { memcpy(p + n, poll, 5); n += 5; }
        if (way == 3) { memcpy(p + n, odd, 2); n += 2; }
        if (way >= 3 && way <= 5) { host(p, n, t += 1); loop1(t); n = 0; }
        if (way == 3) { memcpy(p, odd + 2, 3); n = 3; }
        else if (way == 5) { memcpy(p, poll, 5); memcpy(p + 5, odd, 5); n = 10; }
        else { memcpy(p + n, odd, 5); n += 5; }
        if (way == 2) { p[n++] = 0xC0; p[n++] = 0; p[n++] = 'b'; p[n++] = 0xC0; }
        host(p, n, t += 1);
        loop1(t);
        if (way == 6) {
            CHECK(n == 64 && ports[0].ctl.ptt, "fends: a full packet may go on");
            host(poll, 5, t += 1);
            loop1(t);
        }
        CHECK(!ports[0].ctl.ptt, "fends: a stop with a frequency in it, behind a frame (%d)", way);
    }
    /* there it counts only in whole commands, and a PTT on behind it, or the 88 in another place, is no stop */
    for (int way = 0; way < 3; way++) {
        static const uint8_t no[3][11] = { { 0x14, 7, 0x40, 1, 0x88, 1, 1, 1, 1, 0x08 }, { 0x14, 7, 0x40, 1, 0x88, 1 }, { 0x14, 7, 0x40, 0x88, 1 } };
        static const uint8_t len[3] = { 10, 6, 5 };
        KEYED_IN_SESSION();
        p[0] = 0xC0; p[1] = 0; p[2] = 'a'; p[3] = 0xC0;
        memcpy(p + 4, no[way], len[way]);
        host(p, 4u + len[way], t += 1);
        loop1(t);
        CHECK(ports[0].ctl.ptt, "fends: no stop behind a frame (%d)", way);
    }
    /* sixteen or more bytes up to the next FEND can be a frame the radio sends: its data */
    KEYED_IN_SESSION();
    p[0] = 0xC0; p[1] = 0; p[2] = 'a'; p[3] = 0xC0; p[4] = 0; memset(p + 5, 0x88, 19); p[24] = 0xC0;
    host(p, 25, t += 1);
    loop1(t);
    CHECK(ports[0].ctl.ptt, "fends: a frame of 20 bytes is no stop");
    /* a full packet that ends on the FEND, taken and the queue settled; the next goes on, and a stop is joined to its end */
    KEYED_IN_SESSION();
    p[0] = 0xC0; p[1] = 0; memset(p + 2, 'a', 61); p[63] = 0xC0;
    host(p, 64, t += 1);
    loop1(t); loop1(t += 1);
    p[0] = 0; memset(p + 1, 'b', 20); p[21] = 0xC0; memcpy(p + 22, ptt_off, 5);
    host(p, 27, t += 1);
    loop1(t);
    CHECK(!ports[0].ctl.ptt, "fends: a stop joined to a frame that shares the FEND of a full packet");
    /* a write that isn't full cuts a KISS frame that shares its FEND with the one before, or comes behind that one and a poll:
     * the next FEND ends it, and the stop joined behind acts */
    for (int way = 0; way < 2; way++) {
        size_t n = 0;
        KEYED_IN_SESSION();
        p[n++] = 0xC0; p[n++] = 0; p[n++] = 'a'; p[n++] = 0xC0;
        if (way) { memcpy(p + n, poll, 5); n += 5; p[n++] = 0xC0; }
        p[n++] = 0; p[n++] = 'b';
        host(p, n, t += 1);
        loop1(t);
        n = 0;
        p[n++] = 'c'; p[n++] = 'd'; p[n++] = 0xC0;
        memcpy(p + n, ptt_off, 5); n += 5;
        host(p, n, t += 1);
        loop1(t);
        CHECK(!ports[0].ctl.ptt, "fends: a stop behind a frame that a write cut (%d)", way);
    }
    /* 0.6 s on nothing is open: a frame's data joined behind a poll is data */
    {
        KEYED_IN_SESSION();
        p[0] = 0xC0; p[1] = 0; p[2] = 'a'; p[3] = 0xC0;
        memcpy(p + 4, poll, 5);
        host(p, 9, t += 1);
        loop1(t);
        memcpy(p, poll, 5);
        p[5] = 0xC0; p[6] = 0; p[7] = 'b';
        memcpy(p + 8, ptt_off, 5);
        p[13] = 'c'; p[14] = 0xC0;
        host(p, 15, t += 600);
        loop1(t);
        CHECK(ports[0].ctl.ptt, "fends: a write's cut frame is over after 0.5 s");
    }
    /* a frame's data with a PTT off in it is still data: in one frame; in the next one, FENDs back to back; behind a
     * poll in the next packet; in a frame of ours right behind a KISS frame; and behind a write that joined a poll to one */
    for (int way = 0; way < 5; way++) {
        size_t n = 0;
        KEYED_IN_SESSION();
        if (way >= 1) {
            const uint8_t one[4] = { 0xC0, 0, 'a', 0xC0 };
            memcpy(p, one, 4);
            n = 4;
            if (way == 2) { host(p, n, t += 1); memcpy(p, poll, 5); n = 5; }
            if (way == 4) { memcpy(p + n, poll, 5); host(p, n + 5, t += 1); n = 0; }
        }
        if (way != 3) {
            p[n++] = 0xC0; p[n++] = 0; memcpy(p + n, inner, 7); n += 7; p[n++] = 0xC0;
        } else {
            uint8_t *f = p + n;
            f[0] = 0xC3; f[1] = 0x5A; f[2] = 7; f[3] = 0; f[4] = 0x7E; f[5] = 1;
            memcpy(f + 6, inner, 7);
            f[13] = f[14] = 0x55;
            n += 15;
        }
        host(p, n, t += 1);
        loop1(t);
        CHECK(ports[0].ctl.ptt, "fends: a PTT off inside a frame's data is data (%d)", way);
        host(ptt_off, 5, t += 1);
        loop1(t);
        CHECK(!ports[0].ctl.ptt, "fends: and the stop behind it acts (%d)", way);
    }
}

/* review-cat-unkey-3's broken copies that no case caught */
static void review_6(void)
{
    uint32_t t = 1000;
    uint8_t p[16];
    /* a PTT on unread behind a PTT off: the key-up goes on, a HELLO is refused */
    beside_open(t);
    host(ptt_on, 5, t);
    loop1(t += 1);
    memcpy(p, ptt_off, 5); memcpy(p + 5, ptt_on, 5);
    host(p, 10, t += 1);
    CHECK(Pmr171Cat_KeyedOn(0, 0), "an over that ends and begins again in the bytes unread is a key-up");
    host(hello, hn, t += 1);
    tick = t += 1;
    usb_pass(t);
    CHECK(refused(0) && hellos == 0, "and refuses a HELLO");
    host(p, 5, t += 1);
    CHECK(!Pmr171Cat_KeyedOn(0, 0), "a PTT off unread behind them ends it");
    beside_open(t += 1000);
    for (int i = 0; i < 5; i++) (void)Ft817Cat_AddDataOn(ptt_on[i], (uint8_t)CAT_IF_RS232, t);
    CHECK(!Pmr171Cat_KeyedOn(0, 0) && Ft817Cat_KeyedNext((uint8_t)CAT_IF_RS232), "a PTT on unread from the serial port isn't USB's");
    /* a cut FT-817 command in a session is dropped after 300 ms, as the driver does: a stop with other parameters */
    for (int late = 0; late < 2; late++) {
        beside_open(t += 1000);
        host(hello, hn, t);
        loop1(t);
        ports[0].ctl.ptt = true;
        host((const uint8_t[]){ 1, 2 }, 2, t += 1);
        loop1(t);
        host((const uint8_t[]){ 1, 2, 3, 4, 0x88 }, 5, t += late ? 301 : 300);
        loop1(t);
        CHECK(ports[0].ctl.ptt == !late, "a stop %s 300 ms behind a cut command (%d)", late ? "over" : "within", ports[0].ctl.ptt);
    }
    /* half a frame of ours or KISS's, then a stop: the frame's until 500 ms of quiet or bytes lost end it, as the decoders have it */
    for (int k = 0; k < 2; k++)
        for (int way = 0; way < 3; way++) {     /* 499 ms on, 500 ms on, 1 ms on behind a gap */
            static const uint8_t half[2][4] = { { 0xC3, 0x5A, 0x40, 0x00 }, { 0xC0, 0x00, 'a', 'b' } };
            beside_open(t += 1000);
            host(hello, hn, t);
            loop1(t);
            ports[0].ctl.ptt = true;
            host(half[k], 4, t += 1);
            loop1(t);
            if (way == 2) Q.gap[Q.head >> 3] |= (uint8_t)(1u << (Q.head & 7u));
            host(ptt_off, 5, t += way == 0 ? 499 : way == 1 ? 500 : 1);
            loop1(t);
            CHECK(ports[0].ctl.ptt == (way == 0), "a stop behind half a frame (%d, %d)", k, way);
        }
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t);
    ports[0].ctl.ptt = true;
    host((const uint8_t[]){ 9, 0, 1, 0, 0, 0, 0x88 }, 7, t += 1);
    loop1(t);
    CHECK(ports[0].ctl.ptt, "four zeros in all, three before the 88, and no command's end: no stop");
    /* a stop from before a new configuration isn't read, as nothing from before it is */
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t);
    host(ptt_off, 5, t += 1);
    usbq_new(&opq);                         /* the interrupt's, just as the main loop's drain begins */
    tx_offs = 0;
    (void)usbq_pass(&opq, &opq_io, &op_rx_ms);
    CHECK(tx_offs == 0, "a stop from before a new configuration");
    usbq_reset(&opq, &opq_io);
    /* a stop on USB leaves Bluetooth's key-up, and the serial port's */
    beside_open(t += 1000);
    host(hello, hn, t);
    loop1(t);
    cat_ptt_active = true;
    cat_ptt_iface = CAT_IF_BT;
    cat_driver.cat_ptt_active = true;
    ft817_key_port = CAT_IF_RS232;
    host(ptt_off, 5, t += 1);
    loop1(t += 1);
    CHECK(cat_ptt_active && cat_driver.cat_ptt_active, "a stop on USB leaves the other ports' CAT key-ups (%d, %d)", cat_ptt_active, cat_driver.cat_ptt_active);
}

/* link-clock-2: a KISS frame in two packets, the first stamped d ms after the pass read its now: the pass must not take the
 * frame for idle, or the second packet's data is read as the CAT's, and a PTT off among it ends the transmission */
static void newer(uint32_t t, uint32_t d, const char *at)
{
    uint8_t f[80];
    memset(f, 'A', sizeof f);
    f[0] = KISS_FEND;
    f[1] = 0;
    memcpy(f + USBQ_PKT + 2, ptt_off, sizeof ptt_off);
    f[sizeof f - 1] = KISS_FEND;
    beside_open(t);
    host(ptt_on, sizeof ptt_on, t += 2);
    loop1(t += 2);
    CHECK(keyed_any(), "%s: the CAT program transmits", at);
    const int n = kiss_n;
    t += 10;
    host(f, USBQ_PKT, t + d);
    usb_pass(t);
    CHECK(opq.open, "%s: %u ms newer: the frame is still open", at, (unsigned)d);
    host(f + USBQ_PKT, sizeof f - USBQ_PKT, t += d + 1);
    loop1(t += 2);
    CHECK(keyed_any() && kiss_n == n + 1, "%s: %u ms newer: its data ends no transmission", at, (unsigned)d);
}

int main(int argc, char **argv)
{
    struct oproto_msg m = { .type = OP_HELLO };
    m.u.hello.major = 1; m.u.hello.max_payload = 256;
    hn = oproto_frame_msg(&m, 1, hello, sizeof hello);
    m = (struct oproto_msg){ .type = OP_BYE };
    bn = oproto_frame_msg(&m, 2, bye, sizeof bye);
    m = (struct oproto_msg){ .type = OP_PING };
    m.u.ping.token = 0x01020304u;
    pn = oproto_frame_msg(&m, 3, ping, sizeof ping);
    stk_n = cat_frame_build(stk_on, 0x07, (const uint8_t[]){ 0 }, 1);
    (void)cat_frame_build(stk_off, 0x07, (const uint8_t[]){ 1 }, 1);
    stk_pn = cat_frame_build(stk_poll, 0x0B, NULL, 0);
    CHECK(hn > 0 && bn > 0 && pn > 0 && stk_n == 9 && stk_pn == 8, "frames built");
    set_up();
    behind_ours();
    for (uint32_t d = 0; d < 4; d++) {
        newer(1000u, d, "t=1000");
        newer(0xFFFFFFFFu - 14u, d, "t~2^32");
    }
    look_ahead();
    review_6();
    fends(1000);
    data_behind(argc > 1 ? (uint32_t)atoi(argv[1]) : 70000u);
    beside(1000u, "t=1000");
    beside(0xFFFFF000u, "t~2^32");
    orders(1000u, "t=1000");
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
