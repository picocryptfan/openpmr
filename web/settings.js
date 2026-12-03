/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware web app: the Settings and Panel views' logic (docs/protocol.md §3, 1.1). The radio's own
 * menu read over the link, each value as the radio shows it, steps and sets, changes pushed from the radio,
 * search, settings in the backup file beside the channels, and the front panel's keys. No page code here. */
(function (root) {
  const O = root.Oproto || require('./oproto.js');
  const T = O.T;
  const valued = i => i.kind >= 1 && i.kind <= 3;   // list, number, on/off: these go in a backup

  // The radio's own pages, as its screens group them (firmware/uiapps ua_rows: SET; firmware/uikeys panels: each
  // mode's settings on its Modes row). Each row: the radio's label, the menu labels that may hold it (matched
  // without case, as the ids are fixed only for a build), or null and why the link can't reach it yet.
  // docs/settings-map.md is the full list.
  const PAGES = [
    { title: 'SET', rows: [
      ['Brightness', ['BACKLIGHT']], ['Screen sleep', ['LCD Auto Blank']], ['Key labels', ['Key Labels']],
      ['Screen layout', ['Screen Layout']], ['Key beep', ['Key Beep Volume']], ['Tuning step', ['Tuning Step']],
      ['Linked view', ['Linked View']], ['Apps shown', ['Apps Shown']], ['TX lock', ['TX Lock', 'Transmit Disable']],
      ['TX range', ['TX Range']], ['Region', ['Region']], ['Clock', ['Clock Source']]] },
    { title: 'SET: scan', rows: [
      ['Scan range', ['Scan Range']], ['Scan from channel', ['Scan From Channel']], ['Scan to channel', ['Scan To Channel']],
      ['On a signal', ['Scan On a Signal']], ['Wait after a signal', ['Scan Wait After']],
      ['Time on a signal', ['Scan Time on Signal']], ['Scan stop S-level', ['Scan Stop Level']],
      ['Priority channel', ['Scan Priority Channel']]] },
    { title: 'CW keyer', rows: [
      ['Speed', ['CW Keyer Speed']], ['Keyer', ['CW Keyer Mode']], ['Pitch', ['CW Side/Offset Freq']],
      ['Break-in', null, 'kept on the radio\'s panel only, nothing behind it yet']] },
    { title: 'LSB and USB', rows: [['AGC', ['AGC WDSP Mode']], ['Compressor', ['TX Compressor']], ['Mic gain', ['Mic Input Gain']]] },
    { title: 'AM', rows: [['AGC', ['AGC WDSP Mode']], ['Mic gain', ['Mic Input Gain']]] },
    { title: 'FM', rows: [
      ['Squelch', ['FM Squelch']], ['Deviation', ['FM Deviation']],
      ['TX tone', ['FM Sub Tone Gen']], ['RX tone', ['FM Sub Tone Det']], ['Mic gain', ['Mic Input Gain']]] },
    { title: 'RTTY', rows: [] }, { title: 'PSK31', rows: [] },
    { title: 'FT8', rows: [['FT8 decoding', ['FT8']], ['TX watchdog', ['FT8 TX WD']], ['Station', ['FT8 STATION']]] },
    { title: 'JS8', rows: [] },
    { title: 'FreeDV', rows: [
      ['Submode', ['FreeDV Mode']], ['Squelch', ['FreeDV Squelch']],
      ['Squelch level', ['FreeDV Squelch threshold']], ['Text sent', null, 'nothing behind it on the radio yet'],
      ['Clip', null, 'nothing behind it on the radio yet']] },
    // The five-band EQ each way (bass and treble are UHSDR's shelves) and our TX compressor, row 655, which holds
    // UHSDR's "TX Audio Compress" at its gentlest while on (audio-eq-2, review-25).
    { title: 'EQ and compressor', rows: [
      ['RX bass', ['RX EQ Bass']], ['RX treble', ['RX EQ Treble']], ['RX 500 Hz', ['RX EQ 500Hz']],
      ['RX 1 kHz', ['RX EQ 1kHz']], ['RX 2 kHz', ['RX EQ 2kHz']],
      ['TX bass', ['TX EQ Bass']], ['TX treble', ['TX EQ Treble']], ['TX 500 Hz', ['TX EQ 500Hz']],
      ['TX 1 kHz', ['TX EQ 1kHz']], ['TX 2 kHz', ['TX EQ 2kHz']], ['TX compressor', ['TX Compressor']],
      ['RX low edge', ['RX Edge Low']], ['RX high edge', ['RX Edge High']], ['CW low edge', ['CW Edge Low']],
      ['CW high edge', ['CW Edge High']]] },
  ];

  class Settings {
    constructor() { this.items = []; this.byId = new Map(); }
    // PAGES against this radio's menu: [{ title, rows: [{ label, item (or null), note }] }]. A page with no rows
    // is a mode with no settings of its own yet, as the radio's panel says.
    pages() {
      const find = names => (names && this.items.find(i => i.kind !== 0 && names.some(n => n.toLowerCase() === String(i.label).toLowerCase()))) || null;
      return PAGES.map(p => ({ title: p.title, rows: p.rows.map(([label, names, note]) => {
        const item = find(names);
        return { label, item, note: item ? '' : note || 'not in this radio\'s menu' };
      }) }));
    }
    // Reads one item again, so a refused change shows what the radio holds.
    refresh(session, item) { return session.request(T.SET_GET, { item }, [T.SETTING]).then(s => this.apply(s)); }
    // The whole tree, then each item's value; onEach(item) after each value.
    async read(session, onEach) {
      const got = await session.request(T.MENU_READ, { first: 0, count: 0xFFFF }, [T.MENU_END], T.MENU_ITEM);
      this.items = got.items.map(i => Object.assign(i, { on: !!(i.flags & O.MF.ON), tx: !!(i.flags & O.MF.TX),
        restart: !!(i.flags & O.MF.RESTART), value: null }));
      this.byId = new Map(this.items.map(i => [i.item, i]));
      for (const i of this.items) {
        if (i.kind === 0) continue;
        this.apply(await session.request(T.SET_GET, { item: i.item }, [T.SETTING]));
        if (onEach) onEach(i);
      }
      return this.items;
    }
    apply(s) { const i = this.byId.get(s.item); if (i) i.value = s; return i || null; }
    step(session, item, steps) { return session.request(T.SET_STEP, { item, steps }, [T.SETTING]).then(s => this.apply(s)); }
    set(session, item, value) { return session.request(T.SET_VALUE, { item, value }, [T.SETTING]).then(s => this.apply(s)); }
    groups() { return this.items.filter(i => i.kind === 0 && i.parent === 0); }
    children(parent) { return this.items.filter(i => i.parent === parent && i.kind !== 0); }
    path(i) { const p = this.byId.get(i.parent); return p ? p.label + ' / ' + i.label : i.label; }
    // Items whose label, group or value text holds every word of the query.
    search(q) {
      const words = String(q || '').toLowerCase().split(/\s+/).filter(Boolean);
      return this.items.filter(i => i.kind !== 0 && words.every(w => (this.path(i) + ' ' + (i.value ? i.value.text : '')).toLowerCase().includes(w)));
    }
    backup() {
      return this.items.filter(i => valued(i) && i.value).map(i => ({ item: i.item, label: this.path(i), value: i.value.value, text: i.value.text }));
    }
    // What a restore would change: [{ item, label, before, after, tx, restart }]; items this radio lacks in missing.
    plan(list) {
      const out = [], missing = [];
      for (const s of list) {
        const i = this.byId.get(s.item);
        if (!i || !valued(i) || !i.value || !(s.value >= i.value.min && s.value <= i.value.max)) { missing.push(s); continue; }
        if (i.value.value !== s.value) out.push({ item: i.item, label: this.path(i), before: i.value.text, after: s.text, value: s.value, tx: i.tx, restart: i.restart });
      }
      return { changes: out, missing };
    }
    // Sets each change; TX-related ones only when withTx. Returns { done, skipped, errors: [{ label, error }] }.
    async restore(session, plan, withTx) {
      const r = { done: 0, skipped: 0, errors: [] };
      for (const c of plan.changes) {
        if (c.tx && !withTx) { r.skipped++; continue; }
        try { await this.set(session, c.item, c.value); r.done++; } catch (e) { r.errors.push({ label: c.label, error: errorText(e) }); }
      }
      return r;
    }
  }
  function errorText(e) { return e && e.code !== undefined && O.ERRORS[e.code] ? O.ERRORS[e.code] : (e && e.message) || String(e); }

  const C = root.OprotoChan || require('./channels.js');
  // A settings backup, or the channel backup with the settings beside its channels.
  function backup(settings, radio, channelFile) {
    const list = settings.backup(), sum = C.crc32(JSON.stringify(list));
    if (channelFile) return JSON.stringify(Object.assign(JSON.parse(channelFile), { settings: list, settings_checksum: sum }), null, 1);
    return JSON.stringify({ format: 'pmr171-settings', version: 1, model: radio.model, variant: radio.variant, settings: list, settings_checksum: sum }, null, 1);
  }
  // Reads either file; throws with a plain reason.
  function readBackup(text, radio) {
    let b;
    try { b = JSON.parse(text); } catch (e) { throw new Error('This file is not a backup: it is not JSON.'); }
    if (!b || !['pmr171-settings', 'pmr171-channels'].includes(b.format)) throw new Error('This file is not a backup.');
    if (!Array.isArray(b.settings)) throw new Error('This backup holds no settings.');
    if (C.crc32(JSON.stringify(b.settings)) !== b.settings_checksum) throw new Error('The backup\'s checksum does not match: the file was changed or cut short.');
    if (b.model !== radio.model) throw new Error('This backup is from model ' + b.model + ' and this radio is model ' + radio.model + '.');
    return b.settings;
  }

  // The front panel: press, hold and release by the key map's names, and the tuning encoder.
  class Panel {
    constructor(session) { this.session = session; this.held = new Set(); }
    send(name, action, steps) {
      if (!(name in O.KEYS)) return Promise.reject(new Error('No key ' + name));
      return this.session.request(T.KEY, { key: O.KEYS[name], action, steps: steps || 0 }, [T.KEY_DONE]);
    }
    press(name) { return this.send(name, O.KeyAction.PRESS); }
    hold(name) { return this.send(name, O.KeyAction.HOLD).then(r => { this.held.add(name); return r; }); }
    release(name) { this.held.delete(name); return this.send(name, O.KeyAction.RELEASE); }
    turn(steps) { return this.send('ENCODER', O.KeyAction.TURN, steps); }
    releaseAll() { return Promise.all([...this.held].map(n => this.release(n).catch(() => null))); }
  }

  const api = { Settings, Panel, PAGES, backup, readBackup, errorText };
  root.OprotoSettings = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
