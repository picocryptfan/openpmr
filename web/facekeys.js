/* SPDX-License-Identifier: GPL-3.0-or-later
 * The Radio page's own keys, right of the picture (facekeys-ui.js draws them): which there are by the radio's model and
 * board variant, as settings.js PANELS is keyed, what each does, and why one can't be used now. Also the number pad's rule.
 * was: what the radio's own front panel does by that key (docs/manual/03-keys-and-screens.md), so nothing there is lost.
 * A plain script: in a page it sets window.PmrFaceKeys; in Node it exports the same. */
(function (root) {
  'use strict';
  const O = root.Oproto || (typeof require === 'function' ? require('./oproto.js') : null);
  // does: 'sheet' opens a sheet, 'tap' acts at once. cap: the radio must say it has it (true: every radio).
  // far: works from away too, where the page listens and tunes. sends: not while the radio transmits.
  const KEYS = {
    band: { name: 'Band', does: 'sheet', cap: true, far: true, sends: true, was: ['BAND'] },
    mode: { name: 'Mode', does: 'sheet', cap: true, far: true, sends: true, was: ['MODE', 'MODE held'] },
    filter: { name: 'Filter', does: 'sheet', cap: true, far: true, was: ['BW'] },
    step: { name: 'Step', does: 'sheet', cap: true, far: true, free: true, was: ['Knob press'] },
    down: { name: 'Scan down', does: 'tap', cap: 'SCAN', sends: true, was: ['LEFT held'] },
    up: { name: 'Scan up', does: 'tap', cap: 'SCAN', sends: true, was: ['RIGHT held'] },
    channel: { name: 'Channel', does: 'sheet', cap: true, far: true, sends: true, was: ['BAND held'] },
    zero: { name: 'Zero in', does: 'tap', cap: 'KEYS', sends: true, was: ['7 held'] },
    vfo: { name: 'VFO', does: 'tap', cap: 'VFO', sends: true, was: ['A/B'] },
    copy: { name: 'A to B', does: 'tap', cap: 'VFO', sends: true, was: ['A/B held'] },
    split: { name: 'Split', does: 'tap', cap: 'VFO', sends: true, was: ['SPLIT'] },
    tone: { name: 'Tone', does: 'sheet', cap: 'SETTINGS', was: ['SPLIT held'] },
    rfgain: { name: 'RF gain', does: 'sheet', cap: 'SETTINGS', was: ['RF'] },
    squelch: { name: 'Squelch', does: 'sheet', cap: 'SETTINGS', far: true, was: ['AF'] },
    agc: { name: 'AGC', does: 'sheet', cap: 'SETTINGS', was: ['RF'] },
    rit: { name: 'RIT', does: 'sheet', cap: 'VFO', sends: true, was: ['R/X', 'R/X held'] },
    nr: { name: 'Noise red.', does: 'tap', cap: 'NOISE', was: ['NR'] },
    nb: { name: 'Blanker', does: 'tap', cap: 'NOISE', was: ['DSP'] },
    notch: { name: 'Notch', does: 'sheet', cap: 'NOISE', was: ['DSP', 'DSP held'] },
    xit: { name: 'XIT', does: 'sheet', cap: 'VFO', sends: true, was: ['R/X', 'R/X held'] },
    power: { name: 'Power', does: 'sheet', cap: true, sends: true, was: ['PA'] },
    tuner: { name: 'Tuner', does: 'tap', cap: 'TUNER', sends: true, was: ['TUNE'] },
    outside: { name: 'Outside tuner', does: 'sheet', cap: 'TUNER', was: ['TUNE held'] },
    lock: { name: 'TX lock', does: 'tap', cap: 'PTT', was: ['PA held'] },
  };
  const ORDER = Object.keys(KEYS);
  const HEAD = ['band', 'mode', 'filter', 'power'];   // in the head on every page but Radio and Settings
  // By model and variant (HELLO_ACK), the TBR-119's and Q900's to come: the keys its page has. A radio with no row here
  // has those it says it can do.
  const FACES = { '6/0': ORDER };
  // Where the rest of the front panel went, for a reader and for the test.
  const ELSEWHERE = {
    '0-9': 'the number pad (a tap on the frequency, or a digit typed)', '.': 'the number pad', 'POWER': 'a tap on the S-meter', 'POWER held': 'only the radio’s own button: it alone turns the radio on again',
    'UP': '+ beside the frequency', 'DOWN': '− beside the frequency', 'LEFT': 'the Step key', 'RIGHT': 'the Step key', 'Knob turn': 'the tape, the picture, − and +', 'Knob held': 'Settings', 'MENU': 'Settings', 'MENU held': 'the manual',
    '1-4 held': 'the CW page and the Front panel page', 'BW held': 'the small key on the tape', 'AF held': 'Mute, by Volume', 'RF held': 'Settings, USB audio', 'NR held': 'Settings, Screen layout', 'PTT': 'Hold to transmit',
  };
  const keysFor = (radio, has) => FACES[radio ? radio.model + '/' + radio.variant : ''] || ORDER.filter(k => KEYS[k].cap === true || (radio && has(O.Cap[KEYS[k].cap])));

  // Why a key can't be used now, '' when it can. c: { connected, away, control, keyed, has(cap) }
  function why(id, c) {
    const k = KEYS[id];
    if (!c.connected) return 'Connect a radio first.';
    if (c.away && !k.far) return 'Not from here: from away you can listen and tune.';
    if (k.cap !== true && !c.has(O.Cap[k.cap]) && !(c.away && k.far)) return 'This radio’s firmware doesn’t take that from the app.';
    if (k.free) return '';
    if (!c.control) return 'Ask for control first: this changes the radio.';
    if (c.keyed && k.sends) return 'Not while it transmits.';
    return '';
  }

  // The bands' keys, and where each goes the first time; after that to where it was left (facekeys-ui.js keeps them).
  const BANDS = [['160 m', 1.84, 1.8, 2], ['80 m', 3.7, 3.5, 4], ['60 m', 5.357, 5.25, 5.45], ['40 m', 7.1, 7, 7.3], ['30 m', 10.12, 10.1, 10.15], ['20 m', 14.2, 14, 14.35],
    ['17 m', 18.13, 18.068, 18.168], ['15 m', 21.25, 21, 21.45], ['12 m', 24.95, 24.89, 24.99], ['10 m', 28.4, 28, 29.7], ['6 m', 50.15, 50, 54], ['2 m', 146.52, 144, 148], ['70 cm', 446, 420, 450],
    ['Broadcast FM', 98.5, 87.5, 108], ['Air band', 121.5, 108, 137]].map(([name, at, lo, hi]) => ({ name, hz: Math.round(at * 1e6), lo: Math.round(lo * 1e6), hi: Math.round(hi * 1e6) }));
  const bandAt = hz => BANDS.find(b => hz >= b.lo && hz <= b.hi) || null;

  // What the radio receives, as the stock does (docs/stock-firmware.md)
  const HEARS = { lo: 100000, hi: 2000000000 }, hears = hz => hz >= HEARS.lo && hz <= HEARS.hi;
  /* The pad: with a point it is MHz; without, MHz if the radio hears that, else kHz, else Hz. Where kHz and Hz both fit
     (146520) it is kHz, as in the radio's own entry. The key that tunes says what was understood, so nothing is a surprise.
     { hz, unit } or { why } */
  function typed(text) {
    const t = String(text).replace(',', '.');
    if (!/\d/.test(t)) return { why: 'Type a frequency.' };
    if (!/^\d*\.?\d*$/.test(t)) return { why: 'One point only.' };
    const n = parseFloat(t);
    for (const [unit, by] of t.includes('.') ? [['MHz', 1e6]] : [['MHz', 1e6], ['kHz', 1e3], ['Hz', 1]]) { const hz = Math.round(n * by); if (hears(hz)) return { hz, unit }; }
    return { why: 'The radio doesn’t hear ' + t + '.' };
  }
  // One key of the pad, or of a real keyboard: the text after it, or null when it isn't the pad's
  function press(text, key) {
    if (/^\d$/.test(key)) return text.length < 11 ? text + key : text;
    if (key === '.' || key === ',') return text.includes('.') ? text : (text || '0') + '.';
    if (key === 'Backspace' || key === 'Delete') return text.slice(0, -1);
    return null;
  }
  // 7096000 -> "7.096"; the last three figures only when they aren't 0
  const mhz = hz => { const s = (hz / 1e6).toFixed(6); return s.endsWith('000') ? s.slice(0, -3) : s; };

  // --- the keyboard, off a phone ---
  // F1 PA, F3 BW and F6 MODE are the radio's own USB keyboard's; F9 and F10 open Settings
  const F_KEYS = { F1: 'power', F2: 'band', F3: 'filter', F6: 'mode' };
  /* What a key of the keyboard does, or null to leave it to the field, the dial or the page.
     c: { field, shown, keyed, home } (the focus is in a field, the sheet that is open, transmitting, on the Radio page) */
  function keyAction(key, c) {
    if (key === 'F9' || key === 'F10') return { act: 'settings' };
    if (key === 'Escape' && c.shown && !c.keyed) return { act: 'close' };   // while it transmits Escape stops that, and nothing else
    if (c.field) return null;
    if (/^[0-9.,]$/.test(key) || (c.shown === 'pad' && /^(Enter|Backspace|Delete)$/.test(key))) return c.shown && c.shown !== 'pad' ? null : { act: 'pad' };
    if (F_KEYS[key]) return { act: 'key', arg: F_KEYS[key] };
    if (key === '[' || key === ']') return { act: 'step', arg: key === ']' ? 1 : -1 };
    if (key === 'Escape' && !c.keyed && !c.home) return { act: 'home' };
    return null;
  }
  // [ and ]: the page before or after this one in the bar, round and round; from a page that isn't in it, its first or last
  function barStep(addrs, at, way) {
    const i = addrs.indexOf(at);
    return i < 0 ? addrs[way > 0 ? 0 : addrs.length - 1] : addrs[(i + way + addrs.length) % addrs.length];
  }

  const api = { keyAction, barStep, KEYS, ORDER, HEAD, FACES, ELSEWHERE, keysFor, why, BANDS, bandAt, HEARS, typed, press, mhz };
  root.PmrFaceKeys = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
