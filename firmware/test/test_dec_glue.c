/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_dec_glue: a packet's way from the decoder's queue to the links (push_rec) and the decoder's open and
 * close, cut out of the fork's pmr171_dec_glue.c by the Makefile, with the real decrx. A packet that waited for
 * room when the decoder was closed must not go out in place of the first one after it opens again. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "decrx.h"
#include "oproto.h"
#include "arena.h"
#include "txrefuse.h"

static struct decrx_ring R;
static struct decrx D;
static volatile bool tap_on, tap_fm;
static volatile uint32_t tap_rate;
static uint8_t open_mode, fail_mode, fail_cfg;
static uint32_t open_rate, fail_rate;
static void *S, *W;
static struct arena *SA;
static bool sstv_open(uint32_t r) { (void)r; return false; }
static bool wefax_open(uint32_t r) { (void)r; return false; }
static uint8_t wefax_cfg(void) { return 0; }
static void sstv_send_close(void) { }
static void UiSpectrum_Init(void) { }
static void UiDriver_TextMsgClear(void) { }
static void screen(void *user, char c) { (void)user; (void)c; }

static int room, opens, heard, kiss, sent, bursts;
static char last_open[32], last_kiss[32], last_sent[32];
static void keep(char *to, const uint8_t *f, uint16_t n) { memcpy(to, f, n < 31u ? n : 31u); to[n < 31u ? n : 31u] = 0; }
static void Pmr171Hop_FrameRx(const uint8_t *f, uint16_t n) { (void)f; (void)n; bursts++; }
static int Pmr171Crypt_Open(const uint8_t *f, uint16_t n, uint8_t *out, uint16_t max, uint16_t *outn)
{
    opens++;
    keep(last_open, f, n);
    if (n > max || f[0] == '!') return 0;     /* "!": sealed for someone else */
    memcpy(out, f, n);
    *outn = n;
    return 1;
}
static void Pmr171Aprs_FrameRx(const uint8_t *f, uint16_t n) { (void)f; (void)n; heard++; }
static void Pmr171Oproto_KissOut(const uint8_t *f, uint16_t n) { kiss++; keep(last_kiss, f, n); }
static int Pmr171Oproto_PushDecode(const struct oproto_msg *m)
{
    if (!room) return 0;
    if (m->type == OP_PACKET) { sent++; keep(last_sent, m->u.packet.frame, m->u.packet.len); }
    return 1;
}
#include DECFNS

/* the SSTV send's surroundings */
#include "sstv.h"
#include "sstv_ring.h"
#include "sstv_send.h"
enum { DEMOD_USB, DEMOD_LSB, DEMOD_FM };
enum { TRX_MODE_RX, TRX_MODE_TX };
#define AUDIO_SAMPLE_RATE 48000
#define PMR171_CRYPT_NO_SSTV ""
#define __DSB() ((void)0)
static struct { volatile uint8_t txrx_mode, dmod_mode; } ts;
static uint32_t tick_ms = 1000;
static uint32_t HAL_GetTick(void) { return tick_ms; }
static int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; return 0; }
static bool RadioManagement_IsTxDisabled(void) { return false; }
int Pmr171Sstv_Send(int port, uint8_t action, uint8_t mode);
uint8_t Pmr171Sstv_TxAudio(void);
uint32_t Pmr171Sstv_TxFill(float *out, uint32_t n);
_Bool Pmr171Sstv_OwnKeyUp(void);
void Pmr171Sstv_TxMsg(struct oproto_msg *m);
static uint8_t own_no, noted;   /* vu-open: 80 where sideband is the microphone's alone */
static uint32_t dial = 146520000u;
static int vu_no;               /* what the band's own rule says of sideband there: 0, or a txp_result_t */
static const char *said;        /* the screen's line */
uint32_t Pmr171UiKeys_KeyUpHz(void) { return dial; }
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { return hz >= 144000000u && dmod == ts.dmod_mode ? vu_no : 0; }
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { return hz >= 144000000u ? own_no : 0u; }
void Pmr171TxRefuse_Note(uint8_t reason) { noted = reason; }
void Pmr171UiKeys_Note(const char *s) { said = s; }
#include DECSSTV

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static void packet(const char *s)              /* as decrx_packet_rx queues it: port, flags, the frame */
{
    struct decrx_rec *r = &D.q[D.qh++ % DECRX_Q];
    memset(r, 0, sizeof *r);
    r->decoder = DECRX_DEC_PACKET;
    r->len = (uint16_t)(2u + strlen(s));
    memcpy(r->b + 2, s, strlen(s));
}

static void start(void)
{
    if (open_mode) dec_close();
    room = 1;
    dec_open(DECRX_APRS, DECRX_FS_SSB);
    CHECK(open_mode == DECRX_APRS);
    for (int i = 0; i < 9; i++) push_rec();
    opens = heard = kiss = sent = bursts = 0;
    last_open[0] = last_kiss[0] = last_sent[0] = 0;
}

/* own-source: an SSTV send from its arm to its end, the glue's own code: a picture armed during an over changes nothing in it and
 * goes out in the next key-up, also after a picture sent in that same over */
static void pass_sstv(uint8_t mode, unsigned blocks)      /* the audio interrupt's blocks, then the main loop's tick */
{
    float f[32];
    ts.txrx_mode = mode;
    for (unsigned i = 0; i < blocks && mode == TRX_MODE_TX; i++)
        if (Pmr171Sstv_TxAudio() == 2u) (void)Pmr171Sstv_TxFill(f, 32u);
    sstv_send_tick();
}
static void sstv_waits(void)
{
    static uint8_t mem[256u * 1024u] __attribute__((aligned(32)));
    static struct arena a;
    CHECK(arena_init(&a, mem, sizeof mem) == ARENA_OK && arena_claim(&a, ARENA_SSTV) == ARENA_OK);
    SA = &a; S = mem; open_mode = DECRX_SSTV; room = 1;
    pass_sstv(TRX_MODE_RX, 0);
    own_no = 80;
    CHECK(Pmr171Sstv_Send(0, 1, 0) == OPE_TX_REFUSED && noted == 80 && !Pmr171Sstv_OwnKeyUp());    /* not armed, and it says why */
    for (int b = 0; b < 4; b++) {              /* the band shut to sideband: its own words, 76 on 2 m and 70 on 70 cm, whatever OwnNo has */
        dial = b & 1 ? 446000000u : 146520000u;
        ts.dmod_mode = b & 2 ? DEMOD_LSB : DEMOD_USB;
        vu_no = b & 1 ? TXP_REFUSED_VU_MODE : TXP_REFUSED_SPUR;
        noted = 0;
        CHECK(Pmr171Sstv_Send(0, 1, 0) == OPE_TX_REFUSED && noted == (b & 1 ? TXR_VU_MODE : TXR_SPUR) && !Pmr171Sstv_OwnKeyUp());
    }
    CHECK(txr_wire(TXR_VU_MODE) == 70 && txr_wire(TXR_SPUR) == 76);
    ts.dmod_mode = DEMOD_USB; vu_no = 0;
    for (int b = 0; b < 2; b++) {              /* armed on HF, then tuned to where sideband is the microphone's alone: dropped, and it says so */
        dial = 14230000u; said = NULL; noted = 0;
        CHECK(Pmr171Sstv_Send(0, 1, 0) == 0);
        pass_sstv(TRX_MODE_RX, 0);
        CHECK(Pmr171Sstv_OwnKeyUp() && said == NULL);
        dial = b ? 446000000u : 146520000u;
        vu_no = b ? TXP_REFUSED_VU_MODE : TXP_REFUSED_SPUR;
        pass_sstv(TRX_MODE_RX, 0);
        CHECK(Pmr171Sstv_OwnKeyUp() && said == NULL);              /* the band shut to every sound: the microphone is refused too, so it stays */
        vu_no = 0;
        ts.txrx_mode = TRX_MODE_TX;
        sstv_send_tick();
        CHECK(Pmr171Sstv_OwnKeyUp() && said == NULL);              /* never while keyed */
        pass_sstv(TRX_MODE_RX, 0);
        CHECK(t_state == OPROTO_SSTV_STOPPED && !Pmr171Sstv_OwnKeyUp() && Pmr171Sstv_TxAudio() == 0u && noted == 0);
        CHECK(said != NULL && !strcmp(said, "SSTV dropped: mic only here") && strlen(said) <= TXR_TEXT_MAX);
        said = NULL;
        pass_sstv(TRX_MODE_RX, 0);
        CHECK(said == NULL);                                       /* once */
    }
    own_no = 0;
    CHECK(Pmr171Sstv_Send(0, 1, 0) == 0 && Pmr171Sstv_OwnKeyUp() && Pmr171Sstv_TxAudio() == 2u);    /* armed in receive: the next key-up's */
    pass_sstv(TRX_MODE_TX, 3);
    CHECK(t_state == OPROTO_SSTV_SENDING);
    CHECK(Pmr171Sstv_Send(0, 1, 0) == OPE_BUSY);
    CHECK(Pmr171Sstv_Send(0, 0, 0) == 0 && Pmr171Sstv_TxAudio() == 1u);   /* stopped, TX held: silence */
    CHECK(Pmr171Sstv_Send(0, 1, 0) == 0);                                 /* another, armed in the same over */
    CHECK(Pmr171Sstv_TxAudio() == 1u && !Pmr171Sstv_OwnKeyUp());
    pass_sstv(TRX_MODE_TX, 3);
    CHECK(t_state == OPROTO_SSTV_ARMED && Pmr171Sstv_TxAudio() == 1u);
    pass_sstv(TRX_MODE_RX, 0);
    CHECK(t_state == OPROTO_SSTV_ARMED && Pmr171Sstv_OwnKeyUp() && Pmr171Sstv_TxAudio() == 2u);
    pass_sstv(TRX_MODE_TX, 3);
    CHECK(t_state == OPROTO_SSTV_SENDING);
    pass_sstv(TRX_MODE_RX, 0);
    CHECK(t_state == OPROTO_SSTV_STOPPED && !Pmr171Sstv_OwnKeyUp() && Pmr171Sstv_TxAudio() == 0u);
    pass_sstv(TRX_MODE_TX, 3);                                            /* armed in a voice over */
    CHECK(Pmr171Sstv_Send(0, 1, 0) == 0 && Pmr171Sstv_TxAudio() == 0u && !Pmr171Sstv_OwnKeyUp());
    pass_sstv(TRX_MODE_TX, 3);
    CHECK(t_state == OPROTO_SSTV_ARMED && Pmr171Sstv_TxAudio() == 0u);
    pass_sstv(TRX_MODE_RX, 0);
    CHECK(Pmr171Sstv_OwnKeyUp());
    tick_ms += SSTV_ARM_MS;                                               /* the minute counts from the arm */
    pass_sstv(TRX_MODE_RX, 0);
    CHECK(t_state == OPROTO_SSTV_STOPPED && !Pmr171Sstv_OwnKeyUp());
    open_mode = 0; S = NULL; SA = NULL;
}

int main(void)
{
    sstv_waits();
    /* a packet that waits for room is opened, listed and sent as KISS once, then goes out */
    start();
    room = 0;
    packet("FIRST");
    push_rec(); push_rec(); push_rec();
    CHECK(opens == 1 && heard == 1 && kiss == 1 && bursts == 1 && sent == 0);
    room = 1;
    push_rec();
    CHECK(sent == 1 && !strcmp(last_sent, "FIRST") && opens == 1 && kiss == 1 && !decrx_peek(&D));
    packet("SECOND");
    push_rec();
    CHECK(sent == 2 && !strcmp(last_sent, "SECOND") && opens == 2 && kiss == 2 && heard == 2);

    /* closed while one waits, opened again: at once, and with another decoder in between */
    for (int other = 0; other < 2; other++) {
        start();
        room = 0;
        packet("OLD");
        push_rec();
        CHECK(opens == 1 && kiss == 1 && sent == 0);
        dec_close();
        if (other) { dec_open(DECRX_NAVTEX, DECRX_FS_SSB); CHECK(open_mode == DECRX_NAVTEX); push_rec(); dec_close(); }
        dec_open(DECRX_APRS, DECRX_FS_SSB);
        room = 1;
        push_rec();
        CHECK(sent == 0);                      /* the old one went with the close */
        packet("NEW");
        push_rec();
        CHECK(opens == 2 && !strcmp(last_open, "NEW"));       /* through Crypt */
        CHECK(heard == 2 && bursts == 2);                     /* the APRS list, the hop clock */
        CHECK(kiss == 2 && !strcmp(last_kiss, "NEW"));
        CHECK(sent == 1 && !strcmp(last_sent, "NEW"));
        CHECK(!decrx_peek(&D));
    }

    /* the first one after is sealed for someone else: nothing goes out, the old one neither */
    start();
    room = 0;
    packet("OLD");
    push_rec();
    dec_close();
    dec_open(DECRX_APRS, DECRX_FS_SSB);
    room = 1;
    packet("!SEALED");
    push_rec();
    CHECK(opens == 2 && sent == 0 && kiss == 1 && !decrx_peek(&D));

    printf("test_dec_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
