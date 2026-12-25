/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwprog: the writer program's frame dispatch. See fwprog.h. */
#include "fwprog.h"
#include <string.h>

static void send_msg(fwp_t *p, uint8_t link, const struct oproto_msg *m, uint8_t seq)
{
    size_t n = oproto_frame_msg(m, seq, p->out, sizeof p->out);
    if (n && p->send) p->send(p->ctx, link, p->out, n);
}

static void send_error(fwp_t *p, uint8_t link, uint8_t code, uint8_t type, uint8_t seq)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = OP_ERROR;
    m.u.error.code = code;
    m.u.error.about_type = type;
    m.u.error.about_seq = seq;
    send_msg(p, link, &m, seq);
}

static void state_msg(const fwp_t *p, struct oproto_msg *m)
{
    fw_status_t st;
    fw_status(&p->fw, &st);
    memset(m, 0, sizeof *m);
    m->type = OP_UPDATE_STATE;
    m->u.upd_state.state = st.state;
    m->u.upd_state.reason = st.reason;
    m->u.upd_state.next = st.next;
    m->u.upd_state.size = st.size;
    memcpy(m->u.upd_state.sha256, st.sha256, 32);
    m->u.upd_state.erased = st.erased;
    m->u.upd_state.to_erase = st.to_erase;
    m->u.upd_state.held = st.held;
    if (st.state == FW_S_IDLE && p->rescue_wait_ms) {   /* a rescue: the seconds until it starts the radio by itself */
        const uint32_t quiet = p->now_ms - p->offered_ms;
        m->u.upd_state.next = quiet < p->rescue_wait_ms ? (p->rescue_wait_ms - quiet + 999u) / 1000u : 0u;
    }
}

void fwp_push_state(fwp_t *p)
{
    struct oproto_msg m;
    state_msg(p, &m);
    for (uint8_t l = 0; l < 2; l++)
        if (p->hello[l]) send_msg(p, l, &m, 0);
}

void fwp_init(fwp_t *p, const fw_ops_t *ops, const fw_config_t *cfg, uint16_t battery_mv,
              fwp_send_fn send, void *ctx)
{
    memset(p, 0, sizeof *p);
    fw_init(&p->fw, ops, cfg);
    oproto_dec_init(&p->dec[0]);
    oproto_dec_init(&p->dec[1]);
    p->send = send;
    p->ctx = ctx;
    p->battery_mv = battery_mv;
}

int fwp_start(fwp_t *p, uint8_t link, const fw_begin_t *b)
{
    return fw_begin(&p->fw, link, b, p->battery_mv);
}

int fwp_start_stock(fwp_t *p, uint8_t link, const fw_begin_t *b)
{
    p->stock_ok = 1;
    p->stock_erase = b->erase;
    p->stock_size = b->size;
    memcpy(p->stock_sha, b->sha256, 32);
    return fw_begin_stock(&p->fw, link, b, p->battery_mv);
}

int fwp_start_handoff(fwp_t *p, const fw_handoff_t *h)
{
    fw_begin_t b;
    memset(&b, 0, sizeof b);
    b.size = h->image_size;
    memcpy(b.sha256, h->sha256, 32);
    b.model = h->image_model;
    b.variant = h->image_variant;
    b.chunk = h->chunk;
    memcpy(b.first, h->first, 32);
    b.stock = h->stock ? 1u : 0u;
    b.erase = h->stock && h->erase ? 1u : 0u;
    if (!b.stock) return fwp_start(p, h->link, &b);
    return fw_stock_known(&b, h->model) ? fwp_start_stock(p, h->link, &b) : FW_R_IMAGE;
}

void fwp_link_lost(fwp_t *p, uint8_t link)
{
    if (link > 1) return;
    p->hello[link] = 0;
    fw_link_lost(&p->fw, link);
}

const char *fwp_hint(uint8_t state, int line)
{
    if (state == FW_S_FAILED) return line ? "OR USE THE USB STICK" : "TRY AGAIN IN THE APP";
    if (state == FW_S_WAITING && line) return "PICK THE SAME FILE IN IT";
    return line ? "" : NULL;
}

int fwp_done(const fwp_t *p) { return p->fw.state == FW_S_DONE; }

static void on_hello(fwp_t *p, uint8_t link, uint8_t seq)
{
    struct oproto_msg m;
    int r = fw_hello(&p->fw, link);
    memset(&m, 0, sizeof m);
    m.type = OP_HELLO_ACK;
    m.u.hello_ack.major = 1;
    m.u.hello_ack.minor = 5;
    m.u.hello_ack.max_payload = OPROTO_PAYLOAD_MAX;
    m.u.hello_ack.model = p->fw.cfg.model;
    m.u.hello_ack.variant = p->fw.cfg.variant;
    m.u.hello_ack.caps = OPROTO_CAP_UPDATE | OPROTO_CAP_UPD11;
    m.u.hello_ack.access = r == 0 ? OPA_CONTROL : OPA_LISTEN;
    m.u.hello_ack.name_len = (uint8_t)(sizeof FWP_RELEASE - 1);
    m.u.hello_ack.name = (const uint8_t *)FWP_RELEASE;
    send_msg(p, link, &m, seq);
    p->hello[link] = 1;
    state_msg(p, &m);
    send_msg(p, link, &m, seq);
}

static void on_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *pl, uint16_t len)
{
    fwp_t *p = ((fwp_t **)ctx)[0];
    uint8_t link = (uint8_t)(uintptr_t)((void **)ctx)[1];
    struct oproto_msg m, r;
    fw_ack_t ack;
    int rc;

    rc = oproto_msg_decode(type, pl, len, &m);
    if (rc != OPE_OK) {
        send_error(p, link, (uint8_t)rc, type, seq);      /* a payload that doesn't parse */
        return;
    }
    p->seq[link] = seq;
    memset(&r, 0, sizeof r);
    if (p->rescue && link == FW_LINK_BT && (type == OP_UPDATE_BEGIN || type == OP_FLASH_READ)) {
        send_error(p, link, OPE_BUSY, type, seq);         /* no confirm in a rescue: writing takes the cable */
        return;
    }
    switch (type) {
    case OP_HELLO:
        on_hello(p, link, seq);
        return;
    case OP_PING:
        r = m;
        r.type = OP_PONG;
        r.u.ping.counts = 0;
        send_msg(p, link, &r, seq);
        return;
    case OP_BYE:
        fwp_link_lost(p, link);
        return;
    case OP_RESTART:
        if (!p->rescue || p->fw.state != FW_S_IDLE) break;
        r.type = OP_RESTART;
        r.u.restart.how = OPROTO_RESTART_UNSAVED;         /* the writer holds no settings to save */
        send_msg(p, link, &r, seq);
        p->restart = 1;
        return;
    case OP_UPDATE_BEGIN: {
        fw_begin_t b;
        const uint16_t mv = p->supply ? p->supply(p->ctx) : 0u;   /* a file begun again long after the hand-off's reading */
        if (mv) p->battery_mv = mv;
        b.size = m.u.upd_begin.size;
        memcpy(b.sha256, m.u.upd_begin.sha256, 32);
        b.model = m.u.upd_begin.model;
        b.variant = m.u.upd_begin.variant;
        b.chunk = m.u.upd_begin.chunk;
        memcpy(b.first, m.u.upd_begin.first, 32);
        b.stock = (m.u.upd_begin.flags & OPROTO_UPD_FLAG_STOCK) ? 1u : 0u;
        b.erase = b.stock ? p->stock_erase : 0u;   /* what the radio's yes was given for, whatever the link says now */
        if (!b.stock) rc = fw_stock_listed(&b) ? FW_R_STOCK : fw_begin(&p->fw, link, &b, p->battery_mv);
        else if (p->stock_ok && b.size == p->stock_size && !memcmp(b.sha256, p->stock_sha, 32))
            rc = fw_begin_stock(&p->fw, link, &b, p->battery_mv);   /* the checked file again: a cut write taken again */
        else rc = FW_R_IMAGE;   /* a stock file the running firmware didn't check: nobody said yes to it on the radio */
        if (rc == FW_BUSY) break;
        p->offered_ms = p->now_ms;
        state_msg(p, &r);
        if (rc > 0) { r.u.upd_state.state = FW_S_REFUSED; r.u.upd_state.reason = (uint8_t)rc; }
        send_msg(p, link, &r, seq);
        return;
    }
    case OP_UPDATE_CHUNK:
        rc = fw_chunk(&p->fw, link, m.u.upd_chunk.offset, m.u.upd_chunk.crc, m.u.upd_chunk.data,
                      m.u.upd_chunk.len, &ack);
        if (rc == FW_BUSY) break;
        r.type = OP_UPDATE_ACK;
        r.u.upd_ack.next = ack.next;
        r.u.upd_ack.status = ack.status;
        send_msg(p, link, &r, seq);
        return;
    case OP_UPDATE_END:
        rc = fw_end(&p->fw, link);
        if (rc == FW_BUSY) break;
        state_msg(p, &r);
        send_msg(p, link, &r, seq);
        return;
    case OP_FLASH_READ: {
        static uint8_t buf[OPROTO_UPD_READ_MAX];
        uint32_t n = m.u.flash_read.len;
        if (n > sizeof buf || fw_read(&p->fw, m.u.flash_read.offset, buf, n) != 0) {
            send_error(p, link, OPE_BAD_VALUE, type, seq);
            return;
        }
        r.type = OP_FLASH_DATA;
        r.u.flash_data.offset = m.u.flash_read.offset;
        r.u.flash_data.len = (uint16_t)n;
        r.u.flash_data.data = buf;
        send_msg(p, link, &r, seq);
        return;
    }
    case OP_UPDATE_GET: {
        uint8_t h[32];
        state_msg(p, &r);
        if (m.u.upd_get.has_size) {
            if (fw_hash(&p->fw, m.u.upd_get.size, h) != 0) { send_error(p, link, OPE_BAD_VALUE, type, seq); return; }
            memcpy(r.u.upd_state.sha256, h, 32);
            r.u.upd_state.size = m.u.upd_get.size;
        }
        send_msg(p, link, &r, seq);
        return;
    }
    default:
        break;
    }
    send_error(p, link, OPE_BUSY, type, seq);           /* busy: the writer answers nothing else */
}

void fwp_rx(fwp_t *p, uint8_t link, const uint8_t *data, size_t n, uint32_t now_ms)
{
    void *ctx[2] = { p, (void *)(uintptr_t)link };
    if (link > 1) return;
    p->now_ms = now_ms;
    for (size_t i = 0; i < n; i++)
        oproto_dec_feed(&p->dec[link], data[i], now_ms, on_frame, ctx);
}
