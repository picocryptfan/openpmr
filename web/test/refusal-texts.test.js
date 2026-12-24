'use strict';
// refusal-texts: the app has a text for every refusal code the protocol table (docs/protocol.md, PTT_STATE's third
// byte) lists, so a refused key-up tells the user why. A code with no text shows its number.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');

// the rows of a refusal table's text: the parentheses taken out (they nest), split at ", ", "; " and ". " (a row may
// follow a full stop), each piece's leading "n" or "n-m" and the words after it; [{ code, text }]
function parseCodes(table) {
  let t = '', depth = 0;
  for (const ch of table) {
    if (ch === '(') depth++;
    else if (ch === ')') depth--;
    else if (depth === 0) t += ch;
  }
  const rows = [];
  for (const piece of t.split(/[,;.] /)) {
    const m = /^(\d+)(?:-(\d+))? ([A-Za-z].*)$/s.exec(piece.trim());
    if (!m) continue;
    for (let c = +m[1]; c <= +(m[2] || m[1]); c++) rows.push({ code: c, text: m[3].replace(/[.:]$/, '').trim() });
  }
  return rows;
}

// the protocol table: docs/protocol.md from "1-16 the TX policy's" to "A key-up refused from any source"
function protocolCodes() {
  const doc = fs.readFileSync(path.join(__dirname, '../../docs/protocol.md'), 'utf8');
  const a = doc.indexOf("1-16 the TX policy's");
  const b = doc.indexOf('A key-up refused from any source', a);
  assert.ok(a > 0 && b > a, 'the TX refusal table in docs/protocol.md');
  return parseCodes(doc.slice(a, b));
}

test('refusal texts: the table parser reads ranges, nested parentheses and a row after a full stop', () => {
  const rows = parseCodes("1-3 the policy's (`x` (a, 9 b)), 17 none named; 33 SWR too high, or more, " +
    '60 CW practice on, 63 tuner relays not known. 66 the duty budget spent. ');
  assert.deepEqual(rows.map(r => r.code), [1, 2, 3, 17, 33, 60, 63, 66]);
  assert.equal(rows.find(r => r.code === 17).text, 'none named');
  assert.equal(rows.find(r => r.code === 66).text, 'the duty budget spent');
  assert.deepEqual(parseCodes('known. 66 the duty').map(r => r.code), [66]);
});

test('refusal texts: every code in the protocol table has a text', () => {
  const rows = protocolCodes();
  const codes = rows.map(r => r.code);
  // the parse found the table: the policy's, the protection's and the other refusals
  for (const c of [1, 16, 17, 33, 47, 48, 56, 57, 60, 61, 62]) assert.ok(codes.includes(c), 'parsed ' + c);
  // a code whose row says "none named" has no text on purpose; every other code needs one
  const missing = rows.filter(r => r.text !== 'none named' && !O.TX_CHECKS[r.code] && !O.TX_CHECKS_MORE[r.code])
    .map(r => r.code);
  assert.deepEqual(missing, [], 'codes with no text: ' + missing.join(', '));
});

test('refusal texts: the codes the open pull requests add have a text (63 #255, 64 #251, 65 #283, 66 #299)', () => {
  for (let c = 63; c <= 66; c++) assert.ok(O.TX_CHECKS_MORE[c], 'text for ' + c);
  assert.equal(O.txCheckText(73), 'the PTT command came too late: press again');   // #376
});

test('refusal texts: a code with no text shows its number', () => {
  assert.match(O.txCheckText(75), /^FreeDV 700D is shut: turn off /);   // #382
  assert.equal(O.txCheckText(2), 'TX lock on');
  assert.equal(O.txCheckText(57), O.TX_CHECKS_MORE[57]);
  assert.equal(O.txCheckText(200), 'check 200');
});
