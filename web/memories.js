/* Memories over the open protocol (MEM_GET, MEM, MEM_SET in docs/protocol.md): read them all, write one,
 * and CSV in our own columns, or CHIRP's generic CSV columns on import. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T, Err = O.Err;
  const MAX = 1000, NAME_MAX = 16;
  // the 50 standard CTCSS tones, in 0.1 Hz
  const TONES = [670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188, 1230,
    1273, 1318, 1365, 1413, 1462, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928,
    1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541];
  const COLUMNS = ['Memory', 'Name', 'RX MHz', 'TX MHz', 'Mode', 'Tone Hz', 'Skip'];
  const CHIRP_MODES = { FM: 5, NFM: 5, WFM: 5, AM: 4, NAM: 4, USB: 1, LSB: 0, CW: 2, CWR: 3, DIG: 7, RTTY: 7 };

  // MEM has no count: read from 0 until the radio says the index is past its last memory.
  async function readAll(session, onEach) {
    const out = [];
    for (let i = 0; i < MAX; i++) {
      try { out.push(await session.request(T.MEM_GET, { index: i }, [T.MEM])); }
      catch (e) { if (e.code === Err.BAD_VALUE) break; throw e; }
      if (onEach) onEach(i);
    }
    return out;
  }
  function write(session, m) {
    return session.request(T.MEM_SET, { index: m.index, flags: m.flags, rx_hz: m.rx_hz, tx_hz: m.tx_hz, mode: m.mode,
      tone_dhz: m.tone_dhz, name: m.name }, [T.MEM]);
  }
  function refusal(e) {
    return e && e.code === Err.BAD_VALUE ? 'The radio refused it: a frequency, tone or name it can\'t store.' : (e && e.message) || String(e);
  }

  const mhz = hz => (hz / 1e6).toFixed(6).replace(/0{1,3}$/, '');
  function hzOf(text) {
    const t = String(text).trim();
    if (!/^\d+(\.\d{1,6})?$/.test(t)) return NaN;
    const [a, b = ''] = t.split('.');
    return Number(a) * 1e6 + Number(b.padEnd(6, '0'));
  }
  function toneOf(text) {
    const t = String(text || '').trim();
    if (t === '' || t === '0' || /^none$/i.test(t)) return 0;
    if (!/^\d+(\.\d)?$/.test(t)) return NaN;
    return Math.round(Number(t) * 10);
  }
  const csvCell = v => /[",\n\r]/.test(String(v)) ? '"' + String(v).replace(/"/g, '""') + '"' : String(v);
  function parseLines(text) {
    const rows = []; let row = [], cell = '', q = false, line = 1, start = 1;
    for (let i = 0; i < text.length; i++) {
      const c = text[i];
      if (q) { if (c === '"' && text[i + 1] === '"') { cell += '"'; i++; } else if (c === '"') q = false; else { if (c === '\n') line++; cell += c; } continue; }
      if (c === '"') q = true;
      else if (c === ',') { row.push(cell); cell = ''; }
      else if (c === '\n' || c === '\r') {
        if (c === '\r' && text[i + 1] === '\n') i++;
        row.push(cell); cell = '';
        if (row.some(x => x.trim() !== '')) rows.push({ line: start, cells: row });
        row = []; line++; start = line;
      } else cell += c;
    }
    row.push(cell);
    if (row.some(x => x.trim() !== '')) rows.push({ line: start, cells: row });
    return rows;
  }

  function exportCsv(mems) {
    const lines = [COLUMNS.join(',')];
    for (const m of mems) {
      if (!(m.flags & 1)) continue;
      lines.push([m.index, m.name, mhz(m.rx_hz), mhz(m.tx_hz), O.MODES[m.mode], m.tone_dhz ? (m.tone_dhz / 10).toFixed(1) : '',
        m.flags & 2 ? 'yes' : ''].map(csvCell).join(','));
    }
    return lines.join('\r\n') + '\r\n';
  }

  // Each row: { line, mem } or { line, error }. Our columns or CHIRP's generic ones, told apart by the header.
  function parseCsv(text) {
    const rows = parseLines(String(text).replace(/^﻿/, ''));
    if (!rows.length) return [];
    const head = rows[0].cells.map(h => h.trim());
    const col = name => head.findIndex(h => h.toLowerCase() === name.toLowerCase());
    const chirp = col('Location') >= 0 && col('Frequency') >= 0;
    if (!chirp && (col('Memory') < 0 || col('RX MHz') < 0)) {
      return [{ line: rows[0].line, error: 'Not a memory CSV: the first row needs our columns (' + COLUMNS.join(', ') + ') or CHIRP\'s (Location, Frequency, ...).' }];
    }
    const get = (r, name) => { const i = col(name); return i >= 0 && i < r.cells.length ? r.cells[i].trim() : ''; };
    return rows.slice(1).map(r => {
      try { return { line: r.line, mem: chirp ? fromChirp(r, get) : fromOurs(r, get) }; }
      catch (e) { return { line: r.line, error: e.message }; }
    });
  }
  function check(m) {
    if (!Number.isInteger(m.index) || m.index < 0 || m.index >= MAX) throw new Error('The memory number must be 0 to ' + (MAX - 1) + '.');
    if (!(m.rx_hz > 0)) throw new Error('The RX frequency is missing or not a number in MHz.');
    if (!(m.tx_hz > 0)) throw new Error('The TX frequency is not a number in MHz.');
    if (!(m.mode >= 0)) throw new Error('Unknown mode.');
    if (Number.isNaN(m.tone_dhz) || (m.tone_dhz && !TONES.includes(m.tone_dhz))) throw new Error('The tone is not one of the 50 standard CTCSS tones.');
    if (m.name.length > NAME_MAX || /[^\x20-\x7e]/.test(m.name)) throw new Error('The name must be up to ' + NAME_MAX + ' plain ASCII characters.');
    return m;
  }
  function fromOurs(r, get) {
    const rx = hzOf(get(r, 'RX MHz')), txText = get(r, 'TX MHz');
    const mode = O.MODES.findIndex(x => x.toLowerCase() === get(r, 'Mode').toLowerCase());
    return check({ index: Number(get(r, 'Memory')), flags: 1 | (/^(yes|y|1|s|skip)$/i.test(get(r, 'Skip')) ? 2 : 0), rx_hz: rx,
      tx_hz: txText === '' ? rx : hzOf(txText), mode: mode < 0 ? NaN : mode, tone_dhz: toneOf(get(r, 'Tone Hz')), name: get(r, 'Name') });
  }
  function fromChirp(r, get) {
    const rx = hzOf(get(r, 'Frequency')), dup = get(r, 'Duplex').toLowerCase(), off = hzOf(get(r, 'Offset') || '0');
    let tx = rx;
    if (dup === '+') tx = rx + off; else if (dup === '-') tx = rx - off; else if (dup === 'split') tx = off;
    else if (dup === 'off') throw new Error('TX off is not something a memory can hold over the link.');
    const tm = get(r, 'Tone');
    let tone = 0;
    if (tm === 'Tone') tone = toneOf(get(r, 'rToneFreq')); else if (tm === 'TSQL') tone = toneOf(get(r, 'cToneFreq'));
    else if (tm !== '') throw new Error('Tone mode ' + tm + ' is not carried by MEM, which has one CTCSS tone.');
    const mode = CHIRP_MODES[get(r, 'Mode').toUpperCase()];
    return check({ index: Number(get(r, 'Location')), flags: 1 | (/^s$/i.test(get(r, 'Skip')) ? 2 : 0), rx_hz: rx, tx_hz: tx,
      mode: mode === undefined ? NaN : mode, tone_dhz: tone, name: get(r, 'Name') });
  }

  // Writes each good row; a row the radio refuses gets its reason. Returns the rows.
  async function importRows(session, rows) {
    for (const row of rows) {
      if (row.error) continue;
      try { row.stored = await write(session, row.mem); } catch (e) { row.error = refusal(e); }
    }
    return rows;
  }

  const api = { readAll, write, refusal, exportCsv, parseCsv, importRows, TONES, COLUMNS, NAME_MAX, mhz, hzOf };
  root.OprotoMem = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
