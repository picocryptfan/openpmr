/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 at all speeds at once (js8_cfg all), from inside js8_modem.c: the chosen speed's slots decode to the bit as with
 * that speed alone, whatever is on the band and however slots end together; the others' frames are found beside it; no
 * slot of any speed is lost; and nothing in the arena reaches past its own place. */
#include "../js8/js8_modem.c"
#include <stdio.h>
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int checks, fails;
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }
static float unit(void) { return (float)(rnd() % 100000u) / 100000.0f; }
static float gauss(void) { double u = (rnd() + 1.0) / 4294967297.0, v = rnd() / 4294967296.0; return (float)(sqrt(-2.0 * log(u)) * cos(6.283185307 * v)); }

#define SECS  90u
#define T0    600000                /* the stream's first sample, ms: a start of every speed's slot */
#define BLOCK 1200u                 /* 100 ms */
static float air[SECS * 12000u];
struct sent { char text[13]; uint8_t sub; int64_t slot; };
static struct sent sent[400];
static int nsent;
struct got { struct js8_rx rx[900]; int n; struct js8_stats st; int lists; };
static struct got A, B;
static uint8_t mem[JS8_ARENA_BYTES] __attribute__((aligned(8)));

/* the band: noise, and in each slot of speed s so many frames, at random places, from about s's limit up */
static void band(const int per[4])
{
    static const float low[4] = { -18.0f, -15.0f, -13.0f, -21.0f };
    nsent = 0;
    for (uint32_t i = 0; i < SECS * 12000u; i++) air[i] = gauss();
    for (int s = 0; s < 4; s++)
        for (uint32_t q = 0; q < SECS * 1000u / subs[s].period_ms; q++)
            for (int k = 0; k < per[s] && nsent < 400; k++) {
                struct sent *const x = &sent[nsent++];
                for (int i = 0; i < 12; i++) x->text[i] = js8_a64[rnd() % 64u];
                x->text[12] = 0;
                x->sub = (uint8_t)s;
                x->slot = T0 / subs[s].period_ms + q;
                const float amp = sqrtf(2.0f * powf(10.0f, (low[s] + 14.0f * unit()) / 10.0f) * 2500.0f / 6000.0f);
                struct js8_tx t;
                static float b[BLOCK];
                uint32_t at = (q * subs[s].period_ms + subs[s].start_ms + rnd() % 100u) * 12u, n;
                js8_tx_prepare(&t, (enum js8_sub)s, x->text, 0, 300.0f + 2300.0f * unit(), 12000, 0);
                while ((n = js8_tx_fill(&t, b, BLOCK)) > 0) for (uint32_t i = 0; i < n; i++, at++) if (at < SECS * 12000u) air[at] += amp * b[i];
            }
}

/* what one test does to the stream as it goes by: the local ms of a block's first sample and the UTC offset; false for a
 * block that never comes (TX: cut is told) */
struct way { int slices; bool all; uint32_t from, cut0, cut1; int step_ms; int jump_ms; };
static struct js8 *open_as(struct arena *a, enum js8_sub s, bool all)
{
    struct js8_cfg c;
    enum arena_rc rc;
    memset(mem, 0xA5, sizeof mem);
    arena_init(a, mem, sizeof mem);
    js8_cfg_default(&c, s);
    c.ldpc_slice = 8;
    c.all = all;
    struct js8 *const e = js8_open(a, &c, &rc);
    CHECK(e != NULL, "%s: open %d", subs[s].name, rc);
    return e;
}
static bool within(struct js8 *e)
{
    const uint8_t *const end = (const uint8_t *)e->a->base + ARENA_GUARD_SIZE + e->a->size;
    return (const uint8_t *)(e->wf + 2u * e->ring) <= end;
}
/* the radio's main loop: 100 ms of samples, then at most so many slices */
static void run(enum js8_sub s, const struct way *w, struct got *g)
{
    struct arena a;
    struct js8 *const e = open_as(&a, s, w->all);
    bool busy = false;
    g->n = g->lists = 0;
    if (!e) return;
    if (w->all) CHECK(within(e), "%s: the ring ends inside the arena", subs[s].name);
    for (uint32_t i = w->from * 12u; i < SECS * 12000u + 25u * 12000u; i += BLOCK) {
        const uint32_t ms = i / 12u;
        const int64_t off = (int64_t)w->step_ms * (int64_t)(ms / 20000u) + (ms >= 50000u ? w->jump_ms : 0);
        js8_set_offset(e, off);
        const bool tx = ms >= w->cut0 && ms < w->cut1;
        if (tx) js8_cut(e, T0 + ms);
        else if (i < SECS * 12000u) js8_feed(e, air + i, BLOCK, T0 + ms);
        if (!tx && js8_poll(e, T0 + ms + 100, NULL) & JS8_EV_DECODE) busy = true;
        for (int k = 0; k < w->slices && busy && !tx; k++) {
            const int r = js8_decode_step(e, 4, 1);
            if (r == JS8_DECODE_MORE) continue;
            busy = false;
            if (r >= 0) {
                int n;
                const struct js8_rx *const l = js8_list(e, &n);
                g->lists++;
                for (int q = 0; q < n && g->n < 900; q++) {
                    CHECK(l[q].slot == js8_list_slot(e) && l[q].sub == js8_list_sub(e), "a frame of another slot than its list's");
                    g->rx[g->n++] = l[q];
                }
            }
            if (js8_poll(e, T0 + ms + 100, NULL) & JS8_EV_DECODE) busy = true;
        }
    }
    js8_stats(e, &g->st);
    CHECK(js8_close(e) == ARENA_OK, "%s: the arena's guards", subs[s].name);
}
static bool same(const struct js8_rx *a, const struct js8_rx *b)
{
    return !strcmp(a->text, b->text) && a->i3 == b->i3 && a->sub == b->sub && a->snr == b->snr && a->hz == b->hz && a->dt_cs == b->dt_cs && a->slot == b->slot;
}
/* the chosen speed's frames of the two runs, one by one and in order */
static int differ(enum js8_sub s, int *n)
{
    int i = 0, j = 0, bad = 0;
    *n = 0;
    for (;;) {
        while (i < A.n && A.rx[i].sub != s) i++;
        while (j < B.n && B.rx[j].sub != s) j++;
        if (i >= A.n || j >= B.n) return bad + (i < A.n) + (j < B.n);
        bad += !same(&A.rx[i], &B.rx[j]);
        i++; j++; ++*n;
    }
}
static int right(const struct got *g, int s, int *wrong)
{
    int r = 0;
    for (int i = 0; i < g->n; i++) {
        if (g->rx[i].sub != s) continue;
        int hit = 0;
        for (int k = 0; k < nsent; k++) hit |= sent[k].sub == s && sent[k].slot == g->rx[i].slot && !strcmp(sent[k].text, g->rx[i].text);
        if (hit) r++; else ++*wrong;
    }
    return r;
}

static const int mix[3][4] = { { 3, 2, 2, 3 }, { 8, 0, 0, 0 }, { 5, 5, 5, 5 } };

/* each speed chosen, all on against that speed alone, and each other one against an engine of its own */
static void test_same_and_beside(int seeds)
{
    int had[4] = { 0 }, own[4] = { 0 }, most[4] = { 0 };
    for (int seed = 0; seed < seeds; seed++)
        for (int m = 0; m < 3; m++) {
            band(mix[m]);
            static struct got solo[4];
            int wrong = 0;
            for (int s = 0; s < 4; s++) { run((enum js8_sub)s, &(struct way){ .slices = 12 }, &A); solo[s] = A; }
            for (int s = 0; s < 4; s++) {
                int n;
                A = solo[s];
                run((enum js8_sub)s, &(struct way){ .slices = 12, .all = true }, &B);
                const int d = differ((enum js8_sub)s, &n);
                CHECK(d == 0, "%s chosen, band %d: %d of %d frames not as alone", subs[s].name, m, d, n);
                CHECK(B.st.decoded_slots == A.st.decoded_slots && B.st.lost_slots == A.st.lost_slots && B.st.hurried_slots <= A.st.hurried_slots,
                      "%s chosen, band %d: %u slots read, %u lost, %u hurried; alone %u, %u, %u", subs[s].name, m, B.st.decoded_slots, B.st.lost_slots, B.st.hurried_slots, A.st.decoded_slots, A.st.lost_slots, A.st.hurried_slots);
                for (int o = 0; o < 4; o++) {
                    if (o == s) continue;
                    const uint32_t want_n = SECS * 1000u / subs[o].period_ms;
                    CHECK(B.st.other_slots[o] == want_n && !B.st.other_lost[o], "%s chosen, band %d: %s read %u slots of %u, lost %u, cut short %u",
                          subs[s].name, m, subs[o].name, B.st.other_slots[o], want_n, B.st.other_lost[o], B.st.other_cut[o]);
                    had[o] += right(&B, o, &wrong);
                    own[o] += right(&solo[o], o, &wrong);
                    most[o] += (int)want_n * mix[m][o];
                }
            }
            CHECK(!wrong, "band %d: %d frames that nobody sent", m, wrong);
        }
    for (int s = 0; s < 4; s++) {
        printf("js8 all, %s beside another speed: %d frames read, %d by an engine of its own, of %d\n", subs[s].name, had[s], own[s], most[s]);
        CHECK(had[s] * 100 >= own[s] * 85, "%s beside another: %d of the %d it reads alone", subs[s].name, had[s], own[s]);
    }
}

/* TX in a slot, a clock that creeps or jumps, a start in mid-slot: the chosen one as alone, the rest go on after it */
static void test_breaks(void)
{
    static const struct way w[] = { { .slices = 12, .cut0 = 31000, .cut1 = 44000 }, { .slices = 12, .step_ms = 7 }, { .slices = 12, .step_ms = -7 },
        { .slices = 12, .jump_ms = 3300 }, { .slices = 12, .jump_ms = -3300 }, { .slices = 12, .jump_ms = 86400000 }, { .slices = 12, .from = 13700 }, { .slices = 12, .from = 30400 }, { .slices = 5 } };
    band(mix[0]);
    for (size_t i = 0; i < sizeof w / sizeof w[0]; i++)
        for (int s = 0; s < 4; s++) {
            struct way x = w[i];
            int n, wrong = 0, other = 0;
            run((enum js8_sub)s, &x, &A);
            x.all = true;
            run((enum js8_sub)s, &x, &B);
            const int d = differ((enum js8_sub)s, &n);
            CHECK(d == 0 && B.st.lost_slots <= A.st.lost_slots, "%s chosen, way %zu: %d of %d frames not as alone, %u slots lost, %u alone", subs[s].name, i, d, n, B.st.lost_slots, A.st.lost_slots);
            if (!x.jump_ms) for (int o = 0; o < 4; o++) if (o != s) other += right(&B, o, &wrong);
            CHECK(!wrong && (x.jump_ms || other > 10), "%s chosen, way %zu: %d frames of the others, %d wrong", subs[s].name, i, other, wrong);
            if (!w[i].cut1 && !x.jump_ms && !x.from && x.slices > 5) for (int o = 0; o < 4; o++) CHECK(!B.st.other_lost[o], "%s chosen, way %zu: %s lost %u", subs[s].name, i, subs[o].name, B.st.other_lost[o]);
        }
}

/* the chosen slot never waits for another speed's decode: from its end two steps start it. Nor does its own run on over
 * audio that is gone */
static void test_first(void)
{
    for (int s = 0; s < 4; s++) {
        struct arena a;
        struct js8 *const e = open_as(&a, (enum js8_sub)s, true);
        uint32_t waits = 0, most = 0, stale = 0;
        for (uint32_t i = 0; e && i < SECS * 12000u; i += BLOCK) {
            js8_feed(e, air + i, BLOCK, T0 + i / 12u);
            for (int k = 0; k < 3; k++) {                    /* far too few: every decode runs late */
                const bool before = e->lane[0].ready && !(e->dec_on && e->d == e->lane);
                const int r = js8_decode_step(e, 4, 1);
                if (e->dec_on && r == JS8_DECODE_MORE && ALL_GONE(e, e->dabs)) stale++;
                waits = before && e->lane[0].ready ? waits + 1u : 0u;
                if (waits > most) most = waits;
            }
        }
        if (!e) continue;
        CHECK(most <= 1 && !stale, "%s chosen: its slot waited %u steps; %u steps on audio that was gone", subs[s].name, most + 1u, stale);
        js8_close(e);
    }
}

/* a new dial: everything of the old one goes, whatever is held, filling or being read; what starts after it is read, and the
 * counts still add up */
static void test_drop(void)
{
    enum { ROW_MS = 160 };                                      /* a slot that began in the row then filling (Slow's, the longest) is the new dial's but for that much */
    static const uint32_t at[] = { 30000, 30100, 33000, 44900 };
    static const int decode[] = { 0, 0, 7, 12 };                /* slices a 100 ms: 0, four slots are held at 30 s */
    band(mix[2]);
    for (int s = 0; s < 4; s++)
        for (size_t k = 0; k < sizeof at / sizeof at[0]; k++) {
            struct arena a;
            struct js8 *const e = open_as(&a, (enum js8_sub)s, true);
            int held = 0, old = 0, late = 0, n;
            if (!e) return;
            for (uint32_t i = 0; i < SECS * 12000u; i += BLOCK) {
                const uint32_t ms = i / 12u;
                if (ms == at[k]) {
                    for (uint32_t q = 0; q < e->nlane; q++) held += e->lane[q].ready || (e->dec_on && e->d == &e->lane[q]);
                    js8_drop(e);
                    (void)js8_list(e, &n);
                    CHECK(!n && !(js8_poll(e, T0 + ms, NULL) & JS8_EV_DECODE) && js8_decode_step(e, 4, 1) == -1, "%s: nothing left to read", subs[s].name);
                }
                js8_feed(e, air + i, BLOCK, T0 + ms);
                for (int q = 0; q < (ms >= at[k] ? 12 : decode[k]); q++) {
                    const int r = js8_decode_step(e, 4, 1);
                    if (r < 0 || ms < at[k]) continue;
                    const struct js8_rx *const l = js8_list(e, &n);
                    for (int j = 0; j < n; j++) if (l[j].slot * subs[l[j].sub].period_ms + ROW_MS <= T0 + (int64_t)at[k]) old++; else late++;
                }
            }
            struct js8_stats st;
            js8_stats(e, &st);
            CHECK(!old && late > 20 && (k > 1 || held == 4), "%s, a new dial at %u ms: %d slots held, %d frames of the old one, %d of the new", subs[s].name, at[k], held, old, late);
            CHECK(st.lost_slots == st.cut_slots + st.late_slots + st.dropped_slots + st.short_slots + st.missed_slots, "%s: %u slots lost, %u by the dial", subs[s].name, st.lost_slots, st.cut_slots);
            CHECK(js8_close(e) == ARENA_OK, "%s: the guards", subs[s].name);
        }
}

/* what each speed's decode writes lies inside its block, table or list */
static void test_places(void)
{
    for (int s = 0; s < 4; s++) {
        struct arena a;
        struct js8 *const e = open_as(&a, (enum js8_sub)s, true);
        if (!e) continue;
        const uint8_t *const end = (const uint8_t *)e->sel;            /* what follows the block */
        for (uint32_t i = 0; i < e->nlane; i++) {
            const struct lane *const l = e->d = &e->lane[i];
            bb_tables(e);
            CHECK((const uint8_t *)(e->score + l->batch * l->nbase) <= end && l->batch > 0, "%s, %s: the scores end in the block", subs[s].name, l->si->name);
            CHECK(e->sym + 58 * 16 <= e->llr && (const uint8_t *)(e->toc + 87 * 7) <= end, "%s, %s: a channel ends before the soft bits", subs[s].name, l->si->name);
            CHECK((const uint8_t *)(e->sel + BB_SEG * (l->spb / l->si->chan)) <= (const uint8_t *)e->rot && (const uint8_t *)(e->rot + 16u * l->si->chan) <= (const uint8_t *)e->cands,
                  "%s, %s: the tables", subs[s].name, l->si->name);
            CHECK(l->nsteps * (l->spb / 2u) + ALL_TAIL <= e->ring, "%s, %s: 3 s past its slot", subs[s].name, l->si->name);
        }
        printf("js8 all, %s chosen: a ring of %.1f s, %zu B of %zu\n", subs[s].name, (double)e->ring / 3000.0, e->st.arena_used, sizeof mem - 2u * ARENA_GUARD_SIZE);
        CHECK(js8_close(e) == ARENA_OK, "%s: the guards", subs[s].name);
    }
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    test_places();
    test_same_and_beside(argc > 1 ? atoi(argv[1]) : 1);
    test_breaks();
    test_first();
    test_drop();
    printf("js8 all speeds: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
