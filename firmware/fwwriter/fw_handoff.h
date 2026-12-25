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
#define FW_HANDOFF_VERSION  4u               /* 4: the rescue and the stock flag */
#define FW_HANDOFF_PINS     4u               /* the two PTT lines, the PA's bias and drive */
#define FW_HANDOFF_LO_LINES 3u               /* the receive chip's select, clock and data */
#define FW_HANDOFF_HB       11u              /* pmr171_fault.h's words at the same address */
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
    uint8_t rescue;                          /* boot-rescue: 1, opened by the start-up code: no update to begin (image_* 0) */
    uint8_t openings;                        /* with rescue: how many in a row this is, 1 to SC_OPENINGS */
    uint8_t n_rx_pins;                       /* with rescue: the TX lines the writer holds low, from its first step; */
                                             /*   none for a board the TX table doesn't know */
    uint8_t n_lo_lines;                      /* the receive chip's lines, held from the writer's first step, rescue or not; */
                                             /*   none for a board firmware/spipll/rxlines.h doesn't know */
    struct { uint8_t port, pin; } rx_pins[FW_HANDOFF_PINS];   /* port 0 = A */
    struct { uint8_t port, pin, high, pad; } lo_lines[FW_HANDOFF_LO_LINES];
    uint8_t store_in_use;                    /* the app has the CHS2 store in use as it hands over (Pmr171Chan_IsChs2): only */
                                             /*   then may any image go over an old settings page in 10-11; 0 in a rescue */
    uint8_t stock;                           /* 1: UPDATE_BEGIN's stock flag, a known file, the radio's yes given */
    uint8_t erase;                           /* with stock: OpenPMR's store goes too (12-13 erased already, 10-11 by the writer) */
    uint8_t pad1[1];
    uint32_t fault_pc;                       /* with rescue: where the last fault was, 0 not recorded */
    uint32_t hb[FW_HANDOFF_HB];              /* with rescue: the app's heartbeat and fault record, which this block covers: */
                                             /*   the writer puts them back when it leaves */
    /* filled by Pmr171Update_Handoff */
    uint8_t n_desc, pad0;
    uint16_t desc_used;
    uint32_t core_hz;                        /* the core clock, for the writer's millisecond count */
    fw_handoff_desc_t desc[FW_HANDOFF_DESC_MAX];
    uint8_t desc_bytes[FW_HANDOFF_DESC_BYTES];
    uint32_t crc;                            /* fw_crc32 of every byte before it */
} fw_handoff_t;

_Static_assert(sizeof(fw_handoff_t) <= FW_HANDOFF_SPACE, "fw_handoff_t outgrew its DTCM space");

/* join-6: 1 when the n bytes at w can be the writer (fwprog.ld): it fits ITCM, its first word is a stack in DTCM under the
 * kept words, its second an odd address inside it, and its last 32 bytes aren't blank. A USB stick's write that stopped
 * leaves blank flash from there on, and a jump into that never comes back. */
static inline int fw_writer_there(const uint32_t *w, uint32_t n)
{
    if (n < 64u || n > 0x10000u || w[0] <= 0x20001000u || w[0] > 0x2001FC00u || (w[1] & 1u) == 0u || w[1] >= n)
        return 0;
    for (uint32_t i = n / 4u - 8u; i < n / 4u; i++)
        if (w[i] != 0xFFFFFFFFu)
            return 1;
    return 0;
}

/* The app's hook (the fork's pmr171_fwprog.c): never returns. */
void Pmr171Update_Handoff(const fw_handoff_t *h);
int Pmr171Update_HasWriter(void);   /* nonzero when this image carries the writer, so the handoff goes */
/* boot-rescue: the writer with no update, waiting on USB; from main() before HAL_Init, once
 * Pmr171Fault_StartCount says so. Returns only when this image carries no writer. */
void Pmr171Rescue_Open(void);

#endif
