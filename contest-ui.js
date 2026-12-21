/* The contest panel on the Log page (contest.js): the contest's shape and the operator's own exchange, a quick entry
 * line with the dupe check shown as the call is typed, the exchange sent by the radio's CW keyer (app.js's send
 * queue) or shown to read out on voice, and the Cabrillo export with the header the operator fills in. Contest QSOs
 * go in the logbook through log-ui.js (window.pmrLog). The contest is kept in this browser's local storage. */
(function () {
  'use strict';
  const O = window.Oproto, L = window.OprotoLog, C = window.OprotoContest;
  const $ = id => document.getElementById(id);
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const KEY = 'pmr171-contest';
  const HEAD = [['CALLSIGN', 'Call'], ['CATEGORY-OPERATOR', 'Operator (SINGLE-OP, MULTI-OP, CHECKLOG)'], ['CATEGORY-BAND', 'Band (ALL, 20M ...)'],
    ['CATEGORY-MODE', 'Mode (CW, SSB, MIXED ...)'], ['CATEGORY-POWER', 'Power (HIGH, LOW, QRP)'], ['CATEGORY-ASSISTED', 'Assisted (ASSISTED, NON-ASSISTED)'],
    ['CATEGORY-TRANSMITTER', 'Transmitter (ONE ...)'], ['CATEGORY-STATION', 'Station (FIXED, PORTABLE ...)'], ['LOCATION', 'Location'],
    ['GRID-LOCATOR', 'Grid'], ['CLAIMED-SCORE', 'Claimed score'], ['CLUB', 'Club'], ['NAME', 'Name'], ['EMAIL', 'Email'],
    ['OPERATORS', 'Operators'], ['ADDRESS', 'Address (one line each)'], ['SOAPBOX', 'Soapbox (one line each)']];
  const MULTI = new Set(['ADDRESS', 'SOAPBOX']);
  const log = () => window.pmrLog;
  const say = t => { if (log()) log().say(t); };
  let saved = load(), contest = C.makeContest(saved.contest || C.preset('serial')), session = null;

  function load() { try { return JSON.parse(localStorage.getItem(KEY) || '{}'); } catch (e) { return {}; } }
  function keep() { try { localStorage.setItem(KEY, JSON.stringify({ contest, header: saved.header || {} })); } catch (e) { /* storage off */ } }

  // --- the setup --------------------------------------------------------------------------------------------
  for (const p of C.PRESETS) $('ct-preset').append(new Option(p.label, p.id));
  for (const [k, t] of Object.entries(C.DUPES)) $('ct-dupes').append(new Option(t, k));
  function drawSetup() {
    $('ct-name').value = contest.name; $('ct-dupes').value = contest.dupes;
    const box = $('ct-fields'); box.textContent = '';
    for (const [f, label] of C.FIELDS) {
      const on = contest.fields.includes(f), lab = el('label'), cb = el('input');
      cb.type = 'checkbox'; cb.checked = on; cb.dataset.field = f;
      lab.append(cb, ' ' + label);
      if (on && f !== 'serial' && f !== 'rst') {
        const mine = el('input'); mine.size = 6; mine.value = contest.my[f] || ''; mine.dataset.my = f;
        mine.setAttribute('aria-label', 'My ' + label.toLowerCase()); lab.append(' ', mine);
      }
      box.append(lab);
    }
    $('ct-now').textContent = contest.start ? 'Running since ' + new Date(contest.start).toISOString().slice(0, 16).replace('T', ' ') + ' UTC.' : 'Not started.';
    $('ct-entry').hidden = !contest.start; $('ct-export').disabled = !contest.start;
    drawEntry();
  }
  function fromSetup() {
    const fields = C.FIELDS.map(x => x[0]).filter(f => { const cb = $('ct-fields').querySelector('[data-field="' + f + '"]'); return cb && cb.checked; });
    const my = Object.assign({}, contest.my);
    for (const i of $('ct-fields').querySelectorAll('[data-my]')) my[i.dataset.my] = i.value;
    contest = C.makeContest({ name: $('ct-name').value, fields, my, dupes: $('ct-dupes').value, start: contest.start, rst: contest.rst });
    keep();
  }
  $('ct-preset').addEventListener('change', () => {
    const p = C.preset($('ct-preset').value);
    contest = C.makeContest(Object.assign(p, { name: p.name || contest.name, start: contest.start })); keep(); drawSetup();
  });
  $('ct-fields').addEventListener('change', () => { fromSetup(); drawSetup(); });
  $('ct-name').addEventListener('change', () => { fromSetup(); drawSetup(); });
  $('ct-dupes').addEventListener('change', () => { fromSetup(); drawEntry(); });
  $('ct-start').addEventListener('click', () => {
    fromSetup();
    if (!contest.name) { say('Name the contest first, as its rules give the Cabrillo name (CQ-WPX-CW, ARRL-FD ...).'); return; }
    const go = () => { contest.start = Date.now(); keep(); drawSetup(); say('Contest ' + contest.name + ' started: serials count from 001.'); $('ct-call').focus(); };
    if (contest.start && log()) log().ask('Start ' + contest.name + ' again? Serials count from 001 and the dupe check starts empty; the QSOs logged so far stay in the log.', [], 'Start again', go);
    else go();
  });

  // --- the entry line --------------------------------------------------------------------------------------
  function radio() {
    const s = session && session.connected ? session.state : null;
    if (!s) return;
    $('ct-mhz').value = (s.rx_hz / 1e6).toFixed(6);
    const m = L.radioMode(O.MODES[s.mode]); if (m) $('ct-mode').value = m;
  }
  function where() {
    const hz = Math.round(parseFloat($('ct-mhz').value) * 1e6) || 0, m = L.modeOf($('ct-mode').value);
    return { hz, band: hz ? L.bandOf(hz) : '', mode: m.mode, submode: m.submode };
  }
  function drawEntry() {
    const rc = $('ct-rcvd'), old = {};
    for (const i of rc.querySelectorAll('input')) old[i.dataset.field] = i.value;
    rc.textContent = '';
    for (const f of contest.fields) {
      const lab = el('label', '', C.LABEL[f] + ' received '), i = el('input');
      i.size = f === 'free' || f === 'section' ? 6 : 4; i.dataset.field = f; i.value = old[f] || ''; i.autocomplete = 'off';
      if (f === 'rst') i.placeholder = 'usual'; lab.append(i); rc.append(lab);
    }
    check();
  }
  function check() {
    if (!contest.start || !log()) return;
    const w = where(), list = log().list(), n = C.nextSerial(contest, list), call = $('ct-call').value.trim();
    $('ct-exch').textContent = 'Send: ' + C.exchangeText(contest, w.mode, n);
    const d = call && w.band ? C.dupeOf(contest, list, call, w.band, w.mode) : null;
    $('ct-dupe').textContent = !call ? '' : !w.band ? 'Type the frequency to check for a dupe.'
      : d ? 'Dupe: ' + d.call + ' worked at ' + L.adifTime(d.on).slice(0, 4) + ' UTC on ' + d.band + ' ' + C.cabMode(d.mode) + '.' : 'New: not worked yet.';
    $('ct-dupe').className = d ? 'notice' : '';
  }
  $('ct-call').addEventListener('input', () => { if (!$('ct-mhz').value) radio(); check(); });
  $('ct-mhz').addEventListener('input', check); $('ct-mode').addEventListener('input', check);
  $('ct-radio').addEventListener('click', () => { radio(); check(); });
  $('ct-send').addEventListener('click', () => {
    const w = where(), text = C.exchangeText(contest, w.mode, C.nextSerial(contest, log() ? log().list() : []));
    if (C.cabMode(w.mode) !== 'CW') { $('ct-exch').textContent = 'Say: ' + text; return; }
    const ok = window.pmrCwQueue ? window.pmrCwQueue(text) : false;
    say(ok ? 'The radio’s keyer is sending ' + text + '.' : 'The exchange was not sent: connect, and ask for control (the CW page says why).');
  });
  $('ct-entry').addEventListener('submit', e => {
    e.preventDefault();
    if (!log()) return;
    const w = where(), list = log().list(), rcvd = {};
    for (const i of $('ct-rcvd').querySelectorAll('input')) rcvd[i.dataset.field] = i.value;
    if (!w.band) { say('Type the frequency in MHz, inside an amateur band.'); return; }
    if (!w.mode) { say('Type the mode.'); return; }
    const why = C.checkReceived(contest, rcvd);
    if (why) { say(why); return; }
    const st = (saved.header && saved.header.CALLSIGN) || '', now = Date.now();
    const r = C.makeQso(contest, { call: $('ct-call').value, on: now, freq_hz: w.hz, mode: w.mode, submode: w.submode, station_call: st }, rcvd,
      C.nextSerial(contest, list));
    const bad = L.check(r);
    if (bad) { say(bad); return; }
    const save = async () => {
      await log().put(r);
      $('ct-call').value = ''; for (const i of $('ct-rcvd').querySelectorAll('input')) i.value = '';
      say('Logged ' + r.call + ', serial ' + (r.extra.STX || '-') + ' sent.'); check(); $('ct-call').focus();
    };
    const d = C.dupeOf(contest, list, r.call, r.band, r.mode);
    if (d) log().ask('This is a dupe under the contest’s rule (' + C.DUPES[contest.dupes] + '):', [d.call + ' at ' + L.adifTime(d.on).slice(0, 4) + ' UTC on ' + d.band], 'Log anyway', save);
    else save();
  });

  // --- Cabrillo --------------------------------------------------------------------------------------------
  const hb = $('ct-head');
  for (const [tag, label] of HEAD) {
    const lab = el('label', '', label + ' '), i = el(MULTI.has(tag) ? 'textarea' : 'input');
    i.dataset.tag = tag; i.value = (saved.header || {})[tag] || ''; if (!MULTI.has(tag)) i.size = 14; else i.rows = 2;
    lab.append(i); hb.append(lab);
  }
  hb.addEventListener('change', () => {
    saved.header = {}; for (const i of hb.querySelectorAll('[data-tag]')) saved.header[i.dataset.tag] = i.value; keep();
  });
  $('ct-export').addEventListener('click', () => {
    if (!log()) return;
    const list = log().list(), n = C.records(contest, list).length, h = saved.header || {};
    if (!h.CALLSIGN) { say('Fill in your call in the Cabrillo header first.'); return; }
    const a = el('a');
    a.href = URL.createObjectURL(new Blob([C.exportCabrillo(contest, list, h)], { type: 'text/plain' }));
    a.download = (contest.name + '-' + h.CALLSIGN).replace(/[^A-Za-z0-9-]+/g, '_') + '.log'; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
    say('Exported ' + n + ' contest QSOs as Cabrillo 3.0.');
  });

  drawSetup();
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) { if (views.connected) views.connected(s); session = s; },
    closed() { if (views.closed) views.closed(); session = null; },
  });
})();
