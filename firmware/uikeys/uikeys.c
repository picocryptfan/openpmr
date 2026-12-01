/* SPDX-License-Identifier: GPL-3.0-or-later
 * uikeys: the key maps and key state (uikeys.h). */
#include "uikeys.h"
#include "keys.h"

#define E(s_, sp_, l_, lp_, tx_, st_) { UK_A_##s_, UK_A_##l_, UK_P_##sp_, UK_P_##lp_, tx_, st_ }

/* The main screen, in the mockup's ORDER. Where the mockup's MAIN differs from the stock,
 * the stock's job is here (docs/reports/ui-keys.md lists each). */
static const uk_entry_t map_main[UK_KEYS] = {
    [UK_TURN]  = E(TUNE,        NONE,  TUNE,        NONE,  0, 1),
    [UK_ENC]   = E(NEXT_STEP,   NONE,  APPS,        NONE,  0, 0),  /* short: the mockup's; long: the stock's menu */
    [UK_MENU]  = E(NONE,        NONE,  APPS,        NONE,  0, 1),  /* short confirms: nothing to confirm here */
    [UK_UD]    = E(TUNE10,      NONE,  TUNE100,     NONE,  0, 1),  /* short: the mockup's; long: the stock's fast step */
    [UK_LR]    = E(TUNE,        NONE,  TUNE,        NONE,  0, 1),  /* the stock: as the knob */
    [UK_NUM]   = E(ENTRY,       NONE,  AUTOCALL,    NONE,  1, 1),
    [UK_MODE]  = E(NEXT_MODE,   NONE,  SIDEBAND,    NONE,  0, 1),
    [UK_BAND]  = E(PANEL,       BAND,  PANEL,       CW,    0, 1),
    [UK_BW]    = E(NEXT_FILTER, NONE,  PANEL,       SPAN,  0, 1),
    [UK_AB]    = E(SWAP_AB,     NONE,  COPY_AB,     NONE,  0, 1),
    [UK_SPLIT] = E(PANEL,       SPLIT, PANEL,       CTCSS, 0, 1),
    [UK_AF]    = E(PANEL,       AF,    VFO_MEM,     NONE,  0, 1),
    [UK_RF]    = E(PANEL,       RF,    PANEL,       USBA,  0, 1),
    [UK_RX]    = E(RIT,         NONE,  PANEL,       RIT,   0, 1),
    [UK_NR]    = E(NR,          NONE,  DISPLAY,     NONE,  0, 1),
    [UK_DSP]   = E(PANEL,       DSP,   NR_OFF,      NONE,  0, 1),
    [UK_PA]    = E(PANEL,       PA,    PA_RANGE,    NONE,  0, 1),
    [UK_TUNE]  = E(TUNER,       NONE,  TUNE_TX,     NONE,  1, 1),
    [UK_DOT]   = E(DMR,         NONE,  CARRIER,     NONE,  1, 1),
    [UK_PWR]   = E(METER,       NONE,  POWER_OFF,   NONE,  0, 1),
};

static const uk_entry_t *const maps[UK_SCREENS] = { [UK_SCR_MAIN] = map_main };

const uk_entry_t *uk_map(unsigned screen, unsigned key)
{
    if (screen >= UK_SCREENS || key >= UK_KEYS || maps[screen] == NULL)
        return NULL;
    return &maps[screen][key];
}

unsigned uk_key_of_code(uint8_t code, int *arg)
{
    int a = 0;
    unsigned k = UK_KEYS;
    switch (code) {
    case KEY_RF:    k = UK_RF; break;
    case KEY_PA:    k = UK_PA; break;
    case KEY_BAND:  k = UK_BAND; break;
    case KEY_BW:    k = UK_BW; break;
    case KEY_RIGHT: k = UK_LR; a = 1; break;
    case KEY_LEFT:  k = UK_LR; a = -1; break;
    case KEY_AF:    k = UK_AF; break;
    case KEY_MENU:  k = UK_ENC; break;
    case 11:        k = UK_NR; break;     /* the mic's # (keys_map.c, likely) */
    case 14:        k = UK_TUNE; break;   /* the mic's * (likely) */
    case KEY_MODE:  k = UK_MODE; break;
    case KEY_UP:    k = UK_UD; a = 1; break;
    case KEY_DOWN:  k = UK_UD; a = -1; break;
    default:
        if (code >= KEY_DIGIT0 && code < KEY_DIGIT0 + 10) { k = UK_NUM; a = code - KEY_DIGIT0; }
        break;
    }
    if (arg)
        *arg = a;
    return k;
}

/* The mockup's BANDS, then 2 m and 70 cm, which the radio covers; each kept only when
 * the model's tuning limits hold it. */
const uk_band_t uk_bands[] = {
    {"160m",   1840000,   1800000,   2000000}, {"80m",    3573000,   3500000,   4000000},
    {"60m",    5357000,   5330000,   5410000}, {"40m",    7074000,   7000000,   7300000},
    {"30m",   10136000,  10100000,  10150000}, {"20m",   14074000,  14000000,  14350000},
    {"17m",   18100000,  18068000,  18168000}, {"15m",   21074000,  21000000,  21450000},
    {"12m",   24915000,  24890000,  24990000}, {"10m",   28074000,  28000000,  29700000},
    {"6m",    50313000,  50000000,  54000000}, {"2m",   145000000, 144000000, 148000000},
    {"70cm", 433000000, 420000000, 450000000},
};
const unsigned uk_band_count = sizeof uk_bands / sizeof uk_bands[0];

unsigned uk_band_list(uint32_t lo, uint32_t hi, uint8_t *idx, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 0; i < uk_band_count && n < max; i++)
        if (uk_bands[i].lo >= lo && uk_bands[i].hi <= hi)
            idx[n++] = (uint8_t)i;
    return n;
}

const uint32_t uk_steps[UK_STEPS] = {1, 10, 100, 1000, 10000, 100000, 1000000};

int uk_step_index(uint32_t hz)
{
    for (unsigned i = 0; i < UK_STEPS; i++)
        if (uk_steps[i] == hz)
            return (int)i;
    return -1;
}

void uk_init(uk_state_t *s, uint32_t lo, uint32_t hi)
{
    *s = (uk_state_t){0};
    s->step = 3;   /* 1 kHz */
    s->lo = lo;
    s->hi = hi;
    s->bar_ms = UK_BAR_MS;
}

uint32_t uk_entry_hz(const char *e)
{
    uint64_t khz = 0, frac = 0;
    unsigned nf = 0, digits = 0;
    int point = 0;
    for (; *e; e++) {
        if (*e == '.') { if (point) return 0; point = 1; continue; }
        if (*e < '0' || *e > '9') return 0;
        digits++;
        if (!point) khz = khz * 10 + (uint64_t)(*e - '0');
        else if (nf < 3) { frac = frac * 10 + (uint64_t)(*e - '0'); nf++; }
    }
    if (digits == 0) return 0;
    while (nf < 3) { frac *= 10; nf++; }
    uint64_t hz = khz * 1000u + frac;
    return hz > 0xffffffffu ? 0 : (uint32_t)hz;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void open_list(uk_state_t *s, uk_out_t *o)
{
    s->nb = (uint8_t)uk_band_list(s->lo, s->hi, s->band, UK_LIST_MAX);
    if (s->nb == 0) { o->act = UK_A_NONE; s->msg = UK_MSG_NONE; return; }
    s->row = 0;
    for (unsigned i = 0; i < s->nb; i++)
        if (s->hz_now >= uk_bands[s->band[i]].lo && s->hz_now <= uk_bands[s->band[i]].hi)
            s->row = (uint8_t)i;
    s->panel = UK_P_BAND;
}

/* The mockup's popKey for the list: 1 when the key was the list's. */
static int list_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    const int n = s->nb;
    if (k == UK_TURN || k == UK_LR || k == UK_UD) {
        s->row = (uint8_t)clampi((int)s->row + (k == UK_UD ? -a : a), 0, n - 1);
        o->act = UK_A_LIST_ROW;
        o->arg = s->band[s->row];
        return 1;
    }
    if (k == UK_MENU || k == UK_ENC || (k == UK_BAND && !is_long)) {
        s->panel = UK_P_NONE;
        if (k != UK_BAND && !is_long) {
            o->act = UK_A_SET_BAND;
            o->arg = s->band[s->row];
            o->hz = uk_bands[s->band[s->row]].hz;
        } else {
            o->act = UK_A_CLOSE;
        }
        o->closed = 1;
        return 1;
    }
    s->panel = UK_P_NONE;
    return 0;
}

/* The mockup's entryKey: 1 when the key was the entry's. */
static int entry_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    size_t len = 0, digits = 0;
    int point = 0;
    for (; s->entry[len]; len++) { if (s->entry[len] == '.') point = 1; else digits++; }
    if (k == UK_NUM && !is_long) {
        if (digits < UK_ENTRY_MAX) { s->entry[len] = (char)('0' + a); s->entry[len + 1] = 0; }
        o->act = UK_A_ENTRY_EDIT;
        return 1;
    }
    if (k == UK_DOT && !is_long) {
        if (!point) { s->entry[len] = '.'; s->entry[len + 1] = 0; }
        o->act = UK_A_ENTRY_EDIT;
        return 1;
    }
    s->entry_on = 0;
    if (k == UK_MENU || k == UK_ENC) {
        o->closed = 2;
        if (is_long) { o->act = UK_A_ENTRY_CANCEL; return 1; }
        uint32_t hz = uk_entry_hz(s->entry);
        if (hz == 0 || hz < s->lo || hz > s->hi) { o->act = UK_A_BAD_FREQ; s->msg = "Out of range for this radio"; return 1; }
        o->act = UK_A_SET_FREQ;
        o->hz = hz;
        return 1;
    }
    return 0;
}

uk_out_t uk_press(uk_state_t *s, unsigned key, int is_long, int arg)
{
    uk_out_t o = {0};
    s->bar_ms = UK_BAR_MS;
    s->msg = NULL;
    if (s->asleep) { s->asleep = 0; o.act = UK_A_WAKE; return o; }
    if (s->panel == UK_P_BAND) { if (list_key(s, key, is_long, arg, &o)) return o; o.closed = 1; }
    if (s->entry_on) { if (entry_key(s, key, is_long, arg, &o)) return o; o.closed = 2; }
    const uk_entry_t *e = uk_map(s->screen, key);
    if (e == NULL) { s->msg = UK_MSG_NONE; return o; }
    o.act = is_long ? e->l : e->s;
    o.panel = is_long ? e->lp : e->sp;
    o.arg = arg;
    o.tx = (uint8_t)(is_long && e->ltx);
    if (key == UK_NUM && is_long && (arg < 1 || arg > 4)) { o.act = UK_A_NONE; o.tx = 0; }
    if (o.tx) { s->msg = UK_MSG_TX; return o; }
    switch (o.act) {
    case UK_A_NONE: s->msg = UK_MSG_NONE; break;
    case UK_A_NEXT_STEP: s->step = (uint8_t)((s->step + 1) % UK_STEPS); o.arg = s->step; break;
    case UK_A_ENTRY: s->entry_on = 1; s->entry[0] = (char)('0' + arg); s->entry[1] = 0; break;
    case UK_A_PANEL: if (o.panel == UK_P_BAND) open_list(s, &o); break;
    default: break;
    }
    return o;
}

static const uk_pair_t bar_main[] = {{"MENU", "hold: apps"}, {"knob", "tune"}, {"press", "step"}, {"BAND", "bands"}};
static const uk_pair_t bar_list[] = {{"knob", "value"}, {"^v", "row"}, {"MENU", "close"}};
static const uk_pair_t bar_entry[] = {{"0-9", "digits"}, {".", "point"}, {"MENU", "go"}, {"MENU", "hold: cancel"}};

size_t uk_bar(const uk_state_t *s, const uk_pair_t **out)
{
    if (s->panel == UK_P_BAND) { *out = bar_list; return sizeof bar_list / sizeof bar_list[0]; }
    if (s->entry_on) { *out = bar_entry; return sizeof bar_entry / sizeof bar_entry[0]; }
    *out = bar_main;
    return sizeof bar_main / sizeof bar_main[0];
}

int uk_bar_on(const uk_state_t *s) { return s->bar_always || s->bar_ms > 0; }

void uk_tick(uk_state_t *s, uint32_t dt_ms)
{
    s->bar_ms = dt_ms >= s->bar_ms ? 0 : s->bar_ms - dt_ms;
    if (s->bar_ms == 0)
        s->msg = NULL;
}

uint32_t uk_chan_codes(void)
{
    return 1ul << KEY_AF | 1ul << KEY_UP | 1ul << KEY_DOWN | 1ul << KEY_LEFT
         | 1ul << KEY_RIGHT | 1ul << KEY_MENU;
}

uint32_t uk_uhsdr_mask(unsigned who, uint32_t uhsdr_codes)
{
    switch (who) {
    case UK_S_CHAN:  return uhsdr_codes & ~uk_chan_codes();
    case UK_S_UHSDR: return uhsdr_codes;
    default:         return 0;   /* the main screen, and the menu's opening key until it is up */
    }
}

unsigned uk_route(unsigned who, uint8_t code, int is_long, uint32_t uhsdr_codes)
{
    if (code >= 32u)
        return UK_R_NONE;
    const uint32_t bit = 1ul << code;
    int a = 0;
    switch (who) {
    case UK_S_MAIN:
        if (code == KEY_AF && is_long)
            return UK_R_CHAN;   /* the stock's AF held: channel mode */
        return uk_key_of_code(code, &a) < UK_KEYS ? UK_R_OURS : UK_R_NONE;
    case UK_S_CHAN:
        if (bit & uk_chan_codes())
            return UK_R_CHAN;
        return bit & uk_uhsdr_mask(who, uhsdr_codes) ? UK_R_UHSDR : UK_R_NONE;
    case UK_S_UHSDR:
        return bit & uhsdr_codes ? UK_R_UHSDR : UK_R_NONE;
    default:
        return UK_R_NONE;
    }
}
