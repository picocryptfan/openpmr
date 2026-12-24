/* Host tests for firmware/rfpath/rfp_board (the board identity). */
#include <stdio.h>
#include <string.h>
#include "rfp_board.h"
#include "rfpath.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static int ident_saved(int st, unsigned a, unsigned failed, unsigned saved, rfp_board_t *b)
{
    rfp_board_inputs_t in = { st, (uint8_t)a, (uint8_t)failed, (uint8_t)saved };
    return rfp_board_identify(&in, b);
}

static int ident(int st, unsigned a, unsigned failed, rfp_board_t *b)
{
    rfp_board_inputs_t in = { st, (uint8_t)a, (uint8_t)failed, RFP_BOARD_UNKNOWN };
    return rfp_board_identify(&in, b);
}

static int is_unknown(const rfp_board_t *b)
{
    return b->model == RFP_BOARD_UNKNOWN && b->a == RFP_BOARD_UNKNOWN && !rfp_board_known(b) && rfp_board_name(b) == NULL;
}

int main(void)
{
    rfp_board_t b;
    /* the one known combination: the PMR-171 on A 2, every expander answering */
    CHECK(ident(RFP_OK, 2, 0, &b) == 1);
    CHECK(b.model == 6 && b.a == 2 && rfp_board_known(&b));
    CHECK(rfp_board_name(&b) && strcmp(rfp_board_name(&b), "PMR-171") == 0);
    CHECK(rfp_board_row_count == 1);
    /* About's board line (known issue 25): the matched row's name and its variant A, from the
     * board the power tables use, never a fixed hardware version; nothing for a board not settled */
    {
        char lab[40];
        rfp_board_t u = { RFP_BOARD_UNKNOWN, RFP_BOARD_UNKNOWN }, other = { 6u, 3u };
        CHECK(rfp_board_label(&b, lab, sizeof lab) == strlen("PMR-171, board variant A 2"));
        CHECK(strcmp(lab, "PMR-171, board variant A 2") == 0);
        CHECK(rfp_board_label(&b, lab, 8) == 0 && lab[0] == '\0');   /* too small: nothing cut short */
        strcpy(lab, "x");
        CHECK(rfp_board_label(&u, lab, sizeof lab) == 0 && lab[0] == '\0');
        strcpy(lab, "x");
        CHECK(rfp_board_label(&other, lab, sizeof lab) == 0 && lab[0] == '\0');   /* no row for A 3 */
        strcpy(lab, "x");
        CHECK(rfp_board_label(NULL, lab, sizeof lab) == 0 && lab[0] == '\0');
        CHECK(rfp_board_label(&b, NULL, 0) == 0);
    }
    /* every other A and expander mask: unknown */
    for (unsigned a = 0; a < 256; a++)
        for (unsigned m = 0; m < 256; m++) {
            int r;
            memset(&b, 0x55, sizeof b);
            r = ident(RFP_OK, a, m, &b);
            if (a == 2 && m == 0) continue;
            CHECK(r == 0 && is_unknown(&b));
        }
    /* failed or refused reads: unknown, whatever a holds */
    {
        const int bad[] = { RFP_BAD_VARIANT, RFP_IO, RFP_BADARG, -1, 99 };
        for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            memset(&b, 0x55, sizeof b);
            CHECK(ident(bad[i], 2, 0, &b) == 0 && is_unknown(&b));
        }
    }
    /* the stock's saved model: PMR-171 (6) or not readable (0xFF, or above 7) keeps
     * today's rules; any other model 0-7 makes every combination unknown */
    for (unsigned s = 0; s < 256; s++) {
        int other = s <= 7u && s != 6u;
        unsigned wrong = 0;
        memset(&b, 0x55, sizeof b);
        int r = ident_saved(RFP_OK, 2, 0, s, &b);
        CHECK(other ? (r == 0 && is_unknown(&b)) : (r == 1 && b.model == 6 && b.a == 2 && rfp_board_known(&b)));
        for (unsigned a = 0; a < 256; a++)
            for (unsigned m = 0; m < 256; m++) {
                if (a == 2 && m == 0) continue;
                memset(&b, 0x55, sizeof b);
                if (ident_saved(RFP_OK, a, m, s, &b) != 0 || !is_unknown(&b)) wrong++;
            }
        CHECK(wrong == 0);
        memset(&b, 0x55, sizeof b);
        CHECK(ident_saved(RFP_IO, 2, 0, s, &b) == 0 && is_unknown(&b));
    }
    memset(&b, 0x55, sizeof b);
    CHECK(rfp_board_identify(NULL, &b) == 0 && is_unknown(&b));
    CHECK(rfp_board_identify(NULL, NULL) == 0);
    CHECK(!rfp_board_known(NULL) && rfp_board_name(NULL) == NULL);
    /* a table row never names a model outside 0-7 or an A outside 1-3 */
    for (size_t i = 0; i < rfp_board_row_count; i++)
        CHECK(rfp_board_rows[i].model <= 7 && rfp_board_rows[i].a >= 1 && rfp_board_rows[i].a <= 3 && rfp_board_rows[i].name);
    /* owner-asks: the model question. Saved 0-7 against the PMR-171's row (A 2, every expander):
     * asked only when the saved model names another; IS171 and OWNRISK give a known PMR-171,
     * NONE and RXONLY unknown, an answer out of range unknown; a match ignores the answer. */
    for (unsigned sm = 0; sm <= 0xFFu; sm++) {
        rfp_board_inputs_t in = { RFP_OK, 2u, 0u, (uint8_t)sm };
        const int other = sm <= 7u && sm != 6u;
        CHECK(rfp_board_mismatch(&in) == other);
        for (unsigned ans = 0; ans <= 255u; ans++) {
            memset(&b, 0x55, sizeof b);
            const int want = !other || ans == RFP_ASK_IS171 || ans == RFP_ASK_OWNRISK;
            const int got = rfp_board_apply(&in, (uint8_t)ans, &b);
            CHECK(got == want);
            CHECK(want ? (b.model == 6u && b.a == 2u && rfp_board_known(&b)) : (is_unknown(&b) && !rfp_board_known(&b)));
        }
    }
    /* no row matched (bad A, a failed read, a missing expander): never asked, every answer unknown */
    {
        const rfp_board_inputs_t none[] = { { RFP_OK, 1u, 0u, 0u }, { RFP_IO, 2u, 0u, 0u }, { RFP_OK, 2u, 0x01u, 0u }, { RFP_OK, 0u, 0u, 3u } };
        for (size_t i = 0; i < sizeof none / sizeof none[0]; i++) {
            CHECK(rfp_board_mismatch(&none[i]) == 0);
            for (unsigned ans = 0; ans < RFP_ASK_CHOICES; ans++) {
                memset(&b, 0x55, sizeof b);
                CHECK(rfp_board_apply(&none[i], (uint8_t)ans, &b) == 0 && is_unknown(&b));
            }
        }
        rfp_board_inputs_t q = { RFP_OK, 2u, 0u, 0u };
        CHECK(rfp_board_mismatch(NULL) == 0 && rfp_board_apply(NULL, RFP_ASK_IS171, &b) == 0 && is_unknown(&b));
        CHECK(rfp_board_apply(&q, RFP_ASK_IS171, NULL) == 0);
    }
    /* steps-30-fix-3 (#214 review point 2): an own-risk radio takes its saved model's steps, a yes-PMR-171
     * or a matching (or unread) saved model the board's */
    for (unsigned sm = 0; sm <= 0xFFu; sm++) {
        rfp_board_inputs_t in = { RFP_OK, 2u, 0u, (uint8_t)sm };
        const int other = sm <= 7u && sm != 6u;
        for (unsigned ans = 0; ans < RFP_ASK_CHOICES; ans++) {
            if (!rfp_board_apply(&in, (uint8_t)ans, &b))
                continue;
            CHECK(rfp_board_steps_model(&in, (uint8_t)ans, &b) == ((other && ans == RFP_ASK_OWNRISK) ? sm : 6u));
        }
    }
    CHECK(rfp_board_steps_model(NULL, RFP_ASK_OWNRISK, NULL) == RFP_BOARD_UNKNOWN);
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all firmware/rfpath board identity self-tests passed\n");
    return 0;
}
