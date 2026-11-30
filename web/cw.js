/* CW in the page, as firmware/cwtext does it: the timing (Farnsworth too), the Koch order, the
 * lesson generator and grading, the preset fields, a send queue that hands the radio a word at a
 * time (so Clear stops a long send after the word the radio has), and the trainer's sidetone. */
(function (root) {
  'use strict';
  const MORSE = {
    A: '.-', B: '-...', C: '-.-.', D: '-..', E: '.', F: '..-.', G: '--.', H: '....', I: '..', J: '.---', K: '-.-',
    L: '.-..', M: '--', N: '-.', O: '---', P: '.--.', Q: '--.-', R: '.-.', S: '...', T: '-', U: '..-', V: '...-',
    W: '.--', X: '-..-', Y: '-.--', Z: '--..', 0: '-----', 1: '.----', 2: '..---', 3: '...--', 4: '....-',
    5: '.....', 6: '-....', 7: '--...', 8: '---..', 9: '----.', '.': '.-.-.-', ',': '--..--', '?': '..--..',
    "'": '.----.', '!': '-.-.--', '/': '-..-.', '(': '-.--.', ')': '-.--.-', '&': '.-...', ':': '---...',
    ';': '-.-.-.', '=': '-...-', '+': '.-.-.', '-': '-....-', '_': '..--.-', '"': '.-..-.', $: '...-..-', '@': '.--.-.',
  };
  const KOCH = 'KMRSUAPTLOWI.NJEF0Y,VG5/Q9ZH38B?427C1D6X';
  const LESSONS = KOCH.length - 1; // lesson n uses the first n + 1 characters
  const PRESETS = [
    { name: 'CQ', text: 'CQ CQ CQ DE {CALL} {CALL} K' },
    { name: 'Report', text: 'TU UR 5NN 5NN {NR} BK' },
    { name: 'Locator', text: 'QTH {GRID} {GRID}' },
    { name: '73', text: 'TU 73 DE {CALL} <SK>' },
  ];

  function times(wpm, eff) {
    const d = Math.round(1200 / wpm), t = { dit: d, dah: 3 * d, elem: d, char: 3 * d, word: 7 * d };
    if (eff && eff < wpm) {
      const num = 60000 * wpm - 37200 * eff, den = 19 * eff * wpm;
      t.char = Math.round(3 * num / den); t.word = Math.round(7 * num / den);
    }
    return t;
  }
  // Key-down spans [start, length] in ms and the total (with the gap after the last letter), as cwt_step keys them.
  function elements(text, t) {
    const on = [];
    let at = 0, joined = false;
    for (const ch of String(text).toUpperCase()) {
      if (ch === '<') { joined = true; continue; }
      if (ch === '>') { if (joined) at += t.char - t.elem; joined = false; continue; }
      if (ch === ' ' || ch === '\n' || ch === '\r') { at += t.word - t.char; continue; }
      const m = MORSE[ch];
      if (!m) continue;
      for (let i = 0; i < m.length; i++) {
        const len = m[i] === '-' ? t.dah : t.dit;
        on.push([at, len]);
        at += len + (i < m.length - 1 || joined ? t.elem : t.char);
      }
    }
    return { on, total: at };
  }
  const duration = (text, t) => elements(text, t).total;

  function expand(tmpl, f) {
    let usedNr = false;
    const missing = [];
    const text = tmpl.replace(/\{([^{}]*)\}/g, (all, name) => {
      switch (name.toUpperCase()) {
        case 'CALL': if (!f.call) missing.push('callsign'); return f.call || '';
        case 'GRID': if (!f.grid) missing.push('grid'); return f.grid || '';
        case 'UTC': { const m = f.utcMin; return String(Math.floor(m / 60) % 24).padStart(2, '0') + String(m % 60).padStart(2, '0'); }
        case 'NR': usedNr = true; return String(f.serial).padStart(3, '0');
        default: return all;
      }
    });
    return { text, usedNr, missing };
  }
  const utcMin = d => d.getUTCHours() * 60 + d.getUTCMinutes();

  function lesson(n, seed, groupLen, groups) {
    if (!(n >= 1 && n <= LESSONS)) return '';
    let x = (seed >>> 0) || 1;
    const out = [];
    for (let g = 0; g < groups; g++) {
      let w = '';
      for (let i = 0; i < groupLen; i++) {
        x = (x ^ (x << 13)) >>> 0; x = (x ^ (x >>> 17)) >>> 0; x = (x ^ (x << 5)) >>> 0;
        w += KOCH[x % (n + 1)];
      }
      out.push(w);
    }
    return out.join(' ');
  }
  // Groups in order, characters by position, case ignored; extra copied characters count against.
  function grade(sent, copied) {
    const a = String(sent).toUpperCase().split(/\s+/).filter(Boolean), b = String(copied).toUpperCase().split(/\s+/).filter(Boolean);
    const r = { sent: 0, right: 0, extra: 0, pct: 100, per: {} };
    for (let g = 0; g < Math.max(a.length, b.length); g++) {
      const s = a[g] || '', c = b[g] || '';
      for (let i = 0; i < s.length; i++) {
        const ok = s[i] === c[i];
        r.sent++; if (ok) r.right++;
        const p = r.per[s[i]] || (r.per[s[i]] = [0, 0]);
        p[0]++; if (ok) p[1]++;
      }
      r.extra += Math.max(0, c.length - s.length);
    }
    const all = r.sent + r.extra;
    r.pct = all ? Math.floor(r.right * 100 / all) : 100;
    return r;
  }
  // The trainer's progress: each graded lesson kept, the next lesson once a copy reaches 90%.
  function record(p, n, pct, at) {
    const history = (p.history || []).concat([{ lesson: n, pct, at }]).slice(-200);
    return { lesson: pct >= 90 && n === p.lesson ? Math.min(LESSONS, n + 1) : p.lesson, history };
  }

  // The page's send queue: the page keeps it and hands the radio a word at a time, so Clear stops a long send.
  // A 1.1 radio says what its keyer still holds (TEXT_STATE): then the next word goes when the radio holds LOW
  // characters or fewer, by the radio's own speed. Without it, when the word before is 80% sent by the page's speed.
  class Sender {
    constructor(send) { this.send = send; this.words = []; this.nextAt = 0; this.busyUntil = 0; this.t = times(20); }
    setSpeed(wpm, eff) { this.t = times(wpm, eff); }
    radio(ts) { this.rq = ts ? { queued: ts.queued, room: ts.room, wpm: ts.wpm } : null; }
    add(text) {
      const words = String(text).trim().split(/\s+/).filter(Boolean);
      for (const w of words) this.words.push(w + ' ');
      return words.length > 0;
    }
    clear() { const n = this.words.length; this.words = []; return n; }
    get queued() { return this.words.join('').trim(); }
    sending(now) { return this.words.length > 0 || (this.rq ? this.rq.queued > 0 : now < this.busyUntil); }
    tick(now) {
      if (!this.words.length) return null;
      const w = this.words[0], rq = this.rq;
      if (rq ? rq.queued > Sender.LOW || w.length > rq.room : now < this.nextAt) return null;
      if (!this.send(w)) return null;
      this.words.shift();
      if (rq) { rq.queued += w.length; rq.room -= w.length; return w; }
      const d = duration(w, this.t), start = Math.max(now, this.busyUntil);
      this.busyUntil = start + d; this.nextAt = start + 0.8 * d;
      return w;
    }
  }

  Sender.LOW = 8;

  // The trainer's sidetone: one oscillator, its gain shaped with 5 ms edges so the keying doesn't click.
  function play(ctx, text, t, hz) {
    const osc = ctx.createOscillator(), gain = ctx.createGain(), t0 = ctx.currentTime + 0.1, edge = 0.005;
    osc.frequency.value = hz; gain.gain.value = 0;
    osc.connect(gain).connect(ctx.destination);
    const { on, total } = elements(text, t);
    for (const [s, len] of on) {
      const a = t0 + s / 1000, b = a + len / 1000;
      gain.gain.setValueAtTime(0, a); gain.gain.linearRampToValueAtTime(0.4, a + edge);
      gain.gain.setValueAtTime(0.4, b - edge); gain.gain.linearRampToValueAtTime(0, b);
    }
    osc.start(t0); osc.stop(t0 + total / 1000 + 0.05);
    return { ms: total + 150, stop: () => { try { osc.stop(); } catch (e) { /* already stopped */ } } };
  }

  const api = { MORSE, KOCH, LESSONS, PRESETS, times, elements, duration, expand, utcMin, lesson, grade, record, Sender, play };
  root.OprotoCw = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
