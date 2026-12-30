'use strict';
// remote-ui.js: the switch, the code, the list and the line on every page, over a stub of the app's commands (app/link/src/remote.rs).
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const path = require('node:path');
const R = require('../remote-ui.js');
const html = fs.readFileSync(path.join(__dirname, '../index.html'), 'utf8');

function el(tag) {
  return { tag, hidden: true, textContent: '', checked: false, disabled: false, dataset: {}, kids: [], on: {}, attrs: {},
    addEventListener(e, f) { this.on[e] = f; }, append(...k) { this.kids.push(...k); }, replaceChildren(...k) { this.kids = k; },
    setAttribute(k, v) { this.attrs[k] = v; } };
}
const IDS = ['remote', 'remote-on', 'remote-text', 'remote-code-make', 'remote-code', 'remote-list', 'remote-bar', 'remote-bar-text', 'remote-cut', 'remote-seen', 'remote-holds', 'remote-away'];
const off = { on: false, address: '', port: 7171, trouble: '', code: '', code_s: 0, code_fate: '', devices: [] };
const phone = { key_hash: 'ab', name: 'Phone', level: 'listen', paired_s: 1800000000, seen_s: 1800000100, cut: false, here: false, tuning: false };

function page(answers) {
  const els = Object.fromEntries(IDS.map(i => [i, el(i)]));
  const doc = { getElementById: i => els[i] || null, createElement: el };
  const calls = [], timers = [];
  const core = { invoke: (cmd, args) => { calls.push([cmd, args]); const a = answers(cmd, args); return a instanceof Error ? Promise.reject(a) : Promise.resolve(a); } };
  R.setup(doc, core, (f, ms) => timers.push([f, ms]));
  return { els, calls, timers };
}
const tick = () => new Promise(r => setImmediate(r));

test('a browser has no server: the panel and the line stay hidden there', () => {
  const els = Object.fromEntries(IDS.map(i => [i, el(i)]));
  assert.equal(R.setup({ getElementById: i => els[i] }, undefined), null);
  assert.ok(IDS.every(i => els[i].hidden));
  assert.match(html, /<details id="remote"[^>]* hidden>/);
  assert.match(html, /<section id="remote-bar"[^>]* hidden/);
  for (const i of IDS) assert.equal(html.split('id="' + i + '"').length, 2, i);
  assert.match(html, /<script src="remote-ui.js"><\/script>/);
});

test('off until somebody turns it on, and each press goes to the app once', async () => {
  let st = off;
  const p = page((cmd, a) => {
    if (cmd === 'remote_switch') st = { ...st, on: a.on, address: '192.0.2.7' };
    if (cmd === 'remote_code') st = { ...st, code: a.on ? '01234567' : '', code_s: a.on ? 299 : 0 };
    return st;
  });
  await tick();
  assert.equal(p.els.remote.hidden, false);
  assert.equal(p.els['remote-on'].checked, false);
  assert.equal(p.els['remote-code-make'].disabled, true);
  assert.match(p.els['remote-text'].textContent, /^Off\./);
  assert.equal(p.timers[0][1], 3000);
  p.els['remote-on'].checked = true;
  p.els['remote-on'].on.change();
  await tick();
  assert.match(p.els['remote-text'].textContent, /^On, at 192\.0\.2\.7, port 7171/);
  p.els['remote-code-make'].on.click();
  await tick();
  assert.match(p.els['remote-code'].textContent, /4:59: 0123 4567/);
  p.els['remote-code-make'].on.click();
  await tick();
  assert.equal(p.els['remote-code'].hidden, true);
  assert.deepEqual(p.calls.slice(1), [['remote_switch', { on: true }], ['remote_code', { on: true }], ['remote_code', { on: false }]]);
});

test('who is connected shows on every page, with one key that cuts them off', async () => {
  let st = { ...off, on: true, devices: [{ ...phone, here: true }] };
  const p = page(cmd => {
    if (cmd === 'remote_cut') st = { ...st, devices: [{ ...phone, cut: true }] };
    return st;
  });
  await tick();
  assert.equal(p.els['remote-bar'].hidden, false);
  assert.equal(p.els['remote-bar-text'].textContent, 'Phone is connected to this radio, listening.');
  st = { ...st, devices: [{ ...phone, here: true, tuning: true, level: 'tune' }, { ...phone, key_hash: 'cd', name: 'Tablet', here: true }] };
  p.timers.pop()[0]();
  await tick();
  assert.match(p.els['remote-bar-text'].textContent, /^Phone, Tablet are connected .* Phone has control: a change made on the radio/);
  p.els['remote-cut'].on.click();
  await tick();
  assert.deepEqual(p.calls.at(-1), ['remote_cut', {}]);
  assert.equal(p.els['remote-bar'].hidden, true);
  // It sits outside every view's own sections, so no view hides it.
  const at = html.indexOf('id="remote-bar"');
  assert.ok(at > html.indexOf('<div class="col">') && at < html.indexOf('<div id="ctl">'));
});

test('who stopped a sending from afar, and when, is said on every page until Close is pressed', async () => {
  let st = { ...off, on: true, stopped: 'Phone', stopped_s: 1800000200, devices: [{ ...phone, here: true }] };
  const p = page(cmd => {
    if (cmd === 'remote_stop_seen') st = { ...st, stopped: '', stopped_s: 0 };
    return st;
  });
  const at = new Date(1800000200 * 1000).toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' });
  await tick();
  assert.equal(p.els['remote-bar-text'].textContent, 'Phone stopped what this radio was sending, ' + at + '. Phone is connected to this radio, listening.');
  st = { ...st, devices: [phone] };
  p.timers.pop()[0]();
  await tick();
  assert.deepEqual([p.els['remote-bar'].hidden, p.els['remote-seen'].hidden], [false, false]);
  assert.equal(p.els['remote-bar-text'].textContent, 'Phone stopped what this radio was sending, ' + at + '.');
  p.els['remote-seen'].on.click();
  await tick();
  assert.deepEqual(p.calls.at(-1), ['remote_stop_seen', {}]);
  assert.deepEqual([p.els['remote-bar'].hidden, p.els['remote-seen'].hidden], [true, true]);
});

test('what keeps the devices from tuning is named, only while one of them may tune', async () => {
  const may = { ...phone, level: 'tune' };
  let st = { ...off, on: true, holds_off: '16928', devices: [may] };
  const p = page(() => st), look = async () => { p.timers.pop()[0](); await tick(); return p.els['remote-holds']; };
  await tick();
  assert.equal(p.els['remote-holds'].textContent, 'Your other devices can listen but not tune now: the APRS beacon is on. Turn it off in Radio settings to let them tune.');
  assert.equal(p.els['remote-holds'].hidden, false);
  for (const [why, re] of [['program', /a program is connected/], ['update', /firmware is being updated/], ['sending', /is sending/], ['unknown', /hasn't said yet/], ['99', /a setting that lets the radio send by itself is on/]]) {
    st = { ...st, holds_off: why };
    assert.match((await look()).textContent, re);
  }
  for (const s of [{ holds_off: '' }, { on: false }, { devices: [phone] }, { devices: [{ ...may, cut: true }] }]) {
    const keep = st;
    st = { ...st, ...s };
    assert.deepEqual([(await look()).hidden, p.els['remote-holds'].textContent], [true, '']);
    st = keep;
  }
});

test('the panel says what sharing opens and what a device can not do', () => {
  const panel = html.slice(html.indexOf('<details id="remote"'), html.indexOf('</details>', html.indexOf('<details id="remote"')));
  assert.doesNotMatch(panel, /never transmit/);
  for (const re of [/every network it joins/, /messages sent to you included/, /can't start a transmission/]) assert.match(panel, re);
  for (const name of Object.values(R.ROWS)) assert.ok(panel.includes(name.replace(/^the /, '')), name);
});

test('the list: what each may do, let back in, remove', async () => {
  const st = { ...off, on: true, devices: [phone, { ...phone, key_hash: 'cd', name: '<b>x</b>', cut: true, level: 'tune' }] };
  const p = page(() => st);
  await tick();
  const [a, b] = p.els['remote-list'].kids;
  assert.equal(b.kids[0].textContent, '<b>x</b>');
  assert.match(a.kids[1].textContent, /^Last connected: .* Paired /);
  assert.match(b.kids[1].textContent, /^Cut off/);
  const tickOf = li => li.kids[2].kids[0], keys = li => li.kids[3].kids;
  assert.deepEqual([tickOf(a).checked, tickOf(b).checked], [false, true]);
  tickOf(a).checked = true;
  tickOf(a).on.change();
  await tick();
  assert.deepEqual(keys(a).map(k => k.textContent), ['Remove']);
  assert.deepEqual(keys(b).map(k => k.textContent), ['Let back in', 'Remove']);
  keys(b).forEach(k => k.on.click());
  await tick();
  assert.deepEqual(p.calls.slice(1), [['remote_level', { who: 'ab', tune: true }], ['remote_let', { who: 'cd' }], ['remote_remove', { who: 'cd' }]]);
  const same = p.els['remote-list'].kids[0];
  p.timers.pop()[0]();
  await tick();
  assert.equal(p.els['remote-list'].kids[0], same, 'an unchanged list was made anew under the pointer');
});

// The line from away (app/link/src/far/)
const texts = e => (e.kids || []).map(k => (typeof k === 'string' ? k : [k.textContent, texts(k)].flat().join(' '))).join(' ');
const tablet = { ...phone, key_hash: 'cd', name: 'Tablet', away: false };
const find = (e, words) => e.kids.find(k => k.tag === 'label' && texts(k).includes(words));

test('without the road nothing of connecting from away is on the page', async () => {
  const p = page(() => ({ ...off, on: true, devices: [phone] }));
  await tick();
  assert.deepEqual([p.els['remote-away'].hidden, p.els['remote-away'].kids.length], [true, 0]);
  assert.deepEqual(p.els['remote-list'].kids[0].kids.map(k => k.tag), ['strong', 'p', 'label', 'div']);
  for (const e of [p.els['remote-list'], p.els['remote-away']]) assert.doesNotMatch(texts(e), /away|VPN/);
  const panel = html.slice(html.indexOf('<details id="remote"'), html.indexOf('</details>', html.indexOf('<details id="remote"')));
  assert.doesNotMatch(panel, /from away|lookup network/);
});

test('from away: a tick for each device, off at first, with all it means in words', async () => {
  let st = { ...off, on: true, away: 'ready', devices: [phone, tablet] };
  const p = page((cmd, a) => {
    if (cmd === 'remote_away') st = { ...st, devices: [phone, { ...tablet, away: a.on }] };
    return st;
  });
  await tick();
  const box = p.els['remote-away'], says = texts(box);
  assert.equal(box.hidden, false);
  for (const re of [/listen, tune if "May tune" is ticked, and stop what the radio is sending/, /can never start a sending/, /on and awake, with this app open and sharing on/,
    /no server in between, and nothing to set in your router/, /While a tick is on, strangers' computers in that network can see the internet addresses of this computer and of the device/]) assert.match(says, re);
  assert.match(says, /the next time it connects on this home network, so let it do that before you leave/);
  assert.doesNotMatch(says, /VPN/);
  const [old, now] = p.els['remote-list'].kids;
  assert.match(texts(old), /pair it again at home to use this/);
  assert.equal(find(old, 'from away'), undefined, 'no tick for a device paired before');
  const t = find(now, 'May connect from away').kids[0];
  assert.deepEqual([t.type, t.checked], ['checkbox', false]);
  t.checked = true;
  await t.on.change();
  assert.deepEqual(p.calls.at(-1), ['remote_away', { who: 'cd', on: true }]);
  assert.equal(find(p.els['remote-list'].kids[1], 'May connect from away').kids[0].checked, true);
  st = { ...st, away: 'trouble' };
  p.timers.pop()[0]();
  await tick();
  assert.match(texts(box), /could not start on this computer\. Turn sharing off and on again/);
});

test('from away: each refusal says what to do, stays there, and puts the tick back', async () => {
  for (const [no, re] of [['off', /doesn't connect devices from away\. The device can still connect on the home network/], ['cut', /was cut off\. Press Let back in, then pair it again at home/],
    ['no such pair', /Pair it again at home, then tick this/], ['no space left', /no space left\. Is this computer's disk full\? Try again/]]) {
    const st = { ...off, on: true, away: 'ready', devices: [tablet] };
    const p = page(cmd => (cmd === 'remote_away' ? new Error(no) : st));
    await tick();
    const li = p.els['remote-list'].kids[0], t = find(li, 'from away').kids[0];
    t.checked = true;
    await t.on.change();
    p.timers.pop()[0]();
    await tick();
    assert.equal(t.checked, false);
    assert.equal(p.els['remote-list'].kids[0], li);
    assert.match(texts(li), re);
  }
});

test('from away: the way round a VPN is offered only when the app names one, and says what goes round', async () => {
  let st = { ...off, on: true, away: 'ready', round: false, devices: [{ ...tablet, away: true }] };
  const p = page((cmd, a) => {
    if (cmd === 'remote_round') st = { ...st, round: a.on, devices: [{ ...tablet, away: true, round: 'blocked' }] };
    return st;
  });
  await tick();
  const box = p.els['remote-away'], t = find(box, 'Go round the VPN').kids[0];
  assert.equal(t.checked, false);
  for (const re of [/two things go round the VPN/, /the connection with your own devices from away, and the questions that find the way for it/, /see your own internet address beside the VPN's/,
    /Everything else stays in the VPN/, /blocks all other ways out is left alone/]) assert.match(texts(box), re);
  t.checked = true;
  await t.on.change();
  assert.deepEqual(p.calls.at(-1), ['remote_round', { on: true }]);
  assert.equal(find(box, 'Go round the VPN').kids[0].checked, true);
  for (const [round, re] of [['blocked', /can't connect from away while the VPN is on/], ['past', /goes round the VPN\./], ['nohelp', /didn't help/], ['nocard', /No way round the VPN was found/], ['nosocket', /couldn't open a network connection/]]) {
    st = { ...st, devices: [{ ...tablet, away: true, round }] };
    p.timers.pop()[0]();
    await tick();
    assert.match(texts(p.els['remote-list'].kids[0]), re);
  }
});

test('from away: a pairing that could not be saved for it says so', () => {
  assert.match(R.codeText({ ...off, code_fate: 'half' }), /^Paired, for this home network only: .*could not be saved, here or on the device.*Make room, then pair it again/);
});

test('with no card to pair over there is no address and no code, but what to do', async () => {
  let st = { ...off, on: true, address: '192.0.2.7', code: '12345678', code_s: 200, no_card: true };
  assert.match(R.stateText(st), /^On, port 7171\. The devices listed here still get in, and no new one can pair now\.$/);
  assert.match(R.codeText(st), /^No new device can be added now: .*Connect it to your Wi-Fi, or plug in a network cable\./);
  assert.doesNotMatch(R.stateText(st) + R.codeText(st), /1234|192\.0/);
  assert.equal(R.codeText({ ...st, on: false, code: '' }), '', 'off: nothing to say');
  const p = page(() => st), key = p.els['remote-code-make'];
  await tick();
  assert.deepEqual([key.disabled, key.textContent, p.els['remote-code'].hidden], [false, 'Put the code away', false]);
  st = { ...st, code: '' };
  p.timers.pop()[0]();
  await tick();
  assert.deepEqual([key.disabled, p.els['remote-code'].hidden], [true, false], 'no new code is made for nothing');
  st = { ...st, no_card: false };
  p.timers.pop()[0]();
  await tick();
  assert.deepEqual([key.disabled, p.els['remote-code'].hidden], [false, true]);
});

test('the page says when others hold the places for a new connection', () => {
  const on = { ...off, on: true, address: '192.168.1.10' };
  assert.doesNotMatch(R.stateText(on), /hold all/);
  assert.match(R.stateText({ ...on, full: 'far' }), /^On, at 192.*outside this home network.*hold all the places.*Pairing at home still works.*in a minute\.$/);
  assert.match(R.stateText({ ...on, full: 'all' }), /^On, at 192.*hold all the places for new ones, so a new device may be turned away/);
  assert.match(R.stateText({ ...on, no_card: true, full: 'far' }), /no new one can pair now\. Connections from outside/);
});

test('what went wrong is said, and an older look never undoes a press', async () => {
  const p = page(() => new Error('no'));
  await tick();
  assert.equal(p.timers.length, 1);
  p.els['remote-on'].on.change();
  await tick();
  assert.equal(p.els['remote-text'].textContent, 'That did not work: no');
  assert.match(R.stateText({ ...off, on: true, trouble: 'the port is taken' }), /^Could not start: the port is taken/);
  for (const [fate, re] of [['used', /^Paired/], ['wrong', /somebody else on this network may have tried it/], ['old', /ran out/], ['far', /ran out.*same home network to pair/], ['', /^$/]]) assert.match(R.codeText({ ...off, code_fate: fate }), re);
  const open = { ...off, on: true, code: '12345678', code_s: 200 };
  assert.match(R.codeText(open), /with both devices on this home network\.$/);
  assert.match(R.codeText({ ...open, code_far: true }), /1234 5678.*was refused.*If it wasn't yours, nothing got in\..*no VPN/);
  let slow;
  const els = Object.fromEntries(IDS.map(i => [i, el(i)]));
  R.setup({ getElementById: i => els[i], createElement: el },
    { invoke: cmd => (cmd === 'remote_status' ? new Promise(r => { slow = r; }) : Promise.resolve({ ...off, on: true })) }, () => {});
  els['remote-on'].on.change();
  await tick();
  slow(off);
  await tick();
  assert.equal(els['remote-on'].checked, true);
});

test('from away: how long this computer stays reachable, with its end, and what always means', async () => {
  let st = { ...off, on: true, away: 'ready', stay: { hours: 24, until: 0, on: false }, devices: [tablet] };
  const p = page((cmd, a) => {
    if (cmd === 'remote_stay') st = { ...st, stay: { hours: a.hours, until: a.hours ? 1798560000 : 0, on: true } };
    return st;
  });
  await tick();
  const box = p.els['remote-away'], pick = () => find(box, 'Stay reachable from away').kids.find(k => k.tag === 'select');
  assert.deepEqual([pick().value, pick().kids.map(k => k.textContent)], ['24', ['6 hours', '24 hours', '7 days', 'Always']]);
  assert.match(texts(box), /begins when you tick the first device/);
  pick().value = '168';
  await pick().on.change();
  await tick();
  assert.deepEqual(p.calls.at(-1), ['remote_stay', { hours: 168 }]);
  assert.match(texts(box), /Until .* as often as they like/);
  pick().value = '0';
  await pick().on.change();
  await tick();
  assert.match(texts(box), /Always means until you change it here.*restarted/);
});

test('from away: a time that is over with its end still to come says why, without that date; a fault here is said', async () => {
  const now = Math.floor(Date.now() / 1000), at = until => ({ ...off, on: true, away: 'ready', stay: { hours: 6, until, on: false }, devices: [{ ...tablet, away: true, round: 'broke' }] });
  const words = async st => { const p = page(() => st); await tick(); return [texts(p.els['remote-away']), texts(p.els['remote-list'])]; };
  const [early, list] = await words(at(now + 7200));
  assert.match(early, /The time is over: it ran out by the app's own count, or this computer's clock was changed\. No device gets in from away\. The ticks stay/);
  assert.match(list, /stopped by a fault in this app\. It starts again by itself/);
  assert.match((await words(at(now - 60)))[0], /The time is over \([^)]+\), so no device gets in from away\. The ticks stay/);
});

test('a device that is there from away is told from one at home, and what to do about a lost one', async () => {
  const p = page(() => ({ ...off, on: true, away: 'ready', devices: [{ ...phone, here: true, far: true }, { ...tablet, here: true }] }));
  await tick();
  const list = texts(p.els['remote-list']);
  assert.match(list, /Connected now, from away\./);
  assert.match(list, /Connected now\. /);
  assert.match(texts(p.els['remote-away']), /can also tell that it is OpenPMR that asks[\s\S]*lost or stolen, press Remove/);
});
