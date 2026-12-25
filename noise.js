/* The noise tools over the open protocol (NOISE_STATE 0xA9, noise cap bit 24 in docs/protocol.md): the state in plain
 * words, and the menu items the app changes them by with SET_VALUE, found by label. No outside code. */
(function (root) {
  'use strict';
  const F = { NR: 0x01, NB: 0x02, AUTO: 0x04, MANUAL: 0x08, TONE: 0x10 };
  // DSP Mode's values, in the DSP key's order: NR and the auto notch go together, the rest one at a time
  const MODES = ['OFF', 'NR', 'NOTCH', 'NR+NOTCH', 'MAN NOTCH', 'TONE'];
  const LABELS = { mode: 'DSP Mode', nb: 'DSP NB', type: 'DSP NR Type', hz: 'DSP Notch Freq', width: 'DSP Notch Width',
    gain: 'DSP LMS Gain', tc: 'DSP NB Time' };
  const modeOf = flags => (flags & F.MANUAL ? 4 : flags & F.TONE ? 5 : (flags & F.NR ? 1 : 0) + (flags & F.AUTO ? 2 : 0));
  // DSP Mode's value with one of NR, AUTO, MANUAL or TONE turned on or off; turning one on turns off what can't run beside it
  function modeWith(flags, bit, on) {
    let f = flags & (F.NR | F.AUTO | F.MANUAL | F.TONE);
    if (!on) f &= ~bit;
    else if (bit === F.MANUAL || bit === F.TONE) f = bit;
    else f = (f & (F.NR | F.AUTO)) | bit;
    return modeOf(f);
  }
  const flagsOf = mode => (mode === 4 ? F.MANUAL : mode === 5 ? F.TONE : (mode & 1 ? F.NR : 0) | (mode & 2 ? F.AUTO : 0));   // modeOf, back
  // The front panel's NR key and DSP held, as the radio's (pmr171_uikeys_glue.c UK_A_NR, UK_A_NR_OFF). flags(): what
  // NOISE_STATE holds now; set(mode): sets DSP Mode and gives what the radio holds after. One press at a time.
  class Keys {
    constructor(flags, set) { this.flags = flags; this.set = set; this.was = 1; this.last = Promise.resolve(); }   // was: NR, when it was never on
    run(f) { const p = this.last.then(f); this.last = p.catch(() => null); return p; }
    nr() {
      return this.run(async () => {
        const on = !(this.flags() & F.NR), now = !!(flagsOf(await this.set(modeWith(this.flags(), F.NR, on))) & F.NR);
        return (now === on ? 'NR ' : 'The radio kept NR ') + (now ? 'on.' : 'off.');
      });
    }
    dspHeld() {
      return this.run(async () => {
        const m = modeOf(this.flags());
        if (m) this.was = m;
        const now = await this.set(m ? 0 : this.was);
        return now ? 'DSP on: ' + MODES[now] + '.' : 'DSP off.';
      });
    }
  }
  function summary(m) {
    return { nr: !!(m.flags & F.NR), nb: !!(m.flags & F.NB), auto: !!(m.flags & F.AUTO), manual: !!(m.flags & F.MANUAL),
      tone: !!(m.flags & F.TONE), mode: MODES[modeOf(m.flags)], type: m.nr_type ? 'LMS' : 'spectral',
      pulses: m.nb_pulses, hz: m.notch_hz, width: m.notch_bw_hz };
  }
  // { key: menu item } for the LABELS this radio's menu has (MENU_ITEM frames, or the settings model's items)
  function find(items) {
    const out = {};
    for (const k in LABELS) {
      const i = items.find(x => x.kind !== 0 && String(x.label).toLowerCase() === LABELS[k].toLowerCase());
      if (i) out[k] = i;
    }
    return out;
  }
  // SET_VALUE on one of them; the radio answers SETTING, and NOISE_STATE follows when the state changed
  function send(session, items, key, value) {
    const i = items[key];
    if (!i) return Promise.reject(new Error(LABELS[key] + " is not in this radio's menu"));
    const T = (root.Oproto || require('./oproto.js')).T;
    return session.request(T.SET_VALUE, { item: i.item, value }, [T.SETTING]);
  }
  const api = { F, MODES, LABELS, modeOf, modeWith, flagsOf, Keys, summary, find, send };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoNoise = api;
})(typeof window !== 'undefined' ? window : globalThis);
