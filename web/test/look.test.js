'use strict';
// The looks (web/look.js): one table, every row with the same names, readable, and red kept apart.
const test = require('node:test'), assert = require('node:assert/strict'), fs = require('node:fs'), path = require('node:path');
const { LOOKS, COLOURS, idOf, css, wear } = require('../look.js');
const { lab, ramp } = require('../fall.js');

const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));
const lum = h => { const f = rgb(h).map(v => ((v /= 255) <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4)); return 0.2126 * f[0] + 0.7152 * f[1] + 0.0722 * f[2]; };
const contrast = (a, b) => { const [x, y] = [lum(a), lum(b)]; return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); };
const hue = h => { const [, a, b] = lab(h); return (Math.atan2(b, a) * 180 / Math.PI + 360) % 360; };
const apart = (a, b) => { const d = Math.abs(hue(a) - hue(b)) % 360; return Math.min(d, 360 - d); };
const each = f => { for (const [id, l] of Object.entries(LOOKS)) f(id, l); };

test('every look has the same names, each a colour', () => {
  const names = l => [Object.keys(l.page).sort(), Object.keys(l.frame).sort(), Object.keys(l.fall).sort()];
  each((id, l) => {
    assert.deepEqual(names(l), names(LOOKS.day), id);
    for (const v of [...Object.values(l.page), ...Object.values(l.frame), ...Object.values(l.fall).filter(x => typeof x === 'string'), ...l.fall.ramp.map(s => s[1])]) assert.match(v, /^#[0-9A-F]{6}([0-9A-F]{2})?$/, id + ' ' + v);
  });
});

test('text stands 4.5 to 1 or more on everything it is put on, in every look', () => {
  each((id, { page: p, frame, fall }) => {
    const pairs = [['on-fill on fill', p['on-fill'], p.fill], ['on-key on key', p['on-key'], p.key], ['white on alarm', '#FFFFFF', p.alarm], ['the count on caution', '#1A1206', p.caution], ['the dB words', fall.words, fall.ground],
      ['frame on-fill', frame['on-fill'], frame.fill]];
    for (const t of ['ink', 'ink2', 'off', 'alarm-ink', 'caution-ink', 'info', 'live']) for (const on of ['sheet', 'field', 'tray', 'wash']) pairs.push([t + ' on ' + on, p[t], p[on]]);
    for (const t of ['ink', 'ink2', 'off']) pairs.push(['frame ' + t, frame[t], p.frame]);
    for (const [what, a, b] of pairs) assert.ok(contrast(a, b) >= 4.5, id + ': ' + what + ' is ' + contrast(a, b).toFixed(2));
    assert.ok(contrast(fall.trace, fall.ground) >= 3 && contrast(fall.tune, fall.ground) >= 3, id + ': the trace and the tuning line are seen');
  });
});

test('a stronger signal is always further from the ground, so the waterfall reads without colour', () => {
  each((id, { fall }) => {
    const by = new Uint8Array(ramp(fall.ramp).buffer), l = []; for (let i = 0; i < 256; i += 5) l.push(lab('#' + [0, 1, 2].map(c => by[i * 4 + c].toString(16).padStart(2, '0')).join(''))[0]);
    const way = Math.sign(l[l.length - 1] - l[0]); for (let i = 1; i < l.length; i++) assert.ok((l[i] - l[i - 1]) * way > -0.002, id + ' at ' + i);
    assert.ok(Math.abs(l[l.length - 1] - l[0]) > 0.7, id + ': the whole way from ground to the strongest');
    assert.ok(Math.abs(l[15] - l[0]) > 0.15, id + ': a signal just over the noise already stands off the ground');
    assert.equal(fall.ramp[0][1], fall.ground, id + ': nothing heard is the ground');
  });
});

test('red is sending or distress: nothing else in a look comes near it', () => {
  each((id, { page: p, frame, fall }) => {
    for (const red of [p.alarm, p['alarm-ink']]) for (const [what, c] of [['fill', p.fill], ['key', p.key], ['on-key', p['on-key']], ['edge', p.edge], ['info', p.info], ['caution', p.caution], ['frame fill', frame.fill], ['tune', fall.tune], ['pass', fall.pass], ...fall.ramp.slice(2).map((s, i) => ['ramp ' + i, s[1]])]) {
      const [, a, b] = lab(c); if (Math.hypot(a, b) < 0.03) continue;   // no colour to speak of
      assert.ok(apart(red, c) >= 25, id + ': ' + what + ' ' + c + ' is ' + apart(red, c).toFixed(0) + ' degrees from ' + red);
    }
  });
});

test('orange trim is the radio\'s own screen', () => {
  const h = fs.readFileSync(path.join(__dirname, '..', '..', 'firmware', 'mainview', 'mainview.h'), 'utf8'), c = fs.readFileSync(path.join(__dirname, '..', '..', 'firmware', 'mainview', 'mainview.c'), 'utf8');
  const mv = n => '#' + new RegExp('MV_' + n + ' = 0x([0-9a-f]{6})').exec(h)[1].toUpperCase(), { page: p, fall } = LOOKS.trim;
  assert.deepEqual([p.sheet, p.tray, p.field, p.ink, p.rule, p.fill, p.edge, p['on-fill'], p['alarm-ink'], p.live, p.caution], ['BG', 'STRIP', 'PANEL', 'FG', 'FAINT', 'AMB', 'AMBD', 'INK', 'RED', 'BAT_GREEN_RGB', 'BAT_YELLOW_RGB'].map(mv));
  const pal = [.../\.pal = \{([^;]*)\},\n/.exec(c)[1].matchAll(/0x([0-9a-f]{6})/g)].map(m => '#' + m[1].toUpperCase()), mine = fall.ramp.map(s => s[1]);
  for (const x of pal) assert.ok(mine.includes(x), 'the waterfall has ' + x);
});

test('the table makes the style sheet', () => {
  const s = css();
  for (const d of ['day', 'night']) for (const [c] of COLOURS) {
    const l = LOOKS[idOf(d, c)], at = ':root[data-look=' + d + ']' + (c === 'blue' ? '' : '[data-colour=' + c + ']');
    assert.equal(l.scheme, d === 'day' ? 'light' : 'dark', c + ' in both'); assert.ok(s.includes(at + ' { color-scheme:' + l.scheme)); assert.ok(s.includes('--on-fill:' + l.page['on-fill']));
  }
  assert.equal(Object.keys(LOOKS).length, 2 * COLOURS.length, 'no row that can\'t be chosen');
  assert.deepEqual(COLOURS.map(c => c[1]), ['Blue', 'Orange', 'Grey', 'Grey and orange'], 'the radio\'s names');
});

test('Dark or Light and Colour are kept, and a page that holds this one is followed', () => {
  const page = (kept, look) => {
    const el = { dataset: look ? { look } : {} }, seen = [], win = { matchMedia: () => ({ matches: true }), localStorage: { getItem: k => kept[k] || null, setItem: (k, v) => { kept[k] = v; } },
      MutationObserver: class { constructor(f) { seen.push(f); } observe() {} } };
    return { el, kept, w: wear({ documentElement: el }, win), set: v => { el.dataset.look = v; for (const f of seen) f(); } };
  };
  const p = page({}); assert.deepEqual(p.el.dataset, { look: 'night', colour: 'blue' });
  p.w.setTheme('light'); p.w.setColour('orange'); assert.deepEqual(p.el.dataset, { look: 'day', colour: 'orange' }); assert.equal(p.w.now(), LOOKS['day-orange']);
  assert.deepEqual(page(p.kept).el.dataset, { look: 'day', colour: 'orange' }, 'the next start');
  assert.deepEqual(page({ theme: 'purple', colour: 'x' }).el.dataset, { look: 'night', colour: 'blue' }, 'a value from elsewhere is left out');
  p.set('night'); assert.equal(p.w.held(), true); p.w.setTheme('light'); assert.deepEqual(p.el.dataset, { look: 'night', colour: 'orange', held: 'on' }, 'held: the holder says which, the colour is the person\'s');
  const q = page({ theme: 'light' }, 'night'); assert.deepEqual(q.el.dataset, { look: 'night', colour: 'blue', held: 'on' }); q.set('day'); assert.equal(q.w.now(), LOOKS.day);
});
