/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 messages written on the radio itself: who it goes to (CQ, HB, @ALLCALL, a station heard, a group), the text on
 * the keypad through t9, the ready answers, and how many frames it takes. Portable C11, no hardware: the glue
 * (pmr171_js8_ui.c) feeds it the keys and draws it, and sends through the same path as the link's sends. Nothing is
 * built or looked up in a word list while the radio transmits or is about to (in->busy). Main loop only. */
#ifndef JS8_COMPOSE_H
#define JS8_COMPOSE_H
#include "js8_msg.h"
#include "js8_station.h"
#include "t9.h"

#define JS8C_ANSWERS 6u                      /* SNR, HEARING, INFO, GRID, 73, AGN */
#define JS8C_READY_N (JS8C_ANSWERS + 8u)     /* and A-CALL's eight texts */
#define JS8C_COUNT_MS 250u                   /* the count follows the last key by this */
#define JS8C_OUT 128u                        /* a whole message, UTF-8 */

enum js8c_state { JS8C_LIST = 0,             /* the decodes: nothing written */
                  JS8C_TO, JS8C_EDIT, JS8C_READY,
                  JS8C_HZ };                 /* the audio offset, over one of the three */
enum js8c_act   { JS8C_PASS = 0,             /* not this screen's key */
                  JS8C_DONE,                 /* taken: draw again; c->msg says why nothing changed, or is NULL */
                  JS8C_SEND };               /* send js8c_text's message now */

struct js8c_in {
    const struct js8_station *st;            /* the stations heard; NULL while JS8 isn't open */
    const struct js8_rx *rx;                 /* the last slot's frames, nrx of them: heard too, their messages whole or not */
    int nrx;
    const char *call, *grid;                 /* ours; "" with none set */
    const char *model;                       /* INFO's text */
    uint8_t sub;                             /* the submode, 0-3 */
    uint8_t busy;                            /* TX on, a key-up asked, or a message under way */
    uint8_t wd_min;                          /* the TX watchdog, minutes */
    uint32_t ms;
};
struct js8c {
    uint8_t state, ready;                    /* the ready answer picked */
    uint8_t t9mode;                          /* kept with the draft */
    bool sent;                               /* the glue's: the message under way is the draft */
    uint8_t hc, hc_at, hc_len;               /* the heard callsign last put in: which, where; hc_len 0 none */
    uint8_t noword;                          /* the guess was called wrong: 1 the knob went past the last, 2 no word goes on with a
                                              * number typed. It isn't sent or put in the text; MODE takes it off, right takes it as it is */
    uint8_t back;                            /* the page under the offset's */
    bool hz_set;                             /* the operator's own offset: kept, whoever is heard there */
    uint16_t hz;                             /* the audio offset it goes out at */
    struct js8_heard row;                    /* the station of the decode it was opened on: call, snr, and sub (the glue's; js8c_open puts in->sub); "" none */
    int8_t frames;                           /* the message's: 0 not counted yet, -1 it doesn't build */
    uint8_t dirty;                           /* the count is owed */
    uint32_t dirty_ms;
    char to[JS8_CALL_LEN];                   /* "CQ", "HB", a callsign, @ALLCALL or a group; "" free text */
    char draft[T9_TEXT_MAX + 1];             /* the text typed, kept until it is sent or cleared */
    unsigned (*words)(const uint8_t *seq, unsigned n, char (*out)[T9_WORD_MAX + 1], unsigned max, bool stem);
    t9_t *ed;                                /* the keypad entry: A-CALL's too, so the draft is copied after each key */
    const char *msg;
};

/* predictive entry's words, t9.h's words: everyday ones JS8Call's list lacks (TO, IS, IT), then js8_words_keys */
unsigned js8c_words(const uint8_t *seq, unsigned n, char (*out)[T9_WORD_MAX + 1], unsigned max, bool stem);
/* words: js8c_words by way of a function in bank 1 (bank2.h: a bank-2 function's address isn't taken) */
void js8c_init(struct js8c *c, t9_t *ed, unsigned (*words)(const uint8_t *, unsigned, char (*)[T9_WORD_MAX + 1], unsigned, bool));
/* from the decodes: write to the station (NULL or not a callsign: the list opens on CQ) heard at snr, or its ready answers */
void js8c_open(struct js8c *c, const struct js8c_in *in, const char *call, int8_t snr, bool answers);
/* JS8 or its screen closed: back at the decodes, the draft kept */
void js8c_close(struct js8c *c);
/* one key, uikeys.h's codes; JS8C_PASS always in JS8C_LIST */
enum js8c_act js8c_key(struct js8c *c, const struct js8c_in *in, unsigned key, bool is_long, int arg);
/* each pass: closes multi-tap's letter, counts the frames in RX; true when what is shown changed */
bool js8c_tick(struct js8c *c, const struct js8c_in *in);
/* the message as it would go now: js8_run.h's how (JS8R_TEXT with its text in out, JS8R_HB, JS8R_CQ), or 0 and why */
uint8_t js8c_text(const struct js8c *c, const struct js8c_in *in, char *out, size_t n, const char **why);
/* what js8c_text puts in front of a free text so our callsign goes with it, "" when it does anyway */
void js8c_front(const struct js8c *c, const struct js8c_in *in, char out[JS8_CALL_LEN + 4]);
/* the speed (enum js8_sub) the station it goes to was heard on: on the decode it was opened on, else last; in->sub, the
 * one it goes out on, for CQ, HB, a group, free text or one not heard */
uint8_t js8c_speed(const struct js8c *c, const struct js8c_in *in);
/* who was heard where a message at hz would go, a callsign or "a station"; NULL nobody */
const char *js8c_near(const struct js8c_in *in, uint16_t hz);
/* the message went out whole: its draft goes */
void js8c_sent(struct js8c *c);
/* the seconds on the air: frames of the submode's slots */
unsigned js8c_seconds(const struct js8c_in *in, unsigned frames);

/* the list of who it goes to */
unsigned js8c_to_n(const struct js8c *c, const struct js8c_in *in);
unsigned js8c_to_at(const struct js8c *c, const struct js8c_in *in);    /* the row picked */
const char *js8c_to_row(const struct js8c *c, const struct js8c_in *in, unsigned i, const struct js8_heard **h);   /* h: a station's, or NULL */
/* ready answer i's row: its name, or A-CALL's text */
void js8c_ready_row(unsigned i, char *out, size_t n);

/* A-CALL's text of slot 0-7 with its fields filled for JS8, by the glue: false and why when it can't go */
bool js8c_acall(unsigned slot, bool fill, char *out, size_t n, const char **why);
#endif
