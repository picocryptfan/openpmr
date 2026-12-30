/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for KISS on a shared port (packet/kissport.c): KISS, A5 CAT and our C3 5A frames
 * interleaved on one port as the fork's USB path splits them (a whole packet to the CAT unless
 * ours or KISS's, then byte by byte), a FEND inside our frame, the idle gap, heard, the bounds.
 */
#include <stdio.h>
#include <string.h>
#include "kissport.h"
#include "oproto.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static struct kiss_port K;
static struct oproto_dec D;
static int cat_packets, ours, kiss_n;
static uint8_t kiss_got[KISS_MAX];
static size_t kiss_len;
static uint32_t token;
static void got_kiss(void *c, const uint8_t *f, size_t n) { (void)c; kiss_n++; memcpy(kiss_got, f, n); kiss_len = n; }
static void got_op(void *c, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    (void)c; (void)seq;
    struct oproto_msg m;
    if (oproto_msg_decode(type, p, n, &m) == 0 && m.type == OP_PING) { ours++; token = m.u.ping.token; }
}
/* the USB path: as Pmr171Oproto_UsbReceive, then usb_pass */
static void usb(const uint8_t *p, size_t n, uint32_t now)
{
    const bool op_wants = oproto_dec_busy(&D, now) || (n && p[0] == OPROTO_SYNC0 && (n == 1 || p[1] == OPROTO_SYNC1));
    if (!op_wants && !kiss_port_wants(&K, p, n, now)) { cat_packets++; return; }
    for (size_t i = 0; i < n; i++)
        if (kiss_port_take(&K, oproto_dec_busy(&D, now), p[i], now, got_kiss, NULL) < 0)
            oproto_dec_feed(&D, p[i], now, got_op, NULL);
}

/* bytes from the glue's USB ring once the port is open: each to KISS first, else to our decoder */
static void ring(const uint8_t *p, size_t n, uint32_t now)
{
    for (size_t i = 0; i < n; i++)
        if (kiss_port_take(&K, oproto_dec_busy(&D, now), p[i], now, got_kiss, NULL) < 0)
            oproto_dec_feed(&D, p[i], now, got_op, NULL);
}

int main(void)
{
    kiss_port_init(&K);
    oproto_dec_init(&D);
    const uint8_t cat[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x03, 0x0B, 0x12, 0x34 };
    const uint8_t ax[] = { 0x82, 0xA0, 0xA4, 0xA6, 0x40, 0x40, 0x60, 0xC0, 0xDB, 0x03, 0xF0, '!' };
    uint8_t kf[KISS_ENC_MAX(sizeof ax)];
    const size_t kn = kiss_encode(0, KISS_DATA, ax, sizeof ax, kf, sizeof kf);
    struct oproto_msg ping = { .type = OP_PING };
    ping.u.ping.token = 0xC0C0DBC0u;                    /* FENDs and a FESC in our payload */
    uint8_t of[OPROTO_FRAME_MAX];
    const size_t on = oproto_frame_msg(&ping, 7, of, sizeof of);
    CHECK(kn > 0 && on > 0, "frames built");

    uint32_t t = 1000;
    usb(cat, sizeof cat, t);
    CHECK(cat_packets == 1 && !K.heard, "an A5 packet goes to the CAT, the port not heard");
    usb(kf, kn, t += 10);
    CHECK(kiss_n == 1 && kiss_len == sizeof ax && memcmp(kiss_got, ax, sizeof ax) == 0 && K.heard, "KISS: the frame, escapes undone");
    usb(of, on, t += 10);
    CHECK(ours == 1 && token == 0xC0C0DBC0u && kiss_n == 1, "a FEND inside our frame is not KISS");
    usb(cat, sizeof cat, t += 10);
    CHECK(cat_packets == 2, "the CAT again between");
    /* split across packets, ours in two halves, KISS in three */
    usb(of, 3, t += 10); usb(of + 3, on - 3, t += 10);
    usb(kf, 2, t += 10); usb(kf + 2, 5, t += 10); usb(kf + 7, kn - 7, t += 10);
    CHECK(ours == 2 && kiss_n == 2 && cat_packets == 2 && D.skipped == 0, "split packets: each to its own");
    /* FENDs back to back open one frame */
    const uint8_t two[] = { 0xC0, 0xC0, 0x00, 'x', 'y', 0xC0 };
    usb(two, sizeof two, t += 10);
    CHECK(kiss_n == 3 && kiss_len == 2, "FENDs back to back");

    /* a KISS frame cut off by the idle gap: dropped and counted, the next packet is the CAT's */
    usb(kf, 6, t += 10);
    CHECK(kiss_port_busy(&K, t + 400) && !kiss_port_busy(&K, t + KISS_PORT_IDLE_MS), "busy until the idle gap");
    usb(cat, sizeof cat, t += KISS_PORT_IDLE_MS);
    CHECK(cat_packets == 3, "after the gap the CAT's again");
    usb(of, on, t += 10);
    CHECK(ours == 3 && K.idle_drops == 1 && kiss_n == 3, "the cut frame dropped, counted (%u)", (unsigned)K.idle_drops);
    usb(kf, kn, t += 10);
    CHECK(kiss_n == 4, "KISS again after a drop");

    /* commands: the channel access changes once */
    const uint8_t td[] = { 0xC0, 0x01, 30, 0xC0, 0xC0, 0x03, 0, 0xC0 };
    K.set_new = false;
    usb(td, sizeof td, t += 10);
    CHECK(K.set_new && K.seen.txdelay == 30 && K.seen.slottime == 0 && kiss_n == 4, "TX delay and slot time seen");
    struct kiss_settings in = { .txdelay = 255, .persist = 7, .slottime = 0, .txtail = 99, .duplex = 1 }, out;
    kiss_access_clamp(&in, &out);
    CHECK(out.txdelay == 50 && out.persist == 7 && out.slottime == 1 && out.txtail == 10 && out.duplex == 0, "bounds: high");
    in.txdelay = 0; in.slottime = 200; in.txtail = 0;
    kiss_access_clamp(&in, &out);
    CHECK(out.txdelay == 10 && out.slottime == 50 && out.txtail == 0, "bounds: low");

    /* closed: not heard, a partial dropped; a port 1 frame is dropped and doesn't make it heard */
    usb(kf, 4, t += 10);
    kiss_port_close(&K);
    CHECK(!K.heard && !K.in && K.idle_drops == 2, "closed");
    const uint8_t p1[] = { 0xC0, 0x10, 'a', 0xC0 };
    usb(p1, sizeof p1, t += 10);
    CHECK(!K.heard && kiss_n == 4, "a frame for port 1: dropped, not heard");
    usb(kf, kn, t += 10);
    CHECK(K.heard && kiss_n == 5, "heard again");

    /* send-review-2 finding 4: a full USB ring lost bytes inside a frame: dropped and counted, never sent */
    ring(kf, 6, t += 10);
    kiss_port_cut(&K);
    ring(kf + 6, kn - 6, t += 10);
    CHECK(kiss_n == 5 && K.cut_drops == 1, "cut inside a frame: dropped, counted (%u)", (unsigned)K.cut_drops);
    kiss_port_cut(&K);
    CHECK(K.cut_drops == 1, "cut outside a frame: nothing to drop");
    ring(kf, kn, t += 10);
    CHECK(kiss_n == 6 && kiss_len == sizeof ax && memcmp(kiss_got, ax, sizeof ax) == 0, "the next frame whole");
    /* the gap took one frame's end and the next one's FEND: neither piece is sent, the one after is */
    uint8_t gap2[2 * sizeof kf];
    memcpy(gap2, kf + 4, kn - 4);
    memcpy(gap2 + kn - 4, kf, kn);
    ring(kf, kn - 3, t += 10);
    kiss_port_cut(&K);
    ring(gap2, 2 * kn - 4, t += 10);
    CHECK(kiss_n == 7 && kiss_len == sizeof ax && memcmp(kiss_got, ax, sizeof ax) == 0 && K.cut_drops == 2,
          "a gap across two frames: only the whole one after it (%d)", kiss_n);
    /* note 7: an FT-817 EEPROM read or write whose address starts C0 is the CAT's */
    {
        struct kiss_port k; kiss_port_init(&k);
        static const uint8_t rd[] = { 0xC0, 0x01, 0, 0, 0xBB }, wr[] = { 0xC0, 0x01, 0x12, 0x34, 0xBC };
        static const uint8_t kf[] = { 0xC0, 0x00, 0x41, 0x42, 0xC0 }, k5[] = { 0xC0, 0x00, 0x41, 0x42, 0x43 };
        CHECK(!kiss_port_wants(&k, rd, 5, 0) && !kiss_port_wants(&k, wr, 5, 0), "C0 xx xx xx BB/BC: the CAT's");
        CHECK(kiss_port_wants(&k, kf, 5, 0) && kiss_port_wants(&k, k5, 5, 0) && kiss_port_wants(&k, rd, 4, 0),
              "other C0 packets: KISS's");
    }
    /* link-clock-2: a now read before the last byte's stamp is still inside the frame, on both sides of the wrap */
    {
        static const uint32_t at[] = { 5000u, 0u, 0xFFFFFFFFu, 0x80000000u };
        for (size_t i = 0; i < sizeof at / sizeof *at; i++) {
            struct kiss_port k; kiss_port_init(&k);
            (void)kiss_port_take(&k, false, KISS_FEND, at[i], got_kiss, NULL);
            CHECK(kiss_port_busy(&k, at[i]) && kiss_port_busy(&k, at[i] - 1u) && kiss_port_busy(&k, at[i] + KISS_PORT_IDLE_MS - 1u),
                  "in the frame (%lx)", (unsigned long)at[i]);
            CHECK(!kiss_port_busy(&k, at[i] + KISS_PORT_IDLE_MS) && !kiss_port_busy(&k, at[i] + 0x80000000u), "idle (%lx)", (unsigned long)at[i]);
        }
    }
    printf("test_kissport: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
