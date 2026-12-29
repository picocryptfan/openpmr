// The example's page without a browser: what its keys send. Usage: node page.js
const assert = require('assert'), fs = require('fs'), vm = require('vm');
const keys = {}, sent = [], heard = {};
const el = id => (keys[id] = keys[id] || { id, className: '', textContent: '' });
const box = {
  window: { radioPage: { send: d => sent.push(d) } },
  document: { getElementById: el, hidden: false, addEventListener: (what, f) => { heard[what] = f; } },
};
const folder = __dirname + '/../example/page/';
const html = fs.readFileSync(folder + 'index.html', 'utf8');
vm.runInNewContext(fs.readFileSync(folder + 'page.js', 'utf8'), box);
for (const id of Object.keys(keys)) assert.ok(html.includes(`id="${id}"`), `${id} is not on the page`);
const page = box.window.radioPage;

page.onmessage({ clock: '12:00:00' });
assert.strictEqual(keys.says.textContent, '12:00:00');
keys.time.onclick(); keys.knob.onclick(); keys.message.onclick();
assert.deepStrictEqual(sent.map(d => d.what), ['time', 'knob', 'message']);
for (const end of ['onpointerup', 'onpointercancel', 'onpointerleave', 'hidden']) {
  sent.length = 0;
  box.document.hidden = false;
  keys.talk.onpointerdown();
  if (end === 'hidden') { box.document.hidden = true; heard.visibilitychange(); } else keys.talk[end]();
  keys.talk.onpointerup();
  assert.strictEqual(JSON.stringify(sent), '[{"what":"talk","on":true},{"what":"talk","on":false}]', `${end} ends it, once`);
}
console.log('  ok     the example page: 3 taps, and a held key that ends in 4 ways');
