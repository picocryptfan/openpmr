/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/codec: the WM8731 bytes against the datasheet's
 * layout, refused registers and values, only 7-bit 0x1A on the bus, the shadow
 * after UHSDR's start-up sequence, and the bus hold seen by an interrupt, on a
 * wire model decoded from the softi2c hooks.
 */
#include <stdio.h>
#include <string.h>
#include "wm8731.h"
#include "codec_bus.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* --- a recording write callback --- */
static int calls, bad_addr;
static uint8_t last[2];
static wm8731_status_t answer = WM8731_OK;
static wm8731_status_t rec_write(void *ctx, uint8_t addr7, const uint8_t b[2])
{
    (void)ctx;
    calls++;
    if (addr7 != WM8731_ADDR7) bad_addr++;
    memcpy(last, b, 2);
    return answer;
}

/* --- a wire model: master and slave drive the lines, the decoder logs bytes --- */
static i2c_hold_t hold;
static int m_scl = 1, m_sda = 1, s_sda = 1, in_tx, bitn, frame, rw, addressed;
static uint8_t cur;
static int wlog[256], nlog;           /* bytes, -1 START, -2 STOP */
static int unheld_clocks, hooks;
static uint8_t ack_set[2] = { WM8731_ADDR7, 0x54 };
static int irq_at = -1, irq_result = -1, irq_hooks = -1;
static wm8731_t irq_codec;
static int stuck, irq_idle;              /* stuck: clocks the slave still holds SDA low */
static int line(void) { return m_sda && s_sda && !stuck; }
static void logw(int v) { if (nlog < 256) wlog[nlog++] = v; }
static int acks(uint8_t a7) { return a7 == ack_set[0] || a7 == ack_set[1]; }

static void h_scl(void *c, int v)
{
    (void)c; hooks++;
    i2c_hold_scl(&hold, v);
    int was = m_scl;
    m_scl = v;
    if (!in_tx) { if (!was && v && stuck > 0) stuck--; return; }
    if (!was && v) {                       /* rising: sample */
        if (!hold.held) unheld_clocks++;
        if (bitn < 8) { cur = (uint8_t)(cur << 1 | line()); bitn++; }
        else { logw(cur); if (frame == 0) { addressed = acks(cur >> 1); rw = cur & 1; } frame++; bitn = 0; cur = 0; }
    } else if (was && !v) {                /* falling: the slave sets up the next bit */
        s_sda = !(bitn == 8 && (frame == 0 ? acks(cur >> 1) : addressed && !rw));
    }
}
static void h_sda(void *c, int v)
{
    (void)c; hooks++;
    int before = line();
    i2c_hold_sda_before(&hold, v);
    m_sda = v;
    if (m_scl && before && !line()) { in_tx = 1; bitn = 0; frame = 0; cur = 0; logw(-1); }
    else if (m_scl && !before && line() && in_tx) { in_tx = 0; logw(-2); }
    i2c_hold_sda_after(&hold, v);
}
static int h_read(void *c) { (void)c; hooks++; return line(); }
static const softi2c_bus_t bus;
static wm8731_softi2c_t wbus = { &bus, &hold, NULL, NULL };
static void h_delay(void *c)
{
    (void)c; hooks++;
    if (irq_at >= 0 && hooks >= irq_at) {  /* an audio interrupt tries a codec write here */
        irq_at = -1;
        int h0 = hooks;
        irq_idle = m_scl && line() && !in_tx;
        irq_result = wm8731_write(&irq_codec, 5, 0x008);
        irq_hooks = hooks - h0;
    }
}
static const softi2c_bus_t bus = { h_scl, h_sda, h_read, h_delay, NULL };

static void wire_reset(void) { stuck = 0; i2c_hold_init(&hold); m_scl = m_sda = s_sda = 1; in_tx = 0; nlog = 0; unheld_clocks = 0; hooks = 0; }

int main(void)
{
    uint8_t b[2];
    /* bytes: byte 1 = reg << 1 | bit 8, byte 2 = bits 0-7 */
    static const struct { uint8_t reg; uint16_t val; uint8_t b0, b1; } enc[] = {
        { 15, 0x000, 0x1E, 0x00 }, { 0, 0x11F, 0x01, 0x1F }, { 2, 0x0FF, 0x04, 0xFF },
        { 4, 0x012, 0x08, 0x12 },  { 7, 0x00E, 0x0E, 0x0E }, { 9, 0x001, 0x12, 0x01 }, { 3, 0x1FF, 0x07, 0xFF },
    };
    for (unsigned i = 0; i < sizeof enc / sizeof enc[0]; i++) {
        CHECK(wm8731_encode(enc[i].reg, enc[i].val, b) == 0 && b[0] == enc[i].b0 && b[1] == enc[i].b1,
              "reg %u val %03x: %02x %02x", enc[i].reg, enc[i].val, b[0], b[1]);
    }
    /* refused: over 9 bits, registers 10-14 and 16 up; no bus call */
    wm8731_t c;
    wm8731_init(&c, rec_write, NULL);
    calls = 0;
    CHECK(wm8731_write(&c, 4, 0x200) == WM8731_REFUSED, "0x200 taken");
    CHECK(wm8731_write(&c, 4, 0xFFFF) == WM8731_REFUSED, "0xFFFF taken");
    for (unsigned r = 10; r < 256; r++)
        if (r != 15) CHECK(wm8731_write(&c, (uint8_t)r, 0) == WM8731_REFUSED, "reg %u taken", r);
    CHECK(calls == 0 && c.refused == 245 + 2, "refused calls reached the bus: %d, %u", calls, (unsigned)c.refused);
    /* every register and value: one call each, all to 0x1A */
    for (unsigned r = 0; r < 16; r++)
        for (unsigned v = 0; v < 0x400; v++) {
            int n = calls;
            wm8731_status_t st = wm8731_write(&c, (uint8_t)r, (uint16_t)v);
            int ok = (r <= 9 || r == 15) && v <= 0x1FF;
            CHECK((st == WM8731_OK) == ok && calls - n == ok, "reg %u val %x", r, v);
        }
    CHECK(bad_addr == 0 && calls == 11 * 512, "addresses: %d bad, %d calls", bad_addr, calls);

    /* shadow: UHSDR's mcHF start-up, 32-bit, 48 kHz */
    wm8731_init(&c, rec_write, NULL);
    uint16_t v;
    CHECK(!wm8731_shadow(&c, 0, &v), "known before a reset");
    static const uint16_t seq[][2] = { {15, 0}, {0, 0x1F}, {1, 0x1F}, {4, 0x12}, {5, 0}, {6, 0x62}, {7, 0x0E}, {8, 0}, {9, 1}, {2, 0xAF}, {3, 0x76} };
    for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++) wm8731_write(&c, (uint8_t)seq[i][0], seq[i][1]);
    static const uint16_t want[10] = { 0x1F, 0x1F, 0xAF, 0x76, 0x12, 0, 0x62, 0x0E, 0, 1 };
    for (unsigned r = 0; r < 10; r++)
        CHECK(wm8731_shadow(&c, (uint8_t)r, &v) && v == want[r], "shadow %u = %x", r, v);
    CHECK(!wm8731_shadow(&c, 15, &v) && c.known == WM8731_REGS_RW, "known %x", c.known);
    answer = WM8731_BUSY;
    CHECK(wm8731_write(&c, 5, 8) == WM8731_BUSY && wm8731_shadow(&c, 5, &v) && v == 0 && c.busy == 1, "busy changed the shadow");
    answer = WM8731_NACK;
    CHECK(wm8731_write(&c, 2, 0x2F) == WM8731_NACK && !wm8731_shadow(&c, 2, &v) && c.nacks == 1, "nack left 2 known");
    CHECK(wm8731_write(&c, 15, 0) == WM8731_NACK && c.known == 0, "nacked reset left %x known", c.known);
    answer = WM8731_OK;
    CHECK(wm8731_write(&c, 15, 0) == WM8731_OK && wm8731_shadow(&c, 6, &v) && v == 0x09F, "reset values");

    /* on the wire, through softi2c: START 0x34 b1 b2 STOP, bus held at every clock, free after */
    wm8731_init(&c, wm8731_softi2c_write, &wbus);
    wire_reset();
    CHECK(wm8731_write(&c, 6, 0x162) == WM8731_OK, "wire write");
    CHECK(nlog == 5 && wlog[0] == -1 && wlog[1] == 0x34 && wlog[2] == 0x0D && wlog[3] == 0x62 && wlog[4] == -2,
          "wire: %d entries, %x %x %x", nlog, wlog[1], wlog[2], wlog[3]);
    CHECK(unheld_clocks == 0 && !i2c_hold_held(&hold), "hold: %d unheld clocks, held %d", unheld_clocks, hold.held);
    /* a missing part: NACK, counted, STOP sent, bus free; no retry */
    ack_set[0] = 0x1B;
    wire_reset();
    CHECK(wm8731_write(&c, 9, 1) == WM8731_NACK && c.nacks == 1 && nlog == 3 && wlog[2] == -2 && !hold.held, "nack path");
    ack_set[0] = WM8731_ADDR7;
    /* only 0x1A: the callback refuses any other address with no hook call */
    wire_reset();
    CHECK(wm8731_softi2c_write(&wbus, 0x54, (const uint8_t[2]){0, 0}) == WM8731_REFUSED && hooks == 0 && !hold.held, "0x54 sent");
    CHECK(wm8731_softi2c_write(&wbus, 0x1B, (const uint8_t[2]){0, 0}) == WM8731_REFUSED && hooks == 0, "0x1B sent");
    /* other users of the bus (an EEPROM read, an expander write): held through them, free after */
    uint8_t rd[4], wr[3] = { 2, 0, 0 };
    wire_reset();
    CHECK(softi2c_write_read(&bus, 0x54, (const uint8_t[2]){0, 0}, 2, rd, 4) == SOFTI2C_OK, "eeprom read");
    CHECK(unheld_clocks == 0 && !hold.held, "eeprom read: %d unheld clocks", unheld_clocks);
    wire_reset();
    CHECK(softi2c_write(&bus, 0x20, wr, 3) == SOFTI2C_NACK && unheld_clocks == 0 && !hold.held, "expander write");
    /* an interrupt's codec write at every point of an EEPROM read and an expander
     * write: refused while held (BUSY, no hook call), and the foreground's bytes intact */
    int busy_seen = 0, sent_seen = 0;
    for (int at = 1; at < 400; at++) {
        wm8731_init(&irq_codec, wm8731_softi2c_write, &wbus);
        wire_reset();
        irq_at = at; irq_result = -1;
        softi2c_status_t st = softi2c_write_read(&bus, 0x54, (const uint8_t[2]){0, 0x10}, 2, rd, 2);
        CHECK(st == SOFTI2C_OK && !hold.held, "at %d: read %d held %d", at, st, hold.held);
        /* held: refused with no hook call; free (before the START or after the STOP):
         * sent whole, as a frame of its own */
        int fg = 0;
        if (irq_result == WM8731_BUSY) {
            CHECK(irq_hooks == 0 && irq_codec.busy == 1, "at %d: busy write made %d hooks", at, irq_hooks);
            busy_seen++;
        } else if (irq_result == WM8731_OK) {
            int irq = nlog == 14 && wlog[0] == -1 && wlog[1] == 0x34 && wlog[4] == -2 ? 0 : 9;
            fg = irq ? 0 : 5;
            CHECK(nlog == 14 && wlog[irq] == -1 && wlog[irq + 1] == 0x34 && wlog[irq + 2] == 0x0A && wlog[irq + 3] == 0x08 && wlog[irq + 4] == -2,
                  "at %d: irq frame not whole (%d entries)", at, nlog);
            sent_seen++;
        } else {
            CHECK(irq_result == -1 && nlog == 9, "at %d: irq write %d", at, irq_result);
        }
        CHECK(wlog[fg] == -1 && wlog[fg + 1] == 0xA8 && wlog[fg + 2] == 0 && wlog[fg + 3] == 0x10 && wlog[fg + 4] == -1
              && wlog[fg + 5] == 0xA9 && wlog[fg + 8] == -2, "at %d: foreground bytes changed (%d entries)", at, nlog);
    }
    /* a stuck bus: the recovery clocks hold it too */
    for (int at = 1; at < 200; at++) {
        wm8731_init(&irq_codec, wm8731_softi2c_write, &wbus);
        wire_reset();
        stuck = 4; irq_at = at; irq_result = -1;
        softi2c_write(&bus, 0x20, wr, 3);
        CHECK(irq_result != WM8731_OK || irq_idle, "at %d: irq write sent on a busy wire", at);
        CHECK(!hold.held, "at %d: held after the recovery", at);
    }
    CHECK(busy_seen > 100 && sent_seen >= 2, "interrupt cases: %d busy, %d sent", busy_seen, sent_seen);
    /* idle bus: the interrupt's write goes out whole */
    wm8731_init(&irq_codec, wm8731_softi2c_write, &wbus);
    wire_reset();
    CHECK(wm8731_write(&irq_codec, 5, 8) == WM8731_OK && nlog == 5 && wlog[1] == 0x34 && wlog[2] == 0x0A && wlog[3] == 0x08, "idle irq write");

    printf("codec: %s (%d failures)\n", fails ? "FAIL" : "pass", fails);
    return fails != 0;
}
