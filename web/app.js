/* The page: wires the session (link.js) to the controls, the meters and the scope. */
(function () {
  'use strict';
  const O = window.Oproto, { Session, SerialTransport } = window.OprotoLink, { DemoTransport } = window.OprotoDemo;
  const $ = id => document.getElementById(id);
  const ui = {};
  for (const id of ['connect', 'demo', 'disconnect', 'theme', 'no-serial', 'no-secure', 'access', 'access-text', 'ask',
    'giveback', 'operator', 'operator-text', 'op-accept', 'op-refuse', 'op-takeback', 'status', 'freq', 'txfreq', 'mode',
    'filter', 'power', 'step', 'down', 'up', 'm-sig', 'm-fwd', 'm-swr', 'm-bat', 'm-pa', 'm-bar', 'spectrum', 'waterfall',
    'lo', 'span', 'hi', 'ptt', 'ptt-why', 'mem-read', 'mem-export', 'mem-import', 'mem-why', 'mem-form', 'mem-errors', 'mem-table',
    'mf-index', 'mf-name', 'mf-rx', 'mf-tx', 'mf-mode', 'mf-tone', 'mf-skip', 'mf-cancel']) ui[id] = $(id);

  const FILTERS = { 0: [1800, 2400, 2700, 3000], 1: [1800, 2400, 2700, 3000], 2: [250, 500, 1000, 2400], 3: [250, 500, 1000, 2400],
    4: [4000, 6000, 9000], 5: [6250, 12500], 6: [2400, 3000, 4000], 7: [2400, 3000, 4000] };
  const STEPS = [10, 100, 1000, 5000, 12500, 25000];
  let session = null, demo = null, state = null, spectrum = null, busy = false, wanted = null, ticker = null, colours = null;

  const say = text => { ui.status.textContent = text; };
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const fmtHz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return (s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3)); };
  const kHz = hz => (hz / 1000).toLocaleString('en-CA', { maximumFractionDigits: 1 }) + ' kHz';

  // --- browser support -------------------------------------------------------------------------------
  if (!SerialTransport.supported()) {
    ui['no-serial'].hidden = false;
    ui.connect.disabled = true;
    if (!window.isSecureContext) ui['no-secure'].hidden = false;
  }
  for (let m = 0; m < O.MODES.length; m++) ui.mode.add(new Option(O.MODES[m], m));

  // --- theme --------------------------------------------------------------------------------------------
  const themes = ['auto', 'light', 'dark'];
  function setTheme(t) {
    if (t === 'auto') delete document.documentElement.dataset.theme; else document.documentElement.dataset.theme = t;
    ui.theme.textContent = 'Theme: ' + t;
    try { localStorage.setItem('theme', t); } catch (e) { /* storage off */ }
    colours = null;
  }
  ui.theme.onclick = () => setTheme(themes[(themes.indexOf(ui.theme.textContent.slice(7)) + 1) % 3]);
  try { setTheme(localStorage.getItem('theme') || 'auto'); } catch (e) { setTheme('auto'); }

  // --- connecting ---------------------------------------------------------------------------------------
  function browserName() {
    const ua = navigator.userAgent;
    return 'web app, ' + (/Edg\//.test(ua) ? 'Edge' : /Firefox\//.test(ua) ? 'Firefox' : /Chrome\//.test(ua) ? 'Chrome' : 'browser');
  }
  async function connect(useDemo) {
    let transport;
    try {
      if (useDemo) {
        transport = new DemoTransport();
        demo = transport.radio;
        demo.onAsk = name => { ui['operator-text'].textContent = 'Allow ' + name + ' on USB to control and transmit?'; showOperator(); };
      } else {
        transport = await SerialTransport.pick();
        demo = null;
      }
    } catch (e) {
      say(e.name === 'NotFoundError' ? 'No port picked. Plug in the radio and try again.' : 'Could not pick a port: ' + e.message);
      return;
    }
    session = new Session(transport, { name: browserName() });
    session.on('state', s => { state = s; showState(); })
      .on('meters', showMeters)
      .on('spectrum', f => { spectrum = f; drawSpectrum(f); addWaterfallRow(f); })
      .on('access', showAccess)
      .on('ptt', showPtt)
      .on('text', cwText)
      .on('close', ({ why }) => closed(why));
    say('Connecting to the ' + transport.label + '...');
    try {
      const ack = await session.open();
      state = await session.getState();
      showState();
      if (session.has(O.Cap.STATE)) await session.subscribe(O.Stream.STATE, 10, 0);
      if (session.has(O.Cap.METERS)) await session.subscribe(O.Stream.METERS, 5, 0);
      if (session.has(O.Cap.SPECTRUM)) await subscribeSpectrum();
      if (session.has(O.Cap.TEXT)) await session.subscribe(O.Stream.TEXT, 1, 0);
      cwSpeed();
      say('Connected to the ' + transport.label + ', protocol ' + ack.major + '.' + ack.minor + '.');
      ui.connect.hidden = ui.demo.hidden = true;
      ui.disconnect.hidden = false;
      ui['mem-read'].disabled = ui['mem-import'].disabled = !session.has(O.Cap.MEMORIES);
    } catch (e) {
      if (session) await session.close().catch(() => {});
      say(e.message + (useDemo ? '' : ' Check that the radio runs our firmware with the open protocol.'));
    }
  }
  async function subscribeSpectrum() {
    const n = Math.max(O.POINTS_MIN, Math.min(O.SRC_POINTS, Math.round(ui.spectrum.clientWidth)));
    const sub = await session.subscribe(O.Stream.SPECTRUM, 20, n);
    if (sub.rate === 0) say('The radio sends no spectrum on this link.');
  }
  function closed(why) {
    stopTicker();
    showPttButton(false);
    ui['ptt-why'].textContent = '';
    ui.connect.hidden = ui.demo.hidden = false;
    ui.disconnect.hidden = true;
    ui.access.hidden = ui.operator.hidden = true;
    cwStop();
    session = null; demo = null;
    enableControls();
    say(why === 'lost' ? 'The link to the radio dropped. Transmit was stopped. Connect again when it is back.' : 'Disconnected.');
  }
  ui.connect.onclick = () => connect(false);
  ui.demo.onclick = () => connect(true);
  ui.disconnect.onclick = () => session && session.close();
  window.addEventListener('pagehide', () => { if (session) session.close(); });

  // --- access ------------------------------------------------------------------------------------------
  function showAccess({ access, reason }) {
    ui.access.hidden = access === O.Access.CONTROL;
    ui.ask.hidden = access !== O.Access.LISTEN;
    ui.giveback.hidden = access !== O.Access.CONTROL;
    const why = reason ? ' (' + O.ACCESS_REASONS[reason] + ')' : '';
    if (access === O.Access.LISTEN) ui['access-text'].textContent = 'Listen only' + why + '. You can watch and listen, but not tune or transmit until the radio allows it.';
    if (access === O.Access.WAITING) ui['access-text'].textContent = demo
      ? 'Waiting for the radio to accept. Answer on the demo radio’s screen below.'
      : 'Waiting for the radio to accept. Answer the prompt on the radio’s own screen.';
    if (access === O.Access.CONTROL) { ui['ptt-why'].textContent = 'You have control.'; ui.giveback.hidden = false; ui.access.hidden = false; ui['access-text'].textContent = 'You have control of the radio.'; }
    if (access !== O.Access.CONTROL) { releasePtt(); cwStop(); }
    showOperator();
    enableControls();
  }
  function showOperator() {
    if (!demo) { ui.operator.hidden = true; return; }
    ui.operator.hidden = demo.access === O.Access.LISTEN;
    ui['op-accept'].hidden = ui['op-refuse'].hidden = demo.access !== O.Access.WAITING;
    ui['op-takeback'].hidden = demo.access !== O.Access.CONTROL;
    if (demo.access === O.Access.CONTROL) ui['operator-text'].textContent = 'This page has control.';
  }
  ui.ask.onclick = () => session && session.askControl();
  ui.giveback.onclick = () => session && session.giveControl();
  ui['op-accept'].onclick = () => demo && demo.operatorAccept();
  ui['op-refuse'].onclick = () => demo && demo.operatorRefuse();
  ui['op-takeback'].onclick = () => demo && demo.operatorTakeBack();

  // --- state and settings ------------------------------------------------------------------------------
  function enableControls() {
    const on = control();
    for (const el of [ui.freq, ui.mode, ui.filter, ui.power, ui.up, ui.down]) el.disabled = !on;
    ui.ptt.disabled = !(on && session.has(O.Cap.PTT));
    cwEnable();
  }
  function showState() {
    if (!state) return;
    if (document.activeElement !== ui.freq) ui.freq.value = fmtHz(state.rx_hz);
    ui.txfreq.textContent = state.tx_hz !== state.rx_hz ? 'TX ' + fmtHz(state.tx_hz) : '';
    ui.mode.value = state.mode;
    const list = (FILTERS[state.mode] || []).slice();
    if (!list.includes(state.filter_hz)) list.push(state.filter_hz);
    list.sort((a, b) => a - b);
    ui.filter.replaceChildren(...list.map(hz => new Option(hz >= 1000 ? (hz / 1000) + ' kHz' : hz + ' Hz', hz)));
    ui.filter.value = state.filter_hz;
    if (document.activeElement !== ui.power) ui.power.value = (state.power_dw / 10).toFixed(1);
    enableControls();
  }
  // Settings go one request at a time; a newer wish replaces an older one still waiting.
  function setState(fields) {
    if (!control()) return;
    wanted = Object.assign(wanted || {}, fields);
    if (busy) return;
    busy = true;
    const go = async () => {
      while (wanted && session) {
        const f = wanted; wanted = null;
        try { state = await session.setState(f); showState(); } catch (e) { say(e.message); }
      }
      busy = false;
    };
    go();
  }
  function tune(dir) {
    if (!state || !control()) return;
    const step = +ui.step.value, base = wanted && wanted.rx_hz !== undefined ? wanted.rx_hz : state.rx_hz;
    const hz = Math.round(base / step) * step + dir * step;
    ui.freq.value = fmtHz(hz);
    setState({ rx_hz: hz });
  }
  function parseFreq(text) {
    const n = parseFloat(text.replace(/[^\d.]/g, (c, i, all) => (c === '.' && all.indexOf('.') === i ? '.' : '')));
    if (!(n > 0)) return null;
    return Math.round(n < 1000 ? n * 1e6 : n < 1e6 ? n * 1e3 : n);
  }
  ui.freq.addEventListener('keydown', e => {
    if (e.key === 'Enter') { const hz = parseFreq(ui.freq.value); if (hz) setState({ rx_hz: hz }); else say('Type a frequency in MHz (7.074) or kHz (7074).'); ui.freq.blur(); }
    if (e.key === 'Escape') { ui.freq.blur(); }
    e.stopPropagation();
  });
  ui.freq.addEventListener('focus', () => ui.freq.select());
  ui.freq.addEventListener('blur', showState);
  ui.mode.onchange = () => setState({ mode: +ui.mode.value });
  ui.filter.onchange = () => setState({ filter_hz: +ui.filter.value });
  ui.power.onchange = () => { const w = parseFloat(ui.power.value); if (w > 0) setState({ power_dw: Math.round(w * 10) }); };
  ui.up.onclick = () => tune(1);
  ui.down.onclick = () => tune(-1);

  // --- meters -------------------------------------------------------------------------------------------
  function showMeters(m) {
    const dbm = m.signal_dbm_x10 / 10;
    ui['m-sig'].textContent = dbm.toFixed(1) + ' dBm';
    ui['m-bar'].value = Math.max(0, Math.min(100, (dbm + 130) * 100 / 90));
    ui['m-fwd'].textContent = (m.fwd_dw / 10).toFixed(1) + ' W';
    ui['m-swr'].textContent = m.swr_x100 ? (m.swr_x100 / 100).toFixed(2) : '–';
    ui['m-bat'].textContent = (m.battery_mv / 1000).toFixed(2) + ' V';
    ui['m-pa'].textContent = (m.pa_temp_x10 / 10).toFixed(1) + ' °C';
  }

  // --- spectrum and waterfall ----------------------------------------------------------------------------
  const css = name => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  function fit(canvas) {
    const r = window.devicePixelRatio || 1, w = Math.round(canvas.clientWidth * r), h = Math.round(canvas.clientHeight * r);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; return true; }
    return false;
  }
  // Waterfall colours: from near black through the dial-lamp amber to a pale filament white.
  const PALETTE = (() => {
    const stops = [[0, 18, 15, 12], [0.35, 70, 34, 10], [0.65, 214, 128, 30], [0.85, 248, 196, 104], [1, 255, 246, 226]];
    const out = new Uint8ClampedArray(256 * 3);
    for (let i = 0; i < 256; i++) {
      const x = i / 255; let k = 0;
      while (k < stops.length - 2 && x > stops[k + 1][0]) k++;
      const [a, b] = [stops[k], stops[k + 1]], t = (x - a[0]) / (b[0] - a[0]);
      for (let c = 1; c <= 3; c++) out[i * 3 + c - 1] = a[c] + (b[c] - a[c]) * t;
    }
    return out;
  })();
  // Display ranges in steps above the frame's floor value: the trace shows the noise, the waterfall darkens it.
  const LOW = 0, HIGH = 150, WF_LOW = 30, WF_HIGH = 150;
  function drawSpectrum(f) {
    const cv = ui.spectrum, ctx = cv.getContext('2d');
    fit(cv);
    if (!colours) colours = { trace: css('--trace'), fill: css('--trace-fill'), grid: css('--grid'), pass: css('--pass'), muted: css('--muted') };
    const w = cv.width, h = cv.height, n = f.points.length, r = window.devicePixelRatio || 1;
    ctx.clearRect(0, 0, w, h);
    const y = v => h - (Math.max(LOW, Math.min(HIGH, v)) - LOW) / (HIGH - LOW) * h;
    // 10 dB lines, labelled in dBm
    ctx.strokeStyle = colours.grid; ctx.fillStyle = colours.muted; ctx.lineWidth = 1; ctx.font = (11 * r) + 'px ui-monospace, monospace';
    const stepDb = f.step_x10 / 10 || 1;
    for (let db = -130; db <= -40; db += 10) {
      const v = (db * 10 - f.floor_dbm_x10) / 10 / stepDb, yy = Math.round(y(v)) + 0.5;
      if (yy < 0 || yy > h) continue;
      ctx.beginPath(); ctx.moveTo(0, yy); ctx.lineTo(w, yy); ctx.stroke();
      ctx.fillText(db + ' dBm', 4 * r, yy - 3 * r);
    }
    // the receive passband
    if (state) {
      const hzPx = w / f.span_hz, centre = w / 2 + (state.rx_hz - f.centre_hz) * hzPx, bw = state.filter_hz * hzPx;
      const lo = state.mode === 1 || state.mode === 7 ? centre : state.mode === 0 || state.mode === 6 ? centre - bw : centre - bw / 2;
      ctx.fillStyle = colours.pass; ctx.fillRect(lo, 0, Math.max(bw, r), h);
      ctx.fillStyle = colours.trace; ctx.fillRect(Math.round(centre), 0, Math.max(1, r), h);
    }
    ctx.beginPath(); ctx.moveTo(0, h);
    for (let i = 0; i < n; i++) ctx.lineTo((i + 0.5) * w / n, y(f.points[i]));
    ctx.lineTo(w, h); ctx.closePath();
    ctx.fillStyle = colours.fill; ctx.fill();
    ctx.strokeStyle = colours.trace; ctx.lineWidth = 1.25 * r; ctx.stroke();
    ui.lo.textContent = fmtHz(f.centre_hz - f.span_hz / 2);
    ui.span.textContent = kHz(f.span_hz) + ' wide';
    ui.hi.textContent = fmtHz(f.centre_hz + f.span_hz / 2);
  }
  function addWaterfallRow(f) {
    const cv = ui.waterfall, ctx = cv.getContext('2d');
    if (fit(cv)) { ctx.fillStyle = 'rgb(18,15,12)'; ctx.fillRect(0, 0, cv.width, cv.height); }
    const w = cv.width, h = cv.height, n = f.points.length;
    ctx.drawImage(cv, 0, 0, w, h - 1, 0, 1, w, h - 1);
    const row = ctx.createImageData(w, 1);
    for (let x = 0; x < w; x++) {
      const v = f.points[Math.min(n - 1, Math.floor(x * n / w))];
      const c = Math.round(Math.max(0, Math.min(1, (v - WF_LOW) / (WF_HIGH - WF_LOW))) * 255) * 3;
      row.data[x * 4] = PALETTE[c]; row.data[x * 4 + 1] = PALETTE[c + 1]; row.data[x * 4 + 2] = PALETTE[c + 2]; row.data[x * 4 + 3] = 255;
    }
    ctx.putImageData(row, 0, 0);
  }
  function tuneTo(e) {
    if (!spectrum || !control()) return;
    const box = e.currentTarget.getBoundingClientRect(), x = (e.clientX - box.left) / box.width;
    const step = Math.min(+ui.step.value, 1000);
    setState({ rx_hz: Math.round((spectrum.centre_hz + (x - 0.5) * spectrum.span_hz) / step) * step });
  }
  ui.spectrum.addEventListener('click', tuneTo);
  ui.waterfall.addEventListener('click', tuneTo);
  let resizeTimer = 0;
  window.addEventListener('resize', () => { clearTimeout(resizeTimer); resizeTimer = setTimeout(() => { if (session && session.connected && session.has(O.Cap.SPECTRUM)) subscribeSpectrum().catch(() => {}); }, 400); });
  window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', () => { colours = null; });

  // --- PTT ------------------------------------------------------------------------------------------------
  // The keep-alive ticks from a worker: a hidden tab slows page timers to once a second (§6.3).
  function startTicker() {
    if (ticker) return;
    try {
      const src = 'let t = setInterval(() => postMessage(0), 50); onmessage = () => clearInterval(t);';
      const url = URL.createObjectURL(new Blob([src], { type: 'text/javascript' }));
      const wk = new Worker(url);
      URL.revokeObjectURL(url);
      wk.onmessage = () => session && session.pttTick();
      ticker = { stop: () => wk.terminate() };
    } catch (e) {
      const t = setInterval(() => session && session.pttTick(), 50);
      ticker = { stop: () => clearInterval(t) };
    }
  }
  function stopTicker() { if (ticker) { ticker.stop(); ticker = null; } }
  function showPttButton(on) {
    ui.ptt.classList.toggle('on', on);
    ui.ptt.setAttribute('aria-pressed', String(on));
    ui.ptt.textContent = on ? 'Transmitting. Release to stop' : 'Hold to transmit';
  }
  function pressPtt() {
    if (!control() || !session.pttOn()) return;
    startTicker();
    ui['ptt-why'].textContent = 'Asking the radio to transmit...';
  }
  function releasePtt() {
    stopTicker();
    if (session) session.pttOff();
    showPttButton(false);
  }
  function showPtt(p) {
    showPttButton(!!p.on);
    if (p.on) ui['ptt-why'].textContent = 'On the air at ' + (state ? fmtHz(state.tx_hz) : '') + '.';
    else {
      stopTicker();
      ui['ptt-why'].textContent = p.reason ? 'Not transmitting: ' + O.PTT_REASONS[p.reason] + (p.txcheck ? ' (check ' + p.txcheck + ').' : '.') : 'Not transmitting.';
    }
  }
  ui.ptt.addEventListener('pointerdown', e => { if (e.button !== 0) return; ui.ptt.setPointerCapture(e.pointerId); pressPtt(); e.preventDefault(); });
  for (const ev of ['pointerup', 'pointercancel', 'lostpointercapture']) ui.ptt.addEventListener(ev, releasePtt);
  ui.ptt.addEventListener('contextmenu', e => e.preventDefault());
  ui.ptt.addEventListener('keydown', e => { if (e.key === 'Enter') e.preventDefault(); });
  window.addEventListener('blur', releasePtt);
  document.addEventListener('visibilitychange', () => { if (document.hidden) releasePtt(); });

  // --- keys -----------------------------------------------------------------------------------------------
  document.addEventListener('keydown', e => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const tag = e.target.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;
    const k = e.key;
    if (k === ' ') { e.preventDefault(); if (!e.repeat) pressPtt(); return; }
    if (k === 'Escape') { releasePtt(); return; }
    if (k === 'ArrowUp' || k === 'ArrowDown') { e.preventDefault(); tune(k === 'ArrowUp' ? 1 : -1); return; }
    if (k === 'ArrowLeft' || k === 'ArrowRight') {
      e.preventDefault();
      const i = STEPS.indexOf(+ui.step.value) + (k === 'ArrowRight' ? 1 : -1);
      ui.step.value = STEPS[Math.max(0, Math.min(STEPS.length - 1, i))];
      return;
    }
    if (!control() && k.toLowerCase() !== 'c') return;
    switch (k.toLowerCase()) {
      case 'm': if (state) setState({ mode: (state.mode + 1) % O.MODES.length }); break;
      case 'f': { const l = FILTERS[state.mode] || []; if (l.length) setState({ filter_hz: l[(l.indexOf(state.filter_hz) + 1) % l.length] }); break; }
      case 'g': e.preventDefault(); ui.freq.focus(); break;
      case 'c': if (session && session.access === O.Access.LISTEN) session.askControl(); break;
      default: break;
    }
  });
  document.addEventListener('keyup', e => { if (e.key === ' ') { e.preventDefault(); releasePtt(); } });

  // --- memories -------------------------------------------------------------------------------------------
  const M = window.OprotoMem;
  let mems = [];
  for (let m = 0; m < O.MODES.length; m++) ui['mf-mode'].add(new Option(O.MODES[m], m));
  ui['mf-tone'].add(new Option('none', 0));
  for (const t of M.TONES) ui['mf-tone'].add(new Option((t / 10).toFixed(1), t));
  const memSay = text => { ui['mem-why'].textContent = text; };
  function showMems() {
    const body = ui['mem-table'].tBodies[0];
    body.textContent = '';
    for (const m of mems) {
      if (!(m.flags & 1)) continue;
      const tr = body.insertRow();
      const cells = [m.index, m.name, M.mhz(m.rx_hz), m.tx_hz === m.rx_hz ? '' : M.mhz(m.tx_hz), O.MODES[m.mode],
        m.tone_dhz ? (m.tone_dhz / 10).toFixed(1) : '', m.flags & 2 ? 'skip' : ''];
      cells.forEach((v, k) => { const td = tr.insertCell(); td.textContent = v; if (k === 2 || k === 3) td.className = 'hz'; });
      const b = document.createElement('button'); b.textContent = 'Edit'; b.addEventListener('click', () => editMem(m));
      tr.insertCell().append(b);
    }
    ui['mem-table'].hidden = false;
    ui['mem-export'].disabled = !mems.length;
  }
  function editMem(m) {
    ui['mf-index'].value = m.index; ui['mf-name'].value = m.name; ui['mf-rx'].value = M.mhz(m.rx_hz); ui['mf-tx'].value = M.mhz(m.tx_hz);
    ui['mf-mode'].value = m.mode; ui['mf-tone'].value = m.tone_dhz; ui['mf-skip'].checked = !!(m.flags & 2);
    ui['mem-form'].hidden = false; ui['mf-name'].focus();
  }
  function stored(m) { mems[m.index] = m; showMems(); }
  ui['mem-read'].addEventListener('click', async () => {
    ui['mem-read'].disabled = true;
    try {
      mems = await M.readAll(session, i => { if (i % 50 === 0) memSay('Reading memory ' + i + '...'); });
      showMems();
      memSay('Read ' + mems.length + ' memories, ' + mems.filter(m => m.flags & 1).length + ' in use.');
    } catch (e) { memSay('Could not read the memories: ' + e.message); }
    ui['mem-read'].disabled = false;
  });
  ui['mf-cancel'].addEventListener('click', () => { ui['mem-form'].hidden = true; });
  ui['mem-form'].addEventListener('submit', async e => {
    e.preventDefault();
    if (!control()) { memSay('Ask for control first: writing a memory changes the radio.'); return; }
    const rx = M.hzOf(ui['mf-rx'].value), tx = ui['mf-tx'].value.trim() === '' ? rx : M.hzOf(ui['mf-tx'].value);
    if (!(rx > 0) || !(tx > 0)) { memSay('Type the frequencies in MHz, such as 146.52.'); return; }
    const m = { index: +ui['mf-index'].value, flags: 1 | (ui['mf-skip'].checked ? 2 : 0), rx_hz: rx, tx_hz: tx,
      mode: +ui['mf-mode'].value, tone_dhz: +ui['mf-tone'].value, name: ui['mf-name'].value };
    try { stored(await M.write(session, m)); ui['mem-form'].hidden = true; memSay('Memory ' + m.index + ' saved.'); }
    catch (err) { memSay(M.refusal(err)); }
  });
  ui['mem-export'].addEventListener('click', () => {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([M.exportCsv(mems)], { type: 'text/csv' }));
    a.download = 'memories.csv'; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });
  ui['mem-import'].addEventListener('change', async () => {
    const file = ui['mem-import'].files[0];
    ui['mem-import'].value = '';
    if (!file) return;
    if (!control()) { memSay('Ask for control first: importing writes memories to the radio.'); return; }
    const rows = await M.importRows(session, M.parseCsv(await file.text()));
    for (const r of rows) if (r.stored) mems[r.stored.index] = r.stored;
    showMems();
    const bad = rows.filter(r => r.error);
    ui['mem-errors'].textContent = '';
    for (const r of bad) { const li = document.createElement('li'); li.textContent = 'Line ' + r.line + ': ' + r.error; ui['mem-errors'].append(li); }
    memSay('Imported ' + (rows.length - bad.length) + ' of ' + rows.length + ' rows' + (bad.length ? '; the rows that failed are listed with the reason.' : '.'));
  });
  // --- CW and the Koch trainer --------------------------------------------------------------------------
  const Cw = window.OprotoCw, CW_KEY = 'pmr171-cw';
  const cwDefaults = { call: '', grid: '', nr: 1, wpm: 20, eff: 0, tone: 600, koch: { lesson: 1, history: [] } };
  const cwLoad = () => { try { return Object.assign({}, cwDefaults, JSON.parse(localStorage.getItem(CW_KEY) || '{}')); } catch (e) { return Object.assign({}, cwDefaults); } };
  const cwSave = () => { try { localStorage.setItem(CW_KEY, JSON.stringify(cwSet)); } catch (e) { /* storage off: kept for this visit */ } };
  const cwSay = t => { $('cw-why').textContent = t; };
  const cwSet = cwLoad(), cwSender = new Cw.Sender(w => (session ? session.textSend(w, 1) : false));
  let cwTimer = null, cwAudio = null, kochSent = '', kochPlaying = null;
  function cwSpeed() { cwSender.setSpeed(cwSet.wpm, cwSet.eff); if (demo) { demo.cwWpm = cwSet.wpm; demo.cwEff = cwSet.eff; } }
  function cwEnable() {
    const on = control() && session.has(O.Cap.TEXT_SEND);
    $('cw-send').disabled = !on;
    for (const b of $('cw-presets').children) b.disabled = !on;
  }
  function cwShowQueue() {
    const now = performance.now();
    $('cw-queue').textContent = cwSender.queued || (cwSender.sending(now) ? 'the radio is sending the last word' : 'empty');
    $('cw-clear').disabled = !cwSender.queued;
  }
  function cwStop() { cwSender.clear(); cwShowQueue(); }
  function cwText(f) {
    if (f.source !== 1) return;
    const el = $('cw-rx');
    el.textContent = (el.textContent + f.text + (f.flags & 1 ? '\n' : '')).slice(-2000);
    el.scrollTop = el.scrollHeight;
  }
  function cwQueue(text) {
    if (!control()) { cwSay('Ask for control first: sending CW transmits.'); return false; }
    if (!session.has(O.Cap.TEXT_SEND)) { cwSay('This radio takes no text to send.'); return false; }
    if (!cwSender.add(text)) return false;
    cwSender.tick(performance.now());
    if (!cwTimer) cwTimer = setInterval(() => {
      const now = performance.now();
      cwSender.tick(now); cwShowQueue();
      if (!cwSender.sending(now)) { clearInterval(cwTimer); cwTimer = null; }
    }, 50);
    cwShowQueue();
    return true;
  }
  for (const [k, id] of [['call', 'cw-call'], ['grid', 'cw-grid'], ['nr', 'cw-nr'], ['wpm', 'cw-wpm'], ['eff', 'cw-eff'], ['tone', 'cw-tone']]) {
    const el = $(id);
    el.value = cwSet[k];
    el.addEventListener('change', () => {
      cwSet[k] = el.type === 'number' ? Math.max(+el.min, Math.min(+el.max, Math.round(+el.value) || +el.min))
        : (k === 'call' ? el.value.trim().toUpperCase() : el.value.trim());
      el.value = cwSet[k];
      cwSpeed(); cwSave();
    });
  }
  $('cw-form').addEventListener('submit', e => {
    e.preventDefault();
    const t = $('cw-text').value;
    if (t.trim() && cwQueue(t)) { $('cw-text').value = ''; cwSay('Queued for the radio’s keyer.'); }
  });
  $('cw-clear').addEventListener('click', () => {
    const n = cwSender.clear();
    cwShowQueue();
    cwSay(n ? 'Cleared. The radio finishes the word it has.' : 'Nothing was queued.');
  });
  for (const p of Cw.PRESETS) {
    const b = document.createElement('button');
    b.type = 'button'; b.textContent = p.name; b.title = p.text; b.disabled = true;
    b.addEventListener('click', () => {
      const r = Cw.expand(p.text, { call: cwSet.call, grid: cwSet.grid, utcMin: Cw.utcMin(new Date()), serial: cwSet.nr });
      if (r.missing.length) { cwSay('Set your ' + r.missing.join(' and ') + ' in CW settings first.'); return; }
      if (!cwQueue(r.text)) return;
      if (r.usedNr) { cwSet.nr = Math.min(9999, cwSet.nr + 1); $('cw-nr').value = cwSet.nr; cwSave(); }
      cwSay('Queued: ' + r.text);
    });
    $('cw-presets').append(b);
  }
  const kl = $('koch-lesson');
  for (let n = 1; n <= Cw.LESSONS; n++) kl.add(new Option(n === 1 ? '1: K M' : n + ': adds ' + Cw.KOCH[n], n));
  kl.value = cwSet.koch.lesson;
  function kochShow() {
    const last = cwSet.koch.history.filter(x => x.lesson === +kl.value).slice(-3).map(x => x.pct + '%');
    $('koch-progress').textContent = 'You are on lesson ' + cwSet.koch.lesson + '. '
      + (last.length ? 'Last grades on lesson ' + kl.value + ': ' + last.join(', ') + '.' : 'No grades on lesson ' + kl.value + ' yet.');
  }
  kl.addEventListener('change', () => { cwSet.koch.lesson = +kl.value; cwSave(); kochShow(); });
  $('koch-play').addEventListener('click', () => {
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) { $('koch-result').textContent = 'This browser has no Web Audio, so the trainer can’t play.'; return; }
    kochSent = Cw.lesson(+kl.value, (Math.random() * 4294967296) >>> 0, 5, 10);
    $('koch-copy').value = '';
    cwAudio = cwAudio || new AC();
    if (kochPlaying) kochPlaying.stop();
    kochPlaying = Cw.play(cwAudio, kochSent, Cw.times(cwSet.wpm, cwSet.eff), cwSet.tone);
    $('koch-result').textContent = 'Playing 10 groups of 5 at ' + cwSet.wpm + ' wpm' + (cwSet.eff && cwSet.eff < cwSet.wpm ? ', spaced to ' + cwSet.eff : '')
      + ', about ' + Math.round(kochPlaying.ms / 1000) + ' s. Type what you hear.';
    $('koch-grade').disabled = false;
    $('koch-copy').focus();
  });
  $('koch-grade').addEventListener('click', () => {
    if (kochPlaying) kochPlaying.stop();
    const g = Cw.grade(kochSent, $('koch-copy').value), n = +kl.value, was = cwSet.koch.lesson;
    const per = Object.entries(g.per).sort((a, b) => Cw.KOCH.indexOf(a[0]) - Cw.KOCH.indexOf(b[0]))
      .map(([c, [k, ok]]) => c + ' ' + Math.round(ok * 100 / k) + '%').join(', ');
    cwSet.koch = Cw.record(cwSet.koch, n, g.pct, Date.now()); cwSave();
    let msg = g.pct + '%: ' + g.right + ' right of ' + g.sent + (g.extra ? ', ' + g.extra + ' extra' : '') + '. ' + per + '. Sent: ' + kochSent + '.';
    if (cwSet.koch.lesson > was) { msg += ' Lesson ' + cwSet.koch.lesson + ' next: it adds ' + Cw.KOCH[cwSet.koch.lesson] + '.'; kl.value = cwSet.koch.lesson; }
    $('koch-result').textContent = msg;
    $('koch-grade').disabled = true;
    kochShow();
  });
  kochShow();
  cwEnable();
})();
