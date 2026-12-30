/*  panelsim main scene: UHSDR's main screen drawn by the fork's own ui_driver.c,
 *  ui_spectrum.c and LCD layer, built for the H7 with the firmware's compiler and
 *  run under qemu-arm.  The radio's state comes from the fork's own start-up
 *  (TransceiverStateInit, the config defaults); what touches hardware is a stub
 *  (stubs.c, README).  What reaches the panel is recorded in sim.c's format.
 *
 *  sim_main <main|lsb|battery> <stream file> <manifest file>
 *
 *  Licence: GNU GPLv3
 */
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "ui_spectrum.h"
#include "pmr171_chanui_glue.h"
#include "ui_lcd_hy28.h"
#include "radio_management.h"
#include "pmr171_acall_glue.h"
#include "pmr171_rfpath_glue.h"
#include "audio_driver.h"
#include "keys.h"
#include "uikeys.h"
#include "psk.h"   /* sb-mark: PSK125 */
#include "pmr171_modekey_glue.h"   /* decoders-mode: Pmr171ModeKey_Now */
#include "uiapps.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_uiapps_glue.h"
#include "pmr171_chanui_glue.h"
#include "pmr171_uimodes_glue.h"
#include "uimodes.h"
#include "pmr171_font.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_eepromcal_glue.h"   /* pmr171_txcal: the sweep's watts */
#include "pmr171_fwupdate_glue.h"
#include "fwupdate.h"
#include "audio_filter.h"
#include "spi.h"
#include "pmr171_boot_pins.h"
#include "audio_agc.h"
#include "audio_nr.h"
#include "pmr171_vox_glue.h"
#include "host.h"
#include "settings.h"     /* keys-ind: ST_R_TXLOCK */
#include "rxpanel.h"
#include "pmr171_cat_glue.h"
#include "sim_main.h"
#include "mainview.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "rfp_board.h"
#include "expander.h"
#include "pmr171_expander_glue.h"   /* the T scenes' relay-write count (stubs.c) */
#include "tuner.h"
#include "tunestage.h"   /* tune-wire: the tsg scenes, and the Tuner state row's words */
#undef bool   /* meters.h brings stdbool.h's: the fork's own type is an int */
#include "txswitch.h"   /* relays-on-2: the HF key-up's and unkey's group 0 codes */
#include "txrefuse.h"   /* the txnoaudio scene: TXR_NO_CLOCK */

void TransceiverStateInit(void);
extern const OscillatorInterface_t osc_dummy;

/* ---- the recorder, as sim.c's ---- */
enum { REC_BYTE = 0x10, REC_CS_RISE = 0x30, REC_DELAY = 0x40, REC_BACKLIGHT = 0x50, REC_TEXT = 0x60, REC_TEXT_END = 0x61, REC_SCENE = 0x62, REC_BAND = 0x63 };
enum { F_DC = 1, F_CS_HIGH = 2, F_OTHER_SEL_LOW = 4, F_NOT_MODE0 = 8 };

static uint8_t rec[24u << 20];
static size_t rec_len;
void (*sim_spi_tap)(uint8_t b, int dc);   /* the usbkbd run (kbd.c): the panel's bytes go there, none recorded */
int sim_spi_none;                           /* its random runs: nor there */
int sim_kbd_run(const char* what) __attribute__((weak));
static void put(uint8_t tag, uint8_t v)
{
    if (sim_spi_tap) { return; }
    if (rec_len + 2 > sizeof rec) { fprintf(stderr, "record full\n"); host_exit(2); }
    rec[rec_len++] = tag;
    rec[rec_len++] = v;
}
/* a print's box (pmr171_font.c): x, y, w (little-endian 16 bit), h, bg, the text and a 0; s NULL ends it */
const uint16_t* Pmr171Sim_Band(uint16_t* y0, uint16_t* h);   /* sim_lcd.c */
/* a print made while a band is open: before its end, record 0x63 with its first row and row
 * count in the band, then its box's pixels in those rows as drawn into the band, high byte first */
void Pmr171Sim_Text(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const char* s, uint16_t bg)
{
    static uint16_t bx, by, bw, bh;   /* the box of the print being drawn */
    if (s == NULL)
    {
        uint16_t y0, n;
        const uint16_t* band = Pmr171Sim_Band(&y0, &n);
        if (band != NULL)
        {
            const int r0 = by > y0 ? by : y0, r1 = by + bh < y0 + n ? by + bh : y0 + n;
            const int cw = bx < 320 ? (bw < 320 - bx ? bw : 320 - bx) : 0;
            put(REC_BAND, r1 > r0 ? (uint8_t)r0 : 0);
            put(REC_BAND, r1 > r0 ? (uint8_t)(r1 - r0) : 0);
            for (int yy = r0; yy < r1; yy++)
            {
                for (int xx = bx; xx < bx + cw; xx++)
                {
                    const uint16_t p = band[(yy - y0) * 320 + xx];
                    put(REC_BAND, (uint8_t)(p >> 8));
                    put(REC_BAND, (uint8_t)(p & 0xFF));
                }
            }
        }
        put(REC_TEXT_END, 0);
        return;
    }
    bx = x; by = y; bw = w; bh = h;
    const uint8_t hd[8] = { x & 0xFF, x >> 8, (uint8_t)y, w & 0xFF, w >> 8, (uint8_t)h, bg & 0xFF, bg >> 8 };
    for (int i = 0; i < 8; i++) { put(REC_TEXT, hd[i]); }
    for (; *s; s++) { put(REC_TEXT, (uint8_t)*s); }
    put(REC_TEXT, 0);
}
static int level(GPIO_TypeDef* port, uint32_t pin) { return (port->ODR & pin) != 0; }

/* mode-list-hide: the texts printed since record offset from (each print: 8 header bytes, then
 * the text and a 0) hold no row of a mode CW or Digital on Mode hides, and do hold USB (the mode
 * in use) and FM and FT8 (shown modes), so the list was drawn. Records are a tag and a byte, but a
 * delay is a tag and four (tick), so the walk steps by each record's own length */
static void modes_hide_check(size_t from)
{
    static const uint8_t gone[] = { UK_MD_CW, UK_MD_DIGI, UK_MD_RTTY, UK_MD_PSK };
    static const uint8_t want[] = { UK_MD_USB, UK_MD_FM, UK_MD_FT8 };
    unsigned seen_want = 0;
    char t[64];
    int k = 0, n = 0;
    for (size_t i = from; i + 1 < rec_len; i += rec[i] == REC_DELAY ? 5u : 2u)
    {
        if (rec[i] == REC_TEXT_END) { k = 0; n = 0; continue; }
        if (rec[i] != REC_TEXT) continue;
        if (k++ < 8) continue;   /* the box: x, y, w, h, bg */
        const char c = (char)rec[i + 1];
        if (c != 0) { if (n < (int)sizeof t - 1) t[n++] = c; continue; }
        while (n > 0 && t[n - 1] == ' ') n--;   /* a row's name is padded with spaces to the row's width */
        t[n] = 0;
        for (size_t g = 0; g < sizeof gone; g++)
        {
            if (!strcmp(t, uk_mode_name[gone[g]])) { fprintf(stderr, "modeshide: the list shows %s, hidden by its on Mode row\n", t); host_exit(2); }
        }
        for (size_t w = 0; w < sizeof want; w++) { if (!strcmp(t, uk_mode_name[want[w]])) seen_want |= 1u << w; }
        k = 0; n = 0;
    }
    if (seen_want != (1u << sizeof want) - 1u) { fprintf(stderr, "modeshide: USB, FM or FT8 not drawn (seen %#x)\n", seen_want); host_exit(2); }
}

static void gpio_set(GPIO_TypeDef* port, uint32_t pins, int high)
{
    const int cs_was = level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN);
    const int bl_was = level(PMR171_BOOT_LCD_BL_PORT, PMR171_BOOT_LCD_BL_PIN);
    if (high) { port->ODR |= pins; } else { port->ODR &= ~pins; }
    if (!cs_was && level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN)) { put(REC_CS_RISE, 0); }
    if (bl_was != level(PMR171_BOOT_LCD_BL_PORT, PMR171_BOOT_LCD_BL_PIN)) { put(REC_BACKLIGHT, !bl_was); }
}
void GPIO_SetBits(GPIO_TypeDef* port, uint32_t pins) { gpio_set(port, pins, 1); }
void GPIO_ResetBits(GPIO_TypeDef* port, uint32_t pins) { gpio_set(port, pins, 0); }
void GPIO_ToggleBits(GPIO_TypeDef* port, uint32_t pins) { port->ODR ^= pins; }
void HAL_GPIO_WritePin(GPIO_TypeDef* port, uint16_t pin, GPIO_PinState s) { gpio_set(port, pin, s == GPIO_PIN_SET); }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef* port, uint16_t pin) { return level(port, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }
void HAL_GPIO_Init(GPIO_TypeDef* port, GPIO_InitTypeDef* init) { (void)port; (void)init; }

static FILE* man;
static const char* stream_path;
static bool sim_true(void) { return true; }
static int startup_stop;   /* the startup scene: stop at the start-up screen's hold */
static void dump(void);
extern bool sim_sql_shut;   /* stubs.c: the squelch outside FM, or FM's, is shut */
extern int sim_hop;       /* stubs.c: the hfss scenes' hopping state */
void sim_aprs_heard(void);   /* stubs.c: a station the list has not shown */
extern int sim_aprs;      /* stubs.c: the aprs scenes' stations and messages */
extern int sim_gps_fix, sim_gps_compass;   /* stubs.c: the "gps" scene's made-up fix; "gpsnone" none */
extern uint32_t sim_ms;
void HAL_Delay(uint32_t ms)
{
    /* The start-up hold polls the keys every 10 ms until HAL_GetTick passes its time, so a
     * wait moves the sim's clock, and 300 ms of back-to-back short waits is that hold. */
    static uint32_t held;
    held = ms <= 20u ? held + ms : 0u;
    sim_ms += ms;
    if (startup_stop && (ms >= 3000 || held >= 300u))
    {
        fprintf(man, "area title 0 0 320 40 100\n");
        dump();
        exit(0);
    }
    put(REC_DELAY, ms & 0xFF);
    rec[rec_len - 1] = REC_DELAY;   /* tag then four bytes, as sim.c */
    rec_len--;
    for (int i = 0; i < 4; i++) { rec[rec_len++] = (ms >> (8 * i)) & 0xFF; }
}

SPI_HandleTypeDef hspi2;
SRAM_HandleTypeDef hsram1;
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef* h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef* h, uint8_t* tx, uint16_t n)
{
    (void)h; (void)tx; (void)n;
    fprintf(stderr, "SPI DMA used\n");
    host_exit(2);
}
HAL_StatusTypeDef HAL_SRAM_DeInit(SRAM_HandleTypeDef* h) { (void)h; return HAL_OK; }
void MX_FMC_Init(void) { fprintf(stderr, "parallel bus started\n"); host_exit(2); }

static void spi_byte(uint8_t b)
{
    if (sim_spi_tap) { sim_spi_tap(b, level(PMR171_BOOT_LCD_DC_PORT, PMR171_BOOT_LCD_DC_PIN)); return; }
    uint8_t f = 0;
    if (level(PMR171_BOOT_LCD_DC_PORT, PMR171_BOOT_LCD_DC_PIN)) { f |= F_DC; }
    if (level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN)) { f |= F_CS_HIGH; }
    if (!level(PMR171_BOOT_BK4819_SEL_PORT, PMR171_BOOT_BK4819_SEL_PIN) ||
        !level(PMR171_BOOT_FLASH_SEL_PORT, PMR171_BOOT_FLASH_SEL_PIN) ||
        !level(PMR171_BOOT_SPI2_DEV4_SEL_PORT, PMR171_BOOT_SPI2_DEV4_SEL_PIN) ||
        !level(PMR171_BOOT_TOUCH_SEL_PORT, PMR171_BOOT_TOUCH_SEL_PIN)) { f |= F_OTHER_SEL_LOW; }
    if (hspi2.Init.CLKPolarity != SPI_POLARITY_LOW || hspi2.Init.CLKPhase != SPI_PHASE_1EDGE) { f |= F_NOT_MODE0; }
    put(REC_BYTE | f, b);
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef* h, uint8_t* tx, uint8_t* rx, uint16_t n, uint32_t timeout)
{
    (void)timeout;
    if (h != &hspi2) { fprintf(stderr, "not SPI2\n"); host_exit(2); }
    if (sim_spi_none) { memset(rx, 0, n); return HAL_OK; }
    for (uint16_t i = 0; i < n; i++) { spi_byte(tx[i]); rx[i] = 0; }
    return HAL_OK;
}

/* ---- the synthetic band: a few carriers over noise, as I/Q into the scope's ring buffer ---- */
static uint32_t lcg = 12345;
static float noise(void) { lcg = lcg * 1664525u + 1013904223u; return ((float)(lcg >> 8) / 16777216.0f - 0.5f); }

static int strong;   /* the strong scene: the carrier near the centre at full level */
static void feed_spectrum(uint32_t frame)
{
    /* carriers as fractions of the I/Q rate; one fades in and out to vary the waterfall */
    static const float freq[] = { -0.31f, -0.12f, 0.05f, 0.18f, 0.37f };
    static const float amp[]  = { 0.02f, 0.2f, 0.06f, 0.5f, 0.01f };
    for (uint32_t i = 0; i + 1 < sd.fft_iq_len; i += 2)
    {
        const float t = (float)(frame * sd.fft_iq_len + i) / 2.0f;
        float re = 0.002f * noise(), im = 0.002f * noise();
        for (int c = 0; c < 5; c++)
        {
            float a = amp[c];
            if (c == 2) { a *= strong ? 4.0f : (frame / 4) & 1 ? 1.0f : 0.1f; }
            re += a * cosf(2.0f * (float)M_PI * freq[c] * t);
            im += a * sinf(2.0f * (float)M_PI * freq[c] * t);
        }
        /* the audio driver hands the scope codec counts (16-bit full scale 32768) */
        sd.FFT_RingBuffer[i] = 16384.0f * im;
        sd.FFT_RingBuffer[i + 1] = 16384.0f * re;
    }
    sd.samp_ptr = 0;
}

static void region(const char* name, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    fprintf(man, "region %s %lu %lu %lu %lu\n", name, x, y, w, h);
}
static void area(const char* name, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t min)
{
    fprintf(man, "area %s %lu %lu %lu %lu %lu\n", name, x, y, w, h, min);
}

enum { FEED = 25 };
extern uint32_t sim_ms;
extern uint8_t sim_link_bits[2];
extern uint8_t pmr171_ft8_mode;
extern uint32_t sim_utc_ms;
extern int sim_wspr_tx;     /* scene.c: the beacon of wsprpan, wsprno, wsprtx and wsproff, 1 to 4 */
extern int sim_wspr_slot;   /* scene.c: 0 the one slot of wspr; 1, 2 the two of wsprfull */
#define SETWALK_PARTS 10u   /* fix-338-2: setwalk1 to setwalk10, the settings walk's rows in parts of at most 18.0 of the record's 24 MB (MiB), measured (check.py reads this line) */
static const char* const UI_SCENES[] = { "setout", "wlpage", "wlpageeu", "wlpageend", "wlmarine", "wlunsure", "wldata", "wllong", "wlchan", "wllongch", "wlmenu", "wlcopy", "wlthere", "wlfull", "wllistcopy", "wlscan", "setsysold", "setsysoldd", "vswrup", "vswrstep", "vswrtrip", "vswrnone", "txnoaudio", "alspur", "alpanel0", "alpanel1", "alpanel2", "alpanel3", "allinked0", "allinked1", "allinked2", "allinked3", "alfu0", "alfu1", "alfu2", "alfu3", "allist0", "allist1", "allist2", "alset0", "alset1", "alset2", "alset3", "alft80", "alft81", "alft82", "alft83", "alheld", "alheldgone", "alself", "almain1", "almain2", "almain3", "alfulist", "alfulistref", "chanlist", "chandial", "chanclose", "chandialsave", "pickft8", "pickwspr60", "ft8side", "ft8side144", "apps", "set", "setgroups", "setpage", "setedit", "settext", "setdisp", "setsound", "setfm", "setbeacon", "setkoch", "setcoil", "setclip", "txmeter", "links", "vswr", "vswr2m", "vswrdone", "vswrbad", "vswrlive", "linked", "text", "ft8", "js8", "js8tx", "js8auto", "js8sel", "js8off", "js8to", "js8cq", "js8edit", "js8ready", "js8refuse", "js8wait", "js8air", "js8stop", "js8free", "js8hz", "js8wrong", "wspr", "wsprfull", "wsprpan", "wsprno", "wsprtx", "wsproff", "modes", "modesdigi", "modeshide", "digipage", "digimain", "declist", "decrtty", "decpsk", "decam", "keys", "keysentry", "keysmake", "about", "aboutend", "gps", "gpsnone", "hfssoff", "hfss", "hfssnosync", "hfsschan", "setchlev", "sethopch", "radio", "radiopre", "acall", "acallrun", "acallhell", "music", "gpsrun", "hfssrun", "aprsrun", "musicrun", "keyer", "wsprexit", "wsprback", "ft8exit", "js8exit", "textexit", "wsprapps", "ft8apps", "js8apps", "fulink", "fulinkref", "fulinkout", "fumain", "fuapps", "fuappsref", "fuappsout", "furow", "sulink", "sulinkref", "sulinkout", "sulinkstock", "sulinkstockref", "sulinkstockerase", "sulinkstockfile", "sulinkstockgo", "fulinkkey", "sulinkkey", "promptmenu", "promptapps", "promptnone", "tiletext", "aprsnone", "aprs", "aprsdetail", "aprsmsgs", "modelask", "modelno", "modelyes", "modelown", "modelrx", "modelnone", "setsys", "setsysimp", "rxmark", "txmark", "txread", "txreadsplit", "txback", "rxback", "aboutpick", "aboutscroll", "gpscompass", "papanel", "papanelend", "menudir", "bandtip", "bandfirst", "bandlist", "keepdial", "chanclear", "chanhint", "chansave", "chanscan", "chanout", "palow", "pafloor", "pafloortx", "pafloorend", "wattpa", "wattlow", "wattmax", "wattmain", "wattnear", "wattnearp", "wattstep", "cwstored", "txoffnote", "mutenote", "bothnote",
                                           "rsopen", "rsrow", "rsask", "rsask2", "rsask3", "rsask4", "rsask5", "rsno", "rsyes", "rsout", "rsnote", "rstxoff",
                                           "rsleft", "rslong", "rsenc", "rslink", "rsrestore" };
extern uint16_t pmr171_text_lost;   /* pmr171_font.c */
/* The SWR sweep's scenes: the engine ticked here with made-up readings, never through the glue's
 * Start and Tick, which key the tune carrier; these scenes only fill the state the view draws. */
static txp_result_t sim_sw_check(void* ctx, uint32_t hz) { (void)ctx; (void)hz; return TXP_OK; }
/* the SET help's wrap as the glue does it (um_wrap, 308 px of the 14 px font) */
static int help_w(const char* t, size_t n, void* ctx)
{
    char b[48];
    (void)ctx;
    snprintf(b, sizeof b, "%.*s", (int)n, t);
    return Pmr171Font_Width(b, P171_FONT_14);
}

/* "set": every setting's label fits 180 px of the 16 px font and its help, for stored values -1 to 40,
 * 3 lines of 308 px; then Display and Scan open and the knob walks their rows, so those
 * rows and helps are drawn (3 Dec 2026: the old wrap hung when its cut fell on a space) */
static void steps(int n);
/* "set" also writes each moved row through the setter the page and the link use (settings-move-review
 * finding 1): the value reads back, and UHSDR's side effect happens, counted by the stubs (stubs.c) */
extern int16_t pmr171_eq_tx[3];
extern int sim_n_hop, sim_n_keys, sim_hop_refuse;   /* settings-g7-10: stubs.c */
extern uint32_t pmr171_hop_start;
extern int sim_n_txcomp, sim_n_beep, sim_n_beep_prep, sim_n_lineout, sim_n_chain, sim_n_micmode, sim_n_encdisp, sim_n_agc, sim_n_edges, sim_n_edges_cw;
uint8_t pmr171_fan_temp = 45, pmr171_fan_auto = 1;   /* settings-g89: the lights glue is not in the sim; its two fan settings (pmr171_lights_glue.c) */
static void sw_fail(unsigned row, const char *what) { fprintf(stderr, "set: row %u: %s\n", row, what); host_exit(2); }
static void set_write_check(void)
{
    static const uint8_t moved[] = { ST_R_KEYLED, ST_R_LEDLVL, ST_R_DBM, ST_R_SPEC_SPEED, ST_R_WF_SPEED, ST_R_WF_COLOURS,
        ST_R_BEEP_HZ, ST_R_VOL_MAX, ST_R_HVOL, ST_R_LINEOUT, ST_R_BASS, ST_R_TREBLE, ST_R_EQ500, ST_R_EQ1K, ST_R_EQ2K,
        ST_R_BT_VOL, ST_R_BT_MIC, ST_R_BT_MUSIC, ST_R_TOT, ST_R_TUNE_PWR, ST_R_MIC_SRC, ST_R_MIC_GAIN, ST_R_LINE_GAIN,
        ST_R_TX_COMP, ST_R_TX_BASS, ST_R_TX_TREBLE, ST_R_TX_EQ500, ST_R_TX_EQ1K, ST_R_TX_EQ2K, ST_R_VOX, ST_R_VOX_LEVEL,
        ST_R_AGC, ST_R_AGC_THRESH, ST_R_NB, ST_R_NB_TIME, ST_R_NR, ST_R_NR_TYPE, ST_R_LMS_GAIN, ST_R_NOTCH_W,
        ST_R_EDGE_SSB_LO, ST_R_EDGE_SSB_HI, ST_R_EDGE_CW_LO, ST_R_EDGE_CW_HI, ST_R_BAND_PULL, ST_R_CHAN_LEVELS, ST_R_OOB_KEEP, ST_R_RX_MODEL,
        ST_R_CW_SPEED, ST_R_CW_KEYER_MODE, ST_R_CW_WEIGHT, ST_R_CW_PITCH, ST_R_CW_ST_GAIN, ST_R_CW_PADDLE_REV, ST_R_CW_DELAY,
        ST_R_CW_DECODER, ST_R_FM_SQL, ST_R_FM_DEV, ST_R_FM_TONE_TX, ST_R_FM_TONE_RX, ST_R_FM_BURST, ST_R_FM_BURST_T,
        ST_R_CW_THRESH, ST_R_FT8, ST_R_FT8_WD, ST_R_OLIVIA_PAIR, ST_R_OLIVIA_CENTRE, ST_R_DECODER, ST_R_WEFAX_LPM, ST_R_WEFAX_IOC,   /* settings-move-7: the value alone, no side effect */
        ST_R_CW_PRACTICE,
        ST_R_USB_SDR, ST_R_RS232, ST_R_PTT_RTS, ST_R_FAN_TEMP, ST_R_FAN_AUTO, ST_R_TUNER_ON, ST_R_TUNER_AUTO, ST_R_TUNER_ACCEPT,
        ST_R_TUNE_HOLD, ST_R_TUNER_SEARCH, ST_R_TUNER_TIME, ST_R_TUNER_STEPS, ST_R_LOWV_ON, ST_R_LOWV_AT,
        ST_R_GPS, ST_R_GPS_CLOCK, ST_R_GPS_GRID, ST_R_GPS_OUT, ST_R_APRS_INT, ST_R_APRS_SSID, ST_R_APRS_PATH, ST_R_APRS_SYM, ST_R_KISS, ST_R_USB_CONTROL,
        ST_R_CRYPT, ST_R_CRYPT_SLOT, ST_R_CRYPT_RX, ST_R_OWN_ID, ST_R_TARGET_ID, ST_R_HOP_ON, ST_R_HOP_SET, ST_R_HOP_START, ST_R_HOP_END,
        ST_R_HOP_STEP, ST_R_HOP_FIRST, ST_R_HOP_LAST, ST_R_HOP_RATE, ST_R_HOP_PATTERN, ST_R_HOP_TIME, ST_R_HOP_HOLD };   /* settings-g7-10: group 7, the value alone */   /* settings-g89: the value alone, read where it is used */   /* settings-move-8: FreeDV through its panel's setter */
    for (unsigned k = 0; k < sizeof moved; k++)
    {
        const unsigned r = moved[k];
        const int32_t was = Pmr171UiApps_RowGet(r);
        const int chain = sim_n_chain, prep = sim_n_beep_prep, beep = sim_n_beep, lo = sim_n_lineout, tc = sim_n_txcomp, agc = sim_n_agc, edg = sim_n_edges;
        for (int e = 0; e < 2; e++)
        {
            const int32_t v = e ? st_table[r].lo : st_table[r].hi;
            if (Pmr171UiApps_RowSetLink(r, v) != 0) sw_fail(r, "the write was refused");
            if (Pmr171UiApps_RowGet(r) != v) sw_fail(r, "the value does not read back");
        }
        const int txeq = r >= ST_R_TX_COMP && r <= ST_R_TX_EQ2K, eq = (r >= ST_R_BASS && r <= ST_R_EQ2K) || txeq || r == ST_R_NOTCH_W;
        if (sim_n_chain - chain != (eq ? 2 : 0)) sw_fail(r, "AudioDriver_SetProcessingChain: not once a write");
        if (sim_n_txcomp - tc != (txeq ? 2 : 0)) sw_fail(r, "AudioManagement_CalcTxCompLevel: not once a write");
        if (sim_n_beep_prep - prep != (r == ST_R_BEEP_HZ ? 2 : 0) || sim_n_beep - beep != (r == ST_R_BEEP_HZ ? 2 : 0))
            sw_fail(r, "the beep: not prepared and sounded once a write");
        /* dead-settings: HVOL drives codec register 3 through Codec_VolumeLineOut, at once like LINEOUT */
        if (sim_n_lineout - lo != (r == ST_R_LINEOUT || r == ST_R_HVOL ? 2 : 0)) sw_fail(r, "Codec_VolumeLineOut: not once a write");
        if (sim_n_agc - agc != (r == ST_R_AGC || r == ST_R_AGC_THRESH ? 2 : 0)) sw_fail(r, "AudioDriver_AgcWdsp_Set: not once a write");
        if (sim_n_edges - edg != ((r >= ST_R_EDGE_SSB_LO && r <= ST_R_EDGE_CW_HI) || (r == ST_R_CW_PITCH && ts.dmod_mode == DEMOD_CW) ? 2 : 0)) sw_fail(r, "Pmr171Afx_SetEdges: not once a write");
        Pmr171UiApps_RowSet(r, was);
    }
    /* settings-move-5: the edges' CW argument follows the mode, once in USB and once in CW; band pull writes its own variable */
    const uint8_t dm_e = ts.dmod_mode;
    for (int m = 0; m < 2; m++) {
        ts.dmod_mode = m ? DEMOD_CW : DEMOD_USB;
        const int n = sim_n_edges, cw = sim_n_edges_cw;
        Pmr171UiApps_RowSet(ST_R_EDGE_CW_LO, Pmr171UiApps_RowGet(ST_R_EDGE_CW_LO));
        if (sim_n_edges - n != 1 || sim_n_edges_cw - cw != m) sw_fail(ST_R_EDGE_CW_LO, "SetEdges' CW argument does not follow the mode");
    }
    /* settings-move-5: group 5's CW rows, their side effects in CW alone, as UHSDR's menu */
    extern int sim_n_cwspeed, sim_n_dds, sim_n_cwdec, sim_n_lo;
    static const uint8_t cwr[] = { ST_R_CW_SPEED, ST_R_CW_KEYER_MODE, ST_R_CW_WEIGHT, ST_R_CW_PITCH, ST_R_CW_ST_GAIN, ST_R_CW_PADDLE_REV, ST_R_CW_DELAY };
    for (int m = 0; m < 2; m++) {
        ts.dmod_mode = m ? DEMOD_CW : DEMOD_USB;
        for (unsigned k = 0; k < sizeof cwr; k++) {
            const unsigned r = cwr[k]; const int32_t was = Pmr171UiApps_RowGet(r);
            const int sp = sim_n_cwspeed, ed = sim_n_encdisp, dd = sim_n_dds, dc = sim_n_cwdec, lof = sim_n_lo, spd = r == ST_R_CW_SPEED || r == ST_R_CW_WEIGHT;
            Pmr171UiApps_RowSet(r, was == st_table[r].lo ? st_table[r].hi : st_table[r].lo);
            if (sim_n_cwspeed - sp != (m && spd)) sw_fail(r, "CwGen_SetSpeed: not once a write in CW alone");
            if (sim_n_encdisp - ed != (m && (spd || r == ST_R_CW_ST_GAIN))) sw_fail(r, "the encoder display: not once a write in CW alone");
            if (sim_n_dds - dd != (m && r == ST_R_CW_PITCH) || sim_n_cwdec - dc != (m && r == ST_R_CW_PITCH))
                sw_fail(r, "the sidetone and the decoder's filter: not set once a write in CW alone");
            if (sim_n_lo - lof != (m && r == ST_R_CW_PITCH)) sw_fail(r, "the LO and display: not updated once a write in CW alone");
            Pmr171UiApps_RowSet(r, was);
        }
    }
    {   /* settings-g7-10: the key slot and each hop row restart the hop on a change alone, the slot reloading the keys first, as UHSDR's cases */
        static const uint8_t hr[] = { ST_R_CRYPT_SLOT, ST_R_HOP_ON, ST_R_HOP_SET, ST_R_HOP_START, ST_R_HOP_END, ST_R_HOP_STEP, ST_R_HOP_FIRST,
            ST_R_HOP_LAST, ST_R_HOP_RATE, ST_R_HOP_PATTERN, ST_R_HOP_TIME, ST_R_HOP_HOLD };
        for (unsigned k = 0; k < sizeof hr; k++) {
            const unsigned r = hr[k]; const int32_t was = Pmr171UiApps_RowGet(r);
            (void)Pmr171UiApps_RowSetLink(r, st_table[r].lo);
            const int h = sim_n_hop, ks = sim_n_keys;
            (void)Pmr171UiApps_RowSetLink(r, st_table[r].hi);
            if (sim_n_hop - h != 1 || sim_n_keys - ks != (r == ST_R_CRYPT_SLOT)) sw_fail(r, "the hop: not restarted once a change");
            (void)Pmr171UiApps_RowSetLink(r, st_table[r].hi);
            if (sim_n_hop - h != 1 || sim_n_keys - ks != (r == ST_R_CRYPT_SLOT)) sw_fail(r, "the hop: restarted with no change");
            (void)Pmr171UiApps_RowSetLink(r, was);
        }
        static const uint8_t pr[] = { ST_R_CRYPT, ST_R_CRYPT_RX, ST_R_OWN_ID, ST_R_TARGET_ID };
        for (unsigned k = 0; k < sizeof pr; k++) {
            const unsigned r = pr[k]; const int32_t was = Pmr171UiApps_RowGet(r); const int h = sim_n_hop, ks = sim_n_keys;
            (void)Pmr171UiApps_RowSetLink(r, st_table[r].lo); (void)Pmr171UiApps_RowSetLink(r, st_table[r].hi);
            if (sim_n_hop != h || sim_n_keys != ks) sw_fail(r, "a crypt row: the hop restarted or the keys reloaded");
            (void)Pmr171UiApps_RowSetLink(r, was);
        }
        const int32_t on = Pmr171UiApps_RowGet(ST_R_HOP_ON);
        (void)Pmr171UiApps_RowSetLink(ST_R_HOP_ON, 0);
        sim_hop_refuse = 1;   /* the hop glue refuses the start: the row stays off and says why */
        if (Pmr171UiApps_RowSetLink(ST_R_HOP_ON, 1) == 0 || Pmr171UiApps_RowGet(ST_R_HOP_ON) != 0) sw_fail(ST_R_HOP_ON, "a refused hop: not refused");
        sim_hop_refuse = 0;
        (void)Pmr171UiApps_RowSetLink(ST_R_HOP_ON, on);
        const int32_t rate = Pmr171UiApps_RowGet(ST_R_HOP_RATE), st = Pmr171UiApps_RowGet(ST_R_HOP_START);
        if (Pmr171UiApps_RowSetLink(ST_R_HOP_RATE, 3) != 0 || Pmr171UiApps_RowGet(ST_R_HOP_RATE) != 2) sw_fail(ST_R_HOP_RATE, "a rate the glue lacks: not taken as the one below");
        if (Pmr171UiApps_RowSetLink(ST_R_HOP_START, 145000) != 0 || pmr171_hop_start != 145000000u) sw_fail(ST_R_HOP_START, "kHz not stored as Hz");
        (void)Pmr171UiApps_RowSetLink(ST_R_HOP_RATE, rate); (void)Pmr171UiApps_RowSetLink(ST_R_HOP_START, st);
    }
    {   /* settings-time: the Time rows set the RTC on a change alone, the other fields kept, as UHSDR's RTC Hour, Min, Seconds; shown by hand alone */
        extern RTC_TimeTypeDef sim_rtc; extern int sim_n_rtcset;
        static const uint8_t tr[] = { ST_R_TIME_H, ST_R_TIME_M, ST_R_TIME_S };
        const int32_t clk = Pmr171UiApps_RowGet(ST_R_CLOCK);
        sim_rtc.Hours = 12; sim_rtc.Minutes = 34; sim_rtc.Seconds = 56; sim_n_rtcset = 1;
        for (unsigned k = 0; k < sizeof tr; k++) {
            const unsigned r = tr[k]; const int n = sim_n_rtcset;
            const RTC_TimeTypeDef was = sim_rtc;
            Pmr171UiApps_RowSet(r, Pmr171UiApps_RowGet(r));
            if (sim_n_rtcset != n) sw_fail(r, "the RTC: set with no change");
            Pmr171UiApps_RowSet(r, st_table[r].hi);
            if (sim_n_rtcset - n != 1 || Pmr171UiApps_RowGet(r) != st_table[r].hi) sw_fail(r, "the RTC: not set once a change");
            if (sim_rtc.DayLightSaving != RTC_DAYLIGHTSAVING_NONE || sim_rtc.StoreOperation != RTC_STOREOPERATION_SET) sw_fail(r, "the RTC: daylight saving or store operation not as UHSDR's");
            if ((r != ST_R_TIME_H && sim_rtc.Hours != was.Hours) || (r != ST_R_TIME_M && sim_rtc.Minutes != was.Minutes) || (r != ST_R_TIME_S && sim_rtc.Seconds != was.Seconds))
                sw_fail(r, "the RTC: another field changed");
        }
        for (int32_t c = 0; c < 3; c++) {
            Pmr171UiApps_RowSet(ST_R_CLOCK, c);
            if (st_shown(ST_R_TIME_H) != (c == 2) || !st_shown(ST_R_TZ)) sw_fail(ST_R_TIME_H, "the Time rows: not shown by hand alone");
        }
        Pmr171UiApps_RowSet(ST_R_CLOCK, clk); sim_n_rtcset = 0;
    }
    {   /* settings-g89: a TX row of groups 8 and 9 is refused while transmitting, its value kept */
        static const uint8_t txr[] = { ST_R_PTT_RTS, ST_R_TUNER_ON, ST_R_TUNER_AUTO, ST_R_TUNER_ACCEPT, ST_R_TUNE_HOLD, ST_R_TUNER_SEARCH, ST_R_TUNER_TIME, ST_R_TUNER_STEPS };
        const uint8_t m0 = ts.txrx_mode;
        for (unsigned k = 0; k < sizeof txr; k++) {
            const unsigned r = txr[k]; const int32_t was = Pmr171UiApps_RowGet(r);
            ts.txrx_mode = TRX_MODE_TX;
            const int rc = Pmr171UiApps_RowSetLink(r, was == st_table[r].lo ? st_table[r].hi : st_table[r].lo);
            ts.txrx_mode = m0;
            if (rc == 0 || Pmr171UiApps_RowGet(r) != was) sw_fail(r, "a TX row: written while transmitting");
        }
    }
    {   /* menu-out-fix-5: each bit-field row and each half of a pair changes only its own bits */
        static const unsigned grp[][8] = { { ST_R_AM_ON, ST_R_CW_ON, ST_R_DIGI_ON, 0 },
                                           { ST_R_CWD_NOISE, ST_R_CWD_SPIKE, ST_R_CWD_3G, ST_R_CWD_SNAP, ST_R_CWD_LED, 0 },
                                           { ST_R_SM_ATTACK, ST_R_SM_DECAY, 0 },
                                           /* menu-out-fix-7: FLAGS1's rows, then FLAGS2's (the key beep follows its volume, so not here) */
                                           { ST_R_TXUI_SW, ST_R_SSB_TXF, ST_R_AM_TXF, ST_R_MUTE_LO_TX, ST_R_DYN_TUNE, ST_R_SAM_ON, ST_R_CAT_SANDBOX, 0 },
                                           { ST_R_FM_MODE_ON, ST_R_OOB_KEEP, ST_R_FM_DEV, 0 } };
        for (unsigned g = 0; g < sizeof grp / sizeof grp[0]; g++) {
            int32_t v0[8] = { 0 };
            for (unsigned j = 0; j < 8 && grp[g][j]; j++) v0[j] = Pmr171UiApps_RowGet(grp[g][j]);
            for (unsigned i = 0; i < 8 && grp[g][i]; i++) {
                const unsigned r = grp[g][i];
                const int32_t nv = v0[i] == st_table[r].hi ? st_table[r].lo : st_table[r].hi;
                Pmr171UiApps_RowSet(r, nv);
                for (unsigned j = 0; j < 8 && grp[g][j]; j++)
                    if (Pmr171UiApps_RowGet(grp[g][j]) != (j == i ? nv : v0[j])) sw_fail(r, "a bit-field row changed another row's bits");
                Pmr171UiApps_RowSet(r, v0[i]);
            }
        }
    }
    {   /* settings-g89: LOW_POWER_CONFIG's two rows each change their own bits; the tuner rows never start a tune */
        extern int Pmr171Tuner_Busy(void);
        const uint8_t c0 = ts.low_power_config;
        ts.low_power_config = 0;
        Pmr171UiApps_RowSet(ST_R_LOWV_AT, 156); Pmr171UiApps_RowSet(ST_R_LOWV_ON, 1);
        if (ts.low_power_config != (LOW_POWER_ENABLE | 126u)) sw_fail(ST_R_LOWV_ON, "low voltage: not the enable bit and the threshold's");
        Pmr171UiApps_RowSet(ST_R_LOWV_AT, 30);
        if (ts.low_power_config != LOW_POWER_ENABLE) sw_fail(ST_R_LOWV_AT, "low voltage: the threshold changed the enable bit");
        Pmr171UiApps_RowSet(ST_R_LOWV_AT, 118); Pmr171UiApps_RowSet(ST_R_LOWV_ON, 0);
        if (ts.low_power_config != 88u) sw_fail(ST_R_LOWV_ON, "low voltage: the enable changed the threshold");
        ts.low_power_config = c0;
        for (unsigned r = ST_R_TUNER_ON; r <= ST_R_TUNER_STEPS; r++) {
            const int32_t was = Pmr171UiApps_RowGet(r);
            Pmr171UiApps_RowSet(r, st_table[r].hi);
            if (Pmr171Tuner_Busy()) sw_fail(r, "a tuner row started a tune");
            Pmr171UiApps_RowSet(r, was);
        }
    }
    /* settings-move-6: the CW decoder (the display again in CW alone, the red LED off) and FM's rows, as UHSDR's menu */
    extern int sim_n_demoddisp, sim_n_redled, sim_n_subgen, sim_n_subdet, sim_n_burst, sim_n_fmdev;
    static const uint8_t fmr[] = { ST_R_CW_DECODER, ST_R_FM_SQL, ST_R_FM_DEV, ST_R_FM_TONE_TX, ST_R_FM_TONE_RX, ST_R_FM_BURST };
    {   /* settings-move-7, the part 6 review: the burst clears tone_burst_active; each CTCSS row loads its own tone */
        extern float sim_subgen_hz, sim_subdet_hz;
        const int32_t b0 = Pmr171UiApps_RowGet(ST_R_FM_BURST), g0 = Pmr171UiApps_RowGet(ST_R_FM_TONE_TX), d0 = Pmr171UiApps_RowGet(ST_R_FM_TONE_RX);
        sim_subgen_hz = sim_subdet_hz = -1.0f;   /* the part 7 review: a tone left from before can't pass the check */
        ads.fm_conf.tone_burst_active = 1;
        Pmr171UiApps_RowSet(ST_R_FM_BURST, b0 ? 0 : 1);
        if (ads.fm_conf.tone_burst_active != 0) sw_fail(ST_R_FM_BURST, "the tone burst: tone_burst_active not cleared");
        Pmr171UiApps_RowSet(ST_R_FM_TONE_TX, 1);
        Pmr171UiApps_RowSet(ST_R_FM_TONE_RX, 13);
        if (fabsf(sim_subgen_hz - 67.0f) > 0.05f) sw_fail(ST_R_FM_TONE_TX, "the CTCSS tone: not choice 1's 67.0 Hz");
        if (fabsf(sim_subdet_hz - 100.0f) > 0.05f) sw_fail(ST_R_FM_TONE_RX, "the CTCSS tone: not choice 13's 100.0 Hz");
        Pmr171UiApps_RowSet(ST_R_FM_TONE_RX, 56);   /* "no tone": 0 Hz, which receive takes as detection off (audio_driver.c, tone_det_enabled) */
        if (st_table[ST_R_FM_TONE_RX].hi != 56 || sim_subdet_hz != 0.0f) sw_fail(ST_R_FM_TONE_RX, "the CTCSS tone: \"no tone\" not off in receive");
        if (UiDriver_FmToneSquelchOn()) sw_fail(ST_R_FM_TONE_RX, "the CTCSS tone: \"no tone\" leaves tone squelch on (ui_driver.c)");   /* settings-finish */
        Pmr171UiApps_RowSet(ST_R_FM_TONE_RX, 13);
        if (!UiDriver_FmToneSquelchOn()) sw_fail(ST_R_FM_TONE_RX, "the CTCSS tone: choice 13 doesn't turn tone squelch on");
        Pmr171UiApps_RowSet(ST_R_FM_BURST, b0); Pmr171UiApps_RowSet(ST_R_FM_TONE_TX, g0); Pmr171UiApps_RowSet(ST_R_FM_TONE_RX, d0);
    }
    for (int m = 0; m < 2; m++) {
        ts.dmod_mode = m ? DEMOD_CW : DEMOD_FM;
        for (unsigned k = 0; k < sizeof fmr; k++) {
            const unsigned r = fmr[k]; const int32_t was = Pmr171UiApps_RowGet(r);
            const int dd6 = sim_n_demoddisp, rl = sim_n_redled, sg = sim_n_subgen, sd = sim_n_subdet, bu = sim_n_burst, fd = sim_n_fmdev;
            Pmr171UiApps_RowSet(r, was == st_table[r].lo ? st_table[r].hi : st_table[r].lo);
            if (sim_n_demoddisp - dd6 != (m && r == ST_R_CW_DECODER) || (sim_n_redled - rl > 0) != (r == ST_R_CW_DECODER))
                sw_fail(r, "the CW decoder: the display not again in CW alone, or the red LED not turned off");
            if (sim_n_subgen - sg != (r == ST_R_FM_TONE_TX) || sim_n_subdet - sd != (r == ST_R_FM_TONE_RX))
                sw_fail(r, "the CTCSS tone: not loaded once a write");
            if (sim_n_burst - bu != (r == ST_R_FM_BURST)) sw_fail(r, "the tone burst: not loaded once a write");
            if (sim_n_fmdev - fd != (r == ST_R_FM_DEV)) sw_fail(r, "the deviation: not set once a write");
            Pmr171UiApps_RowSet(r, was);
        }
    }
    ts.dmod_mode = dm_e;
    const uint8_t bp = pmr171_band_pull;
    Pmr171UiApps_RowSet(ST_R_BAND_PULL, 1);
    if (pmr171_band_pull != 1) sw_fail(ST_R_BAND_PULL, "on not written to pmr171_band_pull");
    Pmr171UiApps_RowSet(ST_R_BAND_PULL, 0);
    if (pmr171_band_pull != 0) sw_fail(ST_R_BAND_PULL, "off not written to pmr171_band_pull");
    Pmr171UiApps_RowSet(ST_R_CHAN_LEVELS, 1);
    if (pmr171_chan_levels != 1) sw_fail(ST_R_CHAN_LEVELS, "on not written to pmr171_chan_levels");
    Pmr171UiApps_RowSet(ST_R_CHAN_LEVELS, 0);
    if (pmr171_chan_levels != 0) sw_fail(ST_R_CHAN_LEVELS, "off not written to pmr171_chan_levels");
    pmr171_band_pull = bp;
    /* the out-of-band row is UHSDR's flag; the model's "not set" is the store's unset value */
    const uint16_t f2 = ts.flags2; const int32_t mdl = Pmr171UiApps_RowGet(ST_R_RX_MODEL);
    Pmr171UiApps_RowSet(ST_R_OOB_KEEP, 1);
    if (!(ts.flags2 & FLAGS2_FREQ_MEM_LIMIT_RELAX)) sw_fail(ST_R_OOB_KEEP, "the flag not set");
    Pmr171UiApps_RowSet(ST_R_OOB_KEEP, 0);
    if (ts.flags2 != (f2 & ~FLAGS2_FREQ_MEM_LIMIT_RELAX)) sw_fail(ST_R_OOB_KEEP, "the flag not cleared alone");
    ts.flags2 = f2;
    Pmr171UiApps_RowSet(ST_R_RX_MODEL, 8);
    if (pmr171_rfpath_model != PMR171_RFPATH_MODEL_UNSET) sw_fail(ST_R_RX_MODEL, "not set is not the unset value");
    Pmr171UiApps_RowSet(ST_R_RX_MODEL, mdl);
    /* AGC: the mode change flagged for the AGC; NR strength: the spectral NR's alpha, only with NR on */
    agc_wdsp_conf.switch_mode = 0;
    Pmr171UiApps_RowSet(ST_R_AGC, Pmr171UiApps_RowGet(ST_R_AGC));
    if (agc_wdsp_conf.switch_mode != 1) sw_fail(ST_R_AGC, "the mode change not flagged");
    const uint16_t act = ts.dsp.active; const int32_t nr = Pmr171UiApps_RowGet(ST_R_NR); const float32_t alpha = nr_params.alpha;
    ts.dsp.active &= ~DSP_NR_ENABLE; nr_params.alpha = 0.5f;
    Pmr171UiApps_RowSet(ST_R_NR, 100);
    if (nr_params.alpha != 0.5f) sw_fail(ST_R_NR, "alpha set with NR off");
    ts.dsp.active |= DSP_NR_ENABLE;
    Pmr171UiApps_RowSet(ST_R_NR, 100);
    if (nr_params.alpha < 0.898f || nr_params.alpha > 0.900f) sw_fail(ST_R_NR, "alpha not set with NR on");
    ts.dsp.active = act; nr_params.alpha = alpha; Pmr171UiApps_RowSet(ST_R_NR, nr);
    const uint8_t max = ts.rx_gain[RX_AUDIO_SPKR].max, vol = ts.rx_gain[RX_AUDIO_SPKR].value;
    ts.rx_gain[RX_AUDIO_SPKR].value = 25;
    Pmr171UiApps_RowSet(ST_R_VOL_MAX, 12);
    if (ts.rx_gain[RX_AUDIO_SPKR].value != 12) sw_fail(ST_R_VOL_MAX, "the volume is not brought down to the limit");
    Pmr171UiApps_RowSet(ST_R_VOL_MAX, 30);
    if (ts.rx_gain[RX_AUDIO_SPKR].value != 12) sw_fail(ST_R_VOL_MAX, "a higher limit moved the volume");
    ts.rx_gain[RX_AUDIO_SPKR].max = max;
    ts.rx_gain[RX_AUDIO_SPKR].value = vol;
    /* the TX EQ: each row writes its own band (the old menu case's band offset) */
    static const int8_t band[5] = { -7, -6, -5, -4, -3 };
    int32_t was[5];
    for (unsigned b = 0; b < 5; b++) { was[b] = Pmr171UiApps_RowGet(ST_R_TX_BASS + b); Pmr171UiApps_RowSet(ST_R_TX_BASS + b, band[b]); }
    if (ts.dsp.tx_bass_gain != band[0] || ts.dsp.tx_treble_gain != band[1] || pmr171_eq_tx[0] != band[2] || pmr171_eq_tx[1] != band[3]
        || pmr171_eq_tx[2] != band[4]) sw_fail(ST_R_TX_BASS, "a TX EQ row wrote another band");
    for (unsigned b = 0; b < 5; b++) Pmr171UiApps_RowSet(ST_R_TX_BASS + b, was[b]);
    /* Mic gain: the codec and the encoder display once a write with the mic picked; line in gain: the TX gain of
     * the source picked but the mic (UHSDR's case), the stored line in left too, and the display once a write */
    const uint8_t src = ts.tx_audio_source, dm = ts.dmod_mode;
    uint8_t gains[sizeof ts.tx_gain];
    for (unsigned k = 0; k < sizeof gains; k++) gains[k] = ts.tx_gain[k];
    ts.dmod_mode = DEMOD_USB;
    Pmr171UiApps_RowSet(ST_R_MIC_SRC, TX_AUDIO_MIC);
    int mm = sim_n_micmode, ed = sim_n_encdisp;
    Pmr171UiApps_RowSet(ST_R_MIC_GAIN, 40);
    if (sim_n_micmode - mm != 1 || sim_n_encdisp - ed != 1) sw_fail(ST_R_MIC_GAIN, "the codec or the display not set once a write");
    /* usb-gain-fix (#248): with USB audio picked the write is refused (the link's 3, nothing stored, no display), the
     * stored USB gains stay as they were, and the row reads "set by computer"; line left and right as before */
    static const uint8_t srcs[] = { TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ };
    ts.tx_gain[TX_AUDIO_DIG] = 5, ts.tx_gain[TX_AUDIO_DIGIQ] = 6;
    char lg[24];
    for (unsigned k = 0; k < sizeof srcs; k++)
    {
        const int usb = srcs[k] == TX_AUDIO_DIG || srcs[k] == TX_AUDIO_DIGIQ;
        const uint8_t keep = ts.tx_gain[srcs[k]];
        ed = sim_n_encdisp;
        Pmr171UiApps_RowSet(ST_R_MIC_SRC, srcs[k]);
        if (sim_n_encdisp - ed != 1) sw_fail(ST_R_MIC_SRC, "the display not refreshed once a write");
        ed = sim_n_encdisp, mm = sim_n_micmode;
        if (usb && Pmr171UiApps_RowSetLink(ST_R_LINE_GAIN, 10 + (int32_t)k) != 3) sw_fail(ST_R_LINE_GAIN, "USB audio: the write not refused over the link");
        Pmr171UiApps_RowSet(ST_R_LINE_GAIN, 10 + (int32_t)k);
        const int32_t want = usb ? keep : 10 + (int32_t)k;
        if (ts.tx_gain[srcs[k]] != want || ts.tx_gain[TX_AUDIO_LINEIN_L] != 10 || Pmr171UiApps_RowGet(ST_R_LINE_GAIN) != want)
            sw_fail(ST_R_LINE_GAIN, "not the TX gain of the source picked, a USB gain written, or line left changed with another picked");
        if (sim_n_encdisp - ed != (usb ? 0 : 1) || sim_n_micmode != mm) sw_fail(ST_R_LINE_GAIN, "the display not refreshed once a write, or refreshed on a refusal");
        st_text(ST_R_LINE_GAIN, Pmr171UiApps_RowGet(ST_R_LINE_GAIN), lg, sizeof lg);
        if ((strcmp(lg, "set by computer") == 0) != usb) sw_fail(ST_R_LINE_GAIN, "the row does not read set by computer with USB audio alone");
    }
    Pmr171UiApps_RowSet(ST_R_MIC_SRC, TX_AUDIO_MIC);   /* the mic picked: line left, the stored line in gain */
    Pmr171UiApps_RowSet(ST_R_LINE_GAIN, 20);
    if (ts.tx_gain[TX_AUDIO_LINEIN_L] != 20 || ts.tx_gain[TX_AUDIO_LINEIN_R] != 11 || ts.tx_gain[TX_AUDIO_DIG] != 5 || ts.tx_gain[TX_AUDIO_DIGIQ] != 6
        || Pmr171UiApps_RowGet(ST_R_LINE_GAIN) != 20)
        sw_fail(ST_R_LINE_GAIN, "with the mic picked, not line left alone");
    ts.tx_audio_source = src, ts.dmod_mode = dm;
    for (unsigned k = 0; k < sizeof gains; k++) ts.tx_gain[k] = gains[k];
    /* every TX row refused with a PTT asked for and while transmitting, over the link (7) and on the radio; VOX
     * and its level only when arming it (from off, off), never off or down */
    const int32_t vox = Pmr171UiApps_RowGet(ST_R_VOX), vlev = Pmr171UiApps_RowGet(ST_R_VOX_LEVEL);
    Pmr171UiApps_RowSet(ST_R_VOX, 0);
    for (int m = 0; m < 2; m++)
    {
        const uint8_t mode = ts.txrx_mode;
        if (m) ts.txrx_mode = TRX_MODE_TX; else ts.ptt_req = 1;
        for (unsigned r = 0; r < ST_ROWS; r++)
            if (st_table[r].flags & ST_F_TX)
            {
                const int32_t w = Pmr171UiApps_RowGet(r), v = w == st_table[r].lo ? st_table[r].hi : st_table[r].lo;
                if (Pmr171UiApps_RowSetLink(r, v) != 7) sw_fail(r, "a TX row not refused over the link");
                Pmr171UiApps_RowSet(r, v);
                if (Pmr171UiApps_RowGet(r) != w) sw_fail(r, "a TX row taken while transmitting");
            }
        static const struct { uint8_t en, lev, row; int32_t v; int rc; } vx[] = {
            { 1, 50, ST_R_VOX_LEVEL, 10, 0 }, { 1, 50, ST_R_VOX_LEVEL, 0, 0 }, { 1, 50, ST_R_VOX, 0, 0 },
            { 1, 0, ST_R_VOX_LEVEL, 20, 7 }, { 0, 0, ST_R_VOX_LEVEL, 20, 0 }, { 0, 30, ST_R_VOX, 1, 7 } };
        for (unsigned k = 0; k < sizeof vx / sizeof vx[0]; k++)
        {
            pmr171_vox_en = vx[k].en, pmr171_vox_threshold = vx[k].lev;
            const int32_t w = Pmr171UiApps_RowGet(vx[k].row);
            if (Pmr171UiApps_RowSetLink(vx[k].row, vx[k].v) != vx[k].rc) sw_fail(vx[k].row, "VOX: arming not refused, or off or down refused");
            pmr171_vox_en = vx[k].en, pmr171_vox_threshold = vx[k].lev;
            Pmr171UiApps_RowSet(vx[k].row, vx[k].v);
            if (Pmr171UiApps_RowGet(vx[k].row) != (vx[k].rc ? w : vx[k].v)) sw_fail(vx[k].row, "VOX: the page not as the link");
        }
        ts.txrx_mode = mode;
        ts.ptt_req = 0;
    }
    pmr171_vox_en = (uint8_t)vox, pmr171_vox_threshold = (uint8_t)vlev;
    char st[24];   /* settings-move-8: the text row through the link's set, read back as the page shows it */
    if (Pmr171UiApps_TextSetLink(ST_R_FT8_STATION, "VE1ABC FN85") != 0) sw_fail(ST_R_FT8_STATION, "the text was refused");
    st_text(ST_R_FT8_STATION, 0, st, sizeof st);
    if (strcmp(st, "VE1ABC FN85") != 0) sw_fail(ST_R_FT8_STATION, "the text does not read back");
    if (Pmr171UiApps_TextSetLink(ST_R_FT8_STATION, "") != 0) sw_fail(ST_R_FT8_STATION, "the empty text was refused");
}
/* fix-133-16 (Aram's review of #133, point 2): the Tuner state row (Settings, Radio) shows tun_end_text's "Bypassed: <reason>"
 * for every end that leaves the relays at bypass.  The page draws the value right-aligned at x 312 (the list scrolls) or 314,
 * in the row's font, and the 14 px bold one when label, 8 px gap and value would pass it (sp_row_draw): the longest text, in
 * the selected row's bold fonts, must still fit there, or it runs over the label. */
static void tuner_state_width_walk(void)
{
    unsigned worst = 0, over = 0;
    for (int r = TUN_RES_NONE + 1; r <= TUN_RES_FM_HI; r++)
    {
        if (r == TUN_RES_MATCHED || r == TUN_RES_RECALLED) continue;
        char b[64];
        (void)tun_end_text((tun_result_t)r, 1, b, sizeof b);
        const unsigned w = 6u + Pmr171Font_Width("Tuner state", P171_FONT_16B) + 8u + Pmr171Font_Width(b, P171_FONT_14B);
        const unsigned w16 = 6u + Pmr171Font_Width("Tuner state", P171_FONT_16B) + 8u + Pmr171Font_Width(b, P171_FONT_16B);
        fprintf(man, "# tuner state %d '%s' (%zu chars): 14 px bold %u, 16 px bold %u of 312\n", r, b, strlen(b), w, w16);
        if (w > worst) worst = w;
        /* only the ends #133 added are held to it (fix-133-16): the older texts (TX not allowed here, protection tripped, ...) run
         * past it too, and the FM one is also the message #191 says: the manifest lists them, the report names them */
        if (w > 312u && (r == TUN_RES_NO_STEP || r == TUN_RES_LOW_POWER)) { fprintf(stderr, "Tuner state: '%s' is %u px with its label in the 14 px bold font, past 312\n", b, w); over++; }
    }
    /* tune-wire: the row while a tune by stages runs, an outside tuner's and the radio's own (Pmr171Tuner_StatusText) */
    static const meters_raw_t rd[] = { { .kind = METERS_RAW_NOT_READ }, { .kind = METERS_RAW_UNDER, .swr_x100 = 280, .fwd_w = 4.8f },
                                       { .kind = METERS_RAW_SWR, .swr_x100 = 1450, .fwd_w = 4.8f }, { .kind = METERS_RAW_SWR, .swr_x100 = METERS_RAW_SWR_MAX, .fwd_w = 4.8f } };
    for (unsigned i = 0; i < sizeof rd / sizeof rd[0]; i++)
    {
        tsg_t g;
        char b[64];
        memset(&g, 0, sizeof g);
        g.last = rd[i];
        (void)tsg_text(b, sizeof b, &g, 1);
        const unsigned w = 6u + Pmr171Font_Width("Tuner state", P171_FONT_16B) + 8u + Pmr171Font_Width(b, P171_FONT_14B);
        fprintf(man, "# tuner state by stages '%s': 14 px bold %u of 312\n", b, w);
        if (w > 312u) { fprintf(stderr, "Tuner state: '%s' is %u px with its label in the 14 px bold font, past 312\n", b, w); over++; }
    }
    if (over) host_exit(2);
    fprintf(man, "# tuner state: the widest text takes %u px of 312\n", worst);
}
static void set_help_walk(void)
{
    tuner_state_width_walk();
    for (unsigned i = 0; i < ST_ROWS; i++)
    {
        if (Pmr171Font_Width(st_table[i].label, P171_FONT_16) > ST_LABEL_PX) { fprintf(stderr, "Settings row %u: label past 180 px\n", i); host_exit(2); }
        for (int32_t v = -1; v <= 40; v++)
        {
            um_span_t r[8];
            const char* h = st_help(i, v);
            const unsigned n = um_wrap(h, 308, help_w, NULL, r, 8);
            if (n > ST_HELP_LINES) { fprintf(stderr, "Settings row %u value %ld: help needs %u lines of 3\n", i, (long)v, n); host_exit(2); }
            for (unsigned k = 0; k < n; k++)
                if (help_w(h + r[k].at, r[k].n, NULL) > 308) { fprintf(stderr, "Settings row %u: help line %u past 308 px\n", i, k); host_exit(2); }
        }
    }
    /* the two longest groups, Display and Scan, walked down (the record holds no more; setgroups,
     * setpage and setedit draw the rest) */
    static const int walk[] = { 1, 6 };
    for (unsigned g = 0; g < 2; g++)
    {
        Pmr171UiApps_Key(UK_NUM, false, walk[g]); steps(2);
        for (unsigned i = 1; i < 8; i++) { Pmr171UiApps_Key(UK_TURN, false, 1); steps(2); }
        Pmr171UiApps_Key(UK_MENU, true, 0); steps(2);
    }
    Pmr171UiApps_Key(UK_TURN, false, -(int)ST_GROUPS);
}

static _Bool sim_sw_select(void* ctx, uint32_t hz, txp_sel_t* sel) { (void)ctx; (void)hz; memset(sel, 0, sizeof *sel); return 1; }
static _Bool sim_sw_split(void* ctx) { (void)ctx; return 0; }   /* sweep-split: the sweep scenes run with split off */
static float sim_sweep_dip = 1.2f, sim_sweep_ends_x = 1.8f;   /* the SWR at the dip, and what the ends have over it */
static void sim_sweep(int live, uint32_t lo, uint32_t hi)   /* a dip 18/35 of the way up the band */
{
    sws_t* w = (sws_t*)Pmr171SwrSweep_State();
    if (w == NULL)
        return;
    sws_cfg_t c;
    sws_cfg_default(&c, lo, hi);
    c.live = live;
    const sws_port_t p = { sim_sw_check, sim_sw_select, NULL, sim_sw_split };
    if (sws_start(w, &c, &p) != SWS_OK)
        return;
    _Bool keyed = 0;
    uint32_t hz = c.lo_hz;
    for (int i = 0; i < 20000 && sws_running(w) && !(live && w->sweeps >= 2u && w->idx >= c.points / 2u); i++)
    {
        const float d = ((float)hz - (float)(lo + (hi - lo) / 35u * 18u)) / (float)((hi - lo) / 2u);   /* 20 m: a dip at 14.180 MHz, SWR 1.2, about 3 at the ends */
        const float swr = sim_sweep_dip + sim_sweep_ends_x * d * d, g = (swr - 1.0f) / (swr + 1.0f);
        const sws_in_t in = { .dt_ms = 5, .keyed = keyed, .power_is_lowest = 1, .tot_s = 61, .reading = keyed, .fwd_w = 5.0f, .rev_w = 5.0f * g * g, .tuned_hz = hz };   /* retunes at once */
        sws_out_t o;
        sws_tick(w, &in, &o);
        if (o.freq_hz)
            hz = o.freq_hz;
        keyed = o.key;
    }
}
/* sweep-power-2: MENU in the VSWR app: what a sweep says at its start; then a live one ended by the SWR trip two steps up at point 12, or
 * with too little power at every point, as its glue leaves it for the app's tick */
static float sim_sweep_w;   /* over 0: a reading each step, 50 mW under step 3 and this from it on (steps) */
static void sim_sweep_meter(void)
{
    const float f = Pmr171SwrSweep_Step() < 3u ? 0.05f : sim_sweep_w;
    Pmr171SwrSweep_Reading(f, f * 0.01f * (float)(1 + (int)(sim_ms / 100u) % 4), f, f > 0.0f);
}
static void sim_sweep_ends(const char* s)
{
    pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, 2 };
    pmr171_txcal.ok = 1; pmr171_txcal.range = 0;
    extern int sim_power_steps, sim_rfp_tables;
    sim_power_steps = sim_rfp_tables = 1;   /* in steps, the filter tables known: else the start is refused */
    const _Bool none = !strcmp(s, "vswrnone");
    if (!strcmp(s, "vswrstep") || none)
        ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS;   /* TX Lock off, as in the tune's scenes: else the first point is refused */
    Pmr171UiApps_Key(UK_MENU, false, 0);
    if (!strcmp(s, "vswrup"))   /* TX Lock is on in the simulator: the first point is refused, and both lines say so */
        return;
    if (!strcmp(s, "vswrstep"))   /* the glue's own sweep through the radio's loop and its TX switch: 50 mW until step 3, then enough */
    {
        sim_sweep_w = 0.5f;   /* read on in every step from here, so the sweep still runs in the picture */
        for (int i = 0; i < 600 && Pmr171SwrSweep_Running() && Pmr171SwrSweep_Step() < 3u; i++) steps(1);
        steps(20);
        if (!Pmr171SwrSweep_Running() || Pmr171SwrSweep_Step() != 3u || ts.txrx_mode != TRX_MODE_TX)
        {
            const char* const end = Pmr171SwrSweep_EndText();
            fprintf(stderr, "vswrstep: no sweep keyed at step 3: step %u, mode %u, %s\n", Pmr171SwrSweep_Step(), ts.txrx_mode, end ? end : "running"); host_exit(2);
        }
        return;
    }
    if (none)   /* the glue's own sweep too: 50 mW at every point, to its last one at the highest step it may use */
    {
        sim_sweep_w = 0.05f;
        for (int i = 0; i < 20000 && Pmr171SwrSweep_Running(); i++) steps(1);
        const sws_t* const e = Pmr171SwrSweep_State();
        if (e->stop != SWS_STOP_DONE || !sws_none_read(e) || Pmr171SwrSweep_Step() < 2u)
        { fprintf(stderr, "vswrnone: stop %d at step %u\n", (int)e->stop, Pmr171SwrSweep_Step()); host_exit(2); }
        sim_sweep_w = 0.0f;
        steps(5);
        return;
    }
    sws_t* w = (sws_t*)Pmr171SwrSweep_State();
    sws_halt(w);
    sws_cfg_t c;
    sws_cfg_default(&c, 14000000u, 14350000u);
    c.rise_max = 2;
    c.live = 1;     /* sweep-fix-2: only a live sweep has the trip */
    const sws_port_t p = { sim_sw_check, sim_sw_select, NULL, sim_sw_split };
    if (sws_start(w, &c, &p) != SWS_OK)
        return;
    _Bool keyed = 0;
    uint32_t hz = c.lo_hz;
    for (int i = 0; i < 20000 && sws_running(w); i++)
    {
        const float f = w->rise < 2u ? 0.1f : 0.5f;
        const sws_in_t in = { .dt_ms = 5, .keyed = keyed, .power_is_lowest = 1, .tot_s = 61, .reading = keyed, .fwd_w = f, .rev_w = f * 0.01f * (float)(w->idx + 4u),
                              .tuned_hz = hz, .tripped = w->idx >= 12u ? TXPR_VSWR_HIGH : TXPR_OK };
        sws_out_t o;
        sws_tick(w, &in, &o);
        if (o.freq_hz)
            hz = o.freq_hz;
        keyed = o.key;
    }
    steps(5);
}
extern uint8_t sim_js8_run;
extern const char *sim_js8_refuse;
/* js8-keypad: a message written and sent on the radio, by its keys: the Q2DEF row picked, then what the scene names */
static void js8_write(const char *s)
{
    static const char *const SCENE[] = { "js8to", "js8cq", "js8edit", "js8ready", "js8refuse", "js8wait", "js8air", "js8stop", "js8free", "js8hz", "js8wrong" };
    unsigned at = 0;
    while (at < 11u && strcmp(s, SCENE[at])) at++;
    if (at == 11u) return;
    Pmr171UiModes_Key(UK_TURN, false, 1);
    if (!strcmp(s, "js8ready"))
    {
        (void)Pmr171Acall_SetText(0, "TNX QSO 73 DE {CALL}");
        Pmr171UiModes_Key(UK_MENU, false, 0);
        Pmr171UiModes_Key(UK_TURN, false, 1);
    }
    else
    {
        Pmr171UiModes_Key(UK_ENC, false, 0);
        if (!strcmp(s, "js8cq")) Pmr171UiModes_Key(UK_TURN, false, -6);   /* CQ, HB, @ALLCALL, free text, then two newer stations */
        if (!strcmp(s, "js8free")) Pmr171UiModes_Key(UK_TURN, false, -3);   /* past two newer stations to free text */
        if (strcmp(s, "js8to")) Pmr171UiModes_Key(UK_ENC, false, 0);
        if (strcmp(s, "js8to") && strcmp(s, "js8cq"))
            for (const char *k = !strcmp(s, "js8wrong") ? "4663092578" : "6263047026202680470347653"; *k; k++)   /* GOOD WALRUS, or */   /* NAME IS BOB ANT IS DIPOLE */
            { Pmr171UiModes_Key(UK_NUM, false, *k - '0'); steps(3); }
    }
    if (!strcmp(s, "js8hz"))
    {
        Pmr171UiModes_Key(UK_AB, false, 0);
        Pmr171UiModes_Key(UK_TURN, false, -3);
    }
    steps(60);   /* past the count's 250 ms */
    if (at < 4u || at > 7u) return;
    if (!strcmp(s, "js8refuse")) sim_js8_refuse = "TX lock is on";
    Pmr171UiModes_Key(UK_ENC, false, 0);
    steps(20);
    if (at < 6u) return;
    sim_js8_run = 3;
    steps(100);
    if (!strcmp(s, "js8stop")) Pmr171UiKeys_Event(false, KEY_MENU);
    steps(30);
}
extern int sim_js8_tx;   /* scene.c: the js8tx scene's message on the air, 2 for js8auto's automatic reply */
extern const char *sim_js8_off;   /* scene.c: js8off's reason the automatic replies stopped */

/* the radio's loop with the key map: 10 ms a step, the scope fed as in the main scenes */
extern int sim_chan;   /* chan.c: the real channels list's glue runs, over its 34 channels */
extern void sim_chan_real(void);
/* tune-wire: a tune by stages. The meters' stand-in while it is keyed: a result every 40 ms, watts by the step in use, the SWR
 * the antenna has until the tuner has matched it (tsg_match_ms of carrier) and from then on */
extern int sim_tsg;              /* stubs.c: the raw counts known */
static meters_raw_t tsg_now;
static uint32_t tsg_drive, tsg_keyed_ms, tsg_match_ms, tsg_cool_ms;
static uint16_t tsg_swr, tsg_swr_match;
static float tsg_gain = 1.0f;
static int tsg_words;            /* a tune's end words have the spectrum's place */
void sim_tsg_raw(void *r) { *(meters_raw_t *)r = tsg_now; }
uint32_t sim_tsg_drive(void) { if (!tsg_drive) tsg_drive = sim_ms; return tsg_drive; }
static void tsg_meter(int k)
{
    static const float w[] = { 0, 0, 0, 0.01f, 0.02f, 0.05f, 0.1f, 0.3f, 0.6f, 0.9f, 1.4f, 2.4f, 3.6f, 4.7f };
    if (ts.txrx_mode != TRX_MODE_TX) { tsg_drive = 0; return; }
    tsg_keyed_ms += 10u;
    if (tsg_cool_ms && tsg_keyed_ms > tsg_cool_ms) ts.power_level = TSG_STEPS - 4u;   /* a hot PA holds step 4 */
    if (k % 4) return;
    const unsigned s = TSG_STEPS - ts.power_level;
    const uint16_t swr = tsg_match_ms && tsg_keyed_ms > tsg_match_ms ? tsg_swr_match : tsg_swr;
    const float f = tsg_gain * (s < sizeof w / sizeof w[0] ? w[s] : 5.0f), g = swr >= METERS_RAW_SWR_MAX ? 1.0f : (swr - 100.0f) / (swr + 100.0f);
    tsg_now = (meters_raw_t){ .kind = f < 0.2f ? METERS_RAW_NO_FWD : f * g * g < 0.1f ? METERS_RAW_UNDER : METERS_RAW_SWR };
    if (f >= 0.2f) { tsg_now.swr_x100 = tsg_now.kind == METERS_RAW_UNDER ? 180u : swr; tsg_now.fwd_w = f; tsg_now.rev_w = tsg_now.kind == METERS_RAW_UNDER ? 0.0f : f * g * g; }
    swrm.fwd_pwr = f;   /* as the meters' glue does on the radio: the big watts */
    swrm.vswr = swr / 100.0f;
    Pmr171Tuner_Reading(f, f * g * g);
}
static void steps(int n)
{
    static int k;
    for (int i = 0; i < n; i++, k++)
    {
        if (sim_sweep_w > 0.0f) sim_sweep_meter();
        if (sim_tsg) tsg_meter(k);
        sim_ms += 10;
        if (k % FEED == 0) { feed_spectrum(200 + k / FEED); }
        if (ts.scope_scheduler) { ts.scope_scheduler--; }
        if (ts.waterfall.scheduler) { ts.waterfall.scheduler--; }
        ts.sysclock++;
        UiDriver_TaskHandler_MainTasks();
        Pmr171UiKeys_Poll();
        if (sim_chan) Pmr171ChanUi_Tick();   /* chan-draw: as the main loop with PMR171_CAT */
    }
}

/* The owner's presses on a mode screen (4 Dec 2026, WSPR on the radio): MODE, the dial, a pick.
 * wsprexit, ft8exit, js8exit, textexit: MODE opens the list over the screen, the knob moves it to
 * USB with the screen still closed (nothing behind the list draws), MENU picks USB: the decoder
 * off, the main view back. wsprback: MODE, then MODE again with no pick: the WSPR screen back. */
bool Pmr171MainView_Active(void);   /* pmr171_mainview_glue.h */
bool Pmr171UiApps_Up(void);   /* pmr171_uiapps_glue.h */
static void mode_fail(const char* s, const char* what) { fprintf(stderr, "%s: %s\n", s, what); host_exit(2); }
/* mode-list-hide: mode m's row in the Modes list as a press on mode now opens it (uk_modes_open, with the
 * glue's mode_hide from the on Mode rows: AM is never hidden since am-fm-always) */
static int shown_row(const char* s, unsigned now, unsigned m)
{
    uk_state_t k;
    memset(&k, 0, sizeof k);
    k.mode_now = (uint8_t)now;
    k.mode_hide = uk_mode_hidden((ts.demod_mode_disable & DEMOD_CW_DISABLE) == 0,
                                 (ts.demod_mode_disable & DEMOD_DIGI_DISABLE) == 0);
    uk_modes_open(&k);
    for (unsigned r = 0; r < k.nm; r++)
        if (k.md[r] == m) return (int)r;
    mode_fail(s, "the mode is not in the Modes list");
    return 0;
}
static void mode_exit(const char* s)
{
    const size_t n = strlen(s);
    const int back = !strcmp(s, "wsprback");
    if (!back && (n < 4 || strcmp(s + n - 4, "exit")))
        return;
    const unsigned from = !strncmp(s, "wspr", 4) ? UK_MD_WSPR : !strncmp(s, "ft8", 3) ? UK_MD_FT8 : !strncmp(s, "js8", 3) ? UK_MD_JS8 : UK_MD_CW;
    const uint8_t was = pmr171_ft8_mode;
    if (!Pmr171UiModes_Up()) mode_fail(s, "the mode screen is not up before MODE");
    Pmr171UiKeys_Event(false, KEY_MODE);
    steps(50);
    if (Pmr171UiModes_Up()) mode_fail(s, "MODE: the screen still up under the list");
    if (back)
    {
        Pmr171UiKeys_Event(false, KEY_MODE);   /* MODE again: the list closes, nothing picked */
        steps(100);
        if (!Pmr171UiModes_Up() || pmr171_ft8_mode != was) mode_fail(s, "no pick: the screen did not come back");
        return;
    }
    const int d = shown_row(s, from, UK_MD_USB) - shown_row(s, from, from);
    for (int i = 0; i < (d < 0 ? -d : d); i++) { Pmr171UiKeys_TakeTurn(d < 0 ? -1 : 1); steps(5); }
    steps(20);
    if (Pmr171UiModes_Up() || pmr171_ft8_mode != was) mode_fail(s, "the dial: the screen came back or the mode changed");
    Pmr171UiKeys_Event(false, KEY_MENU);   /* the pick */
    steps(100);
    if (pmr171_ft8_mode != 0) mode_fail(s, "USB picked: the decoder still on");
    if (ts.dmod_mode != DEMOD_USB) mode_fail(s, "USB picked: the mode is not USB");
    if (Pmr171UiModes_Up() || !Pmr171MainView_Active()) mode_fail(s, "USB picked: the main view is not back");
}

/* tiletext (app-text): from USB on the main view, the TEXT tile opens CW (no text mode used yet) and its
 * text screen; MENU held opens the apps and puts USB back; the tile again: the text screen is the frame. */
static void tile_text(const char* s)
{
    steps(100);
    if (ts.dmod_mode != DEMOD_CW || !Pmr171UiModes_Up() || Pmr171UiApps_Up()) mode_fail(s, "the tile: no CW text screen");
    Pmr171UiKeys_Event(true, KEY_MENU);
    steps(100);
    if (!Pmr171UiApps_Up() || ts.dmod_mode != DEMOD_USB) mode_fail(s, "MENU held: not the apps on USB");
    Pmr171UiApps_Key(UK_ENC, false, 0);
    steps(100);
    if (ts.dmod_mode != DEMOD_CW || !Pmr171UiModes_Up() || Pmr171UiApps_Up()) mode_fail(s, "the tile again: no CW text screen");
}

/* decoders-mode: a digital mode picked from the Modes list starts its decoder on its usual
 * frequency (pickft8: USB on 7.150 MHz, FT8 picked: 7.074 USB, the FT8 screen up, no text
 * decoder), or stays put and says so on a band with none (pickwspr60: WSPR on 60 m). */
extern uint8_t pmr171_decoder;   /* pmr171_dec_glue.h */
static void mode_pick(const char* s)
{
    const int ft8 = !strcmp(s, "pickft8");
    if (!ft8 && strcmp(s, "pickwspr60"))
        return;
    const unsigned to = ft8 ? UK_MD_FT8 : UK_MD_WSPR;
    const uint32_t from_hz = ft8 ? 7150000u : 5357000u, want_hz = ft8 ? 7074000u : 5357000u;
    df.tune_new = from_hz;
    UiDriver_FrequencyUpdateLOandDisplay(true);
    steps(20);
    if (Pmr171ModeKey_Now() != UK_MD_USB || df.tune_new != from_hz) mode_fail(s, "not USB on the start frequency");
    Pmr171UiKeys_Event(false, KEY_MODE);
    steps(50);
    const int d = shown_row(s, UK_MD_USB, to) - shown_row(s, UK_MD_USB, UK_MD_USB);
    for (int i = 0; i < (d < 0 ? -d : d); i++) { Pmr171UiKeys_TakeTurn(d < 0 ? -1 : 1); steps(5); }
    steps(20);
    Pmr171UiKeys_Event(false, KEY_MENU);   /* the pick */
    steps(100);
    if (pmr171_ft8_mode != (ft8 ? 1u : 7u) || pmr171_decoder != 0u) mode_fail(s, "the decoder is not the mode's");
    if (ts.dmod_mode != DEMOD_USB || df.tune_new != want_hz) mode_fail(s, "not USB on the mode's start frequency");
    if (ts.txrx_mode != TRX_MODE_RX) mode_fail(s, "not in receive");
    if (!Pmr171UiModes_Up()) mode_fail(s, "the mode's screen is not up");
    /* owner-asks: on a span with no row the screen itself says so (it covers the key line) */
    if (!ft8 && (Pmr171UiModes_Msg() == NULL || strcmp(Pmr171UiModes_Msg(), UK_MSG_NODIAL) != 0)) mode_fail(s, "the mode's screen does not say there is no usual frequency");
}

/* sb-mark (ft8side, ft8side144): each digital mode's screen names the side in use, drawn again when the side changes, with the head
 * line at its fullest (the seconds clock running, the volts, the tuner's T, NR+NB; then keyed too), on 14 or 144 MHz.
 * "lost" in the manifest counts any text cut.
 * Each view ends with a scene mark, so the covered-text check is each view's own. */
/* tune-wire: how many of the texts drawn since from hold want; list: each goes in the manifest too */
static unsigned drawn(size_t from, const char *want, const char *list)
{
    char t[96];
    unsigned c = 0, m = 0, hits = 0;
    for (size_t j = from; j + 1 < rec_len; j += rec[j] == REC_DELAY ? 5u : 2u)
    {
        if (rec[j] == REC_TEXT_END)
        {
            t[m] = 0;
            if (list && m > 5u) fprintf(man, "# %s: drawn '%s'\n", list, t);
            hits += want && strstr(t, want) != NULL;
            c = m = 0;
        }
        else if (rec[j] == REC_TEXT && c++ >= 8u && m < sizeof t - 1u) t[m++] = (char)rec[j + 1];
    }
    return hits;
}
/* tune-wire: tsgrun, tsgout, tsgfar, tsgcool and tsgnone hold TUNE for an outside tuner; tsgownrun, tsgown and tsgownno are the
 * radio's own. Each runs through the main loop to its end, but the two "run" ones, which are left keyed; what it says is listed */
static void tsg_scene(const char *s)
{
    static const struct { const char *s, *says; uint8_t own; uint16_t swr, swr_match, match_ms, cool_ms, run_ms; float gain; } T[] = {
        { "tsgrun",    NULL,                       0, 600, 0, 0, 0, 3000, 1.0f },
        { "tsgout",    "Tuned: ",                  0, 600, 140, 2500, 0, 0, 1.0f },
        { "tsgfar",    "No match: ",               0, METERS_RAW_SWR_MAX, 0, 0, 0, 0, 1.0f },
        { "tsgcool",   "Tune ended: PA cooling",   0, 600, 0, 0, 2500, 0, 1.0f },
        { "tsgnone",   "Tune ended: no power",     0, 600, 0, 0, 0, 0, 0.0f },
        { "tsgownrun", NULL,                       1, 800, 0, 0, 0, 1200, 1.0f },
        { "tsgown",    "Matched",                       1, 800, 140, 1200, 0, 0, 1.0f },
        { "tsgback",   NULL,                       0, 600, 140, 2500, 0, 0, 1.0f },   /* tsgout, until its words are gone */
        { "tsgownno",  "Nothing better, tuner out: SWR 8.0", 1, 800, 0, 0, 0, 0, 1.0f },
    };
    unsigned i = 0;
    while (i < sizeof T / sizeof T[0] && strcmp(T[i].s, s)) i++;
    if (i == sizeof T / sizeof T[0]) { fprintf(stderr, "%s: no such tune\n", s); host_exit(2); }
    sim_tsg = 1;
    pmr171_board.model = METERS_PMR171; pmr171_board.a = 2u;   /* the board measured */
    tsg_swr = T[i].swr; tsg_swr_match = T[i].swr_match; tsg_match_ms = T[i].match_ms; tsg_cool_ms = T[i].cool_ms; tsg_gain = T[i].gain;
    pmr171_txcal.ok = 1; pmr171_txcal.range = 1;
    pmr171_low_power = 1u;
    pmr171_tuner_on = 0;
    pmr171_tune_hold = !T[i].own;
    (void)RadioManagement_SetPowerStep(20u);
    Pmr171MainView_Refresh();       /* as a power set on the radio */
    steps(100);
    const char *const k = Pmr171Tuner_Key(T[i].own ? 1 : PMR171_TUNE_KEY_LINK);
    fprintf(man, "# %s: the key says '%s'\n", s, k ? k : "");
    size_t from = rec_len;
    int n = 0;
    while (n < 6000 && (n < 5 || Pmr171Tuner_Busy()) && !(T[i].run_ms && tsg_keyed_ms >= T[i].run_ms)) { steps(1); n++; }
    fprintf(man, "# %s: %d ms, keyed %u ms, busy %d, step %u, state '%s'\n", s, n * 10, (unsigned)tsg_keyed_ms, Pmr171Tuner_Busy(), (unsigned)(TSG_STEPS - ts.power_level), Pmr171Tuner_StatusText());
    const size_t end = rec_len;
    fprintf(man, "# %s: step set %u, txcal %d range %d, board %d/%d, watts %u, band %u, TX %d\n", s, (unsigned)RadioManagement_PowerStepSet(), pmr171_txcal.ok, pmr171_txcal.range,
            pmr171_board.model, pmr171_board.a, pmr171_pwr_w, (unsigned)tun_band(df.tune_new), ts.txrx_mode == TRX_MODE_TX);
    if (T[i].run_ms && 6u + Pmr171Font_Width("Tuner state", P171_FONT_16B) + 8u + Pmr171Font_Width(Pmr171Tuner_StatusText(), P171_FONT_14B) > 312u)
        { fprintf(stderr, "%s: '%s' runs over the Tuner state row's label\n", s, Pmr171Tuner_StatusText()); host_exit(2); }
    sm.dbm_cur = 99.0f;
    if (T[i].run_ms) steps(4); else steps(T[i].says ? 300 : 800);   /* the end words are still up 3 s later, in red over the spectrum's place */
    if (!T[i].run_ms && sm.dbm_cur == 99.0f) { fprintf(stderr, "%s: the S-meter stood still under the end words\n", s); host_exit(2); }
    char pa[16];                    /* the top line: the step keyed now, or the one set once it has ended */
    snprintf(pa, sizeof pa, "PA L %u", (unsigned)RadioManagement_PowerStep());
    if (!drawn(T[i].run_ms ? from : end, pa, NULL)) { fprintf(stderr, "%s: '%s' not on the top line\n", s, pa); host_exit(2); }
    if (T[i].says)
    {
        tsg_words = 1;
        const unsigned wx = sd.Slayout->full.x, wy = sd.Slayout->full.y + sd.Slayout->full.h / 2 - 8, ww = sd.Slayout->full.w;
        fprintf(man, "some words %u %u %u 20 %04X 3\n", wx, wy, ww, (unsigned)Red);   /* soft edges: few pixels of the full red */
        fprintf(man, "most wordsalone %u %u %u 20 2000\n", wx, wy, ww);              /* no waterfall over them */
        area("wordslit", wx, wy, ww, 20, 150);
    }
    const unsigned said = T[i].says ? drawn(from, T[i].says, NULL) : 1u;
    (void)drawn(end, NULL, s);
    if (!tsg_keyed_ms || !tsg_now.kind || !said) { (void)drawn(from, NULL, s); fprintf(stderr, "%s: keyed %u ms, '%s' never drawn\n", s, (unsigned)tsg_keyed_ms, T[i].says ? T[i].says : ""); host_exit(2); }
}
static bool printed(size_t from, const char* want)
{
    char t[64];
    int k = 0, n = 0;
    for (size_t i = from; i + 1 < rec_len; i += rec[i] == REC_DELAY ? 5u : 2u)
    {
        if (rec[i] == REC_TEXT_END) { k = 0; n = 0; continue; }
        if (rec[i] != REC_TEXT || k++ < 8) continue;
        const char c = (char)rec[i + 1];
        if (c != 0) { if (n < (int)sizeof t - 1) t[n++] = c; continue; }
        t[n] = 0;
        if (!strcmp(t, want)) return true;
        k = 0; n = 0;
    }
    return false;
}
static void side_texts(size_t from)   /* what the head line got since from, for a failure's message */
{
    int k = 0, y = 0;
    for (size_t i = from; i + 1 < rec_len; i += rec[i] == REC_DELAY ? 5u : 2u)
    {
        if (rec[i] == REC_TEXT_END) { k = 0; continue; }
        if (rec[i] != REC_TEXT) continue;
        if (k == 2) y = rec[i + 1];
        if (k++ < 8 || y >= 16) continue;
        fputc(rec[i + 1] ? rec[i + 1] : '|', stderr);
        if (rec[i + 1] == 0) k = 0;
    }
    fputc(' ', stderr);
}
static void side_mark(const char* s)
{
    if (strncmp(s, "ft8side", 7)) return;
    const int f = !strcmp(s, "ft8side144");   /* two scenes: one record holds no more */
    static const struct { uint8_t m; const char *name, *item, *keyed; } c[] = {
        { UK_MD_FT8, "FT8", NULL, "TX" }, { UK_MD_FT4, "FT4", NULL, "TX" }, { UK_MD_JS8, "JS8", NULL, "2/3" }, { UK_MD_WSPR, "WSPR", NULL, NULL },
        { UK_MD_RTTY, "RTTY", "VFO A", "TX" }, { UK_MD_PSK, "PSK125", "VFO A", "TX" }, { UK_MD_DIGI, "DIG", "VFO A", "TX" },
        { UK_MD_CW, "CW", NULL, "TX" } };
    extern RTC_TimeTypeDef sim_rtc; extern int sim_n_rtcset;
    int k = 0;
    sim_rtc.Hours = 12; sim_rtc.Minutes = 34; sim_rtc.Seconds = 56; sim_n_rtcset = 1;
    ts.rtc_present = true;
    pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a };
    pmr171_tuner_on = 1;
    psk_ctrl_config.speed_idx = PSK_SPEED_125;
    steps(150);   /* the clock read once */
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++)
    {
        const uint32_t hz = f ? 144174000u : 14074000u;
        char why[80], md[16], fq[16];
        const uint8_t dig = c[i].m == UK_MD_RTTY || c[i].m == UK_MD_PSK || c[i].m == UK_MD_DIGI;
        (void)Pmr171ModeKey_Set(UK_MD_AM);   /* out of the last one, so no pick of a side */
        steps(20);
        df.tune_new = hz;
        if (!Pmr171ModeKey_Set(c[i].m)) mode_fail(s, "the mode was refused");
        df.tune_new = hz;
        UiDriver_FrequencyUpdateLOandDisplay(true);
        ts.dsp.active |= DSP_NR_ENABLE | DSP_NB_ENABLE;
        snprintf(fq, sizeof fq, f ? "144.174" : "14.074");
        for (int l = 0; l < 2; l++, k++)
        {
            snprintf(md, sizeof md, "%s%s", c[i].name, c[i].m == UK_MD_CW ? "" : c[i].m == UK_MD_DIGI ? (l ? "L" : "U") : l ? "-L" : "-U");
            const size_t from = rec_len;
            if (c[i].m == UK_MD_CW) { }
            else if (dig) { ts.digi_lsb = (uint8_t)l; UiDriver_SetDemodMode(DEMOD_DIGI); }
            else UiDriver_SetDemodMode(l ? DEMOD_LSB : DEMOD_USB);
            steps(40);
            snprintf(why, sizeof why, "case %d: %s not drawn on %s MHz", k, md, fq);
            if ((c[i].m != UK_MD_CW || l == 0) && !printed(from, md)) { side_texts(from); mode_fail(s, why); }
            if (!l && c[i].m != UK_MD_CW)
            {
                snprintf(why, sizeof why, "case %d: %s: the volts, the clock, T or %s not drawn in full on %s MHz", k, md, c[i].item ? c[i].item : fq, fq);
                const bool wspr = c[i].m == UK_MD_WSPR;
                if (!printed(from, wspr ? (f ? "144.174000" : "14.074000") : c[i].item ? c[i].item : fq) || (!wspr && !printed(from, "13.8 V"))) { side_texts(from); mode_fail(s, why); }
            }
            put(REC_SCENE, 0);
            const size_t tx = rec_len;
            if (c[i].keyed)
            {
                sim_js8_tx = c[i].m == UK_MD_JS8;
                ts.txrx_mode = TRX_MODE_TX;   /* the screens' own redraw alone: the main loop would run the TX switch */
                Pmr171MainView_Refresh();
                for (int n = 0; n < 40; n++) { sim_ms += 10; Pmr171UiModes_Poll(true); }
                snprintf(why, sizeof why, "case %d: %s keyed: %s not drawn on %s MHz", k, md, c[i].keyed, fq);
                if (!printed(tx, c[i].keyed) || (c[i].m != UK_MD_CW && !printed(tx, md))) { side_texts(tx); mode_fail(s, why); }
            }
            ts.txrx_mode = TRX_MODE_RX;
            sim_js8_tx = 0;
            put(REC_SCENE, 0);
            Pmr171MainView_Refresh();
            steps(20);
        }
        ts.dsp.active &= ~(DSP_NR_ENABLE | DSP_NB_ENABLE);
    }
}

static int sf_check;   /* screen-fixes scenes: UHSDR's decoder line and snap marks must not show */
/* update-confirm: the firmware update's question, asked by the link (fulink*) or by SET's row
 * (fuapps*): fulink and fuapps run a second of the loop with it up (compared with the *ref scenes,
 * drawn and not run). The link's (fulink, sulink) is the notice: it goes ahead by itself after
 * 5 s (here no restart, the screen back) and the *key scenes cancel it with a key on the radio;
 * SET's (fuapps) is the question. The *out scenes run past its 30 s (compared with fumain and furow, the same
 * steps with no question; fumain takes the same 29 s). The laptop over USB holds control in all of
 * them, so after the time-out the link path shows the linked view, as fumain does. */
int sim_fu_up(void);   /* stubs.c */
int sim_fu_gone(void);
void sim_su_begin(void);
void sim_su_stock(int goes);
/* apps-fix: a SET group's place in the list by its name (A-CALL and Broadcast FM came after System) */
static int sim_group(const char* name)
{
    for (unsigned g = 0; g < ST_GROUPS; g++)
        if (!strcmp(st_groups[g].name, name)) return (int)g;
    fprintf(stderr, "no SET group \"%s\"\n", name); host_exit(2); return 0;
}
static void fu_scene(const char* s)
{
    const int apps = !strncmp(s, "fuapps", 6) || !strcmp(s, "furow"), out = strstr(s, "out") != NULL || !strcmp(s, "fumain");
    sim_link_bits[0] = UA_L_UP | UA_L_CONTROL;
    steps(100);   /* a second of the main view and its scope */
    if (strstr(s, "stock"))   /* stock-back: the question, up past the notice's 5 s; then the page while the store is erased */
    {
        const uint16_t lost = pmr171_text_lost;
        sim_su_stock(strstr(s, "erase") || strstr(s, "go") ? FU_GOES_ALL : strstr(s, "file") ? FU_GOES_SETTINGS : FU_GOES_NOTHING);
        if (!sim_fu_up()) { fprintf(stderr, "%s: the stock question is not up\n", s); host_exit(2); }
        if (!strstr(s, "ref")) steps(600);
        if (!sim_fu_up() || sim_fu_gone()) { fprintf(stderr, "%s: the stock question went by itself\n", s); host_exit(2); }
        if (strstr(s, "go")) Pmr171UiApps_UpdateStockGo();
        if (pmr171_text_lost != lost) { fprintf(stderr, "%s: the text does not fit\n", s); host_exit(2); }
        return;
    }
    if (apps)
    {
        Pmr171UiKeys_Event(false, KEY_MENU);   /* the apps grid, tile 8 (Settings), System */
        steps(50);
        Pmr171UiApps_Key(UK_TURN, false, 7);
        Pmr171UiApps_Key(UK_ENC, false, 0);
        Pmr171UiApps_Key(UK_TURN, false, sim_group("System"));   /* Settings, System: the firmware update row */
        Pmr171UiApps_Key(UK_ENC, false, 0);
        steps(50);
    }
    if (strcmp(s, "fumain") && strcmp(s, "furow"))
    {
        uint8_t why = 0;
        if (apps) Pmr171UiApps_Key(UK_ENC, false, 0); else if (s[0] == 's') sim_su_begin(); else (void)Pmr171Update_Notice(&why);
        if (!sim_fu_up()) { fprintf(stderr, "%s: the update question is not up\n", s); host_exit(2); }
        if (strstr(s, "ref")) return;
    }
    steps(100);
    if (strstr(s, "key"))   /* a second into the notice: a key on the radio, then past its 5 s */
    {
        if (!sim_fu_up()) { fprintf(stderr, "%s: the notice went before 5 s\n", s); host_exit(2); }
        Pmr171UiKeys_Event(false, KEY_MENU);   /* a short press of MENU */
        steps(600);
        if (sim_fu_up() || sim_fu_gone()) { fprintf(stderr, "%s: after the key: notice %d, went %d\n", s, sim_fu_up(), sim_fu_gone()); host_exit(2); }
        return;
    }
    if (!out) return;
    sim_ms += 29000u;   /* past the 30 s */
    steps(200);
    if (!apps && strcmp(s, "fumain") && sim_fu_gone() != 1) { fprintf(stderr, "%s: the notice went %d times\n", s, sim_fu_gone()); host_exit(2); }
    if (sim_fu_up() || !Pmr171UiApps_Up()) { fprintf(stderr, "%s: after 30 s: question %d, apps %d\n", s, sim_fu_up(), Pmr171UiApps_Up()); host_exit(2); }
}

/* prompt-any: a link's "allow control?" prompt asking (scene.c's sim_prompt) while the apps grid (promptapps) or our
 * Settings page's group list (promptmenu; UHSDR's menu is gone, menu-out-fix-4) is up: a short RIGHT on the radio goes
 * to the prompt (Pmr171Oproto_PanelKey), not to the screen, and Settings stays on its group list. promptnone: no
 * prompt, and RIGHT reaches Settings: it opens the selected group (Pmr171UiApps_SetSelLabel goes from none to a row). */
extern int sim_prompt, sim_pk_calls;
/* store-v2-fix-4: SET's Reset store row and its question, and the store's notes. rsopen: the store
 * open, System's second row is not Reset store but Model check, and its press asks nothing (store-v3-fix-2;
 * on store-v2 the knob stayed on Firmware update, then System's only other row). rsrow: closed, the row picked. rsask: its question up, no text lost;
 * rsask2, 3 and 4 the question for another build's store, one not moved and a damaged one with our good copy beside (store-next-5), rsask5 one with none of ours (store-next-7). rsno, rsyes, rsout: MENU
 * says no, a short RIGHT yes (one reset, one restart), 30 s no. rsnote, rstxoff: the store's note and
 * TX refusal through the notes' path, each narrower than the scope it is centred in. */
extern int sim_store_closed, sim_store_resets, sim_restarts;
extern const char *sim_txprotect_txt;
bool Pmr171UiApps_ResetStoreUp(void);
static void rs_fail(const char *s, const char *why) { fprintf(stderr, "%s: %s\n", s, why); host_exit(2); }
static void rs_scene(const char *s)
{
    steps(100);
    if (!strncmp(s, "rsnote", 6) || !strcmp(s, "rstxoff"))
    {
        const char *t = s[2] == 'n' ? "STORE NOT MOVED, TX OFF: RESTART" : "TX off: store";
        if (UiLcdHy28_TextWidth(t, 0) > sd.Slayout->full.w) rs_fail(s, "the text is wider than the scope");
        sim_txprotect_txt = t;
        steps(30);   /* inside the note's 1 s */
        return;
    }
    sim_store_closed = !strcmp(s, "rsopen") ? 0 : !strncmp(s, "rsask", 5) && s[5] ? s[5] - '0' : 1;
    Pmr171UiKeys_Event(false, KEY_MENU);   /* the apps grid, tile 8 (Settings), System, its second row */
    steps(50);
    Pmr171UiApps_Key(UK_TURN, false, 7);
    Pmr171UiApps_Key(UK_ENC, false, 0);
    Pmr171UiApps_Key(UK_TURN, false, sim_group("System"));   /* store-v3-fix-2: by name; System is no longer the last group (A-CALL, Broadcast FM after it) */
    Pmr171UiApps_Key(UK_ENC, false, 0);
    Pmr171UiApps_Key(UK_TURN, false, 1);
    steps(50);
    if (!strcmp(s, "rsopen"))   /* store-v3-fix-2: System has more rows than on store-v2, so the knob no longer stays on Firmware update: */
    {                           /* with Reset store hidden, the second row is the one after it, Model check, and its press asks nothing */
        const char *l = Pmr171UiApps_SetSelLabel();
        if (l == NULL || strcmp(l, "Model check") != 0) rs_fail(s, "store open: the second row is not Model check");
    }
    if (!strcmp(s, "rsrow")) { if (Pmr171UiApps_ResetStoreUp() || sim_fu_up()) rs_fail(s, "a question is up"); return; }
    const uint16_t lost = pmr171_text_lost;
    Pmr171UiApps_Key(UK_ENC, false, 0);
    steps(50);
    if (!strcmp(s, "rsopen")) { if (Pmr171UiApps_ResetStoreUp() || sim_fu_up()) rs_fail(s, "store open: the press asked a question"); return; }
    if (!Pmr171UiApps_ResetStoreUp()) rs_fail(s, "store closed: the question is not up");
    if (pmr171_text_lost != lost) rs_fail(s, "the question's text does not fit");
    if (!strncmp(s, "rsask", 5)) return;
    if (!strcmp(s, "rslink"))   /* store-v2-fix-5 2: a link's RIGHT is dropped; the question stays */
    {
        Pmr171UiKeys_FromLink(true);
        Pmr171UiKeys_Event(false, KEY_RIGHT);
        Pmr171UiKeys_FromLink(false);
        steps(100);
        if (!Pmr171UiApps_ResetStoreUp() || sim_store_resets || sim_restarts) rs_fail(s, "a link's key answered the question");
        return;
    }
    if (!strcmp(s, "rsrestore"))   /* store-v2-fix-5 4: the page put back (an update's question gone) says no */
    {
        Pmr171UiApps_Restore();
        steps(50);
        Pmr171UiApps_Key(UK_LR, false, 1);
        steps(100);
        if (sim_store_resets || sim_restarts) rs_fail(s, "a RIGHT after Restore said yes");
        return;
    }
    if (!strcmp(s, "rsno")) Pmr171UiApps_Key(UK_MENU, false, 0);
    else if (!strcmp(s, "rsyes")) Pmr171UiApps_Key(UK_LR, false, 1);
    else if (!strcmp(s, "rsleft")) Pmr171UiApps_Key(UK_LR, false, -1);   /* store-v2-fix-5 6: each no */
    else if (!strcmp(s, "rslong")) Pmr171UiApps_Key(UK_LR, true, 1);
    else if (!strcmp(s, "rsenc")) Pmr171UiApps_Key(UK_ENC, false, 0);
    else { sim_ms += 31000u; }
    steps(100);
    const int yes = !strcmp(s, "rsyes");
    if (Pmr171UiApps_ResetStoreUp()) rs_fail(s, "the question is still up");
    if (pmr171_text_lost != lost) rs_fail(s, "after the answer: text does not fit");
    if (sim_store_resets != yes || sim_restarts != yes) rs_fail(s, yes ? "yes: not one reset and one restart" : "no: the store was reset");
    if (!yes && !Pmr171UiApps_Up()) rs_fail(s, "no: the Settings page is not back");
}

/* prompt-any: a link's "allow control?" prompt asking (scene.c's sim_prompt) while UHSDR's menu (promptmenu)
 * or the apps grid (promptapps) is up: a short RIGHT on the radio goes to the prompt (Pmr171Oproto_PanelKey),
 * not to the screen. promptnone: no prompt, and RIGHT still moves the menu. */
extern int sim_prompt, sim_pk_calls, sim_menu_moves;
static void prompt_scene(const char* s)
{
    const int asking = strcmp(s, "promptnone") != 0, apps = !strcmp(s, "promptapps");
    sim_link_bits[0] = UA_L_UP;
    steps(100);
    Pmr171UiKeys_Event(false, KEY_MENU);   /* MENU: the apps grid */
    steps(50);
    if (!Pmr171UiApps_Up()) { fprintf(stderr, "%s: MENU: the apps grid is not up\n", s); host_exit(2); }
    if (!apps)
    {
        Pmr171UiApps_Key(UK_TURN, false, 7);   /* tile 8, SET: its group list */
        Pmr171UiApps_Key(UK_ENC, false, 0);
        steps(20);
        if (Pmr171UiApps_SetSelLabel() != NULL) { fprintf(stderr, "%s: Settings did not open on its group list\n", s); host_exit(2); }
    }
    sim_prompt = asking;
    sim_link_bits[0] = asking ? (UA_L_UP | 4) : UA_L_UP;
    sim_pk_calls = 0;
    Pmr171UiKeys_Event(false, KEY_RIGHT);
    Pmr171UiKeys_Poll();
    const char* row = apps ? NULL : Pmr171UiApps_SetSelLabel();
    const int set_ok = apps || (asking ? row == NULL : row != NULL);
    if ((asking && sim_pk_calls != 1) || !set_ok)
    {
        fprintf(stderr, "%s: RIGHT: prompt given it %d times, Settings %s\n", s, sim_pk_calls, row ? row : "on its group list");
        host_exit(2);
    }
    if (asking && !Pmr171UiApps_Up()) { fprintf(stderr, "%s: the apps screen went\n", s); host_exit(2); }
    sim_prompt = 0;
    sim_link_bits[0] = UA_L_UP;
    steps(50);
}

/* owner-asks part 2: the model question at start-up. A saved model (2) other than the board's and
 * 671 unanswered (stubs.c sim_ma_set): the question comes up by itself. modelask: the first question;
 * modelno: its No (the knob's press), the TX question; modelyes: the knob to Yes, MENU, 671 = 1;
 * modelown: No, then Yes on the TX question, 2; modelrx: No and No (the knob down and back), 3.
 * modelnone: the saved model matches (no mismatch): never asked. */
extern int sim_ma_applied;
void sim_ma_set(int on, unsigned model);
static void model_scene(const char* s)
{
    const int none = !strcmp(s, "modelnone"), ask = !strcmp(s, "modelask"), no = !strcmp(s, "modelno");
    const int want = !strcmp(s, "modelyes") ? 1 : !strcmp(s, "modelown") ? 2 : !strcmp(s, "modelrx") ? 3 : 0;
    pmr171_model_ask = 0;
    sim_ma_applied = 0;
    sim_ma_set(!none, 2u);
    steps(100);
    if (Pmr171UiApps_Up() != !none) { fprintf(stderr, "%s: question up %d\n", s, Pmr171UiApps_Up()); host_exit(2); }
    if (none || ask) return;
    if (want == 1) { Pmr171UiApps_Key(UK_TURN, false, -1); steps(10); Pmr171UiKeys_Event(false, KEY_MENU); }
    else Pmr171UiApps_Key(UK_ENC, false, 0);   /* No (the pick it starts on) */
    steps(50);
    if (want != 1)
    {
        if (!Pmr171UiApps_Up() || pmr171_model_ask != 0 || sim_ma_applied) { fprintf(stderr, "%s: after No: up %d, 671 = %u, applied %d\n", s, Pmr171UiApps_Up(), pmr171_model_ask, sim_ma_applied); host_exit(2); }
        if (no) return;
        if (want == 2) Pmr171UiApps_Key(UK_TURN, false, -1);
        else { Pmr171UiApps_Key(UK_TURN, false, -1); Pmr171UiApps_Key(UK_TURN, false, 1); }
        steps(10);
        Pmr171UiKeys_Event(false, KEY_MENU);
        steps(50);
    }
    steps(100);   /* asked once: it does not come back */
    if (Pmr171UiApps_Up() || pmr171_model_ask != want || sim_ma_applied != 1) { fprintf(stderr, "%s: up %d, 671 = %u (want %d), applied %d\n", s, Pmr171UiApps_Up(), pmr171_model_ask, want, sim_ma_applied); host_exit(2); }
}

extern uint8_t pmr171_linked_view;
/* chan-draw: the channels list over the main view, the spectrum fed. chanlist: open for 3 s; chandial: the link moves
 * the dial, the mode and the decoder under it, and a note comes; chanclose: then LEFT, the main view back whole at the
 * new dial; chansave: MENU, MENU saves the VFO in the empty slot, the line naming it. While the list is up and no key
 * comes, nothing at all may go to the panel. */
#include "keys.h"
static void chan_quiet(const char* s, int n, const char* what)
{
    const size_t r0 = rec_len;
    steps(n);
    if (rec_len != r0) { fprintf(stderr, "%s: %u bytes drawn over the open list: %s\n", s, (unsigned)(rec_len - r0) / 2u, what); host_exit(2); }
}
static void chan_key(uint8_t code) { Pmr171ChanUi_KeyEvent(KEYS_EV_SHORT, code); steps(5); }
static void chan_scene(const char* s)
{
    sim_chan_real();
    steps(100);
    Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_BAND);
    steps(5);
    chan_key(KEY_MENU);   /* world-list: My channels, the first line of the list of lists */
    if (!Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: the list did not open\n", s); host_exit(2); }
    chan_quiet(s, 300, "the spectrum running");
    if (!strcmp(s, "chanlist")) return;
    Pmr171ChanUi_FreqMoved(df.tune_new, 7132000);   /* as pmr171_oproto_glue.c's STATE_SET */
    df.tune_new = 7132000;
    UiDriver_FrequencyUpdateLOandDisplay(true);
    pmr171_ft8_mode = 3;   /* JS8: its screen would open by itself on the main view */
    chan_quiet(s, 200, "the link's dial and decoder");
    UiSpectrum_Clear();
    UiSpectrum_Init();
    chan_quiet(s, 50, "the spectrum's own clear and start");
    if (Pmr171UiModes_Up() || !Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: the list lost the screen\n", s); host_exit(2); }
    if (!strcmp(s, "chandial"))
    {
        if (!Pmr171UiKeys_PageNote("SWR trip")) { fprintf(stderr, "%s: the note left for the main screen\n", s); host_exit(2); }
        steps(50);
        return;
    }
    if (!strcmp(s, "chandialsave"))
    {
        extern uint32_t sim_chan_saved_hz;
        chan_key(KEY_MENU);   /* the name */
        chan_key(KEY_MENU);   /* done */
        if (sim_chan_saved_hz != 7132000u) { fprintf(stderr, "%s: saved %u Hz, not the dial now\n", s, (unsigned)sim_chan_saved_hz); host_exit(2); }
        return;
    }
    pmr171_ft8_mode = 0;
    chan_key(KEY_LEFT);   /* the list of lists */
    chan_key(KEY_LEFT);
    if (Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: LEFT did not close the list\n", s); host_exit(2); }
    steps(300);
}

/* world-list: the list of lists for two regions and at its end, lists, channel mode on a built-in one, and the answers */
int sim_wl_to(const char *title, const char *no);
int sim_wl_fit(void), sim_wl_state(void);
void sim_wl_full(void);
const char *sim_wl_say(void);
int sim_wl_scan(uint16_t *at);
static void wl_scene(const char* s)
{
    static const struct { const char *scene, *title, *no, *say; int go; } sc[] = {   /* go: MENU presses; say: RIGHT's (wlmenu: MENU's) answer */
        { "wlmarine", "Marine, Canada and US", "16", NULL, 1 }, { "wlunsure", "Sweden, Norway and Finland", "5", NULL, 1 },
        { "wldata", "Ships far out, text and data", "5", NULL, 1 }, { "wllong", "FRS, GMRS and its repeaters", "16", NULL, 1 },
        { "wlchan", "Marine, Canada and US", "16", NULL, 2 }, { "wllongch", "FRS, GMRS and its repeaters", "16", NULL, 2 },
        { "wlmenu", "Marine, Canada and US", "16", "Built in: ▶ copies it to edit", 2 }, { "wlcopy", "Marine, Canada and US", "16", "Copied to CH035", 2 },
        { "wlthere", "Marine, Canada and US", "16", "Already in My channels: CH035", 2 }, { "wlfull", "Marine, Canada and US", "16", "My channels is full", 2 },
        { "wllistcopy", "Marine, Canada and US", "16", "Copied to CH035", 1 }, { "wlscan", "Marine, Canada and US", "16", NULL, 2 },
    };
    sim_chan_real();
    if (!strcmp(s, "wlfull")) sim_wl_full();
    pmr171_region = !strcmp(s, "wlpageeu") ? 1 : 4;   /* IARU region 1; Canada */
    steps(100);
    Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_BAND);
    steps(5);
    if (!Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: the lists did not open\n", s); host_exit(2); }
    if (!strcmp(s, "wlpageend")) chan_key(KEY_DOWN);   /* round to the last */
    if (!strcmp(s, "wlpage") && sim_wl_fit() != 0) host_exit(2);
    if (!strncmp(s, "wlpage", 6)) { chan_quiet(s, 300, "the spectrum running"); return; }
    for (unsigned i = 0; i < sizeof sc / sizeof sc[0]; i++) {
        if (strcmp(s, sc[i].scene)) continue;
        if (!sim_wl_to(sc[i].title, sc[i].no)) { fprintf(stderr, "%s: no such channel\n", s); host_exit(2); }
        for (int k = 0; k < sc[i].go; k++) chan_key(KEY_MENU);
        if (Pmr171ChanUi_ListUp() != (sc[i].go == 1)) { fprintf(stderr, "%s: state %d\n", s, sim_wl_state()); host_exit(2); }
        steps(200);
        if (!strcmp(s, "wlscan"))   /* RIGHT held: its list scanned, more than one channel of it */
        {
            uint16_t at = 0, a2 = 0;
            Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_RIGHT);
            steps(5);
            chan_key(KEY_RIGHT);   /* a signal holds it here: on, twice; with no scan running RIGHT copies, and sim_wl_scan says no */
            int ok = sim_wl_scan(&at);
            chan_key(KEY_RIGHT);
            ok = ok && sim_wl_scan(&a2);
            if (!ok || a2 == at) { fprintf(stderr, "wlscan: no scan of the list, %x then %x\n", at, a2); host_exit(2); }
            steps(300);
        }
        if (!sc[i].say) return;
        chan_key(!strcmp(s, "wlmenu") ? KEY_MENU : KEY_RIGHT);
        if (!strcmp(s, "wlthere")) chan_key(KEY_RIGHT);
        if (strcmp(sim_wl_say(), sc[i].say)) { fprintf(stderr, "%s: said \"%s\"\n", s, sim_wl_say()); host_exit(2); }
        steps(300);   /* on the line until 4 s: a scope pass here is up to 2.5 s off */
        return;
    }
    fprintf(stderr, "%s: no such scene\n", s);
    host_exit(2);
}

/* chan-draw-2: a trip, a refused key-up and "TX is on" over each kind of page. al<page>0: the page alone; 1: the watt
 * trip, still there 3 s on; 2: the trip, the next key-up, a refusal, then a key: the page as in 0; 3: keyed to the end.
 * All 3.5 s long, so check.py compares them pixel by pixel (AL_PAGES). */
extern const char *sim_refused, *sim_tripped;
#include "pmr171_txrefuse_glue.h"   /* spur-guard: TXR_SPUR, Pmr171TxRefuse_Note */
static void al_open(const char* s, const char* page)
{
    int up = 0;
    if (!strcmp(page, "panel")) { Pmr171UiKeys_Event(false, KEY_MODE); steps(20);   /* the Modes list */ up = Pmr171UiKeys_Covers() && !Pmr171UiApps_Up(); }
    else if (!strcmp(page, "linked")) { pmr171_linked_view = 1; sim_link_bits[0] = UA_L_UP | UA_L_CONTROL; steps(150); up = Pmr171UiApps_Linked(); }
    else if (!strcmp(page, "fu")) { uint8_t why = 0; steps(100); (void)Pmr171Update_Notice(&why); up = Pmr171UiApps_Up() && sim_fu_up(); }
    else if (!strcmp(page, "list")) { sim_chan_real(); steps(100); Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_BAND); steps(5); chan_key(KEY_MENU); up = Pmr171ChanUi_ListUp(); }
    else if (!strcmp(page, "ft8")) { pmr171_ft8_mode = 1; steps(100); up = Pmr171UiModes_Up(); }
    else
    {
        steps(100);
        Pmr171UiKeys_Event(false, KEY_MENU);   /* menus: MENU pressed opens the Apps grid */
        steps(50);
        Pmr171UiApps_Key(UK_TURN, false, 7);   /* tile 8, Settings */
        Pmr171UiApps_Key(UK_ENC, false, 0);
        up = Pmr171UiApps_Up();
    }
    if (!up) { fprintf(stderr, "%s: the page is not up\n", s); host_exit(2); }
    steps(50);
}
/* keyed or not for n passes: the key loop alone, as the PTT handler would unkey a TX no PTT holds */
static void al_polls(int n, int tx)
{
    for (int i = 0; i < n; i++)
    {
        sim_ms += 10;
        ts.sysclock++;
        ts.txrx_mode = tx ? TRX_MODE_TX : TRX_MODE_RX;
        Pmr171UiKeys_Poll();
        if (sim_chan) Pmr171ChanUi_Tick();
    }
}
static void al_want(const char* s, const char* want)
{
    const char* t = Pmr171UiKeys_AlertText();
    if (want == NULL ? t != NULL : t == NULL || strcmp(t, want)) { fprintf(stderr, "%s: the line says %s, not %s\n", s, t ? t : "nothing", want ? want : "nothing"); host_exit(2); }
}
static void al_main(const char* s)   /* the page gone and the main view back: then a tenth of a second */
{
    for (int i = 0; i < 400 && (Pmr171MainView_Covered() || Pmr171UiKeys_Uncovering()); i++) steps(1);
    steps(10);
    if (Pmr171UiKeys_Covers() || Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: the page is still up\n", s); host_exit(2); }
}
static void al_scene(const char* s)
{
    static const char trip[] = "WATT PROTECTION: 24.3 W > 21 W\nTX OFF: LOWER PWR OR RAISE LIMIT", line[] = "WATT TRIP: 24.3 W > 21 W, LOWER POWER";
    if (!strncmp(s, "alheld", 6))   /* a note that is no trip waits for the pop-up's close, then its 1 s on the main view */
    {
        al_open(s, "panel");
        if (!Pmr171UiKeys_PageNote("Tune done")) { fprintf(stderr, "%s: the note left for the main screen\n", s); host_exit(2); }
        steps(50);
        al_want(s, NULL);
        Pmr171UiKeys_Event(false, KEY_MENU);   /* MENU closes a panel */
        al_main(s);
        if (strcmp(s, "alheld")) steps(150);
        return;
    }
    if (!strcmp(s, "alspur"))   /* spur-guard: the notice of a key-up refused on 10 m, on the main view; test_spur has the refusal (no RF path here, so the TX policy refuses first) */
    {
        steps(100);
        df.tune_new = 28400000;
        steps(100);
        Pmr171TxRefuse_Note(TXR_SPUR);
        steps(20);
        if (sim_refused != NULL) { fprintf(stderr, "%s: the notice was not taken\n", s); host_exit(2); }
        return;
    }
    if (!strcmp(s, "alself"))   /* the page closes by itself under a trip: the main view's note, held there too */
    {
        al_open(s, "linked");
        sim_tripped = trip;
        steps(50);
        al_want(s, line);
        sim_link_bits[0] = 0;
        steps(30);
        al_main(s);
        steps(300);
        return;
    }
    if (!strncmp(s, "almain", 6))   /* chan-draw-3: on the main view. 1: held 6 s, a tune's end waiting under it, the spectrum started again; 2: a key; 3: the next key-up */
    {
        steps(100);
        sim_tripped = trip;
        steps(300);
        if (!Pmr171UiKeys_PageNote("Tune done")) { fprintf(stderr, "%s: a 1 s note went over the trip\n", s); host_exit(2); }
        UiSpectrum_Init();   /* as a layout's change or a picture's end does */
        steps(300);
        if (!Pmr171UiKeys_TripUp()) { fprintf(stderr, "%s: the trip did not hold\n", s); host_exit(2); }
        if (!strcmp(s, "almain1")) return;
        if (!strcmp(s, "almain2")) Pmr171UiKeys_AlertKey();
        else { al_polls(20, 1); al_polls(1, 0); }
        steps(200);   /* the tune's end has its 1 s now, then the spectrum */
        return;
    }
    if (!strncmp(s, "alfulist", 8))   /* the update's question over the channels list, a key, the list back whole */
    {
        al_open(s, "list");
        if (!strstr(s, "ref"))
        {
            uint8_t why = 0;
            (void)Pmr171Update_Notice(&why);
            steps(50);
            if (!Pmr171UiApps_Up()) { fprintf(stderr, "%s: the question is not up\n", s); host_exit(2); }
            Pmr171UiKeys_Event(false, KEY_MENU);
        }
        else steps(50);
        steps(600);
        if (Pmr171UiApps_Up() || !Pmr171ChanUi_ListUp()) { fprintf(stderr, "%s: the list is not back\n", s); host_exit(2); }
        return;
    }
    const size_t n = strlen(s) - 1u;
    const char k = s[n];
    char page[12];
    snprintf(page, sizeof page, "%.*s", (int)(n - 2u), s + 2);
    al_open(s, page);
    if (k == '1' || k == '2') sim_tripped = trip;
    steps(2);
    al_want(s, k == '1' || k == '2' ? line : NULL);
    steps(98);
    const int tx = (k == '2' && strcmp(page, "list")) || k == '3';   /* the list closes at a key-up by itself (Pmr171ChanUi_Tick) */
    al_polls(20, tx);
    if (tx) al_want(s, "TX is on");
    al_polls(1, 0);
    if (tx) al_want(s, NULL);
    if (k == '2') sim_refused = "TX lock is on";
    steps(80);
    if (k == '2') { al_want(s, "TX lock is on"); Pmr171UiKeys_AlertKey(); }
    if (k == '1' && !strcmp(page, "list")) chan_quiet(s, 50, "after the trip's text"); else steps(50);
    steps(80);
    al_polls(20, k == '3');
    if (k == '1') al_want(s, line);
    if (k == '2') al_want(s, NULL);
}

static void ui_scene(const char* s)
{
    if (!strncmp(s, "al", 2)) { al_scene(s); return; }
    if (!strncmp(s, "wl", 2)) { wl_scene(s); return; }
    if (!strcmp(s, "chanlist") || !strncmp(s, "chandial", 8) || !strcmp(s, "chanclose")) { chan_scene(s); return; }   /* the others: channel mode, below */
    pmr171_linked_view = 1;   /* linked-off: the scenes as drawn with the linked view on (the setting's default is off now) */
    if (!strncmp(s, "model", 5)) { model_scene(s); return; }
    if (!strncmp(s, "prompt", 6)) { prompt_scene(s); return; }
    steps(300);   /* the key map starts; the mode's home screen opens by itself */
    if (!strncmp(s, "text", 4))
    {
        const char* t = "CQ CQ CQ DE Q9YOU Q9YOU K  Q9YOU DE Q8ABC TNX FER CALL UR RST 599 599 NAME BOB QTH TEST CITY HW COPY BK  Q8ABC DE Q9YOU R TNX BOB NAME ALEX QTH SAMPLE TOWN 73 SK";
        for (const char* c = t; *c; c++) { Pmr171UiModes_Char(*c); if ((c - t) % 60 == 59) steps(2); }
        steps(100);
    }
    else if (!strcmp(s, "declist") || !strcmp(s, "decrtty") || !strcmp(s, "decpsk") || !strcmp(s, "decam"))
    {   /* screen-fixes: a decoder's text, as the digital buffer hands it on, then the Modes list or another mode (from RTTY; decrtty from PSK) */
        const char* t = "CQ CQ DE Q7STU Q7STU K ";
        for (const char* c = t; *c; c++) UiDriver_TextMsgPutChar(*c);
        steps(100);
        if (!strcmp(s, "declist"))   /* the Modes list covers the main view on purpose (the S-meter text too): the covered-text check starts again here, so a draw over the list still fails */
        { put(REC_SCENE, 0); Pmr171UiKeys_Event(false, KEY_MODE); steps(50); }
        else
        {
            const int am = !strcmp(s, "decam");
            if (!am) ts.digital_mode = !strcmp(s, "decrtty") ? DigitalMode_RTTY : DigitalMode_BPSK;
            RadioManagement_SetDemodMode(am ? DEMOD_AM : DEMOD_DIGI);
            UiDriver_UpdateDemodSpecificDisplayAfterParamChange();
            steps(100);
        }
        for (const char* c = t; *c; c++) UiDriver_TextMsgPutChar(*c);   /* noise the decoder still turns into text */
        steps(300);
        sf_check = 1;
    }
    else if (!strcmp(s, "linked"))
    {
        sim_link_bits[0] = UA_L_UP | UA_L_CONTROL;
        steps(100);
    }
    else if (!strncmp(s, "fu", 2) || !strncmp(s, "sulink", 6)) { fu_scene(s); }
    else if (!strcmp(s, "papanel") || !strcmp(s, "papanelend"))
    {   /* pa-panel: the PA key's Power panel on the PMR-171's steps: the link's setter puts step 7, the knob +3 sets
         * step 10 (the step STATE reads, the main view's "PA L 10"), then the app's step 12 shows in the open panel */
        extern int sim_power_steps;
        sim_power_steps = 1;
        pmr171_low_power = 1u;   /* tuner-floor: any step may be set, whatever band the dial is on */
        if (!RadioManagement_SetPowerStep(7u) || RadioManagement_PowerStepSet() != 7u)
        { fprintf(stderr, "papanel: the link's setter left step %u\n", (unsigned)RadioManagement_PowerStepSet()); host_exit(2); }
        steps(50);
        Pmr171UiKeys_Event(false, KEY_PA);   /* the press: the Power panel, loaded from the step in use */
        steps(50);
        Pmr171UiKeys_Event(false, KEY_KNOB);   /* menus: the row entered; turning then steps it */
        steps(5);
        for (int i = 0; i < 3; i++) { Pmr171UiKeys_TakeTurn(1); steps(5); }
        steps(50);
        char pw[24];
        if (RadioManagement_PowerStepSet() != 10u
                || strcmp(mv_fmt_pstep(ts.power_level == PA_LEVEL_FULL, RadioManagement_PowerStep(), RadioManagement_PowerStepSet(), pw), "PA L 10") != 0)
        { fprintf(stderr, "papanel: the knob left step %u (%s)\n", (unsigned)RadioManagement_PowerStepSet(), pw); host_exit(2); }
        if (!RadioManagement_SetPowerStep(12u))   /* the app's STATE_SET, the panel still open */
        { fprintf(stderr, "papanel: the app's step refused\n"); host_exit(2); }
        steps(50);
        if (RadioManagement_PowerStepSet() != 12u) { fprintf(stderr, "papanel: step %u after the app's\n", (unsigned)RadioManagement_PowerStepSet()); host_exit(2); }
        if (!strcmp(s, "papanelend"))   /* menus: the row left, the knob to the last row: the panel scrolls */
        { Pmr171UiKeys_Event(false, KEY_KNOB); steps(5); for (int i = 0; i < 10; i++) { Pmr171UiKeys_TakeTurn(1); steps(5); } steps(50); }
    }
    else if (!strcmp(s, "menudir"))
    {   /* menus (the owner, 21 Dec 2026): MENU pressed opens the Apps grid, MENU held what every key does */
        steps(50);
        Pmr171UiKeys_Event(false, KEY_MENU);
        steps(50);
        if (!Pmr171UiApps_Up()) { fprintf(stderr, "menudir: MENU: the apps grid is not up\n"); host_exit(2); }
        Pmr171UiKeys_Event(true, KEY_MENU);
        steps(100);
        if (Pmr171UiApps_Up() || Pmr171UiKeys_Covers()) { fprintf(stderr, "menudir: the grid did not close\n"); host_exit(2); }
        Pmr171UiKeys_Event(true, KEY_MENU);
        steps(50);
        size_t n = 0;
        const mv_key_t* k = Pmr171UiKeys_Bar(&n);
        if (Pmr171UiApps_Up() || !Pmr171UiKeys_Covers() || n != 2 || strcmp(k[1].key, "MENU") || strcmp(k[1].what, "close"))
        { fprintf(stderr, "menudir: MENU held: the key directory is not up\n"); host_exit(2); }
    }
    else if (!strcmp(s, "bandtip") || !strcmp(s, "bandfirst") || !strcmp(s, "bandlist"))
    {   /* fix-359: the first Band list since power-on names the way into channel mode on its key line. fix-359-2:
         * bandlist, the list after it; bandtip, on through the hold: a channel picked, then A/B and the main screen again */
        extern void sim_chan_key(uint8_t code, int is_long);
        extern void sim_chan_turn(int d);
        extern const char* sim_chan_line(void);
        steps(50);
        Pmr171UiKeys_Event(false, KEY_BAND);
        steps(200);
        size_t n = 0;
        const mv_key_t* k = Pmr171UiKeys_Bar(&n);
        const unsigned cw = Pmr171Font_Width("0000000000000000", P171_FONT_14B) / 16 + 1;
        if (n != 3 || strcmp(k[2].key, "hold BAND") || !Pmr171MainView_KeyBarOn() || mv_keys_gap(k, n, cw, Pmr171MainView_Layout()->pad, 320u) == 0)
        { fprintf(stderr, "bandtip: hold BAND is not on the key line\n"); host_exit(2); }
        if (strcmp(k[0].what, "go") || strcmp(k[1].what, "back")) { fprintf(stderr, "bandtip: the way out is not on the key line\n"); host_exit(2); }
        if (!strcmp(s, "bandlist"))
        {
            Pmr171UiKeys_Event(false, KEY_BAND);
            steps(100);
            Pmr171UiKeys_Event(false, KEY_BAND);
            steps(200);
            k = Pmr171UiKeys_Bar(&n);
            if (n != 3 || strcmp(k[1].what, "go") || strcmp(k[2].what, "back") || mv_keys_gap(k, n, cw, Pmr171MainView_Layout()->pad, 320u) == 0)
            { fprintf(stderr, "bandlist: the key line does not say go and back\n"); host_exit(2); }
        }
        if (!strcmp(s, "bandtip"))
        {
            Pmr171UiKeys_Event(true, KEY_BAND);
            steps(50);
            if (!Pmr171ChanUi_ListUp()) { fprintf(stderr, "bandtip: BAND held: no channels list\n"); host_exit(2); }
            if (Pmr171UiKeys_Covers()) { fprintf(stderr, "bandtip: BAND held: the Band list is still open underneath\n"); host_exit(2); }
            sim_chan_key(KEY_MENU, false);       /* world-list: My channels */
            sim_chan_turn(-3);
            sim_chan_key(KEY_MENU, false);   /* channel mode on CH001 */
            steps(2000);
            k = Pmr171UiKeys_Bar(&n);
            if (Pmr171UiKeys_Covers() || strncmp(sim_chan_line(), "CH001 SIMPLEX", 13) || n != 4 || strcmp(k[3].what, "VFO"))
            { fprintf(stderr, "bandtip: not channel mode on CH001 over a free spectrum\n"); host_exit(2); }
            sim_chan_key(KEY_AB, false);
            steps(2000);
            k = Pmr171UiKeys_Bar(&n);
            if (Pmr171UiKeys_Covers() || Pmr171UiKeys_TakeTurn(1) || n != 4 || strcmp(k[0].what, "hold: keys"))
            { fprintf(stderr, "bandtip: A/B: the knob does not tune, or the main key line is not back\n"); host_exit(2); }
        }
    }
    else if (!strcmp(s, "keepdial"))
    {   /* fix-359-2 (the owner, 23 Dec 2026): FT8's tile from 7.150, then USB picked: the dial stays on 7.074 and the main
         * screen says so; AM picked next says nothing. Then the same again, to end on the note for the image. */
        for (int visit = 0; visit < 2; visit++)
        {
            df.tune_new = 7150000u;
            UiDriver_FrequencyUpdateLOandDisplay(true);
            steps(20);
            Pmr171UiKeys_Event(false, KEY_MENU);
            steps(50);
            if (visit == 0) Pmr171UiApps_Key(UK_TURN, false, 10);   /* tile 11: FT8; the grid keeps it */
            Pmr171UiApps_Key(UK_ENC, false, 0);
            steps(100);
            if (Pmr171ModeKey_Now() != UK_MD_FT8 || df.tune_new != 7074000u || !Pmr171UiModes_Up()) mode_fail(s, "the tile: not FT8 on 7.074");
            for (int pick = 0; pick < 2 - visit; pick++)
            {
                const unsigned to = pick ? UK_MD_AM : UK_MD_USB;
                const int d = (int)uk_mode_row(to) - (int)uk_mode_row(Pmr171ModeKey_Now());
                Pmr171UiKeys_Event(false, KEY_MODE);
                steps(50);
                for (int i = 0; i < (d < 0 ? -d : d); i++) { Pmr171UiKeys_TakeTurn(d < 0 ? -1 : 1); steps(5); }
                Pmr171UiKeys_Event(false, KEY_MENU);
                steps(200);
                if (Pmr171ModeKey_Now() != to || df.tune_new != 7074000u || Pmr171UiModes_Up()) mode_fail(s, "the picked mode is not on 7.074");
                const char* const m = Pmr171UiKeys_Message();
                if (pick ? m != NULL : m == NULL || strcmp(m, "stays on 7.074.000") != 0) mode_fail(s, pick ? "the note came twice" : "no note that the dial stays");
            }
        }
        for (int i = 0; i < 10; i++) { Pmr171UiKeys_Stays(df.tune_new); steps(200); }   /* checked above; kept up past its 5 s for the image: it is drawn with a whole scope frame */
    }
    else if (!strcmp(s, "chanclear"))
    {   /* fix-359-2: Clear's question on the longest channel number: whole on the screen, and only MENU and LEFT answer it */
        extern void sim_chan_key(uint8_t code, int is_long);
        extern void sim_chan_turn(int d);
        extern void sim_chan_long(void);
        extern const char* sim_chan_line(void);
        steps(50);
        Pmr171UiApps_RowSet(ST_R_TXLOCK, 0);
        sim_chan_long();
        Pmr171UiKeys_Event(true, KEY_BAND);
        steps(20);
        sim_chan_key(KEY_MENU, false);       /* world-list: My channels */
        sim_chan_turn(-4);                   /* from the first empty line back past CH001 to CH1000 */
        sim_chan_key(KEY_MENU, false);       /* channel mode, */
        sim_chan_key(KEY_MENU, false);       /* its menu, */
        sim_chan_turn(-1);                   /* the last row: Clear */
        sim_chan_key(KEY_MENU, false);
        sim_chan_key(KEY_UP, false);         /* no answer */
        steps(2000);
        const unsigned w = Pmr171Font_Width(sim_chan_line(), P171_FONT_16), wl = Pmr171Font_Width("Save over CH1000? MENU yes, LEFT no", P171_FONT_13);
        if (strcmp(sim_chan_line(), "Clear CH1000? MENU yes, LEFT no")) { fprintf(stderr, "chanclear: the line is \"%s\"\n", sim_chan_line()); host_exit(2); }
        if (Pmr171MainView_Layout()->pad + w > 320u || 4u + wl > 320u) { fprintf(stderr, "chanclear: a question is cut: %u, in the list %u px\n", w, wl); host_exit(2); }
    }
    else if (!strncmp(s, "chan", 4))
    {   /* menus: channel mode's line and key line, from the real chanui over three made-up channels (stubs.c) */
        extern void sim_chan_key(uint8_t code, int is_long);
        extern void sim_chan_scan(uint32_t hz);
        extern void sim_chan_turn(int d);
        steps(50);
        Pmr171UiApps_RowSet(ST_R_TXLOCK, 0);   /* as txoffnote: a tester build starts with it on */
        sim_chan_key(KEY_BAND, true);    /* the list on its first empty line, up three to CH001, MENU: channel mode on it */
        sim_chan_key(KEY_MENU, false);       /* world-list: My channels */
        sim_chan_turn(-3);
        sim_chan_key(KEY_MENU, false);
        steps(20);
        if (!strcmp(s, "chansave")) sim_chan_key(KEY_RIGHT, false);
        if (!strcmp(s, "chanscan")) { sim_chan_key(KEY_RIGHT, true); sim_chan_scan(145500000u); }
        steps(2000);   /* past a whole scope frame: the channel line is drawn with one */
        size_t n = 0;
        const mv_key_t* k = Pmr171UiKeys_Bar(&n);
        const char* want = !strcmp(s, "chansave") ? "save here" : !strcmp(s, "chanscan") ? "up" : "save";
        if (Pmr171UiKeys_Message() != NULL || Pmr171UiKeys_Notice() != NULL) { fprintf(stderr, "%s: a note lies over the channel line\n", s); host_exit(2); }
        if (n < 3 || strcmp(k[1].what, want) || !Pmr171MainView_KeyBarOn()) { fprintf(stderr, "%s: the key line is not channel mode's\n", s); host_exit(2); }
        const unsigned cw = Pmr171Font_Width("0000000000000000", P171_FONT_14B) / 16 + 1;   /* as keybar_draw: every pair shows, A/B VFO last on a channel */
        if (mv_keys_gap(k, n, cw, Pmr171MainView_Layout()->pad, 320u) == 0 || (strcmp(s, "chanscan") && strcmp(k[n - 1].what, "VFO")))
        { fprintf(stderr, "%s: a pair of the key line is cut, or A/B VFO is missing\n", s); host_exit(2); }
        if (!strcmp(s, "chanout"))
        {   /* A/B: the VFO, and the main screen's key line again */
            sim_chan_key(KEY_AB, false);
            steps(2000);
            k = Pmr171UiKeys_Bar(&n);
            if (n != 4 || strcmp(k[0].what, "hold: keys")) { fprintf(stderr, "chanout: the main key line is not back\n"); host_exit(2); }
        }
    }
    else if (!strcmp(s, "palow"))
    {   /* tuner-floor: with the Low power row on, step 3 is kept and used; the row off: the tuner's lowest step is used
         * and shown, step 3 still kept. The row on again, the Power panel opens with no note; its row entered and turned
         * down once says what the power is too low for, on the key hints' line (watts-screen: said as the power is set). */
        extern int sim_power_steps, sim_watts;
        sim_power_steps = 1;
        sim_watts = 1;
        pmr171_pwr_by = 1;
        /* fix-364: the board and power range the floor was measured on; the sim reads no expanders */
        pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a };
        pmr171_low_power = 0u;
        (void)Pmr171Tuner_Tick(200000u);   /* the glue finds its layout, as at the radio's start */
        const unsigned fl = Pmr171Tuner_PowerFloor();
        pmr171_low_power = 1u;
        if (fl <= 3u || Pmr171Tuner_PowerFloor() != 0u || !RadioManagement_SetPowerStep(3u) || RadioManagement_PowerStepShown() != 3u)
        { fprintf(stderr, "palow: floor %u, step %u shown with Low power on\n", fl, (unsigned)RadioManagement_PowerStepShown()); host_exit(2); }
        pmr171_low_power = 0u;
        if (RadioManagement_PowerStepShown() != fl || RadioManagement_PowerStepSet() != 3u)
        { fprintf(stderr, "palow: row off: step %u shown, %u kept, floor %u\n", (unsigned)RadioManagement_PowerStepShown(),
                  (unsigned)RadioManagement_PowerStepSet(), fl); host_exit(2); }
        pmr171_low_power = 1u;
        Pmr171UiKeys_Event(false, KEY_PA);
        steps(50);
        if (Pmr171UiKeys_Message() != NULL) { fprintf(stderr, "palow: '%s' said with nothing set\n", Pmr171UiKeys_Message()); host_exit(2); }
        Pmr171UiKeys_Event(false, KEY_KNOB);
        steps(5);
        Pmr171UiKeys_TakeTurn(-1);
        steps(50);
        if (RadioManagement_PowerStepSet() != 2u) { fprintf(stderr, "palow: step %u after a turn down from 3\n", (unsigned)RadioManagement_PowerStepSet()); host_exit(2); }
        const char* n = Pmr171Tuner_PowerNote();
        const char* m = Pmr171UiKeys_Message();
        if (n == NULL || m == NULL || strcmp(m, n) != 0)
        { fprintf(stderr, "palow: the note '%s', the panel says '%s'\n", n ? n : "none", m ? m : "nothing"); host_exit(2); }
    }
    else if (!strncmp(s, "pafloor", 7))
    {   /* watts-screen: the Power panel at the tuner's lowest step, turned down once: one step less, the key line says what it is too low for.
         * pafloortx: then a refused auto tune's note, as the main loop hands it on (this image's relays are off, so no tune starts here).
         * pafloorend: the 5 s over with Key labels hidden: the line is black again (fix-364d) */
        extern int sim_power_steps, sim_watts;
        sim_power_steps = 1;
        sim_watts = 1;
        pmr171_pwr_by = 1;
        pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a };
        pmr171_low_power = 0u;
        (void)Pmr171Tuner_Tick(200000u);
        const unsigned fl = Pmr171Tuner_PowerFloor();
        (void)RadioManagement_SetPowerStep((uint8_t)fl);
        steps(50);
        Pmr171UiKeys_Event(false, KEY_PA);
        steps(50);
        Pmr171UiKeys_Event(false, KEY_KNOB);   /* menus: the row entered; turning then steps it */
        steps(5);
        Pmr171UiKeys_TakeTurn(-1);
        steps(50);
        const char* m = Pmr171UiKeys_Message();
        if (fl < 2u || RadioManagement_PowerStepShown() != fl - 1u || RadioManagement_PowerStepSet() != fl - 1u || Pmr171Tuner_PowerNote() == NULL || m == NULL || strcmp(m, Pmr171Tuner_PowerNote()) != 0)
        { fprintf(stderr, "pafloor: floor %u, step %u kept, the panel says '%s'\n", fl, (unsigned)RadioManagement_PowerStepSet(), m ? m : "nothing"); host_exit(2); }
        if (!strcmp(s, "pafloorend"))
        {
            pmr171_key_labels = 0;
            steps(520);
            if (Pmr171UiKeys_Message() != NULL) { fprintf(stderr, "pafloorend: the note is still set\n"); host_exit(2); }
        }
        if (!strcmp(s, "pafloortx"))
        {
            if (!Pmr171UiKeys_PanelNote("Tune needs 5 W: see Watt protection")) { fprintf(stderr, "pafloortx: no panel took the note\n"); host_exit(2); }
            steps(50);
        }
    }
    else if (!strncmp(s, "watt", 4))
    {   /* watts-screen: the Power panel in watts. wattpa: 5 W. wattlow: turned down from 0.7 to 0.5 W, with the line under the
         * protections' limits. wattmax: 20 W asked on a band that gives 15. wattmain: the main screen at 5 W: beside a 3.2k
         * filter there is no room for "AGC-S" and the power, and the power stays. wattnear: the dial then goes over 20 m's
         * upper edge, and the words with it, "about" shortened to "~" for the room. wattnearp: the panel there. wattstep: a band
         * with no table, its row entered: the longest words, in the edit marks */
        extern int sim_power_steps, sim_watts;
        extern uint16_t sim_most_dw;
        extern const char *sim_no_watts;
        const int low = !strcmp(s, "wattlow"), step = !strcmp(s, "wattstep"), near = !strncmp(s, "wattnear", 8),
                  panel = strcmp(s, "wattmain") != 0 && strcmp(s, "wattnear") != 0;
        sim_power_steps = 1;
        sim_watts = !step;
        sim_no_watts = step ? "not measured" : NULL;
        sim_most_dw = 150u;
        pmr171_pwr_by = 0;
        pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a };
        pmr171_low_power = 1u;
        (void)Pmr171Tuner_Tick(200000u);
        (void)RadioManagement_SetPowerStep(14u);
        pmr171_pwr_w = step ? 0u : low ? 7u : !strcmp(s, "wattpa") || near || !panel ? 50u : 200u;
        const size_t top = rec_len;
        Pmr171MainView_Refresh();       /* as UiDriver_DisplayPowerLevel, which a power set on the radio calls: only that and a few others draw the strip */
        steps(50);
        if (!panel && (!printed(top, "PA 5W") || printed(top, "AGC-S"))) { side_texts(top); fprintf(stderr, "%s: the top line has no power, or the AGC word\n", s); host_exit(2); }
        if (near)
        {
            const size_t over = rec_len;
            df.tune_new = 14352000;
            steps(50);
            Pmr171MainView_TunerIcon();         /* as the end of each Pmr171Tuner_Tick, which stops early here: no tuner on this board row */
            steps(50);
            if (!printed(over, "PA ~5W") || printed(over, "AGC-S")) { side_texts(over); fprintf(stderr, "%s: the dial over the edge, and the top line not drawn again\n", s); host_exit(2); }
        }
        if (panel) Pmr171UiKeys_Event(false, KEY_PA);
        steps(50);
        if (low || step) Pmr171UiKeys_Event(false, KEY_KNOB);
        steps(5);
        if (low) Pmr171UiKeys_TakeTurn(-1);
        steps(50);
        const char* m = Pmr171UiKeys_Message();
        char t[20];
        const char* w = Pmr171UiKeys_PwrText(t, sizeof t);
        const char* want = step ? NULL : low ? "0.5W" : near ? "about 5W" : !strcmp(s, "wattpa") || !panel ? "5W" : "15W MAX";
        if ((w == NULL) != (want == NULL) || (w != NULL && strcmp(w, want) != 0) || (m != NULL) != low
                || (low && strstr(m, "no SWR trip or auto tune") == NULL))
        { fprintf(stderr, "%s: the power reads '%s', the panel says '%s'\n", s, w ? w : "a step", m ? m : "nothing"); host_exit(2); }
        if (m != NULL) fprintf(stderr, "%s: '%s'\n", s, m);
    }
    else if (!strcmp(s, "txnoaudio"))
    {   /* mute-wait: the audio interrupt stopped: a key-up is refused and an unkey still ends in receive, neither waiting for good */
        extern int sim_audio_stopped, sim_power_steps, sim_rfp_tables;
        extern uint8_t sim_txr;
        pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, 2 };   /* as in the sweep's scenes: else refused before the switch */
        pmr171_txcal.ok = 1; pmr171_txcal.range = 0;
        sim_power_steps = sim_rfp_tables = 1;
        for (int k = 1; k >= 0; k--)
        {
            ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS;
            sim_audio_stopped = k == 0;
            sim_txr = 0;
            uint32_t t0 = sim_ms;
            RadioManagement_SwitchTxRx(TRX_MODE_TX, false);
            if (ts.txrx_mode != (k ? TRX_MODE_TX : TRX_MODE_RX) || sim_txr != (k ? 0 : TXR_NO_CLOCK) || sim_ms - t0 > 50u)
            { fprintf(stderr, "txnoaudio: key-up %d: mode %u, refused %u, %u ms\n", k, ts.txrx_mode, sim_txr, (unsigned)(sim_ms - t0)); host_exit(2); }
            if (k == 0) { sim_refused = txr_text((txr_reason_t)sim_txr); break; }
            sim_audio_stopped = 1;
            t0 = sim_ms;
            RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
            if (ts.txrx_mode != TRX_MODE_RX || sim_ms - t0 < 10u || sim_ms - t0 > 50u)
            { fprintf(stderr, "txnoaudio: unkey: mode %u, %u ms\n", ts.txrx_mode, (unsigned)(sim_ms - t0)); host_exit(2); }
        }
        sim_audio_stopped = 0;
        steps(50);
    }
    else if (!strcmp(s, "cwstored"))
    {   /* fix-364c: another panel's note, whole on the line: CW keyer, Break-in changed (fix-364d: its text shortened to fit) */
        Pmr171UiKeys_OpenPanel(UK_P_CW);
        steps(50);
        for (int i = 0; i < 3; i++) { Pmr171UiKeys_Event(false, KEY_DOWN); steps(5); }
        put(REC_SCENE, 0);   /* the rows the moves drew again are meant: the covered-text check starts again here */
        Pmr171UiKeys_Event(false, KEY_KNOB);   /* menus: the row entered; turning then steps it */
        steps(5);
        Pmr171UiKeys_TakeTurn(1);
        steps(50);
        if (Pmr171UiKeys_Message() == NULL) { fprintf(stderr, "cwstored: no note\n"); host_exit(2); }
    }
    else if (!strcmp(s, "txoffnote"))
    {   /* keys-ind: PA held turns TX off through the TX lock row; the notice stays after the AF panel opens and
         * closes. Held again: TX on, the notice gone; held a third time to end on the notice for the image.
         * keys-ind-2: TX on and the volume above 0 to start; a tester build starts with TX lock on (pmr171_release.h) */
        Pmr171UiApps_RowSet(ST_R_TXLOCK, 0);
        Pmr171Cat_RxSet(RXP_SVOL, 12);
        steps(50);
        Pmr171UiKeys_Event(true, KEY_PA);
        steps(50);
        const char* n = Pmr171UiKeys_Notice();
        if (Pmr171UiApps_RowGet(ST_R_TXLOCK) != 1 || n == NULL || strcmp(n, UK_NOTE_TX) != 0)
        { fprintf(stderr, "txoffnote: TX lock %d, notice %s\n", (int)Pmr171UiApps_RowGet(ST_R_TXLOCK), n ? n : "none"); host_exit(2); }
        Pmr171UiKeys_Event(false, KEY_AF);
        steps(50);
        Pmr171UiKeys_Event(true, KEY_MENU);   /* menus: held, back to the main screen */
        steps(200);
        n = Pmr171UiKeys_Notice();
        if (n == NULL || strcmp(n, UK_NOTE_TX) != 0) { fprintf(stderr, "txoffnote: gone after the panel\n"); host_exit(2); }
        Pmr171UiKeys_Event(true, KEY_PA);
        steps(50);
        if (Pmr171UiApps_RowGet(ST_R_TXLOCK) != 0 || Pmr171UiKeys_Notice() != NULL) { fprintf(stderr, "txoffnote: TX on not taken\n"); host_exit(2); }
        Pmr171UiKeys_Event(true, KEY_PA);
        steps(200);
    }
    else if (!strcmp(s, "mutenote"))
    {   /* keys-ind: volume 12, AF held mutes (volume 0), held again back to 12; then the volume set to 0
         * (as the AF panel or CAT sets it) is muted too, and the notice stays. keys-ind-2: TX on to start */
        Pmr171UiApps_RowSet(ST_R_TXLOCK, 0);
        Pmr171Cat_RxSet(RXP_SVOL, 12);
        steps(50);
        Pmr171UiKeys_Event(true, KEY_AF);
        steps(50);
        const char* n = Pmr171UiKeys_Notice();
        if (Pmr171Cat_RxGet(RXP_SVOL) != 0 || n == NULL || strcmp(n, UK_NOTE_MUTE) != 0)
        { fprintf(stderr, "mutenote: volume %d, notice %s\n", (int)Pmr171Cat_RxGet(RXP_SVOL), n ? n : "none"); host_exit(2); }
        Pmr171UiKeys_Event(true, KEY_AF);
        steps(50);
        if (Pmr171Cat_RxGet(RXP_SVOL) != 12 || Pmr171UiKeys_Notice() != NULL)
        { fprintf(stderr, "mutenote: unmute left volume %d\n", (int)Pmr171Cat_RxGet(RXP_SVOL)); host_exit(2); }
        Pmr171Cat_RxSet(RXP_SVOL, 0);
        steps(200);
        n = Pmr171UiKeys_Notice();
        if (n == NULL || strcmp(n, UK_NOTE_MUTE) != 0) { fprintf(stderr, "mutenote: volume 0 not muted\n"); host_exit(2); }
    }
    else if (!strcmp(s, "bothnote"))
    {   /* keys-ind-2: TX off and muted at once: the combined notice, on one line inside the screen's 320 px
         * (the alert line starts at the layout's pad, in MV_F_ALERT, P171_FONT_16: pmr171_mainview_glue.c) */
        Pmr171UiApps_RowSet(ST_R_TXLOCK, 1);
        Pmr171Cat_RxSet(RXP_SVOL, 0);
        steps(200);
        const char* n = Pmr171UiKeys_Notice();
        if (n == NULL || strcmp(n, UK_NOTE_BOTH) != 0) { fprintf(stderr, "bothnote: notice %s\n", n ? n : "none"); host_exit(2); }
        const unsigned w = Pmr171MainView_Layout()->pad + Pmr171Font_Width(n, P171_FONT_16);
        if (w > 320u) { fprintf(stderr, "bothnote: the notice ends at %u, past 320\n", w); host_exit(2); }
    }
    else if (!strncmp(s, "rs", 2)) { rs_scene(s); }
    else if (!strncmp(s, "modes", 5))
    {
        const int hide = !strcmp(s, "modeshide");   /* mode-list-hide: CW and Digital on Mode off */
        if (hide) ts.demod_mode_disable |= DEMOD_CW_DISABLE | DEMOD_DIGI_DISABLE;
        const size_t from = rec_len;
        Pmr171UiKeys_Event(false, KEY_MODE);   /* MODE: the Modes list, on the mode in use */
        steps(50);
        if (hide) modes_hide_check(from);
        if (!strcmp(s, "modesdigi"))   /* DIGI heard: the knob down to the last row, JS8, so the 12-row list scrolls */
        {
            for (int i = 0; i < 6; i++) { Pmr171UiKeys_TakeTurn(1); steps(5); }
            steps(50);
        }
    }
    else if (!strcmp(s, "digipage"))
    {
        Pmr171UiKeys_Event(true, KEY_MODE);   /* hold MODE: the mode's settings page */
        steps(50);
    }
    else if (!strcmp(s, "digimain")) { steps(50); }
    else if (!strcmp(s, "rxmark") || !strcmp(s, "txmark"))   /* tx-indicator: the strip's red TX mark in TX, none in RX */
    {
        const int tx = s[0] == 't';
        if (tx)
        {
            ts.txrx_mode = TRX_MODE_TX;   /* as the TX switch leaves it; the switch itself isn't run here */
            Pmr171MainView_MeterMode(true);
            put(REC_SCENE, 0);
        }
        steps(2);   /* under the PTT release's 30 ms debounce: TX stays on */
        mv_box_t b;
        const bool drawn = Pmr171MainView_TxMark(&b);
        const unsigned red = (unsigned)mv_rgb565(Pmr171MainView_Layout()->col->red);
        fprintf(man, "# txmark %d drawn %d box %u %u %u %u\n", tx, (int)drawn, b.x, b.y, b.w, b.h);
        if (drawn != (bool)tx || b.w == 0) { area("txmark", 0, 0, 1, 1, 2); }   /* the mark's state wrong: fails */
        if (tx)
        {
            fprintf(man, "some txmark %u %u %u %u %04X 10\n", b.x, b.y, b.w, b.h, red);   /* "TX" in the strip font leaves 15 pixels of the exact red (the rest anti-aliased); none when absent */
            fprintf(man, "only txmark %u %u %u %u %04X %04X\n", b.x, b.y, b.w, b.h, red,
                    (unsigned)mv_rgb565(Pmr171MainView_Layout()->col->strip));
        }
        else
        {
            fprintf(man, "none %u %u %u %u %04X\n", b.x, b.y, b.w, b.h, red);
        }
        ts.txrx_mode = TRX_MODE_RX;   /* the scene's end checks run on the receive screen's state */
    }
    else if (!strncmp(s, "txread", 6))   /* tx-readout: the watts and SWR; the other VFO, or in split the TX one, stays */
    {
        const mv_layout_t* m = Pmr171MainView_Layout();
        const int split = !strcmp(s, "txreadsplit");
        const unsigned rw = (unsigned)Pmr171Font_Width("000000000000000", P171_FONT_16B);
        if (split) { ts.vfo_mem_mode |= VFO_MEM_MODE_SPLIT; }
        Pmr171MainView_MeterMode(true);
        put(REC_SCENE, 0);
        Pmr171MainView_TxInfo(0.01f, 1.0f);    /* "0.0 W SWR --" */
        steps(30);
        Pmr171MainView_TxInfo(16.2f, NAN);     /* wider and narrower values, each over the last with no clear */
        steps(30);
        Pmr171MainView_TxInfo(99.9f, 14.0f);
        steps(30);
        Pmr171MainView_TxInfo(16.2f, 1.3f);
        steps(5);
        area("txright", m->step_x, 55, rw, 17, 350);
        fprintf(man, "only txright %u 54 %u 20 %04X 0000\n", m->step_x, rw, (unsigned)mv_rgb565(m->col->fg));
        fprintf(man, "most txgap %u 54 %u 20 0\n", m->step_x + rw, m->vfo.x + m->vfo.w - m->step_x - rw);   /* no S label left */
        area("txvfo", m->vfo.x, 54, m->step_x - m->vfo.x, 18, 250);
        fprintf(man, "only txvfo %u 54 %u 20 %04X 0000\n", m->vfo.x, m->step_x - m->vfo.x, (unsigned)mv_rgb565(split ? m->col->amb : m->col->dim));
    }
    else if (!strcmp(s, "txback") || !strcmp(s, "rxback"))   /* tx-readout: after a key-up the top rows are as with none (check.py FU_SAME) */
    {
        const int key = s[0] == 't';
        if (key) { Pmr171MainView_MeterMode(true); put(REC_SCENE, 0); }
        for (int i = 0; i < 5; i++) { if (key) { Pmr171MainView_TxInfo(99.9f - (float)i, 14.0f); } steps(30); }
        if (key) { Pmr171MainView_MeterMode(false); }
        steps(30);
    }
    else if (!strcmp(s, "txmeter"))   /* smeter-fix: the bar as on transmit, red forward power on a 0-25 W scale; the S-meter must not draw over it */
    {
        Pmr171MainView_MeterMode(true);
        put(REC_SCENE, 0);   /* the covered-text check starts again on the TX scale */
        Pmr171MainView_TxPower(10.0f);
        steps(30);
        Pmr171MainView_TxPower(12.5f);
        steps(30);
    }
    else if (strncmp(s, "ft8", 3) && strncmp(s, "js8", 3) && strncmp(s, "dec", 3) && strncmp(s, "wspr", 4) && strncmp(s, "pick", 4))
    {
        Pmr171UiKeys_Event(false, KEY_MENU);   /* MENU on the main screen: the apps grid */
        steps(50);
        if (strcmp(s, "apps"))
        {
            if (!strncmp(s, "vswr", 4)) { if (!strcmp(s, "vswr2m")) sim_sweep(0, 144000000u, 146000000u); else if (!strcmp(s, "vswrdone") || !strcmp(s, "vswrlive") || !strcmp(s, "vswrbad")) { if (!strcmp(s, "vswrbad")) { sim_sweep_dip = 2.6f; sim_sweep_ends_x = 12.0f; } sim_sweep(!strcmp(s, "vswrlive"), 14000000u, 14350000u); } Pmr171UiApps_Key(UK_NUM, false, 6);
                if (!strcmp(s, "vswrup") || !strcmp(s, "vswrstep") || !strcmp(s, "vswrtrip") || !strcmp(s, "vswrnone")) sim_sweep_ends(s); }   /* the grid's number key 6: VSWR */
            else { sim_gps_fix = !strcmp(s, "gps") || !strcmp(s, "gpsrun") || !strcmp(s, "gpscompass"); sim_gps_compass = !strcmp(s, "gpscompass"); sim_hop = !strcmp(s, "hfss") || !strcmp(s, "hfssrun") ? 2 : !strcmp(s, "hfssnosync") ? 1 : !strcmp(s, "hfsschan") ? 3 : 0; sim_aprs = !strncmp(s, "aprs", 4) && strcmp(s, "aprsnone"); Pmr171UiApps_Key(UK_TURN, false, !strcmp(s, "tiletext") ? 11 : !strncmp(s, "set", 3) ? 7 : !strncmp(s, "keys", 4) ? 12 : !strncmp(s, "about", 5) ? 8 : !strncmp(s, "gps", 3) ? 2 : !strncmp(s, "hfss", 4) ? 3 : !strncmp(s, "radio", 5) ? 13 : !strncmp(s, "music", 5) ? 4 : !strncmp(s, "keyer", 5) ? 14 : !strncmp(s, "acall", 5) ? 1 : !strncmp(s, "aprs", 4) ? 6 : 9); Pmr171UiApps_Key(UK_ENC, false, 0);
                   if (!strcmp(s, "aprsdetail")) { Pmr171UiApps_Key(UK_TURN, false, 2); Pmr171UiApps_Key(UK_ENC, false, 0); }
                   if (!strcmp(s, "aprsmsgs")) Pmr171UiApps_Key(UK_NUM, false, 1);
                   if (!strcmp(s, "radiopre")) Pmr171UiApps_Key(UK_NUM, true, 1);   /* a long 1: the station stored on preset 1 too */
                   if (!strcmp(s, "gpsrun") || !strcmp(s, "hfssrun") || !strcmp(s, "musicrun")) steps(120);   /* redraw-fix: past the timed redraw (GPS 1 s, HFSS and MUSIC 500 ms): it must leave the key line (rows 224-239) alone */
                   if (!strcmp(s, "aprsrun")) { sim_aprs_heard(); steps(120); }   /* redraw-fix: a new station files, the list redraws within a second (the key line shows 5 s after a key, the 10 s redraw comes too late to cover it) */
                   if (!strcmp(s, "acallrun"))   /* acall-2: CW, slot 1 a made-up text, COUNT 3, key 1, then a second into its DELAY */
                   { ts.dmod_mode = DEMOD_CW; (void)Pmr171Acall_SetText(0, "CQ CQ DE TEST K"); Pmr171Acall_Set(1, 3); Pmr171UiApps_Key(UK_NUM, false, 1); steps(100); }
                   if (!strcmp(s, "acallhell"))   /* the same on HELL, the radio on Feld Hell in USB, TX lock off, its model and filters known: else every send is refused */
                   { extern int sim_rfp_tables; sim_rfp_tables = 1; ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS; pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a }; ts.dmod_mode = DEMOD_USB; pmr171_decoder = 4u; Pmr171Acall_Set(0, 3); (void)Pmr171Acall_SetText(0, "CQ CQ DE TEST K"); Pmr171Acall_Set(1, 3); Pmr171UiApps_Key(UK_NUM, false, 1); char l[2][48]; Pmr171Acall_Line(11, l[0], sizeof l[0]); steps(100); Pmr171Acall_Line(11, l[1], sizeof l[1]);
                     if (!Pmr171Acall_Running()) { fprintf(stderr, "acallhell: not running, it says \"%s\", then \"%s\"\n", l[0], l[1]); host_exit(2); } } }   /* tiles 8 (SET), 13 (KEYS), 9 (ABOUT) and 10 (LINKS): the knob, then a press */
            if (!strcmp(s, "keysentry") || !strcmp(s, "keysmake"))   /* slot 1, the passphrase field, five test letters */
            {
                Pmr171UiApps_Key(UK_ENC, false, 0);
                Pmr171UiApps_Key(UK_UD, false, -1);
                for (int k = 8; k > 3; k--) Pmr171UiApps_Key(UK_NUM, false, k);
                if (!strcmp(s, "keysmake")) Pmr171UiApps_Key(UK_MENU, false, 0);
            }
            if (!strcmp(s, "set")) { set_write_check(); set_help_walk(); }
            if (!strcmp(s, "setchlev") || !strcmp(s, "sethopch"))   /* stock-chan-gps: Channel levels; hopping through the stored channels in order */
            {
                extern uint8_t pmr171_hop_set, pmr171_hop_pattern;
                const unsigned row = !strcmp(s, "setchlev") ? ST_R_CHAN_LEVELS : ST_R_HOP_SET;
                if (row != ST_R_CHAN_LEVELS) pmr171_hop_set = pmr171_hop_pattern = 1;
                for (unsigned g = 0; g < ST_GROUPS; g++)
                {
                    uint16_t a[ST_ROWS];
                    const unsigned n = st_rows(g, ST_M_PMR171, a, ST_ROWS);
                    for (unsigned r = 0; r < n; r++)
                        if (a[r] == row) { Pmr171UiApps_Key(UK_TURN, false, (int)g); Pmr171UiApps_Key(UK_ENC, false, 0); Pmr171UiApps_Key(UK_TURN, false, (int)r); g = ST_GROUPS; break; }
                }
            }
            if (!strcmp(s, "setout"))   /* tune-wire: Radio, Outside tuner W, with its help */
            {
                int k = 0;
                size_t from = rec_len;
                Pmr171UiApps_Key(UK_TURN, false, 8); Pmr171UiApps_Key(UK_ENC, false, 0); steps(5);
                for (; k < 40 && !drawn(from, "The most the carrier", NULL); k++) { from = rec_len; Pmr171UiApps_Key(UK_TURN, false, 1); steps(5); }
                if (k == 40) { (void)drawn(from, NULL, s); fprintf(stderr, "setout: Outside tuner W not found in Radio\n"); host_exit(2); }
                steps(20);
            }
            if (!strcmp(s, "setgroups")) Pmr171UiApps_Key(UK_TURN, false, 2);   /* Transmit, with its TX state */
            if (!strncmp(s, "setsys", 6))   /* settings-g11: System, its info rows; or Import channels, pressed once then again */
            {
                extern int sim_n_chan_import;
                Pmr171UiApps_Key(UK_TURN, false, 10); Pmr171UiApps_Key(UK_ENC, false, 0);
                Pmr171UiApps_Key(UK_TURN, false, !strcmp(s, "setsys") ? 4 : !strcmp(s, "setsysimp") ? 2 : 3);
                if (!strncmp(s, "setsysold", 9))   /* world-scan: Clear channel sets, asked with its count; again, done */
                {
                    extern int sim_n_chan_sets;
                    Pmr171UiApps_Key(UK_ENC, false, 0);
                    if (sim_n_chan_sets != 0) sw_fail(ST_R_CHAN_SETS, "old sets: cleared on the first press");
                    if (s[9]) Pmr171UiApps_Key(UK_ENC, false, 0);
                    if (sim_n_chan_sets != (s[9] ? 1 : 0)) sw_fail(ST_R_CHAN_SETS, "old sets: not cleared on the second press");
                }
                if (!strcmp(s, "setsysimp"))
                {
                    Pmr171UiApps_Key(UK_ENC, false, 0);
                    if (sim_n_chan_import != 0) sw_fail(ST_R_CHAN_IMPORT, "import: done on the first press");
                    Pmr171UiApps_Key(UK_ENC, false, 0);
                    if (sim_n_chan_import != 1) sw_fail(ST_R_CHAN_IMPORT, "import: not done on the second press");
                }
            }
            /* settings-app-fix: every group and each of its rows one turn at a time (every page and
             * its scroll), then back to the groups; the covered, band and lost-text checks span it all.
             * fix-338: the whole walk overflowed the 24 MB record, so it runs as SETWALK_PARTS scenes,
             * setwalk1 to setwalk<SETWALK_PARTS>, each a run of the walk's rows in table order: together
             * they walk every group and row, whatever ST_GROUPS is */
            if (!strncmp(s, "setwalk", 7))
            {
                char* end;
                const unsigned long k = strtoul(s + 7, &end, 10);   /* fix-338-2: a number, setwalk1 to setwalk<SETWALK_PARTS> */
                if (s[7] < '1' || s[7] > '9' || k > SETWALK_PARTS || *end != '\0') { fprintf(stderr, "%s: no such part of the walk\n", s); host_exit(2); }
                const unsigned part = (unsigned)k - 1u;
                /* fix-338-2: one group alone (the 11th) overflowed the record, so a part is a run of the walk's
                 * rows (every group's, in table order), split evenly: a part may start or end inside a group,
                 * and a part that starts inside one turns straight to its first row */
                unsigned n[ST_GROUPS], total = 0;
                for (unsigned g = 0; g < ST_GROUPS; g++) { uint16_t a[ST_ROWS]; n[g] = st_rows(g, ST_M_PMR171, a, ST_ROWS); total += n[g]; }
                const unsigned r0 = part * total / SETWALK_PARTS, r1 = (part + 1) * total / SETWALK_PARTS;
                const bool last = part + 1u == SETWALK_PARTS;
                Pmr171UiApps_Key(UK_TURN, false, -(int)ST_GROUPS);
                for (unsigned g = 0, at = 0, on = 0; g < ST_GROUPS; at += n[g], g++)
                {
                    /* a group with rows goes where its rows go; one without, in the part its place falls in */
                    if (n[g] ? (at >= r1 || at + n[g] <= r0) : (at < r0 || (at >= r1 && !last))) continue;
                    const unsigned lo = r0 > at ? r0 - at : 0u, hi = r1 < at + n[g] ? r1 - at : n[g];
                    if (g != on) { Pmr171UiApps_Key(UK_TURN, false, (int)(g - on)); on = g; }
                    Pmr171UiApps_Key(UK_ENC, false, 0);
                    if (lo != 0) Pmr171UiApps_Key(UK_TURN, false, (int)lo);
                    steps(2);
                    for (unsigned r = lo + 1; r < hi; r++) { Pmr171UiApps_Key(UK_TURN, false, 1); steps(2); }
                    Pmr171UiApps_Key(UK_LR, false, -1); steps(2);
                }
            }
            if (!strcmp(s, "setpage")) { Pmr171UiApps_Key(UK_NUM, false, 6); Pmr171UiApps_Key(UK_TURN, false, 3); }   /* Scan, its 4th row */
            if (!strcmp(s, "settext")) {   /* Modes, the FT8 station row: "VE1" typed, the entry on the 1 */
                Pmr171UiApps_Key(UK_NUM, false, 5); Pmr171UiApps_Key(UK_TURN, false, 24); Pmr171UiApps_Key(UK_ENC, false, 0);
                Pmr171UiApps_Key(UK_TURN, false, 22); Pmr171UiApps_Key(UK_LR, false, 1); Pmr171UiApps_Key(UK_TURN, false, 5);
                Pmr171UiApps_Key(UK_LR, false, 1); Pmr171UiApps_Key(UK_TURN, false, 28); }
            if (!strcmp(s, "setedit")) { Pmr171UiApps_Key(UK_NUM, false, 3); Pmr171UiApps_Key(UK_TURN, false, 2); Pmr171UiApps_Key(UK_ENC, false, 0); Pmr171UiApps_Key(UK_TURN, false, 1); }   /* Transmit, Region, an edit */
            if (!strcmp(s, "setdisp")) { Pmr171UiApps_Key(UK_NUM, false, 1); Pmr171UiApps_Key(UK_TURN, false, 11); }   /* Display, its last row */
            if (!strcmp(s, "setsound")) { Pmr171UiApps_Key(UK_NUM, false, 2); Pmr171UiApps_Key(UK_TURN, false, 6); }   /* Sound, the EQ rows */
            if (!strcmp(s, "setfm")) { Pmr171UiApps_Key(UK_TURN, false, sim_group("Broadcast FM")); Pmr171UiApps_Key(UK_ENC, false, 0); }   /* apps-fix: fmapp moved the row from Sound to its own group */
            if (!strcmp(s, "setbeacon")) { Pmr171UiApps_Key(UK_NUM, false, 5); Pmr171UiApps_Key(UK_TURN, false, 27); }   /* Modes, the CW beacon (stock-squelch-cal, stock-gaps: Squelch, not FM and Tone burst length above it; js8-all-speeds: All JS8 speeds above it; js8-keypad: JS8 INFO text above it; usb-control: the Mode row above it; decoders-own hid CW threshold and the 3 Goertzel row; cw-fix hid CW offset (TX)) */
            if (!strcmp(s, "setkoch")) { Pmr171UiApps_Key(UK_NUM, false, 5); Pmr171UiApps_Key(UK_TURN, false, 30); }   /* Modes, the Koch trainer (stock-squelch-cal, stock-gaps: Squelch, not FM and Tone burst length above it; js8-all-speeds: All JS8 speeds above it; js8-keypad: JS8 INFO text above it; usb-control: the Mode row above it; decoders-own hid CW threshold and the 3 Goertzel row; cw-fix hid CW offset (TX)) */
            if (!strcmp(s, "setcoil"))   /* own-tuner-2: the Tuner state row after a tune that left two coils out: its note names them */
            {
                pmr171_board.model = METERS_PMR171; pmr171_board.a = 2u;
                (void)Pmr171Tuner_SimState(4);
                Pmr171UiApps_Key(UK_TURN, false, sim_group("Radio")); Pmr171UiApps_Key(UK_ENC, false, 0);
                for (int i = 0; i < 60 && strcmp(Pmr171UiApps_SetSelLabel() ? Pmr171UiApps_SetSelLabel() : "", "Tuner state"); i++) Pmr171UiApps_Key(UK_TURN, false, 1);
                const char *const n = Pmr171Tuner_CoilNote();
                if (n == NULL || strncmp(n, "Coils ", 6)) { fprintf(stderr, "setcoil: the note is '%s'\n", n ? n : "none"); host_exit(2); }
            }
            {   /* menu-out-fix-3: a set scene passes only when its selected row is the row it means, not on its drawing alone */
                static const struct { const char *scene, *label; } want[] = {
                    { "setfm", "Broadcast FM" }, { "setbeacon", "CW beacon" }, { "setkoch", "Koch trainer" }, { "settext", "FT8 station" }, { "setcoil", "Tuner state" } };
                for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++)
                    if (!strcmp(s, want[i].scene))
                    {
                        const char *l = Pmr171UiApps_SetSelLabel();
                        if (!l || strcmp(l, want[i].label))
                        { fprintf(stderr, "%s: selected row \"%s\", expected \"%s\"\n", s, l ? l : "(none)", want[i].label); host_exit(2); }
                    }
            }
            if (!strcmp(s, "setclip"))   /* smeter-fix: Receive, then the ADC clips and stops: UHSDR's old S-meter scale must not draw over the page */
            {
                Pmr171UiApps_Key(UK_NUM, false, 4);
                steps(20);
                for (int i = 0; i < 10; i++) { ads.adc_clip = true; steps(4); }
                steps(20);
            }
            if (!strcmp(s, "tiletext")) tile_text(s);   /* tile 12 (TEXT) */
            if (!strcmp(s, "aboutend")) Pmr171UiApps_Key(UK_TURN, false, 20);   /* the knob down past the end: the last row picked, the last rows shown */
            if (!strcmp(s, "aboutpick") || !strcmp(s, "aboutscroll"))   /* about-scroll: the "Source code" row picked, a value the row cuts off */
            {
                Pmr171UiApps_Key(UK_TURN, false, 9);
                steps(!strcmp(s, "aboutpick") ? 10 : 200);   /* then the 50 below: 0.6 s in the start pause, or 2.5 s in: three characters along */
            }
            if (!strcmp(s, "links")) { sim_link_bits[0] = UA_L_UP | UA_L_CONTROL; sim_link_bits[1] = UA_L_UP; }
            steps(50);
            if (!strcmp(s, "aboutpick") || !strcmp(s, "aboutscroll"))   /* the pick's value cut off, at its start or three characters on (300 ms each after 1.5 s) */
            {
                const unsigned want = !strcmp(s, "aboutpick") ? 0u : 3u;
                if (Pmr171UiApps_AboutHidden() < 5u || Pmr171UiApps_AboutOffset() != want)
                { fprintf(stderr, "%s: the picked value hides %u characters, shifted %u, expected 5 or more and %u\n", s, Pmr171UiApps_AboutHidden(), Pmr171UiApps_AboutOffset(), want); host_exit(2); }
            }
        }
    }
    else
    {
        steps(100);
        js8_write(s);
        if (!strcmp(s, "js8sel")) { Pmr171UiModes_Key(UK_TURN, false, 3); steps(20); }   /* the knob onto a row the list clips: shown in full on the bottom line */
        sim_wspr_tx = !strcmp(s, "wsprpan") ? 1 : !strcmp(s, "wsprno") ? 2 : !strcmp(s, "wsprtx") ? 3 : !strcmp(s, "wsproff") ? 4 : 0;
        if (sim_wspr_tx)   /* wspr-send: the beacon panel, on its Tone row; and the strip and status line */
        {
            if (sim_wspr_tx <= 2) Pmr171UiModes_Key(UK_MENU, false, 0);
            for (int i = 0; sim_wspr_tx == 1 && i < 3; i++) Pmr171UiModes_Key(UK_UD, false, -1);
            steps(30);
        }
        if (!strcmp(s, "wsprfull"))   /* a second slot on top of the first, then â¼ three times */
        {
            sim_wspr_slot = 2;
            sim_utc_ms += 120000u;
            steps(30);
            for (int i = 0; i < 3; i++) Pmr171UiModes_Key(UK_UD, false, -1);
            steps(30);
        }
        const size_t n = strlen(s);
        if (n > 4 && !strcmp(s + n - 4, "apps"))   /* wsprapps, ft8apps, js8apps: hold MENU on the mode screen, the apps grid over it (photo, 4 Dec 2026) */
        {
            Pmr171UiKeys_Event(true, KEY_MENU);
            steps(300);   /* three seconds of the radio's loop: anything behind the grid would draw by now */
            if (!Pmr171UiApps_Up()) { fprintf(stderr, "%s: hold MENU: the apps grid is not up\n", s); host_exit(2); }
        }
    }
}

/* menu-out-fix-6: a key-up our TX policy passes (range Filters, the default) keeps the user's level outside UHSDR's
 * band set, never 5 or 50 mW, and its factor is never more than either band beside it gives: 7.25 MHz in ITU 1
 * (UHSDR's Region 1 40 m ends at 7.2) and 27.185 MHz with no region (no set has 11 m). menu-out-fix-8: the factor is
 * the lower of the two, exactly, and its neighbours come from the TX frequency: a split key-up from RX 21.2 MHz (15 m),
 * where RadioManagement_ChangeFrequency left df.tune_old at the RX frequency, gets 12 m and 10 m, not 15 m and 12 m */
static float32_t txpwr_pf(uint8_t band_mode, int full)
{
    return ts.pwr_adj[full ? ADJ_FULL_POWER : ADJ_REF_PWR][band_mode]
        / (RadioManagement_IsPowerFactorReduce(RadioManagement_GetBandInfo(band_mode)->tune) ? 400.0f : 100.0f);
}
extern int sim_power_steps;
/* power-steps: the PMR-171's 20 steps: step 7 set and shown, the fold-back's level is step 1 */
static void pwrstep_set(void)
{
    sim_power_steps = 1;
    pmr171_low_power = 1u;   /* tuner-floor: step 7 is under some bands' lowest */
    const BandInfo* b = RadioManagement_GetBand(df.tune_new);
    (void)RadioManagement_SetPowerLevel(b, (power_level_t)(PMR171_POWER_STEPS - 7u));
    char pw[24];
    if (RadioManagement_PowerLevels()->count != PMR171_POWER_STEPS || RadioManagement_PowerLevelMin() != PMR171_POWER_STEPS - 1u
            || RadioManagement_PowerStepSet() != 7u || RadioManagement_PowerStep() != 7u
            || strcmp(mv_fmt_pstep(0, RadioManagement_PowerStep(), RadioManagement_PowerStepSet(), pw), "PA L 7") != 0)
    { fprintf(stderr, "pwrstep: %u levels, lowest %u, step %u of %u\n", (unsigned)RadioManagement_PowerLevels()->count,
              (unsigned)RadioManagement_PowerLevelMin(), (unsigned)RadioManagement_PowerStep(), (unsigned)RadioManagement_PowerStepSet()); host_exit(2); }
}

static void txpwr_check(void)
{
    static const struct { uint32_t f; uint8_t region, lo, hi; uint32_t rx; } c[] = {
        { 7250000, TXP_REGION_ITU1, BAND_MODE_40, BAND_MODE_30, 7250000 }, { 27185000, TXP_REGION_NONE, BAND_MODE_12, BAND_MODE_10, 27185000 },
        { 27185000, TXP_REGION_NONE, BAND_MODE_12, BAND_MODE_10, 21200000 } };   /* rx != f: split, keyed */
    const uint8_t level = ts.power_level, mode = ts.dmod_mode, region = pmr171_region, range = pmr171_tx_range;
    const uint32_t tune = df.tune_old, tune_new = df.tune_new;
    const uint8_t trx = ts.txrx_mode;
    uint8_t adj[2][MAX_BAND_NUM];
    for (unsigned k = 0; k < sizeof adj; k++) adj[k / MAX_BAND_NUM][k % MAX_BAND_NUM] = ts.pwr_adj[k / MAX_BAND_NUM][k % MAX_BAND_NUM];
    for (unsigned k = 0; k < MAX_BAND_NUM; k++) { ts.pwr_adj[0][k] = 90; ts.pwr_adj[1][k] = 95; }   /* made-up calibration: */
    ts.pwr_adj[ADJ_REF_PWR][BAND_MODE_40] = 40; ts.pwr_adj[ADJ_FULL_POWER][BAND_MODE_30] = 45;     /* the sim's store is blank */
    ts.pwr_adj[ADJ_FULL_POWER][BAND_MODE_12] = 30; ts.pwr_adj[ADJ_REF_PWR][BAND_MODE_10] = 35;
    ts.pwr_adj[ADJ_FULL_POWER][BAND_MODE_10] = 20;   /* fix-8: 10 m the lowest, so 15 m and 12 m give another factor */
    pmr171_tx_range = TXP_RANGE_FILTERS;
    ts.dmod_mode = DEMOD_USB;
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++)
        for (uint8_t lvl = PA_LEVEL_FULL; lvl <= PA_LEVEL_LOW; lvl++)
        {
            if (Pmr171TxPolicy_SetRegion(c[i].region) != TXP_OK) { fprintf(stderr, "txpwr: region %u refused\n", c[i].region); host_exit(2); }
            df.tune_old = c[i].rx;
            df.tune_new = c[i].f;
            ts.txrx_mode = c[i].rx != c[i].f ? TRX_MODE_TX : TRX_MODE_RX;
            const BandInfo* b = RadioManagement_GetBand(c[i].f);
            if (!RadioManagement_IsGenericBand(b)) { fprintf(stderr, "txpwr: %lu Hz is in %s\n", (unsigned long)c[i].f, b->name); host_exit(2); }
            /* our policy passes both (range Filters): not run here, the sim's filter selection is a stub that refuses all */
            ts.power_level = PA_LEVEL_MINIMAL;
            (void)RadioManagement_SetPowerLevel(b, lvl);
            const int32_t mw = mchf_power_levelsInfo.levels[lvl].mW;
            const int32_t want = (mw == 0 || mw > mchf_pa.reference_power) ? 0 : mw;
            const int full = want == 0;
            const float32_t lo = txpwr_pf(c[i].lo, full), hi = txpwr_pf(c[i].hi, full);
            const float32_t bound = (lo < hi ? lo : hi) * (full ? 1.0f : sqrtf((float32_t)want / mchf_pa.reference_power));
            if (ts.power != want) { fprintf(stderr, "txpwr: %lu Hz level %u: %ld mW, expected %ld\n", (unsigned long)c[i].f, lvl, (long)ts.power, (long)want); host_exit(2); }
            const float32_t pf = bound > TX_POWER_FACTOR_MAX_INTERNAL ? TX_POWER_FACTOR_MAX_INTERNAL : bound;
            if (!(ts.tx_power_factor > 0 && fabsf(ts.tx_power_factor - pf) <= pf * 0.0001f))
            { fprintf(stderr, "txpwr: %lu Hz (RX %lu) level %u: factor %f, the lower of the bands beside it %f\n", (unsigned long)c[i].f, (unsigned long)c[i].rx, lvl, (double)ts.tx_power_factor, (double)pf); host_exit(2); }
        }
    /* menu-out-fix-9: in a band, split across 8 MHz with the two bias-reduce bits apart: the /400 or /100 scale is the
     * TX frequency's side, not df.tune_old's (the RX frequency's) */
    static const struct { uint32_t f, rx; uint32_t bits; } ib[] = {
        { 14200000, 3600000, FLAGS2_LOW_BAND_BIAS_REDUCE }, { 3600000, 14200000, FLAGS2_HIGH_BAND_BIAS_REDUCE } };
    const __typeof__(ts.flags2) flags2 = ts.flags2;
    for (unsigned i = 0; i < sizeof ib / sizeof ib[0]; i++)
        for (uint8_t lvl = PA_LEVEL_FULL; lvl <= PA_LEVEL_LOW; lvl++)
        {
            if (Pmr171TxPolicy_SetRegion(TXP_REGION_ITU1) != TXP_OK) { fprintf(stderr, "txpwr: region ITU 1 refused\n"); host_exit(2); }
            ts.flags2 = (flags2 & ~(FLAGS2_LOW_BAND_BIAS_REDUCE | FLAGS2_HIGH_BAND_BIAS_REDUCE)) | ib[i].bits;
            df.tune_old = ib[i].rx;
            df.tune_new = ib[i].f;
            ts.txrx_mode = TRX_MODE_TX;
            const BandInfo* b = RadioManagement_GetBand(ib[i].f);
            if (RadioManagement_IsGenericBand(b)) { fprintf(stderr, "txpwr: %lu Hz is in no band\n", (unsigned long)ib[i].f); host_exit(2); }
            ts.power_level = PA_LEVEL_MINIMAL;
            (void)RadioManagement_SetPowerLevel(b, lvl);
            const int32_t mw = mchf_power_levelsInfo.levels[lvl].mW;
            const int32_t want = (mw == 0 || mw > mchf_pa.reference_power) ? 0 : mw;
            const int full = want == 0;
            const float32_t v = txpwr_pf(b->band_mode, full) * (full ? 1.0f : sqrtf((float32_t)want / mchf_pa.reference_power));
            const float32_t pf = v > TX_POWER_FACTOR_MAX_INTERNAL ? TX_POWER_FACTOR_MAX_INTERNAL : v;
            if (!(ts.tx_power_factor > 0 && fabsf(ts.tx_power_factor - pf) <= pf * 0.0001f))
            { fprintf(stderr, "txpwr: in %s, %lu Hz (RX %lu) level %u: factor %f, the TX side's scale gives %f\n", b->name, (unsigned long)ib[i].f, (unsigned long)ib[i].rx, lvl, (double)ts.tx_power_factor, (double)pf); host_exit(2); }
        }
    ts.flags2 = flags2;
    (void)Pmr171TxPolicy_SetRegion(region);
    pmr171_tx_range = range;
    for (unsigned k = 0; k < sizeof adj; k++) ts.pwr_adj[k / MAX_BAND_NUM][k % MAX_BAND_NUM] = adj[k / MAX_BAND_NUM][k % MAX_BAND_NUM];
    ts.dmod_mode = mode;
    df.tune_old = tune;
    df.tune_new = tune_new;
    ts.txrx_mode = trx;
    ts.power_level = PA_LEVEL_MINIMAL;
    (void)RadioManagement_SetPowerLevel(RadioManagement_GetBand(tune), level);
}

void Pmr171MainView_SetDisplay(uint8_t d);   /* pmr171_mainview_glue.h */


extern signed char sim_held_c;     /* full-power: stubs.c */
int main(int argc, char** argv)
{
    if (getenv("PMR171_SIM_HELD") != NULL) { sim_held_c = (signed char)atoi(getenv("PMR171_SIM_HELD")); }   /* a hot PA holds the power: its degrees */
    if (argc != 4 && argc != 5) { fprintf(stderr, "usage: sim_main <scene> <stream> <manifest> [pttstop]\n"); return 2; }
    const char* scene = argv[1];
    const int lsbtr = strcmp(scene, "lsbtr") == 0;   /* LSB 7.108 with the -12 kHz translate: the spectrum edge labels count from the LO */
    const int lsb = strcmp(scene, "lsb") == 0 || lsbtr, battery = strcmp(scene, "battery") == 0;
    const int batgreen = strcmp(scene, "batgreen") == 0, batyellow = strcmp(scene, "batyellow") == 0;   /* battery-colour */
    const int fm = strcmp(scene, "fm") == 0, split = strcmp(scene, "split") == 0;
    strong = strcmp(scene, "strong") == 0;
    sim_sql_shut = strcmp(scene, "sqlshut") == 0;   /* "SQL" over the AGC word, nothing beside it moved */
    const int prompt = !strcmp(scene, "promptup") ? 1 : !strcmp(scene, "promptgone") ? 2 : 0;
    const int spec_only = strcmp(scene, "spec") == 0, wf_only = strcmp(scene, "wf") == 0;   /* the display choices */
    const int txpwr = strcmp(scene, "txpwr") == 0;   /* menu-out-fix-6: as main, after the power check */
    const int pwrstep = strcmp(scene, "pwrstep") == 0;   /* power-steps: as main, the PMR-171's steps at step 7 */
    const int zoom = strcmp(scene, "zoom") == 0;   /* scope-draw: the main view at span 2 (a quarter of the I/Q rate) */
    const int l25 = strcmp(scene, "l25") == 0, l12 = strcmp(scene, "l12") == 0;   /* the 2/5 and 1/2 layouts (main is 1/3) */
    startup_stop = strcmp(scene, "startup") == 0 || strcmp(scene, "startfail") == 0;
    /* the strip's T (tuner-switch): off, on, a match, a failed tune */
    const int tun = !strcmp(scene, "tunoff") ? 1 : !strcmp(scene, "tunon") ? 2 : !strcmp(scene, "tunmatch") ? 3 : !strcmp(scene, "tunfail") ? 4 : 0;
    /* relays-on-2: the relay scenes, only in the build with PMR171_TUNER_RELAYS (mainbuild.py --relays) */
    const int rly = !strcmp(scene, "rlykeys") ? 1 : !strcmp(scene, "rlyauto") ? 2 : !strcmp(scene, "rlyfail") ? 3 : !strcmp(scene, "rlywait") ? 4 : !strcmp(scene, "rlystrobe") ? 5 : !strncmp(scene, "tsg", 3) ? 6 : 0;
    const char* ui = NULL;
    for (unsigned i = 0; i < sizeof UI_SCENES / sizeof *UI_SCENES; i++) { if (!strcmp(scene, UI_SCENES[i])) ui = scene; }
    if (!strcmp(scene, "usbkbd")) ui = scene;   /* usb-kbd-2: the run of kbd.c, no picture of its own */
    if (!strncmp(scene, "setwalk", 7)) ui = scene;   /* fix-338: its parts, checked where the walk runs */
    stream_path = argv[2];
    if (!lsb && !battery && !batgreen && !batyellow && !fm && !split && !strong && !sim_sql_shut && !startup_stop && !ui && !tun && !rly && !spec_only && !wf_only && !zoom && !l25 && !l12 && !txpwr && !pwrstep && !prompt && strcmp(scene, "main") != 0 && strcmp(scene, "cwdec") != 0) { fprintf(stderr, "unknown scene %s\n", scene); return 2; }
    man = fopen(argv[3], "w");
    if (!man) { fprintf(stderr, "manifest\n"); return 2; }

    /* as Board_InitMinimal leaves the bus: other SPI2 selects high, SPI2 in the OVI40 mode 3 */
    GPIO_SetBits(PMR171_BOOT_BK4819_SEL_PORT, PMR171_BOOT_BK4819_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_FLASH_SEL_PORT, PMR171_BOOT_FLASH_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_SPI2_DEV4_SEL_PORT, PMR171_BOOT_SPI2_DEV4_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_TOUCH_SEL_PORT, PMR171_BOOT_TOUCH_SEL_PIN);
    static SPI_TypeDef spi2_regs;      /* SPI2 itself (APB1) is not mapped: host.c */
    hspi2.Instance = &spi2_regs;
    hspi2.Init.CLKPolarity = SPI_POLARITY_HIGH;
    hspi2.Init.CLKPhase = SPI_PHASE_2EDGE;
    sim_adc_volts = battery ? 9.0f : batgreen ? 15.6f : batyellow ? 13.6f : 13.8f;   /* red, green, yellow; main 13.8 V is yellow */

    /* mchfMain's UI start-up, in its order, without the hardware steps */
    TransceiverStateInit();
    UiLcdHy28_Init();                   /* as Board_InitMinimal (uhsdr_board.c) */
    if (mchf_display.DeviceCode != 0x7789 || ts.Layout != &pmr171_base_layout)
    {
        fprintf(stderr, "UiLcdHy28_Init did not pick the ST7789V at 320x240\n");
        return 2;
    }
    osc = &osc_dummy;                   /* what Osc_Init picks when no synthesiser answers */
    if (!strcmp(scene, "startup"))      /* every start-up check passes; startfail keeps the two the host fails */
    {
        extern volatile int32_t sim_translate_hz;
        static union { OscillatorInterface_t o; unsigned char b[sizeof(OscillatorInterface_t)]; } osc_ok;   /* the type is const: filled byte-wise */
        bool (*present)(void) = sim_true;
        memcpy(osc_ok.b, &osc_dummy, sizeof osc_ok.b);
        memcpy(osc_ok.b + __builtin_offsetof(OscillatorInterface_t, isPresent), &present, sizeof present);
        osc = &osc_ok.o;
        sim_translate_hz = 6000;
        (void)Pmr171Ft8_SetStation((const uint8_t *)"K1ABC FN42", 10);   /* the call sign beside the name (stock-small M18) */
    }
    if (lsbtr) { extern volatile int32_t sim_translate_hz; sim_translate_hz = -12000; }
    UiDriver_StartUpScreenInit();
    UiDriver_Init();
    if (spec_only || wf_only || l25 || l12) { Pmr171MainView_SetDisplay(spec_only ? 4 : wf_only ? 3 : l25 ? 1 : 2); }   /* as NR hold steps them (mainview.h mv_disp) */
    if (zoom) { sd.magnify = 2; }
    AudioFilter_SetDefaultMemories();
    UiDriver_StartUpScreenFinish();
    pmr171_text_lost = 0;   /* each scene counts its own: the start-up screen's text is the startup and startfail scenes' (they stop above) */
    put(REC_SCENE, 0);      /* and the covered-text check starts again here */
    if (txpwr) txpwr_check();
    if (pwrstep) pwrstep_set();   /* power-steps */

    /* the scene's frequency and mode, stored in the band memory and selected as a
     * band key does (UiDriver_SelectBandMemory), then shown as after a tuning step */
    const int dec = ui && !strncmp(ui, "dec", 3), digi = ui && (!strcmp(ui, "modesdigi") || !strncmp(ui, "digi", 4));
    const int cwdec = !strcmp(scene, "cwdec");   /* the main screen in CW, the decoder on (legacy-layouts) */
    const int cw = cwdec || (ui && !strncmp(ui, "text", 4)), ft8 = ui && (!strncmp(ui, "ft8", 3) || !strncmp(ui, "js8", 3) || !strncmp(ui, "wspr", 4));
    if (ft8) { pmr171_ft8_mode = !strncmp(ui, "wspr", 4) ? 7 : strncmp(ui, "js8", 3) ? 1 : 3; }   /* js8, js8tx: JS8 Normal; wspr: WSPR */
    if (ui && !strcmp(ui, "wsprfull")) { sim_wspr_slot = 1; sim_utc_ms -= 120000u; }   /* the older slot first */
    sim_js8_tx = !ui ? 0 : !strcmp(ui, "js8tx") ? 1 : !strcmp(ui, "js8auto") ? 2 : 0;
    sim_js8_off = ui && !strcmp(ui, "js8off") ? "TX off: SWR too high" : NULL;   /* txr_text(TXR_VSWR_HIGH) */
    const uint32_t freq = lsbtr ? 7108000 : lsb ? 7074000 : fm ? 29600000 : cw ? 7030000 : ft8 ? (pmr171_ft8_mode == 7 ? 10138700 : pmr171_ft8_mode >= 3 ? 14078000 : 14074000) : dec ? 14236000 : (ui && !strcmp(ui, "vswr2m")) ? 144200000 : 14200000;
    const BandInfo* band = RadioManagement_GetBand(freq);
    const vfo_name_t v = get_active_vfo();
    vfo[v].band[band->band_mode].dial_value = freq;
    vfo[v].band[band->band_mode].decod_mode = lsb ? DEMOD_LSB : fm ? DEMOD_FM : cw ? DEMOD_CW : (dec || digi) ? DEMOD_DIGI : DEMOD_USB;
    if (dec) ts.digital_mode = !strcmp(ui, "decrtty") ? DigitalMode_BPSK : DigitalMode_RTTY;
    if (cwdec) { ts.cw_decoder_enable = true; sf_check = 1; }   /* no old text line, snap marks or speed box */
    if (digi) ts.digital_mode = DigitalMode_None;   /* DIGI: the demodulator on, no digital mode */
    if (split)      /* VFO B 5 kHz up, split on */
    {
        vfo[v == VFO_A ? VFO_B : VFO_A].band[band->band_mode].dial_value = freq + 5000;
        vfo[v == VFO_A ? VFO_B : VFO_A].band[band->band_mode].decod_mode = DEMOD_USB;
        ts.vfo_mem_mode |= VFO_MEM_MODE_SPLIT;
    }
    UiDriver_SelectBandMemory(v, band->band_mode);
    UiDriver_FrequencyUpdateLOandDisplay(true);
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);    /* as AudioDriver_Init */
    if (ui && !strcmp(ui, "usbkbd")) { return sim_kbd_run ? sim_kbd_run(argv[2]) : 2; }   /* usb-kbd-2: kbd.c, in its own build */

    /* the main loop for TICKS system ticks; the audio interrupt's part is done here:
     * the tick, the scope and waterfall rate counters, and a new block of samples */
    /* the T scenes: the board as the radio's expanders identify it at start-up (the sim has no
     * expanders, so pmr171_board stays unknown and the tuner glue has no layout: no T);
     * tunoff starts with the tuner row on, as a start-up with the row set */
    if (rly == 6) sim_tsg = 1;   /* in steps from the first draw on */
    if (tun || rly) { pmr171_board = (rfp_board_t){ rfp_board_rows[0].model, rfp_board_rows[0].a }; }
    /* fix-133-8: the TX check asks the filter selection before any relay moves (fix-133-3): these scenes start a
     * tune, so their selection answers from rfpath's tables for that board (stubs.c); tunfail keeps it unknown */
    if (rly == 1 || rly == 2 || rly == 4 || rly == 6) { extern int sim_rfp_tables; sim_rfp_tables = 1; }
    if (tun == 1) { pmr171_tuner_on = 1; }
    enum { TICKS = 2000 };
    for (uint32_t tick = 0; tick < TICKS; tick++)
    {
        if (tick % FEED == 0) { feed_spectrum(tick / FEED); }
        if (ts.scope_scheduler) { ts.scope_scheduler--; }
        if (ts.waterfall.scheduler) { ts.waterfall.scheduler--; }
        ts.sysclock++;
        UiDriver_TaskHandler_MainTasks();
    }

    if (prompt)   /* scope-fix: the link's CONTROL prompt as panel_draw draws it (pmr171_oproto_glue.c), the scope
                     under it while it is up; promptgone: then erased as panel_draw erases it, the rows given back */
    {
        extern void Pmr171Scope_Overlay(uint16_t y0, uint16_t y1);
        const int old = getenv("SCF_OLD") != NULL;   /* the code before the fix: no overlay rows, nothing given back */
        const uint16_t px = sd.Slayout->full.x, py = sd.Slayout->full.y + 4, pw = sd.Slayout->full.w;
        static const char* const pl[3] = { "Allow a client on USB", "to control and transmit?", "RIGHT: allow   LEFT: refuse" };
        if (!old) Pmr171Scope_Overlay(py, py + 42);
        for (int i = 0; i < 3; i++) Pmr171Font_PrintCentered(px, py + 14 * i, pw, pl[i], Yellow, Black, P171_FONT_13);
        for (uint32_t tick = 0; tick < TICKS; tick++)
        {
            if (tick % FEED == 0) { feed_spectrum(100 + tick / FEED); }
            if (ts.scope_scheduler) { ts.scope_scheduler--; }
            if (ts.waterfall.scheduler) { ts.waterfall.scheduler--; }
            ts.sysclock++;
            UiDriver_TaskHandler_MainTasks();
        }
        const pmr171_mv_scope_t* mc = Pmr171MainView_Scope();
        const uint16_t tw = UiLcdHy28_TextWidth(pl[1], 0), th = UiLcdHy28_TextHeight(0);
        if (prompt == 1)   /* the middle line's box holds only the prompt: no trace, fill or background drawn over it */
            fprintf(man, "none %u %u %u %u %04X %04X %04X\n", (unsigned)(px + (pw - tw) / 2), (unsigned)(py + 14), (unsigned)tw, (unsigned)th, mc->top, mc->fill, mc->bg);
        else
        {
            for (int i = 0; i < 3; i++) Pmr171Font_PrintCentered(px, py + 14 * i, pw, pl[i], Black, Black, P171_FONT_13);
            if (!old) Pmr171Scope_Overlay(0, 0);
            for (uint32_t tick = 0; tick < TICKS; tick++)
            {
                if (tick % FEED == 0) { feed_spectrum(200 + tick / FEED); }
                if (ts.scope_scheduler) { ts.scope_scheduler--; }
                if (ts.waterfall.scheduler) { ts.waterfall.scheduler--; }
                ts.sysclock++;
                UiDriver_TaskHandler_MainTasks();
            }
            /* the scope's box below row 0: no black left where the prompt was */
            fprintf(man, "none %u %u %u %u 0000\n", (unsigned)sd.Slayout->scope.x, (unsigned)(sd.scope_ystart + 1), (unsigned)sd.Slayout->scope.w, (unsigned)(sd.scope_size - 1));
        }
    }
    if (ui) { ui_scene(ui); mode_exit(ui); mode_pick(ui); side_mark(ui); }
    if (argc > 4) { extern int sim_ptt_note; sim_ptt_note = 1; steps(30); if (!strcmp(argv[4], "pttgone")) { sim_ptt_note = 0; steps(200); } }   /* the PTT stop's note up over the scene (scene.c) */
#ifdef PMR171_TUNER_RELAYS
    if (rly)   /* relays-on-2: the real glue with its relays driven; each check fails the scene when its behaviour is undone */
    {
        extern unsigned sim_relay_writes, sim_rly_n;
        extern int sim_bus_free, sim_i2c_fail;
        extern char sim_rly_log[32];
        extern unsigned sim_pulse_n, sim_pulse_cc;   /* update-113: the glue's whole pulses (stubs.c), fix-104-2 */
        extern char sim_pulse_log[64];
        const unsigned rw0 = sim_relay_writes;
        sim_pulse_n = sim_pulse_cc = 0; sim_pulse_log[0] = 0;
        uint32_t ms = 200000u;
        const char *t = NULL;
#define RLY_TICK() (t = Pmr171Tuner_Tick(ms += 10u))
#define RLY_WANT(c, name) do { if (!(c)) { fprintf(man, "# %s failed\n", name); area(name, 0, 0, 1, 1, 2); } } while (0)
        sim_bus_free = 1;   /* the codec's bus free, both relay expanders started */
        pmr171_expanders.started = (__typeof__(pmr171_expanders.started))(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
        pmr171_expanders.relays_set = 1;   /* the start-up sequence went through (review-255, 3.1) */
        /* fix-133-9: a tester build's TX Lock starts on (PMR171_TX_LOCK_DEFAULT, pmr171_release.h), and the TX check
         * refuses every tune with it (TXP_REFUSED_TX_LOCK): the scenes that start a tune turn it off, as the user does */
        if (rly == 1 || rly == 2 || rly == 4 || rly == 6) { ts.tx_disable &= (uint8_t)~TX_DISABLE_ALWAYS; }
        pmr171_expanders.relays_set = 1;   /* fix-26-7: as after a start-up sequence that ran */
        if (rly == 1)   /* the key texts: short TUNE on, off; long TUNE with no stored match a tune, its relays first; a press stops it */
        /* fix-133-16: long TUNE says the power as the glue does (340900b2): the sim has no measured step, so level_for gives the lowest */
        {
            pmr171_tuner_on = 0; (void)RLY_TICK();
            const char *k1 = Pmr171Tuner_Key(0); (void)RLY_TICK();
            const char *k2 = Pmr171Tuner_Key(0); (void)RLY_TICK();
            const unsigned w0 = sim_relay_writes;
            const char *k3 = Pmr171Tuner_Key(1); (void)RLY_TICK();
            const int busy = Pmr171Tuner_Busy();
            const char *st = Pmr171Tuner_StatusText();
            const char *k4 = Pmr171Tuner_Key(0);
            for (int i = 0; i < 100; i++) (void)RLY_TICK();
            fprintf(man, "# keys '%s' '%s' '%s' busy %d status '%s' writes %u, stop '%s' busy after %d\n", k1, k2, k3, busy, st, sim_relay_writes - w0, k4, Pmr171Tuner_Busy());
            RLY_WANT(!strcmp(k1, tun_key_text(TUN_KEY_ON)) && !strcmp(k2, tun_key_text(TUN_KEY_OFF)), "rlykeyonoff");
            RLY_WANT(!strcmp(k3, "Tuning, lowest power: TUNE stops") && busy && !strcmp(st, "Setting relays") && sim_relay_writes > w0, "rlykeystart");
            RLY_WANT(!strcmp(k4, tun_key_text(TUN_KEY_STOP)) && !Pmr171Tuner_Busy(), "rlykeystop");
        }
        else if (rly == 2)   /* Auto tune at SWR 2.0: a run of TX readings over it, then back in receive, a tune starts */
        {
            pmr171_tuner_on = 1; pmr171_tuner_auto = 20u;
            for (int i = 0; i < 300; i++) (void)RLY_TICK();   /* the setting taken in receive; the relays moved and settled */
            RadioManagement_SimSetKeyUpBy(TXSW_BY_LINE);   /* the mic's PTT: only a line or the paddle arms an auto tune (#233) */
            ts.txrx_mode = TRX_MODE_TX; ts.tune = 0;
            int busy_tx = 0;
            for (unsigned i = 0; i < TUN_AUTO_RUN; i++) {   /* autotune-run (#168): TUN_AUTO_RUN results in a row fire it */
                Pmr171Tuner_Reading(10.0f, 3.0f);   /* SWR about 3.4 */
                (void)RLY_TICK();
                busy_tx |= Pmr171Tuner_Busy();
            }
            ts.txrx_mode = TRX_MODE_RX;
            (void)RLY_TICK();
            fprintf(man, "# auto: busy in TX %d, said '%s', busy %d\n", busy_tx, t ? t : "", Pmr171Tuner_Busy());
            RLY_WANT(!busy_tx && t && !strcmp(t, "Auto tune, lowest power: TUNE stops") && Pmr171Tuner_Busy(), "rlyautotune");
            (void)Pmr171Tuner_Key(0);
            for (int i = 0; i < 100; i++) (void)RLY_TICK();
            RadioManagement_SimSetKeyUpBy(TXSW_BY_OTHER);
        }
        else if (rly == 3)   /* every bus write fails: the planner gives up to bypass, then stops for good */
        {
            pmr171_tuner_on = 1; (void)RLY_TICK();
            sim_i2c_fail = 1;
            (void)Pmr171Tuner_Key(1);
            int at_bypass = -1, at_off = -1;
            unsigned w_off = 0;
            char said[160] = "";
            for (int i = 0; i < 300; i++)
            {
                (void)RLY_TICK();
                if (t && strlen(said) + strlen(t) + 3u < sizeof said) { strcat(said, t); strcat(said, "; "); }
                const char *st = Pmr171Tuner_StatusText();
                if (at_bypass < 0 && !strcmp(st, "Relay fault: bypass")) at_bypass = i;
                if (at_off < 0 && !strcmp(st, "Relay fault: off")) { at_off = i; w_off = sim_relay_writes; }
            }
            const unsigned w_end = sim_relay_writes;
            (void)Pmr171Tuner_Key(1); (void)RLY_TICK();
            fprintf(man, "# fail: bypass at tick %d, off at %d, writes after off %u, said '%s', long TUNE after '%s'\n", at_bypass, at_off, w_end - w_off, said, t ? t : "");
            RLY_WANT(at_bypass >= 0 && at_off > at_bypass && strstr(said, "Tuner relay failed: bypass"), "rlyfailbypass");
            RLY_WANT(at_off >= 0 && w_end == w_off && strstr(said, "Tuner relays failed: off"), "rlyfailstop");
            RLY_WANT(t && !strcmp(t, "Tune: tuner relays failed") && sim_relay_writes == w_end, "rlyfailrefuse");
            sim_i2c_fail = 0;
        }
        else if (rly == 4)   /* #104's rule: a key-up waits while a relay moves or settles */
        {
            pmr171_tuner_on = 1;
            for (int i = 0; i < 300; i++) (void)RLY_TICK();
            const int g0 = Pmr171Tuner_KeyGate();
            (void)Pmr171Tuner_Key(1); (void)RLY_TICK();   /* a tune: every relay to bypass first */
            const int g1 = Pmr171Tuner_KeyGate(), waiting = Pmr171Tuner_KeyWaiting();
            (void)Pmr171Tuner_Key(0);   /* stopped: the relays end at bypass, then settle */
            int go_at = -1;
            for (int i = 0; i < 300 && go_at < 0; i++) { (void)RLY_TICK(); if (Pmr171Tuner_KeyGate() == PMR171_TUNER_GO) go_at = i; }
            fprintf(man, "# wait: gate settled %d, moving %d waiting %d, go after %d ticks\n", g0, g1, waiting, go_at);
            RLY_WANT(g0 == PMR171_TUNER_GO && g1 == PMR171_TUNER_WAIT && waiting, "rlywaitmove");
            RLY_WANT(go_at > 0, "rlywaitgo");
        }
        else if (rly == 6) tsg_scene(scene);
        else if (rly == 5)   /* the HF key-up's and unkey's group 0 codes (txswitch.c), and the same codes through the glue's latch */
        {
            const txsw_row_t *r = txsw_row(rfp_board_rows[0].model, rfp_board_rows[0].a);
            txsw_op_t ops[64];
            char got[2][16] = { "", "" };
            for (int pass = 0; pass < 2 && r; pass++)
            {
                const unsigned n = pass ? txsw_unkey(r, 1, ops) : txsw_key_path(r, 14200000u, 0u, ops);
                int code = -1;
                size_t k = 0;
                for (unsigned i = 0; i < n && i < 64u; i++)
                {
                    if (ops[i].kind == TXSW_OP_EXP && ops[i].a == r->src_exp && ops[i].b == r->src_first && ops[i].n == 4u) code = ops[i].v;
                    if (ops[i].kind == TXSW_OP_EXP && ops[i].a == r->strobe_exp && ops[i].b == r->strobe_bit && ops[i].v == 1u && code >= 0 && k < 15u)
                    { got[pass][k++] = (char)('0' + code); code = -1; }
                }
            }
            sim_rly_n = 0;
            const int l6 = Pmr171Tuner_SourceCode(6u), l4 = Pmr171Tuner_SourceCode(4u);
            sim_rly_log[sim_rly_n] = 0;
            fprintf(man, "# strobe: key-up codes '%s', unkey codes '%s', glue latch %d %d log '%s'\n", got[0], got[1], l6, l4, sim_rly_log);
            RLY_WANT(r && !strcmp(got[0], "5") && !strcmp(got[1], "64"), "rlystrobetx");
            RLY_WANT(l6 && l4 && !strcmp(sim_rly_log, "64"), "rlystrobeglue");
            RLY_WANT(sim_pulse_n == 0u, "rlystrobenopulse");   /* the TX source codes are latched, never a relay pulse */
        }
        /* update-113 (fix-104-2): relays move only by the stock's whole pulse, its 10 ms strobe on the cycle counter,
         * and nothing else is written: no code put back at a pulse's end */
        const unsigned other = sim_relay_writes - rw0 - sim_pulse_n;
        fprintf(man, "# relay writes: pulses %u (cycle-counter waits %u) '%s', other writes %u\n", sim_pulse_n, sim_pulse_cc, sim_pulse_log, other);
        if (rly == 1 || rly == 2 || rly == 4)
        {
            RLY_WANT(sim_pulse_n > 0u && sim_pulse_cc == sim_pulse_n, "rlypulsewhole");
            RLY_WANT(other == 0u, "rlynoputback");
        }
        if (rly == 3)   /* every pulse failed: each still a whole pulse, and none put back after it */
            RLY_WANT(sim_pulse_n > 0u && sim_pulse_cc == sim_pulse_n && other == 0u, "rlyfailpulse");
#undef RLY_TICK
#undef RLY_WANT
    }
#else
    if (rly) { fprintf(stderr, "%s: only in the relays build\n", scene); host_exit(2); }   /* never the main screen, passing for it */
#endif
    if (tun)   /* the tuner's state as each scene's, then the strip's T as the tuner's tick redraws it */
    {
        if (tun == 1)   /* the relays held (no PMR171_TUNER_RELAYS): short TUNE, a band's stored match recalled
                           by a band change and by long TUNE, long TUNE with it in use: no exp 5 or 6 write */
        {
            const uint32_t f0 = df.tune_new;
            uint32_t ms = 100000u;
            const unsigned w0 = sim_relay_writes;
            (void)Pmr171Tuner_Key(0); (void)Pmr171Tuner_Tick(ms += 10u);   /* off */
            (void)Pmr171Tuner_Key(0); (void)Pmr171Tuner_Tick(ms += 10u);   /* on */
            Pmr171Tuner_SimState(2); (void)Pmr171Tuner_Tick(ms += 10u);    /* a stored match, recalled */
            df.tune_new = f0 < 10000000u ? 14200000u : 7100000u; (void)Pmr171Tuner_Tick(ms += 10u);
            df.tune_new = f0; (void)Pmr171Tuner_Tick(ms += 10u);           /* back: recalled on the band change */
            (void)Pmr171Tuner_Key(0); (void)Pmr171Tuner_Tick(ms += 10u);   /* off */
            (void)Pmr171Tuner_Key(1); (void)Pmr171Tuner_Tick(ms += 10u);   /* long: the stored match */
            (void)Pmr171Tuner_Key(1); (void)Pmr171Tuner_Tick(ms += 10u);   /* long, the match in use: a tune, held */
            const unsigned w1 = sim_relay_writes;
            (void)expander_set(&pmr171_expanders, EXP_ROW_LATCH, 0u, 0u);   /* the count itself counts */
            fprintf(man, "# tuner relay writes %u, the count's own %u\n", w1 - w0, sim_relay_writes - w1);
            if (w1 != w0 || sim_relay_writes != w1 + 1u || Pmr171Tuner_Busy()) { area("tunrelays", 0, 0, 1, 1, 2); }
        }
        const int sr = Pmr171Tuner_SimState(tun - 1);
        Pmr171MainView_TunerIcon();
        mv_box_t b;
        const uint32_t col[4] = { MV_TUN_OFF, MV_FG, MV_TUN_MATCHED, MV_DIM };
        const int boxed = Pmr171MainView_TunerBox(&b);
        fprintf(man, "# tuner start %d icon %d box %d\n", sr, Pmr171Tuner_Icon(), boxed);   /* start: tuner.h's tun_result_t, -1 none */
        fprintf(man, "# tx policy %d at %lu mode %d\n", (int)Pmr171TxPolicy_CheckTx(df.tune_new, ts.dmod_mode, NULL), df.tune_new, ts.dmod_mode);   /* txpolicy.h's txp_result_t */
        if (!boxed || Pmr171Tuner_Icon() != tun) { area("tunicon", 0, 0, 1, 1, 2); }   /* no T, or the wrong state: fails */
        else   /* the T in its state's colour, and every pixel of the box that colour blended on the strip (its soft
                  edges), nothing else: a list of the other states' colours matched an edge (white at alpha 4 is 5289) */
        {
            fprintf(man, "some tunT %u %u %u %u %04X 6\n", b.x, b.y, b.w, b.h, (unsigned)mv_rgb565(col[tun - 1]));
            fprintf(man, "only tunT %u %u %u %u %04X %04X\n", b.x, b.y, b.w, b.h, (unsigned)mv_rgb565(col[tun - 1]),
                    (unsigned)mv_rgb565(Pmr171MainView_Layout()->col->strip));
        }
    }
    const LcdLayout* L = ts.Layout;
    fprintf(man, "freq %lu mode %d volts %.1f display 0x%04X\n", df.tune_new, ts.dmod_mode, (double)sim_adc_volts, (unsigned)mchf_display.DeviceCode);
    if (sf_check)   /* yellow: UHSDR's text line; green and yellow: its snap box and marker */
    {
        fprintf(man, "none %d %d 150 40 FFE0\n", (int)L->TextMsgLine.x, (int)L->TextMsgLine.y);
        fprintf(man, "none 0 120 64 60 FFE0 07E0\n");
        if (cwdec) fprintf(man, "none 0 106 60 14 FFFF\n");   /* the decoder's old " --wpm" box (CW_DECODER_WPM 0,108), white */   /* UHSDR's 320x240 snap box spot (SNAP_CARRIER 27,122), no layout field now */
    }
    if (ui && !strcmp(ui, "settext"))   /* the part 8 review: the FT8 station row in its edit, 8th of 8 shown (y 156) */
    {
        area("textlabel", 6, 156, 120, 20, 40);    /* "FT8 station" */
        area("textvalue", 232, 156, 80, 20, 40);   /* "VE[1]" */
        /* an edit, not the selected row's amber bar: no amber left of the value (the bar fills the label part;
         * an edit, text or number, keeps the row's dark background, 0x0841, so a count of lit pixels can't tell) */
        fprintf(man, "none 0 156 220 20 %04X\n", (unsigned)mv_rgb565(MV_AMB));
    }
    if (ui && !strncmp(ui, "gps", 3))   /* the GPS screen: its rows, the rose, its caption, the locator */
    {
        const int fix = !strcmp(ui, "gps") || !strcmp(ui, "gpscompass");
        area("gpslabels", 0, 17, 70, 210, 300);
        area("gpsvalues", 70, 17, 134, 210, fix ? 600 : 150);
        area("gpsrose", 204, 34, 116, 116, 150);
        area("gpscaption", 204, 150, 116, 18, 40);
        area("gpsgrid", 204, 170, 116, 30, 60);
        if (!strcmp(ui, "gpscompass"))   /* the compass module over the course (84.4, east): the needle west at 270.5; the tilt in the caption */
        {
            const mv_colours_t *mc = Pmr171MainView_Layout()->col;
            fprintf(man, "some gpsneedle %u %u %u %u %04X 8\n", 262u - 28u, 92u - 4u, 22u, 8u, (unsigned)mv_rgb565(mc->amb));
            /* "Compass P+3 R-1" is wider than the rose (2 * GP_R + 8, 116 px), so the GPS glue draws the tilt alone */
            const unsigned w = (unsigned)Pmr171Font_Width("P+3 R-1", P171_FONT_14);
            fprintf(man, "some gpscaptilt %u %u %u %u %04X 4\n", 262u - w / 2u, 150u, 9u, 18u, (unsigned)mv_rgb565(mc->fg));
        }
    }
    if (ui && (!strcmp(ui, "aprs") || !strcmp(ui, "aprsmsgs")))   /* the APRS list and messages: the head line and the rows */
    {
        area("aprshead", 0, 17, 320, 22, 100);
        area("aprsrows", 0, 40, 320, 185, 300);
    }
    if (ui && !strcmp(ui, "aprsdetail"))   /* a station's detail: its labels and values */
    {
        area("aprslabels", 0, 17, 80, 200, 300);
        area("aprsvalues", 120, 17, 200, 200, 300);
    }
    if (ui && !strncmp(ui, "acall", 5))   /* acall-2: A-CALL's fields and slots, and its state line */
    {
        area("aclrows", 0, 17, 320, 176, 300);
        area("aclstate", 0, 196, 320, 18, 30);
    }
    if (ui && !strncmp(ui, "radio", 5))   /* fmapp: the RADIO screen, its labels and values */
    {
        area("fmlabels", 0, 17, 80, 115, 300);
        area("fmvalues", 120, 17, 200, 115, 300);
    }
    if (ui && !strcmp(ui, "music"))   /* musicapp: the MUSIC screen, its labels and values */
    {
        area("mulabels", 0, 17, 80, 115, 300);
        area("muvalues", 120, 17, 200, 115, 300);
    }
    if (ui && !strcmp(ui, "keyer"))   /* keyer-ui: the KEYER screen, its 7 rows' labels and values */
    {
        area("kalabels", 0, 17, 80, 161, 300);
        area("kavalues", 120, 17, 200, 161, 300);
    }
    if (ui && !strncmp(ui, "hfss", 4))   /* the HFSS screen: its labels and values */
    {
        area("hoplabels", 0, 17, 80, 207, 300);
        area("hopvalues", 120, 17, 200, 207, 300);
    }
    if (ui && !strncmp(ui, "about", 5))   /* the About screen: its title, its rows, the scroll's mark */
    {
        area("abouttitle", 0, 16, 120, 32, 60);    /* "OpenPMR" */
        area("aboutlabels", 0, 48, 120, 168, 400);
        area("aboutvalues", 160, 48, 152, 168, 400);
        area("aboutmark", 316, 48, 2, 168, 300);
        if (!strcmp(ui, "aboutpick") || !strcmp(ui, "aboutscroll"))
            area("aboutpicked", 0, 195, 316, 20, 6000);   /* the picked row (the 8th shown) is filled, full width */
        if (!strcmp(ui, "aboutend"))
            area("aboutpickedend", 0, 195, 316, 20, 6000);   /* the last row picked: the 8th shown, filled */
    }
    if (ui && (!strcmp(ui, "modelask") || !strcmp(ui, "modelno")))   /* the model question's page */
    {
        area("modeltitle", 0, 14, 320, 48, 150);
        area("modellines", 0, 52, 320, 58, 150);
        area("modelkeys", 12, 128, 296, 74, 400);
        area("modelhint", 0, 214, 320, 20, 60);
    }
    if (ui && !strcmp(ui, "chanclose")) { area("scope", sd.Slayout->scope.x, sd.Slayout->scope.y, sd.Slayout->scope.w, sd.Slayout->scope.h, 300); area("wfall", sd.Slayout->wfall.x, sd.Slayout->wfall.y, sd.Slayout->wfall.w, sd.Slayout->wfall.h, 300); }   /* chan-draw */
    if (ui) { area("screen", 0, 0, 320, 240, 3000); dump(); return 0; }   /* the new screens: they must draw */
    area("freq", L->TUNE_FREQ.x, L->TUNE_FREQ.y, 10 * 16, 24, 200);
    { const mv_layout_t* m = Pmr171MainView_Layout();   /* the main view's S-meter: no SM_IND in our layout (legacy-layouts) */
      area("smeter", m->smeter.x, m->smeter.y, m->smeter.w, m->smeter.h, 200); }
    if (!wf_only && !tsg_words) area("scope", sd.Slayout->scope.x, sd.Slayout->scope.y, sd.Slayout->scope.w, sd.Slayout->scope.h, 300);
    /* where the scenes' settings show, for check.py's comparison of the scenes */
    const uint32_t th = UiLcdHy28_TextHeight(0);
    region("freq", L->TUNE_FREQ.x, L->TUNE_FREQ.y, 10 * 16, 24);
    region("mode", 0, 0, 254, 16);   /* the main view's status strip, to its items' end (the sim has no RTC) */
    region("svolt", 254, 0, 66, 16);   /* the strip's volts box (316 less 58 for "--.- V"): the supply on a warning */
    (void)th;
    region("volt", 316 - 10 * 9, 50, 10 * 9, 17);   /* the VFO line's right (layout vfo): the meter reading, never the supply (screen-diffs) */
    if (battery || batgreen || batyellow)   /* battery-colour: the strip's volts in their level's colour, none of the other two */
    {
        const mv_bat_t want = battery ? MV_BAT_RED : batgreen ? MV_BAT_GREEN : MV_BAT_YELLOW;
        const unsigned c[3] = { mv_rgb565(mv_bat_rgb(MV_BAT_GREEN)), mv_rgb565(mv_bat_rgb(MV_BAT_YELLOW)), mv_rgb565(mv_bat_rgb(MV_BAT_RED)) };
        const int k = (int)want - (int)MV_BAT_GREEN;
        fprintf(man, "some svoltc 254 0 66 16 %04X 6\n", c[k]);
        fprintf(man, "none 254 0 66 16 %04X %04X\n", c[(k + 1) % 3], c[(k + 2) % 3]);
        /* the VFO line never shows the supply, red included (screen-diffs): no level colour there */
        fprintf(man, "none %u 50 %u 17 %04X %04X %04X\n", 316u - 10u * 9u, 10u * 9u, c[0], c[1], c[2]);
    }
    if (!spec_only && !tsg_words) area("wfall", sd.Slayout->wfall.x, sd.Slayout->wfall.y, sd.Slayout->wfall.w, sd.Slayout->wfall.h, 300);
    dump();
    return 0;
}

static void dump(void)
{
    fprintf(man, "lost %u\n", (unsigned)pmr171_text_lost);   /* text cut or refused, key bar items left out */
    fclose(man);
    int fd = host_create(stream_path);
    if (fd < 0) { fprintf(stderr, "stream\n"); exit(2); }
    host_write(fd, rec, rec_len);
    host_close(fd);
}

/* pmr171_crypt_glue.c, not built here: Crypt off, so the strip shows no lock and no receive line */
void Pmr171Hop_Words(char *mark, size_t nm, char *amber, size_t na)   /* Hop off in the sim */
{
    if (nm) mark[0] = 0;
    if (na) amber[0] = 0;
}

void Pmr171Crypt_Words(char *lock, size_t nl, char *rx, size_t nr)
{
    if (nl) { lock[0] = 0; }
    if (nr) { rx[0] = 0; }
}
