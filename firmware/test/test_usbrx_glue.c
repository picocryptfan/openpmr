/* SPDX-License-Identifier: GPL-3.0-or-later
 * usb-rx-flow: no byte from the computer is dropped on the USB serial port. The real code from the
 * endpoint to every reader, cut out of the sources (the Makefile): CDC_Receive_FS, the wait for room
 * and the answers' ring (usbd_cdc_if.c), the interrupt's routing, the stock CAT's ring and the main
 * loop's service (pmr171_cat_glue.c), the FT-817 driver's buffer, and its old-data rule
 * (cat_driver.c, pmr171_ft817.c), the link's queue and pass (usbq.c, pmr171_oproto_glue.c) and
 * KISS. Modelled: the endpoint (one packet each time it is asked for, else the computer waits), a
 * computer that sends as fast as it can (16 packets a ms), and a main loop that is slow or held.
 * An interrupt can land wherever the code unmasks them, reads the clock or is in a reader.
 * -DUSBRX_OLD builds it on sources from before the change, which must fail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "usbq.h"
#include "kissport.h"
#include "kiss.h"
#include "oproto.h"
#include "cat_dispatch.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 60) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)
#define __IO volatile
#define PMR171_BOARD
#define PMR171_CAT
#define PMR171_USB_PKT 64u

/* ---- the computer and the endpoint */
static uint32_t tick, primask;
static void irq_point(void);
static uint32_t __get_PRIMASK(void) { return primask; }
static void __disable_irq(void) { primask = 1; }
static void __set_PRIMASK(uint32_t v) { primask = v; if (!v) irq_point(); }
static uint32_t HAL_GetTick(void) { irq_point(); return tick; }

#define USBD_OK 0
#define USBD_FAIL 2
#define USBD_STATE_CONFIGURED 3
#define USBD_STATE_SUSPENDED 4
#define CDC_OUT_EP 1
#define CDC_DATA_FS_OUT_PACKET_SIZE 64
#define CDC_DATA_FS_IN_PACKET_SIZE 64
typedef struct { uint8_t dev_state; } USBD_HandleTypeDef;
static USBD_HandleTypeDef hUsbDeviceFS;
static uint8_t *out_buf, *in_buf;
static bool armed, in_flight, reads = true;
static uint16_t in_len;
static bool deaf;                           /* the endpoint's clock is off: what is written to it is lost */
static int asks;
static int doubles, bad_state;              /* asked for twice, or while suspended or not set up */
static uint8_t rx_host[1u << 17];           /* what the computer read */
static size_t rx_host_n;
static int USBD_LL_PrepareReceive(USBD_HandleTypeDef *d, uint8_t ep, uint8_t *b, uint16_t n)
{
    (void)ep; (void)n;
    doubles += armed;
    bad_state += d->dev_state != USBD_STATE_CONFIGURED;
    asks++;
    if (deaf) return 0;
    out_buf = b;
    armed = true;
    return 0;
}
__attribute__((unused)) static int CDC_Rx_Idle(void) { return !armed; }   /* the endpoint's registers, usbd_cdc_if.c */
static uint8_t *tx_p; static uint16_t tx_n;
static void USBD_CDC_SetTxBuffer(USBD_HandleTypeDef *d, uint8_t *b, uint16_t n) { (void)d; tx_p = b; tx_n = n; }
static void USBD_CDC_SetRxBuffer(USBD_HandleTypeDef *d, uint8_t *b) { (void)d; out_buf = b; }
static void USBD_CDC_TransmitPacket(USBD_HandleTypeDef *d) { (void)d; in_buf = tx_p; in_len = tx_n; in_flight = true; }
__attribute__((unused)) static void USBD_CDC_ReceivePacket(USBD_HandleTypeDef *d) { (void)USBD_LL_PrepareReceive(d, CDC_OUT_EP, out_buf, 64); }

/* ---- what the cut-outs use */
typedef enum { CAT_DISCONNECTED = 0, CAT_CONNECTED } CatInterfaceState;
static CatInterfaceState CatDriver_GetInterfaceState(void) { return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED ? CAT_CONNECTED : CAT_DISCONNECTED; }
static struct { uint32_t lastbufferadd_time; bool cat_ptt_active; } cat_driver;
static struct { uint32_t sysclock; uint8_t dmod_mode, txrx_mode; } ts;
#define TRX_MODE_TX 1
#define DEMOD_CW 3
enum { CAT_INIT, CAT_CAT };
static struct { int state; } ft817;
int CatDriver_InterfaceBufferAddData(uint8_t c);
void Pmr171Cat_UsbReceive(const uint8_t *buf, uint32_t len);
int Pmr171Cat_UsbRoom(void);
void Pmr171Cat_UsbNew(void);
static bool was_connected, cat_ptt_active;
static int tx_offs, tx_ons, notes;           /* notes: code 73 */
static uint32_t off_ms;                     /* when the last PTT off was acted on */
static void RadioManagement_Request_TxOff(void) { tx_offs++; off_ms = tick; }
__attribute__((unused)) static void RadioManagement_Request_TxOffCmd(void) { RadioManagement_Request_TxOff(); }   /* #353's, once merged */
static void RadioManagement_TailLinkGone(uint8_t by) { (void)by; }   /* test_pttend */
static int Pmr171CwText_Cat(void) { return 0; }   /* cat-cwtext: CAT's CW text: test_catptt_glue */
static void Pmr171Update_LinkGone(int port) { (void)port; }   /* test_usbq, test_fwupdate_glue */
static bool RadioManagement_IsTxDisabled(void) { return false; }
static void Pmr171Ptt_LinkPress(void) {}   /* #368: a send to stop is test_pttstop_glue's */
enum { TXR_PTT_LATE = 73 };
__attribute__((unused)) static void Pmr171TxRefuse_Note(uint8_t why) { notes += why == TXR_PTT_LATE; }
#ifdef USBRX_376                            /* the sources before fix-376 */
void Pmr171Cat_UsbResumed(void);
#define CatDriver_PttOnCommand() CatDriver_CatEnableTX(true)
#else
void Pmr171Cat_UsbResumed(uint32_t held_ms);
int Pmr171Cat_PttLate(uint8_t port, uint32_t at_ms, int fell, int keyed);
bool Ft817Cat_PttLate(void);
#endif
bool Ft817Cat_TxOnCat(void);
#define RadioManagement_Request_TxOnCat Ft817Cat_TxOnCat
#include "usbrx_defs.h"
#include "usbrx_cdc.c"
#include "usbrx_drv.c"
#undef RadioManagement_Request_TxOnCat
#define Ft817Cat_InterfaceBufferAddData CatDriver_InterfaceBufferAddData
static volatile uint8_t ft817_port;
static void cat_from(enum cat_iface port) { (void)port; }   /* its own test: test_gpsout.c */
static struct { uint8_t dev_state; } pmr171_ft817_link;
static struct cat_ctx ctx;
static bool RadioManagement_Request_TxOnCat(void) { tx_ons++; return true; }
static void cat_tx_idle(void) {}   /* 120 s with no poll: test_catptt_glue */
static uint32_t idle_n, idle_ms;            /* its look at the bytes */
__attribute__((unused)) static bool CatDriver_PTTKeyPressed(void) { return false; }
static bool Ft817Cat_CatPttActive(void) { return cat_driver.cat_ptt_active; }
static void Ft817Cat_HandleProtocol(void);
typedef bool uhsdr_bool;
static int Pmr171Uart_Send(const uint8_t *b, uint32_t n) { (void)b; (void)n; return 1; }
static int Pmr171Bt_Send(const uint8_t *b, uint32_t n) { (void)b; (void)n; return 1; }
/* cat-unkey-3: what the CAT's and the link's sides call of each other */
void Pmr171Oproto_CatStop(int port);
uint32_t Pmr171Cat_LinkAt(const uint8_t *p, uint32_t n);
int Pmr171Cat_KeyedOn(int bt, int rts_held);
void Pmr171Cat_UsbStop(void);
void Pmr171Cat_PortSilent(int bt);
#define PMR171_FT817_ROOM 511u
int Pmr171Oproto_UsbQueued(void);
int Pmr171Oproto_UsbReceive(const uint8_t *buf, uint32_t len);
uint32_t Pmr171Oproto_UsbRoom(void);
#ifdef USBRX_376
void Pmr171Oproto_UsbResumed(void);
#else
void Pmr171Oproto_UsbResumed(uint32_t held_ms);
#endif
void Pmr171Oproto_UsbNew(void);
void Pmr171Oproto_UsbLines(uint16_t wValue);
static void Pmr171Oproto_Poll(int connected);
static void Pmr171Oproto_PassStart(void);
static void Pmr171Pll_Poll(void) {}
static void Pmr171Cat_Init(void) {}
static void broadcast_poll(void) {}   /* test_broadcast */
static void Pmr171About_TxPoll(void) {}   /* test_firsttx */
static void cw_told_pass(void) {}   /* the code CW was told by: test_modeset_glue */
static bool cat_kept_now(void) { return false; }   /* the CAT mode's hold (test_catfreq_glue) */
static void Pmr171Chan_Poll(void) {}
static void Pmr171Bt_Poll(void) {}
static void Pmr171Fm_Poll(void) {}
static void Pmr171Compass_Poll(void) {}
static void Pmr171Lights_Poll(void) {}
static void Pmr171Nor_Poll(void) {}
static void Pmr171Crypt_Tick(void) {}
static int serial_n;                        /* FT-817 commands the serial port brings each pass */
static bool serial_on;                      /* and a PTT on, once */
static int config_mid;                      /* a new configuration inside the pass: 1 before the FT-817 driver, 2 at a link message */
static void config(void);
static void rs232_poll(void);
static void cat_link_gone(enum cat_iface i);
static void cat_dtr_gone(bool ft817);
static void cat_usb_service(void);
#include "usbrx_ft817.c"
#include "usbrx_cat.c"
/* usbd_conf.c's callbacks: the bus sleeps and wakes. The clock stopped is the endpoint deaf */
typedef struct { uint32_t GUSBCFG; } usb_regs_t;
static usb_regs_t usb_regs;
#define USB_OTG_GUSBCFG_TRDT_Pos 10u
#define USB_OTG_GUSBCFG_TRDT (0xFu << USB_OTG_GUSBCFG_TRDT_Pos)
typedef struct { void *pData; struct { int low_power_enable, speed; } Init; usb_regs_t *Instance; } PCD_HandleTypeDef;
static struct { uint32_t SCR; } scb, *const SCB = &scb;
#define SCB_SCR_SLEEPDEEP_Msk 4u
#define SCB_SCR_SLEEPONEXIT_Msk 2u
#define __HAL_PCD_GATE_PHYCLOCK(h)   ((void)(h), deaf = true)
#define __HAL_PCD_UNGATE_PHYCLOCK(h) ((void)(h), deaf = false)
static int woke_deaf;                       /* told of the resume with the clock still off */
static void USBD_LL_Suspend(USBD_HandleTypeDef *d) { d->dev_state = USBD_STATE_SUSPENDED; }
static void USBD_LL_Resume(USBD_HandleTypeDef *d) { woke_deaf += deaf; d->dev_state = USBD_STATE_CONFIGURED; }
typedef enum { USBD_SPEED_HIGH, USBD_SPEED_FULL } USBD_SpeedTypeDef;
enum { PCD_SPEED_HIGH, PCD_SPEED_FULL };
static void USBD_LL_SetSpeed(USBD_HandleTypeDef *d, USBD_SpeedTypeDef s) { (void)d; (void)s; }
static void USBD_LL_Reset(USBD_HandleTypeDef *d) { woke_deaf += deaf; d->dev_state = 1; }   /* USBD_STATE_DEFAULT */
void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd);
void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *hpcd);
void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *hpcd);
#include "usbrx_pcd.c"

static struct usbq opq;
static volatile uint32_t op_rx_ms, op_lines;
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
static bool op_dtr;
static int work, kiss_n, kiss_bad, closes;
static uint32_t kiss_refused;
#define PASS_FRAMES 8                       /* MW_PASS_FRAMES */
static int setting;                         /* passes a SET_VALUE still takes: 1000 steps, 16 a pass while TX is on */
static bool port_hold(const struct op_port *p) { return p == &ports[0] && (work >= PASS_FRAMES || setting); }
static int early;                           /* frames sent on with a stock frame before them not read yet */
static int Pmr171Aprs_SendKiss(int port, const uint8_t *f, uint16_t n)
{
    early += rx_tail != rx_head;
    (void)port;
    kiss_bad += n != 250 || f[0] != (uint8_t)kiss_n;
    for (int i = 1; i < n; i++) kiss_bad += f[i] != (uint8_t)(kiss_n + i);
    kiss_n++;
    return 0;
}
static void streams_off(void) {}
static void link_keys_off(void) {}
static void Pmr171Sstv_SessionEnd(int port) { (void)port; }
static void Pmr171WsprTx_LinkGone(int port) { (void)port; }   /* its own test: wsprsend.h */
static void runs_gone(int port) { (void)port; }   /* its own test: test_send_glue.c */
static void Pmr171Aprs_KissClosed(int port) { (void)port; }
static void Pmr171Menu_SetCancel(void) {}
static int opctl_lines(struct opctl *c, struct oproto_link *l, uint32_t count) { (void)l; c->lines = count; closes++; return 0; }
static bool rtsrule_lines(void *r, bool dtr, bool rtsl, uint32_t now) { (void)r; (void)rtsl; (void)now; if (!dtr) rts.hello = false; return false; }
static bool rtsrule_idle(void *r, uint32_t rx, uint32_t now) { (void)r; return rts.hello && now - rx >= 5000u; }
static void rtsrule_close(void *r) { (void)r; rts.hello = false; }
#define Pmr171Aprs_KissAccess(s) ((void)(s), 0)
#define run(x) ((void)(x))
static bool rtsrule_holds(void *r, uint32_t at) { (void)r; (void)at; return false; }
static const bool inited = true;
static int opctl_stopped(struct opctl *c, struct oproto_link *l, uint32_t now) { (void)c; (void)l; (void)now; return 0; }   /* test_usbq, test_opctl */
#include "usbrx_link.c"
#ifdef USBRX_OLD                            /* before: nobody waits for room */
static void CDC_Rx_Poll(void) {}
static void CDC_Rx_Start(void) { USBD_CDC_ReceivePacket(&hUsbDeviceFS); }
static int CDC_Rx_IsHeld(void) { return 0; }
#endif

/* ---- the readers' far side: what each took, in order */
static uint8_t ft[1u << 15];
static size_t ft_n, ft_usb;                 /* ft_usb: USB's bytes in what the driver took */
static int stock_n, stock_bad, link_n, link_bad, reply_len, link_ons, link_drops;
static uint32_t drop_ms;                    /* when the link's keep-alive ended its PTT */
static uint8_t link_seq;
static int texts;                           /* 0x08 frames read as the stock's: each would send CW text */
static void stock_frame(const cat_frame_t *f)
{
    if (f->cmd == 0x08) {
        texts++;
        return;
    }
    if (f->cmd == 0x07) {                   /* the stock's PTT set, as the glue's dispatcher */
        glue_set_ptt(f->data[0] == 0);
        return;
    }
    stock_bad += f->data_len != 5 || f->data[0] != (uint8_t)stock_n || f->data[1] != (uint8_t)(stock_n >> 8);
    stock_n++;
    if (reply_len) {
        uint8_t r[256], b[300];
        memset(r, (uint8_t)stock_n, sizeof r);
        const size_t n = cat_frame_build(b, 0x0B, r, (size_t)reply_len);
        glue_send(CAT_IF_USB, b, n);
    }
}
void cat_rx(struct cat_ctx *c, enum cat_iface iface, const uint8_t *data, size_t len)
{
    cat_frame_t f;
    const uint32_t now = tick;
    c->active = iface;
    irq_point();
    for (size_t k = 0; k < len; k++)
        for (bool got = cat_parser_feed_at(&c->parser[iface], data[k], now, &f); got; got = cat_parser_next(&c->parser[iface], &f))
            stock_frame(&f);
}
/* cat_driver.c's loop: the states, the old-data rule, whole commands */
static void Ft817Cat_HandleProtocol(void)
{
    uint8_t cmd[5];
    if (pmr171_ft817_link.dev_state != USBD_STATE_CONFIGURED) {
        if (ft817.state != CAT_INIT) { cat_buffer_reset(); ft817.state = CAT_INIT; }
        return;
    }
#ifdef USBRX_376
    if (ft817.state == CAT_INIT) cat_driver_sync_data(true);
    ft817.state = CAT_CAT;
    cat_driver_sync_data(false);
#else
    ft817.state = CAT_CAT;
    cat_driver_sync_data();
#endif
    for (;;) {
        const int32_t at = cat_tail;
        if (!CatDriver_InterfaceBufferGetData(cmd, 5)) break;
        for (int k = 0; k < 5; k++) ft_usb += (ft817_tag[(at + k) % CAT_BUFFER_SIZE] & 0x7F) == CAT_IF_USB;
        irq_point();
        if (cmd[4] == 0x08) { CatDriver_PttOnCommand(); continue; }
        if ((ft817_tag[(cat_tail + CAT_BUFFER_SIZE - 1) % CAT_BUFFER_SIZE] & 0x7F) != CAT_IF_USB) continue;
        if (cmd[4] == 0x88) CatDriver_CatEnableTX(false);
        else if (ft_n + 5 <= sizeof ft) { memcpy(ft + ft_n, cmd, 5); ft_n += 5; }
    }
}
static void rs232_poll(void)
{
#ifdef USBRX_376
#define SERIAL_AT
#else
#define SERIAL_AT , pass_was_ms
#endif
    for (int i = 0; i < serial_n * 5; i++) (void)ft817_put(CAT_IF_RS232, 0 SERIAL_AT);
    for (int i = 0; serial_on && i < 5; i++) (void)ft817_put(CAT_IF_RS232, i == 4 ? 0x08 : 0 SERIAL_AT);
    serial_on = false;
    if (config_mid == 1) { config_mid = 0; config(); }
}
static void on_msg(void *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    (void)c; (void)l;
    early += rx_tail != rx_head;
    work++;
    if (m->type == OP_HELLO) { rts.hello = true; usbq_hello(&opq, &opq_io); }
    else if (m->type == OP_BYE) usbq_bye(&opq, &opq_io);
    else if (m->type == OP_PTT) { if (!m->u.ptt.on) RadioManagement_Request_TxOff(); else { link_ons++; oproto_link_ptt_result(l, seq, true, 0, 0, HAL_GetTick()); } }
    else { link_bad += seq != link_seq; link_seq = (uint8_t)(seq + 1); link_n++; }
    if (config_mid == 2) { config_mid = 0; config(); }
    irq_point();
}
static int refused_listen;                  /* PTT_STATE off, reason 2: the link has no control */
static void sent(void *c, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    (void)c; (void)seq;
    refused_listen += type == OP_PTT_STATE && n >= 2 && p[0] == 0 && p[1] == OPP_LISTEN_ONLY;
}
static void send_stub(void *c, const uint8_t *f, size_t n)
{
    static struct oproto_dec d;
    (void)c;
    oproto_dec_init(&d);
    for (size_t i = 0; i < n; i++) (void)oproto_dec_feed(&d, f[i], 0, sent, NULL);
}
static void on_drop(void *c, struct oproto_link *l, uint8_t reason) { (void)c; (void)l; (void)reason; link_drops++; drop_ms = tick; }
static const struct oproto_handlers H = { send_stub, on_msg, on_drop, NULL, NULL };
static void Pmr171Oproto_PassStart(void) { work = 0; setting -= setting != 0; }
static void Pmr171Oproto_Poll(int connected)
{
    if (connected) { usb_pass(HAL_GetTick()); oproto_link_tick(&ports[0].link, tick); return; }
    if (was_connected || opq.open) { usbq_reset(&opq, &opq_io); rtsrule_close(&rts); op_dtr = false; }
}

/* ---- the run: ms by ms, the interrupts between and inside the main loop's code */
static uint8_t src[1u << 16];
static size_t src_n, src_at;
static int budget, pkt = 64;                /* packets left this ms; bytes a packet carries */
static bool in_irq, jitter = true;
static int broken;                          /* a packet was asked for and its room was taken since */
static uint32_t rate, rate_t0;              /* the program writes this many bytes a second; 0: all at once */
static size_t src_end(void)
{
    const size_t due = (size_t)(tick - rate_t0 + 1) * rate / 1000u;
    return rate && due < src_n ? due : src_n;
}
static void host_out(int most)
{
    const size_t src_n = src_end();         /* what it wrote so far */
    while (most-- > 0 && budget > 0 && armed && !deaf && src_at < src_n && hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) {
        uint32_t n = src_n - src_at < (size_t)pkt ? (uint32_t)(src_n - src_at) : (uint32_t)pkt;
        if (pkt == 0) { n = 1u + (uint32_t)rand() % 64u; if (n > src_n - src_at) n = (uint32_t)(src_n - src_at); }
        /* a stock frame's first two bytes come together: the interrupt sorts a packet by them, as the stock does */
        if (pkt == 0 && n == 1 && src_n - src_at > 1 && src[src_at] == 0xA5 && src[src_at + 1] == 0xA5) n = 2;
        memcpy(out_buf, src + src_at, n);
        src_at += n;
        budget--;
        armed = false;
        (void)CDC_Receive_FS(out_buf, &n);
    }
}
static void irq_point(void)
{
    if (in_irq || primask) return;
#ifndef USBRX_OLD
    in_irq = true;
    broken += armed && !Pmr171Cat_UsbRoom();
    in_irq = false;
#endif
    if (!jitter || rand() % 4) return;
    in_irq = true;
    host_out(1 + rand() % 3);
    in_irq = false;
}
static void ms(void)                        /* 1 ms of interrupts */
{
    in_irq = true;
    tick++;
    if (tick % 10 == 0) ts.sysclock++;
    budget = 16;
    if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) {
        (void)CDC_SOF(&hUsbDeviceFS);
        for (int k = 0; k < 16 && in_flight && reads; k++) {
            if (rx_host_n + in_len <= sizeof rx_host) { memcpy(rx_host + rx_host_n, in_buf, in_len); rx_host_n += in_len; }
            in_flight = false;
            (void)CDC_DataIn(&hUsbDeviceFS);
        }
    }
    host_out(16);
    in_irq = false;
}
static void wait_ms(int n) { while (n-- > 0) ms(); }
static int pass_len = 6, hold_pct, hold_max;
static void pass(void)                      /* the main loop's: the service at its start and at two more points */
{
    CatDriver_HandleProtocol();
    if (hold_pct && rand() % 100 < hold_pct) wait_ms(rand() % hold_max);
    wait_ms(pass_len / 3);
    cat_usb_service();
    wait_ms(pass_len / 3);
    cat_usb_service();
    wait_ms(pass_len - 2 * (pass_len / 3));
}
static void config(void)                    /* SET_CONFIGURATION: the class's Init, in the interrupt */
{
    hUsbDeviceFS.dev_state = USBD_STATE_CONFIGURED;
    armed = in_flight = false;
    (void)CDC_Init_FS();
    CDC_Rx_Start();
}
static void lines(uint16_t v) { Pmr171Oproto_UsbLines(v); Pmr171Cat_UsbLines(v); }
static void fresh(void)
{
    usbq_init(&opq);
    for (int i = 0; i < 2; i++) kiss_port_init(&kp[i]);
    oproto_link_init(&ports[0].link, 0, 0, 0, 0, &H, &ports[0]);   /* as the glue: link_hello_why asks whose it is */
    ports[0].link.hello_why = link_hello_why;
    cat_parser_init(&ctx.parser[CAT_IF_USB]);
    rts.hello = pmr_open = cat_ptt_active = cat_driver.cat_ptt_active = false;
    rx_head = rx_tail = 0; cat_head = cat_tail = 0;
    cat_fell = ft817_fell = false;
    ft817.state = CAT_CAT; ft817_port = CAT_IF_USB;
    src_n = src_at = ft_n = ft_usb = rx_host_n = 0;
    stock_n = stock_bad = link_n = link_bad = kiss_n = kiss_bad = closes = tx_ons = tx_offs = reply_len = serial_n = hold_pct = 0;
    link_seq = 0; reads = true; pkt = 64; pass_len = 6;
    op_lines = ports[0].ctl.lines = 0;
    config();
    lines(3);
    ports[0].ctl.lines = op_lines;
    usbq_reset(&opq, &opq_io);
    for (int i = 0; i < 3; i++) pass();
    doubles = bad_state = notes = tx_ons = tx_offs = link_ons = link_drops = 0;
    deaf = serial_on = false;
}
static bool run_out(int most)               /* passes until all is taken, and then a few */
{
    int n = 0;
    while (src_at < src_n && n++ < most) pass();
    for (int i = 0; i < 40; i++) pass();
    return src_at == src_n;
}

/* ---- what the computer sends: bytes of about `total`, for one reader */
enum { STOCK, FT817, LINK, KISS, READERS };
static const char *const name[READERS] = { "stock CAT", "FT-817", "link", "KISS" };
static int want;
static void put(const void *p, size_t n) { memcpy(src + src_n, p, n); src_n += n; }
static void put_ptt_off(int r)
{
    static const uint8_t off5[5] = { 0, 0, 0, 0, 0x88 }, rx1[1] = { 1 };
    uint8_t b[OPROTO_FRAME_MAX];
    struct oproto_msg m = { .type = OP_PTT };
    if (r == STOCK) put(b, cat_frame_build(b, 0x07, rx1, 1));
    if (r == FT817) put(off5, 5);
    if (r == LINK)  put(b, oproto_frame_msg(&m, 0, b, sizeof b));
}
static void hello(void)
{
    uint8_t b[OPROTO_FRAME_MAX];
    struct oproto_msg m = { .type = OP_HELLO };
    m.u.hello.major = 1; m.u.hello.max_payload = 256;
    put(b, oproto_frame_msg(&m, 0, b, sizeof b));
}
/* a frequency set's digits, as FT-817 programs send: never a byte that starts a frame of another kind */
static void bcd(uint8_t *b, int k)
{
    b[0] = (uint8_t)((k / 10 % 10) << 4 | k % 10);
    b[1] = (uint8_t)((k / 1000 % 10) << 4 | k / 100 % 10);
}
static void fill(int r, size_t total)
{
    const size_t end = src_n + total;
    uint8_t b[OPROTO_FRAME_MAX], d[256];
    want = 0;
    if (r == LINK) hello();
    for (; src_n < end; want++) {
        if (r == STOCK) {
            d[0] = (uint8_t)want; d[1] = (uint8_t)(want >> 8); d[2] = 0x5A; d[3] = 0; d[4] = 0x08;
            put(b, cat_frame_build(b, 0x09, d, 5));
        } else if (r == FT817) {
            bcd(b, want); b[2] = 0x11; b[3] = 0x22; b[4] = 0x01;
            put(b, 5);
        } else if (r == LINK) {
            const struct oproto_msg m = { .type = OP_STATE_GET };
            put(b, oproto_frame_msg(&m, (uint8_t)want, b, sizeof b));
        } else {
            for (int i = 0; i < 250; i++) d[i] = (uint8_t)(want + i);
            put(b, kiss_encode(0, KISS_DATA, d, 250, b, sizeof b));
        }
    }
}
static bool all_there(int r)
{
    if (r == STOCK) return stock_n == want && stock_bad == 0;
    if (r == LINK)  return link_n == want && link_bad == 0;
    if (r == KISS)  return kiss_n == want && kiss_bad == 0;
    bool good = ft_n == (size_t)want * 5;
    for (size_t i = 0; i < ft_n; i++) {
        const int k = (int)(i / 5);
        uint8_t c[5] = { 0, 0, 0x11, 0x22, 0x01 };
        bcd(c, k);
        good &= ft[i] == c[i % 5];
    }
    return good;
}
static int got(int r) { return r == STOCK ? stock_n : r == LINK ? link_n : r == KISS ? kiss_n : (int)(ft_n / 5); }

static void bursts(void)
{
    static const size_t size[] = { 1200, 20000 };
    static const int hold[] = { 0, 60, 1000, 2500 };
    for (int r = 0; r < READERS; r++)
        for (int s = 0; s < 2; s++)
            for (int h = 0; h < 4; h++) {
                fresh();
                fill(r, size[s]);
                wait_ms(hold[h]);
                CHECK(run_out(20000), "%s %zu bytes, held %d ms: the port stopped (%zu of %zu)", name[r], size[s], hold[h], src_at, src_n);
                int left = 0;                   /* sec-fixes-1: a packet taken doesn't stay in the port's own buffer */
                for (unsigned i = 0; i < sizeof UserRxBufferFS; i++) left += UserRxBufferFS[i] != 0;
                CHECK(left == 0, "%s %zu bytes: %d left in the packet buffer", name[r], size[s], left);
                CHECK(all_there(r), "%s %zu bytes, held %d ms: %d of %d", name[r], size[s], hold[h], got(r), want);
                CHECK(!doubles && !bad_state, "%s: asked for a packet twice or not set up (%d, %d)", name[r], doubles, bad_state);
            }
}
/* any packet sizes, any holds anywhere in a pass: a frame cut by a wait is still whole */
#ifndef FUZZ_N
#define FUZZ_N 240
#endif
static void fuzz(void)
{
    for (int i = 0; i < FUZZ_N; i++) {
        const int r = i % READERS;
        srand((unsigned)i);
        fresh();
        pkt = i % 3 ? 0 : 64;
        hold_pct = 20; hold_max = 1500;
        fill(r, 500u + (size_t)(rand() % 6000));
        CHECK(run_out(20000) && all_there(r), "fuzz %d %s: %d of %d", i, name[r], got(r), want);
        CHECK(!doubles && !bad_state, "fuzz %d: asked twice %d, not set up %d", i, doubles, bad_state);
    }
}
/* a PTT off behind queued bytes: when it is acted on, from the moment the computer wrote it all */
static void ptt_wait(int r, size_t before, int hold, uint32_t most)
{
    fresh();
    fill(r, before);
    put_ptt_off(r);
    const uint32_t t0 = tick;
    wait_ms(hold);
    (void)run_out(20000);
    CHECK(tx_offs == 1 && off_ms - t0 <= most, "PTT off, %s, behind %zu bytes, held %d ms: %d, %u ms", name[r], before, hold, tx_offs, off_ms - t0);
    if (tx_offs) printf("PTT off, %-9s behind %5zu bytes, main loop held %4d ms: %5u ms\n", name[r], before, hold, off_ms - t0);
    else         printf("PTT off, %-9s behind %5zu bytes, main loop held %4d ms: never\n", name[r], before, hold);
}
/* the port closed, reset, unplugged, suspended while the computer waits: it takes packets after */
static void events(void)
{
    for (int r = 0; r < READERS; r++)
        for (int e = 0; e < 5; e++) {
            fresh();
            src_n = 0;
            fill(r, 20000);
            wait_ms(1000);                  /* the rings full */
#ifndef USBRX_OLD
            CHECK(!armed && CDC_Rx_IsHeld(), "%s: the computer waits", name[r]);
#endif
            const bool seen = e != 1;       /* 1: the main loop is held right through the reset */
            if (e <= 1) {                   /* a USB reset, or the cable out and in: a new configuration */
                hUsbDeviceFS.dev_state = 1; armed = false;
                if (seen) pass();
                wait_ms(100);
                config();
            } else if (e == 2) {            /* suspended, main loop running, then resumed */
                hUsbDeviceFS.dev_state = USBD_STATE_SUSPENDED;
                for (int i = 0; i < 30; i++) pass();
                hUsbDeviceFS.dev_state = USBD_STATE_CONFIGURED;
            } else if (e == 3) {            /* suspended and resumed inside one held pass */
                hUsbDeviceFS.dev_state = USBD_STATE_SUSPENDED;
                wait_ms(200);
                hUsbDeviceFS.dev_state = USBD_STATE_CONFIGURED;
            } else {                        /* closed and opened again */
                lines(0); wait_ms(3); lines(3);
            }
            src_n = src_at = 0;             /* what the computer still had went with its port */
            for (int i = 0; i < 100; i++) pass();   /* over 500 ms: the old session's cut frame goes */
            ft_n = 0; stock_n = stock_bad = link_n = link_bad = kiss_n = kiss_bad = 0; link_seq = 0;
            cat_buffer_reset();             /* an FT-817 command cut by the close has no end mark: its own rule */
            fill(r, 3000);
            CHECK(run_out(4000) && all_there(r), "%s, event %d: after it %d of %d", name[r], e, got(r), want);
            CHECK(!doubles && !bad_state, "%s, event %d: asked twice %d, not set up %d", name[r], e, doubles, bad_state);
        }
}
/* the answers: all there for a program that reads; for one that never reads, its commands still run,
 * and after the cable was out and in the next one is answered */
static void answers(void)
{
    static const int len[] = { 5, 30 };
    for (int k = 0; k < 2; k++)
        for (int h = 0; h < 2; h++) {
            fresh();
            reply_len = len[k];
            fill(STOCK, 20000);
            wait_ms(h * 1000);
            (void)run_out(20000);
            const size_t each = (size_t)reply_len + 8u;
            CHECK(rx_host_n == each * (size_t)want, "answers of %d, held %d: %zu of %zu bytes", reply_len, h, rx_host_n, each * (size_t)want);
        }
    fresh();
    reply_len = 30; reads = false;
    fill(STOCK, 20000);
    put_ptt_off(STOCK);
    const uint32_t t0 = tick;
    CHECK(run_out(20000) && all_there(STOCK) && tx_offs == 1, "never reads: every command taken, the PTT off with them (%d of %d, %d)", got(STOCK), want, tx_offs);
    printf("PTT off, a program that never reads, behind 20000 bytes: %u ms\n", off_ms - t0);
    reads = true;                           /* it reads after all: whole answers, never pieces */
    for (int i = 0; i < 20; i++) pass();
    cat_parser_t p;
    cat_frame_t f;
    size_t whole = 0;
    cat_parser_init(&p);
    for (size_t i = 0; i < rx_host_n; i++) whole += cat_parser_feed(&p, rx_host[i], &f);
    CHECK(whole > 0 && whole * 38u == rx_host_n, "never read, then read: %zu whole answers in %zu bytes", whole, rx_host_n);
    reads = false;                          /* an answer in flight as the cable goes */
    fill(STOCK, 200);
    (void)run_out(100);
    hUsbDeviceFS.dev_state = 1; pass(); config();
    reads = true;
    src_n = src_at = rx_host_n = 0; stock_n = 0;
    fill(STOCK, 200);
    (void)run_out(100);
    CHECK(rx_host_n == (size_t)want * 38u, "after the cable was out: answered (%zu of %d)", rx_host_n, want * 38);
}
/* the serial port's FT-817 commands in the same buffer never take the room USB was promised: every
 * USB byte gets to the driver. Bytes, not commands: the two ports' bytes can mix inside a command,
 * as before this change. */
static void serial(void)
{
    for (int n = 10; n <= 200; n += 38) {
        fresh();
        serial_n = n;
        fill(FT817, 5000);
        CHECK(run_out(20000) && ft_usb + 5u > src_n && ft_usb <= src_n, "serial %d commands a pass: USB %zu of %zu bytes", n, ft_usb, src_n);
    }
}
/* behind a BYE the link's queue hands packets to the CAT: whole, in order, none lost */
static void behind_bye(void)
{
    for (int i = 0; i < 40; i++) {
        const int r = i % 2 ? FT817 : STOCK;
        uint8_t b[OPROTO_FRAME_MAX];
        const struct oproto_msg m = { .type = OP_BYE };
        srand((unsigned)i);
        fresh();
        hold_pct = 10; hold_max = 400;
        hello();
        put(b, oproto_frame_msg(&m, 0, b, sizeof b));
        while (src_at < src_n) wait_ms(1);  /* a packet of its own: a program's next open is one */
        fill(r, 6000);
        CHECK(run_out(20000) && all_there(r), "behind a BYE %d, %s: %d of %d", i, name[r], got(r), want);
    }
}
/* an FT-817 command cut by the wait, its rest a little later than the next pass: still whole */
static void cut_command(void)
{
    fresh();
    fill(FT817, 1200);
    wait_ms(1000);
    jitter = false;
    budget = 0;
    for (int i = 0; i < 3; i++) CatDriver_HandleProtocol();
    jitter = true;
    CHECK(run_out(1000) && all_there(FT817), "a command cut by the wait: %d of %d", got(FT817), want);
}

/* ---- fix-376 (review-376): what comes late, and what is from before */
static void passes(int n) { while (n-- > 0) pass(); }
static void put_ptt_on(int r)
{
    static const uint8_t on5[5] = { 0, 0, 0, 0, 0x08 }, tx0[1] = { 0 };
    uint8_t b[OPROTO_FRAME_MAX];
    struct oproto_msg m = { .type = OP_PTT };
    m.u.ptt.on = true;
    if (r == STOCK) put(b, cat_frame_build(b, 0x07, tx0, 1));
    if (r == FT817) put(on5, 5);
    if (r == LINK)  put(b, oproto_frame_msg(&m, 0, b, sizeof b));
}
static bool keyed_now(int r) { return r == STOCK ? cat_ptt_active : cat_driver.cat_ptt_active; }

/* M1: a PTT on over 1 s old, from its arrival in the radio, doesn't key and says why; PTT off does all it did */
static void late_on(void)
{
    static const int hold[] = { 0, 250, 900, 1100, 3000, 70000 };
    for (int r = STOCK; r <= FT817; r++) {
        for (int h = 0; h < 6; h++) {
            const bool late = hold[h] > 1000;
            fresh();
            put_ptt_on(r);
            wait_ms(hold[h]);
            passes(3);
            CHECK(tx_ons == !late && keyed_now(r) == !late && notes == late, "PTT on, %s, held %d ms: on %d, noted %d", name[r], hold[h], tx_ons, notes);
            put_ptt_off(r);
            wait_ms(hold[h]);
            passes(3);
            CHECK(tx_offs == 1 && !keyed_now(r), "PTT off, %s, held %d ms: %d", name[r], hold[h], tx_offs);
        }
        fresh();                            /* a PTT off right behind a late PTT on */
        put_ptt_on(r); put_ptt_off(r);
        wait_ms(3000);
        passes(3);
        CHECK(tx_ons == 0 && tx_offs == 1, "late PTT on and off, %s: on %d, off %d", name[r], tx_ons, tx_offs);
        fresh();                            /* keyed already: a late repeat changes nothing and is no refusal */
        put_ptt_on(r);
        passes(3);
        put_ptt_on(r);
        wait_ms(2000);
        passes(3);
        CHECK(keyed_now(r) && notes == 0 && tx_offs == 0, "keyed, a late PTT on more, %s: noted %d, off %d", name[r], notes, tx_offs);
        fresh();                            /* late, with a fresh command right behind it */
        put_ptt_on(r);
        wait_ms(1200);
        fill(r, 1);
        wait_ms(1);
        passes(3);
        CHECK(tx_ons == 0 && notes == 1 && got(r) == 1, "a late PTT on before a fresh command, %s: on %d, noted %d", name[r], tx_ons, notes);
        fresh();                            /* the wait in the computer isn't counted: new bytes in the radio */
        fill(r, 20000);
        put_ptt_on(r);
        (void)run_out(20000);
        CHECK(tx_ons == 1 && all_there(r), "PTT on behind 20000 bytes, %s: %d", name[r], tx_ons);
        fresh();                            /* behind a BYE: the arrival goes with the packet to the CAT */
        uint8_t b[OPROTO_FRAME_MAX];
        const struct oproto_msg m = { .type = OP_BYE };
        hello();
        put(b, oproto_frame_msg(&m, 0, b, sizeof b));
        while (src_at < src_n) wait_ms(1);
        put_ptt_on(r);
        wait_ms(1500);
        passes(3);
        CHECK(tx_ons == 0 && notes == 1, "a late PTT on behind a BYE, %s: on %d, noted %d", name[r], tx_ons, notes);
    }
    for (int late = 0; late < 2; late++) {  /* the serial port: counted from the last time it was read */
        fresh();
        wait_ms(late ? 2000 : 100);
        serial_on = true;
        passes(3);
        CHECK(tx_ons == !late && notes == late, "serial PTT on after a hold, late %d: on %d, noted %d", late, tx_ons, notes);
    }
    static const int lhold[] = { 0, 900, 3000 };
    for (int h = 0; h < 3; h++) {           /* the link: keyed late, its keep-alive ends it within 1 s */
        fresh();
        hello();
        passes(3);
        ports[0].link.access = OPA_CONTROL;
        put_ptt_on(LINK);
        wait_ms(lhold[h]);
        pass();
        const uint32_t on = tick;
        passes(300);
        CHECK(link_ons == 1 && link_drops == 1 && !ports[0].link.ka.keyed && drop_ms - on <= 1020, "link PTT on held %d ms: on %d, ended %d, after %u ms", lhold[h], link_ons, link_drops, drop_ms - on);
    }
}

/* M1: the port closed with a PTT on still waiting: it never keys; the next program's does. In CW the
 * fall is the key going up (fix-376-2): it keys, to its age of 1 s */
static void closed(void)
{
    for (int r = STOCK; r <= FT817; r++)
        for (int cw = 0; cw < 2; cw++)
            for (int next = 0; next < 2; next++) {
                fresh();
                ts.dmod_mode = cw ? DEMOD_CW : 0;
                put_ptt_on(r);
                wait_ms(next ? 20 : 1);     /* 1: it came in the same ms as the close */
                lines(0);
                wait_ms(300);
                if (next) { lines(3); wait_ms(5); put_ptt_on(r); wait_ms(100); }
                passes(50);
                CHECK((tx_ons > 0) == (next || cw) && keyed_now(r) == (next || cw) && notes == !cw, "PTT on, closed, %s, CW %d, next program's %d: on %d, noted %d", name[r], cw, next, tx_ons, notes);
                fresh();                    /* the same, queued behind a BYE */
                uint8_t b[OPROTO_FRAME_MAX];
                const struct oproto_msg m = { .type = OP_BYE };
                ts.dmod_mode = cw ? DEMOD_CW : 0;
                hello();
                put(b, oproto_frame_msg(&m, 0, b, sizeof b));
                while (src_at < src_n) wait_ms(1);
                put_ptt_on(r);
                wait_ms(20);
                lines(0);
                wait_ms(300);
                passes(50);
                CHECK(tx_ons == cw, "PTT on behind a BYE, closed, %s, CW %d: on %d", name[r], cw, tx_ons);
                ts.dmod_mode = 0;
            }
}

/* the same, more behind it than the driver's buffer takes in one pass: the close is not yet told to the
 * CAT as the PTT on is acted on */
static void closed_behind(void)
{
    uint8_t b[OPROTO_FRAME_MAX];
    const struct oproto_msg m = { .type = OP_BYE };
    for (int cw = 0; cw < 2; cw++) {
        fresh();
        ts.dmod_mode = cw ? DEMOD_CW : 0;
        hello();
        put(b, oproto_frame_msg(&m, 0, b, sizeof b));
        while (src_at < src_n) wait_ms(1);
        fill(FT817, 200); put_ptt_on(FT817); fill(FT817, 900);
        wait_ms(100);
        lines(0);
        wait_ms(100);
        passes(50);
        CHECK(tx_ons == cw, "PTT on in the middle of 1,100 bytes behind a BYE, closed, CW %d: on %d", cw, tx_ons);
        ts.dmod_mode = 0;
    }
}

/* fix-376-2: CW keyed by DTR, PTT by CAT: the main loop held past the lead and the first dits doesn't
 * lose the PTT on, and it stays on over them; held past 1 s it is refused; a new configuration ends it */
static void cw_by_dtr(void)
{
    static const int lead[] = { 0, 10, 50 }, holds[] = { 0, 45, 95, 145, 500, 900, 1200 };
    for (int r = STOCK; r <= FT817; r++)
        for (int l = 0; l < 3; l++)
            for (int h = 0; h < 7; h++) {
                const bool late = holds[h] > 1000;
                fresh();
                lines(0);
                passes(5);
                ts.dmod_mode = DEMOD_CW;
                put_ptt_on(r);
                const uint32_t t0 = tick;
                bool up = false;
                while (tick - t0 < 1500) {  /* 40 ms dits, 40 ms apart */
                    const int t = (int)(tick - t0) - lead[l];
                    const bool d = t >= 0 && t / 40 % 2 == 0;
                    if (d != up) { up = d; lines(d ? 1 : 0); }
                    if (tick - t0 < (uint32_t)holds[h]) ms(); else pass();
                }
                CHECK(tx_ons == !late && tx_offs == 0 && keyed_now(r) == !late && notes == late, "CW by DTR, %s, lead %d, held %d ms: on %d, off %d, noted %d", name[r], lead[l], holds[h], tx_ons, tx_offs, notes);
                put_ptt_off(r);
                passes(3);
                CHECK(!keyed_now(r) && tx_offs == 1, "CW by DTR, %s, PTT off: %d", name[r], tx_offs);
                put_ptt_on(r);              /* unplugged and in again: not the key */
                wait_ms(20);
                tx_ons = 0;
                hUsbDeviceFS.dev_state = 1; armed = false;
                wait_ms(100);
                config();
                passes(3);
                CHECK(tx_ons == 0, "CW, PTT on, plugged in again, %s: on %d", name[r], tx_ons);
                ts.dmod_mode = 0;
            }
}

/* fix-376-4: the FT-817 clone is out of the firmware, so a program that copies all the same sends plain CAT
 * bytes: 60 random images in blocks of every kind, each its own write, a pause after each or none. They are
 * commands like any others (a random fifth byte of 08 keys, as on master), taken whole; and however it ends,
 * after it a PTT off is heard and the next program's PTT on and off too */
static void copy_bytes(void)
{
    static const int size[] = { 1, 5, 6, 64, 69, 210, 325, 512, 0, 0 }, gap[] = { 0, 20, 20, 0, 20, 310, 20, 20, 20, 400 };
    static uint8_t img[6509];
    for (int k = 0; k < 10; k++) {
        int keyed = 0, stuck = 0, deaf_off = 0, deaf_on = 0;
        for (int s = 0; s < 60; s++) {
            srand((unsigned)s + 5000u);
            fresh();
            const size_t n = size[k] ? (size_t)size[k] : 6u + (size_t)(rand() % 507);
            for (size_t i = 0; i < sizeof img; i++) img[i] = (uint8_t)(rand() >> 7);
            for (size_t at = 0; at < sizeof img; at += n) {
                src_n = src_at = 0;
                put(img + at, sizeof img - at < n ? sizeof img - at : n);
                const uint32_t t0 = tick, wait = gap[k] ? (uint32_t)(rand() % gap[k]) : 0u;
                do pass(); while (src_at < src_n || tick - t0 < wait);
            }
            passes(100);                    /* 0.6 s of quiet: a frame its bytes opened is over */
            keyed += tx_ons > 0;
            src_n = src_at = 0;
            tx_offs = 0;
            put_ptt_off(FT817);
            passes(3);
            deaf_off += tx_offs != 1;
            stuck += keyed_now(FT817) || keyed_now(STOCK);
            tx_ons = tx_offs = 0;
            put_ptt_on(FT817);
            passes(3);
            deaf_on += tx_ons != 1 || !keyed_now(FT817);
            put_ptt_off(FT817);
            passes(3);
            stuck += tx_offs != 1 || keyed_now(FT817);
        }
        CHECK(deaf_off == 0 && deaf_on == 0 && stuck == 0, "after a copy's bytes in blocks of %d, pauses to %d ms: PTT off not heard %d, PTT on not heard %d, left keyed %d of 60", size[k], gap[k], deaf_off, deaf_on, stuck);
        printf("a copy's bytes in blocks of %3d (0: 6 to 512), pauses to %3d ms: %d of 60 images hold a PTT on that keys\n", size[k], gap[k], keyed);
    }
}

/* fix-376-2, the review's open question: a link's PTT on behind 20,000 bytes. fill() starts with a HELLO,
 * a new session, listen-only: a PTT on behind it is refused, reason 2. With control given back after the
 * HELLO it keys; a PTT off in the same place is acted on either way */
static void link_behind(void)
{
    static const int hold[] = { 0, 1000, 3000 };
    for (int h = 0; h < 3; h++)
        for (int control = 0; control < 2; control++)
            for (int on = 0; on < 2; on++) {
                fresh();
                hello();
                passes(3);
                ports[0].link.access = OPA_CONTROL;
                fill(LINK, 20000);
                const size_t fill_n = src_n;
                src_n = src_at + 64;        /* the HELLO's packet first */
                passes(3);
                CHECK(ports[0].link.access == OPA_LISTEN, "a HELLO: access %d", ports[0].link.access);
                if (control) ports[0].link.access = OPA_CONTROL;
                src_n = fill_n;
                refused_listen = 0;
                if (on) put_ptt_on(LINK); else put_ptt_off(LINK);
                const uint32_t t0 = tick;
                wait_ms(hold[h]);
                while (tick - t0 < (uint32_t)hold[h] + 3000 && !link_ons && !tx_offs && !refused_listen) pass();
                CHECK(all_there(LINK) && link_ons == (on && control) && refused_listen == (on && !control) && tx_offs == !on,
                      "link PTT %s behind 20,000 bytes, held %d ms, control %d: on %d, refused %d, off %d, %d of %d before it", on ? "on" : "off", hold[h], control, link_ons, refused_listen, tx_offs, link_n, want);
            }
}

/* fix-376-2: the bus sleeps and wakes by usbd_conf.c's own callbacks: the clock runs again before anything
 * is told, so the endpoint hears; twice in a row is harmless */
static void clock_wakes(void)
{
    PCD_HandleTypeDef pcd = { &hUsbDeviceFS, { 0 }, &usb_regs };
    for (int r = 0; r < READERS; r++)
        for (int busy = 0; busy < 2; busy++) {
            fresh();
            woke_deaf = 0;
            if (busy) { fill(r, 6000); wait_ms(100); }
            else passes(5);
            HAL_PCD_SuspendCallback(&pcd);
            const size_t at = src_at;
            passes(100);
            CHECK(deaf && src_at == at, "%s, asleep: the clock stopped, nothing comes", name[r]);
            HAL_PCD_ResumeCallback(&pcd);
            CHECK(!deaf && woke_deaf == 0, "%s, woken: the clock %s", name[r], deaf ? "still stopped" : "started late");
            HAL_PCD_ResumeCallback(&pcd);
            if (!busy) fill(r, 6000);
            CHECK(run_out(400) && (busy || all_there(r)), "%s, woken, busy %d: %zu of %zu taken", name[r], busy, src_at, src_n);
            CHECK(!doubles && !bad_state, "%s, woken: asked twice %d, not set up %d", name[r], doubles, bad_state);
            fresh();                        /* or a bus reset, and set up anew */
            HAL_PCD_SuspendCallback(&pcd);
            passes(20);
            HAL_PCD_ResetCallback(&pcd);
            CHECK(!deaf && woke_deaf == 0, "%s, a bus reset while asleep: the clock %s", name[r], deaf ? "still stopped" : "started late");
            config();
            fill(r, 6000);
            CHECK(run_out(400) && all_there(r), "%s, a bus reset while asleep: %zu of %zu taken", name[r], src_at, src_n);
        }
    deaf = false;
}
/* a new configuration in the middle of the main loop's pass, a PTT on from before it next in line */
static void replug_mid(void)
{
    fresh();
    put_ptt_on(FT817);
    wait_ms(5);
    config_mid = 1;
    passes(3);
    CHECK(config_mid == 0 && tx_ons == 0, "FT-817 PTT on, a new configuration within the pass: on %d", tx_ons);
    fresh();
    const struct oproto_msg m = { .type = OP_STATE_GET };
    uint8_t b[OPROTO_FRAME_MAX];
    hello();
    passes(3);
    ports[0].link.access = OPA_CONTROL;
    put(b, oproto_frame_msg(&m, 0, b, sizeof b));
    put_ptt_on(LINK);
    wait_ms(5);
    config_mid = 2;
    passes(3);
    CHECK(config_mid == 0 && link_ons == 0, "link PTT on, a new configuration within the pass: on %d", link_ons);
}

/* M1: plugged in again, or a bus reset, the main loop held right through it or not: nothing from before
 * is acted on, half a frame or command included, and all that comes after is */
static void unplug(bool seen, int off)
{
    hUsbDeviceFS.dev_state = 1; armed = false;
    if (seen) pass();
    wait_ms(off);
    config();
    wait_ms(20);
    lines(3);
    src_n = src_at;                         /* what the computer still had went with the port */
}
static void replug(void)
{
    for (int seen = 0; seen < 2; seen++)
        for (int r = 0; r < READERS; r++) {
            if (r != KISS) {
                for (int next = 0; next < 2; next++) {
                    fresh();
                    if (r == LINK) { hello(); passes(3); ports[0].link.access = OPA_CONTROL; }
                    put_ptt_on(r);
                    wait_ms(20);
                    unplug(seen, 300);
                    if (r == LINK) { if (next) hello(); }
                    else if (next) put_ptt_on(r);
                    wait_ms(100);
                    passes(50);
                    if (r == LINK) CHECK(link_ons == 0 && rts.hello == next, "link PTT on, plugged in again, seen %d: on %d, HELLO after it %d", seen, link_ons, rts.hello);
                    else CHECK(tx_ons == next && keyed_now(r) == next, "PTT on, plugged in again, %s, seen %d, a new one %d: on %d", name[r], seen, next, tx_ons);
                }
                if (r != LINK) {            /* keyed before, unplugged and in again inside one hold: it ends */
                    fresh();
                    put_ptt_on(r);
                    passes(3);
                    unplug(seen, 300);
                    passes(3);
                    CHECK(tx_ons == 1 && tx_offs >= 1 && !keyed_now(r), "keyed, plugged in again, %s, seen %d: off %d", name[r], seen, tx_offs);
                }
            }
            for (int cut = 1; cut < 9; cut++) {
                fresh();
                if (r == LINK) { hello(); passes(3); }
                const size_t at = src_n;
                fill(r, 1);                 /* one, cut short; then the rest never comes */
                src_n = at + (size_t)(r == FT817 ? 1 + cut % 4 : cut);
                want = 0;
                if (cut % 2) passes(2); else wait_ms(10);
                unplug(seen, 100);
                link_seq = 0; stock_n = link_n = kiss_n = kiss_bad = link_bad = stock_bad = 0; ft_n = 0;
                const int stray = r == LINK ? 0 : r;
                (void)stray;
                fill(r, 1500);
                CHECK(run_out(2000) && all_there(r), "%s, %d bytes of one, plugged in again, seen %d: %d of %d after it", name[r], cut, seen, got(r), want);
            }
        }
    fresh();                                /* the serial port's bytes in the same buffer stay */
    put_ptt_on(FT817);
    wait_ms(10);
    serial_on = true;
    rs232_poll();
    hUsbDeviceFS.dev_state = 1; armed = false;
    wait_ms(50);
    config();
    fill(FT817, 1);                         /* and a new command on USB before the main loop gets there */
    wait_ms(5);
    passes(3);
    CHECK(ft_n == 5, "a new FT-817 command behind the serial port's, plugged in again: %zu bytes", ft_n);
    CHECK(tx_ons == 1 && ft817_key_port == CAT_IF_RS232, "the serial port's PTT on, USB plugged in again: %d", tx_ons);
}

/* the same, one hold: what was open or up before it doesn't bend what comes after */
static void replug_state(void)
{
    uint8_t b[OPROTO_FRAME_MAX], c[OPROTO_FRAME_MAX];
    fresh();                                /* half a stock frame open, then an FT-817 command */
    fill(STOCK, 1);
    src_n -= 4;
    wait_ms(5);
    unplug(false, 100);
    fill(FT817, 1);
    wait_ms(5);
    passes(5);
    CHECK(ft_n == 5, "half a stock frame, plugged in again, an FT-817 command: %zu bytes", ft_n);
    fresh();                                /* DTR was up; the new program never raises it: no fall */
    hUsbDeviceFS.dev_state = 1; armed = false;
    wait_ms(100);
    config();
    put_ptt_on(FT817);
    wait_ms(5);
    lines(0);
    passes(3);
    CHECK(tx_ons == 1, "DTR up before, plugged in again, PTT on with DTR low: on %d", tx_ons);
    fresh();                                /* the link's session ends without a line state */
    hello();
    passes(3);
    closes = 0;
    hUsbDeviceFS.dev_state = 1; armed = false;
    wait_ms(100);
    config();
    passes(3);
    CHECK(closes == 1 && !rts.hello, "the link's session, plugged in again: closed %d", closes);
    fresh();                                /* the start of a long frame of ours, then a HELLO: taken at once */
    const struct oproto_msg g = { .type = OP_STATE_GET };
    const size_t over = oproto_frame_msg(&g, 0, c, sizeof c);
    hello();
    const size_t p = src_n - over;
    int at = 7;
    while (at > 2 && (src[at] | src[at + 1] << 8) != (int)p) at--;
    CHECK((src[at] | src[at + 1] << 8) == (int)p, "the frame's length field");
    memcpy(b, src, 9);
    b[at] = 200;
    src_n = 0;
    put(b, 9);
    passes(2);
    unplug(false, 100);
    hello();
    wait_ms(5);
    passes(3);
    CHECK(rts.hello, "a long frame's start, plugged in again, a HELLO: not taken");
    fresh();                                /* the same start, its queue still open, then an FT-817 command */
    put(b, 9);
    passes(2);
    unplug(false, 100);
    fill(FT817, 1);
    wait_ms(5);
    passes(3);
    CHECK(ft_n == 5, "a long frame's start, plugged in again, an FT-817 command: %zu bytes", ft_n);
}

/* L1, L2: a frame or command cut for good over its limit ago; bursts fill the rings, so the port waits
 * again and again: its time goes on, and it is never joined to what comes next */
static void cut_long_ago(void)
{
    uint8_t b[OPROTO_FRAME_MAX], d[256];
    for (int kiss = 0; kiss < 2; kiss++) {
        fresh();
        for (int i = 0; i < 250; i++) d[i] = (uint8_t)i;
        if (kiss) put(b, kiss_encode(0, KISS_DATA, d, 250, b, sizeof b) / 2);
        else { hello(); src_n /= 2; }
        passes(200);
        pkt = 5;
        for (int i = 0; i < 90; i++) { bcd(b, i); b[2] = 0x11; b[3] = 0x22; b[4] = 0x01; put(b, 5); }
        wait_ms(1000);
#ifndef USBRX_OLD
        CHECK(CDC_Rx_IsHeld(), "cut long ago: the port waits");
#endif
        pkt = 64;
        if (kiss) put(b, kiss_encode(0, KISS_DATA, d, 250, b, sizeof b));
        else hello();
        (void)run_out(200);
        if (kiss) CHECK(kiss_n == 1 && kiss_bad == 0, "a KISS frame cut 1.2 s ago, a burst, a whole one: %d, %d wrong", kiss_n, kiss_bad);
        else      CHECK(rts.hello, "a HELLO cut 1.2 s ago, a burst, a whole one: lost");
    }
    for (int held = 0; held < 2; held++) {
        static const uint8_t two[2] = { 0x14, 0x07 };
        fresh();
        put(two, 2);
        passes(3);
        const uint32_t t0 = tick;
        int gone = -1;
        while (tick - t0 < 3000) {
            src_n = src_at = 0;
            fill(STOCK, 3000);
            if (held) wait_ms(200);
            while (src_at < src_n) pass();
            if (gone < 0 && CatDriver_InterfaceBufferHasData() == 0) gone = (int)(tick - t0);
        }
        /* its 0.3 s and one wait, a burst's length at most more */
        CHECK(gone >= 0 && gone <= 800, "2 stray FT-817 bytes under bursts, held %d: gone after %d ms", held, gone);
        src_n = src_at = 0;
        pkt = 5;
        put_ptt_off(FT817);
        passes(3);
        CHECK(tx_offs == 1, "2 stray FT-817 bytes, bursts, a PTT off: %d", tx_offs);
    }
}

/* L3, L4: the bus sleeps and wakes. The endpoint doesn't hear the first request after it (its clock still
 * off), or a packet was dropped as the bus went to sleep: the port asks again; and never twice in a second
 * or while a request stands */
static void wakes(void)
{
#ifndef USBRX_OLD
    static const int off_ms_[] = { 0, 300, 2500 };
    for (int r = 0; r < READERS; r++)
        for (int k = 0; k < 3; k++)
            for (int busy = 0; busy < 2; busy++) {
                fresh();
                if (busy) { fill(r, 6000); wait_ms(100); }
                else passes(5);
                hUsbDeviceFS.dev_state = USBD_STATE_SUSPENDED;
                if (!busy) armed = false;   /* L4: a packet dropped in the interrupt that took the suspend */
                passes(100);
                deaf = off_ms_[k] != 0;
                asks = 0;
                hUsbDeviceFS.dev_state = USBD_STATE_CONFIGURED;
                for (const uint32_t t0 = tick; tick - t0 < (uint32_t)off_ms_[k]; ) pass();
                CHECK(asks <= off_ms_[k] / 1000 + 1, "%s: %d requests in %d ms", name[r], asks, off_ms_[k]);
                deaf = false;
                passes(200);
                if (!busy) fill(r, 6000);
                CHECK(run_out(4000) && src_at == src_n, "%s, woken, busy %d, deaf %d ms: %zu of %zu taken", name[r], busy, off_ms_[k], src_at, src_n);
                if (!busy) CHECK(all_there(r), "%s, woken: %d of %d", name[r], got(r), want);
                CHECK(!doubles && !bad_state, "%s, woken: asked twice %d, not set up %d", name[r], doubles, bad_state);
            }
    fresh();
    asks = 0;
    passes(2000);
    CHECK(asks == 0, "nothing sent for 12 s: %d requests", asks);
#endif
}

/* cat-unkey-3: a stop behind frames that wait, behind a SET_VALUE under way, and behind a stock frame cut short: from its
 * arrival to TX off, and the CAT's key-up gone. In passes too, as a pass is what a busy main loop stretches */
static void stops_behind(void)
{
    static const uint8_t f9[60] = { 1, 2, 3, 4, 5 };    /* long enough to take a whole stop for its own */
    uint8_t cutf[OPROTO_FRAME_MAX], b[OPROTO_FRAME_MAX];
    const size_t cn = cat_frame_build(cutf, 0x09, f9, sizeof f9);
    uint32_t most[2][3] = { { 0 } };
    for (int stop = STOCK; stop <= FT817; stop++)
        for (int by = STOCK; by <= FT817; by++) {
            for (int way = 0; way < 2; way++) {     /* 200 frames queued; a SET_VALUE with one frame behind it */
                fresh();
                put_ptt_on(by);
                passes(3);
                const bool was = keyed_now(by);
                rts.hello = true;                   /* the session a program had before the CAT keyed */
                usbq_hello(&opq, &opq_io);
                ports[0].link.hello = 1;
                for (int i = 0; i < (way ? 1 : 200); i++) { const struct oproto_msg m = { .type = OP_STATE_GET }; put(b, oproto_frame_msg(&m, (uint8_t)i, b, sizeof b)); }
                put_ptt_off(stop);
                setting = way ? 63 : 0;
                const uint32_t t0 = tick;
                tx_offs = 0;
                int n = 0;
                while (n < 400 && (src_at < src_n || !tx_offs)) { pass(); n++; }
                const int left = way ? setting : 200 - link_n;
                CHECK(was && tx_offs && !cat_ptt_active && !cat_driver.cat_ptt_active && left > 0, "%s: a %s stop of a %s key-up: %d passes, %d left before it", way ? "SET_VALUE" : "200 frames", name[stop], name[by], n, left);
                if (off_ms - t0 > most[stop][way]) most[stop][way] = off_ms - t0;
                setting = 0;
                CHECK(run_out(400) && (way ? link_n == 1 : link_n == 200) && link_bad == 0, "and every frame before it is taken (%d)", link_n);
            }
            if (stop == STOCK && by == FT817) continue;     /* a stock stop leaves an FT-817 key-up, cut frame or none, as on master */
            for (size_t cut = 1; cut < cn; cut++) {
                fresh();
                put_ptt_on(by);
                passes(3);
                const bool was = keyed_now(by);
                put(cutf, cut);
                passes(2);
                put_ptt_off(stop);
                const uint32_t t0 = tick;
                tx_offs = 0;
                for (int n = 0; n < 100 && !tx_offs; n++) pass();
                CHECK(was && tx_offs && !cat_ptt_active && !cat_driver.cat_ptt_active, "a %s stop of a %s key-up behind a stock frame cut at %zu", name[stop], name[by], cut);
                if (tx_offs && off_ms - t0 > most[stop][2]) most[stop][2] = off_ms - t0;
            }
        }
    for (int s = 0; s < 2; s++) {
        printf("PTT off, %-9s behind 200 frames %u ms, a SET_VALUE of 63 passes %u ms, a cut stock frame %u ms, passes of 6 ms\n", name[s], most[s][0], most[s][1], most[s][2]);
        CHECK(most[s][0] <= 20 && most[s][1] <= 20 && most[s][2] <= 20, "%s: within a pass or two", name[s]);
    }
}

/* cat-unkey-5: KISS frames that share the FEND between them, in writes longer than a packet, no session: nothing of
 * them is ever a CAT command, wherever the packets end, and each frame is KISS's */
static size_t kiss_run(uint8_t *u, int frames, bool any, size_t *fend)
{
    size_t n = 0;
    for (int i = 0; i < frames; i++) {
        uint8_t d[160], e[340];
        const size_t m = 20 + (size_t)rand() % 130;
        uint8_t cw[16];                     /* cat-cwtext: a whole CAT 0x08 with text, at the end of each */
        const size_t cn = cat_frame_build(cw, 0x08, (const uint8_t *)"\x14TEST", 5);
        for (size_t k = 0; k < m; k++) {
            d[k] = any ? (uint8_t)(rand() % 4 ? rand() : 0x08) : (uint8_t)(32 + rand() % 95);
            if (d[k] == 0xBB || d[k] == 0xBC) d[k] = 0x08;      /* cut to five bytes, C0 to one of these is the EEPROM command */
        }
        if (cn <= m) memcpy(d + m - cn, cw, cn);
        const size_t k = kiss_encode(0, KISS_DATA, d, m, e, sizeof e);
        n -= i != 0;
        memcpy(u + n, e, k);
        n += k;
        fend[i] = n;                        /* just behind the FEND that ends it */
    }
    return n;
}
static void shared_fend(void)
{
    uint8_t u[1100];
    size_t fend[3];
    int cuts = 0, alone = 0;
    uint8_t cw[16];                         /* cat-cwtext: a CAT 0x08 with text is read as one by itself, in a KISS frame never */
    const size_t cn = cat_frame_build(cw, 0x08, (const uint8_t *)"\x14TEST", 5);
    fresh();
    texts = 0;
    put(cw, cn);
    run_out(100);
    CHECK(texts == 1, "CAT 0x08 by itself: %d", texts);
    texts = 0;
    for (int in = 0; in < 2; in++) {        /* the same bytes as a link frame's text, the write cut at every place, in a session and out */
        uint8_t b[OPROTO_FRAME_MAX], t[96];
        struct oproto_msg m = { .type = OP_TEXT_SEND };
        m.u.text.text = t;
        m.u.text.source = 1;
        m.u.text.len = 0;
        for (int i = 0; i < 6; i++) {
            memcpy(t + m.u.text.len, cw, cn);
            m.u.text.len = (uint8_t)(m.u.text.len + cn);
        }
        const size_t n = oproto_frame_msg(&m, 0, b, sizeof b);
        CHECK(n > 6 * cn, "a link frame of %zu", n);
        for (size_t c = 1; c < n; c++) {
            fresh();
            if (in) { hello(); passes(3); }
            put(b, c);
            passes(2);
            put(b + c, n - c);
            run_out(100);
            CHECK(texts == 0 && tx_ons == 0, "a link frame cut at %zu, session %d: %d CW texts, %d key-ups", c, in, texts, tx_ons);
            texts = 0;
        }
    }
    for (int any = 0; any < 2; any++)
        for (int frames = 2; frames <= 3; frames++) {
            unsigned cmds = 0, ons = 0, lost = 0, edges = 0;
            for (int r = 0; r < 3000; r++) {
                fresh();
                const size_t n = kiss_run(u, frames, any, fend);
                for (int i = 0; i + 1 < frames; i++) edges += fend[i] % 64 == 0;
                const uint32_t in0 = ft817_put_n;
                put(u, n);
                run_out(100);
                cmds += ft817_put_n != in0;
                ons += tx_ons != 0;
                lost += kiss_n != frames;
            }
            CHECK(edges > 20 && cmds == 0 && ons == 0 && lost == 0, "%d %s frames, one FEND between: %u writes ran commands, %u asked for a key-up, %u lost a frame (%u with a packet's end on it)",
                  frames, any ? "any-byte" : "text", cmds, ons, lost, edges);
            for (int way = 0; way < 6; way++) {     /* the write cut in two at every place, with and without a pass between */
                const size_t n = kiss_run(u, frames, any, fend);
                for (size_t c = 1; c < n; c++) {
                    /* what no packet tells: a short one that ends on the shared FEND looks like the end of a write; and
                     * behind a full one that does, a short one with no FEND in it looks like a CAT command */
                    bool on = false;
                    for (int i = 0; i + 1 < frames; i++)
                        on |= fend[i] % 64 != 0 ? c == fend[i] : c > fend[i] && c < fend[i] + 64 && c < fend[i + 1];
                    fresh();
                    const uint32_t in0 = ft817_put_n;
                    put(u, c);
                    if (way % 2) passes(2);
                    else while (src_at < src_n) ms();
                    put(u + c, n - c);
                    run_out(100);
                    cuts++;
                    alone += on;
                    if (on) texts = 0;
                    CHECK(texts == 0, "%d frames cut at %zu: %d CW texts", frames, c, texts);
                    if (!on) CHECK(ft817_put_n == in0 && tx_ons == 0 && kiss_n == frames, "%d frames cut at %zu of %zu: %u bytes to the CAT, %d key-ups, %d frames", frames, c, n, ft817_put_n - in0, tx_ons, kiss_n);
                }
            }
        }
    CHECK(alone > 0 && cuts > 20 * alone, "cut at every place: %d, on a shared FEND or in the packet behind it %d", cuts, alone);
}
/* cat-kiss-model: KISS frames right behind the CAT's bytes, before the main loop has read those: whose a byte is
 * goes by the frames' own lengths and the packet's, so no data reaches the FT-817 driver and every frame is heard */
static size_t frames_of(uint8_t *u, int frames, size_t m, bool shared)
{
    uint8_t d[256], e[540];
    size_t n = 0;
    for (int i = 0; i < frames; i++) {
        for (size_t k = 0; k < m; k++) d[k] = (uint8_t)(rand() % 3 ? 0x08 : rand() % 2 ? 0 : 'x');
        const size_t k = kiss_encode(0, KISS_DATA, d, m, e, sizeof e), from = shared && i != 0;
        memcpy(u + n, e + from, k - from);
        n += k - from;
    }
    return n;
}
static void behind_cat(void)
{
    static const uint8_t off5[5] = { 0, 0, 0, 0, 0x88 }, five[8] = { 0xC0, 0, 1, 2, 0xC3, 0x5A, 0, 1 };
    uint8_t u[1100], text[101];
    memset(text, 'E', sizeof text);
    text[0] = 0x14;
    srand(29);
    for (int kind = 0; kind < 4; kind++)            /* a stock frame: with marks in its data, twice, CW text longer than a packet, and behind one a dead program cut */
        for (int joined = 0; joined < 2; joined++)
            for (int shared = 0; shared < 2; shared++) {
                unsigned got = 0, ons = 0, lost = 0, unread = 0, kept = 0;
                for (size_t m = 20; m < 220; m++) {
                    fresh();
                    if (kind == 3) { put(u, cat_frame_build(u, 0x08, text, sizeof text) - 80); passes(2); wait_ms(600); passes(2); }
                    texts = early = 0;
                    size_t n = kind == 2 ? cat_frame_build(u, 0x08, text, sizeof text) : cat_frame_build(u, 0x09, five, 8);
                    if (kind == 1) n += cat_frame_build(u + n, 0x09, five, 8);
                    if (!joined) { put(u, n); n = 0; while (src_at < src_n) ms(); }
                    unread += !joined && !pmr_open;         /* the main loop hasn't read it */
                    n += frames_of(u + n, 3, m, shared);
                    const uint32_t before = ft817_put_n;
                    put(u, n);
                    run_out(9);
                    got += ft817_put_n != before;
                    ons += tx_ons != 0;
                    lost += kiss_n != 3 || early != 0 || (kind == 2 ? texts != 1 : stock_n != 1 + (kind == 1));
                    put_ptt_on(FT817); passes(3);
                    const bool was = keyed_now(FT817);
                    put(off5, 5); passes(3);
                    kept += !was || keyed_now(FT817);
                }
                CHECK(unread == 0 && got == 0 && ons == 0 && lost == 0 && kept == 0,
                      "KISS frames behind stock frame %d, %s, %s FEND: of 200, %u with bytes for the FT-817 driver, %u key-ups, %u with a frame lost, %u stops not heard (%u)",
                      kind, joined ? "joined" : "not yet read", shared ? "a shared" : "their own", got, ons, lost, kept, unread);
            }
    /* a header with a length no command has: nothing goes on behind it. The parser drops it at its sixth byte; with
     * five the frames wait for its 500 ms */
    static const uint8_t bad[6] = { 0xA5, 0xA5, 0xA5, 0xA5, 0xF0, 0 };
    for (size_t h = 5; h <= 6; h++) {
        fresh();
        const uint32_t before = ft817_put_n;
        put(bad, h);
        while (src_at < src_n) ms();
        put(u, frames_of(u, 3, 100, false));
        run_out(9);
        passes(h == 5 ? 60 : 0);
        CHECK(kiss_n == 3 && ft817_put_n == before, "frames behind a header of no command, %zu bytes: %d of 3 heard, %u bytes for the FT-817 driver", h, kiss_n, (unsigned)(ft817_put_n - before));
    }
    /* the program reads no answers, so the stock's frames wait: a KISS frame behind them waits too */
    fresh();
    early = 0;
    reads = false;
    for (int i = 0; i < 400; i++) { uint8_t b[8]; put(b, cat_frame_build(b, 0x0B, five, 0)); }
    bool waited = false;
    for (int i = 0; i < 400 && src_at < src_n; i++) { pass(); waited |= rx_tail != rx_head; }
    put(u, frames_of(u, 1, 100, false));
    passes(20);
    reads = true;
    run_out(100);
    CHECK(waited && early == 0 && kiss_n == 1 && stock_n == 400, "a frame behind stock frames that wait for room to answer: sent on early %d, frames %d, stock %d, waited %d", early, kiss_n, stock_n, waited);
    /* a CAT command and a frame that fill a packet, its last byte the FEND the next frame shares */
    for (int stock = 0; stock < 2; stock++)
        for (int own = 0; own < 2; own++) {                 /* the main loop runs between the packets */
            unsigned got = 0, ons = 0, lost = 0;
            for (size_t m = 20; m < 220; m++) {
                fresh();
                memset(u, 0, 5);
                u[4] = 0xF7;
                size_t n = stock ? cat_frame_build(u, 0x09, five, 8) : 5;
                n += frames_of(u + n, 1, 64 - n - 3, false);
                CHECK(n == 64 && u[63] == KISS_FEND, "a packet of %zu", n);
                n += frames_of(u + n - 1, 2, m, true) - 1;
                const uint32_t before = ft817_put_n;
                if (own) { put(u, 64); while (src_at < src_n) ms(); passes(2); put(u + 64, n - 64); }
                else put(u, n);
                run_out(9);
                got += ft817_put_n != before + (stock ? 0 : 5u);
                ons += tx_ons != 0;
                lost += kiss_n != 3 || stock_n != stock;
            }
            CHECK(got == 0 && ons == 0 && lost == 0, "a CAT command (%s) and frames, the shared FEND a packet's last byte, %s: of 200, %u with stray bytes, %u key-ups, %u with a frame lost",
                  stock ? "stock" : "FT-817", own ? "a pass between" : "one write", got, ons, lost);
        }
    /* cat-kiss-model-2: a stock frame cut in two at any byte, frames joined behind its rest: a C0 or C3 the rest starts with
     * is the stock frame's, and the CAT gets it now, not once it has given the frame up */
    for (int own = 0; own < 2; own++) {
        unsigned got = 0, lost = 0, late = 0, n9 = 0;
        for (size_t c = 1; c == 1 || c < n9; c++) {
            fresh();
            n9 = (unsigned)cat_frame_build(u, 0x09, five, 8);
            const size_t n = n9 + frames_of(u + n9, 2, 60, false);
            const uint32_t before = ft817_put_n;
            put(u, c);
            while (src_at < src_n) ms();
            if (own) passes(2);
            put(u + c, n - c);
            while (src_at < src_n) ms();
            passes(3);
            late += stock_n != 1;
            run_out(100);
            got += ft817_put_n != before;
            lost += stock_n != 1 || kiss_n != 2;
        }
        CHECK(n9 == 16 && got == 0 && lost == 0 && late == 0, "a stock frame of %u cut in two, frames joined behind its rest, %s: %u with bytes for the FT-817 driver, %u with a frame lost, %u late",
              n9, own ? "a pass between" : "at once", got, lost, late);
    }
    /* a stock frame cut in three, and one with an A5 too many before it: the frames behind are still counted from its end */
    for (int five_a5 = 0; five_a5 < 2; five_a5++) {
        unsigned lost = 0;
        for (size_t c = 6; c < 14; c++) {
            fresh();
            u[0] = 0xA5;
            size_t n = (size_t)five_a5 + cat_frame_build(u + five_a5, 0x09, five, 8);
            const size_t at[4] = { 0, five_a5 ? 0 : c, five_a5 ? 0 : c + 1, n + frames_of(u + n, 2, 60, false) };
            for (int i = 0; i < 3; i++) { put(u + at[i], at[i + 1] - at[i]); while (src_at < src_n) ms(); }
            run_out(100);
            lost += stock_n != 1 || kiss_n != 2;
        }
        CHECK(lost == 0, "a stock frame %s: of 8, %u with a frame lost", five_a5 ? "behind an A5 too many" : "cut in three", lost);
    }
    /* a frame of ours joined behind a stock frame is read after it */
    fresh();
    early = 0;
    const size_t sn = cat_frame_build(u, 0x09, five, 8);
    struct oproto_msg ping = { .type = OP_HELLO, .u.hello = { .major = 1, .max_payload = 256 } };
    put(u, sn + oproto_frame_msg(&ping, 0, u + sn, sizeof u - sn));
    run_out(9);
    CHECK(ports[0].link.dec.frames == 1 && stock_n == 1 && early == 0, "a frame of ours behind a stock frame: %u read, %d before the CAT's", (unsigned)ports[0].link.dec.frames, early);
    /* cat-kiss-model-2: a PTT off in a packet that goes straight to the FT-817 driver, where it won't read it: the stock's behind a
     * poll, cut too, and its own behind bytes of no command. One it reads ends only what was keyed before it */
    static const uint8_t poll[5] = { 0, 0, 0, 0, 0xF7 }, tx1[1] = { 1 }, on5[5] = { 0, 0, 0, 0, 0x08 };
    for (int r = STOCK; r <= FT817; r++)
        for (size_t c = 0; c < 9; c++) {
            if (r == STOCK && (c == 1 || c == 2)) continue;     /* the rest, A5 A5, is the stock CAT's, which lacks the start */
            fresh();
            put_ptt_on(r); passes(3);
            const bool was = keyed_now(r);
            memcpy(u, poll, 5);
            const size_t n = r == STOCK ? 5 + cat_frame_build(u + 5, 0x07, tx1, 1) : 5 + 1 + c % 4 + 5;
            if (r == FT817) { memset(u + 5, 0x11, 1 + c % 4); memcpy(u + n - 5, off5, 5); }
            const size_t k = r == STOCK ? 5 + c : 5 + c / 2;
            put(u, k); while (src_at < src_n) ms();
            put(u + k, n - k); while (src_at < src_n) ms();
            passes(3);
            CHECK(was && !keyed_now(r), "a PTT off of %s in the FT-817 driver's bytes, cut at %zu of %zu: heard (keyed before %d)", name[r], k, n, was);
        }
    fresh();
    put_ptt_on(FT817); passes(3);
    memcpy(u, off5, 5); memcpy(u + 5, on5, 5);
    cat_usb_service();                              /* it comes between the main loop's look at the port and the driver's */
    put(u, 10); while (src_at < src_n) ms();
    ft817_service();
    const int offs = tx_offs;
    passes(3);
    CHECK(offs != 0 && keyed_now(FT817), "a PTT off and a PTT on right behind it: the new over stands (%d)", offs);
}
/* and what follows a full packet that ends on a frame's FEND, when it isn't that frame's neighbour: `ends` frames
 * in `size` bytes, then p */
static uint32_t edge_at;
static void edge_of(int ends, size_t size, bool own_pass)
{
    static uint8_t d[64];
    uint8_t u[80], e[80];
    size_t n = 0;
    memset(d, 'x', sizeof d);
    if (ends == 2) n = kiss_encode(0, KISS_DATA, d, 20, u, sizeof u) - 1;
    const size_t k = kiss_encode(0, KISS_DATA, d, size - n - 3, e, sizeof e);
    memcpy(u + n, e, k);
    CHECK(n + k == size && u[size - 1] == KISS_FEND, "a write of %zu that ends on a FEND", n + k);
    put(u, size);
    while (src_at < src_n) ms();
    if (own_pass) passes(2);
    edge_at = ft817_put_n;
}
static void after_edge(void)
{
    static const uint8_t poll7[5] = { 0, 0, 0, 0, 0xF7 }, rd[5] = { 0xC0, 0x01, 0, 0, 0xBB }, off5[5] = { 0, 0, 0, 0, 0x88 }, five[5] = { 0xC0, 0, 1, 2, 3 };
    uint8_t kf[40], b[OPROTO_FRAME_MAX];
    const size_t kn = kiss_encode(0, KISS_DATA, (const uint8_t *)"abcdefghijklmnop", 16, kf, sizeof kf);
    const struct oproto_msg ping = { .type = OP_PING, .u.ping.token = 0xC0C0C0C0u }, bye = { .type = OP_BYE };
    for (int own = 0; own < 2; own++)
        for (int ends = 1; ends <= 2; ends++) {
#define CAT_GOT (ft817_put_n - edge_at)
            fresh(); edge_of(ends, 64, own); put(poll7, 5); run_out(9);
            CHECK(CAT_GOT == 5 && ft_n == 5 && kiss_n == ends, "a poll behind it reaches the CAT (%u, %d)", CAT_GOT, own);
            fresh(); edge_of(ends, 64, own); put(rd, 5); run_out(9);
            CHECK(CAT_GOT == 5, "and an EEPROM read at C0xx (%u)", CAT_GOT);
            fresh(); edge_of(ends, 64, own); put(b, cat_frame_build(b, 0x09, five, 5)); run_out(9);
            CHECK(stock_n == 1 && kiss_n == ends, "and a stock frame with a FEND in it (%d)", stock_n);
            fresh(); edge_of(ends, 64, own); put(b, oproto_frame_msg(&ping, 0, b, sizeof b)); run_out(9);
            CHECK(ports[0].link.dec.frames == 1, "and a frame of ours (%u)", (unsigned)ports[0].link.dec.frames);
            for (int with = 0; with < 2; with++) {
                fresh(); put_ptt_on(FT817); passes(3);
                const bool was = keyed_now(FT817);
                edge_of(ends, 64, own); put(off5, 5); if (with) put(kf, kn);
                run_out(9);
                CHECK(was && !keyed_now(FT817), "and a stop, %s a KISS frame joined behind it (%d frames, %d)", with ? "with" : "without", ends, own);
            }
            /* a poll joined with a KISS frame looks like the rest of one: only right behind a full packet is it read so */
            fresh(); edge_of(ends, 63, own); put(poll7, 5); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 5 && kiss_n == ends + 1, "behind a packet not full, a poll and a frame are each read (%u, %d)", CAT_GOT, kiss_n);
            /* cat-b9: right behind the full packet too, when the FEND comes sooner than any frame the radio sends could end:
             * 5, 10 or 15 bytes are CAT commands, a frequency or mode change among them; any other number, 20 too, is a frame's, and so
             * is one with a PTT on in it: data must not key */
            static const uint8_t cmds[20] = { 0x14, 0x07, 0x40, 0x00, 0x01, 0x08, 0, 0, 0, 0x07, 0, 0, 0, 0, 0xF7, 'z', 0, 0, 0, 0x03 };
            for (size_t k = 3; k <= 20; k++) {
                fresh(); edge_of(ends, 64, own); put(cmds, k); put(kf, kn); run_out(9);
                CHECK(CAT_GOT == (k % 5 == 0 && k <= 15 ? k : 0), "%zu bytes joined with a frame behind a full packet: %u reach the CAT", k, CAT_GOT);
                if (k % 5 == 0 && k <= 15) CHECK(kiss_n == ends + 1 && ft_n == (uint32_t)k, "and the frame is KISS's (%d)", kiss_n);
            }
            static const uint8_t setkey[10] = { 0x14, 0x07, 0x40, 0x00, 0x01, 0, 0, 0, 0, 0x08 };
            fresh(); edge_of(ends, 64, own); put(setkey, 10); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 0 && tx_ons == 0, "a PTT on there is the frame's: %u to the CAT, %d key-ups", CAT_GOT, tx_ons);
            fresh(); edge_of(ends, 64, own); wait_ms(600); put(poll7, 5); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 5 && kiss_n == ends + 1, "0.6 s on as well (%u, %d)", CAT_GOT, kiss_n);
            fresh(); edge_of(ends, 64, own); put(poll7, 5); while (src_at < src_n) ms(); put(poll7, 5); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 10 && kiss_n == ends + 1, "and behind another packet (%u, %d)", CAT_GOT, kiss_n);
            fresh(); hello(); passes(2); edge_of(ends, 64, own); put(b, oproto_frame_msg(&bye, 0, b, sizeof b)); while (src_at < src_n) ms();
            put(poll7, 5); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 5 && kiss_n == ends + 1, "and behind a session's BYE (%u, %d)", CAT_GOT, kiss_n);
            const struct oproto_msg get = { .type = OP_STATE_GET };
            fresh(); for (int i = 0; i < 8; i++) put(b, oproto_frame_msg(&get, (uint8_t)i, b, sizeof b));
            CHECK(src_n == 64, "eight frames of ours fill a packet (%zu)", src_n);
            while (src_at < src_n) ms();
            if (own) passes(2);
            edge_at = ft817_put_n; put(poll7, 5); put(kf, kn); run_out(9);
            CHECK(CAT_GOT == 5 && kiss_n == 1, "and behind a full packet of ours (%u, %d)", CAT_GOT, kiss_n);
            /* in the frame's own packet: ours is ours */
            fresh(); edge_of(ends, 40, own); src_n = src_at = 0; put(kf, kn); put(b, oproto_frame_msg(&ping, 0, b, sizeof b)); run_out(9);
            CHECK(ports[0].link.dec.frames == 1 && kiss_n == ends + 1, "a frame of ours joined behind a KISS frame (%u, %d)", (unsigned)ports[0].link.dec.frames, kiss_n);
        }
}

/* cat-unkey-5: the refusal of a HELLO, through the endpoint too: the link here has an owner, as the glue's */
static void hello_refused(void)
{
    for (int r = STOCK; r <= FT817; r++)
        for (int keyed = 0; keyed < 2; keyed++) {
            fresh();
            if (keyed) put_ptt_on(r);
            passes(3);
            hello();
            passes(3);
            CHECK(rts.hello == !keyed && keyed_now(r) == (keyed != 0), "a HELLO, %s %s key-up: session %d", keyed ? "over a" : "without a", name[r], rts.hello);
        }
}

int main(void)
{
    stops_behind();
    hello_refused();
    shared_fend();
    after_edge();
    behind_cat();
    cut_command();
    bursts();
    fuzz();
    for (int r = STOCK; r <= LINK; r++) {
        ptt_wait(r, 0, 0, 10);
        ptt_wait(r, 0, 1000, 1010);
        ptt_wait(r, 400, 0, 100);
        ptt_wait(r, 400, 1000, 1100);
        ptt_wait(r, 1200, 1000, 1200);
        ptt_wait(r, 20000, 0, 3000);
        ptt_wait(r, 20000, 1000, 4000);
    }
    events();
    answers();
    serial();
    behind_bye();
    late_on();
    closed();
    closed_behind();
    cw_by_dtr();
    link_behind();
    replug();
    replug_mid();
    replug_state();
    copy_bytes();
    cut_long_ago();
    wakes();
    clock_wakes();
    CHECK(broken == 0, "a packet's room taken after it was asked for: %d times", broken);
    printf("usbrx: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
