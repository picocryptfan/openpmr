/* The SWR sweep (roadmap 26): a sweep's points, SWR and return loss, the lowest point and the 2:1 and 1.5:1 bands,
 * saved sweeps in the browser's storage, and CSV. No DOM: web/sweep-ui.js draws it, web/test/sweep.test.js checks it.
 * SWR and return loss only: the radio's bridge has two scalar detectors and no phase, so no impedance.
 *
 * A point's SWR is kept as the firmware keeps it (firmware/swrsweep): x100, rounded; null when it was not read
 * (forward power under 0.25 W, or no reading: never filled in); Infinity when the reflected power was at or above the
 * forward power. The figures follow firmware/sweepcalc (#160) rule for rule: the lowest point is the first one with
 * the lowest known SWR; each band edge is found by walking out from the lowest point while the points stay inside
 * (the 2:1 band at or under 2.00, the 1.5:1 band under 1.50), then interpolating linearly in Hz between the last point
 * inside and the first outside, rounded to the nearest Hz. An edge is "open" when the band runs to the sweep's end,
 * and "unknown" when the next point was not read; in both cases its hz is the last point inside, never the edge.
 * An outside point of infinite SWR puts the edge on the last point inside.
 * A sweep's madeUp is true for made-up data (the stand-in): it stays with the sweep through renaming, saving, loading
 * and CSV out and back, so made-up data is never taken for a real sweep. */
(function (root) {
  'use strict';
  const UNREAD = 0, INF = 0xFFFF;               // the firmware's swr[] values, used in saved sweeps
  const POINTS_MIN = 2, POINTS_MAX = 4096;      // the radio sends 2 to 256 (SWS_POINTS_MAX); a file may hold more
  const MIN_CALC_W = 0.25;                      // SWS_MIN_CALC_W: forward power under this is not read
  const LIMIT_2_1 = 200, LIMIT_15_1 = 150;      // SWC_LIMIT_2_1 (at or under), SWC_LIMIT_15_1 (under)
  const RL_CAP_DB = 50;                         // SWC_RL_CAP_DB: SWR 1.00, shown as "over 46 dB"
  const SAVED_MAX = 50, KEY = 'swr-sweeps';
  const f32 = Math.fround;

  // sws_swr_x100: forward and reflected watts to SWR x100, in the firmware's single precision
  function swrX100(fwd, rev) {
    if (!(fwd >= MIN_CALC_W)) return null;
    if (!(rev > 0)) rev = 0;
    const rho = f32(Math.sqrt(f32(f32(rev) / f32(fwd))));
    if (rho >= 1) return Infinity;
    const x = f32(f32(f32(f32(1 + rho) / f32(1 - rho)) * 100) + 0.5);
    if (!(x < INF)) return Infinity;
    return x < 100 ? 100 : Math.floor(x);
  }

  // swc_return_loss: { state: 'unknown' | 'ok' | 'capped', db }
  function returnLoss(s) {
    if (s === null || s === undefined || !(s >= 100)) return { state: 'unknown', db: null };
    if (s === Infinity) return { state: 'ok', db: 0 };
    if (s === 100) return { state: 'capped', db: RL_CAP_DB };
    return { state: 'ok', db: -20 * Math.log10((s - 100) / (s + 100)) };
  }

  // swrsweep's point_hz: point i of n over lo..hi, rounded down
  const pointHz = (lo, hi, n, i) => lo + Math.floor((hi - lo) * i / (n - 1));

  // A sweep as the radio holds it (lo_hz, hi_hz and swr[] x100 with 0 unread and 0xFFFF infinite) -> a sweep
  function fromRadio(lo, hi, arr, name, at) {
    const n = arr.length;
    const points = Array.from(arr, (v, i) => ({ hz: pointHz(lo, hi, n, i), swr: v === UNREAD ? null : v === INF ? Infinity : v }));
    return { name: name || '', at: at || 0, madeUp: false, points };
  }

  const inside = (v, limit, strict) => v !== null && v !== Infinity && (strict ? v < limit : v <= limit);

  // the point where the line from (fi, si) to (fj, sj) reaches limit, rounded half away from zero as sweepcalc does
  function interp(fi, si, fj, sj, limit) {
    if (sj === Infinity) return fi;
    const num = (fj - fi) * (limit - si), den = sj - si, h = Math.floor(den / 2);
    const q = num >= 0 ? Math.floor((num + h) / den) : -Math.floor((-num + h) / den);
    return fi + q;
  }
  function edge(p, best, dir, limit, strict) {
    for (let k = best; ; k += dir) {
      const j = k + dir;
      if (j < 0 || j >= p.length) return { state: 'open', hz: p[k].hz };
      if (p[j].swr === null) return { state: 'unknown', hz: p[k].hz };
      if (!inside(p[j].swr, limit, strict)) return { state: 'found', hz: interp(p[k].hz, p[k].swr, p[j].hz, p[j].swr, limit) };
    }
  }
  function band(p, best, limit, strict) {
    const b = { found: false, lo: null, hi: null, bwKnown: false, bwHz: 0 };
    if (!inside(p[best].swr, limit, strict)) return b;
    b.found = true; b.lo = edge(p, best, -1, limit, strict); b.hi = edge(p, best, +1, limit, strict);
    if (b.lo.state === 'found' && b.hi.state === 'found') { b.bwKnown = true; b.bwHz = b.hi.hz - b.lo.hz; }
    return b;
  }
  // a sweep's points in order, rising in frequency, 2 to POINTS_MAX of them: '' when they are, else why not
  function check(points) {
    if (!Array.isArray(points) || points.length < POINTS_MIN) return 'A sweep needs at least ' + POINTS_MIN + ' points.';
    if (points.length > POINTS_MAX) return 'A sweep holds at most ' + POINTS_MAX + ' points; this one has ' + points.length + '.';
    for (let i = 1; i < points.length; i++) if (!(points[i].hz > points[i - 1].hz)) return 'The frequencies must rise from point to point; point ' + (i + 1) + ' does not.';
    return '';
  }
  // swc_calc: { known, why, best: { idx, hz, swr, rl }, band21, band15 }; known is false with no known point or bad points
  function calc(sweep) {
    const p = sweep && sweep.points;
    const r = { known: false, why: check(p), best: null, band21: null, band15: null, unread: 0 };
    if (r.why) return r;
    let best = -1;
    p.forEach((x, i) => { if (x.swr === null) r.unread++; else if (best < 0 || x.swr < p[best].swr) best = i; });
    if (best < 0) { r.why = 'No point of this sweep was read.'; return r; }
    r.known = true;
    r.best = { idx: best, hz: p[best].hz, swr: p[best].swr, rl: returnLoss(p[best].swr) };
    r.band21 = band(p, best, LIMIT_2_1, false);
    r.band15 = band(p, best, LIMIT_15_1, true);
    return r;
  }

  // Words for the page
  const mhz = hz => (hz / 1e6).toFixed(hz % 1000 ? 6 : 3);
  const swrText = s => s === null ? 'not read' : s === Infinity ? 'no match (reflected at or above forward)' : (s / 100).toFixed(2);
  function rlText(rl) {
    return rl.state === 'unknown' ? 'not known' : rl.state === 'capped' ? 'over 46 dB' : rl.db.toFixed(1) + ' dB';
  }
  function bandText(b) {
    if (!b || !b.found) return 'none: the lowest point is outside it';
    const side = (e, word) => e.state === 'found' ? mhz(e.hz) + ' MHz'
      : (e.state === 'open' ? word + ' the sweep (past ' : 'not known (a point not read next to ') + mhz(e.hz) + ' MHz)';
    const span = side(b.lo, 'below') + ' to ' + side(b.hi, 'above');
    return b.bwKnown ? (b.bwHz / 1000).toFixed(1) + ' kHz, ' + span : 'at least ' + ((b.hi.hz - b.lo.hz) / 1000).toFixed(1) + ' kHz, ' + span;
  }

  // The curve as runs of [hz, value] between unread points, so a gap shows where nothing was read
  function runs(sweep, kind) {
    const out = []; let cur = null;
    for (const x of sweep.points) {
      let v = null;
      if (x.swr !== null) v = kind === 'rl' ? returnLoss(x.swr).db : x.swr === Infinity ? Infinity : x.swr / 100;
      if (v === null) { cur = null; continue; }
      if (!cur) out.push(cur = []);
      cur.push([x.hz, v]);
    }
    return out;
  }

  // CSV: frequency in Hz, SWR to two places ("inf" for no match), return loss in dB; a point not read has empty cells.
  // A made-up sweep starts with the MADE_UP comment line, and parseCsv reads it back.
  const MADE_UP = '# made up: not read from a radio, only to show how a sweep looks';
  function toCsv(sweep) {
    const rows = (sweep.madeUp ? [MADE_UP] : []).concat('frequency_hz,swr,return_loss_db');
    for (const x of sweep.points) {
      if (x.swr === null) { rows.push(x.hz + ',,'); continue; }
      const rl = returnLoss(x.swr);
      rows.push(x.hz + ',' + (x.swr === Infinity ? 'inf' : (x.swr / 100).toFixed(2)) + ',' + rl.db.toFixed(2));
    }
    return rows.join('\r\n') + '\r\n';
  }
  function csvName(sweep) {
    const d = new Date(sweep.at || 0).toISOString().slice(0, 16).replace(/[-:]/g, '').replace('T', '-');
    return ('swr-' + (sweep.name ? sweep.name + '-' : '') + d).replace(/[^A-Za-z0-9-]+/g, '_') + '.csv';
  }

  // A CSV with a header row: a frequency column whose name gives its unit (Hz, kHz or MHz), and either an SWR column or
  // forward and reflected power columns in watts. An empty cell, "-" or "not read" is a point not read; "inf" is no match.
  // Returns { sweep } or { error }.
  function parseCsv(text, name, at) {
    const all = String(text).split(/\r?\n/).map(l => l.trim());
    const madeUp = all.some(l => /^#\s*made up\b/i.test(l));
    const lines = all.filter(l => l && !l.startsWith('#'));
    if (!lines.length) return { error: 'The file is empty.' };
    const sep = lines[0].includes(';') && !lines[0].includes(',') ? ';' : lines[0].includes('\t') ? '\t' : ',';
    const head = lines[0].split(sep).map(h => h.trim().toLowerCase().replace(/^"|"$/g, ''));
    const col = re => head.findIndex(h => re.test(h));
    const fi = col(/^(freq|frequency)/);
    if (fi < 0) return { error: 'No frequency column: the first row must name one, such as frequency_hz.' };
    const unit = /mhz/.test(head[fi]) ? 1e6 : /khz/.test(head[fi]) ? 1e3 : /hz/.test(head[fi]) ? 1 : 0;
    if (!unit) return { error: 'The frequency column\'s name must give its unit: Hz, kHz or MHz (frequency_hz, for one).' };
    const si = col(/^swr/), fw = col(/^(forward|fwd)/), rv = col(/^(reflected|refl|rev|reverse)/);
    if (si < 0 && (fw < 0 || rv < 0)) return { error: 'No SWR column, and no forward and reflected power columns.' };
    const blank = c => c === undefined || c === '' || c === '-' || c === 'not read';
    const points = [];
    for (let n = 1; n < lines.length; n++) {
      const c = lines[n].split(sep).map(x => x.trim().toLowerCase().replace(/^"|"$/g, ''));
      const f = Number(c[fi]);
      if (c[fi] === '' || !Number.isFinite(f)) return { error: 'Row ' + (n + 1) + ': the frequency is not a number.' };
      const hz = Math.round(f * unit);
      let swr;
      if (si >= 0) {
        const s = c[si];
        if (blank(s)) swr = null;
        else if (s === 'inf' || s === 'infinity') swr = Infinity;
        else if (Number.isFinite(Number(s)) && Number(s) >= 1) swr = Math.round(Number(s) * 100);
        else return { error: 'Row ' + (n + 1) + ': the SWR is not a number of 1 or more.' };
      } else {
        if (blank(c[fw]) || blank(c[rv])) swr = null;
        else if (Number.isFinite(Number(c[fw])) && Number.isFinite(Number(c[rv]))) swr = swrX100(Number(c[fw]), Number(c[rv]));
        else return { error: 'Row ' + (n + 1) + ': the power is not a number.' };
      }
      points.push({ hz, swr });
    }
    const sweep = { name: name || '', at: at || 0, madeUp, points };
    const why = check(points);
    return why ? { error: why } : { sweep };
  }

  // Saved sweeps, in a Storage (localStorage on the page); a storage that is off keeps nothing. Each kept as the radio
  // keeps it: hz[] and swr[] x100 with 0 not read and 65535 no match.
  const pack = (s, id) => ({ v: 1, id, name: s.name || '', at: s.at || 0, madeUp: !!s.madeUp, hz: s.points.map(x => x.hz),
    swr: s.points.map(x => x.swr === null ? UNREAD : x.swr === Infinity ? INF : x.swr) });
  const unpack = o => ({ id: o.id, name: o.name, at: o.at, madeUp: o.madeUp === true,
    points: o.hz.map((hz, i) => ({ hz, swr: o.swr[i] === UNREAD ? null : o.swr[i] === INF ? Infinity : o.swr[i] })) });
  function store(st) {
    const read = () => {
      if (!st) return [];
      try { const a = JSON.parse(st.getItem(KEY) || '[]'); return Array.isArray(a) ? a.filter(o => o && o.v === 1 && Array.isArray(o.hz) && Array.isArray(o.swr) && o.hz.length === o.swr.length) : []; }
      catch (e) { return []; }
    };
    const write = a => { try { st.setItem(KEY, JSON.stringify(a)); return ''; } catch (e) { return 'The browser would not keep it: its storage is full or off.'; } };
    return {
      list: () => read().map(unpack),
      get: id => { const o = read().find(x => x.id === id); return o ? unpack(o) : null; },
      // -> { id } or { error }
      save(sweep) {
        if (!st) return { error: 'This browser keeps nothing for this page, so the sweep can\'t be saved.' };
        const why = check(sweep && sweep.points);
        if (why) return { error: why };
        const a = read();
        if (a.length >= SAVED_MAX) return { error: 'There are ' + SAVED_MAX + ' saved sweeps already. Delete one first.' };
        const id = a.reduce((m, o) => Math.max(m, o.id), 0) + 1;
        a.push(pack(sweep, id));
        const err = write(a);
        return err ? { error: err } : { id };
      },
      remove(id) { const a = read(), b = a.filter(o => o.id !== id); if (b.length !== a.length) write(b); return b.length !== a.length; },
    };
  }

  // The stand-in until the radio sends sweeps: a made-up 59-point pass over 7.000 to 7.300 MHz, one point not read
  function standIn(at) {
    const arr = [];
    for (let i = 0; i < 59; i++) {
      const d = (i - 34) / 14;
      arr.push(i === 9 ? UNREAD : Math.round(115 + 110 * d * d));
    }
    return Object.assign(fromRadio(7000000, 7300000, arr, 'Stand-in (made up)', at), { madeUp: true });
  }

  // The radio's own sweep over the link (SWEEP), for one session: one key starts it, the same key stops it, and the points come
  // as they are read. The radio picks the band it is on and the power; every refusal and end is in its words. A start goes
  // out only from press(), which the key's own click calls. hub: the page's one stop (txstop.js); say(text); change().
  const NOT = 8, FLAT = 2, RUNS = 1, DONE = 1, ANSWER_MS = 3000;
  class Run {
    constructor(session, o) {
      this.s = session; this.hub = o.hub; this.say = o.say || (() => {}); this.change = o.change || (() => {});
      this.O = o.O || root.Oproto || require('./oproto.js');
      this.timer = 'timer' in o ? o.timer : (fn, ms) => setTimeout(fn, ms);
      this.st = null; this.rows = []; this.asked = null; this.mine = false; this.told = false; this.wanted = '';
    }
    can() { return !!this.s.connected && this.s.has2(this.O.Cap2.SWEEP); }
    runs() { return !!this.st && this.st.run === RUNS; }
    busy() { return this.runs() || !!this.asked; }
    send(op) { return this.s.send(this.O.T.SWEEP, { op }); }
    // the key: starts, or stops what runs, whoever started it
    press() {
      if (this.busy()) return this.stop();
      if (!this.can()) return false;
      if (this.s.access !== this.O.Access.CONTROL) { this.say('Ask for control first: a sweep transmits.'); return false; }
      const seq = this.send(this.O.SweepOp.START);
      if (seq < 0) { this.say((this.s.connected && this.s.barredBy) || 'Not connected.'); return false; }
      const asked = this.asked = { seq };
      this.mine = true; this.told = false;
      this.hub.report('sweep', true);
      this.say('');
      if (this.timer) {
        const h = this.timer(() => { if (this.asked === asked) this.noAnswer(); }, ANSWER_MS);
        if (h && h.unref) h.unref();
      }
      this.change();
      return true;
    }
    // no control needed; true: sent, and the radio's state confirms it
    stop() { return !!this.s.connected && (this.can() || this.runs()) && this.send(this.O.SweepOp.STOP) >= 0; }
    noAnswer() {
      this.asked = null; this.mine = false;
      this.stop();
      this.say("The radio didn't answer: Stop was sent. Check the radio.");
      if (!this.runs()) this.hub.drop('sweep');
      this.change();
    }
    // the page is closed or hidden: the sweep it started ends
    leave() { return this.mine && this.busy() && this.stop(); }
    // every SWEEP frame; seq: its sequence, the start's own for its answer
    frame(f, seq) {
      const Op = this.O.SweepOp;
      if (f.op === Op.POINTS) {
        if (!this.st || f.id !== this.st.id) return;
        f.points.forEach((p, i) => { this.rows[f.first + i] = p; });
        this.change();
        return;
      }
      if (f.op !== Op.STATE) return;
      if (f.flags & NOT) { this.say(f.text); this.told = true; return; }   // why a start was refused; its ERROR follows
      const was = this.runs(), next = !this.st || this.st.id !== f.id;
      if (next) this.rows = [];
      this.st = f;
      if (this.asked && seq === this.asked.seq) this.asked = null;
      if (this.runs()) this.hub.report('sweep', true);
      else if (!this.asked) this.hub.report('sweep', false);
      if (was && !this.runs()) { this.mine = false; this.say(f.end !== DONE || f.flags & FLAT ? f.text : ''); }
      else if (next && this.runs()) this.say('');
      // points this page missed (it came late, or a frame was lost): asked for once a sweep and state
      const key = f.id + ' ' + f.run;
      if ((next || !this.runs()) && this.wanted !== key && this.count() < f.done) { this.wanted = key; this.send(Op.ASK); }
      this.change();
    }
    count() { let n = 0; while (this.rows[n]) n++; return n; }
    // an ERROR about SWEEP: the start's refusal, in the radio's words when it sent them
    error(f) {
      if (f.about_type !== this.O.T.SWEEP || !this.asked || f.about_seq !== this.asked.seq) return false;
      this.asked = null; this.mine = false;
      if (!this.told) this.say(f.code === this.O.Err.LISTEN_ONLY ? 'Ask for control first: a sweep transmits.' : 'No sweep: ' + (this.O.ERRORS[f.code] || 'code ' + f.code) + '.');
      if (!this.runs()) this.hub.drop('sweep');
      this.change();
      return true;
    }
    closed() { this.asked = null; this.mine = false; if (this.runs()) this.st = Object.assign({}, this.st, { run: 2 }); }
    // the points so far as a sweep, the span its ends, so the chart is the whole band from the first point on; null: none
    sweep(at, madeUp) {
      if (!this.st || !this.st.total) return null;
      const points = this.rows.slice(0, this.st.total).filter(Boolean).map(([hz, v]) => ({ hz, swr: v === UNREAD ? null : v === INF ? Infinity : v }));
      return { name: '', at: at || 0, madeUp: !!madeUp, points, span: [this.st.lo_hz, this.st.hi_hz] };
    }
  }

  const api = { Run, UNREAD, INF, MADE_UP, POINTS_MIN, POINTS_MAX, LIMIT_2_1, LIMIT_15_1, RL_CAP_DB, SAVED_MAX, KEY,
    swrX100, returnLoss, pointHz, fromRadio, calc, runs, toCsv, csvName, parseCsv, store, standIn,
    mhz, swrText, rlText, bandText };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.Sweep = api;
})(typeof window !== 'undefined' ? window : globalThis);
