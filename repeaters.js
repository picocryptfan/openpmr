/* The repeater directory import: a repeater list the operator downloads (Open Repeater's JSON or CSV export, or
 * another list with like columns) read into channels: the output and input frequencies (or an offset), CTCSS or DCS,
 * the mode, a name from the call and the place. Filtered by distance from a point and by band, nearest first, and
 * placed in the free channel slots; the page shows the list for a confirm step before anything is written. Column
 * names are matched loosely, as the export's exact names were not found in the project's public docs. Nothing here
 * fetches anything. No outside code. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const C = root.OprotoChan || require('./channels.js');
  // our field and the column names it is read from, compared in lower case with everything but letters and digits dropped
  const ALIASES = {
    out: ['frequency', 'freq', 'output', 'outputfrequency', 'outputfreq', 'downlink', 'downlinkfrequency', 'frequencymhz'],
    input: ['input', 'inputfrequency', 'inputfreq', 'uplink', 'uplinkfrequency'],
    offset: ['offset', 'offsetmhz', 'shift', 'txoffset'],
    tone: ['ctcss', 'tone', 'pl', 'ctcsstone', 'accesstone', 'uplinktone', 'ctcssin', 'toneup'],
    tsq: ['tsq', 'ctcssrx', 'ctcssout', 'downlinktone'],
    dcs: ['dcs', 'dcscode', 'dtcs', 'dtcscode'],
    mode: ['mode', 'modes', 'modulation'],
    call: ['callsign', 'call', 'name', 'label', 'identifier'],
    city: ['city', 'location', 'nearestcity', 'town', 'place', 'qth'],
    lat: ['lat', 'latitude'], lon: ['lon', 'lng', 'long', 'longitude'],
    cc: ['colorcode', 'colourcode', 'cc', 'dmrcolorcode'],
    status: ['status', 'operational'] };
  const norm = k => String(k).toLowerCase().replace(/[^a-z0-9]/g, '');
  const OFF_AIR = /^(off[- ]?air|offline|down|no|false|0|inactive|closed|testing)$/i;
  const FM = new Set(['FM', 'NFM', 'ANALOG', 'ANALOGUE', 'FMN']);

  // CSV rows as arrays: quotes, doubled quotes, CRLF
  function csvRows(text) {
    const rows = []; let row = [], cell = '', q = false, line = 1, start = 1;
    for (let i = 0; i < text.length; i++) {
      const ch = text[i];
      if (q) { if (ch === '"' && text[i + 1] === '"') { cell += '"'; i++; } else if (ch === '"') q = false; else { if (ch === '\n') line++; cell += ch; } continue; }
      if (ch === '"') q = true;
      else if (ch === ',') { row.push(cell); cell = ''; }
      else if (ch === '\n' || ch === '\r') {
        if (ch === '\r' && text[i + 1] === '\n') i++;
        row.push(cell); if (row.some(c => c.trim())) rows.push({ line: start, cells: row }); row = []; cell = ''; start = ++line;
      } else cell += ch;
    }
    row.push(cell); if (row.some(c => c.trim())) rows.push({ line: start, cells: row });
    return rows;
  }
  // the file as plain objects, one per repeater, with a line or item number
  function items(text) {
    text = String(text).replace(/^﻿/, '');
    if (/^\s*[[{]/.test(text)) {
      let j;
      try { j = JSON.parse(text); } catch (e) { throw new Error('The file starts like JSON but is not JSON: ' + e.message); }
      let list = Array.isArray(j) ? j : null;
      if (!list && j && typeof j === 'object') list = ['results', 'repeaters', 'data', 'items', 'features'].map(k => j[k]).find(Array.isArray)
        || Object.values(j).find(Array.isArray);
      if (!list) throw new Error('No list of repeaters found in the JSON.');
      return list.map((x, i) => {
        const o = Object.assign({}, x && x.properties ? x.properties : x);
        const g = x && x.geometry && Array.isArray(x.geometry.coordinates) ? x.geometry.coordinates : null;   // GeoJSON: [lon, lat]
        if (g) { o.longitude = g[0]; o.latitude = g[1]; }
        return { line: i + 1, o };
      });
    }
    const rows = csvRows(text);
    if (rows.length < 2) throw new Error('The file has no repeaters: a header row and one row per repeater are needed.');
    const head = rows[0].cells;
    return rows.slice(1).map(r => ({ line: r.line, o: Object.fromEntries(head.map((h, i) => [h, r.cells[i] === undefined ? '' : r.cells[i]])) }));
  }
  // MHz, kHz or Hz, told apart by size
  function hzOf(v) {
    const n = parseFloat(String(v).replace(/[^0-9.+-]/g, ''));
    if (!Number.isFinite(n) || n <= 0) return 0;
    return Math.round(n > 1e6 ? n : n > 1e4 ? n * 1e3 : n * 1e6);
  }
  function offsetOf(v) {
    const n = parseFloat(String(v).replace(/[^0-9.+-]/g, ''));
    if (!Number.isFinite(n)) return 0;
    const a = Math.abs(n);
    return Math.round(a < 100 ? n * 1e6 : a < 1e5 ? n * 1e3 : n);
  }
  // a tone in the radio's table, in tenths of Hz; 0 for none; NaN when not one the radio has
  function toneOf(v) {
    const s = String(v === undefined || v === null ? '' : v).trim();
    if (!s || /^(none|no|off|0|csq|carrier)$/i.test(s)) return 0;
    const n = Math.round(parseFloat(s.replace(/[^0-9.]/g, '')) * 10);
    return O.TONES.includes(n) ? n : NaN;
  }
  // The repeaters in a file: { reps: [...], errors: [{ line, error }], mapped: ['out <- Frequency', ...] }
  function parse(text) {
    const list = items(text), errors = [], reps = [], keys = {};
    const all = new Set(); for (const x of list) for (const k of Object.keys(x.o)) all.add(k);
    for (const [f, names] of Object.entries(ALIASES)) {
      for (const n of names) { const k = [...all].find(a => norm(a) === n); if (k !== undefined) { keys[f] = k; break; } }
    }
    if (!keys.out) throw new Error('No frequency column found: the file needs one named Frequency, Output or Downlink.');
    const get = (o, f) => (keys[f] === undefined || o[keys[f]] === undefined || o[keys[f]] === null ? '' : String(o[keys[f]]).trim());
    for (const { line, o } of list) {
      const rx = hzOf(get(o, 'out'));
      if (!rx) { errors.push({ line, error: 'No output frequency.' }); continue; }
      const inp = hzOf(get(o, 'input')), tx = inp || rx + offsetOf(get(o, 'offset'));
      const modes = get(o, 'mode').toUpperCase().split(/[\s,;/|+]+/).filter(Boolean);
      const mode = !modes.length || modes.some(m => FM.has(m)) ? 5 : modes.includes('DMR') ? 9 : modes.includes('AM') ? 4 : NaN;
      let tone = get(o, 'tone'), dcs = get(o, 'dcs');
      if (/^D?[0-7]{3}[NI]?$/i.test(tone) && /^D/i.test(tone)) { dcs = dcs || tone; tone = ''; }   // a DCS code in the tone column
      const r = { line, call: get(o, 'call'), city: get(o, 'city'), rx_hz: rx, tx_hz: tx, mode, modeText: modes.join(' ') || 'FM',
        tx_tone: toneOf(tone), rx_tone: toneOf(get(o, 'tsq')), dcs: C.dcsOf(dcs.replace(/^D?(\d{3})$/i, '$1')),
        lat: parseFloat(get(o, 'lat')), lon: parseFloat(get(o, 'lon')), off: OFF_AIR.test(get(o, 'status')) };
      const cc = parseInt(get(o, 'cc'), 10); if (cc >= 0 && cc <= 15) r.cc = cc;
      if (!(Math.abs(r.lat) <= 90 && Math.abs(r.lon) <= 180)) { r.lat = NaN; r.lon = NaN; }
      reps.push(r);
    }
    return { reps, errors, mapped: Object.entries(keys).map(([f, k]) => f + ' <- ' + k) };
  }

  // the great-circle distance in km
  function km(lat1, lon1, lat2, lon2) {
    const rad = Math.PI / 180, a = Math.sin((lat2 - lat1) * rad / 2) ** 2
      + Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin((lon2 - lon1) * rad / 2) ** 2;
    return 2 * 6371 * Math.asin(Math.min(1, Math.sqrt(a)));
  }
  const ascii = s => String(s).normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/[^\x20-\x7e]/g, '');
  const name = (r, max) => ascii([r.call, r.city].filter(Boolean).join(' ')).slice(0, max).trim();
  // What an import would write, against the channels in the table (work), nearest first into the free slots.
  // opts: { lat, lon, km (0 for no distance filter), bands: ['2 m', '70 cm', ...] as channels.js band() names them,
  // nameMax }. -> { add: [{ chan, rep, km }], skipped: [{ rep, why }], far, band, off, full }
  function plan(reps, work, opts) {
    const o = Object.assign({ km: 0, bands: null, nameMax: 16 }, opts), out = { add: [], skipped: [], far: 0, band: 0, off: 0, full: 0 };
    const point = Number.isFinite(o.lat) && Number.isFinite(o.lon);
    if (o.km > 0 && !point) throw new Error('Give a point (latitude and longitude) to filter by distance.');
    const cand = [];
    for (const r of reps) {
      if (r.off) { out.off++; continue; }
      if (o.bands && !o.bands.includes(C.band(r.rx_hz))) { out.band++; continue; }
      const d = point && Number.isFinite(r.lat) ? km(o.lat, o.lon, r.lat, r.lon) : NaN;
      if (o.km > 0 && !(d <= o.km)) { out.far++; continue; }
      cand.push({ r, d });
    }
    cand.sort((a, b) => (Number.isFinite(a.d) ? a.d : 1e9) - (Number.isFinite(b.d) ? b.d : 1e9) || a.r.rx_hz - b.r.rx_hz);
    const free = work.filter(c => !C.inUse(c)).map(c => c.index).sort((a, b) => a - b);
    const have = work.filter(C.inUse).concat();
    for (const { r, d } of cand) {
      const why = Number.isNaN(r.mode) ? 'the mode ' + r.modeText + ' is not one this radio has'
        : Number.isNaN(r.tx_tone) || Number.isNaN(r.rx_tone) ? 'the tone is not in the radio\'s 55-tone table'
        : Number.isNaN(r.dcs) ? 'the DCS code is not one of the 104 standard codes' : '';
      if (why) { out.skipped.push({ rep: r, why }); continue; }
      const same = have.find(c => c.rx_hz === r.rx_hz && c.tx_hz === r.tx_hz && (c.mode || 0) === r.mode);
      if (same) { out.skipped.push({ rep: r, why: 'already in channel ' + same.index }); continue; }
      if (!free.length) { out.full++; continue; }
      const chan = { index: free.shift(), rx_hz: r.rx_hz, tx_hz: r.tx_hz, mode: r.mode, rx_tone: r.rx_tone, tx_tone: r.tx_tone,
        rx_dcs: r.dcs || 0, tx_dcs: r.dcs || 0, name: name(r, o.nameMax), flags: 0 };
      if (r.mode === 9 && r.cc !== undefined) chan.dmr_cc = r.cc;
      have.push(chan);
      out.add.push({ chan, rep: r, km: d });
    }
    return out;
  }

  const api = { ALIASES, parse, items, hzOf, offsetOf, toneOf, km, plan };
  root.OprotoRepeaters = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
