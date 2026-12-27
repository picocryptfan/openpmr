'use strict';
// web/dfu.js against a mock of the STM32H7's ROM updater (DfuSe over WebUSB): the guards, the layout cross-check,
// the image checks, the write order, the read-back and failures mid-write. No device, no USB.
const test = require('node:test');
const assert = require('node:assert/strict');
const D = require('../dfu.js');

const H7 = '@Internal Flash   /0x08000000/16*128Kg';
const MB = 1 << 20, FLASH = 0x08000000, TS = 1024;

// The mock: 2 MB of flash that only clears bits on a write (as real flash does), the DFU 1.1 state machine, the
// DfuSe commands, and a record of every erase, write, read and alt setting. Anything outside sectors 1-9, a mass
// erase or a read-unprotect lands in `bad`.
class MockRom {
  constructor(o = {}) {
    this.o = o;
    this.flash = new Uint8Array(2 * MB);
    for (let i = 0; i < this.flash.length; i++) this.flash[i] = (i * 7 + 3) & 0xFF;     // the old contents
    this.names = o.names || [H7, '@Option Bytes  /0x5200201C/01*128 e', '@OTP Memory /0x08FFF000/01*1Ke'];
    this.ts = o.ts || TS;
    this.configuration = { interfaces: [{ interfaceNumber: 0,
      alternates: this.names.map((n, i) => ({ alternateSetting: i, interfaceName: n })) }] };
    this.opened = false; this.alt = null; this.state = 2; this.status = 0; this.ptr = 0;
    this.pending = null; this.busy = 0; this.log = []; this.bad = []; this.writes = 0; this.statuses = 0;
  }
  async open() { this.opened = true; }
  async selectConfiguration() {}
  async claimInterface() {}
  async selectAlternateInterface(i, a) { this.alt = a; this.log.push({ op: 'alt', alt: a }); }
  touch(op, addr, len) {
    this.log.push({ op, addr, len });
    if (this.alt !== 0 || addr < 0x08020000 || addr + len > 0x08140000) this.bad.push(op + ' ' + addr.toString(16));
  }
  configDesc() {
    const b = [9, 2, 0, 0, 1, 1, 0, 0x80, 50];
    this.names.forEach((_, i) => b.push(9, 4, 0, i, 0, 0xFE, 0x01, 0x02, 4 + i));
    if (!this.o.noFunc) b.push(9, 0x21, 0x0B, 0xFF, 0x00, this.ts & 0xFF, this.ts >> 8, 0x1A, 0x01);
    b[2] = b.length & 0xFF; b[3] = b.length >> 8;
    return new Uint8Array(b);
  }
  ok(bytes) { const u = Uint8Array.from(bytes); return { status: 'ok', data: new DataView(u.buffer) }; }
  async controlTransferIn(s, len) {
    if (s.requestType === 'standard') return this.ok(this.configDesc().subarray(0, len));
    if (s.request === D.REQ.GETSTATUS) {
      this.statuses++;
      if (this.o.hangStatusAt && this.statuses === this.o.hangStatusAt) return new Promise(() => {});
      if (this.pending && this.state === 3) { this.state = 4; this.busy = 0; }
      else if (this.pending && this.state === 4) {
        if (this.pending.hang) this.busy++;
        else if (this.pending.fail) { this.status = 3; this.state = 10; this.pending = null; }
        else { this.run(this.pending); this.pending = null; this.state = 5; }
      }
      const poll = this.state !== 4 ? 0 : this.pending && this.pending.hang && this.o.hangPollMs ? this.o.hangPollMs : 50;
      return this.ok([this.status, poll & 0xFF, (poll >> 8) & 0xFF, (poll >> 16) & 0xFF, this.state, 0]);
    }
    if (s.request === D.REQ.UPLOAD) {
      if (this.o.rdp || (this.state !== 2 && this.state !== 9)) { this.state = 10; return { status: 'stall' }; }
      this.state = 9;
      const addr = this.ptr + (s.value - 2) * (this.o.addrByLength ? len : this.ts);
      this.touch('read', addr, len);
      return this.ok(this.flash.subarray(addr - FLASH, addr - FLASH + len - (this.o.shortRead ? 1 : 0)));
    }
    return { status: 'stall' };
  }
  async controlTransferOut(s, data) {
    if (s.request === D.REQ.ABORT) { this.state = 2; this.pending = null; return { status: 'ok' }; }
    if (s.request === D.REQ.CLRSTATUS) { this.state = 2; this.status = 0; return { status: 'ok' }; }
    if (s.request !== D.REQ.DNLOAD) return { status: 'stall' };
    const d = data ? Uint8Array.from(data) : new Uint8Array(0);
    if (this.o.hangDnload) {                             // a DNLOAD that never answers: { op: 'erase' | 'write', at: n }
      const kind = s.value !== 0 ? 'write' : d[0] === 0x41 ? 'erase' : 'other';
      this.dnloads = this.dnloads || {};
      this.dnloads[kind] = (this.dnloads[kind] || 0) + 1;
      if (kind === this.o.hangDnload.op && this.dnloads[kind] === this.o.hangDnload.at) return new Promise(() => {});
    }
    if (s.value === 0) {
      if (d.length === 0) { if (this.o.failLeave) return { status: 'stall' }; this.log.push({ op: 'leave', addr: this.ptr }); this.state = 7; return { status: 'ok' }; }
      const addr = d.length === 5 ? (d[1] | d[2] << 8 | d[3] << 16 | d[4] << 24) >>> 0 : null;
      if (d[0] === 0x21 && addr !== null) this.pending = { op: 'ptr', addr };
      else if (d[0] === 0x41 && addr !== null) this.pending = { op: 'erase', addr };
      else { this.bad.push('command ' + Array.from(d).join(',')); this.pending = { op: 'none' }; }
    } else {
      this.writes++;
      const w = { op: 'write', addr: this.ptr + (s.value - 2) * (this.o.addrByLength ? d.length : this.ts), bytes: d };
      if (this.o.failWriteAt === this.writes) w.fail = true;
      if (this.o.hangWriteAt === this.writes) w.hang = true;
      this.pending = w;
    }
    this.state = 3;
    return { status: 'ok' };
  }
  run(p) {
    if (p.op === 'ptr') this.ptr = p.addr;
    if (p.op === 'erase') { this.touch('erase', p.addr, 0x20000); this.flash.fill(0xFF, p.addr - FLASH, p.addr - FLASH + 0x20000); }
    if (p.op === 'write') {
      this.touch('write', p.addr, p.bytes.length);
      p.bytes.forEach((v, i) => { this.flash[p.addr - FLASH + i] &= v; });
      if (this.o.corrupt !== undefined && this.o.corrupt >= p.addr && this.o.corrupt < p.addr + p.bytes.length)
        this.flash[this.o.corrupt - FLASH] ^= 0x10;
    }
  }
}

// a made-up image that passes make-update.py's checks: SP in AXI SRAM, reset vector inside, Thumb bit set
function image(len, o = {}) {
  const img = new Uint8Array(len);
  for (let i = 8; i < len; i++) img[i] = (i * 13 + 1) & 0xFF;
  const dv = new DataView(img.buffer);
  dv.setUint32(0, o.sp !== undefined ? o.sp : 0x24080000, true);
  dv.setUint32(4, o.reset !== undefined ? o.reset : 0x08020199, true);
  return img;
}
// Byte arrays over 4 KB are compared here, never with deepEqual: node's diff of two large arrays can fill memory
// (dfu-web-4). Fails with the first differing offset, the two bytes there and the lengths.
function sameBytes(a, b, what) {
  const n = Math.min(a.length, b.length);
  let i = 0;
  while (i < n && a[i] === b[i]) i++;
  if (i === n && a.length === b.length) return;
  const at = v => v === undefined ? 'none' : '0x' + v.toString(16).padStart(2, '0');
  assert.fail((what ? what + ': ' : '') + 'bytes differ at offset 0x' + i.toString(16) + ' (' + at(a[i]) + ' against ' +
    at(b[i]) + '); lengths ' + a.length + ' and ' + b.length);
}

function fakeClock() { let t = 0; return { sleep: ms => { t += ms; return Promise.resolve(); }, now: () => t }; }
const connect = (rom, o) => new D.Dfu(rom, Object.assign(fakeClock(), o || {})).open();
const ops = (rom, op) => rom.log.filter(e => e.op === op);
const sector = (rom, n) => rom.flash.subarray(n * 0x20000, (n + 1) * 0x20000);

test('the layout string: the H7 ROM\'s forms parse to 16 sectors of 128 KB', () => {
  for (const s of [H7, '@Internal Flash  /0x08000000/08*128Kg,08*128Kg']) {
    const l = D.parseLayout(s);
    assert.equal(l.regions[0].sectors.length, 16);
    assert.ok(D.checkLayout(l));
  }
});

test('a sector count no flash has is refused before any sector is listed', () => {
  const l = n => '@Internal Flash  /0x08000000/' + n + '*128Kg';
  assert.equal(D.parseLayout(l(1024)).regions[0].sectors.length, 1024);
  assert.throws(() => D.parseLayout(l(1025)), e => e instanceof D.DfuError && /1025 sectors/.test(e.message));   // first: the next would hang without the limit
  assert.throws(() => D.parseLayout(l(999999999)), D.DfuError);
  assert.throws(() => D.parseLayout(l('9'.repeat(400))), D.DfuError);
});

test('a wrong layout string is refused before any alt setting is selected', async () => {
  const wrong = ['@Internal Flash  /0x08000000/04*016Kg,01*064Kg,07*128Kg', '@Internal Flash  /0x08000000/8*128Kg',
    '@Internal Flash  /0x08100000/16*128Kg', '@Internal Flash  /0x08000000/01*128Kg,09*128Ka,06*128Kg',
    '@Internal Flash  /0x08000000/16*128Kg/0x08100000/1*128Kg', '@Internal Flash  /0x08000000', '@Internal Flash  /zz/16*128Kg'];
  for (const s of wrong) {
    const rom = new MockRom({ names: [s] });
    await assert.rejects(connect(rom), D.DfuError, s);
    assert.equal(ops(rom, 'alt').length, 0, s);
  }
});

test('only the internal flash alt setting is ever selected', async () => {
  const rom = new MockRom({ names: ['@Option Bytes  /0x5200201C/01*128 e', H7] });
  const dfu = await connect(rom);
  assert.deepEqual(ops(rom, 'alt'), [{ op: 'alt', alt: 1 }]);
  assert.equal(dfu.transferSize, TS);
  const none = new MockRom({ names: ['@Option Bytes  /0x5200201C/01*128 e'] });
  await assert.rejects(connect(none), /no "@Internal Flash" alt setting/);
  assert.equal(ops(none, 'alt').length, 0);
});

test('the guards refuse sector 0, sectors 10-15, other commands and addresses outside sectors 1-9', async () => {
  const rom = new MockRom();
  const dfu = await connect(rom);
  for (const n of [0, 10, 11, 14, 15, -1, 1.5]) await assert.rejects(dfu.eraseSector(n), /refused: erase of sector/);
  await assert.rejects(dfu._command(0x41, FLASH), /outside sectors 1-9/);              // sector 0 by address
  await assert.rejects(dfu._command(0x41, 0x08140000), /outside sectors 1-9/);         // sector 10
  await assert.rejects(dfu._command(0x41, 0x08020100), /not a sector start/);
  await assert.rejects(dfu._command(0x41), /outside sectors 1-9/);                     // mass erase: no address
  await assert.rejects(dfu._command(0x92, 0x08020000), /refused: DfuSe command/);      // read unprotect
  await assert.rejects(dfu._command(0x21, 0x1FF09800), /outside sectors 1-9/);
  await assert.rejects(dfu.read(FLASH, 32), /refused: read/);
  await assert.rejects(dfu.read(0x0813FFF0, 32), /refused: read/);
  await assert.rejects(dfu._writeBlocks(0x08020000, [{ addr: 0x08140000, bytes: new Uint8Array(32) }]), /refused: write/);
  await assert.rejects(dfu._writeBlocks(0x08020000, [{ addr: 0x0801FC00, bytes: new Uint8Array(32) }]), /refused: write/);
  await assert.rejects(dfu.leave(), /refused: leave before the read-back matched/);
  assert.deepEqual(rom.bad, []);
  assert.equal(ops(rom, 'erase').length + ops(rom, 'write').length + ops(rom, 'leave').length, 0);
});

test('a bad image is refused before anything is erased, with make-update.py\'s reasons', async () => {
  const cases = [
    [new Uint8Array(4), /too short/],
    [image(4096, { sp: 0x20010000 }), /stack pointer 0x20010000 outside/],
    [image(4096, { sp: 0x24100000 }), /stack pointer/],
    [image(4096, { reset: 0x08020198 }), /not a Thumb address/],
    [image(4096, { reset: 0x08030001 }), /outside the image/],
    [image(0x08140000 - 0x08020000 + 1), /past sector 9/],
  ];
  for (const [img, why] of cases) {
    assert.match(D.checkImage(img, 0x08140000).errs.join(';'), why);   // layout-11-2: the ROM updater path's end, sector 9
    const rom = new MockRom();
    const dfu = await connect(rom);
    await dfu.takeBackup();
    await assert.rejects(dfu.write(img), e => why.test(e.message) && e.phase === 'none' && /Nothing on the radio/.test(e.state));
    assert.equal(ops(rom, 'erase').length, 0);
  }
  // the test images: the page's copy of the list is tools/test-images.txt, and each is refused by its text alone
  const list = require('node:fs').readFileSync(require('node:path').join(__dirname, '../../tools/test-images.txt'), 'utf8')
    .split('\n').filter(l => l && l[0] !== '#').map(l => l.split('\t'));
  assert.ok(list.length >= 4);
  assert.deepEqual(require('../fwimage.js').TEST_IMAGES, list);
  for (const [text, what] of list) {
    const img = image(4096); img.set(Buffer.from(text), 2001);
    assert.deepEqual(D.checkImage(img).errs, ['this is ' + what]);
    img[2001] = 0x70;
    assert.equal(D.checkImage(img).ok, true);
  }
  const ok = D.checkImage(image(1000));
  assert.ok(ok.ok); assert.equal(ok.padded.length, 1024); assert.equal(ok.padded[1000], 0xFF);
  assert.equal(D.checkImage(image(0x08140000 - 0x08020000)).ok, true);
});

test('no write without a backup taken on this connection', async () => {
  const rom = new MockRom();
  const dfu = await connect(rom);
  await assert.rejects(dfu.write(image(4096)), /no backup/);
  assert.equal(ops(rom, 'erase').length, 0);
});

test('the order: backup first, the image\'s sectors and the ones past it that hold data, vectors last, read back, then leave', async () => {
  const rom = new MockRom();
  const before = rom.flash.slice();
  const dfu = await connect(rom);
  const img = image(0x20000 + 3000);                    // reaches into sector 2
  const backup = await dfu.takeBackup();
  sameBytes(backup, before.subarray(0x20000, 0x140000));
  const steps = [];
  await dfu.write(img, p => steps.push(p.step));
  const firstErase = rom.log.findIndex(e => e.op === 'erase');
  assert.ok(firstErase > 0);
  const backupReads = rom.log.slice(0, firstErase).filter(e => e.op === 'read').reduce((s, e) => s + e.len, 0);
  assert.equal(backupReads, 9 * 0x20000, 'all of sectors 1-9 read before the first erase');
  assert.deepEqual(ops(rom, 'erase').map(e => (e.addr - FLASH) / 0x20000), [1, 2, 3, 4, 5, 6, 7, 8, 9]);   // dfu-web-3
  const writes = ops(rom, 'write');
  assert.equal(writes[writes.length - 1].addr, 0x08020000, 'the vector block is written last');
  assert.equal(writes.filter(w => w.addr === 0x08020000).length, 1);
  const vecAt = rom.log.findIndex(e => e.op === 'write' && e.addr === 0x08020000);
  assert.ok(rom.log.slice(firstErase, vecAt).some(e => e.op === 'read'), 'the body is read back before the vectors go in');
  assert.ok(rom.log.slice(vecAt).some(e => e.op === 'read' && e.addr === 0x08020000), 'the vectors are read back');
  assert.deepEqual(steps.filter((s, i) => s !== steps[i - 1]), ['erase', 'write', 'verify', 'vectors']);
  const padded = D.checkImage(img).padded;
  sameBytes(rom.flash.subarray(0x20000, 0x20000 + padded.length), padded);
  assert.ok(rom.flash.subarray(0x20000 + padded.length, 0x140000).every(b => b === 0xFF), 'blank past the image (dfu-web-3)');
  for (const n of [0, 10, 11, 14, 15]) sameBytes(sector(rom, n), before.subarray(n * 0x20000, (n + 1) * 0x20000), 'sector ' + n);
  await dfu.leave();
  const leave = ops(rom, 'leave');
  assert.equal(leave.length, 1); assert.equal(leave[0].addr, FLASH);
  assert.ok(rom.log.indexOf(leave[0]) > vecAt);
  assert.deepEqual(rom.bad, []);
});

test('verify catches a wrong byte: in the body the vectors stay blank; in the vectors, no leave', async () => {
  const img = image(8192);
  let rom = new MockRom({ corrupt: 0x08020000 + 5000 });
  let dfu = await connect(rom);
  await dfu.takeBackup();
  await assert.rejects(dfu.write(img), e => /read-back differs at 0x08021388/.test(e.message) && e.phase === 'erased' &&
    /vector table is blank/.test(e.state) && /backup file/.test(e.recover) && /docs\/install.md/.test(e.recover));
  assert.ok(rom.flash.subarray(0x20000, 0x20000 + TS).every(b => b === 0xFF), 'vector block still erased');
  await assert.rejects(dfu.leave(), /refused/);

  rom = new MockRom({ corrupt: 0x08020000 + 4 });
  dfu = await connect(rom);
  await dfu.takeBackup();
  await assert.rejects(dfu.write(img), e => /vector table differs/.test(e.message) && e.phase === 'vectors');
  await assert.rejects(dfu.leave(), /refused/);
  assert.equal(ops(rom, 'leave').length, 0);
  assert.deepEqual(rom.bad, []);
});

test('a status error mid-write stops the job and says what state the flash is in', async () => {
  const rom = new MockRom({ failWriteAt: 3 });
  const dfu = await connect(rom);
  await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192)), e => /write at 0x08020C00 failed: write error/.test(e.message) &&
    e.phase === 'erased' && /bootloader will not start/.test(e.state));
  assert.equal(ops(rom, 'write').length, 2);
  assert.ok(rom.flash.subarray(0x20000, 0x20000 + TS).every(b => b === 0xFF));
});

test('a poll timeout mid-write: the updater stays busy, the job stops at the cap', async () => {
  const rom = new MockRom({ hangWriteAt: 2 });
  const dfu = await connect(rom, { busyCapMs: 3000 });
  await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192)), e => /stayed busy for over 3 s/.test(e.message) && e.phase === 'erased');
  assert.ok(rom.busy > 10 && rom.busy < 100);
});

test('a status request that never answers times out', async () => {
  const rom = new MockRom();
  const dfu = await connect(rom, { xferTimeoutMs: 30 });
  await dfu.takeBackup();
  rom.o.hangStatusAt = rom.statuses + 12;               // during the erases
  await assert.rejects(dfu.write(image(8192)), e => /no answer in 30 ms/.test(e.message) && e.phase === 'erased');
});

test('dfu-web-5: a DNLOAD that never answers, for a data block and for an erase, stops the job with its phase and a plain message', async () => {
  for (const [op, at] of [['write', 2], ['erase', 1], ['erase', 3]]) {
    const rom = new MockRom();
    const dfu = await connect(rom, { xferTimeoutMs: 30 });
    await dfu.takeBackup();
    rom.o.hangDnload = { op, at };
    await assert.rejects(dfu.write(image(8192)), e => {
      assert.match(e.message, /USB write: no answer in 30 ms/, op + ' ' + at);
      assert.equal(e.phase, 'erased', op + ' ' + at);                     // the flash may be part erased from here on
      assert.match(e.state, /bootloader will not start/, op + ' ' + at);
      assert.ok(e.recover, op + ' ' + at);
      return true;
    });
    assert.equal(rom.dnloads[op], at, op + ' ' + at);                    // stopped at the one that hung, nothing after it
    assert.equal(ops(rom, 'leave').length, 0);
    assert.deepEqual(rom.bad, []);
  }
});

test('a backup file can be written back, and its name carries the UTC time', async () => {
  const rom = new MockRom();
  const dfu = await connect(rom);
  const img = image(0x08140000 - 0x08020000);
  await dfu.takeBackup();
  await dfu.write(img);
  sameBytes(await dfu.takeBackup(), img);
  assert.equal(D.backupName(new Date(Date.UTC(2026, 11, 3, 18, 5, 9, 250))), 'pmr171-backup-20261203T180509Z.bin');
  const s = D.memoryStore();
  await s.add({ name: 'a', bytes: new Uint8Array(4) });
  assert.equal((await s.all()).length, 1);
});

test('review: the transfer size comes from the updater; missing or odd refuses before any alt setting', async () => {
  for (const o of [{ noFunc: true }, { ts: 1000 }, { ts: 48 }, { ts: 16 }]) {
    const rom = new MockRom(o);
    await assert.rejects(connect(rom), e => e instanceof D.DfuError && /transfer size/.test(e.message), JSON.stringify(o));
    assert.equal(ops(rom, 'alt').length, 0);
  }
  assert.equal((await connect(new MockRom({ ts: 2048 }))).transferSize, 2048);
});

test('review: only whole transfer blocks go out, so an updater that addresses a block by its length still lands right', async () => {
  const rom = new MockRom({ addrByLength: true });
  const before = rom.flash.slice();
  const dfu = await connect(rom);
  await dfu.takeBackup();
  const img = image(5000);
  await dfu.write(img);
  sameBytes(rom.flash.subarray(0x20000, 0x20000 + 5000), img);
  assert.ok(ops(rom, 'write').every(w => w.len === TS));
  assert.ok(sector(rom, 2).every(x => x === 0xFF), "sector 2 erased past the file, and no block landed in it");   // held data past the file is erased since 4569c31f
  assert.deepEqual(rom.bad, []);
});

test('review: a failure while the vectors go in, or in the restart, says what the flash holds', async () => {
  let rom = new MockRom({ failWriteAt: 8 });           // image(8192): 7 body blocks, then the vector block
  let dfu = await connect(rom);
  await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192)), e => /write at 0x08020000 failed/.test(e.message) && e.phase === 'vectors' &&
    /may be part written/.test(e.state) && /backup file/.test(e.recover));
  rom = new MockRom({ failLeave: true });
  dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(8192));
  await assert.rejects(dfu.leave(), e => e.phase === 'written' && /read back the same/.test(e.state) &&
    /off and on/.test(e.state) && e.recover === '');
});

test('review: a huge poll timeout from the updater is still held to the cap', async () => {
  const rom = new MockRom({ hangWriteAt: 2, hangPollMs: 0xFFFFFF });
  let t = 0;
  const dfu = await connect(rom, { busyCapMs: 3000, sleep: ms => { t += ms; return Promise.resolve(); }, now: () => t });
  await dfu.takeBackup();
  const t0 = t;
  await assert.rejects(dfu.write(image(8192)), e => /stayed busy for over 3 s/.test(e.message) && e.phase === 'erased');
  assert.ok(t - t0 < 10000, 'waited ' + (t - t0) + ' ms');
});

test('review: a refused or short read stops the backup with a plain message, and nothing is erased', async () => {
  for (const o of [{ rdp: true }, { shortRead: true }]) {
    const rom = new MockRom(o);
    const dfu = await connect(rom);
    await assert.rejects(dfu.takeBackup(), e => /no backup and nothing was erased/.test(e.message) && e.phase === 'none' &&
      /Nothing on the radio has changed/.test(e.state));
    await assert.rejects(dfu.write(image(8192)), /no backup/);
    assert.equal(ops(rom, 'erase').length, 0);
  }
  const rom = new MockRom();
  const dfu = await connect(rom);
  await dfu.takeBackup();
  rom.o.rdp = true;
  await assert.rejects(dfu.takeBackup(), /no backup/);
  rom.o.rdp = false;
  await assert.rejects(dfu.write(image(8192)), /no backup/);
  assert.equal(ops(rom, 'erase').length, 0);
});

test('dfu-web-2: each backup gets a verdict from the image checks; one read after an unfinished write is never startable', async () => {
  const rom = new MockRom();
  const dfu = await connect(rom);
  const old = await dfu.takeBackup();
  assert.equal(D.backupVerdict(old).bootable, false);                 // the mock's old contents hold no vector table
  await dfu.write(image(8192));
  const good = await dfu.takeBackup();
  assert.deepEqual(D.backupVerdict(good), { bootable: true, why: 'holds a startable image' });
  assert.equal(D.backupVerdict(good, true).bootable, false);
  const erased = good.slice(); erased.fill(0xFF, 0, 1024);
  assert.match(D.backupVerdict(erased).why, /vector table is erased/);
  assert.equal(D.backupVerdict(good.subarray(1)).bootable, false);
});

test('dfu-web-2: the "write started" mark goes in before the first erase and comes out only after the vectors verify', async () => {
  const s = D.memoryStore(), seen = [];
  const hooks = rom => ({ started: async () => { seen.push(['set', ops(rom, 'erase').length]); await s.setMark({ time: 1, serial: 'A', backup: 1 }); },
    verified: async () => { seen.push(['clear', ops(rom, 'write').at(-1).addr]); await s.clearMark(); } });
  let rom = new MockRom({ failWriteAt: 3 });
  let dfu = await connect(rom);
  await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192), null, hooks(rom)), e => e.phase === 'erased');
  assert.deepEqual(seen, [['set', 0]]);
  assert.deepEqual(await s.getMark(), { time: 1, serial: 'A', backup: 1 });
  rom = new MockRom(); dfu = await connect(rom); await dfu.takeBackup();
  await dfu.write(image(8192), null, hooks(rom));
  assert.deepEqual(seen.slice(1), [['set', 0], ['clear', 0x08020000]]);
  assert.equal(await s.getMark(), null);
  rom = new MockRom(); dfu = await connect(rom); await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192), null, { started: () => Promise.reject(new Error('quota')) }),
    e => /nothing was erased/.test(e.message) && e.phase === 'none');
  assert.equal(ops(rom, 'erase').length, 0);
});

test('dfu-web-2: the page offers this radio\'s newest startable backup', () => {
  const ok = { bootable: true, why: 'x' }, no = { bootable: false, why: 'y' };
  const rs = [Object.assign({ id: 1, time: 10, serial: 'A' }, ok), Object.assign({ id: 2, time: 20, serial: 'A' }, no),
    Object.assign({ id: 3, time: 30, serial: 'B' }, ok), Object.assign({ id: 4, time: 5, serial: 'A' }, no),
    Object.assign({ id: 5, time: 40, serial: 'A' }, ok)];
  const p = D.planBackups(rs, 'A');
  assert.equal(p.offer.id, 5);
  assert.deepEqual(p.others.map(r => r.id), [2, 1, 4]);
  assert.deepEqual(p.foreign.map(r => r.id), [3]);
  assert.equal(D.planBackups(rs.filter(r => r.id !== 5), 'A').offer.id, 1);      // the newer, broken one is not offered
  assert.equal(D.planBackups(rs, null).offer.id, 5);
  assert.equal(D.planBackups(rs, null).foreign.length, 0);
  assert.deepEqual(D.pruneBackups(rs), []);                                     // dfu-web-3: 2 not startable kept
  const blank = new Uint8Array(D.APP_END - D.APP_BASE).fill(0xFF);              // a record from before verdicts
  assert.equal(D.planBackups([{ id: 1, time: 1, bytes: blank }], null).offer, null);
});

test('dfu-web-2: after an unfinished write, a kept startable backup stands in for a fresh one', async () => {
  const rom = new MockRom();
  let dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(8192));
  const good = await dfu.takeBackup();
  rom.o.failWriteAt = rom.writes + 3;
  await assert.rejects(dfu.write(image(8192, { sp: 0x24070000 })), e => e.phase === 'erased');
  dfu = await connect(rom);
  await assert.rejects(dfu.write(image(8192)), /no backup/);
  assert.throws(() => dfu.useKeptBackup(new Uint8Array(D.APP_END - D.APP_BASE).fill(0xFF)), /not a whole, startable/);
  assert.throws(() => dfu.useKeptBackup(good.subarray(0, 1024)), /not a whole, startable/);
  dfu.useKeptBackup(good);
  await dfu.write(good);
  sameBytes(await dfu.takeBackup(), good);
});

test('dfu-web-2: restart without writing sends the same leave and nothing else; refused after an unfinished write', async () => {
  let rom = new MockRom();
  let dfu = await connect(rom);
  await dfu.restart();
  assert.deepEqual(ops(rom, 'leave').map(e => e.addr), [0x08000000]);
  assert.equal(ops(rom, 'erase').length + ops(rom, 'write').length + ops(rom, 'read').length, 0);
  rom = new MockRom({ failWriteAt: 3 }); dfu = await connect(rom); await dfu.takeBackup();
  await assert.rejects(dfu.write(image(8192)), e => e.phase === 'erased');
  await assert.rejects(dfu.restart(), e => /didn't finish/.test(e.message) && e.phase === 'erased');
  assert.equal(ops(rom, 'leave').length, 0);
  rom = new MockRom({ failLeave: true }); dfu = await connect(rom);
  await assert.rejects(dfu.restart(), e => /restart failed/.test(e.message) && /Nothing on the radio has changed/.test(e.state));
});

test('dfu-web-2: a backup file goes back like an update; its blank trailing sectors are not erased, and it reads back equal', async () => {
  const rom = new MockRom();
  rom.flash.fill(0xFF, 0x20000, 0x140000);
  const dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(0x50000));                                          // sectors 1-3
  const backup = await dfu.takeBackup();
  assert.equal(backup.length, 1179648);
  const c = D.checkImage(backup);
  assert.ok(c.ok);
  assert.equal(c.info.lastSector, 3);
  assert.equal(c.padded.length, 0x60000);
  assert.equal(c.info.blankTail, 0x120000 - 0x60000);
  await dfu.write(image(0x30000, { sp: 0x24070000 }));                      // a later update over sectors 1-2
  rom.log.length = 0;
  await dfu.write(backup);
  assert.deepEqual(ops(rom, 'erase').map(e => e.addr), [0x08020000, 0x08040000, 0x08060000]);
  assert.equal(ops(rom, 'write').at(-1).addr, 0x08020000);                  // the vector table still last
  sameBytes(await dfu.takeBackup(), backup);
  assert.deepEqual(rom.bad, []);
  const broken = backup.slice(); broken.fill(0xFF, 0, 8);                   // refused like any image, nothing erased
  rom.log.length = 0;
  await assert.rejects(dfu.write(broken), e => /refused/.test(e.message) && e.phase === 'none');
  assert.equal(ops(rom, 'erase').length, 0);
  assert.equal(D.checkImage(image(8192)).info.blankTail, 0);               // an image with no blank sector is not cut
});

test('dfu-web-3: a long image, then a shorter one, reads back as the short one plus blank; blank sectors are not erased', async () => {
  const rom = new MockRom();
  rom.flash.fill(0xFF, 0x20000, 0x140000);
  rom.flash.fill(0x5A, 0x100000, 0x100010);                                // stray data in sector 8 only
  const dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(0x70000));                                          // sectors 1-4
  assert.deepEqual(ops(rom, 'erase').map(e => (e.addr - FLASH) / 0x20000), [1, 2, 3, 4, 8]);
  rom.log.length = 0;
  const short = image(0x20000 + 100, { sp: 0x24070000 });                   // sectors 1-2
  const r = await dfu.write(short);
  assert.deepEqual(r.erased, [1, 2, 3, 4]);                                // 5-9 are blank now, so left alone
  assert.deepEqual(ops(rom, 'erase').map(e => (e.addr - FLASH) / 0x20000), [1, 2, 3, 4]);
  const reads = ops(rom, 'read'), readEnd = Math.max(...reads.map(e => e.addr + e.len));
  assert.equal(readEnd, 0x080A0000, 'the read-back reaches the end of sector 4');
  const want = new Uint8Array(0x120000).fill(0xFF); want.set(short);
  sameBytes(await dfu.takeBackup(), want);
  assert.deepEqual(rom.bad, []);
  // the read-back catches a sector past the image that did not come back blank
  rom.log.length = 0;
  await dfu.write(image(0x70000));
  const fill = rom.flash.fill.bind(rom.flash);                              // sector 4's erase fails silently
  rom.flash.fill = (v, a, b) => (a === 0x80000 ? rom.flash : fill(v, a, b));
  await assert.rejects(dfu.write(short), e => /read-back differs at 0x08080000/.test(e.message));
});

test('dfu-web-3: a rollback from a backup file reads back equal to that backup across all 9 sectors', async () => {
  const rom = new MockRom();
  rom.flash.fill(0xFF, 0x20000, 0x140000);
  const dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(0x30000));                                          // sectors 1-2
  const backup = await dfu.takeBackup();
  await dfu.write(image(0x110000, { sp: 0x24070000 }));                     // a later, longer update: sectors 1-9
  await dfu.takeBackup();                                                   // a fresh connection's backup, as the page takes
  rom.log.length = 0;
  await dfu.write(backup);
  assert.deepEqual(ops(rom, 'erase').map(e => (e.addr - FLASH) / 0x20000), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
  sameBytes(rom.flash.subarray(0x20000, 0x140000), backup);
  // after an unfinished write, a kept backup stands in: every sector of 1-9 is erased, since any may hold data
  rom.o.failWriteAt = rom.writes + 3;
  await assert.rejects(dfu.write(image(0x110000)), e => e.phase === 'erased');
  const d2 = await connect(rom);
  d2.useKeptBackup(backup);
  delete rom.o.failWriteAt; rom.log.length = 0;
  await d2.write(backup);
  assert.equal(ops(rom, 'erase').length, 9);
  sameBytes(rom.flash.subarray(0x20000, 0x140000), backup);
});

test('dfu-web-3: at most 3 startable backups per radio, 2 not startable in all, and the marked one always kept', () => {
  const ok = { bootable: true, why: 'x' }, no = { bootable: false, why: 'y' };
  const r = (id, serial, v) => Object.assign({ id, time: id, serial }, v);
  const rs = [r(1, 'A', ok), r(2, 'A', ok), r(3, 'A', ok), r(4, 'A', ok), r(5, 'A', ok),
    r(6, 'B', ok), r(7, 'B', ok), r(8, null, ok), r(9, undefined, ok), r(10, null, ok), r(11, null, ok),
    r(12, 'A', no), r(13, 'B', no), r(14, null, no)];
  assert.deepEqual(D.pruneBackups(rs).sort((a, b) => a - b), [1, 2, 8, 12]);
  assert.deepEqual(D.pruneBackups(rs, 1).sort((a, b) => a - b), [2, 8, 12]);      // the mark's backup stays
  assert.deepEqual(D.pruneBackups(rs, 12).sort((a, b) => a - b), [1, 2, 8]);      // even a not-startable one
  const blank = new Uint8Array(D.APP_END - D.APP_BASE).fill(0xFF);                // no verdict stored: worked out
  assert.deepEqual(D.pruneBackups([1, 2, 3].map(i => ({ id: i, time: i, bytes: blank }))), [1]);
});

test('dfu-web-5: "Restart the radio into its updater" sends FW_UPDATE and says the answer in plain words; never during a write', async () => {
  const O = require('../oproto.js');
  assert.equal(D.FW_UPDATE, O.T.FW_UPDATE);
  assert.equal(D.FW_UPDATE_STATE, O.T.FW_UPDATE_STATE);
  const sent = [];
  // the radio's answer goes through the codec both ways, as the link would hand it over
  const radio = f => ({ request: async (type, fields, replies) => {
    sent.push([type, fields, replies]);
    return O.decodePayload(O.T.FW_UPDATE_STATE, O.encodePayload(O.T.FW_UPDATE_STATE, f));
  } });
  let r = await D.askUpdater(radio({ answer: 0, reason: 0 }), false);
  assert.ok(r.ok && /press \u25B6 on the radio/.test(r.words) && /connect to the updater here/.test(r.words), r.words);
  assert.deepEqual(sent, [[O.T.FW_UPDATE, {}, [O.T.FW_UPDATE_STATE]]]);
  r = await D.askUpdater(radio({ answer: 1, reason: 0 }), false);
  assert.ok(!r.ok && /confirm is already up/.test(r.words), r.words);
  for (const [reason, re] of [[1, /transmitting/], [2, /TX request is waiting/], [3, /battery/]]) {
    r = await D.askUpdater(radio({ answer: 2, reason }), false);
    assert.ok(!r.ok && /refused/.test(r.words) && re.test(r.words), r.words);
  }
  assert.equal(sent.length, 5);
  await assert.rejects(D.askUpdater(radio({ answer: 0, reason: 0 }), true), /write is in progress/);
  assert.equal(sent.length, 5);                                            // nothing sent while a write shows
});

test('dfu-web-5: a byte compare that fails says where in a short message, without a diff', () => {
  const a = new Uint8Array(0x20000).fill(0xFF), b = a.slice();
  sameBytes(a, b);
  b[0x1234] = 0x03;
  assert.throws(() => sameBytes(a, b, 'sector 2'), e => e.message === 'sector 2: bytes differ at offset 0x1234 (0xff against 0x03); lengths 131072 and 131072');
  assert.throws(() => sameBytes(a, a.subarray(0, 0x10000)), e => e.message === 'bytes differ at offset 0x10000 (0xff against none); lengths 131072 and 65536');
});

test('review-dfu-2: after an unfinished write, a refused retry or a new backup keeps the flash\'s state, and the restart stays refused', async () => {
  for (const after of ['bad image', 'no mark', 'backup']) {
    const rom = new MockRom({ failWriteAt: 3 }); const dfu = await connect(rom); await dfu.takeBackup();
    await assert.rejects(dfu.write(image(8192)), e => e.phase === 'erased');
    const kept = e => e.phase === 'erased' && !/Nothing on the radio has changed/.test(e.state);
    if (after === 'bad image') await assert.rejects(dfu.write(image(8192, { sp: 0xFFFFFFFF })), e => /refused/.test(e.message) && kept(e));
    else if (after === 'no mark') await assert.rejects(dfu.write(image(8192), null, { started: () => { throw new Error('quota'); } }), e => /nothing was erased/.test(e.message) && kept(e));
    else await dfu.takeBackup();
    await assert.rejects(dfu.restart(), e => /didn't finish/.test(e.message) && e.phase === 'erased', after);
    assert.equal(ops(rom, 'leave').length, 0, after);
  }
});

test('dfu-web-6: after a reconnect with the "write started" mark, restart stays refused until a whole write reads back the same', async () => {
  const rom = new MockRom();
  let dfu = await connect(rom);
  await dfu.takeBackup();
  await dfu.write(image(8192));
  const good = await dfu.takeBackup();
  rom.o.failWriteAt = rom.writes + 3;
  await assert.rejects(dfu.write(image(8192, { sp: 0x24070000 })), e => e.phase === 'erased');
  dfu.markUnfinished();
  assert.equal(dfu.phase, 'erased');                                      // this connection's own state stays
  delete rom.o.failWriteAt;
  const refused = e => /didn't finish/.test(e.message) && e.phase === 'marked' &&
    !/Nothing on the radio has changed/.test(e.state) && /backup file/.test(e.recover);
  for (const keptOne of [false, true]) {
    dfu = await connect(rom);                                              // the reconnect: a new Dfu starts at 'none'
    dfu.markUnfinished();                                                  // the page does this when the mark is set
    await assert.rejects(dfu.restart(), refused, 'reconnect');
    if (keptOne) dfu.useKeptBackup(good); else await dfu.takeBackup();     // no kept one: a new backup, of part-written flash
    await assert.rejects(dfu.restart(), refused, 'after the backup');
    await assert.rejects(dfu.write(image(8192, { sp: 0xFFFFFFFF })), e => /refused/.test(e.message) && e.phase === 'marked');
    await assert.rejects(dfu.restart(), refused, 'after a refused write');
    await assert.rejects(dfu.leave(), /refused/);
    assert.equal(ops(rom, 'leave').length, 0);
  }
  await dfu.write(good);                                                   // a whole write that reads back the same
  await dfu.leave();
  assert.equal(ops(rom, 'leave').length, 1);
});

test('dfu-web-6: a backup read that fails after an unfinished write says the flash is part written, not unchanged', async () => {
  for (const reconnect of [false, true]) {
    const rom = new MockRom({ failWriteAt: 3 });
    let dfu = await connect(rom); await dfu.takeBackup();
    await assert.rejects(dfu.write(image(8192)), e => e.phase === 'erased');
    delete rom.o.failWriteAt;
    if (reconnect) { dfu = await connect(rom); dfu.markUnfinished(); }
    rom.o.shortRead = true;
    await assert.rejects(dfu.takeBackup(), e => /no new backup/.test(e.message) && /part written/.test(e.message) &&
      !/nothing was erased/.test(e.message) && e.phase === (reconnect ? 'marked' : 'erased') &&
      !/Nothing on the radio has changed/.test(e.state) && /backup file/.test(e.recover), 'reconnect ' + reconnect);
    await assert.rejects(dfu.restart(), /didn't finish/);
    assert.equal(ops(rom, 'leave').length, 0);
  }
});

test('review-dfu-2: a second "Restart the radio into its updater" before the first answer sends nothing', async () => {
  const sent = []; let answer;
  const s = { request: type => { sent.push(type); return new Promise(r => { answer = r; }); } };
  const first = D.askUpdater(s, false);
  const second = D.askUpdater(s, false);
  assert.equal(sent.length, 1, 'a second FW_UPDATE went out before the first answer');
  await assert.rejects(second, /waiting for the radio's answer/);
  answer({ answer: 0, reason: 0 });
  assert.ok((await first).ok);
  const third = D.askUpdater(s, false); answer({ answer: 1, reason: 0 }); await third;
  assert.equal(sent.length, 2);                                            // the answer frees it
  let tries = 0;
  const silent = { request: () => { tries++; return Promise.reject(new Error('The radio did not answer FW_UPDATE within 1000 ms.')); } };
  await assert.rejects(D.askUpdater(silent, false), /did not answer/);
  await assert.rejects(D.askUpdater(silent, false), /did not answer/);
  assert.equal(tries, 2);                                                  // so does no answer
});

test('review-dfu-2: sameBytes fails on one differing byte at the start, middle or end, and on any length mismatch', () => {
  const a = new Uint8Array(0x20000);
  for (let i = 0; i < a.length; i++) a[i] = (i * 7 + 3) & 0xFF;
  sameBytes(a, a.slice());
  sameBytes(new Uint8Array(0), new Uint8Array(0));
  for (const at of [0, 0x10000, a.length - 1]) {
    const b = a.slice(); b[at] ^= 0x01;
    for (const [x, y] of [[a, b], [b, a]])
      assert.throws(() => sameBytes(x, y), e => e instanceof assert.AssertionError && e.message.startsWith('bytes differ at offset 0x' + at.toString(16) + ' '), 'offset ' + at);
  }
  const longer = new Uint8Array(a.length + 1); longer.set(a);              // equal up to the end, one byte more
  for (const b of [a.subarray(0, a.length - 1), longer, new Uint8Array(0)])
    for (const [x, y] of [[a, b], [b, a]])
      assert.throws(() => sameBytes(x, y), e => e instanceof assert.AssertionError && / lengths \d+ and \d+$/.test(e.message) && x.length !== y.length, 'length ' + b.length);
});

// --- the guided update (dfu-flow.js): its steps, guards and words, and its work against the mock updater ---
const F = require('../dfu-flow.js');
const base = { usb: true, busy: false, writing: false, store: true, serialOpen: true, linked: true, asked: false, skipRestart: false,
  dfu: null, unfinished: false, fw: { ok: true, label: 'OpenPMR 1.0' }, fwWhy: '', done: false };
const at = o => F.view(Object.assign({}, base, o));
const backedUp = { backup: new Uint8Array(1), phase: 'none' }, connected = { backup: null, phase: 'none' };
const updater = o => Object.assign(new MockRom(o), { vendorId: D.VID, productId: D.PID });
function fakeUsb(devs) {
  return { getDevices: async () => devs.slice(),
    requestDevice: async () => { if (!devs.length) { const e = new Error('none'); e.name = 'NotFoundError'; throw e; } return devs[0]; } };
}
const flowWith = (usb, store, more) => { const c = fakeClock(); return new F.Flow(D, Object.assign({ usb, store, dfuOpts: c }, c, more || {})); };

test('flow: the steps come in order, one main button each', () => {
  assert.deepEqual(F.STEPS, ['restart', 'connect', 'backup', 'write', 'done']);
  assert.equal(at({}).step, 'restart'); assert.equal(at({}).main, 'ask'); assert.equal(at({}).ask.disabled, false);
  assert.equal(at({ asked: true }).step, 'restart', 'the radio is still on its link: not restarted yet');
  assert.equal(at({ asked: true, serialOpen: false, linked: false }).step, 'connect');
  assert.equal(at({ serialOpen: false, skipRestart: true }).step, 'connect');
  assert.equal(at({ serialOpen: false, skipRestart: true }).connect.disabled, false);
  assert.equal(at({ serialOpen: false, dfu: connected }).step, 'backup');
  const w = at({ serialOpen: false, dfu: backedUp });
  assert.equal(w.step, 'write'); assert.equal(w.main, 'write'); assert.equal(w.write.disabled, false); assert.equal(w.number, 4);
  assert.equal(at({ done: true }).step, 'done'); assert.equal(at({ done: true }).main, null);
});

test('layout-11: a file past sector 9 is turned away before the radio restarts into this updater, and before the write', () => {
  const fw = n => ({ fw: { ok: true, label: 'big', img: new Uint8Array(n) } }), nine = D.APP_END - D.APP_BASE;
  assert.equal(at(fw(nine)).ask.disabled, false);
  assert.match(at(fw(nine + 32)).ask.why, /too big for this updater/);
  assert.equal(at(Object.assign({ serialOpen: false, dfu: backedUp }, fw(nine))).write.disabled, false);
  assert.match(at(Object.assign({ serialOpen: false, dfu: backedUp }, fw(nine + 32))).write.why, /too big for this updater/);
});

test('flow: no step before the one it needs; every shut button says why, in plain words', () => {
  const vs = { start: at({}), noLink: at({ serialOpen: false, linked: false }), noControl: at({ linked: false }), asked: at({ asked: true }),
    connect: at({ asked: true, serialOpen: false }), backup: at({ serialOpen: false, dfu: connected }),
    writing: at({ busy: true, writing: true, serialOpen: false, dfu: backedUp }), noUsb: at({ usb: false }),
    noFw: at({ serialOpen: false, dfu: backedUp, fw: null }), badFw: at({ serialOpen: false, dfu: backedUp, fw: null, fwWhy: 'x.bin can\'t be written.' }),
    noStore: at({ store: false, serialOpen: false, dfu: connected }), unfinished: at({ serialOpen: false, dfu: backedUp, unfinished: true }) };
  for (const [n, v] of Object.entries(vs)) for (const k of ['ask', 'skip', 'connect', 'backup', 'write', 'leave']) {
    assert.equal(v[k].disabled, !!v[k].why, k + ' in ' + n + ': shut with a reason, open without one');
    assert.doesNotMatch(v[k].why, /SWD|docs\/|0483|df11|DFU/, k + ' in ' + n + ': no SWD, docs or USB ids in the flow');
  }
  assert.match(vs.start.connect.why, /step 1/); assert.match(vs.start.write.why, /Connect to the updater first/);
  assert.match(vs.noLink.ask.why, /Connect the radio first/); assert.equal(vs.noLink.skip.disabled, false);
  assert.match(vs.noControl.ask.why, /control/); assert.match(vs.asked.ask.why, /notice for 5 seconds/); assert.match(vs.asked.ask.why, /Any key on the radio cancels/);
  assert.match(vs.asked.connect.why, /Waiting for the radio/); assert.equal(vs.connect.connect.disabled, false);
  assert.match(vs.backup.write.why, /Back up the radio first/);
  assert.match(vs.writing.leave.why, /Not while writing/); assert.match(vs.writing.write.why, /Writing/);
  assert.match(vs.noUsb.ask.why, /Chrome or Edge/); assert.match(vs.noFw.write.why, /didn't load/);
  assert.equal(vs.badFw.write.why, 'x.bin can\'t be written.'); assert.match(vs.noStore.backup.why, /storage/);
  assert.equal(vs.unfinished.leave.disabled, true); assert.equal(vs.unfinished.backup.disabled, true);
  assert.equal(vs.unfinished.write.disabled, false, 'writing again is the way out');
  assert.equal(vs.backup.leave.disabled, false, 'leave without writing is open until a write starts');
});

test('flow: the built-in firmware is checked against its manifest, then by dfu.js', async () => {
  const img = image(0x20000 + 3000);
  const m = { name: 'OpenPMR', version: '1.0-beta1', file: 'FW-NEW.bin', size: img.length, sha256: await F.sha256(img) };
  const good = await F.checkBuiltIn(D, m, img);
  assert.ok(good.ok, good.errs.join(' ')); assert.equal(good.label, 'OpenPMR 1.0-beta1'); assert.ok(good.img.length >= img.length);
  const short = await F.checkBuiltIn(D, m, img.subarray(0, 100));
  assert.equal(short.ok, false); assert.match(short.errs[0], /100 bytes, not the/);
  const bent = img.slice(); bent[5000] ^= 1;
  const bad = await F.checkBuiltIn(D, m, bent);
  assert.equal(bad.ok, false); assert.match(bad.errs[0], /damaged/); assert.equal(bad.img, null);
  const noThumb = image(4096, { reset: 0x08020198 });
  const nt = await F.checkBuiltIn(D, Object.assign({}, m, { size: noThumb.length, sha256: await F.sha256(noThumb) }), noThumb);
  assert.equal(nt.ok, false); assert.ok(nt.errs.length > 0, 'dfu.js refuses it');
  for (const mm of [null, {}, Object.assign({}, m, { file: '../x.bin' }), Object.assign({}, m, { sha256: 'ab' }), Object.assign({}, m, { version: '' })])
    assert.equal((await F.checkBuiltIn(D, mm, img)).ok, false, JSON.stringify(mm && mm.file));
  assert.equal(await F.checkBuiltIn(D, m, null).then(r => r.ok), false);
  assert.equal(F.manifestFile({ file: 'sub/FW.bin' }), null); assert.equal(F.manifestFile(m), 'FW-NEW.bin');
});

test('flow: finds a known updater, backs up by itself (kept and saved), writes, checks and restarts', async () => {
  const rom = updater(), before = rom.flash.slice(), store = D.memoryStore(), saved = [];
  const f = flowWith(fakeUsb([{ vendorId: 0x1234, productId: 1 }, rom]), store, { save: r => saved.push(r) });
  await assert.rejects(f.write(image(4096)), /Connect to the updater first/);
  await assert.rejects(f.backup(), /Connect to the updater first/);
  const dev = await f.waitForUpdater(1000);
  assert.equal(dev, rom, 'the updater, not the other device');
  await f.connect(dev);
  await assert.rejects(f.connect(dev), /Already connected/);
  await assert.rejects(f.write(image(4096)), /Back up the radio first/);
  assert.equal(ops(rom, 'erase').length, 0);
  const rec = await f.backup();
  assert.deepEqual(saved, [rec], 'saved to Downloads once, with no click');
  assert.equal((await store.all()).length, 1);
  sameBytes(rec.bytes, before.subarray(0x20000, 0x140000), 'backup');
  const img = image(0x20000 + 3000);
  await f.write(D.checkImage(img).padded);
  sameBytes(rom.flash.subarray(0x20000, 0x20000 + img.length), img, 'written');
  assert.equal(await store.getMark(), null); assert.equal(f.dfu, null); assert.equal(f.written, true);
  assert.deepEqual(rom.bad, []);
});

test('flow: no updater known: the search gives up at its cap; leaving without writing writes nothing', async () => {
  const none = flowWith(fakeUsb([]), D.memoryStore());
  assert.equal(await none.waitForUpdater(2000), null);
  assert.equal(await flowWith(fakeUsb([updater()]), D.memoryStore()).waitForUpdater(2000, () => true), null, 'stopped');
  await assert.rejects(none.pick(), e => e.name === 'NotFoundError');
  const rom = updater(), f = flowWith(fakeUsb([rom]), D.memoryStore());
  await f.connect(await f.pick());
  await f.backup();
  await f.leave();
  assert.equal(f.dfu, null); assert.equal(ops(rom, 'erase').length, 0); assert.equal(ops(rom, 'write').length, 0);
});

test('flow: a write that didn\'t finish: the kept backup stands in, no new backup, no leaving, and writing again clears it', async () => {
  const rom = updater(), store = D.memoryStore();
  const b = image(D.APP_END - D.APP_BASE).fill(0xFF, D.APP_END - D.APP_BASE - 32);   // layout-11: data to the very end reads as cut off
  const id = await store.add(Object.assign({ time: 1, name: 'b.bin', bytes: b, serial: null }, D.backupVerdict(b)));
  await store.setMark({ time: 2, serial: null, backup: id });
  const f = flowWith(fakeUsb([rom]), store);
  const r = await f.connect(await f.findUpdater());
  assert.ok(r.unfinished); assert.equal(r.before.id, id); assert.ok(f.dfu.backup, 'the kept backup stands in');
  await assert.rejects(f.backup(), /didn't finish/);
  await assert.rejects(f.leave(), /didn't finish/);
  await f.write(D.checkImage(image(4096)).padded);
  assert.equal(await store.getMark(), null);
  assert.deepEqual(rom.bad, []);
});
