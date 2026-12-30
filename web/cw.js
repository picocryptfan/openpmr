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
  // A stop anywhere ends the words here too. The radio doesn't always say that one came (its own PTT, another program, a
  // protection), so its queue is held against the clock: characters gone sooner than its keyer can key them were dropped,
  // and so were those it held when it went off the air. radio() and offAir() answer true then: the caller clears both.
  // A queue that runs dry because the next word is late has taken its time, and goes on.
  // send(word) gives the message's number (or true, false); ask() has the radio say its queue once more.
  class Sender {
    constructor(send, ask) { this.send = send; this.ask = ask; this.words = []; this.nextAt = 0; this.busyUntil = 0; this.t = times(20); this.forget(); }
    setSpeed(wpm, eff) { this.t = times(wpm, eff); }
    // nothing known of what the radio holds: base its last word of that, given the text since, seq the message not answered yet
    forget() { this.base = null; this.given = ''; this.since = 0; this.seq = null; this.gaveAt = -Infinity; this.saidAt = -Infinity; this.heldAt = null; this.waits = false; }
    // the shortest time the keyer needs for n characters gone from the total it held last, the one it was in left out
    need(total, left, wpm) {
      const gone = this.given.slice(Math.max(0, this.given.length - total), this.given.length - left), t = times(Math.max(5, wpm || 20));
      const one = c => (c === ' ' ? t.word - t.char : duration(c, t));
      let sum = 0, most = 0;
      for (const c of gone) { const d = one(c); sum += d; most = Math.max(most, d); }
      return sum - most;
    }
    radio(ts, now) {
      if (!ts) { this.rq = null; this.forget(); return false; }
      if (now === undefined) { this.rq = { queued: ts.queued, room: ts.room, wpm: ts.wpm }; return false; }
      if (this.seq !== null && ts.seq !== undefined && ts.seq !== this.seq && now - this.gaveAt < Sender.ANSWER) return false;   // said before it had the last word
      const total = this.base ? this.base.queued + this.since : 0, wpm = Math.max(ts.wpm || 0, this.base ? this.base.wpm || 0 : 0);
      const cut = !!this.base && !this.waits && total > ts.queued && this.need(total, ts.queued, wpm) > (now - this.base.at) * 1.25 + Sender.SLACK;
      this.rq = { queued: ts.queued, room: ts.room, wpm: ts.wpm };
      this.seq = null; this.since = 0; this.saidAt = now;
      this.base = { queued: ts.queued, wpm: ts.wpm, at: now };
      if (!ts.queued) { this.waits = false; this.heldAt = null; this.given = ''; } else if (this.heldAt === null) this.heldAt = now;
      return cut;
    }
    // the radio went off the air: true when it still held text, by its last word and the clock
    offAir(now) {
      if (this.waits) return false;
      if (!this.rq) return now < this.busyUntil - Sender.SLACK && (this.words.length > 0 || now - this.gaveAt < Sender.ANSWER);
      const b = this.base;
      if (!b || !b.queued || this.heldAt === null || now - this.heldAt < Sender.SLACK / 2) return false;   // taken as it went off: that text is still to come
      return now < b.at + 0.8 * this.need(b.queued + this.since, this.since, b.wpm) - Sender.SLACK / 2;
    }
    // words are held here, or one went that the radio has not answered, or only just did: a stop now has something to end
    holds(now) { return this.words.length > 0 || this.seq !== null || now - this.gaveAt < Sender.ANSWER; }
    add(text) {
      const words = String(text).trim().split(/\s+/).filter(Boolean);
      for (const w of words) this.words.push(w + ' ');
      return words.length > 0;
    }
    // text added after this waits until the radio says that the old one is gone (tick)
    clear() { const n = this.words.length, old = !!this.rq && (this.rq.queued > 0 || this.seq !== null); this.words = []; this.forget(); this.waits = old; return n; }
    // control or the link gone: the radio drops what it held, and its next TEXT_STATE says what it holds
    lost() { this.clear(); this.rq = null; this.waits = false; this.nextAt = this.busyUntil = 0; }
    get queued() { return this.words.join('').trim(); }
    sending(now) { return this.words.length > 0 || (this.rq ? this.rq.queued > 0 : now < this.busyUntil); }
    tick(now) {
      if (!this.words.length) return null;
      const w = this.words[0], rq = this.rq;
      if (rq && rq.queued > 0 && now - this.saidAt > Sender.QUIET) {   // it says so by itself twice a second while it holds text
        if (this.saidAt !== -Infinity && this.ask) this.ask();
        this.saidAt = now;
      }
      if (this.waits) {
        if (this.waitsAt === undefined) this.waitsAt = now;
        if (now - this.waitsAt < Sender.ANSWER) return null;
        this.waits = false;
      }
      this.waitsAt = undefined;
      if (rq ? rq.queued > Sender.LOW || w.length > rq.room : now < this.nextAt) return null;
      const seq = this.send(w);
      if (seq === false || seq === undefined || seq === null) return null;
      this.words.shift();
      this.gaveAt = now; this.given += w; this.since += w.length;
      this.seq = typeof seq === 'number' ? seq : null;
      if (rq) { rq.queued += w.length; rq.room -= w.length; return w; }
      const d = duration(w, this.t), start = Math.max(now, this.busyUntil);
      this.busyUntil = start + d; this.nextAt = start + 0.8 * d;
      return w;
    }
  }

  Sender.LOW = 8;
  Sender.SLACK = 700;    // ms: a word of the radio's half a second late, and the last one not
  Sender.QUIET = 700;    // no word of its queue for this long: it is asked
  Sender.ANSWER = 1500;  // a message not answered by then is lost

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

  // The presets are A-CALL's eight slots on the radio (firmware/acall, Settings group 12): one store, so a text set on
  // the radio's keypad shows here and one saved here shows there. Item ids are 0x4000 + the store id.
  const SLOTS = 8, SLOT_MAX = 32;
  const slotItem = n => 0x4000 + 686 + 16 * n;   // "Slot n+1 text", up to 32 characters
  const slotOnItem = n => 0x4000 + 678 + n;      // "Slot n+1 on"
  // The radio shows an empty text row as its zero text, "empty" (settings.h st_text_value).
  const slotText = s => (s && s.text && s.text !== 'empty' ? s.text : '');
  // Every slot as { n, on, text } over the link (SET_GET); null when the radio has no A-CALL rows.
  async function readSlots(session, T) {
    const out = [];
    for (let n = 0; n < SLOTS; n++) {
      let t, o;
      try { t = await session.request(T.SET_GET, { item: slotItem(n) }, [T.SETTING]); o = await session.request(T.SET_GET, { item: slotOnItem(n) }, [T.SETTING]); }
      catch (e) { return null; }
      out.push({ n, on: !!o.value, text: slotText(t) });
    }
    return out;
  }
  async function readSlot(session, T, n) {
    const t = await session.request(T.SET_GET, { item: slotItem(n) }, [T.SETTING]), o = await session.request(T.SET_GET, { item: slotOnItem(n) }, [T.SETTING]);
    return { n, on: !!o.value, text: slotText(t) };
  }
  // SET_TEXT on the slot's row; the radio refuses a text over 32 characters or one with a character it can't hold.
  async function writeSlot(session, T, n, text) {
    const t = String(text).trim();
    if (t.length > SLOT_MAX) throw new Error('A slot holds ' + SLOT_MAX + ' characters at most.');
    return slotText(await session.request(T.SET_TEXT, { item: slotItem(n), text: t }, [T.SETTING]));
  }

  const api = { MORSE, KOCH, LESSONS, PRESETS, SLOTS, SLOT_MAX, slotItem, slotOnItem, readSlots, readSlot, writeSlot, times, elements, duration, expand, utcMin, lesson, grade, record, Sender, play };
  root.OprotoCw = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
