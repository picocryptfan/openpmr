/* A demo radio in the page: it answers the open protocol as docs/protocol.md says, with made-up
 * signals, so the web app runs with no radio. Every number here is invented for the demo. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T, Err = O.Err;
  const DEMO_SSTV = [[320, 256], [320, 256], [320, 240], [640, 496]];   // width, rows of Martin M1, Scottie S1, Robot 36, PD120
  const TONES = (root.OprotoMem || require('./memories.js')).TONES;
  const Cw = root.OprotoCw || require('./cw.js');
  const Keys = root.Keys || require('./keys.js');
  // Made up for the demo: 100 memories and 12-character names (as the PMR-171's record holds).
  const DEMO_MEMS = 100, DEMO_NAME_MAX = 12, TONES_ALL = O.TONES;
  // Made up for the demo: every tag but raw, one range, four power levels.
  const DEMO_INFO = { count: DEMO_MEMS, name_len: DEMO_NAME_MAX, raw_len: 0,
    fields: Object.keys(O.TAGS).map(Number).filter(t => t !== 0x7F && t !== O.TAG_OF.power_step && t !== O.TAG_OF.watts_dw).reduce((a, t) => (a | (1 << t)) >>> 0, 0),
    tones: O.bitmap([...Array(55).keys()], 7), dcs: O.bitmap([...Array(104).keys()], 13),
    ranges: [[100000, 470000000]], power_dw: [10, 50, 100, 200] };
  const DEMO_SEED = [[146520000, 146520000, 5, 0, 'Simplex', 0], [147060000, 147660000, 5, 1000, 'Demo rptr', 0],
    [14074000, 14074000, 7, 0, 'FT8 20m', 0], [7030000, 7030000, 2, 0, 'CW 40m', 0], [446000000, 446000000, 5, 0, 'UHF call', 2]];

  // Made up for the demo: the ranges the demo's "PA and filters" cover. TX outside them is refused.
  const DEMO_TX_RANGES = [[1800000, 54000000], [144000000, 148000000], [420000000, 450000000]];
  const SPAN_HZ = 48000, FLOOR_X10 = -1400, STEP_X10 = 5;

  function gridOf(lat, lon) {   // the 8-character Maidenhead locator
    let a = lon + 180, b = lat + 90, out = '';
    out += String.fromCharCode(65 + Math.floor(a / 20), 65 + Math.floor(b / 10)); a %= 20; b %= 10;
    out += Math.floor(a / 2) + '' + Math.floor(b); a %= 2; b %= 1;
    out += String.fromCharCode(97 + Math.floor(a * 12), 97 + Math.floor(b * 24)); a = (a * 12) % 1; b = (b * 24) % 1;
    return out + Math.floor(a * 10) + Math.floor(b * 10);
  }

  function rng(seed) { // small deterministic generator, so tests see the same noise
    let s = seed >>> 0 || 1;
    return () => { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
  }

  // The demo's made-up menu: [id, parent, kind, flags, label, value, min or list, max, unit]. Kinds as docs/protocol.md:
  // 0 group, 1 list, 2 number, 3 on/off, 4 info, 5 action. Flags: 1 shown now, 2 TX-related, 4 needs a restart.
  const ON = 1, TXR = 3, RS = 5;
  // First the settings table as the radio lists it (settings-link): every group and row of firmware/settings/settings.c,
  // from web/settings-table.js (made by tools/settings-table.js, app-settings-rows), with the demo's own values below;
  // then UHSDR's tree under "UHSDR menu", as an older radio sent it after its table's groups (apps-fix-2).
  const U = 0xD00E, R = k => 0x4000 + k;
  const TABLE = root.OprotoSettingsTable || require('./settings-table.js');
  // The demo's values for some table rows; any other row starts at 0 inside its range, a text row empty.
  const DEMO_VALUES = new Map([[R(497), 5], [R(309), 5], [R(426), 3], [O.MODE_ROW, 7], [R(4), 3], [R(525), 'X1DEMO FN00'],
    [R(513), 9690], [R(514), 8], [R(686), 'CQ CQ DE {CALL} {CALL} K'], ...[0, 1, 2, 3].map(n => [R(678 + n), 1])]);
  const tableMenu = () => TABLE.groups.map(([item, label]) => ({ item, parent: 0, kind: 0, flags: ON, label, help: '', value: 0, list: null, info: null, min: 0, max: 0, unit: '' }))
    .concat(TABLE.rows.map(([item, parent, kind, flags, label, lo, hi, step, mul, unit, zero, choices, help, rev]) => {
      const v = DEMO_VALUES.has(item) ? DEMO_VALUES.get(item) : kind === 6 ? '' : Math.max(lo, Math.min(hi, 0));
      return { item, parent, kind, flags, label, help, value: v, list: kind === 1 ? choices : null, info: kind === 4 ? 'demo' : null,
        min: kind === 6 ? 0 : lo, max: hi, step, mul, unit, zero, rev: !!rev, hioff: TABLE.hioff.includes(item), tenths: TABLE.tenths.includes(item) };
    }))
    .sort((x, y) => (x.parent || x.item) - (y.parent || y.item) || (x.parent ? 1 : 0) - (y.parent ? 1 : 0));   // each group before its rows
  // app-strip: the Mode row (O.MODE_ROW) and STATE's mode follow each other; a stand-in, not measured on the radio:
  // each row's STATE mode (the digital modes on DIG-U, APRS on FM), and each STATE mode's row (DIG-L and DIG-U are DIGI)
  const DEMO_ROW_STATE = [0, 1, 2, 4, 5, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 5, 7, 7];
  const DEMO_STATE_ROW = [0, 1, 2, 2, 3, 4, 11, 11];
  const DEMO_MENU = [
    [U, 0, 0, ON, 'UHSDR menu'],
    [1, U, 0, ON, 'Receive'], [2, U, 0, ON, 'Transmit'], [3, U, 0, ON, 'CW'], [4, U, 0, ON, 'Display'], [5, U, 0, ON, 'System'],
    [10, 1, 1, ON, 'AGC', 2, ['off', 'slow', 'medium', 'fast']], [11, 1, 2, ON, 'RF gain', 50, 0, 100, '%'],
    [12, 1, 3, ON, 'Noise blanker', 0], [13, 1, 2, ON, 'Noise reduction level', 5, 0, 15],
    [14, 1, 1, ON, 'FM squelch', 2, ['open', '1', '2', '3', '4', '5']], [15, 1, 3, 0, 'AM sync detector', 0],
    [16, 1, 2, ON, 'RX IQ balance', 0, -50, 50], [272, 1, 1, ON, 'DECODER', 0, ['off', 'NavTex', 'DSC HF', 'DSC VHF', 'Hell', 'APRS', 'SSTV', 'WeFax']],
    [20, 2, 2, TXR, 'TX audio gain', -12, -20, 10, ' dB'], [21, 2, 2, TXR, 'Mic gain', 15, 0, 31],
    [22, 2, 3, TXR, 'TX lock', 0], [23, 2, 3, TXR, 'Region lock', 0], [24, 2, 2, TXR, 'Tune power', 20, 5, 100, '%'],
    [25, 2, 1, TXR, 'VOX', 0, ['off', 'low', 'high']],
    [30, 3, 2, ON, 'Keyer speed', 20, 5, 50, ' WPM'], [31, 3, 1, ON, 'Keyer mode', 1, ['iambic A', 'iambic B', 'straight key']],
    [32, 3, 2, ON, 'Sidetone pitch', 700, 300, 1000, ' Hz'], [33, 3, 2, ON, 'Sidetone volume', 8, 0, 20],
    [34, 3, 3, TXR, 'Break-in', 1],
    [40, 4, 2, ON, 'Backlight', 7, 1, 10], [41, 4, 1, ON, 'Waterfall colours', 0, ['blue', 'grey', 'heat']],
    [42, 4, 3, ON, 'S-meter in dBm', 1], [43, 4, 2, ON, 'Spectrum speed', 10, 1, 30, ' a second'],
    [50, 5, 4, ON, 'Firmware', 'demo 1.1'], [51, 5, 1, RS, 'USB mode', 0, ['serial and audio', 'serial only']],
    [52, 5, 5, ON, 'Save settings now'], [53, 5, 2, RS, 'Bluetooth name number', 1, 0, 99], [54, 5, 4, ON, 'Battery', '12.1 V'],
    [7, U, 0, ON, 'Crypt and hop'], [140, 7, 3, ON, 'Crypt', 0], [141, 7, 2, ON, 'Crypt key', 1, 1, 4], [142, 7, 3, ON, 'Hop', 0],
    [143, 7, 1, ON, 'Hop rate', 5, ['1', '2', '4', '5', '8', '10', '20', '25', '40', '50']],
    [6, U, 0, ON, 'DSP'], [120, 6, 1, ON, 'DSP Mode', 0, ['OFF', 'NR', 'NOTCH', 'NR+NOTCH', 'MAN NOTCH', 'TONE']], [121, 6, 3, ON, 'DSP NB', 0],
    [122, 6, 1, ON, 'DSP NR Type', 0, ['SPECTRAL', 'LMS']], [123, 6, 2, ON, 'DSP Notch Freq', 800, 200, 5000, ' Hz'],
    [124, 6, 2, ON, 'DSP Notch Width', 80, 10, 600, ' Hz'], [125, 6, 2, ON, 'DSP LMS Gain', 50, 1, 1000], [126, 6, 2, ON, 'DSP NB Time', 0, 0, 1000, ' ms'],
  ];
  const DEMO_KEYS = new Set(Object.values(O.KEYS));

  class DemoRadio {
    // MENU_READ's list: with the table (bit 29) all of it; without, UHSDR's tree alone at the top, as an older radio
    menuList() {
      if (this.caps & O.Cap.SETTAB) return this.menu;
      return this.menu.filter(m => !(m.item > 0xD000 && m.item <= U) && !(m.parent > 0xD000 && m.parent < U)).map(m => m.parent === U ? Object.assign({}, m, { parent: 0 }) : m);
    }
    constructor(opts) {
      opts = opts || {};
      this.model = opts.model === undefined ? 6 : opts.model;   // the PMR-171's link model id (pmr171_rfpath_glue.h)
      this.variant = opts.variant || 0;
      this.link = opts.link === undefined ? O.Link.USB : opts.link;
      this.caps = O.Cap.STATE | O.Cap.VFO | O.Cap.SCAN | O.Cap.METERS | O.Cap.PTT | O.Cap.SPECTRUM | O.Cap.MEMORIES | O.Cap.TEXT | O.Cap.TEXT_SEND | O.Cap.CHANNELS
        | O.Cap.SETTINGS | O.Cap.SETTAB | O.Cap.KEYS | O.Cap.TEXT_STATE | O.Cap.FT8 | O.Cap.FT8_TX | O.Cap.PACKET | O.Cap.JS8 | O.Cap.NOISE | O.Cap.SAT | O.Cap.SSTV | O.Cap.WEFAX | O.Cap.CRYPT | O.Cap.HOP | O.Cap.GPS | (opts && opts.rxOnly ? 0 : O.Cap.JS8_TX);
      this.keySlots = [null, null, null, null]; // each { net, id }: the net name and the key id only, never a master
      this.rxOnly = !!opts.rxOnly; // a receive-only image: FT8_SEND gets ERROR 14
      this.caps2 = opts.caps2 !== undefined ? opts.caps2 : this.rxOnly ? 0 : O.Cap2.WSPR | O.Cap2.SWEEP;   // HELLO_ACK's second word
      this.demo = true;   // made-up data: the pages mark it so
      this.sweep = { run: 0, end: 0, flags: 0, id: 0, done: 0, total: 0, lo_hz: 0, hi_hz: 0, watts: 0, text: '' }; this.sweepAt = 0;
      this.wspr = { every: 0, hours: 2, stop: 0, dw: 10, last_dw: 0, last_swr: 0, tone: 0, air_hz: 0, sent: 0 }; this.wsprPlan = null; this.wsprSent = ''; this.wsprAt = 0;
      this.station = { call: '', grid: '' }; this.txPlan = null; this.decAt = 0; this.decN = 0;
      this.ft8tx = { run: 0, step: 0, stop: 0, parity: 0, hz: 1500, wd_s: 0, text: '' }; this.txSent = '';
      this.menu = tableMenu().concat(DEMO_MENU.map(([item, parent, kind, flags, label, value, a, b, unit, help]) => ({ item, parent, kind, flags, label, help: help || '',
        value: value === undefined ? 0 : value, list: Array.isArray(a) ? a : null, info: typeof value === 'string' ? value : null,
        min: Array.isArray(a) ? 0 : kind === 3 ? 0 : a || 0, max: Array.isArray(a) ? a.length - 1 : kind === 3 ? 1 : b || 0, unit: unit || '' })));
      this.keysDone = []; this.tsAt = 0;
    this.cwWpm = 20; this.cwEff = 0; // the demo's keyer speed: the page sets it from its own settings
    this.mems = [];
    for (let i = 0; i < DEMO_MEMS; i++) this.mems.push({ index: i, flags: 0, rx_hz: 0, tx_hz: 0, mode: 0, tone_dhz: 0, name: '' });
    this.ext = this.mems.map(() => ({}));
    DEMO_SEED.forEach(([rx_hz, tx_hz, mode, tone_dhz, name, skip], i) => { this.mems[i] = { index: i, flags: 1 | skip, rx_hz, tx_hz, mode, tone_dhz, name }; });
      this.state = { rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0x20, filter_hz: 3000, power_dw: 50 };
      this.other = { rx_hz: 7074000, mode: 7 };   // the VFO not in use
      this.out = null;
      this.random = rng(opts.seed || 171);
      this.onAsk = null; // the page shows the demo's "operator" prompt
      this.js8 = { mode: 0, offset_ms: 0, last: null, heard: {}, inbox: [], auto: 0 };
      this.js8tx = { run: 0, frame: 0, frames: 0, stop: 0, flags: 0, hz: 0, wd_s: 0, text: '' }; this.js8Plan = null; this.js8Op = 0; // JS8 sending // JS8 receive: JS8_CTL's mode and offset, the tables
      this.ft8 = { mode: 0, clock: 0, base: 0, last: null }; // FT8 or FT4 decoding: its slot clock is now + base
      this.reset();
    }
    // A channel as CHAN: MEM's fields and the ones only the channel messages carry (kept by the demo alone).
    chan(i) {
      const m = this.mems[i], e = this.ext[i] || {};
      if (!(m.flags & 1)) return { index: i, rx_hz: 0 };
      const c = { index: i, rx_hz: m.rx_hz, tx_hz: m.tx_hz, mode: e.mode !== undefined ? e.mode : m.mode, rx_tone: e.rx_tone || 0, tx_tone: m.tone_dhz,
        rx_dcs: e.rx_dcs || 0, tx_dcs: e.tx_dcs || 0, power: e.power || 0, step_hz: e.step_hz || 12500, offset_hz: m.tx_hz - m.rx_hz,
        flags: (m.flags & 2 ? O.CF_SKIP : 0) | ((e.flags || 0) & O.CF_TX_OFF) };
      if (c.mode === 9) for (const k of ['dmr_own', 'dmr_call', 'dmr_type', 'dmr_cc', 'dmr_slot']) c[k] = e[k] || (k === 'dmr_slot' ? 1 : 0);
      else c.name = m.name;
      return c;
    }
    reset() {
      this.dec = new O.Decoder();
      this.hello = false; this.access = O.Access.LISTEN; this.clientName = ''; this.acceptNext = false;
      this.scan = { state: 0, kind: 0, stop: 0, flags: 0, mem: 0xFFFF, hz: 0 }; this.scanDir = 1; this.scanFrom = this.scanAt = 0;
      this.streams = {}; this.frameNo = 0; this.pushSeq = 0; this.keyed = false; this.lastPtt = 0;
      this.cwq = ''; this.cwNext = 0;
      this.js8Linked = false; if (this.js8) this.js8.last = null; // JS8 pushes start once a link sent FT8_CTL, JS8_CTL or JS8_TABLE
      this.ft8Linked = false; if (this.ft8) this.ft8.last = null; // FT8_LIST goes to a link once it sent FT8_CTL or FT8_CLOCK
      this.state.flags &= ~1;
      this.sstv = null;
      this.wsprEnd(11);   // what a client started ends when it leaves
      this.sweepEnd(2, 'Sweep stopped');
    }
    connect(send) { this.reset(); this.out = send; }
    disconnect() { this.unkey(null); this.reset(); this.out = null; } // the link dropped: unkey at once

    reply(type, seq, fields) { if (this.out) this.out(O.encode(type, seq, fields)); }
    push(type, fields) { this.pushSeq = (this.pushSeq + 1) & 0xFF; this.reply(type, this.pushSeq, fields); }
    error(code, type, seq, detail) { this.reply(T.ERROR, seq, { code, about_type: type, about_seq: seq, detail: detail || 0 }); }

    receive(bytes, now) { for (const fr of this.dec.feed(bytes, now)) this.handle(fr, now); }

    handle(fr, now) {
      const { type, seq } = fr;
      if (type === T.ERROR) return; // nobody answers an ERROR with an ERROR
      if (O.RADIO_TYPES.has(type)) return this.error(Err.WRONG_SIDE, type, seq);
      if (!this.hello && type !== T.HELLO && type !== T.PING && type !== T.BYE) return this.error(Err.HELLO_FIRST, type, seq);
      let f;
      try { f = O.decodePayload(type, fr.payload); } catch (e) { return this.error(e.code || Err.BAD_LENGTH, type, seq); }
      if (O.needsControl(type, f) && this.access !== O.Access.CONTROL) {
        if (type === T.PTT) return this.reply(T.PTT_STATE, seq, { on: 0, reason: 2, txcheck: 0 });
        return this.error(Err.LISTEN_ONLY, type, seq);
      }
      switch (type) {
        case T.HELLO: {
          const ack = { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX,
            model: this.model, variant: this.variant, caps: this.caps, access: O.Access.LISTEN };
          if (this.caps2) Object.assign(ack, { release: '', caps2: this.caps2 });
          this.reply(T.HELLO_ACK, seq, ack);
          if (f.major !== O.VERSION.major) { this.hello = false; return this.error(Err.VERSION, type, seq); }
          this.hello = true; this.access = O.Access.LISTEN; this.clientName = f.name; this.frameNo = 0;
          this.push(T.NOISE_STATE, this.noiseState());
          this.push(T.SCAN_STATE, this.scan);
          this.pushCrypt();
          if (this.caps & O.Cap.JS8_TX) this.push(T.JS8_TX, this.js8TxState()); // as the radio does after HELLO
          if (this.caps2 & O.Cap2.WSPR) this.push(T.WSPR_STATE, this.wsprState(now));
          if (this.caps2 & O.Cap2.SWEEP) this.push(T.SWEEP, this.sweepState());
          return;
        }
        case T.KEY_LIST: case T.KEY_SET: case T.KEY_CLEAR: return this.keyMessage(type, f, seq);
        case T.SAT_LIST: case T.SAT_SET: case T.SAT_CLEAR: {   // made-up slots: the name and catalogue number only
          this.sats = this.sats || [];
          const p = f.raw || new Uint8Array(0);
          if (type === T.SAT_SET) {
            const nl = p[1];
            if (p.length !== 2 + nl + 138 || p[0] >= 16 || !nl || nl > 24) return this.error(Err.BAD_VALUE, type, seq);
            this.sats[p[0]] = { name: new TextDecoder().decode(p.subarray(2, 2 + nl)), cat: Number(String.fromCharCode(...p.subarray(4 + nl, 9 + nl))) || 0, epoch_s: 1796256000 };
          }
          if (type === T.SAT_CLEAR) { if (f.slot === 0xFF) this.sats = []; else delete this.sats[f.slot]; }
          const parts = [16];
          for (let i = 0; i < 16; i++) {
            const s = this.sats[i], nm = s ? new TextEncoder().encode(s.name) : [], c = s ? s.cat : 0, e = s ? s.epoch_s : 0;
            parts.push(s ? 1 : 0, c & 255, (c >> 8) & 255, (c >> 16) & 255, c >>> 24, e & 255, (e >> 8) & 255, (e >> 16) & 255, e >>> 24, nm.length, ...nm);
          }
          return this.reply(T.SAT_LIST, seq, { raw: Uint8Array.from(parts) });
        }
        case T.SAT_CTL: {   // a made-up SAT_STATE: the satellite closing, high in the south-east
          const now = 1796256000, on = f.action === 1;
          this.satNow = { state: on ? 1 : 0, slot: f.slot, time_src: on ? 2 : 0, pos_src: on ? (f.pos ? 2 : 1) : 0,
            az_x10: on ? 1350 : 0, el_x10: on ? 382 : 0, rate_mms: on ? -3200000 : 0, rx_hz: on ? 4672 : 0, tx_hz: on ? -1558 : 0,
            down_hz: f.down_hz, up_hz: f.up_hz, rise_s: on ? now - 240 : 0, peak_s: on ? now + 60 : 0, set_s: on ? now + 360 : 0, peak_el: on ? 41 : 0 };
          return this.reply(T.SAT_STATE, seq, this.satNow);
        }
        case T.SSTV_SEND: {   // a made-up send: a row on air each 20 ms, and a made-up picture back as SSTV_ROW
          if (f.action && !(this.caps & O.Cap.JS8_TX)) return this.error(Err.RX_ONLY, type, seq);
          if (!f.action) { if (this.sstv && this.sstv.state < 3) this.sstv.state = 4; }
          else this.sstv = { state: 1, mode: f.mode, row: 0, late: 0, have: new Set(), pic: ((this.sstv && this.sstv.pic) || 0) + 1, next: 0 };
          return this.reply(T.SSTV_TX, seq, this.sstvTx());
        }
        case T.SSTV_PUT: {
          const s = this.sstv, w = DEMO_SSTV[f.mode][0];
          if (!s || s.state > 2) return this.error(Err.TX_REFUSED, type, seq);
          if (f.mode !== s.mode) return this.error(Err.BAD_VALUE, type, seq);
          if (f.row >= s.row && f.row < s.row + 8 && f.x0 + (f.px.length >> 1) >= w) s.have.add(f.row);
          return;
        }
        case T.BYE: this.unkey(null); this.reset(); return;
        case T.PING: return this.reply(T.PONG, seq, { token: f.token });
        case T.CONTROL:
          if (f.want) {
            if (this.access === O.Access.CONTROL) return this.reply(T.ACCESS, seq, { access: 2, reason: 0 });
            if (this.acceptNext) { this.acceptNext = false; this.access = O.Access.CONTROL; return this.reply(T.ACCESS, seq, { access: 2, reason: 1 }); }   // the page's opening ask (app-mode-demo-2)
            this.access = O.Access.WAITING;
            this.reply(T.ACCESS, seq, { access: 1, reason: 0 });
            if (this.onAsk) this.onAsk(this.clientName);
          } else {
            this.unkey(5); this.cwq = ''; this.wsprEnd(11); this.sweepEnd(2, 'Sweep stopped'); // control ended: the text queue goes too (§6.4)
            this.access = O.Access.LISTEN;
            this.reply(T.ACCESS, seq, { access: 0, reason: 5 });
          }
          return;
        case T.STATE_GET: return this.reply(T.STATE, seq, this.state);
        case T.SCAN_CTL: {   // a made-up scan over 40 kHz, 1 kHz each quarter second
          const c = this.scan;
          if (f.action && (this.keyed || this.cwSending())) return this.error(Err.BUSY, type, seq);
          if (f.action === 1 && c.state) return this.error(Err.BUSY, type, seq);
          if (f.action === 1) { this.scan = { state: 1, kind: f.kind === 2 ? 1 : 0, stop: 0, flags: 0, mem: 0xFFFF, hz: this.state.rx_hz }; this.scanFrom = this.state.rx_hz; this.scanAt = now; }
          if (f.action) this.scanDir = f.dir ? -1 : 1;
          else if (c.state) Object.assign(c, { state: 0, stop: 1 });
          return this.reply(T.SCAN_STATE, seq, this.scan);
        }
        case T.VFO_CTL: {   // A/B, A=B and split; the demo's STATE has no RIT or XIT, so those are refused
          const s = this.state, b = !!(s.flags & 4), o = this.other;
          if (this.keyed || this.cwSending()) return this.error(Err.BUSY, type, seq);
          if (f.action >= 5) return this.error(Err.NOT_STORED, type, seq);
          if (f.action === 0 || (f.action === 1 && b) || (f.action === 2 && !b)) {
            this.other = { rx_hz: s.rx_hz, mode: s.mode };
            s.rx_hz = o.rx_hz; s.mode = o.mode; s.flags ^= 4;
            const row = this.menu.find(x => x.item === O.MODE_ROW);
            if (row) row.value = DEMO_STATE_ROW[s.mode];
          } else if (f.action === 3) this.other = { rx_hz: s.rx_hz, mode: s.mode };
          else if (f.action === 4) s.flags = f.value ? s.flags | 2 : s.flags & ~2;
          s.tx_hz = s.flags & 2 ? this.other.rx_hz : s.rx_hz;
          return this.reply(T.STATE, seq, s);
        }
        case T.STATE_SET: {
          if (this.wsprPlan && this.wsprPlan.run === 3) return this.error(Err.BUSY, type, seq);   // no stop: the beacon goes on
          const s = this.state, clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
          if (f.rx_hz !== undefined) s.rx_hz = clamp(f.rx_hz, 100000, 470000000);
          if (f.tx_hz !== undefined) s.tx_hz = clamp(f.tx_hz, 100000, 470000000);
          else if (f.rx_hz !== undefined && !(s.flags & 2)) s.tx_hz = s.rx_hz;
          if (f.mode !== undefined && f.mode !== s.mode) {   // app-strip: the Mode row follows; a digital row stays on DIG-L or DIG-U
            s.mode = f.mode;
            const row = this.menu.find(x => x.item === O.MODE_ROW);
            if (row && !(s.mode >= 6 && DEMO_ROW_STATE[row.value] === 7)) row.value = DEMO_STATE_ROW[s.mode];
          }
          if (f.filter_hz !== undefined) s.filter_hz = clamp(f.filter_hz, 50, 12500);
          if (f.power_dw !== undefined) s.power_dw = clamp(f.power_dw, 1, 200);
          return this.reply(T.STATE, seq, s);
        }
        case T.SUBSCRIBE: {
          let [rate, points] = O.streamClamp(this.link, f.stream, f.rate, f.points);
          if (f.stream === O.Stream.GPS) rate = Math.min(rate, 1); // once a second at most; rate 0 asks for one fix and stops
          else if (f.stream > O.Stream.TEXT) rate = 0; // the demo has no audio; its decoder text echoes what it sends
          this.streams[f.stream] = { rate, points, next: now, sent: null };
          this.reply(T.SUBSCRIBED, seq, { stream: f.stream, rate, points });
          if (f.stream === O.Stream.GPS && !rate) this.push(T.GPS, this.gpsFix(Date.now()));
          return;
        }
        case T.PTT:
          this.wsprEnd(f.on ? 3 : 10);   // PTT ends a beacon, and so does any program's PTT off
          this.sweepEnd(2, 'Sweep stopped');
          if (!f.on) { this.unkey(null); return this.reply(T.PTT_STATE, seq, { on: 0, reason: 0, txcheck: 0 }); }
          this.lastPtt = now;
          if (this.keyed) return; // a repeat: no answer
          if (!DEMO_TX_RANGES.some(([lo, hi]) => this.state.tx_hz >= lo && this.state.tx_hz <= hi)) {
            return this.reply(T.PTT_STATE, seq, { on: 0, reason: 1, txcheck: 1 });
          }
          this.keyed = true; this.state.flags |= 1;
          return this.reply(T.PTT_STATE, seq, { on: 1, reason: 0, txcheck: 0 });
        case T.MEM_GET:
          if (f.index >= DEMO_MEMS) return this.error(Err.BAD_VALUE, type, seq);
          return this.reply(T.MEM, seq, this.mems[f.index]);
        case T.MEM_SET: { // checked as the firmware's MEM mapping does: refused whole, or stored
          const ok = hz => hz >= 100000 && hz <= 470000000;
          if (f.index >= DEMO_MEMS || (f.flags & ~3)) return this.error(Err.BAD_VALUE, type, seq);
          if (!(f.flags & 1)) { this.mems[f.index] = { index: f.index, flags: 0, rx_hz: 0, tx_hz: 0, mode: this.mems[f.index].mode, tone_dhz: 0, name: '' }; }
          else {
            if (!ok(f.rx_hz) || !ok(f.tx_hz) || (f.tone_dhz && !TONES.includes(f.tone_dhz)) || f.name.length > DEMO_NAME_MAX
              || /[^\x20-\x7e]/.test(f.name)) return this.error(Err.BAD_VALUE, type, seq);
            this.mems[f.index] = { index: f.index, flags: f.flags, rx_hz: f.rx_hz, tx_hz: f.tx_hz, mode: f.mode, tone_dhz: f.tone_dhz, name: f.name };
          }
          return this.reply(T.MEM, seq, this.mems[f.index]);
        }
        case T.CHAN_INFO_GET:
          return this.reply(T.CHAN_INFO, seq, DEMO_INFO);
        case T.CHAN_READ: {
          if (f.first >= DEMO_MEMS) return this.error(Err.BAD_VALUE, type, seq);
          const end = Math.min(DEMO_MEMS, f.first + f.count);
          for (let i = f.first; i < end; i++) this.reply(T.CHAN, seq, this.chan(i));
          return this.reply(T.CHAN_END, seq, { next: end });
        }
        case T.CHAN_SET: { // checked as the firmware's mapping does: refused whole, or stored
          if (f.index >= DEMO_MEMS) return this.error(Err.BAD_VALUE, type, seq);
          const m = this.mems[f.index], ext = this.ext[f.index];
          if (f.rx_hz === 0) { this.mems[f.index] = { index: f.index, flags: 0, rx_hz: 0, tx_hz: 0, mode: m.mode, tone_dhz: 0, name: '' }; this.ext[f.index] = {}; return this.reply(T.CHAN, seq, this.chan(f.index)); }
          const c = Object.assign({ rx_hz: m.rx_hz, mode: m.mode, name: m.name, tx_tone: m.tone_dhz, flags: m.flags & 2 ? O.CF_SKIP : 0 }, ext);
          for (const k in f) if (k !== 'index' && k !== 'extra' && k !== 'raw') c[k] = f[k];
          const ok = hz => hz >= 100000 && hz <= 470000000, dmr = c.mode === 9;
          const tx = f.tx_hz !== undefined ? f.tx_hz : f.offset_hz !== undefined ? c.rx_hz + f.offset_hz : (m.flags & 1) ? m.tx_hz : c.rx_hz;
          const dcsOk = v => !v || O.DCS.includes(v & 0x1FF);
          if (!ok(c.rx_hz) || !ok(tx) || (f.tx_hz !== undefined && f.offset_hz !== undefined && f.tx_hz !== c.rx_hz + f.offset_hz)
            || [c.rx_tone, c.tx_tone].some(t => t && !TONES_ALL.includes(t)) || !dcsOk(c.rx_dcs) || !dcsOk(c.tx_dcs)
            || (c.power || 0) >= DEMO_INFO.power_dw.length || (c.name || '').length > DEMO_NAME_MAX || (dmr && f.name)
            || (!dmr && ['dmr_own', 'dmr_call', 'dmr_type', 'dmr_cc', 'dmr_slot'].some(k => f[k] !== undefined))) return this.error(Err.BAD_VALUE, type, seq);
          this.mems[f.index] = { index: f.index, flags: 1 | (c.flags & O.CF_SKIP ? 2 : 0), rx_hz: c.rx_hz, tx_hz: tx, mode: c.mode > 7 ? 5 : c.mode,
            tone_dhz: c.tx_tone || 0, name: dmr ? '' : c.name || '' };
          const e = {};
          for (const k of ['mode', 'rx_tone', 'rx_dcs', 'tx_dcs', 'power', 'step_hz', 'flags', 'dmr_own', 'dmr_call', 'dmr_type', 'dmr_cc', 'dmr_slot']) if (c[k] !== undefined) e[k] = c[k];
          this.ext[f.index] = e;
          return this.reply(T.CHAN, seq, this.chan(f.index));
        }
        case T.TEXT_SEND: // the demo has only the CW keyer
          if (f.target !== 1) return this.error(Err.BAD_VALUE, type, seq);
          if (f.flags & O.TS.CLEAR) this.cwq = '';
          this.cwq += f.text;
          return this.reply(T.TEXT_STATE, seq, this.textState());
        case T.TEXT_STATE_GET:
          if (f.target !== 1) return this.error(Err.BAD_VALUE, type, seq);
          return this.reply(T.TEXT_STATE, seq, this.textState());
        case T.MENU_READ: {
          const menu = this.menuList(), end = Math.min(menu.length, f.first + f.count);
          for (let i = f.first; i < end; i++) { const m = menu[i]; this.reply(T.MENU_ITEM, seq, { item: m.item, parent: m.parent, kind: m.kind, flags: m.flags, label: m.label }); }
          return this.reply(T.MENU_END, seq, { next: Math.max(end, Math.min(f.first, menu.length)) });
        }
        case T.SET_DESC: {   // as the radio's st_desc: from 0 the unit and help, cut so the first choice fits, then the choices that fit
          const m = this.menuList().find(x => x.item === f.item);
          if (!m) return this.error(Err.BAD_VALUE, type, seq);
          const enc = s => Array.from(new TextEncoder().encode(s)), list = m.list || [], out = [];
          let left = (this.descRoom || O.PAYLOAD_MAX) - 10;
          if (f.from === 0) {
            const u = enc(m.unit), keep = list.length ? 1 + enc(list[0]).length : 0, h = enc(m.help).slice(0, Math.max(0, left - 2 - u.length - keep));
            out.push(u.length, ...u, h.length, ...h);
            left -= 2 + u.length + h.length;
          }
          for (let i = f.from; i < list.length; i++) { const n = enc(list[i]); if (1 + n.length > left) break; out.push(n.length, ...n); left -= 1 + n.length; }
          return this.reply(T.SET_DESC_R, seq, { item: m.item, from: f.from, count: list.length, step: m.step || 1, raw: new Uint8Array(out) });
        }
        case T.SET_TEXT: {   // as the radio: ERROR 3 for an id that isn't a text row or a text longer than it holds (max)
          const m = this.menu.find(x => x.item === f.item);
          if (!m || m.kind !== 6 || f.text.length > m.max) return this.error(Err.BAD_VALUE, type, seq);
          if ((m.flags & 2) && (this.keyed || this.cwSending())) return this.error(Err.BUSY, type, seq);
          m.value = f.text;
          return this.reply(T.SETTING, seq, this.setting(m, 0));
        }
        case T.SET_GET: case T.SET_STEP: case T.SET_VALUE: {
          const m = this.menu.find(x => x.item === f.item);
          if (!m || m.kind === 0 || (type !== T.SET_GET && m.kind === 4)) return this.error(Err.BAD_VALUE, type, seq);
          if (type !== T.SET_GET && (m.flags & 2) && (this.keyed || this.cwSending())) return this.error(Err.BUSY, type, seq);
          if (type === T.SET_VALUE) {
            const table = m.parent > 0xD000 && m.parent < U, v = table ? Math.max(m.min, Math.min(m.max, f.value)) : f.value; // a table row clamps, as the radio
            if (!(m.kind >= 1 && m.kind <= 3) || v < m.min || v > m.max) return this.error(Err.BAD_VALUE, type, seq);
            m.value = v;
          } else if (type === T.SET_STEP && m.kind !== 5) m.value = Math.max(m.min, Math.min(m.max, m.value + (m.rev ? -f.steps : f.steps)));   // a reversed row: up as shown // stops at the end, as the encoder does
          if (m.item === 0x1000 + 62 || m.item === 0x1000 + 59) {   // preamp-row: B keeps RF gain at 48 or less, as the radio
            const row = n => this.menu.find(x => x.item === 0x1000 + n);
            if (row(62).value === 1) row(59).value = Math.min(48, row(59).value);
          }
          if (m.item === 30) this.cwWpm = m.value;
          if (m.item === O.MODE_ROW && type !== T.SET_GET && DEMO_ROW_STATE[m.value] !== undefined) {   // app-strip: STATE follows the row
            const want = DEMO_ROW_STATE[m.value], s = this.state;
            if (!(want === 7 && s.mode === 6) && s.mode !== want) { s.mode = want; this.push(T.STATE, s); }
          }
          if (m.item >= 140 && m.item <= 143 && type !== T.SET_GET) this.pushCrypt();
          this.reply(T.SETTING, seq, this.setting(m, 0));
          if (m.item >= 120 && m.item <= 124 && type !== T.SET_GET) this.push(T.NOISE_STATE, this.noiseState());
          if (m.item === 272 && type !== T.SET_GET && m.value === 7) this.wefaxDemo();   // decoder WeFax: a made-up chart   // as the radio: a change pushes it
          return;
        }
        case T.KEY: {
          if (!DEMO_KEYS.has(f.key) || (f.action === 3) !== (f.key === O.KEYS.ENCODER)) return this.error(Err.BAD_VALUE, type, seq);
          this.keysDone.push([f.key, f.action]);
          if (f.action === 3) this.tune(f.steps * 100);
          if (f.key === O.KEYS.MODE && f.action === 0) { this.state.mode = (this.state.mode + 1) % 8; this.stateChanged(); }
          return this.reply(T.KEY_DONE, seq, { key: f.key, action: f.action });
        }
        case T.FT8_CTL:
          if (f.mode !== this.ft8.mode) this.ft8.last = null;
          this.ft8.mode = f.mode; this.ft8Linked = true; this.js8.mode = 0; this.js8Linked = true; // FT8_CTL turns JS8 off
          return this.reply(T.FT8_STATE, seq, this.ft8State(now));
        case T.FT8_STATION: return this.ft8Station(f, seq);
        case T.WSPR_CTL: return this.wsprCtl(f, seq, now);
        case T.SWEEP: return this.sweepMsg(f, seq, now);
        case T.FT8_SEND: return this.ft8Send(f, seq, now);
        case T.FT8_CLOCK:
          this.ft8.base = f.utc_ms - Math.floor(now); this.ft8.clock = 2; this.ft8.last = null; this.ft8Linked = true;
          return this.reply(T.FT8_STATE, seq, this.ft8State(now));
        case T.JS8_CTL: // 1-4 turn FT8 and FT4 off; FT8_STATE follows, as for any mode change
          if (f.mode !== this.js8.mode || f.offset_ms !== this.js8.offset_ms) this.js8.last = null;
          this.js8.mode = f.mode; this.js8.offset_ms = f.offset_ms; this.js8Linked = true;
          if (f.mode) this.ft8.mode = 0;
          this.reply(T.JS8_CTL, seq, { mode: f.mode, offset_ms: f.offset_ms });
          return this.push(T.FT8_STATE, this.ft8State(now));
        case T.JS8_TABLE: return this.js8Table(f, seq, now);
        case T.JS8_SEND: return this.js8Send(f, seq, now);
        default: return this.error(Err.UNKNOWN_TYPE, type, seq); // log, audio: not in the demo
      }
    }

    // FT8 sending (cap bit 14): the station as stored, and a made-up QSO a step a slot, with callsigns no country issues.
    ft8Station(f, seq) {
      const [call, grid] = (f.station || '').trim().split(/\s+/);
      if (f.station && !(/^[A-Z0-9/]{3,11}$/.test(call) && /[0-9]/.test(call) && /^[A-R]{2}[0-9]{2}$/.test(grid || ''))) return this.error(Err.BAD_VALUE, T.FT8_STATION, seq);
      this.station = f.station ? { call, grid } : { call: '', grid: '' };
      return this.reply(T.FT8_STATION, seq, { station: f.station ? call + ' ' + grid : '' });
    }
    ft8Send(f, seq, now) {
      const tx = this.ft8tx, me = this.station.call, grid = this.station.grid;
      if (f.action === O.Ft8Send.STOP) {
        if (this.txPlan) Object.assign(tx, { run: 0, step: 9, stop: 1, wd_s: 0 });
        this.txPlan = null;
        return this.reply(T.FT8_TX, seq, this.txState());
      }
      if (this.rxOnly) return this.error(Err.RX_ONLY, T.FT8_SEND, seq);
      if (!this.ft8.mode || !(this.state.mode === 1 || this.state.mode === 7)) return this.error(Err.TX_REFUSED, T.FT8_SEND, seq);
      if (!me || !(f.hz >= 200 && f.hz <= 2900)) return this.error(Err.BAD_VALUE, T.FT8_SEND, seq);
      const w = f.text.trim().split(/\s+/), them = w[0] === 'CQ' ? (w.length > 3 ? w[2] : w[1]) : w[1];
      let plan;
      if (f.action === O.Ft8Send.CQ) plan = [[1, 'CQ ' + me + ' ' + grid], [3, 'X7DEMO ' + me + ' -07'], [5, 'X7DEMO ' + me + ' RR73']];
      else if (f.action === O.Ft8Send.ANSWER) {
        if (!them) return this.error(Err.BAD_VALUE, T.FT8_SEND, seq);
        plan = [[2, them + ' ' + me + ' ' + grid], [4, them + ' ' + me + ' R-12'], [6, them + ' ' + me + ' 73']];
      } else {
        if (!f.text || !/^[A-Z0-9/+\-. ?]+$/.test(f.text)) return this.error(Err.BAD_VALUE, T.FT8_SEND, seq); // as ft8_lib: no free text
        plan = [[0, f.text]];
      }
      this.txPlan = { plan, i: 0, slot: Math.floor(this.ft8Utc(now) / (this.ft8.mode === 2 ? 7500 : 15000)), wdEnd: now + 6 * 60000 }; // from the next slot
      Object.assign(tx, { run: 1, step: plan[0][0], stop: 0, parity: f.parity, hz: f.hz, wd_s: 360, text: '' });
      return this.reply(T.FT8_TX, seq, this.txState());
    }
    txState() { return Object.assign({}, this.ft8tx); }
    ft8TxTick(now) {
      const p = this.txPlan, tx = this.ft8tx;
      if (!p || !this.out) return;
      tx.wd_s = Math.max(0, Math.ceil((p.wdEnd - now) / 1000));
      const slot = Math.floor(this.ft8Utc(now) / (this.ft8.mode === 2 ? 7500 : 15000));
      if (!this.ft8.mode || tx.wd_s === 0) { this.txPlan = null; Object.assign(tx, { run: 0, step: 9, stop: this.ft8.mode ? 6 : 9 }); }
      else if (slot !== p.slot) {
        p.slot = slot;
        if (tx.run === 3 && p.i >= p.plan.length) { this.txPlan = null; Object.assign(tx, { run: 0, step: 7, stop: 8 }); }
        else if (slot % 2 === tx.parity && p.i < p.plan.length) { const [step, text] = p.plan[p.i++]; Object.assign(tx, { run: 3, step, text }); }
        else if (tx.run === 3) { tx.run = 1; tx.step = p.plan[p.i][0]; }
      }
      const key = JSON.stringify([tx.run, tx.step, tx.stop, tx.text, Math.ceil(tx.wd_s / 60)]);
      if (key !== this.txSent) { this.txSent = key; this.push(T.FT8_TX, this.txState()); }
    }
    // The SWR sweep (SWEEP): 25 made-up points over the band the dial is on, one each 90 ms, the refusals in the radio's words
    sweepState() { return Object.assign({ op: O.SweepOp.STATE }, this.sweep); }
    sweepRow(i) {
      const s = this.sweep, x = (i - 13) / 7;
      return [s.lo_hz + Math.floor((s.hi_hz - s.lo_hz) * i / (s.total - 1)), Math.round(118 + 90 * x * x)];
    }
    sweepEnd(end, text) { if (this.sweep.run === 1) { Object.assign(this.sweep, { run: 2, end, text }); this.push(T.SWEEP, this.sweepState()); } }
    sweepMsg(f, seq, now) {
      const s = this.sweep, no = (text, code, detail) => {
        this.push(T.SWEEP, Object.assign(this.sweepState(), { flags: s.flags | 8, text }));
        return this.error(code, T.SWEEP, seq, detail);
      };
      if (!(this.caps2 & O.Cap2.SWEEP)) return this.error(Err.UNKNOWN_TYPE, T.SWEEP, seq);
      if (f.op > O.SweepOp.ASK) return this.error(Err.BAD_VALUE, T.SWEEP, seq);
      if (f.op === O.SweepOp.START && s.run !== 1) {
        if (this.keyed) return no('The radio is transmitting', Err.BUSY, 1);
        const b = [[1800000, 2000000], [3500000, 4000000], [7000000, 7300000], [10100000, 10150000], [14000000, 14350000], [18068000, 18168000],
          [21000000, 21450000], [24890000, 24990000], [28000000, 29700000]].find(x => this.state.rx_hz >= x[0] && this.state.rx_hz <= x[1]);
        if (!b) return no('No sweep here: tune to a band first', Err.TX_REFUSED, 0);
        Object.assign(s, { run: 1, end: 0, flags: 1, id: s.id + 1 & 255, done: 0, total: 25, lo_hz: b[0] + 1563, hi_hz: b[1] - 1563, watts: 5, text: '' });
        this.sweepAt = now;
      }
      if (f.op === O.SweepOp.STOP) this.sweepEnd(2, 'Sweep stopped');
      this.reply(T.SWEEP, seq, this.sweepState());
      if (f.op === O.SweepOp.ASK && s.done) this.push(T.SWEEP, { op: O.SweepOp.POINTS, id: s.id, first: 0, points: Array.from({ length: s.done }, (_, i) => this.sweepRow(i)) });
    }
    sweepTick(now) {
      const s = this.sweep;
      if (s.run !== 1) return;
      while (s.done < s.total && now - this.sweepAt >= 90 * (s.done + 1)) {
        this.push(T.SWEEP, { op: O.SweepOp.POINTS, id: s.id, first: s.done, points: [this.sweepRow(s.done)] });
        s.done++;
      }
      if (s.done === s.total) this.sweepEnd(1, 'Sweep done');
    }
    // The radio's WSPR beacons (WSPR_CTL, WSPR_STATE): its own slots of 2 minutes, a beacon of 1 min 51 s, the refusals in
    // the radio's own words (pmr171_wspr_glue.c not_now, txrefuse.c). Its meter readings are made up; nothing is on the air.
    wsprNo() {
      const W = globalThis.OprotoWspr || require('./wspr.js'), row = i => (this.menu.find(x => x.item === i) || {}).value;
      if (row(O.MODE_ROW) !== W.ROW) return 'Needs USB or LSB';
      if (!this.ft8.clock) return 'Clock not set: GPS or the app sets it';
      if (!this.station.call) return 'No call sign or grid: see FT8 station';
      if (!W.DIALS.some(d => Math.abs(this.state.tx_hz - d[1]) <= 200)) return 'Outside the WSPR windows';
      return row(0x4000 + 169) ? 'TX lock is on' : '';
    }
    wsprState(now) {
      const w = this.wspr, p = this.wsprPlan, no = this.wsprNo(), left = t => Math.max(0, Math.ceil((t - now) / 1000));
      return { run: p ? p.run : 0, flags: (p && p.one ? 1 : 0) | (p ? 2 : 0) | (no ? 4 : 0), every: p && !p.one ? w.every : 0, hours: w.hours, stop: w.stop, dw: w.dw,
        gives_dw: w.dw, last_dw: w.last_dw, last_swr: w.last_swr, tone: w.tone, air_hz: w.air_hz, sent: w.sent,
        next_s: p ? left(p.run === 3 ? p.until : p.at) : 0xFFFF, end_s: p && !p.one ? left(p.end) : 0xFFFFFFFF, text: no };
    }
    wsprEnd(stop) { if (!this.wsprPlan) return; this.wsprPlan = null; this.wspr.stop = stop; }   // wsprTick tells the page
    wsprCtl(f, seq, now) {
      const w = this.wspr;
      if (!(this.caps2 & O.Cap2.WSPR)) return this.error(Err.RX_ONLY, T.WSPR_CTL, seq);
      if (!f.action) { this.wsprEnd(10); return this.reply(T.WSPR_STATE, seq, this.wsprState(now)); }
      Object.assign(w, { hours: f.hours, dw: f.dw, tone: f.tone }, f.action === 1 ? { every: f.every } : {});
      if (this.wsprNo()) { this.push(T.WSPR_STATE, this.wsprState(now)); return this.error(Err.TX_REFUSED, T.WSPR_CTL, seq); }
      if (!this.wsprPlan) {
        w.stop = 0;
        this.wsprPlan = { run: 1, one: f.action === 2, at: now + 120000 - this.ft8Utc(now) % 120000 + 1000, end: now + f.hours * 3600000, until: 0, hz: this.state.tx_hz };
      }
      return this.reply(T.WSPR_STATE, seq, this.wsprState(now));
    }
    wsprTick(now) {
      const w = this.wspr, p = this.wsprPlan;
      if (p && p.run === 1 && !p.one && now >= p.end) this.wsprEnd(12);
      else if (p && this.state.tx_hz !== p.hz) this.wsprEnd(5);
      else if (p && this.wsprNo()) this.wsprEnd(6);
      else if (p && p.run === 1 && now >= p.at) { p.run = 3; p.until = p.at + 111000; w.air_hz = w.tone || 1503; }
      else if (p && p.run === 3 && now >= p.until) {
        Object.assign(w, { sent: w.sent + 1, last_dw: w.dw, last_swr: 130 });
        if (p.one) this.wsprEnd(1); else Object.assign(p, { run: 1, at: p.at + w.every * 120000 });
      }
      if (!this.out || !this.hello || !(this.caps2 & O.Cap2.WSPR)) return;
      const s = this.wsprState(now), key = JSON.stringify([s.run, s.flags, s.stop, s.dw, s.every, s.hours, s.sent, s.text]);
      if (key === this.wsprSent && !(s.run && now - this.wsprAt >= 10000)) return;
      this.wsprSent = key; this.wsprAt = now; this.push(T.WSPR_STATE, s);
    }
    // DECODER (menu number 272 here, found by label) on: a made-up NavTex message, DSC call, Hell columns or APRS packet every 20 s.
    decTick(now) {
      const m = this.menu.find(x => x.item === 272);
      if (!m.value || !this.hello || !this.out) { this.decAt = now + 3000; return; }
      if (now < this.decAt) return;
      this.decAt = now + 20000; this.decN = (this.decN + 1) % 100;
      const bytes = t => Array.from(t, c => c.charCodeAt(0)), raw = a => Uint8Array.from(a);
      const dec = (decoder, kind, r) => this.push(T.DECODE, { decoder, kind, raw: raw(r) });
      if (m.value === 5) { // a made-up station (X1 is no country's prefix), plain and compressed positions in turn
        const D = globalThis.OprotoDecoders || require('./decoders.js');
        const info = this.decN % 2 ? '=/5L!!<*e7>7P[Demo radio, made-up station ' + this.decN : '!4438.93N/06334.52W-Demo radio, made-up station ' + this.decN;
        this.push(T.PACKET, { port: 0, flags: 0, raw: D.ax25Ui('APZ171', 'X1DEMO-9', ['WIDE1-1', 'WIDE2-1'], info) });
        return;
      }
      if (m.value === 1) {
        const text = 'DEMO RADIO NAVTEX ' + this.decN + '. MADE-UP TEST MESSAGE, NOT A REAL WARNING. NNNN';
        dec(1, 1, [0x58, 0x5A, this.decN]); // X, Z: a station and subject that read as made up
        for (let i = 0; i < text.length; i += 40) dec(1, 0, bytes(text.slice(i, i + 40)));
        dec(1, 2, [1, text.length & 0xFF, text.length >> 8, 0, 0]);
      } else if (m.value === 2 || m.value === 3) {
        const line = 'ROUTINE 1111111110 TO ALL', pad = (t, n) => bytes(t).concat(new Array(n - t.length).fill(0));
        dec(2, 3, [line.length].concat(bytes(line), [116, 100, 126, 126, 127, 0, 0, m.value === 3 ? 1 : 0],
          pad('', 10), pad('1111111110', 10), pad('0441106330', 10), pad('1200', 4), [0]));
      } else {
        const cols = [];
        for (let c = 0; c < 16; c++) for (let r = 0; r < 14; r++) cols.push((c >> 2) % 2 && r > 2 && r < 11 ? 255 : 0);
        dec(3, 4, [this.decN * 16 & 0xFF, 0, 0, 0].concat(cols));
      }
    }
    // FT8 and FT4: the slot clock counts from 0 at power-on until a link sets it, as the radio's own count does.
    ft8Utc(now) { const d = 86400000; return ((Math.floor(now) + this.ft8.base) % d + d) % d; }
    ft8State(now) { return { mode: this.js8.mode ? this.js8.mode + 2 : this.ft8.mode, clock: this.ft8.clock, utc_ms: this.ft8Utc(now), slice_cycles: 0 }; }
    // JS8 receive: at each slot's end, one made-up message: its frames (JS8_LIST, 12 characters each) and the message
    // joined (JS8_MSG). Callsigns with an X and a digit, as no country issues; one in four is to the station saved, if any.
    js8Tick(now) {
      const j = this.js8;
      if (!j.mode || !this.js8Linked || !this.out) return;
      const sub = j.mode - 1, ms = [15000, 10000, 6000, 30000][sub], slot = Math.floor(((this.ft8Utc(now) + j.offset_ms) % 86400000 + 86400000) % 86400000 / ms);
      if (j.last === null) j.last = slot;
      if (slot === j.last) return;
      const done = j.last, m = this.js8Msg(sub, done), whole = m.from + ': ' + m.to + ' ' + m.text, dt_cs = -20 + Math.floor(this.random() * 40);
      j.last = slot;
      const chunks = whole.match(/.{1,12}/g);
      this.push(T.JS8_LIST, { slot: done, sub, flags: O.FT8_LAST, lines: chunks.map((text, i) =>
        ({ snr: m.snr, dt_cs, hz: m.hz, bits: (i === 0 ? 1 : 0) | (i === chunks.length - 1 ? 2 : 0), text })) });
      this.push(T.JS8_MSG, m);
      if (j.auto && !this.js8Plan && this.station.call && m.to === this.station.call && now - this.js8Op < 6 * 60000)
        this.js8Start(m.from + ' SNR ' + (m.snr < 0 ? '' : '+') + m.snr, this.js8tx.hz || 1500, O.JS8_TX_AUTO || 1, now); // an automatic reply
      if (done % 4 === 2) {   // the radio hears every speed at once: now and then one of the next speed's, in its own slot
        const s2 = (sub + 1) % 4, at = Math.floor(((this.ft8Utc(now) + j.offset_ms) % 86400000 + 86400000) % 86400000 / [15000, 10000, 6000, 30000][s2]);
        const o = { sub: s2, slot: Math.max(0, at - 1), flags: 0, snr: -11, hz: 2150, cmd: O.JS8_NO_CMD, num: 0, from: 'X7SPED', to: '', grid: '', text: 'ON ' + O.JS8_SUBS[s2].toUpperCase() };
        this.push(T.JS8_LIST, { slot: o.slot, sub: s2, flags: O.FT8_LAST, lines: [{ snr: o.snr, dt_cs: 2, hz: o.hz, bits: 3, text: (o.from + ': ' + o.text).slice(0, 12) }] });
        this.push(T.JS8_MSG, o);
      }
      j.heard[m.from] = { snr: m.snr, hz: m.hz, t: now, grid: m.grid || (j.heard[m.from] || {}).grid || '', hb: !!(m.flags & O.Js8Flag.HEARTBEAT) };
      if (m.to === this.station.call) { j.inbox.unshift({ call: m.from, text: m.text, snr: m.snr, hz: m.hz, t: now }); j.inbox.length = Math.min(j.inbox.length, 20); }
    }
    js8Msg(sub, slot) {
      const r = this.random, pick = a => a[Math.floor(r() * a.length)], kind = Math.floor(r() * 4), me = this.station.call;
      const calls = ['X1DEMO', 'X2TEST', 'X3FAKE', 'X4DEMO', 'X5TEST', 'X6FAKE'], grid = pick(['FN74', 'EM12', 'JO22', 'QF56']), from = pick(calls);
      const m = kind === 0 ? { flags: O.Js8Flag.HEARTBEAT, to: '@HB', text: 'HEARTBEAT ' + grid, grid }
        : kind === 1 ? { flags: O.Js8Flag.CQ, to: '@ALLCALL', text: 'CQ CQ CQ ' + grid, grid }
        : { flags: 0, to: kind === 3 && me ? me : pick(calls.filter(c => c !== from)), grid: '',
          text: pick(['HELLO', 'SNR -12', 'HOW COPY?', 'QTH IS MADE UP', 'TNX FOR THE CHAT 73']) };
      return Object.assign({ sub, slot, snr: -24 + Math.floor(r() * 35), hz: 300 + Math.floor(r() * 240) * 10, cmd: O.JS8_NO_CMD, num: 0, from }, m);
    }
    // JS8 sending: JS8_SEND as the radio takes it (a receive-only image refuses all of it, a stop too), a frame a
    // slot from the next one, JS8_TX pushed as it changes; the watchdog 6 min from the operator's last JS8_SEND
    js8Send(f, seq, now) {
      const tx = this.js8tx, me = this.station.call, grid = this.station.grid, state = () => this.js8TxState();
      if (this.rxOnly) return this.error(Err.RX_ONLY, T.JS8_SEND, seq);
      if (f.action === 0) {
        if (this.js8Plan) Object.assign(tx, { run: 0, stop: 1, wd_s: 0 });
        this.js8Plan = null;
        return this.reply(T.JS8_TX, seq, state());
      }
      this.js8Op = now;
      if (f.action === 4) { this.js8.auto = f.value; return this.reply(T.JS8_TX, seq, state()); }
      if (!this.js8.mode || !(this.state.mode === 1 || this.state.mode === 7)) return this.error(Err.TX_REFUSED, T.JS8_SEND, seq);
      if (!me || !(f.value >= 200 && f.value <= 2900) || (f.action === 1 && !f.text)) return this.error(Err.BAD_VALUE, T.JS8_SEND, seq);
      this.js8Start(f.action === 1 ? f.text : f.action === 2 ? '@HB HEARTBEAT ' + grid : 'CQ CQ CQ ' + grid, f.value, 0, now);
      return this.reply(T.JS8_TX, seq, state());
    }
    // JS8_TX as sent: flags 0x01 an automatic reply, bits 1-7 the automatic reply bits held (js8-auto-bit)
    js8TxState() { return Object.assign({}, this.js8tx, { flags: (this.js8tx.flags & 1) | ((this.js8.auto & 0x7F) << 1) }); }
    js8Start(text, hz, flags, now) {
      this.js8Plan = { slot: this.js8Slot(now), wdEnd: this.js8Op + 6 * 60000 };
      Object.assign(this.js8tx, { run: 1, frame: 1, frames: Math.max(1, Math.ceil(text.length / 10)), stop: 0, flags, hz, wd_s: 360, text });
    }
    js8Slot(now) { return Math.floor((this.ft8Utc(now) + this.js8.offset_ms) / [15000, 10000, 6000, 30000][Math.max(0, this.js8.mode - 1)]); }
    js8TxTick(now) {
      const p = this.js8Plan, tx = this.js8tx;
      if (!p || !this.out) return;
      tx.wd_s = Math.max(0, Math.ceil((p.wdEnd - now) / 1000));
      const slot = this.js8Slot(now);
      if (!this.js8.mode || tx.wd_s === 0) { this.js8Plan = null; Object.assign(tx, { run: 0, stop: this.js8.mode ? 6 : 9 }); }
      else if (slot !== p.slot) {
        p.slot = slot;
        if (tx.run === 3 && tx.frame >= tx.frames) { this.js8Plan = null; Object.assign(tx, { run: 0, stop: 8 }); }
        else if (tx.run === 3) tx.frame++;
        else tx.run = 3;
      }
      const key = JSON.stringify([tx.run, tx.frame, tx.stop, tx.text, Math.ceil(tx.wd_s / 60), this.js8.auto]);
      if (key !== this.js8Sent) { this.js8Sent = key; this.push(T.JS8_TX, this.js8TxState()); }
    }
    // JS8_TABLE: the table asked for, in two parts when it has more than one row, as the radio answers a long one
    js8Table(f, seq, now) {
      if (!f.ask) return this.error(Err.BAD_VALUE, T.JS8_TABLE, seq);
      this.js8Linked = true;
      const age = t => Math.max(0, Math.floor((now - t) / 1000)), row = (call, h, text) => ({ cmd: O.JS8_NO_CMD, flags: 0, snr: h.snr, hz: h.hz, age_s: age(h.t), call, text });
      const heard = Object.entries(this.js8.heard).filter(([, h]) => f.table === O.Js8Table.ACTIVITY || h.hb);
      const rows = f.table === O.Js8Table.INBOX ? this.js8.inbox.map(x => row(x.call, x, x.text)) : heard.map(([c, h]) => row(c, h, h.grid));
      if (rows.length < 2) return this.reply(T.JS8_TABLE, seq, { table: f.table, flags: O.FT8_LAST, rows });
      this.reply(T.JS8_TABLE, seq, { table: f.table, flags: 0, rows: rows.slice(0, 1) });
      this.push(T.JS8_TABLE, { table: f.table, flags: O.FT8_LAST, rows: rows.slice(1) });
    }
    // At each slot's end, a few made-up decodes for it, in two parts as a radio sends a long list.
    ft8Tick(now) {
      if (!this.ft8.mode || !this.ft8Linked || !this.out) return;
      const slot = Math.floor(this.ft8Utc(now) / (this.ft8.mode === 2 ? 7500 : 15000));
      if (this.ft8.last === null) this.ft8.last = slot;
      if (slot === this.ft8.last) return;
      const done = this.ft8.last, lines = this.ft8Lines(), cut = Math.min(2, lines.length);
      this.ft8.last = slot;
      this.push(T.FT8_LIST, { slot: done, mode: this.ft8.mode, flags: 0, lines: lines.slice(0, cut) });
      this.push(T.FT8_LIST, { slot: done, mode: this.ft8.mode, flags: O.FT8_LAST, lines: lines.slice(cut) });
    }
    // Callsigns with an X and a digit, as no country issues; grids made up too. Kinds as firmware/ft8 enum fx_kind.
    ft8Lines() {
      const r = this.random, pick = a => a[Math.floor(r() * a.length)], n = 3 + Math.floor(r() * 3), out = [];
      const calls = ['X1DEMO', 'X2TEST', 'X3FAKE', 'X4DEMO', 'X5TEST', 'X6FAKE'], grids = ['FN74', 'EM12', 'JO22', 'QF56'];
      for (let i = 0; i < n; i++) {
        const a = pick(calls), b = pick(calls.filter(c => c !== a)), rep = -24 + Math.floor(r() * 30);
        const [text, kind] = pick([['CQ ' + a + ' ' + pick(grids), 1], [a + ' ' + b + ' ' + pick(grids), 3],
          [a + ' ' + b + ' ' + (rep < 0 ? '-' : '+') + String(Math.abs(rep)).padStart(2, '0'), 4],
          [a + ' ' + b + ' R' + (rep < 0 ? '-' : '+') + String(Math.abs(rep)).padStart(2, '0'), 5], [a + ' ' + b + ' RR73', 7], [a + ' ' + b + ' 73', 8]]);
        out.push({ snr: -24 + Math.floor(r() * 35), dt_cs: -20 + Math.floor(r() * 50), hz: 300 + Math.floor(r() * 240) * 10, kind, text });
      }
      return out;
    }

    // The demo's keyer: one letter (or a whole <prosign>) at a time at cwWpm, echoed as the decoder's text.
    sendCw(now) {
      if (!this.cwq || now < this.cwNext) return;
      const m = /^<[^>]*>|^[\s\S]/.exec(this.cwq), tok = m[0];
      this.cwq = this.cwq.slice(tok.length);
      if (!this.cwq || now - this.tsAt >= 500) { this.tsAt = now; this.push(T.TEXT_STATE, this.textState()); } // when it empties, and at most twice a second
      this.cwNext = Math.max(now, this.cwNext) + Cw.duration(tok, Cw.times(this.cwWpm, this.cwEff));
      if (this.streams[O.Stream.TEXT] && this.streams[O.Stream.TEXT].rate) this.push(T.TEXT, { source: 1, flags: 0, text: tok.toUpperCase() }); // as a decoder prints it
    }
    cwSending() { return this.cwq.length > 0; }
    textState() { return { target: 1, wpm: this.cwWpm, queued: this.cwq.length, room: 512 - this.cwq.length }; }
    setting(m, pushed) {
      const text = m.kind === 6 ? m.value || m.zero || '' : m.kind === 4 ? m.info : m.kind === 5 ? 'run' : m.kind === 3 ? (m.value ? 'on' : 'off') : m.kind === 1 ? m.list[m.value - m.min] : ((m.rev ? m.max - m.value : m.value) === 0 || (m.hioff && m.value === m.max)) && m.zero ? m.zero : m.tenths ? (m.value / 10).toFixed(1) + ' W' : (m.rev ? m.max - m.value : m.value) * (m.mul || 1) + m.unit;   // as the radio's page: a list from its lo, a number times its mul
      const has = m.kind >= 1 && m.kind <= 3;
      return { item: m.item, flags: (has ? O.SF.NUMBER : 0) | pushed, value: has ? m.value : 0, min: has ? m.min : 0, max: has ? m.max : 0, text };
    }
    tune(hz) { this.state.rx_hz += hz; this.state.tx_hz += hz; this.stateChanged(); }
    stateChanged() { if (this.streams[O.Stream.STATE] && this.streams[O.Stream.STATE].rate) this.push(T.STATE, this.state); }
    // A made-up NOISE_STATE from the DSP items 120-124; the pulse count climbs while the NB is on.
    // GPS: a made-up fix on a fixed spot in the open Atlantic; the time follows the clock and the satellite count wanders 7 to 10.
    gpsFix(ms) {
      const d = new Date(ms), lat = 30.5, lon = -40.6;
      return { fix: 1, flags: 0x3F, sats: 7 + Math.floor(ms / 7000) % 4, lat_e7: Math.round(lat * 1e7), lon_e7: Math.round(lon * 1e7),
        alt_dm: 0, speed_dkmh: 0, course_dd: 0, year: d.getUTCFullYear(), month: d.getUTCMonth() + 1, day: d.getUTCDate(),
        utc_ms: ms % 86400000, grid: gridOf(lat, lon) };
    }
    // KEY_LIST, KEY_SET, KEY_CLEAR as docs/protocol.md says. A slot keeps its net name and key id (worked out from the
    // master as the radio does); the master is dropped at once. Any answer is KEY_LIST.
    keyList() {
      const parts = [4];
      for (const k of this.keySlots) {
        if (!k) { parts.push(0, 0, 0, 0); continue; }
        const net = new TextEncoder().encode(k.net);
        parts.push(1, k.id & 0xFF, k.id >> 8, net.length, ...net);
      }
      return { raw: Uint8Array.from(parts) };
    }
    keyMessage(type, f, seq) {
      const send = () => this.reply(T.KEY_LIST, seq, this.keyList());
      if (type === T.KEY_LIST) return send();
      if (this.access !== O.Access.CONTROL) return this.error(Err.LISTEN_ONLY, type, seq); // as oproto.js's needsControl says
      if (this.link !== O.Link.USB && this.link !== O.Link.BT) return this.error(Err.NOT_ON_LINK, type, seq);
      if (this.keyed) return this.error(Err.BUSY, type, seq);
      if (type === T.KEY_CLEAR) {
        if (f.slot !== Keys.KEY_ALL && !(f.slot >= 0 && f.slot < 4)) return this.error(Err.BAD_VALUE, type, seq);
        for (let i = 0; i < 4; i++) if (f.slot === Keys.KEY_ALL || f.slot === i) this.keySlots[i] = null;
        send(); this.pushCrypt(); return;
      }
      const p = f.raw || new Uint8Array(0);
      if (p.length < 2 || p.length !== 2 + p[1] + 32) return this.error(Err.BAD_LENGTH, type, seq);
      const slot = p[0], net = p.subarray(2, 2 + p[1]), master = p.slice(2 + p[1]);
      if (slot > 3 || p[1] > 12 || net.some(b => b < 0x20 || b > 0x7E)) return this.error(Err.BAD_VALUE, type, seq);
      const name = new TextDecoder().decode(net);
      Keys.keyId(master).then(id => { master.fill(0); this.keySlots[slot] = { net: name, id }; send(); this.pushCrypt(); },
        () => { master.fill(0); this.error(Err.NOT_STORED, type, seq); });
    }
    // CRYPT_STATE and HOP_STATE from what the Settings rows say (Crypt, Crypt key, Hop, Hop rate); pushed when they change.
    pushCrypt() {
      const val = i => this.menu.find(x => x.item === i).value, k = this.keySlots[val(141) - 1];
      this.push(T.CRYPT_STATE, { on: val(140), slot: val(141) - 1, id: k ? k.id : 0, last: 0, last_id: 0, last_own: 0, bad_tags: 0, replays: 0 });
      const rate = +this.menu.find(x => x.item === 143).list[val(143)];
      this.push(T.HOP_STATE, { on: val(142), rate, n: 20, time: 2, synced: 1, slot: Math.max(0, Math.floor((Date.now() - Date.UTC(2026, 0, 1)) * rate / 1000)), refused: 0 });
    }
    noiseState() {
      const v = id => this.menu.find(x => x.item === id).value;
      this.nbPulses = (this.nbPulses || 1200) + (v(121) ? 37 : 0);
      return { flags: [0, 1, 4, 5, 8, 16][v(120)] | (v(121) ? 2 : 0), nr_type: v(122), nb_pulses: this.nbPulses, notch_hz: v(123), notch_bw_hz: v(124) };
    }
    // The operator changes a setting on the radio's own menu: the radio pushes it.
    operatorSet(item, value) {
      const m = this.menu.find(x => x.item === item);
      m.value = value;
      if (this.hello) this.push(T.SETTING, this.setting(m, O.SF.PUSHED));
    }

    unkey(reason) {
      if (!this.keyed) return;
      this.keyed = false; this.state.flags &= ~1;
      if (reason !== null) this.push(T.PTT_STATE, { on: 0, reason, txcheck: 0 });
    }

    // What the demo's operator does on the radio's screen.
    operatorAccept() { if (this.access !== O.Access.WAITING) return; this.access = O.Access.CONTROL; this.push(T.ACCESS, { access: 2, reason: 1 }); }
    operatorRefuse() { if (this.access !== O.Access.WAITING) return; this.access = O.Access.LISTEN; this.push(T.ACCESS, { access: 0, reason: 2 }); }
    operatorTakeBack() { if (this.access !== O.Access.CONTROL) return; this.unkey(6); this.cwq = ''; this.wsprEnd(11); this.sweepEnd(2, 'Sweep stopped'); this.access = O.Access.LISTEN; this.push(T.ACCESS, { access: 0, reason: 6 }); }

    wefaxDemo() {   // a made-up 120-line chart at IOC 576, as the radio would stream it
      const W = (typeof window !== 'undefined' && window.PmrWefax) || require('./wefax.js');
      this.wefaxPic = ((this.wefaxPic || 0) + 1) & 255;
      this.push(T.WEFAX_STATE, { state: 2, lpm: 120, ioc: 576, offset_dhz: 0, lines: 0 });
      for (const f of W.demoLines(this.wefaxPic, 576, 120)) this.push(T.WEFAX_LINE, f);
      this.push(T.WEFAX_STATE, { state: 3, lpm: 120, ioc: 576, offset_dhz: 0, lines: 120 });
    }
    sstvTx() {
      const s = this.sstv;
      if (!s) return { state: 0, mode: 0, want: 0, row: 0, late: 0 };
      let want = s.row;
      while (want < DEMO_SSTV[s.mode][1] && want < s.row + 8 && s.have.has(want)) want++;
      return { state: s.state, mode: s.mode, want, row: s.row, late: s.late };
    }
    sstvTick(now) {   // colour bars, darker down the picture; the send's row moves on whether its row came or not
      const s = this.sstv;
      if (!s || s.state > 2 || now < s.next) return;
      const [w, rows] = DEMO_SSTV[s.mode];
      s.next = now + 20; s.state = 2;
      if (!s.have.has(s.row)) s.late++;
      const px = new Uint8Array(w * 2), k = 1 - s.row / rows / 2;
      for (let x = 0; x < w; x++) {
        const bar = Math.floor(x * 8 / w), r = bar & 4 ? 31 : 0, g = bar & 2 ? 63 : 0, b = bar & 1 ? 31 : 0;
        const c = (Math.round(r * k) << 11) | (Math.round(g * k) << 5) | Math.round(b * k);
        px[2 * x] = c & 255; px[2 * x + 1] = c >> 8;
      }
      for (let x0 = 0; x0 < w; x0 += 160) this.push(T.SSTV_ROW, { pic: s.pic, mode: s.mode, row: s.row, x0, px: px.subarray(2 * x0, 2 * Math.min(x0 + 160, w)) });
      s.have.delete(s.row);
      if (++s.row >= rows) s.state = 3;
      this.push(T.SSTV_TX, this.sstvTx());
    }
    tick(now) {
      this.sweepTick(now);
      if (this.scan.state && this.out) {
        if (this.keyed) { Object.assign(this.scan, { state: 0, stop: 2 }); this.push(T.SCAN_STATE, this.scan); }
        else if (now - this.scanAt >= 250) {
          this.scanAt = now;
          this.scan.hz = this.state.rx_hz = this.scanFrom + (this.scan.hz - this.scanFrom + 1000 * this.scanDir) % 40000;
          if (!(this.state.flags & 2)) this.state.tx_hz = this.state.rx_hz;
          this.push(T.SCAN_STATE, this.scan); this.push(T.STATE, this.state);
        }
      }
      this.sstvTick(now);
      if (this.keyed && now - this.lastPtt >= O.PTT_TIMEOUT_MS) this.unkey(3);
      this.sendCw(now);
      this.ft8Tick(now);
      this.js8Tick(now);
      this.ft8TxTick(now);
      this.js8TxTick(now);
      this.wsprTick(now);
      this.decTick(now);
      for (const id of Object.keys(this.streams)) {
        const st = this.streams[id];
        if (!st.rate || now < st.next) continue;
        st.next = Math.max(st.next + 1000 / st.rate, now - 1000 / st.rate);
        if (+id === O.Stream.SPECTRUM) this.push(T.SPECTRUM, Object.assign(this.spectrum(now, st.points), { scale: O.SCALE_DBM })); // its made-up levels are dBm
        else if (+id === O.Stream.METERS) this.push(T.METERS, this.meters(now));
        else if (+id === O.Stream.GPS) this.push(T.GPS, this.gpsFix(Date.now()));
        else if (+id === O.Stream.STATE) {
          const key = JSON.stringify(this.state);
          if (key !== st.sent) { st.sent = key; this.push(T.STATE, this.state); }
        }
      }
    }

    // 512 points across 48 kHz, a few made-up signals every 25 kHz, reduced as the radio does.
    level(hz, now) {
      const r = this.random;
      let v = 36 + r() * 10;
      const off = ((hz % 25000) + 25000) % 25000, slot = Math.floor(now / 15000);
      if (Math.abs(off - 3200) < 60) v = Math.max(v, 118 + r() * 3);                           // a CW carrier
      if (Math.abs(off - 16500) < 1300) v = Math.max(v, 70 + 18 * Math.cos((off - 16500) / 1300 * 1.5) + r() * 8); // a voice signal
      for (let k = 0; k < 5; k++) {                                                            // FT8-like tones, new each 15 s
        const at = 8100 + ((k * 487 + slot * 311) % 2400);
        if (Math.abs(off - at) < 30) v = Math.max(v, 80 + ((k * 7 + slot) % 4) * 6 + r() * 4);
      }
      return Math.min(255, Math.round(v));
    }
    spectrum(now, points) {
      const src = new Uint8Array(O.SRC_POINTS), lo = this.state.rx_hz - SPAN_HZ / 2;
      for (let i = 0; i < O.SRC_POINTS; i++) src[i] = this.level(lo + (i + 0.5) * SPAN_HZ / O.SRC_POINTS, now);
      const f = { frame: this.frameNo, centre_hz: this.state.rx_hz, span_hz: SPAN_HZ, floor_dbm_x10: FLOOR_X10,
        step_x10: STEP_X10, points: O.reducePoints(src, points) };
      this.frameNo = (this.frameNo + 1) & 0xFFFF;
      this.lastCentre = src[O.SRC_POINTS / 2];
      return f;
    }
    meters(now) {
      const sig = this.lastCentre || this.level(this.state.rx_hz, now);
      return { signal_dbm_x10: FLOOR_X10 + sig * STEP_X10, fwd_dw: this.keyed ? this.state.power_dw : 0,
        swr_x100: this.keyed ? 130 : 0, battery_mv: 12100 - Math.round(this.random() * 40),
        pa_temp_x10: this.keyed ? 340 : 285 };
    }
  }

  // The demo behind the same interface as SerialTransport. Replies arrive a moment later, as on a link.
  class DemoTransport {
    constructor(opts) {
      opts = opts || {};
      this.radio = opts.radio || new DemoRadio();
      this.now = opts.now || (() => (typeof performance !== 'undefined' ? performance.now() : Date.now()));
      this.auto = opts.auto !== false;
      this.label = 'demo radio';
    }
    async open() {
      this.radio.connect(b => queueMicrotask(() => { if (this.onData) this.onData(b); }));
      if (this.auto) this.timer = setInterval(() => this.radio.tick(this.now()), 10);
    }
    write(bytes) { this.radio.receive(bytes, this.now()); }
    async close() { clearInterval(this.timer); this.radio.disconnect(); }
    pull() { clearInterval(this.timer); this.radio.disconnect(); if (this.onClose) this.onClose('lost'); } // a pulled cable
  }

  const api = { DemoRadio, DemoTransport, DEMO_TX_RANGES };
  root.OprotoDemo = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
