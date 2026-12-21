/* The firmware image and the backups for the serial update (serial-update.js, update-ui.js) and the firmware choice
 * (fwlib-ui.js): tools/make-update.py's image checks, the check of the firmware that ships with the app, the backups'
 * verdicts, which backups the page offers and keeps, and the store (IndexedDB) with the "write started" mark. Pure:
 * no device, no USB. */
(function (root) {
  'use strict';
  const FLASH = 0x08000000, SECTOR = 0x20000;
  const APP_BASE = 0x08020000, APP_END = 0x08140000;       // sectors 1-9; 10-11 our store, 14-15 the unit's
  const FLASH_WORD = 32;
  const SP_LOW = 0x24000000, SP_HIGH = 0x24100000;           // the bootloader's stack check, strictly inside
  const BOOT_MAX = 0x1E0000;
  const hex = n => '0x' + (n >>> 0).toString(16).padStart(8, '0').toUpperCase();
  const sectorOf = a => Math.floor((a - FLASH) / SECTOR);


  // ---- the image: tools/make-update.py's checks, ported ----
  function checkImage(bytes) {
    const img = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0);
    const errs = [], info = { size: img.length };
    if (img.length < 8) return { ok: false, padded: img, errs: ['image too short for a vector table (' + img.length + ' bytes)'], info };
    const dv = new DataView(img.buffer, img.byteOffset, img.byteLength);
    const sp = dv.getUint32(0, true), reset = dv.getUint32(4, true);
    info.sp = sp; info.reset = reset;
    const pad = (FLASH_WORD - img.length % FLASH_WORD) % FLASH_WORD;
    const padded = new Uint8Array(img.length + pad).fill(0xFF);
    padded.set(img);
    // Trailing sectors left blank (0xFF), as in a backup file's unused ones, are cut: only the used sectors are
    // written. Sectors past them that still hold data on the radio are erased by write(), so 1-9 end up as the file.
    let used = padded.length;
    while (used > 0 && padded[used - 1] === 0xFF) used--;
    const keep = Math.min(padded.length, Math.max(SECTOR, Math.ceil(used / SECTOR) * SECTOR));
    info.blankTail = padded.length - keep;
    if (!(sp > SP_LOW && sp < SP_HIGH)) errs.push('stack pointer ' + hex(sp) + ' outside ' + hex(SP_LOW) + '-' + hex(SP_HIGH));
    if (!(reset & 1)) errs.push('reset vector ' + hex(reset) + ' is not a Thumb address');
    else if (!((reset & ~1) >>> 0 >= APP_BASE && ((reset & ~1) >>> 0) < APP_BASE + Math.min(img.length, keep)))
      errs.push('reset vector ' + hex(reset) + ' outside the image (' + hex(APP_BASE) + '-' + hex(APP_BASE + Math.min(img.length, keep)) + ')');
    if (APP_BASE + padded.length > APP_END || padded.length > BOOT_MAX)
      errs.push('image of ' + padded.length + ' bytes ends at ' + hex(APP_BASE + padded.length) + ', past sector 9 (' + hex(APP_END) + ')');
    info.lastSector = sectorOf(APP_BASE + Math.max(keep, 1) - 1);
    return { ok: errs.length === 0, padded: padded.subarray(0, keep), errs, info };
  }

  // which of sectors 1-9 hold anything but 0xFF, from bytes that start at sector 1 (index n: sector n)
  function heldSectors(bytes) {
    const h = new Array(10).fill(false);
    for (let n = 1; n <= 9; n++) {
      const s = bytes.subarray((n - 1) * SECTOR, n * SECTOR);
      h[n] = s.some(x => x !== 0xFF);
    }
    return h;
  }
  function firstDiff(a, b) {
    if (a.length !== b.length) return Math.min(a.length, b.length);
    for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return i;
    return -1;
  }

  // ---- backup verdicts: the image checks on sectors 1-9 ----
  function backupVerdict(bytes, afterFailedWrite) {
    const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0);
    if (b.length !== APP_END - APP_BASE) return { bootable: false, why: 'not a whole copy of sectors 1-9' };
    if (afterFailedWrite) return { bootable: false, why: 'read after a write that didn\'t finish, so it holds part-written flash' };
    const c = checkImage(b);
    if (c.ok) return { bootable: true, why: 'holds a startable image' };
    return { bootable: false, why: b.subarray(0, 8).every(x => x === 0xFF) ? 'the vector table is erased' :
      'the vector table is not a startable one (' + c.errs.join('; ') + ')' };
  }
  const withVerdict = r => (typeof r.bootable === 'boolean' ? r : Object.assign({}, r, backupVerdict(r.bytes)));
  // What the page offers: the newest startable backup of this radio first, then its others, newest first, then the
  // ones from another radio (or one that gave no serial number). With no serial known, every backup counts as this radio's.
  function planBackups(records, serial) {
    const rs = records.map(withVerdict).sort((a, b) => b.time - a.time);
    const mine = serial ? rs.filter(r => r.serial === serial) : rs;
    const foreign = serial ? rs.filter(r => r.serial !== serial) : [];
    const offer = mine.find(r => r.bootable) || null;
    return { offer, others: mine.filter(r => r !== offer), foreign };
  }
  // Ids to drop: keep the newest 3 startable backups of each radio (by USB serial number; those without one are one
  // group), the newest 2 not-startable ones across all radios, and always `keepId`, the backup from before a write
  // that didn't finish (the "write started" mark's).
  function pruneBackups(records, keepId) {
    const drop = [], seen = new Map();
    let broken = 0;
    for (const r of records.map(withVerdict).sort((a, b) => b.time - a.time)) {
      const keep = r.bootable ? (seen.set(r.serial || '', (seen.get(r.serial || '') || 0) + 1).get(r.serial || '') <= 3) : ++broken <= 2;
      if (!keep && r.id !== keepId) drop.push(r.id);
    }
    return drop;
  }

  // ---- backups and the "write started" mark in the browser (IndexedDB), or in memory with a warning ----
  function memoryStore() {
    const rows = []; let id = 1, mark = null;
    return { persistent: false, add: r => { rows.push(Object.assign({ id: id }, r)); return Promise.resolve(id++); },
      all: () => Promise.resolve(rows.slice()),
      remove: k => { const i = rows.findIndex(r => r.id === k); if (i >= 0) rows.splice(i, 1); return Promise.resolve(); },
      getMark: () => Promise.resolve(mark), setMark: m => { mark = Object.assign({}, m); return Promise.resolve(); },
      clearMark: () => { mark = null; return Promise.resolve(); } };
  }
  function openStore(idb) {
    if (!idb) return Promise.resolve(memoryStore());
    return new Promise(res => {
      const q = idb.open('pmr171-dfu', 2);
      q.onupgradeneeded = () => {
        const db = q.result;
        if (!db.objectStoreNames.contains('backups')) db.createObjectStore('backups', { keyPath: 'id', autoIncrement: true });
        if (!db.objectStoreNames.contains('marks')) db.createObjectStore('marks');
      };
      q.onerror = () => res(memoryStore());
      q.onsuccess = () => {
        const db = q.result;
        const run = (mode, fn, name) => new Promise((ok, bad) => {
          const t = db.transaction(name || 'backups', mode), r = fn(t.objectStore(name || 'backups'));
          t.oncomplete = () => ok(r.result); t.onerror = () => bad(t.error); t.onabort = () => bad(t.error);
        });
        res({ persistent: true, add: rec => run('readwrite', s => s.add(rec)), all: () => run('readonly', s => s.getAll()),
          remove: k => run('readwrite', s => s.delete(k)),
          getMark: () => run('readonly', s => s.get('write'), 'marks').then(m => m || null),
          setMark: m => run('readwrite', s => s.put(m, 'write'), 'marks'),
          clearMark: () => run('readwrite', s => s.delete('write'), 'marks') });
      };
    });
  }
  // a backup's file name, from its UTC time
  function backupName(date) {
    return 'pmr171-backup-' + date.toISOString().replace(/[-:]/g, '').replace(/\.\d+Z$/, 'Z') + '.bin';
  }

  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;          // node without a global crypto (the tests)
  }
  async function sha256(bytes) {
    const h = new Uint8Array(await subtle().digest('SHA-256', bytes));
    return Array.from(h, b => b.toString(16).padStart(2, '0')).join('');
  }

  // The firmware in the app's own folder (firmware/manifest.json and the file it names): the manifest's size and
  // SHA-256 first, then checkImage. ok only when all pass; img is the padded image to write.
  const FILE_NAME = /^[A-Za-z0-9][A-Za-z0-9._-]*\.bin$/;
  function manifestFile(m) { return m && typeof m.file === 'string' && FILE_NAME.test(m.file) ? m.file : null; }
  async function checkBuiltIn(D, m, bytes) {
    if (!m || typeof m.version !== 'string' || !m.version || !Number.isInteger(m.size) || m.size <= 0 ||
        typeof m.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(m.sha256) || !manifestFile(m))
      return { ok: false, errs: ['The description of the firmware that came with this app is incomplete.'], label: null, img: null };
    const label = (typeof m.name === 'string' && m.name ? m.name : 'OpenPMR') + ' ' + m.version;
    const errs = [];
    if (!bytes || bytes.length !== m.size) errs.push('The firmware file that came with this app is ' + (bytes ? bytes.length : 0) +
      ' bytes, not the ' + m.size + ' its description gives.');
    else if (await sha256(bytes) !== m.sha256) errs.push('The firmware file that came with this app is damaged: its checksum doesn\'t match.');
    let c = null;
    if (!errs.length) { c = D.checkImage(bytes); errs.push(...c.errs); }
    const ok = !errs.length && !!c && c.ok;
    return { ok, errs, label, img: ok ? c.padded : null, info: c ? c.info : null,
      release: typeof m.release === 'string' ? m.release : undefined, model: m.model, variant: m.variant };
  }

  const api = { FLASH, SECTOR, APP_BASE, APP_END, FLASH_WORD, SP_LOW, SP_HIGH, BOOT_MAX, hex, sectorOf, checkImage,
    heldSectors, firstDiff, backupVerdict, planBackups, pruneBackups, memoryStore, openStore, backupName,
    sha256, manifestFile, checkBuiltIn };
  root.PmrImage = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
