/* SPDX-License-Identifier: GPL-3.0-or-later
 * dmrboot (the DMR boot block's link messages and store record) over a fake store. Made-up
 * blocks only: random bytes made here, their SHA-256 worked out here and passed in as the
 * forms' table. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dmrboot.h"
#include "fwwriter.h"
#include "oproto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t store[DMRBOOT_FORMS][DMRBOOT_LEN], present[DMRBOOT_FORMS];
static int puts_n, put_fails;
static int put(void *ctx, uint8_t f, const uint8_t rec[DMRBOOT_LEN])
{
    (void)ctx; puts_n++;
    if (put_fails) return -1;
    memcpy(store[f], rec, DMRBOOT_LEN); present[f] = 1; return 0;
}
static int get(void *ctx, uint8_t f, uint8_t rec[DMRBOOT_LEN])
{
    (void)ctx;
    if (!present[f]) return 0;
    memcpy(rec, store[f], DMRBOOT_LEN); return 1;
}

static uint8_t blocks[DMRBOOT_FORMS][DMRBOOT_LEN], hashes[DMRBOOT_FORMS][32];
static const struct dmrboot_io io = { NULL, put, get, (const uint8_t (*)[32])hashes };
static struct dmrboot_rx rx;
static uint8_t out[DMRBOOT_STATE_LEN];

static void reset(void) { memset(store, 0, sizeof store); memset(present, 0, sizeof present); puts_n = put_fails = 0; dmrboot_init(&rx); }
static uint8_t say(uint8_t t, const uint8_t *p, size_t n) { CHECK(dmrboot_answer(&rx, &io, t, p, n, false, out) == DMRBOOT_STATE_LEN); return out[0]; }
static uint8_t begin(uint8_t form, uint16_t len, const uint8_t *sha)
{
    uint8_t p[DMRBOOT_BEGIN_LEN] = { form, (uint8_t)len, (uint8_t)(len >> 8) };
    memcpy(p + 3, sha, 32);
    return say(DMRBOOT_T_BEGIN, p, sizeof p);
}
static uint8_t chunk(const uint8_t *blk, uint16_t off, uint16_t len)
{
    uint8_t p[2 + DMRBOOT_CHUNK_MAX + 1] = { (uint8_t)off, (uint8_t)(off >> 8) };
    memcpy(p + 2, blk + off, len);
    return say(DMRBOOT_T_CHUNK, p, 2u + len);
}
/* the whole block in chunks of step; the first refusal */
static uint8_t send_all(const uint8_t *blk, uint16_t step)
{
    for (uint16_t off = 0; off < DMRBOOT_LEN; off = (uint16_t)(off + step)) {
        uint16_t n = (uint16_t)(DMRBOOT_LEN - off < step ? DMRBOOT_LEN - off : step);
        uint8_t r = chunk(blk, off, n);
        if (r) return r;
    }
    return say(DMRBOOT_T_END, NULL, 0);
}
static int nothing_stored(void) { return !present[0] && !present[1] && !present[2] && !present[3] && rx.form == DMRBOOT_NONE; }

int main(void)
{
    srand(171);
    for (unsigned f = 0; f < DMRBOOT_FORMS; f++) {
        for (unsigned i = 0; i < DMRBOOT_LEN; i++) blocks[f][i] = (uint8_t)rand();
        fw_sha256_t s; fw_sha256_init(&s); fw_sha256_update(&s, blocks[f], DMRBOOT_LEN); fw_sha256_final(&s, hashes[f]);
    }
    /* the compiled table is the design's (docs/dmr-design.md): its first and last bytes */
    CHECK(dmrboot_hashes[0][0] == 0x74 && dmrboot_hashes[0][31] == 0x9a && dmrboot_hashes[3][0] == 0x53 && dmrboot_hashes[3][31] == 0xff);

    /* forms 0 and 3 stored whole, in chunks of 512 and of 300; the status read */
    reset();
    CHECK(say(DMRBOOT_T_STATE, NULL, 0) == DMRBOOT_OK && out[1] == DMRBOOT_NONE && out[4] == 4 && !out[5] && !out[8]);
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && out[1] == 0 && out[2] == 0 && out[3] == 0);
    CHECK(send_all(blocks[0], 512) == DMRBOOT_OK && present[0] && !memcmp(store[0], blocks[0], DMRBOOT_LEN));
    CHECK(begin(3, DMRBOOT_LEN, hashes[3]) == DMRBOOT_OK && chunk(blocks[3], 0, 300) == DMRBOOT_OK && out[1] == 3 && out[2] == 44 && out[3] == 1);
    CHECK(send_all(blocks[3], 300) == DMRBOOT_ORDER);   /* offset 0 again: out of order, dropped */
    CHECK(begin(3, DMRBOOT_LEN, hashes[3]) == DMRBOOT_OK && send_all(blocks[3], 300) == DMRBOOT_OK && present[3]);
    CHECK(say(DMRBOOT_T_STATE, NULL, 0) == DMRBOOT_OK && out[1] == DMRBOOT_NONE && out[2] == 0 && out[3] == 0);
    CHECK(out[5] == (DMRBOOT_STORED | DMRBOOT_HASH_OK) && out[6] == 0 && out[7] == 0 && out[8] == (DMRBOOT_STORED | DMRBOOT_HASH_OK));
    uint8_t rec[DMRBOOT_LEN];
    CHECK(dmrboot_get(&io, 3, rec) == 1 && !memcmp(rec, blocks[3], DMRBOOT_LEN) && dmrboot_get(&io, 1, rec) == 0 && dmrboot_get(&io, 4, rec) == 0);
    /* a stored record that no longer checks: stored, hash not ok, and not given to the module */
    store[0][100] ^= 1;
    dmrboot_init(&rx);
    CHECK(say(DMRBOOT_T_STATE, NULL, 0) == DMRBOOT_OK && out[5] == DMRBOOT_STORED && dmrboot_get(&io, 0, rec) == 0);
    /* a BEGIN as the first message after a start, and the chunk after it: the stored forms' flags (review 3) */
    dmrboot_init(&rx);
    CHECK(begin(3, DMRBOOT_LEN, hashes[3]) == DMRBOOT_OK && out[5] == DMRBOOT_STORED && out[8] == (DMRBOOT_STORED | DMRBOOT_HASH_OK));
    CHECK(chunk(blocks[3], 0, 512) == DMRBOOT_OK && out[1] == 3 && out[5] == DMRBOOT_STORED && out[8] == (DMRBOOT_STORED | DMRBOOT_HASH_OK));
    dmrboot_init(&rx);

    /* a wrong length, a wrong hash, an unknown form: refused at BEGIN, nothing stored */
    reset();
    CHECK(begin(0, DMRBOOT_LEN - 1, hashes[0]) == DMRBOOT_LENGTH && nothing_stored());
    CHECK(begin(0, DMRBOOT_LEN + 1, hashes[0]) == DMRBOOT_LENGTH && nothing_stored());
    CHECK(begin(0, DMRBOOT_LEN, hashes[3]) == DMRBOOT_HASH && nothing_stored());
    CHECK(begin(4, DMRBOOT_LEN, hashes[0]) == DMRBOOT_FORM && begin(0xFF, DMRBOOT_LEN, hashes[0]) == DMRBOOT_FORM && nothing_stored());
    CHECK(chunk(blocks[0], 0, 512) == DMRBOOT_IDLE && say(DMRBOOT_T_END, NULL, 0) == DMRBOOT_IDLE && nothing_stored() && puts_n == 0);
    /* chunks out of order: a gap, then a repeat; each drops the transfer and END has nothing to store */
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK);
    CHECK(chunk(blocks[0], 1024, 512) == DMRBOOT_ORDER && out[1] == DMRBOOT_NONE && chunk(blocks[0], 512, 512) == DMRBOOT_IDLE);
    CHECK(say(DMRBOOT_T_END, NULL, 0) == DMRBOOT_IDLE && nothing_stored() && puts_n == 0);
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_ORDER && nothing_stored());
    /* the bytes don't match the hash given: refused at END */
    {
        uint8_t bad[DMRBOOT_LEN];
        memcpy(bad, blocks[0], DMRBOOT_LEN); bad[2047] ^= 0x80;
        CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && send_all(bad, 512) == DMRBOOT_HASH && nothing_stored() && puts_n == 0);
    }
    /* too few bytes, too many, empty and oversized chunks, an END or STATE with a payload */
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK && say(DMRBOOT_T_END, NULL, 0) == DMRBOOT_LENGTH && nothing_stored());
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK && chunk(blocks[0], 512, 512) == DMRBOOT_OK
          && chunk(blocks[0], 1024, 512) == DMRBOOT_OK && chunk(blocks[0], 1536, 500) == DMRBOOT_OK && chunk(blocks[0], 2036, 12) == DMRBOOT_OK);
    {
        uint8_t p[2 + DMRBOOT_CHUNK_MAX + 1] = { 0 };
        reset();
        CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK && chunk(blocks[0], 512, 512) == DMRBOOT_OK
              && chunk(blocks[0], 1024, 512) == DMRBOOT_OK && chunk(blocks[0], 1536, 500) == DMRBOOT_OK);
        p[0] = (uint8_t)(2036 & 0xFF); p[1] = (uint8_t)(2036 >> 8);
        CHECK(say(DMRBOOT_T_CHUNK, p, 2 + 13) == DMRBOOT_LENGTH && nothing_stored());   /* one byte past the end */
        CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && say(DMRBOOT_T_CHUNK, p, 2) == DMRBOOT_BAD && out[1] == DMRBOOT_NONE);
        CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && say(DMRBOOT_T_CHUNK, p, sizeof p) == DMRBOOT_BAD);
        CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && say(DMRBOOT_T_END, p, 1) == DMRBOOT_BAD && nothing_stored());
        CHECK(say(DMRBOOT_T_BEGIN, p, DMRBOOT_BEGIN_LEN - 1) == DMRBOOT_BAD && say(DMRBOOT_T_STATE, p, 1) == DMRBOOT_BAD);
        CHECK(say(0x99, NULL, 0) == DMRBOOT_BAD && nothing_stored() && puts_n == 0);
    }
    /* transmitting: refused, the transfer dropped, nothing stored; the status read still answers */
    reset();
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && chunk(blocks[0], 0, 512) == DMRBOOT_OK);
    CHECK(dmrboot_answer(&rx, &io, DMRBOOT_T_CHUNK, NULL, 0, true, out) == DMRBOOT_STATE_LEN && out[0] == DMRBOOT_BUSY && nothing_stored());
    CHECK(dmrboot_answer(&rx, &io, DMRBOOT_T_STATE, NULL, 0, true, out) == DMRBOOT_STATE_LEN && out[0] == DMRBOOT_OK);
    /* the store fails: said so, and the status shows nothing stored */
    put_fails = 1;
    CHECK(begin(0, DMRBOOT_LEN, hashes[0]) == DMRBOOT_OK && send_all(blocks[0], 512) == DMRBOOT_STORE && puts_n == 1 && out[5] == 0 && nothing_stored());

    /* the link carries the payloads as they are; the types are oproto's and DMRBOOT_STATE alone needs no control */
    {
        uint8_t p[DMRBOOT_BEGIN_LEN] = { 3, 0x00, 0x08 }, enc[64];
        memcpy(p + 3, hashes[3], 32);
        struct oproto_msg m = { .type = OP_DMRBOOT_BEGIN }, d;
        m.u.dmrboot.data = p; m.u.dmrboot.len = sizeof p;
        CHECK((int)OP_DMRBOOT_BEGIN == (int)DMRBOOT_T_BEGIN && (int)OP_DMRBOOT_CHUNK == (int)DMRBOOT_T_CHUNK
              && (int)OP_DMRBOOT_END == (int)DMRBOOT_T_END && (int)OP_DMRBOOT_STATE == (int)DMRBOOT_T_STATE);
        CHECK(oproto_msg_encode(&m, enc, sizeof enc) == (int)sizeof p && !memcmp(enc, p, sizeof p));
        CHECK(oproto_msg_decode(OP_DMRBOOT_BEGIN, enc, sizeof p, &d) == OPE_OK && d.u.dmrboot.len == sizeof p && !memcmp(d.u.dmrboot.data, p, sizeof p));
        CHECK(oproto_needs_control(&m));
        m.type = OP_DMRBOOT_END; m.u.dmrboot.len = 0; m.u.dmrboot.data = NULL;
        CHECK(oproto_msg_encode(&m, enc, sizeof enc) == 0 && oproto_needs_control(&m));
        CHECK(oproto_msg_decode(OP_DMRBOOT_END, enc, 0, &d) == OPE_OK && d.u.dmrboot.len == 0);
        m.type = OP_DMRBOOT_STATE;
        CHECK(!oproto_needs_control(&m));
    }

    printf("dmrboot: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
