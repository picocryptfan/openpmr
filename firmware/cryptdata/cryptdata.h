/* cryptdata: the sealed data frame (docs/hop-crypt-design.md §2 "Formats")
 * and its two uses over firmware/packet's AX.25 UI frame: an APRS-style
 * sealed info field and the apps' chat.
 *
 * Frame: [0] version (high nibble, 2) and slot (low nibble, 0-3), [1-2] key
 * id big-endian, [3-10] session big-endian, ciphertext, tag 16: 27 bytes
 * more. Key = HKDF(master, "data"); nonce = session then the chunk counter
 * (rng_nonce). The tag covers the 11 header bytes and, on AX.25, the source
 * and destination (call and SSID, not the digipeater path, which digipeaters
 * rewrite) and the control and PID bytes, so a frame moved to other addresses
 * or another frame type fails. Version 1 frames aren't sealed frames here.
 * Plaintext: [0] OWN ID (1-255), [1] Target ID (0 everyone), [2] the
 * message's chunk count (1-16), [3-6] the send time, minutes since the hop
 * epoch big-endian (0: the sender's clock isn't valid), then the payload. The
 * chunk number is the nonce's counter: the receiver finds it by trying 0-15
 * until the tag holds. Receive keeps the last 64 sessions per key, with the
 * chunks seen of each, and drops a repeat; with a valid clock (rx.now_min) it
 * also drops a frame more than CRYPTDATA_OLD_MIN minutes old or
 * CRYPTDATA_AHEAD_MIN ahead (counted in stale, returned as a replay). Both
 * clocks come from hs_utc_trusted. Portable C11, no allocation, no globals. */
#ifndef CRYPTDATA_H
#define CRYPTDATA_H

#include <stddef.h>
#include <stdint.h>
#include "keyslot.h"
#include "rng.h"

struct ax25_frame;

#define CRYPTDATA_VERSION     2u
#define CRYPTDATA_HDR         11u
#define CRYPTDATA_TAG         16u
#define CRYPTDATA_OVERHEAD    (CRYPTDATA_HDR + CRYPTDATA_TAG)   /* 27 */
#define CRYPTDATA_PT_HDR      7u     /* OWN ID, Target ID, chunk count, send minute */
#define CRYPTDATA_FRAME_MAX   256u   /* AX25_INFO_MAX */
#define CRYPTDATA_PT_MAX      (CRYPTDATA_FRAME_MAX - CRYPTDATA_OVERHEAD - CRYPTDATA_PT_HDR)  /* 222 */
#define CRYPTDATA_CHUNKS_MAX  16u
#define CRYPTDATA_MSG_MAX     (CRYPTDATA_CHUNKS_MAX * CRYPTDATA_PT_MAX)  /* 3552 */
#define CRYPTDATA_REPLAY      64u
#define CRYPTDATA_AD_ADDR     16u    /* destination and source: call (space padded) and SSID; control, PID */
#define CRYPTDATA_OLD_MIN     10u    /* with a valid clock: a frame sent longer ago is dropped */
#define CRYPTDATA_AHEAD_MIN   2u     /* ... and one sent further ahead (the sender's clock error) */
/* APRS-style: "{{S" (APRS's user-defined format, experimental id) and the
 * frame in base91, 4 bytes to 5 characters (+25 %). */
#define CRYPTDATA_APRS_PREFIX "{{S"
#define CRYPTDATA_APRS_SEALED_MAX 202u   /* 3 + 250 + 3 characters = 256 */
#define CRYPTDATA_APRS_PT_MAX (CRYPTDATA_APRS_SEALED_MAX - CRYPTDATA_OVERHEAD - CRYPTDATA_PT_HDR)  /* 168 */

/* Seal results: >= 0 a length or count. */
enum { CD_OK = 0, CD_ERR_RNG = -1, CD_ERR_KEY = -2, CD_ERR_LEN = -3, CD_ERR_ARG = -4 };

/* What a received frame was (CRYPT_STATE's last receive uses the same values). */
enum cryptdata_kind {
    CD_RX_NONE = 0, CD_RX_CLEAR = 1, CD_RX_SEALED = 2, CD_RX_UNKNOWN = 3,
    CD_RX_BADTAG = 4, CD_RX_REPLAY = 5, CD_RX_CLEAR_DROPPED = 6
};

/* A held key: the "data" sub-key, never the master. */
struct cryptdata_key { uint8_t present, slot; uint16_t id; uint8_t key[32]; };
struct cryptdata_keys { struct cryptdata_key k[KEYSLOT_COUNT]; };

/* Derives a slot's data key from its master (the caller wipes the master). */
void cryptdata_key_set(struct cryptdata_key *k, uint8_t slot, const uint8_t master[32]);
/* Loads the four slots from the store, wiping each master: the count held. */
int  cryptdata_keys_load(struct cryptdata_keys *ks, const struct keyslot_io *io);
void cryptdata_keys_wipe(struct cryptdata_keys *ks);

/* Sending: the RNG and the last session (rng_session_new). */
/* now_min: the send time, minutes since the hop epoch (0: no valid clock). */
struct cryptdata_tx { struct rng_port rng; struct rng_sessions sess; uint32_t now_min; };
/* A new session for one message: CD_OK or CD_ERR_RNG (refused, counted in sess.faults). */
int cryptdata_session(struct cryptdata_tx *tx, uint64_t *session);

/* RFC 8439 AEAD under the frame's nonce (session, counter). ct may equal pt. */
void cryptdata_aead(uint8_t *ct, uint8_t tag[16], const uint8_t key[32],
                    uint64_t session, uint32_t counter,
                    const uint8_t *ad, size_t ad_len, const uint8_t *pt, size_t len);

/* One frame of a message: its length or CD_ERR_*. len <= CRYPTDATA_PT_MAX. */
int cryptdata_seal(uint8_t *out, size_t max, const struct cryptdata_key *k,
                   uint64_t session, uint32_t chunk, uint8_t chunks,
                   uint8_t own, uint8_t target, uint32_t sent_min,
                   const uint8_t *addr_ad, size_t addr_len,
                   const uint8_t *pt, size_t len);

/* Receiving. */
struct cryptdata_window { uint16_t id; uint8_t next, used; uint64_t session[CRYPTDATA_REPLAY]; uint32_t chunks[CRYPTDATA_REPLAY]; };
struct cryptdata_rx {
    uint8_t sealed_only;   /* the Crypt receive setting: 1 drops clear frames */
    uint8_t own_id;        /* ours, for the Target ID filter */
    struct cryptdata_window win[KEYSLOT_COUNT];
    uint8_t last;          /* enum cryptdata_kind */
    uint16_t last_id;
    uint8_t last_own;
    uint32_t bad_tags, replays, unknown, clear_dropped, stale;
    uint32_t now_min;      /* minutes since the hop epoch from a valid clock, 0 none */
};
struct cryptdata_out {
    uint8_t kind, slot, own, target, chunk, chunks, for_us;
    uint16_t id;
    uint64_t session;
    uint16_t len;                     /* payload, sealed frames only */
    uint8_t pt[CRYPTDATA_PT_MAX];
};
void cryptdata_rx_init(struct cryptdata_rx *rx, uint8_t own_id, uint8_t sealed_only);
/* Opens one info field: its kind (also in out->kind and rx->last). */
int cryptdata_open(struct cryptdata_rx *rx, const struct cryptdata_keys *ks,
                   const uint8_t *frame, size_t len,
                   const uint8_t *addr_ad, size_t addr_len, struct cryptdata_out *out);

/* AX.25: the address part of the associated data. */
void cryptdata_ax25_ad(const struct ax25_frame *f, uint8_t ad[CRYPTDATA_AD_ADDR]);
/* A plain frame: f's addresses set (ax25_ui), its info replaced by the sealed payload. */
int cryptdata_ax25_seal(struct ax25_frame *f, struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const uint8_t *pt, size_t len);
/* APRS-style: a UI frame to APRS_TOCALL, info "{{S" and the sealed frame in base91. */
int cryptdata_aprs_seal(struct ax25_frame *f, const char *mycall, const char *path,
                        struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const uint8_t *pt, size_t len);
/* Chat: text as up to 16 UI frames sharing one session: the frame count or CD_ERR_*. */
int cryptdata_chat_seal(struct ax25_frame *f, size_t nmax, const char *dest, const char *src,
                        const char *path, struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const char *text, size_t len);
/* Any received UI frame, APRS-style or not: its kind. */
int cryptdata_ax25_open(struct cryptdata_rx *rx, const struct cryptdata_keys *ks,
                        const struct ax25_frame *f, struct cryptdata_out *out);

/* Chunks back into a message (one at a time: a new session restarts it). */
struct cryptdata_msg {
    uint64_t session; uint16_t id; uint8_t own, target, chunks; uint32_t have;
    uint8_t len[CRYPTDATA_CHUNKS_MAX];
    uint8_t buf[CRYPTDATA_CHUNKS_MAX][CRYPTDATA_PT_MAX];
};
/* Adds an opened sealed chunk: the message length copied to text once whole, else 0. */
size_t cryptdata_msg_add(struct cryptdata_msg *m, const struct cryptdata_out *o, uint8_t *text, size_t max);

/* base91, 4 bytes to 5 characters ('!'..'{'): the length written, 0 if it doesn't fit or is bad. */
size_t cryptdata_b91_enc(char *out, size_t max, const uint8_t *in, size_t len);
size_t cryptdata_b91_dec(uint8_t *out, size_t max, const char *in, size_t len);

/* Version 3: the ARQ's sealed messages (docs/arq-design.md §2 "Crypt and
 * Hop"). The header is version 2's ([0] version 3 and slot, [1-2] key id,
 * [3-10] session), carried once in the ARQ's descriptor. The message goes in
 * 1 KiB chunks, each its ciphertext then its 16-byte tag; nonce (session,
 * chunk number); associated data: the header, 1 on the last chunk (else 0),
 * then the sender's and the receiver's call, 10 bytes each in capitals, zero
 * padded, so a cut, reordered or readdressed message fails. An empty message
 * is one empty chunk. Version 2 above is unchanged. */
#define CRYPTDATA_V3          3u
#define CRYPTDATA_V3_CHUNK    1024u
#define CRYPTDATA_V3_CALL     10u
#define CRYPTDATA_V3_AD       (CRYPTDATA_HDR + 1u + 2u * CRYPTDATA_V3_CALL)
#define CRYPTDATA_V3_SEALED(n) ((n) + (((n) + CRYPTDATA_V3_CHUNK - 1u) / CRYPTDATA_V3_CHUNK + ((n) == 0)) * CRYPTDATA_TAG)
enum { CD_ERR_AUTH = -5 };
void cryptdata_v3_header(uint8_t hdr[CRYPTDATA_HDR], const struct cryptdata_key *k, uint64_t session);
/* Chunk n: a full one unless last. Seal writes len + 16 bytes and returns
 * that; open takes the chunk with its tag and returns the plaintext length,
 * CD_ERR_AUTH or CD_ERR_LEN. */
int cryptdata_v3_seal_chunk(uint8_t *out, const struct cryptdata_key *k, const uint8_t hdr[CRYPTDATA_HDR],
                            uint32_t n, int last, const char *from, const char *to, const uint8_t *pt, size_t len);
int cryptdata_v3_open_chunk(uint8_t *out, const struct cryptdata_key *k, const uint8_t hdr[CRYPTDATA_HDR],
                            uint32_t n, int last, const char *from, const char *to, const uint8_t *in, size_t len);
/* A whole message: the sealed length (CRYPTDATA_V3_SEALED) or CD_ERR_*. */
long cryptdata_v3_seal(uint8_t *out, size_t max, const struct cryptdata_key *k, uint64_t session,
                       const char *from, const char *to, const uint8_t *pt, size_t len);
/* Opens with the key its header names: the plaintext length; CD_ERR_KEY when
 * no slot holds that key (*id says which: "sealed, key N"); CD_ERR_AUTH;
 * CD_ERR_LEN; CD_ERR_ARG for another version. */
long cryptdata_v3_open(uint8_t *out, size_t max, const struct cryptdata_keys *ks, const uint8_t hdr[CRYPTDATA_HDR],
                       const char *from, const char *to, const uint8_t *in, size_t len, uint16_t *id);

#endif
