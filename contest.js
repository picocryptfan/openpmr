/* Contests in the logbook: the exchange's fields and presets, serial numbers counted per contest, the dupe rule, the
 * exchange as text (for the radio's CW keyer, or to read out on voice), and the Cabrillo 3.0 export, written from
 * the published Cabrillo specification. A contest QSO is an ordinary log record (log.js) whose ADIF fields carry
 * the contest: CONTEST_ID, STX and SRX (the serials), STX_STRING and SRX_STRING (the rest of the exchange). The log
 * store's format is unchanged. No outside code. */
(function (root) {
  'use strict';
  const L = root.OprotoLog || (typeof require !== 'undefined' ? require('./log.js') : null);
  // the exchange's fields, in the order a custom contest sends them
  const FIELDS = [['rst', 'RST'], ['serial', 'Serial'], ['zone', 'Zone'], ['state', 'State or province'], ['free', 'Exchange'],
    ['section', 'Section']];
  const LABEL = Object.fromEntries(FIELDS);
  // a few common shapes; the operator names the contest (its Cabrillo CONTEST: name) and can change the fields
  const PRESETS = [
    { id: 'serial', label: 'RST and serial (CQ WPX and many others)', name: 'CQ-WPX-CW', fields: ['rst', 'serial'], dupes: 'band-mode' },
    { id: 'zone', label: 'RST and CQ zone (CQ WW)', name: 'CQ-WW-CW', fields: ['rst', 'zone'], dupes: 'band-mode' },
    { id: 'state', label: 'RST and state or province (QSO parties)', name: '', fields: ['rst', 'state'], dupes: 'band-mode' },
    { id: 'fd', label: 'Class and section (Field Day)', name: 'ARRL-FD', fields: ['free', 'section'], dupes: 'band-mode' },
    { id: 'custom', label: 'My own fields', name: '', fields: ['rst'], dupes: 'band-mode' }];
  const DUPES = { 'band-mode': 'once per band and mode', band: 'once per band', once: 'once in the contest' };
  // Cabrillo's header tags, in the order they are written; the operator fills them in
  const HEADER = ['CALLSIGN', 'CONTEST', 'LOCATION', 'CATEGORY-OPERATOR', 'CATEGORY-ASSISTED', 'CATEGORY-BAND', 'CATEGORY-MODE',
    'CATEGORY-POWER', 'CATEGORY-STATION', 'CATEGORY-TRANSMITTER', 'CLAIMED-SCORE', 'CLUB', 'GRID-LOCATOR', 'NAME', 'ADDRESS',
    'EMAIL', 'OPERATORS', 'SOAPBOX'];
  const MULTI = new Set(['ADDRESS', 'SOAPBOX']);   // tags written once per line typed
  const PROGRAM = 'pmr171-web';
  // Cabrillo's band designators at 50 MHz and up; below 30 MHz the frequency goes in kHz
  const VHF = { '6m': '50', '4m': '70', '2m': '144', '1.25m': '222', '70cm': '432', '33cm': '902', '23cm': '1.2G' };

  const word = v => String(v === undefined || v === null ? '' : v).replace(/\s+/g, '').toUpperCase();
  // the contest as the page keeps it: { name, fields, my: { field: value }, dupes, start (ms), rst }
  function makeContest(c) {
    c = c || {};
    const known = new Set(FIELDS.map(f => f[0]));
    const fields = (Array.isArray(c.fields) ? c.fields : ['rst']).filter((f, i, a) => known.has(f) && a.indexOf(f) === i);
    const my = {}; for (const f of fields) if (f !== 'serial' && f !== 'rst') my[f] = word(c.my && c.my[f]);
    return { name: word(c.name), fields, my, dupes: DUPES[c.dupes] ? c.dupes : 'band-mode', start: +c.start || 0, rst: word(c.rst) };
  }
  const preset = id => makeContest(PRESETS.find(p => p.id === id) || PRESETS[PRESETS.length - 1]);

  // the Cabrillo mode of a log mode: CW, PH (voice), FM, RY (RTTY) or DG (the other data modes)
  function cabMode(mode) {
    const m = String(mode || '').toUpperCase();
    if (m === 'CW') return 'CW';
    if (m === 'SSB' || m === 'AM' || m === 'USB' || m === 'LSB') return 'PH';
    if (m === 'FM') return 'FM';
    if (m === 'RTTY') return 'RY';
    return 'DG';
  }
  const defaultRst = (c, mode) => c.rst || (cabMode(mode) === 'PH' || cabMode(mode) === 'FM' ? '59' : '599');

  const inContest = (c, r) => !!r.extra && r.extra.CONTEST_ID === c.name && r.on >= c.start;
  const records = (c, list) => list.filter(r => inContest(c, r));
  // the next serial: one past the highest sent in this contest, so a deleted QSO's number is not reused
  function nextSerial(c, list) {
    let n = 0;
    for (const r of records(c, list)) { const s = parseInt(r.extra.STX, 10); if (s > n) n = s; }
    return n + 1;
  }
  // the contest QSO this one would duplicate under the contest's rule, or null; band as ADIF names it, mode a log mode
  function dupeOf(c, list, call, band, mode, id) {
    const k = word(call), m = cabMode(mode);
    if (!k) return null;
    return records(c, list).find(r => r.id !== id && r.call === k
      && (c.dupes === 'once' || (r.band === band && (c.dupes === 'band' || cabMode(r.mode) === m)))) || null;
  }

  // the values sent, by field: the RST, the serial (three digits at least) and the operator's own fixed values
  function sent(c, mode, serial) {
    const v = {};
    for (const f of c.fields) v[f] = f === 'rst' ? defaultRst(c, mode) : f === 'serial' ? String(serial).padStart(3, '0') : c.my[f] || '';
    return v;
  }
  // the exchange as sent: "599 014"
  const exchangeText = (c, mode, serial) => c.fields.map(f => sent(c, mode, serial)[f]).join(' ');
  // the received values that are missing or wrong, as text, or ''; an empty RST is taken as the usual one
  function checkReceived(c, rcvd) {
    const bad = [];
    for (const f of c.fields) {
      const v = word(rcvd[f]);
      if (f === 'rst') { if (v && !/^[1-5][1-9][1-9]?$/.test(v)) bad.push('the RST "' + v + '"'); continue; }
      if (!v) bad.push('the ' + LABEL[f].toLowerCase());
      else if (f === 'serial' && !/^\d{1,5}$/.test(v)) bad.push('the serial "' + v + '"');
      else if (f === 'zone' && !(/^\d{1,2}$/.test(v) && +v >= 1 && +v <= 90)) bad.push('the zone "' + v + '"');
    }
    return bad.length ? 'Check ' + bad.join(', ') + '.' : '';
  }
  // A contest QSO: base holds the log record's fields (call, on, freq_hz or band, mode, submode ...), rcvd the
  // received values by field. RSTs go in the record's own RST fields; the rest in the ADIF contest fields.
  function makeQso(c, base, rcvd, serial) {
    const s = sent(c, base.mode, serial), extra = Object.assign({}, base.extra, { CONTEST_ID: c.name });
    const rest = c.fields.filter(f => f !== 'rst');
    if (c.fields.includes('serial')) { extra.STX = String(serial); extra.SRX = String(parseInt(word(rcvd.serial), 10) || ''); }
    const sx = rest.map(f => f === 'serial' ? String(serial) : s[f]), rx = rest.map(f => f === 'serial' ? extra.SRX : word(rcvd[f]));
    if (rest.length) { extra.STX_STRING = sx.join(' '); extra.SRX_STRING = rx.join(' '); }
    const has = c.fields.includes('rst');
    return L.makeRecord(Object.assign({}, base, { extra, rst_sent: has ? s.rst : base.rst_sent,
      rst_rcvd: has ? (word(rcvd.rst) || defaultRst(c, base.mode)) : base.rst_rcvd }));
  }

  // --- Cabrillo 3.0 ---------------------------------------------------------------------------------------
  function cabFreq(r) {
    if (r.freq_hz && r.freq_hz < 30e6) return String(Math.round(r.freq_hz / 1000));
    if (VHF[r.band]) return VHF[r.band];
    const b = L.BANDS.find(x => x[0] === r.band);
    return b ? String(Math.round(b[1] * 1000)) : '';
  }
  const p2 = n => String(n).padStart(2, '0');
  function qsoLine(c, r, mycall) {
    const d = new Date(r.on), has = c.fields.includes('rst');
    const sx = (r.extra.STX_STRING || '').split(' ').filter(Boolean), rx = (r.extra.SRX_STRING || '').split(' ').filter(Boolean);
    const s = (has ? [r.rst_sent] : []).concat(sx), x = (has ? [r.rst_rcvd] : []).concat(rx);
    const exch = a => a.map(v => (v || '-').padEnd(6)).join(' ');
    return ['QSO:', cabFreq(r).padStart(5), cabMode(r.mode), d.getUTCFullYear() + '-' + p2(d.getUTCMonth() + 1) + '-' + p2(d.getUTCDate()),
      p2(d.getUTCHours()) + p2(d.getUTCMinutes()), word(r.station_call || mycall).padEnd(13), exch(s), word(r.call).padEnd(13), exch(x)]
      .join(' ').trimEnd();
  }
  // the whole file: the header the operator filled in (by tag), then the contest's QSOs in time order
  function exportCabrillo(c, list, header) {
    const h = Object.assign({}, header, { CONTEST: (header && header.CONTEST) || c.name });
    const out = ['START-OF-LOG: 3.0'];
    for (const tag of HEADER) {
      const v = String(h[tag] || '').trim();
      if (!v) continue;
      if (MULTI.has(tag)) for (const line of v.split(/\r?\n/).map(s => s.trim()).filter(Boolean)) out.push(tag + ': ' + line);
      else out.push(tag + ': ' + (tag === 'CALLSIGN' || tag === 'CONTEST' ? word(v) : v.replace(/\s+/g, ' ')));
    }
    out.push('CREATED-BY: ' + PROGRAM);
    for (const r of records(c, list).sort((a, b) => a.on - b.on)) out.push(qsoLine(c, r, h.CALLSIGN));
    out.push('END-OF-LOG:');
    return out.join('\r\n') + '\r\n';
  }

  const api = { FIELDS, LABEL, PRESETS, DUPES, HEADER, makeContest, preset, cabMode, inContest, records, nextSerial, dupeOf, sent,
    exchangeText, checkReceived, makeQso, cabFreq, qsoLine, exportCabrillo };
  root.OprotoContest = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
