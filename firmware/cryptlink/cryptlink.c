/* cryptlink: see cryptlink.h. */
#include <stdio.h>
#include <string.h>
#include "cryptlink.h"
#include "ax25.h"
#ifdef PMR171_DEV_PEEK
#include "devpeek.h"
#endif

#define CL_EPOCH_MS 1767225600000ull   /* HOP_EPOCH_MS: 2026-01-01 00:00 UTC */

void cryptlink_init(struct cryptlink *c, const struct rng_port *rng)
{
    memset(c, 0, sizeof *c);
    c->tx.rng = *rng;
    c->cfg.slot = CRYPTLINK_SLOT_DEFAULT;
    c->cfg.own = CRYPTLINK_OWN_DEFAULT;
    cryptdata_rx_init(&c->rx, c->cfg.own, 0);
}

void cryptlink_config(struct cryptlink *c, const struct cryptlink_cfg *cfg)
{
    c->cfg = *cfg;
    if (c->cfg.slot < 1u || c->cfg.slot > KEYSLOT_COUNT) c->cfg.slot = CRYPTLINK_SLOT_DEFAULT;
    if (c->cfg.own == 0u) c->cfg.own = CRYPTLINK_OWN_DEFAULT;
    c->rx.own_id = c->cfg.own;
    c->rx.sealed_only = c->cfg.on && c->cfg.sealed_only ? 1u : 0u;   /* Crypt off: all clear */
}

int cryptlink_keys_reload(struct cryptlink *c, const struct keyslot_io *io)
{
    cryptdata_keys_wipe(&c->keys);
    return cryptdata_keys_load(&c->keys, io);
}

uint32_t cryptlink_minutes(uint64_t utc_ms)
{
    if (utc_ms < CL_EPOCH_MS) return 0;
    const uint64_t m = (utc_ms - CL_EPOCH_MS) / 60000u;
    return m == 0u ? 1u : m > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)m;
}

uint64_t cryptlink_unix_ms(unsigned y, unsigned mo, unsigned d, unsigned h, unsigned mi, unsigned s)
{
    if (y < 1970u || mo < 1u || mo > 12u || d < 1u || d > 31u || h > 23u || mi > 59u || s > 59u) return 0;
    const unsigned yy = mo <= 2u ? y - 1u : y;              /* days from civil (Hinnant) */
    const unsigned era = yy / 400u, yoe = yy - era * 400u;
    const unsigned doy = (153u * (mo > 2u ? mo - 3u : mo + 9u) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    const uint64_t days = (uint64_t)era * 146097u + doe - 719468u;
    return ((days * 24u + h) * 60u + mi) * 60000u + s * 1000u;
}

void cryptlink_clock(struct cryptlink *c, int trusted, uint64_t utc_ms)
{
    const uint32_t m = trusted ? cryptlink_minutes(utc_ms) : 0u;
    c->tx.now_min = m;
    c->rx.now_min = m;
}

uint16_t cryptlink_key_id(const struct cryptlink *c)
{
    const struct cryptdata_key *k = &c->keys.k[keyslot_index(c->cfg.slot)];   /* cfg.slot held to 1-4 */
    return k->present ? k->id : 0u;
}

static int refuse(struct cryptlink *c, int cd)
{
    c->refused++;
    c->last_err = cd;
    return cd == CD_ERR_KEY ? CL_REFUSED_KEY : cd == CD_ERR_RNG ? CL_REFUSED_RNG
         : cd == CD_ERR_LEN ? CL_REFUSED_LEN : CL_REFUSED_FRAME;
}

int cryptlink_send(struct cryptlink *c, const uint8_t *f, size_t n, uint8_t *out, size_t max)
{
    static struct ax25_frame d;   /* one sender at a time: the main loop */
    static uint8_t pt[AX25_INFO_MAX];
#ifdef PMR171_DEV_PEEK
    DPK_NO(d); DPK_NO(pt);
#endif
    if (!c->cfg.on) {
        if (n > max) return refuse(c, CD_ERR_LEN);
        if (out != f) memcpy(out, f, n);
        return (int)n;
    }
    if (!ax25_decode(f, n, &d)) return refuse(c, CD_ERR_ARG);
    const struct cryptdata_key *k = &c->keys.k[keyslot_index(c->cfg.slot)];
    if (!k->present) return refuse(c, CD_ERR_KEY);
    const size_t len = d.info_len;
    memcpy(pt, d.info, len);
    int r;
    if (d.dest.call[0] == 'A' && d.dest.call[1] == 'P') {   /* an APRS tocall: APRS-style, digipeaters carry it */
        char call[12], path[96];
        size_t j = 0;
        (void)ax25_addr_format(&d.src, call, sizeof call);
        (void)ax25_path_format(&d, path, sizeof path);
        for (size_t i = 0; path[i]; i++) if (path[i] != '*') path[j++] = path[i];   /* repeated marks */
        path[j] = 0;
        r = cryptdata_aprs_seal(&d, call, j ? path : NULL, &c->tx, k, c->cfg.own, c->cfg.target, pt, len);
    } else {
        r = cryptdata_ax25_seal(&d, &c->tx, k, c->cfg.own, c->cfg.target, pt, len);
    }
    memset(pt, 0, sizeof pt);
    if (r < 0) return refuse(c, r);
    const size_t m = ax25_encode(&d, out, max);
    if (m == 0u) return refuse(c, CD_ERR_LEN);
    return (int)m;
}

int cryptlink_recv(struct cryptlink *c, const uint8_t *f, size_t n, uint8_t *out, size_t max,
                   size_t *outn, uint8_t *kind)
{
    static struct ax25_frame d;
    static struct cryptdata_out o;
#ifdef PMR171_DEV_PEEK
    DPK_NO(d); DPK_NO(o);
#endif
    *outn = 0;
    *kind = CD_RX_NONE;
    if (!ax25_decode(f, n, &d)) {                 /* not ours to judge: as heard, unless sealed only */
        *kind = c->rx.sealed_only ? CD_RX_CLEAR_DROPPED : CD_RX_CLEAR;
        if (c->rx.sealed_only || n > max) return CL_RX_DROP;
        memcpy(out, f, n);
        *outn = n;
        return CL_RX_PASS;
    }
    const int k = cryptdata_ax25_open(&c->rx, &c->keys, &d, &o);
    *kind = (uint8_t)k;
    int pass = 0;
    /* sealed only: a key not held too, as ordinary text can look like a sealed frame's header (sec-fixes-2) */
    if (k == CD_RX_CLEAR || (k == CD_RX_UNKNOWN && !c->rx.sealed_only)) {
        if (n <= max) { memcpy(out, f, n); *outn = n; pass = 1; }
    } else if (k == CD_RX_SEALED && o.for_us) {
        memcpy(d.info, o.pt, o.len);
        d.info_len = o.len;
        *outn = ax25_encode(&d, out, max);
        pass = *outn != 0u;
    }
    if (!pass && !c->cfg.on && n <= max) { memcpy(out, f, n); *outn = n; pass = 1; }   /* Crypt off: as heard, as master */
    memset(&o, 0, sizeof o);
    memset(d.info, 0, sizeof d.info);
    return pass ? CL_RX_PASS : CL_RX_DROP;
}

void cryptlink_words(const struct cryptlink_state *s, char *lock, size_t nl, char *rx, size_t nr)
{
    if (nl) { if (s->on) { snprintf(lock, nl, "Crypt %04X", (unsigned)s->id); } else { lock[0] = 0; } }
    if (!nr) { return; }
    char last[24];
    switch (s->last) {
    case 1: snprintf(last, sizeof last, "clear"); break;
    case 2: snprintf(last, sizeof last, "sealed %04X, OWN %u", (unsigned)s->last_id, (unsigned)s->last_own); break;
    case 3: snprintf(last, sizeof last, "key %04X not held", (unsigned)s->last_id); break;
    case 4: snprintf(last, sizeof last, "failed tag"); break;
    case 5: snprintf(last, sizeof last, "replay dropped"); break;
    case 6: snprintf(last, sizeof last, "clear dropped"); break;
    default: last[0] = 0; break;
    }
    if (s->bad_tags) {
        snprintf(rx, nr, "%s%s%lu failed tag%s", last, last[0] ? ", " : "", (unsigned long)s->bad_tags, s->bad_tags == 1u ? "" : "s");
    } else {
        snprintf(rx, nr, "%s", last);
    }
}

void cryptlink_state(const struct cryptlink *c, struct cryptlink_state *s)
{
    s->on = c->cfg.on;
    s->slot = c->cfg.slot;
    s->id = cryptlink_key_id(c);
    s->last = c->rx.last;
    s->last_id = c->rx.last_id;
    s->last_own = c->rx.last_own;
    s->bad_tags = c->rx.bad_tags;
    s->replays = c->rx.replays;
}
