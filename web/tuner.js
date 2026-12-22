/* The antenna tuner over the open protocol (TUNER_STATE 0xA8, tuner cap bit 23 in docs/protocol.md): the T in plain
 * words, the last tune's end, and the menu items the app reads and switches it by (SET_VALUE), found by label.
 * TUNER_STATE has no on/off and no T of its own: the T is worked out here from it and the "Antenna tuner" setting,
 * by the radio's rule (firmware/tuner/tuner.c tun_icon). The link has no tune request: a tune starts on the radio. */
(function (root) {
  'use strict';
  const STATES = ['bypassed', 'matched', 'tuning'];
  const BANDS = ['160 m', '80 m', '60 m', '40 m', '30 m', '20 m', '17 m', '15 m', '12 m', '10 m', '6 m', '4 m'];
  // tun_result_t's words, as the radio shows them (firmware/tuner/tuner.c tun_result_text); 0: running or none
  const ENDS = ['', 'Matched', 'Match recalled', 'No match: bypassed', 'Step limit: bypassed', 'Time limit: bypassed',
    'TX not allowed here', 'Protection tripped', 'Stopped', 'PTT pressed', 'Power not lowest', 'Radio left TX',
    'No forward power', 'No tuner on this model', "Outside the tuner's range", 'Tuning', 'Bad tuner setting',
    'Bypass within limit', 'No tune step', 'Low power', 'No tune in FM from 28 MHz'];
  // 18-20 as firmware/tuner/tuner.c's tun_result_text: 18 is no longer sent (kept so the codes stay), 19 a tune
  // with no band row whose forward read under the floor, 20 FM from 28 MHz, refused at the start
  // the ends of a tune that ran and bypassed (the radio's end_abort and end_search: its grey T); 13-16 refuse a start
  // and leave the T as it was
  const FAILED = new Set([3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 19]);   // 19: low power, ended bypassed (tuner.c end_abort)
  // 6, the TX policy, also ends a start the radio refused (tun_start): its failed flag stays as it was then. Only a
  // tune already running that the policy stopped before its key-up sets it (end_abort), so 6 counts after tuning.
  const POLICY = 6;
  // the ends of a good tune, which clear failed (end_search): 1 matched, 2 recalled, 17 bypass read within the accept
  // limit and no set better (the stock's search), which leaves the T as on, not matched
  const GOOD = new Set([1, 2, 17]);
  const LABELS = { on: 'Antenna tuner', accept: 'Tuner accepts SWR' };
  const T_TEXT = { off: 'Off', on: 'On', tuning: 'Tuning', matched: 'Matched', failed: 'Failed', unknown: '-' };

  const endText = e => (e === 0 ? 'none' : ENDS[e] || 'reason ' + e);
  const bandText = b => (b < BANDS.length ? BANDS[b] : 'none');
  const swrText = x => (x ? (x / 100).toFixed(2) : '-');

  // The T from TUNER_STATE frames and the on setting, frame by frame: failed holds from a tune's failed end until a
  // match, a band change, the tuner switched off, or a later tune's own end.
  class Tracker {
    constructor() { this.frame = null; this.on = null; this.failed = false; }
    state(f) {
      const p = this.frame;
      if (f.state === 1) this.failed = false;
      else if (!p || p.state === 2 || p.end !== f.end) {
        if (FAILED.has(f.end) && f.state === 0 && (f.end !== POLICY || (p && p.state === 2))) this.failed = true;
        else if (GOOD.has(f.end)) this.failed = false;
      } else if (p.band !== f.band) this.failed = false;
      this.frame = f;
      return this.t();
    }
    setOn(v) { this.on = !!v; if (!v) this.failed = false; return this.t(); }
    t() {
      if (this.on === null) return 'unknown';
      if (!this.on) return 'off';
      const f = this.frame;
      if (f && f.state === 2) return 'tuning';
      if (f && f.state === 1) return 'matched';
      return this.failed ? 'failed' : 'on';
    }
    summary() {
      const f = this.frame, t = this.t();
      return { t, text: T_TEXT[t], state: f ? STATES[f.state] || 'state ' + f.state : '-', band: f ? bandText(f.band) : '-',
        swr: f ? swrText(f.swr_x100) : '-', readings: f ? f.readings : 0, end: f ? endText(f.end) : '-' };
    }
  }

  // { key: menu item } for the LABELS this radio's menu has
  function find(items) {
    const out = {};
    for (const k in LABELS) {
      const i = items.find(x => x.kind !== 0 && String(x.label).toLowerCase() === LABELS[k].toLowerCase());
      if (i) out[k] = i;
    }
    return out;
  }
  // The tuner on or off by SET_VALUE on "Antenna tuner": the radio answers SETTING as stored, or ERROR when it refuses
  // (while transmitting, as its own menu does). It switches only the tuner: no tune, no key-up.
  function setOn(session, items, on) {
    const i = items.on;
    if (!i) return Promise.reject(new Error(LABELS.on + " is not in this radio's menu"));
    const T = (root.Oproto || require('./oproto.js')).T;
    return session.request(T.SET_VALUE, { item: i.item, value: on ? 1 : 0 }, [T.SETTING]);
  }
  const api = { STATES, BANDS, ENDS, FAILED, LABELS, T_TEXT, endText, bandText, swrText, Tracker, find, setOn };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoTuner = api;
})(typeof window !== 'undefined' ? window : globalThis);
