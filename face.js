/* SPDX-License-Identifier: GPL-3.0-or-later
 * dash-panel: the front panel around the screen (docs/app-dashboard.md § 2, § 8 job 3). settings-ui.js draws the keys
 * from settings.js PANELS; this file holds what it needs without a page, so the tests run it with fakes: which side of
 * the screen each block sits, a key's caption, and the knob's drag, wheel and keys. PTT is app.js's (window.pmrPtt). */
(function (root) {
  'use strict';
  const DRAG_PX = 12;        // a step per 12 px dragged up or down, as the dial's drag (screen.js DRAG_PX)
  const DEG_PER_STEP = 15;   // a step per 15 degrees dragged around the knob: 24 a turn
  const MOVED_PX = 4;        // a press on the ring that moved less than this turned nothing

  // The blocks left and right of the screen, by each block's side in its PANELS row ('left'; any other: right)
  function sides(p) {
    const out = { left: [], right: [] };
    if (p) for (const b of p.blocks) out[b.side === 'left' ? 'left' : 'right'].push(b);
    return out;
  }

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

  // The knob. act('turn', n): n steps, up for clockwise; act('drag'): a drag over its cap began; act('press'): the knob's press from the keyboard (a tap on its
  // cap is the cap's own key button). ring: the knob's ring (addEventListener, setPointerCapture, getBoundingClientRect).
  // A drag that starts on the ring turns it by the angle around its centre (clockwise up); one that starts on the cap
  // and moves MOVED_PX up or down turns it by the distance (up is up, easier on a tablet), and takes the pointer from the
  // cap, so the cap's key gets no press or hold; a tap on the cap stays the cap's press. The wheel turns a step a notch.
  // ArrowUp and ArrowRight turn a step up, ArrowDown and ArrowLeft down, PageUp and PageDown ten, Enter and Space press
  // it; each is kept from the page, whose own arrows tune the dial and whose Space is PTT. onTurn(deg): the cap's angle,
  // so its dimple turns as it tunes. One mapping per drag: around and up-and-down disagree on the ring's sides.
  class Knob {
    constructor(act, onTurn) { this.act = act; this.onTurn = onTurn || null; this.deg = 0; this.drag = null; }
    turn(n) {
      if (!n) return;
      this.deg = (this.deg + n * DEG_PER_STEP) % 360;
      if (this.onTurn) this.onTurn(this.deg);
      this.act('turn', n);
    }
    bind(ring, cap) {
      const onCap = t => !!cap && (t === cap || (typeof cap.contains === 'function' && cap.contains(t)));
      ring.addEventListener('pointerdown', e => {
        if (e.button !== 0) return;
        const r = ring.getBoundingClientRect(), cx = r.left + r.width / 2, cy = r.top + r.height / 2, around = !onCap(e.target);
        if (around) {
          try { ring.setPointerCapture(e.pointerId); } catch (_) { return; }
          if (e.preventDefault) e.preventDefault();
        }
        this.drag = { id: e.pointerId, around, held: around, cx, cy, y: e.clientY, a: Math.atan2(e.clientY - cy, e.clientX - cx),
          r: Math.hypot(e.clientX - cx, e.clientY - cy), deg: 0, sent: 0 };
      });
      ring.addEventListener('pointermove', e => {
        const d = this.drag;
        if (!d || e.pointerId !== d.id) return;
        let total;
        if (d.around) {
          const a = Math.atan2(e.clientY - d.cy, e.clientX - d.cx), r = Math.hypot(e.clientX - d.cx, e.clientY - d.cy);
          let da = a - d.a;
          if (da > Math.PI) da -= 2 * Math.PI; else if (da < -Math.PI) da += 2 * Math.PI;
          if (r >= MOVED_PX && d.r >= MOVED_PX) d.deg += da * 180 / Math.PI;   // the centre has no angle
          d.a = a; d.r = r;
          total = Math.trunc(d.deg / DEG_PER_STEP);
        } else {
          if (!d.held) {
            if (Math.abs(e.clientY - d.y) < MOVED_PX) return;
            try { ring.setPointerCapture(e.pointerId); } catch (_) { this.drag = null; return; }
            d.held = true;
            this.act('drag');   // the cap's own press is given up: its hold timer never sends a hold before the turns
          }
          total = Math.trunc((d.y - e.clientY) / DRAG_PX);
        }
        if (total !== d.sent) { const n = total - d.sent; d.sent = total; this.turn(n); }
      });
      for (const ev of ['pointerup', 'pointercancel', 'lostpointercapture']) ring.addEventListener(ev, e => { if (this.drag && e.pointerId === this.drag.id) this.drag = null; });
      ring.addEventListener('wheel', e => {
        if (e.preventDefault) e.preventDefault();
        this.turn(e.deltaY < 0 ? 1 : e.deltaY > 0 ? -1 : 0);
      }, { passive: false });
      ring.addEventListener('keydown', e => {
        if (e.ctrlKey || e.metaKey || e.altKey || onCap(e.target)) return;
        const n = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
        const press = e.key === 'Enter' || e.key === ' ';
        if (!n && !press) return;
        if (e.preventDefault) e.preventDefault();
        if (e.stopPropagation) e.stopPropagation();
        if (n) this.turn(n); else if (!e.repeat) this.act('press');
      });
    }
  }

  const api = { DRAG_PX, DEG_PER_STEP, MOVED_PX, sides, caption, Knob };
  root.PmrFace = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
