/* Firmware update over the USB cable through the STM32H7's ROM updater: DFU 1.1 requests and ST's DfuSe commands
 * (set address, sector erase, read, write, leave) over WebUSB. Our own code, from the USB DFU 1.1 class spec, ST's
 * AN3156 (DfuSe commands) and RM0433 (the flash's sectors); see docs/reports/usb-cable.md.
 *
 * Hard rules, checked here and in test/dfu.test.js against a mock device:
 * - only the alt setting named "@Internal Flash" is ever selected; never the option bytes or any other;
 * - its memory-layout string must read 16 sectors of 128 KB from 0x08000000, readable, erasable and writable;
 * - every erase, write and read lies in 0x08020000-0x0813FFFF (sectors 1-9): never sector 0, never sectors 10-15;
 * - no mass erase (0x41 alone) and no read-unprotect (0x92): only 0x21 and 0x41 with an address go out;
 * - the image passes tools/make-update.py's checks before anything is erased;
 * - sectors 1-9 are read back (the backup) before the first erase; the vector table is written last;
 *   the radio leaves the updater only after the read-back matches. No outside code. */
(function (root) {
  'use strict';
  const VID = 0x0483, PID = 0xDF11;
  // the image checks, the backups' verdicts and their store: web/fwimage.js, shared with the serial update
  const I = root.PmrImage || require('./fwimage.js');
  const { FLASH, SECTOR, APP_BASE, APP_END, FLASH_WORD, SP_LOW, SP_HIGH, BOOT_MAX, hex, sectorOf, checkImage, heldSectors,
    firstDiff, backupVerdict, planBackups, pruneBackups, memoryStore, openStore, backupName } = I;
  const SECTORS = 16;
  const REQ = { DETACH: 0, DNLOAD: 1, UPLOAD: 2, GETSTATUS: 3, CLRSTATUS: 4, GETSTATE: 5, ABORT: 6 };
  const ST = { appIDLE: 0, appDETACH: 1, dfuIDLE: 2, DNLOAD_SYNC: 3, DNBUSY: 4, DNLOAD_IDLE: 5, MANIFEST_SYNC: 6,
    MANIFEST: 7, MANIFEST_WAIT_RESET: 8, UPLOAD_IDLE: 9, dfuERROR: 10 };
  const STATUS = ['OK', 'target error', 'file error', 'write error', 'erase error', 'erase check error', 'program error',
    'verify error', 'address error', 'not done', 'firmware error', 'vendor error', 'USB reset', 'power-on reset',
    'unknown error', 'stalled request'];
  const CMD = { SET_ADDRESS: 0x21, ERASE: 0x41 };            // the only two commands this file sends


  // The flash's state after a failure, and the way back, by how far the write got.
  const RECOVER = 'To recover: with the radio still in its updater, connect again and write the backup file, or ' +
    'write the update again. If the updater is gone, use the stock file on a USB stick (docs/install.md).';
  const STATE = {
    none: 'Nothing on the radio has changed.',
    erased: 'Some of sectors 1-9 are erased or part written, and the vector table is blank (or, if the first erase ' +
      'failed, still the old one with the old image whole), so the radio\'s bootloader will not start a half-written image.',
    vectors: 'The rest of the image is written and read back the same, but the vector table\'s write or read-back ' +
      'failed, so it may be part written. Leave the radio in its updater; do not restart it into this image.',
    marked: 'A write started earlier on this radio didn\'t finish (this browser keeps its "write started" mark), so ' +
      'sectors 1-9 may be erased or part written. Leave the radio in its updater; do not restart it into what is there.',
    written: 'The new image is written and read back the same; only the restart failed. Turn the radio off and on ' +
      'to start it.',
  };
  class DfuError extends Error {
    constructor(msg, phase) {
      super(msg);
      this.phase = phase || 'none';
      this.state = STATE[this.phase];
      this.recover = this.phase === 'none' || this.phase === 'written' ? '' : RECOVER;
    }
  }

  // ---- the DfuSe memory-layout string: "@Internal Flash  /0x08000000/16*128Kg" ----
  const MAX_COUNT = 1024;   // sectors in one "count*size": the text comes from the device, so it is checked before a list is made from it
  function parseLayout(name) {
    const m = /^@([^/]*?)\s*\/(.*)$/.exec(String(name || '').trim());
    if (!m) throw new DfuError('not a DfuSe layout string: "' + name + '"');
    const out = { name: m[1].trim(), regions: [] };
    const parts = m[2].split('/');
    if (parts.length % 2) throw new DfuError('layout string has an address with no sectors: "' + name + '"');
    for (let i = 0; i < parts.length; i += 2) {
      if (!/^\s*0x[0-9a-f]{1,8}\s*$/i.test(parts[i])) throw new DfuError('bad address in layout: "' + parts[i] + '"');
      let addr = parseInt(parts[i], 16);
      const sectors = [];
      for (const seg of parts[i + 1].split(',')) {
        const s = /^\s*(\d+)\s*\*\s*(\d+)\s*([ BKM]?)([a-g])\s*$/i.exec(seg);
        if (!s) throw new DfuError('bad sector list in layout: "' + seg + '"');
        if (+s[1] > MAX_COUNT) throw new DfuError('the layout lists ' + s[1].slice(0, 12) + ' sectors in a row, more than any flash this page knows');
        const size = +s[2] * ({ K: 1024, M: 1048576 }[s[3].toUpperCase()] || 1), type = s[4].toLowerCase().charCodeAt(0) - 96;
        for (let n = 0; n < +s[1]; n++, addr += size)
          sectors.push({ addr, size, read: !!(type & 1), erase: !!(type & 2), write: !!(type & 4) });
      }
      out.regions.push({ addr: parseInt(parts[i], 16), sectors });
    }
    return out;
  }
  // the cross-check: refuse unless the device's flash is the 16 x 128 KB the guards assume
  function checkLayout(layout) {
    const errs = [];
    if (!/^internal flash$/i.test(layout.name)) errs.push('alt setting is "' + layout.name + '", not internal flash');
    if (layout.regions.length !== 1) errs.push(layout.regions.length + ' regions, expected one');
    const r = layout.regions[0] || { addr: 0, sectors: [] };
    if (r.addr !== FLASH) errs.push('flash starts at ' + hex(r.addr) + ', expected ' + hex(FLASH));
    if (r.sectors.length !== SECTORS) errs.push(r.sectors.length + ' sectors, expected ' + SECTORS);
    r.sectors.forEach((s, i) => {
      if (s.size !== SECTOR || s.addr !== FLASH + i * SECTOR) errs.push('sector ' + i + ' is ' + s.size + ' bytes at ' + hex(s.addr) + ', expected 128 KB');
      else if (i >= 1 && i <= 9 && !(s.read && s.erase && s.write)) errs.push('sector ' + i + ' is not readable, erasable and writable');
    });
    if (errs.length) throw new DfuError('The updater\'s flash layout is not the one this page knows, so it stops here: ' + errs.join('; ') + '.');
    return true;
  }

  // ---- descriptors: interfaces, their names and the DFU functional descriptor ----
  function parseConfig(dv) {
    const alts = []; let func = null;
    for (let i = 0; i + 2 <= dv.byteLength;) {
      const len = dv.getUint8(i), type = dv.getUint8(i + 1);
      if (len < 2) break;
      if (type === 4 && len >= 9) alts.push({ iface: dv.getUint8(i + 2), alt: dv.getUint8(i + 3), cls: dv.getUint8(i + 5),
        sub: dv.getUint8(i + 6), iName: dv.getUint8(i + 8) });
      if (type === 0x21 && len >= 7) func = { attrs: dv.getUint8(i + 2), transferSize: dv.getUint16(i + 5, true),
        version: len >= 9 ? dv.getUint16(i + 7, true) : 0 };
      i += len;
    }
    return { alts, func };
  }

  const delay = ms => new Promise(r => setTimeout(r, ms));
  function withTimeout(p, ms, what) {
    let t;
    return Promise.race([p, new Promise((_, bad) => { t = setTimeout(() => bad(new Error(what + ': no answer in ' + ms + ' ms')), ms); })])
      .finally(() => clearTimeout(t));
  }

  class Dfu {
    // dev: a WebUSB USBDevice (or the test's mock). opts: sleep(ms), now(), xferTimeoutMs, busyCapMs
    constructor(dev, opts) {
      this.dev = dev;
      this.o = Object.assign({ sleep: delay, now: () => Date.now(), xferTimeoutMs: 5000, busyCapMs: 20000 }, opts || {});
      this.iface = null; this.alt = null; this.layout = null; this.transferSize = 0;
      this.backup = null; this.backupKept = false; this.verified = false; this.phase = 'none';
      this.serial = dev.serialNumber || null;               // ST's ROM derives one from the chip's id (a guess until device test 1)
    }

    async open() {
      const d = this.dev;
      if (!d.opened) await d.open();
      if (!d.configuration) await d.selectConfiguration(1);
      const raw = await this._in({ requestType: 'standard', recipient: 'device', request: 6, value: 0x0200, index: 0 }, 255);
      const cfg = parseConfig(raw);
      if (raw.byteLength >= 4 && raw.getUint16(2, true) > raw.byteLength) {
        const all = await this._in({ requestType: 'standard', recipient: 'device', request: 6, value: 0x0200, index: 0 }, raw.getUint16(2, true));
        Object.assign(cfg, parseConfig(all));
      }
      const dfuAlts = cfg.alts.filter(a => a.cls === 0xFE && a.sub === 0x01);
      const named = [];
      for (const a of dfuAlts) named.push(Object.assign({}, a, { name: await this._altName(a) }));
      const flash = named.filter(a => /^@\s*internal flash\b/i.test(a.name || ''));
      if (flash.length !== 1) throw new DfuError(flash.length ? 'more than one alt setting names internal flash' :
        'no "@Internal Flash" alt setting: this is not the chip\'s ROM updater, or not one this page knows');
      const pick = flash[0];
      const layout = parseLayout(pick.name);
      checkLayout(layout);
      // A block's address is the pointer plus (block - 2) times the device's own transfer size, so a missing or odd
      // one is refused, never guessed: a power of two from 32 to 32768 is whole 32-byte flash words, divides a
      // sector and sectors 1-9, and keeps block numbers inside 16 bits.
      const ts = (cfg.func || {}).transferSize;
      if (!(ts >= 32 && ts <= 32768 && (ts & (ts - 1)) === 0))
        throw new DfuError('The updater\'s transfer size is ' + (ts === undefined ? 'missing' : ts + ' bytes') +
          ', not a power of two from 32 to 32768, so it stops here.');
      await d.claimInterface(pick.iface);
      await d.selectAlternateInterface(pick.iface, pick.alt);
      this.iface = pick.iface; this.alt = pick.alt; this.layout = layout; this.altName = pick.name;
      this.transferSize = ts;
      await this.toIdle();
      return this;
    }
    async _altName(a) {
      const ifc = this.dev.configuration && this.dev.configuration.interfaces.find(i => i.interfaceNumber === a.iface);
      const alt = ifc && ifc.alternates.find(x => x.alternateSetting === a.alt);
      if (alt && alt.interfaceName) return alt.interfaceName;
      if (!a.iName) return '';
      const s = await this._in({ requestType: 'standard', recipient: 'device', request: 6, value: 0x0300 | a.iName, index: 0x0409 }, 255);
      let t = '';
      for (let i = 2; i + 1 < s.getUint8(0) && i + 1 < s.byteLength; i += 2) t += String.fromCharCode(s.getUint16(i, true));
      return t;
    }

    // ---- DFU 1.1 requests ----
    async _in(setup, len) {
      const r = await withTimeout(this.dev.controlTransferIn(setup, len), this.o.xferTimeoutMs, 'USB read');
      if (r.status !== 'ok') throw new DfuError('USB read ' + r.status, this.phase);
      return r.data;
    }
    async _out(setup, data) {
      const r = await withTimeout(this.dev.controlTransferOut(setup, data), this.o.xferTimeoutMs, 'USB write');
      if (r.status !== 'ok') throw new DfuError('USB write ' + r.status, this.phase);
    }
    _req(request, value) { return { requestType: 'class', recipient: 'interface', request, value: value || 0, index: this.iface }; }
    async getStatus() {
      const d = await this._in(this._req(REQ.GETSTATUS), 6);
      return { status: d.getUint8(0), poll: d.getUint8(1) | (d.getUint8(2) << 8) | (d.getUint8(3) << 16), state: d.getUint8(4) };
    }
    clrStatus() { return this._out(this._req(REQ.CLRSTATUS)); }
    abort() { return this._out(this._req(REQ.ABORT)); }
    async toIdle() {
      let s = await this.getStatus();
      if (s.state === ST.dfuERROR) { await this.clrStatus(); s = await this.getStatus(); }
      if (s.state !== ST.dfuIDLE) { await this.abort(); s = await this.getStatus(); }
      if (s.state !== ST.dfuIDLE) throw new DfuError('the updater would not go idle (state ' + s.state + ')', this.phase);
    }
    // poll after a DNLOAD until the device is done, capped; any error status stops the job
    async _wait(what, end) {
      const start = this.o.now();
      for (;;) {
        const s = await this.getStatus();
        if (s.status !== 0 || s.state === ST.dfuERROR)
          throw new DfuError(what + ' failed: ' + (STATUS[s.status] || 'status ' + s.status), this.phase);
        if (s.state !== ST.DNBUSY && s.state !== ST.DNLOAD_SYNC) {
          if (s.state !== end) throw new DfuError(what + ': unexpected state ' + s.state, this.phase);
          return;
        }
        if (this.o.now() - start > this.o.busyCapMs)
          throw new DfuError(what + ': the updater stayed busy for over ' + this.o.busyCapMs / 1000 + ' s', this.phase);
        // the device's poll timeout, but never past the cap: a huge bwPollTimeout must not hold the page
        await this.o.sleep(Math.max(Math.min(s.poll, this.o.busyCapMs - (this.o.now() - start)), 1));
      }
    }

    // ---- the guards: every DfuSe command and data block goes through these ----
    static inApp(addr, len) { return Number.isInteger(addr) && len > 0 && addr >= APP_BASE && addr + len <= APP_END; }
    async _command(cmd, addr) {
      if (cmd !== CMD.SET_ADDRESS && cmd !== CMD.ERASE) throw new DfuError('refused: DfuSe command ' + hex(cmd), this.phase);
      if (!Dfu.inApp(addr, 1)) throw new DfuError('refused: address ' + hex(addr) + ' outside sectors 1-9', this.phase);
      if (cmd === CMD.ERASE && (addr - FLASH) % SECTOR) throw new DfuError('refused: erase at ' + hex(addr) + ' is not a sector start', this.phase);
      const b = new Uint8Array([cmd, addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF]);
      await this._out(this._req(REQ.DNLOAD, 0), b);
      await this._wait(cmd === CMD.ERASE ? 'erase of sector ' + sectorOf(addr) : 'set address ' + hex(addr), ST.DNLOAD_IDLE);
    }
    async eraseSector(n) {
      if (!Number.isInteger(n) || n < 1 || n > 9) throw new DfuError('refused: erase of sector ' + n + ' (only 1-9)', this.phase);
      await this._command(CMD.ERASE, FLASH + n * SECTOR);
    }
    // read len bytes at addr over UPLOAD
    async read(addr, len, progress) {
      if (!Dfu.inApp(addr, len)) throw new DfuError('refused: read of ' + hex(addr) + '+' + len + ' outside sectors 1-9', this.phase);
      const out = new Uint8Array(len), ts = this.transferSize;
      await this.toIdle();
      await this._command(CMD.SET_ADDRESS, addr);
      await this.abort();                                   // back to dfuIDLE for UPLOAD
      for (let off = 0, block = 2; off < len; off += ts, block++) {
        const want = Math.min(ts, len - off);
        const d = await this._in(this._req(REQ.UPLOAD, block), want);
        if (d.byteLength !== want) throw new DfuError('read at ' + hex(addr + off) + ' gave ' + d.byteLength + ' bytes, not ' + want, this.phase);
        out.set(new Uint8Array(d.buffer, d.byteOffset, d.byteLength), off);
        if (progress) progress(off + want, len);
      }
      await this.abort();
      return out;
    }
    // write blocks [{addr, bytes}], all inside one transfer-size grid from base
    async _writeBlocks(base, blocks, progress) {
      const ts = this.transferSize;
      await this.toIdle();
      await this._command(CMD.SET_ADDRESS, base);
      let done = 0;
      for (const b of blocks) {
        if (!Dfu.inApp(b.addr, b.bytes.length) || (b.addr - base) % ts || b.bytes.length > ts)
          throw new DfuError('refused: write of ' + hex(b.addr) + '+' + b.bytes.length + ' outside sectors 1-9', this.phase);
        await this._out(this._req(REQ.DNLOAD, 2 + (b.addr - base) / ts), b.bytes);
        await this._wait('write at ' + hex(b.addr), ST.DNLOAD_IDLE);
        done += b.bytes.length;
        if (progress) progress(done);
      }
      await this.abort();
    }

    // ---- the job ----
    // 1. the backup: sectors 1-9 as they are now, kept by the caller (IndexedDB) before anything changes
    async takeBackup(progress) {
      this.phase = keepUnfinished(this.phase); this.backup = null; this.backupKept = false;
      this.held = null;
      try { this.backup = await this.read(APP_BASE, APP_END - APP_BASE, progress); } catch (e) {
        if (this.phase !== 'none') throw new DfuError('The radio did not give back all of sectors 1-9 (' + e.message + '), so ' +
          'there is no new backup. Nothing more was erased, but the flash is still part written from the write that ' +
          'didn\'t finish', this.phase);
        throw new DfuError('The radio did not give back all of sectors 1-9 (' + e.message + '), so there is no backup ' +
          'and nothing was erased. A read-protected chip refuses reads this way.');
      }
      this.held = heldSectors(this.backup);
      return this.backup;
    }
    // After a write that didn't finish (the store's mark), a startable backup kept from before stands in for a fresh
    // one: a backup read now would hold the part-written flash. Only a whole, startable copy of sectors 1-9.
    useKeptBackup(bytes) {
      const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0);
      if (!backupVerdict(b).bootable) throw new DfuError('refused: the kept backup is not a whole, startable copy of sectors 1-9');
      this.backup = b; this.backupKept = true;
      this.held = new Array(10).fill(true);                // the flash is part written: any of 1-9 may hold data
    }
    // After a reconnect, the page's "write started" mark stands for the flash's state (a new Dfu starts at 'none'): the
    // page calls this, and restart() stays refused until a whole write reads back the same.
    markUnfinished() { if (keepUnfinished(this.phase) === 'none') this.phase = 'marked'; }
    // 2. erase what the image covers, write all but the vector block, read back, vectors last, read back
    // hooks.started runs before the first erase (the caller's "write started" mark), hooks.verified after the vector
    // table reads back the same (the mark cleared); a failure in started stops the job with nothing erased.
    async write(image, progress, hooks) {
      const chk = checkImage(image, APP_END);             // the ROM updater path stays in 1-9
      this.phase = keepUnfinished(this.phase); this.verified = false;
      if (!chk.ok) throw new DfuError('The image is refused: ' + chk.errs.join('; ') + '.', this.phase);
      if (!this.backup || this.backup.length !== APP_END - APP_BASE) throw new DfuError('refused: no backup of sectors 1-9 taken on this connection', this.phase);
      // whole transfer blocks only (0xFF past the image), so no block's address can depend on its length
      const ts = this.transferSize, p = progress || (() => {});
      const img = new Uint8Array(Math.ceil(chk.padded.length / ts) * ts).fill(0xFF);
      img.set(chk.padded);
      const last = chk.info.lastSector, h = hooks || {};
      // erase the image's sectors, and past them every sector of 1-9 that still holds data (from the backup, and
      // what this connection has written since), so 1-9 end up as the file with 0xFF past it; blank ones are left
      const held = this.held || new Array(10).fill(true);
      const erase = [];
      for (let n = 1; n <= 9; n++) if (n <= last || held[n]) erase.push(n);
      const end = Math.max(img.length, erase[erase.length - 1] * SECTOR);   // the read-back covers every erased sector
      const want = new Uint8Array(end).fill(0xFF);
      want.set(img);
      if (h.started) {
        try { await h.started(); } catch (e) { throw new DfuError('the "write started" mark could not be kept (' + e.message + '), so nothing was erased', this.phase); }
      }
      try {
        this.phase = 'erased';                              // from the first erase on, the flash has changed
        for (const n of erase) held[n] = true;              // unknown until the read-back matches
        this.held = held;
        for (let i = 0; i < erase.length; i++) {
          await this.eraseSector(erase[i]);
          p({ step: 'erase', done: i + 1, total: erase.length });
        }
        const body = [];
        for (let off = ts; off < img.length; off += ts) {
          const bytes = img.subarray(off, Math.min(off + ts, img.length));
          if (bytes.some(x => x !== 0xFF)) body.push({ addr: APP_BASE + off, bytes });   // erased flash reads 0xFF already
        }
        const bodyLen = body.reduce((s, b) => s + b.bytes.length, 0);
        if (body.length) await this._writeBlocks(APP_BASE, body, done => p({ step: 'write', done, total: bodyLen }));
        if (want.length > ts) {
          const back = await this.read(APP_BASE + ts, want.length - ts, (d, t) => p({ step: 'verify', done: d, total: t }));
          const bad = firstDiff(back, want.subarray(ts));
          if (bad >= 0) throw new DfuError('read-back differs at ' + hex(APP_BASE + ts + bad) + ', before the vector table was written', this.phase);
        }
        const vec = img.subarray(0, Math.min(ts, img.length));
        this.phase = 'vectors';                             // from here the vector table may be part written
        await this._writeBlocks(APP_BASE, [{ addr: APP_BASE, bytes: vec }], done => p({ step: 'vectors', done, total: vec.length }));
        const vback = await this.read(APP_BASE, vec.length);
        const bad = firstDiff(vback, vec);
        if (bad >= 0) throw new DfuError('read-back of the vector table differs at ' + hex(APP_BASE + bad), this.phase);
        this.verified = true; this.phase = 'none';
        const now = heldSectors(want);
        for (const n of erase) held[n] = now[n];
      } catch (e) {
        if (e instanceof DfuError) { if (e.phase === 'none' && this.phase !== 'none') throw new DfuError(e.message, this.phase); throw e; }
        throw new DfuError(e.message, this.phase);
      }
      if (h.verified) { try { await h.verified(); } catch (e) { /* the mark stays: the next connect warns, the safe side */ } }
      return { bytes: img.length, sectors: last, erased: erase };
    }
    // 3. leave: only after a matching read-back. Points the updater at 0x08000000 (the bootloader, which then starts
    // the image) and sends the zero-length DNLOAD; nothing is erased or written there.
    async leave() {
      if (!this.verified) throw new DfuError('refused: leave before the read-back matched', this.phase);
      this.phase = 'written';                               // a failure from here leaves a whole, verified image
      try { await this._leave(); } catch (e) { throw new DfuError('the restart failed: ' + e.message, 'written'); }
      this.verified = false; this.phase = 'none';
    }
    // restart without writing: the same leave, refused after a write that didn't finish, on this connection or (the
    // mark, through markUnfinished) an earlier one
    async restart() {
      if (this.phase !== 'none') throw new DfuError(this.phase === 'marked' ? 'refused: a write started earlier on this ' +
        'radio didn\'t finish' : 'refused: a write on this connection didn\'t finish', this.phase);
      try { await this._leave(); } catch (e) { throw new DfuError('the restart failed: ' + e.message); }
    }
    async _leave() {
      await this.toIdle();
      const b = new Uint8Array([CMD.SET_ADDRESS, 0x00, 0x00, 0x00, 0x08]);
      await this._out(this._req(REQ.DNLOAD, 0), b);
      await this._wait('set address for leave', ST.DNLOAD_IDLE);
      await this._out(this._req(REQ.DNLOAD, 0), new Uint8Array(0));
      try { await this.getStatus(); } catch (e) { /* the chip resets out of the updater here */ }
    }
  }
  // A write that didn't finish (erased, the vectors part written, or marked from an earlier connection) stays the flash's state until a
  // write reads back the same: a refused retry or a new backup doesn't make it 'none', so restart() stays refused.
  function keepUnfinished(phase) { return phase === 'erased' || phase === 'vectors' || phase === 'marked' ? phase : 'none'; }
  // The radio's own way into this updater, over its usual link (docs/protocol.md 0xB6 FW_UPDATE, 0xB7 FW_UPDATE_STATE)
  const FW_UPDATE = 0xB6, FW_UPDATE_STATE = 0xB7;
  const UPDATER_REASON = { 1: 'it is transmitting', 2: 'a TX request is waiting', 3: 'its battery is under the low-battery warning level' };
  function updaterWords(f) {
    if (f.answer === 0) return 'The radio shows a confirm: press \u25B6 on the radio within 30 s, then connect to the updater here.';
    if (f.answer === 1) return 'A confirm is already up on the radio: press \u25B6 there, then connect to the updater here.';
    if (f.answer === 2) return 'The radio refused to restart into its updater: ' +
      (UPDATER_REASON[f.reason] || 'reason ' + f.reason + ', which this page doesn\'t know') + '.';
    return 'The radio gave an answer this page doesn\'t know (' + f.answer + '). Nothing was sent to the updater.';
  }
  // session: link.js's Session (request(type, fields, replies) resolves with the answer's fields). writing: the page
  // shows a write in progress, so nothing is sent.
  // One FW_UPDATE out per session: a second ask before its answer (or its time-out) sends nothing.
  const asking = new WeakSet();
  async function askUpdater(session, writing) {
    if (writing) throw new Error('A write is in progress: the radio stays where it is until the page says it\'s done.');
    if (asking.has(session)) throw new Error('Already asked: waiting for the radio\'s answer.');
    asking.add(session);
    try {
      const f = await session.request(FW_UPDATE, {}, [FW_UPDATE_STATE]);
      return { ok: f.answer === 0, words: updaterWords(f) };
    } finally { asking.delete(session); }
  }

  const api = { VID, PID, FLASH, SECTOR, APP_BASE, APP_END, REQ, ST, STATUS, CMD, STATE, RECOVER, DfuError, Dfu,
    checkImage, parseLayout, checkLayout, parseConfig, memoryStore, openStore, backupName, hex, backupVerdict, planBackups,
    pruneBackups, FW_UPDATE, FW_UPDATE_STATE, updaterWords, askUpdater };
  root.PmrDfu = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
