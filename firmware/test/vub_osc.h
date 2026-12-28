/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-bench-10: the oscillator under the dial and CLK2's strength (pmr171_vub_osc), in test_vubench.c's frame: the real
 * switch, step 8 and unkey; and what the drive rule is refused with. */
#define OSC(n) (pmr171_vub_osc = VUB_WORD(n))
#define BENCH_IF 49950000u

static uint32_t bk_at(void) { return ((uint32_t)bk[0x39] << 16 | bk[0x38]) * 10u; }

/* rec without what 0x38 and 0x39 got; *n: how many writes those two had */
static void no_freq(const char *r, char *out, size_t size, unsigned *n)
{
    size_t k = 0;
    *n = 0u;
    while (*r && k + 1u < size)
    {
        if (!strncmp(r, "bk38=", 5) || !strncmp(r, "bk39=", 5))
        {
            (*n)++;
            r += strcspn(r, " ");
            r += *r == ' ';
            continue;
        }
        out[k++] = *r++;
    }
    out[k] = 0;
}

/* which words mean something, and what the rule is refused with */
static void osc_table(void)
{
    const vub_band_t *b[3] = { vub_band(TXSW_PMR171, 2u, TWO), vub_band(TXSW_PMR171, 2u, SEVN), NULL };
    unsigned took = 0;
    for (uint32_t n = 0; n <= 0xFFFFu; n++)
        for (unsigned c = 0; c < 12u; c++)
        {
            const uint8_t path = (uint8_t)(c & 1u), run = (uint8_t)(c & 2u ? VUB_RUN_RULE | VUB_RUN_LONG : 0u);
            const vub_ifset_t was = { path, 0x40u, 7u, 3u, run, 0u, 0u };
            vub_ifset_t s = was;
            const int want = n == 0u || (n < 8u && path == VUB_PATH_IF && !run && b[c >> 2] != NULL);
            const int r = vub_osc_set(b[c >> 2], VUB_WORD(n), VUB_CH1_REST, &s);
            CHECK((r == 0) == want && (r == 0 ? s.osc == n && s.path == path && s.iq == 7u && s.run == run && s.bias == 0x40u
                                              : r == -1 && s.osc == 0u && s.path == VUB_PATH_BK && s.iq == 0u && s.run == 0u && s.bias == 0u), "osc %x, case %u: %d", (unsigned)n, c, r);
            took += r == 0;
        }
    CHECK(took == 12u + 2u * 7u, "%u taken", took);
    for (unsigned ch1 = 0; ch1 < 256u; ch1++)
        for (unsigned rule = 0; rule < 2u; rule++)
        {
            vub_ifset_t s = { VUB_PATH_IF, 0xFFu, 0u, 0xFFu, (uint8_t)(rule ? VUB_RUN_RULE : VUB_RUN_LONG), 0u, 0u };
            CHECK((vub_osc_set(b[0], VUB_WORD(0u), (uint8_t)ch1, &s) == 0) == (!rule || ch1 == 2u), "channel 1 at %u, rule %u", ch1, rule);
        }
    for (unsigned i = 0; i < 32u; i++)      /* a word half written, or one bit wrong; and cleared */
    {
        all_off(); SET(1u, 0xFFu, 303u); pmr171_vub_osc = VUB_WORD(1u) ^ 1u << i;
        CHECK(press(TWO) == TXR_BAD_SETTING && tx_dead() && !bk_tx(), "bit %u wrong: no key-up (%u)", i, noted);
    }
    all_off(); SET(1u, 0xFFu, 303u); pmr171_vub_osc = 0u;
    CHECK(press(TWO) == TXR_BAD_SETTING, "the word cleared (%u)", noted);
    all_off(); OSC(1u); CHECK(press(TWO) == TXR_BAD_SETTING && tx_dead(), "on the BK4819's own FM (%u)", noted);
    all_off(); OSC(6u); CHECK(press(SEVN) == TXR_BAD_SETTING && tx_dead(), "70 cm on the BK4819's own FM (%u)", noted);
    all_off();
}

/* the frequency, the strength, the unkey; everything else as with the word off */
static void osc_keyed(void)
{
    static const uint32_t hz[] = { 144010000u, TWO, 147950000u, 430010000u, SEVN, 449950000u };
    static char off_key[8192], off_un[8192], key[8192], un[8192];
    for (unsigned h = 0; h < sizeof hz / sizeof hz[0]; h++)
        for (uint32_t n = 0; n < 8u; n++)
        {
            unsigned kn, cn;
            all_off(); SET(1u, 0xFFu, 303u); OSC(n);
            const uint32_t want = n & 1u ? hz[h] - BENCH_IF : hz[h] + BENCH_IF;
            si18_n = 0u;
            CHECK(press(hz[h]) == 0u && bk_tx() && bk_at() == want, "%u, osc %u: the BK4819 at %u (%u)", hz[h], (unsigned)n, bk_at(), noted);
            CHECK(!(n & 1u) || (want >= 94000000u && want <= 98000000u) || (want >= 380000000u && want <= 400000000u), "%u: under its range", (unsigned)want);
            static uint8_t was18;
            if (n == 0u) { was18 = si18; CHECK((si18 & 3u) == 3u, "CLK2 as the stock's: %02x", si18); }
            CHECK(si18_n == 1u && si18 == was18 - (n >> 1), "%u, osc %u: CLK2's control %02x, %u writes", hz[h], (unsigned)n, si18, si18_n);
            CHECK(Pmr171VuBench_Bare() == (int)(n & 1u) && Pmr171VuBench_UsedOsc() == n, "bare %d, the record %u", Pmr171VuBench_Bare(), (unsigned)Pmr171VuBench_UsedOsc());
            no_freq(rec, n ? key : off_key, sizeof key, &kn);
            CHECK(kn == 2u && (n == 0u || !strcmp(key, off_key)), "%u, osc %u: the key-up is not the same but for the frequency: %s", hz[h], (unsigned)n, rec);
            OSC(n ? 0u : 7u);       /* written while keyed: nothing, and the unkey goes by the key-up's */
            CHECK(Pmr171VuBench_Bare() == (int)(n & 1u), "written while keyed");
            release();
            no_freq(rec, n ? un : off_un, sizeof un, &cn);
            CHECK(!bk_tx() && bk[0x30] == 0xBFF1u && bk_at() == hz[h] + BENCH_IF && si18 == 0x80u && !Pmr171VuBench_Bare(), "%u, osc %u: after it the BK4819 at %u, 0x30 %04x, CLK2 %02x", hz[h], (unsigned)n, bk_at(), bk[0x30], si18);
            CHECK(cn == (n & 1u ? 2u : 0u) && (n == 0u || !strcmp(un, off_un)), "%u, osc %u: the unkey, %u frequency writes: %s", hz[h], (unsigned)n, cn, rec);
            if (n & 1u)     /* with the carrier off, before receive comes on */
            {
                const char *o = strstr(rec, "bk30=0000 bk38="), *on = strstr(rec, "bk30=bff1");
                CHECK(o != NULL && on != NULL && o < on && Pmr171VuBench_UsedOsc() == n, "the order: %s", rec);
            }
        }
    /* past where the BK4819 may go: refused, nothing written; over the dial the same places key */
    static const struct { uint32_t hz, tx_if; int ok; } e[] = { { 147950000u, BENCH_IF, 1 }, { 147950010u, BENCH_IF, 0 }, { 147990000u, BENCH_IF, 0 }, { 449950000u, BENCH_IF, 1 },
        { 449950010u, BENCH_IF, 0 }, { 449990000u, BENCH_IF, 0 }, { 144010000u, 50010000u, 1 }, { 144010000u, 50010010u, 0 }, { 430010000u, 50010000u, 1 }, { 430010000u, 50010010u, 0 } };
    for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++)
    {
        unit_if = e[i].tx_if;
        all_off(); SET(1u, 0xFFu, 303u); OSC(1u);
        const unsigned w = bk_writes;
        const uint8_t r = press(e[i].hz);
        CHECK((r == 0u) == e[i].ok && (r == 0u || (r == TXR_TX_NOT_KNOWN && bk_writes == w && tx_dead())), "%u, IF %u: %u", e[i].hz, e[i].tx_if, r);
        if (r == 0u) release();
        OSC(0u);
        CHECK(press(e[i].hz) == 0u, "%u, IF %u, over the dial (%u)", e[i].hz, e[i].tx_if, noted);
        release();
    }
    unit_if = BENCH_IF;
    /* moved while keyed: still under the dial, never past its range */
    all_off(); SET(1u, 0xFFu, 303u); OSC(7u);
    CHECK(press(TWO) == 0u, "keyed (%u)", noted);
    bk4819_vub_gain(1);         /* called by itself here: the frame wants every keyed write inside the gate */
    CHECK(Pmr171TxCarrier_Move(TWO + 80000u) == 0 && bk_at() == TWO + 80000u - BENCH_IF && (si18 & 3u) == 0u && si18 != 0x80u, "moved: %u, CLK2 %02x", bk_at(), si18);
    const unsigned w = bk_writes;
    CHECK(Pmr171TxCarrier_MoveRefused(147960000u) && Pmr171TxCarrier_Move(147960000u) != 0 && bk_writes == w, "moved past its range");
    bk4819_vub_gain(0);
    release();
    /* HF after it, and 70 cm by the BK4819's own FM: as ever */
    all_off();
    CHECK(why_hf() == 0u && bk_at() == 7100000u + BENCH_IF && (si18 & 3u) == 3u && !Pmr171VuBench_Bare(), "HF: %u, CLK2 %02x (%u)", bk_at(), si18, noted);
    OSC(7u); CHECK(!Pmr171VuBench_Bare(), "HF: the word means nothing"); release();
    CHECK(why_hf() == 0u && bk_at() == 7100000u + BENCH_IF && (si18 & 3u) == 3u, "HF with the word set: %u, CLK2 %02x (%u)", bk_at(), si18, noted); release();
    all_off(); CHECK(press(SEVN) == 0u && bk_at() == SEVN, "70 cm, the BK4819's own FM: %u", bk_at()); release();
    all_off();
}

/* a bare carrier alone, and never with the drive rule */
static void osc_refused(void)
{
    static const uint8_t mode[] = { DEMOD_USB, DEMOD_LSB, DEMOD_AM, DEMOD_CW, DEMOD_SAM, DEMOD_DIGI };
    for (unsigned h = 0; h < 2u; h++)
    {
        const uint32_t hz = h ? SEVN : TWO;
        for (uint32_t n = 0; n < 8u; n++)
        {
            all_off(); SET(1u, 0xFFu, 303u); OSC(n);
            CHECK(mode_at(hz, DEMOD_FM, 0u, TX_AUDIO_MIC) == 0u, "%u, osc %u: the bare carrier (%u)", hz, (unsigned)n, noted);
            for (unsigned m = 0; m < sizeof mode; m++) CHECK(mode_at(hz, mode[m], DigitalMode_RTTY, TX_AUDIO_MIC) != 0u, "%u, osc %u: mode %u keyed", hz, (unsigned)n, mode[m]);
            CHECK(mode_at(hz, DEMOD_FM, 0u, TX_AUDIO_DIG) != 0u && mode_at(hz, DEMOD_FM, 0u, TX_AUDIO_DIGIQ) != 0u, "%u, osc %u: the computer's sound", hz, (unsigned)n);
            aprs_sound = 1; CHECK(rested(hz, DEMOD_FM) != 0u, "%u, osc %u: a packet", hz, (unsigned)n); aprs_sound = 0;
            const uint8_t pc = mode_at(hz, DEMOD_FM, 0u, TX_AUDIO_DIG);     /* a sub-tone gets the number the computer's sound gets */
            ts.fm_subaudible_tone_gen_select = 1u;
            CHECK(rested(hz, DEMOD_FM) == (n & 1u ? pc : 0u), "%u, osc %u: a sub-tone (%u)", hz, (unsigned)n, noted);
            ts.fm_subaudible_tone_gen_select = 0u;
        }
    }
    for (uint32_t run = 1u; run < 32u; run += 2u)       /* the rule, alone and with each of its bits */
    {
        const int real = !(run & PLAIN) || (run & MODES);
        for (uint32_t n = 0; n < 8u; n++)
        {
            all_off(); SET(1u, 0xFFu, 0u); MORE(run, 0u); OSC(n);
            const uint8_t r = mode_at(TWO, run & PLAIN ? DEMOD_USB : DEMOD_FM, 0u, TX_AUDIO_MIC);
            CHECK((r == 0u) == (real && n == 0u), "run %x, osc %u: %u", (unsigned)run, (unsigned)n, r);
        }
        for (unsigned c = 0; c < 256u; c++)
        {
            all_off(); SET(1u, 0xFFu, 0u); MORE(run, 0u); pmr171_vub_knobs.ch1_shift = (uint8_t)c;
            const uint8_t r = mode_at(TWO, run & PLAIN ? DEMOD_USB : DEMOD_FM, 0u, TX_AUDIO_MIC);
            CHECK((r == 0u) == (real && c == 2u), "run %x, channel 1 at %u: %u", (unsigned)run, c, r);
        }
    }
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE, 0u); OSC(2u);
    CHECK(press(TWO) == TXR_BAD_SETTING, "the rule with the word: 42 (%u)", noted);
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE, 0u); pmr171_vub_knobs.ch1_shift = 3u;
    CHECK(press(TWO) == TXR_BAD_SETTING, "the rule with channel 1 at an eighth: 42 (%u)", noted);
    /* channel 1's byte written after the check, before the DACs come on */
    all_off(); SET(1u, 0xFFu, 0u); MORE(RULE, 0u);
    CHECK(press(TWO) == 0u, "the rule at a quarter (%u)", noted);
    static txsw_op_t ops[TXSW_MAX_OPS];
    CHECK(Pmr171TxSwitch_DriveOps(ops) > 0u, "its drive");
    pmr171_vub_knobs.ch1_shift = 0u;
    CHECK(Pmr171TxSwitch_DriveOps(ops) == 0u, "written late: no drive");
    release();
    all_off();
}

static void osc(void)
{
    const uintptr_t lo = (uintptr_t)__start_vub_ram, hi = (uintptr_t)__stop_vub_ram, a = (uintptr_t)&pmr171_vub_osc;
    unit(1u);
    CHECK(a >= lo && a + 4u <= hi && pmr171_vub_osc == 0xFFFF0000u, "the word off at a start");
    unit_if = BENCH_IF;
    CHECK((unsigned)TXR_BAD_SETTING + 15u == 42u && (unsigned)TXR_TX_NOT_KNOWN + 15u == 45u, "the numbers the bench sheet names, 15 over ours");
    osc_table(); osc_keyed(); osc_refused();
    /* each write of a key-up and of the unkey failing: unkeyed, latched, and the main loop's later tries put it all back */
    for (unsigned h = 0; h < 2u; h++)
    {
        all_off(); SET(1u, 0xFFu, 303u); OSC(7u);
        carrier_fails(h ? SEVN : TWO, 10u);
        txc_fault = 0u; txc_left = 0u;
        CHECK(press(h ? SEVN : TWO) == 0u, "keyed (%u)", noted);
        all_off();                  /* the word gone before the unkey the BK4819 doesn't hear */
        bk_dead = true; release(); bk_dead = false;
        CHECK(Pmr171TxCarrier_LeftTick(HAL_GetTick()) == 0 && !bk_tx() && bk_at() == (h ? SEVN : TWO) + BENCH_IF, "the later try: %u", bk_at());
        txc_fault = 0u;
    }
    unit_if = 58500000u;
    all_off();
}
