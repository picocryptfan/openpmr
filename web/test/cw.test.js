'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const Cw = require('../cw.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));

test('timing, Koch and grading match firmware/cwtext', () => {
  assert.deepEqual(Cw.times(20), { dit: 60, dah: 180, elem: 60, char: 180, word: 420 });
  const f = Cw.times(20, 10);
  assert.deepEqual([f.dit, f.char, f.word], [60, 654, 1525]);
  assert.equal(Cw.duration('PARIS ', Cw.times(20)), 3000);
  assert.equal(Cw.duration('<AR>', Cw.times(20)), Cw.duration('+', Cw.times(20)));
  assert.equal(Cw.duration('E#T', Cw.times(20)), Cw.duration('ET', Cw.times(20)));
  assert.equal(Cw.lesson(2, 171, 5, 3), 'KRKRM RMKKM MKKMR'); // the same vector as test_cwtext.c
  assert.equal(Cw.lesson(1, 42, 5, 4), Cw.lesson(1, 42, 5, 4));
  assert.match(Cw.lesson(1, 42, 5, 4), /^[KM]{5}( [KM]{5}){3}$/);
  let g = Cw.grade('KMKMK MMKKM', 'kmkmk  mmkkm');
  assert.equal(g.pct, 100);
  g = Cw.grade('KMKMK MMKKM', 'KMKMK MMKK');
  assert.deepEqual([g.right, g.pct, g.per.M], [9, 90, [5, 4]]);
  assert.equal(Cw.grade('KMKMK MMKKM', 'KMKMK MMKKMX').pct, 90);
  assert.equal(Cw.grade('KM', 'KM KM').pct, 50);
  let p = { lesson: 2, history: [] };
  p = Cw.record(p, 2, 85, 1); assert.equal(p.lesson, 2);
  p = Cw.record(p, 2, 92, 2); assert.equal(p.lesson, 3);
  assert.equal(p.history.length, 2);
});

test('preset fields and the serial', () => {
  const f = { call: 'N0CALL', grid: 'AA00aa', utcMin: 12 * 60 + 34, serial: 7 };
  const r = Cw.expand('{UTC} {GRID} 5NN {NR} {FOO} DE {call}', f);
  assert.deepEqual(r, { text: '1234 AA00aa 5NN 007 {FOO} DE N0CALL', usedNr: true, missing: [] });
  assert.deepEqual(Cw.expand('CQ DE {CALL}', { serial: 1, utcMin: 0 }).missing, ['callsign']);
});

test('a CW session: send, echo, clear, control ends', async () => {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const tr = new DemoTransport({ radio, now: () => clock.t, auto: false });
  const s = new Session(tr, { name: 'node test', now: () => clock.t });
  const text = [];
  s.on('text', f => { assert.equal(f.source, 1); text.push(f.text); });
  const sender = new Cw.Sender(w => s.textSend(w, 1));
  const run = async ms => { for (let end = clock.t + ms; clock.t < end;) { clock.t += 20; sender.tick(clock.t); radio.tick(clock.t); await flush(); } };
  await s.open();
  assert.ok(s.has(O.Cap.TEXT) && s.has(O.Cap.TEXT_SEND));
  assert.equal((await s.subscribe(O.Stream.TEXT, 1, 0)).rate, 1);

  sender.add('CQ TEST');
  await run(500);
  assert.equal(sender.queued, 'CQ TEST'); // listen-only: nothing handed to the radio
  assert.equal(text.length, 0);

  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  assert.equal(s.access, O.Access.CONTROL);
  // a preset with its fields, then the serial steps
  const f = { call: 'N0CALL', grid: 'AA00aa', utcMin: 0, serial: 41 };
  const r = Cw.expand('TU 5NN {NR}', f);
  sender.add(r.text); if (r.usedNr) f.serial++;
  assert.equal(f.serial, 42);
  sender.setSpeed(20); radio.cwWpm = 20;
  await run(12000);
  assert.equal(text.join(''), 'CQ TEST TU 5NN 041 ');
  assert.ok(!sender.sending(clock.t) && !radio.cwSending());

  // clear mid-send: the radio finishes the word or two it has, the rest never goes
  text.length = 0;
  sender.add('THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG');
  await run(1500);
  assert.ok(sender.queued.length > 0);
  assert.ok(sender.clear() > 3);
  assert.equal(sender.queued, '');
  await run(8000);
  const got = text.join('');
  assert.ok(got.startsWith('THE ') && got.length <= 'THE QUICK BROWN '.length, got);
  assert.ok(!radio.cwSending());

  // control given back: the radio's queue goes with it, and the page can't send
  sender.add('LONG MESSAGE HERE'); await run(200);
  assert.ok(radio.cwSending());
  s.giveControl(); await flush();
  assert.ok(!radio.cwSending());
  assert.equal(s.textSend('X'), false);
  await s.close();
});

// acall-2: the presets are A-CALL's slot rows on the radio, one store both ways
test('presets read and write A-CALL slot rows', async () => {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const tr = new DemoTransport({ radio, now: () => clock.t, auto: false });
  const s = new Session(tr, { name: 'node test', now: () => clock.t });
  const done = async p => { let r, e, end = false; p.then(v => { r = v; end = true; }, x => { e = x; end = true; });
    for (let i = 0; i < 2000 && !end; i++) { clock.t += 5; radio.tick(clock.t); await flush(); }
    assert.ok(end, 'no answer'); if (e) throw e; return r; };
  await done(s.open());
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  assert.equal(Cw.slotItem(0), 0x4000 + 686); assert.equal(Cw.slotItem(7), 0x4000 + 798); assert.equal(Cw.slotOnItem(7), 0x4000 + 685);
  let slots = await done(Cw.readSlots(s, O.T));
  assert.equal(slots.length, 8);
  assert.deepEqual(slots[0], { n: 0, on: true, text: 'CQ CQ DE {CALL} {CALL} K' });
  assert.deepEqual(slots[2], { n: 2, on: true, text: '' });   // the radio's "empty" is no text
  assert.equal(slots[5].on, false);
  // saved here: the radio's row holds it
  assert.equal(await done(Cw.writeSlot(s, O.T, 2, 'TU 5NN {NR} ')), 'TU 5NN {NR}');
  assert.equal(radio.menu.find(m => m.item === Cw.slotItem(2)).value, 'TU 5NN {NR}');
  // set on the radio (as its keypad does, on the same row): the web reads it
  radio.menu.find(m => m.item === Cw.slotItem(6)).value = 'QRZ DE {CALL}';
  assert.equal((await done(Cw.readSlot(s, O.T, 6))).text, 'QRZ DE {CALL}');
  slots = await done(Cw.readSlots(s, O.T));
  assert.equal(slots[2].text, 'TU 5NN {NR}'); assert.equal(slots[6].text, 'QRZ DE {CALL}');
  // 33 characters: refused before the link
  await assert.rejects(done(Cw.writeSlot(s, O.T, 1, 'X'.repeat(33))));
  assert.equal(radio.menu.find(m => m.item === Cw.slotItem(1)).value, '');
});
