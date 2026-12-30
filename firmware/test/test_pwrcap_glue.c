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
static uint16_t hold_dw = TXPR_DW_ANY;      /* a hold in watts */
static void tick(uint8_t step_max, int power_min)   /* one Pmr171TxProtect_Tick, its caps from the test */
{
    const uint32_t freq = dial, ms = 0;
    txpr_in_t in = { .keyed = ts.txrx_mode == TRX_MODE_TX };
    txpr_out_t out = { .dw_max = hold_dw, .step_max = step_max, .power_min = power_min != 0, .hold_next = power_min != 0 };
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

/* the heat's 15, 10 and 5 W and the long sending's 4 W: on every band, range, supply and mode, by the built-in table and by the
 * user's own points, the drive under a hold is at most what those watts set give and at most what was asked, no more than a
 * step under it, and a power set under them isn't touched */
static void holds(void)
{
    static const uint16_t hs[] = { 150, 100, 50, 40 };
    unsigned n = 0, over = 0, low = 0, less = 0, back = 0, said = 0;
    rx(); pmr171_watt_w = 20; pmr171_low_power = 1;
    for (unsigned t = 0; t < 2u; t++) for (unsigned v = 0; v < 2u; v++) {
        table(t != 0u);
        EACH(range, i, mode) for (unsigned h = 0; h < 4u; h++) {
            PUT(range, i, mode); volts = v ? 13.8f : 12.0f;
            hold_dw = TXPR_DW_ANY; rx();
            if (!can_w(200) || !can_w(20)) continue;
            CHECK(set_w(hs[h]) == NULL);
            const float at = key_up();                  /* what the hold's watts give as a power set */
            const int edge = win.put > 0.0f && win.put < win.from;
            CHECK(set_w(20) == NULL);
            const float two = key_up();
            for (unsigned a = 0; a < 3u; a++) {         /* 20 W set, step 30, 2 W set */
                int8_t c;
                hold_dw = TXPR_DW_ANY; rx();
                if (a == 1u) CHECK(RadioManagement_SetPowerStep(30));
                else CHECK(set_w(a ? 20 : 200) == NULL);
                const uint8_t lvl = ts.power_level;
                const float full = key_up();
                hold_dw = hs[h];
                tick(20, 0);                            /* the step the row has beside the watts: not on a band whose watts are known */
                key(); tick(20, 0);
                const float f = ts.tx_power_factor;
                n++;
                if ((f > at * 1.0002f || f > full) && over++ < 6u)
                    printf("  over: range %u %.2f MHz mode %u table %u, %u dW held, set %u: %.4f for %.4f, %.4f full\n", range, dial / 1e6, mode, t, hs[h], a, (double)f, (double)at, (double)full);
                low += a < 2u && !edge && full >= at && f < at * 0.80f && !(win.put > 0.0f && win.put < win.from);
                less += a == 2u && (f != two || Pmr171EepromCal_HeldBy(dial, &c) != OPROTO_HELD_NO);
                said += a == 0u && f < full * 0.99f && win.put >= win.from && Pmr171EepromCal_HeldBy(dial, &c) == OPROTO_HELD_NO;
                ts.txrx_mode = TRX_MODE_RX;
                hold_dw = TXPR_DW_ANY; tick(30, 0);
                back += ts.power_level != lvl || key_up() != full;
            }
        }
    }
    table(false); rx();
    printf("holds in watts: %u key-ups, over the hold or the power set %u, over a step short of it %u, a lower power touched %u, no word %u, not back %u\n", n, over, low, less, said, back);
    CHECK(n > 5000u && over == 0u && low == 0u && less == 0u && back == 0u && said == 0u);
    /* no watts known: the row's own step */
    dial = 145000000u; CHECK(Pmr171EepromCal_DwStep(dial, 150u) == 0u);
    hold_dw = 150; tick(20, 0); CHECK(level_cap == PMR171_POWER_STEPS - 20u);
    hold_dw = TXPR_DW_ANY; dial = 7100000u; rx();
    CHECK(Pmr171EepromCal_DwStep(dial, 0u) == 0u);
    pmr171_txcal.ok = 0; CHECK(Pmr171EepromCal_DwStep(dial, 150u) == 0u); pmr171_txcal.ok = 1u;
    /* the watts, for the report */
    static const uint8_t bs[] = { 1, 3, 5, 6 };
    for (uint8_t r = 0; r < 2u; r++) for (unsigned h = 0; h < 4u; h++) {
        printf("  range %u, 13.8 V, CW, %.0f W held:", r, hs[h] / 10.0);
        for (unsigned b = 0; b < 4u; b++) {
            PUT(r, bs[b], DEMOD_CW); volts = 13.8f;
            const uint8_t s = Pmr171EepromCal_DwStep(dial, hs[h]);
            const uint16_t w = Pmr171EepromCal_StepWatts(dial, PWRTAB_K_CW, s);
            CHECK(s != 0u && w != 0u && w <= hs[h]);
            printf(" %.1f MHz %.1f W (%u)", dial / 1e6, w / 10.0, s);
        }
        printf("\n");
    }
    volts = 0;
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
    unsigned n = 0, over = 0, low = 0, chan = 0, old = 0, bad = 0;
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
            float most = key_up();                          /* TUNE as the TX power: the watts set, as a carrier */
            if (win.put > 0.0f) most = win.from;            /* window-guard: as set, before the guard took it under the window */
            tuning = false;
            sweeping = 1;               /* sweep-fix: its own step whatever watts are set: that step's drive, never more */
            const float f = tune_up(sws, &set);
            pmr171_pwr_w = 200u;
            const float f20 = tune_up(sws, &set);
            pmr171_pwr_w = dw;
            sweeping = 0;
            const uint16_t sdw = Pmr171EepromCal_SweepDw(dial, sws);
            if (!(f == f20 && set == 0u && (sws == 1u || sdw <= (t ? 200u : 60u))) && bad++ < 6u)
                printf("  range %u %.2f MHz mode %u table %u, %.1f W set: sweep to step %u, %.1f W, drive %.4f and %.4f, set %u\n", range, dial / 1e6, mode, t, dw / 10.0, sws, sdw / 10.0, (double)f, (double)f20, set);
            const float g = tune_up(car, &set);
            ts.dmod_mode = mode;
            n++;
            if (g > most && (dw >= 10u ? over++ : low++) < 4u)
                printf("  range %u %.2f MHz mode %u table %u, %.1f W: sweep %.4f, carrier %.4f for %.4f\n", range, dial / 1e6, mode, t, dw / 10.0, (double)f, (double)g, (double)most);
            /* a channel's watts over the watt protection: held to it, on the user's own table too */
            Pmr171EepromCal_PutChan(wattset_chan_byte(200), 3, 0);
            pmr171_watt_w = 5;
            const float c = key_up();
            if (can_w(50)) { CHECK(bad == 0u);   /* about 5 W by the built-in table; the user's own never over the Watt protection */
            CHECK(set_w(50) == NULL); chan += c != key_up(); }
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

static void out_moves(void);
/* tune-watts: the outside tuner's carrier at 7.0 W: its drive is, to the bit, what 7.0 W set gives in CW on the same band (or what
 * Watt protection leaves of it), or the power set's own where that is less; every cap holds it, and nothing of it is left */
static int bits_same(float a, float b) { return memcmp(&a, &b, sizeof a) == 0; }
static float out_key_at(uint16_t dw)      /* its key-up, as the tuner glue and RadioManagement_Tune make it */
{
    ts.dmod_mode = DEMOD_CW;
    if (!Pmr171EepromCal_OutStart(dial, dw)) return -1.0f;
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT;
    tuning = true;
    const float f = key_up();
    ts.txrx_mode = TRX_MODE_TX;
    ts.tune = 1;
    return f;
}
static float out_key(void) { return out_key_at(70u); }
static void out_unkey(uint8_t mode)
{
    ts.tune = 0; tuning = false;
    ts.txrx_mode = TRX_MODE_RX;
    Pmr171EepromCal_OutEnd();
    tick(30, 0);
    ts.dmod_mode = mode;
}
/* tune-out-two: the carrier keyed at a step and moved to its watts while keyed, up and down: each drive is, to the bit, that of
 * a key-up at those watts; under a hold never over its step; nothing is left; and no other call raises it */
static void out_moves(void)
{
    static const uint16_t to[] = { 25, 50, 70, 41, 70 };
    static const uint8_t wps[] = { 20, 4 };
    unsigned n = 0, differs = 0, up = 0, down = 0, held = 0, left = 0, crept = 0, idle = 0;
    for (unsigned t = 0; t < 2u; t++) {
        table(t == 1u);
        EACH(range, i, mode) for (unsigned p = 0; p < sizeof wps; p++) for (unsigned set = 30; set <= 200; set += 85) {
            rx(); PUT(range, i, mode);
            volts = 13.2f; pmr171_watt_w = 20;
            if (!can_w((uint16_t)set) || set_w((uint16_t)set) != NULL) continue;
            pmr171_watt_w = wps[p];
            const uint8_t lvl = ts.power_level;
            const float mine = key_up();
            float want[5];
            for (unsigned k = 0; k < 5u; k++) { want[k] = out_key_at(to[k]); out_unkey(mode); }
            if (!(want[0] > 0.0f)) continue;
            for (unsigned hold = 0; hold < 2u; hold++) {
                ts.dmod_mode = DEMOD_CW;
                const uint8_t user = ts.power_level;
                ts.power_temp = user;
                ts.tune_power_level = PMR171_POWER_STEPS - 7u;      /* the stages' step, as RadioManagement_Tune keys it */
                ts.power_level = ts.tune_power_level;
                tuning = true; (void)key_up(); ts.txrx_mode = TRX_MODE_TX; ts.tune = 1;
                if (hold) tick(9, 0);
                float was = ts.tx_power_factor;
                for (unsigned k = 0; k < 5u; k++) {
                    if (k == 0) { ts.power_level = user; ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT; }
                    if (!Pmr171EepromCal_OutStart(dial, to[k])) { differs++; break; }
                    RadioManagement_TuneMove(&band_any, (power_level_t)ts.power_level);
                    const float f = ts.tx_power_factor;
                    n++;
                    if (hold) held += f > at_step(9) || f > want[k] || !(f > 0.0f);
                    else if (!bits_same(f, want[k]) && differs++ < 6u)
                        printf("  moved: range %u %.2f MHz table %u, %u dW set, %u W: to %u dW %.6f for %.6f\n", range, dial / 1e6, t, set, wps[p], to[k], (double)f, (double)want[k]);
                    up += f > was; down += f < was;
                    was = f;
                    (void)Pmr171EepromCal_OutStart(dial, 200u);     /* another figure, and a call that isn't the tuner's: no more */
                    RadioManagement_SetPowerLevel(&band_any, (power_level_t)ts.power_level);
                    crept += ts.tx_power_factor > f;
                }
                out_unkey(mode);
                left += ts.power_level != lvl || !bits_same(key_up(), mine);
            }
            const float rest = ts.tx_power_factor;                  /* in receive it does nothing */
            RadioManagement_TuneMove(&band_any, PA_LEVEL_FULL);
            idle += !bits_same(ts.tx_power_factor, rest) || ts.power_level != lvl;
        }
    }
    table(false); rx(); volts = 0; pmr171_watt_w = 20;
    printf("carrier moved while keyed: %u, up %u, down %u, another drive %u, over a hold %u, left %u, crept up %u, in receive %u\n", n, up, down, differs, held, left, crept, idle);
    CHECK(n > 4000u && up > 1000u && down > 300u && differs == 0u && held == 0u && left == 0u && crept == 0u && idle == 0u);
}
static void outside(void)
{
    static const float vs[] = { 0.0f, 11.6f, 12.4f, 13.9f };
    static const uint8_t wps[] = { 20, 7, 6, 5, 2 };
    unsigned turn = 0, held_n = 0, n = 0, seven = 0, under = 0, differs = 0, over = 0, capped = 0, left = 0, told = 0, none = 0, said = 0, edge = 0;
    unsigned bad = 0, lifted = 0;
    for (unsigned t = 0; t < 3u; t++) {
        table(t == 1u);
        /* 45: the bench radio's drive on 17 and 12 m, where the half-frequency windows are (test_pwrfloor_glue's window_guard) */
        for (unsigned b = 0; b < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; b++) pmr171_hfp.row[b] = t == 2u ? 45u : 100u;
        EACH(range, i, mode) for (unsigned v = 0; v < sizeof vs / sizeof vs[0]; v++) for (unsigned p = 0; p < sizeof wps; p++)
        for (unsigned k = 0; k < 12u; k++) {
            if (turn++ % 7u != 0u) continue;                               /* the suite gives this test 60 s: one in seven, others at each supply */
            static const uint16_t dw[6] = { 200, 100, 70, 69, 50, 20 };
            static const uint8_t st[6] = { 30, 25, 17, 14, 9, 3 };
            rx(); volts = vs[v]; pmr171_low_power = 1;
            PUT(range, i, DEMOD_CW);
            pmr171_watt_w = wps[p];
            const uint16_t lim = wps[p] < 7u ? (uint16_t)(wps[p] * 10u) : 70u;
            if (!can_w(lim)) continue;
            CHECK(set_w(lim) == NULL);
            const float want = key_up();                                   /* 7.0 W set, or all Watt protection lets be set */
            if (win.put > 0.0f && win.put < win.from) bad += lim == 70u;     /* 7.0 W itself is outside both windows */
            ts.dmod_mode = mode;
            if (k < 6u) { if (!can_w(dw[k]) || dw[k] > wps[p] * 10u || set_w(dw[k]) != NULL) continue; }
            else CHECK(RadioManagement_SetPowerStep(st[k - 6u]));
            pmr171_low_power = (uint8_t)(k & 1u);
            const uint8_t lvl = ts.power_level, built = pmr171_pwr_built, low = pmr171_low_power;
            const uint16_t w = pmr171_pwr_w, store = pmr171_pwr_store;
            const float mine = key_up();                                   /* the user's own, in the mode in use */
            ts.dmod_mode = DEMOD_CW;
            pmr171_low_power = 1;                                          /* as it is set, not raised to the tuner's floor */
            const float own = key_up();
            const int at_edge = own < want && win.put > 0.0f && win.put < win.from;
            edge += at_edge;
            float own_up = own;                                            /* and as the supply read while keyed lets it up */
            if (at_edge) { ts.txrx_mode = TRX_MODE_TX; for (int r = 0; r < 12; r++) RadioManagement_WindowDrive(1385); own_up = ts.tx_power_factor; ts.txrx_mode = TRX_MODE_RX; }
            pmr171_low_power = low; ts.dmod_mode = mode;
            uint8_t by = 9, by_held = 9;
            const uint16_t gives = Pmr171EepromCal_OutGives(dial, 70u, &by);
            const float f = out_key();
            if (!(f > 0.0f) || gives == 0u) { if (none++ < 4u) printf("  no carrier: range %u %.2f MHz table %u, %u dW, step %u\n", range, dial / 1e6, t, w, RadioManagement_PowerStepSet()); out_unkey(mode); continue; }
            n++;
            const float least = own < want ? own : want;
            if (!bits_same(f, least) && differs++ < 6u)
                printf("  range %u %.2f MHz table %u %.1f V, %u dW, step %u, protection %u W: %.6f for %.6f\n", range, dial / 1e6, t, (double)vs[v], w, RadioManagement_PowerStepSet(), wps[p], (double)f, (double)least);
            over += f > want || f > own || gives > lim;
            seven += bits_same(f, want); under += own < want;
            /* what it says it gives is what the power screen shows while it is keyed, and why */
            uint8_t most;
            const uint16_t shown = Pmr171EepromCal_KeyedDw(dial, &most);
            told += (shown > lim ? lim : shown) != gives;
            if (at_edge) { for (int r = 0; r < 12; r++) RadioManagement_WindowDrive(1385); lifted += own_up > own; differs += !bits_same(ts.tx_power_factor, own_up); }
            said += gives < 70u && (own < want ? by != TUN_OUT_BY_POWER : gives == lim && by != TUN_OUT_BY_WATT);
            const float now = ts.tx_power_factor;
            /* a hot PA's or the long sending's step comes down in the carrier */
            static const uint8_t caps[] = { 14, 9, 1 };
            for (unsigned c = 0; c < sizeof caps; c++) { tick(caps[c], 0); capped += ts.tx_power_factor > at_step(caps[c]) || ts.tx_power_factor > now; }
            out_unkey(mode);
            left += !bits_same(key_up(), mine);
            /* held before the key-up */
            tick(9, 0);
            const uint16_t hot = Pmr171EepromCal_OutGives(dial, 70u, &by_held);
            held_n += hot > gives || (hot < gives && by_held != TUN_OUT_BY_HEAT);
            const float hf = out_key();
            held_n += hf > at_step(9) || hf > f || !(hf > 0.0f);
            out_unkey(mode);
            left += ts.power_level != lvl || pmr171_pwr_w != w || pmr171_pwr_store != store || pmr171_pwr_built != built || pmr171_low_power != low
                    || ts.tune_power_level != PA_LEVEL_TUNE_KEEP_CURRENT || !bits_same(key_up(), mine);
        }
    }
    table(false); rx(); volts = 0; pmr171_watt_w = 20; pmr171_low_power = 1;
    for (unsigned b = 0; b < sizeof pmr171_hfp.row / sizeof pmr171_hfp.row[0]; b++) pmr171_hfp.row[b] = 100u;
    printf("outside tuner's carrier: %u, at 7.0 W's own drive %u, under the power set's %u, at a window's edge %u; another drive %u, over %u, over a cap %u, when held before it %u, at 7.0 W inside a window %u, let up from an edge %u, something left %u, "
           "watts told wrong %u, why told wrong %u, none %u\n", n, seven, under, edge, differs, over, capped, held_n, bad, lifted, left, told, said, none);
    CHECK(n > 8000u && seven > 4000u && under > 3000u && edge > 50u && lifted > 10u && bad == 0u && held_n == 0u);
    CHECK(differs == 0u && over == 0u && capped == 0u && left == 0u && told == 0u && said == 0u && none == 0u);
    out_moves();
    /* asked for in receive it changes no key-up but TUNE's; a beacon on the air keeps its own power; not in steps: none */
    PUT(0, 5, DEMOD_CW); CHECK(set_w(150) == NULL);
    const float f15 = key_up();
    ts.tune_power_level = PA_LEVEL_TUNE_KEEP_CURRENT; tuning = true;
    const float t15 = key_up();                                                  /* TUNE's own key-up at the 15 W set */
    tuning = false;
    CHECK(Pmr171EepromCal_OutStart(dial, 70u) && bits_same(key_up(), f15));      /* a PTT key-up between a trip and the tick after it */
    tuning = true; CHECK(key_up() < t15);
    Pmr171EepromCal_OutEnd();
    CHECK(bits_same(key_up(), t15));                                             /* the carrier's figure is gone with it */
    tuning = false;
    uint8_t by;
    CHECK(Pmr171EepromCal_SendStart(dial, 10u) != 0u && Pmr171EepromCal_OutGives(dial, 70u, &by) == 0u && !Pmr171EepromCal_OutStart(dial, 70u));
    Pmr171EepromCal_SendEnd();
    watts_refused = refuse_ok = true;                                       /* the table fails: no drive, never the step kept beside the watts */
    CHECK(Pmr171EepromCal_OutGives(dial, 70u, &by) == 0u && !Pmr171EepromCal_OutStart(dial, 70u));
    watts_refused = false; CHECK(Pmr171EepromCal_OutStart(dial, 70u));
    watts_refused = tuning = true; CHECK(key_up() <= 0.0f);
    watts_refused = tuning = refuse_ok = false; Pmr171EepromCal_OutEnd();
    dial = 145000000u; CHECK(Pmr171EepromCal_OutGives(dial, 70u, &by) == 0u);
    /* the watts each band gets, for the report */
    for (uint8_t r = 0; r < 2u; r++) for (unsigned v = 2; v < 4u; v++) {
        printf("  range %u, %.1f V:", r, (double)vs[v]);
        for (unsigned i = 0; i < NB; i++) {
            PUT(r, i, DEMOD_USB); volts = vs[v]; CHECK(set_w(150) == NULL);
            const uint16_t g = Pmr171EepromCal_OutGives(dial, 70u, &by);
            const float f = out_key();
            printf(" %.1f=%.1fW@%.2f/%.3f", dial / 1e6, g / 10.0, (double)pmr171_pwr_last.step, (double)f);
            out_unkey(DEMOD_USB);
        }
        printf("\n");
    }
    volts = 0;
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
    holds();
    one_down();
    sweeps();
    outside();
    at_random();
    pmr171_pwr_w = 150u; pmr171_pwr_built = 0u;             /* a settings load: the power as the store has it, not as it was */
    load();
    CHECK(pmr171_pwr_w == 35u && pmr171_pwr_built == 1u);
    printf("pwrcap glue: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
