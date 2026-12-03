/* test_cryptdata: hop-crypt test 5 (data: a round trip per use; one flipped
 * bit or a moved address fails) and test 3's data half (a new session per
 * message, an RNG fault refuses, a replay is dropped). RFC 8439's AEAD vector
 * from test/vectors/crypt.json goes through the frame's nonce. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ax25.h"
#include "cryptdata.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* RNG stub: xorshift words, or a seed fault */
struct stub { uint32_t x; int fault; };
static int stub_read(void *ctx, uint32_t *out)
{
    struct stub *s = ctx;
    if (s->fault)
        return RNG_SEED;
    s->x ^= s->x << 13; s->x ^= s->x >> 17; s->x ^= s->x << 5;
    *out = s->x;
    return RNG_OK;
}

/* key store stub */
static uint8_t store[KEYSLOT_COUNT][KEYSLOT_REC];
static int st_put(void *c, uint8_t slot, const uint8_t rec[KEYSLOT_REC])
{
    (void)c;
    if (slot >= KEYSLOT_COUNT) return -1;
    memcpy(store[slot], rec, KEYSLOT_REC);
    return 0;
}
static int st_get(void *c, uint8_t slot, uint8_t rec[KEYSLOT_REC])
{
    (void)c;
    if (slot >= KEYSLOT_COUNT) return -1;
    memcpy(rec, store[slot], KEYSLOT_REC);
    return store[slot][0] ? 1 : 0;
}

static int hexfield(const char *line, const char *name, uint8_t *out, size_t cap)
{
    char key[32];
    snprintf(key, sizeof key, "\"%s\": \"", name);
    const char *p = strstr(line, key);
    if (!p) return -1;
    p += strlen(key);
    size_t n = 0;
    while (p[0] && p[0] != '"' && p[1] && n < cap) {
        unsigned v;
        if (sscanf(p, "%2x", &v) != 1) return -1;
        out[n++] = (uint8_t)v;
        p += 2;
    }
    return (int)n;
}

static struct ax25_frame air(const struct ax25_frame *f)   /* through the wire format and back */
{
    uint8_t raw[AX25_FRAME_MAX];
    struct ax25_frame g;
    memset(&g, 0, sizeof g);
    size_t n = ax25_encode(f, raw, sizeof raw);
    CHECK(n > 0 && ax25_decode(raw, n, &g), "ax25 round trip");
    return g;
}

/* chunks back into a message: the plaintext is wiped when a message is dropped */
static void t_msg_wipe(void)
{
    static struct cryptdata_msg m;
    static const uint8_t zero[CRYPTDATA_PT_MAX];
    struct cryptdata_out o;
    uint8_t text[4];
    memset(&m, 0, sizeof m);
    memset(&o, 0, sizeof o);
    o.kind = CD_RX_SEALED; o.session = 1; o.id = 0x3F2A; o.own = 1; o.chunks = 1; o.chunk = 0; o.len = 6;
    memcpy(o.pt, "secret", 6);
    CHECK(cryptdata_msg_add(&m, &o, text, sizeof text) == 0 && m.have == 0 && !memcmp(m.buf[0], zero, sizeof zero),
          "msg: a message too long for the buffer is dropped and wiped");
    o.session = 2; o.chunks = 2; o.chunk = 0;
    CHECK(cryptdata_msg_add(&m, &o, text, sizeof text) == 0 && m.have == 1u, "msg: first chunk of two held");
    o.session = 3; o.chunk = 1; o.len = 2;
    memcpy(o.pt, "BB", 2);
    CHECK(cryptdata_msg_add(&m, &o, text, sizeof text) == 0 && m.have == 2u && !memcmp(m.buf[0], zero, sizeof zero),
          "msg: a new session wipes the unfinished message");
}

/* review-29 F7: an open refused for a short buffer leaves no plaintext there */
static void v3_short(void)
{
    static struct cryptdata_keys ks;
    static uint8_t pt[2000], ct[CRYPTDATA_V3_SEALED(2000)], out[1500];
    uint8_t master[32], hdr[CRYPTDATA_HDR];
    uint16_t id;
    memset(master, 0x42, sizeof master);
    cryptdata_key_set(&ks.k[0], 0, master);
    memset(pt, 'S', sizeof pt);
    cryptdata_v3_header(hdr, &ks.k[0], 99);
    long n = cryptdata_v3_seal(ct, sizeof ct, &ks.k[0], 99, "VE1AAA", "VE1BBB", pt, sizeof pt);
    long m = cryptdata_v3_open(out, sizeof out, &ks, hdr, "VE1AAA", "VE1BBB", ct, (size_t)n, &id);
    int left = 0;
    for (size_t i = 0; i < sizeof out; i++) left += out[i] == 'S';
    CHECK(n == (long)sizeof ct && m == CD_ERR_LEN && left == 0, "v3: a refused open left %d plaintext bytes (%ld)", left, m);
}

int main(int argc, char **argv)
{
    v3_short();
    const char *vec = argc > 1 ? argv[1] : "test/vectors/crypt.json";
    struct stub st = { 0x9E3779B9u, 0 };
    struct cryptdata_tx tx = { { stub_read, &st }, { 0 }, 0 };
    struct keyslot_io io = { st_put, st_get, NULL };
    static struct cryptdata_keys K, C;
    static struct cryptdata_rx rx, rs;
    static struct cryptdata_out o;
    static struct cryptdata_msg msg;
    static struct ax25_frame f, g, fs[CRYPTDATA_CHUNKS_MAX];
    static uint8_t text[CRYPTDATA_MSG_MAX], back[CRYPTDATA_MSG_MAX];
    uint8_t m1[32], m2[32], sub[32];
    uint16_t id1 = 0, id2 = 0;

    for (size_t i = 0; i < sizeof text; i++)
        text[i] = (uint8_t)(' ' + i * 7 % 95);
    memset(m1, 0x11, 32);
    memset(m2, 0x22, 32);

    /* keys from the store: the data sub-key, never the master */
    CHECK(keyslot_set(&io, 0, (const uint8_t *)"net", 3, m1, &id1) == KEYSLOT_OK, "slot 1 set");
    CHECK(keyslot_set(&io, 2, (const uint8_t *)"two", 3, m2, &id2) == KEYSLOT_OK, "slot 3 set");
    CHECK(cryptdata_keys_load(&K, &io) == 2, "two keys held");
    crypt_subkey(sub, m1, CRYPT_SUB_DATA);
    CHECK(K.k[0].present && K.k[0].id == id1 && !memcmp(K.k[0].key, sub, 32) &&
          memcmp(K.k[0].key, m1, 32) != 0, "slot 1 holds the data key and id");
    CHECK(K.k[2].present && K.k[2].slot == 2 && K.k[2].id == id2 && !K.k[1].present, "slot 3 held, 2 empty");
    const struct cryptdata_key *k1 = &K.k[0];
    cryptdata_rx_init(&rx, 12, 0);

    /* 1. plain frame round trip, through the AX.25 wire format */
    CHECK(ax25_ui(&f, "CQ", "N0CALL", NULL, (const uint8_t *)"", 0), "ui");
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 40) == CD_OK && f.info_len == 27 + 7 + 40, "plain seal: 34 bytes more");
    CHECK(f.info[0] == 0x20 && f.info[1] == (id1 >> 8) && f.info[2] == (id1 & 0xFF), "header: version, slot, key id");
    g = air(&f);
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_SEALED && o.own == 7 && o.target == 0 && o.for_us &&
          o.len == 40 && !memcmp(o.pt, text, 40) && o.id == id1 && o.slot == 0 && rx.last_own == 7 &&
          rx.last == CD_RX_SEALED && rx.last_id == id1, "plain open");

    /* 2. APRS-style: printable, digipeater path rewrites don't matter */
    CHECK(cryptdata_aprs_seal(&f, "N0CALL", "WIDE1-1", &tx, k1, 7, 12, text, 60) == CD_OK &&
          !memcmp(f.info, "{{S", 3) && !strcmp(f.dest.call, "APZ171"), "aprs seal");
    int printable = 1;
    for (size_t i = 0; i < f.info_len; i++)
        printable &= f.info[i] >= 33 && f.info[i] <= 123;
    CHECK(printable && f.info_len == 3 + 94 / 4 * 5 + 3, "aprs info printable, %u characters", f.info_len);
    g = air(&f);
    g.digi[0].bit7 = true;
    strcpy(g.digi[0].call, "WIDE1");
    g.digi[0].ssid = 0;
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_SEALED && o.target == 12 && o.for_us &&
          o.len == 60 && !memcmp(o.pt, text, 60), "aprs open after a digipeater");
    CHECK(cryptdata_aprs_seal(&f, "N0CALL", NULL, &tx, k1, 7, 0, text, CRYPTDATA_APRS_PT_MAX) == CD_OK &&
          f.info_len <= AX25_INFO_MAX, "aprs largest fits");
    CHECK(cryptdata_aprs_seal(&f, "N0CALL", NULL, &tx, k1, 7, 0, text, CRYPTDATA_APRS_PT_MAX + 1) == CD_ERR_LEN, "aprs too long");

    /* 3. chat, one frame */
    CHECK(cryptdata_chat_seal(fs, CRYPTDATA_CHUNKS_MAX, "N1CALL", "N0CALL", NULL, &tx, k1, 7, 12,
                              (const char *)text, 50) == 1, "chat seal");
    g = air(&fs[0]);
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_SEALED && cryptdata_msg_add(&msg, &o, back, sizeof back) == 50 &&
          !memcmp(back, text, 50), "chat open");

    /* 4. a message spanning chunks, received out of order; a repeated chunk dropped */
    CHECK(cryptdata_chat_seal(fs, CRYPTDATA_CHUNKS_MAX, "N1CALL", "N0CALL", "WIDE2-2", &tx, k1, 7, 0,
                              (const char *)text, 600) == 3, "chat 600 bytes: 3 frames");
    static const int order[3] = { 2, 0, 1 };
    size_t got = 0;
    for (int i = 0; i < 3; i++) {
        g = air(&fs[order[i]]);
        CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_SEALED && o.chunk == order[i] && o.chunks == 3, "chunk %d", order[i]);
        got = cryptdata_msg_add(&msg, &o, back, sizeof back);
        CHECK(i == 2 || got == 0, "not whole before the last");
    }
    CHECK(got == 600 && !memcmp(back, text, 600), "chat 600 bytes back");
    g = air(&fs[1]);
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_REPLAY && rx.replays == 1, "repeated chunk dropped");
    CHECK(cryptdata_chat_seal(fs, CRYPTDATA_CHUNKS_MAX, "N1CALL", "N0CALL", NULL, &tx, k1, 7, 0,
                              (const char *)text, CRYPTDATA_MSG_MAX) == 16, "chat 16 chunks");
    CHECK(cryptdata_chat_seal(fs, CRYPTDATA_CHUNKS_MAX, "N1CALL", "N0CALL", NULL, &tx, k1, 7, 0,
                              (const char *)text, CRYPTDATA_MSG_MAX + 1) == CD_ERR_LEN, "chat too long");

    /* 5. one flipped bit anywhere: not opened (version: clear; key id: unknown; else failed tag) */
    CHECK(ax25_ui(&f, "CQ", "N0CALL", NULL, (const uint8_t *)"", 0) &&
          cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 40) == CD_OK, "flip seal");
    uint32_t bad0 = rx.bad_tags, nbad = 0, wrong = 0;
    for (size_t i = 0; i < f.info_len; i++)
        for (int b = 0; b < 8; b++) {
            g = f;
            g.info[i] ^= (uint8_t)(1u << b);
            uint16_t gid = (uint16_t)(g.info[1] << 8 | g.info[2]);
            int want = (i == 0 && b >= 4) ? CD_RX_CLEAR
                     : ((i == 1 || i == 2) && gid != id1 && gid != id2) ? CD_RX_UNKNOWN : CD_RX_BADTAG;
            nbad += want == CD_RX_BADTAG;
            if (cryptdata_ax25_open(&rx, &K, &g, &o) != want || o.len)
                wrong++;
        }
    CHECK(wrong == 0 && rx.bad_tags - bad0 == nbad && nbad == (uint32_t)(f.info_len - 2) * 8u - 4u,
          "flipped bits: %u wrong, %u failed tags", wrong, nbad);
    CHECK(cryptdata_ax25_open(&rx, &K, &f, &o) == CD_RX_SEALED, "unflipped still opens");

    /* 6. a moved address fails */
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 40) == CD_OK, "move seal");
    g = f; strcpy(g.dest.call, "N1CALL");
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_BADTAG, "other destination fails");
    g = f; g.src.ssid = 9;
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_BADTAG, "other source SSID fails");
    CHECK(cryptdata_ax25_open(&rx, &K, &f, &o) == CD_RX_SEALED, "own addresses open");

    /* 7. a key not held: unknown id */
    cryptdata_key_set(&C.k[0], 0, m2);
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 10) == CD_OK, "seal for C");
    uint32_t unk0 = rx.unknown;
    CHECK(cryptdata_ax25_open(&rx, &C, &f, &o) == CD_RX_UNKNOWN && o.id == id1 && rx.last_id == id1 &&
          rx.unknown == unk0 + 1 && o.len == 0, "unknown id");

    /* hc-fix, finding 5 and nit 7: frame version 2; control and PID in the tag */
    {
        struct cryptdata_rx r2; struct ax25_frame h;
        CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 20) == CD_OK && (f.info[0] >> 4) == 2u, "v2: version 2");
        h = f; h.pid = 0xCF; cryptdata_rx_init(&r2, 9, 0);
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_BADTAG, "v2: another PID fails the tag");
        h = f; h.control = 0x13; cryptdata_rx_init(&r2, 9, 0);
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_BADTAG, "v2: another control fails the tag");
        h = f; h.info[0] = (uint8_t)(0x10u | (h.info[0] & 0x0Fu)); cryptdata_rx_init(&r2, 9, 0);
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) != CD_RX_SEALED, "v2: a version 1 frame refused");
        tx.now_min = 500000u;
        CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 20) == CD_OK, "v2: sealed at minute 500000");
        cryptdata_rx_init(&r2, 9, 0); r2.now_min = 500011u; h = f;
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_REPLAY && r2.stale == 1u, "v2: 11 minutes old dropped");
        r2.now_min = 499997u;
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_REPLAY && r2.stale == 2u, "v2: 3 minutes ahead dropped");
        r2.now_min = 499998u;
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_SEALED && o.len == 20, "v2: 2 minutes ahead taken");
        cryptdata_rx_init(&r2, 9, 0); r2.now_min = 500010u;
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_SEALED, "v2: 10 minutes old taken");
        cryptdata_rx_init(&r2, 9, 0);
        CHECK(cryptdata_ax25_open(&r2, &K, &h, &o) == CD_RX_SEALED, "v2: no clock, the window alone");
        tx.now_min = 0;
        CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 20) == CD_OK, "v2: sealed with no clock");
        cryptdata_rx_init(&r2, 9, 0); r2.now_min = 900000u;
        CHECK(cryptdata_ax25_open(&r2, &K, &f, &o) == CD_RX_SEALED, "v2: a sender with no clock, the window alone");
    }
    /* 8. replays: a repeat dropped; the window holds the last 64 sessions */
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, 20) == CD_OK, "replay seal");
    uint32_t rep0 = rx.replays;
    CHECK(cryptdata_ax25_open(&rx, &K, &f, &o) == CD_RX_SEALED, "first heard");
    CHECK(cryptdata_ax25_open(&rx, &K, &f, &o) == CD_RX_REPLAY && rx.replays == rep0 + 1 && o.len == 0, "repeat dropped");
    static struct cryptdata_rx rw;
    cryptdata_rx_init(&rw, 12, 0);
    CHECK(cryptdata_ax25_open(&rw, &K, &f, &o) == CD_RX_SEALED, "fresh window");
    for (int i = 0; i < 63; i++) {
        CHECK(ax25_ui(&g, "CQ", "N0CALL", NULL, (const uint8_t *)"", 0) &&
              cryptdata_ax25_seal(&g, &tx, k1, 7, 0, text, 5) == CD_OK &&
              cryptdata_ax25_open(&rw, &K, &g, &o) == CD_RX_SEALED, "session %d", i);
    }
    CHECK(cryptdata_ax25_open(&rw, &K, &f, &o) == CD_RX_REPLAY, "64th back still dropped");
    CHECK(cryptdata_ax25_seal(&g, &tx, k1, 7, 0, text, 5) == CD_OK &&
          cryptdata_ax25_open(&rw, &K, &g, &o) == CD_RX_SEALED, "65th session");
    CHECK(cryptdata_ax25_open(&rw, &K, &f, &o) == CD_RX_SEALED, "65 back: out of the window");

    /* 9. an RNG fault refuses to seal, each use */
    st.fault = 1;
    uint32_t f0 = tx.sess.faults;
    g.info_len = 0;
    CHECK(cryptdata_ax25_seal(&g, &tx, k1, 7, 0, text, 5) == CD_ERR_RNG && g.info_len == 0, "plain refused");
    CHECK(cryptdata_aprs_seal(&g, "N0CALL", NULL, &tx, k1, 7, 0, text, 5) == CD_ERR_RNG, "aprs refused");
    CHECK(cryptdata_chat_seal(fs, 4, "CQ", "N0CALL", NULL, &tx, k1, 7, 0, (const char *)text, 5) == CD_ERR_RNG, "chat refused");
    CHECK(tx.sess.faults == f0 + 3, "faults counted");
    st.fault = 0;

    /* 10. Crypt receive "sealed only" drops clear frames */
    cryptdata_rx_init(&rs, 12, 1);
    CHECK(ax25_ui(&g, "CQ", "N0CALL", NULL, (const uint8_t *)"hello", 5), "clear frame");
    CHECK(cryptdata_ax25_open(&rx, &K, &g, &o) == CD_RX_CLEAR, "clear and sealed: clear passes");
    CHECK(cryptdata_ax25_open(&rs, &K, &g, &o) == CD_RX_CLEAR_DROPPED && rs.clear_dropped == 1, "sealed only: clear dropped");
    CHECK(cryptdata_ax25_seal(&g, &tx, k1, 7, 0, text, 5) == CD_OK &&
          cryptdata_ax25_open(&rs, &K, &g, &o) == CD_RX_SEALED, "sealed only: sealed passes");

    /* 11. a new session per message; 12. the Target ID */
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 99, text, 20) == CD_OK &&
          cryptdata_ax25_seal(&g, &tx, k1, 7, 99, text, 20) == CD_OK &&
          memcmp(f.info + 3, g.info + 3, 8) != 0 && memcmp(f.info + 11, g.info + 11, 23) != 0, "new session per message");
    CHECK(cryptdata_ax25_open(&rx, &K, &f, &o) == CD_RX_SEALED && o.target == 99 && !o.for_us, "target 99 not for OWN 12");

    /* 13. bad arguments */
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 0, 0, text, 5) == CD_ERR_ARG, "OWN ID 0");
    CHECK(cryptdata_ax25_seal(&f, &tx, &K.k[1], 7, 0, text, 5) == CD_ERR_KEY, "empty slot");
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, CRYPTDATA_PT_MAX + 1) == CD_ERR_LEN, "too long");
    CHECK(cryptdata_ax25_seal(&f, &tx, k1, 7, 0, text, CRYPTDATA_PT_MAX) == CD_OK && f.info_len == AX25_INFO_MAX, "largest fills 256");

    /* 14. base91 */
    for (size_t n = 1; n <= 9; n++) {
        char s91[16];
        uint8_t d[12];
        size_t e = cryptdata_b91_enc(s91, sizeof s91, text + 3 * n, n);
        CHECK(e == n / 4 * 5 + (n % 4 ? n % 4 + 1 : 0) && cryptdata_b91_dec(d, sizeof d, s91, e) == n &&
              !memcmp(d, text + 3 * n, n), "base91 %zu", n);
    }
    CHECK(cryptdata_b91_dec(sub, sizeof sub, "ab}de", 5) == 0 && cryptdata_b91_dec(sub, sizeof sub, "{{{{{", 5) == 0,
          "base91 refuses a bad character and a value past 32 bits");

    /* 15. RFC 8439 2.8.2 AEAD through the frame's nonce (session, counter) */
    FILE *fp = fopen(vec, "r");
    CHECK(fp != NULL, "open %s", vec);
    int n_aead = 0;
    char line[4096];
    while (fp && fgets(line, sizeof line, fp)) {
        static uint8_t key[32], nonce[12], ad[64], pt[512], ct[512], tag[16], out[512], gtag[16];
        if (!strstr(line, "\"kind\": \"aead\""))
            continue;
        int kn = hexfield(line, "key", key, 32), nn = hexfield(line, "nonce", nonce, 12);
        int an = hexfield(line, "ad", ad, 64), pn = hexfield(line, "pt", pt, 512);
        int cn = hexfield(line, "ct", ct, 512), tn = hexfield(line, "tag", tag, 16);
        uint64_t s = 0;
        for (int j = 0; j < 8; j++)
            s = s << 8 | nonce[j];
        uint32_t c = (uint32_t)nonce[8] << 24 | (uint32_t)nonce[9] << 16 | (uint32_t)nonce[10] << 8 | nonce[11];
        CHECK(kn == 32 && nn == 12 && an > 0 && pn > 0 && cn == pn && tn == 16, "aead fields");
        cryptdata_aead(out, gtag, key, s, c, ad, (size_t)an, pt, (size_t)pn);
        CHECK(!memcmp(out, ct, (size_t)pn) && !memcmp(gtag, tag, 16), "aead vector through the frame's nonce");
        n_aead++;
    }
    if (fp)
        fclose(fp);
    CHECK(n_aead == 1, "one aead vector, %d", n_aead);

    cryptdata_keys_wipe(&K);
    CHECK(!K.k[0].present && K.k[0].key[0] == 0, "keys wiped");

    t_msg_wipe();

    printf("test_cryptdata: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
