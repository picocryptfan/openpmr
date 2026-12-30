/* Frequency hopping (docs/hop-crypt-design.md §3, §4): the keyed pattern, the slot
 * clock, the channel set, its hop cell and the TX check at each dwell. Host-testable
 * C11, no allocation; the hop sub-key lives in hop_t and hop_end() wipes it.
 *
 * Pattern: hop key = HKDF(master, "hop") (crypt_subkey). Cycle c's order is a
 * Fisher-Yates shuffle of the N channels driven by the ChaCha20 keystream under the
 * hop key, nonce = 4 zero bytes then c as u64 little-endian, block counter from 0;
 * each draw is the next 4 keystream bytes as a little-endian u32, rejected when at or
 * above the largest multiple of the range (no modulo bias). Slot s plays entry
 * s mod N of cycle s div N. Slot = whole dwells since 2026-01-01 00:00 UTC.
 */
#ifndef PMR171_HOP_H
#define PMR171_HOP_H

#include <stddef.h>
#include <stdint.h>
#include "rfpath.h"
#include "txpolicy.h"
#include "txprotect.h"

#define HOP_MAX_CH        1000u
#define HOP_EPOCH_MS      1767225600000ull   /* 2026-01-01 00:00 UTC, Unix ms */
#define HOP_STEP_MIN_KHZ  1u
#define HOP_STEP_MAX_KHZ  1000u
#define HOP_MEM_MIN       1u
#define HOP_MEM_MAX       1000u
#define HOP_HOLD_MIN_S    5u
#define HOP_HOLD_MAX_S    300u
#define HOP_DEF_STEP_KHZ  25u
#define HOP_DEF_STEPS     19u                /* the default end: the dial + 19 steps */
#define HOP_DEF_RATE      10u
#define HOP_DEF_HOLD_S    30u

enum hop_set_kind { HOP_SET_RANGE = 0, HOP_SET_MEMORIES = 1 };
enum hop_pattern  { HOP_PAT_KEYED = 0, HOP_PAT_STOCK = 1 };
enum hop_time     { HOP_TIME_AUTO = 0, HOP_TIME_GPS = 1, HOP_TIME_BURSTS = 2 };

/* The §4 rows; the menu rows come in a later job. */
typedef struct {
    uint8_t  on;          /* 0 off (default), 1 on */
    uint8_t  set;         /* hop_set_kind, default range */
    uint32_t start_hz, end_hz;
    uint16_t step_khz;    /* 1-1000, default 25 */
    uint16_t mem_first, mem_last;   /* 1-1000, default 1, 10 */
    uint8_t  rate;        /* hops a second: 1 2 4 5 8 10 20 25 40 50, default 10 */
    uint8_t  pattern;     /* hop_pattern, default keyed */
    uint8_t  time;        /* hop_time, default auto */
    uint16_t hold_s;      /* 5-300, default 30 */
} hop_settings_t;

typedef enum {
    HOP_OK = 0,
    HOP_ERR_ARG,          /* a NULL or a value out of its row's range */
    HOP_ERR_RATE,         /* not a rate that divides a second */
    HOP_ERR_EMPTY,        /* fewer than 2 channels, end below start, or an empty memory */
    HOP_ERR_TOO_MANY,     /* more than HOP_MAX_CH channels */
    HOP_ERR_FILTER_EDGE,  /* "Crosses a filter edge": not one hop cell */
    HOP_ERR_VARIANT,      /* the filter tables don't know this model and board variant */
    HOP_ERR_TX_RANGE,     /* a channel outside the TX range setting */
    HOP_ERR_KEY,          /* the hop key couldn't be derived */
    HOP_ERR_COUNT
} hop_err_t;

const char *hop_err_text(hop_err_t e);
int         hop_rate_ok(unsigned rate);
void        hop_settings_default(hop_settings_t *s, uint32_t dial_hz);
hop_err_t   hop_settings_validate(const hop_settings_t *s);

/* Slot from Unix ms; 0 before the epoch. */
uint64_t    hop_slot(uint64_t unix_ms, unsigned rate);
uint32_t    hop_dwell_ms(unsigned rate);

/* The hop cell of one frequency, from the band tables keyed by the variant. */
typedef struct {
    uint8_t  lpf, bpf_entry;
    uint16_t exp7, exp4_mask, exp4_value;
    uint8_t  above_if, above_fm;   /* side of the receive IF edge and of the FM TX edge */
} hop_cell_t;
hop_err_t   hop_cell_of(uint32_t hz, const rfp_variant_t *v, hop_cell_t *c);

typedef struct {
    uint16_t n;
    uint32_t hz[HOP_MAX_CH];
    hop_cell_t cell;
} hop_set_t;

/* Builds the set from the settings: a range, or memories mem_first..mem_last whose
 * frequencies the caller gives in mem_hz[0..last-first] (0 = empty). Refused, never
 * split, when the channels aren't one hop cell. txs non-NULL: every channel is also
 * checked against the TX range and region (txp_check, TX lock left out: a locked radio
 * still receives on a hop set); HOP_ERR_TX_RANGE names the first refusal in *bad_hz. */
hop_err_t   hop_set_build(hop_set_t *set, const hop_settings_t *s, const uint32_t *mem_hz,
                          const rfp_variant_t *v, const txp_settings_t *txs, txp_mode_t mode,
                          uint32_t *bad_hz);

/* stock-chan-gps (M11): the set from the stored channels mem_first to mem_last, in their order, hz_of giving each one's
 * receive frequency (n from 1; 0 empty). For receive hopping, so the TX range is not looked at: hop_tx_dwell checks each
 * hop once hops transmit. A refusal over one channel gives its number in *bad (0: no one channel's). */
typedef uint32_t (*hop_mem_fn)(void *ctx, uint16_t n);
hop_err_t   hop_mem_build(hop_set_t *set, const hop_settings_t *s, hop_mem_fn hz_of, void *ctx,
                          const rfp_variant_t *v, txp_mode_t mode, uint16_t *bad);
/* Why, in words for the screen, after "Off: ". */
#define HOP_NOTE 34u
void        hop_note(char out[HOP_NOTE], hop_err_t e, uint16_t bad);

typedef struct {
    const hop_set_t *set;
    uint8_t  pattern;
    uint8_t  key[32];      /* the hop sub-key; wiped by hop_end */
    uint64_t cycle;        /* cycle perm holds; UINT64_MAX none */
    uint16_t perm[HOP_MAX_CH];
    /* the over in transmit */
    uint8_t  over;         /* 1 while an over runs */
    uint32_t refused;      /* refused hops since hop_begin */
    uint32_t sent;
} hop_t;

/* Takes the 32-byte master (the caller wipes its own copy). */
hop_err_t   hop_begin(hop_t *h, const hop_set_t *set, uint8_t pattern, const uint8_t master[32]);
void        hop_end(hop_t *h);
/* Channel index and frequency for a slot. */
uint16_t    hop_index(hop_t *h, uint64_t slot);
uint32_t    hop_hz(hop_t *h, uint64_t slot);

/* TX per hop. check answers for a frequency (hop_txp_check, or a stub in tests). */
typedef txp_result_t (*hop_check_fn)(void *ctx, uint32_t hz);
typedef struct { const txp_settings_t *txs; const rfp_variant_t *v; txp_mode_t mode; } hop_txp_ctx_t;
txp_result_t hop_txp_check(void *ctx, uint32_t hz);   /* ctx: hop_txp_ctx_t */

typedef enum { HOP_TX_SEND = 0, HOP_TX_SKIP, HOP_TX_END } hop_tx_t;
void        hop_over_start(hop_t *h);
/* Before each TX dwell: prot is the last txpr_tick's answer (NULL: none yet). A trip
 * or an unkey ends the over (HOP_TX_END, and every later dwell too until the next
 * hop_over_start); a refused channel sends nothing this dwell (HOP_TX_SKIP, counted). */
hop_tx_t    hop_tx_dwell(hop_t *h, uint64_t slot, hop_check_fn check, void *ctx,
                         const txpr_out_t *prot, uint32_t *hz);

#endif
