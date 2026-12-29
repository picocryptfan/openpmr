/* The FT8 and FT4 dashboard (docs/app-dashboard.md § 4), after WSJT-X's main window: a radio line (frequency, mode,
 * signal or Power and SWR while sending, band, the decode mode, the slot timer), Band activity (every decode, the
 * periods marked, newest at the foot), RX frequency (decodes at the RX offset, calls to you, your own sends), Send (DX
 * call and grid, Tx1-Tx6 each with Next and Now, auto sequence, hold TX frequency, slot, Enable TX, Log QSO) and an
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
    $('ft8-rmode').textContent = st ? ((O.RADIO_MODES || [])[st.mode] || 'mode ' + st.mode) + (ft8 && ft8.mode ? ', ' + F.modeName(ft8.mode) : '') : '';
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
  function row(l, time) {
    const [snr, dt, hz, text] = F.cells(l), me = toMe(l);
    const b = el('button', 'dec' + (l.kind === 1 ? ' cq' : '') + (me ? ' me' : ''));
    const msg = el('span', 'msg', text);
    if (me) msg.append(el('span', 'tag', 'to you'));   // the amber fill, said in words too
    b.append(el('span', '', time), el('span', '', snr), el('span', '', dt), el('span', '', hz), msg);
    b.title = (l.kind === 1 || l.kind === 2 ? 'Answer ' : 'Set DX to ') + (F.caller(l.text) || text);
    b.onclick = () => pick(l);
    const li = el('li'); li.append(b); return li;
  }
  const hms = t => t.replace(/[:.]/g, '').slice(0, 6);
  function keepFoot(list, fill) {   // a list at its foot stays there as lines come in
    const foot = list.scrollTop + list.clientHeight >= list.scrollHeight - 4;
    list.textContent = ''; fill(list);
    if (foot) list.scrollTop = list.scrollHeight;
  }
  function drawAct() {
    keepFoot($('ft8-act'), list => {
      for (const s of decodes.slots.slice().reverse()) {
        list.append(el('li', 'period', s.time + ', ' + (s.slot % 2 ? '2nd' : '1st') + (s.mode === 2 ? ', FT4' : '') + (s.lines.length ? '' : s.done ? ', no decodes' : ', ...')));
        s.lines.forEach(l => list.append(row(l, hms(s.time))));
      }
    });
  }
  function drawRx() {
    $('ft8-rx-what').textContent = rxHz + ' Hz and calls to ' + (myCall() || 'you');
    $('ft8-offsets').textContent = 'RX ' + rxHz + ' Hz, TX ' + txHz() + ' Hz';
    keepFoot($('ft8-rx'), list => {
      for (const e of rxLog) {
        if (!e.sent) { list.append(row(e.line, e.time)); continue; }
        const b = el('button', 'dec sent'), li = el('li');
        b.append(el('span', '', e.time), el('span', '', 'TX'), el('span', '', ''), el('span', '', String(e.hz)), el('span', 'msg', e.text));
        b.title = 'Sent by you'; li.append(b); list.append(li);
      }
    });
  }
  function draw() { drawAct(); drawRx(); marks(); }
  function addList(f) {
    const s = decodes.add(f);
    for (const l of f.lines) {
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
  }
  function setNext(n) { next = n; for (let i = 1; i <= 6; i++) $('ft8-next-' + i).checked = i === n; }
  function rowOf(text) { const t = (text || '').trim().toUpperCase(); for (let i = 1; i <= 6; i++) if (t && up('ft8-tx-' + i) === t) return i; return 0; }
  function setDx(l) {
    const call = F.caller(l.text), w = words(l.text), last = w[w.length - 1];
    if (!call || call === myCall()) return false;
    if (call !== up('ft8-dx')) $('ft8-dxgrid').value = '';
    $('ft8-dx').value = call;
    if (isGrid(last)) $('ft8-dxgrid').value = last;
    dxLine = l; dxSnr = l.snr; make();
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
    say('DX ' + up('ft8-dx') + ': Next is Tx' + next + '. Enable TX or a Now sends it.');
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

  // --- the waterfall: 0 to 3000 Hz of audio, cut from the radio's spectrum frame around the dial --------------
  function marks() {
    $('ft8-mk-rx').style.left = (rxHz * 100 / WF_HZ).toFixed(1) + '%';
    $('ft8-mk-tx').style.left = (txHz() * 100 / WF_HZ).toFixed(1) + '%';
  }
  const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
  const rgb = h => { const n = parseInt((h || '#000000').replace('#', '').slice(0, 6), 16) || 0; return [n >> 16, (n >> 8) & 255, n & 255]; };
  let colours = null;
  function wfRow(f) {
    const cv = $('ft8-wf'), st = state || (session && session.state);
    if (!st || !cv.clientWidth || !cv.clientHeight || !f.points || !f.points.length) return;   // hidden, or nothing to cut from
    const ctx = cv.getContext('2d');
    if (cv.width !== cv.clientWidth || cv.height !== cv.clientHeight) { cv.width = cv.clientWidth; cv.height = cv.clientHeight; colours = null; }
    if (!colours) colours = [rgb(css('--paper')), rgb(css('--trace'))];
    const w = cv.width, h = cv.height, n = f.points.length, lo = f.centre_hz - f.span_hz / 2, lsb = st.mode === 0;
    const at = x => { const rf = st.rx_hz + (lsb ? -1 : 1) * x * WF_HZ / w, i = Math.floor((rf - lo) * n / f.span_hz); return i >= 0 && i < n ? f.points[i] : null; };
    const vals = []; for (let x = 0; x < w; x++) vals.push(at(x));
    const got = vals.filter(v => v !== null).sort((a, b) => a - b);
    const base = got.length ? got[Math.floor(got.length / 4)] : 0, top = got.length ? Math.max(base + 1, got[got.length - 1]) : 1;
    if (h > 1) ctx.drawImage(cv, 0, 0, w, h - 1, 0, 1, w, h - 1);
    const img = ctx.createImageData(w, 1), [p, t] = colours;
    vals.forEach((v, x) => {
      const k = v === null ? 0 : Math.max(0, Math.min(1, (v - base) / (top - base)));
      for (let c = 0; c < 3; c++) img.data[x * 4 + c] = Math.round(p[c] + (t[c] - p[c]) * k);
      img.data[x * 4 + 3] = 255;
    });
    ctx.putImageData(img, 0, 0);
  }
  const hzAt = e => { const r = $('ft8-wf').getBoundingClientRect(); return clampHz((e.clientX - r.left) * WF_HZ / (r.width || 1)); };
  function setTx(hz) { $('ft8-hz').value = String(hz); drawRx(); marks(); say('TX offset ' + hz + ' Hz.'); }
  $('ft8-wf').onclick = e => { if (longDone) { longDone = false; return; } rxHz = hzAt(e); drawRx(); marks(); say('RX offset ' + rxHz + ' Hz.'); };
  $('ft8-wf').oncontextmenu = e => { e.preventDefault(); setTx(hzAt(e)); };
  $('ft8-wf').onpointerdown = e => { if (e.pointerType === 'mouse') return; const hz = hzAt(e); clearTimeout(longPress); longPress = setTimeout(() => { longDone = true; setTx(hz); }, 500); };
  $('ft8-wf').onpointerup = $('ft8-wf').onpointercancel = () => clearTimeout(longPress);

  // --- controls ------------------------------------------------------------------------------------------
  function ready() {
    const on = !!(session && session.connected && session.has(O.Cap.FT8));
    $('ft8-mode').disabled = $('ft8-clock').disabled = !(on && control());
    $('ft8-band').disabled = !control();
    const send = canSend() && control();
    ['ft8-station-set', 'ft8-enable'].concat([1, 2, 3, 4, 5, 6].map(i => 'ft8-now-' + i)).forEach(id => { $(id).disabled = !send; });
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
  $('ft8-clear').onclick = () => { decodes.clear(); rxLog = []; draw(); };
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
  $('ft8-gen').onclick = () => { dxSnr = dxLine && F.caller(dxLine.text) === up('ft8-dx') ? dxLine.snr : null; make(); };
  for (let i = 1; i <= 6; i++) { $('ft8-now-' + i).onclick = () => now(i); $('ft8-next-' + i).onchange = () => setNext(i); }
  $('ft8-enable').onclick = enableTx;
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
      $('ft8-send').hidden = !s.has(O.Cap.FT8_TX); tx = null;
      sayTx('Not sending. Set the station, then each send is one tap.');
      $('ft8-station').textContent = 'Station not read yet: saving it reads it back.';
      $('ft8-state').textContent = '';
      say('Pick FT8 or FT4 to start decoding; that and the clock need control.');
      s.on('ft8state', showState).on('ft8list', addList).on('access', ready).on('ft8tx', showTx)
        .on('ft8station', f => showStation(F.parseStation(f.station)))
        .on('state', st => { if (session === s) { state = st; drawLine(); } })
        .on('meters', m => { if (session === s) { meters = m; drawLine(); } })
        .on('spectrum', f => { if (session === s) wfRow(f); });
      ready(); drawLine(); tick();
      F.readStation(s).then(st => { if (st && session === s) showStation(st); });   // the page's fields stay when it fails
    },
    closed() { if (views.closed) views.closed(); session = null; window.pmrTxStop.report('ft8', false); ready(); say('Not connected. The lists stay until you clear them.'); },
  });
  make(); draw();
})();
