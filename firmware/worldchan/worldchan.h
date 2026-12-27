/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The world's channel lists, read only: the shape of wc_table.c, which tools/worldchan/gen.py makes, and its reader
 * (worldchan.c). Table and reader are in flash bank 2: main loop only, never from the TX check. A set is one list, held as runs: channel i of a run is rx_hz + i * step_hz, number first_no + i. A run's
 * text is three strings: the number's, the name's and the place's ('Canada only', empty for all of the list's places). A
 * byte 1 to 4 in the first two stands for the channel's number, padded with zeros to that many digits. */
#ifndef WORLDCHAN_H
#define WORLDCHAN_H

#include <stdint.h>
#include <stdbool.h>
#include "channel_manager.h"

typedef enum { WC_NFM = 0, WC_FM, WC_AM, WC_USB, WC_LSB, WC_CW } wc_mode_t;   /* FM: 25 kHz channels, NFM: 12.5 */

#define WC_MODE(bits)   ((wc_mode_t)((bits) & 7u))
#define WC_DATA         0x08u               /* data only: nothing to hear by ear */
#define WC_UNSURE       0x10u               /* not confirmed by a second source */
#define WC_TONE(bits)   ((bits) >> 5)       /* into wc_tones[], 0 for none */

/* the parts of the world, in the order the lists are shown; Everywhere's lists go beside any other's */
typedef enum { WC_NORTH_AMERICA = 0, WC_EVERYWHERE, WC_EUROPE, WC_ASIA, WC_AUSTRALIA_NZ, WC_SOUTH_AMERICA, WC_AFRICA, WC_AREAS } wc_area_t;

typedef enum { WC_FLAG_NONE = 0, WC_FLAG_DIGITAL, WC_FLAG_ENDED } wc_flag_t;   /* digital radios only; no longer in use */

typedef struct {
    uint32_t rx_hz;
    int32_t  split_hz;                      /* the second frequency less the first, 0 for a one-frequency channel */
    uint16_t step_hz;
    uint16_t text;                          /* into wc_text[] */
    uint16_t first_no;
    uint8_t  count;
    uint8_t  bits;
} wc_run_t;

typedef struct {
    uint16_t name;                          /* into wc_text[] */
    uint16_t first_run, runs, channels;
    uint8_t  category;                      /* the order of gen.py's CATEGORIES */
    uint8_t  regions;                       /* a bit for each TXP_REGION_* it is a plan of, 0 for a worldwide list */
    uint8_t  areas;                         /* a bit for each wc_area_t that uses it */
    uint8_t  flag;                          /* wc_flag_t */
} wc_set_t;

extern const uint16_t wc_nsets;
extern const uint16_t wc_tones[];           /* 0.1 Hz */
extern const uint8_t  wc_area_first[];      /* area a's lists, by type: wc_order[wc_area_first[a]] up to wc_area_first[a + 1] */
extern const uint8_t  wc_order[];           /* into wc_sets[] */
extern const uint8_t  wc_region_area[];     /* TXP_REGION_* to the wc_area_t to open on */
extern const wc_set_t wc_sets[];
extern const wc_run_t wc_runs[];
extern const char     wc_text[];

/* A built-in channel's address, in the same uint16_t as a user's channel (0-999): 0x8000 | list << 8 | place in it. Only
 * readers take one: nothing stores it (a new version may move the lists), and what writes a channel refuses it. */
#define WC_NONE         0xFFFFu             /* CHANUI_ON_NONE, SCAN_NO_MEM */
#define WC_ADDR(set, n) ((uint16_t)(0x8000u | (unsigned)(set) << 8 | (unsigned)(n)))
#define WC_KEPT         WC_ADDR(126, 0)     /* past the 126 lists: the frequency and mode in wc_last, of a channel this version lacks */
#define WC_NO_LEN       5u                  /* a channel's own number: "16", "1078", "WX1" */

static inline bool wc_is(uint16_t idx) { return idx >= 0x8000u && idx != WC_NONE; }
bool wc_has(uint16_t idx);                                /* a built-in channel this version has (or WC_KEPT's) */
/* The one reader of a channel for the screen and the recall: a user's through chan_get, a built-in one from the table,
 * anything else a record not in use (chan_get would give channel 1000's). Good until the next call. TX on the RX
 * frequency where the list has one; a data channel has the skip flag. */
const chan_record_t *wc_get(uint16_t idx);
void wc_number(uint16_t idx, char out[WC_NO_LEN + 1]);    /* its own number, empty for none */
const char *wc_title(uint16_t idx);                       /* its list's name */
uint16_t wc_count(uint16_t idx);                          /* its list's channels, the first at idx & 0xFF00; 0 for WC_KEPT or no such channel */
uint16_t wc_step(uint16_t idx, int delta);                /* delta places on in its list, round its ends */
const char *wc_place(uint16_t idx);                       /* the part of its list's places that has it ("Canada only"), empty for all */
uint8_t wc_bits(uint16_t idx);                            /* its WC_DATA, WC_UNSURE and the rest, 0 for no such channel */

/* The list of lists (world-list), a byte a line: the user's own channels, a heading and the lists the region has, then the
 * rest under a heading for each category. A list is its place in wc_sets[]. */
#define WC_P_MINE       0xFFu
#define WC_P_HEAD       0xF0u               /* + the category */
#define WC_P_REGION     0xEFu               /* the region's heading */
#define WC_PAGE_MAX     136u                /* 126 lists, their headings and the user's own */
static inline bool wc_p_list(uint8_t line) { return line < WC_P_REGION || line == WC_P_MINE; }   /* else a heading */
unsigned wc_page(uint8_t region, uint8_t line[WC_PAGE_MAX]);   /* the lines; region a TXP_REGION_* */
const char *wc_category(unsigned c);
/* what tells a list from another of its name: the category in the region's own group, else its part of the world; empty
 * where the name leaves no room. The screen has 40 columns: name and note take WC_LINE at most */
#define WC_NOTE         72u                 /* WC_LINE and what the compiler counts */
#define WC_LINE         34u
void wc_note(uint8_t region, uint8_t set, char out[WC_NOTE]);

/* The channel in use, for the next start (settings ids 1016-1018). A built-in one: the frequency, low half first, then the
 * mode and a check of the row's text. No address: _find looks the row up again: its address, WC_KEPT when this version
 * hasn't got it, WC_NONE for none. One of the user's own: its index, half a check of its frequencies, modes and tones, and
 * the other half beside 6 in the mode's place: its index, or WC_NONE when that channel is gone or another. */
#define WC_LAST_WORDS   3
extern uint16_t wc_last[WC_LAST_WORDS];
void wc_last_set(uint16_t idx);                           /* no such channel: none */
uint16_t wc_last_find(void);

#endif
