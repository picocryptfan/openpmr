/* usb-a-wait: nothing plugged into the USB-A port holds the main loop up. The main loop's call (UiDriver_UsbHost, cut out of
 * ui_driver.c by the Makefile) runs over ST's own host core, its keyboard and mouse class and the HAL's port interrupt as the
 * radio builds them. Made up here: the clock, what the port's hardware does by itself, and the devices. The clock moves between passes; inside one, only a wait moves it, so what a pass takes on
 * it is what the pass waited. Each case runs in a process of its own: a pass that never comes back, or a crash, is that
 * case's result and not the test's end. usb-a-mend: whatever the order of plugs and pulls, the port takes the next device; and
 * keyboards and mice with reports of up to 64 bytes. */
#include <sanitizer/asan_interface.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "usbh_core.h"
#include "usbh_hid.h"
#include "usbh_hid_keybd.h"
#include "usbh_hid_mouse.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

USBH_HandleTypeDef hUsbHostHS;
static struct { bool tx_stop_req; } ts;
static int keyed;
int Pmr171TxRefuse_Keyed(void);
int Pmr171TxSwitch_Keyed(void);
int Pmr171TxRefuse_Keyed(void) { return keyed; }
int Pmr171TxSwitch_Keyed(void) { return 0; }

/* ---- the clock, in microseconds, and the waits */
static uint32_t pass_us = 250u;                       /* one main-loop pass without the port's part */
static uint64_t us;
uint32_t HAL_GetTick(void);
uint32_t HAL_GetTick(void) { return (uint32_t)(us / 1000u); }
static void port_ms(void);
static void wait_ms(uint32_t n) { for (uint32_t i = 0; i < n; i++) { us += 1000u; port_ms(); } }
void USBH_Delay(uint32_t n) { wait_ms(n); }

/* ---- the devices */
enum { KEYBOARD, STICK, HUB, GAMEPAD, MOUSE, SILENT, BUSY, NO_NAMES, ZERO_LEN, LONG_CFG, BAD_NAME, BIG_REPORT, LONG_KBD, WIDE_KBD,
    MOUSE_7, LONG_MOUSE, MANY_PARTS, EP0_64, EP0_ODD, DEVICES };
static const char *const dev_name[DEVICES] = {
    "a keyboard", "a stick", "a hub", "a game pad", "a mouse", "one that answers nothing", "one that is always busy",
    "one that refuses its name", "one with a part 0 bytes long", "one with 2,000 bytes of description", "one whose name is 0 bytes long",
    "a keyboard with a 60,000-byte report list", "a keyboard with 64-byte reports", "a keyboard that asks for 1,023 bytes at once",
    "a mouse with 7-byte reports", "a mouse with 64-byte reports", "a keyboard with 21 endpoints",
    "a keyboard that is spoken to 64 bytes at once", "one spoken to 63 bytes at once, which USB doesn't have" };
static int dev = -1;                                  /* in the port, or -1 */
static uint32_t addresses;                            /* the times the one in the port was given its address */
static uint8_t key_now, key_told;

static struct { uint8_t *buf; uint16_t len; uint8_t dir, type, token; USBH_URBStateTypeDef st, next; uint64_t due; } urb[16];
static uint8_t setup[8];

static uint16_t cfg_of(uint8_t *b)                    /* a configuration: its head, one interface, HID's part, one endpoint */
{
    static const uint8_t kb[34] = { 9, 2, 34, 0, 1, 1, 0, 0xA0, 50,  9, 4, 0, 0, 1, 3, 1, 1, 0,  9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0,
                                    7, 5, 0x81, 3, 8, 0, 10 };
    uint16_t n = sizeof kb;
    memcpy(b, kb, sizeof kb);
    if (dev == STICK) { b[14] = 8; b[15] = 6; b[16] = 0x50; }
    if (dev == HUB) { b[14] = 9; b[15] = 0; b[16] = 0; }
    if (dev == GAMEPAD) { b[15] = 0; b[16] = 0; }
    if (dev == MOUSE || dev == MOUSE_7 || dev == LONG_MOUSE) b[16] = 2;
    if (dev == MOUSE) b[31] = 4;
    if (dev == LONG_KBD || dev == LONG_MOUSE) b[31] = 64;
    if (dev == WIDE_KBD) { b[31] = 1023 & 0xFF; b[32] = 1023 >> 8; }
    if (dev == MANY_PARTS)
    {
        b[4] = 10;                                    /* ten interfaces, and the last has 20 endpoints */
        for (uint8_t i = 1; i < 10; i++, n += 9u) { memcpy(b + n, kb + 9, 9); b[n + 2] = i; b[n + 4] = i == 9 ? 20 : 0; b[n + 5] = 0xFF; }
        for (int i = 0; i < 20; i++, n += 7u) memcpy(b + n, kb + 27, 7);
        b[2] = (uint8_t)n;
    }
    if (dev == BIG_REPORT) { b[25] = 0x60; b[26] = 0xEA; }
    if (dev == ZERO_LEN) { b[13] = 2; b[18] = 0; }
    if (dev == LONG_CFG)
    {
        n = 2000;
        for (uint16_t i = sizeof kb; i + 9u <= n; i += 9u) { memset(b + i, 0xFF, 9); b[i] = 9; b[i + 1] = 0x24; }
        b[2] = 2000 & 0xFF; b[3] = 2000 >> 8;
    }
    return n;
}

static uint16_t answer(uint8_t *b)                    /* what the device sends for the last request */
{
    static uint8_t full[65536];
    uint16_t n = 0;
    memset(full, 0, 64);
    const unsigned what = setup[3];
    if (setup[1] == 1) return 0;                      /* the class's own report: nothing pressed */
    if (setup[1] == 6 && what == 1)
    {
        static const uint8_t d[18] = { 18, 1, 0x10, 1, 0, 0, 0, 8, 0x5E, 4, 0x50, 7, 0, 1, 1, 2, 0, 1 };
        memcpy(full, d, n = 18);
        if (dev == EP0_64) full[7] = 64;
        if (dev == EP0_ODD) full[7] = 63;
    }
    else if (setup[1] == 6 && what == 2) n = cfg_of(full);
    else if (setup[1] == 6 && what == 3)
    {
        static const uint8_t s[8] = { 8, 3, 'K', 0, 'B', 0, 'D', 0 };
        memcpy(full, s, n = 8);
        if (dev == BAD_NAME) full[0] = 0;
    }
    else if (setup[1] == 6 && what == 0x21) { static const uint8_t h[9] = { 9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0 }; memcpy(full, h, n = 9);
        if (dev == BIG_REPORT) { full[7] = 0x60; full[8] = 0xEA; } }
    else if (setup[1] == 6 && what == 0x22) { n = dev == BIG_REPORT ? 60000 : 63; memset(full, 0x55, n); }
    const uint16_t ask = (uint16_t)(setup[6] | setup[7] << 8);
    if (n > ask) n = ask;
    if (b != NULL) memcpy(b, full, n);
    return n;
}

static uint32_t report_of(uint8_t *b)                 /* a key, or the mouse moved with its first button down */
{
    const bool mouse = dev == MOUSE || dev == MOUSE_7 || dev == LONG_MOUSE;
    memset(b, 0xEE, 64);
    memset(b, 0, 8);
    if (mouse) { b[0] = 1; b[1] = 5; b[2] = 0xFB; }
    else b[2] = key_now;
    return dev == MOUSE ? 4u : dev == MOUSE_7 ? 7u : dev == LONG_MOUSE || dev == LONG_KBD || dev == WIDE_KBD ? 64u : 8u;
}

/* ---- the port's registers, over which the radio's own code runs, cut out by the Makefile: the HAL's interrupt handler, its
 * start of a transfer, its stop of the host, and the port's part of usbh_conf.c. What the port does by itself is made up here
 * from the reference manual (RM0433, OTG_HPRT and OTG_GINTSTS). Three things not known are tried both ways: whether a
 * pull is noted before the port is on (note_early), what the "device in it" bit reads during a reset (blind_reset), and whether
 * a reset is itself noted as a pull (note_reset) */
#include USBBITS_H
typedef enum { HAL_OK } HAL_StatusTypeDef;
typedef struct { volatile uint32_t GINTSTS, GINTMSK, GRXSTSP, HNPTXSTS; } USB_OTG_GlobalTypeDef;
typedef struct { uint8_t dev_addr, ch_num, ep_num, ep_is_in, speed, do_ping, ep_type; uint16_t max_packet; uint8_t data_pid;
    uint8_t *xfer_buff; uint32_t xfer_len, xfer_count; uint8_t toggle_in, toggle_out; } USB_OTG_HCTypeDef;
typedef struct { USB_OTG_GlobalTypeDef *Instance; struct { uint32_t phy_itface, speed, Host_channels, dma_enable; } Init;
    USB_OTG_HCTypeDef hc[16]; void *pData; } HCD_HandleTypeDef;
static USB_OTG_GlobalTypeDef regs;
static HCD_HandleTypeDef hcd = { .Instance = &regs, .Init = { 2, 3, 16, 0 }, .pData = &hUsbHostHS };
static struct { bool in, on, reset, new_plug, new_on; uint32_t noted; bool all; } port;
static bool note_early, blind_reset, note_reset, in_isr, enable_due;
static uint32_t resets, stops, urbs, urbs_keyed, isrs, isrs_keyed;
static uint64_t plug_from, reset_from, reset_longest, reset_shortest = ~0ull;

static void asked(void);                              /* the main loop's code asks the port or the clock for something */
#define NOT_WRITTEN 0xDEADBEEFu
static volatile uint32_t hprt_cell = NOT_WRITTEN;
static bool hprt_pending;
static void hprt_settle(void)                         /* what a write to the port does */
{
    if (!hprt_pending || hprt_cell == NOT_WRITTEN) return;
    const uint32_t w = hprt_cell;
    const bool rst = (w & USB_OTG_HPRT_PRST) != 0u;
    hprt_pending = false;
    hprt_cell = NOT_WRITTEN;
    if (!in_isr) CHECK((w & (USB_OTG_HPRT_PCDET | USB_OTG_HPRT_PENCHNG | USB_OTG_HPRT_POCCHNG)) == 0u, "the main loop clears the port's flags: %x", (unsigned)w);
    CHECK((w & USB_OTG_HPRT_PENA) == 0u, "the port turned off by a write: %x", (unsigned)w);
    CHECK((w & USB_OTG_HPRT_PPWR) != 0u, "the port's power off: %x", (unsigned)w);
    if (w & USB_OTG_HPRT_PCDET) port.new_plug = false;
    if (w & USB_OTG_HPRT_PENCHNG) port.new_on = false;
    if ((w & USB_OTG_HPRT_PENA) && port.on) { port.on = false; port.new_on = true; }
    if (rst && !port.reset)
    {
        CHECK(!keyed, "a reset begun while keyed");
        CHECK(us - plug_from >= 200000u, "reset %u ms after the plug", (unsigned)((us - plug_from) / 1000u));
        port.reset = true;
        if (note_reset) port.noted |= USB_OTG_GINTSTS_DISCINT;
        if (port.on) { port.on = false; port.new_on = true; }
        resets++;
        reset_from = us;
    }
    if (!rst && port.reset)
    {
        const uint64_t t = us - reset_from;
        port.reset = false;
        if (t > reset_longest) reset_longest = t;
        if (t < reset_shortest && port.in) reset_shortest = t;
        enable_due = true;
    }
}
static volatile uint32_t *hprt_w(void) { hprt_settle(); hprt_pending = true; return &hprt_cell; }
static uint32_t hprt_r(void)
{
    asked();
    hprt_settle();
    return (port.in && !(blind_reset && port.reset) ? USB_OTG_HPRT_PCSTS : 0u) | (port.new_plug ? USB_OTG_HPRT_PCDET : 0u)
        | (port.on ? USB_OTG_HPRT_PENA : 0u) | (port.new_on ? USB_OTG_HPRT_PENCHNG : 0u) | (port.reset ? USB_OTG_HPRT_PRST : 0u)
        | USB_OTG_HPRT_PPWR | (port.in ? USB_OTG_HPRT_PSPD_1 : 0u);
}
static uint32_t pending(void)
{
    hprt_settle();
    port.noted &= ~regs.GINTSTS;                      /* a 1 written clears it */
    regs.GINTSTS = 0;
    return (port.noted | (port.new_plug || port.new_on ? USB_OTG_GINTSTS_HPRTINT : 0u)) & regs.GINTMSK;
}

/* the processor cycles a stop takes: every look here costs LOOK of them, at the radio's 400 MHz */
#define LOOK 50u
static struct { uint32_t CYCCNT; } dwt;
static uint32_t cycles, looks, hc_looks, stuck;
static uint32_t SystemCoreClock = 400000000u;
static struct { uint32_t HCCHAR, HCTSIZ, HCDMA, HCINTMSK; } hcr[16];
static struct { uint32_t HAINT, HFNUM, HPTXSTS, HCFG, HFIR; } host_regs;
static uint32_t grstctl;
static uint32_t *grst(void) { asked(); looks++; cycles += LOOK; dwt.CYCCNT = cycles; if (!stuck && looks % 5u == 0u) grstctl = 0; return &grstctl; }
static uint8_t fifo[4096];                            /* what came in, whole words of it */
static uint32_t fifo_at, fifo_n;
static uint32_t fifo_word(void)
{
    uint32_t w = 0;
    CHECK(fifo_at < fifo_n, "more is taken from the port than came");
    memcpy(&w, fifo + fifo_at, 4);
    fifo_at += 4u;
    return w;
}
#define GRSTCTL GINTSTS, *grst()
#define DWT (&dwt)
#define USBx_HC(i) (hc_looks++, cycles += LOOK, &hcr[i])
#define USBx_HOST (&host_regs)
#define USBx_HPRT0 ((void)USBx, hprt_r())
#define USBx_DFIFO(i) ((void)USBx, fifo_word())
#define USB2_OTG_FS ((USB_OTG_GlobalTypeDef *)0)
#define __HAL_HCD_GET_FLAG(h, f) ((pending() & (f)) == (f))
#define __HAL_HCD_CLEAR_FLAG(h, f) ((h)->Instance->GINTSTS = (f))
#define __HAL_HCD_IS_INVALID_INTERRUPT(h) (pending() == 0u)
#define USB_MASK_INTERRUPT(x, f) ((x)->GINTMSK &= ~(f))
#define USB_UNMASK_INTERRUPT(x, f) ((x)->GINTMSK |= (f))
enum { USB_OTG_MODE_HOST = 1, HCFG_48_MHZ = 1, HCFG_6_MHZ = 2, HPRT0_PRTSPD_LOW_SPEED = 2, USB_OTG_EMBEDDED_PHY = 2, HCD_SPEED_HIGH = 0,
    HCD_SPEED_FULL = 3, USB_OTG_SPEED_HIGH = 0, EP_TYPE_CTRL = 0, EP_TYPE_ISOC, EP_TYPE_BULK, EP_TYPE_INTR, GRXSTS_PKTSTS_IN = 2,
    GRXSTS_PKTSTS_IN_XFER_COMP = 3, GRXSTS_PKTSTS_DATA_TOGGLE_ERR = 5, GRXSTS_PKTSTS_CH_HALTED = 7 };
static void USB_DisableGlobalInt(USB_OTG_GlobalTypeDef *x) { (void)x; port.all = false; }
static void isr(void);
static void USB_EnableGlobalInt(USB_OTG_GlobalTypeDef *x) { (void)x; (void)pending(); port.all = true; isr(); }
static int USB_GetMode(USB_OTG_GlobalTypeDef *x) { (void)x; return USB_OTG_MODE_HOST; }
static uint32_t USB_HC_ReadInterrupt(USB_OTG_GlobalTypeDef *x) { (void)x; return 0; }
static void USB_DoPing(USB_OTG_GlobalTypeDef *x, uint8_t n) { (void)x; (void)n; }
static void USB_WritePacket(USB_OTG_GlobalTypeDef *x, uint8_t *b, uint8_t n, uint16_t len, uint8_t dma) { (void)x; (void)b; (void)n; (void)len; (void)dma; }
static void HCD_HC_IN_IRQHandler(HCD_HandleTypeDef *h, uint8_t n) { (void)h; (void)n; }
static void HCD_HC_OUT_IRQHandler(HCD_HandleTypeDef *h, uint8_t n) { (void)h; (void)n; }
static void HCD_Port_IRQHandler(HCD_HandleTypeDef *hhcd);
static void HCD_RXQLVL_IRQHandler(HCD_HandleTypeDef *hhcd);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wpointer-to-int-cast"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include USBPORT_C
#pragma GCC diagnostic pop

static void isr(void)                                 /* the port's interrupt, as often as it asks for it */
{
    if (in_isr) return;
    for (int n = 0; port.all && pending() != 0u; n++)
    {
        if (n == 20) { CHECK(0, "the interrupt never stops: %x", (unsigned)pending()); return; }
        in_isr = true;
        isrs++;
        if (keyed) isrs_keyed++;
        HAL_HCD_IRQHandler(&hcd);
        hprt_settle();
        in_isr = false;
    }
}

/* a pull in the middle of a pass: at the so-many-th time the main loop's code asks the port or the clock for something */
static uint32_t asks, pull_ask;
static void pull(void);
static void asked(void) { if (!in_isr && pull_ask != 0u && ++asks == pull_ask) { pull_ask = 0; pull(); } }
uint32_t USBH_LL_GetTick(void) { asked(); return HAL_GetTick(); }
USBH_StatusTypeDef USBH_LL_Init(USBH_HandleTypeDef *p) { (void)p; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Start(USBH_HandleTypeDef *p) { (void)p; USB_EnableGlobalInt(&regs); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Stop(USBH_HandleTypeDef *p) { (void)p; stops++; memset(urb, 0, sizeof urb); (void)USB_StopHost(&regs); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_DriverVBUS(USBH_HandleTypeDef *p, uint8_t on) { (void)p; (void)on; wait_ms(200); return USBH_OK; }
USBH_SpeedTypeDef USBH_LL_GetSpeed(USBH_HandleTypeDef *p) { (void)p; return USBH_SPEED_LOW; }
uint32_t USBH_LL_GetLastXferSize(USBH_HandleTypeDef *p, uint8_t n) { (void)p; return hcd.hc[n & 15u].xfer_count; }
USBH_StatusTypeDef USBH_LL_OpenPipe(USBH_HandleTypeDef *p, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint16_t f)
{ (void)p; (void)c; (void)b; asked(); CHECK(a < 16, "pipe %u opened", a); hcd.hc[a & 15u].max_packet = f; hcd.hc[a & 15u].speed = d; hcd.hc[a & 15u].ep_type = e; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_ClosePipe(USBH_HandleTypeDef *p, uint8_t n) { (void)p; CHECK(n < 16, "pipe %u closed", n); return USBH_OK; }
USBH_StatusTypeDef USBH_LL_SetToggle(USBH_HandleTypeDef *p, uint8_t n, uint8_t t) { (void)p; (void)n; (void)t; return USBH_OK; }
uint8_t USBH_LL_GetToggle(USBH_HandleTypeDef *p, uint8_t n) { (void)p; (void)n; return 0; }
USBH_StatusTypeDef USBH_LL_SubmitURB(USBH_HandleTypeDef *p, uint8_t n, uint8_t dir, uint8_t type, uint8_t token, uint8_t *b, uint16_t len, uint8_t ping)
{
    (void)p; (void)ping;
    asked();
    urbs++;
    if (keyed) urbs_keyed++;
    n &= 15u;
    USB_OTG_HCTypeDef *h = &hcd.hc[n];                /* as HAL_HCD_HC_SubmitRequest */
    h->ch_num = n; h->ep_is_in = dir; h->ep_type = type; h->xfer_buff = b; h->xfer_len = len; h->xfer_count = 0;
    (void)USB_HC_StartXfer(&regs, h, 0);
    const uint32_t size = hcr[n].HCTSIZ & USB_OTG_HCTSIZ_XFRSIZ;   /* the most the port takes */
    if (dir == 1 && len != 0u) CHECK(size >= len && __asan_region_is_poisoned(b, size) == NULL, "the buffer for %u bytes", (unsigned)size);
    urb[n].buf = b; urb[n].len = len; urb[n].dir = dir; urb[n].type = type; urb[n].token = token;
    urb[n].st = USBH_URB_IDLE;
    urb[n].next = USBH_URB_DONE;
    urb[n].due = us + 1000u;
    if (token == 0) { memcpy(setup, b, 8); if (setup[1] == 5) addresses++; }   /* a SETUP */
    if (dev < 0 || !port.on || dev == SILENT) urb[n].next = USBH_URB_ERROR;
    else if (dev == BUSY && type == USB_EP_TYPE_CTRL && dir == 1) urb[n].due = ~0ull;
    else if (dev == NO_NAMES && setup[1] == 6 && setup[3] == 3 && dir == 1) urb[n].next = USBH_URB_STALL;
    return USBH_OK;
}
static void comes_in(uint8_t n, const uint8_t *b, uint32_t len)   /* packets, each through the HAL's own reader */
{
    const uint32_t mps = hcd.hc[n].max_packet, room = hcr[n].HCTSIZ & USB_OTG_HCTSIZ_XFRSIZ;
    if (len > room) len = room;
    for (uint32_t at = 0; at < len; at += mps)
    {
        const uint32_t k = len - at < mps ? len - at : mps;
        memcpy(fifo, b + at, k);
        fifo_at = 0;
        fifo_n = (k + 3u) & ~3u;
        regs.GRXSTSP = n | k << 4 | (uint32_t)GRXSTS_PKTSTS_IN << 17;
        HCD_RXQLVL_IRQHandler(&hcd);
        CHECK(fifo_at == fifo_n, "%u of %u bytes taken from the port", (unsigned)fifo_at, (unsigned)fifo_n);
    }
}
USBH_URBStateTypeDef USBH_LL_GetURBState(USBH_HandleTypeDef *p, uint8_t n)
{
    static uint8_t got[65536];
    (void)p;
    asked();
    n &= 15u;
    if (urb[n].st == USBH_URB_IDLE && urb[n].due != 0 && us >= urb[n].due)
    {
        if (urb[n].type == USB_EP_TYPE_INTR && urb[n].next == USBH_URB_DONE)   /* the keys: an answer only when they changed */
        {
            if (key_now == key_told) return USBH_URB_IDLE;
            key_told = key_now;
            comes_in(n, got, report_of(got));
        }
        else if (urb[n].next == USBH_URB_DONE && urb[n].dir == 1 && urb[n].len != 0) comes_in(n, got, answer(got));
        urb[n].st = urb[n].next;
        urb[n].due = 0;
    }
    return urb[n].st;
}

static void port_ms(void)                             /* what the port does by itself, once a millisecond */
{
    hprt_settle();
    if (enable_due) { enable_due = false; if (port.in) { port.on = true; port.new_on = true; } }
    if (port.on) port.noted |= USB_OTG_GINTSTS_SOF;
    isr();
}
static void plug(int d)
{
    hprt_settle();
    dev = d; plug_from = us; key_now = key_told = 0; addresses = 0;
    port.in = port.new_plug = true;
    isr();
}
static void pull(void)
{
    hprt_settle();
    dev = -1;
    port.in = false;
    if (port.on || note_early) port.noted |= USB_OTG_GINTSTS_DISCINT;
    if (port.on) { port.on = false; port.new_on = true; }
    isr();
}
static void port_new(void)                            /* as HAL_HCD_Init and _Start leave it */
{
    regs.GINTMSK = USB_OTG_GINTMSK_RXFLVLM | USB_OTG_GINTMSK_PRTIM | USB_OTG_GINTMSK_HCIM | USB_OTG_GINTMSK_SOFM | USB_OTG_GINTSTS_DISCINT;
    port.all = true;
    hUsbHostHS.pData = &hcd;
}

static void user(USBH_HandleTypeDef *p, uint8_t id) { (void)p; (void)id; }
static void MX_USB_HOST_Process(void) { USBH_Process(&hUsbHostHS); }

#include USBHK_C

/* ---- the main loop */
static uint64_t longest;
static void pass(void)
{
    const uint64_t ms = us / 1000u, t = us + pass_us;
    us = t;
    if (us / 1000u != ms) port_ms();
    const uint64_t t0 = us;
    UiDriver_UsbHost();
    hprt_settle();
    if (us - t0 > longest) longest = us - t0;
}
static void run(uint32_t ms) { const uint64_t end = us + ms * 1000ull; while (us < end) pass(); }
static bool keyboard(void) { return USBH_HID_GetDeviceType(&hUsbHostHS) == HID_KEYBOARD; }
static void begin(void)
{
    USBH_Init(&hUsbHostHS, user, HOST_HS);
    USBH_RegisterClass(&hUsbHostHS, USBH_HID_CLASS);
    port_new();
    us = 5000000u;
    run(20);
}
/* the key goes down, and the class says so within a tenth of a second */
static void press(uint8_t k, const char *when)
{
    key_now = k;
    for (int i = 0; i < 400; i++)
    {
        pass();
        HID_KEYBD_Info_TypeDef *r = USBH_HID_GetKeybdInfo(&hUsbHostHS);
        if (r != NULL && r->keys[0] == k) { checks++; return; }
    }
    CHECK(0, "%s: the key isn't read", when);
}

/* ---- the cases */
static void device(int d)
{
    begin();
    const uint64_t t = us;
    plug(d);
    uint32_t ready = 0;
    for (int i = 0; i < 12000; i++) { pass(); if (ready == 0 && keyboard()) ready = (uint32_t)((us - t) / 1000u); }
    const bool kbd = d == KEYBOARD || d == BAD_NAME || d == BIG_REPORT || d == LONG_CFG || d == ZERO_LEN
        || d == LONG_KBD || d == WIDE_KBD || d == MANY_PARTS || d == EP0_64;
    CHECK((ready != 0) == kbd, "%s: ready after %u ms", dev_name[d], (unsigned)ready);
    if (kbd)
    {
        CHECK(ready > 400u && ready < 600u, "%s: ready after %u ms", dev_name[d], (unsigned)ready);
        if (d != ZERO_LEN) press(0x2B, dev_name[d]);   /* that one never says where its keys come from */
        CHECK(addresses == 1u, "%s: given its address %u times", dev_name[d], (unsigned)addresses);
    }
    else if (d == MOUSE || d == MOUSE_7 || d == LONG_MOUSE)
    {
        CHECK(USBH_HID_GetDeviceType(&hUsbHostHS) == HID_MOUSE, "%s: not known", dev_name[d]);
        key_now = 1;
        HID_MOUSE_Info_TypeDef *m = NULL;
        (void)USBH_HID_GetMouseInfo(&hUsbHostHS);     /* the empty one it is asked for first */
        for (int i = 0; i < 400 && (m == NULL || m->x == 0); i++) { pass(); m = USBH_HID_GetMouseInfo(&hUsbHostHS); }
        CHECK(m != NULL && m->x == 5 && (int8_t)m->y == -5 && m->buttons[0] == 1, "%s: its move isn't read", dev_name[d]);
    }
    else if (d == EP0_ODD) CHECK(hUsbHostHS.gState == HOST_ABORT_STATE && addresses == 0u, "%s: refused", dev_name[d]);
    else if (d == STICK || d == HUB || d == GAMEPAD) CHECK(hUsbHostHS.gState == HOST_ABORT_STATE, "%s: refused", dev_name[d]);
    pull();
    run(50);
    CHECK(hUsbHostHS.gState == HOST_IDLE && !keyboard(), "%s: pulled out", dev_name[d]);
    plug(KEYBOARD);                                   /* and the port is as good as new */
    run(1000);
    CHECK(keyboard(), "a keyboard after %s", dev_name[d]);
    press(0x04, "a keyboard after it");
    pull();
    run(50);
    plug(GAMEPAD);                                    /* the class's memory was given back once already */
    run(1000);
    pull();
    run(50);
}

/* pulled out at every millisecond of its first 600 */
static void pulled(void)
{
    begin();
    for (uint32_t at = 0; at < 600u; at++)
    {
        note_early = at & 2u;
        plug(at & 1 ? KEYBOARD : STICK);
        run(at);
        const bool resetting = port.reset;
        pull();
        run(resetting ? 210 : 105);                   /* no interrupt tells of it before the port is on: the reset ends first */
        CHECK(hUsbHostHS.gState == HOST_IDLE && !port.reset, "pulled out at %u ms: state %d", (unsigned)at, (int)hUsbHostHS.gState);
    }
    plug(KEYBOARD);
    run(1000);
    CHECK(keyboard(), "a keyboard after 600 pulls");
}

/* keyed at every millisecond of a keyboard's first 600, for 400 ms: nothing new begins, and it is read after */
static void keyed_at(void)
{
    begin();
    for (uint32_t at = 0; at < 600u; at++)
    {
        plug(KEYBOARD);
        run(at);
        const bool there = keyboard();
        keyed = 1;
        const uint32_t u = urbs, r = resets;
        run(400);
        CHECK(!port.reset, "keyed at %u ms: the reset is still on", (unsigned)at);
        CHECK(resets == r && (there || urbs == u), "keyed at %u ms: %u resets, %u transfers", (unsigned)at, (unsigned)(resets - r), (unsigned)(urbs - u));
        keyed = 0;
        run(700);
        CHECK(keyboard(), "keyed at %u ms: not read after", (unsigned)at);
        pull();
        run(3);
    }
}

/* a keyboard in use while keyed: read, and pulled out with its key down it is gone at once, as before */
static void kbd_over(void)
{
    begin();
    plug(KEYBOARD);
    run(1000);
    press(0x2B, "TAB in receive");
    keyed = 1;
    press(0x04, "a key while keyed");
    press(0x2B, "TAB while keyed");
    pull();
    CHECK(!keyboard(), "pulled out with its key down: gone before the next pass");
    pass();
    CHECK(hUsbHostHS.gState == HOST_IDLE, "and the pull is taken while keyed");
    keyed = 0;
}

/* plugged and pulled at random, keyed at random */
static void at_random(void)
{
    uint32_t x = 1;
#define RND(n) ((x = x * 1103515245u + 12345u, (x >> 16) % (n)))
    begin();
    for (int i = 0; i < 4000; i++)
    {
        note_early = RND(2) != 0;
        blind_reset = RND(2) != 0;
        note_reset = RND(2) != 0;
        if (dev < 0) plug((int)RND(DEVICES)); else pull();
        if (dev < 0 && RND(4) == 0) plug((int)RND(DEVICES));   /* back before the next pass */
        pass();
        keyed = RND(3) == 0;
        run(RND(4) == 0 ? RND(700) : RND(12));
    }
    keyed = 0;
    if (dev >= 0) { pull(); pass(); }
    plug(KEYBOARD);
    run(1000);
    CHECK(keyboard(), "a keyboard after 4,000 plugs and pulls");
}


/* how long until a keyboard just put in is read, in ms; 0 if it isn't within a second */
static uint32_t read_after(void)
{
    const uint64_t t = us;
    while (us - t < 1000000u) { pass(); if (keyboard()) return (uint32_t)((us - t) / 1000u); }
    return 0;
}
static uint32_t slowest;                              /* of the next ones, plug to read */
static void next_one(const char *was, uint32_t at, const char *unit, uint32_t gap)
{
    plug(KEYBOARD);
    const uint32_t ms = read_after();
    if (ms > slowest) slowest = ms;
    CHECK(ms != 0u, "%s pulled out at %u %s, and %u ms later a keyboard: not read, state %d", was, (unsigned)at, unit, (unsigned)gap, (int)hUsbHostHS.gState);
    pull();
    run(3);
    CHECK(hUsbHostHS.gState == HOST_IDLE && !hUsbHostHS.device.is_connected, "%s, %u %s: its pull isn't taken", was, (unsigned)at, unit);
    CHECK((host_regs.HCFG & USB_OTG_HCFG_FSLSPCS) == HCFG_48_MHZ, "%s, %u %s: the bus clock after the pull", was, (unsigned)at, unit);
}
/* pulled out at each millisecond of its first second; the next device goes in at once, 3 ms or 150 ms later. The port is never
 * started again between them, so one that stops taking devices fails all the rest */
static void moments(int d)
{
    static const uint32_t gaps[3] = { 0, 3, 150 };
    begin();
    pass_us = 500u;
    for (int how = 0; how < 4; how++)
        for (int g = 0; g < 3; g++)
            for (uint32_t at = 0; at < 1000u; at++)
            {
                note_early = (how & 1) != 0;
                blind_reset = (how & 2) != 0;
                plug(d);
                run(at);
                pull();
                run(gaps[g]);
                next_one(dev_name[d], at, "ms", gaps[g]);
            }
}
/* pulled out inside a pass: at each of the times the code asks the port or the clock for something */
static void in_a_pass(void)
{
    begin();
    pass_us = 500u;
    uint32_t k = 1;
    for (bool more = true; more; k++)
    {
        plug(k % 3u == 0u ? KEYBOARD : k % 3u == 1u ? STICK : SILENT);   /* the last has the main loop stop the host too */
        asks = 0;
        pull_ask = k;
        run(550);
        more = pull_ask == 0u;
        if (!more) { pull_ask = 0; pull(); }
        run(2);
        if (hUsbHostHS.gState == HOST_IDLE) CHECK((host_regs.HCFG & USB_OTG_HCFG_FSLSPCS) != HCFG_6_MHZ, "%u asks: the slow bus clock after the pull", (unsigned)k);
        next_one("one", k, "asks", 2);
    }
    CHECK(k > 1500u, "%u places in a pass", (unsigned)k);
}
/* the pull, and the next one's plug, in an over: nothing begins, the port's interrupt stays quiet, and it is read after */
static void pulled_keyed(void)
{
    begin();
    for (uint32_t at = 0; at < 1200u; at++)
    {
        note_early = at & 1u;
        plug(at & 2u ? KEYBOARD : HUB);
        run(at / 2u);
        keyed = 1;
        run(5);
        pull();
        const uint32_t u = urbs, i = isrs_keyed, r = resets;
        run(20);
        plug(KEYBOARD);
        run(300);
        CHECK(urbs == u && resets == r, "pulled in an over, %u ms: %u transfers", (unsigned)(at / 2u), (unsigned)(urbs - u));
        /* put back in the reset, the next one is on when the reset ends, with the port's frame a millisecond: as one left in */
        CHECK(isrs_keyed - i <= (port.on ? 325u : 4u), "pulled in an over, %u ms: %u interrupts in 320 ms", (unsigned)(at / 2u), (unsigned)(isrs_keyed - i));
        keyed = 0;
        CHECK(read_after() != 0u, "pulled in an over, %u ms: the next one isn't read, state %d", (unsigned)(at / 2u), (int)hUsbHostHS.gState);
        pull();
        run(3);
    }
}
/* a keyboard out and back in during its port's reset: that reset does for it, no second one */
static void in_the_reset(void)
{
    begin();
    for (uint32_t at = 205; at < 295u; at++)
    {
        plug(KEYBOARD);
        run(at);
        const uint32_t r = resets;
        CHECK(port.reset, "%u ms: in the reset", (unsigned)at);
        pull();
        run(at % 6u);
        plug(KEYBOARD);
        CHECK(read_after() != 0u && resets == r, "back in at %u ms, in the reset: %u more resets", (unsigned)at, (unsigned)(resets - r));
        pull();
        run(3);
    }
}
/* the port turns off by itself, its keyboard still in: the keyboard is read again */
static void turned_off(void)
{
    begin();
    plug(KEYBOARD);
    for (uint32_t at = 0; at < 200u; at++)
    {
        note_reset = at & 1u;
        run(500u + at);
        CHECK(keyboard(), "%u: read", (unsigned)at);
        port.on = false;
        port.new_on = true;
        isr();
        run(2);
        CHECK(!keyboard() && read_after() != 0u, "the port turned off by itself (%u): not read again, state %d", (unsigned)at, (int)hUsbHostHS.gState);
    }
}
/* the two writes of a reset, with every flag of the port up: hprt_settle checks each write */
static void port_write(void)
{
    begin();
    port.all = false;
    for (int f = 0; f < 16; f++)
    {
        port.in = (f & 8) != 0; port.on = (f & 1) != 0; port.new_plug = (f & 2) != 0; port.new_on = (f & 4) != 0;
        plug_from = 0;
        USBH_LL_ResetPortStart(&hUsbHostHS);
        hprt_settle();
        CHECK(port.reset && port.new_plug == ((f & 2) != 0) && port.new_on == ((f & 5) != 0), "the reset begins, flags %d", f);
        us += 100000u;
        port.on = (f & 1) != 0;
        USBH_LL_ResetPortEnd(&hUsbHostHS);
        hprt_settle();
        CHECK(!port.reset && port.on == ((f & 1) != 0) && port.new_plug == ((f & 2) != 0), "the reset ends, flags %d", f);
    }
}
/* what comes in is kept up to the length asked for, and all of it is taken from the port */
static void reader(void)
{
    static uint8_t sent[512];
    static const uint16_t sizes[4] = { 8, 16, 32, 64 };
    for (uint32_t i = 0; i < sizeof sent; i++) sent[i] = (uint8_t)(i * 7u + 1u);
    for (int m = 0; m < 4; m++)
        for (uint32_t ask = 1; ask <= 130u; ask++)
            for (uint32_t len = 1; len <= 200u; len += 1u + (len > 70u) * 12u)
            {
                uint8_t *b = malloc(ask);
                USB_OTG_HCTypeDef *h = &hcd.hc[1];
                h->ch_num = 1; h->ep_is_in = 1; h->max_packet = sizes[m]; h->xfer_buff = b; h->xfer_len = ask; h->xfer_count = 0;
                (void)USB_HC_StartXfer(&regs, h, 0);
                const uint32_t size = hcr[1].HCTSIZ & USB_OTG_HCTSIZ_XFRSIZ;
                CHECK(size % sizes[m] == 0u && size >= ask && size < ask + sizes[m] && h->xfer_len == ask, "asked for %u: the port takes %u", (unsigned)ask, (unsigned)size);
                hcr[1].HCTSIZ |= USB_OTG_HCTSIZ_XFRSIZ;   /* and one that sends more than it may */
                comes_in(1, sent, len);
                const uint32_t want = len < ask ? len : ask;
                CHECK(h->xfer_count == want && memcmp(b, sent, want) == 0, "asked for %u, sent %u: %u kept", (unsigned)ask, (unsigned)len, (unsigned)h->xfer_count);
                free(b);
            }
}

/* ---- the host's stop (USB_StopHost, stm32h7xx_ll_usb.c), which runs at each pull and after each failed request: its looks at
 * a flag that never comes */
static void stop(void)
{
    USB_OTG_GlobalTypeDef x = { 0 };
    for (stuck = 0; stuck < 2u; stuck++)
    {
        cycles = looks = hc_looks = 0;
        (void)USB_StopHost(&x);
        printf("the host's stop, %s: %u cycles, %u looks at the flushes, %u at the channels\n", stuck ? "no flag ever comes" : "in order",
               (unsigned)cycles, (unsigned)looks, (unsigned)hc_looks);
        CHECK(cycles <= 2u * 200000u + 1200u * LOOK, "the host's stop: %u cycles", (unsigned)cycles);
        if (!stuck) CHECK(looks < 20u, "a flush that is done is looked at %u times", (unsigned)looks);
    }
}

static int one(int n, const char *name)               /* a case in a process of its own */
{
    int fd[2];
    if (pipe(fd) != 0) return 1;
    fflush(stdout);
    const pid_t p = fork();
    if (p == 0)
    {
        alarm(40);
        checks = fails = 0;                           /* its own; the parent adds them */
        if (n < DEVICES) device(n);
        else if (n == DEVICES) pulled();
        else if (n == DEVICES + 1) keyed_at();
        else if (n == DEVICES + 2) kbd_over();
        else if (n == DEVICES + 3) at_random();
        else if (n < DEVICES + 7) moments(n == DEVICES + 4 ? KEYBOARD : n == DEVICES + 5 ? STICK : HUB);
        else if (n == DEVICES + 7) in_a_pass();
        else if (n == DEVICES + 8) pulled_keyed();
        else if (n == DEVICES + 9) reader();
        else if (n == DEVICES + 10) in_the_reset();
        else if (n == DEVICES + 11) port_write();
        else turned_off();
        CHECK(longest == 0u, "%s: a pass waited %u ms", name, (unsigned)(longest / 1000u));
        if (reset_shortest != ~0ull && n < DEVICES)
            CHECK(reset_shortest >= 100000u && reset_longest <= 102000u, "%s: a reset of %u to %u ms", name,
                  (unsigned)(reset_shortest / 1000u), (unsigned)(reset_longest / 1000u));
        if (slowest != 0u) printf("%-42s the next one is read after %u ms at most\n", name, (unsigned)slowest);
        const uint32_t out[4] = { (uint32_t)(longest / 1000u), (uint32_t)checks, (uint32_t)fails, stops };
        fflush(stdout);
        _exit(write(fd[1], out, sizeof out) == (ssize_t)sizeof out ? 0 : 1);
    }
    close(fd[1]);
    uint32_t in[4] = { 0, 0, 0, 0 };
    const bool got = read(fd[0], in, sizeof in) == (ssize_t)sizeof in;
    int st = 0;
    close(fd[0]);
    waitpid(p, &st, 0);
    if (!got)
    {
        const int sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
        printf("%-42s %s\n", name, sig == SIGALRM ? "a pass NEVER came back" : "CRASHED");
        checks++;
        fails++;
        return 1;
    }
    printf("%-42s longest pass's wait %3u ms\n", name, (unsigned)in[0]);
    checks += (int)in[1];
    fails += (int)in[2];
    return 0;
}

int main(void)
{
    static const char *const more[13] = { "pulled out at each of its first 600 ms", "keyed at each of its first 600 ms",
                                         "a keyboard's TAB while keyed, and its pull", "plugged and pulled at random",
        "a keyboard out at each ms of 1,000", "a stick out at each ms of 1,000", "a hub out at each ms of 1,000",
        "pulled out inside a pass", "pulled out and put back in an over", "what comes in, by length", "out and back in during the reset", "the reset's two writes", "the port off by itself" };
    for (int n = 0; n < DEVICES + 13; n++) (void)one(n, n < DEVICES ? dev_name[n] : more[n - DEVICES]);
    stop();
    printf("test_usbhost_wait: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
