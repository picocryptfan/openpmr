/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the broadcast FM receiver (see fmchip.h).
 */
#include "fmchip.h"

/* PMR-171 (model 6): exp 0 bit 14 low and bit 10 high (radio-trace § 2); the source
 * bit on exp 5 is 13, or 9 on variant A 2 and 3. TBR-119 and Q900: not known yet, so
 * no rows, and FM stays closed on them. */
const fmchip_audio_t fmchip_audio[FMCHIP_AUDIO_ROWS] = {
    { 6, 1, { 0, 14, 0 }, { 5, 13, 1 }, { 0, 10, 1 } },
    { 6, 2, { 0, 14, 0 }, { 5, 9, 1 },  { 0, 10, 1 } },
    { 6, 3, { 0, 14, 0 }, { 5, 9, 1 },  { 0, 10, 1 } },
};

const fmchip_audio_t *fmchip_audio_for(uint8_t model, uint8_t variant_a)
{
    for (unsigned i = 0; i < FMCHIP_AUDIO_ROWS; i++)
        if (fmchip_audio[i].model == model && fmchip_audio[i].variant_a == variant_a)
            return &fmchip_audio[i];
    return NULL;
}

uint16_t fmchip_clamp(uint16_t f)
{
    if (f < FMCHIP_F_MIN) f = FMCHIP_F_MIN;
    if (f > FMCHIP_F_MAX) f = FMCHIP_F_MAX;
    const uint16_t ch = (uint16_t)((f - FMCHIP_F_BASE + FMCHIP_F_STEP / 2u) / FMCHIP_F_STEP);
    return (uint16_t)(FMCHIP_F_BASE + ch * FMCHIP_F_STEP);
}

uint16_t fmchip_step(uint16_t f, int up)
{
    f = fmchip_clamp(f);
    if (up) return f >= FMCHIP_F_MAX ? FMCHIP_F_MIN : (uint16_t)(f + FMCHIP_F_STEP);
    return f <= FMCHIP_F_MIN ? FMCHIP_F_MAX : (uint16_t)(f - FMCHIP_F_STEP);
}

static int ok_io(fmchip_t *fm, int r)
{
    if (r == 0) { fm->io_fails = 0; return 1; }
    if (++fm->io_fails >= FMCHIP_MAX_IO) fm->state = FMCHIP_FAULT;
    return 0;
}

static int wr(fmchip_t *fm, uint8_t reg, uint16_t v)
{
    const uint8_t b[3] = { reg, (uint8_t)(v >> 8), (uint8_t)v };
    if (!ok_io(fm, fm->bus.write(fm->bus.ctx, FMCHIP_ADDR7, b, 3))) return 0;
    if (reg >= FMCHIP_R_CTRL && reg <= FMCHIP_R_R5) fm->reg[reg - FMCHIP_R_CTRL] = v;
    return 1;
}

static int rd(fmchip_t *fm, uint8_t reg, uint16_t *v)
{
    uint8_t b[2] = { 0, 0 };
    if (!ok_io(fm, fm->bus.read(fm->bus.ctx, FMCHIP_ADDR7, &reg, 1, b, 2))) return 0;
    *v = (uint16_t)(b[0] << 8 | b[1]);
    return 1;
}

static uint16_t chan_word(uint16_t f)
{
    return (uint16_t)(((fmchip_clamp(f) - FMCHIP_F_BASE) / FMCHIP_F_STEP) << FMCHIP_CHAN_SHIFT);
}

void fmchip_init(fmchip_t *fm, const fmchip_bus_t *bus)
{
    *fm = (fmchip_t){ 0 };
    if (bus) fm->bus = *bus;
    fm->freq = FMCHIP_F_DEFAULT;
    fm->volume = FMCHIP_VOL_DEFAULT;
}

int fmchip_on(const fmchip_t *fm)
{
    return fm && fm->state != FMCHIP_OFF && fm->state != FMCHIP_FAULT && fm->state != FMCHIP_STOPPING;
}

fmchip_status_t fmchip_start(fmchip_t *fm, uint32_t now, uint16_t freq, uint8_t volume)
{
    uint16_t id = 0;
    if (!fm || !fm->bus.write || !fm->bus.read) return FMCHIP_BADARG;
    if (fmchip_on(fm)) return FMCHIP_OK;
    fm->state = FMCHIP_OFF;
    fm->io_fails = 0;
    fm->event = FMCHIP_EV_NONE;
    fm->freq = fmchip_clamp(freq);
    fm->volume = volume > FMCHIP_VOL_MAX ? FMCHIP_VOL_MAX : volume;
    if (!rd(fm, FMCHIP_R_ID, &id)) return FMCHIP_IO;
    fm->chip_id = id;
    if ((id >> 8) != FMCHIP_ID_HIGH) return FMCHIP_UNKNOWN_ID;
    if (!wr(fm, FMCHIP_R_CTRL, FMCHIP_SOFT_RESET)) return FMCHIP_IO;
    fm->state = FMCHIP_RESET;
    fm->due = now + FMCHIP_RESET_MS;
    return FMCHIP_OK;
}

static void begin_tune(fmchip_t *fm, uint32_t now)
{
    if (!wr(fm, FMCHIP_R_CHAN, (uint16_t)(chan_word(fm->freq) | FMCHIP_TUNE))) return; /* retried next tick */
    fm->state = FMCHIP_TUNING;
    fm->t0 = now;
    fm->due = now + FMCHIP_POLL_MS;
}

static void seek_end(fmchip_t *fm, uint32_t now, uint16_t status)
{
    if (!wr(fm, FMCHIP_R_CTRL, (uint16_t)(fm->reg[0] & ~(FMCHIP_SEEK | FMCHIP_SEEKUP)))) return;
    const uint16_t f = (uint16_t)(FMCHIP_F_BASE + (status & FMCHIP_READCHAN) * FMCHIP_F_STEP);
    if ((status & (FMCHIP_STC | FMCHIP_SF)) == FMCHIP_STC && f >= FMCHIP_F_MIN && f <= FMCHIP_F_MAX) {
        fm->freq = f;
        fm->reg[1] = chan_word(f);
        fm->state = FMCHIP_READY;
        fm->event = FMCHIP_EV_SEEK_FOUND;
        fm->due = now + FMCHIP_STATUS_MS;
        return;
    }
    fm->freq = fm->seek_from; /* back where the seek began */
    fm->seek_failed_pending = 1;
    fm->state = FMCHIP_WARMUP; /* the retune; the tick retries it if this write fails */
    fm->due = now;
    begin_tune(fm, now);
}

void fmchip_tick(fmchip_t *fm, uint32_t now)
{
    uint16_t s = 0, r = 0;
    if (fm && fm->state == FMCHIP_STOPPING) {
        if (wr(fm, FMCHIP_R_CTRL, 0) && fm->state == FMCHIP_STOPPING)
            fm->state = FMCHIP_OFF; /* a 20th failure in a row leaves it FAULT */
        return;
    }
    if (!fmchip_on(fm) || (int32_t)(now - fm->due) < 0) return;
    switch (fm->state) {
    case FMCHIP_RESET:
        if (wr(fm, FMCHIP_R_CTRL, FMCHIP_CTRL_ON) && wr(fm, FMCHIP_R_R4, FMCHIP_R4_START)
                && wr(fm, FMCHIP_R_R5, (uint16_t)(FMCHIP_R5_START | fm->volume))) {
            fm->state = FMCHIP_WARMUP;
            fm->due = now + FMCHIP_WARMUP_MS;
        }
        break;
    case FMCHIP_WARMUP:
        begin_tune(fm, now);
        break;
    case FMCHIP_TUNING:
        if (!rd(fm, FMCHIP_R_STATUS, &s)) break;
        if (s & FMCHIP_STC || now - fm->t0 >= FMCHIP_TUNE_MS) {
            fm->reg[1] = chan_word(fm->freq); /* the chip clears TUNE itself */
            fm->state = FMCHIP_READY;
            fm->event = fm->seek_failed_pending ? FMCHIP_EV_SEEK_FAILED
                      : (s & FMCHIP_STC) ? FMCHIP_EV_TUNED : FMCHIP_EV_TIMEOUT;
            fm->seek_failed_pending = 0;
            fm->due = now + FMCHIP_STATUS_MS;
        } else {
            fm->due = now + FMCHIP_POLL_MS;
        }
        break;
    case FMCHIP_SEEKING:
        if (!rd(fm, FMCHIP_R_STATUS, &s)) break;
        if (s & FMCHIP_STC) seek_end(fm, now, s);
        else if (now - fm->t0 >= FMCHIP_SEEK_MS) seek_end(fm, now, FMCHIP_SF);
        else fm->due = now + FMCHIP_POLL_MS;
        break;
    case FMCHIP_READY:
        if (rd(fm, FMCHIP_R_STATUS, &s) && rd(fm, FMCHIP_R_RSSI, &r)) {
            fm->stereo = (s & FMCHIP_ST) != 0;
            fm->rssi = (uint8_t)(r >> 9);
        }
        fm->due = now + FMCHIP_STATUS_MS;
        break;
    default:
        break;
    }
}

fmchip_status_t fmchip_tune(fmchip_t *fm, uint32_t now, uint16_t freq)
{
    if (!fm) return FMCHIP_BADARG;
    if (!fmchip_on(fm)) return FMCHIP_NOT_READY;
    fm->freq = fmchip_clamp(freq);
    if (fm->state == FMCHIP_RESET || fm->state == FMCHIP_WARMUP) return FMCHIP_OK; /* tuned at the end of the start-up */
    if (fm->state == FMCHIP_SEEKING
            && !wr(fm, FMCHIP_R_CTRL, (uint16_t)(fm->reg[0] & ~(FMCHIP_SEEK | FMCHIP_SEEKUP))))
        return FMCHIP_IO;
    fm->seek_failed_pending = 0;
    const uint8_t was = fm->state;
    begin_tune(fm, now);
    if (fm->state != FMCHIP_TUNING) { fm->state = was == FMCHIP_SEEKING ? FMCHIP_READY : was; return FMCHIP_IO; }
    return FMCHIP_OK;
}

fmchip_status_t fmchip_seek(fmchip_t *fm, uint32_t now, int up)
{
    if (!fm) return FMCHIP_BADARG;
    if (fm->state != FMCHIP_READY) return FMCHIP_NOT_READY;
    const uint16_t v = (uint16_t)((fm->reg[0] & ~(FMCHIP_SEEKUP | FMCHIP_SKMODE)) | FMCHIP_SEEK
                                  | (up ? FMCHIP_SEEKUP : 0u));
    if (!wr(fm, FMCHIP_R_CTRL, v)) return FMCHIP_IO;
    fm->seek_from = fm->freq;
    fm->state = FMCHIP_SEEKING;
    fm->t0 = now;
    fm->due = now + FMCHIP_POLL_MS;
    return FMCHIP_OK;
}

fmchip_status_t fmchip_volume(fmchip_t *fm, uint8_t volume)
{
    if (!fm) return FMCHIP_BADARG;
    fm->volume = volume > FMCHIP_VOL_MAX ? FMCHIP_VOL_MAX : volume;
    if (!fmchip_on(fm) || fm->state == FMCHIP_RESET) return FMCHIP_OK; /* written at enable */
    return wr(fm, FMCHIP_R_R5, (uint16_t)((fm->reg[3] & ~0x000Fu) | fm->volume)) ? FMCHIP_OK : FMCHIP_IO;
}

fmchip_status_t fmchip_stop(fmchip_t *fm)
{
    if (!fm) return FMCHIP_BADARG;
    if (fm->state == FMCHIP_OFF) return FMCHIP_OK;
    fm->event = FMCHIP_EV_NONE;
    fm->stereo = fm->rssi = 0;
    if (fm->state == FMCHIP_FAULT) { fm->state = FMCHIP_OFF; return FMCHIP_IO; } /* the bus is given up: nothing sent */
    fm->state = FMCHIP_STOPPING;
    if (!wr(fm, FMCHIP_R_CTRL, 0)) return FMCHIP_IO; /* the tick retries */
    fm->state = FMCHIP_OFF;
    return FMCHIP_OK;
}

fmchip_event_t fmchip_take_event(fmchip_t *fm)
{
    if (!fm) return FMCHIP_EV_NONE;
    const fmchip_event_t e = (fmchip_event_t)fm->event;
    fm->event = FMCHIP_EV_NONE;
    return e;
}

static const fmchip_line_t *rline(const fmchip_audio_t *row, unsigned i)
{
    return i == 0 ? &row->rx_audio : i == 1 ? &row->source : &row->fm_audio;
}
static int put_line(expander_t *ex, const fmchip_line_t *l, int level)
{
    const uint16_t m = (uint16_t)(1u << l->bit);
    return expander_fm_set(ex, l->exp, m, level ? m : 0u) == EXP_OK;
}

int fmchip_route_open(fmchip_route_t *r, expander_t *ex, const fmchip_audio_t *row)
{
    if (!r || !ex || !row) return -1;
    r->row = row;
    for (unsigned i = 0; i < 3; i++)
        r->before[i] = (uint8_t)(expander_output(ex, rline(row, i)->exp) >> rline(row, i)->bit & 1u);
    r->held = 1;
    if (expander_fm_audio(ex, 1) != EXP_OK) return -1;
    for (unsigned i = 0; i < 3; i++)
        if (!put_line(ex, rline(row, i), rline(row, i)->open_level)) return -1;
    return 0;
}

int fmchip_route_close(fmchip_route_t *r, expander_t *ex)
{
    if (!r || !ex || !r->held || !r->row) return 1;
    int ok = 1;
    for (unsigned i = 3; i-- > 0;)
        ok &= put_line(ex, rline(r->row, i), r->before[i]);
    if (!ok || expander_fm_audio(ex, 0) != EXP_OK) return 0;
    r->held = 0;
    return 1;
}

/* One close of k: 1 done. A failure counts, and the count's cap marks k stuck. */
static int share_close1(fmchip_share_t *s, unsigned k)
{
    const uint8_t bit = (uint8_t)(1u << k);
    if (s->ops->close(s->ops->u, k)) {
        s->owed &= (uint8_t)~bit;
        s->stuck &= (uint8_t)~bit;
        s->tries[k] = 0;
        return 1;
    }
    s->owed |= bit;
    if (s->tries[k] < FMCHIP_CLOSE_TRIES) s->tries[k]++;
    if (s->tries[k] >= FMCHIP_CLOSE_TRIES) s->stuck |= bit;
    return 0;
}

/* The user's close or open: a stuck source gets a fresh count. */
static void share_unstick(fmchip_share_t *s, unsigned k)
{
    s->stuck &= (uint8_t)~(1u << k);
    s->tries[k] = 0;
}

static int share_step(fmchip_share_t *s)
{
    const fmchip_share_ops_t *o = s->ops;
    int waiting = 0;
    for (unsigned k = FMCHIP_SRC_FM; k < FMCHIP_SRCS; k++) {
        const uint8_t bit = (uint8_t)(1u << k);
        if (k == s->want || !(o->is_open(o->u, k) || (s->owed & bit))) continue;
        if (!(s->stuck & bit) && share_close1(s, k)) continue;
        waiting = 1;
        if (s->stuck & bit) { /* never opens over a close given up */
            s->want = FMCHIP_SRC_NONE;
            return FMCHIP_SHARE_FAILED;
        }
    }
    if (waiting) return FMCHIP_SHARE_PENDING;
    const unsigned w = s->want;
    s->want = FMCHIP_SRC_NONE;
    return o->open(o->u, w) == 0 ? FMCHIP_SHARE_OPEN : FMCHIP_SHARE_FAILED;
}

int fmchip_share_open(fmchip_share_t *s, unsigned src)
{
    if (!s || !s->ops || src == FMCHIP_SRC_NONE || src >= FMCHIP_SRCS) return FMCHIP_SHARE_FAILED;
    s->want = (uint8_t)src;
    for (unsigned k = FMCHIP_SRC_FM; k < FMCHIP_SRCS; k++) share_unstick(s, k);
    return share_step(s);
}

void fmchip_share_close(fmchip_share_t *s, unsigned src)
{
    if (!s || !s->ops || src == FMCHIP_SRC_NONE || src >= FMCHIP_SRCS) return;
    if (s->want == src) s->want = FMCHIP_SRC_NONE;
    share_unstick(s, src);
    (void)share_close1(s, src);
}

void fmchip_share_poll(fmchip_share_t *s)
{
    if (!s || !s->ops) return;
    for (unsigned k = FMCHIP_SRC_FM; k < FMCHIP_SRCS; k++)
        if ((s->owed & (1u << k)) && !(s->stuck & (1u << k))) (void)share_close1(s, k);
    if (s->want) (void)share_step(s);
}

int fmchip_share_stuck(const fmchip_share_t *s, unsigned src)
{
    return s && src < FMCHIP_SRCS && (s->stuck & (1u << src)) != 0;
}
