/* The mode's home screens: see uimodes.h. */
#include "uimodes.h"
#include "uikeys.h"
#include <stdio.h>
#include <string.h>

unsigned um_home_of(unsigned mode)
{
    switch (mode)
    {
    case UM_M_CW: case UM_M_RTTY: case UM_M_PSK: return UM_H_TEXT;
    case UM_M_FT8: return UM_H_FT8;
    default: return UM_H_MAIN;
    }
}

void um_text_init(um_text_t *t, unsigned cols)
{
    memset(t, 0, sizeof *t);
    t->cols = (uint8_t)(cols < 8u ? 8u : cols > UM_COLS_MAX ? UM_COLS_MAX : cols);
    t->count = 1;
}

static char *last(um_text_t *t) { return t->line[(t->first + t->count - 1u) % UM_LINES]; }

static void new_line(um_text_t *t)
{
    if (t->count < UM_LINES)
        t->count++;
    else
        t->first = (uint8_t)((t->first + 1u) % UM_LINES);
    last(t)[0] = 0;
    t->col = 0;
}

int um_text_put(um_text_t *t, char c)
{
    if (c == '\n' || c == '\r')
    {
        if (t->col == 0)
            return 0;   /* CR LF, or a break on an empty line: one break */
        new_line(t);
        return 2;
    }
    if ((unsigned char)c < 0x20u || (unsigned char)c > 0x7Eu)
        return 0;
    if (c == ' ' && t->col == 0)
        return 0;       /* no line starts with a space */
    int r = 1;
    if (t->col >= t->cols)
    {
        char *l = last(t), tail[UM_COLS_MAX + 1];
        char *sp = strrchr(l, ' ');
        tail[0] = 0;
        if (sp && sp != l)
        {
            snprintf(tail, sizeof tail, "%s", sp + 1);
            *sp = 0;
        }
        new_line(t);
        if (c == ' ' && !tail[0])
            return 2;
        snprintf(last(t), UM_COLS_MAX + 1, "%s", tail);
        t->col = (uint8_t)strlen(tail);
        r = 2;
    }
    char *l = last(t);
    l[t->col++] = c;
    l[t->col] = 0;
    return r;
}

unsigned um_text_max_scroll(const um_text_t *t, unsigned shown)
{
    return t->count > shown ? t->count - shown : 0u;
}

const char *um_text_row(const um_text_t *t, unsigned shown, unsigned scroll, unsigned row)
{
    const unsigned ms = um_text_max_scroll(t, shown);
    if (scroll > ms)
        scroll = ms;
    const unsigned end = t->count - scroll, st = end > shown ? end - shown : 0u;
    if (st + row >= end)
        return "";
    return t->line[(t->first + st + row) % UM_LINES];
}

void um_stats(char *buf, size_t n, unsigned mode, const um_stats_in_t *in)
{
    if (n == 0)
        return;
    buf[0] = 0;
    switch (mode)
    {
    case UM_M_CW:
        if (in->off) snprintf(buf, n, "CW decoder off");
        else if (in->wpm) snprintf(buf, n, "%u WPM", (unsigned)in->wpm);
        else snprintf(buf, n, "No CW heard");
        break;
    case UM_M_RTTY:
        snprintf(buf, n, "%u.%02u Bd   %u Hz shift", (unsigned)(in->baud_x100 / 100u),
                 (unsigned)(in->baud_x100 % 100u), (unsigned)in->shift_hz);
        break;
    case UM_M_PSK:
        snprintf(buf, n, "BPSK%u", (unsigned)in->psk_baud);
        break;
    default: break;
    }
}

um_slot_t um_ft8_slot(int64_t utc_ms, uint32_t period_ms)
{
    um_slot_t o = { 0, 0, 0 };
    if (period_ms == 0)
        return o;
    int64_t m = utc_ms % (int64_t)period_ms;
    if (m < 0)
        m += period_ms;
    int64_t slot = (utc_ms - m) / (int64_t)period_ms;
    o.odd = (uint8_t)(slot & 1);
    o.left_s = (uint8_t)((period_ms - (uint32_t)m + 999u) / 1000u);
    o.permille = (uint16_t)((uint32_t)m * 1000u / period_ms);
    return o;
}

const char *const um_sort_name[UM_SORTS] = { "time", "SNR", "CQ first" };

static int is_cq(const char *t) { return t && strncmp(t, "CQ ", 3) == 0; }

void um_ft8_order(const um_ft8_line_t *l, unsigned n, unsigned sort, uint8_t *idx)
{
    if (n > 255u)
        n = 255u;
    for (unsigned i = 0; i < n; i++)
    {
        unsigned j = i;
        while (j > 0)
        {
            const um_ft8_line_t *a = &l[idx[j - 1]], *b = &l[i];
            const int before = sort == UM_SORT_SNR ? b->snr > a->snr
                             : sort == UM_SORT_CQ ? is_cq(b->text) && !is_cq(a->text) : 0;
            if (!before)
                break;
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = (uint8_t)i;
    }
}

void um_ft8_row(char *buf, size_t n, const um_ft8_line_t *l)
{
    snprintf(buf, n, "%3d %4u %s", (int)l->snr, (unsigned)l->hz, l->text ? l->text : "");
}
unsigned um_wrap(const char *t, int maxw, int (*w)(const char *s, size_t n, void *ctx), void *ctx, um_span_t *rows, unsigned max)
{
    const size_t L = t ? strlen(t) : 0u;
    unsigned r = 0;
    size_t i = 0;
    for (;;)
    {
        while (i < L && t[i] == ' ') i++;
        if (i >= L) return r;
        size_t k = i, fit = i, brk = i;
        while (k < L)   /* the longest run from i that fits, and the last space after a word in it */
        {
            size_t k2 = k + 1u;
            while (k2 < L && (t[k2] & 0xC0) == 0x80) k2++;
            if (w(t + i, k2 - i, ctx) > maxw) break;
            k = fit = k2;
            if (k < L && t[k] == ' ') brk = k;
        }
        size_t end = fit >= L ? L : brk > i ? brk : fit;
        if (end == i)   /* not even one character fits: show it alone */
        {
            end = i + 1u;
            while (end < L && (t[end] & 0xC0) == 0x80) end++;
        }
        size_t e = end;
        while (e > i && t[e - 1u] == ' ') e--;
        if (r < max) rows[r] = (um_span_t){ (uint16_t)i, (uint16_t)(e - i) };
        r++;
        i = end;
    }
}

void um_init(um_state_t *s)
{
    memset(s, 0, sizeof *s);
}

unsigned um_set_mode(um_state_t *s, unsigned mode)
{
    s->home = (uint8_t)um_home_of(mode);
    s->scroll = 0;
    s->sel = 0;
    s->msg = NULL;
    return s->home;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the main screen's job for the key: covers when it opens something over the screen */
static um_out_t pass(unsigned key, int is_long)
{
    um_out_t o = { UM_A_PASS, 0, 0 };
    const uk_entry_t *e = uk_map(UK_SCR_MAIN, key);
    if (e)
    {
        const unsigned a = is_long ? e->l : e->s;
        o.covers = a == UK_A_APPS || a == UK_A_ENTRY || a == UK_A_PANEL || a == UK_A_RIT;
        o.tx = is_long && e->ltx;
    }
    return o;
}

um_out_t um_press(um_state_t *s, unsigned key, int is_long, int arg)
{
    um_out_t o = { UM_A_NONE, 0, 0 };
    s->msg = NULL;
    if (s->home == UM_H_TEXT)
    {
        switch (key)
        {
        case UK_UD:
            if (is_long) break;
            s->scroll = (uint8_t)clampi((int)s->scroll + (arg > 0 ? 1 : -1), 0, s->max_scroll);
            o.act = UM_A_TEXT;
            return o;
        case UK_ENC:
            if (is_long) return pass(key, is_long);
            s->msg = UM_MSG_MARK;
            o.act = UM_A_MSG;
            return o;
        case UK_MENU:
            if (is_long) return pass(key, is_long);
            s->msg = UM_MSG_TX;   /* the send line sends: nothing in this image */
            o.act = UM_A_MSG;
            o.tx = 1;
            return o;
        case UK_LR:
            if (is_long) break;
            s->msg = UM_MSG_AFC;
            o.act = UM_A_MSG;
            return o;
        default: break;
        }
        return pass(key, is_long);
    }
    if (s->home == UM_H_FT8)
    {
        const int top = s->lines ? s->lines - 1 : 0;
        switch (key)
        {
        case UK_TURN:
            s->sel = (uint8_t)clampi((int)s->sel + arg, 0, top);
            o.act = UM_A_SEL;
            return o;
        case UK_UD:
            if (is_long) break;
            s->sel = (uint8_t)clampi((int)s->sel - (arg > 0 ? 1 : -1), 0, top);
            o.act = UM_A_SEL;
            return o;
        case UK_ENC: case UK_MENU:
            if (is_long) return pass(key, is_long);
            s->msg = UM_MSG_TX;   /* answer the picked one, call CQ: both transmit */
            o.act = UM_A_MSG;
            o.tx = 1;
            return o;
        case UK_AB:
            if (is_long) break;
            s->odd ^= 1u;
            s->msg = s->odd ? "Sends would use the odd slots (none in this image)"
                            : "Sends would use the even slots (none in this image)";
            o.act = UM_A_MSG;
            return o;
        case UK_LR:
            if (is_long) break;
            s->sort = (uint8_t)((s->sort + 1u) % UM_SORTS);
            s->sel = 0;
            o.act = UM_A_LIST;
            return o;
        case UK_NUM:
            if (is_long && arg >= 1 && arg <= 4)
            {
                s->msg = UM_MSG_TX;   /* auto-call transmits */
                o.act = UM_A_MSG;
                o.tx = 1;
                return o;
            }
            if (!is_long && arg == 0)
            {
                s->msg = UM_MSG_IDLE;
                o.act = UM_A_MSG;
                return o;
            }
            break;
        default: break;
        }
        return pass(key, is_long);
    }
    return pass(key, is_long);
}

static const um_pair_t bar_text[] = {
    { "knob", "tune" }, { "▲▼", "scroll" }, { "MENU", "hold: apps" },   /* the mockup's, less mark and send (later images); MENU as the main bar */
};
static const um_pair_t bar_ft8[] = {
    { "knob", "pick" }, { "A/B", "slot" }, { "◀▶", "sort" }, { "MENU", "hold: apps" },   /* the mockup's, less answer and CQ; MENU as the main bar */
};

size_t um_bar(const um_state_t *s, const um_pair_t **out)
{
    if (s->home == UM_H_FT8) { *out = bar_ft8; return sizeof bar_ft8 / sizeof bar_ft8[0]; }
    *out = bar_text;
    return sizeof bar_text / sizeof bar_text[0];
}
