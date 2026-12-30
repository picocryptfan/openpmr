/* watts-power-3: batch 11's own code (commit B11 in the Makefile, unpacked from git, not copied here) on the settings and
 * the channels this build stores: it never drives more than this build does for the same setting. B11_TEST is its own
 * test_pwrfloor_glue.c, for its stubs over its real drive code; B11_READ and B11_ROW its settings read and the power's
 * row; its chanui.c is linked. The figures are test_pwrfloor_glue's: range, Hz, mode, store, level, a channel's bytes 5
 * and 2, a filled power table, Low power, a cap's step, this build's drive; the first figure is its to_old's kind.
 * am-bench: AM in watts on a power table the user filled in is more here than in batch 11, on purpose: the whole figure's
 * drive, not a quarter's. Counted apart, with its own bound: never over what the row asks for, AM's peak at the drive
 * batch 11 gives a CW carrier for the same figure (both peak at the drive itself: pwrtab.c's ratios), under the same cap. Every other figure stays as strict.
 * full-power: an older build that held 80 m to 0.7262 of its step's drive (EEPROMCAL_CAP_80M, in its own header) gave less
 * there on purpose. What this build gives more is measured from that build's drive without its cap, and is that to the
 * rounding. Never more there is asked of its drive as it was.
 * watts-fix: test.13 and test.14 the same way, by their own code (pwr_old.sh), and each one's own stored powers here. */
#include <math.h>
#define main b11_main
#include B11_TEST
#undef main
#include "chanui.h"

static uint16_t stored;
static int ConfigStorage_ReadVariable(uint16_t addr, uint16_t *v) { (void)addr; *v = stored; return 0; }
#include B11_READ
enum { ConfigEntry_UInt16 };
#define EEPROM_PMR171_PWR_W 989
static const struct { int type, id; uint16_t *val; uint16_t def, min, max; } row =
#include B11_ROW
;

static chan_record_t rec;
static uint8_t ext[CHAN_EXT_SIZE] = { CHANUI_EXT_VERSION };
static void ld(uint16_t i, chan_record_t *r) { (void)i; *r = rec; }
static int st(uint16_t i, const chan_record_t *r) { (void)i; rec = *r; return 0; }
static uint8_t bandof(uint32_t hz) { (void)hz; return 1; }
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { (void)i; memcpy(e, ext, CHAN_EXT_SIZE); return true; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { (void)i; memcpy(ext, e, CHAN_EXT_SIZE); return 0; }
static const struct chan_backend BE = { ld, st, bandof, ldx, stx, NULL };

static float drive(uint8_t level)   /* a key-up at level */
{
    ts.power_level = level;
    radioManagement_SwitchTxRx_running = true;
    RadioManagement_SetPowerLevel(&band_any, (power_level_t)level);
    radioManagement_SwitchTxRx_running = false;
    return ts.tx_power_factor;
}

static void table(unsigned filled)      /* the harness's own, as test_pwrfloor_glue.c's old_table */
{
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint16_t ws[3][5] = { { 10, 45, 100, 160, 230 }, { 20, 80, 150, 200, 240 }, { 30, 100, 180, 220, 260 } };
    const uint16_t *w = ws[filled == 2u || filled == 3u ? filled - 1u : 0u];
    for (unsigned i = 0; i < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; i++) pmr171_hfp.row[i] = filled == 4u ? (i & 1u ? 70u : 130u) : 100u;
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    for (uint8_t b = 0; filled && b < EEPROMCAL_HFP_SLOTS; b++) {
        const int r = pwrtab_row(m, b);
        for (unsigned i = 0; r >= 0 && i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack(s[i], w[i]);
    }
}

/* this build's mode numbers (test_pwrfloor_glue.c) in the older harness's own */
static const uint8_t mode_of[] = { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };

int main(int argc, char **argv)
{
    FILE *in = argc > 1 ? fopen(argv[1], "r") : NULL;
    if (!in) { printf("pwr %s: no figures\n", OLD_NAME); return 1; }
    unsigned k, range, hz, mode, store, level, b, e2, own, low, cap, n[4] = { 0, 0, 0, 0 }, was = 0;
    unsigned step_more = 0, rest_more = 0, chan_more = 0, chan_step = 0, on = 0, none = 0, differ = 0, step_up = 0, step_there = 0, here = 0, shown = 0, am = 0, am_row = 0, am_over = 0, am_all = 0, guard = 0;
    const bool same = strcmp(OLD_NAME, "b11") == 0;     /* batch 11 is the build to match: AM took the step set there (am-level), more than test.14 */
    unsigned guard_lo = 99, guard_hi = 0, freed = 0;
    float f, guard_most = 0;
    tn.lay = tun_layout(EEPROMCAL_MODEL_PMR171, 2);
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_hfp.row_ok = pmr171_hfp.b_ok = 1u;
    pmr171_watt_w = 20;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    table(0);
    chan_init(&BE);
    chanui_power_steps(true);
    while (fscanf(in, "%u %u %u %u %u %u %u %u %u %u %u %f", &k, &range, &hz, &mode, &store, &level, &b, &e2, &own, &low, &cap, &f) == 12 && k < 4u && mode < 7u) {
        n[k]++;
        if (own != was) table(was = own);
        pmr171_txcal.range = (uint8_t)range; dial = hz; ts.dmod_mode = mode_of[mode]; pmr171_low_power = (uint8_t)low;
        stored = (uint16_t)store;
        pmr171_pwr_w = 77;
        UiReadSettingEEPROM_UInt16(row.id, row.val, row.def, row.min, row.max, false);
        held = cap ? (int)(PMR171_POWER_STEPS - cap) : 0; stepped = cap != 0u;
        const float d = drive((uint8_t)level);
        float up = d;                                   /* what this build may give at most */
#ifdef EEPROMCAL_CAP_80M
        const bool m80 = hz >= 3500000u && hz < 5351500u;     /* the band's slot in the ALL plan */
        if (m80) up = d / EEPROMCAL_CAP_80M;
        if (m80 && fabsf(f - up) <= 1e-6f * up) up = f;
        freed += m80 && f > d;
#endif
        const bool row_w = k == 2u && own && pmr171_pwr_w != 0u && ts.dmod_mode == DEMOD_AM;    /* am-bench's */
        if (row_w) {
            ts.dmod_mode = DEMOD_CW;
            float ask = drive((uint8_t)level);
#ifdef EEPROMCAL_CAP_80M
            if (m80) ask = ask / EEPROMCAL_CAP_80M * 1.000001f;
#endif
            ts.dmod_mode = DEMOD_AM;
            am_all++;
            am_row += f > up;
            am_over += f > ask;
        }
        held = stepped = 0;
        if (k == 2u) {                                  /* what this older build gave for what it stored */
            CHECK(pmr171_pwr_w == store);
            if (row_w) continue;
            if (f > up && (same || ts.dmod_mode != DEMOD_AM) && shown++ < 4u) printf("  range %u %u Hz mode %u, %u dW, step %u, table %u, Low power %u: here %.4f, there %.4f\n", range, hz, mode, store, 30u - level, own, low, (double)f, (double)d);
            if (f > up) (same || ts.dmod_mode != DEMOD_AM) ? here++ : am++;
            continue;
        }
        on += pmr171_pwr_w != 0u;                       /* the figure read as a step: its mark is out of the row's range */
        step_more += k == 0u && d > f;
        rest_more += k == 3u && d > f;                  /* count-freeze: the step kept once what the watts rest on changed */
        if (k == 3u && d > f && rest_more < 5u) printf("  range %u %u Hz mode %u, store %u, step %u, table %u: here %.4f, there %.4f\n", range, hz, mode, store, 30u - level, own, (double)f, (double)d);
        /* window-guard: on range 1's 17 and 12 m a steady carrier inside the half-frequency window goes to its lower edge */
        const float lv = ts.dmod_mode == DEMOD_CW ? 1.0f : ts.dmod_mode == DEMOD_FM ? 0.875f : ts.dmod_mode == DEMOD_DIGI ? 1.037f : 0.0f;
        const float top = range != 1u ? 0.0f : hz >= 18068000u && hz <= 18168000u ? 0.1089f : hz >= 24890000u && hz <= 24990000u ? 0.0990f : 0.0f;
        const bool guarded = k == 1u && f < d && f * lv > 0.0791f && f * lv < 0.0793f && d * lv > 0.0792f && d * lv < top;
        guard += guarded;
        if (guarded && d / f > guard_most) guard_most = d / f;
        if (guarded && low && !cap && 30u - level < guard_lo) guard_lo = 30u - level;     /* as a save leaves them: Low power on */
        if (guarded && low && !cap && 30u - level > guard_hi) guard_hi = 30u - level;
        step_there += k == 1u && d > f && !guarded;     /* count-freeze: a step set here, on a radio put back: no more there */
        differ += k == 1u && up != f && !guarded;
        if (k == 1u && f > up) (same || ts.dmod_mode != DEMOD_AM) ? step_up++ : am++;   /* a step: more here than there */
        none += !(d > 0);                               /* it does drive: nothing refused */
        pmr171_pwr_w = 0;
        if (k != 0u) continue;
        ext[CHANUI_EXT_STEP] = (uint8_t)b; ext[CHANUI_EXT_POWER] = (uint8_t)e2;
        const uint8_t s = chanui_ext_step(0);
        chan_step += s < 1u || s > PMR171_POWER_STEPS;
        if (s) chan_more += drive((uint8_t)(PMR171_POWER_STEPS - s)) > f;
    }
    fclose(in);
    const bool bad = n[0] < 9000u || n[1] < 25000u || n[2] < 25000u || n[3] < 5000u || on || none || step_more || rest_more || guard_most > 1.22f || chan_more || chan_step || here || step_up || step_there || am_over || am_all < 3000u || (same && (differ || !guard)) || failures;
    printf("pwr %s: %u powers stored here: read as watts %u, more there %u, no drive %u, a channel's more %u, a channel with no step %u; "
           "%u steps: not the same %u, more here %u, more there %u; %u of its own powers here: more %u; AM, more here since batch 11: %u; AM in watts on a filled table: %u, more here %u, over the row's own %u%s\n",
           OLD_NAME, n[0], on, step_more, none, chan_more, chan_step, n[1], differ, step_up, step_there, n[2], here, am, am_all, am_row, am_over, bad ? " FAILED" : "");
    printf("pwr %s: %u powers whose table, rows or Watt protection changed after they were set: more there %u\n", OLD_NAME, n[3], rest_more);
    printf("pwr %s: %u steps, %u to %u, held at a drive window's lower edge here on 17 and 12 m, power range 1: there up to %.3f times the drive\n",
           OLD_NAME, guard, guard_lo, guard_hi, (double)guard_most);
    printf("pwr %s: %u powers on 80 m more here, by its cap of 80 m there and no more\n", OLD_NAME, freed);
    return bad;
}
