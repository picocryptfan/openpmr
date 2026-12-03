/* Host test of keyslot over a RAM store: store, load, clear one, clear all,
 * the id from the master, the master never in keyslot_info, refusals. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "keyslot.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

struct ram { uint8_t rec[KEYSLOT_COUNT][KEYSLOT_REC]; bool fail; int puts; };
static int ram_put(void *c, uint8_t slot, const uint8_t rec[KEYSLOT_REC])
{
    struct ram *r = c;
    if (r->fail) return -1;
    r->puts++;
    memcpy(r->rec[slot], rec, KEYSLOT_REC);
    return 0;
}
static int ram_get(void *c, uint8_t slot, uint8_t rec[KEYSLOT_REC])
{
    struct ram *r = c;
    if (r->fail) return -1;
    memcpy(rec, r->rec[slot], KEYSLOT_REC);
    return rec[0] != 0;
}

int main(void)
{
    struct ram ram = { 0 };
    const struct keyslot_io io = { ram_put, ram_get, &ram };
    uint8_t m1[32], m2[32], got[32];
    struct keyslot_info in;
    uint16_t id = 0;
    CHECK(crypt_master(m1, (const uint8_t *)"test one two", 12, (const uint8_t *)"TESTNET", 7) == 0, "master 1");
    CHECK(crypt_master(m2, (const uint8_t *)"test one twp", 12, (const uint8_t *)"TESTNET", 7) == 0, "master 2");
    CHECK(crypt_key_id(m1) != crypt_key_id(m2), "one character changed, another id");
    CHECK(keyslot_set(&io, 0, (const uint8_t *)"TESTNET", 7, m1, &id) == KEYSLOT_OK && id == crypt_key_id(m1), "set 0");
    CHECK(keyslot_set(&io, 3, NULL, 0, m2, NULL) == KEYSLOT_OK, "set 3, empty net name");
    CHECK(keyslot_info(&io, 0, &in) == KEYSLOT_OK && in.present && in.net_len == 7 && !strcmp(in.net, "TESTNET") && in.id == id, "info 0");
    CHECK(keyslot_info(&io, 3, &in) == KEYSLOT_OK && in.present && in.net_len == 0 && in.net[0] == 0 && in.id == crypt_key_id(m2), "info 3");
    CHECK(keyslot_info(&io, 1, &in) == KEYSLOT_OK && !in.present && in.id == 0, "info 1 empty");
    CHECK(keyslot_master(&io, 0, got) == KEYSLOT_OK && !memcmp(got, m1, 32), "master back for sealing");
    memset(got, 0xAA, sizeof got);
    CHECK(keyslot_master(&io, 1, got) == KEYSLOT_BAD && got[0] == 0 && got[31] == 0, "empty slot: no master, zeroed");
    /* refusals: nothing stored */
    int puts = ram.puts;
    CHECK(keyslot_set(&io, 4, NULL, 0, m1, NULL) == KEYSLOT_BAD, "slot 4");
    CHECK(keyslot_set(&io, 1, (const uint8_t *)"THIRTEEN CHRS", 13, m1, NULL) == KEYSLOT_BAD, "net of 13");
    CHECK(keyslot_set(&io, 1, (const uint8_t *)"A\nB", 3, m1, NULL) == KEYSLOT_BAD, "control byte in net");
    CHECK(keyslot_set(&io, 1, NULL, 0, NULL, NULL) == KEYSLOT_BAD, "no master");
    CHECK(ram.puts == puts, "refusals store nothing");
    /* a record that doesn't check reads as empty */
    ram.rec[2][0] = 1; ram.rec[2][1] = 13;
    CHECK(keyslot_info(&io, 2, &in) == KEYSLOT_OK && !in.present, "bad record reads empty");
    /* the store failing */
    ram.fail = true;
    CHECK(keyslot_set(&io, 1, NULL, 0, m1, NULL) == KEYSLOT_STORE, "store failure on set");
    CHECK(keyslot_info(&io, 0, &in) == KEYSLOT_STORE && !in.present, "store failure on info");
    ram.fail = false;
    CHECK(keyslot_clear(&io, 0) == KEYSLOT_OK && keyslot_info(&io, 0, &in) == KEYSLOT_OK && !in.present, "clear one");
    CHECK(keyslot_info(&io, 3, &in) == KEYSLOT_OK && in.present, "the others kept");
    CHECK(keyslot_clear(&io, 4) == KEYSLOT_BAD, "clear slot 4");
    CHECK(keyslot_clear_all(&io) == KEYSLOT_OK, "clear all");
    for (uint8_t k = 0; k < KEYSLOT_COUNT; k++)
        CHECK(keyslot_info(&io, k, &in) == KEYSLOT_OK && !in.present, "slot %u empty after clear all", k);
    printf("test_keyslot: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
