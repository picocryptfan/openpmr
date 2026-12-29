/* The antenna tuner over the open protocol (TUNER_STATE 0xA8, tuner cap bit 23 in docs/protocol.md): the T in plain
 * words, the last tune's end, and the menu items the app reads and switches it by (SET_VALUE), found by label.
 * TUNER_STATE has no on/off and no T of its own: the T is worked out here from it and the "Antenna tuner" setting,
 * by the radio's rule (firmware/tuner/tuner.c tun_icon). A radio with bit 3 of the second capability word takes
 * TUNER_CTL (0xD7): Control starts and stops a tune by it. */
(function (root) {
  'use strict';
  const STATES = ['bypassed', 'matched', 'tuning'];
  const BANDS = ['160 m', '80 m', '60 m', '40 m', '30 m', '20 m', '17 m', '15 m', '12 m', '10 m', '6 m', '4 m'];
  // tun_result_t's words, as the radio shows them (firmware/tuner/tuner.c tun_result_text); 0: running or none
  const ENDS = ['', 'Matched', 'Match recalled', 'No match: bypassed', 'Step limit: bypassed', 'Time limit: bypassed',
    'TX not allowed here', 'Protection tripped', 'Stopped', 'PTT pressed', 'Power not lowest', 'Radio left TX',
    'No forward power', 'No tuner on this model', "Outside the tuner's range", 'Tuning', 'Bad tuner setting',
    'Bypass within limit', 'No tune step', 'Low power', 'No tune in narrow FM here'];
  // 18-20 as firmware/tuner/tuner.c's tun_result_text: 18 is no longer sent (kept so the codes stay), 19 a tune
  // with no band row whose forward read under the floor, 20 FM at 2.5 kHz deviation on the direct path (from 30 MHz on the PMR-171), refused at the start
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
  // the line a tune's end gets. End 0 after a tune is the full 3 s of the carrier for an outside tuner (Hold TUNE), which
  // the radio doesn't call matched or not: its last SWR is said. 0 none read, 0xFFFF as much reflected as sent
  const doneText = f => (f.end !== 0 ? 'The tune ended: ' + endText(f.end) + '.'
    : 'The carrier ended after 3 s: ' + (!f.swr_x100 ? 'SWR not read.' : f.swr_x100 > 1000 ? 'SWR over 10.' : 'SWR ' + (f.swr_x100 / 100).toFixed(1) + '.'));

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
  // why the radio refused a start (docs/protocol.md, TUNER_CTL): ERROR 7's detail, and ERROR 9's past PTT_STATE's codes
  const BUSY = { 1: 'the radio is transmitting, or something asks it to', 2: 'the SWR sweep is running',
    3: 'a scan is running: stop it first', 4: 'a channel or frequency change is still going in: press again',
    5: 'the last carrier ended under 2 s ago: wait, then press again',
    6: '3 tries without a match: wait 30 s, then press again' };
  const NO = { 129: "the tuner's relays failed", 130: "this board's tuner relays are not tested yet", 131: "outside the tuner's range",
    132: 'no tune in FM from 28 MHz', 133: 'the tune needs more power than Watt protection allows', 134: 'a tuner setting is out of range',
    135: 'no 7 W step is known on this band: set the power and key CW instead',
    136: 'the power is held down while the PA cools: wait, then press again' };
  function refusal(code, detail) {
    const O = root.Oproto || require('./oproto.js');
    if (code === O.Err.BUSY && BUSY[detail]) return BUSY[detail];
    if (code === O.Err.TX_REFUSED && detail) return NO[detail] || (detail < 128 ? O.txCheckText(detail) : 'check ' + detail);
    if (code === O.Err.LISTEN_ONLY) return 'this page has no control';
    return O.ERRORS[code] || 'code ' + code;
  }

  // The app's Tune and Stop for one session. A tune transmits, so a start goes out only from press(), which the button's
  // own click calls (tuner-ui.js) and nothing else does: it is sent at once or not at all, never queued behind another
  // request, kept, or sent again. The one stop (txstop.js, hub) shows the tune from the press and stops it.
  // o: hub, say(text), timer (setTimeout or a stand-in, null for none).
  const ANSWER_MS = 2000;
  class Control {
    constructor(session, o) {
      this.s = session; this.hub = o.hub; this.say = o.say; this.asked = null; this.tuning = false; this.mine = false;
      this.start = -1;   // the last start's sequence: a late refusal carries it too
      this.timer = 'timer' in o ? o.timer : (fn, ms) => setTimeout(fn, ms);   // called as the page's own: a browser refuses it as this object's
    }
    can() { const O = root.Oproto || require('./oproto.js'); return this.s.connected && this.s.has2(O.Cap2.TUNE); }
    busy() { return this.tuning || !!this.asked; }
    send(action) { const T = (root.Oproto || require('./oproto.js')).T; return this.s.send(T.TUNER_CTL, { action }); }
    press() {
      const O = root.Oproto || require('./oproto.js');
      if (!this.can() || this.busy()) return false;
      if (this.s.access !== O.Access.CONTROL) { this.say('Ask for control first: a tune transmits.'); return false; }
      const seq = this.send(1);
      if (seq < 0) { this.say('Not connected.'); return false; }
      const asked = this.asked = { seq };
      this.start = seq;
      this.mine = true;
      this.hub.report('tune', true);
      this.say('Tune sent.');
      if (this.timer) {
        const h = this.timer(() => { if (this.asked === asked) this.noAnswer(); }, ANSWER_MS);
        if (h && h.unref) h.unref();
      }
      return true;
    }
    // no control needed; true: sent, and the radio's TUNER_STATE confirms it
    stop() { return this.can() && this.send(0) >= 0; }
    noAnswer() {
      this.asked = null; this.mine = false;
      this.stop();
      this.say("The radio didn't answer the tune: Stop was sent. Check the radio.");
      if (!this.tuning) this.hub.drop('tune');
    }
    // the page is closed or hidden: the tune it started ends
    leave() { return this.mine && this.busy() && this.stop(); }
    // every TUNER_STATE, an answer or a push; seq: its sequence, the start's own for its answer
    state(f, seq) {
      const answer = !!this.asked && seq === this.asked.seq, was = this.tuning;
      this.tuning = f.state === 2;
      if (answer) this.asked = null;
      else if (this.asked && !this.tuning) return;   // a push from before the start: its answer is still to come
      if (this.tuning) { this.hub.report('tune', true); if (this.mine && !was) this.say('Tuning: the radio is transmitting. Stop or Esc ends it.'); return; }
      if (answer) {
        this.mine = false;
        this.say('The stored match for this frequency is switched in. Nothing was transmitted.');
        this.hub.drop('tune');
        return;
      }
      this.hub.report('tune', false);
      if (was && this.mine) this.say(doneText(f));
      if (was) this.mine = false;
    }
    // an ERROR about TUNER_CTL, the answer or a later one (the radio changed before it could start)
    error(f) {
      const T = (root.Oproto || require('./oproto.js')).T;
      if (f.about_type !== T.TUNER_CTL) return false;
      this.say('Not tuning: ' + refusal(f.code, f.detail) + '.');
      if (this.asked && f.about_seq === this.asked.seq) {
        this.asked = null; this.mine = false;
        if (!this.tuning) this.hub.drop('tune');
      } else if (f.about_seq === this.start) this.mine = false;   // refused after its answer: the TUNER_STATE behind it says no other end
      return true;
    }
    closed() { this.asked = null; this.start = -1; this.tuning = this.mine = false; this.hub.drop('tune'); this.hub.noSource('tune'); }
  }
  const api = { BUSY, NO, refusal, ANSWER_MS, Control, STATES, BANDS, ENDS, FAILED, LABELS, T_TEXT, endText, doneText, bandText, swrText, Tracker, find, setOn };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoTuner = api;
})(typeof window !== 'undefined' ? window : globalThis);
