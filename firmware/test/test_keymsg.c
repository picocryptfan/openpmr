/* Host test of keymsg: a KEY_SET then KEY_LIST through oproto's encoder and decoder gives
 * the net name and id back and never the master; KEY_CLEAR one and all; refusals. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "keymsg.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

struct ram { uint8_t rec[KEYSLOT_COUNT][KEYSLOT_REC]; int fail, bend; };
static int ram_put(void *c, uint8_t slot, const uint8_t rec[KEYSLOT_REC])
{ struct ram *r = c; if (r->fail) return -1; memcpy(r->rec[slot], rec, KEYSLOT_REC); if (r->bend) r->rec[slot][r->bend] ^= 1u; return 0; }
static int ram_get(void *c, uint8_t slot, uint8_t rec[KEYSLOT_REC])
{ struct ram *r = c; if (r->fail) return -1; memcpy(rec, r->rec[slot], KEYSLOT_REC); return rec[0] != 0; }

/* any 4 bytes of the master in a row: the answer leaks it */
static int holds(const uint8_t *p, size_t n, const uint8_t m[32])
{
    for (size_t i = 0; i + 4 <= n; i++)
        for (size_t j = 0; j + 4 <= 32; j++)
            if (!memcmp(p + i, m + j, 4)) return 1;
    return 0;
}

/* m encoded and decoded as the link does, then answered; the answer encoded into out */
static int trip(const struct keyslot_io *io, const struct oproto_msg *m, uint8_t *out, size_t *n)
{
    uint8_t p[256];
    struct oproto_msg d;
    struct keymsg_list a;
    const int len = oproto_msg_encode(m, p, sizeof p);
    if (len < 0 || oproto_msg_decode(m->type, p, (size_t)len, &d) != OPE_OK) return -100;
    const int e = keymsg_answer(io, &d, &a);
    if (e) return e;
    const int k = oproto_msg_encode(&a.msg, out, 256);
    *n = k < 0 ? 0 : (size_t)k;
    return k < 0 ? -101 : 0;
}

int main(void)
{
    struct ram ram = { 0 };
    const struct keyslot_io io = { ram_put, ram_get, &ram };
    uint8_t master[32], out[256];
    size_t n = 0;
    for (int i = 0; i < 32; i++) master[i] = (uint8_t)(0xA5 ^ (i * 37));   /* test value only */
    const uint16_t id = crypt_key_id(master);
    struct oproto_msg s = { .type = OP_KEY_SET };
    s.u.key_set.slot = 2; s.u.key_set.net_len = 7;
    s.u.key_set.net = (const uint8_t *)"TESTNET"; s.u.key_set.master = master;
    CHECK(trip(&io, &s, out, &n) == OPE_OK && n > 0, "KEY_SET answered");
    CHECK(!holds(out, n, master), "KEY_SET's answer holds no master bytes");
    struct oproto_msg ask = { .type = OP_KEY_LIST };
    ask.u.key_list.ask = true;
    CHECK(trip(&io, &ask, out, &n) == OPE_OK, "KEY_LIST answered");
    CHECK(!holds(out, n, master), "KEY_LIST holds no master bytes");
    struct oproto_msg l;
    CHECK(oproto_msg_decode(OP_KEY_LIST, out, n, &l) == OPE_OK && !l.u.key_list.ask && l.u.key_list.n == 4, "list decodes, 4 slots");
    CHECK(l.u.key_list.slot[2].present == 1 && l.u.key_list.slot[2].id == id, "slot 3: the id (%04X)", id);
    CHECK(l.u.key_list.slot[2].net_len == 7 && !memcmp(l.u.key_list.slot[2].net, "TESTNET", 7), "slot 3: the net name");
    CHECK(!l.u.key_list.slot[0].present && !l.u.key_list.slot[1].present && !l.u.key_list.slot[3].present, "others empty");
    CHECK(n == 1 + 4 * 4 + 7, "list length %zu", n);
    s.u.key_set.slot = 0; s.u.key_set.net_len = 0; s.u.key_set.net = NULL;
    CHECK(trip(&io, &s, out, &n) == OPE_OK && !holds(out, n, master), "slot 1, no net name");
    struct oproto_msg c = { .type = OP_KEY_CLEAR };
    c.u.key_clear.slot = 2;
    CHECK(trip(&io, &c, out, &n) == OPE_OK && oproto_msg_decode(OP_KEY_LIST, out, n, &l) == OPE_OK
          && !l.u.key_list.slot[2].present && l.u.key_list.slot[0].present, "clear slot 3 only");
    c.u.key_clear.slot = OPROTO_KEY_ALL;
    CHECK(trip(&io, &c, out, &n) == OPE_OK && oproto_msg_decode(OP_KEY_LIST, out, n, &l) == OPE_OK
          && !l.u.key_list.slot[0].present, "clear all");
    struct keymsg_list a;
    struct oproto_msg bad = s;
    bad.u.key_set.slot = 4;
    CHECK(keymsg_answer(&io, &bad, &a) == OPE_BAD_VALUE, "slot 5 refused");
    bad = s; bad.u.key_set.net = (const uint8_t *)"BAD\tNET"; bad.u.key_set.net_len = 7;
    CHECK(keymsg_answer(&io, &bad, &a) == OPE_BAD_VALUE && !ram.rec[0][0], "a tab in the net name refused, nothing stored");
    c.u.key_clear.slot = 4;
    CHECK(keymsg_answer(&io, &c, &a) == OPE_BAD_VALUE, "clear slot 5 refused");
    ask.u.key_list.ask = false;
    CHECK(keymsg_answer(&io, &ask, &a) == OPE_BAD_VALUE, "a filled KEY_LIST from a client refused");
    for (ram.bend = 0; ram.bend < (int)KEYSLOT_REC; ram.bend += 4) {   /* a store that keeps other bytes than it was given */
        const int want = ram.bend ? OPE_NOT_STORED : OPE_OK;
        CHECK(keymsg_answer(&io, &s, &a) == want && (want == OPE_OK || a.msg.type == 0), "byte %d stored wrong: not answered as stored", ram.bend);
    }
    ram.bend = 0;
    ram.fail = 1;
    CHECK(keymsg_answer(&io, &s, &a) == OPE_NOT_STORED, "store failed: not stored");
    struct oproto_msg p = { .type = OP_PING };
    CHECK(keymsg_answer(&io, &p, &a) == OPE_UNKNOWN_TYPE, "another type");
    printf("test_keymsg: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
