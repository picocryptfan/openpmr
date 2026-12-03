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
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all firmware/rfpath board identity self-tests passed\n");
    return 0;
}
