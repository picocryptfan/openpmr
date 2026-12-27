/* Olivia and Contestia over the open protocol (docs/protocol.md): FT8_CTL mode 8 turns the radio's receiver on, the
 * menu items OLIVIA PAIR and OLIVIA CENTRE (found by label) set the pair and the audio centre by SET_VALUE, and the
 * text comes as TEXT source 8; source 7 lines starting "OLIVIA:" say why it isn't running. No outside code. */
(function (root) {
  'use strict';
  const MODE = 8, SOURCE = 8, NOTICE = 7;
  const PAIRS = [[4, 125], [4, 250], [8, 250], [8, 500], [16, 500], [16, 1000], [32, 1000], [64, 2000]];
  const LABELS = { pair: 'OLIVIA PAIR', centre: 'OLIVIA CENTRE' };
  const CENTRE = { min: 500, max: 2500, step: 10, def: 1500 }, PAIR_DEFAULT = 6;
  // the pair setting's value: 0-7 Olivia, 8-15 Contestia, in PAIRS' order
  const pairName = v => (v >= 8 ? 'Contestia ' : 'Olivia ') + PAIRS[v & 7][0] + '/' + PAIRS[v & 7][1];
  const pairValue = (contestia, tones, bw) => {
    const i = PAIRS.findIndex(p => p[0] === tones && p[1] === bw);
    return i < 0 ? -1 : i + (contestia ? 8 : 0);
  };
  const centreOk = hz => Number.isInteger(hz) && hz >= CENTRE.min && hz <= CENTRE.max;
  function find(items) {
    const out = {};
    for (const k in LABELS) {
      const i = items.find(x => x.kind !== 0 && String(x.label).toLowerCase() === LABELS[k].toLowerCase());
      if (i) out[k] = i;
    }
    return out;
  }
  function send(session, items, key, value) {
    const i = items[key];
    if (!i) return Promise.reject(new Error(LABELS[key] + " is not in this radio's menu"));
    if (key === 'pair' && !(Number.isInteger(value) && value >= 0 && value < 16)) return Promise.reject(new Error('No such pair'));
    if (key === 'centre' && !centreOk(value)) return Promise.reject(new Error('The centre is ' + CENTRE.min + '-' + CENTRE.max + ' Hz'));
    const T = (root.Oproto || require('./oproto.js')).T;
    return session.request(T.SET_VALUE, { item: i.item, value }, [T.SETTING]);
  }
  // on (FT8_CTL 8) or off (0); the radio answers FT8_STATE
  function run(session, on) {
    const T = (root.Oproto || require('./oproto.js')).T;
    return session.request(T.FT8_CTL, { mode: on ? MODE : 0 }, [T.FT8_STATE]);
  }
  // the received text from TEXT frames: source 8's text, line ends from flag bit 0, the notices beside it
  class Rx {
    constructor(max = 4000) { this.max = max; this.text = ''; this.notice = ''; this.noticeLine = ''; }
    add(f) {
      if (f.source === SOURCE) {
        this.text = (this.text + String(f.text).replace(/\r/g, '\n') + (f.flags & 1 ? '\n' : '')).slice(-this.max);
        return 'text';
      }
      if (f.source === NOTICE) {
        this.noticeLine += f.text;
        if (!(f.flags & 1)) return null;
        const line = this.noticeLine; this.noticeLine = '';
        if (!line.startsWith('OLIVIA:')) return null;
        this.notice = line.slice(7).trim();
        return 'notice';
      }
      return null;
    }
  }
  // Sending: TEXT_SEND target 4 keys one burst with the text in the pair and centre set for receive. The radio
  // takes a burst's text whole, so more text while one is on air is BUSY (room 0).
  const D = root.OprotoDecoders || require('./decoders.js');
  const TARGET = 4, ROOM = 255, LEAD = 1, RATE = 8000, TOT_LABEL = 'TOT-TIMER', TOT_MAX = 60, TOT_LONG = { 62: 120, 63: 180, 64: 300, 65: 600 };
  // a burst's seconds on air for the pair and the number of characters, as the sender counts its 8 kHz samples
  // (firmware/olivia ol_tx_total): one nul block, the text's blocks (a character per bit of the symbol), one
  // more block, and half a symbol; 0 for no text
  function airTime(pair, chars) {
    if (!(chars > 0)) return 0;
    const [tones, bw] = PAIRS[pair & 7], bits = Math.log2(tones), spb = pair >= 8 ? 32 : 64;
    const symsep = 2 ** (bits + 6 - Math.log2(bw / 125));
    return ((LEAD + Math.ceil(chars / bits) + 1) * spb + 1) * symsep / RATE;
  }
  const minSec = s => { s = Math.round(s); return s < 60 ? s + ' s' : Math.floor(s / 60) + ' min ' + (s % 60) + ' s'; };
  // the TX timer's setting as seconds, as the radio's txpr_tot_s: 40-60 s, 61 off, 62 to 65 2, 3, 5 and 10 min; 0 for
  // off or unknown. The one place the app turns that value into a time
  const totSeconds = v => (Number.isInteger(v) && v > 0 && v <= TOT_MAX ? v : TOT_LONG[v] || 0);
  // by its stable id (0x4000 + store id 437, the settings table's "TX timer"), or by UHSDR's old label on older builds
  const TOT_ID = 0x4000 + 437;
  const findTot = items => items.find(x => x.kind !== 0 && x.item === TOT_ID)
    || items.find(x => x.kind !== 0 && String(x.label).toLowerCase() === TOT_LABEL.toLowerCase()) || null;
  // the line beside the box before Send: the burst's air time, and a warning when it runs past the TX timer
  function airLine(pair, chars, tot) {
    if (!(chars > 0)) return '';
    const s = airTime(pair, chars);
    const line = 'About ' + minSec(s) + ' on air in ' + pairName(pair) + ' for ' + chars + (chars === 1 ? ' character.' : ' characters.');
    if (tot > 0 && s > tot) return line + ' Warning: the TX timer (' + (tot > TOT_MAX ? tot / 60 + ' min' : tot + ' s') + ') ends TX first and the rest is not sent. Shorten the text, pick a faster pair, or set the TX timer longer or off.';
    return line;
  }
  // the send box's state by the RTTY and PSK box's rules (decoders.js TextSend: the echo is only what the radio
  // says went out, a drop is kept in lost). TextSend keeps targets 2 and 3, so target 4's states go to it as 2.
  class Send extends D.TextSend {
    get mode() { return this.live[2] ? TARGET : 0; }
    // a burst on air: text left to send, or its end mark going out
    get onAir() { return this.mode === TARGET && (this.queued > 0 || this.ending); }
    state(f) { return !!f && f.target === TARGET && super.state(Object.assign({}, f, { target: 2 })); }
    add(target, text) { if (target === TARGET) super.add(2, text); }
    why(o) {
      if (!o || !o.connected) return 'Not connected.';
      if (!o.textSend) return 'This radio takes no Olivia text to send.';
      if (!o.control) return 'Ask for control first: sending Olivia transmits.';
      if (!this.mode) return 'Turn Olivia on (Listen), in USB or LSB, to send.';
      return '';
    }
    // why text is refused now ('' when it isn't)
    busy() { return this.onAir ? 'Busy: a burst is on air, and Olivia takes its text whole. Wait for it to end, or Stop it.' : ''; }
  }
  // what an ERROR answer to TEXT_SEND target 4 means
  function sendError(code) {
    const E = (root.Oproto || require('./oproto.js')).Err;
    if (code === E.BUSY) return 'Busy: a burst is on air (Olivia takes its text whole), a PTT is held or TX is up for something else, or another link is sending. Wait for receive, then Send.';
    if (code === E.TX_REFUSED) return 'The radio refused: Olivia is not on in USB or LSB, or Crypt, TX lock or the TX range stops it here. A radio on test.15 or before also needs "TX audio from" on USB audio.';
    return D.textSendError(code, TARGET);
  }
  const api = { MODE, SOURCE, NOTICE, PAIRS, LABELS, CENTRE, PAIR_DEFAULT, pairName, pairValue, centreOk, find, send, run, Rx,
    TARGET, ROOM, TOT_LABEL, airTime, totSeconds, findTot, airLine, Send, sendError };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoOlivia = api;
})(typeof window !== 'undefined' ? window : globalThis);
