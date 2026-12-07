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
    const s = o.session();
    if (s && s.connected) return true;
    if (!o.last || !o.ports) return false;
    const port = (await o.ports()).find(p => same(o.last, p));
    if (!port) return false;
    await o.connect(port);
    const n = o.session();
    return !!(n && n.connected);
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

  const api = { UPDATER, isWriter, ids, same, reconnect, startUp, updateSession, updateReconnect };
  root.PmrRelink = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
