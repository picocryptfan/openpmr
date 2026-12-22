/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-modes: every mode set by CAT 0x0A and by the link's STATE_SET, from every radio state, under
 * each setting the rule reads, and read back by CAT 0x0B and the link's STATE as set.
 */
#include <stdio.h>
#include "cat_dispatch.h"

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { if (fails++ < 40) printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

enum gate { G_ALWAYS, G_FM, G_EN };   /* applies always; with the I/Q shift on; with UHSDR's enable */
#define KEEP 2                        /* the side is kept as it was */
struct row { uint8_t wire, rm, cw, digi, gate, cat_back, link_back; };

/* CAT 0x0A: stock CAT's codes (cat_proto.h); WFM, PKT and DMR have no radio mode */
static const struct row cat_rows[] = {
    { CAT_M_USB,  CAT_RM_USB,  KEEP, KEEP, G_ALWAYS, CAT_M_USB,  1 },
    { CAT_M_LSB,  CAT_RM_LSB,  KEEP, KEEP, G_ALWAYS, CAT_M_LSB,  0 },
    { CAT_M_CWR,  CAT_RM_CW,   0,    KEEP, G_EN,     CAT_M_CWR,  2 },
    { CAT_M_CWL,  CAT_RM_CW,   0,    KEEP, G_EN,     CAT_M_CWR,  2 },   /* round 5: CW-L is CW */
    { CAT_M_AM,   CAT_RM_AM,   KEEP, KEEP, G_ALWAYS, CAT_M_AM,   4 },
    { CAT_M_NFM,  CAT_RM_FM,   KEEP, KEEP, G_FM,     CAT_M_NFM,  5 },
    { CAT_M_DIGI, CAT_RM_DIGI, KEEP, KEEP, G_EN,     CAT_M_DIGI, 0xFF },   /* link: 6 or 7, DIGI's side kept */
};
/* the link's STATE_SET: docs/protocol.md, 0 LSB, 1 USB, 2 CW, 3 CW reverse, 4 AM, 5 FM, 6 DIGI-L, 7 DIGI-U */
static const struct row link_rows[] = {
    { 0, CAT_RM_LSB,  KEEP, KEEP, G_ALWAYS, CAT_M_LSB,  0 },
    { 1, CAT_RM_USB,  KEEP, KEEP, G_ALWAYS, CAT_M_USB,  1 },
    { 2, CAT_RM_CW,   0,    KEEP, G_EN,     CAT_M_CWR,  2 },
    { 3, CAT_RM_CW,   0,    KEEP, G_EN,     CAT_M_CWR,  2 },   /* round 5: CW-R is CW */
    { 4, CAT_RM_AM,   KEEP, KEEP, G_ALWAYS, CAT_M_AM,   4 },
    { 5, CAT_RM_FM,   KEEP, KEEP, G_FM,     CAT_M_NFM,  5 },
    { 6, CAT_RM_DIGI, KEEP, 1,    G_EN,     CAT_M_DIGI, 6 },
    { 7, CAT_RM_DIGI, KEEP, 0,    G_EN,     CAT_M_DIGI, 7 },
};

static int same(const struct cat_rsel *a, const struct cat_rsel *b)
{
    return a->mode == b->mode && a->cw_lsb == b->cw_lsb && a->digi_lsb == b->digi_lsb;
}

/* One set, as the glue does it: the wire mode over the state, then the rule; checks the state after
 * and both read-backs. */
static void one(const struct cat_rsel *from, const struct row *r, int link, int en, int fm)
{
    struct cat_rsel now = *from, want = *from;
    const int ok = link ? cat_rsel_from_link(r->wire, &want) : cat_rsel_from_cat(r->wire, &want);
    CHECK(ok == 1);
    const int changed = cat_rsel_set(&now, &want, en, fm);
    const int applies = r->gate == G_ALWAYS || (r->gate == G_FM && fm) || (r->gate == G_EN && en);
    struct cat_rsel exp = *from;
    if (applies) {
        exp.mode = r->rm;
        if (r->cw != KEEP) exp.cw_lsb = r->cw;
        if (r->digi != KEEP) exp.digi_lsb = r->digi;
    }
    CHECK(same(&now, &exp));
    CHECK(changed == !same(&exp, from));
    if (applies) {
        CHECK(cat_rsel_to_cat(&now) == r->cat_back);
        CHECK(cat_rsel_to_link(&now) == (r->link_back != 0xFF ? r->link_back : (from->digi_lsb ? 6 : 7)));
    }
    if (fails && !same(&now, &exp) && fails < 5)
        printf("  from mode %u cw %u digi %u, %s %u, en %d fm %d: got mode %u cw %u digi %u\n",
               from->mode, from->cw_lsb, from->digi_lsb, link ? "link" : "CAT", r->wire, en, fm,
               now.mode, now.cw_lsb, now.digi_lsb);
}

int main(void)
{
    int pairs = 0;
    for (unsigned m = 0; m <= CAT_RM_COUNT; m++)          /* every radio state, the other mode too */
        for (unsigned side = 0; side < 4; side++) {
            const struct cat_rsel from = { (uint8_t)m, (uint8_t)(side & 1u), (uint8_t)(side >> 1) };
            for (int en = 0; en < 2; en++)
                for (int fm = 0; fm < 2; fm++) {
                    for (unsigned i = 0; i < sizeof cat_rows / sizeof cat_rows[0]; i++, pairs++)
                        one(&from, &cat_rows[i], 0, en, fm);
                    for (unsigned i = 0; i < sizeof link_rows / sizeof link_rows[0]; i++, pairs++)
                        one(&from, &link_rows[i], 1, en, fm);
                    /* no radio mode: CAT's WFM, PKT, DMR and past them; the link past 7 */
                    for (unsigned w = 0; w < 256; w++) {
                        struct cat_rsel s = from;
                        const int cat_none = w == CAT_M_WFM || w >= CAT_M_PKT;
                        CHECK(cat_rsel_from_cat((uint8_t)w, &s) == !cat_none && (!cat_none || same(&s, &from)));
                        s = from;
                        CHECK(cat_rsel_from_link((uint8_t)w, &s) == (w <= 7u) && (w <= 7u || same(&s, &from)));
                    }
                }
        }
    /* the radio's state read back: each state gives the wire mode that sets it again (round 5: CW-R sets CW, read as CW) */
    for (unsigned i = 0; i < sizeof link_rows / sizeof link_rows[0]; i++) {
        struct cat_rsel s = { CAT_RM_USB, 0, 0 };
        CHECK(cat_rsel_from_link(link_rows[i].wire, &s) && cat_rsel_to_link(&s) == link_rows[i].link_back);
    }
    /* the owner's default settings (AM's enable off, the I/Q shift on, CW and DIGI on): every mode
     * set from USB, and the 9 Dec case, FM by CAT after USB */
    for (unsigned i = 0; i < sizeof cat_rows / sizeof cat_rows[0]; i++) {
        struct cat_rsel now = { CAT_RM_USB, 0, 0 }, want = now;
        CHECK(cat_rsel_from_cat(cat_rows[i].wire, &want) && (cat_rsel_set(&now, &want, cat_rows[i].wire == CAT_M_AM ? 0 : 1, 1)
              || cat_rows[i].wire == CAT_M_USB) && cat_rsel_to_cat(&now) == cat_rows[i].cat_back);
    }
    printf("catmode: %d pairs, %d checks, %d failed\n", pairs, checks, fails);
    return fails != 0;
}
