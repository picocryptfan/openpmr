/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/chanui: channel mode's keys, the name entry, the channel
 * menu's edits, the memory scan source and the screen text. Made-up channels only.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "chanui.h"
#include "memmap.h"
#include "oproto.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static chan_record_t ROM[CHAN_COUNT];
static uint8_t EXT[CHAN_COUNT][CHAN_EXT_SIZE];
static bool has_ext[CHAN_COUNT];
static int refuse, stores;
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static int st(uint16_t i, const chan_record_t *r) { if (refuse) return -1; ROM[i] = *r; stores++; return 0; }
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { if (!has_ext[i]) return false; memcpy(e, EXT[i], CHAN_EXT_SIZE); return true; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { if (refuse) return -1; memcpy(EXT[i], e, CHAN_EXT_SIZE); has_ext[i] = true; return 0; }
static uint8_t band(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static const struct chan_backend BE = { ld, st, band, ldx, stx, NULL };

static void put(uint16_t i, uint32_t rx, uint32_t tx, const char *name, uint32_t flags)
{
    memset(&ROM[i], 0, sizeof ROM[i]);
    ROM[i].rx_hz = rx; ROM[i].tx_hz = tx; ROM[i].rx_mode = ROM[i].tx_mode = 5; ROM[i].flags = flags;
    strncpy(ROM[i].name, name, CHAN_NAME_LEN);
}

static void reset(void)
{
    memset(ROM, 0, sizeof ROM); memset(has_ext, 0, sizeof has_ext); refuse = 0; stores = 0;
    chan_init(&BE);
}

static void three(void)
{
    reset();
    put(5, 146520000, 146520000, "SIMPLEX", 0);
    put(9, 147000000, 147600000, "RPT A", 0);
    put(900, 446000000, 446000000, "UHF", CHAN_FLAG_SKIP);
    chan_init(&BE);
}

static void t_next(void)
{
    reset();
    CHECK(chanui_next(0, 1, CHAN_COUNT) == -1);
    three();
    CHECK(chanui_next(5, 1, CHAN_COUNT) == 9);
    CHECK(chanui_next(9, 1, CHAN_COUNT) == 900);
    CHECK(chanui_next(900, 1, CHAN_COUNT) == 5);     /* wraps past 999 */
    CHECK(chanui_next(5, -1, CHAN_COUNT) == 900);    /* and below 0 */
    CHECK(chanui_next(0, 1, CHAN_COUNT) == 5);
    struct scan_target t;
    CHECK(chanui_scan_mem(NULL, 9, &t) && t.hz == 147000000 && t.mode == 5);
    CHECK(!chanui_scan_mem(NULL, 900, &t));          /* skipped */
    CHECK(!chanui_scan_mem(NULL, 6, &t));            /* empty */
    CHECK(chanui_carrier(true, false, 0, 5) && !chanui_carrier(true, true, 9, 5));
    CHECK(chanui_carrier(false, true, 5, 5) && !chanui_carrier(false, false, 4, 5));
    /* the scan glue's test: UHSDR's S count is in half S units (the meter shows S5 from 9) */
    CHECK(!chanui_scan_signal(false, false, false, 6, 5));    /* an S3 noise floor is no S5 signal */
    CHECK(chanui_scan_signal(false, false, false, 9, 5) && !chanui_scan_signal(false, false, false, 8, 5));
    CHECK(chanui_scan_signal(false, false, false, 34, 15) && chanui_scan_signal(false, false, false, 1, 1));
    CHECK(chanui_scan_signal(true, false, false, 0, 5) && !chanui_scan_signal(true, true, false, 18, 5));
    CHECK(!chanui_scan_signal(true, false, true, 6, 5) && chanui_scan_signal(true, false, true, 10, 5)); /* FM, squelch off */
}

static void t_name(void)
{
    struct chanui_name n;
    char out[CHAN_NAME_LEN];
    chanui_name_start(&n, "AB  ", true);
    CHECK(n.len == 2 && n.cur == 2);
    chanui_name_turn(&n, 1);                         /* a new character: space, then A */
    CHECK(n.len == 3 && n.c[2] == 'A');
    chanui_name_turn(&n, -2);                        /* wraps: A, space, . */
    CHECK(n.c[2] == '.');
    chanui_name_move(&n, -1); chanui_name_turn(&n, 1);
    CHECK(n.c[1] == 'C');
    chanui_name_move(&n, 1); chanui_name_move(&n, 1); chanui_name_move(&n, 1);
    CHECK(n.cur == 3);                               /* one past the end, no further */
    chanui_name_done(&n, out);
    CHECK(memcmp(out, "AC.\0\0\0\0\0\0\0\0\0", CHAN_NAME_LEN) == 0);
    chanui_name_start(&n, "OLD", false);             /* clear */
    CHECK(n.len == 0 && n.cur == 0);
    chanui_name_turn(&n, 27);                        /* space + 27 = 0 */
    CHECK(n.c[0] == '0');
    chanui_name_start(&n, "ABCDEFGHIJKL", true);
    CHECK(n.len == 12 && n.cur == 11);
    chanui_name_move(&n, 1);
    CHECK(n.cur == 11);
    chanui_name_start(&n, "A\x01Z", true);           /* stops at the first unprintable byte */
    CHECK(n.len == 1);
}

/* BAND held opens the channels list (the owner, 2 Dec 2026): channel mode is a pick from it. */
static enum chanui_act enter(struct chanui *u, uint16_t ch)
{
    if (chanui_key(u, CUI_K_AF_LONG) != CUI_A_DRAW || u->state != CUI_LIST) return CUI_A_NONE;
    chanui_turn(u, (int)ch - (int)u->cur);
    return chanui_key(u, CUI_K_MENU);
}

static void t_mode(void)
{
    struct chanui u;
    reset();
    chanui_init(&u, CHAN_COUNT);
    CHECK(!chanui_owns_keys(&u));
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == 0);   /* none stored: the list */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_VFO);
    three();
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_NONE);   /* VFO mode: UP is not ours */
    CHECK(enter(&u, 5) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 5);
    CHECK(chanui_owns_keys(&u));
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && u.cur == 9);
    CHECK(chanui_turn(&u, 2) == CUI_A_RECALL && u.cur == 5);   /* 900, then wrap to 5 */
    CHECK(chanui_key(&u, CUI_K_DOWN) == CUI_A_RECALL && u.cur == 900);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == 900);   /* on the one in use */
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO && u.cur == 900);
    CHECK(enter(&u, 900) == CUI_A_ENTER && u.cur == 900);
    CHECK(chanui_key(&u, CUI_K_UP_LONG) == CUI_A_RECALL && u.cur == 5);   /* held: steps on (900, then 5) */
    CHECK(chanui_key(&u, CUI_K_DOWN_LONG) == CUI_A_RECALL && u.cur == 900);
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_MEM && u.scan_dir == 1);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, 9);
    CHECK(u.cur == 9);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_SCAN_DOWN && u.scan_dir == -1);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_SCAN_UP && u.scan_dir == 1);
    CHECK(chanui_turn(&u, 1) == CUI_A_SCAN_STOP && chanui_key(&u, CUI_K_UP) == CUI_A_SCAN_STOP);
    CHECK(chanui_key(&u, CUI_K_OTHER) == CUI_A_SCAN_STOP && chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_STOP);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_SCAN_STOP);
    chanui_scan_state(&u, false, SCAN_STOP_SIGNAL, SCAN_NO_MEM);
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(lab, "CH010") == 0 && strstr(line, "RPT A") && strstr(line, " SPL") && strstr(line, "stop: signal"));
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE);
    CHECK(chanui_key(&u, CUI_K_DOWN_LONG) == CUI_A_NONE && chanui_key(&u, CUI_K_LEFT) == CUI_A_NONE);   /* VFO mode: not ours */
    CHECK(chanui_key(&u, CUI_K_LEFT_LONG) == CUI_A_SCAN_BAND && u.scan_dir == -1);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(chanui_owns_keys(&u));
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_SCAN && strcmp(line, "SCAN band down") == 0 && !lab[0]);
    chanui_scan_hz(&u, 14074000u);                  /* labels-over: the scan's frequency after its direction */
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_SCAN && strcmp(line, "SCAN band down 14.074.000") == 0);
    chanui_scan_state(&u, false, SCAN_STOP_KEY, SCAN_NO_MEM);
    CHECK(u.scan_hz == 0 && strcmp((chanui_text(&u, lab, line, &cur), line), "Scan stopped: key") == 0);
}

static void t_store(void)
{
    struct chanui u;
    three();
    chanui_init(&u, CHAN_COUNT);
    const struct chanui_vfo v = { 145500000, 145500000 - 600000, 5, 12, 0, 0, 0, 0 };
    chanui_set_vfo(&u, &v);
    CHECK(enter(&u, 5) == CUI_A_ENTER);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.state == CUI_PICK && u.pick == 5);
    CHECK(chanui_turn(&u, 5) == CUI_A_DRAW && u.pick == 10);      /* empty ones too */
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_PICK && strcmp(lab, "CH011") == 0 && strstr(line, "(empty)"));
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.name.len == 0);
    chanui_turn(&u, 8);                                           /* H */
    chanui_key(&u, CUI_K_RIGHT);
    chanui_key(&u, CUI_K_UP); chanui_turn(&u, 8);                 /* I */
    chanui_text(&u, lab, line, &cur);
    CHECK(strncmp(line, "Name: HI__________", 18) == 0 && cur == 7);
    const int before = stores;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == 10);
    CHECK(stores == before + 1);
    const chan_record_t *r = chan_get(10);
    CHECK(r->rx_hz == 145500000 && r->tx_hz == 144900000 && r->tx_ctcss == 12 && r->rx_mode == 5);
    CHECK(memcmp(r->name, "HI\0", 3) == 0 && (r->flags & CHAN_FLAG_SPLIT));
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, " SPL TON") != NULL);
    /* storing over a channel keeps its name when kept; a refused store leaves it as it was */
    chanui_key(&u, CUI_K_LEFT);                                   /* the pick: ◀ ▶ press since keys-1 */
    u.pick = 9;
    chanui_key(&u, CUI_K_MENU);
    CHECK(u.name.len == 5 && strcmp(u.name.c, "RPT A") == 0);
    chanui_key(&u, CUI_K_LEFT_LONG);                              /* clear */
    CHECK(u.name.len == 0);
    chanui_key(&u, CUI_K_RIGHT_LONG);                             /* keep: the stored name again */
    CHECK(strcmp(u.name.c, "RPT A") == 0);
    refuse = 1;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_REFUSED && chan_get(9)->rx_hz == 147000000);
    refuse = 0;
    /* cancel from the pick */
    chanui_key(&u, CUI_K_RIGHT);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_CHAN);
}

static void t_menu(void)
{
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1], nm[CHAN_NAME_LEN + 1];
    int cur;
    three();
    chanui_init(&u, CHAN_COUNT);
    enter(&u, 5);                                                 /* channel 5 */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_MENU && u.item == CUI_I_TXTONE);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Menu TX tone  off") == 0);
    chanui_key(&u, CUI_K_MENU);
    CHECK(u.state == CUI_EDIT && chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && chan_get(5)->tx_ctcss == 1);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Edit TX tone  67.0 Hz") == 0);
    CHECK(chanui_turn(&u, -2) == CUI_A_RECALL && chan_get(5)->tx_ctcss == MEMMAP_TONES);   /* wraps */
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, CUI_I_OFFSET - CUI_I_TXTONE);
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 3) == CUI_A_RECALL && chan_get(5)->tx_hz == 146520000 + 600000);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "+600 kHz") != NULL);
    CHECK(chanui_turn(&u, -4) == CUI_A_RECALL && chan_get(5)->tx_hz == 146520000 - 100000);
    chanui_key(&u, CUI_K_LEFT);
    chanui_turn(&u, -1);                                          /* DCS */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 1) == CUI_A_RECALL && EXT[5][0] == CHANUI_EXT_VERSION && EXT[5][CHANUI_EXT_DCS] == 1);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "D023N") != NULL);
    chanui_turn(&u, (int)OPROTO_DCS_CODES);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "D023I") != NULL);
    chanui_turn(&u, -1 - (int)OPROTO_DCS_CODES);
    CHECK(EXT[5][CHANUI_EXT_DCS] == 0);
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, 2);                                           /* power */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_ext_power(5) == 0 && chanui_turn(&u, 5) == CUI_A_RECALL && chanui_ext_power(5) == 5);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "full") != NULL);
    /* power-steps-2: in steps, the step a channel's power recalls as, no higher than its drive */
    CHECK(chanui_power_step(0) == 0 && chanui_power_step(1) == 1 && chanui_power_step(2) == 1 &&
          chanui_power_step(3) == 2 && chanui_power_step(4) == 6 && chanui_power_step(5) == 25);
    CHECK(chanui_power_from_step(25) == 5 && chanui_power_from_step(24) == 4 && chanui_power_from_step(6) == 4 &&
          chanui_power_from_step(5) == 3 && chanui_power_from_step(2) == 3 && chanui_power_from_step(1) == 1 &&
          chanui_power_from_step(0) == 1);
    chanui_power_steps(true);
    {   /* chan-steps: the programmer sets any step 1-25, then as the VFO, and wraps */
        chanui_text(&u, lab, line, &cur);
        CHECK(strstr(line, "step 25") != NULL && chanui_ext_step(5) == 25);
        for (int s = 24; s >= 1; s--) {
            char want[12];
            snprintf(want, sizeof want, "step %d", s);
            chanui_turn(&u, -1);
            chanui_text(&u, lab, line, &cur);
            CHECK(strstr(line, want) != NULL && chanui_ext_step(5) == s && EXT[5][CHANUI_EXT_STEP] == s &&
                  chanui_ext_power(5) == chanui_power_from_step((uint8_t)s));
        }
        chanui_turn(&u, -1);
        chanui_text(&u, lab, line, &cur);
        CHECK(strstr(line, "as VFO") != NULL && chanui_ext_step(5) == 0 && chanui_ext_power(5) == 0);
        chanui_turn(&u, -1);
        CHECK(chanui_ext_step(5) == 25);
        chanui_turn(&u, 1);
        CHECK(chanui_ext_step(5) == 0);
        chanui_turn(&u, 25);
        CHECK(chanui_ext_step(5) == 25 && chanui_ext_power(5) == 5);
    }
    chanui_power_steps(false);
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, 1);                                           /* skip */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 1) == CUI_A_RECALL && (chan_get(5)->flags & CHAN_FLAG_SKIP));
    struct scan_target t;
    CHECK(!chanui_scan_mem(NULL, 5, &t));
    refuse = 1;
    CHECK(chanui_turn(&u, 1) == CUI_A_REFUSED && (chan_get(5)->flags & CHAN_FLAG_SKIP));
    refuse = 0;
    chanui_key(&u, CUI_K_AF_LONG);
    chanui_text(&u, lab, line, &cur);
    CHECK(u.state == CUI_CHAN && strstr(line, " SPL TON SKP") != NULL);
    /* rename */
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, CUI_I_NAME);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.renaming && u.name.len == 7);
    chanui_turn(&u, 1);                                           /* appends A */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_MENU);
    memcpy(nm, chan_get(5)->name, CHAN_NAME_LEN); nm[CHAN_NAME_LEN] = 0;
    CHECK(strcmp(nm, "SIMPLEXA") == 0);
    /* clear, after a confirm */
    chanui_turn(&u, 1);
    CHECK(u.item == CUI_I_CLEAR && chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_CONFIRM);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Clear CH006? MENU yes, any key no") == 0);
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_DRAW && u.state == CUI_MENU && chanui_in_use(5));
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_RECALL && !chanui_in_use(5) && u.cur == 9 && u.state == CUI_CHAN);
    CHECK(chan_get(5)->name[0] == 0 && !(chan_get(5)->flags & CHAN_FLAG_SKIP));
    /* the last channel cleared: back to VFO mode */
    put(9, 0, 0, "", 0); put(900, 0, 0, "", 0);
    put(7, 50000000, 50000000, "", 0);
    chan_init(&BE);
    u.cur = 7; u.state = CUI_MENU; u.item = CUI_I_CLEAR;
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_edit(7, CUI_I_SKIP, 1) == -1);                   /* not in use */
}

static void t_list(void)
{
    struct chanui u;
    struct chanui_row w;
    char lab[9], line[CHANUI_LINE + 1], nm5[CHAN_NAME_LEN];
    int cur;
    reset();
    three();
    chanui_init(&u, CHAN_COUNT);
    const struct chanui_vfo v = { 7074000, 7074000, 0, 0, 0, 42, 3, 0 };
    chanui_set_vfo(&u, &v);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && chanui_in_list(&u) && u.cur == 0);
    CHECK(chanui_owns_keys(&u) && chanui_text(&u, lab, line, &cur) == CUI_C_NORMAL && strstr(line, "save the VFO"));
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_NONE && u.state == CUI_LIST);       /* an empty line: no menu */
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_NONE && u.state == CUI_LIST);  /* no scan from the list */
    CHECK(chanui_key(&u, CUI_K_DOWN) == CUI_A_DRAW && u.cur == CHAN_COUNT - 1);    /* wraps */
    CHECK(chanui_turn(&u, 2) == CUI_A_DRAW && u.cur == 1);
    CHECK(chanui_key(&u, CUI_K_UP_LONG) == CUI_A_DRAW && u.cur == 2);
    /* save on an empty line: the name entry, MENU skips it; frequency, mode, filter, power */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.pick == 2);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == 2 && chanui_in_use(2));
    const chan_record_t *r = chan_get(2);
    CHECK(r->rx_hz == 7074000 && r->tx_hz == 7074000 && r->rx_mode == 0 && r->filter_path == 42 && r->name[0] == 0);
    CHECK(chanui_ext_power(2) == 3 && chanui_filter(2) == 42);
    chanui_list_row(2, &w);
    CHECK(w.used && strcmp(w.num, "3") == 0 && strcmp(w.freq, "7.07400") == 0 && strcmp(w.mode, "USB") == 0 && strcmp(w.marks, "     ") == 0);
    chanui_list_row(3, &w);
    CHECK(!w.used && strcmp(w.name, "(empty)") == 0 && !w.freq[0] && !w.mode[0]);
    /* a refused save stays in the list and says so */
    CHECK(chanui_turn(&u, 1) == CUI_A_DRAW && u.cur == 3);
    refuse = 1;
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_REFUSED && u.state == CUI_LIST && !chanui_in_use(3));
    refuse = 0;
    /* RIGHT on a used line: its menu, save over first, asked once more, the name kept */
    memcpy(nm5, chan_get(5)->name, CHAN_NAME_LEN);
    chanui_list_row(5, &w);
    CHECK(w.used && strcmp(w.num, "6") == 0 && w.freq[0] && w.mode[0]);
    CHECK(chanui_turn(&u, 2) == CUI_A_DRAW && u.cur == 5);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.state == CUI_MENU && u.item == CUI_I_SAVE);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_CONFIRM);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "Save over CH006? MENU yes, any key no") != NULL);
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_DRAW && u.state == CUI_MENU && chan_get(5)->rx_hz != 7074000);   /* no */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && chan_get(5)->rx_hz == 7074000);
    CHECK(memcmp(chan_get(5)->name, nm5, CHAN_NAME_LEN) == 0 && chan_get(5)->filter_path == 42);
    /* the list's menu wraps over save over; LEFT back to the list */
    chanui_key(&u, CUI_K_RIGHT);
    CHECK(chanui_turn(&u, 1) == CUI_A_DRAW && u.item == CUI_I_TXTONE);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_LIST);
    /* clear from the list: asked, then back to the list */
    chanui_key(&u, CUI_K_RIGHT);
    chanui_turn(&u, CUI_I_CLEAR - CUI_I_SAVE);
    CHECK(u.item == CUI_I_CLEAR && chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_CONFIRM);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && !chanui_in_use(5));
    /* LEFT closes it: the VFO as it was */
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_VFO && !chanui_in_list(&u) && u.cur == 0);
    /* a used line: channel mode; its own menu has no save over */
    CHECK(enter(&u, 9) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 9 && !chanui_in_list(&u));
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, -1) == CUI_A_DRAW && u.item == CUI_I_CLEAR);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_CHAN);
    /* from channel mode: on the channel in use; BAND held closes from any depth, recalling it */
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == 9);
    chanui_turn(&u, -7);
    chanui_key(&u, CUI_K_RIGHT);
    CHECK(u.state == CUI_MENU && u.cur == 2);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == 9);
    CHECK(enter(&u, 2) == CUI_A_RECALL && u.cur == 2 && u.state == CUI_CHAN);
    /* A/B: the VFO, from the list in channel mode and in VFO mode */
    chanui_key(&u, CUI_K_AF_LONG);
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO && !chanui_in_list(&u));
    chanui_key(&u, CUI_K_AF_LONG);
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_DRAW && u.state == CUI_VFO && !chanui_in_list(&u));
    /* the channel in use cleared from the list: closing goes to the next in use */
    CHECK(enter(&u, 2) == CUI_A_ENTER && u.cur == 2);
    chanui_key(&u, CUI_K_AF_LONG);
    chanui_key(&u, CUI_K_RIGHT);
    chanui_turn(&u, -1);
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && !chanui_in_use(2));
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == 9);
    /* the screen's first line */
    CHECK(chanui_list_top(0, 15, 1000) == 0 && chanui_list_top(20, 15, 1000) == 13);
    CHECK(chanui_list_top(999, 15, 1000) == 985 && chanui_list_top(5, 15, 10) == 0);
    CHECK(chanui_first_empty(CHAN_COUNT) == 0);
}

/* The filter byte: the stock record's 0x32 (ours 0x56), UHSDR's filter path; anything else the mode's. */
static void t_filter(void)
{
    reset();
    three();
    chan_record_t r = *chan_get(9);
    CHECK(chanui_filter(9) == 0);                   /* as three() left it */
    r.filter_path = 4; chan_write_record(9, &r);
    CHECK(chanui_filter(9) == 4);
    r.filter_path = 0xFFFF; chan_write_record(9, &r);   /* erased */
    CHECK(chanui_filter(9) == 0);
    r.filter_path = CHANUI_FILTER_PATHS; chan_write_record(9, &r);
    CHECK(chanui_filter(9) == 0);
    r = *chan_get(3); r.filter_path = 4; chan_write_record(3, &r);   /* an empty channel */
    CHECK(chanui_filter(3) == 0 && offsetof(chan_record_t, filter_path) == 0x56);
}

static void t_scanrange(void)
{
    struct chanui u;
    struct scan_target t;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    reset();
    three();
    chanui_init(&u, CHAN_COUNT);
    chanui_set_scan(&u, 0, 1, 1000);
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_BAND && !u.scan_chan && chanui_scan_ctx(&u) == NULL);
    chanui_set_scan(&u, 2, 1, 1000);                /* the channels, in VFO mode */
    CHECK(chanui_key(&u, CUI_K_LEFT_LONG) == CUI_A_SCAN_MEM && u.scan_chan && u.scan_dir == -1 && chanui_scan_ctx(&u) == NULL);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "SCAN channels down") == 0);
    chanui_scan_hz(&u, 7074000u);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "SCAN channels down 7.074.000") == 0);
    chanui_scan_state(&u, false, SCAN_STOP_KEY, SCAN_NO_MEM);
    chanui_set_scan(&u, 1, 901, 7);                 /* two channels, either order */
    const struct chanui_range *g = chanui_scan_ctx(&u);
    CHECK(g && g->lo == 6 && g->hi == 900 && chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_MEM);
    CHECK(!chanui_scan_mem((void *)g, 5, &t) && chanui_scan_mem(NULL, 5, &t) == chanui_in_use(5) && chanui_in_use(5));
    CHECK(chanui_scan_mem((void *)g, 9, &t) == chanui_scan_mem(NULL, 9, &t));
    CHECK(chanui_scan_mem((void *)g, 900, &t) == chanui_scan_mem(NULL, 900, &t));
    u.cur = 0;
    CHECK(chanui_scan_first(&u) == 6);
    u.cur = 9;
    CHECK(chanui_scan_first(&u) == 9);
    u.state = CUI_CHAN;
    CHECK(chanui_scan_ctx(&u) == NULL && chanui_scan_first(&u) == 9);   /* channel mode: all of them */
    u.state = CUI_VFO;
    chanui_set_scan(&u, 1, 0, 5000);
    CHECK(u.range.lo == 0 && u.range.hi == CHAN_COUNT - 1);
    chanui_set_scan(&u, 7, 1, 1);
    CHECK(u.scan_range == 0);
    /* the priority channel: 1-based, 0 off, an empty one off */
    CHECK(!chanui_prio(0, &t) && !chanui_prio(1, &t) && !chanui_prio(CHAN_COUNT + 1, &t));
    CHECK(chanui_prio(10, &t) && t.hz == chan_get(9)->rx_hz && t.mode == chan_get(9)->rx_mode);
}

/* What a build before chan-steps-2 reads of our extension (chanui.c at c78af1bd: ext_read and
 * chanui_ext_power), by its own numbers: version 1 or none, the level in byte 2 (above 5: as the VFO), the
 * DCS in bytes 3 and 4. */
static void old_read(uint16_t idx, uint8_t *lv, uint8_t *dcs, uint8_t *inv)
{
    uint8_t e[CHAN_EXT_SIZE];
    if (chan_get_ext(idx, e) != 0 || e[0] != 1) memset(e, 0, sizeof e);
    *lv = e[2] <= 5 ? e[2] : 0;
    *dcs = e[3];
    *inv = e[4] & 1;
}

/* An older build sees the DCS and the step's nearest level, a power not above the step. */
static int old_sees(uint16_t idx, uint8_t step)
{
    uint8_t lv, dcs, inv;
    old_read(idx, &lv, &dcs, &inv);
    return dcs == 0x11 && inv == 1 && lv == (step ? chanui_power_from_step(step) : 0) && chanui_power_step(lv) <= step;
}

/* chan-steps(-2): the step in our extension, layout 1. A record with byte 5 at 0 (every one written
 * before) reads with its level's step and is not written by a read; every step 0-25 round-trips and an
 * older build reads its DCS and nearest level; a level an older build changes wins over the step left in
 * byte 5; 26 is refused, or read as 0 (as the VFO). */
static void t_steps(void)
{
    static const uint8_t old_step[CHANUI_POWERS + 2] = { 0, 1, 1, 2, 6, 25, 0 };   /* 6: no level, as the VFO */
    const char name[CHAN_NAME_LEN] = "S";
    reset();
    put(7, 145500000, 145500000, "S", 0);
    chan_init(&BE);
    for (uint8_t p = 0; p <= CHANUI_POWERS + 1; p++) {
        const uint8_t v1[CHAN_EXT_SIZE] = { 1, 0, p, 0x11, 1 };
        CHECK(chan_set_ext(7, v1) == 0);
        const int n = stores;
        CHECK(chanui_ext_step(7) == old_step[p] && chanui_ext_power(7) == (p <= CHANUI_POWERS ? p : 0));
        CHECK(EXT[7][0] == 1 && EXT[7][CHANUI_EXT_STEP] == 0 && stores == n);   /* a read writes nothing */
    }
    chanui_power_steps(true);
    {   /* the next edit keeps layout 1 and the DCS */
        const uint8_t v1[CHAN_EXT_SIZE] = { 1, 0, 4, 0x11, 1 };
        CHECK(chan_set_ext(7, v1) == 0 && chanui_edit(7, CUI_I_POWER, 1) == 0);
        CHECK(EXT[7][0] == CHANUI_EXT_VERSION && EXT[7][CHANUI_EXT_STEP] == 7 && EXT[7][CHANUI_EXT_POWER] == 4 &&
              EXT[7][CHANUI_EXT_DCS] == 0x11 && EXT[7][CHANUI_EXT_DCS_INV] == 1);
    }
    for (uint8_t s = 0; s <= CHANUI_STEPS; s++) {   /* the link's set, and a save from the VFO in steps */
        CHECK(chanui_set_step(7, s) == 0 && chanui_ext_step(7) == s && EXT[7][CHANUI_EXT_STEP] == s);
        CHECK(EXT[7][0] == 1 && old_sees(7, s));
        CHECK(chanui_set_step(7, 0) == 0 && chanui_ext_step(7) == 0);
        const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 0, s };
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_ext_step(7) == s &&
              chanui_ext_power(7) == (s ? chanui_power_from_step(s) : 0) && old_sees(7, s));
    }
    {   /* an older build edits: its level wins over the step it left; its DCS edit keeps the step */
        uint8_t e[CHAN_EXT_SIZE];
        CHECK(chanui_set_step(7, 10) == 0 && chan_get_ext(7, e) == 0 && e[2] == 4);
        e[3] = 0x12;
        CHECK(chan_set_ext(7, e) == 0 && chanui_ext_step(7) == 10);
        e[2] = 3;
        CHECK(chan_set_ext(7, e) == 0 && chanui_ext_step(7) == 2 && chanui_ext_power(7) == 3);
        e[2] = 0;
        CHECK(chan_set_ext(7, e) == 0 && chanui_ext_step(7) == 0 && chanui_ext_power(7) == 0);
        CHECK(chanui_set_step(7, CHANUI_STEPS) == 0);
    }
    CHECK(chanui_set_step(7, 26) == -1 && chanui_ext_step(7) == 25 && chanui_set_step(8, 5) == -1);   /* 8 empty */
    {
        const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 4, 26 };   /* no step: the level's */
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_ext_step(7) == 6 && chanui_ext_power(7) == 4);
        const uint8_t bad[CHAN_EXT_SIZE] = { CHANUI_EXT_VERSION, 0, 9, 0, 0, 26 };
        CHECK(chan_set_ext(7, bad) == 0 && chanui_ext_step(7) == 0 && chanui_ext_power(7) == 0);
        const uint8_t other[CHAN_EXT_SIZE] = { 9, 0, 3, 0, 0, 12 };
        CHECK(chan_set_ext(7, other) == 0 && chanui_ext_step(7) == 0 && chanui_ext_power(7) == 0);
    }
    chanui_power_steps(false);
}

static void t_cat(void)   /* CAT 0x42 (link-fix): 1 channel mode without the list, 0 VFO mode */
{
    struct chanui u;
    reset();
    chanui_init(&u, CHAN_COUNT);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_EMPTY && u.state == CUI_VFO && !u.list);    /* none stored */
    three();
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_NONE && u.state == CUI_VFO);                /* VFO mode already */
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.state == CUI_CHAN && !u.list && u.cur == 5);   /* 0 empty: the next */
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == 5);  /* channel mode: recalled */
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && u.cur == 9);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_LEAVE && u.state == CUI_VFO && u.cur == 9);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 9);   /* the last channel */
    /* the list opened in channel mode */
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && u.list);
    chanui_turn(&u, 1);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_RECALL && u.state == CUI_CHAN && !u.list && u.cur == 9);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.list);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_LEAVE && u.state == CUI_VFO && !u.list && u.cur == 9);
    /* the list opened in VFO mode, on the first empty one */
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.list && u.cur == 0);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.state == CUI_CHAN && !u.list && u.cur == 9);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.list && u.cur == 0);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_DRAW && u.state == CUI_VFO && !u.list && u.cur == 9);
    /* refused: 2 and above, a scan, the channel menu (from channel mode and from the list) */
    CHECK(chanui_cat_mode(&u, 2) == CUI_A_NONE && u.state == CUI_VFO);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.state == CUI_CHAN);
    CHECK(chanui_cat_mode(&u, 2) == CUI_A_NONE && u.state == CUI_CHAN);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_NONE && u.state == CUI_CHAN && u.scanning);
    chanui_scan_state(&u, false, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_MENU);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_NONE && u.state == CUI_MENU);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_NONE && u.state == CUI_MENU);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_CHAN);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.list);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.state == CUI_MENU && u.list);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_NONE && u.state == CUI_MENU && u.list);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_NONE && u.state == CUI_MENU && u.list);
}

static void t_linkscan(void)   /* ctl-scan: the link's SCAN_CTL gives what the scan keys give */
{
    CHECK(CUI_LS_STOP == OPROTO_SCAN_STOP && CUI_LS_START == OPROTO_SCAN_START && CUI_LS_SKIP == OPROTO_SCAN_SKIP);
    CHECK(CUI_LS_KEYS == OPROTO_SCAN_KEYS && CUI_LS_BAND == OPROTO_SCAN_BAND && CUI_LS_CHANNELS == OPROTO_SCAN_CHANNELS);
    struct chanui u, v;
    for (uint8_t range = 0; range < 3; range++)
        for (uint8_t st = 0; st < 2; st++)
            for (uint8_t down = 0; down < 2; down++) {
                chanui_init(&u, 100);
                u.state = st ? CUI_CHAN : CUI_VFO; u.scan_range = range;
                v = u;
                const enum chanui_act k = chanui_key(&v, down ? CUI_K_LEFT_LONG : CUI_K_RIGHT_LONG);
                const enum chanui_act a = chanui_link_scan(&u, CUI_LS_START, CUI_LS_KEYS, down);
                CHECK(a == k && (a == CUI_A_SCAN_MEM || a == CUI_A_SCAN_BAND));
                CHECK(u.scan_dir == v.scan_dir && u.scan_chan == v.scan_chan);
                CHECK(a == (st || range ? CUI_A_SCAN_MEM : CUI_A_SCAN_BAND));
            }
    chanui_init(&u, 100);
    u.state = CUI_VFO; u.scan_range = 2;
    CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_BAND, 0) == CUI_A_SCAN_BAND && u.scan_chan == 0);
    u.scan_range = 0;
    CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_CHANNELS, 1) == CUI_A_SCAN_MEM && u.scan_chan == 1 && u.scan_dir == -1);
    CHECK(chanui_link_scan(&u, CUI_LS_START, 3, 0) == CUI_A_NONE);
    CHECK(chanui_link_scan(&u, CUI_LS_STOP, 0, 0) == CUI_A_NONE);   /* nothing to stop */
    CHECK(chanui_link_scan(&u, CUI_LS_SKIP, 0, 0) == CUI_A_NONE);
    u.state = CUI_CHAN;
    CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_BAND, 0) == CUI_A_NONE);   /* the keys scan only channels here */
    u.state = CUI_MENU;
    CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_KEYS, 0) == CUI_A_NONE);
    u.state = CUI_VFO; u.scanning = 1; v = u;
    CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_KEYS, 0) == CUI_A_NONE);   /* one runs */
    CHECK(chanui_link_scan(&u, CUI_LS_STOP, 0, 0) == CUI_A_SCAN_STOP && chanui_key(&v, CUI_K_OTHER) == CUI_A_SCAN_STOP);
    CHECK(chanui_link_scan(&u, CUI_LS_SKIP, 0, 1) == chanui_key(&v, CUI_K_LEFT) && u.scan_dir == -1 && v.scan_dir == -1);
    CHECK(chanui_link_scan(&u, CUI_LS_SKIP, 0, 0) == CUI_A_SCAN_UP && u.scan_dir == 1);
}

int main(void)
{
    t_steps();
    t_next();
    t_name();
    t_mode();
    t_store();
    t_menu();
    t_list();
    t_filter();
    t_scanrange();
    t_cat();
    t_linkscan();
    printf("test_chanui: %d failed\n", fails);
    return fails != 0;
}
