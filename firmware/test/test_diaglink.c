/* The link's DIAG and RESTART rules (fwupdate/diaglink.c): one sector's SHA-256 a slice at a time, refused
 * and dropped while keyed; RESTART's refusals in order, the short wait for its answer, the last look before it. */
#include <stdio.h>
#include <string.h>
#include "diaglink.h"
#include "fwwriter.h"
#include "oproto.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); fails++; } } while (0)

static uint32_t reads, lo, hi, bad_at;
static uint8_t byte_at(uint32_t a) { return (uint8_t)(a * 31u + (a >> 9) + (a >> 17)); }
static int rd(uint32_t a, uint32_t out[8])
{
    if (!reads || a < lo) lo = a;
    if (!reads || a > hi) hi = a;
    reads++;
    if (a == bad_at) return 0;
    uint8_t b[32];
    for (unsigned i = 0; i < 32; i++) b[i] = byte_at(a + i);
    memcpy(out, b, 32);
    return 1;
}

static void want(uint8_t sector, uint8_t out[32])
{
    fw_sha256_t s;
    fw_sha256_init(&s);
    for (uint32_t i = 0; i < DL_SECTOR; i++) { const uint8_t b = byte_at(0x08000000u + sector * DL_SECTOR + i); fw_sha256_update(&s, &b, 1); }
    fw_sha256_final(&s, out);
}

static void t_hash(void)
{
    static const uint8_t sectors[] = { 0, 1, 9, 10, 14, 15 };
    static dl_hash_t h;
    uint8_t out[32], w[32];
    for (unsigned k = 0; k < sizeof sectors; k++) {
        reads = 0;
        CHECK(dl_hash_start(&h, sectors[k], 0, 7) == 0 && h.busy, "hash: starts");
        CHECK(reads == 0, "hash: the start reads nothing");
        int passes = 0, r;
        do {
            const uint32_t before = reads;
            memset(out, 0xEE, sizeof out);
            r = dl_hash_step(&h, rd, 0, 7, out);
            passes++;
            CHECK((reads - before) * 32u <= DL_HASH_STEP, "hash: a pass reads one slice at most");
        } while (r == DL_MORE && passes < 1000);
        want(sectors[k], w);
        CHECK(r == DL_DONE && !h.busy && !memcmp(out, w, 32), "hash: the sector's SHA-256");
        CHECK(passes == (int)(DL_SECTOR / DL_HASH_STEP), "hash: 128 KB over 16 passes");
        CHECK(lo == 0x08000000u + sectors[k] * DL_SECTOR && hi == lo + DL_SECTOR - 32u && reads == DL_SECTOR / 32u, "hash: that sector only");
    }
    CHECK(dl_hash_step(&h, rd, 0, 0, out) == DL_IDLE, "hash: none under way");
    CHECK(dl_hash_start(&h, 16, 0, 0) == OPE_BAD_VALUE && !h.busy, "hash: no sector 16");
    CHECK(dl_hash_start(&h, 14, 1, 0) == OPE_BUSY && !h.busy, "hash: refused while keyed");
    CHECK(dl_hash_start(&h, 14, 0, 0) == 0 && dl_hash_start(&h, 15, 0, 9) == OPE_BUSY && h.sector == 14, "hash: a second one waits its turn");
    reads = 0;
    CHECK(dl_hash_step(&h, rd, 1, 0, out) == DL_KEYED && !h.busy && reads == 0, "hash: a key-up drops it, nothing read");
    bad_at = 0x08000000u + 12u * DL_SECTOR + 9000u / 32u * 32u;
    CHECK(dl_hash_start(&h, 12, 0, 0) == 0 && dl_hash_step(&h, rd, 0, 0, out) == DL_MORE, "hash: up to the bad word");
    CHECK(dl_hash_step(&h, rd, 0, 0, out) == DL_UNREADABLE && !h.busy, "hash: a word that doesn't read ends it");
    bad_at = 0;
    /* review-358 M2: a program or an erase of the sector between two slices, the last two too, ends it: never a hash of
     * old and new bytes */
    for (int at = 0; at < (int)(DL_SECTOR / DL_HASH_STEP); at++) {
        int r = DL_MORE;
        CHECK(dl_hash_start(&h, 12, 0, 41) == 0, "hash: starts at the count");
        for (int i = 0; i < at; i++) r = dl_hash_step(&h, rd, 0, 41, out);
        reads = 0;
        CHECK(r == DL_MORE && dl_hash_step(&h, rd, 0, 42, out) == DL_CHANGED && !h.busy && reads == 0, "hash: a write to the sector ends it");
    }
}

static void t_restart(void)
{
    const dl_env_t ok = { .near = 1 };
    dl_env_t e = ok;
    CHECK(dl_restart_ask(&ok, 0) == 0 && dl_restart_ask(&ok, 1) == 0, "restart: with the save and without");
    CHECK(dl_restart_ask(&ok, 2) == OPE_BAD_VALUE, "restart: 2 is only an answer");
    e.near = 0; CHECK(dl_restart_ask(&e, 0) == OPE_LINK_REFUSED && dl_restart_ask(&e, 1) == OPE_LINK_REFUSED, "restart: only with somebody near the radio");
    e = ok; e.moving = 1; CHECK(dl_restart_ask(&e, 0) == OPE_BUSY, "restart: a channel request waits, so the save would miss it");
    CHECK(dl_restart_ask(&e, 1) == 0, "restart: without the save there is nothing to miss");
    e = ok; e.keyed = 1; CHECK(dl_restart_ask(&e, 1) == OPE_BUSY, "restart: refused while keyed");
    e = ok; e.pending = 1; CHECK(dl_restart_ask(&e, 1) == OPE_BUSY, "restart: refused while a key-up waits");
    e = ok; e.asking = 1; CHECK(dl_restart_ask(&e, 0) == OPE_BUSY, "restart: refused while the update's question is up");

    dl_restart_t r = { 0 };
    CHECK(dl_restart_poll(&r, &ok, 5000) == DL_R_NONE, "restart: none asked");
    dl_restart_arm(&r, 0xFFFFFFF0u, 9);
    CHECK(dl_restart_ask(&ok, 0) == 0 && r.armed && r.seq == 9, "restart: armed");
    CHECK(dl_restart_poll(&r, &ok, 0xFFFFFFF0u) == DL_R_NONE, "restart: the answer goes first");
    CHECK(dl_restart_poll(&r, &ok, 0xFFFFFFF0u + DL_RESTART_MS - 1u) == DL_R_NONE, "restart: not yet, over the tick's wrap");
    CHECK(dl_restart_poll(&r, &ok, 0xFFFFFFF0u + DL_RESTART_MS) == DL_R_GO && !r.armed, "restart: now, once");
    CHECK(dl_restart_poll(&r, &ok, 9999) == DL_R_NONE, "restart: not twice");
    e = ok; e.keyed = 1;
    dl_restart_arm(&r, 100, 1);
    CHECK(dl_restart_poll(&r, &e, 101) == DL_R_DROPPED && !r.armed, "restart: a key-up in the wait ends it");
    e = ok; e.pending = 1;
    dl_restart_arm(&r, 100, 1);
    CHECK(dl_restart_poll(&r, &e, 100 + DL_RESTART_MS) == DL_R_DROPPED && !r.armed, "restart: a key-up asked for in the wait ends it");
}

int main(void)
{
    t_hash();
    t_restart();
    printf("diaglink: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
