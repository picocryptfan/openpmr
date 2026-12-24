/* usb-keyed: the main loop's call to the USB-A port's host (UiDriver_UsbHost, cut out of ui_driver.c by the Makefile)
 * over ST's own host core (usbh_core.c, usbh_ctlreq.c, usbh_ioreq.c, usbh_pipes.c as the radio builds them), with only
 * the port's hardware made up. Plugging anything in makes that core wait inside the main loop, so while the radio is
 * keyed nothing new may start there. Taking a pull never waits, and goes on while keyed: ST's core forgets a device that
 * comes back before it. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "usbh_core.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

USBH_HandleTypeDef hUsbHostHS;
static struct { bool tx_stop_req; } ts;
static int refuse_keyed, switch_keyed;
int Pmr171TxRefuse_Keyed(void);
int Pmr171TxSwitch_Keyed(void);
int Pmr171TxRefuse_Keyed(void) { return refuse_keyed; }
int Pmr171TxSwitch_Keyed(void) { return switch_keyed; }

/* the port's hardware: the waits in ms, what was started on the bus, and ST's port reset with its own 100 ms */
static uint32_t waited, bus, resets;
void USBH_Delay(uint32_t ms) { waited += ms; }
USBH_StatusTypeDef USBH_LL_ResetPort(USBH_HandleTypeDef *p) { (void)p; waited += 100u; resets++; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Init(USBH_HandleTypeDef *p) { (void)p; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Start(USBH_HandleTypeDef *p) { (void)p; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Stop(USBH_HandleTypeDef *p) { (void)p; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_DriverVBUS(USBH_HandleTypeDef *p, uint8_t on) { (void)p; (void)on; waited += 200u; return USBH_OK; }
USBH_SpeedTypeDef USBH_LL_GetSpeed(USBH_HandleTypeDef *p) { (void)p; return USBH_SPEED_LOW; }
uint32_t USBH_LL_GetLastXferSize(USBH_HandleTypeDef *p, uint8_t n) { (void)p; (void)n; return 0; }
USBH_StatusTypeDef USBH_LL_OpenPipe(USBH_HandleTypeDef *p, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint16_t f)
{ (void)p; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_ClosePipe(USBH_HandleTypeDef *p, uint8_t n) { (void)p; (void)n; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_SubmitURB(USBH_HandleTypeDef *p, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t *e, uint16_t f, uint8_t g)
{ (void)p; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; bus++; return USBH_OK; }
USBH_URBStateTypeDef USBH_LL_GetURBState(USBH_HandleTypeDef *p, uint8_t n) { (void)p; (void)n; return USBH_URB_IDLE; }
USBH_StatusTypeDef USBH_LL_SetToggle(USBH_HandleTypeDef *p, uint8_t n, uint8_t t) { (void)p; (void)n; (void)t; return USBH_OK; }
uint8_t USBH_LL_GetToggle(USBH_HandleTypeDef *p, uint8_t n) { (void)p; (void)n; return 0; }

/* a keyboard in use: the class ST's core calls each pass once the keyboard is known */
static unsigned kbd_passes, kbd_gone;
static USBH_StatusTypeDef kbd_run(struct _USBH_HandleTypeDef *p) { (void)p; kbd_passes++; return USBH_OK; }
static USBH_StatusTypeDef kbd_out(struct _USBH_HandleTypeDef *p) { (void)p; kbd_gone++; return USBH_OK; }
static USBH_ClassTypeDef kbd = { .Name = "HID", .ClassCode = 3, .DeInit = kbd_out, .BgndProcess = kbd_run };

static void user(USBH_HandleTypeDef *p, uint8_t id) { (void)p; (void)id; }
static void MX_USB_HOST_Process(void) { USBH_Process(&hUsbHostHS); }

#include USBHK_C

static uint32_t pass(void) { const uint32_t w = waited; UiDriver_UsbHost(); return waited - w; }
static void key(int how, int on)
{
    if (how == 0) refuse_keyed = on;            /* TX, a request to key, TUNE, a program's PTT, VOX, a clip */
    else if (how == 1) switch_keyed = on;       /* the TX switch's own: until the unkey's steps have run */
    else ts.tx_stop_req = on != 0;              /* an unkey asked and not yet done */
}
/* keyed: many passes, and the core did nothing at all */
static void still(const char *what, int how)
{
    const uint32_t b = bus, r = resets;
    const HOST_StateTypeDef g = hUsbHostHS.gState;
    uint32_t w = 0;
    for (int i = 0; i < 1000; i++) w += pass();
    CHECK(w == 0u, "%s, keyed (%d): waited %u ms", what, how, (unsigned)w);
    CHECK(bus == b && resets == r && hUsbHostHS.gState == g, "%s, keyed (%d): something started", what, how);
}

/* a pull, taken while keyed: one pass, no wait, nothing on the bus, and the port is idle for a device that comes back */
static void taken(const char *what, int how)
{
    const uint32_t b = bus, r = resets;
    CHECK(hUsbHostHS.gState == HOST_DEV_DISCONNECTED, "%s (%d): the interrupt", what, how);
    const uint32_t w = pass();
    CHECK(w == 0u && bus == b && resets == r, "%s, keyed (%d): waited %u ms", what, how, (unsigned)w);
    CHECK(hUsbHostHS.gState == HOST_IDLE && !hUsbHostHS.device.is_connected, "%s, keyed (%d): the pull is taken", what, how);
}

/* drops and comes back in one over, from each of the core's steps: found again after the unkey, as in receive */
static void replug(int how, int from)
{
    memset(&hUsbHostHS, 0, sizeof hUsbHostHS);
    USBH_Init(&hUsbHostHS, user, HOST_HS);
    USBH_RegisterClass(&hUsbHostHS, &kbd);
    kbd_gone = 0;
    USBH_LL_Connect(&hUsbHostHS);
    if (from > 0) (void)pass();
    if (from > 1) USBH_LL_Connect(&hUsbHostHS);   /* the interrupt after the reset */
    if (from > 2) (void)pass();
    if (from > 3) { hUsbHostHS.pActiveClass = &kbd; hUsbHostHS.gState = HOST_CLASS; }
    key(how, 1);
    (void)pass();
    for (int n = 0; n < 2; n++) {                 /* a loose plug: twice in the over */
        USBH_LL_Disconnect(&hUsbHostHS);
        taken("dropped", how);
        USBH_LL_Connect(&hUsbHostHS);
        still("back in the same over", how);
    }
    CHECK(kbd_gone == (from > 3 ? 1u : 0u), "the keyboard let go once (%d, %d): %u", how, from, kbd_gone);
    key(how, 0);
    const uint32_t r = resets;
    uint32_t w = pass();
    CHECK(w == 300u && resets == r + 1u, "found again after the unkey (%d, %d): %u ms, %u resets", how, from, (unsigned)w, (unsigned)(resets - r));
    USBH_LL_Connect(&hUsbHostHS);
    w = pass();
    CHECK(w == 100u && hUsbHostHS.gState == HOST_ENUMERATION, "and read (%d, %d): %u ms", how, from, (unsigned)w);
}

int main(void)
{
    for (int how = 0; how < 3; how++) {
        memset(&hUsbHostHS, 0, sizeof hUsbHostHS);   /* as after a power-up: USBH_Init leaves the plug of the round before */
        USBH_Init(&hUsbHostHS, user, HOST_HS);
        USBH_RegisterClass(&hUsbHostHS, &kbd);
        CHECK(pass() == 0u, "an empty port waits for nothing");

        /* plugged in while keyed: looked at only after the unkey */
        key(how, 1);
        USBH_LL_Connect(&hUsbHostHS);           /* ST's connect interrupt */
        still("plugged in", how);
        key(how, 0);
        uint32_t w = pass();
        CHECK(w == 300u && resets == (unsigned)how + 1u, "in receive the plug is taken: %u ms", (unsigned)w);

        /* keyed between the port's reset and the second wait */
        key(how, 1);
        still("port in reset", how);
        USBH_LL_Connect(&hUsbHostHS);           /* the interrupt after the reset */
        CHECK(hUsbHostHS.gState == HOST_DEV_ATTACHED, "attached");
        still("attached", how);
        key(how, 0);
        w = pass();
        CHECK(w == 100u && hUsbHostHS.gState == HOST_ENUMERATION, "in receive the second wait: %u ms", (unsigned)w);

        /* keyed while the device is being read */
        const uint32_t b = bus;
        key(how, 1);
        still("being read", how);
        key(how, 0);
        for (int i = 0; i < 4; i++) (void)pass();
        CHECK(bus > b, "in receive the reading goes on");

        /* a keyboard already in use goes on while keyed: its F2 ends the over it started, and it waits for nothing */
        hUsbHostHS.pActiveClass = &kbd;
        hUsbHostHS.gState = HOST_CLASS;
        key(how, 1);
        kbd_passes = 0;
        w = 0;
        for (int i = 0; i < 50; i++) w += pass();
        CHECK(kbd_passes == 50u && w == 0u, "a keyboard in use is read while keyed: %u passes, %u ms", kbd_passes, (unsigned)w);

        /* pulled out and put back while keyed */
        kbd_gone = 0;
        USBH_LL_Disconnect(&hUsbHostHS);
        taken("pulled out", how);
        CHECK(kbd_gone == 1u, "the keyboard is let go");
        still("empty again", how);
        key(how, 0);
        CHECK(pass() == 0u && kbd_gone == 1u && hUsbHostHS.gState == HOST_IDLE, "in receive the port is empty");
        key(how, 1);
        USBH_LL_Connect(&hUsbHostHS);
        still("put back", how);
        key(how, 0);
        resets = (uint32_t)how + 1u;
    }
    for (int how = 0; how < 3; how++)
        for (int from = 0; from < 5; from++) replug(how, from);
    printf("test_usbhost_keyed: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
