/* The serial update's answers in the running app (fwupdate/serupd.c): BEGIN's refusals in order, and
 * UPDATE_GET's hash spread over passes. */
#include <stdio.h>
#include <string.h>
#include "serupd.h"
#include "rfpath.h"
#include "rfp_board.h"
#include "eepromcal.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); fails++; } } while (0)

static uint8_t img[3000];
static unsigned calls;
static const uint8_t *at(void *ctx, uint32_t off, uint32_t len) { (void)ctx; (void)len; calls++; return img + off; }

/* the writer's block from a BEGIN, field by field, over a block full of 0xEE */
static void t_handoff(void)
{
    static fw_handoff_t h;
    fw_begin_t b;
    memset(&b, 0, sizeof b);
    for (unsigned i = 0; i < 32; i++) { b.sha256[i] = (uint8_t)(0x40 + i); b.first[i] = (uint8_t)(0x80 + i); }
    b.size = 1000003u; b.model = 6; b.variant = FW_NOT_STATED; b.chunk = 992;
    memset(&h, 0xEE, sizeof h);
    su_handoff_fill(&h, &b, FW_LINK_BT, 6, 0, 15120);
    CHECK(h.magic == FW_HANDOFF_MAGIC && h.version == FW_HANDOFF_VERSION && h.size == sizeof h, "handoff: magic, version, size");
    CHECK(h.link == FW_LINK_BT && h.model == 6 && h.variant == 0 && h.takeover_links == 0, "handoff: link, model, variant, no takeover");
    CHECK(h.image_size == 1000003u && !memcmp(h.sha256, b.sha256, 32) && !memcmp(h.first, b.first, 32), "handoff: size, SHA-256, first 32 bytes");
    CHECK(h.image_model == 6 && h.image_variant == FW_NOT_STATED && h.chunk == 992, "handoff: the image's model, variant, chunk");
    CHECK(h.battery_mv == 15120 && h.floor_mv == SU_FLOOR_MV, "handoff: battery and floor");
    int zero = 1;
    for (const uint8_t *p = &h.n_desc; p < (const uint8_t *)(&h + 1); p++) if (*p) zero = 0;
    CHECK(zero, "handoff: n_desc to crc zero, for Pmr171Update_Handoff");
    su_handoff_fill(&h, &b, FW_LINK_USB, 6, 0, 70000);
    CHECK(h.link == FW_LINK_USB && h.battery_mv == 0xFFFFu, "handoff: USB, the battery capped");
}

/* stock mode in the running firmware: the flag, the known list, the handoff field, the store's erase */
static int er_list[16], er_n, er_fail_at = -1;
static fw_begin_t stock_b;   /* t_stock's V3.7.7 BEGIN, for t_go_yes */
static int er_calls;
static int er(void *ctx, uint32_t sectors)   /* bit n: sector n */
{
    (void)ctx;
    er_calls++;
    for (int s = 0; s < 32; s++)
        if (sectors >> s & 1u) { if (er_n < 16) er_list[er_n++] = s; if (s == er_fail_at) return -1; }
    return 0;
}
/* the glue's su_model_for in stock mode: the saved match first, then su_model */
static uint8_t stock_model(const fw_begin_t *b, uint8_t setting, const rfp_board_inputs_t *in)
{
    rfp_board_t m;
    const int read = rfp_board_saved_match(in, &m);
    return su_model(b, setting, read, m.model);
}
/* start-up's pmr171_stock_saved_model (Pmr171Expander_Init): the import's blank-type rule on the board identified
 * with no saved model; the glue then puts it in the board inputs' saved_model for stock_model */
static uint8_t stock_saved(const uint8_t *head, size_t got, const rfp_board_inputs_t *in)
{
    rfp_board_inputs_t bare = *in;
    rfp_board_t b;
    bare.saved_model = RFP_BOARD_UNKNOWN;
    (void)rfp_board_identify(&bare, &b);
    return eepromcal_saved_model_board(head, got, b.model, b.a);
}
static uint8_t stock_model_head(const fw_begin_t *b, const uint8_t *head, size_t got, rfp_board_inputs_t in)
{
    in.saved_model = stock_saved(head, got, &in);
    return stock_model(b, 6, &in);
}

static void t_stock(void)
{
    static const uint8_t v377[32] = { 0xe6, 0xe4, 0x85, 0x4f, 0x59, 0x39, 0x47, 0x39, 0x63, 0x22, 0x0f, 0xf7, 0x81, 0xbc, 0x40, 0x8e, 0x25, 0x0f, 0x4a, 0xcd, 0x41, 0x8c, 0xa4, 0xf1, 0xf8, 0xda, 0x00, 0x9e, 0xb4, 0x43, 0x9b, 0x8a };
    static const uint8_t v376[32] = { 0x6e, 0xc1, 0x0f, 0x71, 0xd1, 0x3e, 0x7a, 0xca, 0x1e, 0x2c, 0xf4, 0xc2, 0x43, 0x73, 0x63, 0x71, 0xbb, 0x24, 0x47, 0xae, 0xe7, 0x10, 0x13, 0x44, 0x5a, 0xc9, 0xa5, 0x15, 0x6e, 0xaf, 0x92, 0x09 };
    static fw_handoff_t h;
    const fu_env_t ok = { 0 }, txing = { 1, 0, 0 };
    const uint32_t sp = FW_SP_LOW + 0x1000u, pc = FW_APP_BASE + 0x201u;
    fw_begin_t b, x;
    memset(&b, 0, sizeof b);
    memcpy(b.first, &sp, 4); memcpy(b.first + 4, &pc, 4);
    b.size = 1369200u; b.model = 6; b.variant = FW_NOT_STATED; b.chunk = 992; b.stock = 1; b.erase = 1; memcpy(b.sha256, v377, 32);
    stock_b = b;
    CHECK(su_begin_why(&ok, &b, 6, 0, 15000) == 0, "stock: V3.7.7 by its size and SHA-256 passes");
    x = b; x.size = 1369216u;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == 0, "stock: V3.7.7 by its padded size too");
    x = b; x.sha256[31] ^= 1u;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "stock: one bit off the SHA-256 is refused (6)");
    x = b; x.size = 1369248u;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "stock: another size is refused (6)");
    x = b; x.stock = 0;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_STOCK, "V3.7.7 without the stock flag: refused as a stock file (10)");
    x.model = 9; CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_STOCK, "the same, naming another model (10)");
    x.model = FW_NOT_STATED; CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_STOCK, "the same, naming none (10)");
    x = b; x.model = FW_NOT_STATED;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_MODEL, "stock: the model not stated is refused (5)");
    CHECK(su_begin_why(&ok, &b, 7, 0, 15000) == FW_R_MODEL, "stock: a radio with no layout row is refused (5)");
    x = b; x.size = 1134380u; memcpy(x.sha256, v376, 32);
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == 0, "stock: V3.7.6");
    CHECK(fw_stock_known(&x, 6) && fw_stock_known(&x, 6)->size == 1134400u, "known: V3.7.6's padded size");
    x.stock = 0;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_STOCK, "V3.7.6 without the flag: refused as a stock file (10)");
    CHECK(su_begin_why(&ok, &b, 6, 0, SU_FLOOR_MV - 1) == FW_R_FLOOR, "stock: the floor holds (4)");
    CHECK(su_begin_why(&txing, &b, 6, 0, 15000) == FW_R_TX, "stock: TX refuses (1)");
    su_handoff_fill(&h, &b, FW_LINK_USB, 6, 0, 15000);
    CHECK(h.version == 4u && h.stock == 1u, "handoff: version 4, the stock flag set");
    x = b; x.stock = 0;
    su_handoff_fill(&h, &x, FW_LINK_USB, 6, 0, 15000);
    CHECK(h.stock == 0u, "handoff: no stock flag for an OpenPMR BEGIN");
    er_n = 0; er_fail_at = -1;
    CHECK(su_stock_erase(&b, 6, 0, er, NULL) == 0 && er_calls == 1 && er_n == 2 && er_list[0] == 12 && er_list[1] == 13,
          "store erase: 12 and 13 in one call; 10-11, which the running firmware's guard refuses, left to the writer");
    er_n = 0; x = b; x.sha256[0] ^= 1u;
    CHECK(su_stock_erase(&x, 6, 0, er, NULL) == FW_R_IMAGE && er_n == 0, "store erase: an unknown file erases nothing");
    er_n = 0; x = b; x.stock = 0;
    CHECK(su_stock_erase(&x, 6, 0, er, NULL) == FW_R_IMAGE && er_n == 0, "store erase: not stock mode, nothing");
    er_n = 0;
    CHECK(su_stock_erase(&b, 7, 0, er, NULL) == FW_R_IMAGE && er_n == 0, "store erase: a model with no row, nothing");
    er_n = 0; x = b; x.first[3] = 0x30;
    CHECK(su_stock_erase(&x, 6, 0, er, NULL) == FW_R_IMAGE && er_n == 0, "store erase: a bad stack pointer, nothing");
    er_n = 0; er_fail_at = 12;   /* our store */
    CHECK(su_stock_erase(&b, 6, 0, er, NULL) == FW_R_FLASH && er_n == 1, "store erase: a failed erase is told (7)");
    er_fail_at = -1;

    /* the missing row itself, the model stated and the radio's the same (7: no row) */
    x = b; x.model = 7;
    CHECK(su_begin_why(&ok, &x, 7, 0, 15000) == FW_R_MODEL, "stock: model 7 on radio 7, no layout row, is refused (5)");
    er_n = 0;
    CHECK(su_stock_erase(&x, 7, 0, er, NULL) == FW_R_IMAGE && er_n == 0, "store erase: model 7 on radio 7, no row, nothing");

    /* stock mode checks the board's own model, never the setting */
    CHECK(su_model(&b, 6, 1, 6) == 6, "model: stock, the board read as the PMR-171");
    CHECK(su_model(&b, 6, 1, 7) == 7, "model: stock, the board's model, the setting at 6 aside");
    CHECK(su_model(&b, 6, 0, 6) == FW_NOT_STATED, "model: stock, the board not known");
    x = b; x.stock = 0;
    CHECK(su_model(&x, 6, 0, 7) == 6, "model: an OpenPMR image, the setting as before");
    CHECK(su_begin_why(&ok, &b, su_model(&b, 6, 1, 7), 0, 15000) == FW_R_MODEL, "stock: a board of model 7 with the setting at 6 is refused (5)");
    CHECK(su_begin_why(&ok, &b, su_model(&b, 6, 0, 0), 0, 15000) == FW_R_MODEL, "stock: a board not known is refused (5)");
    CHECK(su_begin_why(&ok, &b, su_model(&b, 7, 1, 6), 0, 15000) == 0, "stock: the board's 6 with the setting at 7 passes");
    er_n = 0;
    CHECK(su_go(&h, &b, FW_LINK_USB, su_model(&b, 6, 1, 7), 0, 15000, 1, er, NULL) == FW_R_IMAGE && er_n == 0,
          "go: the board's model 7, nothing erased");

    /* stock mode's model as the glue takes it (su_model_for): only a saved model read and matching */
    {
        const rfp_board_inputs_t other = { RFP_OK, 2u, 0u, 3u }, unread = { RFP_OK, 2u, 0u, RFP_BOARD_UNKNOWN },
                                 same = { RFP_OK, 2u, 0u, 6u };
        rfp_board_t board, m;
        CHECK(rfp_board_apply(&other, RFP_ASK_OWNRISK, &board) && board.model == 6,
              "board: the own-risk answer makes the board model 6 (TX), as before");
        CHECK(stock_model(&b, 6, &other) == FW_NOT_STATED,
              "model: stock, a saved model naming another radio, answered own risk: not stated");
        CHECK(rfp_board_apply(&other, RFP_ASK_IS171, &board) && board.model == 6 && !rfp_board_saved_match(&other, &m)
              && m.model == RFP_BOARD_UNKNOWN, "model: stock, answered a PMR-171 over a saved model naming another: not stated either");
        CHECK(rfp_board_identify(&unread, &board) && board.model == 6, "board: an unread saved model gives model 6, as before");
        CHECK(stock_model(&b, 6, &unread) == FW_NOT_STATED,
              "model: stock, the saved model not read: not stated");
        CHECK(su_begin_why(&ok, &b, stock_model(&b, 6, &unread), 0, 15000) == FW_R_MODEL,
              "stock: the saved model not read is refused (5)");
        er_n = 0;
        CHECK(su_go(&h, &b, FW_LINK_USB, stock_model(&b, 6, &other), 0, 15000, 1, er, NULL)
              != FW_R_NONE && er_n == 0, "go: the own-risk board, nothing erased");
        CHECK(stock_model(&b, 7, &same) == 6, "model: stock, the saved model read and matching");
        CHECK(rfp_board_saved_match(NULL, &m) == 0 && m.model == RFP_BOARD_UNKNOWN && rfp_board_saved_match(&same, NULL) == 0,
              "board: saved match, NULL inputs");
    }

    /* review-331-3 high: the chip's header with a blank type byte (ff 00, the test unit's on 7 Dec). Stock mode reads
     * setting 63 by the import's rule (type 16 on a PMR-171 {6, 2} only); the plain read, as before, refuses (5) */
    {
        static uint8_t head[EEPROMCAL_MODEL_READ_LEN];
        const rfp_board_inputs_t b62 = { RFP_OK, 2u, 0u, RFP_BOARD_UNKNOWN };
        const rfp_board_inputs_t others[] = { { RFP_OK, 1u, 0u, RFP_BOARD_UNKNOWN }, { RFP_OK, 3u, 0u, RFP_BOARD_UNKNOWN },
                                              { RFP_IO, 0u, 0u, RFP_BOARD_UNKNOWN }, { RFP_OK, 2u, 0xFFu, RFP_BOARD_UNKNOWN } };
        rfp_board_inputs_t plain = b62;
        memset(head, 0x5A, sizeof head);
        head[0] = EEPROMCAL_TYPE_BLANK; head[1] = EEPROMCAL_IN_USE;
        head[2u * EEPROMCAL_ID_MODEL] = 0; head[2u * EEPROMCAL_ID_MODEL + 1u] = 6;
        plain.saved_model = eepromcal_saved_model(head, sizeof head);
        CHECK(stock_model(&b, 6, &plain) == FW_NOT_STATED, "blank type: the plain read (before this fix) refuses");
        CHECK(stock_model_head(&b, head, sizeof head, b62) == 6, "blank type: ff 00, setting 63 = 6, board {6,2}: model 6");
        CHECK(su_begin_why(&ok, &b, stock_model_head(&b, head, sizeof head, b62), 0, 15000) == 0,
              "blank type: ff 00, setting 63 = 6, board {6,2}: stock mode goes ahead");
        for (unsigned k = 0; k < sizeof others / sizeof others[0]; k++)
            CHECK(stock_model_head(&b, head, sizeof head, others[k]) == FW_NOT_STATED,
                  "blank type: ff 00 on another board (variant 1 or 3, unread, expanders failed): refused");
        CHECK(stock_model_head(&b, head, sizeof head - 1, b62) == FW_NOT_STATED, "blank type: a short read: refused");
        const uint8_t not6[][2] = { { 0, 3 }, { 0, 7 }, { 0, 8 }, { 0xFF, 0xFF }, { 0, 0 } };
        for (unsigned k = 0; k < sizeof not6 / sizeof not6[0]; k++) {
            head[2u * EEPROMCAL_ID_MODEL] = not6[k][0]; head[2u * EEPROMCAL_ID_MODEL + 1u] = not6[k][1];
            CHECK(stock_model_head(&b, head, sizeof head, b62) == FW_NOT_STATED,
                  "blank type: setting 63 not 6 (another radio, past 7, never written): refused");
            CHECK(su_begin_why(&ok, &b, stock_model_head(&b, head, sizeof head, b62), 0, 15000) == FW_R_MODEL,
                  "blank type: setting 63 not 6: refused (5)");
        }
        head[2u * EEPROMCAL_ID_MODEL] = 0; head[2u * EEPROMCAL_ID_MODEL + 1u] = 6;
        head[1] = 0xFFu;
        CHECK(stock_model_head(&b, head, sizeof head, b62) == FW_NOT_STATED, "blank type, chip not in use: refused");
        head[0] = 12u; head[1] = EEPROMCAL_IN_USE;
        CHECK(stock_model_head(&b, head, sizeof head, b62) == FW_NOT_STATED, "type 12: refused");
        head[0] = 16u;
        CHECK(stock_model_head(&b, head, sizeof head, b62) == 6 && stock_model_head(&b, head, sizeof head, others[0]) == FW_NOT_STATED,
              "type 16: board {6,2} passes as before, another board still refused");
        CHECK(stock_model_head(&b, NULL, sizeof head, b62) == FW_NOT_STATED, "no read: refused");
    }

    /* go: every refusal before the erase; the store erased only when the handoff follows */
    er_n = 0;
    CHECK(su_go(&h, &b, FW_LINK_USB, 6, 0, 15000, 0, er, NULL) == SU_R_NO_WRITER && er_n == 0, "go: no writer, nothing erased");
    CHECK(su_go(&h, &b, FW_LINK_USB, 6, 0, SU_FLOOR_MV - 1, 1, er, NULL) == FW_R_FLOOR && er_n == 0, "go: under the floor, nothing erased (4)");
    x = b; x.sha256[5] ^= 1u;
    CHECK(su_go(&h, &x, FW_LINK_USB, 6, 0, 15000, 1, er, NULL) == FW_R_IMAGE && er_n == 0, "go: an unknown file, nothing erased (6)");
    memset(&h, 0, sizeof h);
    CHECK(su_go(&h, &b, FW_LINK_BT, 6, 0, SU_FLOOR_MV, 1, er, NULL) == 0 && er_n == 2 && er_list[0] == 12 && er_list[1] == 13,
          "go: all checks pass, the store erased");
    CHECK(h.erase == 1u, "go: the handoff carries the erase, so the writer takes 10-11");
    CHECK(h.stock == 1u && h.battery_mv == SU_FLOOR_MV && h.floor_mv == SU_FLOOR_MV && h.link == FW_LINK_BT,
          "go: the handoff carries the reading that passed the floor");
    {   /* the writer's own start checks, on what the handoff carries: none can refuse now */
        fw_begin_t y;
        memset(&y, 0, sizeof y);
        y.size = h.image_size; memcpy(y.sha256, h.sha256, 32); memcpy(y.first, h.first, 32);
        y.model = h.image_model; y.variant = h.image_variant; y.chunk = h.chunk; y.stock = h.stock;
        CHECK(fw_check_stock(&y, h.model, h.variant) == 0 && fw_stock_known(&y, h.model) != NULL && h.battery_mv >= h.floor_mv,
              "go: the writer's start takes the handoff (image, known file, floor)");
    }
    er_n = 0; er_fail_at = 13;
    CHECK(su_go(&h, &b, FW_LINK_USB, 6, 0, 15000, 1, er, NULL) == FW_R_FLASH && er_n == 2, "go: a failed erase is told (7)");
    er_fail_at = -1; er_n = 0; x = b; x.stock = 0;
    CHECK(su_go(&h, &x, FW_LINK_USB, 6, 0, 15000, 1, er, NULL) == 0 && er_n == 0 && h.stock == 0u, "go: an OpenPMR image erases nothing");
}

/* the confirm's Yes: the save once before the handoff (the writer, whose first erase is the update's first),
 * none in stock mode */
static char ylog[8];
static unsigned ylen;
static int y_writer, y_fail;
static void y_put(char c) { if (ylen < sizeof ylog - 1) ylog[ylen++] = c; }
static int y_ready(void *x) { (void)x; return y_writer; }
static int y_save(void *x) { (void)x; y_put('S'); return y_fail; }
static void y_saved(void *x, int ok) { (void)x; y_put(ok ? 'k' : 'f'); }
static void y_handoff(void *x) { CHECK(x == ylog, "yes: the handoff gets ctx"); y_put('H'); }
static const char *y_run(int stock, int writer, int fail)
{
    const su_yes_hooks_t k = { y_ready, y_save, y_saved, y_handoff, ylog };
    memset(ylog, 0, sizeof ylog); ylen = 0; y_writer = writer; y_fail = fail;
    su_yes(stock, &k);
    return ylog;
}
static void t_yes(void)
{
    CHECK(!strcmp(y_run(0, 1, 0), "SkH"), "yes, OpenPMR image: one save, told it saved, then the handoff");
    CHECK(!strcmp(y_run(0, 1, 1), "SfH"), "yes, a failed save: told it failed, the handoff still goes");
    CHECK(!strcmp(y_run(1, 1, 0), "H"), "yes, stock mode: no save, the handoff");
    CHECK(!strcmp(y_run(0, 0, 0), ""), "yes, no writer: no save, no handoff");
    CHECK(!strcmp(y_run(1, 0, 0), ""), "yes, no writer in stock mode: nothing");
    CHECK(FW_R_NOT_SAVED == 9 && FW_R_SHA == 8, "yes: a failed save's reason is 9, after the writer's 8");
}

/* the glue's Yes in stock mode (Pmr171Update_SerialGo): su_go erases the store, then su_yes(1) never saves, so
 * nothing writes OpenPMR's store back under the stock firmware (review-331-2, trap 2) */
static void t_go_yes(void)
{
    static fw_handoff_t h;
    er_n = 0; er_fail_at = -1;
    CHECK(stock_b.stock == 1u && su_go(&h, &stock_b, FW_LINK_USB, 6, 0, 15000, 1, er, NULL) == 0 && er_n == 2,
          "go then yes: the store erased");
    CHECK(!strcmp(y_run(stock_b.stock, 1, 0), "H"), "go then yes(1): no save after the erase, only the handoff");
    CHECK(!strcmp(y_run(stock_b.stock, 1, 1), "H"), "go then yes(1): no save, even with a save that would fail");

    /* su_serial_go, the glue's Yes itself: su_yes gets the BEGIN's stock flag (review-331-3: a wrong flag there was
     * caught only by reading) */
    const su_yes_hooks_t k = { y_ready, y_save, y_saved, y_handoff, ylog };
    fw_begin_t x = stock_b;
    memset(ylog, 0, sizeof ylog); ylen = 0; y_writer = 1; y_fail = 0; er_n = 0;
    CHECK(su_serial_go(&h, &stock_b, FW_LINK_USB, 6, 0, 15000, 1, er, NULL, &k) == 0 && er_n == 2 && !strcmp(ylog, "H"),
          "serial go, stock: the store erased, no save, the handoff");
    memset(ylog, 0, sizeof ylog); ylen = 0; er_n = 0; x.erase = 0;
    CHECK(su_serial_go(&h, &x, FW_LINK_USB, 6, 0, 15000, 1, er, NULL, &k) == 0 && er_n == 0 && !strcmp(ylog, "SkH") && h.stock == 1u && h.erase == 0u,
          "serial go, stock with the store kept: one save, nothing erased, the handoff says so");
    memset(ylog, 0, sizeof ylog); ylen = 0; x.sha256[0] ^= 1u;
    CHECK(su_serial_go(&h, &x, FW_LINK_USB, 6, 0, 15000, 1, er, NULL, &k) == FW_R_IMAGE && !ylog[0], "serial go, store kept, a file not on the list: refused at the yes too");
    memset(ylog, 0, sizeof ylog); ylen = 0; er_n = 0; x = stock_b; x.stock = 0;
    CHECK(su_serial_go(&h, &x, FW_LINK_USB, 6, 0, 15000, 1, er, NULL, &k) == 0 && er_n == 0 && !strcmp(ylog, "SkH"),
          "serial go, OpenPMR image: nothing erased, one save, the handoff");
    memset(ylog, 0, sizeof ylog); ylen = 0; er_n = 0;
    CHECK(su_serial_go(&h, &stock_b, FW_LINK_USB, 6, 0, SU_FLOOR_MV - 1u, 1, er, NULL, &k) == FW_R_FLOOR && er_n == 0
          && !strcmp(ylog, ""), "serial go, under the floor: refused, nothing erased, saved or handed off");
    CHECK(su_serial_go(&h, &stock_b, FW_LINK_USB, 6, 0, 15000, 0, er, NULL, &k) == SU_R_NO_WRITER && er_n == 0
          && !strcmp(ylog, ""), "serial go, no writer: nothing");
}

int main(void)
{
    t_handoff();
    t_stock();
    t_yes();
    t_go_yes();
    for (unsigned i = 0; i < sizeof img; i++) img[i] = (uint8_t)(i * 7u + 3u);
    /* a good image: SP inside the bootloader's window, the reset vector inside sector 1-11's span */
    static uint8_t first[32];
    const uint32_t sp = FW_SP_LOW + 0x1000u, pc = FW_APP_BASE + 0x201u;
    memcpy(first, &sp, 4); memcpy(first + 4, &pc, 4);
    fw_begin_t b; memset(&b, 0, sizeof b);
    b.size = 4096; b.model = FW_NOT_STATED; b.variant = FW_NOT_STATED; b.chunk = 992; memcpy(b.first, first, 32);
    const fu_env_t ok = { 0 };
    CHECK(fw_check_image(&b, 6, 0) == 0, "the test image passes fw_check_image");
    CHECK(su_begin_why(&ok, &b, 6, 0, 15000) == 0, "a good BEGIN");
    CHECK(su_begin_why(&ok, &b, 6, 0, SU_FLOOR_MV) == 0 && SU_FLOOR_MV == 11000u, "at the floor: 11.0 V passes");
    CHECK(su_begin_why(&ok, &b, 6, 0, SU_FLOOR_MV - 1) == FW_R_FLOOR, "under the floor: 4");
    CHECK(su_begin_why(&ok, &b, 6, 0, 0) == FW_R_FLOOR, "no battery reading: 4");
    fw_begin_t x = b; x.model = 7;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_MODEL, "model mismatch: 5");
    x = b; x.variant = 1;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_MODEL, "variant mismatch: 5");
    x = b; x.model = 6; x.variant = 0;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == 0, "model and variant stated and matching");
    x = b; x.chunk = 33;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "a bad chunk size: 6");
    x = b; memset(x.first, 0xFF, 32);
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "a blank first word: 6");
    fu_env_t e = ok; e.tx = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_TX, "transmitting: 1");
    e = ok; e.tx_pending = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_TX_PENDING, "a send waiting: 2");
    e = ok; e.battery_low = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_BATTERY, "the low-battery warning: 3");
    x = b; x.model = 7; e = ok; e.tx = 1;
    CHECK(su_begin_why(&e, &x, 6, 0, 0) == FW_R_MODEL, "the image checks come first");
    CHECK(su_begin_why(&e, &b, 6, 0, 0) == FW_R_TX, "fu_why before the floor");

    /* the hash: the same as one pass, in steps of the budget */
    su_hash_t h; memset(&h, 0, sizeof h);
    uint8_t want[32], got[32];
    fw_sha256_t s; fw_sha256_init(&s); fw_sha256_update(&s, img, 2999); fw_sha256_final(&s, want);
    CHECK(su_hash_step(&h, at, NULL, 64, got) == -1, "no hash running");
    CHECK(su_hash_start(&h, FW_IMAGE_MAX + 1u) == -1 && !h.busy, "a size past sector 11");
    CHECK(su_hash_start(&h, 2999) == 0 && h.busy, "start");
    int r, passes = 0; calls = 0;
    while ((r = su_hash_step(&h, at, NULL, 1000, got)) == 0) passes++;
    CHECK(r == 1 && passes == 2 && calls == 3 && !h.busy && !memcmp(got, want, 32), "2999 bytes in three passes of 1000");
    static const uint8_t empty[4] = { 0xe3, 0xb0, 0xc4, 0x42 };   /* SHA-256 of nothing */
    CHECK(su_hash_start(&h, 0) == 0 && su_hash_step(&h, at, NULL, 1000, got) == 1 && !memcmp(got, empty, 4), "size 0: the empty hash at once");
    CHECK(SU_HASH_STEP <= 16384u, "a pass hashes at most 16 KB");

    /* held: sectors 1-11 that aren't blank, as the writer counts them */
    static uint8_t sec[11 * 256];
    memset(sec, 0xFF, sizeof sec);
    CHECK(su_held(sec, 256, 11) == 0, "held: all blank");
    sec[0] = 0; sec[6 * 256 + 17] = 0x7F; sec[9 * 256 - 1] = 0xFE;
    CHECK(su_held(sec, 256, 11) == ((1u << 1) | (1u << 7) | (1u << 9)), "held: sectors 1, 7 and 9 (its last byte)");
    sec[11 * 256 - 1] = 0x00;
    CHECK(su_held(sec, 256, 11) == ((1u << 1) | (1u << 7) | (1u << 9) | (1u << 11)), "held: sector 11 (layout-11)");
    CHECK(su_held(sec, 256, 9) == ((1u << 1) | (1u << 7) | (1u << 9)), "held: past the image's end not looked at");
    CHECK(su_last(0x08100000u) == 9 && su_last(0x08140000u) == 9 && su_last(0x08140001u) == 10 && su_last(0x08160000u) == 10
          && su_last(0x08160001u) == 11 && su_last(0x08180000u) == 11, "the last sector the image ends in");

    printf("test_serupd: %s (%d failing)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
