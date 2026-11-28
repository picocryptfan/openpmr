/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-test for the stock user store parser, on synthetic blocks only.
 * `make test` in firmware/.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calib.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

/* A made-up block laid out the way the stock writes it. */
static uint8_t *synth(void)
{
    uint8_t *b = calloc(1, CALIB_STORE_SIZE);
    uint8_t *r;
    if (!b)
        exit(2);
    put16(b, CALIB_STORE_MAGIC);
    memcpy(b + 0x02, "TEST1", 5);
    memcpy(b + 0x16, "-9", 2);
    memcpy(b + 0x19, "123456", 6);            /* fills all 6 bytes: no NUL */
    b[0x1F] = 5;
    put16(b + 0x20, 42);
    r = b + CALIB_CHANNEL_BASE + 42u * CALIB_CHANNEL_SIZE;
    r[0x02] = 1;
    put32(r + 0x18, 145500000u);
    put32(r + 0x1C, 145000000u);
    r[0x20] = 8;
    put32(r + 0x34, 12);
    put32(r + 0x38, 13);
    r[0x42] = 3;
    r = b + CALIB_CHANNEL_BASE + CALIB_CHANNEL_WORK * CALIB_CHANNEL_SIZE;
    put16(r, CALIB_WORK_MARKER);
    put32(b + 0x1C630, 1234567u);
    put32(b + 0x1C634, 7654321u);
    b[0x1C645] = 1;
    b[0x1C648] = 1;
    memcpy(b + 0x1C64A, "\x0a\x00\x00\x02", 4);
    memcpy(b + 0x1C64E, "\xc0\xa8\x01\x0a", 4);
    memcpy(b + 0x1C652, "\xff\xff\xff\x00", 4);
    memcpy(b + 0x1C656, "\xc0\xa8\x01\x01", 4);
    put16(b + 0x1C65A, 5000);
    put16(b + 0x1C65C, 5001);
    b[0x1C660] = 7;
    return b;
}

static void t_parse(void)
{
    uint8_t *b = synth();
    calib_store s;
    CHECK(calib_parse(b, CALIB_STORE_SIZE, &s) == CALIB_OK);
    CHECK(s.magic == 1 && strcmp(s.callsign, "TEST1") == 0 && strcmp(s.ssid, "-9") == 0);
    CHECK(strcmp(s.aprs_pass, "123456") == 0 && s.aprs_opt == 5 && s.channel == 42);
    CHECK(s.dmr_valid == 1 && s.dmr_id_a == 1234567u && s.dmr_id_b == 7654321u);
    CHECK(s.dmr_raw[0x1C645 - CALIB_DMR_BASE] == 1 && s.saved == 1);
    CHECK(memcmp(s.remote_ip, "\x0a\x00\x00\x02", 4) == 0 && memcmp(s.local_ip, "\xc0\xa8\x01\x0a", 4) == 0);
    CHECK(memcmp(s.netmask, "\xff\xff\xff\x00", 4) == 0 && memcmp(s.gateway, "\xc0\xa8\x01\x01", 4) == 0);
    CHECK(s.tcp_port == 5000 && s.udp_port == 5001 && s.fhss[0] == 7);
    free(b);
}

static void t_channel(void)
{
    uint8_t *b = synth();
    calib_channel_rec c;
    CHECK(calib_channel(b, CALIB_STORE_SIZE, 42, &c) == CALIB_OK);
    CHECK(c.dmr == 1 && c.freq_a == 145500000u && c.freq_b == 145000000u && c.mode == 8);
    CHECK(c.tone_tx == 12 && c.tone_rx == 13 && c.squelch == 3);
    CHECK(calib_channel(b, CALIB_STORE_SIZE, CALIB_CHANNEL_WORK, &c) == CALIB_OK && c.marker == CALIB_WORK_MARKER);
    CHECK(calib_channel(b, CALIB_STORE_SIZE, 0, &c) == CALIB_OK && c.freq_a == 0);
    CHECK(calib_channel(b, CALIB_STORE_SIZE, CALIB_CHANNELS, &c) == CALIB_ERR_RANGE);
    /* the last record ends exactly where the DMR block starts */
    CHECK(CALIB_CHANNEL_BASE + CALIB_CHANNELS * CALIB_CHANNEL_SIZE == CALIB_DMR_BASE);
    CHECK(CALIB_STORE_SIZE == 0x71A4u * 4u);
    free(b);
}

static void t_refuse(void)
{
    uint8_t *b = synth();
    calib_store s;
    calib_channel_rec c;
    CHECK(calib_parse(NULL, CALIB_STORE_SIZE, &s) == CALIB_ERR_ARG);
    CHECK(calib_parse(b, CALIB_STORE_SIZE, NULL) == CALIB_ERR_ARG);
    CHECK(calib_channel(b, CALIB_STORE_SIZE, 1, NULL) == CALIB_ERR_ARG);
    CHECK(calib_parse(b, CALIB_STORE_SIZE - 1, &s) == CALIB_ERR_SHORT);
    CHECK(calib_channel(b, 100, 0, &c) == CALIB_ERR_SHORT);
    put16(b, 0xFFFF);
    CHECK(calib_parse(b, CALIB_STORE_SIZE, &s) == CALIB_ERR_ERASED);
    put16(b, 0x0002);
    CHECK(calib_parse(b, CALIB_STORE_SIZE, &s) == CALIB_ERR_MAGIC);
    CHECK(calib_channel(b, CALIB_STORE_SIZE, 1, &c) == CALIB_ERR_MAGIC);
    put16(b, 0x0100);   /* the stock checks the low byte first, then the word */
    CHECK(calib_parse(b, CALIB_STORE_SIZE, &s) == CALIB_ERR_MAGIC);
    CHECK(strcmp(calib_reason(CALIB_ERR_MAGIC), "bad magic") == 0);
    CHECK(strcmp(calib_reason((calib_status)99), "unknown status") == 0);
    free(b);
}

int main(void)
{
    t_parse();
    t_channel();
    t_refuse();
    printf("calib: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
