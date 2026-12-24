/* cryptlink (crypt-glue): the radio's side of sealed data, between the packet
 * send and receive paths and cryptdata. With Crypt on, a frame to send is sealed
 * (APRS-style when its destination is an APRS tocall, "AP...", else plain) or
 * refused: never sent in clear by mistake. A received frame is opened, and kept
 * or dropped by the Crypt receive setting and the Target ID filter. The send time
 * and the receive clock come from a trusted UTC (hs_utc_trusted), else 0.
 * Portable C11, no allocation, no globals. */
#ifndef CRYPTLINK_H
#define CRYPTLINK_H
#include <stddef.h>
#include <stdint.h>
#include "cryptdata.h"

/* The settings (design §4): Crypt, Crypt key (slot 1-4), Crypt receive, OWN ID, Target ID. */
struct cryptlink_cfg { uint8_t on, slot, sealed_only, own, target; };
#define CRYPTLINK_SLOT_DEFAULT   1u
#define CRYPTLINK_OWN_DEFAULT    1u

struct cryptlink {
    struct cryptlink_cfg cfg;
    struct cryptdata_keys keys;
    struct cryptdata_tx tx;
    struct cryptdata_rx rx;
    uint32_t refused;      /* sends refused (no key, RNG fault, too long, a bad frame) */
    int last_err;          /* the last refusal's CD_ERR_* */
};

/* Send results: > 0 the frame's length to send; these refuse it (nothing keys). */
enum { CL_REFUSED_KEY = -1, CL_REFUSED_RNG = -2, CL_REFUSED_LEN = -3, CL_REFUSED_FRAME = -4 };
/* Receive results. */
enum { CL_RX_PASS = 1, CL_RX_DROP = 0 };

void cryptlink_init(struct cryptlink *c, const struct rng_port *rng);
/* New settings: the receive window and counters are kept. */
void cryptlink_config(struct cryptlink *c, const struct cryptlink_cfg *cfg);
/* The key slots again (start-up, each KEY_SET or KEY_CLEAR): the count held. */
int  cryptlink_keys_reload(struct cryptlink *c, const struct keyslot_io *io);
/* The send time and the receive clock: 1 and utc_ms when trusted, else 0 (the window alone). */
void cryptlink_clock(struct cryptlink *c, int trusted, uint64_t utc_ms);
/* Minutes since the hop epoch (2026-01-01) of a UTC in ms, at least 1; 0 before the epoch. */
uint32_t cryptlink_minutes(uint64_t utc_ms);
/* Unix ms of a UTC date and time (an RTC reading); 0 for a year before 1970 or a bad field. */
uint64_t cryptlink_unix_ms(unsigned y, unsigned mo, unsigned d, unsigned h, unsigned mi, unsigned s);
/* A frame to send (AX.25, no FCS): Crypt off, copied as it is; on, sealed (out may be f). The length or CL_REFUSED_*. */
int  cryptlink_send(struct cryptlink *c, const uint8_t *f, size_t n, uint8_t *out, size_t max);
/* A received frame: CL_RX_PASS with *outn bytes to hand on (opened, or as heard), or CL_RX_DROP.
 * Its kind (enum cryptdata_kind) in *kind. A sealed frame for others, a bad tag and a replay are
 * dropped. A clear frame and one under a key not held are handed on as heard, or dropped with sealed
 * only, which hands on nothing it didn't open with a held key. */
int  cryptlink_recv(struct cryptlink *c, const uint8_t *f, size_t n, uint8_t *out, size_t max,
                    size_t *outn, uint8_t *kind);
/* CRYPT_STATE's fields. */
struct cryptlink_state { uint8_t on, slot; uint16_t id; uint8_t last; uint16_t last_id; uint8_t last_own; uint32_t bad_tags, replays; };
void cryptlink_state(const struct cryptlink *c, struct cryptlink_state *s);
/* The status strip's words. lock: "Crypt 3F2A" with Crypt on, else "". rx: the last receive ("sealed 3F2A, OWN 12",
 * "key 3F2A not held", "failed tag", "replay dropped", "clear dropped", "clear") and the failed tags when above 0
 * ("2 failed tags"), else "". Each cut to fit its buffer. */
void cryptlink_words(const struct cryptlink_state *s, char *lock, size_t nl, char *rx, size_t nr);
/* The selected slot's key id, 0 when it holds none. */
uint16_t cryptlink_key_id(const struct cryptlink *c);
#endif
