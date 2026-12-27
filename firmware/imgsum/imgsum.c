/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "imgsum.h"

/* CRC-32 (IEEE, reflected, as zlib's), a word at a time through a table of 16: 64 bytes of flash */
static uint32_t crc_words(uint32_t crc, const uint32_t *w, uint32_t n)
{
    static const uint32_t t[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu };
    while (n--)
    {
        crc ^= *w++;                       /* little-endian, as the radio and the hosts are */
        for (unsigned i = 0; i < 8u; i++) crc = (crc >> 4) ^ t[crc & 15u];
    }
    return crc;
}

/* one reading of the image, as far as *bytes goes */
static int reading(imgsum_t *s, const imgsum_run_t *run, unsigned runs, const imgsum_rec_t *rec, imgsum_read_t rd, uint32_t *bytes)
{
    uint32_t w[IMGSUM_PIECE / 4u];
    if (!s->known)
    {
        const int r = rd(w, &rec->state, 8u);
        if (r > 0) return IMGSUM_BUSY;
        if (r < 0 || w[0] != IMGSUM_PUT) return r == 0 && w[0] == IMGSUM_NOT_PUT ? IMGSUM_NONE : IMGSUM_WRONG;
        s->want = w[1];
        s->crc = 0xFFFFFFFFu;
        s->known = 1;
    }
    while (s->run < runs)
    {
        if (s->at == 0) s->at = run[s->run].lo;
        uint32_t n = (uint32_t)(run[s->run].end - s->at);   /* addresses, not pointers: the ends are the linker's own symbols */
        if (n == 0)
        {
            s->run++;
            s->at = 0;
            continue;
        }
        if (*bytes == 0) return IMGSUM_BUSY;
        if (n > IMGSUM_PIECE) n = IMGSUM_PIECE;
        if (n > *bytes) n = *bytes;
        const int r = rd(w, (const void *)s->at, n);
        if (r > 0) return IMGSUM_BUSY;
        if (r < 0) return IMGSUM_WRONG;
        s->crc = crc_words(s->crc, w, n / 4u);
        s->at += n;
        *bytes -= n;
    }
    return ~s->crc == s->want ? IMGSUM_OK : IMGSUM_WRONG;
}

int imgsum_step(imgsum_t *s, const imgsum_run_t *run, unsigned runs, const imgsum_rec_t *rec, imgsum_read_t rd, uint32_t bytes)
{
    if (s->result != IMGSUM_BUSY) return s->result;
    int r = reading(s, run, runs, rec, rd, &bytes);
    if (r == IMGSUM_WRONG && !s->again)
    {
        *s = (imgsum_t){ .again = 1 };     /* one wrong read isn't the image's fault: the whole of it once more */
        r = reading(s, run, runs, rec, rd, &bytes);
    }
    return s->result = (uint8_t)r;
}
