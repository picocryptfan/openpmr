/* SPDX-License-Identifier: GPL-3.0-or-later
 * keyscreen: the Keys screen's state (keyscreen.h). */
#include "keyscreen.h"
#include "uikeys.h"
#include <stdbool.h>
#include <string.h>

/* key 0-9: net names in capitals, passphrases in small letters */
static const char *const g_net[10] = { " 0", ".-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
static const char *const g_pass[10] = { " 0", ".-/1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };

static void reload(ks_state_t *s, const struct keyslot_io *io)
{
    for (uint8_t i = 0; i < KEYSLOT_COUNT; i++)
        (void)keyslot_info(io, i, &s->slot[i]);
}

static void wipe_entry(ks_state_t *s)
{
    crypt_wipe(s->pass, sizeof s->pass);
    s->pass_len = 0;
    s->mt_key = -1;
    s->mt_idx = 0;
}

void ks_leave(ks_state_t *s)
{
    wipe_entry(s);
    crypt_wipe(&s->pb, sizeof s->pb);
    s->left = 0;
    s->page = KS_LIST;
}

void ks_open(ks_state_t *s, const struct keyslot_io *io)
{
    const uint8_t sel = s->sel < KEYSLOT_COUNT ? s->sel : 0;
    crypt_wipe(s, sizeof *s);
    s->sel = sel;
    s->mt_key = -1;
    reload(s, io);
}

static void close_letter(ks_state_t *s) { s->mt_key = -1; s->mt_idx = 0; }

static int type_key(ks_state_t *s, int k, uint32_t now)
{
    if (k < 0 || k > 9)
        return KS_A_NONE;
    char *buf = s->field ? s->pass : s->net;
    uint8_t *len = s->field ? &s->pass_len : &s->net_len;
    const unsigned max = s->field ? KS_PASS_MAX : CRYPT_NET_MAX;
    const char *g = (s->field ? g_pass : g_net)[k];
    if (s->mt_key == k && now - s->mt_at < KS_MT_MS && *len > 0) {
        s->mt_idx = (uint8_t)((s->mt_idx + 1u) % strlen(g));
        buf[*len - 1] = g[s->mt_idx];
    } else {
        if (*len >= max) {
            s->msg = s->field ? "The passphrase is full" : "Net names are 12 letters at most";
            return KS_A_MSG;
        }
        s->mt_idx = 0;
        buf[(*len)++] = g[0];
        buf[*len] = 0;
    }
    s->mt_key = (int8_t)k;
    s->mt_at = now;
    s->msg = NULL;
    return KS_A_FIELD;
}

/* usb-kbd: a USB keyboard's character: the keypad's own set only, so another radio's keypad can type the same */
static int type_char(ks_state_t *s, char c)
{
    char *buf = s->field ? s->pass : s->net;
    uint8_t *len = s->field ? &s->pass_len : &s->net_len;
    close_letter(s);
    if (!s->field && c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    int ok = 0;
    for (int k = 0; k < 10 && c != 0; k++)
        ok |= strchr((s->field ? g_pass : g_net)[k], c) != NULL;
    if (!ok) {
        s->msg = s->field ? "Small letters, 0-9 and . - / only" : "Letters, 0-9 and . - / only";
        return KS_A_MSG;
    }
    if (*len >= (s->field ? KS_PASS_MAX : CRYPT_NET_MAX)) {
        s->msg = s->field ? "The passphrase is full" : "Net names are 12 letters at most";
        return KS_A_MSG;
    }
    buf[(*len)++] = c;
    buf[*len] = 0;
    s->msg = NULL;
    return KS_A_FIELD;
}

static int make(ks_state_t *s)
{
    close_letter(s);
    if (s->pass_len == 0) {
        s->field = 1;
        s->msg = "Type a passphrase first";
        return KS_A_FIELD;
    }
    if (!keyslot_net_ok((const uint8_t *)s->net, s->net_len)) {
        s->msg = "That net name can't be used";
        return KS_A_MSG;
    }
    const int r = crypt_master_init(&s->pb, (const uint8_t *)s->pass, s->pass_len,
                                    (const uint8_t *)s->net, s->net_len);
    wipe_entry(s);
    if (r != 0) {
        s->msg = "Type a passphrase first";
        s->page = KS_ENTRY;
        return KS_A_DRAW;
    }
    s->left = crypt_pbkdf2_step(&s->pb, 0);   /* what init left */
    s->page = KS_MAKING;
    s->msg = NULL;
    return KS_A_DRAW;
}

static int to_list(ks_state_t *s, const char *msg)
{
    ks_leave(s);
    s->msg = msg;
    return KS_A_DRAW;
}

int ks_press(ks_state_t *s, unsigned key, int is_long, int arg, uint32_t now, const struct keyslot_io *io)
{
    const bool back = is_long && (key == UK_MENU || key == UK_ENC);
    switch (s->page) {
    case KS_LIST:
        if (back) { s->msg = NULL; return KS_A_BACK; }
        if (key == UK_TURN || key == UK_UD) {
            const int d = key == UK_UD ? -arg : arg;
            const int n = (int)s->sel + (d > 0 ? 1 : d < 0 ? -1 : 0);
            s->sel = (uint8_t)(n < 0 ? 0 : n > (int)KEYSLOT_COUNT - 1 ? (int)KEYSLOT_COUNT - 1 : n);
            s->msg = NULL;
            return KS_A_DRAW;
        }
        if (key == UK_ENC || (key == UK_MENU && !is_long)) {
            s->page = KS_ENTRY;
            s->field = 0;
            const struct keyslot_info *i = &s->slot[s->sel];
            s->net_len = i->present ? i->net_len : 0;
            memcpy(s->net, i->net, sizeof s->net);
            s->net[s->net_len] = 0;
            wipe_entry(s);
            s->msg = NULL;
            return KS_A_DRAW;
        }
        if (key == UK_NUM && arg == 0 && !is_long) {
            static const char *const done[KEYSLOT_COUNT] = { "Slot 1 cleared", "Slot 2 cleared", "Slot 3 cleared", "Slot 4 cleared" };
            s->msg = keyslot_clear(io, s->sel) == KEYSLOT_OK ? done[s->sel] : "Not cleared: the store refused";
            reload(s, io);
            return KS_A_DRAW;
        }
        s->msg = "Not used here";
        return KS_A_MSG;
    case KS_ENTRY:
        if (back) return to_list(s, "Back to the slots. The passphrase is wiped.");
        switch (key) {
        case UK_NUM: return type_key(s, arg, now);
        case UK_UD:  close_letter(s); s->field ^= 1u; s->msg = NULL; return KS_A_FIELD;
        case UK_LR: {
            if (arg >= 0) { close_letter(s); return KS_A_FIELD; }   /* right: closes the letter */
            char *buf = s->field ? s->pass : s->net;
            uint8_t *len = s->field ? &s->pass_len : &s->net_len;
            close_letter(s);
            if (*len > 0) buf[--(*len)] = 0;
            return KS_A_FIELD;
        }
        case UK_MENU: return make(s);
        case UK_CHAR: return arg == '\b' ? ks_press(s, UK_LR, 0, -1, now, io) : type_char(s, (char)arg);
        default: s->msg = "Not used here"; return KS_A_MSG;
        }
    case KS_MAKING:
        if (back) return to_list(s, "Stopped. Nothing stored, all wiped.");
        s->msg = "Making key: MENU hold stops it";
        return KS_A_MSG;
    default:   /* KS_DONE */
        if (key == UK_MENU || key == UK_ENC) return to_list(s, NULL);
        return KS_A_NONE;
    }
}

int ks_poll(ks_state_t *s, uint32_t slice, uint32_t now, const struct keyslot_io *io)
{
    if (s->page == KS_ENTRY && s->mt_key >= 0 && now - s->mt_at >= KS_MT_MS) {
        close_letter(s);
        return KS_A_FIELD;
    }
    if (s->page != KS_MAKING)
        return KS_A_NONE;
    s->left = crypt_pbkdf2_step(&s->pb, slice ? slice : 1u);
    if (s->left)
        return KS_A_PROGRESS;
    uint8_t m[32];
    int r = crypt_pbkdf2_finish(&s->pb, m, sizeof m);   /* wipes the context */
    if (r == 0)
        r = keyslot_set(io, s->sel, (const uint8_t *)s->net, s->net_len, m, &s->id);
    crypt_wipe(m, sizeof m);
    crypt_wipe(&s->pb, sizeof s->pb);
    reload(s, io);
    if (r != 0)
        return to_list(s, "Not stored: the store refused. Nothing kept.");
    s->page = KS_DONE;
    s->msg = NULL;
    return KS_A_DRAW;
}

void ks_pass_shown(const ks_state_t *s, char *out, size_t n)
{
    if (n == 0)
        return;
    size_t i = 0;
    for (; i < s->pass_len && i + 1 < n; i++)
        out[i] = (s->mt_key >= 0 && i + 1 == s->pass_len) ? s->pass[i] : '*';
    out[i] = 0;
}

unsigned ks_percent(const ks_state_t *s)
{
    if (s->page == KS_DONE) return 100u;
    if (s->page != KS_MAKING || s->left > CRYPT_ITERATIONS) return 0u;
    return (unsigned)((uint64_t)(CRYPT_ITERATIONS - s->left) * 100u / CRYPT_ITERATIONS);
}

static const ua_pair_t b_list[] = { { "knob", "slot" }, { "press", "set" }, { "0", "clear" }, { "MENU", "hold: back" } };
static const ua_pair_t b_entry[] = { { "2-9", "letters" }, { "\xe2\x96\xb2\xe2\x96\xbc", "field" }, { "MENU", "make key" }, { "MENU", "hold: back" } };
static const ua_pair_t b_making[] = { { "MENU", "hold: stop and wipe" } };
static const ua_pair_t b_done[] = { { "MENU", "back to the slots" } };

size_t ks_bar(const ks_state_t *s, const ua_pair_t **o)
{
    switch (s->page) {
    case KS_LIST:   *o = b_list;   return 4;
    case KS_ENTRY:  *o = b_entry;  return 4;
    case KS_MAKING: *o = b_making; return 1;
    default:        *o = b_done;   return 1;
    }
}
