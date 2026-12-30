// The lines web/iq.js makes of a file of IQ payloads (912 bytes each), for fine_tests.rs to compare its own with:
//   node fine_lines.js FILE OUT per a n v
// OUT: for each line f64 number, f64 noise, then n f32 dB.
'use strict';
const fs = require('fs'), path = require('path'), { make } = require(path.join(__dirname, '../../../web/iq.js'));
const [, , file, to, per, a, n, v] = process.argv, raw = fs.readFileSync(file), out = [];
const s = new (make().Sharp)(l => { if (l.live) out.push(Buffer.from(new Float64Array([l.q, l.noise[0]]).buffer), Buffer.from(l.db.buffer)); });
for (let o = 0, first = true; o + 912 <= raw.length; o += 912, first = false) {
  const p = raw.subarray(o, o + 912);
  s.iq({ counter: p.readUInt16LE(0), format: p[2], centre_hz: p.readUInt32LE(4), body: p.subarray(8) });
  if (first) s.view({ key: 1, v: +v, per: +per, a: +a, n: +n, h: 0 });
  while (s.run(1e9));
}
fs.writeFileSync(to, Buffer.concat(out));
