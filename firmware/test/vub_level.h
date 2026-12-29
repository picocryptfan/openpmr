/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-bench-11, in test_vubench.c's frame: the BK4819's level over the unit's own at the least gain on 2 m, the word 0x36
 * really got, the list of frequencies, and the 3 s cut and the 15 W stop on 2 m by the chip. */
#define W15 VUB_RUN_W15
#define WROTE(v) (0x10000u | (unsigned)(v))

/* every level asked, at every gain byte, run number and level a unit may have */
static void level_table(void)
{
    const vub_band_t *b[3] = { vub_band(TXSW_PMR171, 2u, TWO), vub_band(TXSW_PMR171, 2u, SEVN), NULL };
    static const uint8_t runs[] = { 0u, LONG, W15, LONG | W15 };
    unsigned over = 0;
    for (unsigned n = 0; n < 3u; n++)
        for (int own = -1; own < 8; own++)
            for (unsigned r = 0; r < 4u; r++)
                for (unsigned knob = 0; knob < 256u; knob++)
                    for (unsigned gain = 0; gain < 256u; gain++)
                    {
                        const int asked = knob > 7u ? 0 : (int)knob, above = asked > own;
                        const int no = (runs[r] != 0u && gain > 1u) || (above && !(n == 0u && gain == 0u));
                        const int got = vub_level(b[n], own, runs[r], (uint8_t)knob, (uint8_t)gain);
                        CHECK(got == (own < 0 ? -1 : no ? VUB_LEVEL_NO : asked), "band %u, own %d, run %x, level %u, gain %u: %d", n, own, runs[r], knob, gain, got);
                        over += own >= 0 && got > own;
                    }
    CHECK(over == 4u * (7u + 6u + 5u + 4u + 3u + 2u + 1u), "%u pairs go over the unit's own", over);
}

/* the real key-up, on a unit whose own level is own: what 0x36 got, and what the record says it got */
static void level_keyed(uint32_t hz, int own)
{
    static const uint8_t gains[] = { 0u, 1u, 2u, 7u, 0xFFu };
    const int two = hz < 300000000u;
    unsigned seen = 0, shut = 0;
    own_level = own;
    for (unsigned g = 0; g < 5u; g++)
        for (unsigned l = 0; l < 9u; l++)
        {
            const uint8_t knob = l < 8u ? (uint8_t)l : 0xFFu;
            const int lvl = l < 8u ? (int)l : 0, may = lvl <= own || (two && gains[g] == 0u);
            const unsigned bits = gains[g] < 2u ? gains[g] : 2u, want = 0xFF80u | bits << 3 | (unsigned)lvl, n = bk_writes;
            all_off(); pmr171_vub_knobs.pa_level = knob; pmr171_vub_knobs.gain = gains[g];
            const uint8_t r = press(hz);
            CHECK((r == 0u) == may && (may || (r == TXR_VUB_LEVEL && tx_dead() && !bk_tx() && bk_writes == n)), "%u, own %d, level %u, gain %u: %u", hz, own, knob, gains[g], r);
            if (r) { shut++; continue; }
            CHECK(bk[0x36] == want && Pmr171VuBench_UsedWrote() == WROTE(want) && bk_tx(), "%u, own %d, level %u, gain %u: 0x36 %04x, the record %08x, not %04x", hz, own, knob, gains[g], bk[0x36],
                  (unsigned)Pmr171VuBench_UsedWrote(), want);
            CHECK(Pmr171VuBench_UsedWord() == word(knob, 2u, 100u, gains[g]), "what was asked, in its own word");
            if (g == 0u) seen |= 1u << (Pmr171VuBench_UsedWrote() & 7u);
            release();
            CHECK(Pmr171VuBench_UsedWrote() == WROTE(want), "kept past the unkey");
        }
    CHECK(seen == (two ? 0xFFu : (2u << own) - 1u), "%u, own %d: the levels the record saw go out at gain 0: %02x", hz, own, seen);
    CHECK(shut == (unsigned)(7 - own) * (two ? 4u : 5u), "%u, own %d: %u refused", hz, own, shut);
    own_level = 5;
}

/* a byte written at any place of the key-up: never a level over the unit's own with more than the least gain */
static void level_spoilt(void)
{
    static const struct { uint8_t level, gain, run; int to_level, to_gain; } s[] = {
        { 7u, 0u, 0u, -1, 0xFF }, { 7u, 0u, 0u, -1, 1 }, { 0xFFu, 0xFFu, 0u, 7, -1 }, { 0xFFu, 1u, LONG | W15, -1, 0xFF }, { 7u, 0u, LONG, -1, 2 } };
    own_level = 0;
    for (unsigned i = 0; i < sizeof s / sizeof s[0]; i++)
    {
        unsigned none = 0, keyed = 0;
        for (unsigned k = 1u; ; k++)
        {
            all_off(); pmr171_vub_knobs.pa_level = s[i].level; pmr171_vub_knobs.gain = s[i].gain; MORE(s[i].run, 0u);
            ts.ptt_req = false; ticks(VUB_REST_MS + 1u);
            spoil_gain = s[i].to_gain; spoil_level = s[i].to_level; spoil_n = 0; spoil_at = k;
            const uint8_t r = press(TWO);
            const unsigned places = spoil_n;
            spoil_at = 0; spoil_gain = spoil_level = -1;
            const unsigned got = Pmr171VuBench_UsedWrote();
            if (!r)
            {
                keyed++;
                CHECK(got == WROTE(bk[0x36]) && ((got & 7u) == 0u || (got & 0x38u) == 0u) && (s[i].run == 0u || (got & 0x38u) <= 8u), "case %u, place %u: 0x36 %04x", i, k, bk[0x36]);
            }
            else { none++; CHECK(tx_dead() && !bk_tx() && !strstr(rec, "DAC1=1") && !strstr(rec, "DAC1=2") && !strstr(rec, "bk36="), "case %u, place %u: refused (%u): %s", i, k, r, rec); txc_fault = 0u; }
            release();
            if (k > places) break;
        }
        CHECK(none >= 1u && keyed >= 20u, "case %u: %u refused, %u keyed", i, none, keyed);
    }
    own_level = 5;
    all_off();
}

/* the record shows a write that went out: none where it failed, none on HF, whose own 0x36 is not the bench's */
static void level_record(void)
{
    unsigned failed = 0;
    for (int k = 0; k < 40; k++)
    {
        all_off(); pmr171_vub_knobs.gain = 0u;
        bk_fail = k;
        const uint8_t r = press(TWO);
        bk_fail = -1;
        const int went = strstr(rec, "bk36=ff80") != NULL;
        CHECK(Pmr171VuBench_UsedWrote() == (went ? WROTE(0xFF80u) : VUB_WROTE_NONE), "write %d fails: the record %08x (%u): %s", k, (unsigned)Pmr171VuBench_UsedWrote(), r, rec);
        failed += strstr(rec, "bk36:fail") != NULL;
        release();
        txc_fault = 0u; txc_left = 0u;
    }
    CHECK(failed == 1u, "0x36's own write failed %u times", failed);
    CHECK(rested(TWO, DEMOD_FM) == 0u && Pmr171VuBench_UsedWrote() != VUB_WROTE_NONE, "a good one before HF");
    pmr171_spur_tx = 1u;
    CHECK(why(52500000u, DEMOD_FM) == 0u && Pmr171VuBench_UsedWrote() == VUB_WROTE_NONE, "6 m writes 0x36 too: not in the bench's record: %08x (%u)", (unsigned)Pmr171VuBench_UsedWrote(), noted);
    pmr171_spur_tx = 0u;
    SET(1u, 0x40u, 5u); pmr171_vub_knobs.gain = 3u;
    CHECK(press(SEVN) == 0u && Pmr171VuBench_UsedWrote() == WROTE(0x4098u), "by the IF path: its gain and its bias: %08x", (unsigned)Pmr171VuBench_UsedWrote());
    release(); all_off();
}

/* the two knobs of 2 m by the chip: each alone and both, off at a start, with gain 0 or 1 alone, never on 70 cm */
static void chip_run(void)
{
    static const struct { uint32_t hz; uint8_t gain, run; int may; } k[] = {
        { TWO, 1u, LONG, 1 }, { TWO, 0u, LONG, 1 }, { TWO, 1u, W15, 1 }, { TWO, 1u, LONG | W15, 1 }, { 144010000u, 1u, LONG | W15, 1 }, { 147990000u, 1u, LONG | W15, 1 },
        { TWO, 2u, LONG, 0 }, { TWO, 2u, W15, 0 }, { TWO, 0xFFu, LONG | W15, 0 }, { TWO, 0xFFu, W15, 0 }, { TWO, 1u, LONG | W15 | RULE, 0 }, { TWO, 1u, LONG | MODES, 0 }, { TWO, 1u, 0x40u, 0 },
        { SEVN, 1u, LONG, 0 }, { SEVN, 1u, W15, 0 }, { SEVN, 1u, LONG | W15, 0 }, { TWO, 1u, 0u, 1 }, { SEVN, 1u, 0u, 1 } };
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++)
    {
        all_off(); pmr171_vub_knobs.gain = k[i].gain; MORE(k[i].run, 0u);
        const uint8_t r = press(k[i].hz);
        CHECK(r == (k[i].may ? 0u : TXR_BAD_SETTING), "%u, gain %u, run %x: %u", k[i].hz, k[i].gain, k[i].run, r);
        CHECK(Pmr171VuBench_W15() == (!r && (k[i].run & W15) != 0u), "%u, run %x: the 15 W stop %d", k[i].hz, k[i].run, Pmr171VuBench_W15());
        if (r) { CHECK(tx_dead() && !bk_tx(), "refused: nothing on"); continue; }
        CHECK(Pmr171VuBench_UsedMore() == k[i].run && !txc_vuf_on && !vub_rule_on, "the run word in the record: %08x", (unsigned)Pmr171VuBench_UsedMore());
        const uint32_t ms = (k[i].run & LONG) ? 3000u : vub_key_ms(TXSW_PMR171, 2u, k[i].hz);
        ticks(ms - 1u);
        CHECK(!Pmr171VuBench_Cut(), "%u, run %x: cut before its time", k[i].hz, k[i].run);
        ticks(1u);
        CHECK(Pmr171VuBench_Cut() && !hw.pa9 && !hw.dac[1] && !hw.dac[2], "%u, run %x: cut at %u ms", k[i].hz, k[i].run, (unsigned)ms);
        release();
        CHECK(!Pmr171VuBench_W15(), "the 15 W stop ends with its key-up");
    }
    all_off(); pmr171_vub_knobs.gain = 1u; MORE(LONG | W15, 5u);
    CHECK(press(TWO) == TXR_BAD_SETTING, "iq2 with them: refused (%u)", noted);
    /* what HF gets, with the words still in */
    all_off(); pmr171_vub_knobs.gain = 1u; MORE(LONG | W15, 0u);
    CHECK(why_hf() == 0u && !Pmr171VuBench_W15(), "HF: its own stop"); run(TRX_MODE_RX, false, NULL);
    /* and by the IF path the 15 W stop means nothing, so it is refused */
    all_off(); SET(1u, 0xFFu, 303u); MORE(LONG | W15, 0u);
    CHECK(press(TWO) == TXR_BAD_SETTING, "the IF path with the 15 W stop (%u)", noted);
    all_off();
}

/* the list: each frequency to the hertz, by the drive rule, under the band's own last factor; on 70 cm nothing else takes a run word */
static void listed(void)
{
    static const struct { uint32_t hz; float top; } l[] = { { 144200000u, 0.0378f }, { 146520000u, 0.0378f }, { 446000000u, 0.2246f } };
    unsigned n = 0;
    for (uint32_t khz = 143000u; khz < 451000u; khz++) n += vub_listed(khz * 1000u) != 0;
    CHECK(n == 3u, "%u on the list", n);
    ts.tx_audio_source = TX_AUDIO_DIG;
    for (unsigned i = 0; i < 3u; i++)
    {
        for (int off = -1; off < 2; off += 2)
            CHECK(!vub_listed(l[i].hz + (uint32_t)off), "%u: a hertz off", l[i].hz);
        all_off(); SET(1u, 0xFFu, 0u); MORE(RULE | LONG | STEPS | MODES, 0u);
        CHECK(rested(l[i].hz, DEMOD_USB) == 0u && rested(l[i].hz + 1000u, DEMOD_USB) != 0u && rested(l[i].hz, DEMOD_LSB) != 0u, "%u: USB from the computer there alone (%u)", l[i].hz, noted);
        for (unsigned step = 1u; step <= 25u; step += 24u)
            for (unsigned fm = 0; fm < 2u; fm++)
            {
                reads = 0u;
                set_step = (uint8_t)step;
                ts.tx_audio_source = fm ? TX_AUDIO_MIC : TX_AUDIO_DIG;
                ts.ptt_req = false; ticks(VUB_REST_MS + 1u);
                df.tune_new = l[i].hz; ts.dmod_mode = fm ? DEMOD_FM : DEMOD_USB; bk_n = si_n = 0;
                if (!curved(l[i].hz, ts.dmod_mode)) continue;
                run(TRX_MODE_TX, false, NULL);
                CHECK(ts.txrx_mode == TRX_MODE_TX && txc_vuf_on && txc_vuf.b != NULL && txc_vuf.b->curve != NULL && txc_vuf.held == !fm && Pmr171VuBench_UsedWrote() == WROTE(0xFFB8u),
                      "%u, step %u, FM %u: by the rule, on a row with a curve (%u)", l[i].hz, step, fm, noted);
                CHECK(ts.tx_power_factor > 0.0f && ts.tx_power_factor <= l[i].top * 1.0001f && fabsf(Pmr171VuBench_RuleFactor(l[i].hz, 1.0f) - l[i].top) < 1e-6f && txc_vuf.b->f_top <= l[i].top * 1.0001f,
                      "%u: the factor %f, the most %f", l[i].hz, (double)ts.tx_power_factor, (double)l[i].top);
                for (unsigned r = 0; r < 60u; r++) { ticks(20u); reads += 1200u; Pmr171TxCarrier_Reading(0.6f, 0.6f); CHECK(ts.tx_power_factor <= l[i].top * 1.0001f, "%u: it climbed to %f", l[i].hz, (double)ts.tx_power_factor); }
                float s = 90000.0f, q = 0.0f;
                Pmr171VuBench_Last(&s, &q, 1u, 32768.0f);
                CHECK(fabsf(s - l[i].top * VUB_LAST_AMP * 32768.0f) < 1.0f, "%u: the last limit on the samples: %f", l[i].hz, (double)s);
                release();
            }
        set_step = 1u; ts.tx_audio_source = TX_AUDIO_DIG;
    }
    ts.tx_audio_source = TX_AUDIO_MIC;
    static const uint32_t off70[] = { 430010000u, 433500000u, 445999000u, 446001000u, 446005000u, 449990000u };
    for (unsigned i = 0; i < 6u; i++)
        for (unsigned r = 1u; r < 32u; r++)
        {
            all_off(); SET(1u, 0xFFu, r & RULE ? 0u : 303u); MORE(r, 0u);
            CHECK(press(off70[i]) == TXR_BAD_SETTING && tx_dead(), "%u, run %x: refused (%u)", off70[i], r, noted);
        }
    all_off(); SET(1u, 0xFFu, 2246u); MORE(LONG, 0u);
    CHECK(press(SEVN) == 0u, "446.000 with a fixed drive (%u)", noted); release();
    SET(1u, 0xFFu, 2247u); CHECK(press(SEVN) == TXR_BAD_SETTING, "and one over its most (%u)", noted);
    all_off();
}

static void level(void)
{
    unit(1u);
    CHECK(txr_wire(TXR_VUB_LEVEL) == 84u && txr_screen(TXR_VUB_LEVEL) && strlen(txr_text(TXR_VUB_LEVEL)) > 8u && strlen(txr_text(TXR_VUB_LEVEL)) <= TXR_TEXT_MAX, "its own code and words");
    level_table();
    level_keyed(TWO, 0); level_keyed(TWO, 5); level_keyed(144010000u, 0); level_keyed(147990000u, 0);
    level_keyed(SEVN, 3); level_keyed(430010000u, 3); level_keyed(SEVN, 0);
    level_spoilt(); level_record(); chip_run(); listed();
}
