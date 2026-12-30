'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');

const VECTORS = JSON.parse(fs.readFileSync(path.join(__dirname, '../../firmware/oproto/vectors.json'), 'utf8')).vectors;
const BYTE_FIELDS = new Set(['points', 'samples', 'body', 'raw', 'extra', 'tones', 'dcs', 'sha256', 'first', 'data']);
// 1.4 types the JS codec keeps as raw bytes (their own modules parse them: keys.js, sat.js, sstv, wefax); the shared
// vectors name their fields as the C and Python codecs do, so neither the good nor the bad vectors of these run here.
const RAW_TYPES = new Set([O.T.KEY_LIST, O.T.KEY_SET, O.T.SAT_LIST, O.T.SAT_SET, O.T.TUNER_MEM, O.T.SSTV_ROW, O.T.SSTV_PUT, O.T.WEFAX_LINE]);
// 1.4 types JS reads field by field but whose values it doesn't check (it decodes what the radio sends, and sends only
// what its pages built): their bad_length vectors run here, their bad_value ones are skipped.
const NO_VALUE_CHECK = new Set([O.T.KEY_CLEAR, O.T.HOP_STATE, O.T.CRYPT_STATE, O.T.TUNER_STATE, O.T.NOISE_STATE,
  O.T.SAT_CLEAR, O.T.TUNER_MEM_CLEAR, O.T.SSTV_SEND, O.T.SSTV_TX, O.T.WEFAX_STATE]);
test('dfu-web-5: FW_UPDATE (empty, needs control) and FW_UPDATE_STATE round trip', () => {
  assert.equal(O.T.FW_UPDATE, 0xB6);
  assert.equal(O.T.FW_UPDATE_STATE, 0xB7);
  assert.equal(O.encodePayload(O.T.FW_UPDATE, {}).length, 0);
  assert.ok(O.needsControl(O.T.FW_UPDATE, {}) && O.RADIO_TYPES.has(O.T.FW_UPDATE_STATE) && !O.RADIO_TYPES.has(O.T.FW_UPDATE));
  for (const f of [{ answer: 0, reason: 0 }, { answer: 1, reason: 0 }, { answer: 2, reason: 1 }, { answer: 2, reason: 3 }]) {
    const p = O.encodePayload(O.T.FW_UPDATE_STATE, f);
    assert.deepEqual(Array.from(p), [f.answer, f.reason]);
    assert.deepEqual(O.decodePayload(O.T.FW_UPDATE_STATE, p), f);
  }
});

test('updproto-1: the serial update messages (0xB8-0xBF, cap bit 28)', () => {
  assert.equal(O.T.UPDATE_BEGIN, 0xB8); assert.equal(O.T.UPDATE_GET, 0xBF); assert.equal(O.Cap.UPDATE, 1 << 28);
  assert.deepEqual([O.T.UPDATE_BEGIN, O.T.UPDATE_CHUNK, O.T.UPDATE_END, O.T.FLASH_READ, O.T.UPDATE_GET].map(t => O.needsControl(t, {})),
    [true, true, true, true, false]);
  assert.ok([O.T.UPDATE_STATE, O.T.UPDATE_ACK, O.T.FLASH_DATA].every(t => O.RADIO_TYPES.has(t)));
  assert.equal(O.crc32(new TextEncoder().encode('123456789')), 0xCBF43926);
  const ff = new Uint8Array(32).fill(0xFF);
  assert.equal(O.encode(O.T.UPDATE_CHUNK, 0, { offset: 0, crc: 0, data: new Uint8Array(992) }).length, 1008);   // a 992-byte chunk's frame
  assert.equal(new DataView(O.encodePayload(O.T.UPDATE_CHUNK, { offset: 0, data: ff }).buffer).getUint32(4, true), O.crc32(ff));
  for (const [t, f] of [[O.T.UPDATE_CHUNK, { offset: 0, data: new Uint8Array(48) }], [O.T.FLASH_READ, { offset: O.UPD_END, length: 1 }],
    [O.T.UPDATE_GET, { size: 0 }], [O.T.UPDATE_BEGIN, { size: 32, sha256: ff, chunk: 64, first: new Uint8Array(31) }]]) {
    assert.throws(() => O.encodePayload(t, f), O.OprotoError);
  }
});

test('UPDATE_BEGIN: a model or variant that isn\'t a u8 id goes as not stated, never 0', () => {
  const f = { size: 32, sha256: new Uint8Array(32), chunk: 64, first: new Uint8Array(32) };
  for (const [m, v, want] of [['PMR-171', 'default', [0xFF, 0xFF]], [undefined, undefined, [0xFF, 0xFF]], [6, 0, [6, 0]], [-1, 1.5, [0xFF, 0xFF]]]) {
    const p = O.encodePayload(O.T.UPDATE_BEGIN, Object.assign({ model: m, variant: v }, f));
    assert.deepEqual([p[36], p[37]], want, String(m) + ' ' + String(v));
  }
});

const norm = f => Object.fromEntries(Object.entries(f).map(([k, v]) => [k, v instanceof Uint8Array ? O.toHex(v) : v]));

test('the CRC is CCITT-FALSE', () => {
  assert.equal(O.crc16(new TextEncoder().encode('123456789')), 0x29B1);
});

test('every good vector both ways', () => {
  const all = VECTORS.filter(v => v.expect === 'ok');
  assert.equal(all.length, 131 + 7 + 4 + 1 + 2 + 2 + 1 + 7 + 3 + 2 + 1 + 2 + 6 + 1);   // the last 1: stop-empties' count of stops; 2 of the I/Q; 1 of app-hand; 2 of hell-send; 3 of wspr-send-3; 7 of watts; 1.5: 15 serial update vectors; 1.6: 5 tuner memory vectors; tuner_state_end_top; link-keyed-2: TX_STATE; 7 diag-link; 4 with stock mode: its BEGIN, that with the erase flag, the refusal without the flag, and a chunk at sector 11's end; AUDIO format 2; 2 VFO_CTL; scan_ctl, scan_state, 1 TUNER_CTL
  const ok = all.filter(v => !RAW_TYPES.has(v.type));
  assert.equal(ok.length, 131 + 7 + 4 + 1 + 2 + 2 + 1 + 7 + 3 + 2 - 12 + 1 + 2 + 6 + 1);
  for (const v of ok) {
    const fields = Object.fromEntries(Object.entries(v.fields).map(([k, x]) => [k, BYTE_FIELDS.has(k) && typeof x === 'string' ? O.fromHex(x) : x]));
    assert.equal(O.toHex(O.encode(v.type, v.seq, fields)), v.frame, v.name);
    const got = new O.Decoder().feed(O.fromHex(v.frame));
    assert.equal(got.length, 1, v.name);
    assert.deepEqual([got[0].type, got[0].seq], [v.type, v.seq], v.name);
    assert.deepEqual(norm(O.decodePayload(got[0].type, got[0].payload)), v.fields, v.name);
  }
});

test('every bad vector is refused', () => {
  const bad = VECTORS.filter(v => !['ok', 'bad_length', 'bad_value'].includes(v.expect));
  assert.deepEqual(new Set(bad.map(v => v.expect)), new Set(['bad_crc', 'too_long', 'truncated', 'stock_cat']));
  for (const v of bad) {
    const d = new O.Decoder();
    assert.deepEqual(d.feed(O.fromHex(v.frame)), [], v.name);
    if (v.expect === 'bad_crc') assert.equal(d.badCrc, 1);
    if (v.expect === 'too_long') assert.equal(d.badLen, 1);
  }
});

test('every bad channel payload is refused with its error', () => {
  const all = VECTORS.filter(v => v.expect === 'bad_length' || v.expect === 'bad_value');
  assert.equal(all.length, 60 + 53 + 38 + 7 + 9 + 1 + 4 + 4 + 2 + 2 + 8 + 1 + 3 + 4 + 7);   // 4 of the I/Q; 3 of app-hand; 1 of hell-send; 8 of wspr-send-3; 2 of a channel's power; 1.5: 38 serial update vectors, stock mode's with them; 1.6: 7 tuner memory vectors, 9 diag-link, AUDIO format 3, 4 VFO_CTL, 4 scans, 2 TUNER_CTL
  const bad = all.filter(v => !RAW_TYPES.has(v.type) && !(NO_VALUE_CHECK.has(v.type) && v.expect === 'bad_value'));
  assert.equal(bad.length, 60 + 8 + 38 + 1 + 9 + 1 + 4 + 4 + 2 + 2 + 8 + 1 + 3 + 4 + 7);
  for (const v of bad) {
    const got = new O.Decoder().feed(O.fromHex(v.frame));
    assert.equal(got.length, 1, v.name);
    assert.throws(() => O.decodePayload(got[0].type, got[0].payload), e => e.code === (v.expect === 'bad_length' ? O.Err.BAD_LENGTH : O.Err.BAD_VALUE), v.name);
  }
});

test('channel tags keep unknown ones, in order, and tables match the protocol', () => {
  const f = { rx_hz: 1, name: 'Rpt', extra: Uint8Array.of(0x55, 1, 7) };
  const p = O.chanTags(f);
  assert.equal(p[0], 1);
  assert.deepEqual(O.chanParse(p, true), f);
  assert.deepEqual(O.chanParse(Uint8Array.of(3, 1, 99), false), { mode: 99 });
  assert.equal(O.TONES.length, 55); assert.equal(O.DCS.length, 104); assert.equal(O.TONES[24], 1500);
  assert.deepEqual(O.bitsOf(O.bitmap([0, 9, 54], 7)), [0, 9, 54]);
});

test('the decoder finds a good frame behind garbage, byte by byte, and drops an idle partial', () => {
  const a = O.encode(O.T.PING, 1, { token: 5 }), b = O.encode(O.T.PING, 2, { token: 6 });
  const junk = Array.from({ length: 64 }, (_, i) => (i * 37 + 0xC3) & 0xFF);
  const d = new O.Decoder();
  const got = [];
  for (const x of [...junk, ...a, ...a.slice(0, 5), ...b]) got.push(...d.feed([x]));
  assert.deepEqual(got.map(g => g.seq), [1, 2]);
  const e = new O.Decoder();
  assert.deepEqual(e.feed(a.slice(0, 7), 0), []);
  assert.equal(e.feed(a.slice(7), 600).length, 0);
  assert.equal(e.idleDrops, 1);
});

test('payload errors carry the radio error codes', () => {
  const code = (t, p) => { try { O.decodePayload(t, Uint8Array.from(p)); } catch (e) { return e.code; } return 0; };
  assert.equal(code(0x7F, []), O.Err.UNKNOWN_TYPE);
  assert.equal(code(O.T.PING, [1, 2]), O.Err.BAD_LENGTH);
  assert.equal(code(O.T.STATE_SET, [0x80]), O.Err.BAD_VALUE); // 0x20 is the power step since 1.6, 0x40 by since app-hand
  assert.equal(code(O.T.STATE_SET, [0x04, 9]), O.Err.BAD_VALUE);
  assert.equal(code(O.T.HELLO, [1, 0, 32, 0, 0]), O.Err.BAD_VALUE);
  assert.equal(code(O.T.PTT, [2]), O.Err.BAD_VALUE);
  assert.throws(() => O.encodePayload(O.T.HELLO, { name: 'x'.repeat(33) }), e => e.code === O.Err.BAD_VALUE);
});

test('reducing points keeps the largest of each run', () => {
  const src = new Uint8Array(512);
  src[301] = 200;
  for (const n of [32, 100, 128, 256, 512]) {
    const r = O.reducePoints(src, n);
    assert.equal(r.length, n);
    assert.equal(Math.max(...r), 200, String(n));
  }
  assert.throws(() => O.reducePoints(src, 31));
  assert.deepEqual(O.streamClamp(O.Link.BT, O.Stream.SPECTRUM, 30, 512), [14, 512]);
  assert.deepEqual(O.streamClamp(O.Link.USB, O.Stream.SPECTRUM, 40, 9), [30, 32]);
});

test('the keep-alive repeats every 250 ms while held and stops on release', () => {
  const sent = [];
  const k = new O.PttKeepAlive(on => sent.push(on));
  assert.equal(k.tick(0), false);
  k.press(1000);
  for (let t = 1000; t <= 2000; t += 50) k.tick(t);
  assert.deepEqual(sent, [1, 1, 1, 1, 1]);
  assert.equal(k.press(2010), false);
  k.release();
  assert.deepEqual(sent.slice(-1), [0]);
  for (let t = 2050; t <= 3000; t += 50) k.tick(t);
  assert.equal(sent.length, 6);
  assert.equal(k.release(), false);
  k.press(4000); k.drop();
  assert.equal(k.tick(4300), false);
  assert.equal(k.release(), false);
});

test('TX check refusal 14 is the receive-only image', () => {
  assert.equal(O.TX_CHECKS[14], 'receive-only image');
  assert.equal(O.TX_CHECKS.length, 16);   // txp_result_t up to TXP_REFUSED_BOARD_UNKNOWN
});

test('CRYPT_STATE decodes on, slot, key id, last receive and the counts', () => {
  const p = Uint8Array.from([1, 3, 0x2A, 0x3F, 2, 0x34, 0x12, 12, 4, 3, 2, 1, 0xD4, 0xC3, 0xB2, 0xA1]);
  const m = O.decodePayload(O.T.CRYPT_STATE, p);
  assert.equal(O.T.CRYPT_STATE, 0xA5);
  assert.ok(O.RADIO_TYPES.has(O.T.CRYPT_STATE));
  assert.deepEqual([m.on, m.slot, m.id, m.last, m.last_id, m.last_own, m.bad_tags, m.replays],
    [1, 3, 0x3F2A, 2, 0x1234, 12, 0x01020304, 0xA1B2C3D4]);
  assert.throws(() => O.decodePayload(O.T.CRYPT_STATE, p.slice(0, 15)));
});

test('TUNER_STATE decodes state, band, SWR, readings and end reason', () => {
  const p = Uint8Array.from([1, 11, 0x02, 0x01, 0xE8, 0x03, 1]);
  const m = O.decodePayload(O.T.TUNER_STATE, p);
  assert.equal(O.T.TUNER_STATE, 0xA8);
  assert.equal(O.Cap.TUNER, 1 << 23);
  assert.ok(O.RADIO_TYPES.has(O.T.TUNER_STATE));
  assert.deepEqual([m.state, m.band, m.swr_x100, m.readings, m.end], [1, 11, 0x0102, 1000, 1]);
  assert.throws(() => O.decodePayload(O.T.TUNER_STATE, p.slice(0, 6)));
});

test('TIME_SET: u64 UTC ms and u16 round trip, a control message', () => {
  assert.equal(O.T.TIME_SET, 0xA6); assert.equal(O.NAMES[0xA6], 'TIME_SET');
  const p = O.encodePayload(O.T.TIME_SET, { utc_ms: 1796256000123, rtt_ms: 80 });
  assert.deepEqual(Array.from(p), [0x7B, 0x68, 0x33, 0x39, 0xA2, 0x01, 0x00, 0x00, 0x50, 0x00]);
  assert.deepEqual(O.decodePayload(O.T.TIME_SET, p), { utc_ms: 1796256000123, rtt_ms: 80 });
  assert.ok(O.needsControl(O.T.TIME_SET)); assert.ok(!O.RADIO_TYPES.has(O.T.TIME_SET));
  assert.throws(() => O.decodePayload(O.T.TIME_SET, p.subarray(0, 9)), /TIME_SET/);
  assert.throws(() => O.encodePayload(O.T.TIME_SET, { utc_ms: 1, rtt_ms: 70000 }), /TIME_SET/);
  assert.throws(() => O.encodePayload(O.T.TIME_SET, { utc_ms: 1n << 64n, rtt_ms: 0 }), /TIME_SET/);   // would wrap to 0
});

test('HOP_STATE decodes on, rate, channels, time source, synced, slot and refused hops', () => {
  assert.equal(O.T.HOP_STATE, 0xA4); assert.equal(O.NAMES[0xA4], 'HOP_STATE'); assert.equal(O.Cap.HOP, 1 << 20);
  assert.ok(O.RADIO_TYPES.has(O.T.HOP_STATE));
  const p = Uint8Array.of(1, 10, 0xE8, 0x03, 1, 1, 0x00, 0x01, 0x02, 0x03, 0x04, 0x00, 0x00, 0x00, 7, 0, 0, 0);
  assert.deepEqual(O.decodePayload(O.T.HOP_STATE, p),
    { on: 1, rate: 10, n: 1000, time: 1, synced: 1, slot: 0x0403020100, refused: 7 });
  assert.deepEqual(Array.from(O.encodePayload(O.T.HOP_STATE, O.decodePayload(O.T.HOP_STATE, p))), Array.from(p));
  assert.throws(() => O.decodePayload(O.T.HOP_STATE, p.subarray(0, 17)), /HOP_STATE/);
});

test('HELLO_ACK: the release name (1.3) after the 1.2 fields, and the line the app shows', () => {
  const base = { major: 1, minor: 2, max_payload: 1024, model: 6, variant: 0, caps: 511, access: 1 };
  const p = O.encodePayload(O.T.HELLO_ACK, { ...base, release: '1.0-beta1' });
  assert.equal(p.length, 21);
  const ack = O.decodePayload(O.T.HELLO_ACK, p);
  assert.equal(ack.release, '1.0-beta1');
  assert.equal(O.helloText(ack), 'protocol 1.2, firmware 1.0-beta1');
  const old = O.decodePayload(O.T.HELLO_ACK, p.subarray(0, 11));
  assert.equal(old.release, undefined);
  assert.equal(O.helloText(old), 'protocol 1.2');
  assert.throws(() => O.decodePayload(O.T.HELLO_ACK, p.subarray(0, 15)), e => e.code === O.Err.BAD_LENGTH);
  assert.throws(() => O.encodePayload(O.T.HELLO_ACK, { ...base, release: 'x'.repeat(33) }), e => e.code === O.Err.BAD_VALUE);
});

test('TX_CHECKS_MORE names the refusal codes from 48 that docs/protocol.md names, and no other (fix-328)', () => {
  const doc = fs.readFileSync(path.join(__dirname, '../../docs/protocol.md'), 'utf8');
  const a = doc.indexOf('48 broadcast FM open');
  const e = doc.indexOf(' A key-up refused', a);
  assert.ok(a > 0 && e > a);
  const codes = new Set([48]);
  for (const m of doc.slice(a, e).matchAll(/, (\d+) /g)) if (Number(m[1]) >= 48) codes.add(Number(m[1]));
  const web = Object.keys(O.TX_CHECKS_MORE).map(Number).filter(c => c >= 48);
  assert.deepEqual(web.sort((x, y) => x - y), [...codes].sort((x, y) => x - y));
});

test('needsControl matches the control column of docs/protocol.md', () => {
  const doc = fs.readFileSync(path.join(__dirname, '../../docs/protocol.md'), 'utf8').split('\n');
  const want = [];
  for (const l of doc) {
    const m = l.match(/^\| 0x[0-9A-F]{2} \| ([A-Z0-9_]+) \|.*\| ([^|]*) \|\s*$/);
    if (m && /^(yes|from C: yes|control)/.test(m[2].trim())) want.push(m[1]);
  }
  assert.ok(want.length >= 19, 'rows found: ' + want.length);
  for (const n of want) assert.ok(O.needsControl(O.T[n], { on: true }), n + ' needs control');
});

test('TX_STATE decodes and the TX panel shows it (power-limit)', () => {
  const p = new Uint8Array([1, 0x83, 0xFF, 0x0F, 200, 0, 0xD2, 0x04, 243, 0, 7, 0, 141, 0, 0xCE, 0xFF, 0xE8, 0x35,
    0x60, 0x27, 0xAC, 0x08, 5, 6]);
  const f = O.decodePayload(O.T.TX_STATE, p);
  assert.deepEqual(f, { band: 1, pins: 0x83, dac1: 4095, dac2: 200, factor_x1000: 1234, fwd_dw: 243, rev_dw: 7, swr_x100: 141,
    pa_temp_x10: -50, supply_mv: 13800, tx_hz: 145500000, mode: 5, watt_limit: 6 });
  assert.deepEqual(Array.from(O.encodePayload(O.T.TX_STATE, f)), Array.from(p));
  assert.ok(O.RADIO_TYPES.has(O.T.TX_STATE));
  const rows = Object.fromEntries(O.txStateRows(f));
  assert.equal(rows.Path, 'VHF/UHF');
  assert.equal(rows.Pins, 'PB1 1, PA9 1');
  assert.equal(rows.DAC1, '4095, 200');
  assert.equal(rows['Power factor'], '1.234');
  assert.equal(rows.Forward, '24.3 W');
  assert.equal(rows.SWR, '1.41');
  assert.equal(rows.Supply, '13.80 V');
  assert.equal(rows['Watt limit'], '6 W');
  assert.equal(Object.fromEntries(O.txStateRows({ ...f, pins: 0, pa_temp_x10: -32768, watt_limit: 0 })).Pins, 'not set up');
  assert.equal(Object.fromEntries(O.txStateRows({ ...f, watt_limit: 0 }))['Watt limit'], 'not known'); // watt-protect: always on, 0 is no model row, never off
});

test('TX check refusals past the policy list have texts (tx-indicator)', () => {
  assert.equal(O.TX_CHECKS_MORE[16], 'no calibration loaded');
  assert.equal(O.TX_CHECKS_MORE[17], 'no settings loaded (store): restart');
  assert.equal(O.TX_CHECKS_MORE[33], 'SWR too high');            // 32 + TXPR_VSWR_HIGH
  assert.equal(O.TX_CHECKS_MORE[44], 'no SWR reading');          // 32 + TXPR_NO_SWR
  assert.equal(O.TX_CHECKS_MORE[45], 'TX values not known');     // 32 + TXPR_TX_NOT_KNOWN
  assert.equal(O.TX_CHECKS_MORE[46], 'TX path not known here');  // 32 + TXPR_TX_PATH_UNKNOWN
  assert.equal(O.TX_CHECKS_MORE[47], 'over the watt limit: lower the power or raise the watt limit'); // 32 + TXPR_WATT_HIGH (power-limit)
  assert.equal(O.TX_CHECKS_MORE[48], 'broadcast FM open');
  assert.equal(O.TX_CHECKS_MORE[53], 'Crypt can\'t seal this mode');
  assert.equal(O.TX_CHECKS_MORE[54], 'a TX switching step failed');   // tx-fix-2
  assert.equal(O.TX_CHECKS_MORE[55], 'a write at the last unkey failed: restart the radio'); // tx-carrier-2
  assert.equal(O.TX_CHECKS_MORE[67], 'FM path changes here: TX stopped');      // fix-318-3
  assert.equal(O.TX_CHECKS_MORE[68], 'FM IF path not known on this board');    // fix-318-4
  assert.equal(O.TX_CHECKS_MORE[56], 'TX IF not known'); // txif-import
  assert.equal(O.TX_CHECKS_MORE[70], 'this band keys in FM only for now'); // fix-333-2
  assert.equal(O.TX_CHECKS_MORE[71], 'split on: turn it off for the SWR sweep'); // fix-333-13 (review-333-5 L3): sweep-split
  assert.equal(O.TX_CHECKS_MORE[18], undefined);                 // 18: no reason named (17 is TXR_STORE since store-v2-fix-3)
});

// usb-control: the Mode row's choices, by number, as firmware/settings/settings.c o_mode (uk_mode)
test('RADIO_MODES: every decoder a client can pick, at its uk_mode number', () => {
  const O = require('../oproto.js');
  assert.equal(O.MODE_ROW, 0x1000 + 49);
  const c = require('fs').readFileSync(require('path').join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
  const m = c.match(/o_mode\[\] ST_BANK2 = \{([^}]*)\}/);
  assert.ok(m, 'o_mode in settings.c');
  const names = [...m[1].matchAll(/"([^"]*)"/g)].map(x => x[1]);
  // freedv-out: number 9 was FreeDV. This firmware names it "-"; the app keeps the name for older radios (strip.js goneRead)
  assert.deepEqual([names[9], O.RADIO_MODES[9]], ['-', 'FreeDV']);
  assert.deepEqual(names.slice(0, O.RADIO_MODES.length).map((n, i) => (i === 9 ? 'FreeDV' : n)), O.RADIO_MODES);
  for (const d of ['CW', 'RTTY', 'PSK31', 'Feld Hell', 'NavTex', 'DSC', 'APRS', 'FT8', 'FT4', 'JS8', 'Olivia', 'SSTV', 'WeFax']) assert.ok(O.RADIO_MODES.includes(d), d);
  assert.ok(c.includes('{ ST_KEY_NONE + 49, 4, ST_LIST, 0, A, 1, 0, 20, 1, "Mode"'), 'the Mode row at 0x1000 + 49');
});
