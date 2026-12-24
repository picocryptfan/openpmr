/* keyslot: see keyslot.h. */
#include "keyslot.h"
#include <stdbool.h>

#include <string.h>

int keyslot_net_ok(const uint8_t *net, size_t net_len)
{
    if (net_len > CRYPT_NET_MAX || (net_len && net == NULL))
        return false;
    for (size_t i = 0; i < net_len; i++)
        if (net[i] < 0x20 || net[i] > 0x7E)
            return false;
    return true;
}

int keyslot_set(const struct keyslot_io *io, uint8_t slot, const uint8_t *net, size_t net_len,
                const uint8_t master[32], uint16_t *id_out)
{
    uint8_t rec[KEYSLOT_REC];
    if (slot >= KEYSLOT_COUNT || master == NULL || !keyslot_net_ok(net, net_len))
        return KEYSLOT_BAD;
    const uint16_t id = crypt_key_id(master);
    memset(rec, 0, sizeof rec);
    rec[0] = 1;
    rec[1] = (uint8_t)net_len;
    rec[2] = (uint8_t)(id >> 8);
    rec[3] = (uint8_t)id;
    if (net_len)
        memcpy(rec + 4, net, net_len);
    memcpy(rec + 16, master, 32);
    uint8_t back[KEYSLOT_REC];               /* stored only when it reads back as given (sec-fixes-1) */
    const bool ok = io->put(io->ctx, slot, rec) == 0 && io->get(io->ctx, slot, back) == 1
                    && memcmp(back, rec, sizeof rec) == 0;
    crypt_wipe(rec, sizeof rec);
    crypt_wipe(back, sizeof back);
    if (!ok)
        return KEYSLOT_STORE;
    if (id_out)
        *id_out = id;
    return KEYSLOT_OK;
}

/* a slot's record, checked: 1 present, 0 empty, KEYSLOT_* on an error */
static int load(const struct keyslot_io *io, uint8_t slot, uint8_t rec[KEYSLOT_REC])
{
    memset(rec, 0, KEYSLOT_REC);
    if (slot >= KEYSLOT_COUNT)
        return KEYSLOT_BAD;
    const int r = io->get(io->ctx, slot, rec);
    if (r < 0) {
        crypt_wipe(rec, KEYSLOT_REC);
        return KEYSLOT_STORE;
    }
    if (r == 0 || rec[0] != 1 || !keyslot_net_ok(rec + 4, rec[1])) {
        crypt_wipe(rec, KEYSLOT_REC);
        return 0;
    }
    return 1;
}

int keyslot_info(const struct keyslot_io *io, uint8_t slot, struct keyslot_info *out)
{
    uint8_t rec[KEYSLOT_REC];
    memset(out, 0, sizeof *out);
    const int r = load(io, slot, rec);
    if (r == 1) {
        out->present = true;
        out->net_len = rec[1];
        memcpy(out->net, rec + 4, rec[1]);
        out->id = (uint16_t)((rec[2] << 8) | rec[3]);
    }
    crypt_wipe(rec, sizeof rec);
    return r < 0 ? r : KEYSLOT_OK;
}

int keyslot_master(const struct keyslot_io *io, uint8_t slot, uint8_t master[32])
{
    uint8_t rec[KEYSLOT_REC];
    const int r = load(io, slot, rec);
    if (r == 1)
        memcpy(master, rec + 16, 32);
    else
        crypt_wipe(master, 32);
    crypt_wipe(rec, sizeof rec);
    return r == 1 ? KEYSLOT_OK : (r < 0 ? r : KEYSLOT_BAD);
}

int keyslot_clear(const struct keyslot_io *io, uint8_t slot)
{
    static const uint8_t cleared[KEYSLOT_REC];
    if (slot >= KEYSLOT_COUNT)
        return KEYSLOT_BAD;
    return io->put(io->ctx, slot, cleared) == 0 ? KEYSLOT_OK : KEYSLOT_STORE;
}

int keyslot_clear_all(const struct keyslot_io *io)
{
    int r = KEYSLOT_OK;
    for (uint8_t k = 0; k < KEYSLOT_COUNT; k++)
        if (keyslot_clear(io, k) != KEYSLOT_OK)
            r = KEYSLOT_STORE;
    return r;
}

uint8_t keyslot_index(uint8_t setting)
{
    return setting >= 1u && setting <= KEYSLOT_COUNT ? (uint8_t)(setting - 1u) : (uint8_t)KEYSLOT_COUNT;
}

int keyslot_load(const struct keyslot_io *io, uint8_t setting, uint8_t master[32], struct keyslot_info *out)
{
    const uint8_t slot = keyslot_index(setting);
    int e = keyslot_info(io, slot, out);
    if (e == KEYSLOT_OK && !out->present)
        e = KEYSLOT_BAD;
    if (e == KEYSLOT_OK)
        e = keyslot_master(io, slot, master);
    if (e != KEYSLOT_OK) {
        memset(master, 0, 32);
        memset(out, 0, sizeof *out);
    }
    return e;
}
