/* Host tests for chansets: the plans' anchors, the blocks, and clearing them through the
 * channel manager out of a RAM backend. */
#include "chansets.h"
#include "cat_proto.h"
#include "txpolicy.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static chan_record_t store[CHAN_COUNT];
static int refuse_from = -1;
static unsigned stores;
static void b_load(uint16_t i, chan_record_t *r) { *r = store[i]; }
static int b_store(uint16_t i, const chan_record_t *r)
{
    if (refuse_from >= 0 && i >= refuse_from) return -1;
    store[i] = *r; stores++; return 0;
}
static uint8_t xt[CHAN_COUNT][CHAN_EXT_SIZE];                 /* the extensions, chanui.h's layout 1; byte 0 is 0: none */
static bool b_load_ext(uint16_t i, uint8_t x[CHAN_EXT_SIZE]) { memcpy(x, xt[i], CHAN_EXT_SIZE); return xt[i][0] != 0; }
static int b_store_ext(uint16_t i, const uint8_t x[CHAN_EXT_SIZE]) { memcpy(xt[i], x, CHAN_EXT_SIZE); return 0; }
static const struct chan_backend be = { b_load, b_store, NULL, b_load_ext, b_store_ext, NULL };

static int at(uint8_t reg, uint16_t slot, const char *name, uint32_t rx, uint32_t tx, uint8_t mode)
{
    struct chansets_entry e;
    if (!chansets_entry_at(reg, slot, &e)) { printf("no entry %u region %u\n", slot, reg); return 0; }
    int ok = strcmp(e.name, name) == 0 && e.rx_hz == rx && e.tx_hz == tx && e.mode == mode;
    if (!ok) printf("slot %u: %s %u %u %u\n", slot, e.name, (unsigned)e.rx_hz, (unsigned)e.tx_hz, e.mode);
    return ok;
}

static unsigned count(uint8_t reg, unsigned b)
{
    unsigned n = 0;
    struct chansets_entry e;
    for (unsigned s = chansets_blocks[b].first; s < chansets_blocks[b].first + chansets_blocks[b].slots; s++)
        n += (unsigned)chansets_entry_at(reg, (uint16_t)s, &e);
    return n;
}

/* Regional and the channel sets agree: every channel a region's sets transmit on
 * is allowed in its mode, weather and AIS are not, and each service row of the
 * policy starts and ends FM's span from a channel of the set (PMR446 and UHF CB have no set). */
static int txp_mode_of(uint8_t m)
{
    return m == CAT_M_AM ? TXP_MODE_AM : m == CAT_M_USB ? TXP_MODE_USB : TXP_MODE_FM;
}

static void t_regional_agrees(void)
{
    const uint32_t half = txp_mode_span[TXP_MODE_FM].above_hz;
    for (uint8_t r = 1; r < TXP_REGION_COUNT; r++) {
        txp_settings_t s;
        txp_settings_default(&s);
        CHECK(txp_set_region(&s, r) == TXP_OK && txp_set_tx_range(&s, TXP_RANGE_REGIONAL) == TXP_OK);
        const txp_plan_t *sv = &txp_services[r];
        unsigned edge_lo[16] = { 0 }, edge_hi[16] = { 0 };
        for (unsigned b = 0; b < CHANSETS_BLOCKS; b++) {
            if (chansets_blocks[b].first == CHANSETS_HAM_FIRST)
                continue;                                    /* ham: txp_plans, tested there */
            for (unsigned i = chansets_blocks[b].first; i < chansets_blocks[b].first + chansets_blocks[b].slots; i++) {
                struct chansets_entry e;
                if (!chansets_entry_at(r, (uint16_t)i, &e))
                    continue;
                const int rx_only = e.name[0] == 'W' || strstr(e.name, "87B") || strstr(e.name, "88B");
                const txp_result_t got = txp_check(&s, e.tx_hz, (txp_mode_t)txp_mode_of(e.mode));
                CHECK(rx_only ? got == TXP_REFUSED_REGION_BAND : got == TXP_OK);
                if (rx_only)
                    continue;
                CHECK(txp_check(&s, e.tx_hz, TXP_MODE_AM) == TXP_OK && txp_check(&s, e.tx_hz, TXP_MODE_FM) == TXP_OK);
                for (size_t k = 0; k < sv->count && k < 16; k++) {
                    edge_lo[k] += sv->ranges[k].lo_hz + half == e.tx_hz;
                    edge_hi[k] += sv->ranges[k].hi_hz - half == e.tx_hz;
                }
            }
        }
        CHECK(sv->count > 0 && sv->count <= 16);
        for (size_t k = 0; k < sv->count && k < 16; k++)
            if (strcmp(sv->ranges[k].name, "PMR446") != 0 && strcmp(sv->ranges[k].name, "UHF CB") != 0)
                CHECK(edge_lo[k] > 0 && edge_hi[k] > 0);
    }
    CHECK(txp_services[TXP_REGION_NONE].count == 0);
}

/* A slot as a set wrote it, by the old loader's own steps (chansets_load, up to test.15): with an extension, one of all 0 */
static void put_set(uint8_t reg, uint16_t slot, int with_ext)
{
    struct chansets_entry e;
    chan_record_t r;
    static const uint8_t vfo[CHAN_EXT_SIZE] = { 1 };
    if (!chansets_entry_at(reg, slot, &e)) return;
    memset(&r, 0, sizeof r);
    memcpy(r.name, e.name, CHAN_NAME_LEN);
    r.rx_hz = e.rx_hz; r.tx_hz = e.tx_hz;
    r.rx_mode = r.tx_mode = e.mode;
    CHECK((with_ext ? chan_write_record_ext(slot, &r, vfo) : chan_write_record(slot, &r)) == 0);
}
static bool in_blocks(unsigned s)
{
    for (unsigned b = 0; b < CHANSETS_BLOCKS; b++)
        if (s >= chansets_blocks[b].first && s < chansets_blocks[b].first + chansets_blocks[b].slots) return true;
    return false;
}
static chan_record_t was[CHAN_COUNT];
static uint8_t was_x[CHAN_COUNT][CHAN_EXT_SIZE];
static void fresh(void) { memset(store, 0, sizeof store); memset(xt, 0, sizeof xt); refuse_from = -1; chan_init(&be); }
static void keep(void) { memcpy(was, store, sizeof was); memcpy(was_x, xt, sizeof was_x); stores = 0; }
static bool same_slot(unsigned s) { return !memcmp(&was[s], &store[s], sizeof was[s]) && !memcmp(was_x[s], xt[s], CHAN_EXT_SIZE); }
static uint8_t band_of(uint32_t hz) { return hz > 100000000u ? 9 : 3; }
static void t_clear(void)
{
    const uint8_t US = TXP_REGION_US, CA = TXP_REGION_CANADA, R1 = TXP_REGION_ITU1;
    struct chansets_count c;
    char t[CHANSETS_TEXT];
    fresh(); keep();                                          /* an empty store: nothing to ask, nothing written */
    chansets_clear(0, NULL, &c); CHECK(c.cleared == 0 && c.left == 0);
    chansets_text(0, &c, t); CHECK(!strcmp(t, "No old set channels to clear"));
    chansets_clear(1, NULL, &c); CHECK(c.cleared == 0 && c.left == 0 && stores == 0);
    chansets_text(1, &c, t); CHECK(!strcmp(t, "No old set channels to clear"));
    /* each region's sets in a store with every other channel in use, one of them a set's channel copied elsewhere: they
     * are counted, then cleared, and every other row is the same byte for byte, its extension too */
    for (uint8_t reg = 0; reg < TXP_REGION_COUNT; reg++) for (int full = 0; full < 2; full++) {
        fresh();
        unsigned n = 0;
        for (unsigned b = 0; b < CHANSETS_BLOCKS; b++) n += count(reg, b);
        for (unsigned s = 0; full && s < CHAN_COUNT; s++) {
            chan_record_t r;
            memset(&r, 0, sizeof r);
            r.rx_hz = r.tx_hz = 145000000u + s * 12500u; r.rx_mode = r.tx_mode = CAT_M_NFM;
            memcpy(r.name, "MINE", 4);
            if (s == 100) { r.rx_hz = r.tx_hz = 26965000u; r.rx_mode = r.tx_mode = CAT_M_AM; memcpy(r.name, "CB 01", 5); }
            CHECK(chan_write_record((uint16_t)s, &r) == 0);
            xt[s][0] = 1; xt[s][2] = 3;
        }
        for (unsigned s = 0; s < CHAN_COUNT; s++) if (in_blocks(s)) { if (full) put_set(reg, (uint16_t)s, 1); else put_set(reg, (uint16_t)s, 0); }
        if (reg == CA) CHECK(n == 137);
        if (reg == US) CHECK(n == 149);
        keep();
        chansets_clear(0, NULL, &c);
        CHECK(c.left == n && c.cleared == 0 && stores == 0 && !memcmp(was, store, sizeof was));
        chansets_clear(1, NULL, &c);
        CHECK(c.left == 0 && c.cleared == n && stores == n);
        for (unsigned s = 0; s < CHAN_COUNT; s++) {
            struct chansets_entry e;
            if (in_blocks(s) && chansets_entry_at(reg, (uint16_t)s, &e)) CHECK(store[s].rx_hz == 0 && !store[s].name[0]);
            else CHECK(same_slot(s));
        }
        stores = 0; chansets_clear(1, NULL, &c); CHECK(c.cleared == 0 && c.left == 0 && stores == 0);   /* a second time: nothing */
    }
    /* every single change to a set's channel keeps it, and only it */
    static const char *const what[] = { "name", "a letter's case", "RX", "TX", "RX mode", "TX mode", "TX tone", "RX tone", "skip", "TX off", "filter",
                                        "DMR", "a stock field", "power", "power step", "DCS code", "DCS side" };
    for (uint8_t reg = 0; reg < TXP_REGION_COUNT; reg++) for (unsigned w = 0; w < sizeof what / sizeof what[0]; w++) for (int split = 0; split < 2; split++) {
        fresh();
        const uint16_t slot = split ? 874 : 805;              /* marine 85A or 85, simplex or duplex by region; CB 06 */
        for (unsigned s = 800; s < CHAN_COUNT; s++) if (in_blocks(s)) put_set(reg, (uint16_t)s, 0);
        CHECK(chansets_untouched(slot));
        chansets_clear(0, NULL, &c);
        const unsigned n = c.left;
        chan_record_t r = *chan_get(slot);
        uint8_t x[CHAN_EXT_SIZE] = { 1 };
        switch (w) {
        case 0: r.name[5] = 'X'; break;
        case 1: r.name[0] = (char)(r.name[0] + 32); break;
        case 2: r.rx_hz += 2500u; break;
        case 3: r.tx_hz += 2500u; break;
        case 4: r.rx_mode = CAT_M_USB; break;
        case 5: r.tx_mode = CAT_M_USB; break;
        case 6: r.tx_ctcss = 12; break;
        case 7: r.rx_ctcss = 12; break;
        case 8: r.flags |= CHAN_FLAG_SKIP; break;
        case 9: r.flags |= CHAN_FLAG_TX_OFF; break;
        case 10: r.filter_path = 40; break;
        case 11: r._pre[0x26] = 1; break;
        case 12: r._pad3[3] = 7; break;
        case 13: x[2] = 5; break;
        case 14: x[5] = 1; break;
        case 15: x[3] = 9; break;
        default: x[4] = 1; break;
        }
        CHECK((w >= 13 ? chan_write_record_ext(slot, &r, x) : chan_write_record(slot, &r)) == 0);
        keep();
        chansets_clear(1, NULL, &c);
        const bool ok = c.cleared == n - 1u && c.left == 0 && same_slot(slot) && store[slot].rx_hz != 0;
        CHECK(ok);
        if (!ok) printf("  not kept: region %u, slot %u, %s\n", reg, slot, what[w]);
    }
    /* what isn't an edit: the store's number, the band the manager works out, an extension of all as the VFO */
    fresh(); put_set(US, 805, 1); store[805]._pre[0x24] = 6; store[805]._pre[0x25] = 3; store[805].band = band_of(27000000u); chan_init(&be);
    CHECK(chansets_untouched(805));
    /* another region's channel in the slot is an old set's too; a set's channel in another slot of the blocks is not */
    fresh(); put_set(R1, 805, 0); store[806] = store[805]; chan_init(&be);
    CHECK(chansets_untouched(805) && !chansets_untouched(806));
    /* the store refuses: counted, said, and the rest are still there for another try */
    fresh(); for (unsigned s = 800; s < CHAN_COUNT; s++) if (in_blocks(s)) put_set(US, (uint16_t)s, 0);
    refuse_from = 990; keep();
    chansets_clear(1, NULL, &c);
    CHECK(c.left == 10 && c.cleared == 139);
    for (unsigned s = 990; s < CHAN_COUNT; s++) CHECK(same_slot(s));
    chansets_text(1, &c, t); CHECK(!strcmp(t, "Cleared 139 of 149: try again"));
    refuse_from = -1; chansets_clear(1, NULL, &c); CHECK(c.left == 0 && c.cleared == 10);
    /* world-lows: the priority channel or a Scan end among the cleared ones is told, 1 to 1000 as Settings has them */
    static const struct { struct chansets_scan s; uint8_t want; } sc[] = {
        { { 0, 0, 0 }, 0 }, { { 806, 0, 0 }, CHANSETS_PRIO }, { { 805, 0, 0 }, 0 }, { { 7, 1, 1000 }, 0 }, { { 0, 801, 1000 }, CHANSETS_END },
        { { 0, 1, 840 }, CHANSETS_END }, { { 1000, 805, 820 }, CHANSETS_PRIO | CHANSETS_END }, { { 999, 805, 805 }, CHANSETS_PRIO } };
    for (unsigned i = 0; i < sizeof sc / sizeof sc[0]; i++) {
        fresh(); for (unsigned k = 800; k < CHAN_COUNT; k++) if (in_blocks(k)) put_set(US, (uint16_t)k, 0);
        chan_record_t mine = *chan_get(804);                /* 805 was changed: the user's */
        mine.name[0] = 'M';
        CHECK(chan_write_record(804, &mine) == 0);
        chansets_clear(0, &sc[i].s, &c); CHECK(c.scan == 0 && c.left == 148);
        refuse_from = 804; chansets_clear(1, &sc[i].s, &c); CHECK(c.scan == (sc[i].s.from == 801 ? CHANSETS_END : 0));   /* the store refused the rest */
        refuse_from = -1;
        fresh(); for (unsigned k = 800; k < CHAN_COUNT; k++) if (in_blocks(k)) put_set(US, (uint16_t)k, 0);
        CHECK(chan_write_record(804, &mine) == 0);
        chansets_clear(1, &sc[i].s, &c); CHECK(c.scan == sc[i].want && c.cleared == 148);
        chansets_clear(1, &sc[i].s, &c); CHECK(c.scan == 0 && c.cleared == 0);
    }
    /* the texts, 32 characters at most with every slot counted */
    static const struct { int run; struct chansets_count c; const char *t; } say[] = {
        { 0, { 0, 137, 0 }, "Clears 137 channels, yours stay" }, { 0, { 0, 1, 0 }, "Clears 1 channel, yours stay" }, { 1, { 137, 0, 0 }, "Cleared 137 channels" },
        { 1, { 1, 0, 0 }, "Cleared 1 channel" }, { 1, { 0, 180, 0 }, "Cleared 0 of 180: try again" }, { 1, { 0, 0, 0 }, "No old set channels to clear" },
        { 1, { 200, 0, CHANSETS_PRIO }, "Cleared 200, priority one too" }, { 1, { 200, 0, CHANSETS_END }, "Cleared 200, a Scan end too" },
        { 1, { 200, 0, CHANSETS_PRIO | CHANSETS_END }, "Cleared 200, Scan channels too" }, { 1, { 5, 1, CHANSETS_PRIO }, "Cleared 5 of 6: try again" } };
    for (unsigned i = 0; i < sizeof say / sizeof say[0]; i++) { chansets_text(say[i].run, &say[i].c, t); CHECK(!strcmp(t, say[i].t) && strlen(t) <= 32); }
}

/* world-lows: the radio's own call: Settings' priority channel, and the two channels only when a scan runs between them */
enum { TRX_MODE_RX, TRX_MODE_TX, PMR171_CHANUI_ALL };
static struct { int txrx_mode; } ts;
static uint8_t pmr171_scan_range;
static uint16_t pmr171_scan_from, pmr171_scan_to, pmr171_scan_prio;
static unsigned touched;
static void Pmr171ChanUi_ChanTouched(int what) { touched += what == PMR171_CHANUI_ALL; }
#include CSG_C
static void t_glue(void)
{
    static const struct { uint8_t range; uint16_t prio, from, to; const char *t; } g[] = {
        { 0, 0, 805, 820, "Cleared 149 channels" }, { 1, 0, 805, 1000, "Cleared 149, a Scan end too" }, { 1, 0, 1, 820, "Cleared 149, a Scan end too" },
        { 2, 0, 805, 820, "Cleared 149 channels" }, { 1, 0, 1, 1000, "Cleared 149 channels" }, { 0, 806, 805, 820, "Cleared 149, priority one too" },
        { 1, 806, 805, 820, "Cleared 149, Scan channels too" } };
    for (unsigned i = 0; i < sizeof g / sizeof g[0]; i++) {
        char t[CHANSETS_TEXT];
        fresh(); for (unsigned k = 800; k < CHAN_COUNT; k++) if (in_blocks(k)) put_set(TXP_REGION_US, (uint16_t)k, 0);
        pmr171_scan_range = g[i].range; pmr171_scan_prio = g[i].prio; pmr171_scan_from = g[i].from; pmr171_scan_to = g[i].to;
        touched = 0;
        CHECK(Pmr171Chan_OldSets(0, t) == 149 && !strcmp(t, "Clears 149 channels, yours stay") && !touched);
        ts.txrx_mode = TRX_MODE_TX;                         /* never while it transmits */
        CHECK(Pmr171Chan_OldSets(1, t) == 149 && !touched && store[805].rx_hz);
        ts.txrx_mode = TRX_MODE_RX;
        CHECK(Pmr171Chan_OldSets(1, t) == 0 && !strcmp(t, g[i].t) && touched == 1 && !store[805].rx_hz);
    }
}

int main(void)
{
    const uint8_t US = TXP_REGION_US, CA = TXP_REGION_CANADA, R1 = TXP_REGION_ITU1, R2 = TXP_REGION_ITU2,
                  R3 = TXP_REGION_ITU3, NO = TXP_REGION_NONE;
    /* CB */
    CHECK(at(US, 800, "CB 01", 26965000, 26965000, CAT_M_AM));
    CHECK(at(US, 818, "CB 19", 27185000, 27185000, CAT_M_AM));
    CHECK(at(US, 822, "CB 23", 27255000, 27255000, CAT_M_AM));
    CHECK(at(US, 823, "CB 24", 27235000, 27235000, CAT_M_AM));
    CHECK(at(US, 839, "CB 40", 27405000, 27405000, CAT_M_AM));
    CHECK(at(R1, 818, "CB 19", 27185000, 27185000, CAT_M_NFM));
    CHECK(at(R3, 800, "CB 01", 26965000, 26965000, CAT_M_AM) && at(NO, 800, "CB 01", 26965000, 26965000, CAT_M_AM));
    /* marine */
    CHECK(at(R1, 865, "MARINE 16", 156800000, 156800000, CAT_M_WFM));
    CHECK(at(US, 855, "MARINE 06", 156300000, 156300000, CAT_M_WFM));
    CHECK(at(R2, 875, "MARINE 26", 161900000, 157300000, CAT_M_WFM));
    CHECK(at(US, 875, "MARINE 26", 161900000, 157300000, CAT_M_WFM));
    CHECK(at(US, 871, "MARINE 22A", 157100000, 157100000, CAT_M_WFM));
    CHECK(at(CA, 871, "MARINE 22A", 157100000, 157100000, CAT_M_WFM));
    CHECK(at(R1, 871, "MARINE 22", 161700000, 157100000, CAT_M_WFM));
    CHECK(at(R1, 878, "MARINE 60", 160625000, 156025000, CAT_M_WFM));
    CHECK(at(R1, 888, "MARINE 70", 156525000, 156525000, CAT_M_WFM));
    CHECK(at(R1, 906, "MARINE 88", 157425000, 157425000, CAT_M_WFM));
    CHECK(at(US, 906, "MARINE 88A", 157425000, 157425000, CAT_M_WFM));
    CHECK(at(R1, 907, "MARINE 87B", 161975000, 161975000, CAT_M_WFM));
    CHECK(at(US, 909, "WX1", 162550000, 162550000, CAT_M_WFM));
    CHECK(at(CA, 915, "WX7", 162525000, 162525000, CAT_M_WFM));
    struct chansets_entry e;
    CHECK(!chansets_entry_at(R1, 909, &e) && !chansets_entry_at(R2, 909, &e) && chansets_entry_at(NO, 909, &e));
    /* 2 m and 70 cm */
    CHECK(at(US, 940, "146.520 CALL", 146520000, 146520000, CAT_M_WFM));
    CHECK(at(CA, 943, "446.000 CALL", 446000000, 446000000, CAT_M_WFM));
    CHECK(at(R2, 945, "144.200 SSB", 144200000, 144200000, CAT_M_USB));
    CHECK(at(US, 947, "144.390 APRS", 144390000, 144390000, CAT_M_WFM));
    CHECK(at(R1, 948, "145.500 CALL", 145500000, 145500000, CAT_M_WFM));
    CHECK(at(R1, 955, "144.800 APRS", 144800000, 144800000, CAT_M_WFM));
    CHECK(at(R1, 956, "145.800 ISS", 145800000, 145800000, CAT_M_WFM));
    CHECK(!chansets_entry_at(R1, 940, &e) && !chansets_entry_at(US, 948, &e));
    CHECK(chansets_entry_at(NO, 940, &e) && chansets_entry_at(NO, 948, &e));
    /* MURS, FRS, GMRS */
    CHECK(at(US, 960, "MURS 1", 151820000, 151820000, CAT_M_NFM));
    CHECK(at(R2, 964, "MURS 5", 154600000, 154600000, CAT_M_WFM));
    CHECK(!chansets_entry_at(CA, 960, &e) && !chansets_entry_at(R1, 960, &e));
    CHECK(at(CA, 970, "FRS 01", 462562500, 462562500, CAT_M_NFM));
    CHECK(at(US, 977, "FRS 08", 467562500, 467562500, CAT_M_NFM));
    CHECK(at(US, 991, "FRS 22", 462725000, 462725000, CAT_M_NFM));
    CHECK(at(US, 992, "GMRS 15R", 462550000, 467550000, CAT_M_WFM));
    CHECK(at(NO, 999, "GMRS 22R", 462725000, 467725000, CAT_M_WFM));
    /* region-plans: no GMRS repeater inputs in the Canadian set, no marine channel 60 in the US one */
    CHECK(at(CA, 991, "FRS 22", 462725000, 462725000, CAT_M_NFM) && at(CA, 983, "FRS 14", 467712500, 467712500, CAT_M_NFM));
    for (uint16_t k = 992; k <= 999; k++)
        CHECK(!chansets_entry_at(CA, k, &e) && chansets_entry_at(US, k, &e) && chansets_entry_at(R2, k, &e));
    CHECK(!chansets_entry_at(US, 878, &e) && at(US, 850, "MARINE 01A", 156050000, 156050000, CAT_M_WFM));
    CHECK(at(CA, 878, "MARINE 60", 160625000, 156025000, CAT_M_WFM) && at(R2, 878, "MARINE 60", 160625000, 156025000, CAT_M_WFM));
    CHECK(!chansets_entry_at(R1, 970, &e) && !chansets_entry_at(R3, 970, &e));
    /* Canada's marine channels that aren't the US ones; ITU 27 and 28 on one frequency, not in North America */
    CHECK(at(CA, 850, "MARINE 01", 160650000, 156050000, CAT_M_WFM) && at(CA, 852, "MARINE 03", 160750000, 156150000, CAT_M_WFM));
    CHECK(at(CA, 853, "MARINE 04A", 156200000, 156200000, CAT_M_WFM) && at(CA, 872, "MARINE 23", 161750000, 157150000, CAT_M_WFM));
    CHECK(at(CA, 880, "MARINE 62A", 156125000, 156125000, CAT_M_WFM) && at(US, 880, "MARINE 62", 160725000, 156125000, CAT_M_WFM));
    CHECK(at(US, 852, "MARINE 03A", 156150000, 156150000, CAT_M_WFM) && at(US, 872, "MARINE 23A", 157150000, 157150000, CAT_M_WFM));
    CHECK(at(R1, 876, "MARINE 1027", 157350000, 157350000, CAT_M_WFM) && at(R2, 877, "MARINE 1028", 157400000, 157400000, CAT_M_WFM));
    CHECK(at(CA, 876, "MARINE 27", 161950000, 157350000, CAT_M_WFM) && at(US, 877, "MARINE 28", 162000000, 157400000, CAT_M_WFM));
    /* counts per region: CB, marine, ham, MURS, FRS */
    static const unsigned want[TXP_REGION_COUNT][5] = {
        [TXP_REGION_NONE] = { 40, 66, 17, 5, 30 }, [TXP_REGION_ITU1] = { 40, 59, 9, 0, 0 },
        [TXP_REGION_ITU2] = { 40, 59, 9, 5, 30 }, [TXP_REGION_ITU3] = { 40, 59, 17, 0, 0 },
        [TXP_REGION_CANADA] = { 40, 66, 9, 0, 22 }, [TXP_REGION_US] = { 40, 65, 9, 5, 30 } };
    for (uint8_t r = 0; r < TXP_REGION_COUNT; r++)
        for (unsigned b = 0; b < CHANSETS_BLOCKS; b++)
            if (count(r, b) != want[r][b]) { printf("region %u block %u: %u\n", r, b, count(r, b)); CHECK(0); }
    /* the blocks: inside the 1000, apart; every entry's name fits, frequency in range */
    for (unsigned b = 0; b < CHANSETS_BLOCKS; b++) {
        CHECK(chansets_blocks[b].first + chansets_blocks[b].slots <= CHAN_COUNT);
        for (unsigned c = b + 1; c < CHANSETS_BLOCKS; c++)
            CHECK(chansets_blocks[b].first + chansets_blocks[b].slots <= chansets_blocks[c].first
                  || chansets_blocks[c].first + chansets_blocks[c].slots <= chansets_blocks[b].first);
    }
    for (uint8_t r = 0; r <= TXP_REGION_COUNT; r++)          /* COUNT: an unknown one, as none */
        for (unsigned s = 0; s < CHAN_COUNT; s++) {
            int in = 0;
            for (unsigned b = 0; b < CHANSETS_BLOCKS; b++)
                in |= s >= chansets_blocks[b].first && s < chansets_blocks[b].first + chansets_blocks[b].slots;
            memset(&e, 0x55, sizeof e);
            if (!chansets_entry_at(r, (uint16_t)s, &e)) continue;
            int ok = in && memchr(e.name, 0, sizeof e.name) && strlen(e.name) >= 2 && strlen(e.name) <= CHAN_NAME_LEN
                  && e.rx_hz >= 100000u && e.rx_hz <= 2000000000u && e.tx_hz >= 100000u && e.tx_hz <= 2000000000u
                  && e.mode <= CAT_M_DMR;
            for (const char *p = e.name; *p; p++) ok &= *p >= ' ' && *p <= '~';
            if (!ok) { printf("slot %u region %u bad\n", s, r); CHECK(0); }
        }
    CHECK(count(TXP_REGION_COUNT, 2) == count(NO, 2));
    /* loading: first start keeps a slot in use; the menu replaces and clears */
    t_clear();
    t_glue();
    t_regional_agrees();
    printf("chansets: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
