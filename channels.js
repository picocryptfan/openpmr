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
  const FIELDS = ['rx_hz', 'tx_hz', 'mode', 'rx_tone', 'tx_tone', 'rx_dcs', 'tx_dcs', 'name', 'power', 'power_step', 'watts_dw', 'step_hz', 'flags', ...DMR_KEYS];
  const inUse = c => !!(c && c.rx_hz);
  // chan-steps: a radio whose CHAN_INFO lists POWER_STEP keeps a power step per channel (0 as the VFO, 1-30);
  // other models keep their power levels in watts, by the model's own table.
  const steps = info => !!(info && (info.fields & (1 << O.TAG_OF.power_step)));
  // steps-30-fix: top, the radio's highest step for the channel's mode (O.stepTop); 25 when not given (an older radio)
  const topOf = top => Math.min(top || O.STEP_TOP_OLD, O.CHAN_STEP_MAX);
  // watts-app: a radio whose CHAN_INFO lists WATTS keeps watts or a step, whichever was set last (watts_dw 0: the step)
  const watts = info => !!(info && (info.fields & (1 << O.TAG_OF.watts_dw)));
  // The table's power choice for a channel, and what picking one sets.
  const powerValue = (c, info) => (watts(info) ? (c.watts_dw ? 'w' + c.watts_dw : 's' + (c.power_step || 0))
    : steps(info) ? String(c.power_step || 0) : c.power === undefined ? '' : String(c.power));
  function setPower(c, v, info) {
    if (watts(info)) { if (v[0] === 'w') { c.watts_dw = +v.slice(1); delete c.power_step; } else { c.watts_dw = 0; c.power_step = +v.slice(1); } }
    else if (steps(info)) c.power_step = +v;
    else if (v === '') delete c.power; else c.power = +v;
    return c;
  }
  // A channel as CHAN_SET takes it: watts only to a radio that lists them, and then alone, so no step beside them can win;
  // a step with watts 0, so the radio doesn't take it for the step it keeps beside watts.
  function wire(c, info) {
    const f = Object.assign({}, c);
    if (!watts(info)) {
      if (f.watts_dw && f.power_step === undefined) throw new Error(NO_WATTS);
      delete f.watts_dw;
    } else if (f.watts_dw) delete f.power_step;
    else if (f.power_step !== undefined) f.watts_dw = 0;
    return f;
  }
  const NO_WATTS = 'This radio keeps a channel\'s power as a step, not in watts: give it a power step, or update its firmware.';
  function powerOptions(info, top) {
    if (watts(info)) return [['as VFO', 's0'], ...O.WATT_FIGURES.map(d => [O.wattsText(d), 'w' + d]), ...Array.from({ length: topOf(top) }, (_, n) => ['step ' + (n + 1), 's' + (n + 1)])];
    if (steps(info)) return [['as VFO', 0], ...Array.from({ length: topOf(top) }, (_, n) => ['step ' + (n + 1), n + 1])];
    return [['', '']].concat((info ? info.power_dw : []).map((p, n) => [p / 10 + ' W', n]));
  }
  const bulkPowerLabel = (info, top) => watts(info) ? 'power, W' : steps(info) ? 'power step, 1-' + topOf(top) : 'power W'; // bulkPower asks for watts without info
  // The bulk edit's power: the fields to set, or { error } to show.
  function bulkPower(v, info, top) {
    if (watts(info)) {
      const t = String(v).trim(), m = /^step\s*(\d+)$/i.exec(t), w = /^\d+(\.\d+)?\s*w?$/i.test(t) ? Math.round(parseFloat(t) * 10) : NaN;
      if (m && +m[1] >= 1 && +m[1] <= topOf(top)) return { watts_dw: 0, power_step: +m[1] };
      if (w === 0) return { watts_dw: 0, power_step: 0 };
      if (!(w >= 1 && w <= O.WATTS_MAX_DW)) return { error: 'Type the power in watts, 0.1 to 20, a step such as "step 12", or 0 to use the VFO’s.' };
      return { watts_dw: O.wattFigure(w), power_step: undefined };
    }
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
    return JSON.stringify(FIELDS.map(k => (k === 'watts_dw' ? c[k] || 0 : k === 'power_step' && c.watts_dw ? null : c[k] instanceof Uint8Array ? O.toHex(c[k]) : c[k] === undefined ? null : c[k])).concat(c.raw ? O.toHex(c.raw) : null));
  }
  // Channels first to first + count - 1. The radio answers for every one, empty ones too, so one that is missing was lost on the
  // way (seen twice in about 130 reads, 25 Dec 2026): it is asked for again, and never taken for an empty channel.
  async function readRange(session, first, count) {
    const at = new Map();
    let ask = [[first, count]];
    for (let n = 0; n < 3 && ask.length; n++) {
      for (const [f, k] of ask) {
        const got = await session.request(T.CHAN_READ, { first: f, count: k }, [T.CHAN_END], T.CHAN);
        for (const c of got.items) if (c.index >= first && c.index < first + count) at.set(c.index, c);
      }
      ask = [];
      for (let i = first; i < first + count; i++) {
        if (at.has(i)) continue;
        const last = ask[ask.length - 1];
        if (last && last[0] + last[1] === i) last[1]++; else ask.push([i, 1]);
      }
    }
    if (ask.length) throw new Error('Channel ' + ask[0][0] + (ask.length > 1 || ask[0][1] > 1 ? ' and others' : '') + ' did not arrive from the radio. Read the channels again');
    return [...at.values()].sort((a, b) => a.index - b.index);
  }
  async function readAll(session, onEach) {
    if (!session.has(O.Cap.CHANNELS)) {
      const mems = await M.readAll(session, onEach);
      return { proto: '1.0', info: null, chans: mems.map(fromMem) };
    }
    const info = await session.request(T.CHAN_INFO_GET, {}, [T.CHAN_INFO]);
    const chans = await readRange(session, 0, info.count);
    for (const c of chans) delete c.offset_hz;
    return { proto: '1.1', info, chans };
  }
  async function writeOne(session, c, proto, info) {
    if (proto === '1.0') {
      return fromMem(await M.write(session, { index: c.index, flags: inUse(c) ? 1 | (c.flags & O.CF_SKIP ? 2 : 0) : 0, rx_hz: c.rx_hz || 0,
        tx_hz: c.tx_hz || c.rx_hz || 0, mode: c.mode > 7 ? 5 : c.mode || 0, tone_dhz: c.tx_tone || 0, name: c.name || '' }));
    }
    const f = inUse(c) ? wire(c, info) : { index: c.index, rx_hz: 0 };
    delete f.offset_hz;
    const back = await session.request(T.CHAN_SET, f, [T.CHAN]);
    delete back.offset_hz;
    return back;
  }
  // The channels that differ between what the radio holds and the working copy.
  const changed = (stored, work) => work.filter((c, i) => key(c) !== key(stored[i]));
  // Writes each changed channel; returns { stored, errors: [{ index, error }], lost }: lost, how many were not confirmed as the link went.
  async function writeChanged(session, stored, work, proto, info) {
    const out = { stored: [], errors: [], lost: 0 }, list = changed(stored, work);
    for (const c of list) {
      try { const b = await writeOne(session, c, proto, info); stored[c.index] = b; out.stored.push(b); }
      catch (e) {
        if (session.connected === false) { out.lost = list.length - out.stored.length - out.errors.length; break; }
        out.errors.push({ index: c.index, error: M.refusal(e) });
      }
    }
    return out;
  }
  const clone = c => Object.assign({}, c);
  // A file's channel over the one the radio holds there: what the file has no word for stays, as CHAN_SET leaves it, so a
  // file read back unchanged changes nothing. Of the power's three fields the file's own stands alone.
  function overStored(c, old, info) {
    if (!inUse(c) || !inUse(old)) return c;
    const out = clone(c), power = ['power', 'power_step', 'watts_dw'], given = power.some(k => c[k] !== undefined);
    for (const k of Object.keys(old)) if (out[k] === undefined && k !== 'offset_hz' && !(given && power.includes(k))) out[k] = old[k];
    for (const k of FIELDS) if (info && info.fields !== undefined && !(info.fields & (1 << O.TAG_OF[k])) && old[k] === undefined) delete out[k];   // the radio keeps no such field: no change (notKept says so)
    return out;
  }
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
  const COLUMNS = ['Channel', 'Name', 'RX MHz', 'TX MHz', 'Mode', 'RX tone', 'TX tone', 'RX DCS', 'TX DCS', 'Power', 'Power step', 'Power W', 'Step kHz',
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
        c.power_step !== undefined ? c.power_step : c.watts_dw ? 1 : '', c.watts_dw ? c.watts_dw / 10 : '', c.step_hz ? c.step_hz / 1000 : '', c.flags & O.CF_SKIP ? 'yes' : '',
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
    if (!(c.mode >= 0 && c.mode < O.CHAN_MODES.length)) throw new Error('Unknown mode.');
    for (const t of [c.rx_tone, c.tx_tone]) if (Number.isNaN(t) || (t && !O.TONES.includes(t))) throw new Error('A tone is not in the radio\'s 55-tone table.');
    if ([c.rx_dcs, c.tx_dcs].some(d => Number.isNaN(d) || (d && !O.DCS.includes(d & ~O.DCS_INVERT)))) throw new Error('A DCS code is not one of the 104 standard codes.');
    if (c.power_step !== undefined && !(Number.isInteger(c.power_step) && c.power_step >= 0 && c.power_step <= O.CHAN_STEP_MAX))
      throw new Error('The power step must be 0 (as the VFO) or ' + stepRange(state) + '.');
    if (c.watts_dw !== undefined && !(Number.isInteger(c.watts_dw) && c.watts_dw >= 0 && c.watts_dw <= O.WATTS_MAX_DW)) throw new Error('The power in watts must be 0.1 to 20.');
    if (c.watts_dw) c.watts_dw = O.wattFigure(c.watts_dw);
    if (info && !watts(info)) { if (c.watts_dw && c.power_step === undefined) throw new Error(NO_WATTS); delete c.watts_dw; }
    const whole = (v, lo, hi) => v === undefined || Number.isNaN(v) || (Number.isInteger(v) && v >= lo && v <= hi);   // NaN: a CSV cell of no number, left out below
    const levels = info && info.power_dw ? info.power_dw.length : 0;
    if (!whole(c.power, 0, levels ? levels - 1 : 255)) throw new Error('The power is not one of the radio\'s levels.');
    if (!whole(c.step_hz, 0, 0xFFFFFFFF)) throw new Error('The tuning step is not a number the radio takes.');
    if (!whole(c.dmr_own, 0, 0xFFFFFFFF) || !whole(c.dmr_call, 0, 0xFFFFFFFF) || !whole(c.dmr_type, 0, 2) || !whole(c.dmr_cc, 0, 15) || !whole(c.dmr_slot, 1, 2))
      throw new Error('A DMR field is out of range: ids are whole numbers, the colour code 0 to 15, the slot 1 or 2.');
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
      try {
        const chan = check(chirp ? fromChirp(r, get, info) : fromOurs(r, get), info, state);
        const noPower = chirp && parseFloat(get(r, 'Power')) > 0 && chan.watts_dw === undefined && chan.power === undefined;   // a power the radio has no way to hold
        return Object.assign({ line: r.line, chan }, noPower ? { noPower } : {});
      }
      catch (e) { return { line: r.line, error: e.message }; }
    });
  }
  // import-notkept: what a file's channels carry that CHAN_INFO says this radio doesn't keep, in one line for the import; '' when
  // nothing is lost. rows: [{ chan, noPower }], as parseCsv and the repeater list make them.
  function notKept(rows, info) {
    if (!info || info.fields === undefined) return '';
    const kept = k => !!(info.fields & (1 << O.TAG_OF[k])), n = f => rows.filter(f).length;
    const dcs = n(({ chan: c }) => (c.tx_dcs && !kept('tx_dcs')) || (c.rx_dcs && !kept('rx_dcs')));
    const power = n(r => r.noPower || (r.chan.power !== undefined && !kept('power') && !r.chan.power_step && !r.chan.watts_dw));
    const step = n(({ chan: c }) => c.step_hz && !kept('step_hz'));
    const list = [[dcs, 'the DCS code'], [power, 'the power'], [step, 'the tuning step']].filter(x => x[0]).map(([k, t]) => t + ' (' + k + ' channel' + (k === 1 ? '' : 's') + ')');
    if (!list.length) return '';
    return 'This radio can’t keep some of what the file holds, so writing leaves it out: ' + list.join(', ') + '.'
      + (dcs ? ' A repeater that needs a DCS code won’t open for you.' : '')
      + (power && steps(info) ? ' Those channels use the VFO’s power unless you set one in the Power column.' : '');
  }
  const num = t => t === '' ? undefined : Number(t);
  function fromOurs(r, get) {
    const rx = M.hzOf(get(r, 'RX MHz')), txt = get(r, 'TX MHz');
    const mode = O.CHAN_MODES.findIndex(x => x.toLowerCase() === get(r, 'Mode').toLowerCase());
    const c = { index: Number(get(r, 'Channel')), rx_hz: rx, tx_hz: txt === '' ? rx : M.hzOf(txt), mode: mode < 0 ? NaN : mode,
      rx_tone: toneOf(get(r, 'RX tone')), tx_tone: toneOf(get(r, 'TX tone')), rx_dcs: dcsOf(get(r, 'RX DCS')), tx_dcs: dcsOf(get(r, 'TX DCS')),
      power: num(get(r, 'Power')), power_step: num(get(r, 'Power step')), watts_dw: get(r, 'Power W') === '' ? undefined : Math.round(Number(get(r, 'Power W')) * 10), step_hz: get(r, 'Step kHz') === '' ? undefined : Math.round(Number(get(r, 'Step kHz')) * 1000),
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
    if (watts(info) && w >= 0.1 && w * 10 <= O.WATTS_MAX_DW) c.watts_dw = Math.round(w * 10);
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
      const w = c.watts_dw ? (c.watts_dw / 10).toFixed(1) + 'W' : info && c.power !== undefined && info.power_dw[c.power] !== undefined ? (info.power_dw[c.power] / 10).toFixed(1) + 'W' : '';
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
  // sec-fixes-3: a backup's channel as the radio would read it. Its tags are made and read back, so a number that
  // wraps on the way, or a known field tucked into extra, can't pass as something else; then a CSV row's checks.
  function fromBackup(c, info, state) {
    const f = unplain(c);
    delete f.index;
    if (!f.rx_hz) throw new Error('A frequency is missing or not a number in MHz.');
    let p;
    try { p = O.chanParse(O.chanTags(f), true); } catch (e) { throw new Error('It holds a value the radio does not take.'); }
    for (const k of FIELDS) if (f[k] !== undefined && f[k] !== p[k]) throw new Error('It holds a value the radio does not take: ' + k + '.');
    if (p.offset_hz !== undefined) {
      const tx = p.rx_hz + p.offset_hz;
      if (p.tx_hz !== undefined && p.tx_hz !== tx) throw new Error('Its TX frequency and its offset disagree.');
      p.tx_hz = tx; delete p.offset_hz;
    }
    if (p.raw && info && info.raw_len && p.raw.length !== info.raw_len) throw new Error('The radio\'s own bytes are not of its length.');
    p.index = c.index;
    if (p.tx_hz === undefined) p.tx_hz = p.rx_hz;   // as a CSV's empty TX
    return check(p, info, state);
  }
  // A field the backup leaves out would stay as the radio has it, unseen: it is sent as none instead.
  function fillFrom(a, before) {
    if (!inUse(a) || !inUse(before)) return a;
    for (const k of ['rx_tone', 'tx_tone', 'rx_dcs', 'tx_dcs', 'power_step', 'watts_dw', 'flags']) if (a[k] === undefined && before[k] !== undefined) a[k] = 0;
    if (a.name === undefined && before.name !== undefined && a.mode !== 9) a.name = '';
    return a;
  }
  // What a write changes in where and how a channel transmits, each old value beside the new one: 'TX 146.340 MHz to
  // 147.540 MHz; TX off yes to no'. A new channel says all it has; '' when nothing of it differs. A field CHAN_INFO
  // doesn't list is one the radio drops (docs/protocol.md): said beside it.
  function changeText(before, after, info) {
    if (!inUse(after)) return '';
    const had = inUse(before), out = [], level = v => (info && info.power_dw && info.power_dw[v] !== undefined ? info.power_dw[v] / 10 + ' W' : 'level ' + v);
    const bit = b => v => (v & b ? 'yes' : 'no'), kept = k => !info || info.fields === undefined || !!(info.fields & (1 << O.TAG_OF[k]));
    for (const [name, k, say, none] of [['TX', 'tx_hz', v => M.mhz(v) + ' MHz'], ['TX tone', 'tx_tone', tone, 'none'], ['RX tone', 'rx_tone', tone, 'none'],
      ['TX DCS', 'tx_dcs', dcs, 'none'], ['RX DCS', 'rx_dcs', dcs, 'none'], ['power step', 'power_step', v => v ? String(v) : 'as the VFO'], ['power in watts', 'watts_dw', v => v ? O.wattsText(v) : '', 'by step'], ['power', 'power', level],
      ['TX off', 'flags', bit(O.CF_TX_OFF)], ['skip', 'flags', bit(O.CF_SKIP)], ['DMR own id', 'dmr_own', String], ['DMR call id', 'dmr_call', String],
      ['DMR call type', 'dmr_type', v => CALL_TYPES[v]], ['colour code', 'dmr_cc', String], ['slot', 'dmr_slot', String]]) {
      const at = c => (k === 'tx_hz' ? c.tx_hz || c.rx_hz : c[k]);
      if (at(after) === undefined || (k === 'power_step' && after.watts_dw) || (k === 'watts_dw' && !after.watts_dw && !(before && before.watts_dw))) continue;
      const now = say(at(after)) || none, old = had ? (at(before) === undefined ? (k === 'flags' ? 'no' : none || 'not set') : say(at(before)) || none) : null;
      if (had ? old !== now : k === 'tx_hz' || (now !== none && now !== 'no')) out.push(name + ' ' + (had ? old + ' to ' : '') + now + (kept(k) ? '' : ', which this radio doesn\'t keep'));
    }
    const hex = v => (v ? O.toHex(Uint8Array.from(v)) : '');
    if (after.raw && hex(after.raw) !== (had ? hex(before.raw) : '') || (after.extra && hex(after.extra) !== (had ? hex(before.extra) : ''))) out.push('other settings of the channel, which this page can\'t name');
    return out.join('; ');
  }
  // The changes a restore would write: [{ index, what: 'add' | 'change' | 'clear', before, after }]; throws on a bad file.
  // Its refused: [{ index, error }], the file's channels that failed a check; those stay as the radio has them.
  function restorePlan(text, work, radio, info, state) {
    let b;
    try { b = JSON.parse(text); } catch (e) { throw new Error('This file is not a channel backup: it is not JSON.'); }
    if (!b || b.format !== 'pmr171-channels' || !Array.isArray(b.channels)) throw new Error('This file is not a channel backup.');
    if (crc32(JSON.stringify(b.channels)) !== b.checksum) throw new Error('The backup\'s checksum does not match: the file was changed or cut short.');
    if (b.model !== radio.model) throw new Error('This backup is from model ' + b.model + ' and this radio is model ' + radio.model + '.');
    const after = work.map(c => empty(c.index)), seen = new Set(), plan = [];
    plan.refused = [];
    for (const c of b.channels) {
      if (!c || typeof c !== 'object') throw new Error('This file is not a channel backup: an entry in it is not a channel.');
      if (!(Number.isInteger(c.index) && c.index >= 0 && c.index < work.length)) throw new Error('The backup has channel ' + c.index + ', which this radio does not have.');
      if (seen.has(c.index)) throw new Error('The backup has channel ' + c.index + ' twice.');
      seen.add(c.index);
      const now = work[c.index];
      try { after[c.index] = key(unplain(c)) === key(now) ? now : fillFrom(fromBackup(c, info, state), now); }   // as the radio has it: nothing to check
      catch (e) { plan.refused.push({ index: c.index, error: e.message }); after[c.index] = now; }
    }
    after.forEach((a, i) => {
      if (key(a) === key(work[i])) return;
      plan.push({ index: i, what: !inUse(work[i]) ? 'add' : !inUse(a) ? 'clear' : 'change', before: work[i], after: a });
    });
    return plan;
  }
  // A choice in the table holds only its own value until it is pressed or reached with Tab: with 1000 rows of about 60
  // choices each, drawing the table took seconds. options: [text, value]; make: a new option from them.
  function lateOptions(el, options, value, make) {
    const at = options.find(o => String(o[1]) === String(value));
    let whole = false;
    if (at) el.add(make(...at));
    el.value = String(value);
    const fill = () => {
      if (whole) return;
      whole = true;
      const now = el.value;
      el.replaceChildren(...options.map(o => make(...o)));
      el.value = now;
    };
    for (const e of ['pointerdown', 'mousedown', 'focus']) el.addEventListener(e, fill);
    return el;
  }
  const api = { readAll, readRange, writeOne, writeChanged, changed, overStored, lateOptions, bulkSet, move, insert, copy, clear, band, filter, sortBy, exportCsv,
    parseCsv, exportChirp, watts, powerValue, setPower, backup, restorePlan, changeText, notKept, crc32, inUse, COLUMNS, CHIRP_COLUMNS, dcs, dcsOf,
    steps, powerOptions, bulkPower, bulkPowerLabel, stepRange };
  root.OprotoChan = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
