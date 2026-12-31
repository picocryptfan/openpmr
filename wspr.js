/* WSPR beacons the radio sends by itself (WSPR_CTL 0xDA and WSPR_STATE 0xDB in docs/protocol.md, bit 6 of HELLO_ACK's
 * second capability word): the figures a start may carry, what a start asks first, why it can't go, and WSPR_STATE in
 * words. Nothing here starts a beacon by itself. A page's script, and in Node for web/test. */
(function (root) {
  'use strict';
  const O = root.Oproto || (typeof require !== 'undefined' ? require('./oproto.js') : null);
  const T = O.T, A = O.Access;
  const EVERY = [2, 3, 5, 10], HOURS = [1, 2, 4, 8, 24], POWER = [2, 5, 10, 20, 50];   // the radio's WSPR page's own
  const DEFAULTS = { every: 10, hours: 2, dw: 10 };   // the radio's 2 h and 1 W; one slot in 10 sends the least
  const ROW = O.RADIO_MODES.indexOf('WSPR');   // the Mode row's value
  const NONE_DUE = 0xFFFF, NO_END = 0xFFFFFFFF, CANT = 4, ONE = 1, BY_APP = 2;   // WSPR_STATE's flags: 2, 0 and 1
  // The dials (Hz) the radio knows a WSPR window for, by band (uk_wspr_dial, firmware/uikeys/uikeys.c). None on 60 m or 70 cm.
  const DIALS = [['160 m', 1836600], ['80 m', 3568600], ['40 m', 7038600], ['30 m', 10138700], ['20 m', 14095600], ['17 m', 18104600],
    ['15 m', 21094600], ['12 m', 24924600], ['10 m', 28124600], ['6 m', 50293000], ['4 m', 70091000], ['2 m', 144489000]];
  // Why the last one ended, by WSPR_STATE's number. 6 and 9: the radio's own words are in the text.
  const STOPS = ['', 'it was sent', 'it was turned off at the radio', 'PTT was pressed', 'a key or another transmission', 'the dial moved',
    'the radio refused to transmit', 'the transmission was cut off, or a protection tripped', 'it missed its slot', 'the radio stopped it',
    'a program stopped it', 'the app that started it left or lost control', 'its hours are up'];
  // The radio's reasons that name its own screen, in the page's words; any other is shown as the radio says it.
  const REASONS = new Map([
    ['Needs USB or LSB', 'The radio is not in WSPR mode. Pick a band above.'],
    ['Outside the WSPR windows', 'The dial is not on a WSPR frequency. Pick a band above.'],
    ['Clock not set: GPS or the app sets it', 'The radio’s clock is not set. Press Set clock, or turn on GPS.'],
    ['No call sign or grid: see Station', 'The radio has no call sign and grid. Save them below first.'],
    ['TX lock is on', 'TX lock is on, so the radio sends nothing. Turn it off in Radio settings to use the beacon.']]);

  // The words of test.15 and before, which also needed the setting.
  const OLD_REASONS = new Map([['No call sign or grid: see FT8 station', 'The radio has no call sign and grid. Save them below first.'],
    ['Needs USB or LSB with DIG audio', 'The radio is not in WSPR mode, or its "TX audio from" is not on USB audio, which this older version needs. Pick a band above, or change it in Radio settings.']]);

  const watts = dw => dw / 10 + ' W';
  const mhz = hz => (hz / 1e6).toFixed(4) + ' MHz';
  const mmss = s => Math.floor(s / 60) + ':' + String(Math.floor(s % 60)).padStart(2, '0');
  const plural = (n, w) => n + ' ' + w + (n === 1 ? '' : 's');
  const long = s => (s >= 3600 ? plural(Math.floor(s / 3600), 'hour') + (Math.floor(s % 3600 / 60) ? ' ' + Math.floor(s % 3600 / 60) + ' min' : '') : Math.max(1, Math.ceil(s / 60)) + ' min');
  const reason = t => REASONS.get(t) || OLD_REASONS.get(t) || (t ? t.replace(/\.?$/, '.') : 'The radio gives no reason.');

  // WSPR_STATE seconds ago: its two countdowns run on between the radio's own reports (every 10 s while on)
  function aged(f, seconds) {
    const n = Math.max(0, Math.floor(seconds || 0));
    return Object.assign({}, f, { next_s: f.next_s === NONE_DUE ? f.next_s : Math.max(0, f.next_s - n), end_s: f.end_s === NO_END ? f.end_s : Math.max(0, f.end_s - n) });
  }
  // What it does now
  function runLine(f) {
    if (!f) return 'The radio has not reported its beacon yet.';
    if (f.run === 0) return 'Beacon off.';
    if (f.run === 2) return 'The beacon is starting.';
    if (f.run === 3) return 'Sending on ' + f.air_hz + ' Hz: ' + (f.next_s === NONE_DUE ? 'time left not known.' : mmss(f.next_s) + ' left.');
    const when = f.next_s === NONE_DUE ? 'No slot picked yet.' : 'Next beacon in ' + mmss(f.next_s) + '.';
    return 'Waiting for the next slot. ' + when;
  }
  // The schedule beside it: how often, how long it still goes on, and who started it
  function planLine(f) {
    if (!f || !f.run) return '';
    const by = f.flags & BY_APP ? ' Started from an app.' : ' Started at the radio.';
    if (f.flags & ONE || !f.every) return 'One beacon only, at ' + watts(f.dw) + '.' + by;
    return 'One slot in ' + f.every + ' at ' + watts(f.dw) + (f.end_s === NO_END ? '.' : ', for another ' + long(f.end_s) + '.') + by;
  }
  // The last beacon by the radio's own meter
  function lastLine(f) {
    if (!f) return '';
    if (!f.sent && !f.last_dw && !f.last_swr) return 'No beacon sent since the radio was turned on.';
    return 'Last beacon: ' + (f.last_dw ? watts(f.last_dw) : 'power not known') + ', ' + (f.last_swr ? 'SWR ' + (f.last_swr / 100).toFixed(2) : 'SWR not read')
      + '. ' + f.sent + ' sent since the radio was turned on.';
  }
  // Why it stopped; '' while one is on, or when none has been on
  function stopLine(f) {
    if (!f || f.run || !f.stop) return '';
    const said = f.text && !(f.flags & CANT) ? f.text.replace(/^Beacon off: /, '') : '';
    if ((f.stop === 6 || f.stop === 9) && said) return 'It stopped: ' + said.replace(/\.?$/, '.');
    if (f.stop === 1) return 'The beacon was sent.';
    return 'It stopped: ' + (STOPS[f.stop] || said || 'reason ' + f.stop) + '.';
  }
  // The band holds the power under what is set (by the figures the radio last took)
  const powerLine = f => (f && f.dw && f.gives_dw && f.gives_dw !== f.dw ? 'On this band ' + watts(f.dw) + ' goes out as ' + watts(f.gives_dw) + '.' : '');

  // Why a start can't be pressed now, '' when it can. v: { connected, access, state (WSPR_STATE) }
  function why(v) {
    if (!v.connected) return 'Not connected.';
    if (v.access === A.WAITING) return 'Waiting for the radio to give this app control.';
    if (v.access !== A.CONTROL) return 'Listen only: this app can show the beacon and stop it, not start one. Ask for control first.';
    if (!v.state) return 'The radio has not reported its beacon yet.';
    if (v.state.run) return 'A beacon is on. Stop it to change it.';
    if (v.state.flags & CANT) return reason(v.state.text);
    return '';
  }
  // What a start asks, once. v: { one, every, hours, dw, hz }
  function ask(v) {
    const at = ' at up to ' + watts(v.dw) + (v.hz ? ' on ' + mhz(v.hz) : '');
    return (v.one ? 'Send one WSPR beacon' + at + '? The radio transmits by itself, also with nobody there, in the next free slot, for 1 min 51 s.'
      : 'Send WSPR beacons' + at + '? The radio transmits by itself, also with nobody there, in one slot of every ' + v.every + ' (a slot is 2 minutes), for ' + plural(v.hours, 'hour') + '. Each beacon is 1 min 51 s.')
      + ' Your call sign and grid go out in it. Stop or Esc ends it, and so does closing the app.';
  }
  // The radio's refusal of a start, in words. f: the WSPR_STATE it sends just before ERROR 9
  function refused(e, f) {
    const c = e && e.code;
    if (c === O.Err.TX_REFUSED) return 'Not started. ' + (f && f.flags & CANT ? reason(f.text) : 'The radio refused to transmit.');
    if (c === O.Err.RX_ONLY) return 'Not started: this radio’s firmware is receive only. It has no transmitter code.';
    if (c === O.Err.LISTEN_ONLY || c === O.Err.NOT_ON_LINK) return 'Not started: this app may only listen. Ask for control first.';
    if (c === O.Err.BUSY) return 'Not started: the radio is busy sending.';
    return 'Not started: ' + ((e && e.message) || 'no answer') + (/[.]$/.test((e && e.message) || '') ? '' : '.');
  }
  // A start or one beacon, answered by WSPR_STATE. tone: the radio's own set tone is kept (0: a free one).
  function start(s, v) {
    const tone = s.wspr ? s.wspr.tone : 0;
    return s.request(T.WSPR_CTL, { action: v.one ? 2 : 1, every: v.one ? 0 : v.every, hours: v.hours, dw: v.dw, tone }, [T.WSPR_STATE]);
  }
  // Stop: sent at once, waits on nothing and needs no control; the state comes back as a 'wspr' event
  const stop = s => s.send(T.WSPR_CTL, { action: 0, every: 0, hours: 0, dw: 0, tone: 0 });

  const api = { EVERY, HOURS, POWER, DEFAULTS, ROW, DIALS, STOPS, REASONS, watts, mhz, mmss, long, reason, aged, runLine, planLine, lastLine, stopLine, powerLine, why, ask, refused, start, stop };
  root.OprotoWspr = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
