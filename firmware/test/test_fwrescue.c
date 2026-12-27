/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host tests for boot-rescue: the start count's rules (startcount.h), the rescue screen's words
 * (fwrescue.c) against the writer's own glyphs, and the writer opened with no update: it waits, erases
 * nothing until an image passes BEGIN's checks, then writes as any update. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fwprog.h"
#include "fwrescue.h"
#include "startcount.h"
#include "fwrescue_pins.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- the count ---- */
static uint32_t v;
static sc_next_t nx;
static int start(int crashed) { v = sc_start(v, crashed, &nx); return nx.open; }

static void t_count(void)
{
    v = 0;                                              /* three starts that crash, the fourth opens */
    CHECK(start(0) == 0 && v == 1u);
    CHECK(start(1) == 0 && v == 2u);
    CHECK(start(1) == 0 && v == 3u);
    CHECK(start(1) == 1 && v == (1u << 8 | SC_RETRY));
    /* out of the writer: one normal start, off and on with the RAM kept or by a reset */
    for (int crashed = 0; crashed < 2; crashed++)
        for (uint32_t how = SC_RETRY; how <= SC_AUTO; how++) {
            v = 1u << 8 | how;
            CHECK(start(crashed) == 0 && nx.tx_held == (how == SC_AUTO));
            CHECK(start(1) == 1 && v == (2u << 8 | SC_RETRY) && !nx.tx_held);   /* it crashed too: the writer again */
        }
    v = SC_RETRY; (void)start(0); v = 0;                /* it ran: the count starts over */
    CHECK(start(1) == 0 && v == 1u);
    v = 5u << 8 | SC_LIMIT; CHECK(start(0) == 0 && v == 1u);   /* the user ended it: the openings too */
    /* a start that ends any other way is no crash, however often */
    v = 0;
    for (int i = 0; i < 20; i++) CHECK(start(0) == 0 && v == 1u);
    v = 3u; CHECK(start(0) == 0 && v == 1u);
    /* never two openings with no normal start between them; the openings stop at SC_OPENINGS */
    v = 0;
    for (int i = 0, last = 0; i < 60; i++) { int o = start(1); CHECK(!(o && last) && v >> 8 <= SC_OPENINGS); last = o; }
    CHECK(v >> 8 == SC_OPENINGS && sc_value(SC_MAGIC, v, ~v) == v);
}

/* review-361 M2: nobody there: 5 minutes, then 5 more each time, an hour at most */
static void t_wait(void)
{
    char b[FWR_COLS + 1u];
    CHECK(fwr_left_s(1, 0) == 300u && fwr_left_s(1, 299001u) == 1u && fwr_left_s(1, 299999u) == 1u);
    CHECK(fwr_left_s(1, 300000u) == 0 && fwr_left_s(1, 0xFFFFFFFFu) == 0 && fwr_left_s(0, 0) == 300u);
    for (unsigned n = 1; n <= SC_OPENINGS; n++) CHECK(fwr_left_s((uint8_t)n, 0) == 300u * n);
    CHECK(fwr_left_s(SC_OPENINGS, 0) == 3600u && fwr_left_s(255, 0) == 3600u && fwr_left_s(2, 300000u) == 300u);
    CHECK(!strcmp(fwr_count(300u, b), "NORMAL START IN 5:00") && !strcmp(fwr_count(9u, b), "NORMAL START IN 0:09"));
    CHECK(!strcmp(fwr_count(3600u, b), "NORMAL START IN 60:00") && !strcmp(fwr_count(3599u, b), "NORMAL START IN 59:59"));
}

/* join-6: the writer looked at before its jump: whole, or cut short by a stick's write, or blank */
static void t_there(void)
{
    static uint32_t w[0x10000 / 4 + 1];
    const uint32_t n = 0x4000u;
    for (unsigned i = 0; i < n / 4u; i++) w[i] = 0x4770BF00u;
    w[0] = 0x2001FC00u; w[1] = 0x101u;                  /* fwprog.ld's _estack, a Thumb address in it */
    CHECK(fw_writer_there(w, n));
    CHECK(!fw_writer_there(w, 0) && !fw_writer_there(w, 32u) && !fw_writer_there(w, 0x10004u));
    w[1] = 0x100u; CHECK(!fw_writer_there(w, n));
    w[1] = n + 1u; CHECK(!fw_writer_there(w, n));
    w[1] = 0x101u;
    w[0] = 0x2001FC04u; CHECK(!fw_writer_there(w, n));
    w[0] = 0x20001000u; CHECK(!fw_writer_there(w, n));
    w[0] = 0x2001FC00u; CHECK(fw_writer_there(w, n));
    for (unsigned i = n / 4u - 7u; i < n / 4u; i++) w[i] = 0xFFFFFFFFu;
    CHECK(fw_writer_there(w, n));                       /* its last word may be blank by itself */
    w[n / 4u - 8u] = 0xFFFFFFFFu; CHECK(!fw_writer_there(w, n));
    memset(w, 0xFF, sizeof w); CHECK(!fw_writer_there(w, n));
}

/* the lines held at receive, by the TX table: the PMR-171's PTT lines, bias and drive; none for a board it doesn't know */
static void t_pins(void)
{
    fw_handoff_t h;
    memset(&h, 0xEE, sizeof h);
    CHECK(fwr_rx_pins(txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT), &h) == 4u);
    CHECK(h.rx_pins[0].port == 1u && h.rx_pins[0].pin == 1u && h.rx_pins[1].port == 0 && h.rx_pins[1].pin == 9u);   /* PB1, PA9 */
    CHECK(h.rx_pins[2].port == 0 && h.rx_pins[2].pin == 4u && h.rx_pins[3].port == 0 && h.rx_pins[3].pin == 5u);    /* PA4, PA5 */
    memset(&h, 0xEE, sizeof h);
    for (unsigned m = 0; m < 256u; m++)
        if (m != TXSW_PMR171) CHECK(fwr_rx_pins(txsw_row((uint8_t)m, TXSW_ANY_VARIANT), &h) == 0 && h.rx_pins[0].port == 0xEEu);
    CHECK(FW_HANDOFF_VERSION == 4u && sizeof h.hb == 44u);
    /* rx-lines: the receive chip's PB10 high, PE2 and PE6 low, the select first; none for a board the table doesn't know */
    memset(&h, 0xEE, sizeof h);
    CHECK(fwr_lo_lines(rxl_row(RXL_PMR171, RXL_ANY_VARIANT), &h) == 3u);
    CHECK(h.lo_lines[0].port == 1u && h.lo_lines[0].pin == 10u && h.lo_lines[0].high == 1u);
    CHECK(h.lo_lines[1].port == 4u && h.lo_lines[1].pin == 2u && h.lo_lines[1].high == 0);
    CHECK(h.lo_lines[2].port == 4u && h.lo_lines[2].pin == 6u && h.lo_lines[2].high == 0);
    memset(&h, 0xEE, sizeof h);
    CHECK(fwr_lo_lines(rxl_row(0, RXL_ANY_VARIANT), &h) == 0 && h.lo_lines[0].port == 0xEEu);
}

/* the writer's register code isn't built here: its order, from the text */
static void t_text(void)
{
    static char m[65536], r[65536];
    FILE *f = fopen(WRITER_DIR "/fwprog_main.c", "r"), *g = fopen(WRITER_DIR "/fwprog_rescue.c", "r");
    CHECK(f && g);
    if (!f || !g) return;
    m[fread(m, 1, sizeof m - 1, f)] = 0; fclose(f);
    r[fread(r, 1, sizeof r - 1, g)] = 0; fclose(g);
    /* M4: the read of a word that may hold two bad bits runs with bus faults ignored, and both signs of it are looked at */
    const char *a = strstr(m, "static int fw_flash_hw_read("), *z = a ? strstr(a, "\n}\n") : NULL;
    CHECK(a && z);
    if (!a || !z) return;
    const char *off = strstr(a, "__disable_fault_irq();"), *ign = strstr(a, "SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;"), *cp = strstr(a, "memcpy(dst");
    const char *back = strstr(a, "SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;"), *bad = strstr(a, "bad = (FL_SR(bank) & SR_DBECC) | (SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk);");
    const char *on = strstr(a, "__enable_fault_irq();");
    CHECK(off && ign && cp && back && bad && on && off < ign && ign < cp && cp < back && back < bad && bad < on && on < z);
    /* layout-11: the store is in use only by the word of the firmware that handed over, for every BEGIN (review 2, 4) */
    const char *cfg = strstr(m, "fw_config_default(&cfg, h->model, h->variant);"), *use = strstr(m, "cfg.store_in_use = !rescue && h->store_in_use;");
    CHECK(cfg && use && cfg < use && use < strstr(m, "fwp_init(&P, &ops, &cfg,"));
    /* the pins first, before the clocks; and no TX line named in the writer but through the table's list */
    const char *s = strstr(r, "void fpr_start(const fw_handoff_t *h)\n{\n    rx_pins(h);\n    clocks();\n");
    CHECK(s != NULL && strstr(s, "expander_start") > s);
    /* the TX lines are held low, by a level nothing else sets (review-400 L3), before the receive chip's lines */
    CHECK(strstr(r, "static void rx_pins(const fw_handoff_t *h)\n{\n    for (unsigned i = 0; i < h->n_rx_pins && i < FW_HANDOFF_PINS; i++) "
                    "hold(h->rx_pins[i].port, h->rx_pins[i].pin, 0);\n    for (unsigned i = 0; i < h->n_lo_lines") != NULL);
    CHECK(strstr(r, "\nstatic void hold(uint8_t p, uint8_t n, int high)\n{") && strstr(r, "\n    out((GPIO_TypeDef *)(GPIOA_BASE + 0x400u * p), n, high);\n}\n"));
    /* review-361-2 M1, L5: only an offered image restarts the count; TX off is said once expander 2 reads back so */
    CHECK(strstr(m, "fwr_left_s(openings, fp_now_ms() - P.offered_ms)") && strstr(m, "P.rescue_wait_ms = ") && !strstr(m, "heard_ms"));
    CHECK(strstr(m, "fpr_tx_off()") && strstr(r, "ex.started == 0xFFu") && strstr(r, "expander_read_inputs(&ex, n, &fpr_ex_pins[n])"));
    CHECK(!strstr(r, "GPIOB, 1,") && !strstr(r, "GPIOA, 9,") && !strstr(r, "GPIOA, 4,") && !strstr(r, "GPIOA, 5,") && !strstr(r, "DAC1->"));
}

static void t_unreadable(void)
{
    CHECK(sc_value(SC_MAGIC, 3u, ~3u) == 3u && sc_value(SC_MAGIC, SC_RETRY, ~SC_RETRY) == SC_RETRY);
    CHECK(sc_value(0, 3u, ~3u) == 0 && sc_value(SC_MAGIC, 3u, 3u) == 0 && sc_value(SC_MAGIC, 3u, ~2u) == 0);
    CHECK(sc_value(SC_MAGIC, 6u, ~6u) == 0 && sc_value(SC_MAGIC, 13u << 8 | 3u, ~(13u << 8 | 3u)) == 0 && sc_value(SC_MAGIC, 0xFFFFFFFFu, 0u) == 0);
    CHECK(sc_value(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu) == 0 && sc_value(0, 0, 0) == 0);
    srand(3);
    for (int i = 0; i < 1000000; i++) {
        uint32_t r[3];
        for (int k = 0; k < 3; k++) r[k] = (uint32_t)rand() << 17 ^ (uint32_t)rand();
        if (i & 1) r[0] = SC_MAGIC;
        if (sc_value(r[0], r[1], r[2]) != 0) { CHECK(!"random words read as a count"); break; }
    }
}

/* ---- keepram.h: the words at fixed addresses, against both linker scripts' regions ---- */
static const struct { const char *name; uint32_t at, words; int kept; } kr[] = {
#define KEPT 1
#define FIXED 0
#define ROW(n, at, words, kind) { #n, at, words, kind },
    KEEPRAM(ROW)
};
static unsigned regions_clear(const char *path, int app)
{
    static char ld[65536];
    FILE *f = fopen(path, "r");
    CHECK(f != NULL); if (!f) return 0;
    ld[fread(ld, 1, sizeof ld - 1, f)] = 0; fclose(f);
    char *end = strchr(ld, '}');                        /* MEMORY { ... } comes first */
    unsigned n = 0;
    if (end) *end = 0;
    for (char *p = ld; (p = strstr(p, "ORIGIN = ")) != NULL; n++) {
        const uint32_t at = (uint32_t)strtoul(p + 9, &p, 0);
        CHECK((p = strstr(p, "LENGTH = ")) != NULL); if (!p) return 0;
        uint32_t len = (uint32_t)strtoul(p + 9, &p, 0);
        if (*p == 'k' || *p == 'K') len *= 1024u;
        for (size_t i = 0; i < sizeof kr / sizeof *kr; i++) {
            const uint32_t to = kr[i].at + 4u * kr[i].words;
            const int own = app && !kr[i].kept && at == kr[i].at && len <= 4u * kr[i].words;   /* a FIXED line may have a region */
            const int past = !app && !kr[i].kept;                                               /* the writer may run over it */
            if (at < to && kr[i].at < at + len && !own && !past) { CHECK(!"a linker region reaches a fixed word"); printf("  %s: %s\n", path, kr[i].name); }
        }
    }
    return n;
}
static void t_keepram(void)
{
    CHECK(regions_clear(WRITER_DIR "/../../../linker/arm-gcc-link_h7_pmr171.ld", 1) >= 6u);
    CHECK(regions_clear(WRITER_DIR "/fwprog.ld", 0) == 2u);
    CHECK(SC_ADDR == 0x2001FF40u && SC_FAULT_ADDR == 0x2001FF00u);   /* the radio steps and docs name these */
    for (size_t i = 0; i < sizeof kr / sizeof *kr; i++) {
        CHECK(keepram_apart(kr[i].at) && keepram_apart(kr[i].at + 4u * kr[i].words - 1u) && kr[i].at % 16u == 0u);
        CHECK(i == 0 || kr[i].at >= kr[i - 1].at + 4u * kr[i - 1].words);
        if (strcmp(kr[i].name, "START") == 0) CHECK(kr[i].words == SC_WORDS && kr[i].kept);
    }
}

/* ---- the words: each fits the row and every character has a glyph ---- */
static void t_rows(void)
{
    static char src[16384];
    FILE *f = fopen(LCD_SRC, "r");
    CHECK(f != NULL);
    if (!f) return;
    src[fread(src, 1, sizeof src - 1, f)] = 0;
    fclose(f);
    char *g = strstr(src, "glyph_chars[] = \"");
    CHECK(g != NULL);
    if (!g) return;
    g += strlen("glyph_chars[] = \"");
    *strchr(g, '"') = 0;
    char all[512] = "", buf[FWR_COLS + 1u];
    for (int pc = 0; pc < 2; pc++)
        for (unsigned r = 0; r < FWR_ROWS; r++) {
            const char *s = fwr_row(r, pc ? 0x0802ABCDu : 0, 1, buf);
            CHECK(strlen(s) > 0 && strlen(s) <= FWR_COLS);
            for (const char *p = s; *p; p++) if (!strchr(g, *p)) { printf("no glyph for '%c'\n", *p); fails++; }
            strcat(all, s); strcat(all, "\n");
        }
    CHECK(strstr(all, "3 STARTS IN A ROW CRASHED") && strstr(all, "THE APP") && strstr(all, "PMR171 FW UPDATE"));
    CHECK(strstr(all, "NORMAL START IN 5:00") && strstr(all, "OR HOLD POWER 3 S, THEN ON") && strstr(all, "TX IS OFF\n"));
    CHECK(strstr(all, "TX IS OFF. FAULT 0802ABCD\n") != NULL && SC_LIMIT == 3u);
    CHECK(fwr_row(FWR_ROWS, 0, 1, buf)[0] == 0);
    /* review-361-2 L5: not every expander answered: the screen doesn't say TX is off */
    for (int pc = 0; pc < 2; pc++) CHECK(!strcmp(fwr_row(FWR_ROWS - 1u, pc ? 0x0802ABCDu : 0, 0, buf), "TX OFF NOT CONFIRMED"));
}

static void t_supply(void)
{
    CHECK(fwr_supply_mv(0) == 0 && fwr_supply_mv(4096u) == 0 && fwr_supply_mv(0xFFFFFFFFu) == 0);
    CHECK(fwr_supply_mv(858u) == 10997u && fwr_supply_mv(859u) == 11010u);   /* either side of the 11 V floor */
    CHECK(fwr_supply_mv(4095u) == 52487u);
}

/* ---- the writer with no update handed over ---- */
static uint8_t flash[16 * FW_SECTOR_SIZE], was[16 * FW_SECTOR_SIZE];
static uint32_t now;
static int writes;
static int f_erase(void *c, uint32_t s) { (void)c; writes++; CHECK(s >= 1 && s <= 9); memset(flash + s * FW_SECTOR_SIZE, 0xFF, FW_SECTOR_SIZE); return 0; }
static int f_prog(void *c, uint32_t a, const uint8_t *w) { (void)c; writes++; memcpy(flash + (a - FW_FLASH_BASE), w, FW_WORD); return 0; }
static int f_read(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void)c; memcpy(d, flash + (a - FW_FLASH_BASE), n); return 0; }
static uint32_t f_now(void *c) { (void)c; return now; }
static fwp_t P;
static struct oproto_msg last[256];
static int got[256];
static struct oproto_dec rx;
static void on_reply(void *ctx, uint8_t type, uint8_t seq, const uint8_t *pl, uint16_t len)
{
    (void)ctx; (void)seq;
    CHECK(oproto_msg_decode(type, pl, len, &last[type]) == OPE_OK);
    got[type]++;
}
static void f_send(void *ctx, uint8_t link, const uint8_t *p, size_t n)
{
    (void)ctx; (void)link;
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&rx, p[i], now, on_reply, NULL);
}
static uint8_t frame[OPROTO_FRAME_MAX];
static void tell_on(uint8_t link, const struct oproto_msg *m)
{
    size_t n = oproto_frame_msg(m, 9, frame, sizeof frame);
    CHECK(n > 0);
    fwp_rx(&P, link, frame, n, ++now);
    fw_poll(&P.fw);
}
static void tell(const struct oproto_msg *m) { tell_on(FW_LINK_USB, m); }

#define IMG 70000u
static uint8_t img[IMG + 32];

static struct oproto_msg begin_msg(uint32_t padded)
{
    struct oproto_msg m;
    fw_sha256_t s;
    memset(&m, 0, sizeof m);
    m.type = OP_UPDATE_BEGIN;
    m.u.upd_begin.size = IMG;
    m.u.upd_begin.model = m.u.upd_begin.variant = FW_NOT_STATED;
    m.u.upd_begin.chunk = 992;
    memcpy(m.u.upd_begin.first, img, 32);
    fw_sha256_init(&s); fw_sha256_update(&s, img, padded); fw_sha256_final(&s, m.u.upd_begin.sha256);
    return m;
}

static void t_writer(void)
{
    fw_ops_t ops = { f_erase, f_prog, f_read, f_now, NULL, NULL, NULL };
    fw_config_t cfg;
    struct oproto_msg m, b;
    const uint32_t padded = (IMG + 31u) & ~31u;
    for (uint32_t i = 0; i < IMG; i++) img[i] = (uint8_t)rand();
    memset(img + IMG, 0xFF, 32);
    memcpy(img, "\x00\x00\x08\x24\x01\x02\x02\x08", 8);              /* SP 0x24080000, reset 0x08020201 */
    for (uint32_t i = 0; i < sizeof flash; i++) flash[i] = (uint8_t)(i * 7u);   /* the image that crashes */
    for (uint32_t s = 10; s < 12u; s++)                             /* layout-11: test.13's settings pages, never moved */
        memcpy(flash + s * FW_SECTOR_SIZE, (const uint32_t[8]){ 0x31373150u, 0x726F7473u, 0x76636572u, 1u, 0xCEC8CEAFu, 0x8D908B8Cu, 0x899C9A8Du, 0xFFFFFFFEu }, 32);
    memcpy(was, flash, sizeof flash);
    oproto_dec_init(&rx);
    fw_config_default(&cfg, TXSW_PMR171, 0);
    cfg.floor_mv = 11000;
    fwp_init(&P, &ops, &cfg, 0, f_send, NULL);
    memset(&m, 0, sizeof m); m.type = OP_RESTART; tell(&m);                          /* an update's writer takes no restart */
    CHECK(got[OP_ERROR] == 1 && last[OP_ERROR].u.error.code == OPE_BUSY && got[OP_RESTART] == 0 && !P.restart);
    got[OP_ERROR] = 0;
    P.rescue = 1;
    P.offered_ms = now;
    const uint32_t since = now;
    now += 200000u; tell(&m);                                                          /* the rescue's does, on the cable */
    CHECK(got[OP_RESTART] == 1 && last[OP_RESTART].u.restart.how == OPROTO_RESTART_UNSAVED && P.restart && P.offered_ms == since);
    P.restart = 0;
    fwp_rx(&P, FW_LINK_USB, (const uint8_t *)"noise", 5, now + 9000u);              /* bytes that are no frame */
    CHECK(P.offered_ms == since);
    tell_on(FW_LINK_BT, &m);                                                           /* and on Bluetooth */
    CHECK(got[OP_RESTART] == 2 && P.restart);
    P.restart = 0;

    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
    tell(&m);
    CHECK(got[OP_HELLO_ACK] == 1 && last[OP_HELLO_ACK].u.hello_ack.access == OPA_CONTROL && last[OP_HELLO_ACK].u.hello_ack.caps == (OPROTO_CAP_UPDATE | OPROTO_CAP_UPD11));
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_IDLE && fwr_may_switch_off(P.fw.state));
    CHECK(last[OP_UPDATE_STATE].u.upd_state.next == 0);                              /* no wait set: no count */
    /* review-361-2 M1: a page that is open, its pings, looks and reads don't hold the rescue; an offered image does */
    P.rescue_wait_ms = fwr_left_s(1, 0) * 1000u;
    now = since + 250000u;
    const uint8_t idle[] = { OP_HELLO, OP_PING, OP_UPDATE_GET, OP_FLASH_READ, OP_BYE, OP_HELLO };
    for (unsigned i = 0; i < sizeof idle; i++) {
        struct oproto_msg q;
        memset(&q, 0, sizeof q); q.type = idle[i];
        if (idle[i] == OP_HELLO) q = m;
        if (idle[i] == OP_FLASH_READ) q.u.flash_read.len = 32;
        now += 1000u; tell(&q);
        CHECK(P.offered_ms == since);
    }
    CHECK(last[OP_UPDATE_STATE].u.upd_state.next == 44u && fwr_left_s(1, now - P.offered_ms) == 44u);   /* the page's count is the screen's */
    now = since + 400000u; memset(&b, 0, sizeof b); b.type = OP_UPDATE_GET; tell(&b);
    CHECK(last[OP_UPDATE_STATE].u.upd_state.next == 0);
    b = begin_msg(padded); tell_on(FW_LINK_BT, &b);                                  /* not taken over Bluetooth: not offered */
    CHECK(P.offered_ms == since);
    b.u.upd_begin.first[3] = 0x20; tell(&b);                                         /* offered and refused: the count starts over */
    CHECK(P.offered_ms == now && last[OP_UPDATE_STATE].u.upd_state.state == FW_S_REFUSED && last[OP_UPDATE_STATE].u.upd_state.next == 300u);
    P.rescue_wait_ms = 0; got[OP_ERROR] = 0;
    for (int i = 0; i < 100; i++) { now += 60000u; fw_poll(&P.fw); }                 /* it waits, for hours */
    CHECK(P.fw.state == FW_S_IDLE && !fwp_done(&P));
    b = begin_msg(padded);
    tell(&b);                                                                          /* no supply reading: 0 mV */
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_REFUSED && last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_FLOOR);
    P.battery_mv = 12600;
    tell_on(FW_LINK_BT, &b);                                                           /* never written over Bluetooth: no confirm */
    CHECK(got[OP_ERROR] == 1 && last[OP_ERROR].u.error.code == OPE_BUSY && P.fw.state == FW_S_IDLE);
    got[OP_ERROR] = 0;
    m = b; m.u.upd_begin.model = TXSW_PMR171; m.u.upd_begin.size = 4;                  /* this radio's model isn't refused as another */
    tell(&m);
    CHECK(last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_IMAGE);
    /* layout-11, review 3: a good new-store header says nothing of the copy behind it, and here no firmware has looked */
    static uint8_t was12[32];
    memcpy(was12, flash + 12u * FW_SECTOR_SIZE, 32);
    memset(flash + 12u * FW_SECTOR_SIZE, 0x11, 32); memcpy(flash + 12u * FW_SECTOR_SIZE, "CHS1", 4); flash[12u * FW_SECTOR_SIZE + 14u] = 0x83;
    { const uint32_t c = fw_crc32(0, flash + 12u * FW_SECTOR_SIZE, 28); memcpy(flash + 12u * FW_SECTOR_SIZE + 28u, &c, 4); }
    m = b; m.u.upd_begin.size = 9u * FW_SECTOR_SIZE + 1u; tell(&m);
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_REFUSED && last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_IMAGE && P.fw.state == FW_S_IDLE);
    memcpy(flash + 12u * FW_SECTOR_SIZE, was12, 32);
    m = b; m.u.upd_begin.first[3] = 0x20;                                             /* not an image */
    tell(&m);
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_REFUSED && last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_IMAGE);
    m = b; m.u.upd_begin.first[7] = 0x09; tell(&m);                                /* its reset vector past sector 9 */
    CHECK(last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_IMAGE);
    m = b; m.u.upd_begin.model = 9; tell(&m);
    CHECK(last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_MODEL);
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.len = 992; m.u.upd_chunk.data = img;
    m.u.upd_chunk.crc = fw_crc32(0, img, 992); tell(&m);                             /* a chunk with nothing begun */
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_END; tell(&m);
    CHECK(got[OP_ERROR] == 2 && writes == 0 && memcmp(flash, was, sizeof flash) == 0 && P.fw.state == FW_S_IDLE);

    m = b; m.u.upd_begin.size = 9u * FW_SECTOR_SIZE + 1u; tell(&m);                    /* over sector 10: the settings there never moved */
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_REFUSED && last[OP_UPDATE_STATE].u.upd_state.reason == FW_R_IMAGE && writes == 0);
    tell(&b);                                                                          /* a valid image */
    CHECK(last[OP_UPDATE_STATE].u.upd_state.state == FW_S_ERASING && !fwr_may_switch_off(P.fw.state));
    for (int i = 0; i < 20; i++) fw_poll(&P.fw);
    CHECK(P.fw.state == FW_S_RECEIVING && !fwr_may_switch_off(P.fw.state));
    memset(&m, 0, sizeof m); m.type = OP_RESTART; got[OP_ERROR] = 0; tell(&m);          /* half written: no restart */
    CHECK(got[OP_ERROR] == 1 && !P.restart);
    for (uint32_t off = 0; off < padded; off += 992u) {
        uint32_t n = padded - off < 992u ? padded - off : 992u;
        memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.offset = off; m.u.upd_chunk.len = (uint16_t)n;
        m.u.upd_chunk.data = img + off; m.u.upd_chunk.crc = fw_crc32(0, img + off, n);
        tell(&m);
        CHECK(last[OP_UPDATE_ACK].u.upd_ack.status == FW_A_OK);
    }
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_END; tell(&m);
    CHECK(fwp_done(&P) && memcmp(flash + FW_SECTOR_SIZE, img, padded) == 0);
    CHECK(memcmp(flash, was, FW_SECTOR_SIZE) == 0 &&                                  /* 0 and 10-15 untouched */
          memcmp(flash + 10 * FW_SECTOR_SIZE, was + 10 * FW_SECTOR_SIZE, 6 * FW_SECTOR_SIZE) == 0);
}

int main(void)
{
    t_count();
    t_wait();
    t_pins();
    t_text();
    t_unreadable(); t_keepram();
    t_rows();
    t_supply();
    t_there();
    t_writer();
    printf("fwrescue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
