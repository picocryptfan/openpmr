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
  // long as a restart can take). o: reconnect(), open() (the link is up), capMs, stepMs, now(), sleep(ms).
  // Resolves true once up, false if the radio never came back; saying so is the caller's.
  const RESTART_MS = 10000;
  async function comeBack(o) {
    const now = o.now || (() => Date.now()), sleep = o.sleep || (ms => new Promise(r => setTimeout(r, ms)));
    const end = now() + Math.max(RESTART_MS, o.capMs || 90000);
    for (;;) {
      if (held) return false;
      if (o.open && o.open()) return true;
      if (await o.reconnect().catch(() => false)) return true;
      if (now() >= end) return false;
      await sleep(o.stepMs || 2000);
    }
  }
  // usb-control: the radio restarted (or the cable was pulled) while this page held control: come back on its own
  // (comeBack) and ask for control again, which the radio grants at once on "USB control: Allow" (Bluetooth asks
  // the person at the radio). o: comeBack's, had (the page held control when the link dropped), why ('lost': not the
  // page's own close), session(). Resolves 'none' (nothing to do), 'gone' (the radio never came back) or 'asked'.
  async function rejoin(o) {
    if (!o.had || o.why !== 'lost' || held) return 'none';
    if (!await comeBack(o)) return held ? 'none' : 'gone';
    const s = o.session();
    if (s && s.connected && s.access !== 2) await s.askControl();   // 2: Access.CONTROL (oproto.js)
    return 'asked';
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

  const api = { UPDATER, isWriter, hold, free, isHeld, ids, same, reconnect, RESTART_MS, comeBack, rejoin, startUp, updateSession, updateReconnect };
  root.PmrRelink = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
