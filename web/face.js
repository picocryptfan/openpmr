/* SPDX-License-Identifier: GPL-3.0-or-later
 * The front panel's captions. settings-ui.js draws the keys from settings.js PANELS; this says what stands under one. */
(function (root) {
  'use strict';
  // A key's caption: the state the radio shows for it, by the kind its PANELS row names in captions; '' for a key with
  // none, or none known yet. v: screen.js status() as the status line shows it; hz: the dial's frequency.
  function caption(p, name, v, hz) {
    const kind = p && p.captions && p.captions[name];
    if (!kind || !v) return '';
    if (kind === 'band') {
      const L = root.OprotoLog || require('./log.js'), b = hz ? L.bandOf(hz) : '';
      return b ? b.replace(/^([\d.]+)(c?m)$/, '$1 $2') : '';
    }
    if (kind === 'mode') return v.mode && v.mode !== 'Mode' ? v.mode : '';
    if (kind === 'filter') return v.filter && v.filter !== 'Filter' ? v.filter.replace(/ kHz$/, 'k').replace(/ Hz$/, '') : '';
    if (kind === 'rx') return v.rx || '';
    if (kind === 'nr') return (v.nr || '').replace(/^NR ?/, '');
    if (kind === 'power') return (v.pa || '').replace(/^PA ?/, '');
    return '';
  }

  const api = { caption };
  root.PmrFace = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
