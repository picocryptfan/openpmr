/* The open protocol's codec (docs/protocol.md, version 1.0), for the web app.
 * A classic script: in a page it sets window.Oproto, in Node it is a module.
 * Tested on the same vectors as firmware/oproto and pmr171/oproto.py. */
(function (root) {
  'use strict';
  const SYNC0 = 0xC3, SYNC1 = 0x5A, HEADER = 6, PAYLOAD_MAX = 1024;
  const CLIENT_MIN = 64, NAME_MAX = 32, MEM_NAME_MAX = 16, IDLE_MS = 500;
  const PTT_REPEAT_MS = 250, PTT_TIMEOUT_MS = 1000;
  const SRC_POINTS = 512, POINTS_MIN = 32, RATE_MAX = 30, BT_STREAM_BPS = 8000, SPECTRUM_HEAD = 15;
  const MODE_MAX = 7, VERSION = { major: 1, minor: 0 };

  const T = {
    HELLO: 0x01, HELLO_ACK: 0x02, BYE: 0x03, PING: 0x04, PONG: 0x05, ERROR: 0x06,
    CONTROL: 0x10, ACCESS: 0x11, STATE_GET: 0x20, STATE: 0x21, STATE_SET: 0x22, METERS: 0x23,
    SUBSCRIBE: 0x24, SUBSCRIBED: 0x25, PTT: 0x30, PTT_STATE: 0x31, SPECTRUM: 0x40,
    TEXT: 0x50, TEXT_SEND: 0x51, MEM_GET: 0x60, MEM: 0x61, MEM_SET: 0x62,
    LOG_GET: 0x68, LOG_REC: 0x69, LOG_END: 0x6A, LOG_ADD: 0x6B, AUDIO: 0x70,
  };
  const NAMES = {};
  for (const k in T) NAMES[T[k]] = k;
  const Err = { UNKNOWN_TYPE: 1, BAD_LENGTH: 2, BAD_VALUE: 3, LISTEN_ONLY: 4, HELLO_FIRST: 5,
    VERSION: 6, BUSY: 7, WRONG_SIDE: 8, TX_REFUSED: 9 };
  const Stream = { STATE: 1, METERS: 2, SPECTRUM: 3, TEXT: 4, AUDIO: 5 };
  const Link = { USB: 0, BT: 1, LAN: 2 };
  const Access = { LISTEN: 0, WAITING: 1, CONTROL: 2 };
  const Cap = { STATE: 1, METERS: 2, PTT: 4, SPECTRUM: 8, TEXT: 16, TEXT_SEND: 32, MEMORIES: 64, LOG: 128, AUDIO: 256 };
  const MODES = ['LSB', 'USB', 'CW', 'CW-R', 'AM', 'FM', 'DIG-L', 'DIG-U'];
  const ACCESS_REASONS = ['', 'the operator accepted', 'the operator refused', 'another client has control',
    'the link dropped', 'given back', 'the operator took it back'];
  const PTT_REASONS = ['as asked', 'refused by the TX check', 'listen-only', 'the keep-alive lapsed',
    'another source is keying', 'the link closed', 'the operator unkeyed'];
  const ERRORS = ['', 'unknown type', 'bad length', 'bad value', 'listen-only', 'hello first', 'version',
    'busy', 'not for this side', 'TX refused'];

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
    [T.SPECTRUM]: ['HIIhBH', ['frame', 'centre_hz', 'span_hz', 'floor_dbm_x10', 'step_x10', '_n'],
      ['points', 'n16', SRC_POINTS, false]],
    [T.TEXT]: ['BB', ['source', 'flags'], ['text', 'rest', null, true]],
    [T.TEXT_SEND]: ['BB', ['target', 'flags'], ['text', 'rest', null, true]],
    [T.MEM_GET]: ['H', ['index']],
    [T.MEM]: ['HBIIBHB', ['index', 'flags', 'rx_hz', 'tx_hz', 'mode', 'tone_dhz', '_n'], ['name', 'n8', MEM_NAME_MAX, true]],
    [T.MEM_SET]: ['HBIIBHB', ['index', 'flags', 'rx_hz', 'tx_hz', 'mode', 'tone_dhz', '_n'], ['name', 'n8', MEM_NAME_MAX, true]],
    [T.LOG_GET]: ['IH', ['first', 'count']],
    [T.LOG_REC]: ['I', ['number'], ['adif', 'rest', null, true]],
    [T.LOG_END]: ['I', ['next']],
    [T.LOG_ADD]: ['', [], ['adif', 'rest', null, true]],
    [T.AUDIO]: ['HB', ['counter', 'format'], ['samples', 'rest', null, false]],
  };
  // STATE_SET: mask bit, field, format
  const SET_FIELDS = [[0x01, 'rx_hz', 'I'], [0x02, 'tx_hz', 'I'], [0x04, 'mode', 'B'],
    [0x08, 'filter_hz', 'H'], [0x10, 'power_dw', 'H']];
  const CONTROL_TYPES = new Set([T.STATE_SET, T.TEXT_SEND, T.MEM_SET, T.LOG_ADD, T.AUDIO]); // and PTT on
  const RADIO_TYPES = new Set([T.HELLO_ACK, T.ACCESS, T.STATE, T.METERS, T.SUBSCRIBED, T.PTT_STATE,
    T.SPECTRUM, T.TEXT, T.MEM, T.LOG_REC, T.LOG_END]);

  const utf8 = new TextEncoder();
  const fromUtf8 = new TextDecoder('utf-8');

  function crc16(bytes, from, to) {
    let crc = 0xFFFF;
    for (let i = from || 0, end = to === undefined ? bytes.length : to; i < end; i++) {
      crc ^= bytes[i] << 8;
      for (let b = 0; b < 8; b++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
    }
    return crc;
  }

  function encodePayload(type, fields) {
    fields = fields || {};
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
    return out;
  }

  // Value checks the radio makes on what a client sends (as firmware/oproto does).
  function checkValues(type, f) {
    const bad = (type === T.HELLO && f.max_payload < CLIENT_MIN) || (type === T.CONTROL && f.want > 1)
      || (type === T.SUBSCRIBE && !(f.stream >= Stream.STATE && f.stream <= Stream.AUDIO))
      || (type === T.PTT && f.on > 1) || (type === T.TEXT_SEND && !(f.target >= 1 && f.target <= 3))
      || (type === T.MEM_SET && f.mode > MODE_MAX) || (type === T.AUDIO && f.format !== 1);
    if (bad) throw new OprotoError(Err.BAD_VALUE, NAMES[type] + ': ' + JSON.stringify(f));
  }

  function decodePayload(type, p) {
    p = p instanceof Uint8Array ? p : Uint8Array.from(p);
    const dv = new DataView(p.buffer, p.byteOffset, p.byteLength);
    if (type === T.STATE_SET) {
      if (!p.length) throw new OprotoError(Err.BAD_LENGTH, 'STATE_SET: empty');
      const mask = p[0], out = { mask };
      if (mask & ~0x1F) throw new OprotoError(Err.BAD_VALUE, 'STATE_SET mask ' + mask);
      let at = 1;
      for (const [bit, name, c] of SET_FIELDS) {
        if (!(mask & bit)) continue;
        if (at + SIZE[c] > p.length) throw new OprotoError(Err.BAD_LENGTH, 'STATE_SET: no ' + name);
        out[name] = get(dv, at, c); at += SIZE[c];
      }
      if ((out.mode || 0) > MODE_MAX) throw new OprotoError(Err.BAD_VALUE, 'mode ' + out.mode);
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
      if (kind === 'rest') data = p.subarray(size);
      else {
        if (n > most) throw new OprotoError(Err.BAD_VALUE, tname + ': ' + n + ', at most ' + most);
        if (size + n > p.length) throw new OprotoError(Err.BAD_LENGTH, tname + ': ' + n + ' bytes, ' + (p.length - size) + ' there');
        data = p.subarray(size, size + n);
      }
      out[tname] = asText ? fromUtf8.decode(data) : Uint8Array.from(data);
    }
    return out;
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
  function needsControl(type, fields) { return CONTROL_TYPES.has(type) || (type === T.PTT && !!(fields && fields.on)); }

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

  const api = { SYNC0, SYNC1, HEADER, PAYLOAD_MAX, CLIENT_MIN, NAME_MAX, IDLE_MS, PTT_REPEAT_MS, PTT_TIMEOUT_MS,
    SRC_POINTS, POINTS_MIN, RATE_MAX, MODE_MAX, VERSION, T, NAMES, Err, Stream, Link, Access, Cap, MODES,
    ACCESS_REASONS, PTT_REASONS, ERRORS, RADIO_TYPES, OprotoError, crc16, encodePayload, decodePayload, frame,
    encode, needsControl, Decoder, reducePoints, streamClamp, PttKeepAlive, toHex, fromHex };
  root.Oproto = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
