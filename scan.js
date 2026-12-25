/* Scans from the app (ctl-scan, cap bit 22): the radio's own scan keys through SCAN_CTL (0xD8), its scan
 * as SCAN_STATE (0xD9) gives it. No DOM here: scan-ui.js draws it, the tests run it under node. */
(function (root) {
  const ACT = { STOP: 0, START: 1, SKIP: 2 };
  const KIND = { KEYS: 0, BAND: 1, CHANNELS: 2 };   // a start: as the keys, the band (VFO mode), the channels
  const STATES = ['Not scanning', 'Scanning', 'Held on a signal'];
  const NO_SCAN = 'The firmware on this radio takes no scans from the app.';
  const KINDS = ['the band', 'the channels'];
  const STOPS = ['', 'a key, the knob or Stop', 'PTT', 'a signal, as the radio\'s Resume setting says', 'nothing to scan'];
  const NO_MEM = 0xFFFF;

  // Which controls work: none without the cap bit or before the radio's first SCAN_STATE; Scan while idle, Skip and
  // Stop while a scan runs or holds on a signal.
  function controls(has, f) {
    const known = !!has && !!f, running = known && f.state !== 0;
    return { start: known && !running, skip: running, stop: running };
  }

  function mhz(hz) { return (hz / 1e6).toFixed(6) + ' MHz'; }

  // The state in words, one line.
  function summary(f) {
    if (!f) return '-';
    const st = STATES[f.state] || 'State ' + f.state;
    if (f.state === 0) return f.stop === 4 ? st + '. The radio found nothing to scan.'
      : f.stop ? st + '. The last scan ended by ' + (STOPS[f.stop] || 'reason ' + f.stop) + ', at ' + mhz(f.hz) + '.' : st + '.';
    let s = st + ', ' + (KINDS[f.kind] || 'kind ' + f.kind) + ', ' + mhz(f.hz);
    if (f.mem !== NO_MEM) s += ', channel ' + (f.mem + 1);   // numbered as the radio's list shows them
    if (f.flags & 1) s += ', on the priority channel';
    return s + '.';
  }

  // A refusal in words: ERROR 7 to a start is one the radio's own keys would not make now.
  function why(e, action) {
    if (!e || e.code !== 7) return (e && e.message) || String(e);
    return action === ACT.START ? 'The radio started no scan: it is transmitting or tuning, a menu or another screen is open on it, or, on a channel, only channels can be scanned.'
      : 'The radio did not skip: it is transmitting or tuning.';
  }

  // A start, skip or stop: refused here when the radio lacks the cap bit or the control doesn't apply now, else
  // SCAN_CTL through the session, which answers with SCAN_STATE.
  function send(session, has, f, action, kind = KIND.KEYS, down = false) {
    const c = controls(has, f);
    const ok = action === ACT.START ? c.start : action === ACT.SKIP ? c.skip : action === ACT.STOP ? c.stop : false;
    if (!ok) return Promise.reject(new Error(![ACT.STOP, ACT.START, ACT.SKIP].includes(action) ? 'Unknown scan action ' + action + '.'
      : !has ? NO_SCAN
      : !f ? 'The radio has not sent its scan state yet.' : action === ACT.START ? 'A scan is running: Stop it first.' : 'No scan is running.'));
    return session.scanCtl(action, kind, down);
  }

  const api = { ACT, KIND, STATES, KINDS, STOPS, NO_MEM, NO_SCAN, controls, summary, why, send };
  root.OprotoScan = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
