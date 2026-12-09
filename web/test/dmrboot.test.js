'use strict';
// The DMR boot block's finder and send (dmrboot.js). Made-up blocks only: random bytes made here, their SHA-256
// worked out here and passed in as the forms' table; a stub radio that encodes and decodes each message through
// oproto.js and checks as firmware/dmrboot does.
const test = require('node:test');
const assert = require('node:assert/strict');
const { createHash, randomBytes } = require('node:crypto');
const O = require('../oproto.js');
const D = require('../dmrboot.js');

const sha = b => createHash('sha256').update(b).digest('hex');
const rnd = n => new Uint8Array(randomBytes(n));
const cat = (...xs) => { const o = new Uint8Array(xs.reduce((n, x) => n + x.length, 0)); let i = 0; for (const x of xs) { o.set(x, i); i += x.length; } return o; };
// a form 0 and a form 3 (two bytes changed), and the table that finds them
function made() {
  const b0 = rnd(D.LEN), b3 = Uint8Array.from(b0);
  b3[0x34C] ^= 0x5A; b3[0x352] ^= 0xA5;
  const forms = { 0: { sha256: sha(b0), weak: D.weak(b0), changed: [] }, 3: { sha256: sha(b3), weak: D.weak(b3), changed: [0x34C, 0x352] } };
  return { b0, b3, forms };
}

test('dmrboot: the forms table is the design\'s', () => {
  assert.equal(D.FORMS[0].sha256, '743515b9f7cd90737c1fff29b652b7558bc5a56487ec38df4fdea8877e7a619a');
  assert.equal(D.FORMS[3].sha256, '5348d6ac5afe87b7bb4143e7d941cfe6d0ed65821b6980a0376d304621bd29ff');
  assert.deepEqual(D.FORMS[3].changed, [0x34C, 0x352]);
});

test('dmrboot: finds each form at any offset, form 3 from form 0', async () => {
  const { b0, b3, forms } = made();
  for (const off of [0, 1, 777, 4093]) {
    const data = cat(rnd(off), b0, rnd(off % 3 ? 300 : 0));
    const f = await D.find(data, forms);
    assert.equal(f.get(0).offset, off); assert.deepEqual(f.get(0).block, b0);
    assert.equal(f.get(3).offset, off); assert.deepEqual(f.get(3).block, b3);
  }
  const only3 = await D.find(cat(rnd(99), b3, rnd(10)), forms);
  assert.equal(only3.get(3).offset, 99); assert.equal(only3.has(0), false);
});

test('dmrboot: finds nothing in a file without it', async () => {
  const { b0, forms } = made();
  assert.equal((await D.find(rnd(20000), forms)).size, 0);
  const near = Uint8Array.from(b0); near[1000] ^= 1;
  assert.equal((await D.find(cat(rnd(50), near, rnd(50)), forms)).size, 0);
  assert.equal((await D.find(b0.subarray(0, D.LEN - 1), forms)).size, 0);
  assert.equal(await D.derive(near, forms[3].sha256, forms[3].changed), null);
});

test('dmrboot: the payloads and the state read', async () => {
  const { b0 } = made();
  const p = await D.beginPayload(3, b0);
  assert.equal(p.length, 35); assert.equal(p[0], 3); assert.equal(p[1] | (p[2] << 8), 2048);
  assert.equal(Buffer.from(p.subarray(3)).toString('hex'), sha(b0));
  assert.deepEqual(Array.from(D.chunkPayload(512, new Uint8Array([7, 8]))), [0, 2, 7, 8]);
  const st = D.stateParse(new Uint8Array([0, 0xFF, 0, 8, 4, 3, 0, 1, 0]));
  assert.deepEqual(st, { result: 0, form: 0xFF, next: 2048, stored: [true, false, true, false], hashOk: [true, false, false, false] });
  assert.equal(D.stateParse(new Uint8Array([0, 0xFF, 0, 8, 4, 3])), null);
  assert.equal(O.needsControl(O.T.DMRBOOT_BEGIN, {}) && O.needsControl(O.T.DMRBOOT_CHUNK, {}) && O.needsControl(O.T.DMRBOOT_END, {}), true);
  assert.equal(O.needsControl(O.T.DMRBOOT_STATE, {}), false);
});

// a radio that checks as firmware/dmrboot: the forms' hashes, in-order chunks, the SHA-256 at END
function radio(forms, opts = {}) {
  const store = {}, log = [];
  let rx = null;
  const state = r => {
    const p = new Uint8Array(9);
    p[0] = r; p[1] = rx ? rx.form : 0xFF; p[2] = rx ? rx.next & 0xFF : 0; p[3] = rx ? rx.next >> 8 : 0; p[4] = 4;
    for (let f = 0; f < 4; f++) p[5 + f] = store[f] ? 3 : 0;
    return p;
  };
  const answer = (type, p) => {
    log.push(type);
    if (type === O.T.DMRBOOT_BEGIN) {
      const f = forms[p[0]];
      if (!f) return state(1);
      if ((p[1] | (p[2] << 8)) !== 2048) return state(2);
      if (Buffer.from(p.subarray(3)).toString('hex') !== f.sha256 || opts.refuse) { rx = null; return state(3); }
      rx = { form: p[0], next: 0, buf: new Uint8Array(2048) }; return state(0);
    }
    if (type === O.T.DMRBOOT_CHUNK) {
      const off = p[0] | (p[1] << 8);
      if (!rx) return state(5);
      if (off !== rx.next) { rx = null; return state(4); }
      rx.buf.set(p.subarray(2), off); rx.next += p.length - 2; return state(0);
    }
    if (type === O.T.DMRBOOT_END) {
      if (!rx || rx.next !== 2048 || sha(rx.buf) !== forms[rx.form].sha256) { rx = null; return state(3); }
      store[rx.form] = rx.buf; rx = null; return state(0);
    }
    return state(0);
  };
  return {
    store, log,
    has(cap) { return cap === O.Cap.DMRBOOT; },
    async request(type, fields, replies) {
      assert.deepEqual(replies, [O.T.DMRBOOT_STATE]);
      const sent = O.decodePayload(type, O.encodePayload(type, fields));   // through the codec both ways
      const back = answer(type, sent.raw || new Uint8Array(0));
      return O.decodePayload(O.T.DMRBOOT_STATE, O.encodePayload(O.T.DMRBOOT_STATE, { raw: back }));
    },
  };
}

test('dmrboot: sends each form whole, in order, then reads the state', async () => {
  const { b0, b3, forms } = made();
  const r = radio(forms);
  const page = new D.DmrBootPage(r);
  await page.findIn(cat(rnd(5000), b0, rnd(100)), forms);
  const says = [];
  const st = await page.send(t => says.push(t));
  assert.deepEqual(r.store[0], b0); assert.deepEqual(r.store[3], b3);
  assert.equal(r.log.filter(t => t === O.T.DMRBOOT_CHUNK).length, 2 * 2048 / D.CHUNK);
  assert.deepEqual(st.stored, [true, false, false, true]);
  assert.match(D.stateWords(st), /Form 0 \(DMR\): stored\. Form 3 \(dPMR\): stored\./);
  assert.equal(says.length, 8);
});

test('dmrboot: a refusal stops the send and says why', async () => {
  const { b0, forms } = made();
  const r = radio(forms, { refuse: true });
  const page = new D.DmrBootPage(r);
  await page.findIn(b0, forms);
  await assert.rejects(page.send(), /Form 0 not stored: the SHA-256 doesn't match\./);
  assert.equal(Object.keys(r.store).length, 0);
  await assert.rejects(new D.DmrBootPage(r).send(), /No boot block found yet/);
});

test('dmrboot: a radio without capability bit 30 is sent nothing', async () => {
  const { b0, forms } = made();
  const r = radio(forms);
  const page = new D.DmrBootPage(Object.assign({}, r, { has: () => false }));
  await page.findIn(b0, forms);
  await assert.rejects(page.send(), /update the radio first/);
  assert.equal(r.log.length, 0); assert.equal(Object.keys(r.store).length, 0);
});
