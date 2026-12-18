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
