/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/memmap: MEM to and from the channel record, both ways. */
#include "memmap.h"
#include "cat_proto.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static chan_record_t ROM[CHAN_COUNT];
static int stores;
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static void st(uint16_t i, const chan_record_t *r) { ROM[i] = *r; stores++; }
static uint8_t band(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static const struct chan_backend BE = { ld, st, band };
static const struct memmap_limits LIM = { 100000, 470000000 };   /* made up for the test */

static struct oproto_msg mem_set(uint16_t i, uint8_t fl, uint32_t rx, uint32_t tx, uint8_t mode, uint16_t tone, const char *name)
{
    struct oproto_msg m = { .type = OP_MEM_SET };
    m.u.mem.index = i; m.u.mem.flags = fl; m.u.mem.rx_hz = rx; m.u.mem.tx_hz = tx; m.u.mem.mode = mode;
    m.u.mem.tone_dhz = tone; m.u.mem.name_len = (uint8_t)strlen(name); m.u.mem.name = (const uint8_t *)name;
    return m;
}

static void t_tables(void)
{
    CHECK(memmap_tone_dhz(0) == 0 && memmap_tone_dhz(1) == 670 && memmap_tone_dhz(9) == 885 && memmap_tone_dhz(55) == 2541);
    /* chan-trace: the stock indexes UHSDR's 55 tones, not the 50 standard ones */
    CHECK(MEMMAP_TONES == 55 && memmap_tone_dhz(24) == 1462 && memmap_tone_dhz(25) == 1500 && memmap_tone_dhz(26) == 1514);
    CHECK(memmap_tone_dhz(45) == 2138 && memmap_tone_dhz(47) == 2213 && memmap_tone_dhz(51) == 2371 && memmap_tone_dhz(53) == 2455);
    CHECK(memmap_tone_dhz(56) == 0 && memmap_tone_index(0) == 0 && memmap_tone_index(1000) == 13 && memmap_tone_index(1001) == -1);
    for (uint8_t i = 1; i <= MEMMAP_TONES; i++) CHECK(memmap_tone_index(memmap_tone_dhz(i)) == i);
    for (uint8_t m = 0; m <= 7; m++) {
        uint8_t back = memmap_mode_to_op(memmap_mode_from_op(m));
        CHECK(back == m || (m == 6 && back == 7));     /* one stock digital mode */
    }
    CHECK(memmap_mode_to_op(CAT_M_WFM) == 5 && memmap_mode_to_op(CAT_M_DMR) == 5 && memmap_mode_to_op(CAT_M_PKT) == 5);
}

/* chan-trace: the name at block 0x27 (record 0x03), TX tone 0x58, RX tone 0x5C; CAT 0x40/0x41 unchanged */
static void t_layout(void)
{
    CHECK(offsetof(chan_record_t, name) == 0x27 && offsetof(chan_record_t, tx_ctcss) == 0x58 && offsetof(chan_record_t, rx_ctcss) == 0x5C);
    chan_init(&BE);
    uint8_t w[32] = { 0, 9, CAT_M_NFM, CAT_M_NFM, 0x08, 0xBB, 0xB7, 0xC0, 0x08, 0xBB, 0xB7, 0xC0, 3, 7, 'T', 'o', 'n', 'e', 's' };
    CHECK(chan_write_wire(9, w) == 0);
    const uint8_t *b = (const uint8_t *)chan_get(9);
    CHECK(b[0x5C] == 3 && b[0x58] == 7 && !memcmp(b + 0x27, "Tones", 5));
    uint8_t out[24];
    CHECK(chan_read_wire(9, out) == 0 && out[10] == 3 && out[11] == 7 && !memcmp(out + 12, "Tones", 5));
    memset(&ROM[9], 0, sizeof ROM[9]); stores = 0;
}

static void t_both_ways(void)
{
    struct oproto_msg a;
    chan_init(&BE);
    CHECK(memmap_get(7, &a) == OPE_OK && a.type == OP_MEM && a.u.mem.flags == 0 && a.u.mem.rx_hz == 0 && a.u.mem.name_len == 0);
    memset(ROM[7]._pre, 0x5A, sizeof ROM[7]._pre); ROM[7].rx_ctcss = 4; ROM[7]._pad3[0] = 0x33;  /* fields MEM doesn't carry */
    chan_init(&BE);
    struct oproto_msg s = mem_set(7, 3, 145500000, 145000000, 5, 885, "Repeater 7");
    CHECK(memmap_set(&s, &LIM, &a) == OPE_OK && stores == 1);
    const chan_record_t *r = &ROM[7];
    CHECK(r->rx_hz == 145500000 && r->tx_hz == 145000000 && r->rx_mode == CAT_M_NFM && r->tx_mode == CAT_M_NFM);
    CHECK(r->tx_ctcss == 9 && r->rx_ctcss == 4 && !memcmp(r->name, "Repeater 7\0\0", 12));
    CHECK((r->flags & CHAN_FLAG_SKIP) && (r->flags & CHAN_FLAG_SPLIT) && r->band == 2);
    CHECK(r->_pre[0] == 0x5A && r->_pre[31] == 0x5A && r->_pad3[0] == 0x33);
    CHECK(a.u.mem.index == 7 && a.u.mem.flags == 3 && a.u.mem.rx_hz == 145500000 && a.u.mem.tx_hz == 145000000);
    CHECK(a.u.mem.mode == 5 && a.u.mem.tone_dhz == 885 && a.u.mem.name_len == 10 && !memcmp(a.u.mem.name, "Repeater 7", 10));

    /* through the codec: MEM_SET bytes in, MEM bytes out */
    uint8_t buf[64]; struct oproto_msg d, back;
    s = mem_set(8, 1, 7074000, 7074000, 7, 0, "FT8 40m");
    int n = oproto_msg_encode(&s, buf, sizeof buf);
    CHECK(n > 0 && oproto_msg_decode(OP_MEM_SET, buf, (size_t)n, &d) == OPE_OK);
    CHECK(memmap_set(&d, &LIM, &a) == OPE_OK);
    n = oproto_msg_encode(&a, buf, sizeof buf);
    CHECK(n > 0 && oproto_msg_decode(OP_MEM, buf, (size_t)n, &back) == OPE_OK);
    CHECK(back.u.mem.flags == 1 && back.u.mem.mode == 7 && back.u.mem.tone_dhz == 0 && back.u.mem.name_len == 7);
    CHECK(ROM[8].rx_mode == CAT_M_DIGI && !(ROM[8].flags & CHAN_FLAG_SPLIT) && !(ROM[8].flags & CHAN_FLAG_SKIP) && ROM[8].band == 1);

    /* a wide FM channel set with FM keeps wide FM; a new mode replaces it */
    ROM[9] = (chan_record_t){ .rx_hz = 98100000, .tx_hz = 98100000, .rx_mode = CAT_M_WFM, .tx_mode = CAT_M_WFM };
    chan_init(&BE);
    CHECK(memmap_get(9, &a) == OPE_OK && a.u.mem.mode == 5 && a.u.mem.flags == 1);
    s = mem_set(9, 1, 98100000, 98100000, 5, 0, "CBC");
    CHECK(memmap_set(&s, &LIM, &a) == OPE_OK && ROM[9].rx_mode == CAT_M_WFM);
    s.u.mem.mode = 4;
    CHECK(memmap_set(&s, &LIM, &a) == OPE_OK && ROM[9].rx_mode == CAT_M_AM && ROM[9].tx_mode == CAT_M_AM && a.u.mem.mode == 4);

    /* not in use: cleared, the rest kept */
    s = mem_set(7, 0, 0, 0, 0, 0, "");
    CHECK(memmap_set(&s, &LIM, &a) == OPE_OK && a.u.mem.flags == 0 && a.u.mem.rx_hz == 0 && a.u.mem.name_len == 0);
    CHECK(ROM[7].rx_ctcss == 4 && ROM[7]._pre[0] == 0x5A && !(ROM[7].flags & CHAN_FLAG_SKIP));
}

static void t_refused(void)
{
    struct oproto_msg a;
    chan_init(&BE);
    struct oproto_msg ok = mem_set(20, 1, 146520000, 146520000, 5, 1000, "Simplex");
    CHECK(memmap_set(&ok, &LIM, &a) == OPE_OK);
    chan_record_t was = ROM[20]; int st0 = stores;
    struct oproto_msg bad[9];
    for (int i = 0; i < 9; i++) bad[i] = ok;
    bad[0].u.mem.index = CHAN_COUNT;
    bad[1].u.mem.flags = 5;
    bad[2].u.mem.mode = 8;
    bad[3].u.mem.rx_hz = LIM.lo_hz - 1;
    bad[4].u.mem.tx_hz = LIM.hi_hz + 1;
    bad[5].u.mem.tone_dhz = 1001;
    bad[6] = mem_set(20, 1, 146520000, 146520000, 5, 0, "Thirteen char");
    bad[7] = mem_set(20, 1, 146520000, 146520000, 5, 0, "tab\there");
    bad[8].u.mem.name_len = 3; bad[8].u.mem.name = NULL;
    for (int i = 0; i < 9; i++) CHECK(memmap_set(&bad[i], &LIM, &a) == OPE_BAD_VALUE);
    CHECK(stores == st0 && !memcmp(&ROM[20], &was, sizeof was));
    CHECK(memmap_get(CHAN_COUNT, &a) == OPE_BAD_VALUE);
    chan_record_t r = was;
    CHECK(chan_write_record(CHAN_COUNT, &r) == -1 && stores == st0);   /* never clamped onto 999 */
}

int main(void)
{
    t_tables(); t_layout(); t_both_ways(); t_refused();
    printf("memmap: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
