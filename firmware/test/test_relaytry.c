/* RELAY_TRY (firmware/devpeek/relaytry.c) with the real relay planner (tuner.c): what is held, what ends it, that the
 * bypass is back and no key-up goes before that, and the message's length both ways. */
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "relaytry.h"
#include "tuner.h"

static int checks, failed;
#define CK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define BYP 0x0000Bu
static relaytry_t t;
static tun_rly_t rly;
static uint32_t now, moved[20];
static int taken, drives, driving, key_open_at_pattern;

static int quiet(void) { return tun_rly_quiet(&rly, 30); }

/* the glue's tick, 10 ms */
static void tick(void)
{
    now += 10;
    tun_rly_age(&rly, 10);
    if (rt_tick(&t, now, taken != 0, quiet() && rly.latched == (t.on ? rt_want(&t) : rly.want)) || t.on)
        rly.want = rt_want(&t);
    const int d = rt_drive(&t, now, quiet() && rly.latched == rly.want);
    if (d) { driving = d > 0; drives += d > 0; }
    if (!driving) {
        tun_rly_act_t a;
        tun_rly_step(&rly, 1, &a);
        if (a.kind == TUN_RLY_PULSE) { moved[a.relay]++; tun_rly_done(&rly, &a, 1); }
        else if (a.kind == TUN_RLY_RELEASE) tun_rly_done(&rly, &a, 1);
    }
    if (rly.latched != BYP && !rt_blocks(&t)) key_open_at_pattern++;
}
static void run(unsigned ms) { for (unsigned i = 0; i < ms; i += 10) tick(); }

static int ask(uint8_t flags, uint16_t n, uint32_t in, uint32_t out)
{
    const uint8_t p[RT_LEN] = { flags, 0, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)in, (uint8_t)(in >> 8), (uint8_t)(in >> 16),
                                (uint8_t)(in >> 24), (uint8_t)out, (uint8_t)(out >> 8), (uint8_t)(out >> 16), (uint8_t)(out >> 24) };
    return rt_ask(&t, p, now, !taken, BYP);
}
static void feed(unsigned ms, uint8_t flags, uint16_t n, uint32_t in, uint32_t out)
{
    for (unsigned i = 0; i < ms; i += 500) { (void)ask(flags, n, in, out); run(500); }
}
static uint8_t state(void) { uint8_t a[RT_LEN]; rt_answer(&t, now, quiet(), rly.latched, 0, a); return a[0]; }

static void fresh(void)
{
    const tun_layout_t *l = tun_layout(TUN_PMR171, 1);
    memset(&t, 0, sizeof t);
    memset(&rly, 0, sizeof rly);
    memset(moved, 0, sizeof moved);
    tun_rly_startup(&rly, l->rly);
    taken = drives = driving = key_open_at_pattern = 0;
    CK(rly.latched == BYP && !rt_blocks(&t));
}

/* gone back: at the bypass, and only then may a key-up go */
static void back(uint8_t why)
{
    CK(rt_blocks(&t) && t.why == why && state() == RT_ENDING);
    run(400);
    CK(rly.latched == BYP && !rt_blocks(&t) && state() == RT_OFF && !driving && !key_open_at_pattern);
}

int main(void)
{
    fresh();                                             /* held as long as it is asked for, one relay moved */
    CK(ask(RT_F_HOLD, 0, 0x18, 0) == RT_OK && rt_blocks(&t) && state() == RT_MOVING);
    feed(5000, RT_F_HOLD, 0, 0x18, 0);
    CK(state() == RT_IN && rly.latched == 0x18 && moved[4] == 1 && moved[0] == 1 && moved[1] == 1 && moved[3] == 0);
    CK(ask(0, 0, 0, 0) == RT_OK);
    back(RT_ASKED);

    fresh();                                             /* a lost link */
    CK(ask(RT_F_HOLD, 0, 0x28, 0) == RT_OK);
    run(1900);
    CK(t.on);
    run(100);
    back(RT_LOST);

    fresh();                                             /* 60 s, whatever is asked for in between */
    for (unsigned i = 0; i < 119; i++) { CK(ask(RT_F_HOLD, 0, i & 1 ? 0x18 : 0x28, 0) == RT_OK); run(500); }
    CK(t.on);
    (void)ask(RT_F_HOLD, 0, 0x18, 0);
    run(500);
    back(RT_TIME);

    fresh();                                             /* a tune, a sweep or a transmission takes the relays */
    CK(ask(RT_F_HOLD, 0, 0x18, 0) == RT_OK);
    run(500);
    taken = 1;
    tick();
    CK(ask(RT_F_HOLD, 0, 0x18, 0) == RT_BUSY);
    back(RT_TAKEN);

    fresh();                                             /* in and out: each relay twice a time, ends out, then says so */
    CK(ask(RT_F_HOLD, 50, 0x38, 0x08) == RT_OK);
    feed(15000, RT_F_HOLD, 50, 0x38, 0x08);
    CK(state() == RT_IN && t.done == 50 && rly.latched == 0x08 && moved[4] == 100 && moved[5] == 100 && moved[6] == 0);
    CK(ask(0, 0, 0, 0) == RT_OK);
    back(RT_ASKED);

    fresh();                                             /* one coil driven: 2 s at most, once, let go before anything moves */
    CK(ask(RT_F_HOLD | RT_F_DRIVE, 0, 0x18, 0) == RT_OK);
    run(500);
    CK(driving && drives == 1);
    feed(1500, RT_F_HOLD | RT_F_DRIVE, 0, 0x18, 0);
    CK(driving);
    feed(2000, RT_F_HOLD | RT_F_DRIVE, 0, 0x18, 0);
    CK(!driving && drives == 1 && t.on && rly.latched == 0x18);
    CK(ask(RT_F_HOLD | RT_F_DRIVE, 0, 0x28, 0) == RT_OK);
    run(500);
    CK(driving && drives == 2);
    CK(ask(RT_F_HOLD, 0, 0x48, 0) == RT_OK);
    tick();
    CK(!driving);
    run(1900);
    CK(!driving && drives == 2);
    run(90);
    back(RT_LOST);
    CK(ask(RT_F_HOLD | RT_F_DRIVE, 0, 0x18, 0) == RT_OK);   /* and a link lost while it is driven */
    run(1990);
    CK(!rt_blocks(&t) || t.on);
    run(10);
    back(RT_LOST);

    fresh();                                             /* refused */
    CK(ask(RT_F_HOLD, 201, 0x18, 0x08) == RT_BAD && ask(RT_F_HOLD, 0, 1u << 20, 0) == RT_BAD && ask(4, 0, 0x18, 0) == RT_BAD);
    CK(ask(RT_F_HOLD | RT_F_DRIVE, 0, 0x08, 0) == RT_BAD && ask(RT_F_HOLD | RT_F_DRIVE, 5, 0x18, 0) == RT_BAD);
    CK(!rt_blocks(&t) && ask(0, 0, 0, 0) == RT_OK && !rt_blocks(&t));

    uint8_t raw[RT_LEN + 1] = { RT_F_HOLD };             /* the message */
    struct oproto_msg m;
    CK(oproto_msg_decode(OP_RELAY_TRY, raw, RT_LEN, &m) == 0 && m.u.peek.len == RT_LEN && m.u.peek.data[0] == RT_F_HOLD);
    CK(oproto_msg_decode(OP_RELAY_TRY, raw, RT_LEN - 1, &m) != 0 && oproto_msg_decode(OP_RELAY_TRY, raw, RT_LEN + 1, &m) != 0);

    printf("relaytry: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
