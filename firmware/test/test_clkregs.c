/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read: the Si5351's start with every register it relies on (firmware/si5351/si5351_regs.h) against
 * the start before it, on a chip in RAM. After a power-on both leave the same registers, in receive
 * and at the key-ups of 5 dials; a wrong value left in any register of the table stays with the old
 * start and goes with the new one; NACKs and lost writes are tried again and counted.
 * --table prints the registers of both starts side by side. */
#include <stdio.h>
#include "si5351_chip.h"

#define XTAL 26000000u
static int fails, checks;
static void check(int ok, const char *what, long v)
{
    checks++;
    if (!ok) { fails++; printf("FAIL %s (%ld)\n", what, v); }
}

/* the TX IF is the unit's own setting (45-200 MHz); the dial moves only its offset */
static const struct { uint32_t dial; uint32_t tx_if; int32_t off; } dials[5] = {
    { 7074000, 45000000, 0 }, { 14074000, 45000000, 6000 }, { 28400000, 60000000, -6000 },
    { 145500000, 100000000, 12000 }, { 435000000, 200000000, -12000 } };

static void starts(chip_t *a, chip_t *b, uint8_t unknown, const si5351_plan_t *rx, si5351_result_t *r)
{
    chip_power_on(a, unknown);
    chip_power_on(b, unknown);
    chip_old_start(a, rx);
    const si5351_io_t io = chip_io(b);
    (void)si5351_start(&io, rx, 0, r);
}

static void table(const si5351_plan_t *rx)
{
    chip_t a, b;
    si5351_result_t r;
    starts(&a, &b, 0x00, rx, &r);
    for (int d = 0; d < 5; d++) {
        si5351_plan_t tx;
        chip_t ta = a, tb = b;
        (void)si5351_tx_plan(XTAL, dials[d].tx_if, dials[d].off, &tx, 0);
        chip_old_start(&ta, &tx);
        chip_old_start(&tb, &tx);
        printf("%lu Hz\n  reg  rx old new  key-up old new\n", (unsigned long)dials[d].dial);
        int n = 0;
        for (int i = 0; i < 188; i++) {
            n += a.reg[i] != b.reg[i] || ta.reg[i] != tb.reg[i];
            if (a.reg[i] || b.reg[i] || ta.reg[i] || tb.reg[i])
                printf("  %3d  %02X %02X  %02X %02X\n", i, a.reg[i], b.reg[i], ta.reg[i], tb.reg[i]);
        }
        printf("  the others 00 in all four; differing: %d\n", n);
    }
}

int main(int argc, char **argv)
{
    chip_t a, b;
    si5351_plan_t rx;
    si5351_result_t r;
    check(si5351_rx_plan(XTAL, &rx) == 0, "the receive plan", 0);
    if (argc > 1 && strcmp(argv[1], "--table") == 0) { table(&rx); return 0; }

    /* after a power-on, whatever the registers with no printed reset value hold: the same chip */
    static const uint8_t unk[] = { 0x00, 0xFF, 0x5A, 0x12 };
    for (unsigned u = 0; u < sizeof unk; u++) {
        starts(&a, &b, unk[u], &rx, &r);
        check(memcmp(a.reg, b.reg, sizeof a.reg) == 0, "power-on: the same registers", unk[u]);
        check(r.fails == 0 && r.retries == 0 && r.first_bad == 0 && r.writes == 10 + rx.n, "power-on: all taken", r.writes);
        check(b.ms == 0, "power-on: no wait", b.ms);
        for (int d = 0; d < 5; d++) {
            si5351_plan_t tx;
            chip_t ta = a, tb = b;
            check(si5351_tx_plan(XTAL, dials[d].tx_if, dials[d].off, &tx, 0) == 0, "the key-up's plan", d);
            chip_old_start(&ta, &tx);
            chip_old_start(&tb, &tx);
            check(memcmp(ta.reg, tb.reg, sizeof ta.reg) == 0, "key-up: the same registers", d);
            chip_old_start(&ta, &rx);
            chip_old_start(&tb, &rx);
            check(memcmp(ta.reg, tb.reg, sizeof ta.reg) == 0, "unkey: the same registers", d);
        }
    }

    /* the table: in register order, a value inside its mask, no register the plan writes, never status */
    for (unsigned i = 0; i < SI5351_REST_N; i++) {
        const si5351_rest_t *w = &si5351_rest[i];
        check(w->mask != 0 && (w->val & ~w->mask) == 0, "value inside the mask", w->reg);
        check(w->src == SI5351_SRC_POWER_ON || w->src == SI5351_SRC_AN619, "a source", w->reg);
        check(w->reg > (i ? si5351_rest[i - 1].reg : 1), "order", w->reg);
        for (uint8_t k = 0; k < rx.n; k++)
            check(w->reg < rx.w[k].reg || w->reg >= rx.w[k].reg + rx.w[k].len, "not the plan's", w->reg);
        chip_power_on(&a, 0);
        if (w->src == SI5351_SRC_POWER_ON) check((a.reg[w->reg] & w->mask) == w->val, "the power-on value", w->reg);
    }

    /* every bit under each mask, wrong at the start: the old start leaves it, the new one puts it right and
     * keeps the other bits; the unsourced rows only with all set */
    for (unsigned i = 0; i < SI5351_REST_N; i++) {
        const si5351_rest_t *w = &si5351_rest[i];
        for (int all = 0; all <= 1; all++) {
            chip_power_on(&a, 0xA5);
            const uint8_t bad = (uint8_t)((a.reg[w->reg] & ~w->mask) | (~w->val & w->mask));
            a.reg[w->reg] = bad;
            b = a;
            chip_old_start(&a, &rx);
            check(a.reg[w->reg] == bad, "the old start leaves it", w->reg);
            const si5351_io_t io = chip_io(&b);
            check(si5351_start(&io, &rx, all, &r) == 0, "the new start: all taken", w->reg);
            const uint8_t want = all || w->src == SI5351_SRC_POWER_ON ? (uint8_t)((bad & ~w->mask) | w->val) : bad;
            check(b.reg[w->reg] == want, "the new start's value", w->reg);
        }
    }

    /* the PLL reset and register 3 stay the last two writes */
    chip_power_on(&b, 0);
    const si5351_io_t io = chip_io(&b);
    (void)si5351_start(&io, &rx, 1, &r);
    check(b.n_wr == (int)SI5351_REST_N + rx.n && b.order[b.n_wr - 2] == 177 && b.order[b.n_wr - 1] == 3, "the order", b.n_wr);

    /* one or two missing ACKs: tried again, nothing lost; the count says so */
    for (int n = 1; n < (int)SI5351_TRIES; n++) {
        chip_power_on(&a, 0);
        chip_old_start(&a, &rx);
        chip_power_on(&b, 0);
        b.nack = n;
        check(si5351_start(&io, &rx, 0, &r) == 0 && r.retries == n && b.ms == n, "late: tried again", n);
        check(memcmp(a.reg, b.reg, sizeof a.reg) == 0, "late: the same registers", n);
    }

    /* a chip that never answers: every write tried SI5351_TRIES times, then given up */
    chip_power_on(&b, 0);
    b.nack = -1;
    check(si5351_start(&io, &rx, 1, &r) == (int)SI5351_REST_N + rx.n && r.first_bad == 2, "dead: all failed", r.fails);
    check(b.n_rd + b.n_wr == (int)SI5351_TRIES * ((int)SI5351_REST_N + rx.n), "dead: bounded", b.n_rd + b.n_wr);
    check(b.ms == (int)(SI5351_TRIES - 1) * ((int)SI5351_REST_N + rx.n), "dead: the waits", b.ms);

    /* a write acknowledged and lost, in the table and in a plan's burst: found by the read-back, the rest go out */
    static const uint8_t lost[] = { 15, 183, 36, 52, 17 };
    for (unsigned i = 0; i < sizeof lost; i++) {
        chip_power_on(&b, 0);
        b.reg[lost[i]] = lost[i] == 183 ? 0x40 : 0x7F;
        b.stuck[lost[i]] = 1;
        check(si5351_start(&io, &rx, 0, &r) == 1 && r.retries == SI5351_TRIES - 1, "lost: one failed", lost[i]);
        check(r.first_bad == (lost[i] == 36 ? 34 : lost[i] == 52 ? 50 : lost[i] == 17 ? 16 : lost[i]), "lost: named", r.first_bad);
        check(b.reg[3] == SI5351_RX_REG3 && b.reg[18] == 0x80, "lost: the rest go out", lost[i]);
    }
    /* a register that can't be read is not written blind */
    chip_power_on(&b, 0);
    b.nack_reg = 183;
    b.reg[183] = 0x55;
    check(si5351_start(&io, &rx, 0, &r) == 1 && r.first_bad == 183 && b.reg[183] == 0x55, "unread: not written", r.first_bad);

    printf("clkregs: %s (%d checks, %d failures)\n", fails ? "FAIL" : "ok", checks, fails);
    return fails != 0;
}
