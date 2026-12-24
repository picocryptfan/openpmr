/* cryptlink: seal on send, open on receive, refusals, the settings, the clock.
 * Made-up keys and calls only. */
#include <stdio.h>
#include <string.h>
#include "cryptlink.h"
#include "ax25.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct stub { uint32_t x; int fault; };
static int stub_read(void *ctx, uint32_t *out)
{
    struct stub *s = ctx;
    if (s->fault) return RNG_SEED;
    s->x ^= s->x << 13; s->x ^= s->x >> 17; s->x ^= s->x << 5;
    *out = s->x;
    return RNG_OK;
}
static uint8_t store[KEYSLOT_COUNT][KEYSLOT_REC];
static int st_put(void *c, uint8_t slot, const uint8_t rec[KEYSLOT_REC])
{ (void)c; if (slot >= KEYSLOT_COUNT) return -1; memcpy(store[slot], rec, KEYSLOT_REC); return 0; }
static int st_get(void *c, uint8_t slot, uint8_t rec[KEYSLOT_REC])
{ (void)c; if (slot >= KEYSLOT_COUNT) return -1; memcpy(rec, store[slot], KEYSLOT_REC); return store[slot][0] ? 1 : 0; }

static size_t mk(uint8_t *out, const char *dest, const char *src, const char *path, const char *info)
{
    struct ax25_frame f;
    if (!ax25_ui(&f, dest, src, path, (const uint8_t *)info, strlen(info))) return 0;
    return ax25_encode(&f, out, AX25_FRAME_MAX);
}
static int info_is(const uint8_t *fr, size_t n, const char *info)
{
    struct ax25_frame f;
    return ax25_decode(fr, n, &f) && f.info_len == strlen(info) && !memcmp(f.info, info, f.info_len);
}

static int has(const uint8_t *p, size_t n, const char *t)
{
    const size_t k = strlen(t);
    for (size_t i = 0; i + k <= n; i++) if (!memcmp(p + i, t, k)) return 1;
    return 0;
}

int main(void)
{
    const struct keyslot_io io = { st_put, st_get, 0 };
    struct stub r1 = { 0x1234567u, 0 }, r2 = { 0x7654321u, 0 };
    const struct rng_port p1 = { stub_read, &r1 }, p2 = { stub_read, &r2 };
    static struct cryptlink a, b;
    uint8_t m1[32], m2[32], fr[AX25_FRAME_MAX], s[AX25_FRAME_MAX], o[AX25_FRAME_MAX];
    uint16_t id1 = 0, id2 = 0;
    size_t on = 0;
    uint8_t kind = 0;
    memset(m1, 0x11, sizeof m1);
    memset(m2, 0x22, sizeof m2);

    cryptlink_init(&a, &p1);
    cryptlink_init(&b, &p2);
    CHECK(a.cfg.slot == 1u && a.cfg.own == 1u && !a.cfg.on && !a.cfg.target, "defaults: off, slot 1, OWN 1, Target 0");
    const size_t n = mk(fr, "CQ", "N0CALL-1", NULL, "hello net");
    CHECK(n > 0 && cryptlink_send(&a, fr, n, s, sizeof s) == (int)n && !memcmp(s, fr, n), "crypt off: sent as it is");

    struct cryptlink_cfg cf = { 1, 1, 0, 12, 0 };
    cryptlink_config(&a, &cf);
    CHECK(cryptlink_keys_reload(&a, &io) == 0, "no keys held");
    CHECK(cryptlink_send(&a, fr, n, s, sizeof s) == CL_REFUSED_KEY && a.refused == 1u, "crypt on, empty slot: refused");
    CHECK(cryptlink_key_id(&a) == 0u, "key id 0 when the slot is empty");

    CHECK(keyslot_set(&io, 0, (const uint8_t *)"net", 3, m1, &id1) == KEYSLOT_OK, "slot 1 set");
    CHECK(keyslot_set(&io, 2, (const uint8_t *)"two", 3, m2, &id2) == KEYSLOT_OK, "slot 3 set");
    CHECK(cryptlink_keys_reload(&a, &io) == 2 && cryptlink_keys_reload(&b, &io) == 2, "two keys after KEY_SET");
    CHECK(cryptlink_key_id(&a) == id1, "key id of slot 1");

    r1.fault = 1;
    CHECK(cryptlink_send(&a, fr, n, s, sizeof s) == CL_REFUSED_RNG && a.refused == 2u, "RNG fault: refused");
    r1.fault = 0;
    CHECK(cryptlink_send(&a, fr, 3, s, sizeof s) == CL_REFUSED_FRAME, "a bad frame: refused");
    static char big[AX25_INFO_MAX + 1];
    memset(big, 'x', AX25_INFO_MAX);
    const size_t nb = mk(o, "CQ", "N0CALL-1", NULL, big);
    CHECK(nb > 0 && cryptlink_send(&a, o, nb, s, sizeof s) == CL_REFUSED_LEN, "too long sealed: refused");

    int ns = cryptlink_send(&a, fr, n, s, sizeof s);
    CHECK(ns > (int)n && !info_is(s, (size_t)ns, "hello net"), "plain: sealed, not in clear");
    CHECK(!has(s, (size_t)ns, "hello"), "plain: no clear text on air");
    struct cryptlink_cfg cb = { 1, 1, 0, 7, 0 };    /* b with Crypt on: the drops below need it (glue-fix finding 8) */
    cryptlink_config(&b, &cb);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS && kind == CD_RX_SEALED
          && info_is(o, on, "hello net"), "plain: opened on receive");
    struct cryptlink_state st;
    cryptlink_state(&b, &st);
    CHECK(st.last == CD_RX_SEALED && st.last_id == id1 && st.last_own == 12u, "state: sealed, its key id, OWN 12");
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP && kind == CD_RX_REPLAY, "replay dropped");
    cryptlink_state(&b, &st);
    CHECK(st.replays == 1u, "state: one replay");

    const size_t na = mk(fr, "APZ171", "N0CALL-1", "WIDE1-1", "!4400.00N/06300.00W>test");
    ns = cryptlink_send(&a, fr, na, s, sizeof s);
    struct ax25_frame g;
    CHECK(ns > 0 && ax25_decode(s, (size_t)ns, &g) && !memcmp(g.info, "{{S", 3) && g.ndigi == 1u, "APRS-style: {{S, the path kept");
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS
          && info_is(o, on, "!4400.00N/06300.00W>test"), "APRS-style: opened");

    s[ns - 1] ^= 1u;
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP, "a changed frame dropped");

    cf.target = 9;
    cryptlink_config(&a, &cf);
    ns = cryptlink_send(&a, fr, mk(fr, "CQ", "N0CALL-1", NULL, "for nine"), s, sizeof s);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP && kind == CD_RX_SEALED, "Target 9: OWN 7 drops it");
    cb.own = 9;
    cryptlink_config(&b, &cb);
    ns = cryptlink_send(&a, fr, mk(fr, "CQ", "N0CALL-1", NULL, "for nine"), s, sizeof s);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS && info_is(o, on, "for nine"), "Target 9: OWN 9 takes it");

    cf.slot = 3; cf.target = 0;
    cryptlink_config(&a, &cf);
    cryptdata_keys_wipe(&b.keys);
    CHECK(cryptlink_keys_reload(&b, &io) == 2, "b reloads");
    b.keys.k[2].present = 0;                       /* b doesn't hold slot 3 */
    ns = cryptlink_send(&a, fr, mk(fr, "CQ", "N0CALL-1", NULL, "slot three"), s, sizeof s);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS && kind == CD_RX_UNKNOWN
          && on == (size_t)ns && !memcmp(o, s, on), "key not held: handed on as heard");

    const size_t nc = mk(fr, "CQ", "N0CALL-2", NULL, "clear one");
    CHECK(cryptlink_recv(&b, fr, nc, o, sizeof o, &on, &kind) == CL_RX_PASS && kind == CD_RX_CLEAR, "clear and sealed: clear kept");
    cb.sealed_only = 1;
    cryptlink_config(&b, &cb);
    CHECK(cryptlink_recv(&b, fr, nc, o, sizeof o, &on, &kind) == CL_RX_DROP && kind == CD_RX_CLEAR_DROPPED, "sealed only: clear dropped");
    CHECK(cryptlink_recv(&b, fr, 3, o, sizeof o, &on, &kind) == CL_RX_DROP, "sealed only: a broken frame dropped");
    /* sec-fixes-2: sealed only hands on nothing it didn't open with a held key */
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP && kind == CD_RX_UNKNOWN && on == 0u,
          "sealed only: a key not held dropped");
    const size_t np = mk(fr, "APZ171", "N0CALL-2", "WIDE1-1", "!4903.50N/07201.75W-a made-up position report");
    CHECK(cryptlink_recv(&b, fr, np, o, sizeof o, &on, &kind) == CL_RX_DROP && on == 0u, "sealed only: a clear position report dropped");
    for (unsigned v = 0; v < 256u; v++) {           /* whatever a clear text starts with, and however long */
        for (size_t l = 1; l <= 256u; l += 15u) {
            static uint8_t inf[AX25_INFO_MAX];
            memset(inf, 'x', sizeof inf);
            inf[0] = (uint8_t)v;
            struct ax25_frame cl;
            uint8_t cf8[400];
            CHECK(ax25_ui(&cl, "CQ", "N0CALL-2", NULL, inf, l), "sweep: a frame");
            const size_t cn = ax25_encode(&cl, cf8, sizeof cf8);
            CHECK(cn && cryptlink_recv(&b, cf8, cn, o, sizeof o, &on, &kind) == CL_RX_DROP && on == 0u,
                  "sealed only: a clear frame starting %02X, %u bytes, dropped", v, (unsigned)l);
        }
    }
    (void)mk(fr, "CQ", "N0CALL-2", NULL, "clear one");
    cf.slot = 1;
    cryptlink_config(&a, &cf);
    const int nh = cryptlink_send(&a, fr, nc, o, sizeof o);
    CHECK(nh > 0 && cryptlink_recv(&b, o, (size_t)nh, o, sizeof o, &on, &kind) == CL_RX_PASS && kind == CD_RX_SEALED
          && info_is(o, on, "clear one"), "sealed only: a held key's frame opened");
    cf.slot = 3;
    cryptlink_config(&a, &cf);
    b.keys.k[2].present = 1;                       /* glue-fix finding 8: Crypt off means all clear */
    s[ns - 1] ^= 1u;                               /* a held key, a failed tag */
    cb.on = 1;
    cryptlink_config(&b, &cb);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP, "Crypt on: a failed tag dropped");
    cb.on = 0;
    cryptlink_config(&b, &cb);
    CHECK(cryptlink_recv(&b, fr, nc, o, sizeof o, &on, &kind) == CL_RX_PASS && on == nc, "Crypt off, sealed only set: clear kept");
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS && on == (size_t)ns
          && !memcmp(o, s, on), "Crypt off: a failed tag handed on as heard");
    cb.on = 1;
    cryptlink_config(&b, &cb);                     /* b as before: Crypt on */
    b.keys.k[2].present = 0;

    CHECK(cryptlink_minutes(1767225600000ull) == 1u && cryptlink_minutes(1767225600000ull + 120000u) == 2u
          && cryptlink_minutes(1767225599999ull) == 0u, "minutes since the hop epoch");
    /* sec-fixes-24: a sealed frame is opened with the time on both radios, one or neither, and its words are the same: the
     * strip has no room for more, so nothing says its age wasn't checked */
    {
        struct cryptlink_state u;
        char ul[16], ur[48], uw[48];
        b.keys.k[2].present = 1;
        const uint64_t t = 1767225600000ull + 7200000u;
        for (int v = 0; v < 4; v++) {
            cryptlink_clock(&a, v & 1, t);
            cryptlink_clock(&b, v >> 1, t);
            const int nu = cryptlink_send(&a, fr, nc, s, sizeof s);
            CHECK(nu > 0 && cryptlink_recv(&b, s, (size_t)nu, o, sizeof o, &on, &kind) == CL_RX_PASS && kind == CD_RX_SEALED, "age: opened (%d)", v);
            cryptlink_state(&b, &u);
            cryptlink_words(&u, ul, sizeof ul, ur, sizeof ur);
            snprintf(uw, sizeof uw, "sealed %04X, OWN %u", (unsigned)u.last_id, (unsigned)u.last_own);
            CHECK(u.last == CD_RX_SEALED && !strncmp(ur, uw, strlen(uw)) && !strstr(ur, "age"), "age: sender's clock %d, ours %d: %s", v & 1, v >> 1, ur);
        }
        cryptlink_clock(&a, 0, t);
        const int nr = cryptlink_send(&a, fr, nc, s, sizeof s);
        CHECK(cryptlink_recv(&b, s, (size_t)nr, o, sizeof o, &on, &kind) == CL_RX_PASS, "age: one more with no send time");
        CHECK(cryptlink_recv(&b, s, (size_t)nr, o, sizeof o, &on, &kind) == CL_RX_DROP && kind == CD_RX_REPLAY, "age: again, a replay");
    }
    cryptlink_clock(&a, 0, 1767225600000ull + 3600000u);
    CHECK(a.tx.now_min == 0u && a.rx.now_min == 0u, "no trusted time: 0, the window alone");
    cryptlink_clock(&a, 1, 1767225600000ull + 3600000u);
    CHECK(a.tx.now_min == 60u && a.rx.now_min == 60u, "trusted time: minutes into tx and rx");
    cryptlink_clock(&b, 1, 1767225600000ull + 3600000u + 11u * 60000u);
    cf.slot = 1;
    cryptlink_config(&a, &cf);
    ns = cryptlink_send(&a, fr, mk(fr, "CQ", "N0CALL-1", NULL, "old one"), s, sizeof s);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_DROP, "11 minutes old: dropped");
    cryptlink_clock(&b, 1, 1767225600000ull + 3600000u + 60000u);
    ns = cryptlink_send(&a, fr, mk(fr, "CQ", "N0CALL-1", NULL, "new one"), s, sizeof s);
    CHECK(cryptlink_recv(&b, s, (size_t)ns, o, sizeof o, &on, &kind) == CL_RX_PASS && info_is(o, on, "new one"), "1 minute old: opened");

    CHECK(cryptlink_unix_ms(2026, 1, 1, 0, 0, 0) == 1767225600000ull && cryptlink_unix_ms(2028, 2, 29, 12, 30, 15) == 1835440215000ull,
          "RTC date to Unix ms");
    CHECK(cryptlink_unix_ms(2026, 13, 1, 0, 0, 0) == 0u && cryptlink_unix_ms(1969, 1, 1, 0, 0, 0) == 0u, "a bad RTC date: 0");
    cryptlink_state(&a, &st);
    CHECK(st.on == 1u && st.slot == 1u && st.id == id1, "state: on, slot 1, its id");
    cf.slot = 0; cf.own = 0;
    cryptlink_config(&a, &cf);
    CHECK(a.cfg.slot == 1u && a.cfg.own == 1u, "slot 0 and OWN 0 fall back to the defaults");

    {
        struct cryptlink_state w = { .on = 1, .slot = 2, .id = 0x3F2A, .last = 2, .last_id = 0x3F2A, .last_own = 12 };
        char lk[16], rl[40];
        cryptlink_words(&w, lk, sizeof lk, rl, sizeof rl);
        CHECK(!strcmp(lk, "Crypt 3F2A") && !strcmp(rl, "sealed 3F2A, OWN 12"), "words: the lock and a sealed receive");
        w.last_own = 255; w.bad_tags = 2;
        cryptlink_words(&w, lk, sizeof lk, rl, sizeof rl);
        CHECK(!strcmp(rl, "sealed 3F2A, OWN 255, 2 failed tags"), "words: a sealed receive and the failed tags: %s", rl);
        w.last_own = 12; w.bad_tags = 0;
        w.last = 3; w.last_id = 0x00AB; w.bad_tags = 2;
        cryptlink_words(&w, lk, sizeof lk, rl, sizeof rl);
        CHECK(!strcmp(rl, "key 00AB not held, 2 failed tags"), "words: key not held and the failed tags");
        w.on = 0; w.last = 0; w.bad_tags = 1;
        cryptlink_words(&w, lk, sizeof lk, rl, sizeof rl);
        CHECK(lk[0] == 0 && !strcmp(rl, "1 failed tag"), "words: Crypt off, no lock; a count alone");
        w.on = 1; w.last = 2; w.last_own = 255; w.bad_tags = 4000000000u;
        cryptlink_words(&w, lk, 5, rl, 12);
        CHECK(!strcmp(lk, "Cryp") && strlen(rl) == 11u, "words: cut to fit");
    }

    /* keyslot-fix: Crypt's key for each Key slot setting 1-4 is slot 0-3's, on send and in its key id */
    {
        static struct cryptlink e;
        struct stub r3 = { 0x2468ACEu, 0 };
        const struct rng_port p3 = { stub_read, &r3 };
        uint8_t mk[32];
        cryptlink_init(&e, &p3);
        for (uint8_t v = 1; v <= KEYSLOT_COUNT; v++) {
            uint16_t idv = 0;
            CHECK(keyslot_clear_all(&io) == KEYSLOT_OK, "setting %u: slots cleared", v);
            memset(mk, 0x40 + v, sizeof mk);
            CHECK(keyslot_set(&io, (uint8_t)(v - 1u), NULL, 0, mk, &idv) == KEYSLOT_OK, "setting %u: slot %u set", v, v - 1u);
            CHECK(cryptlink_keys_reload(&e, &io) == 1, "setting %u: one key held", v);
            struct cryptlink_cfg cv = { 1, v, 0, 12, 0 };
            cryptlink_config(&e, &cv);
            CHECK(cryptlink_key_id(&e) == idv, "setting %u: key id of slot %u", v, v - 1u);
            CHECK(cryptlink_send(&e, fr, n, s, sizeof s) > 0, "setting %u: sealed with slot %u's key", v, v - 1u);
            cv.slot = (uint8_t)(v % KEYSLOT_COUNT + 1u);
            cryptlink_config(&e, &cv);
            CHECK(cryptlink_key_id(&e) == 0u && cryptlink_send(&e, fr, n, s, sizeof s) == CL_REFUSED_KEY,
                  "setting %u: slot %u's key not used", cv.slot, v - 1u);
        }
    }
    printf("test_cryptlink: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
