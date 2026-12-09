/* legacy-startup (purge job 3, T2): the key-up's hardware writes, before and after UHSDR's
 * RadioManagement_SetPaBias left the PMR-171 build, are the same ops in the same order.
 *
 * The key-up in radio_management.c (RadioManagement_SwitchTxRx, PMR171_BOARD):
 *   1. RadioManagement_DisablePaBias: Board_SetPaBiasValue(0), DAC1 channel 1 then 2 to 0
 *   2. Pmr171TxSwitch_KeyOps: txsw_key_path_x (pins, expanders, tuner)
 *   3. (before) RadioManagement_SetPaBias: Board_SetPaBiasValue(bias * 2 + BIAS_OFFSET)
 *   4. Pmr171TxSwitch_DriveOps: txsw_drive_cal (step 10, the DACs)
 * pmr171_bias_writes copies Board_SetPaBiasValue's PMR171_BOARD branch (uhsdr_board.c): 0 writes
 * both channels 0; any other value returns before a write. Step 3's value is never 0 (BIAS_OFFSET
 * 25), so step 3 wrote nothing, for every bias and CW bias. The pinned hash holds steps 1, 2, 4. */
#include <stdio.h>
#include <string.h>
#include "txswitch.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BIAS_OFFSET 25u   /* ui_configuration.h */
#define MAXOPS (2u + 2u * TXSW_MAX_OPS + 2u)

static unsigned pmr171_bias_writes(uint32_t bias, txsw_op_t *o)
{
    if (bias != 0) return 0;   /* "UHSDR's own bias value isn't ours" */
    o[0] = (txsw_op_t){ TXSW_OP_DAC, 1, 0, 0, 0 };
    o[1] = (txsw_op_t){ TXSW_OP_DAC, 2, 0, 0, 0 };
    return 2;
}

/* RadioManagement_SetPaBias's value, as it was */
static uint32_t old_bias(uint8_t pa_bias, uint8_t pa_cw_bias, int cw)
{
    uint32_t v = (pa_cw_bias && cw) ? pa_cw_bias : pa_bias;
    v = v * 2 + BIAS_OFFSET;
    return v > 255 ? 255 : v;
}

static unsigned keyup(const txsw_row_t *r, uint32_t hz, uint8_t src, uint8_t bi, const txsw_cal_t *c,
                      int before, uint32_t bias, txsw_op_t *o)
{
    unsigned n = pmr171_bias_writes(0, o);
    n += txsw_key_path_x(r, hz, src, txsw_exp2_stock(TXSW_PMR171, 2, hz), o + n);
    if (before) n += pmr171_bias_writes(bias, o + n);
    n += txsw_drive_cal(r, hz, bi, c, NULL, o + n);
    return n;
}

static uint32_t fnv(uint32_t h, const txsw_op_t *o, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        const uint8_t b[6] = { o[i].kind, o[i].a, o[i].b, o[i].n, (uint8_t)o[i].v, (uint8_t)(o[i].v >> 8) };
        for (unsigned k = 0; k < sizeof b; k++) h = (h ^ b[k]) * 16777619u;
    }
    return (h ^ n) * 16777619u;
}

int main(void)
{
    static const uint32_t hz[] = { 1900000u, 3600000u, 5350000u, 7100000u, 10120000u, 14200000u, 18100000u,
                                   21200000u, 24900000u, 28500000u, 50100000u, 145000000u, 435000000u };
    const txsw_row_t *r = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
    CHECK(r != NULL, "the PMR-171's TX row");
    if (!r) return 1;
    txsw_cal_t c = { .ok = 1u, .range = 1u, .hf_power = 23u, .vu_ok = 1u, .vu_power = 36u };
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) c.trim[i] = (uint8_t)(90u + i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++) c.level[i] = (uint8_t)(40u + 3u * i);
    uint32_t h = 2166136261u;
    unsigned cases = 0, dacs = 0;
    for (unsigned f = 0; f < sizeof hz / sizeof hz[0]; f++)
        for (uint8_t src = 0; src < 2; src++)
            for (uint8_t bi = 0; bi < TXSW_LEVEL_SLOTS; bi++) {
                txsw_op_t after[MAXOPS], before[MAXOPS];
                const unsigned na = keyup(r, hz[f], src, bi, &c, 0, 0, after);
                for (unsigned pb = 0; pb < 256; pb += 5)
                    for (unsigned cwb = 0; cwb < 256; cwb += 51)
                        for (int cw = 0; cw < 2; cw++) {
                            const unsigned nb = keyup(r, hz[f], src, bi, &c, 1, old_bias((uint8_t)pb, (uint8_t)cwb, cw), before);
                            CHECK(nb == na && memcmp(before, after, na * sizeof *after) == 0,
                                  "%lu Hz source %u band %u bias %u cw bias %u: before %u ops, after %u", (unsigned long)hz[f], src, bi, pb, cwb, nb, na);
                        }
                CHECK(na >= 2 && after[0].kind == TXSW_OP_DAC && after[0].a == 1 && after[0].v == 0
                      && after[1].kind == TXSW_OP_DAC && after[1].a == 2 && after[1].v == 0, "step 1: both DACs 0 first");
                for (unsigned i = 2; i < na; i++) dacs += after[i].kind == TXSW_OP_DAC;
                h = fnv(h, after, na);
                cases++;
            }
    /* The ops as the base commit (fork 6b2686b0) gives them: a change to any write or its order moves it */
    const uint32_t pinned = 0x73ff3629u;
    printf("keyup ops: %u cases, %u step-10 DAC writes, hash 0x%08lx\n", cases, dacs, (unsigned long)h);
    CHECK(h == pinned, "hash 0x%08lx, pinned 0x%08lx", (unsigned long)h, (unsigned long)pinned);
    printf("test_keyup_ops: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
