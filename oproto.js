/* The open protocol's codec (docs/protocol.md, version 1.2), for the web app.
 * A classic script: in a page it sets window.Oproto, in Node it is a module.
 * Tested on the same vectors as firmware/oproto and pmr171/oproto.py. */
(function (root) {
  'use strict';
  const SYNC0 = 0xC3, SYNC1 = 0x5A, HEADER = 6, PAYLOAD_MAX = 1024;
  const CLIENT_MIN = 64, NAME_MAX = 32, MEM_NAME_MAX = 16, IDLE_MS = 500;
  const PTT_REPEAT_MS = 250, PTT_TIMEOUT_MS = 1000;
  const SRC_POINTS = 512, POINTS_MIN = 32, RATE_MAX = 30, BT_STREAM_BPS = 8000, SPECTRUM_HEAD = 15;
  const MODE_MAX = 7, VERSION = { major: 1, minor: 6 };
  // VFO_CTL (0xA3, cap bit 21): 0 A/B, 1 VFO A, 2 VFO B, 3 A=B, 4 split (0 off, 1 on), 5 RIT and 6 XIT (Hz, +-1200, 0 off)
  const Vfo = { SWAP: 0, A: 1, B: 2, COPY: 3, SPLIT: 4, RIT: 5, XIT: 6 }, VFO_OFFSET_MAX = 1200;
  const vfoBad = (a, v) => a > Vfo.XIT || (a === Vfo.SPLIT && v !== 0 && v !== 1)
    || ((a === Vfo.RIT || a === Vfo.XIT) && Math.abs(v) > VFO_OFFSET_MAX);
  const PONG_COUNTS = ['too_big', 'bad_crc', 'bad_len', 'idle_drops']; // PONG's 1.2 tail, radio to a 1.2 client
  const CHAN_MODE_MAX = 10, CHAN_NAME_MAX = 32, CHAN_RANGES = 4, CHAN_POWERS = 8, CF_SKIP = 1, CF_TX_OFF = 2, DCS_INVERT = 0x8000;
  const CHAN_STEP_MAX = 30; // chan-steps: POWER_STEP (0x0D), 0 as the VFO, 1-30 (steps-30-fix: was 1-25)
  const POWER_STEP_MAX = 30; // steps-30: STATE and STATE_SET's step, 1-30 on the PMR-171; the radio holds a step to its own top
  const POWER_STEP_STOCK = 25; // the stock's top drive: a step above it is drawn red, as on the radio
  // steps-30-fix-4 (#214 review point 8): the radio's stock top, which it sends as FM's top (step_fm_top); 25 when not sent
  const stepStock = state => (state && state.step_fm_top) || POWER_STEP_STOCK;
  // watts-app: a radio with Cap2.WATTS takes its power in watts, 0.1 to 20; a channel holds one of 46 figures (docs/protocol.md).
  // POWER_BY is the radio's own row "Power set by" (0 Watts, 1 Steps); a radio without the row is set in watts.
  const WATTS_MAX_DW = 200, POWER_BY = 0x4000 + 1015;
  const WATT_FIGURES = [...Array.from({ length: 20 }, (_, n) => n + 1), ...Array.from({ length: 16 }, (_, n) => 25 + 5 * n), ...Array.from({ length: 10 }, (_, n) => 110 + 10 * n)];
  const wattFigure = dw => WATT_FIGURES.reduce((best, w) => (w <= dw ? w : best), 0); // the one at or under dw, 0 under 0.1 W
  const wattsText = dw => dw / 10 + ' W';
  const STATE_ABOUT = 0x40; // watts-join: STATE's flag for "about": the watts on the TX frequency are a guess, not measured there
  // What the power box's text asks for, in watts or in steps up to top: { fields } to send, or { why } it isn't sent
  function powerTyped(text, byWatts, top) {
    const v = parseFloat(text), n = Math.round(byWatts ? v * 10 : v);
    if (n >= 1 && n <= (byWatts ? WATTS_MAX_DW : top)) return { fields: byWatts ? { power_dw: n } : { power_step: n } };
    return { why: byWatts ? 'Not sent: the power is 0.1 to ' + wattsText(WATTS_MAX_DW) + '.' : 'Not sent: the step here is 1 to ' + top + '.' };
  }
  // The radio's own line, word for word (tun_power_note, firmware/tuner/tuner.c): what the power in use is too low for here; '' for nothing to say
  function powerLow(state) {
    const dw = state.drive_dw || 0, trip = state.trip_dw || 0, tune = state.tune_dw || 0, w = v => (v / 10).toFixed(1);
    if (!dw) return '';
    return dw < trip ? 'Under ' + w(trip) + ' W: no SWR trip' + (dw < tune ? ' or auto tune' : '') : dw < tune ? 'Under ' + w(tune) + ' W: no auto tune' : '';
  }
  // full-power: why the power in use is under what is set (STATE's held), '' while nothing holds it
  const HELD = ['', 'the PA is hot', 'a lot of sending in the last 5 minutes', 'Watt protection is set lower', 'stray signals at the power set', 'the supply voltage is low'];
  function heldWhy(state) {
    const by = state.held || 0, use = state.drive_dw || 0;
    if (!by) return '';
    return 'Held back' + (use ? ' to ' + wattsText(use) : '') + ': ' + (by === 1 && state.held_c ? 'the PA is at ' + state.held_c + ' °C' : HELD[by] || 'the radio gives no reason') + '.';
  }
  // The power box of a radio that takes watts: what it holds and the line under it. byStep: the radio's row says steps.
  function wattsView(state, byStep, fm) {
    const dw = state.power_dw || 0, use = state.drive_dw || 0, top = state.top_dw || 0, step = state.power_step, about = !!(state.flags & STATE_ABOUT);
    const vu = state.tx_hz >= 118e6 && top > 0; // vu-watts: 2 m and 70 cm hold a figure of their own; an older radio sends no top there
    if (state.tx_hz >= 118e6 && !top && !dw && step > 0) byStep = true; // vu-steps: 2 m and 70 cm go by fixed steps of their own, whatever the row says
    const set = byStep ? { label: 'Power step, 1-' + stepTop(state, fm), min: 1, max: stepTop(state, fm), step: 1, value: String(step), steps: true }
      : { label: 'Power, W', min: 0.1, max: (vu ? top : WATTS_MAX_DW) / 10, step: 0.5, value: dw ? String(dw / 10) : use ? String(use / 10) : '', steps: false };
    set.note = heldWhy(state) ? heldWhy(state) : dw && top && dw > top ? 'This band gives ' + (about ? 'about ' : '') + wattsText(top) + ' at most.'
      : dw && byStep ? wattsText(dw) + ' is set; a step here takes its place.'
        : vu && dw && use > dw ? 'The least here is about ' + wattsText(use) + '.'
        : !dw && byStep && !use ? ''
        : !dw ? 'Step ' + step + ' is set' + (use ? ', about ' + wattsText(use) + '.' : '.')
          : about ? 'Gives about ' + wattsText(use || dw) + ' here: a guess, not measured.' : '';
    set.low = powerLow(state);
    return set;
  }
  const powerStepRed = (n, stock) => n > (stock || POWER_STEP_STOCK);
  // fix-364b: why the step in use (STATE's) is over the one just asked for, or null: only the tuner's lowest step
  // raises one. For the page's own power field and for the programs on the app's rigctld server.
  // fix-364c: one step down on the page (to `down`, 0 none) that the radio raised back is at its own tuner's lowest: the
  // page then sends step 1, "the lowest", as the radio's panel keeps it, so every band goes to its own lowest
  const stepLowest = (down, asked, state) => !!(down > 1 && asked && asked.power_step === down && state && state.power_step > down);
  const powerWhy = (asked, state) => (asked && asked.power_step > 0 && state && state.power_step > asked.power_step
    ? 'Power step ' + state.power_step + ', not ' + asked.power_step + ': the lowest the radio\'s own tuner works at on this band. To go lower, turn on Low power in the radio\'s Transmit settings.'
    : null);
  const STEP_TOP_OLD = 25; // steps-30-fix: a radio that sends no step tops (older firmware) is offered 1-25
  // steps-30-fix: the highest step the radio offers, from STATE's step tops, outside FM or in FM
  const stepTop = (state, fm) => (state && (fm ? state.step_fm_top : state.step_top)) || STEP_TOP_OLD;
  // the eight modes, then the channel-only ones
  const CHAN_MODES = ['LSB', 'USB', 'CW', 'CW-R', 'AM', 'FM', 'DIG-L', 'DIG-U', 'WFM', 'DMR', 'PKT'];
  // CHAN_INFO's tone and DCS bitmaps index these (docs/protocol.md 1.1)
  const TONES = [670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188, 1230,
    1273, 1318, 1365, 1413, 1462, 1500, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862, 1899,
    1928, 1966, 1995, 2035, 2065, 2107, 2138, 2181, 2213, 2257, 2291, 2336, 2371, 2418, 2455, 2503, 2541];
  const DCS = ('023 025 026 031 032 036 043 047 051 053 054 065 071 072 073 074 114 115 116 122 125 131 132 134 143 145 '
    + '152 155 156 162 165 172 174 205 212 223 225 226 243 244 245 246 251 252 255 261 263 265 266 271 274 306 311 315 '
    + '325 331 332 343 346 351 356 364 365 371 411 412 413 423 431 432 445 446 452 454 455 462 464 465 466 503 506 516 '
    + '523 526 532 546 565 606 612 624 627 631 632 654 662 664 703 712 723 731 732 734 743 754').split(' ').map(c => parseInt(c, 8));
  // channel tags: tag -> [field, format; 's' text, 'b' bytes]
  const TAGS = { 0x01: ['rx_hz', 'I'], 0x02: ['tx_hz', 'I'], 0x03: ['mode', 'B'], 0x04: ['rx_tone', 'H'], 0x05: ['tx_tone', 'H'],
    0x06: ['rx_dcs', 'H'], 0x07: ['tx_dcs', 'H'], 0x08: ['name', 's'], 0x09: ['power', 'B'], 0x0A: ['step_hz', 'I'],
    0x0B: ['offset_hz', 'i'], 0x0C: ['flags', 'B'], 0x0D: ['power_step', 'B'], 0x0E: ['watts_dw', 'H'], 0x10: ['dmr_own', 'I'], 0x11: ['dmr_call', 'I'], 0x12: ['dmr_type', 'B'],
    0x13: ['dmr_cc', 'B'], 0x14: ['dmr_slot', 'B'], 0x7F: ['raw', 'b'] };
  const TAG_OF = {};
  for (const t in TAGS) TAG_OF[TAGS[t][0]] = Number(t);

  const T = {
    HELLO: 0x01, HELLO_ACK: 0x02, BYE: 0x03, PING: 0x04, PONG: 0x05, ERROR: 0x06,
    CONTROL: 0x10, ACCESS: 0x11, STATE_GET: 0x20, STATE: 0x21, STATE_SET: 0x22, METERS: 0x23,
    SUBSCRIBE: 0x24, SUBSCRIBED: 0x25, PTT: 0x30, PTT_STATE: 0x31, TX_STATE: 0x34, SPECTRUM: 0x40,
    TEXT: 0x50, TEXT_SEND: 0x51, MEM_GET: 0x60, MEM: 0x61, MEM_SET: 0x62,
    CHAN_INFO_GET: 0x63, CHAN_INFO: 0x64, CHAN_READ: 0x65, CHAN: 0x66, CHAN_END: 0x67, CHAN_SET: 0x6C,
    LOG_GET: 0x68, LOG_REC: 0x69, LOG_END: 0x6A, LOG_ADD: 0x6B, AUDIO: 0x70,
    KEY: 0x32, KEY_DONE: 0x33, TEXT_STATE: 0x52, TEXT_STATE_GET: 0x53,
    MENU_READ: 0x80, MENU_ITEM: 0x81, MENU_END: 0x82, SET_GET: 0x83, SETTING: 0x84, SET_STEP: 0x85, SET_VALUE: 0x86, SET_DESC: 0x87, SET_DESC_R: 0x88, SET_TEXT: 0x89,
    FT8_LIST: 0x90, FT8_CTL: 0x91, FT8_STATE: 0x92, FT8_CLOCK: 0x93,
    DECODE: 0x94, FT8_STATION: 0x95, FT8_SEND: 0x96, FT8_TX: 0x97, PACKET: 0x98, GPS: 0x99,
    JS8_LIST: 0x9A, JS8_MSG: 0x9B, JS8_TABLE: 0x9C, JS8_CTL: 0x9D, JS8_SEND: 0x9E, JS8_TX: 0x9F,
    KEY_LIST: 0xA0, KEY_SET: 0xA1, KEY_CLEAR: 0xA2,
    HOP_STATE: 0xA4, CRYPT_STATE: 0xA5,
    TIME_SET: 0xA6, VFO_CTL: 0xA3, TUNER_CTL: 0xD7,
    TUNER_MEM: 0xA7, TUNER_MEM_CLEAR: 0xAF, TUNER_STATE: 0xA8, NOISE_STATE: 0xA9, SCAN_CTL: 0xD8, SCAN_STATE: 0xD9,   // ctl-scan
    WSPR_CTL: 0xDA, WSPR_STATE: 0xDB,   // wspr-send-3
    IQ: 0xDC,   // fall-hd: the receiver's I/Q, stream 7
    SWEEP: 0xDD,   // sweep-app: the SWR sweep, both ways
    SAT_LIST: 0xAA, SAT_SET: 0xAB, SAT_CLEAR: 0xAC, SAT_CTL: 0xAD, SAT_STATE: 0xAE,
    SSTV_ROW: 0xB0, SSTV_SEND: 0xB1, SSTV_PUT: 0xB2, SSTV_TX: 0xB3, WEFAX_LINE: 0xB4, WEFAX_STATE: 0xB5,
    FW_UPDATE: 0xB6, FW_UPDATE_STATE: 0xB7,
    UPDATE_BEGIN: 0xB8, UPDATE_STATE: 0xB9, UPDATE_CHUNK: 0xBA, UPDATE_ACK: 0xBB, UPDATE_END: 0xBC, FLASH_READ: 0xBD,
    FLASH_DATA: 0xBE, UPDATE_GET: 0xBF,
    DIAG_GET: 0xD0, DIAG: 0xD1, RESTART: 0xD2,
  };
  const NAMES = {};
  for (const k in T) NAMES[T[k]] = k;
  const Err = { UNKNOWN_TYPE: 1, BAD_LENGTH: 2, BAD_VALUE: 3, LISTEN_ONLY: 4, HELLO_FIRST: 5,
    VERSION: 6, BUSY: 7, WRONG_SIDE: 8, TX_REFUSED: 9, NOT_STORED: 10, RX_ONLY: 14, NOT_ON_LINK: 15 };
  const Stream = { STATE: 1, METERS: 2, SPECTRUM: 3, TEXT: 4, AUDIO: 5, GPS: 6, IQ: 7 };
  const Link = { USB: 0, BT: 1, LAN: 2 };
  const Access = { LISTEN: 0, WAITING: 1, CONTROL: 2 };
  // usb-control: the settings row "Mode" (0x1000 + 49): the Mode key's modes by number, each decoder with its mode
  const MODE_ROW = 0x1031;
  const RADIO_MODES = ['LSB', 'USB', 'CW', 'AM', 'FM', 'RTTY', 'PSK31', 'FT8', 'JS8', 'FreeDV', 'WSPR', 'DIGI',
    'FT4', 'Olivia', 'NavTex', 'DSC', 'Feld Hell', 'APRS', 'SSTV', 'WeFax'];
  const Cap = { STATE: 1, METERS: 2, PTT: 4, SPECTRUM: 8, TEXT: 16, TEXT_SEND: 32, MEMORIES: 64, LOG: 128, AUDIO: 256, CHANNELS: 512,
    SETTINGS: 1024, KEYS: 2048, TEXT_STATE: 4096, FT8: 8192, FT8_TX: 16384, PACKET: 1 << 15, GPS: 65536, JS8: 1 << 17, JS8_TX: 1 << 18,
    CRYPT: 1 << 19, HOP: 1 << 20, VFO: 1 << 21, SCAN: 1 << 22, TUNER: 1 << 23, NOISE: 1 << 24, SAT: 1 << 25, SSTV: 1 << 26, WEFAX: 1 << 27, UPDATE: 1 << 28, SETTAB: 1 << 29, CHS2: 1 << 30, UPD11: 2 ** 31 };
  // app-hand: who sets STATE_SET's frequency and mode. A program's side stays over its own band changes; KEY (a tap or a typed
  // frequency) and DIAL act as the radio's own keys and knob, so the radio picks the band's side and keeps the user's pick.
  const By = { PROGRAM: 0, KEY: 1, DIAL: 2 };
  const Cap2 = { DIAG: 1, TUNE: 1 << 3, STORE: 1 << 4, WATTS: 1 << 5, WSPR: 1 << 6, HELL: 1 << 7, HAND: 1 << 8, IQ: 1 << 9, SWEEP: 1 << 10 };   // HELLO_ACK's second word, after the release name: DIAG_GET, DIAG, RESTART; TUNER_CTL; the new store is there, open or not
  // FT8 and FT4 (1.2): modes, clock sources and the decode kinds (firmware/ft8 enum fx_kind), by their numbers
  const WSPR_TEXT_MAX = 64, FT8_TEXT_MAX = 35, FT8_LINE_HEAD = 7, FT8_DAY_MS = 86400000, FT8_LAST = 1;
  const FT8_MODES = ['off', 'FT8', 'FT4'];
  const FT8_OLIVIA = 8;   // FT8_CTL mode: Olivia or Contestia (FT8_CTL takes 0, 1, 2 and 8)
  const FT8_CLOCKS = ["the radio's own count", "the radio's clock", 'set from a phone or laptop', 'GPS'];
  const FT8_KINDS = ['other', 'CQ', 'call', 'grid', 'report', 'R report', 'RRR', 'RR73', '73'];
  // FT8 and FT4 sending (cap bit 14): FT8_SEND's actions, FT8_TX's run, step and stop (firmware/ft8/fx_run.h), by number
  const FT8_STATION_MAX = 17, Ft8Send = { STOP: 0, CQ: 1, ANSWER: 2, TEXT: 3 };
  const FT8_RUNS = ['idle', 'waiting for its slot', 'key-up asked', 'sending'];
  const FT8_STEPS = ['idle', 'CQ', 'grid', 'report', 'R-report', 'RR73', '73', 'done', 'gave up', 'stopped'];
  const FT8_STOPS = ['none', 'stopped from the link', 'TX refused', 'TX ended by a trip, the TX timer or something else',
    "another's TX or a key", 'the link that started it lost control', 'the watchdog', 'too late in the slot', 'done', 'the mode changed', 'a PTT stopped it'];
  // JS8 receive (cap bit 17, firmware/oproto/oproto.h): JS8_LIST's submodes, JS8_CTL's modes (0 off, then the submodes),
  // JS8_TABLE's tables, JS8_MSG's flags (a table row's 0x01 is a frame lost) and the sizes the radio refuses past
  const JS8_SUBS = ['Normal', 'Fast', 'Turbo', 'Slow'], JS8_MODES = ['off'].concat(JS8_SUBS), JS8_TABLES = ['activity', 'heartbeats', 'inbox'];
  const JS8_FRAME_MAX = 12, JS8_CALL_MAX = 11, JS8_GRID_MAX = 4, JS8_TEXT_MAX = 159, JS8_OFFSET_MAX = 5000, JS8_ROW_HEAD = 10, JS8_NO_CMD = 255;
  const Js8Flag = { HEARTBEAT: 1, CQ: 2, LOST: 4 }, JS8_ROW_LOST = 1, Js8Table = { ACTIVITY: 0, HEARTBEATS: 1, INBOX: 2 };
  // DECODE (0x94): decoders and kinds; what's left of the payload by kind (docs/protocol.md)
  const Dec = { NAVTEX: 1, DSC: 2, HELL: 3 }, DecKind = { TEXT: 0, MSG_START: 1, MSG_END: 2, DSC_CALL: 3, HELL_COLS: 4 };
  const DEC_DSC_FIELDS = 43, DEC_DSC_INFO = 12, DEC_HELL_ROWS = 14;
  // the kinds each decoder sends, a bit each: NavTex text, start, end; DSC text, call; Hell columns
  const DEC_KINDS = [0, 0x07, 0x09, 0x10];
  // PACKET (0x98, cap bit 15): u8 port (0 RF), u8 flags (bit 0 the radio sent it), an AX.25 frame without its FCS
  const CAP_PACKET = 1 << 15, PACKET_MIN = 15, PACKET_MAX = 328;
  // settings, keys and the text queue (1.1, settings-proto)
  const LABEL_MAX = 32;
  const MENU_KINDS = ['group', 'list', 'number', 'on/off', 'info', 'action', 'text'];
  const MF = { ON: 1, TX: 2, RESTART: 4, HIDDEN: 8 }, SF = { NUMBER: 1, PUSHED: 2, ASK: 4 };
  const KeyAction = { PRESS: 0, HOLD: 1, RELEASE: 2, TURN: 3 };
  const KEYS = { 0: 0, 1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7, 8: 8, 9: 9, MODE: 0x10, BAND: 0x11, RF: 0x12, BW: 0x13,
    AF: 0x14, PA: 0x15, MENU: 0x16, UP: 0x17, DOWN: 0x18, LEFT: 0x19, RIGHT: 0x1A, ENCODER: 0x20, KNOB: 0x21 };
  const TS = { NOW: 1, CLEAR: 2 }, SCALE_DBM = 1;
  const MODES = ['LSB', 'USB', 'CW', 'CW-R', 'AM', 'FM', 'DIG-L', 'DIG-U'];
  const ACCESS_REASONS = ['', 'the operator accepted', 'the operator refused', 'another client has control',
    'the link dropped', 'given back', 'the operator took it back'];
  const PTT_REASONS = ['as asked', 'refused by the TX check', 'listen-only', 'the keep-alive lapsed',
    'another source is keying', 'the link closed', 'the operator unkeyed'];
  // the TX check's refusals (firmware/txpolicy/txpolicy.h txp_result_t), shown with a PTT refusal
  const TX_CHECKS = ['', 'outside the filters and PA', 'TX lock on', 'no region selected', 'outside the region\'s bands',
    'bad mode', 'bad region', 'outside wide open', 'bad TX range', 'filter unknown', 'no filter tied', 'filter mismatch',
    'low-pass mismatch', 'DMR TX path not traced', 'receive-only image', 'unknown board: receive only'];
  // tx-indicator (firmware/txrefuse): the refusals past that list, by code: 16 the policy's no calibration,
  // the TX protection's from 33 (32 + its reason), the other refusals from 48
  const TX_CHECKS_MORE = { 16: 'no calibration loaded', 17: 'no settings loaded (store): restart' };
  ['SWR too high', 'TX timer ran out', 'PA too hot', 'battery low', 'supply too high', 'no limits for this model',
    'TX frequency unknown', 'PA temperature unknown', 'battery reading unknown', 'SWR, TX timer, watt or PA temperature limit setting out of range',
    'audio clock stopped', 'no SWR reading', 'TX values not known',
    'TX path not known here', 'over the watt limit: lower the power or raise the watt limit'].forEach((t, i) => { TX_CHECKS_MORE[33 + i] = t; });
  ['broadcast FM open', 'the frequency can\'t be tuned', 'TX disabled', 'busy, press again', 'no TX while hopping',
    'Crypt can\'t seal this mode', 'a TX switching step failed',
    'a write at the last unkey failed: restart the radio', 'TX IF not known'].forEach((t, i) => { TX_CHECKS_MORE[48 + i] = t; });
  TX_CHECKS_MORE[61] = 'band filter not set for the TX frequency'; // bandpath-fix (firmware/txrefuse)
  TX_CHECKS_MORE[67] = 'FM path changes here: TX stopped'; // fix-318-3: a keyed FM move across the direct-FM edge
  TX_CHECKS_MORE[68] = 'FM IF path not known on this board'; // fix-318-4
  // 57-60 and 62 are on master (docs/protocol.md); 63 is #255, 64 #251, 65 #283, 66 #299: a text for a code the
  // firmware doesn't send yet is harmless (refusal-texts)
  TX_CHECKS_MORE[57] = 'VHF/UHF drive values not confirmed yet';
  TX_CHECKS_MORE[58] = 'FM drive value for this frequency not known yet';
  TX_CHECKS_MORE[59] = 'power meter factor not known for this frequency';
  TX_CHECKS_MORE[60] = 'CW practice is on';
  TX_CHECKS_MORE[62] = 'tuner still switching: try again';
  TX_CHECKS_MORE[63] = 'tuner relay positions not known';
  TX_CHECKS_MORE[64] = 'TX is set off for this channel';
  TX_CHECKS_MORE[65] = 'tuner relay pins read back wrong';
  TX_CHECKS_MORE[72] = 'TX is off after a crash: turn the radio off and on';
  TX_CHECKS_MORE[66] = 'duty limit reached: let the PA cool';
  TX_CHECKS_MORE[70] = 'this mode does not transmit on this band'; // fix-333-2, vu-17 (firmware/txrefuse)
  TX_CHECKS_MORE[71] = 'split on: turn it off for the SWR sweep'; // sweep-split (firmware/txrefuse)
  TX_CHECKS_MORE[69] = 'no CAT poll from the computer for 120 s'; // cat-tx-idle (firmware/txrefuse)
  TX_CHECKS_MORE[75] = 'FreeDV 700D is shut: turn off FT8 or the other digital mode that is on, or use 1600';
  TX_CHECKS_MORE[76] = 'TX is off here because of stray signals: Settings, Transmit has a row for 10 m and 6 m; on 2 m this mode does not transmit'; // spur-guard (firmware/txrefuse)
  TX_CHECKS_MORE[77] = 'the radio measured no power at its output while sending a carrier: a filter, a cable or its power meter may be faulty'; // tx-guards (firmware/txrefuse)
  TX_CHECKS_MORE[78] = 'the firmware in the radio is not complete: write it again'; // join-6 (firmware/txrefuse)
  TX_CHECKS_MORE[79] = 'the radio gives too little power on this frequency for a bad SWR to show, so it stopped'; // vu-join (firmware/txrefuse)
  TX_CHECKS_MORE[80] = '2 m and 70 cm send the microphone\'s sound, and 1200 baud packets once V/UHF transmit is on, and no other sound: set the TX audio source to the microphone'; // vu-2m-numbers (firmware/txrefuse)
  TX_CHECKS_MORE[81] = 'FM on 2 m and 70 cm goes out with the 2.5 kHz deviation only: turn the 5 kHz deviation off'; // vu-2m-numbers (firmware/txrefuse)
  TX_CHECKS_MORE[83] = 'the watt limit is under the least power this band sends: raise the band\'s watt limit in Settings, or use another band'; // vu-watts-3 (firmware/txrefuse)
  TX_CHECKS_MORE[85] = 'the radio reads its power meter at rest first, about a second after a band change: wait, then press again. If it stays, another transmitter may be near, or the meter is faulty'; // vu-70fm-rest (firmware/txrefuse)
  TX_CHECKS_MORE[87] = 'transmit on 2 m and 70 cm is off. It is an experiment, turned on at the radio itself: Settings, Transmit, V/UHF transmit'; // vu-try (firmware/txrefuse)
  TX_CHECKS_MORE[73] = 'the PTT command came too late: press again';
  // the text for a TX check code; a code with no text shows its number
  function txCheckText(code) { return TX_CHECKS[code] || TX_CHECKS_MORE[code] || 'check ' + code; }
  // power-limit: TX_STATE's fields as the TX panel shows them, [label, text] rows
  function txStateRows(f) {
    const pins = (f.pins & 0x80) ? `PB1 ${f.pins & 1}, PA9 ${(f.pins >> 1) & 1}` : 'not set up';
    return [
      ['Path', f.band === 0 ? 'HF' : f.band === 1 ? 'VHF/UHF' : 'unknown'],
      ['TX', `${(f.tx_hz / 1e6).toFixed(6)} MHz ${MODES[f.mode] || f.mode}`],
      ['Pins', pins],
      ['DAC1', `${f.dac1}, ${f.dac2}`],
      ['Power factor', (f.factor_x1000 / 1000).toFixed(3)],
      ['Forward', (f.fwd_dw / 10).toFixed(1) + ' W'],
      ['Reflected', (f.rev_dw / 10).toFixed(1) + ' W'],
      ['SWR', f.swr_x100 ? (f.swr_x100 / 100).toFixed(2) : '–'],
      ['PA', f.pa_temp_x10 === -32768 ? 'unknown' : (f.pa_temp_x10 / 10).toFixed(1) + ' °C'],
      ['Supply', (f.supply_mv / 1000).toFixed(2) + ' V'],
      ['Watt limit', f.watt_limit ? f.watt_limit + ' W' : 'not known'],
    ];
  }
  const ERRORS = ['', 'unknown type', 'bad length', 'bad value', 'listen-only', 'hello first', 'version',
    'busy', 'not for this side', 'TX refused', 'not stored', '', '', '', 'receive-only image: this firmware has no TX',
    'not on this link: keys go over USB or Bluetooth', '' /* 16: taken by branches not in yet */, 'too big for this page: the stream\'s messages pass its largest payload'];

  // ERROR 7's detail to a HELLO (cat-unkey-3): a CAT program keyed the radio over the same port. Its own PTT off, not
  // this page, ends that over, so the page waits for it.
  const WHY_CAT_KEYED = 1;
  const CAT_KEYED_TEXT = 'Another program is transmitting over this cable';
  // the PTT off of an FT-817 program (Hamlib, WSJT-X), and of one that speaks the stock radio's CAT
  const CAT_PTT_OFFS = [[0, 0, 0, 0, 0x88], [0xA5, 0xA5, 0xA5, 0xA5, 0x04, 0x07, 0x01, 0x99, 0xEA]];

  class OprotoError extends Error {
    constructor(code, what) { super(what); this.code = code; this.name = 'OprotoError'; }
  }

  const SIZE = { B: 1, b: 1, H: 2, h: 2, I: 4, i: 4 };
  function fmtSize(fmt) { let n = 0; for (const c of fmt) n += SIZE[c]; return n; }
  function put(dv, at, c, v) {
    if (c === 'B' || c === 'b') dv.setUint8(at, v & 0xFF);
    else if (c === 'H' || c === 'h') dv.setUint16(at, v & 0xFFFF, true);
    else dv.setUint32(at, v >>> 0, true);
  }
  function get(dv, at, c) {
    switch (c) {
      case 'B': return dv.getUint8(at); case 'b': return dv.getInt8(at);
      case 'H': return dv.getUint16(at, true); case 'h': return dv.getInt16(at, true);
      case 'I': return dv.getUint32(at, true); default: return dv.getInt32(at, true);
    }
  }

  // [format, field names, tail]; tail: [name, kind ('n8', 'n16' or 'rest'), most, as text]
  const LAYOUT = {
    [T.HELLO]: ['BBHB', ['major', 'minor', 'max_payload', '_n'], ['name', 'n8', NAME_MAX, true]],
    [T.HELLO_ACK]: ['BBHBBIB', ['major', 'minor', 'max_payload', 'model', 'variant', 'caps', 'access']],
    [T.BYE]: ['', []],
    [T.PING]: ['I', ['token']],
    [T.PONG]: ['I', ['token']],
    [T.ERROR]: ['BBBB', ['code', 'about_type', 'about_seq', 'detail']],
    [T.CONTROL]: ['B', ['want']],
    [T.ACCESS]: ['BB', ['access', 'reason']],
    [T.STATE_GET]: ['', []],
    [T.STATE]: ['IIBBHH', ['rx_hz', 'tx_hz', 'mode', 'flags', 'filter_hz', 'power_dw']],
    [T.METERS]: ['hHHHh', ['signal_dbm_x10', 'fwd_dw', 'swr_x100', 'battery_mv', 'pa_temp_x10']],
    [T.SUBSCRIBE]: ['BBH', ['stream', 'rate', 'points']],
    [T.SUBSCRIBED]: ['BBH', ['stream', 'rate', 'points']],
    [T.PTT]: ['B', ['on']],
    [T.PTT_STATE]: ['BBB', ['on', 'reason', 'txcheck']],
    // power-limit: our TX state while keyed, 5 Hz on the METERS stream
    [T.TX_STATE]: ['BBHHHHHHhHIBB', ['band', 'pins', 'dac1', 'dac2', 'factor_x1000', 'fwd_dw', 'rev_dw', 'swr_x100',
      'pa_temp_x10', 'supply_mv', 'tx_hz', 'mode', 'watt_limit']],
    [T.SPECTRUM]: ['HIIhBH', ['frame', 'centre_hz', 'span_hz', 'floor_dbm_x10', 'step_x10', '_n'],
      ['points', 'n16', SRC_POINTS, false]],
    [T.TEXT]: ['BB', ['source', 'flags'], ['text', 'rest', null, true]],
    [T.TEXT_SEND]: ['BB', ['target', 'flags'], ['text', 'rest', null, true]],
    [T.MEM_GET]: ['H', ['index']],
    [T.MEM]: ['HBIIBHB', ['index', 'flags', 'rx_hz', 'tx_hz', 'mode', 'tone_dhz', '_n'], ['name', 'n8', MEM_NAME_MAX, true]],
    [T.MEM_SET]: ['HBIIBHB', ['index', 'flags', 'rx_hz', 'tx_hz', 'mode', 'tone_dhz', '_n'], ['name', 'n8', MEM_NAME_MAX, true]],
    [T.CHAN_INFO_GET]: ['', []],
    [T.CHAN_READ]: ['HH', ['first', 'count']],
    [T.CHAN_END]: ['H', ['next']],
    [T.LOG_GET]: ['IH', ['first', 'count']],
    [T.LOG_REC]: ['I', ['number'], ['adif', 'rest', null, true]],
    [T.LOG_END]: ['I', ['next']],
    [T.LOG_ADD]: ['', [], ['adif', 'rest', null, true]],
    [T.AUDIO]: ['HB', ['counter', 'format'], ['samples', 'rest', null, false]],
    [T.IQ]: ['HBBI', ['counter', 'format', 'flags', 'centre_hz'], ['body', 'rest', null, false]],
    [T.KEY]: ['BBb', ['key', 'action', 'steps']],
    [T.KEY_DONE]: ['BB', ['key', 'action']],
    [T.TEXT_STATE]: ['BBHH', ['target', 'wpm', 'queued', 'room']],
    [T.TEXT_STATE_GET]: ['B', ['target']],
    [T.MENU_READ]: ['HH', ['first', 'count']],
    [T.MENU_ITEM]: ['HHBBB', ['item', 'parent', 'kind', 'flags', '_n'], ['label', 'n8', LABEL_MAX, true]],
    [T.MENU_END]: ['H', ['next']],
    [T.SET_GET]: ['H', ['item']],
    [T.SETTING]: ['HBiiiB', ['item', 'flags', 'value', 'min', 'max', '_n'], ['text', 'n8', LABEL_MAX, true]],
    [T.SET_STEP]: ['Hb', ['item', 'steps']],
    [T.SET_VALUE]: ['Hi', ['item', 'value']],
    [T.SET_DESC]: ['HH', ['item', 'from']],
    [T.SET_DESC_R]: ['HHHi', ['item', 'from', 'count', 'step'], ['raw', 'rest', null, false]], // settings.js descParse
    [T.SET_TEXT]: ['HB', ['item', '_n'], ['text', 'n8', LABEL_MAX, true]],
    [T.FT8_CTL]: ['B', ['mode']],
    [T.FT8_STATE]: ['BBI', ['mode', 'clock', 'utc_ms']], // and a trailing u32 slice_cycles when the radio sends it
    [T.FT8_CLOCK]: ['I', ['utc_ms']],
    [T.DECODE]: ['BB', ['decoder', 'kind'], ['raw', 'rest', null, false]],
    [T.FT8_STATION]: ['', [], ['station', 'rest', FT8_STATION_MAX, true]],
    [T.FT8_SEND]: ['BBH', ['action', 'parity', 'hz'], ['text', 'rest', FT8_TEXT_MAX, true]],
    [T.PACKET]: ['BB', ['port', 'flags'], ['raw', 'rest', null, false]],
    [T.GPS]: ['BBBiiiHHHBBI', ['fix', 'flags', 'sats', 'lat_e7', 'lon_e7', 'alt_dm', 'speed_dkmh', 'course_dd',
      'year', 'month', 'day', 'utc_ms'], ['grid', 'rest', 8, true]],
    [T.JS8_CTL]: ['Bh', ['mode', 'offset_ms']],
    [T.TUNER_STATE]: ['BBHHB', ['state', 'band', 'swr_x100', 'readings', 'end']],   // band 255: none
    [T.TUNER_CTL]: ['B', ['action']],   // ctl-tune: 0 stop (no control needed), 1 start, as the radio's long TUNE press
    [T.NOISE_STATE]: ['BBIHH', ['flags', 'nr_type', 'nb_pulses', 'notch_hz', 'notch_bw_hz']],   // noise.js reads it
    [T.SCAN_CTL]: ['BBB', ['action', 'kind', 'dir']],   // ctl-scan: 0 stop (no control needed), 1 start, 2 skip; kind 0 as the keys, 1 band, 2 channels; dir 0 up, 1 down
    [T.SCAN_STATE]: ['BBBBHI', ['state', 'kind', 'stop', 'flags', 'mem', 'hz']],
    [T.WSPR_CTL]: ['BBBHH', ['action', 'every', 'hours', 'dw', 'tone']],   // wspr-send-3: 0 stop (no control needed), 1 start, 2 one beacon
    [T.WSPR_STATE]: ['BBBBBHHHHHHHHI', ['run', 'flags', 'every', 'hours', 'stop', 'dw', 'gives_dw', 'last_dw', 'last_swr', 'tone', 'air_hz', 'sent',
      'next_s', 'end_s'], ['text', 'rest', WSPR_TEXT_MAX, true]],
    [T.KEY_LIST]: ['', [], ['raw', 'rest', null, false]], // keys.js keyListParse reads the radio's list
    [T.KEY_SET]: ['', [], ['raw', 'rest', null, false]],  // keys.js keySetPayload
    [T.KEY_CLEAR]: ['B', ['slot']],
    [T.SAT_LIST]: ['', [], ['raw', 'rest', null, false]], // sat.js listParse reads the radio's list
    [T.SAT_SET]: ['', [], ['raw', 'rest', null, false]],  // sat.js setPayload
    [T.SAT_CLEAR]: ['B', ['slot']],
    [T.TUNER_MEM]: ['', [], ['raw', 'rest', null, false]], // tuner-mem-ui.js listParse reads the radio's list
    [T.TUNER_MEM_CLEAR]: ['B', ['slot']],
    [T.SAT_CTL]: ['BBIIBiii', ['action', 'slot', 'down_hz', 'up_hz', 'pos', 'lat_e7', 'lon_e7', 'alt_dm']],
    [T.SSTV_ROW]: ['BBHH', ['pic', 'mode', 'row', 'x0'], ['px', 'rest', 320, false]],
    [T.SSTV_PUT]: ['BBHH', ['pic', 'mode', 'row', 'x0'], ['px', 'rest', 320, false]],
    [T.SSTV_SEND]: ['BB', ['action', 'mode']],
    [T.VFO_CTL]: ['Bh', ['action', 'value']],   // ctl-vfo
    [T.WEFAX_LINE]: ['BHHH', ['pic', 'line', 'width', 'x0'], ['px', 'rest', 320, false]],
    [T.WEFAX_STATE]: ['BHHhH', ['state', 'lpm', 'ioc', 'offset_dhz', 'lines']],
    [T.FW_UPDATE]: ['', []],
    [T.FW_UPDATE_STATE]: ['BB', ['answer', 'reason']],   // answer 0 OK, 1 busy, 2 refused; reason 0 none, 1 TX, 2 TX request, 3 battery
    [T.SSTV_TX]: ['BBHHH', ['state', 'mode', 'want', 'row', 'late']],
    [T.SAT_STATE]: ['BBBBHhiiiIIIIIB', ['state', 'slot', 'time_src', 'pos_src', 'az_x10', 'el_x10', 'rate_mms', 'rx_hz', 'tx_hz',
      'down_hz', 'up_hz', 'rise_s', 'peak_s', 'set_s', 'peak_el']],
    // last: 0 none, 1 clear, 2 sealed, 3 unknown id, 4 failed tag, 5 replay, 6 clear dropped
    [T.CRYPT_STATE]: ['BBHBHBII', ['on', 'slot', 'id', 'last', 'last_id', 'last_own', 'bad_tags', 'replays']],
    [T.JS8_SEND]: ['BH', ['action', 'value'], ['text', 'rest', JS8_TEXT_MAX, true]],
    [T.JS8_TX]: ['BBBBBHH', ['run', 'frame', 'frames', 'stop', 'flags', 'hz', 'wd_s'], ['text', 'rest', JS8_TEXT_MAX, true]],
    [T.FT8_TX]: ['BBBBHH', ['run', 'step', 'stop', 'parity', 'hz', 'wd_s'], ['text', 'rest', FT8_TEXT_MAX, true]],
  };
  // STATE_SET: mask bit, field, format
  const SET_FIELDS = [[0x01, 'rx_hz', 'I'], [0x02, 'tx_hz', 'I'], [0x04, 'mode', 'B'],
    [0x08, 'filter_hz', 'H'], [0x10, 'power_dw', 'H'], [0x20, 'power_step', 'B'], // 1.6: the step 1-30 (1-25 before steps-30)
    [0x40, 'by', 'B']]; // app-hand: By, below; only to a radio with Cap2.HAND (link.js setState leaves it out for another)
  const CONTROL_TYPES = new Set([T.STATE_SET, T.TEXT_SEND, T.MEM_SET, T.CHAN_SET, T.LOG_ADD, T.AUDIO,
    T.SET_STEP, T.SET_VALUE, T.SET_TEXT, T.KEY, T.FT8_CTL, T.FT8_CLOCK, T.FT8_STATION, T.FT8_SEND, T.PACKET, T.JS8_CTL, T.JS8_SEND, T.SAT_SET, T.SAT_CLEAR, T.TUNER_MEM_CLEAR, T.KEY_SET, T.KEY_CLEAR, T.FW_UPDATE,
    T.UPDATE_BEGIN, T.UPDATE_CHUNK, T.UPDATE_END, T.FLASH_READ, T.RESTART]); // and PTT on; PACKET from a client sends it
  const RADIO_TYPES = new Set([T.HELLO_ACK, T.ACCESS, T.STATE, T.METERS, T.SUBSCRIBED, T.PTT_STATE, T.TX_STATE,
    T.SPECTRUM, T.TEXT, T.MEM, T.LOG_REC, T.LOG_END, T.CHAN_INFO, T.CHAN, T.CHAN_END,
    T.KEY_DONE, T.TEXT_STATE, T.MENU_ITEM, T.MENU_END, T.SETTING, T.SET_DESC_R, T.FT8_LIST, T.FT8_STATE, T.DECODE, T.FT8_TX, T.GPS, T.JS8_LIST, T.JS8_MSG, T.JS8_TX,
    T.CRYPT_STATE, T.HOP_STATE,
    T.TUNER_STATE, T.NOISE_STATE, T.SCAN_STATE, T.WSPR_STATE, T.SAT_STATE, T.SSTV_ROW, T.SSTV_TX, T.WEFAX_LINE, T.WEFAX_STATE, T.FW_UPDATE_STATE,
    T.UPDATE_STATE, T.UPDATE_ACK, T.FLASH_DATA, T.DIAG, T.IQ]);   // PACKET, JS8_TABLE, JS8_CTL and RESTART go both ways

  // The serial update (1.5, cap bit 28; docs/serial-update.md §4). Offsets count from 0x08020000 (sector 1). Each
  // payload has an exact length, so a short or long one is refused, as firmware/oproto and pmr171/oproto.py do.
  const UPD_BASE = 0x08020000, UPD_END = 0x160000, UPD_ALIGN = 32, UPD_CHUNK_MIN = 32, UPD_CHUNK_MAX = 992;
  const UPD_READ_MAX = PAYLOAD_MAX - 4, UPD_BEGIN_LEN = 72, UPD_STATE_LEN = 46;
  // UPDATE_BEGIN's flags byte, sent only when set: the maker's firmware, which may reach the end of sector 11
  const UPD_FLAG_STOCK = 0x01, UPD_FLAG_ERASE = 0x02, UPD_STOCK_END = 0x160000;
  const UPD_STATES = ['idle', 'confirm up', 'refused', 'erasing', 'receiving', 'checking', 'vectors', 'done', 'failed', 'waiting'];
  const UPD_REASONS = ['none', 'transmitting', 'a TX request waits', 'battery under the warning level',
    'battery under the floor', 'model', 'image checks', 'flash error', 'SHA-256',
    'settings not saved', 'a stock file without the stock flag'];
  const UPD_ACKS = ['OK', 'bad CRC', 'not the next offset', 'flash error'];
  const UPD_TYPES = new Set([T.UPDATE_BEGIN, T.UPDATE_STATE, T.UPDATE_CHUNK, T.UPDATE_ACK, T.UPDATE_END, T.FLASH_READ,
    T.FLASH_DATA, T.UPDATE_GET]);
  const updChunkOk = n => n >= UPD_CHUNK_MIN && n <= UPD_CHUNK_MAX && n % UPD_ALIGN === 0;
  // CRC-32 (zlib's: "123456789" gives 0xCBF43926), a chunk's own check
  function crc32(b) {
    let c = 0xFFFFFFFF;
    for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); }
    return (c ^ 0xFFFFFFFF) >>> 0;
  }
  function updDecode(type, p) {
    const dv = new DataView(p.buffer, p.byteOffset, p.byteLength), name = NAMES[type], u32 = at => dv.getUint32(at, true);
    const length = ok => { if (!ok) throw new OprotoError(Err.BAD_LENGTH, name + ': ' + p.length + ' bytes'); };
    const value = (ok, what) => { if (!ok) throw new OprotoError(Err.BAD_VALUE, name + ': ' + what); };
    const span = (off, n, end = UPD_END) => value(off <= end && n <= end - off, n + ' bytes at 0x' + off.toString(16) + ' leave sectors 1-11');
    switch (type) {
      case T.UPDATE_BEGIN: {
        const flags = p.length === UPD_BEGIN_LEN + 1 ? p[UPD_BEGIN_LEN] : 0;
        length(p.length === UPD_BEGIN_LEN || (p.length === UPD_BEGIN_LEN + 1 && flags !== 0));   // no flag: 72 bytes
        value(flags === 0 || (flags & ~UPD_FLAG_ERASE) === UPD_FLAG_STOCK, 'flags ' + flags);
        const f = { size: u32(0), sha256: p.slice(4, 36), model: p[36], variant: p[37], chunk: dv.getUint16(38, true), first: p.slice(40, 72) };
        value(f.size >= 1 && f.size <= (flags ? UPD_STOCK_END : UPD_END), 'size ' + f.size);
        value(updChunkOk(f.chunk), 'chunk ' + f.chunk);
        if (flags) f.flags = flags;
        return f;
      }
      case T.UPDATE_STATE: {
        length(p.length === UPD_STATE_LEN);
        const f = { state: p[0], reason: p[1], next: u32(2), size: u32(6), sha256: p.slice(10, 42), erased: p[42], to_erase: p[43],
          held: dv.getUint16(44, true) };
        value(f.state < UPD_STATES.length && f.reason < UPD_REASONS.length, 'state ' + f.state + ', reason ' + f.reason);
        return f;
      }
      case T.UPDATE_CHUNK: {
        length(p.length >= 8 && updChunkOk(p.length - 8));
        const f = { offset: u32(0), crc: u32(4), data: p.slice(8) };
        value(f.offset % UPD_ALIGN === 0, 'offset ' + f.offset);
        span(f.offset, f.data.length, UPD_STOCK_END);
        return f;
      }
      case T.UPDATE_ACK: {
        length(p.length === 5);
        const f = { next: u32(0), status: p[4] };
        value(f.status < UPD_ACKS.length, 'status ' + f.status);
        return f;
      }
      case T.UPDATE_END:
        length(p.length === 0);
        return {};
      case T.FLASH_READ: {
        length(p.length === 6);
        const f = { offset: u32(0), length: dv.getUint16(4, true) };
        value(f.length >= 1 && f.length <= UPD_READ_MAX, 'length ' + f.length);
        span(f.offset, f.length);
        return f;
      }
      case T.FLASH_DATA: {
        length(p.length >= 5 && p.length <= 4 + UPD_READ_MAX);
        const f = { offset: u32(0), data: p.slice(4) };
        span(f.offset, f.data.length);
        return f;
      }
      default: {   // UPDATE_GET: the size optional
        length(p.length === 0 || p.length === 4);
        if (!p.length) return {};
        const size = u32(0);
        value(size >= 1 && size <= UPD_END, 'size ' + size);
        return { size };
      }
    }
  }
  function updEncode(type, f) {
    for (const k of ['sha256', 'first']) {
      if (f[k] !== undefined && f[k].length !== 32) throw new OprotoError(Err.BAD_LENGTH, NAMES[type] + ': ' + k + ' of ' + f[k].length + ' bytes');
    }
    let p;
    const make = n => { p = new Uint8Array(n); return new DataView(p.buffer); };
    switch (type) {
      case T.UPDATE_BEGIN: {
        const dv = make(f.flags ? UPD_BEGIN_LEN + 1 : UPD_BEGIN_LEN);   // the flags byte only when set
        // model and variant are u8 ids; anything else (a manifest's name such as "PMR-171") goes as not stated (0xFF): a
        // name written as is became 0, which the radio refused as another model's firmware (6 Dec 2026)
        const id = v => (Number.isInteger(v) && v >= 0 && v <= 0xFF ? v : 0xFF);
        dv.setUint32(0, f.size, true); p.set(f.sha256, 4); p[36] = id(f.model);
        p[37] = id(f.variant); dv.setUint16(38, f.chunk, true); p.set(f.first, 40);
        if (f.flags) p[UPD_BEGIN_LEN] = f.flags;
        break;
      }
      case T.UPDATE_STATE: {
        const dv = make(UPD_STATE_LEN);
        p[0] = f.state || 0; p[1] = f.reason || 0; dv.setUint32(2, f.next || 0, true); dv.setUint32(6, f.size || 0, true);
        if (f.sha256) p.set(f.sha256, 10);
        p[42] = f.erased || 0; p[43] = f.to_erase || 0; dv.setUint16(44, f.held || 0, true);
        break;
      }
      case T.UPDATE_CHUNK: {
        const data = Uint8Array.from(f.data || []), dv = make(8 + data.length);
        dv.setUint32(0, f.offset, true); dv.setUint32(4, f.crc === undefined ? crc32(data) : f.crc, true); p.set(data, 8);
        break;
      }
      case T.UPDATE_ACK: { const dv = make(5); dv.setUint32(0, f.next, true); p[4] = f.status || 0; break; }
      case T.UPDATE_END: make(0); break;
      case T.FLASH_READ: { const dv = make(6); dv.setUint32(0, f.offset, true); dv.setUint16(4, f.length, true); break; }
      case T.FLASH_DATA: {
        const data = Uint8Array.from(f.data || []), dv = make(4 + data.length);
        dv.setUint32(0, f.offset, true); p.set(data, 4);
        break;
      }
      default: if (f.size === undefined) make(0); else make(4).setUint32(0, f.size, true);
    }
    updDecode(type, p);   // the same checks the radio makes
    return p;
  }

  function concat(parts) {
    const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
    let at = 0;
    for (const p of parts) { out.set(p, at); at += p.length; }
    return out;
  }
  // A channel's tags in tag order, then the tags it kept and doesn't know (extra, as received).
  function chanTags(f) {
    const parts = [];
    for (const t of Object.keys(TAGS).map(Number).sort((a, b) => a - b)) {
      const [name, c] = TAGS[t];
      if (f[name] === undefined) continue;
      let v;
      if (c === 's') v = Uint8Array.from(f[name], ch => ch.charCodeAt(0) & 0xFF);
      else if (c === 'b') v = Uint8Array.from(f[name]);
      else { v = new Uint8Array(SIZE[c]); put(new DataView(v.buffer), 0, c, f[name]); }
      if (v.length > 255 || (c === 'b' && !v.length)) throw new OprotoError(Err.BAD_LENGTH, name + ': ' + v.length + ' bytes');
      parts.push(Uint8Array.of(t, v.length), v);
    }
    if (f.extra) parts.push(Uint8Array.from(f.extra));
    return concat(parts);
  }
  // Tags as fields; unknown ones kept whole in extra. values: the checks the radio makes on a CHAN_SET.
  function chanParse(p, values) {
    const out = {}, extra = [];
    let i = 0;
    while (i < p.length) {
      if (i + 2 > p.length || i + 2 + p[i + 1] > p.length) throw new OprotoError(Err.BAD_LENGTH, 'tag at ' + i + ' runs past the end');
      const t = p[i], n = p[i + 1], v = p.subarray(i + 2, i + 2 + n);
      if (!TAGS[t]) extra.push(p.subarray(i, i + 2 + n));
      else {
        const [name, c] = TAGS[t];
        if (c === 'b' && !n) throw new OprotoError(Err.BAD_LENGTH, 'raw: empty');
        if (c !== 's' && c !== 'b' && n !== SIZE[c]) throw new OprotoError(Err.BAD_LENGTH, name + ': ' + n + ' bytes');
        if (values && out[name] !== undefined) throw new OprotoError(Err.BAD_VALUE, name + ' twice');
        out[name] = c === 's' ? String.fromCharCode(...v) : c === 'b' ? Uint8Array.from(v) : get(new DataView(v.buffer, v.byteOffset, n), 0, c);
      }
      i += 2 + n;
    }
    if (extra.length) out.extra = concat(extra);
    if (values) {
      const name = out.name || '';
      const bad = (out.mode || 0) > CHAN_MODE_MAX || name.length > CHAN_NAME_MAX || /[^\x20-\x7e]/.test(name)
        || ((out.rx_dcs || 0) & 0x7E00) || ((out.tx_dcs || 0) & 0x7E00) || ((out.flags || 0) & ~(CF_SKIP | CF_TX_OFF))
        || (out.power_step || 0) > CHAN_STEP_MAX || (out.watts_dw || 0) > WATTS_MAX_DW || (out.dmr_type || 0) > 2 || (out.dmr_cc || 0) > 15 || (out.dmr_slot !== undefined && out.dmr_slot !== 1 && out.dmr_slot !== 2);
      if (bad) throw new OprotoError(Err.BAD_VALUE, 'CHAN_SET: ' + JSON.stringify(out));
    }
    return out;
  }
  function infoEncode(f) {
    const ranges = f.ranges || [], power = f.power_dw || [];
    if (ranges.length > CHAN_RANGES || power.length > CHAN_POWERS) throw new OprotoError(Err.BAD_VALUE, 'CHAN_INFO: too many ranges or power levels');
    const out = new Uint8Array(30 + 8 * ranges.length + 2 * power.length), dv = new DataView(out.buffer);
    dv.setUint16(0, f.count || 0, true); out[2] = f.name_len || 0; out[3] = f.raw_len || 0; dv.setUint32(4, (f.fields || 0) >>> 0, true);
    out.set(Uint8Array.from(f.tones || []).subarray(0, 7), 8); out.set(Uint8Array.from(f.dcs || []).subarray(0, 13), 15);
    out[28] = ranges.length;
    let at = 29;
    for (const [lo, hi] of ranges) { dv.setUint32(at, lo, true); dv.setUint32(at + 4, hi, true); at += 8; }
    out[at++] = power.length;
    for (const w of power) { dv.setUint16(at, w, true); at += 2; }
    return out;
  }
  function infoDecode(p, dv) {
    const short = () => new OprotoError(Err.BAD_LENGTH, 'CHAN_INFO: ' + p.length + ' bytes');
    if (p.length < 29) throw short();
    const f = { count: dv.getUint16(0, true), name_len: p[2], raw_len: p[3], fields: dv.getUint32(4, true),
      tones: Uint8Array.from(p.subarray(8, 15)), dcs: Uint8Array.from(p.subarray(15, 28)), ranges: [], power_dw: [] };
    let n = p[28], at = 29;
    if (n > CHAN_RANGES) throw new OprotoError(Err.BAD_VALUE, 'CHAN_INFO: ' + n + ' ranges');
    if (at + 8 * n + 1 > p.length) throw short();
    for (let k = 0; k < n; k++, at += 8) f.ranges.push([dv.getUint32(at, true), dv.getUint32(at + 4, true)]);
    n = p[at++];
    if (n > CHAN_POWERS) throw new OprotoError(Err.BAD_VALUE, 'CHAN_INFO: ' + n + ' power levels');
    if (at + 2 * n > p.length) throw short();
    for (let k = 0; k < n; k++, at += 2) f.power_dw.push(dv.getUint16(at, true));
    return f;
  }
  // CHAN_INFO's bitmaps: table indexes in and out
  function bitmap(indexes, nbytes) { const b = new Uint8Array(nbytes); for (const i of indexes) b[i >> 3] |= 1 << (i & 7); return b; }
  function bitsOf(b) { const out = []; for (let i = 0; i < b.length * 8; i++) if (b[i >> 3] & (1 << (i & 7))) out.push(i); return out; }

  const utf8 = new TextEncoder();
  const fromUtf8 = new TextDecoder('utf-8');

  // FT8_LIST: u16 slot, u8 mode, u8 flags, u8 n, then n lines to the payload's end (no length field, as firmware/oproto
  // writes it); a line is s8 SNR dB, s16 dt in 10 ms, u16 audio Hz, u8 kind, u8 m, text[m] (m up to 35, longer is cut).
  // JS8_LIST is the same with sub (0-3) for mode, bits (the frame's 3 flag bits) for kind and text up to 12.
  function ft8ListEncode(f, js8) {
    const lines = f.lines || [], most = js8 ? JS8_FRAME_MAX : FT8_TEXT_MAX, name = js8 ? 'JS8_LIST' : 'FT8_LIST';
    if (lines.length > 255) throw new OprotoError(Err.BAD_VALUE, name + ': ' + lines.length + ' lines');
    const head = new Uint8Array(5), parts = [head];
    new DataView(head.buffer).setUint16(0, f.slot || 0, true);
    head[2] = (js8 ? f.sub : f.mode) || 0; head[3] = f.flags || 0; head[4] = lines.length;
    for (const l of lines) {
      const text = utf8.encode(l.text || '').subarray(0, most), b = new Uint8Array(FT8_LINE_HEAD + text.length), dv = new DataView(b.buffer);
      dv.setInt8(0, l.snr || 0); dv.setInt16(1, l.dt_cs || 0, true); dv.setUint16(3, l.hz || 0, true); b[5] = (js8 ? l.bits : l.kind) || 0; b[6] = text.length;
      b.set(text, FT8_LINE_HEAD);
      parts.push(b);
    }
    const out = concat(parts);
    if (out.length > PAYLOAD_MAX) throw new OprotoError(Err.BAD_LENGTH, 'payload of ' + out.length + ' bytes');
    return out;
  }
  function ft8ListDecode(p, dv, js8) {
    const most = js8 ? JS8_FRAME_MAX : FT8_TEXT_MAX, name = js8 ? 'JS8_LIST' : 'FT8_LIST';
    if (p.length < 5) throw new OprotoError(Err.BAD_LENGTH, name + ': ' + p.length + ' bytes, needs 5');
    const out = js8 ? { slot: dv.getUint16(0, true), sub: p[2], flags: p[3], lines: [] } : { slot: dv.getUint16(0, true), mode: p[2], flags: p[3], lines: [] }, n = p[4];
    if (js8 ? out.sub >= JS8_SUBS.length : out.mode === 0 || out.mode >= FT8_MODES.length) throw new OprotoError(Err.BAD_VALUE, name + ' mode ' + p[2]);
    let at = 5;
    for (let i = 0; i < n; i++) {
      const m = at + FT8_LINE_HEAD <= p.length ? p[at + 6] : -1;
      if (m < 0 || m > most || at + FT8_LINE_HEAD + m > p.length) throw new OprotoError(Err.BAD_LENGTH, name + ': line ' + i + ' cut short or too long');
      out.lines.push({ snr: dv.getInt8(at), dt_cs: dv.getInt16(at + 1, true), hz: dv.getUint16(at + 3, true), [js8 ? 'bits' : 'kind']: p[at + 5],
        text: fromUtf8.decode(p.subarray(at + FT8_LINE_HEAD, at + FT8_LINE_HEAD + m)) });
      at += FT8_LINE_HEAD + m;
    }
    if (at !== p.length) throw new OprotoError(Err.BAD_LENGTH, name + ': ' + (p.length - at) + ' bytes after ' + n + ' lines');
    return out;
  }

  // JS8_MSG: u8 sub, u8 flags, s8 SNR, u16 Hz, u16 slot, u8 cmd (255 none), s16 num, then from, to and grid (u8 n, n bytes
  // each) and the text to the end. Lengths are checked before values, as firmware/oproto does.
  function js8MsgEncode(f) {
    const [from, to, grid, text] = ['from', 'to', 'grid', 'text'].map(k => utf8.encode(f[k] || ''));
    if (from.length > JS8_CALL_MAX || to.length > JS8_CALL_MAX || grid.length > JS8_GRID_MAX || text.length > JS8_TEXT_MAX)
      throw new OprotoError(Err.BAD_VALUE, 'JS8_MSG: a field too long');
    const head = new Uint8Array(10), dv = new DataView(head.buffer);
    head[0] = f.sub || 0; head[1] = f.flags || 0; dv.setInt8(2, f.snr || 0); dv.setUint16(3, f.hz || 0, true); dv.setUint16(5, f.slot || 0, true);
    head[7] = f.cmd === undefined ? JS8_NO_CMD : f.cmd; dv.setInt16(8, f.num || 0, true);
    return concat([head, Uint8Array.of(from.length), from, Uint8Array.of(to.length), to, Uint8Array.of(grid.length), grid, text]);
  }
  function js8MsgDecode(p, dv) {
    const cut = () => { throw new OprotoError(Err.BAD_LENGTH, 'JS8_MSG: ' + p.length + ' bytes, cut short'); };
    if (p.length < 10) cut();
    const out = { sub: p[0], flags: p[1], snr: dv.getInt8(2), hz: dv.getUint16(3, true), slot: dv.getUint16(5, true), cmd: p[7], num: dv.getInt16(8, true) };
    let at = 10;
    const field = () => { if (at >= p.length || at + 1 + p[at] > p.length) cut(); const b = p.subarray(at + 1, at + 1 + p[at]); at += 1 + p[at]; return b; };
    const from = field(), to = field(), grid = field(), text = p.subarray(at);
    if (out.sub >= JS8_SUBS.length || from.length > JS8_CALL_MAX || to.length > JS8_CALL_MAX || grid.length > JS8_GRID_MAX || text.length > JS8_TEXT_MAX)
      throw new OprotoError(Err.BAD_VALUE, 'JS8_MSG: submode ' + out.sub + ' or a field too long');
    return Object.assign(out, { from: fromUtf8.decode(from), to: fromUtf8.decode(to), grid: fromUtf8.decode(grid), text: fromUtf8.decode(text) });
  }

  // JS8_TABLE: a client's u8 table asks for it ({ table, ask: true }); the radio's answer, in parts, is u8 table, u8 flags
  // (0x01 the last part), u8 n and n rows: u8 cmd, u8 flags, s8 SNR, u16 Hz, u32 age_s, u8 a, the call, u8 b, the text
  // (the grid, or the inbox's message).
  function js8TableEncode(f) {
    if (f.ask) return Uint8Array.of(f.table || 0);
    const rows = f.rows || [];
    if (rows.length > 255) throw new OprotoError(Err.BAD_VALUE, 'JS8_TABLE: ' + rows.length + ' rows');
    const parts = [Uint8Array.of(f.table || 0, f.flags || 0, rows.length)];
    for (const r of rows) {
      const call = utf8.encode(r.call || ''), text = utf8.encode(r.text || '');
      if (call.length > JS8_CALL_MAX || text.length > JS8_TEXT_MAX) throw new OprotoError(Err.BAD_VALUE, 'JS8_TABLE: a row too long');
      const b = new Uint8Array(JS8_ROW_HEAD), dv = new DataView(b.buffer);
      b[0] = r.cmd === undefined ? JS8_NO_CMD : r.cmd; b[1] = r.flags || 0; dv.setInt8(2, r.snr || 0); dv.setUint16(3, r.hz || 0, true);
      dv.setUint32(5, (r.age_s || 0) >>> 0, true); b[9] = call.length;
      parts.push(b, call, Uint8Array.of(text.length), text);
    }
    const out = concat(parts);
    if (out.length > PAYLOAD_MAX) throw new OprotoError(Err.BAD_LENGTH, 'payload of ' + out.length + ' bytes');
    return out;
  }
  function js8TableDecode(p, dv) {
    if (p.length < 1 || p.length === 2) throw new OprotoError(Err.BAD_LENGTH, 'JS8_TABLE: ' + p.length + ' bytes');
    const out = p.length === 1 ? { table: p[0], ask: true } : { table: p[0], ask: false, flags: p[1], rows: [] };
    if (!out.ask) {
      let at = 3;
      for (let i = 0; i < p[2]; i++) {
        const nc = at + JS8_ROW_HEAD < p.length ? p[at + 9] : -1, nt = nc >= 0 && nc <= JS8_CALL_MAX && at + JS8_ROW_HEAD + nc < p.length ? p[at + JS8_ROW_HEAD + nc] : -1;
        if (nt < 0 || nt > JS8_TEXT_MAX || at + JS8_ROW_HEAD + 1 + nc + nt > p.length) throw new OprotoError(Err.BAD_LENGTH, 'JS8_TABLE: row ' + i + ' cut short or too long');
        const c = at + JS8_ROW_HEAD;
        out.rows.push({ cmd: p[at], flags: p[at + 1], snr: dv.getInt8(at + 2), hz: dv.getUint16(at + 3, true), age_s: dv.getUint32(at + 5, true),
          call: fromUtf8.decode(p.subarray(c, c + nc)), text: fromUtf8.decode(p.subarray(c + 1 + nc, c + 1 + nc + nt)) });
        at = c + 1 + nc + nt;
      }
      if (at !== p.length) throw new OprotoError(Err.BAD_LENGTH, 'JS8_TABLE: ' + (p.length - at) + ' bytes after the rows');
    }
    if (out.table >= JS8_TABLES.length) throw new OprotoError(Err.BAD_VALUE, 'JS8_TABLE: table ' + out.table);
    return out;
  }

  function crc16(bytes, from, to) {
    let crc = 0xFFFF;
    for (let i = from || 0, end = to === undefined ? bytes.length : to; i < end; i++) {
      crc ^= bytes[i] << 8;
      for (let b = 0; b < 8; b++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
    }
    return crc;
  }

  // TIME_SET (0xA6, control, hop cap bit 20): u64 UTC ms (a safe-integer Number or a BigInt), u16 round trip ms
  const TIME_SET_LEN = 10;
  function timeSetEncode(f) {
    const rtt = f.rtt_ms || 0;
    if (!(typeof f.utc_ms === 'bigint' || Number.isSafeInteger(f.utc_ms)) || f.utc_ms < 0 || BigInt(f.utc_ms) >= 1n << 64n || !Number.isInteger(rtt) || rtt < 0 || rtt > 0xFFFF)
      throw new OprotoError(Err.BAD_VALUE, 'TIME_SET: utc_ms or rtt_ms out of range');
    const out = new Uint8Array(TIME_SET_LEN), dv = new DataView(out.buffer);
    dv.setBigUint64(0, BigInt(f.utc_ms), true); dv.setUint16(8, rtt, true);
    return out;
  }
  function timeSetDecode(p, dv) {
    if (p.length < TIME_SET_LEN) throw new OprotoError(Err.BAD_LENGTH, 'TIME_SET: ' + p.length + ' bytes');
    return { utc_ms: Number(dv.getBigUint64(0, true)), rtt_ms: dv.getUint16(8, true) };
  }
  CONTROL_TYPES.add(T.TIME_SET);
  CONTROL_TYPES.add(T.VFO_CTL);   // ctl-vfo

  // HOP_STATE (0xA4, radio, hop cap bit 20): u8 on, u8 rate, u16 channels, u8 time source, u8 synced,
  // u64 slot (a safe-integer Number), u32 refused TX dwells
  const HOP_STATE_LEN = 18;
  function hopStateEncode(f) {
    const slot = f.slot || 0;
    if (!Number.isSafeInteger(slot) || slot < 0) throw new OprotoError(Err.BAD_VALUE, 'HOP_STATE: slot out of range');
    const out = new Uint8Array(HOP_STATE_LEN), dv = new DataView(out.buffer);
    dv.setUint8(0, f.on & 0xFF); dv.setUint8(1, f.rate & 0xFF); dv.setUint16(2, f.n & 0xFFFF, true);
    dv.setUint8(4, f.time & 0xFF); dv.setUint8(5, f.synced & 0xFF);
    dv.setBigUint64(6, BigInt(slot), true); dv.setUint32(14, (f.refused || 0) >>> 0, true);
    return out;
  }
  function hopStateDecode(p, dv) {
    if (p.length < HOP_STATE_LEN) throw new OprotoError(Err.BAD_LENGTH, 'HOP_STATE: ' + p.length + ' bytes');
    return { on: dv.getUint8(0), rate: dv.getUint8(1), n: dv.getUint16(2, true), time: dv.getUint8(4),
      synced: dv.getUint8(5), slot: Number(dv.getBigUint64(6, true)), refused: dv.getUint32(14, true) };
  }

  // DIAG_GET, DIAG and RESTART (Cap2.DIAG), with the radio's length and value checks (as firmware/oproto)
  const DIAG_TYPES = new Set([T.DIAG_GET, T.DIAG, T.RESTART]), DIAG_SECTOR = 3;
  function diagDecode(type, p) {
    const ok = type === T.RESTART ? p.length === 1 : type === T.DIAG_GET ? p.length === 2
      : p.length > 2 && (p[0] === DIAG_SECTOR ? p.length === 34 : p.length % 4 === 2 && p.length <= 1022);
    if (!ok) throw new OprotoError(Err.BAD_LENGTH, NAMES[type] + ': ' + p.length + ' bytes');
    if (type === T.RESTART ? p[0] > 2 : p[0] > DIAG_SECTOR || p[1] > (p[0] === DIAG_SECTOR ? 15 : 0)) throw new OprotoError(Err.BAD_VALUE, NAMES[type] + ': ' + p[0]);
    if (type === T.RESTART) return { how: p[0] };
    const out = { section: p[0], arg: p[1] };
    if (type === T.DIAG) out.data = p.slice(2);
    return out;
  }
  // SWEEP (Cap2.SWEEP) by its first byte, with the radio's length and value checks (as firmware/oproto). A point is [hz, SWR x 100]
  const Sweep = { STOP: 0, START: 1, ASK: 2, STATE: 3, POINTS: 4 }, SWEEP_HEAD = 18;
  function sweepDecode(p) {
    const bad = (e, why) => { throw new OprotoError(e, 'SWEEP: ' + why); };
    if (!p.length) bad(Err.BAD_LENGTH, '0 bytes');
    if (p[0] > Sweep.POINTS) bad(Err.BAD_VALUE, p[0]);
    const v = new DataView(p.buffer, p.byteOffset, p.byteLength), op = p[0];
    if (op === Sweep.STATE) {
      if (p.length < SWEEP_HEAD) bad(Err.BAD_LENGTH, p.length + ' bytes');
      if (p[1] > 2 || p.length > SWEEP_HEAD + 64) bad(Err.BAD_VALUE, 'state');
      return { op, run: p[1], end: p[2], flags: p[3], id: p[4], done: v.getUint16(5, true), total: v.getUint16(7, true),
        lo_hz: v.getUint32(9, true), hi_hz: v.getUint32(13, true), watts: p[17], text: Array.from(p.slice(SWEEP_HEAD), c => String.fromCharCode(c)).join('') };
    }
    if (op !== Sweep.POINTS) return { op };
    if (p.length < 10 || p.length > 4 + 32 * 6 || (p.length - 4) % 6) bad(Err.BAD_LENGTH, p.length + ' bytes');
    const points = [];
    for (let i = 4; i < p.length; i += 6) points.push([v.getUint32(i, true), v.getUint16(i + 4, true)]);
    return { op, id: p[1], first: v.getUint16(2, true), points };
  }
  function sweepEncode(f) {
    let p = Uint8Array.of(f.op);
    if (f.op === Sweep.STATE) {
      const text = f.text || '';
      p = new Uint8Array(SWEEP_HEAD + text.length);
      const v = new DataView(p.buffer);
      p.set([f.op, f.run, f.end, f.flags, f.id]); v.setUint16(5, f.done, true); v.setUint16(7, f.total, true);
      v.setUint32(9, f.lo_hz, true); v.setUint32(13, f.hi_hz, true); p[17] = f.watts;
      for (let i = 0; i < text.length; i++) p[SWEEP_HEAD + i] = text.charCodeAt(i);
    } else if (f.op === Sweep.POINTS) {
      p = new Uint8Array(4 + 6 * f.points.length);
      const v = new DataView(p.buffer);
      p[0] = f.op; p[1] = f.id; v.setUint16(2, f.first, true);
      f.points.forEach((x, i) => { v.setUint32(4 + 6 * i, x[0], true); v.setUint16(8 + 6 * i, x[1], true); });
    }
    sweepDecode(p);
    return p;
  }
  function diagEncode(type, f) {
    const p = type === T.RESTART ? Uint8Array.of(f.how) : concat([Uint8Array.of(f.section, f.arg || 0), Uint8Array.from(f.data || [])]);
    diagDecode(type, p);
    return p;
  }

  function encodePayload(type, fields) {
    fields = fields || {};
    if (DIAG_TYPES.has(type)) return diagEncode(type, fields);
    if (type === T.SWEEP) return sweepEncode(fields);
    if (UPD_TYPES.has(type)) return updEncode(type, fields);
    if (type === T.CHAN || type === T.CHAN_SET) {
      const head = new Uint8Array(2);
      new DataView(head.buffer).setUint16(0, fields.index || 0, true);
      return concat([head, chanTags(fields)]);
    }
    if (type === T.CHAN_INFO) return infoEncode(fields);
    if (type === T.TIME_SET) return timeSetEncode(fields);
    if (type === T.HOP_STATE) return hopStateEncode(fields);
    if (type === T.FT8_LIST) return ft8ListEncode(fields);
    if (type === T.JS8_LIST) return ft8ListEncode(fields, true);
    if (type === T.JS8_MSG) return js8MsgEncode(fields);
    if (type === T.JS8_TABLE) return js8TableEncode(fields);
    if (type === T.STATE_SET) {
      const parts = [];
      let mask = 0, size = 1;
      for (const [bit, name, c] of SET_FIELDS) if (fields[name] !== undefined) { mask |= bit; parts.push([c, fields[name]]); size += SIZE[c]; }
      const out = new Uint8Array(size), dv = new DataView(out.buffer);
      out[0] = mask;
      let at = 1;
      for (const [c, v] of parts) { put(dv, at, c, v); at += SIZE[c]; }
      return out;
    }
    const lay = LAYOUT[type];
    if (!lay) throw new OprotoError(Err.UNKNOWN_TYPE, 'type ' + type);
    const [fmt, names, tail] = lay;
    let data = new Uint8Array(0);
    if (tail) {
      const [tname, , most, asText] = tail;
      const v = fields[tname];
      data = asText ? utf8.encode(v || '') : Uint8Array.from(v || []);
      if (most !== null && data.length > most) throw new OprotoError(Err.BAD_VALUE, tname + ': ' + data.length + ' bytes, at most ' + most);
    }
    const head = fmtSize(fmt);
    if (head + data.length > PAYLOAD_MAX) throw new OprotoError(Err.BAD_LENGTH, 'payload of ' + (head + data.length) + ' bytes');
    const out = new Uint8Array(head + data.length), dv = new DataView(out.buffer);
    let at = 0;
    names.forEach((n, i) => { put(dv, at, fmt[i], n === '_n' ? data.length : (fields[n] || 0)); at += SIZE[fmt[i]]; });
    out.set(data, head);
    if (type === T.SPECTRUM && fields.scale) return concat([out, Uint8Array.of(fields.scale)]);
    if (type === T.STATE && fields.power_step && fields.step_top) { // steps-30-fix: the step tops, after RIT and XIT
      const t = new Uint8Array(7), d = new DataView(t.buffer);
      t[0] = fields.power_step; d.setInt16(1, fields.rit_hz || 0, true); d.setInt16(3, fields.xit_hz || 0, true);
      t[5] = fields.step_top; t[6] = fields.step_fm_top || 0;
      const lims = fields.held || fields.trip_dw || fields.tune_dw, held = fields.held ? Uint8Array.of(fields.held, fields.held_c & 0xFF) : new Uint8Array(0);
      if (!fields.drive_dw && !fields.top_dw && !lims) return concat([out, t]);
      const w = new Uint8Array(lims ? 8 : 4), dw = new DataView(w.buffer); // watts-app: what the power gives, the band's most, and the two limits
      ['drive_dw', 'top_dw', 'trip_dw', 'tune_dw'].slice(0, w.length / 2).forEach((k, i) => dw.setUint16(2 * i, fields[k] || 0, true)); return concat([out, t, w, held]);
    }
    if (type === T.STATE && fields.power_step) return concat([out, Uint8Array.of(fields.power_step)]); // 1.6: a radio in steps
    if (type === T.PONG && fields.too_big !== undefined) { // 1.2: the link's drop counts
      const t = new Uint8Array(16), d = new DataView(t.buffer); PONG_COUNTS.forEach((k, i) => d.setUint32(4 * i, (fields[k] || 0) >>> 0, true)); return concat([out, t]);
    }
    if (type === T.TEXT_STATE && fields.stops !== undefined) return concat([out, Uint8Array.of(fields.stops)]); // CW: the radio's count of stops
    if (type === T.FT8_STATE && fields.slice_cycles !== undefined) { // the longest decode slice in CPU cycles, 0 until measured
      const t = new Uint8Array(4); new DataView(t.buffer).setUint32(0, fields.slice_cycles >>> 0, true); return concat([out, t]);
    }
    if (type === T.HELLO_ACK && fields.release !== undefined) { // 1.3: the radio's release name
      const v = Uint8Array.from(String(fields.release), ch => ch.charCodeAt(0) & 0xFF);
      if (v.length > NAME_MAX) throw new OprotoError(Err.BAD_VALUE, 'release: ' + v.length + ' bytes, at most ' + NAME_MAX);
      const more = new Uint8Array(fields.caps2 ? 4 : 0);   // the second capability word, after the name
      if (fields.caps2) new DataView(more.buffer).setUint32(0, fields.caps2, true);
      return concat([out, Uint8Array.of(v.length), v, more]);
    }
    return out;
  }

  // Value checks the radio makes on what a client sends (as firmware/oproto does).
  function checkValues(type, f) {
    const bad = (type === T.HELLO && f.max_payload < CLIENT_MIN) || (type === T.CONTROL && f.want > 1)
      || (type === T.SUBSCRIBE && !Object.values(Stream).includes(f.stream))
      || (type === T.PTT && f.on > 1) || (type === T.TEXT_SEND && !(f.target >= 1 && f.target <= 5))
      || (type === T.MEM_SET && f.mode > MODE_MAX) || (type === T.CHAN_READ && f.count === 0) || (type === T.AUDIO && f.format !== 1 && f.format !== 2)
      || (type === T.MENU_READ && f.count === 0) || (type === T.MENU_ITEM && f.kind >= MENU_KINDS.length)
      || (type === T.SET_STEP && f.steps === 0) || (type === T.TEXT_STATE_GET && !(f.target >= 1 && f.target <= 5))
      || (type === T.FT8_CTL && f.mode >= FT8_MODES.length && f.mode !== FT8_OLIVIA) || (type === T.FT8_SEND && (f.action > Ft8Send.TEXT || f.parity > 1)) || (type === T.FT8_CLOCK && f.utc_ms >= FT8_DAY_MS)
      || (type === T.JS8_SEND && (f.action > 4 || (f.action === 4 && f.value > 0x7F)))
      || (type === T.JS8_CTL && (f.mode >= JS8_MODES.length || f.offset_ms < -JS8_OFFSET_MAX || f.offset_ms > JS8_OFFSET_MAX))
      || (type === T.VFO_CTL && vfoBad(f.action, f.value))
      || (type === T.KEY && (f.action > KeyAction.TURN || (f.action === KeyAction.TURN && f.steps === 0)))
      || (type === T.TUNER_CTL && f.action > 1)
      || (type === T.SCAN_CTL && (f.action > 2 || f.kind > 2 || f.dir > 1))
      || (type === T.WSPR_CTL && (f.action > 2 || (f.action === 1 && ![2, 3, 5, 10].includes(f.every)) || (f.action > 0
        && (![1, 2, 4, 8, 24].includes(f.hours) || ![2, 5, 10, 20, 50].includes(f.dw) || (f.tone !== 0 && (f.tone < 1410 || f.tone > 1590))))))
      || (type === T.WSPR_STATE && f.run > 3) || (type === T.IQ && f.format !== 1)
      || (type === T.SCAN_STATE && (f.state > 2 || f.kind > 1 || f.stop > 4 || (f.flags & ~1) !== 0));
    if (bad) throw new OprotoError(Err.BAD_VALUE, NAMES[type] + ': ' + JSON.stringify(f));
  }

  function decodePayload(type, p) {
    p = p instanceof Uint8Array ? p : Uint8Array.from(p);
    const dv = new DataView(p.buffer, p.byteOffset, p.byteLength);
    if (UPD_TYPES.has(type)) return updDecode(type, p);
    if (DIAG_TYPES.has(type)) return diagDecode(type, p);
    if (type === T.SWEEP) return sweepDecode(p);
    if (type === T.CHAN || type === T.CHAN_SET) {
      if (p.length < 2) throw new OprotoError(Err.BAD_LENGTH, NAMES[type] + ': no index');
      return Object.assign({ index: dv.getUint16(0, true) }, chanParse(p.subarray(2), type === T.CHAN_SET));
    }
    if (type === T.CHAN_INFO) return infoDecode(p, dv);
    if (type === T.TIME_SET) return timeSetDecode(p, dv);
    if (type === T.HOP_STATE) return hopStateDecode(p, dv);
    if (type === T.FT8_LIST) return ft8ListDecode(p, dv);
    if (type === T.JS8_LIST) return ft8ListDecode(p, dv, true);
    if (type === T.JS8_MSG) return js8MsgDecode(p, dv);
    if (type === T.JS8_TABLE) return js8TableDecode(p, dv);
    if (type === T.STATE_SET) {
      if (!p.length) throw new OprotoError(Err.BAD_LENGTH, 'STATE_SET: empty');
      const mask = p[0], out = { mask };
      if (mask & ~0x7F) throw new OprotoError(Err.BAD_VALUE, 'STATE_SET mask ' + mask);
      let at = 1;
      for (const [bit, name, c] of SET_FIELDS) {
        if (!(mask & bit)) continue;
        if (at + SIZE[c] > p.length) throw new OprotoError(Err.BAD_LENGTH, 'STATE_SET: no ' + name);
        out[name] = get(dv, at, c); at += SIZE[c];
      }
      if ((out.mode || 0) > MODE_MAX) throw new OprotoError(Err.BAD_VALUE, 'mode ' + out.mode);
      if ((out.by || 0) > By.DIAL) throw new OprotoError(Err.BAD_VALUE, 'by ' + out.by);
      return out;
    }
    const lay = LAYOUT[type];
    if (!lay) throw new OprotoError(Err.UNKNOWN_TYPE, 'type ' + type);
    const [fmt, names, tail] = lay, size = fmtSize(fmt);
    if (p.length < size) throw new OprotoError(Err.BAD_LENGTH, NAMES[type] + ': ' + p.length + ' bytes, needs ' + size);
    const out = {};
    let at = 0, n = 0;
    names.forEach((name, i) => { const v = get(dv, at, fmt[i]); at += SIZE[fmt[i]]; if (name === '_n') n = v; else out[name] = v; });
    checkValues(type, out);
    if (tail) {
      const [tname, kind, most, asText] = tail;
      let data;
      if (kind === 'rest') {
        data = p.subarray(size);
        if (most !== null && data.length > most) throw new OprotoError(Err.BAD_VALUE, tname + ': ' + data.length + ' bytes, at most ' + most);
      }
      else {
        if (n > most) throw new OprotoError(Err.BAD_VALUE, tname + ': ' + n + ', at most ' + most);
        if (size + n > p.length) throw new OprotoError(Err.BAD_LENGTH, tname + ': ' + n + ' bytes, ' + (p.length - size) + ' there');
        data = p.subarray(size, size + n);
      }
      out[tname] = asText ? fromUtf8.decode(data) : Uint8Array.from(data);
      if (type === T.SPECTRUM && p.length > size + data.length) out.scale = p[size + data.length];
    }
    if (type === T.STATE && p.length >= size + 15) { out.trip_dw = dv.getUint16(size + 11, true); out.tune_dw = dv.getUint16(size + 13, true); } // watts-app: under these no SWR trip, no auto tune
    if (type === T.STATE && p.length >= size + 17) { out.held = p[size + 15]; out.held_c = dv.getInt8(size + 16); } // full-power: why the power is under what is set
    if (type === T.STATE && p.length >= size + 11) { out.drive_dw = dv.getUint16(size + 7, true); out.top_dw = dv.getUint16(size + 9, true); } // watts-app: 0.1 W, by the radio's tables
    if (type === T.ACCESS && p.length > size) out.wait = p[size];   // from the app at home, to a paired device: the seconds until it may ask again
    if (type === T.STATE && p.length >= size + 7) { out.step_top = p[size + 5]; out.step_fm_top = p[size + 6]; } // steps-30-fix: after RIT and XIT
    if (type === T.STATE && p.length >= size + 5) { out.rit_hz = dv.getInt16(size + 1, true); out.xit_hz = dv.getInt16(size + 3, true); } // vfo-keep: an older radio leaves them out when both are 0
    if (type === T.STATE && p.length > size) out.power_step = p[size]; // 1.6 (power-steps): the step 1-30 (1-25 before steps-30), only from a radio in steps
    if (type === T.PONG && p.length > size) { // 1.2: the link's drop counts, all four or none
      if (p.length < size + 16) throw new OprotoError(Err.BAD_LENGTH, 'PONG: ' + p.length + ' bytes, ' + size + ' or ' + (size + 16));
      PONG_COUNTS.forEach((k, i) => { out[k] = dv.getUint32(size + 4 * i, true); });
    }
    if (type === T.HELLO_ACK && p.length > size) { // 1.3: the radio's release name, absent from older radios
      const n = p[size];
      if (n > NAME_MAX) throw new OprotoError(Err.BAD_VALUE, 'release: ' + n + ', at most ' + NAME_MAX);
      if (size + 1 + n > p.length) throw new OprotoError(Err.BAD_LENGTH, 'release: ' + n + ' bytes, ' + (p.length - size - 1) + ' there');
      out.release = fromUtf8.decode(p.subarray(size + 1, size + 1 + n));
      if (p.length >= size + 5 + n) out.caps2 = dv.getUint32(size + 1 + n, true);   // absent from older radios
    }
    if (type === T.DECODE) decodeCheck(out.decoder, out.kind, out.raw);
    if (type === T.PACKET) packetCheck(out.port, out.flags, out.raw.length);
    if (type === T.TEXT_STATE && p.length > size) out.stops = p[size]; // absent from a radio that doesn't count its stops
    if (type === T.FT8_STATE) { // a trailing u32 slice_cycles, absent from radios before ft8-fixes; nothing else fits
      if (p.length !== size && p.length !== size + 4) throw new OprotoError(Err.BAD_LENGTH, 'FT8_STATE: ' + p.length + ' bytes, ' + size + ' or ' + (size + 4));
      if (p.length === size + 4) out.slice_cycles = dv.getUint32(size, true);
    }
    return out;
  }

  // What the app says of a HELLO_ACK: the protocol, and the radio's release name when it sends one (1.3)
  function helloText(ack) {
    return 'protocol ' + ack.major + '.' + ack.minor + (ack.release ? ', firmware ' + ack.release : '');
  }

  // DECODE's decoder, kind and the rest's length agree, or an OprotoError (as firmware/oproto oproto_decode_check)
  function decodeCheck(decoder, kind, r) {
    const bad = m => { throw new OprotoError(Err.BAD_LENGTH, 'DECODE: ' + m); };
    if (!(decoder >= Dec.NAVTEX && decoder <= Dec.HELL) || kind > 7 || !(DEC_KINDS[decoder] & (1 << kind)))
      throw new OprotoError(Err.BAD_VALUE, 'DECODE: decoder ' + decoder + ', kind ' + kind);
    if (kind === DecKind.MSG_START && r.length !== 3) bad('start of ' + r.length + ' bytes, needs 3');
    if (kind === DecKind.MSG_END) {
      if (r.length !== 5) bad('end of ' + r.length + ' bytes, needs 5');
      if (r[0] > 1) throw new OprotoError(Err.BAD_VALUE, 'DECODE: complete ' + r[0]);
    }
    if (kind === DecKind.DSC_CALL) {
      if (r.length < 1 || r.length < 1 + r[0] + DEC_DSC_FIELDS) bad('DSC call cut short');
      const ni = r[r[0] + DEC_DSC_FIELDS];
      if (ni > DEC_DSC_INFO) throw new OprotoError(Err.BAD_VALUE, 'DECODE: ' + ni + ' info');
      if (r.length !== 1 + r[0] + DEC_DSC_FIELDS + ni) bad('DSC call of ' + r.length + ' bytes');
    }
    if (kind === DecKind.HELL_COLS && !(r.length >= 4 + DEC_HELL_ROWS && (r.length - 4) % DEC_HELL_ROWS === 0)) bad('Hell columns of ' + r.length + ' bytes');
  }

  // PACKET's port, flags and frame length, or an OprotoError (as firmware/oproto oproto_packet_check)
  function packetCheck(port, flags, n) {
    if (port !== 0 || (flags & ~1)) throw new OprotoError(Err.BAD_VALUE, 'PACKET: port ' + port + ', flags ' + flags);
    if (n < PACKET_MIN || n > PACKET_MAX) throw new OprotoError(Err.BAD_LENGTH, 'PACKET: frame of ' + n + ' bytes');
  }

  function frame(type, seq, payload) {
    payload = payload || new Uint8Array(0);
    if (payload.length > PAYLOAD_MAX) throw new OprotoError(Err.BAD_LENGTH, 'payload of ' + payload.length + ' bytes');
    const n = payload.length, out = new Uint8Array(n + HEADER + 2);
    out[0] = SYNC0; out[1] = SYNC1; out[2] = n & 0xFF; out[3] = n >> 8; out[4] = type; out[5] = seq & 0xFF;
    out.set(payload, HEADER);
    const crc = crc16(out, 2, HEADER + n);
    out[HEADER + n] = crc & 0xFF; out[HEADER + n + 1] = crc >> 8;
    return out;
  }
  function encode(type, seq, fields) { return frame(type, seq, encodePayload(type, fields)); }
  function needsControl(type, fields) {
    if (type === T.SCAN_CTL || type === T.TUNER_CTL || type === T.WSPR_CTL) return !!(fields && fields.action);   // ctl-scan: a stop needs no control
    if (type === T.SWEEP) return !!fields && fields.op === Sweep.START;   // sweep-app: a stop and an ask need none
    return CONTROL_TYPES.has(type) || (type === T.PTT && !!(fields && fields.on));
  }

  // Bytes in, {type, seq, payload} out, one byte at a time, as the radio's decoder.
  class Decoder {
    constructor() { this.buf = []; this.lastMs = 0; this.frames = this.badCrc = this.badLen = this.skipped = this.idleDrops = 0; }
    check() {
      const b = this.buf;
      if (!b.length) return ['need', 0];
      if (b[0] !== SYNC0 || (b.length >= 2 && b[1] !== SYNC1)) return ['sync', 0];
      if (b.length < 4) return ['need', 0];
      const n = b[2] | (b[3] << 8);
      if (n > PAYLOAD_MAX) return ['len', 0];
      const total = n + HEADER + 2;
      if (b.length < total) return ['need', 0];
      if (crc16(b, 2, HEADER + n) !== (b[HEADER + n] | (b[HEADER + n + 1] << 8))) return ['crc', 0];
      return ['frame', total];
    }
    feed(data, nowMs) {
      nowMs = nowMs || 0;
      const out = [];
      for (const byte of data) {
        if (this.buf.length && nowMs - this.lastMs >= IDLE_MS) { this.buf = []; this.idleDrops++; }
        this.lastMs = nowMs;
        if (!this.buf.length && byte !== SYNC0) { this.skipped++; continue; }
        this.buf.push(byte);
        for (;;) {
          const [what, total] = this.check();
          if (what === 'need') break;
          if (what === 'frame') {
            const b = this.buf;
            out.push({ type: b[4], seq: b[5], payload: Uint8Array.from(b.slice(HEADER, total - 2)) });
            this.frames++;
            this.buf = b.slice(total);
            continue;
          }
          if (what === 'len') this.badLen++;
          if (what === 'crc') this.badCrc++;
          let i = 1;
          while (i < this.buf.length && this.buf[i] !== SYNC0) i++;
          this.skipped += i;
          this.buf = this.buf.slice(i);
        }
      }
      return out;
    }
    busy(nowMs) { return this.buf.length > 0 && nowMs - this.lastMs < IDLE_MS; }
  }

  // The largest of each run of source points, as the radio reduces 512 to n.
  function reducePoints(points, nOut) {
    const nIn = points.length;
    if (!(nOut >= POINTS_MIN && nOut <= Math.min(nIn, SRC_POINTS))) throw new OprotoError(Err.BAD_VALUE, nOut + ' points from ' + nIn);
    const out = new Uint8Array(nOut);
    for (let i = 0; i < nOut; i++) {
      let m = 0;
      for (let j = Math.floor(i * nIn / nOut), e = Math.floor((i + 1) * nIn / nOut); j < e; j++) if (points[j] > m) m = points[j];
      out[i] = m;
    }
    return out;
  }

  // [rate, points] as the radio will serve a SUBSCRIBE on this link.
  function streamClamp(link, stream, rate, points) {
    rate = Math.min(rate, RATE_MAX);
    if (stream !== Stream.SPECTRUM) return [rate, 0];
    points = Math.max(POINTS_MIN, Math.min(points, SRC_POINTS));
    if (link === Link.BT) rate = Math.min(rate, Math.floor(BT_STREAM_BPS / (points + SPECTRUM_HEAD + HEADER + 2)));
    return [rate, points];
  }

  // The client's PTT keep-alive (§6.3): PTT on at once, again every 250 ms while held,
  // PTT off on release. tick() is driven from a worker in the page, by hand in tests.
  class PttKeepAlive {
    constructor(send) { this.send = send; this.held = false; this.lastMs = 0; this.sent = 0; }
    press(nowMs) { if (this.held) return false; this.held = true; this.lastMs = nowMs; this.sent++; this.send(1); return true; }
    tick(nowMs) {
      if (!this.held || nowMs - this.lastMs < PTT_REPEAT_MS) return false;
      this.lastMs = nowMs; this.sent++; this.send(1); return true;
    }
    release() { if (!this.held) return false; this.held = false; this.send(0); return true; }
    drop() { this.held = false; } // the radio unkeyed: stop repeating, send nothing
  }

  function toHex(b) { return Array.from(b, x => x.toString(16).padStart(2, '0')).join(''); }
  function fromHex(s) { const out = new Uint8Array(s.length / 2); for (let i = 0; i < out.length; i++) out[i] = parseInt(s.substr(i * 2, 2), 16); return out; }

  // A menu item's id on the link is the fork's menu number, which moves as entries are added, so a page finds an
  // item by its label. The radio sends MENU_ITEMs while its send buffer has room, then MENU_END with where to go on
  // (the item count when all were read), so menuRead asks again from there until a page brings nothing new; it
  // rejects as a request does. menuItems: one read per session, shared, [] when it fails.
  async function menuRead(s) {
    const all = [];
    let first = 0;
    for (let page = 0; page <= 0xFFFF; page++) {   // next rises every page and is a u16: the cap is never reached
      const g = await s.request(0x80, { first, count: 0xFFFF - first || 1 }, [0x82], 0x81);
      const items = (g && g.items) || [], next = g && g.end ? g.end.next : first;
      all.push(...items);
      if (!items.length || !(next > first)) break;
      first = next;
    }
    return all;
  }
  function menuItems(s) {
    if (!s.menuRead) s.menuRead = menuRead(s).catch(() => []);
    return s.menuRead;
  }
  // app-noise: the settings rows the app's pages read and set, each [id, label, was]: the id (0x4000 + the row's store id, or
  // 0x1000 + n for one with none) and label of firmware/settings/settings.c, and what UHSDR's menu called it on a radio
  // from before the table. A page finds its row by the id; the words are the last way. web/test/rows.test.js holds each
  // against the radio's own table, so a renamed or renumbered row can't pass.
  const ROWS = {
    dsp_mode: [0x1000 + 66, 'DSP mode'], nb: [0x1000 + 65, 'NB', 'DSP NB'], nb_level: [0x4000 + 76, 'NB level', 'RX NB Setting'],
    nb_time: [0x4000 + 565, 'NB time', 'DSP NB Time'], nr_strength: [0x4000 + 161, 'NR strength', 'DSP NR Strength'],
    nr_type: [0x4000 + 563, 'NR type', 'DSP NR Type'], lms_gain: [0x4000 + 564, 'LMS gain', 'DSP LMS Gain'],
    notch_hz: [0x4000 + 356, 'Notch frequency', 'DSP Notch Freq'], notch_width: [0x4000 + 648, 'Notch width', 'DSP Notch Width'],
    olivia_pair: [0x4000 + 667, 'Olivia pair'], olivia_centre: [0x4000 + 668, 'Olivia centre'], tx_timer: [0x4000 + 437, 'TX timer', 'TOT-TIMER'],
    tuner_on: [0x4000 + 566, 'Antenna tuner', 'TUNER'], tuner_accept: [0x4000 + 568, 'Tuner accepts SWR', 'VSWR-TUNER'],
    wefax_lpm: [0x4000 + 660, 'WeFax lines/min', 'WEFAX LPM'], wefax_ioc: [0x4000 + 661, 'WeFax IOC'],
    ft8_station: [0x4000 + 525, 'Station call, grid', 'FT8 station'], mode: [MODE_ROW, 'Mode'],
  };
  // UHSDR's menu entry DECODER, on a radio from before the Mode row picked the decoder; the table has no such row
  const OLD_DECODER = 'DECODER';
  const byWords = (items, label) => items.find(m => m.kind !== 0 && String(m.label || '').trim().toLowerCase() === label.toLowerCase()) || null;
  function rowOf(items, key) {
    const [id, label, was] = ROWS[key];
    return items.find(m => m.kind !== 0 && m.item === id) || byWords(items, label) || (was ? byWords(items, was) : null);
  }
  // { name: menu item } for a page's names, { name: key of ROWS }; one this radio lacks is left out
  function rowsOf(items, names) {
    const out = {};
    for (const k in names) { const i = rowOf(items, names[k]); if (i) out[k] = i; }
    return out;
  }
  const rowLabels = names => Object.fromEntries(Object.entries(names).map(([k, key]) => [k, ROWS[key][1]]));
  async function rowItem(s, key) { const i = rowOf(await menuItems(s), key); return i ? i.item : null; }
  async function oldDecoder(s) { const i = byWords(await menuItems(s), OLD_DECODER); return i ? i.item : null; }

  const api = { SweepOp: Sweep, menuRead, menuItems, ROWS, OLD_DECODER, rowOf, rowsOf, rowLabels, rowItem, oldDecoder, SYNC0, SYNC1, HEADER, PAYLOAD_MAX, CLIENT_MIN, NAME_MAX, IDLE_MS, PTT_REPEAT_MS, PTT_TIMEOUT_MS,
    helloText, SRC_POINTS, POINTS_MIN, RATE_MAX, MODE_MAX, VERSION, PONG_COUNTS, T, NAMES, Err, Stream, Link, Access, Cap, Cap2, By, MODES, MODE_ROW, RADIO_MODES,
    ACCESS_REASONS, PTT_REASONS, txCheckText, FT8_TEXT_MAX, FT8_DAY_MS, FT8_LAST, FT8_MODES, FT8_OLIVIA, FT8_CLOCKS, FT8_KINDS, FT8_STATION_MAX, Ft8Send, FT8_RUNS, FT8_STEPS, FT8_STOPS,
    JS8_SUBS, JS8_MODES, JS8_TABLES, JS8_FRAME_MAX, JS8_CALL_MAX, JS8_GRID_MAX, JS8_TEXT_MAX, JS8_OFFSET_MAX, JS8_NO_CMD, Js8Flag, JS8_ROW_LOST, Js8Table,
    Dec, DecKind, DEC_DSC_FIELDS, DEC_DSC_INFO, DEC_HELL_ROWS, decodeCheck, CAP_PACKET, PACKET_MIN, PACKET_MAX, packetCheck, TX_CHECKS, TX_CHECKS_MORE, txStateRows, ERRORS, WHY_CAT_KEYED, CAT_KEYED_TEXT, CAT_PTT_OFFS, RADIO_TYPES, OprotoError, crc16, encodePayload, decodePayload, frame,
    Vfo, VFO_OFFSET_MAX, encode, needsControl, Decoder, reducePoints, streamClamp, PttKeepAlive, toHex, fromHex,
    CHAN_MODE_MAX, CHAN_NAME_MAX, CHAN_STEP_MAX, POWER_STEP_MAX, POWER_STEP_STOCK, WATTS_MAX_DW, POWER_BY, WATT_FIGURES, wattFigure, wattsText, STATE_ABOUT, powerTyped, powerLow, wattsView, powerStepRed, powerWhy, stepLowest, stepStock, STEP_TOP_OLD, stepTop, CHAN_MODES, CF_SKIP, CF_TX_OFF, DCS_INVERT, TONES, DCS, TAGS, TAG_OF, chanTags, chanParse,
    bitmap, bitsOf, LABEL_MAX, MENU_KINDS, MF, SF, KeyAction, KEYS, TS, SCALE_DBM,
    UPD_BASE, UPD_END, UPD_FLAG_STOCK, UPD_FLAG_ERASE, UPD_STOCK_END, UPD_ALIGN, UPD_CHUNK_MIN, UPD_CHUNK_MAX, UPD_READ_MAX, UPD_STATES, UPD_REASONS, UPD_ACKS, crc32 };
  root.Oproto = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
