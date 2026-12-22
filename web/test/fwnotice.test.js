'use strict';
// web/fwnotice.js: the new-firmware notice's order of release names, once a day at most, testing against stable,
// newer, same and older, no network and a refusal (nothing shown), the setting off, a hidden release staying hidden,
// and a radio that gives no release name (the name this app last wrote, said as such).
const test = require('node:test');
const assert = require('node:assert/strict');
const N = require('../fwnotice.js');
const L = require('../fwlib.js');

const DAY = N.DAY, T0 = Date.parse('2026-12-22T12:00:00Z');
function store() {
  const m = new Map();
  return { getItem: k => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: k => m.delete(k), m };
}
const rel = (tag, channel, time) => ({ tag, name: 'OpenPMR ' + tag.slice(1) + ' (' + channel + ')', channel,
  time: Date.parse(time), link: 'https://github.com/picocryptfan/openpmr/releases/tag/' + tag });
// a fake of fwlib's listReleases: counts its calls, answers what it's given or throws it
function lister(answer) {
  const f = async () => { f.calls++; if (answer instanceof Error) throw answer; return answer; };
  f.calls = 0;
  return f;
}
const GH = { testing: rel('v1.0-beta1-test.13', 'testing', '2026-12-21T00:00:00Z'), stable: null };
const run = (s, list, release, now = T0) => N.check({ storage: s, fx: null, token: '', now, release, list });

test('compare: test builds by number, below the name they lead to; dev builds have no order', () => {
  assert.equal(N.compare('1.0-beta1-test.13', '1.0-beta1-test.12'), 1);
  assert.equal(N.compare('v1.0-beta1-test.9', '1.0-beta1-test.10'), -1);
  assert.equal(N.compare('v1.0-beta1-test.12', '1.0-beta1-test.12'), 0);
  assert.equal(N.compare('1.0-beta1', '1.0-beta1-test.12'), 1);
  assert.equal(N.compare('1.0-beta2', '1.0-beta1'), 1);
  assert.equal(N.compare('1.0-beta10', '1.0-beta9'), 1);
  assert.equal(N.compare('1.0', '1.0-rc1'), 1);
  assert.equal(N.compare('1.0-rc1', '1.0-beta2'), 1);
  assert.equal(N.compare('1.1', '1.0.9'), 1);
  assert.equal(N.compare('dev-845abc2b', '1.0-beta1'), null);
  assert.equal(N.compare('1.0', ''), null);
});

test('newer, same and older: only a newer release shows, with both names', async () => {
  const testing = () => { const s = store(); N.setChannel(s, 'testing'); return s; };
  const n = await run(testing(), lister(GH), '1.0-beta1-test.12');
  assert.ok(n, 'newer');
  assert.equal(n.text, 'OpenPMR 1.0-beta1-test.13 (testing) is out; this radio has 1.0-beta1-test.12.');
  assert.equal(n.tag, 'v1.0-beta1-test.13');
  assert.match(n.link, /^https:\/\/github\.com\/picocryptfan\/openpmr\/releases\/tag\//);
  assert.equal(await run(testing(), lister(GH), '1.0-beta1-test.13'), null, 'same');
  assert.equal(await run(testing(), lister(GH), '1.0-beta1-test.14'), null, 'older');
  assert.equal(await run(testing(), lister(GH), '1.0-beta1'), null, 'older: the release the tests lead to');
});

test('stable by default, testing when picked; testing also counts a newer stable', async () => {
  const both = { testing: rel('v1.0-beta2-test.3', 'testing', '2026-12-21T00:00:00Z'), stable: rel('v1.0-beta1', 'stable', '2026-12-10T00:00:00Z') };
  let s = store();
  assert.equal(N.channel(s), 'stable');
  let n = await run(s, lister(both), '1.0-beta1-test.12');
  assert.equal(n.text, 'OpenPMR 1.0-beta1 (stable) is out; this radio has 1.0-beta1-test.12.');
  N.setChannel(s, 'testing');
  n = await run(s, lister(both), '1.0-beta1-test.12');
  assert.equal(n.tag, 'v1.0-beta2-test.3');
  // a stable newer than the newest testing build is the one a tester hears of
  const ahead = { testing: rel('v1.0-beta1-test.13', 'testing', '2026-12-01T00:00:00Z'), stable: rel('v1.0-beta1', 'stable', '2026-12-10T00:00:00Z') };
  s = store(); N.setChannel(s, 'testing');
  n = await run(s, lister(ahead), '1.0-beta1-test.12');
  assert.equal(n.tag, 'v1.0-beta1');
  // only testing out, channel stable: nothing
  assert.equal(await run(store(), lister(GH), '1.0-beta1-test.12'), null);
});

test('once a day at most: a reconnect the same day asks nothing and still shows; the next day asks again', async () => {
  const s = store(); N.setChannel(s, 'testing');
  const list = lister(GH);
  assert.ok(await run(s, list, '1.0-beta1-test.12', T0));
  assert.ok(await run(s, list, '1.0-beta1-test.12', T0 + DAY - 1));
  assert.equal(list.calls, 1);
  assert.ok(await run(s, list, '1.0-beta1-test.12', T0 + DAY));
  assert.equal(list.calls, 2);
  // a clock set back asks again rather than waiting
  await run(s, list, '1.0-beta1-test.12', T0 - 1000);
  assert.equal(list.calls, 3);
});

test('no network: nothing shown, and the next connect may ask again', async () => {
  const s = store(); N.setChannel(s, 'testing');
  const off = lister(new L.GitHubError('GitHub didn\'t answer for the list of releases: check the internet connection.'));
  assert.equal(await run(s, off, '1.0-beta1-test.12'), null);
  assert.equal(await run(s, off, '1.0-beta1-test.12', T0 + 60000), null);
  assert.equal(off.calls, 2);
  const on = lister(GH);
  assert.ok(await run(s, on, '1.0-beta1-test.12', T0 + 120000));
});

test('refused (its hourly limit): nothing shown, and that counts as the day\'s ask', async () => {
  const s = store(); N.setChannel(s, 'testing');
  const no = lister(new L.GitHubError('GitHub is turning this computer away for now.', { status: 403 }));
  assert.equal(await run(s, no, '1.0-beta1-test.12'), null);
  assert.equal(await run(s, no, '1.0-beta1-test.12', T0 + 3600000), null);
  assert.equal(no.calls, 1);
  const thrown = lister(new TypeError('anything'));   // any other failure: nothing shown either
  assert.equal(await run(store(), thrown, '1.0-beta1-test.12'), null);
});

test('setting off: GitHub is not asked and nothing shows; on again, it shows', async () => {
  const s = store(); N.setChannel(s, 'testing');
  assert.equal(N.isOn(s), true, 'on by default');
  N.setOn(s, false);
  const list = lister(GH);
  assert.equal(await run(s, list, '1.0-beta1-test.12'), null);
  assert.equal(list.calls, 0);
  N.setOn(s, true);
  assert.ok(await run(s, list, '1.0-beta1-test.12'));
});

test('a hidden release stays hidden, across days; a newer one shows', async () => {
  const s = store(); N.setChannel(s, 'testing');
  const n = await run(s, lister(GH), '1.0-beta1-test.12');
  N.hide(s, n.tag);
  assert.equal(await run(s, lister(GH), '1.0-beta1-test.12', T0 + 10), null);
  assert.equal(await run(s, lister(GH), '1.0-beta1-test.12', T0 + 3 * DAY), null);
  const newer = { testing: rel('v1.0-beta1-test.14', 'testing', '2026-12-25T00:00:00Z'), stable: null };
  const m = await run(s, lister(newer), '1.0-beta1-test.12', T0 + 5 * DAY);
  assert.equal(m.tag, 'v1.0-beta1-test.14');
});

test('a radio with no release name: the name this app last wrote, said as such; with none, nothing (review of #286)', async () => {
  let s = store(); N.setChannel(s, 'testing');
  assert.equal(await run(s, lister(GH), undefined), null);
  assert.equal(await run(s, lister(GH), '', T0 + 10), null, 'not on the next connect either');
  s = store(); N.setChannel(s, 'testing'); N.wrote(s, '1.0-beta1-test.12', T0);
  const n = await run(s, lister(GH), '');
  assert.equal(n.text, 'OpenPMR 1.0-beta1-test.13 (testing) is out; this radio doesn\'t say which version it runs; this app last wrote 1.0-beta1-test.12 to a radio.');
  N.wrote(s, '1.0-beta1-test.13', T0);
  assert.equal(await run(s, lister(GH), '', T0 + 10), null);
  N.wrote(s, null);   // a file with no name written: the record goes, and the version is unknown again
  assert.equal(await run(s, lister(GH), '', T0 + 20), null);
});

test('a development build: the release shows, and the line says it is a development build', async () => {
  const s = store(); N.setChannel(s, 'testing');
  const n = await run(s, lister(GH), 'dev-845abc2b');
  assert.equal(n.text, 'OpenPMR 1.0-beta1-test.13 (testing) is out; this radio runs a development build (dev-845abc2b).');
});

test('no storage (the browser\'s is off): it still answers, asking each time', async () => {
  const list = lister(GH);
  const n = await N.check({ storage: null, fx: null, token: '', now: T0, release: '1.0-beta1', list });
  assert.equal(n, null);   // channel stable by default, and GH has no stable
  assert.equal(list.calls, 1);
});

test('a release link not on https://github.com/ is not used: the releases page instead (review of #286)', async () => {
  for (const link of ['javascript:alert(1)', 'http://github.com/x', 'https://github.com.evil.example/x', '', undefined]) {
    const s = store(); N.setChannel(s, 'testing');
    const n = await run(s, lister({ testing: Object.assign({}, GH.testing, { link }), stable: null }), '1.0-beta1-test.12');
    assert.equal(n.link, 'https://github.com/picocryptfan/openpmr/releases', String(link));
  }
  const s = store(); N.setChannel(s, 'testing');
  assert.equal((await run(s, lister(GH), '1.0-beta1-test.12')).link, GH.testing.link);
});
