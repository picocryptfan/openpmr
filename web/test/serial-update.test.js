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
const F = require('../dfu-flow.js');
const D = require('../dfu.js');

const T = O.T, SECTOR = I.SECTOR, SIZE = I.APP_END - I.APP_BASE;
const hash = b => new Uint8Array(crypto.createHash('sha256').update(b).digest());
// a startable image of n bytes: stack pointer in AXI SRAM, a Thumb reset vector inside it, the rest a pattern
function image(n, seed) {
  const b = new Uint8Array(n);
  for (let i = 8; i < n; i++) b[i] = (i * 31 + seed) & 0xFF;
  const dv = new DataView(b.buffer);
  dv.setUint32(0, 0x24080000, true); dv.setUint32(4, I.APP_BASE + 0x401, true);
  return I.checkImage(b).padded;
}

// fwwriter.c's layout rows, by model: the PMR-171 (6) lets stock mode reach sector 11; its store is 10-13
const ROWS = { 6: { last: 11, store: [10, 13] } };

class FakeRadio {
  constructor(o = {}) {
    this.o = o;
    this.model = o.model || 1; this.row = ROWS[this.model] || null;   // model 1 by default: no layout row
    this.flash = new Uint8Array(this.row ? 15 * SECTOR : SIZE).fill(0xFF);   // from sector 1; with a row, to sector 15
    this.flash.set(image(3 * SECTOR + 1000, 1));            // the old firmware: sectors 1-4 hold data
    if (this.row) { this.flash.fill(0x5A, 9 * SECTOR, 13 * SECTOR); this.flash.fill(0xC5, 13 * SECTOR); }   // the store 10-13, the unit's 14-15
    this.boot = new Uint8Array(SECTOR).fill(0xB0);          // sector 0: nothing here writes it
    this.log = [];                                          // every erase and write by sector, in order: 'store 10', 'erase 1', 'write 1'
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
  held() { let h = 0; for (let n = 1; n <= 9; n++) if (this.flash.subarray((n - 1) * SECTOR, n * SECTOR).some(x => x !== 0xFF)) h |= 1 << n; return h; }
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
          caps: writer ? O.Cap.UPDATE : this.caps, access: O.Access.CONTROL, release: writer ? 'updater' : this.release });
        if (writer) this.push();
        return;
      case T.FLASH_READ:
        if (this.o.noRead) return unknown();
        this.reads.push(f.offset);
        return say(T.FLASH_DATA, { offset: f.offset, data: this.flash.subarray(f.offset, f.offset + f.length) });
      case T.UPDATE_GET: return !writer && !(this.caps & O.Cap.UPDATE) ? unknown() : say(T.UPDATE_STATE, this.state(f.size));
      case T.UPDATE_BEGIN:
        this.begins++;
        if (writer) { this.start(f); say(T.UPDATE_STATE, this.state()); this.erase(); return; }
        if (this.o.refuse) return say(T.UPDATE_STATE, Object.assign(this.state(), { state: 2, reason: this.o.refuse }));
        this.confirm = true; this.pending = f;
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
    if (this.pending.flags && this.row)                     // su_stock_erase: the store, once, before the handoff
      for (let n = this.row.store[0]; n <= this.row.store[1]; n++) { this.flash.fill(0xFF, (n - 1) * SECTOR, n * SECTOR); this.log.push('store ' + n); }
    this.confirm = false; this.mode = 'writer'; this.start(this.pending);
    if (this.o.bluetooth) { this.push(); this.erase(); } else { this.drop(); this.gone(); this.o.eraseMs ? setTimeout(() => this.erase(), this.o.eraseMs) : this.erase(); }
  }
  gone() {                                                  // USB: the port leaves the bus while the radio changes program
    if (!this.o.goneMs) return;
    this.down = true;
    setTimeout(() => { this.down = false; }, this.o.goneMs);
  }
  start(f) {
    const last = Math.ceil(f.size / SECTOR), list = [], row = f.flags && this.row, top = row ? row.last : 9;
    // stock mode: up to the row's last sector, the store's sectors in that reach too (fwwriter.c plan_erase)
    for (let n = 1; n <= top; n++) if (n <= last || (this.held() & (1 << n)) || (row && n >= row.store[0])) list.push(n);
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

test('the path: the radio\'s writer with bit 28, else the ROM updater; dfu.js still gives the moved functions', async () => {
  const a = rig(), b = rig({ caps: 0 });
  await a.open(); await b.open();
  assert.equal(S.pathFor(a.session()), 'serial');
  assert.equal(S.pathFor(b.session()), 'rom');
  assert.equal(S.pathFor(null), 'rom');
  for (const k of ['checkImage', 'backupVerdict', 'planBackups', 'pruneBackups', 'memoryStore', 'openStore', 'backupName']) assert.equal(D[k], I[k], k);
});

test('backup: FLASH_READ sector by sector, the blank sectors skipped, a startable verdict, kept and pruned', async () => {
  const r = rig();
  await r.open();
  for (let i = 0; i < 4; i++) await r.store.add({ time: i, bytes: r.radio.flash.slice(), bootable: true, why: '' });
  const saved = [];
  r.upd.o.save = rec => saved.push(rec);
  const rec = await r.upd.backup();
  assert.deepEqual(rec.bytes, r.radio.flash);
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
  assert.deepEqual(rec.bytes, r.radio.flash);
  assert.ok(Math.max(...r.radio.reads) >= 8 * SECTOR, 'sector 9 read too');
});

test('backup without bit 28: FLASH_READ answered, so no ROM updater; all 9 sectors read', async () => {
  const r = rig({ caps: 0 });
  await r.open();
  assert.equal(await S.canRead(r.session()), true);
  const rec = await r.upd.backup();
  assert.deepEqual(rec.bytes, r.radio.flash);
  assert.ok(Math.max(...r.radio.reads) >= 8 * SECTOR);
  const old = rig({ caps: 0, noRead: true });
  await old.open();
  assert.equal(await S.canRead(old.session()), false);
});

test('the ROM flow uses the backup taken over the link, with no backup through the updater', async () => {
  const r = rig({ caps: 0 });
  await r.open();
  const rec = await r.upd.backup();
  class Dfu { async open() { return this; } useKeptBackup(b) { this.backup = b; } markUnfinished() {} }
  const flow = new F.Flow(Object.assign({}, D, { Dfu }), { store: r.store });
  flow.linkBackup = rec;
  const c = await flow.connect({});
  assert.equal(c.linked, rec);
  assert.equal(flow.dfu.backup, rec.bytes);
  assert.equal(F.stepOf({ dfu: { backup: flow.dfu.backup } }), 'write');
});

test('write over USB: the confirm, a window of 16, chunks in order, vectors last, the restart checked, the mark cleared', async () => {
  const r = await backedUp({ newRelease: 'OpenPMR 1.1' });
  const steps = new Set();
  const out = await r.upd.write(NEW, p => steps.add(p.step), { release: 'OpenPMR 1.1' });
  assert.deepEqual(written(r), NEW);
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
  assert.deepEqual(written(r), NEW);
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
  assert.deepEqual(written(r), NEW);
  assert.ok(r.radio.acks.includes(1) && r.radio.acks.includes(2));
});

test('a flash error: sent again from the sector\'s start', async () => {
  let once = true;
  const r = await backedUp({ flashError: (radio, f) => f.offset >= SECTOR + 4096 && once && !(once = false) });
  await r.upd.write(NEW);
  assert.deepEqual(written(r), NEW);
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
  assert.deepEqual(written(r), NEW);
  assert.equal(Math.min(...r.radio.offsets.slice(sentBefore)), at, 'nothing before the radio\'s next offset sent again');
  assert.equal(r.radio.begins, 1);
  assert.equal(await r.store.getMark(), null);
});

test('refusals in plain words, nothing changed, the mark gone', async () => {
  for (const [why, words] of [[1, /transmitting/], [3, /battery is under the low-battery warning level/], [4, /too low/], [5, /another model/]]) {
    const r = await backedUp({ refuse: why });
    const before = r.radio.flash.slice();
    await assert.rejects(r.upd.write(NEW), e => e.kind === 'refused' && words.test(e.message));
    assert.deepEqual(r.radio.flash, before);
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

test('a new firmware without UPDATE_GET: the writer\'s own check stands', async () => {
  const r = await backedUp({ oldApp: true });
  const out = await r.upd.write(NEW);
  assert.equal(out.checked, 'radio');
  assert.equal(await r.store.getMark(), null);
});

// The page as app.js and dfu-ui.js run it in the app, over its own bridge (no navigator.serial): the radio found again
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
  assert.deepEqual(written(r), NEW);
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
  assert.deepEqual(written(r), NEW);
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

test('a stock write: from UPDATE_END on no reopen and no HELLO; the link closed with no BYE; rejoin waits for Connect by hand', async () => {
  free();
  const r = await backedUp({ stock: true, bluetooth: true, known: STOCK_KNOWN, hold: R.hold || (() => {}) });
  const n = counted(r);
  const out = await r.upd.write(NEW, null, { release: 'the test stock', stock: true, model: 1 });
  assert.equal(out.stock, true); assert.deepEqual(written(r), NEW);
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
  const n = counted(r);
  const at = Date.now();
  await assert.rejects(r.upd.write(NEW, null, { release: 'the test stock', stock: true, model: 1 }), /leaves the port alone until you press Connect/);
  assert.equal((await r.store.getMark()).ended, true, 'the mark says the image was sent whole');
  await r.upd.load(); assert.ok(r.upd.stockWaiting(), '"The stock firmware started" is offered');
  assert.deepEqual(written(r), NEW);
  assert.ok(Date.now() - at < 2500, 'no wait for the restart: nothing would answer');
  assert.ok((R.isHeld && R.isHeld()));
  assert.equal(r.radio.toStock || 0, 0, 'no HELLO to the stock firmware');
  const mark = await r.store.getMark();
  assert.ok(mark && mark.stock, 'the mark stays: the radio may sit in its writer');
  assert.equal(n.opens, n.atHold, 'no reopen tries after UPDATE_END');
  free();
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

test('every write path asks the stock list: the generic serial write and the ROM flow refuse a listed stock file; the stock path has its own gate', async () => {
  const r = await backedUp({ known: STOCK_KNOWN });
  await assert.rejects(r.upd.write(NEW, null, { release: 'x' }), /the test stock, the stock firmware/);
  const other = await backedUp({ known: [Object.assign({}, STOCK_KNOWN[0], { model: 9 })] });
  await assert.rejects(other.upd.write(NEW, null, { stock: true }), /knows as a stock release for the connected radio/);
  await assert.rejects(other.upd.write(NEW, null, { stock: true }), /the model the radio reports: model \d+, its model setting/);
  const none = await backedUp({});
  await assert.rejects(none.upd.write(NEW, null, { stock: true, model: 1 }), /knows as a stock release/);
  for (const x of [r, other, none]) { assert.equal(x.radio.begins, 0); assert.equal(await x.store.getMark(), null); }
  const flow = new F.Flow(D, { store: I.memoryStore(), known: STOCK_KNOWN });
  flow.dfu = { backup: { id: 1 }, write: async () => { throw new Error('written'); } };
  await assert.rejects(flow.write(NEW, null), /the test stock, the stock firmware/);
});

test('refusal words: reason 0 says nothing changed; a stock refusal 7 says the store may be gone', () => {
  const U = require('../serial-update.js');
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 0 }), /Nothing changed/);
  assert.match(U.stateWords({ state: U.ST.REFUSED, reason: 7 }, true), /settings and channels .* may be gone/);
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

test('back to the stock firmware on a PMR-171: a V3.7.7-sized file written to 1-11, the store 10-13 erased once first, the writer never at 0 or 12-15', async () => {
  const r = await backedUp({ model: 6, stock: true, known: KNOWN377 });
  const boot = r.radio.boot.slice(), unit = r.radio.flash.slice(13 * SECTOR);
  const k = await Stock.recognise(RAW377, r.session().radio, { known: KNOWN377 });
  assert.ok(k.ok, k.why); assert.equal(k.model, 6);
  assert.ok(k.image.length > 10 * SECTOR && k.image.length <= 11 * SECTOR, 'the image ends in sector 11');
  const out = await r.upd.write(k.image, null, { release: k.name, stock: true });
  assert.equal(out.stock, true); assert.equal(out.checked, 'radio'); assert.equal(out.release, k.name);
  assert.deepEqual(r.radio.flash.subarray(0, k.image.length), k.image, 'the image whole in sectors 1-11');
  assert.deepEqual(sectors(r, 'store'), [10, 11, 12, 13], 'the store erased once each, in order');
  assert.ok(r.radio.log.slice(0, 4).every(e => e.startsWith('store ')), 'the store erase before any erase or write of the writer');
  assert.deepEqual(sectors(r, 'erase'), span(1, 11), 'the writer erased 1-11 once each');
  assert.deepEqual([...new Set(sectors(r, 'write'))].sort((a, b) => a - b), span(1, 11), 'sectors 1-11 written');
  for (const n of [0, 12, 13, 14, 15]) assert.ok(!sectors(r, 'erase').includes(n) && !sectors(r, 'write').includes(n), 'the writer never at ' + n);
  assert.deepEqual(r.radio.boot, boot, 'sector 0 as it was');
  assert.ok(r.radio.flash.subarray(11 * SECTOR, 13 * SECTOR).every(x => x === 0xFF), 'sectors 12-13: blank from the store erase');
  assert.deepEqual(r.radio.flash.subarray(13 * SECTOR), unit, 'sectors 14-15 as they were');
  assert.equal(await r.store.getMark(), null);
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
