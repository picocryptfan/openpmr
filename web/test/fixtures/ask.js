// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-ins for the tests of the page's questions: ask.js itself over a small <dialog>, a window as the desktop app's
// dialog plugin leaves it, and a document whose elements only keep what the page puts in them.
'use strict';
const A = require('../../ask.js');

// ask.js over a stand-in dialog. words(): the open question's; press(label), cancel(), escape(), key(k, target).
function askRig(o) {
  const els = {}, clock = { t: 0 }, keys = [], shown = [];
  const doc = { active: null, getElementById: id => els[id] || null, createElement: () => el() };
  const el = more => Object.assign({ textContent: '', kids: [], scrollHeight: 0, clientHeight: 0, focus() { doc.active = this; }, removeAttribute() {},
    replaceChildren(...k) { this.kids = k; } }, more);
  for (const id of ['ask-title', 'ask-words', 'ask-yes', 'ask-no']) els[id] = el();
  const later = [];   // a dialog tells of its close a little after it, as the browser does
  const box = els.question = el({ open: false, contains: t => t === els['ask-no'] || els['ask-yes'].kids.includes(t),
    showModal() { if (this.open) throw new Error('open already'); this.open = true; shown.push(els['ask-words'].textContent); },
    close() { this.open = false; later.push(1); setImmediate(() => { later.pop(); if (this.onclose) this.onclose(); }); } });
  if (o && o.noDialog) box.showModal = undefined;
  const ask = A.make(doc, { addEventListener: (t, f, capture) => { if (t === 'keydown' && capture) keys.push(f); } }, () => clock.t);
  const need = () => { if (!box.open) throw new Error('no question is open'); };
  const key = (k, target, more) => {
    const e = Object.assign({ key: k, target: target || {}, prevented: false, stopped: false, preventDefault() { this.prevented = true; }, stopImmediatePropagation() { this.stopped = true; } }, more);
    keys.forEach(f => f(e)); return e;
  };
  return { ask, box, els, doc, clock, shown, key, words: () => (box.open ? els['ask-words'].textContent : null), title: () => els['ask-title'].textContent,
    labels: () => els['ask-yes'].kids.map(b => b.textContent),
    press(label, early) { need(); clock.t += early ? 10 : 1000; const b = els['ask-yes'].kids.find(x => x.textContent === label); if (!b) throw new Error('no button "' + label + '", but ' + els['ask-yes'].kids.map(x => x.textContent)); b.onclick(); },
    cancel() { need(); els['ask-no'].onclick(); }, escape() { need(); return key('Escape', els['ask-no']); } };
}

// The window as tauri-plugin-dialog's start script leaves it with only core:default allowed (seen in the app's own window,
// 25 Dec 2026): confirm gives a promise, which is refused, and alert says nothing. used: what called them.
function pluginWindow(w) {
  const used = [];
  w.confirm = async t => { used.push('confirm: ' + t); throw new Error('dialog.message not allowed'); };
  w.alert = t => { used.push('alert: ' + t); };
  w.prompt = t => { used.push('prompt: ' + t); return null; };
  return used;
}

// A document that takes anything: $(id).fire('click') runs the page's handler; made: each element the page made.
function anyDocument() {
  const els = new Map(), made = [];
  const el = tag => ({ tagName: String(tag || '').toUpperCase(), children: [], kids: [], dataset: {}, handlers: {}, classList: { add() {}, remove() {}, toggle() {}, contains: () => false },
    style: {}, textContent: '', value: '', hidden: false, disabled: false, checked: false, append(...k) { this.kids.push(...k); }, replaceChildren(...k) { this.kids = k; }, replaceWith() {},
    querySelector: () => null, querySelectorAll: () => [], setAttribute() {}, removeAttribute() {}, getAttribute: () => null, scrollIntoView() {}, focus() {}, click() { return this.fire('click'); },
    addEventListener(t, f) { this.handlers[t] = f; }, fire(t, ev) { return this.handlers[t] && this.handlers[t](Object.assign({ target: this, preventDefault() {}, stopPropagation() {} }, ev)); } });
  const $ = id => { if (!els.has(id)) els.set(id, el()); return els.get(id); };
  return { $, made, getElementById: $, createElement: t => { const e = el(t); made.push(e); return e; }, querySelector: () => el(), querySelectorAll: () => [], addEventListener() {}, body: el('body') };
}

module.exports = { askRig, pluginWindow, anyDocument, same: A.make({ getElementById: () => null }, { addEventListener() {} }, () => 0).same };
