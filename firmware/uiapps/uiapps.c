/* SPDX-License-Identifier: GPL-3.0-or-later
 * uiapps: the apps grid, SET, Links, VSWR, the linked view and the "not built" page
 * (uiapps.h). */
#include "uiapps.h"
#include "uikeys.h"
#include <stdio.h>
#include <string.h>

/* Q-CHAT and MESSAGE removed from the app screen, 3 Dec 2026 (the owner: not carried over from the stock).
 * Nothing stores or sends an app's position, so the shift moves no number on the wire or in the store. */
const ua_app_t ua_apps[UA_APPS] = {
    { "DMR", "DMR", "Digital voice on DMR. The stock app, kept.", UA_K_NOT_BUILT },
    { "A-CALL", "ACL", "Auto-call messages, sent from keys 1-4.", UA_K_NOT_BUILT },
    { "GPS", "GPS", "Position, compass and time.", UA_K_NOT_BUILT },
    { "HFSS", "FHS", "Frequency hopping, kept from the stock.", UA_K_NOT_BUILT },
    { "MUSIC", "MUS", "Plays audio files.", UA_K_NOT_BUILT },
    { "VSWR", "SWR", "SWR sweep across the band.", UA_K_SWR },
    { "APRS", "APR", "APRS. Reserved in the stock.", UA_K_NOT_BUILT },
    { "SET", "SET", "Settings.", UA_K_SET },
    { "ABOUT", "ABT", "Version, serial number, licences.", UA_K_NOT_BUILT },
    { "LINKS", "LNK", "USB, Bluetooth and LAN: who is in control.", UA_K_LINKS },
    { "FT8", "FT8", "The FT8 screen. Sets the mode to FT8.", UA_K_NOT_BUILT },
    { "TEXT", "TXT", "The CW, RTTY and PSK31 text screen.", UA_K_NOT_BUILT },
    { "KEYS", "KEY", "Crypt keys: four slots, net name and id.", UA_K_KEYS },
};

static const char *const o_labels[] = { "hide after 5 s", "always on" };
static const char *const o_step[] = { "1 Hz", "10 Hz", "100 Hz", "1 kHz", "10 kHz", "100 kHz", "1 MHz" };
static const char *const o_linked[] = { "when linked", "never" };
static const char *const o_apps[] = { "all", "used ones first" };
static const char *const o_offon[] = { "off", "on" };
static const char *const o_range[] = { "filters", "regional", "wide open" };   /* txp_range_choice_t */
static const char *const h_range[] = {
    "Transmit wherever the radio's filters and PA cover. The default.",
    "Only the bands of the region set below, inside what the filters cover.",
    "Anywhere the radio tunes. The SWR trip and the other protections still hold.",
};
static const char *const o_region[] = { "not set", "IARU region 1", "IARU region 2", "IARU region 3",
                                        "Canada", "United States" };   /* txp_region_t */
static const char *const o_layout[] = { "1/3", "2/5", "1/2", "waterfall only", "spectrum only" };   /* mainview.h mv_disp */
static const char *const o_clock[] = { "from GPS", "from the laptop", "set by hand" };
static const char *const o_open[] = { "press the knob" };
static const char *const o_srange[] = { "the band", "two channels", "channels list" };
static const char *const o_onsig[] = { "wait until it drops", "stay a while", "stop" };
static const char *const h_onsig[] = {
    "On a signal the scan waits until it drops, then the wait below, then goes on.",
    "On a signal the scan stays the time below, then goes on.",
    "On a signal the scan stops there for good." };

const uint8_t ua_menu_rows[UA_MENU_ROWS] = { UA_R_KEYLABELS, UA_R_LINKED, UA_R_APPS, UA_R_CLOCK, UA_R_STEP };
int32_t ua_menu_row_default(unsigned row) { return row == UA_R_STEP ? 2 : (row < UA_SET_ROWS ? ua_rows[row].lo : 0); }

const ua_row_t ua_rows[UA_SET_ROWS] = {
    { "Brightness", NULL, 0, 5, 1, 1, "", NULL, 0, "How bright the screen is.", NULL },
    { "Screen sleep", NULL, 0, 15, 0, 10, " s", "off", 0,
      "After this long with no key, the screen sleeps. The first key only wakes it.", NULL },
    { "Key labels", o_labels, 0, 1, 0, 1, NULL, NULL, 0,
      "The bottom line names the keys that matter on the screen you are on.", NULL },
    { "Screen layout", o_layout, 0, 4, 0, 1, NULL, NULL, 0,
      "The spectrum's share of the screen under the frequency, or the waterfall or spectrum alone. Holding NR steps it too.", NULL },
    { "Key beep", NULL, 0, 20, 0, 1, "", "off", 0, "A short beep on each key.", NULL },
    { "Tuning step", o_step, 0, 6, 0, 1, NULL, NULL, 0,
      "The knob's step on the home screens. Pressing the knob changes it too.", NULL },
    { "Linked view", o_linked, 0, 1, 0, 1, NULL, NULL, 0,
      "With a laptop or phone in control, the screen can show a simpler view: frequency and mode.", NULL },
    { "Apps shown", o_apps, 0, 1, 0, 1, NULL, NULL, 1, "The order of the apps screen.", NULL },
    { "TX lock", o_offon, 0, 1, 0, 1, NULL, NULL, 0,
      "Off by default. On, the radio will not transmit at all until you turn it off here.", NULL },
    { "TX range", o_range, 0, 2, 0, 1, NULL, NULL, 0, NULL, h_range },
    { "Region", o_region, 0, 5, 0, 1, NULL, NULL, 0, "Used by the regional TX range and the band list.", NULL },
    { "Clock", o_clock, 0, 2, 0, 1, NULL, NULL, 0,
      "Where the time comes from. FT8 needs it right to within a second.", NULL },
    { "CW keyer", o_open, 0, 0, 0, 1, NULL, NULL, 0,
      "Speed, keyer, pitch and break-in. Also: MODE twice, turn to CW, press the right arrow.", NULL },
    { "Scan range", o_srange, 0, 2, 0, 1, NULL, NULL, 0,
      "What a scan covers in VFO mode: the band, between the two channels below, or your channels list.", NULL },
    { "Scan from channel", NULL, 1, 1000, 0, 1, "", NULL, 0, "The first channel of a scan between two channels.", NULL },
    { "Scan to channel", NULL, 1, 1000, 0, 1, "", NULL, 0, "The last channel of a scan between two channels.", NULL },
    { "On a signal", o_onsig, 0, 2, 0, 1, NULL, NULL, 0, NULL, h_onsig },
    { "Wait after a signal", NULL, 1, 10, 0, 1, " s", NULL, 0,
      "After a signal drops, the scan waits this long before it goes on.", NULL },
    { "Time on a signal", NULL, 1, 30, 0, 1, " s", NULL, 0,
      "With stay a while, the scan leaves a signal after this long.", NULL },
    { "Scan stop S-level", NULL, 1, 15, 0, 1, "", NULL, 0,
      "In SSB, CW and AM a scan stops on a signal this strong or stronger. FM uses the squelch.", NULL },
    { "Priority channel", NULL, 0, 1000, 0, 1, "", "off", 0,
      "When set, a scan checks this channel every 3 s for a moment and stops there if it is busy.", NULL },
    { "Firmware update (USB)", o_open, 0, 0, 0, 1, NULL, NULL, 0,
      "Restarts the radio into its USB updater, after a confirm on the radio, for an update from the web app.", NULL },
};

int32_t ua_row_clamp(unsigned row, int32_t v)
{
    if (row >= UA_SET_ROWS)
        return 0;
    const ua_row_t *r = &ua_rows[row];
    return v < r->lo ? r->lo : v > r->hi ? r->hi : v;
}

void ua_row_text(unsigned row, int32_t stored, char *buf, size_t n)
{
    if (n == 0)
        return;
    buf[0] = 0;
    if (row >= UA_SET_ROWS)
        return;
    const ua_row_t *r = &ua_rows[row];
    const int32_t v = ua_row_clamp(row, stored);
    if (r->opt) {
        snprintf(buf, n, "%s", r->opt[v - r->lo]);
        return;
    }
    const int32_t shown = r->rev ? r->hi - v : v;
    if (shown == 0 && r->zero)
        snprintf(buf, n, "%s", r->zero);
    else
        snprintf(buf, n, "%ld%s", (long)(shown * r->mul), r->unit ? r->unit : "");
}

int32_t ua_row_step(unsigned row, int32_t stored, int dir)
{
    if (row >= UA_SET_ROWS || dir == 0)
        return ua_row_clamp(row, stored);
    const ua_row_t *r = &ua_rows[row];
    const int32_t v = ua_row_clamp(row, stored), d = dir > 0 ? 1 : -1;
    if (r->opt) {
        const int32_t k = r->hi - r->lo + 1;
        return r->lo + ((v - r->lo + d) % k + k) % k;
    }
    return ua_row_clamp(row, v + (r->rev ? -d : d));   /* up as shown */
}

const char *ua_row_help(unsigned row, int32_t stored)
{
    if (row >= UA_SET_ROWS)
        return "";
    const ua_row_t *r = &ua_rows[row];
    return r->helps ? r->helps[ua_row_clamp(row, stored) - r->lo] : r->help;
}

int ua_links_holder(const ua_links_t *l)
{
    for (int i = 0; i < 2; i++)
        if (l->bits[i] & UA_L_CONTROL)
            return i;
    return -1;
}

void ua_init(ua_state_t *s)
{
    memset(s, 0, sizeof *s);
    s->band_lo = 14000000u;
    s->band_hi = 14350000u;
}

void ua_open_apps(ua_state_t *s)
{
    s->view = UA_V_APPS;
    s->msg = NULL;
}

int ua_linked_poll(ua_state_t *s, const ua_links_t *l, int32_t linked_view)
{
    const int holder = ua_links_holder(l);
    if (holder < 0)
        s->linked_seen = 0;
    if (s->view == UA_V_LINKED && (holder < 0 || linked_view != 0)) {
        s->view = UA_V_NONE;
        return 1;
    }
    if (s->view == UA_V_NONE && holder >= 0 && !s->linked_seen && linked_view == 0) {
        s->view = UA_V_LINKED;
        s->msg = NULL;
        return 1;
    }
    return 0;
}

static ua_out_t out(uint8_t act, int32_t arg)
{
    ua_out_t o = { act, 0, arg };
    return o;
}

static ua_out_t back_to_apps(ua_state_t *s)
{
    s->view = UA_V_APPS;
    s->msg = NULL;
    return out(UA_A_DRAW, 0);
}

static ua_out_t none(ua_state_t *s)
{
    s->msg = UA_MSG_NONE;
    return out(UA_A_MSG, 0);
}

static ua_out_t open_app(ua_state_t *s, unsigned i)
{
    s->app = (uint8_t)i;
    s->msg = NULL;
    switch (ua_apps[i].kind) {
    case UA_K_SET:   s->view = UA_V_SET; s->row = 0; break;
    case UA_K_LINKS: s->view = UA_V_LINKS; break;
    case UA_K_SWR:   s->view = UA_V_SWR; break;
    case UA_K_KEYS:  s->view = UA_V_KEYS; break;
    default:         s->view = UA_V_APP; break;
    }
    return out(UA_A_DRAW, 0);
}

static ua_out_t app_move(ua_state_t *s, int d)
{
    const unsigned old = s->app;
    const int n = (int)UA_APPS;
    s->app = (uint8_t)(((int)s->app + d % n + n) % n);
    s->msg = NULL;
    return out(old / UA_PER_PAGE == s->app / UA_PER_PAGE ? UA_A_SEL : UA_A_DRAW, (int32_t)old);
}

static ua_out_t apps_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    switch (key) {
    case UK_TURN: case UK_LR: return app_move(s, arg);
    case UK_UD:   return app_move(s, -4 * arg);
    case UK_ENC: case UK_MENU:
        if (is_long) { s->view = UA_V_NONE; s->msg = NULL; return out(UA_A_HOME, 0); }
        return open_app(s, s->app);
    case UK_NUM:
        if (is_long)
            return none(s);
        if (arg == 0)
            return out(UA_A_UHSDR_MENU, 0);
        {
            const unsigned i = (s->app / UA_PER_PAGE) * UA_PER_PAGE + (unsigned)arg - 1u;
            if (arg > 0 && arg <= 9 && i < UA_APPS)
                return open_app(s, i);
        }
        s->msg = "No app with that number on this page";
        return out(UA_A_MSG, 0);
    default:
        return none(s);
    }
}

static ua_out_t set_change(ua_state_t *s, int dir, const ua_io_t *io)
{
    if (io == NULL || io->get == NULL || io->set == NULL)
        return none(s);
    const int32_t v = ua_row_step(s->row, io->get(io->ctx, s->row), dir);
    s->msg = NULL;
    if (io->set(io->ctx, s->row, v) != 0)
        return out(UA_A_MSG, s->row);   /* refused: the glue set the message */
    if (ua_rows[s->row].stored_only)
        s->msg = UK_MSG_STORED;
    return out(UA_A_VALUE, s->row);
}

static ua_out_t set_row(ua_state_t *s, int d)
{
    const int old = s->row;
    int r = old + d;
    r = r < 0 ? 0 : r >= (int)UA_SET_ROWS ? (int)UA_SET_ROWS - 1 : r;
    s->row = (uint8_t)r;
    s->msg = NULL;
    return out(UA_A_ROW, old);
}

static ua_out_t set_key(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    switch (key) {
    case UK_TURN: return set_row(s, arg);
    case UK_UD:   return set_row(s, -arg);
    case UK_LR:   return set_change(s, arg, io);
    case UK_ENC: case UK_MENU:
        if (!is_long && s->row == UA_R_CWKEYER)
            return out(UA_A_CW_PANEL, 0);   /* the CW keyer panel, as right on CW in the Modes list */
        if (!is_long && s->row == UA_R_FWUPDATE)
            return out(UA_A_FWUPDATE, 0);   /* the confirm comes up; nothing restarts without its key */
        return is_long ? back_to_apps(s) : set_change(s, 1, io);
    default:      return none(s);
    }
}

static ua_out_t links_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    switch (key) {
    case UK_LR:
        if (is_long)
            return none(s);
        s->msg = NULL;
        return out(arg > 0 ? UA_A_ALLOW : UA_A_REFUSE, 0);
    case UK_ENC: case UK_MENU:
        if (is_long)
            return back_to_apps(s);
        s->msg = "\xe2\x96\xb6 accepts a link; \xe2\x97\x80 refuses it or takes control back";
        return out(UA_A_MSG, 0);
    default:
        return none(s);
    }
}

static ua_out_t swr_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    const uint32_t span = s->band_hi > s->band_lo ? s->band_hi - s->band_lo : 0;
    switch (key) {
    case UK_TURN: case UK_LR: {
        int64_t m = (int64_t)(s->mk > span ? span : s->mk) + (int64_t)arg * UA_MK_STEP;
        s->mk = m < 0 ? 0 : m > (int64_t)span ? span : (uint32_t)m;
        s->msg = NULL;
        return out(UA_A_MARKER, 0);
    }
    case UK_MENU:
        if (is_long)
            return back_to_apps(s);
        {
            ua_out_t o = out(UA_A_MSG, 0);
            o.tx = 1;   /* the sweep transmits: nothing done */
            s->msg = UA_MSG_SWEEP;
            return o;
        }
    case UK_DOT:
        if (is_long)
            return none(s);
        {
            ua_out_t o = out(UA_A_MSG, 1);   /* live: repeats until stopped */
            o.tx = 1;
            s->msg = UA_MSG_SWEEP;
            return o;
        }
    case UK_ENC:
        return is_long ? back_to_apps(s) : none(s);
    case UK_NUM:
        s->msg = arg < 1 || arg > 4 ? "Slots are 1-4"
               : is_long ? "No sweep to save: none was run in this image"
                         : "That slot is empty: no sweep was run in this image";
        return out(UA_A_MSG, 0);
    default:
        return none(s);
    }
}

ua_out_t ua_press(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    switch (s->view) {
    case UA_V_APPS:  return apps_key(s, key, is_long, arg);
    case UA_V_SET:   return set_key(s, key, is_long, arg, io);
    case UA_V_LINKS: return links_key(s, key, is_long, arg);
    case UA_V_SWR:   return swr_key(s, key, is_long, arg);
    case UA_V_KEYS:   /* the slot list goes back as every app does; keyscreen takes the rest */
        if ((key == UK_MENU || key == UK_ENC) && is_long && s->keys_page == 0)
            return back_to_apps(s);
        return out(UA_A_KEYS, 0);
    case UA_V_APP:
        if ((key == UK_MENU || key == UK_ENC) && is_long)
            return back_to_apps(s);
        return none(s);
    case UA_V_LINKED:
        s->view = UA_V_NONE;
        s->linked_seen = 1;
        return out(UA_A_PASS, 0);
    default:
        return out(UA_A_NONE, 0);
    }
}

static const ua_pair_t b_apps[] = { { "knob", "move" }, { "press", "open" }, { "1-9", "open" }, { "MENU", "hold: back" } };
static const ua_pair_t b_set[] = { { "knob", "move" }, { "press", "change" }, { "MENU", "hold: back" } };
static const ua_pair_t b_links[] = { { "\xe2\x96\xb6", "accept" }, { "\xe2\x97\x80", "drop" }, { "MENU", "hold: back" } };
static const ua_pair_t b_swr[] = { { "knob", "marker" }, { "MENU", "sweep" }, { "1-4", "slots" }, { "MENU", "hold: back" } };
static const ua_pair_t b_app[] = { { "MENU", "hold: back" } };

size_t ua_bar(const ua_state_t *s, const ua_pair_t **o)
{
    switch (s->view) {
    case UA_V_APPS:  *o = b_apps;  return 4;
    case UA_V_SET:   *o = b_set;   return 3;
    case UA_V_LINKS: *o = b_links; return 3;
    case UA_V_SWR:   *o = b_swr;   return 4;
    case UA_V_APP:   *o = b_app;   return 1;
    default:         *o = NULL;    return 0;
    }
}
