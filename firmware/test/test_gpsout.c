/* stock-small M17, the stock's GPS_TRANS: Pmr171Cat_GpsLine (pmr171_cat_glue.c) sends a sentence to the link that last
 * sent CAT bytes, and to none that our app or KISS frames. Cut out by the Makefile with the three places CAT bytes come in
 * by; USB's stock frames are read in the poll loop, stood in for here. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_dispatch.h"

#define PMR171_BOARD
static volatile uint8_t ft817_port, gps_port = CAT_IF_USB;
static volatile uint32_t usb_cat_n, gps_cat_ms;
#define GPS_CAT_QUIET_MS 2000u
static uint32_t tick = 10000u;
static uint32_t HAL_GetTick(void) { return tick; }
static uint32_t bt_in, pass_was_ms;
static bool rs232_frame, rs232_held;
static uint8_t pmr171_kiss_tnc;
static struct { struct { uint32_t len; } parser[CAT_IF_COUNT]; } ctx;
static int sent[CAT_IF_COUNT], hello[2], room = 1;
static uint32_t len_was;
static int Ft817Cat_AddDataOn(uint8_t c, uint8_t p, uint32_t at) { (void)c; (void)p; (void)at; return room; }
#define cat_rx(x, i, b, n) ((void)(b))
#define cat_off_feed off_feed      /* cat_proto.h has the real one */
static bool off_feed(uint8_t *n, uint8_t b) { (void)n; (void)b; return false; }
static void glue_ptt_cmd(bool on) { (void)on; }
static int Pmr171Oproto_LinkState(int port, const char **c) { (void)c; return hello[port] ? 3 : 0; }
static void glue_send(enum cat_iface i, const uint8_t *f, size_t n) { (void)f; sent[i]++; len_was = (uint32_t)n; }

int Pmr171Cat_BtFeed(uint8_t b);
int Pmr171Cat_GpsLine(const uint8_t *line, uint32_t n);
#include GPSO_FN

static int fails;
#define CHECK(c, w) do { if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, w); } } while (0)

static bool line_to(int want)
{
    memset(sent, 0, sizeof sent);
    const int r = Pmr171Cat_GpsLine((const uint8_t *)"$GNGGA*00\r\n", 11);
    for (int i = 0; i < CAT_IF_COUNT; i++) if (sent[i] != (i == want)) return false;
    return r == (want >= 0) && (want < 0 || len_was == 11);
}

/* one sentence goes to `want` alone, or with -1 to nobody; within 2 s of the last CAT byte never to anybody */
static bool only(int want)
{
    const uint32_t came = tick, was = gps_cat_ms;
    bool ok = true;
    if (was == came) {
        ok = line_to(-1);
        tick = came + 1999u; ok = ok && line_to(-1);
        tick = came + 2000u;
    }
    return line_to(want) && ok;
}

int main(void)
{
    CHECK(only(CAT_IF_USB), "no CAT yet: USB");
    /* a program asking every second: nothing between any request and its answer; after it has gone, the sentences again */
    for (int k = 0; k < 10; k++, tick += 500u) {
        if (k % 2 == 0) (void)ft817_put(CAT_IF_USB, 0x03, 0);
        CHECK(line_to(-1), "a sentence while a program sends CAT");
    }
    tick += 2000u; CHECK(line_to(CAT_IF_USB), "the program gone: the sentences again");
    (void)Pmr171Cat_BtFeed(0xA5);           CHECK(only(CAT_IF_BT), "after CAT on Bluetooth");
    rs232_byte(0x03);                       CHECK(only(CAT_IF_RS232), "after an FT-817 byte on RS-232");
    (void)ft817_put(CAT_IF_USB, 0x03, 0);   CHECK(only(CAT_IF_USB), "after an FT-817 byte on USB");
    ctx.parser[CAT_IF_RS232].len = 1;
    rs232_byte(0xA5); rs232_byte(0xA5); rs232_byte(3); CHECK(rs232_frame && only(CAT_IF_RS232), "after a stock frame on RS-232");
    (void)ft817_put(CAT_IF_USB, 0x03, 0);
    room = 0; rs232_frame = false; rs232_byte(0x03); CHECK(only(CAT_IF_USB), "a byte refused moves nothing"); room = 1;
    /* a port our app or KISS has */
    hello[0] = 1; CHECK(only(-1), "the app on USB"); hello[0] = 0;
    pmr171_kiss_tnc = 1; CHECK(only(-1), "KISS on USB");
    (void)Pmr171Cat_BtFeed(0xA5); CHECK(only(-1), "KISS on Bluetooth"); pmr171_kiss_tnc = 0;
    hello[1] = 1; CHECK(only(-1), "the app on Bluetooth");
    hello[0] = 1; pmr171_kiss_tnc = 1; rs232_byte(0x03); CHECK(only(CAT_IF_RS232), "RS-232 has neither");
    printf("gps out: %d failures\n", fails);
    return fails != 0;
}
