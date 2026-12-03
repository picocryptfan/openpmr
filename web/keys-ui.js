/* The Keys page: the radio's four key slots (KEY_LIST, 0xA0), a key made here from a passphrase and net name
 * (keys.js) and sent with KEY_SET (0xA1) once its id has been shown, and a clear per slot or of all four
 * (KEY_CLEAR, 0xA2) that asks again before it sends. Shown when the radio has the crypt cap (bit 19). The
 * passphrase leaves its field when the key is made; the master is wiped once sent or dropped. Nothing is stored.
 * A classic script: in a page it draws the section #keys; in Node it exports KeysPage for web/test. */
(function (root) {
  'use strict';
  const node = typeof module !== 'undefined' && module.exports;
  const K = node ? require('./keys.js') : root.Keys;
  const O = node ? require('./oproto.js') : root.Oproto;
  const T = O.T;

  // A refusal in plain words: the radio's ERROR code first, then the message.
  function errorWords(e) {
    switch (e && e.code) {
      case 15: return 'The radio takes keys over USB or Bluetooth only. Connect by cable or Bluetooth serial to set one.';
      case 7: return 'The radio is sending. Try again once it is back on receive.';
      case 4: return 'Setting or clearing a key needs control. Ask for control first.';
      case 10: return 'The radio could not store the key. The slot is as it was.';
      case 3: return 'The radio refused the slot or the net name.';
      case 2: return 'The radio refused the message as the wrong length.';
      case 1: return 'This radio\'s firmware has no key slots.';
      default: return (e && e.message) || String(e);
    }
  }
  const slotName = s => (s === K.KEY_ALL ? 'all four slots' : 'slot ' + (s + 1));

  class KeysPage {
    // session: has(cap) and request(type, fields, replies), as link.js's Session. opts.iterations: tests only.
    constructor(session, opts) {
      this.s = session;
      this.iterations = (opts && opts.iterations) || K.ITERATIONS;
      this.slots = [];
      this.pending = null;   // { slot, net, master, id }: a key made and not yet sent
      this.confirming = null; // the slot (or KEY_ALL) whose clear waits for its confirm
    }
    available() { return this.s.has(K.CAP_CRYPT); }

    take(f) {
      const list = K.keyListParse((f && f.raw) || new Uint8Array(0));
      if (!list) throw new Error('The radio\'s key list did not read.');
      this.slots = list;
      return list;
    }
    async refresh() { return this.take(await this.s.request(T.KEY_LIST, {}, [T.KEY_LIST])); }

    rows() {
      const out = [];
      for (let i = 0; i < K.SLOTS; i++) {
        const k = this.slots.find(x => x.slot === i);
        out.push(k && k.present ? { slot: i, present: true, net: k.net, id: K.idText(k.id) }
          : { slot: i, present: false, net: '', id: '' });
      }
      return out;
    }

    // Makes the key; the id is shown before anything is sent. The passphrase is not kept.
    async make(slot, net, pass) {
      this.drop();
      this.confirming = null;
      if (!(slot >= 0 && slot < K.SLOTS)) throw new Error('Pick a slot from 1 to 4.');
      if (!pass) throw new Error('Type a passphrase.');
      const master = await K.deriveMaster(pass, net, this.iterations);
      const id = await K.keyId(master);
      this.pending = { slot, net, master, id };
      return { slot, net, id: K.idText(id), text: 'Key id ' + K.idText(id) + ' for slot ' + (slot + 1)
        + (net ? ', net ' + net : ', no net name') + '. Send it to the radio?' };
    }
    drop() {
      if (this.pending) this.pending.master.fill(0);
      this.pending = null;
    }

    // Sends the key made by make(); wiped whatever the answer. Returns the slot's row after.
    async send() {
      const p = this.pending;
      if (!p) throw new Error('Make a key first.');
      this.pending = null;
      const raw = K.keySetPayload(p.slot, p.net, p.master);
      p.master.fill(0);
      try {
        this.take(await this.s.request(T.KEY_SET, { raw }, [T.KEY_LIST]));
      } finally { raw.fill(0); }
      const row = this.rows()[p.slot];
      if (!row.present || row.id !== K.idText(p.id)) throw new Error('The radio holds a different key in slot ' + (p.slot + 1) + ' than the one made here.');
      return row;
    }

    // The first click asks; the confirm sends. Any other action between them cancels the ask.
    askClear(slot) {
      this.drop();
      this.confirming = slot;
      if (slot === K.KEY_ALL) return 'Clear all four slots? Radios on these nets will not be heard sealed until the keys are set again. Press Confirm to clear.';
      const r = this.rows()[slot];
      return 'Clear slot ' + (slot + 1) + (r.present ? ' (' + (r.net || 'no net name') + ', id ' + r.id + ')' : '') + '? Press Confirm to clear.';
    }
    cancelClear() { this.confirming = null; }
    async confirmClear(slot) {
      if (this.confirming !== slot) throw new Error('Press Clear first, then Confirm.');
      this.confirming = null;
      this.take(await this.s.request(T.KEY_CLEAR, { slot }, [T.KEY_LIST]));
      return 'Cleared ' + slotName(slot) + '.';
    }
  }

  const api = { KeysPage, errorWords };
  if (node) { module.exports = api; return; }
  root.KeysUi = api;

  // --- the page ---------------------------------------------------------------------------------------------------
  const $ = id => document.getElementById(id);
  const el = (tag, t) => { const e = document.createElement(tag); if (t !== undefined) e.textContent = t; return e; };
  let page = null;
  const say = t => { $('keys-why').textContent = t; };
  const fail = e => say(errorWords(e));

  function showMade(m) {
    $('keys-made-text').textContent = m ? m.text : '';
    $('keys-made').hidden = !m;
  }
  function draw() {
    const body = $('keys-rows');
    body.replaceChildren();
    if (!page) return;
    for (const r of page.rows()) {
      const tr = el('tr');
      tr.append(el('td', String(r.slot + 1)), el('td', r.present ? (r.net || '(no net name)') : 'empty'), el('td', r.id || '-'));
      const td = el('td'), b = el('button', page.confirming === r.slot ? 'Confirm' : 'Clear');
      b.disabled = !r.present && page.confirming !== r.slot;
      b.onclick = () => clear(r.slot);
      td.append(b);
      if (page.confirming === r.slot) { const c = el('button', 'Cancel'); c.onclick = cancel; td.append(' ', c); }
      tr.append(td);
      body.append(tr);
    }
    $('keys-clear-all').textContent = page.confirming === K.KEY_ALL ? 'Confirm clear all' : 'Clear all';
    $('keys-clear-cancel').hidden = page.confirming !== K.KEY_ALL;
  }
  function cancel() { page.cancelClear(); draw(); say('Nothing cleared.'); }
  async function clear(slot) {
    showMade(null);
    if (page.confirming !== slot) { say(page.askClear(slot)); draw(); return; }
    try { say(await page.confirmClear(slot)); } catch (e) { fail(e); }
    draw();
  }

  $('keys-make').onclick = async () => {
    const pass = $('keys-pass');
    const p = pass.value;
    pass.value = '';                         // the passphrase leaves the page as the key is made
    showMade(null);
    say('Making the key: this takes a few seconds.');
    $('keys-make').disabled = true;
    try { showMade(await page.make(Number($('keys-slot').value), $('keys-net').value, p)); say('Check the id with the other radios on the net before sending.'); } catch (e) { fail(e); }
    $('keys-make').disabled = false;
    draw();
  };
  $('keys-send').onclick = async () => {
    showMade(null);
    try { const r = await page.send(); say('Slot ' + (r.slot + 1) + ' holds key ' + r.id + '.'); } catch (e) { fail(e); }
    draw();
  };
  $('keys-drop').onclick = () => { page.drop(); showMade(null); say('The key was dropped; nothing sent.'); };
  $('keys-clear-all').onclick = () => clear(K.KEY_ALL);
  $('keys-clear-cancel').onclick = cancel;

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      page = new KeysPage(s); showMade(null); $('keys').hidden = true;
      if (!page.available()) { page = null; return; }
      $('keys').hidden = false; draw();
      try { await page.refresh(); say('The radio\'s key slots. A key never comes back from the radio; only its id.'); } catch (e) { fail(e); }
      draw();
    },
    closed() { if (views.closed) views.closed(); if (page) page.drop(); page = null; showMade(null); draw(); },
  });
})(typeof window !== 'undefined' ? window : this);
