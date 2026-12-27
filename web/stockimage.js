/* Going back to the stock firmware (docs/reports/revert-stock.md): which file the page takes as the stock firmware of
 * the connected radio, and the image it hands to the radio's writer (serial-update.js, stock: true). Pure: no device.
 * The app carries no stock bytes. A file is recognised only by its size and SHA-256 against KNOWN, the maker's releases
 * the app accepts, each for one model; anything else is refused. Three forms are taken: the maker's update file
 * (FW-NEW.bin, raw from 0x08020000), a copy of sectors 1-9 (1,179,648 bytes) and a whole 2 MB flash read (the
 * ST-Link's), cut to sectors 1-9. Of the maker's files measured, PMR-171 V3.7.6, the stick file of an early unit,
 * TBR-119 and Q900 end in sector 9 and fit the writer's sectors 1-9; PMR-171 V3.7.7 (1,369,200 bytes) reaches sector
 * 11, which stock mode allows (stockEnd, the writer's layout row): the radio checks the file's size and SHA-256 against
 * its own list, and its writer writes 1-11. OpenPMR's store (12-13) is erased only when the person asks for that. match() is asked by every write
 * path (serial-update.js, dfu-flow.js, dfu-ui.js's own file), so a listed stock image goes only through the stock path. */
(function (root) {
  'use strict';
  const I = root.PmrImage || require('./fwimage.js');
  const DUMP = 0x200000;                                     // a whole flash read: 16 sectors of 128 KB
  const AREA = I.APP_END - I.APP_BASE;                       // sectors 1-9
  const NOT_STATED = 0xFF;
  // { model: HELLO_ACK's model id, name: what the page shows, size: bytes, sha256: hex of those bytes }.
  // The maker's files for this radio, measured from local copies (docs/reports/stock-answers.md): sizes and hashes only,
  // never the files. Model 6 is the PMR-171 (pmr171_rfpath_glue.h). The TBR-119's and Q900's files are measured, but
  // their model ids are not known yet, so they aren't listed. The radio's firmware lists the same files
  // (fwwriter.c fw_stock_known, by the padded image's size and SHA-256) and refuses a stock write of any other. A file not listed is refused: there is no option or confirm around it.
  const PMR171 = 6;
  // the last sector the maker's firmware may reach, by model: fwwriter.c's fw_layout rows (PMR-171: 11)
  const STOCK_LAST = Object.freeze({ [PMR171]: 11 });
  const stockEnd = model => (STOCK_LAST[model] ? I.FLASH + (STOCK_LAST[model] + 1) * I.SECTOR : I.APP_END);
  const KNOWN = Object.freeze([
    Object.freeze({ model: PMR171, name: 'PMR-171 V3.7.6', size: 1134380,
      sha256: '1102424f5b4dcb31049f7e72ed5aacda4331c37da9636c32ef0174c015341cd6' }),
    Object.freeze({ model: PMR171, name: 'PMR-171 V3.7.2', size: 1127552,
      sha256: '28e8d68cecb8571aa78243dfa51554a9a0e958ce9be30ce50e19269cb740c150' }),
    Object.freeze({ model: PMR171, name: 'PMR-171 V3.7.7', size: 1369200,
      sha256: 'f5886b47fd371b2efb5b8890b6c7cc9cb2e3f0ee0466b7c157f3e5d628212b70' }),
  ]);

  const hexOf = b => Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;
  }
  async function sha256hex(b) { return hexOf(new Uint8Array(await subtle().digest('SHA-256', b))); }

  // the part of a file that sits from sector 1 on, to the model's stockEnd (1-11 on the PMR-171, 1-9 with no row;
  // with no model, the widest row's): a whole flash read is cut there, and a file past it is 'big'
  const TOP = Math.max(I.APP_END, ...Object.keys(STOCK_LAST).map(m => stockEnd(Number(m))));
  function region(bytes, model) {
    const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes || 0);
    const end = typeof model === 'number' ? stockEnd(model) : TOP, last = (end - I.FLASH) / I.SECTOR - 1;
    if (b.length === DUMP) return { form: 'dump', last, bytes: b.subarray(I.APP_BASE - I.FLASH, end - I.FLASH) };
    if (b.length > end - I.APP_BASE) return { form: 'big', last, bytes: b };
    return { form: b.length === AREA || b.length === end - I.APP_BASE ? 'area' : 'file', last, bytes: b };
  }

  // radio: the session's HELLO_ACK fields (model). opts.known replaces KNOWN (tests).
  // { ok, form, image (padded with 0xFF to 32), model, variant, name } or { ok: false, form, why }
  async function recognise(bytes, radio, opts) {
    const known = (opts && opts.known) || KNOWN;
    const r = region(bytes, radio && radio.model), b = r.bytes;
    const no = why => ({ ok: false, form: r.form, why });
    if (!b.length) return no('The file is empty. Nothing was written.');
    if (r.form === 'big') return no('The file is ' + b.length + ' bytes: more than sectors 1-' + r.last + ' hold, and not a ' +
      'whole 2 MB flash read, so the radio\'s writer can\'t take it. Nothing was written. The USB stick writes it ' +
      '(FW-NEW.bin, see the install guide).');
    if (!radio || typeof radio.model !== 'number') return no('Connect the radio first: the page needs to know its model.');
    if (!known.length) return no('This app doesn\'t list any stock firmware files yet, so it can\'t check this one. ' +
      'Nothing was written. The USB stick still works (FW-NEW.bin, see the install guide).');
    const sums = new Map();
    const sumOf = async n => { if (!sums.has(n)) sums.set(n, await sha256hex(b.subarray(0, n))); return sums.get(n); };
    let other = null;
    for (const k of known) {
      // the maker's file whole; a copy or a flash read holds it from its start, then what the stick left after it
      if (r.form === 'file' ? k.size !== b.length : k.size > b.length) continue;
      if (await sumOf(k.size) !== String(k.sha256).toLowerCase()) continue;
      if (k.model !== radio.model) { other = other || k; continue; }
      const c = I.checkImage(b.subarray(0, k.size), stockEnd(k.model));
      if (!c.ok) return no(k.name + ' fails the image checks (' + c.errs.join('; ') + '), so the ' +
        'page won\'t write it. Nothing was written.');
      return { ok: true, form: r.form, image: c.padded, model: k.model, variant: NOT_STATED, name: k.name };
    }
    if (other) return no('This is ' + other.name + ', for another model of radio, not this one (the page checks the model ' +
      'the radio reports: model ' + radio.model + ', its model setting). Nothing was written.');
    const c = I.checkImage(b);
    if (!c.ok && r.form === 'file') return no('This isn\'t a firmware image (' + c.errs.join('; ') + '). Nothing was written.');
    return no('The app doesn\'t know this file as a stock firmware release for this radio. Nothing was written. Use the ' +
      'maker\'s update file for this model, or the USB stick (FW-NEW.bin, see the install guide).');
  }

  // the KNOWN entry (any model) whose bytes a file holds from its start, or null
  async function match(bytes, opts) {
    const known = (opts && opts.known) || KNOWN, b = region(bytes).bytes;
    for (const k of known) {
      if (!k || !Number.isInteger(k.size) || k.size <= 0 || k.size > b.length) continue;
      if (await sha256hex(b.subarray(0, k.size)) === String(k.sha256).toLowerCase()) return k;
    }
    return null;
  }
  // the list's own check, for whoever fills it: a size of 8 bytes to the model's stockEnd (1,179,648 bytes with no row), 64 lowercase hex digits, a u8 model,
  // a name, no hash twice. [] when it passes.
  function checkKnown(list) {
    const errs = [], seen = new Set();
    (list || []).forEach((k, i) => {
      const at = 'entry ' + i + ': ';
      if (!k || !Number.isInteger(k.size) || k.size < 8 || k.size > stockEnd(k.model) - I.APP_BASE) errs.push(at + 'size');
      if (!k || typeof k.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(k.sha256)) errs.push(at + 'sha256');
      else if (seen.has(k.sha256)) errs.push(at + 'sha256 listed twice'); else seen.add(k.sha256);
      if (!k || !Number.isInteger(k.model) || k.model < 0 || k.model > 255) errs.push(at + 'model');
      if (!k || typeof k.name !== 'string' || !k.name) errs.push(at + 'name');
    });
    return errs;
  }

  const api = { DUMP, AREA, NOT_STATED, KNOWN, STOCK_LAST, stockEnd, region, recognise, match, checkKnown, sha256hex };
  root.PmrStock = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
