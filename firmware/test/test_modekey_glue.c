/* sideband-free part 3: the MODE key glue's side functions (sb_now, sb_start, sb_set; pmr171_modekey_glue.c,
 * cut out by the Makefile). RTTY, PSK and CW start on USB until the user first picks a side (CLAUDE.md: "USB is
 * their default"), then on the last pick; a flip writes the side where UHSDR keeps it and sets the demod. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "uikeys.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum { DEMOD_USB = 1, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI, DEMOD_SAM };
static struct { uint8_t dmod_mode, digi_lsb, digital_mode, iq_freq_mode, tx_audio_source; bool cw_lsb; } ts;
static uint8_t sb_mem[UK_MODES];
static uint8_t sb_auto = UK_MODES, sb_auto_lsb;   /* #72: SSTV's start side, not a pick */
/* round 4: Pmr171ModeKey_Now (what the pushed SETTING's Mode row sends) and note() cut out too */
#define USE_FREEDV   /* sb-digi: FreeDV's pick too; UHSDR's order (radio_management.h) */
enum { DigitalMode_None = 0, DigitalMode_FreeDV, DigitalMode_RTTY, DigitalMode_BPSK };
static uint8_t pmr171_ft8_mode, pmr171_decoder, last_ft = 1, last_js = 3;
static int sb_now(unsigned h);
static uint16_t pmr171_sb_keep[UK_SB_KEEP_IDS];   /* sb-poweroff: the picks saved with the settings */
void Pmr171ModeKey_DigiStart(void);
void Pmr171ModeKey_SbLoad(void);

#include MKG_FN
/* round 3: CAT's mode set (pmr171_cat_glue.c) and SSTV's send and mirror rule (pmr171_dec_glue.c), cut out too */
#include "cat_dispatch.h"
#include "decrx.h"
enum { FREQ_IQ_CONV_MODE_OFF = 0, TX_AUDIO_MIC = 0, TX_AUDIO_DIG = 2 };
static uint8_t auto_lsb;   /* UHSDR's LSB/USB auto-select for DIGI: the side by frequency, 1 below 10 MHz */
__attribute__((unused)) /* the CAT glue asks it no more (mode-hidden-cat) */
static int RadioManagement_IsApplicableDemodMode(uint8_t d) { if (d == DEMOD_DIGI) ts.digi_lsb = auto_lsb; return 1; }
static void RadioManagement_SetDemodMode(uint8_t d) { ts.dmod_mode = d; }
#include CATG_FN
#include <string.h>
#include "sbflip.h"
static struct sbflip DF;   /* round 4: dec_flip's own, as in pmr171_dec_glue.c */
static uint32_t open_rate;
static bool df_lsb;
#include DECG_FN
#include OPG_FN           /* round 4: STATE's mode (pmr171_oproto_glue.c) */

/* round 4: after a way in, STATE's mode carries the side (link 2 CW, 3 CW-R, 6 DIGI-L, 7 DIGI-U) and the Mode row
 * (the pushed SETTING) keeps the mode on both sides */
static int carries(unsigned mode, int lsb)
{
    const uint8_t want = mode == UK_MD_CW ? (lsb ? 3u : 2u) : (lsb ? 6u : 7u);
    return mode_out() == want && Pmr171ModeKey_Now() == mode;
}

int main(void)
{
    /* the default: UHSDR's side by frequency was LSB (7 MHz); no pick yet: USB */
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY); CHECK(ts.digi_lsb == 0);
    ts.digi_lsb = 1; sb_start(UK_MD_PSK);  CHECK(ts.digi_lsb == 0);
    ts.cw_lsb = true; sb_start(UK_MD_CW);  CHECK(!ts.cw_lsb);
    /* after a pick of LSB, LSB; a pick of USB, USB */
    uk_sb_note(sb_mem, UK_MD_RTTY, 1); ts.digi_lsb = 0; sb_start(UK_MD_RTTY); CHECK(ts.digi_lsb == 1);
    ts.digi_lsb = 1; sb_start(UK_MD_PSK); CHECK(ts.digi_lsb == 0);   /* PSK's own pick, not RTTY's */
    /* round 5: CW has no side to pick: a note is not kept, and CW starts on its one side, the upper */
    uk_sb_note(sb_mem, UK_MD_CW, 1); CHECK(sb_mem[UK_MD_CW] == 0); ts.cw_lsb = true; sb_start(UK_MD_CW); CHECK(!ts.cw_lsb);
    /* modes with no side, or kept in the demod, leave both flags */
    const unsigned other[] = { UK_MD_FM, UK_MD_AM, UK_MD_USB, UK_MD_FT8, UK_MD_APRS };
    for (unsigned i = 0; i < sizeof other / sizeof other[0]; i++) {
        ts.digi_lsb = 1; ts.cw_lsb = true; sb_start(other[i]); CHECK(ts.digi_lsb == 1 && ts.cw_lsb);
    }
    /* sb_now: the side each mode keeps, read where it lives; -1 when the demod isn't that mode's */
    ts.dmod_mode = DEMOD_DIGI; ts.digi_lsb = 1; CHECK(sb_now(UK_MD_RTTY) == 1 && sb_now(UK_MD_PSK) == 1);
    ts.digi_lsb = 0; CHECK(sb_now(UK_MD_RTTY) == 0);
    ts.dmod_mode = DEMOD_USB; CHECK(sb_now(UK_MD_RTTY) == -1 && sb_now(UK_MD_CW) == -1 && sb_now(UK_MD_FT8) == 0);
    ts.dmod_mode = DEMOD_LSB; CHECK(sb_now(UK_MD_FT8) == 1 && sb_now(UK_MD_SSTV) == 1 && sb_now(UK_MD_NAVTEX) == 1);
    ts.dmod_mode = DEMOD_CW; ts.cw_lsb = true; CHECK(sb_now(UK_MD_CW) == -1); ts.cw_lsb = false; CHECK(sb_now(UK_MD_CW) == -1);
    ts.dmod_mode = DEMOD_FM; CHECK(sb_now(UK_MD_FT8) == -1 && sb_now(UK_MD_FM) == -1 && sb_now(UK_MD_APRS) == -1);
    /* sb_set: the flag written, the demod returned; the other flag untouched */
    ts.digi_lsb = 0; ts.cw_lsb = false; CHECK(sb_set(UK_MD_RTTY, 1) == DEMOD_DIGI && ts.digi_lsb == 1 && !ts.cw_lsb);
    CHECK(sb_set(UK_MD_PSK, 0) == DEMOD_DIGI && ts.digi_lsb == 0);
    /* round 5: LSB or USB picked in CW is no flip: it leaves for SSB, as from AM */
    CHECK(uk_sb_flip(UK_MD_CW, 0, UK_MD_LSB) == -1 && uk_sb_flip(UK_MD_CW, 1, UK_MD_USB) == -1);
    ts.digi_lsb = 1; ts.cw_lsb = true;
    CHECK(sb_set(UK_MD_FT8, 1) == DEMOD_LSB && sb_set(UK_MD_SSTV, 0) == DEMOD_USB && ts.digi_lsb == 1 && ts.cw_lsb);
    /* round 3, a band change in CW: the user's side, USB until a pick, never UHSDR's LSB below 10 MHz */
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    CHECK(Pmr171ModeKey_CwLsb() == 0);
    uk_sb_note(sb_mem, UK_MD_CW, 1); CHECK(Pmr171ModeKey_CwLsb() == 0);   /* round 5: always the upper side */
    /* round 3, CAT sets DIGI: no side named keeps the user's (the auto side would be LSB); a named side is set */
    struct cat_rsel w = { CAT_RM_DIGI, 0, 0 };
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0; auto_lsb = 1;
    CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);
    /* sb-digi round 2 (the coordinator's decision, 20 Dec 2026): no side named gives plain DIGI its own pick, never the
     * side another mode left in ts.digi_lsb; round 3 kept that side because DIGI had no pick of its own then */
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 1; auto_lsb = 0;   /* an LSB left over, above 10 MHz */
    CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.digi_lsb == 0);   /* DIGI's own: USB, none picked */
    sb_mem[UK_MD_RTTY] = 2u; ts.dmod_mode = DEMOD_USB; ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 1;   /* after RTTY on LSB */
    CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.digital_mode == DigitalMode_None && ts.digi_lsb == 0);
    CHECK(sb_mem[UK_MD_DIGI] == 0 && sb_mem[UK_MD_RTTY] == 2u);   /* not counted as a pick */
    sb_mem[UK_MD_DIGI] = 2u; ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0;   /* DIGI's own LSB, a USB left over */
    CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.digi_lsb == 1 && sb_mem[UK_MD_DIGI] == 2u);
    sb_mem[UK_MD_DIGI] = 0; sb_mem[UK_MD_RTTY] = 0; ts.digital_mode = DigitalMode_None;
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0; auto_lsb = 0; w.digi_lsb = 1;
    CHECK(Pmr171Cat_ModeApply(&w, 1) == 1 && ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    /* round 3, SSTV: sends on LSB as on USB, with the digital source; never on FM; its audio isn't mirrored */
    ts.tx_audio_source = TX_AUDIO_DIG;
    ts.dmod_mode = DEMOD_LSB; CHECK(ssb_dig());
    ts.dmod_mode = DEMOD_USB; CHECK(ssb_dig());
    ts.dmod_mode = DEMOD_FM; CHECK(!ssb_dig());
    ts.dmod_mode = DEMOD_LSB; ts.tx_audio_source = TX_AUDIO_MIC; CHECK(!ssb_dig());
    CHECK(!dec_mirror(DECRX_SSTV) && dec_mirror(DECRX_NAVTEX) && dec_mirror(DECRX_DSC_HF) && dec_mirror(DECRX_HELL) && dec_mirror(DECRX_WEFAX));
    /* round 4, CW at power-on and after a CW dial-mode change: the user's side, USB until a pick, not noted */
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    ts.cw_lsb = true; Pmr171ModeKey_CwStart(); CHECK(!ts.cw_lsb && sb_mem[UK_MD_CW] == 0);
    uk_sb_note(sb_mem, UK_MD_CW, 1); ts.cw_lsb = true; Pmr171ModeKey_CwStart(); CHECK(!ts.cw_lsb);   /* round 5: a saved CW-L too */
    /* round 4, STATE and the pushed SETTING after each way in */
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    pmr171_ft8_mode = 0; pmr171_decoder = 0;
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY;
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY); CHECK(carries(UK_MD_RTTY, 0));          /* the first pick: USB */
    ts.dmod_mode = sb_set(UK_MD_RTTY, 1); CHECK(carries(UK_MD_RTTY, 1));           /* MODE key or Mode row: LSB */
    ts.digi_lsb = 0; CHECK(carries(UK_MD_RTTY, 0));                                /* UHSDR's menu: USB, noted */
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY); CHECK(carries(UK_MD_RTTY, 0));          /* so back in RTTY: USB */
    w.mode = CAT_RM_DIGI; w.digi_lsb = 1; auto_lsb = 0;
    CHECK(Pmr171Cat_ModeApply(&w, 1) == 1 && carries(UK_MD_RTTY, 1));             /* CAT or STATE_SET names LSB */
    ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 0; CHECK(carries(UK_MD_PSK, 0));
    ts.dmod_mode = sb_set(UK_MD_PSK, 1); CHECK(carries(UK_MD_PSK, 1));
    ts.dmod_mode = DEMOD_CW; ts.digital_mode = DigitalMode_None;
    Pmr171ModeKey_CwStart(); CHECK(carries(UK_MD_CW, 0));                          /* power-on, dial-mode change */
    ts.cw_lsb = false; w.mode = CAT_RM_CW; w.cw_lsb = 1;
    (void)Pmr171Cat_ModeApply(&w, 1); CHECK(carries(UK_MD_CW, 0));               /* round 5: a CW-L or CW-R request: CW */
    ts.cw_lsb = Pmr171ModeKey_CwLsb() != 0; CHECK(carries(UK_MD_CW, 0));          /* band change: the one side */
    ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;   /* am-fm-translation: CAT and the link set FM and AM with Freq. translation off */
    w.mode = CAT_RM_FM; CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.dmod_mode == DEMOD_FM);
    w.mode = CAT_RM_AM; CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.dmod_mode == DEMOD_AM);
    ts.dmod_mode = DEMOD_CW;
    ts.cw_lsb = true; Pmr171ModeKey_CwStart(); CHECK(carries(UK_MD_CW, 0));       /* a saved CW-L: CW */
    /* round 4, dec_flip: USB untouched; LSB the audio turned over (as sbflip_run on its own); a new rate set again;
     * a rate sbflip can't take: no feed, and no new try each block */
    {
        static float x[480], ref[480], in[480];
        for (unsigned i = 0; i < 480; i++) in[i] = (float)((i * 37u) % 101u) / 50.0f - 1.0f;
        memcpy(x, in, sizeof x); open_rate = 12000; df_lsb = false;
        CHECK(dec_flip(x, 480, false) && memcmp(x, in, sizeof x) == 0);
        struct sbflip r; CHECK(sbflip_init(&r, 12000));
        memcpy(ref, in, sizeof ref); sbflip_run(&r, ref, 480);
        CHECK(dec_flip(x, 480, true) && memcmp(x, ref, sizeof x) == 0 && memcmp(x, in, sizeof x) != 0);
        open_rate = 24000; CHECK(dec_flip(x, 480, true) && DF.rate == 24000);
        open_rate = 8000; CHECK(!dec_flip(x, 480, true) && DF.rate == 8000 && !dec_flip(x, 480, true));
        open_rate = 12000; CHECK(dec_flip(x, 480, true) && DF.rate == 12000);
    }
    /* sb-poweroff: each mode's pick is saved with the settings and back after a restart (README's known bug:
     * "The sideband you pick for a digital mode is lost at power-off"); USB when nothing is saved; CW keeps none */
    {
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;
        sb_auto = UK_MODES; pmr171_decoder = 0;
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 1;
        CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY);                       /* RTTY picked on LSB (UHSDR's menu) */
        ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 0;
        CHECK(Pmr171ModeKey_Now() == UK_MD_PSK);                        /* PSK on USB */
        ts.dmod_mode = DEMOD_LSB; ts.digital_mode = DigitalMode_None; pmr171_ft8_mode = 1;
        CHECK(Pmr171ModeKey_Now() == UK_MD_FT8);                        /* FT8 on LSB */
        pmr171_ft8_mode = 0;
        uint16_t store[UK_SB_KEEP_IDS];                                 /* the settings saved at power off */
        memcpy(store, pmr171_sb_keep, sizeof store);
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;          /* power off: RAM gone */
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;
        memcpy(pmr171_sb_keep, store, sizeof store);                    /* start: the settings load */
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 0;
        Pmr171ModeKey_SbLoad();
        CHECK(ts.digi_lsb == 1);                                        /* back in RTTY on its LSB */
        CHECK(uk_sb_pick(sb_mem, UK_MD_RTTY) == 1 && sb_mem[UK_MD_PSK] == 1 && uk_sb_pick(sb_mem, UK_MD_FT8) == 1);
        CHECK(sb_mem[UK_MD_SSTV] == 0 && sb_mem[UK_MD_JS8] == 0 && sb_mem[UK_MD_CW] == 0);   /* none picked: none */
        ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 1; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);
        ts.digital_mode = DigitalMode_RTTY; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 1);
        ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0; Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 0);   /* not in DIGI: untouched */
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;   /* a new store, or a settings reset */
        ts.dmod_mode = DEMOD_DIGI; ts.digi_lsb = 1; Pmr171ModeKey_SbLoad();
        CHECK(ts.digi_lsb == 0 && !uk_sb_pick(sb_mem, UK_MD_RTTY) && !uk_sb_pick(sb_mem, UK_MD_FT8));   /* USB */
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0xffffu;   /* a store with every pair 3 */
        Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 0 && sb_mem[UK_MD_RTTY] == 0 && sb_mem[UK_MD_CW] == 0);
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0xaaaau;   /* every pair LSB: CW keeps none */
        Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 1 && sb_mem[UK_MD_CW] == 0 && sb_mem[UK_MD_AM] == 0 && sb_mem[UK_MD_RTTY] == 2);
        ts.dmod_mode = DEMOD_CW; ts.digital_mode = DigitalMode_None; ts.cw_lsb = true;
        Pmr171ModeKey_CwStart(); CHECK(!ts.cw_lsb);                     /* CW: its one side, as before */
    }
    /* sb-digi: plain DIGI and FreeDV keep a pick of their own, USB until the first, back after a restart; a codec
     * change starts the new codec on its own pick (RTTY and PSK keep theirs) */
    {
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;
        sb_auto = UK_MODES; pmr171_decoder = 0; pmr171_ft8_mode = 0;
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 1;
        Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);              /* plain DIGI, the first time: USB */
        CHECK(sb_now(UK_MD_DIGI) == 0 && sb_now(UK_MD_FDV) == 0);
        ts.dmod_mode = sb_set(UK_MD_DIGI, 1); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
        CHECK(carries(UK_MD_DIGI, 1) && sb_mem[UK_MD_DIGI] == 2u);     /* DIGI on LSB, noted */
        ts.digital_mode = DigitalMode_FreeDV; Pmr171ModeKey_DigiStart();
        CHECK(ts.digi_lsb == 0 && Pmr171ModeKey_Now() == UK_MD_FDV);    /* FreeDV: its own USB, not DIGI's LSB */
        ts.digi_lsb = 1; CHECK(Pmr171ModeKey_Now() == UK_MD_FDV && sb_mem[UK_MD_FDV] == 2u);   /* FreeDV on LSB */
        ts.digital_mode = DigitalMode_RTTY; Pmr171ModeKey_DigiStart();
        CHECK(ts.digi_lsb == 0 && Pmr171ModeKey_Now() == UK_MD_RTTY);   /* RTTY: its own USB */
        ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 1; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);
        ts.digital_mode = DigitalMode_None; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 1);   /* back to DIGI's LSB */
        ts.dmod_mode = sb_set(UK_MD_DIGI, 0); CHECK(carries(UK_MD_DIGI, 0) && sb_mem[UK_MD_DIGI] == 1u);
        ts.dmod_mode = sb_set(UK_MD_DIGI, 1); CHECK(carries(UK_MD_DIGI, 1));
        uint16_t store[UK_SB_KEEP_IDS];                                 /* power off */
        memcpy(store, pmr171_sb_keep, sizeof store);
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;
        memcpy(pmr171_sb_keep, store, sizeof store);                    /* start */
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 0;
        Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 1);                /* back in plain DIGI on its LSB */
        CHECK(sb_mem[UK_MD_DIGI] == 2u && sb_mem[UK_MD_FDV] == 2u && sb_mem[UK_MD_RTTY] == 1u && sb_mem[UK_MD_PSK] == 0);
        ts.digital_mode = DigitalMode_FreeDV; ts.digi_lsb = 0; Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 1);
        ts.digital_mode = DigitalMode_RTTY; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;   /* an empty store: USB */
        ts.digital_mode = DigitalMode_None; ts.digi_lsb = 1; Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 0);
        ts.digital_mode = DigitalMode_FreeDV; ts.digi_lsb = 1; Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 0);
        CHECK(sb_mem[UK_MD_DIGI] == 0 && sb_mem[UK_MD_FDV] == 0);
        /* still none: CW, AM, FM, APRS keep no pick */
        const unsigned none[] = { UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_APRS };
        for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++) {
            uk_sb_note(sb_mem, none[i], 1); CHECK(sb_mem[none[i]] == 0 && sb_now(none[i]) == -1);
        }
    }
    printf("test_modekey_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
