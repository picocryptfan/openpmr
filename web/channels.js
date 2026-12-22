/* Channels over the open protocol 1.1 (CHAN_INFO, CHAN_READ, CHAN, CHAN_SET in docs/protocol.md), with MEM for a
 * 1.0 radio: one range read, edits in a working copy, bulk edits, move, insert, copy and clear, sort and filter,
 * writing back only what changed, CSV in our columns, CHIRP's generic CSV both ways, and a backup with a checked
 * restore. Our own code: no outside libraries. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const M = root.OprotoMem || require('./memories.js');
  const T = O.T;
  const DMR_KEYS = ['dmr_own', 'dmr_call', 'dmr_type', 'dmr_cc', 'dmr_slot'];
  const FIELDS = ['rx_hz', 'tx_hz', 'mode', 'rx_tone', 'tx_tone', 'rx_dcs', 'tx_dcs', 'name', 'power', 'power_step', 'step_hz', 'flags', ...DMR_KEYS];
  const inUse = c => !!(c && c.rx_hz);
  // chan-steps: a radio whose CHAN_INFO lists POWER_STEP keeps a power step per channel (0 as the VFO, 1-30);
  // other models keep their power levels in watts, by the model's own table.
  const steps = info => !!(info && (info.fields & (1 << O.TAG_OF.power_step)));
  // steps-30-fix: top, the radio's highest step for the channel's mode (O.stepTop); 25 when not given (an older radio)
  const topOf = top => Math.min(top || O.STEP_TOP_OLD, O.CHAN_STEP_MAX);
  function powerOptions(info, top) {
    if (steps(info)) return [['as VFO', 0], ...Array.from({ length: topOf(top) }, (_, n) => ['step ' + (n + 1), n + 1])];
    return [['', '']].concat((info ? info.power_dw : []).map((p, n) => [p / 10 + ' W', n]));
  }
  const bulkPowerLabel = (info, top) => steps(info) ? 'power step, 1-' + topOf(top) : 'power W'; // bulkPower asks for watts without info
  // The bulk edit's power: the fields to set, or { error } to show.
  function bulkPower(v, info, top) {
    if (steps(info)) {
      const s = String(v).trim() === '' ? NaN : Number(v);
      if (!Number.isInteger(s) || s < 0 || s > topOf(top)) return { error: 'Type a power step from 1 to ' + topOf(top) + ', or 0 to use the VFO’s.' };
      return { power_step: s };
    }
    const w = parseFloat(v) * 10, p = info ? info.power_dw : [];
    if (!(w > 0) || !p.length) return { error: 'Type the power in watts, such as 5; the nearest of the radio’s levels is used.' };
    return { power: p.reduce((best, x, n) => (Math.abs(x - w) < Math.abs(p[best] - w) ? n : best), 0) };
  }
  const fromMem = m => (m.flags & 1) ? { index: m.index, rx_hz: m.rx_hz, tx_hz: m.tx_hz, mode: m.mode, tx_tone: m.tone_dhz, name: m.name,
    flags: m.flags & 2 ? O.CF_SKIP : 0 } : { index: m.index, rx_hz: 0 };
  const empty = i => ({ index: i, rx_hz: 0 });
  // What a channel holds, for comparing: the index, offset (derived) and unknown tags left out.
  function key(c) {
    if (!inUse(c)) return '';
    return JSON.stringify(FIELDS.map(k => (c[k] instanceof Uint8Array ? O.toHex(c[k]) : c[k] === undefined ? null : c[k])).concat(c.raw ? O.toHex(c.raw) : null));
  }
  async function readAll(session, onEach) {
    if (!session.has(O.Cap.CHANNELS)) {
      const mems = await M.readAll(session, onEach);
      return { proto: '1.0', info: null, chans: mems.map(fromMem) };
    }
    const info = await session.request(T.CHAN_INFO_GET, {}, [T.CHAN_INFO]);
    const got = await session.request(T.CHAN_READ, { first: 0, count: info.count }, [T.CHAN_END], T.CHAN);
    const chans = [];
    for (let i = 0; i < info.count; i++) chans.push(empty(i));
    for (const c of got.items) if (c.index < info.count) { delete c.offset_hz; chans[c.index] = c; }
    return { proto: '1.1', info, chans };
  }
  async function writeOne(session, c, proto) {
    if (proto === '1.0') {
      return fromMem(await M.write(session, { index: c.index, flags: inUse(c) ? 1 | (c.flags & O.CF_SKIP ? 2 : 0) : 0, rx_hz: c.rx_hz || 0,
        tx_hz: c.tx_hz || c.rx_hz || 0, mode: c.mode > 7 ? 5 : c.mode || 0, tone_dhz: c.tx_tone || 0, name: c.name || '' }));
    }
    const f = inUse(c) ? Object.assign({}, c) : { index: c.index, rx_hz: 0 };
    delete f.offset_hz;
    const back = await session.request(T.CHAN_SET, f, [T.CHAN]);
    delete back.offset_hz;
    return back;
  }
  // The channels that differ between what the radio holds and the working copy.
  const changed = (stored, work) => work.filter((c, i) => key(c) !== key(stored[i]));
  // Writes each changed channel; returns { stored, errors: [{ index, error }] }.
  async function writeChanged(session, stored, work, proto) {
    const out = { stored: [], errors: [] };
    for (const c of changed(stored, work)) {
      try { const b = await writeOne(session, c, proto); stored[c.index] = b; out.stored.push(b); }
      catch (e) { out.errors.push({ index: c.index, error: M.refusal(e) }); }
    }
    return out;
  }
  const clone = c => Object.assign({}, c);
  function bulkSet(work, indexes, fields) {
    for (const i of indexes) if (inUse(work[i])) Object.assign(work[i], fields);
    return work;
  }
  function move(work, from, to) {
    const [c] = work.splice(from, 1);
    work.splice(to, 0, c);
    work.forEach((x, i) => { x.index = i; });
    return work;
  }
  function insert(work, at) {
    if (inUse(work[work.length - 1])) throw new Error('The last channel is in use, so there is no room to insert one.');
    work.pop(); work.splice(at, 0, empty(at));
    work.forEach((x, i) => { x.index = i; });
    return work;
  }
  function copy(work, from, to) { work[to] = Object.assign(clone(work[from]), { index: to }); return work; }
  function clear(work, i) { work[i] = empty(i); return work; }
  function band(hz) {
    if (!hz) return '';
    if (hz < 30e6) return 'HF'; if (hz >= 50e6 && hz <= 54e6) return '6 m'; if (hz >= 144e6 && hz <= 148e6) return '2 m';
    if (hz >= 420e6 && hz <= 450e6) return '70 cm'; return 'other';
  }
  function filter(work, by) {
    return work.filter(c => (!by.inUse || inUse(c)) && (!by.band || band(c.rx_hz) === by.band)
      && (by.mode === undefined || by.mode === '' || c.mode === Number(by.mode)));
  }
  function sortBy(list, k) {
    return list.slice().sort((a, b) => (k === 'band' ? band(a.rx_hz).localeCompare(band(b.rx_hz)) : k === 'name'
      ? String(a.name || '').localeCompare(String(b.name || '')) : (a[k] || 0) - (b[k] || 0)) || a.index - b.index);
  }
  // --- CSV in our columns ---
  const COLUMNS = ['Channel', 'Name', 'RX MHz', 'TX MHz', 'Mode', 'RX tone', 'TX tone', 'RX DCS', 'TX DCS', 'Power', 'Power step', 'Step kHz',
    'Skip', 'TX off', 'DMR own id', 'DMR call id', 'DMR call type', 'Colour code', 'Slot'];
  const CALL_TYPES = ['group', 'private', 'all'];
  const tone = t => t ? (t / 10).toFixed(1) : '';
  const dcs = v => v ? 'D' + (v & 0x1FF).toString(8).padStart(3, '0') + (v & O.DCS_INVERT ? 'I' : 'N') : '';
  function dcsOf(t) {
    t = String(t || '').trim().toUpperCase();
    if (!t) return 0;
    const m = /^D?([0-7]{3})([NI])?$/.exec(t);
    if (!m || !O.DCS.includes(parseInt(m[1], 8))) return NaN;
    return parseInt(m[1], 8) | (m[2] === 'I' ? O.DCS_INVERT : 0);
  }
  const csvCell = v => /[",\n\r]/.test(String(v)) ? '"' + String(v).replace(/"/g, '""') + '"' : String(v);
  function exportCsv(work) {
    const lines = [COLUMNS.join(',')];
    for (const c of work.filter(inUse)) {
      const dmr = c.mode === 9;
      lines.push([c.index, c.name || '', M.mhz(c.rx_hz), M.mhz(c.tx_hz || c.rx_hz), O.CHAN_MODES[c.mode || 0], tone(c.rx_tone), tone(c.tx_tone),
        dcs(c.rx_dcs), dcs(c.tx_dcs), c.power === undefined ? '' : c.power,
        c.power_step === undefined ? '' : c.power_step, c.step_hz ? c.step_hz / 1000 : '', c.flags & O.CF_SKIP ? 'yes' : '',
        c.flags & O.CF_TX_OFF ? 'yes' : '', dmr ? c.dmr_own : '', dmr ? c.dmr_call : '', dmr ? CALL_TYPES[c.dmr_type || 0] : '',
        dmr ? c.dmr_cc : '', dmr ? c.dmr_slot : ''].map(csvCell).join(','));
    }
    return lines.join('\r\n') + '\r\n';
  }
  // chan-step-mark: the step range as the app knows the board (STATE's step tops); 1 to 30 when it doesn't
  function stepRange(state) {
    const top = state && state.step_top ? Math.min(state.step_top, O.CHAN_STEP_MAX) : O.CHAN_STEP_MAX, fm = O.stepStock(state);
    return '1 to ' + top + (top > fm ? ' (FM transmits at step ' + fm + ' at most)' : '');
  }
  function check(c, info, state) {
    const max = info ? info.count : 1000, nameMax = info ? info.name_len : 16;
    if (!Number.isInteger(c.index) || c.index < 0 || c.index >= max) throw new Error('The channel number must be 0 to ' + (max - 1) + '.');
    if (!(c.rx_hz > 0) || !(c.tx_hz > 0)) throw new Error('A frequency is missing or not a number in MHz.');
    if (!(c.mode >= 0)) throw new Error('Unknown mode.');
    for (const t of [c.rx_tone, c.tx_tone]) if (Number.isNaN(t) || (t && !O.TONES.includes(t))) throw new Error('A tone is not in the radio\'s 55-tone table.');
    if (Number.isNaN(c.rx_dcs) || Number.isNaN(c.tx_dcs)) throw new Error('A DCS code is not one of the 104 standard codes.');
    if (c.power_step !== undefined && !(Number.isInteger(c.power_step) && c.power_step >= 0 && c.power_step <= O.CHAN_STEP_MAX))
      throw new Error('The power step must be 0 (as the VFO) or ' + stepRange(state) + '.');
    if ((c.name || '').length > nameMax || /[^\x20-\x7e]/.test(c.name || '')) throw new Error('The name must be up to ' + nameMax + ' plain ASCII characters.');
    for (const k of Object.keys(c)) if (c[k] === undefined || Number.isNaN(c[k])) delete c[k];
    return c;
  }
  const yes = t => /^(yes|y|1|s|skip|on)$/i.test(t);
  function rowsOf(text) { return M.parseCsv ? parseLines(String(text).replace(/^﻿/, '')) : []; }
  function parseLines(text) { // the same rules as memories.js: quotes, doubled quotes, CRLF
    const rows = []; let row = [], cell = '', q = false, line = 1, start = 1;
    for (let i = 0; i < text.length; i++) {
      const ch = text[i];
      if (q) { if (ch === '"' && text[i + 1] === '"') { cell += '"'; i++; } else if (ch === '"') q = false; else { if (ch === '\n') line++; cell += ch; } continue; }
      if (ch === '"') q = true;
      else if (ch === ',') { row.push(cell); cell = ''; }
      else if (ch === '\n' || ch === '\r') {
        if (ch === '\r' && text[i + 1] === '\n') i++;
        row.push(cell); cell = '';
        if (row.some(x => x.trim() !== '')) rows.push({ line: start, cells: row });
        row = []; line++; start = line;
      } else cell += ch;
    }
    row.push(cell);
    if (row.some(x => x.trim() !== '')) rows.push({ line: start, cells: row });
    return rows;
  }
  const CHIRP_MODES = { FM: 5, NFM: 5, WFM: 8, AM: 4, NAM: 4, USB: 1, LSB: 0, CW: 2, CWR: 3, DIG: 7, RTTY: 7, DMR: 9 };
  // Each row: { line, chan } or { line, error }. Ours or CHIRP's generic columns, told apart by the header.
  function parseCsv(text, info, state) {
    const rows = rowsOf(text);
    if (!rows.length) return [];
    const head = rows[0].cells.map(h => h.trim().toLowerCase());
    const col = n => head.indexOf(n.toLowerCase());
    const chirp = col('Location') >= 0 && col('Frequency') >= 0;
    if (!chirp && (col('Channel') < 0 || col('RX MHz') < 0)) {
      return [{ line: rows[0].line, error: 'Not a channel CSV: the first row needs our columns (Channel, RX MHz, ...) or CHIRP\'s (Location, Frequency, ...).' }];
    }
    const get = (r, n) => { const i = col(n); return i >= 0 && i < r.cells.length ? r.cells[i].trim() : ''; };
    return rows.slice(1).map(r => {
      try { return { line: r.line, chan: check(chirp ? fromChirp(r, get, info) : fromOurs(r, get), info, state) }; }
      catch (e) { return { line: r.line, error: e.message }; }
    });
  }
  const num = t => t === '' ? undefined : Number(t);
  function fromOurs(r, get) {
    const rx = M.hzOf(get(r, 'RX MHz')), txt = get(r, 'TX MHz');
    const mode = O.CHAN_MODES.findIndex(x => x.toLowerCase() === get(r, 'Mode').toLowerCase());
    const c = { index: Number(get(r, 'Channel')), rx_hz: rx, tx_hz: txt === '' ? rx : M.hzOf(txt), mode: mode < 0 ? NaN : mode,
      rx_tone: toneOf(get(r, 'RX tone')), tx_tone: toneOf(get(r, 'TX tone')), rx_dcs: dcsOf(get(r, 'RX DCS')), tx_dcs: dcsOf(get(r, 'TX DCS')),
      power: num(get(r, 'Power')), power_step: num(get(r, 'Power step')), step_hz: get(r, 'Step kHz') === '' ? undefined : Math.round(Number(get(r, 'Step kHz')) * 1000),
      flags: (yes(get(r, 'Skip')) ? O.CF_SKIP : 0) | (yes(get(r, 'TX off')) ? O.CF_TX_OFF : 0) };
    if (mode === 9) {
      Object.assign(c, { dmr_own: num(get(r, 'DMR own id')), dmr_call: num(get(r, 'DMR call id')),
        dmr_type: Math.max(0, CALL_TYPES.indexOf(get(r, 'DMR call type').toLowerCase())), dmr_cc: num(get(r, 'Colour code')), dmr_slot: num(get(r, 'Slot')) });
    } else c.name = get(r, 'Name');
    return c;
  }
  function toneOf(t) { t = String(t || '').trim(); if (!t || t === '0') return 0; return /^\d+(\.\d)?$/.test(t) ? Math.round(Number(t) * 10) : NaN; }
  function fromChirp(r, get, info) {
    const rx = M.hzOf(get(r, 'Frequency')), dup = get(r, 'Duplex').toLowerCase(), off = M.hzOf(get(r, 'Offset') || '0');
    let tx = rx, flags = /^s$/i.test(get(r, 'Skip')) ? O.CF_SKIP : 0;
    if (dup === '+') tx = rx + off; else if (dup === '-') tx = rx - off; else if (dup === 'split') tx = off; else if (dup === 'off') flags |= O.CF_TX_OFF;
    const tm = get(r, 'Tone'), rt = toneOf(get(r, 'rToneFreq')), ct = toneOf(get(r, 'cToneFreq'));
    const pol = get(r, 'DtcsPolarity').toUpperCase() || 'NN', code = get(r, 'DtcsCode'), rcode = get(r, 'RxDtcsCode') || code;
    const d = (c, p) => dcsOf(c + (p === 'R' ? 'I' : 'N'));
    const c = { index: Number(get(r, 'Location')), rx_hz: rx, tx_hz: tx, rx_tone: 0, tx_tone: 0, rx_dcs: 0, tx_dcs: 0, flags };
    if (tm === 'Tone') c.tx_tone = rt;
    else if (tm === 'TSQL') c.tx_tone = c.rx_tone = ct;
    else if (tm === 'DTCS') { c.tx_dcs = d(code, pol[0]); c.rx_dcs = d(code, pol[1]); }
    else if (tm === 'Cross') {
      const [txm, rxm] = get(r, 'CrossMode').split('->');
      if (txm === 'Tone') c.tx_tone = rt; else if (txm === 'DTCS') c.tx_dcs = d(code, pol[0]);
      if (rxm === 'Tone') c.rx_tone = ct; else if (rxm === 'DTCS') c.rx_dcs = d(rcode, pol[1]);
    } else if (tm !== '') throw new Error('Tone mode ' + tm + ' is not one this page reads.');
    const mode = CHIRP_MODES[get(r, 'Mode').toUpperCase()];
    c.mode = mode === undefined ? NaN : mode;
    if (get(r, 'TStep')) c.step_hz = Math.round(Number(get(r, 'TStep')) * 1000);
    const w = parseFloat(get(r, 'Power'));
    if (info && info.power_dw.length && w > 0) { // the nearest of the radio's levels
      let best = 0;
      info.power_dw.forEach((p, i) => { if (Math.abs(p - w * 10) < Math.abs(info.power_dw[best] - w * 10)) best = i; });
      c.power = best;
    }
    if (c.mode !== 9) c.name = get(r, 'Name');
    return c;
  }
  const CHIRP_COLUMNS = ['Location', 'Name', 'Frequency', 'Duplex', 'Offset', 'Tone', 'rToneFreq', 'cToneFreq', 'DtcsCode',
    'DtcsPolarity', 'RxDtcsCode', 'CrossMode', 'Mode', 'TStep', 'Skip', 'Power', 'Comment'];
  const CHIRP_MODE_OUT = ['LSB', 'USB', 'CW', 'CWR', 'AM', 'NFM', 'DIG', 'DIG', 'WFM', 'DMR', 'DIG'];
  // { text, lost: ['Channel 5: DMR ids, colour code, slot and call type', ...] }: what CHIRP's generic CSV can't hold.
  function exportChirp(work, info) {
    const lines = [CHIRP_COLUMNS.join(',')], lost = [];
    for (const c of work.filter(inUse)) {
      const off = (c.tx_hz || c.rx_hz) - c.rx_hz, gone = [];
      let dup = off > 0 ? '+' : off < 0 ? '-' : '';
      if (c.flags & O.CF_TX_OFF) dup = 'off';
      let tm = '', cross = 'Tone->Tone', pol = 'NN';
      const code = v => (v & 0x1FF).toString(8).padStart(3, '0');
      const txk = c.tx_dcs ? 'DTCS' : c.tx_tone ? 'Tone' : '', rxk = c.rx_dcs ? 'DTCS' : c.rx_tone ? 'Tone' : '';
      if (txk === 'Tone' && !rxk) tm = 'Tone';
      else if (txk === 'Tone' && rxk === 'Tone' && c.tx_tone === c.rx_tone) tm = 'TSQL';
      else if (txk === 'DTCS' && rxk === 'DTCS' && (c.tx_dcs & 0x1FF) === (c.rx_dcs & 0x1FF)) tm = 'DTCS';
      else if (txk || rxk) { tm = 'Cross'; cross = txk + '->' + rxk; }
      if (c.tx_dcs || c.rx_dcs) pol = (c.tx_dcs & O.DCS_INVERT ? 'R' : 'N') + (c.rx_dcs & O.DCS_INVERT ? 'R' : 'N');
      if (c.mode === 9) gone.push('DMR ids, colour code, slot and call type');
      if (c.mode === 10) gone.push('packet mode (exported as DIG)');
      if (c.mode === 6) gone.push('digital LSB (exported as DIG)');
      if (c.raw) gone.push('the radio\'s own bytes');
      if (gone.length) lost.push('Channel ' + c.index + ': ' + gone.join(', '));
      const w = info && c.power !== undefined && info.power_dw[c.power] !== undefined ? (info.power_dw[c.power] / 10).toFixed(1) + 'W' : '';
      lines.push([c.index, c.name || '', M.mhz(c.rx_hz), dup, dup === 'off' ? '0.000000' : M.mhz(Math.abs(off)), tm, tone(c.tx_tone) || '88.5',
        tone(c.rx_tone || c.tx_tone) || '88.5', c.tx_dcs ? code(c.tx_dcs) : c.rx_dcs ? code(c.rx_dcs) : '023', pol,
        c.rx_dcs ? code(c.rx_dcs) : '023', cross, CHIRP_MODE_OUT[c.mode || 0], c.step_hz ? (c.step_hz / 1000).toFixed(2) : '5.00',
        c.flags & O.CF_SKIP ? 'S' : '', w, ''].map(csvCell).join(','));
    }
    return { text: lines.join('\r\n') + '\r\n', lost };
  }
  // --- backup and restore ---
  function crc32(s) {
    let c = 0xFFFFFFFF;
    for (let i = 0; i < s.length; i++) { c ^= s.charCodeAt(i) & 0xFF; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); }
    return ((c ^ 0xFFFFFFFF) >>> 0).toString(16).padStart(8, '0');
  }
  const plain = c => Object.fromEntries(Object.entries(c).map(([k, v]) => [k, v instanceof Uint8Array ? O.toHex(v) : v]));
  const unplain = c => Object.fromEntries(Object.entries(c).map(([k, v]) => [k, (k === 'raw' || k === 'extra') && typeof v === 'string' ? O.fromHex(v) : v]));
  function backup(work, radio) {
    const channels = work.filter(inUse).map(plain), body = JSON.stringify(channels);
    return JSON.stringify({ format: 'pmr171-channels', version: 1, model: radio.model, variant: radio.variant, count: work.length,
      channels, checksum: crc32(body) }, null, 1);
  }
  // The changes a restore would write: [{ index, what: 'add' | 'change' | 'clear', before, after }]; throws on a bad file.
  function restorePlan(text, work, radio) {
    let b;
    try { b = JSON.parse(text); } catch (e) { throw new Error('This file is not a channel backup: it is not JSON.'); }
    if (!b || b.format !== 'pmr171-channels' || !Array.isArray(b.channels)) throw new Error('This file is not a channel backup.');
    if (crc32(JSON.stringify(b.channels)) !== b.checksum) throw new Error('The backup\'s checksum does not match: the file was changed or cut short.');
    if (b.model !== radio.model) throw new Error('This backup is from model ' + b.model + ' and this radio is model ' + radio.model + '.');
    const after = work.map(c => empty(c.index));
    for (const c of b.channels) {
      if (!(c.index >= 0 && c.index < work.length)) throw new Error('The backup has channel ' + c.index + ', past this radio\'s last one.');
      after[c.index] = unplain(c);
    }
    const plan = [];
    after.forEach((a, i) => {
      if (key(a) === key(work[i])) return;
      plan.push({ index: i, what: !inUse(work[i]) ? 'add' : !inUse(a) ? 'clear' : 'change', before: work[i], after: a });
    });
    return plan;
  }
  const api = { readAll, writeOne, writeChanged, changed, bulkSet, move, insert, copy, clear, band, filter, sortBy, exportCsv,
    parseCsv, exportChirp, backup, restorePlan, crc32, inUse, COLUMNS, CHIRP_COLUMNS, dcs, dcsOf,
    steps, powerOptions, bulkPower, bulkPowerLabel, stepRange };
  root.OprotoChan = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
