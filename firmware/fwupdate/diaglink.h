/* The link's DIAG and RESTART (docs/protocol.md, 0xD0-0xD2) in the running app: one flash sector's
 * SHA-256, a slice each time the link is served, and the rules for a restart asked for over the link. Portable C,
 * host-tested (test/test_diaglink.c); the fork's glue gives the radio's state, the flash and the reset.
 * Nothing here writes flash, and nothing hands out a sector's bytes. */
#ifndef DIAGLINK_H
#define DIAGLINK_H

#include <stdint.h>
#include "fwwriter.h"

#define DL_FLASH_BASE  0x08000000u
#define DL_SECTOR      0x20000u   /* 128 KB; sectors 0-15 */
#define DL_HASH_STEP   8192u      /* bytes hashed each time the link is served, up to three times a main loop pass: half of UPDATE_GET's, each word read under a guard */
#define DL_RESTART_MS  200u       /* from RESTART's answer to the reset, so the answer leaves the USB buffer, or Bluetooth's (1024 bytes at 11 520 B/s: 89 ms) */

/* The radio now. pending: a key-up asked for and not yet made, or a tune or sweep under way; asking: the update's question or notice is up;
 * near: the client's own link is one with somebody near the radio (oproto_link_near); moving: a channel request, a frequency
 * set on a channel too, waits for its tick, so a save now would miss it (review-358-2 L9). */
typedef struct { uint8_t keyed, pending, asking, near, moving; } dl_env_t;

/* 1: the flash word (32 bytes, addr a multiple of 32) read into out; 0: it doesn't read (a bus fault or double ECC error) */
typedef int (*dl_read_fn)(uint32_t addr, uint32_t out[8]);
typedef struct { fw_sha256_t s; uint32_t done, writes; uint8_t sector, busy; } dl_hash_t;
enum { DL_MORE = 0, DL_DONE = 1, DL_IDLE = -1, DL_KEYED = -2, DL_UNREADABLE = -3, DL_CHANGED = -4 };
/* writes: the sector's count of programs and erases so far (Pmr171Flash_Writes): one between two slices would mix old
 * and new bytes, so it ends the hash (review-358 M2) */
/* 0, or the ERROR code: 3 no such sector, 7 keyed or a hash under way (it goes on) */
int dl_hash_start(dl_hash_t *h, uint8_t sector, int keyed, uint32_t writes);
/* One slice: DL_DONE with the hash in out; DL_KEYED, DL_UNREADABLE or DL_CHANGED end it */
int dl_hash_step(dl_hash_t *h, dl_read_fn read, int keyed, uint32_t writes, uint8_t out[32]);

/* RESTART from a client in control, how 0 (save first) or 1 (don't): 0, or the ERROR code: 15 not
 * near the radio, 3 another how, 7 keyed, a key-up waiting, the update's question up, or moving with the save asked for */
int dl_restart_ask(const dl_env_t *e, uint8_t how);
typedef struct { uint32_t t0; uint8_t armed, seq; } dl_restart_t;
void dl_restart_arm(dl_restart_t *r, uint32_t now_ms, uint8_t seq);   /* once the answer has been sent */
enum { DL_R_NONE = 0, DL_R_GO = 1, DL_R_DROPPED = 2 };
/* Each main loop pass while armed: GO once, DL_RESTART_MS after the answer; DROPPED when a key-up came first */
int dl_restart_poll(dl_restart_t *r, const dl_env_t *e, uint32_t now_ms);

#endif
