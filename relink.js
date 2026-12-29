/* The page's link again after the radio changes program over the cable: the update's writer after the radio's 5 s
 * notice, then the new firmware after its restart. Each time the radio's port goes and comes back with the same USB
 * ids; the page finds it with no picker (by its USB ids, and its serial number when the bridge gives one) and opens it.
 * The writer answers HELLO, PING, BYE and the update messages, and anything else with ERROR 7 (busy)
 * (docs/serial-update.md), so on the writer the page sends HELLO only: its start-up requests (state, streams, the
 * views) wait for the radio's own firmware. test/serial-update.test.js runs it through a fake radio's hand-over. */
(function (root) {
  'use strict';
  const UPDATER = 'updater';
  const isWriter = ack => !!ack && ack.release === UPDATER;
  // After a stock write's UPDATE_END the radio may run the stock firmware: same USB ids, no open protocol, its PTT on
  // RTS (setting 409) and its CAT parser on the port. An open raises RTS and HELLO reaches that parser, so the page
  // leaves the port alone: reconnect, comeBack and rejoin do nothing until the person presses Connect (free()).
  let held = false;
  const hold = () => { held = true; }, free = () => { held = false; }, isHeld = () => held;
  // a port's USB ids: the app's bridge gives { vid, pid, serial }, Web Serial's getInfo() the ids only
  function ids(p) {
    if (!p) return null;
    if (p.vid !== undefined) return { vid: p.vid, pid: p.pid, serial: p.serial || null };
    const i = p.getInfo ? p.getInfo() : p;
    return { vid: i.usbVendorId, pid: i.usbProductId, serial: null };
  }
  function same(last, port) {
    const a = ids(last), b = ids(port);
    return !!a && !!b && a.vid !== undefined && a.vid === b.vid && a.pid === b.pid && (!a.serial || !b.serial || a.serial === b.serial);
  }
  // o: last (the port last used), ports() (the radios on USB now), connect(port) (opens the page's session),
  // session() (the page's session or null). Resolves true once connected.
  async function reconnect(o) {
    if (held) return false;
    const s = o.session();
    if (s && s.connected) return true;
    if (!o.last || !o.ports) return false;
    const port = (await o.ports()).find(p => same(o.last, p));
    if (!port) return false;
    // quiet: right after a restart the radio takes about 2.5 s to answer HELLO, so a try that fails says nothing;
    // the caller keeps trying (comeBack) and speaks only if the radio never answers
    await o.connect(port, { quiet: true });
    const n = o.session();
    return !!(n && n.connected);
  }
  // After a restart: try reconnect() every stepMs until the link is up, for capMs and never less than RESTART_MS (as
  // long as a restart can take). o: reconnect(), open() (the link is up), capMs, stepMs, now(), sleep(ms), stop() (true
  // once the user wants no more tries). Resolves true once up, false if the radio never came back or the user stopped
  // it; saying so is the caller's.
  const RESTART_MS = 10000;
  async function comeBack(o) {
    const now = o.now || (() => Date.now()), sleep = o.sleep || (ms => new Promise(r => setTimeout(r, ms)));
    const end = now() + Math.max(RESTART_MS, o.capMs || 90000);
    for (;;) {
      if (held) return false;
      if (o.open && o.open()) return true;
      if (o.stop && o.stop()) return false;
      if (await o.reconnect().catch(() => false)) return true;
      if (now() >= end) return false;
      await sleep(o.stepMs || 2000);
    }
  }
  // The link dropped by itself (a pulled cable, a restart), not by the user's Disconnect: come back on its own, with
  // the page's usual start-up and nothing more (app-replug, #82). First comeBack for capMs (a restart); then, so a radio
  // whose port stays but doesn't answer isn't asked again every few seconds, a new try only when its port shows up
  // again after being gone (a replug), for as long as the user lets it. Back, it asks for control again only when the
  // page held control as the link dropped (usb-control; the radio grants it at once on "USB control: Allow"), so a
  // replug takes no control the page didn't hold (#95 review). After a stock write (hold()) it makes no try at all.
  // busy(): the last try was refused as another program transmits over the port (cat-unkey-5): the tries go on when any
  // try of the round was, whatever ended the last one (cat-b9).
  // o: comeBack's (stop() included: the user's Disconnect, Connect or Demo), had (the page held control when the link
  // dropped), session(), last and ports() (as reconnect's), why ('lost': not the page's own close), replugMs. Resolves
  // 'none' (nothing to do, or held), 'gone' (no ports to watch, the radio not back), 'stopped', 'asked' or 'back'.
  const HOME_PAUSES = [3, 5, 10, 30, 60];
  async function rejoin(o) {
    if (o.why !== 'lost' || held) return 'none';
    const stop = o.stop || (() => false), sleep = o.sleep || (ms => new Promise(r => setTimeout(r, ms)));
    let refused = false, gone = false;
    const round = more => {
      refused = false;
      return comeBack(Object.assign({}, o, more, { reconnect: () => o.reconnect().finally(() => { refused = refused || !!(o.busy && o.busy()); }) }));
    };
    // A radio at home has no port to watch: tried again after 3, 5, 10, 30, then every 60 s, for as long as the user lets
    // it, until it is back or the computer at home says that there is no more point (o.over: cut off, turned off, removed).
    for (let i = 0; o.last && o.last.home; i++) {
      await sleep(HOME_PAUSES[Math.min(i, HOME_PAUSES.length - 1)] * 1000);
      if (stop()) return 'stopped';
      if (held) return 'none';
      if ((o.open && o.open()) || await o.reconnect().catch(() => false)) return back(o);
      if (o.over && o.over()) return 'over';
    }
    let up = await round();
    while (!up) {
      if (stop()) return 'stopped';
      if (held) return 'none';
      if (!o.ports || !o.last) return 'gone';
      if (o.open && o.open()) { up = true; break; }
      const here = (await Promise.resolve().then(o.ports).catch(() => [])).some(p => same(o.last, p));
      if (!here) gone = true;
      else if (gone || refused) { gone = false; up = await round({ capMs: o.replugMs || 30000 }); continue; }
      await sleep(o.stepMs || 2000);
    }
    return back(o);
  }
  async function back(o) {
    if (o.stop && o.stop()) return 'stopped';
    if (!o.had) return 'back';
    const s = o.session && o.session();
    if (s && s.connected && s.access !== 2) await s.askControl();   // 2: Access.CONTROL (oproto.js)
    return 'asked';
  }
  // One reconnect at a time: a caller that asks while one runs (the update's link and rejoin after the same drop)
  // waits for that one instead of opening the port a second time. hold() lets no new try start (each resolves false)
  // and resolves once the running one has ended; release() undoes one hold().
  function once(fn) {
    let running = null, held = 0;
    const run = () => (held ? Promise.resolve(false)
      : running || (running = Promise.resolve().then(fn).finally(() => { running = null; })));
    run.hold = () => { held++; return running ? running.then(() => {}, () => {}) : Promise.resolve(); };
    run.release = () => { if (held) held--; };
    return run;
  }
  // The user's Connect, Disconnect or Demo while the page reconnects by itself (rejoin's tries, or the update's after
  // its restart): no more automatic tries, the running one ended and what it opened closed, then the button's own
  // action, with no automatic try until that has ended. So the page never has two sessions, nor a port left open with
  // no live session (#95 review). o: stop() (rejoin's tries stop), reconnect (a once()), session() (the page's),
  // act() (the button's connect; none for Disconnect).
  async function userTakes(o) {
    if (o.stop) o.stop();
    await o.reconnect.hold();
    try {
      const s = o.session();
      if (s) await Promise.resolve().then(() => s.close()).catch(() => {});
      if (o.act) await o.act();
    } finally { o.reconnect.release(); }
  }
  // After HELLO: the page's start-up requests, unless the radio runs the update's writer. Resolves whether they ran.
  async function startUp(ack, steps) {
    if (isWriter(ack)) return false;
    await steps();
    return true;
  }
  // The update's link: the page's own session (also on the writer, which the views never see) and its reconnect,
  // wherever the page can reconnect (the app's bridge has no navigator.serial).
  const updateSession = (win, own) => (win && win.pmrApp && win.pmrApp.session ? win.pmrApp.session() : own);
  const updateReconnect = win => () => (win && win.pmrApp && win.pmrApp.reconnect ? win.pmrApp.reconnect() : Promise.resolve(false));

  // fix-358-2: a restart is learned from the link's drop. startLook: when the radio started, as { at, up } (this
  // computer's ms, the radio's uptime), or null when it can't say. restarted: another start between two looks; within
  // 3 s, or 0.1 % of the time between them (two clocks), it is the same one. The uptime is a u32 of ms and wraps.
  async function startLook(s, now) {
    const O = root.Oproto || (typeof require !== 'undefined' ? require('./oproto.js') : null);
    try {
      if (!O || !s.has2(O.Cap2.DIAG)) return null;
      const d = (await s.request(O.T.DIAG_GET, { section: 0, arg: 0 }, [O.T.DIAG])).data;
      return { at: (now || Date.now)(), up: new DataView(d.buffer, d.byteOffset, d.byteLength).getUint32(4, true) };
    } catch (e) { return null; }
  }
  function restarted(was, is) {
    if (!was || !is) return false;
    const W = 4294967296, between = is.at - was.at, slack = Math.max(3000, Math.abs(between) / 1000);
    if (is.up < was.up && was.up + between < W) return true;   // less uptime than before, and no wrap due
    const moved = (((between - (is.up - was.up)) % W) + W) % W;   // how much later the start is
    return moved > slack && moved < W - slack;
  }
  // The page finds a dropped port again by its USB ids; a Bluetooth port has none, so there the person presses Connect.
  const findable = port => { const i = ids(port); return !!i && i.vid !== undefined; };
  const dropText = (port, again, why) => (port && port.home
    ? (why || 'The line to the radio at home broke.') + (again ? ' It reconnects by itself; Disconnect stops that.' : ' Connect again when both computers are on the network.')
    : again
    ? 'The link to the radio dropped. Transmit was stopped. It reconnects by itself when the radio is back, or press Connect; Disconnect stops that.'
    : port && port.bluetoothServiceClassId
      ? 'The Bluetooth link to the radio dropped, as it does when the radio restarts or is out of reach. Transmit was stopped. Press Connect when the radio is back; to control it, ask again and answer on the radio\'s screen.'
      : 'The link to the radio dropped. Transmit was stopped. Connect again when it is back.');

  // fix-361-2: the writer opened by itself after three crashes. UPDATE_STATE idle (or a refused offer) carries the
  // seconds until it starts the radio by itself; an update's own writer gives 0. The count runs here: nothing is asked
  // again, and nothing the page sends but an update holds the radio there. o: session, show(text, '' for none), and
  // for the tests now(), every(fn, ms), stop(timer).
  const rescueLeft = f => (f && (f.state === 0 || f.state === 2) && f.next > 0 ? f.next : 0);
  const rescueText = n => 'The radio is in rescue: update it, or it tries to start in ' + n + ' s.';
  function watchRescue(o) {
    const O = root.Oproto || require('./oproto.js'), s = o.session, now = o.now || Date.now;
    const every = o.every || ((f, ms) => setInterval(f, ms)), stop = o.stop || (t => clearInterval(t));
    let end = 0, timer = null;
    const draw = () => {
      const n = end && s.connected ? Math.ceil((end - now()) / 1000) : 0;
      o.show(n > 0 ? rescueText(n) : '');
      if (n > 0 && timer === null) timer = every(draw, 1000);
      if (n <= 0 && timer !== null) { stop(timer); timer = null; }
    };
    s.on('updstate', f => { const n = rescueLeft(f); end = n ? now() + n * 1000 : 0; draw(); });
    return s.request(O.T.UPDATE_GET, {}, [O.T.UPDATE_STATE]).catch(() => null);
  }
  const startNow = s => { const O = root.Oproto || require('./oproto.js'); return s.request(O.T.RESTART, { how: 1 }, [O.T.RESTART]); };

  const api = { rescueLeft, rescueText, watchRescue, startNow, startLook, restarted, findable, dropText, UPDATER, isWriter, hold, free, isHeld, ids, same, reconnect, RESTART_MS, comeBack, rejoin, once, userTakes, startUp, updateSession, updateReconnect };
  root.PmrRelink = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
