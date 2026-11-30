/* FT8 and FT4 over the open protocol (FT8_CTL, FT8_STATE, FT8_CLOCK and FT8_LIST in docs/protocol.md): the mode, the
 * slot clock and the decode list a page shows. Receive only: replies and CQ come with ft8-tx. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T;
  const SLOT_MS = [0, 15000, 7500]; // by mode: off, FT8, FT4
  const KEEP_SLOTS = 40, KEEP_LINES = 300;

  // ms of the UTC day for a time in ms since 1970 (Date.now()) or a Date
  function dayMs(t) { const ms = typeof t === 'number' ? t : t.getTime(); return ((Math.floor(ms) % O.FT8_DAY_MS) + O.FT8_DAY_MS) % O.FT8_DAY_MS; }
  // a slot's start, UTC: 12:00:15, or 12:00:07.5 for FT4's half seconds
  function slotTime(slot, mode) {
    const ms = (slot * (SLOT_MS[mode] || SLOT_MS[1])) % O.FT8_DAY_MS, s = Math.floor(ms / 1000), p = n => String(n).padStart(2, '0');
    return p(Math.floor(s / 3600)) + ':' + p(Math.floor(s / 60) % 60) + ':' + p(s % 60) + (ms % 1000 ? '.' + Math.floor((ms % 1000) / 100) : '');
  }
  // UTC ms of the day as HH:MM:SS
  function timeOfDay(ms) { const s = Math.floor(ms / 1000), p = n => String(n).padStart(2, '0'); return p(Math.floor(s / 3600) % 24) + ':' + p(Math.floor(s / 60) % 60) + ':' + p(s % 60); }
  // one decode line as the panel shows it: [SNR dB, dt s, offset Hz, message]
  function cells(l) { return [(l.snr > 0 ? '+' : '') + l.snr, (l.dt_cs / 100).toFixed(1), String(l.hz), l.text]; }

  // FT8_CTL and FT8_CLOCK, each answered by FT8_STATE (they need control)
  function setMode(s, mode) { return s.request(T.FT8_CTL, { mode }, [T.FT8_STATE]); }
  function setClock(s, t) { return s.request(T.FT8_CLOCK, { utc_ms: dayMs(t === undefined ? Date.now() : t) }, [T.FT8_STATE]); }

  // The decodes: slots newest first by arrival (so midnight's wrap of the slot number doesn't reorder them), a slot's
  // parts joined, the oldest slots dropped past maxSlots or maxLines.
  class Decodes {
    constructor(opts) { opts = opts || {}; this.maxSlots = opts.maxSlots || KEEP_SLOTS; this.maxLines = opts.maxLines || KEEP_LINES; this.slots = []; }
    add(list) {
      let s = this.slots.find(x => x.slot === list.slot && x.mode === list.mode && !x.done);
      if (!s) { s = { slot: list.slot, mode: list.mode, time: slotTime(list.slot, list.mode), lines: [], done: false }; this.slots.unshift(s); }
      s.lines.push(...list.lines);
      if (list.flags & O.FT8_LAST) s.done = true;
      this.trim();
      return s;
    }
    lines() { return this.slots.reduce((n, s) => n + s.lines.length, 0); }
    trim() {
      while (this.slots.length > this.maxSlots || (this.slots.length > 1 && this.lines() > this.maxLines)) this.slots.pop();
      if (this.slots.length && this.slots[0].lines.length > this.maxLines) this.slots[0].lines.length = this.maxLines;
    }
    clear() { this.slots = []; }
  }

  const api = { setMode, setClock, dayMs, slotTime, timeOfDay, cells, Decodes, SLOT_MS };
  root.OprotoFt8 = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
