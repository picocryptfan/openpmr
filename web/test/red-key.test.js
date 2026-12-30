'use strict';
// The page's red key (app.js, txstop.js) while something else holds the key: Dashboard's Hold to talk, or at home a program
// or the app's own window. PTT_STATE tells of it as of the page's own hold, so a press has to look at whose it is. The
// functions are app.js's own, cut out as they stand; the session, the way into Dashboard and the stop hub are the real ones.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const O = require('../oproto.js'), { Session } = require('../link.js'), { Hub } = require('../txstop.js');
const src = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');
const cut = (from, to) => { const a = src.indexOf(from), b = src.indexOf(to, a); assert.ok(a > 0 && b > a, 'not found: ' + from); return src.slice(a, b); };
const code = [cut('  function ownPtt()', '\n  txHub.link'), cut("  txHub.source('remote'", '\n'), cut('  function oneStop()', '\n'), cut('  function stopFirst()', '\n'),
  cut('  function pressPtt()', '  let pttHeld'), cut('  function releasePtt()', '  function showPtt('), cut('  function showPtt(', '  // Esc from any box')].join('\n');

function page(road, caps) {
  const wrote = [], app = road === 'window';   // the app's own window, for the page's own hold
  const t = { far: road === 'away', held: !app, near: road === 'cable', whole: road === 'cable', write(b) { wrote.push(O.NAMES[b[4]] + ' ' + b[6]); return Promise.resolve(); } };
  const session = new Session(t, {});
  session.connected = true; session.radio = {}; session.access = 2; session.has = c => !!(caps & c);
  const txHub = new Hub({ timer: null });
  const f = new Function('session', 'txHub', 'ui', 'O', `
    let pttClient, pttHeld = null, stopLine, stopNote, state = null, stopNo = 0;
    const control = () => true, startTicker = () => {}, cwShowQueue = () => {}, showPttButton = () => {}, stopShown = () => '', fmtHz = String;
    ${code}
    return { stopFirst, pressPtt, releasePtt, showPtt, oneStop };`)(session, txHub, { 'ptt-why': {} }, O);
  txHub.link = () => session;
  return { wrote, session, txHub, ...f, press() { const stop = f.stopFirst(); if (!stop) f.pressPtt(); f.releasePtt(); return stop; } };
}

for (const road of ['cable', 'away']) test('a press on the red key stops a key-up that another holds: ' + road, () => {
  const p = page(road, 0);
  for (let i = 0; i < 3; i++) {
    p.showPtt({ on: 1, reason: 0 }); p.txHub.keyed();
    assert.equal(p.txHub.label(), 'Keyed elsewhere. Stop');
    p.wrote.length = 0;
    assert.equal(p.press(), true);
    assert.ok(p.wrote.includes('PTT 0'), 'sent: ' + p.wrote.join(', '));
    assert.equal(p.wrote.some(w => w === 'PTT 1'), false);
    if (road === 'cable') assert.ok(p.wrote.includes('FT8_SEND 0') && p.wrote.includes('WSPR_CTL 0'));
  }
  assert.equal(p.txHub.sending(), true);          // red until the radio says that it is off
  p.showPtt({ on: 0, reason: 0 }); p.txHub.unkeyed();
  assert.equal(p.txHub.label(), 'Hold to transmit');
});

test("Esc stops it too, and leaving the page doesn't take the key away while another sends", () => {
  const p = page('away', 0);
  p.showPtt({ on: 1, reason: 0 });
  p.releasePtt();
  assert.deepEqual([p.txHub.sending(), p.wrote], [true, []]);
  p.oneStop();
  assert.ok(p.wrote.includes('PTT 0'));
});

test("the page's own hold is still let go by its release alone", () => {
  const p = page('window', O.Cap.PTT);
  p.pressPtt();
  p.showPtt({ on: 1, reason: 0 });
  assert.equal(p.txHub.label(), 'Transmitting. Release to stop');
  assert.equal(p.stopFirst(), false);
  p.releasePtt();
  assert.deepEqual(p.wrote, ['PTT 1', 'PTT 0']);
  assert.equal(p.txHub.sending(), false);
});

test('Space held transmits in the app by itself, and not inside Dashboard', () => {
  const S = require('../txstop.js'), line = cut("    if (k === ' ')", '\n');
  for (const [road, keys] of [['window', true], ['cable', false]]) {
    const p = page(road, O.Cap.PTT), said = [];
    const space = repeat => new Function('k', 'e', 'keyWent', 'session', 'stopSay', 'pressPtt', 'PmrTxStop', '(() => {' + line + '})()')(
      ' ', { target: null, repeat, preventDefault() {} }, () => false, p.session, t => said.push(t), p.pressPtt, S);
    space(false); space(true);
    assert.deepEqual([p.session.keep.held, p.wrote, said], keys ? [true, ['PTT 1'], []] : [false, [], [S.NO_SPACE]], road);
    p.releasePtt();
  }
});
