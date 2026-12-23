/* SPDX-License-Identifier: GPL-3.0-or-later
 * usb-kbd: what each key of a USB keyboard does (keys/usbkbd.c) and what the front key it stands for then does
 * (uikeys.c's own map), and the text entries a keyboard types into. TX is test_pttover's. */
#include <stdio.h>
#include <string.h>
#include "keys.h"
#include "keyscreen.h"
#include "settings.h"
#include "t9.h"
#include "uiapps.h"
#include "uikeys.h"
#include "usbkbd.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL usbkbd: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the key as the main screen has it */
static uk_out_t main_key(uk_state_t *s, uint8_t usage)
{
    const ukb_act_t a = ukb_key(usage, 0);
    int arg = 0;
    uk_init(s, 500000, 30000000);
    s->hz_now = 14074000;
    const unsigned k = uk_key_of_code(a.code, &arg);
    return a.kind == UKB_KEY ? uk_press(s, k, a.is_long, arg) : (uk_out_t){ 0 };
}

static void map(void)
{
    static const struct { uint8_t usage, act, panel; const char *what; } w[] = {
        { 0x3A, UK_A_PANEL, UK_P_PA, "F1 PA" }, { 0x3B, UK_A_PANEL, UK_P_BAND, "F2 BAND" }, { 0x3C, UK_A_BW_OPEN, 0, "F3 BW" },
        { 0x3D, UK_A_PANEL, UK_P_RF, "F4 RF gain" }, { 0x3E, UK_A_PANEL, UK_P_RF, "F5 IF gain" }, { 0x3F, UK_A_MODE_LIST, UK_P_MODES, "F6 MODE" },
        { 0x40, UK_A_PANEL, UK_P_SPAN, "F7 spectrum" }, { 0x41, UK_A_PANEL, UK_P_AF, "F8 AF" }, { 0x42, UK_A_NONE, 0, "F9 MENU" },
        { 0x43, UK_A_APPS, 0, "F10 MENU held" }, { 0x28, UK_A_NONE, 0, "ENTER MENU" }, { 0x58, UK_A_NONE, 0, "keypad ENTER" },
    };
    uk_state_t s;
    for (unsigned i = 0; i < sizeof w / sizeof *w; i++) {
        const uk_out_t o = main_key(&s, w[i].usage);
        CHECK(ukb_key(w[i].usage, 0).kind == UKB_KEY && o.act == w[i].act && o.tx == 0 && (w[i].panel == 0 || s.panel == w[i].panel),
              "%s: act %u, panel %u, tx %u", w[i].what, o.act, s.panel, o.tx);
    }
    CHECK(ukb_key(0x3D, 0).row == 0 && !strcmp(uk_panel(UK_P_RF)->row[0].label, "RF gain"), "F4 opens at RF gain");
    CHECK(ukb_key(0x3E, 0).row == UKB_IFG_ROW && !strcmp(uk_panel(UK_P_RF)->row[UKB_IFG_ROW].label, "IF gain"), "F5 opens at IF gain");
    const ukb_act_t m = ukb_key(0x42, 0), ml = ukb_key(0x43, 0);
    CHECK(m.code == KEY_MENU && !m.is_long && ml.code == KEY_MENU && ml.is_long, "F9 MENU short, F10 MENU held");
    /* no front key a keyboard gives sends: none is one of the map's holds that transmit; TAB and A-CALL alone do */
    int tab = 0, acall = 0, bad = 0;
    for (int alt = 0; alt < 2; alt++)
        for (unsigned u = 0; u < 256; u++) {
            const ukb_act_t a = ukb_key((uint8_t)u, alt);
            int arg = 0;
            tab += a.kind == UKB_TX;
            if (a.kind == UKB_ACALL) { acall++; bad += !alt || a.code != u - 0x3Au + 1u || a.code > 5; }
            if (a.kind == UKB_KEY) {
                const uk_entry_t *e = uk_map(UK_SCR_MAIN, uk_key_of_code(a.code, &arg));
                bad += e == NULL || (a.is_long && e->ltx) || a.code == KEY_LEFT || a.code == KEY_RIGHT;
            }
        }
    CHECK(tab == 1 && ukb_key(0x2B, 0).kind == UKB_TX && acall == 5 && !bad, "TX: TAB %d, A-CALL %d, wrong %d", tab, acall, bad);
}

static unsigned rep(ukb_t *k, uint8_t a, uint8_t b, uint8_t *f)
{
    const uint8_t r[UKB_KEYS] = { a, b, 0, 0, 0, 0 };
    return ukb_report(k, r, f);
}

static void reports(void)
{
    static const uint8_t roll[UKB_KEYS] = { 1, 1, 1, 1, 1, 1 };
    ukb_t k;
    uint8_t f[UKB_KEYS];
    ukb_reset(&k);
    CHECK(rep(&k, 0x2B, 0, f) == 1 && f[0] == 0 && rep(&k, 0x2B, 0, f) == 0, "a held key is one press");
    CHECK(rep(&k, 4, 0x2B, f) == 1 && f[0] == 0 && rep(&k, 0x2B, 0, f) == 0, "a second key, in either place");
    CHECK(ukb_report(&k, roll, f) == 0 && rep(&k, 0x2B, 0, f) == 0, "a rollover report changes nothing");
    CHECK(rep(&k, 0, 0, f) == 0 && rep(&k, 0x2B, 0, f) == 1, "let go and pressed again");
    (void)rep(&k, 0x52, 0x50, f);
    CHECK(k.held == (1ul << KEY_UP | 1ul << KEY_LEFT), "arrows held: %lx", (unsigned long)k.held);
    (void)rep(&k, 0x51, 0x4F, f);
    CHECK(k.held == (1ul << KEY_DOWN | 1ul << KEY_RIGHT), "the other two: %lx", (unsigned long)k.held);
    ukb_act_t a = ukb_key(0x3A, 0), o;
    int in = 0, out = 0;
    while (ukb_put(&k, a)) in++;
    CHECK(in == (int)UKB_Q - 1, "queue takes %d", in);
    (void)ukb_wait(&k, 'A');
    ukb_reset(&k);                       /* pulled out */
    CHECK(k.held == 0 && !ukb_take(&k, &o) && ukb_next(&k) == 0, "pulled out: nothing waits");
    for (int i = 0; i < 20; i++) { a.code = (uint8_t)i; in = ukb_put(&k, a); out += in && ukb_take(&k, &o) && o.code == i; }
    CHECK(out == 20, "in order, round the queue: %d", out);
    unsigned n = 0;
    while (ukb_wait(&k, (char)('A' + n % 26))) n++;
    int same = 0;
    for (unsigned i = 0; i < n; i++) same += ukb_next(&k) == (char)('A' + i % 26);
    CHECK(n == UKB_TEXT_MAX && same == (int)n && ukb_next(&k) == 0, "waiting letters: %u, in order %d", n, same);
}

/* the front key's event through the real key state: an arrow held is the panel's arrow held */
static void arrows(void)
{
    keys_state_t s;
    keys_init(&s);
    s.repeat = 1ul << KEY_UP | 1ul << KEY_DOWN;
    int longs = 0, reps = 0, shorts = 0;
    for (int ms = 0; ms < 3000; ms += 10) {
        const keys_event_t e = keys_step_src(&s, &keys_default_timing, ms < 2500 ? 1ul << KEY_UP : 0u, 0, 1ul << KEY_LEFT, 10);
        longs += e.kind == KEYS_EV_LONG; reps += e.kind == KEYS_EV_REPEAT; shorts += e.kind == KEYS_EV_SHORT;
    }
    CHECK(longs == 1 && reps > 2 && shorts == 0 && keys_from_panel(&s, KEY_UP), "UP held: long %d, repeats %d, short %d", longs, reps, shorts);
}

static char set_to[40];
static int32_t get0(void *c, unsigned r) { (void)c; (void)r; return 0; }
static int set0(void *c, unsigned r, int32_t v) { (void)c; (void)r; (void)v; return 0; }
static int tset(void *c, unsigned r, const char *t) { (void)c; (void)r; snprintf(set_to, sizeof set_to, "%s", t); return 0; }

static void entries(void)
{
    /* the typed frequency */
    uk_state_t u;
    uk_init(&u, 500000, 30000000);
    (void)uk_press(&u, UK_NUM, 0, 7);
    (void)uk_press(&u, UK_NUM, 0, 1);
    CHECK(u.entry_on && uk_entry_back(&u) && !strcmp(u.entry, "7") && !uk_entry_back(&u) && !u.entry_on && !uk_entry_back(&u), "typed frequency: BACKSPACE");
    for (const char *p = "7074"; *p; p++) (void)uk_press(&u, UK_NUM, 0, *p - '0');
    int arg = 0;
    const uk_out_t o = uk_press(&u, uk_key_of_code(ukb_key(0x28, 0).code, &arg), 0, arg);
    CHECK(o.act == UK_A_SET_FREQ && o.hz == 7074000, "ENTER is its OK: act %u, %lu Hz", o.act, (unsigned long)o.hz);
    /* A-CALL's slot */
    t9_t t;
    t9_init(&t, T9_ALPHA_CW);
    t.mode = T9_MULTITAP;
    t9_set_max(&t, 5);
    (void)t9_key(&t, 2, 0);              /* a letter open on the keypad goes in first */
    CHECK(t9_char(&t, 'q') && !t9_char(&t, '~') && t9_char(&t, '1') && !strcmp(t9_text(&t), "AQ1"), "A-CALL: \"%s\"", t9_text(&t));
    CHECK(t9_char(&t, 'X') && t9_char(&t, 'Y') && !t9_char(&t, 'Z') && t9_key(&t, T9_KDEL, 0) && !strcmp(t9_text(&t), "AQ1X"), "its limit and BACKSPACE: \"%s\"", t9_text(&t));
    ua_state_t s;
    const ua_io_t io = { .get = get0, .set = set0, .text_set = tset };
    ua_init(&s);
    s.view = UA_V_ACALL;
    CHECK(!ua_text_open(&s), "A-CALL's list takes no text");
    s.acl_edit = 1;
    CHECK(ua_text_open(&s) && ua_press(&s, UK_CHAR, 0, 'a', &io).arg == UA_ACL_CHAR + 'a' && ua_press(&s, UK_CHAR, 0, '\b', &io).arg == UA_ACL_T9 + UA_T9_DEL
          && ua_press(&s, UK_MENU, 0, 0, &io).arg == UA_ACL_SAVE, "A-CALL's entry: letters, BACKSPACE, ENTER saves");
    /* every Settings text row */
    unsigned rows = 0;
    for (unsigned g = 0; g < 12; g++) {
        uint16_t idx[ST_ROWS];
        ua_init(&s);
        s.view = UA_V_SETPAGE;
        s.group = (uint8_t)g;
        const unsigned n = ua_set_rows(&s, idx);
        for (unsigned r = 0; r < n; r++) {
            if (st_table[idx[r]].kind != ST_TEXT) continue;
            rows++;
            s.row = (uint16_t)r;
            s.edit = 0;
            CHECK(!ua_text_open(&s), "row %u: not open yet", idx[r]);
            s.edit = 1;
            strcpy(s.text, "");
            s.tpos = 0;
            CHECK(ua_text_open(&s), "row %u open", idx[r]);
            for (const char *p = "q~1\b2"; *p; p++) (void)ua_press(&s, UK_CHAR, 0, *p, &io);
            CHECK(!strcmp(s.text, "Q2") && s.tpos == 2, "row %u: \"%s\"", idx[r], s.text);
            for (int i = 0; i < 60; i++) (void)ua_press(&s, UK_CHAR, 0, 'A', &io);
            CHECK(strlen(s.text) == (size_t)st_table[idx[r]].hi, "row %u holds %u characters, its limit %ld", idx[r], (unsigned)strlen(s.text), (long)st_table[idx[r]].hi);
            set_to[0] = 0;
            (void)ua_press(&s, UK_MENU, 0, 0, &io);
            CHECK(!strncmp(set_to, "Q2A", 3) || st_table[idx[r]].hi < 3, "row %u: ENTER keeps it (\"%s\")", idx[r], set_to);
        }
    }
    CHECK(rows > 0, "no Settings text row found");
    /* the Keys screen */
    static ks_state_t k;
    memset(&k, 0, sizeof k);
    k.page = KS_ENTRY;
    k.mt_key = -1;
    static const struct keyslot_io none;
    for (const char *p = "ab1\b2"; *p; p++) (void)ks_press(&k, UK_CHAR, 0, *p, 0, &none);
    CHECK(!strcmp(k.net, "AB2"), "net name \"%s\"", k.net);
    (void)ks_press(&k, UK_UD, 0, 1, 0, &none);
    for (const char *p = "aB c$"; *p; p++) (void)ks_press(&k, UK_CHAR, 0, *p, 0, &none);
    CHECK(!strcmp(k.pass, "a c") && k.msg != NULL, "the passphrase takes what the keypad has (%u)", k.pass_len);
    for (unsigned i = 0; i < 2 * KS_PASS_MAX; i++) (void)ks_press(&k, UK_CHAR, 0, 'a', 0, &none);
    CHECK(k.pass_len == KS_PASS_MAX && strlen(k.pass) == KS_PASS_MAX, "and stops at %u", k.pass_len);
}

int main(void)
{
    map();
    reports();
    arrows();
    entries();
    printf("usbkbd: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
