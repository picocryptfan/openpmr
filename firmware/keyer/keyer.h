/* SPDX-License-Identifier: GPL-3.0-or-later */
/* keyer: the voice keyer's portable core (roadmap 40, design job 1,
 * keyer-core). Clips are 8 kHz 4-bit IMA ADPCM, kept in up to KEYER_SLOTS
 * slots of a RAM buffer the caller gives, packed one after another. A clip is
 * sent once, or as a loop: send, unkey, a gap in receive, send again, up to a
 * cap of sends.
 *
 * The core never keys: it asks the glue (keyer_io.key), and every send of a
 * loop is a fresh key-up request the glue may refuse, with every TX check run
 * again. It asks for an unkey once after each key-up the glue granted.
 *
 * keyer_read runs in the audio path and touches only the play position and
 * the done flag; every other call runs in the main loop. Portable C11, no
 * allocation, no globals, no HAL. */
#ifndef KEYER_H
#define KEYER_H

/* no stdbool.h: the fork's glue includes this after UHSDR's own int bool */
#include <stdint.h>

/* The clip format, in one place: change these and the codec together. */
#define KEYER_RATE_HZ       8000u   /* clip samples a second */
#define KEYER_BITS          4u      /* IMA ADPCM, two samples a byte, the first in the low nibble */
#define KEYER_BYTES(n)      ((((uint32_t)(n)) * KEYER_BITS + 7u) / 8u)   /* bytes for n samples */
#define KEYER_BYTES_PER_S   (KEYER_RATE_HZ * KEYER_BITS / 8u)            /* 4000 */

/* The loop's numbers, in one place. A loop's cap counts sends, the first
 * included: a cap of 10 sends the clip 10 times. */
#define KEYER_SLOTS             4u
#define KEYER_LOOP_SENDS_DEF    10u
#define KEYER_LOOP_SENDS_MIN    1u
#define KEYER_LOOP_SENDS_MAX    99u
#define KEYER_LOOP_GAP_MS_DEF   10000u
#define KEYER_LOOP_GAP_MS_MIN   5000u
#define KEYER_LOOP_GAP_MS_MAX   120000u
#define KEYER_KEY_SLACK_MS      2000u   /* a key-up's own limit: the clip's length plus this, the TX timer on or off */

/* IMA ADPCM, one channel. A clip starts from a reset state. */
struct keyer_adpcm {
    int16_t pred;
    uint8_t index;
};
void keyer_adpcm_reset(struct keyer_adpcm *s);
uint8_t keyer_adpcm_enc1(struct keyer_adpcm *s, int16_t pcm);   /* one sample to a nibble */
int16_t keyer_adpcm_dec1(struct keyer_adpcm *s, uint8_t nib);   /* one nibble to a sample */
/* n samples to KEYER_BYTES(n) bytes and back; a block starts on a byte. */
void keyer_adpcm_encode(struct keyer_adpcm *s, const int16_t *pcm, uint32_t n, uint8_t *out);
void keyer_adpcm_decode(struct keyer_adpcm *s, const uint8_t *in, uint32_t n, int16_t *pcm);

enum keyer_state { KEYER_IDLE = 0, KEYER_PLAYING, KEYER_GAP, KEYER_STOPPED };

/* Why the last send stopped. */
enum keyer_why {
    KEYER_WHY_NONE = 0,
    KEYER_WHY_DONE,       /* a single send played to its end */
    KEYER_WHY_KEY,        /* a panel key */
    KEYER_WHY_PTT,        /* the mic PTT */
    KEYER_WHY_REFUSED,    /* a key-up refused, or TX dropped by a protection mid-clip */
    KEYER_WHY_TX_TIMER,   /* the TX timer unkeyed */
    KEYER_WHY_CAP,        /* a loop sent its cap */
    KEYER_WHY_OTHER,      /* another TX source started */
    KEYER_WHY_LIMIT,      /* keyed KEYER_KEY_SLACK_MS past the clip's length: the audio stopped reading it */
    KEYER_WHY_LINK        /* the app stopped it, or the app whose key started it is gone */
};

enum {
    KEYER_OK = 0,
    KEYER_EBAD = -1,       /* no such slot */
    KEYER_EBUSY = -2,      /* sending or recording */
    KEYER_EEMPTY = -3,     /* the slot holds no clip */
    KEYER_ELONG = -4,      /* the clip is longer than the TX timer allows */
    KEYER_EREFUSED = -5,   /* the glue refused the key-up */
    KEYER_EROOM = -6       /* the glue: too little room left to record; the slot's old clip kept */
};

/* The glue. key: 0 keyed (the clip plays from its start), anything else
 * refused. unkey: called once after each key-up that returned 0. */
struct keyer_io {
    int (*key)(void *ctx);
    void (*unkey)(void *ctx);
    void *ctx;
};

struct keyer_slot {
    uint32_t off;   /* byte offset in the buffer */
    uint32_t n;     /* samples; 0 empty */
};

struct keyer {
    struct keyer_io io;
    uint8_t *buf;
    uint32_t size, used;   /* bytes */
    struct keyer_slot slot[KEYER_SLOTS];
    /* recording */
    uint8_t rec_on, rec_slot;
    struct keyer_adpcm rec_st;
    /* sending */
    uint8_t why, loop, cur;
    volatile uint8_t state;   /* the audio path reads it: written last in begin */
    uint8_t sends, sends_cap;
    uint32_t gap_ms, gap_t0, max_ms;
    uint32_t pos;
    struct keyer_adpcm play_st;
    volatile uint8_t done;    /* the clip and its tail read: played out */
    uint32_t tail;            /* silent samples read after the clip before it counts as played out */
    uint32_t t_key;           /* the main loop's clock at the key-up's first poll */
    uint8_t t_set;
};

/* All slots empty, idle, the loop at its defaults, no length limit. */
void keyer_init(struct keyer *k, const struct keyer_io *io, uint8_t *buf, uint32_t size);

uint32_t keyer_samples(const struct keyer *k, unsigned slot);   /* 0 for an empty or bad slot */
uint32_t keyer_ms(const struct keyer *k, unsigned slot);
uint32_t keyer_free(const struct keyer *k);                     /* samples that still fit */

/* Empties a slot; the clips above it move down. */
int keyer_clear(struct keyer *k, unsigned slot);

/* Recording replaces a slot's clip. keyer_rec_put takes samples until the
 * buffer is full and returns how many it took; fewer than n means full. */
int keyer_rec_start(struct keyer *k, unsigned slot);
uint32_t keyer_rec_put(struct keyer *k, const int16_t *pcm, uint32_t n);
uint32_t keyer_rec_stop(struct keyer *k);   /* the clip's samples */

/* Loop settings, clamped to the limits above; the TX timer's length in ms,
 * 0 off: a clip longer than it is refused before any key-up. */
void keyer_loop_set(struct keyer *k, unsigned sends, uint32_t gap_ms);
void keyer_max_set(struct keyer *k, uint32_t max_ms);
/* Silent samples the audio path must read after the clip's last one before keyer_poll unkeys
 * (0 by default): what the interpolator and the audio blocks still hold goes out first. */
void keyer_tail_set(struct keyer *k, uint32_t samples);

/* Sends a slot once (loop 0) or as a loop (1): asks for the first key-up now.
 * KEYER_EREFUSED leaves the keyer stopped with KEYER_WHY_REFUSED. */
int keyer_send(struct keyer *k, unsigned slot, unsigned loop);

/* Audio path: n samples at KEYER_RATE_HZ, silence when not playing or past
 * the clip's end. Returns the clip samples given. */
uint32_t keyer_read(struct keyer *k, int16_t *out, uint32_t n);

/* Main loop, with a millisecond clock that may wrap: ends a send whose clip
 * has played out (unkey, then the gap, the cap or done), and asks for the
 * next key-up when a gap has run. */
void keyer_poll(struct keyer *k, uint32_t now_ms);

/* Stops a send or a loop (no effect when idle or stopped): unkeys if keyed,
 * and never keys again until the next keyer_send. */
void keyer_stop(struct keyer *k, enum keyer_why why);

/* In a loop's gap: the gap starts again at now_ms. The glue calls it while TX
 * is still going off after the unkey, so the gap counts from TX off. */
void keyer_gap_hold(struct keyer *k, uint32_t now_ms);

enum keyer_state keyer_state(const struct keyer *k);
enum keyer_why keyer_why(const struct keyer *k);
unsigned keyer_sends(const struct keyer *k);   /* key-ups granted in this send or loop */
int keyer_holding(const struct keyer *k);      /* 1 from a granted key-up to its unkey */

#endif
