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
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };   /* review-333-3 L5: Pmr171ModeKey_DigiStart reads it */
static struct { uint8_t dmod_mode, digi_lsb, digital_mode, iq_freq_mode, tx_audio_source, txrx_mode; bool cw_lsb; const struct { uint8_t band_mode; } *band; } ts;
static uint8_t sb_mem[UK_MODES];
static uint8_t sb_auto = UK_MODES, sb_auto_lsb;   /* #72: SSTV's start side, not a pick */
static uint32_t sb_old;                            /* sb-pick: modes with an older build's pick */
static uint8_t sb_hold = UK_MODES, sb_hold_lsb;   /* sb-pick: a side a program holds */
static uint8_t sb_oth;   /* side-lows */
static bool sb_by_hand;   /* app-hand */
static bool sb_prog;
static uint8_t voice_dm, voice_band = 0xFFu;   /* decoder-side 2 */
static uint16_t on_chan = 0xFFFFu, voice_ch;   /* dec-chan */
static uint8_t stop_owed;   /* stop-keyed: Now leaves voice_dm while it is set */
static uint8_t last_heard = UK_MODES, last_dmod;  /* decoder-side: Now's last look */
static struct { uint32_t tune_new; } df;   /* sideband-auto: sb_start reads the dial */
/* round 4: Pmr171ModeKey_Now (what the pushed SETTING's Mode row sends) and note() cut out too */
enum { DigitalMode_None = 0, DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK };
static uint8_t pmr171_ft8_mode, pmr171_decoder, last_ft = 1, last_js = 3;
static int sb_now(unsigned h);
static uint16_t pmr171_sb_keep[UK_SB_KEEP_IDS];   /* sb-poweroff: the picks saved with the settings */
void Pmr171ModeKey_DigiStart(void);
void Pmr171ModeKey_SbLoad(void);
uint16_t Pmr171ModeKey_SideAt(unsigned h, uint16_t dm, uint32_t hz);   /* review-239 round 2: SbLoad's demod start */

enum { VFO_MAX = 2, MAX_BANDS = 20 };   /* freedv-out: the band memories fdv_gone reads */
typedef struct { uint32_t dial_value; uint32_t decod_mode, digital_mode; } VfoReg;
static struct { VfoReg band[MAX_BANDS]; } vfo[VFO_MAX];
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
static bool is_vfo_b(void) { return false; }
static uint8_t Pmr171Cat_CwCode(int link, int b, uint8_t code) { (void)link; (void)b; return code; }   /* test_modeset_glue */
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
    static const uint8_t band0[1] = { 0 };
    ts.band = (const void *)band0;
    /* the default: UHSDR's side by frequency was LSB (7 MHz); no pick yet: USB */
    ts.digi_lsb = 0; sb_start(UK_MD_RTTY, 7085000u); CHECK(ts.digi_lsb == 1);   /* sb-rtty: RTTY's own LSB on HF */
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY, 50300000u); CHECK(ts.digi_lsb == 0);   /* and USB from 6 m up */
    ts.digi_lsb = 1; sb_start(UK_MD_PSK, 7085000u);  CHECK(ts.digi_lsb == 0);
    ts.cw_lsb = true; sb_start(UK_MD_CW, 7085000u);  CHECK(!ts.cw_lsb);
    /* after a pick of LSB, LSB; a pick of USB, USB */
    uk_sb_note(sb_mem, UK_MD_RTTY, 1); ts.digi_lsb = 0; sb_start(UK_MD_RTTY, 7085000u); CHECK(ts.digi_lsb == 1);
    ts.digi_lsb = 1; sb_start(UK_MD_PSK, 7085000u); CHECK(ts.digi_lsb == 0);   /* PSK's own pick, not RTTY's */
    /* round 5: CW has no side to pick: a note is not kept, and CW starts on its one side, the upper */
    uk_sb_note(sb_mem, UK_MD_CW, 1); CHECK(sb_mem[UK_MD_CW] == 0); ts.cw_lsb = true; sb_start(UK_MD_CW, 7085000u); CHECK(!ts.cw_lsb);
    /* modes with no side, or kept in the demod, leave both flags */
    const unsigned other[] = { UK_MD_FM, UK_MD_AM, UK_MD_USB, UK_MD_FT8, UK_MD_APRS };
    for (unsigned i = 0; i < sizeof other / sizeof other[0]; i++) {
        ts.digi_lsb = 1; ts.cw_lsb = true; sb_start(other[i], 7085000u); CHECK(ts.digi_lsb == 1 && ts.cw_lsb);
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
    /* round 3, SSTV: sends on LSB as on USB; never on FM; its audio isn't mirrored */
    ts.tx_audio_source = TX_AUDIO_DIG;
    ts.dmod_mode = DEMOD_LSB; CHECK(ssb_now());
    ts.dmod_mode = DEMOD_USB; CHECK(ssb_now());
    ts.dmod_mode = DEMOD_FM; CHECK(!ssb_now());
    ts.dmod_mode = DEMOD_LSB; ts.tx_audio_source = TX_AUDIO_MIC; CHECK(ssb_now());   /* own-source: whatever the setting is */
    CHECK(!dec_mirror(DECRX_SSTV) && dec_mirror(DECRX_NAVTEX) && dec_mirror(DECRX_DSC_HF) && dec_mirror(DECRX_HELL) && dec_mirror(DECRX_WEFAX));
    /* round 4, CW at power-on and after a CW dial-mode change: the user's side, USB until a pick, not noted */
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    ts.cw_lsb = true; Pmr171ModeKey_CwStart(); CHECK(!ts.cw_lsb && sb_mem[UK_MD_CW] == 0);
    uk_sb_note(sb_mem, UK_MD_CW, 1); ts.cw_lsb = true; Pmr171ModeKey_CwStart(); CHECK(!ts.cw_lsb);   /* round 5: a saved CW-L too */
    /* round 4, STATE and the pushed SETTING after each way in */
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    pmr171_ft8_mode = 0; pmr171_decoder = 0;
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY;
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY, 50300000u); CHECK(carries(UK_MD_RTTY, 0));         /* the first start on 6 m: USB (sb-rtty) */
    df.tune_new = 7085000u;   /* sb-pick: the picks made on 40 m, where USB is against the rule and kept */
    ts.dmod_mode = sb_set(UK_MD_RTTY, 1); CHECK(carries(UK_MD_RTTY, 1));           /* MODE key or Mode row: LSB */
    ts.digi_lsb = 0; CHECK(carries(UK_MD_RTTY, 0));                                /* UHSDR's menu: USB, noted */
    ts.digi_lsb = 1; sb_start(UK_MD_RTTY, 7085000u); CHECK(carries(UK_MD_RTTY, 0));          /* so back in RTTY: USB */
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
        sb_auto = UK_MODES; pmr171_decoder = 0; df.tune_new = 0;   /* no band: RTTY's own side is USB */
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
        CHECK(uk_sb_pick(sb_mem, UK_MD_RTTY) == 1 && sb_mem[UK_MD_PSK] == 0 && uk_sb_pick(sb_mem, UK_MD_FT8) == 1);   /* sb-pick: PSK's USB is its own */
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
    {   /* freedv-out: a radio left in FreeDV, and each VFO's band memories: plain SSB on FreeDV's own old side, never keyed; no other
         * memory or start-up mode moves */
        static const uint8_t dm[] = { DEMOD_DIGI, DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_FM };
        for (int lsb = 0; lsb < 2; lsb++)
            for (uint8_t start = 0; start <= DigitalMode_BPSK; start++) {
                static VfoReg was[VFO_MAX][MAX_BANDS];
                const uint8_t side = lsb ? DEMOD_LSB : DEMOD_USB;
                for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
                uk_sb_note(sb_mem, UK_MD_FDV, lsb); uk_sb_keep(pmr171_sb_keep, sb_mem);
                pmr171_decoder = 0; pmr171_ft8_mode = 0;
                for (unsigned v = 0; v < VFO_MAX; v++)
                    for (unsigned b = 0; b < MAX_BANDS; b++) {
                        vfo[v].band[b].decod_mode = dm[(b / 4u + v) % 5u]; vfo[v].band[b].digital_mode = (uint8_t)(b % 4u);
                        was[v][b] = vfo[v].band[b];
                    }
                ts.txrx_mode = TRX_MODE_RX; ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = start; ts.digi_lsb = 0;
                Pmr171ModeKey_SbLoad();
                CHECK(ts.txrx_mode == TRX_MODE_RX);
                if (start == DigitalMode_Gone1) CHECK(ts.dmod_mode == side && ts.digital_mode == DigitalMode_None && Pmr171ModeKey_Now() == (lsb ? UK_MD_LSB : UK_MD_USB));
                else CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == start);
                for (unsigned v = 0; v < VFO_MAX; v++)
                    for (unsigned b = 0; b < MAX_BANDS; b++) {
                        const VfoReg *n = &vfo[v].band[b], *o = &was[v][b];
                        const int gone = o->digital_mode == DigitalMode_Gone1;
                        CHECK(n->digital_mode == (gone ? DigitalMode_None : o->digital_mode) && n->decod_mode == (gone && o->decod_mode == DEMOD_DIGI ? side : o->decod_mode));
                    }
            }
    }
    /* sb-digi: plain DIGI keeps a pick of its own, USB until the first, back after a restart; a codec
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
        ts.digital_mode = DigitalMode_RTTY; Pmr171ModeKey_DigiStart();
        CHECK(ts.digi_lsb == 0 && Pmr171ModeKey_Now() == UK_MD_RTTY);   /* RTTY: its own USB */
        ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 1; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);
        ts.digital_mode = DigitalMode_None; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 1);   /* back to DIGI's LSB */
        ts.dmod_mode = sb_set(UK_MD_DIGI, 0); CHECK(carries(UK_MD_DIGI, 0) && sb_mem[UK_MD_DIGI] == 0u);   /* sb-pick: USB is its own */
        ts.dmod_mode = sb_set(UK_MD_DIGI, 1); CHECK(carries(UK_MD_DIGI, 1));
        uint16_t store[UK_SB_KEEP_IDS];                                 /* power off */
        memcpy(store, pmr171_sb_keep, sizeof store);
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;
        memcpy(pmr171_sb_keep, store, sizeof store);                    /* start */
        ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 0;
        Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 1);                /* back in plain DIGI on its LSB */
        CHECK(sb_mem[UK_MD_DIGI] == 2u && sb_mem[UK_MD_FDV] == 0 && sb_mem[UK_MD_RTTY] == 0 && sb_mem[UK_MD_PSK] == 0);   /* sb-rtty: RTTY's start side (line 196) is no pick */
        ts.digital_mode = DigitalMode_RTTY; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0);
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0;   /* an empty store: USB */
        ts.digital_mode = DigitalMode_None; ts.digi_lsb = 1; Pmr171ModeKey_SbLoad(); CHECK(ts.digi_lsb == 0);
        CHECK(sb_mem[UK_MD_DIGI] == 0 && sb_mem[UK_MD_FDV] == 0);
        /* still none: CW, AM, FM, APRS keep no pick */
        const unsigned none[] = { UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_APRS };
        for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++) {
            uk_sb_note(sb_mem, none[i], 1); CHECK(sb_mem[none[i]] == 0 && sb_now(none[i]) == -1);
        }
    }
    /* sideband-auto: the table pinned (SSB and SSTV: the IARU Region 1 HF plan's sideband usage, 60 m USB; the
     * data modes USB on every band; no side for CW, AM, FM, APRS), and the user's pick wins over it */
    {
        const uint32_t lo[] = { 1840000u, 3573000u, 3845000u, 5249999u, 5450001u, 7074000u, 7171000u, 9999999u };
        for (unsigned i = 0; i < sizeof lo / sizeof lo[0]; i++)
            CHECK(uk_sb_rec(UK_MD_LSB, lo[i]) == 1 && uk_sb_rec(UK_MD_USB, lo[i]) == 1 && uk_sb_rec(UK_MD_SSTV, lo[i]) == 1);
        const uint32_t up[] = { 5250000u, 5357000u, 5450000u, 10000000u, 14230000u, 28680000u, 50125000u, 144300000u };
        for (unsigned i = 0; i < sizeof up / sizeof up[0]; i++)
            CHECK(uk_sb_rec(UK_MD_LSB, up[i]) == 0 && uk_sb_rec(UK_MD_USB, up[i]) == 0 && uk_sb_rec(UK_MD_SSTV, up[i]) == 0);
        /* sb-rtty (the owner, 22 Dec 2026, Q100): RTTY LSB on the HF bands, USB above (and under 1.8 MHz) */
        CHECK(uk_sb_rec(UK_MD_RTTY, 1799999u) == 0 && uk_sb_rec(UK_MD_RTTY, 1800000u) == 1 && uk_sb_rec(UK_MD_RTTY, 5357000u) == 1);
        CHECK(uk_sb_rec(UK_MD_RTTY, 14080000u) == 1 && uk_sb_rec(UK_MD_RTTY, 29999999u) == 1 && uk_sb_rec(UK_MD_RTTY, 30000000u) == 0);
        const unsigned data[] = { UK_MD_PSK, UK_MD_FT8, UK_MD_JS8, UK_MD_WSPR, UK_MD_DIGI, UK_MD_FT4,
                                  UK_MD_OLIVIA, UK_MD_NAVTEX, UK_MD_DSC, UK_MD_HELL, UK_MD_WEFAX };
        const uint32_t any[] = { 0u, 1840000u, 3573000u, 5357000u, 7074000u, 14074000u, 144174000u, 0xFFFFFFFFu };
        for (unsigned i = 0; i < sizeof data / sizeof data[0]; i++)
            for (unsigned j = 0; j < sizeof any / sizeof any[0]; j++)
                CHECK(uk_sb_rec(data[i], any[j]) == 0);
        const unsigned none[] = { UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_APRS, UK_MODES };
        for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++) CHECK(uk_sb_rec(none[i], 7074000u) == -1);
        for (unsigned m = 0; m < UK_MODES; m++)   /* every mode with a side has the table's, and only those */
            CHECK((uk_sb_rec(m, 7074000u) >= 0) == (uk_sb_mode(m) || m == UK_MD_LSB || m == UK_MD_USB));
        const uint32_t ssb[] = { 1840000u, 3700000u, 5357000u, 7150000u, 14200000u, 28400000u };   /* SSB's band default */
        for (unsigned j = 0; j < sizeof ssb / sizeof ssb[0]; j++)
            CHECK(uk_band_mode(0, 0, ssb[j]) == (uk_sb_rec(UK_MD_USB, ssb[j]) == 1 ? UK_BM_LSB : UK_BM_USB));
        uint8_t mem[UK_MODES] = { 0 };
        CHECK(uk_sb_side(mem, UK_MD_SSTV, 3845000u) == 1 && uk_sb_side(mem, UK_MD_SSTV, 14230000u) == 0);
        uk_sb_note(mem, UK_MD_SSTV, 0); CHECK(uk_sb_side(mem, UK_MD_SSTV, 3845000u) == 0);   /* USB picked: on 80 m too */
        uk_sb_note(mem, UK_MD_FT8, 1);
        CHECK(uk_sb_side(mem, UK_MD_FT8, 14074000u) == 1 && uk_sb_side(mem, UK_MD_FT4, 14074000u) == 0);
        uk_sb_note(mem, UK_MD_RTTY, 1); CHECK(uk_sb_side(mem, UK_MD_RTTY, 14080000u) == 1);
        CHECK(uk_sb_side(mem, UK_MD_CW, 7030000u) == 0);
        /* the glue: a start on the table's side isn't noted as a pick; a later pick is, and wins on another band */
        for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
        sb_auto = UK_MODES; pmr171_decoder = 0; pmr171_ft8_mode = 0;
        df.tune_new = 7080000u; ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 0;
        sb_start(UK_MD_RTTY, df.tune_new); CHECK(ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 0);   /* sb-rtty: LSB on HF */
        ts.digi_lsb = 0; CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);   /* USB picked */
        df.tune_new = 14080000u; ts.digi_lsb = 1; sb_start(UK_MD_RTTY, df.tune_new); CHECK(ts.digi_lsb == 0);
    }
    /* review-239 round 2: after a restart every mode sb_auto covers comes back on the saved pick, else uk_sb_rows' side
     * for the band, and that side isn't noted as a pick at the first Now (4df27113: SSTV on LSB below 10 MHz was).
     * A side the table doesn't give with no pick saved (an older image's start) moves to the table's. Voice SSB: as before. */
    {
        static const unsigned am[] = { UK_MD_FT8, UK_MD_FT4, UK_MD_JS8, UK_MD_WSPR, UK_MD_OLIVIA, UK_MD_NAVTEX, UK_MD_DSC,
                                       UK_MD_HELL, UK_MD_SSTV, UK_MD_WEFAX, UK_MD_RTTY, UK_MD_PSK, UK_MD_DIGI };
        static const uint32_t at[] = { 3600000u, 3845000u, 7100000u, 14100000u, 21100000u };
        for (unsigned k = 0; k < sizeof am / sizeof am[0]; k++)
            for (unsigned j = 0; j < sizeof at / sizeof at[0]; j++)
                for (int c = 0; c < 3; c++)
                {   /* c 0: no pick, on the table's side; 1: no pick, on the other; 2: LSB picked and saved, by an older
                     * build (no mark): over at the first look where LSB is the recommended side (sb-pick) */
                    const unsigned m = am[k];
                    const uint32_t hz = at[j];
                    const int rec = uk_sb_rec(m, hz);
                    const int want = c == 2 ? 1 : rec;
                    const int side = c == 1 ? !rec : want;
                    memset(sb_mem, 0, sizeof sb_mem);
                    for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = c == 2 ? i ? 0xaaaau : 0xaaa8u : 0;
                    sb_auto = UK_MODES; df.tune_new = hz;   /* power on: the settings loaded */
                    pmr171_ft8_mode = uk_mode_523(m, 1, 3); pmr171_decoder = uk_mode_dec(m, hz);
                    if (uk_sb_kind(m) == UK_SB_DIGI)
                    {
                        ts.dmod_mode = DEMOD_DIGI; ts.digi_lsb = (uint8_t)side;
                        ts.digital_mode = m == UK_MD_RTTY ? DigitalMode_RTTY : m == UK_MD_PSK ? DigitalMode_BPSK : DigitalMode_None;
                    }
                    else
                    {
                        ts.dmod_mode = side ? DEMOD_LSB : DEMOD_USB; ts.digital_mode = DigitalMode_None;
                    }
                    Pmr171ModeKey_SbLoad();
                    const unsigned h = Pmr171ModeKey_Now();
                    if (rec < 0 || h != m || sb_now(m) != want || sb_mem[m] != (c == 2 && rec == 0 ? 2u : 0u))
                    {
                        printf("FAIL restart: mode %u at %lu Hz, case %d: heard %u, side %d (want %d), kept %u\n",
                               m, (unsigned long)hz, c, h, sb_now(m), want, sb_mem[m]);
                        fails++;
                    }
                }
        memset(sb_mem, 0, sizeof sb_mem); memset(pmr171_sb_keep, 0, sizeof pmr171_sb_keep);
        sb_auto = UK_MODES; pmr171_ft8_mode = 0; pmr171_decoder = 0; ts.digital_mode = DigitalMode_None;
        df.tune_new = 14200000u; ts.dmod_mode = DEMOD_LSB;   /* voice LSB on 20 m: left on its side, nothing noted */
        Pmr171ModeKey_SbLoad();
        CHECK(ts.dmod_mode == DEMOD_LSB && Pmr171ModeKey_Now() == UK_MD_LSB && sb_mem[UK_MD_LSB] == 0 && sb_auto == UK_MODES);
        /* decoder-side: FT8 turned on by a link right after a start on voice LSB, before the first Now: no pick */
        Pmr171ModeKey_SbLoad(); pmr171_ft8_mode = 1;
        CHECK(Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 0);
        ts.dmod_mode = DEMOD_USB; CHECK(Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 0u);   /* sb-pick: USB is its own */
        ts.dmod_mode = DEMOD_LSB; CHECK(Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 2u);   /* a flip off it is a pick */
        pmr171_ft8_mode = 0;
    }
    printf("test_modekey_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
