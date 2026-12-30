/* The JS8 dashboard (docs/app-dashboard.md § 4, docs/design/app-dashboard/js8.html, after our JS8-Tactical design
 * docs/design/js8-tactical.md): a radio line (frequency, mode, signal or Power and SWR while sending, band, speed, the
 * slot timer, AUTO while automatic replies are on), Heard (call, SNR, grid, last heard, status colour with its word),
 * Traffic with tabs (all, each @group, each #tag, band activity, the radio's inbox), incomplete messages marked with
 * Ask again (AGN?), Send (To, Send as per group, the message, Heartbeat, CQ, SNR?, Check-in, SITREP, Position, Auto
 * replies) and an audio waterfall from 0 to 3000 Hz cut from the radio's spectrum. Forms, watches and the map join
 * later as Traffic tabs. The protocol is js8.js's: JS8_CTL, JS8_LIST, JS8_MSG, JS8_TABLE, JS8_SEND and JS8_TX; asking
 * for a table needs no control and starts the pushes, so a listen-only link sees the decodes too. Stop is one click,
 * sent at once, never waiting on anything. Hooks into app.js's pmrViews beside ft8-ui.js. */
(function () {
  const O = window.Oproto, J = window.OprotoJs8, F = window.OprotoFt8;
  const $ = id => document.getElementById(id);
  const frames = new J.Frames(), msgs = new J.Messages(), tables = new J.Tables(), joins = new J.Joiner();
  const WF_HZ = 3000, KEEP_HEARD = 100;
  // JS8 dial frequencies (kHz) by band: the firmware's dial table (firmware/uimodes/uimodes.c, JS8Call's FrequencyList.cpp)
  const BANDS = [['160 m', 1842], ['80 m', 3578], ['40 m', 7078], ['30 m', 10130], ['20 m', 14078], ['17 m', 18104],
    ['15 m', 21078], ['12 m', 24922], ['10 m', 28078], ['6 m', 50318], ['2 m', 144178]];
  // Status by the S: key of #CHECKIN and #SITREP, the latest per sender deciding (docs/js8-formats.md, JS8-Tactical's
  // DigestBuilder.kt l.118-127): EMERG or RED red, NEED or AMBER amber, GOOD or GREEN green
  const LEVELS = [['red', /^(EMERG|RED)/], ['amber', /^(NEED|AMBER)/], ['green', /^(GOOD|GREEN)/]];
  const FAMILIES = { tactical: 'JS8-Tactical', commstat: 'CommStat', spotter: 'JS8Spotter' };
  let session = null, state = null, meters = null, tx = null, ctl = null, clockOff = 0, myCall = '', myGrid = '';
  let autoKnown = null; // does the radio report its automatic replies (JS8_TX flags bits 1-7)? null: not known yet
  let tab = 'all', heard = {}, sendAs = {}, ticks = 0;
  try { sendAs = JSON.parse((window.localStorage && window.localStorage.getItem('pmr.js8.sendAs')) || '{}') || {}; } catch (e) { sendAs = {}; }
  const control = () => !!(session && session.connected && session.access === O.Access.CONTROL);
  const canSend = () => !!(session && session.connected && session.has(O.Cap.JS8_TX));
  const say = t => { $('js8-why').textContent = t; };
  const sayTx = t => { $('js8-tx').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const up = id => ($(id).value || '').trim().toUpperCase();
  const mhz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3); };
  const snrText = n => (n > 0 ? '+' : '') + n;
  // a station heard on another speed than the one set (the radio's All JS8 speeds): what is sent goes out on the one set
  const other = sub => !!(ctl && ctl.mode) && sub !== undefined && sub !== ctl.mode - 1;
  const speedNote = sub => (other(sub) ? ' Heard on ' + O.JS8_SUBS[sub] + ': it goes out on ' + O.JS8_MODES[ctl.mode] + '.' : '');
  const isGrid = g => /^[A-R]{2}[0-9]{2}([A-X]{2})?$/.test(g || '');

  // --- the radio line and the slot timer ---------------------------------------------------------------
  const sending = () => !!(tx && tx.run === 3);
  const drawLine = window.PmrLists && window.PmrLists.whenSeen ? window.PmrLists.whenSeen($('js8-meter'), lineNow) : lineNow;
  function lineNow() {
    const st = state || (session && session.state) || null;
    $('js8-f').textContent = st ? mhz(st.rx_hz) : '-';
    $('js8-rmode').textContent = st ? (O.MODES[st.mode] || 'mode ' + st.mode) + (ctl && ctl.mode ? ', JS8 ' + O.JS8_MODES[ctl.mode] : '') : '';
    const m = $('js8-meter');
    m.textContent = '';
    if (sending()) m.append('Power ', el('b', '', meters ? (meters.fwd_dw / 10).toFixed(1) + ' W' : '-'), ' SWR ', el('b', '', meters && meters.swr_x100 ? (meters.swr_x100 / 100).toFixed(1) : '-'));
    else m.append('Signal ', el('b', '', meters ? Math.round(meters.signal_dbm_x10 / 10) + ' dBm' : '-'));
    $('js8-rline').classList.toggle('sending', sending());
    const band = $('js8-band'), khz = st ? st.rx_hz / 1000 : 0;
    if (!band.dataset.list) {
      band.textContent = ''; band.dataset.list = '1';
      const other = el('option', '', 'Other'); other.value = ''; band.append(other);
      BANDS.forEach(b => { const o = el('option', '', b[0] + ', ' + (b[1] / 1000).toFixed(3)); o.value = String(b[1] * 1000); band.append(o); });
    }
    const hit = BANDS.find(b => Math.abs(b[1] - khz) < 0.5);
    band.value = hit ? String(hit[1] * 1000) : '';
  }
  const radioMs = () => ((F.dayMs(Date.now()) + clockOff + (ctl ? ctl.offset_ms : 0)) % 86400000 + 86400000) % 86400000;
  function tick() {
    const p = $('js8-slot-p'), bar = $('js8-slot-bar'), sec = $('js8-slot-s');
    $('js8-slot').classList.toggle('tx', sending());
    loadWords();
    if (++ticks % 60 === 0) drawHeard();   // the ages, every 15 s
    if (!ctl || !ctl.mode) { if (p.textContent !== 'Not decoding') { p.textContent = 'Not decoding'; bar.style.width = '0%'; sec.textContent = ''; } return; }
    const ms = J.SLOT_MS[ctl.mode - 1], now = radioMs(), into = now % ms;
    p.textContent = O.JS8_MODES[ctl.mode];
    bar.style.width = Math.round(into * 100 / ms) + '%';
    sec.textContent = String(Math.floor(into / 1000)).padStart(2, '0') + ' of ' + ms / 1000 + ' s' + (sending() ? ', sending' : tx && tx.run ? ', waiting to send' : ', listening');
  }

  // --- Heard -------------------------------------------------------------------------------------------
  function level(text) {
    const m = /#(CHECKIN|SITREP)\b[^#]*?\bS:([A-Z]+)/.exec((text || '').toUpperCase());
    if (!m) return null;
    const l = LEVELS.find(([, re]) => re.test(m[2]));
    return l ? l[0] : null;
  }
  function hear(call, h) {
    if (!call || call[0] === '@') return;
    const old = heard[call];
    if (old && old.at > h.at) { if (!old.grid && h.grid) old.grid = h.grid; return; }
    heard[call] = Object.assign({ call, status: null }, old || {}, h, { grid: h.grid || (old && old.grid) || '', status: h.status || (old && old.status) || null });
    const calls = Object.keys(heard);
    if (calls.length > KEEP_HEARD) { calls.sort((a, b) => heard[a].at - heard[b].at); delete heard[calls[0]]; }
  }
  function drawHeard() {
    const P = window.PmrLists, now = Date.now(), rows = Object.values(heard).sort((a, b) => b.at - a.at), late = rows.filter(h => now - h.at < 1800000).length;
    $('js8-count').textContent = ''; $('js8-count').append(el('b', '', late + (late === 1 ? ' station' : ' stations')), ' in the last half hour');
    if (P) P.fill($('js8-heard'), list => heardRows(list, rows, now, P)); else { $('js8-heard').textContent = ''; heardRows($('js8-heard'), rows, now, null); }
  }
  function heardRows(list, rows, now, P) {
    if (!rows.length) { list.append(el('li', 'none', 'No stations heard yet.')); return; }
    for (const h of rows) {
      const li = el('li'), b = el('button', 'hrow' + (h.call === up('js8-to') ? ' on' : '')), word = h.status || 'none', w = P ? P.way(myGrid, h.grid) : null, call = el('span', 'call');
      call.append(el('b', '', h.call));
      if (h.status) { const st = el('span', 'st'); st.append(el('i', 'js8-dot ' + word), word); call.append(st); }
      const ago = J.age(Math.max(0, Math.round((now - h.at) / 1000)));
      b.append(call, el('span', 'n', snrText(h.snr).replace('-', '\u2212')), el('span', 'q', h.grid || ''), el('span', 'n q', w ? P.kmText(w) : ''), el('span', 'n q', w ? P.degText(w) : ''), el('span', 'n q', new Date(h.at).toISOString().slice(11, 16)));
      b.title = 'Heard ' + ago + ' ago'; li.dataset.k = h.call;
      b.setAttribute('aria-label', h.call + ', ' + snrText(h.snr) + ' dB, ' + (h.grid ? 'grid ' + h.grid + ', ' : '') + (w ? P.kmText(w) + ', ' + P.degText(w) + ', ' : '') + 'heard ' + ago + ' ago, status ' + word + '. Put in To.');
      b.onclick = () => { $('js8-to').value = h.call; toChanged(); drawHeard(); say(h.call + ' in To.' + speedNote(h.sub)); };
      li.append(b); list.append(li);
    }
  }

  // --- Traffic -----------------------------------------------------------------------------------------
  const tagOf = m => { const t = /^#([A-Z0-9]+)/.exec((m.text || '').trim().toUpperCase()); return t ? '#' + t[1] : ''; };
  const isGroup = to => !!to && to[0] === '@' && to !== '@HB';
  function tabs() {
    const groups = new Set(), tags = new Set();
    for (const m of msgs.list) { if (isGroup((m.to || '').toUpperCase())) groups.add(m.to.toUpperCase()); const t = tagOf(m); if (t) tags.add(t); }
    return [['all', 'All']].concat([...groups].sort().map(g => [g, g]), [...tags].sort().map(t => [t, t]), [['band', 'Band activity'], ['inbox', 'Inbox']]);
  }
  function drawTabs() {
    const list = tabs(), bar = $('js8-tabs');
    if (!list.some(([k]) => k === tab)) tab = 'all';
    const want = list.map(([k]) => k).join('|') + '/' + tab;
    if (bar.dataset.list === want) return;
    bar.dataset.list = want; bar.textContent = '';
    for (const [k, name] of list) {
      const b = el('button', '', name);
      b.setAttribute('role', 'tab'); b.setAttribute('aria-selected', String(k === tab)); b.dataset.tab = k;
      b.onclick = () => pickTab(k);
      bar.append(b);
    }
  }
  function pickTab(k) {
    tab = k; drawTraffic();
    if (k === 'inbox' && session && session.connected) J.askTable(session, O.Js8Table.INBOX);
  }
  const shows = m => tab === 'all' || (tab[0] === '@' ? (m.to || '').toUpperCase() === tab : tab[0] === '#' ? tagOf(m) === tab : false);
  function msgRow(m) {
    const li = el('li', 'tm'), to = (m.to || '').toUpperCase(), mine = !!myCall && to === myCall, lost = !!(m.flags & O.Js8Flag.LOST);
    if (m.flags & O.Js8Flag.CQ) li.classList.toggle('cq', true);
    if (mine) li.classList.toggle('me', true);
    if (lost) li.classList.toggle('lost', true);
    const who = el('span', 'who');
    who.append(el('b', '', m.from || '?'), (to ? ' to ' + to : '') + (mine ? ', to you' : '') + (other(m.sub) ? ', on ' + O.JS8_SUBS[m.sub] : ''));
    li.append(el('span', 't', m.time), who,
      el('span', 'txt', J.msgText(Object.assign({}, m, { from: '', to: '', flags: m.flags & ~O.Js8Flag.LOST }))));
    if (lost) {
      const miss = el('span', 'miss', 'Incomplete or damaged. '), b = el('button', 'agn', 'Ask again (AGN?)');
      b.disabled = !(canSend() && control() && m.from);
      b.setAttribute('aria-label', 'Ask ' + (m.from || 'the sender') + ' again: fills in ' + m.from + ' AGN?, Send sends it');
      b.onclick = () => {   // a tap only fills in the call and the reply; Send sends it (the owner, question 39)
        $('js8-to').value = m.from; toChanged(); $('js8-text').value = 'AGN?'; say('Ready: ' + m.from + ' AGN? Send sends it.' + speedNote(m.sub));
      };
      miss.append(b); li.append(miss);
    }
    return li;
  }
  function drawTraffic() {
    drawTabs();
    const list = $('js8-traffic'), band = tab === 'band', atFoot = list.scrollTop + list.clientHeight >= list.scrollHeight - 4;
    list.hidden = band; $('js8-bandbox').hidden = !band;
    list.textContent = '';
    if (tab === 'inbox') {
      const rows = tables.rows(O.Js8Table.INBOX);
      if (!rows.length) list.append(el('li', 'none', 'The radio\'s inbox is empty, or not read yet.'));
      for (const r of rows) { const li = el('li', 'tm'); li.append(el('span', 't', J.age(r.age_s)), el('span', 'who', r.call), el('span', 'txt', r.text + (r.flags & O.JS8_ROW_LOST ? ' (incomplete or damaged)' : ''))); list.append(li); }
    } else if (!band) {
      const rows = msgs.list.filter(shows).reverse();   // oldest at the top, newest at the foot
      if (!rows.length) list.append(el('li', 'none', tab === 'all' ? 'No messages yet.' : 'Nothing for ' + tab + ' yet.'));
      rows.forEach(m => list.append(msgRow(m)));
      if (atFoot) list.scrollTop = list.scrollHeight;
    }
    drawFrames();
  }
  const cellRow = cells => { const tr = el('tr'); for (const [cls, t] of cells) tr.append(el('td', cls, t)); return tr; };
  function drawFrames() {
    const t = $('js8-frames');
    if (t.querySelectorAll) t.querySelectorAll('tbody').forEach(b => b.remove());
    else t.children = t.children.filter(c => c.tagName !== 'tbody');   // the tests' stand-in page
    const b = el('tbody');
    for (const s of frames.slots) {
      const when = s.time + ' ' + O.JS8_SUBS[s.sub];
      if (!s.lines.length) b.append(cellRow([['utc', when], ['num', ''], ['num dt', ''], ['num', ''], ['msg', s.done ? 'No frames' : '...']]));
      s.lines.forEach((l, i) => { const [snr, dt, hz, text] = J.cells(l); b.append(cellRow([['utc', i ? '' : when], ['num', snr], ['num dt', dt], ['num', hz], ['msg', text]])); });
    }
    if (!frames.slots.length) { const tr = el('tr'), td = el('td', 'msg', 'No frames yet.'); td.colSpan = 5; tr.append(td); b.append(tr); }
    t.append(b);
  }
  // Every word of a message: the radio shows "?" for a word it doesn't hold, and the frames say which it is. The full list
  // (js8-words.js, 1.8 MB) loads when this page first opens, without holding it up; until then, or if it doesn't load,
  // the radio's text shows, and the next opening tries again.
  let words = null, loading = false, opened = false;
  function wholeText(m) {
    const said = {}, t = words && m.parts ? J.whole(m.parts, m, words, said) : null;
    if (words) m.parts = null;
    if (t !== null) m.text = t;
    if (said.damaged) m.flags |= O.Js8Flag.LOST;
  }
  // a message goes on as soon as its last frame is read, before the list of that slot: its parts come with that list
  function addList(f) {
    frames.add(f); joins.add(f);
    let more = false;
    for (const m of msgs.list) {
      if (!m.asks || f.sub !== m.sub || !(f.flags & O.FT8_LAST)) continue;
      m.asks--;
      m.parts = joins.take(m);
      if (m.parts) { m.asks = 0; wholeText(m); more = true; }
    }
    if (more) { drawTraffic(); drawHeard(); }
    if (tab === 'band') drawFrames();
  }
  function gotWords() {
    loading = false;
    try { words = J.wordList(window.OprotoJs8Words); } catch (e) { return; }   // no list in the file
    for (const m of msgs.list.slice().reverse()) {   // oldest first: the latest status decides
      if (m.parts) wholeText(m);   // one whose frames didn't come still counts below, with the radio's text
      const l = level(m.text);
      if (l && heard[m.from]) heard[m.from].status = l;
    }
    drawTraffic(); drawHeard();
  }
  function loadWords() {
    const now = !!document.body && document.body.dataset.view === 'digital/js8', first = now && !opened;
    opened = now;
    if (!first || words || loading) return;
    const s = el('script');
    loading = true; s.async = true; s.src = 'js8-words.js';
    s.onload = gotWords; s.onerror = () => { loading = false; };
    document.head.append(s);
  }
  function addMsg(f) {
    const m = msgs.add(Object.assign({}, f, { parts: joins.take(f) })), at = Date.now();
    m.asks = m.parts ? 0 : 1;
    wholeText(m);
    hear(m.from, { snr: m.snr, hz: m.hz, sub: m.sub, at, grid: isGrid(m.grid) ? m.grid : '', status: level(m.text) });
    drawTraffic(); drawHeard();
  }
  function addTable(f) {
    if (!tables.add(f) || !(f.flags & O.FT8_LAST)) return;
    if (f.table === O.Js8Table.INBOX) { if (tab === 'inbox') drawTraffic(); return; }
    const now = Date.now();
    for (const r of tables.rows(f.table)) hear(r.call, { snr: r.snr, hz: r.hz, at: now - r.age_s * 1000, grid: isGrid(r.text) ? r.text : '' });
    drawHeard();
  }

  // --- Send ----------------------------------------------------------------------------------------------
  const family = () => { const to = up('js8-to'); return isGroup(to) ? sendAs[to] || 'tactical' : 'tactical'; };
  function toChanged() {
    const to = up('js8-to'), group = isGroup(to);
    $('js8-as').value = family(); $('js8-as').disabled = !group;
    $('js8-as').title = group ? 'How lines to ' + to + ' are written' : 'Send as is chosen per group: To is not a group';
  }
  $('js8-to').oninput = $('js8-to').onchange = toChanged;
  $('js8-as').onchange = () => {
    const to = up('js8-to');
    if (!isGroup(to)) { toChanged(); return; }
    sendAs[to] = $('js8-as').value;
    try { if (window.localStorage) window.localStorage.setItem('pmr.js8.sendAs', JSON.stringify(sendAs)); } catch (e) { /* kept for this page */ }
    say(to + ' sends as ' + FAMILIES[sendAs[to]] + '.');
  };
  function autoBox(on) { $('js8-auto').checked = on; $('js8-autoflag').hidden = !on; }
  // the toggle and AUTO as the radio reports them; a radio before js8-auto-bit reports 0, so its toggle stays the page's
  function showAuto(f) { const b = J.autoBits(f); if (b) autoKnown = true; if (b || autoKnown) autoBox(b > 0); }
  function showTx(f) { tx = f; showAuto(f); sayTx(J.txLine(f)); window.pmrTxStop.report('js8', f.run !== 0); drawLine(); tick(); }
  async function start(action, text, what) {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    const s = session, stops = s.stops;
    try {
      const f = await J.send(s, action, $('js8-hz').value, text);
      if (s.stops !== stops) return;   // a Stop since: this answer is older than it, and JS8_TX has shown both
      showTx(f); if (what) say(what);
    } catch (e) { sayTx(e.message); }
  }
  function sendLine(line, what) { return start(J.Js8Send.MSG, line, what); }
  // the quick lines, JS8-Tactical's (docs/design/js8-tactical.md § 1 and 2); the other families come with the js8-codec job
  function fill(kind) {
    const to = up('js8-to'), fam = family();
    if (kind === 'snr') {
      if (!to || isGroup(to)) { say('SNR? asks one station: put its call in To (a tap on Heard does).'); return; }
      $('js8-text').value = 'SNR?'; say('Ready: ' + to + ' SNR? Send sends it.'); return;
    }
    if (fam !== 'tactical') { say(({ checkin: 'Check-in', sitrep: 'SITREP', pos: 'Position' })[kind] + ' as ' + FAMILIES[fam] + ' is not built yet: the js8-codec job builds those lines.'); return; }
    if (!myGrid) { say('Your grid is not read yet: save it with your call on the FT8 page (STATION).'); return; }
    $('js8-text').value = kind === 'checkin' ? '#CHECKIN S:GOOD L:' + myGrid + ' N:' : kind === 'sitrep' ? '#SITREP S:GREEN L:' + myGrid + ' N:' : '#POSREP L:' + myGrid;
    say('Check the line' + (kind === 'pos' ? '' : ', its status and the note after N:') + ', then Send.' + (to ? '' : ' To is empty: it goes to everyone who hears it.'));
  }
  const steady = id => (window.PmrLists && window.PmrLists.steady ? window.PmrLists.steady($(id), sayTx) : () => true);   // a key that has just moved sends nothing
  const still = { send: steady('js8-send'), hb: steady('js8-hb'), cq: steady('js8-cq') };
  $('js8-send').onclick = e => {
    if (!still.send(e)) return;
    const to = up('js8-to'), text = ($('js8-text').value || '').trim().toUpperCase();
    if (!text) { sayTx('No message to send.'); return; }
    return sendLine((to && !text.startsWith(to + ' ') ? to + ' ' : '') + text, '');
  };
  $('js8-wipe').onclick = () => { $('js8-text').value = ''; };
  $('js8-hb').onclick = e => { if (still.hb(e)) start(J.Js8Send.HB, '', 'Heartbeat from the next slot.'); };
  $('js8-cq').onclick = e => { if (still.cq(e)) start(J.Js8Send.CQ, '', 'CQ from the next slot.'); };
  $('js8-snrq').onclick = () => fill('snr');
  $('js8-checkin').onclick = () => fill('checkin');
  $('js8-sitrep').onclick = () => fill('sitrep');
  $('js8-pos').onclick = () => fill('pos');
  window.pmrTxStop.source('js8', () => { if (!session || J.stop(session) < 0) return false; sayTx('Stop sent.'); return true; });   // the one stop: JS8_TX confirms it
  window.pmrTxStop.also(() => {   // the one stop turns automatic replies off too (the owner, question 39, 22 Dec 2026)
    if (!session || !session.connected) return;
    $('js8-auto').checked = false; $('js8-autoflag').hidden = true;
    J.setAuto(session, false).then(showTx, e => sayTx('Automatic replies may still be on: ' + e.message));
  });
  $('js8-auto').onchange = async () => {
    const on = $('js8-auto').checked, s = session, stops = s ? s.stops : 0;
    try {
      const r = await J.setAuto(s, on);
      if (on && s.stops !== stops) return;   // a Stop since: this answer is older than it, which turned them off
      if (on && !J.autoBits(r)) autoKnown = false; // its answer carries no bits: a radio before js8-auto-bit
      showTx(r); if (autoKnown !== true) autoBox(on);
      say($('js8-auto').checked ? 'Automatic replies on: AUTO shows above. The radio sends none while the app has no control. With test.13\'s firmware they are on again when control comes back, so switch them off here when you are done.' : 'Automatic replies off.');
    } catch (e) { autoBox(!on); sayTx(e.message); }
  };
  $('js8-hz').onchange = () => marks();

  // --- the waterfall: 0 to 3000 Hz of audio (fall.js) -------------------------------------------------------
  function marks() { $('js8-mk').style.left = (Math.max(0, Math.min(WF_HZ, +$('js8-hz').value || 0)) * 100 / WF_HZ).toFixed(1) + '%'; }
  const wf = window.PmrFall ? window.PmrFall.audio('js8-wf') : null;
  $('js8-wf').onclick = e => {
    const r = $('js8-wf').getBoundingClientRect(), hz = Math.round((e.clientX - r.left) * WF_HZ / (r.width || 1) / 10) * 10;
    $('js8-hz').value = String(Math.max(J.HZ_MIN, Math.min(J.HZ_MAX, hz))); marks(); say('Send offset ' + $('js8-hz').value + ' Hz.');
  };

  // --- the radio's side -------------------------------------------------------------------------------------
  function enable() {
    const on = !!(session && session.connected && session.has(O.Cap.JS8));
    $('js8-mode').disabled = $('js8-offset').disabled = $('js8-set').disabled = $('js8-band').disabled = !(on && control());
    $('js8-ask').disabled = !on;
    const can = canSend();
    $('js8-sendbox').hidden = !can;
    for (const id of ['js8-text', 'js8-hz']) $(id).disabled = !can;
    for (const id of ['js8-send', 'js8-hb', 'js8-cq', 'js8-snrq', 'js8-checkin', 'js8-sitrep', 'js8-pos', 'js8-auto']) $(id).disabled = !(can && control());
    drawLine(); drawTraffic(); drawHeard();
  }
  function showCtl(f) {
    ctl = f;
    $('js8-mode').value = String(f.mode); $('js8-offset').value = String(f.offset_ms);
    $('js8-state').textContent = (f.mode ? 'Decoding JS8 ' + O.JS8_MODES[f.mode] + '.' : 'JS8 off.') + ' Slot clock offset: ' + f.offset_ms + ' ms.';
    drawLine(); tick();
  }
  function ask() { if (session && session.connected) J.askTable(session, O.Js8Table.ACTIVITY); }
  $('js8-set').onclick = async () => {
    if (!control()) { say('Take control of the radio first.'); return; }
    const mode = +$('js8-mode').value;
    try { showCtl(await J.setMode(session, mode, $('js8-offset').value)); say(mode ? 'JS8 ' + O.JS8_MODES[mode] + ' on: messages and frames show here as slots end.' : 'JS8 off.'); }
    catch (e) { say(e.message); }
  };
  $('js8-band').onchange = async () => {   // the band's dial frequency, USB unless the radio is in USB or JS8 already
    const hz = +$('js8-band').value;
    if (!hz || !control()) { drawLine(); if (hz) say('Take control of the radio first.'); return; }
    const st = state || session.state;
    const own = session.has2(O.Cap2.HAND) && !!(ctl && ctl.mode);   // app-hand: JS8 is on, and the radio keeps its side: the user's pick or USB
    const usb = own || (!!st && (st.mode === 1 || st.mode === O.MODES.indexOf('DIG-U')));
    try { state = await session.setState(Object.assign({ rx_hz: hz, tx_hz: hz, by: O.By.KEY }, usb ? {} : { mode: 1 })); drawLine(); say('Dial ' + mhz(hz) + (usb ? '.' : ', USB.')); }
    catch (e) { drawLine(); say(e.message); }
  };
  $('js8-ask').onclick = ask;
  $('js8-clear').onclick = () => { frames.clear(); msgs.clear(); heard = {}; drawTraffic(); drawHeard(); };
  function station(st) { if (st) { myCall = (st.call || '').toUpperCase(); myGrid = isGrid((st.grid || '').toUpperCase()) ? st.grid.toUpperCase() : ''; drawTraffic(); drawHeard(); } }
  if (window.setInterval) window.setInterval(tick, 250);

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; state = s.state || null; meters = null; tx = null; ctl = null; joins.clear();
      $('js8').hidden = !s.has(O.Cap.JS8);
      $('js8-state').textContent = '';
      autoKnown = null; autoBox(false); if (s.js8tx) showAuto(s.js8tx); sayTx('Not sending.'); // AUTO as the radio last reported
      say(window.pmrApp && window.pmrApp.inDash() && !window.pmrApp.wholeDash() ? 'Decoding is started at the radio or in the OpenPMR app; what it hears shows here.' : 'Pick a speed and Set to start decoding; that needs control. The lists fill as the radio decodes.');
      s.on('js8list', addList).on('js8msg', addMsg).on('js8ctl', showCtl).on('js8tx', showTx)
        .on('js8table', addTable).on('access', enable)
        .on('ft8state', f => { if (session === s) clockOff = f.utc_ms - F.dayMs(Date.now()); })
        .on('ft8station', f => station(F.parseStation(f.station)))
        .on('state', st => { if (session === s) { state = st; drawLine(); } })
        .on('meters', m => { if (session === s) { meters = m; drawLine(); } });
      if (wf) wf.connected(s, () => state);
      enable(); toChanged(); marks(); tick();
      if (s.has(O.Cap.JS8)) ask();   // listen-only too: it starts the decodes coming
      F.readStation(s).then(st => { if (session === s) station(st); });
    },
    closed() { if (views.closed) views.closed(); session = null; window.pmrTxStop.report('js8', false); enable(); say('Not connected. The lists stay until you clear them.'); },
  });
  if (window.PmrLists) window.PmrLists.hold($('js8-heard'));
  if (window.MutationObserver) new MutationObserver(() => drawHeard()).observe(document.documentElement, { attributes: true, attributeFilter: ['data-units'] });
  toChanged(); marks(); drawTraffic(); drawHeard();
})();
