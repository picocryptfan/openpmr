/* test_arqsim: two ARQ stations on a simulated channel. No modem: frames go
 * as bytes, each over taking its air time from arq_air_ms (codec2's frame
 * lengths). The channel, from a seeded generator, drops frames (a chance per
 * frame and direction, and any frame under its mode's floor at the channel's
 * SNR), delays them (LDPC, 0-2.8 s), corrupts some (a header byte: a frame
 * codec2's CRC16 would pass but our checks refuse), and is half duplex: a
 * station keying doesn't hear, and overs that overlap are both lost. */
#include "arq.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

struct chan {
    uint32_t rng;
    unsigned loss[2];               /* % a frame, to station 0 and to station 1 */
    unsigned corrupt;               /* % a frame */
    uint32_t delay_max;             /* ms */
    uint32_t cut_from, cut_to;      /* nothing passes */
    uint32_t fade_from, fade_to;    /* SNR fade_db inside, snr_db outside */
    int snr_db, fade_db;
    uint32_t stop_units;            /* stop when station 1 holds this many units (0: run on) */
    uint32_t stop_id;               /* ... of this message id (0: any) */
};
struct ev { uint32_t at, start, end; int to; enum arq_mode m; uint16_t len; int8_t snr; uint8_t b[ARQ_FRAME_MAX]; };
static struct ev q[256];
static int nq;
static uint32_t tx_from[2][2], tx_to[2][2];     /* each station's last two overs */

static int trace;
static uint32_t rnd(struct chan *c) { c->rng ^= c->rng << 13; c->rng ^= c->rng >> 17; c->rng ^= c->rng << 5; return c->rng; }

static int keyed(int s, uint32_t a, uint32_t b)
{
    for (int i = 0; i < 2; i++)
        if ((int32_t)(b - tx_from[s][i]) > 0 && (int32_t)(tx_to[s][i] - a) > 0) return 1;
    return 0;
}

static struct arq st[2];
static uint8_t buf[2][16384], map[2][16384 / ARQ_UNIT / 8 + 2], tmap[2][ARQ_MAP_BYTES(16384)];

static void init(uint32_t seed)
{
    struct arq_cfg c;
    arq_cfg_default(&c, "VE1AAA"); c.rx_buf = buf[0]; c.rx_cap = sizeof buf[0]; c.rx_map = map[0]; c.tx_map = tmap[0]; c.tx_cap = sizeof buf[0]; c.seed = seed;
    strcpy(c.grid, "FN84");
    arq_init(&st[0], &c);
    arq_cfg_default(&c, "VE1BBB"); c.rx_buf = buf[1]; c.rx_cap = sizeof buf[1]; c.rx_map = map[1]; c.tx_map = tmap[1]; c.tx_cap = sizeof buf[1]; c.seed = seed * 7 + 1;
    arq_init(&st[1], &c);
    nq = 0;
    memset(tx_from, 0, sizeof tx_from);
    memset(tx_to, 0, sizeof tx_to);
}

/* runs until both stations are idle with nothing on air, the stop condition, or the cap */
static uint32_t run(struct chan *c, uint32_t *t, uint32_t cap, uint32_t evs[2])
{
    struct arq_over o;
    uint32_t next, t0 = *t;
    for (; *t - t0 < cap; *t += 50) {
        for (int i = 0; i < nq; i++)
            if ((int32_t)(*t - q[i].at) >= 0) {
                struct ev e = q[i];
                q[i--] = q[--nq];
                if (!keyed(e.to, e.start, e.end)) arq_rx(&st[e.to], *t, e.m, e.b, e.len, e.snr);
            }
        for (int s = 0; s < 2; s++) {
            if ((int32_t)(*t - tx_to[s][1]) < 0) continue;              /* still keyed */
            if (arq_poll(&st[s], *t, &o, &next)) {
                uint32_t air = arq_air_ms(o.mode, o.n);
                if (trace) printf("%7.2f %c type %u n %u mode %d seq %u air %.2f\n", *t / 1e3, 'A' + s, o.frame[0][0] >> 4, o.n, (int)o.mode,
                                  (unsigned)(o.frame[0][2] << 8 | o.frame[0][3]), air / 1e3);
                tx_from[s][0] = tx_from[s][1]; tx_to[s][0] = tx_to[s][1];
                tx_from[s][1] = *t; tx_to[s][1] = *t + air;
                if (keyed(!s, *t, *t + air)) {                          /* a collision: both overs lost */
                    for (int i = 0; i < nq; i++) if (q[i].to == s) q[i].to = 2;
                    continue;
                }
                int in_fade = (int32_t)(*t - c->fade_from) >= 0 && (int32_t)(*t - c->fade_to) < 0;
                int snr = in_fade ? c->fade_db : c->snr_db;
                uint32_t last_at = *t;
                for (unsigned k = 0; k < o.n; k++) {
                    uint32_t end = *t + arq_air_ms(o.mode, k + 1);
                    if ((int32_t)(end - c->cut_from) >= 0 && (int32_t)(end - c->cut_to) < 0) continue;
                    if (snr < arq_mode_info(o.mode)->floor_db) continue;
                    if (rnd(c) % 100 < c->loss[!s]) continue;
                    if (nq >= 256) { CHECK(nq < 256); continue; }
                    struct ev *e = &q[nq++];
                    e->start = *t; e->end = end;
                    e->at = end + (c->delay_max && arq_mode_info(o.mode)->payload > ARQ_SIG_BYTES ? rnd(c) % (c->delay_max + 1)
                                                                              : rnd(c) % 301u);   /* LDPC: a data frame's */
                    if ((int32_t)(last_at - e->at) > 0) e->at = last_at;   /* decoded in order */
                    last_at = e->at;
                    e->to = !s; e->m = o.mode; e->len = o.len[k]; e->snr = (int8_t)(2 * snr);
                    memcpy(e->b, o.frame[k], o.len[k]);
                    if (rnd(c) % 100 < c->corrupt) e->b[rnd(c) % 2] ^= (uint8_t)(1u << (rnd(c) % 8));
                }
            }
            evs[s] |= arq_events(&st[s]);
        }
        for (int i = 0; i < nq; i++) if (q[i].to == 2) q[i--] = q[--nq];
        if (c->stop_units && st[1].rx_base >= c->stop_units && (!c->stop_id || st[1].rx_desc.id == c->stop_id)) break;
        if (st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE && !nq && !st[0].reply && !st[1].reply) break;
    }
    return *t - t0;
}

static uint8_t msg[2][12288];

static void fill(void)
{
    uint32_t x = 99;
    for (int m = 0; m < 2; m++)
        for (unsigned i = 0; i < sizeof msg[m]; i++) { x = x * 1103515245u + 12345u; msg[m][i] = (uint8_t)(x >> 16); }
}

static double secs(clock_t a) { return (double)(clock() - a) / CLOCKS_PER_SEC; }

/* 4 KB from A to B at a frame loss each way */
static void at_loss(unsigned loss, int expect_ok, uint32_t seed)
{
    clock_t pc = clock();
    struct chan c = { .rng = 1234 + loss + seed, .loss = { loss, loss }, .delay_max = 2800, .corrupt = loss ? 2 : 0, .snr_db = 12, .fade_db = 12 };
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(5 + loss + seed);
    CHECK(arq_queue(&st[0], ARQ_FILE, 7000 + loss, "notes.txt", msg[0], 4096) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t took = run(&c, &t, 4u * 3600u * 1000u, evs);
    CHECK(st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE);                       /* never a hang */
    if (expect_ok) {
        CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], msg[0], 4096));
        CHECK(st[0].end == ARQ_END_DONE);
        if (!loss) CHECK(st[0].s.retries == 0 && st[0].s.step_downs + st[1].s.step_downs == 0);
    } else {
        CHECK(!(evs[0] & ARQ_EV_SENT) && st[0].end == ARQ_END_LOST && st[0].queued);   /* stays in the outbox */
        CHECK(!(evs[1] & ARQ_EV_RECEIVED));
        if (!(evs[0] & ARQ_EV_OPENED)) { printf("loss %u %%: lost at the OPEN (seed %u)\n", loss, (unsigned)seed); return; }
    }
    CHECK(secs(pc) < 2.0);
    printf("loss %2u %%: %s, %u+%u frames, %.0f+%.0f s on air, %.1f min, %u retries, steps -%u +%u, %u dup units, %u bad (%.2f s PC)\n",
           loss, st[0].end == ARQ_END_DONE ? "whole" : st[0].end == ARQ_END_LOST ? "lost" : "other",
           (unsigned)st[0].s.tx_frames, (unsigned)st[1].s.tx_frames, st[0].s.tx_air_ms / 1e3, st[1].s.tx_air_ms / 1e3,
           took / 60e3, (unsigned)st[0].s.retries, (unsigned)(st[0].s.step_downs + st[1].s.step_downs),
           (unsigned)st[1].s.step_ups, (unsigned)st[1].s.dup_units, (unsigned)(st[0].s.rx_bad + st[1].s.rx_bad), secs(pc));
}

/* ACKs lost (B to A at 50 %): the sender repeats, the receiver drops the copies */
static void lost_acks(void)
{
    clock_t pc = clock();
    struct chan c = { .rng = 77, .loss = { 50, 0 }, .snr_db = 12, .fade_db = 12 };
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(3);
    CHECK(arq_queue(&st[0], ARQ_CHAT, 1, NULL, msg[0], 2000) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&c, &t, 3600000, evs);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], msg[0], 2000));
    CHECK(st[0].s.retries > 0 && st[1].s.dup_units > 0);
    CHECK(secs(pc) < 2.0);
}

/* a message cut mid-way: A ends lost, B at its idle timeout; A calls again and B resumes */
static void cut_and_resume(void)
{
    clock_t pc = clock();
    struct chan c = { .rng = 5, .snr_db = 12, .fade_db = 12 };
    uint32_t t = 10000, evs[2] = { 0, 0 }, total = ARQ_DESC_UNITS + 4096 / ARQ_UNIT + 1;
    init(9);
    CHECK(arq_queue(&st[0], ARQ_MAIL, 555, "mail", msg[0], 4096) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    c.stop_units = total / 2;
    run(&c, &t, 3600000, evs);
    uint32_t had = st[1].rx_base;
    CHECK(had >= total / 2 && had < total);
    c.stop_units = 0;
    c.cut_from = t; c.cut_to = t + 3600000;
    run(&c, &t, 3600000, evs);
    CHECK(st[0].end == ARQ_END_LOST && st[1].end == ARQ_END_IDLE && st[0].queued && !(evs[1] & ARQ_EV_RECEIVED));
    c.cut_to = t;
    uint32_t f0 = st[0].s.tx_frames, a0 = st[0].s.tx_air_ms;
    evs[0] = evs[1] = 0;
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&c, &t, 3600000, evs);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], msg[0], 4096));
    unsigned again = (unsigned)(st[0].s.tx_frames - f0);
    CHECK(again <= (total - had) / arq_step_units(2) + 6);                    /* only what was missing */
    CHECK(secs(pc) < 2.0);
    printf("cut at %u of %u units: resumed with %u frames, %.0f s on air\n", (unsigned)had, (unsigned)total, again,
           (st[0].s.tx_air_ms - a0) / 1e3);
}

/* Held messages: B keeps partials by sender and id in a store of 2; the
 * oldest partial goes when the store is full, after a message the app has
 * handed over. */
static struct arq_held slots[2];
static uint8_t sbuf[2][16384], smap[2][ARQ_MAP_BYTES(16384)];

static uint32_t held_total(uint32_t len) { return ARQ_DESC_UNITS + (len + ARQ_UNIT - 1) / ARQ_UNIT; }

static uint32_t cut_half(uint32_t id, const uint8_t *m, uint32_t len, uint32_t *t)
{
    struct chan c = { .rng = 5 + id, .snr_db = 12, .fade_db = 12 };
    uint32_t evs[2] = { 0, 0 };
    arq_init(&st[0], &st[0].c);                     /* A: a new message */
    CHECK(arq_queue(&st[0], ARQ_MAIL, id, NULL, m, len) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", *t) == 0);
    c.stop_units = held_total(len) / 2; c.stop_id = id;
    run(&c, t, 3600000, evs);
    uint32_t had = st[1].rx_base;
    c.stop_units = 0; c.cut_from = *t; c.cut_to = *t + 3600000;
    run(&c, t, 3600000, evs);
    CHECK(had >= held_total(len) / 2 && had < held_total(len));
    CHECK(st[0].end == ARQ_END_LOST && !(evs[1] & ARQ_EV_RECEIVED));
    return had;
}

static uint32_t resume(uint32_t id, const uint8_t *m, uint32_t len, uint32_t *t)
{
    struct chan c = { .rng = 77 + id, .snr_db = 12, .fade_db = 12 };
    uint32_t evs[2] = { 0, 0 };
    arq_init(&st[0], &st[0].c);
    CHECK(arq_queue(&st[0], ARQ_MAIL, id, NULL, m, len) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", *t) == 0);
    run(&c, t, 3600000, evs);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(st[1].rx_buf, m, len));
    if (st[1].rx_slot) st[1].rx_slot->handed = 1;  /* the app has taken it (review-29 F9) */
    return st[0].s.tx_frames;
}

static void held(void)
{
    clock_t pc = clock();
    uint32_t t = 10000, len = sizeof msg[0], k = arq_step_units(2);
    init(13);
    struct arq_cfg c = st[1].c;
    for (int i = 0; i < 2; i++) { slots[i].buf = sbuf[i]; slots[i].map = smap[i]; }
    c.store = slots; c.store_n = 2;
    arq_init(&st[1], &c);
    uint32_t had1 = cut_half(1, msg[0], len, &t);
    cut_half(2, msg[1], len, &t);
    uint32_t f1 = resume(1, msg[0], len, &t);       /* both held: 1 resumes past 2's partial */
    CHECK(f1 <= (held_total(len) - had1) / k + 6);
    uint32_t had3 = cut_half(3, msg[0], len, &t);   /* takes 1's slot: 1 is whole, handed over */
    CHECK(st[1].s.store_evicted == 0);
    cut_half(4, msg[1], len, &t);                   /* full: 2, the oldest, goes */
    CHECK(st[1].s.store_evicted == 1);
    uint32_t f3 = resume(3, msg[0], len, &t);
    CHECK(f3 <= (held_total(len) - had3) / k + 6);
    uint32_t f2 = resume(2, msg[1], len, &t);       /* evicted: from the start */
    CHECK(f2 >= held_total(len) / k);
    CHECK(st[1].s.store_evicted == 1);              /* 3 was handed over: its slot went, 4 stays */
    uint32_t f4 = resume(4, msg[1], len, &t);
    CHECK(f4 < f2);
    CHECK(secs(pc) < 5.0);
    printf("held: store of 2, 12 KB each: resumed with %u, %u and %u frames, the evicted one %u\n", f1, f3, f4, f2);
}

/* turns: B has data while it receives; A's CLOSE gives it the turn in the same session */
static void turns(void)
{
    clock_t pc = clock();
    struct chan c = { .rng = 31, .loss = { 10, 10 }, .delay_max = 1000, .snr_db = 6, .fade_db = 6 };
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(17);
    CHECK(arq_queue(&st[0], ARQ_CHAT, 1, NULL, msg[0], 300) == 0);
    CHECK(arq_queue(&st[1], ARQ_CHAT, 2, NULL, msg[1], 500) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&c, &t, 3600000, evs);
    CHECK(evs[0] & ARQ_EV_TURN && evs[1] & ARQ_EV_TURN);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], msg[0], 300));
    CHECK(evs[1] & ARQ_EV_SENT && evs[0] & ARQ_EV_RECEIVED && !memcmp(buf[0], msg[1], 500));
    CHECK(st[0].end == ARQ_END_DONE && st[1].end == ARQ_END_DONE && !strcmp(st[0].rx_from, "VE1BBB"));
    CHECK(secs(pc) < 2.0);
}

/* steps: up from the OPEN_ACK's SNR, down in a fade (DATAC1, DATAC3 and DATAC0 lost), up after */
static void steps(void)
{
    clock_t pc = clock();
    struct chan c = { .rng = 8, .snr_db = 12, .fade_db = -1, .fade_from = 40000, .fade_to = 200000 };
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(21);
    CHECK(arq_queue(&st[0], ARQ_FILE, 3, "big.bin", msg[0], sizeof msg[0]) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&c, &t, 4u * 3600000u, evs);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], msg[0], sizeof msg[0]));
    CHECK(st[0].s.step_downs + st[1].s.step_downs >= 2 && st[1].s.step_ups >= 1);
    CHECK(secs(pc) < 2.0);
    printf("fade: 12 KB in %.1f min, steps down %u, up %u\n", (t - 10000) / 60e3,
           (unsigned)(st[0].s.step_downs + st[1].s.step_downs), (unsigned)st[1].s.step_ups);
}

int main(int argc, char **argv)
{
    fill();
    if (argc > 1) { trace = 1; (void)argv; at_loss(0, 1, 0); return 0; }
    held();
    at_loss(0, 1, 0);
    at_loss(10, 1, 0);
    at_loss(30, 1, 0);
    for (uint32_t s = 0; s < 4; s++) at_loss(60, 0, s);
    lost_acks();
    cut_and_resume();
    turns();
    steps();
    printf("test_arqsim: %d of %d checks failed\n", fails, checks);
    return fails != 0;
}
