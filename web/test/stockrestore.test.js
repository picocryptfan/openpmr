'use strict';
// Putting a stock backup back (docs/reports/stock-restore.md): a stand-in stock radio answers the reads as in
// stockbackup.test.js and takes the three writes as documented: 0x40 sets the number, modes, frequencies, tones and
// name from d2-d25 (firmware/channel/channel_manager.c, chan_write_wire); 0x43 sets the DMR fields of channel d1,
// truncated to a byte (docs/reports/cat-unknown.md); 0x54 with d0 1 sets the region (the page never sends it). Each
// is echoed. Built on the same layout as the page, so it can't prove the stock's (docs/reports/stock-restore.md). No radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const B = require('../stockbackup.js');
const R = require('../stockrestore.js');
const { crc32 } = require('../channels.js');

let current = null, clockOn = null;
test.beforeEach(t => { current = t; });
function fakeClock() {
  if (clockOn !== current) { current.mock.timers.enable({ apis: ['setTimeout'] }); clockOn = current; }
  return current.mock.timers;
}
function enc(cmd, data) {
  const body = [data.length + 3, cmd, ...data], c = B.crc16(body);
  return Uint8Array.from([0xA5, 0xA5, 0xA5, 0xA5, ...body, c >> 8, c & 0xFF]);
}
const be32 = v => [v >>> 24, (v >>> 16) & 0xFF, (v >>> 8) & 0xFF, v & 0xFF];
const rec41 = (rx, tx, m, t, name) => [...m, ...be32(rx), ...be32(tx), ...t, ...Array.from({ length: 12 }, (_, i) => name.charCodeAt(i) || 0)];
const rec44 = id => [1, 2, 3, 4, ...be32(id), ...be32(0), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];

class FakeStock {
  constructor(o) {
    Object.assign(this, { model: 6, region: 2, silentOn: null, spoil: null, got: [] }, o || {});
    this.clock = fakeClock();
    this.params = Array.from({ length: 30 }, (_, i) => i + 1);
    this.c41 = {}; this.c44 = {};
    this.c41[0] = rec41(145500000, 145500000, [5, 5], [0, 12], 'CALL 2M');
    this.c41[3] = rec41(446006250, 446006250, [5, 5], [7, 7], 'PMR1');
    this.c41[7] = rec41(438500000, 431100000, [9, 9], [0, 0], 'DMR RPT'); this.c44[7] = rec44(3021234);
    this.frames = new B.Frames();
  }
  attach(link) { this.link = link; return this; }
  reply(cmd, d) {
    const n = (d[0] << 8) | d[1];
    if (cmd === 0x53) return [this.model];
    if (cmd === 0x54) { if (d[0]) this.region = d[1]; return [d[0] ? 1 : 0, this.region]; }
    if (cmd === 0x2E) return this.params;
    if (cmd === 0x41) return [d[0], d[1], ...(this.c41[n] || rec41(0, 0, [0, 0], [0, 0], ''))];
    if (cmd === 0x44) return [d[0], d[1], ...(this.c44[n] || rec44(0))];
    if (cmd === 0x40) {
      const r = Array.from(d.slice(2, 26));
      if (this.spoil === n) r[12] ^= 0x20;                       // the radio keeps a different name
      this.c41[n] = r; return Array.from(d);
    }
    if (cmd === 0x43) { this.c44[d[1]] = Array.from(d.slice(2, 26)); return Array.from(d); }
    return Array.from(d);                                           // anything else: echoed, as the stock does
  }
  write(bytes) {
    for (const f of this.frames.push(bytes)) {
      this.got.push(f);
      if (this.silentOn === f.cmd) { setImmediate(() => this.clock.tick(this.link.timeout)); continue; }
      const data = this.reply(f.cmd, f.data);
      if (this.badEcho === f.cmd) data[1] ^= 1;                    // an echo naming another channel
      const out = enc(f.cmd, data), link = this.link;
      setImmediate(() => link.feed(out));
    }
    return Promise.resolve();
  }
}
function linked(o) {
  const radio = new FakeStock(o);
  const link = new B.StockLink(b => radio.write(b), { timeout: 20, tries: 2 });
  radio.attach(link);
  return { radio, link };
}
const now = () => new Date('2026-12-22T12:00:00Z');
// A backup of a stand-in radio with `count` channels, changed by `edit(radio)` before it is read.
async function fileFrom(count, edit) {
  const { radio, link } = linked();
  if (edit) edit(radio);
  return B.openBackup(B.toText(await B.backup(link, { count, now })));
}
const writes = radio => radio.got.filter(f => f.cmd === 0x40 || f.cmd === 0x43 || (f.cmd === 0x54 && f.data[0]));
const chanOf = f => f.cmd === 0x43 ? f.data[1] : (f.data[0] << 8) | f.data[1];
// Every frame sent is one of the reads or the three writes: never calibration, the factory flag, the model, TX,
// a setting or anything else.
function onlyListed(radio) {
  for (const f of radio.got) {
    const d = Array.from(f.data);
    if (f.cmd === 0x53 || f.cmd === 0x2E) assert.deepEqual(d, []);
    else if (f.cmd === 0x54) assert.deepEqual(d, [0], 'the region is only read');
    else if (f.cmd === 0x41 || f.cmd === 0x44) assert.ok(d.length === 2 && chanOf(f) < 1000);
    else if (f.cmd === 0x40) assert.ok(d.length === 33 && chanOf(f) < 1000);
    else if (f.cmd === 0x43) assert.ok(d.length === 26 && d[0] === 0 && d[1] <= 255);
    else assert.fail('sent 0x' + f.cmd.toString(16));
  }
}

test('a radio reporting another model is refused before anything is read or written', async () => {
  const file = await fileFrom(8);
  const { radio, link } = linked({ model: 3 });
  let saved = 0;
  await assert.rejects(R.restore(link, file, { saveBefore: async () => { saved++; } }), e => e.code === 'model' && /TBR-119.*PMR-171.*Nothing was written/.test(e.message));
  assert.equal(saved, 0);
  assert.deepEqual(radio.got.map(f => f.cmd), [0x53]);
});

test('the "before" file is read and saved before the first write; a failed save writes nothing', async () => {
  const file = await fileFrom(8, r => { r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8'); });
  const a = linked();
  let atSave = null;
  const out = await R.restore(a.link, file, { now, saveBefore: async doc => { atSave = { doc, sent: writes(a.radio).length }; } });
  assert.equal(atSave.sent, 0, 'nothing written before the save finished');
  assert.equal(atSave.doc.channels[3].name, 'PMR1', 'the before file holds the radio as it was');
  assert.equal(B.openBackup(B.toText(atSave.doc)).checksum, atSave.doc.checksum);
  assert.equal(out.before, atSave.doc);
  assert.match(atSave.doc.note, /^Partial: channels 0-7 only.*stock version is not known/, 'labelled partial');
  assert.equal(atSave.doc.stock_version, null, 'not the backup\'s typed version');
  const b = linked();
  await assert.rejects(R.restore(b.link, file, { saveBefore: async () => { throw new Error('disk full'); } }), /disk full/);
  assert.equal(writes(b.radio).length, 0);
  await assert.rejects(R.restore(linked().link, file, {}), /save a backup of the radio first/);
});

test('only what differs is written, each channel read back; the radio then matches the backup', async () => {
  const file = await fileFrom(8, r => {
    r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8');
    r.c44[7] = rec44(3021299);
    r.region = 4; r.params[0] = 9;
  });
  const { radio, link } = linked();
  const steps = [];
  const out = await R.restore(link, file, { now, saveBefore: async () => {}, progress: p => steps.push(p.step) });
  assert.deepEqual(writes(radio).map(f => [f.cmd, chanOf(f)]), [[0x40, 3], [0x43, 7]], 'no region write');
  assert.deepEqual(out.channels, [3, 7]);
  assert.deepEqual(out.region, { name: 'AIR', same: false });
  assert.deepEqual(out.settingsLeft, ['volume'], 'a setting that differs is listed, not written');
  assert.ok(steps.includes('before') && steps.includes('write') && !steps.includes('region'));
  const after = await B.backup(link, { count: 8, now });
  assert.deepEqual(after.channels, file.channels);
  assert.equal(after.region.value, 2, 'the region is left as it was');
  onlyListed(radio);
  const sum = R.summary(out);
  assert.ok(sum.some(l => /settings that differ, not written.*volume/i.test(l)));
  assert.ok(sum.includes('Region: not written. The backup\'s is AIR; set it on the radio by hand if you want it.'));
  assert.ok(sum.includes(R.KIND) && /can't tell a stock radio from one on OpenPMR/.test(R.KIND));
  const again = linked();
  again.radio.c41 = radio.c41; again.radio.c44 = radio.c44; again.radio.region = 4;
  const none = await R.restore(again.link, file, { now, saveBefore: async () => {} });
  assert.equal(writes(again.radio).length, 0, 'a second run finds nothing to write');
  assert.deepEqual(none.channels, []);
});

test('a read-back that differs stops the job there, with its reason; later channels are not written', async () => {
  const file = await fileFrom(8, r => {
    r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8');
    r.c41[5] = rec41(14074000, 14074000, [1, 1], [0, 0], 'FT8 20');
    r.region = 4;
  });
  const { radio, link } = linked({ spoil: 3 });
  await assert.rejects(R.restore(link, file, { now, saveBefore: async () => {} }), e => {
    assert.equal(e.code, 'mismatch');
    assert.match(e.message, /^Channel 3 read back with its name not as written\. Stopped at channel 3, which was written before the stop: .*Channels written and read back before it: 0\..*change and save nothing on the radio\. The before file \(partial\) holds channels 0-7/);
    assert.deepEqual(e.done, []); assert.ok(e.before);
    return true;
  });
  assert.deepEqual(writes(radio).map(chanOf), [3]);
  const s = linked({ silentOn: 0x40 });
  await assert.rejects(R.restore(s.link, file, { now, saveBefore: async () => {} }), e => e.code === 'silent' && /didn't answer 0x40.*channel 3.*sent before the stop and may have been written/.test(e.message));
});

test('an echo that is not the request stops the job: more than its command byte is checked', async () => {
  const file = await fileFrom(8, r => { r.c41[2] = rec41(145600000, 145000000, [5, 5], [3, 4], 'RPT'); r.c41[5] = rec41(14074000, 14074000, [1, 1], [0, 0], 'FT8'); });
  const { radio, link } = linked({ badEcho: 0x40 });
  await assert.rejects(R.restore(link, file, { now, saveBefore: async () => {} }), e => {
    assert.equal(e.code, 'echo');
    assert.match(e.message, /answer to 0x40 \(channel\) for channel 2 was not the echo of what was sent \(it names channel 3\)\. Stopped at channel 2/);
    return true;
  });
  assert.deepEqual(writes(radio).map(chanOf), [2], 'no retry and no later channel');
});

test('a slot empty in the backup is never written, only listed as skipped', async () => {
  const file = await fileFrom(8, r => { r.c41[3] = rec41(0, 0, [0, 0], [0, 0], ''); r.c41[5] = rec41(14074000, 14074000, [1, 1], [0, 0], 'FT8'); r.c44[6] = rec44(99); });
  const { radio, link } = linked();
  const out = await R.restore(link, file, { now, saveBefore: async () => {} });
  assert.deepEqual(writes(radio).map(chanOf), [5], 'channel 3 (used on the radio) and 6 (DMR fields only) left alone');
  assert.deepEqual(out.skipped, [3, 6]);
  assert.deepEqual(radio.c41[3], rec41(446006250, 446006250, [5, 5], [7, 7], 'PMR1'), 'the radio keeps its channel 3');
  assert.ok(R.summary(out).some(l => /^Skipped, empty in the backup but not on the radio .*: 3, 6$/.test(l)));
  onlyListed(radio);
});

test('0x43 never goes above channel 255: those DMR fields are left as they are and listed', async () => {
  const file = await fileFrom(301, r => { r.c41[255] = rec41(145000000, 145000000, [9, 9], [0, 0], 'DMR 255'); r.c44[255] = rec44(1234567); r.c44[300] = rec44(7654321); r.c41[300] = rec41(439000000, 439000000, [9, 9], [0, 0], 'HIGH'); });
  const { radio, link } = linked();
  const out = await R.restore(link, file, { now, saveBefore: async () => {} });
  const w = writes(radio).map(f => [f.cmd, chanOf(f)]);
  assert.deepEqual(w, [[0x40, 255], [0x43, 255], [0x40, 300]]);
  assert.ok(!radio.got.some(f => f.cmd === 0x43 && f.data[1] === (300 & 0xFF)), 'channel 44 not overwritten by a truncated number');
  assert.deepEqual(out.dmrLeft, [300]);
  assert.deepEqual(out.channels, [255, 300]);
  assert.ok(R.summary(out).some(l => /above 255.*300/.test(l)));
  assert.throws(() => R.request(0x43, 256, '00'.repeat(24)), /above 255/);
  onlyListed(radio);
});

test('no write is a multiple of 5 bytes long: the stock tells FT-817 commands by the length of a burst', () => {
  for (const cmd of Object.keys(R.WRITES).map(Number)) assert.notEqual(R.request(cmd, 1, '00'.repeat(24)).length % 5, 0, '0x' + cmd.toString(16));
});

// A file with one field changed and its checksum worked out again, as anyone can.
const resum = doc => { const { checksum, ...body } = doc; return Object.assign(body, { checksum: crc32(JSON.stringify(body)) }); };
test('a backup whose shown fields are not what its bytes hold is refused when it is opened, and by the write itself', async () => {
  const good = await fileFrom(8);
  assert.equal(B.openBackup(B.toText(resum(good))).channels.length, 8, 'the same file with its checksum made again opens');
  for (const [k, v] of [['rx_hz', 146520000], ['tx_hz', 146520000], ['name', 'HOME'], ['rx_mode', 1], ['tx_mode', 1], ['tone_d12', 3], ['tone_d13', 3], ['dmr_id_50', 7]]) {
    const doc = JSON.parse(B.toText(good));
    doc.channels[3][k] = v;
    assert.throws(() => B.openBackup(B.toText(resum(doc))), /channel 3 .*doesn't match/, k);
    const { radio, link } = linked();
    await assert.rejects(R.restore(link, resum(doc), { now, saveBefore: async () => {} }), /channel 3 .*doesn't match/, k);
    assert.equal(radio.got.length, 0, k + ': nothing sent');
  }
  for (const raw of ['zz'.repeat(24), '00'.repeat(23), undefined]) {
    const doc = JSON.parse(B.toText(good));
    doc.channels[3].raw41 = raw;
    assert.throws(() => B.openBackup(B.toText(resum(doc))), /channel 3 /);
  }
});

test('a channel with a mode, tone or frequency out of range is refused before anything is sent', async () => {
  const F = 146520000, bad = [
    ['mode', rec41(F, F, [10, 6], [0, 0], 'X')], ['mode', rec41(F, F, [6, 255], [0, 0], 'X')],
    ['tone', rec41(F, F, [6, 6], [56, 0], 'X')], ['tone', rec41(F, F, [6, 6], [0, 255], 'X')],
    ['frequency', rec41(99999, F, [6, 6], [0, 0], 'X')], ['frequency', rec41(F, 2000000001, [6, 6], [0, 0], 'X')], ['frequency', rec41(F, 0, [6, 6], [0, 0], 'X')]];
  for (const [what, rec] of bad) {
    const file = await fileFrom(8, r => { r.c41[4] = rec; }), { radio, link } = linked();
    await assert.rejects(R.restore(link, file, { now, saveBefore: async () => {} }), new RegExp('channel 4 .*' + what), what);
    assert.equal(radio.got.length, 0, 'nothing sent');
  }
  const { radio, link } = linked();                       // the ends of each range go through
  const ends = await fileFrom(8, r => { r.c41[4] = rec41(100000, 2000000000, [0, 9], [55, 0], 'ENDS'); });
  assert.deepEqual((await R.restore(link, ends, { now, saveBefore: async () => {} })).channels, [4]);
  const odd = await fileFrom(8, r => { r.c41[5] = rec41(0xFFFFFFFF, 0xFFFFFFFF, [255, 255], [255, 255], ''); });
  assert.deepEqual((await R.restore(linked().link, odd, { now, saveBefore: async () => {} })).skipped, [5], 'an empty slot is never written, whatever it holds');
});

test('page: a backup with a channel out of range is refused when it is opened', async () => {
  const { radio, p } = await opened(r => { r.c41[4] = rec41(146520000, 146520000, [6, 6], [200, 0], 'X'); });
  assert.match(p.el['sr-say'].textContent, /channel 4 .*tone/);
  assert.equal(p.el['sr-start'].disabled, true);
  assert.equal(radio.got.length, 0);
});

test('no calibration, model, factory, TX or setting frame can be built', () => {
  for (const cmd of [0x0C, 0x1D, 0x2F, 0x33, 0x42, 0x45, 0x49, 0x50, 0x51, 0x52, 0x54, 0x55, 0x59, 0x60, 0x64, 0x65, 0x67])
    assert.throws(() => R.request(cmd, 1, '00'.repeat(24)), /not on this page's list of writes/);
  assert.deepEqual(Object.keys(R.WRITES).map(Number).sort((a, b) => a - b), [0x40, 0x43], 'channels only: no region');
  assert.deepEqual(Object.keys(R.SETTERS), []);
  assert.throws(() => R.request(0x40, 1000, '00'.repeat(24)), /No channel/);
  assert.throws(() => R.request(0x40, 1, '00'.repeat(20)));
  assert.ok(Object.isFrozen(R.WRITES) && Object.isFrozen(R));
});

// The page section (stockrestore-ui.js) in a stand-in page: just the elements, events and APIs it uses, and a port
// fed by the stand-in radio.
const vm = require('node:vm');
const fs = require('node:fs');
const path = require('node:path');
function fakePort(radio) {
  const q = [], wait = [];
  const push = v => { const w = wait.shift(); if (w) w(v); else q.push(v); };
  radio.attach({ feed: b => push({ value: b, done: false }), timeout: 500 });
  return {
    open: async () => {}, setSignals: async () => {}, close: async () => {},
    writable: { getWriter: () => ({ write: b => radio.write(b), releaseLock() {} }) },
    readable: { getReader: () => ({ read: () => (q.length ? Promise.resolve(q.shift()) : new Promise(r => wait.push(r))),
      cancel: async () => push({ done: true }), releaseLock() {} }) },
  };
}
function page(port, o) {
  o = Object.assign({ search: '?stock-restore' }, o);
  const el = {}, saved = [], asked = [];
  const make = () => ({ checked: false, disabled: false, hidden: true, value: '', textContent: '', title: '', files: [], on: {},
    addEventListener(t, f) { this.on[t] = f; }, click() { return this.on.click && this.on.click(); } });
  for (const id of ['sb-txoff', 'sr-section', 'sr-open', 'sr-file', 'sr-start', 'sr-save', 'sr-write', 'sr-cancel', 'sr-goon', 'sr-goon-row',
    'sr-progress', 'sr-say', 'sr-done']) el[id] = make();
  const ctx = {
    document: { getElementById: id => el[id], createElement: () => ({ click() { saved.push(this.download); } }) },
    navigator: { serial: { requestPort: async o => { asked.push(o); return port; } } },
    URL: { createObjectURL: () => 'blob:x', revokeObjectURL() {} }, Blob: class {}, setTimeout, clearTimeout,
    location: { search: o.search },
  };
  if (o.picker) ctx.showSaveFilePicker = o.picker;
  ctx.window = ctx; ctx.StockBackup = B; ctx.StockRestore = R;
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '..', 'stockrestore-ui.js'), 'utf8'), ctx);
  return { el, saved, asked };
}
async function until(f, what) {
  for (let k = 0; k < 20000; k++) { if (f()) return; await new Promise(r => setImmediate(r)); }
  assert.fail('gave up waiting for ' + what);
}
async function opened(edit, o) {
  const doc = await fileFrom(8, edit), radio = new FakeStock(), p = page(fakePort(radio), o);
  p.el['sr-file'].files = [{ text: async () => B.toText(doc) }];
  await p.el['sr-file'].on.change();
  return { radio, p };
}

test('page: the TX-EN box first; the before file is saved and nothing written until "Write the backup"; the box clears', async () => {
  const { radio, p } = await opened(r => { r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8'); });
  assert.equal(p.el['sr-start'].disabled, false);
  await p.el['sr-start'].click();
  assert.equal(p.asked.length, 0, 'no port asked for without the tick');
  assert.match(p.el['sr-say'].textContent, /TX-EN off/);
  p.el['sb-txoff'].checked = true;
  const run = p.el['sr-start'].click();
  await until(() => !p.el['sr-write'].hidden, 'the Write button');
  assert.equal(JSON.stringify(p.asked), JSON.stringify([{ filters: [{ usbVendorId: 0x5680, usbProductId: 0x5740 }] }]));
  assert.equal(p.saved.length, 0, 'saved only on the press');
  assert.equal(p.el['sr-write'].disabled, true);
  await p.el['sr-save'].onclick();
  assert.equal(p.saved.length, 1); assert.match(p.saved[0], /^pmr171-stock-before-partial-\d{8}-\d{4}\.json$/);
  assert.match(p.el['sr-say'].textContent, /doesn't say whether it was saved/);
  assert.equal(p.el['sr-write'].disabled, true, 'a download is not a confirmed save');
  p.el['sr-write'].onclick();
  await new Promise(r => setImmediate(r));
  assert.equal(writes(radio).length, 0, 'nothing written before the save or the tick');
  p.el['sr-goon'].checked = true; p.el['sr-goon'].onchange();
  assert.equal(p.el['sr-write'].disabled, false);
  p.el['sr-write'].onclick();
  await run;
  assert.deepEqual(writes(radio).map(chanOf), [3]);
  assert.match(p.el['sr-say'].textContent, /^Done/);
  assert.match(p.el['sr-done'].textContent, /Channels written and read back: 1 \(3\)/);
  assert.equal(p.el['sb-txoff'].checked, false, 'ticked again for the next run');
  onlyListed(radio);
});

test('page: Cancel after the before file writes nothing', async () => {
  const { radio, p } = await opened(r => { r.region = 4; });
  p.el['sb-txoff'].checked = true;
  const run = p.el['sr-start'].click();
  await until(() => !p.el['sr-cancel'].hidden, 'the Cancel button');
  p.el['sr-cancel'].onclick();
  await run;
  assert.match(p.el['sr-say'].textContent, /^Cancelled\. Nothing was written\./);
  assert.equal(writes(radio).length, 0);
  assert.equal(p.el['sr-write'].hidden, true);
});

test('page: hidden by default; shown only with ?stock-restore', async () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  assert.match(html, /<div id="sr-section" hidden>\s*<h3>Put a backup back<\/h3>/);
  assert.ok(html.indexOf('id="sr-start"') > html.indexOf('<div id="sr-section" hidden>'));
  assert.ok(!/Put a backup back/.test(html.slice(0, html.indexOf('<div id="sr-section" hidden>'))), 'no pointer to it outside');
  for (const search of ['', '?x=1', '?stock-restored']) {
    const p = page(fakePort(new FakeStock()), { search });
    assert.equal(p.el['sr-section'].hidden, true, search);
    assert.equal(p.el['sr-start'].on.click, undefined, 'no button wired');
  }
  assert.equal(page(fakePort(new FakeStock())).el['sr-section'].hidden, false);
});

test('page: a save through the browser\'s dialog opens Write; a cancelled one keeps it shut', async () => {
  const kept = [];
  const ok = { picker: async o => ({ createWritable: async () => ({ write: async t => kept.push([o.suggestedName, t]), close: async () => {} }) }) };
  const a = await opened(r => { r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8'); }, ok);
  a.p.el['sb-txoff'].checked = true;
  const run = a.p.el['sr-start'].click();
  await until(() => !a.p.el['sr-save'].hidden, 'the Save button');
  await a.p.el['sr-save'].onclick();
  assert.equal(kept.length, 1); assert.match(kept[0][0], /^pmr171-stock-before-partial-/);
  assert.match(B.openBackup(kept[0][1]).note, /^Partial/);
  assert.equal(a.p.el['sr-write'].disabled, false);
  a.p.el['sr-write'].onclick();
  await run;
  assert.deepEqual(writes(a.radio).map(chanOf), [3]);
  const no = { picker: async () => { const e = new Error('The user aborted a request.'); e.name = 'AbortError'; throw e; } };
  const b = await opened(r => { r.c41[3] = rec41(446093750, 446093750, [5, 5], [7, 7], 'PMR8'); }, no);
  b.p.el['sb-txoff'].checked = true;
  const run2 = b.p.el['sr-start'].click();
  await until(() => !b.p.el['sr-save'].hidden, 'the Save button');
  await b.p.el['sr-save'].onclick();
  assert.match(b.p.el['sr-say'].textContent, /^The before file was not saved \(cancelled\)/);
  assert.equal(b.p.el['sr-write'].disabled, true);
  b.p.el['sr-cancel'].onclick();
  await run2;
  assert.equal(writes(b.radio).length, 0);
});
