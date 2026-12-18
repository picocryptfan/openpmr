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
enum { DigitalMode_None = 0, DigitalMode_RTTY = 1, DigitalMode_BPSK = 2 };
static uint8_t pmr171_ft8_mode, pmr171_decoder, last_ft = 1, last_js = 3;
static int sb_now(unsigned h);

#include MKG_FN
/* round 3: CAT's mode set (pmr171_cat_glue.c) and SSTV's send and mirror rule (pmr171_dec_glue.c), cut out too */
#include "cat_dispatch.h"
#include "decrx.h"
enum { FREQ_IQ_CONV_MODE_OFF = 0, TX_AUDIO_MIC = 0, TX_AUDIO_DIG = 2 };
static uint8_t auto_lsb;   /* UHSDR's LSB/USB auto-select for DIGI: the side by frequency, 1 below 10 MHz */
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
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 1; auto_lsb = 0;   /* the user's LSB above 10 MHz */
    CHECK(Pmr171Cat_ModeApply(&w, 0) == 1 && ts.digi_lsb == 1);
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
    printf("test_modekey_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
