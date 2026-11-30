/* NavTex, DSC and Feld Hell over the open protocol (DECODE 0x94 in docs/protocol.md): the DECODER setting (config id 540,
 * through SET_GET and SET_VALUE) and the records a page lists. Receive only. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T, K = O.DecKind;
  const DECODER_ITEM = 540;
  const DECODERS = ['Off', 'NavTex', 'DSC HF', 'DSC VHF', 'Hell', 'APRS']; // the setting's values, by number
  const KEEP = 100, HELL_KEEP = 1600, TEXT_KEEP = 4000;
  // ITU-R M.493 format and category symbols, the common ones
  const DSC_FORMATS = { 102: 'geographic area', 112: 'distress', 114: 'group', 116: 'all ships', 120: 'individual', 123: 'individual, automatic' };
  const DSC_CATEGORIES = { 100: 'routine', 108: 'safety', 110: 'urgency', 112: 'distress' };

  const latin1 = b => String.fromCharCode.apply(null, Array.from(b));
  const digits = b => latin1(b).replace(/\0+$/, '');

  // the DECODER setting: read it, set it (each answered by SETTING)
  function getDecoder(s) { return s.request(T.SET_GET, { item: DECODER_ITEM }, [T.SETTING]); }
  function setDecoder(s, value) { return s.request(T.SET_VALUE, { item: DECODER_ITEM, value }, [T.SETTING]); }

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
  // PACKET (0x98): an AX.25 frame's addresses, path and info; an APRS position, plain or compressed (not Mic-E yet)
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
  function packet(f, now) {
    const b = f.raw, addrs = [];
    let i = 0;
    while (i + 7 <= b.length && addrs.length < 10) { const a = ax25Addr(b, i); addrs.push(a); i += 7; if (a.last) break; }
    const out = { type: 'packet', time: now === undefined ? Date.now() : now, port: f.port, flags: f.flags };
    if (addrs.length < 2 || !addrs[addrs.length - 1].last || i >= b.length) return Object.assign(out, { from: '?', to: '?', path: '', info: printable(b) });
    const ctl = b[i], pid = (ctl & 1) === 0 || (ctl & 0xEF) === 0x03; // I and UI frames carry a PID
    Object.assign(out, { from: addrs[1].call, to: addrs[0].call, path: addrs.slice(2).map(a => a.call + (a.bit7 ? '*' : '')).join(','),
      info: printable(b.subarray(i + 1 + (pid ? 1 : 0))) });
    const pos = aprsPosition(out.info);
    if (pos) { out.lat = pos.lat; out.lon = pos.lon; }
    return out;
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

  const api = { DECODER_ITEM, DECODERS, DSC_FORMATS, DSC_CATEGORIES, getDecoder, setDecoder, parse, position, dscFields, navtexHeader, Records, ax25Ui, aprsPosition, packet };
  root.OprotoDecoders = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
