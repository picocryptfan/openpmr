/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/fmapp: the RADIO app's keys, presets, saved rows,
 * screen rows, the TX hand-over and the bus rule (no FM transfer after a key-up starts). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fmapp.h"
#include "fmchip.h"
#include "expander.h"
#include "settings.h"
#include "uikeys.h"
#include "simbus.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void test_keys(void)
{
    CHECK(fa_preset_of_digit(1) == 0 && fa_preset_of_digit(9) == 8 && fa_preset_of_digit(0) == 9 && fa_preset_of_digit(10) == -1);
    fa_cmd_t c = fa_key(UK_TURN, 0, -3);
    CHECK(c.op == FA_OP_STEP && c.val == -3);
    c = fa_key(UK_UD, 0, 1);  CHECK(c.op == FA_OP_SEEK && c.val == 1);
    c = fa_key(UK_UD, 0, -2); CHECK(c.op == FA_OP_SEEK && c.val == -1);
    c = fa_key(UK_LR, 0, 1);  CHECK(c.op == FA_OP_VOL && c.val == 1);
    c = fa_key(UK_NUM, 0, 0); CHECK(c.op == FA_OP_RECALL && c.val == 9);
    c = fa_key(UK_NUM, 1, 4); CHECK(c.op == FA_OP_STORE && c.val == 3);
    c = fa_key(UK_ENC, 0, 0); CHECK(c.op == FA_OP_NONE);
    c = fa_key(UK_TURN, 0, 0); CHECK(c.op == FA_OP_NONE);
    c = fa_unpack(fa_pack((fa_cmd_t){ FA_OP_STEP, -5 }));
    CHECK(c.op == FA_OP_STEP && c.val == -5);
    CHECK(fa_step(10800, 1) == 8750 && fa_step(8750, -1) == 10800 && fa_step(9380, 2) == 9400 && fa_step(0, 0) == 8750);
}

static void test_presets(void)
{
    fa_saved_t s = { 9380, 6, { 0 } };
    char m[48] = "";
    /* recall of an empty preset: nothing tuned, the message says how to store */
    unsigned d = fa_apply(&s, fa_key(UK_NUM, 0, 3), m, sizeof m);
    CHECK(d == FA_DO_MSG && s.freq == 9380 && !strcmp(m, "Preset 3 is empty: hold 3 to store"));
    /* a long press stores the station; a press recalls it from another station */
    d = fa_apply(&s, fa_key(UK_NUM, 1, 3), m, sizeof m);
    CHECK(d == FA_DO_MSG && s.preset[2] == 9380 && !strcmp(m, "93.8 MHz stored in preset 3"));
    s.freq = 10110;
    d = fa_apply(&s, fa_key(UK_NUM, 1, 0), m, sizeof m);
    CHECK(s.preset[9] == 10110 && !strcmp(m, "101.1 MHz stored in preset 0"));
    d = fa_apply(&s, fa_key(UK_NUM, 0, 3), m, sizeof m);
    CHECK(d == (FA_DO_TUNE | FA_DO_MSG) && s.freq == 9380 && !strcmp(m, "Preset 3: 93.8 MHz"));
    CHECK(fa_preset_of_freq(&s, 9380) == 2 && fa_preset_of_freq(&s, 10110) == 9 && fa_preset_of_freq(&s, 9000) == -1);
    /* an out-of-band preset value (the Settings row's knob below 87.5 MHz) counts as empty */
    s.preset[4] = 50;
    d = fa_apply(&s, fa_key(UK_NUM, 0, 5), m, sizeof m);
    CHECK(d == FA_DO_MSG && s.freq == 9380);
    /* the knob steps and wraps; volume clamps to 0-15 and says nothing when it can't move */
    d = fa_apply(&s, fa_key(UK_TURN, 0, -2), m, sizeof m);
    CHECK(d == FA_DO_TUNE && s.freq == 9360);
    s.vol = 15;
    CHECK(fa_apply(&s, fa_key(UK_LR, 0, 1), m, sizeof m) == 0 && s.vol == 15);
    CHECK(fa_apply(&s, fa_key(UK_LR, 0, -20), m, sizeof m) == FA_DO_VOL && s.vol == 0);
    CHECK(fa_apply(&s, fa_key(UK_UD, 0, -1), m, sizeof m) == FA_DO_SEEK);
}

static char *slurp(const char *path)
{
    static char buf[2][400000];
    static int k;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = buf[k++ & 1];
    const size_t n = fread(b, 1, sizeof buf[0] - 1, f);
    fclose(f);
    b[n] = 0;
    return b;
}
static long define_of(const char *t, const char *name)   /* the first "#define name value" */
{
    char pat[96];
    snprintf(pat, sizeof pat, "#define %s", name);
    for (const char *p = strstr(t, pat); p; p = strstr(p + 1, pat))
        if (p[strlen(pat)] == ' ' || p[strlen(pat)] == '\t')
            return strtol(p + strlen(pat), NULL, 0);
    return -1;
}
static int ids_with(const char *t, long v)   /* how many EEPROM_ ids have the value v */
{
    int n = 0;
    for (const char *p = strstr(t, "#define EEPROM_"); p; p = strstr(p + 1, "#define EEPROM_")) {
        const char *q = p + 8;
        while (*q && *q != ' ' && *q != '\t' && *q != '\n') q++;
        char *e;
        const long x = strtol(q, &e, 0);
        if (e != q && x == v && strncmp(p, "#define EEPROM_FIRST_UNUSED", 27)) n++;
    }
    return n;
}
/* Saved: the Broadcast FM group holds the on/off, the station and the volume (ids 513, 514);
 * the store keeps the ten presets (515-522, 814-815; 675-676 before apps-join), each its own id below EEPROM_FIRST_UNUSED,
 * each read and written by UHSDR's settings save (ui_configuration.c's ConfigEntry rows) */
static void test_saved(void)
{
    unsigned g = ST_GROUPS - 1;
    CHECK(!strcmp(st_groups[g].name, "Broadcast FM"));
    CHECK(st_table[ST_R_FM_FREQ].key == 513 && st_table[ST_R_FM_FREQ].group == g
          && st_table[ST_R_FM_FREQ].lo == FA_FREQ_MIN && st_table[ST_R_FM_FREQ].hi == FA_FREQ_MAX);
    CHECK(st_table[ST_R_FM_VOL].key == 514 && st_table[ST_R_FM_VOL].group == g && st_table[ST_R_FM_VOL].hi == FA_VOL_MAX);
    CHECK(st_table[ST_R_FM_ON].group == g && ST_R_FM_VOL == ST_ROWS - 1);
    char *h = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h");
    char *c = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c");
    CHECK(h && c);
    if (!h || !c) return;
    const long first_unused = define_of(h, "EEPROM_FIRST_UNUSED"), p1 = define_of(h, "EEPROM_PMR171_FM_PRESET");
    const long id[FA_PRESETS] = { p1, p1 + 1, p1 + 2, p1 + 3, p1 + 4, p1 + 5, p1 + 6, p1 + 7,
                                  define_of(h, "EEPROM_PMR171_FM_PRESET_9"), define_of(h, "EEPROM_PMR171_FM_PRESET_10") };
    CHECK(p1 == 515 && id[8] == 814 && id[9] == 815 && first_unused == 1016 && define_of(h, "EEPROM_PMR171_PWRTAB_MARK") == 995 && define_of(h, "EEPROM_PMR171_PWR_W") == 989 && define_of(h, "EEPROM_PMR171_METER_SCALE") == 988 && define_of(h, "EEPROM_PMR171_APP_USE_7") == 991);   /* tune-outside: 1013 Hold TUNE; pwr-watts: 989 the power in watts; sb-poweroff: 992-994 the sideband picks; keyer-ui-2: 991 the apps 14 and 15 use counts (989-990 claimed by open branches); meter-fit-2: 988 the power meter scale (876 not read), 964-987 left for the tuner memory; */   /* pwr-table: 880-963 the power table; pa-temp-limit: 878 the PA temp limit (877 left for tuner-stock-search); tx-meter: 876 the power meter scale; power-steps-2: 816 the power-steps marker; usb-control: 817 the USB control setting; dead-settings: 818 the handset mark, 819-825 the apps use counts; small-fixes: 826-873 the modes' last frequencies, 874-875 daylight time and clock seconds */
    for (unsigned i = 0; i < FA_PRESETS; i++) {
        char row[96];
        CHECK(id[i] > 0 && id[i] < first_unused && ids_with(h, id[i]) == (i < 8 && i ? 0 : 1));
        if (i < 8) snprintf(row, sizeof row, "EEPROM_PMR171_FM_PRESET + %u, &pmr171_fm_presets[%u]", i, i);
        else snprintf(row, sizeof row, "EEPROM_PMR171_FM_PRESET_%u, &pmr171_fm_presets[%u]", i + 1, i);
        CHECK(strstr(c, row) != NULL);
        if (!strstr(c, row)) printf("  no store row: %s\n", row);
    }
    for (long v = 516; v <= 522; v++)   /* presets 2-8 are the PRESET define + n: no other id on them */
        CHECK(ids_with(h, v) == 0);
}

static void test_rows(void)
{
    fa_row_t r[FA_ROWS];
    fa_screen_t in = { 1, 0, 0, 0, 42, 1, 6, 9380, 2 };
    CHECK(fa_rows(&in, r) == FA_ROWS);
    CHECK(!strcmp(r[0].value, "93.8 MHz  P3") && !strcmp(r[1].value, "Playing") && !strcmp(r[2].value, "RSSI 42 of 127")
          && !strcmp(r[3].value, "Stereo") && !strcmp(r[4].value, "6 of 15"));
    in = (fa_screen_t){ 0, 0, 0, FA_E_CHIP, 0, 0, 6, 10110, -1 };
    fa_rows(&in, r);
    CHECK(!strcmp(r[0].value, "101.1 MHz") && !strcmp(r[1].value, "No FM chip found") && !strcmp(r[2].value, "-"));
    in.err = FA_E_STUCK; /* the close given up on a dead bus (fmchip_share_stuck) */
    fa_rows(&in, r);
    CHECK(!strcmp(r[1].value, "Bus stuck: turn off to retry"));
}

/* The TX hand-over and the bus rule, on the real chip driver (a logging bus) and the real
 * audio route (the simulated expanders) */
static int seq, fm_last, fm_n, keyed_at;
static uint16_t chipreg[16];
static int f_write(void *c, uint8_t a, const uint8_t *d, size_t n)
{
    (void)c; (void)a;
    fm_last = ++seq; fm_n++;
    if (n == 3) chipreg[d[0] & 15] = (uint16_t)(d[1] << 8 | d[2]);
    return 0;
}
static int f_read(void *c, uint8_t a, const uint8_t *w, size_t wl, uint8_t *d, size_t n)
{
    (void)c; (void)a; (void)wl;
    fm_last = ++seq; fm_n++;
    const uint16_t v = w[0] == FMCHIP_R_ID ? 0x5804 : w[0] == FMCHIP_R_STATUS ? (uint16_t)(FMCHIP_STC | FMCHIP_ST) : chipreg[w[0] & 15];
    if (n >= 2) { d[0] = (uint8_t)(v >> 8); d[1] = (uint8_t)v; }
    return 0;
}
static const fmchip_bus_t fbus = { f_write, f_read, NULL };
static fmchip_t fm;
static expander_t rex;
static fmchip_route_t froute;
static int fm_open, close_fails;
static int o_is_open(void *u) { (void)u; return fm_open; }
static void o_close(void *u)   /* as the glue's fm_close: 02h = 0, then the route back */
{
    (void)u;
    if (fm.state != FMCHIP_OFF) (void)fmchip_stop(&fm);
    if (!close_fails && fmchip_route_close(&froute, &rex)) fm_open = 0;
}
static const fa_tx_ops_t ops = { o_is_open, o_close, NULL };
static void key_up(void)   /* the key-up's first expander write takes this place in the order (the simulated expanders
                             * are the receive-only image's: they refuse TX-side bits, so nothing more is written) */
{
    keyed_at = ++seq;
}
static void fm_reset(int open)
{
    sim_reset(1);
    memset(&rex, 0, sizeof rex); memset(&froute, 0, sizeof froute); memset(chipreg, 0, sizeof chipreg);
    CHECK(expander_start(&rex, &bus) == 0);
    seq = fm_last = fm_n = keyed_at = close_fails = 0;
    fm_open = 0;
    fmchip_init(&fm, &fbus);
    if (!open) return;
    uint32_t t = 0;
    CHECK(fmchip_start(&fm, t, 9380, 6) == FMCHIP_OK);
    for (int i = 0; i < 100; i++) fmchip_tick(&fm, t += 10);
    CHECK(fmchip_route_open(&froute, &rex, fmchip_audio_for(6, 1)) == 0);
    fm_open = 1;
}

static void test_tx_handover(void)
{
    /* FM off: the request goes on at once, and no FM transfer is made */
    fm_reset(0);
    CHECK(fa_tx_handover(&ops) == 0 && fm_n == 0);
    /* FM playing: closed first (02h = 0, the audio lines back), then the key-up */
    fm_reset(1);
    const uint16_t ex0_open = expander_output(&rex, 0);
    CHECK(rex.fm_audio && (ex0_open & 0x0400));
    CHECK(fa_tx_handover(&ops) == 0);
    CHECK(!fm_open && chipreg[FMCHIP_R_CTRL] == 0 && fm.state == FMCHIP_OFF);
    CHECK(!rex.fm_audio && !(expander_output(&rex, 0) & 0x0400));
    key_up();
    /* the bus rule: every FM transfer ended before the key-up's first expander write, and the
     * chip, now off, sends nothing however often the main loop ticks it */
    for (uint32_t t = 2000; t < 4000; t += 10) fmchip_tick(&fm, t);
    CHECK(fm_last > 0 && fm_last < keyed_at);
    /* a close that can't finish: refused, FM keeps its lines, nothing keys up */
    fm_reset(1);
    close_fails = 1;
    CHECK(fa_tx_handover(&ops) == 1 && fm_open && rex.fm_audio);
    CHECK(fa_tx_handover(NULL) == 1);
}

int main(void)
{
    test_keys();
    test_presets();
    test_saved();
    test_rows();
    test_tx_handover();
    if (failures) { printf("test_fmapp: %d failed\n", failures); return 1; }
    printf("test_fmapp: ok\n");
    return 0;
}
