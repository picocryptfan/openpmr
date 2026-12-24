/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 messages: every frame kind packed into and out of a frame's 72 bits
 * and 3 flags, a message split over frames and joined again, the directed
 * commands, heartbeats, compound callsigns, the free-text codes (Huffman
 * and the JSC dictionary) and the alphabet check. The format is JS8Call's
 * varicode.cpp and jsc.cpp; the tables are generated from them. */
#ifndef JS8_MSG_H
#define JS8_MSG_H
#include "js8.h"

#define JS8_CALL_LEN 12
#define JS8_TEXT_LEN 160
enum { JS8_I3_FIRST = 1, JS8_I3_LAST = 2, JS8_I3_DATA = 4 };
enum js8_kind { JS8_K_HEARTBEAT = 0, JS8_K_COMPOUND = 1, JS8_K_COMPOUND_DIRECTED = 2, JS8_K_DIRECTED = 3,
                JS8_K_DATA = 4, JS8_K_DATA_JSC = 6, JS8_K_FAST_DATA = 8, JS8_K_BAD = 255 };

struct js8_air { char text[JS8_CHARS + 1]; uint8_t i3; };

/* one frame, unpacked */
struct js8_frame {
    uint8_t kind, i3;
    char call[JS8_CALL_LEN];      /* heartbeat and compound: the callsign */
    char from[JS8_CALL_LEN], to[JS8_CALL_LEN];   /* directed; "<....>" stands for a compound call */
    bool port_from, port_to;      /* the /P bits */
    int  cmd;                     /* a command's value, -1 none */
    int  num;                     /* SNR and the like; JS8_NO_NUM when none */
    char grid[5];
    bool cq;                      /* a heartbeat that's a CQ */
    uint8_t hb;                   /* its CQ or HB text number */
    char text[64];                /* data: the text this frame carries */
};
#define JS8_NO_NUM (-99)

int js8_frame_unpack(const struct js8_air *a, struct js8_frame *f);   /* 0, or -1 */
/* a frame as the decode list shows it */
void js8_frame_line(const struct js8_frame *f, char *out, size_t n);
int js8_pack_heartbeat(const char *call, const char *grid, bool cq, uint8_t num, uint8_t i3, struct js8_air *a);
int js8_pack_compound(const char *call, const char *grid, int cmd, int num, uint8_t i3, struct js8_air *a);
int js8_pack_directed(const char *from, const char *to, int cmd, int num, uint8_t i3, struct js8_air *a);
/* data from text: Normal picks Huffman or JSC, whichever carries more; the
 * fast submodes JSC with the data flag. The characters taken, or -1 */
int js8_pack_data(enum js8_sub s, const char *text, uint8_t i3, struct js8_air *a);

/* the field packers, for the tests */
uint32_t js8_call_pack(const char *call, bool *portable);   /* 0 when it isn't a standard call */
void     js8_call_unpack(uint32_t v, bool portable, char out[JS8_CALL_LEN]);
uint64_t js8_an50_pack(const char *s);
void     js8_an50_unpack(uint64_t v, char out[JS8_CALL_LEN]);
uint16_t js8_grid_pack(const char *g);
void     js8_grid_unpack(uint16_t v, char out[5]);
bool     js8_call_compound(const char *call);
bool     js8_call_valid(const char *call);     /* JS8Call would send a directed frame to it */
int      js8_cmd_find(const char *key);        /* the value of a command, or -99 */
const char *js8_cmd_name(int value);           /* its name, NULL if none */

/* the free-text codes: bits are one a byte; the count, or -1 */
int js8_huff_encode(const char *text, uint8_t *bits, int max, int *chars);
int js8_huff_decode(const uint8_t *bits, int n, char *out, int max);
int js8_jsc_encode(const char *text, uint8_t *bits, int max, int *chars);
int js8_jsc_decode(const uint8_t *bits, int n, char *out, int max);
/* 0 when every character of text has a code in the submode's data frames;
 * else the first position that hasn't, plus one. One look-up a character */
int js8_text_check(enum js8_sub s, const char *text);
/* a message as js8_build would send it, with no frame built and no word looked up. NAMED: our callsign goes with it, in a
 * heartbeat, compound or directed frame or in the text itself. NUM: a report's number outside SNR_MIN to SNR_MAX, which
 * goes out as the nearer of the two */
#define JS8_LOOK_NAMED 1u
#define JS8_LOOK_NUM   2u
#define JS8_SNR_MIN  (-30)
#define JS8_SNR_MAX    31
unsigned js8_text_look(enum js8_sub s, const char *mycall, const char *text);
size_t js8_text_mine(const char *mycall, const char *text);   /* the characters js8_build takes off the front: our call and its space or colon */
/* an upper-case word the radio's list holds whole: it goes as one code */
bool js8_word_known(const char *w);
/* predictive entry from the list the radio carries: the words of n (1-15) phone keys (key[i] 2-9), up to max (16 at
 * most) of them, JS8Call's lowest index, the most used, first; stem: the first n letters of a longer one. How many */
unsigned js8_words_keys(const uint8_t *key, unsigned n, char (*out)[16], unsigned max, bool stem);

/* Texts here are Latin-1, JS8's own characters; the links and the screen are UTF-8. In: the length, or -1 for a character
 * past Latin-1, bytes that aren't UTF-8 or a text too long for max. Out: the bytes, cut after a whole character to fit */
int    js8_from_utf8(const uint8_t *in, size_t n, char *out, size_t max);
size_t js8_to_utf8(const char *in, char *out, size_t max);

/* a whole message to frames: "TO CMD [NUM] [TEXT]" goes as a directed frame
 * (with compound frames when a call needs one) and the text as data;
 * anything else is data. The frame count, or -1 */
int js8_build(enum js8_sub s, const char *mycall, const char *mygrid, const char *text, struct js8_air *out, int max);

/* receiving: frames joined into messages by audio offset and slot */
#define JS8_JOINS 8
struct js8_msg {
    char from[JS8_CALL_LEN], to[JS8_CALL_LEN], grid[5];
    int  cmd, num;
    bool heartbeat, cq, lost;     /* lost: a slot came without its frame */
    uint8_t hb;                   /* a heartbeat's CQ or HB number: js8_cqs[hb] or js8_hbs[hb] */
    char text[JS8_TEXT_LEN];
    uint16_t hz;
    int8_t snr;
    int64_t slot;
};
struct js8_join {
    struct { bool used; uint16_t hz; int64_t last; struct js8_msg m; } b[JS8_JOINS];
};
void js8_join_init(struct js8_join *j);
/* who sends the message a frame of this slot belongs to, its own text without a callsign: NULL not known */
const char *js8_join_from(const struct js8_join *j, uint16_t hz, int64_t slot, int8_t *snr);
/* 1 with *m filled when a message is complete, else 0 */
int  js8_join_add(struct js8_join *j, const struct js8_frame *f, const struct js8_rx *rx, struct js8_msg *m);
#endif
