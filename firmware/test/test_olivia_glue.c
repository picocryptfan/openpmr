/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_olivia_glue: the Olivia send (TEXT_SEND target 4) in the fork's pmr171_olivia_glue.c, with UHSDR
 * stubbed (test/olvglue_stub): the arena swap, the 8 to 48 kHz audio decoded back, BUSY, every stop. */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "uhsdr_board.h"
static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
struct stub_ts ts;
struct stub_df df;
struct stub_dwt stub_dwt;
uint32_t stub_primask;
static uint32_t now_ms;
uint32_t HAL_GetTick(void) { return now_ms; }
static bool ptt;
bool Board_PttDahLinePressed(void) { return ptt; }
bool Board_DitLinePressed(void) { return false; }
static int ton, toff, ctl = 1, pol;
void RadioManagement_Request_TxOn(void) { ton++; ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { toff++; if (ky_on) { ts.ptt_req = false; ts.tx_stop_req = true; } }
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && ctl; }   /* as the real one: no port (-1) holds nothing */
static uint32_t f_lo, f_hi = 0xFFFFFFFFu, ku_hz;   /* fix-333-14: a TX range; split's TX VFO, 0 the dial */
static uint8_t own_no;   /* vu-open: Pmr171TxCarrier_OwnNo's answer: 80 where a send's sideband isn't let out */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { (void)hz; return own_no; }
static uint8_t noted80;
void Pmr171TxRefuse_Note(uint8_t r) { noted80 = r; }
int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)m; return f < f_lo || f > f_hi ? 1 : pol; }
uint32_t Pmr171UiKeys_KeyUpHz(void) { return ku_hz ? ku_hz : df.tune_new; }
void Pmr171KbdRx_Char(uint8_t s, char c) { (void)s; (void)c; }
static uint32_t keys;
uint32_t Pmr171Keys_Physical(void) { return keys; }
static int crypt, crypt_said;                 /* Crypt on; the refusals shown on the strip */
static const char *crypt_why = "";
int Pmr171Crypt_ClearRefuse(const char *why) { if (!crypt) return 0; crypt_why = why; crypt_said++; return 1; }
#include OLG_SRC

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static struct arena A, A2;
static uint8_t mem[256u * 1024u] __attribute__((aligned(32))), mem2[256u * 1024u] __attribute__((aligned(32)));
static float dec[8000u * 40u];          /* the burst back at 8 kHz */
static uint32_t ndec, out6;
static double blk_ns, blk_max;
static uint32_t blk_n;
static const uint8_t *U(const char *s) { return (const uint8_t *)s; }
static int poll(struct oproto_msg *m) { now_ms += 10; return Pmr171Olivia_Poll(now_ms, m); }

static void reset(void)
{
    struct oproto_msg m;
    Pmr171Olivia_Close();
    memset(&ts, 0, sizeof ts);
    ts.dmod_mode = DEMOD_USB;
    { static uint8_t from; ts.tx_audio_source = from; from = (uint8_t)((from + 1u) % 5u); }   /* own-source: each start with the next setting */
    (void)poll(&m);
    ptt = false; ctl = 1; pol = 0; ton = toff = 0; crypt = crypt_said = 0; crypt_why = "";
    ov_owner = -1; ov_drop = 0; ov_had = 0; ov_audio = 0;
    pmr171_olivia_pair = 6; pmr171_olivia_centre = 1500;
    arena_init(&A, mem, sizeof mem);
    CHECK(Pmr171Olivia_Open(&A, 12000) == OLIVIA_OK);
}

/* the audio interrupt while TX is up, 32 samples a block; every sixth kept */
static uint32_t air(uint32_t max, float *pk)
{
    float f[32];
    uint32_t tot = 0;
    while (tot < max && Pmr171Olivia_TxAudio() == 2u) {
        struct timespec a, b;
        ov_ahead();                      /* the main loop's pass between interrupts: the next block encoded */
        clock_gettime(CLOCK_MONOTONIC, &a);
        const uint32_t g = Pmr171Olivia_TxFill(f, 32);
        clock_gettime(CLOCK_MONOTONIC, &b);
        const double ns = (b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec);
        blk_ns += ns; blk_n++; if (ns > blk_max) blk_max = ns;
        for (uint32_t i = 0; i < g; i++) {
            if (fabsf(f[i]) > *pk) *pk = fabsf(f[i]);
            if (out6++ % 6u == 0u && ndec < sizeof dec / sizeof dec[0]) dec[ndec++] = f[i];
        }
        tot += g;
        if (g < 32) break;
    }
    return tot;
}

static void keyup(const char *s)
{
    struct oproto_msg m;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U(s), (uint16_t)strlen(s)) == 0);
    (void)poll(&m);
    CHECK(ton == 1 && ov_state == OV_WAIT && T && !O);
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    (void)poll(&m);
    CHECK(ov_state == OV_RUN);
    float pk = 0;
    CHECK(air(4800, &pk) == 4800);
}

/* after a stop: TX let go (or the operator's), the drop push, the interrupt off the sender, then it goes */
static void dropped(int line, int want_off)
{
    struct oproto_msg m;
    const int p = poll(&m);
    if (!(p == 1 && m.u.text_state.target == 4 && m.u.text_state.queued == 0 && m.u.text_state.room == OV_ROOM))
        { fails++; printf("FAIL %d: no drop push (p %d q %u r %u)\n", line, p, m.u.text_state.queued, m.u.text_state.room); }
    if (!(toff == want_off && !ov_on && ov_audio != 2u && !Pmr171Olivia_Keyed()))
        { fails++; printf("FAIL %d: toff %d audio %u on %u\n", line, toff, ov_audio, ov_on); }
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ptt = false;
    (void)poll(&m);
    if (T || ov_audio) { fails++; printf("FAIL %d: sender left\n", line); }
    checks += 3;
}

/* review-olivia-tx case A (finding 1): the owner's TEXT_SEND with clear and text (no send now) while a burst is on air */
static void case_a(void)
{
    struct oproto_msg m;
    reset(); keyup("CQ CQ DE VE1ABC");
    CHECK(ov_state == OV_RUN && ov_audio == 2u);
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, U("HI"), 2) == 0);
    CHECK(toff == 1);
    int q = -1, r = -1;
    for (int i = 0; i < 60 && q < 0; i++)
        if (poll(&m) == 1) { q = m.u.text_state.queued; r = m.u.text_state.room; }
    CHECK(q == 0 && r == (int)OV_ROOM);            /* A4: the drop push for the cut burst */
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    (void)poll(&m); (void)poll(&m);
    CHECK(ov_audio == 0u);                         /* A1: the interrupt off once TX is down */
    CHECK(T == NULL && O != NULL);                 /* A2: the sender freed, the receiver back */
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, NULL, 0) == 0);
    (void)poll(&m);
    CHECK(ton == 2 && ov_state == OV_WAIT);        /* A3: the held text keys */
    ts.ptt_req = false;
}

/* review-olivia-tx case B (finding 2): the app's Stop, the next pass, text typed ahead (no send now) while TX comes down, then a CAT PTT */
static void case_b(void)
{
    struct oproto_msg m;
    reset(); keyup("CQ CQ DE VE1ABC");
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    (void)poll(&m);                                /* the drop push; TX still up */
    CHECK(Pmr171Olivia_Send(1, 0, U("HI"), 2) == 0);
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
    (void)poll(&m); (void)poll(&m);
    CHECK(ov_audio == 0u);                         /* B1: the interrupt off once TX is down */
    Pmr171Olivia_PttPress();                       /* CAT's, the link's or the mic's PTT */
    ts.txrx_mode = TRX_MODE_TX;
    (void)poll(&m); (void)poll(&m);
    CHECK(Pmr171Olivia_TxAudio() == 0u);           /* B2: else Pmr171Ft8_TxAudio zeroes the operator's audio */
    ts.txrx_mode = TRX_MODE_RX;
    (void)poll(&m);
}

/* item 2: a block not encoded in time (the main loop late) ends the burst: TX let go, the drop push */
static void case_starve(void)
{
    float f[32];
    uint32_t n = 0, g;
    reset(); keyup("CQ CQ DE VE1ABC VE1ABC");
    while ((g = Pmr171Olivia_TxFill(f, 32)) == 32u && n < 4000000u) n += g;   /* no Poll: nothing encoded ahead */
    CHECK(T && T->starved && T->block == 2u && n < 3u * 6u * T->g.spb * T->g.symsep && ov_done);
    CHECK(Pmr171Olivia_TxFill(f, 32) == 0u && toff == 0);
    dropped(__LINE__, 1);
}

/* finding 4: a panel key stops a send (TX let go, the drop push); held type-ahead stays */
static void case_key(void)
{
    struct oproto_msg m;
    reset(); keyup("CQ CQ DE VE1ABC");
    keys = 1u;
    dropped(__LINE__, 1);
    CHECK(Pmr171Olivia_Send(1, 0, U("HI"), 2) == 0);
    (void)poll(&m); (void)poll(&m);
    CHECK(ov_on && ov_held);
    keys = 0u;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    (void)poll(&m);
}

/* finding 5: the claim let go when the take fails; the receiver reopens */
static void case_take(void)
{
    struct oproto_msg m;
    reset();
    const size_t sz = A.size;
    A.size = 1024u;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("HI"), 2) == 0);
    (void)poll(&m);
    CHECK(!T && !O && ton == 0 && A.owner == ARENA_FREE && !ov_on);
    A.size = sz;
    CHECK(Pmr171Olivia_Open(&A, 12000) == OLIVIA_OK && A.owner == ARENA_OLIVIA);
}

/* sec-fixes-4: Crypt on refuses Olivia and Contestia as it does JS8 and FT8 free text; a send stops, waiting or on the air */
static void case_crypt(void)
{
    struct oproto_msg m;
    for (int c = 0; c < 2; c++) {                  /* Olivia 32/1000, Contestia 8/500 */
        reset();
        if (c) { pmr171_olivia_pair = 11; Pmr171Olivia_Close(); CHECK(Pmr171Olivia_Open(&A, 12000) == OLIVIA_OK); }
        crypt = 1;
        CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_TX_REFUSED);
        CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == OPE_TX_REFUSED);
        CHECK(crypt_said == 2 && !strcmp(crypt_why, "Crypt: no text"));
        for (int i = 0; i < 5; i++) (void)poll(&m);
        CHECK(!ov_on && ov_qn == 0 && ton == 0 && O && !T && crypt_said == 2);
        CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0);   /* a stop is never refused */
        crypt = 0;
        CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0);
        (void)poll(&m);
        CHECK(ton == 1);
    }
    reset(); CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == 0); (void)poll(&m); (void)poll(&m);
    CHECK(ov_on && ov_held);
    crypt = 1; dropped(__LINE__, 0); CHECK(ton == 0 && crypt_said == 1);          /* typed ahead, no send asked */
    reset(); CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == 0); (void)poll(&m); crypt = 1;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, NULL, 0) == 0); dropped(__LINE__, 0); CHECK(ton == 0);   /* its send asked after */
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0);
    crypt = 1; dropped(__LINE__, 0); CHECK(ton == 0);                             /* before TX is asked */
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0); (void)poll(&m);
    CHECK(ton == 1 && ov_state == OV_WAIT);
    crypt = 1; dropped(__LINE__, 1);                                              /* TX asked, not up */
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0); (void)poll(&m);
    crypt = 1; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX; dropped(__LINE__, 1);   /* TX up in the same pass */
    reset(); keyup("HELLO"); crypt = 1; dropped(__LINE__, 1); CHECK(crypt_said == 1);   /* on the air: TX let go, as SSTV */
    reset();
}

_Bool Pmr171Sstv_Armed(void) { return 0; }    /* window-guard */
int main(void)
{
    struct oproto_msg m;
    /* fix-333-14: the send asks at the key-up's frequency (split's TX VFO, XIT), not the RX dial */
    reset();
    f_lo = 14000000u; f_hi = 14350000u;
    df.tune_new = 14070000u; ku_hz = 7070000u;      /* RX inside, TX outside: refused */
    CHECK(Pmr171Olivia_Send(1, 0, U("HI"), 2) == OPE_TX_REFUSED);
    df.tune_new = 7070000u; ku_hz = 14070000u;      /* RX outside, TX inside: taken */
    CHECK(Pmr171Olivia_Send(1, 0, U("HI"), 2) == 0);
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0);
    df.tune_new = 0; ku_hz = 0; f_lo = 0; f_hi = 0xFFFFFFFFu;
    reset();
    /* 1: a whole burst, decoded back */
    reset();
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("CQ TEST DE VE1ABC"), 17) == 0);
    Pmr171Olivia_TextState(&m);
    CHECK(m.type == OP_TEXT_STATE && m.u.text_state.target == 4 && m.u.text_state.queued == 17 && m.u.text_state.room == OV_ROOM - 17);
    (void)poll(&m);
    CHECK(ton == 1 && !O && T && A.owner == ARENA_OLIVIA && Pmr171Olivia_Keyed() && Pmr171Olivia_IsOpen() && Pmr171Olivia_TxAudio() == 2u);
    const uint32_t total = T ? ol_tx_total(T) : 0u;
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    (void)poll(&m);
    Pmr171Olivia_TextState(&m);
    CHECK(ov_state == OV_RUN && m.u.text_state.room == 0 && m.u.text_state.queued > 0);
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("X"), 1) == OPE_BUSY);   /* a burst takes its text whole */
    float pk = 0;
    const uint32_t out = air(100000000u, &pk);
    CHECK(out + 48u >= total * 6u && out <= total * 6u + 48u);
    CHECK(pk > 0.1f && pk <= 1.05f);   /* the resampler's ripple; x 16384 in the TX path, far from full scale */
    int p = poll(&m);
    CHECK(p == 1 && m.u.text_state.queued == 0 && m.u.text_state.room == 0 && toff == 1 && !Pmr171Olivia_Keyed() && Pmr171Olivia_TxAudio() == 1u);
    ts.txrx_mode = TRX_MODE_RX;
    (void)poll(&m);
    CHECK(O && !T && Pmr171Olivia_TxAudio() == 0u && Pmr171Olivia_IsOpen());
    {
        enum arena_rc rc;
        arena_init(&A2, mem2, sizeof mem2);
        struct ol_rx *r = ol_rx_open(&A2, 1, OL_OLIVIA, 32, 1000, 1500.0f, 0u, &rc);
        char t[128] = {0};
        uint32_t n = 0;
        static float pad[8000u * 4u];
        if (r) { ol_rx_feed(r, dec, ndec); ol_rx_feed(r, pad, sizeof pad / sizeof pad[0]); n = ol_rx_read(r, t, sizeof t - 1u); }
        t[n] = 0;
        for (uint32_t i = 0; i < n; i++) if (!t[i]) t[i] = '.';
        CHECK(strstr(t, "CQ TEST DE VE1ABC") != NULL);
        printf("decoded back: \"%s\"\n", t);
    }
    /* 2: BUSY and held */
    reset();
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_BUSY && !ov_on);
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = true;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_BUSY && !ov_on);
    ts.ptt_req = false;
    CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == 0);
    (void)poll(&m); now_ms += 2000; (void)poll(&m);
    CHECK(ton == 0 && ov_on && ov_held);                 /* held: nothing keys */
    CHECK(Pmr171Olivia_Send(2, OPROTO_TS_NOW, U("X"), 1) == OPE_BUSY);   /* another link's */
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, NULL, 0) == OPE_BUSY && ov_held && ov_qn == 2);
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, NULL, 0) == 0);
    (void)poll(&m);
    CHECK(ton == 1 && ov_state == OV_WAIT);
    reset();                                             /* TX asked by another between the Send and the move */
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0);
    ts.ptt_req = true;
    dropped(__LINE__, 0);
    CHECK(ton == 0);
    reset();
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0);
    pol = 1;                                             /* the TX check refuses at the move */
    dropped(__LINE__, 0);
    CHECK(ton == 0);
    /* vu-open: sideband there is the microphone's alone: refused at once with its number, and at the move */
    reset(); own_no = 80; noted80 = 0;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_TX_REFUSED && noted80 == 80);
    own_no = noted80 = 0;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0);
    own_no = 80;
    dropped(__LINE__, 0);
    CHECK(ton == 0 && noted80 == 80);
    own_no = 0;
    /* 3: refused */
    reset(); pol = 1;
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_TX_REFUSED);
    reset(); ts.dmod_mode = DEMOD_AM;   /* sideband-free: USB or LSB */
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_TX_REFUSED);
    reset(); Pmr171Olivia_Close();
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == OPE_TX_REFUSED);
    /* 4: every stop, on air */
    reset(); keyup("HELLO"); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0); dropped(__LINE__, 1);   /* the app's Stop */
    reset(); keyup("HELLO"); CHECK(Pmr171Olivia_Send(2, OPROTO_TS_CLEAR, NULL, 0) == 0); dropped(__LINE__, 1);   /* any link's */
    reset(); keyup("HELLO"); ptt = true; dropped(__LINE__, 0);                       /* the radio's PTT */
    reset(); keyup("HELLO"); Pmr171Olivia_PttPress(); dropped(__LINE__, 0);           /* the EXTI's press */
    reset(); keyup("HELLO"); Pmr171Olivia_LinkGone(0); CHECK(ov_on); Pmr171Olivia_LinkGone(1); CHECK(!ov_on); dropped(__LINE__, 1);   /* link-stops: another port's session, then its own, a new one in control */
    reset(); keyup("HELLO"); ctl = 0; dropped(__LINE__, 1);                          /* session end, control taken */
    reset(); keyup("HELLO"); ts.dmod_mode = DEMOD_LSB; dropped(__LINE__, 1);          /* the sideband flipped */
    reset(); ts.dmod_mode = DEMOD_LSB; keyup("HELLO"); CHECK(T && T->lsb == 1);        /* sent on LSB, tones turned over */
    ts.dmod_mode = DEMOD_USB; dropped(__LINE__, 1);                                  /* and flipped back */
    reset(); keyup("HELLO"); ts.dmod_mode = DEMOD_AM; dropped(__LINE__, 1);           /* a mode change */
    reset(); keyup("HELLO"); ts.tx_audio_source ^= 1u; { struct oproto_msg q; for (int k = 0; k < 5; k++) (void)poll(&q); } CHECK(Pmr171Olivia_Sending() && Pmr171Olivia_Keyed()); /* own-source: the setting ends nothing */
    reset(); keyup("HELLO"); pmr171_olivia_pair = 2; dropped(__LINE__, 1);           /* a pair change */
    reset(); keyup("HELLO"); pmr171_olivia_centre = 1000; dropped(__LINE__, 1);      /* the centre */
    reset(); keyup("HELLO"); ts.tune = true; dropped(__LINE__, 1);                   /* TUNE */
    reset(); keyup("HELLO"); ts.txrx_mode = TRX_MODE_RX; dropped(__LINE__, 1);       /* a protection, the TX timer */
    reset(); keyup("HELLO"); Pmr171Olivia_Close(); dropped(__LINE__, 1);             /* Olivia off (pmr171_ft8_glue.c) */
    /* ptt-stops-send: the mic's PTT as a stop lets TX go too, on the air and asked for; held text isn't a send */
    reset(); CHECK(!Pmr171Olivia_Sending()); keyup("HELLO"); CHECK(Pmr171Olivia_Sending());
    Pmr171Olivia_PttStop(); CHECK(ov_audio == 1u); dropped(__LINE__, 1); CHECK(!Pmr171Olivia_Sending());
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0); CHECK(Pmr171Olivia_Sending()); (void)poll(&m);
    CHECK(Pmr171Olivia_Sending() && ts.ptt_req); Pmr171Olivia_PttStop(); dropped(__LINE__, 1);
    reset(); CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == 0); CHECK(!Pmr171Olivia_Sending());
    /* 5: stops before TX is up */
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0); (void)poll(&m);
    now_ms += OV_WAIT_MS; dropped(__LINE__, 1);                                      /* TX refused */
    reset(); CHECK(Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("AB"), 2) == 0); (void)poll(&m);
    Pmr171Olivia_PttPress(); CHECK(!ts.ptt_req); dropped(__LINE__, 0);               /* the press takes back the request */
    reset(); CHECK(Pmr171Olivia_Send(1, 0, U("AB"), 2) == 0); (void)poll(&m);
    CHECK(Pmr171Olivia_Send(1, OPROTO_TS_CLEAR, NULL, 0) == 0); dropped(__LINE__, 0); /* held text cleared */
    reset();
    case_a();
    case_b();
    case_starve();
    case_key();
    case_take();
    case_crypt();
    printf("olivia tx: %.0f ns a 32-sample block mean, %.0f max (host)\n", blk_n ? blk_ns / blk_n : 0.0, blk_max);
    test_key_ups();
    printf("test_olivia_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}

/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
#define KY_OLIVIA
#include "pttkey.h"
static void olv_pass(void)
{
    struct oproto_msg m;
    float pk = 0;
    (void)Pmr171Olivia_Poll(now_ms, &m);
    if (ts.txrx_mode == TRX_MODE_TX) (void)air(96, &pk);
}
static bool st_olv(void) { reset(); return Pmr171Olivia_Send(1, OPROTO_TS_NOW, U("HELLO"), 5) == 0; }
static void test_key_ups(void) { ky_steps("Olivia", st_olv, olv_pass); }
