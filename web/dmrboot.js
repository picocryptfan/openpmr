// SPDX-License-Identifier: GPL-3.0-or-later
// The DMR module's boot block (docs/dmr-design.md, The parts item 3): finds the 2048 bytes in your own vendor
// update file by their SHA-256 (SubtleCrypto) and sends them to the radio over the link (DMRBOOT_BEGIN, CHUNK,
// END and STATE, oproto 0xC0-0xC3; firmware/dmrboot checks and stores them). The block is the vendor's code: this
// page holds only its hashes, and the file never leaves this computer except as the block sent to your radio.
// tools/dmrboot.py does the same from a terminal.
(function (root) {
  'use strict';
  const node = typeof module !== 'undefined' && module.exports;
  const O = node ? require('./oproto.js') : root.Oproto;
  const T = O.T;
  const subtle = (root.crypto || globalThis.crypto).subtle;

  const LEN = 2048, CHUNK = 512, NFORMS = 4, BASE = 0;
  // form: SHA-256 of the 2048 bytes sent, their rolling sum (weak()), the offsets the form changes from form 0
  const FORMS = {
    0: { sha256: '743515b9f7cd90737c1fff29b652b7558bc5a56487ec38df4fdea8877e7a619a', weak: 0xDA1C6175, changed: [] },
    3: { sha256: '5348d6ac5afe87b7bb4143e7d941cfe6d0ed65821b6980a0376d304621bd29ff', weak: 0x87D660F6, changed: [0x34C, 0x352] },
  };
  const FORM_USE = { 0: 'DMR', 3: 'dPMR' };
  const RESULTS = ['done', 'the radio doesn\'t know that form', 'the wrong length', 'the SHA-256 doesn\'t match',
    'a chunk out of order', 'no transfer begun', 'the radio could not store it', 'the radio is transmitting', 'a bad message'];

  const hex = b => Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
  async function sha256(b) { return new Uint8Array(await subtle.digest('SHA-256', b)); }

  // rsync's rolling sum, as tools/dmrboot.py: a = the bytes' sum, b = each byte times its distance from the end,
  // each mod 2^16; b << 16 | a. Only a window whose sum is a form's is hashed.
  function weak(block) {
    let a = 0, b = 0;
    for (let i = 0; i < block.length; i++) { a = (a + block[i]) & 0xFFFF; b = (b + (block.length - i) * block[i]) & 0xFFFF; }
    return ((b << 16) | a) >>> 0;
  }

  // block with the bytes at changed set to the values whose SHA-256 is want (hex), or null: every value of up to two
  // bytes, 65,536 hashes at most
  async function derive(block, want, changed) {
    const b = Uint8Array.from(block), n = 256 ** changed.length, batch = 1024;
    for (let v0 = 0; v0 < n; v0 += batch) {
      const tries = [];
      for (let v = v0; v < Math.min(n, v0 + batch); v++) {
        changed.forEach((at, k) => { b[at] = (v >> (8 * k)) & 0xFF; });
        tries.push(subtle.digest('SHA-256', b));   // digest copies the bytes when called
      }
      const got = await Promise.all(tries);
      for (let k = 0; k < got.length; k++) {
        if (hex(new Uint8Array(got[k])) === want) {
          const v = v0 + k;
          changed.forEach((at, j) => { b[at] = (v >> (8 * j)) & 0xFF; });
          return b;
        }
      }
    }
    return null;
  }

  // form -> { offset, block } for each form found in data (a Uint8Array); the first window wins
  async function find(data, forms = FORMS) {
    const found = new Map();
    const weaks = new Set(Object.values(forms).map(f => f.weak >>> 0));
    const byHash = new Map(Object.entries(forms).map(([f, v]) => [v.sha256, Number(f)]));
    if (data.length >= LEN) {
      let a = 0, b = 0;
      for (let i = 0; i < LEN; i++) { a = (a + data[i]) & 0xFFFF; b = (b + (LEN - i) * data[i]) & 0xFFFF; }
      for (let i = 0; i + LEN <= data.length; i++) {
        if (i) {
          const out = data[i - 1], inb = data[i + LEN - 1];
          a = (a - out + inb) & 0xFFFF;
          b = (b - LEN * out + a) & 0xFFFF;
        }
        if (!weaks.has((((b << 16) | a) >>> 0))) continue;
        const block = data.slice(i, i + LEN);
        const f = byHash.get(hex(await sha256(block)));
        if (f !== undefined && !found.has(f)) {
          found.set(f, { offset: i, block });
          if (found.size === Object.keys(forms).length) break;
        }
      }
    }
    if (found.has(BASE)) {
      const { offset, block } = found.get(BASE);
      for (const [k, v] of Object.entries(forms)) {
        const f = Number(k);
        if (found.has(f) || !v.changed.length || v.changed.length > 2) continue;
        const b = await derive(block, v.sha256, v.changed);
        if (b) found.set(f, { offset, block: b });
      }
    }
    return found;
  }

  // the payloads, as firmware/dmrboot reads them
  async function beginPayload(form, block) {
    const p = new Uint8Array(35);
    p[0] = form; p[1] = block.length & 0xFF; p[2] = block.length >> 8;
    p.set(await sha256(block), 3);
    return p;
  }
  function chunkPayload(offset, data) {
    const p = new Uint8Array(2 + data.length);
    p[0] = offset & 0xFF; p[1] = offset >> 8; p.set(data, 2);
    return p;
  }
  function stateParse(p) {
    if (!p || p.length < 5 || p.length !== 5 + p[4]) return null;
    const flags = Array.from(p.subarray(5));
    return { result: p[0], form: p[1], next: p[2] | (p[3] << 8),
      stored: flags.map(x => !!(x & 1)), hashOk: flags.map(x => !!(x & 2)) };
  }
  const resultWords = r => RESULTS[r] || ('result ' + r);

  class DmrBootError extends Error {}

  // session: request(type, fields, replies), as link.js's Session
  class DmrBootPage {
    constructor(session) { this.s = session; this.found = new Map(); this.state = null; }
    async ask(type, raw) {
      const st = stateParse((await this.s.request(type, { raw }, [T.DMRBOOT_STATE])).raw);
      if (!st) throw new DmrBootError('The radio\'s answer did not read.');
      this.state = st;
      return st;
    }
    async refresh() { return this.ask(T.DMRBOOT_STATE, new Uint8Array(0)); }
    async findIn(data, forms) { this.found = await find(data, forms); return this.found; }
    // sends each form found; say(text) is told the progress. The radio's state after the last.
    async send(say = () => {}) {
      if (!this.found.size) throw new DmrBootError('No boot block found yet: choose your vendor file first.');
      if (!this.s || !this.s.has(O.Cap.DMRBOOT)) throw new DmrBootError("This radio's firmware can't store the DMR start-up code: update the radio first.");
      for (const [form, { block }] of [...this.found].sort((x, y) => x[0] - y[0])) {
        let st = await this.ask(T.DMRBOOT_BEGIN, await beginPayload(form, block));
        for (let off = 0; !st.result && off < block.length; off += CHUNK) {
          say('Form ' + form + ': ' + off + ' of ' + block.length + ' bytes sent.');
          st = await this.ask(T.DMRBOOT_CHUNK, chunkPayload(off, block.subarray(off, off + CHUNK)));
        }
        if (!st.result) st = await this.ask(T.DMRBOOT_END, new Uint8Array(0));
        if (st.result) throw new DmrBootError('Form ' + form + ' not stored: ' + resultWords(st.result) + '.');
      }
      return this.refresh();
    }
  }

  function stateWords(st) {
    if (!st) return '';
    return Object.keys(FORMS).map(Number).map(f => 'Form ' + f + ' (' + FORM_USE[f] + '): '
      + (!st.stored[f] ? 'not stored' : st.hashOk[f] ? 'stored' : 'stored, but it no longer checks')).join('. ') + '.';
  }

  const api = { LEN, CHUNK, NFORMS, FORMS, weak, derive, find, beginPayload, chunkPayload, stateParse, resultWords,
    stateWords, DmrBootPage, DmrBootError };
  if (node) { module.exports = api; return; }
  root.DmrBoot = api;

  // --- the control, on the Update the radio page ------------------------------------------------------------------
  const $ = id => document.getElementById(id);
  let page = null;
  const say = t => { $('dmrboot-say').textContent = t; };
  const fail = e => say(e instanceof DmrBootError ? e.message : 'Not sent: ' + (e && e.message ? e.message : e));
  function draw() {
    const box = $('dmrboot');
    if (!box) return;
    $('dmrboot-send').disabled = !page || !page.found.size;
  }
  if ($('dmrboot-file')) {
    $('dmrboot-file').onchange = async () => {
      const f = $('dmrboot-file').files[0];
      if (!f) return;
      say('Looking for the boot block in ' + f.name + '...');
      try {
        const found = await (page || new DmrBootPage(null)).findIn(new Uint8Array(await f.arrayBuffer()));
        if (!page) page = Object.assign(new DmrBootPage(null), { found });
        const forms = Object.keys(FORMS).map(Number);
        say(forms.map(k => 'Form ' + k + (found.has(k) ? ' found at byte ' + found.get(k).offset : ' not found')).join('. ') + '.'
          + (found.size === forms.length ? '' : ' This file doesn\'t hold the block: try the stock update file for your radio.'));
        if (found.size !== forms.length) page.found = new Map();
      } catch (e) { fail(e); }
      draw();
    };
    $('dmrboot-send').onclick = async () => {
      if (!page || !page.s) { say('Connect to the radio first.'); return; }
      $('dmrboot-send').disabled = true;
      try { say(stateWords(await page.send(say))); } catch (e) { fail(e); }
      draw();
    };
  }
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      const found = page ? page.found : new Map();
      page = new DmrBootPage(s); page.found = found;
      draw();
      if (s.has(O.Cap.DMRBOOT)) {   // capability bit 30: older radios are never asked
        try { const st = await page.refresh(); say(stateWords(st)); } catch (e) { /* no answer: nothing to show */ }
      }
    },
    closed() { if (views.closed) views.closed(); if (page) page.s = null; draw(); },
  });
})(typeof window !== 'undefined' ? window : this);
