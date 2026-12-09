/* SPDX-License-Identifier: GPL-3.0-or-later
 * dmrboot: the radio's side of DMRBOOT_BEGIN, CHUNK, END and STATE (oproto 0xC0-0xC3,
 * docs/dmr-design.md, The parts item 3). The DMR module's 2048-byte boot block is the
 * vendor's code: it comes from the owner's own vendor file over the link (tools/dmrboot.py,
 * web/dmrboot.js), and this keeps it as a record in the config store only when its length
 * and SHA-256 are one of the design's forms. Only the forms' hashes are compiled in.
 * Any refusal drops the transfer and stores nothing. Portable C11, no allocation, no
 * globals but the hash table; the glue holds the state and the store calls.
 *
 * Payloads: BEGIN u8 form, u16 length, 32-byte SHA-256; CHUNK u16 offset, 1-512 bytes, in
 * order; END empty; STATE empty (an ask). Each is answered with STATE: u8 result, u8 form
 * receiving (DMRBOOT_NONE none), u16 next offset, u8 n (DMRBOOT_FORMS), n bytes of flags. */
#ifndef DMRBOOT_H
#define DMRBOOT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DMRBOOT_LEN         2048u
#define DMRBOOT_FORMS       4u
#define DMRBOOT_CHUNK_MAX   512u
#define DMRBOOT_BEGIN_LEN   35u
#define DMRBOOT_STATE_LEN   (5u + DMRBOOT_FORMS)
#define DMRBOOT_NONE        0xFFu
enum dmrboot_result { DMRBOOT_OK = 0, DMRBOOT_FORM = 1, DMRBOOT_LENGTH = 2, DMRBOOT_HASH = 3, DMRBOOT_ORDER = 4,
                      DMRBOOT_IDLE = 5, DMRBOOT_STORE = 6, DMRBOOT_BUSY = 7, DMRBOOT_BAD = 8 };
enum { DMRBOOT_STORED = 1u, DMRBOOT_HASH_OK = 2u };   /* a form's flags */
/* the message types, oproto.h's OP_DMRBOOT_* */
enum { DMRBOOT_T_BEGIN = 0xC0, DMRBOOT_T_CHUNK = 0xC1, DMRBOOT_T_END = 0xC2, DMRBOOT_T_STATE = 0xC3 };

/* the design's SHA-256 of each form as sent (docs/dmr-design.md, the boot forms table) */
extern const uint8_t dmrboot_hashes[DMRBOOT_FORMS][32];

struct dmrboot_io {
    void *ctx;
    int (*put)(void *ctx, uint8_t form, const uint8_t rec[DMRBOOT_LEN]);   /* 0 stored, else failed */
    int (*get)(void *ctx, uint8_t form, uint8_t rec[DMRBOOT_LEN]);         /* 1 present, else none */
    const uint8_t (*hashes)[32];   /* DMRBOOT_FORMS of them: dmrboot_hashes, or a test's */
};

struct dmrboot_rx {
    uint8_t form;                  /* the form receiving, DMRBOOT_NONE none */
    uint8_t last;                  /* the last result */
    uint8_t known;                 /* flags[] read from the store */
    uint16_t next;                 /* bytes received */
    uint8_t flags[DMRBOOT_FORMS];
    uint8_t buf[DMRBOOT_LEN];
};

void dmrboot_init(struct dmrboot_rx *rx);
/* type: DMRBOOT_T_*, p and n its payload; busy: the radio transmits (no flash write).
 * Writes the STATE payload to out and returns its length. */
size_t dmrboot_answer(struct dmrboot_rx *rx, const struct dmrboot_io *io, uint8_t type,
                      const uint8_t *p, size_t n, bool busy, uint8_t out[DMRBOOT_STATE_LEN]);
/* a stored form for the module (job 5): 1 and rec filled when its record is there and its
 * SHA-256 is the form's, else 0 */
int dmrboot_get(const struct dmrboot_io *io, uint8_t form, uint8_t rec[DMRBOOT_LEN]);
#endif
