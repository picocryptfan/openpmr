/* VFO A/B, A=B, split, RIT and XIT over the open protocol (VFO_CTL 0xA3, cap bit 21, protocol 1.8 in
 * docs/protocol.md): the radio's own A/B, A/B held, SPLIT and R/X keys. What the radio holds is read from STATE:
 * flags bit 1 split, bit 2 VFO B, and its RIT and XIT in Hz. No outside code. */
(function (root) {
  'use strict';
  const A = { SWAP: 0, VFO_A: 1, VFO_B: 2, COPY: 3, SPLIT: 4, RIT: 5, XIT: 6 };
  const OFFSET_MAX = 1200, OFFSET_STEP = 20, F_SPLIT = 0x02, F_VFO_B = 0x04;
  const view = s => ({ vfo: s && (s.flags & F_VFO_B) ? 'B' : 'A', split: !!(s && (s.flags & F_SPLIT)),
    rit: (s && s.rit_hz) || 0, xit: (s && s.xit_hz) || 0 });
  // An offset as the radio keeps it: the nearest 20 Hz (half away from 0), held to +-1200; not a number is 0
  function offset(hz) {
    const n = Number(hz);
    if (!Number.isFinite(n)) return 0;
    const v = Math.sign(n) * Math.round(Math.abs(n) / OFFSET_STEP) * OFFSET_STEP;
    return Math.max(-OFFSET_MAX, Math.min(OFFSET_MAX, v)) || 0;
  }
  // VFO_CTL's fields for a control: 'swap', 'a', 'b', 'copy', 'split' (value: on), 'rit' or 'xit' (value: Hz)
  function request(what, value) {
    switch (what) {
      case 'swap': return { action: A.SWAP, value: 0 };
      case 'a': return { action: A.VFO_A, value: 0 };
      case 'b': return { action: A.VFO_B, value: 0 };
      case 'copy': return { action: A.COPY, value: 0 };
      case 'split': return { action: A.SPLIT, value: value ? 1 : 0 };
      case 'rit': return { action: A.RIT, value: offset(value) };
      case 'xit': return { action: A.XIT, value: offset(value) };
      default: throw new Error('no VFO control ' + what);
    }
  }
  const signed = hz => (hz > 0 ? '+' : '') + hz + ' Hz';
  function summary(s) {
    const v = view(s), out = ['VFO ' + v.vfo];
    if (v.split) out.push('split: TX on VFO ' + (v.vfo === 'A' ? 'B' : 'A'));
    if (v.rit) out.push('RIT ' + signed(v.rit));
    if (v.xit) out.push('XIT ' + signed(v.xit));
    return out.join(', ');
  }
  const api = { A, OFFSET_MAX, OFFSET_STEP, view, offset, request, summary };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoVfo = api;
})(typeof window !== 'undefined' ? window : globalThis);
