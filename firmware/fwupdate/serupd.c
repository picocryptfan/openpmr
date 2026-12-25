/* The serial update's answers in the running app: see serupd.h. */
#include <string.h>
#include "serupd.h"

uint8_t su_begin_why(const fu_env_t *e, const fw_begin_t *b, uint8_t model, uint8_t variant, uint32_t battery_mv)
{
    uint8_t r = b->stock ? fw_check_stock(b, model, variant) : fw_check_image(b, model, variant);
    if (r == FW_R_NONE && b->stock && !fw_stock_known(b, model)) r = FW_R_IMAGE;   /* only a file the list knows */
    if (!b->stock && fw_stock_listed(b)) return FW_R_STOCK;   /* before the image checks: V3.7.7 is past sector 9 */
    if (r != FW_R_NONE) return r;
    r = fu_why(e);
    if (r != FU_W_NONE) return r;
    if (battery_mv < SU_FLOOR_MV) return FW_R_FLOOR;
    return FW_R_NONE;
}

uint8_t su_model(const fw_begin_t *b, uint8_t setting, int board_known, uint8_t board_model)
{
    if (!b->stock) return setting;
    return board_known ? board_model : FW_NOT_STATED;
}

uint8_t su_go(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
              uint32_t battery_mv, int writer, int (*erase)(void *ctx, uint32_t sectors), void *ctx)
{
    if (!writer) return SU_R_NO_WRITER;
    if (battery_mv < SU_FLOOR_MV) return FW_R_FLOOR;
    if (b->stock && (fw_check_stock(b, model, variant) != FW_R_NONE || !fw_stock_known(b, model))) return FW_R_IMAGE;
    if (b->stock && b->erase) {
        const uint8_t r = su_stock_erase(b, model, variant, erase, ctx);
        if (r != FW_R_NONE) return r;
    }
    su_handoff_fill(h, b, link, model, variant, battery_mv);
    return FW_R_NONE;
}

int su_hash_start(su_hash_t *h, uint32_t size)
{
    if (size > FW_IMAGE_MAX) return -1;
    fw_sha256_init(&h->s);
    h->size = size; h->done = 0; h->busy = 1;
    return 0;
}

int su_hash_step(su_hash_t *h, su_at_fn at, void *ctx, uint32_t budget, uint8_t out[32])
{
    if (!h->busy) return -1;
    uint32_t n = h->size - h->done;
    if (n > budget) n = budget;
    if (n) { fw_sha256_update(&h->s, at(ctx, h->done, n), n); h->done += n; }
    if (h->done < h->size) return 0;
    fw_sha256_final(&h->s, out);
    h->busy = 0;
    return 1;
}

void su_yes(int erased, const su_yes_hooks_t *k)
{
    if (!k->ready(k->ctx)) return;                       /* no writer: no save, no handoff */
    if (!erased) k->saved(k->ctx, k->save(k->ctx) == 0);   /* before the writer's first erase; a failed one goes on */
    k->handoff(k->ctx);
}

uint8_t su_serial_go(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
                     uint32_t battery_mv, int writer, int (*erase)(void *ctx, uint32_t sectors), void *ctx,
                     const su_yes_hooks_t *k)
{
    const uint8_t r = su_go(h, b, link, model, variant, battery_mv, writer, erase, ctx);
    if (r != FW_R_NONE) return r;
    su_yes(b->stock && b->erase, k);   /* never a save after su_go's erase; a kept store is saved first */
    return FW_R_NONE;
}

void su_handoff_fill(fw_handoff_t *h, const fw_begin_t *b, uint8_t link, uint8_t model, uint8_t variant,
                     uint32_t battery_mv)
{
    memset(h, 0, sizeof *h);
    h->magic = FW_HANDOFF_MAGIC;
    h->version = FW_HANDOFF_VERSION;
    h->size = (uint16_t)sizeof *h;
    h->link = link;
    h->model = model;
    h->variant = variant;
    h->takeover_links = 0;   /* fw_config_default's: no link takes over an update begun on another */
    h->image_size = b->size;
    memcpy(h->sha256, b->sha256, 32);
    memcpy(h->first, b->first, 32);
    h->image_model = b->model;
    h->image_variant = b->variant;
    h->chunk = b->chunk;
    h->battery_mv = battery_mv > 0xFFFFu ? 0xFFFFu : (uint16_t)battery_mv;
    h->floor_mv = (uint16_t)SU_FLOOR_MV;
    h->stock = b->stock ? 1u : 0u;
    h->erase = b->stock && b->erase ? 1u : 0u;
}

uint8_t su_stock_erase(const fw_begin_t *b, uint8_t model, uint8_t variant,
                       int (*erase)(void *ctx, uint32_t sectors), void *ctx)
{
    const fw_layout_t *l = fw_layout(model);
    if (!b->stock || !b->erase || fw_check_stock(b, model, variant) != FW_R_NONE || !fw_stock_known(b, model) || !l
        || l->store_first < 10u || l->store_last > 13u || l->store_first > l->store_last) return FW_R_IMAGE;
    /* the store's sectors past the stock's own reach; those inside it (10-11) are the writer's to erase */
    uint32_t sectors = 0;
    for (uint32_t s = l->store_first; s <= l->store_last; s++)
        if (s > l->stock_last) sectors |= 1u << s;
    return sectors && erase(ctx, sectors) != 0 ? FW_R_FLASH : FW_R_NONE;
}

uint32_t su_last(uint32_t end)
{
    return end > FW_OLD_LO + FW_SECTOR_SIZE ? 11u : end > FW_OLD_LO ? 10u : 9u;
}

uint16_t su_held(const uint8_t *sector1, uint32_t sector_size, uint32_t last)
{
    uint16_t held = 0;
    for (uint32_t n = 1; n <= last; n++) {
        const uint8_t *p = sector1 + (n - 1u) * sector_size;
        for (uint32_t i = 0; i < sector_size; i++)
            if (p[i] != 0xFFu) { held |= (uint16_t)(1u << n); break; }
    }
    return held;
}
