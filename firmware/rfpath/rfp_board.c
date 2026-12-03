/* PMR-171 open firmware: the board identity (rfp_board.h). */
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

int rfp_board_identify(const rfp_board_inputs_t *in, rfp_board_t *out)
{
    const rfp_board_row_t *hit = NULL;
    int hits = 0;
    if (out == NULL) return 0;
    out->model = RFP_BOARD_UNKNOWN;
    out->a = RFP_BOARD_UNKNOWN;
    if (in == NULL || in->a_status != RFP_OK || in->a < 1u || in->a > 3u) return 0;
    for (size_t i = 0; i < rfp_board_row_count; i++) {
        const rfp_board_row_t *r = &rfp_board_rows[i];
        if (r->a == in->a && (in->exp_failed & r->exp_needed) == 0u) { hit = r; hits++; }
    }
    if (hits != 1) return 0;
    /* the stock's saved model names another radio: a TBR-119 or Q900 built like this
     * board would match its row, so receive only (the setting proves nothing, but a
     * unit of this model set to another only loses TX) */
    if (in->saved_model <= 7u && in->saved_model != hit->model) return 0;
    out->model = hit->model;
    out->a = hit->a;
    return 1;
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
