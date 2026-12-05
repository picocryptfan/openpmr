/* The serial update's answers in the running app: see serupd.h. */
#include "serupd.h"

uint8_t su_begin_why(const fu_env_t *e, const fw_begin_t *b, uint8_t model, uint8_t variant, uint32_t battery_mv)
{
    uint8_t r = fw_check_image(b, model, variant);
    if (r != FW_R_NONE) return r;
    r = fu_why(e);
    if (r != FU_W_NONE) return r;
    if (battery_mv < SU_FLOOR_MV) return FW_R_FLOOR;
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
