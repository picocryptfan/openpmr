/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The world's channel lists (worldchan/wc_table.c): every run expanded again equals tools/worldchan/lists.tsv and
 * channels.tsv, line by line. The expanding here is the test's own, from worldchan.h's words, not gen.py's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "worldchan.h"
#include "cat_proto.h"
#include "memmap.h"

static int fails, checks, line;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (++fails < 20) { printf("FAIL channel line %d: ", line); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static const char *const cats[] = { "CB radio", "Walkie-talkies", "Marine", "Weather and time", "Ham radio", "Aviation" };
static const char *const modes[] = { "NFM", "FM", "AM", "USB", "LSB", "CW" };
static const char *const regions[] = { "", "1", "2", "3", "CA", "US" };
static const char *const areas[] = { "na", "all", "eu", "as", "oc", "sa", "af" };
static const char *const flags[] = { "", "digital", "ended" };

static void fill(char *out, size_t size, const char *p, unsigned no)
{
    size_t n = 0;
    out[0] = 0;
    for (; *p != 0; p++) {
        if (*p >= 1 && *p <= 4) n += (size_t)snprintf(out + n, size - n, "%0*u", (int)*p, no);
        else n += (size_t)snprintf(out + n, size - n, "%c", *p);
        if (n >= size) { printf("FAIL: text too long\n"); exit(1); }
    }
}

/* the reader: the same row through wc_get, and found again after a start */
static void reader(unsigned set, unsigned n, const char *no, const char *name, uint32_t rx, uint32_t tx, unsigned mode, const char *tone, int data)
{
    static const uint8_t cat[] = { CAT_M_NFM, CAT_M_WFM, CAT_M_AM, CAT_M_USB, CAT_M_LSB, CAT_M_CWR };
    const uint16_t a = WC_ADDR(set, n);
    char num[WC_NO_LEN + 1], nm[CHAN_NAME_LEN + 1] = "";
    CHECK(wc_is(a) && wc_has(a), "no channel at %04X", a);
    const chan_record_t c = *wc_get(a);
    memcpy(nm, c.name, CHAN_NAME_LEN);
    wc_number(a, num);
    CHECK(!strcmp(num, no) && !strcmp(nm, name), "read as %s %s", num, nm);
    CHECK(c.rx_hz == rx && c.tx_hz == tx && !!(c.flags & CHAN_FLAG_SPLIT) == (tx != rx), "read on %lu / %lu", (unsigned long)c.rx_hz, (unsigned long)c.tx_hz);
    CHECK(c.rx_mode == cat[mode] && c.tx_mode == cat[mode] && c.filter_path == 0, "read in mode %u", c.rx_mode);
    CHECK(memmap_tone_dhz(c.tx_ctcss) == (tone[0] == '-' ? 0u : (unsigned)(atof(tone) * 10.0 + 0.5)) && c.rx_ctcss == 0, "read with tone %u", (unsigned)c.tx_ctcss);
    CHECK(!!(c.flags & CHAN_FLAG_SKIP) == data && !(c.flags & CHAN_FLAG_TX_OFF), "flags %08lX", (unsigned long)c.flags);
    wc_last_set(a);
    CHECK(wc_last_find() == a, "after a start: %04X, not %04X", wc_last_find(), a);
    wc_last[2] ^= 8u;                                 /* a list that changed: its frequency and mode */
    const uint16_t k = wc_last_find();
    CHECK(k == WC_KEPT || (wc_is(k) && wc_get(k)->rx_hz == rx && wc_get(k)->rx_mode == cat[mode]), "a changed row: %04X", k);
    wc_last[2] ^= 8u;
    CHECK(wc_get(WC_KEPT)->rx_hz == rx && wc_get(WC_KEPT)->tx_hz == rx && wc_get(WC_KEPT)->rx_mode == cat[mode], "kept");
}

/* A word of the table that reads as an odd address in flash bank 2 would look like a function's to the layout check */
static void words(const void *p, size_t n, const char *what)
{
    for (size_t i = 0; i + 4 <= n; i += 4) {
        uint32_t v;
        memcpy(&v, (const uint8_t *)p + i, 4);
        CHECK(v < 0x08100000u || v >= 0x08180000u || !(v & 1u), "%s + %u looks like an address: %08lX", what, (unsigned)i, (unsigned long)v);
    }
}

static int row(FILE *f, char *l, int size, char **c, int n)
{
    if (fgets(l, size, f) == NULL) return 0;
    l[strcspn(l, "\n")] = 0;
    for (int i = 0; i < n; i++) {
        if (l == NULL) { printf("FAIL: columns\n"); exit(1); }
        c[i] = l;
        if ((l = strchr(l, '\t')) != NULL) *l++ = 0;
    }
    return 1;
}

int main(void)
{
    static char ll[1024], l[1024];
    char *s[8], *c[12];
    unsigned set = 0, run = 0;
    int total = 0;
    FILE *fl = fopen("../tools/worldchan/lists.tsv", "r"), *f = fopen("../tools/worldchan/channels.tsv", "r");
    if (fl == NULL || f == NULL || !row(fl, ll, sizeof ll, s, 8)) { printf("FAIL: no lists\n"); return 1; }
    while (row(fl, ll, sizeof ll, s, 8)) {
        if (s[0][0] == '#') continue;
        if (set >= wc_nsets) { printf("FAIL: a list the table lacks: %s\n", s[0]); return 1; }
        const wc_set_t *w = &wc_sets[set++];
        unsigned n = 0, inrun = 0;
        char mask[32] = "", where[32] = "";
        for (unsigned i = 0; i < WC_AREAS; i++) if (w->areas & (1u << i)) { if (where[0]) strcat(where, ","); strcat(where, areas[i]); }
        for (unsigned i = 1; i < 6; i++) if (w->regions & (1u << i)) { if (mask[0]) strcat(mask, ","); strcat(mask, regions[i]); }
        line = 1;
        CHECK(w->category < 6 && strcmp(cats[w->category], s[1]) == 0, "category %s", s[1]);
        CHECK(strcmp(&wc_text[w->name], s[2]) == 0, "list %s, not %s", &wc_text[w->name], s[2]);
        CHECK(strcmp(mask[0] ? mask : "-", s[5]) == 0, "%s: regions %s, not %s", s[0], mask, s[5]);
        CHECK(strcmp(where, s[4]) == 0, "%s: areas %s, not %s", s[0], where, s[4]);
        CHECK(w->flag <= WC_FLAG_ENDED && strcmp(flags[w->flag], s[6]) == 0, "%s: flag %s", s[0], s[6]);
        CHECK(w->first_run == run, "%s: first run", s[0]);
        rewind(f);
        while (row(f, l, sizeof l, c, 12)) {
            char no[16], name[32];
            line++;
            if (strcmp(c[0], s[0]) != 0) continue;
            if (n++ >= w->channels) break;
            const wc_run_t *r = &wc_runs[run];
            const char *t = &wc_text[r->text];
            const uint32_t rx = r->rx_hz + inrun * r->step_hz;
            const long second = c[4][0] ? atol(c[4]) : (long)rx;
            fill(no, sizeof no, t, r->first_no + inrun);
            fill(name, sizeof name, t + strlen(t) + 1, r->first_no + inrun);
            CHECK(strcmp(no, c[1]) == 0, "number %s, not %s", no, c[1]);
            CHECK(strcmp(name, c[2]) == 0 && strlen(name) <= 12, "name %s, not %s", name, c[2]);
            CHECK(strcmp(t + strlen(t) + 1 + strlen(t + strlen(t) + 1) + 1, c[7]) == 0, "place %s", c[7]);
            CHECK((long)rx == atol(c[3]), "%lu Hz, not %s", (unsigned long)rx, c[3]);
            CHECK((long)rx + r->split_hz == second && (r->split_hz != 0) == (c[4][0] != 0), "second frequency");
            CHECK(WC_MODE(r->bits) <= WC_CW && strcmp(modes[WC_MODE(r->bits)], c[5]) == 0, "mode %s", c[5]);
            CHECK(wc_tones[WC_TONE(r->bits)] == (c[6][0] == '-' ? 0u : (unsigned)(atof(c[6]) * 10.0 + 0.5)), "tone %s", c[6]);
            CHECK(!!(r->bits & WC_DATA) == (strcmp(c[9], "yes") == 0), "data %s", c[9]);
            CHECK(!!(r->bits & WC_UNSURE) == (strcmp(c[11], "no") == 0), "sure %s", c[11]);
            reader(set - 1, n - 1, no, name, rx, (uint32_t)second, WC_MODE(r->bits), c[6], strcmp(c[9], "yes") == 0);
            words(r, sizeof *r, "wc_runs");
            total++;
            if (++inrun == r->count) { run++; inrun = 0; }
        }
        CHECK(n == w->channels && inrun == 0 && run == (unsigned)w->first_run + w->runs, "%s: its count", s[0]);
    }
    fclose(f);
    fclose(fl);
    CHECK(set == wc_nsets, "%u lists, the table has %u", set, (unsigned)wc_nsets);
    line = 0;
    words(wc_sets, wc_nsets * sizeof wc_sets[0], "wc_sets");
    words(wc_order, wc_area_first[WC_AREAS], "wc_order");
    for (unsigned s = 0; s < 128; s++) for (unsigned n = 0; n < 256; n++) {   /* every address there can be */
        const uint16_t a = WC_ADDR(s, n);
        const int in = s < wc_nsets && n < wc_sets[s].channels;
        if (a == WC_KEPT || a == WC_NONE) continue;
        CHECK(wc_has(a) == in && (wc_get(a)->rx_hz != 0) == in, "address %04X", a);
        CHECK(!in || (wc_step(a, 1) == WC_ADDR(s, (n + 1) % wc_sets[s].channels) && wc_step(wc_step(a, -3), 3) == a), "steps from %04X", a);
        CHECK(in ? !strcmp(wc_title(a), &wc_text[wc_sets[s].name]) : wc_title(a)[0] == 0, "title of %04X", a);
    }
    wc_last_set(WC_NONE); CHECK(!wc_last[0] && !wc_last[1] && !wc_last[2] && wc_last_find() == WC_NONE && !wc_has(WC_KEPT), "none kept");
    wc_last_set(5); CHECK(!wc_last[0] && !wc_last[1] && !wc_last[2] && wc_last_find() == WC_NONE && !wc_has(WC_KEPT), "an empty one of the user's kept");   /* its slot is empty here */
    CHECK(wc_area_first[0] == 0, "the first area starts at 0");
    for (unsigned a = 0; a < WC_AREAS; a++) {       /* each area: its own lists, each once, by type */
        int in = 0, n = 0, lasttype = -1, lastset = -1;
        for (unsigned i = 0; i < wc_nsets; i++) in += (wc_sets[i].areas >> a) & 1;
        for (unsigned i = wc_area_first[a]; i < wc_area_first[a + 1]; i++, n++) {
            const int k = wc_order[i];
            CHECK(k < wc_nsets && ((wc_sets[k].areas >> a) & 1), "%s: list %d isn't its own", areas[a], k);
            CHECK(k > lastset && wc_sets[k].category >= lasttype, "%s: list %d out of order", areas[a], k);
            lastset = k;
            lasttype = wc_sets[k].category;
        }
        CHECK(n == in, "%s: %d lists, not %d", areas[a], n, in);
    }
    static const uint8_t opens[] = { WC_EVERYWHERE, WC_EUROPE, WC_SOUTH_AMERICA, WC_ASIA, WC_NORTH_AMERICA, WC_NORTH_AMERICA };   /* by TXP_REGION_* */
    CHECK(memcmp(wc_region_area, opens, sizeof opens) == 0, "the area each region opens on");
    printf("worldchan: %d channels, %u lists, %d checks, %d failed\n", total, set, checks, fails);
    return fails != 0;
}
