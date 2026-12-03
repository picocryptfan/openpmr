/* test_arqx: Crypt (cryptdata version 3, chunk by chunk and through the ARQ),
 * the ID timer and the busy hook. */
#include "arq_crypt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static struct cryptdata_keys keys, other, forged;
/* the TRNG: xorshift, or a fault (1), or stuck on one value (2) */
static int rng_mode;
static uint32_t rng_x = 0x9E3779B9u;
static int rd32(void *ctx, uint32_t *out)
{
    (void)ctx;
    if (rng_mode == 1) return -1;
    if (rng_mode == 0) { rng_x ^= rng_x << 13; rng_x ^= rng_x >> 17; rng_x ^= rng_x << 5; }
    *out = rng_x;
    return 0;
}
static struct cryptdata_tx tx = { { rd32, NULL }, { 0 }, 0 };
static uint64_t hdr_session(const uint8_t *h) { uint64_t s = 0; for (int i = 3; i < 11; i++) s = s << 8 | h[i]; return s; }
static uint8_t pt[4096], sealed[CRYPTDATA_V3_SEALED(4096)], back[4096];

static void v3(void)
{
    uint8_t m1[32], m2[32], hdr[CRYPTDATA_HDR], tmp[sizeof sealed];
    uint16_t id = 0;
    for (int i = 0; i < 32; i++) { m1[i] = (uint8_t)(i + 1); m2[i] = (uint8_t)(200 - i); }
    memset(&keys, 0, sizeof keys); memset(&other, 0, sizeof other);
    cryptdata_key_set(&keys.k[1], 1, m1);
    cryptdata_key_set(&other.k[1], 1, m2);
    forged = keys; forged.k[1].key[0] ^= 1;                     /* the key id right, the key wrong */
    for (unsigned i = 0; i < sizeof pt; i++) pt[i] = (uint8_t)(i * 13 + 1);
    static const size_t lens[] = { 0, 1, 1024, 1025, 3000, 4096 };
    for (unsigned j = 0; j < 6; j++) {
        size_t n = lens[j];
        long s = cryptdata_v3_seal(sealed, sizeof sealed, &keys.k[1], 0x0102030405060708ull, "ve1aaa", "VE1BBB", pt, n);
        cryptdata_v3_header(hdr, &keys.k[1], 0x0102030405060708ull);
        CHECK(s == (long)CRYPTDATA_V3_SEALED(n));
        CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "ve1bbb", sealed, (size_t)s, &id) == (long)n &&
              !memcmp(back, pt, n));
    }
    CHECK((hdr[0] >> 4) == 3 && (hdr[0] & 15) == 1 && (hdr[1] << 8 | hdr[2]) == keys.k[1].id && hdr[3] == 1 && hdr[10] == 8);
    long s = cryptdata_v3_seal(sealed, sizeof sealed, &keys.k[1], 99, "VE1AAA", "VE1BBB", pt, 3000);
    cryptdata_v3_header(hdr, &keys.k[1], 99);
    CHECK(s == 3000 + 3 * 16);
    CHECK(cryptdata_v3_open(back, sizeof back, &other, hdr, "VE1AAA", "VE1BBB", sealed, (size_t)s, &id) == CD_ERR_KEY &&
          id == keys.k[1].id);
    CHECK(cryptdata_v3_open(back, sizeof back, &forged, hdr, "VE1AAA", "VE1BBB", sealed, (size_t)s, &id) == CD_ERR_AUTH);
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1BBB", sealed, 2 * 1040, &id) == CD_ERR_AUTH);  /* cut */
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1BBB", sealed, (size_t)s - 1, &id) == CD_ERR_AUTH);
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1CCC", sealed, (size_t)s, &id) == CD_ERR_AUTH);
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1BBB", "VE1AAA", sealed, (size_t)s, &id) == CD_ERR_AUTH);
    memcpy(tmp, sealed, (size_t)s);                                 /* chunks 0 and 1 swapped */
    memcpy(tmp, sealed + 1040, 1040); memcpy(tmp + 1040, sealed, 1040);
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1BBB", tmp, (size_t)s, &id) == CD_ERR_AUTH);
    hdr[10] ^= 1;                                                   /* another session */
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1BBB", sealed, (size_t)s, &id) == CD_ERR_AUTH);
    hdr[10] ^= 1; hdr[0] = (uint8_t)(2u << 4 | 1u);
    CHECK(cryptdata_v3_open(back, sizeof back, &keys, hdr, "VE1AAA", "VE1BBB", sealed, (size_t)s, &id) == CD_ERR_ARG);
    CHECK(cryptdata_v3_open(back, 2999, &keys, sealed, "VE1AAA", "VE1BBB", sealed, (size_t)s, &id) != 3000);
    CHECK(cryptdata_v3_seal(sealed, 3047, &keys.k[1], 99, "VE1AAA", "VE1BBB", pt, 3000) == CD_ERR_LEN);
    struct cryptdata_key none; memset(&none, 0, sizeof none);
    CHECK(cryptdata_v3_seal(sealed, sizeof sealed, &none, 99, "VE1AAA", "VE1BBB", pt, 3000) == CD_ERR_KEY);
}

/* two stations, a channel losing loss % of frames, half duplex */
static struct arq st[2];
static uint8_t buf[2][8192], map[2][8192 / ARQ_UNIT / 8 + 2], tmap[2][ARQ_MAP_BYTES(8192)];
struct ev { uint32_t at; int to; enum arq_mode m; uint16_t len; uint8_t b[ARQ_FRAME_MAX]; };
static struct ev q[32];
static int nq;
static uint32_t keyed_to[2], rng = 7;
static uint32_t ids_at[2][64], nids[2];

static void init(uint32_t id_ms)
{
    struct arq_cfg c;
    for (int s = 0; s < 2; s++) {
        arq_cfg_default(&c, s ? "VE1BBB" : "VE1AAA");
        c.rx_buf = buf[s]; c.rx_cap = sizeof buf[s]; c.rx_map = map[s]; c.tx_map = tmap[s]; c.tx_cap = sizeof buf[s]; c.seed = 3 + (uint32_t)s; c.id_ms = id_ms;
        strcpy(c.grid, s ? "FN74" : "FN84");
        arq_init(&st[s], &c);
        keyed_to[s] = 0; nids[s] = 0;
    }
    nq = 0;
}

/* review-29 F6: the start of each station's last over carrying its call, and
 * the longest any over of its ran past it (from 0 at init) */
static uint32_t call_at[2], call_gap[2];
static int drop_mid, feed_busy;  /* a burst's second frame lost; each station's busy hook on while the other is keyed */
static unsigned collisions;      /* a station keyed while the other was */
static unsigned drop_type, drop_left;   /* the next drop_left frames of that type lost */
static void run(uint32_t *t, uint32_t cap, unsigned loss, uint32_t evs[2])
{
    struct arq_over o;
    uint32_t next, t0 = *t;
    for (; *t - t0 < cap; *t += 50) {
        for (int i = 0; i < nq; i++)
            if ((int32_t)(*t - q[i].at) >= 0) {
                struct ev e = q[i];
                q[i--] = q[--nq];
                if (feed_busy && (int32_t)(*t - keyed_to[e.to]) < 0) continue;     /* half duplex: deaf while keyed */
                arq_rx(&st[e.to], *t, e.m, e.b, e.len, 24);
            }
        if (feed_busy) for (int s = 0; s < 2; s++) arq_busy(&st[s], *t, (int32_t)(*t - keyed_to[!s]) < 0);
        for (int s = 0; s < 2; s++) {
            if ((int32_t)(*t - keyed_to[s]) < 0) continue;
            if (arq_poll(&st[s], *t, &o, &next)) {
                keyed_to[s] = *t + arq_air_ms(o.mode, o.n);
                unsigned ty = o.frame[0][0] >> 4;
                if (ty == ARQ_OPEN || ty == ARQ_OPEN_ACK || ty == ARQ_CLOSE || ty == ARQ_CLOSE_ACK || ty == ARQ_ID) call_at[s] = *t;
                else if (call_at[s] && keyed_to[s] - call_at[s] > call_gap[s]) call_gap[s] = keyed_to[s] - call_at[s];
                if ((o.frame[0][0] >> 4) == ARQ_ID && nids[s] < 64) {
                    struct arq_frame f;
                    CHECK(arq_decode(&f, o.frame[0], o.len[0]) == 0 && !strcmp(f.call, st[s].c.call) &&
                          !strcmp(f.grid, st[s].c.grid));            /* the call in clear */
                    ids_at[s][nids[s]++] = *t;
                }
                for (unsigned k = 0; k < o.n && nq < 32; k++) {
                    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                    if (rng % 100 < loss || (drop_mid && o.n >= 3 && k == 1)) continue;
                    if (drop_left && (o.frame[k][0] >> 4) == drop_type) { drop_left--; continue; }
                    struct ev *e = &q[nq++];
                    e->at = *t + arq_air_ms(o.mode, k + 1) + 100;
                    e->to = !s; e->m = o.mode; e->len = o.len[k];
                    memcpy(e->b, o.frame[k], o.len[k]);
                }
            }
            evs[s] |= arq_events(&st[s]);
        }
        if (st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE && !nq && !st[0].reply && !st[1].reply) break;
    }
}

/* a sealed 4 KB message through the ARQ, B busy all along (ACKs inside a turn don't wait) */
static void sealed_arq(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    uint16_t kid = 0;
    init(600000);
    CHECK(arq_queue_sealed(&st[0], ARQ_FILE, 9, "s.bin", NULL, &tx, "VE1BBB", pt, 4096, sealed, sizeof sealed) == -1);
    struct cryptdata_key none; memset(&none, 0, sizeof none);
    CHECK(arq_queue_sealed(&st[0], ARQ_FILE, 9, "s.bin", &none, &tx, "VE1BBB", pt, 4096, sealed, sizeof sealed) == -1);
    CHECK(!st[0].queued);                                           /* no key: nothing goes, not even clear */
    CHECK(arq_queue_sealed(&st[0], ARQ_FILE, 9, "s.bin", &keys.k[1], &tx, "VE1BBB", pt, 4096, sealed,
                           sizeof sealed) == 0);
    arq_busy(&st[1], t, 1);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&t, 3600000, 10, evs);
    CHECK(evs[1] & ARQ_EV_RECEIVED && st[1].rx_desc.sealed && st[1].rx_desc.length == CRYPTDATA_V3_SEALED(4096));
    CHECK(memcmp(buf[1], pt, 64) != 0);                             /* on air sealed */
    CHECK(arq_open_sealed(&st[1], NULL, &other, back, sizeof back, &kid) == CD_ERR_KEY && kid == keys.k[1].id);
    CHECK(arq_open_sealed(&st[1], NULL, &forged, back, sizeof back, &kid) == CD_ERR_AUTH);
    CHECK(st[1].s.sealed_nokey == 1 && st[1].s.sealed_bad == 1);
    CHECK(arq_open_sealed(&st[1], NULL, &keys, back, sizeof back, &kid) == 4096 && !memcmp(back, pt, 4096));
    CHECK(arq_open_sealed(&st[0], NULL, &keys, back, sizeof back, &kid) == CD_ERR_ARG);   /* nothing received */
}

/* review-29 F9: a held message the app has handed over goes before a whole
 * one waiting for its key, and arq_open_sealed opens a held slot */
static uint8_t hbuf[2][8192], hmap[2][ARQ_MAP_BYTES(8192)];
static struct arq_held held[2];
static void held_sealed(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    uint16_t kid = 0;
    init(600000);
    struct arq_cfg c = st[1].c;
    memset(held, 0, sizeof held);
    for (int i = 0; i < 2; i++) { held[i].buf = hbuf[i]; held[i].map = hmap[i]; }
    c.store = held; c.store_n = 2;
    CHECK(arq_init(&st[1], &c) == 0);
    CHECK(arq_queue_sealed(&st[0], ARQ_FILE, 9, "s.bin", &keys.k[1], &tx, "VE1BBB", pt, 4096, sealed, sizeof sealed) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&t, 3600000, 0, evs);
    struct arq_held *waiting = st[1].rx_slot;
    CHECK(evs[1] & ARQ_EV_RECEIVED && waiting && st[1].rx_desc.sealed);
    CHECK(arq_open_sealed(&st[1], NULL, &other, back, sizeof back, &kid) == CD_ERR_KEY);   /* sealed, key N: kept */
    for (uint32_t id = 10; id <= 11; id++) {                       /* two plain ones, each handed over */
        evs[0] = evs[1] = 0;
        t += 60000;
        CHECK(arq_queue(&st[0], ARQ_CHAT, id, NULL, pt, 1000) == 0);
        CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
        run(&t, 3600000, 0, evs);
        CHECK(evs[1] & ARQ_EV_RECEIVED && st[1].rx_slot != waiting && st[1].rx_desc.id == id && !memcmp(st[1].rx_buf, pt, 1000));
        if (st[1].rx_slot) st[1].rx_slot->handed = 1;
    }
    CHECK(waiting->used && waiting->done && waiting->desc.id == 9 && st[1].s.store_evicted == 0);
    CHECK(arq_open_sealed(&st[1], waiting, &keys, back, sizeof back, &kid) == 4096 && !memcmp(back, pt, 4096));
    CHECK(arq_open_sealed(&st[1], &held[waiting == held ? 1 : 0], &keys, back, sizeof back, &kid) == CD_ERR_ARG);   /* plain */
}

/* review-29 F12: a message past the receiver's room: CLOSE_ACK "refused", and
 * the sender reports refused and drops it */
/* data-busy-2: a burst's middle frame lost; the receiver's ACK waits while the
 * channel is busy with the rest of the burst, not keying over its last frame */
static void mid_lost(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(600000);
    drop_mid = feed_busy = 1;
    collisions = 0;
    for (unsigned i = 0; i < 4096; i++) pt[i] = (uint8_t)(i * 13 + 5);
    CHECK(arq_queue(&st[0], ARQ_FILE, 13, "mid.bin", pt, 4096) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t t0 = t;
    run(&t, 3600000, 0, evs);
    drop_mid = feed_busy = 0;
    CHECK((evs[0] & ARQ_EV_SENT) && (evs[1] & ARQ_EV_RECEIVED) && !memcmp(buf[1], pt, 4096));
    CHECK(collisions == 0);
    printf("test_arqx: middle frames lost: %s after %.1f s, %u frames, %u retries, %u collisions\n", evs[1] & ARQ_EV_RECEIVED ? "whole" : "NOT whole",
           (t - t0) / 1e3, st[0].s.tx_frames, st[0].s.retries, collisions);
}

/* data-busy-2: the refusal lost, the sender repeats the DATA; the idle receiver
 * answers it with the refusal again, so both ends end refused, not lost */
static void refused_lost(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(600000);
    struct arq_cfg c = st[1].c;
    c.rx_cap = 1024;
    CHECK(arq_init(&st[1], &c) == 0);
    drop_type = ARQ_CLOSE_ACK; drop_left = 1;
    CHECK(arq_queue(&st[0], ARQ_FILE, 14, "big.bin", pt, 4096) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t t0 = t;
    run(&t, 3600000, 0, evs);
    CHECK(drop_left == 0);
    drop_left = 0;
    CHECK(st[1].end == ARQ_END_REFUSED && !(evs[1] & ARQ_EV_RECEIVED));
    CHECK(st[0].end == ARQ_END_REFUSED && !st[0].queued && !(evs[0] & ARQ_EV_SENT));
    printf("test_arqx: refusal lost once: ends %d %d after %.1f s, %u frames sent\n", st[0].end, st[1].end, (t - t0) / 1e3, st[0].s.tx_frames);
}

static void refused(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(600000);
    struct arq_cfg c = st[1].c;
    c.rx_cap = 1024;
    CHECK(arq_init(&st[1], &c) == 0);
    CHECK(arq_queue(&st[0], ARQ_FILE, 12, "big.bin", pt, 4096) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t t0 = t;
    run(&t, 3600000, 0, evs);
    CHECK(st[1].end == ARQ_END_REFUSED && !(evs[1] & ARQ_EV_RECEIVED));
    CHECK(st[0].end == ARQ_END_REFUSED && !st[0].queued && !(evs[0] & ARQ_EV_SENT));
    CHECK(t - t0 < 120000);
    printf("test_arqx: refused after %.1f s, %u frames sent\n", (t - t0) / 1e3, st[0].s.tx_frames);
}

/* review-29 F1: every sealed message draws its own session, so a re-seal of an
 * edited message never reuses a keystream; a TRNG fault or a stuck TRNG refuses */
static void sessions(void)
{
    static uint8_t w1[CRYPTDATA_V3_SEALED(100)], w2[CRYPTDATA_V3_SEALED(100)], w3[CRYPTDATA_V3_SEALED(100)];
    uint8_t p1[100], p2[100];
    struct arq_sealer s, s2;
    memset(p1, 'A', sizeof p1); memset(p2, 'B', sizeof p2);
    init(600000);
    CHECK(arq_queue_sealed(&st[0], ARQ_CHAT, 1, NULL, &keys.k[1], &tx, "VE1BBB", p1, 100, w1, sizeof w1) == 0);
    arq_init(&st[0], &st[0].c);
    CHECK(arq_queue_sealed(&st[0], ARQ_CHAT, 1, NULL, &keys.k[1], &tx, "VE1BBB", p2, 100, w2, sizeof w2) == 0);
    int reuse = 1;
    for (int i = 0; i < 100; i++) if ((w1[i] ^ w2[i]) != (p1[i] ^ p2[i])) reuse = 0;
    CHECK(!reuse);
    arq_init(&st[0], &st[0].c);
    CHECK(arq_seal_begin(&s, &st[0], &keys.k[1], &tx, "VE1BBB", w3, sizeof w3) == 0);
    CHECK(arq_seal_begin(&s2, &st[0], &keys.k[1], &tx, "VE1BBB", w3, sizeof w3) == 0);
    CHECK(hdr_session(s.hdr) != hdr_session(s2.hdr));
    rng_mode = 1;                                                   /* a TRNG fault: refused */
    CHECK(arq_queue_sealed(&st[0], ARQ_CHAT, 1, NULL, &keys.k[1], &tx, "VE1BBB", p1, 100, w1, sizeof w1) == -1);
    CHECK(!st[0].queued && arq_seal_begin(&s, &st[0], &keys.k[1], &tx, "VE1BBB", w3, sizeof w3) == -1);
    rng_mode = 2;                                                   /* stuck: the second draw repeats */
    CHECK(arq_queue_sealed(&st[0], ARQ_CHAT, 1, NULL, &keys.k[1], &tx, "VE1BBB", p1, 100, w1, sizeof w1) == 0);
    arq_init(&st[0], &st[0].c);
    CHECK(arq_queue_sealed(&st[0], ARQ_CHAT, 1, NULL, &keys.k[1], &tx, "VE1BBB", p2, 100, w2, sizeof w2) == -1);
    rng_mode = 0;
}

/* the ID timer: every id_ms within a session, each station at its next over */
/* Streamed chunk by chunk as the app sends it: the same bytes as sealed whole,
 * and the same message at the far end. */
static void streamed(void)
{
    static uint8_t w1[CRYPTDATA_V3_SEALED(4096)], w2[CRYPTDATA_V3_SEALED(4096)], back[4096];
    static const uint32_t lens[] = { 0, 1, 1024, 2048, 2500, 4096 };
    struct arq_sealer s;
    init(600000);
    for (unsigned i = 0; i < sizeof lens / sizeof lens[0]; i++) {
        uint32_t len = lens[i];
        CHECK(arq_seal_begin(&s, &st[0], &keys.k[1], &tx, "VE1BBB", w2, sizeof w2) == 0);
        long whole = cryptdata_v3_seal(w1, sizeof w1, &keys.k[1], hdr_session(s.hdr), "VE1AAA", "VE1BBB", pt, len);
        for (uint32_t off = 0, step = 1; off < len; off += step, step = step * 3 + 100)
            CHECK(arq_seal_feed(&s, pt + off, step < len - off ? step : len - off) == 0);
        CHECK(s.fill <= CRYPTDATA_V3_CHUNK);                       /* one chunk of plaintext at most */
        CHECK(arq_queue_streamed(&st[0], &s, ARQ_FILE, 20 + i, NULL) == 0);
        CHECK(whole == (long)CRYPTDATA_V3_SEALED(len) && (long)s.out == whole && !memcmp(w1, w2, (size_t)whole));
        arq_init(&st[0], &st[0].c);
    }
    struct cryptdata_key none; memset(&none, 0, sizeof none);
    CHECK(arq_seal_begin(&s, &st[0], &none, &tx, "VE1BBB", w2, sizeof w2) == -1);    /* no key */
    CHECK(arq_seal_begin(&s, &st[0], &keys.k[1], &tx, "VE1BBB", w2, 100) == 0);
    CHECK(arq_seal_feed(&s, pt, 1024) == 0 && arq_seal_feed(&s, pt, 1) == -1);     /* work too short */
    int held = 0;                                                   /* review-29 F8: nothing plain left */
    for (unsigned i = 0; i < sizeof s.pt; i++) held += s.pt[i] != 0;
    CHECK(held == 0 && !s.k && arq_seal_feed(&s, pt, 1) == -1);
    uint32_t t = 10000, evs[2] = { 0, 0 };
    uint16_t kid = 0;
    CHECK(arq_seal_begin(&s, &st[0], &keys.k[1], &tx, "VE1BBB", w2, sizeof w2) == 0);
    for (uint32_t off = 0; off < 3000; off += 600) CHECK(arq_seal_feed(&s, pt + off, 600) == 0);
    CHECK(arq_queue_streamed(&st[0], &s, ARQ_FILE, 30, "s.bin") == 0);
    struct arq_sealer s3;                                           /* review-29 F12: one queued already */
    CHECK(arq_seal_begin(&s3, &st[0], &keys.k[1], &tx, "VE1BBB", w1, sizeof w1) == -1);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    run(&t, 3600000, 10, evs);
    CHECK(evs[1] & ARQ_EV_RECEIVED);
    CHECK(arq_open_sealed(&st[1], NULL, &keys, back, sizeof back, &kid) == 3000 && !memcmp(back, pt, 3000));
}

static void id_timer(void)
{
    uint32_t t = 10000, evs[2] = { 0, 0 };
    init(30000);
    CHECK(arq_queue(&st[0], ARQ_FILE, 1, NULL, pt, 4096) == 0);
    arq_busy(&st[0], 0, 1);                                         /* A starts at step 0: slow */
    arq_busy(&st[0], 1, 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    st[1].c.steps = 1;                                              /* B takes step 0 only: a long session */
    call_at[0] = call_at[1] = call_gap[0] = call_gap[1] = 0;
    run(&t, 3600000, 0, evs);
    CHECK(call_gap[0] <= 30000 && call_gap[1] <= 30000);           /* never an over past the ID interval */
    uint32_t took = t - 10000;
    CHECK(evs[1] & ARQ_EV_RECEIVED && !memcmp(buf[1], pt, 4096));
    for (int s = 0; s < 2; s++) {
        /* review-29 F6: the ID goes before an over that would end past the interval, so up to one over early */
        uint32_t early = st[s].c.over_max_ms;
        CHECK(nids[s] >= took / 30000 / 2 && nids[s] <= took / (30000 - early) + 1);
        CHECK(nids[s] == st[s].s.ids && st[!s].s.ids_heard == st[s].s.ids);
        for (unsigned i = 1; i < nids[s]; i++) CHECK(ids_at[s][i] - ids_at[s][i - 1] >= 30000 - early);
        if (nids[s]) CHECK(ids_at[s][0] - 10000 >= 30000 - early);
    }
    printf("ID: %.1f min session, %u IDs from A, %u from B\n", took / 60e3, (unsigned)nids[0], (unsigned)nids[1]);
}

/* the busy hook: wait while busy, listen 3 s once clear, give up after 10 tries, then the operator's press */
static void busy(void)
{
    struct arq_over o;
    uint32_t t = 10000, next, sent_at = 0;
    init(600000);
    arq_busy(&st[0], t, 1);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    for (; t < 20000; t += 50) if (arq_poll(&st[0], t, &o, &next)) break;
    CHECK(t >= 20000 && st[0].s.busy_waits >= 1 && st[0].s.busy_waits <= 6);       /* 2-8 s each */
    arq_busy(&st[0], t, 0);
    uint32_t clear = t;
    for (; t < 40000; t += 50) if (arq_poll(&st[0], t, &o, &next)) { sent_at = t; break; }
    CHECK(sent_at >= clear + 3000 && (o.frame[0][0] >> 4) == ARQ_OPEN);
    init(600000);
    t = 10000;
    arq_busy(&st[0], t, 1);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    uint32_t ev = 0;
    for (; t < 200000 && !(ev & ARQ_EV_BUSY); t += 50) {
        CHECK(!arq_poll(&st[0], t, &o, &next));
        ev |= arq_events(&st[0]);
    }
    CHECK(ev & ARQ_EV_BUSY && st[0].s.busy_waits == 10 && t - 10000 >= 20000 && t - 10000 <= 81000);
    for (uint32_t u = t + 120000; t < u; t += 1000) CHECK(!arq_poll(&st[0], t, &o, &next));   /* held, no idle end */
    CHECK(st[0].st == ARQ_CALLING);
    arq_send_anyway(&st[0], t);
    CHECK(arq_poll(&st[0], t, &o, &next) && (o.frame[0][0] >> 4) == ARQ_OPEN);
}

int main(void)
{
    v3();
    sessions();
    sealed_arq();
    held_sealed();
    mid_lost();
    refused_lost();
    refused();
    streamed();
    id_timer();
    busy();
    printf("test_arqx: %d of %d checks failed\n", fails, checks);
    return fails != 0;
}
