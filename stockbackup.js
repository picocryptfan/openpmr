/* Backs up a radio on the stock firmware before the first install, over the stock's own CAT: the A5 frames of
 * docs/hardware-reference.md (CAT), CRC-16/CCITT-FALSE over LEN, CMD and data. What it reads, and what the stock CAT
 * can't read, is in docs/reports/stock-backup.md.
 *
 * Read only. Every frame this file sends is built by request() from READS, a fixed list of six reads; nothing else
 * can reach the radio, and there is no way to pass data of the caller's own. 0x54 goes out with d0 = 0 only, the
 * stock's query form (with d0 set it would change the region: docs/reports/stock-377-5.md § 1). No write, set,
 * erase, key-up or calibration command is on the list.
 *
 * test/stockbackup.test.js runs it against a stand-in stock radio built from the documented frames. Our own code: no
 * outside libraries. */
(function (root) {
  'use strict';
  const C = root.OprotoChan || require('./channels.js');

  // The stock's model identity byte (ts+0x5a2), as 0x53 reports it. Order from the Bluetooth name table
  // (docs/reports/bt-modes.md, medium); 6 as the PMR-171 is still to be checked on a stock PMR-171.
  const MODELS = ['Q900', 'AILUNCE', 'QR20', 'TBR-119', 'PMR-119', 'SJR-188', 'PMR-171', 'MX-1000'];
  const PMR171 = 6;
  const REGIONS = ['ALL', 'ITU_R1', 'ITU_R2', 'ITU_R3', 'AIR'];   // 0x54's byte, ts+0x5bd
  const CHANNELS = 1000;                                          // 0x41 and 0x44 clamp the number to 0-999
  // 0x2E's 30 bytes, in the stock's order (firmware/cat/cat_dispatch.h, enum cat_param_pos), kept as read. Not every
  // byte is the value its setter takes (CW key mode, byte 29 and others: docs/reports/stock-backup.md, part 2).
  const PARAMS = ['volume', 'hvol', 'mic', 'compression', 'bass', 'treble', 'rf_gain', 'agc_threshold', 'squelch',
    'agc_mode', 'ab', 'nr', 'nb', 'peak', 'byte_14', 'ref_level', 'spectrum_speed', 'byte_17', 'byte_18', 'byte_19',
    'byte_20', 'cw_key_mode', 'cw_delay', 'cw_practice', 'cw_sidetone_hz', 'cw_sidetone_gain', 'cw_speed',
    'cw_decode', 'cw_threshold', 'cw_0x33'];

  // The stock's USB id (VID, PID), from the V3.7.6 image (docs/reports/usb-trace.md, static; not yet seen on a stock
  // radio). The port picker shows only this device, so a read can't go to another serial port.
  const USB_ID = Object.freeze({ usbVendorId: 0x5680, usbProductId: 0x5740 });
  // The only frames this file can send: command, fixed request data, or the channel number (2 bytes, BE) for the two
  // channel reads; reply data length. Frozen to the last array: no script on the page can change a read into a set.
  const entry = (what, data, channel, reply) => Object.freeze({ what, data: Object.freeze(data), channel, reply });
  const READS = Object.freeze({
    0x53: entry('model id', [], false, 1),
    0x54: entry('region', [0x00], false, 2),       // d0 0: the query; never anything else
    0x2E: entry('settings', [], false, 30),
    0x41: entry('channel', [], true, 26),
    0x44: entry('channel DMR fields', [], true, 26),
  });

  function crc16(bytes) {
    let c = 0xFFFF;
    for (const b of bytes) {
      c ^= b << 8;
      for (let k = 0; k < 8; k++) c = c & 0x8000 ? ((c << 1) ^ 0x1021) & 0xFFFF : (c << 1) & 0xFFFF;
    }
    return c;
  }
  function encode(cmd, data) {
    const body = [data.length + 3, cmd, ...data], c = crc16(body);
    return Uint8Array.from([0xA5, 0xA5, 0xA5, 0xA5, ...body, c >> 8, c & 0xFF]);
  }
  // The request for read `cmd` (channel n for 0x41 and 0x44). Throws for anything not on READS.
  function request(cmd, n) {
    const r = Object.prototype.hasOwnProperty.call(READS, cmd) ? READS[cmd] : null;
    if (!r) throw new Error('Command 0x' + cmd.toString(16) + ' is not a read: this page sends reads only.');
    if (!r.channel) return encode(cmd, r.data);
    if (!(Number.isInteger(n) && n >= 0 && n < CHANNELS)) throw new Error('No channel ' + n + '.');
    return encode(cmd, [n >> 8, n & 0xFF]);
  }

  // Frames out of a byte stream, as the stock scans them (docs/reports/cat-trace.md): four A5, more A5 skipped, LEN,
  // then LEN + 1 bytes. A bad CRC is dropped and counted; a LEN under 3 (the stock's spectrum frame has none) too.
  class Frames {
    constructor() { this.buf = []; this.bad = 0; }
    push(bytes) {
      for (const b of bytes) this.buf.push(b);
      const out = [];
      for (;;) {
        let i = 0;
        while (i + 3 < this.buf.length && !(this.buf[i] === 0xA5 && this.buf[i + 1] === 0xA5 && this.buf[i + 2] === 0xA5 && this.buf[i + 3] === 0xA5)) i++;
        if (i + 3 >= this.buf.length) { this.buf = this.buf.slice(Math.max(0, this.buf.length - 3)); return out; }
        let p = i + 4;
        while (p < this.buf.length && this.buf[p] === 0xA5) p++;
        if (p >= this.buf.length) { this.buf = this.buf.slice(i); return out; }
        const len = this.buf[p];
        if (len < 3) { this.bad++; this.buf = this.buf.slice(p + 1); continue; }
        if (p + len + 1 > this.buf.length) { this.buf = this.buf.slice(i); return out; }
        const body = this.buf.slice(p, p + len - 1), got = (this.buf[p + len - 1] << 8) | this.buf[p + len];
        if (crc16(body) !== got) { this.bad++; this.buf = this.buf.slice(p + 1); continue; }
        out.push({ cmd: body[1], data: Uint8Array.from(body.slice(2)) });
        this.buf = this.buf.slice(p + len + 1);
      }
    }
  }

  class StockError extends Error { constructor(code, message) { super(message); this.code = code; } }
  const hex = b => Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
  const fromHex = s => Uint8Array.from((s.match(/../g) || []).map(x => parseInt(x, 16)));
  const be32 = (d, i) => ((d[i] << 24) | (d[i + 1] << 16) | (d[i + 2] << 8) | d[i + 3]) >>> 0;
  const label = cmd => '0x' + cmd.toString(16).toUpperCase().padStart(2, '0') + ' (' + READS[cmd].what + ')';

  // One link to the radio: write(bytes) sends, feed(bytes) takes what the radio sent.
  class StockLink {
    constructor(write, opts) {
      opts = opts || {};
      this.write = write; this.timeout = opts.timeout || 500; this.tries = opts.tries || 3;
      this.frames = new Frames(); this.waiting = null; this.heard = false;
    }
    feed(bytes) {
      if (bytes.length) this.heard = true;
      for (const f of this.frames.push(bytes))
        if (this.waiting && f.cmd === this.waiting.cmd) { const w = this.waiting; this.waiting = null; w.done(f); }
    }
    once(cmd, n) {
      return new Promise((resolve, reject) => {
        const t = setTimeout(() => { this.waiting = null; resolve(null); }, this.timeout);
        this.waiting = { cmd, done: f => { clearTimeout(t); resolve(f); } };
        Promise.resolve(this.write(request(cmd, n))).catch(e => { clearTimeout(t); this.waiting = null; reject(e); });
      });
    }
    // The reply data of read `cmd`, checked; each try sends the same read again (a read changes nothing).
    async read(cmd, n) {
      const want = READS[cmd].reply, bad0 = this.frames.bad;
      let wrong = null;
      for (let k = 0; k < this.tries; k++) {
        const f = await this.once(cmd, n);
        if (!f) continue;
        if (f.data.length !== want) { wrong = f.data.length; continue; }
        if (READS[cmd].channel && ((f.data[0] << 8) | f.data[1]) !== n) { wrong = 'channel ' + ((f.data[0] << 8) | f.data[1]); continue; }
        return f.data;
      }
      if (wrong !== null) {
        throw new StockError('short', typeof wrong === 'number'
          ? 'The radio answered ' + label(cmd) + ' with ' + wrong + ' data bytes, not ' + want + '. It may not be on a stock firmware this page knows. Nothing was saved.'
          : 'The radio answered ' + label(cmd) + ' for channel ' + n + ' with ' + wrong + '. Try again; if it keeps happening, close other programs that use the port.');
      }
      if (this.frames.bad > bad0) throw new StockError('bad', 'The radio\'s replies to ' + label(cmd) + ' arrived damaged (' + (this.frames.bad - bad0) + ' bad checksums). Try another USB cable or port.');
      throw new StockError('silent', this.heard
        ? 'The radio stopped answering at ' + label(cmd) + (READS[cmd].channel ? ', channel ' + n : '') + '. Check the cable and that the radio is on, then start again.'
        : 'The radio didn\'t answer. Check that it is on, connected by its USB-C port and running the stock firmware, and that no other program has the port open.');
    }
  }

  const name = d => String.fromCharCode(...Array.from(d).map(x => (x >= 0x20 && x < 0x7F ? x : x ? 0x3F : 0))).replace(/\0+$/, '').replace(/\0/g, '?');
  function channel(n, a, b) {
    return {
      n, rx_mode: a[2], tx_mode: a[3], rx_hz: be32(a, 4), tx_hz: be32(a, 8),
      // Which of these two tone indices is RX and which TX is not settled (firmware/channel says RX then TX; the
      // 0x40 trace in #126 reads the write as TX then RX). Kept as sent, in wire order.
      tone_d12: a[12], tone_d13: a[13], name: name(a.subarray(14, 26)),
      dmr_id_50: be32(b, 6), dmr_id_54: be32(b, 10),
      raw41: hex(a.subarray(2)), raw44: hex(b.subarray(2)),
    };
  }
  // A file's channel decoded again from the bytes a restore writes (raw41, raw44). Throws when they aren't 24 bytes each
  // or when a field the file shows isn't what those bytes hold: anyone can work the checksum out again.
  function decoded(c) {
    const n = c && c.n, whole = h => typeof h === 'string' && /^[0-9a-f]{48}$/i.test(h);
    if (!(Number.isInteger(n) && n >= 0 && n < CHANNELS)) throw new Error('The backup lists a channel ' + n + ', which no radio has.');
    if (!whole(c.raw41) || !whole(c.raw44)) throw new Error('The backup\'s channel ' + n + ' is not whole.');
    const d = channel(n, Uint8Array.from([n >> 8, n & 0xFF, ...fromHex(c.raw41)]), Uint8Array.from([n >> 8, n & 0xFF, ...fromHex(c.raw44)]));
    for (const k of Object.keys(d)) {
      if (!k.startsWith('raw') && c[k] !== d[k]) throw new Error('The backup\'s channel ' + n + ' shows ' + k + ' as something that doesn\'t match the bytes it would write. The file was changed, so it is refused.');
    }
    return d;
  }
  const inUse = c => c.rx_hz > 0 && c.rx_hz !== 0xFFFFFFFF;
  function sum(body) { return C.crc32(JSON.stringify(body)); }

  // Reads the radio into a backup object. opts: count (channels, 1000), progress(done, total), stockVersion (as the
  // radio's About page shows it; the stock CAT doesn't report it), now() for the time, note (a line kept in the file, such as "partial").
  async function backup(link, opts) {
    opts = opts || {};
    const count = Math.min(opts.count || CHANNELS, CHANNELS), progress = opts.progress || (() => {});
    const id = (await link.read(0x53))[0];
    if (id !== PMR171) {
      throw new StockError('model', 'This radio reports model ' + (MODELS[id] || 'number ' + id) + ', not a PMR-171. This backup is for a PMR-171 on the stock firmware, so it stopped here. Nothing was saved.');
    }
    const reg = await link.read(0x54), p = await link.read(0x2E);
    const settings = {};
    PARAMS.forEach((k, i) => { settings[k] = p[i]; });
    const channels = [];
    for (let n = 0; n < count; n++) {
      const a = await link.read(0x41, n), b = await link.read(0x44, n);
      channels.push(channel(n, a, b));
      progress(n + 1, count);
    }
    const body = {
      format: 'pmr171-stock-backup', version: 1, read_only: true,
      model: { id, name: MODELS[id] }, stock_version: opts.stockVersion || null, ...(opts.note ? { note: opts.note } : {}),
      time: (opts.now ? opts.now() : new Date()).toISOString(),
      region: { value: reg[1], name: REGIONS[reg[1]] || null },
      settings, settings_raw: hex(p), channels,
    };
    return Object.assign(body, { checksum: sum(body) });
  }
  const toText = doc => JSON.stringify(doc, null, 1);
  // A saved file, checked; throws in plain words when it isn't one or was changed.
  function openBackup(text) {
    let b;
    try { b = JSON.parse(text); } catch (e) { throw new Error('This file is not a stock backup: it is not JSON.'); }
    if (!b || b.format !== 'pmr171-stock-backup' || !Array.isArray(b.channels) || !b.settings) throw new Error('This file is not a stock backup.');
    if (b.version !== 1) throw new Error('This backup is format ' + b.version + '; this page reads format 1.');
    const { checksum, ...body } = b;
    if (sum(body) !== checksum) throw new Error('The backup\'s checksum does not match: the file was changed or cut short.');
    b.channels = b.channels.map(decoded);   // what the page shows is what a restore writes
    return b;
  }
  // What a backup holds, in lines for the page.
  function summary(b) {
    const used = b.channels.filter(inUse);
    const lines = [
      'Model: ' + (b.model.name || 'number ' + b.model.id) + ', stock firmware ' + (b.stock_version || '(version not given)'),
      'Saved: ' + b.time,
      'Region: ' + (b.region.name || b.region.value),
      'Settings: ' + Object.keys(b.settings).length + ' values',
      'Channels read: ' + b.channels.length + ', with a frequency: ' + used.length,
    ];
    for (const c of used.slice(0, 50)) lines.push('  ' + c.n + '  ' + (c.rx_hz / 1e6).toFixed(5) + ' MHz' + (c.tx_hz !== c.rx_hz ? ' / ' + (c.tx_hz / 1e6).toFixed(5) : '') + (c.name ? '  ' + c.name : ''));
    if (used.length > 50) lines.push('  and ' + (used.length - 50) + ' more');
    return lines;
  }

  // Web Serial: opens the port (the USB-C serial port ignores the baud rate) and feeds the link from it. Opening raises
  // DTR and RTS, and an RTS rise can key a stock radio (docs/reports/stock-protocol-bench.md), so both go low before
  // any byte is written; if they can't be set, the port closes and nothing is sent. The call is made twice: on Windows
  // (Chrome 159, a stock V3.7.2 radio, watched over SWD, #161) one call brought only DTR low and RTS stayed high until
  // the port closed, with no error; the same call twice brought both low in 5 tries of 5. TX-EN stays the guard.
  const LINES_LOW = Object.freeze({ dataTerminalReady: false, requestToSend: false });
  async function connectSerial(port, opts) {
    await port.open({ baudRate: 115200 });
    try { await port.setSignals(LINES_LOW); await port.setSignals(LINES_LOW); } catch (e) {
      try { await port.close(); } catch (e2) { /* gone */ }
      throw new StockError('lines', 'The page couldn\'t set the port\'s RTS and DTR lines low, so it closed the port and sent nothing. Try another browser or computer.');
    }
    const writer = port.writable.getWriter(), reader = port.readable.getReader();
    const link = new StockLink(b => writer.write(b), opts);
    let open = true;
    const pump = (async () => {
      try { for (;;) { const { value, done } = await reader.read(); if (done) break; if (value) link.feed(value); } } catch (e) { /* closed */ }
    })();
    async function close() {
      if (!open) return; open = false;
      try { await port.setSignals(LINES_LOW); } catch (e) { /* gone */ }
      try { await reader.cancel(); } catch (e) { /* gone */ }
      await pump;
      reader.releaseLock(); writer.releaseLock();
      try { await port.close(); } catch (e) { /* gone */ }
    }
    return { link, close };
  }

  const api = { READS, USB_ID, MODELS, PMR171, REGIONS, PARAMS, CHANNELS, crc16, request, Frames, StockLink, StockError,
    backup, toText, openBackup, decoded, summary, inUse, connectSerial, hex, fromHex };
  Object.freeze(api);
  root.StockBackup = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
