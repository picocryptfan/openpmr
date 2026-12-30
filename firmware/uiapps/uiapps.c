/* SPDX-License-Identifier: GPL-3.0-or-later
 * uiapps: the apps grid, SET, Links, VSWR, the linked view and the "not built" page
 * (uiapps.h). */
#include "fmapp.h"
#include "musicapp.h"
#include "keyerapp.h"
#include "uiapps.h"
#include "uikeys.h"
#include <stdio.h>
#include <string.h>

/* Q-CHAT and MESSAGE removed from the app screen, 3 Dec 2026 (the owner: not carried over from the stock).
 * Nothing stores or sends an app's position, so the shift moves no number on the wire or in the store. */
const ua_app_t ua_apps[UA_APPS] = {
    { "DMR", "DMR", "Digital voice on DMR. The stock app, kept.", UA_K_NOT_BUILT },
    { "A-CALL", "ACL", "Auto-call texts in CW, RTTY, PSK31 or Hell, sent from keys 1-8.", UA_K_ACALL },
    { "GPS", "GPS", "Position, compass and time.", UA_K_GPS },
    { "HFSS", "FHS", "Frequency hopping, kept from the stock.", UA_K_HOP },
    { "MUSIC", "MUS", "A phone's music over Bluetooth to the speaker.", UA_K_MUSIC },
    { "VSWR", "SWR", "SWR sweep across the band.", UA_K_SWR },
    { "APRS", "APR", "APRS stations and messages heard. Receive only.", UA_K_APRS },
    { "Settings", "SET", "Every setting, in groups.", UA_K_SET },
    { "ABOUT", "ABT", "Version, serial number, licences.", UA_K_ABOUT },
    { "LINKS", "LNK", "USB, Bluetooth and LAN: who is in control.", UA_K_LINKS },
    { "FT8", "FT8", "The FT8 screen. Sets the mode to FT8.", UA_K_FT8 },
    { "TEXT", "TXT", "The CW, RTTY and PSK31 text screen.", UA_K_TEXT },
    { "KEYS", "KEY", "Crypt keys: four slots, net name and id.", UA_K_KEYS },
    { "RADIO", "RAD", "Broadcast FM: seek, presets, volume.", UA_K_FM },
    { "KEYER", "KYR", "Voice clips: record, play, send and loop.", UA_K_KEYER },
};

const uint16_t ua_menu_rows[UA_MENU_ROWS] = { ST_R_KEYLABELS, ST_R_LINKED, ST_R_APPS, ST_R_CLOCK, ST_R_STEP };

int32_t ua_menu_row_default(unsigned row) { return row == ST_R_STEP ? (int32_t)UK_STEP_DEF : (row < ST_ROWS ? st_table[row].lo : 0); }

void ua_row_text(unsigned row, int32_t stored, char *buf, size_t n) { st_text(row, stored, buf, n); }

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
    s->model = ST_M_PMR171;
    s->band_lo = 14000000u;
    s->band_hi = 14350000u;
}

void ua_open_apps(ua_state_t *s)
{
    s->view = UA_V_APPS;
    s->msg = NULL;
}

void ua_stage_start(ua_stage_t *t, int clear)
{
    t->row = 0;
    t->clear = clear != 0;
}

int ua_stage_step(ua_stage_t *t, int band, int height, int *y, int *h)
{
    if (t->row < 0)
        return 0;
    if (t->row >= height || band <= 0) {
        t->row = -1;
        return 2;   /* every band drawn: the caller finishes */
    }
    *y = t->row;
    *h = height - t->row < band ? height - t->row : band;
    t->row = (int16_t)(t->row + band);
    return 1;
}

int ua_linked_poll(ua_state_t *s, const ua_links_t *l, int32_t linked_view)
{
    const int holder = ua_links_holder(l);
    if (holder < 0)
        s->linked_seen = 0;
    if (s->view == UA_V_LINKED && (holder < 0 || linked_view == 0)) {   /* linked-off: 0 never, 1 when linked */
        s->view = UA_V_NONE;
        return 1;
    }
    if (s->view == UA_V_NONE && holder >= 0 && !s->linked_seen && linked_view != 0) {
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

uint8_t ua_apps_order;
uint16_t ua_app_use[UA_USE_WORDS];
/* keyer-ui-2: KEYER, the 15th app, counts in word 7 (store id 991) */
#define UA_USE_APPS (2u * UA_USE_WORDS)
_Static_assert(UA_APPS <= UA_USE_APPS, "a use count for each app");

unsigned ua_use_count(unsigned app)
{
    return app < UA_APPS && app < UA_USE_APPS ? (ua_app_use[app / 2u] >> (8u * (app & 1u))) & 0xffu : 0u;
}

static void use_put(unsigned app, unsigned n)
{
    if (app >= UA_USE_APPS)   /* an app past the store's words (UA_USE_APPS): no count kept */
        return;
    const unsigned sh = 8u * (app & 1u);
    ua_app_use[app / 2u] = (uint16_t)((ua_app_use[app / 2u] & ~(0xffu << sh)) | ((n & 0xffu) << sh));
}

void ua_use_note(unsigned app)
{
    if (app >= UA_APPS)
        return;
    if (ua_use_count(app) == 255u)   /* full: halve them all, so the ranks hold and new use still counts */
        for (unsigned i = 0; i < UA_APPS; i++)
            use_put(i, ua_use_count(i) / 2u);
    use_put(app, ua_use_count(app) + 1u);
}

unsigned ua_slot_of(unsigned app)
{
    if (ua_apps_order != 1u || app >= UA_APPS)
        return app;
    const unsigned c = ua_use_count(app);
    unsigned k = 0;
    for (unsigned j = 0; j < UA_APPS; j++) {   /* more uses first; a tie keeps the apps' own order */
        const unsigned cj = ua_use_count(j);
        if (cj > c || (cj == c && j < app))
            k++;
    }
    return k;
}

unsigned ua_app_at(unsigned slot)
{
    for (unsigned i = 0; i < UA_APPS; i++)
        if (ua_slot_of(i) == slot)
            return i;
    return slot;
}

static ua_out_t open_app(ua_state_t *s, unsigned i)
{
    s->app = (uint8_t)i;
    ua_use_note(i);
    s->msg = NULL;
    switch (ua_apps[i].kind) {
    case UA_K_SET:   s->view = UA_V_SET; s->row = 0; s->edit = 0; break;
    case UA_K_LINKS: s->view = UA_V_LINKS; break;
    case UA_K_SWR:   s->view = UA_V_SWR; break;
    case UA_K_KEYS:  s->view = UA_V_KEYS; break;
    case UA_K_ABOUT: s->view = UA_V_ABOUT; s->about_top = 0; s->about_sel = 0; break;
    case UA_K_GPS:   s->view = UA_V_GPS; break;
    case UA_K_HOP:   s->view = UA_V_HOP; break;
    case UA_K_ACALL: s->view = UA_V_ACALL; s->acl_row = 0; s->acl_edit = 0; break;
    case UA_K_FM:    s->view = UA_V_FM; break;   /* the glue turns the chip on, and off when the view goes */
    case UA_K_MUSIC: s->view = UA_V_MUSIC; break;
    case UA_K_KEYER: s->view = UA_V_KEYER; break;   /* the glue stops a play or a recording when the view goes */   /* the glue turns Bluetooth audio on, and off when the view goes */
    case UA_K_APRS:  s->view = UA_V_APRS; s->aprs_view = UA_APRS_LIST; s->aprs_sel = s->aprs_top = 0; break;
    case UA_K_FT8:   s->view = UA_V_NONE; return out(UA_A_FT8, 0);   /* the glue sets FT8: the mode's screen opens */
    case UA_K_TEXT:  s->view = UA_V_NONE; return out(UA_A_TEXT, 0);  /* the glue sets the text mode: its screen opens */
    default:         s->view = UA_V_APP; break;
    }
    return out(UA_A_DRAW, 0);
}

int ua_open_kind(ua_state_t *s, unsigned kind)
{
    for (unsigned i = 0; i < UA_APPS; i++)
        if (ua_apps[i].kind == kind) { (void)open_app(s, i); return 0; }
    return -1;
}

static ua_out_t app_move(ua_state_t *s, int d)
{
    const unsigned old = ua_slot_of(s->app);
    const int n = (int)UA_APPS;
    const unsigned now = (unsigned)(((int)old + d % n + n) % n);
    s->app = (uint8_t)ua_app_at(now);
    s->msg = NULL;
    return out(old / UA_PER_PAGE == now / UA_PER_PAGE ? UA_A_SEL : UA_A_DRAW, (int32_t)old);   /* arg: the old slot */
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
            return none(s);   /* menu-out: 0 opened UHSDR's menu, gone */
        {
            const unsigned i = (ua_slot_of(s->app) / UA_PER_PAGE) * UA_PER_PAGE + (unsigned)arg - 1u;
            if (arg > 0 && arg <= 9 && i < UA_APPS)
                return open_app(s, ua_app_at(i));
        }
        s->msg = "No app with that number on this page";
        return out(UA_A_MSG, 0);
    default:
        return none(s);
    }
}

unsigned ua_set_rows(const ua_state_t *s, uint16_t *o)   /* settings-time: a row whose condition is false is hidden (st_shown) */
{
    uint16_t a[ST_ROWS]; unsigned k = 0;
    const unsigned n = st_rows(s->group, s->model ? s->model : ST_M_PMR171, a, ST_ROWS);
    for (unsigned i = 0; i < n; i++)
        if (st_shown(a[i]) && (a[i] != ST_R_RESETSTORE || s->store_closed))   /* store-v2-fix-4: Reset store only while closed */
            o[k++] = a[i];
    return k;
}
const char ua_rs_title[] = "Reset store, restart?";
const char *const ua_rs_lines[UA_RS_LINES] = {
    "Switch off and on first. Erases",    /* fix-123-1 3: a power-off clears the count */
    "all keys, changes since the move,",  /* review of #414: a cleared key never comes back, so none does */
    "channels not in the app's backup.",
};
const char *const ua_rs_other[UA_RS_LINES] = {   /* store-asks 3: READ ONLY, TX OFF or not moved */
    "Erases the store the other build",
    "wrote: channels, settings, keys.",    /* store-next-5: 34 characters fit the page's margin */
    "To keep it, install that build.",     /* fix-123-2: its store is kept when it is installed again */
};
const char *const ua_rs_moved[UA_RS_LINES] = {   /* fix-123-1 1: not moved, the earlier build's channels */
    "Erases channels the earlier build",
    "saved: those not in the app's",
    "backup lost; settings, keys kept.",
};
static const char *const ua_rs_kept[UA_RS_LINES] = {   /* store-next-4: damaged, the other sector's good copy kept */
    "Keeps the good copy, erases the",
    "damaged one. Only changes saved in",
    "the damaged one are lost.",
};
static const char *const ua_rs_damaged[UA_RS_LINES] = {   /* store-next-7: off and on doesn't help a damaged store */
    "Erases the damaged copy, all keys,",
    "changes since the move, channels",
    "not in the app's backup.",
};
static const char *const ua_rs_gone[UA_RS_LINES] = {   /* layout-11: the image is where the settings from before the move were */
    "Erases settings, keys, channels.",
    "Starts on defaults. Check TX lock.",
    "Then restore the app's backup.",
};
/* over: the image reaches sector 10, so there is nothing from before the move to go back to */
const char *const *ua_rs_text(unsigned offer, int over)
{
    if (over && offer != 2u && offer != 4u)
        return ua_rs_gone;
    return offer == 5u ? ua_rs_damaged : offer == 2u ? ua_rs_other : offer == 3u ? ua_rs_moved : offer == 4u ? ua_rs_kept : ua_rs_lines;
}
const char ua_rs_yes[] = "Yes, reset";
const char ua_rs_refused[] = "Not reset: in TX, or the erase failed";
const char ua_rs_going[] = "Store reset, restarting";

int ua_set_entry(const ua_state_t *s)
{
    uint16_t idx[ST_ROWS];
    const unsigned n = ua_set_rows(s, idx);
    return s->view == UA_V_SETPAGE && s->row < n ? idx[s->row] : -1;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static ua_out_t open_group(ua_state_t *s, unsigned g)
{
    s->group = (uint8_t)g;
    s->view = UA_V_SETPAGE;
    s->row = 0;
    s->edit = 0;
    s->msg = NULL;
    return out(UA_A_DRAW, 0);
}

static ua_out_t to_groups(ua_state_t *s)
{
    s->view = UA_V_SET;
    s->edit = 0;
    s->msg = NULL;
    return out(UA_A_DRAW, 0);
}

/* the group list: the knob or up and down move (no wrap), 1-9, the right arrow, the press or MENU open */
static ua_out_t groups_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    switch (key) {
    case UK_TURN: case UK_UD: {
        const int old = s->group;
        s->group = (uint8_t)clampi(old + (key == UK_UD ? -arg : arg), 0, (int)ST_GROUPS - 1);
        s->msg = NULL;
        return out(UA_A_ROW, old);
    }
    case UK_NUM:  return arg >= 1 && arg <= 9 ? open_group(s, (unsigned)arg - 1u) : none(s);
    case UK_LR:   return arg > 0 ? open_group(s, s->group) : none(s);
    case UK_ENC: case UK_MENU:
        return is_long ? back_to_apps(s) : open_group(s, s->group);
    default:      return none(s);
    }
}

/* a value as it steps: set through the glue (the same setter the link uses) */
static ua_out_t apply(ua_state_t *s, unsigned e, int32_t v, const ua_io_t *io)
{
    s->msg = NULL;
    if (io->set(io->ctx, e, st_clamp(e, v)) != 0)
        return out(UA_A_MSG, s->row);   /* refused: the glue set the message */
    if (st_table[e].flags & ST_F_STORED)
        s->msg = UK_MSG_STORED;
    return out(UA_A_VALUE, s->row);
}

void ua_text_shown(const ua_state_t *s, char *buf, size_t n)
{
    const size_t len = strlen(s->text);
    size_t k = 0;
    for (size_t i = 0; i <= len && k + 4 < n; i++) {
        if (i == s->tpos) {
            buf[k++] = '[';
            buf[k++] = i < len ? s->text[i] : '_';
            buf[k++] = ']';
        } else if (i < len)
            buf[k++] = s->text[i];
    }
    if (n)
        buf[k < n ? k : n - 1] = 0;
}

/* a text row's edit (docs/settings-app.md §2): the knob, or up and down, pick the character at the entry's place,
 * the right arrow moves on, the left arrow deletes the one before; the press or MENU sets it (refused: the edit
 * stays), a hold leaves it as it was */
static ua_out_t text_key(ua_state_t *s, unsigned e, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    const size_t len = strlen(s->text);
    switch (key) {
    case UK_TURN: case UK_UD: {
        if (s->tpos >= (unsigned)st_table[e].hi || s->tpos > len || arg == 0)
            return none(s);
        char c = s->text[s->tpos];
        for (int k = 0; k < (arg < 0 ? -arg : arg) && k < 64; k++)
            c = st_text_step(c, key == UK_UD ? -arg : arg);
        s->text[s->tpos] = c;
        if (s->tpos == len)
            s->text[len + 1] = 0;
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);
    }
    case UK_LR:
        if (arg > 0 && s->tpos < len)
            s->tpos++;
        else if (arg < 0 && s->tpos > 0) {
            memmove(s->text + s->tpos - 1, s->text + s->tpos, len - s->tpos + 1);
            s->tpos--;
        } else
            return none(s);
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);
    case UK_ENC: case UK_MENU:
        if (!is_long) {
            size_t n = len;
            while (n > 0 && s->text[n - 1] == ' ')
                s->text[--n] = 0;
            s->msg = NULL;
            if (io->text_set(io->ctx, e, s->text) != 0)
                return out(UA_A_MSG, s->row);   /* refused: the glue set the message, the edit stays */
        }
        s->edit = 0;
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);
    case UK_CHAR: {   /* a USB keyboard's: put in at the place; the row's own characters only */
        char c = (char)arg;
        if (c == '\b')
            return text_key(s, e, UK_LR, 0, -1, io);
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (c == 0 || strchr(st_text_chars, c) == NULL || len >= (unsigned)st_table[e].hi || len >= ST_TEXT_MAX || s->tpos > len)
            return none(s);
        memmove(s->text + s->tpos + 1, s->text + s->tpos, len - s->tpos + 1);
        s->text[s->tpos++] = c;
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);
    }
    default:
        return none(s);
    }
}

int ua_text_open(const ua_state_t *s)
{
    if (s->view == UA_V_ACALL)
        return s->acl_edit != 0;
    const int e = s->view == UA_V_SETPAGE && s->edit ? ua_set_entry(s) : -1;
    return e >= 0 && st_table[e].kind == ST_TEXT;
}

static ua_out_t edit_key(ua_state_t *s, unsigned e, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    const st_entry_t *t = &st_table[e];
    if (t->kind == ST_TEXT)
        return text_key(s, e, key, is_long, arg, io);
    int32_t v = io->get(io->ctx, e);
    switch (key) {
    case UK_TURN: case UK_LR: case UK_UD: {
        int c = arg < 0 ? -arg : arg;
        if (key == UK_UD && t->kind == ST_NUM)
            c *= 10;   /* up and down: 10 steps */
        for (int k = 0; k < c && k < 1000; k++)
            v = st_step(e, v, arg);
        s->typing = 0;
        return apply(s, e, v, io);
    }
    case UK_NUM:
        if (t->kind != ST_NUM || arg < 0 || arg > 9)
            return none(s);
        s->typed = s->typing && s->typed < 10000 ? s->typed * 10 + arg : arg;
        s->typing = 1;
        return apply(s, e, st_from_shown(e, s->typed), io);
    case UK_ENC: case UK_MENU:
        s->typing = 0;
        if (is_long) {
            const ua_out_t o = apply(s, e, s->undo, io);   /* held: the value from before the edit */
            if (o.act != UA_A_MSG)
                s->edit = 0;                   /* refused (transmitting): the edit stays open, its undo kept */
            return o;
        }
        s->edit = 0;
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);       /* pressed: kept */
    default:
        return none(s);
    }
}

/* a group's page: the knob or up and down move (no wrap); the press, MENU or the right arrow edit;
 * the left arrow or a hold goes back to the group list */
static ua_out_t page_key(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    uint16_t idx[ST_ROWS];
    const unsigned n = ua_set_rows(s, idx);
    const int ok = io != NULL && io->get != NULL && io->set != NULL;
    if (s->edit && s->row < n && ok)
        return edit_key(s, idx[s->row], key, is_long, arg, io);
    s->edit = 0;
    switch (key) {
    case UK_TURN: case UK_UD: {
        if (n == 0)
            return none(s);
        const int old = s->row;
        s->row = (uint16_t)clampi(old + (key == UK_UD ? -arg : arg), 0, (int)n - 1);
        s->msg = NULL;
        return out(UA_A_ROW, old);
    }
    case UK_LR:
        if (arg < 0)
            return to_groups(s);
        /* fall through - the right arrow starts an edit */
    case UK_ENC: case UK_MENU: {
        if (is_long)
            return to_groups(s);
        if (n == 0)
            return none(s);
        const unsigned e = idx[s->row];
        if (e == ST_R_CWKEYER)
            return out(UA_A_CW_PANEL, 0);
        if (e == ST_R_FWUPDATE)
            return out(UA_A_FWUPDATE, 0);
        if (e == ST_R_RESETSTORE)
            return out(UA_A_RESETSTORE, 0);
        if (st_table[e].kind == ST_ACTION && e != ST_R_CWKEYER)   /* settings-g11 */
            return out(UA_A_ACT, (int32_t)e);
        if (!ok || st_table[e].kind == ST_ACTION || st_table[e].kind == ST_INFO || (st_table[e].kind == ST_TEXT && io->text_set == NULL))
            return none(s);
        if (st_table[e].kind == ST_TEXT) {
            st_text_value(e, s->text, sizeof s->text);
            s->tpos = (uint8_t)strlen(s->text);
        }
        s->edit = 1;
        s->typing = 0;
        s->undo = io->get(io->ctx, e);
        s->msg = NULL;
        return out(UA_A_VALUE, s->row);
    }
    default:
        return none(s);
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

uint32_t ua_swr_marker(ua_state_t *s, uint32_t lo, uint32_t hi)
{
    const uint32_t first = (lo - s->band_lo) / UA_MK_STEP * UA_MK_STEP;
    const uint32_t last = (hi - s->band_lo + UA_MK_STEP - 1u) / UA_MK_STEP * UA_MK_STEP;
    s->mk = s->mk < first ? first : s->mk > last ? last : s->mk;
    const uint32_t hz = s->band_lo + s->mk;
    return hz < lo ? lo : hz > hi ? hi : hz;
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

/* About: the knob or up and down move the pick from row to row (no wrap) and the list follows so the picked row
 * is shown; MENU or the press held goes back */
static ua_out_t about_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    switch (key) {
    case UK_TURN: case UK_UD: {
        const int sel = clampi((int)s->about_sel + (key == UK_UD ? -arg : arg), 0, (int)UA_ABOUT_ROWS - 1);
        int top = s->about_top;
        if (sel < top) top = sel;
        else if (sel >= top + (int)UA_ABOUT_SHOWN) top = sel - (int)UA_ABOUT_SHOWN + 1;
        const int moved = sel != s->about_sel;
        s->about_sel = (uint8_t)sel;
        s->about_top = (uint8_t)top;
        s->msg = NULL;
        return out(moved ? UA_A_DRAW : UA_A_NONE, 0);
    }
    case UK_ENC: case UK_MENU:
        return is_long ? back_to_apps(s) : none(s);
    default:
        return none(s);
    }
}

unsigned ua_about_offset(unsigned hidden, uint32_t ms)
{
    if (hidden == 0u)
        return 0;
    const uint32_t t = ms % ((uint32_t)hidden * UA_ABOUT_STEP_MS + 2u * UA_ABOUT_PAUSE_MS);
    if (t < UA_ABOUT_PAUSE_MS)
        return 0;
    const uint32_t k = (t - UA_ABOUT_PAUSE_MS) / UA_ABOUT_STEP_MS;
    return k < hidden ? (unsigned)k : hidden;
}

void ua_about_cal(unsigned cal, const char **source, const char **state)
{
    static const char *const st[] = { "not read yet", "read at this start", "kept from an earlier start",
                                      "not read: flash store failing", "not read: a flash write failed", "not read: the check failed" };
    const int own = cal == UA_CAL_IMPORTED || cal == UA_CAL_KEPT;
    *source = own ? "stock, serial EEPROM" : "defaults, not this unit's";
    *state = cal < sizeof st / sizeof *st ? st[cal] : "not known";
}

static void about_put(ua_about_row_t *r, const char *label, const char *v)
{
    size_t k = 0;
    r->label = label;
    if (v == NULL || !v[0])
        v = "not known";
    for (; *v && k + 1 < sizeof r->value; v++)
        if (*v != ' ' || (k > 0 && r->value[k - 1] != ' '))
            r->value[k++] = *v;
    r->value[k] = 0;
}

/* GPS: nothing to move; MENU or the press held goes back */
static ua_out_t gps_key(ua_state_t *s, unsigned key, int is_long)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    return none(s);
}

/* HFSS: the knob's press or 1 turns hopping on or off, 2 picks the other hop set; MENU or the press held goes back */
static ua_out_t hop_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    if ((key == UK_ENC && !is_long) || (key == UK_NUM && arg == 1))
        return out(UA_A_HOP, UA_HOP_ON);
    if (key == UK_NUM && arg == 2)
        return out(UA_A_HOP, UA_HOP_SET);
    return none(s);
}

/* A-CALL: 1-8 send that slot, the knob changes the field, its press picks the next; MENU or the press
 * held goes back (the glue ends a run on leaving). Every other key comes out as UA_ACL_KEY: it ends a run. */
static ua_out_t acall_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    /* acall-2: a slot's text on the keypad through t9, with the SET text edit's keys: the knob or up and down the
     * next pick, the right arrow moves on, the left deletes the one before; the press or MENU sets it (refused: the
     * entry stays), a hold leaves it as it was. 0-9 type, MODE switches t9's mode, the dot key fills a phrase. */
    if (s->acl_edit) {
        if (key == UK_ENC || key == UK_MENU)
            return out(UA_A_ACALL, is_long ? UA_ACL_CANCEL : UA_ACL_SAVE);
        int k = -1;
        if (key == UK_NUM && !is_long && arg >= 0 && arg <= 9) k = arg;
        else if ((key == UK_TURN || key == UK_UD) && arg != 0) k = UA_T9_NEXT;
        else if (key == UK_LR && arg != 0) k = arg > 0 ? UA_T9_ACCEPT : UA_T9_DEL;
        else if (key == UK_MODE) k = UA_T9_MODE;
        else if (key == UK_DOT) k = UA_T9_PHRASE;
        else if (key == UK_CHAR && arg == '\b') k = UA_T9_DEL;
        else if (key == UK_CHAR && arg > 0 && arg < 0x80) return out(UA_A_ACALL, UA_ACL_CHAR + arg);
        return k < 0 ? none(s) : out(UA_A_ACALL, UA_ACL_T9 + k);
    }
    if (key == UK_LR && arg > 0 && s->acl_row >= UA_ACL_R_ON1 && s->acl_row < UA_ACL_ROWS) {   /* the picked slot's text */
        s->acl_edit = 1;
        return out(UA_A_ACALL, UA_ACL_EDIT);
    }
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    if (key == UK_NUM && !is_long && arg >= 1 && arg <= 8)
        return out(UA_A_ACALL, UA_ACL_SEND + arg - 1);
    if (key == UK_TURN || key == UK_UD)
        return out(UA_A_ACALL, arg > 0 ? UA_ACL_UP : UA_ACL_DOWN);
    if (key == UK_ENC) {
        s->acl_row = (uint8_t)((s->acl_row + 1u) % UA_ACL_ROWS);
        return out(UA_A_ACALL, UA_ACL_ROW);
    }
    return out(UA_A_ACALL, UA_ACL_KEY);
}

/* MUSIC: musicapp.h's keys; MENU or the press held goes back */
static ua_out_t mu_key_ua(ua_state_t *s, unsigned key, int is_long, int arg)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    const mu_cmd_t c = mu_key(key, is_long, arg);
    return c.op ? out(UA_A_MUSIC, mu_pack(c)) : none(s);
}

/* RADIO: fmapp.h's keys; MENU or the press held goes back */
static ua_out_t fm_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    const fa_cmd_t c = fa_key(key, is_long, arg);
    return c.op ? out(UA_A_FM, fa_pack(c)) : none(s);
}

/* APRS: see uiapps.h; nothing here sends */
static ua_out_t aprs_key(ua_state_t *s, unsigned key, int is_long, int arg)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    const uint8_t v = s->aprs_view, sel = s->aprs_sel, top = s->aprs_top;
    if (key == UK_TURN || key == UK_UD) {
        const int d = key == UK_UD ? -arg : arg;
        if (v == UA_APRS_MSGS) s->aprs_top = (uint8_t)clampi(top + d, 0, s->aprs_m ? s->aprs_m - 1 : 0);
        else s->aprs_sel = (uint8_t)clampi(sel + d, 0, s->aprs_n ? s->aprs_n - 1 : 0);
    } else if (key == UK_NUM && arg == 1) {
        s->aprs_view = v == UA_APRS_MSGS ? UA_APRS_LIST : UA_APRS_MSGS;
        s->aprs_top = 0;
    } else if (key == UK_ENC || key == UK_MENU) {
        if (v != UA_APRS_LIST) s->aprs_view = UA_APRS_LIST;
        else if (key == UK_ENC && s->aprs_n) s->aprs_view = UA_APRS_DETAIL;
    }
    if (s->aprs_n && s->aprs_sel >= s->aprs_n) s->aprs_sel = (uint8_t)(s->aprs_n - 1);
    s->msg = NULL;
    return out(s->aprs_view != v || s->aprs_sel != sel || s->aprs_top != top ? UA_A_DRAW : UA_A_NONE, 0);
}

unsigned ua_aprs_first(unsigned sel, unsigned n)
{
    if (n <= UA_APRS_SHOWN || sel < UA_APRS_SHOWN / 2u) return 0;
    const unsigned f = sel - UA_APRS_SHOWN / 2u;
    return f + UA_APRS_SHOWN > n ? n - UA_APRS_SHOWN : f;
}

unsigned ua_hop_channels(const ua_hop_t *h)
{
    if (h->running)
        return h->n;
    if (h->set)
        return h->mem_last >= h->mem_first ? (unsigned)(h->mem_last - h->mem_first) + 1u : 0u;
    if (!h->step_khz || h->end_hz < h->start_hz)
        return 0u;
    return (unsigned)((h->end_hz - h->start_hz) / (h->step_khz * 1000u)) + 1u;
}

static void hop_mhz(char *t, size_t n, uint32_t hz)   /* kHz resolution: the hop step is whole kHz */
{
    snprintf(t, n, "%lu.%03lu", (unsigned long)(hz / 1000000u), (unsigned long)(hz / 1000u % 1000u));
}

unsigned ua_hop_rows(const ua_hop_t *h, ua_about_row_t *o)
{
    static const char *const sync[] = { "No sync yet", "Synced", "Holding", "No sync" };
    static const char *const src[] = { "None", "GPS pulse", "Phone or laptop", "Sync burst", "Own clock" };
    static const char *const mode[] = { "auto", "GPS only", "bursts only" };
    char a[16], b[16];
    unsigned i = 0;
    o[i].label = "Hopping";
    if (h->running)
        snprintf(o[i].value, UA_ABOUT_VALUE, "On");
    else if (h->on)
        snprintf(o[i].value, UA_ABOUT_VALUE, "On, starts in receive");
    else if (h->note)
        snprintf(o[i].value, UA_ABOUT_VALUE, "Off: %s", h->note);
    else
        snprintf(o[i].value, UA_ABOUT_VALUE, "Off");
    i++;
    o[i].label = "Hop set";
    if (h->set)
        snprintf(o[i].value, UA_ABOUT_VALUE, "Stored channels %u-%u", h->mem_first, h->mem_last);
    else
    {
        hop_mhz(a, sizeof a, h->start_hz);
        hop_mhz(b, sizeof b, h->end_hz);
        snprintf(o[i].value, UA_ABOUT_VALUE, "%s-%s MHz", a, b);
    }
    i++;
    o[i].label = "Channels";
    if (h->set)
        snprintf(o[i].value, UA_ABOUT_VALUE, "%u", ua_hop_channels(h));
    else
        snprintf(o[i].value, UA_ABOUT_VALUE, "%u, %u kHz apart", ua_hop_channels(h), h->step_khz);
    i++;
    o[i].label = "Rate";
    if (h->rate)
        snprintf(o[i].value, UA_ABOUT_VALUE, "%u hops/s, %u ms each", h->rate, 1000u / h->rate);
    else
        snprintf(o[i].value, UA_ABOUT_VALUE, "-");
    i++;
    o[i].label = "Pattern";
    snprintf(o[i].value, UA_ABOUT_VALUE, "%s", h->pattern ? "In order" : "Keyed");
    i++;
    o[i].label = "Key";
    if (h->key_ok)
        snprintf(o[i].value, UA_ABOUT_VALUE, "Slot %u, id %04X", h->key_slot, h->key_id);
    else
        snprintf(o[i].value, UA_ABOUT_VALUE, h->pattern ? "Slot %u: no key, none needed" : "Slot %u: no key", h->key_slot);
    i++;
    o[i].label = "Sync";
    snprintf(o[i].value, UA_ABOUT_VALUE, "%s", h->sync < 4u ? sync[h->sync] : "?");
    i++;
    o[i].label = "Time from";
    snprintf(o[i].value, UA_ABOUT_VALUE, "%s (%s)", h->src < 5u ? src[h->src] : "?", h->time < 3u ? mode[h->time] : "?");
    i++;
    o[i].label = "Now";
    if (!h->running || !h->hz)
        snprintf(o[i].value, UA_ABOUT_VALUE, "-");
    else
    {
        hop_mhz(a, sizeof a, h->hz);
        snprintf(o[i].value, UA_ABOUT_VALUE, "%s %u: %s MHz", h->parked ? "Meet ch" : "Ch", h->ch + 1u, a);
    }
    i++;
    return i;
}

int ua_gps_data(const ua_gps_t *g) { return g->line_age_ms < UA_GPS_NODATA_MS; }

int ua_gps_heading(const ua_gps_t *g, int *dd)
{
    const unsigned need = UA_GPS_F_SPEED | UA_GPS_F_COURSE;
    if (g->compass && g->compass_dd < 3600u) {
        *dd = g->compass_dd;
        return UA_HD_COMPASS;
    }
    if (ua_gps_data(g) && g->fix && (g->flags & need) == need && g->speed_dkmh >= UA_GPS_MOVING_DKMH && g->course_dd < 3600u) {
        *dd = g->course_dd;
        return UA_HD_COURSE;
    }
    *dd = 0;
    return UA_HD_NONE;
}

static int whole_deg(int dd) { return dd >= 0 ? (dd + 5) / 10 : -((-dd + 5) / 10); }

void ua_gps_caption(const ua_gps_t *g, int hd, char *out, size_t n)
{
    if (!n) return;
    const char *src = hd == UA_HD_COURSE ? "GPS course" : hd == UA_HD_COMPASS ? "Compass" : "No compass";
    if (g->attitude)
        snprintf(out, n, "%s P%+d R%+d", src, whole_deg(g->pitch_dd), whole_deg(g->roll_dd));
    else
        snprintf(out, n, "%s", src);
}

static void gps_hm(char *t, size_t n, int16_t m) { snprintf(t, n, "%02d:%02d UTC", m / 60, m % 60); }

unsigned ua_gps_rows(const ua_gps_t *g, ua_about_row_t *o)
{
    static const char *const q[] = { "No fix", "GPS fix", "DGPS fix", "PPS fix", "RTK fix", "RTK float", "Estimated" };
    static const char *const src[] = { "GPS", "the laptop", "set by hand" };
    const int data = ua_gps_data(g), fix = data && g->fix;
    char t[UA_ABOUT_VALUE];
    int dd;
    if (!data)
        snprintf(t, sizeof t, "No GPS data");
    else
        snprintf(t, sizeof t, "%s, %u sats", g->fix < sizeof q / sizeof *q ? q[g->fix] : "Fix", g->sats);
    about_put(&o[0], "Status", t);
    for (int k = 0; k < 2; k++) {   /* latitude, longitude: degrees to 4 places (about 11 m) */
        const int32_t e7 = k ? g->lon_e7 : g->lat_e7;
        const uint32_t a = (uint32_t)(e7 < 0 ? -(int64_t)e7 : e7) / 1000u;
        t[0] = 0;
        if (fix && (g->flags & UA_GPS_F_POS))
            snprintf(t, sizeof t, "%lu.%04lu %c", (unsigned long)(a / 10000u), (unsigned long)(a % 10000u), k ? (e7 < 0 ? 'W' : 'E') : (e7 < 0 ? 'S' : 'N'));
        about_put(&o[1 + k], k ? "Longitude" : "Latitude", t[0] ? t : "--");
    }
    t[0] = 0;
    if (fix && (g->flags & UA_GPS_F_ALT)) {
        const long a = g->alt_dm < 0 ? -(long)g->alt_dm : (long)g->alt_dm;
        snprintf(t, sizeof t, "%s%ld.%ld m", g->alt_dm < 0 ? "-" : "", a / 10, a % 10);
    }
    about_put(&o[3], "Height", t[0] ? t : "--");
    t[0] = 0;
    if (fix && (g->flags & UA_GPS_F_SPEED))
        snprintf(t, sizeof t, "%u.%u km/h", g->speed_dkmh / 10u, g->speed_dkmh % 10u);
    about_put(&o[4], "Speed", t[0] ? t : "--");
    const int hd = ua_gps_heading(g, &dd);
    t[0] = 0;
    if (hd != UA_HD_NONE)
        snprintf(t, sizeof t, "%d.%d deg", dd / 10, dd % 10);   /* the rose's caption says from where */
    about_put(&o[5], "Heading", t[0] ? t : "--");
    t[0] = 0;
    if (g->utc_ok) {
        const unsigned long sec = (unsigned long)(g->utc_ms % 86400000u) / 1000u;
        snprintf(t, sizeof t, "%02lu:%02lu:%02lu", sec / 3600u, sec / 60u % 60u, sec % 60u);
    }
    about_put(&o[6], "UTC", t[0] ? t : "not set");
    about_put(&o[7], "Time from", g->clock_src < sizeof src / sizeof *src ? src[g->clock_src] : NULL);
    char r[UA_ABOUT_VALUE], st[UA_ABOUT_VALUE];
    const char *rv = "--", *sv = "--";
    if (fix && g->sun == 0) {   /* GPS_SUN_OK */
        gps_hm(r, sizeof r, g->rise_min);
        gps_hm(st, sizeof st, g->set_min);
        rv = r;
        sv = st;
    } else if (fix && g->sun == 1) {
        rv = sv = "up all day";
    } else if (fix && g->sun == 2) {
        rv = sv = "down all day";
    }
    about_put(&o[8], "Sunrise", rv);
    about_put(&o[9], "Sunset", sv);
    return UA_GPS_ROWS;
}

uint16_t ua_first_tx_stamp(unsigned year, unsigned month, unsigned day)
{
    if (year < 2026u || year > 2099u || month < 1u || month > 12u || day < 1u || day > 31u)
        return UA_FIRST_TX_NO_DATE;
    return (uint16_t)(((year - 2000u) << 9) | (month << 5) | day);
}
void ua_first_tx_text(uint16_t v, char out[UA_ABOUT_VALUE])
{
    const unsigned y = 2000u + (v >> 9), m = (v >> 5) & 15u, d = v & 31u;
    if (v == 0u) snprintf(out, UA_ABOUT_VALUE, "none recorded");
    else if (v == UA_FIRST_TX_NO_DATE || ua_first_tx_stamp(y, m, d) != v) snprintf(out, UA_ABOUT_VALUE, "yes, the clock wasn't set");
    else snprintf(out, UA_ABOUT_VALUE, "%04u-%02u-%02u", y, m, d);
}

unsigned ua_about_rows(const ua_about_t *in, ua_about_row_t *o)
{
    char uid[28], first[UA_ABOUT_VALUE];
    const char *src, *state;
    snprintf(uid, sizeof uid, "%08lX%08lX%08lX", (unsigned long)in->uid[0], (unsigned long)in->uid[1], (unsigned long)in->uid[2]);
    ua_about_cal(in->cal, &src, &state);
    about_put(&o[0], "Version", in->release);
    about_put(&o[1], "OpenPMR commit", in->main_commit);
    about_put(&o[2], "UHSDR fork commit", in->fork_commit);
    about_put(&o[3], "Built", in->built);
    about_put(&o[4], "Board", in->board ? in->board : "not known: receive only");
    about_put(&o[5], "Serial number", uid);
    about_put(&o[6], "Calibration from", src);
    about_put(&o[7], "Calibration", state);
    ua_first_tx_text(in->first_tx, first);
    about_put(&o[8], "First transmission", first);
    about_put(&o[9], "Source code", UA_ABOUT_URL);
    about_put(&o[10], "Licence", UA_ABOUT_LICENCE);
    return UA_ABOUT_ROWS;
}

/* KEYER: keyerapp.h's keys; MENU or the press held goes back; every other key goes to the glue, which stops a run */
static ua_out_t ka_key_ua(ua_state_t *s, unsigned key, int is_long, int arg)
{
    if ((key == UK_ENC || key == UK_MENU) && is_long)
        return back_to_apps(s);
    return out(UA_A_KEYER, ka_pack(ka_key(key, is_long, arg)));
}

ua_out_t ua_press(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io)
{
    switch (s->view) {
    case UA_V_APPS:  return apps_key(s, key, is_long, arg);
    case UA_V_SET:   return groups_key(s, key, is_long, arg);
    case UA_V_SETPAGE: return page_key(s, key, is_long, arg, io);
    case UA_V_LINKS: return links_key(s, key, is_long, arg);
    case UA_V_SWR:   return swr_key(s, key, is_long, arg);
    case UA_V_ABOUT: return about_key(s, key, is_long, arg);
    case UA_V_GPS:   return gps_key(s, key, is_long);
    case UA_V_HOP:   return hop_key(s, key, is_long, arg);
    case UA_V_FM:    return fm_key(s, key, is_long, arg);
    case UA_V_MUSIC: return mu_key_ua(s, key, is_long, arg);
    case UA_V_KEYER: return ka_key_ua(s, key, is_long, arg);
    case UA_V_APRS:  return aprs_key(s, key, is_long, arg);
    case UA_V_ACALL: return acall_key(s, key, is_long, arg);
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
static const ua_pair_t b_set[] = { { "knob", "move" }, { "\xe2\x96\xb6", "open" }, { "MENU", "hold: back" } };
static const ua_pair_t b_page[] = { { "knob", "move" }, { "press", "edit" }, { "\xe2\x97\x80", "groups" } };
static const ua_pair_t b_edit[] = { { "knob", "change" }, { "press", "keep" }, { "hold", "undo" } };
static const ua_pair_t b_links[] = { { "\xe2\x96\xb6", "accept" }, { "\xe2\x97\x80", "drop" }, { "MENU", "hold: back" } };
static const ua_pair_t b_swr[] = { { "knob", "marker" }, { "MENU", "sweep" }, { "1-4", "slots" }, { "MENU", "hold: back" } };
static const ua_pair_t b_app[] = { { "MENU", "hold: back" } };
static const ua_pair_t b_about[] = { { "knob", "scroll" }, { "MENU", "hold: back" } };
static const ua_pair_t b_gps[] = { { "MENU", "hold: back" } };
static const ua_pair_t b_fm[] = { { "knob", "tune" }, { "\xe2\x96\xb2\xe2\x96\xbc", "seek" }, { "0-9", "preset, hold: store" }, { "MENU", "hold: back" } };
static const ua_pair_t b_mu[] = { { "press", "on/off" }, { "knob", "volume" }, { "MENU", "hold: back" } };
static const ua_pair_t b_hop[] = { { "press", "on/off" }, { "2", "hop set" }, { "MENU", "hold: back" } };
static const ua_pair_t b_acall[] = { { "1-8", "send" }, { "knob", "change" }, { "press", "next" }, { "MENU", "hold: back" } };
static const ua_pair_t b_ka[] = { { "1-4", "REC PLAY SEND LOOP" }, { "knob", "row" }, { "L/R", "set" }, { "MENU", "hold: back" } };
static const ua_pair_t b_aprs[] = { { "press", "detail" }, { "1", "messages" }, { "MENU", "hold: back" } };
static const ua_pair_t b_aprsd[] = { { "knob", "next" }, { "press", "list" }, { "MENU", "hold: back" } };
static const ua_pair_t b_aprsm[] = { { "knob", "scroll" }, { "1", "list" }, { "MENU", "hold: back" } };

size_t ua_bar(const ua_state_t *s, const ua_pair_t **o)
{
    switch (s->view) {
    case UA_V_APPS:  *o = b_apps;  return 4;
    case UA_V_SET:   *o = b_set;   return 3;
    case UA_V_SETPAGE: *o = s->edit ? b_edit : b_page; return 3;
    case UA_V_LINKS: *o = b_links; return 3;
    case UA_V_SWR:   *o = b_swr;   return 4;
    case UA_V_APP:   *o = b_app;   return 1;
    case UA_V_ABOUT: *o = b_about; return 2;
    case UA_V_GPS:   *o = b_gps; return 1;
    case UA_V_HOP:   *o = b_hop; return 3;
    case UA_V_ACALL: *o = b_acall; return 4;
    case UA_V_FM:    *o = b_fm; return 4;
    case UA_V_MUSIC: *o = b_mu; return 3;
    case UA_V_KEYER: *o = b_ka; return 4;
    case UA_V_APRS:  *o = s->aprs_view == UA_APRS_DETAIL ? b_aprsd : s->aprs_view == UA_APRS_MSGS ? b_aprsm : b_aprs; return 3;
    default:         *o = NULL;    return 0;
    }
}

void ua_ft8_begin(ua_ft8_t *t, unsigned mode, uint32_t hz, uint32_t set)
{
    t->on = 1;
    t->to = UK_MD_FT8;
    t->mode = (uint8_t)(mode < UK_MODES ? mode : UK_MODES);
    t->hz = hz;
    t->set = set;
}

int ua_ft8_end(ua_ft8_t *t, unsigned mode_now, uint32_t hz_now, unsigned *mode, uint32_t *hz)
{
    *mode = UK_MODES;
    *hz = 0;
    if (!t->on)
        return 0;
    t->on = 0;
    if (hz_now != t->set || mode_now != t->to)
        return 0;   /* tuned in FT8, or a mode picked (the owner, 23 Dec 2026): the radio is the operator's now, the frequency stays */
    if (t->mode != t->to)
        *mode = t->mode;   /* MENU: the mode back (UK_MODES, one not in the list, stays) */
    if (t->hz != hz_now)
        *hz = t->hz;
    return *mode < UK_MODES || *hz != 0;
}

int ua_ft8_stays(const ua_ft8_t *t, unsigned mode_now, uint32_t hz_now)
{
    return t->on && mode_now != t->to && hz_now == t->set && t->hz != t->set;
}

unsigned ua_text_mode(unsigned last)
{
    return last == UK_MD_CW || last == UK_MD_RTTY || last == UK_MD_PSK ? last : UK_MD_CW;
}

void ua_text_begin(ua_ft8_t *t, unsigned to, unsigned mode, uint32_t hz)
{
    ua_ft8_begin(t, mode, hz, hz);
    t->to = (uint8_t)ua_text_mode(to);
}
