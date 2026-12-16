/* SPDX-License-Identifier: GPL-3.0-or-later
 * link-keyed-2: the link's streams in pmr171_oproto_glue.c (streams_poll, with due, send_state,
 * stream_fits, port_room and cdc_room), taken out of the glue (Makefile) and run against
 * stand-ins, with the CDC ring's free count (CDC_Tx_Free) taken out of usbd_cdc_if.c.
 * A full CDC ring (the host not reading) holds STATE and TX_STATE back, the ring is never
 * overrun, and both go once it drains; two ports taking METERS both get TX_STATE at 5 Hz while
 * keyed (before ede6ecc5 one shared timer starved the port polled second). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

/* ---- the CDC ring, as usbd_cdc_if.c keeps it ---- */
#define APP_TX_DATA_SIZE 2048u
#define CDC_DATA_FS_IN_PACKET_SIZE 64u
static uint32_t CDC_Tx_PtrIn, CDC_Tx_PtrOut;
uint32_t CDC_Tx_Free(void);
#include CDC_FREE
#define USBD_STATE_CONFIGURED 3u
static struct { uint8_t dev_state; } hUsbDeviceFS = { USBD_STATE_CONFIGURED };
static uint32_t bt_free = 4096u;           /* Bluetooth's ring: room enough, it drains */
static uint32_t Pmr171Bt_TxFree(void) { return bt_free; }

/* ---- the glue's port, with the fields streams_poll uses ---- */
#define OP_PORTS 2
#define OP_RESERVE 256u
struct op_port {
    struct oproto_link link;
    struct { uint8_t rate; uint16_t points; uint32_t last_ms; } sub[OPS_GPS + 1];
    uint32_t tx_state_ms;
    bool gps_once;
    struct oproto_state last_state;
    bool state_due;
    uint16_t spec_frame;
};
static struct op_port ports[OP_PORTS];
static struct op_port *P = &ports[0];

/* ---- the radio's side ---- */
#define TRX_MODE_RX 0u
#define TRX_MODE_TX 1u
#define DEMOD_CW 2u
#define IQ_SAMPLE_RATE 48000u
static struct { uint8_t txrx_mode, dmod_mode; float tx_power_factor; } ts;
static struct { float dbm; } sm;
static struct { float fwd_pwr, rev_pwr, vswr; } swrm;
static struct { uint16_t voltage; } pwmt = { 1380u };
static struct { uint32_t tune_new; } df;
static struct { uint8_t magnify; } sd;
static struct { uint32_t ODR; } gpio_hf, gpio_vu;
#define PMR171_FULL_TX_HF_PORT (&gpio_hf)
#define PMR171_FULL_TX_VU_PORT (&gpio_vu)
#define PMR171_FULL_TX_HF_PIN 1u
#define PMR171_FULL_TX_VU_PIN 2u
#define DAC_CHANNEL_1 1
#define DAC_CHANNEL_2 2
static bool pmr171_txsw_pins_up;
static int hdac;
static uint32_t HAL_DAC_GetValue(int *h, int ch) { (void)h; return (uint32_t)ch; }
static uint32_t rx_hz = 14074000u;
static void fill_state(struct oproto_state *s) { memset(s, 0, sizeof *s); s->rx_hz = rx_hz; s->tx_hz = rx_hz; }
static uint8_t mode_out(void) { return 1u; }
static uint32_t freq_delta(void) { return 0; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return rx_hz; }
static uint32_t RadioManagement_GetCWDialOffset(void) { return 0; }
static uint8_t Pmr171TxProtect_Band(uint32_t hz) { (void)hz; return 5u; }
static uint8_t Pmr171TxProtect_WattLimit(uint32_t hz) { (void)hz; return 0; }
static float Pmr171TxProtect_SwrLast(void) { return 1.5f; }
static bool Pmr171Meters_PaTempC(int16_t *c) { (void)c; return false; }
static int gps_sent;
static void send_gps(void) { gps_sent++; }
static uint8_t spec_src[OPROTO_SRC_POINTS], spec_out[OPROTO_SRC_POINTS];
static uint16_t Pmr171Spectrum_Read(uint8_t *p, uint16_t n) { (void)p; (void)n; return 0; }
static void UiSpectrum_Pmr171Scale(int16_t *f, uint8_t *s) { *f = 0; *s = 0; }

/* ---- the send: each frame into its port's ring, counted by port and type ---- */
static int sent[OP_PORTS][256];
static int overruns;
static uint32_t last_state_rx;
static int t_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    static uint8_t buf[OPROTO_PAYLOAD_MAX];
    const int port = l == &ports[1].link;
    const int len = oproto_msg_encode(m, buf, sizeof buf);
    (void)seq;
    CHECK(len >= 0, "a stream frame encodes");
    if (len < 0) return -1;
    if (port == 0) {
        const uint32_t n = OPROTO_HEADER + 2u + (uint32_t)len;
        if (n > CDC_Tx_Free()) { overruns++; return -1; }   /* would overwrite the ring */
        CDC_Tx_PtrIn = (CDC_Tx_PtrIn + n) % APP_TX_DATA_SIZE;
    }
    sent[port][m->type]++;
    if (m->type == OP_STATE) last_state_rx = m->u.state.rx_hz;
    return 0;
}
#define oproto_link_send t_link_send
#include GLUE_FNS

static void reset(void)
{
    memset(ports, 0, sizeof ports);
    memset(sent, 0, sizeof sent);
    overruns = 0; gps_sent = 0; last_state_rx = 0;
    CDC_Tx_PtrIn = CDC_Tx_PtrOut = 0;
    ts.txrx_mode = TRX_MODE_RX;
    rx_hz = 14074000u;
}
static void pass(uint32_t now)              /* the main loop's turn over both ports */
{
    for (int i = 0; i < OP_PORTS; i++) {
        P = &ports[i];
        streams_poll(now);
    }
}

/* The host stops reading while keyed: the ring fills, STATE and TX_STATE wait, then both go. */
static void test_full_ring(void)
{
    reset();
    ports[0].sub[OPS_STATE].rate = 5;
    ports[0].sub[OPS_METERS].rate = 10;
    ts.txrx_mode = TRX_MODE_TX;
    uint32_t now = 1000;
    for (; now < 31000; now += 10) {        /* 30 s, the state changing every 100 ms, nothing read */
        if (now % 100 == 0) rx_hz += 10;
        pass(now);
    }
    CHECK(overruns == 0, "a full ring is never overrun");
    CHECK(CDC_Tx_Free() < OPROTO_HEADER + 2u + 24u + OP_RESERVE, "the ring filled with the host not reading");
    const int st = sent[0][OP_STATE], tx = sent[0][OP_TX_STATE], me = sent[0][OP_METERS];
    CHECK(st > 0 && tx > 0, "STATE and TX_STATE went until the ring filled");
    for (; now < 33000; now += 10) {        /* 2 s more, full */
        if (now % 100 == 0) rx_hz += 10;
        pass(now);
    }
    CHECK(sent[0][OP_STATE] == st && sent[0][OP_TX_STATE] == tx && sent[0][OP_METERS] == me,
          "nothing goes while the ring is full");
    CHECK(ports[0].state_due, "the changed state waits");
    CDC_Tx_PtrOut = CDC_Tx_PtrIn;           /* the host reads it all */
    for (uint32_t end = now + 400; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;       /* and keeps reading */
    }
    CHECK(sent[0][OP_STATE] == st + 1, "one STATE goes once the ring drains");
    CHECK(last_state_rx == rx_hz, "it is the latest state");
    CHECK(sent[0][OP_TX_STATE] >= tx + 2, "TX_STATE resumes at 5 Hz once the ring drains");
    CHECK(overruns == 0, "no overrun after the drain");
    CHECK(sent[1][OP_STATE] == 0 && sent[1][OP_TX_STATE] == 0, "a port with no streams gets none");
}

/* USB and Bluetooth both take METERS while keyed: each gets TX_STATE at 5 Hz. */
static void test_two_ports(void)
{
    reset();
    ports[0].sub[OPS_METERS].rate = 10;
    ports[1].sub[OPS_METERS].rate = 2;
    ts.txrx_mode = TRX_MODE_TX;
    uint32_t now = 5000;
    for (uint32_t end = now + 1000; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;       /* the host reads */
    }
    printf("two ports, 1 s keyed: TX_STATE usb %d, bluetooth %d\n", sent[0][OP_TX_STATE], sent[1][OP_TX_STATE]);
    CHECK(sent[0][OP_TX_STATE] >= 4 && sent[0][OP_TX_STATE] <= 6, "USB gets TX_STATE at 5 Hz");
    CHECK(sent[1][OP_TX_STATE] >= 4 && sent[1][OP_TX_STATE] <= 6, "Bluetooth gets TX_STATE at 5 Hz too");
    ts.txrx_mode = TRX_MODE_RX;
    const int a = sent[0][OP_TX_STATE], b = sent[1][OP_TX_STATE];
    for (uint32_t end = now + 1000; now < end; now += 10) {
        pass(now);
        CDC_Tx_PtrOut = CDC_Tx_PtrIn;
    }
    CHECK(sent[0][OP_TX_STATE] == a && sent[1][OP_TX_STATE] == b, "no TX_STATE in receive");
    CHECK(sent[0][OP_METERS] > 0 && sent[1][OP_METERS] > 0, "METERS goes on in receive");
}

int main(void)
{
    test_full_ring();
    test_two_ports();
    if (fails) { printf("streams glue: %d FAILED\n", fails); return 1; }
    printf("streams glue: all passed\n");
    return 0;
}
