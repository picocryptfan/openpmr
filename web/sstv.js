/* SSTV pictures over the open protocol (SSTV_ROW 0xB0 to SSTV_TX 0xB3, cap bit 26, docs/protocol.md): received rows
   put together as they arrive, kept in IndexedDB as the logbook keeps its QSOs, and a picture the user picks turned into
   the mode's size in RGB565 rows, sent eight ahead of the row on air. No DOM here: sstv-ui.js draws and saves PNGs. */
(function (root) {
  'use strict';
  const CAP_SSTV = 1 << 26;
  const PART = 160;   // pixels a message
  const AHEAD = 8;    // rows the radio keeps ahead of the one on air
  const MODES = [
    { name: 'Martin M1', width: 320, rows: 256 },
    { name: 'Scottie S1', width: 320, rows: 256 },
    { name: 'Robot 36', width: 320, rows: 240 },
    { name: 'PD120', width: 640, rows: 496 },
  ];
  const TX_STATES = ['idle', 'armed', 'sending', 'done', 'stopped'];

  const to565 = (r, g, b) => ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
  const rgb = c => [Math.round(((c >> 11) & 31) * 255 / 31), Math.round(((c >> 5) & 63) * 255 / 63), Math.round((c & 31) * 255 / 31)];

  class Picture {
    constructor(pic, mode, time) {
      const m = MODES[mode];
      Object.assign(this, { pic, mode, time, name: m.name, width: m.width, rows: m.rows });
      this.rgba = new Uint8ClampedArray(m.width * m.rows * 4);
      for (let i = 3; i < this.rgba.length; i += 4) this.rgba[i] = 255;   // black until a row comes
      this.have = new Uint16Array(m.rows);
    }
    put(row, x0, px) {   // px: RGB565 little-endian bytes
      if (row >= this.rows) return;
      const n = Math.min(px.length >> 1, this.width - x0);
      for (let i = 0; i < n; i++) {
        const o = (row * this.width + x0 + i) * 4;
        const [r, g, b] = rgb(px[2 * i] | (px[2 * i + 1] << 8));
        this.rgba[o] = r; this.rgba[o + 1] = g; this.rgba[o + 2] = b;
      }
      this.have[row] = Math.min(this.width, this.have[row] + n);
    }
    rowsIn() { let n = 0; for (const h of this.have) if (h >= this.width) n++; return n; }
    record() { return { time: this.time, mode: this.mode, name: this.name, width: this.width, rows: this.rows, rowsIn: this.rowsIn(), rgba: this.rgba }; }
  }

  // SSTV_ROW messages in; a new picture number or mode starts a picture and hands back the one before
  class Receiver {
    constructor(now = () => Date.now()) { this.now = now; this.cur = null; }
    take(m) {
      if (!(m.mode < MODES.length)) return null;
      let done = null;
      if (!this.cur || m.pic !== this.cur.pic || m.mode !== this.cur.mode) { done = this.cur; this.cur = new Picture(m.pic, m.mode, this.now()); }
      this.cur.put(m.row, m.x0, m.px);
      return done;
    }
    finish() { const d = this.cur; this.cur = null; return d; }
  }

  // where a picture of sw x sh goes in the mode's dw x dh: the whole picture, centred, black bars
  function fit(sw, sh, dw, dh) {
    const k = Math.min(dw / sw, dh / sh), w = Math.round(sw * k), h = Math.round(sh * k);
    return { x: Math.floor((dw - w) / 2), y: Math.floor((dh - h) / 2), w, h };
  }

  // a picture already in the mode's size (RGBA) out as SSTV_PUT payloads, as SSTV_TX asks for them: from want up to
  // AHEAD rows past the one on air, the radio's ring (firmware/sstv/sstv_ring.h); a row past it would be dropped
  class Sender {
    constructor(mode, rgba) { this.mode = mode; this.m = MODES[mode]; this.rgba = rgba; this.next = 0; }
    row(r) {
      const w = this.m.width, out = new Uint8Array(w * 2);
      for (let x = 0; x < w; x++) {
        const o = (r * w + x) * 4, c = to565(this.rgba[o], this.rgba[o + 1], this.rgba[o + 2]);
        out[2 * x] = c & 255; out[2 * x + 1] = c >> 8;
      }
      return out;
    }
    onTx(s) {
      if (s.mode !== this.mode || s.state > 2) return [];
      if (s.want < this.next - AHEAD || s.want > this.next) this.next = s.want;   // the radio started over or skipped
      const msgs = [], end = Math.min(s.row + AHEAD, this.m.rows);
      for (; this.next < end; this.next++) {
        const px = this.row(this.next);
        for (let x0 = 0; x0 < this.m.width; x0 += PART)
          msgs.push({ pic: 0, mode: this.mode, row: this.next, x0, px: px.subarray(2 * x0, 2 * Math.min(x0 + PART, this.m.width)) });
      }
      return msgs;
    }
  }

  function memoryStore() {
    const m = new Map(); let n = 0;
    return { persistent: false, add: async r => { n++; m.set(n, Object.assign({}, r, { id: n })); return n; },
      all: async () => [...m.values()], remove: async id => { m.delete(id); } };
  }
  // IndexedDB 'pmr171-sstv', store 'pictures'; memory only when it can't open
  function openStore(idb) {
    if (!idb) return Promise.resolve(memoryStore());
    return new Promise(res => {
      const q = idb.open('pmr171-sstv', 1);
      q.onupgradeneeded = () => q.result.createObjectStore('pictures', { keyPath: 'id', autoIncrement: true });
      q.onerror = () => res(memoryStore());
      q.onsuccess = () => {
        const db = q.result;
        const run = (mode, fn) => new Promise((ok, bad) => {
          const t = db.transaction('pictures', mode), r = fn(t.objectStore('pictures'));
          t.oncomplete = () => ok(r.result); t.onerror = () => bad(t.error);
        });
        res({ persistent: true, add: rec => run('readwrite', s => s.add(rec)), all: () => run('readonly', s => s.getAll()),
          remove: id => run('readwrite', s => s.delete(id)) });
      };
    });
  }

  const api = { CAP_SSTV, PART, AHEAD, MODES, TX_STATES, to565, rgb, Picture, Receiver, Sender, fit, memoryStore, openStore };
  root.PmrSstv = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
