/* "Save a report for the developers" on the Connection page: the radio's own record of its last start and fault, its
 * last key-up and its settings store (DIAG_GET sections 0 to 2, docs/protocol.md), as a file the user sends themselves.
 * Only the words named here go in it. Left out on purpose: the words that come from the unit's own calibration (the
 * drive outputs, the power factor, the meter's trim and its raw readings), the exact transmit frequency (whole MHz
 * instead) and any word this page has no name for. */
'use strict';
(function (root) {
  const node = typeof module !== 'undefined' && module.exports;
  const O = node ? require('./oproto.js') : root.Oproto;
  const { T } = O;
  const OFF = 'Connect the radio first.';
  const OLD = 'This radio\'s firmware is older than the reports: update it first.';
  const START = ['reset_cause', 'uptime_ms', 'faulted_starts', 'fault_mark', 'fault_pc', 'fault_lr', 'fault_cfsr', 'fault_hfsr',
    'fault_bfar', 'fault_ipsr'];
  const COUNTERS = 23, DIAG_MAGIC = 0x44494147, KEYUP_MAGIC = 0x54584C34;
  // null: left out, as above
  const KEYUP = ['magic', 'keyups', null, 'keyed_ms', 'fwd_mw', 'rev_mw', 'swr_x100', 'step', null, null, null, 'flags', 'temp_kp',
    'temp_un', null, null, null, null, 'info', null, 'supply', 'supply_lo'];
  const STORE = ['init', 'last_save', 'error', 'error_bits', 'pages', 'slots', 'ecc', 'autosaves', 'autosaves_failed', 'autosaves_skipped'];
  const NUMBERS = new Set(['uptime_ms', 'faulted_starts', 'keyups', 'keyed_ms', 'fwd_mw', 'rev_mw', 'swr_x100', 'step', 'ecc', 'autosaves',
    'autosaves_failed', 'autosaves_skipped']);

  const hex = v => '0x' + (v >>> 0).toString(16).padStart(8, '0');
  function words(data) {
    const d = new DataView(data.buffer, data.byteOffset, data.byteLength), out = [];
    for (let i = 0; i + 4 <= data.byteLength; i += 4) out.push(d.getUint32(i, true));
    return out;
  }
  function named(names, w) {
    const out = {};
    names.forEach((n, i) => { if (n && i < w.length) out[n] = NUMBERS.has(n) ? w[i] : hex(w[i]); });
    return out;
  }
  // Why there is no report to save, or ''
  function why(s) { return !s || !s.connected ? OFF : !s.has2(O.Cap2.DIAG) ? OLD : ''; }

  async function collect(s, now) {
    const no = why(s);
    if (no) throw new Error(no);
    const w = [];
    for (const section of [0, 1, 2]) w.push(words((await s.request(T.DIAG_GET, { section, arg: 0 }, [T.DIAG])).data));
    const at = now.toISOString();
    const r = { report: 'OpenPMR radio report, version 1', made: at.slice(0, 19) + 'Z', firmware: s.radio.release || '',
      protocol: s.radio.major + '.' + s.radio.minor, model: s.radio.model, variant: s.radio.variant, start: named(START, w[0]) };
    const more = w[0].slice(START.length, START.length + COUNTERS);
    r.counters = more[0] === DIAG_MAGIC ? more.map(hex) : [];
    r.last_keyup = w[1][0] === KEYUP_MAGIC ? named(KEYUP, w[1]) : { magic: hex(w[1][0] || 0) };
    if (w[1][0] === KEYUP_MAGIC) r.last_keyup.tx_mhz = Math.floor(w[1][2] / 1e6);
    r.settings_store = named(STORE, w[2]);
    return { name: 'openpmr-report-' + at.slice(0, 10).replace(/-/g, '') + '-' + at.slice(11, 19).replace(/:/g, '') + '.json',
      text: JSON.stringify(r, null, 1) + '\n' };
  }

  const api = { collect, why, OFF, OLD };
  if (node) { module.exports = api; return; }
  root.DevReport = api;

  const $ = id => document.getElementById(id);
  let s = null;
  $('report-save').onclick = async () => {
    const say = t => { $('report-say').textContent = t; };
    try {
      const r = await collect(s, new Date());
      const a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob([r.text], { type: 'application/json' })); a.download = r.name; a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 1000);
      say('Saved as ' + r.name + '. Nothing was sent: attach it to your report yourself.');
    } catch (e) { say(e.message); }
  };
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(x) { s = x; $('report-say').textContent = ''; return views.connected && views.connected(x); },
    closed() { s = null; if (views.closed) views.closed(); },
  });
})(typeof window !== 'undefined' ? window : this);
