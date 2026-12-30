/*
 * PMR-171: FT8 and FT4 on the radio: decoding, and sending from the link (fx_run) through the same
 * TX request and TX check as CAT TX; a receive-only image (PMR171_RX_ONLY) has no send code at all.
 * The mode arena lives in SRAM1 from 32 KiB, SRAM2 and SRAM3 (0x30008000-0x30047FFF,
 * the linker's .fxarena; nothing else goes there, tools/check-pmr171-layout.sh). The
 * audio interrupt copies the 12 kHz (or 24 kHz) USB audio into a ring; each main-loop
 * pass drains it into fx_feed, then runs one slice of a waiting decode and sends the list
 * to the links in parts. The clock (firmware/ft8/fx_clock.c): the link's UTC when it set one,
 * else GPS UTC while a fix is held and GPS CLOCK is on, else the RTC's time of day when the
 * board's RTC runs (ts.rtc_present), else the local clock, on from the last sync.
 */
#include <string.h>
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cat_driver.h"
#include "arena.h"
#include "js8.h"
#include "fx.h"
#include "fx_ring.h"
#include "fx_clock.h"
#include "oproto.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_gps_glue.h"
#ifndef PMR171_RX_ONLY
#include "audio_driver.h"
#include "fx_run.h"
#include "pmr171_vox_glue.h"
#endif
#include "pmr171_keys_glue.h"   /* ft8-stall-3: pmr171_linkdiag, the RX-only build's too */
#include "pmr171_js8_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_crypt_clear.h"
#include "pmr171_txswitch_glue.h"   // fix-333-9: the V/UHF rule (70) before a run
#include "pmr171_txrefuse_glue.h"
#include "pmr171_dec_glue.h"
#include "pmr171_olivia_glue.h"
#include "pmr171_hell_glue.h"
#include "pmr171_wsprtx_glue.h"
#include "pmr171_wspr_glue.h"   /* after UHSDR's headers: its <stdbool.h> would change their bool */

#define FT8_SLICE   (2u * 400000u)   /* decode steps (fx_dec.c) go on this long a pass, CPU cycles: 2 ms at 400 MHz, then the one under way ends */
#define FT8_SLICE_MAX (16u * 400000u) /* as long as that for a first pass that is behind (slice_len) */
#define FT8_DRAIN   2048u       /* samples a pass at most: 170 ms at 12 kHz */
#define FT8_PART    400u        /* FT8_LIST line bytes a frame */

uint8_t pmr171_ft8_mode = FT8_MODE_DEFAULT;
uint8_t pmr171_ft8_wd = FT8_WD_DEFAULT;
uint16_t pmr171_ft8_station[8];
static uint8_t pushed_mode = 0xFFu;     /* FT8_STATE pushed when the mode changes, the menu's too */
#ifndef PMR171_RX_ONLY
static bool run_lsb;                    /* sideband-free: the send's sideband, a flip stops it */
/* the send's peak, 6 dB under the sample's full scale, as USB audio at -6 dBFS (I2S_Int16_2_AudioSample);
 * dig-send: without the scale the 32-bit samples were 96 dB under it */
#define FT8_TX_LEVEL (16384.0f * AUDIO_BIT_SCALE_UP)
static struct fx_run RUN;
static int run_port = -1;               /* the link that started it, by FT8_SEND or by a KEY on the panel's screen; -1 a hand at the radio */
int Pmr171UiKeys_KeyLink(void);         /* pmr171_uikeys_glue.c */
static uint8_t panel_on;                /* a run the panel started, its end not yet told */
#define FT8_PANEL_CQ_MAX 5u             /* the panel's CQ: calls before it stops */
static struct fx_tx *volatile tx_buf;   /* set while the samples go out (the audio interrupt reads it) */
static volatile uint8_t tx_audio;       /* 0 off, 1 keyed for a send: silence, 2 the samples */
static volatile uint8_t tx_done;        /* the samples are all out */
static bool dec_busy;                   /* a slot's decode under way */
static struct { uint8_t run, step, stop; uint16_t wd_min; char text[FX_TEXT_LEN]; } pushed_tx;
#endif

/* the mode arena: one region, one owner at a time (firmware/arena) */
uint8_t pmr171_fx_arena[256u * 1024u] __attribute__((section(".fxarena"), aligned(32)));
_Static_assert(sizeof pmr171_fx_arena == JS8_ARENA_BYTES, "js8_modem.c checks its size against JS8_ARENA_BYTES");
static struct arena A;
static bool a_ok;

static struct fx *E;
static uint8_t open_mode, fail_mode;
static uint32_t open_rate, fail_rate;
static struct fx_ring R;
static struct fx_level L;
static volatile bool tap_on;
static volatile uint32_t tap_rate, tap_seen;

/* the list being sent, a part a pass */
static int part_n = -1;                 /* decodes told after the first pass of the slot being decoded; -1 before it */
static int64_t part_slot;               /* that slot: one given up for the next never says it ended */
static uint32_t first_t0, first_us;     /* that slot's first pass: when it began, and the time its steps have had */
static bool list_pending;
static int list_i;
static uint32_t list_gen;   /* lists done: the FT8 screen redraws on a new one */

/* the clock: offsets from the local clock (HAL_GetTick) to UTC's time of day */
static bool rtc_ok, link_ok, rtc_seen;
static int64_t rtc_off, link_off;
static uint32_t rtc_tr;
static uint32_t link_at, gps_at;        /* the ticks of the last time each set */
static bool gps_was;
static uint8_t rtc_edges;
static struct fx_clock clk;
_Static_assert(FX_CLOCK_GPS == (int)OPROTO_FT8_CLOCK_GPS && FX_CLOCK_LINK == (int)OPROTO_FT8_CLOCK_LINK, "the clock ids");
/* the longest decode slice since FT8 or FT4 was turned on, DWT cycles (FT8_STATE) */
static uint32_t slice_max;

/* sideband-free: the feed's level, then on LSB the mirror (sbflip.h), so every codec hears USB's orientation;
 * on LSB at a rate the mirror can't take, silence: nothing decodes rather than a wrong decode */
#include "sbflip.h"
static struct sbflip F;
static bool f_lsb;
static void feed_flip(float *x, uint32_t n, uint32_t rate)
{
    const bool lsb = ts.dmod_mode == DEMOD_LSB;
    if (lsb != f_lsb) { f_lsb = lsb; sbflip_reset(&F); }
    if (!lsb) return;
    if (F.rate != rate && !sbflip_init(&F, rate)) F.rate = rate;
    if (F.n) sbflip_run(&F, x, n);
    else memset(x, 0, n * sizeof *x);
}
static void feed_prep(float *x, uint32_t n, uint32_t rate)
{
    fx_level_apply(&L, x, n, rate);
    feed_flip(x, n, rate);
}

void Pmr171Ft8_AudioTap(const float *x, uint16_t n, uint32_t rate)
{
    tap_seen = rate;
    if (!tap_on || rate != tap_rate) return;
    fx_ring_push(&R, x, n, HAL_GetTick());
}

/* HAL_GetTick starts again at 0 after 49.7 days on. The offsets taken before that are moved past it, so tick + offset goes
 * on: the FT8 tick, the link's time and clock_src all read the tick here */
#define TICK_WRAP ((int64_t)1 << 32)
static uint32_t tick_last;
static uint32_t tick_now(void)
{
    const uint32_t now = HAL_GetTick();
    if (now < tick_last) { rtc_off += TICK_WRAP; link_off += TICK_WRAP; clk.sync_off += TICK_WRAP; }
    return tick_last = now;
}

/* the RTC's seconds edge sets the offset; the largest of 64 edges is the one seen soonest. */
static void clock_tick(uint32_t now)
{
    if (!ts.rtc_present) return;
    const uint32_t tr = RTC->TR & 0x007F7F7Fu;
    (void)RTC->DR;                                  /* reading TR locks the shadow registers until DR is read */
    if (!rtc_seen) { rtc_seen = true; rtc_tr = tr; return; }
    if (tr == rtc_tr) return;
    rtc_tr = tr;
    const uint32_t h = ((tr >> 20) & 3u) * 10u + ((tr >> 16) & 15u);
    const uint32_t m = ((tr >> 12) & 7u) * 10u + ((tr >> 8) & 15u);
    const uint32_t s = ((tr >> 4) & 7u) * 10u + (tr & 15u);
    const int64_t est = (int64_t)((h * 3600u + m * 60u + s) * 1000u) - (int64_t)now;
    if (!rtc_ok || est > rtc_off || rtc_edges == 0) rtc_off = est;
    rtc_ok = true;
    rtc_edges = (uint8_t)((rtc_edges + 1u) & 63u);
}

/* a time of day starts again at 00:00 UTC. The offset handed out does not: the days are added back, so the slots count on, and
 * a window, a contact or a message over midnight goes on. Nobody may take now + off for a time of day without % a day.
 * last is a time, not an offset: that would fall by 49.7 days, and the slots with it, when the tick starts again */
static uint8_t clock_src(int64_t *off)
{
    static int64_t last;
    const uint32_t now = tick_now();                /* first: it moves the offsets read below */
    uint32_t g_utc, g_at;
    struct fx_clock_in in = { .link_ok = link_ok, .rtc_ok = rtc_ok, .link_off = link_off, .rtc_off = rtc_off, .hold = Pmr171WsprTx_Sending() };
    if (Pmr171Gps_ClockSync(&g_utc, &g_at)) {
        in.gps_ok = 1;
        gps_was = true;
        gps_at = now;
        in.gps_off = (int64_t)g_utc + (int32_t)(now - g_at) - (int64_t)now;   /* its tick may be from before the wrap */
    }
    const uint8_t src = fx_clock_pick(&clk, &in, now, off);
    const int64_t t = (int64_t)now + *off;
    if (t < last - FX_CLOCK_DAY_MS / 2) *off += (last - t + FX_CLOCK_DAY_MS / 2) / FX_CLOCK_DAY_MS * FX_CLOCK_DAY_MS;
    last = (int64_t)now + *off;
    return src;
}

void Pmr171Ft8_SetMode(uint8_t mode) { pmr171_ft8_mode = mode <= FT8_MODE_MAX ? mode : 0u; }

void Pmr171Ft8_SetUtc(uint32_t utc_ms_of_day)
{
    link_off = (int64_t)utc_ms_of_day - (int64_t)tick_now();
    link_ok = true;
    link_at = tick_last;
}

int64_t Pmr171Ft8_Utc(void)
{
    int64_t off;
    (void)clock_src(&off);
    return (int64_t)tick_last + off;
}

/* wspr-send-2: 1 while GPS has the time and the app's is over 1 s from it: one of them is wrong, and nothing says which */
int Pmr171Ft8_ClocksPart(void)
{
    uint32_t g_utc, g_at;
    const uint32_t now = tick_now();
    if (!link_ok || !Pmr171Gps_ClockSync(&g_utc, &g_at)) return 0;
    int64_t d = (link_off - ((int64_t)g_utc + (int32_t)(now - g_at) - (int64_t)now)) % (int64_t)FX_CLOCK_DAY_MS;
    if (d > (int64_t)FX_CLOCK_DAY_MS / 2) d -= FX_CLOCK_DAY_MS;
    if (d < -(int64_t)FX_CLOCK_DAY_MS / 2) d += FX_CLOCK_DAY_MS;
    return d > 1000 || d < -1000;
}
/* set by the app or GPS in the last hours: the app's time is the one in use once it has set one (fx_clock_pick), and with
 * GPS there it is good while the two agree */
int Pmr171Ft8_ClockGood(void)
{
    const uint32_t now = HAL_GetTick();
    if (Pmr171Ft8_ClocksPart()) return 0;
    return (link_ok && now - link_at < FT8_CLOCK_KEEP_MS) || (gps_was && now - gps_at < FT8_CLOCK_KEEP_MS);
}

uint8_t Pmr171Ft8_State(uint8_t *clock, uint32_t *utc_ms_of_day, uint32_t *slice_cycles)
{
    *slice_cycles = Pmr171Js8_IsOpen() ? Pmr171Js8_SliceMax() : slice_max;
    int64_t off;
    *clock = clock_src(&off);
    int64_t t = ((int64_t)tick_last + off) % (int64_t)OPROTO_FT8_DAY_MS;
    *utc_ms_of_day = (uint32_t)(t < 0 ? t + OPROTO_FT8_DAY_MS : t);
    return pmr171_ft8_mode;
}

void Pmr171Ft8_StationText(char *out, size_t cap)
{
    char st[17];
    for (int i = 0; i < 8; i++) { st[2 * i] = (char)(pmr171_ft8_station[i] & 0xFFu); st[2 * i + 1] = (char)(pmr171_ft8_station[i] >> 8); }
    st[11] = 0;                                     /* a callsign of up to 11 */
    char grid[5];
    memcpy(grid, st + 12, 4);
    grid[4] = 0;
    size_t n = 0;
    for (const char *c = st; *c && n + 1 < cap; c++) out[n++] = (*c >= 0x20 && *c < 0x7F) ? *c : '?';
    if (n && grid[0] && n + 5 < cap) { out[n++] = ' '; for (int i = 0; i < 4; i++) out[n++] = (grid[i] >= 0x20 && grid[i] < 0x7F) ? grid[i] : '?'; }
    out[n] = 0;
}

void Pmr171Ft8_StateMsg(struct oproto_msg *m)
{
    m->type = OP_FT8_STATE;
    m->u.ft8.mode = Pmr171Ft8_State(&m->u.ft8.clock, &m->u.ft8.utc_ms, &m->u.ft8.slice_cycles);
}

#ifdef PMR171_RX_ONLY
int Pmr171Ft8_SetStation(const uint8_t *t, uint16_t n) { (void)t; (void)n; return OPE_RX_ONLY; }
int Pmr171Ft8_Send(int port, uint8_t action, uint8_t parity, uint16_t hz, const uint8_t *t, uint16_t n)
{
    (void)port; (void)action; (void)parity; (void)hz; (void)t; (void)n;
    return OPE_RX_ONLY;
}
int Pmr171Ft8_TxMsg(struct oproto_msg *m) { (void)m; return false; }
int Pmr171Ft8_PanelStop(void) { return 0; }
const char *Pmr171Ft8_PanelEnded(void) { return NULL; }
#else
int Pmr171Ft8_SetStation(const uint8_t *t, uint16_t n)
{
    char call[12] = { 0 }, grid[5] = { 0 };
    uint16_t i = 0, k = 0;
    while (i < n && t[i] != ' ') { if (k >= 11) return OPE_BAD_VALUE; call[k++] = (char)t[i++]; }
    if (i < n) {
        i++;
        for (k = 0; i < n; i++) { if (k >= 4) return OPE_BAD_VALUE; grid[k++] = (char)t[i]; }
    }
    if (call[0] ? !fx_run_call_ok(call) || !fx_run_grid_ok(grid) : grid[0] != 0) return OPE_BAD_VALUE;
    if (RUN.run != FXR_IDLE) fx_run_stop(&RUN, FXR_S_LINK);    /* a new station: what runs stops */
    uint8_t st[16] = { 0 };
    memcpy(st, call, 11);
    memcpy(st + 12, grid, 4);
    for (int j = 0; j < 8; j++) pmr171_ft8_station[j] = (uint16_t)(st[2 * j] | (st[2 * j + 1] << 8));
    return 0;
}

/* fix-333-9 (#333): the key-up chain's V/UHF rule (Pmr171TxSwitch_VuModeRefused: FM only there) at the TX dial,
 * asked before a run starts, its code (70) to the links and the screen: an FT8 or FT4 run in USB or LSB on 2 m or
 * 70 cm would otherwise start, and the chain refuse each of its key-ups. */
uint32_t Pmr171UiKeys_KeyUpHz(void);   /* pmr171_uikeys_glue.c (fix-333-13): the TX dial plus XIT, as the key-up */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz);   /* pmr171_txcarrier_glue.c: 80 where the band sends the microphone's sound alone */
static int vu_mode_no(void)
{
    const uint32_t hz = Pmr171UiKeys_KeyUpHz();
    const int no = Pmr171TxSwitch_VuModeRefused(hz, ts.dmod_mode);
    const uint8_t own = no ? 0u : Pmr171TxCarrier_OwnNo(hz);
    if (!no && !own) return 0;
    Pmr171TxRefuse_Note(no ? txr_from_txp((txp_result_t)no) : own);   /* vu-2m-fix: 76 on 2 m */
    return 1;
}

int Pmr171Ft8_Send(int port, uint8_t action, uint8_t parity, uint16_t hz, const uint8_t *t, uint16_t n)
{
    if (action == OPROTO_FT8_STOP) { fx_run_stop(&RUN, FXR_S_LINK); return 0; }
    if (action == OPROTO_FT8_TEXT && Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_FT8)) return OPE_TX_REFUSED;   /* Crypt on */
    if (!E || !open_mode || (ts.dmod_mode != DEMOD_USB && ts.dmod_mode != DEMOD_LSB))
        return OPE_TX_REFUSED;   /* sideband-free: either sideband */
    if (vu_mode_no()) return OPE_TX_REFUSED;   /* fix-333-9: V/UHF keys FM only (70) */
    char text[FX_TEXT_LEN];
    if (n >= sizeof text) return OPE_BAD_VALUE;
    memcpy(text, t, n);
    text[n] = 0;
    struct fx_seq_cfg c;
    memset(&c, 0, sizeof c);
    char st[17];
    Pmr171Ft8_StationText(st, sizeof st);
    char *sp = strchr(st, ' ');
    if (sp) { *sp = 0; memcpy(c.mycall, st, strlen(st)); memcpy(c.mygrid, sp + 1, 4); }
    else memcpy(c.mycall, st, strlen(st));
    { char g[9]; if (Pmr171Gps_Grid(g, 4) == 4) memcpy(c.mygrid, g, 4); }   /* GPS GRID: RAM only */
    c.retries = 3;
    c.cq_max = port < 0 ? FT8_PANEL_CQ_MAX : 0u;   /* the link's: the watchdog bounds it */
    if (fx_run_start(&RUN, &c, open_mode == 2u ? FX_FT4 : FX_FT8, action, parity, hz, text, pmr171_ft8_wd, HAL_GetTick()))
        return OPE_BAD_VALUE;
    run_port = port < 0 && Pmr171UiKeys_KeyLink() ? Pmr171Oproto_KeyPort() : port;   /* link-stops */
    run_lsb = ts.dmod_mode == DEMOD_LSB;   /* the run's sideband: a flip stops it */
    panel_on = port < 0;
    return 0;
}

void Pmr171Ft8_LinkGone(int port)
{
    if (RUN.run != FXR_IDLE && port >= 0 && run_port == port) fx_run_stop(&RUN, FXR_S_LINK_LOST);
}

int Pmr171Ft8_PanelStop(void)
{
    if (!panel_on || RUN.run == FXR_IDLE)
        return 0;
    fx_run_stop(&RUN, FXR_S_LINK);
    return 1;
}

const char *Pmr171Ft8_PanelEnded(void)
{
    if (!panel_on || RUN.run != FXR_IDLE)
        return NULL;
    panel_on = 0;
    switch (RUN.stop) {
    case FXR_S_LINK:     return "FT8 send stopped";
    case FXR_S_REFUSED:  return "FT8 send refused by the TX check";
    case FXR_S_WATCHDOG: return "FT8 send stopped by the watchdog";
    default:             return "FT8 send ended";
    }
}

int Pmr171Ft8_TxMsg(struct oproto_msg *m)
{
    m->type = OP_FT8_TX;
    m->u.ft8_tx.run = RUN.run;
    m->u.ft8_tx.step = RUN.seq.state;
    m->u.ft8_tx.stop = RUN.stop;
    m->u.ft8_tx.parity = RUN.parity;
    m->u.ft8_tx.hz = RUN.hz;
    m->u.ft8_tx.wd_s = (uint16_t)fx_run_wd_left(&RUN, HAL_GetTick());
    m->u.ft8_tx.len = (uint16_t)strlen(RUN.text);
    m->u.ft8_tx.text = (const uint8_t *)RUN.text;
    return true;
}

/* the audio interrupt, TX from USB audio: while a send is keyed it replaces the samples (true), and tx_processor.c
 * gives them one gain, whatever the TX compressor is (own-gain) */
int Pmr171Ft8_TxAudio(AudioSample_t *a, uint16_t n)
{
    const uint8_t js = Pmr171Js8_TxAudio();         /* a JS8 send (pmr171_js8_glue.c): 1 silence, 2 its samples */
    /* an SSTV send (pmr171_dec_glue.c), the same; the arena keeps one. TUNE leaves an armed one as it is: no render,
     * no key-up counted, the tune tone goes out. So does any key-up that isn't the picture's: a KEYER clip's, or one it was
     * armed in. It waits for the next */
    const uint8_t sv = ts.tune || pmr171_own_src != TX_SOURCE_PICTURE ? 0u : Pmr171Sstv_TxAudio();
    const uint8_t ov = ts.tune ? 0u : Pmr171Olivia_TxAudio();   /* an Olivia send (pmr171_olivia_glue.c), the same */
    const uint8_t wv = ts.tune ? 0u : Pmr171WsprTx_Audio();   /* a WSPR beacon (pmr171_wspr_glue.c), the same */
    const uint8_t hv = ts.tune ? 0u : Pmr171Hell_TxAudio();   /* a Feld Hell send (pmr171_hell_glue.c), the same */
    if (!tx_audio && !js && !sv && !ov && !wv && !hv) {
        /* own-source: the send has ended and another source (CAT, the link, VOX) holds its key-up. The microphone and the
         * line in were never opened in it, so silence to its end; the computer's sound only when it is the user's choice */
        if (pmr171_own_src && TX_SOURCE_SET != TX_AUDIO_DIG) memset(a, 0, n * sizeof *a);
        return false;
    }
    struct fx_tx *const t = tx_buf;
    uint16_t i = 0;
    /* dig-send: silence on the computer's I/Q (a key-up that isn't the send's): it takes no audio */
    if (ts.txrx_mode == TRX_MODE_TX && TX_SOURCE_NOW == TX_AUDIO_DIG && (sv ? sv == 2u : ov ? ov == 2u : hv ? hv == 2u : wv ? wv == 2u : js ? js == 2u : tx_audio == 2u && t && !tx_done)) {
        float f[32];
        while (i < n) {
            const uint32_t k = n - i < 32u ? n - i : 32u;
            const uint32_t got = sv ? Pmr171Sstv_TxFill(f, k) : ov ? Pmr171Olivia_TxFill(f, k) : hv ? Pmr171Hell_TxFill(f, k) : wv ? Pmr171WsprTx_Fill(f, k) : js ? Pmr171Js8_TxFill(f, k) : fx_tx_fill(t, f, k);
            for (uint32_t j = 0; j < got; j++) {
                const float v = f[j] * FT8_TX_LEVEL;
                a[i + j].l = a[i + j].r = (__typeof__(a->l))v;
            }
            i += (uint16_t)got;
            if (got < k) { if (!js && !sv && !ov && !hv && !wv) tx_done = 1; break; }
        }
    }
    for (; i < n; i++) a[i].l = a[i].r = 0;
    return true;
}

int Pmr171Keyer_Holding(void);   /* pmr171_keyer_glue.c */
int Pmr171Keyer_Sound(void);
/* another source holds TX or asks for it: CAT, the link's PTT, VOX, tune (its own audio goes out), a voice keyer clip, a Feld Hell send */
static bool other_holds(void)
{
    return CatDriver_CatPttActive() || Pmr171Oproto_PttActive() || Pmr171Vox_Holding() || ts.tune || Pmr171Keyer_Holding() || Pmr171Hell_Keyed();
}

/* TX or a key-up not ours: a panel key or the PTT (either stops a send), or another source */
static bool other_tx(void)
{
    return Pmr171Keys_Physical() != 0u || Pmr171PttStop_Taken() || other_holds();
}
_Bool Pmr171Ft8_Sending(void) { return RUN.run != FXR_IDLE || Pmr171WsprTx_Keyed(); }   /* a WSPR beacon too; while it only waits, up to 20 min, PTT sends at once and turns it off */

void Pmr171Ft8_TxHz(uint16_t *from_hz, uint16_t *to_hz)
{
    const bool own = RUN.run != FXR_IDLE;       /* else a WSPR beacon: its window */
    *from_hz = own ? RUN.hz : 1400u;
    *to_hz = own ? (uint16_t)(RUN.hz + 100u) : 1600u;   /* FT4's four tones: 63 Hz */
}

/* a send keyed, from its key-up until its unkey: the PTT handler holds TX on, as for VOX */
bool Pmr171Ft8_Holding(void)
{
    return fx_run_keyed(&RUN) || Pmr171Js8_Keyed() || Pmr171Olivia_Keyed() || Pmr171Hell_Keyed() || Pmr171WsprTx_Keyed();
}

/* own-source: a send stopped after it asked for TX leaves its request up until its next tick, which unkeys. A key-up made
 * of that request is still the send's: silence, never the microphone. One that the PTT, a program, the link, VOX or a
 * KEYER clip asks for in that time is theirs */
static bool stopped_ask(void)
{
    return (RUN.unkey || Pmr171Js8_Unkeys() || Pmr171WsprTx_Unkeys()) && !other_holds() && !Board_PttDahLinePressed();
}

/* own-source: the key-up about to be made is one of the radio's own digital sends, or the operator's own with an SSTV
 * picture armed: its source is the send, whatever "TX audio from" is. RadioManagement_SwitchTxRx asks, once a key-up.
 * A KEYER clip's key-up is the clip's, from its request to its TX off: the picture stays armed */
uint8_t Pmr171Ft8_OwnKeyUp(void)
{
    if (Pmr171Ft8_Holding() || stopped_ask()) return 1u;
    return Pmr171Sstv_OwnKeyUp() && !Pmr171Keyer_Sound() ? TX_SOURCE_PICTURE : 0u;
}

uint8_t Pmr171Ft8_Others(void) { return (uint8_t)((other_tx() ? 1u : 0u) | (other_holds() ? 2u : 0u)); }

static void send_tick(uint32_t now, int64_t utc)
{
    if (RUN.run != FXR_IDLE && (!E || (ts.dmod_mode != DEMOD_USB && ts.dmod_mode != DEMOD_LSB)
                                || (ts.dmod_mode == DEMOD_LSB) != run_lsb
                                || RUN.mode != (open_mode == 2u ? FX_FT4 : FX_FT8)))
        fx_run_stop(&RUN, FXR_S_MODE);
    static uint32_t erases;
    const bool wait = RadioManagement_TxWait(&erases);   /* first: it drops a request from before an erase's end */
    const struct fx_run_in in = {
        .wait = wait,
        .utc_ms = utc, .ms = now, .tx_on = ts.txrx_mode == TRX_MODE_TX, .pending = ts.ptt_req, .audio_done = tx_done,
        .ptt = Pmr171PttStop_Taken(), .other = other_tx(), .link_up = (uint8_t)(run_port < 0 || Pmr171Oproto_InControl(run_port)), .decoding = dec_busy,
        .other_tx = other_holds(),
    };
    uint32_t lead = 0;
    switch (fx_run_tick(&RUN, &in, &lead)) {
    case FXR_KEY:
        tx_done = 0;
        tx_buf = NULL;
        tx_audio = 1;                               /* silence, not the PC's audio, while keyed for a send */
        if (!RadioManagement_IsTxDisabled()         /* as CAT TX; otherwise no TX shows and fx_run stops, refused */
            && !(RUN.how == FXR_TEXT && Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_FT8)))   /* Crypt turned on since */
            RadioManagement_Request_TxOn();         /* the TX check again in RadioManagement_SwitchTxRx */
        break;
    case FXR_AUDIO: {
        struct fx_tx *const t = E ? fx_txbuf(E) : NULL;
        if (t && fx_tx_prepare(t, (enum fx_mode)RUN.mode, RUN.text, (float)RUN.hz, AUDIO_SAMPLE_RATE, lead) == 0) {
            fx_tx_sideband(t, run_lsb);              /* sideband-free: USB's RF order on LSB */
            tx_buf = t;
            __DSB();
            tx_audio = 2;
        } else
            fx_run_stop(&RUN, FXR_S_DONE);          /* doesn't encode: unkeyed next pass */
        break;
    }
    case FXR_UNKEY:
        tx_audio = 1;                               /* silence until TX is off: never the PC's audio */
        tx_buf = NULL;
        RadioManagement_Request_TxOff();
        break;
    default:
        break;
    }
    if (fx_run_audio_free(&RUN, &in)) tx_audio = 0;   /* TX off, or another source's TX: its own audio; a plain key: zeros */
    /* FT8_TX to the links when it changes (the watchdog by the minute) */
    const uint16_t wd_min = (uint16_t)((fx_run_wd_left(&RUN, now) + 59u) / 60u);
    if (pushed_tx.run != RUN.run || pushed_tx.step != RUN.seq.state || pushed_tx.stop != RUN.stop
        || pushed_tx.wd_min != wd_min || strcmp(pushed_tx.text, RUN.text) != 0) {
        struct oproto_msg m;
        Pmr171Ft8_TxMsg(&m);
        if (Pmr171Oproto_PushFt8(&m) != 0) {        /* -1: no link wants it; else wait for room */
            pushed_tx.run = RUN.run; pushed_tx.step = RUN.seq.state; pushed_tx.stop = RUN.stop; pushed_tx.wd_min = wd_min;
            memcpy(pushed_tx.text, RUN.text, sizeof pushed_tx.text);
        }
    }
}
#endif

static void ft8_close(void)
{
#ifndef PMR171_RX_ONLY
    if (tx_audio) tx_audio = 1;                     /* the interrupt leaves the arena first; silence while keyed */
    tx_buf = NULL;
    __DSB();
#endif
    tap_on = false;
    if (E) fx_close(E);
    E = NULL;
    open_mode = 0;
    list_pending = false;
}

static void ft8_open(uint8_t mode, uint32_t rate)
{
    struct fx_cfg c;
    enum arena_rc rc;
    fx_cfg_default(&c, mode == 2u ? FX_FT4 : FX_FT8, rate);
    c.parts = true;                                 /* the first pass's list at once: a send waits for it, not for the rest */
    part_n = -1;
    E = fx_open(&A, &c, &rc);
    if (!E) { fail_mode = mode; fail_rate = rate; return; }       /* not tried again until either changes */
    fail_mode = 0;
    open_mode = mode;
    open_rate = rate;
    fx_ring_init(&R, rate);
    L.ms = 0.0f;
    tap_rate = rate;
    list_pending = false;
    slice_max = 0;
    first_t0 = HAL_GetTick();
    first_us = 0;
}

/* JS8 (pmr171_js8_glue.c): the same tap, ring and level, no FT8 engine open */
static void js8_start(uint8_t mode, uint32_t rate)
{
    if (!Pmr171Js8_Open(&A, mode, rate)) { fail_mode = mode; fail_rate = rate; return; }
    fail_mode = 0;
    open_mode = mode;
    open_rate = rate;
    fx_ring_init(&R, rate);
    L.ms = 0.0f;
    tap_rate = rate;
}
static void js8_stop(void)
{
    tap_on = false;
    Pmr171Js8_Close();
    open_mode = 0;
}

/* WSPR (pmr171_wspr_glue.c): the same tap, ring, level and clock; it holds the arena while on */
static void wspr_start(uint32_t rate)
{
    if (!Pmr171Wspr_Open(&A, rate)) { fail_mode = WSPR_MODE; fail_rate = rate; return; }
    fail_mode = 0;
    open_mode = WSPR_MODE;
    open_rate = rate;
    fx_ring_init(&R, rate);
    L.ms = 0.0f;
    tap_rate = rate;
}

/* Olivia and Contestia (pmr171_olivia_glue.c): the same tap and ring; it holds the arena while on */
static void olivia_start(uint32_t rate)
{
    if (Pmr171Olivia_Open(&A, rate) != OLIVIA_OK) { fail_mode = OLIVIA_MODE; fail_rate = rate; return; }
    fail_mode = 0;
    open_mode = OLIVIA_MODE;
    open_rate = rate;
    fx_ring_init(&R, rate);
    tap_rate = rate;
}

/* how long this pass may decode, CPU cycles. A reply waits for the first pass, which has 2 s: when the rest of the main loop
 * leaves its steps less than three quarters of the time since it began, a pass makes up what is missing, up to FT8_SLICE_MAX.
 * Not in the last 50 ms before it has to end (30 ms before a reply does, fx_engine.c): there the passes stay short */
static uint32_t slice_len(uint32_t now, int64_t utc)
{
    if (part_n >= 0) return FT8_SLICE;
    const int64_t per = (int64_t)fx_period_ms(open_mode == 2u ? FX_FT4 : FX_FT8), into = ((utc % per) + per) % per;
    if (into >= per / 20 - 80 && into < per / 2) return FT8_SLICE;
    const uint32_t due = (now - first_t0) * 750u;
    if (due <= first_us + FT8_SLICE / 400u) return FT8_SLICE;
    const uint32_t us = due - first_us;
    return us >= FT8_SLICE_MAX / 400u ? FT8_SLICE_MAX : us * 400u;
}

/* one FT8_LIST part a pass; dropped when no link wants it */
static void push_part(void)
{
    static uint8_t lines[FT8_PART];
    int n;
    const struct fx_decode *l = fx_list(E, &n);
    size_t len = 0;
    int k = list_i;
    for (; k < n; k++) {
        const struct oproto_ft8_line x = { l[k].snr, l[k].kind, l[k].dt_cs, l[k].hz, (uint8_t)strlen(l[k].text), l[k].text };
        const size_t w = oproto_ft8_line_put(lines + len, sizeof lines - len, &x);
        if (!w) break;
        len += w;
    }
    const int64_t per_day = (int64_t)(OPROTO_FT8_DAY_MS / fx_period_ms(open_mode == 2u ? FX_FT4 : FX_FT8));
    const int64_t s = fx_list_slot(E) % per_day;
    struct oproto_msg m = { .type = OP_FT8_LIST };
    m.u.ft8_list.slot = (uint16_t)(s < 0 ? s + per_day : s);
    m.u.ft8_list.mode = open_mode;
    m.u.ft8_list.flags = k >= n ? OPROTO_FT8_LAST : 0u;
    m.u.ft8_list.n = (uint8_t)(k - list_i);
    m.u.ft8_list.len = (uint16_t)len;
    m.u.ft8_list.lines = lines;
    const int r = Pmr171Oproto_PushFt8(&m);
    if (r < 0) { list_pending = false; return; }
    if (r > 0) { list_i = k; list_pending = k < n; }
}

/* page-roll: a mode holds the shared RAM (FT8, FT4, JS8, WSPR, Olivia, SSTV, WEFAX): it is receiving or sending */
int Pmr171Ft8_ArenaUsed(void) { return a_ok && A.owner != ARENA_FREE; }

void Pmr171Ft8_Tick(void)
{
    uint32_t now = tick_now();
    if (!a_ok) {                                    /* once, at boot: SRAM1, SRAM2 and SRAM3 clocks on, then the arena */
        RCC->AHB2ENR |= (1u << 29) | (1u << 30) | (1u << 31);
        (void)RCC->AHB2ENR;
        __DSB();
        a_ok = arena_init(&A, pmr171_fx_arena, sizeof pmr171_fx_arena) == ARENA_OK;
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* the cycle counter, for the slice count (as the expander glue) */
        DWT->LAR = 0xC5ACCE55u;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
        if (!a_ok) return;
    }
    clock_tick(now);
    const uint32_t t_sw = HAL_GetTick();   /* ft8-stall-3: the decoder's close and open below */
    const uint8_t want = pmr171_ft8_mode <= FT8_MODE_MAX ? pmr171_ft8_mode : 0u;
    const uint32_t rate = tap_seen ? tap_seen : FX_RATE;
    if (E && (want != open_mode || rate != open_rate)) ft8_close();
    if (Pmr171Js8_IsOpen() && (want != open_mode || rate != open_rate)) js8_stop();
    if (Pmr171Wspr_IsOpen() && (want != open_mode || rate != open_rate)) { tap_on = false; Pmr171Wspr_Close(); open_mode = 0; }
    if (Pmr171Olivia_IsOpen() && (want != open_mode || rate != open_rate || Pmr171Olivia_Stale())) { tap_on = false; Pmr171Olivia_Close(); open_mode = 0; }
    if (!want || (want == OLIVIA_MODE && fail_mode == OLIVIA_MODE && Pmr171Olivia_Retry())) fail_mode = 0;   /* Olivia: a new pair or centre, or the arena busy 2 s ago */
    if (!E && !Pmr171Js8_IsOpen() && !Pmr171Wspr_IsOpen() && !Pmr171Olivia_IsOpen() && want && !(want == fail_mode && rate == fail_rate))
    {
        if (want == OLIVIA_MODE) olivia_start(rate); else if (want == WSPR_MODE) wspr_start(rate); else if (want >= JS8_MODE_FIRST) js8_start(want, rate); else ft8_open(want, rate);
    }
    Pmr171LinkDiag_Span(&pmr171_linkdiag.fx_switch_ms, &pmr171_linkdiag.fx_switch_n, t_sw);
    if (pushed_mode != pmr171_ft8_mode) {          /* the menu's change too */
        struct oproto_msg m;
        Pmr171Ft8_StateMsg(&m);
        if (Pmr171Oproto_PushFt8(&m) != 0) pushed_mode = pmr171_ft8_mode;
    }
    int64_t off;
    clock_src(&off);
    now = tick_last;                                /* the tick this offset goes with */
#ifndef PMR171_RX_ONLY
    if (!E) dec_busy = false;
    send_tick(now, (int64_t)now + off);
    Pmr171WsprTx_Tick(now, off);                    /* a WSPR beacon's, the same */
    Pmr171Js8_SendTick(now, off);                   /* JS8's send: ticked when closed too, so a mode change unkeys */
#endif
    if (Pmr171Olivia_IsOpen())
    {
        const bool otx = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req || ts.tune || CatDriver_CatPttActive();
        tap_on = !otx && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);   /* sideband-free */
        static float ob[256];
        uint32_t ototal = 0, ogot;
        int64_t ot;
        while (ototal < FT8_DRAIN && (ogot = fx_ring_pop(&R, ob, 256u, &ot)) > 0) {
            ototal += ogot;
            if (!otx) { feed_flip(ob, ogot, open_rate); Pmr171Olivia_Feed(ob, ogot); }  /* no feed while sending, as FT8 */
        }
        Pmr171Olivia_Run();                         /* its text to the link's TEXT ring */
        return;
    }
    if (Pmr171Wspr_IsOpen())
    {
        const bool wtx = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req || ts.tune || CatDriver_CatPttActive();
        tap_on = !wtx && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);   /* sideband-free */
        static float wb[256];
        uint32_t wtotal = 0, wgot;
        int64_t wt;
        while (wtotal < FT8_DRAIN && (wgot = fx_ring_pop(&R, wb, 256u, &wt)) > 0) {
            wtotal += wgot;
            if (wtx) continue;                      /* no feed while sending, as FT8: the window takes the gap */
            feed_prep(wb, wgot, open_rate);
            Pmr171Wspr_Feed(wb, wgot, wt + off);
        }
        Pmr171Wspr_Run(wtx);                        /* one decode slice a pass at most */
        return;
    }
    if (Pmr171Js8_IsOpen())
    {
        const bool jtx = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req || ts.tune || CatDriver_CatPttActive();
        tap_on = !jtx && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);   /* sideband-free */
        static float jb[256];
        uint32_t jtotal = 0, jgot;
        int64_t jt;
        while (jtotal < FT8_DRAIN && (jgot = fx_ring_pop(&R, jb, 256u, &jt)) > 0) {
            jtotal += jgot;
            if (jtx) continue;                      /* no feed while sending, as FT8 */
            feed_prep(jb, jgot, open_rate);
            Pmr171Js8_Feed(jb, jgot, jt);
        }
        Pmr171Js8_Run(now, off, jtx);
        return;
    }
    if (!E) return;
    fx_set_offset(E, off);
    /* TX on, or a key-up on its way (PTT, CAT, tune, a stop not yet done): no feed and no decode slice, so the
     * pass stays short while the PTT handler and the TX protection wait in this loop; the slot is dropped */
    const bool tx = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || ts.tx_stop_req || ts.tune || CatDriver_CatPttActive();
    tap_on = !tx && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);   /* sideband-free */
    if (tx) fx_cut(E, (int64_t)now);
    static float blk[256];
    uint32_t total = 0, got;
    int64_t t;
    while (total < FT8_DRAIN && (got = fx_ring_pop(&R, blk, 256u, &t)) > 0) {
        total += got;
        if (tx) continue;                           /* no feed while sending: what waited is dropped */
        feed_prep(blk, got, open_rate);
        fx_feed(E, blk, got, t);
    }
    if (!tx && (fx_poll(E, (int64_t)now, NULL) & FX_EV_DECODE)) {
        if (fx_list_slot(E) != part_slot) {         /* another slot's decode: what a slow link hasn't had of the last list is gone */
            part_slot = fx_list_slot(E);
            part_n = -1;
            list_pending = false;
            first_t0 = now;
            first_us = 0;
        }
#ifndef PMR171_RX_ONLY
        dec_busy = part_n < 0;
#endif
        char call[17];
        Pmr171Ft8_StationText(call, sizeof call);
        call[strcspn(call, " ")] = 0;
        fx_keep(E, call, Pmr171UiModes_Picked());       /* a list that is full keeps these */
#ifndef PMR171_RX_ONLY
        fx_keep_their(E, RUN.seq.their);
#endif
        const uint32_t c0 = DWT->CYCCNT, most = slice_len(now, (int64_t)now + off);
        int r;
        do {
            r = fx_decode_step(E, 1);
            const int g = fx_list_gone(E);              /* the lines after it moved up */
            if (g >= 0 && g < part_n) part_n--;
            if (g >= 0 && g < list_i) list_i--;
        } while (r == FX_DECODE_MORE && DWT->CYCCNT - c0 < most && (fx_poll(E, (int64_t)now, NULL) & FX_EV_DECODE));
        const uint32_t dc = DWT->CYCCNT - c0;
        if (dc > slice_max) slice_max = dc;
        if (part_n < 0) first_us += dc / 400u;
        if (r >= 0 || r == FX_DECODE_PART) {
            int n;
            (void)fx_list(E, &n);
            const int had = part_n < 0 ? 0 : part_n;    /* told after the first pass; the links get what is new */
            if (part_n < 0 || n > had) {
                if (part_n < 0) list_i = 0;             /* else on from the last line sent: that may be past the first ones already */
                list_pending = part_n < 0 || list_i < n;
                list_gen++;
            }
#ifndef PMR171_RX_ONLY
            dec_busy = false;
            /* the sequencer takes the other side's slots, each once: the lines after the first ones only add to it */
            const struct fx_decode *const l = fx_list(E, &n);
            if (part_n < 0) fx_run_rx(&RUN, fx_list_slot(E), l, n);
            else if (n > had) fx_run_rx_more(&RUN, fx_list_slot(E), l, n);
#endif
            part_n = r >= 0 ? -1 : n;
        }
    }
    if (list_pending) push_part();
}

const struct fx_decode *Pmr171Ft8_Decodes(int *n, uint32_t *gen)
{
    *gen = list_gen;
    *n = 0;
    if (!E || !list_gen)
        return NULL;
    return fx_list(E, n);
}

struct arena *Pmr171Ft8_Arena(void) { return a_ok ? &A : NULL; }
