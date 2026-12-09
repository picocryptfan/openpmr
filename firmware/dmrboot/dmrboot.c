/* SPDX-License-Identifier: GPL-3.0-or-later
 * dmrboot: see dmrboot.h. */
#include "dmrboot.h"
#include <string.h>
#include "fwwriter.h"

const uint8_t dmrboot_hashes[DMRBOOT_FORMS][32] = {
    { 0x74, 0x35, 0x15, 0xb9, 0xf7, 0xcd, 0x90, 0x73, 0x7c, 0x1f, 0xff, 0x29, 0xb6, 0x52, 0xb7, 0x55,
      0x8b, 0xc5, 0xa5, 0x64, 0x87, 0xec, 0x38, 0xdf, 0x4f, 0xde, 0xa8, 0x87, 0x7e, 0x7a, 0x61, 0x9a },
    { 0x22, 0x35, 0xcc, 0x34, 0x33, 0xd9, 0x24, 0xa8, 0xb9, 0x60, 0xda, 0x3a, 0x85, 0xfa, 0x41, 0xa6,
      0x0d, 0x37, 0xe2, 0xca, 0x03, 0xe8, 0x6a, 0xb1, 0xd2, 0xb5, 0xa3, 0x88, 0xf7, 0x09, 0xa3, 0x54 },
    { 0x76, 0x10, 0x12, 0xf7, 0x81, 0xbd, 0x7e, 0x7e, 0xa8, 0xe3, 0x13, 0x75, 0x66, 0xf4, 0x7e, 0x80,
      0xdb, 0xb5, 0x5e, 0x7f, 0xf9, 0x1f, 0x65, 0xbd, 0xe6, 0xea, 0x81, 0x06, 0x94, 0x32, 0xd9, 0xd9 },
    { 0x53, 0x48, 0xd6, 0xac, 0x5a, 0xfe, 0x87, 0xb7, 0xbb, 0x41, 0x43, 0xe7, 0xd9, 0x41, 0xcf, 0xe6,
      0xd0, 0xed, 0x65, 0x82, 0x1b, 0x69, 0x80, 0xa0, 0x37, 0x6d, 0x30, 0x46, 0x21, 0xbd, 0x29, 0xff },
};

static bool hash_is(const struct dmrboot_io *io, uint8_t form, const uint8_t *data)
{
    fw_sha256_t s;
    uint8_t h[32];
    fw_sha256_init(&s);
    fw_sha256_update(&s, data, DMRBOOT_LEN);
    fw_sha256_final(&s, h);
    return memcmp(h, io->hashes[form], 32) == 0;
}

int dmrboot_get(const struct dmrboot_io *io, uint8_t form, uint8_t rec[DMRBOOT_LEN])
{
    if (form >= DMRBOOT_FORMS || io->get(io->ctx, form, rec) != 1) return 0;
    return hash_is(io, form, rec) ? 1 : 0;
}

void dmrboot_init(struct dmrboot_rx *rx)
{
    memset(rx, 0, sizeof *rx);
    rx->form = DMRBOOT_NONE;
}

/* each form's flags from the store, read through buf: only with no transfer open */
static void refresh(struct dmrboot_rx *rx, const struct dmrboot_io *io)
{
    for (uint8_t f = 0; f < DMRBOOT_FORMS; f++) {
        rx->flags[f] = 0;
        if (io->get(io->ctx, f, rx->buf) == 1)
            rx->flags[f] = (uint8_t)(DMRBOOT_STORED | (hash_is(io, f, rx->buf) ? DMRBOOT_HASH_OK : 0u));
    }
    rx->known = 1;
}

static uint8_t refuse(struct dmrboot_rx *rx, uint8_t why)
{
    rx->form = DMRBOOT_NONE;   /* the transfer is dropped: nothing is stored */
    rx->next = 0;
    return why;
}

static uint8_t begin(struct dmrboot_rx *rx, const struct dmrboot_io *io, const uint8_t *p, size_t n)
{
    if (n != DMRBOOT_BEGIN_LEN) return refuse(rx, DMRBOOT_BAD);
    const uint8_t form = p[0];
    const uint16_t len = (uint16_t)(p[1] | p[2] << 8);
    if (form >= DMRBOOT_FORMS) return refuse(rx, DMRBOOT_FORM);
    if (len != DMRBOOT_LEN) return refuse(rx, DMRBOOT_LENGTH);
    if (memcmp(p + 3, io->hashes[form], 32) != 0) return refuse(rx, DMRBOOT_HASH);
    if (!rx->known) refresh(rx, io);   /* before buf holds the block: a BEGIN first after a start answered flags 0 */
    rx->form = form;
    rx->next = 0;
    return DMRBOOT_OK;
}

static uint8_t chunk(struct dmrboot_rx *rx, const uint8_t *p, size_t n)
{
    if (rx->form == DMRBOOT_NONE) return refuse(rx, DMRBOOT_IDLE);
    if (n < 3u || n - 2u > DMRBOOT_CHUNK_MAX) return refuse(rx, DMRBOOT_BAD);
    const uint16_t off = (uint16_t)(p[0] | p[1] << 8);
    const size_t len = n - 2u;
    if (off != rx->next) return refuse(rx, DMRBOOT_ORDER);
    if (off + len > DMRBOOT_LEN) return refuse(rx, DMRBOOT_LENGTH);
    memcpy(rx->buf + off, p + 2, len);
    rx->next = (uint16_t)(off + len);
    return DMRBOOT_OK;
}

static uint8_t end(struct dmrboot_rx *rx, const struct dmrboot_io *io, size_t n)
{
    if (rx->form == DMRBOOT_NONE) return refuse(rx, DMRBOOT_IDLE);
    if (n != 0u) return refuse(rx, DMRBOOT_BAD);
    if (rx->next != DMRBOOT_LEN) return refuse(rx, DMRBOOT_LENGTH);
    if (!hash_is(io, rx->form, rx->buf)) return refuse(rx, DMRBOOT_HASH);
    const uint8_t form = rx->form;
    refuse(rx, DMRBOOT_OK);    /* closed either way */
    const int put = io->put(io->ctx, form, rx->buf);
    refresh(rx, io);
    return put == 0 ? DMRBOOT_OK : DMRBOOT_STORE;
}

size_t dmrboot_answer(struct dmrboot_rx *rx, const struct dmrboot_io *io, uint8_t type,
                      const uint8_t *p, size_t n, bool busy, uint8_t out[DMRBOOT_STATE_LEN])
{
    uint8_t r = DMRBOOT_OK;
    if (type != DMRBOOT_T_STATE && busy) r = refuse(rx, DMRBOOT_BUSY);
    else if (type == DMRBOOT_T_BEGIN) r = begin(rx, io, p, n);
    else if (type == DMRBOOT_T_CHUNK) r = chunk(rx, p, n);
    else if (type == DMRBOOT_T_END) r = end(rx, io, n);
    else if (type != DMRBOOT_T_STATE || n != 0u) r = DMRBOOT_BAD;
    rx->last = r;
    if (!rx->known && rx->form == DMRBOOT_NONE) refresh(rx, io);
    out[0] = r;
    out[1] = rx->form;
    out[2] = (uint8_t)(rx->next & 0xFFu);
    out[3] = (uint8_t)(rx->next >> 8);
    out[4] = DMRBOOT_FORMS;
    memcpy(out + 5, rx->flags, DMRBOOT_FORMS);
    return DMRBOOT_STATE_LEN;
}
