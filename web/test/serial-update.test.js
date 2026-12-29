'use strict';
// web/serial-update.js against a fake radio that follows the writer's rules (firmware/fwwriter/fwwriter.c): the app
// answers FLASH_READ, UPDATE_GET and UPDATE_BEGIN (the confirm, the refusals); after ▶ the writer erases, takes the
// chunks in order only (bad CRC: status 1, not the next offset: 2, a flash error: 3 with the sector's start), holds
// the first chunk until the end, checks the SHA-256, then restarts. Frames go through the real codec and link.js's
// Session. The link drops, the chunk losses and the refusals are injected. No device.
const test = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const O = require('../oproto.js');
const L = require('../link.js');
const I = require('../fwimage.js');
const S = require('../serial-update.js');
const R = require('../relink.js');

const T = O.T, SECTOR = I.SECTOR, SIZE = I.APP_END - I.APP_BASE;
const hash = b => new Uint8Array(crypto.createHash('sha256').update(b).digest());
// a startable image of n bytes: stack pointer in AXI SRAM, a Thumb reset vector inside it, the rest a pattern
function image(n, seed) {
  const b = new Uint8Array(n);
  for (let i = 8; i < n; i++) b[i] = (i * 31 + seed) & 0xFF;
  const dv = new DataView(b.buffer);
  dv.setUint32(0, 0x24080000, true); dv.setUint32(4, I.APP_BASE + 0x401, true); dv.setUint32(28, 0x4D504F02, true);   // for model 1, the fake radio
  return I.checkImage(b).padded;
}

// fwwriter.c's layout rows, by model: the PMR-171 (6) lets stock mode reach sector 11; its store is 10-13, of which
// the running firmware erases 12-13 (su_stock_erase) and the writer 10-11 when BEGIN asks; else the writer erases 10-11 only as far as the file reaches
const ROWS = { 6: { last: 11, store: [10, 13] } };

class FakeRadio {
  constructor(o = {}) {
    this.o = o;
    this.model = o.model || 1; this.row = ROWS[this.model] || null;   // model 1 by default: no layout row
    this.last = o.caps & O.Cap.UPD11 ? 11 : 9;                               // layout-11-2: 1-11 with bit 31
    this.flash = new Uint8Array(this.row ? 15 * SECTOR : this.last * SECTOR).fill(0xFF);   // from sector 1; with a row, to sector 15
    this.flash.set(image(3 * SECTOR + 1000, 1));            // the old firmware: sectors 1-4 hold data
    if (this.row) { this.flash.fill(0x5A, 9 * SECTOR, 13 * SECTOR); if (!o.code) for (const n of [9, 10]) this.flash.set(Buffer.from('P171stor'), n * SECTOR);   // an old settings page in each, else code
      this.flash.fill(0xC5, 13 * SECTOR); }   // the store 10-13, the unit's 14-15
    this.boot = new Uint8Array(SECTOR).fill(0xB0);          // sector 0: nothing here writes it
    this.log = [];                                          // every erase and write by sector, in order: 'store 12', 'erase 1', 'write 1'
    this.mode = 'app'; this.caps = o.caps === undefined ? O.Cap.UPDATE : o.caps; this.release = 'OpenPMR 1.0';
    this.w = null; this.confirm = false; this.t = null; this.down = false;
    this.chunks = 0; this.offsets = []; this.acks = []; this.reads = []; this.inflight = 0; this.maxInflight = 0;
    this.order = []; this.begins = 0; this.hellos = 0;
  }
  transport() {
    const r = this, t = { up: false, dec: new O.Decoder(), onData: null, onClose: null };
    t.open = async () => { if (r.down) throw new Error('no port'); t.up = true; r.t = t; };
    t.write = b => r.rx(t, b);
    t.close = async () => { t.up = false; if (r.t === t) r.t = null; };
    return t;
  }
  out(t, type, fields, seq) {
    const b = O.encode(type, seq, fields);
    setImmediate(() => { if (type === T.UPDATE_ACK) this.inflight--; if (t.up && t.onData) t.onData(b); });   // the page's window: sent, not yet answered
  }
  drop() {                                                  // the cable out, or Bluetooth out of range
    const t = this.t;
    if (!t) return;
    t.up = false; this.t = null;
    if (this.w && this.w.state === 4) this.w.state = 9;
    setImmediate(() => { if (t.onClose) t.onClose('lost'); });
  }
  push() { if (this.t) this.out(this.t, T.UPDATE_STATE, this.state(), 0); }
  used(n) { return this.flash.subarray((n - 1) * SECTOR, n * SECTOR).some(x => x !== 0xFF); }
  page(n) { return n >= 10 && Buffer.from(this.flash.subarray((n - 1) * SECTOR, (n - 1) * SECTOR + 8)).toString('latin1') === 'P171stor'; }   // an old settings page
  held() { let h = 0; for (let n = 1; n <= this.last; n++) if (this.used(n) && !this.page(n)) h |= 1 << n; return h; }
  state(size) {
    const w = this.mode === 'writer' ? this.w : null;
    const f = { state: this.confirm ? 1 : 0, reason: 0, next: 0, size: 0, sha256: new Uint8Array(32), erased: 0, to_erase: 0, held: this.held() };
    if (w) Object.assign(f, { state: w.state, reason: w.reason, next: w.next, size: w.size, sha256: w.sha, erased: w.erased, to_erase: w.list.length });
    if (size !== undefined) Object.assign(f, { size, sha256: hash(this.flash.subarray(0, size)) });
    return f;
  }
  rx(t, bytes) {
    if (t.up && this.mode === 'stock') this.toStock = (this.toStock || 0) + 1;   // bytes the stock firmware's CAT parser would see
    if (!t.up || this.mode === 'stock') return;            // the stock firmware: no open protocol, so no answer
    for (const fr of t.dec.feed(bytes, Date.now())) {
      const f = O.decodePayload(fr.type, fr.payload);         // the page's frames all decode, or the test fails
      if (fr.type === T.BYE) this.byes = (this.byes || 0) + 1;
      if (fr.type === T.UPDATE_CHUNK) { this.inflight++; this.maxInflight = Math.max(this.maxInflight, this.inflight); }
      if (this.o.hook && this.o.hook(this, fr, f) === false) { if (fr.type === T.UPDATE_CHUNK) this.inflight--; continue; }
      this.handle(t, fr, f);
    }
  }
  handle(t, fr, f) {
    const say = (type, g) => this.out(t, type, g, fr.seq);
    const unknown = () => say(T.ERROR, { code: O.Err.UNKNOWN_TYPE, about_type: fr.type, about_seq: fr.seq, detail: 0 });
    const writer = this.mode === 'writer';
    const update = [T.HELLO, T.PING, T.BYE].includes(fr.type) || (fr.type >= 0xB8 && fr.type <= 0xBF);
    if (writer && this.o.busy && !update) return say(T.ERROR, { code: O.Err.BUSY, about_type: fr.type, about_seq: fr.seq, detail: 0 });
    switch (fr.type) {
      case T.STATE_GET: return unknown();                   // the page's start-up asks; this fake app keeps no state
      case T.HELLO:
        this.hellos++;
        say(T.HELLO_ACK, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, model: this.model, variant: 0,
          caps: writer ? O.Cap.UPDATE : this.caps, access: O.Access.CONTROL, release: writer ? 'updater' : this.release, caps2: writer ? 0 : this.o.caps2 });
        if (writer) this.push();
        return;
      case T.FLASH_READ:
        if (this.o.noRead) return unknown();
        this.reads.push(f.offset);
        return say(T.FLASH_DATA, { offset: f.offset, data: this.flash.subarray(f.offset, f.offset + f.length) });
      case T.UPDATE_GET: return !writer && !(this.caps & O.Cap.UPDATE) ? unknown() : say(T.UPDATE_STATE, this.state(f.size));
      case T.UPDATE_BEGIN:
        this.begins++;
        if (writer && this.o.partWay) return say(T.UPDATE_STATE, Object.assign(this.state(), { state: 2, reason: 6, size: 1127552 }));
        if (writer) { this.start(f); say(T.UPDATE_STATE, this.state()); this.erase(); return; }
        if (this.o.refuse) return say(T.UPDATE_STATE, Object.assign(this.state(), { state: 2, reason: this.o.refuse }));
        this.confirm = true; this.pending = f; this.flags = f.flags;
        say(T.UPDATE_STATE, this.state());
        if (this.o.press !== false) setTimeout(() => (this.o.cancel ? this.cancel() : this.press()), 5);
        return;
      case T.UPDATE_CHUNK: return writer ? this.chunk(say, f) : unknown();
      case T.UPDATE_END: return writer ? this.end() : unknown();
      default: return;                                      // TIME_SET and the rest: not this test's
    }
  }
  cancel() { this.confirm = false; this.push(); }
  press() {                                                 // the notice's 5 s on the radio: the handoff to the writer
    if ((this.pending.flags & O.UPD_FLAG_ERASE) && this.row)   // su_stock_erase, only when asked: the store, once, before the handoff
      for (let n = this.row.last + 1; n <= this.row.store[1]; n++) { this.flash.fill(0xFF, (n - 1) * SECTOR, n * SECTOR); this.log.push('store ' + n); }
    this.confirm = false; this.mode = 'writer'; this.start(this.pending);
    if (this.o.bluetooth) { this.push(); this.erase(); } else { this.drop(); this.gone(); this.o.eraseMs ? setTimeout(() => this.erase(), this.o.eraseMs) : this.erase(); }
  }
  gone() {                                                  // USB: the port leaves the bus while the radio changes program
    if (!this.o.goneMs) return;
    this.down = true;
    setTimeout(() => { this.down = false; }, this.o.goneMs);
  }
  start(f) {
    const last = Math.ceil(f.size / SECTOR), row = f.flags && this.row, top = row ? row.last : this.last, ask = !!(row && f.flags & O.UPD_FLAG_ERASE);
    // fwwriter.c plan_erase: asked for, a sector of 10-11 with an old settings page first; past the file, all but such a page
    const list = [];
    for (let n = 10; ask && n <= top; n++) if (this.page(n)) list.push(n);
    for (let n = 1; n <= top; n++) if (!list.includes(n) && (n <= last || (ask && n >= row.store[0]) || (this.used(n) && !this.page(n)))) list.push(n);
    this.w = { size: f.size, sha: f.sha256, first: f.first, next: 0, state: 3, reason: 0, erased: 0, list, held0: null, flashErr: 0 };
  }
  erase() {
    const w = this.w;
    for (const n of w.list) { this.flash.fill(0xFF, (n - 1) * SECTOR, n * SECTOR); w.erased++; this.log.push('erase ' + n); }
    w.state = 4; this.push();
  }
  chunk(say, f) {
    const w = this.w;
    this.chunks++; this.offsets.push(f.offset);
    const ack = status => { this.acks.push(status); say(T.UPDATE_ACK, { next: w.next, status }); };
    if (O.crc32(f.data) !== f.crc) return ack(1);
    if (f.offset !== w.next) return ack(2);
    if (this.o.flashError && this.o.flashError(this, f)) {
      const s0 = Math.floor(f.offset / SECTOR) * SECTOR;
      this.flash.fill(0xFF, s0, s0 + SECTOR); w.next = s0;
      return ack(3);
    }
    if (f.offset === 0) { assert.deepEqual(f.data.subarray(0, 32), w.first); w.held0 = f.data.slice(); }   // the vectors: last
    else {
      this.flash.set(f.data, f.offset);
      for (let n = Math.floor(f.offset / SECTOR); n <= Math.floor((f.offset + f.data.length - 1) / SECTOR); n++) this.log.push('write ' + (n + 1));
    }
    w.next += f.data.length; w.state = 4;
    ack(0);
    if (this.o.dropAt === this.chunks) { this.o.dropAt = 0; if (this.o.stayDown) this.down = true; this.drop(); }
  }
  end() {
    const w = this.w;
    if (w.next < w.size) return;
    w.state = 5; this.push();
    const all = this.flash.slice(0, w.size);
    all.set(w.held0, 0);
    if (this.o.damage) all[w.size - 1] ^= 1;
    if (!hash(all).every((x, i) => x === w.sha[i])) { w.state = 8; w.reason = 8; this.push(); return; }
    this.flash.set(w.held0, 0); this.order.push('vectors'); this.log.push('write 1');
    w.state = 7; if (!this.o.missDone) this.push();         // missDone: the restart beats DONE to the page
    setTimeout(() => {                                      // the reboot into the new firmware
      this.mode = this.o.stock ? 'stock' : 'app'; this.w = null; this.release = this.o.newRelease || 'OpenPMR 1.1';
      if (this.o.oldApp) this.caps = 0;
      if (!this.o.bluetooth) { this.drop(); this.gone(); }
    }, 5);
  }
}

// The page's wait for an ACK is a real-clock timer, and a run that times out sends the chunks again. The stand-in answers
// on setImmediate, so a host stall longer than the wait made a late ACK lose to the timer (a forced 150 ms stall failed
// "write over Bluetooth"). Most tests never need the wait to run out, so it is 1.5 s; only a test that loses an ACK on
// purpose asks for a short one (ackMs). A dropped link still ends a write after one wait.
const ACK_MS = 1500;
// The confirm and restart waits run on the real clock too. The stand-in presses ▶ 5 ms after UPDATE_BEGIN and restarts
// 5 ms after the image checks out, but the handoff takes host time: from the BEGIN answer to the writer's first state
// was 0.3 s over Bluetooth and 1 s over USB with this file alone at load 21 on 8 CPUs, and a 2 s confirm wait ran out
// under load ("The radio didn't start the update"). No test here waits on either running out except the one that
// never presses (confirmMs: 50), so both stay at the page's own scale.
const CONFIRM_MS = 45000, DONE_MS = 60000;

// the page's side: one link at a time, reopened by reconnect() (no picker) unless the radio is down
function rig(o = {}) {
  const radio = new FakeRadio(o), store = I.memoryStore();
  let s = null;
  const open = async () => { s = new L.Session(radio.transport(), { replyMs: 2000 }); await s.open(); return true; };
  const opts = { store, session: () => s, reconnect: () => (s && s.connected ? Promise.resolve(true) : open().catch(() => false)),
    bluetooth: () => !!o.bluetooth, sleep: ms => new Promise(r => setTimeout(r, Math.min(ms, 5))), ackMs: o.ackMs || ACK_MS, linkCapMs: 300,
    confirmMs: o.confirmMs || CONFIRM_MS, doneMs: o.doneMs || DONE_MS, known: o.known, hold: o.hold };
  return { radio, store, opts, open, upd: new S.SerialUpdate(opts), session: () => s };
}
const NEW = image(2 * SECTOR + 5000, 7);
async function backedUp(o) { const r = rig(o); await r.open(); await r.upd.backup(); return r; }
const written = r => r.radio.flash.subarray(0, NEW.length);

test('the path: the radio\'s writer with bit 28, else a USB stick', async () => {
  const a = rig(), b = rig({ caps: 0 });
  await a.open(); await b.open();
  assert.equal(S.pathFor(a.session()), 'serial');
  assert.equal(S.pathFor(b.session()), 'stick');
  assert.equal(S.pathFor(null), 'stick');
});

test('store-v3-2: HELLO_ACK bit 30 names the CHS2 store; without it the older layout; no words with no radio', async () => {
  const a = rig({ caps: O.Cap.UPDATE | O.Cap.CHS2 }), b = rig();
  await a.open(); await b.open();
  assert.equal(O.Cap.CHS2, 1 << 30);
  assert.match(S.storeWords(a.session()), /^Settings store: CHS2 /);
  assert.match(S.storeWords(b.session()), /older layout/);
  assert.equal(S.storeWords(null), '');
});

test('fix-6-1 4: both store lines warn that going back and updating again changes settings', async () => {
  const a = rig({ caps: O.Cap.UPDATE | O.Cap.CHS2 }), b = rig();
  await a.open(); await b.open();
  assert.match(S.storeWords(a.session()), /older build .* TX lock set since is gone.* dropped at the next update/);
  assert.match(S.storeWords(b.session()), /run a CHS2 build before.* drops changes made since.* TX lock/);
});

test('backup: FLASH_READ sector by sector, the blank sectors skipped, a startable verdict, kept and pruned', async () => {
  const r = rig();
  await r.open();
  for (let i = 0; i < 4; i++) await r.store.add({ time: i, bytes: r.radio.flash.slice(), bootable: true, why: '' });
  const saved = [];
  r.upd.o.save = rec => saved.push(rec);
  const rec = await r.upd.backup();
  assert.ok(Buffer.compare(rec.bytes, r.radio.flash) === 0, 'the same bytes');
  assert.ok(rec.bootable);
  assert.equal(saved.length, 1);
  assert.ok(r.radio.reads.every(off => off < 4 * SECTOR), 'only sectors 1-4 read');
  assert.equal(Math.min(...r.radio.reads), 0);
  assert.equal((await r.store.all()).filter(x => x.bootable).length, 3, 'the newest 3 startable kept');
});

test('backup with bit 28 when the running app says no sector is held: all 9 read (test.3 answered held 0)', async () => {
  const r = rig();
  await r.open();
  r.radio.held = () => 0;
  const rec = await r.upd.backup();
  assert.ok(Buffer.compare(rec.bytes, r.radio.flash) === 0, 'the same bytes');
  assert.ok(Math.max(...r.radio.reads) >= 8 * SECTOR, 'sector 9 read too');
});

test('backup without bit 28: all 9 sectors read', async () => {
  const r = rig({ caps: 0 });
  await r.open();
  const rec = await r.upd.backup();
  assert.ok(Buffer.compare(rec.bytes, r.radio.flash) === 0, 'the same bytes');
  assert.ok(Math.max(...r.radio.reads) >= 8 * SECTOR);
});

test('write over USB: the confirm, a window of 16, chunks in order, vectors last, the restart checked, the mark cleared', async () => {
  const r = await backedUp({ newRelease: 'OpenPMR 1.1' });
  const steps = new Set();
  const out = await r.upd.write(NEW, p => steps.add(p.step), { release: 'OpenPMR 1.1' });
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.equal(out.release, 'OpenPMR 1.1'); assert.ok(out.matches); assert.equal(out.checked, 'page');
  assert.ok(r.radio.maxInflight > 4 && r.radio.maxInflight <= 16, 'window ' + r.radio.maxInflight);
  assert.deepEqual(r.radio.offsets, r.radio.offsets.slice().sort((a, b) => a - b));
  assert.ok(r.radio.acks.every(a => a === 0));
  for (const k of ['confirm', 'write', 'check']) assert.ok(steps.has(k), k);
  assert.equal(await r.store.getMark(), null);
  assert.ok(r.radio.flash.subarray(NEW.length, 4 * SECTOR).every(x => x === 0xFF), 'the old tail erased');
});

test('write over Bluetooth: a window of 4, the link stays up, HELLO again to the writer and to the new firmware', async () => {
  const r = await backedUp({ bluetooth: true });
  const out = await r.upd.write(NEW, null, {});
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.ok(r.radio.maxInflight <= 4 && r.radio.maxInflight >= 2, 'window ' + r.radio.maxInflight);
  assert.ok(r.radio.hellos >= 3);
  assert.equal(out.release, 'OpenPMR 1.1');
});

test('a bad CRC and a lost chunk: the radio\'s next offset sent again, the image whole', async () => {
  let n = 0;
  const r = await backedUp({ ackMs: 100, hook: (radio, fr, f) => {   // the lost chunk is found by the ACK wait running out
    if (fr.type !== T.UPDATE_CHUNK) return true;
    n++;
    if (n === 5) { f.crc ^= 1; }                            // damaged on the way
    return n !== 40;                                        // lost on the way
  } });
  await r.upd.write(NEW);
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.ok(r.radio.acks.includes(1) && r.radio.acks.includes(2));
});

test('a flash error: sent again from the sector\'s start', async () => {
  let once = true;
  const r = await backedUp({ flashError: (radio, f) => f.offset >= SECTOR + 4096 && once && !(once = false) });
  await r.upd.write(NEW);
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.ok(r.radio.acks.includes(3));
});

test('5 refusals at one offset: stopped, the radio waiting, the USB cable suggested on Bluetooth', async () => {
  const r = await backedUp({ bluetooth: true, hook: (radio, fr, f) => { if (fr.type === T.UPDATE_CHUNK && f.offset === 10 * 992) f.crc ^= 1; return true; } });
  await assert.rejects(r.upd.write(NEW), e => e.kind === 'waiting' && /USB cable/.test(e.message) && /Continue the update/.test(e.message));
  assert.ok((await r.store.getMark()).image, 'the image kept for Continue');
});

test('a lost link mid-write: the radio waits; Continue resumes at its next offset with the same image', async () => {
  const r = await backedUp({ dropAt: 60, stayDown: true });
  await assert.rejects(r.upd.write(NEW), e => e.kind === 'waiting' && /radio is waiting/.test(e.message));
  const at = r.radio.w.next, sentBefore = r.radio.offsets.length;
  assert.equal(r.radio.w.state, 9);
  r.radio.down = false;
  const page = new S.SerialUpdate(r.opts);                  // the tab opened again: the mark and the image from the store
  await page.load();
  assert.ok(page.waiting());
  await page.resume();
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.equal(Math.min(...r.radio.offsets.slice(sentBefore)), at, 'nothing before the radio\'s next offset sent again');
  assert.equal(r.radio.begins, 1);
  assert.equal(await r.store.getMark(), null);
});

test('refusals in plain words, nothing changed, the mark gone', async () => {
  for (const [why, words] of [[1, /transmitting/], [3, /battery is under the low-battery warning level/], [4, /too low/], [5, /another model/]]) {
    const r = await backedUp({ refuse: why });
    const before = r.radio.flash.slice();
    await assert.rejects(r.upd.write(NEW), e => e.kind === 'refused' && words.test(e.message));
    assert.ok(Buffer.compare(r.radio.flash, before) === 0, 'the flash as wanted');
    assert.equal(await r.store.getMark(), null);
  }
  const c = await backedUp({ cancel: true });
  await assert.rejects(c.upd.write(NEW), e => e.kind === 'refused' && /cancelled on the radio/.test(e.message));
  const q = await backedUp({ press: false, confirmMs: 50 });
  await assert.rejects(q.upd.write(NEW), e => e.kind === 'refused' && /didn't start the update/.test(e.message));
  const none = rig();
  await none.open();
  await assert.rejects(none.upd.write(NEW), /Back up the radio first/);
});

test('the image doesn\'t arrive whole: the writer\'s failure in plain words, the mark kept', async () => {
  const r = await backedUp({ damage: true });
  await assert.rejects(r.upd.write(NEW), e => e.kind === 'stopped' && /didn't arrive whole/.test(e.message));
  assert.ok(await r.store.getMark());
});

test('after the writer failed, Continue begins the same file again: an OpenPMR image and a stock one', async () => {
  const file = image(3 * SECTOR + 992, 9), known = [{ model: 6, name: 'made-up stock', size: file.length, sha256: Buffer.from(hash(file)).toString('hex') }];
  for (const [r, img, opts] of [[await backedUp({ damage: true }), NEW, null],
    [await backedUp({ model: 6, stock: true, known, damage: true }), file, { model: 6, stock: true, release: 'made-up stock' }]]) {
    await assert.rejects(r.upd.write(img, null, opts), e => e.kind === 'stopped' && /Press "Continue the update" to write it again/.test(e.message));
    const n = r.radio.begins;
    r.radio.o.damage = false;
    await r.upd.resume();
    assert.equal(r.radio.begins, n + 1, 'UPDATE_BEGIN sent once more');
    assert.equal(await r.store.getMark(), null);
  }
});

test('a new firmware without UPDATE_GET: the writer\'s own check stands', async () => {
  const r = await backedUp({ oldApp: true });
  const out = await r.upd.write(NEW);
  assert.equal(out.checked, 'radio');
  assert.equal(await r.store.getMark(), null);
});

// "Write the stock firmware" pressed, its handler cut from update-ui.js: what the question is asked with and what is written
test('the stock button: the tick as it stands goes into the question and the write; a no writes nothing', async () => {
  const src = require('node:fs').readFileSync(require('node:path').join(__dirname, '../update-ui.js'), 'utf8');
  const cut = src.match(/\$\('upd-stock-write'\)\.addEventListener\('click', (async \(\) => \{[\s\S]*?\n  \})\);/);
  assert.ok(cut, 'the handler is found');
  for (const erase of [false, true]) for (const yes of [true, false]) {
    const asked = [], wrote = [], stockFw = { image: new Uint8Array(8), model: 6, variant: 255, name: 'made-up stock' };
    const press = new Function('stockFw', '$', 'S', 'session', 'window', 'updRun', 'updWrite', 'upd', 'onStep', 'updAbout', 'updSay', 'sure', 'return ' + cut[1])(stockFw,
      id => { assert.equal(id, 'upd-stock-erase'); return { checked: erase }; }, { stockAsk: (i, e) => { asked.push(e); return 'q'; }, storeHere: () => true },
      {}, {}, f => f(), f => f(), { write: (img, step, o) => wrote.push(o) }, null, () => [], null, async (about, tell, words) => { assert.equal(words, 'q'); return yes; });
    await press();
    assert.deepEqual(asked, [erase]);
    assert.deepEqual(wrote, yes ? [{ model: 6, variant: 255, release: 'made-up stock', stock: true, erase }] : []);
  }
});

test('the stock question says which version to take, and claims nothing about what a stock version does to OpenPMR\'s store', () => {
  const small = new Uint8Array(1000), page = require('node:fs').readFileSync(require('node:path').join(__dirname, '../index.html'), 'utf8');
  for (const words of [S.stockAsk(small, false, true), S.stockAsk(small, true, true), S.stockAsk(new Uint8Array(1369200), false, false), page])
    assert.match(words, /Take the version your radio had before OpenPMR/);
  assert.match(S.stockAsk(small, false, true), /isn't known.*STORE MAY BE OLD/);
  assert.match(S.stockAsk(small, true, true), /the erase may not be complete/);
  const old = /old settings and keys from an earlier (version|OpenPMR)[^.]*TX lock as it was then/;   // after a cut with the tick on
  assert.match(S.stockAsk(small, true, true), old); assert.match(page, old);
  assert.doesNotMatch(S.stockAsk(small, false, true) + S.stockAsk(new Uint8Array(1369200), false, false), old);
  assert.match(S.stateWords({ state: S.ST.IDLE, reason: 0 }, true, true), old);
  assert.doesNotMatch(S.stateWords({ state: S.ST.IDLE, reason: 0 }, true, false), old);
  assert.match(S.stateWords({ state: S.ST.REFUSED, reason: 7 }, true, true), /old settings and keys from an earlier OpenPMR may be back/);
  assert.doesNotMatch(S.stockAsk(small, false, true) + page, /OpenPMR finds them/);
});

// The page as app.js and update-ui.js run it in the app, over its own bridge (no navigator.serial): the radio found again
// by its USB ids and serial number (another radio of the same model on the bus), HELLO, then app.js's start-up requests.
function appRig(o) {
  const radio = new FakeRadio(Object.assign({ busy: true, goneMs: 1500, eraseMs: 2500, newRelease: 'OpenPMR 1.1' }, o)), store = I.memoryStore();
  const me = { path: '/dev/ttyACM0', vid: 0x5680, pid: 0x5740, serial: 'A2A' };
  const other = { path: '/dev/ttyACM1', vid: 0x5680, pid: 0x5740, serial: 'B07' };
  let s = null;
  const startUps = [], opened = [];
  const connect = async port => {                           // app.js connect(): its session, closed when start-up fails
    opened.push(port.path);
    s = new L.Session(radio.transport(), { replyMs: 2000 });
    try {
      const ack = await s.open();
      await R.startUp(ack, async () => {
        startUps.push(ack.release);
        await s.getState().catch(e => { if (e.code !== O.Err.UNKNOWN_TYPE) throw e; });
      });
    } catch (e) { await s.close().catch(() => {}); }
  };
  const win = { pmrApp: { session: () => s,
    reconnect: () => R.reconnect({ last: me, session: () => s, connect, ports: async () => (radio.down ? [other] : [other, me]) }) } };
  const upd = new S.SerialUpdate({ store, session: () => R.updateSession(win, null), reconnect: R.updateReconnect(win),
    bluetooth: () => false, sleep: ms => new Promise(r => setTimeout(r, Math.min(ms, 50))), ackMs: ACK_MS, confirmMs: CONFIRM_MS, doneMs: DONE_MS });
  return { radio, store, upd, win, startUps, opened };
}

test('the cable hand-over in the app: the port gone 1.5 s, back as the writer (bit 28 only, busy to the rest) mid-erase; Done with no press', async () => {
  const r = appRig();
  assert.equal(await r.win.pmrApp.reconnect(), true);
  await r.upd.backup();
  const steps = [];
  const out = await r.upd.write(NEW, p => steps.push(p.step), { release: 'OpenPMR 1.1' });
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.equal(out.release, 'OpenPMR 1.1'); assert.ok(out.matches); assert.equal(out.checked, 'page');
  assert.deepEqual(r.startUps, ['OpenPMR 1.0', 'OpenPMR 1.1'], 'no start-up requests to the writer');
  assert.ok(r.opened.every(p => p === '/dev/ttyACM0'), 'the radio found by its serial number: ' + r.opened);
  assert.ok(r.radio.hellos >= 3, 'HELLO to the app, the writer and the new firmware');
  assert.ok(steps.includes('erase') && steps.includes('write'));
  assert.equal(await r.store.getMark(), null);
});

test('the update reconnects through the page with no navigator.serial (the app\'s bridge), for at least 60 s; ports matched by USB ids and serial', async () => {
  const win = { pmrApp: { reconnect: async () => true, session: () => 'the app\'s session' } };
  assert.equal(await R.updateReconnect(win)(), true);
  assert.equal(R.updateSession(win, null), 'the app\'s session');
  assert.equal(await R.updateReconnect({})(), false);
  assert.ok(new S.SerialUpdate({}).o.linkCapMs >= 60000, 'the writer\'s erase and the port\'s return fit in the wait');
  const a = { vid: 0x5680, pid: 0x5740, serial: 'A2A' };
  assert.ok(R.same(a, { path: '/dev/ttyACM3', vid: 0x5680, pid: 0x5740, serial: 'A2A' }));
  assert.ok(!R.same(a, { vid: 0x5680, pid: 0x5740, serial: 'B07' }));
  assert.ok(R.same({ usbVendorId: 0x5680, usbProductId: 0x5740 }, { getInfo: () => ({ usbVendorId: 0x5680, usbProductId: 0x5740 }) }));
  assert.ok(R.isWriter({ release: 'updater' }) && !R.isWriter({ release: 'OpenPMR 1.0' }));
});

test('back to the stock firmware: the writer\'s done ends it; the stock firmware answers nothing after the restart', async () => {
  const r = await backedUp({ stock: true, known: STOCK_KNOWN });
  const steps = new Set();
  const out = await r.upd.write(NEW, p => steps.add(p.step), { model: 0xFF, variant: 0xFF, release: 'the test stock', stock: true });
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.equal(out.stock, true); assert.equal(out.checked, 'radio'); assert.equal(out.release, 'the test stock');
  assert.ok(steps.has('write') && !steps.has('restart'));
  assert.equal(await r.store.getMark(), null);
  assert.ok(r.radio.flash.subarray(NEW.length, 4 * SECTOR).every(x => x === 0xFF), 'the old tail erased');
});

test('back to the stock firmware: a job whose end the page didn\'t see is cleared once the stock is seen; an update\'s is kept', async () => {
  const r = rig({ stock: true });
  await r.open();
  await r.store.setMark({ time: 1, backup: 'b', path: 'serial', image: NEW, stock: true });
  await r.upd.load();
  assert.ok(r.upd.waiting() && !r.upd.stockWaiting(), 'a stock write cut off part-way keeps Continue only');
  await assert.rejects(r.upd.stockStarted(), /No write of the stock firmware is waiting/);
  await r.store.setMark({ time: 1, backup: 'b', path: 'serial', image: NEW, stock: true, ended: true });
  await r.upd.load();
  assert.ok(r.upd.waiting() && r.upd.stockWaiting());
  await r.upd.stockStarted();
  assert.equal(await r.store.getMark(), null);
  assert.ok(!r.upd.waiting());
  await r.store.setMark({ time: 1, backup: 'b', path: 'serial', image: NEW, stock: false });
  await r.upd.load();
  assert.ok(r.upd.waiting() && !r.upd.stockWaiting());
  await assert.rejects(r.upd.stockStarted(), /No write of the stock firmware is waiting/);
  assert.ok((await r.store.getMark()).image, 'an update\'s mark stays for Continue');
});

test('back to the stock firmware: the writer\'s guards still hold (no backup, a refusal keeps nothing)', async () => {
  const r = rig({ stock: true });
  await r.open();
  await assert.rejects(r.upd.write(NEW, null, { stock: true }), /Back up the radio first/);
  assert.equal(await r.store.getMark(), null);
});

// ---- Aram's review of #290: after a stock write the page leaves the port alone; a stale stock mark; one gate for every path ----
const hexOf = b => crypto.createHash('sha256').update(b).digest('hex');
const free = () => { if (R.free) R.free(); };                  // Connect by hand (and no throw on a page without the hold)
const STOCK_KNOWN = [{ model: 1, name: 'the test stock', size: NEW.length, sha256: hexOf(NEW) }];   // the fake radio is model 1
function counted(r) {                                       // the page's reopen tries, counted
  const re = r.upd.o.reconnect, n = { opens: 0 };
  r.upd.o.reconnect = () => { n.opens++; return re(); };
  const h = r.upd.o.hold;
  r.upd.o.hold = () => { n.atHold = n.opens; if (h) h(); };  // the stock job's UPDATE_END
  return n;
}

// what the page waited for from UPDATE_END on, in the ms it asked for: every sleep, and every timer that ran out. Not the
// clock, so a busy machine, where the same steps take seconds longer, gives the same figure.
function waits(r) {
  const real = globalThis.setTimeout, w = { ms: 0, on: false }, { hold, sleep } = r.upd.o;
  r.upd.o.hold = () => { w.on = true; if (hold) hold(); };
  r.upd.o.sleep = ms => { if (w.on) w.ms += ms; return sleep(ms); };
  globalThis.setTimeout = (f, ms, ...a) => { const on = w.on; return real(() => { if (on) w.ms += ms; f(...a); }, ms); };
  w.end = () => { globalThis.setTimeout = real; };
  return w;
}

test('a stock write: from UPDATE_END on no reopen and no HELLO; the link closed with no BYE; rejoin waits for Connect by hand', async () => {
  free();
  const r = await backedUp({ stock: true, bluetooth: true, known: STOCK_KNOWN, hold: R.hold || (() => {}) });
  const n = counted(r);
  const out = await r.upd.write(NEW, null, { release: 'the test stock', stock: true, model: 1 });
  assert.equal(out.stock, true); assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.ok((R.isHeld && R.isHeld()), 'the port is held from the stock job\'s UPDATE_END');
  assert.equal(r.session().connected, false, 'the link that stayed up (Bluetooth) is closed');
  assert.equal(r.radio.byes || 0, 0, 'no BYE: it would reach the stock firmware');
  const opens = n.opens;
  await new Promise(res => setTimeout(res, 300));
  assert.equal(r.radio.toStock || 0, 0, 'nothing sent to the stock firmware');
  let tries = 0;
  const o = { had: true, why: 'lost', session: () => null, open: () => false, capMs: 50, stepMs: 5, reconnect: async () => { tries++; return false; } };
  assert.equal(await R.rejoin(o), 'none');
  assert.equal(await R.reconnect({ last: { vid: 1, pid: 2 }, session: () => null, ports: async () => { tries++; return []; }, connect: async () => {} }), false);
  assert.equal(tries, 0, 'no reopen while held');
  assert.equal(n.opens, opens);
  free();                                                   // Connect by hand
  assert.equal(await R.rejoin(o), 'gone'); assert.ok(tries > 0, 'Connect by hand ends the hold');
});

test('a stock write whose DONE is missed: no reopen of the port, the lost words at once, the mark kept', async () => {
  free();
  const r = await backedUp({ stock: true, missDone: true, known: STOCK_KNOWN, hold: R.hold || (() => {}), doneMs: 3000 });
  const n = counted(r), w = waits(r);
  try {
    await assert.rejects(r.upd.write(NEW, null, { release: 'the test stock', stock: true, model: 1 }), /leaves the port alone until you press Connect/);
  } finally { w.end(); }
  assert.equal((await r.store.getMark()).ended, true, 'the mark says the image was sent whole');
  await r.upd.load(); assert.ok(r.upd.stockWaiting(), '"The stock firmware started" is offered');
  assert.ok(Buffer.compare(written(r), NEW) === 0, 'the flash as wanted');
  assert.ok(w.on && w.ms < 2500, 'no wait for the restart: nothing would answer (waited ' + w.ms + ' ms)');
  assert.ok((R.isHeld && R.isHeld()));
  assert.equal(r.radio.toStock || 0, 0, 'no HELLO to the stock firmware');
  const mark = await r.store.getMark();
  assert.ok(mark && mark.stock, 'the mark stays: the radio may sit in its writer');
  assert.equal(n.opens, n.atHold, 'no reopen tries after UPDATE_END');
  free();
});

test('after FAILED: leave the radio on; a battery too low then says 12 V to the DC input, never to charge it, and the file is kept', async () => {
  const file = image(3 * SECTOR + 992, 9), known = [{ model: 6, name: 'made-up stock', size: file.length, sha256: Buffer.from(hash(file)).toString('hex') }];
  for (const [r, img, opts] of [[await backedUp({ damage: true }), NEW, null],
    [await backedUp({ model: 6, stock: true, known, damage: true }), file, { model: 6, stock: true, release: 'made-up stock' }]]) {
    await assert.rejects(r.upd.write(img, null, opts), e => /Leave the radio on and don't take its battery out/.test(e.message));
    assert.ok(r.upd.waiting() && !r.upd.stockWaiting(), 'FAILED after the whole file: no "The stock firmware started"');
    r.radio.o.hook = (radio, fr) => {
      if (fr.type !== O.T.UPDATE_BEGIN) return true;
      radio.out(radio.t, O.T.UPDATE_STATE, Object.assign(radio.state(), { state: 2, reason: 4 }), fr.seq);
      return false;
    };
    await assert.rejects(r.upd.resume(), e => e.kind === 'refused' && /Leave the radio on/.test(e.message) &&
      /12 V power to its DC input \(not the charger jack\), then press "Continue the update"/.test(e.message) && !/[Cc]harge it/.test(e.message));
    assert.ok(r.upd.waiting(), 'the file kept');
    r.radio.o.hook = null; r.radio.o.damage = false;
    await r.upd.resume();
    assert.equal(await r.store.getMark(), null);
  }
});

test('after a ticked yes and a cut the page never says "Nothing was written": Continue, and the link back by itself', async () => {
  const file = image(3 * SECTOR + 992, 9), known = [{ model: 6, name: 'made-up stock', size: file.length, sha256: Buffer.from(hash(file)).toString('hex') }];
  const opts = { model: 6, stock: true, release: 'made-up stock', erase: true };
  const cut = r => Object.assign(r.radio, { mode: 'app', w: null, confirm: false });         // OpenPMR starts again: sector 1 was whole
  const said = m => { assert.match(m, /may already be erased/); assert.match(m, /old settings and keys .* may be back.*gone or old/); assert.match(m, /pick its file again/); assert.doesNotMatch(m, /Nothing (was written|changed)/); };
  const a = await backedUp({ model: 6, stock: true, known, dropAt: 1, stayDown: true });
  await assert.rejects(a.upd.write(file, null, opts), e => e.kind === 'waiting');
  cut(a); a.radio.down = false;
  await a.open();
  await assert.rejects(a.upd.resume(), e => { said(e.message); return true; });
  const b = await backedUp({ model: 6, stock: true, known, press: false });
  b.radio.o.hook = (radio, fr) => {                                 // the yes, 12-13 erased, the power gone before the writer
    if (fr.type === O.T.UPDATE_BEGIN) setTimeout(() => { cut(b); radio.drop(); }, 5);
    return true;
  };
  await assert.rejects(b.upd.write(file, null, opts), e => { said(e.message); return true; });
});

test('a stale stock mark: OpenPMR back on the radio by stick, Continue drops the mark and writes nothing; Back up works again', async () => {
  free();
  const r = await backedUp({ stock: true, missDone: true, known: STOCK_KNOWN, hold: R.hold || (() => {}), doneMs: 3000 });
  await assert.rejects(r.upd.write(NEW, null, { release: 'the test stock', stock: true, model: 1 }));
  free();                                                   // the person reinstalls OpenPMR by stick, then presses Connect
  Object.assign(r.radio, { mode: 'app', w: null, release: 'OpenPMR 1.0', down: false, caps: O.Cap.UPDATE });
  const begins = r.radio.begins;
  await r.open();
  assert.ok(r.upd.waiting(), 'the mark from before');
  await assert.rejects(r.upd.resume(null), /write that didn't finish was dropped/);
  assert.equal(r.radio.begins, begins, 'no UPDATE_BEGIN: the stock image isn\'t sent again');
  assert.equal(await r.store.getMark(), null);
  assert.ok(!r.upd.waiting());
  await r.upd.backup();
  free();
});

test('every write path asks the stock list: the ordinary write refuses a listed stock file; the stock path has its own gate', async () => {
  const r = await backedUp({ known: STOCK_KNOWN });
  await assert.rejects(r.upd.write(NEW, null, { release: 'x' }), /the test stock, the stock firmware/);
  const other = await backedUp({ known: [Object.assign({}, STOCK_KNOWN[0], { model: 9 })] });
  await assert.rejects(other.upd.write(NEW, null, { stock: true }), /knows as a stock release for the connected radio/);
  await assert.rejects(other.upd.write(NEW, null, { stock: true }), /the model the radio reports: model \d+, its model setting/);
  const none = await backedUp({});
  await assert.rejects(none.upd.write(NEW, null, { stock: true, model: 1 }), /knows as a stock release/);
  for (const x of [r, other, none]) { assert.equal(x.radio.begins, 0); assert.equal(await x.store.getMark(), null); }
});

// boot-rescue: three starts that didn't finish, and the radio opened its writer by itself: idle, nothing begun, flash whole
test('a radio in rescue: backed up and written over the same link, with no notice on the radio', async () => {
  const r = rig({ newRelease: 'OpenPMR 1.1' });
  r.radio.mode = 'writer';
  await r.open();
  assert.equal(r.session().radio.release, 'updater');
  assert.equal(S.pathFor(r.session()), 'serial');
  await r.upd.backup();
  const steps = new Set();
  await r.upd.write(NEW, p => steps.add(p.step), { model: 1, variant: 0, release: 'OpenPMR 1.1' });
  assert.ok(!steps.has('confirm') && steps.has('write'), [...steps].join());
  assert.equal(r.radio.mode, 'app');
  assert.ok(Buffer.from(written(r)).equals(Buffer.from(NEW)));
});

// fix-361-2: the image's model mark (vector slot 7) is checked before anything is sent
const marked = w => { const b = NEW.slice(); new DataView(b.buffer).setUint32(28, w, true); return b; };
test('another model\'s image is refused, one with no mark waits for a yes', async () => {
  const r = await backedUp(), begins = r.radio.begins;
  await assert.rejects(r.upd.write(marked(0x4D504F40)), e => e.kind === 'refused' && /for the PMR-171, not for this radio \(AILUNCE\)/.test(e.message));
  await assert.rejects(r.upd.write(marked(0x4D504F40), null, { sure: true }), /not for this radio/);
  await assert.rejects(r.upd.write(marked(0)), e => e.kind === 'refused' && /doesn't say which model/.test(e.message));
  assert.equal(r.radio.begins, begins, 'nothing was sent');
  assert.equal(r.upd.waiting(), false);
  await r.upd.write(marked(0), null, { sure: true });
  assert.notEqual(r.radio.begins, begins);
});
// store-next-3: an image from before the new store on a radio that has it
const laid = (words, at = 0x2A8) => { const b = NEW.slice(), dv = new DataView(b.buffer); words.forEach((w, i) => dv.setUint32(at + 4 * i, w, true)); return b; };
const OLDER = [0x08140000, 0x08180000, 0x08140000, 0x081C0000], NEWER = [0x08180000, 0x081C0000, 0x08180000, 0x081C0000];
test('storeStart: the layout table where a build has it, and nothing that only looks like it', () => {
  assert.equal(I.storeStart(laid(OLDER)), 0x08140000);
  assert.equal(I.storeStart(laid(OLDER, 0x2B8)), 0x08140000);
  assert.equal(I.storeStart(laid(NEWER)), 0x08180000);
  assert.equal(I.storeStart(NEW), null);
  for (const w of [[0x08140000, 0x08160000, 0x08140000, 0x08180000], [0x08140000, 0x08180000, 0x08120000, 0x081C0000],
    [0x08140010, 0x08180000, 0x08140000, 0x081C0000], [0x08180000, 0x08180000, 0x08140000, 0x081C0000],
    [0x08140000, 0x081C0000, 0x08180000, 0x081C0000]]) assert.equal(I.storeStart(laid(w)), null, w.map(x => x.toString(16)).join());
  assert.equal(I.storeStart(new Uint8Array(12)), null);
  assert.equal(I.storeStart(laid(OLDER, 0x2A8).subarray(0x2A8, 0x2B8)), 0x08140000);
});
test('an image from before the new store waits for a yes on a radio that has it, and only there', async () => {
  assert.equal(I.storeAsk(laid(OLDER), false), '');
  assert.equal(I.storeAsk(laid(NEWER), true), '');
  assert.equal(I.storeAsk(NEW, true), '');
  assert.match(I.storeAsk(laid(OLDER), true), /older .* check TX lock after it.* channels .* can't save any.* Nothing is erased.* dropped then/);
  const r = await backedUp({ caps: O.Cap.UPDATE | O.Cap.CHS2 }), begins = r.radio.begins;
  await assert.rejects(r.upd.write(laid(OLDER), null, { sure: true }), e => e.kind === 'refused' && /Nothing is erased.* Nothing was written\.$/.test(e.message));
  assert.equal(r.radio.begins, begins, 'nothing was sent');
  assert.equal(r.upd.waiting(), false);
  await r.upd.write(laid(OLDER), null, { older: true });
  assert.equal(r.radio.begins, begins + 1);
  const n = await backedUp({ caps: O.Cap.UPDATE | O.Cap.CHS2 }), o = await backedUp();
  await n.upd.write(laid(NEWER));                           // a newer image: not asked
  await o.upd.write(laid(OLDER));                           // a radio with the older store: not asked
});

test('store-next-7: the new store closed or damaged (second word, bit 4), or the updater: asked too, and no "Nothing is erased"', async () => {
  assert.equal(O.Cap2.STORE, 1 << 4);
  const ask = I.storeAsk(laid(OLDER), 'shut');
  assert.match(ask, /closed or damaged, or the radio is in its updater.* check TX lock after it.* may also erase the settings, keys and channels/);
  assert.doesNotMatch(ask, /Nothing is erased/);
  assert.equal(I.storeAsk(laid(NEWER), 'shut') + I.storeAsk(NEW, 'shut'), '');
  const r = await backedUp({ caps: O.Cap.UPDATE, caps2: O.Cap2.DIAG | O.Cap2.STORE }), begins = r.radio.begins;
  assert.equal(S.storeHere(r.session()), 'shut');
  await assert.rejects(r.upd.write(laid(OLDER), null, { sure: true }), e => e.kind === 'refused' && /may also erase.* Nothing was written\.$/.test(e.message));
  assert.equal(r.radio.begins, begins, 'nothing was sent');
  await r.upd.write(laid(OLDER), null, { older: true });
  assert.equal(r.radio.begins, begins + 1);
  const at = (caps, caps2, release) => S.storeHere({ connected: true, radio: { caps, caps2, release }, has(c) { return !!(caps & c); } });
  assert.equal(at(O.Cap.UPDATE | O.Cap.CHS2, O.Cap2.STORE, '1'), true);
  assert.equal(at(O.Cap.UPDATE, undefined, 'updater'), 'shut');
  assert.equal(at(O.Cap.UPDATE, O.Cap2.DIAG, '1'), false);
  assert.equal(S.storeHere(null), false);
});

test('modelCheck: every set against every model', () => {
  for (let set = 0; set < 256; set++) for (let m = 0; m < 8; m++) {
    const c = I.modelCheck(marked(0x4D504F00 + set), m);
    assert.equal(!c.no, !!(set >> m & 1)); assert.equal(c.ask, '');
  }
  assert.match(I.modelCheck(marked(0x4D504F40), undefined).ask, /can't see which model this radio is/);
  assert.equal(I.modelCheck(marked(0x4D504F40), undefined).no, '');
  for (const w of [0, 0xFFFFFFFF, 0x08020201, 0x4D504E40]) assert.match(I.modelCheck(marked(w), 6).ask, /doesn't say which model/);
});

// review-361 M1: a firmware that crashes may not last a backup
test('after a crash the update needs no backup, and only then', async () => {
  const radio = (end, words = 34, has2 = true) => ({ connected: true, has2: () => has2, request: async () => {
    if (end === null) throw new Error('busy');
    const d = new Uint32Array(words).fill(7); d[words - 1] = end;
    return { data: new Uint8Array(d.buffer) };
  } });
  for (const end of [1, 2, 3]) assert.equal(await S.crashed(radio(end)), true);
  for (const s of [radio(0), radio(null), radio(1, 33), radio(1, 34, false), null, { connected: false }]) assert.equal(await S.crashed(s), false);
  const r = rig({ newRelease: 'OpenPMR 1.1' });
  await r.open();
  await assert.rejects(r.upd.write(NEW, null, { release: 'OpenPMR 1.1' }), /Back up the radio first/);
  r.upd.noBackup = true;
  await r.upd.write(NEW, null, { release: 'OpenPMR 1.1' });
  assert.ok(Buffer.from(written(r)).equals(Buffer.from(NEW)));
});
// ---- layout-11: an image past sector 9 goes only where nothing is left in sectors 10-11 ----
test('layout-11: an image past sector 9: refused without bit 31, and with it while the settings have not moved', async () => {
  const big = image(9 * SECTOR + 4096, 3);
  assert.equal(O.Cap.UPD11 >>> 0, 0x80000000);
  assert.ok(I.checkImage(big).ok); assert.ok(!I.checkImage(big, I.APP_END).ok);
  assert.ok(!I.checkImage(image(11 * SECTOR + 32, 3)).ok, 'past sector 11: no radio');
  for (const [caps, words] of [[O.Cap.UPDATE, /too big for the one on the radio/], [O.Cap.UPDATE | O.Cap.CHS2, /too big for the one on the radio/],
    [O.Cap.UPDATE | O.Cap.UPD11, /may still keep its settings and keys.*Reset store/]]) {
    const old = await backedUp({ caps }), begins = old.radio.begins;
    await assert.rejects(old.upd.write(big, null, { sure: true }), e => e.kind === 'refused' && words.test(e.message) && /Nothing was written\.$/.test(e.message));
    assert.equal(await old.store.getMark(), null);
    assert.equal(old.radio.begins, begins, 'nothing was sent');
  }
  const r = await backedUp({ caps: O.Cap.UPDATE | O.Cap.CHS2 | O.Cap.UPD11, newRelease: 'OpenPMR 1.1' });
  const out = await r.upd.write(big, null, { release: 'OpenPMR 1.1', sure: true });
  assert.ok(out.matches); assert.deepEqual(r.radio.flash.subarray(0, big.length), big);
  for (const c of [0, O.Cap.UPDATE, O.Cap.UPDATE | O.Cap.UPD11]) assert.equal(I.radioRefusal(image(9 * SECTOR, 3), c), '', 'in 1-9: any radio');
  assert.equal(I.radioRefusal(big, O.Cap.UPDATE | O.Cap.UPD11, true), '', 'the updater looks for itself');
  assert.match(I.radioRefusal(big, O.Cap.UPDATE, true), /too big/);
  assert.match(I.KEPT, /1\.0-beta1-test\.13 or older.*start it once/);
});
test('layout-11: the stick asks for a file over sector 10, and a copy of 1-9 of such a firmware is no backup to write back', () => {
  assert.equal(I.stickAsk(image(9 * SECTOR, 3)), '');
  assert.match(I.stickAsk(image(9 * SECTOR + 1, 3)), /up to 1\.0-beta1-test\.13 .* settings and keys are lost.* check TX lock then.* channels stay/);
  const part = image(9 * SECTOR, 3);
  assert.match(I.backupVerdict(part).why, /goes on past sector 9/); assert.equal(I.backupVerdict(part).bootable, false);
  part.fill(0xFF, part.length - 32);
  assert.equal(I.backupVerdict(part).bootable, true);
  // review 11: the updater gives out 10-11 as blank, so a copy of 1-11 read there may be only part of the firmware
  const wide = new Uint8Array(11 * SECTOR).fill(0xFF);
  wide.set(image(9 * SECTOR, 3));
  assert.match(I.backupVerdict(wide).why, /gave sectors 10-11 as blank/); assert.equal(I.backupVerdict(wide).bootable, false);
  wide[9 * SECTOR + 5] = 1;
  assert.equal(I.backupVerdict(wide).bootable, true);
  wide.fill(0xFF, 9 * SECTOR - 32);
  assert.equal(I.backupVerdict(wide).bootable, true);
});
test('layout-11-2: the backup reads sectors 1-11 from a radio with bit 31, 1-9 from one without', async () => {
  const r = rig({ caps: O.Cap.UPDATE | O.Cap.UPD11 }), whole = image(9 * SECTOR + 4096, 5);
  r.radio.flash.set(whole);
  await r.open(); await r.upd.backup();
  const recs = await r.store.all();
  assert.equal(recs[recs.length - 1].bytes.length, 11 * SECTOR);
  assert.ok(recs[recs.length - 1].bootable);
  assert.deepEqual(I.checkFile(recs[recs.length - 1].bytes).padded.subarray(0, whole.length), whole, "a long copy goes back whole");
  // review 2, 2: nothing in 10-11, so the size every release and make-update.py read
  const b = await backedUp({ caps: O.Cap.UPDATE | O.Cap.CHS2 | O.Cap.UPD11 }), rb = (await b.store.all()).pop();
  assert.equal(rb.bytes.length, 9 * SECTOR); assert.ok(rb.bootable);
  assert.ok(Buffer.compare(rb.bytes, b.radio.flash.slice(0, 9 * SECTOR)) === 0, 'the same bytes');
  const o = await backedUp();
  const ro = await o.store.all();
  assert.equal(ro[ro.length - 1].bytes.length, 9 * SECTOR);
});

// ---- the page itself (update-ui.js) over a stand-in document: what it offers and what its buttons do ----
function pageRig(r) {
  const els = new Map(), text = e => typeof e === 'string' ? e : (e.textContent || '') + e.kids.map(text).join('');
  const el = () => ({ kids: [], children: [], dataset: {}, handlers: {}, hidden: false, disabled: false, textContent: '', value: '',
    append(...k) { this.kids.push(...k); }, replaceChildren(...k) { this.kids = k; this.textContent = ''; }, setAttribute() {}, removeAttribute() {},
    addEventListener(t, f) { this.handlers[t] = f; }, click() { return this.handlers.click && this.handlers.click({ preventDefault() {} }); } });
  const $ = id => { if (!els.has(id)) els.set(id, el()); return els.get(id); };
  const win = { OprotoLink: L, PmrSerial: S, PmrImage: Object.assign({}, I, { openStore: async () => r.store }),
    PmrStock: require('../stockimage.js'), Oproto: O, pmrAsk: Object.assign(async () => true, { same: () => true }),
    PmrRelink: { updateSession: () => r.session(), updateReconnect: () => r.opts.reconnect, hold() {}, comeBack: async () => true } };
  const src = require('node:fs').readFileSync(require('node:path').join(__dirname, '../update-ui.js'), 'utf8');
  new Function('window', 'document', 'location', src)(win, { getElementById: $, createElement: el }, { protocol: 'file:' });
  const until = async (f, what) => { for (let i = 0; i < 2000; i++) { if (f()) return; await new Promise(k => setTimeout(k, 10)); } assert.fail('waited for ' + what + ': ' + $('upd-why').textContent); };
  const pick = (name, b) => $('dfu-file').handlers.change({ target: { files: [{ name, arrayBuffer: async () => b.slice().buffer }], value: '' } });
  return { $, win, until, pick, text: id => text($(id)) };
}
// what the page offers before a step: shut with the reason and the stick's steps, or open for a radio with its own writer
const offers = p => ({ shut: p.$('dfu-start').disabled, why: p.$('dfu-start-why').textContent, stick: !p.$('upd-stick').hidden });
function startRig(r) { const p = pageRig(r); p.$('upd-flow').hidden = true; return p; }   // as index.html starts it
test('the update page: no radio, a radio with its own writer, one too old for it, and the demo', async () => {
  const r = rig(), p = startRig(r);
  await p.until(() => /Connect the radio/.test(offers(p).why), 'the page');
  assert.ok(offers(p).shut && offers(p).stick);
  assert.match(offers(p).why, /^Connect the radio first \(press Connect radio\)\. A radio on the stock firmware can't connect to this app: use a USB stick, with the steps below\.$/);
  p.$('dfu-start').click();
  assert.ok(p.$('upd-flow').hidden, 'nothing opens with no radio');
  await r.open(); p.win.pmrViews.connected(r.session());
  assert.deepEqual(offers(p), { shut: false, why: '', stick: false });
  p.$('dfu-start').click();
  await p.until(() => /^Backed up/.test(p.$('upd-why').textContent), 'the backup');
  assert.ok(!p.$('upd-flow').hidden && !p.$('upd-write').hidden && !offers(p).stick);
  p.win.pmrViews.closed();
  assert.ok(!offers(p).stick, 'the link gone during the steps: they stay, without the stick beside them');
  p.$('upd-close').click();
  assert.ok(offers(p).shut && offers(p).stick, 'closed with no radio: the stick again');
  const o = rig({ caps: 0 }), q = startRig(o);
  await q.until(() => offers(q).stick, 'the page');
  await o.open(); q.win.pmrViews.connected(o.session());
  assert.ok(offers(q).shut && offers(q).stick);
  assert.match(offers(q).why, /too old to be updated over the cable\. Use a USB stick this time: the steps are below\./);
  q.$('dfu-start').click();
  assert.ok(q.$('upd-flow').hidden && o.radio.reads.length === 0 && o.radio.begins === 0, 'nothing asked of it');
  o.session().t.label = 'demo radio'; q.win.pmrViews.connected(o.session());
  assert.match(offers(q).why, /^This is the demo radio, so there is nothing to update\./);
});
test('the update page: an update an older app began another way and never finished is said, then no longer in the way', async () => {
  const r = rig(), p = startRig(r);
  await r.store.setMark({ time: 1, serial: 'A', backup: 42 });
  await p.until(() => offers(p).stick, 'the page');
  assert.match(offers(p).why, /^An update started .* didn't finish, so the radio may not start\. If it doesn't, use a USB stick: .* under Details\. If it does, connect the radio first/);
  assert.ok(p.$('dfu-details').open);
  await r.open(); p.win.pmrViews.connected(r.session());
  assert.equal(offers(p).shut, false);
  assert.equal((await r.store.getMark()).backup, 42, 'kept until the update is asked for');
  p.$('dfu-start').click();
  await p.until(() => /^Backed up/.test(p.$('upd-why').textContent), 'the backup');
  assert.equal(await r.store.getMark(), null);
});
test('nothing in the page, the desktop app or its start scripts names the chip\'s own updater', () => {
  const fs = require('node:fs'), path = require('node:path'), root = path.join(__dirname, '../..'), found = [];
  for (const dir of ['web', 'app/src', 'tools/tester', 'docs/manual']) for (const f of fs.readdirSync(path.join(root, dir))) {
    if (!/\.(js|html|css|rs|sh|bat|ps1|rules|md)$/.test(f) || f === 'js8-words.js') continue;   // that one: a word list
    fs.readFileSync(path.join(root, dir, f), 'utf8').split('\n').forEach((l, i) => {
      if (/\bDFU\b|DfuSe|WebUSB|navigator\.usb|WinUSB|df11|ROM('s)? updater|chip's own|dfu(-ui|-flow)?\.js/.test(l)) found.push(dir + '/' + f + ':' + (i + 1));
    });
  }
  assert.deepEqual(found, []);
});

test('review 2, 5: a big update cut off before sector 10 was erased: refused by the updater, then the page takes a smaller file', async () => {
  const big = image(9 * SECTOR + 4096, 3);
  const refuse = (r, fr, f) => { if (fr.type !== T.UPDATE_BEGIN || f.size <= 9 * SECTOR) return true;
    r.out(r.t, T.UPDATE_STATE, Object.assign(r.state(), { state: 2, reason: 6 }), fr.seq); return false; };
  const r = rig({ caps: (O.Cap.UPDATE | O.Cap.UPD11) >>> 0, hook: refuse, newRelease: 'OpenPMR 1.1' });
  r.radio.mode = 'writer';                                  // the radio's rescue: idle, an old page still in sector 10
  await r.store.setMark({ time: 1, backup: 42, path: 'serial', image: big, sha: hash(big), size: big.length, model: 1, variant: 0, stock: false });
  await r.open(); r.session().radio.caps = (O.Cap.UPDATE | O.Cap.UPD11) >>> 0;
  const p = pageRig(r), { $ } = p;
  await p.until(() => /Continue the update/.test($('upd-why').textContent), 'the waiting update');
  p.win.pmrViews.connected(r.session());
  assert.ok(!$('upd-continue').hidden && $('upd-write').hidden, 'first only Continue');
  $('upd-continue').click();
  await p.until(() => /The radio said no/.test($('upd-why').textContent) && !$('upd-continue').disabled, 'the refusal');
  assert.match($('upd-why').textContent, /choose a smaller release or a backup under "Firmware to write", then press "Write"\.$/);
  assert.ok(!$('upd-write').hidden && $('upd-write').disabled, 'Write shows, shut until there is a file');
  await p.pick('big.bin', big);
  assert.ok($('upd-write').disabled && /refused this firmware: choose another/.test($('upd-off').textContent), 'not the same file again');
  await p.pick('small.bin', NEW);
  assert.ok(!$('upd-write').disabled && !$('upd-write').hidden && !$('upd-flow').hidden, 'a smaller one goes, on the same page');
  // a page opened again says the same
  const again = pageRig(r);
  await again.until(() => /refused the update that was waiting.*choose a smaller release/.test(again.$('upd-why').textContent), 'the way on after a reload');
  assert.equal((await r.store.getMark()).backup, 42);
  $('upd-write').click();
  await p.until(() => /^Done\. The radio runs/.test($('upd-why').textContent), 'the smaller update');
  assert.ok(Buffer.from(written(r)).equals(Buffer.from(NEW)));
  assert.equal(await r.store.getMark(), null);
});
test('review 2, 5: refused, then taken: the mark is an update on its way again, with the backup from before it', async () => {
  let no = true;
  const once = (r, fr) => { if (fr.type !== T.UPDATE_BEGIN || !no) return true;
    no = false; r.out(r.t, T.UPDATE_STATE, Object.assign(r.state(), { state: 2, reason: 6 }), fr.seq); return false; };
  const r = rig({ hook: once, newRelease: 'OpenPMR 1.1', dropAt: 20, stayDown: true });
  r.radio.mode = 'writer';
  await r.store.setMark({ time: 1, backup: 42, path: 'serial', image: image(3 * SECTOR, 9), sha: hash(image(3 * SECTOR, 9)), size: 3 * SECTOR, model: 1, variant: 0, stock: false });
  await r.open();
  await assert.rejects(r.upd.resume(), e => e.kind === 'refused' && /didn't pass the radio's checks/.test(e.message) && e.message.endsWith(I.ANOTHER) && !/smaller/.test(e.message));
  assert.ok(r.upd.stuck());
  assert.match(r.upd.refusedWords(), /choose another release or a backup/);
  await assert.rejects(r.upd.write(NEW, null, { model: 1, variant: 0 }), e => e.kind === 'waiting');   // the cable goes part-way
  const m = await r.store.getMark();
  assert.ok(r.upd.waiting() && !r.upd.stuck() && m.backup === 42 && m.size === NEW.length, 'Continue the update, as after any lost link');
  // the same file, taken the second time
  no = true;
  const c = rig({ hook: once, dropAt: 20, stayDown: true });
  c.radio.mode = 'writer';
  await c.store.setMark({ time: 1, backup: 42, path: 'serial', image: NEW, sha: hash(NEW), size: NEW.length, model: 1, variant: 0, stock: false });
  await c.open();
  await assert.rejects(c.upd.resume(), e => e.kind === 'refused');
  assert.ok(c.upd.stuck());
  await assert.rejects(c.upd.resume(), e => e.kind === 'waiting');
  assert.ok(c.upd.waiting() && !c.upd.stuck() && !(await c.store.getMark()).refused);
  // from the radio's own firmware nothing waits
  const a = await backedUp({ refuse: 4 });
  await assert.rejects(a.upd.write(NEW, null, { model: 1 }), e => e.kind === 'refused' && !/To go on now/.test(e.message));
  assert.ok(!a.upd.stuck() && !a.upd.waiting());
});
test('a low battery part-way through an update: one answer (leave it on, 12 V, Continue), the same on a page opened again', async () => {
  const low = (r, fr) => { if (fr.type !== T.UPDATE_BEGIN) return true;
    r.out(r.t, T.UPDATE_STATE, Object.assign(r.state(), { state: 2, reason: 4 }), fr.seq); return false; };
  const big = image(9 * SECTOR + 4096, 3), caps = (O.Cap.UPDATE | O.Cap.UPD11) >>> 0;
  const one = t => { assert.match(t, /battery (is|was) too low/); assert.match(t, /Leave the radio on and don't take its battery out/);
    assert.match(t, /Connect 12 V power to its DC input \(not the charger jack\), then press "Continue the update"\.$/);
    assert.doesNotMatch(t, /choose|smaller|To go on now|[Cc]harge it/); };
  for (const img of [NEW, big]) {                           // a file past sector 9 too: its size isn't why
    const r = rig({ caps, hook: low, newRelease: 'OpenPMR 1.1' });
    r.radio.mode = 'writer';
    await r.store.setMark({ time: 1, backup: 42, path: 'serial', image: img, sha: hash(img), size: img.length, model: 1, variant: 0, stock: false });
    await r.open(); r.session().radio.caps = caps;
    const p = pageRig(r), { $ } = p;
    await p.until(() => /Continue the update/.test($('upd-why').textContent), 'the waiting update');
    p.win.pmrViews.connected(r.session());
    $('upd-continue').click();
    await p.until(() => /The radio said no/.test($('upd-why').textContent) && !$('upd-continue').disabled, 'the refusal');
    one($('upd-why').textContent);
    assert.ok(!$('upd-continue').hidden && $('upd-write').hidden, 'Continue alone');
    const again = pageRig(r);
    await again.until(() => /refused the update/.test(again.$('upd-why').textContent), 'the words after a reload');
    one(again.$('upd-why').textContent);
    again.win.pmrViews.connected(r.session());
    one(again.$('upd-why').textContent);
    assert.ok(!again.$('upd-continue').hidden && again.$('upd-write').hidden, 'Continue alone after a reload');
    r.radio.o.hook = null;
    if (img !== NEW) continue;                              // the fake radio's flash ends at sector 9 here
    again.$('upd-continue').click();
    await again.until(() => /^Done\. The radio runs/.test(again.$('upd-why').textContent), 'the same file taken');
    assert.equal(await r.store.getMark(), null);
  }
});
test('L4: a stock write the updater refused is never "stuck": no other file offered, nothing noted in its mark', async () => {
  const r = rig({ model: 6, stock: true }), mark = { time: 1, backup: 42, path: 'serial', image: NEW, sha: hash(NEW), size: NEW.length, model: 6, variant: 0xFF, stock: true, erase: false };
  r.radio.mode = 'writer';
  await r.store.setMark(Object.assign({}, mark));
  await r.open(); await r.upd.load();
  for (const why of ['size', 'file', 'battery', undefined]) {
    const x = await r.upd.refusal(r.session(), 'No.', why);
    assert.equal(x.message, 'No.');
    assert.ok(!(await r.store.getMark()).refused && !r.upd.mark.refused, 'nothing noted: ' + why);
    assert.ok(r.upd.waiting() && !r.upd.stuck());
  }
  for (const refused of ['size', 'file', 'battery']) {      // a mark that says so all the same
    r.upd.mark = Object.assign({}, mark, { refused });
    assert.ok(r.upd.waiting() && !r.upd.stuck() && !r.upd.refusedFile(NEW) && r.upd.refusedWords() === '', refused);
    r.upd.mark.stock = false;
    assert.equal(r.upd.stuck(), refused !== 'battery', 'an OpenPMR update: ' + refused);
  }
});
test('review 2, 6 and 8: a picked file with only part of a firmware, or a stock one past sector 9, is refused with the reason', async () => {
  const r = await backedUp({ caps: (O.Cap.UPDATE | O.Cap.CHS2 | O.Cap.UPD11) >>> 0 }), p = pageRig(r);
  await p.until(() => p.text('dfu-fw'), 'the page');
  const big = image(9 * SECTOR + 4096, 3), wide = new Uint8Array(11 * SECTOR).fill(0xFF), stock = image(1369200, 3).slice(0, 1369200);
  const nine = big.slice(0, 9 * SECTOR); wide.set(nine);
  stock.fill(0x11, 28, 32);                                 // V3.7.7's size, and no model mark
  for (const [name, b, why] of [['nine.bin', nine, /nine\.bin can't be written: .*only part of it/], ['wide.bin', wide, /can't be written: .*gave sectors 10-11 as blank/],
    ['FW-NEW.bin', stock, /can't be written: .*use "Go back to the stock firmware"/]]) {
    await p.pick('ok.bin', NEW);
    assert.equal(p.win.pmrFirmware.chosen().label, 'ok.bin');
    await p.pick(name, b);
    assert.ok(p.win.pmrFirmware.chosen() === null, name);   // equal() would print the whole firmware on a failure: over 25 GB
    assert.match(p.text('dfu-fw'), why);
  }
  await p.pick('big.bin', big);
  assert.equal(p.win.pmrFirmware.chosen().label, 'big.bin', 'ours, whole');
  const begins = r.radio.begins;
  await assert.rejects(r.upd.write(stock, null, { model: 1, sure: true }), e => e.kind === 'refused' && /Go back to the stock firmware.*Nothing was written\.$/.test(e.message));
  assert.ok(r.radio.begins === begins && !r.upd.waiting());
  assert.equal(I.notOurs(image(9 * SECTOR, 3).fill(0x11, 28, 32)), '', 'one in 1-9 is asked about, as before');
});

test('refusal words: reason 0 says nothing changed; a refusal 7 says the store may be gone when its erase was asked for', () => {
  const U = require('../serial-update.js');
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 0 }), /Nothing changed/);
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 7 }, true, true), /settings and channels .* may be gone/);
  assert.doesNotMatch(U.stateWords({ state: U.ST.REFUSED, reason: 7 }, true, false), /may be gone/);
  for (const reason of [0, 5, 6]) {                               // a try before this one may have erased it
    assert.match(U.stateWords({ state: U.ST.REFUSED, reason }, true, true), /If an earlier try stopped part-way, .*may already be erased/);
    assert.doesNotMatch(U.stateWords({ state: U.ST.REFUSED, reason }, true, false), /may already be erased/);
  }
  // 6 from the updater while it holds another file: OpenPMR may be gone, so never "Start OpenPMR" or "Nothing changed"
  const held = U.stateWords({ state: U.ST.REFUSED, reason: 6, size: 1127552 }, true, false, true);
  assert.match(held, /part-way through another file/); assert.match(held, /Pick that file again/); assert.match(held, /USB stick/);
  assert.doesNotMatch(held, /Start OpenPMR|Nothing changed/);
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 6, size: 0 }, true, false, true), /Start OpenPMR/);
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 10, size: 0 }), /"Go back to the stock firmware"/);
  assert.doesNotMatch(U.stateWords({ state: U.ST.REFUSED, reason: 7 }), /may be gone/);
  // stock mode's 5: the radio couldn't confirm its model, and the ways back (review-331-3)
  const five = U.stateWords({ state: U.ST.REFUSED, reason: 5 }, true);
  assert.match(five, /couldn't confirm it is a PMR-171/);
  assert.match(five, /Nothing changed/);
  assert.match(five, /USB stick \(FW-NEW\.bin at power-on/);
  assert.match(five, /own backup with the ST-Link/);
  assert.doesNotMatch(five, /another model of radio/);
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 5 }), /another model of radio/);
});

// ---- #331: a V3.7.7-sized stock file on a PMR-171 (model 6) end to end; the same file on model 1 refused ----
// A made-up file of V3.7.7's size (1,369,200 bytes), never the maker's: its size and SHA-256 are in this test's own list.
const Stock = require('../stockimage.js');
const RAW377 = (() => {
  const b = new Uint8Array(1369200);
  for (let i = 8; i < b.length; i++) b[i] = (i * 13 + 5) & 0xFF;
  const dv = new DataView(b.buffer);
  dv.setUint32(0, 0x24080000, true); dv.setUint32(4, I.APP_BASE + 0x401, true);
  return b;
})();
const KNOWN377 = [{ model: 6, name: 'the made-up V3.7.7-sized stock', size: RAW377.length, sha256: hexOf(RAW377) }];
const sectors = (r, kind) => r.radio.log.filter(e => e.startsWith(kind + ' ')).map(e => Number(e.split(' ')[1]));
const span = (a, b) => Array.from({ length: b - a + 1 }, (_, i) => a + i);

test('back to the stock firmware on a PMR-171: a V3.7.7-sized file written to 1-11, the erase ticked: the store 12-13 erased once first, the writer never at 0 or 12-15', async () => {
  const r = await backedUp({ model: 6, stock: true, known: KNOWN377 });
  const boot = r.radio.boot.slice(), unit = r.radio.flash.slice(13 * SECTOR);
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  assert.ok(k.ok, k.why); assert.equal(k.model, 6);
  assert.ok(k.image.length > 10 * SECTOR && k.image.length <= 11 * SECTOR, 'the image ends in sector 11');
  const out = await r.upd.write(k.image, null, { release: k.name, stock: true, erase: true });
  assert.equal(r.radio.flags, 3, 'the stock flag and the erase flag');
  assert.equal(out.stock, true); assert.equal(out.checked, 'radio'); assert.equal(out.release, k.name);
  assert.deepEqual(r.radio.flash.subarray(0, k.image.length), k.image, 'the image whole in sectors 1-11');
  assert.deepEqual(sectors(r, 'store'), [12, 13], 'the store erased once each, in order');
  assert.ok(r.radio.log.slice(0, 2).every(e => e.startsWith('store ')), 'the store erase before any erase or write of the writer');
  assert.deepEqual(sectors(r, 'erase'), [10, 11, ...span(1, 9)], 'the writer erased 1-11 once each, the old settings pages first');
  assert.deepEqual([...new Set(sectors(r, 'write'))].sort((a, b) => a - b), span(1, 11), 'sectors 1-11 written');
  for (const n of [0, 12, 13, 14, 15]) assert.ok(!sectors(r, 'erase').includes(n) && !sectors(r, 'write').includes(n), 'the writer never at ' + n);
  assert.deepEqual(r.radio.boot, boot, 'sector 0 as it was');
  assert.ok(r.radio.flash.subarray(11 * SECTOR, 13 * SECTOR).every(x => x === 0xFF), 'sectors 12-13: blank from the store erase');
  assert.deepEqual(r.radio.flash.subarray(13 * SECTOR), unit, 'sectors 14-15 as they were');
  assert.equal(await r.store.getMark(), null);
});

// a made-up file of V3.7.2's size, which ends in sector 9
const RAW372 = RAW377.slice(0, 1127552), KNOWN372 = [{ model: 6, name: 'the made-up V3.7.2-sized stock', size: RAW372.length, sha256: hexOf(RAW372) }];

test('back to the stock firmware, the tick off: OpenPMR\'s store 12-13 is left, and 10-11 too unless the file reaches them', async () => {
  for (const [raw, known, last] of [[RAW372, KNOWN372, 9], [RAW377, KNOWN377, 11]]) {
    const r = await backedUp({ model: 6, stock: true, known }), was = r.radio.flash.slice();
    const k = await Stock.recognise(raw, r.session().radio, { known });
    assert.ok(k.ok, k.why);
    await r.upd.write(k.image, null, { release: k.name, stock: true });
    assert.equal(r.radio.flags, 1, 'the stock flag alone');
    assert.deepEqual(sectors(r, 'store'), []);
    assert.deepEqual(sectors(r, 'erase'), span(1, last));
    assert.deepEqual(r.radio.flash.subarray(last * SECTOR), was.subarray(last * SECTOR), 'everything past sector ' + last + ' as it was');
  }
  const r = await backedUp({ model: 6, stock: true, known: KNOWN372 }), k = await Stock.recognise(RAW372, r.session().radio, { known: KNOWN372 });
  await r.upd.write(k.image, null, { release: k.name, stock: true, erase: true });
  assert.deepEqual([sectors(r, 'store'), sectors(r, 'erase')], [[12, 13], [10, 11, ...span(1, 9)]], 'ticked, a file that ends in sector 9 takes 10-13 too');
});

test('layout 11: the refusals for our own images past sector 9 aren\'t for a stock file (L4)', async () => {
  const k = await Stock.recognise(RAW377, { model: 6 }, { known: KNOWN377 });
  assert.ok(I.past9(k.image.length) && I.radioRefusal(k.image, O.Cap.UPDATE, false), 'an image of ours this long is refused on such a radio');
  for (const caps of [O.Cap.UPDATE, O.Cap.UPDATE | O.Cap.UPD11]) {   // no bit 31; bit 31 but the new store not in use
    const r = await backedUp({ model: 6, stock: true, known: KNOWN377, caps });
    assert.equal((await r.upd.write(k.image, null, { release: k.name, stock: true })).stock, true);
    assert.equal(r.radio.flags, 1);
  }
  const no = await backedUp({ model: 6, stock: true, known: KNOWN377, refuse: 6 });
  await assert.rejects(no.upd.write(k.image, null, { release: k.name, stock: true }), e => e.kind === 'refused' &&
    /doesn't know this file as a stock release/.test(e.message) && !e.message.includes(I.KEPT) && !/1\.0-beta1-test\.13/.test(e.message));
});

test('a stock file the updater refuses because it holds another one: the words for that, and no mark for the file it never held', async () => {
  const r = await backedUp({ model: 6, stock: true, known: KNOWN377, partWay: true });
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  r.radio.mode = 'writer'; r.session().radio.release = 'updater';
  await assert.rejects(r.upd.write(k.image, null, { release: k.name, stock: true }), e => e.kind === 'refused' && /part-way through another file/.test(e.message));
  assert.equal(await r.store.getMark(), null);
});

test('back to the stock firmware, the cable pulled part-way and the page closed: Continue finishes the same file', async () => {
  const r = await backedUp({ model: 6, stock: true, known: KNOWN377, dropAt: 700, stayDown: true });
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  await assert.rejects(r.upd.write(k.image, null, { release: k.name, stock: true, erase: true }), e => e.kind === 'waiting');
  assert.equal((await r.store.getMark()).erase, true, 'the tick kept in the mark');
  assert.equal(r.radio.mode, 'writer');
  r.radio.down = false;
  const page = new S.SerialUpdate(r.opts);
  await page.load();
  assert.ok(page.waiting() && !page.stockWaiting());
  const out = await page.resume();
  assert.equal(out.stock, true);
  assert.deepEqual(r.radio.flash.subarray(0, k.image.length), k.image);
  assert.deepEqual(sectors(r, 'store'), [12, 13], 'the store erased once, not again');
  for (const n of [0, 12, 13, 14, 15]) assert.ok(!sectors(r, 'erase').includes(n) && !sectors(r, 'write').includes(n));
  assert.equal(await r.store.getMark(), null);
});

test('back to the stock firmware: no on the radio, or no answer, changes nothing; the page waits past the radio\'s 30 s', async () => {
  const no = await backedUp({ model: 6, stock: true, known: KNOWN377, cancel: true }), before = no.radio.flash.slice();
  const k = await Stock.recognise(RAW377, no.session().radio, { known: KNOWN377 });
  await assert.rejects(no.upd.write(k.image, null, { release: k.name, stock: true }), e => e.kind === 'refused' && /cancelled on the radio\. Nothing changed/.test(e.message));
  assert.deepEqual(no.radio.log, []); assert.deepEqual(no.radio.flash, before);
  assert.equal(await no.store.getMark(), null);
  const q = await backedUp({ model: 6, stock: true, known: KNOWN377, press: false, confirmMs: 50 }), t = Date.now();
  await assert.rejects(q.upd.write(k.image, null, { release: k.name, stock: true }), e => e.kind === 'refused' && /didn't start the write of the stock firmware/.test(e.message));
  assert.ok(Date.now() - t >= 100, 'twice the wait of an update');
  assert.deepEqual(q.radio.log, []);
});

test('back to the stock firmware from the updater (a rescue): refused with the ways out, and no update left waiting', async () => {
  const r = await backedUp({ model: 6, stock: true, known: KNOWN377, refuse: 6 });
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  r.session().radio.release = 'updater';
  await assert.rejects(r.upd.write(k.image, null, { release: k.name, stock: true }), e => e.kind === 'refused' && /in its updater/.test(e.message) && /USB stick/.test(e.message));
  assert.equal(await r.store.getMark(), null);
  assert.equal(r.upd.waiting(), false);
  assert.deepEqual(r.radio.log, []);
});

test('the stock section says what goes and what stays, and offers the two files first', () => {
  const html = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'index.html'), 'utf8');
  const part = html.slice(html.indexOf('<details id="upd-stock">'), html.indexOf('id="upd-off"'));
  assert.match(part, /<input id="upd-stock-erase" type="checkbox" autocomplete="off">\s*Also erase OpenPMR's channels, settings and keys</, 'the tick, off');
  assert.match(part, /channels, settings and keys stay on the radio unless you tick/);
  assert.match(part, /debug probe can read them/); assert.match(part, /before you sell or lend the radio/);
  assert.match(part, /V3\.7\.7 [^<]*settings and keys even with the box off/);
  assert.doesNotMatch(part, /you saved in OpenPMR are erased/);
  assert.match(part, /stock's own channels, settings and calibration, as they were/);
  for (const id of ['upd-stock-ch', 'upd-stock-set', 'upd-stock-write']) assert.ok(part.includes('id="' + id + '"'), id);
  assert.ok(part.indexOf('upd-stock-set') < part.indexOf('upd-stock-write'), 'the files before the write');
  for (const id of ['ch-backup', 'set-backup']) assert.ok(html.includes('id="' + id + '"'), id);
});

test('what the page asks before the write names what goes: nothing, all of it, or the settings and keys under a V3.7.7-sized file on the older layout', () => {
  const big = new Uint8Array(RAW377.length), small = new Uint8Array(RAW372.length);
  const keep = S.stockAsk(small, false, false);
  assert.match(keep, /channels, settings and keys stay on the radio/); assert.match(keep, /debug probe can read them/);
  assert.match(keep, /selling or lending/); assert.doesNotMatch(keep, /are erased/);
  assert.equal(S.stockAsk(big, false, true), keep, 'the store in 12-13: the file doesn\'t reach it');
  assert.equal(S.stockAsk(big, false, 'shut'), keep);
  const file = S.stockAsk(big, false, false);
  assert.match(file, /settings and keys, so those are erased even with the box off/); assert.match(file, /channels stay/);
  for (const [i, st] of [[small, true], [big, false], [big, true]]) {
    const all = S.stockAsk(i, true, st);
    assert.match(all, /channels, settings and keys on the radio are erased/); assert.doesNotMatch(all, /stay on the radio/);
  }
  for (const q of [keep, file]) assert.match(q, /stock's own channels, settings and calibration stay as they are/);
});

test('the same V3.7.7-sized file on a model 1 radio (no layout row): refused before anything is erased', async () => {
  const r = await backedUp({ stock: true, known: KNOWN377 });
  const flash = r.radio.flash.slice();
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  assert.ok(!k.ok); assert.match(k.why, /Nothing was written/);
  const img = I.checkImage(RAW377, Stock.stockEnd(6)).padded;   // the image the page would hold for a PMR-171
  await assert.rejects(r.upd.write(img, null, { release: KNOWN377[0].name, stock: true }), /can't be written.*past sector 9/);
  assert.equal(r.radio.begins, 0, 'no UPDATE_BEGIN sent');
  assert.deepEqual(r.radio.log, [], 'nothing erased or written');
  assert.deepEqual(r.radio.flash, flash);
  assert.equal(await r.store.getMark(), null);
});
