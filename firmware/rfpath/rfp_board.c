/* PMR-171 open firmware: the board identity (rfp_board.h). */
#include <stdio.h>
#include "rfp_board.h"
#include "rfpath.h"

/* The PMR-171 (model 6, the owner, 29 Nov 2026) on variant A 2 with all eight
 * expanders: the unit's stock-ram record (docs/reports, rx-switch and rx-fix). */
const rfp_board_row_t rfp_board_rows[] = {
    { 6u, 2u, 0xFFu, "PMR-171" },
};
const size_t rfp_board_row_count = sizeof rfp_board_rows / sizeof rfp_board_rows[0];

static const rfp_board_row_t *row_for(const rfp_board_t *b)
{
    if (b == NULL) return NULL;
    for (size_t i = 0; i < rfp_board_row_count; i++)
        if (rfp_board_rows[i].model == b->model && rfp_board_rows[i].a == b->a) return &rfp_board_rows[i];
    return NULL;
}

/* the one row the variant and the expanders match, the saved model aside; NULL for none or two */
static const rfp_board_row_t *board_row(const rfp_board_inputs_t *in)
{
    const rfp_board_row_t *hit = NULL;
    int hits = 0;
    if (in == NULL || in->a_status != RFP_OK || in->a < 1u || in->a > 3u) return NULL;
    for (size_t i = 0; i < rfp_board_row_count; i++) {
        const rfp_board_row_t *r = &rfp_board_rows[i];
        if (r->a == in->a && (in->exp_failed & r->exp_needed) == 0u) { hit = r; hits++; }
    }
    return hits == 1 ? hit : NULL;
}

int rfp_board_identify(const rfp_board_inputs_t *in, rfp_board_t *out)
{
    const rfp_board_row_t *hit;
    if (out == NULL) return 0;
    out->model = RFP_BOARD_UNKNOWN;
    out->a = RFP_BOARD_UNKNOWN;
    hit = board_row(in);
    if (hit == NULL) return 0;
    /* the stock's saved model names another radio: a TBR-119 or Q900 built like this
     * board would match its row, so receive only (the setting proves nothing, but a
     * unit of this model set to another only loses TX) */
    if (in->saved_model <= 7u && in->saved_model != hit->model) return 0;
    out->model = hit->model;
    out->a = hit->a;
    return 1;
}

int rfp_board_mismatch(const rfp_board_inputs_t *in)
{
    const rfp_board_row_t *hit = board_row(in);
    return hit != NULL && in->saved_model <= 7u && in->saved_model != hit->model;
}

int rfp_board_apply(const rfp_board_inputs_t *in, uint8_t answer, rfp_board_t *out)
{
    const rfp_board_row_t *hit;
    if (rfp_board_identify(in, out)) return 1;   /* the saved model matches, or none was read: never asked */
    if (out == NULL || !rfp_board_mismatch(in)) return 0;
    if (answer != RFP_ASK_IS171 && answer != RFP_ASK_OWNRISK) return 0;   /* not asked yet, or receive only */
    hit = board_row(in);
    out->model = hit->model;   /* the matched row's tables: the PMR-171's, the only row today */
    out->a = hit->a;
    return 1;
}

uint8_t rfp_board_steps_model(const rfp_board_inputs_t *in, uint8_t answer, const rfp_board_t *b)
{
    if (b == NULL) return RFP_BOARD_UNKNOWN;
    if (answer == RFP_ASK_OWNRISK && rfp_board_known(b) && rfp_board_mismatch(in)) return in->saved_model;
    return b->model;
}
int rfp_board_known(const rfp_board_t *b)
{
    return row_for(b) != NULL;
}

const char *rfp_board_name(const rfp_board_t *b)
{
    const rfp_board_row_t *r = row_for(b);
    return r ? r->name : NULL;
}

size_t rfp_board_label(const rfp_board_t *b, char *out, size_t n)
{
    const rfp_board_row_t *r = row_for(b);
    int len;
    if (out == NULL || n == 0u) return 0u;
    out[0] = '\0';
    if (r == NULL) return 0u;
    len = snprintf(out, n, "%s, board variant A %u", r->name, (unsigned)r->a);
    if (len < 0 || (size_t)len >= n) { out[0] = '\0'; return 0u; }
    return (size_t)len;
}
