/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/memmap: MEM to and from the channel record, both ways. */
#include "memmap.h"
#include "chanui.h"
#include "cat_proto.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static chan_record_t ROM[CHAN_COUNT];
static int stores;
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static int refuse;
static int st(uint16_t i, const chan_record_t *r) { if (refuse) return -1; ROM[i] = *r; stores++; return 0; }
static uint8_t EXT[CHAN_COUNT][CHAN_EXT_SIZE];
static bool has_ext[CHAN_COUNT];
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { if (!has_ext[i]) return false; memcpy(e, EXT[i], CHAN_EXT_SIZE); return true; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { if (refuse) return -1; memcpy(EXT[i], e, CHAN_EXT_SIZE); has_ext[i] = true; return 0; }
static uint8_t band(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static const struct chan_backend BE = { ld, st, band, NULL, NULL, NULL };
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

/* chan-trace: the name at block 0x27 (record 0x03), TX tone 0x58, RX tone 0x5C; CAT 0x40/0x41 carry TX then RX */
static void t_layout(void)
{
    CHECK(offsetof(chan_record_t, name) == 0x27 && offsetof(chan_record_t, tx_ctcss) == 0x58 && offsetof(chan_record_t, rx_ctcss) == 0x5C);
    chan_init(&BE);
    uint8_t w[32] = { 0, 9, CAT_M_NFM, CAT_M_NFM, 0x08, 0xBB, 0xB7, 0xC0, 0x08, 0xBB, 0xB7, 0xC0, 3, 7, 'T', 'o', 'n', 'e', 's' };
    CHECK(chan_write_wire(9, w) == 0);
    const uint8_t *b = (const uint8_t *)chan_get(9);
    CHECK(b[0x58] == 3 && b[0x5C] == 7 && !memcmp(b + 0x27, "Tones", 5));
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

static const struct memmap_chan_limits CL = { 2, { { 1800000, 54000000 }, { 136000000, 470000000 } } };  /* made up */

static struct oproto_chan got(const struct oproto_msg *a)
{
    struct oproto_chan c;
    CHECK(a->type == OP_CHAN && oproto_chan_parse(a->u.chan.tags, a->u.chan.len, false, &c) == OPE_OK);
    return c;
}

static int chan_set(uint16_t idx, const struct oproto_chan *c, struct oproto_msg *a, uint8_t *buf)
{
    static uint8_t tags[512];
    int n = oproto_chan_tags(c, tags, sizeof tags);
    CHECK(n >= 0);
    struct oproto_msg s = { .type = OP_CHAN_SET };
    s.u.chan.index = idx; s.u.chan.len = (uint16_t)n; s.u.chan.tags = tags;
    return memmap_chan_set(&s, &CL, buf, 1022, a);
}

/* A refused save: OP_ERROR "not stored", and the old record still reads back. */
static void t_not_stored(void)
{
    struct oproto_msg a;
    const struct chan_backend bx = { ld, st, band, ldx, stx, NULL };
    chan_init(&bx);
    struct oproto_msg ok = mem_set(21, 1, 146520000, 146520000, 5, 1000, "Simplex");
    CHECK(memmap_set(&ok, &LIM, &a) == OPE_OK);
    const chan_record_t was = ROM[21];
    struct oproto_msg other = mem_set(21, 1, 146550000, 146550000, 5, 1000, "Other");
    refuse = 1;
    CHECK(memmap_set(&other, &LIM, &a) == OPE_NOT_STORED);
    CHECK(!memcmp(&ROM[21], &was, sizeof was) && chan_get(21)->rx_hz == 146520000);
    chan_record_t r = was;
    r.rx_hz = r.tx_hz = 146580000;
    CHECK(chan_write_record(21, &r) == CHAN_NOT_STORED && chan_get(21)->rx_hz == 146520000);
    uint8_t e[CHAN_EXT_SIZE] = { 1, 0x01 }, g[CHAN_EXT_SIZE];
    CHECK(chan_set_ext(21, e) == CHAN_NOT_STORED && chan_get_ext(21, g) == 1 && g[0] == 0);
    refuse = 0;
    CHECK(chan_set_ext(21, e) == 0 && chan_get_ext(21, g) == 0 && !memcmp(g, e, sizeof e));
    CHECK(chan_get_ext(CHAN_COUNT, g) == -1 && chan_set_ext(CHAN_COUNT, e) == -1);
    chan_init(&BE);                             /* no ext backend */
    CHECK(chan_set_ext(21, e) == CHAN_NOT_STORED && chan_get_ext(21, g) == 1);
}

static void t_chan(void)
{
    memset(ROM, 0, sizeof ROM); stores = 0;
    chan_record_t *r = &ROM[20];
    r->rx_hz = 146940000; r->tx_hz = 146340000; r->rx_mode = r->tx_mode = CAT_M_NFM;
    r->tx_ctcss = 9; r->rx_ctcss = 25; memcpy(r->name, "Repeater", 8); r->flags = CHAN_FLAG_SKIP | CHAN_FLAG_SPLIT | 0x0100;
    r->_pre[0] = 0x11; r->_pad3[0] = 0x33; r->_pad5[1] = 0x44; r->band = 2;
    chan_init(&BE);
    uint8_t buf[1024], buf2[1024];
    struct oproto_msg a, b;
    /* read: every field, offset derived, raw with the named bytes zeroed */
    CHECK(memmap_chan_get(20, buf, 1022, &a) == OPE_OK && a.u.chan.index == 20);
    struct oproto_chan c = got(&a);
    CHECK(c.rx_hz == 146940000 && c.tx_hz == 146340000 && c.offset_hz == -600000 && c.mode == 5);
    CHECK(c.tx_tone == 885 && c.rx_tone == 1500 && c.name_len == 8 && !memcmp(c.name, "Repeater", 8) && c.flags == OPROTO_CF_SKIP);
    CHECK(c.raw_len == CHAN_RECORD_SIZE && c.raw[0] == 0x11 && c.raw[0x27] == 0 && c.raw[0x3C] == 0 && c.raw[0x49] == 0x01);
    CHECK(!(c.have & OPROTO_TAG_BIT(OPT_POWER)) && !(c.have & OPROTO_TAG_BIT(OPT_DMR_OWN)));
    /* a small client: raw left out */
    CHECK(memmap_chan_get(20, buf2, 62, &b) == OPE_OK && !(got(&b).have & OPROTO_TAG_BIT(OPT_RAW)) && b.u.chan.len <= 62);
    /* full round trip: every tag of 20 onto empty 21 gives back the same record */
    CHECK(chan_set(21, &c, &b, buf2) == OPE_OK && stores == 1);
    CHECK(!memcmp(&ROM[21], &ROM[20], sizeof ROM[20]));
    /* fields not sent are kept */
    struct oproto_chan n = { .have = OPROTO_TAG_BIT(OPT_NAME), .name_len = 3, .name = (const uint8_t *)"New" };
    CHECK(chan_set(21, &n, &b, buf2) == OPE_OK && !memcmp(ROM[21].name, "New\0", 4) && ROM[21].rx_hz == 146940000 && ROM[21].tx_ctcss == 9);
    CHECK(ROM[21]._pad3[0] == 0x33 && (ROM[21].flags & CHAN_FLAG_SKIP));
    /* chan-txoff: the record's TX-off bit is FLAGS bit 1 both ways, named (not in raw) */
    ROM[22] = ROM[20]; ROM[22].flags |= CHAN_FLAG_TX_OFF;
    chan_init(&BE);
    CHECK(memmap_chan_get(22, buf, 1022, &a) == OPE_OK && got(&a).flags == (OPROTO_CF_SKIP | OPROTO_CF_TX_OFF));
    CHECK(got(&a).raw[0x4B] == 0);                               /* flags 0x48, its top byte 0x4B */
    struct oproto_chan fl = { .have = OPROTO_TAG_BIT(OPT_FLAGS), .flags = OPROTO_CF_TX_OFF };
    CHECK(chan_set(21, &fl, &b, buf2) == OPE_OK && (ROM[21].flags & CHAN_FLAG_TX_OFF) && !(ROM[21].flags & CHAN_FLAG_SKIP));
    fl.flags = 0;
    CHECK(chan_set(21, &fl, &b, buf2) == OPE_OK && !(ROM[21].flags & CHAN_FLAG_TX_OFF));
    /* M16: an edit keeps the levels saved with a channel; a new one where an emptied one left its mark has none */
    const chan_record_t was21 = ROM[21];
    ROM[21].flags |= CHAN_FLAG_LEVELS; chan_init(&BE);
    CHECK(chan_set(21, &fl, &b, buf2) == OPE_OK && (ROM[21].flags & CHAN_FLAG_LEVELS));
    /* a list from a file, or the app, over a used channel: at another frequency it is another channel, without them */
    struct oproto_chan ov = { .have = OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_MODE), .rx_hz = 146940000u, .mode = 5 };
    CHECK(ROM[21].rx_hz == 146940000u && chan_set(21, &ov, &b, buf2) == OPE_OK && (ROM[21].flags & CHAN_FLAG_LEVELS));
    ov.rx_hz = 145200000u;
    CHECK(chan_set(21, &ov, &b, buf2) == OPE_OK && ROM[21].rx_hz == 145200000u && !(ROM[21].flags & CHAN_FLAG_LEVELS));
    {   /* MEM_SET, the older message, the same */
        struct oproto_msg ms1; const struct memmap_limits li = { 100000u, 480000000u };
        chan_record_t r1 = ROM[21]; const chan_record_t from = r1;
        memmap_to_mem(&from, 21, &ms1);
        r1.flags |= CHAN_FLAG_LEVELS;
        CHECK(memmap_from_mem(&r1, &ms1, &li) == OPE_OK && (r1.flags & CHAN_FLAG_LEVELS));
        ms1.u.mem.rx_hz = 145300000u;
        CHECK(memmap_from_mem(&r1, &ms1, &li) == OPE_OK && r1.rx_hz == 145300000u && !(r1.flags & CHAN_FLAG_LEVELS));
    }
    ROM[21].flags |= CHAN_FLAG_LEVELS;
    ROM[21].rx_hz = 0; chan_init(&BE);
    struct oproto_chan nw = { .have = OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_MODE), .rx_hz = 145500000u, .mode = 5 };
    CHECK(chan_set(21, &nw, &b, buf2) == OPE_OK && ROM[21].rx_hz == 145500000u && !(ROM[21].flags & CHAN_FLAG_LEVELS));
    ROM[21] = was21; chan_init(&BE);                 /* as it was, for the rows below */
    /* offset alone moves TX; a new channel from RX alone is simplex FM */
    struct oproto_chan o = { .have = OPROTO_TAG_BIT(OPT_OFFSET_HZ), .offset_hz = 600000 };
    CHECK(chan_set(21, &o, &b, buf2) == OPE_OK && ROM[21].tx_hz == 147540000 && got(&b).offset_hz == 600000);
    struct oproto_chan f = { .have = OPROTO_TAG_BIT(OPT_RX_HZ), .rx_hz = 7074000 };
    CHECK(chan_set(30, &f, &b, buf2) == OPE_OK && ROM[30].tx_hz == 7074000 && ROM[30].rx_mode == CAT_M_NFM);
    /* refused whole, nothing written */
    int before = stores;
    chan_record_t keep = ROM[21];
    struct oproto_chan bad[] = {
        { .have = OPROTO_TAG_BIT(OPT_TX_TONE) | OPROTO_TAG_BIT(OPT_NAME), .tx_tone = 1234, .name_len = 1, .name = (const uint8_t *)"X" },
        { .have = OPROTO_TAG_BIT(OPT_RX_HZ), .rx_hz = 60000000 },
        { .have = OPROTO_TAG_BIT(OPT_TX_HZ) | OPROTO_TAG_BIT(OPT_OFFSET_HZ), .tx_hz = 146940000, .offset_hz = 5 },
        { .have = OPROTO_TAG_BIT(OPT_NAME), .name_len = 13, .name = (const uint8_t *)"Thirteen char" },
        { .have = OPROTO_TAG_BIT(OPT_RAW), .raw_len = 3, .raw = (const uint8_t *)"abc" },
        { .have = OPROTO_TAG_BIT(OPT_DMR_OWN), .dmr_own = 1 },
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(chan_set(21, &bad[i], &b, buf2) == OPE_BAD_VALUE);
    struct oproto_chan e = { .have = OPROTO_TAG_BIT(OPT_TX_TONE), .tx_tone = 885 };
    CHECK(chan_set(31, &e, &b, buf2) == OPE_BAD_VALUE);      /* empty, no RX */
    CHECK(stores == before && !memcmp(&ROM[21], &keep, sizeof keep));
    /* DMR: ids, colour code, slot and call type over the name area; a name refused */
    struct oproto_chan d = { .have = OPROTO_TAG_BIT(OPT_MODE) | OPROTO_TAG_BIT(OPT_DMR_OWN) | OPROTO_TAG_BIT(OPT_DMR_CALL) |
        OPROTO_TAG_BIT(OPT_DMR_CC) | OPROTO_TAG_BIT(OPT_DMR_SLOT) | OPROTO_TAG_BIT(OPT_DMR_TYPE),
        .mode = 9, .dmr_own = 1234567, .dmr_call = 91, .dmr_cc = 1, .dmr_slot = 2, .dmr_type = 1 };
    CHECK(chan_set(21, &d, &b, buf2) == OPE_OK);
    c = got(&b);
    CHECK(c.mode == 9 && c.dmr_own == 1234567 && c.dmr_call == 91 && c.dmr_cc == 1 && c.dmr_slot == 2 && c.dmr_type == 1);
    CHECK(!(c.have & OPROTO_TAG_BIT(OPT_NAME)) && ROM[21].rx_mode == CAT_M_DMR);
    CHECK(chan_set(21, &n, &b, buf2) == OPE_BAD_VALUE);
    /* RX 0 clears */
    struct oproto_chan z = { .have = OPROTO_TAG_BIT(OPT_RX_HZ) };
    CHECK(chan_set(21, &z, &b, buf2) == OPE_OK && ROM[21].rx_hz == 0 && ROM[21]._pad3[0] == 0 && got(&b).have == OPROTO_TAG_BIT(OPT_RX_HZ));
    CHECK(memmap_chan_get(CHAN_COUNT, buf, 1022, &a) == OPE_BAD_VALUE);
    /* info and range */
    struct oproto_chan_info ci;
    memmap_chan_info(&CL, &ci);
    CHECK(ci.count == CHAN_COUNT && ci.name_len == 12 && ci.raw_len == CHAN_RECORD_SIZE && ci.n_ranges == 2 && ci.tones[6] == 0x7F);
    CHECK((ci.fields & OPROTO_TAG_BIT(OPT_RAW)) && !(ci.fields & OPROTO_TAG_BIT(OPT_RX_DCS)) && !ci.dcs[0] && !ci.n_power);
    uint16_t end;
    CHECK(memmap_chan_range(998, 5, &end) == OPE_OK && end == 1000 && memmap_chan_range(0, 1000, &end) == OPE_OK && end == 1000);
    CHECK(memmap_chan_range(1000, 1, &end) == OPE_BAD_VALUE && memmap_chan_range(0, 0, &end) == OPE_BAD_VALUE);
    for (uint8_t m = 0; m <= OPROTO_CHAN_MODE_MAX; m++) {
        uint8_t back = memmap_chan_mode_to_op(memmap_chan_mode_from_op(m));
        CHECK(back == m || (m == 6 && back == 7));
    }
    memset(ROM, 0, sizeof ROM); stores = 0;
}

/* chan-steps: POWER_STEP on a radio in steps only; 0-25 stored in our extension, 26 refused with nothing
 * written; an extension with byte 5 at 0 (any build before) reads as the step its level recalls as. */
/* watts-app: tag 0x0E. The stand-in's rule: whole watts to 20, step 2 (level 3) beside 1-4 W, step 6 (level 4) from 5 W */
static uint8_t w_byte(uint16_t dw, uint8_t *lv)
{
    if (dw < 10u || dw > 200u) return 0;
    *lv = dw < 50u ? 3u : 4u;
    return (uint8_t)(0x80u + dw / 10u);
}
static uint16_t w_dw(uint8_t b) { return (uint16_t)((b & 0x7Fu) * 10u); }
static void t_watts(void)
{
    static uint8_t buf[1024];
    struct oproto_msg a;
    struct oproto_chan_info ci;
    const uint32_t S = OPROTO_TAG_BIT(OPT_POWER_STEP), W = OPROTO_TAG_BIT(OPT_WATTS), RX = OPROTO_TAG_BIT(OPT_RX_HZ);
    struct oproto_chan k = { .have = RX | W, .rx_hz = 14200000, .watts_dw = 50 };
    memmap_chan_info(&CL, &ci);                                       /* no figures: not listed, ignored, not told */
    CHECK(!(ci.fields & W) && chan_set(12, &k, &a, buf) == OPE_OK && !(got(&a).have & W) && chanui_ext_step(12) == 0);
    chanui_watts_set(w_byte, w_dw);
    memmap_chan_info(&CL, &ci);
    CHECK((ci.fields & W) && (ci.fields & (1u << 14)) && OPT_WATTS == 0x0E);
    CHECK(chan_set(12, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 50 && got(&a).power_step == 6);     /* watts alone */
    CHECK(EXT[12][CHANUI_EXT_STEP] == 0x85 && EXT[12][CHANUI_EXT_POWER] == 4);
    k.have = RX | S | W; k.power_step = 6;                            /* sent back whole, by an app that knows the tag or not */
    CHECK(chan_set(12, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 50);
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 50);                                /* copied to an empty one */
    k.power_step = 2;                                                 /* an older app's new step, the watts sent back unread */
    CHECK(chan_set(12, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 0 && got(&a).power_step == 2);
    CHECK(chan_set(14, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 0 && got(&a).power_step == 2);      /* on an empty one too */
    k.have = RX | S; k.power_step = 6;                                /* an older app's file, no tag: the step it kept stays watts */
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 50);
    k.have = RX | S | W; k.watts_dw = 0;                              /* this app: by step, that step */
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 0 && got(&a).power_step == 6);
    k.have = RX | W; k.watts_dw = 30;
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 30 && got(&a).power_step == 2);
    k.watts_dw = 0;                                                   /* 0 alone sets nothing */
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 30);
    k.watts_dw = 210;                                                 /* over 20 W: refused whole */
    k.rx_hz = 14300000;
    CHECK(chan_set(13, &k, &a, buf) == OPE_BAD_VALUE && chan_get(13)->rx_hz == 14200000 && chanui_ext_dw(13) == 30);
    k.watts_dw = 5;                                                   /* no figure for it: refused, never more */
    CHECK(chan_set(13, &k, &a, buf) == OPE_BAD_VALUE && chanui_ext_dw(13) == 30);
    uint8_t x[CHAN_EXT_SIZE];                                         /* a level another table gave: sent back whole, kept */
    CHECK(chan_get_ext(13, x) == 0);
    x[CHANUI_EXT_POWER] = 1;
    CHECK(chan_set_ext(13, x) == 0 && memmap_chan_get(13, buf, 1022, &a) == OPE_OK && got(&a).power_step == 1);
    k = (struct oproto_chan){ .have = RX | S | W, .rx_hz = 14200000, .watts_dw = 30, .power_step = 1 };
    CHECK(chan_set(13, &k, &a, buf) == OPE_OK && got(&a).watts_dw == 30 && got(&a).power_step == 1);
    CHECK(chanui_ext_power_next(13, false, 31, 50, x) == -1);         /* a step over the top, watts or not */
    memset(EXT[15], 0x77, CHAN_EXT_SIZE); EXT[15][0] = CHANUI_EXT_VERSION; has_ext[15] = 1;     /* a slot not in use: what it held doesn't stay */
    CHECK(chanui_ext_power_next(15, true, -1, 50, x) == 1);
    for (unsigned i = 1; i < CHAN_EXT_SIZE; i++)
        CHECK(x[i] == (i == CHANUI_EXT_STEP ? 0x85 : i == CHANUI_EXT_POWER ? 4 : 0));
    memset(EXT[15], 0, CHAN_EXT_SIZE); has_ext[15] = 0;
    chanui_power_steps(false);
    CHECK(!chanui_watts_on());                                        /* UHSDR's levels: no watts either */
    chanui_power_steps(true);
    k.rx_hz = 0;
    for (uint16_t i = 12; i < 15; i++) CHECK(chan_set(i, &k, &a, buf) == OPE_OK);
    chanui_watts_set(NULL, NULL);
}

static void t_steps(void)
{
    static uint8_t buf[1024];
    struct oproto_msg a;
    struct oproto_chan_info ci;
    struct oproto_chan c;
    static const struct chan_backend bx = { ld, st, band, ldx, stx, NULL };
    memset(ROM, 0, sizeof ROM); memset(has_ext, 0, sizeof has_ext); refuse = 0;
    chan_init(&bx);
    memset(&c, 0, sizeof c);
    c.have = OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_POWER_STEP);
    c.rx_hz = 145500000; c.power_step = 7;
    chanui_power_steps(false);
    memmap_chan_info(&CL, &ci);
    CHECK(!(ci.fields & OPROTO_TAG_BIT(OPT_POWER_STEP)));
    CHECK(chan_set(3, &c, &a, buf) == OPE_OK && !(got(&a).have & OPROTO_TAG_BIT(OPT_POWER_STEP)) && !has_ext[3]);
    chanui_power_steps(true);
    memmap_chan_info(&CL, &ci);
    CHECK(ci.fields & OPROTO_TAG_BIT(OPT_POWER_STEP));
    for (unsigned s = 0; s <= OPROTO_CHAN_STEP_MAX; s++) {
        c.power_step = (uint8_t)s;
        CHECK(chan_set(3, &c, &a, buf) == OPE_OK);
        const struct oproto_chan g = got(&a);
        CHECK((g.have & OPROTO_TAG_BIT(OPT_POWER_STEP)) && g.power_step == s && chanui_ext_step(3) == s);
    }
    c.power_step = OPROTO_CHAN_STEP_MAX + 1u; c.rx_hz = 146000000;   /* steps-30-fix (M2): 31, was 26 */
    CHECK(OPROTO_CHAN_STEP_MAX == 30u && chan_set(3, &c, &a, buf) == OPE_BAD_VALUE && chan_get(3)->rx_hz == 145500000
          && chanui_ext_step(3) == OPROTO_CHAN_STEP_MAX);
    const uint8_t v1[CHAN_EXT_SIZE] = { 1, 0, 4 };
    CHECK(chan_set_ext(3, v1) == 0 && memmap_chan_get(3, buf, 1022, &a) == OPE_OK && got(&a).power_step == 6);
    /* chan-steps-3: a set without 0x0D keeps a channel's step, level and DCS; a slot not in use starts
     * clean (as the radio's own save), with 0x0D or without, on either kind of radio */
    struct oproto_chan k = { .have = OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_POWER_STEP), .rx_hz = 146520000, .power_step = 20 };
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && chanui_ext_step(9) == 20);
    uint8_t x[CHAN_EXT_SIZE];
    CHECK(chan_get_ext(9, x) == 0 && x[CHANUI_EXT_POWER] != 0);
    x[CHANUI_EXT_DCS] = 7; x[CHANUI_EXT_DCS_INV] = 1;
    CHECK(chan_set_ext(9, x) == 0);
    k.have = OPROTO_TAG_BIT(OPT_RX_HZ); k.power_step = 0; k.rx_hz = 146550000;          /* in use */
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && got(&a).power_step == 20 && !memcmp(EXT[9], x, sizeof x));
    k.rx_hz = 0;                                                                        /* cleared */
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && !memcmp(EXT[9], x, sizeof x));
    k.rx_hz = 146520000;                                                                /* made again */
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && got(&a).power_step == 0 && chanui_ext_step(9) == 0);
    CHECK(chanui_ext_power(9) == 0 && !EXT[9][CHANUI_EXT_DCS] && !EXT[9][CHANUI_EXT_DCS_INV]);
    k.rx_hz = 0;
    CHECK(chan_set_ext(9, x) == 0 && chan_set(9, &k, &a, buf) == OPE_OK);
    k.have |= OPROTO_TAG_BIT(OPT_POWER_STEP); k.power_step = 3; k.rx_hz = 146520000;     /* made again, 0x0D */
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && got(&a).power_step == 3 && chanui_ext_step(9) == 3);
    CHECK(!EXT[9][CHANUI_EXT_DCS] && !EXT[9][CHANUI_EXT_DCS_INV]);
    t_watts();
    chanui_power_steps(false);
    k.have = OPROTO_TAG_BIT(OPT_RX_HZ); k.rx_hz = 0;
    CHECK(chan_set_ext(9, x) == 0 && chan_set(9, &k, &a, buf) == OPE_OK);
    k.rx_hz = 146520000;                                                                /* a watts model */
    CHECK(chan_set(9, &k, &a, buf) == OPE_OK && chanui_ext_power(9) == 0 && !EXT[9][CHANUI_EXT_DCS]);
    chan_init(&BE);
}

/* chan-capacity: a CHAN_SET (or the radio's own save) whose ext can't be stored stores nothing
 * and answers NOT_STORED; the backend stores both in one step (chanstore_put_both). */
static int refuse_both, boths;
static int stb(uint16_t i, const chan_record_t *r, const uint8_t e[CHAN_EXT_SIZE])
{
    if (refuse_both) return -1;
    ROM[i] = *r; memcpy(EXT[i], e, CHAN_EXT_SIZE); has_ext[i] = true; boths++;
    return 0;
}
static void t_whole(void)
{
    static uint8_t buf[1024];
    struct oproto_msg a;
    static const struct chan_backend bw = { ld, st, band, ldx, stx, stb };
    memset(ROM, 0, sizeof ROM); memset(has_ext, 0, sizeof has_ext); refuse = 0; refuse_both = 1; boths = 0;
    chan_init(&bw);
    chanui_power_steps(true);
    struct oproto_chan k = { .have = OPROTO_TAG_BIT(OPT_RX_HZ) | OPROTO_TAG_BIT(OPT_POWER_STEP), .rx_hz = 146520000, .power_step = 20 };
    const int s0 = stores;
    CHECK(chan_set(4, &k, &a, buf) == OPE_NOT_STORED && stores == s0 && !has_ext[4] && chan_get(4)->rx_hz == 0);
    refuse_both = 0;
    CHECK(chan_set(4, &k, &a, buf) == OPE_OK && boths == 1 && stores == s0 && ROM[4].rx_hz == 146520000 && chanui_ext_step(4) == 20);
    refuse_both = 1; k.rx_hz = 146550000; k.power_step = 3;     /* an edit refused: the old record and ext stay */
    CHECK(chan_set(4, &k, &a, buf) == OPE_NOT_STORED && ROM[4].rx_hz == 146520000 && chan_get(4)->rx_hz == 146520000);
    CHECK(chanui_ext_step(4) == 20 && boths == 1 && stores == s0);
    k.have = OPROTO_TAG_BIT(OPT_RX_HZ);                          /* no 0x0D, in use: the record alone */
    CHECK(chan_set(4, &k, &a, buf) == OPE_OK && stores == s0 + 1 && ROM[4].rx_hz == 146550000 && chanui_ext_step(4) == 20);
    const struct chanui_vfo v = { .rx_hz = 145000000, .power = 3 };   /* the radio's own save, a new channel */
    char name[CHAN_NAME_LEN] = "T";
    CHECK(chanui_store_vfo(5, &v, name) == CHAN_NOT_STORED && ROM[5].rx_hz == 0 && !has_ext[5] && chan_get(5)->rx_hz == 0);
    refuse_both = 0;
    CHECK(chanui_store_vfo(5, &v, name) == 0 && boths == 2 && ROM[5].rx_hz == 145000000 && chanui_ext_power(5) == 3);
    chanui_power_steps(false);
    chan_init(&BE);
}

int main(void)
{
    t_steps();
    t_whole();
    t_tables(); t_layout(); t_chan(); t_both_ways(); t_refused(); t_not_stored();
    printf("memmap: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
