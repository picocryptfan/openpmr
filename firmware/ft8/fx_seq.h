/* SPDX-License-Identifier: GPL-3.0-or-later
 * The FT8/FT4 QSO sequencer: CQ, answer, report, R-report, RR73, 73, with a
 * resend when the reply is missed, a give-up count and a stop. It only makes
 * texts for the send slots; fx_tx turns them into samples. */
#ifndef FX_SEQ_H
#define FX_SEQ_H
#include "fx.h"

enum fx_seq_state {
    FXS_IDLE, FXS_CQ, FXS_GRID, FXS_REPORT, FXS_RREPORT, FXS_RR73, FXS_73,
    FXS_DONE, FXS_GAVE_UP, FXS_STOPPED
};

struct fx_seq_cfg {
    char    mycall[FX_CALL_LEN];
    char    mygrid[5];
    uint8_t retries;     /* resends of one step before giving up (3) */
    uint8_t cq_max;      /* CQs before stopping, 0 for no limit */
};

struct fx_seq {
    struct fx_seq_cfg cfg;
    uint8_t state, parity, misses, cq_sent;
    char    their[FX_CALL_LEN], their_grid[5];
    int8_t  rpt_sent, rpt_rcvd;
    bool    confirmed;   /* the other side's 73 was heard */
    bool    sent;        /* tx has gone out at least once: until then silence counts no miss and RR73 isn't done */
    uint16_t sends;
    char    tx[FX_TEXT_LEN];
};

void fx_seq_init(struct fx_seq *s, const struct fx_seq_cfg *c);
/* call CQ in slots of this parity */
void fx_seq_cq(struct fx_seq *s, int parity);
/* answer a CQ (or a call to us) from the decode list: false when it isn't one */
bool fx_seq_answer(struct fx_seq *s, const struct fx_decode *d);
/* after each of the other side's slots, with its decode list (n may be 0). A slot of ours skipped (FT2's late
 * decode) leaves tx unsent: a reply still moves it on, but no miss is counted and RR73 never ends it until sent */
void fx_seq_rx(struct fx_seq *s, const struct fx_decode *list, int n);
/* at the start of each slot: true with the text when we send in it */
bool fx_seq_tx(struct fx_seq *s, int64_t slot, char text[FX_TEXT_LEN]);
void fx_seq_stop(struct fx_seq *s);
#endif
