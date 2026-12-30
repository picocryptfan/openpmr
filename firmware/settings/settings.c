/* SPDX-License-Identifier: GPL-3.0-or-later
 * settings: the Settings app's table (settings.h). The 22 rows of the old SET page, with their
 * meaning unchanged, and the SWR trip. */
#include "settings.h"
#include <string.h>
#include <stdio.h>

static const st_opt_t o_labels[] ST_BANK2 = { "hide after 5 s", "always on", "" };
static const st_opt_t o_step[] ST_BANK2 = { "1 Hz", "10 Hz", "50 Hz", "100 Hz", "1 kHz", "10 kHz", "100 kHz", "1 MHz", "" };
static const st_opt_t o_linked[] ST_BANK2 = { "never", "when linked", "" };   /* linked-off: 0 never, the default (the owner, 11 Dec 2026) */
static const st_opt_t o_mictype[] ST_BANK2 = { "electret", "dynamic", "" };   /* menu-out-fix: UHSDR's Mic Type, 0 and 14 dB */
static const st_opt_t o_cwoff[] ST_BANK2 = { "TX", "RX", "shift", "" };   /* UHSDR's CW Freq. Offset */
static const st_opt_t o_beacon[] ST_BANK2 = { "off", "QRSS", "DFCW", "" };
static const st_opt_t o_lsbusb[] ST_BANK2 = { "off", "on", "on, USB on 60m", "" };   /* menu-out-fix-2: UHSDR's LSB/USB Auto Select */
static const st_opt_t o_iqmode[] ST_BANK2 = { "off", "+6 kHz", "-6 kHz", "+12 kHz", "-12 kHz", "" };   /* UHSDR's RX/TX freq xlate */
static const st_opt_t o_apps[] ST_BANK2 = { "all", "used ones first", "" };
static const st_opt_t o_offon[] ST_BANK2 = { "off", "on", "" };
static const st_opt_t o_oneeds[] ST_BANK2 = { "1 W", "2.5 W", "5 W", "7 W", "" };   /* tune-wire */
static const st_opt_t o_thold[] ST_BANK2 = { "Radio's tuner", "Outside tuner", "" };   /* tune-outside */
static const st_opt_t o_tsearch[] ST_BANK2 = { "stock", "long", "" };   /* tuner-stock-search: TUN_SEARCH_STOCK, _LONG */
static const st_opt_t o_calib[] ST_BANK2 = { "not imported", "imported", "" };   /* settings-g11: PMR171_CALIB_IMPORTED */
static const st_opt_t o_bkin[] ST_BANK2 = { "semi", "" };   /* UHSDR's keying: sends at once, back after the TX to RX delay */
const char st_text_chars[] ST_BANK2 = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-";
static const st_opt_t o_ft8[] ST_BANK2 = { "off", "FT8", "FT4", "JS8", "JS8 fast", "JS8 turbo", "JS8 slow", "WSPR", "Olivia", "" };   /* pmr171_ft8_glue.h */
static const st_opt_t o_aclmode[] ST_BANK2 = { "CW", "RTTY", "PSK31", "Feld Hell", "" };   /* acall.h acl_mode */
static const st_opt_t o_olivia[] ST_BANK2 = { "Olivia 4/125", "Olivia 4/250", "Olivia 8/250", "Olivia 8/500", "Olivia 16/500",
    "Olivia 16/1000", "Olivia 32/1000", "Olivia 64/2000", "Contestia 4/125", "Contestia 4/250", "Contestia 8/250", "Contestia 8/500",
    "Contestia 16/500", "Contestia 16/1000", "Contestia 32/1000", "Contestia 64/2000", "" };   /* pmr171_olivia_glue.c pairs */
static const st_opt_t o_usb_ctl[] ST_BANK2 = { "Ask on the radio", "Allow", "" };   /* OPCTL_USB_* (usb-control) */
/* usb-control: the Mode key's modes by uk_mode number (uikeys.h, test_settings checks the names), then "other" */
static const st_opt_t o_mode[] ST_BANK2 = { "LSB", "USB", "CW", "AM", "FM", "RTTY", "PSK31", "FT8", "JS8", "-", "WSPR", "DIGI",
    "FT4", "Olivia", "NavTex", "DSC", "Feld Hell", "APRS", "SSTV", "WeFax", "other", "" };
static const st_opt_t o_decoder[] ST_BANK2 = { "off", "NavTex", "DSC HF", "DSC VHF", "Feld Hell", "APRS", "SSTV", "WeFax", "" };
static const st_opt_t o_lpm[] ST_BANK2 = { "60", "90", "120", "240", "" };
static const st_opt_t o_ioc[] ST_BANK2 = { "576", "288", "" };
static const st_opt_t o_agc[] ST_BANK2 = { "very long", "long", "slow", "medium", "fast", "off", "" };
static const st_opt_t o_dspmode[] ST_BANK2 = { "off", "NR", "auto notch", "NR and auto notch", "manual notch", "TONE", "" };   /* app-noise: dspctl.h DSPCTL_* */
static const st_opt_t o_nrtype[] ST_BANK2 = { "spectral", "leaky LMS", "" };
static const st_opt_t o_rxmodel[] ST_BANK2 = { "0", "1", "2", "3", "4", "5", "6", "7", "not set", "" };   /* the stock model number; its name from st_model_name */
static const st_opt_t o_dbm[] ST_BANK2 = { "off", "dBm", "dBm/Hz", "" };   /* ts.display_dbm */
static const st_opt_t o_wfcol[] ST_BANK2 = { "grey", "hot and cold", "rainbow", "blue", "grey inverted", "" };   /* ui_spectrum.h WFALL_* */
static const st_opt_t o_range[] ST_BANK2 = { "filters", "regional", "wide open", "" };   /* txp_range_choice_t */
static const st_help_t h_range[] ST_BANK2 = {
    "Transmit wherever the radio's filters and PA cover. The default.",
    "Only the bands of the region set below, inside what the filters cover.",
    "Anywhere the radio tunes. The SWR trip and the other protections still hold.",
};
static const st_opt_t o_region[] ST_BANK2 = { "not set", "IARU region 1", "IARU region 2", "IARU region 3",
                                              "Canada", "United States", "" };   /* txp_region_t */
static const st_opt_t o_tot[] ST_BANK2 = { "40 s", "41 s", "42 s", "43 s", "44 s", "45 s", "46 s", "47 s", "48 s", "49 s", "50 s", "51 s", "52 s", "53 s", "54 s", "55 s", "56 s", "57 s", "58 s", "59 s", "60 s",
    "off", "2 min", "3 min", "5 min", "10 min", "" };   /* 437, from 40: tx-timer-long */
static const st_opt_t o_thr[] ST_BANK2 = { "40 C", "41 C", "42 C", "43 C", "44 C", "45 C", "46 C", "47 C", "48 C", "49 C", "50 C", "51 C", "52 C", "53 C", "54 C", "55 C", "56 C", "57 C", "58 C", "59 C", "60 C", "61 C", "62 C", "63 C", "64 C", "65 C",
    "off", "" };   /* 637, from 40: full-power */
static const st_opt_t o_tunepwr[] ST_BANK2 = { "30", "29", "28", "27", "26", "25", "24", "23", "22", "21", "20", "19", "18", "17", "16", "15", "14", "13", "12", "11", "10", "9", "8", "7", "6",
    "5", "4", "3", "2", "1", "as TX power", "" };   /* steps-30: the level index is 30 - step, 30 keep the TX step */
static const st_opt_t o_pwrby[] ST_BANK2 = { "Watts", "Steps", "" };   /* pmr171_pwr_by */
#ifdef PMR171_DEV_BIAS
static const st_opt_t o_devbias[] ST_BANK2 = { "off", "half", "full", "" };   /* pmr171_dev_bias */
#endif
static const st_opt_t o_txsrc[] ST_BANK2 = { "mic", "line in left", "line in right", "USB audio", "USB I/Q", "" };   /* TX_AUDIO_* */
static const st_opt_t o_layout[] ST_BANK2 = { "1/3", "2/5", "1/2", "waterfall only", "spectrum only", "" };   /* mainview.h mv_disp */
static const st_opt_t o_clock[] ST_BANK2 = { "from GPS", "from the laptop", "set by hand", "" };
static const st_opt_t o_mask[] ST_BANK2 = { "not asked", "PMR-171", "TX at own risk", "receive only", "" };   /* owner-asks: rfp_board.h RFP_ASK_* */
static const st_help_t h_mask[] ST_BANK2 = {
    "Asked at the next start if the saved model names another radio. Until then, receive only.",
    "This radio is a PMR-171: it runs as one, TX under every usual rule.",
    "Not a PMR-171: TX is untested here, on at your own risk, every rule and protection kept.",
    "Not a PMR-171: receive only." };
static const st_opt_t o_meter[] ST_BANK2 = { "S units", "dBm", "supply volts", "" };   /* the main view's meter choice */
static const st_opt_t o_aprs_path[] ST_BANK2 = { "none", "WIDE1-1", "WIDE1-1,WIDE2-1", "" };   /* APRS_PATH_MAX 2 */
static const st_opt_t o_aprs_sym[] ST_BANK2 = { "car", "house", "walker", "bicycle", "truck", "boat", "" };   /* APRS_SYM_MAX 5 */
static const st_opt_t o_crypt_rx[] ST_BANK2 = { "clear and sealed", "sealed only", "" };   /* settings-g7-10 */
static const st_opt_t o_hop_set[] ST_BANK2 = { "a range", "stored channels", "" };
static const st_opt_t o_hop_pat[] ST_BANK2 = { "keyed", "in order", "" };
static const st_opt_t o_hop_time[] ST_BANK2 = { "auto", "GPS only", "bursts only", "" };
static const st_opt_t o_usbsdr[] ST_BANK2 = { "receive audio", "I/Q for SDR", "" };   /* PMR171_USB_SDR_* */
static const st_opt_t o_rs232[] ST_BANK2 = { "off", "stock baud", "4800", "9600", "19200", "38400", "57600", "115200", "" };   /* PMR171_RS232_* */
static const st_opt_t o_swr[] ST_BANK2 = { "off", "1.5", "1.6", "1.7", "1.8", "1.9", "2.0", "2.1", "2.2", "2.3", "2.4", "2.5", "2.6", "2.7", "2.8", "2.9", "3.0", "3.1", "3.2", "3.3", "3.4", "3.5", "3.6", "3.7", "3.8", "3.9", "4.0", "4.1", "4.2", "4.3", "4.4", "4.5", "4.6", "4.7", "4.8", "4.9", "5.0", "5.1", "5.2", "5.3", "5.4", "5.5", "5.6", "5.7", "5.8", "5.9", "6.0", "6.1", "6.2", "6.3", "6.4", "6.5", "6.6", "6.7", "6.8", "6.9", "7.0", "7.1", "7.2", "7.3", "7.4", "7.5", "7.6", "7.7", "7.8", "7.9", "8.0", "" };   /* SWR x10 from 14 (off); 15 on: o_swr + 1 */
static const st_opt_t o_preamp[] ST_BANK2 = { "A", "B", "" };   /* RXP_AB_* */
static const st_opt_t o_open[] ST_BANK2 = { "press the knob", "" };
static const st_opt_t o_keyer[] ST_BANK2 = { "iambic B", "iambic A", "straight key", "ultimatic", "bug", "" };   /* CW_KEYER_MODE_* */
static const st_opt_t o_tones[] ST_BANK2 = { "off", "67.0 Hz", "69.3 Hz", "71.9 Hz", "74.4 Hz", "77.0 Hz", "79.7 Hz", "82.5 Hz", "85.4 Hz", "88.5 Hz", "91.5 Hz", "94.8 Hz", "97.4 Hz", "100.0 Hz", "103.5 Hz", "107.2 Hz", "110.9 Hz", "114.8 Hz", "118.8 Hz", "123.0 Hz", "127.3 Hz", "131.8 Hz", "136.5 Hz", "141.3 Hz", "146.2 Hz", "150.0 Hz", "151.4 Hz", "156.7 Hz", "159.8 Hz", "162.2 Hz", "165.5 Hz", "167.9 Hz", "171.3 Hz", "173.8 Hz", "177.3 Hz", "179.9 Hz", "183.5 Hz", "186.2 Hz", "189.9 Hz", "192.8 Hz", "196.6 Hz", "199.5 Hz", "203.5 Hz", "206.5 Hz", "210.7 Hz", "213.8 Hz", "218.1 Hz", "221.3 Hz", "225.7 Hz", "229.1 Hz", "233.6 Hz", "237.1 Hz", "241.8 Hz", "245.5 Hz", "250.3 Hz", "254.1 Hz", "no tone", "" };   /* fm_subaudible_tone_table.h, 0 off */
static const st_opt_t o_fmdev[] ST_BANK2 = { "2.5 kHz", "5 kHz", "" };
static const st_opt_t o_burst[] ST_BANK2 = { "off", "1750 Hz", "2135 Hz", "" };   /* fm_tone_burst_freq */
static const st_opt_t o_srange[] ST_BANK2 = { "the band", "two channels", "channels list", "" };
static const st_opt_t o_onsig[] ST_BANK2 = { "wait until it drops", "stay a while", "stop", "" };
static const st_help_t h_onsig[] ST_BANK2 = {
    "On a signal the scan waits until it drops, then the wait below, then goes on.",
    "On a signal the scan stays the time below, then goes on.",
    "On a signal the scan stops there for good.",
};

#define A ST_M_ALL
/* key, group, kind, flags, models, mul, lo, hi, step, label, unit, zero, choices, helps, help */
/* menu-out-fix-5: UHSDR's colour list (mchf_color_t order), the TX meter, the frequency font, the CW decoder's spike canceller,
   the TX filter (0 its own choice) */
static const st_opt_t o_colour[] ST_BANK2 = { "white", "grey", "blue", "red 1", "red 2", "red 3", "magenta", "green", "cyan", "yellow", "orange", "cream", "black", "grey 1", "grey 2", "grey 3", "grey 4", "grey 5", "grey 6", "" };
static const st_opt_t o_txmeter[] ST_BANK2 = { "SWR", "audio", "ALC", "" };
static const st_opt_t o_cwspike[] ST_BANK2 = { "off", "spike", "short", "" };
static const st_opt_t o_txfilt[] ST_BANK2 = { "standard", "soprano", "tenor", "bass", "" };
static const st_help_t h_cwspike[] ST_BANK2 = {
    "No canceller.",
    "Cancels single spikes.",
    "Cancels pulses too short for a dit." };
static const st_help_t h_txfilt[] ST_BANK2 = {
    "0, the stored default: the same filter as soprano.",
    "Soprano: the default filter.",
    "Tenor: a wider filter with more treble.",
    "Bass: a wider filter with more bass." };

const st_entry_t st_table[ST_ROWS] ST_BANK2 = {
    { 497, 0, ST_NUM, ST_F_REV, A, 1, 0, 5, 1, "Brightness", "", "", NULL, NULL, "How bright the screen is." },
    { 177, 0, ST_NUM, 0, A, 10, 0, 15, 1, "Screen sleep", " s", "off", NULL, NULL,
      "After this long with no key, the screen sleeps. The first key only wakes it." },
    { 549, 0, ST_LIST, 0, A, 1, 0, 1, 1, "Key labels", "", "", o_labels, NULL,
      "The bottom line names the keys that matter on the screen you are on." },
    { 550, 0, ST_LIST, 0, A, 1, 0, 1, 1, "Linked view", "", "", o_linked, NULL,
      "With a laptop or phone in control, the screen can show a simpler view: frequency and mode." },
    { 561, 0, ST_LIST, 0, A, 1, 0, 4, 1, "Screen layout", "", "", o_layout, NULL,
      "The spectrum's share of the screen, or the waterfall or spectrum alone. Holding NR steps it too." },
    { 551, 0, ST_LIST, ST_F_STORED, A, 1, 0, 1, 1, "Apps shown", "", "", o_apps, NULL, "The order of the apps screen." },
    { 495, 0, ST_ONOFF, 0, A, 1, 0, 1, 1, "Key light", "", "", o_offon, NULL,
      "The keys' backlight. It goes off while the screen sleeps." },
    { 496, 0, ST_NUM, ST_F_REV, A, 1, 0, 5, 1, "LED brightness", "", "", NULL, NULL, "How bright the green LED is." },
    { 359, 0, ST_LIST, 0, A, 1, 0, 2, 1, "Signal in dBm", "", "", o_dbm, NULL,
      "The signal's power inside the filter, in dBm or dBm per Hz, good to about 3 dB." },
    { 81, 0, ST_NUM, 0, A, 1, 0, 30, 1, "Spectrum speed", "", "off", NULL, NULL,
      "Lower is faster. Off stops the spectrum." },
    { 291, 0, ST_NUM, 0, A, 1, 0, 30, 1, "Waterfall speed", "", "off", NULL, NULL,
      "Lower is faster. Off stops the waterfall." },
    { 179, 0, ST_LIST, 0, A, 1, 0, 4, 1, "Waterfall colours", "", "", o_wfcol, NULL, "The waterfall's colours." },
    { 670, 0, ST_LIST, 0, A, 1, 0, 2, 1, "Meter", "", "", o_meter, NULL, "What the VFO line shows on its right. Its key changes it too." },
    { 82, 0, ST_NUM, 0, A, 1, 1, 20, 1, "Scope smoothing", "", "", NULL, NULL,
      "The scope trace's low-pass filter, 1 to 20. Low: fast and nervous. High: slow and calm." },   /* menu-out-fix-2 */
    { 155, 0, ST_NUM, 0, A, 1, 1, 50, 1, "Scope AGC rate", "", "", NULL, NULL,
      "How fast the scope and waterfall levels follow the signal, 1 to 50." },   /* menu-out-fix-2 */
    { 182, 0, ST_NUM, 0, A, 1, 10, 225, 5, "Waterfall contrast", "", "", NULL, NULL,
      "Fits the signal levels to the waterfall's colours, 10 to 225." },   /* menu-out-fix-2 */
    { 180, 0, ST_NUM, 0, A, 1, 1, 5, 1, "Waterfall step", "", "", NULL, NULL,
      "How many lines the waterfall moves in each screen update, 1 to 5." },   /* menu-out-fix-2 */
    /* menu-out-fix-5 */
    { 90, 0, ST_LIST, 0, A, 1, 0, 18, 1, "TX carrier colour", "", "", o_colour, NULL,
      "Colour of the line that marks the TX carrier in the spectrum and waterfall. Grey 4 by default." },
    { 412, 0, ST_NUM, 0, A, 1, 1, 100, 1, "S-meter attack", "", "", NULL, NULL,
      "How quickly the S-meter rises with a signal. Higher is quicker. 50 by default." },
    { ST_KEY_NONE + 33, 0, ST_NUM, 0, A, 1, 1, 100, 1, "S-meter decay", "", "", NULL, NULL,
      "How quickly the S-meter falls when a signal fades. Higher is quicker. 5 by default." },
    { 156, 0, ST_LIST, 0, A, 1, 0, 2, 1, "TX meter", "", "", o_txmeter, NULL,
      "What the lower meter shows while transmitting. SWR by default." },
    /* menu-out-fix-7: FLAGS1, FLAGS2 and EXPFLAGS1 bits the image reads, one row each */
    { ST_KEY_NONE + 41, 0, ST_ONOFF, 0, A, 1, 0, 1, 1, "Knobs follow TX", "", "", o_offon, NULL,
      "On by default: on TX and back, the on-screen knob items switch between their RX and TX ones." },
    { 309, 1, ST_NUM, 0, A, 1, 0, 20, 1, "Key beep", "", "off", NULL, NULL, "A short beep on each key." },
    { 308, 1, ST_NUM, 0, A, 1, 200, 3000, 25, "Beep pitch", " Hz", "", NULL, NULL, "The key beep's pitch." },
    { ST_KEY_NONE + 58, 1, ST_NUM, 0, A, 1, 0, 30, 1, "Volume", "", "muted", NULL, NULL,   /* ctl-rx: the Audio panel's Volume (RXP_SVOL) */
      "The speaker and headphone volume, as the Audio panel and the mute key set it." },
    { 10, 1, ST_NUM, 0, A, 1, 8, 30, 1, "Volume limit", "", "", NULL, NULL,
      "The highest the volume knob goes, for the speaker and headphones." },
    { 488, 1, ST_NUM, 0, A, 1, 50, 80, 2, "Handset volume", "", "", NULL, NULL,
      "The front handset's level at the top volume step, as the stock's HVOL. 64 by default." },   /* dead-settings */
    { 372, 1, ST_NUM, 0, A, 1, 1, 80, 1, "Line out level", "", "", NULL, NULL,
      "The level at the line out jack. The volume knob does not change it." },
    { 360, 1, ST_NUM, 0, A, 1, -20, 20, 1, "RX bass", " dB", "", NULL, NULL, "The receive EQ's low shelf, at 250 Hz." },
    { 361, 1, ST_NUM, 0, A, 1, -20, 20, 1, "RX treble", " dB", "", NULL, NULL, "The receive EQ's high shelf, at 3.5 kHz." },
    { 649, 1, ST_NUM, 0, A, 1, -20, 20, 1, "RX EQ 500 Hz", " dB", "", NULL, NULL, "A peak at 500 Hz in the receive EQ: body." },
    { 650, 1, ST_NUM, 0, A, 1, -20, 20, 1, "RX EQ 1 kHz", " dB", "", NULL, NULL, "A peak at 1 kHz in the receive EQ." },
    { 651, 1, ST_NUM, 0, A, 1, -20, 20, 1, "RX EQ 2 kHz", " dB", "", NULL, NULL, "A peak at 2 kHz in the receive EQ: presence." },
    { 492, 1, ST_NUM, 0, A, 1, 0, 15, 1, "Bluetooth volume", "", "", NULL, NULL, "The Bluetooth module's volume." },
    { 493, 1, ST_NUM, 0, A, 1, 0, 15, 1, "Bluetooth mic", "", "", NULL, NULL,
      "The Bluetooth module's mic level, on modules that have one." },
    { 494, 1, ST_NUM, 0, A, 1, 0, 15, 1, "Bluetooth music", "", "", NULL, NULL, "The Bluetooth volume while MUSIC is open." },
    { 169, 2, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "TX lock", "", "", o_offon, NULL,
      "Off by default. On, the radio will not transmit at all until you turn it off here." },
    { 490, 2, ST_LIST, ST_F_TX, A, 1, 0, 2, 1, "TX range", "", "", o_range, h_range, "" },
    { 433, 2, ST_LIST, ST_F_TX, A, 1, 0, 5, 1, "Region", "", "", o_region, NULL,
      "1 Europe, Africa, Mideast, Russia, Mongolia; 2 Americas, Greenland, Hawaii; 3 Asia, Iran, Pacific" },
    { 426, 2, ST_NUM, ST_F_TX, A, 1, 2, 10, 1, "SWR trip", ":1", "", NULL, NULL,
      "Transmit stops when the SWR goes above this. 2 is the lowest: it is never off." },
    /* power-steps-3: the watt limit right after the SWR trip, a trip as it is (the owner, 9 Dec 2026) */
    /* watt-protect: one watt protection on every band, always on (the owner, 16 Dec 2026, Q5); 673, the old HF
     * limit's id, so its value is kept; 672 (on/off) and 674 (VHF/UHF) are gone (development/hidden-settings.md) */
    { 673, 2, ST_NUM, ST_F_TX, A, 1, 1, 50, 1, "Watt protection", " W", "", NULL, NULL,
      "Always on: over this, TX stops. It acts at the shown watts or sooner. VHF/UHF: 6 W at most." },
    /* pa-temp-limit: beside the SWR trip and the watt limit (the owner, 16 Dec 2026) */
    { 878, 2, ST_NUM, ST_F_TX, A, 1, 40, 70, 1, "PA temp limit", " C", "", NULL, NULL,
      "At this PA heat transmit stops, until the PA is 6 C cooler. PA throttle from cuts power before." },
    /* full-power: beside it (the owner, 30 Dec 2026: "Throttle at 50. But both needs setting in the menu") */
    { 637, 2, ST_LIST, ST_F_TX, A, 1, 40, 66, 1, "PA throttle from", "", "", o_thr, NULL,
      "From here power is held to step 20, then 15, 10 and 1 by the limit. Off: only the limit acts." },
    /* tx-meter: the forward and reflected readings x this, so the watt limit acts on real watts */
    { 988, 2, ST_NUM, ST_F_TX, A, 1, 50, 5000, 10, "Power meter scale", " %", "", NULL, NULL,
      "The shown watts x this, after the meter's curve. 100: none. An older scale isn't kept." },
    /* pwr-watts: one power setting in watts for every band, from each band's power table (store 989) */
    { 989, 2, ST_NUM, ST_F_TX | ST_F_GLUE, A, 1, 0, 500, 5, "Power in watts", "", "steps", NULL, NULL,
      "About means a guess: between the bands, or on a band not measured at your power range. No table: steps." },
    { 1014, 2, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "100 % means 20 W", "", "", o_offon, NULL,   /* watts-power: CAT 0x28 */
      "On: a program's power percent is watts, 0.2 W each. Off: 100 % is step 25." },
    { 1015, 2, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "Power set by", "", "", o_pwrby, NULL,   /* watts-screen */
      "Watts: the knob and the keys set watts. Steps: the stock's steps, 1 to 30." },
    /* spur-guard: off, TX from 28.0 to 29.7 MHz, and from 50.0 to 54.0 MHz over the IF path, is refused (TXR_SPUR) */
    { 1012, 2, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "10 m and 6 m TX", "", "", o_offon, NULL,
      "TX on 10 m and 6 m can send stray signals. On: only for a dummy load or tests." },
#ifdef PMR171_DEV_BIAS   /* bias-offset: a test image's row, no store id: off at every start */
    { ST_KEY_NONE + 64, 2, ST_LIST, ST_F_TX, A, 1, 0, 2, 1, "10 and 17 m bias", "", "", o_devbias, NULL,
      "Test image, power range 1: more bias toward 80 m's, and more heat. Read at key-up, never saved." },
#endif
    /* pwr-table: the power table's points (firmware/pwrtab, store ids 880-963); the first two pick which point */
    { ST_KEY_NONE + 54, 2, ST_NUM, ST_F_TX, A, 1, 0, 16, 1, "Power table band", "", "", NULL, NULL,
      "Which band's measured points the rows below show: the drive's band index, 0-16." },
    { ST_KEY_NONE + 55, 2, ST_NUM, ST_F_TX, A, 1, 1, 6, 1, "Power table point", "", "", NULL, NULL,
      "Which of the band's 6 measured points the rows below show." },
    { ST_KEY_NONE + 56, 2, ST_NUM, ST_F_TX, A, 1, 0, 30, 1, "Point step", "", "empty", NULL, NULL,
      "The power step the point was measured at, up to the radio's top step. Stored by Save point." },
    { ST_KEY_NONE + 57, 2, ST_NUM, ST_F_TX | ST_F_GLUE, A, 1, 0, 2047, 1, "Point watts", "", "", NULL, NULL,
      "In tenths of a watt (123: 12.3 W), as an outside meter read at that step on FM. Stored by Save point." },
    /* #66 blocking 2: the point is stored only here, as the two rows above show it */
    { ST_KEY_NONE + 60, 2, ST_ACTION, ST_F_TX, A, 1, 0, 0, 1, "Save point", "", "", o_open, NULL,
      "Stores the point's step and watts as shown above. Nothing is stored before this." },
    { 437, 2, ST_LIST, ST_F_TX, A, 1, 40, 65, 1, "TX timer", "", "", o_tot, NULL,   /* tx-timer-long: txpr_tot_s reads it */
      "Transmit ends after this long, at every power level. Release PTT to key again." },
    { 313, 2, ST_LIST, ST_F_TX | ST_F_GLUE, A, 1, 0, 30, 1, "Tune power", "", "", o_tunepwr, NULL,
      "What a tune sends, on this band. Kept as a power step (red above 25), so another band gives other watts." },
    { 5, 2, ST_LIST, ST_F_TX, A, 1, 0, 4, 1, "TX audio from", "", "", o_txsrc, NULL,
      "Where transmit audio comes from, but in CW." },
    { 78, 2, ST_NUM, ST_F_TX, A, 1, 2, 99, 1, "Mic gain", "", "", NULL, NULL, "The mic's gain. The mode panel sets it too." },
    { 79, 2, ST_NUM, ST_F_TX | ST_F_GLUE, A, 1, 3, 31, 1, "Line in gain", "", "", NULL, NULL,
      "The line in jack's gain. With USB audio or USB I/Q, the computer's audio level sets TX." },
    { 655, 2, ST_NUM, 0, A, 1, 0, 10, 1, "TX compressor", "", "off", NULL, NULL,
      "More each step; UHSDR's own is held at its gentlest. Not on data modes." },
    { 364, 2, ST_NUM, 0, A, 1, -20, 5, 1, "TX bass", " dB", "", NULL, NULL, "The transmit EQ's low shelf, at 300 Hz." },
    { 365, 2, ST_NUM, 0, A, 1, -20, 5, 1, "TX treble", " dB", "", NULL, NULL, "The transmit EQ's high shelf, at 1.7 kHz." },
    { 652, 2, ST_NUM, 0, A, 1, -20, 20, 1, "TX EQ 500 Hz", " dB", "", NULL, NULL, "A peak at 500 Hz in the transmit EQ: body." },
    { 653, 2, ST_NUM, 0, A, 1, -20, 20, 1, "TX EQ 1 kHz", " dB", "", NULL, NULL, "A peak at 1 kHz in the transmit EQ." },
    { 654, 2, ST_NUM, 0, A, 1, -20, 20, 1, "TX EQ 2 kHz", " dB", "", NULL, NULL, "A peak at 2 kHz in the transmit EQ: presence." },
    { 506, 2, ST_ONOFF, 0, A, 1, 0, 1, 1, "VOX", "", "", o_offon, NULL,
      "Keys TX on USB TX audio, and in DIGI on mic. Not in CW, RTTY, PSK. 3 s of quiet first. Locked: off, then on." },
    { 507, 2, ST_NUM, 0, A, 1, 0, 100, 1, "VOX level", " %", "off", NULL, NULL,
      "The USB audio level that keys VOX, % of full scale. It drops 0.5 s after." },
    { 16, 2, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "Mic type", "", "", o_mictype, NULL,
      "Electret is recommended. Dynamic adds 14 dB: with an electret mic it distorts badly." },   /* menu-out-fix */
    /* menu-out-fix-5 */
    { 363, 2, ST_LIST, ST_F_TX, A, 1, 0, 3, 1, "TX audio filter", "", "", o_txfilt, h_txfilt,
      "The filter on SSB and AM TX audio. Stored 0 by default, which uses the soprano filter." },
    /* menu-out-fix-7 */
    { 170, 2, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "SSB TX filter", "", "", o_offon, NULL,
      "On by default: SSB TX audio is filtered. Off: it goes out unfiltered." },
    { ST_KEY_NONE + 42, 2, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "AM TX filter", "", "", o_offon, NULL,
      "On by default: AM TX audio is filtered. Off: it goes out unfiltered." },
    { ST_KEY_NONE + 43, 2, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "TX mutes line out", "", "", o_offon, NULL,
      "Off by default: with translation off, or in CW, the line out carries a TX channel. On: muted on TX." },
    { 4, 3, ST_LIST, 0, A, 1, 0, 7, 1, "Tuning step", "", "", o_step, NULL,
      "The knob's step on the home screens. Pressing the knob changes it too." },
    { ST_KEY_NONE + 59, 3, ST_NUM, 0, A, 1, 0, 100, 2, "RF gain", "", "", NULL, NULL,   /* ctl-rx: the RF and IF panel's RF gain (RXP_RFG) */
      "The receiver's front end gain, as the RF and IF panel sets it. With preamp B it goes to 48." },
    { ST_KEY_NONE + 62, 3, ST_LIST, 0, A, 1, 0, 1, 1, "Preamp", "", "", o_preamp, NULL,   /* preamp-row: the RF and IF panel's Preamp A/B (RXP_AMP) */
      "The RF and IF panel's Preamp A/B. For now all B does is keep RF gain at 48 or less." },
    { 375, 3, ST_LIST, 0, A, 1, 0, 5, 1, "AGC", "", "", o_agc, NULL, "How fast the receive gain follows the signal. Off holds it." },
    { 376, 3, ST_NUM, 0, A, 1, -20, 120, 1, "AGC threshold", " dB", "", NULL, NULL, "The AGC's knee: the level it starts to act at." },
    { ST_KEY_NONE + 65, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "NB", "", "", o_offon, NULL,   /* app-noise: the DSP panel's NB, a bit of the DSP state's store id */
      "The noise blanker, as the DSP panel turns it on and off. On at level 0 it goes to level 6." },
    { 76, 3, ST_NUM, 0, A, 1, 0, 15, 1, "NB level", "", "", NULL, NULL, "How hard the noise blanker cuts pulses, with NB on." },
    { 565, 3, ST_NUM, 0, A, 1, 0, 1000, 10, "NB time", " ms", "", NULL, NULL,
      "The time constant of the level the noise blanker holds pulses against." },
    { ST_KEY_NONE + 66, 3, ST_LIST, 0, A, 1, 0, 5, 1, "DSP mode", "", "", o_dspmode, NULL,   /* app-noise: the DSP panel's NR, notches and TONE */
      "NR, the notches and TONE, as the DSP panel sets them. None runs in FM." },
    { 161, 3, ST_NUM, 0, A, 1, 1, 200, 5, "NR strength", "", "", NULL, NULL, "The spectral noise reduction's strength, with NR on." },
    { 563, 3, ST_LIST, 0, A, 1, 0, 1, 1, "NR type", "", "", o_nrtype, NULL, "Which noise reduction NR runs. The mode panel sets it too." },
    { 564, 3, ST_NUM, 0, A, 1, 1, 1000, 1, "LMS gain", "", "", NULL, NULL, "The leaky LMS noise reduction's gain: higher adapts faster." },
    { 356, 3, ST_NUM, 0, A, 1, 200, 5000, 5, "Notch frequency", " Hz", "", NULL, NULL, "The manual notch's frequency. The DSP panel sets it too." },   /* app-noise */
    { 648, 3, ST_NUM, 0, A, 1, 10, 600, 10, "Notch width", " Hz", "", NULL, NULL, "The manual notch's width. The mode panel sets it too." },
    { 656, 3, ST_NUM, 0, A, 1, 0, 1000, 50, "SSB edge low", " Hz", "", NULL, NULL, "The receive passband's low edge in SSB on the Custom filter path." },
    { 657, 3, ST_NUM, 0, A, 1, 1000, 5000, 50, "SSB edge high", " Hz", "", NULL, NULL, "The receive passband's high edge in SSB on the Custom filter path." },
    { 658, 3, ST_NUM, 0, A, 1, 0, 1500, 50, "CW edge low", " Hz", "", NULL, NULL, "The receive passband's low edge in CW on the Custom filter path." },
    { 659, 3, ST_NUM, 0, A, 1, 200, 2000, 50, "CW edge high", " Hz", "", NULL, NULL, "The receive passband's high edge in CW on the Custom filter path." },
    { 505, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "Band pull", "", "", o_offon, NULL,
      "On: a band change or channel recall outside the band goes to band start + 3 kHz. Off keeps it." },
    { 510, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "Channel levels", "", "", o_offon, NULL,
      "A channel comes up with the volume, squelch, gains and tone saved with it. The VFO keeps its own." },
    { ST_KEY_NONE + 3, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "Keep out-of-band", "", "", o_offon, NULL,
      "On: a frequency outside the bands is saved and restored with the settings." },
    { 434, 3, ST_LIST, ST_F_TX, A, 1, 0, 8, 1, "RX filter model", "", "", o_rxmodel, NULL,
      "The stock firmware's model number, which picks the receive filter wiring. Not set: filters off." },
    { 378, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "AGC hang", "", "", o_offon, NULL,
      "On: after a signal drops, the AGC gain holds for a time, for pauses in speech." },   /* menu-out-fix-2 */
    { 377, 3, ST_NUM, 0, A, 1, 0, 200, 1, "AGC slope", "", "", NULL, NULL,
      "Loudest minus quietest signal after the AGC, in tenths of a dB, 0 to 200." },   /* menu-out-fix-2 */
    { 380, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC decay v. long", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers with AGC at very long, in ms." },   /* menu-out-fix-2 */
    { 383, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC decay long", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers with AGC at long, in ms." },   /* menu-out-fix-2 */
    { 384, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC decay slow", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers with AGC at slow, in ms." },   /* menu-out-fix-2 */
    { 385, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC decay medium", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers with AGC at medium, in ms." },   /* menu-out-fix-2 */
    { 386, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC decay fast", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers with AGC at fast, in ms." },   /* menu-out-fix-2 */
    { 381, 3, ST_NUM, 0, A, 1, 100, 5000, 10, "AGC hang decay", " ms", "", NULL, NULL,
      "How fast the AGC gain recovers after the hang time, in ms." },   /* menu-out-fix-2 */
    { 165, 3, ST_NUM, 0, A, 1, 0, 40, 1, "Notch speed", "", "", NULL, NULL,
      "How fast the automatic notch adapts (its convergence rate), 0 to 40." },   /* menu-out-fix-2 */
    { 366, 3, ST_NUM, 0, A, 1, 50, 8000, 10, "SAM lock range", " Hz", "", NULL, NULL,
      "How far off an AM carrier the SAM PLL still locks, in Hz." },   /* menu-out-fix-2 */
    { 367, 3, ST_NUM, 0, A, 1, 1, 100, 1, "SAM step response", "", "", NULL, NULL,
      "The SAM PLL's damping. Larger locks faster when off tune, but is more sensitive." },   /* menu-out-fix-2 */
    { 368, 3, ST_NUM, 0, A, 1, 15, 1000, 5, "SAM PLL bandwidth", " Hz", "", NULL, NULL,
      "The SAM PLL's loop bandwidth. Smaller gives a more stable lock." },   /* menu-out-fix-2 */
    { 371, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "SAM fade leveler", "", "", o_offon, NULL,
      "In AM and SAM: replaces a fast-fading carrier with a steadier one." },   /* menu-out-fix-2 */
    /* menu-out-fix-7 */
    { ST_KEY_NONE + 45, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "Dynamic tuning", "", "", o_offon, NULL,
      "Off by default. On: the tuning step grows when the knob turns fast." },
    { 427, 3, ST_ONOFF, 0, A, 1, 0, 1, 1, "Smooth tuning", "", "", o_offon, NULL,
      "Off by default. On, with dynamic tuning: the step follows the knob's speed smoothly." },
    { ST_KEY_NONE + 1, 4, ST_ACTION, 0, A, 1, 0, 0, 1, "CW keyer", "", "", o_open, NULL,
      "Speed, keyer, pitch and break-in. Also: MODE twice, turn to CW, press the right arrow." },
    { 13, 4, ST_NUM, 0, A, 1, 5, 48, 1, "CW speed", " wpm", "", NULL, NULL, "The keyer's speed in words a minute." },
    { 14, 4, ST_LIST, 0, A, 1, 0, 4, 1, "Keyer mode", "", "", o_keyer, NULL,
      "Iambic, ultimatic, or bug (dahs as long as held) for a paddle; straight for a hand key or an outside keyer." },
    { 388, 4, ST_NUM, 0, A, 1, 50, 150, 1, "Keyer weight", " %", "", NULL, NULL,
      "A dit's length against the space after it: 100 is even, more makes the dits heavier." },
    { 80, 4, ST_NUM, ST_F_TX, A, 1, 400, 2000, 10, "CW pitch", " Hz", "", NULL, NULL,   /* the PMR-171's CW_SIDETONE_FREQ_MAX */
      "The sidetone's pitch, and how far the CW signal sits from the dial frequency." },
    { 15, 4, ST_NUM, 0, A, 1, 0, 15, 1, "Sidetone level", "", "off", NULL, NULL, "How loud the sidetone is while you send." },
    { 88, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "Paddles reversed", "", "", o_offon, NULL, "On swaps dit and dah, for a paddle wired the other way." },
    { 89, 4, ST_NUM, ST_F_TX, A, 40, 0, 50, 1, "TX to RX delay", " ms", "", NULL, NULL,
      "How long the radio stays in transmit after the last element you send." },
    { 404, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW decoder", "", "", o_offon, NULL, "Decodes received CW into text on the main screen, in CW." },
    { 410, 4, ST_NUM, 0, ST_M_NONE, 1, 1000, 50000, 500, "CW threshold", "", "", NULL, NULL,   /* settings-move-7; decoders-own: hidden, ours sets its own (development/hidden-settings.md) */
      "The CW decoder takes a signal above this as a dit or dah. Lower hears weaker signals." },
    { 304, 4, ST_NUM, 0, A, 1, 0, 20, 1, "FM squelch", "", "open", NULL, NULL,
      "How strong an FM signal must be to be heard; open lets everything through. The FM panel sets it too." },
    { 534, 4, ST_NUM, 0, A, 1, 0, 20, 1, "Squelch, not FM", "", "off", NULL, NULL,
      "Quiet until something stands this far over the band's noise. Decoders and the computer hear it all." },
    { ST_KEY_NONE + 4, 4, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "FM deviation", "", "", o_fmdev, NULL,
      "Narrow (2.5 kHz) or wide (5 kHz) FM, sent and received." },
    { 302, 4, ST_LIST, ST_F_TX, A, 1, 0, 56, 1, "FM TX tone", "", "", o_tones, NULL, "The CTCSS tone sent under your FM signal, or off." },
    { 307, 4, ST_LIST, 0, A, 1, 0, 56, 1, "FM RX tone", "", "", o_tones, NULL,
      "FM receive stays muted unless a signal carries this CTCSS tone; off hears every signal." },
    { 303, 4, ST_LIST, ST_F_TX, A, 1, 0, 2, 1, "FM tone burst", "", "", o_burst, NULL,
      "A short tone at the start of each FM transmission, to open a repeater." },
    { 508, 4, ST_NUM, ST_F_TX, A, 10, 50, 300, 1, "Tone burst length", " ms", "", NULL, NULL,
      "How long the FM tone burst lasts. The stock's L-Time, which shows a tenth of it. 1000 by default." },
    /* settings-move-8: CW practice and break-in. ST_KEY_NONE + 6 and + 7 and id 562 were FreeDV's: never used again (freedv-out) */
    { 489, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW practice", "", "", o_offon, NULL,
      "The paddles sound the sidetone in CW and nothing transmits: TX is refused while it is on." },   /* dead-settings */
    { ST_KEY_NONE + 5, 4, ST_INFO, 0, A, 1, 0, 0, 1, "CW break-in", "", "", o_bkin, NULL,
      "Semi break-in: keying sends at once, and receive comes back after the TX to RX delay. No full break-in yet." },
    /* decoders-mode: 523 and 540 on no page, set by the mode picked (MODE key); settings-move-7: FT8 and the other link decoders, Olivia, the text decoder and WeFax, each the value alone as UHSDR's menu set it */
    { 523, 4, ST_LIST, 0, ST_M_NONE, 1, 0, 8, 1, "Digital decoding", "", "", o_ft8, NULL,
      "FT8, FT4, JS8, WSPR or Olivia decoding, shown on the link. Also the mode the link sends in." },
    { 524, 4, ST_NUM, ST_F_TX, A, 1, 1, 30, 1, "FT8 TX watchdog", " min", "", NULL, NULL,
      "FT8 and FT4 sending from the link stops this long after your last command." },
    { 667, 4, ST_LIST, ST_F_TX, A, 1, 0, 15, 1, "Olivia pair", "", "", o_olivia, NULL,
      "Olivia or Contestia tones and bandwidth, for the Olivia mode and its sending." },
    { 668, 4, ST_NUM, ST_F_TX, A, 1, 500, 2500, 10, "Olivia centre", " Hz", "", NULL, NULL,
      "The Olivia or Contestia signal's audio centre." },
    { 540, 4, ST_LIST, 0, ST_M_NONE, 1, 0, 7, 1, "Text decoder", "", "", o_decoder, NULL,
      "NavTex, DSC, Feld Hell, APRS (in FM), SSTV or WeFax receive, the text in the decoder box." },
    { ST_KEY_NONE + 49, 4, ST_LIST, 0, A, 1, 0, 20, 1, "Mode", "", "", o_mode, NULL,
      "The mode and its decoder, as the Mode key picks them. Other: a mode not in the list." },   /* usb-control */
    { 660, 4, ST_LIST, 0, A, 1, 0, 3, 1, "WeFax lines/min", "", "", o_lpm, NULL,
      "Weather fax lines a minute, as the station's schedule lists." },
    { 661, 4, ST_LIST, 0, A, 1, 0, 1, 1, "WeFax IOC", "", "", o_ioc, NULL,
      "Weather fax index of cooperation: 576 for most charts, or 288, as the schedule lists." },
    { 525, 4, ST_TEXT, ST_F_TX, A, 1, 0, 16, 1, "FT8 station", "", "none", NULL, NULL,   /* settings-move-8: 525-532 */
      "Your callsign and 4-character grid, sent by FT8 and FT4. Knob picks, right moves on, left deletes." },
    { 997, 4, ST_TEXT, 0, A, 1, 0, 30, 1, "JS8 INFO text", "", "factory", NULL, NULL,   /* js8-keypad: 997-1011 */
      "What INFO sends from the JS8 screen, 30 characters at most. Empty: the radio's model and OPENPMR." },
    { 501, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "All JS8 speeds", "", "", o_offon, NULL,   /* js8-all-speeds */
      "On: JS8 hears Normal, Fast, Turbo and Slow at once and sends on the speed picked. Off: that one alone." },
    { 173, 4, ST_LIST, ST_F_TX, ST_M_NONE, 1, 0, 2, 1, "CW offset", "", "", o_cwoff, NULL,
      "TX: shows the TX frequency of a zero-beat signal. RX: the RX one at the sidetone. Shift: the LO shifts." },   /* menu-out-fix; fix-130-2: hidden, its 3 choices act alike (development/hidden-settings.md) */
    { ST_KEY_NONE + 31, 4, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "CW beacon", "", "", o_offon, NULL,
      "On sends the station call as a QRSS or DFCW beacon, in the mode below, until turned off. It transmits." },   /* menu-out-fix */
    { 662, 4, ST_LIST, ST_F_TX, A, 1, 0, 2, 1, "Beacon mode", "", "", o_beacon, NULL,
      "QRSS: slow CW. DFCW: dots and dashes on two tones. Off: the beacon will not start." },   /* menu-out-fix */
    { 663, 4, ST_NUM, ST_F_TX, A, 1, 1, 120, 1, "Beacon dot length", " s", "", NULL, NULL,
      "The beacon's dot length in seconds, 1 to 120." },   /* menu-out-fix */
    { ST_KEY_NONE + 32, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "Koch trainer", "", "", o_offon, NULL,
      "On sends random groups of the lesson's characters on the sidetone, never on air, until turned off." },   /* menu-out-fix */
    { 664, 4, ST_NUM, 0, A, 1, 1, 39, 1, "Koch lesson", "", "", NULL, NULL,
      "The Koch lesson, 1 to 39: each lesson adds one character to the ones before." },   /* menu-out-fix */
    { 665, 4, ST_NUM, 0, A, 1, 5, 60, 1, "Koch speed", " wpm", "", NULL, NULL,
      "The speed of each character, 5 to 60 wpm." },   /* menu-out-fix */
    { 666, 4, ST_NUM, 0, A, 1, 0, 60, 1, "Koch overall speed", " wpm", "none", NULL, NULL,
      "Farnsworth spacing: wider gaps between characters for this overall speed. None: no extra spacing." },   /* menu-out-fix */
    { 175, 4, ST_LIST, 0, A, 1, 0, 2, 1, "LSB/USB auto", "", "", o_lsbusb, NULL,
      "SSB starts on each band in its usual sideband, by its frequency." },   /* menu-out-fix-2 */
    { 411, 4, ST_NUM, 0, A, 1, 8, 128, 1, "CW decoder block", "", "", NULL, NULL,
      "How fast the CW decoder follows: smaller is faster and wider. 88 by default." },   /* menu-out-fix-2; decoders-own */
    /* menu-out-fix-5 */
    { 152, 4, ST_ONOFF, 0, ST_M_NONE, 1, 0, 1, 1, "AM on Mode", "", "", o_offon, NULL,   /* am-fm-always: hidden; nothing on the PMR-171 reads it (development/hidden-settings.md) */
      "UHSDR's AM switch. Hidden: the Mode key, channels and CAT always set AM." },
    { ST_KEY_NONE + 34, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW on Mode", "", "", o_offon, NULL,
      "On by default. Off: the Mode key skips CW; CW channels still come back in CW." },
    { ST_KEY_NONE + 35, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "Digital on Mode", "", "", o_offon, NULL,
      "On by default. Off: the Mode key skips the digital modes; digital channels still come back in them." },
    { 430, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW noise cut", "", "", o_offon, NULL,
      "The CW decoder's noise canceller. On by default." },
    { ST_KEY_NONE + 36, 4, ST_LIST, 0, A, 1, 0, 2, 1, "CW spike cut", "", "", o_cwspike, h_cwspike,
      "The CW decoder's spike canceller or short-pulse canceller. Off by default." },
    { ST_KEY_NONE + 37, 4, ST_ONOFF, 0, ST_M_NONE, 1, 0, 1, 1, "CW 3 Goertzel", "", "", o_offon, NULL,
      "The CW decoder uses three Goertzel detectors in place of one. Off by default." },
    { ST_KEY_NONE + 38, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW tune helper", "", "", o_offon, NULL,
      "Hold 7 on the main screen to tune onto the carrier, in AM, CW and PSK31. On by default." },
    { ST_KEY_NONE + 39, 4, ST_ONOFF, 0, A, 1, 0, 1, 1, "CW decoder LED", "", "", o_offon, NULL,
      "Shows the CW decoder's signal LED. On by default." },
    /* menu-out-fix-7 */
    { ST_KEY_NONE + 46, 4, ST_ONOFF, 0, ST_M_NONE, 1, 0, 1, 1, "FM on Mode", "", "", o_offon, NULL,   /* fm-recall: hidden; nothing on the PMR-171 reads it since am-fm-always (development/hidden-settings.md) */
      "UHSDR's FM switch. Hidden: the Mode key, channels and CAT always set FM." },
    { ST_KEY_NONE + 47, 4, ST_ONOFF, 0, ST_M_NONE, 1, 0, 1, 1, "SAM on Mode", "", "", o_offon, NULL,   /* mode-rows: hidden; SAM is reached by holding MODE in AM, which doesn't read it (development/hidden-settings.md) */
      "UHSDR's SAM switch. Hidden: holding MODE in AM on the channel screen goes to SAM without reading it." },
    { 554, 5, ST_LIST, 0, A, 1, 0, 2, 1, "Scan range", "", "", o_srange, NULL,
      "What a scan covers in VFO mode: the band, between the two channels below, or your channels list." },
    { 555, 5, ST_NUM, 0, A, 1, 1, 1000, 1, "Scan from channel", "", "", NULL, NULL,
      "The first channel of a scan between two channels." },
    { 556, 5, ST_NUM, 0, A, 1, 1, 1000, 1, "Scan to channel", "", "", NULL, NULL,
      "The last channel of a scan between two channels." },
    { 557, 5, ST_LIST, 0, A, 1, 0, 2, 1, "On a signal", "", "", o_onsig, h_onsig, "" },
    { 558, 5, ST_NUM, 0, A, 1, 1, 10, 1, "Resume after", " s", "", NULL, NULL,
      "After a signal drops, the scan waits this long before it goes on." },
    { 559, 5, ST_NUM, 0, A, 1, 1, 30, 1, "Time on a signal", " s", "", NULL, NULL,
      "With stay a while, the scan leaves a signal after this long." },
    { 491, 5, ST_NUM, 0, A, 1, 1, 15, 1, "Scan stop S-level", "", "", NULL, NULL,
      "In SSB, CW and AM a scan stops on a signal this strong or stronger. FM uses the squelch." },
    { 560, 5, ST_NUM, 0, A, 1, 0, 1000, 1, "Priority channel", "", "off", NULL, NULL,
      "When set, a scan checks this channel every 3 s for a moment and stops there if it is busy." },
    { 552, 6, ST_LIST, 0, A, 1, 0, 2, 1, "Clock", "", "", o_clock, NULL,
      "Where the time comes from. FT8 needs it right to within a second." },
    { 875, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "Clock seconds", "", "", o_offon, NULL,
      "Shows the seconds on the clock." },
    { 874, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "Daylight time", "", "", o_offon, NULL,
      "On adds an hour to the clock shown, for summer time. GPS, FT8, WSPR and logs keep UTC." },
    { 669, 6, ST_NUM, 0, A, 15, -48, 56, 1, "Time zone", " min", "UTC", NULL, NULL,
      "The clock shown, in minutes from UTC. GPS, FT8, WSPR and logs keep UTC." },
    { ST_KEY_NONE + 27, 6, ST_NUM, ST_F_HAND, A, 1, 0, 23, 1, "Time: hour", "", "", NULL, NULL,   /* settings-time: UHSDR's RTC Hour, Min, Seconds */
      "The clock's hour in UTC. Shown while the clock is set by hand." },
    { ST_KEY_NONE + 28, 6, ST_NUM, ST_F_HAND, A, 1, 0, 59, 1, "Time: minute", "", "", NULL, NULL,
      "The clock's minute. Shown while the clock is set by hand." },
    { ST_KEY_NONE + 29, 6, ST_NUM, ST_F_HAND, A, 1, 0, 59, 1, "Time: second", "", "", NULL, NULL,
      "The clock's second. Shown while the clock is set by hand." },
    { 541, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "GPS", "", "", o_offon, NULL,
      "Reads the GPS module for the position, the grid and UTC." },   /* settings-g7-10: group 7 */
    { 542, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "GPS sets the clock", "", "", o_offon, NULL,
      "Sets the clock from GPS UTC while there is a fix. Clock source from GPS turns it on." },
    { 543, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "Grid from GPS", "", "", o_offon, NULL,
      "Sets the station grid from the GPS position while a fix is held." },
    { 504, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "GPS to computer", "", "", o_offon, NULL,
      "Passes the GPS module's sentences on to the port that last had CAT. The stock's GPS_TRANS." },
    { 544, 6, ST_NUM, 0, A, 1, 0, 60, 1, "APRS beacon", " min", "off", NULL, NULL,
      "Sends an APRS position beacon on FM every so many minutes. Off sends none." },
    { 545, 6, ST_NUM, 0, A, 1, 0, 15, 1, "APRS SSID", "", "", NULL, NULL,
      "The SSID after the station's call in APRS, 0 to 15." },
    { 546, 6, ST_LIST, 0, A, 1, 0, 2, 1, "APRS path", "", "", o_aprs_path, NULL,
      "The digipeater path the beacon asks for." },
    { 547, 6, ST_LIST, 0, A, 1, 0, 5, 1, "APRS symbol", "", "", o_aprs_sym, NULL,
      "The symbol the beacon shows on a map." },
    { 548, 6, ST_ONOFF, 0, A, 1, 0, 1, 1, "KISS TNC", "", "", o_offon, NULL,
      "Sends frames from a KISS program on the link on the air." },
    { 436, 7, ST_LIST, 0, A, 1, 0, 1, 1, "USB to the PC", "", "", o_usbsdr, NULL,
      "What the radio sends the PC over USB: the receive audio, or I/Q for SDR programs." },
    { 438, 7, ST_LIST, 0, A, 1, 0, 7, 1, "RS-232 CAT", "", "", o_rs232, NULL,
      "CAT on the RS-232 jack, off or at a baud. Stock baud is the model's own: 9600 on the PMR-171." },
    { 409, 7, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "PTT by USB RTS", "", "", o_offon, NULL,
      "The USB serial port's RTS line keys the transmitter, for programs that key that way." },
    /* menu-out-fix-7 */
    { ST_KEY_NONE + 48, 7, ST_ONOFF, 0, A, 1, 0, 1, 1, "CAT in sandbox", "", "", o_offon, NULL,
      "Off by default. On: frequency changes by CAT don't switch bands or change the frequencies set by hand." },
    { 817, 7, ST_LIST, 0, A, 1, 0, 1, 1, "USB control", "", "", o_usb_ctl, NULL,
      "Allow: a program on the USB cable gets control at once. Bluetooth always asks." },
    { 498, 8, ST_NUM, 0, A, 1, 30, 70, 1, "Fan on at", " C", "", NULL, NULL,
      "The PA temperature the fan starts at, in degrees C." },
    { 499, 8, ST_ONOFF, 0, A, 1, 0, 1, 1, "Fan follows temp", "", "", o_offon, NULL,
      "On: the fan's speed follows the PA temperature. Off: it runs full once on." },
    { 566, 8, ST_ONOFF, ST_F_TX, A, 1, 0, 1, 1, "Antenna tuner", "", "", o_offon, NULL,
      "Off by default. A short TUNE press turns it on or off, a hold tunes; on, it tunes over the Auto tune SWR." },
    { 567, 8, ST_LIST, ST_F_TX, A, 1, 14, 80, 1, "Auto tune at SWR", "", "", o_swr, NULL,
      "2.0 by default. Tuner on: a TX over this tunes after the unkey, never one by CAT, the app, data or beacon." },
    { 568, 8, ST_LIST, ST_F_TX, A, 1, 15, 80, 1, "Tuner accepts SWR", "", "", o_swr + 1, NULL,
      "The highest SWR a tune keeps as a match (5 % more with the stock search)." },
    { 1013, 8, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "Hold TUNE", "", "", o_thold, NULL,
      "Outside tuner: with Tuner off, a held TUNE sends about 1 W, then more until it starts, 10 s at most." },
    { 502, 8, ST_LIST, ST_F_TX, A, 1, 0, 3, 1, "Outside tuner W", "", "", o_oneeds, NULL,
      "The most the carrier may use. It starts at about 1 W and goes up until your tuner starts." },
    { 877, 8, ST_LIST, ST_F_TX, A, 1, 0, 1, 1, "Tuner search", "", "", o_tsearch, NULL,
      "Stock stops at the first SWR within 5 % of the accepted SWR. Long searches on towards 1.2." },
    { 569, 8, ST_NUM, ST_F_TX, A, 1, 2, 40, 1, "Tuner time limit", " s", "", NULL, NULL,
      "The longest a tune runs before it gives up." },
    { 570, 8, ST_NUM, ST_F_TX, A, 10, 2, 100, 1, "Tuner readings", "", "", NULL, NULL,
      "The most SWR readings a tune takes before it gives up." },
    { 571, 8, ST_INFO, ST_F_TX, A, 1, 0, 0, 1, "Tuner state", "", "none", NULL, NULL,
      "What the tuner is doing now: bypassed, a band's match, or no tuner." },
    { ST_KEY_NONE + 61, 8, ST_ACTION, ST_F_TX, A, 1, 0, 0, 1, "Clear tuner memory", "", "", o_open, NULL,   /* tuner-memory */
      "Clears every saved tuner match, after a second press. Not during TX or a tune." },
    { ST_KEY_NONE + 8, 8, ST_ONOFF, 0, A, 1, 0, 1, 1, "Low voltage cutoff", "", "", o_offon, NULL,
      "Off by default. On: a minute of receive under the next row's voltage turns the radio off." },
    { 387, 8, ST_NUM, 0, A, 100, 30, 156, 1, "Low voltage at", " mV", "", NULL, NULL,
      "The cutoff acts under this. Set above the supply now, it waits until the supply has been there." },
    { 619, 9, ST_ONOFF, 0, A, 1, 0, 1, 1, "Crypt", "", "", o_offon, NULL,
      "Seals data on the packet paths with the key slot's key. Keys are made in the Keys app." },   /* settings-g7-10: group 10 */
    { 620, 9, ST_NUM, 0, A, 1, 1, 4, 1, "Key slot", "", "", NULL, NULL,
      "Which of the 4 key slots Crypt and Hop use. The keys stay in the Keys app." },
    { 621, 9, ST_LIST, 0, A, 1, 0, 1, 1, "Crypt receive", "", "", o_crypt_rx, NULL,
      "The frames taken: clear and sealed, or sealed only." },
    { 622, 9, ST_NUM, 0, A, 1, 1, 255, 1, "Own id", "", "", NULL, NULL,
      "This radio's id on sealed data, 1 to 255." },
    { 623, 9, ST_NUM, 0, A, 1, 0, 255, 1, "Target id", "", "all", NULL, NULL,
      "The id sealed data goes to, 1 to 255, or all." },
    { 624, 9, ST_ONOFF, 0, A, 1, 0, 1, 1, "Hop", "", "", o_offon, NULL,
      "Receive hopping, keyed or in order. If the hop can't start, it stays off and says why." },
    { 625, 9, ST_LIST, 0, A, 1, 0, 1, 1, "Hop set", "", "", o_hop_set, NULL,
      "What the hop covers: a range of frequencies, or your stored channels, all on one band." },
    { 626, 9, ST_NUM, 0, A, 1, 0, 999999, 1, "Hop start", " kHz", "dial", NULL, NULL,
      "The range's first frequency, in steps of the hop step. Dial starts at the dial's frequency." },
    { 628, 9, ST_NUM, 0, A, 1, 0, 999999, 1, "Hop end", " kHz", "auto", NULL, NULL,
      "The range's last frequency. Auto ends 19 steps above the start." },
    { 630, 9, ST_NUM, 0, A, 1, 1, 1000, 1, "Hop step", " kHz", "", NULL, NULL,
      "The range's step, 1 to 1000 kHz." },
    { 631, 9, ST_NUM, 0, A, 1, 1, 1000, 1, "Hop first channel", "", "", NULL, NULL,
      "The first stored channel of the hop. None from here to the last may be empty." },
    { 632, 9, ST_NUM, 0, A, 1, 1, 1000, 1, "Hop last channel", "", "", NULL, NULL,
      "The last stored channel of the hop." },
    { 633, 9, ST_NUM, 0, A, 1, 1, 50, 1, "Hop rate", "/s", "", NULL, NULL,
      "Hops a second: 1, 2, 4, 5, 8, 10, 20, 25, 40 or 50." },
    { 634, 9, ST_LIST, 0, A, 1, 0, 1, 1, "Hop pattern", "", "", o_hop_pat, NULL,
      "The order of the hops: from the key, or one after the other as the stock, with no key." },
    { 635, 9, ST_LIST, 0, A, 1, 0, 2, 1, "Hop time", "", "", o_hop_time, NULL,
      "What keeps the hop in time: auto, GPS only, or the bursts only." },
    { 636, 9, ST_NUM, 0, A, 1, 5, 300, 5, "Hop hold", " s", "", NULL, NULL,
      "The hop clock's hold, 5 to 300 s." },
    { ST_KEY_NONE + 2, 10, ST_ACTION, 0, A, 1, 0, 0, 1, "Firmware update", "", "", o_open, NULL,
      "Restarts the radio into its USB updater, after a confirm, for an update from the web app." },
    { ST_KEY_NONE + 50, 10, ST_ACTION, 0, A, 1, 0, 0, 1, "Reset store", "", "", o_open, NULL,
      "Shown when the store can't be used. Switch off and on first; else this erases it after a confirm." },   /* store-v3-fix: second in its group, after Firmware update, as panelsim's rs scenes press for it */
    { 671, 10, ST_LIST, ST_F_TX, A, 1, 0, 3, 1, "Model check", "", "", o_mask, h_mask,
      "The answer when the saved model names another radio. A radio whose saved model matches is never asked." },
    { ST_KEY_NONE + 9, 10, ST_ACTION, 0, A, 1, 0, 0, 1, "Import channels", "", "", o_open, NULL,
      "The stock firmware's channels again, replacing every channel stored now. Press twice. Not in TX." },
    { ST_KEY_NONE + 10, 10, ST_ACTION, 0, A, 1, 0, 0, 1, "Clear channel sets", "", "", o_open, NULL,
      "Clears the set channels earlier versions put in 801-1000, only as they were. Press twice. Not in TX." },
    { ST_KEY_NONE + 11, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Firmware", "", "-", NULL, NULL,
      "This firmware's version." },
    { ST_KEY_NONE + 12, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Based on", "", "-", NULL, NULL,
      "The open firmware this one is built on, and its version." },
    { ST_KEY_NONE + 13, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Build", "", "-", NULL, NULL,
      "When this firmware was built." },
    { ST_KEY_NONE + 14, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Bootloader", "", "-", NULL, NULL,
      "The bootloader's version." },
    { ST_KEY_NONE + 15, 10, ST_INFO, 0, A, 1, 0, 0, 1, "CPU", "", "-", NULL, NULL,
      "The processor fitted." },
    { ST_KEY_NONE + 16, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Flash", "", "-", NULL, NULL,
      "The processor's flash size in kB." },
    { ST_KEY_NONE + 17, 10, ST_INFO, 0, A, 1, 0, 0, 1, "RF board", "", "-", NULL, NULL,
      "The RF board found at start-up." },
    { ST_KEY_NONE + 22, 10, ST_INFO, 0, A, 1, 0, 0, 1, "RAM", "", "-", NULL, NULL,
      "The processor's RAM size in kB." },
    { ST_KEY_NONE + 23, 10, ST_INFO, 0, A, 1, 0, 0, 1, "EEPROM", "", "-", NULL, NULL,
      "The serial EEPROM's type and size. Our firmware never writes it." },
    { ST_KEY_NONE + 24, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Audio codec", "", "-", NULL, NULL,
      "Whether the audio codec answered on its I2C bus at start-up. Not a full test of the codec." },
    { ST_KEY_NONE + 25, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Real time clock", "", "-", NULL, NULL,
      "Whether the clock that keeps time while off was found." },
    { ST_KEY_NONE + 26, 10, ST_INFO, 0, A, 1, 0, 0, 1, "Licence", "", "-", NULL, NULL,
      "GPLv3, no warranty; the licence text is COPYING in the source archive." },
    { 435, 10, ST_INFO, 0, A, 1, 0, 1, 1, "Calibration", "", "", o_calib, NULL,
      "The stock firmware's calibration from the radio's EEPROM: imported or not. Read only." },
    { ST_KEY_NONE + 18, 10, ST_INFO, 0, A, 1, 0, 0, 1, "GPS fix", "", "-", NULL, NULL,
      "The satellites and the 6-character grid with a fix, NO FIX without one, OFF with GPS off." },
    { ST_KEY_NONE + 19, 10, ST_ONOFF, 0, A, 1, 0, 1, 1, "Satellite tracking", "", "", o_offon, NULL,
      "Doppler tracking of the satellite sent from the app. Off stops it; on tracks the last one again." },
    { ST_KEY_NONE + 20, 10, ST_NUM, ST_F_GLUE, A, 1, 0, 15, 1, "Satellite", "", "", NULL, NULL,
      "The satellites from the app, each with its next pass: rise time UTC and peak elevation, or now." },
    { ST_KEY_NONE + 21, 10, ST_ACTION, 0, A, 1, 0, 0, 1, "Track satellite", "", "", o_open, NULL,
      "Tracks the satellite shown above, on the dial's frequency." },
    { 75, 10, ST_NUM, ST_F_TX, ST_M_NONE, 1, -1499, 1499, 1, "Freq. calibration", "", "", NULL, NULL,
      "The oscillator correction in tenths of a ppm. Zero-beat a known signal and adjust to match." },   /* menu-out-fix; freqcal-hide: hidden, nothing applies it yet (development/hidden-settings.md) */
    { 379, 10, ST_NUM, 0, ST_M_NONE, 1, -100, 100, 1, "dBm calibration", " dB", "", NULL, NULL,
      "An offset in dB added to the dBm and dBm/Hz readings." },   /* menu-out-fix */
    { 178, 10, ST_NUM, 0, ST_M_NONE, 1, 0, 200, 1, "Voltmeter cal.", "", "", NULL, NULL,
      "Adjusts the supply voltage shown. 100 is no correction." },   /* menu-out-fix */
    { 535, 10, ST_NUM, 0, A, 1, -200, 200, 1, "RX freq., 0.1 ppm", "", "factory", NULL, NULL,
      "At zero beat with a known station: (shown - true) / true, in tenths of a ppm. 0: the factory's." },
    { 536, 10, ST_NUM, ST_F_TX, A, 1, -200, 200, 1, "TX freq., 0.1 ppm", "", "factory", NULL, NULL,
      "The same for transmit, by a counter: (set - measured) / measured. Steps of 10 Hz. 0: the factory's." },
    { 537, 10, ST_NUM, 0, A, 1, -30, 30, 1, "Supply, 0.1 %", "", "factory", NULL, NULL,
      "Set it until the voltage shown matches a good meter's. The cut-offs go by it too. 0: the factory's." },
    { 538, 10, ST_NUM, 0, A, 1, -30, 30, 1, "S-meter correction", " dB", "factory", NULL, NULL,
      "Added to the S-meter and the dBm reading. 0 is the factory's." },
    { 174, 10, ST_LIST, ST_F_TX, A, 1, 0, 4, 1, "Freq. translation", "", "", o_iqmode, NULL,
      "The LO sits 6 or 12 kHz off the receive frequency. AM, FM and CW turn it on at -12 kHz." },   /* menu-out-fix; am-fm-translation */
    { 9, 10, ST_NUM, ST_F_HIOFF, A, 1, 0, 9, 1, "RX codec gain", "", "auto", NULL, NULL,
      "The audio codec's receive input gain, 0 to 8, or auto." },   /* menu-out-fix */
    { 297, 10, ST_NUM, ST_F_TX, A, 10, 0, 25, 1, "TX start muting", " ms", "", NULL, NULL,
      "From RX to TX, audio and RF mute about this long, against clicks. Mic and line in: 40 ms anyway." },   /* menu-out-fix */
    { 157, 10, ST_NUM, ST_F_TX, A, 1, 0, 20, 1, "ALC release time", "", "", NULL, NULL,
      "Compressor release. Set only at the panel's compressor CUS; acts only with TX compressor off." },   /* menu-out-fix */
    { 158, 10, ST_NUM, ST_F_TX, A, 1, 1, 25, 1, "ALC input gain", "", "", NULL, NULL,
      "Compressor input gain. Set only at the panel's compressor CUS; acts only with TX compressor off." },   /* menu-out-fix */
    { 145, 10, ST_NUM, ST_F_TX, A, 1, 0, 10, 1, "Transverter factor", "", "off", NULL, NULL,
      "With a transverter: the frequency shown is the radio's times this, plus its offset. Off: none." },   /* menu-out-fix */
    { 373, 10, ST_ONOFF, 0, A, 1, 0, 1, 1, "RX IQ auto", "", "", o_offon, NULL,
      "On: the receive IQ balance corrects itself, up to 60 dB image rejection. Off: the RX IQ rows." },   /* menu-out-fix */
    { 19, 10, ST_NUM, 0, A, 1, -128, 127, 1, "RX IQ gain 80m", "", "", NULL, NULL,
      "Receive IQ gain balance on 80m, with auto correction off and translation on. -128 is off." },   /* menu-out-fix */
    { 20, 10, ST_NUM, 0, A, 1, -128, 127, 1, "RX IQ phase 80m", "", "", NULL, NULL,
      "Receive IQ phase balance on 80m, with auto correction off and translation on. -128 is off." },   /* menu-out-fix */
    { 141, 10, ST_NUM, 0, A, 1, -128, 127, 1, "RX IQ gain 10m", "", "", NULL, NULL,
      "Receive IQ gain balance on 10m, with auto correction off and translation on. -128 is off." },   /* menu-out-fix */
    { 142, 10, ST_NUM, 0, A, 1, -128, 127, 1, "RX IQ phase 10m", "", "", NULL, NULL,
      "Receive IQ phase balance on 10m, with auto correction off and translation on. -128 is off." },   /* menu-out-fix */
    { 17, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 80m", "", "", NULL, NULL,
      "TX IQ gain balance on 80m, with translation on. -128 is off." },   /* menu-out-fix */
    { 18, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 80m", "", "", NULL, NULL,
      "TX IQ phase balance on 80m, with translation on. -128 is off." },   /* menu-out-fix */
    { 168, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 80m CW", "", "", NULL, NULL,
      "TX IQ gain balance on 80m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 358, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 80m CW", "", "", NULL, NULL,
      "TX IQ phase balance on 80m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 414, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 20m", "", "", NULL, NULL,
      "TX IQ gain balance on 20m, with translation on. -128 is off." },   /* menu-out-fix */
    { 415, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 20m", "", "", NULL, NULL,
      "TX IQ phase balance on 20m, with translation on. -128 is off." },   /* menu-out-fix */
    { 420, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 20m CW", "", "", NULL, NULL,
      "TX IQ gain balance on 20m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 421, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 20m CW", "", "", NULL, NULL,
      "TX IQ phase balance on 20m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 416, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 15m", "", "", NULL, NULL,
      "TX IQ gain balance on 15m, with translation on. -128 is off." },   /* menu-out-fix */
    { 417, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 15m", "", "", NULL, NULL,
      "TX IQ phase balance on 15m, with translation on. -128 is off." },   /* menu-out-fix */
    { 422, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 15m CW", "", "", NULL, NULL,
      "TX IQ gain balance on 15m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 423, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 15m CW", "", "", NULL, NULL,
      "TX IQ phase balance on 15m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 139, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 10m", "", "", NULL, NULL,
      "TX IQ gain balance on 10m, with translation on. -128 is off." },   /* menu-out-fix */
    { 140, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 10m", "", "", NULL, NULL,
      "TX IQ phase balance on 10m, with translation on. -128 is off." },   /* menu-out-fix */
    { 300, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 10m CW", "", "", NULL, NULL,
      "TX IQ gain balance on 10m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 301, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 10m CW", "", "", NULL, NULL,
      "TX IQ phase balance on 10m, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 418, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 10m+", "", "", NULL, NULL,
      "TX IQ gain balance on 10m up, with translation on. -128 is off." },   /* menu-out-fix */
    { 419, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ phase 10m+", "", "", NULL, NULL,
      "TX IQ phase balance on 10m up, with translation on. -128 is off." },   /* menu-out-fix */
    { 424, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ gain 10m+ CW", "", "", NULL, NULL,
      "TX IQ gain balance on 10m up, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 425, 10, ST_NUM, ST_F_TX, A, 1, -128, 127, 1, "TX IQ ph. 10m+ CW", "", "", NULL, NULL,
      "TX IQ phase balance on 10m up, for CW, and all modes with translation off. -128 is off." },   /* menu-out-fix */
    { 382, 10, ST_NUM, 0, A, 1, -487, 488, 1, "RTC calibration", " ppm", "", NULL, NULL,
      "The clock's correction in ppm. 1 s a day is 11.57 ppm." },   /* menu-out-fix-2 */
    { 315, 10, ST_ONOFF, 0, A, 1, 0, 1, 1, "CAT IQ frequency", "", "", o_offon, NULL,
      "In digital IQ mode, CAT reports: on, the frequency shown; off, the centre frequency." },   /* menu-out-fix-2 */
    /* acall: the A-CALL app (firmware/acall); 675-685, then each slot's text 16 ids from 686 */
    { 675, 11, ST_LIST, ST_F_TX, A, 1, 0, 3, 1, "A-CALL mode", "", "", o_aclmode, NULL,
      "How A-CALL sends: CW, RTTY, PSK31 or Feld Hell. The radio must be in that mode." },
    { 676, 11, ST_NUM, 0, A, 1, 1, 99, 1, "A-CALL count", "", "", NULL, NULL,
      "Sends per press of 1-8. The stock stores 1-99." },
    { 677, 11, ST_NUM, 0, A, 1, 1, 60, 1, "A-CALL delay", "s", "", NULL, NULL,
      "Seconds in receive between sends." },
    { 678, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 1 on", "", "", o_offon, NULL,
      "Slot 1 sends when on (key 1 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 686, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 1 text", "", "empty", NULL, NULL,
      "What slot 1 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 679, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 2 on", "", "", o_offon, NULL,
      "Slot 2 sends when on (key 2 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 702, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 2 text", "", "empty", NULL, NULL,
      "What slot 2 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 680, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 3 on", "", "", o_offon, NULL,
      "Slot 3 sends when on (key 3 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 718, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 3 text", "", "empty", NULL, NULL,
      "What slot 3 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 681, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 4 on", "", "", o_offon, NULL,
      "Slot 4 sends when on (key 4 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 734, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 4 text", "", "empty", NULL, NULL,
      "What slot 4 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 682, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 5 on", "", "", o_offon, NULL,
      "Slot 5 sends when on (key 5 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 750, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 5 text", "", "empty", NULL, NULL,
      "What slot 5 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 683, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 6 on", "", "", o_offon, NULL,
      "Slot 6 sends when on (key 6 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 766, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 6 text", "", "empty", NULL, NULL,
      "What slot 6 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 684, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 7 on", "", "", o_offon, NULL,
      "Slot 7 sends when on (key 7 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 782, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 7 text", "", "empty", NULL, NULL,
      "What slot 7 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { 685, 11, ST_ONOFF, 0, A, 1, 0, 1, 1, "Slot 8 on", "", "", o_offon, NULL,
      "Slot 8 sends when on (key 8 on the A-CALL screen). Slots 1-4 are on at first." },   /* apps-join */
    { 798, 11, ST_TEXT, 0, A, 1, 0, 32, 1, "Slot 8 text", "", "empty", NULL, NULL,
      "What slot 8 sends, 32 characters at most. {CALL}, {GRID}, {UTC} and {NR} are filled in at each send." },   /* apps-join */
    { ST_KEY_NONE + 30, 12, ST_ONOFF, 0, A, 1, 0, 1, 1, "Broadcast FM", "", "", o_offon, NULL,
      "Broadcast FM on the speaker, as RADIO. Off at power-up; PTT or any TX turns it off first." },   /* menu-out-fix */
    { 513, 12, ST_NUM, 0, A, 10, 8750, 10800, 10, "FM station", " kHz", "", NULL, NULL,
      "The broadcast FM frequency, 87.5 to 108.0 MHz in 100 kHz steps." },   /* menu-out-fix */
    { 514, 12, ST_NUM, 0, A, 1, 0, 15, 1, "FM volume", "", "", NULL, NULL,
      "The broadcast FM receiver's volume, 0 to 15." },   /* menu-out-fix */
};
#undef A

const st_group_t st_groups[ST_GROUPS] ST_BANK2 = {
    { "Display", "Brightness, sleep, layout, labels." },
    { "Sound", "The key beep." },
    { "Transmit", "TX lock, range, timer, EQ, VOX." },
    { "Receive", "Tuning step, AGC, NB, NR, notch." },
    { "Modes", "CW, FM and the digital modes." },
    { "Scan", "What a scan covers and how it stops." },
    { "Position and time", "The clock, GPS and APRS." },
    { "Links", "USB, RS-232 CAT, PTT by RTS." },
    { "Radio", "Fan, tuner, low voltage." },
    { "Crypt and hopping", "Crypt, its ids, and receive hopping." },
    { "System", "Update, channels, about, satellites." },
    { "A-CALL", "Auto-call texts, COUNT, DELAY." },
    { "Broadcast FM", "Station, volume, presets." },
};

__attribute__((weak)) int32_t st_step_top(void) { return 0; }
__attribute__((weak)) int32_t st_point_step_top(void) { return 0; }

/* steps-30-fix-4 (#214 review point 6): Tune power's lowest level is 30 - the board's top step, so the steps
 * above the top are not offered; its 30 stays "as TX power" */
static int32_t row_lo(unsigned row, const st_entry_t *r)
{
    const int32_t t = row == ST_R_TUNE_PWR ? st_step_top() : 0;
    return (t > 0 && r->hi - t > r->lo) ? r->hi - t : r->lo;
}

/* A row's live top; a row whose top moves with the board or the mode gets its case here, as row_lo's */
static int32_t row_hi(unsigned row, const st_entry_t *r)
{
    const int32_t t = row == ST_R_PT_STEP ? st_point_step_top() : 0;   /* pwr-watts-top30: the board's top step */
    return t > 0 && t < r->hi ? t : r->hi;
}

/* fix-214-lo: the range st_clamp keeps, which the link's SETTING reply advertises too (Tune power's 5-30 in FM) */
int32_t st_lo(unsigned row) { return row < ST_ROWS ? row_lo(row, &st_table[row]) : 0; }
int32_t st_hi(unsigned row) { return row < ST_ROWS ? row_hi(row, &st_table[row]) : 0; }

int32_t st_clamp(unsigned row, int32_t v)
{
    if (row >= ST_ROWS)
        return 0;
    const int32_t lo = st_lo(row), hi = st_hi(row);
    return v < lo ? lo : v > hi ? hi : v;
}

__attribute__((weak)) void st_row_text(unsigned row, int32_t v, char *buf, size_t n)   /* settings-g11: the glue defines it */
{
    (void)row;
    (void)v;
    if (n)
        buf[0] = 0;
}

__attribute__((weak)) int32_t st_clock_src(void) { return 0; }   /* settings-time: the glue's pmr171_clock_src */
int st_shown(unsigned row) { return row < ST_ROWS && (!(st_table[row].flags & ST_F_HAND) || st_clock_src() == 2); }

__attribute__((weak)) const char *st_model_name(unsigned id)
{
    (void)id;
    return NULL;
}

/* Choice i's name into tmp, its length; the RX filter model's with its name from the model table added ("6: PMR-171"). */
static size_t st_opt(unsigned row, unsigned i, char *tmp, size_t n)
{
    const st_entry_t *r = &st_table[row];
    const char *m = row == ST_R_RX_MODEL ? st_model_name((unsigned)r->lo + i) : NULL;
    const int k = r->opt == NULL ? snprintf(tmp, n, "%s", "")
                : m == NULL ? snprintf(tmp, n, "%s", r->opt[i]) : snprintf(tmp, n, "%s: %s", r->opt[i], m);
    return k < 0 ? 0u : (size_t)k < n ? (size_t)k : n - 1u;
}

__attribute__((weak)) void st_text_value(unsigned row, char *buf, size_t n)
{
    (void)row;
    if (n)
        buf[0] = 0;
}

char st_text_step(char c, int dir)
{
    const int len = (int)strlen(st_text_chars);
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    const char *p = c ? strchr(st_text_chars, c) : NULL;
    int i = p ? (int)(p - st_text_chars) : 0;
    i = ((i + (dir < 0 ? -1 : 1)) % len + len) % len;
    return st_text_chars[i];
}

void st_text(unsigned row, int32_t stored, char *buf, size_t n)
{
    if (n == 0)
        return;
    buf[0] = 0;
    if (row < ST_ROWS && (st_table[row].flags & ST_F_GLUE)) {   /* settings-g11: the glue's text for the value, else the number */
        st_row_text(row, st_clamp(row, stored), buf, n);
        if (buf[0])
            return;
    }
    if (row < ST_ROWS && (st_table[row].kind == ST_TEXT || (st_table[row].kind == ST_INFO && !st_table[row].opt))) {   /* settings-g89: an info row with no choice: its text now */
        st_text_value(row, buf, n);
        if (buf[0] == 0)
            snprintf(buf, n, "%s", st_table[row].zero);
        return;
    }
    if (row >= ST_ROWS)
        return;
    const st_entry_t *r = &st_table[row];
    const int32_t v = st_clamp(row, stored);
    if (r->opt) {
        char t[ST_OPT_W + 24];
        (void)st_opt(row, (unsigned)(v - r->lo), t, sizeof t);
        snprintf(buf, n, "%s", t);
        return;
    }
    const int32_t shown = (r->flags & ST_F_REV) ? r->hi - v : v;
    if ((shown == 0 || ((r->flags & ST_F_HIOFF) && v == r->hi)) && r->zero[0])
        snprintf(buf, n, "%s", r->zero);
    else
        snprintf(buf, n, "%ld%s", (long)(shown * r->mul), r->unit);
}

__attribute__((weak)) int32_t st_hop_step_khz(void) { return 25; }

int32_t st_hop_rate(int32_t v, int dir)
{
    static const uint8_t rates[] = { 1, 2, 4, 5, 8, 10, 20, 25, 40, 50 };   /* hop_rate_ok's */
    unsigned i = 0;
    while (i + 1u < sizeof rates && rates[i + 1u] <= v)
        i++;
    if (dir > 0 && i + 1u < sizeof rates && rates[i] <= v)
        i++;
    else if (dir < 0 && i > 0 && rates[i] == v)
        i--;
    return rates[i];
}

int32_t st_step(unsigned row, int32_t stored, int dir)
{
    if (row >= ST_ROWS || dir == 0)
        return st_clamp(row, stored);
    const st_entry_t *r = &st_table[row];
    const int32_t v = st_clamp(row, stored), d = dir > 0 ? 1 : -1;
    if (row == ST_R_NR) {   /* UHSDR's case: steps of 1 at 10 and below or 190 and above, else 5; 11 goes to 15, 189 to 185 */
        const int32_t n = st_clamp(row, v + d * (v <= 10 || v >= 190 ? 1 : 5));
        return n == 11 ? 15 : n == 189 ? 185 : n;
    }
    if (row == ST_R_HOP_RATE)   /* settings-g7-10: the hop glue's rates alone, as UHSDR's case stepped them */
        return st_hop_rate(v, d);
    if (r->opt) {
        const int32_t lo = st_lo(row), k = st_hi(row) - lo + 1;
        int32_t n = lo + ((v - lo + d) % k + k) % k;
        if (row == ST_R_MODE && n == ST_MODE_GONE) n += d;   /* freedv-out: no mode there; never the first or the last */
        return n;
    }
    const int32_t s = row == ST_R_HOP_START || row == ST_R_HOP_END ? st_hop_step_khz() : r->step > 0 ? r->step : 1;   /* settings-g7-10 */
    return st_clamp(row, v + ((r->flags & ST_F_REV) ? -d : d) * s);   /* up as shown */
}

int32_t st_from_shown(unsigned row, int32_t shown)
{
    if (row >= ST_ROWS)
        return 0;
    const st_entry_t *r = &st_table[row];
    int32_t v = shown / (r->mul ? r->mul : 1);
    if (r->flags & ST_F_REV)
        v = r->hi - v;
    return st_clamp(row, v);
}

const char *st_help(unsigned row, int32_t stored)
{
    if (row >= ST_ROWS)
        return "";
    const st_entry_t *r = &st_table[row];
    return r->helps ? r->helps[st_clamp(row, stored) - r->lo] : r->help;
}

int st_arms_tx(unsigned row)
{
    switch (row) {
    case ST_R_BEACON_ON: case ST_R_APRS_INT: case ST_R_VOX: case ST_R_VOX_LEVEL:   /* by itself, or on the PC's sound */
    case ST_R_KISS: case ST_R_PTT_RTS: case ST_R_RS232: case ST_R_USB_CONTROL:     /* a program or a cable keys it */
        return 1;
    default:
        return 0;
    }
}

int st_find(unsigned key)
{
    for (unsigned i = 0; i < ST_ROWS; i++)
        if (st_table[i].key == key)
            return (int)i;
    return -1;
}

unsigned st_rows(unsigned group, unsigned model, uint16_t *out, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 0; i < ST_ROWS; i++)
        if (st_table[i].group == group && (st_table[i].models & model) && n < max)
            out[n++] = (uint16_t)i;
    return n;
}

unsigned st_choices(unsigned row)
{
    if (row >= ST_ROWS || st_table[row].opt == NULL)
        return 0;
    unsigned n = 0;
    while (n < 80 && st_table[row].opt[n][0])   /* settings-g89: the tuner's SWR, 67 */
        n++;
    return n;
}

void st_desc(unsigned row, int32_t stored, unsigned from, size_t room, struct st_desc *d)
{
    char t[ST_OPT_W + 24];
    memset(d, 0, sizeof *d);
    if (row >= ST_ROWS)
        return;
    const st_entry_t *r = &st_table[row];
    /* fix-344-3: a list row's choices are those of its live range, st_lo to st_hi, the range the SETTING reply
     * advertises, so choice n is the value st_lo + n on the wire (Tune power's 5-30 in FM: choice 0 is "25") */
    const unsigned all = r->opt ? st_choices(row) : 0u;
    const int32_t lo = st_lo(row), hi = st_hi(row);
    const unsigned off = all && lo > r->lo ? (unsigned)(lo - r->lo) : 0u;
    const unsigned live = all && hi >= lo ? (unsigned)(hi - lo + 1) : 0u;
    d->count = (uint16_t)(off >= all ? 0u : live < all - off ? live : all - off);
    d->step = r->step;
    d->unit = r->unit; d->help = "";
    size_t left = room > ST_DESC_FIXED ? room - ST_DESC_FIXED : 0u;
    if (from == 0) {
        const char *h = st_help(row, stored);
        d->help = h ? h : "";
        d->unit_len = (uint8_t)strlen(r->unit);
        const size_t need = 2u + d->unit_len, keep = d->count ? 1u + st_opt(row, off, t, sizeof t) : 0u;
        size_t n = strlen(d->help);
        const size_t hroom = left > need + keep ? left - need - keep : 0u;
        if (n > hroom) n = hroom;
        if (n > 255u) n = 255u;
        d->help_len = (uint8_t)n;
        left = left > need + n ? left - need - n : 0u;
    }
    for (unsigned i = from; i < d->count; i++) {
        const size_t n = st_opt(row, off + i, t, sizeof t);
        if (1u + n > left || d->names_len + 1u + n > sizeof d->names)
            break;
        d->names[d->names_len++] = (uint8_t)n;
        memcpy(d->names + d->names_len, t, n);
        d->names_len = (uint16_t)(d->names_len + n);
        left -= 1u + n;
    }
}

void st_local_hm(int32_t tz_q, uint8_t *h, uint8_t *m)
{
    int32_t t = ((int32_t)*h * 60 + (int32_t)*m + tz_q * 15) % 1440;
    if (t < 0) t += 1440;   /* west of UTC past midnight: the day before */
    *h = (uint8_t)(t / 60); *m = (uint8_t)(t % 60);
}

int32_t st_zone_q(int32_t tz_q, unsigned dst) { return tz_q + (dst ? 4 : 0); }

void st_clock_text(char *out, size_t n, unsigned h, unsigned m, unsigned s, int32_t tz_q, unsigned dst, unsigned secs)
{
    if (!out || !n) return;
    uint8_t hh = (uint8_t)(h % 24u), mm = (uint8_t)(m % 60u);
    st_local_hm(st_zone_q(tz_q, dst), &hh, &mm);
    if (secs) snprintf(out, n, "%02u:%02u:%02u", (unsigned)hh, (unsigned)mm, s % 60u);
    else snprintf(out, n, "%02u:%02u", (unsigned)hh, (unsigned)mm);
}
