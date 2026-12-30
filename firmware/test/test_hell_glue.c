/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_hell_glue: Feld Hell's send (TEXT_SEND target 5, A-CALL's HELL) in the fork's pmr171_hell_glue.c, with UHSDR
 * stubbed (test/olvglue_stub): the text on the air read back by our own decoder, what TEXT_STATE says, every refusal
 * and every stop. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
struct stub_ts ts;
struct stub_df df;
struct stub_dwt stub_dwt;
uint32_t stub_primask;
static uint32_t now_ms;
uint32_t HAL_GetTick(void) { return now_ms; }
static bool ptt, dit;
bool Board_PttDahLinePressed(void) { return ptt; }
bool Board_DitLinePressed(void) { return dit; }
static int ton, toff, ctl = 1, pol, other, armed;
static uint8_t irq_on, irq_off;           /* a TX request made with interrupts on */
void RadioManagement_Request_TxOn(void) { ton++; ts.ptt_req = true; if (!stub_primask) irq_on++; }
void RadioManagement_Request_TxOff(void) { toff++; if (!stub_primask) irq_off++; }
int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && ctl; }   /* as the real one: no port (-1) holds nothing */
static uint32_t ku_hz, f_lo, f_hi = 0xFFFFFFFFu;      /* where a key-up goes out (split, XIT), 0 the dial; the TX range */
static uint8_t own_no;   /* vu-open: Pmr171TxCarrier_OwnNo's answer: 80 where a send's sideband isn't let out */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { (void)hz; return own_no; }
static uint8_t noted80;
void Pmr171TxRefuse_Note(uint8_t r) { noted80 = r; }
int Pmr171TxPolicy_Check(uint32_t f, uint8_t m) { (void)m; return f < f_lo || f > f_hi ? 1 : pol; }
uint32_t Pmr171UiKeys_KeyUpHz(void) { return ku_hz ? ku_hz : df.tune_new; }
static uint32_t keys;
uint32_t Pmr171Keys_Physical(void) { return keys; }
static uint32_t held;                     /* the key A-CALL's run was started with, still down */
uint32_t Pmr171Acall_KeysHeld(void) { return held; }
static int crypt;
int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; return crypt; }
_Bool Pmr171Ft8_Sending(void) { return other == 1; }
_Bool Pmr171Js8_Sending(void) { return other == 2; }
_Bool Pmr171Olivia_Sending(void) { return other == 3; }
_Bool Pmr171Sstv_Armed(void) { return armed != 0; }
uint8_t pmr171_decoder;
#include HLG_SRC

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; if (fails <= 40) printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static const uint8_t *U(const char *s) { return (const uint8_t *)s; }
static struct oproto_msg m;
static int poll(void) { now_ms += 10; return Pmr171Hell_Poll(now_ms, &m); }
static int send_text(int port, uint8_t fl, const char *s) { return Pmr171Hell_Send(port, fl, U(s), (uint16_t)strlen(s)); }

static void reset(void)
{
    hv_cancel(false);
    memset(&ts, 0, sizeof ts);
    ts.dmod_mode = DEMOD_USB;
    { static uint8_t from; ts.tx_audio_source = from; from = (uint8_t)((from + 1u) % 5u); }   /* own-source: each start with the next setting */
    pmr171_decoder = 4;
    ptt = dit = false; ctl = 1; pol = keys = crypt = other = armed = ton = toff = 0;
    hv_owner = -1; hv_drop = hv_dropped = hv_had = hv_audio = hv_eotpush = 0;
}

/* the audio interrupt, 32 samples a block, into x at 12 kHz (every fourth); returns the samples at 48 kHz */
static float x[12000 * 120], x12[12000 * 120];
static uint32_t nx;
static float pk;                          /* the most any sample was, at 48 kHz */
static uint32_t air(uint32_t max)
{
    float f[32];
    uint32_t n = 0;
    while (n < max && Pmr171Hell_TxAudio() == 2u) {
        const uint32_t g = Pmr171Hell_TxFill(f, 32);
        for (uint32_t i = 0; i < g; i++) pk = fmaxf(pk, fabsf(f[i]));
        for (uint32_t i = 0; i < g; i++) if ((n + i) % 4u == 0u && nx < sizeof x / sizeof *x) x[nx++] = f[i];
        n += g;
        if (g < 32u) break;
    }
    return n;
}

static void keyup(int port, const char *s)
{
    nx = 0; pk = 0;
    CHECK(send_text(port, OPROTO_TS_NOW, s) == 0);
    (void)poll();
    CHECK(ton == 1 && hv_state == HV_WAIT && Pmr171Hell_Keyed() && Pmr171Hell_Sending());
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX;
    (void)poll();
    CHECK(hv_state == HV_RUN);
    CHECK(air(4800) == 4800);
}

/* our decoder's columns, read by eye's stand-in: slid to the best fit, then each character the nearest in the font */
static uint8_t cols[4096][HELL_ROWS];
static uint32_t ncol;
static void col_cb(void *u, uint32_t c, const uint8_t px[HELL_ROWS]) { (void)u; if (c < 4096u) { memcpy(cols[c], px, HELL_ROWS); ncol = c + 1u; } }
static void read_back(bool lsb, char *out, uint32_t cap, uint32_t want)
{
    static struct sbflip F;
    struct hell_cfg c;
    struct hell_rx r;
    hell_cfg_default(&c, 12000.0f);
    memcpy(x12, x, nx * sizeof *x);
    if (lsb) { CHECK(sbflip_init(&F, 12000u)); sbflip_run(&F, x12, nx); }
    ncol = 0;
    CHECK(hell_rx_init(&r, &c, NULL, 0, col_cb, NULL));
    hell_rx_feed(&r, x12, nx);
    static const float none[4800];
    hell_rx_feed(&r, none, 4800);
    const uint8_t *const p = &cols[0][0];
    const long np = (long)ncol * HELL_ROWS;
    uint16_t g[HELL_COLS_PER_CHAR];
    long best = 0; double most = -1e9;
    for (long sh = 0; sh < 40; sh++) {        /* where the three dots begin */
        double s = 0;
        hell_glyph('.', g);
        for (long i = 0; i < 3 * 98; i++) { const long at = i + sh; const int on = g[i / 14 % 7] >> (i % 14) & 1; if (at < np) s += on ? p[at] : -(double)p[at]; }
        if (s > most) { most = s; best = sh; }
    }
    uint32_t n = 0;
    for (; n + 1u < cap && n < want; n++) {
        double top = -1e9; char ch = '?';
        for (char k = ' '; k <= 'Z'; k++) {
            double s = 0;
            hell_glyph(k, g);
            for (long i = 0; i < 98; i++) { const long at = best + (3 + (long)n) * 98 + i; const double v = at < np ? p[at] - 128.0 : -128.0; s += (g[i / 14] >> (i % 14) & 1) ? v : -v; }
            if (s > top) { top = s; ch = k; }
        }
        out[n] = ch;
    }
    out[n] = 0;
}

static void whole(int port, bool lsb, const char *sent, const char *txt)   /* txt: what goes out, a character each */
{
    char got[64];
    reset();
    if (lsb) ts.dmod_mode = DEMOD_LSB;
    uint16_t a = 0, b = 0;
    keyup(port, sent);
    Pmr171Hell_TxHz(&a, &b);
    CHECK(a == (lsb ? 2000u : 1000u) && b == a);
    /* the queue counts the text down, the dots not in it; nothing of it says over before the text is out */
    uint32_t n = 4800, last = 1000;
    int ends = 0;
    for (int i = 0; i < 2000 && Pmr171Hell_TxAudio() == 2u; i++) {
        n += air(480);
        const int p = poll();
        if (p >= 0) {
            CHECK(p == port && port >= 0 && m.type == OP_TEXT_STATE && m.u.text_state.target == 5u && m.u.text_state.room == 0u && m.u.text_state.queued <= last && m.u.text_state.queued <= strlen(txt));
            last = m.u.text_state.queued;
            if (!last) ends++;
        }
    }
    CHECK(toff == 1 && Pmr171Hell_TxAudio() == 1u && !Pmr171Hell_Keyed());
    if (port >= 0) CHECK(ends >= 1 && last == 0);
    CHECK(Pmr171Hell_Sending());                       /* till TX is down: a press then still only stops */
    CHECK(pk > 0.99f && pk <= 1.0f);                   /* the level the path's own gain is made for */
    /* 17.5 columns a second, 7 a character, 7 characters of dots and space round the text */
    const double s = (double)n / 48000.0, w = (double)(strlen(txt) + 7u) * 7.0 / 17.5;
    CHECK(fabs(s - w) < 0.02);
    ts.txrx_mode = TRX_MODE_RX;
    (void)poll(); (void)poll();
    CHECK(!Pmr171Hell_Sending() && Pmr171Hell_TxAudio() == 0u && toff == 1 && ton == 1 && !Pmr171Hell_TakeDrop());
    read_back(lsb, got, sizeof got, (uint32_t)strlen(txt));
    char up[64];
    for (size_t i = 0; i <= strlen(txt); i++) up[i] = (char)(txt[i] >= 'a' && txt[i] <= 'z' ? txt[i] - 32 : txt[i]);
    checks++;
    if (strcmp(got, up)) { fails++; printf("FAIL: %s, sent %s, our decoder reads %s\n", lsb ? "LSB" : "USB", up, got); }
    printf("%s: %.1f s, our decoder reads \"%s\"\n", lsb ? "LSB" : "USB", s, got);
}

/* what refuses a Send, and that nothing keys then or later */
static void refusals(void)
{
    static const struct { const char *what; int code; } r[] = {
        { "another decoder", OPE_TX_REFUSED }, { "AM", OPE_TX_REFUSED }, { "CW", OPE_TX_REFUSED }, { "SAM", OPE_TX_REFUSED },
        { "TX lock or range", OPE_TX_REFUSED }, { "Crypt on", OPE_TX_REFUSED }, { "TX up", OPE_BUSY }, { "TX asked", OPE_BUSY },
        { "an FT8 run", OPE_BUSY }, { "a JS8 run", OPE_BUSY }, { "an Olivia send", OPE_BUSY }, { "a picture armed", OPE_BUSY }, { "256 characters", OPE_BUSY } };
    for (unsigned i = 0; i < sizeof r / sizeof *r; i++) {
        static char big[257];
        reset();
        if (i == 0) pmr171_decoder = 1; else if (i == 1) ts.dmod_mode = DEMOD_AM; else if (i == 2) ts.dmod_mode = DEMOD_CW;
        else if (i == 3) ts.dmod_mode = DEMOD_SAM; else if (i == 4) pol = 1; else if (i == 5) crypt = 1;
        else if (i == 6) ts.txrx_mode = TRX_MODE_TX; else if (i == 7) ts.ptt_req = true; else if (i < 11) other = (int)i - 7; else if (i == 11) armed = 1;
        memset(big, 'A', 256);
        const int e = send_text(1, OPROTO_TS_NOW, i == 12 ? big : "CQ");
        Pmr171Hell_TextState(&m);
        const int room = m.u.text_state.room;
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; other = armed = pol = crypt = 0; pmr171_decoder = 4; ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_DIG;
        for (int k = 0; k < 20; k++) (void)poll();
        checks++;
        if (e != r[i].code || ton || Pmr171Hell_Sending() || (i < 4 && room != 0)) { fails++; printf("FAIL: %s: answer %d, key-ups %d, room %d\n", r[i].what, e, ton, room); }
    }
    /* vu-open: sideband there is the microphone's alone: refused at once with its number; and between the Send and the key-up */
    reset(); own_no = 80; noted80 = 0;
    CHECK(send_text(1, OPROTO_TS_NOW, "CQ") == OPE_TX_REFUSED && noted80 == 80);
    own_no = noted80 = 0;
    CHECK(send_text(1, OPROTO_TS_NOW, "CQ") == 0);
    own_no = 80;
    (void)poll();
    CHECK(ton == 0 && !Pmr171Hell_Sending() && Pmr171Hell_TakeDrop() && noted80 == 80);
    own_no = 0;
    /* typed ahead, then its Send meets one of them: not keyed */
    for (unsigned i = 0; i < 3; i++) {
        reset();
        CHECK(send_text(1, 0, "CQ") == 0);
        for (int k = 0; k < 200; k++) (void)poll();
        CHECK(ton == 0 && !Pmr171Hell_Sending());      /* held: no send, a press keys */
        if (i == 0) other = 1; else if (i == 1) ts.txrx_mode = TRX_MODE_TX; else ts.ptt_req = true;
        CHECK(Pmr171Hell_Send(1, OPROTO_TS_NOW, NULL, 0) == OPE_BUSY);
        (void)poll();
        CHECK(ton == 0);
        other = 0; ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;
        CHECK(Pmr171Hell_Send(1, OPROTO_TS_NOW, NULL, 0) == 0);
        if (i == 0) pol = 1; else if (i == 1) other = 2; else ts.ptt_req = true;    /* and between the Send and the key-up */
        (void)poll();
        CHECK(ton == 0 && !Pmr171Hell_Sending() && Pmr171Hell_TakeDrop());
    }
    /* one send at a time: more text or another link's while it is on the air is busy, its plain stop isn't */
    reset(); keyup(1, "CQ TEST");
    CHECK(send_text(1, OPROTO_TS_NOW, "MORE") == OPE_BUSY && send_text(0, OPROTO_TS_NOW, "MORE") == OPE_BUSY && send_text(0, OPROTO_TS_CLEAR | OPROTO_TS_NOW, "MORE") == OPE_BUSY);
    CHECK(toff == 0 && Pmr171Hell_TxAudio() == 2u);
    CHECK(Pmr171Hell_Send(0, OPROTO_TS_CLEAR, NULL, 0) == 0 && toff == 1 && Pmr171Hell_TxAudio() == 1u);
}

enum { S_PTT, S_DIT, S_KEY, S_MODE, S_DEC, S_AM, S_SIDE, S_TUNE, S_LINK, S_TRIP, S_CRYPT, S_CLEAR, S_PTTSTOP, S_EXTI, S_ANEW, S_REFUSED, STOPS };
static const char *const stopn[STOPS] = { "the PTT", "the key", "a panel key", "the mode", "the decoder", "AM", "the sideband", "TUNE", "the link lost",
    "TX dropped", "Crypt", "the app's stop", "the PTT as a stop", "the PTT's interrupt", "its session begun anew", "TX never came" };
static void stops(int port)
{
    for (int s = 0; s < STOPS; s++) {
        if (port < 0 && (s == S_LINK || s == S_ANEW)) continue;
        reset();
        if (s == S_REFUSED) {
            CHECK(send_text(port, OPROTO_TS_NOW, "CQ TEST") == 0);
            for (int i = 0; i < 149; i++) (void)poll();
            CHECK(ton == 1 && hv_state == HV_WAIT);
        } else
            keyup(port, "CQ TEST DE TEST");
        bool theirs = false;                          /* the operator's TX: left up */
        switch (s) {
        case S_PTT: ptt = theirs = true; break;
        case S_DIT: dit = theirs = true; break;
        case S_KEY: keys = 1; break;
        case S_MODE: ts.dmod_mode = DEMOD_CW; break;
        case S_DEC: pmr171_decoder = 0; break;
        case S_AM: ts.dmod_mode = DEMOD_AM; break;
        case S_SIDE: ts.dmod_mode = DEMOD_LSB; break;
        case S_TUNE: ts.tune = 1; break;
        case S_LINK: ctl = 0; break;
        case S_ANEW: Pmr171Hell_LinkGone(port + 1); CHECK(Pmr171Hell_Sending()); Pmr171Hell_LinkGone(port); break;   /* link-stops */
        case S_TRIP: ts.txrx_mode = TRX_MODE_RX; break;
        case S_CRYPT: crypt = 1; break;
        case S_CLEAR: CHECK(Pmr171Hell_Send(0, OPROTO_TS_CLEAR, NULL, 0) == 0); break;
        case S_PTTSTOP: Pmr171Hell_PttStop(); break;
        case S_EXTI: theirs = true; Pmr171Hell_PttPress(); break;
        default: now_ms += 100; break;
        }
        const int p = poll();
        checks++;
        if (toff != (theirs ? 0 : 1) || Pmr171Hell_Sending() || Pmr171Hell_Keyed() || Pmr171Hell_TxAudio() == 2u || (theirs && Pmr171Hell_TxAudio())
            || p != port || (p >= 0 && (m.u.text_state.queued != 0 || m.u.text_state.room != HV_ROOM)) || !Pmr171Hell_TakeDrop()) {
            fails++; printf("FAIL: %s, port %d: TX offs %d, sending %d, audio %u, push %d q %u r %u\n", stopn[s], port, toff, Pmr171Hell_Sending(), Pmr171Hell_TxAudio(), p, m.u.text_state.queued, m.u.text_state.room);
        }
        ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false; ts.tune = 0; ptt = dit = false; keys = 0; crypt = 0; ctl = 1; ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_DIG; pmr171_decoder = 4;
        for (int i = 0; i < 300; i++) (void)poll();
        checks++;
        if (ton != 1 || Pmr171Hell_TxAudio()) { fails++; printf("FAIL: %s, port %d: keyed again (%d), audio %u\n", stopn[s], port, ton, Pmr171Hell_TxAudio()); }
    }
    /* the press before TX came takes the request back */
    reset();
    CHECK(send_text(port, OPROTO_TS_NOW, "CQ") == 0);
    (void)poll();
    CHECK(ts.ptt_req);
    Pmr171Hell_PttPress();
    CHECK(!ts.ptt_req && !Pmr171Hell_Keyed() && Pmr171Hell_TxAudio() == 0u);
}

/* the room is in characters, not bytes; and a key down since A-CALL's start ends A-CALL's send only once it is let go */
static void room_and_held(void)
{
    static char s[260];
    for (int over = 0; over < 2; over++) {
        reset();
        memset(s, 'A', sizeof s);
        memcpy(s + 254 + over, "\xC3\x89", 3);
        CHECK(send_text(1, OPROTO_TS_NOW, s) == (over ? OPE_BUSY : 0));
        Pmr171Hell_TextState(&m);
        CHECK(m.u.text_state.queued == (over ? 0u : 255u));
    }
    for (int port = -1; port < 2; port += 2) {
        reset(); held = 2u;
        keyup(port, "CQ TEST");
        keys = 2u; (void)poll();
        CHECK(Pmr171Hell_Sending() == (port < 0));      /* an app's send: any key ends it */
        if (port < 0) { keys = 6u; (void)poll(); CHECK(!Pmr171Hell_Sending() && toff == 1); }
        held = 0;
    }
}

/* vu-join: both TX checks, the text's and the send's, ask at the key-up's frequency (split's TX VFO, XIT) */
static void split_checks(void)
{
    f_lo = 14000000u; f_hi = 14350000u;
    reset();
    df.tune_new = 14070000u; ku_hz = 7070000u;      /* RX inside, TX outside: refused */
    CHECK(Pmr171Hell_Send(1, OPROTO_TS_NOW, (const uint8_t *)"CQ", 2) == OPE_TX_REFUSED);
    df.tune_new = 7070000u; ku_hz = 14070000u;      /* RX outside, TX inside: taken, and the send isn't dropped */
    CHECK(Pmr171Hell_Send(1, OPROTO_TS_NOW, (const uint8_t *)"CQ", 2) == 0);
    (void)poll();
    CHECK(Pmr171Hell_Sending());
    reset();
    ku_hz = 14070000u;
    CHECK(Pmr171Hell_Send(1, OPROTO_TS_NOW, (const uint8_t *)"CQ", 2) == 0);
    df.tune_new = 14070000u; ku_hz = 7070000u;      /* the TX VFO moved out before the key-up: dropped */
    (void)poll();
    CHECK(!Pmr171Hell_Sending());
    reset();
    df.tune_new = 0; ku_hz = 0; f_lo = 0; f_hi = 0xFFFFFFFFu;
}

int main(void)
{
    static const char cq[] = "cq cq de test test 0123456789 K";
    whole(1, false, cq, cq); whole(0, true, cq, cq); whole(-1, false, cq, cq);
    whole(1, false, "\"#$%&;<>@* 73 *", "\"#$%&;<>@* 73 *"); whole(1, true, "\xC3\x89t\xC3\xA9 e\xCC\x81 \xE2\x82\xAC.", "Ete e  .");
    room_and_held();
    refusals();
    split_checks();
    stops(1); stops(-1);
    CHECK(irq_on == 0 && stub_primask == 0);           /* each TX request inside the lock the interrupt's press waits for */
    printf("hell glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
