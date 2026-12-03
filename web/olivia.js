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
  const api = { MODE, SOURCE, NOTICE, PAIRS, LABELS, CENTRE, PAIR_DEFAULT, pairName, pairValue, centreOk, find, send, run, Rx };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoOlivia = api;
})(typeof window !== 'undefined' ? window : globalThis);
