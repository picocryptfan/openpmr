/* The mode's home screens: see uimodes.h. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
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
    case UM_M_FDV: return UM_H_FDV;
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

uint8_t um_ft8_find(const um_ft8_line_t *l, unsigned n, const uint8_t *idx, const char *text, uint8_t row)
{
    for (unsigned k = 0; k < n; k++)
        if (strcmp(l[idx[k]].text, text) == 0)
            return (uint8_t)k;
    return row < n ? row : n ? (uint8_t)(n - 1u) : 0u;
}

unsigned um_stage_row(unsigned step, unsigned sel_row, unsigned rows)
{
    if (sel_row >= rows) return step;
    if (step == 0u) return sel_row;
    return step <= sel_row ? step - 1u : step;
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
    um_out_t o = { UM_A_PASS, 0, 0, UM_SEND_NONE };
    const uk_entry_t *e = uk_map(UK_SCR_MAIN, key);
    if (e)
    {
        const unsigned a = is_long ? e->l : e->s;
        o.covers = a == UK_A_APPS || a == UK_A_ENTRY || a == UK_A_PANEL || a == UK_A_RIT || a == UK_A_CHANNELS;
        o.tx = is_long && e->ltx;
    }
    return o;
}

um_out_t um_press(um_state_t *s, unsigned key, int is_long, int arg)
{
    um_out_t o = { UM_A_NONE, 0, 0, UM_SEND_NONE };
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
#ifdef PMR171_RX_ONLY
            s->msg = UM_MSG_TX;   /* the send line sends: nothing in this image */
            o.tx = 1;
#else
            s->msg = UM_MSG_SENDLINE;   /* the TX image: the send line isn't written yet, nothing sends */
#endif
            o.act = UM_A_MSG;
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
    if (s->home == UM_H_FDV)
    {
        if (key == UK_UD && !is_long)   /* the heard list, as the text screen's rows */
        {
            s->scroll = (uint8_t)clampi((int)s->scroll + (arg > 0 ? 1 : -1), 0, s->max_scroll);
            o.act = UM_A_TEXT;
            return o;
        }
        return pass(key, is_long);   /* the mockup's FDVK: the rest as the main screen */
    }
    if (s->home == UM_H_FT8)
    {
        const int top = s->lines ? s->lines - 1 : 0;
        switch (key)
        {
        case UK_TURN:
            if (s->knob_tunes) return pass(key, is_long);   /* WSPR: the knob tunes, as on the main screen */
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
#ifdef PMR171_RX_ONLY
            s->msg = UM_MSG_TX;   /* answer the picked one, call CQ: both transmit */
            o.act = UM_A_MSG;
#else
            s->msg = NULL;        /* the TX image: the glue sends and says how it went */
            o.act = UM_A_SEND;    /* ENC answers the picked line, MENU calls CQ */
            o.send = key == UK_ENC ? UM_SEND_ANSWER : UM_SEND_CQ;
#endif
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
#ifdef PMR171_RX_ONLY
                s->msg = UM_MSG_TX;   /* auto-call transmits */
                o.tx = 1;
#else
                s->msg = UM_MSG_AUTOCALL;   /* the TX image: no auto-call texts exist yet */
#endif
                o.act = UM_A_MSG;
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

void um_fdv_init(um_fdv_t *f) { memset(f, 0, sizeof *f); }
int um_fdv_call(const char *m, char *call, size_t n)
{
    while (*m)
    {
        while (*m && !isalnum((unsigned char)*m) && *m != '/') m++;
        const char *b = m;
        int dg = 0;
        while (*m && (isalnum((unsigned char)*m) || *m == '/')) { if (isdigit((unsigned char)*m)) dg = 1; m++; }
        const size_t l = (size_t)(m - b);
        if (dg && l >= 3 && l <= 10 && l < n && (isalpha((unsigned char)b[0]) || isalpha((unsigned char)b[1])) && isalpha((unsigned char)b[l - 1]))
        {
            for (size_t i = 0; i < l; i++) call[i] = (char)toupper((unsigned char)b[i]);
            call[l] = 0;
            return 1;
        }
    }
    return 0;
}
int um_fdv_put(um_fdv_t *f, char c, const char *at, int8_t snr)
{
    if (c != '\r' && c != '\n')
    {
        if ((unsigned char)c < 32u) return 0;
        if (f->len < UM_FDV_MSG - 1u) { f->cur[f->len++] = c; return 0; }   /* full: the message ends here */
    }
    if (f->len == 0) return 0;
    f->cur[f->len] = 0;
    f->len = 0;
    const char *m = f->cur;
    while (*m == ' ') m++;
    if (!*m) return 0;
    int r = strcmp(m, f->last) != 0;
    if (r) snprintf(f->last, sizeof f->last, "%s", m);
    char call[11];
    if (um_fdv_call(m, call, sizeof call))
    {
        if (!(f->n && strcmp(f->h[0].call, call) == 0))
        {
            memmove(&f->h[1], &f->h[0], sizeof f->h[0] * (UM_FDV_HEARD - 1u));
            if (f->n < UM_FDV_HEARD) f->n++;
            memcpy(f->h[0].call, call, sizeof call);
        }
        snprintf(f->h[0].at, sizeof f->h[0].at, "%.5s", at ? at : "");
        f->h[0].snr = snr;
        r = 2;
    }
    return r;
}

/* decoders-mode: the dial table (uimodes.h). Dials: WSJT-X's for FT8, FT4 and WSPR (WSPR as
 * uk_wspr_dial), JS8Call's for JS8; SSTV the calling frequencies; APRS the region's 2 m channel
 * (ITU 3 has no single one); NavTex 518 kHz and HF 4209.5 kHz at the decoder's 1000 Hz centre;
 * DSC the distress channels (HF at the decoder's 1700 Hz centre, VHF channel 70). Olivia,
 * Feld Hell and WeFax have no usual frequency here: they stay put.
 * Sources (owner-asks, 8 Dec 2026): FT8 70 cm 432.174 MHz, the owner (8 Dec 2026). JS8 every
 * row, 17 m 18.104 and 6 m 50.318 too: JS8Call's FrequencyList.cpp (third_party/js8call).
 * SSTV ITU 1 80 m: the IARU Region 1 HF band plan's image centre of activity, 3735 kHz (was
 * 3733, which no source gave); SSTV ITU 2 80 m 3.845 and 40 m 7.171: the ARRL band plan.
 * DSC HF: the distress and safety channels 2187.5, 4207.5, 6312, 8414.5, 12577 and 16804.5 kHz
 * (de.wikipedia "Digital Selective Calling"), each dial 1.7 kHz below for dsc_cfg_hf's
 * centre_hz 1700 (firmware/dsc/dsc.c, set by decrx). */
#define B160   1800000u,   2000000u
#define B80    3500000u,   4000000u
#define B60    5250000u,   5450000u
#define B40    7000000u,   7300000u
#define B30   10100000u,  10150000u
#define B20   14000000u,  14350000u
#define B17   18068000u,  18168000u
#define B15   21000000u,  21450000u
#define B12   24890000u,  24990000u
#define B10   28000000u,  29700000u
#define B6    50000000u,  54000000u
#define B4    70000000u,  70500000u   /* 4 m, ITU 1 only: WSJT-X's region 1 dials; JS8Call and FT4 have none */
#define B2   144000000u, 148000000u
#define B70  420000000u, 450000000u   /* 70 cm: ITU 2's 420-450 MHz, ITU 1 and 3's 430-440 inside */
#define DR(m, itu, sb, ...) { UK_MD_##m, itu, UM_SB_##sb, __VA_ARGS__ }   /* ...: lo, hi (a B* span), dial */
UM_BANK2 const um_dial_row_t um_dial_rows[] = {
    DR(FT8, 0, USB, B160, 1840000u), DR(FT8, 0, USB, B80, 3573000u), DR(FT8, 0, USB, B60, 5357000u),
    DR(FT8, 0, USB, B40, 7074000u), DR(FT8, 0, USB, B30, 10136000u), DR(FT8, 0, USB, B20, 14074000u),
    DR(FT8, 0, USB, B17, 18100000u), DR(FT8, 0, USB, B15, 21074000u), DR(FT8, 0, USB, B12, 24915000u),
    DR(FT8, 0, USB, B10, 28074000u), DR(FT8, 0, USB, B6, 50313000u), DR(FT8, 0, USB, B2, 144174000u),
    DR(FT8, 0, USB, B70, 432174000u), DR(FT8, 1, USB, B4, 70154000u), DR(WSPR, 1, USB, B4, 70091000u),
    DR(FT4, 0, USB, B80, 3575000u), DR(FT4, 0, USB, B40, 7047500u), DR(FT4, 0, USB, B30, 10140000u),
    DR(FT4, 0, USB, B20, 14080000u), DR(FT4, 0, USB, B17, 18104000u), DR(FT4, 0, USB, B15, 21140000u),
    DR(FT4, 0, USB, B12, 24919000u), DR(FT4, 0, USB, B10, 28180000u), DR(FT4, 0, USB, B6, 50318000u),
    DR(FT4, 0, USB, B2, 144170000u),
    DR(JS8, 0, USB, B160, 1842000u), DR(JS8, 0, USB, B80, 3578000u), DR(JS8, 0, USB, B40, 7078000u),
    DR(JS8, 0, USB, B30, 10130000u), DR(JS8, 0, USB, B20, 14078000u), DR(JS8, 0, USB, B17, 18104000u),
    DR(JS8, 0, USB, B15, 21078000u), DR(JS8, 0, USB, B12, 24922000u), DR(JS8, 0, USB, B10, 28078000u),
    DR(JS8, 0, USB, B6, 50318000u), DR(JS8, 0, USB, B2, 144178000u),
    DR(WSPR, 0, USB, B160, 1836600u), DR(WSPR, 0, USB, B80, 3568600u), DR(WSPR, 0, USB, B40, 7038600u),
    DR(WSPR, 0, USB, B30, 10138700u), DR(WSPR, 0, USB, B20, 14095600u), DR(WSPR, 0, USB, B17, 18104600u),
    DR(WSPR, 0, USB, B15, 21094600u), DR(WSPR, 0, USB, B12, 24924600u), DR(WSPR, 0, USB, B10, 28124600u),
    DR(WSPR, 0, USB, B6, 50293000u), DR(WSPR, 0, USB, B2, 144489000u),
    DR(NAVTEX, 0, USB, 3200000u, 5199999u, 4208500u), DR(NAVTEX, 0, USB, 0u, 29999999u, 517000u),
    DR(DSC, 0, USB, 0u, 3199999u, 2185800u), DR(DSC, 0, USB, 3200000u, 5199999u, 4205800u),
    DR(DSC, 0, USB, 5200000u, 7299999u, 6310300u), DR(DSC, 0, USB, 7300000u, 10499999u, 8412800u),
    DR(DSC, 0, USB, 10500000u, 14499999u, 12575300u), DR(DSC, 0, USB, 14500000u, 29999999u, 16802800u),
    DR(DSC, 0, FM, 30000000u, 0xFFFFFFFFu, 156525000u),
    DR(APRS, 2, FM, B2, 144390000u), DR(APRS, 1, FM, B2, 144800000u),
    DR(SSTV, 2, LSB, B80, 3845000u), DR(SSTV, 1, LSB, B80, 3735000u), DR(SSTV, 2, LSB, B40, 7171000u),
    DR(SSTV, 0, USB, B20, 14230000u), DR(SSTV, 0, USB, B15, 21340000u), DR(SSTV, 0, USB, B10, 28680000u),
};
const unsigned um_dial_count = sizeof um_dial_rows / sizeof um_dial_rows[0];
_Static_assert(sizeof um_dial_rows / sizeof um_dial_rows[0] <= UM_DIAL_ROWS, "a remembered frequency per row");

int um_dial_digital(unsigned m)
{
    switch (m) {
    case UK_MD_FT8: case UK_MD_FT4: case UK_MD_JS8: case UK_MD_WSPR: case UK_MD_OLIVIA: case UK_MD_NAVTEX:
    case UK_MD_DSC: case UK_MD_HELL: case UK_MD_APRS: case UK_MD_SSTV: case UK_MD_WEFAX: return 1;
    default: return 0;
    }
}

unsigned um_dial_itu(unsigned region)
{
    return region == UM_RG_ITU1 ? 1u : region == UM_RG_ITU3 ? 3u
         : region == UM_RG_ITU2 || region == UM_RG_CANADA || region == UM_RG_US ? 2u : 0u;
}

int um_dial_row(unsigned mode, unsigned region, uint32_t hz)
{
    const unsigned itu = um_dial_itu(region);
    for (unsigned i = 0; i < um_dial_count; i++) {
        const um_dial_row_t *r = &um_dial_rows[i];
        if (r->mode == mode && hz >= r->lo && hz <= r->hi && (r->itu == 0 || itu == 0 || r->itu == itu))
            return (int)i;
    }
    return -1;
}

um_dial_t um_dial_start(unsigned mode, unsigned region, uint32_t hz, const uint32_t *mem)
{
    um_dial_t d = { 0, 0, UM_SB_USB, 0 };
    const int i = um_dial_row(mode, region, hz);
    if (i < 0)
        return d;
    const um_dial_row_t *r = &um_dial_rows[i];
    d.remembered = mem && mem[i] >= r->lo && mem[i] <= r->hi && mem[i] != 0;
    d.hz = d.remembered ? mem[i] : r->dial;
    d.sb = r->sb;
    d.width = r->sb == UM_SB_FM ? 0u : (uint16_t)UM_DIAL_BW;
    return d;
}

const char *um_side(int lsb) { return lsb ? "-L" : "-U"; }

int um_strip_fit(const int *w, unsigned n, const uint8_t *drop, unsigned nd, int room, uint32_t *keep)
{
    *keep = 0;
    for (unsigned i = 0; i < n; i++)
        if (w[i] > 0) *keep |= 1u << i;
    for (unsigned d = 0;; d++) {
        int sum = 0, k = 0;
        for (unsigned i = 0; i < n; i++)
            if (*keep & (1u << i)) { sum += w[i]; k++; }
        const int g = k > 1 ? (room - sum) / (k - 1) : 7;
        if (sum <= room && g >= 3)
            return g < 7 ? g : 7;
        if (d >= nd)
            return 3;   /* nothing more may leave: the caller's text() cuts at the end */
        *keep &= ~(1u << drop[d]);
    }
}

void um_dial_leave(unsigned mode, unsigned region, uint32_t hz, uint32_t *mem)
{
    const int i = um_dial_row(mode, region, hz);
    if (i >= 0 && mem)
        mem[i] = hz;
}

static uint32_t keep_hz(const uint16_t *k) { return (uint32_t)k[1] | ((uint32_t)k[2] << 16); }

void um_dial_keep(uint16_t *keep, unsigned mode, unsigned region, uint32_t hz)
{
    const int row = um_dial_row(mode, region, hz);
    if (!keep || row < 0)
        return;
    unsigned j = UM_DIAL_KEEP - 1u;   /* the oldest slot, when the row has none */
    for (unsigned i = 0; i < UM_DIAL_KEEP; i++) {
        const uint16_t *k = keep + 3u * i;
        if (k[0] == mode + 1u && um_dial_row(mode, region, keep_hz(k)) == row) { j = i; break; }
    }
    for (unsigned i = 3u * j; i-- > 0;)
        keep[i + 3u] = keep[i];
    keep[0] = (uint16_t)(mode + 1u);
    keep[1] = (uint16_t)(hz & 0xFFFFu);
    keep[2] = (uint16_t)(hz >> 16);
}

void um_dial_restore(const uint16_t *keep, unsigned region, uint32_t *mem)
{
    if (!keep || !mem)
        return;
    for (unsigned i = UM_DIAL_KEEP; i-- > 0;) {
        const uint16_t *k = keep + 3u * i;
        if (k[0] != 0u && k[0] <= UK_MODES)
            um_dial_leave(k[0] - 1u, region, keep_hz(k), mem);
    }
}
