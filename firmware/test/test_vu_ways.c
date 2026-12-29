/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-open: every way into a key-up on 2 m and 70 cm, one by one, at each sum of the steps of PMR171_VU_OPEN: exactly the open steps' own
 * frequencies and sounds key, nothing else, and nothing else is reached by a keyed move.  test_spur's harness: the fork's own text of every
 * TX request, the main loop's request, the tune and the key-up's checks, over the whole tx-carrier glue; V/UHF's own questions go to the real
 * cores.  On MADE-UP bench numbers (vu_made.inc).  The Makefile's check for test_spur says nothing else in the fork switches to TX. */
#include "test_spur.c"
#include "meters.h"
#include "txswitch.h"
#include "vu_bench.h"

#define ON(bit) ((PMR171_VU_OPEN & (bit)) != 0)

static const txsw_row_t *row(void) { return txsw_row(TXSW_PMR171, 2u); }
static int rested = 1;      /* vu-70fm-rest: the meter's own rest read on the band */
int Pmr171Meters_VuRested(uint32_t hz) { (void)hz; return rested; }
static const txc_vu_t *rule(uint32_t hz) { return txc_vu_row(6u, 2u, hz, Pmr171TxCarrier_VuNarrow(hz)); }
/* as pmr171_txswitch_glue.c, pmr171_txpolicy_glue.c and the meters' glue have them (test_txrxswitch and test_txc_glue hold those) */
static int Pmr171TxSwitch_VuRefused(uint32_t hz)
{
    return txsw_vu_unknown(row(), hz) != 0u || (txsw_band(row(), hz) == TXSW_VU && !txc_vu_ready(rule(hz)));
}
int Pmr171TxSwitch_VuPath(uint32_t hz) { return txsw_band(row(), hz) == TXSW_VU; }
int Pmr171TxSwitch_VuKeyed(uint32_t hz) { return Pmr171TxSwitch_VuPath(hz) && !Pmr171TxSwitch_VuRefused(hz); }
float Pmr171TxSwitch_VuLeastW(uint32_t hz) { return Pmr171TxSwitch_VuRefused(hz) || rule(hz) == NULL ? 0.0f : rule(hz)->least_w; }
static int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t d)
{
    const uint8_t m = d == DEMOD_USB ? TXP_MODE_USB : d == DEMOD_LSB ? TXP_MODE_LSB : d == DEMOD_CW ? TXP_MODE_CW : d == DEMOD_AM ? TXP_MODE_AM
                    : d == DEMOD_FM ? TXP_MODE_FM : d == DEMOD_DIGI ? TXP_MODE_DIGI : TXP_MODE_COUNT;
    return !txsw_vu_mode_refused(row(), hz, m) ? 0 : Pmr171TxCarrier_SpurRefused(hz) ? (int)TXP_REFUSED_SPUR : (int)TXP_REFUSED_VU_MODE;
}
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t m) { return (txp_result_t)Pmr171TxSwitch_VuModeRefused(hz, m); }
static txp_result_t Pmr171TxPolicy_KeyUp(uint32_t hz, uint8_t m) { return Pmr171TxPolicy_Check(hz, m); }
static int Pmr171EepromCal_CouplingHeld(uint32_t hz)
{
    return !Pmr171TxSwitch_VuPath(hz) || meters_vu_known(Pmr171TxCarrier_VuIf(hz) ? meters_vu_if(METERS_PMR171, 2u, hz) : meters_vu_band(METERS_PMR171, 2u, hz));
}
static int aprs, keyer;
int Pmr171Aprs_Sound(void) { return aprs; }
int Pmr171Keyer_Sound(void) { return keyer; }

enum { FM, USB, LSB, FM5, FM_PC, FM_OWN, FM_APRS, FM_KEYER, USB_PC, USB_OWN, LSB_KEYER, CW, AM, DIGI, SAM, N };
static const struct { uint8_t mode; bool wide; uint8_t src; const char *nm; } snd[N] = {      /* src: 1 the computer, 2 the radio's own tones, 3 a packet, 4 the voice keyer */
    { DEMOD_FM, 0, 0, "FM" }, { DEMOD_USB, 0, 0, "USB" }, { DEMOD_LSB, 0, 0, "LSB" }, { DEMOD_FM, 1, 0, "FM 5 kHz" }, { DEMOD_FM, 0, 1, "FM, computer" },
    { DEMOD_FM, 0, 2, "FM, own tones" }, { DEMOD_FM, 0, 3, "FM, packet" }, { DEMOD_FM, 0, 4, "FM, voice keyer" }, { DEMOD_USB, 0, 1, "USB, computer" },
    { DEMOD_USB, 0, 2, "USB, own tones" }, { DEMOD_LSB, 0, 4, "LSB, voice keyer" }, { DEMOD_CW, 0, 0, "CW" }, { DEMOD_AM, 0, 0, "AM" }, { DEMOD_DIGI, 0, 0, "data" },
    { DEMOD_SAM, 0, 0, "SAM" } };
static void sound(unsigned s)
{
    set(snd[s].mode, snd[s].wide);
    ts.tx_audio_source = snd[s].src == 1u ? TX_AUDIO_DIG : TX_AUDIO_MIC;
    own_send = snd[s].src == 2u; pmr171_own_src = 0;     /* the key-up's own text sets the flag from the send, or the checks below miss it */
    aprs = snd[s].src == 3u; keyer = snd[s].src == 4u;
}

/* what the open steps are, in words of its own */
static int may(uint32_t hz, unsigned s)
{
    if (hz >= 144000000u && hz <= 148000000u) return ON(2) && (s == USB || s == LSB);
    if (hz >= 430000000u && hz <= 450000000u) return (ON(4) && (s == USB || s == LSB)) || (ON(1) && s == FM && hz >= VU70_HZ_CHIP);
    return 0;
}

static const uint32_t at[] = { 143999990u, 144000000u, 144010000u, 146520000u, 147990000u, 148000000u, 148000010u, 222100000u, 429999990u, 430000000u,
    430010000u, 431999990u, 432000000u, VU70_HZ_CHIP - 10u, VU70_HZ_CHIP, 435000000u, 445999990u, 446000000u, 449990000u, 450000000u, 450000010u };
enum { AT = sizeof at / sizeof at[0] };
static const struct { void (*ask)(void); const char *nm; } way[] = { { by_line, "PTT" }, { by_paddle, "paddle" }, { by_cat, "CAT or FT-817" }, { by_vox, "VOX" },
    { by_kbd, "keyboard" }, { by_other, "a link, Bluetooth, or an app's or the radio's own send" } };
enum { WAYS = sizeof way / sizeof way[0] };

/* a keyed move the radio takes: neither the carrier nor the PA switch refuses it.  On the two bands the carrier alone must */
static int taken(uint32_t f, uint32_t t)
{
    const int band = (t >= 144000000u && t <= 148000000u) || (t >= 430000000u && t <= 450000000u);
    return !Pmr171TxCarrier_MoveRefused(t) && (band || !txsw_move_refused(row(), f, 5u, t, 5u));
}

/* one key-up as set: 1 keyed at tx, 0 refused with a reason, the request dropped and nothing on */
static uint8_t why;
static int keys(void (*ask)(void), uint32_t dial, uint32_t tx)
{
    df.tune_new = dial;
    ask();
    pass();
    const bool on = ts.txrx_mode == TRX_MODE_TX;
    why = noted;
    const int r = on && keyups == 1 && notes == 0 && keyed_hz == tx ? 1 : !on && keyups == 0 && notes == 1 && noted != TXR_NONE && !ts.ptt_req ? 0 : -1;
    ts.txrx_mode = TRX_MODE_RX;
    pmr171_own_src = 0;     /* as RadioManagement_SwitchTxRx's end */
    return r;
}

int main(void)
{
    unsigned keyed = 0, refused = 0, moves = 0;
    /* the dial, however it got there (the knob, a link, CAT, a scan's stop, a channel): every way of asking, every sound */
    for (unsigned i = 0; i < AT; i++)
        for (unsigned s = 0; s < N; s++) {
            for (unsigned w = 0; w < WAYS; w++) {
                sound(s);
                const int is = keys(way[w].ask, at[i], at[i]);
                CHECK(is == may(at[i], s), "%s, %s at %u Hz: %d, reason %u", way[w].nm, snd[s].nm, (unsigned)at[i], is, why);
                if (is == 1) keyed++; else refused++;
            }
            /* TUNE: a steady tone in sideband, whatever the source is set to; never in FM or anything else */
            sound(s); df.tune_new = at[i];
            const int side = snd[s].mode == DEMOD_USB || snd[s].mode == DEMOD_LSB, on = RadioManagement_Tune(true);
            CHECK(on == (side && may(at[i], USB)) && on == (keyups == 1), "TUNE, %s at %u Hz: %d, reason %u", snd[s].nm, (unsigned)at[i], on, noted);
            /* a send's own question, before it starts: 80 wherever its sideband would key from the microphone, whatever the source is set to */
            sound(s);
            if (side && may(at[i], USB)) CHECK(Pmr171TxCarrier_OwnNo(at[i]) == TXR_VU_MIC, "a send's pre-check, %s at %u Hz: %u", snd[s].nm, (unsigned)at[i], Pmr171TxCarrier_OwnNo(at[i]));
        }
    /* HF and 6 m, sideband: a send of the radio's own is answered as the microphone is, and its pre-check never says a word */
    unsigned hf = 0;
    for (uint32_t h = 1800000u; h <= 54000000u; h += 50000u)
        for (unsigned s = USB; s <= LSB; s++)
            for (unsigned src = 0; src < 2u; src++) {
                sound(s); ts.tx_audio_source = src ? TX_AUDIO_DIG : TX_AUDIO_MIC;
                const int mic = keys(by_other, h, h);
                const uint8_t said = why;
                sound(s); ts.tx_audio_source = src ? TX_AUDIO_DIG : TX_AUDIO_MIC; own_send = 1;
                const int own = keys(by_other, h, h);
                CHECK(own == mic && (own == 1 || why == said) && Pmr171TxCarrier_OwnNo(h) == TXR_NONE, "%s at %u Hz: the microphone %d (%u), a send %d (%u)", snd[s].nm, (unsigned)h, mic, said, own, why);
                hf += own == 1;
            }
    CHECK(hf > 1000u, "%u sends keyed on HF", hf);
    /* a channel's or a repeater's shift, and split: the TX frequency comes from the other VFO, either way round; XIT moves it */
    for (unsigned i = 0; i < AT; i++)
        for (unsigned j = 0; j < AT; j++)
            for (unsigned s = 0; s < N; s++) {
                sound(s);
                split = true; on_b = (i + j) % 2u != 0u;
                vfo[on_b ? VFO_A : VFO_B].band[0].dial_value = at[j];
                const int is = keys(by_line, at[i], at[j]);
                CHECK(is == may(at[j], s), "split, %s, RX %u, TX %u Hz: %d, reason %u", snd[s].nm, (unsigned)at[i], (unsigned)at[j], is, why);
            }
    for (unsigned i = 0; i < AT; i++)
        for (int32_t x = -9990; x <= 9990; x += 9980 / 2)
            for (unsigned s = 0; s < N; s++) {
                sound(s);
                xit = x;
                const uint32_t tx = (uint32_t)((int32_t)at[i] + x);
                const int is = keys(by_other, at[i], tx);
                CHECK(is == may(tx, s), "XIT %d, %s at %u Hz: %d, reason %u", (int)x, snd[s].nm, (unsigned)at[i], is, why);
            }
    /* a keyed move: from each place that keys, and from 20 m, to every other: only within the band, the sound's own places, and never over the FM edge */
    static const uint32_t from_hf[] = { 14200000u };
    for (unsigned i = 0; i < AT + 1u; i++)
        for (unsigned s = 0; s < N; s++) {
            const uint32_t f = i < AT ? at[i] : from_hf[0];
            if (s == SAM || (i < AT && !may(f, s))) continue;
            sound(s);
            const int k = Pmr171TxCarrier_Key(f);
            CHECK(k == 0, "%s keyed at %u Hz: %d", snd[s].nm, (unsigned)f, k);
            if (k != 0) continue;
            for (uint32_t t = 100000000u; t <= 470000000u; t += 499990u) {
                const int in = i < AT && may(t, s) && (t < 300000000u) == (f < 300000000u), no = !taken(f, t);
                moves += !no;
                CHECK(no == !in, "%s, moved from %u to %u Hz: %s", snd[s].nm, (unsigned)f, (unsigned)t, no ? "refused" : "taken");
            }
            for (unsigned j = 0; j < AT; j++) {
                const int in = i < AT && may(at[j], s) && (at[j] < 300000000u) == (f < 300000000u);
                CHECK(taken(f, at[j]) == in, "%s, moved from %u to %u Hz", snd[s].nm, (unsigned)f, (unsigned)at[j]);
            }
            Pmr171TxCarrier_Unkey(0); Pmr171TxCarrier_Unkey(1);
        }
    CHECK((keyed != 0u) == (PMR171_VU_OPEN != 0) && (moves != 0u) == (PMR171_VU_OPEN != 0), "%u key-ups, %u moves", keyed, moves);
    /* what a refusal says */
    static const struct { uint32_t hz; uint8_t s; int bits; uint8_t says; } word[] = {   /* bits: the sum it is said at, -1 any */
        { 146520000u, FM, 0, TXR_SPUR }, { 146520000u, FM, 1, TXR_SPUR }, { 146520000u, FM, 2, TXR_VU_MODE }, { 146520000u, FM_APRS, 7, TXR_VU_MODE },
        { 146520000u, CW, 2, TXR_VU_MODE }, { 146520000u, AM, 7, TXR_VU_MODE }, { 146520000u, DIGI, 7, TXR_VU_MODE }, { 146520000u, USB_PC, 2, TXR_VU_MIC }, { 146520000u, USB_OWN, 2, TXR_VU_MIC }, { 446000000u, USB_OWN, 4, TXR_VU_MIC }, { 446000000u, USB_OWN, 7, TXR_VU_MIC },
        { 446000000u, CW, -1, TXR_VU_MODE }, { 446000000u, AM, -1, TXR_VU_MODE }, { 446000000u, DIGI, -1, TXR_VU_MODE }, { 446000000u, USB, 3, TXR_VU_MODE },
        { 446000000u, FM5, 1, TXR_VU_NARROW }, { 446000000u, FM_PC, 1, TXR_VU_MIC }, { 446000000u, FM5, 5, TXR_VU_NARROW }, { 446000000u, FM_APRS, 7, TXR_VU_MIC },
        { 446000000u, FM5, 4, TXR_VU_MODE }, { 446000000u, FM, 4, TXR_VU_UNKNOWN }, { 446000000u, USB_PC, 4, TXR_VU_MIC }, { 430010000u, FM, 1, TXR_VU_UNKNOWN },
        { 430010000u, FM, 5, TXR_VU_MODE }, { 446000000u, FM, 2, TXR_VU_UNKNOWN } };
    for (unsigned i = 0; i < sizeof word / sizeof word[0]; i++) {
        if (word[i].bits >= 0 && word[i].bits != PMR171_VU_OPEN) continue;
        sound(word[i].s);
        CHECK(keys(by_line, word[i].hz, word[i].hz) == 0 && why == word[i].says, "%s at %u Hz says %u, not %u", snd[word[i].s].nm, (unsigned)word[i].hz, why, word[i].says);
    }
    /* vu-70fm-rest: with the meter's rest not read nothing keys on either band, by any way, and the open steps' own say so (85) */
    for (unsigned r = 0; r < 2u; r++) {
        rested = (int)r;
        unsigned said = 0;
        for (unsigned i = 0; i < AT; i++)
            for (unsigned s = 0; s < N; s++)
                for (unsigned w = 0; w < WAYS; w++) {
                    sound(s);
                    const int is = keys(way[w].ask, at[i], at[i]);
                    CHECK(is == (r != 0u && may(at[i], s)) && (r != 0u || !may(at[i], s) || why == TXR_VU_REST), "rest read %u, %s, %s at %u Hz: %d, reason %u", r, way[w].nm, snd[s].nm, (unsigned)at[i], is, why);
                    said += why == TXR_VU_REST && !is;
                }
        CHECK((said != 0u) == (r == 0u && PMR171_VU_OPEN != 0), "rest read %u: said %u times", r, said);
        for (uint32_t h = 1800000u; h <= 54000000u; h += 100000u) { sound(USB); (void)keys(by_line, h, h); CHECK(why != TXR_VU_REST, "HF asks for V/UHF's rest"); }
    }
    /* with no ITU region picked the BK4819's own FM goes out at watts nobody has read: a region first (3); sideband by the IF path is as it was */
    for (unsigned i = 0; i < AT; i++)
        for (unsigned s = 0; s < N; s++) {
            const int fm = s == FM && may(at[i], FM);
            for (plan_v = 0; plan_v <= EEPROMCAL_PLAN_ITU3; plan_v++) {
                sound(s);
                const int is = keys(by_line, at[i], at[i]);
                CHECK(is == (may(at[i], s) && (!fm || plan_v != EEPROMCAL_PLAN_ALL)) && (is || !fm || why == TXR_NO_REGION), "region %u, %s at %u Hz: %d, reason %u", plan_v, snd[s].nm, (unsigned)at[i], is, why);
            }
            plan_v = EEPROMCAL_PLAN_ITU2;
        }
    /* an own send in FM (an SSTV picture) reads one text over all of 70 cm, at every sum: it isn't the microphone's */
    for (uint32_t h = 430000000u; h <= 450000000u; h += 5000u) {
        sound(FM);
        const uint8_t no = Pmr171TxCarrier_OwnNo(h);
        CHECK(no == TXR_VU_MIC, "a send in FM at %u Hz: %u", (unsigned)h, no);
    }
    printf("vu ways, steps %d: %u keyed, %u refused, %u moves taken, %d failed\n", (int)PMR171_VU_OPEN, keyed, refused, moves, fails);
    return fails != 0;
}
