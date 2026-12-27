/* Host test of firmware/mainview: the mockup's numbers and the layout keying. */
#include "mainview.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t fit_w(const char *s, uint8_t font) { (void)font; return (uint16_t)(strlen(s) * 8u); }

int main(void)
{
    {   /* the five layouts: rows add up to 240 with the key line, nothing overlaps */
        const mv_layout_t *m = mv_layout_for(6, 0);
        CHECK(m != NULL);
        static const uint16_t want_spec[MV_DISP_N] = { 53, 64, 80, 0, 144 };
        for (unsigned d = 0; m && d < MV_DISP_N; d++) {
            mv_box_t s, w;
            mv_disp_boxes(m, d, &s, &w);
            CHECK(s.x == 0 && s.w == 320 && w.x == 0 && w.w == 320);
            CHECK(s.y == 80 && s.h == want_spec[d]);
            CHECK(m->vfo.y + m->vfo.h <= s.y);              /* under the top area */
            CHECK(w.y == s.y + s.h);                        /* no row between them, none shared */
            if (d == MV_DISP_SPEC)                          /* 80 + 144 + the key line's 16 */
                CHECK(w.h == 0 && w.y == m->keybar.y && m->keybar.y + m->keybar.h == 240);
            else                                            /* 80 + spectrum + waterfall; the key line over the waterfall's last rows */
                CHECK(w.y + w.h == 240 && m->keybar.y + m->keybar.h == 240 && w.h >= m->keybar.h);
            if (d == MV_DISP_WFALL) CHECK(s.h == 0 && w.h == 160);
            if (s.h) CHECK(s.h >= 24 && s.y + s.h <= m->keybar.y);   /* UHSDR's least scope; edge labels clear of the key line */
            if (s.h && w.h) CHECK(w.h >= 16);               /* UHSDR's least waterfall */
            CHECK(mv_disp_next((uint8_t)d) == (d + 1) % MV_DISP_N);
            /* cat25-regionx: CAT 0x25's types: 1 spectrum only, 2 waterfall only, 0 both (a layout showing both
             * kept, else 2/5), 3 (off) and up the layout kept */
            CHECK(mv_disp_by_spec((uint8_t)d, 1) == MV_DISP_SPEC && mv_disp_by_spec((uint8_t)d, 2) == MV_DISP_WFALL);
            CHECK(mv_disp_by_spec((uint8_t)d, 0) == (d == MV_DISP_WFALL || d == MV_DISP_SPEC ? MV_DISP_TWO_FIFTHS : d));
            CHECK(mv_disp_by_spec((uint8_t)d, 3) == d && mv_disp_by_spec((uint8_t)d, 0xff) == d);
        }
        if (m) {
            mv_box_t s, w;
            mv_disp_boxes(m, 99, &s, &w);
            CHECK(s.h == 64 && w.h == 96);                  /* an unknown id: 2/5, the default */
            CHECK(m->spec.h == 64);                         /* the table's own split is 2/5 */
        }
        CHECK(mv_disp[MV_DISP_THIRD].num == 1 && mv_disp[MV_DISP_THIRD].den == 3 && mv_disp[MV_DISP_WFALL].num == 0);
    }
    char b[16];
    CHECK(strcmp(mv_fmt_step(1, b), "1 Hz") == 0 && strcmp(mv_fmt_step(100000, b), "100 kHz") == 0);
    CHECK(strcmp(mv_fmt_step(1000000, b), "1 MHz") == 0 && strcmp(mv_fmt_step(1000, b), "1 kHz") == 0);
    CHECK(mv_cfg_has_record(true, 0, 540, 540) && !mv_cfg_has_record(true, 1, 540, 540));
    CHECK(!mv_cfg_has_record(false, 0, 540, 540) && !mv_cfg_has_record(true, 0, 0, 540));
    CHECK(mv_cfg_has_record(true, 0, 1019, 1023) && mv_cfg_has_record(true, 0, 1023, 1023) && !mv_cfg_has_record(true, 0, 1024, 1023));   /* world-lows */
    CHECK(!mv_cfg_has_record(true, 0, 0xFFFF, 1023) && !mv_cfg_has_record(true, 0, 0, 1023));
    CHECK(!mv_cfg_has_record(true, 0, 0xFFFF, 540) && !mv_cfg_has_record(true, 0x00AB, 540, 540));
    const mv_layout_t *L = mv_layout_for(6, 0);
    CHECK(L && L->strip.h == 22 && L->spec.y == 80 && L->spec.h == 64);   /* the top third */
    CHECK(L->wfall.y == 144 && L->wfall.h == 96 && L->keybar.y == 224 && L->keybar.h == 16);
    CHECK(L->spec.y + L->spec.h == L->wfall.y && L->wfall.y + L->wfall.h == 240);   /* to the last row */
    CHECK(L->spec.h == (L->spec.h + L->wfall.h + 1) * 2 / 5);   /* a third spectrum, two thirds waterfall */
    CHECK(L->keybar.y + L->keybar.h == 240 && L->keybar.y >= L->wfall.y && L->vfo.y + L->vfo.h <= L->spec.y);
    CHECK(L->freq.y + 24 == 48 && L->smeter.y == 27 && L->vfo.y + 15 == 69);   /* baselines 48 and 69: P171 Mono 28 and 16 px (layouts-3) */
    CHECK(L->freq.y >= L->strip.h && L->freq.y + L->freq.h <= L->vfo.y);
    CHECK(mv_layout_for(6, 2) == L);             /* any-variant row */
    CHECK(mv_layout_for(0, 0) == NULL && mv_layout_for(7, 1) == NULL);
    CHECK(mv_rgb565(MV_AMB) == 0xFDA7 && mv_rgb565(MV_STRIP) == 0x18C2 && mv_rgb565(MV_FG) == 0xEF5C);
    CHECK(mv_rgb565(MV_DIM) == 0x9491 && mv_rgb565(MV_RED) == 0xFBCD && mv_rgb565(0xffffff) == 0xFFFF);
    CHECK(strcmp(mv_fmt_freq(14074000, b), "14.074.000") == 0);
    CHECK(mv_step_char(1) == 0 && mv_step_char(100) == 2 && mv_step_char(1000) == 4 && mv_step_char(1000000) == 8);
    CHECK(mv_step_char(500) == 2 && mv_step_char(9000) == 4 && mv_step_char(5) == 0 && mv_step_char(50000) == 5);
    CHECK(mv_step_char(9999999) == 8 && mv_step_char(10000000) == -1);
    {   /* enc-step: the underline under the step's digit at every width (the owner: at 100 MHz up it sat under the dot) */
        char f[16];
        static const struct { uint32_t hz, step; char digit; } w[] = {   /* every step of uk_steps at every width */
            { 3503456u, 1, '6' }, { 3503456u, 10, '5' }, { 3503456u, 50, '5' }, { 3503456u, 100, '4' },
            { 3503456u, 1000, '3' }, { 3503456u, 10000, '0' }, { 3503456u, 100000, '5' }, { 3503456u, 1000000, '3' },
            { 14074321u, 1, '1' }, { 14074321u, 10, '2' }, { 14074321u, 50, '2' }, { 14074321u, 100, '3' },
            { 14074321u, 1000, '4' }, { 14074321u, 10000, '7' }, { 14074321u, 100000, '0' }, { 14074321u, 1000000, '4' },
            { 145512345u, 10, '4' }, { 145512345u, 50, '4' }, { 145512345u, 100, '3' }, { 145512345u, 1000, '2' },
            { 145512345u, 10000, '1' }, { 145512345u, 100000, '5' }, { 145512345u, 1000000, '5' },
            { 1296123456u, 100, '4' }, { 1296123456u, 1000, '3' }, { 1296123456u, 10000, '2' },
            { 1296123456u, 100000, '1' }, { 1296123456u, 1000000, '6' },
            { 145512345u, 1, '5' }, { 1296123456u, 1, '6' }, { 1296123456u, 10, '5' },   /* vhf-ui: every digit shown */
            { 146520001u, 1, '1' }, { 146520001u, 10, '0' }, { 146520001u, 1000, '0' }, { 446000005u, 1, '5' },
        };
        for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++) {
            const int c = mv_step_col(w[i].hz, w[i].step);
            mv_fmt_freq(w[i].hz, f);
            CHECK(c >= 0 && c < (int)strlen(f) && f[c] == w[i].digit);
        }
        CHECK(mv_step_col(146520001u, 10000000u) == -1 && mv_step_col(146520001u, 0) == -1);
        CHECK(mv_step_char(50) == 1 && strcmp(mv_fmt_step(50, f), "50 Hz") == 0);
    }
    CHECK(mv_tuner_rgb(5) == MV_TUN_KEYED && mv_tuner_rgb(5) != MV_FG && mv_rgb565(MV_TUN_KEYED) != mv_rgb565(MV_FG));   /* keyed: the stock's value, never white */
    CHECK(mv_tuner_rgb(0) == 0 && mv_tuner_rgb(6) == 0 && mv_tuner_rgb(1) == MV_TUN_OFF && mv_tuner_rgb(2) == MV_FG
          && mv_tuner_rgb(3) == MV_TUN_MATCHED && mv_tuner_rgb(4) == MV_DIM);   /* the T: off dim, on white, matched green, failed grey */
    CHECK(!strcmp(mv_tuner_text(0), "T") && !strcmp(mv_tuner_text(1), "AT"));   /* Aram's review of #233, point 6: AT while auto tune is armed */   /* the T: off dim, on white, matched green, failed grey */
    CHECK(mv_rgb565(MV_TUN_OFF) != mv_rgb565(MV_DIM) && mv_rgb565(MV_TUN_OFF) != mv_rgb565(MV_STRIP));
    CHECK(strcmp(mv_fmt_pa(0, 5000, b), "PA L 5 W") == 0 && strcmp(mv_fmt_pa(1, 0, b), "PA H full") == 0);
    CHECK(strcmp(mv_fmt_pa(0, 500, b), "PA L 0.5 W") == 0 && strcmp(mv_fmt_pa(0, 50, b), "PA L 50 mW") == 0);
    CHECK(strcmp(mv_fmt_pa(1, 2500, b), "PA H 2.5 W") == 0 && strcmp(mv_fmt_pa(0, 20000, b), "PA L 20 W") == 0);
    CHECK(strcmp(mv_fmt_pstep(1, 20, 20, b), "PA H 20") == 0 && strcmp(mv_fmt_pstep(0, 1, 1, b), "PA L 1") == 0);   /* power-steps */
    CHECK(strcmp(mv_fmt_unmeasured(25, b), "STEP 25, NOT MEASURED") == 0 && strcmp(mv_fmt_unmeasured(1, b), "STEP 1, NOT MEASURED") == 0);   /* pwr-watts Q2 */
    CHECK(!mv_pstep_red(0, 25) && !mv_pstep_red(1, 25) && !mv_pstep_red(25, 25) && mv_pstep_red(26, 25) && mv_pstep_red(30, 25));   /* steps-30: red above 25 */
    CHECK(!mv_pstep_red(26, 28) && !mv_pstep_red(28, 28) && mv_pstep_red(29, 28));   /* steps-30-fix: above the board's own stock top */
    CHECK(strcmp(mv_fmt_pstep(1, 30, 30, b), "PA H 30") == 0 && strcmp(mv_fmt_pstep(1, 25, 30, b), "PA H 25 (30)") == 0);   /* steps-30 */
    CHECK(strcmp(mv_fmt_pstep(0, 10, 15, b), "PA L 10 (15)") == 0 && strcmp(mv_fmt_pstep(0, 7, 0, b), "PA L 7") == 0);
    CHECK(strcmp(mv_fmt_freq(7074000, b), " 7.074.000") == 0);
    CHECK(strcmp(mv_fmt_freq(145500123, b), "145.500.123") == 0);   /* vhf-ui: the 1 Hz digit from 100 MHz up */
    CHECK(strcmp(mv_fmt_freq(146520001, b), "146.520.001") == 0 && strcmp(mv_fmt_freq(446000005, b), "446.000.005") == 0);
    CHECK(strcmp(mv_fmt_freq(99999999, b), "99.999.999") == 0 && strcmp(mv_fmt_freq(100000000, b), "100.000.000") == 0);
    CHECK(strcmp(mv_fmt_freq(0, b), " 0.000.000") == 0 && strcmp(mv_fmt_freq(1296123456, b), "1296.123.456") == 0);
    CHECK(strcmp(mv_fmt_width(2400, b), "2.4k") == 0 && strcmp(mv_fmt_width(12000, b), "12k") == 0);
    CHECK(strcmp(mv_fmt_width(500, b), "500") == 0 && strcmp(mv_fmt_width(2700, b), "2.7k") == 0);
    CHECK(strcmp(mv_s_label(-120, b), "S1") == 0 && strcmp(mv_s_label(-73, b), "S9") == 0);
    CHECK(strcmp(mv_s_label(-53, b), "S9+20") == 0 && strcmp(mv_s_label(-140, b), "S0") == 0);
    CHECK(mv_smeter_milli(-127) == 0 && mv_smeter_milli(-73) == 600 && mv_smeter_milli(-13) == 1000);
    CHECK(mv_smeter_milli(0) == 1000 && mv_smeter_milli(-100) == 300);
    CHECK(mv_smeter_milli_count(0) == 0 && mv_smeter_milli_count(18) == 600 && mv_smeter_milli_count(34) == 1000);
    CHECK(mv_smeter_milli_count(99) == 1000);
    size_t n;
    const mv_key_t *k = mv_keys(MV_VIEW_MAIN, &n);
    CHECK(k && n == 4 && strcmp(k[0].key, "MENU") == 0 && strcmp(k[3].what, "bands") == 0);
    CHECK(mv_keys(MV_VIEW_COUNT, &n) == NULL && n == 0);
    CHECK(mv_keys_fit(k, 4, 5, 4, 320) == 4);   /* the mockup's 9 px mono, about 5.4 px */
    CHECK(mv_keys_fit(k, 4, 8, 4, 320) == 3);   /* UHSDR's 8 px font: the last pair is cut */
    CHECK(mv_keys_gap(k, 4, 5, 4, 320) == 10);  /* the mockup's spacing when it fits */
    CHECK(mv_keys_gap(k, 4, 7, 4, 320) == 6);   /* 7 px characters: all four at 6 px */
    CHECK(mv_keys_gap(k, 4, 8, 4, 320) == 0);   /* 8 px: four never fit */
    CHECK(L->col && L->col->bg == MV_BG && L->col->panel == MV_PANEL && L->col->pal_n == 5);
    CHECK(mv_blend(MV_FG, MV_PANEL, 120) == L->col->trace_fill);
    CHECK(mv_blend(MV_AMBD, MV_PANEL, 550) == L->col->passband);
    CHECK(mv_blend(MV_AMB, 0, 600) == L->col->ambl);
    CHECK(mv_blend(0xffffff, 0, 1000) == 0xffffff && mv_blend(0xffffff, 0, 0) == 0);
    uint16_t pal[64];
    mv_wf_palette(L->col, pal, 64);
    CHECK(pal[0] == 0 && pal[63] == mv_rgb565(0xfff2d2));
    for (int i = 1; i < 64; i++) CHECK(((pal[i] >> 11) & 31) >= ((pal[i - 1] >> 11) & 31));  /* red rises */
    CHECK(strcmp(mv_s_label_count(0, b), "S0") == 0 && strcmp(mv_s_label_count(14, b), "S7") == 0);
    CHECK(strcmp(mv_s_label_count(18, b), "S9") == 0 && strcmp(mv_s_label_count(34, b), "S9+60") == 0);
    CHECK(strcmp(mv_s_label_count(23, b), "S9+20") == 0 && strcmp(mv_s_label_count(99, b), "S9+60") == 0);
    CHECK(mv_step_char(1) == 0 && mv_step_char(1000) == 4 && mv_step_char(100000) == 6);
    CHECK(mv_step_char(1000000) == 8 && mv_step_char(5000) == 4 && mv_step_char(0) == -1);
    CHECK(mv_txpower_milli(0, 25) == 0 && mv_txpower_milli(10000, 25) == 400 && mv_txpower_milli(25000, 25) == 1000);
    CHECK(mv_txpower_milli(30000, 25) == 1000 && mv_txpower_milli(5000, 5) == 1000 && mv_txpower_milli(12500, 25) == 500);
    CHECK(mv_txpower_milli(1000, 0) == 0 && mv_txpower_milli(4000000000u, 25) == 1000);
    /* battery-colour: the pack's edges with the low-voltage row at its default (60: 9.0 V, off) */
    CHECK(mv_bat_level(0, 60) == MV_BAT_NONE && mv_bat_level(1, 60) == MV_BAT_RED);
    CHECK(mv_bat_level(1319, 60) == MV_BAT_RED && mv_bat_level(1320, 60) == MV_BAT_YELLOW);
    CHECK(mv_bat_level(1399, 60) == MV_BAT_YELLOW && mv_bat_level(1400, 60) == MV_BAT_GREEN);
    CHECK(mv_bat_level(1680, 60) == MV_BAT_GREEN && mv_bat_level(1380, 60) == MV_BAT_YELLOW);   /* full; a 13.8 V supply */
    /* the stock's edges over the row win when higher: 12.6 V on gives red under 13.6, yellow under 14.1 */
    CHECK(mv_bat_level(1359, 0x80 | 96) == MV_BAT_RED && mv_bat_level(1360, 0x80 | 96) == MV_BAT_YELLOW);
    CHECK(mv_bat_level(1409, 0x80 | 96) == MV_BAT_YELLOW && mv_bat_level(1410, 0x80 | 96) == MV_BAT_GREEN);
    /* the row's top, 15.7 V, off as on (the stock does not look at the enable bit) */
    CHECK(mv_bat_level(1669, 0x7f) == MV_BAT_RED && mv_bat_level(1670, 0x7f) == MV_BAT_YELLOW);
    CHECK(mv_bat_level(1719, 0xff) == MV_BAT_YELLOW && mv_bat_level(1720, 0xff) == MV_BAT_GREEN);
    CHECK(mv_bat_rgb(MV_BAT_RED) == MV_RED && mv_bat_rgb(MV_BAT_GREEN) == MV_BAT_GREEN_RGB && mv_bat_rgb(MV_BAT_YELLOW) == MV_BAT_YELLOW_RGB);
    CHECK(mv_bat_rgb(MV_BAT_NONE) == 0xffffffu && mv_rgb565(MV_BAT_GREEN_RGB) != mv_rgb565(MV_BAT_YELLOW_RGB));
    /* dead-settings: Signal in dBm (the stock's DBM_EN) puts dBm in the S label's place */
    CHECK(mv_meter_label(0, 0) == MV_LBL_S && mv_meter_label(0, 1) == MV_LBL_DBM && mv_meter_label(0, 2) == MV_LBL_DBMHZ);
    CHECK(mv_meter_label(1, 0) == MV_LBL_DBM && mv_meter_label(2, 1) == MV_LBL_VOLTS && mv_meter_label(1, 2) == MV_LBL_DBMHZ);
    {
        char t[8];
        CHECK(!strcmp(mv_dbm_text(-73, 0, t), "-73 dBm") && !strcmp(mv_dbm_text(-120, 0, t), "-120dBm"));
        CHECK(!strcmp(mv_dbm_text(-150, 1, t), "-150/Hz") && strlen(mv_dbm_text(-99999, 1, t)) == 7);
    }
    {   /* tx-readout: the watts and SWR, always MV_TX_CHARS long */
        static const struct { float w, s; const char *want; } c[] = {
            { 16.2f, 1.3f,  "16.2 W SWR 1.3 " }, { 0.0f, NAN,    " 0.0 W SWR --  " }, { 0.01f, 14.0f, " 0.0 W SWR 14  " },
            { 0.12f, NAN,   " 0.1 W SWR --  " }, { 0.08f, 1.3f,  " 0.1 W SWR 1.3 " }, { 99.9f, 9.94f, "99.9 W SWR 9.9 " },
            { 99.94f, 9.95f, "99.9 W SWR 10  " }, { 99.96f, 14.0f, " 100 W SWR 14  " }, { 5000.0f, 1e9f, " 999 W SWR 99  " },
            { INFINITY, INFINITY, " 999 W SWR 99  " }, { 5.0f, NAN, " 5.0 W SWR --  " }, { 5.0f, 0.5f, " 5.0 W SWR --  " },
            { NAN, 1.3f, "  -- W SWR --  " }, { -1.0f, 1.3f, "  -- W SWR --  " }, { 9.96f, 1.04f, "10.0 W SWR 1.0 " },
        };
        char t[16];
        for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
            mv_tx_text(c[i].w, c[i].s, t);
            if (strcmp(t, c[i].want) != 0 || strlen(t) != MV_TX_CHARS) { fails++; printf("FAIL mv_tx_text %zu: \"%s\", want \"%s\"\n", i, t, c[i].want); }
        }
        for (unsigned i = 0; i <= 999; i++) {   /* every tenth from 0 to 99.9 */
            char want[16];
            snprintf(want, sizeof want, "%2u.%u W SWR 1.5 ", i / 10u, i % 10u);
            CHECK(strcmp(mv_tx_text((float)i / 10.0f, 1.5f, t), want) == 0);
        }
        /* it fits its place in the 16 px font (advance 9.625 px): from the step's x to the line's end */
        CHECK(L->step_x + (MV_TX_CHARS * 154 + 8) / 16 <= L->vfo.x + L->vfo.w);
    }
    {   /* fix-364c: a note on the key line, cut at a word when it doesn't fit */
        char o[48];
        mv_fit_words(o, sizeof o, "Tune needs 5 W: see Watt protection", 35 * 8, 1, fit_w);
        CHECK(strcmp(o, "Tune needs 5 W: see Watt protection") == 0);
        mv_fit_words(o, sizeof o, "Tune needs 5 W: see Watt protection", 34 * 8, 1, fit_w);
        CHECK(strcmp(o, "Tune needs 5 W: see Watt") == 0);
        mv_fit_words(o, sizeof o, "Tune needs 5 W: see Watt protection", 24 * 8 - 1, 1, fit_w);
        CHECK(strcmp(o, "Tune needs 5 W: see") == 0);
        mv_fit_words(o, 12, "Tune needs 5 W", 320, 1, fit_w);   /* longer than the buffer: a word too */
        CHECK(strcmp(o, "Tune needs") == 0);
        mv_fit_words(o, sizeof o, "Unbreakable", 5 * 8, 1, fit_w);   /* one word too long: cut where it stops fitting */
        CHECK(strcmp(o, "Unbre") == 0);
        mv_fit_words(o, sizeof o, "", 0, 1, fit_w);
        CHECK(o[0] == 0);
    }
    printf("%s: %d failed\n", "test_mainview", fails);
    return fails != 0;
}
