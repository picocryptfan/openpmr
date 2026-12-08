/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/aprsapp: distance and bearing, the texts, the station table (replacement,
 * ageing, newest first), the message store (ours and bulletins, repeats, unread) and frames filed.
 * Calls and places are made up. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aprsapp.h"
#include "aprsapp_rx.h"
#include "ax25.h"

static int failed, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void geo(int32_t a1, int32_t o1, int32_t a2, int32_t o2, uint32_t m_want, uint32_t tol, int deg_want)
{
    uint32_t m; uint16_t d;
    aa_dist_brg(a1, o1, a2, o2, &m, &d);
    CHECK((m > m_want ? m - m_want : m_want - m) <= tol, "dist %u want %u", (unsigned)m, (unsigned)m_want);
    if (deg_want >= 0) CHECK(abs((int)d - deg_want) <= 1 || abs((int)d - deg_want) >= 359, "brg %u want %d", (unsigned)d, deg_want);
}

static void test_geo_text(void)
{
    geo(44000000, -63000000, 45000000, -63000000, 111195, 60, 0);       /* a degree north */
    geo(45000000, -63000000, 44000000, -63000000, 111195, 60, 180);
    geo(0, 0, 0, 1000000, 111195, 60, 90);                               /* a degree east on the equator */
    geo(0, 0, 0, -1000000, 111195, 60, 270);
    geo(0, 179500000, 0, -179500000, 111195, 60, 90);                    /* across the date line */
    geo(44000000, -63000000, 44000899, -63000000, 100, 2, 0);            /* 100 m */
    geo(44000000, -63000000, 44000000, -63000000, 0, 0, -1);
    geo(44648800, -63575200, 42360100, -71058900, 654710, 100, 250);      /* a long way west-south-west: 654,710 m at 249.7 in double */
    CHECK(!strcmp(aa_compass(0), "N") && !strcmp(aa_compass(45), "NE") && !strcmp(aa_compass(348), "NNW")
          && !strcmp(aa_compass(349), "N") && !strcmp(aa_compass(12), "NNE") && !strcmp(aa_compass(270), "W"), "compass");
    char t[48];
    aa_dist_text(850, t, sizeof t);    CHECK(!strcmp(t, "850 m"), "%s", t);
    aa_dist_text(12345, t, sizeof t);  CHECK(!strcmp(t, "12.3 km"), "%s", t);
    aa_dist_text(99949, t, sizeof t);  CHECK(!strcmp(t, "99.9 km"), "%s", t);
    aa_dist_text(412300, t, sizeof t); CHECK(!strcmp(t, "412 km"), "%s", t);
    aa_age_text(5, t, sizeof t);    CHECK(!strcmp(t, "now"), "%s", t);
    aa_age_text(45, t, sizeof t);   CHECK(!strcmp(t, "45s"), "%s", t);
    aa_age_text(720, t, sizeof t);  CHECK(!strcmp(t, "12m"), "%s", t);
    aa_age_text(3900, t, sizeof t); CHECK(!strcmp(t, "1h05"), "%s", t);
    aa_grid(44648800, -63575200, t, sizeof t); CHECK(!strcmp(t, "FN84fp"), "grid %s", t);
    aa_grid(0, 0, t, sizeof t);                CHECK(!strcmp(t, "JJ00aa"), "grid %s", t);
    aa_grid(90000000, 180000000, t, sizeof t); CHECK(!strcmp(t, "RR99xx"), "grid %s", t);
    CHECK(aa_grid(91000000, 0, t, sizeof t) == 0 && !t[0], "grid out of range");
    aa_pos_text(44648800, -63575200, t, sizeof t); CHECK(!strcmp(t, "44.6488 N 63.5752 W"), "%s", t);
    aa_pos_text(-33856800, 151215300, t, sizeof t); CHECK(!strcmp(t, "33.8568 S 151.2153 E"), "%s", t);
    aa_symbol_text('/', '>', t, sizeof t);  CHECK(!strcmp(t, "car (/>)"), "%s", t);
    aa_symbol_text('\\', '#', t, sizeof t); CHECK(!strcmp(t, "digipeater (\\#)"), "%s", t);
    aa_symbol_text('/', '~', t, sizeof t);  CHECK(!strcmp(t, "/~"), "%s", t);
    aa_beacon_text(0, false, 0, t, sizeof t);  CHECK(!strcmp(t, "Beacon off"), "%s", t);
    aa_beacon_text(10, false, 0, t, sizeof t); CHECK(!strcmp(t, "Beacon 10 min, none sent yet"), "%s", t);
    aa_beacon_text(10, true, 200, t, sizeof t); CHECK(!strcmp(t, "Beacon 10 min, last 3m ago"), "%s", t);
}

static aa_store_t S;

static void test_stations(void)
{
    aa_init(&S);
    uint8_t o[AA_STATIONS];
    CHECK(aa_stations(&S, o) == 0, "empty");
    char c[12];
    const int32_t la = 44000000, lo = -63000000;
    for (unsigned i = 0; i < 25; i++) {
        snprintf(c, sizeof c, "VE1T%c-%u", 'A' + i, i % 16);
        aa_heard(&S, c, &la, &lo, '/', '>', "made up", "WIDE1-1*", 100 + i);
    }
    unsigned n = aa_stations(&S, o);
    CHECK(n == AA_STATIONS, "full %u", n);
    CHECK(!strcmp(S.st[o[0]].call, "VE1TY-8") && S.st[o[0]].heard == 124 && S.st[o[n - 1]].heard == 105, "newest first %s", S.st[o[0]].call);
    CHECK(aa_heard(&S, "VE1TA-0", NULL, NULL, 0, 0, NULL, NULL, 130) != NULL, "back");
    n = aa_stations(&S, o);
    CHECK(n == AA_STATIONS && !strcmp(S.st[o[0]].call, "VE1TA-0") && S.st[o[0]].has_pos == 0 && S.st[o[n - 1]].heard == 106,
          "the oldest replaced: %s %u", S.st[o[0]].call, (unsigned)S.st[o[n - 1]].heard);
    const int32_t la2 = 45000000;
    aa_heard(&S, "ve1ty-8", &la2, &lo, '/', '-', NULL, NULL, 131);   /* case does not count; the comment kept */
    n = aa_stations(&S, o);
    CHECK(n == AA_STATIONS && !strcmp(S.st[o[0]].call, "VE1TY-8") && S.st[o[0]].lat == la2 && S.st[o[0]].code == '-'
          && !strcmp(S.st[o[0]].comment, "made up"), "heard again");
    aa_heard(&S, "VE1TY-8", NULL, NULL, 0, 0, "status\x01 text", NULL, 132);   /* the position kept, the comment printable */
    CHECK(S.st[o[0]].lat == la2 && S.st[o[0]].has_pos && !strcmp(S.st[o[0]].comment, "status text"), "%s", S.st[o[0]].comment);
    aa_expire(&S, 106 + AA_MAX_AGE_S - 1);
    CHECK(aa_stations(&S, o) == AA_STATIONS, "none old yet");
    aa_expire(&S, 107 + AA_MAX_AGE_S);
    CHECK(aa_stations(&S, o) == AA_STATIONS - 2, "two aged out: %u", aa_stations(&S, o));
    aa_expire(&S, 132 + AA_MAX_AGE_S);
    CHECK(aa_stations(&S, o) == 0, "all aged out");
    CHECK(aa_heard(&S, "", NULL, NULL, 0, 0, NULL, NULL, 1) == NULL, "no call");

    aa_row_t r;
    aa_station_t st = { .call = "VE1XX-7", .comment = "Mobile", .lat = 45000000, .lon = -63000000, .heard = 10, .has_pos = 1, .table = '/', .code = '>' };
    aa_station_row(&st, true, 44000000, -63000000, 70, &r);
    CHECK(!strcmp(r.call, "VE1XX-7") && !strcmp(r.where, "111 km N") && !strcmp(r.age, "1m") && !strcmp(r.comment, "Mobile"), "row %s %s", r.where, r.age);
    aa_station_row(&st, false, 0, 0, 70, &r);
    CHECK(!strcmp(r.where, "no GPS fix"), "row %s", r.where);
    aa_pair_t d[AA_DETAIL_ROWS];
    CHECK(aa_detail_rows(&st, true, 44000000, -63000000, 12, d) == AA_DETAIL_ROWS, "detail rows");
    CHECK(!strcmp(d[1].value, "45.0000 N 63.0000 W") && !strcmp(d[2].value, "FN85ma") && !strcmp(d[3].value, "111 km at 000 (N)")
          && !strcmp(d[4].value, "direct") && !strcmp(d[5].value, "car (/>)") && !strcmp(d[6].value, "now") && !strcmp(d[7].value, "Mobile"),
          "detail %s|%s|%s|%s|%s|%s", d[1].value, d[2].value, d[3].value, d[4].value, d[5].value, d[6].value);
    st.has_pos = 0; st.comment[0] = 0;
    aa_station_row(&st, true, 0, 0, 70, &r);
    aa_detail_rows(&st, false, 0, 0, 200, d);
    CHECK(!strcmp(r.where, "no position") && !strcmp(d[1].value, "none heard") && !strcmp(d[6].value, "3m ago") && !strcmp(d[7].value, "-"), "no position");
}

static void test_messages(void)
{
    aa_init(&S);
    uint8_t o[AA_MSGS];
    CHECK(aa_message(&S, "VE1AA", "VE1ABC-9", "Hello", "12", "VE1ABC-9", 10) == 1, "to us");
    CHECK(aa_message(&S, "VE1AA", "VE1ABC", "Hello", "13", "VE1ABC-9", 11) == -1, "another SSID");
    CHECK(aa_message(&S, "VE1AA", "BLN1", "Net tonight", "", "VE1ABC-9", 12) == 1, "bulletin");
    CHECK(aa_message(&S, "VE1AA", "BLN", "x", "", "VE1ABC-9", 12) == -1 && aa_bulletin("BLN1WX") && !aa_bulletin("BLUE"), "bulletin names");
    CHECK(aa_message(&S, "VE1AA", "ve1abc-9", "Hello", "12", "VE1ABC-9", 13) == 0, "a repeat");
    CHECK(aa_message(&S, "VE1AA", "BLN1", "Net tonight", "", "VE1ABC-9", 14) == 0, "a repeated bulletin");
    CHECK(aa_message(&S, "VE1AA", "BLN1", "Net moved", "", "", 15) == 1, "a new bulletin, no call set");
    CHECK(aa_message(&S, "VE1AA", "VE1ABC-9", "x", "", "", 15) == -1, "no call set: none to us");
    CHECK(aa_unread(&S) == 3 && aa_messages(&S, o) == 3, "three %u", aa_unread(&S));
    CHECK(!strcmp(S.msg[o[0]].text, "Net moved") && !strcmp(S.msg[o[1]].text, "Net tonight") && !strcmp(S.msg[o[2]].id, "12"), "newest first");
    aa_seen(&S);
    CHECK(aa_unread(&S) == 0, "seen");
    char t[16];
    for (unsigned i = 0; i < 12; i++) { snprintf(t, sizeof t, "n%u", i); aa_message(&S, "VE1BB", "VE1ABC-9", t, t, "VE1ABC-9", 100 + i); }
    CHECK(aa_messages(&S, o) == AA_MSGS && aa_unread(&S) == AA_MSGS && !strcmp(S.msg[o[0]].text, "n11") && !strcmp(S.msg[o[AA_MSGS - 1]].text, "n2"),
          "the oldest replaced: %s", S.msg[o[AA_MSGS - 1]].text);
}

static size_t frame(uint8_t *out, const char *src, const char *path, const char *info)
{
    struct ax25_frame f;
    if (!ax25_ui(&f, "APZ171", src, path, (const uint8_t *)info, strlen(info))) return 0;
    return ax25_encode(&f, out, AX25_FRAME_MAX);
}

static void test_rx(void)
{
    aa_init(&S);
    uint8_t b[AX25_FRAME_MAX], o[AA_STATIONS];
    size_t n = frame(b, "VE1PA-9", "WIDE1-1,WIDE2-1", "!4438.93N/06334.51W>Mobile, made up");
    CHECK(n > 0 && aa_rx(&S, b, n, "VE1ABC-9", 50) == AA_RX_POSITION, "position");
    CHECK(aa_stations(&S, o) == 1 && S.st[o[0]].has_pos && abs(S.st[o[0]].lat - 44648833) < 20 && abs(S.st[o[0]].lon + 63575167) < 20
          && S.st[o[0]].code == '>' && !strcmp(S.st[o[0]].comment, "Mobile, made up") && !strcmp(S.st[o[0]].path, "WIDE1-1,WIDE2-1"),
          "filed %ld %ld %s", (long)S.st[o[0]].lat, (long)S.st[o[0]].lon, S.st[o[0]].path);
    n = frame(b, "VE1PA-9", NULL, ">071200zOn the air");
    CHECK(aa_rx(&S, b, n, "VE1ABC-9", 60) == AA_RX_STATUS && !strcmp(S.st[o[0]].comment, "On the air") && S.st[o[0]].has_pos
          && !S.st[o[0]].path[0], "status %s", S.st[o[0]].comment);
    n = frame(b, "VE1PB", NULL, ":VE1ABC-9 :Hello there{7");
    CHECK(aa_rx(&S, b, n, "VE1ABC-9", 61) == AA_RX_MESSAGE && aa_unread(&S) == 1 && !strcmp(S.msg[0].from, "VE1PB")
          && !strcmp(S.msg[0].text, "Hello there") && !strcmp(S.msg[0].id, "7"), "message %s", S.msg[0].text);
    CHECK(aa_rx(&S, b, n, "VE1ABC-9", 62) == AA_RX_OTHER && aa_unread(&S) == 1, "the same again");
    n = frame(b, "VE1PB", NULL, ":VE1ABC-9 :ack7");
    CHECK(aa_rx(&S, b, n, "VE1ABC-9", 63) == AA_RX_OTHER && aa_messages(&S, o) == 1, "an ack");
    n = frame(b, "VE1PC-7", "WIDE1-1*", "`c51!oM>/]\"4W}");
    CHECK(aa_rx(&S, b, n, "VE1ABC-9", 64) == AA_RX_OTHER && aa_stations(&S, o) == 3 && !S.st[o[0]].has_pos
          && !strcmp(S.st[o[0]].call, "VE1PC-7") && !strcmp(S.st[o[0]].path, "WIDE1-1*"), "Mic-E: listed %s", S.st[o[0]].path);
    CHECK(aa_rx(&S, b, 5, "VE1ABC-9", 65) == AA_RX_NONE && S.frames == 6, "a bad frame %u", (unsigned)S.frames);
}

int main(void)
{
    test_geo_text();
    test_stations();
    test_messages();
    test_rx();
    printf("test_aprsapp: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
