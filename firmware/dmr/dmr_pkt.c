/* SPDX-License-Identifier: GPL-3.0-or-later
 * The SCT3258 packet layer: see dmr_pkt.h. */
#include "dmr_pkt.h"

#include <string.h>

#define C DMR_IN(DMR_PT_CONTROL)
#define P DMR_IN(DMR_PT_DPMR)
#define D DMR_IN(DMR_PT_DMR)
#define H DMR_FL_HOST
#define K DMR_FL_CHIP
#define Q DMR_FL_QUERY
#define V DMR_LEN_VAR

/* Lengths are the packet document's field table (the whole field, id included). The chip's
 * reply to a write is 40 ms unless the table's note gives more. A reply length 0: the chip sends
 * the field, it is not a request. */
static const dmr_field_info_t table[] = {
    /* coded voice, 36 bytes a frame by the document; 80 ms reply */
    { DMR_F_CHAN_D, C, V, 0, 2, H | K, 80 },
    /* vocoder selection: the document gives 1 to 3 s for the reply */
    { DMR_F_VOCODER_SEL, C, 2, 0, 2, H, 3000 },
    { DMR_F_CHIP_RESET, C, 1, 0, 2, H, 40 },
    { DMR_F_PARITY_ENABLE, C, 2, 0, 2, H, 40 },
    /* the table gives no length for the ACK; its own section gives id and a code byte */
    { DMR_F_ACK, C, 2, 0, 0, K, 0 },
    { DMR_F_WORK_MODE, C, 4, 0, 2, H, 40 },
    /* a control field in the document; the stock sends it in a DMR packet (84 A9 61 00 02 05 19 00) */
    { DMR_F_CARRIER_READY, C | D, 2, 0, 2, H, 40 },
    /* no length in the table; its section gives id and an event byte */
    { DMR_F_NEW_EVENT, C, 2, 0, 0, K, 0 },
    { DMR_F_REPORT_FIELD, C, 2, 0, 2, H, 40 },
    /* type 0 in the document; whether the stock sends it as type 0 or 5 is not known */
    { DMR_F_CALL_STOP, C, 1, 0, 2, H, 40 },
    /* no length in the table; its section gives id and a match byte */
    { DMR_F_CALL_MATCH, C, 2, 0, 0, K, 0 },
    /* codec selection: 1 s reply */
    { DMR_F_CODEC_SELECT, C, 2, 0, 2, H, 1000 },
    /* the version queries: the id alone; the reply's length varies (9 for the customer id).
     * That the reply starts with the query's id is how every other reply is laid out; the
     * document does not show a query reply's bytes. */
    { DMR_F_Q_PRODUCT, C, 1, 0, V, H | Q, 40 },
    { DMR_F_Q_HW_VER, C, 1, 0, V, H | Q, 40 },
    { DMR_F_Q_SW_VER, C, 1, 0, V, H | Q, 40 },
    { DMR_F_Q_CUSTOMER, C, 1, 0, 9, H | Q, 40 },
    /* the table lists DMR_GROUP_ID as 0x36, 6 bytes; its section shows 0x29 (the dPMR group
     * id's) with 8 BCD digits and a group number 1-15. The id is the table's, as dmr-1 found;
     * which the chip takes is not known. */
    { DMR_F_GROUP_ID, D, 6, 0, 2, H, 40 },
    /* data frames (texts). The table's type cell reads "0,3," and may be cut off: whether a
     * DMR packet (type 5) may carry it is not known. 80 ms reply plus preamble and silence. */
    { DMR_F_DATA_FRAME, C | P, V, 0, 2, H | K, 80 },
    { DMR_F_CALLED_ID, P | D, 4, 0, 2, H | K, 40 },
    { DMR_F_OWN_ID, P | D, 4, 0, 2, H | K, 40 },
    { DMR_F_MIC_GAIN, C, 3, 0, 2, H, 40 },
    { DMR_F_SPK_GAIN, C, 3, 0, 2, H, 40 },
    { DMR_F_SQ_LEVEL, C, 13, 0, 2, H | K, 40 },
    { DMR_F_SLC, D, 5, 0, 0, K, 0 },
    /* the slot byte's bit layout in the document overlaps (bit 3 named twice): see dmr_call.c */
    { DMR_F_CALL_SLOT, D, 2, 0, 2, H | K, 40 },
    { DMR_F_FLC, D, 4, 0, 2, H | K, 40 },
    { DMR_F_CC, D, 2, 0, 2, H, 40 },
    /* DMR call start: the table says 4 bytes, its section shows the id alone. Not known which
     * the chip takes; both are allowed until the stock's packets (dmr-sitting) settle it. */
    { DMR_F_CALL_START, D, 4, 1, 2, H, 40 },
    { DMR_F_CALL_OPTION, D, 6, 0, 2, H, 40 },
    { DMR_F_SLOT_TYPE, D, 2, 0, 0, K, 0 },
    { DMR_F_CALLED_BCD, D, 5, 0, 2, H | K, 40 },
    { DMR_F_OWN_BCD, D, 5, 0, 2, H | K, 40 },
    { DMR_F_SLOT_FOUND, D, 2, 0, 0, K, 0 },
};

const dmr_field_info_t *dmr_field_info(uint8_t id)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
    {
        if (table[i].id == id)
        {
            return &table[i];
        }
    }
    return NULL;
}

uint8_t dmr_parity(const uint8_t *from_len, size_t n)
{
    uint8_t x = 0;
    for (size_t i = 0; i < n; i++)
    {
        x ^= from_len[i];
    }
    return x;
}

static bool kind_ok(uint8_t kind)
{
    return kind == DMR_PT_CONTROL || kind == DMR_PT_DPMR || kind == DMR_PT_DMR;
}

void dmr_build_begin(dmr_builder_t *b, uint8_t *buf, size_t cap, uint8_t type, bool parity)
{
    memset(b, 0, sizeof *b);
    b->buf = buf;
    b->cap = cap;
    b->parity = parity;
    b->type = type;
    if (buf == NULL || cap < DMR_HDR_LEN)
    {
        b->err = DMR_E_ROOM;
        return;
    }
    if ((type & (DMR_T_READ | DMR_T_FAR | DMR_T_AMBE_BYPASS | DMR_T_CODEC_BYPASS)) != 0 || !kind_ok(type & DMR_T_KIND))
    {
        b->err = DMR_E_ARG; /* reads and bypass packets: their request layout is not known */
        return;
    }
    buf[0] = DMR_START0;
    buf[1] = DMR_START1;
    buf[2] = DMR_START2;
    buf[3] = 0;
    buf[4] = 0;
    buf[5] = type;
    b->n = DMR_HDR_LEN;
}

void dmr_build_field(dmr_builder_t *b, uint8_t id, const uint8_t *data, size_t n)
{
    if (b->err != 0)
    {
        return;
    }
    const dmr_field_info_t *f = dmr_field_info(id);
    if (f == NULL || (f->flags & DMR_FL_HOST) == 0 || (f->types & DMR_IN(b->type & DMR_T_KIND)) == 0)
    {
        b->err = DMR_E_FIELD;
        return;
    }
    if (f->len != DMR_LEN_VAR && n + 1 != f->len && (f->alt == 0 || n + 1 != f->alt))
    {
        b->err = DMR_E_FIELD;
        return;
    }
    if (b->solo || (id == DMR_F_PARITY_ENABLE && b->fields != 0))
    {
        b->err = DMR_E_FIELD;
        return;
    }
    if (n > 0 && data == NULL)
    {
        b->err = DMR_E_ARG;
        return;
    }
    if (b->n + 1 + n > b->cap)
    {
        b->err = DMR_E_ROOM;
        return;
    }
    b->buf[b->n++] = id;
    if (n > 0)
    {
        memcpy(&b->buf[b->n], data, n);
        b->n += n;
    }
    b->fields++;
    b->solo = (id == DMR_F_PARITY_ENABLE);
}

int dmr_build_end(dmr_builder_t *b)
{
    if (b->err != 0)
    {
        return b->err;
    }
    if (b->fields == 0)
    {
        return DMR_E_FIELD;
    }
    if (b->parity)
    {
        /* The document says the length "includes the parity byte"; the parity field is two
         * bytes and the length is the sum of the fields, so both are counted. Not known which
         * the chip expects: parity stays off (the chip's reset default) until a test settles it. */
        if (b->n + 2 > b->cap)
        {
            return DMR_E_ROOM;
        }
        b->buf[b->n++] = DMR_F_PARITY;
        b->buf[b->n++] = 0;
    }
    size_t len = b->n - DMR_HDR_LEN;
    if (len > 0xFFFFu)
    {
        return DMR_E_LEN;
    }
    b->buf[3] = (uint8_t)(len >> 8);
    b->buf[4] = (uint8_t)len;
    if (b->parity)
    {
        b->buf[b->n - 1] = dmr_parity(&b->buf[3], b->n - 4);
    }
    if ((len & 1u) != 0)
    {
        if (b->n + 1 > b->cap)
        {
            return DMR_E_ROOM;
        }
        b->buf[b->n++] = 0;
    }
    return (int)b->n;
}

int dmr_build1(uint8_t *buf, size_t cap, uint8_t type, bool parity, uint8_t id, const uint8_t *data, size_t n)
{
    dmr_builder_t b;
    dmr_build_begin(&b, buf, cap, type, parity);
    dmr_build_field(&b, id, data, n);
    return dmr_build_end(&b);
}

int dmr_parse(const uint8_t *buf, size_t n, bool parity, uint16_t max_len, dmr_pkt_t *out, size_t *used)
{
    static const uint8_t start[3] = { DMR_START0, DMR_START1, DMR_START2 };
    *used = 0;
    for (size_t i = 0; i < 3 && i < n; i++)
    {
        if (buf[i] != start[i])
        {
            *used = 1;
            return DMR_E_START;
        }
    }
    if (n < DMR_HDR_LEN)
    {
        return DMR_E_SHORT;
    }
    uint16_t len = (uint16_t)((buf[3] << 8) | buf[4]);
    if (len == 0 || len > max_len || (parity && len < 3))
    {
        *used = 1;
        return DMR_E_LEN;
    }
    size_t whole = DMR_HDR_LEN + (size_t)len + (len & 1u);
    if (n < whole)
    {
        return DMR_E_SHORT;
    }
    out->type = buf[5];
    out->body = &buf[DMR_HDR_LEN];
    out->body_len = len;
    if (parity)
    {
        if (out->body[len - 2] != DMR_F_PARITY)
        {
            *used = whole;
            return DMR_E_PARITY_ID;
        }
        if (dmr_parity(&buf[3], (size_t)len + 2u) != out->body[len - 1])
        {
            *used = whole;
            return DMR_E_PARITY;
        }
        out->body_len = (uint16_t)(len - 2);
    }
    *used = whole;
    return DMR_OK;
}

int dmr_field_next(const dmr_pkt_t *p, size_t *off, dmr_field_t *f)
{
    if (*off >= p->body_len)
    {
        return 0;
    }
    const dmr_field_info_t *in = dmr_field_info(p->body[*off]);
    if (in == NULL)
    {
        return DMR_E_FIELD;
    }
    size_t left = p->body_len - *off;
    size_t len = in->len == DMR_LEN_VAR ? left : in->len;
    if (len > left)
    {
        return DMR_E_FIELD;
    }
    f->id = in->id;
    f->data = &p->body[*off + 1];
    f->n = (uint16_t)(len - 1);
    *off += len;
    return 1;
}

int dmr_reply_check(const dmr_pkt_t *p, uint8_t sent_id, uint8_t *code, const uint8_t **data, uint16_t *n)
{
    const dmr_field_info_t *in = dmr_field_info(sent_id);
    *code = 0;
    *data = NULL;
    *n = 0;
    if (in != NULL && (in->flags & DMR_FL_QUERY) != 0)
    {
        if (p->body_len >= 1 && p->body[0] == sent_id && (in->resp == DMR_LEN_VAR || p->body_len == in->resp))
        {
            *data = &p->body[1];
            *n = (uint16_t)(p->body_len - 1);
            return DMR_R_OK;
        }
    }
    else if (p->body_len == 2 && p->body[0] == sent_id)
    {
        *code = p->body[1];
        return *code == 0 ? DMR_R_OK : DMR_R_REFUSED;
    }
    if (p->body_len == 2 && p->body[0] == DMR_F_ACK && p->body[1] >= DMR_ACK_TOO_LONG && p->body[1] <= DMR_ACK_FIELD_ERR)
    {
        *code = p->body[1];
        return DMR_R_ERROR;
    }
    return DMR_R_OTHER;
}

uint16_t dmr_reply_ms(uint8_t id)
{
    const dmr_field_info_t *in = dmr_field_info(id);
    return (in != NULL && in->reply_ms != 0) ? in->reply_ms : 40u;
}

void dmr_put_id24(uint8_t out[3], uint32_t id)
{
    out[0] = (uint8_t)(id >> 16);
    out[1] = (uint8_t)(id >> 8);
    out[2] = (uint8_t)id;
}

uint32_t dmr_get_id24(const uint8_t in[3])
{
    return ((uint32_t)in[0] << 16) | ((uint32_t)in[1] << 8) | in[2];
}

bool dmr_put_bcd8(uint8_t out[4], uint32_t id)
{
    if (id > 99999999u)
    {
        return false;
    }
    for (int i = 3; i >= 0; i--)
    {
        uint8_t lo = (uint8_t)(id % 10u);
        id /= 10u;
        uint8_t hi = (uint8_t)(id % 10u);
        id /= 10u;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}
