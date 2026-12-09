/* SPDX-License-Identifier: GPL-3.0-or-later
 * The SCT3258 call state machine: see dmr_call.h. */
#include "dmr_call.h"

#include <string.h>

static bool after(uint32_t now, uint32_t since, uint32_t ms)
{
    return (uint32_t)(now - since) >= ms;
}

uint8_t dmr_slot_byte(uint8_t slot)
{
    return (uint8_t)(slot & 0x03u);
}

static void put_step(dmr_step_t *s, uint8_t ptype, uint8_t id, const uint8_t *data, uint8_t n)
{
    s->ptype = ptype;
    s->id = id;
    s->n = n;
    memset(s->data, 0, sizeof s->data);
    if (n > 0)
    {
        memcpy(s->data, data, n);
    }
}

unsigned dmr_call_steps(const dmr_chan_t *ch, dmr_step_t *out, unsigned max)
{
    if (ch->cc > 15u || (ch->slot != 1u && ch->slot != 2u) || ch->own_id > 0xFFFFFFu || ch->dest_id > 0xFFFFFFu ||
        ch->rx_groups > 15u || (ch->call_start_n != 0u && ch->call_start_n != 3u))
    {
        return 0;
    }
    unsigned need = DMR_Q_STEPS + 7u + ch->rx_groups + (ch->set_vocoder ? 1u : 0u) + (ch->set_gains ? 2u : 0u);
    if (need > max)
    {
        return 0;
    }
    unsigned k = 0;
    uint8_t b[8];
    for (uint8_t q = DMR_F_Q_PRODUCT; q <= DMR_F_Q_CUSTOMER; q++)
    {
        put_step(&out[k++], DMR_PT_CONTROL, q, NULL, 0);
    }
    put_step(&out[k++], DMR_PT_DMR, DMR_F_CALL_OPTION, ch->call_option, 5);
    b[0] = ch->cc;
    put_step(&out[k++], DMR_PT_DMR, DMR_F_CC, b, 1);
    b[0] = dmr_slot_byte(ch->slot);
    put_step(&out[k++], DMR_PT_DMR, DMR_F_CALL_SLOT, b, 1);
    dmr_put_id24(b, ch->own_id);
    put_step(&out[k++], DMR_PT_DMR, DMR_F_OWN_ID, b, 3);
    dmr_put_id24(b, ch->dest_id);
    put_step(&out[k++], DMR_PT_DMR, DMR_F_CALLED_ID, b, 3);
    /* full LC: protect flag and reserved bit 0, the call type, feature id 0 (standard),
     * service options 0 */
    b[0] = ch->private_call ? DMR_FLCO_PRIVATE : DMR_FLCO_GROUP;
    b[1] = 0;
    b[2] = 0;
    put_step(&out[k++], DMR_PT_DMR, DMR_F_FLC, b, 3);
    for (uint8_t g = 0; g < ch->rx_groups; g++)
    {
        if (!dmr_put_bcd8(b, ch->rx_group[g]))
        {
            return 0;
        }
        b[4] = (uint8_t)(g + 1u); /* group number 1-15 */
        put_step(&out[k++], DMR_PT_DMR, DMR_F_GROUP_ID, b, 5);
    }
    if (ch->set_vocoder)
    {
        put_step(&out[k++], DMR_PT_CONTROL, DMR_F_VOCODER_SEL, &ch->vocoder, 1);
    }
    if (ch->set_gains)
    {
        put_step(&out[k++], DMR_PT_CONTROL, DMR_F_MIC_GAIN, ch->mic_gain, 2);
        put_step(&out[k++], DMR_PT_CONTROL, DMR_F_SPK_GAIN, ch->spk_gain, 2);
    }
    put_step(&out[k++], DMR_PT_DMR, DMR_F_CARRIER_READY, &ch->carrier_ready, 1);
    return k;
}

static void fault(dmr_call_t *c, dmr_fault_t x)
{
    c->st = DMR_S_FAULT;
    c->fault = x;
    c->pend = false;
    c->ptt = false;
    c->io.reset(c->io.ctx, true);
}

static void go(dmr_call_t *c, dmr_state_t st, uint32_t now)
{
    c->st = st;
    c->since = now;
}

static bool send(dmr_call_t *c, uint8_t ptype, uint8_t id, const uint8_t *data, size_t n, uint32_t now)
{
    uint8_t pkt[DMR_PKT_MAX];
    int len = dmr_build1(pkt, sizeof pkt, ptype, false, id, data, n);
    if (len <= 0)
    {
        fault(c, DMR_X_BUILD);
        return false;
    }
    if (c->io.write(c->io.ctx, pkt, (size_t)len) != 0)
    {
        fault(c, DMR_X_WRITE);
        return false;
    }
    c->pend = true;
    c->pend_id = id;
    c->pend_at = now;
    c->pend_ms = dmr_reply_ms(id);
    return true;
}

static void send_step(dmr_call_t *c, uint32_t now)
{
    const dmr_step_t *s = &c->steps[c->step];
    (void)send(c, s->ptype, s->id, s->data, s->n, now);
}

static void send_stop(dmr_call_t *c, uint32_t now)
{
    c->ptt = false;
    go(c, DMR_S_TX_STOP, now);
    (void)send(c, DMR_PT_CONTROL, DMR_F_CALL_STOP, NULL, 0, now);
}

bool dmr_call_init(dmr_call_t *c, const dmr_io_t *io, const dmr_times_t *t, const dmr_chan_t *ch)
{
    memset(c, 0, sizeof *c);
    if (io == NULL || io->reset == NULL || io->write == NULL || io->read == NULL || io->now_ms == NULL || t == NULL ||
        ch == NULL)
    {
        return false;
    }
    if (t->reset_hold_ms == 0 || t->reset_wait_ms == 0 || t->boot_ms == 0 || t->rx_idle_ms == 0 || t->hang_ms == 0 ||
        t->tx_max_ms == 0)
    {
        return false;
    }
    c->nsteps = (uint8_t)dmr_call_steps(ch, c->steps, DMR_STEPS_MAX);
    if (c->nsteps == 0)
    {
        return false;
    }
    c->io = *io;
    c->t = *t;
    c->ch = *ch;
    c->st = DMR_S_OFF;
    return true;
}

void dmr_call_start(dmr_call_t *c)
{
    uint32_t now = c->io.now_ms(c->io.ctx);
    c->pend = false;
    c->ptt = false;
    c->fault = DMR_X_NONE;
    c->txerr = DMR_TXE_NONE;
    c->rn = 0;
    memset(&c->rx, 0, sizeof c->rx);
    memset(c->ver_n, 0, sizeof c->ver_n);
    c->io.reset(c->io.ctx, true);
    go(c, DMR_S_RESET, now);
}

bool dmr_call_boot(dmr_call_t *c, const uint8_t *block, size_t n)
{
    if (c->st != DMR_S_NEED_BOOT || block == NULL || n != DMR_BOOT_LEN)
    {
        return false;
    }
    uint32_t now = c->io.now_ms(c->io.ctx);
    if (c->io.write(c->io.ctx, block, n) != 0)
    {
        fault(c, DMR_X_WRITE);
        return false;
    }
    go(c, DMR_S_BOOT, now);
    return true;
}

static void enter_rx(dmr_call_t *c, uint32_t now)
{
    if (c->st == DMR_S_IDLE || c->st == DMR_S_HANG)
    {
        memset(&c->rx, 0, sizeof c->rx);
        go(c, DMR_S_RX, now);
    }
}

static void on_reply(dmr_call_t *c, int r, const uint8_t *data, uint16_t n, uint32_t now)
{
    switch (c->st)
    {
    case DMR_S_CONFIG:
        if (r != DMR_R_OK)
        {
            fault(c, DMR_X_CFG_REFUSED);
            return;
        }
        if (c->pend_id >= DMR_F_Q_PRODUCT && c->pend_id <= DMR_F_Q_CUSTOMER)
        {
            unsigned q = c->pend_id - DMR_F_Q_PRODUCT;
            uint16_t k = n > DMR_VER_LEN ? DMR_VER_LEN : n;
            memcpy(c->ver[q], data, k);
            c->ver_n[q] = (uint8_t)k;
        }
        c->step++;
        if (c->step >= c->nsteps)
        {
            go(c, DMR_S_IDLE, now);
        }
        else
        {
            send_step(c, now);
        }
        return;
    case DMR_S_TX_REQ:
        if (r != DMR_R_OK)
        {
            c->txerr = DMR_TXE_REFUSED;
            send_stop(c, now);
        }
        else if (c->ptt)
        {
            go(c, DMR_S_TX, now);
        }
        else
        {
            send_stop(c, now); /* unkeyed while call start was out */
        }
        return;
    case DMR_S_TX_STOP:
        if (r != DMR_R_OK)
        {
            fault(c, DMR_X_STOP_REFUSED);
        }
        else
        {
            go(c, DMR_S_HANG, now);
        }
        return;
    default:
        return;
    }
}

/* What the chip reports unasked. Whether it sends the caller's ids without a read (with
 * REPORT_FIELD set, for example) is not known: they are taken when they come. */
static void on_report(dmr_call_t *c, const dmr_pkt_t *p, uint32_t now)
{
    size_t off = 0;
    dmr_field_t f;
    int r;
    while ((r = dmr_field_next(p, &off, &f)) == 1)
    {
        switch (f.id)
        {
        case DMR_F_CALL_MATCH:
            enter_rx(c, now);
            if (c->st == DMR_S_RX)
            {
                c->rx.match = f.data[0];
                c->rx.group = (f.data[0] & 0x02u) != 0;
            }
            break;
        case DMR_F_NEW_EVENT:
            if (f.data[0] == DMR_EV_VOICE_SYNC || f.data[0] == DMR_EV_DATA_SYNC)
            {
                enter_rx(c, now);
            }
            else if ((f.data[0] == DMR_EV_SYNC_LOST || f.data[0] == DMR_EV_CARRIER_LOST) && c->st == DMR_S_RX)
            {
                c->rx.last_event = f.data[0];
                go(c, DMR_S_HANG, now);
                break;
            }
            c->rx.last_event = f.data[0];
            break;
        case DMR_F_OWN_ID:
            c->rx.src_id = dmr_get_id24(f.data);
            break;
        case DMR_F_CALLED_ID:
            c->rx.dst_id = dmr_get_id24(f.data);
            break;
        case DMR_F_SLOT_FOUND:
            c->rx.slot_found = f.data[0];
            break;
        case DMR_F_SQ_LEVEL:
            memcpy(c->rx.sq, f.data, sizeof c->rx.sq);
            break;
        default:
            break;
        }
        if (c->st == DMR_S_RX)
        {
            c->since = now; /* the call is still going */
        }
    }
    if (r < 0)
    {
        c->bad_pkts++;
    }
}

static void handle(dmr_call_t *c, const dmr_pkt_t *p, uint32_t now)
{
    if (c->st == DMR_S_BOOT)
    {
        if (p->body_len == 2 && p->body[0] == DMR_F_ACK)
        {
            if (p->body[1] == DMR_ACK_READY)
            {
                c->step = 0;
                go(c, DMR_S_CONFIG, now);
                send_step(c, now);
            }
            else if (p->body[1] == DMR_ACK_OK)
            {
                fault(c, DMR_X_NO_FIRMWARE);
            }
        }
        return;
    }
    if (c->pend)
    {
        uint8_t code;
        const uint8_t *data;
        uint16_t n;
        int r = dmr_reply_check(p, c->pend_id, &code, &data, &n);
        if (r != DMR_R_OTHER)
        {
            c->pend = false;
            on_reply(c, r, data, n, now);
            return;
        }
    }
    on_report(c, p, now);
}

static void timers(dmr_call_t *c, uint32_t now)
{
    if (c->pend && after(now, c->pend_at, c->pend_ms))
    {
        c->pend = false;
        switch (c->st)
        {
        case DMR_S_CONFIG:
            fault(c, DMR_X_CFG_TIMEOUT);
            return;
        case DMR_S_TX_REQ:
            c->txerr = DMR_TXE_TIMEOUT;
            send_stop(c, now);
            return;
        case DMR_S_TX_STOP:
            fault(c, DMR_X_STOP_TIMEOUT);
            return;
        default:
            break;
        }
    }
    switch (c->st)
    {
    case DMR_S_RESET:
        if (after(now, c->since, c->t.reset_hold_ms))
        {
            c->io.reset(c->io.ctx, false);
            go(c, DMR_S_WAIT, now);
        }
        break;
    case DMR_S_WAIT:
        if (after(now, c->since, c->t.reset_wait_ms))
        {
            go(c, DMR_S_NEED_BOOT, now);
        }
        break;
    case DMR_S_BOOT:
        if (after(now, c->since, c->t.boot_ms))
        {
            fault(c, DMR_X_BOOT_TIMEOUT);
        }
        break;
    case DMR_S_RX:
        if (after(now, c->since, c->t.rx_idle_ms))
        {
            go(c, DMR_S_HANG, now);
        }
        break;
    case DMR_S_TX:
        if (after(now, c->since, c->t.tx_max_ms))
        {
            c->txerr = DMR_TXE_TOT;
            send_stop(c, now);
        }
        break;
    case DMR_S_HANG:
        if (after(now, c->since, c->t.hang_ms))
        {
            go(c, DMR_S_IDLE, now);
        }
        break;
    default:
        break;
    }
}

void dmr_call_poll(dmr_call_t *c)
{
    if (c->st == DMR_S_OFF)
    {
        return;
    }
    uint32_t now = c->io.now_ms(c->io.ctx);
    if (c->st == DMR_S_RESET || c->st == DMR_S_WAIT || c->st == DMR_S_NEED_BOOT || c->st == DMR_S_FAULT)
    {
        /* nothing to read: HOBIB is low from reset to the boot block with no data behind it,
         * and a faulted chip is held in reset */
        timers(c, now);
        return;
    }
    if (c->rn < sizeof c->rbuf)
    {
        c->rn += c->io.read(c->io.ctx, &c->rbuf[c->rn], sizeof c->rbuf - c->rn);
    }
    while (c->rn > 0)
    {
        dmr_pkt_t p;
        size_t used;
        int r = dmr_parse(c->rbuf, c->rn, false, DMR_MAX_LEN, &p, &used);
        if (r == DMR_E_SHORT)
        {
            if (c->rn == sizeof c->rbuf)
            {
                c->bad_pkts++;
                c->rn = 0;
            }
            break;
        }
        if (r == DMR_OK)
        {
            handle(c, &p, now);
        }
        else
        {
            c->bad_pkts++;
        }
        memmove(c->rbuf, &c->rbuf[used], c->rn - used);
        c->rn -= used;
        if (c->st == DMR_S_FAULT)
        {
            c->rn = 0;
        }
    }
    timers(c, now);
}

bool dmr_call_ptt(dmr_call_t *c, bool on)
{
    uint32_t now = c->io.now_ms(c->io.ctx);
    if (!on)
    {
        c->ptt = false;
        if (c->st == DMR_S_TX)
        {
            send_stop(c, now);
        }
        return true;
    }
    if (c->st != DMR_S_IDLE && c->st != DMR_S_HANG)
    {
        c->txerr = DMR_TXE_BUSY;
        return false;
    }
    c->txerr = DMR_TXE_NONE;
    c->ptt = true;
    go(c, DMR_S_TX_REQ, now);
    return send(c, DMR_PT_DMR, DMR_F_CALL_START, c->ch.call_start, c->ch.call_start_n, now);
}

void dmr_call_abort(dmr_call_t *c)
{
    c->ptt = false;
    if (c->st == DMR_S_TX_REQ || c->st == DMR_S_TX || c->st == DMR_S_TX_STOP)
    {
        c->pend = false;
        send_stop(c, c->io.now_ms(c->io.ctx));
    }
}

bool dmr_call_set_chan(dmr_call_t *c, const dmr_chan_t *ch)
{
    dmr_step_t steps[DMR_STEPS_MAX];
    unsigned n = dmr_call_steps(ch, steps, DMR_STEPS_MAX);
    if (n == 0 || (c->st != DMR_S_IDLE && c->st != DMR_S_HANG))
    {
        return false;
    }
    memcpy(c->steps, steps, sizeof steps);
    c->nsteps = (uint8_t)n;
    c->ch = *ch;
    c->step = DMR_Q_STEPS; /* the versions don't change */
    uint32_t now = c->io.now_ms(c->io.ctx);
    go(c, DMR_S_CONFIG, now);
    send_step(c, now);
    return true;
}

void dmr_call_off(dmr_call_t *c)
{
    c->pend = false;
    c->ptt = false;
    c->rn = 0;
    c->io.reset(c->io.ctx, true);
    c->st = DMR_S_OFF;
}
