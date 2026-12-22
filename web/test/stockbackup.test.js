'use strict';
// The stock backup (docs/reports/stock-backup.md): reads a radio on the stock firmware over the stock's CAT, read
// only. A stand-in stock radio answers from the documented frames: the bench's request frames
// (docs/reports/stock-protocol-bench.md), 0x41's 26 bytes (firmware/channel/channel_manager.c), 0x44's
// (docs/reports/cat-hop.md), 0x2E's 30 (docs/reports/bw-cat-trace.md), 0x53, 0x54, 0x66 (docs/reports/cat-fix.md);
// any other command is echoed, as the stock does. No radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const B = require('../stockbackup.js');

// The link's reply wait runs on a fake clock (node:test's mock timers), which moves only when the stand-in radio
// says time has passed: it didn't answer, its answer was dropped, or it answered late. On the real clock a loaded
// host could let the 20 ms wait run out before the stand-in's answer, so a channel was read twice (a merge check,
// 21 Dec 2026, channel 38).
let current = null, clockOn = null;
test.beforeEach(t => { current = t; });
function fakeClock() {
  if (clockOn !== current) { current.mock.timers.enable({ apis: ['setTimeout'] }); clockOn = current; }
  return current.mock.timers;
}

const hexOf = s => Uint8Array.from(s.split(' ').map(x => parseInt(x, 16)));
// The stand-in's own encoder, from the frame layout: A5 x4, LEN = data + 3, CMD, data, CRC high, CRC low.
function enc(cmd, data) {
  const body = [data.length + 3, cmd, ...data], c = B.crc16(body);
  return Uint8Array.from([0xA5, 0xA5, 0xA5, 0xA5, ...body, c >> 8, c & 0xFF]);
}
const be32 = v => [v >>> 24, (v >>> 16) & 0xFF, (v >>> 8) & 0xFF, v & 0xFF];

class FakeStock {
  constructor(o) {
    Object.assign(this, { model: 6, region: 3, mode: 'ok', late: null, got: [], chans: {} }, o || {});
    this.clock = fakeClock();
    this.params = Array.from({ length: 30 }, (_, i) => i + 1);
    this.chans[0] = { rx: 145500000, tx: 145500000, m: [5, 5], t: [0, 12], name: 'CALL 2M' };
    this.chans[3] = { rx: 446006250, tx: 446006250, m: [5, 5], t: [7, 7], name: 'PMR1' };
    this.chans[7] = { rx: 7074000, tx: 7074000, m: [1, 1], t: [0, 0], name: 'FT8 40', dmr: [3021234, 91] };
    this.frames = new B.Frames();
  }
  attach(link) { this.link = link; return this; }
  reply(cmd, d) {
    const n = (d[0] << 8) | d[1];
    if (cmd === 0x53) return [this.model];
    if (cmd === 0x66) return [this.model, ...be32(0x01020304)];
    if (cmd === 0x54) return d[0] ? null : [0, this.region];
    if (cmd === 0x2E) return this.params;
    if (cmd === 0x41) {
      const c = this.chans[n] || { rx: 0, tx: 0, m: [0, 0], t: [0, 0], name: '' };
      const nm = Array.from({ length: 12 }, (_, i) => c.name.charCodeAt(i) || 0);
      return [d[0], d[1], ...c.m, ...be32(c.rx), ...be32(c.tx), ...c.t, ...nm];
    }
    if (cmd === 0x44) {
      const id = (this.chans[n] && this.chans[n].dmr) || [0, 0];
      return [d[0], d[1], 1, 2, 3, 4, ...be32(id[0]), ...be32(id[1]), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    }
    return null;
  }
  write(bytes) {
    for (const f of this.frames.push(bytes)) {
      this.got.push(f);
      if (this.mode === 'silent') { setImmediate(() => this.clock.tick(this.link.timeout)); continue; }   // no answer: the wait runs out
      let out = this.reply(f.cmd, f.data);
      out = out ? enc(f.cmd, out) : enc(f.cmd, Array.from(f.data));         // no handler: echo
      if (this.mode === 'short' && f.cmd === 0x41) out = enc(0x41, Array.from(f.data));
      if (this.mode === 'badcrc' || (this.mode === 'badonce' && !this.spoilt)) { out[out.length - 1] ^= 0xFF; this.spoilt = true; }
      const link = this.link, parts = [out.slice(0, 5), out.slice(5)];   // in two packets, to test reassembly
      const late = this.mode === 'late' && f.cmd === 0x41 && ((f.data[0] << 8) | f.data[1]) === this.late && !this.spoilt;
      if (late) this.spoilt = true;
      setImmediate(() => {
        if (late) this.clock.tick(link.timeout);                         // the wait runs out before this answer
        link.feed(parts[0]); link.feed(parts[1]);
        if (link.waiting && link.waiting.cmd === f.cmd) this.clock.tick(link.timeout);   // not taken (bad checksum)
      });
    }
    return Promise.resolve();
  }
}
function linked(o, lo) {
  const radio = new FakeStock(o);
  const link = new B.StockLink(b => radio.write(b), Object.assign({ timeout: 20, tries: 2 }, lo));
  radio.attach(link);
  return { radio, link };
}
// Every frame the page sent was one of the five reads, with its own data: none for 0x53 and 0x2E, d0 0 for 0x54
// (the query), a channel 0-999 for 0x41 and 0x44.
function onlyReads(radio) {
  assert.ok(radio.got.length > 0);
  for (const f of radio.got) {
    const d = Array.from(f.data);
    if (f.cmd === 0x53 || f.cmd === 0x2E) assert.deepEqual(d, []);
    else if (f.cmd === 0x54) assert.deepEqual(d, [0]);
    else if (f.cmd === 0x41 || f.cmd === 0x44) assert.ok(d.length === 2 && ((d[0] << 8) | d[1]) < 1000);
    else assert.fail('sent 0x' + f.cmd.toString(16));
  }
}

test('the CRC and the requests match the frames the bench sent a stock radio', () => {
  assert.equal(B.crc16(hexOf('03 0B')), 0xF937);
  assert.equal(B.crc16(hexOf('03 27')), 0x1CD9);
  assert.equal(B.crc16(hexOf('04 07 00')), 0x89CB);
  assert.deepEqual(B.request(0x41, 0), hexOf('A5 A5 A5 A5 05 41 00 00 12 18'));
  assert.deepEqual(Array.from(B.request(0x54)), Array.from(enc(0x54, [0])));
  assert.deepEqual(Array.from(B.request(0x44, 999)), Array.from(enc(0x44, [0x03, 0xE7])));
});

test('only reads can be built: writes, sets and the model set are refused before anything is sent', () => {
  for (let cmd = 0; cmd < 256; cmd++)
    if (![0x2E, 0x41, 0x44, 0x53, 0x54].includes(cmd)) assert.throws(() => B.request(cmd, 0), /not a read/);
  assert.throws(() => B.request(0x41, 1000), /No channel/);
  assert.throws(() => B.request(0x41), /No channel/);
  assert.deepEqual(Object.keys(B.READS).map(Number).sort((a, b) => a - b), [0x2E, 0x41, 0x44, 0x53, 0x54]);
});

test('no page script can turn a read into a set: the table, its entries, their data and the module are frozen', () => {
  assert.ok(Object.isFrozen(B.READS) && Object.isFrozen(B) && Object.isFrozen(B.USB_ID));
  for (const r of Object.values(B.READS)) assert.ok(Object.isFrozen(r) && Object.isFrozen(r.data));
  assert.throws(() => { B.READS[0x54].data[0] = 1; }, TypeError);
  assert.throws(() => { B.READS[0x54].data = [1, 4]; }, TypeError);
  assert.throws(() => { B.READS[0x40] = B.READS[0x41]; }, TypeError);
  assert.throws(() => { B.request = () => Uint8Array.of(0); }, TypeError);
  assert.deepEqual(Array.from(B.request(0x54)), Array.from(enc(0x54, [0])));
  const a = B.request(0x53); a[5] = 0x67;
  assert.deepEqual(Array.from(B.request(0x53)), Array.from(enc(0x53, [])), 'each request is a fresh copy');
  assert.deepEqual(B.USB_ID, { usbVendorId: 0x5680, usbProductId: 0x5740 });
});

test('the frame scanner takes split frames and extra A5, and drops bad checksums and spectrum headers', () => {
  const f = new B.Frames(), a = enc(0x53, [6]), b = enc(0x2E, Array(30).fill(0xA5));
  assert.deepEqual(f.push(a.slice(0, 3)), []);
  assert.equal(f.push(a.slice(3))[0].data[0], 6);
  const spoilt = enc(0x53, [6]); spoilt[7] ^= 1;
  const got = f.push(Uint8Array.from([0x00, 0xA5, ...spoilt, 0xA5, 0xA5, 0xA5, 0xA5, 0x00, 0x39, 1, 2, 0xA5, ...b]));
  assert.equal(got.length, 1);
  assert.equal(got[0].cmd, 0x2E);
  assert.equal(got[0].data.length, 30);
  assert.equal(f.bad, 2);
});

test('a backup reads the model, region, settings and every channel, and the file opens and checks', async () => {
  const { radio, link } = linked();
  let seen = 0;
  const doc = await B.backup(link, { count: 8, stockVersion: 'V3.7.2', now: () => new Date('2026-12-19T12:00:00Z'), progress: n => { seen = n; } });
  assert.equal(seen, 8);
  assert.deepEqual(doc.model, { id: 6, name: 'PMR-171' });
  assert.equal(doc.stock_version, 'V3.7.2');
  assert.equal(doc.time, '2026-12-19T12:00:00.000Z');
  assert.deepEqual(doc.region, { value: 3, name: 'ITU_R3' });
  assert.ok(!('counter_0x66' in doc), 'the 0x66 value (likely the chip\'s serial) is neither read nor kept');
  assert.equal(doc.settings.volume, 1);
  assert.equal(doc.settings.cw_0x33, 30);
  assert.equal(Object.keys(doc.settings).length, 30);
  assert.equal(doc.channels.length, 8);
  assert.deepEqual(doc.channels.filter(B.inUse).map(c => c.n), [0, 3, 7]);
  const c0 = doc.channels[0], c7 = doc.channels[7];
  assert.equal(c0.rx_hz, 145500000);
  assert.equal(c0.name, 'CALL 2M');
  assert.deepEqual([c0.tone_d12, c0.tone_d13], [0, 12]);
  assert.equal(c7.dmr_id_50, 3021234);
  assert.equal(c7.dmr_id_54, 91);
  assert.equal(B.fromHex(c7.raw41).length, 24);
  assert.equal(B.fromHex(c7.raw44).length, 24);
  onlyReads(radio);
  const text = B.toText(doc), back = B.openBackup(text);
  assert.deepEqual(back, doc);
  const lines = B.summary(back);
  assert.match(lines[0], /PMR-171, stock firmware V3.7.2/);
  assert.ok(lines.some(l => /with a frequency: 3/.test(l)));
  assert.ok(lines.some(l => /7\.07400 MHz {2}FT8 40/.test(l)));
});

test('by default it reads all 1000 channels, 0 to 999, each once when the radio answers', async () => {
  const { radio, link } = linked();
  const doc = await B.backup(link);
  assert.equal(doc.channels.length, 1000);
  const ns = radio.got.filter(f => f.cmd === 0x41).map(f => (f.data[0] << 8) | f.data[1]);
  assert.deepEqual(ns, Array.from({ length: 1000 }, (_, i) => i));
  onlyReads(radio);
});

test('an answer that comes after the wait: that channel is asked again, once, and the late answer is dropped', async () => {
  const { radio, link } = linked({ mode: 'late', late: 38 });
  const doc = await B.backup(link, { count: 40 });
  assert.equal(doc.channels.length, 40);
  const ns = radio.got.filter(f => f.cmd === 0x41).map(f => (f.data[0] << 8) | f.data[1]);
  assert.deepEqual(ns, [...Array.from({ length: 39 }, (_, i) => i), 38, 39]);
  onlyReads(radio);
});

test('a radio that doesn\'t answer: it stops at the first read and says so', async () => {
  const { radio, link } = linked({ mode: 'silent' });
  await assert.rejects(B.backup(link), e => e.code === 'silent' && /didn't answer/.test(e.message));
  assert.deepEqual(radio.got.map(f => f.cmd), [0x53, 0x53]);
});

test('replies with bad checksums: it says so; one bad reply is read again', async () => {
  const bad = linked({ mode: 'badcrc' });
  await assert.rejects(B.backup(bad.link), e => e.code === 'bad' && /2 bad checksums/.test(e.message));
  const once = linked({ mode: 'badonce' });
  const doc = await B.backup(once.link, { count: 2 });
  assert.equal(doc.model.name, 'PMR-171');
  assert.deepEqual(once.radio.got.slice(0, 2).map(f => f.cmd), [0x53, 0x53]);
});

test('a short reply (an echo where a channel should be) stops it with the sizes', async () => {
  const { radio, link } = linked({ mode: 'short' });
  await assert.rejects(B.backup(link), e => e.code === 'short' && /0x41 \(channel\) with 2 data bytes, not 26/.test(e.message));
  onlyReads(radio);
});

test('a model that isn\'t a PMR-171 stops before any channel is read, and names the model', async () => {
  const { radio, link } = linked({ model: 3 });
  await assert.rejects(B.backup(link), e => e.code === 'model' && /TBR-119, not a PMR-171/.test(e.message));
  assert.deepEqual(radio.got.map(f => f.cmd), [0x53]);
  const odd = linked({ model: 9 });
  await assert.rejects(B.backup(odd.link), /model number 9/);
});

test('a saved file that was changed, cut short or isn\'t a backup is refused in plain words', async () => {
  const { link } = linked();
  const text = B.toText(await B.backup(link, { count: 4 }));
  assert.throws(() => B.openBackup(text.replace('145500000', '145600000')), /checksum does not match/);
  assert.throws(() => B.openBackup(text.slice(0, text.length - 40)), /not JSON/);
  assert.throws(() => B.openBackup('{"format":"pmr171-channels","channels":[]}'), /not a stock backup/);
  assert.throws(() => B.openBackup(text.replace('"version": 1', '"version": 2')), /format 2/);
});

function fakePort(radio, log, signals) {
  const queue = [];
  let wake = null;
  const push = r => { if (wake) { const w = wake; wake = null; w(r); } else queue.push(r); };
  const port = {
    async open(o) { log.push('open ' + o.baudRate); },
    async setSignals(o) { if (signals) signals(); log.push('lines ' + o.dataTerminalReady + ' ' + o.requestToSend); },
    async close() { log.push('close'); },
    writable: { getWriter: () => ({ write: b => { log.push('write'); return radio.write(b); }, releaseLock: () => log.push('writer free') }) },
    readable: { getReader: () => ({
      read: () => queue.length ? Promise.resolve(queue.shift()) : new Promise(r => { wake = r; }),
      cancel: async () => { push({ done: true }); },
      releaseLock: () => log.push('reader free') }) },
  };
  return { port, push };
}

test('Web Serial: DTR and RTS go low twice before the first byte (one call left RTS high on Windows), and again before the port closes', async () => {
  const radio = new FakeStock(), log = [];
  const { port, push } = fakePort(radio, log);
  const conn = await B.connectSerial(port, { timeout: 20, tries: 2 });
  radio.attach({ feed: b => push({ value: b, done: false }) });
  assert.equal((await conn.link.read(0x53))[0], 6);
  await conn.close();
  assert.deepEqual(log, ['open 115200', 'lines false false', 'lines false false', 'write', 'lines false false', 'reader free', 'writer free', 'close']);
});

test('Web Serial: when the lines can\'t be set low, the port closes and nothing is written', async () => {
  const radio = new FakeStock(), log = [];
  const { port } = fakePort(radio, log, () => { throw new Error('NetworkError'); });
  await assert.rejects(B.connectSerial(port), e => e.code === 'lines' && /sent nothing/.test(e.message));
  assert.deepEqual(log, ['open 115200', 'close']);
  assert.equal(radio.got.length, 0);
});

// The page section (stockbackup-ui.js) in a stand-in page: just the elements, events and APIs it uses.
const vm = require('node:vm');
const fs = require('node:fs');
const path = require('node:path');
function page(port) {
  const el = {}, saved = [], asked = [];
  const make = () => ({ checked: false, disabled: false, hidden: true, value: '', textContent: '', files: [], on: {},
    addEventListener(t, f) { this.on[t] = f; }, click() { return this.on.click && this.on.click(); } });
  for (const id of ['sb-start', 'sb-txoff', 'sb-progress', 'sb-say', 'sb-holds', 'sb-version', 'sb-open', 'sb-file']) el[id] = make();
  const ctx = {
    document: { getElementById: id => el[id], createElement: () => ({ click() { saved.push(this.download); } }) },
    navigator: { serial: { requestPort: async o => { asked.push(o); return port; } } },
    URL: { createObjectURL: () => 'blob:x', revokeObjectURL() {} }, Blob: class {}, setTimeout, clearTimeout,
  };
  ctx.window = ctx; ctx.StockBackup = B;
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '..', 'stockbackup-ui.js'), 'utf8'), ctx);
  return { el, saved, asked };
}

test('page: the TX-EN box must be ticked, the picker asks only for the radio, and the box clears after each read', async () => {
  const radio = new FakeStock(), log = [];
  const { port, push } = fakePort(radio, log);
  radio.attach({ feed: b => push({ value: b, done: false }) });
  const p = page(port);
  await p.el['sb-start'].click();
  assert.equal(p.asked.length, 0, 'no port asked for without the tick');
  assert.match(p.el['sb-say'].textContent, /TX-EN off/);
  p.el['sb-txoff'].checked = true;
  await p.el['sb-start'].click();
  assert.equal(JSON.stringify(p.asked), JSON.stringify([{ filters: [{ usbVendorId: 0x5680, usbProductId: 0x5740 }] }]));   // objects from the page's own realm
  assert.equal(p.saved.length, 1);
  assert.match(p.el['sb-say'].textContent, /^Saved 1000 channels/);
  assert.equal(p.el['sb-txoff'].checked, false, 'ticked again for the next read');
  await p.el['sb-start'].click();
  assert.equal(p.asked.length, 1);
});

test('page: when the lines can\'t be set, it shows that error\'s own words, and the box clears', async () => {
  const radio = new FakeStock(), log = [];
  const { port } = fakePort(radio, log, () => { throw new Error('NetworkError'); });
  const p = page(port);
  p.el['sb-txoff'].checked = true;
  await p.el['sb-start'].click();
  assert.match(p.el['sb-say'].textContent, /^The page couldn't set the port's RTS and DTR lines low/);
  assert.doesNotMatch(p.el['sb-say'].textContent, /didn't open|disconnect/);
  assert.equal(p.el['sb-txoff'].checked, false);
  assert.equal(radio.got.length, 0);
});
