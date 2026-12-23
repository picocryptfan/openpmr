/* The link's DIAG and RESTART in the running app: see diaglink.h. */
#include "diaglink.h"
#include "oproto.h"
#include "bank2.h"   /* BANK2_CODE: called from the main loop only, never on the store's path */

BANK2_CODE int dl_hash_start(dl_hash_t *h, uint8_t sector, int keyed, uint32_t writes)
{
    if (sector > 15u) return OPE_BAD_VALUE;
    if (keyed || h->busy) return OPE_BUSY;
    fw_sha256_init(&h->s);
    h->sector = sector; h->done = 0; h->writes = writes; h->busy = 1;
    return 0;
}

BANK2_CODE int dl_hash_step(dl_hash_t *h, dl_read_fn read, int keyed, uint32_t writes, uint8_t out[32])
{
    if (!h->busy) return DL_IDLE;
    h->busy = 0;
    if (keyed) return DL_KEYED;
    if (writes != h->writes) return DL_CHANGED;
    for (uint32_t n = 0; n < DL_HASH_STEP; n += 32u) {
        uint32_t w[8];
        if (!read(DL_FLASH_BASE + h->sector * DL_SECTOR + h->done, w)) return DL_UNREADABLE;
        fw_sha256_update(&h->s, (const uint8_t *)w, sizeof w);
        h->done += 32u;
    }
    if (h->done < DL_SECTOR) { h->busy = 1; return DL_MORE; }
    fw_sha256_final(&h->s, out);
    return DL_DONE;
}

BANK2_CODE int dl_restart_ask(const dl_env_t *e, uint8_t how)
{
    if (!e->near) return OPE_LINK_REFUSED;
    if (how > OPROTO_RESTART_UNSAVED) return OPE_BAD_VALUE;
    return e->keyed || e->pending || e->asking || (e->moving && how == OPROTO_RESTART_SAVE) ? OPE_BUSY : 0;
}

BANK2_CODE void dl_restart_arm(dl_restart_t *r, uint32_t now_ms, uint8_t seq)
{
    r->t0 = now_ms; r->seq = seq; r->armed = 1;
}

BANK2_CODE int dl_restart_poll(dl_restart_t *r, const dl_env_t *e, uint32_t now_ms)
{
    if (!r->armed) return DL_R_NONE;
    if (e->keyed || e->pending) { r->armed = 0; return DL_R_DROPPED; }
    if (now_ms - r->t0 < DL_RESTART_MS) return DL_R_NONE;
    r->armed = 0;
    return DL_R_GO;
}
