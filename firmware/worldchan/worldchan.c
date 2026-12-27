/* SPDX-License-Identifier: GPL-3.0-or-later
 * The world's channel lists as the radio reads them (worldchan.h). In flash bank 2 with its table: main loop only, and
 * nothing the TX check calls may come here (tools/check-pmr171-layout.sh check 5). */
#include "worldchan.h"
#include <stdio.h>
#include <string.h>
#include "cat_proto.h"
#include "memmap.h"

uint16_t wc_last[WC_LAST_WORDS];

static const uint8_t cat_of[] = { CAT_M_NFM, CAT_M_WFM, CAT_M_AM, CAT_M_USB, CAT_M_LSB, CAT_M_CWR };   /* by wc_mode_t, as the app's copy */

/* The run a built-in address is in, and its place in that run; NULL: no such channel */
static const wc_run_t *run_of(uint16_t idx, unsigned *at)
{
    const unsigned s = (idx >> 8) & 0x7Fu;
    unsigned n = idx & 0xFFu;
    if (!wc_is(idx) || s >= wc_nsets || n >= wc_sets[s].channels) return NULL;
    const wc_run_t *r = &wc_runs[wc_sets[s].first_run];
    while (n >= r->count) n -= r++->count;
    *at = n;
    return r;
}

/* A run's text with the channel's number in it; returns the string after it */
static const char *say(char *out, size_t size, const char *p, unsigned no)
{
    size_t n = 0;
    out[0] = 0;
    for (; *p; p++) {
        if (n + 1u >= size) continue;
        const int w = *p <= 4 ? snprintf(out + n, size - n, "%0*u", (int)*p, no) : snprintf(out + n, size - n, "%c", *p);
        n = w > 0 && n + (size_t)w < size ? n + (size_t)w : size - 1u;
    }
    return p + 1;
}

static uint32_t mix(uint32_t h, const void *p, size_t n)   /* FNV-1a */
{
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}

/* wc_last's third word: the mode in bits 0-2, over it 13 bits that tell two channels on one frequency and mode apart:
 * the list's name and areas, the number, the place, the name, the second frequency and the tone */
static uint16_t check_of(uint16_t idx, const wc_run_t *r, unsigned at)
{
    char no[WC_NO_LEN + 1], name[CHAN_NAME_LEN + 1];
    const char *place = say(name, sizeof name, say(no, sizeof no, &wc_text[r->text], r->first_no + at), r->first_no + at);
    const char *title = wc_title(idx);
    const uint8_t v[6] = { wc_sets[(idx >> 8) & 0x7Fu].areas, (uint8_t)r->split_hz, (uint8_t)(r->split_hz >> 8), (uint8_t)(r->split_hz >> 16), (uint8_t)(r->split_hz >> 24), (uint8_t)WC_TONE(r->bits) };
    uint32_t h = mix(2166136261u, title, strlen(title) + 1u);
    h = mix(mix(mix(h, no, strlen(no) + 1u), name, strlen(name) + 1u), place, strlen(place) + 1u);
    h = mix(h, v, sizeof v);
    return (uint16_t)(((h ^ (h >> 13) ^ (h >> 26)) & 0x1FFFu) << 3 | WC_MODE(r->bits));
}

/* One of the user's own as the three words, all 0 when it is empty. Not its name, skip or power: those are edited without
 * the radio going to it again, and it is the same channel after */
#define LAST_OWN 6u
_Static_assert(sizeof cat_of == LAST_OWN, "a mode the list's channels don't have");
static void own_words(uint16_t idx, uint16_t w[WC_LAST_WORDS])
{
    const chan_record_t *r = chan_get(idx);
    memset(w, 0, WC_LAST_WORDS * sizeof w[0]);
    if (r->rx_hz == 0u || r->rx_hz == 0xFFFFFFFFu) return;
    const uint32_t v[6] = { r->rx_hz, r->tx_hz, r->rx_mode, r->tx_mode, r->tx_ctcss, r->rx_ctcss };
    uint32_t h = mix(2166136261u, v, sizeof v);
    h = mix(h, &r->_pre[0x26], 1u);
    w[0] = idx;
    w[1] = (uint16_t)(h >> 16);
    w[2] = (uint16_t)((h & 0x1FFFu) << 3 | LAST_OWN);
}

static uint32_t last_hz(void) { return (uint32_t)wc_last[1] << 16 | wc_last[0]; }

bool wc_has(uint16_t idx)
{
    unsigned at;
    if (idx == WC_KEPT) return last_hz() >= 100000u && last_hz() <= 2000000000u && (wc_last[2] & 7u) < sizeof cat_of;
    return run_of(idx, &at) != NULL;
}

const chan_record_t *wc_get(uint16_t idx)
{
    static chan_record_t c;
    if (idx < CHAN_COUNT) return chan_get(idx);
    memset(&c, 0, sizeof c);                          /* no such channel: a record not in use, never channel 1000's */
    unsigned at = 0;
    const wc_run_t *r = run_of(idx, &at);
    if (idx == WC_KEPT && wc_has(idx)) {
        c.rx_hz = c.tx_hz = last_hz();
        c.rx_mode = c.tx_mode = cat_of[wc_last[2] & 7u];
    } else if (r) {
        char no[WC_NO_LEN + 1], name[CHAN_NAME_LEN + 1];
        (void)say(name, sizeof name, say(no, sizeof no, &wc_text[r->text], r->first_no + at), r->first_no + at);
        memcpy(c.name, name, strlen(name));
        c.rx_hz = r->rx_hz + at * r->step_hz;
        c.tx_hz = c.rx_hz + (uint32_t)r->split_hz;    /* one frequency: TX on the RX's */
        c.rx_mode = c.tx_mode = cat_of[WC_MODE(r->bits)];
        c.flags = (r->split_hz ? CHAN_FLAG_SPLIT : 0u) | ((r->bits & WC_DATA) ? CHAN_FLAG_SKIP : 0u);
        const uint16_t dhz = wc_tones[WC_TONE(r->bits)];
        for (uint32_t i = 1; dhz && i <= MEMMAP_TONES; i++) if (memmap_tone_dhz(i) == dhz) c.tx_ctcss = i;
    }
    return &c;
}

void wc_number(uint16_t idx, char out[WC_NO_LEN + 1])
{
    unsigned at = 0;
    const wc_run_t *r = run_of(idx, &at);
    out[0] = 0;
    if (r) (void)say(out, WC_NO_LEN + 1u, &wc_text[r->text], r->first_no + at);
}

uint16_t wc_count(uint16_t idx)
{
    unsigned at;
    return run_of(idx, &at) ? wc_sets[(idx >> 8) & 0x7Fu].channels : 0;
}

const char *wc_title(uint16_t idx)
{
    unsigned at;
    return run_of(idx, &at) ? &wc_text[wc_sets[(idx >> 8) & 0x7Fu].name] : "";
}

uint8_t wc_bits(uint16_t idx)
{
    unsigned at;
    const wc_run_t *r = run_of(idx, &at);
    return r ? r->bits : 0u;
}

const char *wc_place(uint16_t idx)
{
    unsigned at;
    const wc_run_t *r = run_of(idx, &at);
    if (!r) return "";
    const char *p = &wc_text[r->text];
    return p + strlen(p) + 1u + strlen(p + strlen(p) + 1u) + 1u;   /* after the number's and the name's */
}

/* ---- the list of lists ---- */
static const char *const categories[] = { "CB radio", "Walkie-talkies", "Marine", "Weather and time", "Ham radio", "Aviation" };   /* gen.py's CATEGORIES */
#define CATEGORIES (sizeof categories / sizeof categories[0])
static const char *const kinds[CATEGORIES] = { "CB", "Handheld", "Marine", "Weather", "Ham", "Aviation" };   /* beside a list's name */
static const char *const areas[WC_AREAS] = { "N America", "", "Europe", "Asia", "Oceania", "S America", "Africa" };
#define AMERICAS (1u << WC_NORTH_AMERICA | 1u << WC_SOUTH_AMERICA)

const char *wc_category(unsigned c) { return c < CATEGORIES ? categories[c] : ""; }

static bool in_region(uint8_t region, unsigned s) { return region < 8u && (wc_sets[s].regions >> region & 1u) != 0u; }

unsigned wc_page(uint8_t region, uint8_t line[WC_PAGE_MAX])
{
    unsigned n = 0;
    line[n++] = WC_P_MINE;
    line[n++] = WC_P_REGION;
    for (unsigned s = 0; s < wc_nsets; s++) if (in_region(region, s)) line[n++] = (uint8_t)s;
    if (n == 2u) n = 1u;                              /* no region set: no group of its own */
    for (unsigned c = 0; c < CATEGORIES; c++) {
        const unsigned head = n++;
        line[head] = (uint8_t)(WC_P_HEAD + c);
        for (unsigned s = 0; s < wc_nsets; s++) if (wc_sets[s].category == c && !in_region(region, s)) line[n++] = (uint8_t)s;
        if (n == head + 1u) n = head;
    }
    return n;
}

void wc_note(uint8_t region, uint8_t set, char out[WC_NOTE])
{
    out[0] = 0;
    if (set >= wc_nsets) return;
    const wc_set_t *w = &wc_sets[set];
    const size_t name = strlen(&wc_text[w->name]), room = name < WC_LINE ? WC_LINE - name : 0u;
    if (w->flag != WC_FLAG_NONE) { snprintf(out, WC_NOTE, "%s", w->flag == WC_FLAG_ENDED ? "no longer in use" : "digital only"); return; }
    bool twin = !in_region(region, set);
    for (unsigned s = 0; !twin && s < wc_nsets; s++) twin = s != set && wc_sets[s].name == w->name && in_region(region, s);
    if (!twin) {
        const char *k = w->category < CATEGORIES ? kinds[w->category] : "";
        if (strlen(k) <= room) snprintf(out, WC_NOTE, "%s", k);
        return;
    }
    const char *a1 = NULL, *a2 = NULL;                /* its areas, the last two */
    unsigned n = 0;
    for (unsigned a = 0; a < WC_AREAS; a++) if (w->areas >> a & 1u) { n++; a1 = a2; a2 = areas[a]; }
    if (n == 0u || n > 2u) return;                    /* most of the world: nothing to tell apart */
    if (w->areas == AMERICAS) { a1 = NULL; a2 = "Americas"; }
    if (a1 && strlen(a1) + 1u + strlen(a2) <= room) snprintf(out, WC_NOTE, "%s+%s", a1, a2);
    else if (strlen(a2) <= room) snprintf(out, WC_NOTE, "%s", a2);
}

uint16_t wc_step(uint16_t idx, int delta)
{
    unsigned at;
    if (!run_of(idx, &at)) return idx;
    const int n = wc_sets[(idx >> 8) & 0x7Fu].channels;
    return (uint16_t)((idx & 0xFF00u) | (unsigned)((((idx & 0xFF) + delta) % n + n) % n));
}

void wc_last_set(uint16_t idx)
{
    unsigned at = 0;
    if (idx == WC_KEPT) return;                       /* already what the words hold */
    if (idx < CHAN_COUNT) { own_words(idx, wc_last); return; }
    const wc_run_t *r = run_of(idx, &at);
    const uint32_t hz = r ? r->rx_hz + at * r->step_hz : 0u;
    wc_last[0] = (uint16_t)hz;
    wc_last[1] = (uint16_t)(hz >> 16);
    wc_last[2] = r ? check_of(idx, r, at) : 0u;
}

uint16_t wc_last_find(void)
{
    if ((wc_last[2] & 7u) == LAST_OWN) {
        uint16_t w[WC_LAST_WORDS] = { 0 };
        if (wc_last[0] < CHAN_COUNT) own_words(wc_last[0], w);
        return w[2] != 0u && !memcmp(w, wc_last, sizeof w) ? wc_last[0] : WC_NONE;
    }
    if (!wc_has(WC_KEPT)) return WC_NONE;
    const uint32_t hz = last_hz();
    for (unsigned s = 0; s < wc_nsets; s++) {
        unsigned n = 0;
        for (unsigned k = 0; k < wc_sets[s].runs; k++) {
            const wc_run_t *r = &wc_runs[wc_sets[s].first_run + k];
            for (unsigned i = 0; i < r->count; i++, n++)
                if (r->rx_hz + i * r->step_hz == hz && WC_MODE(r->bits) == (wc_last[2] & 7u)
                    && check_of(WC_ADDR(s, n), r, i) == wc_last[2]) return WC_ADDR(s, n);
        }
    }
    return WC_KEPT;
}
