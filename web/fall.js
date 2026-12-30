/* The spectrum's trace and the waterfall, one drawing for every page: the radio page, FT8, JS8, CW, pictures and text.
 *
 * Rows come when the radio sends them (SPECTRUM, 1 to 30 a second and 32 to 512 points by docs/protocol.md § 4; the app
 * asks for 20, and Bluetooth gives 14 at 512 points), or from the receive audio (Ear, below). The picture doesn't wait
 * for them: it moves by the clock, at the screen's own rate, a fixed number of pixels a second.
 *   Clock  gives each row its time, with the link's jitter taken out.
 *   Level  the noise floor and the top, in dB: slow, so the picture doesn't pump; quick only after a real change.
 *   Fall   paints each line of real pixels once, from the rows around its time and with the bins smoothed across, into
 *          a ring a little higher and twice as wide as the picture. A frame is then a copy of that ring, a part of a
 *          pixel further down. The ring's columns stand for frequencies, so tuning only moves where the copy starts:
 *          the picture shifts sideways and nothing is lost.
 * Where the radio sends its I/Q (iq.js) the lines come ready made, one for each line of real pixels: they are laid in the ring
 * as they are, and the picture goes down by whole pixels, so nothing is blurred on the way. A zoom shows the ring larger or
 * smaller at once; then the lines are worked out again for the new width, the newest first.
 * Frequencies are on an axis that grows to the right: Hz on the radio page, the audio's Hz from the dial elsewhere. */
(function (root) {
  'use strict';
  const page = () => (typeof document !== 'undefined' ? document : root.document);
  const mod = (a, n) => ((a % n) + n) % n, clamp = (v, a, b) => (v < a ? a : v > b ? b : v);

  // --- colours -------------------------------------------------------------------------------------------------
  const parse = h => { const m = /^rgba?\(([^)]*)\)/.exec(h); if (m) { const v = m[1].split(/[ ,/]+/).map(Number); return [v[0], v[1], v[2], v.length > 3 ? v[3] : 1]; } const s = h.replace('#', ''), n = i => parseInt(s.slice(i, i + 2), 16); return [n(0), n(2), n(4), s.length > 6 ? n(6) / 255 : 1]; };
  const lin = v => ((v /= 255) <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4));
  const gam = v => 255 * (v <= 0.0031308 ? 12.92 * v : 1.055 * Math.pow(v, 1 / 2.4) - 0.055);
  function lab(hex) {   // OKLab: equal steps look equal, so a weak signal's colours don't bunch up
    const [r, g, b] = parse(hex).map((v, i) => (i < 3 ? lin(v) : v));
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b), m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b), s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return [0.2104542553 * l + 0.793617785 * m - 0.0040720468 * s, 1.9779984951 * l - 2.428592205 * m + 0.4505937099 * s, 0.0259040371 * l + 0.7827717662 * m - 0.808675766 * s];
  }
  function unlab([L, a, b]) {
    const l = (L + 0.3963377774 * a + 0.2158037573 * b) ** 3, m = (L - 0.1055613458 * a - 0.0638541728 * b) ** 3, s = (L - 0.0894841775 * a - 1.291485548 * b) ** 3;
    return [4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s, -0.0041960863 * l - 0.7034186147 * m + 1.707614701 * s].map(v => clamp(Math.round(gam(clamp(v, 0, 1))), 0, 255));
  }
  function ramp(stops) {   // 256 colours as the four bytes of a pixel each
    const px = new Uint32Array(256), by = new Uint8ClampedArray(px.buffer), at = stops.map(s => [s[0], lab(s[1])]);
    for (let i = 0, k = 1; i < 256; i++) {
      const x = i / 255; while (k < at.length - 1 && x > at[k][0]) k++;
      const [a, A] = at[k - 1], [b, B] = at[k], t = clamp((x - a) / (b - a), 0, 1), c = unlab(A.map((v, j) => v + (B[j] - v) * t));
      by.set([c[0], c[1], c[2], 255], i * 4);
    }
    return px;
  }
  const alpha = (hex, a) => { const c = parse(hex); return 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (c[3] * a).toFixed(3) + ')'; };

  // --- time: rows come early, late and in pairs; the picture wants them evenly -------------------------------------
  class Clock {
    constructor(dt) { this.dt = dt; this.n = 0; this.skip = 0; }
    stamp(now) {
      if (!this.n++) { this.last = now; this.t = now - this.skip; return this.t; }
      const gap = now - this.last; this.last = now;
      if (gap > Math.max(1, 6 * this.dt)) { this.skip += now - this.skip - (this.t + this.dt); this.t += this.dt; return this.t; }   // a stop: the picture stood still, and goes on from there
      this.dt += (gap - this.dt) * Math.max(0.03, 1 / (this.n + 3));
      const due = this.t + this.dt, off = now - this.skip - due;
      this.t = Math.max(this.t + this.dt * 0.25, due + off * 0.15);
      return this.t;
    }
  }

  // --- the floor and the top ---------------------------------------------------------------------------------------
  class Level {
    constructor(o) { this.o = Object.assign({ at: 0.35, up: 2, down: 4, least: 34, most: 50 }, o); this.floor = null; this.far = 0; }
    measure(db, a, b) {   // the noise: the level a third of the bins are under. The peak: the strongest pair of bins.
      let lo = Infinity, hi = -Infinity, peak = -Infinity;
      for (let i = a; i < b; i++) { const v = db[i]; if (v < lo) lo = v; if (v > hi) hi = v; if (i > a) { const p = (v + db[i - 1]) / 2; if (p > peak) peak = p; } }
      const k = 127 / Math.max(1e-6, hi - lo), h = this.h || (this.h = new Uint16Array(128)); h.fill(0);
      for (let i = a; i < b; i++) h[(db[i] - lo) * k | 0]++;
      let n = 0, i = 0; for (const want = (b - a) * this.o.at; i < 127 && (n += h[i]) < want; i++);
      return [lo + (i + 0.5) / k, peak];
    }
    follow(db, a, b, dt) {
      const [noise, peak] = this.measure(db, a, b); this.to(noise, peak, dt);
    }
    to(noise, peak, dt) {
      if (noise !== noise) return;   // not known yet: frames lost in the first moments. Once in, it would stay
      const o = this.o;
      if (this.floor === null) { this.floor = noise; this.top = clamp(peak, noise + o.least, noise + o.most); return; }
      const d = noise - this.floor;
      this.far = Math.abs(d) > 7 ? this.far + dt : 0;               // another band, an attenuator, an antenna: it stays far for a while
      const fast = this.far > 0.5 ? 30 : 1;
      this.floor += clamp(d * Math.min(1, dt * 0.9 * fast), -o.down * fast * dt, o.up * fast * dt);
      const want = clamp(peak, this.floor + o.least, this.floor + o.most), e = want - this.top;
      this.top += clamp(e, -1.5 * fast * dt, 10 * fast * dt);
    }
    reset() { this.floor = null; this.far = 0; }
  }

  // --- the picture -------------------------------------------------------------------------------------------------
  const PH = 64, MITCHELL = (() => {   // four neighbours' shares by phase (Mitchell and Netravali, 1/3 and 1/3): smooth, and a lone carrier keeps its height
    const w = new Float32Array(PH * 4), f = x => { x = Math.abs(x); return x < 1 ? (7 * x * x * x - 12 * x * x + 16 / 3) / 6 : x < 2 ? (-7 / 3 * x * x * x + 12 * x * x - 20 * x + 32 / 3) / 6 : 0; };
    for (let p = 0; p < PH; p++) for (let j = 0; j < 4; j++) w[p * 4 + j] = f((p + 0.5) / PH + 1 - j);
    return w;
  })();
  const spline = x => (x < 1 ? 2 / 3 - x * x + x * x * x / 2 : x < 2 ? (2 - x) ** 3 / 6 : 0);
  const GONE = -999, FINE = 1.5;   // fine lines start this many dB under the noise: a dark, even grain

  class Fall {
    /* falls: the waterfall's canvas; trace: the spectrum's, if any; look: a look's fall row; speed: CSS pixels a second;
     * band: [lo, hi] Hz from the centre to measure the floor in; marks(g, fall, 'falls' | 'trace'): the page's own marks;
     * moved(fall): the picture moved sideways; scale: words for the dB lines, or none;
     * fine: gives iq.js's Hub, or null; flip: the axis runs down; size: samples in a fine look, if the page wants its own */
    constructor(o) {
      this.o = Object.assign({ speed: 24, dpr: 0, rate: 20, soft: 1, tint: true }, o);
      this.now = o.now || (() => (root.performance ? root.performance.now() : Date.now()));
      this.raf = o.raf || (f => (root.requestAnimationFrame ? root.requestAnimationFrame(f) : 0));
      this.nap = o.nap || (o.raf || !root.requestAnimationFrame ? null : (f, ms) => setTimeout(f, ms)); this.asleep = null;
      this.still = o.still !== undefined ? o.still : !!(root.matchMedia && root.matchMedia('(prefers-reduced-motion: reduce)').matches);
      this.clock = new Clock(1 / this.o.rate); this.level = new Level(o.level); this.high = new Level(o.level); this.hertz = 60; this.key = 1; this.gain = 0; this.most = 3; this.shaped = 0;
      this.rows = []; this.p = -1; this.w = 0; this.at = 0; this.to = null; this.span = this.wide = 0; this.pass = null; this.cost = 0; this.busy = false; this.f = null;
      this.look(o.look);
    }
    look(c) {
      this.shown = ''; this.c = c; this.lut = ramp(c.ramp); this.fade = null;
      if (this.ring) { for (let y = 0; y < this.H; y++) this.put(y); this.wake(); }
    }
    // --- what comes in
    push(r) {   // { centre, span, db } on the axis; or points with floor and step as the radio sends them
      const n = r.db ? r.db.length : r.points.length; if (!n || !r.span) return;
      let db = r.db; if (!db) { db = new Float32Array(n); for (let i = 0; i < n; i++) db[i] = r.floor + r.points[i] * r.step; }
      const now = this.now() / 1000;
      if (this.to === null) this.view(r.centre, this.o.span || r.span, true);
      if (this.f && now - this.f.at < 0.4) { this.clock.stamp(now); this.match(r.centre, r.span, db); return this.rouse(); }   // the fine lines are here
      // more rows than lines: put them together by power, so noise gets smoother and nothing short is lost
      const many = Math.floor(1 / (this.v || this.o.speed) / this.clock.dt / 0.6), s = this.sum;
      if (s && (s.centre !== r.centre || s.n !== n || s.span !== r.span)) this.sum = null;
      const t = this.clock.stamp(now);
      if (many > 1) {
        const q = this.sum || (this.sum = { a: new Float32Array(n), n, k: 0, t: 0, centre: r.centre, span: r.span });
        for (let i = 0; i < n; i++) q.a[i] += Math.pow(10, db[i] / 10);
        q.t += t; if (++q.k < many) return this.rouse();
        db = new Float32Array(n); for (let i = 0; i < n; i++) db[i] = 10 * Math.log10(q.a[i] / q.k);
        this.take({ t: q.t / q.k, centre: r.centre, span: r.span, db }, this.clock.dt * many); this.sum = null;
      } else this.take({ t, centre: r.centre, span: r.span, db: this.calm(db, r) }, this.clock.dt);
      this.rouse();
    }
    // One look at noise jumps 6 dB from row to row and bin to bin: snow. A small change is taken slowly, a real one at once.
    calm(db, r) {
      const n = db.length, bin = r.span / n, m = this.mean, by = m && m.n === n && m.span === r.span ? Math.round((r.centre - m.centre) / bin) : n, out = new Float32Array(n);
      for (let i = 0; i < n; i++) {
        const j = i + by; if (j < 0 || j >= n) { out[i] = db[i]; continue; }
        const e = db[i] - m.db[j]; out[i] = m.db[j] + e * (e > 0 ? clamp((e - 4) / 9, 0.18, 1) : clamp(-e / 24, 0.18, 0.6));
      }
      this.mean = { n, span: r.span, centre: by && by < n ? m.centre + by * bin : by ? r.centre : m.centre, db: out };
      const soft = new Float32Array(n);   // and across: a bin that stands out stays as it is, the grain between is evened out
      for (let i = 0; i < n; i++) { const e = (out[i ? i - 1 : 0] + out[i < n - 1 ? i + 1 : i]) / 2 - out[i]; soft[i] = out[i] + e * 0.55 * clamp(2 - Math.abs(e) / 4, 0, 1); }
      return soft;
    }
    take(r, dt) {
      const bin = r.span / r.db.length, lo = r.centre - r.span / 2, b = this.o.band || [-this.span / 2, this.span / 2], n = r.db.length;
      let i = clamp(Math.floor((this.to + b[0] - lo) / bin), 0, n), j = clamp(Math.ceil((this.to + b[1] - lo) / bin), 0, n);
      if (j - i < 8) { i = 0; j = n; }
      this.level.follow(r.db, i, j, dt);
      r.floor = this.level.floor; r.top = this.level.top; r.dt = dt; this.step = dt;
      this.rows.push(r);
      const keep = (this.h || 400) / (this.v || this.o.speed) + 1; let k = 0; while (this.rows[k].t < r.t - keep) k++;
      if (k) this.rows.splice(0, k);
      this.fresh = r;
    }
    // --- fine lines (iq.js): { key, q, rows, a, n, from, till, db, noise, peak, live, trace }, line q of the radio's clock at column a
    lines(l) {
      if (l.key !== this.key || !this.ring) return;
      const now = this.now() / 1000; let f = this.f;
      if (l.live) {
        const end = (l.q + l.rows) / this.v;
        if (!f || l.q < f.q || l.q > f.q + this.v || now - f.at > 0.4) { const hold = Math.ceil(0.03 * this.v) + 2; this.p = Math.max(this.p, this.H); f = this.f = { q: l.q, zero: this.p + 1 + hold - l.q, off: now - end, hold, run: this.p + 0.5, ahead: new Map(), at: now }; this.level.reset(); this.high.reset(); this.rows = []; this.sum = this.mean = null; }
        const off = now - end; f.off = Math.abs(off - f.off) > 0.3 ? off : f.off + (off - f.off) * 0.02; f.q = l.q + l.rows - 1; f.at = now;
        for (let r = 0; r < l.rows; r++) this.level.to(l.noise[r], l.peak[r], 1 / this.v);
        if (l.wide) { const y = mod(-(f.zero + l.q), this.H), o = y * 1024, lo = this.level.floor - FINE, k = 255 / (this.level.top - lo); for (let i = 0; i < 1024; i++) { const v = (l.wide[i] - lo) * k; this.wd[o + i] = v < 1 ? 1 : v > 255 ? 255 : v; } this.wm[y] = l.mid; }
        if (l.trace) { const t = l.trace; for (let i = 0; i < t.db.length; i++) t.db[i] += this.gain; this.plain = t; this.high.follow(t.db, 0, t.db.length, 1 / 30); t.floor = this.high.floor; this.fresh = t; }
      } else if (!f) return;
      for (let r = 0; r < l.rows; r++) { const p = f.zero + l.q + r; if (p > this.p) f.ahead.set(p, [l, r]); else if (p > this.p - this.H) this.lay(p, l, r); }
      this.wake();
    }
    lay(p, l, r) {   // a fine line on its row of the ring, each column as it came
      const { W, lev } = this, y = mod(-p, this.H), o = y * W, d = r * l.n - l.a, lo = this.level.floor - FINE, k = 255 / (this.level.top - lo), from = l.from, till = Math.min(l.till, from + W); lev.fill(0, o, o + W);
      for (let c = from, x = mod(from, W); c < till; c++) { const v = (l.db[d + c] - lo) * k; lev[o + x] = v < 1 ? 1 : v > 255 ? 255 : v + 0.5; if (++x === W) x = 0; }
      this.from[y] = from; this.till[y] = Math.max(from, till); this.put(y);
    }
    same(p) {   // a line that hasn't come: the last one stays
      const { W, lev } = this, y = mod(-p, this.H), z = mod(1 - p, this.H); lev.copyWithin(y * W, z * W, z * W + W); this.from[y] = this.from[z]; this.till[y] = this.till[z]; this.put(y);
    }
    match(centre, span, db) {   // the radio's own points say how strong it is in its dB: the same power, whatever the bins
      const t = this.plain; if (!t || t.span < 2000) return; const lo = Math.max(t.centre - t.span / 2, centre - span / 4), hi = Math.min(t.centre + t.span / 2, centre + span / 4); if (hi - lo < 1000) return;
      const sum = (a, c, w, g) => { const bin = w / a.length, z = c - w / 2; let e = 0; for (let i = Math.ceil((lo - z) / bin), j = Math.floor((hi - z) / bin); i < j; i++) e += Math.pow(10, (a[i] - g) / 10); return 10 * Math.log10(e + 1e-30); };
      const g = sum(db, centre, span, 0) - sum(t.db, t.centre, t.span, this.gain); this.plain = null; if (!(Math.abs(g) < 250)) return;
      const d = g - this.gain, by = Math.abs(d) > 6 ? d : d * 0.05; this.gain += by; if (this.high.floor !== null) { this.high.floor += by; this.high.top += by; } if (by === d) this.range = null;
    }
    asks() {   // what iq.js is to work out: the columns on the screen and a quarter more at each side
      const v0 = Math.floor(this.at / this.per - this.w / 2), side = this.w >> 2, n = this.w + 2 * side; if (this.a === undefined || v0 < this.a || v0 + this.w > this.a + n) this.a = v0 - side;
      return { key: this.key, v: this.v, per: this.per, a: this.a, n, h: this.h + 2, flip: !!this.o.flip, size: this.o.size || 0 };
    }
    glide(now, gone) {   // the fine lines' clock: the same whole number of lines each frame, the radio's clock followed a line at a time
      const f = this.f; f.run += Math.max(1, Math.round(gone * this.hertz)) * this.v / this.hertz;
      const e = (now - f.off) * this.v + f.zero - f.hold - f.run; if (Math.abs(e) > 12) f.run += e; else if (Math.abs(e) > 1.5) f.run += Math.sign(e);
      const top = f.zero + f.q; if (f.run >= top + 1) f.run = top + 0.5;
      const p = Math.max(this.p, Math.floor(f.run + 1e-6)); for (let q = Math.max(this.p + 1, p - this.H + 2); q <= p; q++) { const l = f.ahead.get(q); if (l) this.lay(q, l[0], l[1]); else this.same(q); }
      if (p > this.p) for (const q of f.ahead.keys()) if (q <= p) f.ahead.delete(q);
      this.p = p; this.T = Math.max(this.T || 0, p / this.v);
    }
    // Where the middle is, and how wide. Small moves glide; a far one starts a clean picture, as the old one has nothing to do with it.
    view(centre, span, now) {
      if (this.to === null) now = true;
      if (span) this.wide = span;
      const same = !now && centre === this.to && this.wide === this.span;
      const far = this.to !== null && Math.abs(centre - this.at) > 1.5 * Math.max(this.span, this.wide);
      this.to = centre;
      if (now || far || this.still) { if (far) this.clear(); this.at = centre; this.span = this.wide; }
      if (same) this.rouse(); else this.wake();
    }
    band(pass) { this.pass = pass; this.rouse(); }   // { lo, hi, tune }, each in Hz from the middle: they stay put while the picture moves
    // Other canvases: a page that builds itself again goes on with the picture it had.
    on(falls, trace) { this.o.falls = falls; this.o.trace = trace || null; this.resize = true; this.fade = null; this.wake(); }
    other() { this.sum = this.mean = null; this.level.reset(); }   // the rows come from somewhere else now: another scale
    heard(hz) { const c = Math.floor(hz / this.per), y = mod(-this.p, this.H); return c >= this.from[y] && c < this.till[y] ? this.lev[y * this.W + mod(c, this.W)] / 255 : 0; }   // the newest line there, 0 to 1
    x(hz) { return (hz - this.at) / this.span * this.w / this.d + this.w / this.d / 2; }   // in CSS pixels
    hz(x) { return this.at + (x * this.d / this.w - 0.5) * this.span; }
    clear() { this.rows = []; this.sum = this.mean = null; this.a = undefined; this.key++; if (this.f) this.f.ahead.clear(); else this.level.reset(); if (this.ring) { this.lev.fill(0); for (let y = 0; y < this.H; y++) { this.from[y] = this.till[y] = 0; this.put(y); } } this.range = null; }

    // --- the ring: line p of the picture is at row mod(-p, H), its column c (a frequency) at mod(c, W)
    fit(now) {
      const cv = box(this.o.falls), d = Math.min(this.o.dpr || root.devicePixelRatio || 1, this.f ? this.most : Math.min(2, this.most)), w = Math.round(cv.clientWidth * d), h = Math.round(cv.clientHeight * d), pace = this.o.speed * d, v = this.hertz / Math.max(1, Math.round(this.hertz / pace));
      if (w < 8 || h < 2 || !this.span) return false;
      const fine = !!(this.f || (this.o.fine && this.o.fine())), rate = fine ? v : pace, per = this.wide / w;
      if (w === this.w && h === this.h && d === this.d && rate === this.v && !this.resize) {
        if (per === this.per) return true;
        const k = per / this.per, rest = now - this.shaped;   // zoomed: out, the ring first; in, the ring stretched until it's there
        if (rest < 0.15 || (k < 1 && (this.span > 1.5 * this.wide || (k > 0.7 && this.span !== this.wide)))) return true;
      }
      this.shaped = now; const old = this.ring && { W: this.W, H: this.H, hz: this.per, v: this.v, p: this.p, lev: this.lev, from: this.from, till: this.till, cur: this.cur, top: this.top, range: this.range }, sized = w !== this.w || h !== this.h || d !== this.d;
      Object.assign(this, { w, h, d, W: 2 * w, H: h + 2, per, v: rate, resize: false, range: null, fade: null, key: this.key + 1, a: undefined });
      const { W, H } = this;
      const c = this.o.falls; if (sized || c.width !== w || c.height !== h) { c.width = w; c.height = h; } this.g = c.getContext('2d', { alpha: false }) || c.getContext('2d');
      if (!this.ring) { this.ring = this.o.ring || page().createElement('canvas'); }
      this.ring.width = W; this.ring.height = H + 1; this.rg = this.ring.getContext('2d');
      if (!this.wd || sized || (old && old.v !== rate)) { this.wd = new Uint8Array(1024 * H); this.wm = new Float64Array(H); } this.lev = new Uint8Array(W * H); this.from = new Float64Array(H); this.till = new Float64Array(H);
      this.line = this.rg.createImageData(W, 1); this.pix = this.line.data.buffer ? new Uint32Array(this.line.data.buffer) : null;
      this.acc = new Float32Array(W); this.wt = new Float32Array(W); this.cur = new Float32Array(W).fill(GONE); this.top = new Float32Array(W).fill(GONE); this.tgt = new Float32Array(W).fill(GONE); this.held = new Float32Array(W);
      for (const r of this.rows) r.px = null;
      this.p = old ? Math.floor(old.p / old.v * this.v) : -1;
      if (this.f) { this.f.ahead.clear(); if (old && old.v !== rate) this.f = null; }   // other lines come: the same numbers, or a new count
      if (old && old.p >= 0) for (let p = Math.max(0, this.p - H + 1); p <= this.p; p++) {   // another size: the picture so far, stretched to it
        const q = Math.floor((p + 0.5) / this.v * old.v); if (q > old.p || q <= old.p - old.H) continue;
        const y = mod(-p, H), o = mod(-q, old.H), k = this.per / old.hz, m = Math.round(this.at / this.per), a = Math.max(m - w, Math.ceil(old.from[o] / k)), b = Math.min(m + w, Math.floor(old.till[o] / k)), to = y * W, at = o * old.W, soft = k < 0.99;
        for (let c = a, x = mod(a, W), u = (a + 0.5) * k - (soft ? 0.5 : 0); c < b; c++, u += k) { const i = Math.floor(u), j = mod(i, old.W), e = old.lev[at + j]; this.lev[to + x] = soft ? e + (old.lev[at + (j + 1 === old.W ? 0 : j + 1)] - e) * (u - i) : e; if (++x === W) x = 0; }
        this.from[y] = a; this.till[y] = Math.max(a, b); if (this.f && this.wm[y]) this.under(y, m);
      }
      if (old && old.range && old.hz !== this.per) {   // the trace goes on from where it was
        const k = this.per / old.hz, m = Math.round(this.at / this.per), a = Math.max(m - w, Math.ceil(old.range[0] / k)), b = Math.min(m + w, Math.floor(old.range[1] / k)); if (b > a) { for (let c = a; c < b; c++) { const j = mod(Math.floor((c + 0.5) * k), old.W), x = mod(c, W); this.cur[x] = old.cur[j]; this.top[x] = old.top[j]; this.tgt[x] = old.cur[j]; } this.range = [a, b]; }
      }
      if (old && !fine && !sized && this.rows.length) for (let p = Math.max(0, this.p - H + 2); p <= this.p; p++) if ((p + 0.5) / this.v > this.rows[0].t) this.paint(p, true);   // the rows are still here: sharp again
      if (this.pix) this.putAll(); else for (let y = 0; y < H; y++) this.put(y);
      return true;
    }
    put(y) {
      const { W, lut, pix } = this, at = y * W, lev = this.lev;
      if (pix) for (let c = 0; c < W; c++) pix[c] = lut[lev[at + c]];
      this.rg.putImageData(this.line, 0, y);
      if (!y) this.rg.putImageData(this.line, 0, this.H);   // the first row again under the last: the seam has its own neighbour
    }
    under(y, m) {   // what a zoom uncovers, from the whole width's plain bins: until its own lines are there
      const { W, w, per, lev, wd } = this, mid = this.o.flip ? -this.wm[y] : this.wm[y], a = Math.max(m - w, Math.ceil((mid - 23900) / per)), b = Math.min(m + w, Math.floor((mid + 23900) / per)), s = this.o.flip ? -1 : 1;
      const some = (c, e) => { for (let x = mod(c, W); c < e; c++) { const u = 512 + s * ((c + 0.5) * per - mid) / 46.875, i = Math.floor(u), p = y * 1024 + i; lev[y * W + x] = wd[p] + (wd[p + (i < 1023 ? 1 : 0)] - wd[p]) * (u - i); if (++x === W) x = 0; } };
      if (this.till[y] <= this.from[y]) { some(a, b); this.from[y] = a; this.till[y] = Math.max(a, b); return; } if (a < this.from[y]) { some(a, this.from[y]); this.from[y] = a; } if (b > this.till[y]) { some(this.till[y], b); this.till[y] = b; }
    }
    putAll() {   // the whole ring in one go
      const { W, H, lut, lev } = this, im = this.rg.createImageData(W, H + 1), px = new Uint32Array(im.data.buffer);
      for (let i = 0, n = W * H; i < n; i++) px[i] = lut[lev[i]]; px.copyWithin(W * H, 0, W); this.rg.putImageData(im, 0, 0);
    }
    columns(r) {   // a row's bins on the ring's columns, around the middle
      if (r.px && r.per === this.per) return r.px;
      let db = r.db, n = db.length; const mid = Math.round(this.to / this.per), room = Math.round(this.w * 0.75);
      const few = Math.floor(this.per / (r.span / n));
      if (few > 1) { const m = Math.ceil(n / few), a = new Float32Array(m).fill(-Infinity); for (let i = 0; i < n; i++) { const j = i / few | 0; if (db[i] > a[j]) a[j] = db[i]; } db = a; n = m; }   // more bins than pixels: the strongest, as the radio does
      const bin = r.span / n, lo = r.centre - r.span / 2, a = Math.max(Math.floor(lo / this.per), mid - room), b = Math.min(Math.ceil((lo + r.span) / this.per), mid + room), px = new Float32Array(Math.max(0, b - a));
      for (let c = a, pos = ((a + 0.5) * this.per - lo) / bin - 0.5, dp = this.per / bin; c < b; c++, pos += dp) {
        const i = Math.floor(pos), w = ((pos - i) * PH | 0) * 4, i0 = i < 1 ? 0 : i - 1, i1 = i < 0 ? 0 : i, i2 = i + 1 < n ? i + 1 : n - 1, i3 = i + 2 < n ? i + 2 : n - 1;
        px[c - a] = db[i0] * MITCHELL[w] + db[i1] * MITCHELL[w + 1] + db[i2] * MITCHELL[w + 2] + db[i3] * MITCHELL[w + 3];
      }
      r.per = this.per; r.a = a; r.b = Math.max(a, b); return (r.px = px);
    }
    paint(p, later) {   // one line of pixels: the rows around its time, the nearest most
      const { W, acc, wt, rows, lev } = this, t = (p + 0.5) / this.v, y = mod(-p, this.H), s = Math.max(this.step, 1 / this.v) * this.o.soft;
      let first = null, floor = 0, top = 0, sum = 0; acc.fill(0); wt.fill(0);
      const add = (r, k) => {
        const px = this.columns(r); if (!px.length) return;
        if (!first) { first = r; this.from[y] = r.a; this.till[y] = r.b; } else if (Math.abs(r.a - first.a) >= this.w) return;
        this.from[y] = Math.min(this.from[y], r.a); this.till[y] = Math.max(this.till[y], r.b);
        floor += r.floor * k; top += r.top * k; sum += k;
        for (let c = mod(r.a, W), i = 0; i < px.length; i++) { acc[c] += px[i] * k; wt[c] += k; if (++c === W) c = 0; }
      };
      let i = rows.length - 1; while (i >= 0 && rows[i].t > t + 2 * s) i--;
      const near = i;
      for (; i >= 0 && rows[i].t > t - 2 * s; i--) { const k = spline(Math.abs(rows[i].t - t) / s); if (k > 1e-4) add(rows[i], k); }
      if (!first && near >= 0 && t - rows[near].t < 1.5) add(rows[near], 1);   // the link missed some: the last one stays
      if (!first) { this.from[y] = this.till[y] = 0; lev.fill(0, y * W, y * W + W); if (!later) this.put(y); return; }
      const lo = floor / sum - LIFT, k = 255 / (top / sum - lo);
      for (let c = 0, o = y * W; c < W; c++, o++) lev[o] = wt[c] > 0 ? clamp((acc[c] / wt[c] - lo) * k, 1, 255) : 0;
      if (!later) this.put(y);
    }

    // --- a frame
    // Between two lines nothing on the picture changes, so it sleeps by a timer and draws when the next line is due.
    // It doesn't ask for a frame then: headless Chromium 155 gave one up to a second late, while a drawing by timer shows at the next.
    wake(ms) {
      if (this.asleep !== null) { clearTimeout(this.asleep); this.asleep = null; this.busy = false; }
      if (this.busy) return; this.busy = true;
      const go = () => this.raf(() => this.tick());
      if (ms > 0 && this.nap) this.asleep = this.nap(() => { this.asleep = null; if (root.document && root.document.hidden) go(); else this.tick(); }, ms); else go();
    }
    rouse() { if (!this.busy) this.wake(); }   // asleep, it wakes in time by itself
    tick() {
      this.busy = false;
      const t0 = this.now(), now = t0 / 1000, gone = this.was ? Math.min(0.25, now - this.was) : 1 / 60;
      if (this.still && this.was && now - this.was < 0.24) { this.wake(1000 * (0.24 - now + this.was)); return; }   // asked for less motion: four steps a second
      if (this.f && now - this.f.at > 0.4) { this.f = null; this.level.reset(); this.fresh = null; this.clock = new Clock(1 / this.o.rate); this.clock.skip = now - this.T; }   // the radio sends, or the link is slow: its own rows again, from this line on
      if (!box(this.o.falls).clientWidth || !this.fit(now)) { this.was = 0; return; }        // not on the screen: the next row asks again
      if (this.slept) this.slept = false; else this.pace(gone); this.was = now;
      const move = this.to - this.at, grow = this.wide - this.span, near = Math.abs(move) < this.per * 0.6 && Math.abs(grow) < this.per * 2;   // both at one pace, so what the pointer is on stays under it
      if (move || grow) { const k = near ? 1 : 1 - Math.exp(-gone / 0.055); this.at = near ? this.to : this.at + move * k; this.span = near ? this.wide : this.span + grow * k; if (this.o.moved) this.o.moved(this); }
      const hub = this.o.fine && this.o.fine(); if (hub) hub.want(this, this.asks());
      let run = true;
      if (this.f) this.glide(now, gone);
      else {
        const last = this.rows.length ? this.rows[this.rows.length - 1].t : 0, lag = 2 * Math.max(this.step || 0, 1 / this.v) * this.o.soft + Math.min(0.12, this.clock.dt);
        const T = Math.max(this.T || 0, Math.min(now - this.clock.skip - lag, last)), p = Math.floor(T * this.v), fwd = T > (this.T || 0);
        this.T = T;
        for (let q = Math.max(this.p + 1, p - this.H + 2); q <= p; q++) this.paint(q);
        this.p = Math.max(this.p, p);
        run = fwd;
      }
      const seen = this.span / this.per, one = Math.abs(seen - this.w) < 0.01, v0 = one ? Math.round(this.at / this.per - this.w / 2) : this.at / this.per - seen / 2;
      const a = this.o.tint && this.pass, shown = [this.p, v0, seen, this.key, a && [a.lo, a.hi, a.tune]].join();
      const copy = shown !== this.shown; this.shown = shown;   // the waterfall is copied when a line has come or the picture moves
      if (copy) for (let y = 0; y < this.H; y++) if (this.till[y] > this.from[y] && (v0 + seen > this.from[y] + this.W + 1 || v0 < this.till[y] - this.W - 1)) { this.lev.fill(0, y * this.W, (y + 1) * this.W); this.from[y] = this.till[y] = 0; this.put(y); }   // tuned so far that the ring would come round
      if (copy) {
        this.copy(v0, seen, one); const g = this.g; g.setTransform(this.d, 0, 0, this.d, 0, 0);
        if (a) this.passband(g, this.h / this.d, 0.5);
        if (this.o.marks) this.o.marks(g, this, 'falls');
        g.setTransform(1, 0, 0, 1, 0, 0);
      }
      const lively = this.o.trace ? this.trace(gone, v0, seen) : false;
      this.cost += (this.now() - t0 - this.cost) * 0.05;
      if (this.o.drawn) this.o.drawn(this);
      if (run || move || grow || lively || now - this.clock.last < 0.5) {
        if (this.f || move || grow) return this.wake();
        const by = Math.max(1, Math.ceil(this.v / 30)), line = run ? (this.p + by) / this.v - this.T : 1 / 24;   // 24 pictures a second at 24, 48 or 72 lines
        this.slept = !!this.nap; this.wake(1000 * (this.o.trace ? Math.min(line, 1 / 24) : line));
      }
    }
    pace(gone) {   // the screen's own rate, for whole lines a frame; and one that can't keep up gets fewer pixels: 3 for each of its own, then 2, then 1
      this.gap = (this.gap || 1 / 60) * 0.985 + gone * 0.015; this.count = (this.count || 0) + 1;
      const hz = [48, 50, 60, 72, 75, 90, 100, 120, 144, 165, 240].reduce((a, b) => (Math.abs(1 / this.gap - b) < Math.abs(1 / this.gap - a) ? b : a));
      if (this.count > 240 && hz !== this.hertz && Math.abs(1 / this.gap / hz - 1) < 0.02 && this.gap < 1 / 47) { this.hertz = hz; this.count = 120; }
      if (this.o.dpr || this.count <= 240 || this.gap <= 0.034 || this.most === 1 || (root.devicePixelRatio || 1) <= 1) return;
      this.most = Math.min(this.most, Math.ceil(root.devicePixelRatio), this.f ? 3 : 2) - 1; this.count = 0; this.resize = true;
    }
    copy(v0, seen, one) {
      const { g, ring, w, h, W, H } = this, y0 = mod(-this.p, H), top = H - y0, x0 = mod(v0, W), n = Math.min(seen, W - x0), k = w / seen;
      g.imageSmoothingEnabled = !one; if (!one) { g.fillStyle = this.c.ground; g.fillRect(0, 0, w, h); }
      for (const [sx, dx, cw] of n < seen ? [[x0, 0, n], [0, n, seen - n]] : [[x0, 0, seen]]) {
        const dw = one ? cw : cw * k, at = one ? dx : dx * k;
        if (top < h + 1) g.drawImage(ring, sx, 0, cw, h + 1 - top, at, top, dw, h + 1 - top);
        g.drawImage(ring, sx, y0, cw, Math.min(top + 1, h + 2), at, 0, dw, Math.min(top + 1, h + 2));
      }
    }
    passband(g, h, much) {
      const a = this.pass, w = this.w / this.d, k = w / this.span, x = w / 2 + a.lo * k, x1 = w / 2 + a.hi * k, day = lab(this.c.ground)[0] > 0.5;
      g.fillStyle = alpha(this.c.pass, (day ? 0.13 : 0.17) * much); g.fillRect(x, 0, Math.max(1, x1 - x), h);
      g.fillStyle = alpha(this.c.pass, 0.55 * much); g.fillRect(x, 0, 1, h); g.fillRect(x1 - 1, 0, 1, h);
      if (a.tune !== undefined) { g.fillStyle = alpha(this.c.tune, much < 1 ? 0.75 : 1); g.fillRect(w / 2 + a.tune * k - 0.75, 0, 1.5, h); }
    }

    // --- the trace: rises quickly to a signal, slowly in the noise, and falls gently; a thin line keeps the peaks
    trace(gone, v0, seen) {
      const cv = this.o.trace, d = this.d, w = this.w, h = Math.round(box(cv).clientHeight * d), { W, cur, top, tgt, held, c } = this, level = this.f ? this.high : this.level, sc = w / seen;
      if (h < 8) return false;
      if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; this.fade = null; }
      const g = cv.getContext('2d'), r = this.fresh; let lively = false;
      if (r) {
        this.fresh = null; const px = this.columns(r), old = this.range || [0, 0];
        for (let i = 0, k = mod(r.a, W); i < px.length; i++) { const col = r.a + i; if (col < old[0] || col >= old[1]) { cur[k] = r.floor - LIFT; top[k] = GONE; } tgt[k] = px[i]; if (++k === W) k = 0; }
        this.range = [r.a, r.b];
      }
      if (!this.range || level.floor === null) return false;
      const lo = level.floor - LIFT, hi = level.top + 5, H = h - 1, y = v => H - (v - lo) / (hi - lo) * (H - 10 * d);
      const up = 1 - Math.exp(-gone / 0.035), calm = 1 - Math.exp(-gone / 0.2), down = 1 - Math.exp(-gone / 0.3), fall = 9 * gone;
      const [a, b] = this.range, from = Math.max(a, Math.floor(v0)), till = Math.min(b, Math.ceil(v0 + seen));
      for (let col = from, k = mod(from, W); col < till; col++) {
        const e = tgt[k] - cur[k]; cur[k] += e * (e < 0 ? down : e > 9 ? up : calm + (up - calm) * e / 9);
        if (cur[k] >= top[k]) { top[k] = cur[k]; held[k] = 1.2; } else if ((held[k] -= gone) < 0) { top[k] -= fall; if (top[k] < cur[k]) top[k] = cur[k]; else lively = true; } else lively = true;
        if (++k === W) k = 0;
      }
      g.setTransform(1, 0, 0, 1, 0, 0); g.fillStyle = c.ground; g.fillRect(0, 0, w, h);
      const cw = w / d, ch = h / d;
      g.setTransform(d, 0, 0, d, 0, 0);
      const said = [];
      if (this.o.scale) {   // a line every 10 dB, or 20; its words at the left come last, over the trace on a plate of the ground
        const gap = Math.abs(y(10) - y(0)) / d < 16 ? 20 : 10;   // a short spectrum has room for every other one
        for (let v = Math.ceil(lo / gap) * gap; v < hi; v += gap) { const yy = Math.round(y(v) / d) + 0.5; if (yy < 16 || yy > ch - 3) continue; g.fillStyle = alpha(c.grid, 1); g.fillRect(0, yy - 0.5, cw, 1); said.push([this.o.scale(v), yy - 4]); }
      }
      if (this.pass) this.passband(g, ch, 1);
      if (this.o.marks) this.o.marks(g, this, 'under');
      const st = Math.max(1, Math.round(d * (cw > 900 ? 1.5 : 1))), line = arr => {
        let yy = 0; for (let col = Math.floor(v0), end = v0 + seen, k = mod(col, W), begun = false; col < end; col += st, k = (k + st) % W) {
          const x = (col - v0) * sc, v = col < a || col >= b ? lo : st > 1 ? Math.max(arr[k], arr[(k + 1) % W]) : arr[k]; yy = Math.max(1, y(v < lo ? lo : v)) / d;
          if (begun) g.lineTo((x + st * sc / 2) / d, yy); else { g.moveTo(-1, yy); g.lineTo((x + st * sc / 2) / d, yy); begun = true; }
        }
        g.lineTo(cw + 1, yy);
      };
      if (!this.fade) { this.fade = g.createLinearGradient(0, 0, 0, ch); this.fade.addColorStop(0, alpha(c.under, 0.5)); this.fade.addColorStop(1, alpha(c.under, 0.1)); }
      g.lineJoin = 'round'; g.lineWidth = 1; g.strokeStyle = alpha(c.peak, 0.75); g.beginPath(); line(top); g.stroke();
      g.beginPath(); line(cur); g.lineWidth = 1.5; g.strokeStyle = c.trace; g.stroke();
      g.lineTo(cw + 1, ch + 1); g.lineTo(-1, ch + 1); g.closePath(); g.fillStyle = this.fade; g.fill();
      if (said.length) {
        const font = '500 12px ' + (this.o.font || 'ui-monospace, monospace'); if (cv.said !== font + w + h) { g.font = font; cv.said = font + w + h; }   // said again only on another size: it makes the browser work out the page's style
        g.textBaseline = 'alphabetic';
        for (const [t, yy] of said) { g.fillStyle = alpha(c.ground, 0.85); g.fillRect(2, yy - 11, t.length * 7.3 + 6, 15); g.fillStyle = c.words; g.fillText(t, 5, yy); }
      }
      if (this.o.marks) this.o.marks(g, this, 'trace');
      return lively;
    }
  }
  // A canvas's size without asking for a layout at each frame: read once, and again when the browser says that it changed
  const boxes = new WeakMap(), box = cv => {
    if (!root.ResizeObserver) return cv;
    let b = boxes.get(cv); if (b) return b;
    const read = () => { b.clientWidth = cv.clientWidth; b.clientHeight = cv.clientHeight; };
    boxes.set(cv, b = {}); read(); new root.ResizeObserver(read).observe(cv); return b;
  };
  const LIFT = 4;   // the picture starts this many dB under the noise, so the noise itself has some depth

  // --- the receive audio as rows: 12 kHz samples in (AUDIO format 2), a power spectrum from 0 to 3000 Hz out -----------
  class Ear {
    /* size: samples in a look, a power of two (2048 is 171 ms and 5.9 Hz a bin); hop: samples between looks */
    constructor(o, row) {
      this.o = Object.assign({ rate: 12000, size: 2048, hop: 480, to: 3000 }, o); this.row = row;
      const n = this.o.size; this.buf = new Float32Array(n); this.fill = 0; this.due = n; this.re = new Float32Array(n); this.im = new Float32Array(n);
      this.win = Float32Array.from({ length: n }, (_, i) => 0.5 - 0.5 * Math.cos(2 * Math.PI * (i + 0.5) / n));
      this.cos = Float32Array.from({ length: n / 2 }, (_, i) => Math.cos(2 * Math.PI * i / n)); this.sin = Float32Array.from({ length: n / 2 }, (_, i) => -Math.sin(2 * Math.PI * i / n));
      const bits = Math.log2(n); this.rev = Uint16Array.from({ length: n }, (_, i) => { let r = 0; for (let b = 0; b < bits; b++) r |= (i >> b & 1) << (bits - 1 - b); return r; });
    }
    push(pcm) {   // -1 to 1. True when there was sound in it: a muted radio sends zeros
      const n = this.o.size; let any = false;
      for (let i = 0; i < pcm.length; i++) {
        if (pcm[i]) any = true;
        this.buf[this.fill] = pcm[i]; this.fill = (this.fill + 1) & (n - 1);
        if (--this.due <= 0) { this.due = this.o.hop; this.look(); }
      }
      return any;
    }
    look() {
      const { re, im, rev, win, buf, cos, sin } = this, n = this.o.size, bins = Math.round(n * this.o.to / this.o.rate), out = new Float32Array(bins);
      let sum = 0; for (let i = 0; i < n; i++) { const v = buf[(this.fill + i) & (n - 1)] * win[i]; re[rev[i]] = v; sum += v * v; } im.fill(0);
      if (!sum) return;
      for (let len = 2; len <= n; len <<= 1) for (let i = 0, half = len >> 1, st = n / len; i < n; i += len) for (let j = 0, k = 0; j < half; j++, k += st) {
        const a = i + j, b = a + half, x = re[b] * cos[k] - im[b] * sin[k], y = re[b] * sin[k] + im[b] * cos[k];
        re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
      }
      for (let i = 0; i < bins; i++) out[i] = 10 * Math.log10((re[i] * re[i] + im[i] * im[i]) / n + 1e-9);
      this.row(out);
    }
  }

  // --- 0 to 3000 Hz of audio, for the FT8, JS8, CW, pictures and text pages ----------------------------------------------
  /* From the receive audio (stream 5) while the radio sends it: 5.9 Hz a bin, so an FT8 signal shows its tones. Else cut from
   * the radio's spectrum around the dial, 94 Hz a bin at 48 kHz wide. The page asks for the audio while its waterfall is on
   * the screen and lets it go after, unless Play has it (rxaudio-ui.js: pmrHear). A link that can't carry it says rate 0. */
  const share = { s: null };   // one link, one stream 5: what was asked, for all the pages
  class AudioFall {
    constructor(id, o) {
      this.id = id; this.o = o || {}; this.from = ''; this.heard = -1e9; this.looked = -1e9; this.colours = '';
      this.fall = new Fall(Object.assign({ falls: page().getElementById(id), span: 3000, speed: 5, rate: 20, band: [-1250, 1250], look: this.look(), level: { at: 0.3, least: 30, most: 44, up: 6, down: 9 }, fine: () => this.hub() }, this.o, { size: this.o.fft || 8192 }));
      this.fall.o.falls.fall = this.fall;   // to look at from a test or the console
      this.ear = new Ear({ size: this.o.size || 2048 }, db => this.row('audio', { centre: this.dial + 1500, span: 3000, db }));
    }
    look() {   // the look's own waterfall colours; without look.js, the page's: paper, through the trace's, to the ink
      const L = root.PmrLook && root.PmrLook.now && root.PmrLook.now(); if (L) { this.colours = L.name; return L.fall; }
      const css = typeof getComputedStyle === 'function' ? getComputedStyle(page().documentElement) : null, v = n => (css && css.getPropertyValue(n).trim()) || '#000000', p = v('--paper'), t = v('--trace'), i = v('--ink');
      this.colours = p + t; return { ground: p, ramp: [[0, p], [0.7, t], [1, i]], trace: t, under: t, peak: t, pass: t, tune: t, grid: t, words: i };
    }
    hub() { return this.s && root.PmrIq && root.PmrIq.link ? root.PmrIq.link(this.s) : null; }   // the I/Q, where the radio sends it (iq.js)
    connected(s, state) {
      this.s = s; this.state = state; this.past = 0; if (share.s !== s) Object.assign(share, { s, came: -1e9, asked: -1e9, seen: -1e9, mine: false, no: false });
      s.on('spectrum', f => { if (this.s === s) this.spectrum(f); }).on('audio', f => { if (this.s === s) this.audio(f); });
    }
    closed() { this.s = null; if (share.s && !share.s.connected) share.s = null; }
    tuned() {   // the dial on the audio's axis: with the lower sideband the audio runs the other way
      const st = (this.state && this.state()) || this.s.state; if (!st) return false;
      const flip = st.mode === 0 || st.mode === 6, at = st.rx_hz + (this.fall.f ? this.past || 0 : 0); this.dial = flip ? -at : at;
      if (flip !== this.flip) { this.flip = this.fall.o.flip = flip; this.fall.clear(); this.fall.to = null; }
      this.fall.view(this.dial + 1500, 3000); return true;
    }
    row(from, r) { if (from !== this.from) { this.from = from; if (from !== 'fine') this.fall.other(); } this.fall.push(r); }
    spectrum(f) {
      const now = this.fall.now() / 1000, cv = box(this.fall.o.falls), there = !!(cv.clientWidth && cv.clientHeight);
      const st = (this.state && this.state()) || (this.s && this.s.state), mid = st && f.span_hz ? f.centre_hz - f.span_hz / 1024 - st.rx_hz : 0; if (Math.abs(mid) < 1500) { this.same = mid === this.maybe ? this.same + 1 : 0; this.maybe = mid; if (this.same > 4) this.past = Math.abs(mid) < 60 ? 0 : mid; }   // in CW the audio's 0 Hz is the dial plus the pitch: the points' middle says so
      if (this.fall.f) { this.quiet(); if (this.tuned()) this.recolour(now); if (there && f.points && f.points.length) this.row('fine', { centre: this.flip ? -f.centre_hz : f.centre_hz, span: f.span_hz, points: this.flip ? Uint8Array.from(f.points).reverse() : f.points, floor: f.floor_dbm_x10 / 10, step: f.step_x10 / 10 || 1 }); return; }
      if (!there) this.began = 0; else this.began = this.began || now;
      if (!this.hub() || !there || now - this.began > 2) this.hear(now, there);   // the I/Q first; the receive audio only when it doesn't come
      if (!there || !f.points || !f.points.length || now - this.heard < 1.2 || !this.tuned()) return;
      this.recolour(now);
      this.row('spectrum', { centre: this.flip ? -f.centre_hz : f.centre_hz, span: f.span_hz, points: this.flip ? Uint8Array.from(f.points).reverse() : f.points, floor: f.floor_dbm_x10 / 10, step: f.step_x10 / 10 || 1 });
    }
    recolour(now) { if (now - this.looked > 1) { this.looked = now; const was = this.colours, l = this.look(); if (was !== this.colours) this.fall.look(l); } }
    audio(f) {
      const now = this.fall.now() / 1000, cv = box(this.fall.o.falls); share.came = now;
      if (f.format !== 2 || !cv.clientWidth || this.fall.f || !this.tuned()) return;
      const b = f.samples, n = b.length >> 1, pcm = new Float32Array(n);
      for (let i = 0; i < n; i++) pcm[i] = ((b[2 * i] | b[2 * i + 1] << 8) << 16 >> 16) / 32768;
      if (this.ear.push(pcm)) this.heard = now;   // a muted speaker sends zeros: then the spectrum has to do
    }
    quiet() { const q = share; if (!q.mine) return; q.mine = false; if (!(root.pmrHear && root.pmrHear.playing())) this.s.subscribe(root.Oproto.Stream.AUDIO, 0, 0).catch(() => {}); }
    hear(now, there) {
      const O = root.Oproto, s = this.s, q = share; if (!O || !s.has || !s.has(O.Cap.AUDIO)) return;
      if (there) q.seen = now;
      if (q.mine && now - q.seen > 2) this.quiet();
      if (s.t && s.t.far) return;   // a radio at home: its sound comes over the line only when Play asks for it (rxaudio-ui.js)
      if (!there || q.no || now - q.came < 1.5 || now - q.asked < 10 || (s.ptt && s.ptt.on)) return;
      q.asked = now; q.mine = true; s.subscribe(O.Stream.AUDIO, 1, 0).then(r => { if (r && !r.rate) q.no = true; }, () => {});   // refused while a backup runs: asked again in 10 s
    }
  }
  const audio = (id, o) => new AudioFall(id, o);

  const api = { Fall, AudioFall, audio, Level, Clock, Ear, ramp, lab, unlab, alpha, box, LIFT };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.PmrFall = api;
})(typeof window !== 'undefined' ? window : globalThis);
