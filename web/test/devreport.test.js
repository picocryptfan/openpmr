/* The report for the developers (devreport.js): DIAG sections 0 to 2 as a file, and what never goes in it. */
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const R = require('../devreport.js');
const { T } = O;

const w = list => { const b = new Uint8Array(4 * list.length), d = new DataView(b.buffer); list.forEach((x, i) => d.setUint32(4 * i, x >>> 0, true)); return b; };
const DIAG = Array.from({ length: 23 }, (_, i) => i ? 0x100 + i : 0x44494147);
// tx_hz 14.254321 MHz; dac, factor and scales (words 8 to 10) come from this radio's own calibration
const TXL = [0x54584C34, 7, 14254321, 3000, 5200, 90, 130, 9, 0xCA11AB1E, 0xCA11AB1F, 0xCA11AB20, 0x0500, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10];
const SECTIONS = { 0: [0x01000000, 61000, 2, 0xFA17FA17, 0x08031234, 0x08035678, 1, 2, 3, 3, ...DIAG], 1: TXL, 2: [1, 2, 0, 0, 4, 1200, 0, 5, 0, 1] };

function radio(over) {
  return Object.assign({
    connected: true, asked: [], radio: { major: 1, minor: 6, model: 6, variant: 0, release: 'dev-1234abcd', caps: 0, caps2: O.Cap2.DIAG },
    has2(c) { return !!((this.radio.caps2 || 0) & c); },
    async request(type, f, replies) {
      this.asked.push([type, f.section]);
      assert.deepEqual(replies, [T.DIAG]);
      return O.decodePayload(T.DIAG, O.encodePayload(T.DIAG, { section: f.section, arg: 0, data: w(SECTIONS[f.section]) }));
    },
  }, over);
}

test('sections 0 to 2, never a sector', async () => {
  const s = radio();
  const r = await R.collect(s, new Date(Date.UTC(2026, 11, 23, 4, 5, 6)));
  assert.deepEqual(s.asked, [[T.DIAG_GET, 0], [T.DIAG_GET, 1], [T.DIAG_GET, 2]]);
  assert.equal(r.name, 'openpmr-report-20261223-040506.json');
  const j = JSON.parse(r.text);
  assert.equal(j.firmware, 'dev-1234abcd');
  assert.equal(j.start.uptime_ms, 61000);
  assert.equal(j.start.fault_pc, '0x08031234');
  assert.equal(j.last_keyup.keyups, 7);
  assert.equal(j.settings_store.slots, '0x000004b0');
  assert.equal(j.counters.length, 23);
});

test('no calibration, no exact frequency, nothing it has no name for', async () => {
  const s = radio();
  SECTIONS[1].push(0xDEADBEEF); SECTIONS[2].push(0xDEADBEEF); SECTIONS[0].push(0xDEADBEEF);
  s.radio.name = 'VE1ABC';
  const r = await R.collect(s, new Date(0));
  SECTIONS[1].pop(); SECTIONS[2].pop(); SECTIONS[0].pop();
  assert.equal(JSON.parse(r.text).last_keyup.tx_mhz, 14);
  for (const no of ['ca11ab', '14254321', 'd97ff1', 'deadbeef', 'VE1ABC', String(0xCA11AB1E), String(0xDEADBEEF)]) assert.ok(!r.text.toLowerCase().includes(no.toLowerCase()), no);
});

test('an older radio: the page says so and asks nothing', async () => {
  const s = radio({ radio: { major: 1, minor: 6, model: 6, variant: 0, caps: 0 } });
  assert.equal(R.why(s), R.OLD);
  await assert.rejects(R.collect(s, new Date(0)), new RegExp('older'));
  assert.deepEqual(s.asked, []);
  assert.equal(R.why({ connected: false }), R.OFF);
  assert.equal(R.why(radio()), '');
});

test('a radio that adds words to a section, or sends fewer, still gives a report', async () => {
  const s = radio();
  const keep = SECTIONS[2];
  SECTIONS[2] = keep.slice(0, 4);
  const j = JSON.parse((await R.collect(s, new Date(0))).text);
  SECTIONS[2] = keep;
  assert.ok(!('slots' in j.settings_store));
});

test('the second capability word: absent from an older radio, read when there', () => {
  const p = O.encodePayload(T.HELLO_ACK, { major: 1, minor: 6, max_payload: 1024, model: 6, variant: 0, caps: 1, access: 0, release: 'dev', caps2: 1 });
  assert.equal(O.decodePayload(T.HELLO_ACK, p).caps2, 1);
  assert.equal(O.decodePayload(T.HELLO_ACK, p.subarray(0, p.length - 4)).caps2, undefined);
});

test('the page has the button, says what is in the file, and loads the script', () => {
  const html = fs.readFileSync(path.join(__dirname, '../index.html'), 'utf8');
  const at = html.indexOf('id="connection"'), end = html.indexOf('data-view="radio/update"');
  const part = html.slice(at, end);
  assert.match(part, /id="report-save"[^>]*>Save a report for the developers</);
  assert.match(part, /no calibration, callsign, position or keys/);
  assert.ok(html.includes('<script src="devreport.js"></script>'));
});
