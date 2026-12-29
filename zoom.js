/* Hands on the picture: a finger or the mouse dragged sideways tunes, two fingers or the wheel zoom about where they are,
 * a tap tunes to where it was. Up and down scrolls the page (touch-action in index.html). No drawing here, and no radio: app.js says what each does. */
(function (root) {
  'use strict';
  const FAR = 8;   // pixels a finger may slip and still be a tap
  class Hand {
    /* o: span(): Hz now; hz(x): what is at x; zoom(span, x, hz): show span with hz at x; drag(hz, done): tune by hz, from where it began;
     * tap(x): tune there. x in CSS pixels from the picture's left. width(): how wide it is */
    constructor(o) { this.o = o; this.on = new Map(); this.kind = ''; this.swallow = false; }
    down(id, x, y) {
      if (!this.on.size) { this.kind = ''; this.swallow = false; this.span = this.o.span(); }
      this.on.set(id, { x, y, x0: x, y0: y });
      if (this.on.size === 2) { if (this.kind === 'drag') this.o.drag(this.by, true); this.kind = 'pinch'; this.swallow = true; const [a, b] = this.on.values(); this.apart = Math.max(20, Math.hypot(a.x - b.x, a.y - b.y)); this.span = this.o.span(); this.held = this.o.hz((a.x + b.x) / 2); }
    }
    move(id, x, y) {   // true: it was ours
      const p = this.on.get(id); if (!p) return false; p.x = x; p.y = y;
      if (this.kind === 'pinch') { if (this.on.size < 2) return true; const [a, b] = this.on.values(); this.o.zoom(this.span * this.apart / Math.max(20, Math.hypot(a.x - b.x, a.y - b.y)), (a.x + b.x) / 2, this.held); return true; }
      if (!this.kind && Math.abs(x - p.x0) > FAR && Math.abs(x - p.x0) > Math.abs(y - p.y0)) { this.kind = 'drag'; this.swallow = true; this.from = x; }
      if (this.kind !== 'drag') return false;
      this.by = -(x - this.from) * this.span / this.o.width(); this.o.drag(this.by, false); return true;
    }
    up(id) { if (!this.on.delete(id)) return; if (this.kind === 'drag') { this.kind = 'over'; this.o.drag(this.by, true); } }
    tap(x) { if (this.swallow) { this.swallow = false; return; } this.o.tap(x); }   // the click after a drag or a pinch is none
    wheel(dy, x, lines) { const d = lines ? dy * 40 : dy; this.o.zoom(this.o.span() * Math.exp(Math.max(-240, Math.min(240, d)) * 0.0022), x, this.o.hz(x)); }
    listen(el) {
      const at = e => e.clientX - el.getBoundingClientRect().left;
      el.addEventListener('pointerdown', e => { if (e.button) return; this.down(e.pointerId, at(e), e.clientY); if (el.setPointerCapture) el.setPointerCapture(e.pointerId); });
      el.addEventListener('pointermove', e => { this.over = at(e); if (this.move(e.pointerId, at(e), e.clientY)) e.preventDefault(); });
      for (const t of ['pointerup', 'pointercancel', 'lostpointercapture']) el.addEventListener(t, e => this.up(e.pointerId));
      el.addEventListener('pointerleave', () => { this.over = undefined; });
      el.addEventListener('wheel', e => { if (e.ctrlKey && !e.deltaY) return; e.preventDefault(); this.wheel(e.deltaY, at(e), e.deltaMode === 1); }, { passive: false });
      el.addEventListener('click', e => this.tap(at(e)));
    }
  }
  /* Where the picture's middle goes: hz at x of a picture width wide showing span; held inside what there is, middle +- half. */
  const centreFor = (hz, x, width, span) => hz - (x / width - 0.5) * span;
  const inside = (centre, span, middle, half) => (span >= 2 * half ? middle : Math.max(middle - half + span / 2, Math.min(middle + half - span / 2, centre)));
  const api = { Hand, centreFor, inside, FAR };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.PmrZoom = api;
})(typeof window !== 'undefined' ? window : globalThis);
