'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const F = require('../ft8.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const T = O.T;

// Payloads as firmware/oproto writes them for test_oproto.c's t_ft8 values (printed from oproto_msg_encode).
const C = {
  list: '7f16010102f4ddffd204010e43512056453141424320464e37340578003b0b0710573958595a204b314142432052523733',
  empty: '0000020000', ctl: '02', clock: 'ff5b2605', state: '0102c8af0000',
};
const hex = h => Uint8Array.from(Buffer.from(h, 'hex'));
const toHex = b => Buffer.from(b).toString('hex');
const code = fn => { try { fn(); } catch (e) { return e.code; } return 0; };
const flush = () => new Promise(r => setImmediate(r));

test('FT8 payloads match firmware/oproto byte for byte', () => {
  const list = O.decodePayload(T.FT8_LIST, hex(C.list));
  assert.deepEqual(list, { slot: 5759, mode: 1, flags: O.FT8_LAST, lines: [
    { snr: -12, dt_cs: -35, hz: 1234, kind: 1, text: 'CQ VE1ABC FN74' }, { snr: 5, dt_cs: 120, hz: 2875, kind: 7, text: 'W9XYZ K1ABC RR73' }] });
  assert.equal(toHex(O.encodePayload(T.FT8_LIST, list)), C.list);
  assert.deepEqual(O.decodePayload(T.FT8_LIST, hex(C.empty)), { slot: 0, mode: 2, flags: 0, lines: [] });
  assert.equal(toHex(O.encodePayload(T.FT8_LIST, { slot: 0, mode: 2, flags: 0, lines: [] })), C.empty);
  assert.equal(toHex(O.encodePayload(T.FT8_CTL, { mode: 2 })), C.ctl);
  assert.deepEqual(O.decodePayload(T.FT8_CTL, hex(C.ctl)), { mode: 2 });
  assert.equal(toHex(O.encodePayload(T.FT8_CLOCK, { utc_ms: O.FT8_DAY_MS - 1 })), C.clock);
  assert.deepEqual(O.decodePayload(T.FT8_CLOCK, hex(C.clock)), { utc_ms: O.FT8_DAY_MS - 1 });
  assert.equal(toHex(O.encodePayload(T.FT8_STATE, { mode: 1, clock: 2, utc_ms: 45000 })), C.state);
  assert.deepEqual(O.decodePayload(T.FT8_STATE, hex(C.state)), { mode: 1, clock: 2, utc_ms: 45000 });
});

test('FT8_STATE takes the longest slice in cycles when the radio sends it', () => {
  const withSlice = C.state + '40e20100'; // 123456
  assert.deepEqual(O.decodePayload(T.FT8_STATE, hex(withSlice)), { mode: 1, clock: 2, utc_ms: 45000, slice_cycles: 123456 });
  assert.equal(toHex(O.encodePayload(T.FT8_STATE, { mode: 1, clock: 2, utc_ms: 45000, slice_cycles: 123456 })), withSlice);
  assert.equal(O.decodePayload(T.FT8_STATE, hex(C.state + '00000000')).slice_cycles, 0);
  assert.equal(code(() => O.decodePayload(T.FT8_STATE, hex('0102c8af00'))), O.Err.BAD_LENGTH);
});

test('FT8 payloads refused as firmware/oproto refuses them', () => {
  const b = hex(C.list);
  b[4] = 3; assert.equal(code(() => O.decodePayload(T.FT8_LIST, b)), O.Err.BAD_LENGTH, 'count over the lines');
  b[4] = 1; assert.equal(code(() => O.decodePayload(T.FT8_LIST, b)), O.Err.BAD_LENGTH, 'count under the lines');
  b[4] = 2; assert.equal(code(() => O.decodePayload(T.FT8_LIST, b.subarray(0, b.length - 1))), O.Err.BAD_LENGTH, 'cut line');
  b[2] = 0; assert.equal(code(() => O.decodePayload(T.FT8_LIST, b)), O.Err.BAD_VALUE, 'mode off');
  b[2] = 3; assert.equal(code(() => O.decodePayload(T.FT8_LIST, b)), O.Err.BAD_VALUE, 'mode 3');
  assert.equal(code(() => O.decodePayload(T.FT8_LIST, hex('00000100'))), O.Err.BAD_LENGTH, 'no count');
  assert.equal(code(() => O.decodePayload(T.FT8_CTL, hex('03'))), O.Err.BAD_VALUE, 'ctl mode 3');
  assert.equal(code(() => O.decodePayload(T.FT8_CTL, hex(''))), O.Err.BAD_LENGTH, 'ctl empty');
  assert.equal(code(() => O.decodePayload(T.FT8_CLOCK, hex('ff5b26ff'))), O.Err.BAD_VALUE, 'clock past a day');
  const long = O.encodePayload(T.FT8_LIST, { slot: 1, mode: 1, flags: 1, lines: [{ text: 'X'.repeat(40) }] });
  assert.equal(long.length, 5 + 7 + O.FT8_TEXT_MAX, 'text cut at 35 bytes');
  assert.equal(O.decodePayload(T.FT8_LIST, long).lines[0].text, 'X'.repeat(O.FT8_TEXT_MAX));
});

test('FT8 types are on their sides, and the cap is bit 13', () => {
  assert.equal(O.Cap.FT8, 8192);
  assert.ok(O.needsControl(T.FT8_CTL, { mode: 0 }) && O.needsControl(T.FT8_CLOCK, { utc_ms: 0 }));
  assert.ok(O.RADIO_TYPES.has(T.FT8_LIST) && O.RADIO_TYPES.has(T.FT8_STATE));
  assert.ok(!O.RADIO_TYPES.has(T.FT8_CTL) && !O.needsControl(T.FT8_STATE, {}));
  assert.deepEqual([T.FT8_LIST, T.FT8_CTL, T.FT8_STATE, T.FT8_CLOCK], [0x90, 0x91, 0x92, 0x93]);
  assert.equal(O.FT8_CLOCKS[3], 'GPS', 'clock 3 is the GPS');
  assert.equal(O.FT8_CLOCKS.length, 4);
});

test('slot times, the day clock and the decode list', () => {
  assert.equal(F.slotTime(5759, 1), '23:59:45');
  assert.equal(F.slotTime(1, 2), '00:00:07.5');
  // FT2 (mode 9): the slot numbers carry the date phase (19 Dec 2026: 3,200 ms); the UTC start is a multiple of 3,800 ms
  // from 1 Jan 1970, and an answer takes the other parity of that count
  for (const now of [Date.UTC(2026, 11, 19, 13, 0, 1), Date.UTC(2026, 11, 20, 0, 0, 2)]) {
    const day = 86400000, abs = Math.floor(now / 3800) * 3800 - 3800, tod = abs % day, slot = (tod + (abs - tod) % 7600) / 3800;
    const iso = new Date(abs).toISOString(), want = iso.slice(11, 19) + (abs % 1000 ? '.' + iso[20] : '');
    assert.equal(F.slotTime(slot, 9, now), want);
    assert.equal(F.answerParity(slot), 1 - (abs / 3800) % 2);
  }
  assert.equal(F.answerParity(6), 1);
  assert.equal(F.answerParity(7), 0);
  assert.equal(F.dayMs(Date.UTC(2026, 10, 30, 12, 0, 1, 250)), 43201250);
  assert.equal(F.timeOfDay(43201250), '12:00:01');
  assert.deepEqual(F.cells({ snr: 5, dt_cs: -37, hz: 1234, text: 'CQ X1DEMO FN74' }), ['+5', '-0.4', '1234', 'CQ X1DEMO FN74']);
  const d = new F.Decodes({ maxSlots: 2, maxLines: 5 });
  const line = t => ({ snr: 0, dt_cs: 0, hz: 1000, kind: 0, text: t });
  d.add({ slot: 10, mode: 1, flags: 0, lines: [line('a'), line('b')] });
  d.add({ slot: 10, mode: 1, flags: 1, lines: [line('c')] });
  assert.deepEqual([d.slots.length, d.slots[0].done, d.slots[0].lines.map(l => l.text).join('')], [1, true, 'abc'], 'parts joined');
  d.add({ slot: 11, mode: 1, flags: 1, lines: [line('d')] });
  assert.deepEqual(d.slots.map(s => s.slot), [11, 10], 'newest at the top');
  d.add({ slot: 0, mode: 1, flags: 1, lines: [line('e')] }); // past midnight
  assert.deepEqual(d.slots.map(s => s.slot), [0, 11], 'capped in slots, by arrival');
  d.add({ slot: 1, mode: 1, flags: 1, lines: [1, 2, 3, 4, 5, 6].map(String).map(line) });
  assert.deepEqual([d.slots.length, d.lines()], [1, 5], 'capped in lines');
});

test('FT8 against the demo radio: mode, clock and decodes', async () => {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  assert.ok(s.has(O.Cap.FT8));
  await assert.rejects(F.setMode(s, 1), e => e.code === O.Err.LISTEN_ONLY, 'needs control');
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  const states = [], lists = [];
  s.on('ft8state', f => states.push(f)).on('ft8list', f => lists.push(f));
  let st = await F.setMode(s, 1);
  assert.deepEqual([st.mode, st.clock, st.slice_cycles], [1, 0, 0]);
  st = await F.setClock(s, Date.UTC(2026, 10, 30, 12, 0, 14, 0));
  assert.deepEqual([st.clock, st.utc_ms], [2, 43214000]);
  assert.equal(states.length, 2, 'replies reach the panel too');
  for (let i = 0; i < 200; i++) { clock.t += 10; radio.tick(clock.t); } // past 12:00:15
  await flush();
  const d = new F.Decodes();
  for (const l of lists) d.add(l);
  assert.equal(d.slots.length, 1);
  assert.deepEqual([d.slots[0].slot, d.slots[0].time, d.slots[0].done], [2880, '12:00:00', true]);
  assert.ok(d.slots[0].lines.length >= 3 && d.slots[0].lines.every(l => /^(CQ )?X\dDEMO|X\d(TEST|FAKE)/.test(l.text)));
  st = await F.setMode(s, 2);
  for (let i = 0; i < 800; i++) { clock.t += 10; radio.tick(clock.t); } // 8 s: one FT4 slot ends
  await flush();
  assert.ok(lists.some(l => l.mode === 2 && l.flags & O.FT8_LAST), 'FT4 slot');
  await F.setMode(s, 0);
  const n = lists.length;
  for (let i = 0; i < 1600; i++) { clock.t += 10; radio.tick(clock.t); }
  await flush();
  assert.equal(lists.length, n, 'nothing while off');
  await s.close();
});

test('the station at connect: found by label, the page field only when the read fails', async () => {
  const menu = [{ item: 0x8001, kind: 0, label: 'FT8 STATION' }, { item: 270, kind: 3, label: 'FT8 TX WDOG' },
                { item: 271, kind: 4, label: 'FT8 STATION' }, { item: 272, kind: 1, label: 'DECODER' }];
  assert.deepEqual(F.stationFromSetting({ item: 271, text: 'VE9ZZZ FN65' }, 271), { call: 'VE9ZZZ', grid: 'FN65' });
  assert.deepEqual(F.stationFromSetting({ item: 271, text: 'VE9ZZZ' }, 271), { call: 'VE9ZZZ', grid: '' });
  assert.deepEqual(F.stationFromSetting({ item: 271, text: 'NONE' }, 271), { call: '', grid: '' });
  assert.equal(F.stationFromSetting({ item: 271, text: 'ON' }, 271), null);
  assert.equal(F.stationFromSetting({ item: 272, text: 'VE9ZZZ FN65' }, 271), null);
  let asked = 0;
  const fake = (caps, items, reply) => ({ has: c => !!(caps & c), request: async (t, f) => {
    asked++;
    if (t === O.T.MENU_READ) return { items };
    assert.equal(t, O.T.SET_GET); assert.equal(f.item, 271, 'the item, not the group of the same label'); return reply(); } });
  const s = fake(O.Cap.SETTINGS, menu, () => ({ item: 271, text: 'VE9ZZZ FN65' }));
  assert.deepEqual(await F.readStation(s), { call: 'VE9ZZZ', grid: 'FN65' });
  await F.readStation(s);
  assert.equal(asked, 2, 'one menu read and one value, once a session');
  assert.equal(await O.menuItem(s, 'decoder'), 272);
  assert.equal(asked, 2, 'the menu read is shared');
  assert.equal(await F.readStation(fake(O.Cap.SETTINGS, menu, () => { throw new Error('no reply'); })), null);
  assert.equal(await F.readStation(fake(O.Cap.SETTINGS, [], () => ({}))), null);
  assert.equal(await F.readStation(fake(0, menu, () => ({}))), null);
  assert.equal(asked, 5);
});

test('FT8_STATE modes by name: WSPR is 7, Olivia 8, FT2 9, none undefined', () => {
  const F8 = require('../ft8.js');
  assert.equal(F8.modeName(7), 'WSPR');
  assert.equal(F8.modeName(8), 'Olivia or Contestia');
  assert.equal(F8.modeName(9), 'FT2');
  for (let m = 0; m <= 9; m++) assert.equal(typeof F8.modeName(m), 'string');
  assert.equal(F8.modeName(10), 'mode 10');
});
