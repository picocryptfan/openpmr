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

/* owner-asks (the owner, 8 Dec 2026): a saved model naming another radio than the matched row
 * asks at start-up "Is this radio a PMR-171?" and, on no, "TX on this model is untested. Enable
 * TX at your own risk?". The answer, kept in setting 671: */
enum { RFP_ASK_NONE = 0,     /* not asked yet: receive only, and start-up asks */
       RFP_ASK_IS171 = 1,    /* yes, a PMR-171: runs as one */
       RFP_ASK_OWNRISK = 2,  /* not a PMR-171, TX at the user's own risk: the matched row's tables, every rule */
       RFP_ASK_RXONLY = 3,   /* not a PMR-171, no TX: receive only */
       RFP_ASK_CHOICES = 4 };
/* 1: the variant and expanders match one row, but the saved model (0-7) names another: ask */
int rfp_board_mismatch(const rfp_board_inputs_t *in);
/* rfp_board_identify, then on a mismatch the answer: IS171 or OWNRISK give the matched row
 * (known, so TX goes through txpolicy's every rule and protection as on a PMR-171); NONE and
 * RXONLY leave it unknown (receive only). A matching or unread saved model ignores the answer. */
int rfp_board_apply(const rfp_board_inputs_t *in, uint8_t answer, rfp_board_t *out);
/* steps-30-fix-3 (#214 review point 2): the model whose power steps the board takes (eepromcal_steps).
 * An own-risk answer runs the matched row's tables, so b is the PMR-171, but the radio is the saved
 * model: its steps are that model's. A yes-PMR-171 or a matching model: b's model. NULL b: unknown. */
uint8_t rfp_board_steps_model(const rfp_board_inputs_t *in, uint8_t answer, const rfp_board_t *b);

extern const rfp_board_row_t rfp_board_rows[];
extern const size_t          rfp_board_row_count;

/* Exactly one row matching: 1, *out its model and A. Otherwise (no row, more than one,
 * a failed or out-of-range read, a needed expander silent, NULL inputs): 0, *out unknown. */
int rfp_board_identify(const rfp_board_inputs_t *in, rfp_board_t *out);
int rfp_board_known(const rfp_board_t *b);
/* Stock mode's model (the serial update, review-331-2): 1 only when the stock's saved model was read (0-7)
 * and names the one row the variant and expanders match; *out that row. Never from the owner's answer to
 * the start-up question, never from an unread saved model: otherwise 0, *out unknown. */
int rfp_board_saved_match(const rfp_board_inputs_t *in, rfp_board_t *out);
/* The model's name for a known board, NULL for an unknown one. */
const char *rfp_board_name(const rfp_board_t *b);
/* About's board line (known issue 25): the matched row's name and variant A, as
 * "PMR-171, board variant A 2", in out (n bytes); its length. 0 and out empty for an unknown
 * board, NULL inputs or an n too small: the caller says "not known". No hardware version is
 * claimed: which marking each variant A is, is not known (docs/hardware-unknowns.md, 11). */
size_t rfp_board_label(const rfp_board_t *b, char *out, size_t n);

#endif
