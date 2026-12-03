/* Weather fax in the app: WEFAX_LINE parts (4 bits a pixel) built into a chart line by line, a missing line left
 * black; the operator's schedule (station, frequency, time in UTC, lpm, IOC) kept in the browser, and which entries
 * are due this minute; a made-up chart for the demo. No DOM here: wefax-ui.js draws. */
(function (root) {
  'use strict';
  const CAP_WEFAX = 1 << 27, LPM = [60, 90, 120, 240], IOC = [576, 288], PART = 640;
  const STATES = ['Waiting for a start tone', 'Phasing', 'Receiving', 'Stopped'];
  const widthFor = ioc => (ioc === 288 ? 905 : 1809);   // pi x IOC

  function unpack(px, n) {
    const g = new Uint8Array(n);
    for (let i = 0; i < n; i++) { const b = px[i >> 1]; g[i] = ((i & 1) ? b & 15 : b >> 4) * 17; }
    return g;
  }
  function pack(grey) {
    const p = new Uint8Array((grey.length + 1) >> 1);
    for (let i = 0; i < grey.length; i++) p[i >> 1] |= (i & 1) ? grey[i] >> 4 : grey[i] & 0xF0;
    return p;
  }
  class Chart {
    constructor(pic, width, time) { this.pic = pic; this.width = width; this.time = time; this.lines = []; this.got = 0; }
    put(f) {
      const n = Math.min(2 * f.px.length, this.width - f.x0);
      if (n <= 0) return -1;
      let l = this.lines[f.line];
      if (!l) { l = this.lines[f.line] = new Uint8Array(this.width); this.got++; }
      l.set(unpack(f.px, n), f.x0);
      return f.line;
    }
    get rows() { return this.lines.length; }
    rgba(y0 = 0, y1 = this.rows) {
      const w = this.width, a = new Uint8ClampedArray(w * (y1 - y0) * 4);
      for (let y = y0; y < y1; y++) {
        const l = this.lines[y];
        for (let x = 0; x < w; x++) { const v = l ? l[x] : 0, o = ((y - y0) * w + x) * 4; a[o] = a[o + 1] = a[o + 2] = v; a[o + 3] = 255; }
      }
      return a;
    }
  }
  class Receiver {
    constructor() { this.cur = null; }
    // a line's part in; a new picture number or width ends the chart before, returned so the page can keep it
    onLine(f, now = Date.now()) {
      let done = null;
      if (!this.cur || this.cur.pic !== f.pic || this.cur.width !== f.width) { done = this.cur; this.cur = new Chart(f.pic, f.width, now); }
      this.cur.put(f);
      return done;
    }
    finish() { const c = this.cur; this.cur = null; return c; }
  }

  // the schedule: entries { station, hz, utc: 'HH:MM', lpm, ioc }, kept under one key of storage (localStorage)
  function check(e) {
    if (!e || !String(e.station || '').trim()) return 'Give the station a name.';
    if (!(e.hz >= 100000 && e.hz <= 30000000)) return 'The frequency is 100 kHz to 30 MHz.';
    if (!/^([01]\d|2[0-3]):[0-5]\d$/.test(e.utc || '')) return 'The time is HH:MM in UTC.';
    if (!LPM.includes(e.lpm)) return 'Lines a minute: 60, 90, 120 or 240.';
    if (!IOC.includes(e.ioc)) return 'IOC: 576 or 288.';
    return '';
  }
  class Schedule {
    constructor(storage, key = 'pmr171-wefax-schedule') {
      this.storage = storage; this.key = key; this.fired = new Set();
      try { this.list = JSON.parse((storage && storage.getItem(key)) || '[]'); } catch (_) { this.list = []; }
      if (!Array.isArray(this.list)) this.list = [];
    }
    save() { if (this.storage) this.storage.setItem(this.key, JSON.stringify(this.list)); }
    add(e) {
      const x = { station: String(e.station).trim(), hz: Math.round(+e.hz), utc: e.utc, lpm: +e.lpm, ioc: +e.ioc };
      const bad = check(x);
      if (bad) return bad;
      this.list.push(x);
      this.list.sort((a, b) => a.utc.localeCompare(b.utc));
      this.save();
      return '';
    }
    remove(i) { this.list.splice(i, 1); this.save(); }
    // the entries whose time is this UTC minute, each once a day
    due(now = new Date()) {
      const hm = now.toISOString().slice(11, 16), day = now.toISOString().slice(0, 10), out = [];
      for (const e of this.list) {
        const k = day + ' ' + e.utc + ' ' + e.station + ' ' + e.hz;
        if (e.utc === hm && !this.fired.has(k)) { this.fired.add(k); out.push(e); }
      }
      return out;
    }
  }
  const memoryStorage = () => { const m = new Map(); return { getItem: k => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)) }; };

  // a made-up chart for the demo: isobars as rings, a grid, a dead-sector bar at the left; WEFAX_LINE fields
  function demoLines(pic, ioc, lines) {
    const w = widthFor(ioc), out = [];
    for (let y = 0; y < lines; y++) {
      const g = new Uint8Array(w);
      for (let x = 0; x < w; x++) {
        const dx = x - w * 0.55, dy = (y - lines * 0.5) * (w / lines), r = Math.sqrt(dx * dx + dy * dy);
        g[x] = x < w * 0.05 ? 0 : (x % 150 < 2 || y % Math.max(1, Math.round(lines / 8)) === 0 || Math.abs(r % 120 - 60) < 2) ? 0 : 255;
      }
      const p = pack(g);
      for (let x0 = 0; x0 < w; x0 += PART) out.push({ pic, line: y, width: w, x0, px: p.slice(x0 >> 1, (Math.min(w, x0 + PART) + 1) >> 1) });
    }
    return out;
  }
  const fileName = (station, time) => 'wefax-' + String(station || 'radio').replace(/[^A-Za-z0-9-]+/g, '') + '-'
    + new Date(time).toISOString().replace(/[:.]/g, '-').slice(0, 16) + 'Z.png';

  const api = { CAP_WEFAX, LPM, IOC, PART, STATES, widthFor, unpack, pack, Chart, Receiver, check, Schedule, memoryStorage, demoLines, fileName };
  root.PmrWefax = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
