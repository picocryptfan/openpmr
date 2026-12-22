/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fw_handoff: the block the app hands the serial update's writer (docs/serial-update.md §1).
 * The app's update glue fills a fw_handoff_t (magic to takeover_links) and calls
 * Pmr171Update_Handoff(), which copies the writer into ITCM and DTCM, copies the block to
 * FW_HANDOFF_ADDR, adds the app's USB descriptors, sets crc and jumps. Nothing returns. */
#ifndef FW_HANDOFF_H
#define FW_HANDOFF_H
#include <stdint.h>

#define FW_HANDOFF_ADDR     0x20000000u      /* DTCM's base; the writer's own data starts at 0x20001000 */
#define FW_HANDOFF_SPACE    0x1000u          /* bytes reserved for the block */
#define FW_HANDOFF_MAGIC    0x4D50464Fu      /* "OFPM" */
#define FW_HANDOFF_VERSION  2u               /* 2: the stock flag */
#define FW_HANDOFF_DESC_MAX 16u              /* descriptors handed over */
#define FW_HANDOFF_DESC_BYTES 2048u

/* One USB descriptor, as the app's device answers GET_DESCRIPTOR(type, index), byte for byte.
   type 1 device, 2 configuration (full speed, whole), 3 string (index 0: the language ids). */
typedef struct {
    uint8_t type, index;
    uint16_t off, len;                       /* in desc_bytes */
} fw_handoff_desc_t;

typedef struct {
    uint32_t magic;                          /* FW_HANDOFF_MAGIC */
    uint16_t version;                        /* FW_HANDOFF_VERSION */
    uint16_t size;                           /* sizeof(fw_handoff_t) */
    uint8_t link;                            /* the link UPDATE_BEGIN came on: enum fw_link */
    uint8_t model, variant;                  /* this radio's model id and board variant */
    uint8_t takeover_links;                  /* fw_config_t's: bit n, link n may take over */
    uint32_t image_size;                     /* UPDATE_BEGIN's size */
    uint8_t sha256[32];                      /* UPDATE_BEGIN's SHA-256 of the padded image */
    uint8_t first[32];                       /* UPDATE_BEGIN's first 32 bytes */
    uint8_t image_model, image_variant;      /* UPDATE_BEGIN's model and variant (0xFF not stated) */
    uint16_t chunk;                          /* UPDATE_BEGIN's chunk size */
    uint16_t battery_mv;                     /* the app's last battery reading; the writer doesn't measure */
    uint16_t floor_mv;                       /* the battery floor (0 refuses every BEGIN) */
    uint8_t stock;                           /* 1: UPDATE_BEGIN's stock flag, a known file, the store (10-13) erased */
    uint8_t pad1[3];
    /* filled by Pmr171Update_Handoff */
    uint8_t n_desc, pad0;
    uint16_t desc_used;
    uint32_t core_hz;                        /* the core clock, for the writer's millisecond count */
    fw_handoff_desc_t desc[FW_HANDOFF_DESC_MAX];
    uint8_t desc_bytes[FW_HANDOFF_DESC_BYTES];
    uint32_t crc;                            /* fw_crc32 of every byte before it */
} fw_handoff_t;

_Static_assert(sizeof(fw_handoff_t) <= FW_HANDOFF_SPACE, "fw_handoff_t outgrew its DTCM space");

/* The app's hook (the fork's pmr171_fwprog.c): never returns. */
void Pmr171Update_Handoff(const fw_handoff_t *h);
/* Nonzero when this image carries a writer Pmr171Update_Handoff can start (asked before stock mode's erase). */
int Pmr171Update_HasWriter(void);

#endif
