'use strict';
// app-settings-rows: web/settings-table.js is made from firmware/settings/settings.c, and the demo lists every group and row of it.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const O = require('../oproto.js');
const Gen = require('../../tools/settings-table.js');
const Table = require('../settings-table.js');
const { DemoRadio } = require('../demo.js');

test('web/settings-table.js is up to date with settings.c (node tools/settings-table.js writes it again)', () => {
  assert.ok(Gen.upToDate(fs.readFileSync(Gen.OUT, 'utf8')), 'node tools/settings-table.js');
});

test('the drift check passes on a checkout with CRLF line endings (#77 round 4)', () => {
  const want = Gen.build();
  assert.ok(Gen.upToDate(want.replace(/\n/g, '\r\n'), want));
  assert.ok(!Gen.upToDate(want.replace('Brightness', 'Brightnes'), want), 'a real change still fails it');
});

test('fix-344-5: the rows whose range is live (settings.c row_lo, row_hi) are marked; a new one is marked, one the tool can\'t read fails', () => {
  const src = fs.readFileSync(require.resolve('../../firmware/settings/settings.c'), 'utf8');
  const hdr = fs.readFileSync(require.resolve('../../firmware/settings/settings.h'), 'utf8');
  const id = label => Table.rows.find(r => r[4] === label)[0], live = text => { const m = { exports: {} }; Function('module', 'globalThis', text)(m, {}); return m.exports.live.slice().sort(); };
  assert.deepEqual(Table.live.slice().sort(), [id('Tune power'), id('Point step')].sort());
  const at = 'row == ST_R_PT_STEP ?';
  assert.equal(src.split(at).length, 2, 'row_hi has its Point step case');
  assert.deepEqual(live(Gen.generate(src.replace(at, '(row == ST_R_PT_STEP || ST_R_MIC_GAIN == row) ?'), hdr)), [id('Tune power'), id('Point step'), id('Mic gain')].sort(), 'a new case is marked');
  assert.throws(() => Gen.generate(src.replace(at, 'row >= ST_R_PT_STEP ?'), hdr), /live range/, 'a row test other than == fails');
  assert.throws(() => Gen.generate(src.replace(at, 'r->key == 3 ?'), hdr), /live range/, 'a range by another field fails');
  assert.throws(() => Gen.generate(src.replace('row_lo(row, &st_table[row])', 'other_lo(row, &st_table[row])'), hdr), /live range/, 'st_lo by another function fails');
});

test('the demo has every group and row of settings.c, with the radio\'s ids, kinds, flags, labels and ranges', () => {
  const src = fs.readFileSync(require.resolve('../../firmware/settings/settings.c'), 'utf8');
  const entries = (src.match(/^\s*\{\s*(?:ST_KEY_NONE \+ \d+|\d+),\s*\d+,\s*ST_[A-Z]+,/gm) || []).length;
  assert.ok(Table.rows.length > 200 && Table.rows.length <= entries, 'rows ' + Table.rows.length + ' of ' + entries + ' entries (PMR-171 only)');
  const r = new DemoRadio({}), menu = new Map(r.menu.map(m => [m.item, m]));
  for (const [id, name] of Table.groups) assert.equal(menu.get(id).label, name);
  for (const [id, parent, kind, flags, label, lo, hi] of Table.rows) {
    const m = menu.get(id);
    assert.ok(m, 'row ' + label);
    assert.deepEqual([m.parent, m.kind, m.flags, m.label], [parent, kind, flags, label]);
    if (kind >= 1 && kind <= 3) assert.ok(m.min === lo && m.max === hi && m.value >= lo && m.value <= hi, label);
  }
  assert.ok(Table.rows.filter(x => x[3] & O.MF.TX).length > 10, 'the TX rows keep their TX flag');
});
