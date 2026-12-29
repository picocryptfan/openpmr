/* The firmware image and the backups, for the update over the app's link (serial-update.js) and its page (update-ui.js):
 * tools/make-update.py's image checks, the check of the firmware that came with the app, the backups' verdicts, which
 * backups the page offers and keeps, and the store (IndexedDB) with the "write started" mark. Pure: no device, no USB. */
(function (root) {
  'use strict';
  const FLASH = 0x08000000, SECTOR = 0x20000;
  const APP_BASE = 0x08020000, APP_END = 0x08140000;       // sectors 1-9; 10-11 our store, 14-15 the unit's
  const APP_END_11 = 0x08180000;                            // sectors 1-11: a radio that reports bit 31 (layout-11-2)
  const FLASH_WORD = 32;
  const SP_LOW = 0x24000000, SP_HIGH = 0x24100000;           // the bootloader's stack check, strictly inside
  const BOOT_MAX = 0x1E0000;
  const hex = n => '0x' + (n >>> 0).toString(16).padStart(8, '0').toUpperCase();
  const sectorOf = a => Math.floor((a - FLASH) / SECTOR);


  // tools/test-images.txt, copied (the page ships without it): the test images, by probe only, never sent, and what the
  // refusal says
  const TEST_IMAGES = [
    ['PMR171 CRASH TEST IMAGE', 'the crash test image: it stops at start-up on purpose'],
    ['PMR171 UNKNOWN BOARD TEST IMAGE', 'the unknown-board test image: receive only on every radio, never a release'],
    ['PMR171 VUHF BENCH TEST IMAGE', 'the V/UHF bench image: it keys 2 m and 70 cm on one bench only, never a release'],
    ['PMR171 DEV BIAS TEST IMAGE', 'the bias test image: it can raise the transmitter\'s bias on 10 and 17 m, for one bench only, never a release'],
  ];
  function hasText(img, text) {
    const t = Array.from(text, c => c.charCodeAt(0));
    for (let i = img.indexOf(t[0]); i >= 0; i = img.indexOf(t[0], i + 1)) if (t.every((c, k) => img[i + k] === c)) return true;
    return false;
  }
  // layout-11: a copy of 1-9 or 1-11 that holds only the first part of a firmware past sector 9; '' for any other file. Its
  // sector 9 is full to the end, and sector 10 isn't in it or is blank (the updater gives out 10-11 as blank).
  function partOnly(b) {
    const nine = APP_END - APP_BASE, wide = b.length === APP_END_11 - APP_BASE;
    if ((b.length !== nine && !wide) || b.subarray(nine - FLASH_WORD, nine).every(x => x === 0xFF)) return '';
    if (!wide) return 'the firmware goes on past sector 9, so this is only part of it';
    return b.subarray(nine).every(x => x === 0xFF) ? 'the firmware goes on past sector 9, and the radio gave sectors 10-11 as blank' : '';
  }

  // A file cut short, as tools/image_sum.py says it: an image since 1.0-beta1-test.16 holds a record in its first sector
  // ("OPMIMSUM", then its two pieces' start and end: firmware/imgsum/imgsum.h). '' for a whole one, and for an image
  // with no record (older releases, the stock's), which holds nothing to go by.
  function cutShort(img) {
    const magic = Array.from('OPMIMSUM', c => c.charCodeAt(0));
    for (let i = img.indexOf(magic[0]); i >= 0 && i < SECTOR && i + 24 <= img.length; i = img.indexOf(magic[0], i + 1)) {
      if (!magic.every((c, k) => img[i + k] === c)) continue;
      const dv = new DataView(img.buffer, img.byteOffset + i, 24), lo = dv.getUint32(8, true);
      const end = Math.max(dv.getUint32(12, true), dv.getUint32(20, true));
      if (lo !== APP_BASE || end > FLASH + 0x200000 || img.length >= end - APP_BASE) return '';
      return 'the download is incomplete: the file has ' + img.length + ' of the ' + (end - APP_BASE) +
        ' bytes of its firmware. Download it again';
    }
    return '';
  }

  // ---- the image: tools/make-update.py's checks, ported ----
  // end: the image's limit, the end of sector 11 unless given; stock mode gives its model's (stockimage.js stockEnd)
  function checkImage(bytes, end) {
    end = end || APP_END_11;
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
    for (const [text, what] of TEST_IMAGES) if (hasText(img, text)) errs.push('this is ' + what);
    const cut = cutShort(img);
    if (cut) errs.push(cut);
    if (!(sp > SP_LOW && sp < SP_HIGH)) errs.push('stack pointer ' + hex(sp) + ' outside ' + hex(SP_LOW) + '-' + hex(SP_HIGH));
    if (!(reset & 1)) errs.push('reset vector ' + hex(reset) + ' is not a Thumb address');
    else if (!((reset & ~1) >>> 0 >= APP_BASE && ((reset & ~1) >>> 0) < APP_BASE + Math.min(img.length, keep)))
      errs.push('reset vector ' + hex(reset) + ' outside the image (' + hex(APP_BASE) + '-' + hex(APP_BASE + Math.min(img.length, keep)) + ')');
    if (APP_BASE + padded.length > end || padded.length > BOOT_MAX)
      errs.push('image of ' + padded.length + ' bytes ends at ' + hex(APP_BASE + padded.length) + ', past sector ' + (sectorOf(end) - 1) + ' (' + hex(end) + ')');
    info.lastSector = sectorOf(APP_BASE + Math.max(keep, 1) - 1);
    return { ok: errs.length === 0, padded: padded.subarray(0, keep), errs, info };
  }

  // ---- the models an image is for: vector word 7, "OPM" above a bit per model id (firmware/fwwriter/fw_mark.h) ----
  const MODELS = ['Q900', 'AILUNCE', 'QR20', 'TBR-119', 'PMR-119', 'SJR-188', 'PMR-171', 'MX-1000'];
  function imageModels(img) {                                // null: no mark (the stock, our older releases)
    if (img.length < 32) return null;
    const w = new DataView(img.buffer, img.byteOffset, img.byteLength).getUint32(28, true);
    return w >>> 8 === 0x4D504F ? MODELS.map((_, i) => i).filter(i => w >> i & 1) : null;
  }
  // model: HELLO_ACK's, undefined when the page can't see it. no: why it can't be written; ask: what the person must
  // say yes to first; '' for neither
  function modelCheck(img, model) {
    const set = imageModels(img), r = { models: set, no: '', ask: '' };
    if (!set) r.ask = 'This file doesn\'t say which model of radio it is for; our older releases and the stock firmware ' +
      'don\'t. Firmware for another model may not start, and then it takes the USB stick to bring the radio back. ' +
      'Write it only if you know it is for this radio.';
    else {
      const names = set.map(i => MODELS[i]).join(' and the ') || 'no model';
      if (model === undefined || model === null) r.ask = 'This firmware is for the ' + names + ', and the page can\'t see ' +
        'which model this radio is. Write it only if this radio is one.';
      else if (!set.includes(model)) r.no = 'This firmware is for the ' + names + ', not for this radio (' +
        (MODELS[model] || 'model ' + model) + ').';
    }
    return r;
  }

  // ---- where an image keeps its settings: pmr171_flash_layout (uhsdr_flash.c), four words just after the vectors: the
  // store's start and end, then the first and last address the image may write (its flash guard). 0x08180000 since the
  // settings, keys and channels share sectors 12-13 (CHS2); 0x08140000 (sectors 10-11) before. null: no such table (the
  // stock firmware, a boot test), so nothing is known.
  const GUARD_END = 0x081C0000, STORE_NEW = 0x08180000, STORE_OLD = 0x08140000;
  function storeStart(img) {
    const dv = new DataView(img.buffer, img.byteOffset, img.byteLength);
    for (let i = 0; i + 16 <= img.length; i += 4) {
      if (dv.getUint32(i + 12, true) !== GUARD_END) continue;
      const a = dv.getUint32(i, true), b = dv.getUint32(i + 4, true), lo = dv.getUint32(i + 8, true);
      if ((lo === STORE_OLD || lo === STORE_NEW) && a >= lo && a < b && b <= GUARD_END && a % SECTOR === 0 && b % SECTOR === 0) return a;
    }
    return null;
  }
  // What to ask before an image goes on a radio whose store is CHS2 (chs2: HELLO_ACK bit 30); '' for nothing. What the
  // older build does there: it reads and saves its settings and keys in 10-11, which the move left as they were (an image
  // past sector 9 since then took them: it starts on defaults), and
  // finds the channel store read only (its note "CH STORE READ ONLY"); it erases nothing in 12-13. chs2 'shut'
  // (serial-update.js storeHere): the store isn't open or can't be told; over a damaged one it can erase ours.
  function storeAsk(img, chs2) {
    const at = chs2 ? storeStart(img) : null;
    if (at === null || at >= STORE_NEW) return '';
    if (chs2 === 'shut') return 'This firmware is older than the way OpenPMR now keeps its settings and channels, and this radio\'s store isn\'t open: ' +
      'it is closed or damaged, or the radio is in its updater. The older firmware may start with the settings and keys from ' +
      'the day the radio got the new store, so check TX lock after it. It may also erase the settings, keys and channels ' +
      'saved since that day. To be safe, stop here, switch the radio off and on, and connect again: once its store is open, ' +
      'an older version erases nothing. ' +
      'Write the older firmware?';
    return 'This firmware is older than the way this radio now keeps its settings and channels. It starts with the settings ' +
      'and keys from the day the radio got the new store, or with default settings and no keys if a bigger firmware has been ' +
      'on the radio since, so check TX lock after it. It shows the channels from ' +
      'that day, or none, and can\'t save any. Nothing is erased: today\'s settings, keys and channels stay on the radio, and ' +
      'the next update to a newer version brings them back. What you change on the older version is dropped then. ' +
      'Write the older firmware?';
  }

  // ---- layout-11: an image past sector 9 goes where releases to 1.0-beta1-test.13 kept the settings and keys (sectors 10-11) ----
  const past9 = size => APP_BASE + size > APP_END;
  // Why it can't go on this radio over the cable, '' for nothing: only with HELLO_ACK bit 31 (its writer takes sectors
  // 1-11) and bit 30 (its settings have moved). updater: the radio is in its updater, which has no bit 30 and looks itself.
  function radioRefusal(img, caps, updater) {
    if (!past9(img.length)) return '';
    if (!((caps >>> 31) & 1)) return 'This firmware is too big for the one on the radio to write. ' +
      'Put a release on the radio first that can write bigger ones (the release notes name it), start it once, then write this one.';
    if (!updater && !((caps >>> 30) & 1)) return 'This firmware goes where the radio may still keep its settings and keys: its new settings store isn\'t in use. ' +
      'Switch the radio off and on, then connect again. ' +
      'If its screen still says the store is closed, damaged or not moved, use Reset store in its settings first.';
    return '';
  }
  // A file past sector 9 with no model mark is none of ours (every OpenPMR release that long has one): the stock V3.7.7 file
  // is one. The ordinary update refuses it; '' for any other file.
  function notOurs(img) {
    return past9(img.length) && !imageModels(img) ? 'This file goes past sector 9 and has no OpenPMR model mark, as a stock firmware file. ' +
      'To put the stock firmware back, use "Go back to the stock firmware".' : '';
  }
  // a file picked by hand: checkImage, then that it is a whole firmware (a copy may hold only part of one), and one of ours
  function checkFile(bytes) {
    const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0), c = checkImage(b);
    const why = c.ok ? partOnly(b) || notOurs(c.padded) : '';
    if (why) { c.ok = false; c.errs.push(why); }
    return c;
  }
  // the radio's own look found settings that never moved (UPDATE_STATE's reason 6 for an image that passed checkImage)
  const KEPT = 'The radio said no: the radio still keeps settings and keys from 1.0-beta1-test.13 or older where this firmware goes. ' +
      'Put a smaller release on it first (the release notes name it), start it once, then write this one.';
  // the updater refused the update that is waiting: the way on (serial-update.js stuck)
  const OTHER = 'To go on now, choose a smaller release or a backup under "Firmware to write", then press "Write".';
  const ANOTHER = OTHER.replace('a smaller', 'another');   // its size isn't why
  // Before a USB stick: the stock updater erases and writes without a look, so the page asks. '' for an image in 1-9.
  function stickAsk(img) {
    return past9(img.length) ? 'This file covers the part of the flash where OpenPMR releases up to 1.0-beta1-test.13 keep the settings and ' +
      'encryption keys, and a USB stick writes without looking. If the radio runs one of those, save its settings and channels with this ' +
      'app, then install the release that moves them (the release notes name it) and start it once before you use this file. Otherwise the ' +
      'settings and keys are lost, and the radio starts on default settings: check TX lock then. The channels stay. Make the stick?' : '';
  }

  // ---- backup verdicts: the image checks on sectors 1-9 ----
  function backupVerdict(bytes, afterFailedWrite) {
    const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0);
    if (b.length !== APP_END - APP_BASE && b.length !== APP_END_11 - APP_BASE) return { bootable: false, why: 'not a whole copy of sectors 1-9 or 1-11' };
    if (afterFailedWrite) return { bootable: false, why: 'read after a write that didn\'t finish, so it holds part-written flash' };
    const c = checkImage(b);
    if (partOnly(b) && (c.ok || c.errs.every(e => e === cutShort(b)))) return { bootable: false, why: partOnly(b) };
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
  // ---- the firmware that came with the app ----
  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;          // node without a global crypto (the tests)
  }
  async function sha256(bytes) {
    const h = new Uint8Array(await subtle().digest('SHA-256', bytes));
    return Array.from(h, b => b.toString(16).padStart(2, '0')).join('');
  }

  // The firmware in the app's own folder (firmware/manifest.json and the file it names): the manifest's size and
  // SHA-256 first, then checkImage. ok only when all pass; img is what goes to the radio's writer.
  const FILE_NAME = /^[A-Za-z0-9][A-Za-z0-9._-]*\.bin$/;
  function manifestFile(m) { return m && typeof m.file === 'string' && FILE_NAME.test(m.file) ? m.file : null; }
  async function checkBuiltIn(m, bytes) {
    if (!m || typeof m.version !== 'string' || !m.version || !Number.isInteger(m.size) || m.size <= 0 ||
        typeof m.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(m.sha256) || !manifestFile(m))
      return { ok: false, errs: ['The description of the firmware that came with this app is incomplete.'], label: null, img: null };
    const label = (typeof m.name === 'string' && m.name ? m.name : 'OpenPMR') + ' ' + m.version;
    const errs = [];
    if (!bytes || bytes.length !== m.size) errs.push('The firmware file that came with this app is ' + (bytes ? bytes.length : 0) +
      ' bytes, not the ' + m.size + ' its description gives.');
    else if (await sha256(bytes) !== m.sha256) errs.push('The firmware file that came with this app is damaged: its checksum doesn\'t match.');
    let c = null;
    if (!errs.length) { c = checkImage(bytes); errs.push(...c.errs); }
    const ok = !errs.length && !!c && c.ok;
    return { ok, errs, label, img: ok ? c.padded : null, info: c ? c.info : null,
      release: typeof m.release === 'string' ? m.release : undefined, model: m.model, variant: m.variant };
  }

  // a backup's file name, from its UTC time
  function backupName(date) {
    return 'pmr171-backup-' + date.toISOString().replace(/[-:]/g, '').replace(/\.\d+Z$/, 'Z') + '.bin';
  }

  const api = { FLASH, SECTOR, APP_BASE, APP_END, APP_END_11, past9, radioRefusal, notOurs, partOnly, cutShort, checkFile, KEPT, OTHER, ANOTHER, stickAsk, FLASH_WORD, SP_LOW, SP_HIGH, BOOT_MAX, hex, sectorOf, TEST_IMAGES, checkImage, MODELS, imageModels, modelCheck, storeStart, storeAsk,
    backupVerdict, planBackups, pruneBackups, memoryStore, openStore, backupName, sha256, manifestFile, checkBuiltIn };
  root.PmrImage = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
