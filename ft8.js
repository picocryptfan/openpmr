/* FT8 and FT4 over the open protocol (FT8_CTL, FT8_STATE, FT8_CLOCK and FT8_LIST in docs/protocol.md): the mode, the
 * slot clock and the decode list a page shows; FT8_STATION, FT8_SEND and FT8_TX (cap bit 14) for sending. No outside code. */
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

  // Sending (cap bit 14). Each call is one operator's tap: nothing here sends on its own.
  const HZ_MIN = 200, HZ_MAX = 2900;
  // a callsign the radio can send: 3-11 of A-Z, 0-9 and /, with a digit; a grid in a message: 4 characters, as FN74
  function checkCall(c) { return /^[A-Z0-9/]{3,11}$/.test(c) && /[0-9]/.test(c); }
  function checkGrid(g) { return /^[A-R]{2}[0-9]{2}$/.test(g); }
  // The radio's own station (station-grid): 4, 6 or 8 characters, the messages using the first 4; '' for anything else, else FN44aa
  function ownGrid(g) {
    const m = /^([A-R]{2}[0-9]{2})(?:([A-X]{2})([0-9]{2})?)?$/.exec((g || '').trim().toUpperCase());
    return m ? m[1] + (m[2] || '').toLowerCase() + (m[3] || '') : '';
  }
  // FT8_STATION's text as { call, grid }
  function parseStation(t) { const [call, grid] = (t || '').trim().split(/\s+/); return { call: call || '', grid: grid || '' }; }
  // FT8_STATION: the radio stores the station and answers with it, 4 characters of the grid; '' and '' clear it. A longer grid
  // goes to the Station row as its text, which a radio from before it refuses
  async function setStation(s, call, grid) {
    call = (call || '').trim().toUpperCase(); grid = (grid || '').trim().toUpperCase();
    if (call || grid) {
      if (!checkCall(call)) throw new Error('A callsign is 3 to 11 letters, digits or /, with a digit.');
      if (!ownGrid(grid)) throw new Error('A grid is 2 letters and 2 digits, as FN44, or 6 characters, as FN44aa.');
    }
    if (grid.length > 4) {
      const item = s.has(O.Cap.SETTINGS) ? await O.rowItem(s, 'ft8_station') : null;
      const r = item == null ? null : await s.request(T.SET_TEXT, { item, text: call + ' ' + ownGrid(grid) }, [T.SETTING])
        .catch(e => { if (e && e.code === O.Err.BAD_VALUE) return null; throw e; });
      const got = r && stationFromSetting(r, item);
      if (!got) throw new Error('This radio takes a grid of 4 characters. A newer firmware takes 6.');
      s.stationRead = null;
      return got;
    }
    const got = await s.request(T.FT8_STATION, { station: call ? call + ' ' + grid : '' }, [T.FT8_STATION]);
    return parseStation(got.station);
  }
  // FT8_SEND: action (O.Ft8Send), parity (0 even, 1 odd), the audio offset in Hz, the text; answered by FT8_TX
  function send(s, action, parity, hz, text) {
    text = (text || '').trim().toUpperCase().replace(/\s+/g, ' ');
    if (action !== O.Ft8Send.STOP) {
      if (!(hz >= HZ_MIN && hz <= HZ_MAX)) return Promise.reject(new Error('The audio offset is ' + HZ_MIN + ' to ' + HZ_MAX + ' Hz.'));
      if ((action === O.Ft8Send.ANSWER || action === O.Ft8Send.TEXT) && !text) return Promise.reject(new Error('No message to send.'));
      if (text.length > O.FT8_TEXT_MAX) return Promise.reject(new Error('A message is at most ' + O.FT8_TEXT_MAX + ' characters.'));
    }
    return s.request(T.FT8_SEND, { action, parity: parity ? 1 : 0, hz: Math.round(hz) || 0, text: action === O.Ft8Send.STOP ? '' : text }, [T.FT8_TX]);
  }
  // Stop: sent at once, waits on nothing and needs no control; the state comes back as an 'ft8tx' event.
  // The sequence number, or -1 when not connected.
  function stop(s, parity, hz) { return s.send(T.FT8_SEND, { action: O.Ft8Send.STOP, parity: parity ? 1 : 0, hz: Math.round(hz) || 0, text: '' }); }
  // FT8_TX as one line: the run, the step, the watchdog and why the last one stopped
  function txLine(f) {
    const mmss = n => Math.floor(n / 60) + ':' + String(n % 60).padStart(2, '0');
    const parts = [];
    if (f.run) {
      parts.push((f.run === 3 ? 'Sending' : 'Running, ' + (O.FT8_RUNS[f.run] || 'run ' + f.run)) + ': ' + (O.FT8_STEPS[f.step] || 'step ' + f.step) + ', '
        + (f.parity ? 'odd' : 'even') + ' slots at ' + f.hz + ' Hz.');
      parts.push('Watchdog: ' + mmss(f.wd_s) + ' left.');
    } else parts.push('Not sending' + (f.step && f.step !== 9 ? ' (' + (O.FT8_STEPS[f.step] || 'step ' + f.step) + ')' : '') + '.');
    if (f.stop) parts.push('Last stop: ' + (O.FT8_STOPS[f.stop] || 'reason ' + f.stop) + '.');
    if (f.text) parts.push((f.run === 3 ? 'On the air: ' : 'Last sent: ') + f.text);
    return parts.join(' ');
  }
  // the station a decode is from, for an answer: CQ [DX] CALL GRID, or THEM CALL ...
  function caller(text) {
    const w = (text || '').trim().split(/\s+/);
    if (w[0] === 'CQ') return w.length > 3 ? w[2] : w[1] || '';
    return w[1] || '';
  }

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

  // The station the radio stores (ids 525-532), read as its settings row Station (oproto.js ROWS).
  // { call, grid }; NONE reads as empty; null when the reply isn't that item or its text isn't a station, so a page
  // keeps its own field.
  function stationFromSetting(s, item) {
    if (!s || item == null || s.item !== item) return null;
    const t = (s.text || '').trim().toUpperCase();
    if (!t || t === 'NONE') return { call: '', grid: '' };
    const st = parseStation(t);
    return checkCall(st.call) && (!st.grid || ownGrid(st.grid)) ? { call: st.call, grid: ownGrid(st.grid) } : null;
  }
  // Read once a session, after HELLO; null when the radio has no settings cap, no such item, or a read fails.
  function readStation(s) {
    if (!s.stationRead) {
      s.stationRead = s.has(O.Cap.SETTINGS)
        ? O.rowItem(s, 'ft8_station')
            .then(item => item == null ? null : s.request(T.SET_GET, { item }, [T.SETTING]).then(r => stationFromSetting(r, item)))
            .catch(() => null)
        : Promise.resolve(null);
    }
    return s.stationRead;
  }

  // FT8_STATE's mode by name: FT8_CTL's, JS8's submodes while JS8 runs, WSPR (7) and Olivia (8)
  const MODE_NAMES = ['off', 'FT8', 'FT4', 'JS8 Normal', 'JS8 Fast', 'JS8 Turbo', 'JS8 Slow', 'WSPR', 'Olivia or Contestia'];
  const modeName = m => MODE_NAMES[m] || 'mode ' + m;
  // FT8 and FT4 dial frequencies (kHz) by band, the one list for the FT8 page's band menu and the spots page's tune-to-dial.
  // Source: WSJT-X's default frequency list, models/FrequencyList.cpp at sourceforge.net/p/wsjt/wsjtx commit 2e3c37d7,
  // entries common to all regions. 0: no entry. Left out: FT4 3568 (80 m, IARU region 3 only), FT8 50323 (a second 6 m
  // entry), FT8 70154 (4 m, region 1 only): the page has no region setting to pick them by. 60 m's 5357 is not in WSJT-X's
  // defaults and is not checked against anything: it is kept as the FT8 frequency in common use there.
  const DIALS = [['160 m', 1840, 0], ['80 m', 3573, 3575], ['60 m', 5357, 0], ['40 m', 7074, 7047.5], ['30 m', 10136, 10140],
    ['20 m', 14074, 14080], ['17 m', 18100, 18104], ['15 m', 21074, 21140], ['12 m', 24915, 24919], ['10 m', 28074, 28180],
    ['6 m', 50313, 50318], ['2 m', 144174, 144170]];
  const api = { MODE_NAMES, modeName, DIALS, stationFromSetting, readStation, setMode, setClock, dayMs, slotTime, timeOfDay, cells, Decodes, SLOT_MS,
    HZ_MIN, HZ_MAX, checkCall, checkGrid, ownGrid, parseStation, setStation, send, stop, txLine, caller };
  root.OprotoFt8 = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
