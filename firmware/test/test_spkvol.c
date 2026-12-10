/* Host tests for spkvol: the volume control's mapping (docs/briefs/audio-ear.md, item 1). */
#include <math.h>
#include <stdio.h>
#include "spkvol.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Loudness of one output in dB against register 0 dB with no sample gain. */
static double spk_db(const spkvol_t *v) { return (double)v->spk_reg - SPKVOL_REG_0DB + 20.0 * log10((double)v->soft_gain); }
static double line_db(const spkvol_t *v) { return (double)v->line_reg - SPKVOL_REG_0DB; }

int main(void)
{
    spkvol_t v, prev;
    const uint8_t hvol50 = 50 + 0x2F, hvol64 = 64 + 0x2F, hvol65 = 65 + 0x2F;
    const double stock_top_spk = 6.0 + 20.0 * log10(30.0 / 2.5 - 5.35); /* SVOL 30 */

    /* Mute at 0, and the amp never in its silent mode, over every byte. */
    spkvol_map(0, &v);
    CHECK(v.spk_reg == SPKVOL_REG_MUTE && v.line_reg == SPKVOL_REG_MUTE && v.soft_gain == 1.0f, "step 0 mutes");
    for (unsigned s = 0; s < 256; s++) {
        spkvol_map((uint8_t)s, &v);
        CHECK(v.amp_mode == 1u, "step %u: amp mode %u, mode 2 is silent", s, v.amp_mode);
        CHECK(v.spk_reg <= 0x7F && v.line_reg <= hvol64, "step %u: registers 0x%02X 0x%02X past the top", s, v.spk_reg, v.line_reg);
        CHECK(v.line_reg < hvol65 + 1, "step %u: handset past HVOL 65", s);
        CHECK(v.soft_gain >= 1.0f && v.soft_gain <= 6.651f, "step %u: sample gain %f", s, (double)v.soft_gain);
    }

    /* Monotonic on both outputs, finer steps at the quiet end. */
    int prev_inc = 0;
    spkvol_map(1, &prev);
    for (uint8_t s = 2; s <= SPKVOL_STEPS; s++) {
        spkvol_map(s, &v);
        double inc = spk_db(&v) - spk_db(&prev);
        CHECK(inc > 0.5, "step %u: speaker rises %.2f dB", s, inc);
        CHECK(line_db(&v) > line_db(&prev), "step %u: handset rises", s);
        int ia = spkvol_att_db(s) - spkvol_att_db((uint8_t)(s - 1));
        CHECK(ia >= prev_inc && ia <= 3, "step %u: increment %d after %d", s, ia, prev_inc);
        CHECK(fabs(inc - ia) < 0.01, "step %u: speaker %.2f dB against %d", s, inc, ia);
        prev_inc = ia;
        prev = v;
    }
    CHECK(spkvol_att_db(2) - spkvol_att_db(1) == 1, "1 dB steps at the quiet end");

    /* The quiet end below the stock's HVOL 50; the top at its loudest clean setting. */
    spkvol_map(1, &v);
    CHECK(v.line_reg < hvol50 && spkvol_att_db(1) < -(64 - 50), "step 1 not below HVOL 50");
    CHECK(spk_db(&v) < stock_top_spk - 14.0 - 20.0, "step 1 speaker %.1f dB", spk_db(&v));
    spkvol_map(SPKVOL_STEPS, &v);
    CHECK(v.spk_reg == 0x7F && fabs(v.soft_gain - 6.65f) < 1e-4f, "top: speaker 0x%02X x%f", v.spk_reg, (double)v.soft_gain);
    CHECK(v.line_reg == hvol64, "top: handset 0x%02X, not HVOL 64", v.line_reg);
    CHECK(fabs(spk_db(&v) - stock_top_spk) < 0.01, "top: %.2f dB against %.2f", spk_db(&v), stock_top_spk);
    spkvol_map(255, &prev);
    CHECK(prev.spk_reg == v.spk_reg && prev.line_reg == v.line_reg, "past the top stays the top");

    /* The default is the owner's HVOL 50 on the handset register. */
    spkvol_map(SPKVOL_DEFAULT, &v);
    CHECK(v.line_reg == hvol50, "default: handset 0x%02X, not HVOL 50", v.line_reg);

    /* A fresh store starts quiet: about a quarter of the steps, audible, under HVOL 50 on both outputs. */
    spkvol_t fresh;
    spkvol_map(SPKVOL_FRESH, &fresh);
    CHECK(SPKVOL_FRESH * 4u >= SPKVOL_STEPS - 4u && SPKVOL_FRESH * 4u <= SPKVOL_STEPS + 4u, "fresh: step %u, not about a quarter of %u", SPKVOL_FRESH, SPKVOL_STEPS);
    CHECK(fresh.line_reg > SPKVOL_REG_MUTE && fresh.spk_reg > SPKVOL_REG_MUTE, "fresh: muted");
    CHECK(fresh.line_reg < v.line_reg && spk_db(&fresh) < spk_db(&v), "fresh: not under the HVOL 50 default");

    /* dead-settings: HVOL sets the handset as the stock's register 3 (HVOL + 0x2F at the top); the speaker stays */
    for (unsigned h = SPKVOL_HVOL_MIN; h <= SPKVOL_HVOL_MAX; h++) {
        spkvol_t a, b;
        spkvol_map_hvol(SPKVOL_STEPS, (uint8_t)h, &a);
        CHECK(a.line_reg == h + 0x2F, "HVOL %u: top 0x%02X", h, a.line_reg);
        for (unsigned s = 0; s <= SPKVOL_STEPS; s++) {
            spkvol_map_hvol((uint8_t)s, (uint8_t)h, &a);
            spkvol_map((uint8_t)s, &b);
            CHECK(a.spk_reg == b.spk_reg && a.soft_gain == b.soft_gain && a.amp_mode == SPKVOL_AMP_MODE, "HVOL %u step %u: the speaker moved", h, s);
            CHECK(s ? a.line_reg > SPKVOL_REG_MUTE || (int)h - (int)SPKVOL_HVOL_REF + spkvol_att_db((uint8_t)s) <= -64 : a.line_reg == SPKVOL_REG_MUTE, "HVOL %u step %u: 0x%02X", h, s, a.line_reg);
        }
    }
    spkvol_map(20, &prev);
    spkvol_map_hvol(20, 64, &v);
    CHECK(v.line_reg == prev.line_reg, "HVOL 64 is not spkvol_map's handset");
    spkvol_map_hvol(20, 70, &v);
    CHECK(v.line_reg == prev.line_reg + 6, "HVOL 70 at step 20: 0x%02X", v.line_reg);
    spkvol_map_hvol(SPKVOL_STEPS, 10, &v);
    CHECK(v.line_reg == 50 + 0x2F, "HVOL 10 not held to 50");
    spkvol_map_hvol(SPKVOL_STEPS, 200, &v);
    CHECK(v.line_reg == 80 + 0x2F, "HVOL 200 not held to 80");

    printf("spkvol: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    /* dead-settings-2: an older store's handset (the stock's 73, which drove nothing) loads once as 64 */
    {
        uint8_t hv = 73, mk = 0;
        CHECK(spkvol_hvol_load(&hv, &mk) == 1 && hv == 64 && mk == SPKVOL_HVOL_MARK, "older store's 73: %u", hv);
        hv = 73; mk = SPKVOL_HVOL_MARK;
        CHECK(spkvol_hvol_load(&hv, &mk) == 0 && hv == 73 && mk == SPKVOL_HVOL_MARK, "new store's 73: %u", hv);
    }
    return fails ? 1 : 0;
}
