/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 messages written on the radio itself (js8_compose.h). On the radio its text and tables
 * are in flash sectors 8-9 (bank2.h's rule; the firmware's Makefile, ROOM_B2): main loop only. */
#include <stdio.h>
#include <string.h>
#include "js8_compose.h"
#include "js8_run.h"
#include "uikeys.h"

#define MSG_BUSY "Not while sending"
#define MSG_GUESS "No such word: MODE, or \u25b6 takes it"   /* the guess on the screen isn't the word typed */
#define HZ_GAP 10u   /* kept clear beside a station heard */
/* JS8Call's groups, each one directed frame (test_js8_compose packs them all) */
static const char GROUPS[][10] = { "@JS8NET", "@NET", "@RAGCHEW", "@EMCOMM", "@ARES", "@RACES", "@SKYWARN", "@SOTA", "@POTA", "@QRP" };
#define FIXED 4u     /* CQ, HB, @ALLCALL, free text */
#define N_GROUPS (sizeof GROUPS / sizeof GROUPS[0])
static const char ANSWER[JS8C_ANSWERS][8] = { "SNR", "HEARING", "INFO", "GRID", "73", "AGN?" };

static bool no_text(const struct js8c *c) { return !strcmp(c->to, "CQ") || !strcmp(c->to, "HB"); }
static bool a_station(const struct js8c *c) { return c->to[0] && c->to[0] != '@' && !no_text(c); }

/* the k-th station heard, newest first; NULL past the last */
static const struct js8_heard *heard(const struct js8c_in *in, unsigned k)
{
    if (!in->st || k >= (unsigned)in->st->nact) return NULL;
    for (int i = 0; i < in->st->nact; i++) {
        const struct js8_heard *a = &in->st->act[i];
        unsigned newer = 0;
        for (int j = 0; j < in->st->nact; j++) {
            const struct js8_heard *b = &in->st->act[j];
            newer += b->last_ms > a->last_ms || (b->last_ms == a->last_ms && j < i);
        }
        if (newer == k) return a;
    }
    return NULL;
}

static unsigned base_n(const struct js8c_in *in) { return FIXED + (in->st ? (unsigned)in->st->nact : 0u) + (unsigned)N_GROUPS; }
static const char *base_row(const struct js8c_in *in, unsigned i, const struct js8_heard **h)
{
    const unsigned na = in->st ? (unsigned)in->st->nact : 0u;
    *h = NULL;
    if (i < FIXED) return i == 0 ? "CQ" : i == 1 ? "HB" : i == 2 ? "@ALLCALL" : "";
    if (i < FIXED + na) {
        *h = heard(in, i - FIXED);
        return *h ? (*h)->call : "";
    }
    i -= FIXED + na;
    return i < N_GROUPS ? GROUPS[i] : "";
}

static bool listed(const struct js8c_in *in, const char *to)
{
    const struct js8_heard *h;
    for (unsigned i = 0, n = base_n(in); i < n; i++) if (!strcmp(base_row(in, i, &h), to)) return true;
    return false;
}
/* a row of its own, above the stations heard, for one that isn't among them: who it goes to, or the station of the decode
 * it was opened on, whose message may still be arriving. NULL none */
static const char *extra(const struct js8c *c, const struct js8c_in *in)
{
    return !listed(in, c->to) ? c->to : c->row.call[0] && !listed(in, c->row.call) ? c->row.call : NULL;
}

unsigned js8c_to_n(const struct js8c *c, const struct js8c_in *in) { return base_n(in) + (extra(c, in) != NULL); }

const char *js8c_to_row(const struct js8c *c, const struct js8c_in *in, unsigned i, const struct js8_heard **h)
{
    const char *const x = i >= FIXED ? extra(c, in) : NULL;
    if (!x || i > FIXED) return base_row(in, i - (x != NULL), h);
    *h = !strcmp(x, c->row.call) ? &c->row : NULL;
    return x;
}

unsigned js8c_to_at(const struct js8c *c, const struct js8c_in *in)
{
    const struct js8_heard *h;
    for (unsigned i = 0, n = js8c_to_n(c, in); i < n; i++)
        if (!strcmp(js8c_to_row(c, in, i, &h), c->to)) return i;
    return 0;                                /* not reached: extra() lists whoever it is */
}

uint8_t js8c_speed(const struct js8c *c, const struct js8c_in *in)
{
    if (!c->to[0]) return in->sub;
    if (!strcmp(c->row.call, c->to)) return c->row.sub;
    for (int i = 0; in->st && i < in->st->nact; i++) if (!strcmp(in->st->act[i].call, c->to)) return in->st->act[i].sub;
    return in->sub;
}

/* ---- the audio offset ---- */
static bool near_hz(const struct js8c_in *in, uint16_t hz, uint16_t h, uint8_t theirs)   /* h: a signal of that speed */
{
    static const uint8_t WIDTH[4] = { 50, 80, 160, 25 };   /* the eight tones, Hz: Normal, Fast, Turbo, Slow */
    return h > hz ? (unsigned)(h - hz) < WIDTH[in->sub & 3u] + HZ_GAP : (unsigned)(hz - h) < WIDTH[theirs & 3u] + HZ_GAP;
}
const char *js8c_near(const struct js8c_in *in, uint16_t hz)
{
    for (int i = 0; in->st && i < in->st->nact; i++) if (near_hz(in, hz, in->st->act[i].hz, in->st->act[i].sub)) return in->st->act[i].call;
    for (int i = 0; in->st && i < in->st->nhb; i++) if (near_hz(in, hz, in->st->hb[i].hz, in->st->hb[i].sub)) return in->st->hb[i].call;
    for (int i = 0; i < in->nrx; i++) if (near_hz(in, hz, in->rx[i].hz, in->rx[i].sub)) return "a station";
    return NULL;
}
/* when someone was last heard where a message at hz would go: INT64_MIN nobody, INT64_MAX in the last slot */
static int64_t heard_at(const struct js8c_in *in, uint16_t hz)
{
    int64_t t = INT64_MIN;
    for (int i = 0; i < in->nrx; i++) if (near_hz(in, hz, in->rx[i].hz, in->rx[i].sub)) return INT64_MAX;
    for (int i = 0; in->st && i < in->st->nact; i++) if (in->st->act[i].last_ms > t && near_hz(in, hz, in->st->act[i].hz, in->st->act[i].sub)) t = in->st->act[i].last_ms;
    for (int i = 0; in->st && i < in->st->nhb; i++) if (in->st->hb[i].last_ms > t && near_hz(in, hz, in->st->hb[i].hz, in->st->hb[i].sub)) t = in->st->hb[i].last_ms;
    return t;
}
/* the offset nearest the middle where nobody was heard; a heartbeat's in JS8Call's heartbeat sub-channel, 500 to 1000 Hz,
 * anything else above it. With every one taken, the one heard longest ago */
static void own_hz(struct js8c *c, const struct js8c_in *in)
{
    if (c->hz_set) return;
    const bool hb = !strcmp(c->to, "HB");
    const uint16_t lo = hb ? 500u : 1000u, hi = hb ? 950u : 2500u, mid = hb ? 750u : 1500u;
    if (c->hz >= lo && c->hz <= hi && !js8c_near(in, c->hz)) return;
    c->hz = mid;
    int64_t best = INT64_MAX;
    for (uint16_t d = 0; d <= 1000u && best != INT64_MIN; d = (uint16_t)(d + 10u))
        for (int up = 1; up >= 0; up--) {
            const uint16_t hz = (uint16_t)(up ? mid + d : mid - d);
            if (hz < lo || hz > hi) continue;
            const int64_t t = heard_at(in, hz);
            if (t < best) { best = t; c->hz = hz; }
        }
}

void js8c_ready_row(unsigned i, char *out, size_t n)
{
    const char *why;
    if (i < JS8C_ANSWERS) snprintf(out, n, "%s", ANSWER[i]);
    else (void)js8c_acall(i - JS8C_ANSWERS, false, out, n, &why);
}

unsigned js8c_seconds(const struct js8c_in *in, unsigned frames)
{
    return frames * js8_sub((enum js8_sub)in->sub)->period_ms / 1000u;
}

/* the page being written, the offset's page or not */
static uint8_t page(const struct js8c *c) { return c->state == JS8C_HZ ? c->back : c->state; }

/* what goes in front of the text t so our callsign goes with it: "DE Q9YOU ", or "DE " when t starts with it, as JS8 takes
 * a callsign off the front; "" when it goes anyway. Twice at the front it wouldn't: js8c_text takes one off, js8_build the next */
static void front(const struct js8c_in *in, const char *t, char out[JS8_CALL_LEN + 4])
{
    out[0] = 0;
    if (!in->call[0]) return;
    const size_t m = js8_text_mine(in->call, t);
    if (!(m && js8_text_mine(in->call, t + m)) && (js8_text_look((enum js8_sub)in->sub, in->call, t) & JS8_LOOK_NAMED)) return;
    if (m) snprintf(out, 4, "DE ");
    else snprintf(out, JS8_CALL_LEN + 4, "DE %.11s ", in->call);
}
void js8c_front(const struct js8c *c, const struct js8c_in *in, char out[JS8_CALL_LEN + 4])
{
    char b[JS8C_OUT];
    out[0] = 0;
    if (c->to[0]) return;                    /* to someone: the frame carries our callsign */
    snprintf(b, sizeof b, "%s%s", c->ed->text, t9_pending(c->ed));
    size_t s = 0;
    while (b[s] == ' ') s++;
    front(in, b + s, out);
}

uint8_t js8c_text(const struct js8c *c, const struct js8c_in *in, char *out, size_t n, const char **why)
{
    const uint8_t state = page(c);
    char b[JS8C_OUT], f[JS8_CALL_LEN + 4];
    *why = NULL;
    out[0] = 0;
    if (!in->call[0]) { *why = "No callsign: Settings, FT8 station"; return 0; }
    if (no_text(c)) {
        if (state == JS8C_READY) { *why = "CQ and HB carry no text"; return 0; }
        const bool cq = c->to[0] == 'C';
        snprintf(out, n, "%s%s%s", cq ? "CQ CQ CQ" : "HEARTBEAT", in->grid[0] ? " " : "", in->grid);
        return cq ? JS8R_CQ : JS8R_HB;
    }
    if (state != JS8C_READY) {               /* the text typed, the word pending on its end */
        if (c->noword) { *why = MSG_GUESS; return 0; }
        snprintf(b, sizeof b, "%s%s", c->ed->text, t9_pending(c->ed));
        size_t l = strlen(b), s = 0;
        while (l && b[l - 1] == ' ') b[--l] = 0;
        while (b[s] == ' ') s++;
        if (!b[s]) { *why = "Nothing typed yet"; return 0; }
        memmove(b, b + s, l - s + 1);
    } else if (c->ready >= JS8C_ANSWERS) {
        if (!js8c_acall(c->ready - JS8C_ANSWERS, true, b, sizeof b, why)) return 0;
    } else {
        const struct js8_heard *h = NULL;
        if (!c->to[0]) { *why = "Pick who it goes to first"; return 0; }
        switch (c->ready) {
        case 0:
            for (unsigned k = 0; a_station(c) && (h = heard(in, k)) != NULL && strcmp(h->call, c->to); k++) { }
            if (!h && c->row.call[0] && !strcmp(c->row.call, c->to)) h = &c->row;   /* its message is still arriving: the decode's */
            if (!h) { *why = "No report: not a station heard"; return 0; }
            snprintf(b, sizeof b, "SNR %+d", h->snr > JS8_SNR_MAX ? JS8_SNR_MAX : h->snr < JS8_SNR_MIN ? JS8_SNR_MIN : (int)h->snr);
            break;
        case 1: {
            size_t l = (size_t)snprintf(b, sizeof b, "HEARING");
            for (unsigned k = 0, m = 0; m < 3u && (h = heard(in, k)) != NULL; k++)   /* three, as the automatic reply */
                if (strcmp(h->call, c->to)) { l += (size_t)snprintf(b + l, sizeof b - l, " %s", h->call); m++; }
            if (l == 7u) { *why = "No other station heard yet"; return 0; }
            break;
        }
        case 2: snprintf(b, sizeof b, "INFO %s", in->model); break;
        case 3:
            if (!in->grid[0]) { *why = "No grid: Settings, FT8 station or GPS"; return 0; }
            snprintf(b, sizeof b, "GRID %s", in->grid);
            break;
        default: snprintf(b, sizeof b, "%s", ANSWER[c->ready]); break;
        }
    }
    f[0] = 0;
    if (!c->to[0]) front(in, b, f);
    const int w = snprintf(out, n, "%s%s%s%s", c->to, c->to[0] ? " " : "", f, b);
    if (w < 0 || (size_t)w >= n) { out[0] = 0; *why = "Too long for JS8"; return 0; }
    if (js8_text_look((enum js8_sub)in->sub, in->call, out) & JS8_LOOK_NUM) { out[0] = 0; *why = "SNR goes from -30 to +31"; return 0; }
    if (!f[0]) {                             /* our call on the front doesn't go: nor is it shown as going */
        const size_t m = js8_text_mine(in->call, out);
        if (m) memmove(out, out + m, strlen(out + m) + 1);
    }
    return JS8R_TEXT;
}

/* everyday words offered before the list's own, the most used first: those neither JS8Call's list nor t9's radio words
 * have, and those a code or a rare word came before (THE after VID, OLD after OJE, HI past the sixteenth) */
static const char COMMON[] = "THE TO IN IS IT YOU ON AS AT HE BE WE HAVE OR AN SO DO MY UP YOUR CAN HOW WHO HIS IF HAS NO SHE ITS SEE US GO "
                             "HI AM PM OLD GOT NET YES LOW HIGH END RAIN NIGHT FIND LINE CAT SON RUN RST QRP ES FB YL GE CUL AR RETIRED "
                             "TOO SET OH MIND BODY HIT DATA "
                             "ACTION RE TERM HOT OK EAT CANNOT HATE QUALITY TERMS STAFF ONES EARTH SEA SIR ACCESS ETC VIA CONTENT";
unsigned js8c_words(const uint8_t *seq, unsigned n, char (*out)[T9_WORD_MAX + 1], unsigned max, bool stem)
{
    unsigned m = 0;
    for (const char *p = COMMON; !stem && *p && m < max;) {
        const size_t l = strcspn(p, " ");
        size_t i = 0;
        if (l == n) while (i < l && t9_key_of(p[i]) == seq[i]) i++;
        if (l == n && i == l) { memcpy(out[m], p, l); out[m++][l] = 0; }
        p += l + (p[l] == ' ');
    }
    return m + js8_words_keys(seq, n, out + m, max - m, stem);
}

/* what would go changed: the count is owed again */
static void changed(struct js8c *c, const struct js8c_in *in) { c->frames = 0; c->dirty = 1; c->dirty_ms = in->ms; }

/* the draft follows the entry; a guess the radio called wrong isn't part of it */
static void keep(struct js8c *c)
{
    if (c->ed->alpha != T9_ALPHA_JS8) return;   /* A-CALL's editor has it: the draft is already as it was */
    snprintf(c->draft, sizeof c->draft, "%s%s", c->ed->text, c->noword ? "" : t9_pending(c->ed));
    c->t9mode = (uint8_t)c->ed->mode;
}

/* the entry on the draft: A-CALL's editor may have used it since */
static void edit(struct js8c *c)
{
    t9_open(c->ed, T9_ALPHA_JS8, (t9_mode_t)c->t9mode, c->draft);
    c->ed->words = c->words;
    c->hc_len = 0;
    c->noword = 0;
}

static void go(struct js8c *c, const struct js8c_in *in, uint8_t state)
{
    if (c->state == JS8C_EDIT) {
        keep(c);
        if (c->noword && !no_text(c)) c->msg = "The word not found was left out";
        c->noword = 0;
    }
    c->state = state;
    if (state == JS8C_EDIT) edit(c);
    changed(c, in);
}

void js8c_init(struct js8c *c, t9_t *ed, unsigned (*words)(const uint8_t *, unsigned, char (*)[T9_WORD_MAX + 1], unsigned, bool))
{
    memset(c, 0, sizeof *c);
    c->ed = ed;
    c->words = words;
}

void js8c_close(struct js8c *c)
{
    if (c->state == JS8C_EDIT) keep(c);
    c->state = JS8C_LIST;
    c->noword = 0;
}

void js8c_open(struct js8c *c, const struct js8c_in *in, const char *call, int8_t snr, bool answers)
{
    c->msg = in->busy ? MSG_BUSY : NULL;
    if (in->busy) return;
    const bool known = call && call[0] && call[0] != '<' && strlen(call) < sizeof c->to && js8_call_valid(call);
    snprintf(c->to, sizeof c->to, "%s", known ? call : "CQ");
    snprintf(c->row.call, sizeof c->row.call, "%s", known ? call : "");
    c->row.snr = snr;
    c->row.sub = in->sub;
    own_hz(c, in);
    go(c, in, known && answers ? JS8C_READY : JS8C_TO);
}

void js8c_sent(struct js8c *c)
{
    c->draft[0] = 0;
    c->hc_len = 0;
    if (c->state == JS8C_EDIT) edit(c);
}

/* the next station heard, in place of the one this key put in just before */
static bool put_call(struct js8c *c, const struct js8c_in *in)
{
    t9_t *const e = c->ed;
    t9_commit(e);
    unsigned k = 0;
    if (c->hc_len && c->hc_at + c->hc_len == e->len) {
        k = c->hc + 1u;
        e->len = c->hc_at;
        e->text[e->len] = 0;
    }
    c->hc_len = 0;
    const struct js8_heard *h = heard(in, k);
    if (!h) h = heard(in, k = 0);
    if (!h) { c->msg = "No station heard yet"; return false; }
    const uint8_t at = e->len;
    char b[JS8_CALL_LEN + 1];
    snprintf(b, sizeof b, "%s%s", at && e->text[at - 1u] != ' ' ? " " : "", h->call);
    if (!t9_put(e, b)) { c->msg = "No room for the callsign"; return false; }
    c->hc = (uint8_t)k;
    c->hc_at = at;
    c->hc_len = (uint8_t)strlen(b);
    return true;
}

static enum js8c_act edit_key(struct js8c *c, const struct js8c_in *in, unsigned key, bool is_long, int arg)
{
    t9_t *const e = c->ed;
    int k = -1;
    if (in->busy) { c->msg = MSG_BUSY; return JS8C_DONE; }
    if (no_text(c)) { c->msg = "CQ and HB carry no text"; return JS8C_DONE; }
    if (e->alpha != T9_ALPHA_JS8) edit(c);
    /* the guess on the screen isn't the word typed: nothing may put it in the text but the key that takes it */
    if (c->noword && ((key == UK_DOT && !is_long) || (key == UK_NUM && (is_long || arg == 0)))) { c->msg = MSG_GUESS; return JS8C_DONE; }
    if (key == UK_DOT && !is_long) {
        if (put_call(c, in)) { keep(c); changed(c, in); }
        return JS8C_DONE;
    }
    if (key == UK_LR && arg < 0 && is_long) {
        const bool had = e->len || t9_pending(e)[0];
        c->draft[0] = 0;
        edit(c);
        if (had) changed(c, in);
        return JS8C_DONE;
    }
    if (key == UK_CHAR && arg != '\b') {      /* usb-kbd: a USB keyboard's character, after what the keypad has pending */
        const char s[2] = { arg >= 'a' && arg <= 'z' ? (char)(arg - 'a' + 'A') : (char)arg, '\0' };
        if (c->noword) { c->msg = MSG_GUESS; return JS8C_DONE; }
        if (!t9_put(e, s)) c->msg = t9_left(e) <= 0 ? "The message is full" : "JS8 has no such character";
        keep(c);
        changed(c, in);
        return JS8C_DONE;
    }
    if (key == UK_NUM && arg >= 0 && arg <= 9) k = arg;
    else if ((key == UK_TURN || key == UK_UD) && arg != 0) k = (key == UK_TURN) == (arg > 0) ? T9_KNEXT : T9_KPREV;
    else if (key == UK_LR && arg > 0) k = t9_pending(e)[0] ? T9_KACCEPT : T9_KSPACE;
    else if ((key == UK_LR && arg < 0) || key == UK_CHAR) k = T9_KDEL;
    else if (key == UK_MODE && !is_long) k = T9_KMODE;
    if (k < 0) { c->msg = "That key does nothing here"; return JS8C_DONE; }
    if (k == T9_KMODE && c->noword) {        /* a word the list hasn't is typed whole in letters: the wrong guess goes first */
        keep(c);
        c->t9mode = (uint8_t)T9_MULTITAP;
        edit(c);
        changed(c, in);
        c->msg = "Type that word in letters";
        return JS8C_DONE;
    }
    bool ok;
    const uint8_t was = c->noword;
    if (key == UK_NUM && is_long) {          /* held: the digit itself, in any mode */
        const char d[2] = { (char)('0' + k), 0 };
        t9_commit(e);
        ok = t9_put(e, d);
    } else
        ok = t9_key(e, k, in->ms);
    /* 2, a number no word goes on with: every guess after it is short a letter, until it's taken as it stands, cut or
     * dropped. 1, the knob past the last guess: another guess or number ends it */
    if (ok && (k == T9_KACCEPT || k == T9_KSPACE || k == T9_KDEL || was == 1u)) c->noword = 0;
    if (e->mode == T9_PREDICT && t9_pending(e)[0]) {
        if (k == T9_KNEXT && (!ok || e->pick == 0)) { if (!was) c->noword = 1u; c->msg = "No other word: MODE for letters"; }
        else if (key == UK_NUM && !ok && t9_left(e) > 0) c->noword = 2u;
    }
    if (c->noword != was && !ok) { keep(c); changed(c, in); }
    if (!ok) {
        if (!c->msg) c->msg = key == UK_NUM ? (t9_left(e) <= 0 ? "No room: 96 characters" : "No word: MODE for letters") : "Nothing to change";
    } else {
        keep(c);
        if (k != T9_KMODE) changed(c, in);
    }
    return JS8C_DONE;
}

/* the offset's page: the knob 10 Hz, left and right 50; MENU a clear one, the knob pressed back */
static enum js8c_act hz_key(struct js8c *c, const struct js8c_in *in, unsigned key, bool is_long, int arg)
{
    if (in->busy) { c->msg = MSG_BUSY; return JS8C_DONE; }
    if (key == UK_ENC) { go(c, in, c->back); return JS8C_DONE; }
    if (key == UK_MENU) {
        c->hz_set = false;
        c->hz = 0;
        own_hz(c, in);
        c->msg = js8c_near(in, c->hz) ? "None is clear" : "A clear one";
        return JS8C_DONE;
    }
    int d = 0;
    if ((key == UK_TURN || key == UK_UD) && !is_long) d = 10 * arg;
    else if (key == UK_LR && !is_long) d = arg > 0 ? 50 : -50;
    if (!d) { c->msg = "That key does nothing here"; return JS8C_DONE; }
    int hz = c->hz + d;
    if (hz < (int)JS8R_HZ_MIN || hz > (int)JS8R_HZ_MAX) {
        hz = d < 0 ? (int)JS8R_HZ_MIN : (int)JS8R_HZ_MAX;
        c->msg = "From 200 to 2900 Hz";
    }
    c->hz = (uint16_t)hz;
    c->hz_set = true;
    return JS8C_DONE;
}

enum js8c_act js8c_key(struct js8c *c, const struct js8c_in *in, unsigned key, bool is_long, int arg)
{
    c->msg = NULL;
    if (c->state == JS8C_LIST || key == UK_PWR) return JS8C_PASS;
    if ((key == UK_ENC || key == UK_MENU) && is_long) {      /* back a page; the draft stays */
        go(c, in, c->state == JS8C_TO ? JS8C_LIST : c->state == JS8C_HZ ? c->back : JS8C_TO);
        return JS8C_DONE;
    }
    if (key == UK_AB && !is_long) {                          /* the audio offset, and back */
        if (in->busy) { c->msg = MSG_BUSY; return JS8C_DONE; }
        if (c->state == JS8C_HZ) { go(c, in, c->back); return JS8C_DONE; }
        c->back = c->state;
        go(c, in, JS8C_HZ);
        return JS8C_DONE;
    }
    if (c->state == JS8C_HZ) return hz_key(c, in, key, is_long, arg);
    if (key == UK_ENC || key == UK_MENU) {
        if (in->busy) { c->msg = MSG_BUSY; return JS8C_DONE; }
        if (key == UK_MENU) {                                /* the ready answers, or from them to the text */
            if (c->state == JS8C_READY) go(c, in, JS8C_EDIT);
            else if (no_text(c)) c->msg = "CQ and HB carry no text";
            else go(c, in, JS8C_READY);
            return JS8C_DONE;
        }
        if (c->state == JS8C_TO) { go(c, in, JS8C_EDIT); return JS8C_DONE; }
        char b[JS8C_OUT];
        if (c->state == JS8C_EDIT && c->ed->alpha != T9_ALPHA_JS8) edit(c);
        const uint8_t how = js8c_text(c, in, b, sizeof b, &c->msg);
        if (!how) return JS8C_DONE;
        struct js8_air air[JS8R_FRAMES];
        const int f = how != JS8R_TEXT ? 1 : js8_text_check((enum js8_sub)in->sub, b) ? -1
                    : js8_build((enum js8_sub)in->sub, in->call, in->grid, b, air, (int)JS8R_FRAMES);
        c->frames = (int8_t)(f > 0 ? f : -1);
        c->dirty = 0;
        if (f <= 0) { c->msg = "JS8 can't send this text"; return JS8C_DONE; }
        if (js8c_seconds(in, (unsigned)f + 1u) >= in->wd_min * 60u) { c->msg = "Longer than the TX watchdog"; return JS8C_DONE; }
        return JS8C_SEND;
    }
    if (c->state == JS8C_EDIT) return edit_key(c, in, key, is_long, arg);
    int d = 0;
    if ((key == UK_TURN || key == UK_UD) && !is_long) d = key == UK_TURN ? arg : arg > 0 ? -1 : 1;
    else if (key == UK_LR && !is_long) d = arg > 0 ? 5 : -5;
    if (!d) { c->msg = "That key does nothing here"; return JS8C_DONE; }
    const int n = c->state == JS8C_TO ? (int)js8c_to_n(c, in) : (int)JS8C_READY_N;
    int at = c->state == JS8C_TO ? (int)js8c_to_at(c, in) : c->ready;
    at = ((at + d) % n + n) % n;
    if (c->state == JS8C_READY) c->ready = (uint8_t)at;
    else {
        const struct js8_heard *h;
        char to[JS8_CALL_LEN];               /* the row may be c->to itself */
        snprintf(to, sizeof to, "%s", js8c_to_row(c, in, (unsigned)at, &h));
        memcpy(c->to, to, sizeof to);
        own_hz(c, in);
    }
    changed(c, in);
    return JS8C_DONE;
}

bool js8c_tick(struct js8c *c, const struct js8c_in *in)
{
    bool moved = false;
    if (c->state == JS8C_LIST) return false;
    if (!in->busy) own_hz(c, in);            /* someone heard there since: another, unless the operator set it */
    if (c->state == JS8C_EDIT && c->ed->alpha == T9_ALPHA_JS8 && !in->busy && c->ed->mt_key >= 0) {
        t9_tick(c->ed, in->ms);              /* multi-tap's letter closes at its timeout */
        if (c->ed->mt_key < 0) { keep(c); moved = true; }
    }
    if (!c->dirty || in->busy || in->ms - c->dirty_ms < JS8C_COUNT_MS) return moved;
    c->dirty = 0;
    if (c->state == JS8C_EDIT && c->ed->alpha != T9_ALPHA_JS8) edit(c);
    char b[JS8C_OUT];
    const char *why;
    struct js8_air air[JS8R_FRAMES];
    const uint8_t how = page(c) == JS8C_TO && !no_text(c) ? 0 : js8c_text(c, in, b, sizeof b, &why);
    const int f = !how ? 0 : how != JS8R_TEXT ? 1 : js8_text_check((enum js8_sub)in->sub, b) ? -1
                : js8_build((enum js8_sub)in->sub, in->call, in->grid, b, air, (int)JS8R_FRAMES);
    c->frames = (int8_t)(how && f <= 0 ? -1 : f);
    return true;
}
