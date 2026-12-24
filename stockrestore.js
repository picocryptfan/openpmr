/* Puts a stock backup (stockbackup.js) back on a radio on the stock firmware, over the stock's own CAT, as designed in
 * docs/reports/stock-backup.md § Part 2 and reported in docs/reports/stock-restore.md.
 *
 * Off by default: the page shows it only with the test flag (stockrestore-ui.js), until the device steps in
 * docs/reports/stock-restore.md pass on a stock radio.
 *
 * Reads go through stockbackup.js's StockLink (its fixed list of reads). Writes are built here by request() from
 * WRITES, a fixed list of two, both channel writes: 0x40 (a channel's number, modes, frequencies, tones and name) and
 * 0x43 (its DMR fields, channels 0-255 only: the stock takes the number from d1 alone, docs/reports/cat-unknown.md).
 * Nothing else can be sent: not the region (0x54 set), no calibration (0x55-0x64), factory flag (0x65), model (0x67),
 * receive LO (0x45), FHSS (0x49), TX command, clock, band set (0x1D) or menu setting, and no flash or EEPROM access of
 * any kind. Settings are not written: the design needs a setter and value table, each row proven on a stock radio,
 * and no row is proven yet (SETTERS is empty).
 *
 * Not proven on a stock radio (docs/reports/stock-backup.md § Part 2, to prove): 0x40's layout past 16 data bytes
 * (the 7 zeros below: OpenPMR's firmware/channel chan_write_wire takes 6 or more, and docs/stock-firmware.md says a long 0x40
 * on a DMR channel clears and reloads fields in an order not traced), which tone byte is RX and which TX, names over
 * 12 bytes, how an unused stock channel reads and how one is cleared, and whether the stock's burst-length test for
 * FT-817 commands (docs/stock-firmware.md, CAT) can split one of the maker's frames. No write here is a multiple of 5
 * bytes long, so that test can't take one for FT-817 commands: 0x40 goes out in 41 bytes, 0x43 in 34.
 *
 * A file can come from someone else and its checksum can be worked out again, so each channel is decoded from the bytes
 * that would be written; one that shows something else, or that holds a mode, tone or frequency out of range, is refused
 * before anything is sent.
 *
 * In order: 0x53 must report the backup's model; a fresh read of the radio (the "before" file, partial: channels up
 * to the backup's highest) is handed to the caller to save, and nothing is written until that save has finished;
 * then each channel that differs is written, its echo checked, and read back. A slot empty in the backup is never
 * written (listed as skipped). The first echo or read-back that differs stops the job, with its reason.
 *
 * test/stockrestore.test.js runs it against a stand-in stock radio. Our own code: no outside libraries. */
(function (root) {
  'use strict';
  const B = root.StockBackup || require('./stockbackup.js');

  const DMR_LAST = 255;            // 0x43 truncates the channel number to a byte: never sent above this
  const PAD40 = 7;                 // 0x40 goes out with 33 data bytes, 41 in all (6 would make 40, a multiple of 5); the stock's length is not proven
  const MODE_LAST = 9;             // the CAT mode codes, 0 USB to 9 DMR
  const TONE_LAST = 55;            // 0 none, 1-55 the stock's tone table
  const HZ_FIRST = 100000, HZ_LAST = 2000000000;   // the stock's receive range (docs/stock-firmware.md)
  const entry = (what, len) => Object.freeze({ what, len });
  const WRITES = Object.freeze({
    0x40: entry('channel', 26 + PAD40),
    0x43: entry('channel DMR fields', 26),
  });
  // Setting byte (0x2E's order) -> setter command and value conversion. Empty until each row is proven on a stock
  // radio (docs/reports/stock-backup.md § Part 2, item 3).
  const SETTERS = Object.freeze({});

  function encode(cmd, data) {
    const body = [data.length + 3, cmd, ...data], c = B.crc16(body);
    return Uint8Array.from([0xA5, 0xA5, 0xA5, 0xA5, ...body, c >> 8, c & 0xFF]);
  }
  const bytes24 = h => { const b = B.fromHex(h || ''); if (b.length !== 24) throw new Error('bad'); return b; };
  // The frame for write `cmd`. Throws for anything not on WRITES, a channel out of range or 0x43 above 255.
  function request(cmd, n, raw) {
    if (!Object.prototype.hasOwnProperty.call(WRITES, cmd)) throw new Error('Command 0x' + cmd.toString(16) + ' is not on this page\'s list of writes.');
    if (!(Number.isInteger(n) && n >= 0 && n < B.CHANNELS)) throw new Error('No channel ' + n + '.');
    if (cmd === 0x43 && n > DMR_LAST) throw new Error('Channel ' + n + ' is above 255: 0x43 would write channel ' + (n & 0xFF) + '.');
    const d = [n >> 8, n & 0xFF, ...bytes24(raw)];
    if (cmd === 0x40) for (let k = 0; k < PAD40; k++) d.push(0);
    return encode(cmd, d);
  }

  const StockError = B.StockError;
  const label = cmd => '0x' + cmd.toString(16).toUpperCase() + ' (' + WRITES[cmd].what + ')';
  // One write: waits for the radio's answer with the same command (the stock echoes these); a write sends the same
  // values each try, so a repeat changes nothing more.
  function once(link, cmd, frame) {
    return new Promise((resolve, reject) => {
      const t = setTimeout(() => { link.waiting = null; resolve(null); }, link.timeout);
      link.waiting = { cmd, done: f => { clearTimeout(t); resolve(f); } };
      Promise.resolve(link.write(frame)).catch(e => { clearTimeout(t); link.waiting = null; reject(e); });
    });
  }
  // The stock answers a set command by echoing the request (docs/stock-firmware.md, CAT replies): the whole echo,
  // channel number included, must match what was sent.
  async function put(link, cmd, n, raw) {
    const frame = request(cmd, n, raw), sent = frame.subarray(6, frame.length - 2);
    for (let k = 0; k < link.tries; k++) {
      const f = await once(link, cmd, frame);
      if (!f) continue;
      if (f.data.length !== sent.length || f.data.some((x, i) => x !== sent[i])) {
        throw new StockError('echo', 'The radio\'s answer to ' + label(cmd) + ' for channel ' + n + ' was not the echo of what was sent' +
          (f.data.length >= 2 ? ' (it names channel ' + (cmd === 0x43 ? f.data[1] : (f.data[0] << 8) | f.data[1]) + ')' : '') + '.');
      }
      return;
    }
    throw new StockError('silent', 'The radio didn\'t answer ' + label(cmd) + ' for channel ' + n + '.');
  }

  // Which part of a channel's 24 bytes (0x41's data after the number) differs.
  const PARTS41 = [[0, 2, 'modes'], [2, 6, 'RX frequency'], [6, 10, 'TX frequency'], [10, 12, 'tones'], [12, 24, 'name']];
  function differs(want, got, parts) {
    const a = B.fromHex(want), b = B.fromHex(got), out = [];
    for (const [s, e, what] of parts) for (let i = s; i < e; i++) if (a[i] !== b[i]) { out.push(what); break; }
    return out;
  }
  // What a channel holds that is out of range, or null. An empty slot is never written, so what it holds doesn't matter.
  function outOfRange(c) {
    if (!B.inUse(c)) return null;
    if (c.rx_mode > MODE_LAST || c.tx_mode > MODE_LAST) return 'mode';
    if (c.tone_d12 > TONE_LAST || c.tone_d13 > TONE_LAST) return 'tone';
    return [c.rx_hz, c.tx_hz].some(f => f < HZ_FIRST || f > HZ_LAST) ? 'frequency' : null;
  }
  // A backup's channels, decoded from the bytes to write and checked: numbers 0-999, each once, both raw fields 24
  // bytes, nothing shown that the bytes don't hold, nothing out of range.
  function channelsOf(file) {
    const seen = new Set(), chans = file.channels.map(B.decoded);
    for (const c of chans) {
      if (seen.has(c.n)) throw new Error('The backup lists channel ' + c.n + ' twice.');
      const what = outOfRange(c);
      if (what) throw new Error('The backup\'s channel ' + c.n + ' has a ' + what + ' out of range, so the file is refused. Nothing was written.');
      seen.add(c.n);
    }
    return chans.sort((x, y) => x.n - y.n);
  }

  // What would change: channels whose 0x41 or 0x44 bytes differ (0x44 only up to 255), DMR fields above 255 that
  // differ (left as they are), slots empty in the backup that differ on the radio (skipped: clearing a stock channel
  // is not proven), and settings that differ (not written). The region is never written; the backup's is named.
  function plan(file, before) {
    const now = new Map(before.channels.map(c => [c.n, c]));
    const chans = [], dmrLeft = [], skipped = [], settings = [];
    for (const c of channelsOf(file)) {
      const b = now.get(c.n);
      const w40 = !b || b.raw41 !== c.raw41, d44 = !b || b.raw44 !== c.raw44;
      if (!B.inUse(c)) { if (w40 || d44) skipped.push(c.n); continue; }
      const w43 = d44 && c.n <= DMR_LAST;
      if (d44 && !w43) dmrLeft.push(c.n);
      if (w40 || w43) chans.push({ c, b, w40, w43 });
    }
    for (const k of Object.keys(file.settings)) if (file.settings[k] !== before.settings[k]) settings.push(k);
    const r = file.region && Number.isInteger(file.region.value) ? file.region : null;
    const region = r ? { name: B.REGIONS[r.value] || String(r.value), same: before.region.value === r.value } : null;
    return { chans, dmrLeft, skipped, settings, region };
  }

  // What the stock CAT gives to tell a stock radio from one on OpenPMR, and the stock version: nothing. OpenPMR
  // answers every read on stockbackup.js's list (0x53, 0x54, 0x2E, 0x41, 0x44: firmware/cat/cat_dispatch.c), 0x53
  // with the same model byte, and no read reports a version.
  const KIND = 'This page can\'t tell a stock radio from one on OpenPMR, or read the stock version: the radio answers ' +
    'the reads it uses the same way on both. Check the radio\'s About page before you start.';

  // Writes backup `file` (as openBackup returns it) to the radio on `link` (a StockLink). opts: saveBefore(doc), a
  // promise that resolves once the "before" file is saved or the person chose to go on without it (required);
  // progress({ step: 'before' | 'write', done, total }); now() for the before file. Returns what was done; throws a
  // StockError with .done (channels written and read back) and .before (the before file, once read).
  async function restore(link, file, opts) {
    opts = opts || {};
    const progress = opts.progress || (() => {});
    if (typeof opts.saveBefore !== 'function') throw new Error('The page must save a backup of the radio first.');
    if (!file || !file.model || !Number.isInteger(file.model.id)) throw new Error('This file is not a stock backup.');
    const chans = channelsOf(file);
    const id = (await link.read(0x53))[0];
    if (id !== file.model.id) {
      throw new StockError('model', 'This radio reports model ' + (B.MODELS[id] || 'number ' + id) + ', but the backup is from a ' +
        (B.MODELS[file.model.id] || 'model number ' + file.model.id) + '. Nothing was written.');
    }
    const count = Math.max(chans.length ? chans[chans.length - 1].n + 1 : 0, 1);
    const before = await B.backup(link, { count, now: opts.now, stockVersion: null,
      note: 'Partial: channels 0-' + (count - 1) + ' only, read by "Put a backup back" just before it wrote. The radio\'s ' +
        'stock version is not known: the stock CAT does not report it.',
      progress: (d, t) => progress({ step: 'before', done: d, total: t }) });
    await opts.saveBefore(before);
    const p = plan(file, before), done = [];
    const stop = (e, n) => {
      const err = e instanceof StockError ? e : new StockError('stopped', e.message);
      err.message = err.message + ' Stopped at channel ' + n + (err.code === 'mismatch'
        ? ', which was written before the stop: the radio now holds it as it read back, not as in the backup or the before file.'
        : ', which was sent before the stop and may have been written: the radio may hold it neither as in the backup nor as in the before file.') + ' Channels written and read back before it: ' + done.length + '. ' +
        'When the stock saves written channels from memory to its channel store is not proven yet: until the power-off ' +
        'steps are checked, change and save nothing on the radio. The before file (partial) holds channels 0-' + (count - 1) +
        ' as they were, and it goes back the same unproven way.';
      err.done = done; err.before = before; return err;
    };
    for (let i = 0; i < p.chans.length; i++) {
      const { c, b, w40, w43 } = p.chans[i];
      try {
        if (w40) await put(link, 0x40, c.n, c.raw41);
        if (w43) await put(link, 0x43, c.n, c.raw44);
        const a = B.hex((await link.read(0x41, c.n)).subarray(2)), d = B.hex((await link.read(0x44, c.n)).subarray(2));
        const want41 = c.raw41, want44 = c.n <= DMR_LAST ? c.raw44 : (b ? b.raw44 : d);
        const bad = differs(want41, a, PARTS41).concat(want44 !== d ? ['DMR fields'] : []);
        if (bad.length) throw new StockError('mismatch', 'Channel ' + c.n + ' read back with its ' + bad.join(', ') + ' not as written.');
      } catch (e) { throw stop(e, c.n); }
      done.push(c.n);
      progress({ step: 'write', done: i + 1, total: p.chans.length });
    }
    return { channels: done, dmrLeft: p.dmrLeft, skipped: p.skipped, settingsLeft: p.settings, region: p.region, before };
  }

  const list = a => a.slice(0, 20).join(', ') + (a.length > 20 ? ', ...' : '');
  // The result in lines for the page.
  function summary(r) {
    const lines = [r.channels.length ? 'Channels written and read back: ' + r.channels.length + ' (' + list(r.channels) + ')'
      : 'Channels: all already matched the backup; none written.'];
    if (r.skipped && r.skipped.length) lines.push('Skipped, empty in the backup but not on the radio (clearing a stock channel is not proven yet): ' + list(r.skipped));
    if (r.dmrLeft.length) lines.push('DMR fields left as they are on channels above 255 (the stock can\'t take them there): ' + r.dmrLeft.join(', '));
    if (r.region) lines.push(r.region.same ? 'Region: not written; the radio\'s is the backup\'s, ' + r.region.name + '.'
      : 'Region: not written. The backup\'s is ' + r.region.name + '; set it on the radio by hand if you want it.');
    if (r.settingsLeft.length) lines.push('Settings that differ, not written (this page doesn\'t write settings yet): ' + r.settingsLeft.join(', '));
    lines.push(KIND);
    lines.push('Turn the radio off with its power key, not by pulling its power: the stock keeps written channels in ' +
      'memory until its next save of its channel store.');
    return lines;
  }

  const api = { WRITES, SETTERS, DMR_LAST, KIND, request, check: channelsOf, plan, restore, summary };
  Object.freeze(api);
  root.StockRestore = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
