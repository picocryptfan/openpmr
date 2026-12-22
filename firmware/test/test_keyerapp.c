/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_keyerapp: the KEYER app's keys, its refusals (a received clip is listen
 * only), the loop settings' limits, any key stopping a run, and its rows. */
#include <stdio.h>
#include <string.h>
#include "keyerapp.h"
#include "uikeys.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static ka_cmd_t K(unsigned key, int arg) { return ka_key(key, 0, arg); }

int main(void)
{
    ka_state_t s;
    ka_init(&s);
    CHECK(s.row == 0 && s.sends == 10u && s.gap_ms == 10000u);
    CHECK(KEYER_LOOP_GAP_MS_MIN == 5000u && KEYER_LOOP_GAP_MS_MAX == 120000u);

    /* keys */
    CHECK(K(UK_NUM, 1).op == KA_OP_REC && K(UK_NUM, 2).op == KA_OP_PLAY);
    CHECK(K(UK_NUM, 3).op == KA_OP_SEND && K(UK_NUM, 4).op == KA_OP_LOOP);
    CHECK(K(UK_NUM, 5).op == KA_OP_NONE && K(UK_ENC, 0).op == KA_OP_PLAY);
    CHECK(ka_key(UK_ENC, 1, 0).op == KA_OP_NONE);
    CHECK(K(UK_TURN, 3).op == KA_OP_SEL && K(UK_TURN, 3).val == 1 && K(UK_UD, -1).val == -1);
    CHECK(K(UK_LR, -2).op == KA_OP_SET && K(UK_LR, -2).val == -1);
    for (int a = -1; a <= 1; a++) {
        const ka_cmd_t c = { KA_OP_SET, (int8_t)a }, u = ka_unpack(ka_pack(c));
        CHECK(u.op == c.op && u.val == c.val);
    }

    ka_slot_t sl[KA_SLOTS] = { { 3200u, KA_SRC_RX }, { 0u, KA_SRC_NONE }, { 2500u, KA_SRC_OTHER }, { 0u, KA_SRC_NONE } };
    uint8_t r = 99;

    /* any key stops a run, PTT-less keys included; nothing else happens */
    CHECK(ka_step(&s, K(UK_MODE, 0), 1, sl, &r) == KA_DO_STOP && r == KA_RF_NONE);
    CHECK(ka_step(&s, K(UK_TURN, 1), 1, sl, &r) == KA_DO_STOP && s.row == 0);
    CHECK(ka_step(&s, K(UK_NUM, 3), 1, sl, &r) == KA_DO_STOP);
    CHECK(ka_step(&s, K(UK_MODE, 0), 0, sl, &r) == KA_DO_NONE);

    /* a received clip: PLAY yes, SEND and LOOP refused as listen only */
    CHECK(ka_step(&s, K(UK_NUM, 2), 0, sl, &r) == KA_DO_PLAY);
    CHECK(ka_step(&s, K(UK_NUM, 3), 0, sl, &r) == KA_DO_REFUSE && r == KA_RF_LISTEN);
    CHECK(ka_step(&s, K(UK_NUM, 4), 0, sl, &r) == KA_DO_REFUSE && r == KA_RF_LISTEN);
    CHECK(strcmp(ka_refuse_text(KA_RF_LISTEN), "Received audio: listen only") == 0);
    CHECK(ka_step(&s, K(UK_NUM, 1), 0, sl, &r) == KA_DO_REC);
    /* an empty slot */
    CHECK(ka_step(&s, K(UK_TURN, 1), 0, sl, &r) == KA_DO_DRAW && s.row == 1);
    CHECK(ka_step(&s, K(UK_NUM, 2), 0, sl, &r) == KA_DO_REFUSE && r == KA_RF_EMPTY);
    CHECK(ka_step(&s, K(UK_NUM, 3), 0, sl, &r) == KA_DO_REFUSE && r == KA_RF_EMPTY);
    CHECK(ka_step(&s, K(UK_NUM, 1), 0, sl, &r) == KA_DO_REC);
    /* a clip from elsewhere sends */
    ka_step(&s, K(UK_TURN, 1), 0, sl, &r);
    CHECK(s.row == 2 && ka_step(&s, K(UK_NUM, 3), 0, sl, &r) == KA_DO_SEND && r == KA_RF_NONE);
    CHECK(ka_step(&s, K(UK_NUM, 4), 0, sl, &r) == KA_DO_LOOP);
    /* LEFT/RIGHT on a slot row does nothing */
    CHECK(ka_step(&s, K(UK_LR, 1), 0, sl, &r) == KA_DO_NONE && s.sends == 10u);

    /* the loop's rows: sends 1-99, the gap 5-120 s in 5 s steps */
    ka_step(&s, K(UK_TURN, 1), 0, sl, &r);
    ka_step(&s, K(UK_TURN, 1), 0, sl, &r);
    CHECK(s.row == KA_R_SENDS);
    CHECK(ka_step(&s, K(UK_NUM, 3), 0, sl, &r) == KA_DO_REFUSE && r == KA_RF_PICK);
    CHECK(ka_step(&s, K(UK_LR, 1), 0, sl, &r) == KA_DO_LOOPSET && s.sends == 11u);
    for (int i = 0; i < 200; i++) ka_step(&s, K(UK_LR, 1), 0, sl, &r);
    CHECK(s.sends == KEYER_LOOP_SENDS_MAX);
    for (int i = 0; i < 200; i++) ka_step(&s, K(UK_LR, -1), 0, sl, &r);
    CHECK(s.sends == KEYER_LOOP_SENDS_MIN);
    ka_step(&s, K(UK_TURN, 1), 0, sl, &r);
    CHECK(s.row == KA_R_GAP);
    CHECK(ka_step(&s, K(UK_LR, -1), 0, sl, &r) == KA_DO_LOOPSET && s.gap_ms == 5000u);
    CHECK(ka_step(&s, K(UK_LR, -1), 0, sl, &r) == KA_DO_LOOPSET && s.gap_ms == 5000u);   /* never under 5 s */
    for (int i = 0; i < 40; i++) ka_step(&s, K(UK_LR, 1), 0, sl, &r);
    CHECK(s.gap_ms == 120000u);
    ka_step(&s, K(UK_TURN, 1), 0, sl, &r);
    CHECK(s.row == 0);   /* wraps */
    ka_step(&s, K(UK_UD, -1), 0, sl, &r);
    CHECK(s.row == KA_R_GAP);

    /* rows */
    ka_screen_t in;
    memset(&in, 0, sizeof in);
    memcpy(in.slot, sl, sizeof sl);
    in.row = 2; in.sends = 10; in.gap_ms = 10000u; in.why = KEYER_WHY_CAP;
    ka_row_t row[KA_ROWS];
    CHECK(ka_rows(&in, row) == KA_ROWS);
    CHECK(strcmp(row[0].value, "3.2 s RX, listen only") == 0);
    CHECK(strcmp(row[1].value, "empty") == 0 && strcmp(row[2].value, "2.5 s can send") == 0);
    CHECK(row[2].sel && !row[0].sel && strcmp(row[KA_R_SENDS].value, "10") == 0);
    CHECK(strcmp(row[KA_R_GAP].value, "10 s") == 0);
    CHECK(strcmp(row[KA_SEL_ROWS].label, "LAST STOP") == 0 && strcmp(row[KA_SEL_ROWS].value, "loop done") == 0);
    in.state = KEYER_GAP; in.sent = 3;
    ka_rows(&in, row);
    CHECK(strcmp(row[KA_SEL_ROWS].value, "gap after 3") == 0);
    in.state = KEYER_STOPPED; in.note = "TX lock";
    ka_rows(&in, row);
    CHECK(strcmp(row[KA_SEL_ROWS].value, "TX lock") == 0);
    in.note = NULL; in.recording = 1; in.rec_ms = 1250u; in.row = 1;
    ka_rows(&in, row);
    CHECK(strcmp(row[1].value, "REC 1.2 s") == 0 && strcmp(row[KA_SEL_ROWS].value, "recording") == 0);
    for (unsigned w = 0; w <= KEYER_WHY_LIMIT + 1u; w++) CHECK(ka_why_text(w)[0] != '\0');

    printf("test_keyerapp: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
