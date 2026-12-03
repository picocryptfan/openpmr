/* test_arq: the ARQ's frames (every type both ways, every bad frame refused)
 * and one session opened, carried and closed over a perfect channel. */
#include "arq.h"

#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static struct arq_frame fr(unsigned type)
{
    struct arq_frame f;
    memset(&f, 0, sizeof f);
    f.type = (uint8_t)type;
    f.session = 0x5a;
    strcpy(f.call, "VE1ABC/P");
    return f;
}

static int round_trip(const struct arq_frame *f, struct arq_frame *g, uint8_t *buf)
{
    size_t n = arq_encode(buf, ARQ_FRAME_MAX, f);
    if (!n) return -1;
    return arq_decode(g, buf, n) ? -2 : (int)n;
}

static void frames(void)
{
    uint8_t b[ARQ_FRAME_MAX], data[ARQ_FRAME_MAX];
    struct arq_frame f, g;
    CHECK(arq_crc24("123456789") == 0x21CF02u);
    CHECK(arq_crc32(0, (const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK(arq_crc24("ve1abc") == arq_crc24("VE1ABC"));
    CHECK(arq_step_units(0) == 2 && arq_step_units(1) == 5 && arq_step_units(2) == 21);
    CHECK(arq_air_ms(ARQ_M_DATAC4, 2) == 220 + 2 * 5170);

    f = fr(ARQ_OPEN); f.target = arq_crc24("K1XYZ"); f.steps = 3;
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_OPEN && g.session == 0x5a && g.target == f.target &&
          g.steps == 3 && !strcmp(g.call, "VE1ABC/P"));
    f = fr(ARQ_OPEN_ACK); f.target = 0xABCDEF; f.flags = 7; f.snr = -9;
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_OPEN_ACK && g.flags == 7 && g.snr == -9 && g.target == 0xABCDEF);
    for (unsigned s = 0; s < ARQ_STEPS; s++) {
        unsigned pl = arq_mode_info(arq_step_mode(s))->payload - ARQ_DATA_HDR;
        memset(data, 0, sizeof data);
        for (unsigned i = 0; i < arq_step_units(s) * ARQ_UNIT; i++) data[i] = (uint8_t)(i * 7 + s);
        f = fr(ARQ_DATA); f.flags = ARQ_F_LAST | ARQ_F_BURST_END; f.seq = 0xBEEF; f.data = data; f.data_len = (uint16_t)pl;
        CHECK(round_trip(&f, &g, b) == (int)(pl + 4) && g.type == ARQ_DATA && g.seq == 0xBEEF && g.step == s &&
              g.flags == 3 && g.data_len == pl && !memcmp(g.data, data, pl));
        f.data_len = (uint16_t)(pl - 1);
        CHECK(arq_encode(b, sizeof b, &f) == 0);                 /* not a step's payload */
    }
    f = fr(ARQ_ACK); f.flags = 1; f.seq = 77; f.bitmap = 0x80000001u; f.snr = 12; f.step = 2; f.burst = 4; f.result = 1;
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_ACK && g.flags == 1 && g.seq == 77 && g.bitmap == 0x80000001u &&
          g.snr == 12 && g.step == 2 && g.burst == 4 && g.result == 1);
    f = fr(ARQ_CLOSE); f.flags = 1; f.result = 2;
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_CLOSE && g.flags == 1 && g.result == 2 && !strcmp(g.call, "VE1ABC/P"));
    f = fr(ARQ_CLOSE_ACK); f.result = 1;
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_CLOSE_ACK && g.result == 1);
    f = fr(ARQ_ID); strcpy(f.grid, "FN84");
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_ID && !strcmp(g.grid, "FN84") && !strcmp(g.call, "VE1ABC/P"));
    f = fr(ARQ_BEACON); f.session = 0; strcpy(f.call, "AB-1234567"); strcpy(f.grid, "");
    CHECK(round_trip(&f, &g, b) == 14 && g.type == ARQ_BEACON && !strcmp(g.call, "AB-1234567") && !g.grid[0]);

    /* encode refuses fields out of range */
    f = fr(ARQ_OPEN); f.steps = 2; CHECK(arq_encode(b, sizeof b, &f) == 0);        /* step 0 missing */
    f = fr(ARQ_OPEN); f.steps = 1; f.session = 0; CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_OPEN); f.steps = 1; strcpy(f.call, "VE1_AB"); CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_OPEN); f.steps = 1; strcpy(f.call, ""); CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_ACK); f.burst = 0; CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_ACK); f.burst = 1; f.step = 3; CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_BEACON); f.session = 1; CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_ADAPTER); CHECK(arq_encode(b, sizeof b, &f) == 0);
    f = fr(ARQ_CLOSE); CHECK(arq_encode(b, 13, &f) == 0);                         /* short buffer */

    /* decode refuses every bad frame */
    f = fr(ARQ_OPEN); f.steps = 1; size_t n = arq_encode(b, sizeof b, &f);
    uint8_t c[ARQ_FRAME_MAX];
#define BAD(edit, len) do { memcpy(c, b, sizeof c); edit; CHECK(arq_decode(&g, c, len) == -1); } while (0)
    BAD((void)0, n - 1);
    BAD((void)0, n + 1);
    BAD((void)0, 0);
    CHECK(arq_decode(&g, NULL, 14) == -1);
    BAD(c[0] = 0x00, n);                        /* type 0 */
    BAD(c[0] = 0x90, n);                        /* type 9 */
    BAD(c[0] = 0xF0, n);                        /* 15: adapters */
    BAD(c[0] = 0x11, n);                        /* OPEN with a flag */
    BAD(c[1] = 0, n);                           /* session 0 */
    BAD(c[13] = 2, n);                          /* steps without step 0 */
    BAD(c[13] = 9, n);
    BAD(c[5] = 0xFC, n);                        /* a call character over 38 */
    BAD(c[5] = 0x00, n);                        /* a hole: first character none */
    BAD(c[12] |= 1, n);                         /* bits past 10 characters */
    f = fr(ARQ_OPEN_ACK); f.flags = 1; n = arq_encode(b, sizeof b, &f);
    BAD(c[0] = 0x20, n);                        /* no steps */
    BAD(c[0] = 0x28, n);
    f = fr(ARQ_ACK); f.burst = 2; n = arq_encode(b, sizeof b, &f);
    CHECK(arq_decode(&g, b, n) == 0);
    BAD(c[0] = 0x42, n);
    BAD(c[9] = 3, n);
    BAD(c[10] = 0, n);
    BAD(c[10] = 5, n);
    BAD(c[11] = 3, n);
    BAD(c[13] = 1, n);                  /* c[12] is the message's CRC byte now (review-29 F11) */
    f = fr(ARQ_CLOSE); f.result = 1; n = arq_encode(b, sizeof b, &f);
    BAD(c[10] = 3, n);
    BAD(c[0] = 0x52, n);
    BAD(c[13] = 1, n);
    f = fr(ARQ_CLOSE_ACK); n = arq_encode(b, sizeof b, &f);
    BAD(c[0] = 0x61, n);                        /* CLOSE_ACK has no turn */
    f = fr(ARQ_ID); strcpy(f.grid, "FN84"); n = arq_encode(b, sizeof b, &f);
    BAD(c[10] = 0x00, n);                       /* grid hole */
    BAD(c[13] = 1, n);
    BAD(c[0] = 0x71, n);
    f = fr(ARQ_BEACON); f.session = 0; n = arq_encode(b, sizeof b, &f);
    BAD(c[1] = 3, n);
    memset(data, 0, sizeof data);
    f = fr(ARQ_DATA); f.data = data; f.data_len = 50; n = arq_encode(b, sizeof b, &f);
    BAD(c[0] = 0x34, n);                        /* DATA flag 4 */
    BAD(c[1] = 0, n);
    BAD(c[53] = 1, n);                          /* the pad past 2 units */
    BAD((void)0, 55);
    BAD((void)0, 14);
}

static void descriptors(void)
{
    struct arq_desc d, e;
    uint8_t b[ARQ_DESC_BYTES], c[ARQ_DESC_BYTES];
    memset(&d, 0, sizeof d);
    d.kind = ARQ_FILE; d.length = 4096; d.crc = 0x12345678; d.id = 0xCAFEF00D; strcpy(d.name, "photo.jpg");
    CHECK(arq_desc_pack(b, &d) == 0 && arq_desc_unpack(&e, b) == 0 && e.kind == ARQ_FILE && e.length == 4096 &&
          e.crc == 0x12345678 && e.id == 0xCAFEF00D && !strcmp(e.name, "photo.jpg") && !e.sealed);
    d.sealed = 1; d.crypt[0] = 0x31; d.crypt[10] = 0x99;
    CHECK(arq_desc_pack(b, &d) == 0 && arq_desc_unpack(&e, b) == 0 && e.sealed && e.crypt[0] == 0x31 && e.crypt[10] == 0x99);
    d.crypt[0] = 0x21; CHECK(arq_desc_pack(b, &d) == -1);                       /* not version 3 */
    d.sealed = 0; d.kind = 4; CHECK(arq_desc_pack(b, &d) == -1);
    d.kind = ARQ_CHAT; strcpy(d.name, "12345678901234567890123"); CHECK(arq_desc_pack(b, &d) == -1);
    d.name[0] = 0; d.length = 65534u * ARQ_UNIT + 1; CHECK(arq_desc_pack(b, &d) == -1);
    d.length = 10; CHECK(arq_desc_pack(b, &d) == 0);
#define DBAD(edit) do { memcpy(c, b, sizeof c); edit; CHECK(arq_desc_unpack(&e, c) == -1); } while (0)
    DBAD(c[0] = 0);
    DBAD(c[1] = 2);
    DBAD(c[14] = 23);
    DBAD(c[20] = 'x');                          /* past the name */
    DBAD(c[40] = 1);                            /* a crypt header unsealed */
    DBAD((c[14] = 1, c[15] = 0x07));            /* not printable */
    DBAD((c[1] = 1, c[37] = 0x20));
}

/* two stations and a perfect channel: every over arrives whole */
struct ev { uint32_t at; int to; enum arq_mode m; uint16_t len; uint8_t b[ARQ_FRAME_MAX]; };
static struct ev q[64];
static int nq;

static void run(struct arq *st, uint32_t *t, uint32_t until, uint32_t *evs)
{
    struct arq_over o;
    uint32_t next;
    for (; *t < until; *t += 20) {
        for (int i = 0; i < nq; i++)
            if ((int32_t)(*t - q[i].at) >= 0) {
                arq_rx(&st[q[i].to], *t, q[i].m, q[i].b, q[i].len, 20);
                q[i--] = q[--nq];
            }
        for (int s = 0; s < 2; s++) {
            if (arq_poll(&st[s], *t, &o, &next))
                for (unsigned k = 0; k < o.n && nq < 64; k++) {
                    struct ev *e = &q[nq++];
                    e->at = *t + arq_air_ms(o.mode, k + 1);
                    e->to = !s; e->m = o.mode; e->len = o.len[k];
                    memcpy(e->b, o.frame[k], o.len[k]);
                }
            evs[s] |= arq_events(&st[s]);
        }
        if (st[0].st == ARQ_IDLE && st[1].st == ARQ_IDLE && !nq && !st[0].reply && !st[1].reply) return;
    }
}

static struct arq st[2];

static void session(void)
{
    static uint8_t buf[2][2048], map[2][16], tmap[2][ARQ_MAP_BYTES(2048)], msg[700];
    struct arq_cfg c;
    uint32_t t = 10000, evs[2] = { 0, 0 };
    for (unsigned i = 0; i < sizeof msg; i++) msg[i] = (uint8_t)(i * 31 + 5);
    arq_cfg_default(&c, "VE1AAA"); c.rx_buf = buf[0]; c.rx_cap = sizeof buf[0]; c.rx_map = map[0]; c.tx_map = tmap[0]; c.tx_cap = sizeof buf[0]; c.seed = 11;
    arq_init(&st[0], &c);
    arq_cfg_default(&c, "VE1BBB"); c.rx_buf = buf[1]; c.rx_cap = sizeof buf[1]; c.rx_map = map[1]; c.tx_map = tmap[1]; c.tx_cap = sizeof buf[1]; c.seed = 22;
    arq_init(&st[1], &c);
    nq = 0;
    CHECK(arq_queue(&st[0], ARQ_CHAT, 42, NULL, msg, sizeof msg) == 0);
    CHECK(arq_queue(&st[0], ARQ_CHAT, 43, NULL, msg, 1) == -1);                 /* one at a time */
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == -1);
    run(st, &t, t + 300000, evs);
    CHECK(evs[0] & ARQ_EV_OPENED && evs[1] & ARQ_EV_OPENED);
    CHECK(evs[0] & ARQ_EV_SENT && evs[1] & ARQ_EV_RECEIVED && !(evs[1] & ARQ_EV_BADCRC));
    CHECK(!memcmp(buf[1], msg, sizeof msg) && st[1].rx_desc.length == sizeof msg && st[1].rx_desc.id == 42);
    CHECK(st[0].st == ARQ_IDLE && st[0].end == ARQ_END_DONE && st[1].st == ARQ_IDLE && st[1].end == ARQ_END_DONE);
    CHECK(!strcmp(st[1].peer, "VE1AAA") && !strcmp(st[0].peer, "VE1BBB"));
    CHECK(st[0].s.retries == 0);
    printf("session: %u B in %u frames, %u overs, %.1f s on air (A), %.1f s (B), %.1f s whole\n", (unsigned)sizeof msg,
           (unsigned)st[0].s.tx_frames, (unsigned)st[0].s.tx_overs, st[0].s.tx_air_ms / 1e3, st[1].s.tx_air_ms / 1e3,
           (t - 10000) / 1e3);

    /* an OPEN for someone else is ignored; a peer that vanishes ends at the idle timeout */
    evs[0] = evs[1] = 0;
    CHECK(arq_call(&st[0], "VE1CCC", t) == 0);
    run(st, &t, t + 100000, evs);
    CHECK(!(evs[1] & ARQ_EV_OPENED) && st[0].end == ARQ_END_LOST);
    CHECK(st[0].s.retries >= 5);
    evs[0] = evs[1] = 0;
    CHECK(arq_queue(&st[0], ARQ_CHAT, 44, NULL, msg, 100) == 0);
    CHECK(arq_call(&st[0], "VE1BBB", t) == 0);
    struct arq_over o; uint32_t nx;
    for (int i = 0; i < 400 && st[1].st != ARQ_RECV; i++) {     /* OPEN to B, and then A is gone */
        t += 20;
        if (arq_poll(&st[0], t, &o, &nx)) arq_rx(&st[1], t + 2200, o.mode, o.frame[0], o.len[0], 20);
    }
    CHECK(st[1].st == ARQ_RECV);
    uint32_t t0 = t;
    while (st[1].st != ARQ_IDLE && t - t0 < 120000) { t += 100; arq_poll(&st[1], t, &o, &nx); }
    CHECK(st[1].end == ARQ_END_IDLE && t - t0 >= 59000 && t - t0 <= 64000);
    arq_init(&st[0], &st[0].c);
}

/* The memory is the caller's: a message larger than the maps is refused. */
static void memory(void)
{
    static uint8_t buf[480], rmap[ARQ_MAP_BYTES(480)], tmap[ARQ_MAP_BYTES(480)], msg[481];
    struct arq a;
    struct arq_cfg c;
    arq_cfg_default(&c, "VE1AAA"); c.rx_buf = buf; c.rx_cap = sizeof buf; c.rx_map = rmap; c.tx_map = tmap; c.tx_cap = sizeof buf;
    arq_init(&a, &c);
    CHECK(ARQ_MAP_BYTES(480) == 3 && arq_mem_bytes(480) == 486);
    CHECK(arq_queue(&a, ARQ_CHAT, 1, NULL, msg, 481) == -1);           /* past the maps */
    CHECK(!a.queued);
    CHECK(arq_queue(&a, ARQ_CHAT, 1, NULL, msg, 480) == 0 && a.tx_units == 22);
    c.tx_map = NULL; arq_init(&a, &c);
    CHECK(arq_queue(&a, ARQ_CHAT, 1, NULL, msg, 0) == -1);             /* no map: nothing to send */
    printf("test_arq: struct arq %zu B; the caller's memory for 1 KB %u B, 4 KB %u B, 16 KB %u B\n",
           sizeof(struct arq), arq_mem_bytes(1024), arq_mem_bytes(4096), arq_mem_bytes(16384));
}

/* review-29 F2: the ACK's first missing unit is a u16, so a message holds at
 * most 65535 units (the descriptor's two included): one more is refused both ways */
static void unit_cap(void)
{
    struct arq_desc d, g;
    uint8_t b[ARQ_DESC_BYTES];
    memset(&d, 0, sizeof d);
    d.kind = ARQ_FILE; d.id = 5; d.length = 65533u * ARQ_UNIT;      /* 65535 units */
    CHECK(arq_desc_pack(b, &d) == 0 && arq_desc_unpack(&g, b) == 0 && g.length == d.length);
    d.length++;                                                     /* 65536 units */
    CHECK(arq_desc_pack(b, &d) == -1);
    d.length--;
    arq_desc_pack(b, &d);
    b[5]++;                                                         /* the length, big-endian, one more */
    CHECK(arq_desc_unpack(&g, b) == -1);
}

static uint8_t u_tmap[4096], u_rbuf[8192], u_rmap[4096];
static void mk(struct arq *a, const char *call, uint32_t seed)
{
    struct arq_cfg c;
    arq_cfg_default(&c, call);
    c.rx_buf = u_rbuf; c.rx_cap = sizeof u_rbuf; c.rx_map = u_rmap; c.tx_map = u_tmap; c.tx_cap = sizeof u_rbuf; c.seed = seed;
    arq_init(a, &c);
}

/* review-29 F3: the SNR is in 0.5 dB steps; a clean DATAC1 burst at the floor
 * (5 dB) plus the down margin (1 dB) or less asks to step down */
static void step_down(void)
{
    static struct arq b;
    static struct arq_over o;
    uint8_t fr[ARQ_FRAME_MAX], pay[506];
    uint32_t next;
    for (int snr2 = 6; snr2 <= 14; snr2 += 2) {
        mk(&b, "VE1BBB", 5);
        uint32_t t = 10000;
        struct arq_frame f, ack;
        struct arq_desc d;
        memset(&f, 0, sizeof f);
        f.type = ARQ_OPEN; f.session = 9; f.target = arq_crc24("VE1BBB"); strcpy(f.call, "VE1AAA"); f.steps = 7;
        size_t n = arq_encode(fr, sizeof fr, &f);
        arq_rx(&b, t, ARQ_M_DATAC13, fr, n, 20);
        int p = arq_poll(&b, t + 600, &o, &next);
        t += 5000;
        memset(&d, 0, sizeof d);
        d.kind = ARQ_CHAT; d.length = 1000; d.id = 1;
        memset(pay, 0, sizeof pay);
        arq_desc_pack(pay, &d);
        memset(&f, 0, sizeof f);
        f.type = ARQ_DATA; f.session = 9; f.flags = ARQ_F_BURST_END; f.data = pay; f.data_len = 506; f.step = 2;
        n = arq_encode(fr, sizeof fr, &f);
        arq_rx(&b, t, ARQ_M_DATAC1, fr, n, (int8_t)snr2);
        int p2 = arq_poll(&b, t + 600, &o, &next);
        int want = p && p2 && !arq_decode(&ack, o.frame[0], o.len[0]) && ack.type == ARQ_ACK ? ack.step : -1;
        CHECK(want == (snr2 <= 12 ? 1 : 2));
    }
}

/* review-29 F4: the peer's ID in the session holds the reply gap, and a station
 * awaiting a reply waits the ID's over out before it repeats */
static void id_gap(void)
{
    static struct arq a;
    static struct arq_over o;
    uint8_t fr[ARQ_FRAME_MAX];
    uint32_t next, t = 10000;
    mk(&a, "VE1AAA", 3);
    arq_call(&a, "VE1BBB", t);
    int p = arq_poll(&a, t + 600, &o, &next);
    uint32_t due = a.t_due;
    struct arq_frame idf;
    memset(&idf, 0, sizeof idf);
    idf.type = ARQ_ID; idf.session = a.session; strcpy(idf.call, "VE1BBB"); strcpy(idf.grid, "FN74");
    size_t n = arq_encode(fr, sizeof fr, &idf);
    arq_rx(&a, due - 100, ARQ_M_DATAC13, fr, n, 20);
    CHECK(p == 1 && n == ARQ_SIG_BYTES && arq_poll(&a, due, &o, &next) == 0);
    CHECK(arq_poll(&a, due + 600, &o, &next) == 0 && (int32_t)(a.t_due - (due - 100 + a.c.turn_ms)) > 0);
}

/* review-29 F5: a CLOSE with "your turn" repeated after a lost CLOSE_ACK waits
 * while the caller reports busy (the new sender's first burst) */
static void close_busy(void)
{
    static struct arq a;
    static struct arq_over o;
    uint8_t fr[ARQ_FRAME_MAX];
    uint32_t next, t = 10000;
    struct arq_frame f, g;
    mk(&a, "VE1AAA", 3);
    arq_call(&a, "VE1BBB", t);
    CHECK(arq_poll(&a, t + 600, &o, &next) == 1);
    memset(&f, 0, sizeof f);
    f.type = ARQ_OPEN_ACK; f.session = a.session; f.target = arq_crc24("VE1AAA"); strcpy(f.call, "VE1BBB");
    f.flags = 7; f.snr = 20;
    arq_rx(&a, t + 2000, ARQ_M_DATAC13, fr, arq_encode(fr, sizeof fr, &f), 20);
    a.peer_has_data = 1;                                            /* B has a message: A hands the turn over */
    int p = 0;
    for (t += 2600; t < 40000 && !p; t += 100) p = arq_poll(&a, t, &o, &next);
    CHECK(p == 1 && !arq_decode(&g, o.frame[0], o.len[0]) && g.type == ARQ_CLOSE && (g.flags & ARQ_F_YOUR_TURN));
    uint32_t due = a.t_due;
    arq_busy(&a, due - 50, 1);                                      /* B's first burst on air */
    CHECK(arq_poll(&a, due + 100, &o, &next) == 0 && arq_poll(&a, due + 2000, &o, &next) == 0);
    arq_busy(&a, due + 3000, 0);
    CHECK(arq_poll(&a, due + 3100, &o, &next) == 1 && !arq_decode(&g, o.frame[0], o.len[0]) && g.type == ARQ_CLOSE);
}

/* review-29 F10: no default seed (radios that don't seed would draw the same
 * sessions and busy waits); an unseeded station never keys */
static void seed0(void)
{
    static struct arq a;
    struct arq_cfg c;
    arq_cfg_default(&c, "VE1AAA");
    c.rx_buf = u_rbuf; c.rx_cap = sizeof u_rbuf; c.rx_map = u_rmap; c.tx_map = u_tmap; c.tx_cap = sizeof u_rbuf;
    CHECK(c.seed == 0);
    static struct arq_over o;
    uint32_t next;
    CHECK(arq_init(&a, &c) == -1 && arq_call(&a, "VE1BBB", 1000) == -1 && arq_poll(&a, 2000, &o, &next) == 0);
    c.seed = 9;
    CHECK(arq_init(&a, &c) == 0 && arq_call(&a, "VE1BBB", 1000) == 0);
}

/* review-29 F11: the ACK names its message by a byte of its CRC, so a late
 * copy of message N's ACK never marks message N+1's units */
static void ack_names_msg(void)
{
    static struct arq a;
    static struct arq_over o;
    static uint8_t m[1000];
    uint8_t fr[ARQ_FRAME_MAX];
    uint32_t next, t = 10000;
    struct arq_frame f, g;
    mk(&a, "VE1AAA", 3);
    CHECK(arq_queue(&a, ARQ_CHAT, 1, NULL, m, sizeof m) == 0 && arq_call(&a, "VE1BBB", t) == 0);
    CHECK(arq_poll(&a, t + 600, &o, &next) == 1);
    memset(&f, 0, sizeof f);
    f.type = ARQ_OPEN_ACK; f.session = a.session; f.target = arq_crc24("VE1AAA"); strcpy(f.call, "VE1BBB");
    f.flags = 7; f.snr = 0;
    arq_rx(&a, t + 2000, ARQ_M_DATAC13, fr, arq_encode(fr, sizeof fr, &f), 20);
    int p = 0;
    for (t += 2600; t < 40000 && !p; t += 100) p = arq_poll(&a, t, &o, &next);
    CHECK(p == 1 && a.tx_units > 5);
    memset(&f, 0, sizeof f);
    f.type = ARQ_ACK; f.session = a.session; f.seq = 5; f.result = a.step; f.step = a.step; f.burst = 1;
    f.msg = (uint8_t)(a.tx_desc[9] ^ 1);                            /* another message's ACK */
    CHECK(round_trip(&f, &g, fr) == 14 && g.msg == f.msg);
    arq_rx(&a, t + 500, ARQ_M_DATAC13, fr, arq_encode(fr, sizeof fr, &f), 20);
    CHECK(a.tx_base == 0);
    f.msg = a.tx_desc[9];
    arq_rx(&a, t + 900, ARQ_M_DATAC13, fr, arq_encode(fr, sizeof fr, &f), 20);
    CHECK(a.tx_base == 5);
}

int main(void)
{
    ack_names_msg();
    seed0();
    close_busy();
    id_gap();
    unit_cap();
    step_down();
    frames();
    descriptors();
    session();
    memory();
    printf("test_arq: %d of %d checks failed\n", fails, checks);
    return fails != 0;
}
