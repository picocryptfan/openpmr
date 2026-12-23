/* SCREEN_GET (firmware/devpeek/scrread; docs/protocol.md, 0xD5 and 0xD6), built with PMR171_DEV_PEEK as a development
 * image is: the read over a stand-in SPI2 and ST7789V, clock by clock on the panel's side, and the next draw after it;
 * the windows refused; the rows a key page left; the messages. */
#include <stdbool.h>
#include "scrread.h"
#include "oproto.h"
#include <stdio.h>
#include <string.h>

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 30) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

/* ---- the panel: 18-bit pixels, a window, its address counter; it drives the data line in a read while selected ---- */
static struct {
    uint32_t gram[240][320];                       /* 0xRRGGBB, the low two bits of each 0 */
    unsigned x0, x1, y0, y1, x, y, clk;
    uint8_t cmd;
    bool sel, dc, driving;
} P;
/* ---- SPI2: the registers the read uses, a 16-byte receive FIFO, one 32-bit frame each few register reads ---- */
static struct {
    uint32_t cr1, cr2, cfg1, cfg2, ier, sr, fifo[4], clocks;
    unsigned n, done, polls, pace, isr_at, isr_len, stick_at, ovr_at;
    bool run, susp_dead;
} S;
static uint32_t now, ms_step, tick;
static const char *wrong;                          /* the first thing done that the bus or the panel forbids */
#define BAD(w) do { if (!wrong) wrong = (w); } while (0)

#define SPE 1u
#define CSTART (1u << 9)
#define CSUSP (1u << 10)
#define HAL_CR1 (1u << 12)                         /* as the HAL leaves SPI2: SSI, off */
#define HAL_IER (1u << 9)                          /* one allowed, so that it is seen to come back */
#define HAL_CFG1 (7u | 2u << 28)                   /* 8-bit, divided by 8 */
#define HAL_CFG2 (1u << 31 | 1u << 26 | 1u << 25 | 1u << 24 | 1u << 22)   /* AFCNTR, SSM, mode 3, master, full duplex */

static unsigned pbit(void)                         /* the panel's next bit: 8 dummy clocks, then R, G, B a byte each */
{
    unsigned b = 1;
    P.driving = true;
    if (P.clk >= 8u) {
        const unsigned k = (P.clk - 8u) % 24u;
        b = P.gram[P.y][P.x] >> (23u - k) & 1u;
        if (k == 23u) {
            if (P.x++ == P.x1) { P.x = P.x0; if (P.y++ == P.y1) P.y = P.y0; }
        }
    }
    P.clk++;
    return b;
}
static void frame(void)
{
    if (!P.sel || !P.dc || P.cmd != 0x2E) BAD("clocked with the panel not reading");
    if ((S.cfg1 & 31u) != 31u) BAD("not 32-bit frames");
    if (S.ier) BAD("an interrupt allowed during the read");
    uint32_t v = 0;
    for (int i = 0; i < 32; i++) v = v << 1 | pbit();
    S.clocks += 32u;
    S.fifo[S.n++] = v;
    if (S.ovr_at && S.done + 1u == S.ovr_at) S.sr |= 1u << 6;
    if (++S.done == S.cr2) { S.run = false; S.sr |= 1u << 3 | 1u << 12; S.cr1 &= ~CSTART; }
}
static uint32_t rd(unsigned r)
{
    if (ms_step && ++tick % ms_step == 0) now++;
    switch (r) {
    case 0x00: return S.cr1;
    case 0x04: return S.cr2;
    case 0x08: return S.cfg1;
    case 0x0C: return S.cfg2;
    case 0x10: return S.ier;
    case 0x14: {
        unsigned k = ++S.polls % S.pace == 0 ? 1u : 0u;
        if (S.isr_len && S.polls % S.isr_at == 0) k = S.isr_len;      /* an interrupt held the CPU for so many frames */
        while (k-- && S.run && !(S.stick_at && S.done >= S.stick_at)) {
            if (S.n == 4u) { S.run = false; S.sr |= 1u << 11; break; }     /* MASRX: suspended, no overrun */
            frame();
        }
        return S.sr | (S.n ? 1u | 1u << 15 : 0u);
    }
    case 0x30: {
        if (!S.n) { BAD("RXDR read empty"); return 0; }
        const uint32_t v = S.fifo[0];
        memmove(S.fifo, S.fifo + 1, sizeof S.fifo - sizeof *S.fifo);
        S.n--;
        return v;
    }
    default: BAD("a register the read has no use for"); return 0;
    }
}
static void wr(unsigned r, uint32_t v)
{
    const bool on = S.cr1 & SPE;
    switch (r) {
    case 0x00:
        if (v & SPE) {
            if (!on) { if (P.driving && (S.cfg2 >> 17 & 3u) != 3u) BAD("two ends drive the data line"); S.done = 0; }
            if (!(v & 1u << 8)) BAD("MASRX off: a held CPU would overrun the FIFO");
            if (v & 1u << 11) BAD("HDDIR: our end drives the data line");
            if ((v & CSTART) && !(S.sr & 1u << 11) && !(v & CSUSP) && S.done < S.cr2) S.run = true;
            if (v & CSUSP) { S.run = false; if (!S.susp_dead) S.sr |= 1u << 11; }
        } else if (on) {
            if (S.run) BAD("switched off with its clock running");
            if (S.n) BAD("switched off with frames in the FIFO");
            S.n = 0;
        }
        S.cr1 = v & ~CSUSP;
        break;
    case 0x04: if (on) BAD("TSIZE while on"); S.cr2 = v; break;
    case 0x08: if (on) BAD("CFG1 while on"); S.cfg1 = v; break;
    case 0x0C:
        if (on) BAD("CFG2 while on");
        if (P.sel && ((v ^ S.cfg2) & (3u << 24))) BAD("SCK's idle level moved with the panel selected: a clock it counts");
        if (P.driving && (v >> 17 & 3u) != 3u) BAD("two ends drive the data line");
        if (!(v & 1u << 31)) BAD("AFCNTR off: SCK floats while SPI2 is off");
        S.cfg2 = v;
        break;
    case 0x10: S.ier = v; break;
    case 0x18: S.sr &= ~(v & 0xFF8u); break;
    default: BAD("a register the read never writes"); break;
    }
}
static bool cmd_fails;
static void window(unsigned x0, unsigned x1, unsigned y0, unsigned y1) { P.x0 = P.x = x0; P.x1 = x1; P.y0 = P.y = y0; P.y1 = y1; P.clk = 0; }
static int begin(unsigned x0, unsigned x1, unsigned y0, unsigned y1)
{
    if (S.cr1 & SPE) BAD("begun with SPI2 on");
    window(x0, x1, y0, y1);
    P.sel = true; P.cmd = 0x2E; P.dc = true;
    if (cmd_fails) return false;
    P.driving = false;                             /* from the first clock on, in half duplex */
    return true;
}
static void release(void) { P.sel = P.driving = false; }
static uint32_t ms(void) { if (!ms_step) return now; if (++tick % ms_step == 0) now++; return now; }
static const dpk_scr_ops_t ops = { rd, wr, begin, release, ms };

static uint32_t as18(uint16_t p)                   /* a pixel as the panel keeps it: 5 and 6 bits to 6 a colour */
{
    const uint32_t r = p >> 11, g = p >> 5 & 63u, b = p & 31u;
    return (r << 1 | r >> 4) << 18 | g << 10 | (b << 1 | b >> 4) << 2;
}
static uint16_t pic(unsigned x, unsigned y) { return (uint16_t)((x * 2654435761u ^ y * 40503u ^ x * y) >> 7); }

/* A draw as the firmware's: only from the state the HAL needs, its own window first */
static void draw(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t salt)
{
    CHECK(S.cr1 == HAL_CR1 && S.cfg1 == HAL_CFG1 && S.cfg2 == HAL_CFG2 && S.ier == HAL_IER && S.cr2 == 0 && !(S.sr & 0xFF8u) && !S.n,
          "SPI2 before a draw: CR1 %x CR2 %x CFG1 %x CFG2 %x IER %x SR %x, %u in the FIFO", S.cr1, S.cr2, S.cfg1, S.cfg2, S.ier, S.sr, S.n);
    CHECK(!P.sel, "the panel is not selected before a draw");
    window(x, x + w - 1, y, y + h - 1);
    P.cmd = 0x2C;
    for (unsigned i = 0; i < w * h; i++) {
        P.gram[P.y][P.x] = as18((uint16_t)(pic(P.x, P.y) ^ salt));
        if (P.x++ == P.x1) { P.x = P.x0; if (P.y++ == P.y1) P.y = P.y0; }
    }
}
static void fresh(void)
{
    memset(&S, 0, sizeof S);
    S.cr1 = HAL_CR1; S.cfg1 = HAL_CFG1; S.cfg2 = HAL_CFG2; S.ier = HAL_IER; S.pace = 3;
    now = 0xFFFFFFFEu; ms_step = 0; tick = 0; wrong = NULL; cmd_fails = false;   /* the tick wraps during the read */
    release();
}

static uint8_t out[1024 + 16];
static void same(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t salt, const char *what)
{
    memset(out, 0xA5, sizeof out);
    const uint8_t why = dpk_scr_read(&ops, x, y, w, h, out);
    CHECK(why == DPK_SCR_OK && !wrong, "%s %u,%u %ux%u: %u, %s", what, x, y, w, h, why, wrong ? wrong : "");
    unsigned bad = 0;
    for (unsigned i = 0; i < w * h; i++) bad += (out[2 * i] | out[2 * i + 1] << 8) != (uint16_t)(pic(x + i % w, y + i / w) ^ salt);
    CHECK(!bad, "%s %u,%u %ux%u: %u pixels differ", what, x, y, w, h, bad);
    CHECK(out[2 * w * h] == 0xA5 && out[2 * w * h + 1] == 0xA5, "%s: nothing past the pixels", what);
}

static void test_read(void)
{
    static const struct { unsigned x, y, w, h; } w[] = { { 0, 0, 160, 3 }, { 160, 0, 160, 3 }, { 160, 238, 160, 2 }, { 0, 0, 1, 1 },
        { 319, 239, 1, 1 }, { 7, 100, 3, 8 }, { 0, 9, 320, 1 }, { 13, 17, 63, 8 }, { 1, 2, 169, 3 }, { 5, 5, 2, 1 } };
    fresh();
    draw(0, 0, 320, 240, 0);
    for (unsigned i = 0; i < sizeof w / sizeof *w; i++) {
        same(w[i].x, w[i].y, w[i].w, w[i].h, 0, "read");
        draw(w[i].x, w[i].y, w[i].w, w[i].h, 0);          /* its pixels must land where a next read finds them */
        same(w[i].x, w[i].y, w[i].w, w[i].h, 0, "again");
    }
    for (unsigned isr = 1; isr < 40; isr += 3) {          /* interrupts that hold the CPU: the clock waits, none is lost */
        fresh(); S.pace = 1 + isr % 4; S.isr_at = 2 + isr % 5; S.isr_len = isr;
        same(3, 40, 101, 5, 0, "held by interrupts");
        draw(0, 40, 320, 8, 0);
    }
    fresh();
    draw(30, 30, 40, 8, 0x5A5A);
    same(32, 31, 20, 4, 0x5A5A, "a new draw");
    draw(0, 0, 320, 240, 0);
    /* every way a run fails leaves the bus as found */
    for (unsigned at = 1; at < 20; at += 6)
        for (int dead = 0; dead < 2; dead++) {
            fresh(); S.stick_at = at; S.susp_dead = dead; ms_step = 50;
            const uint32_t t0 = now;
            CHECK(dpk_scr_read(&ops, 0, 0, 160, 3, out) == DPK_SCR_STUCK && !wrong, "stuck at frame %u: %s", at, wrong ? wrong : "");
            CHECK(now - t0 <= DPK_SCR_CAP_MS + DPK_SCR_STOP_MS + 1u && now - t0 < 10u, "given up after %u ms", now - t0);
            S.stick_at = 0; ms_step = 0;
            draw(0, 0, 8, 8, 0);
            same(0, 0, 160, 3, 0, "after a stuck run");
        }
    fresh(); S.ovr_at = 5;
    CHECK(dpk_scr_read(&ops, 0, 0, 160, 3, out) == DPK_SCR_STUCK && !wrong, "an overrun: %s", wrong ? wrong : "");
    S.ovr_at = 0;
    draw(0, 0, 8, 8, 0);
    same(0, 0, 160, 3, 0, "after an overrun");
    fresh(); S.cr1 |= SPE;                                /* SPI2 found on: somebody else's, so only the select is touched */
    CHECK(dpk_scr_read(&ops, 0, 0, 8, 8, out) == DPK_SCR_BUS && !P.sel && !S.clocks && S.cr1 == (HAL_CR1 | SPE) && S.cr2 == 0
          && S.cfg1 == HAL_CFG1 && S.cfg2 == HAL_CFG2 && S.ier == HAL_IER, "SPI2 on: CR1 %x, %u clocks", S.cr1, S.clocks);
    fresh(); cmd_fails = true;
    CHECK(dpk_scr_read(&ops, 0, 0, 8, 8, out) == DPK_SCR_BUS && !wrong && !S.clocks, "the command failed: no clock");
    draw(0, 0, 8, 8, 0);
    fresh();
    CHECK(dpk_scr_read(&ops, 0, 0, 8, 8, out) == DPK_SCR_OK, "and works again");
}

static void test_time(void)
{
    CHECK(1000000000u / DPK_SCR_HZ >= 150u, "a clock of %u ns: 150 at least (TSCYCR)", 1000000000u / DPK_SCR_HZ);
    CHECK(1000000000u / (DPK_SCR_HZ * 2u) < 150u, "and the next divider is too fast");
    fresh();
    CHECK(dpk_scr_read(&ops, 0, 0, 169, 3, out) == DPK_SCR_OK, "the most one answer holds: 507 pixels");
    const uint32_t us = S.clocks / (DPK_SCR_HZ / 1000000u);
    CHECK(us > 2900u && us < 3200u, "%u clocks, %u us", S.clocks, us);
    printf("scrread: 507 pixels hold the main loop %u us at %u MHz\n", us, DPK_SCR_HZ / 1000000u);
}

static void test_check(void)
{
    static const struct { unsigned x, y, w, h, max; uint8_t why; } c[] = {
        { 0, 0, 160, 3, 1024, DPK_SCR_OK }, { 0, 0, 169, 3, 1024, DPK_SCR_OK }, { 319, 239, 1, 1, 1024, DPK_SCR_OK },
        { 0, 232, 63, 8, 1024, DPK_SCR_OK }, { 0, 0, 0, 3, 1024, DPK_SCR_EMPTY }, { 0, 0, 3, 0, 1024, DPK_SCR_EMPTY },
        { 0, 0, 321, 1, 1024, DPK_SCR_OUTSIDE }, { 320, 0, 1, 1, 1024, DPK_SCR_OUTSIDE }, { 1, 0, 320, 1, 1024, DPK_SCR_OUTSIDE },
        { 0, 240, 1, 1, 1024, DPK_SCR_OUTSIDE }, { 0, 239, 1, 2, 1024, DPK_SCR_OUTSIDE }, { 65535, 0, 2, 1, 1024, DPK_SCR_OUTSIDE },
        { 0, 65535, 1, 65535, 1024, DPK_SCR_OUTSIDE }, { 1, 1, 65535, 65535, 1024, DPK_SCR_OUTSIDE },
        { 0, 0, 1, 9, 1024, DPK_SCR_TOO_BIG }, { 0, 0, 320, 8, 1024, DPK_SCR_TOO_BIG }, { 0, 0, 127, 4, 1024, DPK_SCR_TOO_BIG },
        { 0, 0, 27, 1, 64, DPK_SCR_OK }, { 0, 0, 28, 1, 64, DPK_SCR_TOO_BIG }, { 0, 0, 1, 1, 0, DPK_SCR_TOO_BIG } };
    for (unsigned i = 0; i < sizeof c / sizeof *c; i++)
        CHECK(dpk_scr_check(c[i].x, c[i].y, c[i].w, c[i].h, c[i].max) == c[i].why, "window %u: %u", i,
              dpk_scr_check(c[i].x, c[i].y, c[i].w, c[i].h, c[i].max));
}

static void test_rows(void)
{
    static dpk_scr_rows_t r;
    dpk_scr_drawn(&r, 0, 320, 0, 240, false);
    CHECK(!dpk_scr_secret(&r, 0, 240) && dpk_scr_draws(&r, 0, 8) == 1 && dpk_scr_draws(&r, 7, 2) == 2, "a clear: once a strip");
    const uint16_t a = dpk_scr_draws(&r, 16, 8);
    dpk_scr_drawn(&r, 100, 4, 24, 8, false);
    CHECK(dpk_scr_draws(&r, 16, 8) == a && dpk_scr_draws(&r, 24, 8) == a + 1, "a draw counts on its own strip alone");
    dpk_scr_drawn(&r, 100, 4, 23, 2, false);
    CHECK(dpk_scr_draws(&r, 16, 8) == a + 1 && dpk_scr_draws(&r, 24, 8) == a + 2, "and on both it crosses");
    dpk_scr_drawn(&r, 0, 320, 40, 40, true);
    CHECK(dpk_scr_secret(&r, 40, 1) && dpk_scr_secret(&r, 79, 8) && dpk_scr_secret(&r, 33, 8) && !dpk_scr_secret(&r, 32, 8)
          && !dpk_scr_secret(&r, 80, 8), "a key page's band");
    dpk_scr_drawn(&r, 0, 160, 40, 40, false); dpk_scr_drawn(&r, 160, 160, 40, 40, false); dpk_scr_drawn(&r, 1, 319, 40, 40, false);
    CHECK(dpk_scr_secret(&r, 40, 1) && dpk_scr_secret(&r, 79, 1), "a draw over part of a row leaves it secret");
    for (unsigned y = 40; y < 79; y++) dpk_scr_drawn(&r, 0, 320, y, 1, false);
    CHECK(!dpk_scr_secret(&r, 40, 39) && dpk_scr_secret(&r, 79, 1) && dpk_scr_secret(&r, 72, 8), "cleared row by row");
    dpk_scr_drawn(&r, 0, 65535, 200, 65535, true);
    dpk_scr_drawn(&r, 0, 320, 240, 5, true); dpk_scr_drawn(&r, 0, 320, 65535, 1, true); dpk_scr_drawn(&r, 0, 320, 3, 0, true);
    CHECK(dpk_scr_secret(&r, 239, 1) && !dpk_scr_secret(&r, 199, 1) && !dpk_scr_secret(&r, 0, 8), "past the panel's end");
    dpk_scr_drawn(&r, 0, 320, 0, 240, false);
    CHECK(!dpk_scr_secret(&r, 0, 240), "a whole new page");
}

/* ---- the messages, and the link: the cable alone, after HELLO, no control ---- */
static struct oproto_msg seen;
static int got;
static uint8_t tx[1100];
static size_t txn;
static void on_msg(void *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m) { (void)c; (void)l; (void)seq; got++; seen = *m; }
static void send(void *c, const uint8_t *p, size_t n) { (void)c; memcpy(tx, p, n < sizeof tx ? n : sizeof tx); txn = n; }

static void test_msgs(void)
{
    static uint8_t px[1024];
    uint8_t p[1100];
    struct oproto_msg m, d;
    for (unsigned i = 0; i < sizeof px; i++) px[i] = (uint8_t)(i * 7u);
    CHECK(OP_SCREEN_GET == 0xD5 && OP_SCREEN_DATA == 0xD6 && OPROTO_CAP2_SCREEN == 4u && OPROTO_SCREEN_HEAD == DPK_SCR_HEAD, "ids and bit (codes.md)");
    CHECK(oproto_type_from(OP_SCREEN_GET) == 1 && oproto_type_from(OP_SCREEN_DATA) == 2, "directions");
    memset(&m, 0, sizeof m); m.type = OP_SCREEN_GET; m.u.screen.x = 0x0102; m.u.screen.y = 3; m.u.screen.w = 160; m.u.screen.h = 4;
    CHECK(!oproto_needs_control(&m), "no control");
    CHECK(oproto_msg_encode(&m, p, sizeof p) == 8 && p[0] == 2 && p[1] == 1 && p[4] == 160, "SCREEN_GET");
    for (unsigned n = 0; n < 12; n++) CHECK(oproto_msg_decode(OP_SCREEN_GET, p, n, &d) == (n == 8 ? OPE_OK : OPE_BAD_LENGTH), "of %u bytes", n);
    CHECK(!oproto_msg_decode(OP_SCREEN_GET, p, 8, &d) && d.u.screen.x == 0x0102 && d.u.screen.y == 3 && d.u.screen.w == 160 && d.u.screen.h == 4, "decoded");
    m.type = OP_SCREEN_DATA; m.u.screen.w = 169; m.u.screen.h = 3; m.u.screen.draws = 0xBEEF; m.u.screen.px = px; m.u.screen.len = 1014;
    CHECK(oproto_msg_encode(&m, p, sizeof p) == 1024 && p[8] == 0xEF && p[9] == 0xBE && !memcmp(p + 10, px, 1014), "SCREEN_DATA, a full payload");
    CHECK(!oproto_msg_decode(OP_SCREEN_DATA, p, 1024, &d) && d.u.screen.draws == 0xBEEF && d.u.screen.len == 1014 && !memcmp(d.u.screen.px, px, 1014), "and back");
    CHECK(oproto_msg_decode(OP_SCREEN_DATA, p, 1022, &d) == OPE_BAD_LENGTH && oproto_msg_decode(OP_SCREEN_DATA, p, 10, &d) == OPE_BAD_LENGTH, "pixels missing");
    m.u.screen.len = 1012;
    CHECK(oproto_msg_encode(&m, p, sizeof p) == -1, "a length that isn't the window's");

    static const uint8_t kinds[] = { OPL_USB, OPL_BT, OPL_LAN };
    static const struct oproto_handlers h = { .on_msg = on_msg, .send = send };
    for (unsigned k = 0; k < 3; k++)
        for (int hello = 0; hello < 2; hello++) {
            static struct oproto_link l, c;
            uint8_t f[64];
            oproto_link_init(&c, OPL_USB, 0, 0, 0, &h, NULL);
            c.client_max = 1024;
            oproto_link_init(&l, kinds[k], 0, 0, 0, &h, NULL);
            l.hello = hello; l.client_max = 1024;
            memset(&m, 0, sizeof m); m.type = OP_SCREEN_GET; m.u.screen.w = 8; m.u.screen.h = 8;
            oproto_link_send(&c, &m, 9);
            const size_t fn = txn;
            memcpy(f, tx, fn);
            got = 0; memset(tx, 0, sizeof tx);
            oproto_link_rx(&l, f, fn, 1);
            if (k == 0 && hello) CHECK(got == 1 && seen.type == OP_SCREEN_GET && seen.u.screen.h == 8, "over the cable");
            else CHECK(!got && tx[4] == OP_ERROR && tx[6] == (hello ? OPE_LINK_REFUSED : OPE_HELLO_FIRST) && tx[7] == OP_SCREEN_GET, "link %u hello %d: refused, %u", k, hello, tx[6]);
        }
}

int main(void)
{
    test_read();
    test_time();
    test_check();
    test_rows();
    test_msgs();
    printf("scrread: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
