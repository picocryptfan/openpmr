/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/acall: the count, the delay, each end, the field fill, an empty field
 * refused and the TX check refusing. */
#include "acall.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static struct acl_cfg cfg;
static struct cwt_fields fl;

static void setup(void)
{
    acl_defaults(&cfg);
    strcpy(cfg.text[0], "CQ DE {CALL} {CALL} K");
    strcpy(cfg.text[1], "{CALL} {GRID} NR {NR}");
    strcpy(cfg.text[4], "TEST");
    fl.call = "VE1ABC"; fl.grid = "FN74"; fl.utc_min = 0; fl.serial = 7;
}

static void test_defaults(void)
{
    acl_defaults(&cfg);
    CHECK(cfg.count == 1 && cfg.delay_s == 3 && cfg.mode == ACL_CW && cfg.on == 0x0F);
    cfg.count = 0; cfg.delay_s = 200; cfg.mode = 9;
    acl_clamp(&cfg);
    CHECK(cfg.count == 1 && cfg.delay_s == 60 && cfg.mode == ACL_CW);
    cfg.count = 1000;
    acl_clamp(&cfg);
    CHECK(cfg.count == 99);
}

/* COUNT sends, DELAY in receive between them, then done. */
static void test_count_delay(void)
{
    setup();
    cfg.count = 3; cfg.delay_s = 5;
    struct acl_run r;
    CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NONE);
    CHECK(strcmp(r.text, "CQ DE VE1ABC VE1ABC K") == 0);
    CHECK(acl_sent(&r, 0, &fl) == ACL_A_NONE);
    int sends = 1;
    uint32_t t = 1000, back = 0;
    for (; t < 60000 && acl_running(&r); t += 100) {
        const bool busy = t < 3000 || (t >= back && t < back + 2000 && back);   /* each send 2 s */
        const enum acl_act a = acl_poll(&r, &cfg, busy, &fl, t);
        if (r.phase == ACL_P_WAIT && t == 3000) CHECK(acl_wait_left_ms(&r, t) == 5000);
        if (a == ACL_A_SEND) {
            sends++;
            CHECK(t - (back ? back + 2000 : 3000) >= 5000);   /* never before DELAY in receive */
            CHECK(t - (back ? back + 2000 : 3000) < 5100);
            back = t;
            CHECK(acl_sent(&r, 0, &fl) == ACL_A_NONE);
        }
    }
    CHECK(sends == 3);
    CHECK(!acl_running(&r) && r.end == ACL_E_DONE && r.n == 3);
    /* busy holds the next send off however long it lasts */
    setup();
    cfg.count = 2; cfg.delay_s = 1;
    CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NONE);
    for (t = 0; t < 100000; t += 100) CHECK(acl_poll(&r, &cfg, true, &fl, t) == ACL_A_NONE);
    CHECK(r.phase == ACL_P_SEND && r.n == 1);
}

/* Each cause ends the run, in the send and in the wait, and nothing more is sent. */
static void test_ends(void)
{
    static const enum acl_end why[] = { ACL_E_KEY, ACL_E_PTT, ACL_E_TRIP, ACL_E_TXTIMER, ACL_E_MODE, ACL_E_BAND, ACL_E_LEAVE, ACL_E_DROP };
    for (unsigned w = 0; w < sizeof why / sizeof why[0]; w++)
        for (int in_wait = 0; in_wait < 2; in_wait++) {
            setup();
            cfg.count = 5; cfg.delay_s = 1;
            struct acl_run r;
            CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NONE);
            (void)acl_sent(&r, 0, &fl);
            if (in_wait) { (void)acl_poll(&r, &cfg, false, &fl, 0); CHECK(r.phase == ACL_P_WAIT); }
            CHECK(acl_stop(&r, why[w]) == ACL_A_STOP);
            CHECK(!acl_running(&r) && r.end == why[w]);
            CHECK(acl_end_text(why[w])[0] != 0);
            for (uint32_t t = 0; t < 20000; t += 100) CHECK(acl_poll(&r, &cfg, false, &fl, t) == ACL_A_NONE);
            CHECK(acl_stop(&r, ACL_E_KEY) == ACL_A_NONE && r.end == why[w]);
        }
}

/* Fields filled at each send's time; {NR} steps per send. */
static void test_fields(void)
{
    setup();
    cfg.count = 2; cfg.delay_s = 1;
    struct acl_run r;
    CHECK(acl_start(&r, &cfg, 1, &fl) == ACL_E_NONE);
    CHECK(strcmp(r.text, "VE1ABC FN74 NR 007") == 0);
    (void)acl_sent(&r, 0, &fl);
    CHECK(fl.serial == 8);
    (void)acl_poll(&r, &cfg, false, &fl, 0);
    fl.grid = "FN75";
    CHECK(acl_poll(&r, &cfg, false, &fl, 1000) == ACL_A_SEND);
    CHECK(strcmp(r.text, "VE1ABC FN75 NR 008") == 0);
    /* a slot with no fields keeps the serial */
    setup(); cfg.on |= 0x10;
    CHECK(acl_start(&r, &cfg, 4, &fl) == ACL_E_NONE && strcmp(r.text, "TEST") == 0);
    (void)acl_sent(&r, 0, &fl);
    CHECK(fl.serial == 7);
}

/* An empty {CALL} or {GRID}, an empty, off or missing slot: refused, nothing to send. */
static void test_refused_fields(void)
{
    struct acl_run r;
    setup(); fl.call = "";
    CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NOCALL && !acl_running(&r) && r.text[0] == 0);
    setup(); fl.grid = "  ";
    CHECK(acl_start(&r, &cfg, 1, &fl) == ACL_E_NOGRID && !acl_running(&r));
    setup(); fl.grid = NULL;
    CHECK(acl_start(&r, &cfg, 1, &fl) == ACL_E_NOGRID);
    setup();
    CHECK(acl_start(&r, &cfg, 2, &fl) == ACL_E_EMPTY);
    CHECK(acl_start(&r, &cfg, 4, &fl) == ACL_E_OFF);   /* slot 5 is off by default */
    CHECK(acl_start(&r, &cfg, 8, &fl) == ACL_E_SLOT);
    CHECK(strcmp(acl_end_text(ACL_E_NOCALL), "Set your callsign first") == 0);
    /* the grid cleared mid-run: the next send is refused and the run ends */
    setup(); cfg.count = 3;
    CHECK(acl_start(&r, &cfg, 1, &fl) == ACL_E_NONE);
    (void)acl_sent(&r, 0, &fl);
    (void)acl_poll(&r, &cfg, false, &fl, 0);
    fl.grid = "";
    CHECK(acl_poll(&r, &cfg, false, &fl, 5000) == ACL_A_STOP && r.end == ACL_E_NOGRID && !acl_running(&r));
}

/* The TX check refusing a send ends the run with its reason. */
static void test_tx_refused(void)
{
    setup(); cfg.count = 3; cfg.delay_s = 1;
    struct acl_run r;
    CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NONE);
    CHECK(acl_sent(&r, 4, &fl) == ACL_A_STOP);
    CHECK(!acl_running(&r) && r.end == ACL_E_REFUSED && r.reason == 4);
    for (uint32_t t = 0; t < 20000; t += 100) CHECK(acl_poll(&r, &cfg, false, &fl, t) == ACL_A_NONE);
    /* refused on a repeat */
    CHECK(acl_start(&r, &cfg, 0, &fl) == ACL_E_NONE);
    (void)acl_sent(&r, 0, &fl);
    (void)acl_poll(&r, &cfg, false, &fl, 0);
    CHECK(acl_poll(&r, &cfg, false, &fl, 1000) == ACL_A_SEND);
    CHECK(acl_sent(&r, 2, &fl) == ACL_A_STOP && r.end == ACL_E_REFUSED && r.n == 2);
}

static void test_lines(void)
{
    setup();
    char b[64];
    acl_slot_line(&cfg, 0, b, sizeof b);
    CHECK(strcmp(b, "1 on  CQ DE {CALL} {CALL} K") == 0);
    acl_slot_line(&cfg, 2, b, sizeof b);
    CHECK(strcmp(b, "3 on  INPUT") == 0);
    acl_slot_line(&cfg, 4, b, sizeof b);
    CHECK(strcmp(b, "5 off TEST") == 0);
    struct acl_run r;
    cfg.count = 4; cfg.delay_s = 10;
    (void)acl_start(&r, &cfg, 0, &fl);
    acl_state_line(&r, 0, b, sizeof b);
    CHECK(strcmp(b, "Slot 1: sending 1 of 4") == 0);
    (void)acl_poll(&r, &cfg, false, &fl, 100);
    acl_state_line(&r, 2200, b, sizeof b);
    CHECK(strcmp(b, "Slot 1: sent 1 of 4, next in 8 s") == 0);
    (void)acl_stop(&r, ACL_E_PTT);
    acl_state_line(&r, 0, b, sizeof b);
    CHECK(strcmp(b, "Stopped: PTT") == 0);
}

int main(void)
{
    test_defaults();
    test_count_delay();
    test_ends();
    test_fields();
    test_refused_fields();
    test_tx_refused();
    test_lines();
    printf(fails ? "acall: %d failed\n" : "acall: all passed\n", fails);
    return fails != 0;
}
