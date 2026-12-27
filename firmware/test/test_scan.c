/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/scan: each mode, skip, the band ends, priority,
 * each resume rule at its time and not before, settle, flicker, PTT. */
#include "scan.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static struct scan S;
static struct scan_cfg C;
struct ev { uint32_t t, hz; uint16_t mem; uint8_t prio; };
static struct ev E[512]; static int ne;
struct car { uint32_t hz, on, off; };
static struct car K[3]; static int nk;
static uint32_t tuned;
static struct scan_out last;

static bool carrier(uint32_t t)
{
    for (int i = 0; i < nk; i++) if (K[i].hz == tuned && t >= K[i].on && t < K[i].off) return true;
    return false;
}
static struct scan_out step(uint32_t t, bool ptt, uint8_t key)
{
    struct scan_in in = { t, carrier(t), ptt, key };
    struct scan_out o = scan_step(&S, &in);
    if (o.retune && ne < 512) E[ne++] = (struct ev){ t, o.hz, o.mem, o.on_prio };
    tuned = o.hz; last = o;
    return o;
}
static void run(uint32_t from, uint32_t to) { for (uint32_t t = from; t <= to; t += 10) step(t, false, 0); }
static void reset(uint8_t resume) { ne = 0; nk = 0; scan_defaults(&C); C.resume = resume; }
static int first_retune_after(uint32_t t) { for (int i = 0; i < ne; i++) if (E[i].t > t) return i; return -1; }

struct m { bool used, skip; uint32_t hz; };
static const struct m MEMS[6] = { { 1, 0, 146520000 }, { 0, 0, 0 }, { 1, 0, 147000000 }, { 1, 1, 147500000 },
                                  { 1, 0, 446000000 }, { 0, 0, 0 } };
static const struct m NONE[3];
static bool mem_fn(void *ctx, uint16_t i, struct scan_target *t)
{
    const struct m *m = ctx;
    if (!m[i].used || m[i].skip) return false;
    t->hz = m[i].hz; t->mode = 5;
    return true;
}
static void start_mem(uint16_t from) { CHECK(scan_start_memory(&S, &C, mem_fn, (void *)MEMS, 0, 6, from, 1000) == 0); tuned = S.cur.hz; }
#define LO 144000000u
#define HI 144060000u   /* not on the 12.5 kHz grid: the top channel is 144.050 */
static void start_band(uint32_t from) { CHECK(scan_start_band(&S, &C, LO, HI, 12500, 5, from, 1000) == 0); tuned = S.cur.hz; }

static void t_defaults(void)
{
    scan_defaults(&C);
    CHECK(C.settle_ms == 60 && C.flicker_ms == 30 && C.hang_ms == 2000 && C.time_ms == 5000);
    CHECK(C.prio_every_ms == 3000 && C.prio_dwell_ms == 150 && C.resume == SCAN_RESUME_CARRIER);
}

static void t_memory(void)
{
    reset(SCAN_RESUME_CARRIER); start_mem(0);
    CHECK(S.cur.hz == 146520000 && S.idx == 0);
    run(1010, 1240);                                    /* 1 is empty, 3 is skipped */
    CHECK(ne == 4 && E[0].mem == 2 && E[1].mem == 4 && E[2].mem == 0 && E[3].mem == 2);
    CHECK(E[0].t == 1060 && E[1].t == 1120 && E[3].t == 1240);   /* one settle per channel */
    reset(SCAN_RESUME_CARRIER); start_mem(3);
    CHECK(S.idx == 4);
    reset(SCAN_RESUME_CARRIER); start_mem(0);
    step(1010, false, SCAN_KEY_DOWN);                   /* down from 0 wraps to 4 */
    CHECK(ne == 1 && E[0].mem == 4 && E[0].t == 1010);
    step(1020, false, SCAN_KEY_DOWN);
    CHECK(ne == 2 && E[1].mem == 2);
    CHECK(scan_start_memory(&S, &C, mem_fn, (void *)NONE, 0, 3, 0, 1000) == -1 && S.stop == SCAN_STOP_EMPTY);
    CHECK(!step(1010, false, 0).active);
}

static void t_band(void)
{
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    run(1010, 1300);
    CHECK(ne >= 5 && E[0].hz == LO + 12500 && E[3].hz == LO + 50000 && E[4].hz == LO);   /* wraps at the top */
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    step(1010, false, SCAN_KEY_DOWN);
    CHECK(ne == 1 && E[0].hz == LO + 50000 && E[0].mem == SCAN_NO_MEM);                     /* wraps at the bottom */
    reset(SCAN_RESUME_CARRIER); start_band(200000000);
    CHECK(S.cur.hz == LO + 50000);
    reset(SCAN_RESUME_CARRIER); start_band(LO + 20000);
    CHECK(S.cur.hz == LO + 12500);                                                           /* on the grid */
    CHECK(scan_start_band(&S, &C, LO, HI, 0, 5, LO, 1000) == -1);
    CHECK(scan_start_band(&S, &C, HI, LO, 12500, 5, LO, 1000) == -1);
    CHECK(scan_start_band(&S, &C, LO, LO + 1000, 12500, 5, LO, 1000) == -1);
}

static void t_settle_flicker(void)
{
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    K[nk++] = (struct car){ LO, 0, 1060 };              /* only during the settle: not trusted */
    run(1010, 1060);
    CHECK(ne == 1 && E[0].t == 1060);
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    K[nk++] = (struct car){ LO, 0, 100000 };
    run(1010, 1080);
    CHECK(last.phase == SCAN_LISTEN && ne == 0);         /* open at 1060, not yet 30 ms */
    run(1090, 1090);
    CHECK(last.phase == SCAN_HOLD);
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    K[nk++] = (struct car){ LO, 1060, 1090 };            /* a 20 ms flicker: ignored, the scan goes on */
    run(1010, 1090);
    CHECK(ne == 1 && E[0].t == 1090 && last.phase == SCAN_SETTLE);
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    K[nk++] = (struct car){ LO, 0, 2000 }; K[nk++] = (struct car){ LO, 2020, 100000 };   /* a 20 ms drop */
    run(1010, 6000);
    CHECK(ne == 0 && last.phase == SCAN_HOLD);
}

static void t_resume(void)
{
    reset(SCAN_RESUME_CARRIER); start_band(LO);         /* carrier: hang 2 s from the drop */
    K[nk++] = (struct car){ LO, 0, 2000 };
    run(1010, 3990);
    CHECK(ne == 0 && last.phase == SCAN_HANG);
    run(4000, 4000);
    CHECK(ne == 1 && E[0].t == 4000 && E[0].hz == LO + 12500);
    reset(SCAN_RESUME_CARRIER); start_band(LO);         /* back inside the hang: held again */
    K[nk++] = (struct car){ LO, 0, 2000 }; K[nk++] = (struct car){ LO, 3000, 100000 };
    run(1010, 9000);
    CHECK(ne == 0 && last.phase == SCAN_HOLD);
    reset(SCAN_RESUME_TIME); start_band(LO);            /* time: 5 s from the stop, carrier or not */
    K[nk++] = (struct car){ LO, 0, 100000 };
    run(1010, 6080);
    CHECK(ne == 0 && last.phase == SCAN_HOLD);
    run(6090, 6090);
    CHECK(ne == 1 && E[0].t == 6090);
    reset(SCAN_RESUME_TIME); start_band(LO);            /* time, with an early drop: the hang still ends it */
    K[nk++] = (struct car){ LO, 0, 2000 };
    run(1010, 4000);
    CHECK(ne == 1 && E[0].t == 4000);
    reset(SCAN_RESUME_STOP); start_band(LO);            /* stop: stays on the signal, scan over */
    K[nk++] = (struct car){ LO, 0, 2000 };
    run(1010, 9000);
    CHECK(ne == 0 && !last.active && last.stop == SCAN_STOP_SIGNAL && last.hz == LO);
}

static void t_priority(void)
{
    const struct scan_target p = { 146520000, 5 };
    reset(SCAN_RESUME_CARRIER); start_band(LO); scan_set_priority(&S, &p);
    run(1010, 3990);
    int n0 = ne;
    run(4000, 4000);
    CHECK(ne == n0 + 1 && E[n0].hz == p.hz && E[n0].prio == 1);
    uint32_t back = E[n0 - 1].hz;
    run(4010, 4150);
    CHECK(ne == n0 + 2 && E[n0 + 1].t == 4150 && E[n0 + 1].hz == back && !E[n0 + 1].prio);   /* dwell 150 ms */
    run(4160, 4210);
    CHECK(ne == n0 + 3 && E[n0 + 2].t == 4210);         /* and on with the scan */
    reset(SCAN_RESUME_CARRIER); start_band(LO); scan_set_priority(&S, &p);
    K[nk++] = (struct car){ p.hz, 0, 5000 };            /* a signal on the priority channel */
    run(1010, 6990);
    n0 = ne;
    CHECK(n0 > 0 && E[n0 - 1].t == 4000 && E[n0 - 1].prio && first_retune_after(4000) < 0);
    CHECK(last.on_prio && last.phase == SCAN_HANG);     /* held from 4090, dropped at 5000 */
    run(7000, 7000);
    CHECK(ne == n0 + 1 && E[n0].t == 7000 && !E[n0].prio);
    reset(SCAN_RESUME_TIME); start_mem(0); scan_set_priority(&S, &(struct scan_target){ 147000000, 5 });
    K[nk++] = (struct car){ 146520000, 0, 100000 };     /* held on memory 0 when the check comes */
    run(1010, 4210);
    CHECK(ne == 2 && E[0].t == 4000 && E[1].t == 4150 && E[1].mem == 0 && last.phase == SCAN_HOLD);
    run(4220, 6080);
    CHECK(ne == 2);
    run(6090, 6090);                                    /* the 5 s still counts from 1090 */
    CHECK(ne == 3 && E[2].t == 6090 && E[2].mem == 2);
}

/* review-251 F2: the priority channel's own number while the scan is on it, and after a PTT stop there */
static void t_prio_mem(void)
{
    const struct scan_target p = { 145000000, 5 };
    reset(SCAN_RESUME_CARRIER); start_mem(0); scan_set_priority(&S, &p); scan_set_priority_mem(&S, 7);
    K[nk++] = (struct car){ p.hz, 0, 9000 };            /* a signal on the priority channel: held there */
    run(1010, 4500);
    CHECK(last.active && last.on_prio && last.mem == 7 && last.hz == p.hz);
    int n0 = -1;
    for (int i = 0; i < ne; i++) if (E[i].prio) { n0 = i; break; }
    CHECK(n0 >= 0 && E[n0].mem == 7);
    CHECK(last.phase == SCAN_HOLD || last.phase == SCAN_HANG);
    const struct scan_out o = step(4510, true, 0);      /* PTT: stays there, that channel named */
    CHECK(!o.active && o.stop == SCAN_STOP_PTT && o.hz == p.hz && o.mem == 7 && !o.on_prio);
    reset(SCAN_RESUME_CARRIER); start_mem(0); scan_set_priority(&S, &p);   /* no number: none, as before */
    K[nk++] = (struct car){ p.hz, 0, 9000 };
    run(1010, 4500);
    CHECK(last.on_prio && last.mem == SCAN_NO_MEM);
}

/* world-scan: a built-in list's channels, numbered from its first address: the scan stays in it, both ways round, asks for
 * and gives each by its address; the priority channel keeps its own number, one of the user's, in a look and at a stop */
#define LIST 0x8500u
static unsigned outside;
static bool list_fn(void *ctx, uint16_t i, struct scan_target *t)
{
    if (i < LIST || i >= LIST + 6u) { outside++; return false; }
    return mem_fn(ctx, (uint16_t)(i - LIST), t);
}
static void start_list(uint16_t from) { CHECK(scan_start_memory(&S, &C, list_fn, (void *)MEMS, LIST, 6, from, 1000) == 0); tuned = S.cur.hz; }
static void t_list(void)
{
    const struct scan_target p = { 145000000, 5 };
    outside = 0;
    reset(SCAN_RESUME_CARRIER); start_list(LIST + 2u);
    CHECK(S.cur.hz == 147000000);
    run(1010, 1240);
    CHECK(ne == 4 && E[0].mem == LIST + 4u && E[1].mem == LIST && E[2].mem == LIST + 2u && E[3].mem == LIST + 4u);   /* round its end */
    reset(SCAN_RESUME_CARRIER); start_list(LIST + 3u); CHECK(S.cur.hz == 446000000);   /* on one passed over: the next */
    reset(SCAN_RESUME_CARRIER); start_list(LIST);
    step(1010, false, SCAN_KEY_DOWN); step(1020, false, SCAN_KEY_DOWN);
    CHECK(ne == 2 && E[0].mem == LIST + 4u && E[1].mem == LIST + 2u);
    struct scan_out o = step(1030, false, SCAN_KEY_STOP);
    CHECK(!o.active && o.mem == LIST + 2u && o.hz == 147000000);
    /* a look: the user's channel 7 by its number, then the list again; PTT in the look: the list's channel */
    reset(SCAN_RESUME_CARRIER); start_list(LIST); scan_set_priority(&S, &p); scan_set_priority_mem(&S, 7);
    run(1010, 4060);
    int n0 = -1;
    for (int i = 0; i < ne; i++) if (E[i].prio) { n0 = i; break; }
    CHECK(n0 > 0 && E[n0].mem == 7 && E[n0].hz == p.hz && last.on_prio);
    const uint16_t before = E[n0 - 1].mem;
    o = step(4070, true, 0);
    CHECK(!o.active && o.retune && before >= LIST && o.mem == before);
    reset(SCAN_RESUME_CARRIER); start_list(LIST); scan_set_priority(&S, &p); scan_set_priority_mem(&S, 7);
    run(1010, 4300);
    for (int i = 0; i < ne; i++) CHECK(E[i].prio ? E[i].mem == 7 : E[i].mem >= LIST && E[i].mem < LIST + 6u);
    CHECK(!last.on_prio);
    /* heard on the priority channel: a stop leaves the radio on the user's 7 */
    reset(SCAN_RESUME_CARRIER); start_list(LIST); scan_set_priority(&S, &p); scan_set_priority_mem(&S, 7);
    K[nk++] = (struct car){ p.hz, 0, 9000 };
    run(1010, 4500);
    CHECK(last.on_prio && last.mem == 7);
    o = step(4510, true, 0);
    CHECK(!o.active && o.mem == 7 && o.hz == p.hz);
    o = step(4520, false, 0); CHECK(o.mem == 7);
    CHECK(outside == 0);
    CHECK(scan_start_memory(&S, &C, list_fn, (void *)MEMS, LIST, 0, LIST, 1000) == -1 && S.stop == SCAN_STOP_EMPTY);   /* a list this version lacks */
}

static void t_ptt_keys(void)
{
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    run(1010, 1030);
    struct scan_out o = step(1040, true, 0);
    CHECK(!o.active && o.stop == SCAN_STOP_PTT && !o.retune && o.hz == LO);
    run(1050, 5000);
    CHECK(ne == 0 && !last.active);
    const struct scan_target p = { 146520000, 5 };
    reset(SCAN_RESUME_CARRIER); start_band(LO); scan_set_priority(&S, &p);
    run(1010, 4000);
    o = step(4020, true, 0);                             /* PTT in a priority dwell: back to the operator's channel */
    CHECK(!o.active && o.retune && o.hz != p.hz && o.stop == SCAN_STOP_PTT);
    reset(SCAN_RESUME_CARRIER); start_band(LO);
    o = step(1010, false, SCAN_KEY_STOP);
    CHECK(!o.active && o.stop == SCAN_STOP_KEY);
    reset(SCAN_RESUME_CARRIER); start_band(LO);         /* up while held: skip the signal */
    K[nk++] = (struct car){ LO, 0, 100000 };
    run(1010, 2000);
    step(2010, false, SCAN_KEY_UP);
    CHECK(ne == 1 && E[0].hz == LO + 12500);
    reset(SCAN_RESUME_CARRIER); start_band(LO);         /* the clock wrapping */
    CHECK(scan_start_band(&S, &C, LO, HI, 12500, 5, LO, 0xFFFFFFF0u) == 0);
    step(0xFFFFFFF0u + 30, false, 0);
    CHECK(ne == 0);
    step(0xFFFFFFF0u + 60, false, 0);
    CHECK(ne == 1);
}

int main(void)
{
    t_defaults(); t_memory(); t_band(); t_settle_flicker(); t_resume(); t_priority(); t_prio_mem(); t_list(); t_ptt_keys();
    printf("scan: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
