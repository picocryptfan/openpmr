/* legacy-startup: a pin of the txswitch key-up op list, as the firmware builds it, compared op for
 * op against a recorded list (keyup_ops_recorded.h), so a changed write, a dropped one or a new
 * order fails here.
 *
 * Built as pmr171_txswitch_glue.c builds it on the PMR-171 (model 6, variant A 2):
 *   Pmr171TxSwitch_KeyUpRefused: txsw_latch_check(&latch, hz)
 *   Pmr171TxSwitch_KeyOps:   txsw_latch_key(&latch, txsw_key_path_x(row, latch.check_hz, src, exp2_hf(hz), ops))
 *                            (exp2_code: txsw_exp2_stock(variant B 6, A 2, hz, band index, region not known))
 *   Pmr171TxSwitch_DriveOps: latch.keyed ? txsw_drive_bias(row, latch.key_hz, band index, &cal, A 2, no pick, ops) : 0
 * The recorded lists: 13 frequencies x 2 sources at the band index the firmware takes
 * (Pmr171EepromCal_BandIndex: eepromcal_band_index, plan all). The hash: every band index, 416 cases.
 * One calibration, variant A 2 and the stock's exp 2 value only.
 *
 * Not covered: radio_management.c's order of the calls (RadioManagement_DisablePaBias first, the
 * key ops, then the drive at step 10) and uhsdr_board.c's Board_SetPaBiasValue; those are not
 * txswitch's. `test_keyup_ops --record` prints the lists to record. */
#include <stdio.h>
#include <string.h>
#include "txswitch.h"
#include "eepromcal.h"
#include "vu_open.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define MAXOPS (2u * TXSW_MAX_OPS)
#define VARIANT_B 6u   /* the stock's id 63: the model, as Pmr171RfPath_GetVariant gives it */
#define VARIANT_A 2u

typedef struct { uint32_t hz; uint8_t src, bi, n; txsw_op_t ops[MAXOPS]; } keyup_rec_t;
#include "keyup_ops_recorded.h"

static int exp2_code(uint32_t hz)   /* vu-exp2: every band, as the glue */
{
    return txsw_exp2_stock(VARIANT_B, VARIANT_A, hz,
                           eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ALL, hz),
                           TXSW_REGION_NONE);
}

static unsigned keyup(const txsw_row_t *r, uint32_t hz, uint8_t src, uint8_t bi, const txsw_cal_t *c, txsw_op_t *o)
{
    txsw_latch_t latch;
    memset(&latch, 0, sizeof latch);
    txsw_latch_check(&latch, hz);
    unsigned n = txsw_latch_key(&latch, txsw_key_path_x(r, latch.check_hz, src, exp2_code(latch.check_hz), o));
    if (latch.keyed)
        n += txsw_drive_bias(r, latch.key_hz, bi, c, VARIANT_A, 0u, o + n);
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

#define V70 ((PMR171_VU_OPEN & (VU_70_FM | VU_70_SB)) != 0)
static const uint32_t hzs[] = { 1900000u, 3600000u, 5350000u, 7100000u, 10120000u, 14200000u, 18100000u,
                                21200000u, 24900000u, 28500000u, 50100000u, 145000000u, 435000000u };
#define NHZ (sizeof hzs / sizeof hzs[0])

int main(int argc, char **argv)
{
    const int record = argc > 1 && strcmp(argv[1], "--record") == 0;
    const txsw_row_t *r = txsw_row(TXSW_PMR171, TXSW_ANY_VARIANT);
    CHECK(r != NULL, "the PMR-171's TX row");
    if (!r) return 1;
    txsw_cal_t c = { .ok = 1u, .range = 1u, .hf_power = 23u, .vu_ok = 1u, .vu_power = 36u };
    for (unsigned i = 0; i < TXSW_CAL_SLOTS; i++) c.trim[i] = (uint8_t)(90u + i);
    for (unsigned i = 0; i < TXSW_LEVEL_SLOTS; i++) c.level[i] = (uint8_t)(40u + 3u * i);

    /* the recorded lists, op for op */
    unsigned compared = 0;
    if (record) printf("/* test_keyup_ops --record: hz, source, band index, count, ops {kind, a, b, n, v} */\n"
                       "static const keyup_rec_t keyup_recorded[] = {\n");
    for (unsigned f = 0; f < NHZ; f++)
        for (uint8_t src = 0; src < 2; src++) {
            const uint8_t bi = eepromcal_band_index(EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_PLAN_ALL, hzs[f]);
            txsw_op_t got[MAXOPS];
            const unsigned n = keyup(r, hzs[f], src, bi, &c, got);
            if (record) {
                printf("    { %luu, %u, %u, %u, {", (unsigned long)hzs[f], src, bi, n);
                for (unsigned i = 0; i < n; i++)
                    printf("%s{%u,%u,%u,%u,%u}", i ? "," : " ", got[i].kind, got[i].a, got[i].b, got[i].n, got[i].v);
                printf(" } },\n");
                continue;
            }
            const keyup_rec_t *e = NULL;
            for (unsigned k = 0; k < sizeof keyup_recorded / sizeof keyup_recorded[0]; k++)
                if (keyup_recorded[k].hz == hzs[f] && keyup_recorded[k].src == src) e = &keyup_recorded[k];
            CHECK(e != NULL, "%lu Hz source %u: no recorded list", (unsigned long)hzs[f], src);
            if (!e) continue;
            CHECK(e->bi == bi, "%lu Hz: band index %u, recorded %u", (unsigned long)hzs[f], bi, e->bi);
            CHECK(n == e->n, "%lu Hz source %u: %u ops, recorded %u", (unsigned long)hzs[f], src, n, e->n);
            for (unsigned i = 0; i < n && i < e->n; i++) {
                const txsw_op_t *g = &got[i], *w = &e->ops[i];
                CHECK(g->kind == w->kind && g->a == w->a && g->b == w->b && g->n == w->n && g->v == w->v,
                      "%lu Hz source %u op %u: {%u,%u,%u,%u,%u}, recorded {%u,%u,%u,%u,%u}", (unsigned long)hzs[f], src, i,
                      g->kind, g->a, g->b, g->n, g->v, w->kind, w->a, w->b, w->n, w->v);
            }
            compared++;
        }
    if (record) { printf("};\n"); return 0; }

    /* every band index at every frequency: the hash */
    uint32_t h = 2166136261u;
    unsigned cases = 0, dacs = 0;
    for (unsigned f = 0; f < NHZ; f++)
        for (uint8_t src = 0; src < 2; src++)
            for (uint8_t bi = 0; bi < TXSW_LEVEL_SLOTS; bi++) {
                txsw_op_t got[MAXOPS];
                const unsigned n = keyup(r, hzs[f], src, bi, &c, got);
                for (unsigned i = 0; i < n; i++) dacs += got[i].kind == TXSW_OP_DAC;
                h = fnv(h, got, n);
                cases++;
            }
    /* taken with firmware/txswitch as at main 30fd2657 (unchanged by this job) */
    /* vu-70fm-open: with 70 cm's bit of the switch on, 435 MHz has its lists too (keyup_ops_recorded.h); the rest is as it was */
    const uint32_t pinned = V70 ? 0x0f17e011u : 0x9dfa5581u;   /* vu-exp2: exp 2 bit 4 low (0x0806e0f0-0x0806e0f6); keyup-exp-3 0x89796fb1
                                              (exp 6 bit 12, 0x0805cc0c, 0x0805cc5c); keyup-exp-2 0x968fdac1 */
    printf("keyup ops: %u lists compared, %u cases hashed, %u DAC writes, hash 0x%08lx\n", compared, cases, dacs, (unsigned long)h);
    CHECK(compared == 2u * NHZ, "%u lists compared", compared);
    CHECK(h == pinned, "hash 0x%08lx, pinned 0x%08lx", (unsigned long)h, (unsigned long)pinned);
    printf("test_keyup_ops: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
