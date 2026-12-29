'use strict';
// The app's joiner (js8.js, Joiner) against the radio's: fixtures/js8-joins.json holds 300 made-up crowds, 2 to 7 stations
// a few Hz apart in each submode, with frames lost and some over midnight, and every message the radio's joiner makes of
// them: `firmware/build/test_js8 --joins` writes it, and test_js8 fails when that joiner would make anything else. And JS8Call's check characters, on JS8Call's own frames.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const J = require('../js8.js');
const words = J.wordList(require('../js8-words.js'));
const { frames, crowds } = JSON.parse(fs.readFileSync(path.join(__dirname, 'fixtures', 'js8-joins.json'), 'utf8'));

const line = ([text, bits, hz, dt_cs]) => ({ snr: -5, text, bits, hz, dt_cs });
const msg = (sub, [, slot, hz, lost, from, text, cmd]) => ({ sub, slot, hz, flags: lost ? O.Js8Flag.LOST : 0, snr: -5, cmd, num: 0, from, to: '', grid: '', text });

test('the app finds the parts of every message the radio joins, and they say what the radio does', () => {
  let found = 0, lost = 0, twins = 0, wrong = [];
  for (const c of crowds) {
    const j = new J.Joiner(), key = m => m[1] + ' ' + m[2];
    c.slots.forEach(([slot, ...lines], i) => {
      j.add({ sub: c.sub, slot, flags: O.FT8_LAST, lines: lines.map(([f, hz, dt]) => line([...frames[f], hz, dt])) });
      for (const m of c.msgs.filter(x => x[0] === i)) {
        if (c.msgs.filter(x => key(x) === key(m)).length > 1) continue;   // two that nothing tells apart
        // nor one beside another at its place that has no callsign, which the radio never tells: its own text stands
        if (j.done.filter(o => o.slot === m[1] && o.from === m[2]).length > 1) { twins++; continue; }
        const f = msg(c.sub, m), parts = j.take(f), text = parts && J.whole(parts, f, words);
        if (text !== f.text) wrong.push([c.sub, m, text]);
        found++; lost += m[3];
      }
    });
  }
  assert.deepEqual(wrong, []);
  assert.ok(twins <= 2, twins + ' beside one the radio never told');
  assert.ok(found >= 1000 && lost >= 300, found + ' messages, ' + lost + ' of them marked lost');
});

test('lists of the four speeds in turn: each speed joins as it does alone', () => {
  const picked = [0, 1, 2, 3].map(sub => crowds.filter(c => c.sub === sub).slice(0, 25));
  let found = 0;
  const wrong = [];
  for (let n = 0; n < 25; n++) {
    const together = new J.Joiner(), set = picked.map(p => p[n]), alone = set.map(() => new J.Joiner());
    for (let i = 0; i < Math.max(...set.map(c => c.slots.length)); i++) for (const [k, c] of set.entries()) {
      if (!c.slots[i]) continue;
      const [slot, ...lines] = c.slots[i], list = { sub: c.sub, slot, flags: O.FT8_LAST, lines: lines.map(([f, hz, dt]) => line([...frames[f], hz, dt])) };
      together.add(list); alone[k].add(list);
      for (const m of c.msgs.filter(x => x[0] === i)) {
        const a = alone[k].take(msg(c.sub, m)), b = together.take(msg(c.sub, m));
        if (JSON.stringify(a) !== JSON.stringify(b)) wrong.push([n, c.sub, m[1], m[2]]);
        found += b !== null;
      }
    }
  }
  assert.deepEqual(wrong, []);
  assert.ok(found > 200, found + ' messages');
});

test('with all 30 places taken no speed pushes another out, as on the radio, and text without a name nobody with one', () => {
  const lists = (j, sub, slot, lines) => j.add({ sub, slot, flags: O.FT8_LAST, lines: lines.map(l => line(l)) });
  const opens = f => { const j = new J.Joiner(); lists(j, 0, 40, [[f[0], f[1], 1000, 0]]); return j.open.length === 1 && j.open[0]; };
  const begins = frames.find(f => f[1] === 1 && opens(f).named), text = frames.find(f => f[1] === 4 && opens(f));
  assert.ok(begins && text, 'a first frame with names, and one of text');
  const j = new J.Joiner(), count = sub => j.open.filter(o => o.sub === sub).length;
  for (const [sub, slot] of [[3, 10], [1, 50], [2, 80]]) lists(j, sub, slot, [[...begins, 1000, 0]]);   // these ended before 600 s
  lists(j, 0, 40, Array.from({ length: 27 }, (_, i) => [...begins, 300 + 90 * i, 0]));                   // and these after
  assert.equal(j.open.length, 30);
  lists(j, 0, 41, [[text[0], 4, 2900, 0]]);
  lists(j, 0, 41, [[text[0], 5, 2900, 0]]);
  assert.deepEqual([j.open.length, j.done.length], [30, 0]);
  lists(j, 0, 41, [[...begins, 2900, 0]]);
  assert.deepEqual([0, 1, 2, 3].map(count), [27, 1, 1, 1]);
  assert.deepEqual(j.done.map(o => o.sub), [0]);
});

test('two frames that are not first ones, near each other in one slot, are kept as lost and never throw', () => {
  const j = new J.Joiner(), list = (slot, lines) => ({ sub: 0, slot, flags: O.FT8_LAST, lines: lines.map(line) });
  j.add(list(10, [['UETTI1++++++', 4, 1000, 0], ['VNvJ++++++++', 4, 1003, 0]]));
  for (let s = 11; s < 16; s++) j.add(list(s, []));
  const p = j.take({ sub: 0, slot: 10, hz: 1000 });
  assert.deepEqual(p, ['...'], 'neither frame can be told to be its own');
  assert.equal(j.open.length, 0);
});

test("a message longer than the radio keeps ends on its mark, and the app shows it whole", () => {
  const parts = [], n = words.n, at = [];
  for (let i = 0; at.length < 40 && i < n; i++) if (/^[A-Z]{5}$/.test(words.word(i))) at.push(i);
  for (const i of at) parts.push({ i, sep: true });
  const text = at.map(i => words.word(i) + ' ').join('');   // 240 characters
  for (const cut of [text.slice(0, 156) + '...', text.slice(0, 159)]) assert.equal(J.whole(parts, M(17, cut), words), text, cut.slice(-8));
  assert.equal(J.whole(parts, M(17, text.slice(0, 120) + '...'), words), null, 'a mark where nothing was cut is not of these words');
  assert.equal(J.whole(parts, M(17, text.slice(0, 150) + 'WRONG ...'), words), null, 'nor are other words');
});

// JS8Call's own frames and what it reads back (tools/js8/msg_ref.py)
const CMD = { MSG: 9, 'MSG TO:': 10, QUERY: 11, 'QUERY CALL': 13, CMD: 24, INFO: 17, GRID: 15 };
const checked = fs.readFileSync(path.join(__dirname, '../../firmware/test/data/js8_checked.txt'), 'utf8').trim().split('\n').map(l => l.split('|'));
const partsOf = (sub, frames) => {
  const j = new J.Joiner();
  frames.split(' ').forEach((w, i) => j.add({ sub, slot: 10 + i, flags: O.FT8_LAST, lines: [line([w.slice(0, 12), Number(w.slice(13)), 1000, 0])] }));
  return j.take({ sub, slot: 10, hz: 1000 });
};
const M = (cmd, text, flags) => ({ sub: 0, slot: 10, hz: 1000, flags: flags || 0, snr: -5, cmd, num: 0, from: '', to: '', grid: '', text });

test('the check characters JS8Call sends come off, whether the radio took them off or could not check them', () => {
  let n = 0;
  for (const [sub, , , frames, cmd, text] of checked) {
    const v = CMD[cmd.trim()];
    if (v === undefined || !text) continue;
    const parts = partsOf(sub === '4' ? 3 : Number(sub), frames), said = {};
    assert.equal(J.whole(parts, M(v, text), words, said), text, 'the radio checked it: ' + text);
    if (v !== CMD.INFO && v !== CMD.GRID) {
      const first = text.split(' ')[0], blank = '?' + text.slice(first.length) + ' ' + J.checkOf(text, true);
      if (/^[A-Z]+$/.test(first) && parts[0].huff === undefined && words.word(parts[0].i) === first) {
        assert.equal(J.whole(parts, M(v, blank), words, said), text, 'the radio had a "?" in it: ' + blank);
        n++;
      }
    }
    assert.equal(said.damaged, undefined);
  }
  assert.ok(n >= 5, n + ' with a word the radio does not hold');
});

test('a wrong check character marks a message the radio could not check as damaged, and its text stays whole', () => {
  const [, , , frames, , text] = checked[0], parts = partsOf(0, frames), said = {};
  const sum = J.checkOf(text, true), as = text + ' ' + sum;
  assert.equal(J.whole(parts, M(9, as), words, said), text);
  // INFO has none: the same words stay as they are
  assert.equal(J.whole(parts, M(17, as), words, said), as);
  assert.equal(said.damaged, undefined);
  // the last three belong to another text
  const other = partsOf(0, checked[1][3]), mixed = parts.slice(0, 3).concat(other.slice(-2));
  const shown = mixed.map(x => (x.huff !== undefined ? '' : words.word(x.i) + (x.sep ? ' ' : ''))).join('');
  assert.ok(!mixed.some(x => x.huff !== undefined), 'word codes only');
  assert.equal(J.whole(mixed, M(9, shown), words, said), shown);
  assert.equal(said.damaged, true);
  // a message the radio marked already is left as heard
  const left = {};
  assert.equal(J.whole(parts, M(9, as, O.Js8Flag.LOST), words, left), as);
  assert.equal(left.damaged, undefined);
});
