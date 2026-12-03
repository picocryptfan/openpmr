'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const V = require('../sstv.js');

const part = (pic, mode, row, x0, n, c) => {
  const px = new Uint8Array(2 * n);
  for (let i = 0; i < n; i++) { px[2 * i] = c & 255; px[2 * i + 1] = c >> 8; }
  return { pic, mode, row, x0, px };
};

test('SSTV types, cap bit 26, directions', () => {
  assert.deepEqual([O.T.SSTV_ROW, O.T.SSTV_SEND, O.T.SSTV_PUT, O.T.SSTV_TX], [0xB0, 0xB1, 0xB2, 0xB3]);
  assert.equal(V.CAP_SSTV, 1 << 26);
  assert.ok(O.RADIO_TYPES.has(O.T.SSTV_ROW) && O.RADIO_TYPES.has(O.T.SSTV_TX));
  assert.ok(!O.RADIO_TYPES.has(O.T.SSTV_PUT) && !O.RADIO_TYPES.has(O.T.SSTV_SEND));
});

test('SSTV_ROW is 6 + 2n bytes and SSTV_TX 8, as test_oproto', () => {
  const px = new Uint8Array(320).map((_, i) => (i * 7) & 255);
  const p = O.encodePayload(O.T.SSTV_ROW, { pic: 7, mode: 3, row: 495, x0: 480, px });
  assert.equal(p.length, 326);
  assert.deepEqual([...p.slice(0, 6)], [7, 3, 0xEF, 0x01, 0xE0, 0x01]);
  const d = O.decodePayload(O.T.SSTV_ROW, p);
  assert.equal(d.row, 495); assert.equal(d.x0, 480); assert.deepEqual([...d.px], [...px]);
  const t = O.encodePayload(O.T.SSTV_TX, { state: 2, mode: 1, want: 300, row: 297, late: 2 });
  assert.deepEqual([...t], [2, 1, 0x2C, 0x01, 0x29, 0x01, 2, 0]);
  assert.deepEqual([...O.encodePayload(O.T.SSTV_SEND, { action: 1, mode: 2 })], [1, 2]);
});

test('RGB565 both ways', () => {
  assert.equal(V.to565(255, 0, 0), 0xF800);
  assert.deepEqual(V.rgb(0x07E0), [0, 255, 0]);
  assert.equal(V.to565(...V.rgb(0x1234)), 0x1234);
});

test('a picture builds row by row; a missing row stays black; a new number hands back the last', () => {
  const r = new V.Receiver(() => 1000);
  assert.equal(r.take(part(1, 2, 0, 0, 160, 0xF800)), null);
  r.take(part(1, 2, 0, 160, 160, 0xF800));
  r.take(part(1, 2, 2, 0, 160, 0x001F));
  r.take(part(1, 2, 2, 160, 160, 0x001F));
  const p = r.cur;
  assert.equal(p.name, 'Robot 36'); assert.equal(p.rows, 240); assert.equal(p.rowsIn(), 2);
  assert.deepEqual([...p.rgba.slice(0, 4)], [255, 0, 0, 255]);
  const o = (2 * 320 + 5) * 4; assert.deepEqual([...p.rgba.slice(o, o + 4)], [0, 0, 255, 255]);
  const g = 320 * 4; assert.deepEqual([...p.rgba.slice(g, g + 4)], [0, 0, 0, 255]);
  assert.equal(r.take(part(1, 9, 0, 0, 1, 0)), null, 'an unknown mode is ignored');
  const done = r.take(part(2, 2, 0, 0, 160, 0x07E0));
  assert.equal(done.pic, 1); assert.equal(r.cur.pic, 2);
  const rec = done.record();
  assert.equal(rec.rowsIn, 2); assert.equal(rec.time, 1000); assert.equal(rec.rgba.length, 320 * 240 * 4);
});

test('send: the mode size in RGB565, parts of 160, eight rows ahead of want, none past the last', () => {
  const m = V.MODES[0], rgba = new Uint8ClampedArray(m.width * m.rows * 4).fill(255);
  const s = new V.Sender(0, rgba);
  let msgs = s.onTx({ state: 1, mode: 0, want: 0, row: 0, late: 0 });
  assert.equal(msgs.length, 16);
  assert.deepEqual([msgs[0].x0, msgs[1].x0, msgs[15].row], [0, 160, 7]);
  assert.equal(msgs[0].px.length, 320); assert.equal(msgs[0].px[0], 0xFF);
  assert.deepEqual([...O.encodePayload(O.T.SSTV_PUT, msgs[1]).slice(0, 6)], [0, 0, 0, 0, 160, 0]);
  msgs = s.onTx({ state: 2, mode: 0, want: 3, row: 3, late: 0 });
  assert.deepEqual(msgs.filter(x => x.x0 === 0).map(x => x.row), [8, 9, 10]);
  assert.equal(s.onTx({ state: 2, mode: 0, want: 3, row: 3, late: 0 }).length, 0, 'nothing twice');
  msgs = s.onTx({ state: 2, mode: 0, want: 252, row: 252, late: 1 });
  assert.equal(msgs[msgs.length - 1].row, 255);
  assert.equal(s.onTx({ state: 3, mode: 0, want: 256, row: 256, late: 1 }).length, 0, 'done');
  assert.equal(s.onTx({ state: 2, mode: 2, want: 0, row: 0, late: 0 }).length, 0, 'another mode');
});

test('fit: the whole picture, centred', () => {
  assert.deepEqual(V.fit(640, 480, 320, 256), { x: 0, y: 8, w: 320, h: 240 });
  assert.deepEqual(V.fit(100, 400, 320, 256), { x: 128, y: 0, w: 64, h: 256 });
});

test('store: the memory fallback adds, lists and removes', async () => {
  const st = await V.openStore(null);
  assert.equal(st.persistent, false);
  const id = await st.add({ name: 'Martin M1' });
  assert.equal((await st.all()).length, 1);
  await st.remove(id);
  assert.equal((await st.all()).length, 0);
});

test('send pacing: rows go from want to 8 past the row on air, none dropped by the radio, none late', () => {
  for (const mode of [2, 3]) {
    const m = V.MODES[mode], rgba = new Uint8Array(m.width * m.rows * 4);
    const s = new V.Sender(mode, rgba), have = new Set();
    let row = 0, late = 0, dropped = 0, sent = 0;
    const tx = state => { let want = row; while (want < m.rows && want < row + 8 && have.has(want)) want++; return { state, mode, want, row, late }; };
    const put = msgs => { for (const p of msgs) { sent++; if (p.row < row || p.row >= row + 8) dropped++; else if (p.x0 + (p.px.length >> 1) >= m.width) have.add(p.row); } };
    put(s.onTx(tx(1)));
    assert.equal(have.size, 8, 'armed: 8 rows ahead');
    while (row < m.rows) {   // the radio takes a row, then answers SSTV_TX
      if (!have.has(row)) late++;
      have.delete(row); row++;
      put(s.onTx(tx(row < m.rows ? 2 : 3)));
    }
    assert.equal(dropped, 0, m.name + ': nothing past the ring');
    assert.equal(late, 0, m.name + ': no row late');
    assert.equal(sent, m.rows * Math.ceil(m.width / V.PART), m.name + ': each part once');
  }
});
