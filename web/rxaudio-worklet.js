/* The receive audio's playout (app-rx-audio): AUDIO frames of stream 5, format 2 (12 kHz, 16-bit mono, 240 samples,
 * docs/protocol.md), played at the browser's own rate. In the AudioWorklet it is the processor 'pmr-rx-audio';
 * under node, RxRing alone, for the tests. A gap in the frame counter (frames the radio dropped) plays as silence,
 * and every join into or out of silence is a short ramp, so nothing clicks. No outside code. */
(function (root) {
  'use strict';
  const RATE = 12000, FRAME = 240;
  const FADE = 48;              // ramp length in samples: 4 ms of 12 kHz input, 1 ms of 48 kHz output
  const PREFILL = 960;          // 80 ms buffered before playing starts or starts again
  const MAX_LATENCY = 4800;     // past 400 ms buffered (the two clocks drift), it skips back to PREFILL
  const MAX_GAP = 50;           // frames: a longer gap, or a counter that went back, is a new start, not silence
  const CAP = 16384;

  class RxRing {
    constructor(opts) {
      const o = opts || {};
      this.prefill = o.prefill || PREFILL; this.maxLatency = o.maxLatency || MAX_LATENCY;
      this.buf = new Float32Array(CAP); this.w = 0; this.pos = 0; this.last = null;
      this.playing = false; this.skipping = false; this.og = 0; this.target = 0; this.held = 0;
      this.stats = { frames: 0, gaps: 0, lost: 0, restarts: 0, underruns: 0, skips: 0 };
    }
    get buffered() { return this.w - this.pos; }
    put(v) { this.buf[this.w % CAP] = v; this.w++; }
    // one frame: its counter (u16) and its samples, -1 to 1
    frame(counter, s) {
      let fadeIn = 0;
      if (this.last !== null) {
        const g = (counter - this.last - 1) & 0xFFFF;
        if (g !== 0) {
          const v = this.w > this.pos ? this.buf[(this.w - 1) % CAP] : 0;
          const n = g <= MAX_GAP ? g * FRAME : FADE;   // the lost frames' time in silence; a new start only the ramp
          if (g <= MAX_GAP) { this.stats.gaps++; this.stats.lost += g; } else this.stats.restarts++;
          for (let k = 0; k < n; k++) this.put(k < FADE ? v * (1 - (k + 1) / FADE) : 0);
          fadeIn = FADE;
        }
      }
      this.last = counter & 0xFFFF;
      this.stats.frames++;
      for (let k = 0; k < s.length; k++) this.put(k < fadeIn ? s[k] * k / fadeIn : s[k]);
      if (this.buffered > CAP - 2 * FRAME) this.pos = this.w - this.prefill;   // nobody pulled (a suspended context)
    }
    at(p) { const i = Math.floor(p), f = p - i, a = this.buf[i % CAP]; return a + (this.buf[(i + 1) % CAP] - a) * f; }
    // fills out at ratio input samples per output sample (12000 / the output rate)
    pull(out, ratio) {
      const step = 1 / FADE;
      for (let i = 0; i < out.length; i++) {
        if (!this.playing && this.og === 0 && this.buffered >= this.prefill) { this.playing = true; this.target = 1; }
        if (this.playing && !this.skipping && this.buffered > this.maxLatency) { this.skipping = true; this.target = 0; this.stats.skips++; }
        let v;
        if (this.playing && this.buffered > 1 + ratio) { v = this.at(this.pos); this.held = v; this.pos += ratio; }
        else {
          if (this.playing) { this.playing = false; this.skipping = false; this.stats.underruns++; }
          v = this.held; this.target = 0;            // the last value, ramped down: no step
        }
        if (this.og < this.target) this.og = Math.min(this.target, this.og + step);
        else if (this.og > this.target) this.og = Math.max(this.target, this.og - step);
        out[i] = v * this.og;
        if (this.skipping && this.og === 0) { this.pos = this.w - this.prefill; this.skipping = false; this.target = 1; }
        if (!this.playing && this.og === 0) this.held = 0;
      }
    }
  }

  if (typeof registerProcessor === 'function') {
    class RxAudioProcessor extends AudioWorkletProcessor {
      constructor() {
        super();
        this.ring = new RxRing(); this.ratio = RATE / sampleRate; this.n = 0;
        this.port.onmessage = e => { const d = e.data; if (d.reset) this.ring = new RxRing(); else if (d.pcm) this.ring.frame(d.counter, d.pcm); };
      }
      process(inputs, outputs) {
        const out = outputs[0];
        if (out && out[0]) { this.ring.pull(out[0], this.ratio); for (let c = 1; c < out.length; c++) out[c].set(out[0]); }
        if (++this.n % 375 === 0) this.port.postMessage({ stats: Object.assign({}, this.ring.stats), buffered: this.ring.buffered });
        return true;
      }
    }
    registerProcessor('pmr-rx-audio', RxAudioProcessor);
  }
  const api = { RxRing, RATE, FRAME, FADE, PREFILL, MAX_LATENCY, MAX_GAP };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.RxAudioRing = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
