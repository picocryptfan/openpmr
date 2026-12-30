/* NavTex, DSC and Feld Hell over the open protocol (DECODE 0x94 in docs/protocol.md): the DECODER setting (found by label,
 * through SET_GET and SET_VALUE) and the records a page lists. Receive only. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T, K = O.DecKind;
  // The decoder as the page counts it: 0 off, 1 NavTex, 2 DSC HF, 3 DSC VHF, 4 Hell, 5 APRS, 6 SSTV, 7 WeFax. The radio's mode picks it
  // (the settings row Mode, oproto.js RADIO_MODES): its one DSC, 15, is 2 here. An older radio had an entry of its own, DECODER.
  const MODE_DECODER = { 14: 1, 15: 2, 16: 4, 17: 5, 18: 6, 19: 7 };
  const DECODERS = ['Off', 'NavTex', 'DSC HF', 'DSC VHF', 'Hell', 'APRS', 'SSTV', 'WeFax']; // the setting's values, by number
  const KEEP = 100, HELL_KEEP = 1600, TEXT_KEEP = 4000;
  // ITU-R M.493 format and category symbols, the common ones
  const DSC_FORMATS = { 102: 'geographic area', 112: 'distress', 114: 'group', 116: 'all ships', 120: 'individual', 123: 'individual, automatic' };
  const DSC_CATEGORIES = { 100: 'routine', 108: 'safety', 110: 'urgency', 112: 'distress' };

  const latin1 = b => String.fromCharCode.apply(null, Array.from(b));
  const digits = b => latin1(b).replace(/\0+$/, '');

  // read it, set it (each answered by SETTING)
  async function decoderItem(s) {
    const old = await O.oldDecoder(s), item = old == null ? await O.rowItem(s, 'mode') : old;
    if (item == null) throw new Error('no decoder setting on this radio');
    s.decoderItem = item; s.decoderByMode = old == null;
    return item;
  }
  // A SETTING of that item as the decoder: { value, text } with value counted as above
  function decoderOf(s, f) {
    if (!s.decoderByMode) return f;
    const value = MODE_DECODER[f.value] || 0;
    return Object.assign({}, f, { value, text: value ? f.text : 'off' });
  }
  async function getDecoder(s) { const item = await decoderItem(s); return decoderOf(s, await s.request(T.SET_GET, { item }, [T.SETTING])); }
  // By the mode, a decoder is turned off by picking another mode: there is no value for off.
  async function setDecoder(s, value) {
    const item = await decoderItem(s);
    if (s.decoderByMode) {
      const row = Object.keys(MODE_DECODER).find(k => MODE_DECODER[k] === (value === 3 ? 2 : value));
      if (row === undefined) throw new Error('To turn the decoder off, pick another mode.');
      value = Number(row);
    }
    return decoderOf(s, await s.request(T.SET_VALUE, { item, value }, [T.SETTING]));
  }

  // one DECODE's rest by kind (decodePayload has checked its length)
  function parse(f) {
    const r = f.raw, out = { decoder: f.decoder, kind: f.kind };
    if (f.kind === K.TEXT) out.text = latin1(r);
    else if (f.kind === K.MSG_START) { out.b1 = String.fromCharCode(r[0]); out.b2 = String.fromCharCode(r[1]); out.number = r[2] > 127 ? r[2] - 256 : r[2]; }
    else if (f.kind === K.MSG_END) { out.complete = r[0]; out.chars = r[1] | (r[2] << 8); out.lost = r[3] | (r[4] << 8); }
    else if (f.kind === K.DSC_CALL) {
      const n = r[0], a = 1 + n;
      out.line = latin1(r.subarray(1, a));
      ['format', 'category', 'tc1', 'tc2', 'eos', 'nature', 'next', 'vhf'].forEach((k, i) => { out[k] = r[a + i]; });
      out.to = digits(r.subarray(a + 8, a + 18)); out.from = digits(r.subarray(a + 18, a + 28));
      out.pos = digits(r.subarray(a + 28, a + 38)); out.utc = digits(r.subarray(a + 38, a + 42));
      out.info = Array.from(r.subarray(a + 43, a + 43 + r[a + 42]));
    } else if (f.kind === K.HELL_COLS) {
      out.first = (r[0] | (r[1] << 8) | (r[2] << 16) | (r[3] << 24)) >>> 0;
      out.cols = [];
      for (let i = 4; i < r.length; i += O.DEC_HELL_ROWS) out.cols.push(Array.from(r.subarray(i, i + O.DEC_HELL_ROWS)));
    }
    return out;
  }

  // a DSC position: quadrant digit, latitude dd mm, longitude ddd mm (10 digits); else as given
  function position(p) {
    if (!/^[0-3][0-9]{9}$/.test(p)) return p || '';
    const q = +p[0];
    return p.slice(1, 3) + '°' + p.slice(3, 5) + "'" + (q >= 2 ? 'S' : 'N') + ' ' + p.slice(5, 8) + '°' + p.slice(8, 10) + "'" + (q % 2 ? 'W' : 'E');
  }
  // a DSC call's fields for a page: [label, value] pairs
  function dscFields(c) {
    return [['Format', (DSC_FORMATS[c.format] || '') + ' (' + c.format + ')'], ['Category', (DSC_CATEGORIES[c.category] || '') + ' (' + c.category + ')'],
      ['From', c.from || '-'], ['To', c.to || '-'], ['Position', position(c.pos) || '-'],
      ['Time', /^[0-9]{4}$/.test(c.utc) ? c.utc.slice(0, 2) + ':' + c.utc.slice(2) + ' UTC' : (c.utc || '-')], ['Band', c.vhf ? 'VHF' : 'HF']];
  }
  function navtexHeader(m) { return m.b1 + m.b2 + (m.number < 0 ? '**' : String(m.number).padStart(2, '0')); }

  // The records, newest first: NavTex messages (header, text, characters lost), DSC calls, DSC text, and the Hell line.
  // PACKET (0x98): an AX.25 frame's addresses, path and info; an APRS position, plain, compressed or Mic-E
  const printable = b => Array.from(b, c => (c >= 0x20 && c < 0x7F ? String.fromCharCode(c) : '.')).join('');
  function ax25Addr(b, i) {
    let call = '';
    for (let k = 0; k < 6; k++) call += String.fromCharCode(b[i + k] >> 1);
    const ssid = (b[i + 6] >> 1) & 15;
    return { call: call.trim() + (ssid ? '-' + ssid : ''), bit7: !!(b[i + 6] & 0x80), last: !!(b[i + 6] & 1) };
  }
  // a UI frame without its FCS, PID F0 (the demo's packets and the tests')
  function ax25Ui(dest, src, path, info) {
    const calls = [dest, src].concat(path || []), out = [];
    calls.forEach((c, i) => {
      const [call, ssid] = c.split('-');
      for (let k = 0; k < 6; k++) out.push((k < call.length ? call.charCodeAt(k) : 32) << 1);
      out.push(0x60 | ((+ssid || 0) << 1) | (i === 0 ? 0x80 : 0) | (i === calls.length - 1 ? 1 : 0));
    });
    out.push(0x03, 0xF0);
    for (const ch of info) out.push(ch.charCodeAt(0) & 0xFF);
    return Uint8Array.from(out);
  }
  function aprsPosition(t) {
    let at = '!='.includes(t[0]) ? 1 : '/@'.includes(t[0]) ? 8 : -1;
    if (at < 0) return null;
    const p = t.slice(at);
    const m = /^(\d{2})([\d ]{2})\.([\d ]{2})([NS]).(\d{3})([\d ]{2})\.([\d ]{2})([EW])/.exec(p);
    if (m) {
      const n = s => +s.replace(/ /g, '0');
      const lat = n(m[1]) + (n(m[2]) + n(m[3]) / 100) / 60, lon = n(m[5]) + (n(m[6]) + n(m[7]) / 100) / 60;
      return { lat: m[4] === 'S' ? -lat : lat, lon: m[8] === 'W' ? -lon : lon };
    }
    if (p.length >= 10 && /^[\/\\A-Za-j]$/.test(p[0])) {
      const b91 = s => { let v = 0; for (const c of s) { const k = c.charCodeAt(0) - 33; if (k < 0 || k > 90) return NaN; v = v * 91 + k; } return v; };
      const y = b91(p.slice(1, 5)), x = b91(p.slice(5, 9));
      if (Number.isNaN(y) || Number.isNaN(x)) return null;
      const lat = 90 - y / 380926, lon = -180 + x / 190463;
      return Math.abs(lat) <= 90 && Math.abs(lon) <= 180 ? { lat, lon } : null;
    }
    return null;
  }
  // Mic-E (APRS 1.0.1 chapter 10): latitude, message bits, N/S, the longitude offset and E/W from the destination's
  // six characters; longitude, speed (knots), course and the symbol from the info field's bytes (not its printable copy)
  const MICE_STD = ['Emergency', 'Priority', 'Special', 'Committed', 'Returning', 'In Service', 'En Route', 'Off Duty'];
  const MICE_CUSTOM = ['Emergency', 'Custom-6', 'Custom-5', 'Custom-4', 'Custom-3', 'Custom-2', 'Custom-1', 'Custom-0'];
  // the common radios: the comment's first character, then its last one or two (aprs.org's Mic-E types list)
  const MICE_RADIOS = [['>', '=', 'Kenwood TH-D72'], ['>', '^', 'Kenwood TH-D74'], ['>', '&', 'Kenwood TH-D75'], ['>', '', 'Kenwood TH-D7A'],
    [']', '=', 'Kenwood TM-D710'], [']', '', 'Kenwood TM-D700'], ['`', '_ ', 'Yaesu VX-8'], ['`', '_"', 'Yaesu FTM-350'],
    ['`', '_#', 'Yaesu VX-8G'], ['`', '_$', 'Yaesu FT1D'], ['`', '_%', 'Yaesu FTM-400DR'], ['`', '_)', 'Yaesu FTM-100D'],
    ['`', '_(', 'Yaesu FT2D'], ['`', '_0', 'Yaesu FT3D'], ['`', '_1', 'Yaesu FTM-300D'], ["'", '|3', 'Byonics TinyTrack3'], ["'", '|4', 'Byonics TinyTrack4']];
  function micE(dest, info) {
    if (!dest || dest.length !== 6 || !info || info.length < 9 || (info[0] !== 0x60 && info[0] !== 0x27)) return null;
    const digits = [], bits = [];
    let amb = 0;
    for (let k = 0; k < 6; k++) {
      const c = dest[k];
      if (c >= '0' && c <= '9') { digits.push(+c); bits.push(0); }
      else if (k < 3 && c >= 'A' && c <= 'J') { digits.push(c.charCodeAt(0) - 65); bits.push(2); }
      else if (k < 3 && c === 'K') { digits.push(0); bits.push(2); amb++; }
      else if (c === 'L') { digits.push(0); bits.push(0); amb++; }
      else if (c >= 'P' && c <= 'Y') { digits.push(c.charCodeAt(0) - 80); bits.push(1); }
      else if (c === 'Z') { digits.push(0); bits.push(1); amb++; }
      else return null;
    }
    const north = bits[3] === 1, plus100 = bits[4] === 1, west = bits[5] === 1;
    const latM = digits[2] * 10 + digits[3] + (digits[4] * 10 + digits[5]) / 100;
    if (digits[0] * 10 + digits[1] > 89 || latM >= 60) return null;
    let lat = digits[0] * 10 + digits[1] + latM / 60;
    const a = bits.slice(0, 3), n = a.reduce((v, b) => v * 2 + (b ? 1 : 0), 0);
    const msg = a.some(b => b === 1) && a.some(b => b === 2) ? 'Unknown' : a.some(b => b === 2) ? MICE_CUSTOM[n] : MICE_STD[n];
    let d = info[1] - 28 + (plus100 ? 100 : 0);
    if (d >= 180 && d <= 189) d -= 80; else if (d >= 190 && d <= 199) d -= 190;
    let m = info[2] - 28; if (m >= 60) m -= 60;
    let h = info[3] - 28;
    if (d < 0 || d > 179 || m < 0 || m > 59 || h < 0 || h > 99) return null;
    if (amb >= 1) h -= h % 10;                     // the same ambiguity as the latitude's
    if (amb >= 2) h = 0;
    if (amb >= 3) m -= m % 10;
    if (amb >= 4) m = 0;
    let lon = d + (m + h / 100) / 60;
    const sp = info[4] - 28, dc = info[5] - 28, se = info[6] - 28;
    let speed = sp * 10 + Math.floor(dc / 10), course = (dc % 10) * 100 + se;
    if (speed >= 800) speed -= 800;
    if (course >= 400) course -= 400;
    const out = { lat: north ? lat : -lat, lon: west ? -lon : lon, ambiguity: amb, msg, current: info[0] === 0x60,
      speed, course, symbol: String.fromCharCode(info[8], info[7]) };
    let text = printable(info.subarray(9));
    const r = MICE_RADIOS.find(([p, suf]) => text[0] === p && text.length > suf.length && text.endsWith(suf));
    if (r) { out.radio = r[2]; text = text.slice(1, text.length - r[1].length); }
    const alt = /^(.{3})\}/.exec(text);
    if (alt) {
      const v = [...alt[1]].reduce((x, c) => x * 91 + c.charCodeAt(0) - 33, 0);
      if (alt[1].split('').every(c => c.charCodeAt(0) >= 33 && c.charCodeAt(0) <= 123)) { out.alt = v - 10000; text = text.slice(4); }
    }
    out.comment = text;
    return out;
  }
  function packet(f, now) {
    const b = f.raw, addrs = [];
    let i = 0;
    while (i + 7 <= b.length && addrs.length < 10) { const a = ax25Addr(b, i); addrs.push(a); i += 7; if (a.last) break; }
    const out = { type: 'packet', time: now === undefined ? Date.now() : now, port: f.port, flags: f.flags };
    if (addrs.length < 2 || !addrs[addrs.length - 1].last || i >= b.length) return Object.assign(out, { from: '?', to: '?', path: '', info: printable(b) });
    const ctl = b[i], pid = (ctl & 1) === 0 || (ctl & 0xEF) === 0x03; // I and UI frames carry a PID
    Object.assign(out, { from: addrs[1].call, to: addrs[0].call, path: addrs.slice(2).map(a => a.call + (a.bit7 ? '*' : '')).join(','),
      info: printable(b.subarray(i + 1 + (pid ? 1 : 0))) });
    const mic = micE(addrs[0].call.split('-')[0], b.subarray(i + 1 + (pid ? 1 : 0)));
    if (mic) { out.micE = mic; out.lat = mic.lat; out.lon = mic.lon; out.comment = mic.comment; return out; }
    const pos = aprsPosition(out.info);
    if (pos) { out.lat = pos.lat; out.lon = pos.lon; }
    out.comment = aprsComment(out.info);
    return out;
  }
  // what follows a position (its symbol code), or the status text; '' for anything else
  function aprsComment(t) {
    if (t[0] === '>') return t.slice(1);
    const at = '!='.includes(t[0]) ? 1 : '/@'.includes(t[0]) ? 8 : -1;
    if (at < 0) return '';
    const p = t.slice(at);
    if (/^\d{2}[\d ]{2}\.[\d ]{2}[NS].\d{3}[\d ]{2}\.[\d ]{2}[EW]./.test(p)) return p.slice(19);
    return /^[\/\\A-Za-j]/.test(p) && p.length >= 13 ? p.slice(13) : '';
  }

  // A Maidenhead grid (4, 6 or 8 characters) to the middle of its square; null when it isn't one
  function gridLatLon(g) {
    g = (g || '').trim().toUpperCase();
    if (!/^[A-R]{2}[0-9]{2}([A-X]{2}([0-9]{2})?)?$/.test(g)) return null;
    let lon = (g.charCodeAt(0) - 65) * 20 - 180 + +g[2] * 2, lat = (g.charCodeAt(1) - 65) * 10 - 90 + +g[3];
    let w = 2, h = 1;
    if (g.length >= 6) { w = 5 / 60; h = 2.5 / 60; lon += (g.charCodeAt(4) - 65) * w; lat += (g.charCodeAt(5) - 65) * h; }
    if (g.length === 8) { w /= 10; h /= 10; lon += +g[6] * w; lat += +g[7] * h; }
    return { lat: lat + h / 2, lon: lon + w / 2 };
  }
  // great-circle distance (km) and initial bearing (degrees from true north) from a to b
  function distBearing(a, b) {
    const r = x => x * Math.PI / 180, la1 = r(a.lat), la2 = r(b.lat), dl = r(b.lon - a.lon);
    const h = Math.sin((la2 - la1) / 2) ** 2 + Math.cos(la1) * Math.cos(la2) * Math.sin(dl / 2) ** 2;
    const km = 2 * 6371 * Math.asin(Math.min(1, Math.sqrt(h)));
    const y = Math.sin(dl) * Math.cos(la2), x = Math.cos(la1) * Math.sin(la2) - Math.sin(la1) * Math.cos(la2) * Math.cos(dl);
    return { km, deg: (Math.atan2(y, x) * 180 / Math.PI + 360) % 360 };
  }
  // Who's been heard: one row per callsign-SSID, newest first
  class Stations {
    constructor(opts) { opts = opts || {}; this.keep = opts.keep || 200; this.map = new Map(); }
    add(p) {
      if (!p || p.type !== 'packet' || p.from === '?') return null;
      let s = this.map.get(p.from);
      if (!s) { s = { call: p.from, count: 0 }; this.map.set(p.from, s); }
      s.count++; s.last = p.time; s.path = p.path; s.to = p.to;
      if (p.lat !== undefined) { s.lat = p.lat; s.lon = p.lon; }
      if (p.comment) s.comment = p.comment;
      if (p.micE) { s.symbol = p.micE.symbol; if (p.micE.radio) s.radio = p.micE.radio; }
      if (this.map.size > this.keep) this.map.delete(this.list()[this.map.size - 1].call);
      return s;
    }
    // rows by last heard; with a grid, each placed station gains km and deg from it
    list(grid) {
      const home = grid ? gridLatLon(grid) : null;
      return [...this.map.values()].sort((a, b) => b.last - a.last).map(s =>
        home && s.lat !== undefined ? Object.assign({}, s, distBearing(home, s)) : s);
    }
    clear() { this.map.clear(); }
  }

  // TEXT (0x50) from the radio's CW, RTTY and PSK decoders (stream 4): the text by source, a line end where the
  // decoder ends one (flag bit 0), the last KBD_KEEP characters of each
  const TEXT_SOURCE = { 1: 'CW', 2: 'RTTY', 3: 'PSK' }, KBD_KEEP = 2000;
  class TextLog {
    constructor(keep) { this.keep = keep || KBD_KEEP; this.text = { 1: '', 2: '', 3: '' }; }
    // the source it went to, 0 for one this log doesn't keep
    add(f) {
      if (!f || !TEXT_SOURCE[f.source]) return 0;
      this.text[f.source] = (this.text[f.source] + (f.text || '') + (f.flags & 1 ? '\n' : '')).slice(-this.keep);
      return f.source;
    }
    clear() { this.text = { 1: '', 2: '', 3: '' }; }
  }

  // The RTTY and PSK send box (TEXT_SEND targets 2 and 3). Which target the radio's mode takes: a TEXT_STATE
  // with room or text queued says so; room 0 with nothing queued says it isn't, except for the send's own
  // target while it ends (the radio holds its end-of-text mark then). The echo: the text given to the radio,
  // less what its queue still holds, has gone out.
  const SEND_ROOM = 126;
  class TextSend {
    constructor(keep) { this.keep = keep || KBD_KEEP; this.live = { 2: false, 3: false }; this.target = 0; this.pending = ''; this.out = ''; this.queued = 0; this.ending = false; this.lost = ''; }
    get mode() { return this.live[2] ? 2 : this.live[3] ? 3 : 0; }
    // a TEXT_STATE; true when it changed what shows. The radio pushes queued 0, room 0 at once when its end
    // mark goes in (the text went out), and queued 0 with room after a stop that dropped text; queued 0,
    // room 0 otherwise means the radio is out of the mode.
    state(f) {
      if (!f || (f.target !== 2 && f.target !== 3)) return false;
      const mine = this.target === f.target;
      const was = this.live[f.target], shows = () => [this.out.length, this.pending.length, Math.max(0, this.queued - this.pending.length)].join('/'), before = shows();   // the last: text the radio holds that is none of pending
      const ending = mine && f.queued === 0 && f.room === 0 && (this.pending.length > 0 || this.queued > 0 || this.ending);
      this.live[f.target] = f.room > 0 || f.queued > 0 || ending;
      if (mine) {
        if (f.queued === 0 && f.room > 0 && this.pending.length > 0) { this.lost = this.pending; this.pending = ''; }
        const go = Math.max(0, this.pending.length - f.queued);
        if (go) { this.out = (this.out + this.pending.slice(0, go)).slice(-this.keep); this.pending = this.pending.slice(go); }
        this.queued = f.queued;
        this.ending = ending;
      }
      return was !== this.live[f.target] || before !== shows();
    }
    // text the radio took (its reply wasn't an ERROR)
    add(target, text) {
      if (this.target !== target) { this.pending = ''; this.target = target; }
      this.pending += text;
    }
    // the radio's queue was cleared: what it held won't go out
    clear() { this.pending = ''; this.queued = 0; this.ending = false; this.lost = ''; }
    reset() { this.live = { 2: false, 3: false }; this.clear(); }
    // why the box is off ('' when it's on): the link, control, the radio's mode
    why(o) {
      if (!o || !o.connected) return 'Not connected.';
      if (!o.textSend) return 'This radio takes no RTTY or PSK text to send.';
      if (!o.control) return 'Ask for control first: sending RTTY or PSK transmits.';
      if (!this.mode) return 'Put the radio in RTTY or PSK (a digital mode) to send.';
      return '';
    }
  }
  // Feld Hell's send box (TEXT_SEND target 5; a radio with Cap2.HELL), by the same rules: a send takes its text whole.
  // TextSend keeps targets 2 and 3, so target 5's states go to it as 2.
  const HELL_TARGET = 5, HELL_ROOM = 255;
  class HellSend extends TextSend {
    get mode() { return this.live[2] ? HELL_TARGET : 0; }
    get onAir() { return this.mode === HELL_TARGET && (this.queued > 0 || this.ending); }
    state(f) { return !!f && f.target === HELL_TARGET && super.state(Object.assign({}, f, { target: 2 })); }
    add(target, text) { if (target === HELL_TARGET) super.add(2, text); }
    why(o) {
      if (!o || !o.connected) return 'Not connected.';
      if (!o.textSend) return "This radio's firmware can't send Hell.";
      if (!o.control) return 'Ask for control first: sending Hell transmits.';
      if (!this.mode) return 'Set Decoder to Hell, in USB or LSB, to send.';
      return '';
    }
    busy() { return this.onAir ? 'Busy: a send is on air, and Hell takes its text whole. Wait for it to end, or Stop it.' : ''; }
  }
  // the text as the radio sends it (hell_text in firmware/hell/hell.c): an accented letter as its plain one, any other
  // character outside ASCII as one blank, so what is counted and echoed here is what goes out
  const HELL_PLAIN = { 'Ø': 'O', 'ø': 'o', 'Ł': 'L', 'ł': 'l', 'Đ': 'D', 'đ': 'd', 'Ð': 'D', 'ð': 'd', 'Ħ': 'H', 'ħ': 'h', 'Ŧ': 'T', 'ŧ': 't', 'ı': 'i' };
  function hellText(text) {
    let out = '';
    for (const c of String(text)) {
      if (/[\u0300-\u036f]/.test(c)) continue;
      const p = /[\u00c0-\u024f\u1e00-\u1eff]/.test(c) ? HELL_PLAIN[c] || c.normalize('NFD')[0] : c;
      out += /[ -~]/.test(p) ? p : ' ';
    }
    return out;
  }
  // seconds on air: 2.5 characters a second, with the three dots before the text and three and a space after it
  const hellTime = chars => (chars > 0 ? (chars + 7) / 2.5 : 0);
  function hellError(code) {
    if (code === O.Err.BUSY) return 'Busy: a send is on air (Hell takes its text whole), a PTT is held or TX is up for something else, FT8, JS8 or a picture is waiting to send, or another link is sending. Wait for receive, then Send.';
    if (code === O.Err.TX_REFUSED) return 'The radio refused: the decoder is not Hell in USB or LSB, or Crypt, TX lock or the TX range stops it here. A radio on test.15 or before also needs "TX audio from" on USB audio.';
    return textSendError(code, HELL_TARGET);
  }
  // what an ERROR answer to TEXT_SEND means here
  function textSendError(code, target) {
    const m = TEXT_SOURCE[target] || 'this mode';
    if (code === O.Err.TX_REFUSED) return 'The radio refused: it is not in ' + m + ', or TX lock or the TX range stops it here.';
    if (code === O.Err.BUSY) return 'The radio is busy. TX is up: wait for receive, then send. Or another link is sending, or its queue is full.';
    if (code === O.Err.LISTEN_ONLY) return 'Ask for control first: sending transmits.';
    return 'The radio did not take the text (error ' + code + ').';
  }

  class Records {
    constructor(opts) { opts = opts || {}; this.keep = opts.keep || KEEP; this.list = []; this.navtex = null; this.hell = null; }
    add(f) {
      const d = parse(f);
      if (d.decoder === O.Dec.NAVTEX) {
        if (d.kind === K.MSG_START) { this.navtex = { type: 'navtex', header: navtexHeader(d), text: '', done: false, complete: 0, chars: 0, lost: 0 }; this.push(this.navtex); }
        else if (d.kind === K.TEXT) {
          if (!this.navtex || this.navtex.done) { this.navtex = { type: 'navtex', header: '', text: '', done: false, complete: 0, chars: 0, lost: 0 }; this.push(this.navtex); }
          this.navtex.text = (this.navtex.text + d.text).slice(-TEXT_KEEP);
        } else if (d.kind === K.MSG_END && this.navtex) Object.assign(this.navtex, { done: true, complete: d.complete, chars: d.chars, lost: d.lost });
        return this.navtex;
      }
      if (d.decoder === O.Dec.DSC) {
        const rec = d.kind === K.DSC_CALL ? Object.assign({ type: 'dsc' }, d) : { type: 'dsctext', text: d.text };
        this.push(rec);
        return rec;
      }
      if (!this.hell) { this.hell = { type: 'hell', first: d.first, cols: [] }; this.push(this.hell); }
      this.hell.cols.push(...d.cols);
      if (this.hell.cols.length > HELL_KEEP) { const cut = this.hell.cols.length - HELL_KEEP; this.hell.cols.splice(0, cut); this.hell.first += cut; }
      return this.hell;
    }
    addPacket(f, now) { const p = packet(f, now); this.push(p); return p; }
    push(rec) { this.list.unshift(rec); if (this.list.length > this.keep) this.list.length = this.keep; }
    clear() { this.list = []; this.navtex = this.hell = null; }
  }

  const api = { MODE_DECODER, decoderItem, decoderOf, DECODERS, DSC_FORMATS, DSC_CATEGORIES, getDecoder, setDecoder, parse, position, dscFields, navtexHeader, Records, TEXT_SOURCE, TextLog, TextSend, textSendError, SEND_ROOM, HELL_TARGET, HELL_ROOM, HellSend, hellText, hellTime, hellError, ax25Ui, aprsPosition, packet, micE, aprsComment, gridLatLon, distBearing, Stations };
  root.OprotoDecoders = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
