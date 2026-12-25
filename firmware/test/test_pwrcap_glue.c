/* watts-fix: power in watts against every cap that can come down during a key-up, and every way to turn it down.
 * test_pwrfloor_glue.c's harness, with the TX protection's own hold (PROT_FNS) and its tick's own cap and step-down
 * (PROT_TICK), cut out of pmr171_txprotect_glue.c, in place of the stand-ins; STORE_LOAD is ui_configuration.c's lines
 * that read the settings and then the power.  Ends with a long made-up use at random: 0 over is the pass. */
#define main floor_main
#include "test_pwrfloor_glue.c"
#undef main

static void Pmr171TxProtect_PaOff(void) { }
static void CwGen_AbortSending(void) { }
static void CwGen_DropKept(void) { }
#define Pmr171Meters_TxLastKey(k, ms, f, known, c) ((void)(k), (void)(ms), (void)(f), (void)(known), (void)(c))
static void tick(uint8_t step_max, int power_min)   /* one Pmr171TxProtect_Tick, its caps from the test */
{
    const uint32_t freq = dial, ms = 0;
    txpr_in_t in = { .keyed = ts.txrx_mode == TRX_MODE_TX };
    txpr_out_t out = { .step_max = step_max, .power_min = power_min != 0, .hold_next = power_min != 0 };
#include PROT_TICK
}

static void UiConfiguration_ReadConfigEntries(bool d, bool i) { (void)d; (void)i; pmr171_pwr_store = WATTSET_BUILT | 35u; }
static bool UiConfiguration_NeedsDefaultIndex(void) { return false; }
static void Pmr171Expander_ApplyAnswer(void) { }
static void load(void)
{
    const bool load_eeprom_defaults = false;
#include STORE_LOAD
}

static float at_step(uint8_t s)     /* step s's drive on the dial's band, as a cap at s gives it */
{
    float f = 0, fo = 0;
    uint8_t other;
    const uint8_t bi = Pmr171EepromCal_TxBandIndex(dial, &other), e = Pmr171EepromCal_StepInEffect(s, ts.dmod_mode == DEMOD_FM);
    CHECK(eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, bi, pmr171_txcal.range, e, &f) == 1);
    if (other != EEPROMCAL_NO_BAND && eepromcal_hfp_factor(EEPROMCAL_MODEL_PMR171, 2, &pmr171_hfp, other, pmr171_txcal.range, e, &fo) && fo < f)
        f = fo;
    return f;
}
static float as_set(void)           /* the drive of the power set, no cap */
{
    float f = 0;
    pwrtab_drive_t d;
    uint16_t set;
    CHECK(tx_factor(dial, Pmr171EepromCal_StepInEffect(RadioManagement_PowerStepSet(), ts.dmod_mode == DEMOD_FM), 0, &f, &d, &set) == 1);
    return f;
}
static void table(bool filled)      /* the user's own power table, every band */
{
    static const uint8_t s[5] = { 5, 10, 15, 20, 25 };
    static const uint16_t w[5] = { 10, 45, 100, 160, 230 };
    memset(pmr171_pwrtab, 0xFF, sizeof pmr171_pwrtab);
    const pwrtab_model_t *m = pwrtab_model(EEPROMCAL_MODEL_PMR171, 2);
    for (uint8_t b = 0; filled && b < EEPROMCAL_HFP_SLOTS; b++) {
        const int r = pwrtab_row(m, b);
        for (unsigned i = 0; r >= 0 && i < 5u; i++) pmr171_pwrtab[r][i] = pwrtab_pack(s[i], w[i]);
    }
}
static void rx(void)                /* unkeyed, cool, nothing held */
{
    ts.txrx_mode = TRX_MODE_RX;
    ts.tune = 0; tuning = false;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    tick(30, 0);
    CHECK(level_cap == 0u && !step.stepped);
}
static void key(void) { (void)key_up(); ts.txrx_mode = TRX_MODE_TX; }

#define EACH(range, i, mode) for (uint8_t range = 0; range < 2u; range++) for (unsigned i = 0; i < NB; i++) for (uint8_t mode = DEMOD_USB; mode <= DEMOD_DIGI; mode++)
#define PUT(R, I, M) do { pmr171_txcal.range = (R); dial = bands[I]; ts.dmod_mode = (M); } while (0)
static const uint16_t dws[] = { 10, 20, 50, 100, 150, 200 };
#define ND (sizeof dws / sizeof dws[0])

/* the PA temperature's and the duty budget's caps come down in one key-up; the power is back at the unkey */
static void caps_down(void)
{
    static const uint8_t caps[] = { 30, 20, 15, 10, 4, 1 };
    unsigned n = 0, over = 0, back = 0, prot = 0;
    for (unsigned t = 0; t < 2u; t++) {
        table(t != 0u);
        EACH(range, i, mode) for (unsigned w = 0; w < ND; w++) {
            PUT(range, i, mode);
            rx();
            pmr171_watt_w = 20;
            if (!can_w(dws[w])) continue;
            CHECK(set_w(dws[w]) == NULL);
            const uint8_t lvl = ts.power_level;
            key();
            const float f0 = ts.tx_power_factor;
            n++;
            unsigned o = 0;
            for (unsigned c = 0; c < sizeof caps; c++) {
                tick(caps[c], 0);
                o += ts.tx_power_factor > at_step(caps[c]) || ts.tx_power_factor > f0;
            }
            over += o != 0u;
            ts.txrx_mode = TRX_MODE_RX;
            tick(30, 0);
            back += ts.power_level != lvl || ts.tx_power_factor != f0 || key_up() != f0;   /* the drive too, at the unkey */
            /* a cap over the step kept beside the watts: the level never moves, the drive does, and back */
            key(); tick(10, 0);
            over += ts.tx_power_factor > at_step(10);
            ts.txrx_mode = TRX_MODE_RX;
            tick(30, 0);
            back += ts.power_level != lvl || ts.tx_power_factor != f0;
            /* the hold on the lowest step from the start of a key-up */
            tick(30, 1); key(); tick(30, 1);
            over += ts.tx_power_factor > at_step(1);
            ts.txrx_mode = TRX_MODE_RX;
            tick(30, 0);
            back += ts.power_level != lvl || ts.tx_power_factor != f0 || key_up() != f0;   /* the drive too, at the unkey */
            /* Watt protection, its one setter (pmr171_uiapps_glue.c): never under the watts in use, keyed or not */
            prot += (txpr_watt_refused(5, pmr171_pwr_w, note, sizeof note) != NULL) != (dws[w] > 50u);
        }
    }
    table(false); rx();
    printf("caps coming down keyed: %u key-ups, over %u, not back at the unkey %u, the watt protection let under the watts %u\n", n, over, back, prot);
    CHECK(n > 1600u && over == 0u && back == 0u && prot == 0u);
}

/* one step down from watts never drives more: every figure up to 3 W and some over, Low power as an older build left it too */
static void one_down(void)
{
    unsigned n = 0, more = 0, stay = 0;
    rx(); pmr171_watt_w = 20;
    for (unsigned t = 0; t < 2u; t++) {
        table(t != 0u);
        EACH(range, i, mode) for (uint16_t dw = t ? 10u : 1u; dw <= 200u; dw = (uint16_t)(dw < 30u ? dw + 1u : dw + 17u)) {
            PUT(range, i, mode);
            if (!can_w(dw)) continue;
            CHECK(set_w(dw) == NULL);
            pmr171_low_power = dw & 1u;
            const float f = key_up();
            const uint8_t s = RadioManagement_PowerStepSet();
            CHECK(RadioManagement_SetPowerStep(s > 1u ? (uint8_t)(s - 1u) : 1u));
            const float g = key_up();
            n++;
            if (g > f && more++ < 8u) printf("  range %u %.2f MHz mode %u, %.1f W: step %u to one down drives %.4f for %.4f\n", range, dial / 1e6, mode, dw / 10.0, s, (double)g, (double)f);
            stay += pmr171_pwr_w == dw;
        }
    }
    table(false); pmr171_low_power = 1;
    printf("one step down from watts: %u, more power %u, watts kept %u\n", n, more, stay);
    CHECK(n > 4000u && more == 0u);
}

/* a sweep, the carrier for an outside tuner and a tune as the TX power: never over the watts set, each as the carrier it is */
static void sweeps(void)
{
    unsigned n = 0, over = 0, low = 0, chan = 0, old = 0;
    rx();
    for (unsigned t = 0; t < 2u; t++) {
        table(t != 0u);
        EACH(range, i, mode) for (uint16_t dw = t ? 10u : 1u; dw <= 200u; dw = (uint16_t)(dw < 30u ? dw + 1u : dw + 7u)) {
            PUT(range, i, mode);
            uint16_t set;
            pmr171_watt_w = 20;
            if (!can_w(dw)) continue;
            CHECK(set_w(dw) == NULL);
            const uint8_t sws = Pmr171Tuner_SweepStep(dial, dial), car = keyup_step(dial, 25);   /* picked in the mode in use */
            ts.dmod_mode = DEMOD_CW;                        /* and keyed in CW */
            tuning = true;
            const float most = key_up();                    /* TUNE as the TX power: the watts set, as a carrier */
            tuning = false;
            const float f = tune_up(sws, &set), g = tune_up(car, &set);
            ts.dmod_mode = mode;
            n++;
            if ((f > most || g > most) && (dw >= 10u ? over++ : low++) < 4u)
                printf("  range %u %.2f MHz mode %u table %u, %.1f W: sweep %.4f, carrier %.4f for %.4f\n", range, dial / 1e6, mode, t, dw / 10.0, (double)f, (double)g, (double)most);
            /* a channel's watts over the watt protection: held to it, on the user's own table too */
            Pmr171EepromCal_PutChan(wattset_chan_byte(200), 3, 0);
            pmr171_watt_w = 5;
            const float c = key_up();
            if (can_w(50)) { CHECK(set_w(50) == NULL); chan += c != key_up(); }
            if (t != 0u && can_w(50)) {         /* and watts an older build stored, without this build's mark */
                const float five = key_up();
                pmr171_pwr_w = 200u; pmr171_pwr_built = 0u;
                old += key_up() > five;
                CHECK(set_w(50) == NULL);
            }
            pmr171_watt_w = 20;
        }
    }
    table(false);
    printf("sweeps and carriers: %u, over the watts from 1 W up %u, under 1 W %u; a channel's watts over the protection %u, an older build's %u\n", n, over, low, chan, old);
    CHECK(n > 4000u && over == 0u && chan == 0u && old == 0u && low == 0u);
}

static uint32_t seed = 20261225u;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }

/* everything at random: the drive is never over any cap, the watt protection, nor the power as it was set */
static void at_random(void)
{
    static const uint8_t cap_v[] = { 30, 30, 25, 20, 15, 12, 10, 7, 5, 3, 1 };
    unsigned over = 0, ticks = 0, keyed = 0, tight = 0, rise = 0;
    bool own = false;                                       /* the user's own table: under 1 W its key-up is refused */
    rx();
    for (unsigned k = 0; k < 60000u; k++) {
        if (k % 500u == 0u) table(own = rnd(3) == 0u);
        volts = rnd(3) ? 11.0f + (float)rnd(40) / 10.0f : 0.0f;
        PUT((uint8_t)rnd(2), rnd(NB), (uint8_t)rnd(DEMOD_DIGI + 1u));
        pmr171_watt_w = (uint8_t)(1u + rnd(25));
        refuse_ok = true;
        switch (rnd(4)) {
        case 0: (void)RadioManagement_SetPowerStep((uint8_t)(1u + rnd(30))); break;
        case 1: Pmr171EepromCal_PutChan((uint8_t)(WATTSET_CHAN_BIT | rnd(WATTSET_CHAN_N)), (uint8_t)(1u + rnd(25)), 0); break;
        default: (void)set_w((uint16_t)(1u + rnd(200))); break;
        }
        if (!can_w(pmr171_pwr_w) || (own && pmr171_pwr_w != 0u && pmr171_pwr_w < 10u)) continue;   /* 10 m FM too: no key-up */
        refuse_ok = false;
        uint8_t cap = rnd(4) ? 30u : cap_v[rnd(sizeof cap_v)];
        tick(cap, 0);
        key();
        keyed++;
        float was = ts.tx_power_factor;
        int low = 0;
        for (unsigned m = 1u + rnd(8); m; m--) {            /* a cap holds or comes down while keyed */
            const uint8_t c0 = cap;
            bool raised = false;
            const uint8_t cn = cap_v[rnd(sizeof cap_v)];
            if (rnd(2) && cn < cap) cap = cn;
            tight += cap < c0;
            low |= rnd(20) == 0u;
            const uint8_t ww = (uint8_t)(1u + rnd(25));
            if (rnd(6) == 0u && txpr_watt_refused(ww, pmr171_pwr_w, note, sizeof note) == NULL) pmr171_watt_w = ww;
            switch (rnd(12)) {                              /* the power touched while keyed */
            case 0: raised = set_w((uint16_t)(own ? 10u + rnd(191) : 1u + rnd(200))) == NULL; break;
            case 1: raised = RadioManagement_SetPowerStep((uint8_t)(1u + rnd(30))); break;
            case 2: RadioManagement_SetPowerLevel(&band_any, (power_level_t)ts.power_level); break;
            default: break;
            }
            tick(cap, low);
            ticks++;
            const float f = ts.tx_power_factor, a = pmr171_pwr_built || step.stepped ? 1.0f : as_set();
            float p = 1.0f;
            if (pmr171_pwr_built && Pmr171EepromCal_PwrWOn(dial)) p = as_set();   /* the figure, held to the watt protection now */
            const bool bad = f > at_step(low ? 1u : cap) || f > p || f > a;
            if (bad && over++ < 8u)
                printf("  over: range %u %.2f MHz mode %u, %u dW, step %u, cap %u, protection %u W: %.4f, cap's %.4f, set's %.4f\n", pmr171_txcal.range,
                       dial / 1e6, ts.dmod_mode, pmr171_pwr_w, RadioManagement_PowerStepSet(), low ? 1u : cap, pmr171_watt_w, (double)f, (double)at_step(low ? 1u : cap), (double)p);
            if (!raised && f > was && rise++ < 6u)
                printf("  rise: range %u %.2f MHz mode %u own %u, %u dW, step %u, cap %u of %u low %d stepped %d saved %u, protection %u W: %.4f after %.4f\n", pmr171_txcal.range, dial / 1e6,
                       ts.dmod_mode, own, pmr171_pwr_w, RadioManagement_PowerStepSet(), cap, c0, low, step.stepped, step.saved, pmr171_watt_w, (double)f, (double)was);
            was = f;
        }
        ts.txrx_mode = TRX_MODE_RX;
        tick(30, 0);
        CHECK(!step.stepped && level_cap == 0u);
    }
    table(false); volts = 0; pmr171_watt_w = 20;
    printf("at random: %u key-ups, %u ticks, %u caps coming down keyed, over %u, a rise nobody asked for %u\n", keyed, ticks, tight, over, rise);
    CHECK(keyed > 40000u && tight > 10000u && over == 0u && rise == 0u);
}

uint16_t Pmr171Tuner_ReadStep(uint32_t hz, uint8_t *step);
int main(void)
{
    ts.band = &band_any;
    pmr171_board.model = pmr171_rfpath_model = EEPROMCAL_MODEL_PMR171;
    pmr171_board.a = 2;
    pmr171_hfp.row_ok = pmr171_hfp.b_ok = 1u;
    for (unsigned k = 0; k < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; k++) pmr171_hfp.row[k] = 100u;
    memset(blank, 0xFF, sizeof blank);
    pmr171_watt_w = 20; pmr171_low_power = 1;
    tn.lay = tun_layout(EEPROMCAL_MODEL_PMR171, 2);
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    caps_down();
    one_down();
    sweeps();
    at_random();
    pmr171_pwr_w = 150u; pmr171_pwr_built = 0u;             /* a settings load: the power as the store has it, not as it was */
    load();
    CHECK(pmr171_pwr_w == 35u && pmr171_pwr_built == 1u);
    printf("pwrcap glue: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
