// The units of the program that holds the page (data-units): GPS's altitude and speed, a satellite's speed, and "Within"
// at the repeater list. By itself the page has km, m and km/h. Run: node --test web/test/units.test.js
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');

function page(files, more = {}) {
  const nodes = {}, seen = [];
  const mk = id => (nodes[id] = nodes[id] || { id, textContent: '', value: '', on: {}, kids: [], hidden: false, dataset: {},
    addEventListener(n, f) { this.on[n] = f; }, replaceChildren() { this.kids = []; }, append(...k) { this.kids.push(...k); }, appendChild(k) { this.kids.push(k); } });
  const root = { dataset: {} };
  const document = { documentElement: root, getElementById: mk, querySelectorAll: () => [], createElement: () => ({ textContent: '', dataset: {}, append() {} }) };
  const ctx = { document, console, TextEncoder, TextDecoder, localStorage: { getItem: () => null, setItem() {} }, MutationObserver: class { constructor(f) { this.f = f; } observe() { seen.push(this.f); } } };
  Object.assign(ctx, more); ctx.window = ctx; vm.createContext(ctx);
  mk('ch-rep-km').value = '50';
  for (const f of files) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx, { filename: f });
  return { $: mk, ctx, units(u) { root.dataset.units = u; seen.forEach(f => f()); } };
}

test('GPS: altitude and speed follow the units, and change while the position is open', async () => {
  const p = page(['oproto.js', 'lists.js', 'gps.js', 'gps-ui.js']), on = {};
  const s = { has: () => true, on: (n, f) => { on[n] = f; return s; }, subscribe: async () => {} };
  await p.ctx.pmrViews.connected(s);
  p.$('gps-pos').open = true;
  on.gps({ fix: 1, flags: 0x3F, sats: 9, lat_e7: 10000000, lon_e7: 20000000, alt_dm: 1000, speed_dkmh: 1000, course_dd: 0, year: 2026, month: 12, day: 29, utc_ms: 0, grid: 'JJ11' });
  const line = k => { const l = p.$('gps-pos-list').kids; return l[l.findIndex(e => e.textContent === k) + 1].textContent; };
  assert.deepEqual([line('Altitude'), line('Speed')], ['100.0 m', '100.0 km/h']);
  p.units('mi ft nm'); assert.deepEqual([line('Altitude'), line('Speed')], ['328 ft', '62.1 mph']);
  p.units('km ft nm'); assert.deepEqual([line('Altitude'), line('Speed')], ['328 ft', '100.0 km/h']);
  p.units('nm m'); assert.deepEqual([line('Altitude'), line('Speed')], ['100.0 m', '54.0 kn']);
});

test("a satellite's speed: km/s, or mi/s where miles are used", () => {
  const p = page(['lists.js']), L = p.ctx.PmrLists;
  assert.equal(L.kms(-6.5), '-6.500 km/s');
  p.units('mi ft nm'); assert.equal(L.kms(-6.5), '-4.039 mi/s');
  p.units('nm'); assert.equal(L.kms(-6.5), '-6.500 km/s');
  assert.match(fs.readFileSync(path.join(__dirname, '../sat-ui.js'), 'utf8'), /PmrLists\.kms\(m\.rate_mms \/ 1e6\)/);
});

test('Within: the unit is named, the distance filter gets km, and a typed number stays the same distance', () => {
  const p = page(['oproto.js', 'lists.js', 'repeaters-ui.js']);
  let km = null;
  const within = p.$('ch-rep-km'), unit = () => p.$('ch-rep-unit').textContent;
  const R = { plan: (r, w, o) => { km = o.km; throw new Error('enough'); }, parse: () => ({ reps: [1], errors: [], mapped: [] }) };
  const q = page(['oproto.js', 'lists.js', 'repeaters-ui.js'], { OprotoRepeaters: R, OprotoMem: {} });
  assert.equal(unit(), 'km');
  p.units('mi ft nm'); assert.equal(unit(), 'mi'); assert.equal(within.value, '50', 'nobody typed it: 50 of the new unit');
  within.value = '20'; within.on.input();
  p.units('km ft nm'); assert.deepEqual([unit(), within.value], ['km', '32.2']);
  p.units('mi ft nm'); assert.deepEqual([unit(), within.value], ['mi', '20'], 'and back, with nothing lost');
  // what the plan is asked for
  q.ctx.pmrChannels = { say() {}, work: () => [1], info: () => null, errors() {} };
  return (async () => {
    q.$('ch-rep-file').files = [{ name: 'a.csv', text: async () => '' }];
    await q.$('ch-rep-file').on.change();
    const ask = () => { q.$('ch-rep-show').on.click(); return Math.round(km * 10) / 10; };
    assert.equal(ask(), 50);
    q.units('mi ft nm'); assert.equal(ask(), 80.5);
    q.$('ch-rep-km').value = '10'; q.$('ch-rep-km').on.input(); assert.equal(ask(), 16.1);
    q.$('ch-rep-km').value = ''; q.$('ch-rep-km').on.input(); assert.equal(ask(), 0, 'empty: no filter, as before');
  })();
});
