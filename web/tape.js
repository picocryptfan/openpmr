/* The tuning tape: the scale between the spectrum and the waterfall, in place of the drawn round knob. Dragged sideways
 * the frequency moves under the pointer; a tap tunes there; the wheel, the arrows and the keys at its ends go a step,
 * PageUp and PageDown ten. It sends nothing itself: every move goes through the app's own tune, drag and tap (app.js),
 * the same calls as the dial and the waterfall, so what holds for them (control, a locked or keyed radio) holds here.
 * The flag carries the dial's frequency. In view its pointer stands on the dial's line, and only its body is kept inside
 * the tape. Out of view there is no flag, for a frequency beside other frequencies would lie: a key at that end shows an
 * arrow the way back, and a tap on it returns to the dial. */
(function (root) {
  'use strict';
  const NEAR = 6;   // a press that moved less than this many CSS pixels is a tap
  // Where the long marks go: the smallest step of 1, 2 or 5 times a power of ten that keeps them `apart` pixels apart.
  function stepFor(wide, width, apart) {
    const least = wide / Math.max(1, width) * apart; let s = 10;
    for (; s < 1e10;) { for (const m of [1, 2, 5]) if (s * m >= least) return s * m; s *= 10; }
    return s;
  }
  // The marks from lo to hi: [hz, long]. Five short steps to a long one.
  function marks(lo, hi, big) {
    const out = [], small = big / 5;
    for (let n = Math.ceil(lo / small); n * small <= hi; n++) out.push([n * small, n % 5 === 0]);
    return out;
  }
  const label = (hz, big) => (hz / 1e6).toFixed(big >= 1000 ? 3 : big >= 100 ? 4 : 5);
  const kilo = hz => (Math.round(hz % 1e6 / 10) / 100).toFixed(2);   // 14103000: 103.00
  // The flag for a dial line at x on a tape `width` wide, its body `body` wide, the ends kept for keys `ends` wide.
  // side: 0 in view, -1 off to the left, 1 off to the right.
  function flag(x, width, body, ends) {
    const side = x < 0 ? -1 : x > width ? 1 : 0;
    return { side, at: x, left: side ? 0 : Math.max(ends, Math.min(width - ends - body, x - body / 2)) };
  }

  const size = cv => (root.PmrFall && root.PmrFall.box ? root.PmrFall.box(cv) : cv);
  class Tape {
    // el: #tape with its canvas and three keys. o: view() gives { x(hz), hz(x), dial, wide } or null; drag(hz, done), tap(x),
    // tune(n), home(), step() in words, may() whether it can tune now.
    constructor(el, o) {
      this.el = el; this.o = o; this.held = null;
      const q = s => el.querySelector(s);
      this.cv = q('canvas'); this.down = q('.t-down'); this.up = q('.t-up'); this.back = q('.t-back');
      this.down.onclick = () => o.tune(-1); this.up.onclick = () => o.tune(1); this.back.onclick = () => { o.home(); this.draw(); };
      this.cv.addEventListener('pointerdown', e => {
        if (e.button !== 0 || !o.view()) return;
        try { this.cv.setPointerCapture(e.pointerId); } catch (_) { return; }
        this.held = { id: e.pointerId, x: e.clientX, far: false };
      });
      this.cv.addEventListener('pointermove', e => {
        const h = this.held, v = o.view(); if (!h || h.id !== e.pointerId || !v) return;
        const dx = e.clientX - h.x; if (!h.far && Math.abs(dx) < NEAR) return;
        h.far = true; h.hz = -dx * v.wide / this.cv.clientWidth; o.drag(h.hz, false);
      });
      const off = (e, up) => {
        const h = this.held; if (!h || h.id !== e.pointerId) return; this.held = null;
        if (h.far) o.drag(h.hz, true); else if (up) o.tap(e.clientX - this.cv.getBoundingClientRect().left);
      };
      this.cv.addEventListener('pointerup', e => off(e, true));
      for (const n of ['pointercancel', 'lostpointercapture']) this.cv.addEventListener(n, e => off(e, false));
      this.cv.addEventListener('wheel', e => { e.preventDefault(); if (e.deltaY) o.tune(e.deltaY < 0 ? 1 : -1); }, { passive: false });
      this.cv.addEventListener('keydown', e => {
        if (e.ctrlKey || e.metaKey || e.altKey) return;
        const n = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
        if (!n && e.key !== 'Home') return;
        e.preventDefault(); e.stopPropagation(); if (n) o.tune(n); else { o.home(); this.draw(); }
      });
    }
    look() { this.css = null; this.draw(); }   // other colours, or the letters have come
    // At each row of the spectrum and four times a second (app.js): draws only when what it shows has changed, so a view that settled without a last
    // word from the waterfall, or came before its first size, is never left blank.
    tick() {
      const v = this.o.view(), b = size(this.cv), w = b.clientWidth, key = [v && v.x(v.dial), v && v.hz(0), v && v.wide, w, b.clientHeight, this.o.step(), this.o.may()].join();
      if (key !== this.shown) { this.draw(); if (!v || (w && this.flag)) this.shown = key; }
    }
    dress(w) {   // what a drawing needs of the page's style, asked once and not at each row
      const css = root.getComputedStyle(this.el), d = { w, ends: this.down.offsetWidth, words: css.fontFamily };
      for (const n of ['--edge', '--ink', '--fill', '--on-fill']) d[n] = css.getPropertyValue(n).trim();
      return d;
    }
    draw() {
      const v = this.o.view(), may = this.o.may(), cv = this.cv, doc = this.el.ownerDocument;
      const step = this.o.step(); if (step !== this.step) { this.step = step; this.css = null; this.down.textContent = '‹ ' + step; this.up.textContent = step + ' ›'; }
      if (this.down.disabled === may) this.down.disabled = this.up.disabled = !may;
      if (!v) { if (!this.back.hidden) this.back.hidden = true; return; }
      const { clientWidth: w, clientHeight: h } = size(cv); if (!w || !h || (doc && doc.hidden)) return;
      const r = root.devicePixelRatio || 1; if (cv.width !== Math.round(w * r) || cv.height !== Math.round(h * r)) { cv.width = Math.round(w * r); cv.height = Math.round(h * r); }
      const g = cv.getContext('2d'); if (!this.css || this.css.w !== w) this.css = this.dress(w);
      const c = n => this.css[n], ends = this.css.ends;
      if (!(v.wide > 0) || !Number.isFinite(v.x(v.dial))) return;   // no spectrum has come yet
      const x = v.x(v.dial), text = kilo(v.dial), big = stepFor(v.wide, w, 110);
      g.setTransform(r, 0, 0, r, 0, 0); g.clearRect(0, 0, w, h); g.textAlign = 'center'; g.textBaseline = 'middle';
      const words = this.css.words; g.font = '700 18px ' + words; const body = Math.ceil(g.measureText(text).width) + 22, f = flag(x, w, body, ends);
      g.font = '600 14px ' + words;
      for (const [hz, long] of marks(v.hz(0), v.hz(w), big)) {
        const at = v.x(hz); g.fillStyle = c('--edge'); g.fillRect(Math.round(at), h - (long ? 14 : 7), 1, long ? 14 : 7);
        if (!long || (!f.side && at > f.left - 34 && at < f.left + body + 34)) continue;
        g.fillStyle = c('--ink'); g.fillText(label(hz, big), at, h / 2 - 5);
      }
      if (!f.side) {
        g.fillStyle = c('--fill'); g.fillRect(f.left, 3, body, h - 16); g.beginPath(); g.moveTo(x - 7, h - 13); g.lineTo(x + 7, h - 13); g.lineTo(x, h - 2); g.fill(); g.fillRect(x - 0.5, h - 13, 1, 13);
        g.fillStyle = c('--on-fill'); g.font = '700 18px ' + words; g.fillText(text, f.left + body / 2, 3 + (h - 16) / 2 + 1);
      }
      this.flag = f; this.back.hidden = !f.side;
      if (f.side) { this.back.textContent = f.side < 0 ? '‹ ' + text : text + ' ›'; this.back.dataset.side = f.side < 0 ? 'left' : 'right'; }
      cv.setAttribute('aria-valuenow', String(v.dial)); cv.setAttribute('aria-valuetext', (v.dial / 1e6).toFixed(6) + ' MHz');
    }
  }
  const api = { stepFor, marks, label, kilo, flag, Tape };
  root.PmrTape = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
