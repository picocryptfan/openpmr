/* Tuner memory (tuner-link-mem): the matches the radio's tuner has saved (TUNER_MEM, 0xA7), with a clear of one
 * slot or all of them (TUNER_MEM_CLEAR, 0xAF) that asks again before it sends. The radio refuses a clear while it
 * transmits or tunes, with the reason. Shown in the radio's settings when the radio has the tuner cap (bit 23).
 * A classic script: in a page it draws the section #tmem; in Node it exports listParse and TunerMemPage for web/test. */
(function (root) {
  'use strict';
  const node = typeof module !== 'undefined' && module.exports;
  const O = node ? require('./oproto.js') : root.Oproto;
  const T = O.T;
  const CAP_TUNER = 1 << 23, SLOTS = 24, ALL = 0xFF, ROW = 11, STORED = 0x01, CARRIED = 0x02;
  const BANDS = ['160 m', '80 m', '60 m', '40 m', '30 m', '20 m', '17 m', '15 m', '12 m', '10 m', '6 m', '4 m'];

  // The radio's list: u8 n, then per slot u8 flags, band, side, L bits, C bits, u32 Hz, u16 SWR x100 (little end).
  // null when it doesn't read as one.
  function listParse(raw) {
    if (!raw || raw.length < 1) return null;
    const n = raw[0];
    if (n > SLOTS || raw.length !== 1 + n * ROW) return null;
    const out = [];
    for (let i = 0; i < n; i++) {
      const p = 1 + i * ROW, flags = raw[p];
      if (flags > (STORED | CARRIED) || ((flags & STORED) && raw[p + 1] >= BANDS.length)) return null;
      out.push({ slot: i, stored: !!(flags & STORED), carried: !!(flags & CARRIED), band: raw[p + 1], side: raw[p + 2],
        l: raw[p + 3], c: raw[p + 4], hz: (raw[p + 5] | raw[p + 6] << 8 | raw[p + 7] << 16 | raw[p + 8] << 24) >>> 0,
        swr: (raw[p + 9] | raw[p + 10] << 8) / 100 });
    }
    return out;
  }

  // A refusal in plain words: the radio's ERROR code and detail first, then the message.
  function errorWords(e) {
    switch (e && e.code) {
      case 7:
        if (e.detail === 1) return 'The radio is transmitting. Nothing was cleared; try again once it is back on receive.';
        if (e.detail === 2) return 'The tuner is tuning. Nothing was cleared; try again once the tune ends.';
        if (e.detail === 3) return 'This radio has no tuner to clear.';
        return 'The radio is busy. Nothing was cleared.';
      case 4: return 'Clearing the tuner memory needs control. Ask for control first.';
      case 3: return 'The radio refused the slot.';
      case 1: return 'This radio\'s firmware does not list its tuner memory.';
      default: return (e && e.message) || String(e);
    }
  }
  const bits = v => v.toString(2).padStart(8, '0');
  const slotName = s => (s === ALL ? 'all saved matches' : 'slot ' + (s + 1));

  class TunerMemPage {
    // session: has(cap) and request(type, fields, replies), as link.js's Session
    constructor(session) { this.s = session; this.slots = []; this.confirming = null; }
    available() { return this.s.has(CAP_TUNER); }
    take(f) {
      const list = listParse((f && f.raw) || new Uint8Array(0));
      if (!list) throw new Error('The radio\'s tuner memory did not read.');
      this.slots = list;
      return list;
    }
    async refresh() { return this.take(await this.s.request(T.TUNER_MEM, {}, [T.TUNER_MEM])); }
    // The saved matches only, as rows to draw
    rows() {
      return this.slots.filter(x => x.stored).map(x => ({
        slot: x.slot, band: BANDS[x.band], freq: x.carried ? 'anywhere on the band' : (x.hz / 1000).toFixed(1) + ' kHz',
        side: String(x.side), l: bits(x.l), c: bits(x.c), swr: x.swr ? x.swr.toFixed(2) : '-',
      }));
    }
    askClear(slot) {
      this.confirming = slot;
      if (slot === ALL) return 'Clear every saved match? The tuner tunes again on each band. Press Confirm to clear.';
      const r = this.rows().find(x => x.slot === slot);
      return 'Clear slot ' + (slot + 1) + (r ? ' (' + r.band + ', ' + r.freq + ')' : '') + '? Press Confirm to clear.';
    }
    cancelClear() { this.confirming = null; }
    async confirmClear(slot) {
      if (this.confirming !== slot) throw new Error('Press Clear first, then Confirm.');
      this.confirming = null;
      this.take(await this.s.request(T.TUNER_MEM_CLEAR, { slot }, [T.TUNER_MEM]));
      return 'Cleared ' + slotName(slot) + '.';
    }
  }

  const api = { listParse, errorWords, TunerMemPage, CAP_TUNER, ALL, SLOTS };
  if (node) { module.exports = api; return; }
  root.TunerMemUi = api;

  const $ = id => document.getElementById(id);
  const el = (tag, t) => { const e = document.createElement(tag); if (t !== undefined) e.textContent = t; return e; };
  let page = null;
  const say = t => { $('tmem-why').textContent = t; };
  const fail = e => say(errorWords(e));

  function draw() {
    const body = $('tmem-rows');
    body.replaceChildren();
    if (!page) return;
    for (const r of page.rows()) {
      const tr = el('tr');
      tr.append(el('td', String(r.slot + 1)), el('td', r.band), el('td', r.freq), el('td', r.side), el('td', r.l), el('td', r.c), el('td', r.swr));
      const td = el('td'), b = el('button', page.confirming === r.slot ? 'Confirm' : 'Clear');
      b.type = 'button';
      b.onclick = () => clear(r.slot);
      td.append(b);
      if (page.confirming === r.slot) { const c = el('button', 'Cancel'); c.type = 'button'; c.onclick = cancel; td.append(' ', c); }
      tr.append(td);
      body.append(tr);
    }
    $('tmem-clear-all').textContent = page.confirming === ALL ? 'Confirm clear all' : 'Clear all';
    $('tmem-clear-all').disabled = !page.rows().length && page.confirming !== ALL;
    $('tmem-clear-cancel').hidden = page.confirming !== ALL;
  }
  function cancel() { page.cancelClear(); draw(); say('Nothing cleared.'); }
  async function clear(slot) {
    if (page.confirming !== slot) { say(page.askClear(slot)); draw(); return; }
    try { say(await page.confirmClear(slot)); } catch (e) { fail(e); }
    draw();
  }
  async function read() {
    try { await page.refresh(); say(page.rows().length ? 'The matches the radio\'s tuner has saved.' : 'The tuner has no saved matches.'); } catch (e) { fail(e); }
    draw();
  }
  $('tmem-clear-all').onclick = () => clear(ALL);
  $('tmem-clear-cancel').onclick = cancel;
  $('tmem-read').onclick = () => { if (page) { page.cancelClear(); read(); } };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      page = new TunerMemPage(s); $('tmem').hidden = true;
      if (!page.available()) { page = null; return; }
      $('tmem').hidden = false; draw();
      await read();
    },
    closed() { if (views.closed) views.closed(); page = null; draw(); },
  });
})(typeof window !== 'undefined' ? window : this);
