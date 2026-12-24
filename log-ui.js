/* The Log section: the logbook (log.js) kept in this browser, newest first; add and edit a QSO by hand, delete with a
 * confirm step on the page, ADIF export to a file and import with a summary first. FT8 and FT4 contacts are added by
 * themselves from the radio's FT8_TX pushes and the decodes (FT8_LIST). Nothing here sends the log anywhere. Hooks
 * into app.js's pmrViews beside ft8-ui.js. */
(function () {
  'use strict';
  const O = window.Oproto, L = window.OprotoLog;
  const $ = id => document.getElementById(id);
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const STATION_KEY = 'pmr171-log-station';
  const FORM = ['call', 'date', 'on', 'off', 'mhz', 'mode', 'sent', 'rcvd', 'grid', 'name', 'comment', 'scall', 'sgrid', 'myref', 'ref'];
  const ACT_KEY = 'pmr171-log-activation';   // the operator's own references for this activation, stamped on new QSOs
  let store = null, list = [], session = null, ft8mode = 1, editing = null, pending = null;
  const tracker = new L.Ft8Tracker();
  const say = t => { $('log-why').textContent = t; };
  const f = k => $('log-' + k);
  const station = () => { try { return JSON.parse(localStorage.getItem(STATION_KEY) || '{}'); } catch (e) { return {}; } };
  const act = () => { try { return localStorage.getItem(ACT_KEY) || ''; } catch (e) { return ''; } };
  const keepAct = t => { try { localStorage.setItem(ACT_KEY, t); } catch (e) { /* storage off */ } };
  const keepStation = (call, grid) => { try { localStorage.setItem(STATION_KEY, JSON.stringify({ call, grid })); } catch (e) { /* storage off */ } };

  // --- the list ---------------------------------------------------------------------------------------------
  function draw() {
    const body = $('log-table').tBodies[0];
    body.textContent = '';
    const rows = list.slice().sort((a, b) => b.on - a.on);
    for (const r of rows) {
      const tr = el('tr'), act = el('td', 'ans');
      const edit = el('button', '', 'Edit'), del = el('button', '', 'Delete');
      edit.onclick = () => openForm(r); del.onclick = () => askDelete(r);
      edit.title = 'Edit the QSO with ' + r.call; del.title = 'Delete the QSO with ' + r.call;
      act.append(edit, del);
      tr.append(el('td', 'utc', L.adifDate(r.on).replace(/(\d{4})(\d\d)(\d\d)/, '$1-$2-$3') + ' ' + L.adifTime(r.on).slice(0, 4)),
        el('td', '', r.call), el('td', '', r.band), el('td', 'hz', r.freq_hz ? (r.freq_hz / 1e6).toFixed(6) : ''),
        el('td', '', L.modeName(r)), el('td', '', r.rst_sent), el('td', '', r.rst_rcvd), el('td', '', r.grid), el('td', '', r.name), act);
      body.append(tr);
    }
    $('log-table').hidden = !rows.length;
    $('log-count').textContent = rows.length ? rows.length + ' QSO' + (rows.length === 1 ? '' : 's') + ' in this browser.' : 'No QSOs logged yet.';
    $('log-export').disabled = !rows.length;
    $('log-pota').disabled = !rows.some(r => r.my_pota_ref);
  }
  async function put(r) { await store.put(r); list = list.filter(x => x.id !== r.id).concat(r); draw(); }

  // --- the confirm step, on the page ---------------------------------------------------------------------
  function ask(text, lines, goLabel, go) {
    $('log-plan-text').textContent = text;
    const ul = $('log-plan-list'); ul.textContent = '';
    for (const t of lines) ul.append(el('li', '', t));
    $('log-plan-go').textContent = goLabel;
    pending = go; $('log-plan').hidden = false;
    $('log-plan-go').focus();
  }
  $('log-plan-go').addEventListener('click', async () => { const go = pending; pending = null; $('log-plan').hidden = true; if (go) await go(); });
  $('log-plan-cancel').addEventListener('click', () => { pending = null; $('log-plan').hidden = true; say('Nothing was changed.'); });
  const label = r => r.call + ', ' + L.adifDate(r.on) + ' ' + L.adifTime(r.on).slice(0, 4) + ' UTC, ' + (r.band || '') + ' ' + L.modeName(r);
  function askDelete(r) {
    ask('Delete this QSO from the log in this browser?', [label(r)], 'Delete', async () => {
      await store.del(r.id); list = list.filter(x => x.id !== r.id); draw(); say('Deleted ' + r.call + '.');
    });
  }

  // --- add and edit by hand -----------------------------------------------------------------------------
  const ymd = ms => new Date(ms).toISOString().slice(0, 10), hms = ms => new Date(ms).toISOString().slice(11, 19);
  // pre: fields from a spot (call, mhz, mode, ref) for a new QSO
  function openForm(r, pre) {
    editing = r || null;
    const st = station(), now = Date.now(), s = session && session.connected ? session.state : null;
    const v = r ? { call: r.call, date: ymd(r.on), on: hms(r.on), off: r.off !== r.on ? hms(r.off) : '', mhz: r.freq_hz ? (r.freq_hz / 1e6).toFixed(6) : '',
      mode: L.modeName(r), sent: r.rst_sent, rcvd: r.rst_rcvd, grid: r.grid, name: r.name, comment: r.comment, scall: r.station_call, sgrid: r.my_grid,
      myref: L.refText(r, true), ref: L.refText(r, false) }
      : { call: '', date: ymd(now), on: hms(now), off: '', mhz: s ? (s.rx_hz / 1e6).toFixed(6) : '', mode: s ? L.radioMode(O.MODES[s.mode]) : '',
        sent: '', rcvd: '', grid: '', name: '', comment: '', scall: st.call || '', sgrid: st.grid || '', myref: act(), ref: '' };
    if (!r && pre) Object.assign(v, pre);
    for (const k of FORM) f(k).value = v[k] || '';
    $('log-form-title').textContent = r ? 'Edit the QSO with ' + r.call : 'New QSO, times in UTC';
    $('log-form').hidden = false;
    f('call').focus();
  }
  const utc = (date, time) => { const t = Date.parse(date + 'T' + (time.length === 5 ? time + ':00' : time) + 'Z'); return Number.isFinite(t) ? t : 0; };
  function fromForm() {
    const v = {}; for (const k of FORM) v[k] = f(k).value.trim();
    const on = utc(v.date, v.on);
    if (!on) return { why: 'Type the date and the time on, in UTC.' };
    let off = v.off ? utc(v.date, v.off) : on;
    if (v.off && !off) return { why: 'Type the time off as HH:MM, in UTC, or leave it empty.' };
    if (off < on) off += 86400000;   // past midnight UTC
    const hz = v.mhz ? Math.round(parseFloat(v.mhz) * 1e6) : 0;
    if (v.mhz && !(hz > 0)) return { why: 'Type the frequency in MHz, such as 14.074.' };
    const m = L.modeOf(v.mode), refs = {};
    // references left as they were keep the record's own fields (an imported IOTA or a WWFF-only MY_SIG stays)
    for (const [k, mine] of [['myref', true], ['ref', false]]) {
      if (editing && v[k] === L.refText(editing, mine)) { for (const x of L.REF_KEYS) if (x.startsWith('my_') === mine) refs[x] = editing[x]; continue; }
      const got = L.refFields(v[k], mine);
      if (got.why) return { why: got.why };
      Object.assign(refs, got.fields);
    }
    const r = L.makeRecord({ id: editing ? editing.id : undefined, extra: editing ? editing.extra : {}, call: v.call, on, off, freq_hz: hz,
      band: hz ? '' : (editing ? editing.band : ''), mode: m.mode, submode: m.submode, rst_sent: v.sent, rst_rcvd: v.rcvd, grid: v.grid,
      name: v.name, comment: v.comment, station_call: v.scall, my_grid: v.sgrid, ...refs });
    if (hz && !r.band) return { why: (hz / 1e6) + ' MHz is outside the amateur bands ADIF names.' };
    const why = L.check(r);
    return why ? { why } : { r };
  }
  $('log-new').addEventListener('click', () => openForm(null));
  $('log-cancel').addEventListener('click', () => { $('log-form').hidden = true; editing = null; });
  $('log-form').addEventListener('submit', e => {
    e.preventDefault();
    const { r, why } = fromForm();
    if (why) { say(why); return; }
    const save = async () => {
      await put(r); keepStation(r.station_call, r.my_grid);
      $('log-form').hidden = true; say((editing ? 'Saved the changes to ' : 'Logged ') + r.call + '.'); editing = null;
    };
    const dup = L.dupOf(list, r);
    if (dup) ask('This looks like a QSO already in the log (same call, band and mode within 2 minutes):', [label(dup)], 'Save anyway', save);
    else save();
  });

  // --- ADIF ---------------------------------------------------------------------------------------------
  $('log-export').addEventListener('click', () => {
    const a = el('a');
    a.href = URL.createObjectURL(new Blob([L.exportAdif(list, Date.now())], { type: 'text/plain' }));
    a.download = 'log-' + ymd(Date.now()) + '.adi'; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
    say('Exported ' + list.length + ' QSOs as ADIF ' + L.ADIF_VER + '.');
  });
  $('log-import').addEventListener('change', async () => {
    const file = $('log-import').files[0];
    $('log-import').value = '';
    if (!file) return;
    const large = L.tooLarge(file.size);
    if (large) { say(large); return; }
    say('Reading ' + file.name + '...');
    await new Promise(r => setTimeout(r, 20));   // so the line shows before the read
    const plan = L.importPlan(await file.text(), list);
    say('');
    const lines = plan.refused.slice(0, 20).map(t => 'Refused: ' + t);
    if (plan.refused.length > 20) lines.push('and ' + (plan.refused.length - 20) + ' more refused.');
    const text = file.name + ': ' + plan.add.length + ' new, ' + plan.dup.length + ' already in the log (left out), ' + plan.refused.length + ' refused.';
    if (!plan.add.length) { say(text + ' Nothing to add.'); if (lines.length) ask(text, lines, 'Close', null); return; }
    ask(text, lines, 'Add ' + plan.add.length + ' QSO' + (plan.add.length === 1 ? '' : 's'), async () => {
      for (const r of plan.add) await store.put(r);
      list = list.concat(plan.add); draw(); say('Added ' + plan.add.length + ' QSOs from ' + file.name + '.');
    });
  });

  // --- activations: the operator's references, and POTA's files ---------------------------------------------
  function showAct() {
    const t = act();
    $('log-act').value = t;
    $('log-act-now').textContent = t ? 'New QSOs get your references: ' + t + '.' : 'No references set: new QSOs get none.';
  }
  $('log-act-set').addEventListener('click', () => {
    const t = $('log-act').value.trim().toUpperCase(), got = L.refFields(t, true);
    if (got.why) { say(got.why); return; }
    keepAct(L.refsOf(t).POTA.concat(L.refsOf(t).WWFF, L.refsOf(t).SOTA).join(' ')); showAct();
    say(t ? 'References set for new QSOs.' : 'References cleared.');
  });
  showAct();
  $('log-pota').addEventListener('click', () => {
    const parks = L.refsOf(act()).POTA, files = L.potaFiles(list, parks, Date.now());
    if (!files.length) { say('No QSOs carry ' + (parks.length ? 'the parks ' + parks.join(', ') : 'a park') + '.'); return; }
    const lines = files.map(x => x.name + ': ' + x.count + ' QSO' + (x.count === 1 ? '' : 's') + ' on ' + x.day.replace(/(\d{4})(\d\d)(\d\d)/, '$1-$2-$3') + ' UTC'
      + (x.short ? ', fewer than ' + L.POTA_MIN + ': not a valid activation for that day' : '') + (x.call ? '' : ', no station call: POTA needs one'));
    ask('POTA files, one per park and UTC day' + (parks.length ? ', for ' + parks.join(', ') : '') + ':', lines, 'Save ' + files.length + ' file' + (files.length === 1 ? '' : 's'), async () => {
      for (const x of files) {
        const a = el('a');
        a.href = URL.createObjectURL(new Blob([x.text], { type: 'text/plain' }));
        a.download = x.name; a.click();
        setTimeout(() => URL.revokeObjectURL(a.href), 1000);
      }
      say('Saved ' + files.length + ' POTA file' + (files.length === 1 ? '' : 's') + '.');
    });
  });
  // a QSO from a spot: one press fills the call, frequency, mode and the other station's reference
  function fromSpot(s) {
    openForm(null, { call: s.call, mhz: s.hz ? (s.hz / 1e6).toFixed(6) : '', mode: s.mode || '', ref: s.ref || '' });
  }

  // for the contest panel (contest-ui.js) and the spots list: the list, saving a record, the confirm step, the status
  // line and a QSO from a spot
  window.pmrLog = { list: () => list, put, ask, say, fromSpot };

  // --- the store and the radio --------------------------------------------------------------------------
  L.openStore(window.indexedDB).then(async s => {
    store = s;
    try { list = await s.all(); } catch (e) { say('The log could not be read: ' + e.message); }
    $('log-warn').textContent = s.warning; $('log-warn').hidden = !s.warning;
    $('log-new').disabled = false; $('log-import').disabled = false;
    draw();
  });
  async function autoLog(r) {
    if (!r || !store) return;
    const got = L.refFields(act(), true);
    if (got.fields) r = L.makeRecord(Object.assign({}, r, got.fields));
    await put(r);
    say('Logged ' + r.call + ' on ' + L.modeName(r) + ' by itself, from the radio’s send.');
  }
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s;
      s.on('ft8state', st => { if (st.mode) ft8mode = st.mode; })
        .on('ft8list', l => { for (const x of l.lines || []) tracker.heard(x.text, Date.now()); })
        .on('ft8tx', t => { if (session === s) autoLog(tracker.sent(t, { dial_hz: s.state ? s.state.rx_hz : 0, mode: ft8mode }, Date.now())); });
    },
    closed() { if (views.closed) views.closed(); session = null; },
  });
})();
