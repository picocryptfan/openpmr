/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/chanui: channel mode's keys, the name entry, the channel
 * menu's edits, the memory scan source and the screen text. Made-up channels only.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "chanui.h"
#include "cat_proto.h"   /* steps-30-fix: CAT_M_USB, CAT_M_NFM */
#include "memmap.h"
#include "oproto.h"
#include "keys.h"
#include "worldchan.h"
#include "txpolicy.h"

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

/* world-list: the user's own list: BAND held from one of its channels, and from the VFO MENU on the first page's first line */
static bool olist(struct chanui *u)
{
    if (chanui_key(u, CUI_K_AF_LONG) != CUI_A_DRAW || !u->list) return false;
    if (u->state == CUI_LISTS) { u->sel = WC_P_MINE; if (chanui_key(u, CUI_K_MENU) != CUI_A_DRAW) return false; }
    return u->state == CUI_LIST;
}

/* BAND held opens the channels list (the owner, 2 Dec 2026): channel mode is a pick from it. */
static enum chanui_act enter(struct chanui *u, uint16_t ch)
{
    if (!olist(u)) return CUI_A_NONE;
    chanui_turn(u, (int)ch - (int)u->cur);
    return chanui_key(u, CUI_K_MENU);
}

static void t_mode(void)
{
    struct chanui u;
    reset();
    chanui_init(&u, CHAN_COUNT);
    CHECK(!chanui_owns_keys(&u));
    CHECK(olist(&u) && u.cur == 0);   /* none stored: the list */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_VFO);
    three();
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_NONE);   /* VFO mode: UP is not ours */
    CHECK(enter(&u, 5) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 5);
    CHECK(chanui_owns_keys(&u));
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && u.cur == 9);
    CHECK(chanui_turn(&u, 2) == CUI_A_RECALL && u.cur == 5);   /* 900, then wrap to 5 */
    CHECK(chanui_key(&u, CUI_K_DOWN) == CUI_A_RECALL && u.cur == 900);
    CHECK(olist(&u) && u.cur == 900);   /* on the one in use */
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
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_SCAN && strcmp(line, "SCAN band down L:down R:up") == 0 && !lab[0]);
    chanui_scan_hz(&u, 14074000u);                  /* labels-over: the scan's frequency after its direction */
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_SCAN && strcmp(line, "SCAN band down 14.074.000") == 0);   /* fix-359: 32 characters fit, so no hint; the key line names the arrows */
    chanui_scan_state(&u, false, SCAN_STOP_KEY, SCAN_NO_MEM);
    CHECK(u.scan_hz == 0 && strcmp((chanui_text(&u, lab, line, &cur), line), "Scan stopped: key") == 0);
}

static void t_store(void)
{
    struct chanui u;
    three();
    chanui_init(&u, CHAN_COUNT);
    const struct chanui_vfo v = { 145500000, 145500000 - 600000, 5, 12, 0, 0, 0, 0, 0 };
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
        CHECK(chanui_ext_step(5) == 25);   /* steps-30-fix: the top until the glue sets the board's */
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
    CHECK(strcmp(line, "Clear CH006? MENU yes, LEFT no") == 0);
    static const uint8_t not_no[] = { CUI_K_UP, CUI_K_DOWN, CUI_K_RIGHT, CUI_K_MENU_LONG, CUI_K_OTHER };
    for (unsigned i = 0; i < sizeof not_no; i++)   /* fix-359-2: only the keys the line names answer it */
        CHECK(chanui_key(&u, not_no[i]) == CUI_A_NONE && u.state == CUI_CONFIRM && chanui_in_use(5));
    CHECK(chanui_turn(&u, 1) == CUI_A_NONE && u.state == CUI_CONFIRM);
    {   /* the longest channel number: whole on the main screen (32 characters of the 16 px font) and in the list (40) */
        struct chanui l = u;
        l.count = 1000; l.cur = 999;
        chanui_text(&l, lab, line, &cur);
        CHECK(strcmp(line, "Clear CH1000? MENU yes, LEFT no") == 0 && strlen(line) <= 32);
        l.list = 1; l.confirm = CUI_I_SAVE;
        chanui_text(&l, lab, line, &cur);
        CHECK(strcmp(line, "Save over CH1000? MENU yes, LEFT no") == 0 && strlen(line) < CHANUI_LINE);
    }
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_MENU && chanui_in_use(5));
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
    const struct chanui_vfo v = { 7074000, 7074000, 0, 0, 0, 42, 3, 0, 0 };
    chanui_set_vfo(&u, &v);
    CHECK(olist(&u) && chanui_in_list(&u) && u.cur == 0);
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
    CHECK(strstr(line, "Save over CH006? MENU yes, LEFT no") != NULL);
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_NONE && u.state == CUI_CONFIRM);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_MENU && chan_get(5)->rx_hz != 7074000);   /* no */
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
    /* LEFT is back to the lists, and closes them: the VFO as it was */
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_LISTS && chanui_in_list(&u));
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_VFO && !chanui_in_list(&u) && u.cur == 0);
    /* a used line: channel mode; its own menu has no save over */
    CHECK(enter(&u, 9) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 9 && !chanui_in_list(&u));
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, -1) == CUI_A_DRAW && u.item == CUI_I_CLEAR);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_CHAN);
    /* from channel mode: on the channel in use; BAND held closes from any depth, recalling it */
    CHECK(olist(&u) && u.cur == 9);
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
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_LISTS);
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
    CHECK(strcmp(line, "SCAN chans down L:down R:up") == 0);
    chanui_scan_hz(&u, 7074000u);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "SCAN chans down 7.074.000") == 0);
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
        const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 0, s, 0 };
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
    for (uint8_t s = 26; s <= 30; s++) {   /* steps-30-fix (M2): a channel saved at 26-30 comes back at its own step */
        const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 4, s, 0 };
        /* a 1-25 build finds 26-30 past its top and reads byte 2, level 5 (full): step 25 */
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_ext_step(7) == s && chanui_ext_power(7) == 5 && EXT[7][CHANUI_EXT_POWER] == 5);
        CHECK(chanui_set_step(7, 0) == 0 && chanui_set_step(7, s) == 0 && chanui_ext_step(7) == s && EXT[7][CHANUI_EXT_STEP] == s);
    }
    {   /* steps-30-fix round 2: the programmer offers steps to the radio's top for the channel's mode */
        struct chanui_vfo v = { 14200000, 14200000, CAT_M_USB, 0, 0, 0, 0, 25, 0 };
        chanui_step_tops(30, 25);
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_edit(7, CUI_I_POWER, 1) == 0 && chanui_ext_step(7) == 26);
        chanui_step_tops(25, 25);   /* a variant whose 26-30 add no drive: 25 wraps to as VFO */
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_edit(7, CUI_I_POWER, 1) == 0 && chanui_ext_step(7) == 0);
        chanui_step_tops(30, 25);
        v.mode = CAT_M_NFM;   /* FM: 25 */
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_edit(7, CUI_I_POWER, 1) == 0 && chanui_ext_step(7) == 0);
        v.step = 28;   /* a step above the top is kept; the next turn goes on from the top */
        CHECK(chanui_store_vfo(7, &v, name) == 0 && chanui_ext_step(7) == 28 && chanui_edit(7, CUI_I_POWER, -1) == 0
              && chanui_ext_step(7) == 24);
        chanui_step_tops(25, 25);
        CHECK(chanui_set_step(7, 30) == 0);   /* as the block before left it */
    }
    CHECK(chanui_set_step(7, 31) == -1 && chanui_ext_step(7) == 30 && chanui_set_step(8, 5) == -1);   /* 8 empty */
    {
        const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 4, 31, 0 };   /* no step: the level's */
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
    CHECK(olist(&u) && u.list);
    chanui_turn(&u, 1);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_RECALL && u.state == CUI_CHAN && !u.list && u.cur == 9);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.list);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_LEAVE && u.state == CUI_VFO && !u.list && u.cur == 9);
    /* the list opened in VFO mode, on the first empty one */
    CHECK(olist(&u) && u.list && u.cur == 0);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.state == CUI_CHAN && !u.list && u.cur == 9);
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(olist(&u) && u.list && u.cur == 0);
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

/* chan-txoff: the TX row, stored with the record; refused on that channel, lifted on leaving it */
static void t_txoff(void)
{
    memset(ROM, 0, sizeof ROM); memset(has_ext, 0, sizeof has_ext); refuse = 0;
    put(3, 145500000, 145500000, "SIMPLEX", 0);
    put(4, 146520000, 146520000, "CALL", CHAN_FLAG_SKIP);       /* a record from before: no TX-off bit */
    put(5, 0, 0, "", CHAN_FLAG_TX_OFF);                          /* an empty one with the bit left over */
    chan_init(&BE);
    struct chanui u;
    chanui_init(&u, CHAN_COUNT);
    CHECK(u.on == CHANUI_ON_NONE && !chanui_tx_off(&u));
    char label[9], line[CHANUI_LINE + 1];
    int cursor;
    /* default and old records: TX on, shown "on" */
    u.state = CUI_CHAN; u.cur = 3; chanui_set_on(&u, 3);
    CHECK(!chanui_tx_off(&u));
    u.cur = 4; chanui_set_on(&u, 4);
    CHECK(!chanui_tx_off(&u));
    u.cur = 3; chanui_set_on(&u, 3);
    u.state = CUI_MENU; u.item = CUI_I_TX;
    chanui_text(&u, label, line, &cursor);
    CHECK(strstr(line, "TX") && strstr(line, " on") && !strstr(line, " off"));
    /* the TX row turned: off, stored, shown, refused at once (still on the channel, in its menu) */
    CHECK(chanui_edit(3, CUI_I_TX, 1) == 0 && (ROM[3].flags & CHAN_FLAG_TX_OFF));
    chanui_text(&u, label, line, &cursor);
    CHECK(strstr(line, " off") != NULL);
    CHECK(chanui_tx_off(&u));
    u.state = CUI_CHAN;
    CHECK(chanui_tx_off(&u));
    chanui_text(&u, label, line, &cursor);
    CHECK(strstr(line, "TXOFF") != NULL);
    put(8, 145500000, 145000000, "LONGNAMETWL", CHAN_FLAG_TX_OFF); ROM[8].tx_ctcss = 885; chan_init(&BE);   /* menus: a full line in a scan still says it whole */
    { struct chanui f; chanui_init(&f, CHAN_COUNT); f.state = CUI_CHAN; f.cur = 8; f.scanning = 1;
      chanui_text(&f, label, line, &cursor); CHECK(strncmp(line, "SCAN CH009 LONGNAMETWL TXOFF", 28) == 0); }
    /* the store round trip: kept over a reload, the rest of the record as it was */
    chan_init(&BE);
    CHECK((chan_get(3)->flags & CHAN_FLAG_TX_OFF) && chan_get(3)->rx_hz == 145500000 && !(chan_get(4)->flags & CHAN_FLAG_TX_OFF));
    /* another channel: lifted; back to it: refused again */
    CHECK(chanui_turn(&u, 1) == CUI_A_RECALL && u.cur == 4);
    chanui_set_on(&u, u.cur);
    CHECK(!chanui_tx_off(&u));
    CHECK(chanui_turn(&u, -1) == CUI_A_RECALL && u.cur == 3);
    chanui_set_on(&u, u.cur);
    CHECK(chanui_tx_off(&u));
    /* recall-keyed-9: lifted when the glue's apply names none (design section 3); key-ups wait until then */
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO && chanui_tx_off(&u));
    chanui_set_on(&u, CHANUI_ON_NONE);
    CHECK(!chanui_tx_off(&u));
    /* a band scan's retune or a channel out of range names no channel */
    u.state = CUI_CHAN; chanui_set_on(&u, CHAN_COUNT);
    CHECK(u.on == CHANUI_ON_NONE && !chanui_tx_off(&u));
    /* a new channel stored over an empty record: TX on */
    const struct chanui_vfo v = { 147000000, 147000000, 5, 0, 0, 0, 0, 0, 0 };
    char nm[CHAN_NAME_LEN] = "NEW";
    CHECK(chanui_store_vfo(5, &v, nm) == 0 && ROM[5].rx_hz == 147000000 && !(ROM[5].flags & CHAN_FLAG_TX_OFF));
    /* the TX row turned back: TX on */
    CHECK(chanui_edit(3, CUI_I_TX, -1) == 0 && !(ROM[3].flags & CHAN_FLAG_TX_OFF));
    u.cur = 3; chanui_set_on(&u, 3);
    CHECK(!chanui_tx_off(&u));
    /* review-251 F7: a save from the VFO over a channel with TX off: TX on, its skip kept */
    CHECK(chanui_edit(4, CUI_I_TX, 1) == 0 && (ROM[4].flags & CHAN_FLAG_TX_OFF));
    CHECK(chanui_store_vfo(4, &v, nm) == 0 && !(ROM[4].flags & CHAN_FLAG_TX_OFF) && (ROM[4].flags & CHAN_FLAG_SKIP));
    /* review-251 F2: a scan's channel (a band scan's priority look) counts in the VFO state too */
    CHECK(chanui_edit(3, CUI_I_TX, 1) == 0);
    u.state = CUI_VFO; chanui_scan_on(&u, 3);
    CHECK(u.on == 3 && chanui_tx_off(&u));
    chanui_set_on(&u, CHANUI_ON_NONE);           /* F3: a CAT, link or dial frequency: no channel's */
    CHECK(!chanui_tx_off(&u));
    chanui_set_on(&u, 3);                        /* applied in the VFO state (a VFO-mode stop): counted (design section 1) */
    CHECK(chanui_tx_off(&u));
    chanui_set_on(&u, CHANUI_ON_NONE); u.scanning = 1; chanui_scan_on(&u, 3);   /* design row 9: a look on 3 */
    CHECK(u.on == CHANUI_ON_NONE && chanui_tx_off(&u));
    chanui_scan_on(&u, CHANUI_ON_NONE);          /* a band step after the look */
    CHECK(u.on == CHANUI_ON_NONE && !chanui_tx_off(&u)); u.scanning = 0;
    chanui_set_on(&u, 3);
    /* review-251b R1/R2: a set that leaves the frequency as it is keeps the channel's TX off; a move lifts it */
    u.state = CUI_CHAN; u.cur = 3; chanui_set_on(&u, 3);
    CHECK(chanui_tx_off(&u));
    chanui_freq_moved(&u, 145500000u, 145500000u);               /* R1: a link STATE_SET of the frequency it is on */
    CHECK(u.on == 3 && chanui_tx_off(&u));
    u.scanning = 1; chanui_freq_moved(&u, 145500000u, 145510000u);   /* a scan keeps its own */
    CHECK(u.on == 3); u.scanning = 0;
    chanui_freq_moved(&u, 145500000u, 145510000u);               /* a real move: lifted by the glue's apply (design row 6) */
    CHECK(u.on == 3); chanui_set_on(&u, CHANUI_ON_NONE); CHECK(!chanui_tx_off(&u)); chanui_set_on(&u, 3);
    u.state = CUI_VFO; chanui_scan_on(&u, 3);                    /* R2 (b): the priority look's channel in the VFO */
    chanui_freq_moved(&u, 145500000u, 145500000u);
    CHECK(chanui_tx_off(&u));
    chanui_freq_moved(&u, 145500000u, 145505000u);               /* the knob's step: lifted by the apply, not here */
    CHECK(u.on == 3); chanui_set_on(&u, CHANUI_ON_NONE); CHECK(!chanui_tx_off(&u));
    /* review-251b R11 (the owner, 21 Dec 2026): a real move leaves channel mode for the VFO state, as A/B does */
    u.state = CUI_CHAN; u.cur = 3; u.list = 0; chanui_set_on(&u, 3);
    CHECK(!chanui_freq_moved(&u, 145500000u, 145500000u) && u.state == CUI_CHAN && u.on == 3);   /* no move */
    u.scanning = 1;
    CHECK(!chanui_freq_moved(&u, 145500000u, 145510000u) && u.state == CUI_CHAN);               /* a scan's own */
    u.scanning = 0;
    CHECK(chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_VFO && !chanui_owns_keys(&u)
          && u.on == 3);                                         /* CAT, Hamlib, link; `on` the apply's (design section 1) */
    u.state = CUI_MENU; u.item = CUI_I_TX;                                                       /* the channel's menu */
    CHECK(chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_VFO);
    u.state = CUI_NAME; u.renaming = 1;                                                          /* a rename */
    CHECK(chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_VFO && !u.renaming);
    u.state = CUI_LIST; u.list = 1; u.list_from = CUI_CHAN; u.list_back = 3; u.cur = 7;          /* the list from it */
    CHECK(chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_VFO && !u.list && u.cur == 3);
    u.state = CUI_LIST; u.list = 1; u.list_from = CUI_VFO; u.cur = 7;                            /* from the VFO: stays */
    CHECK(!chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_LIST && u.list && u.cur == 7);
    u.list = 0; u.state = CUI_VFO;
    CHECK(!chanui_freq_moved(&u, 145500000u, 146520000u) && u.state == CUI_VFO);                /* the VFO: nothing */
    /* review-251 (d): a record with other high flag bits set and bit 29 clear: TX on */
    put(6, 145600000, 145600000, "HIBITS", 0xD0000080u);
    chan_init(&BE);
    u.state = CUI_CHAN; u.cur = 6; chanui_set_on(&u, 6);
    CHECK(chanui_in_use(6) && !chanui_tx_off(&u));
    put(6, 145600000, 145600000, "HIBITS", 0xF0000080u);
    chan_init(&BE);
    CHECK(chanui_tx_off(&u));
}

/* review-260f 7: the channel in use emptied (a USB delete) while the list from channel mode is up */
static void t_gone(void)
{
    three();
    struct chanui u;
    chanui_init(&u, CHAN_COUNT);
    u.state = CUI_LIST; u.list = 1; u.list_from = CUI_CHAN; u.list_back = 5; u.cur = 900;
    put(5, 0, 0, "", 0); chan_init(&BE);
    CHECK(chanui_gone(&u) == 9 && u.list && u.state == CUI_LIST && u.list_back == 9 && u.cur == 900);  /* the next */
    put(9, 0, 0, "", 0); put(900, 0, 0, "", 0); chan_init(&BE);
    CHECK(chanui_gone(&u) == CHANUI_ON_NONE && !u.list && u.state == CUI_VFO && !chanui_owns_keys(&u));  /* none left */
    three();
    u.state = CUI_LIST; u.list = 1; u.list_from = CUI_VFO; u.list_back = 5; u.cur = 7;       /* from the VFO: stays */
    CHECK(chanui_gone(&u) == CHANUI_ON_NONE && u.list && u.state == CUI_LIST && u.cur == 7);
    u.list = 0; u.state = CUI_CHAN; u.cur = 5; put(5, 0, 0, "", 0); chan_init(&BE);            /* no list: as before */
    CHECK(chanui_gone(&u) == 9 && u.state == CUI_CHAN && u.cur == 9);
}

static void t_stepmark(void)   /* chan-step-mark: the programmer row marks a stored step above the mode's top */
{
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    const char name[CHAN_NAME_LEN] = "M";
    static const struct { uint8_t top, fm_top, mode, step; const char *want; } rows[] = {
        { 30, 25, CAT_M_NFM, 28, "step 25 (28)" },   /* FM on every board: step 25's power, as the main view marks */
        { 25, 25, CAT_M_USB, 28, "step 25 (28)" },   /* an A 0/1 board in USB */
        { 25, 25, CAT_M_NFM, 30, "step 25 (30)" },
        { 30, 25, CAT_M_USB, 28, "step 28" },        /* at or under the mode's top: as before */
        { 30, 25, CAT_M_NFM, 25, "step 25" },
        { 25, 25, CAT_M_USB, 12, "step 12" },
    };
    three();
    chanui_power_steps(true);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        const struct chanui_vfo v = { 14200000, 14200000, rows[i].mode, 0, 0, 0, 0, rows[i].step, 0 };
        chanui_step_tops(rows[i].top, rows[i].fm_top);
        CHECK(chanui_store_vfo(5, &v, name) == 0 && chanui_ext_step(5) == rows[i].step);
        chanui_init(&u, CHAN_COUNT);
        enter(&u, 5);
        chanui_key(&u, CUI_K_MENU);
        chanui_turn(&u, CUI_I_POWER - CUI_I_TXTONE);
        CHECK(u.state == CUI_MENU && u.item == CUI_I_POWER);
        chanui_text(&u, lab, line, &cur);
        const char *p = strstr(line, rows[i].want);
        CHECK(p != NULL && strlen(p) == strlen(rows[i].want));   /* the line ends there: no mark where none is due */
        if (!p || strlen(p) != strlen(rows[i].want)) printf("  stepmark row %u: \"%s\"\n", (unsigned)i, line);
    }
    chanui_step_tops(25, 25);
    chanui_power_steps(false);
}

/* menus: the key line in a state: a word it must hold, and its bytes inside mainview's fit (mv_keys_gap: 9 px each on the radio's font, 4 px gaps, 320 px) */
static void t_bar(const struct chanui *u, const char *has)
{
    unsigned n = 0, w = 4, hit = 0;
    const char *const *b = chanui_bar(u, &n);
    CHECK(b != NULL && n >= 2 && n <= 4);
    for (unsigned i = 0; b != NULL && i < 2 * n; i++) { w += 9u * (unsigned)strlen(b[i]) + 4u; hit |= strcmp(b[i], has) == 0; }
    CHECK(hit && w - 4u <= 320u);
}

/* chan-fix: A/B leaves channel mode from every state, the list too; the key map; the line's number and hints */
static void t_chanfix(void)
{
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    const struct chanui_vfo v = { 145500000, 145500000, 5, 0, 0, 0, 0, 0, 0 };
    unsigned nb = 0;
    static const uint8_t to[] = { CUI_CHAN, CUI_PICK, CUI_NAME, CUI_MENU, CUI_EDIT, CUI_CONFIRM };
    for (unsigned i = 0; i < sizeof to; i++) {
        three();
        chanui_init(&u, CHAN_COUNT);
        chanui_set_vfo(&u, &v);
        CHECK(enter(&u, 5) == CUI_A_ENTER && u.state == CUI_CHAN);
        switch (to[i]) {
        case CUI_PICK: chanui_key(&u, CUI_K_RIGHT); break;
        case CUI_NAME: chanui_key(&u, CUI_K_RIGHT); chanui_key(&u, CUI_K_MENU); break;
        case CUI_MENU: chanui_key(&u, CUI_K_MENU); break;
        case CUI_EDIT: chanui_key(&u, CUI_K_MENU); chanui_key(&u, CUI_K_MENU); break;
        case CUI_CONFIRM: chanui_key(&u, CUI_K_MENU); chanui_turn(&u, CUI_I_CLEAR - CUI_I_TXTONE); chanui_key(&u, CUI_K_MENU); break;
        default: break;
        }
        CHECK(u.state == to[i] && !u.list);
        t_bar(&u, i == 0 ? "hold ▶" : i == 1 ? "save here" : i == 2 ? "pick" : i == 3 ? "change" : i == 4 ? "done" : "yes");
        CHECK(strcmp(chanui_bar(&u, &nb)[nb * 2 - 2], "A/B") == 0 && strcmp(chanui_bar(&u, &nb)[nb * 2 - 1], "VFO") == 0);   /* the way out, in every state */
        CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO && !chanui_owns_keys(&u));
        CHECK(chanui_in_use(5) && stores == 0);   /* nothing stored or cleared on the way out */
        CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_NONE);   /* VFO mode: A/B is the VFO's own again */
        CHECK(chanui_bar(&u, &nb) == NULL && nb == 0);
        chanui_scan_state(&u, true, SCAN_STOP_NONE, SCAN_NO_MEM); t_bar(&u, "down"); t_bar(&u, "up"); t_bar(&u, "stop");
        chanui_scan_state(&u, false, SCAN_STOP_KEY, SCAN_NO_MEM);
    }
    three();                                          /* the list from the VFO, the name entry open: back to the VFO */
    chanui_init(&u, CHAN_COUNT);
    chanui_set_vfo(&u, &v);
    CHECK(olist(&u) && !chanui_in_use(u.cur));
    CHECK(chanui_bar(&u, &nb) == NULL);   /* the list has its own line */
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_NORMAL && strcmp(line, "MENU save the VFO  LEFT lists  A/B VFO") == 0);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.list);
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_DRAW && u.state == CUI_VFO && !u.list && stores == 0);
    chanui_set_vfo(&u, &v);                           /* and the save itself: list, empty line, MENU, MENU */
    CHECK(olist(&u) && chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW);
    const uint16_t at = u.pick;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && chanui_in_use(at) && chan_get(at)->rx_hz == 145500000);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == at);   /* go to it */
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(lab, "CH001") == 0 && strncmp(line, "CH001 ", 6) == 0 && strstr(line, "  MENU: menu") && strlen(line) <= 32);
    u.cur = 5;
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "CH006 SIMPLEX  MENU: menu") == 0);   /* fix-359: whole on the screen; A/B is on the key line */
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.state == CUI_PICK);
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_PICK && strcmp(line, "Replace CH006 SIMPLEX?") == 0);   /* fix-359-2: it says what goes; no room for the hint: the key line has "MENU save here" */
    u.state = CUI_CHAN;
    u.cur = 9;                                        /* a long line: the hint is left out whole, never cut */
    chanui_scan_state(&u, false, SCAN_STOP_SIGNAL, SCAN_NO_MEM);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "stop: signal") && !strstr(line, "A/B") && !strstr(line, "MENU"));
    /* the glue's key map (chanui_key_of): A/B pressed, BAND held, MENU and the knob, the rest stop a scan */
    CHECK(chanui_key_of(KEY_AB, false) == CUI_K_AB && chanui_key_of(KEY_AB, true) == 0xFF);
    CHECK(chanui_key_of(KEY_BAND, true) == CUI_K_AF_LONG && chanui_key_of(KEY_BAND, false) == 0xFF);
    CHECK(chanui_key_of(KEY_MENU, false) == CUI_K_MENU && chanui_key_of(KEY_KNOB, false) == CUI_K_MENU);
    CHECK(chanui_key_of(KEY_MENU, true) == CUI_K_MENU_LONG && chanui_key_of(KEY_UP, true) == CUI_K_UP_LONG);
    CHECK(chanui_key_of(KEY_LEFT, false) == CUI_K_LEFT && chanui_key_of(KEY_RIGHT, true) == CUI_K_RIGHT_LONG);
    CHECK(chanui_key_of(KEY_DOWN, false) == CUI_K_DOWN && chanui_key_of(KEY_MODE, false) == CUI_K_OTHER);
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

/* watts-screen: the channel editor's power by the glue's two hooks, as it gives them, and the step with why where it doesn't */
static int hook_on, hook_delta;
static uint8_t hook_ret, hook_under, hook_mode, hook_watts, hook_step;
static uint32_t hook_hz;
static const char *hook_text, *hook_why;
uint8_t chanui_watts_turn(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, int delta, uint8_t *under)
{
    if (!hook_on) return CHANUI_IN_STEPS;
    hook_hz = tx_hz; hook_mode = rx_mode; hook_watts = watts; hook_step = step; hook_delta = delta;
    *under = hook_under;
    return hook_ret;
}
const char *chanui_watts_text(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, char *b, size_t n)
{
    if (!hook_on) return NULL;
    hook_hz = tx_hz; hook_mode = rx_mode; hook_watts = watts; hook_step = step;
    if (hook_text == NULL) return NULL;
    snprintf(b, n, "%s", hook_text);
    return b;
}
const char *chanui_watts_why(uint32_t tx_hz) { (void)tx_hz; return hook_why; }

static bool power_line(uint16_t ch, const char *want)   /* the editor's Power row ends in want, all of it */
{
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    chanui_init(&u, CHAN_COUNT);
    enter(&u, ch);
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, CUI_I_POWER - CUI_I_TXTONE);
    chanui_text(&u, lab, line, &cur);
    const size_t l = strlen(line), w = strlen(want);
    const bool ok = u.item == CUI_I_POWER && l > w && line[l - w - 1] == ' ' && strcmp(line + l - w, want) == 0;
    if (!ok) printf("  power line: \"%s\", not \"%s\"\n", line, want);
    return ok;
}

static void t_watts_hooks(void)
{
    static const char nm[CHAN_NAME_LEN] = "H";
    uint8_t e[CHAN_EXT_SIZE];
    three();
    chanui_power_steps(true);
    chanui_step_tops(30, 25);
    struct chanui_vfo v = { 14100000, 14250000, CAT_M_USB, 0, 0, 0, 3, 9, 0x99 };   /* split: the TX side's band counts */
    CHECK(chanui_store_vfo(5, &v, nm) == 0);
    hook_on = 1;
    /* a turn from watts: the hook has the TX frequency, the mode, the watts and no step; its byte is stored over a level under it */
    hook_ret = 0x9E; hook_under = 14;
    CHECK(chanui_edit(5, CUI_I_POWER, 2) == 0 && chanui_ext_watts(5) == 0x9E && chan_get_ext(5, e) == 0);
    CHECK(hook_hz == 14250000u && hook_mode == CAT_M_USB && hook_watts == 0x99 && hook_step == 0 && hook_delta == 2);
    CHECK(e[CHANUI_EXT_POWER] == chanui_power_from_step(14) && chanui_ext_step(5) <= 14 && chanui_ext_step(5) >= 1);
    /* its text, as given */
    hook_text = "15W MAX";
    CHECK(power_line(5, "15W MAX") && hook_watts == 0x9E && hook_step == 0 && hook_hz == 14250000u);
    /* 0 from the hook: as the VFO, no step left beside it */
    hook_ret = 0; hook_under = 14;
    CHECK(chanui_edit(5, CUI_I_POWER, 1) == 0 && chan_get_ext(5, e) == 0 && e[CHANUI_EXT_STEP] == 0 && e[CHANUI_EXT_POWER] == 0);
    CHECK(power_line(5, "as VFO"));                      /* nothing to ask the hook */
    /* from a step: the hook has the step and no watts */
    v.watts = 0; v.step = 12;
    CHECK(chanui_store_vfo(5, &v, nm) == 0);
    hook_ret = 0x99; hook_under = 9; hook_watts = 1;
    CHECK(chanui_edit(5, CUI_I_POWER, -1) == 0 && hook_step == 12 && hook_watts == 0 && hook_delta == -1 && chanui_ext_watts(5) == 0x99);
    /* the hook says steps: the step, with why, in each of the three forms; a turn steps as before */
    hook_text = NULL; hook_why = "not measured"; hook_ret = CHANUI_IN_STEPS;
    CHECK(chan_get_ext(5, e) == 0);
    char w[40];
    snprintf(w, sizeof w, "step %u, not measured", chanui_ext_step(5));
    CHECK(power_line(5, w));                             /* watts on a band with none */
    v.step = 12;
    CHECK(chanui_store_vfo(5, &v, nm) == 0 && power_line(5, "step 12, not measured"));
    CHECK(chanui_edit(5, CUI_I_POWER, 1) == 0 && chanui_ext_step(5) == 13 && chanui_ext_watts(5) == 0);
    v.step = 28; v.mode = CAT_M_NFM;
    CHECK(chanui_store_vfo(5, &v, nm) == 0 && power_line(5, "step 25 (28), not measured"));
    hook_why = NULL;
    CHECK(power_line(5, "step 25 (28)"));
    chanui_power_steps(false);                           /* a radio not in steps: its levels, the hooks not asked */
    hook_text = "5W"; hook_ret = 0x99; hook_delta = 0;
    CHECK(chanui_edit(5, CUI_I_POWER, 1) == 0 && hook_delta == 0 && chanui_ext_watts(5) == 0);
    chanui_step_tops(25, 25);
    hook_on = 0; hook_text = NULL;
}

/* watts-power: a channel in watts keeps them through every write but a power's own */
static void t_watts(void)
{
    static const char nm[CHAN_NAME_LEN] = "W";
    uint8_t e[CHAN_EXT_SIZE], n[CHAN_EXT_SIZE];
    chanui_power_steps(true);
    struct chanui_vfo v = { 14200000, 14200000, CAT_M_USB, 0, 0, 0, 3, 9, 0x99 };
    CHECK(chanui_store_vfo(40, &v, nm) == 0 && chan_get_ext(40, e) == 0);
    CHECK(e[CHANUI_EXT_STEP] == 0x99 && e[CHANUI_EXT_POWER] == 3);
    CHECK(chanui_ext_watts(40) == 0x99 && chanui_ext_power(40) == 3 && chanui_ext_step(40) == 2);
    CHECK(chanui_edit(40, CUI_I_DCS, 1) == 0 && chanui_ext_watts(40) == 0x99);      /* another byte written */
    CHECK(chanui_ext_next(40, false, 2, n) == 0 && n[CHANUI_EXT_STEP] == 0x99);     /* the step told, sent back */
    CHECK(chanui_ext_next(40, false, -1, n) == 0);
    CHECK(chanui_ext_next(40, false, 3, n) == 1 && n[CHANUI_EXT_STEP] == 3 && n[CHANUI_EXT_POWER] == 3);
    CHECK(chanui_ext_next(40, false, 0, n) == 1 && n[CHANUI_EXT_STEP] == 0 && n[CHANUI_EXT_POWER] == 0);
    CHECK(chanui_ext_next(40, true, 2, n) == 1 && n[CHANUI_EXT_STEP] == 2);         /* a new channel: the step */
    CHECK(chanui_edit(40, CUI_I_POWER, 1) == 0 && chanui_ext_watts(40) == 0 && chanui_ext_step(40) == 3);
    v.watts = 0x80 + 46;                                                            /* no figure: the step */
    CHECK(chanui_store_vfo(40, &v, nm) == 0 && chanui_ext_watts(40) == 0 && chanui_ext_step(40) == 9);
    v.watts = 0x80 + 45;
    CHECK(chanui_store_vfo(40, &v, nm) == 0 && chanui_ext_watts(40) == 0xAD);
    chan_get_ext(40, e);
    e[CHANUI_EXT_POWER] = 0;                                                        /* no level under them: as the VFO */
    CHECK(chan_set_ext(40, e) == 0 && chanui_ext_watts(40) == 0 && chanui_ext_step(40) == 0);
    chanui_power_steps(false);
}

/* world-read: a built-in channel on hz, by its address; the list's place in `at` */
static uint16_t built_in(uint32_t hz, unsigned *at)
{
    for (unsigned s = 0; s < wc_nsets; s++)
        for (unsigned n = 0; n < wc_sets[s].channels; n++)
            if (wc_get(WC_ADDR(s, n))->rx_hz == hz) { if (at) *at = n; return WC_ADDR(s, n); }
    return WC_NONE;
}

/* world-read: chan_get turns any index past 999 into channel 1000's. A marker is there, TX off and with a filter, a tone
 * and a power: no reader called with a built-in address may show it, and nothing that writes takes one */
static void t_builtin(void)
{
    three();
    put(999, 433920000, 438920000, "MARKER", CHAN_FLAG_TX_OFF);
    ROM[999].filter_path = 40; ROM[999].tx_ctcss = 5;
    has_ext[999] = true; EXT[999][0] = CHANUI_EXT_VERSION; EXT[999][CHANUI_EXT_POWER] = 4; EXT[999][CHANUI_EXT_DCS] = 3;
    chan_init(&BE);
    chanui_power_steps(true);
    unsigned at = 0;
    const uint16_t a = built_in(156800000u, &at);
    CHECK(wc_is(a) && wc_has(a) && at > 0 && chanui_usable(a) && !chanui_in_use(a));
    const uint16_t none[] = { WC_ADDR(0, 255), WC_ADDR(125, 0), 1000, 0x7FFF, WC_NONE };
    for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++) {   /* no such channel: empty, not 1000's */
        struct chanui_row w;
        chanui_list_row(none[i], &w);
        CHECK(!chanui_usable(none[i]) && !chanui_in_use(none[i]) && wc_get(none[i])->rx_hz == 0);
        CHECK(!w.used && !strcmp(w.name, "(empty)") && chanui_filter(none[i]) == 0);
    }
    CHECK(wc_get(999)->rx_hz == 433920000 && chanui_filter(999) == 40);   /* the user's own still read */
    struct chanui_row w;
    chanui_list_row(a, &w);
    CHECK(w.used && !strcmp(w.num, "16") && strstr(w.name, "16") && !strcmp(w.freq, "156.80000") && !strcmp(w.marks, "     "));
    CHECK(chanui_filter(a) == 0 && chanui_ext_power(a) == 0 && chanui_ext_step(a) == 0 && chanui_ext_watts(a) == 0);
    CHECK(chanui_next(a, 1, CHAN_COUNT) == a + 1 && chanui_next(a, -1, CHAN_COUNT) == a - 1);
    CHECK(chanui_next((uint16_t)(a & 0xFF00u), -1, CHAN_COUNT) == (a & 0xFF00) + wc_sets[(a >> 8) & 0x7F].channels - 1);
    struct scan_target st1;
    CHECK(!chanui_prio((uint16_t)(a + 1u), &st1));                 /* the user's own only */
    CHECK(chanui_scan_mem(NULL, a, &st1) && st1.hz == 156800000u && st1.mode == wc_get(a)->rx_mode);
    CHECK(!chanui_scan_mem(NULL, WC_ADDR(125, 0), &st1));
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    chanui_init(&u, CHAN_COUNT);
    chanui_back(&u, a);
    CHECK(u.state == CUI_CHAN && u.cur == a);
    chanui_text(&u, lab, line, &cur);
    CHECK(!strcmp(lab, "16") && !strstr(line, "MARKER") && !strstr(line, "TXOFF") && strstr(line, "16  "));
    chanui_set_on(&u, a);
    CHECK(u.on == a && !chanui_tx_off(&u));                        /* 1000's TX off is not its own */
    chanui_scan_on(&u, a); u.scanning = true;
    CHECK(u.scan_on == a && !chanui_tx_off(&u));
    chanui_scan_state(&u, false, SCAN_STOP_NONE, a);
    uint16_t sf = 1, sn = 1;
    chanui_scan_span(&u, &sf, &sn);
    CHECK(u.cur == a && u.state == CUI_CHAN && chanui_scan_first(&u) == a && sf == (a & 0xFF00u) && sn == wc_sets[(a >> 8) & 0x7Fu].channels);
    u.state = CUI_VFO; chanui_scan_span(&u, &sf, &sn);
    CHECK(chanui_scan_first(&u) == 0 && sf == 0 && sn == CHAN_COUNT);   /* from the VFO: the user's own */
    u.state = CUI_CHAN; u.cur = 999; chanui_scan_span(&u, &sf, &sn);
    CHECK(chanui_scan_first(&u) == 999 && sf == 0 && sn == CHAN_COUNT);
    u.cur = WC_KEPT; chanui_scan_span(&u, &sf, &sn); CHECK(sn == 0);     /* a channel this version lacks: no list */
    u.cur = a;
    /* every list: its data channels passed over, the rest given as they are */
    unsigned n_data = 0;
    for (unsigned s = 0; s < wc_nsets; s++) for (unsigned n = 0; n < wc_sets[s].channels; n++) {
        const uint16_t i = WC_ADDR(s, n);
        const bool data = (wc_bits(i) & WC_DATA) != 0;
        CHECK(chanui_scan_mem(NULL, i, &st1) == !data && (data || (st1.hz == wc_get(i)->rx_hz && st1.mode == wc_get(i)->rx_mode)));
        CHECK(wc_count(i) == wc_sets[s].channels);
        n_data += data;
    }
    CHECK(n_data > 50 && wc_count(5) == 0 && wc_count(WC_KEPT) == 0 && wc_count(WC_NONE) == 0);
    chanui_set_on(&u, WC_ADDR(125, 0)); CHECK(u.on == CHANUI_ON_NONE);
    /* the keys: steps in its list; no menu, no store (RIGHT copies: t_copy) */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_SAY && !strcmp(u.say, "Built in: ▶ copies it to edit") && chanui_key(&u, CUI_K_LEFT) == CUI_A_NONE && u.state == CUI_CHAN);
    for (int up = 0; up < 2; up++) {                               /* held: a channel scan, as on the user's own; the app's too */
        u.scan_chan = 0;
        CHECK(chanui_key(&u, up ? CUI_K_RIGHT_LONG : CUI_K_LEFT_LONG) == CUI_A_SCAN_MEM && u.scan_chan == 1 && u.scan_dir == (up ? 1 : -1) && u.state == CUI_CHAN && u.cur == a);
        u.scan_chan = 0; u.scan_dir = 0;
        CHECK(chanui_link_scan(&u, CUI_LS_START, CUI_LS_KEYS, !up) == CUI_A_SCAN_MEM && u.scan_chan == 1 && u.scan_dir == (up ? 1 : -1) && u.cur == a);
    }
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && u.cur == a + 1 && chanui_turn(&u, -1) == CUI_A_RECALL && u.cur == a);
    CHECK(olist(&u) && u.cur == a);        /* its own list, on it */
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SAY && !strcmp(u.say, "MENU goes to it, then hold to scan") && u.state == CUI_LIST && u.cur == a);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == a);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_RECALL && u.cur == a);
    CHECK(chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_cat_mode(&u, 1) == CUI_A_ENTER && u.cur == 5);                                     /* CAT: the user's first */
    /* what writes refuses it */
    const struct chanui_vfo v = { .rx_hz = 146000000 };
    const char nm[CHAN_NAME_LEN] = "X";
    uint8_t e[CHAN_EXT_SIZE] = { CHANUI_EXT_VERSION }, wire[32] = { (uint8_t)(a >> 8), (uint8_t)a };
    const chan_record_t rec = *wc_get(a);
    for (uint8_t i = 0; i < CUI_ITEMS; i++) CHECK(chanui_edit(a, i, 1) == -1);
    CHECK(chanui_store_vfo(a, &v, nm) == -1 && chanui_set_step(a, 3) == -1 && chanui_link_ext(a, true, 3) == -1);
    CHECK(chan_write_record(a, &rec) == -1 && chan_write_record_ext(a, &rec, e) == -1 && chan_set_ext(a, e) == -1 && chan_write_wire(a, wire) == -1);
    CHECK(stores == 0 && ROM[999].rx_hz == 433920000 && EXT[999][CHANUI_EXT_POWER] == 4);
    chanui_power_steps(false);
}

/* world-list: the list of lists, an index of a line in it */
static int line_of(const uint8_t *p, unsigned n, uint8_t l) { for (unsigned i = 0; i < n; i++) if (p[i] == l) return (int)i; return -1; }

static void t_page(void)
{
    for (unsigned g = 0; g <= 8; g++) {                             /* every region: each list once, under one heading */
        uint8_t p[WC_PAGE_MAX];
        const unsigned n = wc_page((uint8_t)g, p);
        unsigned seen[128] = { 0 }, first = 0, lists = 0;
        CHECK(p[0] == WC_P_MINE && n > wc_nsets && n <= WC_PAGE_MAX && (p[1] == WC_P_REGION) == (g >= 1 && g <= 5));
        for (unsigned i = 1; i < n; i++) {
            if (!wc_p_list(p[i])) { first = p[i]; CHECK(i + 1 < n && wc_p_list(p[i + 1])); continue; }   /* no empty heading */
            CHECK(p[i] < wc_nsets && !seen[p[i]]++);
            lists++;
            CHECK((first == WC_P_REGION) == (g < 8 && (wc_sets[p[i]].regions >> g & 1)));
            CHECK(first == WC_P_REGION || first == WC_P_HEAD + wc_sets[p[i]].category);
        }
        CHECK(lists == wc_nsets);
        /* no two lines of one name in a group look the same */
        struct chanui v;
        chanui_init(&v, CHAN_COUNT);
        chanui_set_region(&v, (uint8_t)g);
        for (unsigned i = 1; i < n; i++) {
            struct chanui_line a, b;
            chanui_page_row(&v, p[i], &a);
            CHECK(a.name[0] && a.head == !wc_p_list(p[i]) && (a.head ? a.n == 0 : a.n > 0) && strlen(a.name) + strlen(a.note) <= WC_LINE);
            for (unsigned k = i + 1; !a.head && k < n && wc_p_list(p[k]); k++) { chanui_page_row(&v, p[k], &b); CHECK(strcmp(a.name, b.name) || strcmp(a.note, b.note)); }
        }
    }
    static const struct { uint8_t region; const char *name, *note; uint8_t areas; } nt[] = {
        { 3, "Airport weather by voice", "Asia", 0x08 }, { 3, "Airport weather by voice", "Oceania", 0x18 }, { 4, "Airport weather by voice", "Weather", 0x01 },
        { 5, "Airport weather by voice", "Europe", 0x04 }, { 5, "Ham calling and APRS", "Europe+Africa", 0x44 }, { 3, "Ham emergency centres", "Americas", 0x21 },
        { 0, "CB 1 to 40", "", 0x3D }, { 4, "FRS, GMRS and its repeaters", "", 0x01 }, { 3, "Korea, analogue", "no longer in use", 0x08 }, { 1, "PMR446, digital", "digital only", 0x4C },
    };
    for (unsigned i = 0; i < sizeof nt / sizeof nt[0]; i++) {
        unsigned hit = 0;
        for (unsigned k = 0; k < wc_nsets; k++) {
            char b[WC_NOTE];
            if (strcmp(wc_title(WC_ADDR(k, 0)), nt[i].name) || wc_sets[k].areas != nt[i].areas) continue;
            wc_note(nt[i].region, (uint8_t)k, b);
            hit++;
            CHECK(!strcmp(b, nt[i].note));
        }
        CHECK(hit == 1);
    }
    uint8_t p[WC_PAGE_MAX];
    struct chanui u;
    struct chanui_line w;
    struct chanui_row r;
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    three();
    chanui_init(&u, CHAN_COUNT);
    CHECK(!chanui_set_region(&u, TXP_REGION_CANADA) && u.region == TXP_REGION_CANADA);   /* closed: nothing to draw */
    const unsigned n = wc_page(TXP_REGION_CANADA, p);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LISTS && u.sel == WC_P_MINE && chanui_in_list(&u) && chanui_owns_keys(&u));
    unsigned mine = 0;
    for (uint16_t i = 0; i < CHAN_COUNT; i++) mine += chanui_in_use(i);
    chanui_page_row(&u, WC_P_MINE, &w); CHECK(!strcmp(w.name, "My channels") && w.n == mine && mine >= 3 && !w.head);
    chanui_page_row(&u, WC_P_REGION, &w); CHECK(!strcmp(w.name, "FOR CANADA") && w.head);
    chanui_page_row(&u, WC_P_HEAD + 1, &w); CHECK(!strcmp(w.name, "MORE WALKIE-TALKIES") && w.head);
    chanui_text(&u, lab, line, &cur); CHECK(!strcmp(line, "MENU open  RIGHT heading  LEFT close"));
    CHECK(chanui_turn(&u, 1) == CUI_A_DRAW && u.sel == p[2]);       /* past the heading */
    CHECK(chanui_key(&u, CUI_K_DOWN) == CUI_A_DRAW && u.sel == WC_P_MINE && chanui_key(&u, CUI_K_DOWN_LONG) == CUI_A_DRAW && u.sel == p[n - 1]);
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_DRAW && u.sel == WC_P_MINE);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.sel == p[2]);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.sel == p[line_of(p, n, WC_P_HEAD) + 1]);
    for (int i = 0; i < 5; i++) chanui_key(&u, CUI_K_RIGHT);
    CHECK(u.sel == p[line_of(p, n, WC_P_HEAD + 5) + 1] && chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.sel == WC_P_MINE);
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_NONE && chanui_key(&u, CUI_K_DIGIT0 + 1) == CUI_A_NONE && u.state == CUI_LISTS);
    /* a list: on its first channel, the numbers, then left and opened again on the same one */
    const uint16_t a = built_in(156800000u, NULL), b = (uint16_t)(a & 0xFF00u);
    u.sel = (uint8_t)(a >> 8 & 0x7F);
    CHECK(chanui_set_region(&u, TXP_REGION_ITU3) && !chanui_set_region(&u, TXP_REGION_ITU3) && u.sel == (a >> 8 & 0x7F));   /* the region changed: drawn again, on the same list */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == b);
    CHECK(chanui_key(&u, CUI_K_DIGIT0 + 1) == CUI_A_DRAW && chanui_key(&u, CUI_K_DIGIT0 + 6) == CUI_A_DRAW && u.cur == a);
    chanui_list_row(a, &r); CHECK(!strcmp(r.num, "16"));
    CHECK(chanui_turn(&u, 1) == CUI_A_DRAW && u.typed == 0 && chanui_key(&u, CUI_K_DIGIT0 + 9) == CUI_A_DRAW);
    chanui_list_row(u.cur, &r); CHECK(r.num[strspn(r.num, "0")] == '9');
    u.typed = 0;
    for (const char *c = "1020"; *c; c++) CHECK(chanui_key(&u, (uint8_t)(CUI_K_DIGIT0 + *c - '0')) == CUI_A_DRAW);
    chanui_list_row(u.cur, &r); CHECK(!strcmp(r.num, "1020") && u.typed == 1020);
    CHECK(chanui_key(&u, CUI_K_DIGIT0 + 5) == CUI_A_DRAW && u.typed == 5);      /* no 10205: 5 again */
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_LISTS);
    const uint16_t left = u.cur;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.cur == left);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == left);
    /* in channel mode BAND held opens its list on it; the list of lists stands on its line; closed, the channel again */
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == left + 1);
    CHECK(chanui_turn(&u, 3) == CUI_A_DRAW && chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && u.state == CUI_LISTS && u.sel == (a >> 8 & 0x7F));
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.cur == left + 1);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == left + 1);
    unsigned nb;
    const char *const *bb = chanui_bar(&u, &nb);
    CHECK(bb && nb == 4 && !strcmp(bb[3], "copy"));
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && chanui_key(&u, CUI_K_LEFT) == CUI_A_DRAW && chanui_key(&u, CUI_K_AB) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LISTS && u.sel == (a >> 8 & 0x7F));   /* from the VFO: the list used last */
    CHECK(chanui_cat_mode(&u, 0) == CUI_A_DRAW && u.state == CUI_VFO && !u.list);
    /* the user's own: the numbers 1 to 1000 */
    CHECK(olist(&u) && chanui_key(&u, CUI_K_DIGIT0 + 9) == CUI_A_DRAW && u.cur == 8 && chanui_key(&u, CUI_K_DIGIT0) == CUI_A_DRAW && u.cur == 89);
    CHECK(chanui_key(&u, CUI_K_DIGIT0) == CUI_A_DRAW && u.cur == 899 && chanui_key(&u, CUI_K_DIGIT0) == CUI_A_NONE && u.cur == 899);   /* no 9000, no 0 */
    CHECK(chanui_key_of(KEY_DIGIT0 + 7, false) == CUI_K_DIGIT0 + 7 && chanui_key_of(KEY_DIGIT0 + 7, true) == CUI_K_OTHER);
    /* a mark for one source, said once in the title's line; a list without one says nothing of it */
    unsigned with = 0, without = 0;
    for (unsigned k = 0; k < wc_nsets; k++) {
        const char *part[CHANUI_LEGENDS];
        unsigned marks = 0;
        for (unsigned i = 0; i < wc_sets[k].channels; i++) {
            chanui_list_row(WC_ADDR(k, i), &r);
            CHECK((strchr(r.marks, '?') != NULL) == ((wc_bits(WC_ADDR(k, i)) & WC_UNSURE) != 0) && strlen(r.num) <= WC_NO_LEN && r.used);
            marks += strchr(r.marks, '?') != NULL;
            chanui_init(&u, CHAN_COUNT); u.cur = WC_ADDR(k, i); u.state = CUI_CHAN;
            chanui_text(&u, lab, line, &cur); CHECK(strlen(line) <= 32 && strstr(line, "  "));
            u.state = CUI_LIST;
            chanui_text(&u, lab, line, &cur); CHECK(strlen(line) <= 40 && strstr(line, "RIGHT copy") && !strncmp(line, wc_place(u.cur), strlen(wc_place(u.cur))));
        }
        const unsigned np = chanui_legend(&u, part);
        CHECK((np && !strcmp(part[0], "? 1 source")) == (marks != 0));
        if (marks) with++; else without++;
    }
    CHECK(with > 5 && without > 5);
}

/* world-lows: each way out of a built-in list keeps its place for the next time; what its marks mean is worked out once */
static unsigned bits_read;
uint8_t __real_wc_bits(uint16_t idx);
uint8_t __wrap_wc_bits(uint16_t idx) { bits_read++; return __real_wc_bits(idx); }
static void t_leave_list(void)
{
    static const uint8_t out[] = { CUI_K_AF_LONG, CUI_K_AB, CUI_K_LEFT };
    struct chanui u;
    for (unsigned k = 0; k < sizeof out; k++) {
        chanui_init(&u, CHAN_COUNT);
        CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LISTS);
        u.sel = 0;
        CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == WC_ADDR(0, 0));
        CHECK(chanui_turn(&u, 3) == CUI_A_DRAW && u.cur == WC_ADDR(0, 3));
        CHECK(chanui_key(&u, out[k]) == CUI_A_DRAW && u.state == (out[k] == CUI_K_LEFT ? CUI_LISTS : CUI_VFO));
        if (u.state == CUI_VFO) CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_LISTS && u.sel == 0);
        CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_LIST && u.cur == WC_ADDR(0, 3));
    }
    const char *a[CHANUI_LEGENDS], *b[CHANUI_LEGENDS];
    chanui_init(&u, CHAN_COUNT);
    u.state = CUI_LIST;
    for (unsigned s = 0; s < wc_nsets; s++) {
        u.cur = WC_ADDR(s, 0);
        const unsigned n = chanui_legend(&u, a);
        bits_read = 0;
        for (int d = 0; d < 5; d++) {
            chanui_turn(&u, 1);
            CHECK(chanui_legend(&u, b) == n);
            for (unsigned i = 0; i < n; i++) CHECK(!strcmp(a[i], b[i]));
        }
        CHECK(bits_read == 0);
        /* right after another list, the user's own or a built-in one: this one's own marks */
        uint8_t any = 0;
        for (unsigned i = 0; i < wc_sets[s].channels; i++) any |= wc_bits(WC_ADDR(s, i));
        bool q = false, d = false, t = false;
        for (unsigned i = 0; i < n; i++) { q |= a[i][0] == '?'; d |= a[i][0] == 'K'; t |= a[i][0] == 'T'; }
        CHECK(q == ((any & WC_UNSURE) != 0) && d == ((any & WC_DATA) != 0) && t == (WC_TONE(any) != 0));
    }
    u.cur = 0;
    CHECK(chanui_legend(&u, a) == 4 && !strcmp(a[3], "K skip"));
}

/* world-list: a built-in channel copied to the user's own */
static void t_copy(void)
{
    struct chanui u;
    three();
    chanui_init(&u, CHAN_COUNT);
    const uint16_t a = built_in(156800000u, NULL);
    has_ext[0] = true; memset(EXT[0], 9, CHAN_EXT_SIZE); EXT[0][0] = CHANUI_EXT_VERSION;   /* left by a channel cleared */
    ROM[0].filter_path = 40; ROM[0].flags = CHAN_FLAG_TX_OFF; ROM[0].rx_ctcss = 7;
    chan_init(&BE);
    chanui_back(&u, a);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_SAY && !strcmp(u.say, "Copied to CH001") && u.state == CUI_CHAN && u.cur == a);
    const chan_record_t c = *wc_get(a), r = *chan_get(0);
    CHECK(r.rx_hz == c.rx_hz && r.tx_hz == c.tx_hz && r.rx_mode == c.rx_mode && r.tx_mode == c.tx_mode && !memcmp(r.name, c.name, CHAN_NAME_LEN));
    CHECK(r.filter_path == 0 && r.rx_ctcss == 0 && r.flags == c.flags && chanui_ext_power(0) == 0 && chanui_ext_step(0) == 0 && EXT[0][CHANUI_EXT_DCS] == 0);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_SAY && !strcmp(u.say, "Already in My channels: CH001") && !chanui_in_use(1));
    ROM[0].tx_ctcss = 3; chan_init(&BE);                            /* another tone: another channel; and from the list */
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && chanui_key(&u, CUI_K_RIGHT) == CUI_A_SAY && !strcmp(u.say, "Copied to CH002") && u.state == CUI_LIST && u.cur == a);
    refuse = 1;
    CHECK(chanui_turn(&u, 1) == CUI_A_DRAW && chanui_key(&u, CUI_K_RIGHT) == CUI_A_REFUSED);
    refuse = 0;
    /* two frequencies, a tone, data: each goes with it */
    unsigned split = 0, tone = 0, data = 0;
    for (unsigned s = 0; s < wc_nsets; s++) for (unsigned n = 0; n < wc_sets[s].channels; n++) {
        const chan_record_t w = *wc_get(WC_ADDR(s, n));
        const bool sp = w.tx_hz != w.rx_hz, to = w.tx_ctcss != 0, da = (w.flags & CHAN_FLAG_SKIP) != 0;
        if (!((sp && !split) || (to && !tone) || (da && !data))) continue;
        split += sp; tone += to; data += da;
        const int at = chanui_first_empty(CHAN_COUNT);
        CHECK(chanui_copy(&u, WC_ADDR(s, n)) == CUI_A_SAY && !strncmp(u.say, "Copied to", 9));
        CHECK(chan_get((uint16_t)at)->tx_hz == w.tx_hz && chan_get((uint16_t)at)->tx_ctcss == w.tx_ctcss && chan_get((uint16_t)at)->flags == w.flags);
    }
    CHECK(split && tone && data);
    for (uint16_t i = 0; i < CHAN_COUNT; i++) if (!chanui_in_use(i)) put(i, 400000000u + i * 12500u, 400000000u + i * 12500u, "F", 0);
    chan_init(&BE);
    const int n0 = stores;
    CHECK(chanui_copy(&u, built_in(27185000u, NULL)) == CUI_A_SAY && !strcmp(u.say, "My channels is full") && stores == n0);
    CHECK(chanui_copy(&u, a) == CUI_A_SAY && !strcmp(u.say, "Already in My channels: CH002"));      /* full, and there */
    CHECK(chanui_copy(&u, 5) == CUI_A_NONE && chanui_copy(&u, WC_ADDR(125, 0)) == CUI_A_NONE && chanui_copy(&u, WC_KEPT) == CUI_A_NONE);
}

int main(void)
{
    t_builtin();
    t_page();
    t_copy();
    t_stepmark();
    t_chanfix();
    t_steps();
    t_next();
    t_name();
    t_mode();
    t_store();
    t_menu();
    t_list();
    t_leave_list();
    t_filter();
    t_scanrange();
    t_cat();
    t_txoff();
    t_gone();
    t_linkscan();
    t_watts_hooks();
    t_watts();
    printf("test_chanui: %d failed\n", fails);
    return fails != 0;
}
