/* The page: wires the session (link.js) to the controls, the meters and the scope. */
(function () {
  'use strict';
  let powerSteps = false; // power-steps: the radio's STATE carries a step (1.6)
  const O = window.Oproto, { Session, SerialTransport, NativeTransport, PageTransport, dropsLine, dropsNews, secureLine } = window.OprotoLink, { DemoTransport } = window.OprotoDemo;
  const $ = id => document.getElementById(id);
  const ui = {};
  for (const id of ['connect', 'demo', 'disconnect', 'cat-stop', 'theme', 'no-serial', 'no-secure', 'access', 'access-text', 'ask',
    'giveback', 'operator', 'operator-text', 'op-accept', 'op-refuse', 'op-takeback', 'status', 'drops', 'secure', 'freq', 'txfreq', 'mode',
    'filter', 'power', 'step', 'down', 'up', 'm-sig', 'm-fwd', 'm-swr', 'm-bat', 'm-pa', 'm-bar', 'spectrum', 'waterfall',
    'lo', 'span', 'hi', 'ptt', 'ptt-why', 'tx-state', 'sideband', 'strip', 'ctl']) {
    ui[id] = $(id); // a missing element stops here, by name, not later as an undefined call (test.10: radio-mode)
    if (!ui[id]) throw new Error('app.js: no element with id "' + id + '" in index.html');
  }

  const FILTERS = { 0: [1800, 2400, 2700, 3000], 1: [1800, 2400, 2700, 3000], 2: [250, 500, 1000, 2400], 3: [250, 500, 1000, 2400],
    4: [4000, 6000, 9000], 5: [6250, 12500], 6: [2400, 3000, 4000], 7: [2400, 3000, 4000] };
  const STEPS = [10, 100, 1000, 5000, 12500, 25000];
  // app-mode-demo-2: Try the demo starts holding control, as no real radio is there to protect; the demo radio accepts
  // that first ask at once, later asks wait on its screen. false: the demo starts listen-only, as a real radio does.
  const DEMO_STARTS_WITH_CONTROL = true;
  let session = null, demo = null, state = null, spectrum = null, busy = false, wanted = null, ticker = null;

  const say = text => { ui.status.textContent = text; };
  const put = (e, t) => { if (e.textContent !== t) e.textContent = t; };   // a text is written only when it changed: each writing lays the page out again
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const fmtHz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return (s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3)); };
  const tenth = new Intl.NumberFormat('en-CA', { maximumFractionDigits: 1 }), kHz = hz => tenth.format(hz / 1000) + ' kHz';

  // --- browser support -------------------------------------------------------------------------------
  const native = NativeTransport.supported(); // in the OpenPMR app: its own serial bridge, no browser needed
  const R = window.PmrRelink; // the radio found again after it changes program (relink.js)
  // Inside Dashboard its connector has the radio (link.js, PageTransport): the page connects by itself, and again whenever
  // the radio, the line or the connector was gone. It can't send from there yet.
  const inDash = PageTransport.supported(), LATER = 'This page can’t transmit from here.', TX_LOCK = 16553;
  // What the person did last: a key of the keyboard (link.js, barred), or a finger or the mouse
  let byKeys = false;
  document.addEventListener('keydown', () => { byKeys = true; }, true);
  document.addEventListener('pointerdown', () => { byKeys = false; }, true);
  const wholeDash = () => inDash && !!(session && session.t.whole);   // on the cable: all but the encryption keys and the update
  if (inDash) document.documentElement.classList.add('in-dash');
  if (!inDash && !native && !SerialTransport.supported()) {
    ui['no-serial'].hidden = false;
    ui.connect.disabled = true;
    if (!window.isSecureContext) ui['no-secure'].hidden = false;
  }
  // app-strip: one mode list, the radio's own (the settings row MODE_ROW, the Mode key's modes), the sideband beside it
  const S = window.PmrStrip;
  let modeRow = null, rowAt = -1;   // the Mode row as the radio last reported it, and STATE's mode when it was read
  for (const c of S.choices()) ui.mode.add(new Option(c.name, c.value));
  ui.mode.options[S.OTHER].disabled = true;   // "other": the radio reports it, nobody picks it
  const rowSaid = f => { modeRow = f && f.value; showMode(); };
  // nav-merge: the sideband the user picked on each USB-first row (FT8, FT4, JS8, WSPR, Olivia), kept like the CW settings
  const SIDE_KEY = 'sideband-kept';
  let sideKept = {};
  try { sideKept = JSON.parse(localStorage.getItem(SIDE_KEY) || '{}') || {}; } catch (e) { sideKept = {}; }
  ui.mode.onchange = () => {
    if (!control()) { showMode(); return; }   // app-mode-demo: the list goes back to the radio's mode
    const row = +ui.mode.value, p = S.pick(row);
    session.request(p.type, p.fields, [O.T.SETTING]).then(f => {
      rowSaid(f);
      if (session && session.has2(O.Cap2.HAND)) return;   // app-hand: the radio puts the mode on the user's pick or the band's own side
      const side = S.sideFor(row, sideKept);   // USB the first time, the user's own pick after that
      if (side && state && S.SIDE_OF_STATE[state.mode] !== side) setState({ mode: S.sideMode(state.mode, side) });
    }).catch(e => { say('Mode: ' + (e.message || e)); showMode(); });
  };
  ui.sideband.onchange = () => {   // STATE_SET's mode, as the old Mode list sent; never locked
    const m = +ui.sideband.value;
    sideKept = S.keep(sideKept, +ui.mode.value, S.SIDE_OF_STATE[m]);
    try { localStorage.setItem(SIDE_KEY, JSON.stringify(sideKept)); } catch (e) { /* storage off: kept for this visit */ }
    setState({ mode: m, by: O.By.KEY });
  };
  // ctl-rx: Volume, RF gain and Squelch (the Receive view): the radio's own values, set on change, its answer shown
  const rxEl = {};
  let rxFor = null;   // the session the three were read for
  for (const c of S.RX_ALL) rxEl[c.key] = { input: document.getElementById('rx-' + c.key), out: document.getElementById('rx-' + c.key + '-v') };
  let preWas = null;  // preamp-row: the preamp last shown; an older radio has no such row, so its list stays hidden
  const rxMay = key => !!session && (session.has(O.Cap.SETTINGS) || (!!session.t.far && (key === 'vol' || key === 'sql')));
  const rxHold = {}, rxLater = {};   // fix-78: the control being dragged, and the push that came meanwhile
  function rxShow(f) {
    const s0 = S.rxShown(f, state && state.mode), s = S.rxHeld(rxHold, s0), e = s && rxEl[s.key];
    if (s0 && !s) rxLater[s0.key] = f;
    if (!e || !e.input) return;
    e.input.min = s.min; e.input.max = s.max; e.input.value = s.value;
    if (s.key === 'pre') {
      const again = S.rxAgain(preWas, s);
      preWas = s.value; document.getElementById('rx-pre-lab').hidden = false;
      if (again) rxRead(again);
      return;
    }
    e.input.setAttribute('aria-valuetext', s.text);
    e.out.textContent = s.text;
  }
  function rxRead(key) {
    if (!rxMay(key)) return;
    const c = S.rxCtl(key, state && state.mode);
    session.request(O.T.SET_GET, { item: c.item }, [O.T.SETTING]).then(rxShow).catch(() => {
      if (key === 'sql') rxEl.sql.out.textContent = '-';   // an older radio has none outside FM
    });
  }
  for (const c of S.RX_ALL) if (rxEl[c.key].input) {
    rxEl[c.key].input.oninput = () => { rxHold[c.key] = true; };
    rxEl[c.key].input.onblur = () => {   // a drag let go on its start value sends nothing: show what came meanwhile
      if (!rxHold[c.key]) return;
      rxHold[c.key] = false;
      const f = rxLater[c.key]; rxLater[c.key] = null;
      if (f) rxShow(f);
    };
  }
  for (const c of S.RX_ALL) if (rxEl[c.key].input) rxEl[c.key].input.onchange = e => {
    rxHold[c.key] = false; rxLater[c.key] = null;
    if (!control()) { rxRead(c.key); return; }
    const p = S.rxSet(c.key, +e.target.value, state && state.mode);
    session.request(p.type, p.fields, [O.T.SETTING]).then(rxShow).catch(err => { say(c.name + ': ' + (err.message || err)); rxRead(c.key); });
  };
  // freedv-out: a radio without FreeDV isn't offered it
  function goneShow(gone) { const o = ui.mode.options[S.GONE_ROW]; o.hidden = o.disabled = gone; }
  function readRow() {   // the row again whenever STATE's mode moves: the radio may not push it
    if (!session) return;   // a blur as the link drops can land here with no session
    if (rxFor !== session) { rxFor = session; preWas = null; document.getElementById('rx-pre-lab').hidden = true; for (const c of S.RX_ALL) rxRead(c.key); { const at = session; S.goneRead(at, gone => { if (at === session) goneShow(gone); }); } }
    else if (S.sqlMoved(rowAt, state.mode)) rxRead('sql');
    rowAt = state.mode;
    if (!session.has(O.Cap.SETTINGS)) { modeRow = null; return; }
    session.request(O.T.SET_GET, { item: O.MODE_ROW }, [O.T.SETTING]).then(rowSaid).catch(() => rowSaid(null));
  }
  function showMode() {
    if (!state) return;
    const shown = S.shown(modeRow, state.mode);
    ui.mode.value = shown.row;
    const sb = S.sidebands(state.mode);   // nav-merge: both sides on every row that has a sideband
    ui.sideband.replaceChildren(...(sb.length ? sb.map(c => new Option(c.name, c.mode)) : [new Option('none', '')]));
    if (sb.length) ui.sideband.value = state.mode;
    enableControls();
  }

  // --- theme --------------------------------------------------------------------------------------------
  const wears = window.PmrLook && window.PmrLook.page;
  if (wears) {
    const pick = $('look-theme'), colour = $('look-colour'), held = $('look-held');
    for (const [id, name] of window.PmrLook.COLOURS) { const o = document.createElement('option'); o.value = id; o.textContent = name; colour.appendChild(o); }
    pick.onchange = () => wears.setTheme(pick.value); colour.onchange = () => wears.setColour(colour.value);
    ui.theme.onclick = () => wears.next();
    $('dash-look').onclick = () => wears.flip();
    wears.told(() => { ui.theme.textContent = 'Theme: ' + wears.theme(); pick.value = wears.theme(); colour.value = wears.colour(); pick.disabled = wears.held(); held.hidden = !wears.held(); ui.theme.disabled = $('dash-look').disabled = wears.held(); });
  }

  // --- connecting ---------------------------------------------------------------------------------------
  function browserName() {
    if (native) return 'OpenPMR app';
    const ua = navigator.userAgent;
    return 'OpenPMR, ' + (/Edg\//.test(ua) ? 'Edge' : /Firefox\//.test(ua) ? 'Firefox' : /Chrome\//.test(ua) ? 'Chrome' : 'browser');
  }
  // Two radios on USB in the app: ask which, by port and serial number.
  async function choosePort(ports) {
    const n = await window.pmrAsk.pick(ports.some(p => p.home) ? 'There is more than one radio. Connect to which one?' : 'There are ' + ports.length + ' radios on USB. Connect to which one?',
      ports.map(p => p.home ? 'Connect to ' + p.home + ', my radio at home' : 'Connect to ' + p.path + (p.serial ? ', serial ' + p.serial : '')), 'Which radio?');
    return ports[n];   // a no is -1: none
  }
  let look = null, dropped = null; // fix-358-2: when this session's radio started, and the look and port of one whose link dropped
  let cameBack = '';   // ' restarted and is' when the radio did while its link was down
  let lastPort = null; // the serial port last used (its USB ids and serial number), so the page finds it again after a restart
  // opts.quiet (a reconnect after a restart): no "Connecting" and no failure line; the failure is kept for why()
  async function connect(useDemo, port, opts = {}) {
    let transport;
    try {
      if (useDemo) {
        transport = new DemoTransport();
        demo = transport.radio;
        demo.onAsk = name => { ui['operator-text'].textContent = 'Allow ' + name + ' on USB to control and transmit?'; showOperator(); };
      } else if (inDash) {
        transport = new PageTransport();
        transport.onWait = transport.onSay = say;
        transport.onWhole = w => { document.documentElement.classList.toggle('dash-whole', w); document.documentElement.classList.toggle('dash-files', w && window.radioPage.files === true); $('sweep').hidden = !w; window.PmrNav.dash(w); };
        lastPort = transport.port;
        demo = null;
      } else if (native) {
        transport = port ? new NativeTransport(port) : await NativeTransport.pick(choosePort, null, window.pmrHome ? await window.pmrHome.names() : []);
        lastPort = transport.port;
        demo = null;
      } else {
        transport = port ? new SerialTransport(port) : await SerialTransport.pick();
        lastPort = transport.port.getInfo ? transport.port.getInfo() : null;
        demo = null;
      }
    } catch (e) {
      say(e.name !== 'NotFoundError' ? 'Could not pick a port: ' + e.message
        : native ? e.message + '. Plug in the radio by USB-C and try again.' : 'No port picked. Plug in the radio and try again.');
      return;
    }
    cwSender.radio(null);
    session = new Session(transport, { name: browserName() });
    session.byKeys = type => byKeys && !(type === O.T.PTT && pttHeld && pttHeld.talk);
    if (rxKey) rxKey.clear();
    const faults = new Set(); // each failing handler is reported once a session
    startTicker(); // the keep-alive: the radio closes a session that sends nothing for 5 s
    session.on('state', s => { const was = state; if (was && was.flags & 1 && !(s.flags & 1) && cwSender.offAir(performance.now())) cwHalt(true); state = s; retuned(was); showState(); })
      .on('meters', showMeters)
      .on('txstate', f => { showTxState(f); txHub.keyed(); })
      .on('spectrum', f => { spectrum = f; drawSpectrum(f); })
      .on('access', showAccess)
      .on('setting', f => { if (f.item === O.MODE_ROW) rowSaid(f); powerByIs(f); rxShow(f); lockIs(f); })
      .on('ptt', showPtt)
      .on('starts', e => txHub.changed(e))
      .on('drops', showDrops)
      .on('crypt', showSecure)
      .on('hop', showSecure)
      .on('textstate', f => { if (f.target === 1) { if (cwSender.radio(f, performance.now())) cwHalt(true); cwShowQueue(); } })
      .on('halt', () => cwHalt())
      .on('barred', why => { say(why); if (ui['ptt-why']) ui['ptt-why'].textContent = why; })
      .on('error', cwRefused)
      .on('error', controlRefused)
      .on('fault', ({ ev, error }) => { if (!faults.has(ev)) { faults.add(ev); say('The page failed to show a ' + ev + ' update: ' + (error && error.message) + '. The link stays up.'); } })
      .on('held', ({ text }) => {   // cat-unkey-3: the page asks again by itself; Disconnect stops that
        ui.connect.hidden = ui.demo.hidden = true;
        ui.disconnect.hidden = ui['cat-stop'].hidden = false;
        say(text + '. This page connects by itself when that ends.' + STUCK_TEXT + ' Disconnect stops the wait and lowers the cable\'s DTR line, '
          + 'which ends the other program\'s transmission too, except in CW.');
      })
      .on('close', ({ why }) => closed(why));
    transport.quiet = !!opts.quiet;
    transport.onLooks = t => {   // a radio at home that isn't on this network: up to a minute, and Disconnect ends it
      ui.connect.hidden = ui.demo.hidden = true;
      ui.disconnect.hidden = false;
      if (!opts.quiet) say(t + ' Disconnect stops it.');
    };
    hush = !!opts.quiet; // a quiet try that fails closes its session without "Disconnected."
    if (!opts.quiet) say('Connecting to the ' + transport.label + '...');
    try {
      const ack = await session.open({ wait: !opts.quiet });   // a quiet try is made again by its caller
      hush = false;
      ui['cat-stop'].hidden = true;
      // the update's writer answers only HELLO, PING, BYE and the update messages (anything else: ERROR 7, busy)
      const app = await R.startUp(ack, async () => {
        state = await session.getState();
        showState();
        if (session.has(O.Cap.STATE)) await session.subscribe(O.Stream.STATE, 10, 0);
        if (session.has(O.Cap.METERS)) await session.subscribe(O.Stream.METERS, 5, 0);
        if (session.has(O.Cap.SPECTRUM)) await subscribeSpectrum();
        if (session.has(O.Cap.TEXT)) await session.subscribe(O.Stream.TEXT, 1, 0);
        cwSpeed();
        if (window.pmrViews) window.pmrViews.connected(session);
        if (demo && DEMO_STARTS_WITH_CONTROL) { demo.acceptNext = true; await session.askControl(); }
      });
      const s = session, port = transport.port || null;
      look = app && !demo ? await R.startLook(s) : null;
      if (session !== s) return;   // dropped meanwhile: closed() has said so
      cameBack = dropped && look && (port === dropped.port || R.same(dropped.port, port)) && R.restarted(dropped.look, look) ? ' restarted and is' : '';
      if (look) { look.port = port; dropped = null; }
      say(app ? 'Connected to the ' + transport.label + ', ' + O.helloText(ack) + '.' + (cameBack && ' The radio restarted while the link was down.')
        : 'Connected to the radio\'s updater on the ' + transport.label + '. An update that was under way carries on. If the radio shows OPENPMR RESCUE, press Update the radio.');
      ui.connect.hidden = ui.demo.hidden = true;
      ui.disconnect.hidden = false;
      if (!app) {                                              // fix-361-2: a rescue's count, and its way out
        const at = id => document.getElementById(id);
        at('rescue-start').onclick = () => R.startNow(s).then(() => say('The radio is starting.'), e => say('The radio didn\'t start: ' + e.message));
        R.watchRescue({ session: s, show: t => { at('rescue').hidden = !t; at('rescue-say').textContent = t; } });
      }
      chLink(ack);
      if (app && window.pmrFwNotice) window.pmrFwNotice.connected(ack, !!demo);   // release-notice
    } catch (e) {
      if (e && e.closed) return;   // Disconnect while it waited for another program's over: closed() has said so
      if (opts.quiet && e && e.detail === O.WHY_CAT_KEYED) {   // cat-unkey-5: shown once this try has closed (showHeld)
        quietHeld = O.CAT_KEYED_TEXT;
        if (stopNext && session) stopNext = !await session.stopOther().catch(() => false);
      }
      if (session) await session.close().catch(() => {});
      const msg = ((e && e.message) || String(e)) + (useDemo || transport.held || transport.far || (e && e.detail === O.WHY_CAT_KEYED) ? '' : ' Check that the radio runs our firmware with the open protocol.');
      if (opts.quiet) { quietWhy = msg; quietOver = !!(e && e.over); } else say(msg);
    }
  }
  async function subscribeSpectrum() {
    const n = O.SRC_POINTS;   // all the radio has: the drawing fits them to the canvas (asked for by its width, a page still hidden got 32)
    const sub = await session.subscribe(O.Stream.SPECTRUM, 20, n);
    if (sub.rate === 0) say('The radio sends no spectrum on this link.');
  }
  // The link's drop counts: one small line while any is above 0, and a word in the status once per growth.
  function showDrops({ counts, grew }) {
    const line = dropsLine(counts);
    ui.drops.textContent = line;
    ui.drops.hidden = !line;
    const news = dropsNews(grew);
    if (news) say(news);
  }
  // CRYPT_STATE and HOP_STATE: one small line under the status while either is on.
  function showSecure() {
    const line = session ? secureLine(session.crypt, session.hop) : '';
    ui.secure.textContent = line;
    ui.secure.hidden = !line;
  }
  // In a cable update the radio hands over to its writer, then restarts into the new firmware, and each time its
  // serial port comes back with the same USB ids: connect to it again with no picker (the browser remembers the
  // permission). Resolves true once connected. One at a time: the update's link and rejoin share a try (R.once).
  const listPorts = () => (lastPort && lastPort.home ? [lastPort] : native ? NativeTransport.find() : navigator.serial ? navigator.serial.getPorts() : []);
  const reconnect = R.once(async () => {
    quietWhy = quietHeld = ''; quietOver = false;
    const up = await R.reconnect({ last: lastPort, session: () => session, connect: (port, o) => connect(false, port, o), ports: listPorts });
    showHeld(up ? '' : quietHeld);
    return up;
  });
  // cat-unkey-5: an automatic try the radio refused, as another program transmits over the same port: why, and Stop
  // transmitting, until a try ends otherwise. Between tries the port is closed, so a press goes out with the next one.
  const STUCK_TEXT = ' If that program has closed or stopped working, press Stop transmitting or pull the USB cable: with the radio\'s TX timer off, '
    + 'the radio may go on transmitting until you do.';
  let quietHeld = '', heldShown = false, stopNext = false;
  function showHeld(text) {
    if (text && !heldShown) say(text + '. This page tries again every 2 seconds and connects by itself when that ends.' + STUCK_TEXT + ' Disconnect stops the tries.');
    if (!text && heldShown && !session) say(R.dropText(lastPort, true));
    if (text || heldShown) ui['cat-stop'].hidden = !text;
    heldShown = !!text;
  }
  // app-replug: after a dropped link, the page reconnects by itself (R.rejoin) until the radio is back or the user
  // presses Disconnect, Connect or Demo; auto is that wait ({ stopped }) while it runs
  let auto = null;
  const stopAuto = () => {
    if (auto) auto.stopped = true;
    if (session && session.t.far) session.t.halt();   // a try that runs is waited for (userTakes): over at once
  };
  let hush = false;
  let quietWhy = ''; // the last quiet reconnect's failure, for the caller that gives up
  let quietOver = false; // it said that there is no point in trying again (a radio at home)
  window.pmrApp = { reconnect, session: () => session, why: () => quietWhy, connectTo: port => take(() => { R.free(); return connect(false, port); }),
    far: () => !!(session && session.t.far), inDash: () => inDash, wholeDash };
  function closed(why) {
    txHub.lost();   // a stop sent and not confirmed: the ends the close brings don't confirm it
    for (const id of ['ptt', 'tune']) txHub.report(id, false);
    txHub.unkeyed();   // no more TX_STATE: Keyed elsewhere ends, and an end held for the radio to unkey goes through
    const farWhy = session && (session.t.far || inDash) ? session.t.why : '';
    if (window.pmrHome) window.pmrHome.count(null);
    const had = control() && !demo;   // usb-control: held control as the link dropped: rejoin asks for it again
    const again = why === 'lost' && !hush && !demo && R.findable(lastPort);   // app-replug: back by itself when the radio is back
    if (why === 'lost' && look) dropped = { look, port: look.port };
    look = null;
    stopTicker();
    if (window.pmrFwNotice) window.pmrFwNotice.closed();
    ui.drops.textContent = ''; ui.drops.hidden = true;
    ui.secure.textContent = ''; ui.secure.hidden = true;
    ui['ptt-why'].textContent = '';   // nav-stop: cleared first, so each sender's "ended" line stays: a lost link ends no send silently
    if (window.pmrViews) window.pmrViews.closed();
    showPttButton();
    ui.connect.hidden = ui.demo.hidden = false;
    ui.disconnect.hidden = true;
    ui['cat-stop'].hidden = !(hush && heldShown);   // an automatic try's close leaves it there for the next
    chLink(null);
    ui.access.hidden = ui.operator.hidden = true;
    cwStop();
    session = null; demo = null; modeRow = null; rowAt = -1; wanted = null; lockIs(null);   // a dropped link drops its pending setting too, so it isn't sent to the next session
    talks();
    enableControls();
    if (inDash) { say((farWhy || 'The radio is gone.') + ' This page connects by itself when it is back.'); setTimeout(inDashOn, 300); return; }
    if (!hush) say(why && why.startsWith('home: ') ? why.slice(6) : why !== 'lost' ? 'Disconnected.' : R.dropText(lastPort, again, farWhy));
    if (again && (!auto || auto.stopped)) {   // a restart or a pulled cable: back on its own, nothing keyed
      const me = auto = { stopped: false };
      R.rejoin({ had, why, reconnect, last: lastPort, ports: listPorts, session: () => session,
        open: () => !!(session && session.connected), capMs: 60000, stop: () => me.stopped, over: () => quietOver, busy: () => heldShown })
        .then(r => {
          if (r === 'asked') say('The radio' + (cameBack || ' is') + ' back. Control asked for again.');
          if (r === 'over') say(quietWhy);
          if (auto === me) auto = null;
          if (!session) ui.disconnect.hidden = true;
        });
    }
    ui.disconnect.hidden = !(auto && !auto.stopped);   // while it waits, Disconnect stops the tries
  }
  // Inside Dashboard: one try at a time, for as long as the page is there. A try waits until there is a radio.
  let trying = false;
  async function inDashOn() {
    if (trying || session) return;
    trying = true;
    await connect(false);
    trying = false;
    if (!session || !session.connected) setTimeout(inDashOn, 1000);
  }
  // the buttons first end a running automatic try and close what it opened (R.userTakes); Connect by hand is also
  // the only way back to a port after a stock write (R.free)
  const take = act => R.userTakes({ stop: stopAuto, reconnect, session: () => session, act: () => {
    if (heldShown) ui['cat-stop'].hidden = true;
    heldShown = false;
    return act && act();
  } });
  ui.connect.onclick = () => take(() => { R.free(); return connect(false); });
  ui.demo.onclick = () => take(() => connect(true));
  ui.disconnect.onclick = () => {
    const waiting = auto && !auto.stopped;
    take().then(() => { if (waiting) { ui.disconnect.hidden = true; say('Disconnected. It won\'t reconnect by itself.'); } });
  };
  ui['cat-stop'].onclick = async () => {   // cat-unkey-3: another program's over, while this page waits for it
    let sent = !!session && await session.stopOther();
    for (let i = 0; i < 2 && !sent && heldShown; i++) {   // twice: a try already past that point may be the one running
      stopNext = true;
      await reconnect().catch(() => false);
      sent = !stopNext;
    }
    stopNext = false;
    if (sent && !ui['cat-stop'].hidden)
      say('Sent the radio both kinds of PTT off that programs use, the FT-817\'s and the stock radio\'s. This page connects once the radio has stopped. '
        + 'If it goes on transmitting, press Stop transmitting again, or pull the USB cable.');
  };
  window.addEventListener('pagehide', () => { if (session) session.close(); });

  // --- access ------------------------------------------------------------------------------------------
  // Over the line to a radio at home, the app there may refuse control and say why; no ACCESS comes then.
  function controlRefused(f) {
    if (!session || !session.t.far || f.about_type !== O.T.CONTROL) return;
    if (window.pmrHome) window.pmrHome.count(null);   // null but in the app: in Dashboard's tab a radio is far too
    ui['access-text'].textContent = session.refusal(f.about_type, f).message;
  }
  // look-build-3: with control and nothing wrong, the note on control takes no room: "You have control" in the strip on
  // top opens it, with its keys. Any other access shows the note by itself, as before.
  // S.dock (strip.js) marks the page held.
  function openNote(on) { document.body.classList.toggle('ctl-open', on); $('dash-ctl').setAttribute('aria-expanded', String(on)); }
  $('dash-ctl').onclick = () => openNote(!document.body.classList.contains('ctl-open'));
  // Inside another program there is no strip on top: the key that opens the note is in the bar below
  if (window.PmrLook && window.PmrLook.page) window.PmrLook.page.told(() => { const foot = document.querySelector('.dash-foot'), k = $('dash-ctl'); if (window.PmrLook.page.held() && foot && k.parentNode !== foot) {
    foot.append(k);
    // on a phone's width there is no bar like that: the lock stands beside the transmit key, which is on every page
    const phone = window.matchMedia('(max-width: 40rem)'), put = () => (phone.matches ? document.querySelector('.ptt-row') : foot).append($('tx-lock'));
    put(); phone.addEventListener('change', put);
  } });
  // The radio's own TX lock, on every page: what it says, and a key that turns it. Shown where this page may transmit.
  // Off asks for a second tap within 3 s, as Settings asks before a TX row.
  let locked = null, sure = 0, sureAt = 0;
  function lockIs(f) {
    if (f && f.item !== TX_LOCK) return;
    clearTimeout(sure); sure = 0;
    locked = f ? !!f.value : null;
    const k = $('tx-lock');
    k.hidden = locked === null || !session || !session.has(O.Cap.PTT);
    k.textContent = locked ? 'TX lock on' : 'TX lock off';
    k.setAttribute('aria-pressed', String(!!locked));
    k.disabled = !control();
  }
  function askLock() {
    const s = session;
    if (!s || !s.connected || !s.has(O.Cap.PTT)) return lockIs(null);
    s.request(O.T.SET_GET, { item: TX_LOCK }, [O.T.SETTING]).then(f => { if (s === session) lockIs(f); }).catch(() => { if (s === session) lockIs(null); });
  }
  $('tx-lock').onclick = () => {
    const s = session, value = locked ? 0 : 1;
    if (!s || locked === null || (!value && sure && Date.now() - sureAt < 500)) return;   // a double tap is one tap
    if (!value && !sure) {
      sureAt = Date.now();
      $('tx-lock').textContent = 'Tap again: TX lock off';
      sure = setTimeout(() => { if (locked !== null) lockIs({ item: TX_LOCK, value: +locked }); }, 3000);
      return;
    }
    // On: what is sent ends first, as the radio takes no TX row while it sends. A send that this page doesn't know of shows as BUSY.
    let stopped = false, more = value ? 5 : 0;
    const stop = () => { if (!stopped) { stopped = true; oneStop(); } };
    if (value && txHub.current()) stop();
    const set = () => s.request(O.T.SET_VALUE, { item: TX_LOCK, value }, [O.T.SETTING]).then(f => { if (s === session) lockIs(f); }).catch(e => {
      if (s !== session) return;
      if (more-- > 0 && e.code === O.Err.BUSY) { stop(); setTimeout(() => { if (s === session) set(); }, 300); return; }
      lockIs({ item: TX_LOCK, value: +!!locked });
      say('TX lock was not changed: ' + (e.message || e));
    });
    set();
  };
  function showAccess({ access, reason, wait }) {
    ui.access.hidden = access === O.Access.CONTROL;
    ui.ask.hidden = access !== O.Access.LISTEN;
    ui.giveback.hidden = access !== O.Access.CONTROL;
    const why = reason ? ' (' + O.ACCESS_REASONS[reason] + ')' : '';
    if (access === O.Access.LISTEN) ui['access-text'].textContent = 'Listen only' + why + '. You can watch and listen, but not tune or transmit until the radio allows it.';
    if (access === O.Access.WAITING) ui['access-text'].textContent = demo
      ? 'Waiting for the radio to accept. Answer on the demo radio’s screen below.'
      : 'Waiting for the radio to accept. Answer the prompt on the radio’s own screen.';
    if (access === O.Access.CONTROL) {
      const sends = session.has(O.Cap.PTT);   // a page that may only listen and tune says so, and nothing about control
      $('dash-ctl').textContent = sends || wholeDash() ? 'You have control' : 'Listen and tune';
      ui['ptt-why'].textContent = inDash && !sends ? LATER : sends ? 'You have control.' : 'Listen and tune.';
      ui.giveback.hidden = false; ui.access.hidden = false;
      ui['access-text'].textContent = sends ? 'You have control of the radio.' : 'You can listen and tune here. This page can’t transmit.';
    }
    if (access !== O.Access.CONTROL) { releasePtt(); cwStop(); }
    askLock();
    talks();
    if (session && session.t.far && window.pmrHome) window.pmrHome.count({ access, reason, wait });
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
  function showModeWhy() {   // app-mode-demo: why the Mode list is shut, beside it and on hover
    const why = S.modeWhy({ connected: !!(session && session.connected), access: session && session.access });
    $('mode-why').textContent = why;
    ui.mode.title = why;
  }
  function enableControls() {
    const on = control();
    showModeWhy();
    for (const el of [ui.freq, ui.mode, ui.sideband, ui.filter, ui.power, ui.up, ui.down]) el.disabled = !on;
    if (session && session.t.far) ui.power.disabled = true;   // the power is set at home
    if (ui.sideband.options.length < 2) ui.sideband.disabled = true;   // AM and FM: no sideband to pick
    S.dock(document.body, on); if (!on) openNote(false);   // app-strip: the notices folded while control is held
    S.refresh(document);   // nav-strip: the phone's Mode, Filter and Power buttons show what the controls hold
    ui.ptt.disabled = !(on && session.has(O.Cap.PTT)) && !txHub.sending();   // the one stop needs no control
    for (const k in rxEl) if (rxEl[k].input) rxEl[k].input.disabled = !(on && rxMay(k));   // ctl-rx
    cwEnable();
    if (window.PmrScreen && state) window.PmrScreen.state(state);   // dash-screen: the dial, VFO, split and status line
  }
  function showState() {
    if (!state) return;
    if (document.activeElement !== ui.freq) ui.freq.value = fmtHz(state.rx_hz);
    ui.txfreq.textContent = state.tx_hz !== state.rx_hz ? 'TX ' + fmtHz(state.tx_hz) : '';
    showVfo();
    if (state.mode !== rowAt) readRow();
    showMode();
    const list = (FILTERS[state.mode] || []).slice();
    if (!list.includes(state.filter_hz)) list.push(state.filter_hz);
    list.sort((a, b) => a - b);
    ui.filter.replaceChildren(...list.map(hz => new Option(hz >= 1000 ? (hz / 1000) + ' kHz' : hz + ' Hz', hz)));
    ui.filter.value = state.filter_hz;
    powerSteps = state.power_step > 0; // power-steps: the PMR-171's step 1-30, never watts
    const pl = document.getElementById('power-label'), pn = document.getElementById('power-note');
    const inWatts = powerSteps && session && session.has2(O.Cap2.WATTS), view = inWatts ? O.wattsView(state, powerBy === 1, state.mode === 5) : null; // watts-app
    powerWatts = !!view && !view.steps;
    if (inWatts && powerAsked !== session) askPowerBy();
    if (pn) { pn.textContent = [powerNo.of === session ? powerNo.why : '', view ? view.note : ''].filter(Boolean).join(' '); pn.hidden = !pn.textContent; }
    const plo = document.getElementById('power-low');
    if (plo) { plo.textContent = view ? view.low : ''; plo.hidden = !plo.textContent; }
    if (view && !view.steps) {
      if (pl) pl.textContent = view.label;
      ui.power.min = view.min; ui.power.max = view.max; ui.power.step = 'any';
      if (document.activeElement !== ui.power) ui.power.value = view.value;
      ui.power.style.color = '';
      enableControls();
      return;
    }
    if (pl) pl.textContent = powerSteps ? 'Power step, 1-' + O.stepTop(state, state.mode === 5) : 'Power, W';
    ui.power.min = powerSteps ? 1 : 0.1; ui.power.max = powerSteps ? O.stepTop(state, state.mode === 5) : 20; ui.power.step = powerSteps ? 1 : 0.5;
    if (document.activeElement !== ui.power) ui.power.value = powerSteps ? String(state.power_step) : (state.power_dw / 10).toFixed(1);
    ui.power.style.color = powerSteps && O.powerStepRed(state.power_step, O.stepStock(state)) ? 'var(--tx)' : ''; // steps-30: red above the stock's top, as the radio draws it
    enableControls();
  }
  // watts-app: the radio's row "Power set by" says whether the box holds watts or steps; a radio without it: watts
  let powerBy = 0, powerAsked = null;
  function askPowerBy() {
    const s = powerAsked = session;
    powerBy = 0;
    s.request(O.T.SET_GET, { item: O.POWER_BY }, [O.T.SETTING]).then(f => { if (s === session) powerByIs(f); }, () => {});
  }
  function powerByIs(f) { if (f.item === O.POWER_BY && powerBy !== f.value) { powerBy = f.value; if (state) showState(); } }
  // Settings go one request at a time; a newer wish replaces an older one still waiting.
  // fix-364b: the status line says why the radio runs at a higher power step than the page, or a program on the
  // rigctld server, asked for; the next step taken as asked replaces that line.
  let powerSaid = '';
  function sayPower(asked, st) {
    if (!asked || !(asked.power_step > 0)) return;
    const why = O.powerWhy(asked, st);
    if (why) say(why);
    else if (powerSaid && ui.status.textContent === powerSaid) say('Power step ' + st.power_step + '.');
    powerSaid = why || '';
  }
  let stepDown = 0; // fix-364c: the step the power box's arrows went down to, 0 for a typed one
  let powerWatts = false; // watts-app: the power box holds watts, not steps
  let powerNo = {}; // watts-join: why the box's last figure wasn't sent, on which session, till the next setting sent
  function setState(fields) {
    powerNo = {};
    if (!control()) return;
    if (fields.by && wanted && wanted.by === O.By.KEY && wanted.rx_hz !== undefined) fields = Object.assign({}, fields, { by: O.By.KEY });   // app-hand: a dial step on a typed frequency not sent yet
    wanted = Object.assign(wanted || {}, fields);
    if (busy) return;
    busy = true;
    const go = async () => {
      while (wanted && session) {
        const f = wanted; wanted = null;
        // app-hand: the dial into another band is a typed frequency there: the band's own side and memory. Asked here, by where
        // the radio is now, so a band only passed while the last set was on its way counts for nothing
        if (f.by === O.By.DIAL && state && window.OprotoSpots && window.OprotoSpots.entersBand(state.rx_hz, f.rx_hz)) f.by = O.By.KEY;
        try { state = await session.setState(f); showState(); sayPower(f, state);
          const low = O.stepLowest(stepDown, f, state);
          if (f.power_step && !(wanted && wanted.power_step)) stepDown = 0; // fix-364d: a newer press waiting keeps its own
          if (low && !(wanted && wanted.power_step)) wanted = Object.assign({ power_step: 1 }, wanted);
        } catch (e) { say(f.power_dw && e.code === O.Err.BAD_VALUE ? O.wattsText(f.power_dw) + ' refused: over the radio\'s watt protection or 20 W, under 15 W for FM on 10 m, or a tune is running.' : e.message); showState(); }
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
    setState({ rx_hz: hz, by: O.By.DIAL });
  }
  function parseFreq(text) {
    const n = parseFloat(text.replace(/[^\d.]/g, (c, i, all) => (c === '.' && all.indexOf('.') === i ? '.' : '')));
    if (!(n > 0)) return null;
    return Math.round(n < 1000 ? n * 1e6 : n < 1e6 ? n * 1e3 : n);
  }
  ui.freq.addEventListener('keydown', e => {
    if (e.key === 'Enter') { const hz = parseFreq(ui.freq.value); if (hz) setState({ rx_hz: hz, by: O.By.KEY }); else say('Type a frequency in MHz (7.074) or kHz (7074).'); ui.freq.blur(); }
    if (e.key === 'Escape') { ui.freq.blur(); }
    e.stopPropagation();
  });
  ui.freq.addEventListener('focus', () => ui.freq.select());
  ui.freq.addEventListener('blur', showState);
  ui.filter.onchange = () => setState({ filter_hz: +ui.filter.value });
  // ctl-vfo: A/B, A=B, split, RIT and XIT by VFO_CTL (cap bit 21), as the radio's own keys; STATE answers, and the
  // controls show what it says, after a refusal too
  const vfoEl = id => document.getElementById(id);
  const rxKey = window.OprotoVfo ? new window.OprotoVfo.RxKey() : null;   // the front panel's R/X: the offsets last on, this link's
  function showVfo(all) {   // all: the box being typed in too, once the radio has answered it
    const row = vfoEl('vfo-row'), V = window.OprotoVfo;
    if (!row || !V) return;
    row.hidden = !(session && session.has(O.Cap.VFO));
    const v = V.view(state);
    rxKey.see(state);
    vfoEl('vfo-now').textContent = V.summary(state);
    vfoEl('vfo-split').setAttribute('aria-pressed', String(v.split));
    for (const [id, hz] of [['vfo-rit', v.rit], ['vfo-xit', v.xit]]) if (all || document.activeElement !== vfoEl(id)) vfoEl(id).value = String(hz);
    for (const e of row.querySelectorAll('button, input')) e.disabled = !control();
  }
  async function vfo(what, value) {
    const V = window.OprotoVfo;
    if (!V || !session || !control()) return false;
    while (busy) await new Promise(r => setTimeout(r, 20));   // a frequency still going out belongs to the VFO it was tuned on
    if (!session || !control()) return false;
    busy = true;   // and one tuned from here on waits for the answer: it is reckoned from a dial that may be the other VFO's
    let ok = false;
    if (rxKey) rxKey.mine = what === 'rit' || what === 'xit';   // either may turn XIT off: this page's doing, until the answer is shown
    try { state = await session.vfo(V.request(what, value)); ok = true; } catch (e) { say(e.message); }
    busy = false;
    if (what === 'swap' && wanted) delete wanted.rx_hz;
    if (wanted && (!session || !control() || !Object.keys(wanted).length)) wanted = null;
    if (wanted) setState({});
    showState(); showVfo(true);
    if (rxKey) rxKey.mine = false;
    return ok;
  }
  if (vfoEl('vfo-row')) {
    vfoEl('vfo-swap').onclick = () => vfo('swap');
    vfoEl('vfo-copy').onclick = () => vfo('copy');
    vfoEl('vfo-split').onclick = () => vfo('split', !window.OprotoVfo.view(state).split);
    for (const what of ['rit', 'xit']) vfoEl('vfo-' + what).onchange = async e => { const hz = e.target.value; if (await vfo(what, hz)) rxKey.typed(what, hz); };
  }
  // The front panel's A/B and SPLIT keys (settings-ui.js), on a radio with VFO_CTL
  window.pmrVfo = name => (name === 'AB' ? vfo('swap') : vfo('split', !window.OprotoVfo.view(state).split));
  // Its R/X and point keys. R/X held opens the boxes, as the radio's opens its RIT and XIT panel.
  function rxBoxes() {
    if (window.PmrStrip && window.PmrStrip.wired) window.PmrStrip.wired.show('freq');
    vfoEl('vfo-rit').focus(); vfoEl('vfo-rit').select();
    return 'RIT and XIT: type an offset in Hz.';
  }
  async function rxPress() {
    const to = rxKey.next(state);
    if (!to) { rxBoxes(); return 'No RIT or XIT offset yet: type one in Hz.'; }
    if (!(await vfo(to.what, to.value))) throw new Error(ui.status.textContent || 'no answer');
    return window.OprotoVfo.rxText(state) + '.';
  }
  let rxLast = Promise.resolve();   // one press at a time: each is reckoned from the answer to the one before
  window.pmrAppKeys = Object.assign(window.pmrAppKeys || {}, {
    RX: { cap: O.Cap.VFO, press: () => { const p = rxLast.then(rxPress); rxLast = p.catch(() => null); return p; }, hold: rxBoxes },
    '.': { press: () => (window.PmrScreen && window.PmrScreen.wired && window.PmrScreen.wired.point()
      ? 'Point typed in the app\'s frequency box.' : 'Ask for control first: a frequency can\'t be typed yet.') },
  });
  let arrows = false; // fix-364c: the box's last change came from its arrows or the arrow keys, not from typing, a paste or a delete
  ui.power.addEventListener('input', e => { arrows = !/^(insertText|insertComp|insertFrom|delete)/.test(e.inputType || ''); });
  ui.power.onchange = () => {
    if (powerWatts || powerSteps) { // watts-app, power-steps, steps-30
      const fm = state.mode === 5, p = O.powerTyped(ui.power.value, powerWatts, O.stepTop(state, fm));
      if (p.why) { // watts-join: the power in use goes back in the box, which showState leaves alone while it has the focus
        powerNo = { why: p.why, of: session };
        ui.power.value = powerWatts ? O.wattsView(state, false, fm).value : String(state.power_step);
        showState();
        return;
      }
      if (!powerWatts) stepDown = arrows && p.fields.power_step < state.power_step ? p.fields.power_step : 0;
      setState(p.fields);
      return;
    }
    const w = parseFloat(ui.power.value); if (w > 0) setState({ power_dw: Math.round(w * 10) });
  };
  // rigctl.js: other programs through the app's rigctld server, keyed through the same PTT path as the button
  window.pmrRig = { session: () => session, control: () => !!control(), sayPower,
    ptt: on => { if (on) { pressPtt(); pttClient = true; } else releasePtt(); return !!(session && session.keep.held) === on; },
    stop: () => { const sent = !!session && session.pttStop(); releasePtt(); return sent; } };   // a program's own unkey: the radio is told even when no key-up is held here
  window.pmrTune = { may: () => !!control(), set: f => setState(Object.assign({ by: O.By.KEY }, f)), now: () => (state ? { hz: state.rx_hz, mode: state.mode } : null) };   // spots and tune links (spots-ui.js): only with control, never PTT
  ui.up.onclick = () => tune(1);
  ui.down.onclick = () => tune(-1);

  // --- meters -------------------------------------------------------------------------------------------
  function showMeters(m) {
    const dbm = m.signal_dbm_x10 / 10;
    put(ui['m-sig'], dbm.toFixed(1) + ' dBm');
    ui['m-bar'].value = Math.max(0, Math.min(100, (dbm + 130) * 100 / 90));
    put(ui['m-fwd'], (m.fwd_dw / 10).toFixed(1) + ' W');
    put(ui['m-swr'], m.swr_x100 ? (m.swr_x100 / 100).toFixed(2) : '–');
    put(ui['m-bat'], (m.battery_mv / 1000).toFixed(2) + ' V');
    put(ui['m-pa'], (m.pa_temp_x10 / 10).toFixed(1) + ' °C');
    if (window.pmrKeys) window.pmrKeys.meters(m);
    if (window.PmrScreen) window.PmrScreen.meters(m);   // dash-screen: the S-meter, Forward and SWR, the battery
  }

  // power-limit: the TX panel, filled from TX_STATE while keyed; hidden 1 s after the last one
  let txStateTimer = 0;
  function showTxState(f) {
    const t = ui['tx-state'];
    t.replaceChildren(...O.txStateRows(f).map(([k, v]) => {
      const tr = document.createElement('tr'), th = document.createElement('th'), td = document.createElement('td');
      th.textContent = k; td.textContent = v; tr.append(th, td); return tr;
    }));
    t.hidden = false;
    clearTimeout(txStateTimer);
    txStateTimer = setTimeout(() => { t.hidden = true; txHub.unkeyed(); }, 1000);
  }

  // --- spectrum and waterfall ----------------------------------------------------------------------------
  const css = name => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  // Waterfall colours: from near black through the dial-lamp amber to a pale filament white, by day too.
  const LAMP = [[0, '#120f0c'], [0.35, '#46220a'], [0.65, '#d6801e'], [0.85, '#f8c468'], [1, '#fff6e2']];
  let tape = null;
  const lookNow = () => window.PmrLook.now().fall;
  let fall = null, offMiddle = 0, sameFor = 0, tunedAt = -1e9, middle = 0, heardAt = 0;
  // What the picture shows: span Hz (0: as wide as it starts) and how far its middle is off the dial. With the radio's I/Q (iq.js)
  // it starts 24 kHz wide with the dial in the middle, all of it real; without, as wide as the radio's points.
  const WIDE = 24000, LEAST = 3000, seen = { span: 0, off: 0 };
  const iqHub = () => (window.PmrIq && session ? window.PmrIq.link(session) : null), fineNow = () => { const h = iqHub(); return h && fall && fall.f ? h : null; };
  function lookAt(f) {   // the middle and the span, inside what the radio sends
    const h = fineNow(), whole = h ? 48000 : f.span_hz, half = whole / 2, mid = h ? h.centre : f.centre_hz, span = Math.max(LEAST, Math.min(whole, seen.span || (iqHub() ? WIDE : whole)));   // while it sends the radio's own points fill in, as wide as before
    const dial = (state && performance.now() - tunedAt < 400 ? state.rx_hz : state && sameFor <= 10 ? f.centre_hz - offMiddle : state ? state.rx_hz : f.centre_hz) + offMiddle;
    return { span, centre: window.PmrZoom ? window.PmrZoom.inside(dial + seen.off, span, mid + (h && performance.now() - tunedAt < 400 && state ? state.rx_hz - heardAt : 0), half) : dial };
  }
  const wide = () => window.PmrFall.box(ui.waterfall).clientWidth; let marksAt = '';
  // Spots stand over the picture: they move with it while it glides to a new frequency.
  const marksFollow = () => { if (tape) tape.tick(); const to = middle ? 'translateX(' + (fall.x(middle) - wide() / 2).toFixed(1) + 'px)' : marksAt; if (to !== marksAt) $('wf-marks').style.transform = marksAt = to; };
  // Tuned here or on the radio: the picture moves at once, the frames for it come a moment later.
  function retuned(was) {
    if (!fall || !was || state.rx_hz === was.rx_hz) return;
    if (Math.abs(seen.off) > (seen.span || WIDE) / 2) seen.off = 0;   // the dial was off the picture: back to it
    tunedAt = performance.now(); sameFor = 0; if (spectrum) fall.view(lookAt(spectrum).centre);
  }
  function drawSpectrum(f) {
    if (!fall) {
      if (!window.PmrFall) return;
      fall = new window.PmrFall.Fall({ falls: ui.waterfall, trace: ui.spectrum, look: lookNow(), tint: false, moved: marksFollow, fine: iqHub, scale: db => db + (spectrum && spectrum.scale & O.SCALE_DBM ? ' dBm' : ' dBFS') });
      ui.waterfall.fall = fall;   // to look at from a test or the console, as the audio pages' are
      new MutationObserver(() => fall.look(lookNow())).observe(document.documentElement, { attributes: true, attributeFilter: ['data-look', 'data-colour', 'style'] });
    }
    const fresh = performance.now() - tunedAt < 400;
    sameFor = f.centre_hz === heardAt + offMiddle ? sameFor + 1 : 0; if (state) heardAt = f.centre_hz - offMiddle;
    if (state && !fresh && sameFor > 10 && Math.abs(f.centre_hz - state.rx_hz) < f.span_hz / 2) { offMiddle = f.centre_hz - state.rx_hz; heardAt = state.rx_hz; }   // the points' middle beside the dial: half a bin, and the CW offset
    const { centre, span } = lookAt(f); fall.view(centre, span); middle = centre;
    if (state) {   // the receive passband
      const at = state.rx_hz + (Math.abs(offMiddle) < f.span_hz / 2 ? 0 : offMiddle) - centre, bw = state.filter_hz, up = state.mode === 1 || state.mode === 7, low = state.mode === 0 || state.mode === 6;
      fall.band({ lo: at - (up ? 0 : low ? bw : bw / 2), hi: at + (up ? bw : low ? 0 : bw / 2), tune: at });
    }
    fall.push({ centre: f.centre_hz, span: f.span_hz, points: f.points, floor: f.floor_dbm_x10 / 10, step: f.step_x10 / 10 || 1 });
    marksFollow();
    put(ui.lo, fmtHz(Math.round(centre - span / 2)));
    put(ui.span, kHz(Math.round(span / 100) * 100) + ' wide');
    put(ui.hi, fmtHz(Math.round(centre + span / 2)));
    if (window.pmrMarks) window.pmrMarks.frame({ centre_hz: Math.round(centre), span_hz: Math.round(span) });
  }
  // Hands on it (zoom.js): sideways tunes, two fingers or the wheel zoom about where they are, a tap tunes there.
  const nearest = (hz, step) => Math.round(hz / step) * step, dialNow = () => state.rx_hz + offMiddle;
  let dragFrom = null;
  function zoomTo(span, x, hz) {
    if (!fall || !spectrum || !state) return;
    seen.span = Math.max(LEAST, Math.min(fineNow() ? 48000 : spectrum.span_hz, span)); seen.off = window.PmrZoom.centreFor(hz, x, ui.waterfall.clientWidth, seen.span) - dialNow();
    const l = lookAt(spectrum); seen.off = l.centre - dialNow(); fall.view(l.centre, l.span); middle = l.centre;
  }
  function dragBy(hz, done) {
    if (!state || !control()) dragFrom = 0; else if (dragFrom === null) dragFrom = state.rx_hz;   // 0: control went during it, and it tunes no more
    const from = dragFrom, to = nearest(from + hz, fall.span > 12000 ? 100 : 10); if (done) dragFrom = null; if (!from || (to === state.rx_hz && !wanted)) return;
    tunedAt = performance.now(); sameFor = 0; fall.view(to + offMiddle + seen.off); setState({ rx_hz: to, by: O.By.DIAL });
  }
  function tapAt(x) {
    if (!spectrum || !fall || !control()) return; const least = fall.span > 12000 ? 1000 : fall.span > 6000 ? 100 : 10;
    seen.off = 0; setState({ rx_hz: nearest(fall.hz(x) - (Math.abs(offMiddle) < 60 ? 0 : offMiddle), Math.min(+ui.step.value, least)), by: O.By.DIAL });
  }
  const hands = window.PmrZoom ? new window.PmrZoom.Hand({ span: () => (fall ? fall.wide : WIDE), hz: x => fall.hz(x), width: () => ui.waterfall.clientWidth, zoom: zoomTo, drag: dragBy, tap: tapAt }) : null;
  if (hands) { hands.listen(ui.spectrum); hands.listen(ui.waterfall); }
  // The tuning tape (tape.js): the same drag, tap and step as the waterfall and the dial, so the same rules
  if (window.PmrTape) {
    tape = new window.PmrTape.Tape($('tape'), { view: () => (fall && spectrum && state && wide() ? { x: hz => fall.x(hz), hz: x => fall.hz(x), wide: fall.wide,
      dial: state.rx_hz + (Math.abs(offMiddle) < spectrum.span_hz / 2 ? 0 : offMiddle) } : null),
    drag: dragBy, tap: tapAt, tune, may: () => !!(state && control()), step: () => ui.step.selectedOptions[0].textContent,
    home() { if (!fall || !spectrum || !state) return; seen.off = 0; const l = lookAt(spectrum); fall.view(l.centre, l.span); middle = l.centre; } });
    tape.draw(); ui.step.addEventListener('change', () => tape.draw()); setInterval(() => { if (!document.hidden) tape.tick(); }, 250);
    new MutationObserver(() => tape.look()).observe(document.documentElement, { attributes: true, attributeFilter: ['data-look', 'data-colour', 'style'] });
    if (document.fonts) document.fonts.ready.then(() => tape.look());
  }
  function zoomKey(k) {   // + and -, about the pointer or the dial; 0 as it started
    if (!fall || !spectrum || !state || !ui.waterfall.clientWidth) return false;
    if (k === '0') { seen.span = seen.off = 0; const l = lookAt(spectrum); fall.view(l.centre, l.span); middle = l.centre; return true; }
    const x = hands && hands.over !== undefined ? hands.over : Math.max(0, Math.min(ui.waterfall.clientWidth, fall.x(state.rx_hz))); zoomTo(fall.wide * (k === '-' ? 1.5 : 1 / 1.5), x, fall.hz(x)); return true;
  }
  window.pmrZoom = zoomKey;   // the sheet of the small key on the tape (facekeys-ui.js)
  let resizeTimer = 0;
  window.addEventListener('resize', () => { clearTimeout(resizeTimer); resizeTimer = setTimeout(() => { if (session && session.connected && session.has(O.Cap.SPECTRUM)) subscribeSpectrum().catch(() => {}); }, 400); });

  // --- PTT ------------------------------------------------------------------------------------------------
  // The keep-alive ticks from a worker: a hidden tab slows page timers to once a second (§6.3).
  function startTicker() {
    if (ticker) return;
    const tick = () => {
      const s = session, held = s && s.keep.held;
      if (s) s.pttTick();
      if (held && !s.keep.held) { pttHeld = null; txHub.report('ptt', false); }   // it came a second late and let go
    };
    if (inDash) {   // no worker from a blob: address there, and nothing to hold: PING may come late
      const t = setInterval(tick, 250);
      ticker = { stop: () => clearInterval(t) };
      return;
    }
    try {
      const src = 'let t = setInterval(() => postMessage(0), 50); onmessage = () => clearInterval(t);';
      const url = URL.createObjectURL(new Blob([src], { type: 'text/javascript' }));
      const wk = new Worker(url);
      URL.revokeObjectURL(url);
      wk.onmessage = tick;
      ticker = { stop: () => wk.terminate() };
    } catch (e) {
      const t = setInterval(tick, 50);
      ticker = { stop: () => clearInterval(t) };
    }
  }
  let pttClient = false; // a rigctld program keyed (web/rigctl.js): leaving the page doesn't unkey it
  function stopTicker() { if (ticker) { ticker.stop(); ticker = null; } }
  // nav-stop: the button is the one stop (txstop.js). Every sender reports there; while any sends the button is red,
  // names it and stops it on a click or Esc. Held PTT still stops on release.
  const txHub = window.pmrTxStop;
  function showPttButton() {
    const on = txHub.sending();
    ui.ptt.classList.toggle('on', on);
    ui.ptt.setAttribute('aria-pressed', String(on));
    ui.ptt.textContent = txHub.label();
    if (on) ui.ptt.disabled = false;
    else if (session) ui.ptt.disabled = !(control() && session.has(O.Cap.PTT));
    if (on && !txHub.asked.size) stopNote = '';   // a new send: the note was the last Stop's
    const said = txHub.take();
    if (said) stopSay(said);
  }
  // The Stop's own line, and what it did to the APRS beacon after it: PTT off's answer doesn't write over them (showPtt)
  let stopLine = '', stopNote = '', stopNo = 0;
  const stopShown = () => [stopLine, stopNote].filter(Boolean).join(' ');
  function stopSay(line) { stopLine = line; ui['ptt-why'].textContent = stopShown(); }
  // false: PTT_STATE tells of a key-up that isn't this page's, but another program's or Dashboard's
  function ownPtt() { return !session || !session.keep || session.keep.held; }
  txHub.listen(showPttButton).source('ptt', () => { if (!ownPtt()) return session.connected && session.stopAny(); releasePtt(); return true; });
  txHub.link = () => session;   // stop-takes-back: a start still waiting in the session's queue counts, and the stop takes it back
  txHub.source('remote', () => !!(session && session.connected) && session.stopAny());   // what this page didn't start
  function oneStop() { stopLine = stopNote = ''; stopNo++; txHub.stop(); releasePtt(); }
  // Every Stop sends the text clear for target 1 too: a CW beacon just switched on, or A-CALL in its pause between two
  // calls, keys the radio next and shows the page nothing yet. It leaves queued RTTY, PSK and Olivia text alone.
  txHub.also(() => { if (session && session.connected && session.has(O.Cap.TEXT_SEND) && !txHub.radioKeyed) session.send(O.T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }); });
  // A Stop that ends or cancels something switches the APRS beacon's setting off, as it does JS8's automatic replies:
  // nothing goes out by itself after it. Esc with nothing sending, waiting or keyed changes no setting. Asked and switched
  // off in one go, so a slow radio does both; the page says how often it was on.
  const APRS_BEACON = 0x4220;
  txHub.also(ends => {
    const s = session, n = stopNo, ctl = control();
    if (!ends || !s || !s.connected || !s.has(O.Cap.SETTINGS)) return;
    const ask = (type, f, more = 3) => s.requestNow(type, f, [O.T.SETTING]).then(r => ({ value: r.value, again: more < 3 }), e => {   // busy: past what the radio reads in one pass
      const busy = e.code === O.Err.BUSY;
      return busy && more && n === stopNo ? ask(type, f, more - 1) : { refused: e.code !== undefined && !busy, lost: busy || e.code === undefined };
    });
    Promise.all([ask(O.T.SET_GET, { item: APRS_BEACON }), ctl ? ask(O.T.SET_VALUE, { item: APRS_BEACON, value: 0 }) : { refused: true }]).then(([was, off]) => {
      if (session !== s || !s.connected || n !== stopNo || was.refused) return;   // refused: no such setting on this radio
      if (was.value === 0 && !(was.again && off.value === 0)) return;   // off already; asked again, it may read the off just sent
      const every = was.value ? 'every ' + (was.value === 1 ? 'minute' : was.value + ' minutes') : '';
      if (off.value === 0) stopNote = every ? 'APRS beacon off, it was ' + every + '.' : 'The APRS beacon is off.';
      else if (was.lost) stopNote = 'The radio did not answer: check that its APRS beacon is off.';
      else stopNote = 'The APRS beacon is still on, ' + every + ': ' + (ctl ? '' : 'ask for control and switch it off in Settings, or ') + 'switch it off on the radio.';
      stopSay(stopLine);
    });
  });
  // a press while something other than held PTT sends is a stop, never a key-up. The CW queue's end by the page's clock
  // reaches the hub only on its 50 ms timer, so it is read again first: a send that has just ended is not stopped.
  function stopFirst() { cwShowQueue(); const c = txHub.current(); if (!c || (c.id === 'ptt' && ownPtt())) return false; oneStop(); return true; }
  function pressPtt() {
    pttClient = false;
    if (!control() || !session.pttOn()) return;
    startTicker();
    stopLine = stopNote = '';
    ui['ptt-why'].textContent = 'Asking the radio to transmit...';
  }
  let pttHeld = null;   // the PTT key held now and its pointer ({ b, id }), until let go
  function releasePtt() {
    pttClient = false;
    pttHeld = null;
    const own = ownPtt();
    if (session) session.pttOff();
    if (own) txHub.report('ptt', false);   // another's key-up ends when the radio says so
  }
  function showPtt(p) {
    txHub.report('ptt', !!p.on);
    if (p.on) ui['ptt-why'].textContent = 'On the air at ' + (state ? fmtHz(state.tx_hz) : '') + '.';
    else if (p.reason || !stopShown() || ui['ptt-why'].textContent !== stopShown()) {
      ui['ptt-why'].textContent = p.reason ? 'Not transmitting: ' + O.PTT_REASONS[p.reason] + (p.txcheck ? ' (' + O.txCheckText(p.txcheck) + ').' : '.') : 'Not transmitting.';
    }
  }
  // Esc from any box; Space or Enter on #ptt or the panel's PTT key only ever stops what sends, and never keys
  const pttKeys = PmrTxStop.keys(document, ui.ptt, { stop: oneStop, stopFirst });
  const keyWent = PmrTxStop.lostKey(document);
  // #ptt and the front panel's PTT key (settings-ui.js, by window.pmrPtt.bind) on the one path: the main button only; a
  // press while another send is on is its stop; else the pointer is held and pressPtt asks, refused as it refuses.
  function bindPtt(b) {
    pttKeys.add(b);
    const hold = e => { b.setPointerCapture(e.pointerId); pttHeld = { b, id: e.pointerId }; pressPtt(); e.preventDefault(); };
    b.addEventListener('pointerdown', e => { if (e.button !== 0) return; if (stopFirst()) { e.preventDefault(); return; } hold(e); });
    // The web view that never saw the mouse's button let go (another page of Dashboard's came over it), or has another button
    // down, tells the next press as a move with that button's number, and its end too. A move alone has no number (-1).
    // The hold that was cut off so still has the pointer (its capture): a press anywhere in the page comes here, and counts on the key alone.
    const over = e => { const t = document.elementFromPoint(e.clientX, e.clientY); return !!t && b.contains(t); };
    b.addEventListener('pointermove', e => { if (e.button !== 0) return; if (!(e.buttons & 1)) pttPointerEnd(e); else if (!pttHeld && over(e) && !stopFirst()) hold(e); });
    for (const ev of ['pointerup', 'pointercancel', 'lostpointercapture']) b.addEventListener(ev, releasePtt);
    b.addEventListener('contextmenu', e => e.preventDefault());
  }
  // A redraw (the 40rem change, a connect) takes the panel's keys out of the page: a held PTT key then gets no pointerup
  // or capture loss of its own (the capture's loss goes to the page, the finger lifts over something else). So the panel
  // lets go of a hold of its own PTT key before each redraw (window.pmrPtt.release, settings-ui.js drawPanel and every
  // letGoAll), and the page lets go when the hold's pointer ends anywhere. #ptt is never redrawn: its hold stays.
  function letGoPanelPtt() { if (pttHeld && pttHeld.b !== ui.ptt) releasePtt(); }
  function pttPointerEnd(e) { if (pttHeld && e.pointerId === pttHeld.id) releasePtt(); }
  bindPtt(ui.ptt);
  window.pmrPtt = { bind: bindPtt, release: letGoPanelPtt };
  for (const ev of ['pointerup', 'pointercancel', 'lostpointercapture']) document.addEventListener(ev, pttPointerEnd);
  // Leaving the page ends the page's own PTT. A program's key-up through rigctld goes on, as that program is in
  // front while it keys; the server ends it at the program's unkey or disconnect, after its quiet time with nothing from it (2 min unless changed), or when it stops.
  const leavePage = () => { if (!pttClient) releasePtt(); };
  window.addEventListener('blur', leavePage);
  document.addEventListener('visibilitychange', () => { if (document.hidden) leavePage(); });
  // Dashboard's space bar (design.md, "Pages of your own"): held for 0.25 s it calls ontalk(true), at its end ontalk(false),
  // and counts it as a finger for the connector. A finger coming down on Hold to transmit, by the same path; it starts once
  // each hold, whatever ended it. Not while something has the focus that takes the space as a word or a choice.
  let talking = false;
  function onTalk(on) {
    if (!on) { talking = false; if (pttHeld && pttHeld.talk) releasePtt(); return true; }
    if (talking) return false;
    talking = true;
    if (document.hidden || document.querySelector('dialog[open]')) return false;   // where no finger reaches the key either
    const a = document.activeElement;
    if (a && (a.isContentEditable || /^(TEXTAREA|SELECT)$/.test(a.tagName) || (a.tagName === 'INPUT' && !/^(checkbox|radio|button|submit|range|file)$/.test(a.type)) || /^(listbox|textbox|combobox)$/.test(a.getAttribute('role') || ''))) return false;
    if (pttHeld) return false;   // a finger has the key
    if (stopFirst()) return true;
    pttHeld = { b: ui.ptt, id: null, talk: true };
    pressPtt();
    if (session && session.keep.held) return true;
    pttHeld = null;
    return false;
  }
  function talks() { if (inDash) PageTransport.door().ontalk = wholeDash() && control() && session.has(O.Cap.PTT) ? onTalk : null; }

  // --- keys -----------------------------------------------------------------------------------------------
  document.addEventListener('keydown', e => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const tag = e.target.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;
    const k = e.key;
    if (k === ' ') { if (!PmrTxStop.spaceKeys(e.target)) return; e.preventDefault(); if (e.repeat) return; if (keyWent()) stopSay(PmrTxStop.LOST); else if (session && session.t.whole) stopSay(PmrTxStop.NO_SPACE); else pressPtt(); return; }
    if (k === 'ArrowUp' || k === 'ArrowDown') { e.preventDefault(); tune(k === 'ArrowUp' ? 1 : -1); return; }
    if (k === 'ArrowLeft' || k === 'ArrowRight') {
      e.preventDefault();
      const i = STEPS.indexOf(+ui.step.value) + (k === 'ArrowRight' ? 1 : -1);
      ui.step.value = STEPS[Math.max(0, Math.min(STEPS.length - 1, i))];
      return;
    }
    if ((k === '+' || k === '=' || k === '-' || k === '0') && !e.defaultPrevented && zoomKey(k)) { e.preventDefault(); return; }
    if (!control() && k.toLowerCase() !== 'c') return;
    switch (k.toLowerCase()) {
      case 'm': if (state) setState({ mode: (state.mode + 1) % O.MODES.length, by: O.By.KEY }); break;
      case 'f': { const l = FILTERS[state.mode] || []; if (l.length) setState({ filter_hz: l[(l.indexOf(state.filter_hz) + 1) % l.length] }); break; }
      case 'g': e.preventDefault(); if (!(window.PmrScreen && window.PmrScreen.wired && window.PmrScreen.wired.typeIfShown())) ui.freq.focus(); break;
      case 'c': if (session && session.access === O.Access.LISTEN) session.askControl(); break;
      default: break;
    }
  });
  document.addEventListener('keyup', e => { if (e.key === ' ') { if (PmrTxStop.spaceKeys(e.target)) e.preventDefault(); releasePtt(); } });   // a focused control keeps its own Space press

  // --- channels: protocol 1.1 (CHAN_*), or MEM on a 1.0 radio for a CSV export ------------------------------
  const M = window.OprotoMem, C = window.OprotoChan;
  const ch = {};
  for (const id of ['read', 'write', 'export', 'chirp', 'import', 'backup', 'restore', 'tools', 'show', 'band', 'fmode', 'sort',
    'bulk-k', 'bulk-v', 'bulk', 'up', 'down', 'insert', 'copy', 'to', 'clear', 'why', 'errors', 'plan', 'plan-text', 'plan-list',
    'plan-go', 'plan-cancel', 'table', 'tones']) ch[id] = $('ch-' + id);
  let chStored = [], chWork = [], chProto = null, chInfo = null, chRadio = null, chPending = null;
  const chSel = new Set();
  const HEAD = { name: 'Name', rx_hz: 'RX MHz', tx_hz: 'TX MHz', mode: 'Mode', tx_tone: 'TX tone', rx_tone: 'RX tone', tx_dcs: 'TX DCS',
    rx_dcs: 'RX DCS', power: 'Power', skip: 'Skip', txoff: 'TX off' };
  const chSay = t => { ch.why.textContent = t; };
  const full = () => chProto === '1.1';
  const clone = c => Object.assign({}, c);
  const toneText = t => t ? (t / 10).toFixed(1) : '';
  function toneIn(t) { t = String(t).trim(); if (!t || t === '0') return 0; const v = Math.round(Number(t) * 10); return O.TONES.includes(v) ? v : NaN; }
  const label = c => C.inUse(c) ? (c.name ? c.name + ', ' : '') + M.mhz(c.rx_hz) + ' MHz ' + O.CHAN_MODES[c.mode || 0] : 'empty';
  // sec-fixes-3: a list to check before a write says where a channel transmits too, the old beside the new
  const becomes = (a, b) => { const more = C.changeText(a, b, chInfo); return label(a) + ' becomes ' + label(b) + (more ? ' (' + more + ')' : ''); };
  for (const t of O.TONES) ch.tones.append(new Option((t / 10).toFixed(1)));
  ch.fmode.add(new Option('any', ''));
  O.CHAN_MODES.forEach((m, i) => ch.fmode.add(new Option(m, i)));
  function chErrors(lines) {
    ch.errors.textContent = '';
    for (const t of lines) { const li = document.createElement('li'); li.textContent = t; ch.errors.append(li); }
  }
  function shown(c, k) {
    const used = C.inUse(c);
    if (k === 'name') return c.name || '';
    if (k === 'rx_hz') return used ? M.mhz(c.rx_hz) : '';
    if (k === 'tx_hz') return used && c.tx_hz && c.tx_hz !== c.rx_hz ? M.mhz(c.tx_hz) : '';
    if (k === 'tx_tone' || k === 'rx_tone') return toneText(c[k]);
    return C.dcs(c[k]);
  }
  function field(el, k, i) { el.dataset.k = k; el.disabled = (inDash && !wholeDash()) || !full(); el.setAttribute('aria-label', HEAD[k] + ' of channel ' + i); return el; }
  function rowOf(c, changed) {
    const tr = document.createElement('tr'), i = c.index;
    tr.dataset.i = i;
    tr.className = (C.inUse(c) ? 'used' : 'free') + (changed ? ' changed' : '');
    const sel = document.createElement('input');
    sel.type = 'checkbox'; sel.dataset.k = 'sel'; sel.checked = chSel.has(i); sel.setAttribute('aria-label', 'Select channel ' + i);
    tr.insertCell().append(sel);
    tr.insertCell().textContent = i;
    for (const [k, size, list] of [['name', 10], ['rx_hz', 10], ['tx_hz', 10], ['mode'], ['tx_tone', 5, 'ch-tones'], ['rx_tone', 5, 'ch-tones'],
      ['tx_dcs', 5], ['rx_dcs', 5], ['power'], ['skip'], ['txoff']]) {
      let el;
      if (k === 'mode' || k === 'power') {
        el = document.createElement('select');
        if (k === 'mode') O.CHAN_MODES.forEach((m, n) => el.add(new Option(m, n)));
        else C.powerOptions(chInfo, O.stepTop(state, c.mode === 5 || c.mode === 8)).forEach(([t, n]) => el.add(new Option(t, n))); // chan-steps: steps, or the model's watts
        el.value = k === 'mode' ? (c.mode === undefined ? 5 : c.mode) : C.powerValue(c, chInfo);
      } else if (k === 'skip' || k === 'txoff') {
        el = document.createElement('input'); el.type = 'checkbox'; el.checked = !!((c.flags || 0) & (k === 'skip' ? O.CF_SKIP : O.CF_TX_OFF));
      } else {
        el = document.createElement('input'); el.value = shown(c, k); el.size = size;
        if (list) el.setAttribute('list', list);
        if (k === 'name' && chInfo) el.maxLength = chInfo.name_len;
        if (k.endsWith('hz') || k.endsWith('tone')) el.inputMode = 'decimal';
      }
      const td = tr.insertCell(); td.append(field(el, k, i));
      if (k.endsWith('hz')) td.className = 'hz';
    }
    return tr;
  }
  function chState() {
    const n = C.changed(chStored, chWork).length, edit = full() && chWork.length > 0, used = chWork.some(C.inUse);
    ch.write.disabled = !full() || !n;
    ch.write.textContent = n ? 'Write ' + n + ' change' + (n === 1 ? '' : 's') : 'Write changes';
    for (const b of [ch.bulk, ch.up, ch.down, ch.insert, ch.copy, ch.clear]) b.disabled = !edit || !chSel.size;
    ch.export.disabled = !used;
    ch.chirp.disabled = ch.backup.disabled = !edit || !used;
    ch.import.disabled = ch.restore.disabled = !edit;
    if (window.pmrWorld) window.pmrWorld.count();   // the world's lists: the free places beside the ticks
  }
  function chShow() {
    const body = ch.table.tBodies[0], diff = new Set(C.changed(chStored, chWork).map(c => c.index));
    const by = { inUse: ch.show.value === 'used', band: ch.band.value, mode: ch.fmode.value };
    body.textContent = '';
    for (const c of C.sortBy(C.filter(chWork, by), ch.sort.value)) body.append(rowOf(c, diff.has(c.index)));
    ch.table.hidden = ch.tools.hidden = false;
    chState();
  }
  function chLink(ack) {
    if (!ack) { ch.read.disabled = true; return; }
    chRadio = { model: ack.model, variant: ack.variant };
    let gone = 0;
    if (inDash) {   // the page stays while Dashboard goes to another radio: one radio's channels are never written to the next
      gone = C.changed(chStored, chWork).length;
      chStored = []; chWork = []; chSel.clear(); chErrors([]); chPending = null;
      ch.table.hidden = ch.tools.hidden = ch.plan.hidden = true;
    }
    const chans = session.has(O.Cap.CHANNELS), mems = session.has(O.Cap.MEMORIES);
    ch.read.disabled = !chans && !mems;
    chSay((gone ? gone + (gone === 1 ? ' change' : ' changes') + ' not yet written ' + (gone === 1 ? 'is' : 'are') + ' gone: the connection was lost, and this page can\'t tell whether this is the same radio. ' : '') + (chans ? inDash && !wholeDash() ? 'Read the channels to see them here. They are changed at the radio or in the OpenPMR app.' : 'Read the channels to see and edit them here. Writing to the radio needs control.'
      : mems ? 'This radio’s firmware has no channel messages (protocol 1.1, capability bit 9): you can read its memories and export them as CSV, nothing more.'
        : 'This radio’s firmware has neither channel nor memory messages, so there is nothing to read.'));
  }
  ch.read.addEventListener('click', async () => {
    ch.read.disabled = true;
    chSay('Reading the channels...');
    try {
      const r = await C.readAll(session, i => { if (i % 50 === 0) chSay('Reading memory ' + i + '...'); });
      chProto = r.proto; chInfo = r.info; chStored = r.chans; chWork = r.chans.map(clone); chSel.clear(); chErrors([]);
      ch['bulk-k'].querySelector('option[value="power"]').textContent = C.bulkPowerLabel(chInfo, O.stepTop(state, false));
      chShow();
      const used = chWork.filter(C.inUse).length;
      chSay(inDash && !wholeDash() ? 'Read ' + chWork.length + ' channels, ' + used + ' in use. They are changed at the radio or in the OpenPMR app.' : full() ? 'Read ' + chWork.length + ' channels, ' + used + ' in use. Edit in the table; Write changes sends only what changed.'
        : 'Read ' + chWork.length + ' memories, ' + used + ' in use. This radio’s firmware has no channel messages (protocol 1.1, capability bit 9), so this page can only export them as CSV.');
    } catch (e) { chSay('Could not read the channels: ' + e.message); }
    ch.read.disabled = !(session && session.connected);
  });
  ch.table.tBodies[0].addEventListener('change', e => {
    const el = e.target, tr = el.closest('tr'), i = +tr.dataset.i, k = el.dataset.k;
    if (k === 'sel') { if (el.checked) chSel.add(i); else chSel.delete(i); chState(); return; }
    const c = clone(chWork[i]), v = el.value.trim();
    let bad = '';
    if (k === 'name') {
      if (/[^\x20-\x7e]/.test(el.value)) bad = 'the name takes plain ASCII characters only.'; else c.name = el.value;
    } else if (k === 'rx_hz') {
      const hz = v === '' ? 0 : M.hzOf(v);
      if (v !== '' && !(hz > 0)) bad = 'type the frequency in MHz, such as 146.52.';
      else if (!hz) { c.rx_hz = 0; } else {
        if (!C.inUse(c) || !c.tx_hz || c.tx_hz === c.rx_hz) c.tx_hz = hz;
        if (c.mode === undefined) c.mode = +tr.querySelector('[data-k=mode]').value;
        c.rx_hz = hz;
      }
    } else if (k === 'tx_hz') {
      const hz = v === '' ? c.rx_hz : M.hzOf(v);
      if (!(hz > 0)) bad = 'type the frequency in MHz, such as 146.52.'; else c.tx_hz = hz;
    } else if (k === 'mode') c.mode = +el.value;
    else if (k === 'power') C.setPower(c, el.value, chInfo); // chan-steps, watts-app
    else if (k === 'skip') c.flags = ((c.flags || 0) & ~O.CF_SKIP) | (el.checked ? O.CF_SKIP : 0);
    else if (k === 'txoff') c.flags = ((c.flags || 0) & ~O.CF_TX_OFF) | (el.checked ? O.CF_TX_OFF : 0); // chan-txoff
    else if (k.endsWith('tone')) { const t = toneIn(v); if (Number.isNaN(t)) bad = 'that tone is not in the radio’s 55-tone table.'; else c[k] = t; }
    else { const d = C.dcsOf(v); if (Number.isNaN(d)) bad = 'that is not one of the 104 standard DCS codes, such as D023N.'; else c[k] = d; }
    if (bad) { chSay('Channel ' + i + ': ' + bad); if (el.type !== 'checkbox' && el.tagName === 'INPUT') el.value = shown(chWork[i], k); return; }
    chWork[i] = c;
    const changed = C.changed(chStored, chWork).some(x => x.index === i);
    tr.className = (C.inUse(c) ? 'used' : 'free') + (changed ? ' changed' : '');
    chState();
    chSay(changed ? 'Channel ' + i + ' changed. Write changes sends it to the radio.' : 'Channel ' + i + ' is back to what the radio holds.');
  });
  for (const id of ['show', 'band', 'fmode', 'sort']) ch[id].addEventListener('change', () => { if (chWork.length) chShow(); });
  const picked = () => [...chSel].sort((a, b) => a - b);
  function one() { if (chSel.size === 1) return picked()[0]; chSay('Select one channel for this.'); return -1; }
  for (const [b, d] of [[ch.up, -1], [ch.down, 1]]) b.addEventListener('click', () => {
    const i = one(), to = i + d;
    if (i < 0 || to < 0 || to >= chWork.length) return;
    C.move(chWork, i, to); chSel.clear(); chSel.add(to); chShow();
    chSay('Channel ' + i + ' moved to ' + to + '.');
  });
  ch.insert.addEventListener('click', () => {
    const at = picked()[0];
    try { C.insert(chWork, at); } catch (e) { chSay(e.message); return; }
    chSel.clear(); chShow(); chSay('An empty channel is in at ' + at + '; the ones after it moved down one.');
  });
  ch.copy.addEventListener('click', () => {
    const from = one(), to = Number(ch.to.value);
    if (from < 0) return;
    if (!Number.isInteger(to) || to < 0 || to >= chWork.length || ch.to.value.trim() === '') { chSay('Type the number to copy to, 0 to ' + (chWork.length - 1) + '.'); return; }
    C.copy(chWork, from, to); chShow(); chSay('Channel ' + from + ' copied to ' + to + '.');
  });
  ch.clear.addEventListener('click', () => {
    const list = picked();
    for (const i of list) C.clear(chWork, i);
    chSel.clear(); chShow(); chSay('Cleared ' + list.length + ' channel' + (list.length === 1 ? '' : 's') + ' in the table.');
  });
  ch.bulk.addEventListener('click', () => {
    const k = ch['bulk-k'].value, v = ch['bulk-v'].value.trim(), list = picked().filter(i => C.inUse(chWork[i]));
    let f = null;
    if (k === 'skip' || k === 'txoff') {
      const bit = k === 'skip' ? O.CF_SKIP : O.CF_TX_OFF, on = /^(yes|y|on|1)$/i.test(v);
      if (!on && !/^(no|n|off|0)$/i.test(v)) { chSay('Type yes or no.'); return; }
      for (const i of list) chWork[i] = Object.assign(clone(chWork[i]), { flags: ((chWork[i].flags || 0) & ~bit) | (on ? bit : 0) });
    } else if (k.endsWith('tone')) {
      const t = toneIn(v);
      if (Number.isNaN(t)) { chSay('That tone is not in the radio’s 55-tone table; type it in Hz, such as 100.0, or 0 for none.'); return; }
      f = { [k]: t };
    } else if (k === 'mode') {
      const m = O.CHAN_MODES.findIndex(x => x.toLowerCase() === v.toLowerCase());
      if (m < 0) { chSay('Type one of the modes: ' + O.CHAN_MODES.join(', ') + '.'); return; }
      f = { mode: m };
    } else if (k === 'step') {
      const s = Math.round(Number(v) * 1000);
      if (!(s > 0)) { chSay('Type the step in kHz, such as 12.5.'); return; }
      f = { step_hz: s };
    } else {
      f = C.bulkPower(v, chInfo, O.stepTop(state, false)); // chan-steps: a step 1-25 on a radio in steps, else watts to the nearest level
      if (f.error) { chSay(f.error); return; }
    }
    if (f) for (const i of list) chWork[i] = clone(chWork[i]);
    if (f) C.bulkSet(chWork, list, f);
    chShow(); chSay('Set on ' + list.length + ' channel' + (list.length === 1 ? '' : 's') + ' in use; empty ones were left alone.');
  });
  function showPlan(text, lines, go) {
    ch['plan-text'].textContent = text;
    ch['plan-list'].textContent = '';
    for (const t of lines) { const li = document.createElement('li'); li.textContent = t; ch['plan-list'].append(li); }
    chPending = go; ch.plan.hidden = false;
  }
  async function chWrite() {
    chSay('Writing...');
    const out = await C.writeChanged(session, chStored, chWork, chProto, chInfo);
    for (const b of out.stored) chWork[b.index] = clone(b);
    chErrors(out.errors.map(x => 'Channel ' + x.index + ': ' + x.error));
    chShow();

    chSay('Wrote ' + out.stored.length + ' channel' + (out.stored.length === 1 ? '' : 's')
      + (out.errors.length ? '; the radio refused ' + out.errors.length + ', listed below with the reason.' : '.'));
  }
  ch.write.addEventListener('click', () => {
    const list = C.changed(chStored, chWork);
    showPlan('Writing sends these ' + list.length + ' channels to the radio:',
      list.map(c => 'Channel ' + c.index + ': ' + becomes(chStored[c.index], c)), chWrite);
  });
  ch['plan-go'].addEventListener('click', async () => {
    if (!control()) { chSay('Ask for control first: writing channels changes the radio.'); return; }
    const go = chPending;
    ch.plan.hidden = true; chPending = null;
    if (go) await go();
  });
  ch['plan-cancel'].addEventListener('click', () => { ch.plan.hidden = true; chPending = null; chSay('Nothing was written.'); });
  function save(name, text, type) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([text], { type })); a.download = name; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  }
  ch.export.addEventListener('click', () => save('channels.csv', C.exportCsv(chWork), 'text/csv'));
  ch.chirp.addEventListener('click', () => {
    const r = C.exportChirp(chWork, chInfo);
    save('channels-chirp.csv', r.text, 'text/csv'); chErrors(r.lost);
    chSay(r.lost.length ? 'Exported for CHIRP. Its CSV can’t hold everything: what was left out is listed below.' : 'Exported for CHIRP.');
  });
  ch.backup.addEventListener('click', async () => {
    const file = C.backup(chStored, chRadio), w = window.pmrViews ? await window.pmrViews.withSettings(file) : { file, note: '' };
    save('channels-backup.json', w.file, 'application/json'); // settings beside the channels, once read
    chSay('Saved a backup of the channels the radio holds' + (C.changed(chStored, chWork).length ? '; edits not yet written are not in it.' : '.') + w.note);
  });
  // for the repeater list import and the world's lists (repeaters-ui.js, world-ui.js): the table, the radio's limits, the confirm step and the write
  window.pmrChannels = { work: () => chWork, info: () => chInfo, pending: () => C.changed(chStored, chWork).length, showPlan, write: chWrite, say: chSay, errors: chErrors };
  ch.import.addEventListener('change', async () => {
    const file = ch.import.files[0];
    ch.import.value = '';
    if (!file) return;
    const rows = C.parseCsv(await file.text(), chInfo, state), good = rows.filter(r => r.chan), bad = rows.filter(r => r.error);
    for (const r of good) chWork[r.chan.index] = C.overStored(r.chan, chStored[r.chan.index]);
    chErrors(bad.map(r => 'Line ' + r.line + ': ' + r.error));
    chShow();
    chSay('Put ' + good.length + ' of ' + rows.length + ' rows in the table' + (bad.length ? '; the rows that failed are listed with the reason' : '')
      + '. Nothing goes to the radio until you write the changes. ' + C.notKept(good, chInfo));
  });
  ch.restore.addEventListener('change', async () => {
    const file = ch.restore.files[0];
    ch.restore.value = '';
    if (!file) return;
    let plan;
    try { plan = C.restorePlan(await file.text(), chStored, chRadio, chInfo, state); } catch (e) { chSay(e.message); return; }
    chErrors(plan.refused.map(r => 'Channel ' + r.index + ' stays as it is: ' + r.error));
    if (!plan.length) { chSay(plan.refused.length ? 'Nothing to write: the backup\'s channels that differ were refused, listed with the reason.' : 'The radio already holds what this backup holds: nothing to write.'); return; }
    showPlan('Restoring this backup writes these ' + plan.length + ' channels; edits in the table not yet written are dropped:',
      plan.map(p => 'Channel ' + p.index + ', ' + p.what + ': ' + becomes(p.before, p.after)), async () => {
        chWork = chStored.map(clone);
        for (const p of plan) chWork[p.index] = Object.assign(clone(p.after), { index: p.index });
        await chWrite();
      });
    chSay('Check the list, then write it or cancel.');
  });
  // --- CW and the Koch trainer --------------------------------------------------------------------------
  const Cw = window.OprotoCw, CW_KEY = 'pmr171-cw';
  const cwDefaults = { call: '', grid: '', nr: 1, wpm: 20, eff: 0, tone: 600, koch: { lesson: 1, history: [] } };
  const cwLoad = () => { try { return Object.assign({}, cwDefaults, JSON.parse(localStorage.getItem(CW_KEY) || '{}')); } catch (e) { return Object.assign({}, cwDefaults); } };
  const cwSave = () => { try { localStorage.setItem(CW_KEY, JSON.stringify(cwSet)); } catch (e) { /* storage off: kept for this visit */ } };
  const cwSay = t => { $('cw-why').textContent = t; };
  const cwSet = cwLoad(), cwSender = new Cw.Sender(w => (session ? session.textSend(w, 1) : false),
    () => { if (session && session.has(O.Cap.TEXT_STATE)) session.send(O.T.TEXT_STATE_GET, { target: 1 }); });
  let cwTimer = null, cwAudio = null, kochSent = '', kochPlaying = null;
  function cwSpeed() { cwSender.setSpeed(cwSet.wpm, cwSet.eff); if (demo) { demo.cwWpm = cwSet.wpm; demo.cwEff = cwSet.eff; } }
  function cwEnable() {
    const on = control() && session.has(O.Cap.TEXT_SEND);
    $('cw-send').disabled = !on;
    $('cw-slot-save').disabled = !(session && session.has(O.Cap.TEXT_SEND));
    if (window.pmrCwDraw) window.pmrCwDraw();
  }
  function cwShowQueue() {
    const now = performance.now();
    $('cw-queue').textContent = cwSender.queued || (cwSender.sending(now) ? 'the radio is sending the last word' : 'empty');
    txHub.report('cw', !!(cwSender.queued || cwSender.sending(now)));
  }
  function cwStop() { cwSender.lost(); cwShowQueue(); }
  // stop-empties: the sending was stopped somewhere else, so the words held here go too. The clear that follows ends one
  // that was already on its way to the radio. all: the radio dropped its text, so there is something to say in any case.
  function cwHalt(all) {
    if (!session || !(cwSender.holds(performance.now()) || (all && cwSender.sending(performance.now())))) return;
    const bare = cwSender.bare, n = cwSender.clear();   // the radio says it holds nothing: a clear would take an element from the paddle that made the stop
    if (!bare && session.connected && session.has(O.Cap.TEXT_SEND)) cwSender.cleared(session.send(O.T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }), performance.now());
    cwShowQueue();
    cwSay('The sending was stopped' + (n ? ': ' + n + (n === 1 ? ' word was' : ' words were') + ' not sent.' : '.'));
  }
  function cwRefused(f) {   // a word this page sent for the keyer, refused: the rest is not sent, and the button lets go
    if (!session || f.about_type !== O.T.TEXT_SEND || f.code !== O.Err.TX_REFUSED || f.about_seq !== session.textSeq) return;
    cwStop();
    cwSay('The radio refused: it is not in CW, or TX lock or the TX range stops it here.');
  }
  window.pmrCwQueue = cwQueue;   // the contest panel sends its exchange through the same queue
  function cwQueue(text) {
    if (!control()) { cwSay('Ask for control first: sending CW transmits.'); return false; }
    if (!session.has(O.Cap.TEXT_SEND)) { cwSay('This radio takes no text to send.'); return false; }
    const no = session.bars(O.T.TEXT_SEND, { target: 1, flags: O.TS.NOW, text });
    if (no) { cwSay(no); return false; }
    if (!cwSender.add(text)) return false;
    txHub.again('cw');
    cwSender.tick(performance.now());
    if (!cwTimer) cwTimer = setInterval(() => {
      const now = performance.now();
      cwSender.tick(now); cwShowQueue();
      if (!cwSender.sending(now)) { clearInterval(cwTimer); cwTimer = null; cwShowQueue(); }   // nav-stop: the end reaches the one stop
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
  txHub.source('cw', () => {   // the one stop: clears the queue, and the radio's too
    if (!session || !session.connected) { cwStop(); return false; }
    const n = cwSender.clear(), cancel = session.has(O.Cap.TEXT_STATE);   // no control needed
    const seq = cancel ? session.send(O.T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }) : -1, sent = !cancel || seq >= 0; // the radio drops what it holds too
    cwSender.cleared(seq, performance.now());
    cwShowQueue();
    cwSay(!sent ? 'The radio did not take the clear: stop it at the radio.' : cancel ? 'Cleared, and the radio stopped sending.'
      : n ? 'Cleared. The radio finishes the word it has.' : 'Nothing was queued.');
    return sent;
  });
  // The presets (A-CALL's slots) are cw-ui.js's: a press queues the text through pmrCwQueue; pmrCwSlots reads them again, pmrCwDraw redraws them
  $('cw-slot-save').addEventListener('click', async () => {
    const n = +$('cw-slot').value;
    try { const t = await Cw.writeSlot(session, O.T, n, $('cw-slot-text').value); cwSay('Slot ' + (n + 1) + ' saved on the radio: ' + (t || 'empty') + '.'); }
    catch (e) { cwSay('The radio refused it: ' + (e.message || 'letters, digits and signs only, 32 at most') + '.'); }
    if (window.pmrCwSlots) window.pmrCwSlots();
  });
  for (let n = 0; n < Cw.SLOTS; n++) $('cw-slot').add(new Option('Slot ' + (n + 1), n));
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
  $('sb-rx').onclick = () => $('sb-rx').setAttribute('aria-expanded', String(document.body.classList.toggle('rx-open')));   // inside Dashboard: Receive's controls, under the waterfall while open
  if (inDash) {
    for (const id of ['connection', 'home-radio', 'stock-backup', 'sweep', 'no-serial', 'no-secure']) { const e = $(id); if (e) e.hidden = true; }   // the connector has the radio's port, and a stock radio's backup wants one of its own
    ui['ptt-why'].textContent = LATER;
    $('js8-count').after($('js8-band'), $('js8-autoflag'));   // of the decoder's row these two are left: they stand with the list's keys
    // Dashboard's back key: an open menu closes, then the page goes back a step, and from the first page it leaves
    const been = [];
    let here = window.location.hash, back = false;
    window.addEventListener('hashchange', () => { if (!back && here && here !== window.location.hash && !here.endsWith('/connection')) been.push(here); back = false; here = window.location.hash; });
    // the radio's firmware can be written now, or no longer; with its own writer there no session says that files work
    PageTransport.onWrites = on => {
      const c = document.documentElement.classList;
      c.toggle('dash-writes', on);
      if (!c.contains('dash-whole')) c.toggle('dash-files', on && window.radioPage.files === true);
      window.PmrNav.writer(on);
    };
    PageTransport.door().onback = () => {
      const menu = $('dash-menu');
      if (menu && menu.getAttribute('aria-expanded') === 'true') { menu.click(); return true; }
      if (!been.length) return false;
      back = true; window.location.hash = been.pop();
      return true;
    };
    window.addEventListener('load', inDashOn);   // the other pages' scripts first: each sets up on connected()
  }
})();
