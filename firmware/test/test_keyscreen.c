/* test_keyscreen: the Keys screen's flow over a RAM store, and that the passphrase and
 * the master are wiped (test values only). */
#include <stdbool.h>
#include "keyscreen.h"
#include "uikeys.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t store[KEYSLOT_COUNT][KEYSLOT_REC];
static int put(void *ctx, uint8_t slot, const uint8_t rec[KEYSLOT_REC]) { (void)ctx; memcpy(store[slot], rec, KEYSLOT_REC); return 0; }
static int get(void *ctx, uint8_t slot, uint8_t rec[KEYSLOT_REC]) { (void)ctx; memcpy(rec, store[slot], KEYSLOT_REC); return store[slot][0] ? 1 : 0; }
static const struct keyslot_io io = { put, get, NULL };

static bool has(const void *hay, size_t n, const uint8_t *m)   /* 4 bytes of m in a row */
{
    const uint8_t *h = hay;
    for (size_t i = 0; i + 4 <= n; i++)
        for (size_t j = 0; j + 4 <= 32; j++)
            if (!memcmp(h + i, m + j, 4)) return true;
    return false;
}
static bool zero(const void *p, size_t n) { const uint8_t *b = p; for (size_t i = 0; i < n; i++) if (b[i]) return false; return true; }

static ks_state_t s;
static uint32_t t = 1000;
static void tap(int k) { ks_press(&s, UK_NUM, 0, k, t, &io); t += 100; }
static void pause_(void) { t += KS_MT_MS; ks_poll(&s, KS_SLICE, t, &io); }

int main(void)
{
    ks_open(&s, &io);
    CHECK(s.page == KS_LIST && !s.slot[0].present);
    CHECK(ks_press(&s, UK_TURN, 0, 1, t, &io) == KS_A_DRAW && s.sel == 1);
    CHECK(ks_press(&s, UK_TURN, 0, 9, t, &io) == KS_A_DRAW && s.sel == 2);
    ks_press(&s, UK_TURN, 0, -1, t, &io);
    CHECK(ks_press(&s, UK_ENC, 0, 0, t, &io) == KS_A_DRAW && s.page == KS_ENTRY && s.field == 0);
    /* net name "AB": 2, then 2 2 after the letter closed */
    tap(2); pause_(); tap(2); tap(2); pause_();
    CHECK(s.net_len == 2 && !strcmp(s.net, "AB"));
    /* passphrase "hi a": 4 4, 4 4 4, 0, 2 */
    CHECK(ks_press(&s, UK_UD, 0, -1, t, &io) == KS_A_FIELD && s.field == 1);
    tap(4); tap(4); pause_(); tap(4); tap(4); tap(4);
    char sh[KS_PASS_MAX + 1];
    ks_pass_shown(&s, sh, sizeof sh);
    CHECK(!strcmp(sh, "*i"));             /* the open letter only */
    pause_();
    ks_pass_shown(&s, sh, sizeof sh);
    CHECK(!strcmp(sh, "**"));
    tap(0); pause_(); tap(2); tap(2); tap(2); tap(2); tap(2); pause_();   /* 2 five times wraps to 'a' */
    CHECK(s.pass_len == 4 && !memcmp(s.pass, "hi a", 4));
    ks_press(&s, UK_LR, 0, -1, t, &io);   /* delete, then type 'a' again */
    CHECK(s.pass_len == 3);
    tap(2); pause_();
    uint8_t want[32];
    CHECK(crypt_master(want, (const uint8_t *)"hi a", 4, (const uint8_t *)"AB", 2) == 0);
    CHECK(ks_press(&s, UK_MENU, 0, 0, t, &io) == KS_A_DRAW && s.page == KS_MAKING);
    CHECK(zero(s.pass, sizeof s.pass) && s.pass_len == 0);   /* wiped once the run starts */
    const uint32_t l0 = s.left;
    CHECK(l0 >= CRYPT_ITERATIONS - 1 && l0 <= CRYPT_ITERATIONS && ks_percent(&s) == 0);
    CHECK(ks_poll(&s, KS_SLICE, t, &io) == KS_A_PROGRESS && s.left == l0 - KS_SLICE);
    CHECK(ks_press(&s, UK_TURN, 0, 1, t, &io) == KS_A_MSG && s.page == KS_MAKING);
    int r, n = 0;
    while ((r = ks_poll(&s, 5000, t, &io)) == KS_A_PROGRESS) n++;
    CHECK(r == KS_A_DRAW && s.page == KS_DONE && n == 39 && ks_percent(&s) == 100);
    CHECK(s.id == crypt_key_id(want));
    CHECK(s.slot[1].present && !strcmp(s.slot[1].net, "AB") && s.slot[1].id == s.id);
    CHECK(zero(&s.pb, sizeof s.pb));
    CHECK(!has(&s, sizeof s, want));       /* the master is in the store only */
    CHECK(has(store, sizeof store, want));
    CHECK(ks_press(&s, UK_MENU, 0, 0, t, &io) == KS_A_DRAW && s.page == KS_LIST);
    /* a stopped run stores nothing and wipes */
    ks_press(&s, UK_TURN, 0, 1, t, &io);
    CHECK(s.sel == 2);
    ks_press(&s, UK_ENC, 0, 0, t, &io);
    CHECK(s.net_len == 0);
    ks_press(&s, UK_MENU, 0, 0, t, &io);
    CHECK(s.page == KS_ENTRY && s.field == 1 && s.msg != NULL);   /* no passphrase */
    tap(9); pause_();
    ks_press(&s, UK_MENU, 0, 0, t, &io);
    ks_poll(&s, KS_SLICE, t, &io);
    CHECK(ks_press(&s, UK_MENU, 1, 0, t, &io) == KS_A_DRAW && s.page == KS_LIST);
    CHECK(zero(&s.pb, sizeof s.pb) && !s.slot[2].present);
    /* leaving the entry page wipes the passphrase */
    ks_press(&s, UK_ENC, 0, 0, t, &io);
    ks_press(&s, UK_UD, 0, 1, t, &io);
    tap(5); tap(6);
    ks_press(&s, UK_ENC, 1, 0, t, &io);
    CHECK(s.page == KS_LIST && zero(s.pass, sizeof s.pass));
    /* net names stop at 12; clear one slot; back to the grid */
    ks_press(&s, UK_ENC, 0, 0, t, &io);
    for (int i = 0; i < 13; i++) { tap(3); pause_(); }
    CHECK(s.net_len == 12 && s.msg != NULL);
    ks_leave(&s);
    s.sel = 1;
    CHECK(ks_press(&s, UK_NUM, 0, 0, t, &io) == KS_A_DRAW && !s.slot[1].present && !store[1][0]);
    const ua_pair_t *p;
    CHECK(ks_bar(&s, &p) == 4 && !strcmp(p[2].what, "clear"));
    CHECK(ks_press(&s, UK_MENU, 1, 0, t, &io) == KS_A_BACK);
    printf("test_keyscreen: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
