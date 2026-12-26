/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8's screen (pmr171_js8_ui.c, included whole): when it reads the decodes' texts. Each word of one is a search of the
 * word list, so none is read while the radio transmits or is about to; the list waits for RX. */
#include UI_SRC
#include <stdlib.h>

struct stub_ts ts;
struct stub_df df = { 7078000u };
uint8_t pmr171_ft8_mode = JS8_MODE_FIRST;
static struct js8_rx dec[60];
uint8_t pmr171_js8_all;
static bool kept;             /* the frames of the list before are in the new one */
static const char *named;     /* the text of every line, or NULL */
static int ndec, reads;
static uint32_t gen;
static mv_colours_t colours;
static mv_layout_t layout;
static char drawn[4000];

const struct js8_rx *Pmr171Js8_Decodes(int *n, uint32_t *g) {
    static uint32_t made;
    if (made != gen && !kept) for (int i = 0; i < 60; i++) snprintf(dec[i].text, sizeof dec[i].text, "%u.%d", (unsigned)(gen % 100000u), i);   /* each slot's frames are its own */
    made = gen;
    *n = ndec; *g = gen;
    return ndec ? dec : NULL;
}
int Pmr171Js8_Line(int i, char *out, size_t n) { reads++; if (named) snprintf(out, n, "%s", named); else snprintf(out, n, "LINE %d OF %u", i, (unsigned)gen); return 0; }
static struct js8_station *stp;
const struct js8_station *Pmr171Js8_Station(uint32_t *m) { (void)m; return stp; }
static unsigned on_air, of;          /* the frame under way, of how many; 0 none */
static char air_text[JS8C_OUT];
bool Pmr171Js8_TxView(uint8_t *run, uint8_t *frame, uint8_t *frames, const char **text_, bool *ar) { *run = 3; *frame = (uint8_t)on_air; *frames = (uint8_t)of; *text_ = air_text; *ar = false; return on_air != 0; }
/* the glue's side of a message written here */
static const char *refuse, *end_why;
static uint8_t sent_how;
static int sends, ended_now;
static uint32_t tick;
static bool tuning;            /* keyed as #176 counts it, the TX switch and PTT aside: TUNE, VOX holding */
int Pmr171TxRefuse_Keyed(void) { return ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || tuning; }
uint32_t HAL_GetTick(void) { return tick; }
uint8_t pmr171_ft8_wd = 6;
struct rfp_board pmr171_board;
t9_t pmr171_t9_entry;
static char me[12] = "Q9YOU";
void Pmr171Js8_Me(char call[12], char grid[5]) { strcpy(call, me); strcpy(grid, "FN20"); }
static uint16_t sent_hz;
static const char *info = "";
void Pmr171Js8_InfoText(char *b, size_t n) { snprintf(b, n, "%s", info); }
static const char *from;
const char *Pmr171Js8_From(int i, int8_t *snr) { if (i || !from) return NULL; *snr = -17; return from; }
int Pmr171UiKeys_KbdNoTx(void);
int Pmr171UiKeys_KbdNoTx(void) { return 0; }   /* usb-kbd: the radio's own keys */
const char *Pmr171Js8_PanelSend(uint8_t how, const char *t, uint16_t hz) { sends++; sent_hz = hz; sent_how = how; snprintf(air_text, sizeof air_text, "%s", t); return refuse; }
bool Pmr171Js8_PanelEnd(const char **why) { *why = end_why; const bool e = ended_now != 0; ended_now = 0; return e; }
void Pmr171Acall_Text(unsigned slot, char *buf, size_t n) { snprintf(buf, n, slot == 1 ? "" : "CQ TEST {CALL}"); }
const char *Pmr171Acall_Fill(unsigned slot, char *out, size_t n) { snprintf(out, n, "CQ TEST Q9YOU"); return slot == 1 ? "That A-CALL text is empty" : NULL; }
const char *rfp_board_name(const struct rfp_board *b) { (void)b; return "PMR-171"; }
uint8_t Pmr171Ft8_State(uint8_t *clk, uint32_t *utc, uint32_t *cyc) { *clk = 0; *utc = 0; *cyc = 0; return pmr171_ft8_mode; }
static const char *auto_stop;   /* why the automatic replies went off (pmr171_js8_glue.c), or NULL */
const char *Pmr171Js8_AutoStop(void) { return auto_stop; }
int Pmr171UiModes_StripRight(int end, uint16_t bg) { (void)bg; return end; }
static const char *sb_mark = "-U";
const char *Pmr171UiModes_Side(void) { return sb_mark; }
void Pmr171UiModes_StripSig(char *b, size_t n) { snprintf(b, n, "%s", sb_mark); }
const mv_layout_t *Pmr171MainView_Layout(void) { layout.col = &colours; return &layout; }
bool Pmr171MainView_ClockText(char *out, size_t n) { (void)n; out[0] = 0; return false; }
void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c) { (void)x; (void)y; (void)h; (void)w; (void)c; }

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define SEEN(s) (strstr(drawn, s) != NULL)
static void clear(void) { drawn[0] = 0; reads = 0; }

static unsigned cw = 6;     /* a character, px; the radio's is 8.4 */
uint16_t Pmr171Font_Width(const char *s, uint8_t f) { (void)f; return (uint16_t)(cw * strlen(s)); }
uint8_t Pmr171Font_Ascent(uint8_t f) { (void)f; return 11; }
uint16_t Pmr171Font_Print(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t f)
{
    (void)y; (void)fg; (void)bg; (void)f;
    strncat(drawn, s, sizeof drawn - strlen(drawn) - 2);
    strcat(drawn, "|");
    return x;
}
uint16_t pmr171_text_lost;

static const char *k_msg;
static bool press(unsigned key, bool l, int a) { clear(); k_msg = NULL; tick += 100; return Pmr171Js8Ui_Key(key, l, a, 0, 0, &k_msg); }
static void later(void) { clear(); tick += 1000; (void)Pmr171Js8Ui_Tick(0, 0); }
static const char *bar_text(void)
{
    static char b[100];
    const um_pair_t *p;
    const size_t n = Pmr171Js8Ui_Bar(&p);
    b[0] = 0;
    size_t chars = 0;
    for (size_t i = 0; i < n; i++) {
        sprintf(b + strlen(b), "%s%s %s", i ? ", " : "", p[i].key, p[i].what);
        for (const char *c = p[i].key; *c; c++) chars += (*c & 0xC0) != 0x80;
        for (const char *c = p[i].what; *c; c++) chars += (*c & 0xC0) != 0x80;
    }
    /* the key line's real width: 8.375 px a character, 2 px at least from a key to its action, 4 between items */
    CHECK((double)chars * 8.375 + 2.0 * (double)n + 4.0 * (double)(n - 1) + 4.0 <= 320.0, "the key line is too wide: %s", b);
    return b;
}
/* INFO's text; and a message longer than the line on the air: clipped with its mark, never cut */
static void test_info_and_long(void)
{
    ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = false;
    on_air = 0;
    strcpy(me, "Q9YOU");
    named = "Q2DEF: @ALLCALL HELLO";
    ndec = 1; gen++;
    later();
    CHECK(press(UK_MENU, false, 0) && SEEN("To Q2DEF"), "MENU: the ready answers: '%s'", drawn);
    (void)press(UK_TURN, false, 2);
    later();
    CHECK(SEEN("Q2DEF INFO PMR-171 OPENPMR"), "INFO: '%s'", drawn);
    info = "123456789012345678901234567890";
    (void)press(UK_TURN, false, 1);
    (void)press(UK_TURN, false, -1);
    later();
    CHECK(SEEN("INFO 123456789012345678901234567890|"), "the operator's own: '%s'", drawn);
    info = "";
    (void)press(UK_ENC, true, 0);
    (void)press(UK_ENC, true, 0);
    CHECK(!Pmr171Js8Ui_BarStays(), "back to the decodes");
    pmr171_text_lost = 0;
    on_air = 1; of = 5;
    strcpy(air_text, "Q2DEF THE WEATHER HERE IS SUNNY AND WARM TODAY AND THE ANTENNA IS A DIPOLE UP IN THE TREES");
    later();
    CHECK(SEEN("TX 1/5") && SEEN("Q2DEF THE WEATHER HERE") && SEEN("\u2026") && pmr171_text_lost == 0, "a long text on the air, %u lost: '%s'", pmr171_text_lost, drawn);
    on_air = 0;
    ndec = 0; gen++;
    named = NULL;
    later();
}
/* js8-all-speeds: each row with its speed's letter; a frame's text read once, however often the list around it changes; a
 * station of another speed told so where it is answered */
static void test_speeds(void)
{
    static struct js8_station st;
    ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = false;
    on_air = 0;
    cw = 8;                                  /* near the radio's own width: what is cut here is cut there */
    pmr171_js8_all = 1;
    strcpy(st.mycall, "Q9YOU");
    strcpy(st.act[0].call, "Q2DEF"); st.act[0].snr = -12; st.act[0].last_ms = 5; st.act[0].sub = JS8_TURBO; strcpy(st.act[0].grid, "FN42");
    strcpy(st.act[1].call, "Q1ABC"); st.act[1].last_ms = 9; st.act[1].sub = JS8_NORMAL;
    st.nact = 2;
    stp = &st;
    named = "Q2DEF: @ALLCALL HELLO";
    ndec = 4; gen++;
    for (int i = 0; i < 4; i++) dec[i].sub = (uint8_t)i;
    pmr171_text_lost = 0;
    later();
    CHECK(reads == 4 && SEEN("N|  0    0 Q2") && SEEN("F|  0    0 Q2") && SEEN("T|  0    0 Q2") && SEEN("S|  0    0 Q2") && pmr171_text_lost == 0, "a letter a row, %d read: '%s'", reads, drawn);
    kept = true;                             /* Turbo's next slot: a frame more, the others as they were, one gone */
    dec[2] = dec[3]; dec[3] = (struct js8_rx){ .text = "NEW", .sub = JS8_TURBO };
    gen++;
    later();
    CHECK(reads == 1, "one new frame: %d read", reads);
    ndec = 60;
    for (int i = 0; i < 60; i++) { snprintf(dec[i].text, sizeof dec[i].text, "F%d", i); dec[i].sub = i < 30 ? 0 : 1; }
    gen++;
    later();
    CHECK(reads == 60 && Pmr171Js8Ui_Lines() == 60, "a full list: %d read, %u lines", reads, Pmr171Js8Ui_Lines());
    memmove(dec, dec + 30, 30 * sizeof dec[0]);
    ndec = 30; gen++;
    later();
    CHECK(reads == 0 && Pmr171Js8Ui_Lines() == 30, "half of it left: %d read, %u lines", reads, Pmr171Js8Ui_Lines());
    kept = false;
    /* the row picked is Fast's, Normal is chosen */
    ndec = 1; dec[0].sub = JS8_FAST; gen++;
    later();
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Q2DEF      -12 dB FN42 T|") && SEEN("Q1ABC        0 dB |") && !SEEN("Heard "), "who: '%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Heard Fast, goes Normal|"), "writing: '%s'", drawn);
    (void)press(UK_MENU, false, 0);
    CHECK(SEEN("Heard Fast, goes Normal|") && SEEN("HEARING"), "the ready answers: '%s'", drawn);
    pmr171_text_lost = 0;
    refuse = NULL;
    const int s0 = sends;
    (void)press(UK_ENC, false, 0);
    CHECK(sends == s0 + 1 && !k_msg && !SEEN("?"), "it goes, and nothing is asked: '%s'", k_msg ? k_msg : "-");
    ndec = 1; dec[0].sub = JS8_NORMAL; gen++;
    later();
    (void)press(UK_MENU, false, 0);
    CHECK(!SEEN("Heard "), "heard on the chosen speed: nothing said: '%s'", drawn);
    (void)press(UK_ENC, true, 0);
    (void)press(UK_ENC, true, 0);
    CHECK(pmr171_text_lost == 0, "%u texts cut", pmr171_text_lost);
    pmr171_js8_all = 0;
    ndec = 1; gen++;
    clear(); later();
    CHECK(!SEEN("N|"), "one speed alone: no letter: '%s'", drawn);
    cw = 6; ndec = 0; gen++; named = NULL; stp = NULL; sends = 0; memset(dec, 0, sizeof dec);
    later();
}
/* js8-keypad: a message written on the radio, from the decode picked to its end */
static void test_write(void)
{
    static struct js8_station st;
    strcpy(st.mycall, "Q9YOU");
    strcpy(st.act[0].call, "Q2DEF"); st.act[0].snr = -12; st.act[0].last_ms = 5; strcpy(st.act[0].grid, "FN42");
    strcpy(st.act[1].call, "Q1ABC"); st.act[1].last_ms = 9;
    st.nact = 2;
    stp = &st;
    ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = false;
    ndec = 1; gen++;
    named = "Q2DEF: @ALLCALL HELLO";
    later();
    CHECK(!strcmp(bar_text(), "press write, MENU reply, hold MENU apps") && !Pmr171Js8Ui_BarStays(), "'%s'", bar_text());
    CHECK(!press(UK_TURN, false, 1) && !press(UK_ENC, true, 0) && !press(UK_BAND, false, 0), "the decodes: the other keys keep their jobs");
    CHECK(press(UK_ENC, false, 0) && SEEN("Send it to") && SEEN("Q2DEF      -12 dB FN42") && SEEN("@ALLCALL"), "press: who: '%s'", drawn);
    CHECK(!strcmp(bar_text(), "knob pick, press write, hold MENU back") && Pmr171Js8Ui_BarStays(), "'%s'", bar_text());
    CHECK(press(UK_ENC, false, 0) && SEEN("To Q2DEF") && SEEN("T9 words") && SEEN("Nothing typed yet"), "press: the entry: '%s'", drawn);
    CHECK(!strcmp(bar_text(), "press send, MENU reply, hold MENU back"), "'%s'", bar_text());
    for (const char *d = "4663"; *d; d++) (void)press(UK_NUM, false, *d - '0');
    CHECK(SEEN("[GOOD]_") && SEEN("92 characters left"), "a word: '%s'", drawn);
    later();
    CHECK(SEEN("frame, 15 s, 92 characters left") || SEEN("frames, 30 s, 92 characters left"), "the count: '%s'", drawn);
    /* new decodes while writing: the entry stays on the screen */
    gen++;
    later();
    CHECK(!SEEN("Q2DEF: @ALLCALL") && !SEEN("dB   Hz"), "the entry isn't drawn over: '%s'", drawn);
    /* keyed by another: nothing typed, nothing counted, nothing sent */
    ts.txrx_mode = TRX_MODE_TX;
    (void)press(UK_NUM, false, 4);
    CHECK(k_msg && strstr(k_msg, "Not while sending") && SEEN("[GOOD]_") && sends == 0, "keyed: refused");
    (void)press(UK_ENC, false, 0);
    CHECK(k_msg && strstr(k_msg, "Not while sending") && sends == 0, "keyed: not sent");
    ts.txrx_mode = TRX_MODE_RX;
    /* the glue refuses: said, and the text stays up */
    refuse = "Outside the TX range";
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 1 && k_msg == refuse && SEEN("[GOOD]_") && Pmr171Js8Ui_BarStays(), "refused: '%s', '%s'", k_msg ? k_msg : "-", drawn);
    refuse = NULL;
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 2 && !k_msg && sent_how == JS8R_TEXT && !strcmp(air_text, "Q2DEF GOOD") && SEEN("dB   Hz") && SEEN("Q2DEF: @ALLCALL"), "sent, the decodes back: '%s' '%s'", air_text, drawn);
    on_air = 1; of = 3;
    later();
    CHECK(SEEN("TX 1/3") && SEEN("Q2DEF GOOD") && Pmr171Js8Ui_BarStale() && !strcmp(bar_text(), "MENU stop, PTT stop, left 2 frames") && !Pmr171Js8Ui_BarStale(), "on the air: '%s' '%s'", drawn, bar_text());
    CHECK(press(UK_ENC, false, 0) && k_msg && strstr(k_msg, "Not while sending"), "no writing meanwhile");
    on_air = 2;
    CHECK(Pmr171Js8Ui_BarStale() && !strcmp(bar_text(), "MENU stop, PTT stop, left 1 frame"), "'%s'", bar_text());
    /* stopped: why, and the draft stays; gone out whole: the draft goes */
    on_air = 0; ended_now = 1; end_why = "Stopped by PTT or a key";
    later();
    CHECK(SEEN("Stopped by PTT or a key"), "'%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Draft: GOOD") && !SEEN("Stopped"), "the draft kept: '%s'", drawn);
    (void)press(UK_ENC, false, 0);
    (void)press(UK_ENC, false, 0);
    ended_now = 1; end_why = NULL;
    later();
    CHECK(sends == 3 && SEEN("Sent"), "'%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(!SEEN("Draft"), "the draft gone: '%s'", drawn);
    (void)press(UK_MENU, true, 0);
    CHECK(SEEN("dB   Hz"), "held: the decodes: '%s'", drawn);
    /* sb-mark: the side after the name, drawn again when it changes, and only then */
    sb_mark = "-L"; clear(); (void)Pmr171Js8Ui_Tick(0, 0);
    CHECK(SEEN("JS8-L|Normal|"), "LSB: '%s'", drawn);
    clear(); (void)Pmr171Js8Ui_Tick(0, 0);
    CHECK(!SEEN("JS8"), "not again: '%s'", drawn);
    sb_mark = "-U"; clear(); (void)Pmr171Js8Ui_Tick(0, 0);
    CHECK(SEEN("JS8-U|Normal|"), "USB: '%s'", drawn);
    /* the ready answers, from the row picked */
    (void)press(UK_MENU, false, 0);
    CHECK(SEEN("To Q2DEF") && SEEN("HEARING") && SEEN("CQ TEST {CALL}") && SEEN("(A-CALL text 2: empty)"), "'%s'", drawn);
    CHECK(!strcmp(bar_text(), "press send, MENU write, hold MENU back"), "'%s'", bar_text());
    later();
    CHECK(SEEN("1 frame, 15 s: Q2DEF SNR -12"), "'%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 4 && !strcmp(air_text, "Q2DEF SNR -12"), "'%s'", air_text);
    /* CQ: opened, then sent */
    named = "GOOD MORNING";
    gen++;
    later();
    (void)press(UK_MENU, false, 0);
    CHECK(SEEN("Send it to"), "a row with no callsign: '%s'", drawn);
    later();
    CHECK(SEEN("1 frame, 15 s: CQ CQ CQ FN20"), "'%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 4 && !strcmp(bar_text(), "press send, hold MENU back"), "a CQ opens first");
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 5 && sent_how == JS8R_CQ, "then goes");
    /* no callsign: said, nothing sent */
    me[0] = 0;
    (void)press(UK_ENC, false, 0);
    (void)press(UK_ENC, false, 0);
    (void)press(UK_ENC, false, 0);
    CHECK(sends == 5 && k_msg && strstr(k_msg, "No callsign") && SEEN("No callsign: Settings, FT8 station"), "'%s'", k_msg ? k_msg : "-");
    (void)press(UK_MENU, true, 0);
    (void)press(UK_MENU, true, 0);
    CHECK(!Pmr171Js8Ui_BarStays(), "out");
    stp = NULL;
    ndec = 0; gen++;
    named = NULL;
    later();
}

/* the inbox pane says which message has a part missing or wrong, though no "..." is in its text */
static void test_damaged(void)
{
    static struct js8_station st;
    memset(&st, 0, sizeof st);
    strcpy(st.mycall, "Q9YOU");
    for (int i = 0; i < 2; i++) { strcpy(st.inbox[i].from, i ? "Q1ABC" : "Q2DEF"); strcpy(st.inbox[i].text, "MEET AT NINE"); st.inbox[i].cmd = 9; }
    st.inbox[1].lost = true;
    st.ninbox = 2;
    stp = &st;
    ndec = 0; gen++;
    later();
    CHECK(SEEN("Q1ABC (damaged)|MEET AT NINE|") && SEEN("|Q2DEF|MEET AT NINE|"), "the damaged one is marked: '%s'", drawn);
    stp = NULL;
}

/* js8-keypad-3: whose row it is, the offset, free text with our callsign, HEARING whole, JS8 closed under the editor */
static void test_three(void)
{
    static struct js8_station st;
    memset(&st, 0, sizeof st);
    strcpy(st.act[0].call, "Q2DEF"); st.act[0].last_ms = 9; st.act[0].hz = 1500;
    strcpy(st.act[1].call, "Q1ABC"); st.act[1].last_ms = 8; st.act[1].hz = 2200;
    strcpy(st.act[2].call, "Q3GHI/P"); st.act[2].last_ms = 7; st.act[2].hz = 2300;
    strcpy(st.act[3].call, "Q4JKL/P"); st.act[3].last_ms = 6; st.act[3].hz = 2400;
    st.nact = 4;
    stp = &st;
    strcpy(me, "Q9YOU");
    ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = false;
    ndec = 1; gen++;
    dec[0].hz = 1800;
    named = "THE ANTENNA IS UP";
    from = "Q7NEW";
    later();
    CHECK(press(UK_MENU, false, 0) && SEEN("To Q7NEW") && SEEN("HEARING"), "a later frame's row: its sender's answers: '%s'", drawn);
    later();
    CHECK(SEEN("Q7NEW SNR -17"), "with its report: '%s'", drawn);
    cw = 8;
    (void)press(UK_TURN, false, 1);
    later();
    cw = 6;
    CHECK(SEEN("s: HEARING Q2DEF Q1ABC Q3GHI/P|"), "HEARING: every station it sends: '%s'", drawn);
    (void)press(UK_ENC, true, 0);
    CHECK(SEEN("Q7NEW      -17 dB"), "it has a row: '%s'", drawn);
    /* the offset: clear of 1500 and 1800, shown, set, sent */
    CHECK(SEEN("A/B|") && SEEN("1560 Hz"), "the offset: '%s'", drawn);
    CHECK(press(UK_AB, false, 0) && SEEN("Audio offset") && SEEN("Nobody heard there") && SEEN("goes out at 1560 Hz"), "A/B: '%s'", drawn);
    CHECK(!strcmp(bar_text(), "knob 10 Hz, ◀▶ 50, MENU auto, press back"), "'%s'", bar_text());
    (void)press(UK_TURN, false, -2);
    CHECK(SEEN("1540 Hz") && SEEN("Q2DEF was heard there"), "the knob: '%s'", drawn);
    (void)press(UK_LR, false, 1);
    (void)press(UK_LR, false, 1);
    (void)press(UK_LR, false, 1);
    CHECK(SEEN("1690 Hz") && SEEN("Nobody heard there"), "right: '%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Send it to") && SEEN("1690 Hz"), "back: '%s'", drawn);
    dec[0].hz = 1690;                   /* heard there now: said without a key */
    from = NULL;
    gen++;
    later();
    CHECK(SEEN("1690 Hz"), "drawn again: '%s'", drawn);
    /* free text */
    for (int i = 0; i < 20 && wr.to[0]; i++) (void)press(UK_TURN, false, -1);
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Free text|") && SEEN("DE Q9YOU _"), "our callsign goes in front: '%s'", drawn);
    for (const char *d = "4663"; *d; d++) (void)press(UK_NUM, false, *d - '0');
    CHECK(SEEN("DE Q9YOU [GOOD]_"), "'%s'", drawn);
    const int s0 = sends;
    (void)press(UK_ENC, false, 0);
    CHECK(sends == s0 + 1 && !strcmp(air_text, "DE Q9YOU GOOD") && sent_hz == 1690, "sent '%s' at %u", air_text, sent_hz);
    /* JS8 closed with the editor up: opened again it is on the decodes, the draft kept */
    (void)press(UK_ENC, false, 0);
    (void)press(UK_ENC, false, 0);
    CHECK(Pmr171Js8Ui_BarStays(), "the editor up");
    Pmr171Js8Ui_Closed();
    from = "Q7NEW";
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(!Pmr171Js8Ui_BarStays() && SEEN("dB   Hz"), "the decodes: '%s'", drawn);
    (void)press(UK_ENC, false, 0);
    CHECK(SEEN("Draft: GOOD"), "'%s'", drawn);
    Pmr171Js8Ui_Closed();
    from = NULL;
    stp = NULL;
    ndec = 0; gen++;
    named = NULL;
    later();
}

/* #176 with this image's screen: keyed, a list is drawn a row a pass, the selected row first, then the side column; no
 * row is drawn over a message being written */
static unsigned steps(void) { unsigned n = 0; while (stg_next != STG_NONE && n < 40u) { Pmr171Js8Ui_Step(true); n++; } return n; }
static unsigned lines_seen(void) { unsigned n = 0; for (const char *p = drawn; (p = strstr(p, "LINE ")) != NULL; p++) n++; return n; }
static void test_staged(void)
{
    named = NULL; from = NULL; ndec = 2; gen++; tuning = false;
    later();
    CHECK(lines_seen() == 2 && steps() == 0, "receive: the whole list at once: '%s'", drawn);
    tuning = true; gen++;
    later();
    CHECK(lines_seen() == 0 && !SEEN("Heard"), "keyed: nothing of the list in the tick's own pass: '%s'", drawn);
    clear(); Pmr171Js8Ui_Step(true);
    CHECK(lines_seen() == 1 && !SEEN("Heard"), "one row in the first pass: '%s'", drawn);
    clear();
    CHECK(steps() == ROWS && lines_seen() == 1 && SEEN("Heard"), "the other rows, then the side column: '%s'", drawn);
    clear(); Pmr171Js8Ui_List(1, 0);
    CHECK(lines_seen() == 0, "the knob keyed: staged");
    Pmr171Js8Ui_Step(true);
    CHECK(lines_seen() == 1 && SEEN("LINE 1"), "the row picked comes first: '%s'", drawn);
    /* a message opened with rows still owed */
    Pmr171Js8Ui_List(0, 0);
    gen++; later();
    CHECK(press(UK_MENU, false, 0) && wr.state != JS8C_LIST, "MENU writes");
    clear(); (void)steps();
    CHECK(lines_seen() == 0 && SEEN("Heard"), "no row over the message, the side column still: '%s'", drawn);
    gen++; later(); (void)steps();
    CHECK(lines_seen() == 0 && SEEN("Heard"), "new decodes under it: the side column alone: '%s'", drawn);
    /* closed while keyed: the list comes back a row a pass */
    for (unsigned i = 0; i < 5u && wr.state != JS8C_LIST; i++) (void)press(UK_MENU, true, 0);
    CHECK(wr.state == JS8C_LIST && lines_seen() == 0, "closed keyed: no whole list in the key's pass: %d '%s'", wr.state, drawn);
    (void)steps();
    CHECK(lines_seen() == 2, "then all of it: '%s'", drawn);
    /* a whole draw ends a staged one */
    Pmr171Js8Ui_List(0, 0);
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(steps() == 0, "nothing owed after a whole draw");
    tuning = false; ndec = 0; gen++; later();
}
int main(void)
{
    test_staged();
    test_speeds();
    test_write();
    test_info_and_long();
    wr.ready = 0;
    test_three();
    test_damaged();
    gen = 0;
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(reads == 0 && SEEN("No decodes yet"), "nothing heard");
    ndec = 2; gen = 1;
    clear();
    CHECK(Pmr171Js8Ui_Tick(0, 0) == 2 && reads == 2 && SEEN("LINE 1 OF 1"), "a list in RX: read and drawn");
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(reads == 0 && SEEN("LINE 1 OF 1"), "a redraw reads nothing");

    /* the automatic replies turned off by a trip: said in the hint's place, the list still there */
    auto_stop = "SWR HIGH";
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(SEEN("Auto reply off: SWR HIGH") && SEEN("LINE 1 OF 1"), "why the replies went off: '%s'", drawn);
    auto_stop = NULL;
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(!SEEN("Auto reply off"), "and gone once they are on again");

    /* a list finished in RX, first drawn while keyed or on the way there */
    for (int k = 0; k < 2; k++) {
        gen++;
        ts.txrx_mode = k ? TRX_MODE_TX : TRX_MODE_RX;
        ts.ptt_req = !k;
        clear();
        CHECK(Pmr171Js8Ui_Tick(0, (uint8_t)k) == 2 && reads == 0 && drawn[0] == 0, "keyed: the tick reads nothing and redraws nothing: %d, '%s'", reads, drawn);
        Pmr171Js8Ui_Draw(0, 1);
        CHECK(reads == 0 && SEEN("LINE 1 OF 1") == (k == 0), "keyed: the view opened reads nothing: %d", reads);
        ts.txrx_mode = TRX_MODE_RX;
        ts.ptt_req = false;
        clear();
        char want[24];
        snprintf(want, sizeof want, "LINE 1 OF %u", (unsigned)gen);
        CHECK(Pmr171Js8Ui_Tick(0, 1) == 2 && reads == 2 && SEEN(want), "back in RX: the first tick reads it");
    }

    /* JS8 closed and opened again, keyed with a list never read: no old row, and not "No decodes yet" */
    ndec = 0; gen++;
    (void)Pmr171Js8Ui_Tick(0, 0);
    ndec = 2; gen++;
    ts.txrx_mode = TRX_MODE_TX;
    clear();
    Pmr171Js8Ui_Draw(0, 0);
    CHECK(reads == 0 && !SEEN("LINE") && !SEEN("No decodes yet"), "keyed, nothing read yet: '%s'", drawn);
    ts.txrx_mode = TRX_MODE_RX;
    clear();
    CHECK(Pmr171Js8Ui_Tick(0, 0) == 2 && reads == 2, "then in RX");
    ndec = 0; gen++;
    ts.txrx_mode = TRX_MODE_TX;
    clear();
    CHECK(Pmr171Js8Ui_Tick(0, 0) == 0, "an emptied list");
    Pmr171Js8Ui_Step(true);   /* #176: keyed, a row a pass, the selected one first */
    CHECK(reads == 0 && SEEN("No decodes yet"), "an emptied list clears while keyed: nothing to read");
    printf("test_js8_ui: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
