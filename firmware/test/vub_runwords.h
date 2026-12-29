/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-bench-9: the run word and iq2 (vub_more_t), in test_vubench.c's frame: the real switch, step 8 and drive rule. */
#define RULE  VUB_RUN_RULE
#define LONG  VUB_RUN_LONG
#define STEPS VUB_RUN_STEPS
#define MODES VUB_RUN_MODES
#define PLAIN VUB_RUN_PLAIN
#define MORE(r, n) (pmr171_vub_more = (vub_more_t){ VUB_WORD(r), VUB_WORD(n) })
#define TOP 0.0378f

static void all_off(void)
{
    pmr171_vub_if = (vub_if_t)VUB_IF_OFF;
    pmr171_vub_more = (vub_more_t)VUB_MORE_OFF;
    pmr171_vub_osc = VUB_OSC_OFF;
    pmr171_vub_knobs = (vub_knobs_t)VUB_KNOBS_OFF;
    set_step = 1u;
}

/* which words mean something: every run number with every kind of path, iq and iq2 */
static void run_table(void)
{
    static const uint16_t n[] = { 0u, 1u, 303u, 378u, 379u, 4000u, 2246u, 2247u };
    static const uint8_t bk_gain[] = { 0u, 1u, 2u, 7u, 0xFFu };
    const vub_band_t *two = vub_band(TXSW_PMR171, 2u, TWO), *sevn = vub_band(TXSW_PMR171, 2u, SEVN);
    unsigned took = 0;
    for (uint32_t run = 0; run <= 0xFFFFu; run += run < 256u ? 1u : 257u)
        for (unsigned i = 0; i < 8u; i++)
            for (unsigned j = 0; j < 8u; j++)
                for (unsigned p = 0; p < 6u; p++)
                {
                    const vub_more_t m = { VUB_WORD(run), VUB_WORD(n[j]) };
                    const vub_ifset_t was = { (uint8_t)(p == 1u ? VUB_PATH_BK : VUB_PATH_IF), (uint8_t)(p == 2u ? 0x40u : 0xFFu), n[i], (uint8_t)(p == 3u ? 6u : p == 1u ? bk_gain[(run + i) % 5u] : 0xFFu), 0u, 0u, 0u };
                    const vub_band_t *b = p == 4u ? sevn : p == 5u ? NULL : two;
                    vub_ifset_t s = was;
                    const int off = run == 0u && n[j] == 0u;
                    const unsigned top = p == 4u ? 2246u : 378u;
                    const int rule = (run & RULE) && run < 32u && n[i] == 0u && n[j] == 0u && (p == 0u || p == 4u) && (!(run & PLAIN) || (run & MODES));
                    const int fixed = run == LONG && n[i] != 0u && n[i] <= top && n[j] <= top && (p == 0u || p == 2u || p == 3u || p == 4u);
                    const int chip = p == 1u && (run == 0x02u || run == 0x20u || run == 0x22u) && was.gain < 2u && n[j] == 0u;
                    const int want = off || rule || fixed || chip, r = vub_run_set(b, &m, &s);
                    CHECK((r == 0) == want && (r == 0 ? s.run == run && s.iq2 == n[j] && s.iq == was.iq : s.run == 0u && s.iq2 == 0u && s.iq == 0u && s.path == VUB_PATH_BK),
                          "run %x, iq %u, iq2 %u, case %u: %d", (unsigned)run, n[i], n[j], p, r);
                    took += r == 0;
                }
    CHECK(took > 40u, "%u taken", took);
    for (unsigned i = 0; i < 64u; i++)      /* a word half written, or one bit wrong */
    {
        vub_more_t m = { VUB_WORD(RULE | LONG), VUB_WORD(0u) };
        if (i < 32u) m.run ^= 1u << i; else m.iq2 ^= 1u << (i - 32u);
        vub_ifset_t s = { VUB_PATH_IF, 0xFFu, 0u, 0xFFu, 0u, 0u, 0u };
        CHECK(vub_run_set(two, &m, &s) == -1, "bit %u wrong", i);
        all_off(); SET(1u, 0xFFu, 0u); pmr171_vub_more = m;
        CHECK(press(TWO) == TXR_BAD_SETTING && tx_dead() && !bk_tx(), "bit %u wrong: no key-up (%u)", i, noted);
    }
    const uint32_t clear[2] = { 0u, 0u };
    all_off(); SET(1u, 0xFFu, 303u); pmr171_vub_more = (vub_more_t){ clear[0], clear[1] };
    CHECK(press(TWO) != 0u, "both words cleared: refused");
    all_off();
}

/* how long: the words' own, 2 m alone */
static void run_length(void)
{
    static const struct { uint32_t hz; uint16_t iq, run; uint32_t ms; } k[] = {
        { TWO, 303u, 0u, 1000u }, { TWO, 303u, LONG, 3000u }, { TWO, 0u, RULE, 1000u }, { TWO, 0u, RULE | LONG, 3000u },
        { TWO, 0u, RULE | LONG | STEPS | MODES | PLAIN, 3000u }, { 144010000u, 0u, RULE | LONG, 3000u }, { 147990000u, 0u, RULE | LONG, 3000u }, { SEVN, 303u, 0u, 3000u } };
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++)
    {
        all_off(); SET(1u, 0xFFu, k[i].iq); MORE(k[i].run, 0u);
        CHECK(press(k[i].hz) == 0u && bk_tx() && bk[0x36] == 0xFFB8u, "%u, run %x: keyed (%u)", k[i].hz, k[i].run, noted);
        MORE(LONG, 0u);     /* written while keyed: nothing */
        const uint32_t ms = (k[i].run & LONG) ? k[i].ms : vub_key_ms(TXSW_PMR171, 2u, k[i].hz);     /* longer with the made-up meter numbers */
        ticks(ms - 1u);
        CHECK(!Pmr171VuBench_Cut(), "%u, run %x: cut before its time", k[i].hz, k[i].run);
        ticks(1u);
        CHECK(Pmr171VuBench_Cut() && !hw.pa9 && !hw.dac[1] && !hw.dac[2], "%u, run %x: cut at %u ms", k[i].hz, k[i].run, (unsigned)ms);
        const float f = ts.tx_power_factor;
        reads = 0u;
        for (unsigned r = 0; r < 12u; r++) { reads += 1200u; Pmr171TxCarrier_Reading(0.6f, 0.6f); }     /* 300 ms apart: keyed, it would climb */
        CHECK(!(ts.tx_power_factor > f), "after the cut the rule raises nothing");
        release();
        CHECK(!bk_tx(), "carrier off");
    }
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE | LONG, 0u);
    CHECK(press(SEVN + 5000u) == TXR_BAD_SETTING && tx_dead(), "70 cm takes no run word off the list (%u)", noted);
    CHECK(press(143990000u) != 0u && press(144005000u) != 0u && press(148000000u) != 0u, "outside the row's band");
    all_off();
}

/* the drive by the rule: never over the last number read, whatever the meter says; the balance only lowers it */
static void run_rule(void)
{
    uint32_t rnd = 12345u;
    for (unsigned k = 0; k < 400u; k++)
    {
        reads = 0u;
        all_off(); SET(1u, 0xFFu, 0u); MORE(RULE | LONG | STEPS, 0u);
        set_step = (uint8_t)(1u + k % 25u);
        const float g = k % 3u == 0u ? 1.0f : k % 3u == 1u ? 3.0f : 0.5f, most = g > 1.0f ? g : 1.0f;
        ts.tx_adj_gain_var[1].i = ts.tx_adj_gain_var[1].q = g;
        const uint32_t hz = k % 4u == 0u ? 144010000u : k % 4u == 1u ? 147990000u : TWO;
        CHECK(press(hz) == 0u && txc_vuf_on && ts.tx_power_factor > 0.0f && ts.tx_power_factor * most <= TOP * 1.0001f, "the start: %f (%u)", (double)ts.tx_power_factor, noted);
        for (unsigned i = 0; i < 60u; i++)
        {
            rnd = rnd * 1664525u + 1013904223u;
            const float w = k % 5u == 0u ? 0.0f : k % 5u == 1u ? NAN : k % 5u == 2u ? 0.55f : (float)(rnd >> 20) / 700.0f;
            ticks(20u); reads += 1200u;     /* 300 ms */
            Pmr171TxCarrier_Reading(w, w);
            CHECK(ts.tx_power_factor >= 0.0f && ts.tx_power_factor * most <= TOP * 1.0001f, "reading %u, %f W: %f", i, (double)w, (double)ts.tx_power_factor);
            if (w >= 6.0f) CHECK(ts.tx_power_factor <= 0.0f, "%f W: no drive", (double)w);
        }
        release();
    }
    ts.tx_adj_gain_var[1].i = ts.tx_adj_gain_var[1].q = 1.0f;
    const float one[2] = { 1.0f, 1.0f }, zero[2] = { 0.0f, 0.0f }, bad[2] = { NAN, 1.0f };
    const vub_band_t *b = vub_band(TXSW_PMR171, 2u, TWO);
    CHECK(vub_rule_factor(b, 1.0f, one, one, zero) <= TOP * 1.0001f && vub_rule_factor(b, 0.05f, one, one, zero) <= TOP * 1.0001f && vub_rule_factor(b, NAN, one, one, zero) <= 0.0f && vub_rule_factor(b, 0.02f, bad, one, zero) <= 0.0f
          && vub_rule_factor(NULL, 0.02f, one, one, zero) <= 0.0f && fabsf(vub_rule_factor(b, 0.02f, one, one, zero) - 0.02f) < 1e-7f, "the image's own most");
    all_off();
}

/* power steps: 1 alone without STEPS, and one raised while keyed raises nothing */
static void run_steps(void)
{
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE | LONG, 0u);
#ifndef VUB_FILLED
    CHECK(vub_key_ms(TXSW_PMR171, 2u, TWO) == 1000u, "1 s on 2 m without LONG");
    set_step = 13u; CHECK(press(TWO) == TXR_BAD_SETTING, "step 13 without its bit (%u)", noted);
#endif
    set_step = 1u;
    CHECK(press(TWO) == 0u, "step 1"); const float low = vu_target_w();
    set_step = 25u; CHECK(vu_target_w() <= low, "raised while keyed: %f for %f", (double)vu_target_w(), (double)low);
    release();
    MORE(RULE | LONG | STEPS, 0u);
    set_step = 13u; CHECK(press(TWO) == 0u, "step 13 with it (%u)", noted);
    const float mid = vu_target_w();
    set_step = 25u; CHECK(mid > low && vu_target_w() <= mid, "raised while keyed: %f for %f", (double)vu_target_w(), (double)mid);
    set_step = 1u; CHECK(vu_target_w() <= low, "lowered while keyed: at once");
    release(); all_off();
}

/* by the IF path the drive rule reads its row's curve: a row without one fails here, before a key-up that would crash on it */
static int curved(uint32_t hz, uint8_t mode)
{
    vub_ifset_t w;
    ts.dmod_mode = mode;
    if (Pmr171VuBench_If(hz, &w) != (int)VUB_PATH_IF) return 1;
    const txc_vu_t *b = vu_row(hz);
    const int ok = b != NULL && b->path == TXC_VU_IF && b->curve != NULL;
    CHECK(ok, "%u, mode %u: by the IF path, on a row that has no curve", hz, mode);
    return ok;
}

static uint8_t mode_at(uint32_t hz, uint8_t mode, uint8_t digi, uint8_t src)
{
    ts.digital_mode = digi; ts.tx_audio_source = src;
    const uint8_t r = curved(hz, mode) ? rested(hz, mode) : 0xFEu;
    ts.digital_mode = 0u; ts.tx_audio_source = TX_AUDIO_MIC;
    return r;
}

/* the modes: the list alone, by their bit alone; never a tune, 5 kHz, the computer's I and Q, a program's own send, LSB, FreeDV's old number */
static void run_modes(void)
{
    static const struct { uint8_t mode, digi, src, open; } m[] = {
        { DEMOD_FM, 0u, TX_AUDIO_MIC, 3u }, { DEMOD_FM, 0u, TX_AUDIO_DIG, 1u }, { DEMOD_USB, 0u, TX_AUDIO_DIG, 1u }, { DEMOD_USB, 0u, TX_AUDIO_MIC, 1u },
        { DEMOD_AM, 0u, TX_AUDIO_DIG, 1u }, { DEMOD_CW, 0u, TX_AUDIO_MIC, 1u }, { DEMOD_DIGI, DigitalMode_RTTY, TX_AUDIO_MIC, 1u }, { DEMOD_DIGI, DigitalMode_BPSK, TX_AUDIO_MIC, 1u },
        { DEMOD_DIGI, DigitalMode_Gone1, TX_AUDIO_MIC, 0u }, { DEMOD_LSB, 0u, TX_AUDIO_MIC, 0u }, { DEMOD_SAM, 0u, TX_AUDIO_MIC, 0u },
        { DEMOD_USB, 0u, TX_AUDIO_DIGIQ, 0u }, { DEMOD_FM, 0u, TX_AUDIO_DIGIQ, 0u } };
    for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++)
    {
        all_off();      /* open 3: with every knob off too */
        CHECK((mode_at(TWO, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open == 3u), "case %u, all off (%u)", i, noted);
        SET(1u, 0xFFu, 0u); MORE(RULE | LONG | STEPS, 0u);
        CHECK((mode_at(TWO, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open == 3u), "case %u, the rule alone (%u)", i, noted);
        MORE(RULE | LONG | MODES, 0u);
        CHECK((mode_at(TWO, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open != 0u), "case %u, the modes (%u)", i, noted);
        CHECK((mode_at(TWO + 5000u, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open == 3u) && (mode_at(144010000u, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open == 3u),
              "case %u: 146.520 alone (%u)", i, noted);
        CHECK((mode_at(SEVN, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open != 0u) && (mode_at(144200000u, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].open != 0u), "case %u: the list's other two (%u)", i, noted);
        CHECK(mode_at(SEVN + 5000u, m[i].mode, m[i].digi, m[i].src) != 0u, "case %u: never elsewhere on 70 cm (%u)", i, noted);
        MORE(RULE | LONG | MODES | PLAIN, 0u);
        CHECK((mode_at(TWO, m[i].mode, m[i].digi, m[i].src) == 0u) == (m[i].mode == DEMOD_USB && m[i].open) || m[i].open == 3u, "case %u: the curve left alone is USB's (%u)", i, noted);
    }
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE | LONG | MODES, 0u);
    aprs_sound = 1; CHECK(rested(TWO, DEMOD_FM) == 0u, "a packet (%u)", noted); aprs_sound = 0;
    ts.tune = 1u; CHECK(rested(TWO, DEMOD_FM) != 0u && rested(TWO, DEMOD_CW) != 0u, "a tune"); ts.tune = 0u;
    ts.flags2 = FLAGS2_FM_MODE_DEVIATION_5KHZ; CHECK(rested(TWO, DEMOD_FM) != 0u, "5 kHz"); ts.flags2 = 0u;
    /* the curve undone in USB, not with PLAIN; the drive held under the same most; HF after it has none */
    for (unsigned p = 0; p < 2u; p++)
    {
        MORE(RULE | LONG | MODES | STEPS | (p ? PLAIN : 0u), 0u);
        set_step = 25u; ts.ptt_req = false; ticks(VUB_REST_MS + 1u);
        df.tune_new = TWO; ts.dmod_mode = DEMOD_USB; run(TRX_MODE_TX, false, NULL);
        CHECK(ts.txrx_mode == TRX_MODE_TX && txc_vuf_on && txc_vuf.held && Pmr171TxCarrier_CurveOn() == !p && ts.tx_power_factor <= TOP, "USB, the curve %u: %d (%u)", p, Pmr171TxCarrier_CurveOn(), noted);
        float i[2] = { 40000.0f, 5.0f }, q[2] = { 0.0f, NAN };
        Pmr171VuBench_Last(i, q, 2u, 32768.0f);
        CHECK(fabsf(i[0] - TOP * VUB_LAST_AMP * 32768.0f) < 0.5f && i[1] <= 0.0f && q[1] <= 0.0f, "the last limit: %f", (double)i[0]);
        i[0] = 900.0f; q[0] = 300.0f; Pmr171VuBench_Last(i, q, 1u, 32768.0f);
        CHECK(i[0] >= 900.0f && i[0] <= 900.0f && q[0] >= 300.0f && q[0] <= 300.0f, "under it nothing changes");
        ticks(3000u);
        Pmr171VuBench_Last(i, q, 1u, 32768.0f);
        CHECK(Pmr171VuBench_Cut() && i[0] <= 0.0f && q[0] <= 0.0f, "cut: no sample");
        release();
    }
    set_step = 1u; ts.dmod_mode = DEMOD_USB; df.tune_new = 7100000u; run(TRX_MODE_TX, false, NULL);
    float i = 40000.0f, q = 0.0f;
    Pmr171VuBench_Last(&i, &q, 1u, 32768.0f);
    CHECK(ts.txrx_mode == TRX_MODE_TX && !txc_vuf_on && !Pmr171TxCarrier_CurveOn() && i >= 40000.0f, "HF after it: no curve, no limit");
    run(TRX_MODE_RX, false, NULL);
    all_off();
}

/* iq to iq2 at 1 s, once, as the key-up took them; the record of both detectors */
static void run_step_rec(void)
{
    for (unsigned d = 0; d < 2u; d++)
    {
        const uint16_t a = d ? 330u : 303u, c = d ? 303u : 330u;
        all_off(); SET(1u, 0xFFu, a); MORE(LONG, c);
        CHECK(press(TWO) == 0u && fabsf(ts.tx_power_factor - (float)a / 10000.0f) < 1e-6f, "keyed at %u: %f", a, (double)ts.tx_power_factor);
        MORE(LONG, 378u); SET(1u, 0xFFu, 378u);      /* written while keyed: nothing */
        for (unsigned ms = 0; ms < 3100u; ms++)
        {
            if (ms % 10u == 5u) { Pmr171VuBench_StepTick(); Pmr171VuBench_Record((uint16_t)(100u + ms / 10u), 62u); }
            const float want = (ms < 1005u ? (float)a : (float)c) / 10000.0f;
            CHECK(fabsf(ts.tx_power_factor - want) < 1e-6f, "%u ms: %f for %f", ms, (double)ts.tx_power_factor, (double)want);
            ticks(1u);
        }
        CHECK(pmr171_vub_rec.hz == TWO && pmr171_vub_rec.step_ms == 1005u, "the step at %u ms", (unsigned)pmr171_vub_rec.step_ms);
        release();
        Pmr171VuBench_Record(9u, 9u);       /* unkeyed: the record stays */
        unsigned bad = 0;
        for (unsigned k = 0; k < VUB_REC_N; k++) bad += pmr171_vub_rec.pair[k] != ((100u + k) | 62u << 16);
        CHECK(bad == 0u && Pmr171VuBench_UsedMore() == (LONG | (uint32_t)c << 16), "the record: %u wrong", bad);
    }
    /* held down by something else: no step over it; no iq2: none */
    all_off(); SET(1u, 0xFFu, 303u); MORE(LONG, 330u);
    CHECK(press(TWO) == 0u, "keyed"); ts.tx_power_factor = 0.01f; ticks(1100u); Pmr171VuBench_StepTick();
    CHECK(ts.tx_power_factor < 0.0101f && pmr171_vub_rec.step_ms == 0u, "held down: no step"); release();
    MORE(LONG, 0u); CHECK(press(TWO) == 0u, "keyed"); ticks(1500u); Pmr171VuBench_StepTick();
    CHECK(fabsf(ts.tx_power_factor - 0.0303f) < 1e-6f && pmr171_vub_rec.step_ms == 0u, "no iq2: no step"); release();
    all_off(); SET(1u, 0xFFu, 303u);
    CHECK(press(TWO) == 0u && pmr171_vub_rec.pair[5] == 0u, "the next key-up's record starts empty"); release();
    all_off();
}

static void runwords(void)
{
    unit(1u);
    CHECK(pmr171_vub_more.run == VUB_WORD(0u) && pmr171_vub_more.iq2 == VUB_WORD(0u) && VUB_WORD(0u) == 0xFFFF0000u, "both words off at a start");
    run_table(); run_length(); run_rule(); run_steps(); run_modes(); run_step_rec();
}
