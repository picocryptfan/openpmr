/*
 * PMR-171 open firmware: the board identity, from what the image reads at start-up:
 * board variant A (row 0's input port bits 6-7, rfp_variant_a_read) and the mask of
 * expanders that did not answer (expander_start). The stock files for the PMR-171,
 * TBR-119 and Q900 are one build apart from their USB names
 * (docs/hardware-reference.md, model identity), so the stock tells the models apart
 * only by its saved model setting, which its menu and CAT 0x67 change; that setting,
 * and ours, are not read here. The table below is keyed by model id and variant A and
 * holds only the PMR-171's known boards; anything else, or a failed read, is unknown,
 * and the TX policy refuses every key-up on an unknown board (txp_check_tx_board).
 */
#ifndef RFP_BOARD_H
#define RFP_BOARD_H

#include <stddef.h>
#include <stdint.h>

#define RFP_BOARD_UNKNOWN 0xFFu  /* model and a of an unknown board */

/* What start-up read. a_status is rfp_variant_a_read's result (an rfp_status_t:
 * RFP_OK with a 1-3, RFP_BAD_VARIANT for bits 6-7 reading 3, anything else a failed
 * read); exp_failed is expander_start's mask (bit n: expander n did not answer). */
typedef struct {
    int     a_status;
    uint8_t a;
    uint8_t exp_failed;
    uint8_t saved_model; /* the stock's saved model 0-7 (eepromcal_saved_model), or
                          * RFP_BOARD_UNKNOWN when not readable (any value above 7 reads so) */
} rfp_board_inputs_t;

typedef struct rfp_board {
    uint8_t model;   /* model id 0-7 (enum cat_model), or RFP_BOARD_UNKNOWN */
    uint8_t a;       /* board variant A 1-3, or RFP_BOARD_UNKNOWN */
} rfp_board_t;

typedef struct {
    uint8_t     model;       /* model id 0-7 */
    uint8_t     a;           /* board variant A 1-3 */
    uint8_t     exp_needed;  /* expanders that must answer (bit n: expander n) */
    const char *name;
} rfp_board_row_t;

extern const rfp_board_row_t rfp_board_rows[];
extern const size_t          rfp_board_row_count;

/* Exactly one row matching: 1, *out its model and A. Otherwise (no row, more than one,
 * a failed or out-of-range read, a needed expander silent, NULL inputs): 0, *out unknown. */
int rfp_board_identify(const rfp_board_inputs_t *in, rfp_board_t *out);
int rfp_board_known(const rfp_board_t *b);
/* The model's name for a known board, NULL for an unknown one. */
const char *rfp_board_name(const rfp_board_t *b);

#endif
