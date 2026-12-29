/* The FT8 and FT4 dashboard (docs/app-dashboard.md § 4), after WSJT-X's main window: a radio line (frequency, mode,
 * signal or Power and SWR while sending, the slot timer), one list of every decode (newest on top, a line between
 * periods, CQ and calls to you marked, how far and which way), the station you picked beside it (what went both ways, or
 * what is at the RX offset), Send (messages 1 to 6 as keys, a tap picks Next; each with its Now; the DX call and grid, auto sequence, hold TX frequency, slot, Enable TX, Log QSO) and an
 * audio waterfall from 0 to 3000 Hz cut from the radio's spectrum. The protocol is ft8.js's: FT8_CTL, FT8_STATE,
 * FT8_CLOCK, FT8_LIST, and with cap bit 14 FT8_STATION, FT8_SEND and FT8_TX. Each send is one tap; nothing here sends
 * on its own. Stopping is the stop button's (the bar's one stop, once nav-stop lands). Hooks into app.js's pmrViews. */
(function () {
  const O = window.Oproto, F = window.OprotoFt8;
  const $ = id => document.getElementById(id);
  const decodes = new F.Decodes();
  const RX_TOL = 50, RX_KEEP = 200, WF_HZ = 3000;  // RX frequency: decodes within 50 Hz of the RX offset (one FT8 signal's width)
  // FT8 and FT4 dial frequencies (kHz) by band: ft8.js's one list, WSJT-X's defaults; 0: none
  const BANDS = F.DIALS;
  // Next after the DX's reply to you, by its kind (firmware/ft8/fx.h fx_kind): call or grid -> Tx2, report -> Tx3,
  // R-report -> Tx4, RRR or RR73 -> Tx5, 73 -> Tx6
  const NEXT_BY_KIND = { 2: 2, 3: 2, 4: 3, 5: 4, 6: 5, 7: 5, 8: 6 };
  let session = null, ft8 = null, tx = null, state = null, meters = null, clockOff = 0;
  let rxHz = 1500, next = 6, dxLine = null, dxSnr = null, longPress = 0, longDone = false, sentKey = '';
  let side = 'hz';                 // the messages beside the list: 'dx' with the station picked, 'hz' at the RX offset
  const grids = new Map();         // the grid each station last gave
  const L = () => window.PmrLists;
  let rxLog = [];   // RX frequency, in arrival order: { line, slot, time } or { sent: true, slot, time, hz, text }
  const canSend = () => !!(session && session.connected && session.has(O.Cap.FT8_TX));
  const control = () => !!(session && session.connected && session.access === O.Access.CONTROL);
  const say = t => { $('ft8-why').textContent = t; };
  const sayTx = t => { $('ft8-tx').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const up = id => ($(id).value || '').trim().toUpperCase();
  const myCall = () => up('ft8-call'), myGrid = () => up('ft8-grid');
  const txHz = () => +$('ft8-hz').value, parity = () => +$('ft8-parity').value;
  const words = t => (t || '').trim().split(/\s+/);
  const toMe = l => !!myCall() && words(l.text)[0] === myCall();
  const isGrid = g => F.checkGrid(g) && g !== 'RR73';
  const clampHz = hz => Math.max(F.HZ_MIN, Math.min(F.HZ_MAX, Math.round(hz / 10) * 10));
  const mhz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3); };
  const bandName = (b, col) => b[0] + ', ' + (b[col] / 1000).toFixed(b[col] % 1 ? 4 : 3);

  // --- the radio line and the slot timer ---------------------------------------------------------------
  const sending = () => !!(tx && tx.run === 3);
  function drawLine() {
    const st = state || (session && session.state) || null;
    $('ft8-f').textContent = st ? mhz(st.rx_hz) : '-';
    $('ft8-rmode').textContent = st ? (O.MODES[st.mode] || 'mode ' + st.mode) + (ft8 && ft8.mode ? ', ' + F.modeName(ft8.mode) : '') : '';
    const m = $('ft8-meter');
    m.textContent = '';
    if (sending()) m.append('Power ', el('b', '', meters ? (meters.fwd_dw / 10).toFixed(1) + ' W' : '-'), ' SWR ', el('b', '', meters && meters.swr_x100 ? (meters.swr_x100 / 100).toFixed(1) : '-'));
    else m.append('Signal ', el('b', '', meters ? Math.round(meters.signal_dbm_x10 / 10) + ' dBm' : '-'));
    $('ft8-rline').classList.toggle('sending', sending());
    const band = $('ft8-band'), khz = st ? st.rx_hz / 1000 : 0, col = ft8 && ft8.mode === 2 ? 2 : 1, list = BANDS.filter(b => b[col]);
    const want = list.map(b => bandName(b, col)).join('|');
    if (band.dataset.list !== want) {
      band.textContent = ''; band.dataset.list = want;
      const other = el('option', '', 'Other'); other.value = ''; band.append(other);
      list.forEach(b => { const o = el('option', '', bandName(b, col)); o.value = String(b[col] * 1000); band.append(o); });
    }
    const hit = list.find(b => Math.abs(b[col] - khz) < 0.5);
    band.value = hit ? String(hit[col] * 1000) : '';
  }
  const radioMs = () => ((F.dayMs(Date.now()) + clockOff) % 86400000 + 86400000) % 86400000;
  function tick() {
    const p = $('ft8-slot-p'), bar = $('ft8-slot-bar'), sec = $('ft8-slot-s');
    $('ft8-slot').classList.toggle('tx', sending());
    if (!ft8 || !(ft8.mode === 1 || ft8.mode === 2)) { p.textContent = 'Not decoding'; bar.style.width = '0%'; sec.textContent = ''; return; }
    const ms = F.SLOT_MS[ft8.mode], now = radioMs(), into = now % ms, n = sending() ? rowOf(tx.text) : 0;
    p.textContent = Math.floor(now / ms) % 2 ? '2nd' : '1st';
    bar.style.width = Math.round(into * 100 / ms) + '%';
    sec.textContent = String(Math.floor(into / 1000)).padStart(2, '0') + ' s' + (sending() ? ', sending' + (n ? ' Tx' + n : '') : '');
  }

  // --- the lists ---------------------------------------------------------------------------------------
  const gridOf = l => grids.get(F.caller(l.text)) || '';
  function noteGrid(l) { const w = words(l.text), g = w[w.length - 1], c = F.caller(l.text); if (c && isGrid(g)) grids.set(c, g); }
  // A message in parts: the mark (CQ, or "to you" in place of your own call), what is before the caller, the caller, the rest.
  function parts(l) {
    const w = words(l.text), i = w.indexOf(F.caller(l.text)), me = toMe(l);
    if (i < 0) return { tag: me ? 'to you' : '', pre: l.text, call: '', rest: '' };
    const pre = w.slice(0, i).join(' '), rest = w.slice(i + 1).join(' ');
    return me ? { tag: 'to you', pre: '', call: w[i], rest } : l.kind === 1 ? { tag: pre || 'CQ', pre: '', call: w[i], rest } : { tag: '', pre, call: w[i], rest };
  }
  const minus = t => t.replace('-', '\u2212');
  function row(l, time) {
    const [snr, dt, hz, text] = F.cells(l), me = toMe(l), p = parts(l), w = L() ? L().way(myGrid(), gridOf(l)) : null;
    const b = el('button', 'dec' + (l.kind === 1 ? ' cq' : '') + (me ? ' me' : '') + (l === dxLine ? ' on' : ''));
    const msg = el('span', 'msg'), t = el('span', 't');
    if (p.tag) msg.append(el('span', 'tag', p.tag));
    if (p.pre) t.append(p.pre + ' ');
    if (p.call) t.append(el('b', '', p.call));
    if (p.rest) t.append(' ' + p.rest);
    msg.append(t);
    b.append(el('span', 'q', time), el('span', 'n', minus(snr)), el('span', 'n q', minus(dt)), el('span', 'n q', hz), msg, el('span', 'n q', w ? L().kmText(w) : ''), el('span', 'n q', w ? L().degText(w) : ''));
    b.dataset.text = text;
    b.title = (l.kind === 1 || l.kind === 2 ? 'Answer ' : 'Set DX to ') + (F.caller(l.text) || text);
    b.onclick = () => pick(l);
    const li = el('li'); li.append(b); return li;   // its place in the list, dataset.k, is the caller's
  }
  const hms = t => t.replace(/[.]/g, ':').slice(0, 8);
  function keepFoot(list, fill) {   // a list at its foot stays there as lines come in
    const foot = list.scrollTop + list.clientHeight >= list.scrollHeight - 4;
    if (L()) L().keep(list, fill); else { list.textContent = ''; fill(list); }
    if (foot) list.scrollTop = list.scrollHeight;
  }
  const refill = (list, draw) => { if (L()) L().fill(list, draw); else { list.textContent = ''; draw(list); } };
  function drawAct() {   // newest on top; a period without decodes says so only while it is the newest
    refill($('ft8-act'), list => {
      let some = false;
      decodes.slots.forEach((s, k) => {
        if (!s.lines.length) { if (!k) list.append(el('li', 'period', hms(s.time) + ', ' + (s.slot % 2 ? '2nd' : '1st') + ' slot: ' + (s.done ? 'no decodes' : 'decoding...'))); return; }
        s.lines.forEach((l, i) => { const li = row(l, hms(s.time)); li.dataset.k = s.mode + '/' + s.slot + '/' + i; if (!i && some) li.className = 'part'; list.append(li); });
        some = true;
      });
      if (!decodes.slots.length) list.append(el('li', 'none', 'Nothing heard yet. Lines come at the end of each period.'));
    });
    drawCount();
  }
  function drawCount() {   // who was heard in the last minute, and the furthest of them
    const s0 = decodes.slots[0], n = s0 ? Math.round(60000 / (F.SLOT_MS[s0.mode] || 15000)) : 0, calls = new Set();
    let far = null;
    decodes.slots.slice(0, n).forEach(s => s.lines.forEach(l => {
      const c = F.caller(l.text), w = c && L() ? L().way(myGrid(), gridOf(l)) : null;
      if (c) calls.add(c);
      if (w && (!far || w.km > far.km)) far = w;
    }));
    const e = $('ft8-count'); e.textContent = '';
    e.append(el('b', '', calls.size + (calls.size === 1 ? ' station' : ' stations')), el('span', '', ' in the last minute' + (far ? ', the furthest ' + L().kmText(far) : '')));
  }
  // The station picked and what went both ways, or what came at the RX offset and to you. Newest at the foot.
  function withDx(dx) {
    const half = 43200000 / (F.SLOT_MS[decodes.slots[0] ? decodes.slots[0].mode : 1] || 15000), top = decodes.slots[0] ? decodes.slots[0].slot : 0;
    const age = e => ((e.slot - top + 3 * half) % (2 * half));   // over midnight too
    const out = [];
    for (const s of decodes.slots) for (const l of s.lines) if (F.caller(l.text) === dx || words(l.text)[0] === dx) out.push({ line: l, slot: s.slot, time: hms(s.time) });
    return out.concat(rxLog.filter(e => e.sent)).sort((a, b) => age(a) - age(b));
  }
  function drawRx() {
    const dx = up('ft8-dx'), g = up('ft8-dxgrid') || grids.get(dx) || '', w = L() ? L().way(myGrid(), g) : null, by = dx ? side : 'hz';
    $('ft8-who').textContent = dx; $('ft8-who-grid').textContent = dx ? g || 'No grid yet' : 'No station picked';
    $('ft8-who-way').textContent = w ? L().kmText(w) + (w.deg === null ? '' : ', turn to ' + L().degText(w)) : dx ? (g ? 'Your own grid is not set' : '') : 'Tap a line to pick one. A tap never sends.';
    $('ft8-side-dx').textContent = 'With ' + (dx || 'this station'); $('ft8-side-dx').disabled = !dx;
    $('ft8-side-dx').setAttribute('aria-selected', String(by === 'dx')); $('ft8-side-hz').setAttribute('aria-selected', String(by === 'hz'));
    $('ft8-rx-what').textContent = rxHz + ' Hz and calls to ' + (myCall() || 'you');
    $('ft8-offsets').textContent = 'RX ' + rxHz + ' Hz, TX ' + txHz() + ' Hz';
    keepFoot($('ft8-rx'), list => {
      const all = by === 'dx' ? withDx(dx) : rxLog;
      if (!all.length) list.append(el('li', 'none', by === 'dx' ? 'Nothing between you yet.' : 'Nothing at this offset yet.'));
      for (const e of all) {
        const k = [e.slot, e.sent ? 'sent' : e.line.hz, e.sent ? e.text : e.line.text].join('/');
        if (!e.sent) { const li = row(e.line, e.time); li.dataset.k = k; list.append(li); continue; }
        const b = el('button', 'dec sent'), li = el('li');
        b.append(el('span', '', e.time), el('span', '', 'sent'), el('span', '', ''), el('span', '', String(e.hz)), el('span', 'msg', e.text));
        b.dataset.text = e.text; b.title = 'Sent by you at ' + e.hz + ' Hz'; li.append(b); li.dataset.k = k; list.append(li);
      }
    });
  }
  function draw() { drawAct(); drawRx(); marks(); }
  function addList(f) {
    const s = decodes.add(f);
    for (const l of f.lines) {
      noteGrid(l);
      if (Math.abs(l.hz - rxHz) <= RX_TOL || toMe(l)) rxLog.push({ line: l, slot: s.slot, time: hms(s.time) });
      if (toMe(l) && $('ft8-auto').checked) follow(l);
    }
    rxLog = rxLog.slice(-RX_KEEP);
    draw();
  }

  // --- Send: the six messages, Next and Now ---------------------------------------------------------------
  const report = snr => { const n = Math.max(-30, Math.min(49, Math.round(snr))); return (n < 0 ? '-' : '+') + String(Math.abs(n)).padStart(2, '0'); };
  function make() {
    const dx = up('ft8-dx'), me = myCall(), grid = myGrid(), r = report(dxSnr === null ? -10 : dxSnr), to = dx + ' ' + me;
    const msgs = dx && me ? [to + (grid ? ' ' + grid : ''), to + ' ' + r, to + ' R' + r, to + ' RR73', to + ' 73'] : ['', '', '', '', ''];
    msgs.push(me ? 'CQ ' + me + (grid ? ' ' + grid : '') : '');
    msgs.forEach((m, i) => { $('ft8-tx-' + (i + 1)).value = m; });
    const box = $('ft8-msgs'); if (box && box.style && box.style.setProperty) box.style.setProperty('--msg', String(Math.max(...msgs.map(m => m.length))));   // one a row when two would cut them
  }
  // Tab stops at the lit message and at its Now; the arrows light another
  function setNext(n) { next = n; for (let i = 1; i <= 6; i++) { $('ft8-next-' + i).checked = i === n; $('ft8-now-' + i).tabIndex = i === n ? 0 : -1; } }
  function rowOf(text) { const t = (text || '').trim().toUpperCase(); for (let i = 1; i <= 6; i++) if (t && up('ft8-tx-' + i) === t) return i; return 0; }
  function setDx(l) {
    const call = F.caller(l.text), w = words(l.text), last = w[w.length - 1];
    if (!call || call === myCall()) return false;
    if (call !== up('ft8-dx')) $('ft8-dxgrid').value = '';
    $('ft8-dx').value = call;
    if (isGrid(last)) $('ft8-dxgrid').value = last;
    dxLine = l; dxSnr = l.snr; side = 'dx'; make();
    return true;
  }
  // a reply to you from the DX (or from anyone while no DX is set): the DX and Next follow it
  function follow(l) {
    if (up('ft8-dx') && F.caller(l.text) !== up('ft8-dx')) return;
    if (setDx(l) && NEXT_BY_KIND[l.kind]) setNext(NEXT_BY_KIND[l.kind]);
  }
  // A tap on a decode: the DX, the messages and the RX offset (TX too unless held) from it, and nothing more. Sending
  // starts only on a send button (Enable TX or a Now), Auto sequence or not (the owner, question 39, 22 Dec 2026).
  function pick(l) {
    if (!setDx(l)) { say('That line is from your own call: nothing to answer.'); return; }
    rxHz = l.hz;
    if (!$('ft8-hold').checked) $('ft8-hz').value = String(clampHz(l.hz));
    setNext(toMe(l) && NEXT_BY_KIND[l.kind] ? NEXT_BY_KIND[l.kind] : 1);
    draw();
    say(up('ft8-dx') + ' picked: message ' + next + ' is next. Enable TX or a Now sends it.');
  }
  async function sendNow(what, action, text) {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    const s = session, stops = s.stops;
    try {
      const f = await F.send(s, action, parity(), txHz(), text);
      if (s.stops !== stops) return;   // a Stop since: this answer is older than it, and FT8_TX has shown both
      showTx(f); say(what);
    } catch (e) { sayTx(e.message); }
  }
  const slotWord = () => (parity() ? '2nd (odd)' : '1st (even)') + ' slot';
  function answer(l) { sendNow('Answering ' + (F.caller(l.text) || l.text) + ' from the next ' + slotWord() + '.', O.Ft8Send.ANSWER, l.text); }
  function now(i) { setNext(i); sendNow('Sending Tx' + i + ' once in the next ' + slotWord() + '.', O.Ft8Send.TEXT, $('ft8-tx-' + i).value); }
  function enableTx() {
    if (tx && tx.run) { sayTx('Already sending: the transmit button (Esc) stops it.'); return; }
    const dx = up('ft8-dx'), auto = $('ft8-auto').checked;
    if (auto && next === 6) sendNow('Calling CQ from the next ' + slotWord() + '; the radio runs the exchange.', O.Ft8Send.CQ, '');
    else if (auto && next === 1 && dx) answer(dxLine && F.caller(dxLine.text) === dx ? dxLine : { text: 'CQ ' + dx + (up('ft8-dxgrid') ? ' ' + up('ft8-dxgrid') : '') });
    else now(next);
  }
  function showTx(f) {
    tx = f; sayTx(F.txLine(f));
    window.pmrTxStop.report('ft8', f.run !== 0, ft8 && ft8.mode === 2 ? 'FT4' : 'FT8');
    $('ft8-enable').setAttribute('aria-pressed', String(f.run !== 0));
    $('ft8-enable').textContent = f.run ? 'TX enabled' : 'Enable TX';
    if (f.run === 3 && f.text && ft8 && F.SLOT_MS[ft8.mode]) {   // your own send, once a slot, in RX frequency
      const slot = Math.floor(radioMs() / F.SLOT_MS[ft8.mode]), key = slot + ' ' + f.text;
      if (key !== sentKey) { sentKey = key; rxLog.push({ sent: true, slot, time: hms(F.slotTime(slot, ft8.mode)), hz: f.hz, text: f.text }); rxLog = rxLog.slice(-RX_KEEP); drawRx(); }
    }
    drawLine(); tick();
  }

  // --- the waterfall: 0 to 3000 Hz of audio (fall.js) -------------------------------------------------------
  function marks() {
    if ($('ft8-wf').setAttribute) { $('ft8-wf').setAttribute('aria-valuenow', String(rxHz)); $('ft8-wf').setAttribute('aria-valuetext', rxHz + ' Hz'); }
    $('ft8-mk-rx').style.left = (rxHz * 100 / WF_HZ).toFixed(1) + '%';
    $('ft8-mk-tx').style.left = (txHz() * 100 / WF_HZ).toFixed(1) + '%';
  }
  const wf = window.PmrFall ? window.PmrFall.audio('ft8-wf') : null;
  const hzAt = e => { const r = $('ft8-wf').getBoundingClientRect(); return clampHz((e.clientX - r.left) * WF_HZ / (r.width || 1)); };
  function setTx(hz) { $('ft8-hz').value = String(hz); drawRx(); marks(); say('TX offset ' + hz + ' Hz.'); }
  function setRx(hz) { rxHz = hz; side = 'hz'; drawRx(); marks(); say('RX offset ' + rxHz + ' Hz.'); }
  $('ft8-wf').onclick = e => { if (longDone) { longDone = false; return; } setRx(hzAt(e)); };
  $('ft8-wf').onkeydown = e => {   // left and right move the RX offset, as a tap there sets it; the dial stays
    const step = { ArrowLeft: -1, ArrowRight: 1 }[e.key];
    if (!step || e.ctrlKey || e.metaKey || e.altKey) return;
    e.preventDefault(); e.stopPropagation(); setRx(clampHz(rxHz + step * (e.shiftKey ? 100 : 10)));
  };
  $('ft8-wf').oncontextmenu = e => { e.preventDefault(); setTx(hzAt(e)); };
  $('ft8-wf').onpointerdown = e => { if (e.pointerType === 'mouse') return; const hz = hzAt(e); clearTimeout(longPress); longPress = setTimeout(() => { longDone = true; setTx(hz); }, 500); };
  $('ft8-wf').onpointerup = $('ft8-wf').onpointercancel = () => clearTimeout(longPress);

  // --- controls ------------------------------------------------------------------------------------------
  function ready() {
    const on = !!(session && session.connected && session.has(O.Cap.FT8));
    $('ft8-mode').disabled = $('ft8-clock').disabled = !(on && control());
    $('ft8-band').disabled = !control();
    const send = canSend() && control();
    $('ft8-station-set').disabled = !(send || (on && control() && !!(window.pmrApp && window.pmrApp.wholeDash())));
    ['ft8-enable'].concat([1, 2, 3, 4, 5, 6].map(i => 'ft8-now-' + i)).forEach(id => { $(id).disabled = !send; });
    draw();
  }
  function showState(f) {
    ft8 = f; clockOff = f.utc_ms - F.dayMs(Date.now());
    $('ft8-mode').value = String(f.mode);
    const parts = [f.mode ? 'Decoding ' + F.modeName(f.mode) + '.' : 'Not decoding.',
      'Slot clock: ' + (O.FT8_CLOCKS[f.clock] || 'source ' + f.clock) + ', ' + F.timeOfDay(f.utc_ms) + ' UTC when read.'];
    if (f.slice_cycles) parts.push('Longest decode step: ' + f.slice_cycles.toLocaleString() + ' CPU cycles.');
    $('ft8-state').textContent = parts.join(' ');
    drawLine(); tick();
  }
  async function run(what, fn) {
    if (!control()) { say('Take control of the radio first.'); return; }
    try { showState(await fn()); say(what()); } catch (e) { if (ft8) $('ft8-mode').value = String(ft8.mode); say(e.message); }
  }
  $('ft8-mode').onchange = () => {
    const mode = +$('ft8-mode').value;
    run(() => mode ? O.FT8_MODES[mode] + ' on: decodes show here at the end of each slot.' : 'Decoding off.', () => F.setMode(session, mode));
  };
  $('ft8-clock').onclick = () => run(() => "Slot clock set from this device's clock, " + F.timeOfDay(F.dayMs(Date.now())) + ' UTC. FT8 needs it within about a second.', () => F.setClock(session));
  $('ft8-band').onchange = async () => {   // the band's dial frequency, USB unless the radio is in USB or FT8 already
    const hz = +$('ft8-band').value;
    if (!hz || !control()) { drawLine(); return; }
    const st = state || session.state;
    const own = session.has2(O.Cap2.HAND) && !!(ft8 && ft8.mode);   // app-hand: FT8 is on, and the radio keeps its side: the user's pick or USB
    const usb = own || (!!st && (st.mode === 1 || st.mode === 7));
    try { state = await session.setState(Object.assign({ rx_hz: hz, tx_hz: hz, by: O.By.KEY }, usb ? {} : { mode: 1 })); drawLine(); say('Dial ' + mhz(hz) + (usb ? '.' : ', USB.')); }
    catch (e) { say(e.message); drawLine(); }
  };
  $('ft8-clear').onclick = () => { decodes.clear(); rxLog = []; grids.clear(); draw(); };
  $('ft8-station-set').onclick = async () => {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    try { showStation(await F.setStation(session, $('ft8-call').value, $('ft8-grid').value)); }
    catch (e) { $('ft8-station').textContent = e.message; }
  };
  function showStation(st) {
    $('ft8-call').value = st.call; $('ft8-grid').value = st.grid;
    $('ft8-station').textContent = st.call ? 'The radio has ' + st.call + ' in ' + st.grid + '.' : 'No station on the radio: nothing sends.';
    make(); drawRx();
  }
  $('ft8-gen').onclick = () => { dxSnr = dxLine && F.caller(dxLine.text) === up('ft8-dx') ? dxLine.snr : null; make(); side = 'dx'; drawRx(); };
  const steady = id => (L() && L().steady ? L().steady($(id), sayTx) : () => true);   // a key that has just moved sends nothing
  for (let i = 1; i <= 6; i++) {
    const still = steady('ft8-now-' + i);
    $('ft8-now-' + i).onclick = e => { if (still(e)) now(i); }; $('ft8-next-' + i).onchange = () => setNext(i);
    $('ft8-tx-' + i).onclick = () => { if ($('ft8-tx-' + i).readOnly) setNext(i); };   // the words are the key; Edit opens them for typing
  }
  $('ft8-edit').onclick = () => {
    const on = $('ft8-edit').getAttribute('aria-pressed') !== 'true'; $('ft8-edit').setAttribute('aria-pressed', String(on));
    for (let i = 1; i <= 6; i++) { $('ft8-tx-' + i).readOnly = !on; $('ft8-tx-' + i).tabIndex = on ? 0 : -1; }
  };
  $('ft8-side-dx').onclick = () => { side = 'dx'; drawRx(); }; $('ft8-side-hz').onclick = () => { side = 'hz'; drawRx(); };
  if (L()) {
    L().hold($('ft8-act')); L().rove($('ft8-act')); L().rove($('ft8-rx'));
    for (const id of ['ft8-enable', 'ft8-now-1', 'ft8-now-2', 'ft8-now-3', 'ft8-now-4', 'ft8-now-5', 'ft8-now-6']) L().once($(id));
  }
  if (window.MutationObserver) new MutationObserver(() => draw()).observe(document.documentElement, { attributes: true, attributeFilter: ['data-units'] });
  const enableStill = steady('ft8-enable');
  $('ft8-enable').onclick = e => { if (enableStill(e)) enableTx(); };
  $('ft8-hz').onchange = () => { drawRx(); marks(); };
  $('ft8-log').onclick = () => {   // the log's form, filled from the DX; it opens in the Log view
    const dx = up('ft8-dx'), st = state || (session && session.state);
    if (!dx) { say('No DX call to log.'); return; }
    if (!window.pmrLog || !window.pmrLog.fromSpot) { say('The log is not loaded.'); return; }
    window.pmrLog.fromSpot({ call: dx, hz: st ? st.rx_hz : 0, mode: ft8 && ft8.mode ? F.modeName(ft8.mode) : 'FT8' });
    window.location.hash = 'log/log';
  };
  window.pmrTxStop.source('ft8', () => { if (!session || F.stop(session, parity(), txHz()) < 0) return false; sayTx('Stop sent.'); return true; });   // the one stop: FT8_TX confirms it
  if (window.setInterval) window.setInterval(tick, 250);

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; ft8 = null; state = s.state || null; meters = null;
      $('ft8').hidden = !s.has(O.Cap.FT8);
      const own = !!(window.pmrApp && window.pmrApp.wholeDash());   // inside Dashboard on the cable: of the Send box, the own call and grid
      $('ft8-send').hidden = !s.has(O.Cap.FT8_TX) && !own; tx = null;
      if (own) { const d = document.querySelector('#ft8-send > .m-set'); d.open = true; d.querySelector('summary').textContent = 'My call and grid'; }
      sayTx('Not sending. Set the station, then each send is one tap.');
      $('ft8-station').textContent = 'Station not read yet: saving it reads it back.';
      $('ft8-state').textContent = '';
      say(window.pmrApp && window.pmrApp.inDash() && !window.pmrApp.wholeDash() ? 'Decoding is started at the radio or in the OpenPMR app; what it hears shows here.' : 'Pick FT8 or FT4 to start decoding; that and the clock need control.');
      s.on('ft8state', showState).on('ft8list', addList).on('access', ready).on('ft8tx', showTx)
        .on('ft8station', f => showStation(F.parseStation(f.station)))
        .on('state', st => { if (session === s) { state = st; drawLine(); } })
        .on('meters', m => { if (session === s) { meters = m; drawLine(); } });
      if (wf) wf.connected(s, () => state);
      ready(); drawLine(); tick();
      F.readStation(s).then(st => { if (st && session === s) showStation(st); });   // the page's fields stay when it fails
    },
    closed() { if (views.closed) views.closed(); session = null; window.pmrTxStop.report('ft8', false); ready(); say('Not connected. The lists stay until you clear them.'); },
  });
  for (let i = 1; i <= 6; i++) $('ft8-tx-' + i).tabIndex = -1;   // until Edit
  setNext(next); make(); draw();
})();
