/* window-guard: the drive windows on 17 and 12 m and, from ten-window, on 10 m over 29.0 MHz (wattset/drivewin.c), over the real drive rule and watts table. */
#include <stdio.h>
#include <string.h>
#include "drivewin.h"
#include "eepromcal.h"
#include "wattstab.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define PMR EEPROMCAL_MODEL_PMR171

static int same(float a, float b) { return memcmp(&a, &b, sizeof a) == 0; }
static float step(unsigned s) { return 45.0f / 100.0f * 0.55f * (float)s / 25.0f; }     /* the radio read: 0.0099 a step on 17 and 12 m */
static float step10(unsigned s) { return 40.0f / 100.0f * 0.55f * (float)s / 25.0f; }   /* and 0.0088 on 10 m */

static void table(void)
{
    static const uint32_t in[] = { 18068000u, 18100000u, 18168000u, 24890000u, 24940000u, 24990000u,
                                   29000001u, 29150000u, 29300000u, 29600000u, 29700000u, 29999999u };
    static const uint32_t out[] = { 1800000u, 3500000u, 5351500u, 7000000u, 10100000u, 14000000u, 18067999u, 18168001u,
                                    21000000u, 21200000u, 24889999u, 24990001u, 27185000u, 28000000u, 28500000u, 29000000u, 30000000u,
                                    50100000u, 145000000u, 433000000u };
    for (unsigned m = 0; m < 16u; m++)
        for (unsigned a = 0; a < 8u; a++)
            for (unsigned rg = 0; rg < 4u; rg++) {
                for (unsigned i = 0; i < sizeof in / sizeof in[0]; i++)
                    CHECK((dwin_row((uint8_t)m, (uint8_t)a, (uint8_t)rg, in[i]) != NULL) == (m == PMR && a == 2u && rg == 1u));
                for (unsigned i = 0; i < sizeof out / sizeof out[0]; i++)
                    CHECK(dwin_row((uint8_t)m, (uint8_t)a, (uint8_t)rg, out[i]) == NULL);
            }
    CHECK(dwin_row(PMR, 0xFFu, 1u, 18100000u) == NULL && dwin_row(PMR, 2u, 0xFFu, 18100000u) == NULL);  /* not known: no row */
    for (float d = -0.1f; d < 1.2f; d += 0.00037f)
        CHECK(same(dwin_drive(NULL, 0u, 0u, d), d));
}

static void steps(void)
{
    const dwin_row_t *r17 = dwin_row(PMR, 2u, 1u, 18100000u), *r12 = dwin_row(PMR, 2u, 1u, 24940000u);
    static const uint16_t v[] = { 0u, 900u, 1199u, 1200u, 1280u, 1320u, 1360u };
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++)
        for (unsigned s = 1; s <= 30u; s++) {
            const float d = step(s), a = dwin_drive(r17, 0u, v[i], d), b = dwin_drive(r12, 0u, v[i], d);
            CHECK(s == 9u || s == 10u ? same(a, 0.0792f) : same(a, d));     /* 17 m: 9 and 10 go to 8's drive */
            CHECK(s == 9u ? same(b, 0.0792f) : same(b, d));                 /* 12 m: 9 alone */
        }
    /* the supply: over the row's, never at it; none lets 12 m go */
    CHECK(same(dwin_drive(r17, 0u, 1361u, step(9)), step(9)) && !same(dwin_drive(r17, 0u, 1360u, step(9)), step(9)));
    for (unsigned u = 0; u <= 0xFFFFu; u++) CHECK(same(dwin_drive(r12, 0u, (uint16_t)u, step(9)), 0.0792f) && !dwin_clear(r12, 0u, (uint16_t)u));
    /* every drive: never up, never left inside, outside to the bit; the dead zone under 0.0792 as it is */
    for (unsigned k = 1; k < 30000u; k++) {
        const float d = (float)k / 100000.0f, a = dwin_drive(r17, 0u, 0u, d), b = dwin_drive(r12, 0u, 1200u, d);
        CHECK(a <= d && b <= d);
        CHECK(k <= 7920u || k >= 10886u ? same(a, d) : k >= 10884u || a <= 0.07925f);
        CHECK(k <= 7920u || k >= 9896u ? same(b, d) : k >= 9894u || b <= 0.07925f);
    }
    /* the lower edge gives real watts at the lowest supply read, by the bench table: 0.34 and 0.30 W, not the 10-20 mW */
    const wattstab_key_t k17 = { PMR, 2u, 1u, 6u }, k12 = { PMR, 2u, 1u, 8u };
    const float w17 = wattstab_watts(k17, PWRTAB_K_CW, 12.0f, 0.0792f / step(1)), w12 = wattstab_watts(k12, PWRTAB_K_CW, 12.0f, 0.0792f / step(1));
    CHECK(w17 > 0.32f && w17 < 0.36f && w12 > 0.28f && w12 < 0.32f);
}

/* ten-window: 10 m over 29.0 MHz. At the radio's own steps 13 to 19 go to 12's drive, the others stay to the bit, at any supply
 * and any bias: every reading over the limit (steps 15 to 18 at 12.0 or 13.8 V) is inside */
static void ten(void)
{
    const dwin_row_t *r = dwin_row(PMR, 2u, 1u, 29600000u);
    CHECK(r != NULL && r == dwin_row(PMR, 2u, 1u, 29000001u) && r == dwin_nth(PMR, 2u, 1u, 2u) && dwin_nth(PMR, 2u, 1u, 3u) == NULL);
    static const uint16_t v[] = { 0u, 1199u, 1200u, 1361u, 1380u, 1500u, 0xFFFFu };
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++)
        for (unsigned p = 0; p <= 100u; p += 50u) {
            CHECK(!dwin_clear(r, (uint8_t)p, v[i]));
            for (unsigned s = 1; s <= 30u; s++) {
                const float d = step10(s), g = dwin_drive(r, (uint8_t)p, v[i], d);
                CHECK(s >= 13u && s <= 19u ? same(g, 0.1056f) : same(g, d));
            }
        }
    for (unsigned k = 1; k < 30000u; k++) {
        const float d = (float)k / 100000.0f, g = dwin_drive(r, 0u, 1380u, d);
        CHECK(g <= d && (k <= 10560u || k >= 17596u ? same(g, d) : k >= 17594u || g <= 0.10565f));
    }
    /* by hand, each by its own level: FM 14 to 22, RTTY 11 to 18, TUNE in USB and FT8 at 1500 Hz 12 to 19 */
    const dwin_level_t ft = dwin_tones(1500u, 1600u);
    for (unsigned s = 1; s <= 25u; s++) {
        const float f = step10(s);
        CHECK(same(dwin_factor(r, 0u, 0u, DWIN_L_TUNE_FM, f), f) == !(s >= 14u && s <= 22u));
        CHECK(same(dwin_factor(r, 0u, 0u, DWIN_L_RTTY, f), f) == !(s >= 11u && s <= 18u));
        CHECK(same(dwin_factor(r, 0u, 0u, DWIN_L_TUNE, f), f) == !(s >= 12u && s <= 19u));
        CHECK(same(dwin_factor(r, 0u, 0u, ft, f), f) == !(s >= 12u && s <= 19u));
    }
    /* a key-up: no supply lifts it, a power call out of the window by hand is as set, and back in is the edge */
    dwin_key_t k = { 0 };
    const float set = step10(17), lo = 0.1056f;
    float f = dwin_note(&k, 0, 1, set, dwin_drive(r, 0u, 0u, set), dwin_drive(r, 0u, 0u, set), 0.0f);
    CHECK(same(f, lo));
    for (unsigned i = 0; i < 40u; i++) {
        dwin_read(&k, 1500u);
        dwin_judge(&k, dwin_clear(r, 0u, dwin_supply(&k)));
        f = dwin_after(&k, r, 0u, dwin_supply(&k), (dwin_level_t){ 1.0f, 1.0f }, set, f);
        CHECK(same(f, lo));
    }
    f = dwin_note(&k, 1, 1, step10(20), dwin_drive(r, 0u, 1500u, step10(20)), dwin_drive(r, 0u, 0u, step10(20)), f); CHECK(same(f, step10(20)));
    f = dwin_note(&k, 1, 1, set, dwin_drive(r, 0u, 1500u, set), dwin_drive(r, 0u, 0u, set), f); CHECK(same(f, lo));
}

static void bias(void)
{
    const dwin_row_t *r17 = dwin_row(PMR, 2u, 1u, 18100000u), *r12 = dwin_row(PMR, 2u, 1u, 24940000u);
    for (unsigned p = 0; p <= 100u; p++) {
        CHECK(same(dwin_drive(r17, (uint8_t)p, 1200u, step(9)), p == 100u ? step(9) : 0.0792f));    /* dropped at full, at 12.0 V or over */
        CHECK(same(dwin_drive(r17, (uint8_t)p, 0u, step(9)), 0.0792f));                             /* not from the first drive: supply not known */
        CHECK(same(dwin_drive(r17, (uint8_t)p, 1199u, step(9)), 0.0792f));                          /* never under 12.0 V, where nothing was read */
        CHECK(same(dwin_drive(r12, (uint8_t)p, 1200u, step(9)), 0.0792f));                          /* 12 m: not read with more bias */
    }
    /* a row moved by more bias: the moved window acts, the old one doesn't, each with its own supply */
    static const dwin_row_t mv = { PMR, 2u, 1u, 1u, 2u, { 792u, 1089u, 1320u }, 30u, { 600u, 810u, 1300u } };
    CHECK(same(dwin_drive(&mv, 30u, 1250u, step(8)), 0.06f) && same(dwin_drive(&mv, 30u, 1250u, step(9)), step(9)));
    CHECK(same(dwin_drive(&mv, 29u, 1250u, step(8)), step(8)) && same(dwin_drive(&mv, 29u, 1250u, step(9)), 0.0792f));
    CHECK(same(dwin_drive(&mv, 30u, 1301u, step(8)), step(8)));
}

/* each way of sending by the level it really has: what is on the air is never inside, and only what would be is moved */
static void levels(void)
{
    static const struct { const char *what; dwin_level_t l; } k[] = {
        { "CW", { 1.0f, 1.0f } }, { "FM", { 0.875f, 0.875f } }, { "TUNE", DWIN_L_TUNE }, { "RTTY", DWIN_L_RTTY } };
    static const uint32_t at[] = { 18100000u, 24940000u, 29600000u };
    for (unsigned b = 0; b < 3u; b++) {
        const dwin_row_t *r = dwin_row(PMR, 2u, 1u, at[b]);
        const float edge = (float)r->own.lo / 10000.0f;
        for (unsigned i = 0; i < sizeof k / sizeof k[0] + 3u; i++) {
            dwin_level_t l;
            if (i < sizeof k / sizeof k[0]) l = k[i].l;
            else {
                static const uint16_t hz[] = { 1500u, 300u, 200u };
                l = dwin_tones(hz[i - (unsigned)(sizeof k / sizeof k[0])], 1600u);
            }
            CHECK(l.lo > 0.0f && l.lo <= l.hi && l.hi < 1.2f);
            for (unsigned n = 1; n < 3000u; n++) {
                const float f = (float)n / 10000.0f, g = dwin_factor(r, 0u, 0u, l, f);
                CHECK(g <= f);
                for (unsigned p = 0; p <= 8u; p++) {        /* whatever level in between it has */
                    const float d = g * (l.lo + (l.hi - l.lo) * (float)p / 8.0f);
                    CHECK(d <= edge + 0.00006f || d * 10000.0f >= (float)r->own.hi - 0.51f);
                }
                if (f * l.hi <= edge || f * l.lo >= (float)r->own.hi / 10000.0f) CHECK(same(f, g));
            }
        }
    }
    /* 17 m, by hand: RTTY steps 8 and 9 (10 gives 0.1098); FT8 at 1500 Hz steps 8 to 10, whatever the compressor
     * is (own-gain); tones at the ends of the filter are judged by what is left of them */
    const dwin_row_t *r = dwin_row(PMR, 2u, 1u, 18100000u);
    const dwin_level_t ft = dwin_tones(1500u, 1600u), low = dwin_tones(300u, 400u);
    for (unsigned s = 1; s <= 25u; s++) {
        CHECK(same(dwin_factor(r, 0u, 0u, DWIN_L_RTTY, step(s)), step(s)) == !(s == 8u || s == 9u));
        CHECK(same(dwin_factor(r, 0u, 0u, ft, step(s)), step(s)) == !(s >= 8u && s <= 10u));
        CHECK(same(dwin_factor(r, 0u, 0u, low, step(s)), step(s)) == !(s >= 8u && s <= 13u));
    }
    CHECK(same(dwin_factor(r, 0u, 0u, (dwin_level_t){ 0.0f, 0.0f }, step(9)), step(9)));     /* no level: nothing goes out */
}

/* one key-up on 17 m, supply read by read, as the glue does it; the factor after each */
static const dwin_row_t *r17_(void) { return dwin_row(PMR, 2u, 1u, 18100000u); }
static float run(dwin_key_t *k, float now, float set, uint32_t v)
{
    dwin_read(k, v);
    dwin_judge(k, dwin_clear(r17_(), 0u, dwin_supply(k)));
    return dwin_after(k, r17_(), 0u, dwin_supply(k), (dwin_level_t){ 1.0f, 1.0f }, set, now);
}
/* a power call: a key-up's own, or one while keyed */
static float call(dwin_key_t *k, int keyed, int may, float set, float now)
{
    return dwin_note(k, keyed, may, set, dwin_drive(r17_(), 0u, keyed ? dwin_supply(k) : 0u, set), dwin_drive(r17_(), 0u, 0u, set), now);
}
/* reads at v until it stops rising: at most 2 % of drive each, and 1 dB of power by the bench table */
static float lift(dwin_key_t *k, float f, float set, uint32_t v, unsigned *reads)
{
    const wattstab_key_t k17 = { PMR, 2u, 1u, 6u };
    float g;
    for (*reads = 0; (g = run(k, f, set, v)) > f && *reads < 99u; f = g, ++*reads) {
        CHECK(g <= f * 1.0201f && g <= set);
        CHECK(wattstab_watts(k17, PWRTAB_K_CW, 12.0f, g / step(1)) < 1.26f * wattstab_watts(k17, PWRTAB_K_CW, 12.0f, f / step(1)));
    }
    CHECK(!(g < f));
    return f;
}

static void key_up(void)
{
    dwin_key_t k;
    const float set = step(9), lo = 0.0792f;
    unsigned n;
    memset(&k, 0xFF, sizeof k);                 /* whatever the last key-up left */
    float f = call(&k, 0, 1, set, 0.3f);
    CHECK(same(f, lo) && dwin_supply(&k) == 0u);
    for (unsigned i = 0; i < 3u; i++) { f = run(&k, f, set, 1380u); CHECK(same(f, lo)); }
    f = lift(&k, f, set, 1380u, &n); CHECK(same(f, set) && n == 6u);     /* four reads over 13.6 V, then up to what was set */
    f = run(&k, f, set, 1360u); CHECK(same(f, lo));         /* one at 13.6 V: the edge at once */
    for (unsigned i = 0; i < 20u; i++) { f = run(&k, f, set, 1400u); CHECK(same(f, lo)); }   /* and to the unkey: no pumping */

    f = call(&k, 0, 1, step(10), lo);           /* the next key-up starts afresh; the longest lift */
    CHECK(dwin_supply(&k) == 0u && !k.fell && !k.lifted);
    for (unsigned i = 0; i < 3u; i++) f = run(&k, f, step(10), 1400u);
    f = lift(&k, f, step(10), 1400u, &n); CHECK(same(f, step(10)) && n == 12u);
    f = call(&k, 0, 1, set, f);
    for (unsigned i = 0; i < 40u; i++) { f = run(&k, f, set, i % 4u == 3u ? 1359u : 1400u); CHECK(same(f, lo)); }     /* one low read in four */

    (void)call(&k, 0, 1, set, lo);              /* a protection or a cap put less there: never given back */
    f = 0.05f;
    for (unsigned i = 0; i < 9u; i++) { f = run(&k, f, set, 1400u); CHECK(same(f, 0.05f)); }

    /* power calls while keyed. The same power set again, at every read of the lift, neither jumps it nor ends it, and after
     * the lift the guard is still on (review-window-guard, 3) */
    f = call(&k, 0, 1, set, lo);
    for (unsigned i = 0; i < 12u; i++) {
        const float was = f;
        f = run(&k, f, set, 1400u);
        CHECK(f <= was * 1.0201f);
        const float g = call(&k, 1, 0, set, f);
        CHECK(same(f, g));
    }
    CHECK(same(f, set));
    f = run(&k, f, set, 1250u); CHECK(same(f, lo));
    for (unsigned i = 0; i < 20u; i++) { f = call(&k, 1, i & 1u, set, f); CHECK(same(f, lo)); f = run(&k, f, set, 1400u); CHECK(same(f, lo)); }
    f = call(&k, 1, 1, step(12), f); CHECK(same(f, step(12)));      /* out of the window by hand: as set */
    f = call(&k, 1, 1, set, f); CHECK(same(f, lo));                 /* and back: the edge, for good */
    f = run(&k, f, set, 1400u); CHECK(same(f, lo));

    /* the supply falls while the power is set outside: no second lift inside either */
    f = call(&k, 0, 1, set, lo);
    for (unsigned i = 0; i < 12u; i++) f = run(&k, f, set, 1400u);
    f = call(&k, 1, 1, step(12), f);
    f = run(&k, f, step(12), 1250u); CHECK(same(f, step(12)));
    for (unsigned i = 0; i < 5u; i++) f = run(&k, f, step(12), 1400u);
    f = call(&k, 1, 1, set, f); CHECK(same(f, lo));
    for (unsigned i = 0; i < 9u; i++) { f = run(&k, f, set, 1400u); CHECK(same(f, lo)); }

    /* more power by hand, on a clear supply: through the window by the lift, never at once */
    f = call(&k, 0, 1, step(3), 0.0f);
    for (unsigned i = 0; i < 9u; i++) { f = run(&k, f, step(3), 1400u); CHECK(same(f, step(3))); }
    f = call(&k, 1, 1, set, f); CHECK(same(f, lo));
    f = lift(&k, f, set, 1400u, &n); CHECK(same(f, set));
    f = call(&k, 1, 1, step(10), f); CHECK(same(f, set));
    f = lift(&k, f, step(10), 1400u, &n); CHECK(same(f, step(10)));
    f = call(&k, 1, 1, set, f); CHECK(same(f, set));                /* less: at once */

    f = call(&k, 0, 1, set, lo);                /* keyed, a recall of more power may not raise it: nor does the supply */
    f = call(&k, 1, 0, step(10), f);
    for (unsigned i = 0; i < 3u; i++) f = run(&k, f, step(10), 1400u);
    f = lift(&k, f, step(10), 1400u, &n);
    CHECK(same(f, set));
    f = call(&k, 0, 1, step(8), step(8));       /* set at the edge itself, then the same recall, capped as the radio caps it */
    f = call(&k, 1, 0, step(10), f);
    f = f < step(8) ? f : step(8);
    for (unsigned i = 0; i < 9u; i++) f = run(&k, f, step(10), 1400u);
    CHECK(f <= step(8));

    /* a recall to a power past the window, capped at one inside it by the lift: a low read still brings the edge */
    f = call(&k, 0, 1, set, lo);
    for (unsigned i = 0; i < 12u; i++) f = run(&k, f, set, 1400u);
    (void)call(&k, 1, 0, step(12), f);
    CHECK(same(f, set) && same(run(&k, f, step(12), 1250u), lo));
    /* and a factor kept from another band by a move, inside on a supply that doesn't clear it: the edge at the next read, never up */
    (void)call(&k, 0, 1, step(12), 0.0f);
    f = 0.095f;
    for (unsigned i = 0; i < 9u; i++) { f = run(&k, f, step(12), 1250u); CHECK(same(f, lo)); }

    f = call(&k, 0, 1, step(12), 0.0f);         /* outside the window: nothing taken, nothing given */
    for (unsigned i = 0; i < 9u; i++) { f = run(&k, f, step(12), i & 1u ? 1400u : 1200u); CHECK(same(f, step(12))); }

    /* any calls and reads at all: inside the window only after four clear reads, never after a low one; never over what is
     * set; up only by the lift or a call that may */
    uint32_t x = 1u;
    for (unsigned t = 0; t < 20000u; t++) {
        float s = step(1u + (x = x * 1664525u + 1013904223u) / 300000000u);
        unsigned good = 0, low = 0, in = 0;
        f = call(&k, 0, 1, s, f);
        for (unsigned i = 0; i < 40u; i++) {
            const float was = f;
            x = x * 1664525u + 1013904223u;
            if ((x >> 28) < 3u) {
                const int may = (x >> 20) & 1u;
                const float to = step(1u + ((x >> 8) & 0xFFu) % 14u);
                f = call(&k, 1, may, to, f);
                if (!may && f > was) f = was;
                if (f > was) CHECK(may);
                s = to;
            } else {
                const uint32_t v = (x >> 24 & 15u) == 0u ? 1300u : 1400u;
                good = v == 1400u ? good + 1u : 0u;
                low |= v == 1300u && in;
                f = run(&k, f, s, v);
                CHECK(f <= was * 1.0201f);
            }
            CHECK(f <= s + 1e-6f || f <= was);
            const int inside = f > 0.07925f && f < 0.10885f;
            in |= (unsigned)inside;
            CHECK(!inside || (good >= 4u && !low));
        }
    }
}

int main(void)
{
    table();
    steps();
    ten();
    bias();
    levels();
    key_up();
    printf("drivewin: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
