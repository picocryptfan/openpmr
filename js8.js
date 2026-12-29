/* JS8 over the open protocol (JS8_LIST, JS8_MSG, JS8_TABLE and JS8_CTL in docs/protocol.md, cap bit 17), receive only:
 * the submode and the slot clock's offset, the frames heard each slot, the messages joined from them, and the activity,
 * heartbeat and inbox tables the radio keeps; JS8_SEND and JS8_TX (cap bit 18) for sending. The radio shows "?" for a
 * word it doesn't hold; Joiner and whole() read it from the frames with JS8Call's full list (js8-words.js, the only
 * outside data). */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T;
  const SLOT_MS = [15000, 10000, 6000, 30000]; // by submode: Normal, Fast, Turbo, Slow (firmware/js8/js8_modem.c)
  const KEEP_SLOTS = 40, KEEP_LINES = 300, KEEP_MSGS = 200;
  const p2 = n => String(n).padStart(2, '0');

  // a slot's start, UTC, as 12:00:06
  function slotTime(slot, sub) {
    const s = Math.floor(((slot * (SLOT_MS[sub] || SLOT_MS[0])) % O.FT8_DAY_MS) / 1000);
    return p2(Math.floor(s / 3600)) + ':' + p2(Math.floor(s / 60) % 60) + ':' + p2(s % 60);
  }
  // seconds since heard as the tables show it: 45 s, 12 min, 3 h, 2 d
  function age(s) { return s < 60 ? s + ' s' : s < 3600 ? Math.floor(s / 60) + ' min' : s < 86400 ? Math.floor(s / 3600) + ' h' : Math.floor(s / 86400) + ' d'; }
  const snrText = n => (n > 0 ? '+' : '') + n;
  // one frame line: [SNR dB, dt s, offset Hz, the frame's 12 characters]
  function cells(l) { return [snrText(l.snr), (l.dt_cs / 100).toFixed(1), String(l.hz), l.text]; }
  // a joined message as one line, as JS8Call shows it: FROM: TO TEXT, with the command and its value when there is one
  function msgText(m) {
    const parts = [];
    if (m.to) parts.push(m.to);
    if (m.cmd !== O.JS8_NO_CMD) parts.push('[command ' + m.cmd + (m.num ? ' ' + m.num : '') + ']');
    if (m.text) parts.push(m.text);
    if (m.grid && !(m.text || '').includes(m.grid)) parts.push(m.grid);
    return (m.from ? m.from + ': ' : '') + parts.join(' ') + (m.flags & O.Js8Flag.LOST ? ' (a frame lost)' : '');
  }

  // JS8_CTL: mode 0 off or 1-4 Normal, Fast, Turbo, Slow, and the slot clock's offset in ms; answered by JS8_CTL as
  // held. Needs control.
  function setMode(s, mode, offsetMs) {
    const off = Math.round(+offsetMs || 0);
    if (!(off >= -O.JS8_OFFSET_MAX && off <= O.JS8_OFFSET_MAX)) return Promise.reject(new Error('The clock offset is -' + O.JS8_OFFSET_MAX + ' to ' + O.JS8_OFFSET_MAX + ' ms.'));
    if (!(mode >= 0 && mode < O.JS8_MODES.length)) return Promise.reject(new Error('No JS8 mode ' + mode + '.'));
    return s.request(T.JS8_CTL, { mode, offset_ms: off }, [T.JS8_CTL]);
  }
  // JS8_TABLE asks for a table (O.Js8Table): listen-only too, and it starts JS8_LIST and JS8_MSG pushes for the session.
  // The answer comes in parts as 'js8table' events, gathered by Tables. The sequence number, or -1 when not connected.
  function askTable(s, table) { return s.send(T.JS8_TABLE, { table, ask: true }); }

  // The frames: slots newest first by arrival, a slot's parts joined, the oldest dropped past maxSlots or maxLines.
  class Frames {
    constructor(opts) { opts = opts || {}; this.maxSlots = opts.maxSlots || KEEP_SLOTS; this.maxLines = opts.maxLines || KEEP_LINES; this.slots = []; }
    add(list) {
      let s = this.slots.find(x => x.slot === list.slot && x.sub === list.sub && !x.done);
      if (!s) { s = { slot: list.slot, sub: list.sub, time: slotTime(list.slot, list.sub), lines: [], done: false }; this.slots.unshift(s); }
      s.lines.push(...list.lines);
      if (list.flags & O.FT8_LAST) s.done = true;
      while (this.slots.length > this.maxSlots || (this.slots.length > 1 && this.lines() > this.maxLines)) this.slots.pop();
      if (this.slots[0].lines.length > this.maxLines) this.slots[0].lines.length = this.maxLines;
      return s;
    }
    lines() { return this.slots.reduce((n, s) => n + s.lines.length, 0); }
    clear() { this.slots = []; }
  }

  // The joined messages, newest first, each with its slot's time; mine(call) those sent to a callsign.
  class Messages {
    constructor(opts) { this.max = (opts && opts.max) || KEEP_MSGS; this.list = []; }
    add(m) { const e = Object.assign({ time: slotTime(m.slot, m.sub) }, m); this.list.unshift(e); if (this.list.length > this.max) this.list.length = this.max; return e; }
    mine(call) { call = (call || '').trim().toUpperCase(); return call ? this.list.filter(m => (m.to || '').toUpperCase() === call) : []; }
    clear() { this.list = []; }
  }

  // --- whole messages: the frames' own words, read with the full list -------------------------------------------
  const A64 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+', I3 = { FIRST: 1, LAST: 2, DATA: 4 };
  const FRAME_CHARS = 12, CODE_S = 7, CODE_C = 9, KEEP_DONE = 64, WORDS = 262144;
  // js8_msg.c: the messages under way at once, how near a message's last frame the next is, in Hz by submode and in 10 ms,
  // and how many slots back that one may be; of the places, those that each speed keeps whatever the others send
  const JOINS = 30, JOIN_SHARE = 7, NEAR_HZ = [5, 6, 8, 5], NEAR_CS = 15, JOIN_GAP = 3;
  // the commands whose text ends on three check characters (JS8Call's checksum_cmds): relay, MSG, MSG TO:, QUERY, QUERY
  // MSGS, QUERY CALL and CMD
  const CHECKED = [5, 9, 10, 11, 12, 13, 24], A41 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?';
  // those characters for a text (js8_check): CRC-16 Kermit of its bytes, UTF-8 or one a character, in base 41
  function checkOf(text, utf8) {
    let c = 0;
    for (const b of utf8 ? new TextEncoder().encode(text) : [...text].map(x => x.charCodeAt(0))) {
      c ^= b;
      for (let i = 0; i < 8; i++) c = c & 1 ? c >> 1 ^ 0x8408 : c >> 1;
    }
    return A41[Math.floor(c / 1681)] + A41[Math.floor(c / 41) % 41] + A41[c % 41];
  }
  const CQS = ['CQ CQ CQ', 'CQ DX', 'CQ QRP', 'CQ CONTEST', 'CQ FIELD', 'CQ FD', 'CQ CQ', 'CQ'];   // JS8_MSG flags bits 4-6
  // js8-words.js (made by tools/js8/gen_web_words.py) as { n, huff, word(number) }
  function wordList(d) {
    const lines = d.lines.split('\n'), { at, fields } = d.grids, run = fields.length * 50;   // two letters, 100 squares
    return { n: d.n, huff: d.huff, word(i) {
      if (d.odd[i] !== undefined) return d.odd[i];
      const g = i - at;
      if (g >= 0 && g < run) { const f = 2 * Math.floor(g / 100); return fields.slice(f, f + 2) + p2(g % 100); }
      if (g >= 0) i -= run;
      return lines[i >> 4].split(' ')[i & 15];
    } };
  }
  // word codes (firmware/js8/js8_msg.c, js8_jsc_decode): [{ i: the word's number, sep: a space follows }], null when bad
  function codes(b) {
    const out = [];
    for (let p = 0, j = 0, k = 0, base = 0, m = CODE_S; p + 4 <= b.length;) {
      const v = parseInt(b.slice(p, p + 4), 2);
      p += 4;
      if (v >= CODE_S) { j = j * CODE_C + v - CODE_S; base += m; m *= CODE_C; if (++k > 7) return null; continue; }
      const i = j * CODE_S + v + base;
      if (i >= WORDS) return null;
      out.push({ i, sep: b[p++] === '1' });
      j = k = base = 0; m = CODE_S;
    }
    return out;
  }
  // what a frame adds to its message's text: codes, { huff: bits }, { head: true } for a heartbeat, [] for a frame of
  // callsigns; null when it can't be read (the radio joins no such frame)
  function frameParts(text, bits) {
    const at = [...text].map(c => A64.indexOf(c));
    if (at.length !== FRAME_CHARS || at.includes(-1)) return null;
    const b = at.map(v => v.toString(2).padStart(6, '0')).join(''), end = b.lastIndexOf('0');
    if (bits & I3.DATA) return codes(b.slice(0, Math.max(0, end)));
    if (b[0] === '1') return b[1] === '1' ? codes(b.slice(2, Math.max(2, end))) : [{ huff: b.slice(2, Math.max(2, end)) }];
    return b.startsWith('000') ? [{ head: true }] : [];
  }
  // Lists of several speeds may take turns (firmware's "All JS8 speeds"): each speed's slots are counted on their own, and a
  // message goes on only in lists of its own speed; the places are shared, JOIN_SHARE kept for each, as on the radio.
  // The frames of each JS8_LIST joined by offset, time and slot exactly as the radio joins them (js8_join_add), so that
  // take(JS8_MSG) finds the parts of that message by its submode, first slot and offset; null when they aren't here, or
  // when two messages share all three: nothing says which is which, so the radio's text stands for both. A message may come
  // before the list with its last frame: ask again after the next list. Two things the app doesn't know, its places being
  // full (30) and who a message is to, only matter past 30 messages at once: then the radio's text stands.
  class Joiner {
    constructor() { this.clear(); }
    clear() { this.open = []; this.done = []; this.sub = -1; this.at = 0; this.clock = {}; }
    near(o, l) { return o.sub === this.sub && Math.abs(o.hz - l.hz) <= NEAR_HZ[this.sub] && Math.abs(o.dt - l.dt_cs) <= NEAR_CS; }
    // its station began another: a first frame right at its place, in a slot that gave it none
    overtaken(o) {
      return this.open.some(p => p.first && p.sub === o.sub && p.start > o.last && p.start < this.at && Math.abs(p.hz - o.hz) <= 2 && Math.abs(p.dt - o.dt) <= 6);
    }
    // the message a frame goes on: null none's, undefined when it may be one of several's, and then none of them gets it
    find(l) {
      const at = this.at, waits = o => !o.over && (o.last < at || (o.dim && o.last === at)) && at - o.last <= JOIN_GAP;
      let near = this.open.filter(o => waits(o) && this.near(o, l) && !this.overtaken(o)), last = !!(l.bits & I3.LAST);
      if (near.length === 1 && !near[0].dim) return near[0];
      if (!near.length) near = this.open.filter(o => !o.over && o.last === at && (o.dim || !o.first || o.start !== at) && this.near(o, l));
      if (!near.length) return null;
      for (const o of near) {
        if (!o.dim) {
          if (o.last === at) o.parts.length = o.undo;
          o.parts.push('...');
          o.dim = true;
        }
        o.last = at;
        if (last && !o.ended) { last = false; o.ended = true; }
      }
      if (!this.open.some(o => o.sub === this.sub && o.dim && !o.ended && Math.abs(o.hz - l.hz) <= 20)) for (const o of near) o.over = true;
      return undefined;
    }
    end(o) { this.open = this.open.filter(p => p !== o); this.done.unshift(o); if (this.done.length > KEEP_DONE) this.done.pop(); }
    add(list) {
      const perDay = O.FT8_DAY_MS / SLOT_MS[list.sub], c = this.clock[list.sub];   // that speed's last slot, and its count
      this.sub = list.sub;
      this.at = c ? c.at : list.slot;
      if (c && list.slot !== c.slot) {   // the slots are counted on over midnight, and back when the clock steps back
        const d = ((list.slot - c.slot) % perDay + perDay) % perDay;
        this.at += d > perDay / 2 ? d - perDay : d;
      }
      this.clock[list.sub] = { slot: list.slot, at: this.at };
      for (const l of list.lines) {
        const parts = frameParts(l.text, l.bits);
        if (!parts) continue;
        const first = !!(l.bits & I3.FIRST), named = !parts.length || !!parts[0].head;
        let o = first ? null : this.find(l);
        if (o === undefined) continue;
        if (!o) {
          o = { sub: list.sub, slot: list.slot, from: l.hz, first, start: this.at, undo: 0, parts: [] };
          const full = this.open.length >= JOINS && !(first && l.bits & I3.LAST);
          const held = s => this.open.filter(p => p.sub === s).length;
          const out = !full ? null : this.open.filter(p => held(p.sub) > JOIN_SHARE && ((first && named) || !p.named)).sort((p, q) => (p.last + 1) * SLOT_MS[p.sub] - (q.last + 1) * SLOT_MS[q.sub])[0];
          if (out) { if (!out.dim) out.parts.push('...'); this.end(out); } else if (full) continue;
          this.open.push(o);
        } else {
          o.undo = o.parts.length;
          if (this.at !== o.last + 1) o.parts.push('...');
        }
        o.last = this.at; o.hz = l.hz; o.dt = l.dt_cs; o.named = o.named || named;
        if (parts.length && parts[0].head) o.parts = parts;   // its text starts the message's afresh
        else o.parts.push(...parts);
        if (l.bits & I3.LAST) this.end(o);
      }
      if (list.flags & O.FT8_LAST) {   // js8_join_late: the rest of these never came
        for (const o of this.open.filter(p => p.sub === this.sub && (p.over || this.at - p.last > JOIN_GAP || p.last > this.at))) { if (!o.dim) o.parts.push('...'); this.end(o); }
      }
    }
    take(m) {
      const its = o => o.sub === m.sub && o.slot === m.slot && o.from === m.hz, got = this.done.filter(its);
      this.done = this.done.filter(o => !its(o));
      return got.length === 1 ? got[0].parts : null;
    }
  }
  function letters(b, huff) {
    let out = '', from = 0;
    for (let p = 1; p <= b.length; p++) { const c = huff[b.slice(from, p)]; if (c !== undefined) { out += c; from = p; } }
    return out;
  }
  // JS8_MSG's text with every word: the parts read with the full list, when they are what the radio's text says with
  // "?" for any word it doesn't hold; else null, and the radio's text stands. The check characters of a command that has
  // them come off when they are right; found wrong here (the radio can't tell with a "?" in it), said.damaged is set.
  function whole(parts, m, words, said) {
    const head = (m.flags & O.Js8Flag.CQ ? CQS[m.flags >> 4 & 7] : 'HEARTBEAT') + (m.grid ? ' ' + m.grid : ''), lost = !!(m.flags & O.Js8Flag.LOST);
    const bits = [];   // each part's text, and how the radio may show it
    for (const x of parts) {
      if (x === '...' && !lost) return null;   // the radio lost no frame: the app did, past the cut
      const sep = x.sep ? ' ' : '', t = x === '...' ? x : x.head ? head : x.huff !== undefined ? letters(x.huff, words.huff) : words.word(x.i) + sep;
      bits.push([t, [t, t.replace(/[\x80-\xff]/g, '\ufffd')].concat(x.i === undefined ? [] : ['?' + sep])]);
    }
    const text = bits.map(b => b[0]).join('');
    // the radio stops at 159 bytes, after a whole character: an accented letter is two in UTF-8 (an older radio sent it
    // as one byte that isn't UTF-8, read as U+FFFD), and ends such a text on "..." (an older one doesn't)
    const says = heard => {
      const cut = heard.replace(/[\x80-\xff]/g, '**').length >= O.JS8_TEXT_MAX - 1;
      return isText(heard, cut) || (cut && heard.endsWith('...') && isText(heard.slice(0, -3), true));
    };
    const isText = (heard, cut) => {
      let at = new Set([0]);
      for (const [, forms] of bits) {
        const next = new Set();
        for (const p of at) for (const f of forms) {
          if (heard.startsWith(f, p)) next.add(p + f.length);
          else if (cut && p + f.length > heard.length && f.startsWith(heard.slice(p))) next.add(heard.length);
        }
        if (!next.size) return false;
        at = next;
      }
      return at.has(heard.length);
    };
    if (lost || !CHECKED.includes(m.cmd) || !text.trim()) return says(m.text) ? text : null;
    const all = text.trimEnd(), own = all.slice(0, -4), sum = all.slice(-3);
    const right = all.length > 4 && all[all.length - 4] === ' ' && [checkOf(own.trimStart(), true), checkOf(own.trimStart(), false)].includes(sum);
    if (right) return says(m.text) || says(m.text + text.slice(own.length)) ? own : null;   // the radio takes them off too when it can check
    if (!says(m.text)) return null;
    if (said) said.damaged = true;
    return text;
  }

  // The tables, each gathered from its parts: a part after the last one starts the table afresh, and rows show
  // once the last part comes. tables[t] is { rows, done }.
  class Tables {
    constructor() { this.tables = O.JS8_TABLES.map(() => ({ rows: [], done: false, filling: [] })); }
    add(f) {
      const t = this.tables[f.table];
      if (!t || f.ask) return null;
      if (t.done || !t.filling) { t.filling = []; t.done = false; }
      t.filling.push(...f.rows);
      if (f.flags & O.FT8_LAST) { t.rows = t.filling; t.filling = null; t.done = true; }
      return t;
    }
    rows(table) { return (this.tables[table] || { rows: [] }).rows; }
  }

  // Sending (cap bit 18). Each call is one operator's tap: nothing here sends on its own.
  const Js8Send = { STOP: 0, MSG: 1, HB: 2, CQ: 3, AUTO: 4 };
  const JS8_AUTO_ALL = 0x7F, JS8_TX_AUTO = 0x01, HZ_MIN = 200, HZ_MAX = 2900;
  // JS8_TX flags bits 1-7: the automatic reply bits the radio holds (0 all off, and 0 from a radio before js8-auto-bit)
  const autoBits = f => (f && f.flags >> 1) & JS8_AUTO_ALL;
  const JS8_RUNS = ['idle', 'waiting for its slot', 'key-up asked', 'sending'];
  // JS8_SEND: a message (directed, "@ALLCALL GRID?", or plain text), a heartbeat or a CQ at the audio offset in Hz;
  // answered by JS8_TX. Needs control; the radio's TX check decides each key-up.
  function send(s, action, hz, text) {
    if (!(action >= Js8Send.MSG && action <= Js8Send.CQ)) return Promise.reject(new Error('No JS8 send action ' + action + '.'));
    text = action === Js8Send.MSG ? String(text || '').normalize('NFC').trim().replace(/\s+/g, ' ').toUpperCase() : '';
    if (action === Js8Send.MSG && !text) return Promise.reject(new Error('No message to send.'));
    if (new TextEncoder().encode(text).length > O.JS8_TEXT_MAX)   // the link's bytes, UTF-8
      return Promise.reject(new Error('A message is ' + O.JS8_TEXT_MAX + ' characters at most, and an accented letter counts as two.'));
    const v = Math.round(+hz);
    if (!(v >= HZ_MIN && v <= HZ_MAX)) return Promise.reject(new Error('The audio offset is ' + HZ_MIN + ' to ' + HZ_MAX + ' Hz.'));
    return s.request(T.JS8_SEND, { action, value: v, text }, [T.JS8_TX]);
  }
  // Stop: sent at once, waits on nothing and needs no control; the state comes back as a 'js8tx' event.
  // The sequence number, or -1 when not connected.
  function stop(s) { return s.send(T.JS8_SEND, { action: Js8Send.STOP, value: 0, text: '' }); }
  // automatic replies to others' queries: all on or all off, held by the radio while this link has control (off after). Off goes at
  // once, and takes back every on still waiting.
  function setAuto(s, on) {
    const f = { action: Js8Send.AUTO, value: on ? JS8_AUTO_ALL : 0, text: '' };
    return on ? s.request(T.JS8_SEND, f, [T.JS8_TX], null, { group: 'js8auto' }) : s.requestNow(T.JS8_SEND, f, [T.JS8_TX], 'js8auto');
  }
  // JS8_TX as one line: what runs, frame n of m, the watchdog, why the last one stopped, the text on the air
  function txLine(f) {
    const mmss = n => Math.floor(n / 60) + ':' + String(n % 60).padStart(2, '0');
    const parts = [];
    if (f.run) {
      const what = f.run === 3 ? 'Sending frame ' + f.frame + ' of ' + f.frames
        : (JS8_RUNS[f.run] || 'run ' + f.run).replace(/^./, c => c.toUpperCase()) + ', frame ' + f.frame + ' of ' + f.frames + ' next';
      parts.push((f.flags & JS8_TX_AUTO ? 'Automatic reply. ' : '') + what + ' at ' + f.hz + ' Hz.', 'Watchdog: ' + mmss(f.wd_s) + ' left.');
    } else parts.push('Not sending.');
    if (f.stop) parts.push('Last stop: ' + (O.FT8_STOPS[f.stop] || 'reason ' + f.stop) + '.');
    if (f.text) parts.push((f.run ? 'On the air: ' : 'Last sent: ') + f.text);
    return parts.join(' ');
  }
  const api = { SLOT_MS, slotTime, age, cells, msgText, setMode, askTable, Frames, Messages, Tables, wordList, Joiner, whole, checkOf,
    Js8Send, JS8_AUTO_ALL, JS8_TX_AUTO, HZ_MIN, HZ_MAX, send, stop, setAuto, autoBits, txLine };
  root.OprotoJs8 = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
