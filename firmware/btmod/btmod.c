/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Bluetooth module on USART1 (btmod.h). */
#include "btmod.h"
#include <stdio.h>
#include <string.h>

/* ---- the per-model table --------------------------------------------------- */
/* Names: the stock's "<model>-BT" from its model string table (uart-trace).
 * Route: check 4 of bt-modes (30 Nov 2026, PMR-171 only): opening MUSIC set
 * expander 0 bit 8 and cleared bit 14 (word 0x24000B20 bits 24 and 30), and
 * cleared expander 2 bits 11 and 12 (0x24000B28 bits 27 and 28).  The other
 * models' route is not read yet: no route, so MUSIC is refused there. */
#define NOROUTE { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, 0, 0
static const bt_model_t rows[] = {
    { 6, BT_MODEL_ANY, "PMR-171-BT", 1, 'B', 7, 'B', 6, 115200u,
      { { 0, 0x4100u, 0x0100u, 0x4000u }, { 2, 0x1800u, 0x0000u, 0x1800u } }, 0x64u, 6 },
    { 0, BT_MODEL_ANY, "Q900-BT",    1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 1, BT_MODEL_ANY, "AILUNCE-BT", 1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 2, BT_MODEL_ANY, "QR20-BT",    1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 3, BT_MODEL_ANY, "TBR-119-BT", 1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 4, BT_MODEL_ANY, "PMR-119-BT", 1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 5, BT_MODEL_ANY, "SJR-188-BT", 1, 'B', 7, 'B', 6, 115200u, NOROUTE },
    { 7, BT_MODEL_ANY, "MX-1000-BT", 1, 'B', 7, 'B', 6, 115200u, NOROUTE },
};

const bt_model_t *bt_model_for(uint8_t model, uint8_t a)
{
    const uint8_t wm[3] = { model, model, BT_MODEL_ANY };
    const uint8_t wa[3] = { a, BT_MODEL_ANY, BT_MODEL_ANY };
    for (int pass = 0; pass < 3; pass++)
        for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++)
            if (rows[i].model == wm[pass] && rows[i].a == wa[pass])
                return &rows[i];
    return NULL;
}

/* ---- each family's set-up, in the stock's order ---------------------------- */
enum { ARG_NONE, ARG_NAME, ARG_VOL, ARG_MIC };
enum { K_Q, K_W };
typedef struct {
    uint8_t kind, skip;     /* a query that finds its value skips the next skip */
    const char *cmd;
    uint8_t arg;            /* appended to cmd                                  */
    const char *want;       /* a query's value (NULL: the name)                 */
} step_t;

static const step_t setup_a[] = {
    { K_Q, 1, "AT+TD", ARG_NONE, NULL }, { K_W, 0, "AT+BD", ARG_NAME, NULL },
    { K_Q, 1, "AT+TM", ARG_NONE, NULL }, { K_W, 0, "AT+BM", ARG_NAME, NULL },
    { K_W, 0, "AT+CA", ARG_VOL, NULL },  { K_W, 0, "AT+BG0", ARG_NONE, NULL },
    { K_Q, 1, "AT+T6", ARG_NONE, "FFF0" }, { K_W, 0, "AT+UUFFF0", ARG_NONE, NULL },
    { K_Q, 1, "AT+T7", ARG_NONE, "FFF1" }, { K_W, 0, "AT+U1FFF1", ARG_NONE, NULL },
    { K_Q, 1, "AT+T8", ARG_NONE, "FFF2" }, { K_W, 0, "AT+U2FFF2", ARG_NONE, NULL },
};
static const step_t setup_b[] = {
    { K_Q, 2, "AT+NAMA", ARG_NONE, NULL }, { K_W, 0, "AT+NAME", ARG_NAME, NULL },
    { K_W, 0, "AT+NAMA", ARG_NAME, NULL }, { K_W, 0, "AT+CALEN1", ARG_NONE, NULL },
    { K_W, 0, "AT+VOLUME", ARG_VOL, NULL }, { K_W, 0, "AT+SING", ARG_NONE, NULL },
    { K_W, 0, "AT+MICVL", ARG_MIC, NULL },  { K_W, 0, "AT+RST", ARG_NONE, NULL },
};

/* Per family: the volume command (A: AT+CA 0-30, the setting x 2), the mic
 * command (none known on A), and MUSIC's stop command.  The stock sends no
 * pause or disconnect (its set-up strings, uart-trace), so both are the public
 * command sets' names: guesses until a device run. */
static const char *const vol_cmd[3]   = { NULL, "AT+CA", "AT+VOLUME" };
static const char *const mic_cmd[3]   = { NULL, NULL, "AT+MICVL" };
static const char *const pause_cmd[3] = { NULL, "AT+CB", "AT+DISC" };

enum { PH_START, PH_PROBE, PH_SETUP, PH_READY, PH_OFF };
enum { SP_IDLE, SP_OPROTO, SP_CAT, SP_MIC, SP_LINE, SP_KISS };
enum { P_PAUSE = 1, P_VOL = 2, P_MIC = 4 };
#define WAITING 0x80u      /* in b->sub: a command is out                       */
#define FRAME_IDLE_MS 500u /* a held frame left idle: the stream is let go      */
#define LINE_IDLE_MS  20u  /* a text line with no CR or LF ends after this      */

static uint8_t vol_arg(const bt_t *b)
{
    const uint8_t v = b->music ? b->music_vol : b->vol;
    return b->family == BT_FAM_A ? (uint8_t)(v * 2u) : v;
}

static int issue(bt_t *b, const char *cmd, const char *want, uint32_t now)
{
    if (b->ops->send(b->ops->u, cmd) != 0)
        return -1;             /* the queue is full: again at the next poll */
    b->got = b->match = 0;
    snprintf(b->want, sizeof b->want, "%s", want ? want : "");
    b->t_cmd = now;
    b->sub |= WAITING;
    return 0;
}

static int issue_arg(bt_t *b, const char *cmd, int arg, const char *want, uint32_t now)
{
    char buf[48];
    if (arg < 0)
        snprintf(buf, sizeof buf, "%s", cmd);
    else
        snprintf(buf, sizeof buf, "%s%d", cmd, arg);
    return issue(b, buf, want, now);
}

static int route(bt_t *b, int in)
{
    int r = 0;
    if (!b->row)
        return 0;
    for (unsigned i = 0; i < 2; i++)
        if (b->row->route[i].mask && b->ops->route(b->ops->u, b->row->route[i].exp, b->row->route[i].mask,
                                in ? b->row->route[i].in : b->row->route[i].out) != 0)
            r = -1;
    return r;
}

void bt_init(bt_t *b, const bt_ops_t *ops, const bt_model_t *row,
             uint8_t vol, uint8_t mic, uint8_t music_vol, uint32_t tot_ms)
{
    memset(b, 0, sizeof *b);
    b->ops = ops;
    b->row = row;
    b->vol = vol > BT_VOL_MAX ? BT_VOL_DEFAULT : vol;
    b->mic = mic > BT_VOL_MAX ? BT_MIC_DEFAULT : mic;
    b->music_vol = music_vol > BT_VOL_MAX ? BT_MUSIC_DEFAULT : music_vol;
    b->tot_ms = tot_ms ? tot_ms : BT_TOT_CAP_MS;
    b->family = row ? BT_FAM_PROBING : BT_FAM_NONE;
    b->phase = row ? PH_START : PH_OFF;
    (void)route(b, 0);         /* off at boot */
}

static void unkey(bt_t *b)
{
    if (b->keyed) {
        b->keyed = 0;
        b->ops->ptt(b->ops->u, 0);
    }
}

/* An unkey the mic didn't ask for: a mic held through it, which may repeat its press, keys nothing
 * until it sends a release (bt-need-off; trip-flags). */
static void unasked(bt_t *b)
{
    if (b->keyed)
        b->need_rel = 1;
    unkey(b);
}

static void mic_refuse(bt_t *b, uint32_t now)
{
    b->mic_ok = BT_MIC_ASK;
    b->refused = 1;
    b->t_refused = now;
}

void bt_mic_drop(bt_t *b)
{
    unkey(b);
    b->mic_ok = BT_MIC_ASK;    /* the next press asks again */
}

void bt_link_lost(bt_t *b)
{
    b->link = 0;
    bt_mic_drop(b);
}

void bt_line_error(bt_t *b) { b->near = BT_NEAR_BYTES; }

void bt_line_broken(bt_t *b)
{
    bt_mic_drop(b);
    b->ended = 1;              /* the link flag stays: the module may well still be connected */
}

int bt_mic_asking(const bt_t *b) { return b->mic_ok == BT_MIC_ASKED; }

void bt_mic_shown(bt_t *b, uint32_t now)
{
    if (b->mic_ok == BT_MIC_ASKED && !b->shown) {
        b->shown = 1;
        b->t_shown = now;
    }
}

int bt_mic_answer(bt_t *b, int allow, uint32_t press_ms, int hold, uint32_t now)
{
    if (b->mic_ok != BT_MIC_ASKED)
        return 0;
    if (!b->shown || hold || (int32_t)(press_ms - b->t_shown) < (int32_t)BT_MIC_GUARD_MS)
        return 1;              /* spent, answers nothing: pressed before it was seen */
    if (allow)
        b->mic_ok = BT_MIC_ALLOWED;
    else
        mic_refuse(b, now);
    return 1;
}

/* ---- the probe and the set-up ---------------------------------------------- */
static const char *const probe_cmd[3]  = { "AT+QV", "AT+BAUD", "AT+BAUD8" };
static const char *const probe_want[3] = { "QV", "BAUD", "OK" };

static void setup_issue(bt_t *b, uint32_t now);

static void probe_issue(bt_t *b, uint32_t now)
{
    (void)issue(b, probe_cmd[b->step], probe_want[b->step], now);
}

static void probe_done(bt_t *b, int ok, uint32_t now)
{
    if (ok) {
        if (b->step == 2) {    /* moved to 115200: set up at the next boot */
            b->ops->set_baud(b->ops->u, 115200u);
            b->family = BT_FAM_MOVED;
            b->phase = PH_READY;
            return;
        }
        b->family = b->step == 0 ? BT_FAM_A : BT_FAM_B;
        b->phase = PH_SETUP;
        b->step = 0;
        setup_issue(b, now);
        return;
    }
    if (b->step == 0) {
        b->step = 1;
    } else if (b->step == 1) {
        b->ops->set_baud(b->ops->u, 9600u);
        b->step = 2;
    } else {
        b->ops->set_baud(b->ops->u, 115200u);
        if (++b->tries >= BT_TRIES) {
            b->family = BT_FAM_NONE;
            b->phase = PH_OFF;
            return;
        }
        b->step = 0;
    }
    probe_issue(b, now);
}

static void setup_issue(bt_t *b, uint32_t now)
{
    const step_t *t = b->family == BT_FAM_A ? setup_a : setup_b;
    const unsigned n = b->family == BT_FAM_A ? sizeof setup_a / sizeof setup_a[0]
                                             : sizeof setup_b / sizeof setup_b[0];
    if (b->step >= n) {
        b->phase = PH_READY;
        return;
    }
    const step_t *s = &t[b->step];
    char buf[48];
    if (s->arg == ARG_NAME)
        snprintf(buf, sizeof buf, "%s%s", s->cmd, b->row->name);
    else if (s->arg == ARG_VOL)
        snprintf(buf, sizeof buf, "%s%u", s->cmd, (unsigned)vol_arg(b));
    else if (s->arg == ARG_MIC)
        snprintf(buf, sizeof buf, "%s%u", s->cmd, (unsigned)b->mic);
    else
        snprintf(buf, sizeof buf, "%s", s->cmd);
    (void)issue(b, buf, s->kind == K_Q ? (s->want ? s->want : b->row->name) : NULL, now);
}

static void setup_done(bt_t *b, uint32_t now)
{
    const step_t *t = b->family == BT_FAM_A ? setup_a : setup_b;
    const step_t *s = &t[b->step];
    b->step = (uint8_t)(b->step + 1u + (s->kind == K_Q && b->match ? s->skip : 0u));
    setup_issue(b, now);
}

static void ready_issue(bt_t *b, uint32_t now)
{
    const uint8_t f = b->family;
    if (f != BT_FAM_A && f != BT_FAM_B) {
        b->pending = 0;
        return;
    }
    if (b->pending & P_PAUSE) {
        if (issue_arg(b, pause_cmd[f], -1, NULL, now) == 0)
            b->pending &= (uint8_t)~P_PAUSE;
    } else if (b->pending & P_VOL) {
        if (issue_arg(b, vol_cmd[f], vol_arg(b), NULL, now) == 0)
            b->pending &= (uint8_t)~P_VOL;
    } else if (b->pending & P_MIC) {
        if (!mic_cmd[f] || issue_arg(b, mic_cmd[f], b->mic, NULL, now) == 0)
            b->pending &= (uint8_t)~P_MIC;
    }
}

static void line_done(bt_t *b);

void bt_poll(bt_t *b, uint32_t now)
{
    if (b->keyed && now - b->t_key >= b->tot_ms)
        unasked(b);            /* no release within the time-out */
    if (b->keyed) {            /* a key-up refused (TX Lock, a protection) or TX ended */
        const int tx = b->ops->in_tx ? b->ops->in_tx(b->ops->u) : 0;
        if (tx)
            b->saw_tx = 1;
        else if (b->saw_tx || now - b->t_key >= BT_TX_WAIT_MS)
            unasked(b);
    }
    if (b->mic_ok == BT_MIC_ASKED && now - b->t_ask >= BT_MIC_PROMPT_MS)
        mic_refuse(b, now);    /* unanswered */
    if (b->split == SP_MIC && now - b->t_mic >= BT_MIC_IDLE_MS)
        b->split = SP_IDLE;
    else if ((b->split == SP_OPROTO || b->split == SP_CAT) && now - b->t_mic >= FRAME_IDLE_MS)
        b->split = SP_IDLE;
    else if (b->split == SP_LINE && now - b->t_mic >= LINE_IDLE_MS)
        line_done(b);          /* the text only: link_scan's place in a line stays */

    if (b->sub & WAITING) {
        const int timed_out = now - b->t_cmd >= BT_REPLY_MS;
        int done;
        if (b->phase == PH_PROBE)
            done = b->match || timed_out;
        else if (b->phase == PH_SETUP) {
            const step_t *t = b->family == BT_FAM_A ? setup_a : setup_b;
            done = t[b->step].kind == K_Q ? (b->match || timed_out) : (b->got || timed_out);
        } else
            done = b->got || timed_out;
        if (!done)
            return;
        b->sub &= (uint8_t)~WAITING;
        if (b->phase == PH_PROBE)
            probe_done(b, b->match, now);
        else if (b->phase == PH_SETUP)
            setup_done(b, now);
        if (b->phase != PH_READY || (b->sub & WAITING))
            return;            /* else the next setting goes out at once */
    }
    switch (b->phase) {
    case PH_START:
        b->ops->set_baud(b->ops->u, b->row->baud);
        b->phase = PH_PROBE;
        b->step = b->tries = 0;
        /* fall through */
    case PH_PROBE:
        probe_issue(b, now);
        break;
    case PH_SETUP:
        setup_issue(b, now);
        break;
    case PH_READY:
        ready_issue(b, now);
        break;
    default:
        break;
    }
}

/* ---- the serial entry ------------------------------------------------------ */
static void line_done(bt_t *b)
{
    b->line[b->line_n] = '\0';
    b->line_n = 0;
    b->split = SP_IDLE;
    if (strstr(b->line, "DISCONNECT"))   /* the lines read are link_scan's; this looser match is for another module's words */
        bt_link_lost(b);
    else if (strstr(b->line, "CONNECT")) {
        bt_mic_drop(b);        /* a new connection: a new sender, asked again */
        b->link = 1;
    }
    if (b->sub & WAITING) {
        b->got = 1;
        if (b->want[0] && strstr(b->line, b->want))
            b->match = 1;
    }
}

/* One question for one connection: the mic's first press, or the first CAT or KISS frame that changes or
 * sends something (bt-cat-ask). Nothing asks again for BT_MIC_REFUSE_MS after a refusal. */
static int ask(bt_t *b, uint32_t now)
{
    if (b->mic_ok == BT_MIC_ALLOWED)
        return 1;
    if (b->mic_ok == BT_MIC_ASK && !(b->refused && now - b->t_refused < BT_MIC_REFUSE_MS)) {
        b->mic_ok = BT_MIC_ASKED;   /* the glue draws the prompt; nothing runs */
        b->refused = b->shown = 0;
        b->t_ask = now;
    }
    return 0;
}

int bt_allowed(bt_t *b) { return ask(b, b->t_now); }

static void mic_frame(bt_t *b, uint8_t v, uint32_t now)
{
    /* 04 00 00 press, 04 00 01 release (bt-modes, uart-trace: medium) */
    if (v == 0 && !b->keyed && !b->need_rel) {
#ifdef PMR171_RX_ONLY
        (void)now;             /* the receive-only image: no prompt, no key-up */
#else
        if (b->ops->tx_check(b->ops->u) != 0) {
            b->need_rel = 1;   /* TX Lock or the TX range: nothing to ask, and a held mic keys */
            return;            /* only after a release, as after a trip (review-348 medium 1) */
        }
        if (ask(b, now)) {
            b->keyed = 1;
            b->saw_tx = 0;
            b->t_key = now;
            b->ops->ptt(b->ops->u, 1);
        }
#endif
    } else if (v == 1) {
        b->need_rel = 0;       /* a mic release frame, never a release found inside other data */
        unkey(b);
    }
}

static void idle_byte(bt_t *b, uint8_t c)
{
    if (c == 0xC3u) {
        if (b->ops->feed_oproto(b->ops->u, c))
            b->split = SP_OPROTO;
    } else if (c == 0xA5u) {
        if (b->ops->feed_cat(b->ops->u, c))
            b->split = SP_CAT;
    } else if (c == 0xC0u) {           /* KISS's FEND: a frame for the KISS TNC */
        if (b->ops->feed_kiss && b->ops->feed_kiss(b->ops->u, c) > 0)
            b->split = SP_KISS;
    } else if (c == 0x04u) {
        b->split = SP_MIC;
        b->mic_n = 1;
    } else if (c >= 0x20u && c < 0x7Fu) {
        b->split = SP_LINE;
        b->line[0] = (char)c;
        b->line_n = 1;
    }                          /* CR, LF and noise between frames: dropped */
}

/* send-review-2 note 8: a release is looked for in every byte, so no KISS, A5 or our frame can hide
 * it and leave TX keyed. Data holding the same bytes can only unkey a mic key-up, never key. A press
 * is acted on only outside other frames, where data can't fake one. */
static void rel_scan(bt_t *b, uint8_t c)
{
    if (c == 0x04u)
        b->rel_n = 1;
    else if (b->rel_n == 1 && c == 0x00u)
        b->rel_n = 2;
    else {
        if (b->rel_n == 2 && c == 0x01u)
            unkey(b);
        b->rel_n = 0;
    }
}

/* bt-cat-ask: the module's link lines, Bluetooth LE's and classic's serial service's (read from the radio, 24 Dec
 * 2026), are looked for in every byte too, so no frame a device left unfinished and no long text hides them. Any
 * one ends the allow and what came over Bluetooth keyed, also when the other kind is still connected. The bytes
 * still go to the frame they are in. A device that sends the words can only end an allow. '+' is nowhere else in
 * a line, so one count each is enough. A hands-free connection prints none. */
static const struct { const char *s; uint8_t link; } link_lines[4] = {
    { "+BLE_CONNECTED", 1 }, { "+BLE_DISCONNECTED", 0 }, { "+SPP_CONNECTED", 1 }, { "+SPP_DISCONNECTED", 0 } };

static int link_line(uint8_t *at, const char *s, uint8_t c)
{
    if (c == (uint8_t)s[0])
        *at = 1;
    else if (*at && c == (uint8_t)s[*at])
        ++*at;
    else
        *at = 0;
    if (!*at || s[*at])
        return 0;
    *at = 0;
    return 1;
}

/* 1 when the bytes so far end in s with one byte of it wrong or missing */
static int near_line(const uint8_t *last, const char *s)
{
    const int n = (int)strlen(s);
    int k = 0, m;              /* from the end: k bytes right, then the odd one */
    while (k < n && last[-k] == (uint8_t)s[n - 1 - k])
        k++;
    for (m = k + 1; m < n && last[-m] == (uint8_t)s[n - 1 - m]; m++) ;
    if (m >= n)
        return 1;              /* one wrong */
    for (m = k; m < n - 1 && last[-m] == (uint8_t)s[n - 2 - m]; m++) ;
    return k > 0 && m == n - 1;    /* one missing; the last one missing is one wrong, at the byte behind it */
}

static void link_scan(bt_t *b, uint8_t c)
{
    const unsigned top = sizeof b->tail - 1u;
    memmove(b->tail, b->tail + 1, top);
    b->tail[top] = c;
    const int near = b->near && b->near--;
    for (unsigned i = 0; i < sizeof link_lines / sizeof link_lines[0]; i++)
        if (link_line(&b->line_at[i], link_lines[i].s, c) || (near && near_line(&b->tail[top], link_lines[i].s))) {
            memset(b->tail, 0, sizeof b->tail);
            bt_mic_drop(b);
            b->link = link_lines[i].link;
            b->ended = 1;
            b->line_n = 0;     /* read: after a pause in it, line_done would take "CONNECTED" out of a DISCONNECTED */
        }
}

void bt_rx(bt_t *b, const uint8_t *buf, uint32_t n, uint32_t now)
{
    b->t_now = now;
    if (n && now - b->t_mic >= BT_MIC_IDLE_MS)
        b->rel_n = 0;          /* a mic frame comes whole: no match across a gap */
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t c = buf[i];
        rel_scan(b, c);
        link_scan(b, c);
        switch (b->split) {
        case SP_OPROTO:
            if (!b->ops->feed_oproto(b->ops->u, c))
                b->split = SP_IDLE;
            break;
        case SP_CAT:
            if (!b->ops->feed_cat(b->ops->u, c))
                b->split = SP_IDLE;
            break;
        case SP_KISS: {                /* until the closing FEND, or a byte after its idle gap */
            const int r = b->ops->feed_kiss(b->ops->u, c);
            if (r <= 0) {
                b->split = SP_IDLE;
                if (r < 0) idle_byte(b, c);
            }
            break;
        }
        case SP_MIC:
            if (b->mic_n == 1 && c != 0) {
                b->split = SP_IDLE;
                idle_byte(b, c);
            } else if (b->mic_n == 1) {
                b->mic_n = 2;
            } else {
                b->split = SP_IDLE;
                mic_frame(b, c, now);
            }
            break;
        case SP_LINE:
            if (c == '\r' || c == '\n') {
                line_done(b);
            } else if (c >= 0x20u && c < 0x7Fu) {
                if (b->line_n < BT_LINE_MAX - 1u)
                    b->line[b->line_n++] = (char)c;
            } else {
                line_done(b);
                idle_byte(b, c);
            }
            break;
        default:
            idle_byte(b, c);
            break;
        }
    }
    if (n)
        b->t_mic = now;
}

/* ---- settings and MUSIC ---------------------------------------------------- */
static uint8_t clamp(uint8_t v) { return v > BT_VOL_MAX ? (uint8_t)BT_VOL_MAX : v; }

void bt_set_volume(bt_t *b, uint8_t v)       { b->vol = clamp(v); b->pending |= P_VOL; }
void bt_set_mic(bt_t *b, uint8_t v)          { b->mic = clamp(v); b->pending |= P_MIC; }
void bt_set_music_volume(bt_t *b, uint8_t v) { b->music_vol = clamp(v); b->pending |= P_VOL; }

int bt_music(bt_t *b, int open)
{
    if (!b->row || !b->row->route[0].mask)
        return -1;
    if (open) {
        if (b->phase != PH_READY || (b->family != BT_FAM_A && b->family != BT_FAM_B))
            return -1;
        if (b->music)
            return 0;
        b->music = 1;
        (void)route(b, 1);
        b->pending |= P_VOL;
        return 0;
    }
    const int was = b->music;
    b->music = 0;
    const int r = route(b, 0); /* out, module or not; -1: a write failed, call again */
    if (was && b->phase == PH_READY && (b->family == BT_FAM_A || b->family == BT_FAM_B))
        b->pending |= P_PAUSE | P_VOL;
    return r;
}

uint8_t bt_family(const bt_t *b) { return b->family; }
