/* PMR-171: JS8 receive (firmware/js8). The FT8 glue owns the audio tap, the ring,
 * the mode arena and the clock, and hands JS8 the samples while a JS8 submode is
 * the FT8 setting's choice (config id 523, 3-6). Decoded frames are joined into
 * messages and kept in the station's activity, heartbeat and inbox tables.
 * Sending (js8_run): JS8_SEND's messages and, when set, the automatic replies, each key-up through the
 * TX check as FT8's; the TX audio and PTT hold go through the FT8 glue. Each slot's frames go to the links as JS8_LIST,
 * each joined message as JS8_MSG; a TX in a slot drops it (js8_cut), as FT8's fx_cut.
 * With "Hear all JS8 speeds" on (id 501) the engine hears Normal, Fast, Turbo and Slow at once. The chosen speed goes first
 * and is the only one sent on, and only a message heard on it gets an automatic reply. Each speed's slot gives a list of
 * its own; another speed's goes to the links only when it holds a frame. A new dial drops what was heard on the old one.
 * While the automatic replies are on, a trip (any protection or the TX timer), a refused key-up, or a
 * JS8 send ended by a refusal or TX dropping turns them off, and stops a reply waiting or on the air:
 * none is sent until the link turns them on again (JS8_SEND action 4), and the JS8 screen's bottom line
 * says why until then (when it isn't showing the selected row's full text).
 *
 * Licence: GNU GPLv3 */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "ui_configuration.h"   /* PMR171_JS8_INFO_IDS */
#include "radio_management.h"
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz);   /* pmr171_txcarrier_glue.c: 80 where the band sends the microphone's sound alone */
uint32_t Pmr171UiKeys_KeyUpHz(void);   /* pmr171_uikeys_glue.c (fix-333-13): the TX dial plus XIT */
#ifndef PMR171_RX_ONLY
#include "audio_driver.h"
#include "txrefuse.h"
#include "pmr171_txprotect_glue.h"   /* the trip count: a trip turns the automatic replies off */
#include "pmr171_txrefuse_glue.h"    /* the refusal count */
static uint32_t ar_trip_at, ar_txr_at;     /* the counts at an automatic reply's own key-up; the refusals' then at each check on the air */
static bool ar_asked;                      /* that key-up asked for TX: a refusal noted then is its own */
static uint8_t ar_off, ar_why, ar_ref, ar_prev;   /* turned off by a stop: its txr_reason_t, refused (or AR_PTT); RUN.run at the last check */
#define AR_PTT 2u
#endif
#include "arena.h"
#include "js8.h"
#include "js8_msg.h"
#include "js8_station.h"
#include "oproto.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_gps_glue.h"
#include "pmr171_js8_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_keys_glue.h"
#include "pmr171_crypt_clear.h"
#ifndef PMR171_RX_ONLY
#include "js8_run.h"
#include "uikeys.h"
#include "txrefuse.h"
#include "pmr171_txrefuse_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txpolicy_glue.h"
int32_t Pmr171UiKeys_XitHz(void);   /* pmr171_uikeys_glue.c (dead-keys) */
#include "pmr171_txswitch_glue.h"   // fix-333-11: the V/UHF rule (70) before a run, as FT8's
#endif

#define JS8_ROWS 4u     /* search rows a slice (test_js8 test_sliced) */
#define JS8_CAND 1      /* candidates a slice once the search is done */
#define JS8_LDPC 8u     /* LDPC passes a slice: a candidate's 31 over 4 slices (test_js8 test_sliced) */
#define JS8_QMSG 4      /* joined messages waiting for a link */

static struct js8 *J;
static struct js8_join join;
static struct js8_station st;
#define VIEW_N (2 * JS8_MAX_DECODES)
static struct js8_rx list[VIEW_N];  /* the last slot of each speed: the chosen one's frames, then up to as many of the others */
static int nlist;
static int64_t list_slot[4];        /* that slot, by speed */
struct sender { char call[JS8_CALL_LEN]; int8_t snr; };
static struct sender by[VIEW_N], by_next[JS8_MAX_DECODES];   /* who sent each frame of list, and of the decode under way */
static int nread;                   /* frames of the decode under way already acted on */
static bool busy;                   /* a slot's decode under way */
static bool late[4];                /* by speed: messages given up on may still wait to be told, as of late_slot */
static int64_t late_slot[4];
static uint32_t gen, msgs, slice_max;
static uint32_t sub_slice[4], sub_dec[4], dec_cyc;   /* cycles by speed: the longest slice, the longest decode; the one under way so far */
uint8_t pmr171_js8_all = 1;         /* the setting */
static bool all;                    /* as the open engine has it */
static struct arena *arena;
static uint32_t rx_was;             /* rx_at() at the last pass in RX */
static uint32_t dec_k, acc_n;       /* the tap's rate over 12 kHz, samples summed */
static float acc, blk[256];
static uint8_t sub;                 /* the open submode, 0-3 */
static int16_t drift;               /* JS8_CTL's offset, ms */
static int64_t t_now;               /* the last pass's UTC ms, for the tables' ages */
static bool list_pending[4];        /* by speed */
static struct js8_msg q[JS8_QMSG];
static int qn;
static uint32_t q_lost;
volatile pmr171_js8diag_t pmr171_js8diag __attribute__((used)) = { .magic = PMR171_JS8DIAG_MAGIC };
#ifndef PMR171_RX_ONLY
static struct js8_run RUN;
static int run_port = -1, auto_port = -1;   /* the link that started the message, by JS8_SEND or by a KEY on the radio's screen (-1 a hand there); the one that set the automatic replies */
int Pmr171UiKeys_KeyLink(void);             /* pmr171_uikeys_glue.c */
static uint8_t auto_bits;                   /* JS8_SEND action 4: held while the link that set them has control */
static uint16_t last_hz = 1500u;            /* the last action 1-3's Hz: an automatic reply's */
static uint32_t op_ms;                      /* the operator's last JS8_SEND: the watchdog of an automatic reply */
#ifndef PMR171_RX_ONLY
static uint32_t op_before;                  /* what it was before a send taken while keyed, whose text isn't built yet */
static bool op_unbuilt;
#endif
static struct js8_tx tx;
static bool panel;                          /* the message under way, or the last, was written on the radio */
static bool panel_cut;                      /* an app's send took its place while it was under way */
static uint32_t panel_txr, panel_trip;      /* the refusal and trip counts at its start: a later one is why it ended */
static volatile uint8_t tx_audio;           /* 0 off, 1 keyed for a send: silence, 2 the samples */
static volatile uint8_t tx_done;            /* the frame's samples are all out */
static struct { uint8_t run, i, n, stop, autob; uint16_t wd_min; char text[JS8_TEXT_LEN]; } pushed_tx;
static struct js8_replied ar_sent;           /* whom the automatic replies answered in the last 5 minutes; kept over a new start of JS8 */
static bool heard_reply(const char *from, const char *reply, uint32_t now);
static int64_t ar_slot = INT64_MIN;         /* the slot whose decode started the last automatic reply */
static uint32_t tx_ms;                      /* the last pass with TX on or on its way, whoever asked */

/* a frame of slot may start an automatic reply: the slot has started none, no TX has been on since it ended (a decode
 * that TX paused goes on after it, on old frames), and no more than a twelfth of the next slot is gone, so the reply
 * keys in that slot (js8_run_late_ms, a tenth) and never a slot later */
static bool reply_due(int64_t slot, uint32_t now)
{
    const int32_t p = js8_sub((enum js8_sub)sub)->period_ms;
    const int64_t in = t_now - (slot + 1) * p;
    return slot != ar_slot && in > -p && in <= p / 12 && (int64_t)(now - tx_ms) > in;
}
#endif

/* js8-keypad: INFO's text, the operator's own; empty: the model and OPENPMR (pmr171_js8_ui.c) */
uint16_t pmr171_js8_info[PMR171_JS8_INFO_IDS];
void Pmr171Js8_InfoText(char *buf, size_t n)
{
    size_t k = 0;
    for (unsigned i = 0; i < 2u * PMR171_JS8_INFO_IDS && k + 1u < n; i++) {
        const uint8_t c = (uint8_t)(pmr171_js8_info[i / 2u] >> ((i & 1u) ? 8 : 0));
        if (c < 0x20u || c >= 0x7Fu) break;
        buf[k++] = (char)c;
    }
    if (n) buf[k] = 0;
}
int Pmr171Js8_SetInfo(const char *t)
{
    while (*t == ' ') t++;
    size_t n = strlen(t);
    while (n && t[n - 1u] == ' ') n--;
    if (n > 2u * PMR171_JS8_INFO_IDS || js8_text_check(JS8_NORMAL, t)) return 1;
    uint16_t w[PMR171_JS8_INFO_IDS] = { 0 };
    for (size_t i = 0; i < n; i++) {
        const char c = t[i] >= 'a' && t[i] <= 'z' ? (char)(t[i] - 32) : t[i];   /* as it goes on the air */
        if (c < 0x20 || c >= 0x7F) return 1;
        w[i / 2u] |= (uint16_t)((uint8_t)c << ((i & 1u) ? 8 : 0));
    }
    memcpy(pmr171_js8_info, w, sizeof w);
    return 0;
}

/* a message heard; the automatic INFO? reply sends the operator's text as it is now, and none written: no reply */
static int heard(const struct js8_msg *m, int64_t t_ms, char *reply, size_t n)
{
    Pmr171Js8_InfoText(st.set.info, sizeof st.set.info);
    return js8_station_heard(&st, m, t_ms, reply, n);
}

/* a message whose rest never came, or pushed out for another's: kept and told, dated by its last frame, and never answered */
static void gave_up(const struct js8_msg *m, int64_t utc)
{
    char no[JS8_TEXT_LEN];
    (void)heard(m, utc - m->ago * (int64_t)js8_sub((enum js8_sub)m->sub)->period_ms, no, sizeof no);
    msgs++;
}
static void to_links(const struct js8_msg *m) { if (qn < JS8_QMSG) q[qn++] = *m; else q_lost++; }

/* the frames on the way, joined or not, and the lists; not the tables */
static void forget(void)
{
    nlist = nread = 0;
    busy = false;
    dec_cyc = 0;
    memset(late, 0, sizeof late);
    memset(list_pending, 0, sizeof list_pending);
    js8_join_init(&join);
    join.sub = sub;
    snprintf(join.me, sizeof join.me, "%s", st.mycall);
}

static bool engine(void)
{
    struct js8_cfg c;
    enum arena_rc rc;
    js8_cfg_default(&c, (enum js8_sub)sub);
    c.ldpc_slice = JS8_LDPC;
    c.all = all = pmr171_js8_all != 0;
    J = js8_open(arena, &c, &rc);
    slice_max = 0;
    memset(sub_slice, 0, sizeof sub_slice);
    memset(sub_dec, 0, sizeof sub_dec);
    return J != NULL;
}

/* where the receiver listens: the dial with RIT, and the side of it */
static uint32_t rx_at(void)
{
    return 2u * (uint32_t)((int32_t)df.tune_new + ts.rit_value * 20) + (ts.dmod_mode == DEMOD_LSB ? 1u : 0u);
}

bool Pmr171Js8_Open(struct arena *a, uint8_t mode, uint32_t rate)
{
    if (J || mode < JS8_MODE_FIRST || mode > JS8_MODE_FIRST + 3u || rate < JS8_RATE || rate % JS8_RATE) return false;
    sub = (uint8_t)(mode - JS8_MODE_FIRST);
    arena = a;
    if (!engine()) return false;
    rx_was = rx_at();
    dec_k = rate / JS8_RATE;
    acc = 0.0f;
    acc_n = 0;
    qn = 0;
    char t[24];
    Pmr171Ft8_StationText(t, sizeof t);              /* FT8's callsign and grid (ids 525-530) */
    char *g = strchr(t, ' ');
    if (g) *g++ = 0;
    js8_station_init(&st, t, g ? g : "");
    forget();
#ifndef PMR171_RX_ONLY
    st.set.autoreply = auto_bits;
#endif
    return true;
}

void Pmr171Js8_Close(void)
{
    if (J) js8_close(J);
    J = NULL;
    nlist = nread = 0;
    busy = false;
}

/* the setting changed: the engine anew, the stations, the inbox and a send under way as they are. When it can't open, JS8
 * is closed and the FT8 glue's next pass opens it */
static void restart(void)
{
    js8_close(J);
    forget();
    gen++;
    (void)engine();
}

/* the frames of speed s's last slot in place of its earlier ones: the chosen speed's in front, whole; the others' behind,
 * JS8_MAX_DECODES at most together. Each of those three has VIEW_SHARE rows when it needs them: the last rows of the speed
 * with the most make room, and the rest goes to whoever comes first */
#define VIEW_SHARE (JS8_MAX_DECODES / 3)
static void view(unsigned s, const struct js8_rx *l, int n)
{
    int k = 0, others = 0, keep[4] = { 0 };
    for (int i = 0; i < nlist; i++) {
        keep[list[i].sub & 3u]++;
        others += list[i].sub != s && list[i].sub != sub;
    }
    const bool own = s == sub, was = keep[s] != 0;
    const int room = JS8_MAX_DECODES - others;
    keep[s] = 0;
    if (!own && n > room) {
        n = room > VIEW_SHARE ? room : n < VIEW_SHARE ? n : VIEW_SHARE;
        for (int over = n - room; over > 0; over--) {
            unsigned most = s;
            for (unsigned i = 0; i < 4u; i++) if (i != sub && keep[i] > keep[most]) most = i;
            keep[most]--;
        }
    }
    for (int i = 0; i < nlist; i++) {
        if (keep[list[i].sub & 3u]-- <= 0) continue;
        if (i != k) { list[k] = list[i]; by[k] = by[i]; }
        k++;
    }
    if (own) {
        memmove(list + n, list, (size_t)k * sizeof list[0]);
        memmove(by + n, by, (size_t)k * sizeof by[0]);
    }
    memcpy(own ? list : list + k, l, (size_t)n * sizeof *l);
    memcpy(own ? by : by + k, by_next, (size_t)n * sizeof by[0]);
    nlist = k + n;
    if (own || was || n) gen++;     /* an empty slot after an empty one changes nothing on the screen */
}

bool Pmr171Js8_IsOpen(void) { return J != NULL; }

/* to 12 kHz by the mean of dec_k samples: the receive filter has already cut above 3 kHz */
void Pmr171Js8_Feed(const float *x, uint32_t n, int64_t t_ms)
{
    if (!J) return;
    uint32_t m = 0;
    int64_t t0 = t_ms;
    for (uint32_t i = 0; i < n; i++) {
        acc += x[i];
        if (++acc_n < dec_k) continue;
        if (m == 0) t0 = t_ms + (int64_t)((uint64_t)i * 1000u / ((uint64_t)JS8_RATE * dec_k));
        blk[m++] = acc / (float)dec_k;
        acc = 0.0f;
        acc_n = 0;
        if (m == sizeof blk / sizeof blk[0]) { js8_feed(J, blk, m, t0); m = 0; }
    }
    if (m) js8_feed(J, blk, m, t0);
}

static size_t slen(const char *s, size_t most) { size_t n = 0; while (s && n < most && s[n]) n++; return n; }

static uint16_t slot_of_day(unsigned speed, int64_t s)
{
    const int64_t per_day = OPROTO_FT8_DAY_MS / js8_sub((enum js8_sub)speed)->period_ms;
    s %= per_day;
    return (uint16_t)(s < 0 ? s + per_day : s);
}

/* a text of JS8's (Latin-1) for a link or the screen (UTF-8), one that doesn't fit cut after a whole character and
 * ended in "..."; good until the next call: the main loop only */
static const char *utf8(const char *s)
{
    static char b[OPROTO_JS8_TEXT_MAX + 1u];
    size_t n = js8_to_utf8(s, b, sizeof b), want = 0;
    for (const char *p = s; *p; p++) want += (uint8_t)*p < 0x80u ? 1u : 2u;
    if (want > n) {
        while (n > OPROTO_JS8_TEXT_MAX - 3u || ((uint8_t)b[n] & 0xC0u) == 0x80u) n--;
        memcpy(b + n, "...", 4);
    }
    return b;
}

/* speed s's last slot's frames as one JS8_LIST (the lines past one payload are left out); dropped when no link wants it */
static void push_list(unsigned s)
{
    static uint8_t lines[OPROTO_PAYLOAD_MAX - 5u];
    size_t len = 0;
    int k = 0;
    for (int i = 0; i < nlist; i++) {
        if (list[i].sub != s) continue;
        const struct oproto_ft8_line x = { list[i].snr, list[i].i3, list[i].dt_cs, list[i].hz, (uint8_t)slen(list[i].text, JS8_CHARS), list[i].text };
        const size_t w = oproto_ft8_line_put(lines + len, sizeof lines - len, &x);
        if (!w) break;
        len += w;
        k++;
    }
    struct oproto_msg m = { .type = OP_JS8_LIST };
    m.u.ft8_list.slot = slot_of_day(s, list_slot[s]);
    m.u.ft8_list.mode = (uint8_t)s;
    m.u.ft8_list.flags = OPROTO_FT8_LAST;
    m.u.ft8_list.n = (uint8_t)k;
    m.u.ft8_list.len = (uint16_t)len;
    m.u.ft8_list.lines = lines;
    if (Pmr171Oproto_PushFt8(&m) != 0) list_pending[s] = false;   /* sent, or no link wants it; else the next pass */
}

/* the oldest joined message as JS8_MSG */
static void push_msg(void)
{
    const struct js8_msg *x = &q[0];
    struct oproto_msg m = { .type = OP_JS8_MSG };
    m.u.js8_msg.sub = x->sub;
    m.u.js8_msg.flags = (uint8_t)((x->heartbeat ? 1u : 0u) | (x->cq ? 2u : 0u) | (x->lost ? OPROTO_JS8_LOST : 0u) |
                                  ((x->hb << OPROTO_JS8_NUM_SHIFT) & OPROTO_JS8_NUM_MASK));
    m.u.js8_msg.snr = x->snr;
    m.u.js8_msg.hz = x->hz;
    m.u.js8_msg.slot = slot_of_day(x->sub, x->slot);
    m.u.js8_msg.cmd = x->cmd < 0 || x->cmd > 254 ? OPROTO_JS8_NO_CMD : (uint8_t)x->cmd;
    m.u.js8_msg.num = (int16_t)(x->num < -32768 ? -32768 : x->num > 32767 ? 32767 : x->num);
    m.u.js8_msg.nfrom = (uint8_t)slen(x->from, OPROTO_JS8_CALL_MAX); m.u.js8_msg.from = (const uint8_t *)x->from;
    m.u.js8_msg.nto = (uint8_t)slen(x->to, OPROTO_JS8_CALL_MAX); m.u.js8_msg.to = (const uint8_t *)x->to;
    m.u.js8_msg.ngrid = (uint8_t)slen(x->grid, OPROTO_JS8_GRID_MAX); m.u.js8_msg.grid = (const uint8_t *)x->grid;
    const char *t = utf8(x->text);
    m.u.js8_msg.len = (uint16_t)slen(t, OPROTO_JS8_TEXT_MAX); m.u.js8_msg.text = (const uint8_t *)t;
    if (Pmr171Oproto_PushFt8(&m) == 0) return;      /* no room: the next pass */
    qn--;
    memmove(q, q + 1, (size_t)qn * sizeof q[0]);
}

static void diag_tick(void)
{
    struct js8_stats s;
    js8_stats(J, &s);
    pmr171_js8diag.sub = sub;
    pmr171_js8diag.slots = s.slots + s.missed_slots;
    pmr171_js8diag.decoded = s.decoded_slots;
    pmr171_js8diag.lost = s.lost_slots;
    pmr171_js8diag.late = s.late_slots;
    pmr171_js8diag.dropped = s.dropped_slots;
    pmr171_js8diag.cut = s.cut_slots;
    pmr171_js8diag.shorted = s.short_slots;
    pmr171_js8diag.missed = s.missed_slots;
    pmr171_js8diag.hurried = s.hurried_slots;
    pmr171_js8diag.slice_max = slice_max;
    pmr171_js8diag.all = all;
    for (unsigned i = 0; i < 4u; i++) {
        pmr171_js8diag.other_slots[i] = s.other_slots[i];
        pmr171_js8diag.other_cut[i] = s.other_cut[i];
        pmr171_js8diag.other_lost[i] = s.other_lost[i];
        pmr171_js8diag.sub_slice[i] = sub_slice[i];
        pmr171_js8diag.sub_dec[i] = sub_dec[i];
    }
}

void Pmr171Js8_Run(uint32_t now, int64_t off, bool tx)
{
    if (!J) return;
    if (!tx) {                                      /* TX has its own dial (split, XIT), and leaves the slots it paused as they are */
        const uint32_t at = rx_at();
        if (all != (pmr171_js8_all != 0)) restart();
        else if (at != rx_was && all) { js8_drop(J); forget(); gen++; }   /* what was heard on the old dial goes, read or not */
        rx_was = at;
        if (!J) return;
    }
    js8_set_offset(J, off + drift);
    diag_tick();
    t_now = (int64_t)now + off + drift;
    if (tx) js8_cut(J, (int64_t)now);              /* TX in a slot: it is dropped, not decoded short */
#ifndef PMR171_RX_ONLY
    if (tx) tx_ms = now;
#endif
    unsigned s = sub;                               /* one push a pass: the lists, the chosen speed's first, then the messages */
    for (unsigned i = 0; i < 4u && !list_pending[s]; i++) s = i;
    if (list_pending[s]) push_list(s);
    else if (qn) push_msg();
    if (!tx && (js8_poll(J, (int64_t)now, NULL) & JS8_EV_DECODE)) busy = true;
    struct js8_msg m;
    for (s = 0; s < 4u && !tx; s++) {
        join.sub = (uint8_t)s;
        while (late[s] && js8_join_kept(&join, late_slot[s], &m)) gave_up(&m, (int64_t)now + off);   /* the inbox first, whatever the links take */
        while (late[s] && qn < JS8_QMSG) {          /* as many as there is room for: a pass sends one */
            late[s] = js8_join_late(&join, late_slot[s], &m);
            if (late[s]) to_links(&m);
        }
    }
    if (tx || !busy) return;                        /* no decode slice while TX is on or on its way */
    const uint32_t c0 = DWT->CYCCNT;
    const int r = js8_decode_step(J, JS8_ROWS, JS8_CAND);
    const uint32_t dc = DWT->CYCCNT - c0;
    if (dc > slice_max) slice_max = dc;
    if (r != JS8_DECODE_MORE) busy = false;
    if (!busy && r < 0) { nread = 0; dec_cyc = 0; return; }
    s = js8_list_sub(J) & 3u;                       /* the speed this decode is of */
    if (dc > sub_slice[s]) sub_slice[s] = dc;
    dec_cyc = dec_cyc + dc < dec_cyc ? UINT32_MAX : dec_cyc + dc;
    if (!busy) {
        if (dec_cyc > sub_dec[s]) sub_dec[s] = dec_cyc;
        dec_cyc = 0;
    }
    join.sub = (uint8_t)s;
    late[s] = false;                                /* this slot's frames come: it asks again at its end */
    int n;
    const struct js8_rx *l = js8_list(J, &n);
    /* each frame as it is found: the searches after the first go on for a while, and an answer has a slot to catch */
    for (; nread < n; nread++) {
        struct js8_air a;
        memcpy(a.text, l[nread].text, sizeof a.text);
        a.i3 = l[nread].i3;
        struct js8_frame f;
        struct sender *const w = &by_next[nread];
        w->call[0] = 0;
        if (js8_frame_unpack(&a, &f) != 0) continue;
        int whole;
        while ((whole = js8_join_add(&join, &f, &l[nread], &m)) >= 2) {   /* pushed out for this frame; 3: it is in the inbox already */
            if (whole == 2) gave_up(&m, (int64_t)now + off);
            to_links(&m);
        }
        const char *const who = js8_join_from(&join, l[nread].hz, l[nread].slot, &w->snr);   /* now: the join moves on before the list does */
        if (who) snprintf(w->call, sizeof w->call, "%s", who);
        if (whole <= 0) continue;
        char reply[JS8_TEXT_LEN];
        const int ar = heard(&m, (int64_t)now + off, reply, sizeof reply);
#ifndef PMR171_RX_ONLY
        if (ar == 1 && reply[0] && s == sub && reply_due(l[nread].slot, now) && heard_reply(m.from, reply, now)) ar_slot = l[nread].slot;   /* one a decode */
#else
        (void)ar;
#endif
        msgs++;
        to_links(&m);
    }
    if (busy) return;
    late[s] = true;                                 /* the next passes tell what this slot gave up on */
    late_slot[s] = s == sub ? js8_slot_of((enum js8_sub)sub, t_now) - 1 : js8_list_slot(J);   /* another speed's may be read a slot late */
    nread = 0;
    list_slot[s] = js8_list_slot(J);
    view(s, l, n);
    list_pending[s] = s == sub || n > 0;            /* the app of test.16 starts its joining anew at a list of another speed */
}

const struct js8_rx *Pmr171Js8_Decodes(int *n, uint32_t *g)
{
    *g = gen;
    *n = J ? nlist : 0;
    return *n ? list : NULL;
}

const struct js8_station *Pmr171Js8_Station(uint32_t *m)
{
    if (m) *m = msgs;
    return J ? &st : NULL;
}

/* the screen's decode list, UTF-8: a frame as JS8Call shows it, the raw air text when it won't unpack */
int Pmr171Js8_Line(int i, char *out, size_t n)
{
    if (!J || i < 0 || i >= nlist) return -1;
    struct js8_air a;
    memcpy(a.text, list[i].text, sizeof a.text);
    a.i3 = list[i].i3;
    struct js8_frame f;
    if (js8_frame_unpack(&a, &f) != 0) { snprintf(out, n, "%s", list[i].text); return 0; }
    char t[64];
    js8_frame_line(&f, t, sizeof t);
    (void)js8_to_utf8(t, out, n);
    return 0;
}

/* who sent frame i of the list, from the frames before it: a later frame's own text has no callsign. NULL not known */
const char *Pmr171Js8_From(int i, int8_t *snr)
{
    if (!J || i < 0 || i >= nlist || !by[i].call[0]) return NULL;
    *snr = by[i].snr;
    return by[i].call;
}

uint32_t Pmr171Js8_SliceMax(void) { return slice_max; }

void Pmr171Js8_SetCtl(uint8_t mode, int16_t offset_ms)
{
    drift = offset_ms;
    uint8_t clk;
    uint32_t utc, cyc;
    const uint8_t now_mode = Pmr171Ft8_State(&clk, &utc, &cyc);
    if (mode) Pmr171Ft8_SetMode((uint8_t)(JS8_MODE_FIRST + mode - 1u));
    else if (now_mode >= JS8_MODE_FIRST && now_mode <= JS8_MODE_FIRST + 3u) Pmr171Ft8_SetMode(0);
}

void Pmr171Js8_Ctl(uint8_t *mode, int16_t *offset_ms)
{
    uint8_t clk;
    uint32_t utc, cyc;
    const uint8_t m = Pmr171Ft8_State(&clk, &utc, &cyc);
    *mode = m >= JS8_MODE_FIRST && m <= JS8_MODE_FIRST + 3u ? (uint8_t)(m - JS8_MODE_FIRST + 1u) : 0u;
    *offset_ms = drift;
}

uint8_t Pmr171Js8_TablePart(uint8_t table, int *at, uint8_t *rows, size_t cap, uint8_t *n, uint16_t *len)
{
    const int total = !J ? 0 : table == OPROTO_JS8_ACTIVITY ? st.nact : table == OPROTO_JS8_HEARTBEATS ? st.nhb : st.ninbox;
    size_t w = 0;
    uint8_t k = 0;
    for (; *at < total && k < 255u; (*at)++, k++) {
        struct oproto_js8_row x = { OPROTO_JS8_NO_CMD, 0, 0, 0, 0, 0, 0, NULL, NULL };
        int64_t t;
        if (table != OPROTO_JS8_INBOX) {
            const struct js8_heard *h = table == OPROTO_JS8_HEARTBEATS ? &st.hb[*at] : &st.act[*at];
            x.snr = h->snr; x.hz = h->hz; x.call = h->call; x.text = h->grid; t = h->last_ms;
        } else {
            const struct js8_mail *b = &st.inbox[*at];
            x.cmd = b->cmd < 0 || b->cmd > 254 ? OPROTO_JS8_NO_CMD : (uint8_t)b->cmd;
            x.flags = b->lost ? 1u : 0u; x.call = b->from; x.text = utf8(b->text); t = b->t_ms;
        }
        x.ncall = (uint8_t)slen(x.call, OPROTO_JS8_CALL_MAX);
        x.ntext = (uint8_t)slen(x.text, OPROTO_JS8_TEXT_MAX);
        x.age_s = t_now > t ? (uint32_t)((t_now - t) / 1000) : 0u;
        const size_t d = oproto_js8_row_put(rows + w, cap - w, &x);
        if (!d) break;
        w += d;
    }
    *n = k;
    *len = (uint16_t)w;
    return *at >= total ? OPROTO_FT8_LAST : 0u;
}

#ifdef PMR171_RX_ONLY
const char *Pmr171Js8_AutoStop(void) { return NULL; }
bool Pmr171Js8_TxView(uint8_t *run, uint8_t *frame, uint8_t *frames, const char **text, bool *autoreply)
{
    (void)run; (void)frame; (void)frames; (void)text; (void)autoreply;
    return false;
}
#else
/* FT8's station (ids 525-530), the GPS grid over it when GPS GRID is on */
static void station(char *call, char *grid)
{
    char t[24];
    Pmr171Ft8_StationText(t, sizeof t);
    char *g = strchr(t, ' ');
    if (g) *g++ = 0;
    snprintf(call, 12, "%.11s", t);
    snprintf(grid, 5, "%.4s", g ? g : "");
    char p[9];
    if (Pmr171Gps_Grid(p, 4) == 4) { memcpy(grid, p, 4); grid[4] = 0; }
}

/* sideband-free: either sideband; a run keeps the sideband it started on */
static bool run_lsb;
static bool ssb_now(void)
{
    return J && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);
}

/* TX on, or a key-up waiting, whoever asked: a message started now is built once TX is off (js8_run_start) */
static bool keyed_now(void) { return ts.txrx_mode == TRX_MODE_TX || ts.ptt_req; }
static void ar_check(void);

int Pmr171Js8_Send(int port, uint8_t action, uint16_t value, const uint8_t *t, uint16_t n)
{
    ar_check();                                 /* first: a stop or a new send would hide a reply's trip or drop */
    if (action == OPROTO_JS8_STOP) { js8_run_stop(&RUN, JS8R_S_LINK); return 0; }
    const uint32_t now = HAL_GetTick();   /* the operator's last, once it is taken: a refused one leaves the watchdog */
    if (action == OPROTO_JS8_AUTO) {
        if (value > OPROTO_JS8_AUTO_MAX) return OPE_BAD_VALUE;
        auto_bits = (uint8_t)value;
        auto_port = port;
        if (value) {   /* the run as it is now: a send that ended before this is no drop */
            ar_off = 0; ar_prev = RUN.run;
        }
        st.set.autoreply = auto_bits;
        op_ms = op_before = now;
        return 0;
    }
    if (action > OPROTO_JS8_CQ) return OPE_BAD_VALUE;
    if (Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_JS8)) return OPE_TX_REFUSED;   /* Crypt on: JS8 isn't sealed */
    if (!ssb_now()) return OPE_TX_REFUSED;
    const int vu_no = Pmr171TxSwitch_VuModeRefused(Pmr171UiKeys_KeyUpHz(), ts.dmod_mode);   /* fix-333-13: with XIT */
    if (vu_no) {
        Pmr171TxRefuse_Note(txr_from_txp((txp_result_t)vu_no));   /* vu-2m-fix: 76 on 2 m; fix-333-11 (review-333-4 L2): the chain's 70 before a run starts, as FT8 */
        return OPE_TX_REFUSED;
    }
    const uint8_t own_no = Pmr171TxCarrier_OwnNo(Pmr171UiKeys_KeyUpHz());
    if (own_no) {                               /* vu-open: 80, sideband there is the microphone's alone */
        Pmr171TxRefuse_Note(own_no);
        return OPE_TX_REFUSED;
    }
    char text[JS8_TEXT_LEN], call[12], grid[5];
    const bool cut = panel && !RUN.autoreply && RUN.run != JS8R_IDLE;
    if (js8_from_utf8(t, n, text, sizeof text) < 0) return OPE_BAD_VALUE;
    station(call, grid);
    if (js8_run_start(&RUN, sub, action, call, grid, value, text, pmr171_ft8_wd, now, keyed_now()) != JS8R_OK) return OPE_BAD_VALUE;
    if (!op_unbuilt) op_before = op_ms;
    op_unbuilt = !RUN.n;
    op_ms = now;
    run_lsb = ts.dmod_mode == DEMOD_LSB;
    run_port = port < 0 && Pmr171UiKeys_KeyLink() ? Pmr171Oproto_KeyPort() : port;   /* link-stops */
    panel = port < 0;
    panel_cut = cut && !panel;
    last_hz = value;
    return 0;
}

void Pmr171Js8_LinkGone(int port)   /* a reply's link is auto_port */
{
    if (port < 0) return;
    if (RUN.run != JS8R_IDLE && (RUN.autoreply ? auto_port : run_port) == port) js8_run_stop(&RUN, JS8R_S_LINK_LOST);
    if (auto_bits && auto_port == port) { auto_bits = 0; st.set.autoreply = 0; }   /* as auto_link, before a new session is in control */
}

void Pmr171Js8_Me(char call[12], char grid[5]) { station(call, grid); }

/* the dial a key-up would use, without XIT: RadioManagement_SwitchTxRx's, the other VFO's on split */
static uint32_t tx_dial(void)
{
    return is_splitmode() ? vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode].dial_value : df.tune_new;
}

const char *Pmr171Js8_PanelSend(uint8_t how, const char *text, uint16_t hz)
{
    char call[12], grid[5];
    station(call, grid);
    if (!js8_run_call_ok(call)) return "No callsign: Settings, FT8 station";
    if (RUN.run != JS8R_IDLE || keyed_now()) return "Not while sending";
    if (!ssb_now()) return "Needs USB or LSB";
    /* now, not at the slot; the key-up asks each again */
    const uint32_t key_hz = txp_tx_hz(tx_dial(), Pmr171UiKeys_XitHz());
    const txp_result_t p = Pmr171TxPolicy_Check(key_hz, ts.dmod_mode);
    if (RadioManagement_IsTxDisabled()) return txr_text(p == TXP_REFUSED_TX_LOCK ? TXR_TX_LOCK : TXR_TX_DISABLED);
    if (p != TXP_OK) return txr_text(txr_from_txp(p));
    const uint8_t own_no = Pmr171TxCarrier_OwnNo(key_hz);
    if (own_no) return txr_text((txr_reason_t)own_no);
    const txpr_reason_t held = (txpr_reason_t)Pmr171TxProtect_KeyUpAnswer();   /* a trip's hold, a hot PA: nothing marked */
    if (held != TXPR_OK) return txr_text(txr_from_txpr(held));
    panel_txr = pmr171_txr_count;
    panel_trip = pmr171_txpr_trip_count;
    const int e = Pmr171Js8_Send(-1, how, hz, (const uint8_t *)text, (uint16_t)strlen(text));
    return e == 0 ? NULL : e == OPE_TX_REFUSED ? "Not with Crypt on" : "JS8 can't send this text";
}

/* fix-363 M1: a finger on a key ends a send at press-down (Pmr171Ft8_Others), and that key's own event comes at its
 * hold or its release, with nothing running any more: it was the stop, so it's taken here and does nothing else */
#define KEY_EVENT_MS 300u                       /* after the release: the event has come by then */
static bool key_ate, key_own;                   /* a key ended a send; one written on the radio */
static uint32_t key_ms;
static void key_ends(uint32_t now, bool was, bool own)
{
    const bool down = Pmr171Keys_Physical() != 0u;
    if (was && RUN.run == JS8R_IDLE && (RUN.stop == JS8R_S_OTHER || RUN.stop == JS8R_S_PTT) && down) { key_ate = true; key_own = own; }
    if (down) key_ms = now;
    else if (key_ate && now - key_ms >= KEY_EVENT_MS) key_ate = false;
}

int Pmr171Js8_PanelKey(unsigned key, int is_long, int on_screen)
{
    if (key_ate && key != UK_TURN && (key_own || (on_screen && key == UK_MENU))) {
        if (!is_long) key_ate = false;          /* a hold's event: its release may bring another */
        return key != UK_PWR;
    }
    if (RUN.run == JS8R_IDLE) return false;
    const bool own = panel && !RUN.autoreply;
    const bool pick = on_screen && !is_long && (key == UK_TURN || key == UK_UD || key == UK_LR);
    if (own ? pick : !(on_screen && key == UK_MENU && !is_long)) return false;
    ar_check();                                 /* first: this stop would hide a reply's trip (review-363 L4) */
    js8_run_stop(&RUN, JS8R_S_LINK);
    return key != UK_PWR;               /* the power key stops it and still does its job */
}

bool Pmr171Js8_PanelEnd(const char **why)
{
    if (panel_cut) {
        panel_cut = false;
        *why = "Stopped: the app sent its own";
        return true;
    }
    if (!panel || RUN.run != JS8R_IDLE) return false;
    panel = false;
    const char *t = NULL;
    if (pmr171_txpr_trip_count != panel_trip) t = txr_text(txr_from_txpr((txpr_reason_t)pmr171_txpr_trip_last));
    else if (pmr171_txr_count != panel_txr) t = txr_text((txr_reason_t)pmr171_txr_last);
    switch (RUN.stop) {
    case JS8R_S_DONE:     *why = NULL; break;
    case JS8R_S_REFUSED:  *why = t && t[0] ? t : "TX refused"; break;
    case JS8R_S_ENDED:    *why = t && t[0] ? t : "TX dropped"; break;
    case JS8R_S_PTT:
    case JS8R_S_OTHER:    *why = "Stopped by PTT or a key"; break;
    case JS8R_S_WATCHDOG: *why = "Stopped: the TX watchdog"; break;
    case JS8R_S_LATE:     *why = "Stopped: missed its slot"; break;
    case JS8R_S_MODE:     *why = "Stopped: the mode changed"; break;
    default:              *why = "Stopped"; break;
    }
    return true;
}

/* a reply js8_station_heard made: only while the setting is on, the link that set it holds control, the operator's
 * watchdog has time left and nothing sends; the same start, TX check and stops as the link's, never queued or retried */
/* an automatic reply's own key-up tripped (a trip counted since it), or its send refused or dropped: the automatic
 * replies off. Another source's trip or refusal, the link's own JS8 sends, CAT's idle unkey and a trip while a reply
 * waits for its slot leave them on (the owner's Q118). A refusal only names the reason, and only the reply's own: noted
 * since its key-up when that was refused, or in the pass TX dropped, not one of another key-up before it */
static void ar_check(void)
{
    const uint8_t was = ar_prev;
    ar_prev = RUN.run;
    /* the operator's PTT stopped a reply, waiting ones too: not a trip, but the next query heard would key again. The
     * press may land after this check, and the send tick end the reply: the next check finds it ended in that pass */
    if (auto_bits && RUN.autoreply && (RUN.run != JS8R_IDLE || was != JS8R_IDLE) && Pmr171PttStop_Taken()) {
        ar_why = TXR_NONE;
        ar_ref = AR_PTT;
        ar_off = 1;
        auto_bits = 0;
        st.set.autoreply = 0;
        if (RUN.run != JS8R_IDLE) js8_run_stop(&RUN, JS8R_S_OTHER);
        ar_prev = JS8R_IDLE;
        return;
    }
    if (!auto_bits || !RUN.autoreply || (was < JS8R_KEYING && RUN.run < JS8R_KEYING)) return;
    if (RUN.run == JS8R_SENDING && ts.txrx_mode == TRX_MODE_TX) ar_txr_at = pmr171_txr_count;   /* TX still on: another's */
    const bool trip = pmr171_txpr_trip_count != ar_trip_at, ref = ar_asked && pmr171_txr_count != ar_txr_at;
    const bool drop = RUN.run == JS8R_IDLE && (RUN.stop == JS8R_S_REFUSED || RUN.stop == JS8R_S_ENDED);
    if (!(trip && RUN.run >= JS8R_KEYING) && !drop) return;   /* a trip after the reply ended isn't its own */
    ar_why = (uint8_t)(trip ? txr_from_txpr((txpr_reason_t)pmr171_txpr_trip_last) : ref ? (txr_reason_t)pmr171_txr_last : TXR_NONE);
    ar_ref = !trip && (ref || RUN.stop == JS8R_S_REFUSED);
    ar_off = 1;
    auto_bits = 0;
    st.set.autoreply = 0;
    if (RUN.run != JS8R_IDLE && RUN.autoreply) {   /* a reply waiting for its slot or on the air stops too */
        js8_run_stop(&RUN, ar_ref ? JS8R_S_REFUSED : JS8R_S_ENDED);
        ar_prev = JS8R_IDLE;                        /* its stop is this one, not a drop for the next check */
    }
}

static bool auto_reply(const char *reply, uint32_t now)   /* true: it started */
{
    ar_check();
    if (!auto_bits || RUN.run != JS8R_IDLE || !ssb_now() || !Pmr171Oproto_InControl(auto_port)
        || now - op_ms >= (uint32_t)pmr171_ft8_wd * 60000u) return false;
    char call[12], grid[5];
    station(call, grid);
    if (js8_run_start(&RUN, sub, JS8R_TEXT, call, grid, last_hz, reply, pmr171_ft8_wd, op_ms, keyed_now()) != JS8R_OK) return false;
    RUN.autoreply = 1; panel = false; run_lsb = ts.dmod_mode == DEMOD_LSB;
    return true;
}

/* the reply to a message heard from from: one a station in 5 minutes, counted when it starts. True: it started */
static bool heard_reply(const char *from, const char *reply, uint32_t now)
{
    if (!js8_reply_ok(&ar_sent, from, now) || !auto_reply(reply, now)) return false;
    js8_reply_sent(&ar_sent, from, now);
    return true;
}

int Pmr171Js8_TxMsg(struct oproto_msg *m)
{
    m->type = OP_JS8_TX;
    m->u.js8_tx.run = RUN.run;
    m->u.js8_tx.frame = (uint8_t)(RUN.n ? RUN.i + 1u : 0u);
    m->u.js8_tx.frames = RUN.n;
    m->u.js8_tx.stop = RUN.stop;
    m->u.js8_tx.flags = (uint8_t)((RUN.autoreply ? OPROTO_JS8_TX_AUTO : 0u) | ((unsigned)auto_bits << OPROTO_JS8_TX_AUTO_SHIFT));
    m->u.js8_tx.hz = RUN.hz;
    m->u.js8_tx.wd_s = (uint16_t)js8_run_wd_left(&RUN, HAL_GetTick());
    const char *t = utf8(RUN.text);
    m->u.js8_tx.len = (uint16_t)slen(t, OPROTO_JS8_TEXT_MAX);
    m->u.js8_tx.text = (const uint8_t *)t;
    return true;
}

bool Pmr171Js8_Keyed(void) { return js8_run_keyed(&RUN); }
bool Pmr171Js8_Unkeys(void) { return RUN.unkey != 0u; }
_Bool Pmr171Js8_Sending(void) { return RUN.run != JS8R_IDLE; }
void Pmr171Js8_TxHz(uint16_t *from_hz, uint16_t *to_hz) { *from_hz = RUN.hz; *to_hz = (uint16_t)(RUN.hz + 250u); }   /* Ultra's eight tones: 220 Hz */
uint8_t Pmr171Js8_TxAudio(void) { return tx_audio == 2u && tx_done ? 1u : tx_audio; }
uint32_t Pmr171Js8_TxFill(float *out, uint32_t n)
{
    const uint32_t got = js8_tx_fill(&tx, out, n);
    if (got < n) tx_done = 1;
    return got;
}

const char *Pmr171Js8_AutoStop(void)
{
    if (!ar_off) return NULL;
    const char *t = txr_text((txr_reason_t)ar_why);
    return t[0] ? t : ar_ref == AR_PTT ? "PTT stopped one" : ar_ref ? "TX refused" : "TX dropped";
}

bool Pmr171Js8_TxView(uint8_t *run, uint8_t *frame, uint8_t *frames, const char **text, bool *autoreply)
{
    if (RUN.run == JS8R_IDLE || !RUN.n) return false;
    *run = RUN.run;
    *frame = (uint8_t)(RUN.i + 1u);
    *frames = RUN.n;
    *text = utf8(RUN.text);
    *autoreply = RUN.autoreply != 0;
    return true;
}

/* as the FT8 glue's send_tick: the key-up asked through the TX check, the samples at the TX path's rate */
/* the link that set the automatic replies gave control up, lost it or went (a pulled cable too): they go off with it, and
   a control that comes back starts with them off. A reply under way ends by its own link_up. */
static void auto_link(void)
{
    if (!auto_bits || Pmr171Oproto_InControl(auto_port)) return;
    auto_bits = 0;
    st.set.autoreply = 0;
}

void Pmr171Js8_SendTick(uint32_t now, int64_t off)
{
    auto_link();
    ar_check();
    if (RUN.run != JS8R_IDLE && (!ssb_now() || RUN.sub != sub || (ts.dmod_mode == DEMOD_LSB) != run_lsb)) js8_run_stop(&RUN, JS8R_S_MODE);
    const bool was = RUN.run != JS8R_IDLE, own = panel && !RUN.autoreply;
    const uint8_t o = Pmr171Ft8_Others();
    static uint32_t erases;
    const bool wait = RadioManagement_TxWait(&erases);   /* first: it drops a request from before an erase's end */
    const struct js8_run_in in = {
        .wait = wait,
        .utc_ms = (int64_t)now + off + drift, .ms = now, .tx_on = ts.txrx_mode == TRX_MODE_TX, .pending = ts.ptt_req,
        .audio_done = tx_done, .ptt = Pmr171PttStop_Taken(), .other = (o & 1u) != 0u,
        .link_up = (uint8_t)(RUN.autoreply ? Pmr171Oproto_InControl(auto_port) : run_port < 0 || Pmr171Oproto_InControl(run_port)), .other_tx = (o & 2u) != 0u,
    };
    uint32_t lead = 0;
    const enum js8r_act act = js8_run_tick(&RUN, &in, &lead);
    if (op_unbuilt && (RUN.n || RUN.run == JS8R_IDLE)) {   /* a text that didn't build leaves the watchdog, as one refused at once */
        if (!RUN.n && RUN.stop == JS8R_S_REFUSED) op_ms = op_before;
        op_unbuilt = false;
    }
    switch (act) {
    case JS8R_KEY:
        tx_done = 0;
        tx_audio = 1;                               /* silence, not the PC's audio, while keyed for a send */
        if (RUN.autoreply) {                        /* a reply's counts start at its own key-up (q118-own-trip) */
            ar_trip_at = pmr171_txpr_trip_count;
            ar_txr_at = pmr171_txr_count;
        }
        ar_asked = !RadioManagement_IsTxDisabled()  /* as CAT TX; otherwise no TX shows and js8_run stops, refused */
                && !Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_JS8);   /* Crypt on: automatic replies too */
        if (ar_asked)
            RadioManagement_Request_TxOn();         /* the TX check again in RadioManagement_SwitchTxRx */
        break;
    case JS8R_AUDIO: {
        const struct js8_air *f = js8_run_frame(&RUN);
        if (js8_tx_prepare(&tx, (enum js8_sub)RUN.sub, f->text, f->i3, (float)RUN.hz, AUDIO_SAMPLE_RATE, lead) == 0) {
            js8_tx_sideband(&tx, run_lsb);           /* sideband-free: USB's RF order on LSB */
            __DSB();
            tx_audio = 2;
        } else
            js8_run_stop(&RUN, JS8R_S_DONE);        /* doesn't encode: unkeyed next pass */
        break;
    }
    case JS8R_UNKEY:
        tx_audio = 1;                               /* silence until TX is off: never the PC's audio */
        RadioManagement_Request_TxOff();
        break;
    default:
        break;
    }
    if (js8_run_audio_free(&RUN, &in)) tx_audio = 0;
    key_ends(now, was, own);
    /* JS8_TX to the links when it changes (the watchdog by the minute, the automatic reply bits too) */
    const uint16_t wd_min = (uint16_t)((js8_run_wd_left(&RUN, now) + 59u) / 60u);
    if (pushed_tx.run != RUN.run || pushed_tx.i != RUN.i || pushed_tx.n != RUN.n || pushed_tx.stop != RUN.stop
        || pushed_tx.autob != auto_bits || pushed_tx.wd_min != wd_min || strcmp(pushed_tx.text, RUN.text) != 0) {
        struct oproto_msg m;
        Pmr171Js8_TxMsg(&m);
        if (Pmr171Oproto_PushFt8(&m) != 0) {        /* -1: no link wants it; else wait for room */
            pushed_tx.run = RUN.run; pushed_tx.i = RUN.i; pushed_tx.n = RUN.n; pushed_tx.stop = RUN.stop;
            pushed_tx.autob = auto_bits; pushed_tx.wd_min = wd_min;
            memcpy(pushed_tx.text, RUN.text, sizeof pushed_tx.text);
        }
    }
}
#endif
