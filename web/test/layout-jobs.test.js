// tools/layout-check.js --jobs N (tools/layout-jobs.js): every size in exactly one part whatever N, and no way for a part
// that died, hung, or checked nothing or too little to pass. The children here are a small stand-in script; no browser.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { spawnSync } = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { partsOf, gather, runParts, sizeOf } = require('../../tools/layout-jobs.js');

const CHECK = path.resolve(__dirname, '..', '..', 'tools', 'layout-check.js');
// The check's own table, read from its source: it can't be required, it runs when loaded
const src = fs.readFileSync(CHECK, 'utf8'), m = /const SIZES = (\[[\s\S]*?\]), THEMES = (\[.*?\]);/.exec(src);
const SIZES = JSON.parse(m[1]), THEMES = JSON.parse(m[2].replace(/'/g, '"'));
const VIEWS = ['operate/receive', 'settings/radio'];
const casesOf = part => SIZES.filter(s => sizeOf(s) === part).flatMap(s => s[4].flatMap(t => THEMES.flatMap(th => VIEWS.map(v => `${part} ${t}px ${th} ${v}`))));
const ALL = [...new Set(SIZES.map(sizeOf))].flatMap(casesOf);

// The stand-in child: notes each start and end in LOG, writes a whole result, unless BAD names its size with another end
const CHILD = `const fs = require('fs'), a = process.argv, o = n => a[a.indexOf(n) + 1], part = o('--size'), file = o('--result');
const P = JSON.parse(process.env.LJ_PLAN), how = P.bad[part];
fs.appendFileSync(P.log, '+' + part + '\\n');
const r = { cases: P.cases[part], views: P.views, fails: [] }, put = () => fs.writeFileSync(file, JSON.stringify(r));
console.log('at ' + part);
setTimeout(() => {
  fs.appendFileSync(P.log, '-' + part + '\\n');
  if (how === 'crash') process.kill(process.pid, 'SIGKILL');
  else if (how === 'crash after result') { put(); process.kill(process.pid, 'SIGKILL'); }
  else if (how === 'silent') process.exit(0);
  else if (how === 'cut short') { fs.writeFileSync(file, JSON.stringify(r).slice(0, 40)); process.exit(0); }
  else if (how === 'empty') { r.cases = []; put(); }
  else if (how === 'one short') { r.cases = r.cases.slice(1); put(); }
  else if (how === 'twice') { r.cases = r.cases.concat(r.cases); put(); }
  else if (how === 'wrong code') { put(); process.exit(3); }
  else if (how === 'fails') { r.fails = [r.cases[0] + ': page scrolls (9 > 8)']; put(); process.exit(1); }
  else if (how === 'hang') setInterval(() => {}, 1000);
  else put();
}, 60);`;

async function run(jobs, bad = {}, limit = 20000) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'lj-')), script = path.join(dir, 'child.js'), log = path.join(dir, 'log');
  try {
    fs.writeFileSync(script, CHILD);
    fs.writeFileSync(log, '');
    const parts = partsOf(SIZES), lines = [];
    process.env.LJ_PLAN = JSON.stringify({ log, bad, views: VIEWS, cases: Object.fromEntries(parts.map(p => [p, casesOf(p)])) });
    const got = await runParts({ script, parts, jobs, dir, limit, say: l => lines.push(l) });
    let now = 0, most = 0;
    const started = [];
    for (const l of fs.readFileSync(log, 'utf8').trim().split('\n')) { if (l[0] === '+') { started.push(l.slice(1)); most = Math.max(most, ++now); } else now--; }
    return { ...gather(SIZES, THEMES, got), started, most, lines };
  } finally { delete process.env.LJ_PLAN; fs.rmSync(dir, { recursive: true, force: true }); }
}

test('the parts hold every size of the check exactly once', () => {
  const parts = partsOf(SIZES);
  assert.ok(parts.length >= 5);
  assert.strictEqual(new Set(parts).size, parts.length);
  assert.deepStrictEqual([...parts].sort(), [...new Set(SIZES.map(sizeOf))].sort());
  assert.deepStrictEqual(partsOf([[1, 2, 0, 0, [16]], [3, 4, 0, 0, [16, 24]], [1, 2, 0, 0, [24]]]).sort(), ['1x2', '3x4'], 'a size listed twice is one part');
});

test('whatever N, every size runs once, never more than N at a time, and all cases are counted', async () => {
  for (const jobs of [1, 2, 3, 4, 9]) {
    const r = await run(jobs);
    assert.deepStrictEqual(r.problems, [], 'jobs ' + jobs);
    assert.deepStrictEqual([...r.started].sort(), partsOf(SIZES).sort(), 'jobs ' + jobs);
    assert.ok(r.most <= jobs, 'jobs ' + jobs + ': ' + r.most + ' at once');
    assert.deepStrictEqual([...r.cases].sort(), [...ALL].sort());
    assert.strictEqual(r.views.length, VIEWS.length);
  }
});

test('a part that dies, says nothing, is cut short or checks too little or too much fails, by name', async () => {
  for (const [how, why] of [['crash', /killed by SIGKILL.*at 8/], ['crash after result', /killed by SIGKILL/], ['silent', /code 0 and no result/], ['cut short', /no result/],
    ['empty', /checked 0 cases/], ['one short', /1 cases missing/], ['twice', /too many/], ['wrong code', /exit code 3/]]) {
    const r = await run(3, { '820x1180': how });
    assert.deepStrictEqual(r.problems.map(p => p[0]), ['820x1180'], how);
    assert.match(r.problems[0][1], why, how);
    assert.strictEqual(r.started.length, partsOf(SIZES).length, how + ': the others still run');
  }
});

test('a part\'s failures come through, and are no failed part', async () => {
  const r = await run(2, { '1366x768': 'fails', '390x844': 'fails' });
  assert.deepStrictEqual(r.problems, []);
  assert.strictEqual(r.fails.length, 2);
});

test('out of time: the part that hangs and those never started are named', async () => {
  const first = partsOf(SIZES)[0], r = await run(1, { [first]: 'hang' }, 6000);
  assert.deepStrictEqual(r.problems.map(p => p[0]).sort(), partsOf(SIZES).sort());
  assert.match(r.problems.find(p => p[0] === first)[1], /out of time.*at /);
  assert.ok(r.problems.filter(p => p[0] !== first).every(p => /never started/.test(p[1])));
  assert.deepStrictEqual(r.started, [first]);
});

test('no results, or no sizes, never pass', () => {
  assert.strictEqual(gather(SIZES, THEMES, new Map()).problems.length, partsOf(SIZES).length);
  assert.strictEqual(gather([], THEMES, new Map()).problems.length, 1);
});

test('the check itself: a browser that ends at once fails every part', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'lj-'));
  try {
    const r = spawnSync(process.execPath, [CHECK, '--jobs', '2', '--size', '390x844,820x1180', process.execPath], { encoding: 'utf8', timeout: 60000, env: { ...process.env, CLAUDE_JOB_DIR: dir } });
    assert.strictEqual(r.status, 1, r.stdout + r.stderr);
    assert.match(r.stdout.trim().split('\n').pop(), /^layout: FAIL, 2 failed parts \(820x1180, 390x844\), 0 new failures in 0 cases/);
    assert.match(r.stdout, /part 390x844 FAILED: .*chromium ended by itself/);
    assert.deepStrictEqual(fs.readdirSync(path.join(dir, 'tmp')), [], 'nothing left behind');
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
});

test('the check itself: what the browser said last is printed with its part, without the stack of a crash or the bus it has not got', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'lj-')), browser = path.join(dir, 'browser');
  try {
    fs.writeFileSync(browser, '#!/bin/sh\necho "[1:1:FATAL:somewhere.cc(9)] no room left" >&2\necho "[1:1:ERROR:dbus/bus.cc(405)] no bus" >&2\necho "#0 0x55d0c0ffee00 (/usr/lib/chromium+0x1)" >&2\nkill -TRAP $$\n', { mode: 0o755 });
    const r = spawnSync(process.execPath, [CHECK, '--jobs', '2', '--size', '390x844', browser], { encoding: 'utf8', timeout: 60000, env: { ...process.env, CLAUDE_JOB_DIR: dir } });
    assert.strictEqual(r.status, 1, r.stdout + r.stderr);
    assert.match(r.stdout, /part 390x844 FAILED: .*chromium ended by itself \(SIGTRAP\) at the page's start\n  chromium: .*FATAL:somewhere\.cc\(9\)\] no room left\n/);
    assert.doesNotMatch(r.stdout, /0x55d0c0ffee00|no bus/);
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
});
