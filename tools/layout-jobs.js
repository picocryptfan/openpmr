// tools/layout-check.js --jobs N: its sizes in parts, one child process a part, N at once, and their results put
// together. Each child is the same script with --size and --result, so it has a browser, a profile folder and a port of
// its own. A part passes only with its result file in hand, every case of its size in it exactly once and the exit code
// that goes with it: a child that died, ran out of time or checked nothing is a failed part, named in the output.
// Tests: web/test/layout-jobs.test.js.
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

const BROWSER_SAID = '  chromium: ';   // starts each line of the browser's error output a part prints when its browser failed
const sizeOf = s => s[0] + 'x' + s[1] + (s[6] ? s[7] ? 'c' : 'd' : '');   // d: inside Dashboard, through its door (layout-door.js); c: there with the radio on the cable
// The parts: each size once, the ones with most text sizes (so most cases) first, so no long one is left for the end.
function partsOf(sizes) {
  const n = new Map();
  for (const s of sizes) n.set(sizeOf(s), (n.get(sizeOf(s)) || 0) + s[4].length);
  return [...n.keys()].sort((a, b) => n.get(b) - n.get(a));
}

// Puts the parts' results together: got is a Map of part -> { why } (it died, and how) or { code, result: { cases, views,
// fails } }; isKnown says whether a failure is an allowed one. Returns { problems: [[part, why]], cases, views, fails }.
function gather(sizes, themes, got, isKnown = () => false) {
  const problems = [], fails = [], cases = [];
  let views = null;
  for (const part of [...new Set(sizes.map(sizeOf))]) {
    const g = got.get(part), r = g && g.result, bad = why => problems.push([part, why]);
    if (!g) { bad('never ran'); continue; }
    if (!r) { bad(g.why || 'no result'); continue; }
    if (![r.cases, r.views, r.fails].every(Array.isArray)) { bad('its result can\'t be read'); continue; }
    fails.push(...r.fails);
    cases.push(...r.cases);
    if (!r.cases.length) { bad('checked 0 cases'); continue; }
    if (!views) views = r.views;
    else if (views.join() !== r.views.join()) bad('found ' + r.views.length + ' views, not the same as the part before (' + views.length + ')');
    const left = new Map();
    for (const c of r.cases) left.set(c, (left.get(c) || 0) + 1);
    let missing = 0;
    for (const s of sizes) if (sizeOf(s) === part) for (const text of s[4]) for (const theme of themes) for (const v of r.views) {
      const c = `${part} ${text}px ${theme} ${v || 'page'}`;
      if (left.get(c)) left.set(c, left.get(c) - 1); else missing++;
    }
    const extra = [...left.values()].reduce((a, b) => a + b, 0);
    if (missing || extra) bad(missing + ' cases missing, ' + extra + ' too many');
    const want = r.fails.every(isKnown) ? 0 : 1;
    if (g.code !== want) bad('exit code ' + g.code + ', its result says ' + want);
  }
  if (!sizes.length) problems.push(['no part', 'no size to check']);
  return { problems, cases, views: views || [], fails };
}

// Runs the parts, jobs at once. script: the check; pass: arguments every child gets; dir: a folder for the result files;
// limit: ms for all of them together, below the caller's own time limit, so a part that hangs is named. Resolves to
// gather()'s got. A line goes to say() whenever a part starts or ends. onStop is given a function that ends every child.
function runParts({ script, parts, jobs, pass = [], dir, limit, say = console.log, onStop = () => {} }) {
  const got = new Map(), live = new Map(), queue = [...parts], t0 = Date.now();
  const secs = () => Math.round((Date.now() - t0) / 1000) + ' s';
  const state = what => say(`${secs()}: ${what}; running: ${[...live.keys()].join(' ') || 'none'}; waiting: ${queue.join(' ') || 'none'}`);
  return new Promise(resolve => {
    let over = null;
    const end = why => {   // every child still running is stopped, and none starts after it
      over = why;
      for (const p of queue.splice(0)) got.set(p, { why: 'never started: ' + why });
      for (const c of live.values()) { c.kill('SIGTERM'); setTimeout(() => c.kill('SIGKILL'), 7000).unref(); }
    };
    const timer = setTimeout(() => end('out of time after ' + limit / 1000 + ' s'), limit);
    onStop(() => end('stopped'));
    const next = () => {
      while (!over && queue.length && live.size < jobs) start(queue.shift());
      if (!live.size && !queue.length) { clearTimeout(timer); resolve(got); }
    };
    const start = part => {
      const file = path.join(dir, part + '.json'), from = Date.now();
      const c = spawn(process.execPath, [script, '--size', part, '--result', file, ...pass], { stdio: ['ignore', 'pipe', 'pipe'] });
      let tail = '', done = false;
      live.set(part, c);
      for (const s of [c.stdout, c.stderr]) s.on('data', d => { tail = (tail + d).slice(-6000); });
      const ended = (code, sig) => {
        if (done) return;
        done = true;
        live.delete(part);
        const out = tail.trimEnd().split('\n'), said = out.filter(l => l.startsWith(BROWSER_SAID)).map(l => '\n' + l).join('');
        const last = (out.pop().trim() || 'no output').slice(0, 200) + said;
        let result = null;
        try { result = JSON.parse(fs.readFileSync(file, 'utf8')); } catch { /* none written, or cut short: a failed part */ }
        if (over) got.set(part, { why: over + '; its last line: ' + last });
        else if (sig) got.set(part, { why: 'killed by ' + sig + '; its last line: ' + last });
        else if (!result) got.set(part, { why: 'ended with code ' + code + ' and no result; its last line: ' + last });
        else got.set(part, { code, result });
        const g = got.get(part), took = Math.round((Date.now() - from) / 1000);
        state(part + (g.why ? ' did not finish' : ` done in ${took} s, ${(result.cases || []).length} cases, ` + (code ? 'some not passed' : 'all passed')));
        next();
      };
      c.once('error', e => { tail += '\n' + e.message; ended(-1, null); });
      c.once('close', ended);
    };
    next();
    if (live.size) state('started');
  });
}

module.exports = { partsOf, gather, runParts, sizeOf, BROWSER_SAID };
