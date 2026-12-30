/* SPDX-License-Identifier: GPL-3.0-or-later
 * wspr-send: WSPR beacons through the real pmr171_wspr_glue.c, FT8 glue and receiver, over the test's clock. Included by
 * test_send_glue.c, last, and run by its --wspr. The beacon's own samples, out of the TX audio hook, go through our decoder. */
#include "pmr171_wsprtx_glue.h"
#include "pmr171_wspr_glue.h"
#include "wspr_tx.h"
#include "uikeys.h"
#include "../sbflip/sbflip.h"
SWRMeter swrm;
/* the power: a beacon's own (pmr171_eepromcal_glue.c, its sums in test_pwrcap_glue.c), over whatever is set */
static uint16_t ws_most;               /* the most this band gives, 0.1 W; 0 none known */
static uint16_t ws_on, ws_key_dw;      /* the beacon's power in force, 0 none; and at the last key-up */
static bool ws_read, ws_cut;           /* the band's watts were read; the duty rule would cut a beacon down */
static uint32_t ws_sets;
int Pmr171EepromCal_WattsRead(uint32_t hz) { (void)hz; return ws_read; }
uint16_t Pmr171EepromCal_SendGives(uint32_t hz, uint16_t dw) { (void)hz; return dw < ws_most ? dw : ws_most; }
uint16_t Pmr171EepromCal_SendStart(uint32_t hz, uint16_t dw) { return ws_on = Pmr171EepromCal_SendGives(hz, dw); }
void Pmr171EepromCal_SendEnd(void) { ws_on = 0; }
int Pmr171EepromCal_SendCut(uint32_t hz, uint16_t dw, uint8_t cap) { (void)hz; (void)dw; return cap == 10u && ws_cut; }
uint8_t Pmr171TxProtect_DutyAhead(uint32_t hz, uint32_t ms) { (void)hz; return ms >= 110592u ? 10u : 0u; }
float Pmr171TxProtect_SwrLast(void) { return 1.25f; }
const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return NULL; }
bool RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t l) { (void)b; CHECK(l == ts.power_level && !ws_on, "the level set, at the power set"); ws_sets++; return false; }
int Pmr171Meters_VuUncal(void) { return 0; }
volatile uint32_t pmr171_meter_results;   /* one every 50 ms (ws_pass), none with ws_still */
static bool ws_still;
/* a key's port: ws_key_port -1 a hand's; the words told on whatever screen is up */
static int ws_key_port = -1, ws_notes;
static char ws_note[64];
int Pmr171UiKeys_KeyLink(void) { return ws_key_port >= 0; }
int Pmr171Oproto_KeyPort(void) { return ws_key_port; }
static int ws_due = -1;                /* the seconds the last "WSPR beacon in N s" named */
void Pmr171UiKeys_Note(const char *s)
{
    struct pmr171_wsprtx_view v;
    ws_notes++;
    snprintf(ws_note, sizeof ws_note, "%s", s);
    if (sscanf(s, "WSPR beacon in %d s", &ws_due) != 1) return;
    Pmr171WsprTx_View(&v);
    CHECK(ws_due > 0 && ws_due <= 10 && ws_due == v.until_s, "said in %d s, it is %d s to go", ws_due, (int)v.until_s);
}
static uint32_t limit_ms, limits, limit_at;
static bool limit_no;                  /* the TX protection refuses the ask */
int Pmr171TxProtect_SendLimit(uint32_t ms)
{
    if (ms) { limits++; limit_at = requests; }
    limit_ms = limit_no ? 0u : ms;
    return ms != 0u && !limit_no;
}
static float ws_air[114 * 12000];      /* one slot at 12 kHz */
static uint32_t ws_first, ws_off;      /* ms into the slot: the first sample that isn't silence, TX off */
static bool ws_pc;                     /* the PC's audio went out while keyed */
static bool ws_page = true;             /* the WSPR page is up */
static bool ws_gps;                    /* ws_ready: GPS has the time and no app ever set it */
static uint32_t ws_dial;               /* the dial while keyed: XIT and split go in at the key-up, and out at its end */
static uint32_t ws_into(void) { return (uint32_t)(Pmr171Ft8_Utc() % WSPR_SLOT_MS); }
/* ms on, the TX audio kept by its place in the slot */
static void ws_pass(uint32_t ms)
{
    for (uint32_t k = 0; k < ms; k += 10) {
        if (ts.ptt_req && !ts.tx_disable) {
            at_switch(); ws_key_dw = ws_on; ws_dial = df.tune_new;
            df.tune_new = (split ? vfo[1].band[ts.band->band_mode].dial_value : df.tune_new) + (uint32_t)xit_hz;
        }
        if (ws_page) Pmr171WsprTx_Page();
        if (!ws_still && now_ms % 50u < 10u) pmr171_meter_results++;
        const bool was = ts.txrx_mode == TRX_MODE_TX;
        float rx[120];
        for (int i = 0; i < 120; i++) rx[i] = 0.001f * (float)((i * 7919) % 13 - 6);
        if (!was) Pmr171Ft8_AudioTap(rx, 120, 12000);
        Pmr171Ft8_Tick();
        AudioSample_t a[480];
        for (int i = 0; i < 480; i++) a[i].l = a[i].r = 7;
        const int kind = Pmr171Ft8_TxAudio(a, 480);
        CHECK((kind != 0) == (Pmr171WsprTx_Audio() != 0), "a beacon's samples are the radio's own, for their gain: %d", kind);
        const uint32_t into = ws_into();
        if (ts.txrx_mode == TRX_MODE_TX && into < 114000u) for (int i = 0; i < 120; i++) {
            ws_pc |= a[4 * i].l == 7;
            ws_air[into * 12u + (uint32_t)i] = (float)a[4 * i].l / (16384.0f * AUDIO_BIT_SCALE_UP);
            if (!ws_first && a[4 * i].l) ws_first = into;
        }
        if (was && ts.txrx_mode == TRX_MODE_RX) { ws_off = into; if (ws_dial) df.tune_new = ws_dial; ws_dial = 0; }
        now_ms += 10;
        if (now_ms < 10u) tick_hi += (uint64_t)1 << 32;
    }
}
static void ws_ready(void)
{
    static const uint8_t st[] = "K1ABC FN42";
    const char *w;
    ts.tx_disable = 0; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; keys = 0; mic = 0; ts.tune = 0;
    ts.dmod_mode = DEMOD_USB; ts.tx_audio_source = TX_AUDIO_MIC; ts.power_level = 20;
    df.tune_new = 14095600;
    pmr171_ft8_mode = 7;
    static const struct stub_band b20 = { 5 };
    ts.band = &b20;
    ws_most = 200; ws_read = true; ws_cut = false; ws_page = true; ws_dial = 0;
    split = false; xit_hz = 0; policy = TXP_OK; key_answer = 0; crypt_on = 0; gps_utc = 0; in_ctl[0] = in_ctl[1] = false;
    swrm.fwd_pwr = 1.02f; ws_still = false; ws_key_port = -1;
    CHECK(Pmr171Ft8_SetStation(st, sizeof st - 1) == 0, "station");
    Pmr171WsprTx_Every(0);
    static uint32_t k;
    k = (k + 1u) % 60u;                /* 3 s before an even minute from noon on, never the slot of the beacon before or the next */
    if (ws_gps) gps_utc = 1;
    else Pmr171Ft8_SetUtc(43200000u - 3000u + k * 600000u);
    (void)Pmr171WsprTx_Rows(20, 2, 0); (void)Pmr171WsprTx_Rows(10, 2, 0);   /* 1 W, 2 h, a free tone */
    ws_pass(500);
    (void)Pmr171WsprTx_Ended(&w);
    memset(ws_air, 0, sizeof ws_air);
    ws_first = ws_off = 0; ws_pc = false;
}
static bool ws_says(const char *w, const char *want) { return w && strstr(w, want); }

/* the link: the real wspr_state, wspr_ctl and wspr_poll, cut from pmr171_oproto_glue.c */
static bool inited = true, ws_open = true;   /* ws_open: a session is there to push to */
int Pmr171Oproto_PushAll(const struct oproto_msg *a) { if (ws_open) ws_sent(a, -1); return ws_open; }
#include WSPRCUT
/* WSPR_CTL from a port's client, over the wire and the link's own rule for who may (oproto_link_rx: ERROR 4) */
static int ws_ctl(int port, uint8_t action, uint8_t every, uint8_t hours, uint16_t dw, uint16_t tone)
{
    struct oproto_msg m = { .type = OP_WSPR_CTL }, d;
    uint8_t b[16];
    m.u.wspr_ctl.action = action; m.u.wspr_ctl.every = every; m.u.wspr_ctl.hours = hours; m.u.wspr_ctl.dw = dw; m.u.wspr_ctl.tone = tone;
    const int n = oproto_msg_encode(&m, b, sizeof b), e = oproto_msg_decode(OP_WSPR_CTL, b, (uint16_t)n, &d);
    if (e) return e;
    if (oproto_needs_control(&d) && !in_ctl[port]) return OPE_LISTEN_ONLY;
    P = &ports[port];
    err = 0;
    wspr_ctl(&d, 7);
    return err;
}
/* the state that went out last, checked for the station's call sign and grid */
static struct oproto_msg ws_state(void)
{
    static struct oproto_msg d;
    static char t[OPROTO_WSPR_TEXT_MAX + 1u];
    CHECK(ws_n >= (int)OPROTO_WSPR_STATE_LEN && oproto_msg_decode(OP_WSPR_STATE, ws_b, (uint16_t)ws_n, &d) == OPE_OK, "a state went out");
    for (int i = 0; i + 4 <= ws_n; i++) CHECK(memcmp(&ws_b[i], "K1AB", 4) && memcmp(&ws_b[i], "FN42", 4), "no call sign or grid in it");
    memcpy(t, d.u.wspr_state.text, d.u.wspr_state.len);
    t[d.u.wspr_state.len] = 0;
    d.u.wspr_state.text = (const uint8_t *)t;
    return d;
}
static void ws_poll_for(uint32_t ms) { for (uint32_t k = 0; k < ms; k += 100) { ws_pass(100); wspr_poll(); } }
static void ws_link(void)
{
    struct oproto_msg s;
    const char *w;
    ws_ready();
    CHECK(ws_ctl(1, 1, 10, 4, 5, 0) == OPE_LISTEN_ONLY && ws_ctl(1, 2, 0, 4, 5, 0) == OPE_LISTEN_ONLY && !Pmr171WsprTx_Sending(), "no control: no start");
    in_ctl[1] = true;
    int n0 = ws_msgs;
    CHECK(ws_ctl(1, 1, 10, 4, 5, 1500) == 0 && ws_msgs == n0 + 1 && ws_seq == 7, "a start is answered with the state");
    s = ws_state();
    CHECK(s.u.wspr_state.run == WSPRT_WAIT && s.u.wspr_state.flags == OPROTO_WSPR_F_LINK && s.u.wspr_state.every == 10 && s.u.wspr_state.hours == 4 && s.u.wspr_state.dw == 5
          && s.u.wspr_state.gives_dw == 5 && s.u.wspr_state.tone == 1500 && s.u.wspr_state.end_s == 4u * 3600u && s.u.wspr_state.next_s <= 2400u && !s.u.wspr_state.len,
          "one slot in 10, 0.5 W, 4 h: run %u, flags %u, end %u, next %u", s.u.wspr_state.run, s.u.wspr_state.flags, (unsigned)s.u.wspr_state.end_s, s.u.wspr_state.next_s);
    /* a stop from a client with no control, and what the push says */
    CHECK(ws_ctl(0, 0, 0, 0, 0, 0) == 0 && ws_seq == 7, "anyone's stop");
    ws_poll_for(600); s = ws_state();
    CHECK(!Pmr171WsprTx_Sending() && ws_seq == -1 && s.u.wspr_state.run == 0 && s.u.wspr_state.stop == WSPRT_S_REMOTE && s.u.wspr_state.flags == 0
          && s.u.wspr_state.next_s == OPROTO_WSPR_NO_TIME && s.u.wspr_state.end_s == 0xFFFFFFFFu && ws_says((const char *)s.u.wspr_state.text, "program stopped it"), "off, and why: '%s'", (const char *)s.u.wspr_state.text);
    /* one beacon, sent: its watts and SWR */
    CHECK(ws_ctl(1, 2, 0, 2, 10, 0) == 0 && (ws_state().u.wspr_state.flags & OPROTO_WSPR_F_NEXT), "one beacon");
    const uint16_t had = ws_state().u.wspr_state.sent;
    ws_poll_for(40000); s = ws_state();
    CHECK(s.u.wspr_state.run == WSPRT_SENDING && s.u.wspr_state.next_s > 60 && s.u.wspr_state.next_s < 95 && s.u.wspr_state.air_hz >= 1410, "on the air, %u s left", s.u.wspr_state.next_s);
    ws_poll_for(85000); s = ws_state();
    CHECK(s.u.wspr_state.run == 0 && s.u.wspr_state.stop == WSPRT_S_DONE && s.u.wspr_state.last_dw == 10 && s.u.wspr_state.last_swr == 125 && s.u.wspr_state.sent == had + 1u && !s.u.wspr_state.len, "sent: %u x 0.1 W, SWR %u", s.u.wspr_state.last_dw, s.u.wspr_state.last_swr);
    n0 = ws_msgs; ws_poll_for(30000); CHECK(ws_msgs == n0, "off and nothing new: no push");
    ws_open = false; CHECK(ws_ctl(1, 1, 10, 2, 10, 0) == 0, "on"); n0 = ws_msgs; ws_poll_for(1000); CHECK(ws_msgs == n0, "no session"); ws_open = true;
    ws_poll_for(600); CHECK(ws_msgs == n0 + 1, "the change goes to the session that comes"); ws_poll_for(20000); CHECK(ws_msgs >= n0 + 2 && ws_msgs <= n0 + 4, "the seconds: every 10 s, %d", ws_msgs - n0);
    CHECK(ws_ctl(1, 0, 0, 0, 0, 0) == 0, "off"); ws_pass(20);
    /* on and off again between two looks, the end just as the one before it: whoever was told "on" hears "off", once */
    for (int k = 0; k < 24; k++) {
        ws_poll_for(1000u + 100u * (uint32_t)(k % 6)); n0 = ws_msgs;
        if (k < 12) CHECK(ws_ctl(1, k & 1 ? 2 : 1, 10, 2, 10, 0) == 0 && ws_state().u.wspr_state.run == WSPRT_WAIT, "on");
        else { CHECK(Pmr171WsprTx_Every(10) == NULL, "on"); wspr_push_here(); CHECK(ws_state().u.wspr_state.run == WSPRT_WAIT, "told on"); }
        ws_pass(100);
        if (k < 12) Pmr171WsprTx_Stop(); else Pmr171WsprTx_Every(0);
        ws_poll_for(1000); s = ws_state();
        CHECK(!Pmr171WsprTx_Sending() && ws_msgs > n0 + 1 && ws_seq == -1 && s.u.wspr_state.run == 0 && s.u.wspr_state.stop == (k < 12 ? WSPRT_S_REMOTE : WSPRT_S_USER), "%d: the end after a start: run %u, %d messages", k, s.u.wspr_state.run, ws_msgs - n0);
        n0 = ws_msgs; ws_poll_for(3000); CHECK(ws_msgs == n0, "%d: and no more", k);
    }
    /* each refusal of the page's: ERROR 9, the words in the state before it, nothing keyed */
    static const char *const say[] = { "TX lock", "Outside", "Needs USB" };
    for (int i = 0; i < 4; i++) {
        ws_ready(); in_ctl[1] = true;
        if (i == 0) policy = TXP_REFUSED_TX_LOCK; else if (i == 1) df.tune_new = 14200000; else if (i == 2) ts.dmod_mode = DEMOD_FM; else crypt_on = 1;
        const uint32_t r0 = requests;
        for (uint8_t a = 1; a < 3; a++) {
            n0 = ws_msgs;
            CHECK(ws_ctl(1, a, 2, 2, 10, 0) == OPE_TX_REFUSED && ws_msgs == n0 + 1 && ws_seq == -1, "%d: refused", i);
            s = ws_state();
            CHECK(s.u.wspr_state.run == 0 && s.u.wspr_state.stop == WSPRT_S_NOT && ws_says((const char *)s.u.wspr_state.text, i == 0 ? txr_text(TXR_TX_LOCK) : i == 3 ? "Crypt" : say[i]), "%d: '%s'", i, (const char *)s.u.wspr_state.text);
        }
        ws_pass(130000);
        CHECK(requests == r0 && !Pmr171WsprTx_Sending(), "%d: nothing keyed", i);
        ts.dmod_mode = DEMOD_USB;
    }
    /* the page's own is the page's: no app's flag */
    ws_ready(); CHECK(Pmr171WsprTx_Every(10) == NULL, "on"); wspr_push_here(); CHECK(!(ws_state().u.wspr_state.flags & OPROTO_WSPR_F_LINK), "the page's own");
    Pmr171WsprTx_Every(0); ws_pass(20); (void)Pmr171WsprTx_Ended(&w);
}

/* review-wspr-send-2 L6: the clock's hold as the FT8 glue asks for it: GPS lost while a schedule is on, the RTC 2 s from it.
 * First of all: an app's time, once set, stands for good */
static void ws_clock(void)
{
    ws_gps = true; gps_back = 2000;
    ws_ready();
    ts.rtc_present = true;
    ws_pass(3000);
    CHECK(Pmr171WsprTx_Every(10) == NULL, "on");
    const int64_t d0 = Pmr171Ft8_Utc() - (int64_t)now_ms;
    gps_utc = 0;
    ws_pass(1500000u);
    CHECK(Pmr171WsprTx_Sending() && Pmr171Ft8_Utc() - (int64_t)now_ms == d0, "on, the clock moved %d ms", (int)(Pmr171Ft8_Utc() - (int64_t)now_ms - d0));
    Pmr171WsprTx_Every(0);
    ws_pass(1000);
    CHECK(Pmr171Ft8_Utc() - (int64_t)now_ms != d0, "off: to the RTC's again");
    ws_gps = false; gps_back = 0; ts.rtc_present = false;
}

/* review-wspr-send-2 M1: far over its row for a second of readings: off at once, and nothing after it */
static void ws_hot(void)
{
    static const struct { uint16_t row; float w, bad; uint32_t ms; bool still, ends; const char *say; } c[] = {
        { 10, 1.5f,  0, 60000, false, false, NULL }, { 10, 1.6f, 0, 3000, false, true, "read 1.6 W, not 1" },
        { 10, 6.0f,  0, 3000,  false, true, "read 6 W, not 1" }, { 10, 6.0f, 0, 900, false, false, NULL },
        { 10, 6.0f,  0, 60000, true,  false, NULL },            /* one reading, however long it stands */
        { 10, 6.0f,  1, 3000,  false, true, "read 6 W, not 1" }, { 10, NAN, 0, 60000, false, false, NULL },
        { 2,  0.68f, 0, 60000, false, false, NULL }, { 2, 0.75f, 0, 3000, false, true, "not 0.2" },
        { 50, 7.4f,  0, 60000, false, false, NULL }, { 50, 7.6f, 0, 3000, false, true, "read 7.6 W, not 5" },
        { 10, INFINITY, 0, 3000, false, true, "read 99 W" },
    };
    struct pmr171_wsprtx_view v;
    struct oproto_msg s;
    const char *w;
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) for (int late = 0; late < 2; late++) {
        ws_ready(); in_ctl[1] = true;
        CHECK(ws_ctl(1, 1, 2, 2, c[i].row, 0) == 0 && ws_ctl(1, 2, 0, 2, c[i].row, 0) == 0, "on");
        swrm.fwd_pwr = (float)c[i].row * 0.1f;
        ws_pass(5000); ws_poll_for(late ? 90000 : 1000);
        const uint32_t r0 = requests;
        const int o0 = offs;
        CHECK(ts.txrx_mode == TRX_MODE_TX, "on the air");
        ws_still = c[i].still;
        for (uint32_t t = 0; t < c[i].ms && !(late && t >= 12000); t += 50) { swrm.fwd_pwr = c[i].bad && t % 100u ? NAN : c[i].w; ws_pass(50); if (t == 900) CHECK(Pmr171WsprTx_Keyed(), "%u: not in under a second", i); }
        Pmr171WsprTx_View(&v);
        CHECK((v.run == WSPRT_SENDING) == !c[i].ends && (offs != o0) == c[i].ends && (ts.txrx_mode == TRX_MODE_TX) == !c[i].ends, "%u: %.2f W at %u: run %u", i, (double)c[i].w, c[i].row, v.run);
        if (!c[i].ends) { Pmr171WsprTx_Every(0); ws_pass(20); continue; }
        ws_poll_for(600); s = ws_state();
        CHECK(s.u.wspr_state.run == 0 && s.u.wspr_state.every == 0 && s.u.wspr_state.stop == WSPRT_S_NOT && ws_says((const char *)s.u.wspr_state.text, "It read"), "the state: %u, '%s'", s.u.wspr_state.stop, (const char *)s.u.wspr_state.text);
        CHECK(!ws_on && Pmr171WsprTx_Ended(&w) && ws_says(w, "Beacon off: it") && ws_says(w, c[i].say), "%u: '%s'", i, w ? w : "");
        swrm.fwd_pwr = 1.0f;
        CHECK(ws_says(Pmr171WsprTx_Next(), "change Power"), "no other at this row");
        ws_pass(250000);
        CHECK(requests == r0 && !Pmr171WsprTx_Sending(), "%u: the schedule stopped", i);
    }
}

/* 6b: low results among high ones take some off the count, not all: in n results the first `high` read hi, the rest 1 W */
static void ws_hot_mixed(void)
{
    static const struct { float hi; unsigned high, n; uint32_t ms; bool ends; } c[] = {
        { 6.0f, 9, 10, 5000, true }, { 6.0f, 19, 20, 5000, true }, { 6.0f, 4, 5, 5000, true }, { 1.6f, 4, 5, 5000, true },
        { 6.0f, 1, 2, 90000, false }, { 6.0f, 1, 3, 90000, false }, { 6.0f, 1, 10, 90000, false }, { 6.0f, 1, 20, 90000, false }, { 1.6f, 1, 5, 90000, false },
    };
    const char *w;
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) for (unsigned at = 0; at < 2; at++) {   /* the cycle from its start, and from its low one */
        ws_ready();
        CHECK(Pmr171WsprTx_Next() == NULL, "on");
        swrm.fwd_pwr = 1.0f;
        ws_pass(6000);
        CHECK(ts.txrx_mode == TRX_MODE_TX, "on the air");
        uint32_t t = 0;
        for (unsigned k = at ? c[i].high : 0u; t < c[i].ms && Pmr171WsprTx_Keyed(); t += 50, k++) { swrm.fwd_pwr = k % c[i].n < c[i].high ? c[i].hi : 1.0f; ws_pass(50); }
        CHECK(Pmr171WsprTx_Keyed() == !c[i].ends && (ts.txrx_mode == TRX_MODE_TX) == !c[i].ends, "%.1f W in %u of %u results: %s after %u ms", (double)c[i].hi, c[i].high, c[i].n, c[i].ends ? "on" : "off", (unsigned)t);
        if (c[i].ends) CHECK(t >= 1000 && Pmr171WsprTx_Ended(&w) && ws_says(w, c[i].hi > 2.0f ? "read 6 W, not 1" : "read 1.6 W, not 1"), "%u: %u ms, '%s'", i, (unsigned)t, w ? w : "");
        Pmr171WsprTx_Every(0); ws_pass(20);
    }
}

/* M2: a schedule stays on the band it was started on; its own XIT, split and moves inside the window are no reason */
static void ws_band(void)
{
    struct oproto_msg s;
    const char *w;
    for (int k = 0; k < 4; k++) {                          /* the page's, an app's; before its first beacon, after one */
        ws_ready(); in_ctl[1] = true;
        CHECK((k & 1 ? ws_ctl(1, 1, 10, 4, 10, 0) == 0 : Pmr171WsprTx_Every(10) == NULL), "on");
        if (k & 2) { CHECK(Pmr171WsprTx_Next() == NULL, "and one now"); ws_pass(120000); }
        CHECK(Pmr171WsprTx_Sending() && ts.txrx_mode == TRX_MODE_RX, "waiting");
        const uint32_t r0 = requests;
        df.tune_new = 7038600;
        ws_poll_for(600); s = ws_state();
        CHECK(!Pmr171WsprTx_Sending() && s.u.wspr_state.stop == WSPRT_S_DIAL && ws_says((const char *)s.u.wspr_state.text, "dial moved") && Pmr171WsprTx_Ended(&w) && ws_says(w, "dial moved"), "%d: another band: '%s'", k, (const char *)s.u.wspr_state.text);
        ws_pass(1300000u);
        CHECK(requests == r0, "%d: nothing keyed there", k);
        CHECK(Pmr171WsprTx_Next() == NULL, "a new start there is taken"); ws_pass(130000); CHECK(requests == r0 + 1, "and goes out"); Pmr171WsprTx_Every(0); ws_pass(20);
    }
    for (int k = 0; k < 3; k++) {
        ws_ready();
        if (k == 0) { xit_hz = 200; df.tune_new -= 200; }
        if (k == 1) { split = true; vfo[1].band[ts.band->band_mode].dial_value = 14095600; df.tune_new = 14074000; }
        CHECK(Pmr171WsprTx_Every(2) == NULL && Pmr171WsprTx_Next() == NULL, "on");
        ws_pass(500);
        if (k == 2) df.tune_new += 20;
        const uint32_t r0 = requests;
        ws_pass(600000u);
        CHECK(Pmr171WsprTx_Sending() && requests >= r0 + 2u, "%d: goes on: %u sent", k, (unsigned)(requests - r0));
    }
    split = false; xit_hz = 0;
}

/* L2 to L4: what ends with an app, and what the radio's screen says of an app's beacon */
static void ws_app(void)
{
    struct pmr171_wsprtx_view v;
    const char *w;
    for (int k = 0; k < 6; k++) {                          /* the panel's keys from the app: one in 10, one now; then with the page left */
        ws_ready(); in_ctl[1] = true; ws_key_port = 1;
        CHECK((k & 1 ? Pmr171WsprTx_Next() : Pmr171WsprTx_Every(10)) == NULL, "on, by the app's keys");
        ws_key_port = -1;
        Pmr171WsprTx_View(&v); CHECK(v.by_link, "counts as the app's");
        ws_pass(k & 2 ? 30000 : 1000);
        CHECK(Pmr171WsprTx_Sending(), "on");
        if (k < 4) in_ctl[1] = false; else { ws_page = false; ws_pass(k & 1 ? 1000 : 11000); if (k & 1) Pmr171WsprTx_Every(0); }
        ws_pass(20);
        CHECK(!Pmr171WsprTx_Sending() && ts.txrx_mode == TRX_MODE_RX && Pmr171WsprTx_Ended(&w) && (k == 5 || ws_says(w, k < 4 ? "app is gone" : "page was left")), "%d: '%s'", k, w ? w : "");
    }
    for (int k = 0; k < 2; k++) {                          /* control gone and back within a pass: waiting, on the air */
        ws_ready(); in_ctl[1] = true;
        CHECK(ws_ctl(1, 2, 0, 2, 10, 0) == 0, "on"); ws_pass(k ? 30000 : 500);
        Pmr171WsprTx_LinkGone(0); ws_pass(20); CHECK(Pmr171WsprTx_Sending(), "the other port's is no reason");
        Pmr171WsprTx_LinkGone(1); ws_pass(20);
        CHECK(!Pmr171WsprTx_Sending() && ts.txrx_mode == TRX_MODE_RX && Pmr171WsprTx_Ended(&w) && ws_says(w, "app is gone"), "%d: '%s'", k, w ? w : "");
        ws_ready(); CHECK(Pmr171WsprTx_Every(10) == NULL, "on"); Pmr171WsprTx_LinkGone(0); Pmr171WsprTx_LinkGone(1); ws_pass(20);
        CHECK(Pmr171WsprTx_Sending(), "a hand's goes on");
    }
    for (int k = 0; k < 3; k++) {                          /* an app's with the page closed; open; a hand's */
        ws_ready(); in_ctl[1] = true; ws_page = k != 0;
        CHECK(k < 2 ? ws_ctl(1, 1, 2, 2, 10, 0) == 0 : Pmr171WsprTx_Every(2) == NULL, "on");
        const int n0 = ws_notes;
        const uint32_t r0 = requests;
        ws_pass(900000u);
        const int n = ws_notes - n0, sent = (int)(requests - r0);
        CHECK(sent >= 2 && (k ? n == 0 : n >= sent - 1 && n <= sent + 1 && ws_says(ws_note, "Send off stops it") && !strstr(ws_note, "PTT")), "%d: said %d times for %d: '%s'", k, n, sent, ws_note);
        CHECK(Pmr171WsprTx_Sending(), "%d: still on", k);
        Pmr171WsprTx_Every(0); ws_pass(20);        /* Send off, on the page: as the words say */
        CHECK(!Pmr171WsprTx_Sending() && ts.txrx_mode == TRX_MODE_RX, "%d: Send off stops it", k);
    }
    for (int k = 0; k < 2; k++) {                          /* review-12c-final F2: started just before its slot: the seconds that are left */
        ws_ready(); in_ctl[1] = true; ws_page = false; ws_due = -1;
        ws_pass(60000);                                    /* one with a minute to go and stopped: the note is owed again */
        CHECK(ws_ctl(1, 2, 0, 2, 10, 0) == 0, "on"); ws_pass(200); Pmr171WsprTx_Every(0);
        ws_pass(k ? 53800u : 57800u);                      /* 8.5 s to its minute, or 4.5 s */
        CHECK(ws_ctl(1, 2, 0, 2, 10, 0) == 0, "on");       /* one, in the next slot */
        ws_pass(2000);
        CHECK(k ? ws_due > 5 && ws_due < 10 : ws_due > 0 && ws_due < 6, "%d: said in %d s", k, ws_due);
        ws_page = true; Pmr171WsprTx_Every(0); ws_pass(20);
    }
    ws_page = true;
}

/* own-source: the main loop takes the links' messages and the keys, then the key-up, then the senders' tick. A send stopped
 * between its request and that key-up still has its request up: the key-up is silent, never the microphone's. One that a program
 * or the mic's PTT asks for by then is theirs, and so is the next */
enum { SK_FT8, SK_FT8_NEW, SK_STATION, SK_PANEL, SK_JS8, SK_WS_LINK, SK_WS_KEY, SK_WS_STOP, SK_N };
static const char *const sk_name[SK_N] = { "FT8's stop", "a new FT8 send", "a new station", "the panel's FT8 stop", "JS8's stop",
                                           "WSPR's link gone", "a panel key in a beacon", "WSPR's stop" };
static bool sk_asks(int k)
{
    ws_ready();
    in_ctl[0] = true;
    if (k <= SK_JS8) { pmr171_ft8_mode = k == SK_JS8 ? 3 : 1; pass(100); }
    if (k >= SK_WS_LINK) { if (Pmr171WsprTx_LinkStart(0, 10, false)) return false; }
    else if ((k == SK_JS8 ? js8_long() : Pmr171Ft8_Send(k == SK_PANEL ? -1 : 0, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0)) != 0) return false;
    for (int t = 0; t < 1300000 && !ts.ptt_req; t += 10) { if (k <= SK_JS8) pass(10); else ws_pass(10); }
    return ts.ptt_req && ts.txrx_mode == TRX_MODE_RX;
}
static void sk_stop(int k)
{
    switch (k) {
    case SK_FT8: (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, (const uint8_t *)"", 0); break;
    case SK_FT8_NEW: CHECK(ft8_cq() == 0, "a new send is taken"); break;
    case SK_STATION: CHECK(Pmr171Ft8_SetStation((const uint8_t *)"VE1ABC FN74", 11) == 0, "a new station is taken"); break;
    case SK_PANEL: CHECK(Pmr171Ft8_PanelStop(), "the panel's stop is taken"); break;
    case SK_JS8: (void)js8_send(0, OPROTO_JS8_STOP, 0, ""); break;
    case SK_WS_LINK: Pmr171WsprTx_LinkGone(0); break;
    case SK_WS_KEY: (void)Pmr171WsprTx_PanelKey(UK_PWR + 1, 0, 1); break;
    default: Pmr171WsprTx_Stop(); break;
    }
}
static void test_stops_at_switch(void)
{
    for (int who = 0; who < 3; who++)                  /* nobody else, a program's PTT, the mic's */
        for (int k = 0; k < SK_N; k++) {
            CHECK(sk_asks(k), "%s: the send asks for TX", sk_name[k]);
            const int o0 = offs, n0 = sw_n;
            sk_stop(k);
            CHECK(ts.ptt_req, "%s: its request is still up", sk_name[k]);
            cat_ptt = who == 1; ptt_line = who == 2;
            if (k <= SK_JS8) pass(10); else ws_pass(10);
            /* WSPR's stop is taken at the tick: till then the beacon runs, and a program's PTT over a send is silent */
            CHECK(sw_n == n0 + 1 && sw_own == (who == 0 || k == SK_WS_STOP ? 1 : 0), "%s, %d asks too: %d key-ups, the last %s", sk_name[k], who, sw_n - n0, sw_own ? "silent" : "from the microphone");
            CHECK(offs == o0 + 1 && ts.txrx_mode == TRX_MODE_RX, "%s: unkeyed at the tick after", sk_name[k]);
            cat_ptt = ptt_line = false;
            CHECK(!Pmr171Ft8_OwnKeyUp(), "%s: the next key-up is the operator's", sk_name[k]);
            (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, (const uint8_t *)"", 0);
            pass(100);
        }
    pmr171_ft8_mode = 0;
    pass(100);
}

static void test_wspr_send(void)
{
    ws_clock();
    static uint8_t mem[256u * 1024u] __attribute__((aligned(32)));
    static struct wspr_rx rx;
    struct pmr171_wsprtx_view v;
    struct wspr_hit h[4];
    struct arena a;
    const char *w;
    /* what stands in the way, asked for one at a time: nothing keys, and it says why */
    ws_ready();
    now_ms += FT8_CLOCK_KEEP_MS; ws_pass(20);
    CHECK(ws_says(Pmr171WsprTx_Next(), "Clock not set") && ws_says(Pmr171WsprTx_Every(5), "Clock not set"), "a clock set 12 h ago");
#define WS_NOT(set, want) do { ws_ready(); set; const uint32_t r0 = requests; const char *w_ = Pmr171WsprTx_Next(), *e_ = Pmr171WsprTx_Every(2); \
        CHECK(ws_says(w_, want) && ws_says(e_, want), "%s: '%s'", want, w_ ? w_ : "taken"); ws_pass(6000); CHECK(requests == r0 && !Pmr171WsprTx_Sending(), "%s: nothing keys", want); } while (0)
    WS_NOT(memset(pmr171_ft8_station, 0, 16), "No call sign");
    WS_NOT(ws_most = 0, "No power known for 1 W");
    WS_NOT(Pmr171Ft8_SetStation((const uint8_t *)"K1ABC/P FN42", 12), "needs two messages");
    WS_NOT((gps_utc = 1, now_ms += 0, Pmr171Ft8_SetUtc((uint32_t)((true_ms() + 1500u) % 86400000u))), "1 s apart");
    WS_NOT(policy = TXP_REFUSED_TX_LOCK, txr_text(TXR_TX_LOCK));
    WS_NOT(policy = TXP_REFUSED_REGION_BAND, txr_text(txr_from_txp(TXP_REFUSED_REGION_BAND)));
    WS_NOT(key_answer = TXPR_HIGH_TEMP, txr_text(txr_from_txpr(TXPR_HIGH_TEMP)));
    WS_NOT(crypt_on = 1, "Crypt");
    WS_NOT(xit_hz = 300, "Outside the WSPR windows");
    WS_NOT((split = true, vfo[1].band[ts.band->band_mode].dial_value = 14074000), "Outside the WSPR windows");
    /* XIT and split onto the window: sent, and the dial's move with them is no stop */
    for (int k = 0; k < 2; k++) {
        ws_ready();
        if (k) { split = true; vfo[1].band[ts.band->band_mode].dial_value = 14095600; df.tune_new = 14074000; }
        else { xit_hz = 200; df.tune_new -= 200; }
        const uint32_t r0 = requests;
        CHECK(Pmr171WsprTx_Next() == NULL, "taken");
        ws_pass(125000);
        CHECK(requests == r0 + 1 && Pmr171WsprTx_Ended(&w) && !w, "%s: sent whole", k ? "split" : "XIT");
    }
    /* each asked again at the key-up itself: turned on, and in force by then */
    for (int k = 0; k < 4; k++) {
        ws_ready();
        const uint32_t r0 = requests;
        CHECK(Pmr171WsprTx_Every(2) == NULL && Pmr171WsprTx_Next() == NULL, "on");
        for (int g = 0; g < 1000 && ws_into() != 590u; g += 1) ws_pass(10);
        if (k == 0) crypt_on = 1;
        if (k == 1) ts.tx_disable = 1;
        if (k == 2) key_answer = TXPR_HIGH_TEMP;
        if (k == 3) policy = TXP_REFUSED_TX_LOCK;
        ws_pass(300);
        CHECK(requests == r0 && !Pmr171WsprTx_Sending() && Pmr171WsprTx_Ended(&w) && w && !ws_says(w, "Beacon off"), "asked at the key-up, %d: '%s'", k, w ? w : "");
        CHECK(!ws_on, "and the power set is back");
    }
    WS_NOT(df.tune_new = 14074000, "Outside the WSPR windows");
    WS_NOT(df.tune_new = 5287200, "Outside the WSPR windows");   /* no 60 m window in the band list */
    WS_NOT(df.tune_new = 14095600 + 185, "Outside the WSPR windows");
    WS_NOT(ts.dmod_mode = DEMOD_CW, "Needs USB or LSB");
    WS_NOT(ts.dmod_mode = DEMOD_AM, "Needs USB or LSB");
    WS_NOT(ts.tx_disable = 1, "TX");
    /* one beacon, on USB (the watts set) and on LSB (3 kHz up, the watts only near: the first one's by the meter): one key-up, its place in the slot, our decoder on its samples */
    for (int lsb = 0; lsb < 2; lsb++) {
        ws_ready();
        if (lsb) { ws_read = false; ws_most = 7; ts.dmod_mode = DEMOD_LSB; df.tune_new += 3000; ws_pass(200); }
        const uint32_t r0 = requests, l0 = limits;
        const int o0 = offs;
        const uint32_t s0 = ws_sets;
        CHECK(Pmr171WsprTx_Next() == NULL, "taken");
        Pmr171WsprTx_View(&v);
        CHECK(v.next && !v.every && v.dbm == 30 && !v.no && v.until_s >= 2 && v.until_s <= 4, "3 s to go: %d s, %d dBm", (int)v.until_s, v.dbm);
        ws_pass(60000);
        CHECK(requests == r0 + 1 && ts.txrx_mode == TRX_MODE_TX && Pmr171Ft8_Holding() && limits == l0 + 1 && limit_at == r0 && limit_ms <= 115000u, "keyed once, its limit asked first");
        CHECK(ws_key_dw == (lsb ? 7 : 10) && ws_on == ws_key_dw, "at the beacon's own power: %u", ws_key_dw);
        ws_pass(60000);
        CHECK(requests == r0 + 1 && offs == o0 + 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171WsprTx_Sending(), "one key-up, off after it");
        CHECK(!ws_on && ws_sets == s0 + 1, "and the power set is back");
        CHECK(ws_first >= 1000 && ws_first <= 1020 && ws_off >= 111590 && ws_off <= 111640, "on the air %u to %u ms", (unsigned)ws_first, (unsigned)ws_off);
        CHECK(!ws_pc && Pmr171WsprTx_Ended(&w) && w == NULL && !Pmr171WsprTx_Ended(&w), "no PC audio; sent, told once");
        if (lsb) {                     /* LSB's audio as the receiver turns it: 3000 - f */
            static struct sbflip F;
            sbflip_init(&F, 12000);
            sbflip_run(&F, ws_air, sizeof ws_air / sizeof ws_air[0]);
        }
        arena_init(&a, mem, sizeof mem);
        wspr_rx_open(&rx, &a);
        CHECK(wspr_rx_feed(&rx, ws_air, sizeof ws_air / sizeof ws_air[0], 0) == WSPR_EV_FULL, "a slot");
        const int n = wspr_rx_decode(&rx, h, 4);
        wspr_rx_close(&rx);
        Pmr171WsprTx_View(&v);
        CHECK(n == 1 && !strcmp(h[0].call, "K1ABC") && !strcmp(h[0].grid, "FN42") && h[0].dbm == 30 && fabsf(h[0].hz - (float)v.air_hz) < 1.0f && fabsf(h[0].dt) < 0.1f,
              "%s: %d decodes, %s %s %d at %.1f (%u), dt %.2f", lsb ? "LSB" : "USB", n, h[0].call, h[0].grid, h[0].dbm, h[0].hz, v.air_hz, h[0].dt);
        CHECK(v.air_hz >= 1410 && v.air_hz <= 1590 && v.dbm == 30 && !strcmp(v.by, lsb ? "by the meter" : "1W") && v.last_dw == 10 && v.last_swr == 125,
              "the next one: %d dBm, %s", v.dbm, v.by);
    }
    /* review-wspr-send-2 L6: the message itself has the watts the band gives, not the row's */
    ws_ready(); ws_most = 5; swrm.fwd_pwr = 0.5f;
    CHECK(Pmr171WsprTx_Next() == NULL, "taken");
    ws_pass(125000);
    arena_init(&a, mem, sizeof mem);
    wspr_rx_open(&rx, &a);
    CHECK(wspr_rx_feed(&rx, ws_air, sizeof ws_air / sizeof ws_air[0], 0) == WSPR_EV_FULL, "a slot");
    { const int n = wspr_rx_decode(&rx, h, 4); CHECK(n == 1 && h[0].dbm == 27, "0.5 W of 1 goes out as 27 dBm: %d, %d dBm", n, n ? h[0].dbm : -1); }
    wspr_rx_close(&rx);
    /* the watts in force, not the row's: held under it, and by the radio's meter only where none were read */
    ws_ready(); ws_most = 7; Pmr171WsprTx_View(&v); CHECK(v.dbm == 27 && !strcmp(v.by, "0.7W") && v.row_dw == 10 && v.dw == 7, "0.7 W of 1: %d dBm, %s", v.dbm, v.by);
    /* the last one read a quarter over the row: the next doesn't start, until the row changes */
    for (int k = 0; k < 2; k++) {
        ws_ready();
        swrm.fwd_pwr = k ? 1.26f : 1.2f;
        CHECK(Pmr171WsprTx_Every(2) == NULL && Pmr171WsprTx_Next() == NULL, "on");
        ws_pass(125000);
        CHECK(Pmr171WsprTx_Sending() == !k, "%d: goes on under 25 %% over", k);
        if (!k) continue;
        CHECK(Pmr171WsprTx_Ended(&w) && ws_says(w, "read 1.3 W, not 1"), "says why: '%s'", w ? w : "");
        Pmr171WsprTx_View(&v);
        CHECK(ws_says(v.no, "read 1.3 W") && ws_says(Pmr171WsprTx_Next(), "read 1.3 W"), "and no other starts");
        Pmr171WsprTx_PowerStep(-1); Pmr171WsprTx_View(&v);
        CHECK(!v.no && v.row_dw == 5 && v.dbm == 27, "a lower row does: %s", v.no ? v.no : "");
    }
    /* the user's own figure and tone; a dial 60 Hz high leaves a narrower part of the window */
    ws_ready();
    Pmr171WsprTx_PowerStep(9); Pmr171WsprTx_View(&v); CHECK(v.row_dw == 50 && v.dbm == 37, "5 W at most: %u", v.row_dw);
    Pmr171WsprTx_PowerStep(-9); Pmr171WsprTx_View(&v); CHECK(v.row_dw == 2 && v.dbm == 23, "0.2 W at least: %u", v.row_dw);
    Pmr171WsprTx_PowerStep(1); Pmr171WsprTx_ToneStep(19); Pmr171WsprTx_View(&v);
    CHECK(v.dbm == 27 && v.tone == 1500, "%d dBm, %u Hz", v.dbm, v.tone);
    Pmr171WsprTx_ToneStep(100); Pmr171WsprTx_View(&v); CHECK(v.tone == 1590 && !v.no, "the top");
    df.tune_new += 60; CHECK(ws_says(Pmr171WsprTx_Next(), "Outside"), "past the window's edge");
    CHECK(Pmr171WsprTx_Rows(15, 2, 0) && Pmr171WsprTx_Rows(10, 3, 0) && Pmr171WsprTx_Rows(10, 2, 1400) && Pmr171WsprTx_Rows(100, 2, 0), "only the rows' own figures");
    for (int i = 0; i < 20; i++) { ws_ready(); df.tune_new += 60; Pmr171WsprTx_Next(); ws_pass(5000); Pmr171WsprTx_View(&v); CHECK(v.run == WSPRT_SENDING && v.air_hz >= 1410 && v.air_hz <= 1530, "%u Hz", v.air_hz); }
    /* every stop, waiting, keying and on the air: off in the next pass, for good */
    for (int st = 0; st < 3; st++) for (int i = 0; i < 11; i++) {
        static const char *const what[] = { "PTT", "a key", "the dial", "a trip", "CAT's TX", "another mode", "LSB", "the row", "the knob on the page", "a program's stop", "the app gone" };
        ws_ready();
        in_ctl[1] = i == 10;
        if (i == 10) CHECK(ws_ctl(1, 1, 2, 2, 10, 0) == 0 && ws_ctl(1, 2, 0, 2, 10, 0) == 0, "on, by the app's message");
        else CHECK(Pmr171WsprTx_Every(2) == NULL && Pmr171WsprTx_Next() == NULL, "on");
        ws_pass(st == 0 ? 500 : 2000);
        if (st) for (int k = 0; k < 2000 && !ts.ptt_req; k += 10) ws_pass(10);
        if (st == 2) ws_pass(30000);
        Pmr171WsprTx_View(&v);
        CHECK(v.run == (st == 0 ? WSPRT_WAIT : st == 1 ? WSPRT_KEYING : WSPRT_SENDING), "%s: state %u", what[i], v.run);
        if ((st == 0 && (i == 1 || i == 2 || i == 3 || i == 6 || i == 8)) || (st == 1 && i == 3)) continue;
        const uint32_t r0 = requests;
        CHECK(Pmr171Ft8_Sending() == (st != 0), "PTT is a beacon's stop only from its key-up on (state %d)", st);
        if (st == 0 && i == 0) {               /* waiting: the press is the operator's own key-up, and the beacon goes off */
            const uint32_t l0 = limits;
            ts.ptt_req = true;
            ws_pass(300);
            CHECK(ts.txrx_mode == TRX_MODE_TX && !Pmr171WsprTx_Sending() && Pmr171WsprTx_Audio() == 0u && limits == l0, "PTT in the wait: on the air at once, its own audio and limit");
            ws_pass(130000);
            CHECK(ts.txrx_mode == TRX_MODE_TX && !Pmr171WsprTx_Sending(), "PTT held past the slot: the beacon does nothing to it");
            ts.txrx_mode = TRX_MODE_RX;
            CHECK(Pmr171WsprTx_Ended(&w) && w && w[0], "PTT in the wait: says why");
            ws_pass(130000);
            CHECK(requests == r0 && !Pmr171WsprTx_Sending(), "PTT in the wait: stays off");
            continue;
        }
        switch (i) {
        case 0: mic = 1; break;
        case 1: keys = 1; break;
        case 2: df.tune_new += 10; break;
        case 3: ts.txrx_mode = TRX_MODE_RX; break;
        case 4: cat_ptt = 1; break;
        case 5: pmr171_ft8_mode = 1; break;
        case 6: ts.dmod_mode = DEMOD_LSB; break;
        case 7: Pmr171WsprTx_Every(0); break;
        case 9: CHECK(ws_ctl(0, 0, 0, 0, 0, 0) == 0, "any client's stop"); break;
        case 10: in_ctl[1] = false; break;
        default: CHECK(Pmr171WsprTx_PanelKey(UK_TURN, 0, 1), "the turn is only the stop"); break;
        }
        const bool pend = ts.ptt_req;
        if (pend) ts.tx_disable = 1;           /* not up yet when the stop comes */
        ws_pass(20);
        ts.tx_disable = 0;
        CHECK(!Pmr171WsprTx_Sending() && !Pmr171WsprTx_Keyed() && !ts.ptt_req && ts.txrx_mode == TRX_MODE_RX, "%s, state %d: ended at once", what[i], st);
        CHECK(!ws_on, "%s, state %d: the power set is back", what[i], st);
        if (st == 1) CHECK(limit_ms == 0u, "%s: the ask for a long key-up taken back", what[i]);
        if (i == 1) { CHECK(Pmr171WsprTx_PanelKey(UK_MENU, 0, 1) && !Pmr171WsprTx_PanelKey(UK_MENU, 0, 1), "the press was the stop; the next is its own"); }
        CHECK(Pmr171WsprTx_Ended(&w) && w && w[0], "%s: says '%s'", what[i], w ? w : "");
        mic = 0; keys = 0; cat_ptt = 0;
        pmr171_ft8_mode = 7; ts.dmod_mode = DEMOD_USB;
        ws_pass(130000);   /* past the next even minute */
        CHECK(requests == r0 && !Pmr171WsprTx_Sending(), "%s: stays off", what[i]);
    }
    ws_link();
    ws_hot();
    ws_hot_mixed();
    ws_band();
    ws_app();
    /* a stop asked for before a start isn't that start's; the page's own schedule outlives every link */
    ws_ready(); Pmr171WsprTx_Stop();
    CHECK(Pmr171WsprTx_Every(10) == NULL, "on"); in_ctl[0] = in_ctl[1] = true; ws_pass(100); in_ctl[0] = in_ctl[1] = false; ws_pass(100);
    CHECK(Pmr171WsprTx_Sending(), "the page's: USB lost is no stop");
    /* its hours: 1 h, and none begins after them; the page left ends one started there, not the app's */
    (void)Pmr171WsprTx_Rows(10, 1, 0);
    ws_pass(3590000u); CHECK(Pmr171WsprTx_Sending(), "59 minutes in");
    Pmr171WsprTx_View(&v); CHECK(v.hours == 1 && v.end_s >= 0 && v.end_s <= 11, "%d s to its end", (int)v.end_s);
    ws_pass(130000); CHECK(!Pmr171WsprTx_Sending() && Pmr171WsprTx_Ended(&w) && ws_says(w, "its 1 h are up"), "'%s'", w ? w : "");
    for (int k = 0; k < 2; k++) {
        ws_ready(); in_ctl[0] = true;
        CHECK(k ? ws_ctl(0, 1, 10, 1, 10, 0) == 0 : Pmr171WsprTx_Every(10) == NULL, "on");
        ws_page = false; ws_pass(k ? 100000u : 11000u); ws_page = true;
        CHECK(Pmr171WsprTx_Sending() == (k == 1), "the page left, %d", k);
        if (!k) CHECK(Pmr171WsprTx_Ended(&w) && ws_says(w, "page was left"), "'%s'", w ? w : "");
    }
    /* the duty rule would cut it down: it waits, and goes in the first slot with room */
    ws_ready(); ws_cut = true;
    { const uint32_t q0 = requests; CHECK(Pmr171WsprTx_Next() == NULL, "taken"); ws_pass(130000);
      CHECK(requests == q0 && Pmr171WsprTx_Sending(), "held back, still on"); ws_cut = false; key_answer = TXPR_PA_DUTY; ws_pass(120000);
      CHECK(requests == q0 && Pmr171WsprTx_Sending(), "the budget spent: held back too"); key_answer = 0; ws_pass(120000); CHECK(requests == q0 + 1, "then sent"); }
    /* TX lock turned on while it waits: off, and it says so */
    ws_ready(); CHECK(Pmr171WsprTx_Every(10) == NULL, "on"); policy = TXP_REFUSED_TX_LOCK; ws_pass(300);
    CHECK(!Pmr171WsprTx_Sending() && Pmr171WsprTx_Ended(&w) && ws_says(w, txr_text(TXR_TX_LOCK)), "TX lock: '%s'", w ? w : "");
    /* the TX protection refuses the long key-up: nothing keys, and it is off */
    ws_ready(); limit_no = true;
    { const uint32_t q0 = requests; CHECK(Pmr171WsprTx_Next() == NULL, "taken"); ws_pass(8000);
      CHECK(requests == q0 && !Pmr171WsprTx_Sending() && Pmr171WsprTx_Ended(&w) && ws_says(w, "refused"), "no limit, no key-up: '%s'", w ? w : ""); }
    limit_no = false;
    /* one slot in 2 for 40 minutes: half of them sent at most, the receiver has the rest, and never two in a row */
    ws_ready();
    const uint32_t r0 = requests, s0 = pmr171_wspr_time.slots;
    CHECK(Pmr171WsprTx_Every(2) == NULL, "on");
    ws_pass(2400000u + 2400u);
    Pmr171WsprTx_View(&v);
    const uint32_t tx = requests - r0, got = pmr171_wspr_time.slots - s0;
    CHECK(tx >= 7 && tx <= 10 && got >= 9 && tx + got >= 18 && tx + got <= 21, "%u sent, %u heard slots of 20", (unsigned)tx, (unsigned)got);
    printf("  WSPR: 40 minutes at one slot in 2: %u sent, %u received\n", (unsigned)tx, (unsigned)got);
    Pmr171WsprTx_Every(0); ws_pass(100);
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171WsprTx_Sending(), "off");
    pmr171_ft8_mode = 0; ws_pass(20);
}

/* vu-open: last, a run of its own: the cases before it count the slots */
static void test_wspr_vu(void)
{
    /* vu-open: 80, sideband there the microphone's alone; the policy's reason first; and one that comes while a beacon waits ends it unkeyed */
    WS_NOT(own_no = (uint8_t)TXR_VU_MIC, txr_text(TXR_VU_MIC));
    WS_NOT(policy = TXP_REFUSED_TX_LOCK, txr_text(TXR_TX_LOCK));
    own_no = 0;
    ws_ready();
    CHECK(!Pmr171WsprTx_Next(), "a beacon waiting");
    {
        const uint32_t r0 = requests;
        const char *end = NULL;
        own_no = (uint8_t)TXR_VU_MIC;
        ws_pass(6000);
        CHECK(requests == r0 && !Pmr171WsprTx_Sending() && Pmr171WsprTx_Ended(&end) && ws_says(end, txr_text(TXR_VU_MIC)), "80 while it waits: '%s'", end ? end : "");
        own_no = 0;
    }
}
