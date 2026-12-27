'use strict';
// web/fwlib.js against a fake GitHub API (releases, assets, a bad checksum, a 401, a blocked fetch), the first step's
// list and its default, the token's keeping and masking, and tools/publish-firmware.sh's dry run with a fake gh.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), os = require('node:os'), cp = require('node:child_process');
const crypto = require('node:crypto');
const L = require('../fwlib.js');
const D = require('../dfu.js');
const F = require('../dfu-flow.js');

function image(len) {
  const img = new Uint8Array(len);
  for (let i = 8; i < len; i++) img[i] = (i * 13 + 1) & 0xFF;
  const dv = new DataView(img.buffer);
  dv.setUint32(0, 0x24080000, true); dv.setUint32(4, 0x08020199, true);
  return img;
}
const hash = b => crypto.createHash('sha256').update(b).digest('hex');
const TOKEN = 'github_pat_11AAAAAAA0abcdefghijklmnopqrstuvwxyz0123456789WXYZ';

// the fake API: two releases (a stable one, a newer pre-release), a draft, one missing its manifest
function fakeGitHub(o = {}) {
  const bin = o.bin || image(4096), calls = [];
  const man = Object.assign({ name: 'OpenPMR', version: '0.4.0', file: 'FW-NEW.bin', size: bin.length, sha256: hash(bin),
    model: 'PMR-171', variant: 'default' }, o.man || {});
  const rel = (id, tag, pre, t, assets) => ({ id, tag_name: tag, name: 'OpenPMR ' + tag, prerelease: pre, draft: false,
    published_at: t, html_url: 'https://github.com/picocryptfan/openpmr/releases/tag/' + tag, assets });
  const both = (b, m) => [{ id: b, name: 'FW-NEW.bin', size: bin.length }, { id: m, name: 'manifest.json', size: 200 }];
  const releases = [
    rel(1, 'v0.3.0', false, '2026-11-20T00:00:00Z', both(11, 12)),
    rel(2, 'v0.4.0-rc1', true, '2026-12-04T00:00:00Z', both(21, 22)),
    Object.assign(rel(3, 'v0.5.0', false, '2026-12-05T00:00:00Z', both(31, 32)), { draft: true }),
    rel(4, 'v0.4.1', true, '2026-12-05T00:00:00Z', [{ id: 41, name: 'FW-NEW.bin', size: 1 }]),
  ];
  const res = (status, body, h = {}) => ({ ok: status >= 200 && status < 300, status, headers: { get: k => h[k.toLowerCase()] ?? null },
    json: async () => JSON.parse(Buffer.from(body).toString()), arrayBuffer: async () => Uint8Array.from(body).buffer });
  const fetch = async (url, opts) => {
    calls.push({ url, opts });
    if (o.blocked && /assets/.test(url)) throw new TypeError('Failed to fetch');
    if (o.offline) throw new TypeError('Failed to fetch');
    if (o.limited) return res(403, Buffer.from('{}'), { 'x-ratelimit-remaining': '0', 'x-ratelimit-reset': '1796000000' });
    if (o.missing) return res(404, Buffer.from('{}'));
    // public: no Authorization header reads it; a token, when sent, must be the right one
    const auth = opts.headers.Authorization;
    if (auth !== undefined && auth !== 'Bearer ' + TOKEN) return res(401, Buffer.from('{}'));
    if (/\/releases\?/.test(url)) return res(200, Buffer.from(JSON.stringify(releases)));
    const id = Number((url.match(/assets\/(\d+)$/) || [])[1]);
    assert.equal(opts.headers.Accept, 'application/octet-stream');
    if (id % 10 === 2) return res(200, Buffer.from(JSON.stringify(man)));
    if (id % 10 === 1) return res(200, o.served || bin);
    return res(404, Buffer.from('{}'));
  };
  return { fx: { fetch, native: !!o.native }, calls, bin, man };
}

test('channels: newest pre-release is testing, newest release is stable; drafts and releases missing a file are not', async () => {
  const g = fakeGitHub();
  const ch = await L.listReleases(g.fx, TOKEN);
  assert.equal(ch.stable.tag, 'v0.3.0'); assert.equal(ch.testing.tag, 'v0.4.0-rc1');
  assert.deepEqual([ch.stable.bin.id, ch.stable.manifest.id], [11, 12]);
  assert.equal(g.calls.length, 1);
  assert.match(g.calls[0].url, /^https:\/\/api\.github\.com\/repos\/picocryptfan\/openpmr\/releases\?/);
});

test('download: the manifest and image by the octet-stream way, size, SHA-256 and checkImage before it is offered', async () => {
  const g = fakeGitHub();
  const ch = await L.listReleases(g.fx, TOKEN);
  const c = await L.download(g.fx, TOKEN, ch.stable, D, F.sha256);
  assert.equal(c.ok, true, c.errs.join(';')); assert.equal(c.label, 'OpenPMR 0.4.0 (stable)');
  assert.equal(c.img.length % 32, 0); assert.equal(c.model, undefined); assert.equal(c.variant, undefined);   // names: not stated
  const g2 = fakeGitHub({ man: { model: 6, variant: 0 } });
  const c2 = await L.download(g2.fx, TOKEN, (await L.listReleases(g2.fx, TOKEN)).stable, D, F.sha256);
  assert.equal(c2.model, 6); assert.equal(c2.variant, 0);   // integer ids go through
  for (const k of g.calls) assert.ok(k.url.startsWith('https://api.github.com/repos/picocryptfan/openpmr/'));
});

test('download: a bad checksum, a short file and a bad image are refused, each saying why', async () => {
  const bin = image(4096), bad = bin.slice(); bad[100] ^= 1;
  for (const [o, why] of [[{ bin, served: bad }, /damaged: its checksum/], [{ bin, served: bin.slice(0, 4000) }, /4000 bytes, not the 4096/],
    [{ bin: (() => { const b = image(4096); new DataView(b.buffer).setUint32(0, 0x20000000, true); return b; })() }, /can't be written: stack pointer/],
    [{ man: { sha256: 'xyz' } }, /incomplete description/]]) {
    const g = fakeGitHub(o), ch = await L.listReleases(g.fx, TOKEN);
    const c = await L.download(g.fx, TOKEN, ch.testing, D, F.sha256);
    assert.equal(c.ok, false); assert.equal(c.img || null, null); assert.match(c.errs.join(' '), why);
  }
});

test('a 401, a blocked fetch in a browser, and the same in the native app', async () => {
  const g = fakeGitHub();
  await assert.rejects(L.listReleases(g.fx, 'github_pat_wrongwrongwrongwrong0000'), e => e.status === 401 && /refused the token/.test(e.message) &&
    !/wrongwrong/.test(e.message));
  const b = fakeGitHub({ blocked: true }), ch = await L.listReleases(b.fx, TOKEN);
  await assert.rejects(L.download(b.fx, TOKEN, ch.stable, D, F.sha256), e => e.blocked && /Use another file/.test(e.message) &&
    e.link === 'https://github.com/picocryptfan/openpmr/releases/tag/v0.3.0');
  const n = fakeGitHub({ blocked: true, native: true });
  await assert.rejects(L.download(n.fx, TOKEN, ch.stable, D, F.sha256), e => !e.blocked && /internet connection/.test(e.message));
});

test('public repository: the list and both files with no token and no Authorization header', async () => {
  const g = fakeGitHub(), ch = await L.listReleases(g.fx, '');
  assert.equal(ch.stable.tag, 'v0.3.0');
  assert.equal(ch.testing.tag, 'v0.4.0-rc1');
  const got = await L.download(g.fx, '', ch.stable, D, F.sha256);
  assert.ok(got.ok, got.errs.join(' '));
  assert.equal(g.calls.length, 3);
  assert.ok(g.calls.every(c => !('Authorization' in c.opts.headers)));
  assert.ok(!/fine-grained/.test(L.HOW) || /only if the repository is private/.test(L.HOW));
});

test('GitHub refusing: its hourly limit, no network, a missing repository; each in plain words, offering the built-in firmware', async () => {
  const built = /firmware built into this app/;
  await assert.rejects(L.listReleases(fakeGitHub({ limited: true }).fx, ''), e => e.status === 403 && /hourly limit/.test(e.message) &&
    /60 looks without a token/.test(e.message) && /Try again after /.test(e.message) && built.test(e.message) && !/token can't/.test(e.message));
  await assert.rejects(L.listReleases(fakeGitHub({ limited: true }).fx, TOKEN), e => /hourly limit/.test(e.message) && built.test(e.message));
  await assert.rejects(L.listReleases(fakeGitHub({ offline: true }).fx, ''), e => !e.blocked && /internet connection/.test(e.message) &&
    built.test(e.message));
  await assert.rejects(L.listReleases(fakeGitHub({ missing: true }).fx, ''), e => e.status === 404 && /can't find/.test(e.message) &&
    built.test(e.message) && !/token/.test(e.message));
});

test('pickFetch: the native app\'s fetchAny when it is there, else the page\'s fetch', async () => {
  const seen = [];
  const nat = L.pickFetch({ PmrNative: { fetchAny: async u => { seen.push('native ' + u); return 1; } }, fetch: async () => 2 });
  assert.equal(nat.native, true); assert.equal(await nat.fetch('u'), 1);
  const web = L.pickFetch({ fetch: async u => { seen.push('web ' + u); return 2; } });
  assert.equal(web.native, false); assert.equal(await web.fetch('v'), 2);
  assert.deepEqual(seen, ['native u', 'web v']);
});

test('the token: kept, masked to its last 4, refused when it is not one, forgotten', () => {
  const m = new Map(), st = { getItem: k => m.has(k) ? m.get(k) : null, setItem: (k, v) => m.set(k, v), removeItem: k => m.delete(k) };
  const t = L.tokenStore(st);
  assert.equal(t.masked(), '');
  t.set('  ' + TOKEN + '\n');
  assert.equal(t.get(), TOKEN); assert.equal(t.masked(), '…WXYZ'); assert.equal(m.get(L.TOKEN_KEY), TOKEN);
  assert.throws(() => t.set('not a token'), e => /fine-grained/.test(e.message) && !/not a token/.test(e.message));
  assert.equal(t.get(), TOKEN);
  t.forget(); assert.equal(t.get(''), ''); assert.equal(m.size, 0);
  const off = L.tokenStore({ getItem() { throw new Error('off'); }, setItem() { throw new Error('off'); }, removeItem() {} });
  assert.equal(off.get(), ''); assert.throws(() => off.set(TOKEN), /storage is off/);
});

test('the list: built in, GitHub newest first, kept backups newest first, another file; default stable, else built in', async () => {
  const g = fakeGitHub(), gh = await L.listReleases(g.fx, TOKEN);
  const builtIn = { ok: true, label: 'OpenPMR 0.3.9' };
  const kept = [{ id: 1, time: 10, name: 'old.bin' }, { id: 2, time: 20, name: 'new.bin' }];
  let list = L.choices({ builtIn, gh, got: {}, kept });
  assert.deepEqual(list.map(c => c.key), ['builtin', 'testing', 'stable', 'kept:2', 'kept:1', 'file']);
  assert.equal(L.defaultChoice(list), 'builtin');                          // stable not downloaded yet
  const stable = await L.download(g.fx, TOKEN, gh.stable, D, F.sha256), testing = await L.download(g.fx, TOKEN, gh.testing, D, F.sha256);
  list = L.choices({ builtIn, gh, got: { stable, testing }, kept });
  assert.equal(L.defaultChoice(list), 'stable');                           // testing only when the user picks it
  assert.equal(list.find(c => c.key === 'testing').ready, true);
  list = L.choices({ builtIn, gh, got: { stable: { ok: false, errs: ['bad'] } }, kept });
  assert.equal(L.defaultChoice(list), 'builtin'); assert.equal(list.find(c => c.key === 'stable').why, 'bad');
  list = L.choices({ builtIn: null, builtInWhy: 'none came', gh: null, kept: [] });
  assert.deepEqual(list.map(c => c.key), ['builtin', 'file']); assert.equal(L.defaultChoice(list), null);
  const older = Object.assign({}, gh, { testing: Object.assign({}, gh.testing, { time: 0 }) });
  assert.deepEqual(L.choices({ builtIn, gh: older }).map(c => c.key), ['builtin', 'stable', 'testing', 'file']);
});

test('publish-firmware.sh --dry-run: prints the command, takes a public repository, the extra files and the tag\'s commit, refuses a tag that exists, a bad manifest', () => {
  const base = process.env.CLAUDE_JOB_DIR ? path.join(process.env.CLAUDE_JOB_DIR, 'tmp') : os.tmpdir();
  fs.mkdirSync(base, { recursive: true });
  const dir = fs.mkdtempSync(path.join(base, 'fl-pub-'));
  try {
    const R = path.join(dir, 'rel'), out = path.join(R, 'out'), log = path.join(dir, 'gh.log'), gh = path.join(dir, 'gh');
    fs.mkdirSync(out, { recursive: true });
    const bin = image(4096); bin.set(Buffer.from('\x000.4\x00', 'latin1'), 2048);   // the release's name, as pmr171_version.h puts it in
    fs.writeFileSync(path.join(out, 'FW-NEW.bin'), bin);
    const man = m => fs.writeFileSync(path.join(out, 'manifest.json'), JSON.stringify(Object.assign({ name: 'OpenPMR', version: '0.4',
      file: 'FW-NEW.bin', size: bin.length, sha256: hash(bin), model: 'PMR-171', variant: 'default' }, m)));
    fs.writeFileSync(gh, '#!/bin/bash\necho "$*" >> "$FAKE_LOG"\ncase "$1 $2" in\n' +
      '"repo view") echo "$FAKE_VIS";;\n"release view") [ "$3" = "$FAKE_TAG" ];;\n"api "*) [ "$2" = "repos/picocryptfan/openpmr/git/ref/tags/$FAKE_TAG" ];;\n' +
      '*) exit 9;;\nesac\n', { mode: 0o755 });
    const run = (env, ...a) => cp.spawnSync('bash', [path.join(__dirname, '../../tools/publish-firmware.sh'), R, ...a],
      { env: Object.assign({}, process.env, { GH: gh, FAKE_LOG: log, FAKE_VIS: 'PRIVATE', FAKE_TAG: 'none' }, env), encoding: 'utf8', timeout: 20000, stdin: 'ignore' });
    man({});
    let r = run({}, 'testing', '--dry-run');
    assert.equal(r.status, 0, r.stderr);
    assert.match(r.stdout, /would run: .* release create v0\.4 -R picocryptfan\/openpmr .*--prerelease --latest=false .*FW-NEW\.bin .*manifest\.json/);
    r = run({}, 'stable', '--dry-run'); assert.equal(r.status, 0, r.stderr); assert.match(r.stdout, / --latest /); assert.doesNotMatch(r.stdout, /prerelease/);
    assert.match(run({ FAKE_VIS: 'INTERNAL' }, 'stable', '--dry-run').stderr, /INTERNAL, not public or private/);
    r = run({ FAKE_VIS: 'PUBLIC' }, 'testing', '--dry-run'); assert.equal(r.status, 0, r.stderr);
    const head = cp.execFileSync('git', ['-C', path.join(__dirname, '../..'), 'rev-parse', 'HEAD'], { encoding: 'utf8' }).trim();
    fs.writeFileSync(path.join(out, 'pmr171-open-source-' + head.slice(0, 10) + '.tar.gz'), 'x');
    fs.mkdirSync(path.join(R, 'app')); fs.writeFileSync(path.join(R, 'app', 'OpenPMR_0.1.0_amd64.deb'), 'x');
    r = run({ FAKE_VIS: 'PUBLIC' }, 'testing', '--dry-run'); assert.equal(r.status, 0, r.stderr);
    assert.match(r.stdout, new RegExp('--target ' + head + ' .*FW-NEW\\.bin .*manifest\\.json .*pmr171-open-source-.*\\.tar\\.gz .*OpenPMR_0\\.1\\.0_amd64\\.deb'));
    assert.doesNotMatch(r.stdout, /not\\ signed/);
    fs.writeFileSync(path.join(R, 'app', 'OpenPMR_0.1.0_x64-setup.exe'), 'x');   // #82: a Windows installer: the notes say it isn't signed
    r = run({ FAKE_VIS: 'PUBLIC' }, 'testing', '--dry-run'); assert.equal(r.status, 0, r.stderr);
    assert.match(r.stdout, /installers\\ are\\ not\\ signed\. .*OpenPMR_0\.1\.0_x64-setup\.exe/);
    fs.renameSync(path.join(out, 'pmr171-open-source-' + head.slice(0, 10) + '.tar.gz'), path.join(out, 'pmr171-open-source-0000000000.tar.gz'));
    assert.match(run({}, 'testing', '--dry-run').stderr, /names 0000000000/);
    fs.rmSync(path.join(out, 'pmr171-open-source-0000000000.tar.gz'));
    assert.match(run({ FAKE_TAG: 'v0.4' }, 'stable', '--dry-run').stderr, /v0\.4 exists/);
    assert.match(run({}, 'beta', '--dry-run').stderr, /testing or stable/);
    man({ sha256: '0'.repeat(64) }); assert.match(run({}, 'stable', '--dry-run').stderr, /SHA-256 doesn't match/);
    man({ version: '0.5' }); assert.match(run({}, 'stable', '--dry-run').stderr, /doesn't hold the release name 0\.5/);
    man({ model: '' }); assert.match(run({}, 'stable', '--dry-run').stderr, /no model/);
    assert.doesNotMatch(fs.readFileSync(log, 'utf8'), /release create/);       // the dry runs never published
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
});
