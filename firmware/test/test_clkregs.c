/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-start: the clock chip's start (firmware/si5351/si5351_regs.h) on a chip in RAM that shares its address with the FM
 * chip: from any state the last run left, with writes lost, bits stuck, no acknowledge, and reads the FM chip spoils. */
#include <stdio.h>
#include "si5351_chip.h"

#define XTAL 26000000u
static int fails, checks;
static void check(int ok, const char *what, long v)
{
    checks++;
    if (!ok) { fails++; printf("FAIL %s (%ld)\n", what, v); }
}

static si5351_start_t s;
static int steps, waits, most_bytes, most_ops;
/* the start to its end; every step's bus use watched. 1: every row read back right */
static int run(chip_t *c)
{
    const si5351_io_t io = { chip_rd, chip_wr, c };
    steps = waits = 0;
    for (int st = SI5351_MORE; st != SI5351_DONE && steps < 5000; steps++) {
        const int b = c->bytes, n = c->n_rd + c->n_wr;
        st = si5351_start_step(&io, &s);
        waits += st == SI5351_WAIT;
        if (c->bytes - b > most_bytes) most_bytes = c->bytes - b;
        if (c->n_rd + c->n_wr - n > most_ops) most_ops = c->n_rd + c->n_wr - n;
    }
    check(si5351_start_step(&io, &s) == SI5351_DONE, "stays over", steps);
    return s.r.result == SI5351_OK;
}
static int start(chip_t *c) { check(si5351_start_init(XTAL, &s) == 0, "the rows", 0); return run(c); }

/* every bit the start relies on is right in the chip itself, not as read: -1, or the first register that isn't */
static int wrong(const chip_t *c, const si5351_plan_t *rx)
{
    static const uint8_t z[] = { 9, 15, 22, 23, 24, 165, 166, 167 };
    if (c->reg[149] & 0x80) return 149;
    for (unsigned i = 0; i < sizeof z; i++) if (c->reg[z[i]] & si5351_readback_mask(z[i])) return z[i];
    for (unsigned i = 0; i < rx->n; i++)
        for (unsigned k = 0; k < rx->w[i].len; k++) {
            const uint8_t r = (uint8_t)(rx->w[i].reg + k);
            if ((c->reg[r] ^ rx->w[i].val[k]) & si5351_readback_mask(r)) return r;
        }
    return -1;
}

static uint32_t seed = 1;
static uint8_t rnd(void) { seed = seed * 1103515245u + 12345u; return (uint8_t)(seed >> 16); }
static void send(chip_t *c, const si5351_plan_t *p) { for (unsigned i = 0; i < p->n; i++) (void)chip_wr(c, p->w[i].reg, p->w[i].val, p->w[i].len); }

int main(void)
{
    static chip_t c, d;
    si5351_plan_t rx, tx;
    uint32_t out;
    check(si5351_rx_plan(XTAL, &rx) == 0, "the receive plan", 0);
    check(si5351_start_init(0, &s) != 0, "no crystal: no rows", 0);
    check(run(&c) == 0 && c.n_wr == 0, "no crystal: nothing sent, not confirmed", c.n_wr);

    /* the chip's model gives what the radio gave: registers of the start's last state, last value byte 0xFC, read as second byte */
    static const uint8_t seen_by[][2] = { { 17, 0x2C }, { 37, 0x0C }, { 45, 0x0C }, { 53, 0x10 }, { 57, 0x08 } };
    chip_power_on(&c, 0);
    send(&c, &rx);
    for (unsigned i = 0; i < 5; i++) {
        uint8_t b[2] = { 0, 0 };
        (void)chip_rd(&c, (uint8_t)(seen_by[i][0] - 1), b, 2);
        check(b[1] == seen_by[i][1], "the model against the radio's read", seen_by[i][0]);
    }
    /* so a plain read-back of the plan can't pass */
    uint8_t plain = 0xFF;
    (void)chip_rd(&c, 18, &plain, 1);
    check(c.reg[18] == 0x80 && plain == 0, "a plain read of 18 is spoiled", plain);

    /* after a power-on, whatever the registers with no printed value hold; with the FM chip there and not */
    static const uint8_t unk[] = { 0x00, 0xFF, 0x5A, 0x12 };
    for (unsigned u = 0; u < sizeof unk; u++)
        for (int fm = 0; fm <= 1; fm++) {
            chip_power_on(&c, unk[u]);
            c.fm = fm;
            d = c;
            check(start(&c) == 1 && s.r.retries == (unk[u] >> 7) && s.r.noack == 0 && s.r.unsure == 0 && waits == 1 + (unk[u] >> 7), "power-on: confirmed, 149 bit 7 cleared if set", unk[u]);
            check(wrong(&c, &rx) == -1 && c.reg[3] == SI5351_RX_REG3, "power-on: right in the chip", wrong(&c, &rx));
            check(s.r.look[0] == (unk[u] & 0x7F) && s.r.look[1] == 0xD2 && s.r.look[2] == 0xD2, "power-on: 149, 183 and 187 read for diag", s.r.look[1]);
            check(c.order[0] == 3 && c.order[c.n_wr - 3] == 177 && c.order[c.n_wr - 2] == 3 && c.order[c.n_wr - 1] == 3, "outputs off first; reset, the 0xFF, then on, last", c.n_wr);
            /* against the start before this one (9, 15, the receive state): the same chip but for 24 and 165-167, 0 already, and 149 bit 7 */
            d.reg[149] &= 0x7F;
            send(&d, &rx);
            check(memcmp(c.reg, d.reg, sizeof c.reg) == 0, "power-on: no register differs from the old start's", 0);
            for (int f = 0; f < 5; f++) {
                static const uint32_t tx_if[5] = { 45000000, 45000000, 60000000, 100000000, 200000000 };
                check(si5351_tx_plan(XTAL, tx_if[f], 0, &tx, &out) == 0, "the key-up's plan", f);
                send(&c, &tx); send(&d, &tx);
                check(memcmp(c.reg, d.reg, sizeof c.reg) == 0, "key-up: the same registers", f);
                send(&c, &rx); send(&d, &rx);
                check(memcmp(c.reg, d.reg, sizeof c.reg) == 0 && wrong(&c, &rx) == -1, "unkey: the same registers", f);
            }
            uint8_t st = 0xAA;
            const si5351_io_t io = { chip_rd, chip_wr, &c };
            c.reg[0] = 0x40;
            check(si5351_status(&io, &st) == 0 && st == 0x40, "the status shows PLL B unlocked", st);
        }
    /* the bits a read-back must match, written out here: a mask cut short in the code would let a wrong register pass */
    static const uint8_t must[][2] = { { 3, 0x07 }, { 9, 0x07 }, { 15, 0xCC }, { 16, 0xFF }, { 17, 0xFF }, { 18, 0xFF }, { 22, 0x40 },
        { 23, 0x40 }, { 24, 0x3F }, { 34, 0xFF }, { 36, 0x03 }, { 41, 0xFF }, { 42, 0xFF }, { 44, 0x7F }, { 49, 0xFF }, { 50, 0xFF },
        { 52, 0x7F }, { 57, 0xFF }, { 165, 0x7F }, { 166, 0x7F }, { 167, 0x7F } };
    for (unsigned i = 0; i < sizeof must / sizeof must[0]; i++)
        check(si5351_readback_mask(must[i][0]) == must[i][1] && c.written[must[i][0]], "the bits checked", must[i][0]);
    static const uint8_t never[] = { 0, 1, 2, 149, 150, 164, 183, 187 };
    for (unsigned i = 0; i < sizeof never; i++) check(!c.written[never[i]], "never written", never[i]);

    /* any state at all left by the last run: confirmed, and right in the chip itself */
    for (int n = 0; n < 500; n++) {
        chip_power_on(&c, 0);
        for (int r = 2; r < 256; r++) c.reg[r] = rnd();
        c.fm2 = rnd();
        check(start(&c) == 1 && wrong(&c, &rx) == -1, "any state", n);
    }

    /* each register the start relies on keeps a wrong bit: named, never confirmed, refused when it is a 1; the outputs still go on */
    static uint8_t ones[256][2];     /* the judged bits where a 0 belongs */
    int found = 0, refused = 0, n1 = 0;
    chip_power_on(&d, 0);
    (void)start(&d);
    for (int r = 2; r < 256; r++)
        for (int bit = 0; bit < 8; bit++) {
            const uint8_t m = (uint8_t)(1u << bit);
            chip_power_on(&c, 0);
            check(start(&c) == 1, "first right", r);
            if ((!c.written[r] && r != 149) || !(si5351_readback_mask((uint8_t)r) & m)) continue;
            const int one = !(c.reg[r] & m);
            c.reg[r] ^= m;
            c.stuck[r] = 1;
            found++;
            check(start(&c) == 0 && s.r.reg == r, "a stuck bit is found", r);
            check(s.r.result == (one ? SI5351_WRONG : SI5351_UNSEEN), "a 1 where a 0 belongs is refused, a 0 where a 1 belongs isn't", r * 10 + bit);
            check(s.r.unsure == m, "a stuck bit: which", r * 10 + bit);
            refused += s.r.result == SI5351_WRONG;
            if (one) { ones[n1][0] = (uint8_t)r; ones[n1++][1] = m; }
            check(s.r.retries == SI5351_TRIES - 1, "a stuck bit: tried again", r);
            check((s.r.want ^ s.r.got) & m, "a stuck bit: what was read", r);
            if (r != 3) check(c.reg[3] == SI5351_RX_REG3, "a stuck bit: the outputs on", r);
            /* another round once the bit moves again, a write lost in it: it has all its tries */
            c.stuck[r] = 0;
            c.lose = 2;
            c.reg[9] = 0x07;
            si5351_start_again(&s);
            check(run(&c) == 1 && wrong(&c, &rx) == -1 && s.r.retries == 1, "then confirmed", r);
        }
    check(found == 248 && n1 == 219 && refused == n1, "stuck bits", refused);
    printf("clkregs: %d stuck bits: %d of %d stuck at 1 refused, %d stuck at 0 not checked\n", found, refused, n1, found - refused);

    /* the same with an FM chip that hides each bit in 1 read of 100, 10 starts each */
    int kept = 0, sure = 0;
    for (int n = 0; n < n1 * 10; n++) {
        chip_power_on(&c, 0);
        (void)start(&c);
        c.reg[ones[n / 10][0]] ^= ones[n / 10][1];
        c.stuck[ones[n / 10][0]] = 1;
        c.hide = 10;
        c.seed = (uint32_t)n * 7919u + 1u;
        (void)start(&c);
        kept += s.r.result == SI5351_WRONG;
        sure += s.r.result == SI5351_OK;
    }
    check(kept >= n1 * 10 - 3 && sure == 0, "stuck at 1, 1 % hidden: refused, none confirmed", kept);
    printf("clkregs: stuck at 1, each bit hidden in 1 %% of reads: %d of %d refused, %d confirmed\n", kept, n1 * 10, sure);

    /* a 1 in one try, or in two, isn't enough: a write lost and then right. A good chip hidden at random is never refused */
    long good = 0, bad = 0;
    static const int hide[] = { 1, 10, 50, 100, 250, 500, 990, 999 };
    for (unsigned h = 0; h < sizeof hide / sizeof hide[0]; h++)
        for (int n = 0; n < 400; n++) {
            chip_power_on(&c, rnd());
            for (int r = 2; r < 256; r++) c.reg[r] = rnd();
            c.hide = hide[h];
            c.lose = 1 + n % 20;
            c.seed = (uint32_t)n + 1u;
            (void)start(&c);
            good++;
            bad += s.r.result > SI5351_UNSEEN;
            check(!(s.r.look[0] & 0x80) || !(c.reg[149] & 0x80), "spread spectrum seen in the last try only: cleared", n);
        }
    check(bad == 0, "a good chip, bits hidden at random: not refused", bad);
    printf("clkregs: a good chip, bits hidden at random (0.1 to 99.9 %%) and a write lost: %ld of %ld refused\n", bad, good);

    /* a good clock chip and an FM chip that holds any set of bits: never refused, and the record says which bits; then the
     * same with any one read in which it lets go of them all */
    good = bad = 0;
    for (int m = 0; m < 256; m++) {
        chip_power_on(&c, 0);
        c.hold = (uint8_t)m;
        check(start(&c) == (m == 0) && s.r.result == (m ? SI5351_UNSEEN : SI5351_OK) && s.r.unsure == m, "held bits: not refused", m);
        check(wrong(&c, &rx) == -1 && c.reg[3] == SI5351_RX_REG3 && c.order[c.n_wr - 1] == 3, "held bits: the outputs on, last", m);
        for (int n = 1, more = m; more; n++) {
            chip_power_on(&c, 0);
            c.hold = (uint8_t)m;
            c.let_go = n;
            (void)start(&c);
            if ((more = c.let_go == 0) == 0) break;
            good++;
            bad += s.r.result != SI5351_UNSEEN;
        }
    }
    check(good > 28683 && bad == 0, "held bits, let go in one read: not refused", bad);
    printf("clkregs: a good chip, every set of held bits let go in any one read: %ld of %ld refused\n", bad, good);
    /* the same with one bit wrong: a 1 that shows is proof, whatever else is held */
    for (int m = 0; m < 256; m++) {
        chip_power_on(&c, 0);
        c.hold = (uint8_t)m;
        c.reg[15] = 0x0C;
        c.stuck[15] = 1;
        (void)start(&c);
        check((s.r.result == SI5351_WRONG) == ((m & 0x0C) != 0x0C) && (s.r.result != SI5351_WRONG || s.r.reg == 15), "held bits and register 15 wrong", m);
    }
    /* a clock chip whose register 3 doesn't show the bits of outputs it hasn't got (not known of the radio's) */
    chip_power_on(&c, 0);
    c.no3 = 1;
    check(start(&c) == 1 && s.r.retries == 0, "a good chip without them: confirmed", s.r.result);
    /* any one read that shows only 0s: right in the next try; with bits held, not checked, never refused */
    int most_rd = 0;
    for (int n = 1; n <= 300; n++) {
        chip_power_on(&c, 0);
        c.blank = n;
        check(start(&c) == 1, "one blank read: confirmed", n);
        chip_power_on(&c, 0);
        c.hold = 0x04;
        c.blank = n;
        (void)start(&c);
        if (c.blank == 0) most_rd = n;
        check(s.r.result == SI5351_UNSEEN, "one blank read is no proof", n);
    }
    check(most_rd > 200, "every read of the start blanked in turn", most_rd);
    /* two rows wrong, the first by a bit that is hidden: the second is still found */
    chip_power_on(&c, 0);
    c.hold = 0x10;
    c.reg[15] = 0x08;
    c.stuck[53] = c.stuck[15] = 1;
    check(start(&c) == 0 && s.r.result == SI5351_WRONG && s.r.reg == 15 && s.r.unsure == 0x18, "each row judged", s.r.reg);

    /* any one write acknowledged by the FM chip and lost, from a chip full of wrong bits: put right by the next try. The
     * PLL reset clears itself, so that one alone can't be told */
    chip_power_on(&c, 0);
    (void)start(&c);
    const int all = c.n_wr;
    for (int n = 1; n <= all; n++) {
        chip_power_on(&c, 0xFF);
        for (int r = 2; r < 256; r++) c.reg[r] = (uint8_t)~rnd();
        c.lose = n;
        check(start(&c) == 1 && wrong(&c, &rx) == -1 && c.lose == 0, "a write lost", n);
    }

    /* one or two transactions not acknowledged, wherever they fall: that step alone is done again. Three in a row are the bus
     * gone: silent, outputs on when it is back; and when it stays silent, right in a later round */
    int end = 0;
    chip_power_on(&c, 0x5A);
    (void)start(&c);
    const int on_at = steps - 2;     /* the step that puts the outputs on: silent there, they come on in the next round */
    for (int at = 0; !end; at++)
        for (int n = 1; n <= 4; n++) {
            chip_power_on(&c, 0x5A);
            (void)si5351_start_init(XTAL, &s);
            const si5351_io_t io = { chip_rd, chip_wr, &c };
            int st = SI5351_MORE;
            for (int i = 0; i < at && st != SI5351_DONE; i++) st = si5351_start_step(&io, &s);
            if (st == SI5351_DONE) { end = at; break; }
            c.nack = n == 4 ? -1 : n;
            if (n < 3) {
                check(run(&c) == 1 && wrong(&c, &rx) == -1 && s.r.noack == n && s.r.retries == 0 && c.reg[3] == SI5351_RX_REG3, "a short silence", at * 10 + n);
                continue;
            }
            check(run(&c) == 0 && s.r.result == SI5351_SILENT && s.r.got == 0, "silent", at * 10 + n);
            check(waits >= 2 && s.r.noack <= 2 * SI5351_TRIES, "silent: bounded", s.r.noack);
            if (n == 3 && at != on_at) check(c.reg[3] == SI5351_RX_REG3, "a silence that ends: the outputs on", at);
            c.nack = 0;
            si5351_start_again(&s);
            check(run(&c) == 1 && c.reg[3] == SI5351_RX_REG3, "back: confirmed", at);
        }
    check(end > 80, "every step reached", end);
    /* two not acknowledged at one step and two more at the next: never three in a row */
    for (int at = 0; at < end; at++) {
        chip_power_on(&c, 0);
        (void)si5351_start_init(XTAL, &s);
        const si5351_io_t io = { chip_rd, chip_wr, &c };
        for (int i = 0; i < at; i++) (void)si5351_start_step(&io, &s);
        c.nack = 2;
        for (int i = 0; i < 4 && c.nack; i++) (void)si5351_start_step(&io, &s);
        (void)si5351_start_step(&io, &s);
        c.nack = at < end - 1 ? 2 : 0;
        check(run(&c) == 1 && s.r.noack >= 2, "short silences in turn", at);
    }
    /* a 1 where a 0 belongs in the first try or two, then a silent bus: silent, right in the next round. In all three: wrong */
    for (int t = 0; t < (int)SI5351_TRIES; t++) {
        chip_power_on(&c, 0);
        c.reg[15] = 0x08;
        c.stuck[15] = 1;
        (void)si5351_start_init(XTAL, &s);
        const si5351_io_t io = { chip_rd, chip_wr, &c };
        int i = 0;
        for (; i < 5000 && !(s.tries == t && s.sweep && s.at == SI5351_ROWS - 2); i++) (void)si5351_start_step(&io, &s);
        c.nack = -1;
        const int ok = run(&c);
        check(i < 5000 && !ok && s.r.result == (t + 1 == (int)SI5351_TRIES ? SI5351_WRONG : SI5351_SILENT), "a 1, then silence: wrong only after three tries", t * 10 + s.r.result);
        c.nack = c.stuck[15] = 0;
        si5351_start_again(&s);
        check(run(&c) == 1, "a 1, then silence: the next round", t);
    }
    /* a bus that hangs from the first */
    chip_power_on(&c, 0);
    c.nack = -1;
    check(start(&c) == 0 && s.r.result == SI5351_SILENT && s.r.reg == 3 && c.n_rd + c.n_wr == 2 * (int)SI5351_TRIES, "dead: silent, bounded", c.n_rd + c.n_wr);

    /* 5 us a half bit, so 90 us a byte with its acknowledge */
    check(most_ops <= 2 && most_bytes * 90 <= 990, "a step: two bus calls at most, under 1 ms", most_bytes);
    printf("clkregs: %s (%d checks, %d failures; a step at most %d bytes)\n", fails ? "FAIL" : "ok", checks, fails, most_bytes);
    return fails != 0;
}
