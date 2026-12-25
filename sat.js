/* Satellites over the open protocol (SAT_LIST 0xAA, SAT_SET 0xAB, SAT_CLEAR 0xAC, SAT_CTL 0xAD, SAT_STATE 0xAE,
 * satellite cap bit 25 in docs/protocol.md): TLE text split into sets, SAT_SET's payload, the radio's list, and
 * SAT_STATE in plain words. The sets are pasted, read from a file, or fetched (when the user asks) from CelesTrak's
 * GP data for the amateur group in TLE form, the one outside address the app reads. No outside code. */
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
  const FETCH_URL = 'https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle';
  const STALE_DAYS = 7, DAY_MS = 86400000, DEEP_MIN = 225;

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

  // a fetched group: split()'s sets with the catalogue number and period (line 2's mean motion, columns 53-63);
  // a period of 225 min or more is deep space, which the radio refuses today
  function group(text) {
    return split(text).map(t => {
      const mm = Number(t.l2.slice(52, 63)), period = mm > 0 ? 1440 / mm : 0;
      return Object.assign({}, t, { cat: t.l1.slice(2, 7).trim(), period_min: period, deep: !(period > 0) || period >= DEEP_MIN });
    });
  }

  // a set's epoch (ms) from line 1, columns 19-32: the year's last two digits (57-99 the 1900s), then the day of
  // the year with its fraction (1.0 is 1 January at 00:00 UTC); null when they don't read as one
  function epochMs(l1) {
    const f = typeof l1 === 'string' ? l1.slice(18, 32) : '';
    if (!/^\d{2}[ \d]{2}\d\.\d+$/.test(f)) return null;
    const yy = Number(f.slice(0, 2)), day = Number(f.slice(2));
    if (!(day >= 1 && day < 367)) return null;
    return Date.UTC(yy < 57 ? 2000 + yy : 1900 + yy, 0, 1) + (day - 1) * DAY_MS;
  }

  // the sets' age from their epochs (ms), the oldest shown; past 7 days the section asks for a fetch
  function age(epochs_ms, now_ms) {
    const e = (epochs_ms || []).filter(x => Number.isFinite(x));
    if (!e.length) return { days: null, stale: true, text: 'No sets listed: fetch the sets, or paste them.' };
    const ms = Math.max(0, now_ms - Math.min(...e)), days = Math.floor(ms / DAY_MS), stale = ms > STALE_DAYS * DAY_MS;
    return { days, stale, text: 'Oldest set\'s epoch: ' + (days === 0 ? 'today' : days === 1 ? '1 day ago' : days + ' days ago') +
      (stale ? ', older than 7 days: fetch the sets again.' : '.') };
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
  // Track (f: SAT_CTL's fields) and Stop. Stop goes at once, and takes back every Track still
  // waiting its turn; tag.cancelled then says so to the caller. One waiting for the app's position is the view's own.
  function track(s, f, tag) { return s.request(0xAD, Object.assign({}, f, { action: 1 }), [0xAE], null, { tag, group: 'sat' }); }
  function stop(s) {
    return s.requestNow(0xAD, { action: 0, slot: 0, down_hz: 0, up_hz: 0, pos: 0, lat_e7: 0, lon_e7: 0, alt_dm: 0 }, [0xAE], 'sat');
  }
  const reason = d => REASONS[d] || 'reason ' + d;

  const api = { SLOTS, NAME_MAX, LINE, ALL, STATES, REASONS, FETCH_URL, STALE_DAYS, split, group, epochMs, age, setPayload, listPayload, listParse, summary, track, stop, reason };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoSat = api;
})(typeof window !== 'undefined' ? window : this);
