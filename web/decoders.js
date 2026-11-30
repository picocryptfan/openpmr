/* NavTex, DSC and Feld Hell over the open protocol (DECODE 0x94 in docs/protocol.md): the DECODER setting (config id 540,
 * through SET_GET and SET_VALUE) and the records a page lists. Receive only. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T, K = O.DecKind;
  const DECODER_ITEM = 540;
  const DECODERS = ['Off', 'NavTex', 'DSC HF', 'DSC VHF', 'Hell']; // the setting's values, by number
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
    push(rec) { this.list.unshift(rec); if (this.list.length > this.keep) this.list.length = this.keep; }
    clear() { this.list = []; this.navtex = this.hell = null; }
  }

  const api = { DECODER_ITEM, DECODERS, DSC_FORMATS, DSC_CATEGORIES, getDecoder, setDecoder, parse, position, dscFields, navtexHeader, Records };
  root.OprotoDecoders = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
