'use strict';
// The radio's firmware from the page inside Dashboard: the page hands the image over and the connector writes it
// (serial-update.js, byConnector). The connector here is made up; app/connector/tests/run.py ("firm") holds the real one to
// the same words, with the radio's own writer behind it.
const { test } = require('node:test');
const assert = require('node:assert');
const crypto = require('node:crypto');
const { PageTransport } = require('../link.js'), { SerialUpdate } = require('../serial-update.js');

function image(n, mark) {
  const b = Buffer.alloc(n, 0x5A);
  b.writeUInt32LE(0x24080000, 0); b.writeUInt32LE(0x08020401, 4); b.writeUInt32LE((0x4D504F00 | mark) >>> 0, 0x1C);
  return new Uint8Array(b);
}
const NEW = image(100000, 0x40), SHA = crypto.createHash('sha256').update(NEW).digest('hex');
const DONE = [{ step: 'confirm', done: 0, total: 0, why: '' }, { step: 'write', done: 5, total: 10, why: '' }, { end: 'done', why: 'The radio runs 1.0.' }];

// The connector's part: it takes pieces in order, and starts only while a finger is there.
function made(o) {
  const con = { finger: true, sent: [], pieces: [], tells: DONE, ...o };
  const door = { onmessage: null, send(m) { con.sent.push(m); setTimeout(() => con.heard(m), 0); } };
  const say = m => door.onmessage(m), end = (e, why) => say({ update: { end: e, why } });
  con.heard = m => {
    if (m.open) say({ up: true, whole: true, writes: con.writes !== false });
    if (m.image) { con.image = m.image; con.pieces = []; say({ image: true }); }
    if ('piece' in m) {
      if (m.piece !== con.pieces.length || con.lose === m.piece) return end('refused', "The firmware didn't get here whole. Nothing was written. Try again.");
      con.pieces.push(Buffer.from(m.data, 'base64')); say({ piece: m.piece });
    }
    if (m.write) {
      if (!con.finger) return end('refused', 'A firmware is written only with a finger on the page. Tap the key again. Nothing was written.');
      con.wrote = Buffer.concat(con.pieces); say({ up: false, why: 'The radio restarts for its update.' });
      for (const u of con.tells) say({ update: u });
    }
  };
  return { con, door };
}
async function page(o) {
  const { con, door } = made(o), t = new PageTransport(door, { hidden: false }), marks = [];
  globalThis.radioPage = door;
  await t.open();
  const s = { connected: true, radio: { model: 6, release: 'old', caps: 0xF0000000 >>> 0, caps2: 0 }, has: () => true, t };
  const u = new SerialUpdate({ store: { getMark: async () => null, setMark: async m => { marks.push(m); } }, session: () => s, door: () => PageTransport.firmware(), known: [], linkCapMs: 200 });
  u.backupId = 'b1';
  return { con, door, u, marks, t, s, done() { t.end(); PageTransport.stray = null; delete globalThis.radioPage; } };
}

test('the image goes over in pieces, whole, and the page says each step until the radio runs it', async () => {
  const p = await page(), steps = [];
  const r = await p.u.write(NEW, x => steps.push(x.step), { release: '1.0', sure: true, older: true });
  assert.deepEqual(p.con.image, { size: NEW.length, sha256: SHA, model: 6, release: '1.0', stock: false, erase: false });
  assert.ok(Buffer.compare(p.con.wrote, Buffer.from(NEW)) === 0, 'the image');
  assert.ok(p.con.sent.every(m => !m.data || m.data.length <= 40000), 'a piece is 40,000 characters at most');
  assert.ok(!p.con.sent.some(m => typeof m === 'string'), 'the page itself sends the radio nothing');
  assert.deepEqual(steps, ['confirm', 'write']);
  assert.deepEqual(r, { release: '1.0', matches: true, stock: false });
  assert.deepEqual(p.marks, [], 'the connector keeps the note, not the page');
  p.done();
});

test('handed over before the tap, the tap only starts it', async () => {
  const p = await page();
  await p.u.prepare(NEW, { release: '1.0' });
  const n = p.con.sent.length;
  assert.equal(p.con.wrote, undefined);
  await p.u.write(NEW, null, { release: '1.0', sure: true, older: true });
  assert.deepEqual(p.con.sent.slice(n), [{ write: SHA }]);
  p.done();
});

test('a tap too long ago: it says so, and the next tap finds the image there again', async () => {
  const p = await page({ finger: false });
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), e => e.kind === 'refused' && /finger on the page/.test(e.message));
  const n = p.con.sent.length;
  p.con.finger = true;
  await p.u.write(NEW, null, { sure: true, older: true });
  assert.deepEqual(p.con.sent.slice(n), [{ write: SHA }]);
  p.done();
});

test('no backup, a lost piece, another model: nothing starts', async () => {
  let p = await page();
  p.u.backupId = null;
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), /Back up the radio first/);
  p.u.backupId = 'b1';
  await assert.rejects(p.u.write(image(4096, 0x20), null, { sure: true, older: true }), e => e.kind === 'refused');
  assert.ok(!p.con.sent.some(m => m.image || m.write));
  p.done();
  p = await page({ lose: 2 });
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), /didn't get here whole/);
  assert.ok(!p.con.sent.some(m => m.write));
  p.done();
});

test('while the radio sends the page starts nothing; once it is off the next tap does', async () => {
  const p = await page();
  p.s.state = { flags: 1 };
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), e => e.kind === 'refused' && e.message === 'The radio is sending. Nothing was written.');
  assert.ok(!p.con.sent.some(m => m.image || m.write));
  p.s.state = { flags: 0 };
  await p.u.write(NEW, null, { sure: true, older: true });
  assert.ok(p.con.wrote);
  p.done();
});

test('what the connector says at a bad end is what the person reads; silence too has words', async () => {
  let p = await page({ tells: [{ end: 'stopped', why: 'The update stopped: x.' }] });
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), e => e.kind === 'stopped' && e.message === 'The update stopped: x.');
  p.done();
  p = await page({ tells: [DONE[0]] });
  await assert.rejects(p.u.write(NEW, null, { sure: true, older: true }), e => e.kind === 'waiting' && /says nothing more/.test(e.message));
  p.done();
});

test('a page opened while the connector writes follows it; one that may not write has no door', async () => {
  const p = await page();
  let got = null;
  PageTransport.stray = m => { got = m; };
  p.door.onmessage({ update: DONE[1] });
  assert.equal(got.update.step, 'write');
  const steps = [], end = p.u.follow(x => steps.push(x.step), got);
  p.door.onmessage({ update: DONE[2] });
  assert.deepEqual(await end, { release: '1.0', matches: true, stock: false });
  assert.deepEqual(steps, ['write']);
  p.done();
  const q = await page({ writes: false });
  assert.equal(PageTransport.firmware(), null);
  // while the connector writes the radio is away, and the page may not write: it hears the update to its end all the same
  await assert.rejects(q.u.follow(null, { update: DONE[1] }), /can't write the radio's firmware now/);
  const on = q.u.follow(null, { update: DONE[1] }, PageTransport.hears);
  q.door.onmessage({ update: DONE[2] });
  assert.equal((await on).release, '1.0');
  q.done();
});
