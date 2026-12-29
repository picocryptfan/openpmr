/* The app's own spectrum, from the receiver's I/Q (stream 7, docs/protocol.md § 4): what makes the waterfall sharp.
 *
 * The radio's 512 points are 94 Hz apart. Here each line of the screen's own pixels is worked out from the samples, for
 * the part that is on the screen, however far it is zoomed in:
 *   A look   is a Hann window of 43 to 341 ms and its transform, twice: of the samples, and of the samples times their time.
 *   Moved    each bin's power goes to the pitch and the moment it came from, not to the middle of its bin (reassignment:
 *            Kodera, Gendrin and de Villedary 1978; Auger and Flandrin 1995). A carrier is then one or two pixels wide, a
 *            dot of Morse has clean ends, and noise is a fine, even grain. All power that came in is shown once,
 *            where it was. Only a hole of up to 4 lost messages, 19 ms, is filled (mend, below).
 *   A line   is the power of all looks that belong to its time, one line of pixels high.
 * The last 21 s of samples are kept, so after a zoom the whole picture is worked out again, the newest lines first.
 *
 * All of it runs in a worker of its own (make(), below, is the worker's source too), or in the page where there is none.
 * Hub is the page's side: one for a link, the one owner of stream 7. It asks for the I/Q while a picture that can use it is
 * on the screen and lets it go 2 s after. */
(function (root) {
  'use strict';

  function make() {
    const FS = 48000, MSG = 224, SLOTS = 4608, KEEP = MSG * SLOTS;   // 21.5 s, 4 MB

    // --- the transform: in place, the input put in bit-reversed order (rev), two stages at a time
    const plans = new Map();
    function plan(n) {
      let p = plans.get(n); if (p) return p;
      const bits = Math.log2(n), rev = new Uint16Array(n), tw = [];
      for (let i = 0; i < n; i++) { let r = 0; for (let b = 0; b < bits; b++) r |= (i >> b & 1) << (bits - 1 - b); rev[i] = r; }
      for (let q = bits & 1 ? 2 : 1; q < n; q *= 4) { const t = new Float64Array(q * 4); for (let j = 0; j < q; j++) { const a = -Math.PI * j / q; t[4 * j] = Math.cos(a); t[4 * j + 1] = Math.sin(a); t[4 * j + 2] = Math.cos(a / 2); t[4 * j + 3] = Math.sin(a / 2); } tw.push(t); }
      p = { n, rev, tw, odd: bits & 1 }; plans.set(n, p); return p;
    }
    function fft(p, re, im) {
      const n = p.n; let q = 1;
      if (p.odd) { for (let i = 0; i < n; i += 2) { const x = re[i + 1], y = im[i + 1]; re[i + 1] = re[i] - x; im[i + 1] = im[i] - y; re[i] += x; im[i] += y; } q = 2; }
      for (const t of p.tw) {
        for (let i = 0; i < n; i += 4 * q) for (let j = 0, k = 0; j < q; j++, k += 4) {
          const a = i + j, b = a + q, c = b + q, d = c + q, c1 = t[k], s1 = t[k + 1], c2 = t[k + 2], s2 = t[k + 3];
          const bx = re[b] * c1 - im[b] * s1, by = re[b] * s1 + im[b] * c1, dx = re[d] * c1 - im[d] * s1, dy = re[d] * s1 + im[d] * c1;
          const ax = re[a] + bx, ay = im[a] + by, ex = re[a] - bx, ey = im[a] - by, cx = re[c] + dx, cy = im[c] + dy, fx = re[c] - dx, fy = im[c] - dy;
          const gx = cx * c2 - cy * s2, gy = cx * s2 + cy * c2, hx = fx * s2 + fy * c2, hy = fy * s2 - fx * c2;   // the last one a quarter turn further
          re[a] = ax + gx; im[a] = ay + gy; re[c] = ax - gx; im[c] = ay - gy; re[b] = ex + hx; im[b] = ey + hy; re[d] = ex - hx; im[d] = ey - hy;
        }
        q *= 4;
      }
    }

    class Sharp {
      /* emit(l): lines out. { key, q: the first line's number, rows, a, n: the first column and how many, from, till: columns that hold
       * something, db: rows x n dB, noise, peak: dB of each line, live: now, not again after a zoom, trace: a plain spectrum,
       * wide: the whole 48 kHz around mid in 1024 plain bins, to fill in what a zoom uncovers until its lines are there } */
      constructor(emit) {
        this.emit = emit; this.raw = new Int16Array(KEEP * 2); this.bytes = new Uint8Array(this.raw.buffer); this.shift = new Uint8Array(SLOTS * 7);
        this.centre = new Float64Array(SLOTS); this.got = new Uint8Array(SLOTS); this.v = null; this.reset();
      }
      reset() { this.end = 0; this.last = -1; this.dcr = this.dci = 0; this.got.fill(0); this.line = null; this.job = null; if (this.v) this.setup(); }
      // One IQ message. A gap in the counter stays a gap in time.
      iq(f) {
        if (f.format !== 1 || f.body.length !== 8 + MSG * 4) return;
        let step = this.last < 0 ? 1 : (f.counter - this.last) & 0xFFFF; if (!step) return;
        if (step > SLOTS) { this.reset(); step = 1; }
        this.last = f.counter; let m = this.end / MSG; const hole = m > 0 ? step - 1 : 0; for (; step > 1; step--, m++) { this.got[m % SLOTS] = 0; this.centre[m % SLOTS] = f.centre_hz; }
        const s = m % SLOTS, o = s * MSG * 2; this.bytes.set(f.body.subarray(8), o * 2); for (let b = 0; b < 7; b++) this.shift[s * 7 + b] = Math.min(8, f.body[b]);
        this.centre[s] = f.centre_hz; this.got[s] = 1; this.end = (m + 1) * MSG; if (hole) this.mend(m - hole, hole);
        let r = 0, i = 0; for (let b = 0; b < 7; b++) { const k = 1 / 32768 / (1 << this.shift[s * 7 + b]); let x = 0, y = 0; for (let j = o + b * 64, e = j + 64; j < e; j += 2) { x += this.raw[j]; y += this.raw[j + 1]; } r += x * k; i += y * k; }
        const k = this.end > 24000 ? 0.012 : 0.1; this.dcr += (r / MSG - this.dcr) * k; this.dci += (i / MSG - this.dci) * k;   // the oscillator's own line, in the middle
      }
      /* Messages lost, few of them (the radio's main loop was held, or the computer read late): cut off short, a strong signal
       * would light the whole line. What was heard on both sides goes on into the hole (Burg's linear prediction), over all of
       * it up to 4 messages, 19 ms; from a longer one up to 3 at each end, dying away, never one over the other, and the rest stays empty. */
      mend(m, hole) {
        const whole = hole <= 4, L = (whole ? hole : Math.min(3, hole >> 1)) * MSG, on = this.ahead(m - 1, -1, L), back = this.ahead(m + hole, 1, L), low = Math.min(this.shift[(m - 1) % SLOTS * 7 + 6], this.shift[(m + hole) % SLOTS * 7]), sh = Math.max(0, low - 1), k = 32768 * (1 << sh);
        const put = (i, x, y) => { const s = m * MSG + i, slot = Math.floor(s / MSG) % SLOTS, off = s % MSG, o = (slot * MSG + off) * 2; this.got[slot] = 2; this.shift[slot * 7 + (off >> 5)] = sh; this.raw[o] = Math.max(-32768, Math.min(32767, Math.round((x + this.dcr) * k))); this.raw[o + 1] = Math.max(-32768, Math.min(32767, Math.round((y + this.dci) * k))); };
        for (let i = 0; i < L; i++) {
          const t = (i + 1) / (L + 1), w = whole ? 0.5 + 0.5 * Math.cos(Math.PI * t) : 0.42 + 0.5 * Math.cos(Math.PI * t) + 0.08 * Math.cos(2 * Math.PI * t), j = L - 1 - i;
          if (whole) put(i, on[2 * i] * w + back[2 * j] * (1 - w), on[2 * i + 1] * w + back[2 * j + 1] * (1 - w)); else { put(i, on[2 * i] * w, on[2 * i + 1] * w); put(hole * MSG - 1 - i, back[2 * i] * w, back[2 * i + 1] * w); }
        }
      }
      ahead(m, way, L) {   // L samples on from message m, the way that leads away from what was heard (way: where that lies), as I, Q
        const P = 24, two = this.got[(m + way + SLOTS) % SLOTS] && m + way >= 0 && (m + way + 1) * MSG <= this.end, N = two ? 2 * MSG : MSG, out = new Float64Array(2 * L), x = new Float64Array(N), y = new Float64Array(N); let e = 0;
        for (let i = 0; i < N; i++) { const s = way < 0 ? (m + 1) * MSG - N + i : m * MSG + N - 1 - i, slot = Math.floor(s / MSG) % SLOTS, off = s % MSG, o = (slot * MSG + off) * 2, k = 1 / 32768 / (1 << this.shift[slot * 7 + (off >> 5)]); x[i] = this.raw[o] * k - this.dcr; y[i] = this.raw[o + 1] * k - this.dci; e += x[i] * x[i] + y[i] * y[i]; }
        if (!(e > 1e-20)) return out; const fx = x.slice(), fy = y.slice(), bx = x.slice(), by = y.slice(); let ax = [1], ay = [0];
        for (let p = 1; p <= P; p++) {
          let u = 0, v = 0, d = 0; for (let i = p; i < N; i++) { const a = fx[i], b = fy[i], c = bx[i - 1], g = by[i - 1]; u += a * c + b * g; v += b * c - a * g; d += a * a + b * b + c * c + g * g; } if (!(d > e * 1e-13)) break;
          u *= -2 / d; v *= -2 / d; for (let i = N - 1; i >= p; i--) { const a = fx[i], b = fy[i], c = bx[i - 1], g = by[i - 1]; fx[i] = a + u * c - v * g; fy[i] = b + u * g + v * c; bx[i] = c + u * a + v * b; by[i] = g + u * b - v * a; }
          const nx = ax.concat(0), ny = ay.concat(0); for (let i = 0; i <= p; i++) { const c = i ? ax[p - i] : 0, g = i ? -ay[p - i] : 0; nx[i] += u * c - v * g; ny[i] += u * g + v * c; } ax = nx; ay = ny;
        }
        const hx = Array.from(x.subarray(N - P)), hy = Array.from(y.subarray(N - P)); for (let i = 0; i < L; i++) { let u = 0, v = 0; for (let j = 1, n = hx.length; j < ax.length; j++) { u -= ax[j] * hx[n - j] - ay[j] * hy[n - j]; v -= ax[j] * hy[n - j] + ay[j] * hx[n - j]; } hx.push(u); hy.push(v); out[2 * i] = u; out[2 * i + 1] = v; }
        return out;
      }
      /* What to draw: { key, v: lines a second, per: Hz a column, a, n: the columns (column c is from c * per to (c + 1) * per Hz), h: lines
       * of picture to work out again, flip: the axis runs down, size: samples in a look, if the page wants its own } */
      view(v) {
        const was = this.v, N = v.size || Sharp.size(v.per, v.v), bin = FS / N; let D = 1; while (D < 16 && N / D > 512 && v.n * v.per < 0.36 * FS / D) D *= 2;   // zoomed in: fewer samples hold it all
        const V = this.v = Object.assign({}, v, { N: N / D, D, fs: FS / D, bin, looks: Math.max(1, Math.min(8, Math.ceil(1.6 * bin / v.per))), mix: Math.max(0, Math.min(0.5, 0.05 + 0.22 * Math.log2(bin / v.per))) });
        const old = this.line; this.setup(); const now = Math.floor((this.end - 1.5 * N) / FS * V.v), keep = old !== null && was && was.v === V.v;
        this.line = keep ? old : Math.max(0, now); this.look = Math.max(0, Math.floor((this.line - this.reach) * V.looks));
        this.job = this.end ? { top: this.line, low: Math.max(0, this.line - V.h, Math.ceil((this.end - KEEP + 2 * N) / FS * V.v)) } : null;
      }
      static size(per, v) { return Math.max(2048, Math.min(4096, 2 ** Math.round(Math.log2(FS * Math.sqrt(3 / (v * per)) * 1.3)))); }   // as fine across as it is down, in pixels; 85 ms at most, or a word's pitch and Morse's dots run together
      setup() {
        const { N, D, v, fs } = this.v; this.p = plan(N); this.re = new Float64Array(N); this.im = new Float64Array(N); this.te = new Float64Array(N); this.ti = new Float64Array(N);
        this.reach = N / 4 / fs * v + 1; this.rows = Math.ceil(2 * this.reach) + 3; this.live = this.store(this.rows); this.block = null; this.avg = new Float32Array(N); this.avgOf = 0; this.sent = 0; this.wides = new Map();
        this.low = null; if (D > 1) this.narrow();
      }
      store(rows) { const { N, n, mix } = this.v; return { rows, moved: new Float32Array(rows * n), plain: mix ? new Float32Array(rows * N * 2) : null, count: new Uint8Array(rows * 2) }; }
      // Zoomed in: the samples around the middle of the picture alone, at a half to a sixteenth of the rate
      narrow() {
        const { D, a, n, per, flip } = this.v, taps = 10 * D, h = new Float32Array(taps + 1); let sum = 0;
        for (let i = 0; i <= taps; i++) { const t = i - taps / 2, w = 0.42 + 0.5 * Math.cos(2 * Math.PI * t / taps) + 0.08 * Math.cos(4 * Math.PI * t / taps), f = 0.5 / D; h[i] = (t ? Math.sin(2 * Math.PI * f * t) / (Math.PI * t) : 2 * f) * w; sum += h[i]; } for (let i = 0; i <= taps; i++) h[i] /= sum;
        const L = KEEP / D; this.low = { ref: (flip ? -1 : 1) * (a + n / 2) * per, h, re: new Float32Array(L), im: new Float32Array(L), L, done: Math.max(0, Math.ceil((this.end - KEEP) / D) + taps), x: new Float64Array(MSG + taps), y: new Float64Array(MSG + taps) };
      }
      feed() {   // what has come in since, mixed down and filtered
        const { D } = this.v, w = this.low, { h, re, im, L, x, y } = w, taps = h.length - 1; if (w.done < Math.ceil((this.end - KEEP) / D) + taps) w.done = Math.ceil((this.end - KEEP) / D) + taps;
        for (;;) {
          const most = Math.floor((this.end - 1 - taps / 2) / D), j1 = Math.min(most, w.done + Math.floor(MSG / D) - 1); if (j1 < w.done) return;
          const s0 = w.done * D - taps / 2, m = j1 * D + taps / 2 - s0 + 1; this.mixed(s0, m, w.ref, x, y);
          for (let j = w.done, o = 0; j <= j1; j++, o += D) { let u = 0, v = 0; for (let i = 0; i <= taps; i++) { u += x[o + i] * h[i]; v += y[o + i] * h[i]; } re[j % L] = u; im[j % L] = v; }
          w.done = j1 + 1;
        }
      }
      mixed(s0, m, ref, x, y) {   // m samples from s0, with ref Hz brought to 0
        const { raw, shift } = this; let i = 0;
        while (i < m) {
          const s = s0 + i, msg = Math.floor(s / MSG), slot = msg % SLOTS, off = s - msg * MSG, stop = Math.min(m, i + 32 - (off & 31)); if (s < 0 || !this.got[slot]) { for (; i < stop; i++) x[i] = y[i] = 0; continue; }
          const k = 1 / 32768 / (1 << shift[slot * 7 + (off >> 5)]), hz = Math.round(this.centre[slot] - ref), t = 2 * Math.PI * hz / FS, a0 = 2 * Math.PI * (hz * (s % FS) % FS) / FS, cx = Math.cos(t), sx = Math.sin(t); let u = Math.cos(a0), w = Math.sin(a0), o = (slot * MSG + off) * 2;
          for (; i < stop; i++, o += 2) { const a = raw[o] * k - this.dcr, d = raw[o + 1] * k - this.dci; x[i] = a * u - d * w; y[i] = a * w + d * u; const z = u * cx - w * sx; w = u * sx + w * cx; u = z; }
        }
      }
      // N samples around c, less the oscillator's line; half a bin up for every other look, so its bins fall between the last one's
      load(c, half) {
        const { N, D } = this.v, { p: { rev }, re, im, te, ti } = this; if (N !== this.xn) { this.xn = N; this.x = new Float64Array(N); this.y = new Float64Array(N); this.hx = Float64Array.from({ length: N }, (_, i) => Math.cos(Math.PI * i / N)); this.hy = Float64Array.from({ length: N }, (_, i) => -Math.sin(Math.PI * i / N)); }
        const { x, y, hx, hy } = this;
        if (D > 1) { const w = this.low, i0 = c - N / 2; this.mid = w.ref; for (let i = 0; i < N; i++) { const j = ((i0 + i) % w.L + w.L) % w.L; x[i] = w.re[j]; y[i] = w.im[j]; } } else { this.mid = this.centre[Math.floor(c / MSG) % SLOTS]; this.mixed(c - N / 2, N, this.mid, x, y); }
        let have = 0; for (let i = 0; i < N; i += 32) { const s = (c - N / 2 + i) * D; if (s >= 0 && this.got[Math.floor(s / MSG) % SLOTS]) have += 32; }
        if (half) for (let i = 0; i < N; i++) { const u = x[i] * hx[i] - y[i] * hy[i], w = x[i] * hy[i] + y[i] * hx[i], r = rev[i], t = i - N / 2; re[r] = u; im[r] = w; te[r] = u * t; ti[r] = w * t; }
        else for (let i = 0; i < N; i++) { const u = x[i], w = y[i], r = rev[i], t = i - N / 2; re[r] = u; im[r] = w; te[r] = u * t; ti[r] = w * t; }
        return have / N;
      }
      // One look at sample c: each bin's power to the line and the column it came from, in to (its lines from line base)
      take(s, half, to, base, live) {
        const V = this.v, { N, n, bin, fs, per } = V, c = Math.round(s / V.D), rows = to.rows, acc = to.moved, have = this.load(c, half); if (have < 0.3) return false;
        fft(this.p, this.re, this.im); fft(this.p, this.te, this.ti);
        const { re, im, te, ti } = this, part = half ? 0.5 : 0, sg = V.flip ? -1 : 1, g = bin / per / (N * 0.375) / V.looks / have * V.D, x0 = sg * this.mid / per - V.a - 0.5, kx = sg * bin / per, y0 = c / fs * V.v - 0.5 - base, ky = V.v / fs, far = N / 4;
        const e0 = (sg * (V.a - 2) * per - this.mid) / bin, e1 = (sg * (V.a + n + 2) * per - this.mid) / bin, k0 = Math.max(2 - N / 2, Math.floor(Math.min(e0, e1))), k1 = Math.min(N / 2 - 2, Math.ceil(Math.max(e0, e1))), M = N - 1;
        const line = Math.floor(y0 + 0.5), pr = line >= 0 && line < rows ? (live ? (base + line) % rows : line) : -1, pl = to.plain && pr >= 0 ? to.plain : null, po = pr * N * 2 + (half ? 1 : 0), pg = V.D / (N * 0.375) / have; if (pl) to.count[pr * 2 + (half ? 1 : 0)]++;
        for (let k = k0; k <= k1; k++) {
          const i = k & M, l = (k - 1) & M, r = (k + 1) & M, lx = re[l], ly = im[l], rx = re[r], ry = im[r], hx = re[i] / 2 - (lx + rx) / 4, hy = im[i] / 2 - (ly + ry) / 4, p = hx * hx + hy * hy; if (!(p > 1e-24)) continue;
          if (pl) pl[po + i * 2] += p * pg;
          const tx = te[i] / 2 - (te[l] + te[r]) / 4, ty = ti[i] / 2 - (ti[l] + ti[r]) / 4, dt = (tx * hx + ty * hy) / p; if (dt > far || dt < -far) continue;
          const y = y0 + dt * ky; if (!(y > -1 && y < rows)) continue;
          const x = x0 + (k + part + ((lx - rx) * hx + (ly - ry) * hy) / (4 * p)) * kx; if (!(x > 0 && x < n - 1)) continue;
          const cx = x | 0, fx = x - cx, cy = Math.floor(y), fy = y - cy, e = p * g;
          if (cy >= 0) { const o = (live ? (base + cy) % rows : cy) * n + cx; acc[o] += e * (1 - fy) * (1 - fx); acc[o + 1] += e * (1 - fy) * fx; }
          if (cy + 1 < rows) { const o = (live ? (base + cy + 1) % rows : cy + 1) * n + cx; acc[o] += e * fy * (1 - fx); acc[o + 1] += e * fy * fx; }
        }
        return true;
      }
      average() {   // the plain spectrum for the trace, as power over 0.12 s
        const { re, im, avg } = this, { N, bin, v } = this.v, M = N - 1, k = 1 - Math.exp(-1 / (0.12 * v));
        if (this.avgOf !== this.mid) { const by = Math.round((this.mid - this.avgOf) / bin); if (this.avgOf && Math.abs(by) < N / 2) { const was = avg.slice(); for (let i = -N / 2; i < N / 2; i++) { const j = i + by; avg[i & M] = j >= -N / 2 && j < N / 2 ? was[j & M] : 0; } } else avg.fill(0); this.avgOf = this.mid; }
        for (let i = 0; i < N; i++) { const l = (i - 1) & M, r = (i + 1) & M, x = re[i] / 2 - (re[l] + re[r]) / 4, y = im[i] / 2 - (im[l] + im[r]) / 4, p = x * x + y * y; avg[i] += (p - avg[i]) * (avg[i] ? k : 1); }
      }
      measure(at, line) {   // the whole 48 kHz, whatever is on the screen; its noise: a third of the bins are under it by 3.7 dB
        const N = 1024, w = this.wide || (this.wide = { p: plan(N), x: new Float64Array(N), y: new Float64Array(N), re: new Float64Array(N), im: new Float64Array(N), h: new Uint16Array(256) }), { p, x, y, re, im, h } = w, s = at - N / 2, mid = this.centre[Math.floor(at / MSG) % SLOTS], row = new Float32Array(N); if (s < 0) return; let made = false; for (let j = Math.floor(s / MSG); j * MSG < s + N; j++) { const g = this.got[j % SLOTS]; if (!g) return; made = made || g === 2; }   // a hole is no quiet band
        this.wides.set(line, { mid, row }); this.wides.delete(line - this.rows - 4);
        this.mixed(s, N, mid, x, y); for (let i = 0; i < N; i++) { re[p.rev[i]] = x[i]; im[p.rev[i]] = y[i]; } fft(p, re, im); h.fill(0); let c = 0, q = 0, i = 0;
        for (let j = 0; j < N; j++) { const l = (j - 1) & 1023, r = (j + 1) & 1023, a = re[j] / 2 - (re[l] + re[r]) / 4, b = im[j] / 2 - (im[l] + im[r]) / 4, e = 10 * Math.log10((a * a + b * b) / (N * 0.375) + 1e-20); row[(j + N / 2) & 1023] = e; if (Math.abs(j - N / 2) < N * 0.05) continue; h[Math.max(0, Math.min(255, e + 200 | 0))]++; c++; }
        if (made && this.noise !== undefined) return;   // what mend() put there has less noise than the band
        for (; i < 255 && (q += h[i]) < c * 0.35; i++); const v = i + 0.5 - 200 + 3.7; this.noise = this.noise === undefined ? v : this.noise + (v - this.noise) * (Math.abs(v - this.noise) > 8 ? 0.3 : 0.015);
      }
      // rows lines from line q, out of from (a store)
      send(q, rows, of, live) {
        const V = this.v, { a, n, per, flip, key, N, mix } = V, db = new Float32Array(rows * n), noise = new Float32Array(rows), peak = new Float32Array(rows), low = Math.pow(10, ((this.noise || 0) - 16) / 10); let from = a, till = a + n;
        const mid = this.centre[Math.floor(Math.max(0, Math.min(this.end - 1, (q + rows / 2) / V.v * FS)) / MSG) % SLOTS], lo = (flip ? -mid : mid) - FS / 2, hi = lo + FS; from = Math.max(from, Math.ceil(lo / per)); till = Math.max(from, Math.min(till, Math.floor(hi / per)));
        const M2 = N * 2 - 1, sg = flip ? -1 : 1, of0 = V.D > 1 ? this.low.ref : mid, pos0 = (sg * (a + 0.5) * per - of0) / V.bin * 2, dp = sg * per / V.bin * 2;
        for (let r = 0; r < rows; r++) {
          const y = live ? (q + r) % of.rows : r, o = y * n, d = r * n; let top = 0; for (let i = 0; i < n; i++) if (of.moved[o + i] > top) top = of.moved[o + i];
          if (mix) {   // zoomed in: half of it the plain look, so a line has a soft edge and the noise stays a grain
            const P = of.plain, b = y * N * 2, c0 = 1 / Math.max(1, of.count[y * 2]), c1 = 1 / Math.max(1, of.count[y * 2 + 1]), one = !of.count[y * 2 + 1] || !of.count[y * 2], g = j => (one ? (of.count[y * 2] ? P[b + (j & M2 & ~1)] * c0 : P[b + (j & M2 | 1)] * c1) : P[b + (j & M2)] * (j & 1 ? c1 : c0));
            let was = NaN, p0 = 0, p1 = 0, p2 = 0, p3 = 0;
            for (let i = 0, x = pos0; i < n; i++, x += dp) {
              const j = Math.floor(x), t = x - j; if (j !== was) { was = j; p0 = g(j - 1); p1 = g(j); p2 = g(j + 1); p3 = g(j + 2); }
              const u = 1 - t, e = Math.max(low, (u * u * u * p0 + (3 * t * t * t - 6 * t * t + 4) * p1 + (3 * u * u * u - 6 * u * u + 4) * p2 + t * t * t * p3) / 6), m = Math.max(of.moved[o + i], e * 0.03);
              db[d + i] = 10 * (Math.log10(e) * mix + Math.log10(m) * (1 - mix));
            }
          } else for (let i = 0; i < n; i++) { const e = of.moved[o + i]; db[d + i] = 10 * Math.log10(e > low ? e : low); }
          noise[r] = this.noise; peak[r] = 10 * Math.log10(top + 1e-20); if (live) { of.moved.fill(0, o, o + n); if (mix) { of.plain.fill(0, y * N * 2, (y + 1) * N * 2); of.count[y * 2] = of.count[y * 2 + 1] = 0; } }
        }
        const l = { key, q, rows, a, n, from, till, db, noise, peak, live: !!live };
        if (live) { const w = this.wides.get(q); if (w) { l.wide = w.row; l.mid = w.mid; } }
        if (live && q - this.sent >= V.v / 30) { this.sent = q; l.trace = this.trace(); }
        this.emit(l);
      }
      trace() {   // the plain spectrum of what is on the screen, a carrier's height whatever the look's length
        const { a, n, per, flip, N, bin, D } = this.v, sg = flip ? -1 : 1, M = N - 1, k4 = 4 / N / N, p = (sg * a * per - this.avgOf) / bin, q = (sg * (a + n) * per - this.avgOf) / bin;
        const k0 = Math.max(-N / 2, Math.floor(Math.min(p, q)) - 2), k1 = Math.min(N / 2 - 1, Math.ceil(Math.max(p, q)) + 2), m = Math.max(1, k1 - k0 + 1), db = new Float32Array(m);
        for (let i = 0; i < m; i++) db[flip ? m - 1 - i : i] = 10 * Math.log10(this.avg[(k0 + i) & M] * k4 + 1e-16);
        return { centre: sg * (this.avgOf + (k0 + k1) / 2 * bin), span: m * bin, db, floor: this.noise + 10 * Math.log10(1.5 / N / D) };
      }
      // Work for at most ms, or looks looks: what came last first, then the picture after a zoom. True while there is more.
      run(ms, most) {
        const V = this.v; if (!V || !this.end) return false; const t0 = this.time(), m = V.looks, gap = FS / V.v / m, N = V.N * V.D, room = V.D > 1 ? 6 * V.D : 0; let done = 0;
        if (this.line === null) { this.line = Math.max(0, Math.floor((this.end - 1.5 * N) / FS * V.v)); this.look = Math.max(0, Math.floor((this.line - this.reach) * m)); }
        const out = () => done && (done >= (most || 1e9) || this.time() - t0 > ms);
        if (this.low) this.feed();
        const now = Math.floor((this.end - 1.5 * N) / FS * V.v); if (now - this.line > 2 * V.v) { this.line = now; this.look = Math.max(0, Math.floor((now - this.reach) * m)); this.live = this.store(this.rows); this.wides.clear(); this.job = null; }   // 2 s behind (it stood still, or the processor is too slow): go on from now, or the picture shows what is long over
        for (;;) {
          const c = Math.round((this.look + 0.5) * gap); if (c + N / 2 + room > this.end) break; if (out()) return true;
          if (this.look % m === 0) this.measure(c, Math.floor(this.look / m));
          const half = this.look % 2 === 1; if (this.take(c, half, this.live, this.line, true) && (m === 1 || !half)) this.average();
          this.look++; done++;
          while (this.look / m >= this.line + 1 + this.reach) { this.send(this.line, 1, this.live, true); this.line++; }
        }
        const J = this.job, R = 16; if (!J) return false;
        while (J.top > J.low) {
          if (out()) return true;
          const base = Math.max(J.low, J.top - R), rows = J.top - base; if (!this.block || this.block.rows !== rows) this.block = this.store(rows); else { this.block.moved.fill(0); this.block.count.fill(0); if (this.block.plain) this.block.plain.fill(0); }
          for (let i = Math.max(0, Math.floor((base - this.reach) * m)), e = Math.ceil((J.top + this.reach) * m); i < e; i++) { const c = Math.round((i + 0.5) * gap); if (c + N / 2 + room > this.end) break; if (c - N / 2 - room < Math.max(0, this.end - KEEP)) continue; this.take(c, i % 2 === 1, this.block, base, false); done++; }
          this.send(base, rows, this.block, false); J.top = base;
        }
        this.job = null; return false;
      }
      time() { return typeof performance !== 'undefined' ? performance.now() : Date.now(); }
    }
    return { FS, MSG, Sharp, plan, fft };
  }

  // The worker: messages in are { iq }, { view }, { reset } or { stop }; lines go out. busy: the share of its time spent, told once a second.
  function serve(self, made) {
    const line = l => self.postMessage(l, [l.db.buffer]), s = new made.Sharp(line); let due = false, spent = 0, since = s.time();
    const ch = new MessageChannel(), go = () => { due = false; const t = s.time(); if (s.run(12)) again(); const now = s.time(); spent += now - t; if (now - since > 1000) { self.postMessage({ busy: spent / (now - since) }); spent = 0; since = now; } }, again = () => { if (!due) { due = true; ch.port2.postMessage(0); } };
    ch.port1.onmessage = go;
    self.onmessage = e => { const m = e.data; if (m.iq) s.iq(m.iq); else if (m.view) s.view(m.view); else if (m.reset) s.reset(); again(); };
  }

  const made = make();
  class Hub {
    /* one for a link. o: { subscribe(on): asks the radio, gives a promise of the rate it said; now(): ms; worker: false for none } */
    constructor(o) { this.o = o; this.now = o.now || (() => (root.performance ? root.performance.now() : Date.now())); this.to = null; this.view = ''; this.centre = 0; this.seen = this.asked = this.came = -1e9; this.on = this.no = false; this.busy = 0; this.start(); }
    start() {
      const out = l => { if (l.busy !== undefined) this.busy = l.busy; else if (this.to) this.to.lines(l); };
      if (this.o.worker !== false && root.Worker && root.radioPage) {   // inside Dashboard a worker comes from a file, never from a blob: address
        try { this.w = new root.Worker('iq-worker.js'); this.w.onmessage = e => out(e.data); this.w.onerror = () => { this.w = null; this.local(out); }; return; } catch (e) { this.w = null; }
      } else if (this.o.worker !== false && root.Worker && root.Blob && root.URL && root.URL.createObjectURL) {
        try { const url = root.URL.createObjectURL(new root.Blob(['(' + serve + ')(self,(' + make + ')())'], { type: 'text/javascript' })); this.w = new root.Worker(url); root.URL.revokeObjectURL(url); this.w.onmessage = e => out(e.data); this.w.onerror = () => { this.w = null; this.local(out); }; return; } catch (e) { this.w = null; }
      }
      this.local(out);
    }
    local(out) { this.s = new made.Sharp(out); this.view = ''; }   // no worker: in the page, a little at a time
    step() { if (this.s && !this.due) { this.due = true; const go = () => { this.due = false; if (this.s && this.s.run(5, this.o.looks)) this.step(); }; (this.o.later || (f => root.setTimeout(f, 0)))(go); } }
    // a picture on the screen says what it shows, at each of its frames: the last one to say so gets the lines
    want(fall, v) {
      const now = this.now(); this.seen = now; if (this.to !== fall) { this.to = fall; this.view = ''; }
      const is = JSON.stringify(v); if (is !== this.view) { this.view = is; if (this.w) this.w.postMessage({ view: v }); else if (this.s) { this.s.view(v); this.step(); } }
      if (!this.no && now - this.came > 1500 && now - this.asked > (this.on ? 10000 : 3000)) { this.asked = now; this.on = true; this.o.subscribe(true).then(rate => { if (rate === 0) { this.no = true; this.on = false; } }, () => {}); }   // refused while a backup runs: asked again
    }
    iq(f) {
      const now = this.now(); if (now - this.seen > 2000) return this.off();   // nothing on the screen here: another page's
      if (now - this.came > 1000) this.send({ reset: 1 }); this.came = now; this.centre = f.centre_hz; this.send({ iq: { counter: f.counter, format: f.format, centre_hz: f.centre_hz, body: f.body } });
    }
    send(m) { if (this.w) this.w.postMessage(m); else if (this.s) { if (m.iq) { this.s.iq(m.iq); this.step(); } else this.s.reset(); } }
    off() { if (this.on) { this.on = false; this.asked = -1e9; this.o.subscribe(false).catch(() => {}); } }
    tick() { if (this.on && this.now() - this.seen > 2000) this.off(); }   // nothing on the screen for 2 s
    close() { if (this.w) this.w.terminate(); this.w = this.s = this.to = null; this.on = false; this.no = true; }
  }

  // The hub of a session, made when the first picture asks; null where the radio or the link has no I/Q. Playing or not, stream 5 is not touched.
  const hubs = new WeakMap();
  function link(s) {
    const O = root.Oproto; if (!s || !s.connected || !O || !s.has2 || !s.has2(O.Cap2.IQ)) return null; let h = hubs.get(s); if (h) return h.no ? null : h;
    h = new Hub({ subscribe: on => s.subscribe(O.Stream.IQ, on ? 1 : 0, 0).then(r => (r ? r.rate : 0)) }); hubs.set(s, h);
    s.on('iq', f => h.iq(f)).on('close', () => { h.close(); hubs.delete(s); }); return h;
  }

  const api = Object.assign({ make, serve, Hub, link }, made);
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.PmrIq = api;
})(typeof window !== 'undefined' ? window : globalThis);
