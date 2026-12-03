/* Satellites over the open protocol (SAT_LIST 0xAA, SAT_SET 0xAB, SAT_CLEAR 0xAC, SAT_CTL 0xAD, SAT_STATE 0xAE,
 * satellite cap bit 25 in docs/protocol.md): TLE text split into sets, SAT_SET's payload, the radio's list, and
 * SAT_STATE in plain words. No fetch here: the sets are pasted or read from a file. A later job could fetch a
 * TLE source (a GP element set in TLE form) when the user asks, and pass its text to split(). No outside code. */
(function (root) {
  'use strict';
  const SLOTS = 16, NAME_MAX = 24, LINE = 69, ALL = 0xFF;
  const STATES = ['off', 'tracking', 'held: keyed, the correction waits for receive', 'refused: no time (GPS or the app)',
    'refused: no position (GPS or the app)', 'refused: empty slot', 'refused: no orbit', 'refused: no downlink'];
  // ERROR 3's detail on SAT_SET: the core's reason (firmware/sat/sat.h sat_err, negated)
  const REASONS = { 1: 'a line is the wrong length or has a stray character', 2: 'a line\'s checksum is wrong',
    3: 'a field is not a number', 4: 'the two lines name different satellites', 5: 'elements out of range',
    6: 'a deep-space orbit (period of 225 min or more), not tracked yet', 7: 'no orbit (decayed)' };
  const SRC = ['none', 'GPS', 'the app'];

  // pasted text or a file: sets of a name line (optional) then lines 1 and 2
  function split(text) {
    const lines = String(text).split(/\r?\n/).map(l => l.replace(/\s+$/, '')).filter(l => l.length);
    const out = [];
    for (let i = 0; i < lines.length; i++) {
      const l1 = lines[i], l2 = lines[i + 1];
      if (l1.startsWith('1 ') && l2 && l2.startsWith('2 ')) {
        const prev = i > 0 && !lines[i - 1].startsWith('1 ') && !lines[i - 1].startsWith('2 ') ? lines[i - 1] : '';
        const name = (prev.replace(/^0 /, '').trim() || l1.slice(2, 7).trim()).slice(0, NAME_MAX);
        out.push({ name, l1, l2 });
        i++;
      }
    }
    return out;
  }

  function setPayload(slot, name, l1, l2) {
    const n = new TextEncoder().encode(name);
    if (!(slot >= 0 && slot < SLOTS)) throw new Error('SAT_SET: slot ' + slot);
    if (n.length < 1 || n.length > NAME_MAX) throw new Error('SAT_SET: a name of 1-24 bytes');
    if (l1.length !== LINE || l2.length !== LINE) throw new Error('SAT_SET: each line is 69 characters');
    const out = new Uint8Array(2 + n.length + 2 * LINE);
    out[0] = slot; out[1] = n.length; out.set(n, 2);
    for (let i = 0; i < LINE; i++) { out[2 + n.length + i] = l1.charCodeAt(i) & 0x7F; out[2 + n.length + LINE + i] = l2.charCodeAt(i) & 0x7F; }
    return out;
  }

  function listPayload(slots) {
    const parts = [SLOTS];
    for (let i = 0; i < SLOTS; i++) {
      const s = slots[i], name = s ? new TextEncoder().encode(s.name).subarray(0, NAME_MAX) : new Uint8Array(0);
      const cat = s ? s.cat >>> 0 : 0, ep = s ? s.epoch_s >>> 0 : 0;
      parts.push(s ? 1 : 0, cat & 255, (cat >> 8) & 255, (cat >> 16) & 255, cat >>> 24, ep & 255, (ep >> 8) & 255, (ep >> 16) & 255, ep >>> 24, name.length, ...name);
    }
    return Uint8Array.from(parts);
  }

  function listParse(p) {
    if (!p.length) return null;   // an ask
    const dv = new DataView(p.buffer, p.byteOffset, p.byteLength), out = [];
    let at = 1;
    for (let i = 0; i < p[0]; i++) {
      if (at + 10 > p.length) throw new Error('SAT_LIST: short');
      const nl = p[at + 9];
      if (nl > NAME_MAX || at + 10 + nl > p.length) throw new Error('SAT_LIST: bad name');
      out.push({ slot: i, present: !!p[at], cat: dv.getUint32(at + 1, true), epoch_s: dv.getUint32(at + 5, true),
        name: new TextDecoder().decode(p.subarray(at + 10, at + 10 + nl)) });
      at += 10 + nl;
    }
    if (at !== p.length) throw new Error('SAT_LIST: long');
    return out;
  }

  const hhmm = s => s ? new Date(s * 1000).toISOString().slice(11, 19) + ' UTC' : '-';
  function summary(m) {
    return { state: STATES[m.state] || String(m.state), tracking: m.state === 1 || m.state === 2,
      az: (m.az_x10 / 10).toFixed(1), el: (m.el_x10 / 10).toFixed(1), rate: (m.rate_mms / 1e6).toFixed(3),
      rx: m.rx_hz, tx: m.tx_hz, time: SRC[m.time_src] || '?', pos: SRC[m.pos_src] || '?',
      pass: m.rise_s ? hhmm(m.rise_s) + ' to ' + hhmm(m.set_s) + ', peak ' + m.peak_el + ' deg at ' + hhmm(m.peak_s) : 'none in the next day' };
  }
  const reason = d => REASONS[d] || 'reason ' + d;

  const api = { SLOTS, NAME_MAX, LINE, ALL, STATES, REASONS, split, setPayload, listPayload, listParse, summary, reason };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoSat = api;
})(typeof window !== 'undefined' ? window : this);
