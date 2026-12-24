/* The logbook: QSO records, ADIF 3.1 export and import, duplicates, FT8 and FT4 contacts logged from the radio's
 * FT8_TX pushes and the decodes, and the store in the browser (IndexedDB, or memory when it can't be opened). Nothing
 * here sends a record anywhere. No outside code. */
(function (root) {
  'use strict';
  const ADIF_VER = '3.1.4', PROGRAM = 'pmr171-web';
  const DUP_MS = 2 * 60000;
  // ADIF's band table, MHz, edges included
  const BANDS = [['2190m', 0.1357, 0.1378], ['630m', 0.472, 0.479], ['560m', 0.501, 0.504], ['160m', 1.8, 2.0],
    ['80m', 3.5, 4.0], ['60m', 5.06, 5.45], ['40m', 7.0, 7.3], ['30m', 10.1, 10.15], ['20m', 14.0, 14.35],
    ['17m', 18.068, 18.168], ['15m', 21.0, 21.45], ['12m', 24.89, 24.99], ['10m', 28.0, 29.7], ['8m', 40, 45],
    ['6m', 50, 54], ['5m', 54.000001, 69.9], ['4m', 70, 71], ['2m', 144, 148], ['1.25m', 222, 225], ['70cm', 420, 450],
    ['33cm', 902, 928], ['23cm', 1240, 1300]];
  // record key and ADIF field, in export order; the times are written as date and time pairs
  const FIELDS = [['call', 'CALL'], ['band', 'BAND'], ['freq_hz', 'FREQ'], ['mode', 'MODE'], ['submode', 'SUBMODE'],
    ['rst_sent', 'RST_SENT'], ['rst_rcvd', 'RST_RCVD'], ['grid', 'GRIDSQUARE'], ['name', 'NAME'], ['comment', 'COMMENT'],
    ['station_call', 'STATION_CALLSIGN'], ['my_grid', 'MY_GRIDSQUARE'],
    // activations: the programme fields first (POTA's uploader reads MY_SIG and MY_SIG_INFO), then ADIF 3.1's own field
    // for each programme, which holds what MY_SIG can't: several POTA parks at once, and POTA with WWFF or SOTA
    ['my_sig', 'MY_SIG'], ['my_sig_info', 'MY_SIG_INFO'], ['sig', 'SIG'], ['sig_info', 'SIG_INFO'],
    ['my_pota_ref', 'MY_POTA_REF'], ['my_wwff_ref', 'MY_WWFF_REF'], ['my_sota_ref', 'MY_SOTA_REF'],
    ['pota_ref', 'POTA_REF'], ['wwff_ref', 'WWFF_REF'], ['sota_ref', 'SOTA_REF']];
  const REF_KEYS = FIELDS.slice(FIELDS.findIndex(f => f[0] === 'my_sig')).map(f => f[0]);
  const TIME_FIELDS = ['QSO_DATE', 'TIME_ON', 'QSO_DATE_OFF', 'TIME_OFF'];
  const KNOWN = new Set(FIELDS.map(f => f[1]).concat(TIME_FIELDS));
  // modes typed by hand, as ADIF writes them: a submode under its mode
  const SUBMODES = { FT4: 'MFSK', JS8: 'MFSK', Q65: 'MFSK', FST4: 'MFSK', LSB: 'SSB', USB: 'SSB', PSK31: 'PSK', PSK63: 'PSK',
    OLIVIA: 'OLIVIA', VARA: 'DYNAMIC' };
  const RADIO_MODES = { LSB: 'SSB', USB: 'SSB', CW: 'CW', 'CW-R': 'CW', AM: 'AM', FM: 'FM' };

  function bandOf(hz) {
    const mhz = hz / 1e6;
    const b = BANDS.find(x => mhz >= x[1] && mhz <= x[2]);
    return b ? b[0] : '';
  }
  // "FT4" -> { mode: 'MFSK', submode: 'FT4' }; "ssb" -> { mode: 'SSB', submode: '' }
  function modeOf(text) {
    const m = String(text || '').trim().toUpperCase();
    if (SUBMODES[m] && SUBMODES[m] !== m) return { mode: SUBMODES[m], submode: m };
    return { mode: m, submode: '' };
  }
  const modeName = r => r.submode || r.mode || '';
  // the radio's mode (O.MODES name) as a log mode, '' for the data modes, which the user names
  const radioMode = name => RADIO_MODES[name] || '';

  let seq = 0;
  const newId = () => (root.crypto && root.crypto.randomUUID ? root.crypto.randomUUID() : Date.now().toString(36) + '-' + (seq++).toString(36));
  const clean = v => (v === undefined || v === null ? '' : String(v).trim());

  // A QSO record: times are ms since 1970 UTC, the frequency in Hz; the band comes from it unless given
  function makeRecord(f) {
    const r = { id: f.id || newId(), call: clean(f.call).toUpperCase(), on: +f.on || 0, off: +f.off || +f.on || 0,
      freq_hz: Math.round(+f.freq_hz || 0), band: clean(f.band).toLowerCase(), mode: clean(f.mode).toUpperCase(),
      submode: clean(f.submode).toUpperCase(), rst_sent: clean(f.rst_sent), rst_rcvd: clean(f.rst_rcvd),
      grid: clean(f.grid).toUpperCase(), name: clean(f.name), comment: clean(f.comment),
      station_call: clean(f.station_call).toUpperCase(), my_grid: clean(f.my_grid).toUpperCase(), extra: Object.assign({}, f.extra) };
    for (const k of REF_KEYS) r[k] = clean(f[k]).toUpperCase();
    if (!r.band && r.freq_hz) r.band = bandOf(r.freq_hz);
    if (r.off < r.on) r.off = r.on;
    return r;
  }
  // why a record can't be saved, or ''
  function check(r) {
    if (!/^[A-Z0-9/]{3,15}$/.test(r.call) || !/[0-9]/.test(r.call)) return 'The call "' + r.call + '" is not a callsign.';
    if (!r.on) return 'The time on is missing.';
    if (!r.mode) return 'The mode is missing.';
    if (!r.band && !r.freq_hz) return 'A band or a frequency is needed.';
    if (r.grid && !/^[A-R]{2}([0-9]{2}([A-X]{2}([0-9]{2})?)?)?$/.test(r.grid)) return 'The grid "' + r.grid + '" is not a grid square.';
    return '';
  }

  // the record with the same call, band and mode within 2 minutes of it, or null
  function dupOf(list, r) {
    const call = r.call.toUpperCase(), mode = modeName(r);
    return list.find(x => x.id !== r.id && x.call.toUpperCase() === call && x.band === r.band && modeName(x) === mode
      && Math.abs(x.on - r.on) <= DUP_MS) || null;
  }

  // ADIF's date and time, UTC
  const p2 = n => String(n).padStart(2, '0');
  const adifDate = ms => { const d = new Date(ms); return d.getUTCFullYear() + p2(d.getUTCMonth() + 1) + p2(d.getUTCDate()); };
  const adifTime = ms => { const d = new Date(ms); return p2(d.getUTCHours()) + p2(d.getUTCMinutes()) + p2(d.getUTCSeconds()); };
  function fromAdif(date, time) {
    if (!/^\d{8}$/.test(date || '') || !/^\d{4}(\d{2})?$/.test(time || '')) return 0;
    const t = Date.UTC(+date.slice(0, 4), +date.slice(4, 6) - 1, +date.slice(6, 8), +time.slice(0, 2), +time.slice(2, 4), +(time.slice(4, 6) || 0));
    return isNaN(t) ? 0 : t;
  }
  const mhz = hz => (hz / 1e6).toFixed(6).replace(/0+$/, '').replace(/\.$/, '');
  const field = (name, v) => { v = String(v); return v === '' ? '' : '<' + name + ':' + v.length + '>' + v + ' '; };

  function exportAdif(list, now) {
    const head = 'ADIF export from ' + PROGRAM + '\r\n' + field('ADIF_VER', ADIF_VER) + field('PROGRAMID', PROGRAM)
      + field('CREATED_TIMESTAMP', adifDate(now || Date.now()) + ' ' + adifTime(now || Date.now())) + '<EOH>\r\n';
    const recs = list.slice().sort((a, b) => a.on - b.on).map(r => {
      let s = field('CALL', r.call) + field('QSO_DATE', adifDate(r.on)) + field('TIME_ON', adifTime(r.on))
        + field('QSO_DATE_OFF', adifDate(r.off || r.on)) + field('TIME_OFF', adifTime(r.off || r.on));
      const put = new Set();   // a record stored before a field was known keeps it in extra: written once
      for (const [k, name] of FIELDS.slice(1)) {
        const v = k === 'freq_hz' ? (r.freq_hz ? mhz(r.freq_hz) : '') : r[k] === undefined || r[k] === null ? '' : r[k];
        if (v !== '') put.add(name);
        s += field(name, v);
      }
      for (const [name, v] of Object.entries(r.extra || {})) if (!put.has(name)) s += field(name, v);
      return s + '<EOR>\r\n';
    });
    return head + recs.join('');
  }

  // ADIF text -> { records: [{ fields, line }], refused: [{ line, why }] }: fields by upper-case name, any order or case.
  // A length that runs past the file, swallows the next tag or leaves text before it refuses that record.
  const TAG = /<([A-Za-z][A-Za-z0-9_]*)(?::([^:>]*))?(?::[A-Za-z])?>/g;
  const TAG_IN = /<(eor|eoh|[a-z][a-z0-9_]*:\d+(:[a-z])?)>/i;
  function parseAdif(text) {
    const out = { records: [], refused: [] };
    // counted on from the last place asked for, the next line end kept: the whole file is gone through once, one with no
    // line ends too
    let line = 1, next = text.indexOf('\n');
    const lineAt = i => { for (; next >= 0 && next < i; next = text.indexOf('\n', next + 1)) line++; return line; };
    let pos = 0;
    if (text[0] !== '<') { const h = text.search(/<eoh>/i); if (h >= 0) pos = h + 5; }
    let cur = null, bad = null;
    TAG.lastIndex = pos;
    for (;;) {
      const m = TAG.exec(text);
      if (!m) break;
      const name = m[1].toUpperCase(), at = m.index;
      if (name === 'EOR') {
        if (bad) out.refused.push(bad);
        else if (cur) out.records.push(cur);
        cur = null; bad = null;
        continue;
      }
      if (name === 'EOH') continue;
      if (!cur) cur = { fields: {}, line: lineAt(at) };
      if (bad) continue;                        // skipping to this record's end
      const len = m[2], start = TAG.lastIndex, end = start + +len;
      const v = text.slice(start, end), swallows = !(end <= text.length) || TAG_IN.test(v);
      // what follows the value up to the next tag, not looked for when the length is wrong already
      const tag = swallows ? 0 : text.indexOf('<', end), after = swallows ? '' : text.slice(end, tag < 0 ? text.length : tag);
      const why = len === undefined || !/^\d+$/.test(len) ? 'has no length'
        : end > text.length ? 'says ' + len + ' characters, past the end of the file'
        : swallows || (/\S/.test(after) && v.includes('<')) ? 'says ' + len + ' characters, which runs into the next field'
        : /\S/.test(after) ? 'says ' + len + ' characters, but more follow' : '';
      if (why) { bad = { line: lineAt(at), why: 'Line ' + lineAt(at) + ': ' + name + ' ' + why + '.' }; continue; }
      cur.fields[name] = text.slice(start, start + +len);
      TAG.lastIndex = start + +len;
    }
    if (bad) out.refused.push(bad);
    else if (cur && Object.keys(cur.fields).length) out.refused.push({ line: cur.line, why: 'Line ' + cur.line + ': the last record has no <EOR>.' });
    return out;
  }
  // one parsed record -> a QSO record, or { why }
  function fromFields(f, line) {
    const on = fromAdif(f.QSO_DATE, f.TIME_ON);
    let off = fromAdif(f.QSO_DATE_OFF || f.QSO_DATE, f.TIME_OFF);
    if (off && off < on && !f.QSO_DATE_OFF) off += 86400000;   // past midnight with no date off
    const r = { on, off: off || on, extra: {} };
    for (const [k, name] of FIELDS) if (f[name] !== undefined) r[k] = k === 'freq_hz' ? Math.round(parseFloat(f[name]) * 1e6) || 0 : f[name];
    for (const [name, v] of Object.entries(f)) if (!KNOWN.has(name)) r.extra[name] = v;
    const rec = makeRecord(r), why = check(rec);
    return why ? { why: 'Line ' + line + ': ' + why } : rec;
  }
  // The most an import reads: at 280 bytes a QSO, some 70,000 of them (11 MB took 3.8 s of CPU, 24 Dec 2026). '' or why
  // not, from the file's size.
  const ADIF_MAX = 20e6;
  const tooLarge = size => (size > ADIF_MAX ? 'This file is ' + Math.ceil(size / 1e6) + ' MB, and this page reads ' + ADIF_MAX / 1e6 + ' MB at most. Nothing was added: export it in parts, by year for example.' : '');
  // dupOf over many records: those of the same call, band and mode, in steps of DUP_MS, so only the steps beside a
  // record's own are looked at
  class Lookup {
    constructor(list) { this.at = new Map(); for (const r of list) this.add(r); }
    key(r, n) { return [r.call.toUpperCase(), r.band, modeName(r), Math.floor(r.on / DUP_MS) + n].join('\n'); }
    add(r) { const k = this.key(r, 0), l = this.at.get(k); if (l) l.push(r); else this.at.set(k, [r]); }
    dup(r) { return [0, -1, 1].some(n => { const l = this.at.get(this.key(r, n)); return !!l && !!dupOf(l, r); }); }
  }
  // what an import would do, against the log: { add, dup, refused } (refused as text, with the line)
  function importPlan(text, list) {
    const p = parseAdif(String(text).replace(/^﻿/, '')), plan = { add: [], dup: [], refused: [] }, refused = p.refused.slice(), have = new Lookup(list);
    for (const x of p.records) {
      const r = fromFields(x.fields, x.line);
      if (r.why) { refused.push({ line: x.line, why: r.why }); continue; }
      if (have.dup(r)) plan.dup.push(r); else { plan.add.push(r); have.add(r); }
    }
    plan.refused = refused.sort((a, b) => a.line - b.line).map(x => x.why);
    return plan;
  }

  // --- activations: POTA, WWFF and SOTA references ---------------------------------------------------------
  // POTA's park (with ADIF's optional @ location, as K-5033@US-MI), WWFF's KFF-1234, SOTA's W7A/MN-001
  const REF = { SOTA: /^[A-Z0-9]{1,4}\/[A-Z0-9]{2}-\d{3}$/, WWFF: /^[A-Z0-9]{1,4}FF-\d{4}$/,
    POTA: /^[A-Z0-9]{1,4}-\d{4,5}(@[A-Z]{2}-[A-Z0-9]{1,3})?$/ };
  // "US-0001, US-0002 KFF-0001" -> { POTA: [...], WWFF: [...], SOTA: [...], bad: [...] }
  function refsOf(text) {
    const out = { POTA: [], WWFF: [], SOTA: [], bad: [] };
    for (const t of String(text || '').toUpperCase().split(/[\s,;]+/).filter(Boolean)) {
      const p = ['SOTA', 'WWFF', 'POTA'].find(k => REF[k].test(t));
      if (!p) out.bad.push(t); else if (!out[p].includes(t)) out[p].push(t);
    }
    return out;
  }
  // references typed or taken from a spot -> the record's fields, the operator's own (MY_) or the other station's:
  // { fields } or { why }. MY_SIG and SIG name the first programme given (POTA, then WWFF, then SOTA).
  function refFields(text, mine) {
    const r = refsOf(text), pre = mine ? 'my_' : '', f = {};
    if (r.bad.length) return { why: '"' + r.bad[0] + '" is not a POTA, WWFF or SOTA reference.' };
    if (r.WWFF.length > 1 || r.SOTA.length > 1) return { why: 'One WWFF and one SOTA reference at most: ADIF has one field for each.' };
    const sig = ['POTA', 'WWFF', 'SOTA'].find(k => r[k].length) || '';
    f[pre + 'pota_ref'] = r.POTA.join(','); f[pre + 'wwff_ref'] = r.WWFF[0] || ''; f[pre + 'sota_ref'] = r.SOTA[0] || '';
    f[pre + 'sig'] = sig; f[pre + 'sig_info'] = sig ? r[sig][0] : '';
    return { fields: f };
  }
  // a record's references as typed text, the operator's own or the other station's
  function refText(r, mine) {
    const pre = mine ? 'my_' : '', out = String(r[pre + 'pota_ref'] || '').split(',').filter(Boolean);
    for (const k of ['wwff_ref', 'sota_ref']) if (r[pre + k]) out.push(r[pre + k]);
    if (!out.length && r[pre + 'sig_info']) out.push(r[pre + 'sig_info']);
    return out.join(' ');
  }
  // POTA's upload files: one per station call, park and UTC day (an activation is a park's UTC day), named as POTA
  // asks for logs sent by mail, callsign@park-yyyymmdd.adi, with the location after the date when the park has one
  // (docs.pota.app, Submitting Logs). In each file MY_SIG_INFO and MY_POTA_REF name that park alone. parks: only
  // these, when given. -> [{ name, call, park, day, count, short, text }], newest day first.
  const POTA_MIN = 10;
  function potaFiles(list, parks, now) {
    const groups = new Map(), only = (parks || []).map(p => p.toUpperCase());
    for (const r of list) for (const park of String(r.my_pota_ref || '').split(',').filter(Boolean)) {
      if (only.length && !only.includes(park)) continue;
      const call = r.station_call || '', day = adifDate(r.on), key = call + '|' + park + '|' + day;
      if (!groups.has(key)) groups.set(key, { call, park, day, records: [] });
      groups.get(key).records.push(r);
    }
    return [...groups.values()].sort((a, b) => b.day.localeCompare(a.day) || a.park.localeCompare(b.park)).map(g => {
      const [base, loc] = g.park.split('@'), count = g.records.length;
      const recs = g.records.map(r => Object.assign({}, r, { my_sig: 'POTA', my_sig_info: base, my_pota_ref: g.park }));
      return { name: (g.call.replace(/[^A-Z0-9]/g, '_') || 'NOCALL') + '@' + base + '-' + g.day + (loc ? '-' + loc : '') + '.adi',
        call: g.call, park: g.park, day: g.day, count, short: count < POTA_MIN, text: exportAdif(recs, now) };
    });
  }

  // FT8 and FT4: a contact followed from what the radio sends (FT8_TX) and hears (FT8_LIST), logged once when the run
  // reaches done, or when RR73, RRR or 73 goes out after a report each way.
  const GRID = /^[A-R]{2}[0-9]{2}$/, REPORT = /^R?[+-]\d{2}$/, FINAL = new Set(['RR73', 'RRR', '73']);
  const isGrid = w => GRID.test(w || '') && w !== 'RR73';
  const HEARD_MAX = 300;
  class Ft8Tracker {
    constructor() { this.me = ''; this.myGrid = ''; this.heardOf = new Map(); this.qso = null; }
    note(call, k, v, now) {
      const h = this.heardOf.get(call) || { at: now };
      h[k] = v; this.heardOf.delete(call); this.heardOf.set(call, h);
      while (this.heardOf.size > HEARD_MAX) this.heardOf.delete(this.heardOf.keys().next().value);
    }
    // a decode's text
    heard(text, now) {
      const w = String(text || '').trim().toUpperCase().split(/\s+/);
      if (w[0] === 'CQ') { const call = w.length > 3 ? w[2] : w[1], g = w[w.length - 1]; if (call && isGrid(g)) this.note(call, 'grid', g, now); return; }
      const [to, from, x] = w;
      if (!from) return;
      if (isGrid(x)) this.note(from, 'grid', x, now);
      if (to === this.me && REPORT.test(x || '')) this.note(from, 'rcvd', x.replace(/^R/, ''), now);
      if (to === this.me && x) this.note(from, 'toMe', now, now);
    }
    // an FT8_TX push, with the dial frequency in Hz and the FT8_STATE mode (1 FT8, 2 FT4); a record to log, or null
    sent(f, ctx, now) {
      const w = String(f.text || '').trim().toUpperCase().split(/\s+/);
      if (!f.text) return null;
      if (w[0] === 'CQ') {
        this.me = w.length > 3 ? w[2] : w[1] || this.me;
        if (isGrid(w[w.length - 1])) this.myGrid = w[w.length - 1];
        if (f.step !== 7) { if (this.qso && this.qso.logged) this.qso = null; return null; }
      }
      const [to, from, x] = w;
      if (w[0] !== 'CQ' && from) {
        this.me = from;
        const opening = isGrid(x) || (REPORT.test(x || '') && x[0] !== 'R');
        if (!this.qso || this.qso.call !== to || (this.qso.logged && opening && f.run)) {
          const h = this.heardOf.get(to);
          this.qso = { call: to, on: h && h.toMe && now - h.toMe < 10 * 60000 ? h.toMe : now, sent: '', gotReport: false, final: false, logged: false };
        }
        const q = this.qso;
        if (isGrid(x)) this.myGrid = x;
        if (REPORT.test(x || '')) { q.sent = x.replace(/^R/, ''); if (x[0] === 'R') q.gotReport = true; }
        if (FINAL.has(x)) q.final = true;
        q.hz = (ctx && ctx.dial_hz ? ctx.dial_hz : 0) + (f.hz || 0);
        q.ft4 = !!(ctx && ctx.mode === 2);
      }
      const q = this.qso;
      if (!q || q.logged) return null;
      const h = this.heardOf.get(q.call) || {};
      const both = q.sent && (h.rcvd || q.gotReport);
      if (!(f.step === 7 || (q.final && both))) return null;
      q.logged = true;
      return makeRecord({ call: q.call, on: q.on, off: now, freq_hz: q.hz, mode: q.ft4 ? 'MFSK' : 'FT8', submode: q.ft4 ? 'FT4' : '',
        rst_sent: q.sent, rst_rcvd: h.rcvd || '', grid: h.grid || '', station_call: this.me, my_grid: this.myGrid });
    }
  }

  // The store: IndexedDB when it opens, else memory with a warning. { all(), put(r), del(id), warning }
  function memoryStore(warning) {
    const m = new Map();
    return { warning, all: async () => [...m.values()], put: async r => { m.set(r.id, r); }, del: async id => { m.delete(id); } };
  }
  function openStore(idb) {
    const fallback = why => memoryStore('The log is kept in memory only (' + why + '): export it before you close the page.');
    if (!idb) return Promise.resolve(fallback('this browser has no IndexedDB'));
    return new Promise(resolve => {
      let req;
      try { req = idb.open('pmr171-log', 1); } catch (e) { resolve(fallback(e.message || 'storage refused')); return; }
      req.onupgradeneeded = () => { req.result.createObjectStore('qso', { keyPath: 'id' }); };
      req.onerror = () => resolve(fallback((req.error && req.error.message) || 'storage refused'));
      req.onblocked = () => resolve(fallback('another tab holds an older log open'));
      req.onsuccess = () => {
        const db = req.result;
        const run = (mode, fn) => new Promise((ok, fail) => {
          const t = db.transaction('qso', mode), r = fn(t.objectStore('qso'));
          t.oncomplete = () => ok(r && r.result); t.onerror = () => fail(t.error); t.onabort = () => fail(t.error);
        });
        resolve({ warning: '', all: () => run('readonly', s => s.getAll()), put: r => run('readwrite', s => s.put(r)), del: id => run('readwrite', s => s.delete(id)) });
      };
    });
  }

  const api = { ADIF_VER, BANDS, DUP_MS, bandOf, modeOf, modeName, radioMode, makeRecord, check, dupOf, adifDate, adifTime,
    fromAdif, exportAdif, parseAdif, importPlan, ADIF_MAX, tooLarge, Ft8Tracker, REF, REF_KEYS, POTA_MIN, refsOf, refFields, refText, potaFiles, memoryStore, openStore };
  root.OprotoLog = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
