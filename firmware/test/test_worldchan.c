/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The world's channel lists (worldchan/wc_table.c): every run expanded again equals tools/worldchan/lists.tsv and
 * channels.tsv, line by line. The expanding here is the test's own, from worldchan.h's words, not gen.py's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "worldchan.h"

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
            total++;
            if (++inrun == r->count) { run++; inrun = 0; }
        }
        CHECK(n == w->channels && inrun == 0 && run == (unsigned)w->first_run + w->runs, "%s: its count", s[0]);
    }
    fclose(f);
    fclose(fl);
    CHECK(set == wc_nsets, "%u lists, the table has %u", set, (unsigned)wc_nsets);
    line = 0;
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
