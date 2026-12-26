/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**  PMR-171: the mode's home screen (pmr171_uimodes_glue.h), drawn as the mockup's vDec
**  and vFt8 (docs/screen-mockup.html). The lines, stats, slot and keys are
**  ../../firmware/uimodes; the text comes from UHSDR's CW, RTTY and PSK decoders
**  (UiDriver_TextMsgPutChar), the decodes from the FT8 glue. Nothing here transmits:
**  the keys that send, call or answer do nothing: the key line leaves them off, a press says so.
**  License:   GNU GPLv3
************************************************************************************/
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "ui_lcd_hy28.h"
#include "radio_management.h"
#include "rtty.h"
#include "psk.h"
#include "cw_decoder.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_uiapps_glue.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_keys_glue.h"   /* ft8-stall-2: pmr171_linkdiag */
#include "pmr171_txrefuse_glue.h"   /* ft8-stall-3: Pmr171TxRefuse_Keyed */
#include "pmr171_ft8_glue.h"
#include "pmr171_js8_glue.h"   /* Pmr171Js8_TxView */
#include "pmr171_js8_ui.h"
#include "pmr171_wspr_ui.h"
#include "pmr171_wsprtx_glue.h"
#include "pmr171_font.h"
#include "pmr171_tuner_glue.h"
#include "mainview.h"
#include "uikeys.h"
#include "uimodes.h"
#include <string.h>
#ifndef PMR171_RX_ONLY
#include "oproto.h"
#endif
#include "fx.h"
#include "pmr171_fdv.h"
#include <stdio.h>
#include <string.h>

#define W 320
#define F11  P171_FONT_14
#define F11B P171_FONT_14B
#define F28B P171_FONT_28B
#define F17B P171_FONT_17B   /* the S-label: the nearest to the mockup's 15 px bold */
#define TEXT_ROWS 7u        /* tops 112 to 208, 16 px apart: the 14 px text's cell; the last under a key's message */
#define TEXT_TOP  112
#define FT_ROWS   10u       /* tops 38 to 182, 16 px apart */
#define SB 14               /* the strip's baseline: the strip 0 to 20, as the mockup's strip() */
#define FT_MAX    ((unsigned)FX_MAX_DECODES)   /* the decoder's whole list: a line to us may be its last */

static um_state_t s;
static um_text_t txt;
static bool ready, up, bar_on;
static uint32_t bar_ms, last_ms, shown_hz, ft_gen, tick_ms;
static uint8_t mode_was = 0xFFu, shown_s = 0xFFu, shown_sm = 0xFFu;
static uint16_t shown_bar = 0xFFFFu;
static char shown_stats[48], shown_strip[64], shown_ftsig[24];
static bool msg_shown, js8_was, wspr_was;
static uint8_t ft_row_next = FT_ROWS;   /* ft8-stall-2: the staged list redraw's next row, one a pass; FT_ROWS none */
static const char *pend_msg;   /* owner-asks: a note for the mode's screen, shown when it opens (Pmr171UiModes_Note) */
static um_fdv_t fdv;          /* FreeDV: the text channel's messages and who was heard */
static pmr171_fdv_t fdv_now;  /* FreeDV: sync, SNR, BER, sending, the submode */
void UiSpectrum_Pmr171Zoom(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t edge, uint8_t force);   /* ui_spectrum.c */
static void ft_tx(void);
static void dec_row(unsigned r);
static void fdv_msg(void);
/* the decoders' characters: one writer (the decoder, the audio interrupt for some), one reader (Poll) */
static volatile uint8_t rq[256];
static volatile uint8_t rq_h, rq_t;
/* FT8: the last slot's decodes, copied when a new list is done */
static char ft_text[FT_MAX][FX_TEXT_LEN];
static um_ft8_line_t ft_l[FT_MAX];
static uint8_t ft_idx[FT_MAX], ft_n;

static const mv_colours_t *C(void) { const mv_layout_t *m = Pmr171MainView_Layout(); return m ? m->col : NULL; }
static uint16_t col(uint32_t rgb) { return mv_rgb565(rgb); }
static void rect(int x, int y, int w, int h, uint16_t c) { if (w > 0 && h > 0) UiLcdHy28_DrawFullRect((uint16_t)x, (uint16_t)y, (uint16_t)h, (uint16_t)w, c); }
/* the mockup's T(): x and its baseline, cut to maxw; align 0 left, 2 right. The x after it. */
static int text(int x, int base, const char *t, uint16_t fg, uint16_t bg, uint8_t f, int align, int maxw)
{
    char b[72];
    snprintf(b, sizeof b, "%s", t);
    size_t l = strlen(b);
    const size_t l0 = l;
    while (l > 0 && Pmr171Font_Width(b, f) > maxw)
    {
        do { b[--l] = 0; } while (l > 0 && (b[l] & 0xC0) == 0x80);
    }
    const int w = Pmr171Font_Width(b, f), top = base - Pmr171Font_Ascent(f);
    const int x0 = align == 2 ? x - w : x;
    if (l < l0) pmr171_text_lost++;   /* cut to fit */
    if (x0 < 0 || top < 0)
    {
        pmr171_text_lost++;
        return x;
    }
    Pmr171Font_Print((uint16_t)x0, (uint16_t)top, b, fg, bg, f);
    return x0 + w;
}

static uint8_t mode_now(void)
{
    if (ts.dmod_mode == DEMOD_CW) return UM_M_CW;
    if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY) return UM_M_RTTY;
    if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK) return UM_M_PSK;
#ifdef USE_FREEDV
    if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_FreeDV) return UM_M_FDV;
#endif
    if ((ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB) && pmr171_ft8_mode != 0) return UM_M_FT8;   /* a decoder on, on either sideband (uk_mode_of) */
    return UM_M_OTHER;
}
const char *Pmr171UiModes_Side(void)
{
    switch (ts.dmod_mode)
    {
    case DEMOD_DIGI: return um_side(ts.digi_lsb);
    case DEMOD_LSB:  return um_side(1);
    case DEMOD_USB:  return um_side(0);
    default:         return "";
    }
}
static const char *mode_name(void)
{
    switch (mode_was)
    {
    case UM_M_CW: return "CW";
    case UM_M_RTTY: return "RTTY";
    case UM_M_PSK:                  /* UHSDR's table: 31.25, 62.5 or 125 baud, RX and TX alike */
        return psk_ctrl_config.speed_idx == PSK_SPEED_63 ? "PSK63" : psk_ctrl_config.speed_idx == PSK_SPEED_125 ? "PSK125" : "PSK31";
    default: return Pmr171Js8Ui_On() ? "JS8" : pmr171_ft8_mode == 2u ? "FT4" : "FT8";
    }
}
static void fmt_hz(char *b, size_t n, uint32_t hz)
{
    snprintf(b, n, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000u), (unsigned long)(hz / 1000u % 1000u), (unsigned long)(hz % 1000u));
}

/* ---- the key line, 224 to 240 (drawBar) ---- */
/* a key's message, on its own line above the key line (the mockup's send line, 208-224) */
static bool wspr_view(void) { return s.home != UM_H_TEXT && s.home != UM_H_FDV && !Pmr171Js8Ui_On() && Pmr171WsprUi_On(); }   /* as draw() picks */
static void msg_draw(void)
{
    const mv_colours_t *c = C();
    const int y = wspr_view() ? 22 : 208;   /* owner-asks-3: on WSPR over its column names, so its status line stays clear */
    const char *al = Pmr171UiKeys_AlertText(), *m = al ? al : s.msg;   /* chan-draw-2: a trip before a key's message */
    if (m)
    {
        rect(0, y, W, 16, col(c->strip));
        text(4, y + 13, m, col(al ? c->red : c->amb), col(c->strip), F11, 0, W - 8);
        msg_shown = true;
    }
    else if (msg_shown)
    {
        msg_shown = false;
        if (y == 22) Pmr171WsprUi_Head(); else if (s.home == UM_H_FT8) ft_tx(); else if (s.home == UM_H_TEXT) dec_row(TEXT_ROWS - 1u); else if (s.home == UM_H_FDV) fdv_msg(); else rect(0, 208, W, 16, col(c->bg));
    }
}
/* the strip's clock at its right, as the main view draws it (only while the RTC runs); returns where items stop */
static int strip_clock(const char *ck, uint16_t bg)
{
    if (!ck[0])
        return W - 4;
    const int x = text(W - 4, SB, ck, col(C()->dim), bg, F11, 2, W);
    (void)x;
    return W - 4 - Pmr171Font_Width(ck, F11) - 7;
}
/* screens-fix: the main view strip's right side (pmr171_mainview_glue.c strip_right) on a mode screen: the supply
   volts, then the tune's T while its icon is not off, right to left from end; returns where items stop */
int Pmr171UiModes_StripRight(int end, uint16_t bg)
{
    char v[12];
    uint16_t vc = 0;
    Pmr171MainView_VoltsColour(v, sizeof v, &vc);   /* not VoltsText: its bool* is int* here, _Bool* below */
    int x = end;
    if (v[0])
    {
        (void)text(x, SB, v, vc, bg, F11, 2, W);
        x -= Pmr171Font_Width(v, F11) + 7;
    }
    const int ti = Pmr171Tuner_Icon();
    if (ti != 0)
    {
        (void)text(x, SB, "T", col(mv_tuner_rgb((unsigned)ti)), bg, F11, 2, W);
        x -= Pmr171Font_Width("T", F11) + 7;
    }
    return x;
}
/* what StripRight shows, the keyed state and the sideband: a strip's change signature */
void Pmr171UiModes_StripSig(char *b, size_t n)
{
    char v[12];
    uint16_t vc = 0;
    Pmr171MainView_VoltsColour(v, sizeof v, &vc);   /* not VoltsText: its bool* is int* here, _Bool* below */
    snprintf(b, n, "%s|%u|%d|%d%s", v, (unsigned)vc, Pmr171Tuner_Icon(), ts.txrx_mode == TRX_MODE_TX ? 1 : 0, Pmr171UiModes_Side());
}
static int bar_end(const um_pair_t *p, size_t n, int gap, int kw)
{
    int x = 4;
    for (size_t i = 0; i < n; i++)
        x += (i ? gap : 0) + Pmr171Font_Width(p[i].key, F11B) + kw + Pmr171Font_Width(p[i].what, F11);
    return x;
}
static void bar_draw(void)
{
    const mv_colours_t *c = C();
    msg_draw();
    if (!bar_on && !pmr171_key_labels && !(s.home == UM_H_FT8 && Pmr171Js8Ui_On() && Pmr171Js8Ui_BarStays()))
    {
        rect(0, 224, W, 16, col(c->bg));
        return;
    }
    const uint16_t bg = col(c->strip);
    rect(0, 224, W, 16, bg);
    const um_pair_t *p;
    const size_t n = s.home == UM_H_FT8 && Pmr171Js8Ui_On() ? Pmr171Js8Ui_Bar(&p)
                   : s.home == UM_H_FT8 && Pmr171WsprUi_On() ? Pmr171WsprUi_Bar(&p) : um_bar(&s, &p);   /* JS8, WSPR: their own screens */
    /* as the mockup's drawBar: the gap between items 10 down to 4, then the space from a key to its action 4 down to 2,
       until all fit; else the widest spacing and the items that fit */
    size_t k = n;
    int gap = 10, kw = 4;
    while (gap > 4 && bar_end(p, k, gap, kw) > W) gap--;
    while (kw > 2 && bar_end(p, k, gap, kw) > W) kw--;
    if (bar_end(p, k, gap, kw) > W) { gap = 10; kw = 4; while (k && bar_end(p, k, gap, kw) > W) k--; }
    if (k < n) pmr171_text_lost++;   /* the key bar not in full */
    int x = 4;
    for (size_t i = 0; i < k; i++)
    {
        x = text(x, 237, p[i].key, col(c->amb), bg, F11B, 0, W) + kw;
        x = text(x, 237, p[i].what, col(c->dim), bg, F11, 0, W) + gap;
    }
}

/* ---- the text screen (vDec) ---- */
typedef struct { const char *t; uint16_t fg; const char *wide; } item_t;   /* wide: the widest it gets, so the others keep their places */
/* sb-mark: the strip's items from x 4 to end, closer together when they need it; past that, drop's leave whole, in its order */
static uint32_t items(const item_t *it, unsigned n, const uint8_t *drop, unsigned nd, int end, uint16_t bg, bool draw)
{
    int w[8], x = 4;
    uint32_t keep;
    for (unsigned i = 0; i < n; i++)
        w[i] = it[i].t[0] ? (int)Pmr171Font_Width(it[i].wide ? it[i].wide : it[i].t, F11) : 0;
    const int gap = um_strip_fit(w, n, drop, nd, end - 4, &keep);
    for (unsigned i = 0; draw && i < n; i++)
        if (keep & (1u << i))
        {
            (void)text(x, SB, it[i].t, it[i].fg, bg, F11, 0, end - x);
            x += w[i] + gap;
        }
    return keep;
}
/* the mockup's strip: VFO, mode, filter width, AFC, NR/NB, the clock; redrawn when one changes */
static void dec_strip(bool force)
{
    const mv_colours_t *c = C();
    char wd[16] = "", ck[6], st[24], sig[sizeof shown_strip], md[12];
    if (ts.filters_p)
        mv_fmt_width(FilterInfo[ts.filters_p->id].width, wd);
    Pmr171MainView_ClockText(ck, sizeof ck);
    const bool nr = (ts.dsp.active & DSP_NR_ENABLE) != 0, nb = (ts.dsp.active & DSP_NB_ENABLE) != 0;
    const char *nx = nr && nb ? "NR+NB" : nr ? "NR" : nb ? "NB" : "";
    Pmr171UiModes_StripSig(st, sizeof st);
    snprintf(sig, sizeof sig, "%d%s|%s|%s|%s|%s", is_vfo_b(), mode_name(), wd, nx, ck, st);
    if (!force && strcmp(sig, shown_strip) == 0)
        return;
    memcpy(shown_strip, sig, sizeof sig);
    const uint16_t bg = col(c->strip);
    rect(0, 0, W, 20, bg);
    const int end = Pmr171UiModes_StripRight(strip_clock(ck, bg), bg);
    snprintf(md, sizeof md, "%s%s", mode_name(), Pmr171UiModes_Side());
    const item_t it[] = {
        { ts.txrx_mode == TRX_MODE_TX ? "TX" : "", col(c->red), NULL },   /* screens-fix: red TX first while keyed, as the main view's */
        { is_vfo_b() ? "VFO B" : "VFO A", col(c->fg), NULL },
        { md, col(c->amb), NULL },
        { wd, col(c->fg), NULL },
        { "AFC off", col(c->dim), NULL },   /* UHSDR has no AFC: the mockup's "AFC +0 Hz" would be made up */
        { nx, col(c->dim), NULL } };
    static const uint8_t drop[] = { 4, 5 };
    (void)items(it, sizeof it / sizeof it[0], drop, sizeof drop, end, bg, true);
}
/* the VFO line's right: the S-label (sLabel), from UHSDR's S count as the main view's */
static void dec_sm(bool force)
{
    const mv_colours_t *c = C();
    const uint8_t n = sm.s_count > 0 ? (uint8_t)sm.s_count : 1u;
    if (!force && n == shown_sm)
        return;
    shown_sm = n;
    char b[8];
    mv_s_label_count(n, b);
    rect(240, 20, W - 240, 30, col(c->bg));
    text(316, 44, b, col(c->fg), col(c->bg), F17B, 2, W);
}
static void dec_freq(void)
{
    const mv_colours_t *c = C();
    char b[20];
    shown_hz = (uint32_t)df.tune_new;
    fmt_hz(b, sizeof b, shown_hz);
    rect(0, 20, W, 30, col(c->bg));
    text(4, 44, b, col(c->fg), col(c->bg), F28B, 0, W - 8);
    dec_sm(true);
}
static void dec_stats(bool force)
{
    const mv_colours_t *c = C();
    um_stats_in_t in = { 0 };
    in.wpm = cw_decoder_config.speed;
    in.off = ts.cw_decoder_enable ? 0u : 1u;
    in.baud_x100 = (uint16_t)(rtty_speeds[rtty_ctrl_config.speed_idx].value * 100.0f + 0.5f);
    in.shift_hz = (uint16_t)rtty_shifts[rtty_ctrl_config.shift_idx].value;
    in.psk_baud = (uint16_t)psk_speeds[psk_ctrl_config.speed_idx].value;
    char b[sizeof shown_stats];
    um_stats(b, sizeof b, mode_was, &in);
    if (!force && strcmp(b, shown_stats) == 0)
        return;
    memcpy(shown_stats, b, sizeof b);
    rect(0, 90, W, 16, col(c->strip));
    text(4, 103, b, col(c->dim), col(c->strip), F11, 0, W - 8);
}
static void dec_row(unsigned r)
{
    const mv_colours_t *c = C();
    if (r == TEXT_ROWS - 1u && msg_shown)
        return;   /* under a key's message */
    const int y = TEXT_TOP + (int)r * 16 + 13;   /* the baseline */
    rect(0, y - 13, W, 16, col(c->bg));
    text(4, y, um_text_row(&txt, TEXT_ROWS, s.scroll, r), col(c->fg), col(c->bg), F11, 0, W - 8);
    if (r == 0 && s.scroll)
    {
        char b[20];
        snprintf(b, sizeof b, "\xE2\x96\xB2 %u back", (unsigned)s.scroll);   /* ▲ */
        text(316, y, b, col(c->amb), col(c->bg), F11, 2, W);
    }
}
static void dec_rows(void) { for (unsigned r = 0; r < TEXT_ROWS; r++) dec_row(r); }
static void draw_dec(void)
{
    const mv_colours_t *c = C();
    dec_strip(true);
    dec_freq();
    rect(0, 50, W, 40, col(c->panel));
    UiSpectrum_Pmr171Zoom(0, 50, W, 40, col(c->amb), true);   /* the mockup's small spectrum */
    dec_stats(true);
    dec_rows();
}

#ifndef PMR171_RX_ONLY
/* The TX image's FT8 sends from the panel (ENC answers the picked line, MENU calls CQ),
 * through the link's FT8_SEND path, so the TX policy and every protection apply. */
#define FT_CQ_HZ 1500u   /* the audio offset of a panel CQ */
static void ft_send(uint8_t what)
{
    if ((pmr171_ft8_mode != 1u && pmr171_ft8_mode != 2u) || Pmr171Js8Ui_On() || Pmr171WsprUi_On())
    {
        s.msg = "Sends from here: FT8 and FT4 only";
        return;
    }
    if (Pmr171UiKeys_KbdNoTx())
    {
        s.msg = PMR171_KBD_NO_TX;
        return;
    }
    uint8_t act = OPROTO_FT8_CQ;
    uint16_t hz = FT_CQ_HZ;
    const char *t = "";
    if (what == UM_SEND_ANSWER)
    {
        if (s.sel >= ft_n) { s.msg = "Pick a line to answer first"; return; }
        const um_ft8_line_t *l = &ft_l[ft_idx[s.sel]];
        act = OPROTO_FT8_ANSWER, hz = l->hz, t = l->text;
    }
    const int e = Pmr171Ft8_Send(-1, act, s.odd, hz, (const uint8_t *)t, (uint16_t)strlen(t));
    s.msg = e == OPE_TX_REFUSED ? "Send refused: needs USB or LSB, and Crypt off"
              : e ? "Refused: no call sign, or no call to answer"
              : what == UM_SEND_ANSWER ? "Answering: any key stops" : "Calling CQ: any key stops";
}
#endif

/* ---- the FT8 screen (vFt8) ---- */
/* FreeDV, as the mockup's vFdv: the strip, the frequency, the spectrum, the status line,
 * the heard list (5 rows, tops 112 to 176) and the latest text message (192 to 224) */
#define FDV_ROWS 5u
static const char *fdv_sub(void) { return fdv_now.sub == 1u ? "700D" : "1600"; }
static void fdv_strip(bool force)
{
    const mv_colours_t *c = C();
    char ck[6], st[24], sig[sizeof shown_strip];
    Pmr171MainView_ClockText(ck, sizeof ck);
    Pmr171UiModes_StripSig(st, sizeof st);
    const unsigned st3 = fdv_now.tx || ts.txrx_mode == TRX_MODE_TX ? 2u : fdv_now.sync ? 1u : 0u;   /* screens-fix: TX on any key-up */
    snprintf(sig, sizeof sig, "F%d%u%u|%s|%s", is_vfo_b(), (unsigned)fdv_now.sub, st3, ck, st);
    if (!force && strcmp(sig, shown_strip) == 0)
        return;
    memcpy(shown_strip, sig, sizeof sig);
    const uint16_t bg = col(c->strip);
    rect(0, 0, W, 20, bg);
    const int end = Pmr171UiModes_StripRight(strip_clock(ck, bg), bg);
    char md[12];
    snprintf(md, sizeof md, "FreeDV%s", Pmr171UiModes_Side());
    const item_t it[] = {
        { is_vfo_b() ? "VFO B" : "VFO A", col(c->fg), NULL },
        { md, col(c->amb), NULL },
        { fdv_sub(), col(c->amb), NULL },
        { st3 == 2u ? "TX" : st3 ? "SYNC" : "no sync", st3 == 2u ? col(c->red) : st3 ? col(0x5fd16aU) : col(c->dim), "no sync" } };
    static const uint8_t drop[] = { 2 };   /* the submode: the status line has it too */
    (void)items(it, sizeof it / sizeof it[0], drop, sizeof drop, end, bg, true);
}
static void fdv_status(bool force)
{
    const mv_colours_t *c = C();
    char b[40], sig[sizeof shown_stats];
    if (fdv_now.tx)
        snprintf(b, sizeof b, "TX  %s  mic", fdv_sub());
    else if (fdv_now.shut)
        snprintf(b, sizeof b, "%s can't open: %s", fdv_sub(), fdv_now.shut);
    else
        snprintf(b, sizeof b, "SNR %d dB  BER %u.%02u  %s", fdv_now.snr, fdv_now.ber_x100 / 100u, fdv_now.ber_x100 % 100u, fdv_sub());
    snprintf(sig, sizeof sig, "%u%u%s", (unsigned)fdv_now.sync, (unsigned)s.scroll, b);
    if (!force && strcmp(sig, shown_stats) == 0)
        return;
    memcpy(shown_stats, sig, sizeof sig);
    const uint16_t bg = col(c->strip);
    rect(0, 90, W, 16, bg);
    if (fdv_now.tx)
    {
        text(4, 103, "TX", col(c->red), bg, F11B, 0, W);
        text(4 + Pmr171Font_Width("TX", F11B), 103, b + 2, col(c->fg), bg, F11, 0, W - 8);
    }
    else
        text(4, 103, b, fdv_now.sync ? col(c->dim) : col(c->faint), bg, F11, 0, W - 8);   /* dim with no sync */
    if (s.scroll)
    {
        char m[20];
        snprintf(m, sizeof m, "\xE2\x96\xB2 %u back", (unsigned)s.scroll);   /* ▲ */
        text(316, 103, m, col(c->amb), bg, F11, 2, W);
    }
}
static void fdv_list(void)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->bg);
    rect(0, 106, W, 86, bg);
    const int cx = 4 + Pmr171Font_Width("00:00 ", F11);
    for (unsigned i = 0; i < FDV_ROWS && s.scroll + i < fdv.n; i++)
    {
        const um_fdv_heard_t *h = &fdv.h[s.scroll + i];
        const int y = TEXT_TOP + (int)i * 16 + 13;
        char b[12];
        snprintf(b, sizeof b, "%d dB", h->snr);
        text(4, y, h->at, col(c->dim), bg, F11, 0, W);
        text(cx, y, h->call, col(c->fg), bg, F11, 0, W);
        text(316, y, b, col(c->dim), bg, F11, 2, W);
    }
}
static int fdv_w(const char *t, size_t n, void *ctx)
{
    char b[UM_FDV_MSG];
    (void)ctx;
    snprintf(b, sizeof b, "%.*s", (int)n, t);
    return Pmr171Font_Width(b, F11);
}
/* the latest message, two lines; the second ends in the font's cut when more is left;
 * under a key's message only the first */
static void fdv_msg(void)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->panel);
    um_span_t r[3];
    const unsigned n = um_wrap(fdv.last, W - 8, fdv_w, NULL, r, 3), lines = msg_shown ? 1u : 2u;
    rect(0, 192, W, (int)lines * 16, bg);
    for (unsigned i = 0; i < n && i < lines; i++)
    {
        char b[UM_FDV_MSG];
        snprintf(b, sizeof b, "%.*s", i == 1u && n > 2u ? (int)sizeof b : (int)r[i].n, fdv.last + r[i].at);
        text(4, 205 + 16 * (int)i, b, col(c->fg), bg, F11, 0, W - 8);
    }
}
static void draw_fdv(void)
{
    const mv_colours_t *c = C();
    Pmr171Fdv_Get(&fdv_now);
    fdv_strip(true);
    dec_freq();
    rect(0, 50, W, 40, col(c->panel));
    UiSpectrum_Pmr171Zoom(0, 50, W, 40, col(c->amb), true);
    fdv_status(true);
    fdv_list();
    fdv_msg();
}
static uint32_t period(void) { return pmr171_ft8_mode == 2u ? 7500u : 15000u; }
static um_slot_t slot_now(void)
{
    uint8_t clk;
    uint32_t utc, cyc;
    (void)Pmr171Ft8_State(&clk, &utc, &cyc);
    return um_ft8_slot((int64_t)utc, period());
}
static void ft_strip(const um_slot_t *sl)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->strip);
    char b[24], ck[6], md[12], sec[8];
    Pmr171MainView_ClockText(ck, sizeof ck);
    rect(0, 0, W, 20, bg);
    const int end = Pmr171UiModes_StripRight(strip_clock(ck, bg), bg);   /* the clock at the right, then the volts and the T; the sort shows in the list's order */
    Pmr171UiModes_StripSig(shown_ftsig, sizeof shown_ftsig);
    const bool keyed = ts.txrx_mode == TRX_MODE_TX;
    const uint32_t hz = (uint32_t)df.tune_new;
    snprintf(md, sizeof md, "%s%s", mode_name(), Pmr171UiModes_Side());
    snprintf(sec, sizeof sec, "%u s", (unsigned)sl->left_s);
    fmt_hz(b, sizeof b, hz);
    const item_t it[] = {
        { md, col(c->amb), NULL },
        { b, col(c->fg), NULL },
        { keyed ? "TX" : "RX", keyed ? col(c->red) : col(c->fg), NULL },   /* screens-fix: TX while the panel sends */
        { sl->odd ? "odd" : "even", col(c->dim), "even" },
        { sec, col(c->dim), "15 s" } };
    static const uint8_t drop[] = { 4, 3 };   /* the bar under the strip shows the slot's time too */
    if (hz % 1000u == 0u && items(it, sizeof it / sizeof it[0], drop, sizeof drop, end, bg, false) != 0x1Fu)
        snprintf(b, sizeof b, "%lu.%03lu", (unsigned long)(hz / 1000000u), (unsigned long)(hz / 1000u % 1000u));   /* a whole kHz: without its .000, as JS8's */
    (void)items(it, sizeof it / sizeof it[0], drop, sizeof drop, end, bg, true);
    shown_s = sl->left_s;
}
static void ft_bar(const um_slot_t *sl)
{
    const mv_colours_t *c = C();
    const int w = W * sl->permille / 1000;
    rect(0, 20, w, 2, col(c->amb));
    rect(w, 20, W - w, 2, col(c->strip));
    shown_bar = (uint16_t)w;
}
static void ft_load(void)
{
    int n = 0;
    uint32_t gen = 0;
    const struct fx_decode *d = Pmr171Ft8_Decodes(&n, &gen);
    char was[FX_TEXT_LEN] = "";   /* the picked line: a slot's late lines come after it was picked, and the order moves it */
    if (s.sel < ft_n) memcpy(was, ft_l[ft_idx[s.sel]].text, sizeof was);
    ft_gen = gen;
    ft_n = 0;
    for (int i = 0; d && i < n && ft_n < FT_MAX; i++, ft_n++)
    {
        memcpy(ft_text[ft_n], d[i].text, FX_TEXT_LEN);
        ft_text[ft_n][FX_TEXT_LEN - 1] = 0;
        ft_l[ft_n] = (um_ft8_line_t){ d[i].snr, d[i].hz, ft_text[ft_n] };
    }
    um_ft8_order(ft_l, ft_n, s.sort, ft_idx);
    s.lines = ft_n;
    s.sel = um_ft8_find(ft_l, ft_n, ft_idx, was, s.sel);
}
const char *Pmr171UiModes_Picked(void) { return up && s.home == UM_H_FT8 && s.sel < ft_n ? ft_l[ft_idx[s.sel]].text : NULL; }
static void ft_row(unsigned i)
{
    const mv_colours_t *c = C();
    const uint16_t bg = col(c->bg);
    const unsigned first = s.sel >= FT_ROWS ? s.sel - (FT_ROWS - 1u) : 0u;
    char b[64];
    const int y = 38 + (int)i * 16;
    const unsigned k = first + i;
    const bool sel = k == s.sel && k < ft_n;
    rect(0, y, 216, 16, sel ? col(c->amb) : bg);
    if (k >= ft_n)
    {
        if (k == 0) text(4, y + 13, "No decodes yet", col(c->dim), bg, F11, 0, 210);
        return;
    }
    const um_ft8_line_t *l = &ft_l[ft_idx[k]];
    um_ft8_row(b, sizeof b, l);
    const uint16_t fg = sel ? bg : strncmp(l->text, "CQ ", 3) == 0 ? col(c->amb) : col(c->fg);
    text(4, y + 13, b, fg, sel ? col(c->amb) : bg, sel ? F11B : F11, 0, 210);
}
static void ft_list(void)
{
    const uint32_t t0 = HAL_GetTick();
    for (unsigned i = 0; i < FT_ROWS; i++)
        ft_row(i);
    ft_row_next = FT_ROWS;   /* all drawn: any staged redraw is done */
    Pmr171LinkDiag_Span(&pmr171_linkdiag.ft_list_ms, &pmr171_linkdiag.ft_list_n, t0);
}
/* ft8-stall-2: a list redraw a row a pass (Pmr171UiModes_Poll), so no pass while keyed draws all ten. New decodes
 * always; a key's move only while keyed or tuning, in receive it draws at once as before */
static void ft_list_staged(void) { ft_row_next = 0; }
static void ft_list_key(void)
{
    if (Pmr171TxRefuse_Keyed()) ft_list_staged(); else ft_list();
}
static void ft_tx(void)
{
    if (Pmr171Js8Ui_On()) { Pmr171Js8Ui_Line(); return; }
    if (Pmr171WsprUi_On()) { Pmr171WsprUi_Line(); return; }   /* its status line */
    const mv_colours_t *c = C();
    rect(0, 208, W, 16, col(c->panel));   /* the sending line: receive only, so always off */
    text(4, 220, s.odd ? "TX odd: off" : "TX even: off", col(c->dim), col(c->panel), F11B, 0, W - 8);
}
static void draw_ft8(void)
{
    const mv_colours_t *c = C();
    const um_slot_t sl = slot_now();
    ft_strip(&sl);
    ft_bar(&sl);
    text(4, 35, " dB   Hz  message", col(c->dim), col(c->bg), F11, 0, 210);
    text(221, 35, "QSO", col(c->dim), col(c->bg), F11, 0, W);
    rect(216, 22, 1, 186, col(c->faint));
    text(221, 51, "(none yet)", col(c->dim), col(c->bg), F11, 0, W - 223);
    ft_tx();
    ft_load();
    ft_list();
}

static void draw(void)
{
    const mv_colours_t *c = C();
    if (c == NULL)
        return;
    const uint32_t t0 = HAL_GetTick();
    ft_row_next = FT_ROWS;   /* ft8-stall-2: the whole screen, so no staged rows over another mode's screen */
    rect(0, 0, W, 240, col(c->bg));
    if (s.home == UM_H_TEXT) draw_dec(); else if (s.home == UM_H_FDV) draw_fdv(); else if (Pmr171Js8Ui_On()) Pmr171Js8Ui_Draw(s.sel, s.sort); else if (Pmr171WsprUi_On()) Pmr171WsprUi_Draw(s.sel); else draw_ft8();
    bar_draw();
    Pmr171LinkDiag_Span(&pmr171_linkdiag.ft_draw_ms, &pmr171_linkdiag.ft_draw_n, t0);
}
static void open_screen(void)
{
    if (C() == NULL)
        return;
    up = true;
    Pmr171MainView_Hide(true);
    bar_on = true;   /* labelsOn: the key line for 5 s from the key that opened it */
    bar_ms = UK_BAR_MS;
    if (pend_msg != NULL) { s.msg = pend_msg; pend_msg = NULL; }   /* owner-asks: the pick's note, seen over the screen */
    const uint32_t t0 = HAL_GetTick();
    draw();   /* its first fill waits out any panel DMA run (the driver's CS wait) */
    Pmr171LinkDiag_Span(&pmr171_linkdiag.ft_open_ms, &pmr171_linkdiag.ft_open_n, t0);
}
static void close_screen(void)
{
    const uint32_t t0 = HAL_GetTick();
    up = false;
    ft_row_next = FT_ROWS;
    Pmr171UiKeys_UncoverClear(0, (uint16_t)W);   /* linked-off-2: the clear and the main view's parts a pass each */
    Pmr171LinkDiag_Span(&pmr171_linkdiag.ft_close_ms, &pmr171_linkdiag.ft_close_n, t0);
}
void Pmr171UiModes_Cover(void)
{
    if (up) close_screen();
}
/* UHSDR's decoder text line, FreeDV SNR and BER and the snap box sit at its own layout's places,
 * which lie over our main view, a mode's screen and every list or panel; our screens show the
 * text and status themselves. They draw only with none of those up (screen-fixes) */
bool Pmr171UiModes_LegacyFree(void)
{
    return !up && !ts.menu_mode && !Pmr171MainView_Active() && !Pmr171UiKeys_Covers();
}
static void init_once(void)
{
    if (ready)
        return;
    um_init(&s);
    um_text_init(&txt, (unsigned)((W - 8) * 10 / Pmr171Font_Width("0000000000", F11)));   /* ten: the advance is not a whole pixel */
    ready = true;
    last_ms = HAL_GetTick();
}

void Pmr171UiModes_Char(char c)
{
    const uint8_t h = rq_h, n = (uint8_t)(h + 1u);
    if (n == rq_t)
        return;   /* full: the character is dropped */
    rq[h] = (uint8_t)c;
    rq_h = n;
}
bool Pmr171UiModes_Up(void) { return up; }
void Pmr171UiModes_AlertDraw(void) { if (up && C() != NULL) msg_draw(); }
bool Pmr171UiModes_ShowsTx(void)
{
    uint8_t r, f, n;
    const char *t;
    bool a;
    if (s.home == UM_H_FT8 && Pmr171WsprUi_On()) return Pmr171WsprTx_Keyed();
    return s.home == UM_H_FDV ? fdv_now.tx : Pmr171Js8Ui_On() && Pmr171Js8_TxView(&r, &f, &n, &t, &a);
}
void Pmr171UiModes_Note(const char *msg) { pend_msg = msg; }
void Pmr171UiModes_Redraw(void) { if (up) draw(); }   /* screens-fix: after a note over it */
const char *Pmr171UiModes_Msg(void) { return s.msg; }
bool Pmr171UiModes_TakesTurn(void) { return up && s.home == UM_H_FT8 && !Pmr171UiApps_Up(); }

bool Pmr171UiModes_TextOpen(void)
{
#ifndef PMR171_RX_ONLY
    return Pmr171UiModes_Up() && s.home == UM_H_FT8 && Pmr171Js8Ui_On() && Pmr171Js8Ui_TextOpen();
#else
    return false;
#endif
}

bool Pmr171UiModes_Key(unsigned key, bool is_long, int arg)
{
    init_once();
    if (ts.lcd_blanking_flag)
    {
        UiDriver_LcdBlankingStartTimer();   /* the first key only wakes the screen */
        return false;
    }
    UiDriver_LcdBlankingStartTimer();
    s.max_scroll = (uint8_t)um_text_max_scroll(&txt, TEXT_ROWS);
    if (s.home == UM_H_FDV) s.max_scroll = fdv.n > FDV_ROWS ? (uint8_t)(fdv.n - FDV_ROWS) : 0u;
    s.lines = Pmr171Js8Ui_On() ? (uint8_t)Pmr171Js8Ui_Lines() : Pmr171WsprUi_On() ? (uint8_t)Pmr171WsprUi_Lines() : ft_n;   /* WSPR: sel is the top row shown */
    s.knob_tunes = (uint8_t)(s.home == UM_H_FT8 && Pmr171WsprUi_On());
#ifndef PMR171_RX_ONLY
    if (s.home == UM_H_FT8 && Pmr171Js8Ui_On())   /* js8-keypad: writing and sending on the radio */
    {
        const char *m = NULL;
        if (Pmr171Js8Ui_Key(key, is_long, arg, s.sel, s.sort, &m))
        {
            s.msg = m;
            bar_on = true;
            bar_ms = UK_BAR_MS;
            bar_draw();
            return false;
        }
    }
#endif
#ifndef PMR171_RX_ONLY
    if (s.home == UM_H_FT8 && Pmr171WsprUi_On())   /* wspr-send: the beacon panel's keys */
    {
        const char *m = NULL;
        if (Pmr171WsprUi_Key(key, is_long, arg, &m))
        {
            if (m == NULL) s.sel = 0;
            s.msg = m;
            bar_on = true;
            bar_ms = UK_BAR_MS;
            bar_draw();
            return false;
        }
    }
#endif
    const uint8_t sort_was = s.sort, odd_was = s.odd;
    const um_out_t o = um_press(&s, key, is_long, arg);
    if (s.odd != odd_was && Pmr171Js8Ui_On()) { s.odd = odd_was; s.msg = "JS8 has no even or odd slots"; }   /* A/B: FT8's */
    if (s.home == UM_H_FT8 && Pmr171WsprUi_On())   /* A/B and the sort are FT8's */
    {
        if (s.odd != odd_was) { s.odd = odd_was; s.msg = "WSPR has no even or odd slots to pick"; }
        if (s.sort != sort_was) { s.sort = sort_was; s.msg = "WSPR lists the newest first"; }
    }
    switch (o.act)
    {
    case UM_A_PASS:
        if (o.covers)
            close_screen();   /* the apps, a typed frequency or a panel: over the main view */
        return true;
    case UM_A_TEXT: if (s.home == UM_H_FDV) { fdv_list(); fdv_status(true); } else dec_rows(); break;
    case UM_A_LIST: case UM_A_SEL:
        if (s.home == UM_H_FT8 && Pmr171Js8Ui_On()) { Pmr171Js8Ui_List(s.sel, s.sort); break; }
        if (s.home == UM_H_FT8 && Pmr171WsprUi_On()) { Pmr171WsprUi_List(s.sel); break; }
        if (o.act == UM_A_SEL) { ft_list_key(); break; }
        if (s.sort != sort_was) { um_ft8_order(ft_l, ft_n, s.sort, ft_idx); const um_slot_t sl = slot_now(); ft_strip(&sl); }
        ft_list_key();
        break;
#ifndef PMR171_RX_ONLY
    case UM_A_SEND: ft_send(o.send); break;
#endif
    default: break;   /* UM_A_MSG: the key line's message */
    }
    if (s.odd != odd_was && s.home == UM_H_FT8)
        ft_tx();   /* A/B: the slot sends would use */
    bar_on = true;
    bar_ms = UK_BAR_MS;
    bar_draw();
    return false;
}

static void drain(void)
{
    int res = 0, fres = 0;
    while (rq_t != rq_h)
    {
        const char ch = (char)rq[rq_t];
        rq_t = (uint8_t)(rq_t + 1u);
        if (s.home == UM_H_FDV)
        {
            char ck[6] = "";
            Pmr171MainView_ClockText(ck, sizeof ck);
            const int r = um_fdv_put(&fdv, ch, ck, fdv_now.snr);
            if (r > fres) fres = r;
            continue;
        }
        if (s.home != UM_H_TEXT)
            continue;
        const int r = um_text_put(&txt, ch);
        if (r == 2 && s.scroll)
            s.scroll = (uint8_t)(s.scroll + 1u < um_text_max_scroll(&txt, TEXT_ROWS) ? s.scroll + 1u : um_text_max_scroll(&txt, TEXT_ROWS));
        if (r > res) res = r;
    }
    if (up && s.home == UM_H_FDV && fres)
    {
        if (fres == 2) fdv_list();
        fdv_msg();
    }
    if (!up || s.home != UM_H_TEXT || res == 0)
        return;
    if (res == 2 || s.scroll)
        dec_rows();
    else
    {
        const unsigned n = txt.count < TEXT_ROWS ? txt.count : TEXT_ROWS;
        dec_row(n - 1u);   /* only the open line changed */
    }
}

void Pmr171UiModes_Poll(bool home_free)
{
    init_once();
    const uint32_t now = HAL_GetTick(), dt = now - last_ms;
    last_ms = now;
    const uint8_t m = mode_now();
    if (m != mode_was || Pmr171Js8Ui_On() != js8_was || Pmr171WsprUi_On() != wspr_was)
    {
        mode_was = m;
        if (js8_was && !Pmr171Js8Ui_On()) Pmr171Js8Ui_Closed();   /* an app or MODE turned JS8 off with a message being written */
        js8_was = Pmr171Js8Ui_On();
        wspr_was = Pmr171WsprUi_On();
        um_set_mode(&s, m);
        um_text_init(&txt, txt.cols);   /* each mode's text starts clean */
        um_fdv_init(&fdv);
        shown_stats[0] = 0;
        if (up)
        {
            if (s.home == UM_H_MAIN || Pmr171TxRefuse_Keyed()) close_screen(); else draw();   /* ft8-stall-3: keyed, no whole-screen draw; the open below draws it at receive */
        }
    }
    drain();
    if (!up && s.home != UM_H_MAIN && home_free && C() != NULL && !Pmr171TxRefuse_Keyed())
        open_screen();   /* ft8-stall-2: never while keyed (back from the apps during a send): its whole-screen draw waits for receive */   /* the mode's home: at a mode change, and back from the apps or a list */
    if (!up && s.home == UM_H_MAIN)
        pend_msg = NULL;   /* no screen of its own: the main view's key line said it */
    if (!up)
        return;
    if (ft_row_next < FT_ROWS)   /* ft8-stall-2: the staged list redraw, a row a pass, on the FT8 list only (JS8's: Pmr171Js8Ui_Step) */
    {
        if (s.home == UM_H_FT8 && !Pmr171Js8Ui_On() && !Pmr171WsprUi_On())
        {
            const uint32_t t0 = HAL_GetTick();
            ft_row(um_stage_row(ft_row_next++, s.sel >= FT_ROWS ? FT_ROWS - 1u : s.sel, FT_ROWS));   /* ft8-stall-5: the selected row first, so the row ENC answers shows on the first pass */
            Pmr171LinkDiag_Span(&pmr171_linkdiag.ft_list_ms, &pmr171_linkdiag.ft_list_n, t0);
        }
        else
            ft_row_next = FT_ROWS;
    }
    Pmr171Js8Ui_Step(s.home == UM_H_FT8 && Pmr171Js8Ui_On());   /* ft8-stall-5: JS8's staged list, a row a pass */
    if (pend_msg != NULL)   /* the screen was up already (the same mode picked again) */
    {
        s.msg = pend_msg;
        pend_msg = NULL;
        bar_on = true;
        bar_ms = UK_BAR_MS;
        bar_draw();
    }
    if (bar_on)
    {
        bar_ms = dt >= bar_ms ? 0 : bar_ms - dt;
        if (bar_ms == 0)
        {
            bar_on = false;
            s.msg = NULL;
            bar_draw();
        }
    }
    {
        const char *end = Pmr171Ft8_PanelEnded();   /* the panel's FT8 run ended: why, in place of its "Calling CQ" */
        if (end != NULL)
        {
            s.msg = end;
            bar_on = true;
            bar_ms = UK_BAR_MS;
            bar_draw();
        }
    }
    if (now - tick_ms < 100u)
        return;
    tick_ms = now;
    if (s.home == UM_H_FDV)
    {
        Pmr171Fdv_Get(&fdv_now);
        if ((uint32_t)df.tune_new != shown_hz) dec_freq();
        fdv_strip(false);
        fdv_status(false);
        dec_sm(false);
        UiSpectrum_Pmr171Zoom(0, 50, W, 40, col(C()->amb), false);
        return;
    }
    if (s.home == UM_H_TEXT)
    {
        if ((uint32_t)df.tune_new != shown_hz) dec_freq();
        dec_strip(false);
        dec_stats(false);
        dec_sm(false);
        UiSpectrum_Pmr171Zoom(0, 50, W, 40, col(C()->amb), false);
        return;
    }
    if (Pmr171WsprUi_On())
    {
        Pmr171WsprUi_Tick(s.sel, true);   /* owner-asks-3: a key's message is over the column names, the status line keeps going */
        return;
    }
    if (Pmr171Js8Ui_On())
    {
        const uint16_t ln = Pmr171Js8Ui_LineN();
        (void)Pmr171Js8Ui_Tick(s.sel, s.sort);
        if (Pmr171Js8Ui_BarStale()) bar_draw();   /* js8-keypad: a message started, went on or ended */
        if (msg_shown && Pmr171Js8Ui_LineN() != ln) msg_draw();   /* new decodes or a TX change redrew the line under a key's message: the message stays its time */
        return;
    }
    const um_slot_t sl = slot_now();
    char st[24];
    Pmr171UiModes_StripSig(st, sizeof st);
    if (sl.left_s != shown_s || strcmp(st, shown_ftsig) != 0) ft_strip(&sl);
    if ((uint16_t)(W * sl.permille / 1000) != shown_bar) ft_bar(&sl);
    int n;
    uint32_t gen;
    (void)Pmr171Ft8_Decodes(&n, &gen);
    if (gen != ft_gen)
    {
        ft_load();
        ft_list_staged();   /* ft8-stall-2: a row a pass from the next, not all ten in this one */
    }
}
