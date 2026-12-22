/* JS8 over the open protocol (JS8_LIST, JS8_MSG, JS8_TABLE and JS8_CTL in docs/protocol.md, cap bit 17), receive only:
 * the submode and the slot clock's offset, the frames heard each slot, the messages joined from them, and the activity,
 * heartbeat and inbox tables the radio keeps; JS8_SEND and JS8_TX (cap bit 18) for sending. No outside code. */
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
    text = action === Js8Send.MSG ? String(text || '').trim().replace(/\s+/g, ' ').toUpperCase() : '';
    if (action === Js8Send.MSG && !text) return Promise.reject(new Error('No message to send.'));
    if (text.length > O.JS8_TEXT_MAX) return Promise.reject(new Error('A message is ' + O.JS8_TEXT_MAX + ' characters at most.'));
    const v = Math.round(+hz);
    if (!(v >= HZ_MIN && v <= HZ_MAX)) return Promise.reject(new Error('The audio offset is ' + HZ_MIN + ' to ' + HZ_MAX + ' Hz.'));
    return s.request(T.JS8_SEND, { action, value: v, text }, [T.JS8_TX]);
  }
  // Stop: sent at once, waits on nothing and needs no control; the state comes back as a 'js8tx' event.
  // The sequence number, or -1 when not connected.
  function stop(s) { return s.send(T.JS8_SEND, { action: Js8Send.STOP, value: 0, text: '' }); }
  // automatic replies to others' queries: all on or all off, held by the radio until it restarts (off then)
  function setAuto(s, on) { return s.request(T.JS8_SEND, { action: Js8Send.AUTO, value: on ? JS8_AUTO_ALL : 0, text: '' }, [T.JS8_TX]); }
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
  const api = { SLOT_MS, slotTime, age, cells, msgText, setMode, askTable, Frames, Messages, Tables,
    Js8Send, JS8_AUTO_ALL, JS8_TX_AUTO, HZ_MIN, HZ_MAX, send, stop, setAuto, autoBits, txLine };
  root.OprotoJs8 = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
